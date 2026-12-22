import QtQuick
import QTmux

// Bildvorschau (QTMUX-171): Karte neben der Maus, solange die Link-Taste gehalten wird. Was gezeigt
// werden darf, entscheidet `TerminalItem`; hier liegt nur die Darstellung. Nicht bedienbar, fängt
// keine Maus.
Rectangle {
    id: card
    property var term                    // TerminalItem dieses Panes
    // In einem sehr niedrigen Pane bleibt für das Bild kein Platz; dann nur die Schrift.
    readonly property bool hasPicture: picture.implicitWidth > 0 && parent.height >= 110
    readonly property real maxPictureWidth: Math.max(60, Math.min(480, parent.width - 32))
    readonly property real maxPictureHeight: Math.max(30, Math.min(360, parent.height - 80))
    // Kleine Bilder in ihrer Größe, große eingepasst.
    readonly property real pictureScale: hasPicture
        ? Math.min(1, maxPictureWidth / picture.implicitWidth, maxPictureHeight / picture.implicitHeight) : 0

    visible: term && term.previewName !== ""
    width: Math.min(parent.width - 16, Math.max(hasPicture ? picture.implicitWidth * pictureScale : 0,
                                                Math.min(label.implicitWidth, maxPictureWidth),
                                                Math.min(info.implicitWidth, maxPictureWidth)) + 16)
    height: Math.min(parent.height, column.height + 16)
    clip: true
    // Unter der Zeile, sonst darüber; nie aus dem Pane hinaus.
    readonly property real wantedY: term ? term.previewAnchor.y + term.cellHeight + 6 : 0
    x: Math.max(8, Math.min(parent.width - width - 8, term ? term.previewAnchor.x + 12 : 0))
    y: wantedY + height <= parent.height - 8 ? wantedY
       : Math.max(0, Math.min(parent.height - height, Math.max(8, (term ? term.previewAnchor.y - term.cellHeight : 0) - height)))
    radius: 8
    color: Theme.bgElevated
    border.color: Theme.border
    border.width: 1

    Column {
        id: column
        x: 8; y: 8
        width: parent.width - 16
        spacing: 4
        PreviewPicture {
            id: picture
            objectName: "previewPicture"
            visible: card.hasPicture
            Binding on image { when: !!card.term; value: card.term ? card.term.previewImage : undefined }
            anchors.horizontalCenter: parent.horizontalCenter
            width: card.hasPicture ? implicitWidth * card.pictureScale : 0
            height: card.hasPicture ? implicitHeight * card.pictureScale : 0
        }
        Text {
            id: label
            objectName: "previewName"
            width: parent.width
            elide: Text.ElideMiddle
            maximumLineCount: 1
            textFormat: Text.PlainText
            font.pixelSize: 11
            font.bold: true
            color: Theme.textBright
            text: card.term ? card.term.previewName : ""
        }
        Text {
            id: info
            objectName: "previewInfo"
            width: parent.width
            wrapMode: Text.WordWrap
            textFormat: Text.PlainText
            font.pixelSize: 11
            color: Theme.textDim
            text: card.term ? card.term.previewText : ""
        }
    }
}
