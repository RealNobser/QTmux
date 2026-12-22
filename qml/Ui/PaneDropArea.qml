import QtQuick
import QTmux

// Dateien auf ein Pane ziehen (QTMUX-171): Hebt das Ziel hervor und gibt die Adressen an das
// Terminal. Schreibweise, Grenzen und Ablehnungen liegen in core/DropText.
//
// Reagiert nur auf das Ziehen von außen. Das Umordnen der Panes, die Auswahl und Klicks an das
// Programm laufen über Maus-Ereignisse, die eine DropArea nie bekommt.
DropArea {
    id: area
    property var term                    // TerminalItem dieses Panes
    property real radius: 0
    signal handled()                     // nach jedem Ablegen, auch einem abgelehnten

    // 🔑 Immer „Kopieren“: Bei „Verschieben“ dürfte der Dateimanager die Quelle danach löschen.
    onEntered: (drag) => {
        if (drag.hasUrls) drag.accept(Qt.CopyAction)
        else drag.accepted = false
    }
    onDropped: (drop) => {
        if (!drop.hasUrls || !area.term) { drop.accepted = false; return }
        drop.accept(Qt.CopyAction)
        area.term.dropUrls(drop.urls)
        area.handled()
    }

    Rectangle {
        objectName: "dropHighlight"
        anchors.fill: parent
        visible: area.containsDrag
        radius: area.radius
        color: Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.15)
        border.width: 2
        border.color: Theme.accent
    }
}
