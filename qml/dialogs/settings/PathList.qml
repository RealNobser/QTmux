pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QTmux

// Linke Spalte der „Projekteinstellungen“ (QTMUX-187): der Weg eines Auftrags von oben nach unten, zugleich die
// Auswahl. EINE Station für Tab; darin wandert `cursor` mit den Pfeiltasten. Auf einem Schritt, der bleibt, und
// auf den Einträgen darunter wählt er sofort; auf „hinzufügen“ und auf Entferntem steht er nur.
Control {
    id: list
    required property var host
    readonly property ProjectDraft draft: host.draft
    property string cursor: "@add"
    readonly property var order: {
        const ids = draft.rev >= 0 ? draft.rowsOf(draft.steps).map(s => s.sid) : []
        return ids.concat(["@add", "@release", "@profiles", "@max"])
    }
    readonly property var live: draft.rev >= 0 ? draft.liveSteps() : []
    signal revealRequested(Item item)

    focusPolicy: Qt.StrongFocus
    padding: 0
    Accessible.role: Accessible.List
    Accessible.name: live.length === 1 ? qsTr("Weg eines Auftrags, 1 Prüfschritt")
                                       : qsTr("Weg eines Auftrags, %1 Prüfschritte").arg(live.length)

    function isGone(id) { const s = draft.step(id); return s !== null && s.gone }
    function place(id) {
        cursor = id
        if (id !== "@add" && !isGone(id)) host.choose(id)
        Qt.callLater(reveal)
    }
    function reveal() { const r = rowOf(cursor); if (r) list.revealRequested(r) }
    function rowOf(id) {
        for (let i = 0; i < rows.count; ++i) if (rows.itemAt(i) && rows.itemAt(i).sid === id) return rows.itemAt(i)
        return id === "@add" ? addRow : id === "@release" ? releaseRow : id === "@profiles" ? profilesRow : id === "@max" ? maxRow : null
    }
    function walk(by) {
        const at = Math.max(0, order.indexOf(cursor))
        const to = Math.max(0, Math.min(order.length - 1, at + by))
        if (to !== at) place(order[to])
    }
    function enter() {
        if (cursor === "@add") openAdd()
        else if (isGone(cursor)) { const id = cursor; draft.restoreStep(id); place(id) }
        else host.focusDetails()
    }
    function openAdd() { addMenu.popup(addRow, 28, addRow.height) }
    readonly property bool dragging: dragged.length > 0
    property string dragged: ""
    property real dragBy: 0
    function cancelDrag() { dragged = ""; dragBy = 0 }
    // Zahl der bleibenden Schritte, deren Mitte über der des gezogenen liegt, plus eins.
    function dropNumber() {
        const me = rowOf(dragged)
        if (!me) return 0
        const y = me.y + me.height / 2 + dragBy
        let n = 1
        for (let i = 0; i < rows.count; ++i) {
            const r = rows.itemAt(i)
            if (r !== me && !r.gone && r.y + r.height / 2 < y) ++n
        }
        return n
    }

    Connections {
        target: list.host
        function onPlaceChanged() {
            const p = list.host.place
            // Nach dem Entfernen bleibt er auf der durchgestrichenen Zeile: Enter holt sie zurück.
            if (!list.isGone(list.cursor) || list.order.indexOf(list.cursor) < 0) list.cursor = p === "@empty" ? "@add" : p
        }
    }
    Keys.onPressed: (e) => {
        const step = draft.step(cursor)
        const plain = e.modifiers === Qt.NoModifier || e.modifiers === Qt.KeypadModifier
        const alt = (e.modifiers & ~Qt.KeypadModifier) === Qt.AltModifier
        if (alt && (e.key === Qt.Key_Up || e.key === Qt.Key_Down)) {
            if (step && !step.gone) { host.moveStep(cursor, e.key === Qt.Key_Up ? -1 : 1); Qt.callLater(reveal) }
        } else if (plain && e.key === Qt.Key_Up) walk(-1)
        else if (plain && e.key === Qt.Key_Down) walk(1)
        else if (plain && (e.key === Qt.Key_Delete || e.key === Qt.Key_Backspace) && step && !step.gone) {
            if (!e.isAutoRepeat) host.removeStep(cursor)
        } else if (plain && e.key === Qt.Key_Space) { if (!e.isAutoRepeat) enter() }
        else return
        e.accepted = true
    }

    component Rail: Item {
        id: rail
        property string mark: "dot"         // dot, number, add, done, release, none
        property string label: ""
        property bool above: true
        property bool below: true
        property bool dashed: false
        Layout.preferredWidth: 20
        Layout.fillHeight: true
        Rectangle {
            visible: !rail.dashed
            x: 9; width: 2
            y: rail.above ? 0 : parent.height / 2
            height: rail.above && rail.below ? parent.height : parent.height / 2
            color: Theme.muted
            opacity: 0.55
        }
        Column {
            visible: rail.dashed
            x: 9
            spacing: 3
            Repeater { model: 4; Rectangle { width: 2; height: 4; color: Theme.muted; opacity: 0.55 } }
        }
        Rectangle {
            visible: rail.mark !== "none"
            anchors.centerIn: parent
            readonly property bool big: rail.mark === "number" || rail.mark === "add"
            width: big ? 20 : 10
            height: width
            radius: rail.mark === "release" ? 2 : width / 2
            color: rail.mark === "done" ? Theme.ok : Theme.bgMain
            border.width: big ? 1.5 : 2
            border.color: rail.mark === "done" ? Theme.ok : Theme.muted
            Text {
                anchors.centerIn: parent
                textFormat: Text.PlainText
                text: rail.mark === "add" ? "+" : rail.label
                color: Theme.textBright
                font.pixelSize: 11
                font.bold: true
            }
        }
    }
    component PathRow: Rectangle {
        id: row
        property string sid: ""
        property bool gone: false
        readonly property bool on: list.host.place === sid && !gone
        readonly property bool strong: on || hover.hovered      // dort trägt `muted` als Schrift nicht
        property string spoken: ""
        default property alias items: line.data
        Layout.fillWidth: true
        radius: 8
        color: on ? Theme.sidebarSelected : hover.hovered ? Theme.sidebarHover : "transparent"
        Accessible.role: Accessible.ListItem
        Accessible.name: spoken
        Accessible.selectable: true
        Accessible.selected: on
        Accessible.focused: list.activeFocus && list.cursor === sid
        Accessible.onPressAction: list.press(sid)
        RowLayout {
            id: line
            anchors.fill: parent
            anchors.leftMargin: 8
            anchors.rightMargin: 8
            spacing: 8
        }
        Rectangle {
            objectName: "cursorRing"
            anchors.fill: parent
            anchors.margins: -1
            radius: 9
            color: "transparent"
            border.width: 2
            border.color: Theme.accent
            visible: list.visualFocus && list.cursor === row.sid
        }
        HoverHandler { id: hover; enabled: list.enabled }
        TapHandler {
            enabled: list.enabled
            onTapped: { list.forceActiveFocus(Qt.MouseFocusReason); list.press(row.sid) }
        }
    }
    function press(id) {
        place(id)
        if (id === "@add") openAdd()
        else if (!isGone(id)) host.showDetails()
    }
    component Heading: Text {
        textFormat: Text.PlainText
        Layout.fillWidth: true
        leftPadding: 8
        rightPadding: 8
        bottomPadding: 6
        elide: Text.ElideRight
        color: Theme.muted
        font.pixelSize: 12
        font.weight: Font.DemiBold
    }

    contentItem: ColumnLayout {
        spacing: 0
        Heading { text: qsTr("Weg eines Auftrags") }
        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 26
            Layout.leftMargin: 8
            spacing: 8
            Rail { mark: "dot"; above: false }
            Text { textFormat: Text.PlainText; Layout.fillWidth: true; elide: Text.ElideRight; text: qsTr("Zur Prüfung gemeldet"); color: Theme.muted; font.pixelSize: 13 }
        }
        Repeater {
            id: rows
            model: list.draft.steps
            delegate: PathRow {
                id: stepRow
                objectName: "stepRow"
                required sid
                required gone
                required property string name
                required property string kind
                required property string profile
                required property string instructions
                readonly property var entry: ({ sid: sid, gone: gone, kind: kind, profile: profile })
                readonly property var people: gone ? [] : list.host.checkersOf(entry)
                readonly property int number: list.draft.rev >= 0 ? list.draft.numberOf(sid) : 0
                readonly property bool stuck: !gone && list.host.running(people).length === 0
                // Ein angefangenes „Neues Prüfprofil“, dessen Kasten gerade zu ist.
                readonly property bool begun: list.host.typedProfile && list.host.newFor === sid && !(list.host.creating && list.host.place === sid)
                readonly property bool asleep: stuck && people.length > 0
                readonly property string kindName: kind === "test" ? qsTr("Test") : qsTr("Review")
                readonly property string who: list.host.shortPeople(kind, people)
                readonly property string label: name.trim().length > 0 ? name.trim() : "…"
                Layout.preferredHeight: 42
                z: list.dragged === sid ? 2 : 0
                opacity: list.dragged === sid ? 0.85 : 1
                transform: Translate { y: list.dragged === stepRow.sid ? list.dragBy : 0 }
                spoken: gone ? label + ", " + qsTr("entfernt")
                      : asleep ? list.host.fill(qsTr("Prüfschritt %1 von %2: %3, %4, kein Prüfer läuft"), [number, list.live.length, label, kindName])
                      : stuck ? list.host.fill(qsTr("Prüfschritt %1 von %2: %3, %4, kein Prüfer"), [number, list.live.length, label, kindName])
                              : list.host.fill(qsTr("Prüfschritt %1 von %2: %3, %4, Prüfer: %5"), [number, list.live.length, label, kindName, who])
                Rail { mark: "number"; label: stepRow.gone ? "" : stepRow.number }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    opacity: stepRow.gone ? 0.75 : 1
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        RoleGlyph { role: stepRow.kind === "test" ? "tester" : "reviewer"; size: 10; Accessible.ignored: true }
                        Text {
                            objectName: "rowName"
                            textFormat: Text.PlainText
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            text: stepRow.label
                            color: Theme.textBright
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                            font.strikeout: stepRow.gone
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 4
                        WarnSign { visible: stepRow.stuck || stepRow.begun }
                        Text {
                            objectName: "rowSub"
                            textFormat: Text.PlainText
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            text: stepRow.gone ? qsTr("entfernt")
                                : stepRow.begun ? qsTr("neues Prüfprofil angefangen")
                                : stepRow.asleep ? qsTr("kein Prüfer läuft, hält alles an")
                                : stepRow.stuck ? qsTr("kein Prüfer, hält alles an")
                                : stepRow.who + (stepRow.instructions.trim().length === 0 ? " · " + qsTr("ohne Anweisung") : "")
                            color: stepRow.strong ? Theme.textBright : stepRow.stuck || stepRow.begun ? Theme.warn : Theme.muted
                            font.pixelSize: 11
                        }
                    }
                }
                UpdateButton {
                    objectName: "stepUndo"
                    visible: stepRow.gone
                    focusPolicy: Qt.NoFocus         // die Liste ist EINE Station; Enter auf der Zeile tut dasselbe
                    role: "InText"
                    singleHeight: 24
                    font.pixelSize: 12
                    text: qsTr("Rückgängig")
                    Accessible.name: list.host.fill(qsTr("%1 zurückholen"), [stepRow.label])
                    onClicked: { const id = stepRow.sid; list.draft.restoreStep(id); list.place(id) }
                }
                DragHandler {
                    id: drag
                    // Kein Ziel: Bewegt wird nur das Bild der Zeile, umsortiert erst beim Loslassen.
                    target: null
                    xAxis.enabled: false
                    enabled: list.enabled && !stepRow.gone && list.live.length > 1
                    cursorShape: active ? Qt.ClosedHandCursor : undefined
                    grabPermissions: PointerHandler.CanTakeOverFromAnything
                    onActiveChanged: {
                        if (active) { list.dragged = stepRow.sid; list.dragBy = 0; return }
                        if (list.dragged !== stepRow.sid) return    // abgebrochen
                        const to = list.dropNumber(), id = stepRow.sid
                        list.cancelDrag()
                        list.host.moveStepTo(id, to)
                    }
                    onTranslationChanged: if (active && list.dragged === stepRow.sid) list.dragBy = translation.y
                }
            }
        }
        RowLayout {
            objectName: "chainEmpty"
            visible: list.live.length === 0
            Layout.fillWidth: true
            Layout.preferredHeight: 26
            Layout.leftMargin: 8
            spacing: 8
            Rail { mark: "none"; dashed: true }
            Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: qsTr("keine Prüfung"); color: Theme.warn; font.pixelSize: 13; font.weight: Font.DemiBold }
        }
        PathRow {
            id: addRow
            objectName: "addStep"
            sid: "@add"
            Layout.preferredHeight: 30
            spoken: qsTr("Prüfschritt hinzufügen")
            Rail { mark: "add" }
            Text { textFormat: Text.PlainText; Layout.fillWidth: true; elide: Text.ElideRight; text: qsTr("Prüfschritt hinzufügen"); color: Theme.textBright; font.pixelSize: 13; font.weight: Font.DemiBold }
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 26
            Layout.leftMargin: 8
            spacing: 8
            Rail { mark: "done" }
            Text { textFormat: Text.PlainText; Layout.fillWidth: true; elide: Text.ElideRight; text: qsTr("Freigegeben"); color: Theme.textBright; font.pixelSize: 13; font.weight: Font.DemiBold }
        }
        PathRow {
            id: releaseRow
            objectName: "releaseRow"
            sid: "@release"
            readonly property bool agent: list.draft.release === "next-higher"
            readonly property string sub: agent ? qsTr("Freigabe durch einen Agenten") : qsTr("Freigabe nur durch Sie")
            Layout.preferredHeight: 42
            spoken: qsTr("Auslieferung") + ", " + sub
            Rail { mark: "release"; below: false }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0
                Text { textFormat: Text.PlainText; Layout.fillWidth: true; elide: Text.ElideRight; text: qsTr("Auslieferung"); color: Theme.textBright; font.pixelSize: 13; font.weight: Font.DemiBold }
                Text {
                    objectName: "releaseSub"
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    text: releaseRow.sub
                    color: releaseRow.strong ? Theme.textBright : releaseRow.agent ? Theme.warn : Theme.muted
                    font.pixelSize: 11
                    font.weight: releaseRow.agent ? Font.DemiBold : Font.Normal
                }
            }
        }
        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; Layout.margins: 4; Layout.topMargin: 10; Layout.bottomMargin: 8; color: Theme.border }
        Heading { text: qsTr("Für das ganze Projekt") }
        PathRow {
            id: profilesRow
            objectName: "profilesRow"
            sid: "@profiles"
            readonly property int number: list.draft.rev >= 0 ? list.draft.liveProfiles().length : 0
            readonly property bool stray: list.host.strayReviewers.length > 0
            Layout.preferredHeight: 28
            spoken: qsTr("Prüfprofile") + ", " + number
            Text { textFormat: Text.PlainText; Layout.fillWidth: true; elide: Text.ElideRight; text: qsTr("Prüfprofile"); color: Theme.textBright; font.pixelSize: 13 }
            WarnSign { objectName: "strayMark"; visible: profilesRow.stray }
            Text { objectName: "profilesCount"; textFormat: Text.PlainText; text: profilesRow.number; color: profilesRow.strong ? Theme.textBright : Theme.muted; font.pixelSize: 13 }
        }
        PathRow {
            id: maxRow
            objectName: "maxRow"
            sid: "@max"
            readonly property int most: list.draft.maxText.length > 0 ? parseInt(list.draft.maxText, 10) : 0
            readonly property string value: most > 0 ? qsTr("%1 von %2").arg(list.host.now.sessions || 0).arg(most) : qsTr("keine Grenze")
            Layout.preferredHeight: 28
            spoken: qsTr("Höchstzahl der Sitzungen") + ", " + value
            Text { textFormat: Text.PlainText; Layout.fillWidth: true; elide: Text.ElideRight; text: qsTr("Höchstzahl"); color: Theme.textBright; font.pixelSize: 13 }
            WarnSign { visible: list.host.overLimit }
            Text { objectName: "maxValue"; textFormat: Text.PlainText; text: maxRow.value; color: maxRow.strong ? Theme.textBright : list.host.overLimit ? Theme.warn : Theme.muted; font.pixelSize: 13 }
        }
    }

    component KindItem: AppMenuItem {
        id: entry
        property string roleKey: ""
        property string about: ""
        implicitWidth: 300
        Accessible.name: text
        Accessible.description: about
        contentItem: RowLayout {
            spacing: 8
            RoleGlyph { Layout.alignment: Qt.AlignTop; Layout.topMargin: 4; role: entry.roleKey; size: 10; Accessible.ignored: true }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0
                Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: entry.text; color: Theme.textBright; font.pixelSize: 13; font.weight: Font.DemiBold }
                Text { textFormat: Text.PlainText; Layout.fillWidth: true; Layout.preferredWidth: 240; wrapMode: Text.Wrap; text: entry.about; color: Theme.textBright; font.pixelSize: 12 }
            }
        }
    }
    readonly property bool menuOpen: addMenu.visible
    ThemedMenu {
        id: addMenu
        objectName: "addStepMenu"
        KindItem {
            objectName: "addTest"
            roleKey: "tester"
            text: qsTr("Test")
            about: qsTr("Prüft, ob es läuft. Das Urteil fällt ein Tester.")
            onTriggered: list.host.addStep("test", text)
        }
        KindItem {
            objectName: "addReview"
            roleKey: "reviewer"
            text: qsTr("Review")
            about: qsTr("Liest die Änderung und beanstandet. Das Urteil fällt ein Reviewer.")
            onTriggered: list.host.addStep("review", text)
        }
    }
}
