import QtQuick
import QtQuick.Controls.Basic
import QTmux

// Gemeinsames der beiden Mehr-Menüs (QTMUX-204): Tasten, wohin die Tastatur danach gehört, und wann eine Zeile wirkt.
// Eine Zeile ist, was `key` hat; eine Trennlinie hat keinen.
ThemedMenu {
    id: root            // nicht „menu“: So heißt schon eine Eigenschaft jedes MenuItem, sie verdeckte die id
    required property var host          // die Leiste, mit `act(key)`; `var`, sonst wäre es ein Zyklus der Typen
    required property Item more         // der Mehr-Knopf
    property bool byKeyboard: false     // so geöffnet: dann geht der Fokus auf den Knopf zurück
    property Item _row: null            // Zeile mit der Tastatur; die Pfeiltasten setzen sie und die Maus beim Überfahren
    property string _chosen             // gewählte Zeile, ausgeführt erst nach dem Schließen
    signal leaving()                    // die Tastatur gehört wieder dem Terminal

    parent: root.more
    x: root.more.width - width
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent

    function toggle(keyboard) {
        if (root.visible) { root.close(); return }
        root.byKeyboard = keyboard
        root._chosen = ""
        root.open()
    }
    function choose(key) { root._chosen = key; root.close() }
    // Nächste sichtbare Zeile ab `from` in Richtung `dir`; auch Auskünfte sind ein Halt, damit sie vorgelesen werden.
    // 🔑 Selbst statt durch Qt: Das überspränge Auskünfte und bliebe im rollenden Menü auf verborgenen Zeilen stehen.
    function step(from, dir) {
        for (let i = from; i >= 0 && i < root.count; i += dir) {
            const row = root.itemAt(i)
            if (!row || row.key === undefined || !row.visible || !row.enabled) continue
            root.currentIndex = i
            root._row = row             // auch bei gleichem Index: `onClosed` hat sie vergessen
            row.forceActiveFocus(Qt.TabFocusReason)
            return true
        }
        return false
    }
    onCurrentIndexChanged: {
        const row = root.currentIndex >= 0 ? root.itemAt(root.currentIndex) : null
        if (row && row.key !== undefined) root._row = row
    }
    // Die Zeile unter der Tastatur wird gesperrt oder verschwindet (ein Zähler fällt auf 0): weiter an der nächsten.
    Connections {
        target: root._row
        function onVisibleChanged() { Qt.callLater(root._moveOn) }
        function onEnabledChanged() { Qt.callLater(root._moveOn) }
    }
    function _moveOn() {
        const row = root._row, i = root.currentIndex
        if (!root.opened || !row || (row.visible && row.enabled) || (i >= 0 && root.itemAt(i) !== row)) return
        for (let k = 0; k < root.count; ++k)
            if (root.itemAt(k) === row) { if (!root.step(k + 1, 1)) root.step(k - 1, -1); return }
    }
    onOpened: {
        if (root.byKeyboard) root.step(0, 1)
        else root.contentItem.forceActiveFocus()    // damit die Pfeiltasten auch nach der Maus hier ankommen
    }
    // 🔑 Erst schließen, dann handeln: Solange das Menü offen ist, holt der Wächter in ThemedMenu den Fokus
    // zurück, und was die Zeile öffnet (Liste, Dialog, Übersicht), bekäme die Tastatur nicht.
    onClosed: {
        const key = root._chosen
        root._chosen = ""
        root._row = null
        if (root.byKeyboard && root.more.visible) root.more.forceActiveFocus(Qt.TabFocusReason)
        else root.leaving()
        // Erst nach dem Zurückgeben, das selbst einen Durchlauf wartet: Der Dialog bekommt die Tastatur als Letzter.
        if (key.length > 0) Qt.callLater(root.host.act, key)
    }

    // Wie im Stil „Basic“, dazu die Tasten.
    contentItem: ListView {
        implicitHeight: contentHeight
        model: root.contentModel
        interactive: Window.window ? contentHeight + root.topPadding + root.bottomPadding > root.height : false
        clip: true
        currentIndex: root.currentIndex
        ScrollIndicator.vertical: ScrollIndicator {}
        Keys.onPressed: (e) => {
            switch (e.key) {
            case Qt.Key_Up: root.step((root.currentIndex < 0 ? root.count : root.currentIndex) - 1, -1); break
            case Qt.Key_Down: root.step(root.currentIndex + 1, 1); break
            case Qt.Key_Home: root.step(0, 1); break
            case Qt.Key_End: root.step(root.count - 1, -1); break
            default: return
            }
            e.accepted = true
        }
    }
}
