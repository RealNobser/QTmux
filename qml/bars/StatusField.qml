import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Controls.impl
import QTmux

// Ein Feld der Statusleiste: Zustandspunkt oder Zeichen, Text, dahinter eine leisere Angabe; Hover-Fläche und
// ToolTip. Sichtbar 20 hoch, die Klickfläche ist die ganze Leiste. Die Breite setzt die Leiste: bei den Anzeigen
// aus dem Plan (QTMUX-204), bei der Sitzung nach dem Rest. Hier wird sie nie aus dem Text zurückgerechnet
// (QTMUX-121: Feldbreite aus Textbreite und umgekehrt ist eine Schleife, die QML mit 0 auflöst).
Item {
    id: sf
    property string key                 // welche Anzeige („waiting“, „mcp“ …)
    property string label
    property string detail              // leiser hinter dem Text (Verzeichnis)
    property string iconName            // Zeichen vor dem Text; leer = keins
    property color iconColor: Theme.menuIcon
    property bool hasDot: false
    property color dotColor: Theme.muted
    property int iconSize: 12
    property bool important: false      // wichtige Anzeige: heller Text; ruhige stehen in `muted`
    property string name                // vorgelesen, in jeder Form gleich
    property string tip
    property string fontFamily
    property bool clickable: true
    property bool toggles: false        // Schalter: wird mit ein/aus vorgelesen
    property bool on: false
    // Deckel für `label`, 0 = keiner. Nur die Sitzung setzt ihn, alle anderen Texte sind gemessen.
    property real maxLabelWidth: 0
    property real maxDetailWidth: 0
    readonly property real labelWidth: sfLabel.implicitWidth
    readonly property alias hovered: sfHover.hovered
    property BarStation station: null   // Tasten der Leiste
    signal clicked()
    signal rightClicked()
    function trigger() { if (sf.clickable) sf.clicked() }
    Keys.onPressed: (e) => { e.accepted = sf.station !== null && sf.station.press(sf, e) }
    Keys.onReleased: (e) => { e.accepted = sf.station !== null && sf.station.released(sf, e) }
    onVisibleChanged: if (station) station.lost()

    implicitWidth: sfRow.implicitWidth + 14
    implicitHeight: 26

    Accessible.role: !sf.clickable ? Accessible.StaticText : sf.toggles ? Accessible.CheckBox : Accessible.Button
    Accessible.name: sf.name
    Accessible.checkable: sf.toggles && sf.clickable
    Accessible.checked: sf.toggles && sf.clickable && sf.on
    Accessible.focusable: true
    Accessible.onPressAction: sf.trigger()
    Accessible.onToggleAction: if (sf.clickable) sf.clicked()

    Rectangle {
        anchors.fill: parent
        anchors.topMargin: 3
        anchors.bottomMargin: 3
        radius: 4
        color: (sfHover.hovered && sf.clickable) ? Theme.sidebarHover : "transparent"
    }
    Rectangle {                             // nur mit der Tastatur: Ein Klick gibt nie Fokus
        objectName: "focusRing"
        visible: sf.activeFocus
        anchors.fill: parent
        anchors.topMargin: 3
        anchors.bottomMargin: 3
        radius: 4
        color: "transparent"
        border.width: 2
        border.color: Theme.accent
    }
    Row {
        id: sfRow
        anchors.centerIn: parent
        spacing: 4
        Rectangle {
            visible: sf.hasDot
            width: 8; height: 8; radius: 4
            color: sf.dotColor
            anchors.verticalCenter: parent.verticalCenter
            Accessible.ignored: true
        }
        IconImage {
            objectName: "fieldIcon"
            visible: sf.iconName.length > 0
            width: sf.iconSize; height: sf.iconSize
            source: sf.iconName.length > 0 ? "qrc:/icons/" + sf.iconName + ".svg" : ""
            sourceSize.width: sf.iconSize
            sourceSize.height: sf.iconSize
            color: sf.iconColor
            anchors.verticalCenter: parent.verticalCenter
            Accessible.ignored: true
        }
        Text {
            id: sfLabel
            textFormat: Text.PlainText   // Titel und Farbschema kommen von außen
            visible: sf.label.length > 0
            text: sf.label
            // Ruhiger Text wird überfahren heller: `muted` auf `sidebarHover` ist im dunklen Design zu schwach.
            color: sf.important || (sfHover.hovered && sf.clickable && Theme.dark) ? Theme.textBright : Theme.muted
            font.pixelSize: 11
            font.family: sf.fontFamily
            anchors.verticalCenter: parent.verticalCenter
            elide: Text.ElideRight
            width: sf.maxLabelWidth > 0 ? Math.min(implicitWidth, sf.maxLabelWidth) : implicitWidth
            Accessible.ignored: true
        }
        Text {
            objectName: "fieldDetail"
            textFormat: Text.PlainText
            visible: sf.detail.length > 0
            leftPadding: 8
            text: sf.detail
            color: Theme.muted
            font.pixelSize: 11
            font.family: sf.fontFamily
            anchors.verticalCenter: parent.verticalCenter
            elide: Text.ElideLeft        // nur falls ein Zeichen breiter ist als die anderen
            width: Math.min(implicitWidth, sf.maxDetailWidth)
            Accessible.ignored: true
        }
    }
    HoverHandler { id: sfHover; cursorShape: sf.clickable ? Qt.PointingHandCursor : Qt.ArrowCursor }
    TapHandler { onTapped: if (sf.clickable) sf.clicked() }
    TapHandler { acceptedButtons: Qt.RightButton; onTapped: sf.rightClicked() }
    AppToolTip { visible: sfHover.hovered && sf.tip.length > 0; text: sf.tip; textFormat: Text.PlainText; maxLines: 8 }
}
