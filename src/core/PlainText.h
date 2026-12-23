#pragma once

#include <QString>

/// Reiner Text, der an Agenten und an die Oberfläche geht (QTMUX-187): was der Mensch in den
/// Projekteinstellungen setzt (Name und Prüfanweisung eines Prüfschritts, Beschreibung eines Prüfprofils) und
/// was Agenten ins Auftragsbuch schreiben. Gui-frei.
///
/// 🔑 Zwei Türen, damit an keiner Ausgabe noch einmal bereinigt werden muss:
///  - Beim EINTRAGEN wird Text des MENSCHEN abgelehnt (`hasForbidden` in `hierarchy::validProject` und
///    `validMembership`, dieselbe Regel im Entwurf der Einstellungen); er soll sehen, was nicht geht. Text eines
///    AGENTEN wird still bereinigt (`clean`): Ein Urteil soll nicht an einem Zeichen scheitern.
///  - Beim LESEN einer Ablage, die von Hand geändert oder beschädigt sein kann, bereinigt `Restorer`
///    (`Hierarchy::fromJson`, `taskbook::Book::fromJson`). Abgelehnt wird die Ablage deswegen nicht: Ein
///    Projekt darf an einem Zeichen nicht unlesbar werden. Es bleibt aber nicht still: `LoadResult::cleaned`
///    zählt, die Ablage sagt es und legt vor dem nächsten Schreiben eine Sicherung an.
/// Was im Speicher steht, ist danach sauber.
namespace qtmux::plaintext {

/// Steht etwas darin, das eine Zeile vortäuscht, die Anzeige dreht oder unsichtbar ist: Steuer-,
/// Format- und Richtungszeichen, Zeilen- und Absatztrenner, halbe Ersatzzeichen-Folge? Geprüft wird
/// je Codepunkt. `\n` ist nur mit `multiLine` erlaubt.
bool hasForbidden(const QString &text, bool multiLine);

/// Bringt Eingefügtes in Form, bevor geprüft wird: `\r\n` und `\r` werden `\n`, ein Tabulator
/// wird zu zwei Leerzeichen, Leerraum am Rand fällt weg.
QString tidy(const QString &text);

/// Nimmt verbotene Zeichen heraus: Unsichtbares (Format, halbe Ersatzzeichen-Folge) fällt weg, Steuer-
/// und Trennzeichen werden ein Leerzeichen. Ohne `multiLine` entsteht EINE Zeile ohne doppelte Leerzeichen.
QString clean(const QString &text, bool multiLine);

/// `clean` als eine Zeile, höchstens `maxLen` Zeichen.
QString oneLine(const QString &text, int maxLen);

/// Für das Lesen einer Ablage: lässt Text unverändert, in dem nichts Verbotenes steht, und zählt den Rest.
struct Restorer {
    int cleaned = 0;
    void line(QString *text) { fix(text, false); }
    void block(QString *text) { fix(text, true); }
private:
    void fix(QString *text, bool multiLine);
};

/// Text eines AGENTEN (Titel, Verweis, Notiz) für eine Meldung, die von QTmux kommt; der Aufrufer setzt ihn
/// in Anführungszeichen. Eine Zeile, und eigene Anführungs- und Zitatzeichen werden durch ähnliche
/// ersetzt: Er kann das Zitat nicht schließen und nicht wie eine Prüfanweisung (`quoted`) aussehen.
QString agentText(const QString &text);

/// Setzt Text des MENSCHEN als Zitat ab: jede Zeile mit `> ` davor, nach `clean`.
/// So kann keine Zeile daraus wie eine eigene Meldung von QTmux aussehen.
QString quoted(const QString &text);

}  // namespace qtmux::plaintext
