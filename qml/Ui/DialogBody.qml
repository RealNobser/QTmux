import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// Inhalt eines Dialogs über seiner Knopfzeile (QTMUX-167/172): Reicht die Höhe des Fensters nicht,
// rollt nur er, die Knöpfe bleiben sichtbar. Liegt in einer ColumnLayout; seine Kinder ordnet er
// untereinander wie sie. Die Bildlaufleiste steht im Rand des Dialogs, der Inhalt bleibt gleich breit.
Item {
    id: body
    default property alias items: column.data
    property alias spacing: column.spacing
    readonly property bool interactive: flick.interactive

    Layout.fillWidth: true
    Layout.fillHeight: true
    Layout.minimumHeight: 0
    implicitHeight: column.implicitHeight

    Flickable {
        id: flick
        anchors.fill: parent
        contentWidth: width
        contentHeight: column.implicitHeight
        interactive: contentHeight > height + 0.5
        clip: interactive          // sonst schnitte er den Fokusring am Rand ab
        boundsBehavior: Flickable.StopAtBounds
        // Außerhalb des Flickable, das beschneidet, und nicht in der Spalte, die sie einsortierte.
        ScrollBar.vertical: ScrollBar {
            objectName: "bodyScrollBar"
            parent: body
            x: body.width + 5
            height: body.height
            policy: flick.interactive ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
        }

        ColumnLayout {
            id: column
            width: flick.width
        }
    }

    // Was den Tastaturfokus bekommt, rollt in Sicht.
    function reveal(item) {
        if (!item || !flick.interactive) return
        let inside = false
        for (let p = item; p; p = p.parent) if (p === column) { inside = true; break }
        if (!inside) return
        const top = item.mapToItem(column, 0, 0).y - 4, bottom = top + item.height + 8
        if (top < flick.contentY) flick.contentY = Math.max(0, top)
        else if (bottom > flick.contentY + flick.height)
            flick.contentY = Math.min(flick.contentHeight - flick.height, bottom - flick.height)
    }
    Connections {
        target: body.Window.window
        function onActiveFocusItemChanged() {
            Qt.callLater(function() { if (body.Window.window) body.reveal(body.Window.window.activeFocusItem) })
        }
    }
}
