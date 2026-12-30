pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QTmux

// Kategorie „Rollensatz“ (QTMUX-172): die Vorlage als Liste ihrer Zeilen und der Hinweis
// „Projekt erkannt“. Die Regeln (Rollen, erlaubte Zeichen, Höchstzahl) kennt allein der Kern: Die Seite
// schickt nach jeder Änderung die ganze Vorlage an `setup.setRoleSetTemplate()` und zeigt seinen Satz,
// wenn er sie ablehnt. Dann bleibt das Getippte stehen, und gespeichert ist weiter der letzte gültige Stand.
CatPage {
    id: page
    heading: qsTr("Rollensatz")
    subtitle: qsTr("Welche Sitzungen „Rollensatz anlegen“ startet.")

    // RoleSetup der App (über die Brücke des Einstellungsfensters).
    readonly property var setup: host ? host.roleSetup : null
    readonly property var agents: App.agentChoices()
    readonly property var roles: [
        { id: "coordinator", label: qsTr("Coordinator") },
        { id: "worker",      label: qsTr("Worker") },
        { id: "reviewer",    label: qsTr("Reviewer") },
        { id: "tester",      label: qsTr("Tester") }
    ]
    property string errorText: ""
    // Gibt es eine eigene Vorlage? `keysForCategory` ist eine Funktion; `rev` stößt sie neu an.
    property int rev: 0
    readonly property bool customized: page.rev >= 0 && SettingsIo.keysForCategory("rollensatz").indexOf("roles/roleSetTemplate") >= 0
    property bool saving: false

    function agentOf(id) { return page.agents.find(a => a.id === id) || null }
    // Kennt QTmux den Agenten nicht (Vorlage aus einer anderen Fassung), steht er trotzdem zur Wahl.
    function agentList(id) {
        return page.agentOf(id) ? page.agents : page.agents.concat([{ id: id, name: id }])
    }
    function noteFor(slot) {
        const a = page.agentOf(slot.agent)
        const out = []
        if (!a) out.push(qsTr("QTmux kennt diesen Agenten nicht. Die Zeile wird übersprungen."))
        else {
            if (!a.installed) out.push(qsTr("QTmux findet „%1“ nicht selbst. Die Sitzung startet trotzdem; findet Ihre Shell es auch nicht, steht das im Terminal.").arg(a.command))
            if (!a.takesModel && slot.model.length > 0)
                out.push(qsTr("Diesem Agenten kann QTmux kein Modell vorgeben. Er startet mit seinem eigenen."))
        }
        if (slot.role === "coordinator" && slot.index > page.firstCoordinator)
            out.push(qsTr("Ein Projekt hat nur einen Coordinator. Die Zeile wird übersprungen."))
        return out.join(" ")
    }
    property int firstCoordinator: -1
    function findCoordinator() {
        for (let i = 0; i < rowsModel.count; ++i) if (rowsModel.get(i).slotRole === "coordinator") return i
        return -1
    }

    ListModel { id: rowsModel }
    function load() {
        rowsModel.clear()
        page.errorText = ""
        if (!page.setup) return
        const t = JSON.parse(page.setup.roleSetTemplate)
        for (let i = 0; i < t.slots.length; ++i)
            rowsModel.append({ slotRole: t.slots[i].role, slotAgent: t.slots[i].agent,
                               slotModel: t.slots[i].model || "", slotArgs: t.slots[i].extraArgs || "" })
        page.invalidText = page.storedProblem()
        page.family = t.family
        page.firstCoordinator = page.findCoordinator()
        page.rev++
    }
    // Zeile der Familie: {role, agent, model, extraArgs}.
    property var family: ({})
    function changeFamily(field, value) {
        const key = { slotAgent: "agent", slotModel: "model", slotArgs: "extraArgs" }[field]
        if ((page.family[key] || "") === value) return
        const f = Object.assign({}, page.family)
        f[key] = value
        page.family = f
        page.save()
    }
    // Eine importierte Vorlage kann ungültig sein; dann gilt die Auslieferungsvorgabe. Den Grund kennt nur
    // `setRoleSetTemplate`, das bei einer ungültigen nichts ändert. Eigene Vorlagen liegen als Bytes ab,
    // importierte als Text; nur um die geht es.
    property string invalidText: ""
    function storedProblem() {
        const raw = SettingsIo.valueFor("roles/roleSetTemplate")
        if (typeof raw !== "string" || raw.length === 0) return ""
        page.saving = true
        const why = page.setup.setRoleSetTemplate(raw)
        page.saving = false
        return why
    }
    // Schreibt die ganze Liste. true = gespeichert.
    function save() {
        page.firstCoordinator = page.findCoordinator()
        const t = JSON.parse(page.setup.roleSetTemplate)   // Kopf (Format, Fassung) aus dem Kern
        t.slots = []
        for (let i = 0; i < rowsModel.count; ++i) {
            const r = rowsModel.get(i)
            t.slots.push({ role: r.slotRole, agent: r.slotAgent, model: r.slotModel, extraArgs: r.slotArgs })
        }
        t.family = page.family
        page.saving = true
        page.errorText = page.setup.setRoleSetTemplate(JSON.stringify(t))
        if (page.errorText.length === 0) page.invalidText = ""
        page.saving = false
        page.rev++
        return page.errorText.length === 0
    }
    function change(row, field, value) {
        if (row < 0 || row >= rowsModel.count || rowsModel.get(row)[field] === value) return
        rowsModel.setProperty(row, field, value)
        page.save()
    }
    function addRow() {
        const last = rowsModel.count > 0 ? rowsModel.get(rowsModel.count - 1).slotAgent : page.agents[0].id
        rowsModel.append({ slotRole: "reviewer", slotAgent: last, slotModel: "", slotArgs: "" })
        // Nicht gespeichert (zu viele, oder anderswo steht etwas Ungültiges): keine Zeile dazu; der Satz bleibt.
        if (!page.save()) rowsModel.remove(rowsModel.count - 1)
    }
    function removeRow(row) {
        rowsModel.remove(row)
        page.save()
    }

    property bool hintOn: true
    function readHint() { page.hintOn = page.setup !== null && page.setup.suggestMode !== "never" }

    Component.onCompleted: { page.load(); page.readHint() }
    Connections {
        target: page.setup
        function onSuggestModeChanged() { page.readHint() }
        function onRoleSetTemplateChanged() { if (!page.saving) page.load() }
    }
    // Import und „Zurücksetzen“ schreiben an RoleSetup vorbei.
    Connections {
        target: SettingsIo
        function onChanged(keys) { if (keys.indexOf("roles/roleSetTemplate") >= 0) page.load(); page.readHint(); page.rev++ }
    }

    PrefAnchor {
        settingKey: "rollensatz.template"
        page: page
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 8

            Text {
                objectName: "templateInvalid"
                textFormat: Text.PlainText
                visible: page.invalidText.length > 0
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: qsTr("Die gespeicherte Vorlage ist ungültig: %1 Es gilt die Auslieferungsvorgabe.").arg(page.invalidText)
                color: Theme.danger
                font.pixelSize: 12
            }
            SectionLabel { text: qsTr("Für ein Projekt") }

            Repeater {
                id: slotRows
                model: rowsModel
                delegate: RoleSlotRow {
                    objectName: "slotRow"
                    required property int index
                    required slotRole
                    required slotAgent
                    required slotModel
                    required slotArgs
                    roles: page.roles
                    agentItems: page.agentList(slotAgent)
                    note: page.noteFor({ index: index, role: slotRole, agent: slotAgent, model: slotModel })
                    onChanged: (field, value) => page.change(index, field, value)
                    onRemoveRequested: page.removeRow(index)
                }
            }

            Text {
                objectName: "templateEmpty"
                textFormat: Text.PlainText
                visible: rowsModel.count === 0
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: qsTr("Die Vorlage ist leer. „Rollensatz anlegen“ startet dann nichts.")
                color: Theme.warn
                font.pixelSize: 12
            }

            UpdateButton {
                objectName: "slotAdd"
                text: qsTr("Zeile hinzufügen")
                onClicked: page.addRow()
            }

            SectionLabel { Layout.topMargin: 10; text: qsTr("Für eine Familie") }
            RoleSlotRow {
                objectName: "familyRow"
                fixedRole: qsTr("Meta-Coordinator")
                slotAgent: page.family.agent || ""
                slotModel: page.family.model || ""
                slotArgs: page.family.extraArgs || ""
                agentItems: page.agentList(slotAgent)
                note: page.noteFor({ index: -1, role: "", agent: slotAgent, model: slotModel })
                onChanged: (field, value) => page.changeFamily(field, value)
            }

            Text {
                objectName: "templateError"
                textFormat: Text.PlainText
                visible: page.errorText.length > 0
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: qsTr("Nicht gespeichert: %1 Es gilt weiter die letzte gültige Vorlage.").arg(page.errorText)
                color: Theme.danger
                font.pixelSize: 12
            }
            Flow {
                Layout.fillWidth: true
                Layout.topMargin: 6
                spacing: 8
                UpdateButton {
                    objectName: "templateReset"
                    text: qsTr("Auf Auslieferung zurücksetzen")
                    enabled: page.customized
                    onClicked: page.host.askReset("template", "rollensatz")
                }
            }
            Text {
                textFormat: Text.PlainText
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: qsTr("Änderungen gelten für den nächsten Rollensatz; laufende Sitzungen bleiben, wie sie sind. Worker legt üblicherweise der Coordinator an.")
                color: Theme.textDim
                font.pixelSize: 11
            }
        }
    }

    PrefAnchor {
        settingKey: "rollensatz.hint"
        page: page
        PrefGroup {
            title: qsTr("Projekte erkennen")
            PrefRow {
                title: qsTr("Hinweis „Projekt erkannt“ zeigen")
                description: qsTr("Erscheint oben in der Seitenleiste, wenn Sitzungen zusammen ein Projekt ergeben. Ohne ihn legen Sie Projekte weiter über das Menü an.")
                AppSwitch {
                    objectName: "hintSwitch"
                    checked: page.hintOn
                    Accessible.name: qsTr("Hinweis „Projekt erkannt“ zeigen")
                    onToggled: page.setup.suggestMode = checked ? "start" : "never"
                }
            }
        }
    }
}
