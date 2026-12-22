import QtQuick

// Wohin die Tastatur gehört, solange die Übersicht offen ist (QTMUX-168, Nachbesserung P2).
//
// Regel: EIN Ort entscheidet. Solange `active` gilt (die Übersicht ist offen), gehört die
// Tastatur der Übersicht (`target`), einem offenen Dialog bzw. Popup (`overlay`) oder einem der
// ausdrücklich erlaubten Bereiche (`allowed`: Befehlsfeld, Menüleiste). Landet der Fokus
// irgendwo sonst (verdecktes Terminal, Knopf der Hauptleiste nach Tab, Seitenleiste, nirgends
// nach dem Ende einer Sitzung …), holt die Wache ihn sofort zurück, noch bevor ein Zeichen
// ankommt. Nach dem Schließen der Übersicht tut sie nichts mehr; dann gilt wieder
// `focusActivePane()`.
QtObject {
    id: guard

    property Window hostWindow: null
    property bool active: false
    // Ebene der Dialoge und Popups dieses Fensters.
    property Item overlay: null
    property list<Item> allowed
    property Item target: null
    // Fragt den Zustand im Augenblick ab: Beim Schließen fällt der Fokus schon, während die
    // Bindung an `active` noch den alten Wert trägt.
    property var stillOpen: function() { return guard.active }
    // Wie oft die Wache den Fokus zurückgeholt hat (für Tests und Messung).
    property int redirects: 0

    function isInside(item, area) {
        for (let p = item; p; p = p.parent)
            if (p === area) return true
        return false
    }
    function check() {
        if (!guard.active || !guard.stillOpen() || !guard.hostWindow || !guard.target) return
        const f = guard.hostWindow.activeFocusItem
        if (!f || guard.isInside(f, guard.target)) return
        if (guard.overlay && guard.isInside(f, guard.overlay)) return
        for (let i = 0; i < guard.allowed.length; ++i)
            if (guard.isInside(f, guard.allowed[i])) return
        guard.redirects++
        guard.target.forceActiveFocus()
    }

    property Connections watcher: Connections {
        target: guard.hostWindow
        function onActiveFocusItemChanged() { guard.check() }
    }
    onActiveChanged: guard.check()
}
