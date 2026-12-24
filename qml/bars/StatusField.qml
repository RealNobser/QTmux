import QtQuick
import QtQuick.Controls.Basic
import QTmux

// Ein Feld der Statusleiste (Design 1a, Teil B): klickbar, mit Hover-Fläche und
// ToolTip, der die Aktion benennt.
Item {
    id: sf
    property string label
    property color labelColor: Theme.textDim
    property color dotColor: "transparent"
    property string tip
    property string fontFamily
    property bool clickable: true
    // Deckel für die Beschriftung; 0 = unbegrenzt (Vorgabe, für die kurzen Felder).
    // 🔑 Muss eine EIGENE Property sein und darf nicht aus `sf.width` gerechnet werden:
    // die Feldbreite entsteht ja aus `sfRow.implicitWidth`, also aus der Textbreite —
    // ein Rückgriff auf `sf.width` ist eine Bindungsschleife, und QML löst die mit 0 auf
    // (Symptom: die ganze Statusleiste bleibt leer).
    property real maxLabelWidth: 0
    signal clicked()
    signal rightClicked()

    implicitWidth: sfRow.implicitWidth + 14
    implicitHeight: 20

    Rectangle {
        anchors.fill: parent
        anchors.topMargin: 3
        anchors.bottomMargin: 3
        radius: 4
        color: (sfHover.hovered && sf.clickable) ? Theme.sidebarHover : "transparent"
    }
    Row {
        id: sfRow
        anchors.centerIn: parent
        spacing: 5
        Rectangle {
            id: sfDot
            visible: sf.dotColor !== "transparent"
            width: 7; height: 7; radius: 3.5
            color: sf.dotColor
            anchors.verticalCenter: parent.verticalCenter
        }
        Text {
            id: sfLabel
            textFormat: Text.PlainText   // Titel und Verzeichnis kommen von Programmen
            text: sf.label
            color: sf.labelColor
            font.pixelSize: 11
            font.family: sf.fontFamily
            anchors.verticalCenter: parent.verticalCenter
            // 🔑 Ohne diese zwei Zeilen malt ein langer Text ÜBER die Nachbarfelder:
            // `Layout.maximumWidth` an der Aufrufstelle begrenzt nur das Item, der Text
            // darin folgte dem nicht. Sichtbar wird das erst bei einem langen
            // Arbeitsverzeichnis — mit „~" bleibt der Fehler unentdeckt.
            elide: Text.ElideRight
            width: sf.maxLabelWidth > 0 ? Math.min(implicitWidth, sf.maxLabelWidth)
                                        : implicitWidth
        }
    }
    HoverHandler { id: sfHover; cursorShape: sf.clickable ? Qt.PointingHandCursor : Qt.ArrowCursor }
    TapHandler { onTapped: if (sf.clickable) sf.clicked() }
    TapHandler { acceptedButtons: Qt.RightButton; onTapped: sf.rightClicked() }
    AppToolTip { visible: sfHover.hovered && sf.tip.length > 0; text: sf.tip; textFormat: Text.PlainText }
}
