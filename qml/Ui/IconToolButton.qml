import QtQuick
import QtQuick.Controls.Basic
import QTmux

// Toolbar-Knopf: zeigt ein SVG-Icon; Tönung folgt Hover/aktiv/Theme.
// Aus Main.qml herausgezogen (QTMUX-47, Schritt 1), damit Haupt- und
// Einstellungsfenster dieselbe Komponente nutzen.
ToolButton {
    id: tb
    property string tip: ""
    property bool active: false        // dauerhaft hervorgehoben (z. B. Server an)
    property color activeColor: Theme.accent
    // In einer Leiste über dem Terminal: Ein Klick nimmt ihm die Tastatur nicht. Vorgabe ist die Regel von Qt,
    // unter Windows und Linux nimmt ein Knopf den Fokus beim Klick (macOS: nur mit Tab).
    property bool keepsFocus: false
    Binding { target: tb; property: "focusPolicy"; value: Qt.NoFocus; when: tb.keepsFocus }
    display: AbstractButton.IconOnly
    icon.width: 18
    icon.height: 18
    icon.color: !tb.enabled ? Theme.border
              : tb.active ? tb.activeColor
              : tb.down ? Theme.accent
              : tb.hovered ? Theme.textBright : Theme.textDim
    implicitWidth: 36
    implicitHeight: 30
    Accessible.name: tb.tip
    background: Rectangle {
        radius: 6
        color: tb.down ? Theme.sidebarSelected
             : tb.hovered ? Theme.sidebarHover : "transparent"
    }
    // Nur mit der Tastatur zu erreichen, also zeigt der Ring immer Tastaturfokus.
    Rectangle {
        objectName: "focusRing"
        visible: tb.keepsFocus && tb.activeFocus
        anchors.fill: parent
        radius: 6
        color: "transparent"
        border.width: 2
        border.color: Theme.accent
    }
    ToolTip.visible: hovered && tip.length > 0
    ToolTip.delay: 600
    ToolTip.text: tip
}
