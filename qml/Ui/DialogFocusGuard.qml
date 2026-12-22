import QtQuick
import QtQuick.Controls.Basic

// Holt den Tastaturfokus in einen offenen Dialog zurück (QTMUX-167/172). Fenster, die entstehen
// oder verschwinden, während der Dialog offen ist (ein Rollensatz und seine Rücknahme, ein Agent
// per MCP), legen den Fokus ins Terminal des aktiven Panes; dann gingen Enter und Esc ins
// Terminal statt in den Dialog. Zurückgeholt wird nur, wenn der Fokus auf Inhalt außerhalb der
// Overlay-Ebene liegt: Popups über dem Dialog (auch ein nicht nativer Ordnerdialog) behalten ihn.
// Gehört in das contentItem des Dialogs (braucht Window und Overlay des Fensters).
Item {
    id: guard
    property var popup: null      // der Dialog
    property Item target: null    // wohin der Fokus zurück soll
    property bool active: true    // z. B. false, solange der Dialog wartet
    visible: false
    width: 0
    height: 0

    function regain() {
        if (!guard.popup || !guard.popup.opened || !guard.active || !guard.target) return
        const w = guard.Window.window
        const f = w ? w.activeFocusItem : null
        if (!f) return                       // Fenster nicht aktiv: nichts zu holen
        const overlay = guard.Overlay.overlay
        for (let p = f; p; p = p.parent)
            if (p === overlay) return
        guard.target.forceActiveFocus()
    }
    onActiveChanged: if (guard.active) Qt.callLater(guard.regain)

    Connections {
        target: guard.Window.window
        function onActiveFocusItemChanged() { Qt.callLater(guard.regain) }
    }
}
