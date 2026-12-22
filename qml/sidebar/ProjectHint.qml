import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Shapes
import QTmux

// Hinweis „Projekt erkannt“ oben in der Seitenleiste (Entwurf Rollen-Hierarchie, Tafel 1,
// QTMUX-167, Stufe 2, Tranche 6): Rand 1 px gestrichelt in `border`, Radius 8, Innenabstand
// 5/8, Schrift 11 px; der Name kürzt mit „…“, „Ansehen …“ halbfett unterstrichen.
// Zeigt nur und meldet: Ob es ihn gibt und was der Klick öffnet, entscheidet Main.qml.
// 🔑 Öffnet nie selbst einen Dialog; ein Start mit Vorschlägen zeigt nur diesen Hinweis.
Item {
    id: hint

    property string name: ""
    // Der Vorschlag passt zu einem Projekt, das es schon gibt; `name` ist dann dessen Name.
    property bool joins: false
    signal viewRequested()
    // × am Band: Diese Vorschläge meldet es bis zum nächsten Start nicht mehr. Im Dialog stehen
    // sie weiter.
    signal dismissRequested()

    implicitHeight: 24
    Layout.fillWidth: true

    // Gestrichelter Rand mit QtQuick.Shapes (Entscheid 20 zum Entwurf). Die Linie liegt auf
    // halben Pixeln, sonst verschmiert sie über zwei Zeilen.
    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: Theme.border
            strokeWidth: 1
            strokeStyle: ShapePath.DashLine
            dashPattern: [3, 2]
            fillColor: hintHover.hovered ? Theme.sidebarHover : "transparent"
            PathRectangle {
                x: 0.5; y: 0.5
                width: hint.width - 1; height: hint.height - 1
                radius: 8
            }
        }
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 8
        anchors.rightMargin: 8
        spacing: 6
        Text {
            id: hintName
            textFormat: Text.PlainText
            objectName: "hintName"
            Layout.fillWidth: true
            text: (hint.joins ? qsTr("Passt zu Projekt: %1") : qsTr("Projekt erkannt: %1")).arg(hint.name)
            color: Theme.textBright
            font.pixelSize: 11
            elide: Text.ElideRight
            maximumLineCount: 1
        }
        Text {
            textFormat: Text.PlainText
            objectName: "hintView"
            text: qsTr("Ansehen …")
            color: Theme.textBright
            font.pixelSize: 11
            font.weight: Font.DemiBold
            font.underline: true
        }
        Item {
            objectName: "hintClose"
            Layout.preferredWidth: 16
            Layout.preferredHeight: 16
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Hinweis ausblenden")
            Accessible.onPressAction: hint.dismissRequested()
            Text {
                anchors.centerIn: parent
                text: "×"
                textFormat: Text.PlainText
                color: closeHover.hovered ? Theme.textBright : Theme.textDim
                font.pixelSize: 13
            }
            HoverHandler { id: closeHover }
            // Nimmt den Klick, sonst öffnete er zugleich den Dialog.
            TapHandler {
                gesturePolicy: TapHandler.WithinBounds
                onTapped: hint.dismissRequested()
            }
            AppToolTip {
                visible: closeHover.hovered
                text: qsTr("Bis zum nächsten Start ausblenden")
            }
        }
    }

    AppToolTip {
        objectName: "hintTip"
        textFormat: Text.PlainText
        visible: hintHover.hovered && !closeHover.hovered && hintName.truncated
        text: hintName.text
    }
    HoverHandler { id: hintHover; cursorShape: Qt.PointingHandCursor }
    TapHandler { onTapped: hint.viewRequested() }
}
