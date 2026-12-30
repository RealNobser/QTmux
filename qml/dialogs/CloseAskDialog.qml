import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QTmux

// Rückfrage vor dem Schließen eines Fensters oder Panes (QTMUX-221). Geöffnet nur von `askClose` in
// Main.qml: `openFor(windowId, sid)`, `sid` < 0 für das ganze Fenster.
//
// 🔑 Gemerkt sind Kennungen. Was gerade zu ihnen gehört, liest der Dialog über `targetOf` neu, wenn sich
// Fenster oder Sitzungen ändern, und noch einmal vor dem Schließen. Kommt etwas dazu, zeigt er es erst
// und schließt nicht; ist nichts mehr da, wonach er fragte, verschwindet er.
// Fokus auf „Abbrechen“, Enter löst nur den Knopf mit Fokus aus.
AppDialog {
    id: dlg
    width: parent ? Math.min(460, parent.width - 16) : 460
    height: parent ? Math.min(implicitHeight, parent.height - 16) : implicitHeight
    closePolicy: Popup.CloseOnEscape   // der zweite Klick eines Doppelklicks daneben schließt ihn nicht
    forgetFocus: true

    required property CloseCheck check
    required property var targetOf        // (windowId, sid) -> {sids, whole, last} oder null
    property string revision: ""          // ändert sich mit Fenstern und Sitzungen
    signal confirmed(int windowId, int sid)

    property int windowId: -1
    property int sid: -1
    property var asked: []                // Sitzungen beim Öffnen
    property var now: ({ whole: true, last: false, rows: [] })
    property string message: ""

    readonly property string actionText: now.last ? qsTr("QTmux beenden") : now.whole ? qsTr("Fenster schließen") : qsTr("Pane schließen")
    title: now.last ? qsTr("QTmux beenden?") : now.whole ? qsTr("Fenster schließen?") : qsTr("Pane schließen?")

    function read() {
        const t = targetOf(windowId, sid)
        return t ? { whole: t.whole, last: t.last, rows: check.describe(t.sids) } : null
    }
    function openFor(w, s) {
        windowId = w
        sid = s
        const n = read()
        if (!n || n.rows.length === 0) return
        now = n
        asked = n.rows.map(r => r.sid)
        message = ""
        body.toTop()
        open()
        cancelButton.forceActiveFocus(Qt.TabFocusReason)
    }
    // Muss der Mensch neu hinsehen? Titel und Programme wechseln laufend und zählen nicht, und dass etwas
    // inzwischen fertig ist, macht das Schließen nicht schlimmer. „unknown“ (gleich nach dem Start) zählt schon als laufend.
    function differs(n) {
        if (n.whole !== now.whole || n.last !== now.last || n.rows.length !== now.rows.length) return true
        return n.rows.some(r => {
            const o = now.rows.find(x => x.sid === r.sid)
            const more = (key) => r[key].length > 0 && r[key] !== o[key]
            return !o || (r.work === "busy" && o.work !== "busy" && o.work !== "unknown") || more("agent") || more("taskId") || more("role")
        })
    }
    // true: Was dasteht, gilt noch.
    function refresh() {
        if (!visible) return false
        const n = read()
        if (!n || !n.rows.some(r => asked.indexOf(r.sid) >= 0)) { close(); return false }
        if (!differs(n)) return true
        restFocus()
        now = n
        message = qsTr("Hier hat sich etwas geändert. Bitte prüfen Sie die Liste noch einmal.")
        settle()
        cancelButton.forceActiveFocus(Qt.TabFocusReason)
        return false
    }
    onRevisionChanged: if (visible) Qt.callLater(refresh)
    function confirm() {
        if (settling || !refresh()) return
        const w = windowId, s = sid
        close()
        confirmed(w, s)
    }

    function runs(r) {
        const out = []
        if (r.agent.length > 0) out.push(qsTr("Agent: %1").arg(r.agent))
        if (r.kind === "ssh") out.push(qsTr("SSH-Verbindung"))
        else if (r.kind === "serial") out.push(qsTr("Serielle Verbindung"))
        else if (r.kind === "plugin") out.push(qsTr("Verbindung eines Plugins"))
        else if (r.agent.length > 0) return out[0]
        else if (r.work === "ended") out.push(qsTr("Programm beendet"))
        else if (r.program.length > 0) out.push(qsTr("Läuft: %1").arg(r.program))
        else if (r.work === "unknown") out.push(qsTr("Nicht feststellbar, ob etwas läuft"))
        else if (r.work === "idle") out.push(qsTr("Es läuft kein Programm"))
        return out.join(" · ")
    }
    function belongs(r) {
        return r.role.length === 0 ? "" : r.place.length > 0 ? qsTr("Rolle: %1 in %2").arg(r.role).arg(r.place) : qsTr("Rolle: %1").arg(r.role)
    }
    function task(r) {
        if (r.taskId.length === 0) return ""
        const more = r.taskMore > 0 ? " " + qsTr("(und weitere: %1)").arg(r.taskMore) : ""
        return qsTr("Offener Auftrag: %1").arg(r.taskId + (r.taskTitle.length > 0 ? " " + r.taskTitle : "")) + more
    }

    standardButtons: Dialog.NoButton
    focusTarget: cancelButton
    ownEnter: true
    buttonArea: buttonRow
    onEnterPressed: {
        for (const b of [cancelButton, closeButton])
            if (b.activeFocus && b.enabled) { b.clicked(); return }
    }

    ColumnLayout {
        width: dlg.availableWidth
        height: parent ? parent.height : implicitHeight
        spacing: buttonRow.height > 28 ? 6 : 14

        DialogBody {
            id: body
            objectName: "closeAskBody"
            pages: true
            Layout.minimumHeight: Math.min(implicitHeight, 28)
            spacing: 10
            Text {
                objectName: "closeAskIntro"
                Layout.fillWidth: true
                text: dlg.now.last ? qsTr("Das ist das letzte Fenster: QTmux wird beendet, und alles, was darin läuft, endet.")
                      : dlg.now.whole && dlg.now.rows.length > 1 ? qsTr("Alle Sessions dieses Fensters enden, samt allem, was darin läuft:")
                      : qsTr("Diese Session endet, samt allem, was darin läuft:")
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: Theme.textBright
                font.pixelSize: 13
            }
            Repeater {
                model: dlg.now.rows
                delegate: ColumnLayout {
                    id: entry
                    required property var modelData
                    objectName: "closeAskEntry"
                    Layout.fillWidth: true
                    spacing: 2
                    Text {
                        objectName: "closeAskName"
                        Layout.fillWidth: true
                        text: "#" + entry.modelData.sid + "  " + entry.modelData.name
                        textFormat: Text.PlainText   // Namen kommen von Programmen
                        wrapMode: Text.Wrap
                        color: Theme.textBright
                        font.pixelSize: 13
                        font.bold: true
                    }
                    Repeater {
                        model: [dlg.runs(entry.modelData), dlg.belongs(entry.modelData), dlg.task(entry.modelData)].filter(s => s.length > 0)
                        delegate: Text {
                            required property string modelData
                            objectName: "closeAskDetail"
                            Layout.fillWidth: true
                            text: modelData
                            textFormat: Text.PlainText   // Programmname und Auftragstitel sind fremder Text
                            wrapMode: Text.Wrap
                            color: Theme.textDim
                            font.pixelSize: 12
                        }
                    }
                }
            }
        }
        // Außerhalb der Liste: Beim Rollen bliebe er sonst ungesehen.
        Text {
            objectName: "closeAskMessage"
            Layout.fillWidth: true
            visible: dlg.message.length > 0
            text: dlg.message
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            color: Theme.danger
            font.pixelSize: 13
        }
        Flow {
            id: buttonRow
            Layout.fillWidth: true
            layoutDirection: Qt.RightToLeft
            spacing: 8
            UpdateButton {
                id: closeButton
                objectName: "closeAskConfirm"
                role: "Warning"
                text: dlg.actionText
                singleHeight: 28
                wrapText: true
                width: Math.min(implicitWidth, dlg.availableWidth)
                enabled: !dlg.settling
                onClicked: dlg.confirm()
            }
            UpdateButton {
                id: cancelButton
                objectName: "closeAskCancel"
                text: qsTr("Abbrechen")
                singleHeight: 28
                wrapText: true
                width: Math.min(implicitWidth, dlg.availableWidth)
                onClicked: dlg.close()
            }
        }
    }
}
