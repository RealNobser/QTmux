import QtQuick
import QtQuick.Shapes

// Dreieck der Köpfe in der Seitenleiste (QTMUX-257): nach unten = offen, nach rechts = zu. Gezeichnet statt als
// Schriftzeichen, damit es in jeder Schrift gleich groß ist. Der Platz ist in beiden Lagen derselbe, darum springt beim
// Umschalten nichts. Nur Anzeige: Klick, Tastatur und Ansage gehören dem Kopf.
Item {
    id: mark
    property bool open: true
    required property color color
    property real size: 10      // die lange Seite
    implicitWidth: size
    implicitHeight: size
    Accessible.ignored: true
    Shape {
        width: 10
        height: 10
        anchors.centerIn: parent
        scale: mark.size / 10
        rotation: mark.open ? 90 : 0
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            fillColor: mark.color
            strokeColor: "transparent"
            strokeWidth: 0
            PathSvg { path: "M1.5 0 L8.5 5 L1.5 10 Z" }
        }
    }
}
