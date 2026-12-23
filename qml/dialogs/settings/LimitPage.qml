import QtQuick
import QtQuick.Layouts
import QTmux

// „Projekteinstellungen“ (QTMUX-187): Höchstzahl der Sitzungen.
ColumnLayout {
    id: page
    required property var host
    readonly property int sessions: page.host.now.sessions || 0
    spacing: 12

    Text {
        objectName: "limitTitle"
        textFormat: Text.PlainText
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        text: qsTr("Höchstzahl der Sitzungen")
        color: Theme.textBright
        font.pixelSize: 14
        font.bold: true
    }
    Text {
        textFormat: Text.PlainText
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        text: qsTr("So viele Sitzungen darf der Coordinator in diesem Projekt höchstens laufen lassen.")
        color: Theme.textBright
        font.pixelSize: 13
    }
    ColumnLayout {
        Layout.fillWidth: true
        spacing: 4
        Text {
            textFormat: Text.PlainText
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("Höchstzahl (leer oder 0: keine Grenze)")
            color: Theme.muted
            font.pixelSize: 12
        }
        DialogField {
            objectName: "maxSessions"
            Layout.preferredWidth: 96
            maximumLength: 5
            inputMethodHints: Qt.ImhDigitsOnly
            validator: RegularExpressionValidator { regularExpression: /[0-9]*/ }
            faulty: limitError.text.length > 0
            Accessible.name: qsTr("Höchstzahl (leer oder 0: keine Grenze)")
            Component.onCompleted: text = page.host.draft.maxText
            onTextEdited: page.host.draft.setMax(text)
        }
        Text {
            id: limitError
            objectName: "limitError"
            textFormat: Text.PlainText
            visible: text.length > 0
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: page.host.errorAt("maxSessions", "", "")
            color: Theme.danger
            font.pixelSize: 12
        }
        Text {
            objectName: "sessionsNow"
            textFormat: Text.PlainText
            Layout.fillWidth: true
            text: page.sessions === 1 ? qsTr("Heute: 1 Sitzung") : qsTr("Heute: %1 Sitzungen").arg(page.sessions)
            color: Theme.muted
            font.pixelSize: 12
        }
    }
    Text {
        objectName: "limitOver"
        textFormat: Text.PlainText
        visible: page.host.overLimit
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        // Mit einer Sitzung kann die Grenze nicht überschritten sein: 0 heißt keine.
        text: qsTr("Das Projekt hat schon %1 Sitzungen. Geschlossen wird keine, neue legt der Coordinator nicht an.").arg(page.sessions)
        color: Theme.warn
        font.pixelSize: 13
        font.weight: Font.DemiBold
    }
}
