import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QTmux

// Zwei Entscheidungen mit Folgen (QTMUX-168/169, Entwurf Tafel 5): „Ausnahme von der Prüfkette“ und
// „Auslieferung freigeben“. Geöffnet aus dem Seitenfeld „Wartet auf Sie“: `openFor(key)`.
//
// 🔑 Kein Standardknopf: Der Fokus startet auf „Später“, Enter löst nur den Knopf mit Fokus aus, und
// der Hauptknopf ist gesperrt, bis das Bestätigungsfeld angehakt ist. Anders als in den Dialogen
// „Rolle und Zugehörigkeit“ und „Familie“, wo Enter sonst den Hauptknopf nimmt.
//
// 🔑 Entschieden wird, was dasteht. Der Dialog hält den Stand vom Öffnen (`info`); der Schlüssel
// nennt Commit, Nummer der Vorlage und was ausgeliefert wird. Wartet genau dieser Eintrag nicht mehr, sagt er das, sperrt
// die Handgriffe und zeigt nie still den neuen Stand. Ändert sich nur der Stand der Prüfschritte, zeigt er
// ihn an, nimmt das Häkchen zurück und sagt es.
//
// „Später“ schließt nur; der Eintrag bleibt im Seitenfeld (dort räumt „Später“ ihn bis zum nächsten
// Start weg). „Ablehnen …“ und „Zurückweisen …“ führen zu einem zweiten Schritt mit Begründung.
AppDialog {
    id: dlg
    width: parent ? Math.min(440, parent.width - 16) : 440
    height: parent ? Math.min(implicitHeight, parent.height - 16) : implicitHeight
    closePolicy: Popup.CloseOnEscape   // ein Klick daneben (auch der zweite eines Doppelklicks) schließt nicht

    forgetFocus: true
    required property var board        // TaskBoard: details, grant, decline, waitingChanged
    property string key: ""
    property var info: ({})
    property bool declining: false     // zweiter Schritt
    property bool lapsed: false        // der Eintrag wartet nicht mehr
    property bool acting: false
    property string message: ""
    readonly property bool release: info.kind === "release"
    readonly property var gates: info.gates || []
    readonly property string commit: shortCommit(info.commit)

    title: release ? qsTr("Auslieferung freigeben") : qsTr("Ausnahme von der Prüfkette")

    function shortCommit(c) { return (c || "").substring(0, 12) }
    // In EINEM Durchgang einsetzen: Titel setzt das laufende Programm, ein „%2“ darin wäre bei
    // `.arg().arg()` der nächste Platzhalter.
    function fill(text, values) { return text.replace(/%([1-9])/g, (m, n) => String(values[n - 1])) }
    function person(title, id) { return id >= 0 ? title + " (#" + id + ")" : qsTr("Sitzung läuft nicht") }
    function when(ms) { return new Date(ms).toLocaleString(Qt.locale(), Locale.ShortFormat) }
    readonly property string place: info.projectName || info.familyName || ""
    function stateWord(s) {
        return s === "passed" ? qsTr("bestanden") : s === "flagged" ? qsTr("beanstandet")
             : s === "waived" ? qsTr("ausgenommen") : qsTr("offen")
    }
    function stateMark(s) { return s === "passed" ? "✓" : s === "flagged" ? "✕" : s === "waived" ? "–" : "○" }
    function stateColor(s) { return s === "passed" ? Theme.ok : s === "flagged" ? Theme.danger : s === "waived" ? Theme.warn : Theme.muted }
    function gateText(g) {
        return [g.name].concat(g.by.map(p => person(p.title, p.id))).concat([stateWord(g.state)]).join(" · ")
    }
    // Woran der Mensch seine Entscheidung festmacht; ein neuer Titel einer Sitzung gehört nicht dazu.
    function stand(d) { return JSON.stringify([d.commit, d.gates.map(g => [g.gate, g.state])]) }

    shownState: info.gates ? JSON.stringify([key, stand(info), declining, lapsed]) : ""
    function openFor(k) {
        const d = board ? board.details(k) : { ok: false }
        if (!d.ok) return
        key = k
        info = d
        declining = false
        lapsed = false
        message = ""
        agree.checked = false
        note.text = ""
        open()
        laterButton.forceActiveFocus(Qt.TabFocusReason)
    }
    // Was eben noch frei war, ist jetzt gesperrt: Häkchen fort, Fokus zurück auf „Später“ bzw.
    // „Schließen“, im zweiten Schritt auf „Zurück“: Dort stehen die Prüfschritte nicht, und wer sie prüfen will,
    // geht zurück. Ein Feld, in dem der Mensch gerade tippt, behält den Fokus: Sonst löste das nächste
    // Leerzeichen den Knopf aus, zu dem er sprang.
    function tell(why) {
        const typing = note.activeFocus
        if (!typing) restFocus()   // vor dem Sperren
        agree.checked = false
        message = why
        stepFresh = false
        settle()
        if (typing) return
        const to = declining && !lapsed ? backButton : laterButton
        to.forceActiveFocus(Qt.TabFocusReason)
    }
    // Der Schritt hat eben gewechselt: Dann wartet auch „Zurück“, sonst nähme es der zweite Klick eines
    // Doppelklicks auf „Zurückweisen …“.
    property bool stepFresh: false
    function lapse(why) {
        if (!note.activeFocus) restFocus()
        lapsed = true
        tell(why)
    }
    function check() {
        if (!visible || acting || lapsed) return
        const d = board.details(key)
        if (!d.ok) { lapse(qsTr("Dieser Eintrag wartet nicht mehr auf Sie.")); return }
        if (stand(d) === stand(info)) return
        info = d
        tell(gatesChanged)
    }
    readonly property string gatesChanged: qsTr("Der Stand der Prüfschritte hat sich geändert. Bitte prüfen Sie ihn noch einmal.")
    function decide(grant) {
        if (lapsed || settling || (grant && !agree.checked)) return
        acting = true
        const why = grant ? board.grant(key, "") : board.decline(key, note.text)
        acting = false
        if (why.length === 0) { close(); return }
        // Wartet der Eintrag noch, gilt er weiter: Der Schlüssel nennt Commit, Vorlage und Auslieferung.
        // Anders sein können nur die Prüfschritte; der Dialog zeigt sie neu und sagt es, das Häkchen ist fort.
        const d = board.details(key)
        if (d.ok) {
            const same = stand(d) === stand(info)
            info = d
            tell(sentences([why, same ? "" : gatesChanged]))
        } else lapse(sentences([why, qsTr("Dieser Eintrag wartet nicht mehr auf Sie.")]))
    }
    function startDecline() {
        restFocus()
        stepFresh = true
        declining = true   // sperrt über `shownState`: Die Knöpfe stehen dort, wo eben andere standen
        message = ""
        note.forceActiveFocus(Qt.TabFocusReason)
    }
    function endDecline() {
        restFocus()
        declining = false
        message = ""
        laterButton.forceActiveFocus(Qt.TabFocusReason)
    }

    Connections {
        target: dlg.board
        ignoreUnknownSignals: true
        function onWaitingChanged() { dlg.check() }
    }

    standardButtons: Dialog.NoButton
    focusTarget: laterButton.visible ? laterButton : backButton
    ownEnter: true
    buttonArea: buttonRow
    onEnterPressed: {
        for (const b of [laterButton, declineButton, grantButton, backButton, sendButton])
            if (b.activeFocus && b.enabled) { b.clicked(); return }
    }

    component Fact: RowLayout {
        id: fact
        property string label: ""
        property string value: ""
        visible: value.length > 0
        Layout.fillWidth: true
        spacing: 10
        Text {
            Layout.preferredWidth: 104
            Layout.alignment: Qt.AlignTop
            text: fact.label
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            color: Theme.muted
            font.pixelSize: 12
        }
        Text {
            objectName: fact.objectName + "Value"
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignTop
            text: fact.value
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            color: Theme.textBright
            font.pixelSize: 13
        }
    }
    // Ein Prüfschritt mit seinem Stand. Zeichen als Text, nicht als Shape: rollt in jeder Zeichenart mit.
    component GateLine: RowLayout {
        id: line
        required property var modelData
        objectName: "gate-" + modelData.gate
        Layout.fillWidth: true
        spacing: 6
        Text {
            Layout.preferredWidth: 12
            Layout.alignment: Qt.AlignTop
            text: dlg.stateMark(line.modelData.state)
            textFormat: Text.PlainText
            color: dlg.stateColor(line.modelData.state)
            font.pixelSize: 13
            font.bold: true
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2
            Text {
                objectName: "gateText"
                Layout.fillWidth: true
                text: dlg.gateText(line.modelData)
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: Theme.textBright
                font.pixelSize: 13
            }
            Text {
                objectName: "gateFinding"
                visible: text.length > 0
                Layout.fillWidth: true
                text: line.modelData.finding
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                maximumLineCount: 3
                elide: Text.ElideRight
                color: Theme.muted
                font.pixelSize: 12
            }
        }
    }
    component GateRows: RowLayout {
        id: rows
        property string label: ""
        property var list: []
        visible: list.length > 0
        Layout.fillWidth: true
        spacing: 10
        Text {
            Layout.preferredWidth: 104
            Layout.alignment: Qt.AlignTop
            text: rows.label
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            color: Theme.muted
            font.pixelSize: 12
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 4
            Repeater { model: rows.list; delegate: GateLine {} }
        }
    }

    ColumnLayout {
        id: parts
        width: dlg.availableWidth
        height: parent ? parent.height : implicitHeight   // availableHeight zählt den Titel mit
        // Bricht die Knopfreihe um (große Schrift, lange Übersetzung), geben die Teile darüber Platz her.
        readonly property bool tight: buttonRow.height > 28
        spacing: buttonRow.height > 100 ? 4 : tight ? 6 : 14

        DialogBody {
            objectName: "decisionBody"
            Layout.minimumHeight: Math.min(implicitHeight, parts.tight ? 16 : 28)
            spacing: 14

            Rectangle {
                visible: !dlg.release && !dlg.declining
                Layout.fillWidth: true
                implicitHeight: warnText.implicitHeight + 16
                radius: 8
                color: "transparent"
                border.color: Theme.warn
                Text {
                    id: warnText
                    objectName: "decisionWarning"
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 8
                    text: dlg.fill(qsTr("Gilt nur für %1. Die Prüfkette von „%2“ bleibt unverändert."), [dlg.info.taskId, dlg.place])
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    color: Theme.warn
                    font.pixelSize: 13
                    font.bold: true
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6
                Fact {
                    objectName: "factTask"
                    label: qsTr("Auftrag")
                    value: [(dlg.info.taskId || "") + " " + (dlg.info.title || ""),
                            dlg.person(dlg.info.recipient, dlg.info.recipientId), dlg.place].join(" · ")
                }
                Fact {
                    objectName: "factState"
                    visible: dlg.release
                    label: qsTr("Geprüfter Stand")
                    value: {
                        if (!dlg.release) return ""
                        const i = dlg.info
                        const at = dlg.when(i.judgedMs > 0 ? i.judgedMs : i.submittedMs)
                        const what = i.branch ? dlg.fill(qsTr("Zweig %1 · Commit %2"), [i.branch, dlg.commit])
                                              : qsTr("Commit %1").arg(dlg.commit)
                        return what + ", " + (i.judgedMs > 0 ? qsTr("geprüft %1") : qsTr("gemeldet %1")).arg(at)
                    }
                }
                // Angabe des Agenten, von QTmux nicht geprüft; fehlt sie, steht auch das da.
                Fact {
                    objectName: "factShipment"
                    visible: dlg.release
                    label: qsTr("Was ausgeliefert wird")
                    value: dlg.release ? (dlg.info.shipment || "") : ""
                }
                GateRows {
                    objectName: "factVerdicts"
                    visible: dlg.release && !dlg.declining && list.length > 0
                    label: qsTr("Urteile")
                    list: dlg.release ? dlg.gates : []
                }
                Fact {
                    objectName: "factNoGates"
                    visible: dlg.release && !dlg.declining && dlg.gates.length === 0
                    label: qsTr("Urteile")
                    value: qsTr("Keine. Die Prüfkette hat keine Prüfschritte.")
                }
                GateRows {
                    objectName: "factSkipped"
                    label: qsTr("Entfällt")
                    list: dlg.release ? [] : dlg.gates.filter(g => g.gate === dlg.info.gate)
                }
                GateRows {
                    objectName: "factKept"
                    visible: !dlg.declining && list.length > 0
                    label: qsTr("Bleibt")
                    list: dlg.release ? [] : dlg.gates.filter(g => g.gate !== dlg.info.gate)
                }
                Fact {
                    objectName: "factRequester"
                    visible: !dlg.release
                    label: qsTr("Erbeten von")
                    value: dlg.release ? "" : dlg.person(dlg.info.byTitle, dlg.info.bySession) + " · " + dlg.when(dlg.info.requestedMs || 0)
                }
            }

            ColumnLayout {
                visible: !dlg.release
                Layout.fillWidth: true
                spacing: 4
                Text { text: qsTr("Begründung"); textFormat: Text.PlainText; color: Theme.muted; font.pixelSize: 12 }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10
                    Rectangle { Layout.fillHeight: true; implicitWidth: 2; color: Theme.border }
                    Text {
                        objectName: "decisionReason"
                        Layout.fillWidth: true
                        text: dlg.info.reason || qsTr("Keine angegeben.")
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                        color: Theme.textBright
                        font.pixelSize: 13
                    }
                }
            }

            Text {
                objectName: "decisionHint"
                visible: dlg.release && !dlg.declining
                Layout.fillWidth: true
                text: (dlg.info.humanRule ? dlg.fill(qsTr("In „%1“ geben nur Sie Auslieferungen frei."), [dlg.place])
                     : dlg.info.why === "vacant" ? qsTr("Die Familie hat keinen Meta-Coordinator, darum geben Sie die Auslieferung frei.")
                     : dlg.info.why === "not-running" ? qsTr("Wer die Auslieferung freigeben darf, läuft nicht. Darum liegt es bei Ihnen.")
                     : qsTr("Die Auslieferung geben Sie frei."))
                    + " " + qsTr("Ändert sich der Stand nach der Freigabe, verfällt sie.")
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: Theme.muted
                font.pixelSize: 12
            }

            // Zweiter Schritt: was geschieht, und die Begründung.
            ColumnLayout {
                visible: dlg.declining
                Layout.fillWidth: true
                spacing: 4
                Text {
                    objectName: "declineEffect"
                    Layout.fillWidth: true
                    Layout.bottomMargin: 6
                    text: dlg.release ? qsTr("Der Auftrag geht zur Nachbesserung zurück. Die Prüfung beginnt danach neu.")
                                      : qsTr("Der Prüfschritt bleibt in der Prüfkette. Der Auftrag braucht weiter ein Urteil dafür.")
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    color: Theme.textBright
                    font.pixelSize: 13
                }
                Text {
                    Layout.fillWidth: true
                    text: qsTr("Ihre Begründung (freiwillig)")
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    color: Theme.muted
                    font.pixelSize: 12
                }
                DialogField {
                    id: note
                    objectName: "decisionNote"
                    Layout.fillWidth: true
                    readOnly: dlg.lapsed   // nicht gesperrt, sonst verlöre es den Fokus
                    opacity: dlg.lapsed ? 0.45 : 1.0
                    maximumLength: 1000
                    Accessible.name: qsTr("Ihre Begründung (freiwillig)")
                }
            }
        }

        // Außerhalb des rollenden Teils: Was man bestätigt und warum etwas nicht geht, steht im Bild.
        DialogBody {
            objectName: "decisionMessages"
            visible: !dlg.declining || dlg.message.length > 0
            Layout.minimumHeight: Math.min(implicitHeight, parts.tight ? 24 : 40)
            spacing: 8
            Text {
                objectName: "decisionMessage"
                visible: text.length > 0
                Layout.fillWidth: true
                text: dlg.message
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: Theme.danger
                font.pixelSize: 13
            }
            DialogCheck {
                id: agree
                objectName: "decisionAgree"
                visible: !dlg.declining && !dlg.lapsed
                Layout.fillWidth: true
                wrap: true
                checked: false
                enabled: !dlg.settling
                text: dlg.release ? dlg.fill(qsTr("Ich gebe genau diesen Stand frei (%1)."), [dlg.commit])
                                  : dlg.fill(qsTr("Ich habe die Begründung gelesen und erteile die Ausnahme nur für %1."), [dlg.info.taskId])
            }
        }

        Flow {
            id: buttonRow
            Layout.fillWidth: true
            layoutDirection: Qt.RightToLeft
            spacing: 8
            UpdateButton {
                id: grantButton
                objectName: "decisionGrant"
                visible: !dlg.declining && !dlg.lapsed
                role: dlg.release ? "Primary" : "Warning"
                text: dlg.release ? qsTr("Auslieferung freigeben") : qsTr("Ausnahme erteilen")
                singleHeight: 28
                wrapText: true
                width: Math.min(implicitWidth, dlg.availableWidth)
                enabled: agree.checked && !dlg.settling
                onClicked: dlg.decide(true)
            }
            UpdateButton {
                id: declineButton
                objectName: "decisionDecline"
                visible: !dlg.declining && !dlg.lapsed
                text: dlg.release ? qsTr("Zurückweisen …") : qsTr("Ablehnen …")
                singleHeight: 28
                wrapText: true
                width: Math.min(implicitWidth, dlg.availableWidth)
                onClicked: dlg.startDecline()
            }
            UpdateButton {
                id: laterButton
                objectName: "decisionLater"
                visible: !dlg.declining || dlg.lapsed
                text: dlg.lapsed ? qsTr("Schließen") : qsTr("Später")
                singleHeight: 28
                wrapText: true
                width: Math.min(implicitWidth, dlg.availableWidth)
                onClicked: dlg.close()
            }
            UpdateButton {
                id: sendButton
                objectName: "decisionSend"
                visible: dlg.declining && !dlg.lapsed
                role: "Warning"
                text: dlg.release ? qsTr("Zurückweisen") : qsTr("Ablehnen")
                singleHeight: 28
                wrapText: true
                width: Math.min(implicitWidth, dlg.availableWidth)
                enabled: !dlg.settling
                onClicked: dlg.decide(false)
            }
            UpdateButton {
                id: backButton
                objectName: "decisionBack"
                visible: dlg.declining && !dlg.lapsed
                text: qsTr("Zurück")
                singleHeight: 28
                wrapText: true
                width: Math.min(implicitWidth, dlg.availableWidth)
                enabled: !(dlg.settling && dlg.stepFresh)
                onClicked: dlg.endDecline()
            }
        }
    }
}
