import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QTmux

// Eine Sicht wiederherstellen (QTMUX-210): erst die Vorschau, danach der Bericht. Ausgeführt wird genau das, was dasteht
// (`stamp`): Hat sich seither etwas geändert, geschieht nichts, und die neue Vorschau erscheint mit einem Satz dazu.
// Schutzeinstellungen stehen einzeln da, jede mit eigenem Häkchen, vorab ohne.
AppDialog {
    id: dlg
    width: parent ? Math.min(560, parent.width - 16) : 560
    height: parent ? Math.min(implicitHeight, parent.height - 16) : implicitHeight
    closePolicy: Popup.CloseOnEscape
    forgetFocus: true

    required property SavedViews views
    required property var agentItems      // Einträge von SessionModel::restoreReport; sie ändern sich noch nach dem Start
    required property var agentReason     // function(outcome)
    signal restored(var report)
    signal backRequested()

    property string viewId: ""
    property var info: ({})
    property var report: null
    property string message: ""
    property var allowed: []              // gewählte Schutzeinstellungen
    readonly property bool usable: info.ok === true
    readonly property bool anything: usable && (info.create > 0 || (lookCheck.checked && info.look.length > 0) || allowed.length > 0)
    // „Es läuft ein neues Gespräch“ (2, 3, 8) stimmt nicht, wenn die Startzeile ihr Gespräch selbst wählt (`codex resume --last`).
    readonly property var agentRows: report ? agentItems.filter(i => i.outcome > 1 && report.sessionIds.indexOf(i.sessionId) >= 0
                                                                && !([2, 3, 8].indexOf(i.outcome) >= 0 && report.ownTalk.indexOf(i.sessionId) >= 0)) : []

    title: report ? qsTr("Sicht wiederhergestellt") : qsTr("Sicht wiederherstellen")
    shownState: report ? "report" : "" + info.stamp + info.message

    function openFor(id) {
        viewId = id
        report = null
        message = ""
        allowed = []
        agentsCheck.checked = true
        lookCheck.checked = true
        info = views.preview(id, true)
        body.toTop()
        open()
        cancelButton.forceActiveFocus(Qt.TabFocusReason)
    }
    function allow(key, on) { allowed = allowed.filter(k => k !== key).concat(on ? [key] : []) }
    function run() {
        if (settling || !anything || report) return
        const r = views.restore(viewId, info.stamp, agentsCheck.checked, lookCheck.checked, allowed)
        restFocus()
        if (r.changed) {
            info = r.preview
            allowed = []                  // für den neuen Stand entscheidet der Mensch neu
            message = info.ok ? qsTr("Inzwischen hat sich etwas geändert. Bitte sehen Sie sich die Vorschau noch einmal an.") : ""
            settle()
        } else {
            message = ""
            report = r
            restored(r)
        }
        body.toTop()
        cancelButton.forceActiveFocus(Qt.TabFocusReason)
    }

    standardButtons: Dialog.NoButton
    focusTarget: cancelButton
    ownEnter: true
    buttonArea: buttonRow
    onEnterPressed: {
        for (const b of [cancelButton, restoreButton, backButton])
            if (b.activeFocus && b.visible && b.enabled) { b.clicked(); return }
    }

    ColumnLayout {
        id: parts
        width: dlg.availableWidth
        height: parent ? parent.height : implicitHeight
        spacing: buttonRow.height > 28 ? 6 : 14

        DialogBody {
            id: body
            objectName: "viewRestoreBody"
            Layout.minimumHeight: Math.min(implicitHeight, 28)
            pages: true
            spacing: 8
            component Line: Text {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: Theme.textBright
                font.pixelSize: 13
            }
            component Small: Line { font.pixelSize: 12; color: Theme.muted }
            component NoteRow: ColumnLayout {
                id: noteRow
                property string where: ""
                property string what: ""
                property bool strong: false
                Layout.fillWidth: true
                Layout.leftMargin: 8
                spacing: 0
                Small { visible: noteRow.where.length > 0; text: noteRow.where }
                Line { text: noteRow.what; font.pixelSize: 12; color: noteRow.strong ? Theme.danger : Theme.textBright }
            }

            Line {
                objectName: "viewRestoreMessage"
                visible: text.length > 0
                text: dlg.report ? "" : dlg.message.length > 0 ? dlg.message : dlg.usable ? "" : dlg.info.message || ""
                color: Theme.danger
            }
            Line {
                objectName: "viewRestoreName"
                visible: !dlg.report && !!dlg.info.name
                text: dlg.info.name || ""
                font.bold: true
            }
            Line {
                objectName: "viewRestoreCounts"
                visible: !dlg.report && dlg.usable
                text: qsTr("läuft noch: %1 · wird angelegt: %2 · nicht möglich: %3").arg(dlg.info.running || 0).arg(dlg.info.create || 0).arg(dlg.info.impossible || 0)
            }
            Small {
                visible: !dlg.report && dlg.usable
                text: qsTr("Was läuft, bleibt, wie es ist. Geschlossen wird nichts.")
            }
            // --- Bericht
            Line {
                objectName: "viewReportCounts"
                visible: !!dlg.report
                text: !dlg.report ? "" : [dlg.report.sessions === 0 ? qsTr("Es wurde keine Sitzung angelegt.")
                                          : dlg.report.sessions === 1 ? qsTr("Angelegt: 1 Sitzung.") : qsTr("Angelegt: %1 Sitzungen.").arg(dlg.report.sessions),
                                          dlg.report.running === 0 ? "" : dlg.report.running === 1 ? qsTr("1 Sitzung lief schon.") : qsTr("%1 Sitzungen liefen schon.").arg(dlg.report.running),
                                          dlg.report.settings === 0 ? "" : dlg.report.settings === 1 ? qsTr("1 Einstellung übernommen.") : qsTr("%1 Einstellungen übernommen.").arg(dlg.report.settings)]
                                         .filter(s => s.length > 0).join(" ")
            }
            Repeater {
                model: dlg.report ? dlg.report.failed.slice(0, 100) : []
                NoteRow { required property string modelData; objectName: "viewReportFailed"; what: modelData; strong: true }
            }
            Repeater {
                model: dlg.agentRows.slice(0, 100)
                NoteRow { required property var modelData; objectName: "viewReportAgent"; where: "#" + modelData.sessionId + " " + modelData.title; what: dlg.agentReason(modelData.outcome) }
            }
            // --- Gründe, in Vorschau und Bericht
            Repeater {
                model: (dlg.report ? dlg.report.notes : dlg.info.notes) || []
                NoteRow { required property var modelData; objectName: "viewNote"; where: modelData.where; what: modelData.text; strong: modelData.prevents }
            }
            Small {
                readonly property int more: (dlg.report ? dlg.report.moreNotes : dlg.info.moreNotes) || 0
                visible: more > 0
                text: qsTr("und %1 weitere").arg(more)
            }
            Small {
                objectName: "viewStructure"
                visible: !dlg.report && !!dlg.info.structure
                text: dlg.info.structure || ""
            }
            // --- Wahl
            DialogCheck {
                id: agentsCheck
                objectName: "viewAgents"
                visible: !dlg.report && dlg.usable && dlg.info.create > 0
                Layout.fillWidth: true
                wrap: true
                text: qsTr("Agenten mit ihrem Gespräch starten")
                onToggled: { dlg.message = ""; dlg.info = dlg.views.preview(dlg.viewId, checked) }
            }
            DialogCheck {
                id: lookCheck
                objectName: "viewLook"
                visible: !dlg.report && dlg.usable && dlg.info.look.length > 0
                Layout.fillWidth: true
                wrap: true
                text: qsTr("Aussehen und Bedienung übernehmen")
            }
            Repeater {
                model: lookCheck.visible ? dlg.info.look : []
                Small {
                    required property var modelData
                    objectName: "viewLookRow"
                    Layout.leftMargin: 20
                    text: modelData.text || modelData.label + ": " + modelData.here + " → " + modelData.there
                }
            }
            Small {
                visible: !dlg.report && dlg.usable && dlg.info.protection.length > 0
                Layout.topMargin: 4
                text: qsTr("Diese Einstellungen schützen Sie. Sie bleiben, wie sie sind, wenn Sie sie nicht einzeln wählen:")
            }
            Repeater {
                model: !dlg.report && dlg.usable ? dlg.info.protection : []
                DialogCheck {
                    required property var modelData
                    objectName: "viewProtection"
                    Layout.fillWidth: true
                    wrap: true
                    // Die Wahl steht in `allowed`, das Häkchen zeigt sie nur: Die Liste entsteht neu, sobald sich etwas ändert.
                    checked: dlg.allowed.indexOf(modelData.key) >= 0
                    text: modelData.label + ": " + modelData.here + " → " + modelData.there + (modelData.weaker ? " (" + qsTr("weniger Schutz") + ")" : "")
                    onToggled: dlg.allow(modelData.key, checked)
                }
            }
            Repeater {
                model: !dlg.report && dlg.usable ? dlg.info.unusable : []
                Small { required property string modelData; objectName: "viewUnusable"; text: modelData }
            }
        }
        Flow {
            id: buttonRow
            Layout.fillWidth: true
            layoutDirection: Qt.RightToLeft
            spacing: 8
            component RowButton: UpdateButton {
                singleHeight: 28
                wrapText: true
                width: Math.min(implicitWidth, dlg.availableWidth)
            }
            RowButton {
                id: restoreButton
                objectName: "viewRestoreNow"
                visible: !dlg.report && dlg.usable
                role: "Primary"
                text: qsTr("Wiederherstellen")
                enabled: dlg.anything && !dlg.settling
                onClicked: dlg.run()
            }
            RowButton {
                id: cancelButton
                objectName: "viewRestoreCancel"
                text: dlg.report || !dlg.usable ? qsTr("Schließen") : qsTr("Abbrechen")
                onClicked: dlg.close()
            }
            RowButton {
                id: backButton
                objectName: "viewRestoreBack"
                visible: !dlg.report
                text: qsTr("Andere Sicht …")
                onClicked: { dlg.close(); dlg.backRequested() }
            }
        }
    }
}
