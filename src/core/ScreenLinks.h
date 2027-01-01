#pragma once

#include "FileManagerReveal.h"
#include "LinkDetector.h"

#include <QHash>
#include <QList>
#include <QString>
#include <Qt>
#include <vector>

namespace qtmux {
class VtScreen;
}

/// Klickbare Links im Bildschirminhalt — die Brücke zwischen Zellen und `LinkDetector`.
/// Gui-frei, damit an echten Bytes im `VtScreen` prüfbar. Eine Stelle für Hover, Klick und
/// Kontextmenü: Was unterstrichen ist, ist auch das, was geöffnet wird.
///
/// Zwei Quellen, in dieser Reihenfolge:
///  1. **Hyperlinks des Programms (OSC 8).** Das Programm nennt das Ziel selbst, jede Zelle
///     trägt es. Das ist der einzige sichere Weg für Links, die ein Programm über mehrere
///     Zeilen SELBST umbricht. Weil das Ziel nicht der sichtbare Text ist, öffnet so nur eine
///     Datei, deren Pfad der Text selbst vollständig nennt; jede andere wird nur gezeigt
///     (`Hit::revealOnly`), und was nicht auf diesem Rechner liegt, auch das nicht
///     (`Blocked::RefusedFile`).
///  2. **Erkannter Text** (`LinkDetector`), über weiche Umbrüche verbunden. Hart umbrochene
///     ADRESSEN werden NICHT zusammengesetzt: Gemessen an Claude Code sieht eine hart umbrochene
///     Adresse genauso aus wie eine Adresse am Zeilenende mit einem neuen Wort darunter. Ein
///     Text-Link, der am Rand endet und darunter weitergehen könnte, ist darum kein Link
///     (`Blocked::MaybeCut`): lieber keiner als der falsche.
///
/// Für DATEIPFADE gibt es, anders als für Adressen, einen Beweis: die Platte. Ein vom Programm
/// umbrochener Pfad ist ein Link, wenn das über die Zeilen zusammengesetzte Ziel existiert
/// (`pathAcrossRows`, QTMUX-186); sonst gilt für ihn dasselbe wie für eine Adresse.
namespace ScreenLinks {

/// Maus-Geste auf einem Link. Auf jedem Host für alle drei Plattformen prüfbar.
enum class Gesture { None, Open, Reveal };

/// macOS: ⌘ öffnet, ⌘⌥ zeigt im Finder (physisches Ctrl ist Qt-`MetaModifier` und löst nichts
/// aus; Cmd ist Qt-`ControlModifier`). Windows/Linux: Strg öffnet, Strg+Umschalt zeigt.
/// Strg+Alt ist KEINE Geste: unter Windows ist das AltGr.
Gesture gestureFor(Qt::KeyboardModifiers mods, FileManagerReveal::Platform platform);

struct CellRef {
    int row = 0;   // absolute Inhalts-Zeile
    int col = 0;
};

/// Eine LOGISCHE Zeile: die über weiche Umbrüche verbundenen Bildschirmzeilen als ein Text.
/// `map[i]` nennt die Zelle des QChar `i`. 🔑 Spalten und Zeichen sind NICHT 1:1 — ein Emoji
/// belegt zwei Spalten und zwei QChar, seine Spacer-Zelle keines; ein Zeichen außerhalb der
/// BMP in einer Zelle zwei QChar. Wer gleichsetzt, unterstreicht neben dem Link.
struct Line {
    int firstRow = -1;
    int lastRow = -1;
    QString text;
    std::vector<CellRef> map;
    bool cutTop = false;      // Kette an der Obergrenze abgeschnitten
    bool cutBottom = false;
};

/// Baut die logische Zeile um `absRow`. Die Kette ist auf `kMaxChainRows` Zeilen je Richtung
/// begrenzt: Ein 1-MB-Einzeiler soll nicht bei jeder Mausbewegung ganz durch den Detektor.
Line logicalLine(const qtmux::VtScreen &screen, int absRow);
constexpr int kMaxChainRows = 16;

/// Spalten eines Link-Abschnitts auf einer Zeile.
struct Segment {
    int row = 0;
    int c0 = 0;
    int c1 = 0;
    bool operator==(const Segment &o) const { return row == o.row && c0 == o.c0 && c1 == o.c1; }
};

struct Hit {
    QString target;
    LinkDetector::Span::Kind kind = LinkDetector::Span::Url;
    QList<Segment> segments;     // je Bildschirmzeile einer
    bool declared = false;       // Ziel stammt vom Programm (OSC 8), nicht aus dem Text
    bool revealOnly = false;     // Datei, die der sichtbare Text nicht nennt: zeigen ja, öffnen nie

    /// Warum an dieser Stelle KEIN Link ist, obwohl einer dasteht. Für die Rückmeldung.
    enum class Blocked {
        None,
        MaybeCut,   // Text-Link endet am Rand und könnte in der nächsten Zeile weitergehen
        Refused,    // Hyperlink des Programms mit einem Ziel, das nicht geöffnet wird
        SessionClosed, // Verweis auf eine Sitzung, die gerade nicht offen ist: gewöhnlicher Text
        RefusedFile, // Hyperlink des Programms auf eine Datei, die gesperrt ist oder die es nicht gibt
    };
    Blocked blocked = Blocked::None;
    QString refused;             // bei Refused und RefusedFile: das abgelehnte Ziel
    int session = 0;             // Kind::Session (und SessionClosed): Nummer der Sitzung

    bool valid() const { return !target.isEmpty(); }
};

/// Erkannter Text-Link an der Zelle (`absRow`, `col`) einer logischen Zeile. Ein Treffer, der
/// an einer abgeschnittenen Kette endet, zählt nicht: Sein Ziel wäre unvollständig. Dasselbe
/// gilt für einen Treffer, der am Rand endet, während die nächste Zeile ohne
/// Fortsetzungs-Marke weitergehen könnte (`Blocked::MaybeCut`).
Hit hitAt(const qtmux::VtScreen &screen, const Line &line,
          const QList<LinkDetector::Span> &spans, int absRow, int col);

/// Verweis auf eine offene Sitzung („#19“) an der Zelle (QTMUX-222). Erst fragen, wenn dort weder ein Hyperlink des
/// Programms noch ein anderer Link steht. `open`: die Nummern der offenen Sitzungen.
///  - Text aus einem früheren Lauf (`Cell::restored`) ist nie ein Verweis: Nummern werden je Lauf neu vergeben.
///  - Steht der Verweis am Rand und beginnt die nächste Zeile mit einer Ziffer, kann die Nummer länger sein: keiner.
///  - Steht er am Anfang einer Zeile, zählt auch, womit die Zeile darüber endet („PR“ / „#12“), und ob dort eine
///    Adresse in ihn hineinlaufen kann.
Hit sessionAt(const qtmux::VtScreen &screen, const Line &line, const QList<int> &open, int absRow, int col);

/// Steht (`absRow`, `col`) im ersten Wort einer Zeile, über der ein am Rand endender
/// Text-Link steht? Dann ist die Stelle vielleicht dessen Fortsetzung. Nur für die
/// Rückmeldung nach einem Klick daneben; teurer als `hitAt`, darum nicht beim Überfahren.
bool continuesCutLink(const qtmux::VtScreen &screen, int absRow, int col);

/// Prüfungen auf der Platte für `pathAcrossRows` und `hyperlinkAt`, je Wort höchstens eine. Der Aufrufer hält das
/// Objekt, solange die Maus auf derselben Zeile bleibt: Eine Mausbewegung kostet dann nichts.
struct PathProbe {
    QString cwd;
    QHash<QString, QString> known;   // Wort -> absoluter Pfad, leer = gibt es nicht
    int checks = 0;                  // wie oft gefragt wurde

    QString resolve(const QString &word);
    /// Gibt es den absoluten Pfad (aus `LinkDetector::declaredFilePath`)?
    bool exists(const QString &path);
};

/// Ziel des Hyperlinks (OSC 8) an der Zelle, wie das Programm es nennt, ungeprüft; sonst leer.
QString hyperlinkUriAt(const qtmux::VtScreen &screen, int absRow, int col);

/// Hyperlink des Programms (OSC 8) an der Zelle. `blocked == Refused`, wenn dort einer steht,
/// dessen Ziel nicht durch `LinkDetector::declaredTarget` kommt. Leer und nicht blockiert, wenn die
/// Zelle keinen trägt oder sein Ziel aus der Tabelle gefallen ist.
///
/// Nennt er eine DATEI, gilt (Owner-Entscheid 2027-01-01):
///  - Gesperrt oder nicht vorhanden: `RefusedFile`. Die Sperren stehen VOR jedem Zugriff auf die Platte.
///  - Der vollständige sichtbare Text nennt genau diese Datei: ein Link wie der Pfad im Text.
///  - Sonst `revealOnly`.
/// Was „vollständig“ heißt: 🔑 Programme vergeben die Kennung je ZIEL, nicht je Link (an Claude Code
/// gemessen). Zwei Zeilen untereinander mit derselben Kennung können ein umbrochener Link sein oder
/// zwei. Zusammen gehören die Zeilen um die Stelle, die aneinander anschließen (dazwischen nur Leerraum,
/// Rahmen, Zitat-Marken). Ihr GANZER Text muss das Ziel nennen, und daneben darf kein Zeichen stehen, das
/// im Text zum selben Wort gehörte.
Hit hyperlinkAt(const qtmux::VtScreen &screen, int absRow, int col, PathProbe &probe);
/// Dasselbe ohne Arbeitsverzeichnis und ohne gemerkte Prüfungen.
Hit hyperlinkAt(const qtmux::VtScreen &screen, int absRow, int col);

/// Über so viele Bildschirmzeilen darf ein zusammengesetzter Pfad höchstens gehen.
constexpr int kMaxPathRows = 5;
/// Und so lang darf er höchstens sein (Zeichen).
constexpr int kMaxPathLength = 1024;

/// Dateipfad an der Zelle, den das PROGRAMM über mehrere Zeilen umbrochen hat. Die Kette beginnt mit
/// einem Wort, das einen Pfadtrenner enthält oder mit `~` beginnt und bis an den Rand reicht, und
/// geht mit dem ersten Wort der jeweils nächsten Zeile weiter, solange auch dieses den Rand
/// erreicht. Ein Link ist sie nur, wenn ihr GANZES Ziel existiert:
///  - Existiert nur ein Anfang davon, könnte er abgeschnitten sein. Kein Treffer.
///  - Existiert die Fortsetzung für sich als absoluter Pfad, ist sie ein eigener Pfad. Kein
///    Treffer. Als relativer Pfad nur dann, wenn auch das Stück darüber für sich existiert und
///    beide Lesarten verschiedene Dateien meinen.
///  - Endet ein Stück auf einen Trenner und bleibt dahinter noch Platz, kann darunter ein neues
///    Wort stehen. Kein Treffer.
///  - Überschreitet die Kette eine Grenze (Zeilen, Länge) oder enthält sie ein verstecktes Zeichen
///    oder einen Netzpfad, trifft KEINE ihrer Zeilen; es rückt kein Anfang weiter unten nach.
/// Eine Adresse oder ein Hyperlink des Programms darunter beendet die Kette; läuft dasselbe Wort nur
/// über einen Umbruch des Terminals dort hinein, trifft keine ihrer Zeilen. Was unter einer am
/// Rand endenden Adresse steht, ist vielleicht deren Rest und nie ein Anfang.
/// Ohne Treffer gilt, was `hitAt` sagt. Gibt es das Zusammengesetzte nicht, wohl aber eine der unteren
/// Zeilen für sich, öffnet diese darum ihren eigenen Pfad und die obere nichts (bewusste Lücke: eine
/// Liste und ein umbrochener, nicht vorhandener Pfad ergeben dasselbe Bild).
/// Adressen, Hyperlinks des Programms und Netzpfade setzt sie nie zusammen.
Hit pathAcrossRows(const qtmux::VtScreen &screen, int absRow, int col, PathProbe &probe);

/// Alles zusammen: Hyperlink des Programms, vom Programm umbrochener Pfad, sonst erkannter Text.
Hit linkAt(const qtmux::VtScreen &screen, int absRow, int col, const QString &cwd = QString());

} // namespace ScreenLinks
