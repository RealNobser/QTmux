import QtQuick
import QtQuick.Layouts
import QTmux

// Eine Familie oder ein Projekt aus einer gespeicherten Sicht (QTMUX-210), das hier fehlt oder anders ist: Häkchen
// „übernehmen“, vorab ohne; darunter der Unterschied im Wortlaut und die Folgen. Gewählt steht immer alles offen da.
ColumnLayout {
    id: item
    required property var entry             // Zeile aus `SavedViews.preview().items`
    property bool chosen: false
    property bool open: false
    readonly property bool conflict: entry.match === "conflict"
    readonly property bool shows: open || chosen
    /// Gewählt, aber noch nicht ganz gezeigt.
    readonly property bool unread: chosen && !lines.complete
    signal toggled(bool on)
    objectName: "viewSetupItem"
    Layout.fillWidth: true
    spacing: 4

    component Words: Text {
        Layout.fillWidth: true
        Layout.leftMargin: 20
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        color: Theme.textBright
        font.pixelSize: 12
    }
    readonly property string headline: (entry.family ? qsTr("Familie „%1“") : qsTr("Projekt „%1“")).arg(entry.name) + ": "
        + (conflict ? qsTr("lässt sich nicht übernehmen") : entry.match === "missing" ? qsTr("fehlt hier, anlegen") : qsTr("ist hier anders, aus der Sicht übernehmen"))

    DialogCheck {
        id: check
        objectName: "viewSetupCheck"
        Layout.fillWidth: true
        wrap: true
        enabled: !item.conflict
        checked: item.chosen
        text: item.headline
        onToggled: {
            const on = checked
            checked = Qt.binding(() => item.chosen)
            item.toggled(on)
        }
    }
    Words {
        objectName: "viewSetupWeaker"
        visible: item.entry.weaker
        text: qsTr("Weniger Schutz: Danach gibt ein Agent die Auslieferung frei, nicht mehr Sie.")
        color: Theme.danger
    }
    Repeater {
        model: item.entry.conflicts || []
        Words { required property string modelData; objectName: "viewSetupConflict"; text: modelData; color: Theme.danger }
    }
    UpdateButton {
        objectName: "viewSetupDetails"
        visible: !item.shows && (item.entry.lines || []).length > 0
        role: "InText"
        singleHeight: 24
        wrapText: true
        Layout.leftMargin: 20
        Layout.fillWidth: true
        Layout.maximumWidth: Math.ceil(implicitWidth)
        text: qsTr("Einzelheiten zeigen")
        onClicked: item.open = true
    }
    ViewLines {
        id: lines
        visible: item.shows
        Layout.leftMargin: 20
        rows: item.shows ? item.entry.lines || [] : []
    }
    // Die Sätze stehen in der Folgenseite der Projekteinstellungen; hier wird sie nur nach ihnen gefragt.
    ConsequencesPage {
        id: sentences
        visible: false
        host: QtObject {
            readonly property string line: ""
            readonly property string monoFamily: ""
            function focusBack() {}
            function fill(text, values) { return text.replace(/%(\d)/g, (m, n) => values[n - 1] !== undefined ? String(values[n - 1]) : m) }
            function quoted(names) { return names.map(n => fill(qsTr("„%1“"), [n])).join(", ") }
            function people(uids) { return uids && uids.length === 1 ? qsTr("1 Sitzung") : qsTr("%1 Sitzungen").arg((uids || []).length) }
        }
    }
    function sentence(c) {
        const tasks = (c.tasks || []).slice(0, 8).map(t => t.label + " " + sentences.host.quoted([t.title]))
        const rest = (c.tasks || []).length - tasks.length
        return sentences.headline(c) + (tasks.length > 0 ? ": " + tasks.join(", ") : "") + (rest > 0 ? " " + qsTr("und %1 weitere").arg(rest) : "")
    }
    Repeater {
        model: item.shows ? item.entry.consequences || [] : []
        Words {
            required property var modelData
            objectName: "viewSetupConsequence"
            text: item.sentence(modelData)
            color: modelData.weight === "severe" ? Theme.danger : modelData.weight === "info" ? Theme.muted : Theme.textBright
        }
    }
    Repeater {
        model: item.shows ? item.entry.impact || [] : []
        Words { required property string modelData; objectName: "viewSetupImpact"; text: modelData }
    }
}
