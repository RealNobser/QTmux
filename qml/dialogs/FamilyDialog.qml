import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QTmux

// Handgriffe an der Familien-Ebene (QTMUX-168; Regeln in QTMUX-170). Zwei Ansichten:
// - Name und Projekte einer Familie zum Ankreuzen: `openCreate()`, `openCreateWith([projectId, …])`
//   mit Vorwahl;
//   `openRename(familyId)` und `openAssign(familyId)` öffnen dasselbe und unterscheiden sich nur
//   darin, wo die Tastatur steht. Übernommen wird alles zusammen oder nichts (`applyFamily`).
// - Ein Projekt in eine andere Familie: `openMove(projectId, familyId, projectName)`,
//   mit gewähltem Ziel `openMoveTo(…, ziel)`.
//
// 🔑 Was erlaubt ist und was der Wechsel für offene Aufträge heißt, sagt allein `FamilySetup`.
// Dessen Text steht da, BEVOR der Mensch bestätigt, und sein Abdruck (`confirm`) geht mit. Hat sich
// seither etwas geändert, lehnt die Ablage ab; der Dialog zeigt dann den Grund und die neuen Folgen
// und bleibt offen.
AppDialog {
    id: dlg
    width: parent ? Math.min(440, parent.width - 16) : 440
    height: parent ? Math.min(implicitHeight, parent.height - 16) : implicitHeight

    required property FamilySetup setup
    property string mode: "create"      // create | edit | move
    property string familyId: ""        // edit: diese; move: die bisherige ("" = keine)
    property string projectId: ""
    property string projectName: ""
    property string error: ""
    // move: Ziele [{id, label}], gewähltes Ziel und was `planMove` dazu sagt.
    property var targets: []
    property string target: ""
    property var plan: null
    // create, edit: alle Projekte aus `projects()` und die angekreuzten (Kennungen).
    property var projects: []
    property var picked: []
    readonly property string planText: plan !== null && plan.ok === true ? plan.text || "" : ""
    // Prüfschritte, die ihren letzten Prüfer verlieren: nur mit Häkchen, und das gilt für genau diesen Plan.
    readonly property string blocked: plan !== null && plan.ok === true ? plan.blocked || "" : ""
    readonly property string ackFor: blocked.length > 0 ? plan.confirm : ""
    onAckForChanged: ack.checked = false
    readonly property bool acked: blocked.length === 0 || ack.checked
    readonly property bool moving: mode === "move"
    readonly property bool canApply: plan !== null && plan.ok === true && (moving || nameField.text.trim().length > 0)

    title: mode === "create" ? qsTr("Familie anlegen")
         : mode === "edit" ? qsTr("Familie bearbeiten")
         : qsTr("Familie des Projekts")

    function start(m) {
        mode = m
        error = ""
        plan = null
        ack.checked = false
        open()
    }
    function openCreate() { openCreateWith([]) }
    function openCreateWith(wanted) {
        familyId = ""
        nameField.text = ""
        loadProjects(p => wanted.indexOf(p.id) >= 0)
        start("create")
        replan()
        nameField.forceActiveFocus()
    }
    function openEdit(id, atProjects) {
        const f = setup.families().find(x => x.id === id)
        if (!f) return
        familyId = id
        nameField.text = f.name
        loadProjects(p => p.familyId === id)
        start("edit")
        replan()
        const first = projectChecks.itemAt(0)
        if (atProjects && first) { first.forceActiveFocus(Qt.TabFocusReason); return }
        nameField.forceActiveFocus()
        nameField.selectAll()
    }
    function openRename(id) { openEdit(id, false) }
    function openAssign(id) { openEdit(id, true) }
    function loadProjects(isPicked) {
        const list = setup.projects()
        picked = list.filter(isPicked).map(p => p.id)
        projects = []      // sonst blieben bei gleicher Liste die Zeilen stehen, mit den Häkchen von vorhin
        projects = list
    }
    function pick(id, on) {
        picked = picked.filter(x => x !== id).concat(on ? [id] : [])
        error = ""
        replan()
    }
    function openMove(id, currentFamily, name) { openMoveTo(id, currentFamily, name, currentFamily) }
    function openMoveTo(id, currentFamily, name, to) {
        projectId = id
        familyId = currentFamily
        projectName = name
        target = to
        targets = [{ id: "", label: qsTr("Ohne Familie") }]
            .concat(setup.families().map(f => ({ id: f.id, label: f.name })))
        targetBox.currentIndex = Math.max(0, targets.findIndex(t => t.id === target))
        start("move")
        replan()
        targetBox.forceActiveFocus()
    }
    function choose(id) {
        target = id
        error = ""
        replan()
    }
    // Am bisherigen Platz gibt es nichts zu bestätigen.
    function replan() {
        if (moving && target === familyId) { plan = null; return }
        const p = moving ? setup.planMove(projectId, target) : setup.planFamily(familyId, picked)
        plan = p
        if (!p.ok) error = reason(p)
    }
    // Der Grund, und bei mehreren Projekten auch, an welchem es liegt.
    function reason(r) {
        const p = r.projectId ? projects.find(x => x.id === r.projectId) : undefined
        return p ? qsTr("Projekt „%1“:").arg(p.name) + " " + r.error : r.error
    }
    function apply() {
        if (!canApply || !acked || settling) return
        const r = moving ? setup.moveProject(projectId, target, plan.confirm)
                         : setup.applyFamily(familyId, nameField.text, picked, plan.confirm)
        if (r.ok) { close(); return }
        const why = reason(r)
        // Es ist nichts geschehen. Projekte können inzwischen gekommen oder gegangen sein; die Häkchen bleiben.
        if (!moving && JSON.stringify(setup.projects()) !== JSON.stringify(projects)) {
            restFocus()
            const wanted = picked
            loadProjects(p => wanted.indexOf(p.id) >= 0)
        }
        replan()
        error = why
        settle()
    }

    // Eigene Knöpfe und dieselbe Enter-Regel wie im Dialog „Rolle und Zugehörigkeit“: Enter löst
    // den Knopf mit Fokusring aus, sonst den Hauptknopf; in einer offenen Liste wählt es.
    standardButtons: Dialog.NoButton
    focusTarget: dlg.moving ? targetBox : nameField
    // Beim Ankreuzen zählt, was dasteht: Nicht jedes Häkchen soll den Knopf für einen Moment sperren.
    shownState: JSON.stringify([mode, familyId, projectId, moving ? plan : planText, blocked])
    ownEnter: true
    buttonArea: buttonRow
    enterWaits: targetBox.popup.visible
    onEnterPressed: cancelButton.visualFocus ? dlg.close() : dlg.apply()

    ColumnLayout {
        id: parts
        width: dlg.availableWidth
        height: parent ? parent.height : implicitHeight   // availableHeight zählt den Titel mit
        // Bricht die Knopfreihe um (große Schrift, lange Übersetzung), geben die Teile darüber Platz her.
        readonly property bool tight: buttonRow.height > 28
        spacing: tight ? 6 : 12

        // Eingabe und Meldungen rollen je für sich, die Knopfzeile bleibt stehen.
        DialogBody {
            objectName: "body"
            Layout.minimumHeight: Math.min(implicitHeight, parts.tight ? 16 : 28)
            spacing: 12
            ColumnLayout {
                visible: !dlg.moving
                Layout.fillWidth: true
                spacing: 4
                Label { Layout.fillWidth: true; wrapMode: Text.Wrap; text: qsTr("Name der Familie"); color: Theme.muted; font.pixelSize: 12 }
                DialogField {
                    id: nameField
                    objectName: "familyName"
                    Layout.fillWidth: true
                    maximumLength: 120
                    Accessible.name: qsTr("Name der Familie")
                    onTextChanged: dlg.error = ""
                }
                FirstSetupNote {
                    objectName: "firstSetupNote"
                    visible: enforces && dlg.mode === "create"
                    Layout.topMargin: 8
                }
                Label {
                    objectName: "familyProjectsLabel"
                    Layout.fillWidth: true
                    Layout.topMargin: 8
                    Layout.bottomMargin: 2
                    wrapMode: Text.WordWrap
                    color: Theme.muted
                    font.pixelSize: 12
                    text: dlg.projects.length > 0 ? qsTr("Diese Projekte gehören zur Familie:")
                                                  : qsTr("Eine Familie fasst Projekte zusammen. Noch gibt es kein Projekt; Sie können später welche zuordnen.")
                }
                Repeater {
                    id: projectChecks
                    model: dlg.projects
                    delegate: DialogCheck {
                        required property var modelData
                        objectName: "familyProject-" + modelData.id
                        Layout.fillWidth: true
                        Layout.preferredHeight: 24
                        // Zu dieser Familie gehört es schon: Das sagt das Häkchen.
                        text: modelData.familyId === dlg.familyId ? modelData.name : modelData.label
                        Component.onCompleted: checked = dlg.picked.indexOf(modelData.id) >= 0
                        onToggled: dlg.pick(modelData.id, checked)
                    }
                }
            }

            ColumnLayout {
                visible: dlg.moving
                Layout.fillWidth: true
                spacing: 4
                // Namen kommen aus dem Aufbau, den auch andere schreiben: immer Klartext.
                Label {
                    Layout.fillWidth: true
                    text: qsTr("Projekt „%1“ gehört zu").arg(dlg.projectName)
                    textFormat: Text.PlainText
                    elide: Label.ElideRight
                    color: Theme.muted
                    font.pixelSize: 12
                }
                AppComboBox {
                    id: targetBox
                    objectName: "familyTarget"
                    Layout.fillWidth: true
                    implicitHeight: 28
                    textRole: "label"
                    model: dlg.targets
                    onActivated: (i) => dlg.choose(dlg.targets[i].id)
                    Accessible.name: qsTr("Projekt „%1“ gehört zu").arg(dlg.projectName)
                }
            }
        }
        DialogBody {
            objectName: "messages"
            messageArea: true
            visible: dlg.error.length > 0 || dlg.planText.length > 0 || dlg.blocked.length > 0
            Layout.minimumHeight: Math.min(implicitHeight, parts.tight ? 16 : 28)
            spacing: 12
            Rectangle {
                visible: dlg.planText.length > 0
                Layout.fillWidth: true
                implicitHeight: planLabel.implicitHeight + 20
                radius: 8
                color: Theme.bgSidebar
                border.color: Theme.border
                Label {
                    id: planLabel
                    objectName: "familyPlan"
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 10
                    text: dlg.planText
                    textFormat: Text.PlainText
                    wrapMode: Text.WordWrap
                    color: Theme.textBright
                    font.pixelSize: 13
                }
            }
            Label {
                objectName: "familyBlocked"
                Layout.fillWidth: true
                visible: dlg.blocked.length > 0
                text: dlg.blocked
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                color: Theme.danger
                font.pixelSize: 13
            }
            Label {
                objectName: "familyError"
                Layout.fillWidth: true
                visible: dlg.error.length > 0
                text: dlg.error
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                color: Theme.danger
            }
        }

        // Nicht im rollenden Teil: Es sperrt den Knopf darunter und muss darum immer zu sehen sein.
        DialogCheck {
            id: ack
            objectName: "familyBlockedCheck"
            Layout.fillWidth: true
            visible: dlg.blocked.length > 0
            checked: false
            wrap: true
            text: qsTr("Ich habe die Folgen gelesen")
        }
        // Rechts angeschlagen, Hauptknopf zuletzt, auch für Tab; passt die Reihe nicht, bricht sie um.
        Flow {
            id: buttonRow
            Layout.alignment: Qt.AlignRight
            Layout.topMargin: 4
            Layout.preferredWidth: Math.min(dlg.availableWidth, cancelButton.width + applyButton.width + spacing)
            spacing: 8
            UpdateButton {
                id: cancelButton
                objectName: "familyCancel"
                text: qsTr("Abbrechen")
                singleHeight: 28
                wrapText: true
                width: Math.min(implicitWidth, dlg.availableWidth)
                onClicked: dlg.close()
            }
            UpdateButton {
                id: applyButton
                objectName: "familyApply"
                role: "Primary"
                text: dlg.mode === "create" ? qsTr("Anlegen") : dlg.mode === "edit" ? qsTr("Übernehmen") : qsTr("Zuordnen")
                singleHeight: 28
                wrapText: true
                width: Math.min(implicitWidth, dlg.availableWidth)
                enabled: dlg.canApply && dlg.acked && !dlg.settling
                onClicked: dlg.apply()
            }
        }
    }
}
