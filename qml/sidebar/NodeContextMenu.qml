import QtQuick
import QtQuick.Controls.Basic
import QTmux

// Rechtsklick auf den Kopf eines Projekts oder einer Familie in der Seitenleiste (QTMUX-168).
// Das Menü zeigt nur und meldet; was ein Eintrag bewirkt, entscheidet Main.qml. Die Instanz
// lebt dort wie die beiden anderen Menüs der Leiste (Fokus nach dem Schließen).
ThemedMenu {
    id: root

    // Setzt der Öffnende vor popup(). `dir` ist das erste Verzeichnis des Projekts.
    property string kind: ""
    property string nodeId: ""
    property string dir: ""
    property bool collapsed: false

    signal overviewRequested()
    signal toggleRequested(string kind, string nodeId)
    signal roleSetRequested(string dir)
    signal familySetRequested(string familyId)
    signal settingsRequested(string projectId)
    signal removeRequested(string projectId)   // nur bei Projekten; fragt vorher (ProjectDeleteDialog)

    // Gleiche Adresse wie window.icon in Main.qml (Wächter test_icons).
    function iconSrc(name) { return "qrc:/icons/" + name + ".svg" }

    AppMenuItem {
        text: root.collapsed ? qsTr("Ausklappen") : qsTr("Einklappen")
        onTriggered: root.toggleRequested(root.kind, root.nodeId)
    }
    AppMenuItem {
        text: qsTr("Übersicht öffnen")
        icon.source: root.iconSrc("eye")
        onTriggered: root.overviewRequested()
    }
    AppMenuItem {
        text: qsTr("Rollensatz anlegen …")
        enabled: root.kind === "family" || root.dir.length > 0
        icon.source: root.iconSrc("robot")
        onTriggered: root.kind === "family" ? root.familySetRequested(root.nodeId) : root.roleSetRequested(root.dir)
    }
    AppMenuItem {
        text: qsTr("Projekteinstellungen …")
        visible: root.kind === "project"
        height: visible ? implicitHeight : 0
        icon.source: root.iconSrc("gear")
        onTriggered: root.settingsRequested(root.nodeId)
    }
    MenuSeparator { visible: root.kind === "project"; height: visible ? implicitHeight : 0 }
    AppMenuItem {
        objectName: "nodeRemoveEntry"
        text: qsTr("Projekt löschen …")
        visible: root.kind === "project"
        height: visible ? implicitHeight : 0
        icon.source: root.iconSrc("trash")
        onTriggered: root.removeRequested(root.nodeId)
    }
}
