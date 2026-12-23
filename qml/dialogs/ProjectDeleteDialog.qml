import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QTmux

// „Projekt löschen …“ (QTMUX-168/170): die Rückfrage mit den Folgen. Geöffnet aus dem Kontextmenü am
// Projektkopf der Seitenleiste und an der Projektkarte der Übersicht: `openFor(projectId)`. Dieselbe
// Rückfrage stellt er vor „Familie auflösen …“: `openForFamily(familyId, sessionNames)`.
//
// 🔑 Der einzige Weg der Oberfläche, ein Projekt zu löschen oder eine Familie aufzulösen. Text und
// Bestätigung kommen aus `ProjectSettingsSetup::planRemove` und `FamilySetup::planDissolve`; gelöscht
// wird nur, was dasteht: Ändern sich die Folgen, zeigt der Dialog die neuen, sagt es und löscht nicht.
// Fokus auf „Abbrechen“, Enter löst nur den Knopf mit Fokus aus.
AppDialog {
    id: dlg
    width: parent ? Math.min(460, parent.width - 16) : 460
    height: parent ? Math.min(implicitHeight, parent.height - 16) : implicitHeight
    closePolicy: Popup.CloseOnEscape   // ein Klick daneben schließt nicht

    required property ProjectSettingsSetup setup
    forgetFocus: true
    required property var board        // TaskBoard: meldet Änderungen an Aufbau und Aufträgen
    property FamilySetup familySetup: null
    property bool family: false        // löst eine Familie auf statt ein Projekt zu löschen
    property string nodeId: ""
    // Anzeigenamen der Sitzungen, wie beim Öffnen: Titel laufender Programme wechseln ständig, und
    // jeder Wechsel sperrte sonst den Knopf von neuem.
    property var sessionNames: ({})
    property var plan: ({ ok: false })
    property string message: ""
    property bool acting: false
    // „Familie auflösen“ nimmt Prüfschritten womöglich den letzten Prüfer: nur mit Häkchen, für genau diesen Plan.
    readonly property string blocked: plan.ok === true ? plan.blocked || "" : ""
    readonly property string ackFor: blocked.length > 0 ? plan.confirm : ""
    onAckForChanged: ack.checked = false
    readonly property bool acked: blocked.length === 0 || ack.checked

    title: family ? qsTr("Familie auflösen") : qsTr("Projekt löschen")

    function makePlan() { return family ? familySetup.planDissolve(nodeId, sessionNames) : setup.planRemove(nodeId) }
    function openFor(id) { start(false, id, {}) }
    function openForFamily(id, names) { start(true, id, names || {}) }
    function start(isFamily, id, names) {
        family = isFamily
        nodeId = id
        sessionNames = names
        plan = makePlan()
        message = plan.ok ? "" : plan.error
        ack.checked = false
        open()
        cancelButton.forceActiveFocus(Qt.TabFocusReason)
    }
    // Die Folgen neu lesen. `why` steht nur da, wenn sie sich geändert haben oder etwas scheiterte.
    function reread(why) {
        const p = makePlan()
        const same = p.ok && plan.ok && p.confirm === plan.confirm
        if (!same || why) restFocus()
        plan = p
        const change = !p.ok ? (why && why.indexOf(p.error) >= 0 ? "" : p.error) : !same ? qsTr("Die Folgen haben sich geändert. Bitte prüfen Sie sie noch einmal.") : ""
        if (same && !why) return
        message = sentences([why, change])
        settle()
        cancelButton.forceActiveFocus(Qt.TabFocusReason)
    }
    shownState: JSON.stringify([family, nodeId, plan.ok === true, plan.confirm || "", plan.text || ""])
    function remove() {
        if (!plan.ok || !acked || acting || settling) return
        acting = true
        const r = family ? familySetup.dissolveFamily(nodeId, plan.confirm) : setup.removeProject(nodeId, plan.confirm)
        acting = false
        if (r.ok) close()
        else reread(r.error)
    }

    Connections {
        target: dlg.board
        ignoreUnknownSignals: true
        function onWaitingChanged() { if (dlg.visible && !dlg.acting) dlg.reread("") }
    }

    standardButtons: Dialog.NoButton
    focusTarget: cancelButton
    ownEnter: true
    buttonArea: buttonRow
    onEnterPressed: {
        for (const b of [cancelButton, removeButton])
            if (b.activeFocus && b.enabled) { b.clicked(); return }
    }

    ColumnLayout {
        id: parts
        width: dlg.availableWidth
        height: parent ? parent.height : implicitHeight
        // Bricht die Knopfreihe um (große Schrift, lange Übersetzung), geben die Teile darüber Platz her.
        readonly property bool tight: buttonRow.height > 28
        spacing: buttonRow.height > 100 ? 4 : tight ? 6 : 14

        DialogBody {
            objectName: "projectDeleteBody"
            visible: dlg.plan.ok === true
            Layout.minimumHeight: Math.min(implicitHeight, parts.tight ? 16 : 28)
            Text {
                objectName: "projectDeleteText"
                Layout.fillWidth: true
                text: dlg.plan.text || ""
                textFormat: Text.PlainText   // Namen und Titel kommen von Programmen
                wrapMode: Text.Wrap
                lineHeight: 1.15
                color: Theme.textBright
                font.pixelSize: 13
            }
        }
        DialogBody {
            objectName: "dissolveBlockedArea"
            messageArea: true
            visible: dlg.blocked.length > 0
            Layout.minimumHeight: Math.min(implicitHeight, parts.tight ? 16 : 28)
            spacing: 8
            Label {
                objectName: "dissolveBlocked"
                Layout.fillWidth: true
                visible: dlg.blocked.length > 0
                text: dlg.blocked
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                color: Theme.danger
                font.pixelSize: 13
            }
        }
        // Rollt für sich: Ein langer Grund schiebt die Knöpfe nicht aus dem Dialog.
        DialogBody {
            objectName: "projectDeleteMessages"
            messageArea: true
            visible: dlg.message.length > 0
            Layout.minimumHeight: Math.min(implicitHeight, parts.tight ? 16 : 28)
            Text {
                objectName: "projectDeleteMessage"
                Layout.fillWidth: true
                text: dlg.message
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: Theme.danger
                font.pixelSize: 13
            }
        }
        // Nicht im rollenden Teil: Es sperrt den Knopf darunter und muss darum immer zu sehen sein.
        DialogCheck {
            id: ack
            objectName: "dissolveBlockedCheck"
            Layout.fillWidth: true
            visible: dlg.blocked.length > 0
            checked: false
            wrap: true
            text: qsTr("Ich habe die Folgen gelesen")
        }
        Flow {
            id: buttonRow
            Layout.fillWidth: true
            layoutDirection: Qt.RightToLeft
            spacing: 8
            UpdateButton {
                id: removeButton
                objectName: "projectDeleteConfirm"
                // Ohne gültigen Plan gesperrt statt fort: Sonst stünde „Schließen“ an seiner Stelle.
                role: "Warning"
                text: dlg.title
                singleHeight: 28
                wrapText: true
                width: Math.min(implicitWidth, dlg.availableWidth)
                enabled: dlg.plan.ok === true && dlg.acked && !dlg.settling
                onClicked: dlg.remove()
            }
            UpdateButton {
                id: cancelButton
                objectName: "projectDeleteCancel"
                text: dlg.plan.ok === true ? qsTr("Abbrechen") : qsTr("Schließen")
                singleHeight: 28
                wrapText: true
                width: Math.min(implicitWidth, dlg.availableWidth)
                onClicked: dlg.close()
            }
        }
    }
}
