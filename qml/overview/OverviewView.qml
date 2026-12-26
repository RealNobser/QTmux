import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Shapes
import QTmux

// Die Übersicht (QTMUX-168, Stufe 3, Entwurf Tafel 4): eigene Ansicht anstelle der
// Terminalfläche. Die Terminals laufen darunter unverändert weiter; die Übersicht liegt nur
// darüber und wird beim Schließen ganz abgebaut (Loader in Main.qml).
//
// Lesen über `overview` (RoleOverview), Aufträge und „Wartet auf Sie“ über `board` (TaskBoard,
// darf fehlen). Den Aufbau ändert sie nicht selbst: Jeder Handgriff daran endet im Dialog „Rolle
// und Zugehörigkeit“ (`dialogRequested`). Freigaben und Ausnahmen entscheidet der Mensch dagegen
// aus dem Seitenfeld heraus im Dialog (`reviewRequested`). Der Klick auf eine Karte öffnet das Terminal
// (`sessionOpenRequested`). Esc wirkt in Stufen: Ziehen, ausgeklapptes Seitenfeld, Filter, Schließen.
FocusScope {
    id: ovRoot
    required property RoleOverview overview
    property var board: null
    property string monoFamily: "monospace"
    property bool createProjectEnabled: false

    signal closeRequested()
    signal sessionOpenRequested(int sessionId)
    signal dialogRequested(string uid, string nodeKind, string nodeId, string role)
    signal createProjectRequested()
    signal taskCloseRequested(string node, int number)   // „Beenden …“ an einem Auftrag
    signal reviewRequested(string key)   // Eintrag von „Wartet auf Sie“
    // Familien-Ebene (`FamilyDialog`): anlegen, umbenennen, Projekt zuordnen. Ohne die Freigabe
    // des Einbinders stehen die Handgriffe nicht da.
    property bool familyEnabled: false
    signal familyCreateRequested()
    signal familyRenameRequested(string familyId)
    signal familyAssignRequested(string familyId)
    signal familyMenuRequested(string familyId)     // Rechtsklick oder Menütaste am Rahmen
    signal projectMoveRequested(string projectId, string familyId)   // Karte abgelegt; "" = heraus
    // Sagt beim Ziehen einer Projektkarte, was das Loslassen bedeutet (`planMove`); ändert nichts.
    property FamilySetup familySetup: null
    // Woran ein mit der Tastatur geöffnetes Menü hängt (null = an der Maus). Gilt nur während des Signals.
    property Item menuAnchor: null
    function openMenu(kind, id, anchor) {
        menuAnchor = anchor
        if (kind === "family") familyMenuRequested(id)
        else projectMenuRequested(id)
        menuAnchor = null
    }
    // Menütaste oder Umschalt+F10 auf etwas in Karte oder Rahmen; wahr = verbraucht.
    function menuKey(e, kind, id) {
        if (e.key !== Qt.Key_Menu && !(e.key === Qt.Key_F10 && (e.modifiers & Qt.ShiftModifier))) return false
        openMenu(kind, id, Window.activeFocusItem)
        return true
    }
    signal projectFamilyRequested(string projectId, string familyId, string projectName)
    property bool settingsEnabled: false
    signal projectSettingsRequested(string projectId)
    signal familySetRequested(string familyId)
    signal projectMenuRequested(string projectId)   // Rechtsklick auf die Karte

    // --- Daten ------------------------------------------------------------------------
    // 🔑 Ändert sich EIN Eintrag eines Array-Modells, baut der Repeater ALLE Delegates neu (gemessen:
    // measureRepeaterRebuildsAllOnOneChange): Die Fläche wird kurz niedriger, springt nach oben, und der Fokus ist fort.
    // Listen, deren Einträge sich im Betrieb ändern, hängen hier darum an `KeyedListModel` (QTMUX-220).
    // Trotzdem übernimmt die Übersicht nichts, solange gezogen oder gerollt wird oder der Dialog offen ist: Die Karte unter
    // der Maus könnte verschwinden oder verrutschen. Was in der Zeit auflief, kommt danach als ein Schritt. Ein
    // inhaltsgleicher Stand wird gar nicht erst zugewiesen; das spart nur das Neurechnen der Bindungen.
    property bool dialogOpen: false
    readonly property bool scrolling: flick.moving || flickBar.pressed || panel.scrolling
    readonly property bool frozen: dragging || dialogOpen || scrolling
    // Beide Flächen behalten bei einer Änderung ihre Stelle.
    function keepPlace(change) { panel.keepPlace(() => keeper.keep(change)) }
    ScrollKeeper { id: keeper; area: flick }
    property int boardRev: 0
    property bool boardStale: false
    property var st: ({})
    property string stJson: ""
    property bool stStale: false
    // Wie oft der gezeigte Stand wirklich ersetzt wurde (für Tests und Messung).
    property int rebuilds: 0
    function refresh() {
        if (frozen) { stStale = true; return }
        stStale = false
        const s = overview.structure()
        const j = JSON.stringify(s)
        if (j === stJson) return
        stJson = j
        keepPlace(() => { st = s })
        rebuilds++
    }
    function boardTick() {
        if (frozen) { boardStale = true; return }
        boardStale = false
        keepPlace(() => { boardRev++ })
    }
    onFrozenChanged: if (!frozen) { if (stStale) refresh(); if (boardStale) boardTick() }
    Connections {
        target: ovRoot.overview
        function onChanged() { ovRoot.refresh() }
    }
    Connections {
        target: ovRoot.board
        ignoreUnknownSignals: true
        function onWaitingChanged() { ovRoot.boardTick() }
    }
    Component.onCompleted: { refresh(); boardTick() }
    onBoardChanged: boardTick()
    readonly property var missing: board && board.notLoaded ? board.notLoaded : ({})
    readonly property bool structureMissing: (missing.structure || "").length > 0
    readonly property bool empty: (st.families || []).length === 0 && (st.projects || []).length === 0

    function stageText(t) {
        switch (t.state) {
        case "assigned": return qsTr("beauftragt")
        case "in-progress": return qsTr("in Arbeit")
        case "in-review": return qsTr("zur Prüfung")
        case "rework": return qsTr("Nachbesserung")
        case "approved": return qsTr("freigegeben")
        case "release-approved": return qsTr("darf ausliefern")
        }
        return qsTr("Stand unbekannt")
    }
    function tileOf(entry) {
        boardRev
        if (!board || entry.id < 0) return null
        const t = board.tileFor(entry.id)
        return t && t.hasTask ? t : null
    }
    function taskLine(entry) {
        const t = tileOf(entry)
        return t ? t.taskId + " · " + stageText(t) : ""
    }
    // P8, R8: Auf wen eine Auslieferung wartet, sagt allein der Kern (`tileFor`: waitsForYou,
    // waitsForOthers, releaseBy); hier gibt es keine zweite Regel. Auch ein mit „Später“
    // ausgeblendeter Eintrag zählt.
    // Aus dem Auftragsbuch, nicht aus den Kacheln: Die zeigen je Sitzung nur einen Auftrag und
    // keinen, den niemand mehr führt.
    function tasksOf(kind, id) {
        boardRev
        if (!board) return []
        return board.openTasks(kind, id).map(t => Object.assign({}, t, {
            who: t.sid >= 0 ? "#" + t.sid : qsTr("niemand"),
            stateText: t.waitsForYou ? qsTr("freigegeben · wartet auf Sie")
                     : t.state === "in-review" ? qsTr("zur Prüfung · %1 von %2").arg(t.passed).arg(t.gateCount)
                     : stageText(t)
        }))
    }
    // Knoten, deren Aufträge die Seitenfelder zählen.
    function allTasks() {
        let ts = []
        const fs = st.families || []
        for (let i = 0; i < fs.length; ++i) ts = ts.concat(tasksOf("family", fs[i].id))
        const ps = allProjects()
        for (let i = 0; i < ps.length; ++i) ts = ts.concat(tasksOf("project", ps[i].id))
        return ts
    }
    function allProjects() {
        let ps = (st.projects || []).slice()
        const fs = st.families || []
        for (let i = 0; i < fs.length; ++i) ps = ps.concat(fs[i].projects)
        return ps
    }
    readonly property var pendingReviews: {
        boardRev; st
        const out = []
        const ts = allTasks()
        for (let k = 0; k < ts.length; ++k) {
            if (ts[k].state === "in-review")
                // Der Titel nicht über `arg`: Ein „%2“ darin nähme die Zahl an sich.
                out.push({ taskId: ts[k].taskId, node: ts[k].node, number: ts[k].number, text: ts[k].title + " · "
                           + (ts[k].gateCount === 1 ? qsTr("%1 von 1 Prüfschritt bestanden").arg(ts[k].passed)
                                                    : qsTr("%1 von %2 Prüfschritten bestanden").arg(ts[k].passed).arg(ts[k].gateCount)) })
        }
        return out
    }
    // Prüfschritte eines Auftrags mit Namen statt Kennungen; hängt an Buch und Aufbau.
    function checksOf(node, number) {
        boardRev; st
        const c = board && board.checks ? board.checks(node, number) : null
        if (!c || !c.ok) return []
        return c.steps.map(s => Object.assign({}, s, { who: s.by.map(uid => overview.session(uid).label || qsTr("Sitzung läuft nicht")) }))
    }
    readonly property var pendingOthers: {
        boardRev; st
        const out = []
        const ts = allTasks()
        for (let k = 0; k < ts.length; ++k) {
            // Nachbesserung P8: die freigebende Stelle aus dem Kern (Kachel `releaseBy`), nicht
            // aus der Projektzeile, die eine eigene Regel hatte.
            if (ts[k].waitsForOthers)
                out.push({ taskId: ts[k].taskId, node: ts[k].node, number: ts[k].number,
                           text: qsTr("%1 · Freigabe durch %2").arg(ts[k].title).arg(ts[k].releaseBy.join(", ")) })
        }
        return out
    }
    readonly property string topLabel: {
        const fs = st.families || []
        for (let i = 0; i < fs.length; ++i)
            for (let k = 0; k < fs[i].sessions.length; ++k)
                if (fs[i].sessions[k].role === "meta-coordinator") return fs[i].sessions[k].label
        return ""
    }

    // --- Filter -----------------------------------------------------------------------
    property string filterText: ""
    function hay(s) {
        return (s.title + " " + s.roleName + " " + s.role + " " + s.uid + " #" + s.id).toLowerCase()
    }
    function matches(s) {
        const f = filterText.trim().toLowerCase()
        return f.length === 0 || hay(s).indexOf(f) >= 0
    }
    function projectNameMatches(p) {
        const f = filterText.trim().toLowerCase()
        // Der Name der Familie zählt mit: Wer nach ihr filtert, will alles in ihr sehen.
        return f.length === 0 || (p.name + " " + p.shortName + " " + (p.familyName || "")).toLowerCase().indexOf(f) >= 0
    }
    // Passt der Name des Projekts bzw. der Familie, stehen alle ihre Sitzungen da. Sonst zeigte
    // „Rolle zuweisen …“ (filtert auf den Knoten) eine Karte ohne eine einzige Sitzung.
    function matchesIn(s, p) { return projectNameMatches(p) || matches(s) }
    function matchesInFamily(s, f) { return f.name.toLowerCase().indexOf(filterText.trim().toLowerCase()) >= 0 || matches(s) }
    function projectVisible(p) {
        if (projectNameMatches(p)) return true
        const all = [].concat(p.coordinators, p.doers, p.checkers, p.others)
        for (let i = 0; i < all.length; ++i) if (matches(all[i])) return true
        return false
    }
    function familyVisible(f) {
        const q = filterText.trim().toLowerCase()
        if (q.length === 0 || f.name.toLowerCase().indexOf(q) >= 0) return true
        for (let i = 0; i < f.sessions.length; ++i) if (matches(f.sessions[i])) return true
        for (let k = 0; k < f.projects.length; ++k) if (projectVisible(f.projects[k])) return true
        return false
    }

    // --- Einklappen --------------------------------------------------------------------
    property var collapsedKeys: ({})
    property int collapsedRev: 0
    function isCollapsed(key) { collapsedRev; return collapsedKeys[key] === true }
    function toggleCollapsed(key) {
        keeper.release()
        collapsedKeys[key] = !collapsedKeys[key]
        collapsedRev++
    }
    function allKeys() {
        const keys = []
        const fs = st.families || []
        for (let i = 0; i < fs.length; ++i) keys.push("family:" + fs[i].id)
        const ps = allProjects()
        for (let k = 0; k < ps.length; ++k) keys.push("project:" + ps[k].id)
        return keys
    }
    readonly property bool allCollapsed: {
        collapsedRev
        const keys = allKeys()
        if (keys.length === 0) return false
        for (let i = 0; i < keys.length; ++i) if (collapsedKeys[keys[i]] !== true) return false
        return true
    }
    function setAllCollapsed(on) {
        keeper.release()
        const keys = allKeys()
        const c = {}
        for (let i = 0; i < keys.length; ++i) c[keys[i]] = on
        collapsedKeys = c
        collapsedRev++
    }

    // --- Zoom (50–150 %) ---------------------------------------------------------------
    property real zoom: 1.0
    // Linie „steuert“: nach der Skalierung mindestens ein Bildpunkt (bei 50 % sonst ein halber).
    readonly property real hairline: 1 / Math.min(1, zoom)
    function setZoom(z) { keeper.release(); zoom = Math.max(0.5, Math.min(1.5, Math.round(z * 10) / 10)) }

    // --- Schmale Fläche (R9) ------------------------------------------------------------
    // Das Hauptfenster hat keine Mindestbreite, und die Seitenleiste nimmt bis zu 420 px. Unter
    // 720 px bliebe neben dem festen Seitenfeld weniger als eine Karte. Dann liegt „Wartet auf
    // Sie“ ausklappbar ÜBER der Fläche (Knopf mit Zahl in der Leiste), und die Werkzeugleiste
    // hat zwei Zeilen. Getestet bis 320 px.
    readonly property bool narrow: width < 720
    property bool panelOpen: false
    onNarrowChanged: panelOpen = false

    // --- Ziehen -------------------------------------------------------------------------
    property bool dragging: false
    property bool dragCancelled: false
    property string dragKind: ""        // "session" | "role" | "project"
    property string dragUid: ""         // bei "project" dessen Kennung
    property string dragFamily: ""      // bei "project": die Familie, aus der es kommt
    property string dragRole: ""
    property string dragLabel: ""
    property bool dragForbidden: false
    property Item hoverTarget: null
    property string hoverText: ""
    function beginDrag(kind, uid, role, label, p) {
        dragKind = kind
        dragUid = uid
        dragRole = role
        dragLabel = label
        dragFamily = ""
        if (kind === "project") {
            const p = allProjects().find(x => x.id === uid)
            dragFamily = p ? p.familyId || "" : ""
        }
        dragCancelled = false
        dragForbidden = false
        keeper.release()
        ghost.x = p.x - ghost.width / 2
        ghost.y = p.y - ghost.height / 2
        dragging = true
        ovRoot.forceActiveFocus()         // Esc soll das Ziehen erreichen
    }
    function moveDrag(p) {
        if (!dragging) return
        ghost.x = p.x - ghost.width / 2
        ghost.y = p.y - ghost.height / 2
    }
    function endDrag() {
        if (dragging && !dragCancelled) ghost.Drag.drop()
        dragging = false
        dragCancelled = false
        clearDrag()
    }
    function cancelDrag() {
        dragCancelled = true
        dragging = false
        clearDrag()
    }
    // Nachbesserung P7: Nach dem Ziehen bleibt nichts stehen (Ziel, Satz, Kennung, Rolle).
    // `dragCancelled` hält bis zum Loslassen, damit dieselbe Bewegung kein neues Ziehen beginnt.
    function clearDrag() {
        hover(null, false, "")
        dragKind = ""
        dragUid = ""
        dragRole = ""
        dragLabel = ""
        dragFamily = ""
    }
    // Projektkarten gehen nur, wo es etwas zum Hineinschieben gibt.
    readonly property bool projectsMovable: familyEnabled && familySetup !== null && (st.families || []).length > 0
    // {allowed, text} für das Ablegen der gezogenen Karte in dieser Familie ("" = heraus).
    function familyDropCheck(familyId) {
        const p = familySetup ? familySetup.planMove(dragUid, familyId) : { ok: false, error: "" }
        if (!p.ok) return { allowed: false, text: qsTr("Nicht möglich: %1").arg(p.error) }
        return { allowed: true, text: qsTr("Loslassen: %1").arg(p.summary)
                                      + (p.affected ? " " + qsTr("Vorher sehen Sie, was sich für offene Aufträge ändert.")
                                         : p.blocked.length > 0 ? " " + qsTr("Vorher sehen Sie die Folgen.") : "") }
    }
    // Die Maus ging verloren (Fenster verliert den Fokus, Popup, Wegnahme durch das System):
    // wie Esc, und auch der Merker für das Loslassen geht weg.
    function dragLost() {
        if (dragging) cancelDrag()
        dragCancelled = false
    }
    function hover(target, allowed, text) {
        hoverTarget = target
        hoverText = target !== null ? text : ""
        dragForbidden = target !== null && !allowed
    }

    // --- Handgriffe ----------------------------------------------------------------------
    function openSession(entry) {
        if (entry.id >= 0) ovRoot.sessionOpenRequested(entry.id)
    }
    function requestDialog(uid, kind, nodeId, role) {
        ovRoot.dialogRequested(uid, kind, nodeId, role)
    }

    // Filter setzen: über das Feld, damit Feld und Zustand nie auseinanderlaufen (P10; vorher
    // setzte „Rolle zuweisen …“ nur `filterText`, das Feld blieb leer und Esc schloss sofort).
    function setFilter(t) { filter.text = t }

    // Tab beginnt an der Wurzel und geht durch Leiste, Karten und Seitenfeld. Ohne diese Zeile
    // reicht Qt die Taste ans Fenster weiter, und der erste Halt wäre die Hauptleiste. Vom
    // letzten Halt holt die Fokus-Wache zurück.
    activeFocusOnTab: true

    // Esc in Stufen: erst ein Ziehen abbrechen, dann das ausgeklappte Seitenfeld, dann einen Filter löschen, dann schließen.
    Keys.onEscapePressed: (e) => {
        if (ovRoot.dragging) ovRoot.cancelDrag()
        else if (ovRoot.narrow && ovRoot.panelOpen) ovRoot.panelOpen = false
        else if (ovRoot.filterText.length > 0) ovRoot.setFilter("")
        else ovRoot.closeRequested()
        e.accepted = true
    }

    Rectangle { anchors.fill: parent; color: Theme.bgMain }
    // Klicks und Mausrad nie an die Terminals darunter durchreichen.
    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onWheel: (w) => w.accepted = true }

    component ToolBtn: Rectangle {
        id: tb
        property string text: ""
        property bool chevron: false
        signal clicked()
        implicitHeight: 28
        // Der Einbinder deckelt die Breite; langer Text kürzt (der Name steht für Hilfsmittel
        // weiter ganz in Accessible.name).
        property real maxWidth: 100000
        implicitWidth: Math.min(maxWidth, Math.ceil(lbl.implicitWidth) + (chevron ? 16 : 0) + 20)
        radius: 6
        color: !enabled ? Theme.bgMain : ma.pressed ? Theme.sidebarSelected : ma.containsMouse ? Theme.sidebarHover : Theme.bgMain
        border.color: activeFocus ? Theme.accent : Theme.border
        opacity: enabled ? 1.0 : 0.45
        activeFocusOnTab: enabled
        Accessible.role: Accessible.Button
        Accessible.name: text
        Keys.onSpacePressed: tb.clicked()
        Keys.onReturnPressed: tb.clicked()
        Row {
            id: row
            anchors.centerIn: parent
            spacing: 6
            Shape {
                visible: tb.chevron
                width: 10; height: 10
                anchors.verticalCenter: parent.verticalCenter
                preferredRendererType: Shape.CurveRenderer
                ShapePath {
                    strokeColor: Theme.textBright
                    strokeWidth: 1.6
                    fillColor: "transparent"
                    capStyle: ShapePath.RoundCap
                    PathSvg { path: "M6.5 2 L3.5 5 L6.5 8" }
                }
            }
            Text {
                id: lbl
                width: Math.min(Math.ceil(implicitWidth), tb.width - 20 - (tb.chevron ? 16 : 0))
                elide: Text.ElideRight
                textFormat: Text.PlainText
                text: tb.text; color: Theme.textBright; font.pixelSize: 12
            }
        }
        MouseArea { id: ma; anchors.fill: parent; hoverEnabled: true; enabled: tb.enabled; onClicked: tb.clicked() }
    }

    // --- Werkzeugleiste ------------------------------------------------------------------
    Rectangle {
        id: toolbar
        anchors.left: parent.left
        anchors.right: parent.right
        height: ovRoot.narrow ? 84 : 48
        color: Theme.bgSidebar
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
        RowLayout {
            id: leadRow
            x: 12
            width: ovRoot.narrow ? parent.width - 24 : implicitWidth
            height: 48
            spacing: 10
            ToolBtn {
                objectName: "backButton"
                text: qsTr("Terminals")
                chevron: true
                maxWidth: toolbar.width * (ovRoot.narrow ? 0.35 : 0.2)
                onClicked: ovRoot.closeRequested()
            }
            Text {
                text: qsTr("Übersicht")
                visible: toolbar.width >= 600
                Layout.preferredWidth: Math.min(Math.ceil(implicitWidth), toolbar.width * 0.15)
                elide: Text.ElideRight
                color: Theme.textBright
                font.pixelSize: 14
                font.bold: true
                Layout.rightMargin: 8
            }
            Item { visible: ovRoot.narrow; Layout.fillWidth: true }
            ToolBtn {
                objectName: "panelToggle"
                visible: ovRoot.narrow
                readonly property int count: panel.entries.length
                text: count > 0 ? qsTr("Wartet auf Sie (%1)").arg(count) : qsTr("Wartet auf Sie")
                maxWidth: toolbar.width * 0.4
                onClicked: ovRoot.panelOpen = !ovRoot.panelOpen
            }
        }
        RowLayout {
            x: ovRoot.narrow ? 12 : leadRow.x + leadRow.width + 10
            y: ovRoot.narrow ? 40 : 0
            width: parent.width - 12 - x
            height: ovRoot.narrow ? 40 : 48
            spacing: ovRoot.narrow ? 6 : 10
            Item { visible: !ovRoot.narrow; Layout.fillWidth: true }
            TextField {
                id: filter
                objectName: "filterField"
                // Gibt als Einziges in der Leiste nach, damit die Knöpfe rechts im Fenster bleiben.
                Layout.fillWidth: true
                Layout.preferredWidth: 260
                Layout.maximumWidth: ovRoot.narrow ? 100000 : 260
                Layout.minimumWidth: 60
                implicitHeight: 28
                placeholderText: qsTr("Filtern: Name, Rolle, Kennung …")
                placeholderTextColor: Theme.muted
                color: Theme.textBright
                font.pixelSize: 12
                leftPadding: 8
                background: Rectangle {
                    radius: 6
                    color: Theme.bgMain
                    border.color: filter.activeFocus ? Theme.accent : Theme.border
                }
                onTextChanged: ovRoot.filterText = text
                Keys.onEscapePressed: (e) => {
                    if (text.length > 0) { text = ""; e.accepted = true }
                    else e.accepted = false
                }
            }
            RowLayout {
                spacing: 4
                ToolBtn {
                    objectName: "zoomOut"
                    text: "−"
                    maxWidth: 40
                    enabled: ovRoot.zoom > 0.5
                    Accessible.name: qsTr("Verkleinern")
                    onClicked: ovRoot.setZoom(ovRoot.zoom - 0.1)
                }
                Text {
                    objectName: "zoomLabel"
                    Layout.preferredWidth: Math.max(40, Math.min(Math.ceil(implicitWidth), ovRoot.narrow ? 48 : 72))
                    elide: Text.ElideRight
                    horizontalAlignment: Text.AlignHCenter
                    textFormat: Text.PlainText
                    text: qsTr("%1 %").arg(Math.round(ovRoot.zoom * 100))
                    color: Theme.textBright
                    font.pixelSize: 12
                }
                ToolBtn {
                    objectName: "zoomIn"
                    text: "+"
                    maxWidth: 40
                    enabled: ovRoot.zoom < 1.5
                    Accessible.name: qsTr("Vergrößern")
                    onClicked: ovRoot.setZoom(ovRoot.zoom + 0.1)
                }
            }
            ToolBtn {
                objectName: "collapseAll"
                text: ovRoot.allCollapsed ? qsTr("Alles ausklappen") : qsTr("Alles einklappen")
                maxWidth: toolbar.width * (ovRoot.narrow ? 0.26 : 0.22)
                enabled: !ovRoot.empty
                onClicked: ovRoot.setAllCollapsed(!ovRoot.allCollapsed)
            }
        }
    }

    // --- Fläche ---------------------------------------------------------------------------
    Flickable {
        id: flick
        objectName: "canvas"
        anchors.top: toolbar.bottom
        anchors.left: parent.left
        anchors.right: ovRoot.narrow ? parent.right : panel.left
        anchors.bottom: parent.bottom
        clip: true
        contentWidth: width
        contentHeight: canvas.implicitHeight * ovRoot.zoom + 40
        boundsBehavior: Flickable.StopAtBounds
        interactive: !ovRoot.dragging
        ScrollBar.vertical: ScrollBar { id: flickBar; onPressedChanged: keeper.release() }

        Item {
            id: canvas
            objectName: "canvasContent"
            width: (flick.width - 48) / ovRoot.zoom
            x: 24
            y: 20
            implicitHeight: canvasCol.implicitHeight
            scale: ovRoot.zoom
            transformOrigin: Item.TopLeft
            readonly property int columns: width > 820 ? 2 : 1

            ColumnLayout {
                id: canvasCol
                width: parent.width
                spacing: 16

                // „Ohne Projekt“ (Ziel beim Ziehen: aus dem Projekt nehmen) und Legende.
                Item {
                    id: tray
                    objectName: "trayUnassigned"
                    Layout.fillWidth: true
                    implicitHeight: trayRow.implicitHeight + 8
                    implicitWidth: 0
                    property string dropText: ""
                    property bool dropAllowed: false
                    DashedFrame {
                        anchors.fill: parent
                        anchors.margins: -4
                        visible: tray.dropText.length > 0
                        radius: 6
                        color: tray.dropAllowed ? Theme.accent : Theme.danger
                    }
                    // Umbrechend (Flow), damit eine schmale Fläche nichts unter das Seitenfeld schiebt.
                    Flow {
                        id: trayRow
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 8
                        Text { width: Math.min(Math.ceil(implicitWidth), trayRow.width); elide: Text.ElideRight
                               text: qsTr("Ohne Projekt"); color: Theme.textBright; font.pixelSize: 12; font.bold: true
                               height: 26; verticalAlignment: Text.AlignVCenter }
                        Text {
                            width: Math.min(Math.ceil(implicitWidth), trayRow.width)
                            elide: Text.ElideRight
                            text: tray.dropText.length > 0 ? tray.dropText : qsTr("zum Zuordnen in ein Projekt ziehen")
                            textFormat: Text.PlainText
                            color: tray.dropText.length > 0 && !tray.dropAllowed ? Theme.danger : Theme.muted
                            font.pixelSize: 12
                            height: 26; verticalAlignment: Text.AlignVCenter
                        }
                            Repeater {
                                model: KeyedListModel { keys: ["uid"]; items: (ovRoot.st.unassigned || []).concat(ovRoot.st.orphans || []).filter(s => ovRoot.matches(s)) }
                                delegate: OverviewCard {
                                    required property var modelData
                                    entry: modelData
                                    view: ovRoot
                                    chip: true
                                    maxChipWidth: trayRow.width
                                }
                            }
                        Row {
                            visible: !ovRoot.empty
                            height: 26
                            spacing: 6
                            leftPadding: 10
                            Rectangle { width: 22; height: ovRoot.hairline; color: Theme.textBright; anchors.verticalCenter: parent.verticalCenter }
                            Text { width: Math.max(0, Math.min(Math.ceil(implicitWidth), trayRow.width - 38)); elide: Text.ElideRight
                                   text: qsTr("steuert"); color: Theme.muted; font.pixelSize: 12; anchors.verticalCenter: parent.verticalCenter }
                        }
                    }
                    DropArea {
                        anchors.fill: parent
                        keys: ["qtmux-session"]
                        onEntered: {
                            const r = ovRoot.overview.dropCheck(ovRoot.dragUid, "none", "", "")
                            tray.dropAllowed = r.allowed
                            tray.dropText = r.text
                            ovRoot.hover(tray, r.allowed, r.text)
                        }
                        onExited: { tray.dropText = ""; ovRoot.hover(null, false, "") }
                        onDropped: {
                            const ok = tray.dropAllowed
                            tray.dropText = ""
                            ovRoot.hover(null, false, "")
                            if (ok) ovRoot.requestDialog(ovRoot.dragUid, "none", "", "")
                        }
                    }
                }

                // „Rolle zuweisen“: Zeichen zum Ziehen auf eine Karte.
                Flow {
                    id: legend
                    visible: !ovRoot.empty
                    Layout.fillWidth: true
                    Layout.topMargin: -6
                    spacing: 8
                    Text { width: Math.min(Math.ceil(implicitWidth), legend.width); elide: Text.ElideRight
                           text: qsTr("Rolle zuweisen"); color: Theme.textBright; font.pixelSize: 12; font.bold: true
                           height: 26; verticalAlignment: Text.AlignVCenter }
                    Text { width: Math.min(Math.ceil(implicitWidth), legend.width); elide: Text.ElideRight
                           text: qsTr("Zeichen auf eine Karte ziehen"); color: Theme.muted; font.pixelSize: 12
                           height: 26; verticalAlignment: Text.AlignVCenter }
                    Repeater {
                        model: ["meta-coordinator", "coordinator", "worker", "reviewer", "tester"]
                        delegate: Rectangle {
                            id: roleChip
                            required property string modelData
                            objectName: "roleChip-" + modelData
                            height: 26
                            width: rcRow.implicitWidth + 18
                            radius: 13
                            color: Theme.bgMain
                            border.color: Theme.border
                            Row {
                                id: rcRow
                                anchors.centerIn: parent
                                spacing: 6
                                Item { width: 10; height: 10; anchors.verticalCenter: parent.verticalCenter
                                       RoleGlyph { role: roleChip.modelData; size: 10 } }
                                Text { width: Math.min(Math.ceil(implicitWidth), legend.width - 34); elide: Text.ElideRight
                                       textFormat: Text.PlainText
                                       text: ovRoot.overview.roleName(roleChip.modelData); color: Theme.textBright; font.pixelSize: 12 }
                            }
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: ovRoot.dragging ? (ovRoot.dragForbidden ? Qt.ForbiddenCursor : Qt.ClosedHandCursor) : Qt.OpenHandCursor
                                property point pressAt
                                onPressed: (m) => pressAt = Qt.point(m.x, m.y)
                                onPositionChanged: (m) => {
                                    const p = mapToItem(ovRoot, m.x, m.y)
                                    if (!ovRoot.dragging && !ovRoot.dragCancelled
                                        && Math.abs(m.x - pressAt.x) + Math.abs(m.y - pressAt.y) > 6)
                                        ovRoot.beginDrag("role", "", roleChip.modelData, ovRoot.overview.roleName(roleChip.modelData), p)
                                    else if (ovRoot.dragging)
                                        ovRoot.moveDrag(p)
                                }
                                onReleased: ovRoot.endDrag()
                                onCanceled: ovRoot.dragLost()
                            }
                        }
                    }
                }

                ToolBtn {
                    objectName: "createFamily"
                    visible: ovRoot.familyEnabled && !ovRoot.empty
                    text: qsTr("Familie anlegen …")
                    maxWidth: canvas.width
                    onClicked: ovRoot.familyCreateRequested()
                }

                // Leerer Zustand
                Rectangle {
                    objectName: "emptyState"
                    visible: ovRoot.empty
                    Layout.fillWidth: true
                    Layout.topMargin: 40
                    implicitHeight: emptyCol.implicitHeight + 48
                    radius: 12
                    color: "transparent"
                    DashedFrame { anchors.fill: parent; radius: 12; lineWidth: 1; color: Theme.border }
                    ColumnLayout {
                        id: emptyCol
                        anchors.centerIn: parent
                        width: Math.min(parent.width - 48, 420)
                        spacing: 10
                        Text {
                            objectName: "emptyTitle"
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.Wrap
                            text: ovRoot.structureMissing ? qsTr("Familien, Projekte und Rollen sind nicht geladen.") : qsTr("Noch keine Projekte")
                            color: Theme.textBright
                            font.pixelSize: 15
                            font.bold: true
                        }
                        Text {
                            objectName: "emptyText"
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.Wrap
                            text: ovRoot.structureMissing ? qsTr("Den Grund und was Sie tun können, nennt der rote Hinweis darüber.")
                                                          : qsTr("Ein Projekt fasst Sitzungen zusammen, die an denselben Verzeichnissen arbeiten. Danach geben Sie ihnen hier Rollen.")
                            color: Theme.muted
                            font.pixelSize: 12
                        }
                        ToolBtn {
                            objectName: "createProject"
                            // Ersetzen darf ein neuer Aufbau nur eine beschädigte oder leere Datei.
                            visible: !ovRoot.structureMissing || ovRoot.missing.renewable === true
                            Layout.alignment: Qt.AlignHCenter
                            text: qsTr("Projekt anlegen …")
                            maxWidth: emptyCol.width
                            enabled: ovRoot.createProjectEnabled
                            onClicked: ovRoot.createProjectRequested()
                        }
                    }
                }

                // Familien
                Repeater {
                    model: KeyedListModel { keys: ["id"]; items: (ovRoot.st.families || []).filter(f => ovRoot.familyVisible(f)) }
                    delegate: FamilyFrame {
                        required property var modelData
                        family: modelData
                        view: ovRoot
                        columns: canvas.columns
                        Layout.fillWidth: true
                    }
                }

                // Ziel, um ein Projekt aus seiner Familie zu nehmen; steht nur da, solange eines gezogen wird,
                // und über den Projekten ohne Familie, also unter allen Familien: nichts darüber verrutscht.
                Rectangle {
                    id: freeZone
                    objectName: "freeZone"
                    property string dropText: ""
                    property bool dropAllowed: false
                    visible: ovRoot.dragging && ovRoot.dragKind === "project" && ovRoot.dragFamily.length > 0
                    Layout.fillWidth: true
                    implicitHeight: freeText.implicitHeight + 40
                    radius: 10
                    color: "transparent"
                    DashedFrame {
                        anchors.fill: parent
                        radius: 10
                        lineWidth: freeZone.dropText.length > 0 ? 1.5 : 1
                        color: freeZone.dropText.length === 0 ? Theme.border : freeZone.dropAllowed ? Theme.accent : Theme.danger
                    }
                    Text {
                        id: freeText
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.margins: 16
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.Wrap
                        text: qsTr("Ohne Familie: hierher ziehen, um das Projekt aus der Familie zu nehmen")
                        color: freeZone.dropText.length > 0 ? Theme.textBright : Theme.muted
                        font.pixelSize: 12
                    }
                    DropArea {
                        anchors.fill: parent
                        keys: ["qtmux-project"]
                        onEntered: {
                            const r = ovRoot.familyDropCheck("")
                            freeZone.dropAllowed = r.allowed
                            freeZone.dropText = r.text
                            ovRoot.hover(freeZone, r.allowed, r.text)
                        }
                        onExited: { freeZone.dropText = ""; ovRoot.hover(null, false, "") }
                        onDropped: {
                            const ok = freeZone.dropAllowed
                            freeZone.dropText = ""
                            ovRoot.hover(null, false, "")
                            if (ok) ovRoot.projectMoveRequested(ovRoot.dragUid, "")
                        }
                    }
                }

                // Projekte ohne Familie (Entscheid 12)
                GridLayout {
                    visible: (ovRoot.st.projects || []).length > 0
                    Layout.fillWidth: true
                    columns: canvas.columns
                    columnSpacing: 24
                    rowSpacing: 24
                    Repeater {
                        model: KeyedListModel { keys: ["id"]; items: (ovRoot.st.projects || []).filter(p => ovRoot.projectVisible(p)) }
                        delegate: ProjectCard {
                            required property var modelData
                            project: modelData
                            view: ovRoot
                            Layout.fillWidth: true
                            Layout.preferredWidth: 10
                            Layout.alignment: Qt.AlignTop
                        }
                    }
                }
            }
        }
    }

    // --- Seitenfeld ---------------------------------------------------------------------
    WaitingPanel {
        id: panel
        objectName: "waitingPanel"
        anchors.top: toolbar.bottom
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        width: Math.min(300, ovRoot.width)
        visible: !ovRoot.narrow || ovRoot.panelOpen
        source: ovRoot.board
        pendingReviews: ovRoot.pendingReviews
        checksOf: function(node, number) { return ovRoot.checksOf(node, number) }
        pendingOthers: ovRoot.pendingOthers
        topLabel: ovRoot.topLabel
        monoFamily: ovRoot.monoFamily
        onReviewRequested: (key) => ovRoot.reviewRequested(key)
        onEndRequested: (node, number) => ovRoot.taskCloseRequested(node, number)
        // Der Handgriff zeigt etwas auf der Fläche; liegt das Feld darüber, macht es Platz.
        onAssignRequested: (e) => { ovRoot.panelOpen = false; ovRoot.setFilter(e.projectName || e.familyName || "") }
    }

    // Was beim Loslassen passiert bzw. warum es nicht geht, direkt unter der Maus.
    Rectangle {
        objectName: "dropHint"
        visible: ovRoot.dragging && ovRoot.hoverText.length > 0
        z: 1000
        x: Math.max(4, Math.min(ghost.x, ovRoot.width - width - 4))
        y: ghost.y + ghost.height + 6
        width: Math.min(hintText.implicitWidth + 20, 380)
        height: hintText.implicitHeight + 12
        radius: 6
        color: Theme.bgElevated
        border.color: ovRoot.dragForbidden ? Theme.danger : Theme.accent
        Text {
            id: hintText
            anchors.fill: parent
            anchors.margins: 6
            anchors.leftMargin: 10
            anchors.rightMargin: 10
            text: ovRoot.hoverText
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            color: ovRoot.dragForbidden ? Theme.danger : Theme.textBright
            font.pixelSize: 12
            font.weight: ovRoot.dragForbidden ? Font.DemiBold : Font.Normal
        }
    }

    // Nachbesserung P10: Rand-Scrollen beim Ziehen. Steht das gezogene Zeichen im Randstreifen
    // oben oder unten der Fläche, rollt sie mit (schneller, je näher am Rand). Danach wird das
    // Zeichen um einen Bruchteil eines Pixels bewegt: Qt prüft die Ablageziele nur, wenn sich
    // das gezogene Element bewegt, nicht, wenn die Fläche darunter rollt.
    readonly property real edgeBand: 36
    function edgeStep() {
        if (!dragging) return 0
        const c = flick.mapFromItem(ovRoot, ghost.x + ghost.width / 2, ghost.y + ghost.height / 2)
        if (c.x < 0 || c.x > flick.width) return 0
        if (c.y < edgeBand) return -Math.ceil((edgeBand - Math.max(0, c.y)) / 3)
        if (c.y > flick.height - edgeBand) return Math.ceil((c.y - (flick.height - edgeBand)) / 3)
        return 0
    }
    Timer {
        id: edgeScroll
        objectName: "edgeScroll"
        interval: 16
        repeat: true
        running: ovRoot.dragging
        property real nudge: 0.01
        onTriggered: {
            const step = ovRoot.edgeStep()
            if (step === 0) return
            const maxY = Math.max(0, flick.contentHeight - flick.height)
            const y = Math.max(0, Math.min(maxY, flick.contentY + step))
            if (y === flick.contentY) return
            flick.contentY = y
            nudge = -nudge
            ghost.x += nudge
        }
    }

    // Was beim Ziehen an der Maus hängt.
    Rectangle {
        id: ghost
        objectName: "dragGhost"
        visible: ovRoot.dragging
        z: 1000
        width: ghostText.width + 22
        height: 26
        radius: 13
        color: Theme.bgMain
        border.width: 1.5
        border.color: ovRoot.dragForbidden ? Theme.danger : Theme.accent
        Drag.active: ovRoot.dragging
        Drag.keys: ["qtmux-" + ovRoot.dragKind]   // qtmux-session, qtmux-role, qtmux-project
        Drag.hotSpot.x: width / 2
        Drag.hotSpot.y: height / 2
        Text {
            id: ghostText
            anchors.centerIn: parent
            width: Math.min(Math.ceil(implicitWidth), 320)
            elide: Text.ElideRight
            text: ovRoot.dragLabel
            textFormat: Text.PlainText
            color: Theme.textBright
            font.pixelSize: 12
        }
    }
}
