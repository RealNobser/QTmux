pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QTmux

// Dialog „Projekteinstellungen“ (QTMUX-187, Entwurf `docs/design/projekteinstellungen/`): links der Weg eines
// Auftrags, rechts die gewählte Stelle, vor dem Speichern bei Bedarf die Seite mit den Folgen.
// Öffnen mit `openFor(projectId)`, aus dem Rollen-Dialog mit `openAt(projectId, "@profiles")`.
//
// 🔑 Der Entwurf des Menschen liegt in `ProjectDraft`; was erlaubt ist und was er für offene Aufträge heißt, sagt
// allein der Kern (`ProjectSettingsDraft`). Der Dialog fragt ihn nach jeder Eingabe und zeigt die Antwort, BEVOR
// gespeichert wird. Hat sich seither etwas geändert, lehnt `save` ab; dann stehen die neuen Folgen da und das
// Häkchen ist fort.
AppDialog {
    id: dlg
    width: parent ? Math.min(760, parent.width - 16) : 760
    height: parent ? Math.min(600, parent.height - 16) : 600
    standardButtons: Dialog.NoButton
    padding: 1                  // die Flächen reichen bis an den Rand des Dialogs, nicht darüber
    focusTarget: path
    forgetFocus: true           // sonst bleibt das Fenster ohne Fokus, wenn „Verwerfen“ nach dem Rollen-Dialog schließt (gemessen)

    required property ProjectSettingsDraft core
    property var overview: null             // RoleOverview: Titel und Nummern der Sitzungen
    property string monoFamily: "monospace"
    // „Sitzung zum Tester machen …“. Fehlt, wenn der Mensch schon aus „Rolle und Zugehörigkeit“ kommt: Der Weg
    // dorthin überschriebe deren Stand.
    property bool roleOffered: true
    signal roleRequested(string uid, string role, string profile)
    property bool away: false               // geschlossen, um von dort zurückzukehren; der Entwurf bleibt

    property string projectId: ""
    property string projectName: ""
    property ProjectDraft draft: ProjectDraft {}
    property string place: "@empty"         // Kennung eines Schritts, @empty, @release, @profiles, @max
    property bool planning: false           // Seite „Folgen“
    onPlanningChanged: ack.checked = false  // jeder Weg dorthin beginnt ohne Häkchen
    property bool asking: false             // „Änderungen verwerfen?“
    onAskingChanged: ack.checked = false    // auch wer von dort auf die Folgenseite zurückkommt
    property bool creating: false           // Kasten „Neues Prüfprofil“
    property bool details: false            // einspaltig: Einzelheiten statt Liste
    property var plan: ({ ok: false, error: "" })
    property string failure: ""             // das letzte Speichern ist gescheitert: der Grund, bis zur nächsten Eingabe
    property var moved: null                // Kasten „Nicht gespeichert“: was der Entwurf verloren hat
    // Eigene Texte, die jemand anderes überholt hat: {what, name, text, copied}, das Jüngste zuerst. Sie bleiben, bis
    // der Dialog schließt, auch über mehrere solche Fälle.
    property ListModel rescued: ListModel {}
    property int uncopied: 0
    // Was im Kasten „Neues Prüfprofil“ steht und an welchem Schritt. Es überdauert den Wechsel der Stelle und Esc;
    // fort ist es erst mit „Anlegen“, „Abbrechen“ im Kasten oder dem Schritt selbst.
    property string newName: ""
    property string newAbout: ""
    property string newFor: ""
    readonly property bool typedProfile: {
        const s = draft.rev >= 0 && (newName + newAbout).trim().length > 0 ? draft.step(newFor) : null
        return s !== null && !s.gone && s.kind === "review"
    }
    property bool saved: false              // gespeichert, aber wegen eines ungesicherten Textes noch offen
    // Etwas, das mit dem Dialog verloren ginge.
    readonly property bool unsaved: draft.dirty || uncopied > 0 || typedProfile
    property int generation: 0              // zählt neu geladene Entwürfe; die Seiten lesen dann neu
    property bool busy: false
    signal creatingEnded()

    title: dlg.fill(qsTr("Projekteinstellungen · %1"), [dlg.projectName])

    // Der gespeicherte Stand von jetzt, für Prüfer und Zahl der Sitzungen.
    readonly property var now: dlg.projectId.length > 0 && dlg.core.revision >= 0 ? dlg.core.load(dlg.projectId) : ({ ok: false })
    // Wer mit dem Entwurf prüfen könnte und wer welches Prüfprofil trägt: vor dem Speichern dasselbe wie danach.
    readonly property var staff: dlg.now.ok === true && draft.rev >= 0 ? dlg.core.staff(dlg.projectId, draft.draft()) : ({ ok: false })
    readonly property var kinds: [{ id: "test", label: qsTr("Test"), role: "tester" }, { id: "review", label: qsTr("Review"), role: "reviewer" }]
    readonly property bool twoColumns: dlg.width >= 640
    readonly property int most: draft.maxText.length > 0 ? parseInt(draft.maxText, 10) : 0
    readonly property bool overLimit: most > 0 && (now.sessions || 0) > most
    readonly property var strayReviewers: draft.rev >= 0 ? (now.strayProfiles || []).filter(p => p.reviewers.length > 0
        && !draft.liveProfiles().some(q => q.name.trim() === p.name)) : []

    // --- öffnen, neu rechnen -------------------------------------------------------------
    function openFor(id) { return openAt(id, "") }
    function openAt(id, at) {
        const s = core.load(id)
        if (!s.ok) return problemText(s)
        busy = true
        projectId = id
        projectName = s.project
        draft.load(s)
        busy = false
        planning = asking = creating = away = false
        moved = null
        failure = ""
        rescued.clear()
        uncopied = 0
        saved = false
        newName = newAbout = newFor = ""
        details = at.length > 0
        place = at.length > 0 ? at : firstPlace()
        path.cursor = place === "@empty" ? "@add" : place
        ++generation
        replan()
        open()
        return ""
    }
    // Zurück aus „Rolle und Zugehörigkeit“: derselbe Entwurf, nur neu gerechnet.
    function resume() {
        away = false
        replan()
        open()
    }
    function firstPlace() { const s = draft.liveSteps(); return s.length > 0 ? s[0].sid : "@empty" }
    function replan() {
        if (busy || projectId.length === 0) return
        plan = core.plan(projectId, draft.draft())
        ack.checked = false         // galt den Folgen von eben
    }
    Connections {
        target: dlg.draft
        function onChanged() { if (!dlg.busy) { dlg.forgetMoved(); dlg.failure = ""; dlg.replan() } }
    }
    Connections {
        target: dlg.core
        // Auf der Folgenseite bleibt stehen, was der Mensch gerade liest; `save` lehnt dann ab und sagt warum.
        function onChanged() { if (dlg.visible && !dlg.planning) dlg.replan() }
    }

    // --- Auskünfte für die Seiten ------------------------------------------------------------
    // Namen kommen vom Menschen: alles in EINEM Durchgang, sonst nähme ein „%2“ darin den nächsten Wert an sich.
    function fill(text, values) { return text.replace(/%(\d)/g, (m, n) => values[n - 1] !== undefined ? String(values[n - 1]) : m) }
    function quoted(names) { return names.map(n => fill(qsTr("„%1“"), [n])).join(", ") }
    function person(uid) {
        const s = overview && overview.revision >= 0 ? overview.session(uid) : null
        return s && s.uid ? { uid: uid, title: s.title, id: s.id, label: s.id >= 0 ? s.title + " #" + s.id : s.title }
                          : { uid: uid, title: qsTr("Sitzung läuft nicht"), id: -1, label: qsTr("Sitzung läuft nicht") }
    }
    // Sitzungen, die nicht laufen, haben keine Nummer; sie stehen als Zahl am Ende.
    function listed(persons, most, name) {
        const here = persons.filter(p => p.id >= 0), gone = persons.length - here.length
        const out = here.slice(0, most).map(name)
        const more = here.length > most ? " +" + (here.length - most) : ""
        if (gone > 0) out.push(gone === 1 ? qsTr("1 läuft nicht") : qsTr("%1 laufen nicht").arg(gone))
        return out.length > 0 && more.length > 0 ? out.slice(0, most).join(", ") + more + (gone > 0 ? ", " + out[out.length - 1] : "") : out.join(", ")
    }
    function people(uids) { return listed((uids || []).map(person), 1000, p => p.label) }
    function checkersOf(step) {
        if (!step || step.gone || now.ok !== true) return []
        const all = ((staff.steps || {})[step.sid] || []).map(c => Object.assign({ role: c.role, family: c.family === true }, person(c.uid)))
        return running(all).concat(all.filter(p => p.id < 0))
    }
    // Nur wer läuft, prüft heute. Wer nicht läuft, darf es, sobald er läuft; bis dahin gilt der Schritt als unbesetzt.
    function running(persons) { return persons.filter(p => p.id >= 0) }
    function shortPeople(kind, list) {
        return (kind === "test" ? qsTr("Tester") : qsTr("Reviewer")) + " " + listed(list, 3, p => "#" + p.id)
    }
    function idleSessions() { return overview ? overview.sessionsWithoutRole(projectId).map(s => person(s.uid)) : [] }
    function profileLabel(id) {
        if (id.startsWith("missing:")) return id.slice(8)
        const p = draft.profile(id)
        return p ? p.name.trim() : ""
    }
    function storedProfileName(id) {
        const p = (now.profiles || []).find(x => x.id === id)
        return p ? p.name : id.startsWith("missing:") ? id.slice(8) : ""
    }
    function reviewersOf(id) { return (staff.profiles || {})[id] || [] }
    // Wer den Namen trägt, wenn das Prüfprofil geht: Ein umbenanntes geht unter dem alten, denn bis zum Speichern ist
    // niemand umgezogen.
    function leftWith(id) { const p = (now.profiles || []).find(x => x.id === id); return p ? p.reviewers : reviewersOf(id) }
    function profileOptions(wanted) {
        const none = qsTr("Noch ohne Beschreibung.")
        const out = [{ id: "", title: qsTr("Jeder Reviewer"), sub: qsTr("Der Schritt verlangt kein Prüfprofil.") }]
        for (const p of draft.liveProfiles())
            out.push({ id: p.sid, title: fill(qsTr("Nur Reviewer mit Prüfprofil „%1“"), [p.name.trim()]), sub: p.description.trim() || none })
        // Gibt es das verlangte nicht, steht es trotzdem da, bis der Mensch wählt.
        if (wanted.startsWith("missing:")) out.push({ id: wanted, title: fill(qsTr("Nur Reviewer mit Prüfprofil „%1“"), [profileLabel(wanted)]), sub: "" })
        out.push({ id: "+", title: qsTr("Neues Prüfprofil …"), sub: "" })
        return out
    }
    function errorAt(where, id, field) {
        const e = (plan.errors || []).find(x => x.place === where && (where === "maxSessions" || (x.id === id && x.field === field)))
        if (!e) return ""
        switch (e.kind) {
        case "name-empty": return qsTr("Bitte einen Namen eingeben.")
        case "name-too-long": return qsTr("Dieser Name ist zu lang.")
        case "name-duplicate": return where === "step" ? qsTr("Diesen Namen trägt schon Prüfschritt %1.").arg(e.other) : qsTr("Dieses Prüfprofil gibt es schon.")
        case "text-too-long": return qsTr("Dieser Text ist zu lang.")
        case "bad-characters": return qsTr("Darin steht ein Zeichen, das hier nicht erlaubt ist.")
        case "out-of-range": return qsTr("Höchstens %1.").arg(draft.limits.maxSessions || 0)
        }
        return qsTr("Diese Angabe geht hier nicht.")
    }
    function problemText(answer) {
        switch (answer.error) {
        case "project-gone": return qsTr("Dieses Projekt gibt es nicht mehr.")
        case "too-large": return qsTr("So viele Einstellungen lassen sich nicht speichern.")
        }
        return answer.problem && answer.problem.length > 0 ? answer.problem : qsTr("Die Projekteinstellungen sind gerade nicht erreichbar.")
    }

    // --- ändern -----------------------------------------------------------------------------
    function choose(id) {
        if (place !== id) { creating = false; place = id }
        if (typedProfile && newFor === id) creating = true       // dort liegt etwas Angefangenes
    }
    function showDetails() { details = true }
    function addStep(kind, wish) {
        choose(draft.addStep(kind, wish))
        showDetails()
        Qt.callLater(() => { if (page.item && page.item.focusFirst) page.item.focusFirst(true) })
    }
    function suggestChain() {
        restFocus()
        const first = draft.addStep("test", qsTr("Test"))
        draft.addStep("review", qsTr("Review"))
        choose(first)
        path.forceActiveFocus(Qt.TabFocusReason)
    }
    function removeStep(id) {
        const at = draft.numberOf(id)
        if (at === 0) return
        const inList = path.activeFocus
        if (!inList) restFocus()
        path.cursor = id
        dropTyped(id)
        draft.removeStep(id)
        const left = draft.liveSteps()
        choose(left.length > 0 ? left[Math.min(at, left.length) - 1].sid : "@empty")
        if (!inList) path.forceActiveFocus(Qt.TabFocusReason)
        details = false
    }
    function moveStep(id, by) { moveStepTo(id, draft.numberOf(id) + by) }
    function moveStepTo(id, number) {
        if (!draft.moveTo(id, number)) return
        say(fill(qsTr("%1 ist jetzt Prüfschritt %2 von %3"), [draft.step(id).name.trim(), draft.numberOf(id), draft.liveSteps().length]))
    }
    function closeCreating() { restFocus(); creating = false; creatingEnded() }
    // Mit dem Schritt bzw. dem Wechsel auf Test ist auch das dort Angefangene verworfen.
    function dropTyped(id) {
        if (newFor !== id) return
        newName = newAbout = newFor = ""
        creating = false
    }
    // Es gibt immer nur ein Angefangenes, und es gehört zu seinem Schritt: Wer an einem anderen beginnt, landet dort;
    // die Folgenzeile sagt, warum.
    function beginCreating(id) {
        if (typedProfile && newFor !== id) {
            restFocus()
            choose(newFor)
            Qt.callLater(focusIn, "newProfileName")
            return false
        }
        newFor = id
        creating = true
        return true
    }
    function endCreating() { newName = newAbout = ""; closeCreating() }
    function requestRole(uid, role, profile) {
        away = true
        close()
        roleRequested(uid, role, profile)
    }

    // --- Fokus, Vorleseprogramm ------------------------------------------------------------------
    function focusDetails() {
        showDetails()
        Qt.callLater(() => {
            const next = page.item && page.item.focusFirst ? page.item : null
            if (next) next.focusFirst(false)
            else { const f = page.nextItemInFocusChain(true); if (f) f.forceActiveFocus(Qt.TabFocusReason) }
        })
    }
    function focusIn(name) {
        const seek = (i) => { if (i.objectName === name) return i; for (const c of i.children) { const f = seek(c); if (f) return f } return null }
        const it = page.item ? seek(page.item) : null
        if (it) (it.field || it).forceActiveFocus(Qt.TabFocusReason)
    }
    function focusBack() { (planning ? leftButton : path).forceActiveFocus(Qt.TabFocusReason) }
    function say(text) { if (typeof path.Accessible.announce === "function") path.Accessible.announce(text) }
    Timer { id: lineSpoken; interval: 1000; onTriggered: if (dlg.visible && !dlg.planning && !dlg.asking) dlg.say(dlg.lineText) }

    // --- Folgenzeile, Hauptknopf --------------------------------------------------------------------
    readonly property string line: plan.ok === true && plan.line ? plan.line.kind : "problem"
    readonly property bool severe: plan.ok === true && plan.weight === "severe"
    // Dieselben Einstellungen hat inzwischen jemand anderes geändert: „Speichern“ lehnt der Kern dann ab, und der
    // Dialog zeigt, was vom Entwurf bleibt. Bis dahin stehen in den Feldern noch die alten Angaben.
    readonly property bool outdated: plan.ok === true && plan.changedElsewhere === true && !planning
    readonly property bool showsFirst: plan.ok === true && !outdated && (severe || plan.weight === "confirm" || line === "tasks")
    readonly property bool hasChange: outdated || plan.ok === true && line !== "unchanged" && line !== "input-error"
    // Speichern schlösse den Dialog, und das eben getippte Prüfprofil wäre fort.
    readonly property bool canApply: asking || (hasChange && !typedProfile && (!planning || !severe || ack.checked))
    // Die Rückfrage nennt, was wirklich verloren ginge.
    readonly property string question: uncopied > 0
        ? (draft.dirty || typedProfile ? qsTr("Änderungen und nicht kopierten Text verwerfen?") : qsTr("Ihren nicht kopierten Text verwerfen?"))
        : draft.dirty ? qsTr("Änderungen verwerfen?") : typedProfile ? qsTr("Das angefangene Prüfprofil verwerfen?") : qsTr("Änderungen verwerfen?")
    readonly property string lineText: {
        if (outdated) return qsTr("Inzwischen hat sich an anderer Stelle etwas geändert.")
        if (failure.length > 0) return failure
        if (typedProfile) return fill(qsTr("Das neue Prüfprofil an „%1“ ist angefangen. Bitte anlegen oder abbrechen."), [draft.step(newFor).name.trim() || qsTr("Prüfschritt %1").arg(draft.numberOf(newFor))])
        switch (line) {
        case "problem": return dlg.projectId.length > 0 ? problemText(plan) : ""
        case "unchanged": return saved && uncopied > 0 ? qsTr("Gespeichert. Der Dialog bleibt offen, bis Sie Ihren Text kopiert oder verworfen haben.")
                                                       : qsTr("Keine Änderungen.")
        case "input-error": return qsTr("Bitte zuerst die markierte Eingabe berichtigen.")
        case "none": return showsFirst ? qsTr("Bitte sehen Sie sich zuerst die Folgen an.") : qsTr("Offene Aufträge sind nicht betroffen.")
        case "tasks": return plan.line.count === 1 ? qsTr("1 offener Auftrag ist betroffen.") : qsTr("%1 offene Aufträge sind betroffen.").arg(plan.line.count)
        case "chain-emptied": return qsTr("Schwere Folge: Künftig wird nichts mehr geprüft.")
        case "agent-releases": return qsTr("Schwere Folge: Ein Agent gibt künftig die Auslieferung frei.")
        case "approved-now": return qsTr("Schwere Folge: Aufträge gelten sofort als freigegeben.")
        case "step-without-checker": return qsTr("Schwere Folge: Mindestens ein Prüfschritt hat danach keinen Prüfer.")
        case "flag-dropped": return qsTr("Schwere Folge: Eine Beanstandung fällt weg, ohne dass nachgebessert wurde.")
        }
        return qsTr("Bitte sehen Sie sich zuerst die Folgen an.")
    }
    onLineTextChanged: if (visible) lineSpoken.restart()
    readonly property string lineLevel: outdated ? "warn" : failure.length > 0 ? "severe" : typedProfile ? "warn" : line === "problem" || line === "input-error" || severe ? "severe" : showsFirst ? "warn" : "info"

    function main() {
        if (!canApply || path.menuOpen) return
        if (asking) { if (!settling) discard(); return }
        if (!planning && showsFirst) { showPlan(); return }     // zeigt nur etwas, gilt auch in der Sperrzeit
        if (settling) return
        save()
    }
    function showPlan() {
        creating = false
        restFocus()
        planning = true
        settle()
        leftButton.forceActiveFocus(Qt.TabFocusReason)
    }
    function save() {
        busy = true
        const r = core.save(projectId, draft.draft(), plan.confirm, ack.checked)
        busy = false
        if (r.ok) {
            if (uncopied === 0) { close(); return }
            saved = true
            moved = null
            reload()                        // gespeichert, aber im Kasten steht noch Text, der sonst fort wäre
            return
        }
        settle()                            // was jetzt dasteht, hat der Mensch noch nicht gesehen
        if (!r.plan) {
            // Nicht gespeichert. Zurück zum Bearbeiten: Auf der Folgenseite stünde sonst eine Liste, die nichts sagt.
            restFocus()
            replan()
            planning = false
            failure = plan.ok === true ? problemText(r) : ""       // sonst nennt schon `plan` den Grund
            path.forceActiveFocus(Qt.TabFocusReason)
            return
        }
        if (r.error !== "changed") { replan(); return }
        // Ein verlorener Text ist womöglich lang; er bleibt zum Kopieren da, bis der Dialog schließt.
        const lost = r.plan.dropped || []
        const texts = lost.map(d => ({ what: d.what, name: d.name || "", text: ownText(d), copied: false })).filter(d => d.text.trim().length > 0)
        for (let i = texts.length - 1; i >= 0; --i) rescued.insert(0, texts[i])
        uncopied += texts.length
        if (r.plan.changedElsewhere) {
            restFocus()
            busy = true
            draft.adopt(core.load(projectId), r.plan.draft)
            busy = false
            ++generation
            const s = draft.step(place)
            if (!place.startsWith("@") ? !s || s.gone : place === "@empty") choose(firstPlace())
        }
        replan()
        moved = { lost: lost }
        planning = hasChange
        focusBack()
    }
    // Nach dem Speichern offen geblieben: der gespeicherte Stand, neu gelesen.
    function reload() {
        restFocus()
        busy = true
        draft.load(core.load(projectId))
        busy = false
        planning = creating = false
        ++generation
        const s = draft.step(place)
        if (!place.startsWith("@") ? !s || s.gone : place === "@empty") choose(firstPlace())
        replan()
        path.forceActiveFocus(Qt.TabFocusReason)
    }
    // Das Fenster soll schließen: Gibt es etwas zu verlieren, fragt der Dialog zuerst. Sagt, ob er es tut.
    function holdsWindow() {
        if (!visible || !unsaved) return false
        if (!asking) leave()
        return true
    }
    function discard() { asking = false; planning = false; close() }
    // Esc und der linke Knopf: immer eine Stufe zurück.
    function back() {
        if (path.dragging) path.cancelDrag()
        else if (asking) stay()
        else if (creating) closeCreating()
        else if (planning) { restFocus(); planning = false; forgetMoved(); replan(); path.forceActiveFocus(Qt.TabFocusReason) }
        else if (!twoColumns && details) { restFocus(); details = false; path.forceActiveFocus(Qt.TabFocusReason) }
        else leave()
    }
    function leave() {
        if (!unsaved) { close(); return }
        restFocus()
        asking = true
        leftButton.forceActiveFocus(Qt.TabFocusReason)
    }
    function stay() { restFocus(); asking = false; focusBack() }

    // Ohne Änderung schließen Esc und ein Klick daneben wie überall; sonst entscheidet der Dialog.
    readonly property bool plainClose: !unsaved && !planning && !asking && !creating && !path.dragging && (twoColumns || !details)
    closePolicy: plainClose ? Popup.CloseOnEscape | Popup.CloseOnPressOutside : Popup.NoAutoClose
    Shortcut {
        objectName: "settingsEscape"
        sequence: "Escape"
        autoRepeat: false
        enabled: dlg.visible && !dlg.plainClose
        onActivated: dlg.back()
    }
    // `NoAutoClose` meldet den Klick daneben nicht. Die Ebene darüber meldet JEDEN Druck, ohne Ort und vor seiner
    // Zustellung; ob er den Dialog trifft, sagt `over`. Ein Knopf nimmt den Druck ganz an sich, darum hier kein
    // Handler für Drücke. Ein offenes Menü nimmt ihn selbst.
    HoverHandler { id: over; parent: dlg.contentItem ? dlg.contentItem.parent : null; blocking: false }
    Connections {
        target: dlg.visible && !dlg.plainClose ? path.Overlay.overlay : null
        function onPressed() {
            if (over.hovered || dlg.asking) return
            const own = over.parent
            if (path.Overlay.overlay.children.some(c => c.visible && c !== own && c.objectName !== "dialogDim")) return
            Qt.callLater(() => { if (dlg.visible && !dlg.asking) dlg.back() })
        }
    }
    onOpened: path.forceActiveFocus(Qt.OtherFocusReason)

    shownState: JSON.stringify([planning, asking, place, generation, planning ? plan.consequences || [] : 0])
    buttonArea: buttonRow
    ownEnter: true
    enterIsSafe: asking || path.activeFocus || (!planning && showsFirst)
    // Enter: der Knopf mit Fokusring; eine Auswahl öffnet sich; in der Liste geht es nach rechts; sonst der
    // Hauptknopf, nur nicht auf der Folgenseite und bei der Rückfrage.
    onEnterPressed: {
        const f = path.Window.activeFocusItem
        if (f && f.visualFocus === true && f.popup && typeof f.popup.open === "function") f.popup.open()
        else if (f && f.visualFocus === true && f.checkable === false && typeof f.clicked === "function") f.clicked()
        else if (asking) stay()
        else if (f === path) path.enter()
        else if (creating && createHolds(f)) page.item.createProfile()
        else if (!planning) main()
    }
    function createHolds(item) {
        for (let p = item; p; p = p.parent) if (p.objectName === "profileCreateBox") return true
        return false
    }

    header: Label {
        objectName: "settingsTitle"
        textFormat: Text.PlainText
        text: dlg.title
        color: Theme.textBright
        font.pixelSize: 15
        font.bold: true
        elide: Label.ElideRight
        leftPadding: 20
        rightPadding: 20
        topPadding: 16
        bottomPadding: 12
    }

    Component { id: emptyPage; EmptyChainPage { host: dlg } }
    Component { id: stepPage; StepPage { host: dlg; stepId: dlg.place } }
    Component { id: profilesPage; ProfilesPage { host: dlg } }
    Component { id: limitPage; LimitPage { host: dlg } }
    Component { id: releasePage; ReleasePage { host: dlg } }

    component MovedBox: NoticeBox {
        objectName: "movedBox"
        visible: dlg.showsBox
        Layout.fillWidth: true
        level: "warn"
        // Nach dem Speichern steht hier nur noch, was der Kasten hält.
        title: dlg.moved !== null ? qsTr("Nicht gespeichert: Inzwischen hat sich etwas geändert.") : qsTr("Ihr Text, der nicht übernommen wurde")
        text: dlg.sentences([
            dlg.lostNames.length > 0
                ? dlg.fill(qsTr("Von anderer Stelle geändert und darum aus Ihrem Entwurf genommen: %1."), [dlg.lostNames.join(", ")]) : "",
            dlg.planning && dlg.moved !== null ? qsTr("Unten stehen die Folgen nach neuem Stand.") : ""])
        Repeater {
            model: dlg.rescued
            delegate: Flow {
                id: lostText
                required property int index
                required property string what
                required property string name
                required property string text
                required property bool copied
                Layout.fillWidth: true
                spacing: 8
                Text {
                    textFormat: Text.PlainText
                    width: Math.min(implicitWidth, lostText.width)
                    height: Math.max(implicitHeight, 24)
                    verticalAlignment: Text.AlignVCenter
                    wrapMode: Text.Wrap
                    text: dlg.lostName(lostText)
                    color: Theme.textBright
                    font.pixelSize: 13
                }
                UpdateButton {
                    objectName: "copyLostText"
                    singleHeight: 24
                    width: Math.min(implicitWidth, lostText.width)
                    wrapText: true
                    text: lostText.copied ? qsTr("Kopiert") : qsTr("Ihren Text kopieren")
                    Accessible.name: text + ", " + dlg.lostName(lostText)
                    onClicked: {
                        App.copyToClipboard(lostText.text)
                        if (lostText.copied) return
                        dlg.rescued.setProperty(lostText.index, "copied", true)
                        --dlg.uncopied
                    }
                }
            }
        }
    }
    // Nur, was der Mensch selbst geschrieben hat: Wer an einem Schritt bloß den Namen änderte, bekäme sonst die
    // gespeicherte Anweisung als „seinen“ Text. `original` ist der Stand, von dem der Entwurf ausging.
    function ownText(d) {
        const step = d.what === "step" || d.what === "step-instructions"
        if (!step && d.what !== "profile" && d.what !== "profile-description") return ""
        const now = step ? draft.step(d.id) : draft.profile(d.id)
        if (!now) return ""
        const was = JSON.parse(draft.original)
        const old = (step ? was.steps : was.profiles).find(x => x.id === d.id)
        const mine = step ? now.instructions : now.description
        return old && (step ? old.instructions : old.description) === mine ? "" : mine
    }
    readonly property bool showsBox: moved !== null || rescued.count > 0
    // Der Satz nennt, was der Kasten zeigt: das eben Verlorene und jeden Text darunter, jedes einmal.
    readonly property var lostNames: {
        const all = moved ? moved.lost.map(lostName) : []
        for (let i = 0; i < rescued.count; ++i) all.push(lostName(rescued.get(i)))
        return all.filter((n, i) => all.indexOf(n) === i)
    }
    // Der Kasten geht mit der nächsten Eingabe, solange darin kein Text steht.
    function forgetMoved() { if (rescued.count === 0) moved = null }
    function lostName(d) {
        switch (d.what) {
        case "step": return fill(qsTr("Prüfschritt „%1“"), [d.name])
        case "step-removal": return fill(qsTr("Entfernen von „%1“"), [d.name])
        case "step-name": return fill(qsTr("Name von „%1“"), [d.name])
        case "step-kind": return fill(qsTr("Art von „%1“"), [d.name])
        case "step-profile": return fill(qsTr("Prüfprofil an „%1“"), [d.name])
        case "step-instructions": return fill(qsTr("Prüfanweisung von „%1“"), [d.name])
        case "order": return qsTr("Reihenfolge")
        case "profile": return fill(qsTr("Prüfprofil „%1“"), [d.name])
        case "profile-removal": return fill(qsTr("Entfernen des Prüfprofils „%1“"), [d.name])
        case "profile-name": return fill(qsTr("Name des Prüfprofils „%1“"), [d.name])
        case "profile-description": return fill(qsTr("Beschreibung des Prüfprofils „%1“"), [d.name])
        case "maxSessions": return qsTr("Höchstzahl")
        case "release": return qsTr("Auslieferung")
        }
        return d.name && d.name.length > 0 ? fill(qsTr("„%1“"), [d.name]) : qsTr("eine weitere Angabe")
    }

    contentItem: ColumnLayout {
        spacing: 0
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 0
            color: Theme.bgMain
            clip: true
            Rectangle { width: parent.width; height: 1; color: Theme.border }

            RowLayout {
                anchors.fill: parent
                anchors.topMargin: 1
                spacing: 0
                visible: !dlg.planning
                ColumnLayout {
                    id: leftColumn
                    visible: dlg.twoColumns || !dlg.details
                    Layout.preferredWidth: 252
                    Layout.maximumWidth: dlg.twoColumns ? 252 : Number.POSITIVE_INFINITY
                    Layout.fillWidth: !dlg.twoColumns
                    Layout.margins: 8
                    Layout.topMargin: 12
                    Layout.bottomMargin: 12
                    DialogBody {
                        id: pathBody
                        spacing: 12
                        MovedBox { visible: dlg.showsBox && !dlg.twoColumns }      // einspaltig wäre er rechts nicht zu sehen
                        PathList {
                            id: path
                            objectName: "pathList"
                            Layout.fillWidth: true
                            host: dlg
                            enabled: !dlg.asking
                            onRevealRequested: (item) => pathBody.reveal(item)
                        }
                    }
                }
                Rectangle { visible: dlg.twoColumns; Layout.fillHeight: true; Layout.preferredWidth: 1; color: Theme.border }
                ColumnLayout {
                    visible: dlg.twoColumns || dlg.details
                    Layout.fillWidth: true
                    Layout.leftMargin: 20
                    Layout.rightMargin: 20
                    Layout.topMargin: 16
                    Layout.bottomMargin: 16
                    spacing: 12
                    UpdateButton {
                        objectName: "toList"
                        visible: !dlg.twoColumns
                        singleHeight: 28
                        text: qsTr("Zurück")
                        onClicked: dlg.back()
                    }
                    DialogBody {
                        id: pageBody
                        objectName: "pageBody"
                        spacing: 12
                        MovedBox {}
                        Loader {
                            id: page
                            objectName: "settingsPage"
                            Layout.fillWidth: true
                            enabled: !dlg.asking
                            // Je Stelle und je Neuladen eine neue Seite: Ihre Felder lesen den Entwurf nur einmal.
                            readonly property string key: dlg.place + "\n" + dlg.generation
                            function renew() {
                                sourceComponent = undefined
                                const p = dlg.place
                                sourceComponent = p === "@empty" ? emptyPage : p === "@release" ? releasePage : p === "@profiles" ? profilesPage
                                                : p === "@max" ? limitPage : stepPage
                                pageBody.toTop()
                            }
                            onKeyChanged: renew()
                            Component.onCompleted: renew()
                        }
                    }
                }
            }
            ColumnLayout {
                anchors.fill: parent
                anchors.leftMargin: 20
                anchors.rightMargin: 20
                anchors.topMargin: 17
                anchors.bottomMargin: 16
                visible: dlg.planning
                DialogBody {
                    objectName: "planBody"
                    pages: true
                    spacing: 12
                    MovedBox {}
                    ConsequencesPage {
                        Layout.fillWidth: true
                        host: dlg
                        list: dlg.planning ? dlg.plan.consequences || [] : []
                    }
                }
            }
        }
        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.border }

        // --- Fußzeile ---
        GridLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 20
            Layout.rightMargin: 20
            Layout.topMargin: 12
            Layout.bottomMargin: 16
            columns: dlg.width >= buttonRow.implicitWidth + 40 + 220 ? 2 : 1
            columnSpacing: 8
            rowSpacing: 8
            RowLayout {
                visible: !ack.visible
                Layout.fillWidth: true
                spacing: 8
                WarnSign {
                    visible: !dlg.asking && !dlg.planning && dlg.lineLevel !== "info"
                    size: 14
                    tone: dlg.lineLevel === "severe" ? Theme.danger : Theme.warn
                }
                Text {
                    objectName: "consequenceLine"
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    maximumLineCount: 3
                    elide: Text.ElideRight
                    text: dlg.asking ? dlg.question
                        : dlg.planning && dlg.line !== "problem" ? "" : dlg.lineText
                    color: dlg.asking || dlg.lineLevel === "info" ? Theme.textBright : dlg.lineLevel === "severe" ? Theme.danger : Theme.warn
                    font.pixelSize: 13
                    font.weight: dlg.asking || dlg.lineLevel !== "info" ? Font.DemiBold : Font.Normal
                    Accessible.role: Accessible.StaticText
                    Accessible.name: text
                }
            }
            DialogCheck {
                id: ack
                objectName: "severeCheck"
                visible: dlg.planning && dlg.severe && !dlg.asking
                enabled: !dlg.settling
                checked: false
                wrap: true
                Layout.fillWidth: true
                text: qsTr("Ich habe die Folgen gelesen")
            }
            Flow {
                id: buttonRow
                Layout.alignment: Qt.AlignRight
                Layout.maximumWidth: dlg.width - 42
                spacing: 8
                UpdateButton {
                    id: leftButton
                    objectName: "settingsCancel"
                    singleHeight: 28
                    width: Math.min(implicitWidth, dlg.width - 42)
                    wrapText: true
                    text: dlg.asking ? qsTr("Weiter bearbeiten") : dlg.planning ? qsTr("Zurück") : dlg.saved && !dlg.draft.dirty ? qsTr("Schließen") : qsTr("Abbrechen")
                    onClicked: dlg.asking || dlg.planning ? dlg.back() : dlg.leave()
                }
                UpdateButton {
                    objectName: "settingsApply"
                    singleHeight: 28
                    width: Math.min(implicitWidth, dlg.width - 42)
                    wrapText: true
                    role: dlg.asking ? "Secondary" : "Primary"
                    // „Folgen ansehen …“ zeigt nur etwas und ist darum nie gesperrt.
                    enabled: dlg.canApply && (!dlg.settling || (!dlg.asking && !dlg.planning && dlg.showsFirst))
                    text: dlg.asking ? qsTr("Verwerfen")
                        : dlg.planning ? (dlg.severe ? qsTr("Trotzdem speichern") : qsTr("Speichern"))
                        : dlg.showsFirst ? qsTr("Folgen ansehen …") : qsTr("Speichern")
                    onClicked: dlg.main()
                }
            }
        }
    }
}
