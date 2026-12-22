import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QTmux

// „Projekt löschen …“ (QTMUX-168/170): die Rückfrage mit den Folgen. Geöffnet aus dem Kontextmenü am
// Projektkopf der Seitenleiste und an der Projektkarte der Übersicht: `openFor(projectId)`.
//
// 🔑 Der einzige Weg der Oberfläche, ein Projekt zu löschen. Text und Bestätigung kommen aus
// `ProjectSettingsSetup::planRemove`; gelöscht wird nur, was dasteht: Ändern sich die Folgen, zeigt
// der Dialog die neuen, sagt es und löscht nicht. Fokus auf „Abbrechen“, Enter löst nur den Knopf mit
// Fokus aus.
AppDialog {
    id: dlg
    width: parent ? Math.min(460, parent.width - 16) : 460
    height: parent ? Math.min(implicitHeight, parent.height - 16) : implicitHeight
    closePolicy: Popup.CloseOnEscape   // ein Klick daneben schließt nicht

    required property ProjectSettingsSetup setup
    forgetFocus: true
    required property var board        // TaskBoard: meldet Änderungen an Aufbau und Aufträgen
    property string projectId: ""
    property var plan: ({ ok: false })
    property string message: ""
    property bool acting: false

    title: qsTr("Projekt löschen")

    function openFor(id) {
        projectId = id
        plan = setup.planRemove(id)
        message = plan.ok ? "" : plan.error
        open()
        cancelButton.forceActiveFocus(Qt.TabFocusReason)
    }
    // Die Folgen neu lesen. `why` steht nur da, wenn sie sich geändert haben oder etwas scheiterte.
    function reread(why) {
        const p = setup.planRemove(projectId)
        const same = p.ok && plan.ok && p.confirm === plan.confirm
        if (!same || why) restFocus()
        plan = p
        if (!p.ok) message = p.error
        else if (why) message = why
        else if (!same) message = qsTr("Die Folgen haben sich geändert. Bitte prüfen Sie sie noch einmal.")
        if (!same || why) cancelButton.forceActiveFocus(Qt.TabFocusReason)
    }
    function remove() {
        if (!plan.ok || acting) return
        acting = true
        const r = setup.removeProject(projectId, plan.confirm)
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
    Shortcut {
        objectName: "projectDeleteEnter"
        sequences: ["Return", "Enter"]
        autoRepeat: false
        enabled: dlg.visible
        onActivated: {
            for (const b of [cancelButton, removeButton])
                if (b.activeFocus && b.enabled) { b.clicked(); return }
        }
    }

    ColumnLayout {
        width: dlg.availableWidth
        height: parent ? parent.height : implicitHeight
        spacing: 14

        DialogBody {
            objectName: "projectDeleteBody"
            visible: dlg.plan.ok === true
            Layout.minimumHeight: Math.min(implicitHeight, 28)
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
        Text {
            objectName: "projectDeleteMessage"
            visible: text.length > 0
            Layout.fillWidth: true
            text: dlg.message
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            color: Theme.danger
            font.pixelSize: 13
        }
        Flow {
            id: buttonRow
            Layout.fillWidth: true
            layoutDirection: Qt.RightToLeft
            spacing: 8
            UpdateButton {
                id: removeButton
                objectName: "projectDeleteConfirm"
                visible: dlg.plan.ok === true
                role: "Warning"
                text: qsTr("Projekt löschen")
                implicitHeight: 28
                width: Math.min(implicitWidth, dlg.availableWidth)
                textElide: Text.ElideRight
                enabled: !dlg.settling
                onClicked: dlg.remove()
            }
            UpdateButton {
                id: cancelButton
                objectName: "projectDeleteCancel"
                text: dlg.plan.ok === true ? qsTr("Abbrechen") : qsTr("Schließen")
                implicitHeight: 28
                width: Math.min(implicitWidth, dlg.availableWidth)
                textElide: Text.ElideRight
                onClicked: dlg.close()
            }
        }
    }
}
