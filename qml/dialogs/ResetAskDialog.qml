import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QTmux

// Rückfrage vor dem Zurücksetzen (QTMUX-253): Sie nennt, was dabei verloren geht, obwohl der Mensch es selbst angelegt hat. Eine
// Seite, die nur Schalter auf die Vorgabe stellt, fragt nicht (`lossesOf` leer; PrefsWindow.askReset entscheidet).
//
// 🔑 Gelöscht wird nur, was hier steht: Ändert sich etwas davon, während die Frage offen ist, geht sie zu.
// Fokus auf „Abbrechen“; Enter bricht immer ab.
AppDialog {
    id: dlg
    width: parent ? Math.min(460, parent.width - 16) : 460
    height: parent ? Math.min(implicitHeight, parent.height - 16) : implicitHeight
    forgetFocus: true
    title: what === "all" ? qsTr("Alle Einstellungen zurücksetzen?") : qsTr("%1 zurücksetzen?").arg(pageTitle)

    property var roleSetup: null
    /// "page" eine Seite, "all" alles, "template" nur die Vorlage des Rollensatzes.
    property string what: ""
    property string category: ""
    property string pageTitle: ""
    property var losses: []
    signal confirmed(string what, string category)

    function lossesOf(what, category) {
        const has = (c) => what === "all" || category === c
        const out = []
        if (has("verbindungen") && Profiles.profiles.length > 0)
            out.push(qsTr("Verbindungsprofile: %1").arg(Profiles.profiles.length))
        if (has("erscheinungsbild") && ColorSchemes.importedCount > 0)
            out.push(qsTr("Eingelesene Farbschemata: %1").arg(ColorSchemes.importedCount))
        const keys = has("hotkeys") ? Hotkeys.actionIds().filter(id => Hotkeys.isCustom(id)).length : 0
        if (keys > 0) out.push(qsTr("Eigene Tastenkürzel: %1").arg(keys))
        if (has("rollensatz") && SettingsIo.keysForCategory("rollensatz").indexOf("roles/roleSetTemplate") >= 0)
            out.push(qsTr("Ihre Vorlage des Rollensatzes"))
        return out
    }
    function ask(w, c, t) {
        what = w
        category = c
        pageTitle = t
        losses = lossesOf(w, c)
        body.toTop()
        open()
        cancelButton.forceActiveFocus(Qt.TabFocusReason)
    }
    function confirm() {
        if (settling || !visible) return
        const w = what, c = category
        close()
        confirmed(w, c)
    }
    function changed(c) { if (what === "all" || category === c) close() }
    Connections { target: Profiles; function onChanged() { dlg.changed("verbindungen") } }
    Connections { target: ColorSchemes; function onListChanged() { dlg.changed("erscheinungsbild") } }
    Connections { target: Hotkeys; function onChanged() { dlg.changed("hotkeys") } }
    Connections { target: dlg.roleSetup; function onRoleSetTemplateChanged() { dlg.changed("rollensatz") } }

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
                visible: dlg.what === "all"
                Layout.fillWidth: true
                text: qsTr("Alle Einstellungen gehen auf die Werkseinstellung zurück — Design, "
                         + "Sprache, Terminal, Kürzel, Farbschemata und Verbindungsprofile.\n\n"
                         + "Nicht angetastet werden: die offenen Fenster und Sessions sowie der "
                         + "Secrets-Vault (der liegt verschlüsselt außerhalb der Einstellungen).")
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: Theme.textBright
                font.pixelSize: 13
            }
            Text {
                visible: dlg.losses.length > 0
                Layout.fillWidth: true
                text: qsTr("Dabei wird gelöscht, was Sie selbst angelegt haben:")
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: Theme.textBright
                font.pixelSize: 13
            }
            Text {
                objectName: "resetAskLosses"
                visible: dlg.losses.length > 0
                Layout.fillWidth: true
                text: dlg.losses.join("\n")
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: Theme.textBright
                font.pixelSize: 13
                font.bold: true
            }
            Text {
                Layout.fillWidth: true
                text: qsTr("Das lässt sich nicht rückgängig machen.")
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: Theme.textDim
                font.pixelSize: 12
            }
        }
        Flow {
            id: buttonRow
            Layout.fillWidth: true
            layoutDirection: Qt.RightToLeft
            spacing: 8
            UpdateButton {
                objectName: "resetAskConfirm"
                role: "Warning"
                text: qsTr("Zurücksetzen")
                singleHeight: 28
                wrapText: true
                width: Math.min(implicitWidth, dlg.availableWidth)
                enabled: !dlg.settling
                onClicked: dlg.confirm()
            }
            UpdateButton {
                id: cancelButton
                objectName: "resetAskCancel"
                text: qsTr("Abbrechen")
                singleHeight: 28
                wrapText: true
                width: Math.min(implicitWidth, dlg.availableWidth)
                onClicked: dlg.close()
            }
        }
    }
}
