pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QTmux

// Dialog „Projekt anlegen“ (Entwurf Rollen-Hierarchie, Tafel 5; QTMUX-167, Stufe 2, Tranche 6).
// Maße nach Entwurf: Breite 440, Innenabstand 20, Blockabstand 14, Titel 15 px fett,
// Beschriftung 12 px `muted`, Felder und Knöpfe 28 px, Hauptknopf rechts außen. Enter löst den
// Hauptknopf aus, Esc schließt ohne Änderung. Das Feld „Familie“ entfällt bis Stufe 5
// (Entscheid 12).
//
// Die Daten kommen aus `setup` (in der App der QML-Typ RoleSetup): proposals(), acceptProposal(),
// postponeProposal(), rejectProposal(), rejectedProposals(), unrejectProposal().
// 🔑 Angenommen wird, was der Mensch gesehen hat (Q2): Der Dialog schickt immer die Listen der
// angehakten Verzeichnisse und Sitzungen, nie „alles“. Vor jeder Handlung vergleicht er mit dem
// heutigen Vorschlag (`freshOf`): Kam etwas dazu oder ist Angehaktes fort, zeigt er den neuen
// Stand mit einem Satz und übernimmt nichts; Neues steht dort ohne Häkchen (S2).
// Über Menü und Befehlspalette (`showRejected`) zusätzlich „Anderes Verzeichnis …“ (Z2,
// proposalForDirectory) und die abgelehnten Vorschläge zum Zurückholen.
AppDialog {
    id: dlg

    property var setup: null
    // Pfad für die Anzeige (in der App: `~` statt des Heimatverzeichnisses).
    property var prettyPath: function(p) { return p }
    // Name einer Sitzung, wie ihn die Seitenleiste zeigt (in der App: Main.sessionNameOf).
    property var nameOf: function(id, title) { return title }
    // Namen der gezeigten Sitzungen (uid → Name), beim Zeigen gemerkt: Endet eine inzwischen, gibt
    // es ihr Fenster nicht mehr, und die Meldung nennt sie trotzdem so, wie sie in der Liste stand.
    property var shownNames: ({})
    // Über das Menü geöffnet: auch die abgelehnten Vorschläge zeigen (zum Zurückholen).
    property bool showRejected: false

    property var items: []
    property var rejected: []
    property int index: 0
    readonly property var current: index >= 0 && index < items.length ? items[index] : null
    property string errorText: ""

    // Häkchen des angezeigten Vorschlags: Pfad bzw. uid → angehakt.
    property var dirOn: ({})
    property var sessionOn: ({})

    // Aus „Rolle und Zugehörigkeit“ (`startFor`): nur dieses Verzeichnis, sonst nichts. Kein Blättern, kein
    // „Später“ oder „Nicht mehr vorschlagen“; geht es nicht, stehen hier die Meldung und der Rückweg.
    property string onlyDir: ""

    // Passt der Vorschlag zu einem Projekt, das es schon gibt (`joinProjectId`), kann er dorthin; ohne
    // das Häkchen entsteht wie sonst ein neues. Vorbelegt ist es nur, wenn schon ein Verzeichnis dorthin
    // gehört; ein gleicher Name allein (`joinNameOnly`) kann auch ein fremdes Projekt treffen.
    property bool joinOn: true
    readonly property bool joining: dlg.current !== null && (dlg.current.joinProjectId || "").length > 0 && dlg.joinOn

    // Name und Kürzel fallen dann weg. 🔑 Hält ein Feld beim Schließen den Fokus und ist es beim nächsten
    // Öffnen unsichtbar, verliert das ganze Fenster die Tastatur (gemessen, Qt 6.10.3): Danach hielte sie kein
    // Dialog mehr, und Tasten gingen ins Terminal dahinter. Darum `forgetFocus`. Verschwindet das Feld bei
    // offenem Dialog, geht der Fokus vorher ans Häkchen.
    property bool fieldsShown: true
    forgetFocus: true
    onJoiningChanged: {
        if (dlg.joining && (nameField.activeFocus || shortField.activeFocus)) joinCheck.forceActiveFocus()
        dlg.fieldsShown = !dlg.joining
    }

    // Der Dialog führt durch alle Vorschläge: Nach jeder Entscheidung („Später“ zählt mit) steht der nächste
    // offene da, erst nach dem letzten schließt er. Blättern und Schließen entscheiden nichts.
    property var decided: ({})          // Schlüssel → schon entschieden
    property string noteText: ""        // was eben geschah, über dem nächsten Vorschlag
    onErrorTextChanged: if (dlg.errorText.length > 0) dlg.noteText = ""

    // Zähler: Jeder Vorschlag behält seine Nummer für den ganzen Durchgang, auch wenn andere angelegt oder
    // abgelehnt sind; „noch k offen“ sagt, wann Schluss ist. Vor dem Öffnen Zurückgestelltes zählt nicht mit.
    property var run: []                // Schlüssel in der Reihenfolge des Durchgangs
    readonly property int openCount: dlg.items.filter(p => dlg.decided[p.key] !== true).length
    readonly property string counterText: {
        const n = dlg.current ? dlg.run.indexOf(dlg.current.key) : -1
        return n < 0 ? qsTr("Schon zurückgestellt")
                     : qsTr("Vorschlag %1 von %2").arg(n + 1).arg(dlg.run.length) + " · " + qsTr("noch %1 offen").arg(dlg.openCount)
    }
    function syncRun() {
        const keys = dlg.items.map(p => p.key)
        dlg.run = dlg.run.filter(k => dlg.decided[k] === true || keys.includes(k))
                         .concat(keys.filter(k => !dlg.run.includes(k) && dlg.decided[k] !== true))
    }

    signal projectCreated(string name)
    signal projectJoined(string name)
    signal chooseFolderRequested()

    // 440 px wie im Entwurf; in einem schmaleren Fenster mit Rand 16 px je Seite (Q11).
    width: parent ? Math.min(440, parent.width - 32) : 440
    height: parent ? Math.min(implicitHeight, parent.height - 32) : implicitHeight
    padding: 20
    header: null
    // Nie der Hauptknopf eines Vorschlags: Beim Öffnen ist er gesperrt, und ein gesperrter Knopf hält
    // keinen Fokus; die Tasten gingen dann ins Terminal dahinter.
    focusTarget: !dlg.current ? createButton : joinCheck.visible ? joinCheck : nameField
    standardButtons: Dialog.NoButton
    // Nie aus dem Fenster wachsen: die Listen scrollen, der Rest bleibt stehen.
    readonly property real maxBodyHeight: parent ? parent.height - 80 : 600

    // Öffnen. `withRejected`: Der Mensch öffnet selbst (Menü, Befehlspalette, Übersicht). Dann steht auch
    // da, was er mit „Später“ zurückgestellt hat; „Später“ räumt nur den Hinweis in der Seitenleiste weg.
    function start(withRejected) {
        dlg.onlyDir = ""
        dlg.showRejected = withRejected === true
        dlg.noteText = ""
        dlg.decided = ({})
        dlg.run = []
        dlg.reload()
        const before = {}
        for (let i = 0; i < dlg.items.length; ++i) if (dlg.items[i].postponed === true) before[dlg.items[i].key] = true
        // Beginn beim ersten, der nicht zurückgestellt ist; sind es alle, ist jeder wieder offen.
        if (Object.keys(before).length < dlg.items.length) dlg.decided = before
        dlg.run = dlg.run.filter(k => dlg.decided[k] !== true)
        dlg.show(Math.max(0, dlg.items.findIndex(p => dlg.decided[p.key] !== true)))
        dlg.open()
    }
    function show(i) {
        dlg.index = i
        dlg.errorText = ""
        dlg.fillFields()
    }
    function turn(step) {
        dlg.noteText = ""
        dlg.show(dlg.index + step)
    }
    // Nach einer Entscheidung: der nächste offene Vorschlag, der Reihe nach, dann von vorn.
    function advance(note) {
        if (dlg.onlyDir.length > 0) { dlg.close(); return }
        const order = dlg.items.slice(dlg.index + 1).map(p => p.key)
        dlg.decided = dlg.toggle(dlg.decided, dlg.current.key, true)
        dlg.reload()
        const open = dlg.items.map(p => p.key).filter(k => dlg.decided[k] !== true)
        if (open.length === 0) { dlg.close(); return }
        const next = order.find(k => open.includes(k)) || open[0]
        dlg.show(dlg.items.findIndex(p => p.key === next))
        dlg.noteText = note
        // Die Tastatur steht wieder am Anfang, wie nach dem Öffnen; der alte Knopf ist noch gesperrt.
        dlg.focusFirst()
    }
    function focusFirst() {
        dlg.focusTarget.forceActiveFocus()
        if (dlg.focusTarget === nameField) nameField.selectAll()
    }
    function startFor(dir) {
        dlg.noteText = ""
        dlg.onlyDir = dir
        dlg.showRejected = false
        dlg.run = []
        dlg.reload()
        dlg.open()
    }
    // Neu laden: Derselbe Vorschlag bleibt stehen, auch wenn davor einer dazukam; ist er fort, der an seiner Stelle.
    function reload() {
        const key = dlg.current ? dlg.current.key : ""
        dlg.noteText = ""
        if (dlg.onlyDir.length > 0) {
            const p = dlg.setup ? dlg.setup.proposalForDirectory(dlg.onlyDir) : { error: "" }
            const ok = dlg.setup && !(p.error && p.error.length > 0)
            if (ok) p.askedDir = dlg.onlyDir
            dlg.items = ok ? [p] : []
            dlg.rejected = []
            dlg.index = 0
            dlg.errorText = ok ? "" : p.error
            dlg.fillFields()
            return
        }
        dlg.items = dlg.setup ? dlg.setup.proposals().filter(p => dlg.showRejected || p.postponed !== true || dlg.decided[p.key] === true) : []
        dlg.rejected = (dlg.showRejected && dlg.setup) ? dlg.setup.rejectedProposals() : []
        const same = dlg.items.findIndex(p => p.key === key)
        dlg.index = same >= 0 ? same : Math.max(0, Math.min(dlg.index, dlg.items.length - 1))
        dlg.syncRun()
        dlg.errorText = ""
        dlg.fillFields()
    }
    function fillFields() {
        nameField.text = dlg.current ? dlg.current.name : ""
        shortField.text = dlg.current ? dlg.current.shortName : ""
        dlg.joinOn = dlg.joinPreset(dlg.current)
        const d = {}, se = {}
        dlg.shownNames = ({})
        if (dlg.current) {
            dlg.rememberNames(dlg.current.sessions)
            for (let i = 0; i < dlg.current.dirs.length; ++i) d[dlg.current.dirs[i].path] = true
            for (let j = 0; j < dlg.current.sessions.length; ++j) se[dlg.current.sessions[j].uid] = true
        }
        dlg.dirOn = d
        dlg.sessionOn = se
    }
    function joinPreset(p) { return p !== null && p.joinNameOnly !== true }
    function toggle(map, key, on) {
        const m = Object.assign({}, map)
        m[key] = on
        return m
    }
    // Angehakte Einträge in der gezeigten Reihenfolge, immer als Liste.
    function chosen(rows, field, map) {
        const out = []
        for (let i = 0; i < rows.length; ++i) if (map[rows[i][field]] === true) out.push(rows[i][field])
        return out
    }
    // Der gezeigte Vorschlag, wie er heute lautet; null = gibt es nicht mehr (Q9). Vorschläge aus
    // „Anderes Verzeichnis …“ (`askedDir`) fragt der Kern für ihr Verzeichnis neu.
    function freshOf(cur) {
        if (!cur || !dlg.setup) return null
        if (cur.askedDir) {
            const p = dlg.setup.proposalForDirectory(cur.askedDir)
            if (p.error && p.error.length > 0) return null
            p.askedDir = cur.askedDir
            return p.key === cur.key ? p : null
        }
        dlg.setup.refreshProposals()
        const ps = dlg.setup.proposals()
        for (let i = 0; i < ps.length; ++i) if (ps[i].key === cur.key) return ps[i]
        return null
    }
    function rememberNames(rows) {
        const m = Object.assign({}, dlg.shownNames)
        for (let i = 0; i < rows.length; ++i)
            if (rows[i].id >= 0) m[rows[i].uid] = dlg.nameOf(rows[i].id, rows[i].title)
        dlg.shownNames = m
    }
    function sessionLabel(s) {
        const n = dlg.shownNames[s.uid]
        return (s.id >= 0 ? "#" + s.id + " " : "") + (n !== undefined ? n : s.title)
    }
    // Zeilen aus `a`, die `b` nicht hat (`field` ist der Schlüssel).
    function missingIn(a, b, field) {
        return a.filter(function(x) { return !b.some(function(y) { return y[field] === x[field] }) })
    }
    // Zahl, Art und Namen: „2 Sitzungen (#3 Zsh, #4 Build), 1 Verzeichnis (~/x)“; leer = nichts.
    function described(dirs, sessions) {
        const names = function(rows, f) {
            const n = rows.slice(0, 3).map(f)
            return rows.length > 3 ? n.concat(["…"]).join(", ") : n.join(", ")
        }
        const out = []
        const sn = names(sessions, function(x) { return dlg.sessionLabel(x) })
        const dn = names(dirs, function(x) { return dlg.prettyPath(x.path) })
        if (sessions.length === 1) out.push(qsTr("1 Sitzung (%1)").arg(sn))
        else if (sessions.length > 1) out.push(qsTr("%1 Sitzungen (%2)").arg(sessions.length).arg(sn))
        if (dirs.length === 1) out.push(qsTr("1 Verzeichnis (%1)").arg(dn))
        else if (dirs.length > 1) out.push(qsTr("%1 Verzeichnisse (%2)").arg(dirs.length).arg(dn))
        return out.join(", ")
    }
    // Was sich seit dem Zeigen geändert hat, als Satz; leer = nichts, was den Menschen angeht.
    // Fort zählt nur Angehaktes, dazugekommen zählt alles.
    function changesSince(cur, now) {
        dlg.rememberNames(now.sessions)
        const gone = dlg.described(
            dlg.missingIn(cur.dirs, now.dirs, "path").filter(function(x) { return dlg.dirOn[x.path] === true }),
            dlg.missingIn(cur.sessions, now.sessions, "uid").filter(function(x) { return dlg.sessionOn[x.uid] === true }))
        const added = dlg.described(dlg.missingIn(now.dirs, cur.dirs, "path"),
                                    dlg.missingIn(now.sessions, cur.sessions, "uid"))
        const out = []
        if (gone.length > 0) out.push(qsTr("Nicht mehr dabei: %1.").arg(gone))
        if (added.length > 0) out.push(qsTr("Neu und nicht angehakt: %1.").arg(added))
        if ((cur.joinProjectId || "") !== (now.joinProjectId || ""))
            out.push(qsTr("Das passende Projekt ist inzwischen ein anderes."))
        else if (dlg.joining && now.joinNameOnly === true && cur.joinNameOnly !== true)
            out.push(qsTr("Zu diesem Projekt passt nur noch der Name."))
        if (out.length > 0) out.push(dlg.joining ? qsTr("Bitte prüfen Sie die Auswahl.")
                                                 : qsTr("Bitte prüfen Sie die Auswahl und legen Sie das Projekt dann an."))
        return out.join(" ")
    }
    // Zeigt den heutigen Stand des Vorschlags; Name, Kürzel und Häkchen bleiben. Neues erscheint
    // ohne Häkchen: Der Mensch hat es noch nicht gesehen (S2).
    function showFresh(now) {
        const list = dlg.items.slice()
        const was = list[dlg.index]
        const other = (was.joinProjectId || "") !== (now.joinProjectId || "") || (now.joinNameOnly === true && was.joinNameOnly !== true)
        list[dlg.index] = now
        const d = {}, se = {}
        for (let i = 0; i < now.dirs.length; ++i) d[now.dirs[i].path] = dlg.dirOn[now.dirs[i].path] === true
        for (let j = 0; j < now.sessions.length; ++j) se[now.sessions[j].uid] = dlg.sessionOn[now.sessions[j].uid] === true
        dlg.rememberNames(now.sessions)
        dlg.items = list
        if (other) dlg.joinOn = dlg.joinPreset(now)   // für das neue Ziel hat der Mensch noch nichts gewählt
        dlg.dirOn = d
        dlg.sessionOn = se
    }
    // Der Vorschlag ist fort (Gruppe umbenannt, Sitzungen beendet, inzwischen angelegt).
    function showGone() {
        dlg.reload()
        if (dlg.onlyDir.length === 0 || dlg.current)
            dlg.errorText = qsTr("Diesen Vorschlag gibt es nicht mehr. Hier steht der neue Stand.")
    }
    // Vom Ordnerdialog in Main.qml: Vorschlag für ein beliebiges Verzeichnis (Z2).
    function useDirectory(path) {
        if (!dlg.setup) return
        const p = dlg.setup.proposalForDirectory(path)
        if (p.error && p.error.length > 0) { dlg.errorText = p.error; return }
        p.askedDir = path
        const list = dlg.items.filter(function(x) { return x.key !== p.key })
        list.unshift(p)
        dlg.items = list
        dlg.index = 0
        dlg.syncRun()
        dlg.noteText = ""
        dlg.fillFields()
        dlg.errorText = ""
        if (dlg.focusTarget === joinCheck) { joinCheck.forceActiveFocus(); return }
        nameField.forceActiveFocus()
        nameField.selectAll()
    }
    readonly property bool canCreate: dlg.current === null ? false
        : dlg.joining ? dlg.chosen(dlg.current.dirs, "path", dlg.dirOn).length + dlg.chosen(dlg.current.sessions, "uid", dlg.sessionOn).length > 0
        : nameField.text.trim().length > 0 && shortField.text.trim().length > 0

    function createProject() {
        if (!dlg.canCreate || !dlg.setup || dlg.settling) return
        const now = dlg.freshOf(dlg.current)
        if (!now) { dlg.showGone(); return }
        const changes = dlg.changesSince(dlg.current, now)
        if (changes.length > 0) {
            dlg.showFresh(now)
            dlg.errorText = changes
            dlg.settle()
            return
        }
        const join = dlg.joining
        const name = join ? dlg.current.joinProjectName : nameField.text.trim()
        const dirs = dlg.chosen(dlg.current.dirs, "path", dlg.dirOn)
        const sessions = dlg.chosen(dlg.current.sessions, "uid", dlg.sessionOn)
        const why = join ? dlg.setup.acceptProposal(dlg.current.key, "", "", "", dirs, sessions, dlg.current.joinProjectId)
                         : dlg.setup.acceptProposal(dlg.current.key, name, shortField.text.trim(), "", dirs, sessions)
        if (why.length > 0) { dlg.errorText = why; dlg.settle(); return }
        if (join) dlg.projectJoined(name)
        else dlg.projectCreated(name)
        dlg.advance((join ? qsTr("Zum Projekt „%1“ hinzugefügt.") : qsTr("Projekt „%1“ angelegt.")).arg(name) + " " + qsTr("Hier steht der nächste Vorschlag."))
    }
    // Vor „Später“ und „Nicht mehr vorschlagen“: Kam seit dem Zeigen etwas dazu, wäre es mit weg, ohne dass es
    // jemand gesehen hat. Dann zeigt der Dialog es erst. true = es darf weitergehen.
    function stillAsShown() {
        const cur = dlg.current, now = dlg.freshOf(cur)
        if (!now) { dlg.showGone(); return false }
        dlg.rememberNames(now.sessions)
        const added = dlg.described(dlg.missingIn(now.dirs, cur.dirs, "path"), dlg.missingIn(now.sessions, cur.sessions, "uid"))
        if (added.length === 0) return true
        dlg.showFresh(now)
        dlg.errorText = qsTr("Neu und nicht angehakt: %1.").arg(added) + " " + qsTr("Bitte entscheiden Sie noch einmal.")
        dlg.settle()
        return false
    }
    // Ein Vorschlag für ein Verzeichnis ohne Git-Projekt entsteht nur auf Anfrage; „Später“ und
    // „Nicht mehr vorschlagen“ bedeuten dort nichts (Q10).
    readonly property bool onRequestOnly: dlg.current !== null && dlg.current.key.startsWith("dir:")
    readonly property bool cancelOnly: dlg.onRequestOnly || dlg.onlyDir.length > 0
    function later() {
        if (!dlg.cancelOnly && dlg.settling) return
        if (dlg.current && dlg.setup && !dlg.cancelOnly) {
            if (!dlg.stillAsShown()) return
            dlg.setup.postponeProposal(dlg.current.key)
            dlg.advance(qsTr("„%1“ ist zurückgestellt.").arg(dlg.current.name) + " " + qsTr("Hier steht der nächste Vorschlag."))
            return
        }
        dlg.close()
    }
    function never() {
        if (dlg.settling) return
        if (dlg.current && dlg.setup) {
            if (!dlg.stillAsShown()) return
            dlg.setup.rejectProposal(dlg.current.key)
            dlg.advance(qsTr("„%1“ wird nicht mehr vorgeschlagen.").arg(dlg.current.name) + " " + qsTr("Hier steht der nächste Vorschlag."))
            return
        }
        dlg.close()
    }
    function unreject(key) {
        if (!dlg.setup) return
        dlg.setup.unrejectProposal(key)
        dlg.setup.refreshProposals()
        dlg.decided = dlg.toggle(dlg.decided, key, false)   // zurückgeholt ist wieder offen
        dlg.reload()
    }

    // Schlüssel eines abgelehnten Vorschlags („root:<Pfad>“, „dir:<Pfad>“, „group:<Name>“) als Text.
    function rejectedText(key) {
        if (key.startsWith("group:")) return qsTr("Gruppe „%1“").arg(key.substring(6))
        if (key.startsWith("root:")) return dlg.prettyPath(key.substring(5))
        if (key.startsWith("dir:")) return dlg.prettyPath(key.substring(4))
        return key
    }
    // Ein Satz je Grenzfall eines Vorschlags (`occasions`).
    function occasionText(key) {
        // Diese sprechen von dem neuen Projekt, das hier keines wird; das Verzeichnis, das schon in einem
        // Projekt ist, kann das gewählte sein.
        if (dlg.joining && ["group-without-repo", "no-free-short-name"].includes(key)) return ""
        if (dlg.joining && key === "root-already-in-project" && dlg.current.dirsElsewhere !== true) return ""
        switch (key) {
        case "root-shared-by-groups":
            return qsTr("Dieses Verzeichnis nutzen auch Sitzungen einer anderen Gruppe. Legen Sie beide Projekte an, meldet QTmux das geteilte Verzeichnis.")
        case "group-spans-repos":
            return qsTr("Die Sitzungen dieser Gruppe arbeiten in mehreren Git-Projekten. Alle kommen als Verzeichnisse in dieses eine Projekt.")
        case "group-without-repo":
            return qsTr("Keine Sitzung dieser Gruppe arbeitet in einem Git-Projekt. Das Projekt bekommt darum kein Verzeichnis.")
        case "repo-split-across-group":
            return qsTr("Sitzungen ohne Gruppe arbeiten im selben Git-Projekt. Sie kommen mit in dieses Projekt.")
        case "root-already-in-project":
            return qsTr("Ein Verzeichnis dieser Gruppe gehört schon zu einem anderen Projekt und fehlt hier.")
        case "ungrouped-in-several-groups":
            return qsTr("Eine Sitzung ohne Gruppe steht auch in einem anderen Vorschlag. Sie kommt zu dem Projekt, das Sie zuerst anlegen.")
        case "no-free-short-name":
            return qsTr("Alle Kürzel aus zwei Zeichen sind vergeben. Bitte tragen Sie eines ein.")
        }
        return ""
    }

    // Der gezeigte Vorschlag; Name, Kürzel und Häkchen setzt der Mensch selbst.
    shownState: dlg.current ? JSON.stringify([dlg.current.key, dlg.current.joinProjectId, dlg.current.joinNameOnly, dlg.current.joinProjectName, dlg.current.dirs.map(d => d.path), dlg.current.sessions.map(s => s.uid)]) : ""
    ownEnter: true
    buttonArea: buttonRow
    onEnterPressed: dlg.current ? dlg.createProject() : dlg.close()

    contentItem: ColumnLayout {
        id: body
        spacing: 14

        // Inhalt rollt, die Knopfzeile darunter bleibt stehen (S5).
        DialogBody {
            objectName: "body"
            spacing: 14

            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Text {
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    objectName: "headline"
                    text: dlg.joining ? qsTr("Zu Projekt hinzufügen") : qsTr("Projekt anlegen")
                    color: Theme.textBright
                    font.pixelSize: 15
                    font.bold: true
                    elide: Text.ElideRight
                }
                // Schließen, ohne etwas zu entscheiden (wie Esc); „Später“ geht ja weiter.
                UpdateButton {
                    objectName: "closeButton"
                    visible: dlg.current !== null && !dlg.cancelOnly
                    role: "Quiet"; text: "×"; implicitHeight: 28
                    Accessible.name: qsTr("Schließen")
                    onClicked: dlg.close()
                }
            }

            Text {
                textFormat: Text.PlainText
                objectName: "noteText"
                visible: dlg.noteText.length > 0
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: Theme.muted
                font.pixelSize: 12
                text: dlg.noteText
                Accessible.role: Accessible.StaticText
                Accessible.name: text
                onTextChanged: if (dlg.noteText.length > 0 && Accessible.announce) Accessible.announce(dlg.noteText)   // ab Qt 6.8
            }

            // Mehrere Vorschläge: blättern (der Hinweis nennt den ersten).
            RowLayout {
                objectName: "pager"
                visible: dlg.onlyDir.length === 0 && dlg.current !== null && (dlg.items.length > 1 || dlg.run.length > 1)
                Layout.fillWidth: true
                spacing: 6
                Text {
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: dlg.counterText
                    color: Theme.muted
                    font.pixelSize: 12
                }
                UpdateButton {
                    objectName: "prevButton"
                    role: "Quiet"; text: "‹"; implicitHeight: 28
                    Accessible.name: qsTr("Voriger Vorschlag")
                    enabled: dlg.index > 0
                    onClicked: dlg.turn(-1)
                }
                UpdateButton {
                    objectName: "nextButton"
                    role: "Quiet"; text: "›"; implicitHeight: 28
                    Accessible.name: qsTr("Nächster Vorschlag")
                    enabled: dlg.index < dlg.items.length - 1
                    onClicked: dlg.turn(1)
                }
            }

            Text {
                textFormat: Text.PlainText
                objectName: "emptyText"
                visible: dlg.current === null
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: Theme.textBright
                font.pixelSize: 13
                text: dlg.onlyDir.length > 0 ? qsTr("Aus diesem Verzeichnis wird gerade kein Projekt.")
                      : dlg.showRejected
                      ? qsTr("Gerade gibt es keinen Vorschlag. Wählen Sie mit „Anderes Verzeichnis …“ ein Verzeichnis, aus dem ein Projekt werden soll.")
                      : qsTr("Gerade gibt es keinen Vorschlag. QTmux schlägt ein Projekt vor, sobald Sitzungen in einem Git-Projekt oder in einer Gruppe arbeiten, die noch zu keinem Projekt gehören.")
            }

            Text {
                textFormat: Text.PlainText
                objectName: "sourceText"
                visible: dlg.current !== null
                Layout.fillWidth: true
                wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                color: Theme.textBright
                font.pixelSize: 13
                text: !dlg.current ? ""
                      : dlg.current.source === "group"
                        ? (dlg.joining ? qsTr("Die Gruppe „%1“ passt zu einem Projekt, das es schon gibt.")
                                       : qsTr("Die Gruppe „%1“ kann ein Projekt werden.")).arg(dlg.current.groupName)
                        : dlg.onRequestOnly
                        ? qsTr("Aus %1 kann ein Projekt werden. Das Verzeichnis gehört zu keinem Git-Projekt.")
                              .arg(dlg.current.dirs.length > 0 ? dlg.prettyPath(dlg.current.dirs[0].path) : "")
                        : qsTr("QTmux hat in %1 ein Git-Projekt erkannt.")
                              .arg(dlg.current.dirs.length > 0 ? dlg.prettyPath(dlg.current.dirs[0].path) : "")
            }

            DialogCheck {
                id: joinCheck
                objectName: "joinCheck"
                visible: dlg.current !== null && (dlg.current.joinProjectId || "").length > 0
                Layout.fillWidth: true
                wrap: true
                checked: dlg.joinOn
                onToggled: dlg.joinOn = checked
                text: qsTr("Zum vorhandenen Projekt „%1“ hinzufügen, statt ein neues anzulegen").arg(dlg.current ? dlg.current.joinProjectName || "" : "")
            }

            Text {
                textFormat: Text.PlainText
                objectName: "nameOnlyText"
                visible: joinCheck.visible && dlg.current.joinNameOnly === true
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: Theme.muted
                font.pixelSize: 12
                text: qsTr("Nur der Name passt; kein Verzeichnis dieser Auswahl gehört bisher dorthin. Ohne das Häkchen entsteht ein zweites Projekt.")
            }

            // Oben: Weiter unten könnte es hinausgerollt sein, bevor der Mensch es gelesen hat.
            FirstSetupNote {
                objectName: "firstSetupNote"
                visible: enforces && dlg.current !== null && !dlg.joining
            }

            // Name und Kürzel nebeneinander (Kürzel 64 px, Abstand 10).
            RowLayout {
                visible: dlg.current !== null && dlg.fieldsShown
                Layout.fillWidth: true
                spacing: 10
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 4
                    Text { textFormat: Text.PlainText; text: qsTr("Name"); color: Theme.muted; font.pixelSize: 12 }
                    DialogField {
                        id: nameField
                        objectName: "nameField"
                        Layout.fillWidth: true
                        focus: true
                        KeyNavigation.tab: shortField
                    }
                }
                ColumnLayout {
                    objectName: "shortColumn"
                    // Layouts füllen als Kind von selbst die Breite; das Kürzel bleibt 64 px (Entwurf).
                    Layout.fillWidth: false
                    // Breiter nur, wenn es die Beschriftung ist (englisch „Short name“); sonst ragte das
                    // Feld über den Rand des Dialogs.
                    Layout.preferredWidth: Math.max(64, Math.ceil(shortLabel.implicitWidth))
                    spacing: 4
                    Text { id: shortLabel; textFormat: Text.PlainText; text: qsTr("Kürzel"); color: Theme.muted; font.pixelSize: 12 }
                    DialogField {
                        id: shortField
                        objectName: "shortField"
                        Layout.fillWidth: true
                        maximumLength: 4
                    }
                }
            }

            ColumnLayout {
                visible: dlg.current !== null
                Layout.fillWidth: true
                spacing: 4
                Text { textFormat: Text.PlainText; text: qsTr("Verzeichnisse"); color: Theme.muted; font.pixelSize: 12 }
                Text {
                    textFormat: Text.PlainText
                    visible: dlg.current !== null && dlg.current.dirs.length === 0
                    text: qsTr("Keine")
                    color: Theme.textBright
                    font.pixelSize: 13
                }
                ListView {
                    objectName: "dirList"
                    cacheBuffer: 100000    // alle Zeilen anlegen: Tab erreicht nur, was es gibt
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(contentHeight, 19 * 4)
                    visible: count > 0
                    clip: true
                    interactive: contentHeight > height
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar { policy: dirList.interactive ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff }
                    id: dirList
                    model: dlg.current ? dlg.current.dirs : []
                    delegate: DialogCheck {
                        required property var modelData
                        objectName: "dirCheck"
                        required property int index
                        row: index
                        width: ListView.view.width - (dirList.interactive ? 10 : 0)
                        elideMode: Text.ElideMiddle
                        checked: dlg.dirOn[modelData.path] === true
                        onToggled: dlg.dirOn = dlg.toggle(dlg.dirOn, modelData.path, checked)
                        text: dlg.prettyPath(modelData.path) + "  ·  "
                              + (dlg.onRequestOnly ? qsTr("Verzeichnis")
                                 : modelData.worktree ? qsTr("Worktree") : qsTr("Git-Wurzel"))
                    }
                }
            }

            ColumnLayout {
                visible: dlg.current !== null
                Layout.fillWidth: true
                spacing: 4
                Text { Layout.fillWidth: true; wrapMode: Text.Wrap; textFormat: Text.PlainText; text: qsTr("Sitzungen, die dazugehören würden"); color: Theme.muted; font.pixelSize: 12 }
                Text {
                    textFormat: Text.PlainText
                    visible: dlg.current !== null && dlg.current.sessions.length === 0
                    text: qsTr("Keine")
                    color: Theme.textBright
                    font.pixelSize: 13
                }
                ListView {
                    id: sessionList
                    objectName: "sessionList"
                    cacheBuffer: 100000    // alle Zeilen anlegen: Tab erreicht nur, was es gibt
                    Layout.fillWidth: true
                    // Höchstens sechs Zeilen; mehr scrollt, der Dialog wächst nicht aus dem Fenster.
                    Layout.preferredHeight: Math.min(contentHeight, 19 * 6,
                                                     Math.max(19 * 2, dlg.maxBodyHeight - 420))
                    clip: true
                    interactive: contentHeight > height
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar { policy: sessionList.interactive ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff }
                    model: dlg.current ? dlg.current.sessions : []
                    delegate: DialogCheck {
                        required property var modelData
                        objectName: "sessionCheck"
                        required property int index
                        row: index
                        width: ListView.view.width - (sessionList.interactive ? 10 : 0)
                        checked: dlg.sessionOn[modelData.uid] === true
                        onToggled: dlg.sessionOn = dlg.toggle(dlg.sessionOn, modelData.uid, checked)
                        text: dlg.sessionLabel(modelData)
                    }
                }
            }

            // Grenzfälle des Vorschlags, je ein Satz. Viele Sätze scrollen (Q11).
            ListView {
                id: occasionList
                objectName: "occasionList"
                visible: count > 0
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(contentHeight, Math.max(60, Math.min(180, dlg.maxBodyHeight - 440)))
                clip: true
                spacing: 6
                cacheBuffer: 2000       // alle Sätze anlegen, sonst schätzt die Liste ihre Höhe
                interactive: contentHeight > height
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar { policy: occasionList.interactive ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff }
                model: dlg.current ? dlg.current.occasions.filter(function(k) { return dlg.occasionText(k).length > 0 }) : []
                delegate: Text {
                    textFormat: Text.PlainText
                    required property string modelData
                    objectName: "occasion"
                    width: ListView.view.width - (occasionList.interactive ? 10 : 0)
                    wrapMode: Text.WordWrap
                    color: Theme.textBright
                    font.pixelSize: 12
                    text: "• " + dlg.occasionText(modelData)
                }
            }

            Text {
                textFormat: Text.PlainText
                visible: dlg.current !== null
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: Theme.muted
                font.pixelSize: 12
                text: qsTr("Die Sitzungen bekommen noch keine Rolle. Rollen vergeben Sie danach hier im Kontextmenü oder in der Übersicht.")
            }

            // Abgelehnte Vorschläge (nur über Menü und Befehlspalette).
            ColumnLayout {
                objectName: "rejectedBox"
                visible: dlg.showRejected && dlg.rejected.length > 0
                Layout.fillWidth: true
                spacing: 4
                Text { Layout.fillWidth: true; wrapMode: Text.Wrap; textFormat: Text.PlainText; text: qsTr("Nicht mehr vorgeschlagen"); color: Theme.muted; font.pixelSize: 12 }
                ListView {
                    id: rejectedList
                    objectName: "rejectedList"
                    Layout.fillWidth: true
                    // Höchstens drei Zeilen, bei wenig Platz zwei; mehr scrollt (Q11).
                    Layout.preferredHeight: Math.min(contentHeight, 32 * (dlg.maxBodyHeight > 560 ? 3 : 2))
                    clip: true
                    spacing: 4
                    interactive: contentHeight > height
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar { policy: rejectedList.interactive ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff }
                    model: dlg.rejected
                    delegate: RowLayout {
                        id: rejRow
                        required property string modelData
                        width: ListView.view.width - (rejectedList.interactive ? 10 : 0)
                        spacing: 8
                        Text {
                            textFormat: Text.PlainText
                            Layout.fillWidth: true
                            text: dlg.rejectedText(rejRow.modelData)
                            color: Theme.textBright
                            font.pixelSize: 13
                            elide: Text.ElideMiddle
                        }
                        UpdateButton {
                            objectName: "unrejectButton"
                            role: "Secondary"; singleHeight: 28; wrapText: true
                            Layout.maximumWidth: rejRow.width / 2
                            text: qsTr("Wieder vorschlagen")
                            onClicked: dlg.unreject(rejRow.modelData)
                        }
                    }
                }
            }

            // Über Menü und Befehlspalette: ein Projekt aus einem beliebigen Verzeichnis (Z2).
            UpdateButton {
                objectName: "otherDirButton"
                visible: dlg.showRejected
                role: "Secondary"
                singleHeight: 28
                wrapText: true
                Layout.maximumWidth: dlg.availableWidth
                text: qsTr("Anderes Verzeichnis …")
                onClicked: dlg.chooseFolderRequested()
            }
        }

        // Eigene Fläche statt im rollenden Teil: Eine neue Meldung ist zu sehen, bevor der nächste
        // Klick wirkt, auch in einem niedrigen Fenster.
        DialogBody {
            objectName: "messages"
            messageArea: true
            visible: dlg.errorText.length > 0
            Layout.minimumHeight: Math.min(implicitHeight, 28)
            Text {
                textFormat: Text.PlainText
                objectName: "errorText"
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: Theme.danger
                font.pixelSize: 12
                text: dlg.errorText
            }
        }

        // Passen die Knöpfe nicht nebeneinander (schmales Fenster), stehen sie untereinander;
        // sonst hielte die Zeile den ganzen Inhalt breiter als den Dialog (Q11).
        GridLayout {
            id: buttonRow
            readonly property bool stacked: dlg.availableWidth
                < createButton.implicitWidth + 2 * columnSpacing
                  + (laterButton.visible ? laterButton.implicitWidth : 0)
                  + (neverButton.visible ? neverButton.implicitWidth : 0)
            Layout.fillWidth: true
            Layout.topMargin: 4
            columnSpacing: 8
            rowSpacing: 8
            columns: buttonRow.stacked ? 1 : 4
            Item { visible: !buttonRow.stacked; Layout.fillWidth: true }
            UpdateButton {
                id: neverButton
                objectName: "neverButton"
                Layout.fillWidth: buttonRow.stacked
                visible: dlg.current !== null && !dlg.cancelOnly
                singleHeight: 28
                wrapText: true
                enabled: !dlg.settling
                text: qsTr("Nicht mehr vorschlagen")
                onClicked: dlg.never()
            }
            UpdateButton {
                id: laterButton
                objectName: "laterButton"
                Layout.fillWidth: buttonRow.stacked
                visible: dlg.current !== null
                singleHeight: 28
                wrapText: true
                enabled: dlg.cancelOnly || !dlg.settling   // „Abbrechen“ bleibt frei
                text: dlg.cancelOnly ? qsTr("Abbrechen") : qsTr("Später")
                onClicked: dlg.later()
            }
            UpdateButton {
                id: createButton
                objectName: "createButton"
                Layout.fillWidth: buttonRow.stacked
                role: "Primary"
                singleHeight: 28
                wrapText: true
                text: !dlg.current ? qsTr("Schließen") : dlg.joining ? qsTr("Hinzufügen") : qsTr("Projekt anlegen")
                enabled: dlg.current ? dlg.canCreate && !dlg.settling : true
                onClicked: dlg.current ? dlg.createProject() : dlg.close()
            }
        }
    }

    onOpened: {
        if (dlg.focusTarget === joinCheck) joinCheck.forceActiveFocus()
        else if (dlg.current) { nameField.forceActiveFocus(); nameField.selectAll() }
        else createButton.forceActiveFocus()
    }
}
