import QtQuick
import QtQuick.Layouts
import QTmux

// Kopfzeile einer Window-Gruppe in der Seitenleiste (ListView-Section, QTMUX-83 Stufe 5):
// Dreieck in der Gruppenfarbe, Name, Anzahl. Klick klappt die Gruppe ein oder aus, Rechtsklick
// öffnet das Gruppenmenü, Ziehen verschiebt die ganze Gruppe. Die Datei zeigt nur und meldet;
// Zielzeile, Umordnen und Menü entscheidet der Besitzer (Main.qml) über die Signale
// (QTMUX-167, Stufe 2, Tranche 4).
Item {
    id: groupHeader
    // Gruppenname; setzt die ListView (Section-Delegat). Leer = Windows ohne Gruppe.
    required property string section
    // Seitenleiste eingeklappt (Design 2a): aus der Kopfzeile wird ein 1-px-Trenner.
    property bool compact: false
    // Gruppe eingeklappt (Dreieck nach rechts statt nach unten).
    property bool collapsed: false
    property color groupColor: Theme.textDim
    property int groupCount: 0
    // Neben Projekten trägt der Kopf das Wort „Gruppe“: Beide dürfen gleich heißen.
    property bool named: false
    // Die Tastatur steht auf diesem Kopf.
    property bool navFocus: false

    signal toggleRequested()
    signal menuRequested()
    // Losgelassen nach dem Ziehen: y-Mittelpunkt der Kopfzeile in Koordinaten der Liste.
    signal dropRequested(real centerY)

    // Eingeklappt (Design 2a) wird aus der Kopfzeile ein 1-px-Trenner:
    // Der Gruppenname hätte auf 52 px keinen Platz, die Zugehörigkeit
    // trägt dort die Farbmarke an der Kachel.
    height: section.length === 0 ? 0 : (groupHeader.compact ? 9 : 26)
    visible: section.length > 0

    Rectangle {
        visible: groupHeader.compact
        width: 28; height: 1
        color: Theme.border
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.verticalCenter: parent.verticalCenter
    }

    // Wie an der Kachel: Esc bricht das Ziehen ab, das Loslassen legt dann nichts ab.
    readonly property bool dragging: hdrDrag.active && !hdrDrag.aborted
    function abortDrag() {
        if (!dragging && !hdrDrag.ending) return
        hdrDrag.aborted = true
        hdrDrag.ending = false
        groupHeader.dragDy = 0
    }
    z: dragging ? 3 : 0
    opacity: dragging ? 0.85 : 1.0
    property real dragDy: 0
    transform: Translate { y: groupHeader.dragDy }

    Rectangle {
        visible: !groupHeader.compact
        anchors.fill: parent
        anchors.topMargin: 4
        anchors.bottomMargin: 2
        radius: 6
        color: groupHeader.dragging ? Theme.sidebarSelected
             : hdrHover.hovered ? Theme.sidebarHover : "transparent"
        border.width: groupHeader.navFocus ? 2 : 0
        border.color: Theme.accent
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 6
            anchors.rightMargin: 6
            spacing: 6
            FoldTriangle {
                objectName: "foldMark"
                open: !groupHeader.collapsed
                color: groupHeader.groupColor
                // Breiter als das frühere Zeichen; der Name bleibt, wo er stand.
                Layout.leftMargin: -2
                Layout.rightMargin: -2
            }
            Text {
                textFormat: Text.PlainText
                text: groupHeader.section
                color: Theme.textBright
                font.pixelSize: 11
                font.bold: true
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
            Text {
                objectName: "groupWord"
                visible: groupHeader.named
                textFormat: Text.PlainText
                text: qsTr("Gruppe")
                color: Theme.textDim
                font.pixelSize: 10
            }
            Text {
                textFormat: Text.PlainText
                text: groupHeader.groupCount
                color: Theme.textDim
                font.pixelSize: 10
            }
        }
        HoverHandler { id: hdrHover }
        TapHandler { onTapped: groupHeader.toggleRequested() }
        TapHandler {
            acceptedButtons: Qt.RightButton
            onTapped: groupHeader.menuRequested()
        }
        DragHandler {
            id: hdrDrag
            // Wie beim Kachel-Drag: nicht die Position des vom ListView
            // verwalteten Elements anfassen, sondern nur eine Transform.
            target: null
            xAxis.enabled: false
            yAxis.enabled: true
            property bool aborted: false
            property bool ending: false   // Ende und Ablegen: s. SidebarTile.qml
            onCanceled: groupHeader.abortDrag()
            onActiveTranslationChanged: if (active && !aborted) groupHeader.dragDy = activeTranslation.y
            onActiveChanged: {
                if (active) { groupHeader.dragDy = 0; aborted = false; ending = false }
                else ending = !aborted
            }
            onGrabChanged: (transition, point) => {
                if (!ending || transition !== PointerDevice.UngrabExclusive) return
                if (point.state !== EventPoint.Released) { groupHeader.abortDrag(); return }
                ending = false
                const cy = groupHeader.y + groupHeader.dragDy + groupHeader.height / 2
                groupHeader.dragDy = 0
                groupHeader.dropRequested(cy)
            }
        }
    }
}
