import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QTmux

// Aktuelle Sicht speichern (QTMUX-210): Name, auf Wunsch mit Verlauf. Heißt schon eine Sicht so, fragt der Dialog;
// ersetzt wird nur mit dem eigenen Knopf, Enter löst ihn nur aus, wenn er den Fokus trägt.
AppDialog {
    id: dlg
    width: parent ? Math.min(460, parent.width - 16) : 460
    height: parent ? Math.min(implicitHeight, parent.height - 16) : implicitHeight
    closePolicy: Popup.CloseOnEscape
    forgetFocus: true

    required property SavedViews views
    property var same: null            // Antwort mit `exists`: Es gibt den Namen schon
    property bool done: false
    property string message: ""
    property var omitted: []

    title: done ? qsTr("Sicht gespeichert") : same ? qsTr("Diese Sicht gibt es schon") : qsTr("Sicht speichern")
    shownState: (done ? "done" : same ? "ask" + same.exists + same.existsStamp : "name")

    function start() {
        same = null
        done = false
        message = ""
        omitted = []
        nameField.text = qsTr("Sicht vom %1").arg(new Date().toLocaleString(Qt.locale(App.language), Locale.ShortFormat))
        withHistory.checked = false
        body.toTop()
        open()
        nameField.selectAll()
        nameField.forceActiveFocus(Qt.TabFocusReason)
    }
    function save(replaceId, asNew) {
        if (done || (replaceId.length > 0 && settling)) return
        const r = views.save(nameField.text, withHistory.checked, replaceId, asNew, replaceId.length > 0 ? same.existsStamp : "")
        restFocus()
        message = r.message || ""
        same = r.exists ? r : null
        if (r.ok) {
            omitted = r.omitted
            if (omitted.length === 0) { close(); return }
            done = true
        }
        body.toTop()
        if (same || done) cancelButton.forceActiveFocus(Qt.TabFocusReason)
        else nameField.forceActiveFocus(Qt.TabFocusReason)
    }

    standardButtons: Dialog.NoButton
    focusTarget: cancelButton
    ownEnter: true
    enterIsSafe: !same && !done
    buttonArea: buttonRow
    onEnterPressed: {
        for (const b of [cancelButton, saveButton, secondButton, replaceButton])
            if (b.activeFocus && b.visible && b.enabled) { b.clicked(); return }
        if (!same && !done && saveButton.enabled) save("", false)
    }

    ColumnLayout {
        id: parts
        width: dlg.availableWidth
        height: parent ? parent.height : implicitHeight
        spacing: buttonRow.height > 28 ? 6 : 14

        DialogBody {
            id: body
            objectName: "viewSaveBody"
            Layout.minimumHeight: Math.min(implicitHeight, 28)
            spacing: 10
            component Line: Text {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: Theme.textBright
                font.pixelSize: 13
            }
            Line {
                visible: !dlg.same && !dlg.done
                text: qsTr("Gespeichert werden Fenster, Teilungen, Gruppen, Verzeichnisse, Agenten, Rollen und das Aussehen. Zugangsdaten gehören nicht dazu.")
                color: Theme.muted
                font.pixelSize: 12
            }
            DialogField {
                id: nameField
                objectName: "viewName"
                visible: !dlg.same && !dlg.done
                Layout.fillWidth: true
                maximumLength: 200
                faulty: dlg.message.length > 0
                Accessible.name: qsTr("Name der Sicht")
                onTextEdited: dlg.message = ""
            }
            DialogCheck {
                id: withHistory
                objectName: "viewWithHistory"
                visible: !dlg.same && !dlg.done
                Layout.fillWidth: true
                wrap: true
                checked: false
                text: qsTr("Verlauf mitspeichern")
            }
            Line {
                objectName: "viewHistoryWarning"
                visible: withHistory.visible
                text: qsTr("Der Verlauf kann Vertrauliches enthalten. Anders als der Verlauf für den Neustart bleibt diese Kopie, bis Sie die Sicht löschen, auch wenn die Sitzung längst geschlossen ist. Sie reist mit der Datei auf jeden Rechner, auf den Sie die Sicht kopieren.")
                color: withHistory.checked ? Theme.textBright : Theme.muted
                font.pixelSize: 12
            }
            Line {
                objectName: "viewSame"
                visible: !!dlg.same
                text: !dlg.same ? "" : qsTr("Schon am %1 gespeichert: „%2“.")   // der Name zuletzt, er kann „%2“ enthalten
                                             .arg(dlg.same.existsWhen.toLocaleString(Qt.locale(App.language), Locale.ShortFormat))
                                             .arg(nameField.text.trim())
                                       + " " + (dlg.same.existsForeign ? qsTr("Sie stammt von einer anderen Installation und wird nicht ersetzt.")
                                                                       : qsTr("Beim Ersetzen geht der alte Stand verloren."))
            }
            Line {
                visible: dlg.done
                text: qsTr("Nicht alles ließ sich speichern:")
            }
            Repeater {
                model: dlg.done ? dlg.omitted.slice(0, 100) : []
                Line { required property string modelData; text: modelData; font.pixelSize: 12 }
            }
            Line {
                visible: dlg.done && dlg.omitted.length > 100
                text: qsTr("und %1 weitere").arg(dlg.omitted.length - 100)
                font.pixelSize: 12
            }
            Line {
                objectName: "viewSaveMessage"
                visible: dlg.message.length > 0
                text: dlg.message
                color: Theme.danger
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
                id: saveButton
                objectName: "viewSave"
                visible: !dlg.same && !dlg.done
                role: "Primary"
                text: qsTr("Speichern")
                enabled: nameField.text.trim().length > 0
                onClicked: dlg.save("", false)
            }
            RowButton {
                id: secondButton
                objectName: "viewSaveSecond"
                visible: !!dlg.same
                text: qsTr("Zweite anlegen")
                enabled: !dlg.settling
                onClicked: dlg.save("", true)
            }
            RowButton {
                id: replaceButton
                objectName: "viewReplace"
                visible: !!dlg.same && !dlg.same.existsForeign
                role: "Warning"
                text: qsTr("Ersetzen")
                enabled: !dlg.settling
                onClicked: dlg.save(dlg.same.exists, false)
            }
            RowButton {
                id: cancelButton
                objectName: "viewSaveCancel"
                text: dlg.done ? qsTr("Schließen") : qsTr("Abbrechen")
                onClicked: dlg.close()
            }
        }
    }
}
