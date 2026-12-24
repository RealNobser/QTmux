import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Controls.impl
import QTmux

// Mehr-Menü der Kopfleiste (QTMUX-204): NUR die gewichenen Knöpfe, mit Zeichen, Namen, Zustand und Kürzel. (Das der
// Statusleiste, StatusMenu.qml, zeigt dagegen immer alles.)
ThemedMenu {
    id: root            // nicht „menu“: So heißt schon eine Eigenschaft jedes MenuItem, sie verdeckte die id
    required property var host          // die HeaderBar; `var`, sonst wäre es ein Zyklus der beiden Typen
    required property Item more         // der Mehr-Knopf
    property bool byKeyboard: false     // so geöffnet: dann geht der Fokus auf den Knopf zurück
    property string _chosen             // gewählte Zeile, ausgeführt erst nach dem Schließen

    title: qsTr("Weitere Knöpfe")
    parent: root.more
    x: root.more.width - width
    y: root.more.height
    margins: 4
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent

    function toggle(keyboard) {
        if (root.visible) { root.close(); return }
        root.byKeyboard = keyboard
        root._chosen = ""
        root.open()
    }
    onOpened: {
        if (!root.byKeyboard) return
        for (let i = 0; i < root.count; ++i)
            if (root.itemAt(i).key && !root.host.shows(root.itemAt(i).key)) { root.currentIndex = i; break }
    }
    // 🔑 Erst schließen, dann handeln: Solange das Menü offen ist, holt der Wächter in ThemedMenu den Fokus
    // zurück, und der Dialog, den eine Zeile öffnet, bekäme die Tastatur nicht.
    onClosed: {
        const key = root._chosen
        root._chosen = ""
        if (root.byKeyboard && root.more.visible) root.more.forceActiveFocus(Qt.TabFocusReason)
        else root.host.leaveRequested()
        // Erst nach dem Zurückgeben, das selbst einen Durchlauf wartet: Der Dialog bekommt die Tastatur als Letzter.
        if (key.length > 0) Qt.callLater(root.host.act, key)
    }
    // Wird das Fenster breit, ist nichts mehr darin.
    Connections {
        target: root.more
        function onVisibleChanged() { if (!root.more.visible) root.close() }
    }

    component Entry: MenuItem {
        id: row
        required property string key
        property string iconName
        readonly property string label: root.host.buttonName(key)
        readonly property string value: root.host.buttonState(key)
        readonly property string shortcut: root.host.buttonShortcut(key)
        objectName: "row_" + key
        visible: !root.host.shows(key)
        activeFocusOnTab: !root.host.shows(key)     // sonst blieben die Pfeiltasten auf unsichtbaren Zeilen stehen
        enabled: root.host.buttonEnabled(key)
        height: visible ? implicitHeight : 0
        implicitWidth: Math.max(312, 26 + rowLabel.implicitWidth + 16 + rowState.implicitWidth + 12 + rowKeys.implicitWidth + leftPadding + rightPadding)
        implicitHeight: 34
        leftPadding: 10
        rightPadding: 10
        topPadding: 0
        bottomPadding: 0
        opacity: enabled ? 1.0 : 0.45
        Accessible.name: root.host.buttonSpoken(key)
        onTriggered: root._chosen = row.key
        background: Rectangle { radius: 6; color: row.highlighted ? Theme.sidebarHover : "transparent" }
        contentItem: Item {
            IconImage {
                width: 16; height: 16
                anchors.verticalCenter: parent.verticalCenter
                source: "qrc:/icons/" + row.iconName + ".svg"
                sourceSize.width: 16
                sourceSize.height: 16
                color: row.value.length === 0 ? Theme.textBright : row.key === "mcp" ? root.host.mcpColor : Theme.accent
            }
            Text {
                id: rowLabel
                textFormat: Text.PlainText
                anchors.left: parent.left
                anchors.leftMargin: 26
                anchors.verticalCenter: parent.verticalCenter
                anchors.right: rowState.left
                anchors.rightMargin: 8
                elide: Text.ElideRight
                text: row.label
                color: Theme.textBright
                font.pixelSize: 13
            }
            Text {
                id: rowState
                textFormat: Text.PlainText
                anchors.right: rowKeys.left
                anchors.rightMargin: rowKeys.text.length > 0 ? 12 : 0
                anchors.verticalCenter: parent.verticalCenter
                text: row.value
                color: Theme.textBright
                font.pixelSize: 13
                font.weight: Font.DemiBold
            }
            Text {
                id: rowKeys
                textFormat: Text.PlainText
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                text: row.shortcut
                color: Theme.muted
                font.pixelSize: 13
            }
        }
    }
    // Trennlinie vor einer Gruppe: nur, wenn sie etwas zeigt und über ihr schon etwas steht.
    component GroupLine: MenuSeparator {
        property var above: []
        property var below: []
        visible: above.some(k => !root.host.shows(k)) && below.some(k => !root.host.shows(k))
        height: visible ? implicitHeight : 0
    }

    Entry { key: "ssh"; iconName: "plugs" }
    Entry { key: "serial"; iconName: "usb" }
    Entry { key: "connections"; iconName: "bookmark" }
    Entry { key: "vault"; iconName: "key" }
    GroupLine { above: ["ssh", "vault"]; below: ["closeSession"] }
    Entry { key: "closeSession"; iconName: "x" }
    GroupLine { above: ["ssh", "vault", "closeSession"]; below: ["splitH"] }
    Entry { key: "splitH"; iconName: "split-h" }
    Entry { key: "splitV"; iconName: "split-v" }
    GroupLine { above: ["ssh", "vault", "closeSession", "splitH"]; below: ["broadcast", "mcp"] }
    Entry { key: "broadcast"; iconName: "broadcast-input" }
    Entry { key: "mcp"; iconName: "broadcast" }
    GroupLine { above: ["ssh", "vault", "closeSession", "splitH", "broadcast", "mcp"]; below: ["design"] }
    Entry { key: "design"; iconName: Theme.dark ? "sun" : "moon" }
    Entry { key: "about"; iconName: "info" }
}
