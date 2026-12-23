import QtQuick
import QtQuick.Shapes
import QTmux

// Kleines Warnzeichen neben einer Zeile (QTMUX-187), gezeichnet wie in `NoticeBox`. Seine Bedeutung steht immer
// auch im Text, darum schweigt es im Vorleseprogramm.
Item {
    id: sign
    property real size: 10
    property color tone: Theme.warn
    implicitWidth: size
    implicitHeight: size
    Accessible.ignored: true
    Shape {
        width: 12; height: 12
        scale: sign.size / 12
        transformOrigin: Item.TopLeft
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            fillColor: "transparent"
            strokeColor: sign.tone
            strokeWidth: 1.5
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            PathSvg { path: "M6 1.2 L11.2 10.6 H0.8 Z M6 4.8 V7.2 M6 8.9 V9" }
        }
    }
}
