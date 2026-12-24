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
    property Item end: null                 // wohin „Ende“ springt, wenn es nicht der letzte Halt ist
    property bool acting: false             // gerade löst eine Taste aus: Ein Menü gibt den Fokus dann dem Knopf zurück
    property Item _pressed: null
    signal quit()                           // die Tastatur gehört wieder dem Terminal
    signal tabbed(bool forward)             // zur Nachbarstation

    function reachable() { return station.stops().filter(i => i.visible && i.enabled) }
    function go(item) { item.forceActiveFocus(Qt.TabFocusReason) }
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
        // 🔑 Ausgelöst wird beim LOSLASSEN, und nur, was hier gedrückt wurde. Beim Drücken bekäme das Loslassen, was
        // eben aufging: Ein Menü löste damit seine erste Zeile aus.
        case Qt.Key_Return: case Qt.Key_Enter: case Qt.Key_Space:
            if (!e.isAutoRepeat) station._pressed = item
            return true
        case Qt.Key_F10:
            if (!(e.modifiers & Qt.ShiftModifier)) return false
            // fallthrough
        case Qt.Key_Menu:
            if (item.rightClicked) item.rightClicked()
            return true
        case Qt.Key_Tab: case Qt.Key_Backtab:
            station.tabbed(e.key === Qt.Key_Tab && !(e.modifiers & Qt.ShiftModifier))
            return true
        case Qt.Key_Escape: station.quit(); return true
        }
        return false
    }
    function released(item, e) {
        if ([Qt.Key_Return, Qt.Key_Enter, Qt.Key_Space].indexOf(e.key) < 0) return false
        if (e.isAutoRepeat) return true
        const mine = station._pressed === item
        station._pressed = null
        if (!mine) return true
        station.acting = true
        item.trigger()
        station.acting = false
        return true
    }
    // Ein Halt mit Fokus verschwindet: Er ist ins Menü gewandert, also weiter am Mehr-Knopf; gibt es den nicht, ins
    // Terminal. Einen Durchlauf später: Der Plan blendet mehrere Teile nacheinander um. (Qt lässt den Fokus sonst auf
    // dem unsichtbaren Teil liegen.)
    function lost() { Qt.callLater(station._settle) }
    function _settle() {
        const w = station.host.Window.window, f = w ? w.activeFocusItem : null
        if (f && f.visible && f !== station.host && f !== w.contentItem) return     // schon woanders
        if (station.host.visible && station.more.visible) station.go(station.more)
        else station.quit()
    }
}
