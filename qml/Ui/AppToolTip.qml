import QtQuick
import QtQuick.Controls.Basic
import QTmux

// Themen-ToolTip (QTMUX-101). Wie bei ThemedMenu/AppPopupBg gilt: Popups erben die
// Window-`palette` NICHT — ohne eigene Farben stünde im Dunkel-Modus dunkle Schrift auf
// dunklem Grund. Darum Hintergrund und Textfarbe explizit aus `Theme`.
ToolTip {
    id: control
    delay: 600          // beim blossen Überfahren soll nichts aufblitzen
    padding: 8
    // Reiner Text: Viele ToolTips zeigen Titel und Pfade von Programmen; Auszeichnung nutzt keiner.
    property int textFormat: Text.PlainText
    // Mehrzeilige Auskünfte (eine Zeile je Prüfschritt, je Sitzung) setzen den Deckel höher.
    property int maxLines: 4
    // Nicht über den Bildschirmrand hinaus laufen lassen; lange Pfade brechen um.
    contentItem: Text {
        text: control.text
        textFormat: control.textFormat
        color: Theme.textBright
        font.pixelSize: 12
        wrapMode: Text.WordWrap
        maximumLineCount: control.maxLines
        elide: Text.ElideMiddle          // Pfade in der Mitte kürzen, Anfang UND Ende bleiben lesbar
        width: Math.min(implicitWidth, 360)
    }
    background: AppPopupBg {}
    // Ein ToolTip nimmt nie einen Klick an, der einem Element darunter gilt. Qt hält Ereignisse,
    // die AUF einem Popup liegen, auch bei nicht modalen fest (QQuickPopupPrivate::blockInput
    // fragt popupItem->contains); mit dieser Maske enthält er keinen Punkt. Ein Klick schließt
    // ihn (closePolicy) und geht an das Element darunter.
    QtObject {
        id: noHit
        function contains(point: point): bool { return false }
    }
    onAboutToShow: if (contentItem.parent) contentItem.parent.containmentMask = noHit
}
