import QtQuick
import QtQuick.Layouts
import QTmux

// „Projekteinstellungen“ (QTMUX-187): wer eine Auslieferung freigibt.
ColumnLayout {
    id: page
    required property var host
    spacing: 12

    Text {
        objectName: "releaseTitle"
        textFormat: Text.PlainText
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        text: qsTr("Wer die Auslieferung freigibt")
        color: Theme.textBright
        font.pixelSize: 14
        font.bold: true
    }
    Text {
        textFormat: Text.PlainText
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        text: qsTr("Nach der letzten Prüfung ist die Arbeit freigegeben, aber noch nicht draußen. Push, Tag und Release brauchen eine eigene Freigabe.")
        color: Theme.textBright
        font.pixelSize: 13
    }
    OptionList {
        objectName: "release"
        Layout.fillWidth: true
        accessibleName: qsTr("Wer die Auslieferung freigibt")
        currentId: page.host.draft.release
        model: [
            { id: "human-only", title: qsTr("Nur Sie"),
              sub: qsTr("Jede Auslieferung wartet unter „Wartet auf Sie“ auf Ihre Freigabe.") },
            { id: "next-higher", title: qsTr("Ein Agent: die nächsthöhere Stelle"),
              sub: qsTr("Der Coordinator gibt für seine Worker frei, der Meta-Coordinator für den Coordinator.") }
        ]
        onActivated: (id) => page.host.draft.setRelease(id)
    }
    NoticeBox {
        objectName: "releaseWarning"
        Layout.fillWidth: true
        visible: page.host.draft.release === "next-higher"
        level: "severe"
        title: qsTr("Dann geht Arbeit hinaus, ohne dass Sie gefragt werden.")
        text: qsTr("Push, Tag und Release lassen sich danach meist nicht zurücknehmen.")
    }
}
