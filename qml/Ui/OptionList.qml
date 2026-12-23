pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QTmux

// Auswahl aus wenigen Möglichkeiten, die je einen Satz Erklärung brauchen (QTMUX-187): Kästen untereinander,
// der gewählte mit Rand in `accent`. EINE Station für Tab, darin wählen die Pfeiltasten.
// 🔑 `currentId` schreibt sie nie selbst, sie meldet nur `activated(id)`.
Control {
    id: list
    property var model: []           // [{id, title, sub}]
    property string currentId: ""
    property string accessibleName: ""
    signal activated(string id)

    focusPolicy: Qt.StrongFocus
    Accessible.role: Accessible.Grouping
    Accessible.name: accessibleName

    readonly property int currentIndex: model.findIndex(m => m.id === currentId)
    function step(by) {
        if (model.length === 0) return
        const to = Math.max(0, Math.min(model.length - 1, currentIndex + by))
        if (to !== currentIndex) activated(model[to].id)
    }
    Keys.onUpPressed: step(-1)
    Keys.onLeftPressed: step(-1)
    Keys.onDownPressed: step(1)
    Keys.onRightPressed: step(1)

    contentItem: ColumnLayout {
        spacing: 8
        Repeater {
            model: list.model
            delegate: Rectangle {
                id: opt
                required property var modelData
                required property int index
                readonly property bool on: list.currentId === modelData.id
                objectName: "option-" + modelData.id
                Layout.fillWidth: true
                implicitHeight: texts.implicitHeight + 20
                radius: 8
                color: "transparent"
                border.width: 1
                border.color: on ? Theme.accent : hover.hovered ? Theme.muted : Theme.border
                Accessible.role: Accessible.RadioButton
                Accessible.name: modelData.title
                Accessible.description: modelData.sub || ""
                Accessible.checkable: true
                Accessible.checked: on
                Accessible.onPressAction: choose()
                function choose() { if (!on) list.activated(modelData.id) }
                Rectangle {   // Fokusring am gewählten Kasten
                    objectName: "focusRing"
                    anchors.fill: parent
                    anchors.margins: -4
                    radius: 10
                    color: "transparent"
                    border.width: 2
                    border.color: Theme.accent
                    visible: list.visualFocus && (opt.on || (list.currentIndex < 0 && opt.index === 0))
                }
                Rectangle {   // Knopf: Form und Füllung, nicht nur Farbe
                    x: 12; y: 12
                    width: 14; height: 14; radius: 7
                    color: "transparent"
                    border.width: opt.on ? 4 : 1
                    border.color: opt.on ? Theme.accent : Theme.muted
                }
                ColumnLayout {
                    id: texts
                    x: 36; y: 10
                    width: parent.width - 48
                    spacing: 0
                    Text {
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        text: opt.modelData.title
                        color: Theme.textBright
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                        Accessible.ignored: true
                    }
                    Text {
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                        visible: text.length > 0
                        wrapMode: Text.Wrap
                        text: opt.modelData.sub || ""
                        color: Theme.muted
                        font.pixelSize: 13
                        Accessible.ignored: true
                    }
                }
                HoverHandler { id: hover; enabled: list.enabled }
                TapHandler {
                    enabled: list.enabled
                    onTapped: { list.forceActiveFocus(Qt.MouseFocusReason); opt.choose() }
                }
            }
        }
    }
}
