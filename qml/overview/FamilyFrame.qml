import QtQuick
import QtQuick.Layouts
import QTmux

// Eine Familie in der Übersicht (QTMUX-168, Entwurf Tafel 4): Rahmen mit Kopf, in der Mitte der
// Meta-Coordinator, rechts „An der Familie, für alle Projekte“, darunter die Linien „steuert“
// zu den Projekten und die Projektkarten. Gibt es keine Familie, gibt es diesen Rahmen nicht.
// Eine Sitzung darf auf den Kopf gezogen werden (Zugehörigkeit zur Familie).
Rectangle {
    id: ff
    required property var family
    // Die `OverviewView`, die diese Datei einbindet. Bewusst NICHT als `OverviewView` getypt:
    // OverviewView benennt diesen Typ, und ein Rückbezug auf den Typ ergibt einen Zyklus, den
    // Qt 6.10 ablehnt („Cyclic dependency detected“, die App startet nicht; Qt 6.11 lässt ihn
    // durch). Regel: Keine Datei unter qml/overview/ benennt den Typ einer Datei, die sie einbindet.
    required property var view
    required property int columns
    readonly property bool keepsPlace: true   // ScrollKeeper
    readonly property bool collapsed: view.isCollapsed("family:" + family.id)
    readonly property var metas: family.sessions.filter(s => s.role === "meta-coordinator" && view.matchesInFamily(s, family))
    readonly property var atFamily: family.sessions.filter(s => s.role !== "meta-coordinator" && view.matchesInFamily(s, family))
    readonly property var projects: family.projects.filter(p => view.projectVisible(p))
    readonly property var tasks: view.tasksOf("family", family.id)
    property string dropText: ""
    property bool dropAllowed: false
    // Nachbesserung P10: Ablegen öffnet den Dialog ohne Rolle (die bisherige geht hier nicht).
    property bool dropChooseRole: false

    objectName: "family-" + family.id
    implicitHeight: col.implicitHeight + 32
    radius: 12
    color: "transparent"
    border.color: Theme.border
    border.width: projectOver ? 0 : 1
    // Eine Projektkarte schwebt über dem Rahmen und käme beim Loslassen hinein.
    property bool projectOver: false
    property bool projectAllowed: false
    Keys.onPressed: (e) => { if (ff.view.menuKey(e, "family", ff.family.id)) e.accepted = true }

    DashedFrame {
        anchors.fill: parent
        visible: ff.projectOver
        radius: ff.radius
        color: ff.projectAllowed ? Theme.accent : Theme.danger
    }
    // Unter dem Inhalt: Karten und Knöpfe haben ihre eigenen Klicks.
    MouseArea {
        anchors.fill: parent
        acceptedButtons: ff.view.familyEnabled ? Qt.RightButton : Qt.NoButton
        onClicked: ff.view.openMenu("family", ff.family.id, null)
    }
    // Der ganze Rahmen ist das Ziel. Über der eigenen Familie geschieht nichts, und nichts sieht verboten aus.
    DropArea {
        objectName: "familyDrop-" + ff.family.id
        anchors.fill: parent
        keys: ["qtmux-project"]
        onEntered: {
            if (ff.view.dragFamily === ff.family.id) return
            const r = ff.view.familyDropCheck(ff.family.id)
            ff.projectAllowed = r.allowed
            ff.projectOver = true
            ff.view.hover(ff, r.allowed, r.text)
        }
        onExited: { ff.projectOver = false; ff.view.hover(null, false, "") }
        onDropped: {
            const ok = ff.projectOver && ff.projectAllowed
            ff.projectOver = false
            ff.view.hover(null, false, "")
            if (ok) ff.view.projectMoveRequested(ff.view.dragUid, ff.family.id)
        }
    }

    ColumnLayout {
        id: col
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.leftMargin: 18
        anchors.rightMargin: 18
        anchors.topMargin: 14
        spacing: 10

        // Kopf (Ziel beim Ziehen)
        Item {
            Layout.fillWidth: true
            implicitHeight: head.implicitHeight + 8
            DashedFrame {
                anchors.fill: parent
                anchors.margins: -4
                visible: ff.dropText.length > 0
                radius: 6
                color: ff.dropAllowed ? Theme.accent : Theme.danger
            }
            // Reicht die Breite nicht für Name, Zahlen und Knöpfe, stehen die Knöpfe in einer eigenen
            // Zeile, und zuerst kürzen die Zahlen: Der Name der Familie bleibt lesbar. Gerechnet wird mit den
            // wirklichen Breiten, nicht mit denen einer bestimmten Schrift.
            GridLayout {
                id: head
                readonly property bool roomy: width >= knobs.implicitWidth + familyName.implicitWidth + counts.implicitWidth + 60
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                columns: roomy ? 4 : 3
                columnSpacing: 10
                rowSpacing: 4
                Caret {
                    open: !ff.collapsed
                    Accessible.name: ff.collapsed ? qsTr("„%1“ ausklappen").arg(ff.family.name)
                                                  : qsTr("„%1“ einklappen").arg(ff.family.name)
                    onToggled: ff.view.toggleCollapsed("family:" + ff.family.id)
                }
                Text {
                    id: familyName
                    objectName: "familyTitle-" + ff.family.id
                    text: ff.family.name.toUpperCase()
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                    Layout.maximumWidth: Math.ceil(implicitWidth)
                    Layout.minimumWidth: Math.min(Math.ceil(implicitWidth), head.width * 0.75)
                    textFormat: Text.PlainText
                    color: Theme.textBright
                    font.pixelSize: 13
                    font.bold: true
                    font.letterSpacing: 0.8
                }
                Text {
                    id: counts
                    Layout.fillWidth: true
                    objectName: "familyCount-" + ff.family.id
                    text: qsTr("Familie · %1 · %2")
                          .arg(ff.family.sessionCount === 1 ? qsTr("1 Sitzung") : qsTr("%1 Sitzungen").arg(ff.family.sessionCount))
                          .arg(ff.family.projectCount === 1 ? qsTr("1 Projekt") : qsTr("%1 Projekte").arg(ff.family.projectCount))
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    color: Theme.muted
                    font.pixelSize: 12
                }
                RowLayout {
                    id: knobs
                    objectName: "familyKnobs-" + ff.family.id
                    Layout.columnSpan: head.roomy ? 1 : 3
                    Layout.alignment: Qt.AlignRight
                    spacing: 10
                    UpdateButton {
                        objectName: "assignProjects-" + ff.family.id
                        visible: ff.view.familyEnabled
                        role: "Quiet"
                        text: qsTr("Projekte zuordnen …")
                        textElide: Text.ElideRight
                        Layout.preferredWidth: Math.min(Math.ceil(implicitWidth), ff.width * 0.3)
                        Accessible.name: qsTr("Projekte der Familie „%1“ zuordnen").arg(ff.family.name)
                        font.pixelSize: 12
                        topPadding: 0; bottomPadding: 0
                        implicitHeight: 22
                        onClicked: ff.view.familyAssignRequested(ff.family.id)
                    }
                    UpdateButton {
                        objectName: "familySet-" + ff.family.id
                        visible: ff.view.settingsEnabled
                        role: "Quiet"
                        text: qsTr("Rollensatz …")
                        textElide: Text.ElideRight
                        Layout.preferredWidth: Math.min(Math.ceil(implicitWidth), ff.width * 0.3)
                        Accessible.name: qsTr("Rollensatz für die Familie „%1“ anlegen").arg(ff.family.name)
                        font.pixelSize: 12
                        topPadding: 0; bottomPadding: 0
                        implicitHeight: 22
                        onClicked: ff.view.familySetRequested(ff.family.id)
                    }
                    UpdateButton {
                        objectName: "renameFamily-" + ff.family.id
                        visible: ff.view.familyEnabled
                        role: "Quiet"
                        text: qsTr("Umbenennen …")
                        textElide: Text.ElideRight
                        Layout.preferredWidth: Math.min(Math.ceil(implicitWidth), ff.width * 0.3)
                        Accessible.name: qsTr("Familie „%1“ umbenennen").arg(ff.family.name)
                        font.pixelSize: 12
                        topPadding: 0; bottomPadding: 0
                        implicitHeight: 22
                        onClicked: ff.view.familyRenameRequested(ff.family.id)
                    }
                }
            }
            DropArea {
                anchors.fill: parent
                keys: ["qtmux-session"]
                onEntered: {
                    const r = ff.view.overview.dropCheck(ff.view.dragUid, "family", ff.family.id, "")
                    ff.dropAllowed = r.allowed
                    ff.dropChooseRole = r.chooseRole === true
                    ff.dropText = r.text
                    ff.view.hover(ff, r.allowed, r.text)
                }
                onExited: { ff.dropText = ""; ff.view.hover(null, false, "") }
                onDropped: {
                    const ok = ff.dropAllowed
                    ff.dropText = ""
                    ff.view.hover(null, false, "")
                    if (ok) ff.view.requestDialog(ff.view.dragUid, "family", ff.family.id, ff.dropChooseRole ? "none" : "")
                }
            }
        }
        Text {
            visible: ff.dropText.length > 0
            Layout.fillWidth: true
            text: ff.dropText
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            color: ff.dropAllowed ? Theme.textBright : Theme.danger
            font.pixelSize: 12
        }

        // Nachbesserung P10: Befunde am Familienknoten (zwei Meta-Coordinatoren, Rolle am
        // falschen Platz), wie die Befunde an der Projektkarte.
        Repeater {
            model: KeyedListModel { keys: ["kind", "text"]; items: ff.collapsed ? [] : (ff.family.findings || []) }
            delegate: Text {
                required property var modelData
                objectName: "familyFinding"
                Layout.fillWidth: true
                text: modelData.text
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: Theme.danger
                font.pixelSize: 12
                font.weight: Font.DemiBold
            }
        }

        TaskList {
            visible: !ff.collapsed && ff.tasks.length > 0
            Layout.fillWidth: true
            tasks: ff.tasks
            view: ff.view
        }

        // Meta-Coordinator in der Mitte, rechts die Sitzungen an der Familie.
        // Schmal: der Kasten „An der Familie“ steht unter dem Meta-Coordinator statt daneben.
        Item {
            id: metaRow
            visible: !ff.collapsed && (ff.metas.length + ff.atFamily.length > 0)
            Layout.fillWidth: true
            readonly property bool stacked: width < 248 + 2 * 200
            implicitHeight: stacked
                ? metaCol.implicitHeight + (famBox.visible ? famBox.height + (ff.metas.length > 0 ? 10 : 0) : 0)
                : Math.max(metaCol.implicitHeight, famCol.implicitHeight + 14)
            ColumnLayout {
                id: metaCol
                width: Math.min(248, parent.width)
                x: metaRow.stacked ? (parent.width - width) / 2 : (parent.width - width) / 2
                y: metaRow.stacked ? 0 : parent.height - implicitHeight
                spacing: 6
                Repeater {
                    model: KeyedListModel { keys: ["uid"]; items: ff.metas }
                    delegate: OverviewCard {
                        required property var modelData
                        entry: modelData
                        view: ff.view
                        Layout.fillWidth: true
                    }
                }
            }
            Rectangle {
                id: famBox
                objectName: "familyMembers"
                visible: ff.atFamily.length > 0
                width: metaRow.stacked ? parent.width : Math.min(260, (parent.width - metaCol.width) / 2 - 12)
                height: famCol.implicitHeight + 14
                x: parent.width - width
                y: parent.height - height
                radius: 8
                color: "transparent"
                DashedFrame { anchors.fill: parent; radius: 8; lineWidth: 1; color: Theme.border }
                ColumnLayout {
                    id: famCol
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 7
                    spacing: 6
                    Text {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        text: qsTr("An der Familie, für alle Projekte")
                        color: Theme.muted
                        font.pixelSize: 11
                    }
                    Repeater {
                        model: KeyedListModel { keys: ["uid"]; items: ff.atFamily }
                        delegate: OverviewCard {
                            required property var modelData
                            entry: modelData
                            view: ff.view
                            Layout.fillWidth: true
                        }
                    }
                }
            }
        }

        // Linien „steuert“ vom Meta-Coordinator zu den Projekten (eine je Spalte).
        Item {
            id: lines
            visible: !ff.collapsed && ff.metas.length > 0 && ff.projects.length > 0
            Layout.fillWidth: true
            implicitHeight: 28
            readonly property int cols: Math.min(ff.columns, ff.projects.length)
            readonly property real colW: (width - (cols - 1) * 24) / Math.max(1, cols)
            Rectangle { objectName: "steuertStem"; x: lines.width / 2; y: 0; width: ff.view.hairline; height: 14; color: Theme.textBright }
            Rectangle {
                visible: lines.cols > 1
                x: lines.colW / 2
                y: 14
                width: Math.max(0, lines.width - lines.colW)
                height: ff.view.hairline
                color: Theme.textBright
            }
            Repeater {
                model: lines.cols
                delegate: Rectangle {
                    required property int index
                    x: lines.cols > 1 ? index * (lines.colW + 24) + lines.colW / 2 : lines.width / 2
                    y: 14
                    width: ff.view.hairline
                    height: 14
                    color: Theme.textBright
                }
            }
        }

        GridLayout {
            visible: !ff.collapsed
            Layout.fillWidth: true
            columns: ff.columns
            columnSpacing: 24
            rowSpacing: 24
            Repeater {
                model: KeyedListModel { keys: ["id"]; items: ff.projects }
                delegate: ProjectCard {
                    required property var modelData
                    project: modelData
                    view: ff.view
                    Layout.fillWidth: true
                    Layout.preferredWidth: 10   // gleich breite Spalten
                    Layout.alignment: Qt.AlignTop
                }
            }
        }

        // Eingeklappt: die Projekte als Kopfzeilen.
        Repeater {
            model: KeyedListModel { keys: ["id"]; items: ff.collapsed ? ff.projects : [] }
            delegate: Text {
                required property var modelData
                Layout.fillWidth: true
                text: modelData.name + (modelData.shortName.length > 0 ? " (" + modelData.shortName + ")" : "")
                      + " · " + (modelData.sessionCount === 1 ? qsTr("1 Sitzung") : qsTr("%1 Sitzungen").arg(modelData.sessionCount))
                textFormat: Text.PlainText
                elide: Text.ElideRight
                color: Theme.textBright
                font.pixelSize: 12
            }
        }
    }
}
