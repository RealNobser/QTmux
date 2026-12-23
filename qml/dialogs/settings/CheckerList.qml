pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QTmux

// „Wer heute prüfen kann“ (QTMUX-187): die Sitzungen, die über den Schritt des Entwurfs urteilen dürfen; ohne
// eine davon der Weg zu „Rolle und Zugehörigkeit“.
ColumnLayout {
    id: list
    required property var host
    required property var step          // der Schritt aus dem Entwurf
    readonly property bool review: step !== null && step.kind === "review"
    readonly property string wanted: host.draft.rev >= 0 ? host.draft.profileOf(step) : ""
    readonly property var people: host.checkersOf(step)       // wer läuft, steht vorn
    readonly property bool nobody: host.running(people).length === 0
    readonly property bool noProfileYet: review && wanted.startsWith("new-")
    property bool all: false
    property var choices: []
    spacing: 6

    Text {
        textFormat: Text.PlainText
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        text: qsTr("Wer heute prüfen kann")
        color: Theme.muted
        font.pixelSize: 12
    }
    Flow {
        id: chips
        visible: list.people.length > 0
        Layout.fillWidth: true
        spacing: 6
        Repeater {
            model: list.all ? list.people : list.people.slice(0, 5)
            delegate: Rectangle {
                id: chip
                objectName: "checkerChip"
                required property var modelData
                readonly property string label: modelData.label
                // Alles neben dem Namen, samt Abständen.
                readonly property real rest: 16 + (number.visible ? number.implicitWidth + 6 : 0) + (family.visible ? family.implicitWidth + 6 : 0)
                width: inner.implicitWidth + 20
                height: 24
                radius: 12
                color: Theme.bgMain
                border.width: 1
                border.color: Theme.border
                Accessible.role: Accessible.StaticText
                Accessible.name: label + (modelData.family ? ", " + qsTr("Familie") : "")
                Row {
                    id: inner
                    anchors.centerIn: parent
                    spacing: 6
                    RoleGlyph { anchors.verticalCenter: parent.verticalCenter; role: chip.modelData.role; size: 10; Accessible.ignored: true }
                    Text {
                        textFormat: Text.PlainText
                        // Die Nummer steht immer ganz da, der Name kürzt.
                        width: Math.max(0, Math.min(implicitWidth, 200, chips.width - 20 - chip.rest))
                        elide: Text.ElideRight
                        text: chip.modelData.title
                        color: chip.modelData.id >= 0 ? Theme.textBright : Theme.muted
                        font.pixelSize: 13
                        Accessible.ignored: true
                    }
                    Text {
                        id: number
                        textFormat: Text.PlainText
                        visible: text.length > 0
                        text: chip.modelData.id >= 0 ? "#" + chip.modelData.id : ""
                        color: Theme.textBright
                        font.pixelSize: 13
                        Accessible.ignored: true
                    }
                    Text {
                        id: family
                        textFormat: Text.PlainText
                        visible: chip.modelData.family
                        text: qsTr("Familie")
                        color: Theme.muted
                        font.pixelSize: 13
                        Accessible.ignored: true
                    }
                }
            }
        }
        UpdateButton {
            objectName: "moreCheckers"
            visible: list.people.length > 5
            role: "InText"
            singleHeight: 24
            text: list.all ? qsTr("Weniger zeigen") : qsTr("%1 weitere").arg(list.people.length - 5)
            onClicked: list.all = !list.all
        }
    }
    Text {
        objectName: "notOwn"
        textFormat: Text.PlainText
        visible: list.people.length > 0
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        text: qsTr("Wer an einem Auftrag selbst beteiligt ist, prüft ihn nicht.")
        color: Theme.muted
        font.pixelSize: 12
    }
    NoticeBox {
        objectName: "noChecker"
        visible: list.nobody
        Layout.fillWidth: true
        level: "warn"
        text: list.people.length > 0 ? qsTr("Starten Sie eine dieser Sitzungen wieder, oder geben Sie einer laufenden die Rolle.") : ""
        title: list.people.length === 1 ? qsTr("Der einzige Prüfer dieses Schritts läuft nicht. Bis er läuft, bleibt jeder Auftrag hier stehen.")
             : list.people.length > 1 ? qsTr("Keiner der %1 Prüfer dieses Schritts läuft. Bis einer läuft, bleibt jeder Auftrag hier stehen.").arg(list.people.length)
             : !list.review ? qsTr("Niemand im Projekt oder in der Familie ist Tester. Jeder Auftrag bleibt an diesem Schritt stehen.")
             : list.wanted.length > 0 ? list.host.fill(qsTr("Kein Reviewer trägt das Prüfprofil „%1“. Jeder Auftrag bleibt an diesem Schritt stehen."), [list.host.profileLabel(list.wanted)])
             : qsTr("Niemand im Projekt oder in der Familie ist Reviewer. Jeder Auftrag bleibt an diesem Schritt stehen.")
        UpdateButton {
            id: makeButton
            objectName: "makeChecker"
            visible: list.host.roleOffered
            enabled: !list.noProfileYet
            singleHeight: 28
            Layout.maximumWidth: parent.width
            wrapText: true
            text: list.review ? qsTr("Sitzung zum Reviewer machen …") : qsTr("Sitzung zum Tester machen …")
            onClicked: {
                list.choices = list.host.idleSessions()
                menu.popup(makeButton, 0, makeButton.height + 4)
            }
        }
        Text {
            objectName: "saveProfileFirst"
            textFormat: Text.PlainText
            visible: makeButton.visible && list.noProfileYet
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("Speichern Sie zuerst das neue Prüfprofil.")
            color: Theme.textBright
            font.pixelSize: 12
        }
    }
    ThemedMenu {
        id: menu
        objectName: "makeCheckerMenu"
        Instantiator {
            model: list.choices
            delegate: NameMenuItem {
                required property var modelData
                objectName: "makeCheckerItem"
                label: modelData.label
                onTriggered: list.host.requestRole(modelData.uid, list.review ? "reviewer" : "tester", list.host.storedProfileName(list.wanted))
            }
            onObjectAdded: (i, o) => menu.insertItem(i, o)
            onObjectRemoved: (i, o) => menu.removeItem(o)
        }
        AppMenuItem {
            id: note
            objectName: "makeCheckerNote"
            enabled: false
            implicitWidth: 320
            contentItem: Text {
                textFormat: Text.PlainText
                width: 300
                wrapMode: Text.Wrap
                text: list.choices.length === 0
                      ? qsTr("Keine Sitzung ohne Rolle. Starten Sie eine neue Sitzung im Projekt.")
                      : qsTr("Öffnet „Rolle und Zugehörigkeit“ und kommt hierher zurück. Ihr Entwurf bleibt erhalten, die Rolle gilt sofort.")
                color: Theme.textBright
                font.pixelSize: 12
            }
        }
    }
}
