import QtQuick
import QtQuick.Controls.Basic
import QTmux

// Rechtsklick auf eine Gruppen-Kopfzeile der Seitenleiste: verschieben, umbenennen oder
// auflösen (QTMUX-42, seit QTMUX-83 Window-Gruppen). Das Menü zeigt nur und meldet; was ein
// Eintrag bewirkt, entscheidet der Besitzer (Main.qml) über die Signale. Die Instanz lebt
// in Main.qml und nicht in der Leiste: Ein anderer `parent` könnte ändern, wohin der Fokus
// nach dem Schließen geht (QTMUX-167, Stufe 2, Tranche 4).
ThemedMenu {
    id: root

    // Gruppe, auf deren Kopfzeile geklickt wurde; setzt der Öffnende vor popup().
    property string groupName: ""

    // dir: -1 = nach oben, +1 = nach unten.
    signal moveRequested(string name, int dir)
    signal renameRequested(string name)
    // Auflösen betrifft nur die Zuordnung — die Windows/Sessions laufen weiter.
    signal dissolveRequested(string name)

    // Gleiche Adresse wie window.icon in Main.qml. Der Wächter test_icons erfasst Aufrufe
    // von icon und iconSrc mit festem Namen; darum dieser Name und kein anderer. Nicht
    // `icon` genannt: Menu hat eine eigene Eigenschaft `icon`.
    function iconSrc(name) { return "qrc:/icons/" + name + ".svg" }

    AppMenuItem {
        text: qsTr("Gruppe nach oben")
        onTriggered: root.moveRequested(root.groupName, -1)
    }
    AppMenuItem {
        text: qsTr("Gruppe nach unten")
        onTriggered: root.moveRequested(root.groupName, 1)
    }
    MenuSeparator {}
    AppMenuItem {
        text: qsTr("Gruppe umbenennen …")
        onTriggered: root.renameRequested(root.groupName)
    }
    AppMenuItem {
        text: qsTr("Gruppe auflösen")
        // In-Window-Kontextmenü → App-Theme-Tönung (AppMenuItem-Vorgabe Theme.textBright),
        // NICHT Theme.menuIcon (folgt auf macOS dem System).
        icon.source: root.iconSrc("x")
        onTriggered: root.dissolveRequested(root.groupName)
    }
}
