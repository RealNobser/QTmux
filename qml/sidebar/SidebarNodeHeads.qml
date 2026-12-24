import QtQuick
import QTmux

// Mehrere Köpfe untereinander (QTMUX-168): über einem Abschnitt die Knoten ohne Fenster, die in der
// Ordnung davor stehen, und zuletzt sein eigener; hinter der letzten Kachel die übrigen. So hat
// jede Familie und jedes Projekt einen Kopf und ist ein Ziel zum Ablegen. Die Liste kommt aus
// `SidebarModel.heads()` bzw. `trailingHeads()`; die Datei zeigt nur und meldet.
Column {
    id: col
    property var heads: []
    property bool compact: false
    property bool narrow: false
    property string dropKey: ""
    property bool dropAllowed: false
    property string navKey: ""
    // Auskunft „wartet auf Sie“ je Knoten: (kind, id) → SidebarModel.waiting().
    property var waitingOf: function(kind, id) { return ({}) }

    signal toggleRequested(string kind, string nodeId)
    signal menuRequested(string kind, string nodeId)

    // Knoten unter einem y-Wert; leer = keiner.
    function keyAt(y) {
        for (let i = 0; i < rep.count; ++i) {
            const k = keyIn(rep.itemAt(i), y)
            if (k.length > 0) return k
        }
        return ""
    }
    function keyIn(h, y) { return h && h.visible && y >= h.y && y < h.y + h.height ? h.keyAt(y - h.y) : "" }
    function rowIn(h, key) { return h ? h.rowOf(key) : null }
    // Zeile eines Knotens (Anker für das Menü der Tastatur).
    function rowOf(key) {
        for (let i = 0; i < rep.count; ++i) {
            const r = rowIn(rep.itemAt(i), key)
            if (r) return r
        }
        return null
    }

    Repeater {
        id: rep
        // Nur die Anzahl: Ein neues Array baute bei jeder Änderung alle Köpfe neu auf.
        model: col.heads.length
        delegate: SidebarNodeHeader {
            required property int index
            width: col.width
            head: col.heads[index] || ({})
            compact: col.compact
            narrow: col.narrow
            dropKey: col.dropKey
            dropAllowed: col.dropAllowed
            navKey: col.navKey
            familyWait: head.firstOfFamily === true ? col.waitingOf("family", head.familyId) : ({})
            projectWait: (head.projectId || "").length > 0 ? col.waitingOf("project", head.projectId) : ({})
            onToggleRequested: (kind, id) => col.toggleRequested(kind, id)
            onMenuRequested: (kind, id) => col.menuRequested(kind, id)
        }
    }
}
