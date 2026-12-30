import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QTmux

// Rückfrage vor dem Löschen eines Verbindungsprofils oder eines Geheimnisses (QTMUX-252). Sie nennt den Namen, nie den
// Inhalt eines Geheimnisses.
//
// 🔑 Beide Listen kennen ihre Einträge nur am Namen. Damit unter dem Namen aus der Frage nie ein anderer Eintrag gelöscht
// wird, verschwindet sie bei JEDER Änderung ihrer Liste, auch wenn der Tresor gesperrt wird.
// Fokus auf „Abbrechen“; Enter bricht immer ab, auch wenn „Löschen“ den Fokus trägt.
AppDialog {
    id: dlg
    width: parent ? Math.min(440, parent.width - 16) : 440
    height: parent ? Math.min(implicitHeight, parent.height - 16) : implicitHeight
    forgetFocus: true
    title: secret ? qsTr("Geheimnis löschen?") : qsTr("Verbindungsprofil löschen?")

    property bool secret: false
    property string entry: ""
    property bool failed: false   // Der Tresor ließ sich nicht schreiben; der Eintrag ist noch da.

    function askProfile(name) { ask(false, name) }
    function askSecret(name) { ask(true, name) }
    function ask(isSecret, name) {
        secret = isSecret
        entry = name
        failed = false
        body.toTop()
        open()
        cancelButton.forceActiveFocus(Qt.TabFocusReason)
    }
    function confirm() {
        if (settling || !visible) return
        if (!secret) {
            const name = entry
            close()
            Profiles.removeProfile(name)
        } else if (Vault.removeSecret(entry) || !Vault.writeFailed()) {
            close()
        } else {
            failed = true
            settle()
        }
    }
    Connections { target: Profiles; function onChanged() { if (!dlg.secret) dlg.close() } }
    Connections {
        target: Vault
        function onChanged() { if (dlg.secret) dlg.close() }
        function onLockedChanged() { if (dlg.secret) dlg.close() }
    }

    standardButtons: Dialog.NoButton
    focusTarget: cancelButton
    ownEnter: true
    enterIsSafe: true
    buttonArea: buttonRow
    onEnterPressed: dlg.close()

    ColumnLayout {
        width: dlg.availableWidth
        height: parent ? parent.height : implicitHeight
        spacing: 14
        DialogBody {
            id: body
            Layout.minimumHeight: Math.min(implicitHeight, 28)
            spacing: 10
            Text {
                objectName: "deleteEntryText"
                Layout.fillWidth: true
                text: dlg.secret ? qsTr("Dieses Geheimnis wird aus dem Secrets-Vault gelöscht:") : qsTr("Dieses Verbindungsprofil wird gelöscht:")
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: Theme.textBright
                font.pixelSize: 13
            }
            Text {
                objectName: "deleteEntryName"
                Layout.fillWidth: true
                text: dlg.entry
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: Theme.textBright
                font.pixelSize: 13
                font.bold: true
            }
            Text {
                Layout.fillWidth: true
                text: dlg.failed ? qsTr("Der Vault ließ sich nicht speichern. Das Geheimnis ist nicht gelöscht.")
                                 : qsTr("Das lässt sich nicht rückgängig machen.")
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: dlg.failed ? Theme.danger : Theme.textDim
                font.pixelSize: 12
            }
        }
        Flow {
            id: buttonRow
            Layout.fillWidth: true
            layoutDirection: Qt.RightToLeft
            spacing: 8
            UpdateButton {
                id: deleteButton
                objectName: "deleteEntryConfirm"
                role: "Warning"
                text: qsTr("Löschen")
                singleHeight: 28
                wrapText: true
                width: Math.min(implicitWidth, dlg.availableWidth)
                enabled: !dlg.settling
                onClicked: dlg.confirm()
            }
            UpdateButton {
                id: cancelButton
                objectName: "deleteEntryCancel"
                text: qsTr("Abbrechen")
                singleHeight: 28
                wrapText: true
                width: Math.min(implicitWidth, dlg.availableWidth)
                onClicked: dlg.close()
            }
        }
    }
}
