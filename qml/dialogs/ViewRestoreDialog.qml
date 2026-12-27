import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QTmux

// Eine Sicht wiederherstellen (QTMUX-210): erst die Vorschau, danach der Bericht. Ausgeführt wird genau das, was dasteht
// (`stamp`): Hat sich seither etwas geändert, geschieht nichts, und die neue Vorschau erscheint mit einem Satz dazu.
// Schutzeinstellungen stehen einzeln da, jede mit eigenem Häkchen, vorab ohne. Ebenso Familien, Projekte und die Stufe der
// Rechte: Ohne Wahl bleibt, was hier gilt.
//
// 🔑 Kommt die Sicht von außen, steht im Wortlaut da, was sie startet und wohin sie sich verbindet, und ohne eigenes Häkchen
// darunter geht nichts. Es gilt genau für das, was dasteht (`confirmedStamp`), und erst, wenn alles gezeigt ist.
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
    signal folderRequested(var done)      // done(Pfad), sobald der Mensch einen Ordner gewählt hat

    property string viewId: ""
    property var info: ({})
    property var report: null
    property string message: ""
    property var allowed: []              // gewählte Schutzeinstellungen
    property var rules: []                // Ordner: {from, to}
    property var families: []             // gewählt zum Übernehmen
    property var projects: []
    property bool takeRights: false
    property string confirmedStamp: ""
    property int itemsGiven: 30
    readonly property bool usable: info.ok === true
    readonly property var items: usable ? info.items : []
    readonly property bool anything: usable && (info.create > 0 || (lookCheck.checked && info.look.length > 0) || allowed.length > 0 || info.adopt > 0 || info.takeRights)
    // Gewähltes steht ganz da. Aus dem jetzigen Bestand gerechnet: Eine Ordnerregel nimmt Einträge weg und verschiebt sie.
    readonly property bool itemsShown: {
        for (let i = 0; i < items.length; ++i) {
            if (!chosen(items[i])) continue
            const row = i < setupRows.count ? setupRows.itemAt(i) : null
            if (!row || row.unread) return false
        }
        return true
    }
    readonly property bool allShown: effects.complete && itemsShown
    readonly property bool confirmed: usable && allShown && confirmedStamp === info.stamp
    readonly property bool ready: anything && info.problem.length === 0 && allShown && (!info.mustConfirm || confirmed)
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
        rules = []
        itemsGiven = 30
        agentsCheck.checked = true
        lookCheck.checked = true
        forget()
        renew()
        body.toTop()
        open()
        cancelButton.forceActiveFocus(Qt.TabFocusReason)
    }
    // Bestätigt ist, was beim Bestätigen gewählt war.
    function allow(key, on) {
        allowed = allowed.filter(k => k !== key).concat(on ? [key] : [])
        confirmedStamp = ""
    }
    function forget() { allowed = []; families = []; projects = []; takeRights = false; confirmedStamp = "" }
    function choice() { return { rules: rules, families: families, projects: projects, rights: takeRights, confirmed: confirmedStamp } }
    function renew() {
        info = views.preview(viewId, agentsCheck.checked, choice())
        // Was eine Ordnerregel zum Konflikt macht, ist nicht mehr gewählt: Übernommen würde es nicht, und abwählen ließe es sich nicht.
        const lost = (info.items || []).filter(e => e.match === "conflict" && chosen(e))
        if (lost.length === 0) return
        families = families.filter(id => !lost.some(e => e.family && e.id === id))
        projects = projects.filter(id => !lost.some(e => !e.family && e.id === id))
        renew()
    }
    function chosen(e) { return (e.family ? families : projects).indexOf(e.id) >= 0 }
    // Ein Projekt nimmt seine Familie mit, wenn es sie hier nicht gibt; ohne sie bleibt auch das Projekt weg.
    function choose(e, on) {
        message = ""
        const change = (list, id, add) => list.filter(x => x !== id).concat(add ? [id] : [])
        if (e.family) {
            families = change(families, e.id, on)
            if (!on) projects = projects.filter(id => !items.some(x => !x.family && x.id === id && x.needsFamily === e.id))
        } else {
            projects = change(projects, e.id, on)
            if (on && e.needsFamily) families = change(families, e.needsFamily, true)
        }
        renew()
    }
    function setRule(from, to) {
        message = ""
        rules = rules.filter(r => r.from !== from).concat([{ from: from, to: to }])
        renew()
        if (info.ruleProblem) {           // eine Regel, die nicht geht, bleibt nicht stehen
            message = info.ruleProblem
            rules = rules.filter(r => r.from !== from)
            renew()
        }
    }
    function dropRule(from) { message = ""; rules = rules.filter(r => r.from !== from); renew() }
    function run() {
        if (settling || !ready || report) return
        const r = views.restore(viewId, info.stamp, agentsCheck.checked, lookCheck.checked, allowed, choice())
        restFocus()
        if (r.changed) {
            forget()                      // für den neuen Stand entscheidet der Mensch neu
            renew()
            message = info.ok ? qsTr("Inzwischen hat sich etwas geändert. Bitte sehen Sie sich die Vorschau noch einmal an.") : ""
            settle()
        } else if (!r.done) {
            info = r.preview
            confirmedStamp = ""
            message = r.failed || qsTr("Bitte bestätigen Sie zuerst, was geschehen soll.")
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
                text: dlg.report ? "" : dlg.message.length > 0 ? dlg.message : !dlg.usable ? dlg.info.message || "" : dlg.info.problem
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
            // --- von außen: was geschähe, im Wortlaut
            NoticeBox {
                objectName: "viewOutside"
                visible: !dlg.report && dlg.usable && dlg.info.outside
                Layout.fillWidth: true
                level: "warn"
                color: Theme.bgMain
                title: qsTr("Diese Sicht kommt aus einer Datei oder von einer anderen Installation")
                text: qsTr("Sie kann Programme starten, Agenten Anweisungen geben und sich mit anderen Rechnern verbinden. Stellen Sie sie nur wieder her, wenn Sie wissen, woher sie stammt.")
            }
            Line {
                visible: effects.visible
                font.bold: true
                text: qsTr("Das geschieht beim Wiederherstellen:")
            }
            ViewLines {
                id: effects
                objectName: "viewEffects"
                visible: !dlg.report && dlg.usable && rows.length > 0
                Layout.leftMargin: 8
                rows: dlg.usable && !dlg.report ? dlg.info.effects : []
            }
            Line {
                objectName: "viewTalk"
                visible: text.length > 0
                text: (dlg.report ? dlg.report.talk : dlg.info.talk) || ""
                font.pixelSize: 12
            }
            // --- Ordner, die es hier nicht gibt
            Line {
                objectName: "viewMissingTitle"
                visible: missingRows.count > 0 || ruleRows.count > 0
                Layout.topMargin: 4
                font.bold: true
                text: missingRows.count > 0 ? qsTr("Diese Ordner gibt es hier nicht:") : qsTr("Ersetzte Ordner:")
            }
            Repeater {
                id: ruleRows
                model: !dlg.report && dlg.usable ? dlg.info.rules : []
                ColumnLayout {
                    id: rule
                    required property var modelData
                    objectName: "viewRule"
                    Layout.fillWidth: true
                    Layout.leftMargin: 8
                    spacing: 2
                    Line { font.pixelSize: 12; text: rule.modelData.from + " → " + rule.modelData.to }
                    UpdateButton {
                        objectName: "viewRuleDrop"
                        role: "InText"
                        singleHeight: 24
                        wrapText: true
                        Layout.fillWidth: true
                        Layout.maximumWidth: Math.ceil(implicitWidth)
                        text: qsTr("Nicht ersetzen")
                        onClicked: { cancelButton.forceActiveFocus(Qt.TabFocusReason); dlg.dropRule(rule.modelData.from) }
                    }
                }
            }
            Repeater {
                id: missingRows
                model: !dlg.report && dlg.usable ? dlg.info.missing.length : 0
                ColumnLayout {
                    id: gap
                    required property int index
                    readonly property var group: dlg.info.missing ? dlg.info.missing[index] || ({}) : ({})
                    readonly property string beginning: group.beginning || ""
                    onBeginningChanged: { fromField.text = beginning; toField.text = "" }
                    objectName: "viewMissing"
                    Layout.fillWidth: true
                    Layout.leftMargin: 8
                    spacing: 4
                    Line {
                        objectName: "viewMissingFolders"
                        font.pixelSize: 12
                        text: (gap.group.folders || []).join("\n") + (gap.group.more > 0 ? "\n" + qsTr("und %1 weitere").arg(gap.group.more) : "")
                    }
                    Small { text: qsTr("Diesen Anfang des Pfads …") }
                    DialogField {
                        id: fromField
                        objectName: "viewRuleFrom"
                        Layout.fillWidth: true
                        Component.onCompleted: text = gap.beginning
                        Accessible.name: qsTr("Alter Anfang des Pfads")
                    }
                    Small { text: qsTr("… überall durch diesen ersetzen, auch in den Projekten:") }
                    DialogField {
                        id: toField
                        objectName: "viewRuleTo"
                        Layout.fillWidth: true
                        placeholderText: qsTr("Ordner auf diesem Rechner")
                        Accessible.name: qsTr("Neuer Anfang des Pfads")
                    }
                    Flow {
                        Layout.fillWidth: true
                        spacing: 8
                        UpdateButton {
                            objectName: "viewRuleApply"
                            singleHeight: 26
                            wrapText: true
                            width: Math.min(implicitWidth, parent.width)
                            text: qsTr("Ersetzen")
                            enabled: fromField.text.trim().length > 0 && toField.text.trim().length > 0
                            onClicked: { const a = fromField.text.trim(), b = toField.text.trim(); cancelButton.forceActiveFocus(Qt.TabFocusReason); dlg.setRule(a, b) }
                        }
                        UpdateButton {
                            objectName: "viewRuleChoose"
                            singleHeight: 26
                            wrapText: true
                            width: Math.min(implicitWidth, parent.width)
                            text: qsTr("Ordner wählen …")
                            onClicked: dlg.folderRequested((path) => { toField.text = path })
                        }
                    }
                }
            }
            Small {
                visible: !dlg.report && dlg.usable && dlg.info.moreMissing > 0
                text: qsTr("und %1 weitere").arg(dlg.info.moreMissing || 0)
            }
            Small {
                objectName: "viewUntouched"
                visible: !dlg.report && dlg.usable && dlg.info.untouched.length > 0
                text: dlg.usable ? qsTr("Hier steht weiter der alte Ordner; QTmux ändert Programme, Startzeilen und Schlüssel nicht:") + "\n" + dlg.info.untouched.join("\n") : ""
            }
            // --- Familien und Projekte
            Line {
                objectName: "viewSetupTitle"
                visible: !dlg.report && dlg.items.length > 0
                Layout.topMargin: 4
                font.bold: true
                text: qsTr("Familien und Projekte, die hier fehlen oder anders sind:")
            }
            Small {
                visible: !dlg.report && dlg.items.length > 0
                text: qsTr("Ohne Häkchen bleibt, was hier gilt. Was es nur hier gibt, bleibt immer.")
            }
            Repeater {
                id: setupRows
                model: dlg.report ? 0 : Math.min(dlg.itemsGiven, dlg.items.length)
                ViewSetupItem {
                    id: setupItem
                    required property int index
                    entry: dlg.items[index] || ({ name: "", match: "conflict" })
                    chosen: (dlg.families, dlg.projects, dlg.chosen(entry))
                    onToggled: (on) => dlg.choose(entry, on)
                }
            }
            UpdateButton {
                objectName: "viewSetupMore"
                visible: !dlg.report && dlg.items.length > dlg.itemsGiven
                singleHeight: 26
                wrapText: true
                Layout.fillWidth: true
                Layout.maximumWidth: Math.ceil(implicitWidth)
                text: qsTr("Weitere zeigen (%1)").arg(dlg.items.length - dlg.itemsGiven)
                onClicked: dlg.itemsGiven += 30
            }
            FirstSetupNote {
                objectName: "viewFirstSetup"
                visible: enforces && !dlg.report && dlg.usable && dlg.info.adopt > 0
            }
            DialogCheck {
                id: rightsCheck
                objectName: "viewRights"
                readonly property var row: dlg.usable && dlg.info.rights.here !== undefined ? dlg.info.rights : null
                visible: !dlg.report && !!row && row.possible
                Layout.fillWidth: true
                wrap: true
                checked: dlg.takeRights
                text: row ? qsTr("Rechte der Rollen") + ": " + row.here + " → " + row.there + (row.weaker ? " (" + qsTr("weniger Schutz") + ")" : "") : ""
                onToggled: { dlg.takeRights = checked; checked = Qt.binding(() => dlg.takeRights); dlg.message = ""; dlg.renew() }
            }
            Small {
                objectName: "viewRightsWhy"
                visible: !dlg.report && !!rightsCheck.row && !rightsCheck.row.possible
                text: rightsCheck.row ? qsTr("Rechte der Rollen") + ": " + rightsCheck.row.here + " → " + rightsCheck.row.there + ". " + rightsCheck.row.why : ""
            }
            // --- Bericht
            Line {
                objectName: "viewReportCounts"
                visible: !!dlg.report
                text: !dlg.report ? "" : [dlg.report.sessions === 0 ? qsTr("Es wurde keine Sitzung angelegt.")
                                          : dlg.report.sessions === 1 ? qsTr("Angelegt: 1 Sitzung.") : qsTr("Angelegt: %1 Sitzungen.").arg(dlg.report.sessions),
                                          dlg.report.running === 0 ? "" : dlg.report.running === 1 ? qsTr("1 Sitzung lief schon.") : qsTr("%1 Sitzungen liefen schon.").arg(dlg.report.running),
                                          dlg.report.adopted === 0 ? "" : dlg.report.adopted === 1 ? qsTr("1 Familie oder Projekt übernommen.") : qsTr("%1 Familien und Projekte übernommen.").arg(dlg.report.adopted),
                                          dlg.report.rights ? qsTr("Stufe der Rechte übernommen.") : "",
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
                onToggled: { dlg.message = ""; dlg.renew() }
            }
            DialogCheck {
                id: lookCheck
                objectName: "viewLook"
                visible: !dlg.report && dlg.usable && dlg.info.look.length > 0
                Layout.fillWidth: true
                wrap: true
                text: qsTr("Aussehen und Bedienung übernehmen")
                onToggled: dlg.confirmedStamp = ""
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
            DialogCheck {
                objectName: "viewConfirm"
                visible: !dlg.report && dlg.usable && dlg.info.mustConfirm && dlg.anything
                Layout.fillWidth: true
                Layout.topMargin: 4
                wrap: true
                enabled: dlg.allShown
                checked: dlg.confirmed
                text: !dlg.allShown ? qsTr("Bitte lassen Sie sich zuerst oben alle Zeilen zeigen.")
                      : dlg.info.outside ? qsTr("Ich habe gelesen, was gestartet, verbunden und geändert wird") : qsTr("Ich habe die Folgen gelesen")
                onToggled: { dlg.confirmedStamp = checked ? dlg.info.stamp : ""; checked = Qt.binding(() => dlg.confirmed) }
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
                enabled: dlg.ready && !dlg.settling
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
