import QtQuick
import QtQuick.Layouts
import QTmux

// Eine Sitzung in der Übersicht (QTMUX-168): Karte (zwei Zeilen) oder Chip (eine Zeile, für
// „Ohne Projekt“). Klick oder Enter öffnet das Terminal, Rechtsklick, Menütaste oder
// Umschalt+F10 öffnet „Rolle und Zugehörigkeit“ (der Weg ohne Ziehen). Ziehen startet über die
// Übersicht (`view.beginDrag`); ein Rollenzeichen darf auf die Karte fallen.
//
// `entry` ist ein Eintrag S aus `RoleOverview.structure()`; `view` ist die `OverviewView`.
Rectangle {
    id: card
    required property var entry
    // Die `OverviewView`, die diese Datei einbindet. Bewusst NICHT als `OverviewView` getypt:
    // OverviewView benennt diesen Typ, und ein Rückbezug auf den Typ ergibt einen Zyklus, den
    // Qt 6.10 ablehnt („Cyclic dependency detected“, die App startet nicht; Qt 6.11 lässt ihn
    // durch). Regel: Keine Datei unter qml/overview/ benennt den Typ einer Datei, die sie einbindet.
    required property var view
    property bool chip: false
    readonly property bool keepsPlace: true   // ScrollKeeper

    readonly property bool running: entry.running === true
    readonly property string taskText: view.taskLine(entry)
    property string dropText: ""
    property bool dropAllowed: false
    readonly property bool dropHover: dropText.length > 0

    objectName: "card-" + entry.uid
    // Höchstbreite des Chips (die Breite der Reihe, in der er liegt): Langer Text kürzt.
    property real maxChipWidth: 100000
    implicitWidth: chip ? Math.min(Math.ceil(chipText.implicitWidth) + 18, maxChipWidth) : 248
    implicitHeight: chip ? 26 : 44
    radius: chip ? 6 : 8
    color: chip ? Theme.bgMain : Theme.bgSidebar
    border.width: 1
    border.color: activeFocus ? Theme.accent : Theme.border
    opacity: view.dragUid === entry.uid && view.dragging ? 0.45 : 1.0

    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: entry.title + (entry.id >= 0 ? " #" + entry.id : "")
    Accessible.description: entry.roleName

    Keys.onReturnPressed: card.view.openSession(card.entry)
    Keys.onEnterPressed: card.view.openSession(card.entry)
    Keys.onMenuPressed: card.view.requestDialog(card.entry.uid, "", "", "")
    Keys.onPressed: (e) => {
        if (e.key === Qt.Key_F10 && (e.modifiers & Qt.ShiftModifier)) {
            card.view.requestDialog(card.entry.uid, "", "", "")
            e.accepted = true
        }
    }

    // Karte: Zeichen, Titel, Nummer; darunter Auftrag oder Zustand.
    ColumnLayout {
        visible: !card.chip
        anchors.fill: parent
        anchors.leftMargin: 8
        anchors.rightMargin: 8
        anchors.topMargin: 5
        anchors.bottomMargin: 5
        spacing: 1
        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            Item {
                implicitWidth: 10; implicitHeight: 10
                RoleGlyph { role: card.entry.role; size: 10 }
            }
            Text {
                Layout.fillWidth: true
                text: card.entry.title
                textFormat: Text.PlainText
                elide: Text.ElideRight
                color: Theme.textBright
                font.pixelSize: 13
                font.weight: Font.Medium
            }
            Text {
                visible: card.entry.id >= 0
                text: "#" + card.entry.id
                textFormat: Text.PlainText
                color: Theme.muted
                font.pixelSize: 11
                elide: Text.ElideRight
                Layout.preferredWidth: Math.min(Math.ceil(implicitWidth), card.width * 0.3)
            }
        }
        Text {
            Layout.fillWidth: true
            Layout.leftMargin: 16
            text: !card.running ? qsTr("läuft nicht")
                  : card.taskText.length > 0 ? card.taskText : card.entry.roleName
            textFormat: Text.PlainText
            elide: Text.ElideRight
            color: card.running ? Theme.muted : Theme.textDim
            font.pixelSize: 11
        }
    }

    // Chip: nur Titel und Nummer.
    RowLayout {
        visible: card.chip
        anchors.centerIn: parent
        width: Math.min(Math.ceil(chipText.implicitWidth), parent.width - 18)
        spacing: 4
        Text {
            id: chipText
            Layout.fillWidth: true
            elide: Text.ElideRight
            text: card.entry.title + (card.entry.id >= 0 ? " #" + card.entry.id : "")
            textFormat: Text.PlainText
            color: Theme.textBright
            font.pixelSize: 12
        }
    }

    // Rückmeldung, wenn ein Rollenzeichen darüber schwebt.
    DashedFrame {
        anchors.fill: parent
        anchors.margins: -3
        visible: card.dropHover
        radius: card.radius + 3
        color: card.dropAllowed ? Theme.accent : Theme.danger
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        hoverEnabled: true
        cursorShape: card.view.dragging ? (card.view.dragForbidden ? Qt.ForbiddenCursor : Qt.ClosedHandCursor)
                                        : Qt.PointingHandCursor
        property point pressAt
        property bool dragged: false   // nach einem Ziehen ist das Loslassen kein Klick
        onPressed: (m) => { pressAt = Qt.point(m.x, m.y); dragged = false }
        onPositionChanged: (m) => {
            if (!(m.buttons & Qt.LeftButton)) return
            const p = mapToItem(card.view, m.x, m.y)
            if (!card.view.dragging && !card.view.dragCancelled
                && Math.abs(m.x - pressAt.x) + Math.abs(m.y - pressAt.y) > 6) {
                dragged = true
                card.view.beginDrag("session", card.entry.uid, "", card.entry.title, p)
            } else if (card.view.dragging)
                card.view.moveDrag(p)
        }
        onReleased: (m) => {
            if (card.view.dragging || card.view.dragCancelled) { card.view.endDrag(); return }
        }
        onCanceled: card.view.dragLost()
        onClicked: (m) => {
            if (dragged) return
            if (m.button === Qt.RightButton) card.view.requestDialog(card.entry.uid, "", "", "")
            else card.view.openSession(card.entry)
        }
    }

    DropArea {
        anchors.fill: parent
        keys: ["qtmux-role"]
        onEntered: (d) => {
            const r = card.view.overview.dropCheck(card.entry.uid, "", "", card.view.dragRole)
            card.dropAllowed = r.allowed
            card.dropText = r.text
            card.view.hover(card, r.allowed, r.text)
        }
        onExited: { card.dropText = ""; card.view.hover(null, false, "") }
        onDropped: (d) => {
            const ok = card.dropAllowed
            card.dropText = ""
            card.view.hover(null, false, "")
            if (ok) card.view.requestDialog(card.entry.uid, "", "", card.view.dragRole)
        }
    }
}
