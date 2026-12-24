import QtQuick

// Die Tastatur in einer Leiste (QTMUX-204, Entwurf „Tastatur und Vorleseprogramm“). Eine Leiste ist eine Station: Man
// betritt sie über die Befehlssuche oder ein eigenes Kürzel, nie mit Tab aus dem Terminal und nie mit einem Klick.
// Jeder Halt reicht seine Tasten hierher: `Keys.onPressed: (e) => { e.accepted = station.press(halt, e) }`, ebenso
// `released`. Ein Halt hat `trigger()` (wie ein Klick) und, wenn es einen Rechtsklick gibt, `rightClicked()`.
Item {
    id: station
    required property Item host             // die Leiste
    required property Item more             // ihr Mehr-Knopf
    property var stops: function() { return [] }    // alle Halte in der Reihenfolge der Leiste, auch verborgene
    property bool scoped: false             // die Leiste ist ein eigener Fokusbereich (ToolBar)
    property Item end: null                 // wohin „Ende“ springt, wenn es nicht der letzte Halt ist
    property bool acting: false             // gerade löst eine Taste aus: Ein Menü gibt den Fokus dann dem Knopf zurück
    property Item _pressed: null
    signal quit()                           // die Tastatur gehört wieder dem Terminal
    signal tabbed(bool forward)             // zur Nachbarstation

    function reachable() { return station.stops().filter(i => i.visible && i.enabled) }
    function go(item) { item.forceActiveFocus(Qt.TabFocusReason) }
    // Der Halt, der die Tastatur hat, auch wenn das Fenster gerade nicht aktiv ist: `focus`, nicht `activeFocus`. Ein
    // Fokusbereich merkt sich seinen Halt noch, wenn die Tastatur längst im Terminal ist; dann zählt der Bereich.
    function held() {
        if (station.scoped && !station.host.focus) return null
        return station.stops().find(i => i.focus) || null
    }
    // Mit Strg, Alt oder ⌘ löst eine Taste nichts aus.
    function plain(e) { return (e.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier)) === 0 }
    function activates(e) { return e.key === Qt.Key_Return || e.key === Qt.Key_Enter || e.key === Qt.Key_Space }
    // Wahr = betreten. `first`: wo es beginnt.
    function enter(first) {
        const all = station.reachable()
        const to = all.indexOf(first) >= 0 ? first : all[0]
        if (!to) return false
        station.go(to)
        return true
    }
    // Wahr = verbraucht.
    function press(item, e) {
        // 🔑 Ausgelöst wird beim LOSLASSEN, und nur, was hier gedrückt wurde. Beim Drücken bekäme das Loslassen, was
        // eben aufging: Ein Menü löste damit seine erste Zeile aus. Verbraucht wird die Taste immer, sonst sähe der
        // Knopf darunter nur das Drücken und bliebe unten.
        if (station.activates(e)) {
            if (!station.plain(e)) station._pressed = null
            else if (!e.isAutoRepeat) station._pressed = item
            return true
        }
        if (e.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier)) return false
        const all = station.reachable()
        const at = all.indexOf(item)
        switch (e.key) {
        case Qt.Key_Left: if (at > 0) station.go(all[at - 1]); return true
        case Qt.Key_Right: if (at < all.length - 1) station.go(all[at + 1]); return true
        case Qt.Key_Home: if (all.length > 0) station.go(all[0]); return true
        case Qt.Key_End:
            if (all.length > 0) station.go(all.indexOf(station.end) >= 0 ? station.end : all[all.length - 1])
            return true
        case Qt.Key_F10:
            if (!(e.modifiers & Qt.ShiftModifier)) return false
            // fallthrough
        case Qt.Key_Menu:
            if (item.rightClicked) item.rightClicked()
            return true
        case Qt.Key_Tab: case Qt.Key_Backtab:
            station._pressed = null     // auch wenn die Tastatur dabei stehen bleibt oder erst später geht
            station.tabbed(e.key === Qt.Key_Tab && !(e.modifiers & Qt.ShiftModifier))
            return true
        case Qt.Key_Escape: station._pressed = null; station.quit(); return true
        }
        return false
    }
    function released(item, e) {
        if (!station.activates(e)) return false
        if (e.isAutoRepeat) return true
        const mine = station._pressed === item
        station._pressed = null
        if (!mine || !station.plain(e) || !item.visible || !item.enabled) return true
        station.acting = true
        item.trigger()
        station.acting = false
        return true
    }
    // Die Tastatur wandert, auch ohne die Station: Klick, Dialog, Menü, anderes Fenster. Was gedrückt war, ist vergessen.
    // 🔑 Ein Popup gibt sie beim Schließen dorthin zurück, wo sie war, auch auf einen Halt, der inzwischen verborgen ist.
    Connections {
        target: station.Window.window
        function onActiveFocusItemChanged() {
            station._pressed = null
            station.lost()
        }
    }
    // Ein Halt verschwindet oder wird gesperrt (jeder meldet beides, ob er die Tastatur hat oder nicht). Verschwunden: Er
    // ist ins Menü gewandert, also weiter am Mehr-Knopf, sonst ins Terminal. Gesperrt: am nächsten Halt. Einen Durchlauf
    // später: Der Plan blendet mehrere Teile nacheinander um. 🔑 Qt lässt `focus` auf dem unsichtbaren Teil liegen; einem
    // gesperrten nimmt es nur `activeFocus`, und die Tasten gingen an die Leiste, wo sie niemand nimmt.
    function lost() { Qt.callLater(station._settle) }
    function _settle() {
        const at = station.held()
        if (!at || (at.visible && at.enabled)) return
        if (!station.host.visible) { station.quit(); return }
        if (!at.visible) {
            if (station.more.visible) station.go(station.more)
            else station.quit()
            return
        }
        const all = station.stops(), i = all.indexOf(at), ok = s => s.visible && s.enabled
        const to = all.slice(i + 1).find(ok) || all.slice(0, i).reverse().find(ok)
        if (to) station.go(to)
        else station.quit()
    }
}
