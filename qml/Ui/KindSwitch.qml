pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QTmux

// Umschalter zwischen wenigen kurzen Werten mit Rollenzeichen, etwa Test und Review (QTMUX-187). Anders als
// `SegmentedControl` mit der Tastatur zu bedienen: EINE Station für Tab, darin wählen die Pfeiltasten; für
// das Vorleseprogramm eine Gruppe aus Optionsfeldern.
// 🔑 `currentId` schreibt er nie selbst, er meldet nur `activated(id)`; sonst risse die Bindung des Aufrufers.
Control {
    id: sw
    property var model: []           // [{id, label, role}], role = Schlüssel für RoleGlyph oder leer
    property string currentId: ""
    property string accessibleName: ""
    signal activated(string id)

    implicitHeight: 28
    padding: 1
    focusPolicy: Qt.StrongFocus
    Accessible.role: Accessible.Grouping
    Accessible.name: accessibleName

    readonly property int currentIndex: model.findIndex(m => m.id === currentId)
    function step(by) {
        if (model.length === 0) return
        const to = Math.max(0, Math.min(model.length - 1, currentIndex + by))
        if (to !== currentIndex) activated(model[to].id)
    }
    Keys.onLeftPressed: step(-1)
    Keys.onUpPressed: step(-1)
    Keys.onRightPressed: step(1)
    Keys.onDownPressed: step(1)

    background: Rectangle {
        radius: 6
        color: Theme.bgMain
        border.width: 1
        border.color: Theme.border
        Rectangle {
            objectName: "focusRing"
            anchors.fill: parent
            anchors.margins: -4
            radius: 8
            color: "transparent"
            border.width: 2
            border.color: Theme.accent
            visible: sw.visualFocus
        }
    }
    contentItem: Row {
        Repeater {
            model: sw.model
            delegate: Rectangle {
                id: opt
                required property var modelData
                readonly property bool on: sw.currentId === modelData.id
                objectName: "kind-" + modelData.id
                width: line.implicitWidth + 24
                height: sw.availableHeight
                radius: 5
                color: on ? Theme.sidebarSelected : hover.hovered ? Theme.sidebarHover : "transparent"
                Accessible.role: Accessible.RadioButton
                Accessible.name: modelData.label
                Accessible.checkable: true
                Accessible.checked: on
                Accessible.onPressAction: choose()
                function choose() { if (!on) sw.activated(modelData.id) }
                Row {
                    id: line
                    anchors.centerIn: parent
                    spacing: 6
                    RoleGlyph {
                        anchors.verticalCenter: parent.verticalCenter
                        visible: path !== ""
                        role: opt.modelData.role || ""
                        size: 10
                        Accessible.ignored: true
                    }
                    Text {
                        textFormat: Text.PlainText
                        text: opt.modelData.label
                        color: Theme.textBright
                        font.pixelSize: 13
                        font.weight: opt.on ? Font.DemiBold : Font.Normal
                        Accessible.ignored: true
                    }
                }
                HoverHandler { id: hover; enabled: sw.enabled }
                TapHandler {
                    enabled: sw.enabled
                    onTapped: { sw.forceActiveFocus(Qt.MouseFocusReason); opt.choose() }
                }
            }
        }
    }
}
