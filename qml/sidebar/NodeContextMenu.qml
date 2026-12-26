import QtQuick
import QtQuick.Controls.Basic
import QTmux

// Rechtsklick auf ein Projekt oder eine Familie (QTMUX-168): am Kopf in der Seitenleiste und an
// Karte und Rahmen der Übersicht (`inOverview`; dort fehlen die Einträge, die nur die Leiste
// betreffen). Das Menü zeigt nur und meldet; was ein Eintrag bewirkt, entscheidet Main.qml. Die
// Instanz lebt dort wie die beiden anderen Menüs der Leiste (Fokus nach dem Schließen).
ThemedMenu {
    id: root

    // Setzt der Öffnende vor popup(). `dir` ist das erste Verzeichnis des Projekts; `families` alle
    // Familien [{id, name}], `familyId` die des Projekts ("" = keine).
    property string kind: ""
    property string nodeId: ""
    property string dir: ""
    property bool collapsed: false
    property bool inOverview: false
    property var families: []
    property string familyId: ""
    readonly property bool isProject: kind === "project"
    readonly property bool isFamily: kind === "family"

    signal overviewRequested()
    // Kürzel, das jetzt dasselbe täte wie „Übersicht öffnen“; leer = keines (QTMUX-228).
    property string overviewShortcut: ""
    signal toggleRequested(string kind, string nodeId)
    signal roleSetRequested(string dir)
    signal familySetRequested(string familyId)
    signal settingsRequested(string projectId)
    signal removeRequested(string projectId)   // nur bei Projekten; fragt vorher (ProjectDeleteDialog)
    signal familyMoveRequested(string projectId, string familyId)   // familyId "" = aus der Familie nehmen
    signal familyCreateRequested(string projectId)                  // neue Familie mit diesem Projekt
    signal familyAssignRequested(string familyId)
    signal familyRenameRequested(string familyId)
    signal dissolveRequested(string familyId)   // fragt vorher (ProjectDeleteDialog)

    // Gleiche Adresse wie window.icon in Main.qml (Wächter test_icons).
    function iconSrc(name) { return "qrc:/icons/" + name + ".svg" }

    // Der Eintrag des Untermenüs entsteht aus dieser Vorlage; ohne Projekt oder ohne Familie nimmt er
    // keinen Platz.
    delegate: AppMenuItem {
        id: subEntry
        readonly property bool shown: root.isProject && root.families.length > 0
        objectName: subEntry.subMenu === familyMenu ? "familyEntry" : ""
        visible: shown
        height: shown ? implicitHeight : 0
    }

    AppMenuItem {
        text: root.collapsed ? qsTr("Ausklappen") : qsTr("Einklappen")
        visible: !root.inOverview
        height: visible ? implicitHeight : 0
        onTriggered: root.toggleRequested(root.kind, root.nodeId)
    }
    AppMenuItem {
        text: qsTr("Übersicht öffnen")
        shortcutOverride: root.overviewShortcut
        visible: !root.inOverview
        height: visible ? implicitHeight : 0
        icon.source: root.iconSrc("eye")
        onTriggered: root.overviewRequested()
    }
    AppMenuItem {
        objectName: "assignProjectsEntry"
        text: qsTr("Projekte zuordnen …")
        visible: root.isFamily
        height: visible ? implicitHeight : 0
        icon.source: root.iconSrc("bookmark")
        onTriggered: root.familyAssignRequested(root.nodeId)
    }
    AppMenuItem {
        objectName: "renameFamilyEntry"
        text: qsTr("Umbenennen …")
        visible: root.isFamily
        height: visible ? implicitHeight : 0
        icon.source: root.iconSrc("terminal-window")
        onTriggered: root.familyRenameRequested(root.nodeId)
    }
    AppMenuItem {
        text: qsTr("Rollensatz anlegen …")
        enabled: root.isFamily || root.dir.length > 0
        icon.source: root.iconSrc("robot")
        onTriggered: root.isFamily ? root.familySetRequested(root.nodeId) : root.roleSetRequested(root.dir)
    }
    AppMenuItem {
        objectName: "projectSettingsEntry"
        text: qsTr("Projekteinstellungen …")
        visible: root.isProject
        height: visible ? implicitHeight : 0
        icon.source: root.iconSrc("gear")
        onTriggered: root.settingsRequested(root.nodeId)
    }
    ProjectFamilyMenu {
        id: familyMenu
        families: root.families
        familyId: root.familyId
        onFamilyChosen: (id) => root.familyMoveRequested(root.nodeId, id)
        onNewFamilyRequested: root.familyCreateRequested(root.nodeId)
    }
    AppMenuItem {
        objectName: "firstFamilyEntry"
        text: qsTr("Zu neuer Familie hinzufügen …")   // es gibt noch keine: kein Untermenü für einen Eintrag
        visible: root.isProject && root.families.length === 0
        height: visible ? implicitHeight : 0
        icon.source: root.iconSrc("bookmark")
        onTriggered: root.familyCreateRequested(root.nodeId)
    }
    AppMenuItem {
        objectName: "leaveFamilyEntry"
        text: qsTr("Aus der Familie nehmen")
        visible: root.isProject && root.familyId.length > 0
        height: visible ? implicitHeight : 0
        icon.source: root.iconSrc("x")
        onTriggered: root.familyMoveRequested(root.nodeId, "")
    }
    MenuSeparator { visible: root.isProject || root.isFamily; height: visible ? implicitHeight : 0 }
    AppMenuItem {
        objectName: "nodeRemoveEntry"
        text: qsTr("Projekt löschen …")
        visible: root.isProject
        height: visible ? implicitHeight : 0
        icon.source: root.iconSrc("trash")
        onTriggered: root.removeRequested(root.nodeId)
    }
    AppMenuItem {
        objectName: "dissolveFamilyEntry"
        text: qsTr("Familie auflösen …")
        visible: root.isFamily
        height: visible ? implicitHeight : 0
        icon.source: root.iconSrc("trash")
        onTriggered: root.dissolveRequested(root.nodeId)
    }
}
