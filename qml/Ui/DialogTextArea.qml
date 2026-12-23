import QtQuick
import QtQuick.Controls.Basic
import QTmux

// Mehrzeiliges Feld der Dialoge (QTMUX-187, Entwurf „Projekteinstellungen“): Aussehen wie `DialogField`,
// der Text rollt darin. Reiner Text.
//  • Enter macht eine neue Zeile, ⌘+Enter bzw. Strg+Enter meldet `submitted`.
//  • Tab verlässt das Feld und schreibt keinen Tabulator.
//  • Über `maximumLength` nimmt es nichts mehr an; Eingefügtes wird an seinem Ende gekürzt, was schon
//    dastand, bleibt.
// 🔑 `value` ist die Vorgabe von außen, `edited` kommt nur, wenn der Mensch schreibt. Der Aufrufer legt den
// neuen Text in seinen Stand und bindet `value` daran; die Bindung bleibt dabei heil.
FocusScope {
    id: root
    property string value: ""
    property int maximumLength: 2000
    property alias placeholderText: area.placeholderText
    property string accessibleName: ""
    property bool faulty: false             // Eingabefehler: Rand in Gefahrenfarbe
    readonly property int length: area.length
    readonly property Item field: area      // für Fokusziele
    signal edited(string text)
    signal submitted()

    implicitWidth: 200
    implicitHeight: 112
    activeFocusOnTab: false

    property bool loading: false
    function load() {
        if (area.text === value) return
        loading = true
        area.text = value
        loading = false
    }
    onValueChanged: load()
    Component.onCompleted: load()

    Rectangle {
        anchors.fill: parent
        radius: 6
        color: Theme.bgMain
        border.width: 1
        border.color: root.faulty ? Theme.danger : area.activeFocus ? Theme.accent : Theme.border
    }
    Flickable {
        id: flick
        anchors.fill: parent
        anchors.margins: 1
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { policy: flick.contentHeight > flick.height ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff }
        TextArea.flickable: TextArea {
            id: area
            objectName: "textArea"
            focus: true
            textFormat: TextEdit.PlainText
            wrapMode: TextEdit.Wrap
            leftPadding: 7; rightPadding: 7
            topPadding: 4; bottomPadding: 4
            font.pixelSize: 13
            color: Theme.textBright
            placeholderTextColor: Theme.muted
            selectionColor: Theme.accent
            selectedTextColor: Theme.accentText
            selectByMouse: true
            background: null
            Accessible.name: root.accessibleName
            Accessible.multiLine: true

            onTextChanged: {
                if (root.loading) return
                if (length > root.maximumLength) { trim(); return }   // das Kürzen meldet sich selbst noch einmal
                root.edited(text)
            }
            function trim() {
                const over = length - root.maximumLength
                // Zu viel ist, was eben vor den Cursor kam.
                const end = cursorPosition >= over ? cursorPosition : length
                let from = end - over
                const c = text.charCodeAt(from)
                if (from > 0 && c >= 0xDC00 && c <= 0xDFFF) --from   // kein halbes Zeichen stehen lassen
                remove(from, end)
            }
            function leave(e, forward) {
                const to = nextItemInFocusChain(forward)
                if (to) to.forceActiveFocus(forward ? Qt.TabFocusReason : Qt.BacktabFocusReason)
                e.accepted = true
            }
            Keys.priority: Keys.BeforeItem
            Keys.onTabPressed: (e) => leave(e, true)
            Keys.onBacktabPressed: (e) => leave(e, false)
            Keys.onPressed: (e) => {
                if ((e.key === Qt.Key_Return || e.key === Qt.Key_Enter) && (e.modifiers & Qt.ControlModifier)) {
                    e.accepted = true
                    if (!e.isAutoRepeat) root.submitted()
                }
            }
        }
    }
}
