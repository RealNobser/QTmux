#pragma once

#include <QList>
#include <QString>
#include <QUrl>

#include "FileManagerReveal.h"

// Gui-freie Heuristik: findet in einer Terminal-Zeile anklickbare Ziele — URLs und
// existierende Dateipfade. Bewusst in qtmux_core (nur Qt6::Core), damit sie ohne GUI
// testbar ist. OSC-8-Hyperlinks laufen NICHT hierüber (die trägt die Cell direkt); der
// Detector ist der Weg für nackten Text, den ein Agent einfach ausgibt.
namespace LinkDetector {

struct Span {
    int     start  = 0;      // Zeichen-Index in der Zeile (Beginn des Treffers)
    int     length = 0;      // Länge in Zeichen
    QString target;          // öffnungsfertig: URL wie erkannt, oder absoluter Dateipfad
    enum Kind {
        Url,
        FilePath,
        Session,            // `target` ist „#19“. Geht NIE an das System (`urlToOpen` liefert nichts).
    } kind = Url;
};

// Findet alle Spans in einer einzelnen (bereits zu Text zusammengesetzten) Zeile.
// Dateipfade werden gegen `cwd` aufgelöst und NUR aufgenommen, wenn die Datei wirklich
// existiert — diese Existenzprüfung ist der eigentliche Fehlalarm-Filter. Ist `cwd`
// leer, werden nur absolute/Home-Pfade geprüft. Overlappende Treffer werden zugunsten
// des zuerst (am weitesten links) beginnenden aufgelöst.
QList<Span> detect(const QString &line, const QString &cwd = QString());

// Verweise auf Sitzungen („#19“) in einer Zeile, nur nach dem Text (QTMUX-222); ob es die Sitzung gibt, weiß der
// Aufrufer. Kein Dateizugriff. Kein Verweis ist, was ein anderes Nummernzeichen trägt: ein Wort davor
// („QTMUX-219“, „C#7“, „repo#12“), ein Farbwert, ein Teil einer Adresse oder eines Pfads, und eine Nummer,
// die ein Wort davor einem anderen Ding gibt („PR #12“, auch „Issues #12, #13“).
// `at` >= 0: nur der Verweis an diesem Zeichen. Beim Überfahren zählt nur er, und die Zeile ist fremder Text.
QList<Span> sessionRefs(const QString &line, qsizetype at = -1);

// Nummer eines solchen Verweises („#19“ -> 19), sonst 0.
int sessionNumber(const QString &target);

// Endet der Text mit einem Wort, das eine folgende Nummer für sich beansprucht („… im Pull Request“)?
bool claimsNumber(const QString &textBefore);

// Prüft, ob `scheme` (klein) für QDesktopServices::openUrl freigegeben ist. Bewusst eng:
// KI-Output darf nicht jedes beliebige Schema starten dürfen (`javascript:`, `data:`, …).
bool isAllowedScheme(const QString &scheme);

// Beginnt der Pfad mit zwei Trennern (`\\server\share`, `//server/share`, auch gemischt, auch nach
// Punkt-Segmenten wie `/.//server`) oder mit dem NT-Präfix `\??\`? 🔴 Solche Pfade werden NIE geprüft oder geöffnet: Sie stammen aus fremder
// Terminal-Ausgabe, und schon die Existenzprüfung beim Überfahren mit der Maus baute unter Windows eine SMB-Verbindung zu diesem
// Rechner auf. Das reicht einem fremden Server, um die Windows-Anmeldung (NTLM) mitzulesen.
bool isNetworkPath(const QString &path);

// Ziel eines Hyperlinks, den das PROGRAMM ausgezeichnet hat (OSC 8), auf Öffnen prüfen. Rückgabe:
// das Ziel, wenn es geöffnet werden darf, sonst leer. Es gelten engere Grenzen als für erkannten
// Text, weil das Ziel hier NICHT das ist, was der Anwender liest:
//  - nur freigegebene Schemata; ein Ziel ohne Schema ist keines, relative Angaben löst QTmux nicht auf
//  - 🔴 nie `file:`. Für eine Datei genügt das Ziel allein nicht, es kommt auf den sichtbaren Text an
//    (`declaredFilePath`, `textNamesFile`).
//  - kein Leerraum, keine Steuer- und keine Formatzeichen (Richtungsumkehr, Zeichen ohne Breite):
//    Mit ihnen zeigte die Pille etwas anderes, als geöffnet wird.
QString declaredTarget(const QString &uri);

// Nennt ein Hyperlink des Programms eine Datei (Schema `file`)?
bool isDeclaredFileTarget(const QString &uri);

// Der lokale Pfad, den ein Hyperlink des Programms nennt, aufgeräumt (`.`, `..`, doppelte Trenner), OHNE
// Zugriff auf die Platte. 🔴 Leer und damit gesperrt: jeder Rechner im Ziel (auch `localhost`), Netzpfade,
// ungültige Adressen, eingebaute Ressourcen, versteckte Zeichen in der Adresse oder im dekodierten Pfad.
// Ein einfaches Leerzeichen (U+0020) im Namen ist erlaubt, nicht am Anfang oder Ende.
// Ob geöffnet oder nur gezeigt wird, sagt `textNamesFile`.
QString declaredFilePath(const QString &uri,
                         FileManagerReveal::Platform platform = FileManagerReveal::currentPlatform());

// Meint der vollständige sichtbare Text eines Hyperlinks genau die Datei `path` (aus
// `declaredFilePath`)? Gelesen wird er nach den Regeln für Pfade im Text (`~`, relativ zu `cwd`,
// Satzzeichen am Ende) oder als ausgeschriebene `file:`-Adresse. Anders als im Text zählt auch ein bloßer
// Name ohne Trenner (nicht `.` und `..`, unter Windows nicht mit `:`), wenn er im Arbeitsverzeichnis genau das Ziel ergibt; ohne
// bekanntes Arbeitsverzeichnis nicht. Verglichen wird der aufgeräumte Pfad
// Zeichen für Zeichen: Andere Groß- und Kleinschreibung, eine andere Unicode-Form oder eine
// symbolische Verknüpfung dazwischen gilt auf jeder Plattform als Abweichung. Ob zwei Schreibweisen
// dieselbe Datei meinen, hinge sonst am Dateisystem, und im Zweifel wird nicht geöffnet.
// Ohne Zugriff auf die Platte.
bool textNamesFile(const QString &text, const QString &path, const QString &cwd,
                   FileManagerReveal::Platform platform = FileManagerReveal::currentPlatform());

// Zeigt eine `file:`-URL auf einen anderen Rechner? Jeder Host zählt, auch `localhost`
// (`toLocalFile` macht daraus `//localhost/…`). Ungültige URLs gelten ebenfalls als entfernt.
bool isRemoteFileUrl(const QUrl &url);

// Die Teile der Pfad-Erkennung, die auch ein über mehrere Zeilen zusammengesetzter Pfad braucht
// (`ScreenLinks::pathAcrossRows`). Dieselben Regeln wie in `detect`, damit beide nicht auseinanderlaufen.

// Gehört das Zeichen in ein Pfad-Wort? Leerraum, Anführungen, `|` und Rahmenzeichen beenden es.
bool isPathChar(QChar c);
// Das Wort ohne die Satzzeichen und überzähligen Klammern am Ende.
QString withoutTrailingPunctuation(const QString &word);
// Steht ein Zeichen darin, das die Pille nicht oder anders zeigt, als es beim Öffnen ankommt
// (Leerraum, Steuer- und Formatzeichen, halbe Ersatzzeichen-Folge)?
bool hasHiddenCharacter(const QString &text);
// Hängt der Pfad an nichts als sich selbst? Reine Zeichenkettenregel, darum für jede Plattform überall
// prüfbar. 🔑 Unter Windows heißt das „Laufwerk plus Trenner“ (QTMUX-188): `QDir::isAbsolutePath` nennt dort
// auch `\ordner\datei` und `C:ordner\datei` absolut, und beide löst Windows gegen Laufwerk und Verzeichnis
// des laufenden PROZESSES auf, also von QTmux. Einzige Stelle dieser Regel, für Pfade wie für `file:`-Adressen.
bool isAbsolutePath(const QString &path, FileManagerReveal::Platform platform);

// Der lokale Pfad einer `file:`-Adresse, ohne Zugriff auf die Platte. Leer, wenn sie keinen hat, der an
// nichts anderem hängt: ein Netzpfad oder unter Windows einer ohne Laufwerk.
QString localPathOfUrl(const QUrl &url, FileManagerReveal::Platform platform);

// Was ein Klick auf das Ziel dem System zum Öffnen gibt; leer = nicht öffnen (Schema nicht freigegeben,
// Datei auf einem anderen Rechner, Pfad ohne Laufwerk). Ebenfalls ohne Zugriff auf die Platte.
QUrl urlToOpen(const QString &target, Span::Kind kind, FileManagerReveal::Platform platform);

// Der Pfad, den das Wort meint, aufgelöst gegen Home- und Arbeitsverzeichnis, OHNE Zugriff auf die
// Platte. Leer, wenn es keiner ist. 🔴 Leer auch bei einem Netzpfad, gleich ob er dasteht oder erst
// durch das Auflösen entsteht; `network` sagt das dem Aufrufer.
//
// Ein Pfad hängt nie am Arbeitsverzeichnis oder Laufwerk von QTmux selbst: Ohne bekanntes `cwd`
// zählen nur absolute (`isAbsolutePath`). Unter Windows bekommt `\ordner\datei` darum das Laufwerk von
// `cwd` (ohne eines: leer), und `C:ordner\datei` ist nie ein Pfad.
QString candidatePath(const QString &word, const QString &cwd, bool *network = nullptr,
                      FileManagerReveal::Platform platform = FileManagerReveal::currentPlatform());
// Existiert der Kandidat (nur aus `candidatePath`)? Dann sein absoluter Pfad, sonst leer. Genau
// EINE Prüfung auf der Platte.
QString existingPath(const QString &candidate);

} // namespace LinkDetector
