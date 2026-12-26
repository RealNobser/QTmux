import QtQuick
import QTmux

// Hinweis über der Terminalfläche: Beim Start war eine Datei gesperrt, ihr Inhalt fehlt bis zum nächsten Start
// (QTMUX-236). Er bleibt stehen: So lange speichert QTmux an dieser Stelle nichts.
Rectangle {
    id: root
    /// Aus `TaskBoard.lockedAtStart`: `structure`, `tasks`.
    property var locked: []
    readonly property bool structure: locked.indexOf("structure") >= 0
    readonly property bool tasks: locked.indexOf("tasks") >= 0

    color: Theme.bgMain
    implicitHeight: box.implicitHeight + 12
    Accessible.role: Accessible.AlertMessage
    Accessible.name: box.title + " " + box.text

    NoticeBox {
        id: box
        x: 6; y: 6
        width: parent.width - 12
        level: "severe"
        title: root.structure && root.tasks ? qsTr("Familien, Projekte, Rollen und Aufträge sind nicht geladen.")
             : root.tasks ? qsTr("Die Aufträge sind nicht geladen.")
             : qsTr("Familien, Projekte und Rollen sind nicht geladen.")
        text: (root.structure && root.tasks
               ? qsTr("Ein anderes Programm hielt die Dateien beim Start gesperrt. Änderungen daran speichert QTmux jetzt nicht; der gespeicherte Stand bleibt erhalten.")
               : qsTr("Ein anderes Programm hielt die Datei beim Start gesperrt. Änderungen daran speichert QTmux jetzt nicht; der gespeicherte Stand bleibt erhalten."))
              + (root.structure ? " " + qsTr("Die Rechte der Rollen gelten so lange nicht.") : "")
              + " " + qsTr("Starten Sie QTmux neu, um alles zu laden.")
    }
}
