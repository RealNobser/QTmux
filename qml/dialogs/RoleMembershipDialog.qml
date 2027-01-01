import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QTmux

// Dialog „Rolle und Zugehörigkeit“ (QTMUX-168, Stufe 3, Entwurf Tafel 5). Der Mensch setzt hier
// für EINE Sitzung, zu welchem Projekt oder welcher Familie sie gehört und welche Rolle sie hat.
//
// Was erlaubt ist, sagt allein `RoleOverview` (dieselbe Probe wie beim Ziehen): Gesperrte Rollen
// bleiben sichtbar und nennen den Grund, „Übernehmen“ ist dann gesperrt. Lehnt die Ablage doch ab
// (etwa weil sie nicht schreibbar ist), bleibt der Dialog offen und nennt den Grund.
//
// Öffnen mit einer Zeile: `roleDialog.openFor(uid)`; aus dem Ziehen vorbelegt mit
// `openFor(uid, art, knoten, rolle)`. Enter löst den Knopf mit Fokusring aus, sonst „Übernehmen“;
// Esc schließt.
AppDialog {
    id: dlg
    // Im schmalen Fenster schmaler (R9); alles darin füllt die Breite oder bricht um.
    width: parent ? Math.min(440, parent.width - 16) : 440
    height: parent ? Math.min(implicitHeight, parent.height - 16) : implicitHeight
    title: sessionLabel.length > 0 ? qsTr("Rolle und Zugehörigkeit · %1").arg(sessionLabel) : ""

    required property RoleOverview overview

    // Kann aus dem Verzeichnis der Sitzung ein Projekt werden: {name, dir}, sonst leer (in der App
    // RoleSetup.projectOfferFor). Gefragt wird einmal beim Öffnen, denn es liest von der Platte. Gibt es
    // eines, steht unter „Gehört zu“ zuletzt „Projekt aus „…“ anlegen …“: Diese Zeile ist keine Wahl,
    // sondern führt weiter; der Aufrufer schließt hier, zeigt „Projekt anlegen“ und kommt zurück.
    property var projectOffer: function(uid) { return ({}) }
    property var offer: ({})
    signal projectRequested(string uid, string dir)

    // Weg zu den Prüfprofilen und zurück: Der Aufrufer schließt hier, zeigt die Einstellungen des unter
    // „Gehört zu“ GEWÄHLTEN Projekts und ruft danach `resume()`. Übernommen ist unterwegs nichts.
    signal settingsRequested(string projectId)
    property bool leftByKeyboard: false
    property Item returnTo: null   // wo die Tastatur nach der Rückkehr steht
    function requestSettings() {
        leftByKeyboard = settingsButton.visualFocus
        settingsRequested(nodeId)
    }
    // Derselbe Stand wie beim Verlassen: Platz, Rolle, Profil und auch `loadedState`. So fällt eine Änderung,
    // die unterwegs jemand anderes machte, auf wie bei offenem Dialog; `openFor` nähme sie still hin. Die
    // Listen rechnet `recompute` beim Zeigen neu, ein weggefallenes Profil meldet `fitProfile`.
    function resume() {
        error = ""
        open()
        returnTo = profileBox.enabled ? profileBox : settingsButton.visible && settingsButton.enabled ? settingsButton : nodeBox
        returnTo.forceActiveFocus(leftByKeyboard ? Qt.TabFocusReason : Qt.OtherFocusReason)
    }

    property string sessionUid: ""
    property string sessionLabel: ""
    property string nodeKind: "none"
    property string nodeId: ""
    property string role: "none"
    property string reviewProfile: ""
    property string error: ""
    // Nachbesserung P4: Satz, wenn ein Prüfprofil am gewählten Knoten nicht gilt und darum
    // zurückgesetzt wurde. Was der Dialog zeigt, ist, was er schickt.
    property string profileNote: ""
    // Nachbesserung P5: Lief die Sitzung beim Öffnen und endet sie, während der Dialog offen
    // ist, sperrt er sich mit einem Satz (die Ablage hat die Zugehörigkeit dann schon entfernt).
    property bool openedRunning: false
    property bool sessionEnded: false
    // R8: Zugehörigkeit beim Öffnen. Ändert sie jemand anderes, während der Dialog offen ist
    // (ein Coordinator über MCP, ein Rollensatz), sperrt er sich und bietet „Neu laden“ an: Sonst
    // überschriebe „Übernehmen“ einen Stand, den der Mensch nie gesehen hat.
    property string loadedState: ""
    property bool changedOutside: false
    property string outsideText: ""
    function stateOf(s) { return JSON.stringify([s.nodeKind, s.nodeId, s.role, s.reviewProfile]) }
    // R11: Folgen für offene Aufträge, VOR dem Zuordnen genannt. `apply()` fragt noch einmal:
    // Kam inzwischen eine Folge dazu, steht sie erst da, bevor sie eintritt.
    property string consequences: ""
    // Verliert ein Prüfschritt seinen letzten Prüfer, braucht „Übernehmen“ ein Häkchen. Es gilt für genau diese Wahl
    // und diesen Satz; jede Änderung daran nimmt es zurück.
    property string blocked: ""
    readonly property string ackFor: JSON.stringify([sessionUid, nodeKind, nodeId, role, reviewProfile, blocked])
    onAckForChanged: ack.checked = false
    readonly property bool needsAck: blocked.length > 0 && canApply
    function currentBlocked() {
        return sessionUid.length > 0 && chosen !== null && chosen.allowed
               ? overview.stepsLeftWithoutChecker(sessionUid, nodeKind, nodeId, role, role === "reviewer" ? reviewProfile : "") : ""
    }
    // Aus dem Ziehen einer Kachel mit mehreren Panes: welche Sitzung umgehängt wird, welche bleiben.
    property string windowNote: ""
    function currentConsequences() {
        return sessionUid.length > 0 && chosen !== null && chosen.allowed
               ? overview.consequences(sessionUid, nodeKind, nodeId, role, role === "reviewer" ? reviewProfile : "") : ""
    }
    // Nachbesserung P10: Der gewählte Knoten steht nicht (mehr) im Aufbau.
    property bool orphaned: false
    // Es gibt weder Projekt noch Familie: Eine Rolle lässt sich nicht vergeben, der Dialog zeigt den Weg dahin.
    readonly property bool bare: !nodeChoices.some(c => c.kind === "project" || c.kind === "family")

    // Wegweiser nur an einem Platz, den es gibt.
    readonly property bool atProject: nodeKind === "project" && !orphaned
    readonly property bool atFamily: nodeKind === "family" && !orphaned

    // Nachbesserung P7: Die Listen des Dialogs (Rollen, Knoten, Profile, Rechte) werden nur
    // ersetzt, wenn sich ihr Inhalt ändert, jede für sich. Neu gefragt wird bei jeder Wahl im
    // Dialog und bei jeder Änderung an der Übersicht, solange er offen ist. Eine geänderte Liste
    // baut alle ihre Zeilen neu auf (die fokussierte Rolle verliert dann den Fokus).
    property var options: []
    property var nodeChoices: []
    property var profiles: [""]
    property var capabilityLines: []
    function keep(name, value) {
        if (JSON.stringify(dlg[name]) !== JSON.stringify(value)) dlg[name] = value
    }
    // Was erlaubt ist und was die Rolle darf, zählt als neuer Stand, wenn es sich von außen ändert. In
    // `shownState` stünde es falsch: Beides ändert sich auch mit jeder eigenen Wahl, und die sperrt nicht.
    // Darum fragt jedes Rechnen, gleich wodurch ausgelöst, nach dem Angebot für die zuletzt GEZEIGTE Wahl:
    // Lautet es anders als gezeigt, kam die Änderung von außen. Die Meldung der Übersicht allein genügte
    // nicht, sie kommt eine Runde der Ereignisschleife später als ein eigener Klick.
    // Der Name der vorgesetzten Sitzung zählt nicht, nur welche es ist: Ihr Programm ändert den Titel laufend.
    property var shownChoice: null
    property string shownOffer: ""
    function offerOf(c) {
        return JSON.stringify([overview.roleOptions(c.uid, c.kind, c.id), overview.reviewProfiles(c.kind, c.id),
                               overview.capabilityState(c.uid, c.kind, c.id, c.role)])
    }
    function watchOffer() {
        if (!visible || sessionUid.length === 0) { shownChoice = null; return }
        if (shownChoice !== null && shownChoice.uid === sessionUid && offerOf(shownChoice) !== shownOffer) settle()
        shownChoice = { uid: sessionUid, kind: nodeKind, id: nodeId, role: role }
        shownOffer = offerOf(shownChoice)
    }
    // Platz wählen: Art und Knoten zusammen. Einzeln gesetzt gälte dazwischen „Projekt ohne Kennung“, und
    // der Dialog rechnete seine Listen für einen Platz, den es nicht gibt.
    property bool placing: false
    function placeAt(kind, id) {
        placing = true
        nodeKind = kind
        nodeId = id
        if (kind === "none") role = "none"
        placing = false
        recompute()
    }
    function recompute() {
        if (placing) return
        const has = sessionUid.length > 0
        watchOffer()
        // Nachbesserung P10: Eine verwaiste Zugehörigkeit (der Knoten ist aus dem Aufbau
        // verschwunden) steht ehrlich als eigener Eintrag in der Liste, statt dass die Liste
        // „Kein Projekt“ zeigt und der Dialog alles sperrt. „Kein Projekt“ bleibt sofort wählbar.
        const choices = overview.nodeChoices()
        let found = nodeKind === "none"
        for (let i = 0; !found && i < choices.length; ++i)
            found = choices[i].kind === nodeKind && choices[i].id === nodeId
        orphaned = !found
        if (!found)
            choices.splice(1, 0, {kind: nodeKind, id: nodeId, orphan: true,
                                  label: nodeKind === "family"
                                         ? qsTr("Familie „%1“ (gibt es nicht mehr)").arg(nodeId)
                                         : qsTr("Projekt „%1“ (gibt es nicht mehr)").arg(nodeId)})
        if (has && offer.dir)
            choices.push({kind: "create", id: offer.dir, label: qsTr("Projekt aus „%1“ anlegen …").arg(offer.name)})
        keep("nodeChoices", choices)
        // Neue Rollenzeilen: Wer eben mit den Pfeiltasten wählte, bleibt bei den Rollen. Sonst ginge der Fokus
        // an „Gehört zu“, und der nächste Pfeil änderte das Projekt.
        const f = roleRows.Window.activeFocusItem
        const choosing = f && f.objectName.startsWith("role-") && holds(f)
        const before = options
        keep("options", has ? overview.roleOptions(sessionUid, nodeKind, nodeId) : [])
        if (choosing && options !== before)
            for (let r = 0; r < roleRows.count; ++r)
                if (roleRows.itemAt(r).selected) roleRows.itemAt(r).forceActiveFocus()
        keep("profiles", overview.reviewProfiles(nodeKind, nodeId))
        keep("capabilityLines", has ? overview.capabilities(sessionUid, nodeKind, nodeId, role) : [])
        consequences = currentConsequences()
        blocked = currentBlocked()
        if (visible && has) {
            // Nicht mehr zu finden ist immer beendet; „läuft nicht“ nur, wenn sie beim Öffnen lief.
            const s = overview.session(sessionUid)
            sessionEnded = !s || !s.uid || (openedRunning && !s.running)
        } else {
            sessionEnded = false
        }
        if (visible && has && !sessionEnded && loadedState.length > 0) {
            const now = overview.session(sessionUid)
            changedOutside = stateOf(now) !== loadedState
            if (changedOutside) {
                let place = ""
                for (let k = 0; k < choices.length; ++k)
                    if (choices[k].kind === now.nodeKind && (now.nodeKind === "none" || choices[k].id === now.nodeId)) place = choices[k].label
                outsideText = qsTr("Die Zugehörigkeit wurde inzwischen an anderer Stelle geändert. Jetzt gilt: %1.")
                                  .arg(place.length > 0 ? place + " · " + now.roleName : now.roleName)
            }
        } else {
            changedOutside = false
        }
    }
    onSessionUidChanged: recompute()
    onNodeKindChanged: recompute()
    onNodeIdChanged: recompute()
    onReviewProfileChanged: recompute()
    onRoleChanged: recompute()
    onVisibleChanged: recompute()
    onNodeChoicesChanged: nodeBox.currentIndex = nodeBox.indexFor(nodeKind, nodeId)
    Connections {
        target: dlg.overview
        function onChanged() { if (dlg.visible) dlg.recompute() }
    }
    readonly property var chosen: {
        for (let i = 0; i < options.length; ++i)
            if (options[i].role === role) return options[i]
        return null
    }
    readonly property bool canApply: chosen !== null && chosen.allowed && !sessionEnded && !changedOutside
    // Gilt das gemerkte Prüfprofil am gewählten Knoten nicht (anderes Projekt, Vorbelegung aus
    // dem Ziehen), wird es auf das erste gültige gesetzt, und ein Satz sagt es. Ohne diesen
    // Schritt zeigte die Auswahlliste das erste Profil, geschickt wurde aber das alte.
    function fitProfile() {
        const ps = profiles
        if (ps.indexOf(reviewProfile) >= 0) return
        const old = reviewProfile
        reviewProfile = ps.length > 0 ? ps[0] : ""
        if (old.length > 0)
            profileNote = qsTr("Das Prüfprofil „%1“ gibt es hier nicht. Es ist auf „%2“ zurückgesetzt.")
                              .arg(old).arg(reviewProfile.length > 0 ? reviewProfile : qsTr("ohne Prüfprofil"))
    }
    onProfilesChanged: fitProfile()


    function openFor(uid, presetKind, presetId, presetRole) {
        // Eine beim letzten Schließen noch offene Liste stünde sonst wieder da und verdeckte den Dialog.
        nodeBox.popup.close()
        profileBox.popup.close()
        const s = overview.session(uid)
        if (!s || !s.uid) return
        offer = projectOffer(uid)
        sessionUid = uid
        sessionLabel = s.label
        openedRunning = s.running === true
        sessionEnded = false
        changedOutside = false
        loadedState = stateOf(s)
        nodeKind = presetKind !== undefined && presetKind !== "" ? presetKind : s.nodeKind
        nodeId = presetKind !== undefined && presetKind !== "" ? (presetId || "") : s.nodeId
        role = presetRole !== undefined && presetRole !== "" ? presetRole : s.role
        // Ohne Knoten bleibt nur „ohne Rolle“.
        if (nodeKind === "none") role = "none"
        reviewProfile = s.reviewProfile
        profileNote = ""
        windowNote = ""
        ack.checked = false
        fitProfile()
        error = ""
        nodeBox.currentIndex = nodeBox.indexFor(nodeKind, nodeId)
        open()
    }
    // Aus den Projekteinstellungen: dazu das Prüfprofil, das der Schritt verlangt (leer = keines).
    function openForCheck(uid, projectId, presetRole, presetProfile) {
        openFor(uid, "project", projectId, presetRole)
        if (!visible || presetProfile === "") return
        reviewProfile = presetProfile
        fitProfile()
    }

    function apply() {
        if (!canApply || settling) return
        const now = currentConsequences()
        const stuck = currentBlocked()
        if (now !== consequences || stuck !== blocked) { consequences = now; blocked = stuck; return }
        if (needsAck && !ack.checked) return
        const why = overview.assign(sessionUid, nodeKind, nodeId, role,
                                    role === "reviewer" ? reviewProfile : "")
        if (why.length > 0) { error = why; settle(); return }
        loadedState = ""    // die eigene Änderung ist keine fremde
        close()
    }

    // Eigene Knöpfe (Hauptknopf rechts außen), darum keine Standardknöpfe. Enter wirkt nicht,
    // solange eine Auswahlliste offen ist (dort wählt Enter).
    standardButtons: Dialog.NoButton
    focusTarget: nodeBox
    // „Projekt aus … anlegen …“ trägt beim Schließen den Fokus und ist beim nächsten Öffnen womöglich fort;
    // dann verlöre das Fenster die Tastatur (siehe ProjectCreateDialog).
    forgetFocus: true
    // Folgen und Sperren zählen als Stand; die eigene Wahl steht im Dialog, wo man sie trifft.
    shownState: JSON.stringify([sessionUid, loadedState, consequences, blocked, sessionEnded, changedOutside, outsideText])
    ownEnter: true
    buttonArea: buttonRow
    enterWaits: nodeBox.popup.visible || profileBox.popup.visible
    // Nachbesserung P10, Regel der Familie: Enter löst nie etwas anderes aus als das sichtbar
    // Hervorgehobene. Trägt ein Knopf den Fokusring, löst Enter DIESEN aus (auch
    // „Abbrechen“); sonst den Hauptknopf. Abweichung vom Entwurf, der Enter immer an
    // „Übernehmen“ gab.
    onEnterPressed: {
        if (cancelButton.visualFocus) dlg.close()
        else if (reloadButton.visualFocus) dlg.openFor(dlg.sessionUid)
        else if (settingsButton.visualFocus) dlg.requestSettings()
        else if (dlg.bare && !bareCreate.visible) dlg.close()
        else if (dlg.bare) { if (bareCreate.enabled) bareCreate.clicked() }
        else dlg.apply()
    }

    // 🔑 Klartext überall, wo Fremdes steht: Sitzungstitel setzt das laufende Programm per OSC,
    // und ein Label mit AutoText deutete „<img src=…>“ als Rich Text (lädt die Quelle).
    header: Label {
        objectName: "titleLabel"
        text: dlg.title
        textFormat: Text.PlainText
        color: Theme.textBright
        font.pixelSize: 15
        font.bold: true
        elide: Label.ElideRight
        padding: 20
        bottomPadding: 6
    }

    // Jede Beschriftung füllt die Breite und bricht um: Eine Zeile, die ihre Textbreite verlangt,
    // schiebt sonst die ganze Spalte aus einem schmalen Dialog.
    // Ist der Dialog höher als das Fenster (niedriges Fenster, große Schrift), rollen Inhalt und
    // Meldungen je für sich; die Knöpfe bleiben immer im Bild.
    ColumnLayout {
        id: parts
        width: dlg.availableWidth
        height: parent ? parent.height : implicitHeight   // availableHeight zählt den Titel mit
        // Bricht die Knopfreihe um (große Schrift, lange Übersetzung), geben die Teile darüber Platz her.
        readonly property bool tight: buttonRow.height > 28
        spacing: tight ? 6 : 14

        // Inhalt rollt, die Knopfzeile darunter bleibt stehen.
        DialogBody {
            id: content
            objectName: "body"
            // Die Meldung zum weggefallenen Profil kommt erst nach dem Fokus ins Bild und schöbe ihn hinaus.
            onImplicitHeightChanged: if (dlg.returnTo && dlg.returnTo.activeFocus) Qt.callLater(content.reveal, dlg.returnTo)
            Layout.minimumHeight: Math.min(implicitHeight, parts.tight ? 16 : 28)
            spacing: 14

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                Label { text: qsTr("Gehört zu"); Layout.fillWidth: true; wrapMode: Text.WordWrap; color: Theme.muted; font.pixelSize: 12 }
                AppComboBox {
                    id: nodeBox
                    objectName: "nodeBox"
                    Layout.fillWidth: true
                    implicitHeight: 28
                    textRole: "label"
                    model: dlg.nodeChoices
                    function indexFor(kind, id) {
                        // Aus der Liste des Dialogs, nicht aus `model`: Beim Aufbau meldet sich die
                        // Liste, bevor die Auswahlbox ihr Modell hat.
                        const m = dlg.nodeChoices
                        for (let i = 0; i < m.length; ++i)
                            if (m[i].kind === kind && (kind === "none" || m[i].id === id)) return i
                        return 0
                    }
                    onActivated: (i) => {
                        const c = dlg.nodeChoices[i]
                        if (c.kind === "create") {
                            // Nur aus der offenen Liste: Pfeiltasten am geschlossenen Feld schalten durch
                            // und dürfen keinen Dialog öffnen.
                            const chosenInList = popup.visible
                            currentIndex = indexFor(dlg.nodeKind, dlg.nodeId)
                            if (chosenInList) dlg.projectRequested(dlg.sessionUid, dlg.offer.dir)
                            return
                        }
                        dlg.placeAt(c.kind, c.id)
                        dlg.error = ""
                    }
                    Accessible.name: qsTr("Gehört zu")
                }
                Label {
                    objectName: "orphanNote"
                    visible: dlg.orphaned
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    textFormat: Text.PlainText
                    color: Theme.warn
                    font.pixelSize: 12
                    text: dlg.nodeKind === "family"
                          ? qsTr("Diese Familie gibt es nicht mehr. Wählen Sie „Kein Projekt“ oder einen anderen Platz.")
                          : qsTr("Dieses Projekt gibt es nicht mehr. Wählen Sie „Kein Projekt“ oder einen anderen Platz.")
                }
            }

            ColumnLayout {
                objectName: "bareBox"
                visible: dlg.bare
                Layout.fillWidth: true
                spacing: 8
                Label {
                    objectName: "bareNote"
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    textFormat: Text.PlainText
                    color: Theme.textBright
                    font.pixelSize: 12
                    text: dlg.offer.dir
                          ? qsTr("Noch gibt es kein Projekt. Eine Rolle hat eine Sitzung immer in einem Projekt oder einer Familie.")
                          : qsTr("Noch gibt es kein Projekt. Eine Rolle hat eine Sitzung immer in einem Projekt oder einer Familie. Aus dem Verzeichnis dieser Sitzung wird keines; legen Sie eines mit Ansicht › „Projekt anlegen …“ an.")
                }
                UpdateButton {
                    id: bareCreate
                    objectName: "bareCreate"
                    visible: dlg.offer.dir !== undefined
                    Layout.maximumWidth: parent.width
                    role: "Primary"
                    singleHeight: 28
                    wrapText: true
                    enabled: !dlg.settling
                    text: qsTr("Projekt aus „%1“ anlegen …").arg(dlg.offer.name || "")
                    onClicked: dlg.projectRequested(dlg.sessionUid, dlg.offer.dir)
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                visible: !dlg.bare
                spacing: 5
                Label { text: qsTr("Rolle"); Layout.fillWidth: true; wrapMode: Text.WordWrap; color: Theme.muted; font.pixelSize: 12 }
                Repeater {
                    id: roleRows
                    model: dlg.options
                    delegate: Item {
                        id: row
                        required property var modelData
                        required property int index
                        readonly property bool selected: dlg.role === modelData.role
                        objectName: "role-" + modelData.role
                        Layout.fillWidth: true
                        implicitHeight: 22
                        opacity: modelData.allowed ? 1.0 : 0.55
                        activeFocusOnTab: modelData.allowed
                        Accessible.role: Accessible.RadioButton
                        Accessible.name: modelData.name
                        Accessible.description: modelData.reason
                        Accessible.checked: selected
                        function choose() {
                            if (!modelData.allowed) return
                            dlg.role = modelData.role
                            dlg.error = ""
                        }
                        Keys.onSpacePressed: choose()
                        Keys.onDownPressed: {
                            for (let i = index + 1; i < roleRows.count; ++i)
                                if (roleRows.itemAt(i).modelData.allowed) { roleRows.itemAt(i).forceActiveFocus(); roleRows.itemAt(i).choose(); return }
                        }
                        Keys.onUpPressed: {
                            for (let i = index - 1; i >= 0; --i)
                                if (roleRows.itemAt(i).modelData.allowed) { roleRows.itemAt(i).forceActiveFocus(); roleRows.itemAt(i).choose(); return }
                        }
                        MouseArea {
                            anchors.fill: parent
                            enabled: row.modelData.allowed
                            cursorShape: row.modelData.allowed ? Qt.PointingHandCursor : Qt.ArrowCursor
                            onClicked: { row.forceActiveFocus(); row.choose() }
                        }
                        RowLayout {
                            anchors.fill: parent
                            spacing: 8
                            Rectangle {   // Optionsknopf
                                implicitWidth: 14; implicitHeight: 14; radius: 7
                                color: "transparent"
                                border.width: 1
                                border.color: row.selected ? Theme.accent : (row.activeFocus ? Theme.accent : Theme.border)
                                Rectangle {
                                    anchors.centerIn: parent
                                    width: 8; height: 8; radius: 4
                                    color: Theme.accent
                                    visible: row.selected
                                }
                            }
                            Item {
                                implicitWidth: 10; implicitHeight: 10
                                RoleGlyph { role: row.modelData.role; size: 10 }
                            }
                            Label {
                                text: row.modelData.name
                                textFormat: Text.PlainText
                                // Der Name geht vor; gekürzt wird zuerst der Grund daneben.
                                Layout.minimumWidth: Math.min(Math.ceil(implicitWidth), row.width - 48)
                                Layout.maximumWidth: Layout.minimumWidth
                                elide: Label.ElideRight
                                color: Theme.textBright
                                font.pixelSize: 13
                            }
                            Label {
                                Layout.fillWidth: true
                                text: row.modelData.reason
                                textFormat: Text.PlainText
                                color: Theme.muted
                                font.pixelSize: 12
                                elide: Label.ElideRight
                            }
                        }
                    }
                }
                // An einem Projekt ist der Meta-Coordinator immer gesperrt („nur an einer Familie“). Ist an einer
                // Familie die Stelle schon besetzt, sagt es der Grund in der Zeile selbst.
                Label {
                    objectName: "familyHint"
                    visible: dlg.atProject
                    Layout.fillWidth: true
                    Layout.topMargin: 2
                    wrapMode: Text.WordWrap
                    textFormat: Text.PlainText
                    color: Theme.muted
                    font.pixelSize: 12
                    text: dlg.nodeChoices.some(c => c.kind === "family")
                          ? qsTr("Meta-Coordinator: Wählen Sie dafür oben unter „Gehört zu“ eine Familie.")
                          : qsTr("Meta-Coordinator: Dafür braucht es eine Familie. Sie legen sie mit Ansicht › „Familie anlegen …“ an.")
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                visible: !dlg.bare
                opacity: dlg.role === "reviewer" ? 1.0 : 0.5
                Label { text: qsTr("Prüfprofil (nur für Reviewer)"); Layout.fillWidth: true; wrapMode: Text.WordWrap; color: Theme.muted; font.pixelSize: 12 }
                AppComboBox {
                    id: profileBox
                    objectName: "profileBox"
                    Layout.fillWidth: true
                    implicitHeight: 28
                    enabled: dlg.role === "reviewer" && dlg.profiles.length > 1
                    model: dlg.profiles.map(p => p.length > 0 ? p : qsTr("ohne Prüfprofil"))
                    currentIndex: Math.max(0, dlg.profiles.indexOf(dlg.reviewProfile))
                    onActivated: (i) => { dlg.reviewProfile = dlg.profiles[i]; dlg.profileNote = "" }
                    Accessible.name: qsTr("Prüfprofil (nur für Reviewer)")
                }
                Label {
                    objectName: "profileNote"
                    Layout.fillWidth: true
                    visible: dlg.profileNote.length > 0 && dlg.role === "reviewer"
                    text: dlg.profileNote
                    textFormat: Text.PlainText
                    color: Theme.warn
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                }
                // Woher die Profile kommen. Am Projekt führt der Knopf hin; an einer Familie gelten die Profile
                // aller ihrer Projekte (`RoleOverview::reviewProfiles`), da gibt es kein einzelnes Ziel.
                GridLayout {
                    objectName: "profileGuide"
                    visible: dlg.role === "reviewer" && (dlg.atProject || dlg.atFamily)
                    Layout.fillWidth: true
                    Layout.topMargin: 2
                    // Gegen die Breite des Dialogs: Die eigene wüchse mit einem zu breiten Knopf mit.
                    columns: settingsButton.visible && dlg.availableWidth >= settingsButton.implicitWidth + columnSpacing + 160 ? 2 : 1
                    columnSpacing: 10
                    rowSpacing: 6
                    Label {
                        objectName: "profileHint"
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        textFormat: Text.PlainText
                        color: Theme.muted
                        font.pixelSize: 12
                        text: dlg.atFamily
                              ? qsTr("Zur Wahl stehen die Prüfprofile aller Projekte dieser Familie. Sie legen sie am einzelnen Projekt an: Rechtsklick auf das Projekt › „Projekteinstellungen …“.")
                              : qsTr("Prüfprofile legen Sie in den Projekteinstellungen an.")
                    }
                    UpdateButton {
                        id: settingsButton
                        objectName: "settingsButton"
                        visible: dlg.atProject
                        enabled: !dlg.sessionEnded
                        Layout.maximumWidth: dlg.availableWidth
                        singleHeight: 28
                        wrapText: true
                        text: qsTr("Projekteinstellungen …")
                        onClicked: dlg.requestSettings()
                    }
                }
            }

            Rectangle {
                visible: !dlg.bare
                Layout.fillWidth: true
                implicitHeight: capCol.implicitHeight + 20
                radius: 8
                color: Theme.bgSidebar
                border.color: Theme.border
                border.width: 1
                ColumnLayout {
                    id: capCol
                    objectName: "capabilities"
                    anchors.fill: parent
                    anchors.margins: 10
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    spacing: 4
                    Label {
                        textFormat: Text.PlainText
                        text: dlg.role === "none" ? qsTr("Was eine Sitzung ohne Rolle darf")
                                                  : qsTr("Was ein %1 darf").arg(dlg.chosen ? dlg.chosen.name : "")
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        color: Theme.textBright
                        font.pixelSize: 12
                        font.bold: true
                    }
                    Repeater {
                        model: dlg.capabilityLines
                        delegate: Label {
                            required property string modelData
                            required property int index
                            objectName: "capLine"
                            textFormat: Text.PlainText
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            text: modelData
                            // Zuerst der Satz des Entwurfs, darunter die aus der Rechte-Regel
                            // abgeleiteten Zeilen, kleiner.
                            color: index === 0 ? Theme.textBright : Theme.muted
                            font.pixelSize: index === 0 ? 13 : 12
                        }
                    }
                }
            }

            Label {
                objectName: "windowNoteLabel"
                Layout.fillWidth: true
                visible: dlg.windowNote.length > 0
                text: dlg.windowNote
                textFormat: Text.PlainText
                color: Theme.textDim
                wrapMode: Text.WordWrap
            }
        }

        // Eigene Fläche statt im rollenden Teil: Die Folgen sieht man, bevor man übernimmt.
        DialogBody {
            objectName: "messages"
            messageArea: true
            visible: (dlg.consequences.length > 0 && dlg.canApply) || dlg.needsAck || dlg.sessionEnded || dlg.changedOutside || dlg.error.length > 0
            Layout.minimumHeight: Math.min(implicitHeight, parts.tight ? 16 : 28)
            spacing: 14
            Label {
                objectName: "consequencesLabel"
                Layout.fillWidth: true
                visible: dlg.consequences.length > 0 && dlg.canApply
                text: dlg.consequences
                textFormat: Text.PlainText
                color: Theme.warn
                wrapMode: Text.WordWrap
            }
            Label {
                objectName: "blockedLabel"
                Layout.fillWidth: true
                visible: dlg.needsAck
                text: dlg.blocked
                textFormat: Text.PlainText
                color: Theme.danger
                wrapMode: Text.WordWrap
            }
            Label {
                objectName: "endedLabel"
                Layout.fillWidth: true
                visible: dlg.sessionEnded
                text: qsTr("Die Sitzung ist beendet. Hier wird nichts mehr geändert.")
                textFormat: Text.PlainText
                color: Theme.danger
                wrapMode: Text.WordWrap
            }
            Label {
                objectName: "outsideLabel"
                Layout.fillWidth: true
                visible: dlg.changedOutside
                text: dlg.outsideText
                textFormat: Text.PlainText
                color: Theme.warn
                wrapMode: Text.WordWrap
            }
            Label {
                objectName: "errorLabel"
                Layout.fillWidth: true
                visible: dlg.error.length > 0
                text: dlg.error
                textFormat: Text.PlainText
                color: Theme.danger
                wrapMode: Text.WordWrap
            }
        }

        // Nicht im rollenden Teil: Es sperrt den Knopf darunter und muss darum immer zu sehen sein.
        DialogCheck {
            id: ack
            objectName: "blockedCheck"
            Layout.fillWidth: true
            visible: dlg.needsAck
            checked: false
            wrap: true
            text: qsTr("Ich habe die Folgen gelesen")
        }
        // Rechts angeschlagen, Hauptknopf zuletzt; passt die Reihe nicht, bricht sie um.
        Flow {
            id: buttonRow
            Layout.alignment: Qt.AlignRight
            Layout.topMargin: 4
            Layout.preferredWidth: Math.min(dlg.availableWidth, (applyButton.visible ? applyButton.width + spacing : 0) + cancelButton.width
                                                                + (reloadButton.visible ? reloadButton.width + spacing : 0))
            spacing: 8
            UpdateButton {
                id: reloadButton
                objectName: "reloadButton"
                visible: dlg.changedOutside
                text: qsTr("Neu laden")
                singleHeight: 28
                wrapText: true
                width: Math.min(implicitWidth, dlg.availableWidth)
                onClicked: dlg.openFor(dlg.sessionUid)
            }
            UpdateButton {
                id: cancelButton
                objectName: "cancelButton"
                text: qsTr("Abbrechen")
                singleHeight: 28
                wrapText: true
                width: Math.min(implicitWidth, dlg.availableWidth)
                onClicked: dlg.close()
            }
            UpdateButton {
                id: applyButton
                objectName: "applyButton"
                visible: !dlg.bare   // es gibt nichts zu übernehmen; Hauptknopf ist „Projekt aus … anlegen …“
                role: "Primary"
                text: qsTr("Übernehmen")
                singleHeight: 28
                wrapText: true
                width: Math.min(implicitWidth, dlg.availableWidth)
                enabled: dlg.canApply && !dlg.settling && (!dlg.needsAck || ack.checked)
                onClicked: dlg.apply()
            }
        }
    }
}
