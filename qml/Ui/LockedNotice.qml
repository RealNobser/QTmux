import QtQuick
import QtQuick.Controls.Basic
import QTmux

// Hinweis über der Terminalfläche: Aufbau oder Auftragsbuch ließen sich beim Start nicht laden (QTMUX-236, QTMUX-237).
// Er bleibt stehen, bis der Inhalt wieder da ist oder ein neuer Aufbau ihn ersetzt.
Rectangle {
    id: root
    /// `TaskBoard.notLoaded`.
    property var missing: ({})
    property real maxHeight: Infinity
    readonly property string cause: missing.structure || ""
    readonly property bool structure: cause.length > 0
    readonly property bool tasks: missing.tasks === true

    // QTmux schreibt die Datei nicht mehr, außer sie ist beschädigt oder leer.
    readonly property string kept: qsTr("Änderungen daran speichert QTmux jetzt nicht; der gespeicherte Stand bleibt erhalten.")
    readonly property string repair: qsTr("Beheben Sie die Ursache und starten Sie QTmux neu.")
    readonly property string renew: qsTr("Spielen Sie eine Sicherung ein und starten Sie QTmux neu, oder legen Sie den Aufbau neu an.")
    function lockedText() {
        return (structure && tasks ? qsTr("Ein anderes Programm hielt die Dateien beim Start gesperrt.")
                                   : qsTr("Ein anderes Programm hielt die Datei beim Start gesperrt.")) + " " + kept
    }
    function causeText() {
        switch (cause) {
        case "damaged":    return qsTr("Die Datei ist beschädigt. Bevor QTmux sie ersetzt, legt es eine Sicherung an.")
        case "empty":      return qsTr("Die Datei ist leer, ihr Inhalt womöglich verloren.")
        case "newer":      return qsTr("Die Datei stammt aus einer neueren Fassung von QTmux.") + " " + kept
        case "too-large":  return qsTr("Die Datei ist zu groß.") + " " + kept
        case "not-a-file": return qsTr("An der Stelle der Datei liegt etwas anderes.") + " " + kept
        case "no-access":  return qsTr("Die Datei ließ sich nicht lesen, vielleicht fehlt das Zugriffsrecht.") + " " + kept
        }
        return lockedText()
    }
    function whatToDo() {
        switch (cause) {
        case "damaged": case "empty": return renew
        case "newer": return qsTr("Starten Sie die neuere Fassung.")
        case "too-large": case "not-a-file": case "no-access": return repair
        }
        return qsTr("Starten Sie QTmux neu, um alles zu laden.")
    }
    function fullText() {
        const out = [causeText()]
        if (tasks && structure && cause !== "locked") out.push(qsTr("Die Datei der Aufträge hielt ein anderes Programm gesperrt."))
        if (missing.readOnly === true) out.push(qsTr("Agenten dürfen so lange über MCP nur lesen; Sie selbst bedienen alles wie gewohnt."))
        out.push(whatToDo())
        if (structure && cause !== "locked") out.push(qsTr("Datei: %1").arg(missing.path))
        return out.join(" ")
    }

    color: Theme.bgMain
    implicitHeight: Math.min(maxHeight, box.implicitHeight + 12)
    Accessible.role: Accessible.AlertMessage
    Accessible.name: box.title + " " + box.text

    // Ein langer Pfad oder eine breite Schrift nimmt dem Terminal nicht den Platz; der Rest rollt.
    Flickable {
        id: roll
        objectName: "lockedRoll"
        anchors.fill: parent
        contentHeight: box.implicitHeight + 12
        clip: true
        interactive: contentHeight > height
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { policy: roll.interactive ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff }

        NoticeBox {
            id: box
            x: 6; y: 6
            width: parent.width - 12
            level: "severe"
            title: root.structure && root.tasks ? qsTr("Familien, Projekte, Rollen und Aufträge sind nicht geladen.")
                 : root.tasks ? qsTr("Die Aufträge sind nicht geladen.")
                 : qsTr("Familien, Projekte und Rollen sind nicht geladen.")
            text: root.fullText()
        }
    }
}
