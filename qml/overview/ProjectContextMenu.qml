import QtQuick
import QtQuick.Controls.Basic
import QTmux

// Rechtsklick auf eine Projektkarte der Übersicht (QTMUX-168). Wie die Menüs der Seitenleiste zeigt
// es nur und meldet; die Instanz lebt in Main.qml.
ThemedMenu {
    id: root

    // Setzt der Öffnende vor popup().
    property string projectId: ""

    signal settingsRequested(string projectId)
    signal removeRequested(string projectId)

    // Gleiche Adresse wie window.icon in Main.qml (Wächter test_icons).
    function iconSrc(name) { return "qrc:/icons/" + name + ".svg" }

    AppMenuItem {
        objectName: "projectSettingsEntry"
        text: qsTr("Projekteinstellungen …")
        icon.source: root.iconSrc("gear")
        onTriggered: root.settingsRequested(root.projectId)
    }
    MenuSeparator {}
    AppMenuItem {
        objectName: "projectRemoveEntry"
        text: qsTr("Projekt löschen …")
        icon.source: root.iconSrc("trash")
        onTriggered: root.removeRequested(root.projectId)
    }
}
