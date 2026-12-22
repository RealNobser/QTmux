# qml/ — Oberfläche

> Schicht-Datei: Claude Code lädt sie, wenn in `qml/` gearbeitet wird. Die Absätze stammen
> wörtlich aus „Design 1a/2a (GUI-Umbau)“ der Wurzel-`CLAUDE.md` (ausgelagert 2026-11-19); dort
> bleiben Herkunft des Designs und der offene Owner-Durchklick.

**Randbedingungen (dauerhaft):** Qt Quick Controls **Basic**, keine neuen Effekte,
Chrome-Farben nur über `Theme.*` — seit QTMUX-142 auch die Statusfarben (`Theme.ok/warn/danger/muted`;
der Wächter `test_statuscolors` lehnt Farbliterale in `qml/` ab), jede neue Zeichenkette in `qsTr`
+ beiden `.ts`.
**Seitenleiste:** steht seit QTMUX-167 unter `qml/sidebar/` und greift auf nichts aus
`Main.qml` zu; Grenze, Schnittstelle und Fallen in der Feature-Referenz („Seitenleiste in eigenen
Dateien“). Eine neue Datei dort braucht einen `QML_FILES`-Eintrag und gehört in
`test_sidebarqml` (Liste `expected`).
**Texte von außen** (Sitzungstitel, Pfade, Branch, Nachrichten, Namen aus MCP, Dateinamen eines
Servers) sind überall reiner Text, sonst liest Qt sie als Rich Text (`<img src=…>` lädt eine
Adresse). Regel: Jedes `Text`/`Label`, dessen Text nicht nur aus `qsTr`-Literalen besteht, trägt
`textFormat: Text.PlainText`; ein Name in einem Menü steht in `NameMenuItem` (`label:`), weil das
Standard-Label das nicht kann und „&“ verschluckt. `test_plaintext` liest alle QML-Dateien und wird
bei jeder neuen Stelle rot; Ausnahmen nur dort, mit Grund.
**Einzahl und Mehrzahl:** zwei ganze Sätze (`n === 1 ? qsTr("1 Sitzung …") : qsTr("%1 Sitzungen …").arg(n)`),
kein `qsTr(…, n)` mit `%n`: Deutsch ist die Quellsprache, und beim Finalisieren ihrer `.ts` bleiben die
Pluralformen leer.
**Bewusste Abweichungen von der Anweisung** (Begründungen in der Feature-Referenz): keine
macOS-Menü-Rollen (QtQuick.Controls kennt sie nicht) · Umbenennen/Gruppe wirken aufs
**Window** (QTMUX-83) · Export ist eine **Allowlist**, nicht „alles außer dem Vault" ·
listenartige Prefs-Seiten bleiben strukturell wie sie waren.

