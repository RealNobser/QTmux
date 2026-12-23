import QtQuick
import QtQuick.Layouts
import QTmux

// „Projekteinstellungen“ (QTMUX-187): rechte Seite, solange es keinen Prüfschritt gibt.
ColumnLayout {
    id: page
    required property var host
    spacing: 12

    Text {
        objectName: "emptyTitle"
        textFormat: Text.PlainText
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        text: qsTr("Noch wird nichts geprüft")
        color: Theme.textBright
        font.pixelSize: 14
        font.bold: true
    }
    Text {
        textFormat: Text.PlainText
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        text: qsTr("Ohne Prüfschritt gilt jede Arbeit als freigegeben, sobald der Worker sie fertig meldet. Mit Prüfschritten wartet sie, bis andere Agenten sie für gut befunden haben.")
        color: Theme.textBright
        font.pixelSize: 13
    }
    UpdateButton {
        objectName: "suggestChain"
        role: "Primary"
        singleHeight: 28
        enabled: !page.host.settling
        Layout.fillWidth: true
        Layout.maximumWidth: Math.ceil(implicitWidth)
        wrapText: true
        text: qsTr("Test und Review anlegen")
        onClicked: page.host.suggestChain()
    }
    Text {
        textFormat: Text.PlainText
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        text: qsTr("Oder fügen Sie links einzelne Prüfschritte hinzu.")
        color: Theme.muted
        font.pixelSize: 13
    }
}
