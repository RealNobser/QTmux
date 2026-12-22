pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QTmux

// Eine Zeile der Vorlage des Rollensatzes (CatRollensatz.qml): Rolle, Agent, Modell, Optionen. Meldet
// Änderungen und speichert nichts selbst. `fixedRole`: feste Rolle (Meta-Coordinator der Familie).
Rectangle {
    id: slot
    property string slotRole: ""
    property string slotAgent: ""
    property string slotModel: ""
    property string slotArgs: ""
    property string fixedRole: ""
    property string note: ""
    property var roles: []
    property var agentItems: []
    signal changed(string field, string value)
    signal removeRequested()

    Layout.fillWidth: true
    implicitHeight: slotCol.implicitHeight + 24
    radius: 10
    color: "transparent"
    border.width: 1
    border.color: Theme.border

    ColumnLayout {
        id: slotCol
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 12
        spacing: 8

        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Text {
                objectName: "slotFixedRole"
                textFormat: Text.PlainText
                visible: slot.fixedRole.length > 0
                Layout.fillWidth: true
                Layout.preferredWidth: 100
                leftPadding: 8
                text: slot.fixedRole
                color: Theme.textBright
                font.pixelSize: 13
                elide: Text.ElideRight
            }
            AppComboBox {
                objectName: "slotRole"
                visible: slot.fixedRole.length === 0
                Layout.fillWidth: true
                Layout.preferredWidth: 100
                textRole: "label"
                model: slot.roles
                currentIndex: slot.roles.findIndex(r => r.id === slot.slotRole)
                Accessible.name: qsTr("Rolle")
                onActivated: (i) => slot.changed("slotRole", slot.roles[i].id)
            }
            AppComboBox {
                objectName: "slotAgent"
                Layout.fillWidth: true
                Layout.preferredWidth: 100
                textRole: "name"
                model: slot.agentItems
                currentIndex: slot.agentItems.findIndex(a => a.id === slot.slotAgent)
                Accessible.name: qsTr("Agent")
                onActivated: (i) => slot.changed("slotAgent", slot.agentItems[i].id)
            }
            IconToolButton {
                objectName: "slotRemove"
                // Die feste Zeile lässt sich nicht entfernen; der Platz bleibt, damit die Spalten fluchten.
                opacity: slot.fixedRole.length === 0 ? 1 : 0
                enabled: slot.fixedRole.length === 0
                icon.source: "qrc:/icons/trash.svg"
                tip: qsTr("Zeile entfernen")
                Accessible.name: qsTr("Zeile entfernen")
                onClicked: slot.removeRequested()
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            DialogField {
                objectName: "slotModel"
                Layout.fillWidth: true
                Layout.preferredWidth: 100
                text: slot.slotModel
                placeholderText: qsTr("Modell (leer: das des Agenten)")
                Accessible.name: qsTr("Modell")
                onEditingFinished: slot.changed("slotModel", text.trim())
            }
            DialogField {
                objectName: "slotArgs"
                Layout.fillWidth: true
                Layout.preferredWidth: 100
                text: slot.slotArgs
                placeholderText: qsTr("Weitere Optionen")
                Accessible.name: qsTr("Weitere Optionen")
                onEditingFinished: slot.changed("slotArgs", text.trim())
            }
        }
        Text {
            objectName: "slotNote"
            textFormat: Text.PlainText
            visible: slot.note.length > 0
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            text: slot.note
            color: Theme.warn
            font.pixelSize: 12
        }
    }
}
