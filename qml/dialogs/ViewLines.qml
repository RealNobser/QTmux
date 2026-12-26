import QtQuick
import QtQuick.Layouts
import QTmux

// Zeilen einer gespeicherten Sicht im Wortlaut (QTMUX-210): was gestartet wird, was in einem Projekt steht. Lange Listen
// kommen stückweise, denn eine fremde Datei kann Tausende nennen. `complete` heißt: Alles war da, nichts ist verschwiegen.
ColumnLayout {
    id: lines
    property var rows: []                   // {kind oder label, text oder here/there, count, strong}
    property int most: 40
    property int mostText: 20000            // Zeichen je Stück
    property int given: 0
    readonly property bool complete: given >= rows.length
    property string known: ""
    objectName: "viewLines"
    Layout.fillWidth: true
    spacing: 4

    function more() {
        let to = given, text = 0
        while (to < rows.length && to < given + most && (text === 0 || text < mostText)) {
            const r = rows[to++]
            text += (r.text || "").length + (r.here || "").length + (r.there || "").length
        }
        given = to
    }
    // Dieselben Zeilen noch einmal gerechnet: Was schon dastand, bleibt.
    onRowsChanged: {
        const now = JSON.stringify(rows)
        if (now === known) return
        known = now
        given = 0
        more()
    }

    component Words: Text {
        Layout.fillWidth: true
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        color: Theme.textBright
        font.pixelSize: 12
    }
    Repeater {
        model: lines.given
        delegate: ColumnLayout {
            id: row
            required property int index
            readonly property var line: lines.rows[index] || ({})
            readonly property bool pair: line.here !== undefined
            Layout.fillWidth: true
            spacing: 0
            Words {
                color: Theme.muted
                text: (row.line.kind || row.line.label || "") + (row.line.count > 1 ? " (" + qsTr("%1-mal").arg(row.line.count) + ")" : "")
            }
            Words {
                objectName: "viewLineText"
                visible: !row.pair
                Layout.leftMargin: 8
                text: row.line.text || ""
                color: row.line.strong ? Theme.danger : Theme.textBright
            }
            Words {
                objectName: "viewLineHere"
                visible: row.pair
                Layout.leftMargin: 8
                text: row.pair ? qsTr("hier:") + " " + row.line.here : ""
            }
            Words {
                objectName: "viewLineThere"
                visible: row.pair
                Layout.leftMargin: 8
                text: row.pair ? qsTr("Sicht:") + " " + row.line.there : ""
                color: row.line.strong ? Theme.danger : Theme.textBright
            }
        }
    }
    UpdateButton {
        objectName: "viewLinesMore"
        visible: !lines.complete
        singleHeight: 26
        wrapText: true
        Layout.maximumWidth: Math.ceil(implicitWidth)
        Layout.fillWidth: true
        text: qsTr("Weitere zeigen (%1)").arg(lines.rows.length - lines.given)
        onClicked: lines.more()
    }
}
