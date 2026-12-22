import QtQuick
import QtQuick.Shapes
import QTmux

// Aufklapper (Pfeil nach unten = offen, nach rechts = zu) für Projekt- und Familienkopf.
// Per Tab erreichbar, Leertaste und Enter schalten um.
Item {
    id: c
    property bool open: true
    signal toggled()
    implicitWidth: 16
    implicitHeight: 16
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Keys.onSpacePressed: c.toggled()
    Keys.onReturnPressed: c.toggled()
    Rectangle {
        anchors.fill: parent
        radius: 4
        color: hov.hovered ? Theme.sidebarHover : "transparent"
        border.width: c.activeFocus ? 1 : 0
        border.color: Theme.accent
    }
    Shape {
        x: 3; y: 3; width: 10; height: 10
        rotation: c.open ? 0 : -90
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: Theme.textBright
            strokeWidth: 1.6
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            PathSvg { path: "M2 3.5 L5 6.5 L8 3.5" }
        }
    }
    HoverHandler { id: hov }
    TapHandler { onTapped: c.toggled() }
}
