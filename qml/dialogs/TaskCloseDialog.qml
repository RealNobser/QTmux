import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QTmux

// Einen Auftrag beenden (QTMUX-168): zurückziehen, oder als ausgeliefert melden, wenn die Auslieferung
// freigegeben ist. Geöffnet aus „Offene Aufträge“ der Übersicht: `openFor(node, number)`.
//
// Der Dialog IST die Rückfrage: Er nennt Auftrag und Stand, der Fokus startet auf „Abbrechen“, und
// Enter löst nur den Knopf mit Fokus aus, weil es zwei gegensätzliche Handgriffe gibt. Entschieden
// wird, was dasteht: Der Schlüssel nennt Zustand, Commit, Vorlage und was ausgeliefert wird; der Dialog
// vergleicht dazu alles, was er zeigt (`stand`). Hat sich etwas geändert, geschieht nichts, und er zeigt den
// neuen Stand mit einem Satz dazu.
AppDialog {
    id: dlg
    width: parent ? Math.min(440, parent.width - 16) : 440
    height: parent ? Math.min(implicitHeight, parent.height - 16) : implicitHeight
    closePolicy: Popup.CloseOnEscape

    forgetFocus: true
    required property var board        // TaskBoard: closeDetails, withdraw, reportReleased
    required property var stageText    // Zustand eines Auftrags in Worten (OverviewView)
    property string node: ""
    property int number: 0
    property var info: ({})
    property bool gone: false
    property bool acting: false
    property string message: ""

    title: qsTr("Auftrag beenden")

    function openFor(n, nr) {
        const d = board ? board.closeDetails(n, nr) : { ok: false }
        if (!d.ok) return
        node = n
        number = nr
        info = d
        gone = false
        message = ""
        note.text = ""
        open()
        cancelButton.forceActiveFocus(Qt.TabFocusReason)
    }
    // Alles, was dasteht. Nur der Titel der Sitzung zählt nicht: Den ändert ihr Programm laufend.
    function stand(d) { return JSON.stringify([d.key, d.taskId, d.title, d.place, d.recipientId, stageText(d), d.canReport]) }
    shownState: info.ok ? JSON.stringify([stand(info), gone]) : ""
    // true = Der Dialog zeigt den Stand, der gilt. `why`: Grund des Kerns, der eben abgelehnt hat; er
    // steht vor dem Satz über den geänderten Stand.
    function check(why) {
        if (!visible || acting || gone) return false
        const d = board.closeDetails(node, number)
        const same = d.ok && stand(d) === stand(info)
        if (same && !why) { info = d; return true }
        // Wer in der Begründung tippt, behält das Feld: Sonst schlösse das nächste Leerzeichen den Dialog.
        const typing = note.activeFocus
        if (!typing) restFocus()
        if (d.ok) info = d
        else gone = true
        const change = same ? "" : d.ok ? qsTr("Der Auftrag hat sich geändert. Bitte prüfen Sie ihn noch einmal.")
                                        : qsTr("Dieser Auftrag ist nicht mehr offen.")
        message = sentences([why, change])
        settle()
        if (!typing) cancelButton.forceActiveFocus(Qt.TabFocusReason)
        return false
    }
    function act(withdraw) {
        if (settling || !check()) return
        acting = true
        const why = withdraw ? board.withdraw(info.key, note.text) : board.reportReleased(info.key)
        acting = false
        if (why.length === 0) { close(); return }
        check(why)
    }

    Connections {
        target: dlg.board
        ignoreUnknownSignals: true
        function onWaitingChanged() { dlg.check() }
    }

    standardButtons: Dialog.NoButton
    focusTarget: cancelButton
    ownEnter: true
    buttonArea: buttonRow
    onEnterPressed: {
        for (const b of [cancelButton, withdrawButton, releasedButton])
            if (b.activeFocus && b.enabled) { b.clicked(); return }
    }

    ColumnLayout {
        id: parts
        width: dlg.availableWidth
        height: parent ? parent.height : implicitHeight
        // Bricht die Knopfreihe um (große Schrift, lange Übersetzung), geben die Teile darüber Platz her.
        readonly property bool tight: buttonRow.height > 28
        spacing: buttonRow.height > 100 ? 4 : tight ? 6 : 14

        DialogBody {
            objectName: "closeTaskBody"
            Layout.minimumHeight: Math.min(implicitHeight, parts.tight ? 16 : 28)
            spacing: 10
            Text {
                objectName: "closeTaskName"
                Layout.fillWidth: true
                text: (dlg.info.taskId || "") + " " + (dlg.info.title || "")
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: Theme.textBright
                font.pixelSize: 14
                font.bold: true
            }
            Text {
                objectName: "closeTaskState"
                Layout.fillWidth: true
                // Einzeln verkettet, nie `.arg().arg()`: Der Titel der Sitzung kommt von außen.
                text: [dlg.info.place || "",
                       dlg.info.recipientId >= 0 ? dlg.info.recipient + " (#" + dlg.info.recipientId + ")" : qsTr("niemand führt ihn"),
                       dlg.stageText(dlg.info),
                       dlg.info.commit ? qsTr("Commit %1").arg(dlg.info.commit.substring(0, 12)) : ""].filter(s => s.length > 0).join(" · ")
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: Theme.muted
                font.pixelSize: 12
            }
            Text {
                objectName: "closeTaskShipment"
                visible: dlg.info.canReport === true || dlg.info.shipmentStated === true
                Layout.fillWidth: true
                text: qsTr("Was ausgeliefert wird") + ": " + (dlg.info.shipment || "")
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: Theme.textBright
                font.pixelSize: 13
            }
            Text {
                objectName: "closeTaskEffect"
                Layout.fillWidth: true
                text: (dlg.info.canReport ? qsTr("„Ausgeliefert melden“ schließt den Auftrag als erledigt ab.") + " " : "")
                    + qsTr("„Zurückziehen“ beendet ihn ohne Ergebnis.")
                    + " " + qsTr("Das lässt sich nicht rückgängig machen; die Beteiligten erfahren es.")
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: Theme.textBright
                font.pixelSize: 13
            }
            Text {
                Layout.fillWidth: true
                text: qsTr("Begründung für das Zurückziehen (freiwillig)")
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: Theme.muted
                font.pixelSize: 12
            }
            DialogField {
                id: note
                objectName: "closeTaskNote"
                Layout.fillWidth: true
                readOnly: dlg.gone   // nicht gesperrt, sonst verlöre es den Fokus
                opacity: dlg.gone ? 0.45 : 1.0
                maximumLength: 500
                Accessible.name: qsTr("Begründung für das Zurückziehen (freiwillig)")
            }
        }
        // Rollt für sich: Ein langer Grund schiebt die Knöpfe nicht aus dem Dialog.
        DialogBody {
            objectName: "closeTaskMessages"
            messageArea: true
            visible: dlg.message.length > 0
            Layout.minimumHeight: Math.min(implicitHeight, parts.tight ? 16 : 28)
            Text {
                objectName: "closeTaskMessage"
                Layout.fillWidth: true
                text: dlg.message
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: Theme.danger
                font.pixelSize: 13
            }
        }
        Flow {
            id: buttonRow
            Layout.fillWidth: true
            layoutDirection: Qt.RightToLeft
            spacing: 8
            // „Ausgeliefert melden“ kommt und geht. Es steht zuletzt, also links: So bleibt jeder andere Knopf an
            // seinem Platz, und es erscheint, wo keiner stand. Solange es fehlt, hält ein leeres Feld den Platz:
            // Bräche die Reihe erst mit ihm um, wüchse der Dialog, und die übrigen Knöpfe rückten nach oben.
            UpdateButton {
                id: withdrawButton
                objectName: "closeTaskWithdraw"
                visible: !dlg.gone
                role: "Warning"
                text: qsTr("Zurückziehen")
                singleHeight: 28
                wrapText: true
                width: Math.min(implicitWidth, dlg.availableWidth)
                enabled: !dlg.settling
                onClicked: dlg.act(true)
            }
            UpdateButton {
                id: cancelButton
                objectName: "closeTaskCancel"
                text: dlg.gone ? qsTr("Schließen") : qsTr("Abbrechen")
                singleHeight: 28
                wrapText: true
                width: Math.min(implicitWidth, dlg.availableWidth)
                onClicked: dlg.close()
            }
            UpdateButton {
                id: releasedButton
                objectName: "closeTaskReleased"
                visible: !dlg.gone && dlg.info.canReport === true
                role: "Primary"
                text: qsTr("Ausgeliefert melden")
                singleHeight: 28
                wrapText: true
                width: Math.min(implicitWidth, dlg.availableWidth)
                enabled: !dlg.settling
                onClicked: dlg.act(false)
            }
            Item {
                visible: !dlg.gone && !releasedButton.visible
                width: releasedButton.width
                height: releasedButton.height
            }
        }
    }
}
