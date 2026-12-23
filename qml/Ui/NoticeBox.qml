import QtQuick
import QtQuick.Layouts
import QtQuick.Shapes
import QTmux

// Kasten mit Rand in der Farbe seiner Bedeutung (QTMUX-187): „severe“ und „warn“ mit Warnzeichen, „info“ mit i,
// „plain“ ohne Zeichen (Rand `accent`). Gehört auf `bgMain`; nur dort halten die Farben als Schrift den Vertrag
// (`tst_statuscolors`). Was darin steht, folgt unter dem Text.
Rectangle {
    id: box
    property string level: "info"
    property string title: ""
    property string text: ""
    property int count: 0                   // Zahl rechts neben dem Titel; 0 = keine
    default property alias items: column.data
    readonly property color tone: level === "severe" ? Theme.danger : level === "warn" ? Theme.warn
                                : level === "plain" ? Theme.accent : Theme.muted
    readonly property bool sign: level !== "plain"

    implicitWidth: 240
    implicitHeight: column.implicitHeight + 20
    radius: 8
    color: "transparent"
    border.width: 1
    border.color: level === "info" ? Theme.border : tone

    Shape {
        objectName: "noticeSign"
        visible: box.sign
        x: 12; y: 12
        width: 12; height: 12
        scale: 14 / 12
        transformOrigin: Item.TopLeft
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            fillColor: "transparent"
            strokeColor: box.tone
            strokeWidth: 1.3
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            PathSvg {
                path: box.level === "info" ? "M6 11 A5 5 0 1 1 6 1 A5 5 0 0 1 6 11 M6 5.5 V8.5 M6 3.4 V3.5"
                                           : "M6 1.2 L11.2 10.6 H0.8 Z M6 4.8 V7.2 M6 8.9 V9"
            }
        }
    }
    ColumnLayout {
        id: column
        x: box.sign ? 36 : 12
        y: 10
        width: parent.width - x - 12
        spacing: 8
        RowLayout {
            visible: box.title.length > 0 || box.text.length > 0
            Layout.fillWidth: true
            spacing: 8
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                Text {
                    objectName: "noticeTitle"
                    textFormat: Text.PlainText
                    visible: box.title.length > 0
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: box.title
                    color: box.level === "warn" || box.level === "severe" ? box.tone : Theme.textBright
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                }
                Text {
                    objectName: "noticeText"
                    textFormat: Text.PlainText
                    visible: box.text.length > 0
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: box.text
                    color: Theme.textBright
                    font.pixelSize: 13
                }
            }
            Text {
                objectName: "noticeCount"
                textFormat: Text.PlainText
                visible: box.count > 0
                Layout.alignment: Qt.AlignTop
                text: box.count
                color: box.level === "warn" || box.level === "severe" ? box.tone : Theme.textBright
                font.pixelSize: 13
                font.bold: true
            }
        }
    }
}
