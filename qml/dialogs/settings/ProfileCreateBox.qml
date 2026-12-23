import QtQuick
import QtQuick.Layouts
import QTmux

// „Neues Prüfprofil“ gleich am Review (QTMUX-187). Legt nur im Entwurf an.
NoticeBox {
    id: box
    required property var host
    signal created(string id)
    level: "plain"
    title: qsTr("Neues Prüfprofil")
    readonly property string wanted: nameField.text.trim()
    readonly property bool taken: host.draft.rev >= 0
        && host.draft.liveProfiles().some(p => p.name.trim().toLowerCase() === wanted.toLowerCase())
    readonly property bool typed: wanted.length > 0 || about.text.trim().length > 0
    readonly property bool ready: wanted.length > 0 && !taken
    function begin() {
        nameField.text = ""
        about.text = ""
        nameField.forceActiveFocus(Qt.TabFocusReason)
    }
    function create() {
        if (ready) created(host.draft.addProfile(wanted, about.text))
    }

    ColumnLayout {
        Layout.fillWidth: true
        spacing: 4
        Text { textFormat: Text.PlainText; Layout.fillWidth: true; wrapMode: Text.Wrap; text: qsTr("Name"); color: Theme.muted; font.pixelSize: 12 }
        DialogField {
            id: nameField
            objectName: "newProfileName"
            Layout.fillWidth: true
            maximumLength: box.host.draft.limits.name || 120
            faulty: box.taken
            Accessible.name: qsTr("Name")
        }
        Text {
            objectName: "newProfileError"
            textFormat: Text.PlainText
            visible: box.taken
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("Dieses Prüfprofil gibt es schon.")
            color: Theme.danger
            font.pixelSize: 12
        }
    }
    ColumnLayout {
        Layout.fillWidth: true
        spacing: 4
        Text {
            textFormat: Text.PlainText
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("Beschreibung (steht im Rollenbrief des Reviewers)")
            color: Theme.muted
            font.pixelSize: 12
        }
        DialogTextArea {
            id: about
            property string text: ""
            objectName: "newProfileAbout"
            Layout.fillWidth: true
            Layout.preferredHeight: 48
            maximumLength: box.host.draft.limits.description || 500
            placeholderText: qsTr("Was kann oder darf ein Reviewer mit diesem Profil?")
            accessibleName: qsTr("Beschreibung (steht im Rollenbrief des Reviewers)")
            value: text
            onEdited: (t) => text = t
            onSubmitted: box.create()
        }
    }
    // Bricht um statt zu drücken: Eine Knopfreihe, die nicht schmaler werden kann, schöbe den ganzen Kasten hinaus.
    Flow {
        id: actions
        Layout.alignment: Qt.AlignRight
        Layout.maximumWidth: implicitWidth
        Layout.fillWidth: true
        spacing: 8
        UpdateButton {
            objectName: "newProfileCancel"
            singleHeight: 28
            width: Math.min(implicitWidth, actions.width)
            wrapText: true
            text: qsTr("Abbrechen")
            onClicked: box.host.endCreating()
        }
        UpdateButton {
            objectName: "newProfileCreate"
            singleHeight: 28
            width: Math.min(implicitWidth, actions.width)
            wrapText: true
            role: "Primary"
            enabled: box.ready
            text: qsTr("Anlegen und verlangen")
            onClicked: box.create()
        }
    }
}
