import QtQuick

// Wohin die Tastatur gehört, solange die Übersicht offen ist (QTMUX-168, Nachbesserung P2).
//
// Regel: EIN Ort entscheidet. Solange `active` gilt (die Übersicht ist offen), gehört die
// Tastatur der Übersicht (`target`) oder einem offenen Dialog bzw. Popup; die liegen nicht in
// der Terminalfläche und bleiben unberührt. Landet der Fokus trotzdem in der Terminalfläche
// (Fenster wird aktiv, neuer Pane-Baum nach einem MCP-Aufruf, Befehlspalette, Schließen eines
// Berichts …), holt die Wache ihn sofort zurück, noch bevor ein Zeichen ankommt. Nach dem
// Schließen der Übersicht tut sie nichts mehr; dann gilt wieder `focusActivePane()`.
QtObject {
    id: guard

    property Window hostWindow: null
    property bool active: false
    // Fläche der Terminals; alles darin gilt als „verdecktes Terminal“.
    property Item terminalArea: null
    property Item target: null
    // Wie oft die Wache den Fokus zurückgeholt hat (für Tests und Messung).
    property int redirects: 0

    function isInside(item, area) {
        for (let p = item; p; p = p.parent)
            if (p === area) return true
        return false
    }
    function check() {
        if (!guard.active || !guard.hostWindow || !guard.target || !guard.terminalArea) return
        const f = guard.hostWindow.activeFocusItem
        if (f && guard.isInside(f, guard.terminalArea)) {
            guard.redirects++
            guard.target.forceActiveFocus()
        }
    }

    property Connections watcher: Connections {
        target: guard.hostWindow
        function onActiveFocusItemChanged() { guard.check() }
    }
    onActiveChanged: guard.check()
}
