import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QTmux

// Hinweis im Hauptfenster (Entwurf §8): „Update 0.8.0 verfügbar“, „Update wird geladen
// · 39 %“, „Update 0.8.0 bereit“, „Aktualisiert auf 0.8.0“, „Installation
// fehlgeschlagen“. Text, Icon, Farbrollen, × und Tooltip kommen fertig aus
// `Updates.flow.hint`; ein Klick öffnet den Dialog im Zustand, den der Ablauf wählt.
// Form: 22 px hoch, Radius 11, Icon 14, Text 12/16 500; nicht blinken, nicht pulsieren,
// höchstens 150 ms Einblenden.
Item {
    id: root
    readonly property var h: Updates.flow.hint
    readonly property bool shown: h.visible === true
    readonly property bool closable: h.dismissable === true
    // Wie viel davon dasteht, sagt die Kopfleiste (QTMUX-204): „full“, „short“ oder „icon“. Tooltip und
    // vorgelesener Name bleiben immer der volle Text.
    property string form: "full"
    readonly property string fullText: h.text || ""
    // Die Kurzformen kennt nur QTmux, der Hub liefert den vollen Satz. Unbekannte Art: der volle Satz.
    readonly property string shortText: h.kind === "Available" ? qsTr("Update")
        // Die Zahl aus dem Satz selbst: Der Hub ändert ihn höchstens einmal je Sekunde, und so nennen Kurzform,
        // Tooltip und Name immer dieselbe.
        : h.kind === "Loading" ? (fullText.match(/\d+\s*%/) || [fullText])[0]
        : h.kind === "Ready" ? qsTr("Bereit")
        : h.kind === "Updated" ? qsTr("Fertig")
        : h.kind === "InstallFailed" ? qsTr("Fehler") : fullText
    readonly property bool showsClose: closable && form !== "icon"
    implicitWidth: shown ? chip.implicitWidth : 0
    implicitHeight: 28
    visible: shown
    opacity: shown ? 1 : 0
    // Ein Halt der Kopfleiste, das × ein eigener; Enter oder Leertaste wirken wie ein Klick (Entwurf §8).
    property var station: null
    readonly property alias dismissButton: dismiss
    function trigger() { Updates.openFromHint() }
    Keys.onPressed: (e) => { e.accepted = root.station !== null && root.station.press(root, e) }
    Keys.onReleased: (e) => { e.accepted = root.station !== null && root.station.released(root, e) }
    onVisibleChanged: if (station) station.lost()
    // Rolle und Name stehen dort, wo die Tastatur ist; auf dem Rechteck darin hörte man am Halt nichts.
    Accessible.role: Accessible.Button
    Accessible.name: root.fullText
    Accessible.focusable: true
    Accessible.onPressAction: root.trigger()
    Behavior on opacity { NumberAnimation { duration: App.reduceMotion ? 0 : 150 } }

    function roleColor(r) {
        switch (r) {
        case "accent":  return Theme.accent
        case "success": return Theme.ok
        case "warn":    return Theme.warn
        case "danger":  return Theme.danger
        default:        return Theme.textDim
        }
    }
    function fillColor(r) {
        switch (r) {
        case "accentTint":  return Qt.alpha(Theme.accent, 0.16)
        case "successTint": return Qt.alpha(Theme.ok, 0.16)
        case "dangerTint":  return Qt.alpha(Theme.danger, 0.16)
        default:            return Theme.bgSidebar     // „raised“
        }
    }

    Rectangle {
        id: chip
        anchors.verticalCenter: parent.verticalCenter
        height: 22
        radius: 11
        color: root.fillColor(root.h.surfaceRole)
        implicitWidth: root.form === "icon" ? 30 : row.implicitWidth + 8 + (root.closable ? 6 : 10)
        border.width: root.activeFocus ? 2 : 0
        border.color: Theme.accent

        RowLayout {
            id: row
            anchors.verticalCenter: parent.verticalCenter
            x: 8
            spacing: 6
            UpdateIcon {
                name: root.h.iconName || ""
                color: root.roleColor(root.h.iconRole)
                size: 14
            }
            Text {
                textFormat: Text.PlainText
                visible: root.form !== "icon"
                text: root.form === "short" ? root.shortText : root.fullText
                color: Theme.textBright
                font.pixelSize: 12
                font.weight: Font.Medium
                font.features: { "tnum": 1 }
            }
            Rectangle {
                visible: root.showsClose
                width: 1; height: 12
                color: Qt.alpha(Theme.textBright, 0.35)
            }
            ToolButton {
                id: dismiss
                objectName: "hintDismiss"
                focusPolicy: Qt.NoFocus      // ein Klick nimmt dem Terminal die Tastatur nicht
                visible: root.showsClose
                function trigger() { dismiss.clicked() }
                Keys.onPressed: (e) => { e.accepted = root.station !== null && root.station.press(dismiss, e) }
                Keys.onReleased: (e) => { e.accepted = root.station !== null && root.station.released(dismiss, e) }
                onVisibleChanged: if (root.station) root.station.lost()
                implicitWidth: 18
                implicitHeight: 18
                padding: 0
                icon.source: "qrc:/icons/x.svg"
                icon.width: 12
                icon.height: 12
                icon.color: Theme.textDim
                background: Rectangle {
                    radius: 9
                    color: dismiss.hovered ? Theme.sidebarHover : "transparent"
                    border.width: dismiss.activeFocus ? 2 : 0
                    border.color: Theme.accent
                }
                Accessible.name: root.h.dismissLabel || qsTr("Hinweis ausblenden")
                ToolTip.visible: hovered && (root.h.dismissLabel || "").length > 0
                ToolTip.delay: 600
                ToolTip.text: root.h.dismissLabel || ""
                onClicked: Updates.dismissHint()
            }
        }
        MouseArea {
            // Klick auf den Hinweis (nicht auf das ×) öffnet den Dialog.
            // Klickfläche 28 px hoch, auch wenn der Hinweis nur 22 px zeichnet.
            anchors.fill: parent
            anchors.topMargin: -3
            anchors.bottomMargin: -3
            anchors.rightMargin: root.showsClose ? 24 : 0
            cursorShape: Qt.PointingHandCursor
            hoverEnabled: true
            // Steht der Satz nicht ganz da, nennt ihn der Tooltip.
            readonly property string tip: (root.form === "full" ? [] : [root.fullText]).concat(root.h.tooltip || []).join("\n")
            ToolTip.visible: containsMouse && tip.length > 0
            ToolTip.delay: 600
            ToolTip.text: tip
            onClicked: Updates.openFromHint()
        }
    }
}
