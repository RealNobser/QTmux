import QtQuick
import QtQuick.Controls.Basic
import QTmux

// Häkchen-Zeile der Rollen-Dialoge (Entwurf Rollen-Hierarchie, Tafel 5): Kästchen 14 px,
// Radius 3, angehakt in `accent`; Text 13 px, eine Zeile, Mitte gekürzt (Pfade).
CheckBox {
    id: c
    property int elideMode: Text.ElideRight
    /// Mehrzeilig (Bestätigungen): Der Satz steht ganz da und wird auch ohne Häkchen nicht blasser.
    property bool wrap: false
    implicitHeight: wrap ? Math.max(19, contentItem.implicitHeight) : 19
    padding: 0
    spacing: 6
    checked: true
    // Tab bis zu einer Zeile unterhalb des Sichtbaren: Die Liste rollt mit.
    onActiveFocusChanged: if (c.activeFocus && c.ListView.view) c.ListView.view.positionViewAtIndex(c.row, ListView.Contain)
    property int row: -1
    indicator: Rectangle {
        x: c.leftPadding
        y: c.wrap ? 2 : (c.height - height) / 2
        width: 14; height: 14; radius: 3
        color: c.checked ? Theme.accent : "transparent"
        border.width: 1
        border.color: c.checked ? Theme.accent : (c.visualFocus ? Theme.accent : Theme.border)
        // Tastaturfokus: Ring mit Abstand, auch am angehakten Kästchen zu sehen (Q7).
        Rectangle {
            objectName: "focusRing"
            anchors.fill: parent
            anchors.margins: -2
            radius: 5
            color: "transparent"
            border.width: 1
            border.color: Theme.accent
            visible: c.visualFocus
        }
        Text {
            textFormat: Text.PlainText
            anchors.centerIn: parent
            visible: c.checked
            text: "✓"
            color: Theme.accentText
            font.pixelSize: 11
            font.bold: true
        }
    }
    contentItem: Text {
        textFormat: Text.PlainText
        leftPadding: c.indicator.width + c.spacing
        verticalAlignment: Text.AlignVCenter
        text: c.text
        wrapMode: c.wrap ? Text.Wrap : Text.NoWrap
        elide: c.wrap ? Text.ElideNone : c.elideMode
        color: Theme.textBright
        font.pixelSize: 13
        opacity: c.checked || c.wrap ? 1.0 : 0.6
    }
}
