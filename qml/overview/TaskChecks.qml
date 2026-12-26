pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QTmux

// Die Prüfschritte eines Auftrags (QTMUX-187, Entwurf Tafel 7): Stand, wer und wann, die Prüfanweisung zum
// Aufklappen. In der Übersicht, im Dialog „Ausnahme/Auslieferung“ und ohne Aufklapper im Flyout.
//
// `steps` wie `TaskBoard.checks`, dazu `who`: fertige Namen in der Sprache der Oberfläche. Was fehlt (das Flyout
// kennt nur Name und Stand), fällt weg. 🔑 Welche Anweisung offen ist, merkt sich der Aufrufer (`opened`,
// `toggled`): Verlässt der Auftrag die Liste und kommt wieder, steht es so da wie vorher.
ColumnLayout {
    id: list
    property var steps: []
    property bool expandable: true
    property var opened: ({})
    property color subColor: Theme.muted
    signal toggled(string gate)
    spacing: 8

    function stateWord(s) {
        switch (s.state) {
        case "passed": return qsTr("bestanden")
        case "flagged": return qsTr("beanstandet")
        case "waived": return qsTr("ausgenommen")
        case "open": return s.waitsFor > 0 ? qsTr("wartet auf Schritt %1").arg(s.waitsFor) : qsTr("offen")
        }
        return qsTr("Stand unbekannt")
    }
    function whoLine(s) {
        const at = s.atMs > 0 ? new Date(s.atMs).toLocaleString(Qt.locale(App.language), Locale.ShortFormat) : ""
        if (s.state === "waived") return at.length > 0 ? qsTr("von Ihnen, %1").arg(at) : ""
        if (s.noChecker === true) return qsTr("kein Prüfer im Projekt")
        return [(s.who || []).join(", "), at].filter(t => t.length > 0).join(" · ")
    }

    Repeater {
        model: KeyedListModel { keys: ["gate"]; items: list.steps }
        delegate: RowLayout {
            id: step
            required property var modelData
            required property int index
            readonly property string label: modelData.name || modelData.gate || ""
            readonly property string condition: list.stateWord(modelData)
            readonly property string who: list.whoLine(modelData)
            readonly property bool open: list.expandable && list.opened[modelData.gate] === true
            readonly property color tone: modelData.state === "passed" ? Theme.ok : modelData.state === "flagged" ? Theme.danger : Theme.muted
            objectName: "check-" + modelData.gate
            Layout.fillWidth: true
            spacing: 8
            Accessible.role: Accessible.ListItem
            // In einem Durchgang: Den Namen hat ein Mensch vergeben, ein „%3“ darin bleibt stehen.
            Accessible.name: [qsTr("Prüfschritt %1").arg(modelData.number || index + 1) + ": " + label, condition, who]
                                 .filter(t => t.length > 0).join(", ")

            Rectangle {
                Layout.alignment: Qt.AlignTop
                Layout.topMargin: 2
                implicitWidth: 14; implicitHeight: 14
                radius: 3
                color: "transparent"
                border.width: 1
                border.color: step.tone
                Text {
                    objectName: "checkSign"
                    anchors.centerIn: parent
                    textFormat: Text.PlainText
                    text: step.modelData.state === "passed" ? "✓" : step.modelData.state === "flagged" ? "✕" : step.modelData.state === "waived" ? "–"
                        : step.modelData.state === "open" ? "" : "?"
                    color: step.modelData.state === "passed" || step.modelData.state === "flagged" ? step.tone : list.subColor
                    font.pixelSize: 10
                    font.bold: true
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 1
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    Text {
                        textFormat: Text.PlainText
                        text: (step.modelData.number || step.index + 1) + "."
                        color: list.subColor
                        font.pixelSize: 12
                    }
                    RoleGlyph {
                        visible: path !== ""
                        role: step.modelData.kind === "test" ? "tester" : step.modelData.kind === "review" ? "reviewer" : ""
                        size: 10
                        Accessible.ignored: true
                    }
                    Text {
                        objectName: "checkName"
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        text: step.label
                        color: Theme.textBright
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                    }
                    Text {
                        objectName: "checkState"
                        textFormat: Text.PlainText
                        Layout.maximumWidth: Math.max(60, list.width * 0.45)
                        wrapMode: Text.Wrap
                        horizontalAlignment: Text.AlignRight
                        text: step.condition
                        color: step.modelData.state === "flagged" ? Theme.danger : list.subColor
                        font.pixelSize: 12
                    }
                }
                Text {
                    objectName: "checkWho"
                    textFormat: Text.PlainText
                    visible: text.length > 0
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: step.who
                    color: step.modelData.noChecker === true ? Theme.warn : list.subColor
                    font.pixelSize: 11
                }
                Text {
                    objectName: "checkFinding"
                    textFormat: Text.PlainText
                    visible: text.length > 0
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    maximumLineCount: 3
                    elide: Text.ElideRight
                    text: step.modelData.finding || ""
                    color: Theme.textBright
                    font.pixelSize: 12
                }
                UpdateButton {
                    objectName: "checkToggle"
                    visible: list.expandable && step.modelData.instructions !== undefined
                    Layout.leftMargin: -8
                    role: "InText"
                    singleHeight: 20
                    topPadding: 0; bottomPadding: 0
                    font.pixelSize: 11
                    Layout.fillWidth: true
                    Layout.maximumWidth: Math.ceil(implicitWidth)
                    wrapText: true
                    textAlign: Text.AlignLeft
                    // Hat der Mensch sie seit dem Urteil geändert, steht hier die alte; das muss man sehen.
                    readonly property string what: step.modelData.instructionsChanged === true ? qsTr("Prüfanweisung, nach der geurteilt wurde")
                                                                                             : qsTr("Prüfanweisung")
                    text: (step.open ? "▾ " : "▸ ") + what
                    Accessible.name: what + ", " + step.label
                    Accessible.checkable: true
                    Accessible.checked: step.open
                    onClicked: list.toggled(step.modelData.gate)
                }
                Text {
                    objectName: "checkInstructions"
                    textFormat: Text.PlainText
                    visible: step.open
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: (step.modelData.instructions || "").trim().length > 0 ? step.modelData.instructions
                          // Beurteilt und leer: Ob es damals keine gab oder das Buch die Kopie fallen ließ, weiß niemand mehr.
                          : step.modelData.asJudged === true ? qsTr("Zu diesem Urteil ist keine Prüfanweisung gespeichert.")
                          : qsTr("Ohne Prüfanweisung, nach eigenem Ermessen geprüft.")
                    color: Theme.textBright
                    font.pixelSize: 12
                }
            }
        }
    }
}
