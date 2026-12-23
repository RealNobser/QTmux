import QtQuick
import QtQuick.Controls.Basic
import QTmux

// Eingabefeld der Rollen-Dialoge (Entwurf Rollen-Hierarchie, Tafel 5): 28 px hoch, Rand 1 px
// `border`, Radius 6, Innenabstand 8, Schrift 13 px; mit Fokus Rand in `accent`.
TextField {
    id: f
    property bool faulty: false             // Eingabefehler: Rand in Gefahrenfarbe
    implicitHeight: 28
    leftPadding: 8
    rightPadding: 8
    topPadding: 0
    bottomPadding: 0
    verticalAlignment: TextInput.AlignVCenter
    font.pixelSize: 13
    color: Theme.textBright
    placeholderTextColor: Theme.textDim
    selectionColor: Theme.accent
    selectedTextColor: Theme.accentText
    selectByMouse: true
    background: Rectangle {
        radius: 6
        color: Theme.bgMain
        border.width: 1
        border.color: f.faulty ? Theme.danger : f.activeFocus ? Theme.accent : Theme.border
    }
}
