import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QTmux

// Handgriffe an der Familien-Ebene (QTMUX-168; Regeln in QTMUX-170): Familie anlegen, umbenennen,
// ein Projekt einer Familie zuordnen oder herausnehmen. Geöffnet aus der Übersicht:
// `openCreate()`, `openRename(familyId)`, `openMove(projectId, familyId, projectName)`.
//
// 🔑 Was erlaubt ist und was der Wechsel für offene Aufträge heißt, sagt allein `FamilySetup`.
// Beim Zuordnen steht dessen Text da, BEVOR der Mensch bestätigt, und sein Abdruck (`confirm`)
// geht mit. Hat sich seither etwas geändert, lehnt `moveProject` ab; der Dialog zeigt dann den
// Grund und die neuen Folgen und bleibt offen.
AppDialog {
    id: dlg
    width: parent ? Math.min(440, parent.width - 16) : 440
    height: parent ? Math.min(implicitHeight, parent.height - 16) : implicitHeight

    required property FamilySetup setup
    property string mode: "create"      // create | rename | move
    property string familyId: ""        // rename: diese; move: die bisherige ("" = keine)
    property string projectId: ""
    property string projectName: ""
    property string error: ""
    // move: Ziele [{id, label}], gewähltes Ziel und was `planMove` dazu sagt.
    property var targets: []
    property string target: ""
    property var plan: null
    readonly property bool moving: mode === "move"
    readonly property bool canApply: moving ? plan !== null && plan.ok === true
                                            : nameField.text.trim().length > 0

    title: mode === "create" ? qsTr("Familie anlegen")
         : mode === "rename" ? qsTr("Familie umbenennen")
         : qsTr("Familie des Projekts")

    function start(m) {
        mode = m
        error = ""
        plan = null
        open()
    }
    function openCreate() {
        familyId = ""
        nameField.text = ""
        start("create")
        nameField.forceActiveFocus()
    }
    function openRename(id) {
        const f = setup.families().find(x => x.id === id)
        if (!f) return
        familyId = id
        nameField.text = f.name
        start("rename")
        nameField.forceActiveFocus()
        nameField.selectAll()
    }
    function openMove(id, currentFamily, name) {
        projectId = id
        familyId = currentFamily
        projectName = name
        target = currentFamily
        targets = [{ id: "", label: qsTr("Ohne Familie") }]
            .concat(setup.families().map(f => ({ id: f.id, label: f.name })))
        targetBox.currentIndex = Math.max(0, targets.findIndex(t => t.id === target))
        start("move")
        targetBox.forceActiveFocus()
    }
    function choose(id) {
        target = id
        error = ""
        replan()
    }
    // Am bisherigen Platz gibt es nichts zu bestätigen.
    function replan() {
        if (target === familyId) { plan = null; return }
        const p = setup.planMove(projectId, target)
        plan = p
        if (!p.ok) error = p.error
    }
    function apply() {
        if (!canApply || settling) return
        const r = mode === "create" ? setup.createFamily(nameField.text)
                : mode === "rename" ? setup.renameFamily(familyId, nameField.text)
                : setup.moveProject(projectId, target, plan.confirm)
        if (r.ok) { close(); return }
        if (moving) replan()
        error = r.error
        settle()
    }

    // Eigene Knöpfe und dieselbe Enter-Regel wie im Dialog „Rolle und Zugehörigkeit“: Enter löst
    // den Knopf mit Fokusring aus, sonst den Hauptknopf; in einer offenen Liste wählt es.
    standardButtons: Dialog.NoButton
    focusTarget: dlg.moving ? targetBox : nameField
    shownState: JSON.stringify([mode, familyId, projectId, plan])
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
                Label { text: qsTr("Name der Familie"); color: Theme.muted; font.pixelSize: 12 }
                DialogField {
                    id: nameField
                    objectName: "familyName"
                    Layout.fillWidth: true
                    maximumLength: 120
                    Accessible.name: qsTr("Name der Familie")
                    onTextChanged: dlg.error = ""
                }
                Label {
                    visible: dlg.mode === "create"
                    Layout.fillWidth: true
                    Layout.topMargin: 4
                    wrapMode: Text.WordWrap
                    color: Theme.muted
                    font.pixelSize: 12
                    text: qsTr("Eine Familie fasst Projekte zusammen. Danach ordnen Sie ihr Projekte zu, an der Karte des Projekts über „Familie …“.")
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
            visible: dlg.error.length > 0 || (dlg.moving && dlg.plan !== null && dlg.plan.ok === true)
            Layout.minimumHeight: Math.min(implicitHeight, parts.tight ? 16 : 28)
            spacing: 12
            Rectangle {
                visible: dlg.moving && dlg.plan !== null && dlg.plan.ok === true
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
                    text: dlg.plan ? dlg.plan.text || "" : ""
                    textFormat: Text.PlainText
                    wrapMode: Text.WordWrap
                    color: Theme.textBright
                    font.pixelSize: 13
                }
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
                text: dlg.mode === "create" ? qsTr("Anlegen") : dlg.mode === "rename" ? qsTr("Umbenennen") : qsTr("Zuordnen")
                singleHeight: 28
                wrapText: true
                width: Math.min(implicitWidth, dlg.availableWidth)
                enabled: dlg.canApply && !dlg.settling
                onClicked: dlg.apply()
            }
        }
    }
}
