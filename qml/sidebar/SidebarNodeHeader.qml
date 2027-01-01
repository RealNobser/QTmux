import QtQuick
import QtQuick.Controls.impl
import QtQuick.Layouts
import QTmux

// Kopf eines Abschnitts der Hierarchie in der Seitenleiste (QTMUX-168, Teil B): über dem ersten
// Abschnitt einer Familie die Familienzeile, über jedem Projekt die Projektzeile. Was drinsteht,
// kommt als `head` aus `SidebarModel.header(section)`; ein- und ausklappen, Menü und Ablegen
// meldet die Datei nur. Maße: Entwurf „Rollen-Hierarchie“, Abschnitt „Seitenleiste“.
Item {
    id: nh
    property var head: ({})
    property bool compact: false
    property bool narrow: false         // Leiste unter 210: Glocke und Zahl statt „1 wartet“
    // Was darunter auf den Menschen wartet (SidebarModel.waiting): {count, loose, attention, text}.
    property var familyWait: ({})
    property var projectWait: ({})
    // Knoten unter der gezogenen Kachel („f:<id>“, „p:<id>“) und ob es erlaubt ist. Den
    // Satz dazu zeigt die Leiste an fester Stelle: Wüchse der Kopf, rutschte das Ziel unter der
    // Maus weg.
    property string dropKey: ""
    property bool dropAllowed: false
    // Knoten, auf dem die Tastatur steht (gleiche Schreibweise wie `dropKey`).
    property string navKey: ""

    signal toggleRequested(string kind, string nodeId)
    signal menuRequested(string kind, string nodeId)

    readonly property bool showFamily: head.firstOfFamily === true
    readonly property bool showProject: (head.projectId || "").length > 0
                                        && !(head.familyCollapsed === true)
    // Knoten unter einem y-Wert dieses Kopfes; leer = keiner.
    function keyAt(y) {
        if (showFamily && y >= 0 && y < famRow.height) return "f:" + head.familyId
        if (showProject && y >= projRow.y && y < projRow.y + projRow.height) return "p:" + head.projectId
        return ""
    }

    function rowOf(key) {
        return showFamily && key === famRow.key ? famRow : showProject && key === projRow.key ? projRow : null
    }

    implicitHeight: (showFamily ? famRow.height : 0) + (showProject ? projRow.height : 0)
    height: implicitHeight
    visible: height > 0

    component HeadRow: Item {
        id: hr
        property string kind: ""
        property string nodeId: ""
        property string label: ""
        property string shortLabel: ""
        readonly property string kindLabel: (family ? qsTr("Familie %1") : qsTr("Projekt %1")).arg(label)
        property int count: 0
        property var wait: ({})
        readonly property int waiting: wait.count || 0
        // Aufgeklappt sprechen die Kacheln; was an keiner steht, sagt weiter der Kopf.
        readonly property bool showWaiting: waiting > 0 && (collapsed || nh.compact || (wait.loose || 0) > 0)
        readonly property bool showAttention: collapsed && (wait.attention || 0) > 0
        readonly property string waitText: {
            let t = ""
            if (waiting > 0) t += "\n" + qsTr("Wartet auf Sie:") + "\n" + wait.text
            if ((wait.attention || 0) > 0) t += "\n" + qsTr("Meldet sich: %1").arg(wait.attention)
            return t
        }
        property bool collapsed: false
        property bool family: false
        readonly property string key: (family ? "f:" : "p:") + nodeId
        readonly property bool target: nh.dropKey.length > 0 && nh.dropKey === key
        width: nh.width
        height: nh.compact ? 18 : family ? 34 : 28

        Rectangle {
            visible: hr.family || nh.compact
            x: nh.compact && !hr.family ? 6 : 0
            width: parent.width - 2 * x
            height: 1
            color: Theme.border
        }
        Rectangle {
            anchors.fill: parent
            anchors.topMargin: hr.family ? 8 : 2
            radius: 6
            color: headHover.hovered ? Theme.sidebarHover : "transparent"
            border.width: hr.target ? 1 : nh.navKey.length > 0 && nh.navKey === hr.key ? 2 : 0
            border.color: hr.target && !nh.dropAllowed ? Theme.danger : Theme.accent
        }
        RowLayout {
            visible: !nh.compact
            x: 4
            y: hr.family ? 10 : 6
            width: parent.width - 6
            height: 18
            spacing: 6
            FoldTriangle {
                objectName: "foldMark"
                open: !hr.collapsed
                color: Theme.textDim
            }
            // Kürzel im Kästchen: das Zeichen des Projekts, hier wie in der schmalen Leiste. Eine Gruppe
            // hat keines, ihr Kopf trägt das Wort „Gruppe“.
            Rectangle {
                objectName: "nodeBadge"
                visible: !hr.family && hr.shortLabel.length > 0
                implicitWidth: badgeText.implicitWidth + 8
                implicitHeight: 15
                radius: 4
                color: "transparent"
                border.color: Theme.muted
                Text {
                    id: badgeText
                    anchors.centerIn: parent
                    text: hr.shortLabel
                    textFormat: Text.PlainText
                    color: Theme.muted
                    font.pixelSize: 9
                    font.weight: Font.DemiBold
                }
            }
            Text {
                id: nodeName
                objectName: "nodeName"
                Layout.fillWidth: true
                text: hr.label
                textFormat: Text.PlainText
                elide: Text.ElideRight
                color: Theme.textBright
                font.pixelSize: hr.family ? 11 : 12
                font.bold: true
                font.capitalization: hr.family ? Font.AllUppercase : Font.MixedCase
                font.letterSpacing: hr.family ? 0.66 : 0
            }
            // Eine Sitzung meldet sich (blauer Ring der Kachel), während der Knoten zu ist.
            Text {
                objectName: "nodeAttention"
                visible: hr.showAttention
                text: "● " + (hr.wait.attention || 0)
                textFormat: Text.PlainText
                color: Theme.accent
                font.pixelSize: 10
            }
            // Eingeklappt darf ein Wartender nicht verschwinden: Der Kopf nennt die Zahl.
            Rectangle {
                objectName: "nodeWaiting"
                visible: hr.showWaiting
                implicitWidth: waitRow.implicitWidth + 10
                implicitHeight: 16
                radius: 8
                color: "transparent"
                border.color: Theme.warn
                Row {
                    id: waitRow
                    anchors.centerIn: parent
                    spacing: 3
                    IconImage {
                        objectName: "nodeWaitingBell"
                        visible: nh.narrow
                        anchors.verticalCenter: parent.verticalCenter
                        width: 10; height: 10
                        source: "qrc:/icons/bell-bold.svg"
                        sourceSize.width: 10
                        sourceSize.height: 10
                        color: Theme.warn
                    }
                    Text {
                        width: Math.min(implicitWidth, nh.width * 0.4)      // nur mit sehr breiten Zeichen erreicht
                        elide: Text.ElideRight
                        text: nh.narrow ? hr.waiting : qsTr("%1 wartet").arg(hr.waiting)
                        textFormat: Text.PlainText
                        color: Theme.warn
                        font.pixelSize: 10
                        font.weight: Font.DemiBold
                    }
                }
            }
            Text {
                objectName: "nodeCount"
                text: hr.count
                textFormat: Text.PlainText
                color: Theme.textDim
                font.pixelSize: 11
            }
        }
        // Schmale Leiste: Kürzel, rechts die Glocke, wenn etwas wartet, links „●“, wenn sich eine meldet.
        Row {
            id: kz
            visible: nh.compact
            anchors.centerIn: parent
            FoldTriangle {
                objectName: "foldMarkCompact"
                visible: hr.collapsed       // eingeklappt ist auch hier zu sehen
                anchors.verticalCenter: parent.verticalCenter
                open: false
                size: 8                     // neben Kürzel, Punkt und Glocke ist für mehr kein Platz
                color: kzText.color
            }
            Text {
                id: kzText
                text: hr.shortLabel
                textFormat: Text.PlainText
                color: hr.family ? Theme.textBright : Theme.muted
                font.pixelSize: 10
                font.weight: hr.family ? Font.Bold : Font.DemiBold
            }
        }
        Text {
            visible: nh.compact && hr.showAttention
            text: "●"
            textFormat: Text.PlainText
            color: Theme.accent
            font.pixelSize: 8
            anchors.right: kz.left
            anchors.rightMargin: 2
            anchors.verticalCenter: kz.verticalCenter
        }
        IconImage {
            objectName: "nodeWaitingMark"
            visible: nh.compact && hr.showWaiting
            width: 10; height: 10
            source: "qrc:/icons/bell-bold.svg"
            sourceSize.width: 10
            sourceSize.height: 10
            color: Theme.warn
            anchors.left: kz.right
            anchors.leftMargin: 3
            anchors.verticalCenter: kz.verticalCenter
        }
        HoverHandler { id: headHover }
        TapHandler { onTapped: nh.toggleRequested(hr.kind, hr.nodeId) }
        TapHandler {
            acceptedButtons: Qt.RightButton
            onTapped: nh.menuRequested(hr.kind, hr.nodeId)
        }
        AppToolTip {
            objectName: "nodeTip"
            textFormat: Text.PlainText
            maxLines: 40
            visible: headHover.hovered && (nh.compact || nodeName.truncated || hr.waitText.length > 0)
            text: hr.kindLabel + "  (" + hr.count + ")" + hr.waitText
        }
        Accessible.role: Accessible.Button
        Accessible.name: hr.kindLabel + (hr.waiting > 0 ? ", " + qsTr("%1 wartet").arg(hr.waiting) : "") + hr.waitText
        Accessible.onPressAction: nh.toggleRequested(hr.kind, hr.nodeId)
    }

    HeadRow {
        id: famRow
        objectName: "familyHead"
        visible: nh.showFamily
        family: true
        kind: "family"
        nodeId: nh.head.familyId || ""
        label: nh.head.familyName || ""
        shortLabel: nh.head.familyShort || ""
        count: nh.head.familyCount || 0
        wait: nh.familyWait
        collapsed: nh.head.familyCollapsed === true
    }
    HeadRow {
        id: projRow
        objectName: "projectHead"
        y: nh.showFamily ? famRow.height : 0
        visible: nh.showProject
        kind: "project"
        nodeId: nh.head.projectId || ""
        label: nh.head.projectName || ""
        shortLabel: nh.head.projectShort || ""
        count: nh.head.projectCount || 0
        wait: nh.projectWait
        collapsed: nh.head.projectCollapsed === true
    }
}
