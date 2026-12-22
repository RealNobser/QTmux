import QtQuick
import QtQuick.Shapes
import QTmux

// Gestrichelter Rahmen (Entscheid 20: gestrichelte Ränder mit QtQuick.Shapes). Liegt über dem
// Inhalt und nimmt keine Maus an. `dashed: false` zeichnet durchgezogen.
Item {
    id: frame
    property color color: Theme.border
    property real lineWidth: 1.5
    property real radius: 10
    property bool dashed: true

    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: frame.color
            strokeWidth: frame.lineWidth
            fillColor: "transparent"
            strokeStyle: frame.dashed ? ShapePath.DashLine : ShapePath.SolidLine
            dashPattern: [3, 2]
            capStyle: ShapePath.FlatCap
            PathRectangle {
                x: frame.lineWidth / 2
                y: frame.lineWidth / 2
                width: frame.width - frame.lineWidth
                height: frame.height - frame.lineWidth
                radius: frame.radius
            }
        }
    }
}
