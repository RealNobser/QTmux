import QtQuick
import QtQuick.Controls.Basic

// Hält den Tastaturfokus in einem offenen Dialog (QTMUX-167/172). Fenster, die entstehen oder
// verschwinden, während der Dialog offen ist (ein Rollensatz und seine Rücknahme, ein Agent per
// MCP), legen den Fokus ins Terminal des aktiven Panes; Enter und Esc gingen dann dorthin und
// könnten die Rückfrage eines eben gestarteten Agenten beantworten.
// 🔑 Regel: Solange der Dialog offen ist, landet kein Tastendruck dahinter, auch nicht, während
// er wartet (`waiting`). Dann liegt der Fokus auf `sink`, der jede Taste schluckt; die Felder
// sind in dieser Zeit gesperrt und könnten ihn nicht halten.
// Zurückgeholt wird sofort (nicht erst in der nächsten Runde der Ereignisschleife, sonst bliebe
// eine Lücke) und nur von Inhalt außerhalb der Overlay-Ebene: Popups über dem Dialog (auch ein
// nicht nativer Ordnerdialog) behalten ihn. Jeder AppDialog trägt ihn in seiner Fläche; ein Popup, das
// keiner ist, in der eigenen.
Item {
    id: guard
    property var popup: null      // der Dialog
    property Item target: null    // wohin der Fokus zurück soll, wenn er noch nirgends im Dialog lag
    property Item last: null      // wo er im Dialog zuletzt lag, und wie er dorthin kam (Fokusring)
    property int lastReason: Qt.OtherFocusReason
    property bool waiting: false  // der Dialog wartet: Tasten schlucken
    visible: false                // nimmt im Layout des Dialogs keinen Platz (auch keinen Abstand)

    Item {
        id: sink
        objectName: "focusSink"
        // Unsichtbare Items halten keinen Fokus; darum hängt die Senke am Popup, nicht am Wächter.
        parent: guard.popup && guard.popup.contentItem ? guard.popup.contentItem.parent : null
        Keys.onPressed: (e) => e.accepted = true
        Keys.onReleased: (e) => e.accepted = true
        Keys.onShortcutOverride: (e) => e.accepted = true
    }

    function regain() {
        if (!guard.popup || !guard.popup.visible) return
        const w = guard.Window.window
        const f = w ? w.activeFocusItem : null
        if (!f) return                       // Fenster nicht aktiv: nichts zu holen
        const overlay = guard.Overlay.overlay
        const own = guard.popup.contentItem ? guard.popup.contentItem.parent : null
        for (let p = f; p; p = p.parent) {
            if (p === own && f !== own && f !== sink) {
                guard.last = f
                guard.lastReason = f.focusReason !== undefined ? f.focusReason : Qt.OtherFocusReason
            }
            if (p === overlay) return
        }
        if (guard.waiting) sink.forceActiveFocus()
        else if (guard.last && guard.last.visible && guard.last.enabled) guard.last.forceActiveFocus(guard.lastReason)
        else if (guard.target) guard.target.forceActiveFocus()
        else if (own) own.forceActiveFocus()
    }
    // 🔑 Nach dem Warten bewusst nach `target`, nicht nach `last`: Dort lag meist der Hauptknopf, und
    // das nächste Enter liefe nach einem Fehlschlag sofort wieder los.
    onWaitingChanged: {
        if (!guard.popup || !guard.popup.visible) return
        if (guard.waiting) sink.forceActiveFocus()
        else if (guard.target) guard.target.forceActiveFocus()
    }

    Connections {
        target: guard.popup
        function onVisibleChanged() { if (!guard.popup.visible) guard.last = null }
    }
    Connections {
        target: guard.Window.window
        function onActiveFocusItemChanged() { guard.regain(); Qt.callLater(guard.regain) }
    }
}
