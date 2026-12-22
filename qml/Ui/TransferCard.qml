import QtQuick
import QTmux

// Ein eingefügtes Bild ist unterwegs zum anderen Ende einer SSH-Sitzung (QTMUX-171), oder es liegt dort und
// steht nicht in der Eingabezeile. Fängt die Maus nur auf ihrer eigenen Fläche.
Rectangle {
    id: card
    property var term                    // TerminalItem dieses Panes
    readonly property bool running: !!term && term.transferRunning

    visible: !!term && term.transferText !== ""
    width: Math.min(parent.width - 16, 420)
    height: body.height + 16
    radius: 8
    color: Theme.bgElevated
    border.color: Theme.border
    border.width: 1

    component Link: Text {
        signal used()
        font.pixelSize: 11
        color: Theme.accent
        MouseArea { anchors.fill: parent; anchors.margins: -4; cursorShape: Qt.PointingHandCursor; onClicked: parent.used() }
    }

    MouseArea { anchors.fill: parent }   // kein Klick geht darunter ins Terminal

    Column {
        id: body
        x: 10; y: 8
        width: parent.width - 20
        spacing: 6
        Text {
            objectName: "transferText"
            width: parent.width
            wrapMode: Text.WrapAnywhere
            textFormat: Text.PlainText
            font.pixelSize: 11
            color: Theme.textBright
            text: card.term ? card.term.transferText : ""
        }
        Rectangle {
            visible: card.running
            width: parent.width
            height: 3
            radius: 1.5
            color: Theme.border
            Rectangle {
                objectName: "transferBar"
                height: parent.height
                radius: 1.5
                color: Theme.accent
                width: card.running ? parent.width * Math.max(0, card.term.transferPercent) / 100 : 0
            }
        }
        Row {
            spacing: 14
            Link { objectName: "transferCancel"; visible: card.running; text: qsTr("Abbrechen"); onUsed: card.term.cancelTransfer() }
            Link { objectName: "transferCopy"; visible: !!card.term && card.term.transferHasPath; text: qsTr("Pfad kopieren"); onUsed: card.term.copyTransferPath() }
            Link { objectName: "transferClose"; visible: !card.running; text: qsTr("Schließen"); onUsed: card.term.dismissTransfer() }
        }
    }
}
