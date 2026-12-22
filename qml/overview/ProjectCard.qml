import QtQuick
import QtQuick.Layouts
import QTmux

// Ein Projekt in der Übersicht (QTMUX-168, Entwurf Tafel 4): Kopf mit Kürzel und Anzahl,
// Prüfkette als Tore, Auslieferungsregel, Coordinator, „Führt aus“, „Prüft im Projekt“, Befunde
// und offene Aufträge. Eingeklappt eine Zeile mit Zählern je Rolle und Aufträgen.
// Eine Sitzung darf hierher gezogen werden; die Karte zeigt, was beim Loslassen passiert.
//
// `project` ist ein Eintrag P aus `RoleOverview.structure()`; `view` ist die `OverviewView`.
Rectangle {
    id: pc
    required property var project
    // Die `OverviewView`, die diese Datei einbindet. Bewusst NICHT als `OverviewView` getypt:
    // OverviewView benennt diesen Typ, und ein Rückbezug auf den Typ ergibt einen Zyklus, den
    // Qt 6.10 ablehnt („Cyclic dependency detected“, die App startet nicht; Qt 6.11 lässt ihn
    // durch). Regel: Keine Datei unter qml/overview/ benennt den Typ einer Datei, die sie einbindet.
    required property var view
    readonly property bool collapsed: view.isCollapsed("project:" + project.id)
    readonly property var visibleCoordinators: project.coordinators.filter(s => view.matchesIn(s, project))
    readonly property var visibleDoers: project.doers.filter(s => view.matchesIn(s, project))
    readonly property var visibleCheckers: project.checkers.filter(s => view.matchesIn(s, project))
    readonly property var visibleOthers: project.others.filter(s => view.matchesIn(s, project))
    readonly property var tasks: view.tasksOf(project)
    property string dropText: ""
    property bool dropAllowed: false
    // Nachbesserung P10: Ablegen öffnet den Dialog ohne Rolle (die bisherige geht hier nicht).
    property bool dropChooseRole: false

    objectName: "project-" + project.id
    implicitHeight: col.implicitHeight + 22
    radius: 10
    color: "transparent"
    border.width: dropText.length > 0 ? 0 : 1
    border.color: Theme.border

    DashedFrame {
        anchors.fill: parent
        visible: pc.dropText.length > 0
        radius: pc.radius
        color: pc.dropAllowed ? Theme.accent : Theme.danger
    }

    ColumnLayout {
        id: col
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 12
        anchors.topMargin: 10
        spacing: 8

        // Kopf
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Caret {
                open: !pc.collapsed
                objectName: "caret-project-" + pc.project.id
                Accessible.name: pc.collapsed ? qsTr("„%1“ ausklappen").arg(pc.project.name)
                                              : qsTr("„%1“ einklappen").arg(pc.project.name)
                onToggled: pc.view.toggleCollapsed("project:" + pc.project.id)
            }
            Text {
                text: pc.project.name
                textFormat: Text.PlainText
                color: Theme.textBright
                font.pixelSize: 14
                font.bold: true
                elide: Text.ElideRight
                Layout.fillWidth: true
                Layout.maximumWidth: Math.min(Math.ceil(implicitWidth), pc.width * 0.55)
            }
            Rectangle {
                visible: pc.project.shortName.length > 0
                implicitWidth: kz.width + 8
                implicitHeight: kz.implicitHeight + 2
                radius: 4
                color: "transparent"
                border.color: Theme.border
                Text {
                    id: kz
                    width: Math.min(Math.ceil(implicitWidth), 56)
                    elide: Text.ElideRight
                    anchors.centerIn: parent
                    text: pc.project.shortName
                    textFormat: Text.PlainText
                    color: Theme.muted
                    font.pixelSize: 11
                    font.bold: true
                }
            }
            Item { Layout.fillWidth: true }
            Text {
                text: pc.project.maxSessions > 0
                      ? qsTr("%1 von höchstens %2 Sitzungen").arg(pc.project.sessionCount).arg(pc.project.maxSessions)
                      : (pc.project.sessionCount === 1 ? qsTr("1 Sitzung") : qsTr("%1 Sitzungen").arg(pc.project.sessionCount))
                textFormat: Text.PlainText
                elide: Text.ElideRight
                Layout.preferredWidth: Math.min(Math.ceil(implicitWidth), pc.width * 0.4)
                color: Theme.muted
                font.pixelSize: 11
            }
        }

        // Eingeklappt: Zähler je Rolle und Aufträge in einer Zeile.
        RowLayout {
            visible: pc.collapsed
            Layout.fillWidth: true
            spacing: 10
            Repeater {
                model: ["coordinator", "worker", "reviewer", "tester", "none"]
                delegate: RowLayout {
                    required property string modelData
                    readonly property int n: pc.project.roleCounts[modelData] || 0
                    visible: n > 0
                    spacing: 4
                    Item { implicitWidth: 10; implicitHeight: 10; RoleGlyph { role: modelData; size: 10 } }
                    Text {
                        Layout.preferredWidth: Math.min(Math.ceil(implicitWidth), 110)
                        elide: Text.ElideRight
                        text: modelData === "none" ? qsTr("%1 ohne Rolle").arg(parent.n) : String(parent.n)
                        textFormat: Text.PlainText
                        color: Theme.textBright
                        font.pixelSize: 12
                    }
                }
            }
            Item { Layout.fillWidth: true }
            Text {
                objectName: "taskCount-" + pc.project.id
                Layout.fillWidth: true
                Layout.maximumWidth: Math.ceil(implicitWidth)
                elide: Text.ElideRight
                text: qsTr("%1 · %2 zur Prüfung · %3 freigegeben")
                      .arg(pc.tasks.length === 1 ? qsTr("1 Auftrag") : qsTr("%1 Aufträge").arg(pc.tasks.length))
                      .arg(pc.tasks.filter(t => t.state === "in-review").length)
                      .arg(pc.tasks.filter(t => t.state === "approved" || t.state === "release-approved").length)
                textFormat: Text.PlainText
                color: Theme.muted
                font.pixelSize: 11
            }
        }

        // Prüfkette und Auslieferung
        Flow {
            id: chainFlow
            visible: !pc.collapsed
            Layout.fillWidth: true
            spacing: 6
            Text {
                visible: pc.project.gates.length > 0
                text: qsTr("Prüfkette")
                width: Math.min(Math.ceil(implicitWidth), chainFlow.width)
                elide: Text.ElideRight
                color: Theme.muted
                font.pixelSize: 11
                height: 18
                verticalAlignment: Text.AlignVCenter
            }
            Repeater {
                model: pc.project.gates
                delegate: Rectangle {
                    required property var modelData
                    height: 18
                    width: gateRow.implicitWidth + 16
                    radius: 9
                    color: "transparent"
                    border.color: Theme.border
                    Row {
                        id: gateRow
                        anchors.centerIn: parent
                        spacing: 5
                        Item { width: 9; height: 9; anchors.verticalCenter: parent.verticalCenter
                               RoleGlyph { role: modelData.role; size: 9 } }
                        Text {
                            width: Math.min(Math.ceil(implicitWidth), chainFlow.width - 30)
                            elide: Text.ElideRight
                            text: modelData.sessions.length > 0
                                  ? modelData.label + " · " + modelData.sessions.join(", ")
                                  : qsTr("%1 · unbesetzt").arg(modelData.label)
                            textFormat: Text.PlainText
                            color: modelData.sessions.length > 0 ? Theme.textBright : Theme.warn
                            font.pixelSize: 11
                        }
                    }
                }
            }
            Text {
                width: Math.min(Math.ceil(implicitWidth), parent.width)
                elide: Text.ElideRight
                text: pc.project.release
                textFormat: Text.PlainText
                color: Theme.muted
                font.pixelSize: 11
                height: 18
                verticalAlignment: Text.AlignVCenter
                leftPadding: pc.project.gates.length > 0 ? 6 : 0
            }
            UpdateButton {
                objectName: "projectSettings-" + pc.project.id
                visible: pc.view.settingsEnabled
                role: "Quiet"
                text: qsTr("Einstellungen …")
                textElide: Text.ElideRight
                width: Math.min(Math.ceil(implicitWidth), chainFlow.width)
                Accessible.name: qsTr("Einstellungen des Projekts „%1“").arg(pc.project.name)
                font.pixelSize: 11
                topPadding: 0; bottomPadding: 0
                implicitHeight: 18
                onClicked: pc.view.projectSettingsRequested(pc.project.id)
            }
            // Nur wenn es eine Familie gibt: Sonst gäbe es nichts zu wählen.
            UpdateButton {
                objectName: "projectFamily-" + pc.project.id
                visible: pc.view.familyEnabled && (pc.view.st.families || []).length > 0
                role: "Quiet"
                text: qsTr("Familie …")
                textElide: Text.ElideRight
                width: Math.min(Math.ceil(implicitWidth), chainFlow.width)
                Accessible.name: qsTr("Familie des Projekts „%1“ wählen").arg(pc.project.name)
                font.pixelSize: 11
                topPadding: 0; bottomPadding: 0
                implicitHeight: 18
                onClicked: pc.view.projectFamilyRequested(pc.project.id, pc.project.familyId || "", pc.project.name)
            }
        }

        // Befunde aus Hierarchy::check
        Repeater {
            model: pc.collapsed ? [] : pc.project.findings
            delegate: Text {
                required property var modelData
                Layout.fillWidth: true
                text: modelData.text
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: Theme.danger
                font.pixelSize: 12
                font.weight: Font.DemiBold
            }
        }

        // Coordinator
        Repeater {
            model: pc.collapsed ? [] : pc.visibleCoordinators
            delegate: OverviewCard {
                required property var modelData
                entry: modelData
                view: pc.view
                Layout.fillWidth: true
            }
        }

        // Führt aus / Prüft im Projekt, links die Linie „steuert“ vom Coordinator.
        ColumnLayout {
            visible: !pc.collapsed && (pc.visibleDoers.length + pc.visibleCheckers.length
                                       + pc.visibleOthers.length > 0 || pc.project.noOwnChecker.length > 0)
            Layout.fillWidth: true
            Layout.leftMargin: 14
            spacing: 6
            Item {
                id: steuertAnchor
                Layout.fillWidth: true
                implicitHeight: inner.implicitHeight
                // Linie „steuert“ vom Coordinator (1 px textBright, nur wenn es einen gibt).
                Rectangle {
                    visible: pc.project.coordinators.length > 0
                             && pc.visibleDoers.length + pc.visibleCheckers.length + pc.visibleOthers.length > 0
                    width: pc.view.hairline
                    height: parent.height
                    color: Theme.textBright
                }
                ColumnLayout {
                    id: inner
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.leftMargin: 12
                    spacing: 6
                    Text {
                        visible: pc.visibleDoers.length > 0
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        text: qsTr("Führt aus")
                        color: Theme.muted
                        font.pixelSize: 11
                    }
                    Repeater {
                        model: pc.visibleDoers
                        delegate: OverviewCard {
                            required property var modelData
                            entry: modelData
                            view: pc.view
                            Layout.fillWidth: true
                        }
                    }
                    Text {
                        visible: pc.visibleCheckers.length > 0
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        text: qsTr("Prüft im Projekt")
                        color: Theme.muted
                        font.pixelSize: 11
                        topPadding: 4
                    }
                    Repeater {
                        model: pc.visibleCheckers
                        delegate: OverviewCard {
                            required property var modelData
                            entry: modelData
                            view: pc.view
                            Layout.fillWidth: true
                        }
                    }
                    Text {
                        visible: pc.project.noOwnChecker.length > 0
                        Layout.fillWidth: true
                        text: pc.project.noOwnChecker
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                        color: Theme.muted
                        font.pixelSize: 12
                    }
                    Text {
                        visible: pc.visibleOthers.length > 0
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        text: qsTr("Ohne Rolle")
                        color: Theme.muted
                        font.pixelSize: 11
                        topPadding: 4
                    }
                    Repeater {
                        model: pc.visibleOthers
                        delegate: OverviewCard {
                            required property var modelData
                            entry: modelData
                            view: pc.view
                            Layout.fillWidth: true
                        }
                    }
                }
            }
        }

        // Satz beim Ziehen: erlaubt (accent) oder der Grund (danger).
        Rectangle {
            visible: pc.dropText.length > 0
            Layout.fillWidth: true
            implicitHeight: dropLabel.implicitHeight + 16
            radius: 8
            color: Theme.bgMain
            border.color: pc.dropAllowed ? Theme.accent : Theme.danger
            Text {
                id: dropLabel
                objectName: "dropText"
                anchors.fill: parent
                anchors.margins: 8
                text: pc.dropText
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: pc.dropAllowed ? Theme.textBright : Theme.danger
                font.pixelSize: 12
                font.weight: pc.dropAllowed ? Font.Normal : Font.DemiBold
            }
        }

        // Offene Aufträge
        ColumnLayout {
            visible: !pc.collapsed && pc.tasks.length > 0
            Layout.fillWidth: true
            spacing: 5
            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.border }
            Text { Layout.fillWidth: true; elide: Text.ElideRight; text: qsTr("Offene Aufträge"); color: Theme.muted; font.pixelSize: 11; font.bold: true }
            Repeater {
                model: pc.tasks
                delegate: RowLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 8
                    Text {
                        Layout.preferredWidth: 44
                        elide: Text.ElideRight
                        text: modelData.taskId
                        textFormat: Text.PlainText
                        font.family: pc.view.monoFamily
                        font.pixelSize: 12
                        color: Theme.textBright
                    }
                    Text {
                        Layout.fillWidth: true
                        text: modelData.title
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        font.pixelSize: 12
                        color: Theme.textBright
                    }
                    Text {
                        text: modelData.who
                        elide: Text.ElideRight
                        Layout.preferredWidth: Math.min(Math.ceil(implicitWidth), 60)
                        textFormat: Text.PlainText
                        font.pixelSize: 12
                        color: Theme.muted
                    }
                    Text {
                        Layout.preferredWidth: 176
                        text: modelData.stateText
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        font.pixelSize: 12
                        color: modelData.waitsForYou ? Theme.warn : modelData.state === "rework" ? Theme.warn : Theme.muted
                        font.weight: modelData.waitsForYou ? Font.DemiBold : Font.Normal
                    }
                }
            }
        }
    }

    DropArea {
        anchors.fill: parent
        keys: ["qtmux-session"]
        onEntered: {
            const r = pc.view.overview.dropCheck(pc.view.dragUid, "project", pc.project.id, "")
            pc.dropAllowed = r.allowed
            pc.dropChooseRole = r.chooseRole === true
            pc.dropText = r.text
            pc.view.hover(pc, r.allowed, r.text)
        }
        onExited: { pc.dropText = ""; pc.view.hover(null, false, "") }
        onDropped: {
            const ok = pc.dropAllowed
            pc.dropText = ""
            pc.view.hover(null, false, "")
            if (ok) pc.view.requestDialog(pc.view.dragUid, "project", pc.project.id, pc.dropChooseRole ? "none" : "")
        }
    }
}
