import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QTmux

// Seitenfeld „Wartet auf Sie“ der Übersicht (QTMUX-168; Daten aus QTMUX-169).
//
// `source` ist die Datenquelle mit der Schnittstelle von `TaskBoard`: `waiting()`,
// `waitingCount`, `grant(key, note)`, `decline(key, note)`, `later(key)` und die Signale
// `waitingChanged`. Ohne Quelle (null) zeigt das Feld den leeren Zustand.
//
// 🔑 Den Schlüssel eines Eintrags baut das Feld nie selbst; es nimmt ihn unverändert aus
// `waiting()`. Lehnt die Quelle ihn als veraltet ab („Dieser Eintrag wartet nicht mehr auf
// Sie.“), zeigt das Feld den Satz und liest die Liste neu (`decide`).
//
// Über eine Ausnahme und eine Auslieferung entscheidet der Mensch im Dialog (`TaskDecisionDialog`),
// den „Prüfen …“ öffnet (`reviewRequested`); hier steht nur, worum es geht. „Später“ blendet nur den
// Eintrag aus; die Auftragszeile der Übersicht behält ihr Kennzeichen (`TaskBoard::tileFor`,
// waitsForYou).
//
// R4: Jede Art, die `waiting()` liefert (exception, release, vacancy, book, orphan), und eine bereinigte Datei, hat hier einen Titel,
// einen vollständigen Satz und einen Handgriff, der wirkt.
Rectangle {
    id: wp
    property var source: null
    /// Wartende Prüfungen und Freigaben anderer: Listen von {taskId, text} (von der Übersicht).
    property var pendingReviews: []
    property var pendingOthers: []
    /// Prüfschritte zu einem Eintrag aus `pendingReviews` (`node`, `number`), wie `TaskChecks` sie will.
    property var checksOf: function(node, number) { return [] }
    // Was aufgeklappt ist, steht hier und nicht in den Zeilen: Sie kommen und gehen mit ihrem Auftrag.
    property var openTasks: ({})
    property var openChecks: ({})
    function flip(map, key) { keeper.release(); const m = Object.assign({}, map); m[key] = m[key] !== true; return m }
    /// Wer steht oben, wenn nichts offen ist (Leertext „Keine. {Sitzung} hat nichts offen.“).
    property string topLabel: ""
    property string message: ""
    property string monoFamily: "monospace"
    signal assignRequested(var entry)
    signal reviewRequested(string key)
    signal endRequested(string node, int number)
    function shortCommit(c) { return (c || "").length > 12 ? c.substring(0, 12) : (c || "") }

    // Solange gerollt wird, steht die Liste still; danach kommt, was auflief (QTMUX-220).
    readonly property bool scrolling: flick.moving
    property bool stale: false
    onScrollingChanged: if (!scrolling && stale) refresh()
    /// Führt `change` aus und hält dabei fest, was zu sehen ist.
    function keepPlace(change) { keeper.keep(change) }
    ScrollKeeper { id: keeper; area: flick }

    property var entries: []
    function refresh() {
        if (scrolling) { stale = true; return }
        stale = false
        let w = source ? source.waiting() : []
        // Bereinigte Dateien (QTMUX-187) stehen oben wie „Meldungen entfallen“: gesperrt ist nichts, nur zur Kenntnis.
        if (source && source.cleanedNotices)
            w = source.cleanedNotices().map(n => ({ kind: "cleaned", key: "cleaned-" + n.key, file: n.key, reason: n.text })).concat(w)
        if (JSON.stringify(w) !== JSON.stringify(entries)) keepPlace(() => { entries = w })
    }
    onSourceChanged: refresh()
    Component.onCompleted: refresh()

    Connections {
        target: wp.source
        ignoreUnknownSignals: true
        function onWaitingChanged() { wp.refresh() }
    }

    /// Erteilen (`grant = true`) oder ablehnen. Leer = gelungen, sonst der Satz der Quelle.
    function decide(key, grant, note) {
        if (!source) return ""
        const why = grant ? source.grant(key, note || "") : source.decline(key, note || "")
        message = why
        if (why.length > 0) refresh()   // gelungen meldet die Quelle selbst
        return why
    }
    function later(key) {
        if (!source) return
        source.later(key)
        message = ""
    }

    // Zur Kenntnis: Es gibt nichts zu entscheiden, der Eintrag geht mit „Verstanden“ für immer
    // („Später“ blendete ihn nur bis zum nächsten Start aus).
    function isNotice(e) { return e.key === "delivery" || e.kind === "cleaned" }
    function kindTitle(e) {
        switch (e.kind) {
        case "exception": return qsTr("Ausnahme von der Prüfkette")
        case "release": return qsTr("Auslieferung freigeben")
        case "vacancy": return qsTr("Stelle unbesetzt")
        case "orphan": return qsTr("Auftrag ohne Projekt")
        case "cleaned": return qsTr("Datei bereinigt")
        // Zwei Fälle des Auftragsbuchs: gesperrt, oder nur ein Verlust zur Kenntnis (`isNotice`).
        case "book": return isNotice(e) ? qsTr("Meldungen entfallen") : qsTr("Auftragsbuch gesperrt")
        }
        return qsTr("Unbekannter Eintrag")
    }
    // In EINEM Durchgang einsetzen: Den Titel setzt das laufende Programm, und bei `.arg().arg()`
    // ersetzte ein „%2“ darin den nächsten Platzhalter.
    function fill(text, values) { return text.replace(/%([1-9])/g, (m, n) => String(values[n - 1])) }
    function placeOf(e) {
        return e.projectName ? qsTr("Projekt „%1“").arg(e.projectName) : qsTr("Familie „%1“").arg(e.familyName || "")
    }
    function kindDetail(e) {
        switch (e.kind) {
        case "exception":
            return (e.bySession >= 0 ? fill(qsTr("„%1“ (#%2) bittet in %3 um eine Ausnahme vom Prüfschritt „%4“."),
                                            [e.byTitle, e.bySession, placeOf(e), e.gateName])
                                     : fill(qsTr("In %1 ist eine Ausnahme vom Prüfschritt „%2“ erbeten. Die Sitzung läuft nicht mehr."),
                                            [placeOf(e), e.gateName]))
                 + ((e.reason || "").length > 0 ? " " + qsTr("Begründung: %1").arg(e.reason) : "")
        case "release":
            return qsTr("Die Prüfung in %1 ist abgeschlossen.").arg(placeOf(e)) + " "
                 + (e.why === "vacant" ? qsTr("Die Familie hat keinen Meta-Coordinator, darum geben Sie die Auslieferung frei.")
                  : e.why === "not-running" ? qsTr("Wer die Auslieferung freigeben darf, läuft nicht. Darum liegt es bei Ihnen.")
                  : qsTr("Die Auslieferung geben Sie frei."))
        case "vacancy":
            return e.role === "meta-coordinator" ? qsTr("Die Familie „%1“ hat keinen Meta-Coordinator.").arg(e.familyName)
                                                 : qsTr("Das Projekt „%1“ hat keinen Coordinator.").arg(e.projectName)
        case "orphan": return qsTr("Das Projekt dieses Auftrags fehlt, und QTmux konnte ihn nicht selbst zurückziehen. Das können Sie tun.")
        case "cleaned":
        case "book": return e.reason
        }
        return ""
    }

    color: Theme.bgSidebar
    implicitWidth: 300

    Rectangle { width: 1; height: parent.height; color: Theme.border }

    Flickable {
        id: flick
        anchors.fill: parent
        anchors.leftMargin: 1
        contentHeight: col.implicitHeight + 32
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollIndicator.vertical: ScrollIndicator {}

        ColumnLayout {
            id: col
            x: 16
            y: 16
            width: wp.width - 33
            spacing: 12

            RowLayout {
                spacing: 8
                Text {
                    text: qsTr("Wartet auf Sie")
                    // Nie breiter als das Feld neben dem Zähler: Ein RowLayout, dessen Mindestbreite
                    // größer ist als sein Platz, zieht sonst das ganze Feld aus dem Fenster.
                    Layout.preferredWidth: Math.min(Math.ceil(implicitWidth), col.width - 56)
                    elide: Text.ElideRight
                    color: Theme.textBright
                    font.pixelSize: 14
                    font.bold: true
                }
                Rectangle {
                    visible: wp.entries.length > 0
                    implicitWidth: Math.min(48, Math.max(18, badge.implicitWidth + 12))
                    implicitHeight: 18
                    radius: 9
                    color: Theme.warn
                    Text {
                        id: badge
                        anchors.centerIn: parent
                        textFormat: Text.PlainText
                        text: String(wp.entries.length)
                        color: Theme.bgMain
                        font.pixelSize: 11
                        font.bold: true
                    }
                }
            }

            Text {
                objectName: "waitingMessage"
                visible: wp.message.length > 0
                Layout.fillWidth: true
                text: wp.message
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: Theme.danger
                font.pixelSize: 12
            }

            // Leerer Zustand
            Text {
                objectName: "waitingEmpty"
                visible: wp.entries.length === 0
                Layout.fillWidth: true
                text: wp.source ? qsTr("Nichts wartet auf Sie.") : qsTr("Keine Aufträge geladen.")
                wrapMode: Text.Wrap
                color: Theme.muted
                font.pixelSize: 12
            }

            // „Später“ entscheidet nichts: Kacheln und Köpfe zählen den Eintrag weiter mit.
            Text {
                objectName: "waitingLater"
                readonly property int n: wp.source && wp.source.laterCount ? wp.source.laterCount : 0
                visible: n > 0
                Layout.fillWidth: true
                text: qsTr("Auf später gelegt: %1. Kommt mit dem nächsten Start wieder.").arg(n)
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: Theme.muted
                font.pixelSize: 12
            }

            Repeater {
                model: KeyedListModel { keys: ["key"]; items: wp.entries }
                delegate: Rectangle {
                    required property var modelData
                    readonly property bool keepsPlace: true   // ScrollKeeper
                    objectName: "waiting-" + modelData.key
                    Layout.fillWidth: true
                    implicitHeight: entryCol.implicitHeight + 20
                    radius: 8
                    color: Theme.bgMain
                    border.color: modelData.kind === "vacancy" ? Theme.border : Theme.warn
                    ColumnLayout {
                        id: entryCol
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: 10
                        spacing: 6
                        Text {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            text: wp.kindTitle(modelData)
                            textFormat: Text.PlainText
                            color: Theme.textBright
                            font.pixelSize: 12
                            font.bold: true
                        }
                        Text {
                            visible: (modelData.taskId || "").length > 0
                            Layout.fillWidth: true
                            text: (modelData.taskId || "") + " · " + (modelData.title || "")
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            color: Theme.textBright
                            font.pixelSize: 12
                        }
                        Text {
                            Layout.fillWidth: true
                            text: wp.kindDetail(modelData)
                            textFormat: Text.PlainText
                            wrapMode: Text.Wrap
                            color: Theme.muted
                            font.pixelSize: 12
                        }
                        Text {
                            objectName: "commit-" + modelData.key
                            visible: modelData.kind === "release"
                            Layout.fillWidth: true
                            text: qsTr("Commit %1").arg(wp.shortCommit(modelData.commit))
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            color: Theme.textBright
                            font.family: wp.monoFamily
                            font.pixelSize: 12
                        }
                        // Bricht um: Das Feld ist fest 300 breit, mit breiter Schrift passen die
                        // Knöpfe nicht nebeneinander und lägen sonst außerhalb des Fensters.
                        Flow {
                            Layout.fillWidth: true
                            spacing: 6
                            UpdateButton {
                                width: Math.min(Math.ceil(implicitWidth), parent.width)
                                textElide: Text.ElideRight
                                objectName: "review-" + modelData.key
                                visible: modelData.kind === "exception" || modelData.kind === "release"
                                role: "Primary"
                                text: qsTr("Prüfen …")
                                implicitHeight: 26
                                onClicked: wp.reviewRequested(modelData.key)
                            }
                            UpdateButton {
                                width: Math.min(Math.ceil(implicitWidth), parent.width)
                                textElide: Text.ElideRight
                                objectName: "assign-" + modelData.key
                                visible: modelData.kind === "vacancy"
                                text: qsTr("Rolle zuweisen …")
                                implicitHeight: 26
                                onClicked: wp.assignRequested(modelData)
                            }
                            UpdateButton {
                                width: Math.min(Math.ceil(implicitWidth), parent.width)
                                textElide: Text.ElideRight
                                objectName: "end-" + modelData.key
                                visible: modelData.kind === "orphan"
                                role: "Primary"
                                text: qsTr("Beenden …")
                                implicitHeight: 26
                                onClicked: wp.endRequested(modelData.node, modelData.number)
                            }
                            // Nichts Endgültiges, darum ohne Rückfrage.
                            UpdateButton {
                                width: Math.min(Math.ceil(implicitWidth), parent.width)
                                textElide: Text.ElideRight
                                objectName: "retry-" + modelData.key
                                visible: modelData.kind === "book" && modelData.retry === true
                                role: "Primary"
                                text: qsTr("Erneut speichern")
                                implicitHeight: 26
                                onClicked: wp.decide(modelData.key, true, "")
                            }
                            UpdateButton {
                                width: Math.min(Math.ceil(implicitWidth), parent.width)
                                textElide: Text.ElideRight
                                objectName: "dismiss-" + modelData.key
                                visible: wp.isNotice(modelData)
                                text: qsTr("Verstanden")
                                implicitHeight: 26
                                onClicked: modelData.kind === "cleaned" ? wp.source.dismissCleaned(modelData.file) : wp.decide(modelData.key, true, "")
                            }
                            UpdateButton {
                                width: Math.min(Math.ceil(implicitWidth), parent.width)
                                textElide: Text.ElideRight
                                visible: !wp.isNotice(modelData)
                                objectName: "later"
                                role: "Quiet"
                                text: qsTr("Später")
                                implicitHeight: 26
                                onClicked: wp.later(modelData.key)
                            }
                        }
                    }
                }
            }

            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.border }
            Text { Layout.fillWidth: true; wrapMode: Text.Wrap; text: qsTr("Wartende Prüfungen"); color: Theme.textBright; font.pixelSize: 12; font.bold: true }
            Text {
                visible: wp.pendingReviews.length === 0
                Layout.fillWidth: true
                elide: Text.ElideRight
                text: qsTr("Keine.")
                color: Theme.muted
                font.pixelSize: 12
            }
            Repeater {
                model: KeyedListModel { keys: ["node", "number"]; items: wp.pendingReviews }
                delegate: ColumnLayout {
                    id: review
                    required property var modelData
                    readonly property string key: modelData.node + "#" + modelData.number
                    readonly property bool open: wp.openTasks[key] === true
                    readonly property bool keepsPlace: true   // ScrollKeeper
                    objectName: "pendingReview-" + key
                    Layout.fillWidth: true
                    spacing: 6
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 4
                        Caret {
                            objectName: "reviewCaret"
                            Layout.alignment: Qt.AlignTop
                            open: review.open
                            Accessible.name: qsTr("Prüfschritte von %1").arg(review.modelData.taskId)
                            onToggled: wp.openTasks = wp.flip(wp.openTasks, review.key)
                        }
                        Text {
                            Layout.fillWidth: true
                            text: review.modelData.taskId + " · " + review.modelData.text
                            textFormat: Text.PlainText
                            wrapMode: Text.Wrap
                            color: Theme.textBright
                            font.pixelSize: 12
                            TapHandler { onTapped: wp.openTasks = wp.flip(wp.openTasks, review.key) }
                        }
                    }
                    TaskChecks {
                        visible: review.open
                        Layout.fillWidth: true
                        Layout.leftMargin: 20
                        steps: review.open ? wp.checksOf(review.modelData.node, review.modelData.number) : []
                        opened: wp.openChecks[review.key] || ({})
                        onToggled: (gate) => {
                            const m = Object.assign({}, wp.openChecks)
                            m[review.key] = wp.flip(m[review.key] || {}, gate)
                            wp.openChecks = m
                        }
                    }
                }
            }

            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.border }
            Text { Layout.fillWidth: true; wrapMode: Text.Wrap; text: qsTr("Wartende Freigaben anderer"); color: Theme.textBright; font.pixelSize: 12; font.bold: true }
            Text {
                visible: wp.pendingOthers.length === 0
                Layout.fillWidth: true
                text: wp.topLabel.length > 0 ? qsTr("Keine. %1 hat nichts offen.").arg(wp.topLabel) : qsTr("Keine.")
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: Theme.muted
                font.pixelSize: 12
            }
            Repeater {
                model: KeyedListModel { keys: ["node", "number"]; items: wp.pendingOthers }
                delegate: Text {
                    required property var modelData
                    readonly property bool keepsPlace: true   // ScrollKeeper
                    Layout.fillWidth: true
                    text: modelData.taskId + " · " + modelData.text
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    color: Theme.textBright
                    font.pixelSize: 12
                }
            }
        }
    }
}
