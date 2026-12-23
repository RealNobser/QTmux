import QtQuick

// Entwurf der „Projekteinstellungen“ (QTMUX-187): was der Mensch geändert, aber noch nicht gespeichert hat. Keine
// Anzeige, keine Regel: Was erlaubt ist und was es für offene Aufträge heißt, sagt allein der Kern.
//  • Entferntes bleibt mit `gone` in der Liste, bis gespeichert wird, und kommt mit allem zurück.
//  • Ein entferntes Prüfprofil ändert die Schritte nicht, die es verlangen; `profileOf` sagt so lange „jeder
//    Reviewer“. Holt der Mensch es zurück, verlangen sie es wieder.
//  • Neues trägt eine vorläufige Kennung (`new-…`); der Kern nennt sie in Fehlern und ersetzt sie beim Speichern.
// 🔑 Zwei `ListModel`, damit ein Feld beim Tippen seinen Fokus behält. Wer daraus RECHNET, bindet über `rev`:
// `draft.rev >= 0 ? draft.liveSteps() : []`.
QtObject {
    id: d
    property ListModel steps: ListModel {}      // {sid, isNew, gone, name, kind, profile, instructions}
    property ListModel profiles: ListModel {}   // {sid, isNew, gone, name, description}
    property string maxText: ""
    property string release: "human-only"
    property var base: undefined                // undurchsichtig, geht unverändert an den Kern zurück
    property var limits: ({})
    property int rev: 0
    property int nextNew: 1
    property string original: ""
    readonly property bool dirty: rev >= 0 && JSON.stringify(content()) !== original
    signal changed()

    function bump() { rev = rev < 1000000 ? rev + 1 : 0; changed() }

    // --- laden ---
    function load(data) { fill(data, data.steps, data.profiles, data.maxSessions, data.release) }
    // Der Kern hat den Entwurf auf einen neuen Stand gesetzt: `data` ist der Stand, `draft` sein Entwurf darauf.
    // Was darin fehlt, hatte der Mensch entfernt; es steht wieder als entfernt da.
    function adopt(data, draft) { fill(data, draft.steps, draft.profiles, draft.maxSessions, draft.release) }
    function fill(data, wantedSteps, wantedProfiles, max, rel) {
        base = data.base
        limits = data.limits || {}
        put(steps, data.steps, wantedSteps, stepRow)
        put(profiles, data.profiles, wantedProfiles, profileRow)
        maxText = data.maxSessions > 0 ? String(data.maxSessions) : ""
        release = data.release
        original = JSON.stringify(content(data.steps.map(s => stepRow(s, false)), data.profiles.map(p => profileRow(p, false))))
        maxText = max > 0 ? String(max) : ""
        release = rel
        bump()
    }
    function stepRow(s, gone) {
        return { sid: s.id, isNew: s.isNew === true, gone: gone, name: s.name, kind: s.kind, profile: s.profile || "", instructions: s.instructions || "" }
    }
    function profileRow(p, gone) {
        return { sid: p.id, isNew: p.isNew === true, gone: gone, name: p.name, description: p.description || "" }
    }
    function put(model, stored, wanted, row) {
        const rows = wanted.map(w => row(w, false))
        // Entferntes an seinen alten Platz: hinter den, der gespeichert vor ihm steht.
        for (let i = 0; i < stored.length; ++i) {
            if (rows.some(r => r.sid === stored[i].id)) continue
            const before = i > 0 ? rows.findIndex(r => r.sid === stored[i - 1].id) : -1
            rows.splice(before + 1, 0, row(stored[i], true))
        }
        model.clear()
        for (const r of rows) model.append(r)
    }

    // --- lesen ---
    function rowsOf(model) {
        const out = []
        for (let i = 0; i < model.count; ++i) out.push(Object.assign({}, model.get(i)))
        return out
    }
    function indexIn(model, id) {
        for (let i = 0; i < model.count; ++i) if (model.get(i).sid === id) return i
        return -1
    }
    function step(id) { const i = indexIn(steps, id); return i < 0 ? null : Object.assign({}, steps.get(i)) }
    function profile(id) { const i = indexIn(profiles, id); return i < 0 ? null : Object.assign({}, profiles.get(i)) }
    function liveSteps() { return rowsOf(steps).filter(s => !s.gone) }
    function liveProfiles() { return rowsOf(profiles).filter(p => !p.gone) }
    function numberOf(id) { return liveSteps().findIndex(s => s.sid === id) + 1 }   // 0 = entfernt
    // Das Prüfprofil, das der Schritt mit diesem Entwurf verlangt; leer = jeder Reviewer.
    function profileOf(s) {
        if (!s || s.kind !== "review" || s.profile.length === 0) return ""
        const p = profile(s.profile)
        return p && p.gone ? "" : s.profile
    }
    function requiredBy(profileId) { return liveSteps().filter(s => s.kind === "review" && s.profile === profileId) }

    // Der ganze Entwurf, wie `plan` und `save` ihn wollen.
    function draft() { return Object.assign({ base: base }, content()) }
    function content(someSteps, someProfiles) {
        const ps = someProfiles || rowsOf(profiles)
        const alive = ps.filter(p => !p.gone)
        const required = s => s.kind !== "review" || ps.some(p => p.gone && p.sid === s.profile) ? "" : s.profile
        return {
            steps: (someSteps || rowsOf(steps)).filter(s => !s.gone).map(s => ({
                id: s.sid, isNew: s.isNew, name: s.name.trim(), kind: s.kind, profile: required(s), instructions: s.instructions })),
            profiles: alive.map(p => ({ id: p.sid, isNew: p.isNew, name: p.name.trim(), description: p.description })),
            maxSessions: maxText.length > 0 ? parseInt(maxText, 10) : 0,
            release: release
        }
    }

    // --- ändern ---
    // „Test“, dann „Test 2“, „Test 3“. Auch ein entfernter Schritt hält seinen Namen: Er kann zurückkommen.
    function freeName(model, wish) {
        const taken = rowsOf(model).map(r => r.name.trim().toLowerCase())
        let name = wish
        for (let n = 2; taken.indexOf(name.toLowerCase()) >= 0; ++n) name = wish + " " + n
        return name
    }
    function addStep(kind, wish) {
        const id = "new-" + nextNew++
        steps.append(stepRow({ id: id, isNew: true, name: freeName(steps, wish), kind: kind }, false))
        bump()
        return id
    }
    function addProfile(name, description) {
        const id = "new-" + nextNew++
        profiles.append(profileRow({ id: id, isNew: true, name: name, description: description }, false))
        bump()
        return id
    }
    function set(model, id, field, value) {
        const i = indexIn(model, id)
        if (i < 0 || model.get(i)[field] === value) return
        model.setProperty(i, field, value)
        bump()
    }
    function setStep(id, field, value) { set(steps, id, field, value) }
    function setProfile(id, field, value) { set(profiles, id, field, value) }
    // Ein Test kennt kein Prüfprofil, und zurückgewechselt ist es ein neuer Anfang. Die Anweisung bleibt.
    function setKind(id, kind) {
        const i = indexIn(steps, id)
        if (i < 0 || steps.get(i).kind === kind) return
        steps.setProperty(i, "profile", "")
        steps.setProperty(i, "kind", kind)
        bump()
    }
    function setMax(text) { if (maxText !== text) { maxText = text; bump() } }
    function setRelease(rule) { if (release !== rule) { release = rule; bump() } }
    function removeStep(id) { set(steps, id, "gone", true) }
    function restoreStep(id) { set(steps, id, "gone", false) }
    function removeProfile(id) { set(profiles, id, "gone", true) }
    function restoreProfile(id) { set(profiles, id, "gone", false) }

    // An den Platz `number` (ab 1) unter den Schritten, die bleiben; entfernte zählen nicht. Sagt, ob sich
    // etwas bewegt hat.
    function moveTo(id, number) {
        const from = indexIn(steps, id), live = liveSteps(), was = numberOf(id)
        const to = Math.max(1, Math.min(live.length, number))
        if (from < 0 || was === 0 || to === was) return false
        steps.move(from, indexIn(steps, live[to - 1].sid), 1)
        bump()
        return true
    }
    function moveBy(id, by) { return numberOf(id) > 0 && moveTo(id, numberOf(id) + by) }
}
