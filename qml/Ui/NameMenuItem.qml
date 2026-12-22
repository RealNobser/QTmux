import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Effects
import QTmux

// Menüeintrag für einen Namen aus fremder Hand (Gruppe, Shell, Plugin): wörtlich, als reiner Text.
// Das Standard-Label liest Auszeichnung und verschluckt „&“ und bietet dafür keine Eigenschaft;
// darum hier ein eigener Inhalt, gebaut nur aus öffentlichen Teilen.
//   - `label` ist der Name. `text` trägt ihn mit verdoppeltem „&“ für die native Menüleiste
//     (macOS), wo der eigene Inhalt nicht gezeichnet wird; der zugängliche Name bleibt unverdoppelt.
//   - Der Text ist selbst das contentItem und rückt mit `leftPadding` an Haken und Symbol vorbei:
//     Nur so treibt seine Breite die Breite des Menüs (Grund in ShortcutMenuItem.qml).
AppMenuItem {
    id: item
    property string label: ""
    text: item.label.replace(/&/g, "&&")
    Accessible.name: item.label

    readonly property real checkSpace: item.checkable && item.indicator ? item.indicator.width + item.spacing : 0
    readonly property bool hasIcon: item.icon.source.toString().length > 0

    contentItem: Text {
        objectName: "nameText"
        textFormat: Text.PlainText
        text: item.label
        font: item.font
        color: Theme.textBright
        elide: Text.ElideRight
        verticalAlignment: Text.AlignVCenter
        leftPadding: item.checkSpace + (item.hasIcon ? item.icon.width + item.spacing : 0)
        Image {
            x: item.checkSpace
            anchors.verticalCenter: parent.verticalCenter
            visible: item.hasIcon
            source: item.icon.source
            sourceSize.width: item.icon.width
            sourceSize.height: item.icon.height
            layer.enabled: true
            layer.effect: MultiEffect {
                // Schwarzes SVG erst auf Weiß heben, dann tönen (wie in AppComboBox).
                brightness: 1.0
                colorization: 1.0
                colorizationColor: item.icon.color
            }
        }
    }
}
