pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QTmux

// Dialog „Projekteinstellungen“ (QTMUX-170): Prüfkette, Prüfprofile, Höchstzahl der Sitzungen und wer
// eine Auslieferung freigibt. Öffnen mit `openFor(projectId)`. Für ihn gibt es keinen Entwurf; er folgt
// den vorhandenen Rollen-Dialogen.
//
// 🔑 Was erlaubt ist und was eine Änderung für offene Aufträge heißt, sagt allein
// `ProjectSettingsSetup`. Der Dialog hält nur den Entwurf des Menschen, schickt das Geänderte bei jeder
// Eingabe an `planChange` und zeigt dessen Text über den Knöpfen, BEVOR gespeichert wird. Hat sich
// seither etwas geändert, lehnt `applyChange` ab; der Dialog zeigt Grund und neue Folgen und bleibt offen.
// 🔑 Ein Tor merkt sich sein Prüfprofil über eine Nummer (`pid`), nicht über den Namen: Beim
// Umbenennen gehen Tor und Profil so in EINER Änderung mit, auch wenn zwei Namen beim Tippen
// kurz gleich lauten.
AppDialog {
    id: dlg
    width: parent ? Math.min(480, parent.width - 16) : 480
    height: parent ? Math.min(implicitHeight, parent.height - 16) : implicitHeight
    standardButtons: Dialog.NoButton
    focusTarget: start

    required property ProjectSettingsSetup setup
    property string projectId: ""
    property var base: ({ ok: false, project: "", gates: [], profiles: [], findings: [], suggestion: {} })
    property string maxText: ""
    property string release: "next-higher"
    property int nextPid: 0
    property var change: ({})
    property var plan: null
    property string error: ""
    readonly property bool severe: plan !== null && plan.severe === true
    readonly property bool canApply: plan !== null && plan.ok === true && (!severe || severeCheck.checked)

    readonly property var releases: [
        { id: "next-higher", label: qsTr("die nächsthöhere Stelle") },
        { id: "human-only",  label: qsTr("nur Sie") }
    ]

    title: qsTr("Projekteinstellungen: %1").arg(base.project)

    ListModel { id: profileModel }   // {pid, name}
    ListModel { id: gateModel }      // {kind, pid, raw}; pid -1 = ohne Profil, -2 = Profil fehlt in der Liste (raw)

    function openFor(id) {
        const s = setup.settings(id)
        if (!s.ok) return s.error
        projectId = id
        base = s
        load()
        open()
        return ""
    }
    function load() {
        error = ""
        severeCheck.checked = false
        profileModel.clear()
        gateModel.clear()
        nextPid = 0
        for (const p of base.profiles) profileModel.append({ pid: nextPid++, name: p.name })
        setGates(base.gates)
        maxText = base.maxSessions > 0 ? String(base.maxSessions) : ""
        maxField.text = maxText
        release = base.release
        releaseBox.currentIndex = releases.findIndex(r => r.id === release)
        replan()
    }
    function setGates(gates) {
        gateModel.clear()
        for (const g of gates) {
            let pid = g.profile.length > 0 ? -2 : -1
            for (let i = 0; i < profileModel.count; ++i) if (profileModel.get(i).name === g.profile) pid = profileModel.get(i).pid
            gateModel.append({ kind: g.kind, pid: pid, raw: g.profile })
        }
    }
    function profileName(pid, raw) {
        for (let i = 0; i < profileModel.count; ++i) if (profileModel.get(i).pid === pid) return profileModel.get(i).name.trim()
        return pid === -2 ? raw : ""
    }
    function draftGates() {
        const out = []
        for (let i = 0; i < gateModel.count; ++i) {
            const g = gateModel.get(i)
            out.push({ kind: g.kind, profile: g.kind === "review" ? profileName(g.pid, g.raw) : "" })
        }
        return out
    }
    function draftProfiles() {
        const out = []
        for (let i = 0; i < profileModel.count; ++i) out.push(profileModel.get(i).name.trim())
        return out
    }
    // Nur das Geänderte; was gleich blieb, nennt die Änderung nicht.
    function replan() {
        const c = {}
        const gates = draftGates(), profiles = draftProfiles()
        const max = maxText.length > 0 ? parseInt(maxText) : 0
        if (JSON.stringify(gates) !== JSON.stringify(base.gates.map(g => ({ kind: g.kind, profile: g.profile })))) c.gates = gates
        if (JSON.stringify(profiles) !== JSON.stringify(base.profiles.map(p => p.name))) c.profiles = profiles
        if (max !== base.maxSessions) c.maxSessions = max
        if (release !== base.release) c.release = release
        change = c
        error = ""
        const p = Object.keys(c).length > 0 ? setup.planChange(projectId, c) : null
        // Ein anderer Entwurf: Die Bestätigung von eben gilt ihm nicht, auch bei gleichem Text.
        severeCheck.checked = false
        plan = p
        if (p && !p.ok) error = p.error
        profileChoices = choices()
        judgesRev = judgesRev < 1000000 ? judgesRev + 1 : 0
    }
    function apply() {
        if (!canApply || settling) return
        const r = setup.applyChange(projectId, change, plan.confirm, severeCheck.checked)
        if (r.ok) { close(); return }
        rebase(r.error)
    }
    // Abgelehnt, meist weil sich der Aufbau geändert hat: neu laden und den Entwurf daraufsetzen. Was
    // von außen geändert wurde, gilt; der Entwurf gibt es auf und sagt das. Sonst überschriebe der
    // nächste Klick eine Änderung, die der Mensch nie gesehen hat.
    function rebase(why) {
        const mine = change, was = base
        const now = setup.settings(projectId)
        settle()   // was jetzt dasteht, hat der Mensch noch nicht gesehen
        if (!now.ok) { plan = null; error = now.error; return }
        base = now
        const gates = b => JSON.stringify([b.gates.map(g => [g.kind, g.profile]), b.profiles.map(p => p.name)])
        const lost = []
        // Prüfkette und Prüfprofile hängen zusammen und gelten nur gemeinsam.
        const chainMoved = gates(was) !== gates(now)
        if (chainMoved && (mine.gates || mine.profiles)) lost.push(qsTr("Prüfkette und Prüfprofile"))
        if (was.maxSessions !== now.maxSessions && mine.maxSessions !== undefined) lost.push(qsTr("Höchstzahl"))
        if (was.release !== now.release && mine.release !== undefined) lost.push(qsTr("Auslieferung"))
        load()
        if (!chainMoved && (mine.gates || mine.profiles)) {
            if (mine.profiles) {
                profileModel.clear()
                for (const n of mine.profiles) profileModel.append({ pid: nextPid++, name: n })
            }
            setGates(mine.gates || now.gates)
        }
        if (was.maxSessions === now.maxSessions && mine.maxSessions !== undefined) maxField.text = maxText = mine.maxSessions > 0 ? String(mine.maxSessions) : ""
        if (was.release === now.release && mine.release !== undefined) {
            release = mine.release
            releaseBox.currentIndex = releases.findIndex(r => r.id === release)
        }
        replan()
        error = why + (lost.length > 0 ? " " + qsTr("Von anderer Stelle geändert und darum aus Ihrem Entwurf genommen: %1.").arg(lost.join(", ")) : "")
    }

    // Auswahl am Tor „Review“: ohne Profil, dann die Profile des Entwurfs.
    property var profileChoices: []
    function choices() {
        const out = [{ pid: -1, label: qsTr("ohne Prüfprofil") }]
        for (let i = 0; i < profileModel.count; ++i) {
            const p = profileModel.get(i)
            if (p.name.trim().length > 0) out.push({ pid: p.pid, label: p.name.trim() })
        }
        return out
    }
    // Prüfer an einem Tor, das es schon gibt; für ein neues sagt es der Text der Folgen.
    property int judgesRev: 0
    function judgesText(kind, profile) {
        const g = base.gates.find(x => x.kind === kind && x.profile === profile)
        return !g ? "" : g.judges === 0 ? qsTr("noch kein Prüfer") : g.judges === 1 ? qsTr("1 Prüfer") : qsTr("%1 Prüfer").arg(g.judges)
    }
    function removeProfile(row) {
        const p = profileModel.get(row)
        // Ein Tor, das es verlangt, bleibt ohne Profil stehen: jeder Reviewer darf dann urteilen.
        for (let i = 0; i < gateModel.count; ++i) if (gateModel.get(i).pid === p.pid) gateModel.setProperty(i, "pid", -1)
        profileModel.remove(row)
        replan()
    }

    // Regel der Familie: Enter löst den Knopf mit Fokusring aus, sonst den Hauptknopf; in einer offenen
    // Liste wählt es.
    // Auch aus einem Feld kommt Enter hier an, nie als `accepted` des Feldes: ein Weg, und gehalten zählt es einmal.
    // Die Auswahlliste schließt sich beim LOSLASSEN von Enter. Das Loslassen des Tastendrucks, der sie
    // geöffnet hat, zählt darum nicht.
    property bool openedByEnter: false
    function swallowRelease(e) {
        if (dlg.openedByEnter && (e.key === Qt.Key_Return || e.key === Qt.Key_Enter)) { dlg.openedByEnter = false; e.accepted = true }
    }
    readonly property bool listOpen: releaseBox.popup.visible || gateRows.openLists > 0
    ownEnter: true
    buttonArea: buttonRow
    enterWaits: dlg.listOpen
    onEnterPressed: {
        const f = body.Window.activeFocusItem
        // Eine zugeklappte Auswahlliste öffnet sich; darin wählt Enter dann.
        if (f && f.visualFocus === true && f.popup && typeof f.popup.open === "function") { dlg.openedByEnter = true; f.popup.open() }
        else if (f && f.visualFocus === true && f.checkable === false && typeof f.clicked === "function") f.clicked()
        else dlg.apply()
    }

    ColumnLayout {
        width: dlg.availableWidth
        height: parent ? parent.height : implicitHeight   // availableHeight zählt den Titel mit
        spacing: 12

        DialogBody {
            id: body
            objectName: "body"
            // In einem sehr niedrigen Fenster gehen Folgen, Häkchen und Knöpfe vor.
            Layout.minimumHeight: dlg.severe ? 0 : Math.min(implicitHeight, 28)
            spacing: 12

            // Was am heutigen Stand schon nicht stimmt.
            Repeater {
                model: dlg.base.findings
                delegate: Text {
                    required property string modelData
                    objectName: "settingsFinding"
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    text: modelData
                    color: Theme.warn
                    font.pixelSize: 12
                }
            }

            // --- Prüfkette ---
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6
                // `start`: Anfang für die Tastatur; von hier geht Tab von oben nach unten durch den Dialog.
                Text { id: start; focus: true; textFormat: Text.PlainText; text: qsTr("Prüfkette"); color: Theme.muted; font.pixelSize: 12 }
                Text {
                    objectName: "chainEmpty"
                    textFormat: Text.PlainText
                    visible: gateModel.count === 0
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    text: qsTr("Keine Prüfung: Ein Auftrag ist mit der Fertigmeldung freigegeben.")
                    color: Theme.textBright
                    font.pixelSize: 13
                }
                Repeater {
                    id: gateRows
                    property int openLists: 0
                    model: gateModel
                    delegate: RowLayout {
                        id: gate
                        objectName: "gateRow"
                        required property int index
                        required property string kind
                        required property int pid
                        required property string raw
                        readonly property bool review: kind === "review"
                        // Fehlt das Profil in der Liste, steht es trotzdem da, bis der Mensch wählt.
                        readonly property var options: pid === -2 ? dlg.profileChoices.concat([{ pid: -2, label: raw }]) : dlg.profileChoices
                        readonly property int optionIndex: Math.max(0, options.findIndex(c => c.pid === pid))
                        Layout.fillWidth: true
                        spacing: 6
                        Text {
                            textFormat: Text.PlainText
                            text: (gate.index + 1) + ". " + (gate.review ? qsTr("Review") : qsTr("Test"))
                            color: Theme.textBright
                            font.pixelSize: 13
                            Layout.preferredWidth: Math.max(72, Math.ceil(implicitWidth))
                        }
                        AppComboBox {
                            id: profileBox
                            objectName: "gateProfile"
                            visible: gate.review
                            Layout.fillWidth: true
                            Layout.preferredWidth: 60
                            implicitHeight: 28
                            textRole: "label"
                            model: gate.options
                            currentIndex: gate.optionIndex
                            // Ein neues Modell setzt die Wahl zurück und löst die Bindung.
                            onModelChanged: currentIndex = Qt.binding(() => gate.optionIndex)
                            Accessible.name: qsTr("Prüfprofil an Tor %1").arg(gate.index + 1)
                            Keys.onReleased: (e) => dlg.swallowRelease(e)
                            onActivated: (i) => { gateModel.setProperty(gate.index, "pid", gate.options[i].pid); dlg.replan() }
                            popup.onVisibleChanged: gateRows.openLists += popup.visible ? 1 : -1
                        }
                        Text {
                            objectName: "gateJudges"
                            textFormat: Text.PlainText
                            Layout.fillWidth: !gate.review
                            text: dlg.judgesRev >= 0 ? dlg.judgesText(gate.kind, gate.review ? dlg.profileName(gate.pid, gate.raw) : "") : ""
                            color: Theme.muted
                            font.pixelSize: 12
                            elide: Text.ElideRight
                        }
                        UpdateButton {
                            objectName: "gateUp"
                            role: "Quiet"; text: "↑"; implicitHeight: 28
                            enabled: gate.index > 0
                            Accessible.name: qsTr("Tor %1 nach vorn").arg(gate.index + 1)
                            onClicked: { gateModel.move(gate.index, gate.index - 1, 1); dlg.replan() }
                        }
                        UpdateButton {
                            objectName: "gateDown"
                            role: "Quiet"; text: "↓"; implicitHeight: 28
                            enabled: gate.index < gateModel.count - 1
                            Accessible.name: qsTr("Tor %1 nach hinten").arg(gate.index + 1)
                            onClicked: { gateModel.move(gate.index, gate.index + 1, 1); dlg.replan() }
                        }
                        UpdateButton {
                            objectName: "gateRemove"
                            role: "Quiet"; text: "×"; implicitHeight: 28
                            Accessible.name: qsTr("Tor %1 entfernen").arg(gate.index + 1)
                            onClicked: { gateModel.remove(gate.index); dlg.replan() }
                        }
                    }
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: 8
                    UpdateButton {
                        objectName: "suggestChain"
                        visible: gateModel.count === 0 && dlg.base.suggestion.label !== undefined
                        role: "Primary"
                        implicitHeight: 28
                        text: dlg.base.suggestion.label || ""
                        onClicked: { dlg.setGates(dlg.base.suggestion.change.gates); dlg.replan() }
                    }
                    UpdateButton {
                        objectName: "addTest"
                        implicitHeight: 28
                        text: qsTr("Test hinzufügen")
                        onClicked: { gateModel.append({ kind: "test", pid: -1, raw: "" }); dlg.replan() }
                    }
                    UpdateButton {
                        objectName: "addReview"
                        implicitHeight: 28
                        text: qsTr("Review hinzufügen")
                        onClicked: { gateModel.append({ kind: "review", pid: -1, raw: "" }); dlg.replan() }
                    }
                }
                Text {
                    objectName: "suggestHint"
                    textFormat: Text.PlainText
                    visible: gateModel.count === 0 && text.length > 0
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    text: dlg.base.suggestion.hint || ""
                    color: Theme.muted
                    font.pixelSize: 12
                }
            }

            // --- Prüfprofile ---
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6
                Text { textFormat: Text.PlainText; text: qsTr("Prüfprofile"); color: Theme.muted; font.pixelSize: 12 }
                Text {
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    text: qsTr("Ein Review mit Prüfprofil beurteilt nur ein Reviewer, der dieses Profil trägt.")
                    color: Theme.muted
                    font.pixelSize: 12
                }
                Repeater {
                    model: profileModel
                    delegate: RowLayout {
                        id: prof
                        required property int index
                        required property string name
                        Layout.fillWidth: true
                        spacing: 6
                        DialogField {
                            objectName: "profileName"
                            Layout.fillWidth: true
                            maximumLength: 120
                            Component.onCompleted: text = prof.name
                            placeholderText: qsTr("Name des Prüfprofils")
                            Accessible.name: qsTr("Prüfprofil %1").arg(prof.index + 1)
                            onTextEdited: { profileModel.setProperty(prof.index, "name", text); dlg.replan() }
                        }
                        UpdateButton {
                            objectName: "profileRemove"
                            role: "Quiet"; text: "×"; implicitHeight: 28
                            Accessible.name: qsTr("Prüfprofil %1 entfernen").arg(prof.index + 1)
                            onClicked: dlg.removeProfile(prof.index)
                        }
                    }
                }
                UpdateButton {
                    objectName: "addProfile"
                    implicitHeight: 28
                    text: qsTr("Prüfprofil hinzufügen")
                    onClicked: { profileModel.append({ pid: dlg.nextPid++, name: "" }); dlg.replan() }
                }
            }

            // --- Höchstzahl und Auslieferung ---
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                Text {
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    text: qsTr("Höchstzahl der Sitzungen (leer oder 0: keine Grenze)")
                    color: Theme.muted
                    font.pixelSize: 12
                }
                DialogField {
                    id: maxField
                    objectName: "maxSessions"
                    Layout.fillWidth: true
                    validator: RegularExpressionValidator { regularExpression: /\d{0,6}/ }
                    inputMethodHints: Qt.ImhDigitsOnly
                    Accessible.name: qsTr("Höchstzahl der Sitzungen (leer oder 0: keine Grenze)")
                    onTextEdited: { dlg.maxText = text; dlg.replan() }
                }
                Text {
                    objectName: "sessionsNow"
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    text: dlg.base.sessions === 1 ? qsTr("Heute: 1 Sitzung") : qsTr("Heute: %1 Sitzungen").arg(dlg.base.sessions || 0)
                    color: Theme.muted
                    font.pixelSize: 12
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                Text { textFormat: Text.PlainText; text: qsTr("Wer eine Auslieferung freigibt"); color: Theme.muted; font.pixelSize: 12 }
                AppComboBox {
                    id: releaseBox
                    objectName: "release"
                    Layout.fillWidth: true
                    implicitHeight: 28
                    textRole: "label"
                    model: dlg.releases
                    Keys.onReleased: (e) => dlg.swallowRelease(e)
                    Accessible.name: qsTr("Wer eine Auslieferung freigibt")
                    onActivated: (i) => { dlg.release = dlg.releases[i].id; dlg.replan() }
                }
            }
        }

        // Folgen und Fehler in eigener Fläche: Man sieht sie, bevor man speichert.
        DialogBody {
            objectName: "messages"
            messageArea: true
            visible: dlg.error.length > 0 || (dlg.plan !== null && dlg.plan.ok === true)
            Layout.minimumHeight: Math.min(implicitHeight, 28)
            spacing: 8
            Text {
                objectName: "planText"
                textFormat: Text.PlainText
                visible: dlg.plan !== null && dlg.plan.ok === true
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: dlg.plan ? dlg.plan.text || "" : ""
                color: dlg.severe ? Theme.danger : dlg.plan && dlg.plan.needsConfirm ? Theme.warn : Theme.textBright
                font.pixelSize: 13
            }
            Text {
                objectName: "settingsError"
                textFormat: Text.PlainText
                visible: dlg.error.length > 0
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: dlg.error
                color: Theme.danger
                font.pixelSize: 13
            }
        }
        // Etwas gilt danach ungeprüft als frei, oder Agenten geben frei: Das bestätigt der Mensch eigens.
        DialogCheck {
            id: severeCheck
            objectName: "severeCheck"
            enabled: !dlg.settling
            visible: dlg.severe
            checked: false
            wrap: true
            Layout.fillWidth: true
            text: qsTr("Ich habe die Folgen gelesen")
        }

        // Rechts angeschlagen, Hauptknopf zuletzt; passt die Reihe nicht, bricht sie um.
        Flow {
            id: buttonRow
            Layout.alignment: Qt.AlignRight
            Layout.topMargin: 4
            Layout.preferredWidth: Math.min(dlg.availableWidth, cancelButton.width + applyButton.width + spacing)
            spacing: 8
            UpdateButton {
                id: cancelButton
                objectName: "settingsCancel"
                text: qsTr("Abbrechen")
                singleHeight: 28
                wrapText: true
                width: Math.min(implicitWidth, dlg.availableWidth)
                onClicked: dlg.close()
            }
            UpdateButton {
                id: applyButton
                objectName: "settingsApply"
                role: "Primary"
                text: dlg.plan !== null && dlg.plan.needsConfirm === true ? qsTr("Trotzdem speichern") : qsTr("Speichern")
                singleHeight: 28
                wrapText: true
                width: Math.min(implicitWidth, dlg.availableWidth)
                enabled: dlg.canApply && !dlg.settling
                onClicked: dlg.apply()
            }
        }
    }
    onOpened: start.forceActiveFocus()
}
