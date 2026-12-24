import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Controls.impl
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
    // Eingeklappte Leiste: ein Knopf 40 × 36 mit Zeichen; den Satz tragen ToolTip und vorgelesener Name.
    property bool compact: false
    readonly property string sentence: (hint.joins ? qsTr("Passt zu Projekt: %1") : qsTr("Projekt erkannt: %1")).arg(hint.name)
    signal viewRequested()
    // × am Band: Diese Vorschläge meldet es bis zum nächsten Start nicht mehr. Im Dialog stehen
    // sie weiter.
    signal dismissRequested()
    signal menuOpened(var menu)

    implicitHeight: compact ? 36 : 24
    Layout.fillWidth: true

    // Gestrichelter Rand mit QtQuick.Shapes (Entscheid 20 zum Entwurf). Die Linie liegt auf
    // halben Pixeln, sonst verschmiert sie über zwei Zeilen.
    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: hint.compact ? Theme.muted : Theme.border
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

    IconImage {
        objectName: "hintIcon"
        visible: hint.compact
        anchors.centerIn: parent
        width: 18; height: 18
        source: "qrc:/icons/folder-plus.svg"
        sourceSize.width: 18
        sourceSize.height: 18
        color: Theme.textBright
    }
    RowLayout {
        visible: !hint.compact
        anchors.fill: parent
        anchors.leftMargin: 8
        anchors.rightMargin: 8
        spacing: 6
        Text {
            id: hintName
            textFormat: Text.PlainText
            objectName: "hintName"
            Layout.fillWidth: true
            text: hint.sentence
            color: Theme.textBright
            font.pixelSize: 11
            elide: Text.ElideRight
            maximumLineCount: 1
        }
        Text {
            textFormat: Text.PlainText
            objectName: "hintView"
            text: qsTr("Ansehen …")
            Layout.maximumWidth: hint.width * 0.6      // nur mit sehr breiten Zeichen erreicht
            elide: Text.ElideRight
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
        visible: hintHover.hovered && !closeHover.hovered && (hint.compact || hintName.truncated)
        text: hint.compact ? hint.spokenName : hint.sentence
    }
    readonly property string spokenName: qsTr("%1. Klick: ansehen").arg(hint.sentence)
    Accessible.role: Accessible.Button
    Accessible.name: spokenName
    Accessible.onPressAction: hint.viewRequested()
    HoverHandler { id: hintHover; cursorShape: Qt.PointingHandCursor }
    TapHandler { onTapped: hint.viewRequested() }
    // Eingeklappt fehlt das „×“; dasselbe bietet dort der Rechtsklick.
    TapHandler {
        enabled: hint.compact
        acceptedButtons: Qt.RightButton
        onTapped: { hint.menuOpened(hintMenu); hintMenu.popup() }
    }
    ThemedMenu {
        id: hintMenu
        objectName: "hintMenu"
        AppMenuItem { text: qsTr("Ansehen …"); icon.source: "qrc:/icons/folder-plus.svg"; onTriggered: hint.viewRequested() }
        AppMenuItem { text: qsTr("Bis zum nächsten Start ausblenden"); icon.source: "qrc:/icons/x.svg"; onTriggered: hint.dismissRequested() }
    }
}
