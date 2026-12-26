import QtQuick

// Hält fest, was in einer rollbaren Fläche zu sehen ist, während sich darüber etwas ändert (QTMUX-220): Kommt oben eine
// Karte dazu oder fällt eine weg, rollt die Fläche um denselben Betrag mit.
//
// `keep(change)` merkt sich die Lage der sichtbaren Einträge (Elemente mit `keepsPlace: true`), führt `change` aus und
// folgt dann dem obersten, den es noch gibt. Die Layouts rechnen erst beim nächsten Bild; darum hört der Halter auf die
// Lage dieses Eintrags und aller Elemente, in denen er liegt, und stellt nach, bevor das Bild gezeichnet wird. Er lässt los,
// sobald der Mensch selbst rollt, der Einbinder `release()` ruft oder eine Weile nichts mehr verrutscht.
// 🔑 Folgt ein zweites `keep` vor dem nächsten Bild, gelten die Lagen von vorhin weiter: Was eben dazukam, liegt bis dahin
// auf (0,0) seines Layouts und damit über allen anderen; als Halt zöge es die Fläche hinter sich her.
// Ganz oben gerollt hält er nichts fest: Dort bleibt der Anfang stehen, und Neues erscheint sichtbar.
QtObject {
    id: keeper
    required property Flickable area
    property Item anchor: null
    property real at: 0            // Lage von `anchor` in der Fläche, die er behalten soll
    property var chain: []
    property bool settling: false
    property var places: null      // [{ item, y }] vor der Änderung, bis das Layout gerechnet hat; danach null
    property real scrolledTo: 0

    function placeOf(item) { return item.mapToItem(area, 0, 0).y }
    function keep(change) {
        const seen = places !== null ? places : area.contentY > 0 ? visibleItems() : []
        release()
        places = seen
        scrolledTo = area.contentY
        letGo.restart()
        change()
        const next = seen.find(s => attached(s.item))
        if (!next) return
        anchor = next.item
        at = next.y
        chain = parentsOf(anchor)
        for (const p of chain) p.yChanged.connect(settle)
        area.contentHeightChanged.connect(settle)
    }
    function release() {
        letGo.stop()
        places = null
        if (!anchor && chain.length === 0) return
        for (const p of chain) if (p && p.yChanged) p.yChanged.disconnect(settle)
        area.contentHeightChanged.disconnect(settle)
        chain = []
        anchor = null
    }
    function settle() {
        if (!anchor || !attached(anchor)) return
        const off = placeOf(anchor) - at
        if (Math.abs(off) < 0.01) return
        const y = Math.max(0, Math.min(area.contentHeight - area.height, area.contentY + off))
        settling = true
        if (y !== area.contentY) area.contentY = y
        settling = false
        letGo.restart()
    }
    function attached(item) {
        for (let p = item; p; p = p.parent) if (p === area.contentItem) return item.visible
        return false
    }
    function parentsOf(item) {
        const out = []
        for (let p = item; p && p !== area.contentItem; p = p.parent) out.push(p)
        return out
    }
    // Zuerst, was mit seiner Oberkante im Bild steht, von oben nach unten; danach, was nur hineinragt.
    function visibleItems() {
        const inside = [], partly = []
        const walk = (item) => {
            for (const c of item.children) {
                if (!c.visible) continue
                const y = placeOf(c)
                const end = c.mapToItem(area, 0, c.height).y
                if (c.height > 0 && (end <= 0 || y >= area.height)) continue
                if (c.keepsPlace === true) (y >= 0 ? inside : partly).push({ item: c, y: y })
                walk(c)
            }
        }
        walk(area.contentItem)
        inside.sort((a, b) => a.y - b.y)
        partly.sort((a, b) => b.y - a.y)
        return inside.concat(partly)
    }

    property Timer letGo: Timer { interval: 400; onTriggered: keeper.release() }
    property Connections own: Connections {
        target: keeper.area
        // Jemand anderes hat gerollt, der Mensch oder das Programm.
        function onContentYChanged() {
            const by = keeper.area.contentY - keeper.scrolledTo
            keeper.scrolledTo = keeper.area.contentY
            if (keeper.settling) return
            // Flickable rundet eine krumme Stelle selbst, sobald sich die Höhe des Inhalts ändert. Das ist kein Rollen: Der
            // Halt bleibt und wandert um das Bruchstück mit.
            if (keeper.anchor && !keeper.area.moving && Math.abs(by) < 1 && Number.isInteger(keeper.area.contentY)) {
                keeper.at -= by
                if (keeper.places !== null) keeper.places = keeper.places.map(s => ({ item: s.item, y: s.y - by }))
                return
            }
            const left = keeper.places
            keeper.release()
            // Vor dem Layout ist damit nur alles um dasselbe Stück gewandert.
            if (left !== null && keeper.area.contentY > 0) {
                keeper.places = left.map(s => ({ item: s.item, y: s.y - by }))
                keeper.letGo.restart()
            }
        }
    }
    property Connections frame: Connections {
        target: keeper.area.Window.window
        function onAfterAnimating() { keeper.places = null }     // das Layout dieses Bildes ist gerechnet
    }
}
