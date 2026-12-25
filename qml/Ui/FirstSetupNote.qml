import QtQuick
import QtQuick.Layouts
import QTmux

// Steht in jedem Dialog, der einen Aufbau anlegt (Projekt, Familie, Rollensatz), solange es noch keinen
// gibt und der Mensch die Stufe der Rechte nie gewählt hat (QTMUX-213): Mit dem Anlegen gilt „Rechte
// durchsetzen“. Ob das so ist, sagt allein der Kern (`HierarchyStore::enforcesFirstSetup`).
NoticeBox {
    id: note
    property RoleRights rights: RoleRights {}
    /// Solange der Dialog auf das Ergebnis wartet, bleibt stehen, was vorher dastand.
    property bool hold: false
    property bool enforces: false
    function follow() { if (!note.hold) note.enforces = note.rights.firstSetupEnforces }
    onHoldChanged: note.follow()
    Component.onCompleted: note.follow()
    Connections {
        target: note.rights
        function onFirstSetupChanged() { note.follow() }
    }

    visible: note.enforces
    Layout.fillWidth: true
    level: "info"
    color: Theme.bgMain   // die Dialoge liegen auf `bgElevated` (Farbvertrag der NoticeBox)
    title: qsTr("Rechte werden durchgesetzt")
    text: qsTr("Mit diesem ersten Aufbau lehnt QTmux ab, was die Rolle einer Sitzung nicht erlaubt. Ändern können Sie das in den Einstellungen unter „Rechte der Rollen“.")
}
