import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Controls.impl
import QTmux

// Mehr-Menü der Statusleiste (QTMUX-204): ALLE Anzeigen, auch die gerade sichtbaren, dazu der ganze Pfad und die
// Kodierung. Eine Zeile tut dasselbe wie der Klick auf die Anzeige; Zeilen ohne Klick sind Auskunft. Zähler
// mit 0 entfallen.
BarMenu {
    id: root
    title: qsTr("Alle Anzeigen")
    y: -height
    // Höchstens bis zum oberen Fensterrand, sonst schöbe Qt das Menü über die Leiste; darüber hinaus rollt es.
    height: Math.min(implicitHeight, Math.max(60, root.more.Window.height - root.host.height))
    onLeaving: root.host.sessionRequested()

    // Zeile mit Klick. Rechts vom Wert ist Platz für einen weiteren Knopf: `rightPadding` größer setzen (MCP-Server).
    component ActRow: MenuItem {
        id: row
        property string key
        property string label
        property string value
        property string iconName
        property color iconColor: Theme.textBright
        property bool strong: false     // wichtiger Wert: halbfett
        objectName: "row_" + key
        height: visible ? implicitHeight : 0
        implicitWidth: Math.max(312, rowLabel.implicitWidth + rowValue.implicitWidth + 26 + 16 + leftPadding + rightPadding)
        implicitHeight: 30
        leftPadding: 10
        rightPadding: 10
        topPadding: 0
        bottomPadding: 0
        opacity: enabled ? 1.0 : 0.45
        Accessible.name: row.value.length > 0 ? row.label + ", " + row.value : row.label
        onTriggered: root._chosen = row.key
        background: Rectangle { radius: 6; color: row.highlighted ? Theme.sidebarHover : "transparent" }
        contentItem: Item {
            IconImage {
                visible: row.iconName.length > 0
                width: 16; height: 16
                anchors.verticalCenter: parent.verticalCenter
                source: row.iconName.length > 0 ? "qrc:/icons/" + row.iconName + ".svg" : ""
                sourceSize.width: 16
                sourceSize.height: 16
                color: row.iconColor
            }
            Text {
                id: rowLabel
                textFormat: Text.PlainText
                x: 26
                anchors.verticalCenter: parent.verticalCenter
                text: row.label
                color: Theme.textBright
                font.pixelSize: 13
            }
            Text {
                id: rowValue
                textFormat: Text.PlainText   // der Name des Farbschemas kommt von außen
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                text: row.value
                color: Theme.textBright
                font.pixelSize: 13
                font.weight: row.strong ? Font.DemiBold : Font.Normal
            }
        }
    }
    component CountRow: ActRow {
        property int count: 0
        visible: count > 0
        value: String(count)
        strong: true
        iconName: root.host.fieldIcon(key)
        iconColor: root.host.fieldTone(key)
    }
    // Auskunft: kein Knopf, wird nicht hervorgehoben. Die Pfeiltasten halten trotzdem darauf, damit sie vorgelesen wird.
    component InfoRow: Item {
        id: info
        property string key
        property string label
        property string value
        objectName: "row_" + key
        height: visible ? implicitHeight : 0
        implicitWidth: Math.max(312, infoLabel.implicitWidth + infoValue.implicitWidth + 62)
        implicitHeight: 30
        Accessible.role: Accessible.StaticText
        Accessible.name: info.label + ", " + info.value
        Accessible.focusable: true
        Keys.onReturnPressed: {}
        Keys.onEnterPressed: {}
        Keys.onSpacePressed: {}
        Rectangle {
            objectName: "focusRing"
            visible: info.activeFocus
            anchors.fill: parent
            radius: 6
            color: "transparent"
            border.width: 2
            border.color: Theme.accent
        }
        Text {
            id: infoLabel
            textFormat: Text.PlainText
            x: 36
            anchors.verticalCenter: parent.verticalCenter
            text: info.label
            color: Theme.textBright
            font.pixelSize: 13
            Accessible.ignored: true
        }
        Text {
            id: infoValue
            textFormat: Text.PlainText
            anchors.right: parent.right
            anchors.rightMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            text: info.value
            color: Theme.textBright
            font.pixelSize: 13
            Accessible.ignored: true
        }
    }

    MenuItem {
        id: sessionRow
        readonly property string key: "session"
        readonly property string label: root.host.activeSid < 0 ? qsTr("keine Session")
                                                               : "#" + root.host.activeSid + "  " + root.host.activeTitle
        readonly property string value: root.host.activeSid < 0 ? "" : root.host.activePath
        objectName: "row_session"
        implicitWidth: 312              // Titel und Pfad brechen um, sie machen das Menü nicht breiter
        implicitHeight: sessionLines.implicitHeight + 12
        leftPadding: 10; rightPadding: 10; topPadding: 6; bottomPadding: 6
        Accessible.name: root.host.activeSid < 0 ? label : label + ", " + value
        onTriggered: root._chosen = key
        background: Rectangle { radius: 6; color: sessionRow.highlighted ? Theme.sidebarHover : "transparent" }
        contentItem: Item {
            Rectangle { x: 4; y: 5; width: 8; height: 8; radius: 4; color: root.host.sessionDot }
            Column {
                id: sessionLines
                x: 26
                width: parent.width - 26
                Text {
                    textFormat: Text.PlainText
                    width: parent.width
                    text: sessionRow.label
                    color: Theme.textBright
                    font.pixelSize: 13
                    wrapMode: Text.Wrap
                    maximumLineCount: 3
                    elide: Text.ElideRight
                }
                Text {
                    textFormat: Text.PlainText
                    width: parent.width
                    visible: text.length > 0
                    text: sessionRow.value
                    color: Theme.textBright
                    font.pixelSize: 11
                    font.family: root.host.monoFamily
                    wrapMode: Text.WrapAnywhere
                }
            }
        }
    }
    MenuSeparator {}
    CountRow { key: "ownerWaits"; label: qsTr("Wartet auf Sie"); count: root.host.decisionCount }
    CountRow { key: "waiting"; label: qsTr("Warten auf Eingabe"); count: root.host.waitingCount }
    CountRow { key: "errors"; label: qsTr("Mit Fehler"); count: root.host.errorCount }
    CountRow { key: "stalled"; label: qsTr("Stehen still"); count: root.host.stalledCount }
    CountRow { key: "inexact"; label: qsTr("Nicht exakt zurück"); count: root.host.notExactCount }
    InfoRow { key: "sessions"; visible: root.host.sessionCount > 0; label: qsTr("Sitzungen insgesamt"); value: String(root.host.sessionCount) }
    MenuSeparator { visible: root.host.sessionCount + root.host.messageCount > 0; height: visible ? implicitHeight : 0 }
    InfoRow { key: "grid"; visible: root.host.gridText.length > 0; label: qsTr("Spalten × Zeilen"); value: root.host.gridText }
    InfoRow { key: "encoding"; label: qsTr("Kodierung"); value: "UTF-8" }
    MenuSeparator {}
    ActRow {
        id: mcpRow
        key: "mcp"
        rightPadding: 38
        Keys.onRightPressed: gear.forceActiveFocus(Qt.TabFocusReason)
        IconToolButton {
            id: gear
            objectName: "mcpGear"
            keepsFocus: true
            anchors.right: parent.right
            anchors.rightMargin: 4
            anchors.verticalCenter: parent.verticalCenter
            implicitWidth: 28
            implicitHeight: 24
            icon.source: "qrc:/icons/gear.svg"
            icon.width: 16; icon.height: 16
            tip: qsTr("Einstellungen zum MCP-Server …")
            onClicked: root.choose("mcpSettings")
            // Wie ein Halt der Leiste (BarStation.qml): Es wirkt beim Loslassen, wenn es hier gedrückt wurde.
            property bool pressedHere: false
            readonly property var acts: [Qt.Key_Return, Qt.Key_Enter, Qt.Key_Space]
            function plain(e) { return (e.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier)) === 0 }
            onActiveFocusChanged: pressedHere = false
            Keys.onLeftPressed: mcpRow.forceActiveFocus(Qt.TabFocusReason)
            Keys.onRightPressed: {}
            Keys.onPressed: (e) => {
                if (acts.indexOf(e.key) < 0) return
                e.accepted = true
                if (!e.isAutoRepeat) pressedHere = plain(e)
            }
            Keys.onReleased: (e) => {
                if (acts.indexOf(e.key) < 0) return
                e.accepted = true
                if (e.isAutoRepeat) return
                const now = pressedHere && plain(e)
                pressedHere = false
                if (now) root.choose("mcpSettings")
            }
        }
        label: qsTr("MCP-Server")
        value: root.host.mcpState === "off" ? qsTr("aus")
             : root.host.mcpState === "lan" ? qsTr("im Netz, :%1").arg(root.host.mcpPort) : qsTr("an, :%1").arg(root.host.mcpPort)
        iconName: "broadcast-bold"
        iconColor: root.host.mcpState === "lan" ? Theme.warn : Theme.textBright
        strong: root.host.mcpState === "lan"
    }
    ActRow {
        key: "vault"
        label: qsTr("Vault")
        value: root.host.vaultUnlocked ? qsTr("offen") : qsTr("zu")
        iconName: root.host.vaultUnlocked ? "lock-open-bold" : "key"
        iconColor: root.host.vaultUnlocked ? Theme.accent : Theme.textBright
        strong: root.host.vaultUnlocked
    }
    ActRow {
        key: "broadcast"
        label: qsTr("Broadcast")
        value: root.host.broadcastOn ? qsTr("an") : qsTr("aus")
        iconName: "broadcast-input-bold"
        iconColor: root.host.broadcastOn ? Theme.accent : Theme.textBright
        strong: root.host.broadcastOn
        enabled: !root.host.locked
    }
    MenuSeparator {}
    ActRow { key: "design"; label: qsTr("Design"); value: Theme.dark ? qsTr("Dunkel") : qsTr("Hell"); iconName: Theme.dark ? "moon" : "sun" }
    ActRow { key: "scheme"; label: qsTr("Farbschema …"); value: root.host.schemeName }
}
