import QtQuick
import QtQuick.Controls
import QTmux

// „Über QTmux“: Quelle, Version und Adresse der Bibliothek PCBUSB, die mit dem CAN-Plugin im
// macOS-Paket steckt (QTMUX-260). Zu sehen unter macOS, wenn das Plugin geladen ist oder die
// Bibliothek im eigenen Bündel liegt, also auch, wenn das Plugin nicht lädt. Der Link führt auf die eine feste Adresse aus cmake/Pcbusb.cmake (App.openPcbusbPage). Wächter: test_aboutpcbusb.
Column {
    id: root
    objectName: "aboutPcbusb"
    spacing: 4
    visible: Qt.platform.os === "osx" && (App.pcbusbShipped || Plugins.plugins.some(p => p.id === "macpcan"))
    readonly property bool linkFocused: link.activeFocus
    function key(event) { if (!event.isAutoRepeat) App.openPcbusbPage() }   // gehalten zählt einmal

    Label {
        objectName: "pcbusbLine"
        width: root.width
        wrapMode: Text.WordWrap
        color: Theme.textBright
        textFormat: Text.PlainText
        text: qsTr("CAN-Anbindung: Bibliothek PCBUSB %1 von MacCAN (UV Software)").arg(App.pcbusbVersion)
    }
    Text {
        id: link
        objectName: "pcbusbLink"
        width: root.width
        wrapMode: Text.WrapAnywhere
        textFormat: Text.PlainText
        text: App.pcbusbUrl
        color: Theme.accent
        font.pixelSize: 12
        font.underline: linkHover.hovered || link.activeFocus
        activeFocusOnTab: true
        Accessible.role: Accessible.Link
        Accessible.name: text
        Accessible.onPressAction: App.openPcbusbPage()
        Keys.onReturnPressed: (event) => root.key(event)
        Keys.onEnterPressed: (event) => root.key(event)
        Keys.onSpacePressed: (event) => root.key(event)
        HoverHandler { id: linkHover; cursorShape: Qt.PointingHandCursor }
        TapHandler { onSingleTapped: App.openPcbusbPage() }   // ein Doppelklick zählt einmal
    }
}
