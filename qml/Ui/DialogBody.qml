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
    // Fläche für Meldungen: Nichts darin nimmt den Fokus. Darum rollen Bild auf und Bild ab sie von
    // überall im Dialog, und ändert sich ihr Umfang, steht sie wieder am Anfang.
    property bool messageArea: false
    // Bild auf und Bild ab rollen, auch wenn darin Knöpfe stehen.
    property bool pages: messageArea
    function toTop() { flick.contentY = 0 }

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

    onImplicitHeightChanged: if (messageArea) flick.contentY = 0
    function page(direction) {
        flick.contentY = Math.max(0, Math.min(flick.contentHeight - flick.height,
                                              flick.contentY + direction * Math.max(16, flick.height - 16)))
    }
    Shortcut {
        sequence: "PgUp"
        enabled: body.pages && body.visible && flick.interactive
        onActivated: body.page(-1)
    }
    Shortcut {
        sequence: "PgDown"
        enabled: body.pages && body.visible && flick.interactive
        onActivated: body.page(1)
    }

    // Was den Tastaturfokus bekommt, rollt in Sicht. Ein Knopf unter der Maus nicht: Er rückte beim Drücken unter dem
    // Zeiger weg, und der Klick ginge verloren. (`pressed` ist an Knöpfen ein Wahrheitswert, an Feldern ein Signal.)
    function reveal(item) {
        if (!item || !flick.interactive) return
        if (typeof item.pressed === "boolean" && item.focusReason === Qt.MouseFocusReason) return
        let inside = false
        for (let p = item; p; p = p.parent) {
            if (p === column) { inside = true; break }
            if (p !== item && p instanceof Flickable) item = p   // Feld, das selbst rollt: sein Rahmen zählt, nicht der lange Inhalt
        }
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
