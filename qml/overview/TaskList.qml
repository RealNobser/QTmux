import QtQuick
import QtQuick.Layouts
import QTmux

// „Offene Aufträge“ an einem Knoten der Übersicht (QTMUX-168): Projektkarte und Familienrahmen
// zeigen dieselbe Liste. Die Zeilen kommen aus dem Auftragsbuch (`OverviewView.tasksOf`), nicht
// aus den Kacheln: Auch der zweite Auftrag einer Sitzung und einer, den niemand mehr führt,
// stehen hier.
ColumnLayout {
    id: tl
    required property var tasks
    required property var view   // die `OverviewView`; nicht getypt, s. ProjectCard

    spacing: 5
    Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.border }
    Text { Layout.fillWidth: true; elide: Text.ElideRight; text: qsTr("Offene Aufträge"); color: Theme.muted; font.pixelSize: 11; font.bold: true }
    Repeater {
        model: KeyedListModel { keys: ["node", "number"]; items: tl.tasks }
        delegate: RowLayout {
            id: row
            required property var modelData
            readonly property bool keepsPlace: true   // ScrollKeeper
            objectName: "task-" + modelData.node + "-" + modelData.number
            Layout.fillWidth: true
            spacing: 8
            Text {
                Layout.preferredWidth: 44
                elide: Text.ElideRight
                text: row.modelData.taskId
                textFormat: Text.PlainText
                font.family: tl.view.monoFamily
                font.pixelSize: 12
                color: Theme.textBright
            }
            Text {
                Layout.fillWidth: true
                text: row.modelData.title
                textFormat: Text.PlainText
                elide: Text.ElideRight
                font.pixelSize: 12
                color: Theme.textBright
            }
            Text {
                objectName: "taskWho"
                text: row.modelData.who
                elide: Text.ElideRight
                Layout.preferredWidth: Math.min(Math.ceil(implicitWidth), 60)
                textFormat: Text.PlainText
                font.pixelSize: 12
                color: Theme.muted
            }
            Text {
                Layout.preferredWidth: Math.min(Math.ceil(implicitWidth), 176)
                text: row.modelData.stateText
                textFormat: Text.PlainText
                elide: Text.ElideRight
                font.pixelSize: 12
                color: row.modelData.waitsForYou ? Theme.warn : row.modelData.state === "rework" ? Theme.warn : Theme.muted
                font.weight: row.modelData.waitsForYou ? Font.DemiBold : Font.Normal
            }
            UpdateButton {
                objectName: "closeTask-" + row.modelData.node + "-" + row.modelData.number
                role: "Quiet"
                text: qsTr("Beenden …")
                Accessible.name: qsTr("Auftrag %1 beenden").arg(row.modelData.taskId)
                font.pixelSize: 12
                topPadding: 0; bottomPadding: 0
                implicitHeight: 20
                onClicked: tl.view.taskCloseRequested(row.modelData.node, row.modelData.number)
            }
        }
    }
}
