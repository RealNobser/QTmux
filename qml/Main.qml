import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Effects
import QtQuick.Dialogs
import QtCore
import QTmux

ApplicationWindow {
    id: window
    width: 1100
    height: 720
    // Kleiner geht es nicht: Darunter schnitte das Fenster Dialoge samt ihren Knöpfen ab. Die Breite kommt vom
    // breitesten festen Dialog (SFTP, 660) plus Rand, die Höhe ebenso (555; er steht in der Mitte unter der
    // Kopfleiste und braucht deshalb gut 610); Kopfleiste, eine Kachel und
    // ein Terminal haben darin reichlich Platz. Wer einen Dialog breiter macht, hebt das hier mit an
    // (Wächter: test_windowminimum).
    // Gibt der Bildschirm weniger her, gilt dessen nutzbare Fläche.
    readonly property int wantedMinimumWidth: 720
    readonly property int wantedMinimumHeight: 620
    property int screenRevision: 0
    readonly property size smallest: App.minimumSizeFor(window, Qt.size(wantedMinimumWidth, wantedMinimumHeight), screenRevision)
    minimumWidth: smallest.width
    minimumHeight: smallest.height
    onScreenChanged: ++screenRevision
    onVisibilityChanged: Qt.callLater(() => { ++window.screenRevision })   // erst gezeigt steht der Rahmen fest
    Connections { target: App; function onScreenAreasChanged() { ++window.screenRevision } }
    visible: true
    // Fenstertitel trägt die BUILD-ID, nicht nur den Namen (Owner-Vorgabe
    // 2026-08-05): Man muss einer laufenden Anwendung ansehen können, ob sie der
    // frisch gebaute Stand ist — im Über-Dialog allein sieht man es beim
    // Testen nicht. Format `QTmux 1.8.0+8b48a04`, bei einem Bastelstand
    // zusätzlich `-dirty` (kommt aus App.buildId).
    // „QTmux" ist Eigenname → bewusst kein qsTr.
    title: "QTmux " + App.buildId
    color: Theme.bgMain

    // Themengebundene Palette: alle (In-Window-)Basic-Controls — Dialoge, ComboBoxen,
    // Textfelder, Buttons, das typeMenu-Popup — erben diese Farben automatisch.
    palette.window: Theme.bgMain
    palette.windowText: Theme.textBright
    palette.base: Theme.bgElevated
    palette.alternateBase: Theme.bgSidebar
    palette.text: Theme.textBright
    palette.button: Theme.bgElevated
    palette.buttonText: Theme.textBright
    palette.highlight: Theme.accent
    // accentText statt hartem Weiß: ein Schema mit hellem ANSI-Blau zeichnete sonst
    // weiß auf hell (dieselbe Luminanz-Regel wie überall auf Akzentflächen).
    palette.highlightedText: Theme.accentText
    palette.mid: Theme.border
    palette.dark: Theme.border
    palette.placeholderText: Theme.textDim
    palette.toolTipBase: Theme.bgElevated
    palette.toolTipText: Theme.textBright

    property int currentRow: -1
    // Aktive (fokussierte) Session ans Model melden -> löscht deren Aufmerksamkeits-Hinweis.
    onCurrentRowChanged: sessions.setActiveRow(currentRow)

    // --- Per-Window-Layout (QTMUX-83, B1) ------------------------------------
    // Die Sidebar listet **Windows** (Tabs). Jedes Window hat SEINEN EIGENEN
    // Split-Layout-Baum (Authority: `Window::layoutJson` in C++). QML rendert immer
    // nur den Baum des AKTIVEN Windows als Live-JS-Kopie in `layout`; bei jeder
    // Strukturänderung wird sie über syncActiveTree() ins Window-Objekt zurück-
    // serialisiert. Beim Umschalten (loadWindow) sichert QML den alten Baum und lädt
    // den neuen. Knotentypen:
    //   Blatt: { paneId: int, sessionId: int }   (ein Terminal; sessionId ist STABIL)
    //   Split: { orientation: int, children: [...], sizes: [...] }
    // Blätter referenzieren Sessions per stabiler `sessionId` (nicht mehr per Zeilen-
    // index) — Umsortieren/Schließen in der Sidebar braucht damit keinen Index-Remap.
    property var layout: null
    property int nextPaneId: 1
    // Stabile ID des aktuell im Hauptbereich gerenderten Windows (-1 = keines).
    property int activeWindowId: -1
    property int activePaneId: -1
    property int paneCount: 1
    // Anker für Sidebar-Bindungen, die den aggregierten Window-Status/-Titel aus den
    // Sessions ableiten: `sessionsRevision` wird bei jeder Session-Änderung erhöht,
    // `windowsRevision` bei jeder Layout-/Fenster-Änderung. Ohne solche Anker frören die
    // in QML berechneten Window-Kacheln auf ihrem ersten Stand ein (wie groupsRevision).
    // Zähler für Bindungen (`zaehler >= 0 ? … : …`). Er läuft um, bevor er das Ende von `int` erreicht:
    // Danach wäre er negativ, und jede dieser Bindungen lieferte nur noch ihren Ersatzwert.
    function nextRevision(n) { return n < 1000000 ? n + 1 : 0 }
    property int sessionsRevision: 0
    property int windowsRevision: 0
    property var paneItems: ({})         // paneId -> TerminalItem (für Fokus + Hit-Test)
    property var activeTerminal: null
    // Ob das AKTIVE Terminal gerade eine Auswahl hat — treibt actCopy.enabled (Menü/
    // Kontextmenü „Kopieren"). Bewusst als eigene Property + Connections statt der
    // direkten Bindung `activeTerminal.hasSelection`: die Änderungsbenachrichtigung einer
    // Sub-Property eines `var`-gehaltenen QObjects propagiert in QML NICHT zuverlässig,
    // wodurch der Menüeintrag dauerhaft ausgegraut blieb (Cmd+C ging weiter, weil das
    // fokussierte Terminal die Taste selbst behandelt). Hier wird der Wert bei jedem
    // Terminal-Wechsel UND bei jedem selectionChanged des aktiven Terminals nachgeführt.
    property bool activeHasSelection: false
    // „Gibt es etwas zu kopieren?" — true, sobald IRGENDEIN Pane eine Auswahl hat, NICHT nur
    // das fokussierte (QTMUX-104-Nachbar/Copy-Bug). Ursache des sporadischen „Cmd+C kopiert
    // nichts": Nach dem Selektieren wandert der Fokus weg (anderes Pane, Statusleiste,
    // Suchfeld) → das aktive Pane hat keine Auswahl mehr, die sichtbare liegt woanders.
    // War die Bedingung nur `activeTerminal.hasSelection`, war Cmd+C dann tot.
    function refreshActiveSelection() {
        let any = (activeTerminal && activeTerminal.hasSelection) ? true : false
        if (!any)
            for (const k in paneItems) { const p = paneItems[k]; if (p && p.hasSelection) { any = true; break } }
        activeHasSelection = any
    }
    // Das Pane, aus dem kopiert werden soll: bevorzugt das aktive, sonst das erste mit Auswahl.
    function paneToCopyFrom() {
        if (activeTerminal && activeTerminal.hasSelection) return activeTerminal
        for (const k in paneItems) { const p = paneItems[k]; if (p && p.hasSelection) return p }
        return null
    }
    function copyActiveSelection() {
        const t = paneToCopyFrom()
        if (t) t.copy()
    }
    onActiveTerminalChanged: refreshActiveSelection()
    Connections {
        target: window.activeTerminal
        ignoreUnknownSignals: true
        function onSelectionChanged() { window.refreshActiveSelection() }
    }
    // Pane-Reorder per Drag (QTMUX-4): aktives Quell-Pane + aktuell überfahrenes Ziel.
    property int dragPaneId: -1
    property int dragOverPaneId: -1
    property var dragScenePt: null

    SessionModel {
        id: sessions
        // QTMUX-167, Tranche 6: Zugehörigkeit im Flyout (describeWindow) neu lesen.
        onMembershipsChanged: window.sessionsRevision = window.nextRevision(window.sessionsRevision)
    }
    // Per-Window-Layouts (QTMUX-83, Stufe 2): die künftige Sidebar-Quelle. Vorerst
    // instanziiert, aber noch NICHT verdrahtet — der Flip (Sidebar/Layout auf Windows)
    // folgt zusammenhängend. So bleibt die App auf dem alten Modell lauffähig.
    WindowModel { id: windows }
    // Reihenfolge der Seitenleiste nach Familie und Projekt (QTMUX-168). Ohne Aufbau gleich der
    // von `windows`. Nur Anzeige: MCP, Speichern und Wiederherstellen kennen allein `windows`.
    SidebarModel { id: sidebarModel; windows: windows; sessions: sessions; board: taskBoard }
    // Wird ein Fenster in einem eingeklappten Projekt aktiv, klappt dessen Weg auf.
    Connections {
        target: windows
        function onActiveRowChanged() { sidebarModel.reveal(windows.activeRow) }
    }

    // Projekt anlegen und Rollensatz (QTMUX-167/172, Stufe 2, Tranche 6). Zählt nur Vorschläge;
    // ob ein Dialog kommt, entscheidet allein der Mensch (Hinweis, Menü, Palette).
    RoleSetup {
        id: roleSetup
        sessions: sessions
        windows: windows
        onProposalsChanged: window.proposalsRevision = window.nextRevision(window.proposalsRevision)
        // Wieder eingeschaltet: sofort suchen, nicht erst beim nächsten Start.
        onSuggestModeChanged: if (suggestMode !== "never") refreshProposals()
    }
    property int proposalsRevision: 0
    // Name des ersten Vorschlags für den Hinweis in der Seitenleiste; leer = kein Hinweis. Mit
    // „nie“ gibt es ihn auf keinem Weg, auch wenn der Dialog Vorschläge gezählt hat.
    readonly property string firstProposalName: firstProposal ? firstProposal.joinProjectName || firstProposal.name : ""
    readonly property var firstProposal: {
        if (window.proposalsRevision < 0 || !roleSetup.hasProposals || roleSetup.suggestMode === "never") return null
        return roleSetup.proposals().find(x => !x.postponed && !x.dismissed) || null
    }
    function openProjectDialog(withRejected) {
        if (withRejected) roleSetup.refreshProposals()
        projectDialog.start(withRejected)
    }
    // Ohne Angabe aus der aktiven Sitzung heraus. Mit Verzeichnis nennt der Aufrufer auch die Sitzung, der es
    // gehört; ein Projektkopf hat keine.
    function openRoleSetDialog(dir, sessionId) {
        const own = dir === undefined
        const sid = own ? window.windowActiveSessionId(windows.windowById(window.activeWindowId)) : sessionId
        roleSetDialog.startFrom(own ? window.currentWorkingDir() : dir, sid >= 0 ? roleOverview.uidForId(sid) : "")
    }
    function openFamilySetDialog(familyId) { roleSetDialog.startFamily(familyId) }
    // Flyout-Zeile zur Zugehörigkeit (leer, solange die Sitzung zu keinem Projekt gehört).
    function projectLineOf(sid) {
        if (sid < 0) return ""
        const m = sessions.membershipFor(sid)
        if (!m.projectName) return ""
        return m.roleName ? qsTr("Projekt: %1 · %2").arg(m.projectName).arg(m.roleName)
                          : qsTr("Projekt: %1").arg(m.projectName)
    }

    // Nicht-modales Einstellungsfenster (QTMUX-47). Öffnen über actSettings/Toolbar/
    // Palette per prefs.open(kategorie) — ersetzt die früheren settingsDialog/
    // connectionsDialog/vaultDialog/hotkeyCaptureDialog. Ein eigenes Window sieht die IDs
    // aus Main.qml nicht — die noch modalen Editier-Dialoge werden als Handles hereingereicht.
    PrefsWindow {
        id: prefs
        app: window
        sessions: sessions
        mcp: mcp
        profileEditDialog: profileEditDialog
        secretEditDialog: secretEditDialog
        masterPwDialog: vaultChangePwDialog
        schemeFileDialog: schemeFileDialog
        roleSetup: roleSetup
    }

    // MCP-Server: externe Agenten-Steuerung über 127.0.0.1 (nur lokal).
    McpServer {
        id: mcp
        sessions: sessions
        windows: windows          // Window-Gruppen (QTMUX-83, Stufe 5)
        // Port NICHT hart setzen: McpServer::defaultPort() liest QTMUX_MCP_PORT bzw.
        // die Einstellung mcp/port (Vorgabe 7345). Eine Testinstanz startet damit auf
        // einem eigenen Port, ohne der produktiven Instanz den Port wegzunehmen.
        // MCP focus_session (Zeilenindex): im Window-Modell heißt „fokussieren" = das
        // Window aktivieren, in dem die Session als Pane liegt (loadWindow). Liegt die
        // Session in keinem Window (sollte nicht vorkommen), passiert nichts.
        onFocusRequested: (row) => {
            const s = sessions.sessionAt(row)
            if (s && s.windowId >= 0) window.loadWindow(s.windowId)
        }
        // MCP create_session: eigenes Window (Tab) SOFORT anlegen — aktiviert aber nur bei
        // focus=true. Vorgabe ist der Hintergrund: Ein Agent darf dem tippenden Menschen
        // nicht den Fokus wegziehen (Owner-Vorgabe 2026-09-28).
        onSessionCreated: (row, focus) => window.openWindowWithSession(row, "", focus)
        onSetThemeRequested: (mode) => Theme.mode = mode

        // --- Layout-/Profil-Steuerung über MCP (QTMUX-29). Die Handler laufen
        // synchron zum Tool-Aufruf und antworten über mcp.provideResult. ---
        // QTMUX-33: Der Baum allein beantwortet die Frage eines Controllers nicht —
        // er sieht nur die Panes, nicht aber, welche seiner Sessions gerade GAR NICHT
        // sichtbar sind (die liegen nur in der Seitenleiste). Deshalb liefern wir den
        // Baum unter "layout" plus eine Sitzungsübersicht mit Pane-Zuordnung.
        onLayoutRequested: (windowId) => {
            const w = (windowId >= 0) ? windows.windowById(windowId) : window.activeWindowObj()
            if (!w) { mcp.provideResult(false, qsTr("Unbekannte windowId.")); return }
            const isActive = (w.windowId === window.activeWindowId)
            // Aktives Window: der Live-Baum (window.layout) ist am frischesten; andere
            // Windows aus ihrem gespeicherten layoutJson.
            let tree = isActive ? window.layout : null
            if (!isActive) { try { tree = JSON.parse(w.layoutJson) } catch (e) { tree = null } }
            if (!tree) { mcp.provideResult(false, qsTr("Kein Layout vorhanden.")); return }
            const activePaneId = isActive ? window.activePaneId : w.activePaneId
            const inPane = ({})   // sessionId -> paneId (nur die dieses Windows)
            function ser(node) {
                if (window.isLeaf(node)) {
                    inPane[node.sessionId] = node.paneId
                    return { paneId: node.paneId,
                             sessionId: node.sessionId,
                             active: node.paneId === activePaneId }
                }
                return { orientation: node.orientation === Qt.Vertical ? "v" : "h",
                         children: node.children.map(ser) }
            }
            const serTree = ser(tree)
            // Sitzungsübersicht: alle Sessions, mit Pane-Zuordnung IN DIESEM Window
            // (QTMUX-33). Sessions anderer Windows laufen weiter, sind hier „unsichtbar".
            const list = []
            for (let i = 0; i < sessions.rowCount(); ++i) {
                const s = sessions.sessionAt(i)
                if (!s) continue
                const pid = inPane[s.sessionId]
                list.push({ sessionId: s.sessionId,
                            title: s.title,
                            windowId: s.windowId,
                            paneId: pid === undefined ? null : pid,
                            visible: pid !== undefined,
                            active: pid !== undefined && pid === activePaneId })
            }
            mcp.provideResult(true, JSON.stringify({ layout: serTree,
                                                     windowId: w.windowId,
                                                     activePaneId: activePaneId,
                                                     sessions: list }))
        }
        // --- Window-Steuerung (QTMUX-83, Stufe 4) ---
        onListWindowsRequested: {
            const arr = []
            for (let i = 0; i < windows.count; ++i) {
                const w = windows.windowAt(i)
                arr.push({ windowId: w.windowId,
                           title: window.windowTitle(w),
                           group: w.group || "",
                           paneCount: w.paneIds().length,
                           active: w.windowId === window.activeWindowId,
                           sessionIds: w.sessionIds() })
            }
            mcp.provideResult(true, JSON.stringify(arr))
        }
        onFocusWindowRequested: (id) => {
            if (!windows.windowById(id)) { mcp.provideResult(false, qsTr("Unbekannte windowId.")); return }
            window.loadWindow(id)
            mcp.provideResult(true, "ok")
        }
        onNewWindowRequested: (focus) => {
            // Neue Shell in eigenem Window — aktiv nur bei focus=true (sonst Hintergrund).
            const s = sessions.sessionAt(window.newSession(focus))
            mcp.provideResult(true, String(s ? s.sessionId : -1))
        }
        onRenameWindowRequested: (id, name) => {
            const w = windows.windowById(id)
            if (!w) { mcp.provideResult(false, qsTr("Unbekannte windowId.")); return }
            w.name = name
            mcp.provideResult(true, "ok")
        }
        onCloseWindowRequested: (id) => {
            const row = windows.rowForId(id)
            if (row < 0) { mcp.provideResult(false, qsTr("Unbekannte windowId.")); return }
            // Das letzte Fenster zu schließen beendet in der GUI die App (QTMUX-87). Über MCP
            // wird das bewusst NICHT getan: ein aufräumender Agent würde sonst QTmux samt
            // seiner eigenen Sitzung beenden. Stattdessen ein klarer Hinweis.
            if (windows.count <= 1) {
                mcp.provideResult(false, qsTr("Letztes Fenster: Schließen würde QTmux beenden — über MCP nicht möglich. Nutzen Sie close_pane/close_session, oder beenden Sie die App in der Oberfläche."))
                return
            }
            window.closeWindowRow(row)
            mcp.provideResult(true, "ok")
        }
        onSplitPaneRequested: (o, focus) => {
            const sid = window.splitPane(o === "v" ? Qt.Vertical : Qt.Horizontal, focus)
            mcp.provideResult(true, String(sid))
        }
        onClosePaneRequested: (paneId) => {
            if (paneId >= 0) {
                if (!window.findLeaf(paneId)) { mcp.provideResult(false, qsTr("Unbekannte paneId.")); return }
                window.activePaneId = paneId
            }
            window.closePane()
            mcp.provideResult(true, "ok")
        }
        onFocusPaneRequested: (paneId) => {
            const f = window.findLeaf(paneId)
            if (!f) { mcp.provideResult(false, qsTr("Unbekannte paneId.")); return }
            window.setActivePaneById(paneId, window.paneItems[paneId])
            window.focusActivePane()
            mcp.provideResult(true, "ok")
        }
        onZoomPaneRequested: (paneId) => {
            if (window.zoomPaneById(paneId)) mcp.provideResult(true, "ok")
            else mcp.provideResult(false, qsTr("Unbekannte paneId."))
        }
        // assign_session ist im Window-Modell (QTMUX-83) bedeutungslos: eine Session gehört
        // fest zu genau einem Window/Pane, es gibt kein „Session in ein Pane laden" mehr.
        // Bewusst als klarer Hinweis statt still zu scheitern (endgültige Deprecation: Stufe 4).
        onAssignPaneRequested: (row, paneId) => {
            mcp.provideResult(false, qsTr("assign_session entfällt im Window-Modell — nutzen Sie focus_session bzw. focus_window."))
        }
        onConnectProfileRequested: (name, focus) => {
            const p = Profiles.profile(name)
            if (!p || !p.name) { mcp.provideResult(false, qsTr("Unbekanntes Profil.")); return }
            // Löst ein Vault-Passwort intern auf (wie der GUI-Klick); aktiv nur bei focus.
            const s = sessions.sessionAt(window.connectProfile(p, focus))
            mcp.provideResult(true, String(s ? s.sessionId : -1))
        }
        Component.onCompleted: if (window.mcpEnabled) start()
    }

    // Zwischenspeicher für die sessionIds, die gerade aus dem Model entfernt werden
    // (in onRowsAboutToBeRemoved erfasst, in onRowsRemoved verarbeitet).
    property var _removingIds: []
    // Neu eingefügte sessionIds, die auf ihr Auto-Wrapping in ein Window warten.
    property var _pendingWrap: []
    // Solange der Restore läuft, darf ein kurzzeitig leerer Fensterstand die App NICHT
    // beenden (s. pruneSessionsFromWindows).
    property bool _starting: true

    // Sicherheitsnetz für fensterlose Sessions (windowId==-1): Sie wären sonst in keinem
    // Pane sichtbar. Alle regulären Wege setzen windowId SYNCHRON (newSession/splitPane/
    // openWindowWithSession, die Dialoge, MCP über onSessionCreated), bevor dieser
    // verzögerte Check läuft. Was hier noch ankommt, kam an allen vorbei — es wird darum
    // im HINTERGRUND eingepackt: Eine Session, die niemand bewusst geöffnet hat, darf den
    // Fokus nicht an sich ziehen (Owner-Vorgabe 2026-09-28).
    function _wrapPending() {
        const ids = window._pendingWrap; window._pendingWrap = []
        for (let i = 0; i < ids.length; ++i) {
            const s = window.sessionById(ids[i])
            if (s && s.windowId < 0) {
                const row = window.rowForSessionId(ids[i])
                if (row >= 0) window.openWindowWithSession(row, "", false)   // eigenes Window (Tab)
            }
        }
    }

    // Session-Lebenszyklus im Window-Modell: verschwindet eine Session (manuell, Shell-Ende
    // oder MCP close_session), müssen ihre Blätter aus ALLEN Window-Bäumen verschwinden und
    // leer gewordene Windows geschlossen werden. Die zu entfernenden sessionIds werden VOR
    // dem Entfernen erfasst — danach ist die Zeile→ID-Zuordnung nicht mehr abfragbar.
    Connections {
        target: sessions
        function onRowsAboutToBeRemoved(parent, first, last) {
            const ids = []
            for (let r = first; r <= last; ++r) { const s = sessions.sessionAt(r); if (s) ids.push(s.sessionId) }
            window._removingIds = ids
        }
        function onRowsRemoved(parent, first, last) {
            window.pruneSessionsFromWindows(window._removingIds)
            window._removingIds = []
        }
        function onRowsInserted(parent, first, last) {
            for (let r = first; r <= last; ++r) { const s = sessions.sessionAt(r); if (s) window._pendingWrap.push(s.sessionId) }
            Qt.callLater(window._wrapPending)
        }
        // Anker für die in QML berechneten Window-Kacheln (Titel/Status aus den Sessions).
        function onDataChanged(topLeft, bottomRight, roles) { window.sessionsRevision = window.nextRevision(window.sessionsRevision) }
        function onCountChanged() { window.sessionsRevision = window.nextRevision(window.sessionsRevision) }
        // Fenster-Alert (Dock-Hüpfen/Taskbar-Blinken), wenn QTmux nicht im Vordergrund ist.
        function onAttentionRaised(row) {
            if (!window.active) window.alert(0)
        }
    }

    // Pfad zu einem Phosphor-SVG-Icon (eingebettet unter qrc:/icons/).
    function icon(name) { return "qrc:/icons/" + name + ".svg" }

    // Session-Typ-Auswahl für den „+"-Split-Button (Sidebar + Toolbar).
    // Shell-Einträge kommen aus sessions.availableShells(): auf Windows mehrere
    // (PowerShell/cmd/…), auf Unix genau einer ("Shell"). Die Wahl setzt zugleich
    // die gemerkte Standard-Shell (window.defaultShellProgram).
    Menu {
        id: typeMenu
        padding: 4
        onAboutToShow: window.sizeMenu(this)
        palette.window: Theme.bgElevated
        palette.windowText: Theme.textBright
        palette.text: Theme.textBright
        palette.highlight: Theme.sidebarHover
        palette.highlightedText: Theme.textBright
        background: AppPopupBg { implicitWidth: 200; DialogFocusGuard { popup: typeMenu } }
        Repeater {
            model: sessions.availableShells()
            delegate: NameMenuItem {
                required property var modelData
                label: modelData.name
                icon.source: window.icon("terminal-window")
                checkable: true
                checked: window.newSessionType === 0
                         && window.currentShellProgram() === modelData.program
                onTriggered: {
                    window.newSessionType = 0
                    window.defaultShellProgram = modelData.program
                }
            }
        }
        AppMenuItem {
            text: qsTr("SSH …")
            icon.source: window.icon("plugs")
            checkable: true
            checked: window.newSessionType === 1
            onTriggered: window.newSessionType = 1
        }
        AppMenuItem {
            text: qsTr("Seriell …")
            icon.source: window.icon("usb")
            checkable: true
            checked: window.newSessionType === 2
            onTriggered: window.newSessionType = 2
        }
        // Plugin-Backends (QTMUX-8): je geladenem Plugin-Typ ein Eintrag. Anders als
        // Shell/SSH/Seriell wird hier sofort eine Session erzeugt (kein Default-Typ).
        Repeater {
            model: Plugins.backendTypes
            delegate: NameMenuItem {
                required property var modelData
                label: qsTr("%1 (Plugin)").arg(modelData.name)
                icon.source: window.icon("robot")
                onTriggered: { window.leaveOverview(); window.newPluginSession(modelData.pluginId, modelData.typeId) }
            }
        }
    }

    // Kontextmenü des Terminals (Rechtsklick): Kopieren/Einfügen + Pane teilen/schließen.
    // Liegt unter dem Rechtsklick ein erkannter Link, zusätzlich „Link kopieren" —
    // die modifierfreie Ergänzung zum Cmd/Strg-Klick (der öffnet, das Menü kopiert).
    Menu {
        id: termContextMenu
        property string linkTarget: ""
        property bool linkRevealable: false
        padding: 4
        onAboutToShow: window.sizeMenu(this)
        palette.window: Theme.bgElevated
        palette.windowText: Theme.textBright
        palette.text: Theme.textBright
        palette.highlight: Theme.sidebarHover
        palette.highlightedText: Theme.textBright
        background: AppPopupBg { implicitWidth: 200; DialogFocusGuard { popup: termContextMenu } }
        AppMenuItem {
            text: qsTr("Link kopieren")
            visible: termContextMenu.linkTarget !== ""
            height: visible ? implicitHeight : 0
            icon.source: window.icon("copy")
            onTriggered: App.copyToClipboard(termContextMenu.linkTarget)
        }
        // QTMUX-138: nur für lokal existierende Ziele (Dateipfad, file://) — bei
        // http/mailto gibt es nichts zu zeigen, der Eintrag fehlt dort.
        AppMenuItem {
            text: Qt.platform.os === "osx" ? qsTr("Im Finder zeigen")
                : Qt.platform.os === "windows" ? qsTr("Im Explorer anzeigen")
                : qsTr("Im Dateimanager anzeigen")
            visible: termContextMenu.linkRevealable
            height: visible ? implicitHeight : 0
            icon.source: window.icon("folder")
            onTriggered: App.revealInFileManager(termContextMenu.linkTarget)
        }
        MenuSeparator { visible: termContextMenu.linkTarget !== "" }
        // Kürzel wie im Menü „Bearbeiten“: Außerhalb von macOS hängt Strg+C/V am Terminal, nicht an der Aktion.
        AppMenuItem { action: actCopy;  icon.source: window.icon("copy");      shortcutOverride: Qt.platform.os === "osx" ? "" : "Ctrl+C" }
        AppMenuItem { action: actPaste; icon.source: window.icon("clipboard"); shortcutOverride: Qt.platform.os === "osx" ? "" : "Ctrl+V" }
        MenuSeparator {}
        AppMenuItem { action: actSplitH;    icon.source: window.icon("split-h") }
        AppMenuItem { action: actSplitV;    icon.source: window.icon("split-v") }
        AppMenuItem { action: actClosePane; icon.source: window.icon("x") }
    }

    // Vom Split-Button gewählter Standardtyp (0=Shell, 1=SSH, 2=Seriell), persistiert.
    property int newSessionType: 0
    // Gewählte Standard-Shell (Programmname, z. B. "cmd.exe"); leer = Plattform-Vorgabe.
    // Persistiert; gilt für neue Shell-Sessions und Splits.
    property string defaultShellProgram: ""
    // Gibt es überhaupt eine Auswahl (Windows: ja; Unix: nur Login-Shell)?
    readonly property bool hasShellChoice: sessions.availableShells().length > 1

    // Terminal-Schriftgröße (global für alle Panes, persistiert). Zoom via
    // Cmd/Strg +/−/0 und Cmd/Strg+Mausrad. Auf 6..40 pt begrenzt.
    property int terminalFontSize: 13
    // Terminal-Schriftfamilie (leer = Plattform-Standard, beim Start gesetzt) und
    // Programmier-Ligaturen (opt-in). Beide global + persistiert.
    property string terminalFontFamily: ""
    property bool terminalLigatures: false
    // GPU-Glyph-Atlas-Rendering (QTMUX-6). Aus = QPainter-Fallback. Bei aktiven
    // Ligaturen nutzt das TerminalItem ohnehin den Fallback (Run-Shaping nötig).
    property bool terminalGpuRendering: true
    function zoomTerminal(delta) {
        terminalFontSize = Math.max(6, Math.min(40, terminalFontSize + delta))
    }
    function resetTerminalZoom() { terminalFontSize = 13 }
    // Sichtbaren Bildschirm der aktiven Session in den Scrollback schieben (QTMUX-61).
    // Bewusst NICHT `clear` in die Shell tippen: das verwirft je nach Agent/TUI den Verlauf
    // und landete bei einem laufenden Agenten in dessen Eingabefeld.
    function clearActiveScreen() {
        if (window.currentRow < 0) return
        if (!sessions.clearViewport(window.currentRow))
            window.notifyToast(qsTr("Der Bildschirm ist bereits leer."))
    }
    // Hängende Eingabe-Modi der aktiven Session lösen (QTMUX-104): der Notausgang, wenn ein
    // Agent/TUI unsauber endete und Maus-Tracking zurückließ (SGR-Codes im Prompt).
    function resetActiveInput() {
        if (window.currentRow < 0) return
        if (sessions.resetInputModes(window.currentRow))
            window.notifyToast(qsTr("Terminal-Eingabe zurückgesetzt (Maus/Einfügen)."))
    }

    // Broadcast-/Sync-Input: getippte Eingabe geht an ALLE Sessions (Multi-Agent).
    // Bewusst NICHT persistiert (Footgun) — startet je Sitzung aus.
    property bool broadcastInput: false

    // Quake-Modus (QTMUX-20): globaler Hotkey (Taste: GlobalHotkey.h) blendet das Fenster ein/aus,
    // auch wenn QTmux nicht im Vordergrund ist. Persistiert.
    property bool quakeMode: false
    onQuakeModeChanged: QuakeHotkey.setEnabled(quakeMode)
    function toggleQuake() {
        if (window.visible && window.active) {
            window.hide()
        } else {
            window.showNormal()
            window.raise()
            window.requestActivate()
            focusActivePane()
        }
    }
    Connections {
        target: QuakeHotkey
        function onActivated() { window.toggleQuake() }
    }

    // „MCP-Server aktiv“ (QTMUX-252): die WAHL des Menschen, gespeichert. Ob er wirklich hört, sagt `mcp.listening`; ein
    // Startfehler (Port belegt) und das kurze Anhalten beim Übernehmen von Port oder Adresse ändern die Wahl nicht.
    // Jeder Schalter geht über diese zwei Funktionen.
    property bool mcpEnabled: true
    readonly property string mcpOffNotice: qsTr("Der MCP-Server ist ausgeschaltet, auch nach dem nächsten Start von QTmux. "
                                              + "Die Sitzungen können sich so lange nicht verständigen.")
    function setMcpEnabled(on) {
        mcpEnabled = on
        if (on) { mcp.start(); return }
        mcp.stop()
        notifyToast(mcpOffNotice)
    }
    function toggleMcp() { setMcpEnabled(!mcp.listening) }

    // Terminal-Komfortoptionen (PuTTY-Stil), persistiert:
    property bool copyOnSelect: false       // Auswahl automatisch kopieren
    property bool rightClickPaste: false    // Rechtsklick fügt ein (statt Kontextmenü)
    property bool pasteWarnMultiline: true  // Vor mehrzeiligem Einfügen warnen
    // OSC 52: Darf ein Programm im Terminal die Zwischenablage SETZEN? Vorgabe an — für
    // Text aus einer SSH-Sitzung, einem Container oder einer TUI mit eigener Auswahl ist
    // das der einzige Weg. Das AUSLESEN bleibt immer verwehrt (der VtScreen beantwortet
    // die Abfrage grundsätzlich nicht), der Schalter betrifft also nur das Schreiben.
    property bool appClipboardWrite: true
    property bool confirmQuit: true         // Vor dem Beenden nachfragen (QTMUX-41)
    property int confirmClose: 0            // Vor dem Schließen nachfragen: 0 immer · 1 nur wenn etwas läuft · 2 nie (QTMUX-221)
    readonly property int closeAskMode: closeCheck.knownMode(confirmClose)   // Unbekanntes gilt als „immer“
    // Mausrad in einer Vollbild-App, die die Maus nicht greift: 0 = nur wenn die App es
    // per DECSET 1007 verlangt (Vorgabe), 1 = immer. Regeln in src/core/AltScroll.h.
    property int altScrollMode: 0
    // Der Netzwerk-Proxy (QTMUX-129) steht bewusst NICHT hier: Seine Schlüssel
    // gehören dem gemeinsamen Update-Ablauf des Hubs (Vertrag V2 §5). QML greift
    // über `Updates.proxy*` zu (src/viewmodels/UpdateBridge.h).

    // Einklappbare Seitenleiste (Design 2a): Breite frei ziehbar in [180, 420];
    // rastet beim Ziehen unter 140 px in den eingeklappten Zustand (52 px) ein.
    // Zwischenwerte werden bewusst nicht gehalten — entweder Icon-Breite oder Liste.
    // Unter 845 Punkten Fensterbreite (bei 240 Punkten Leiste) klappt sie von selbst ein, ab 885 wieder aus
    // (QTMUX-204, Regel in src/core/SidebarAuto.h).
    // ⚠️ `sidebarWidth` und `sidebarCollapsed` sind die WAHL DES MENSCHEN und das Einzige, was gespeichert wird. Was zu
    // sehen ist, steht in `sidebarAuto.collapsed`; Anzeige und Beschriftungen lesen nur das.
    readonly property int sidebarIconWidth: 52
    property int sidebarWidth: 240
    property bool sidebarCollapsed: false
    // Von außen gesetzt (nicht von der Regel selbst): Damit beginnt sie neu.
    onSidebarWidthChanged: if (sidebarWidth !== sidebarAuto.width) startSidebar()
    onSidebarCollapsedChanged: if (sidebarCollapsed !== sidebarAuto.userCollapsed) startSidebar()
    // Was von selbst klappt, springt: Mit der Animation bekäme ein laufendes Programm mehrere Größen nacheinander.
    onWidthChanged: if (sidebarReady) {
        sidebarSudden = true
        foldSidebar(() => sidebarAuto.resized(width))
        sidebarSudden = false
    }
    // Alles, was klappen kann, geht hier durch: Die Tastatur bleibt nie auf etwas, das mit dem Klappen verschwindet.
    // Ein Menü der Leiste schließt; mit der Tastatur geöffnet gäbe es sie der Leiste zurück, darum danach noch einmal gefragt.
    function foldSidebar(change) {
        const wasOpen = !sidebarAuto.collapsed, keysInBar = wasOpen && focusIn(sidebar)
        change()
        if (sidebarAuto.collapsed === !wasOpen) return
        const hadMenu = sidebar.openMenu && sidebar.openMenu.visible
        sidebar.closeOpenMenu()
        if (sidebarAuto.collapsed && (keysInBar || (hadMenu && focusIn(sidebar)))) focusActivePane()
    }
    SidebarAutoState { id: sidebarAuto; onChanged: window.keepSidebarChoice() }
    property bool sidebarSudden: false
    // Die Regel beginnt einmal, wenn Einstellungen UND Fensterbreite stehen (Component.onCompleted).
    property bool sidebarReady: false
    function startSidebar() {
        if (!sidebarReady) return
        sidebarSudden = true
        foldSidebar(() => sidebarAuto.start(width, sidebarWidth, sidebarCollapsed))
        sidebarSudden = false
        keepSidebarChoice()     // auch wenn sich an der Regel nichts änderte: Gespeichert wird die begrenzte Breite
    }
    function keepSidebarChoice() {
        sidebarWidth = sidebarAuto.width
        sidebarCollapsed = sidebarAuto.userCollapsed
    }
    // `focus`, nicht `activeFocus`: Es gilt auch, während das Fenster nicht aktiv ist.
    // ⚠️ Eine Liste ist ein eigener Fokusbereich: Was in ihr zuletzt die Tastatur hatte, behält `focus`, auch wenn sie längst
    // im Suchfeld oder in einem Dialog ist. Ob die Tastatur in der Liste steht, sagt nur das `focus` der Liste selbst.
    function focusIn(item) {
        if (item.focus) return true
        if (item instanceof ListView) return false
        for (let i = 0; i < item.children.length; ++i) if (focusIn(item.children[i])) return true
        return false
    }
    function toggleSidebar() { foldSidebar(() => sidebarAuto.toggle(window.width)) }
    // Statusleiste (Design 1a, Teil B) — Vorgabe an, Umschalter in „Ansicht".
    property bool statusBarVisible: true
    // Effektive Breite: EINE Quelle für Layout, Splitter und Animation.
    readonly property int sidebarEffectiveWidth:
        sidebarAuto.collapsed ? sidebarIconWidth : sidebarAuto.width

    // Ruhezustand verhindern, solange ein Agent arbeitet (QTMUX-89) — Vorgabe AUS.
    // Bewusste Anwender-Entscheidung: Eine App, die ungefragt den Ruhezustand des
    // Rechners aushebelt, ist ein Ärgernis; wer es will, schaltet es ein.
    property bool preventSleep: false
    onPreventSleepChanged: sessions.preventSleep = preventSleep

    // Programmen in neuen Sitzungen melden, dass QTmux Hyperlinks (OSC 8) versteht:
    // FORCE_HYPERLINK=1 in der Umgebung. Vorgabe AUS, s. SessionModel::announceHyperlinks.
    // Nur so bleibt ein Link klickbar, den ein Programm wie Claude Code selbst über mehrere
    // Zeilen umbricht.
    property bool announceHyperlinks: false
    onAnnounceHyperlinksChanged: sessions.announceHyperlinks = announceHyperlinks

    // Stillstand-Erkennung (QTMUX-139): Minuten, nach denen ein Agent, der „arbeitet"
    // zeigt, dessen Bildschirm aber stillsteht, Aufmerksamkeit anfordert. 0 = aus.
    // Vorgabe = SessionModel::kDefaultStallMinutes (Begründung in der Feature-Referenz).
    property int stallMinutes: 5
    onStallMinutesChanged: sessions.stallMinutes = stallMinutes

    // Umfang der Wiederherstellung beim Start (QTMUX-99, qtmux::RestoreMode):
    // 0 gar nicht · 1 ohne Verlauf · 2 alles (Vorgabe = bisheriges Verhalten).
    // Die Regeln stehen Gui-frei in RestoreMode.h; abgefragt wird ausschließlich über
    // windows.restoresLayout/restoresHistory/persistsOnQuit, damit ein defekter Wert
    // an EINER Stelle normalisiert wird statt an dreien.
    property int restoreSessionMode: 2

    // Agenten-Wiederherstellung (QTMUX-85) — Vorgabe AUS: Beim Start liefe sonst
    // unaufgefordert ein Programm los.
    property bool restoreAgents: false
    // Wie die Unterhaltung fortgesetzt wird (QTMUX-98, qtmux::ResumeMode):
    // 0 gar nicht · 1 jüngste im Verzeichnis (Vorgabe von Stufe 2b bis QTMUX-166; die
    // Schwäche „mehrere Panes im selben Ordner bekommen dieselbe" ist gemessen) ·
    // 2 Auswahl beim Start · 3 die bekannte Sitzung (vom Agenten gemeldet oder von QTmux
    // beim Start vorgegeben) — Vorgabe seit QTMUX-166. Bewusst eine WAHL statt eines
    // Schalters. Kann ein Agent den Modus nicht, startet er frisch — es wird NIE auf
    // einen anderen Weg ausgewichen; die einzige Ausnahme ist der einmalige Übergang
    // unten. Die Regel steht in AgentRegistry::restorePlan.
    property int resumeAgentMode: 3
    // Einmalige Umstellung (Owner-Entscheid 2026-12-20): Ein GESPEICHERTES „jüngste im
    // Verzeichnis“ wird beim ersten Start dieser Fassung „gemeldete Sitzung“
    // (`resumeModeMigrated`). Weil dann noch keine Kennung bekannt ist, gilt für die
    // erste Wiederherstellung MIT Agenten die Übergangsregel (`resumeTransition`): ein
    // Agent, der allein in seinem Verzeichnis steht, bekommt noch einmal die jüngste
    // Unterhaltung dort. Wer danach wieder 1 wählt, behält sie.
    property bool resumeModeMigrated: false
    property bool resumeTransition: false
    // Nur während restoreWindows(): je Verzeichnis und Agent die Zahl der Agenten, die
    // gerade zurückkommen (Schlüssel aus _agentDirKey). Außerhalb null.
    property var _restoreAgentCounts: null

    // Beenden mit Rückfrage (QTMUX-41): Cmd+Q/Alt+F4 reißt sonst alle Sessions
    // samt laufender Prozesse ohne Vorwarnung mit. `quitConfirmed` schaltet die
    // Rückfrage für den bestätigten Durchlauf ab (sonst fragte onClosing erneut).
    property bool quitConfirmed: false
    // Ein ungespeicherter Entwurf der Projekteinstellungen, auch einer, der hinter „Rolle und Zugehörigkeit“ wartet:
    // zuerst dessen Rückfrage. Ein schon bestätigtes Beenden hält er nicht mehr auf.
    function draftHoldsWindow() {
        if (quitConfirmed) return false
        if (projectSettingsDialog.away && projectSettingsDialog.unsaved) roleDialog.close()   // holt ihn zurück
        return projectSettingsDialog.holdsWindow()
    }
    // „Beenden und aktualisieren“ (UpdateQuit.cpp). Nach der Ablehnung zeigt sich der Update-Dialog von selbst wieder; er
    // läge über der Rückfrage und macht ihr darum Platz.
    function draftHoldsUpdate() {
        if (!draftHoldsWindow()) return false
        window.raise()
        window.requestActivate()
        Qt.callLater(function() { if (projectSettingsDialog.asking) updateDialog.close() })
        return true
    }
    function requestQuit() {
        if (draftHoldsWindow()) return
        if (confirmQuit && !quitConfirmed && sessions.count > 0) {
            quitConfirmDialog.open()
            return
        }
        window.close()
    }

    // --- Sitzungsgruppen (QTMUX-42) ----------------------------------------
    // Die Zuordnung selbst liegt im Model (persistiert, blockweise sortiert);
    // hier nur die Anzeige-Logik: Klappzustand, Farbe, Größe.
    property string collapsedGroupsJson: "[]"   // persistiert (Settings)
    property var collapsedGroups: []

    // groups()/groupSize() sind Model-Funktionen ohne eigenes Änderungssignal.
    // Bindungen darauf würden einfrieren; dieser Zähler ist ihr Anker — er wird
    // in den Bindungen mitgelesen und bei jeder Zuordnungsänderung hochgezählt.
    property int groupsRevision: 0
    Connections {
        target: windows
        function onGroupsChanged() { window.groupsRevision = window.nextRevision(window.groupsRevision) }
    }

    function isGroupCollapsed(name) { return collapsedGroups.indexOf(name) >= 0 }
    function toggleGroupCollapsed(name) {
        const list = collapsedGroups.slice()
        const i = list.indexOf(name)
        if (i >= 0) list.splice(i, 1); else list.push(name)
        collapsedGroups = list
        collapsedGroupsJson = JSON.stringify(list)
    }
    function groupSize(name) { return windows.groupSize(name) }

    // Mehrzeilige Einfügung: das betroffene Terminal merken und nachfragen.
    property var pendingPasteTerm: null
    // „Eingabe an alle“: Gemerkt sind der Text und die Terminals, die die Frage zählt. Was sich ändert, während sie offen
    // ist (Terminals, der Schalter), macht daraus nie mehr oder andere.
    property var pendingPasteIds: []
    property var pendingPasteData: null
    function askMultilinePaste(term, lines) {
        pendingPasteTerm = term
        pendingPasteIds = term.broadcast ? sessions.sessionIds() : []
        pendingPasteData = term.broadcast ? term.takePendingPaste() : null
        pasteWarnDialog.lineCount = lines
        pasteWarnDialog.terminalCount = pendingPasteIds.length
        pasteWarnDialog.open()
    }

    // Klick auf einen Datei-Link, den das System ausführen würde (QTMUX-151): das betroffene
    // Terminal merken und nachfragen. Das Ziel behält das Terminal, hier wird nur gezeigt.
    property var pendingExecTerm: null
    function askOpenExecutable(term, path) {
        // Eine noch offene Rückfrage eines anderen Terminals gilt als abgelehnt.
        if (pendingExecTerm && pendingExecTerm !== term) pendingExecTerm.cancelOpenExecutable()
        pendingExecTerm = term
        execOpenDialog.path = path
        execOpenDialog.open()
    }

    // Aktuell wirksame Shell (für Häkchen in den Menüs): die gewählte, sonst die
    // erste verfügbare (= Plattform-Vorgabe).
    function currentShellProgram() {
        if (defaultShellProgram !== "") return defaultShellProgram
        const list = sessions.availableShells()
        return list.length > 0 ? list[0].program : ""
    }

    // `activate` (Vorgabe true = GUI-Weg) steuert, ob das neue Window aktiv wird; MCP
    // übergibt seinen focus-Wert. Gibt die Session-Zeile zurück.
    function newSession(activate) {
        const row = sessions.createShellSession("", window.defaultShellProgram)
        window.openWindowWithSession(row, "", activate)   // neue Session -> eigenes Window (Tab)
        return row
    }
    // „Session schließen" = aktives Pane schließen (beim letzten Pane das ganze Window).
    function closeCurrent() { window.askClosePane(window.activePaneId) }

    // --- Schließen durch den Menschen (QTMUX-221) --------------------------
    // 🔑 JEDER Weg des Menschen, der eine Sitzung schließt, geht über `askClose`; MCP ruft `closeWindowRow`
    // und `closePane` wie bisher direkt. Ein Wächter (tst_closerule.cpp) meldet jede Stelle in qml/, die
    // daran vorbeigeht. Gemerkt werden Kennungen, nie Zeilen: Bis zur Antwort kann sich alles verschieben.
    function askCloseWindow(windowId) { askClose(windowId, -1) }
    function askClosePane(paneId) {     // ein Pane des vorderen Fensters
        const f = findLeaf(paneId)
        if (f) askClose(window.activeWindowId, f.leaf.sessionId)
    }
    // Was schlösse jetzt? `sid` < 0 meint das ganze Fenster; ein Pane, das allein darin steht, nimmt es mit.
    // null: Es gibt das Ziel nicht mehr.
    function closeTarget(windowId, sid) {
        const w = windows.windowById(windowId)
        if (!w) return null
        const ids = w.sessionIds()
        if (sid >= 0 && ids.indexOf(sid) < 0) return null
        const whole = sid < 0 || ids.length <= 1
        return { sids: whole ? ids : [sid], whole: whole, last: whole && windows.count <= 1 }
    }
    function askClose(windowId, sid) {
        if (closeAskDialog.visible || quitConfirmDialog.visible) return
        const t = closeTarget(windowId, sid)
        if (!t) return
        // Das letzte Fenster beendet QTmux. Fragt schon das Beenden, fragt nur es.
        if (t.last && window.confirmQuit) { window.requestQuit(); return }
        if (!closeCheck.mustAsk(window.confirmClose, t.sids)) { closeNow(windowId, sid); return }
        if (t.last && window.draftHoldsWindow()) return
        closeAskDialog.openFor(windowId, sid)
    }
    // Ohne weitere Rückfrage. Auch das letzte Fenster: Zugestimmt hat der Mensch dann schon dem Beenden.
    function closeNow(windowId, sid) {
        const t = closeTarget(windowId, sid)
        if (!t) return
        if (t.last) {
            if (window.draftHoldsWindow()) return
            window.quitConfirmed = true
            window.close()
        } else if (t.whole) {
            window.closeWindowRow(windows.rowForId(windowId))
        } else if (windowId === window.activeWindowId) {
            forEachLeaf(window.layout, function(l) { if (l.sessionId === sid) window.activePaneId = l.paneId })
            window.closePane()
        } else {
            const r = window.rowForSessionId(sid)
            if (r >= 0) sessions.closeSession(r)
        }
    }
    // --- Gespeicherte Sichten (QTMUX-210) ----------------------------------
    SavedViews {
        id: savedViews
        sessions: sessions
        windows: windows
        settings: SettingsIo
        createSession: (cfg, startAgent) => window._createSessionFromCfg(cfg, { agents: startAgent })
        windowState: () => window.savedState()
        actionLabel: (id) => window.hotkeyLabel(id)
    }
    /// Was `SavedViews` vom Fenster braucht; der Aufbau der Fenster wie in `autosaveWindows`.
    function savedState() {
        captureSplitStates()
        const wins = [], front = activeWindowObj()
        let at = 0
        for (let i = 0; i < windows.count; ++i) {
            const w = windows.windowAt(i), isFront = w === front
            if (isFront) at = i
            wins.push({ name: w.name || "", group: w.group || "", activePaneId: isFront ? window.activePaneId : w.activePaneId,
                        layoutJson: isFront ? JSON.stringify(serializeLayoutNode(window.layout)) : w.layoutJson })
        }
        // Was hier eben geändert wurde, schreibt QML erst verzögert in die Einstellungen; darum die Werte selbst.
        const now = { "window/terminalFontFamily": window.terminalFontFamily, "window/terminalFontSize": window.terminalFontSize,
                      "window/terminalLigatures": window.terminalLigatures, "window/terminalGpuRendering": window.terminalGpuRendering,
                      "window/announceHyperlinks": window.announceHyperlinks, "window/copyOnSelect": window.copyOnSelect,
                      "window/rightClickPaste": window.rightClickPaste, "window/pasteWarnMultiline": window.pasteWarnMultiline,
                      "window/confirmClose": window.confirmClose, "window/altScrollMode": window.altScrollMode,
                      "window/appClipboardWrite": window.appClipboardWrite }
        return { settings: now, windows: wins, activeWindow: at, nextPaneId: window.nextPaneId, sidebarWidth: window.sidebarWidth,
                 sidebarCollapsed: window.sidebarCollapsed, statusBarVisible: window.statusBarVisible, collapsedGroups: window.collapsedGroups,
                 x: window.x, y: window.y, width: window.width, height: window.height }
    }
    function afterViewRestored(report) {
        window.nextPaneId = Math.max(window.nextPaneId, report.nextPaneId)
        window.windowsRevision = window.nextRevision(window.windowsRevision)
        const look = report.look
        if (look.statusBarVisible !== undefined) {
            window.statusBarVisible = look.statusBarVisible
            if (look.sidebarWidth > 0) window.sidebarWidth = look.sidebarWidth
            window.sidebarCollapsed = look.sidebarCollapsed
            window.startSidebar()
            window.collapsedGroups = look.collapsedGroups
            window.collapsedGroupsJson = JSON.stringify(look.collapsedGroups)
            // Nur die Größe und nur bis zum Rand dieses Bildschirms; ein Vollbild bleibt eines.
            if (look.width > 0 && look.height > 0 && window.visibility === Window.Windowed) {
                window.width = Math.max(window.minimumWidth, Math.min(look.width, Screen.desktopAvailableWidth))
                window.height = Math.max(window.minimumHeight, Math.min(look.height, Screen.desktopAvailableHeight))
            }
        }
        if (report.focusSession >= 0) { window.leaveOverview(); window.openSessionById(report.focusSession) }
        window.refreshRestoreReport()
        autosaveSoon.restart()
    }
    ViewSaveDialog {
        id: viewSaveDialog
        views: savedViews
        onClosed: window.focusAfterDialog()
    }
    ViewsDialog {
        id: viewsDialog
        views: savedViews
        onRestoreRequested: (id) => viewRestoreDialog.openFor(id)
        onSaveRequested: viewSaveDialog.start()
        onExportRequested: viewExportFile.open()
        onImportRequested: viewImportFile.open()
        onClosed: window.focusAfterDialog()
    }
    FileDialog {
        id: viewExportFile
        title: qsTr("Sicht als Datei sichern")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "json"            // kein `selectedFile`: es erwartet eine vorhandene Datei und warnt sonst
        currentFolder: StandardPaths.writableLocation(StandardPaths.DocumentsLocation)
        nameFilters: [ qsTr("Sichten von QTmux (*.json)"), qsTr("Alle Dateien (*)") ]
        onAccepted: viewsDialog.exportTo(selectedFile)
    }
    FileDialog {
        id: viewImportFile
        title: qsTr("Sicht aus einer Datei einlesen")
        nameFilters: [ qsTr("Sichten von QTmux (*.json)"), qsTr("Alle Dateien (*)") ]
        onAccepted: viewsDialog.importFrom(selectedFile)
    }
    FolderDialog {
        id: viewFolder
        property var done: null
        title: qsTr("Ordner auf diesem Rechner wählen")
        onAccepted: if (done) done(savedViews.localPath(selectedFolder))
    }
    ViewRestoreDialog {
        id: viewRestoreDialog
        views: savedViews
        agentItems: window.restoreReport.items || []
        agentReason: (outcome) => restoreNotice.reasonText(outcome)
        onRestored: (report) => window.afterViewRestored(report)
        onBackRequested: viewsDialog.start()
        onFolderRequested: (done) => { viewFolder.done = done; viewFolder.open() }
        onClosed: window.focusAfterDialog()
    }
    Action { id: actSaveView; text: qsTr("Sicht speichern …"); enabled: !prefs.capturing; onTriggered: viewSaveDialog.start() }
    Action { id: actViews; text: qsTr("Sichten …"); enabled: !prefs.capturing; onTriggered: viewsDialog.start() }

    CloseCheck { id: closeCheck; sessions: sessions; board: taskBoard }
    CloseAskDialog {
        id: closeAskDialog
        check: closeCheck
        targetOf: window.closeTarget
        revision: window.sessionsRevision + "/" + window.windowsRevision
        onConfirmed: (windowId, sid) => window.closeNow(windowId, sid)
        onClosed: window.focusAfterDialog()
    }

    // Kurzer, selbstverschwindender Hinweis unten im Fenster (z. B. nach „Neues Fenster").
    function notifyToast(msg) { toast.text = msg; toast.restart() }
    function typeLabel(t) {
        return t === 1 ? qsTr("SSH") : t === 2 ? qsTr("Seriell") : qsTr("Shell")
    }
    function openNewSession(t) {
        window.leaveOverview()        // nur Knöpfe rufen das; die neue Sitzung soll man sehen
        if (t === 1) sshDialog.open()
        else if (t === 2) serialDialog.openDialog()
        else newSession()
    }

    // Neue Plugin-Session (QTMUX-8): Backend kommt vom geladenen Plugin.
    function newPluginSession(pluginId, typeId) {
        const row = sessions.createPluginSession(pluginId, typeId)
        if (row < 0) return   // Plugin/Typ nicht (mehr) verfügbar
        window.openWindowWithSession(row, "")
    }

    // Startet eine Session aus einem gespeicherten Verbindungsprofil (Connection-
    // Manager, QTMUX-7). `p` ist die Profil-Map aus Profiles.profiles / .profile().
    // `activate` wie bei newSession (Vorgabe true = GUI-Klick). Gibt die Session-Zeile zurück.
    function connectProfile(p, activate) {
        if (!p || !p.name) return -1
        var row
        var ls = p.loginScript || ""
        if (p.type === 1) {
            // Passwort aus dem Vault auflösen (nur wenn entsperrt + Geheimnis gesetzt).
            // Das Klartext-Passwort verlässt QML nur flüchtig an die Session.
            let pw = (p.passwordSecret && Vault.unlocked) ? Vault.secret(p.passwordSecret) : ""
            row = sessions.createSshSession(p.host, p.port || 22, p.user, p.identity, ls, pw)
        }
        else if (p.type === 2)
            row = sessions.createSerialSession(p.serialPort, p.baud || 115200, ls)
        else
            row = sessions.createShellSession(p.workingDir || "", p.program || "", ls)
        // Wie bei newSession: eigenes Window (Tab) anlegen (und im GUI-Weg aktivieren).
        window.openWindowWithSession(row, "", activate)
        return row
    }
    // Öffnet den SFTP-Browser für ein SSH-Profil (löst das Vault-Passwort wie beim
    // Verbinden auf). QTMUX-7-Rest: Dateitransfer über System-sftp.
    function openSftp(p) {
        if (!p || p.type !== 1) return
        var pw = (p.passwordSecret && Vault.unlocked) ? Vault.secret(p.passwordSecret) : ""
        sftpDialog.targetLabel = (p.user ? p.user + "@" : "") + (p.host || "")
        sftpDialog.lastError = ""
        sftpDialog.open()
        sftpClient.connectTo(p.host, p.port || 22, p.user, p.identity, pw)
    }
    // Menschliche Größe (B/KB/MB/GB) für die SFTP-Liste.
    function humanSize(n) {
        if (n < 1024) return n + " B"
        var u = ["KB","MB","GB","TB"], i = -1
        do { n /= 1024; i++ } while (n >= 1024 && i < u.length - 1)
        return n.toFixed(1) + " " + u[i]
    }
    // Kurzbeschreibung eines Profils für die Listenanzeige (Ziel/Programm).
    function profileSummary(p) {
        if (!p) return ""
        if (p.type === 1)
            return (p.user ? p.user + "@" : "") + (p.host || "") + (p.port && p.port !== 22 ? ":" + p.port : "")
        if (p.type === 2)
            return (p.serialPort || "") + (p.baud ? " · " + p.baud : "")
        return p.program || qsTr("Standard-Shell")
    }
    // Icon-Name je Profiltyp (Sidebar-/Listen-Icon).
    function profileIcon(t) {
        return t === 1 ? "plugs" : t === 2 ? "usb" : "terminal-window"
    }

    // Stabiler, übersetzbarer Anzeigename je konfigurierbarer Aktion (QTMUX-15) —
    // bewusst eigene Strings (nicht die ggf. dynamischen Action.text, z. B. Theme).
    function hotkeyLabel(id) {
        switch (id) {
        case "actNewSession":     return qsTr("Neue Session")
        case "actNewInstance":    return qsTr("Neues Fenster")
        case "actCloseSession":   return qsTr("Session schließen")
        case "actClosePane":      return qsTr("Pane schließen")
        case "actNextPane":       return qsTr("Nächstes Pane")
        case "actPrevPane":       return qsTr("Vorheriges Pane")
        case "actZoomPane":       return qsTr("Pane zoomen")
        case "actNextSession":    return qsTr("Nächste Session")
        case "actPrevSession":    return qsTr("Vorige Session")
        case "actLastSession":    return qsTr("Zuletzt gezeigte Sitzung")
        case "actSplitH":         return qsTr("Nebeneinander teilen")
        case "actSplitV":         return qsTr("Untereinander teilen")
        case "actCommandPalette": return qsTr("Befehlspalette")
        case "actFind":           return qsTr("Suchen (Scrollback)")
        case "actBroadcast":      return qsTr("Eingabe an alle Sessions")
        case "actNewSsh":         return qsTr("Neue SSH-Verbindung")
        case "actNewSerial":      return qsTr("Neue serielle Verbindung")
        case "actConnections":    return qsTr("Verbindungen verwalten")
        case "actVault":          return qsTr("Secrets-Vault")
        case "actMcpToggle":      return qsTr("MCP-Server umschalten")
        case "actZoomReset":      return qsTr("Schriftgröße zurücksetzen")
        case "actClearScreen":    return qsTr("Bildschirm leeren")
        case "actResetInput":     return qsTr("Terminal-Eingabe zurücksetzen")
        case "actToggleTheme":    return qsTr("Design umschalten")
        case "actOverview":       return qsTr("Übersicht")
        case "actHeaderBarKeys":  return qsTr("Kopfleiste mit der Tastatur bedienen")
        case "actStatusBarKeys":  return qsTr("Statusleiste mit der Tastatur bedienen")
        case "actSettings":       return qsTr("Einstellungen")
        case "actAbout":          return qsTr("Über QTmux")
        case "actQuit":           return qsTr("Beenden")
        }
        return id
    }

    // Nächstes/voriges Window aktivieren (mit Umlauf). dir = +1/-1.
    function cycleSession(dir) {
        const n = windows.count
        if (n <= 0) return
        // In der sichtbaren Reihenfolge der Seitenleiste (ohne Aufbau die von `windows`).
        let r = (windows.activeRow < 0 ? 0 : sidebarModel.rowForSource(windows.activeRow)) + dir
        if (r < 0) r = n - 1
        else if (r >= n) r = 0
        window.loadWindowRow(sidebarModel.sourceRow(r))
    }

    // Fenster an einen anderen Knoten, per Ziehen oder „Verschieben nach“: Der Dialog öffnet mit
    // dem Ziel vorbelegt, geändert wird erst dort.
    // `sid`: die Sitzung, um die es geht; das Ziehen nimmt die, für die das Fenster spricht.
    function moveWindowToNode(row, kind, id) { window.moveSessionToNode(window.memberSidOf(row), row, kind, id) }
    function moveSessionToNode(sid, row, kind, id) {
        const uid = roleOverview.uidForId(sid)
        const r = roleOverview.dropCheck(uid, kind, id, "")
        if (!r.allowed) { window.notifyToast(r.text); return }
        roleDialog.openFor(uid, kind, id, r.chooseRole ? "none" : "")
        roleDialog.windowNote = sidebarModel.moveNote(windows.windowAt(row), sid)
    }
    // Ziele für „Verschieben nach“: alle Knoten außer dem jetzigen; gesperrte sind ausgegraut.
    function moveTargetsOf(sid) {
        const uid = roleOverview.uidForId(sid)
        const m = sessions.membershipFor(sid)
        const own = (m.nodeKind || "none") + ":" + (m.nodeId || "")
        return roleOverview.nodeChoices().filter(c => c.kind + ":" + c.id !== own)
            .map(c => ({ kind: c.kind, id: c.id, label: c.label, allowed: roleOverview.dropCheck(uid, c.kind, c.id, "").allowed === true }))
    }
    // Menü der Seitenleiste: mit der Maus am Zeiger, mit der Tastatur an der Zeile.
    function popupSidebarMenu(menu) { sidebar.openMenu = menu; window.popupMenu(menu, sidebar.menuAnchor) }
    // 🔑 Mit `anchor` (Tastatur) hängt das Menü danach an diesem Element. Verschwindet es (Übersicht zu, Kachel
    // geschlossen), hat das Menü kein Fenster mehr, und `popup()` am Mauszeiger täte ohne die Zeile nichts.
    function popupMenu(menu, anchor) {
        if (!menu.parent) menu.parent = window.contentItem
        if (anchor) menu.popup(anchor, 0, anchor.height)
        else menu.popup()
    }

    // Setzt die Breite eines Menüs explizit auf das Maximum der Item-implicitWidths.
    // Nötig, weil QQuickMenu (Qt 6.11) die contentWidth NICHT zuverlässig als Maximum
    // aller Einträge bestimmt → lange Texte/Kürzel wurden sonst abgeschnitten/überlappten.
    // Wird je Menü an onAboutToShow gehängt; die Einträge sind dann bereits instanziiert.
    function sizeMenu(menu) {
        let w = 0
        for (let i = 0; i < menu.count; ++i) {
            const it = menu.itemAt(i)
            if (it && it.implicitWidth > w) w = it.implicitWidth
        }
        if (w > 0) menu.contentWidth = w
    }

    // --- Pane-Steuerung (Baum-Operationen) -----------------------------------
    // SplitNode greift nur über diese window.*-Helfer auf Modell/Globals zu.

    // Baum-Helfer: rekursiv über alle Blätter; isLeaf = kein `children`.
    function isLeaf(n) { return n && n.children === undefined }
    function forEachLeaf(n, fn) {
        if (!n) return
        if (isLeaf(n)) { fn(n); return }
        for (let i = 0; i < n.children.length; ++i) forEachLeaf(n.children[i], fn)
    }
    function findLeaf(id) {
        // Liefert { leaf, parent, idx } für paneId oder null.
        let res = null
        const walk = function(n, parent, idx) {
            if (!n) return   // ohne Fenster gibt es kein Layout (wie in forEachLeaf)
            if (isLeaf(n)) { if (n.paneId === id) res = { leaf: n, parent: parent, idx: idx }; return }
            for (let i = 0; i < n.children.length; ++i) walk(n.children[i], n, i)
        }
        walk(window.layout, null, -1)
        return res
    }
    function firstLeaf(n) {
        let f = null
        forEachLeaf(n, function(l) { if (!f) f = l })
        return f
    }
    function findContainerOf(target) {
        // Knoten, dessen children-Array `target` enthält (oder null, wenn Wurzel).
        let res = null
        const walk = function(n) {
            if (!n || isLeaf(n)) return
            for (let i = 0; i < n.children.length; ++i) {
                if (n.children[i] === target) { res = n; return }
                walk(n.children[i])
            }
        }
        walk(window.layout)
        return res
    }
    function collapseSplit(split) {
        // Split mit nur noch einem Kind durch dieses Kind ersetzen.
        if (!split || split.children.length !== 1) return
        const only = split.children[0]
        if (window.layout === split) { window.layout = only; return }
        const cont = findContainerOf(split)
        if (cont) {
            const i = cont.children.indexOf(split)
            if (i >= 0) cont.children[i] = only
        }
    }
    function leafCount() { let c = 0; forEachLeaf(window.layout, function() { ++c }); return c }
    // Entfernt alle Blätter, auf die `pred` zutrifft, aus dem Layout-Baum und
    // kollabiert dabei leere/einelementige Splits. true = Baum wurde komplett leer.
    function pruneLeaves(pred) {
        const prune = function(n) {
            if (isLeaf(n)) return pred(n) ? null : n
            const kept = []
            for (let i = 0; i < n.children.length; ++i) {
                const c = prune(n.children[i])
                if (c) kept.push(c)
            }
            if (kept.length === 0) return null
            if (kept.length === 1) return kept[0]
            n.children = kept
            return n
        }
        window.layout = prune(window.layout)
        return !window.layout
    }

    // Registry Term<->paneId (Fokus nach Rebuild zurückgeben).
    function registerPane(id, term) { window.paneItems[id] = term }
    function unregisterPane(id) { delete window.paneItems[id] }
    function sessionObject(row) {
        return (row >= 0 && row < sessions.count) ? sessions.sessionAt(row) : null
    }
    // Session-Objekt zu einer stabilen sessionId (SplitNode-Blätter binden hierüber).
    // sessions.sessionById ist nicht Q_INVOKABLE → hier per Iteration (kleine Listen).
    function sessionById(id) {
        for (let i = 0; i < sessions.count; ++i) {
            const s = sessions.sessionAt(i)
            if (s && s.sessionId === id) return s
        }
        return null
    }

    // --- Window-Anzeige (Sidebar-Kacheln berechnen Titel/Status in QML) ---------
    // Die aggregierten Rollen (Titel/Status/Attention/Controller) werden bewusst in QML
    // aus den Sessions abgeleitet statt in WindowModel — so bleibt das Model schlank.
    // Die Bindungen lesen window.sessionsRevision/windowsRevision mit, damit sie live sind.

    // sessionId des Blatts mit paneId im Baum eines (evtl. nicht aktiven) Windows.
    function sessionIdForPane(w, paneId) {
        if (!w) return -1
        let tree = null; try { tree = JSON.parse(w.layoutJson) } catch (e) { return -1 }
        let found = -1
        const walk = function(n) {
            if (!n || found >= 0) return
            if (n.children === undefined) { if (n.paneId === paneId) found = n.sessionId; return }
            for (let i = 0; i < n.children.length; ++i) walk(n.children[i])
        }
        walk(tree); return found
    }
    // Session-ID des AKTIVEN Panes eines Windows — das ist die Nummer, mit der man die
    // Sitzung per MCP anspricht (`send_text`, `read_screen` …), und genau das, was die
    // Kachel anzeigt (QTMUX-44). Beim aktiven Window ist der Live-Baum maßgeblich, sonst
    // das gespeicherte layoutJson. Fällt auf das erste Blatt zurück.
    function windowActiveSessionId(w) {
        if (!w) return -1
        if (w.windowId === window.activeWindowId) {
            const f = findLeaf(window.activePaneId)
            if (f && f.leaf) return f.leaf.sessionId
        }
        const sid = window.sessionIdForPane(w, w.activePaneId)
        if (sid >= 0) return sid
        const ids = w.sessionIds()
        return ids.length ? ids[0] : -1
    }
    // `speaker` (optional): die Sitzung, deren Titel gilt, statt der des aktiven Panes.
    function windowTitle(w, speaker) {
        if (!w) return qsTr("Fenster")
        // Aktive Session bestimmen — sie liefert den Auto-Titel UND den Aktivitäts-Indikator.
        const ids = w.sessionIds()
        let s = null
        if (ids.length) {
            let sid = window.sessionIdForPane(w, w.activePaneId)
            if (speaker !== undefined && speaker >= 0) sid = speaker
            s = (sid >= 0) ? window.sessionById(sid) : null
            if (!s) s = window.sessionById(ids[0])
        }
        if (w.name && w.name.length > 0) {
            // Umbenanntes Fenster: den DYNAMISCHEN Aktivitäts-Indikator der aktiven Session
            // voranstellen. Der Anwender kann ✳/Spinner nicht selbst tippen, soll das laufende
            // Arbeiten des Agenten aber trotzdem sehen. Bewusst NICHT statisch in w.name
            // gespeichert, damit der Indikator dem Wechsel ✳↔Spinner folgt. Enthält der Name
            // (etwa über MCP gesetzt) bereits einen Indikator, nicht doppeln.
            return sessions.titleWithName(w.name, s ? s.title : "")
        }
        if (!s) return qsTr("Fenster %1").arg(w.windowId)
        return s.title
    }
    // Arbeitsverzeichnis des gerade aktiven Panes — die Palette hat keine Kachel als
    // Bezug und muss es sich selbst holen (QTMUX-103).
    function currentWorkingDir() {
        return window.windowWorkingDir(windows.windowById(window.activeWindowId))
    }
    // Session des gerade aktiven Panes (oder null) — Bezugspunkt für alles, was die
    // Palette an die laufende Session schickt.
    function currentSession() {
        const sid = window.windowActiveSessionId(windows.windowById(window.activeWindowId))
        return sid >= 0 ? window.sessionById(sid) : null
    }
    // QTMUX-96: einen Projekt-Befehl als `/<name>` an die aktive Session schicken.
    // 🔑 Das Enter geht über `sessions.sendText` zeitlich abgesetzt raus (QTMUX-31) —
    // ein Agenten-TUI würde einen Block samt `\r` sonst als Einfügevorgang werten und
    // den Befehl nur in sein Eingabefeld schreiben, ohne ihn abzuschicken.
    function runProjectCommand(name) {
        const s = window.currentSession()
        if (!s) { window.notifyToast(qsTr("Keine aktive Session.")); return }
        const row = window.rowForSessionId(s.sessionId)
        if (row < 0) return
        sessions.sendText(row, "/" + name, true)
    }
    // Verzeichnis im Dateimanager öffnen (QTMUX-103). Schlägt das fehl, sagen wir es —
    // ein stumm wirkungsloser Menüpunkt ist schlimmer als eine Fehlermeldung.
    function openWorkingDir(dir) {
        if (!dir || dir.length === 0) return
        if (!App.openLocalPath(dir))
            window.notifyToast(qsTr("Verzeichnis lässt sich nicht öffnen: %1").arg(dir))
    }
    // Arbeitsverzeichnis des AKTIVEN Panes eines Windows (QTMUX-101/103). Leer, wenn es
    // keines gibt — serielle Sessions und Plugin-Backends haben kein Verzeichnis, und
    // genau daran hängen die Menüeinträge ihre `enabled`-Bedingung.
    function windowWorkingDir(w) {
        const sid = window.windowActiveSessionId(w)
        if (sid < 0) return ""
        const s = window.sessionById(sid)
        return s ? (s.workingDirectory || "") : ""
    }
    // Rastergröße des aktiven Panes als „80×24" (QTMUX-120). Leer, solange es keine
    // Session gibt. Die Werte kommen aus der Session, nicht aus dem TerminalItem —
    // Begründung an der Q_PROPERTY in Session.h (Entprellung, QTMUX-86).
    // Anzahl eingereihter Prompts über ALLE Panes des Windows (QTMUX-90). Nicht nur das
    // aktive: Eine Nachricht, die in einem Nachbar-Pane wartet, wäre sonst unsichtbar.
    function windowQueuedCount(w) {
        if (!w) return 0
        let n = 0
        const ids = w.sessionIds()
        for (let i = 0; i < ids.length; ++i) {
            const s = window.sessionById(ids[i])
            if (s) n += (s.queuedCount || 0)
        }
        return n
    }
    // Vorrang der Eingabe des Menschen: Hinweis „Von … — Nachricht wartet“ der ersten
    // Session des Windows, in der Einträge NUR deshalb warten, weil dort getippt und
    // noch nicht abgeschickt wurde. Leer, wenn das nirgends der Fall ist.
    function windowQueueNote(w) {
        if (!w) return ""
        const ids = w.sessionIds()
        for (let i = 0; i < ids.length; ++i) {
            const s = window.sessionById(ids[i])
            if (s && s.queueNote && s.queueNote.length > 0) return s.queueNote
        }
        return ""
    }
    // Erste Session des Windows mit wartenden Einträgen (-1 = keine) — Ziel des Dialogs.
    function windowQueueSid(w) {
        if (!w) return -1
        const ids = w.sessionIds()
        for (let i = 0; i < ids.length; ++i) {
            const s = window.sessionById(ids[i])
            if (s && (s.queuedCount || 0) > 0) return ids[i]
        }
        return -1
    }
    // Erste Session des Windows, in der der Mensch getippt und nicht abgeschickt hat.
    function windowOwnerTypingSid(w) {
        if (!w) return -1
        const ids = w.sessionIds()
        for (let i = 0; i < ids.length; ++i) {
            const s = window.sessionById(ids[i])
            if (s && s.ownerTyping) return ids[i]
        }
        return -1
    }
    function windowGridText(w) {
        const sid = window.windowActiveSessionId(w)
        if (sid < 0) return ""
        const s = window.sessionById(sid)
        if (!s || s.cols <= 0 || s.rows <= 0) return ""
        return s.cols + "×" + s.rows
    }
    // Icon der eingeklappten Seitenleiste (Design 2a). Der Agent hat Vorrang vor dem
    // Verbindungstyp: „läuft hier ein Agent" ist die Information, die man auf 52 px sucht.
    function sidebarIconFor(sid) {
        const s = sid >= 0 ? window.sessionById(sid) : null
        if (!s) return "terminal-window"
        if (s.agentId && s.agentId.length > 0) return "robot"
        switch (s.backendType) {          // Session::Type
        case 1: return "plugs"            // SSH
        case 2: return "usb"              // Seriell
        case 3: return "plugs"            // Plugin-Backend
        default: return "terminal-window" // lokale Shell
        }
    }
    // Zustandstext fürs Flyout, z. B. „wartet auf Eingabe · seit 40 s".
    // Gelesen wird die ACTIVITY der aktiven Session (Session::Activity) — das ist genau
    // das, was ein Agent selbst meldet (OSC 133 bzw. MCP `set_activity`), und derselbe
    // Wert, dessen Wechsel `activitySinceMs` datiert. Der Statuspunkt bleibt beim
    // aggregierten Backend-Zustand wie die aufgeklappte Kachel.
    function sidebarStateText(sid) {
        const s = sid >= 0 ? window.sessionById(sid) : null
        if (!s) return ""
        // Ein Stillstand (QTMUX-139) bringt seinen eigenen, schon datierten Text mit.
        if (s.stalled) return s.stallNote
        // Wartet eine Nachricht auf den Menschen, ist das die Auskunft, die er braucht.
        if (s.queueNote && s.queueNote.length > 0) return s.queueNote
        const label = s.needsAttention ? qsTr("braucht Aufmerksamkeit")
                    : s.activity === 0 ? qsTr("untätig")
                    : s.activity === 1 ? qsTr("arbeitet")
                    : s.activity === 2 ? qsTr("wartet auf Eingabe")
                    : s.activity === 3 ? qsTr("Fehler")
                    : qsTr("beendet")
        const since = window.sinceText(s.activitySinceMs)
        return since.length > 0 ? label + " · " + since : label
    }
    function sinceText(ms) {
        if (!ms || ms <= 0) return ""
        const sec = Math.max(0, Math.floor((Date.now() - ms) / 1000))
        if (sec < 60)   return qsTr("seit %1 s").arg(sec)
        if (sec < 3600) return qsTr("seit %1 min").arg(Math.floor(sec / 60))
        return qsTr("seit %1 h").arg(Math.floor(sec / 3600))
    }
    // Verzeichnis für die Anzeige kürzen: Home wird zu `~`. VERGLICHEN wird auf einer
    // normalisierten Kopie (QDir::homePath liefert `/`, die Shell meldet unter Windows `\`),
    // ANGEZEIGT wird der Originalpfad — sonst stünde dort `C:/Windows/System32`.
    // Der Vergleich geht gegen Gleichheit bzw. `home + "/"`, sonst würde `/Users/annabel`
    // als Home `/Users/anna` gelesen und der Pfad falsch gekürzt.
    function prettyDir(dir) {
        if (!dir || dir.length === 0) return ""
        const norm = dir.replace(/\\/g, "/")
        const home = (App.homeDir || "").replace(/\\/g, "/")
        // Gleiche Länge nach dem Ersetzen → der Index passt auch auf den Originalpfad.
        if (home.length > 0 && (norm === home || norm.startsWith(home + "/")))
            return "~" + dir.substring(home.length)
        return dir
    }
    // Name einer Sitzung in den Dialogen: der ihres Fensters, wie ihn die Seitenleiste zeigt.
    // Eine Quelle für alle Dialoge und die Übersicht: `SessionModel::displayName`.
    function sessionNameOf(sid, title) { return sessions.displayNameOf(sid) || title }
    // Fenster in eine Gruppe legen (leer = heraus). Ein Fenster im Projekt kann in keine (QTMUX-168):
    // Dann geschieht nichts, auch nicht mit seiner ruhenden, und der Mensch liest den Grund.
    function groupWindow(row, name) {
        const why = sidebarModel.groupLock(windows.windowAt(row)) || windows.setWindowGroup(row, name)
        if (why.length > 0) window.notifyToast(why)
    }
    function askGroupName(id) {
        const why = sidebarModel.groupLock(windows.windowById(id))
        if (why.length > 0) window.notifyToast(why)
        else groupNameDialog.start(id)
    }
    // Die sichtbaren Gruppen für die Menüleiste. Als Text, damit sie sich nur meldet, wenn sich wirklich
    // eine änderte: Welche sichtbar ist, hängt auch am Aufbau, und der meldet sich oft.
    // 🔑 `windows.groups()` ist eine Funktion, keine Property, und die Zähler müssen in den WERT eingehen: Aus
    // `(zähler, f())` streicht der QML-Compiler den ungenutzten linken Teil, und die Liste bliebe leer.
    readonly property string shownGroups: window.groupsRevision >= 0 && sidebarModel.revision >= 0
                                          ? JSON.stringify(windows.groups()) : "[]"
    readonly property string activeGroupLock: window.windowsRevision >= 0 && sidebarModel.revision >= 0
                                              ? sidebarModel.groupLock(window.activeWindowObj()) : ""

    // Anzeige einer Kachel der Seitenleiste in EINEM Objekt (QTMUX-167, Stufe 2, Tranche 4).
    // Jedes Feld ist genau der Ausdruck, den die Kachel vorher einzeln gerechnet hat. Alle
    // aufgerufenen Funktionen vertragen w === null (ein gelöschtes Window liest QML als null)
    // und werfen nicht; ein Wurf hier leerte sonst alle Felder auf einmal.
    // Die Sitzung, die der Mensch gerade vor sich hat; -1 = keine (anderes Programm vorn, Übersicht darüber).
    readonly property int frontSid: window.active && !window.overviewVisible && window.sessionsRevision >= 0
                                    && window.windowsRevision >= 0 ? window.windowActiveSessionId(window.activeWindowObj()) : -1
    function describeWindow(w) {
        // Im Aufbau spricht die Kachel für die Sitzung, die ihren Platz bestimmt, sonst wie immer
        // für das aktive Pane. Welche das ist, was sie tut und was die übrigen Panes haben, sagt
        // allein `sidebarModel`; ohne Aufbau wird das Auftragsbuch nicht gefragt.
        const extra = sidebarModel.hasStructure ? sidebarModel.details(w) : ({})
        const activeSid = window.speakerSid(w)
        const s = activeSid >= 0 ? window.sessionById(activeSid) : null
        const dir = s ? (s.workingDirectory || "") : ""
        return {
            title: window.windowTitle(w, extra.sid),
            dir: dir,
            prettyDir: window.prettyDir(dir),
            // Git-Branch (QTMUX-58): leer, wenn dort kein Repository liegt, die Session keine lokale
            // Shell ist oder das Verzeichnis von einem fremden Rechner gemeldet wurde
            // (Begründung an Session::refreshGitBranch).
            branch: s ? (s.gitBranch || "") : "",
            detached: s ? (s.gitDetached || false) : false,
            queuedN: window.windowQueuedCount(w),
            queueNote: window.windowQueueNote(w),
            queueSid: window.windowQueueSid(w),
            paneN: w ? w.sessionIds().length : 0,
            runState: window.windowRunState(w),
            attention: window.windowAttention(w),
            // Fehler, wartet, steht still über alle Panes (QTMUX-204).
            alerts: w ? sessions.alertFor(w.sessionIds(), window.frontSid) : ({}),
            controller: window.windowController(w),
            activeSid: activeSid,
            typingSid: window.windowOwnerTypingSid(w),
            icon: window.sidebarIconFor(activeSid),
            projectLine: window.projectLineOf(activeSid),
            task: extra.task || null,
            wait: extra.wait || null,
            // OSC 9;4, für jedes Fenster: der Fortschritt der Sitzung, für die die Kachel spricht.
            progress: s && s.progressActive ? { active: true, state: s.progressState, value: s.progressValue } : null,
            others: extra.others || []
        }
    }
    // Sitzung, die beim Ziehen und im Rollen-Dialog für ein Fenster steht: die, die seinen
    // Platz in der Leiste bestimmt, sonst die des aktiven Panes.
    function memberSidOf(row) {
        return window.speakerSid(windows.windowAt(row))
    }
    function speakerSid(w) {
        const sid = sidebarModel.hasStructure ? sidebarModel.speakerSid(w) : -1
        return sid >= 0 ? sid : window.windowActiveSessionId(w)
    }

    // Aggregierter Laufzustand (wie Session.state: 0 Start,1 Run,2 Warte,3 Fehler,4 Zu),
    // höchste Dringlichkeit gewinnt: Fehler > WartetEingabe > Läuft > Start > Zu.
    function windowRunState(w) {
        if (!w) return 0
        const ids = w.sessionIds(); let best = -1
        const prioOf = function(st) { return st === 3 ? 4 : st === 2 ? 3 : st === 1 ? 2 : st === 0 ? 1 : 0 }
        for (let i = 0; i < ids.length; ++i) {
            const s = window.sessionById(ids[i]); if (!s) continue
            if (best < 0 || prioOf(s.state) > prioOf(best)) best = s.state
        }
        return best < 0 ? 0 : best
    }
    function windowAttention(w) {
        if (!w) return false
        const ids = w.sessionIds()
        for (let i = 0; i < ids.length; ++i) { const s = window.sessionById(ids[i]); if (s && s.needsAttention) return true }
        return false
    }
    function windowController(w) {
        if (!w) return false
        const ids = w.sessionIds()
        for (let i = 0; i < ids.length; ++i) { const s = window.sessionById(ids[i]); if (s && s.mcpController) return true }
        return false
    }
    // Broadcast-Eingabe kommt aus einem Terminal, also vom Menschen: über den
    // Menschen-Eingang, damit jede Session ihren Merker „getippt, nicht abgeschickt“ führt.
    function broadcastWrite(data) { sessions.writeToAllFromUser(data) }
    function broadcastPaste(data) { sessions.pasteFromUser(sessions.sessionIds(), data) }
    function popupTermContextMenu(term) {
        // Link unter dem auslösenden Rechtsklick übernehmen (einmalig beim Öffnen —
        // das Menü ist modal, der Wert kann sich währenddessen nicht ändern).
        termContextMenu.linkTarget = term ? term.contextLinkTarget : ""
        termContextMenu.linkRevealable = termContextMenu.linkTarget !== ""
            && App.canRevealInFileManager(termContextMenu.linkTarget)
        termContextMenu.popup()
    }

    // Baum eines Windows auf die reinen Knoten-Properties reduzieren
    // ({paneId,sessionId} / {orientation,children,sizes}). Split-Proportionen (sizes)
    // werden zuvor über captureSplitStates() aus den Live-SplitViews eingesammelt.
    function serializeLayoutNode(n) {
        if (!n) return null
        if (n.children === undefined) return { paneId: n.paneId, sessionId: n.sessionId }
        const kids = []
        for (let i = 0; i < n.children.length; ++i) kids.push(serializeLayoutNode(n.children[i]))
        const o = { orientation: n.orientation, children: kids }
        if (n.sizes) o.sizes = n.sizes
        return o
    }
    function maxPaneIdIn(n) {
        if (!n) return 0
        if (n.children === undefined) return n.paneId
        let m = 0
        for (let i = 0; i < n.children.length; ++i) m = Math.max(m, maxPaneIdIn(n.children[i]))
        return m
    }

    // --- Window-Umschaltung & -Sync (QTMUX-83) -------------------------------
    function activeWindowObj() { return windows.windowById(window.activeWindowId) }
    // Gruppe des aktiven Windows („" = keine). Für das Session-Menü und die Palette.
    function activeWindowGroup() {
        // Im Projekt ruht die gespeicherte Gruppe: nichts anhaken, nichts zu entfernen.
        const w = window.activeGroupLock.length > 0 ? null : window.activeWindowObj()
        return w ? w.group : ""
    }

    // Live-SplitView-Größen als Proportionen in den Baum (node.sizes) übernehmen, damit
    // sie über Window-Wechsel und Serialisierung erhalten bleiben (Mechanik aus QTMUX-82).
    function captureSplitStates() {
        const walk = function(n) {
            if (!n || n.children === undefined) return
            const sv = n.__sv
            if (sv && sv.contentChildren && sv.contentChildren.length === n.children.length) {
                const horiz = (n.orientation === Qt.Horizontal)
                const total = horiz ? sv.width : sv.height
                if (total > 0) {
                    const sizes = []
                    for (let i = 0; i < n.children.length; ++i) {
                        const it = sv.contentChildren[i]
                        sizes.push((horiz ? it.width : it.height) / total)
                    }
                    n.sizes = sizes
                }
            }
            for (let i = 0; i < n.children.length; ++i) walk(n.children[i])
        }
        walk(window.layout)
    }

    // Den Live-Baum (window.layout) + aktives Pane ins aktive Window-Objekt zurückschreiben.
    function syncActiveTree() {
        const w = activeWindowObj()
        if (!w) return
        captureSplitStates()
        w.layoutJson = JSON.stringify(serializeLayoutNode(window.layout))
        w.activePaneId = window.activePaneId
        // Strukturänderung im aktiven Window (Split/Schließen/Pane-Wechsel) → die in QML
        // berechneten Kachel-Werte (Pane-Zahl, Session-ID des aktiven Panes) neu auswerten.
        // Ohne diesen Anker fror z. B. das ▦-Badge auf dem Stand beim Anlegen ein.
        window.windowsRevision = window.nextRevision(window.windowsRevision)
    }
    // persistLayout = syncActiveTree (Alias, in rebuildLayout genutzt).
    function persistLayout() { syncActiveTree() }

    // currentRow (= Session-Zeile des aktiven Panes) aus dem Live-Baum nachziehen.
    function syncCurrentRow() {
        const f = findLeaf(window.activePaneId)
        window.currentRow = (f && f.leaf) ? window.rowForSessionId(f.leaf.sessionId) : -1
    }

    // Ein Window aktivieren: aktuellen Baum sichern, den Baum des Zielfensters laden,
    // aktives Pane wiederherstellen, Layout neu bauen. Die anderen Windows laufen
    // unverändert weiter (ihre Sessions leben im Registry, nicht in der View).
    function loadWindow(id) {
        if (id < 0) return
        if (id === window.activeWindowId) { window.focusActivePane(); return }
        syncActiveTree()                       // aktuellen Stand sichern
        const w = windows.windowById(id)
        if (!w) return
        window.activeWindowId = id
        windows.setActiveRow(windows.rowForId(id))
        let tree = null
        try { tree = JSON.parse(w.layoutJson) } catch (e) { tree = null }
        window.layout = tree
        window.nextPaneId = Math.max(window.nextPaneId, window.maxPaneIdIn(window.layout) + 1)
        if (window.findLeaf(w.activePaneId)) window.activePaneId = w.activePaneId
        else { const fl = firstLeaf(window.layout); window.activePaneId = fl ? fl.paneId : -1 }
        syncCurrentRow()
        window.windowsRevision = window.nextRevision(window.windowsRevision)
        window.rebuildLayout()
    }
    function loadWindowRow(row) {
        const w = windows.windowAt(row)
        if (w) window.loadWindow(w.windowId)
    }

    // Neues Window mit genau einem Pane für die Session `row` anlegen und — sofern
    // `activate` nicht ausdrücklich false ist — aktivieren. Mit false entsteht nur die
    // Kachel in der Seitenleiste: aktives Window, aktives Pane, currentRow und der
    // Tastaturfokus bleiben unberührt (MCP-Hintergrund-Anlage).
    function openWindowWithSession(row, name, activate) {
        const s = sessions.sessionAt(row)
        if (!s) return -1
        const doActivate = (activate !== false)
        if (doActivate) syncActiveTree()       // bisheriges Window sichern
        const wr = windows.createWindow(name || "")
        const w = windows.windowAt(wr)
        const pid = window.nextPaneId++
        s.windowId = w.windowId
        w.layoutJson = JSON.stringify({ paneId: pid, sessionId: s.sessionId })
        w.activePaneId = pid
        if (!doActivate) { window.windowsRevision = window.nextRevision(window.windowsRevision); return wr }
        window.activeWindowId = -1             // Reload erzwingen
        window.loadWindow(w.windowId)
        return wr
    }

    // --- Per-Window-Persistenz (QTMUX-83, Stufe 3) --------------------------
    // Beim Start das persistierte `windows`-Schema wiederherstellen (Layout + Proportionen
    // + farbiger Scrollback je Pane). Migriert einmalig ein altes `sessions`-Profil.
    function restoreWindows() {
        // Restore-Modus: sonst erbt eine Session mit leerem `workingDir` das Verzeichnis
        // der zuletzt angelegten (SessionModel::createShellSession) — der Agent startete
        // dann im falschen Projekt. Der Guard hing bisher am toten restoreState()-Pfad.
        sessions.setRestoring(true)
        try { window._restoreWindowsInner() } finally { sessions.setRestoring(false) }
    }
    function _restoreWindowsInner() {
        // „Gar nicht wiederherstellen" (QTMUX-99): mit einer leeren Session starten und den
        // gespeicherten Stand NICHT anfassen — weder laden noch (beim Beenden) überschreiben,
        // s. persistWindows(). Die Migration läuft trotzdem: sie ist ein reiner Transform des
        // alten Schemas und muss auch dann erledigt sein, wenn gerade niemand restauriert.
        windows.runMigration()                    // altes sessions-Array -> windows (idempotent)
        if (!windows.restoresLayout(window.restoreSessionMode)) { newSession(); return }
        const data = windows.readWindows()
        if (!data.present || !data.windows || data.windows.length === 0) { newSession(); return }
        // QTMUX-166: Endete der Lauf davor hart, ist dies der Stand des letzten Takts —
        // der Bericht sagt es und nennt den Zeitpunkt.
        window.restoreHardEnd = data.clean === false
        window.restoreSavedAt = data.savedAt || 0
        window.nextPaneId = Math.max(1, data.nextPaneId)
        const activeRow = data.activeRow
        let activeWid = -1
        // QTMUX-166: zählen, wie viele Agenten je Verzeichnis zurückkommen — die
        // Übergangsregel gilt nur für einen, der dort allein steht.
        const counts = {}
        let agentsToRestore = 0
        const countLeaves = function(node) {
            if (!node) return
            if (node.children !== undefined) {
                for (let k = 0; k < node.children.length; ++k) countLeaves(node.children[k])
                return
            }
            const key = window._agentDirKey(node.cfg || {})
            if (key === "") return
            counts[key] = (counts[key] || 0) + 1
            ++agentsToRestore
        }
        if (window.restoreAgents)
            for (let i = 0; i < data.windows.length; ++i) {
                let tree = null
                try { tree = JSON.parse(data.windows[i].layoutJson || "null") } catch (e) {}
                countLeaves(tree)
            }
        window._restoreAgentCounts = counts
        for (let i = 0; i < data.windows.length; ++i) {
            const pw = data.windows[i]
            let tree = null
            try { tree = JSON.parse(pw.layoutJson) } catch (e) { tree = null }
            const built = window._restoreTreeLeaves(tree, pw.id)   // Sessions je Blatt erzeugen
            if (!built) continue                  // leeres/kaputtes Window überspringen
            const wr = windows.createWindowWithId(pw.id, pw.name || "", pw.group || "")
            const w = windows.windowAt(wr)
            w.layoutJson = JSON.stringify(built)
            w.activePaneId = pw.activePaneId
            if (i === activeRow) activeWid = pw.id
        }
        // Gruppen zu je EINEM Block zusammenziehen: createWindowWithId hängt nur an, und ein
        // gespeicherter Stand kann eine Gruppe verstreut tragen. Die aktive Zeile hängt an
        // der Window-ID (activeWid), nicht an der Zeilennummer, und verträgt das Umsortieren.
        windows.normalizeGroups()
        window._restoreAgentCounts = null
        // Der Übergang ist verbraucht, sobald einmal Agenten zurückgekommen sind.
        if (window.resumeTransition && agentsToRestore > 0) window.resumeTransition = false
        if (windows.count === 0) { newSession(); return }
        if (activeWid < 0) {
            const r = Math.max(0, Math.min(activeRow, windows.count - 1))
            activeWid = windows.windowAt(r).windowId
        }
        window.activeWindowId = -1
        window.loadWindow(activeWid)
        window.pruneAllHistory()                  // Dumps geschlossener Panes aufräumen
    }
    // Baut einen persistierten Baum (Blätter tragen `cfg`) in einen Live-Baum um: je Blatt
    // eine Session aus cfg erzeugen, sessionId zuweisen, Scrollback nach paneId laden.
    // Leere/kaputte Blätter (z. B. fehlendes Plugin) entfallen; Splits kollabieren dann.
    function _restoreTreeLeaves(node, windowId) {
        if (!node) return null
        if (node.children === undefined) {
            const row = window._createSessionFromCfg(node.cfg || {})
            if (row < 0) return null
            const s = sessions.sessionAt(row)
            if (s) s.windowId = windowId
            window.nextPaneId = Math.max(window.nextPaneId, (node.paneId || 0) + 1)
            // Farbiger Scrollback (muss VOR der ersten Ausgabe geladen sein). Im Modus
            // „ohne Verlauf" (QTMUX-99) bleibt er weg: Fenster, Panes und Arbeits-
            // verzeichnisse kommen zurück, die Terminals starten aber leer. Der Dump auf
            // der Platte bleibt liegen, auch beim Beenden (QTMUX-239) — ein späteres
            // Umschalten auf „alles" findet ihn wieder vor.
            if (s && windows.restoresHistory(window.restoreSessionMode))
                sessions.loadHistoryFor(row, node.paneId)
            else if (s)
                // Ehrlichkeits-Marker auch ohne Verlauf: Das Terminal startet leer,
                // aber die Shell ist genauso frisch wie im Full-Modus — sichtbar machen.
                sessions.skipHistoryFor(row, node.paneId)
            return { paneId: node.paneId, sessionId: s ? s.sessionId : -1 }
        }
        const kids = []
        for (let i = 0; i < node.children.length; ++i) {
            const c = window._restoreTreeLeaves(node.children[i], windowId)
            if (c) kids.push(c)
        }
        if (kids.length === 0) return null
        if (kids.length === 1) return kids[0]
        const o = { orientation: node.orientation, children: kids }
        if (node.sizes && node.sizes.length === kids.length) o.sizes = node.sizes
        return o
    }
    // Schlüssel „wo steht dieser Agent“ für die Übergangsregel: Art der Sitzung, Rechner,
    // Verzeichnis, Agent. Leer, wenn der Pane-Eintrag keinen Agenten trägt.
    function _agentDirKey(cfg) {
        const t = cfg.type || 0
        if (t !== 0 && t !== 1) return ""
        const line = cfg.agentCommand
                     || (t === 0 && sessions.isAgentCommand(cfg.program || "") ? cfg.program : "")
        if (!line) return ""
        return t + "|" + (cfg.host || "") + "|" + (cfg.user || "") + "|" + (cfg.workingDir || "")
               + "|" + sessions.agentIdOfCommand(line)
    }
    // `how` (QTMUX-210, gespeicherte Sicht): {agents: Bool} statt der Einstellungen für den Neustart. Fortgesetzt wird
    // dann genau das vermerkte Gespräch, sonst beginnt der Agent neu.
    function _createSessionFromCfg(cfg, how) {
        // QTMUX-166: Die dauerhafte Kennung der Sitzung muss VOR dem Anlegen feststehen
        // (sie geht in die Umgebung der Shell). Danach in jedem Fall leeren: Scheitert
        // das Anlegen, darf die nächste, fremde Sitzung sie nicht erben.
        sessions.setNextSessionUid(cfg.sessionUid || "")
        try { return window._createSessionFromCfgInner(cfg, how) }
        finally { sessions.setNextSessionUid("") }
    }
    function _createSessionFromCfgInner(cfg, how) {
        const agents = how ? how.agents : window.restoreAgents
        const mode = how ? 3 : window.resumeAgentMode          // 3 = genau die gemeldete Sitzung (ResumeMode::Reported)
        const t = cfg.type || 0                   // Session::Type: 0 Shell,1 Ssh,2 Serial,3 App
        if (t === 2) return sessions.createSerialSession(cfg.serialPort || "", cfg.baud || 115200)
        if (t === 3) return sessions.createPluginSession(cfg.pluginId || "", cfg.pluginType || "")
        // Agenten-Wiederherstellung (QTMUX-85, Vorgabe AUS): Der Agent lief nicht als
        // `program`, sondern wurde in die Shell getippt — er kommt darum als Kommando
        // über das Login-Script zurück, sobald der erste Prompt steht (nur Shell/SSH,
        // seriell und Plugin nehmen kein Login-Script).
        // 🔑 Die Startzeile MUSS als Argument von create*Session mitgehen: nur dort
        // steht sie VOR dem Start fest. Nachträglich gesetzt kann der Prompt schon
        // durch sein, und der Fallback-Timer wird erst beim nächsten Output scharf —
        // bei einer wartenden Shell kommt der nie.
        const wantsAgent = agents && !!cfg.agentCommand
        let ref = cfg.agentSessionRef || ""
        // QTMUX-166: Der Agent kann auch das PROGRAMM der Sitzung sein (so startet ein
        // steuernder Agent seine Worker). Dann geht die Fortsetzung in die Programmzeile.
        const progAgent = t === 0 && agents && !cfg.agentCommand
                          && sessions.isAgentCommand(cfg.program || "")
        // Wie der Agent zurückkommt, entscheidet EINE Stelle (AgentRegistry::restorePlan):
        // die bekannte Unterhaltung, ein frischer Start mit vorgegebener Kennung, im
        // einmaligen Übergang die jüngste im Verzeichnis — und der eine frische Versuch,
        // falls das Fortsetzen scheitert.
        const agentLine = progAgent ? cfg.program : (cfg.agentCommand || "")
        const counts = window._restoreAgentCounts
        const alone = !!counts && counts[window._agentDirKey(cfg)] === 1
        const plan = (wantsAgent || progAgent)
            ? sessions.agentRestorePlan(agentLine, mode, ref,
                                        !how && window.resumeTransition && !!counts, alone)
            : null
        if (plan) ref = plan.ref
        // REAKTIVIERT 2026-08-13 (Owner-Entscheid Stufe 2b, QTMUX-132): Der Riegel vom
        // 2026-08-07 („fest 0") ist zurückgenommen. Die Stufe-2-Messung zeigte die
        // Mechanik technisch intakt (Modus 3 tippte exakt `--resume <ref>`, echtes
        // claude lädt Wochen alte IDs); die damalige Unzuverlässigkeit lag mit hoher
        // Wahrscheinlichkeit an STILL reißenden Kennungs-Ketten. Konsequenz hier:
        // Der Ehrlichkeits-Marker sagt jetzt sichtbar, ob eine Fortsetzung
        // angefordert wurde oder der Agent frisch startet (`resuming` unten) —
        // ein still scheiterndes Feature würde zu Recht ein zweites Mal abgeschaltet.
        // Kennt die Registry die aufbewahrte Zeile nicht (mehr), geht sie unverändert
        // hinaus — wie bisher; fortsetzen lässt sich ein unbekannter Agent nicht.
        const launch = !wantsAgent ? "" : (plan.kind === 0 ? cfg.agentCommand : plan.command)
        // Fortsetzung angefordert = der Plan nimmt eine frühere Unterhaltung auf. Ein
        // Start mit vorgegebener Kennung ist ein FRISCHER Start.
        const resuming = wantsAgent && plan.resuming
        const program = progAgent ? plan.command : (cfg.program || "")
        const row = (t === 1)
            ? sessions.createSshSession(cfg.host || "", cfg.sshPort || 22, cfg.user || "",
                                        cfg.identity || "", launch)
            : sessions.createShellSession(cfg.workingDir || "", program, launch)
        // Die Kennung eines Programm-Agenten festhalten: Aus der Zeile liest die Sitzung
        // sie nur bei Agenten ab, deren Flags dafür belegt sind.
        if (row >= 0 && progAgent && ref !== "") sessions.setAgentSessionRef(row, ref)
        // … und aufbewahrt bleibt die Programmzeile OHNE die Argumente dieser
        // Fortsetzung, sonst hängte der nächste Start sie ein zweites Mal an.
        if (row >= 0 && progAgent) {
            sessions.setStoredProgram(row, cfg.program)
            // Scheitert das Fortsetzen, endet das Programm und mit ihm der Pane: Das
            // Backend startet dann EINMAL die frische Zeile (PtyBackend::setRespawn).
            sessions.setResumeFallback(row, plan.fallback, plan.fallbackRef)
        }
        // Das gemeldete Modell bleibt als Auskunft am Pane, bis der Agent es neu meldet.
        if (row >= 0 && cfg.agentModel && (wantsAgent || progAgent || cfg.agentCommand))
            sessions.setRestoredAgentModel(row, cfg.agentModel)
        if (row >= 0 && cfg.agentCommand) {
            if (wantsAgent) {
                sessions.markRestoredAgent(row, cfg.agentId || "", cfg.agentCommand, ref, resuming)
                // Der eine frische Versuch, falls es zu der Kennung kein Gespräch gibt.
                sessions.setResumeFallback(row, plan.fallback, plan.fallbackRef)
            }
            // Auch OHNE Wiederherstellung vormerken, sonst überschreibt das nächste
            // Beenden den gespeicherten Befehl mit Leer und ein späteres Einschalten
            // des Schalters fände nichts mehr vor.
            else sessions.seedAgentConfig(row, cfg.agentId || "", cfg.agentCommand, ref)
        }
        // QTMUX-166: Was aus dem Agenten wurde, für den Wiederherstellungsbericht. Ohne
        // Plan (Agenten werden nicht wiederhergestellt) gibt es kein Ergebnis und damit
        // keinen Bericht.
        if (row >= 0 && plan)
            sessions.setRestoreOutcome(row, plan.outcome,
                                       how ? 0 : cfg.restorePredicted === undefined ? -1 : cfg.restorePredicted)
        return row
    }

    // Beim Beenden alle Windows persistieren: je Blatt den SessionConfig (`cfg`) in den
    // Baum schreiben und den farbigen Scrollback nach paneId sichern.
    function persistWindows() {
        // ⚠️ QTMUX-99: Bei „gar nicht wiederherstellen" wird auch NICHT gespeichert. Sonst
        // schriebe das erste Beenden die eine frisch geöffnete Session über den gesamten
        // gespeicherten Stand — ein einmaliges Umstellen wäre unwiderruflich. Aus demselben
        // Grund unterbleibt hier das pruneHistoryExcept: die Dumps gehören zum eingefrorenen
        // Stand und dürfen nicht als „verwaist" weggeräumt werden.
        if (!windows.persistsOnQuit(window.restoreSessionMode)) return
        syncActiveTree()                          // aktives Window in sein layoutJson spiegeln
        const wins = []
        const paneKeys = []
        for (let i = 0; i < windows.count; ++i) {
            const w = windows.windowAt(i)
            const enriched = window._enrichTree(w.layoutJson, paneKeys)
            wins.push({ id: w.windowId, name: w.name || "", group: w.group || "",
                        activePaneId: w.activePaneId, layoutJson: enriched })
        }
        windows.writeWindows(wins, windows.activeRow, window.nextPaneId)
        sessions.pruneHistoryExcept(paneKeys)     // Dumps geschlossener Panes wegräumen
    }
    // --- Wiederherstellungsbericht (QTMUX-166, Entwurf Tafel 6) -----------------------
    // Zahlen und Einträge kommen aus sessions.restoreReport (Regeln: core/RestoreReport.h).
    // Die Hinweiszeile erscheint nur, wenn etwas anders kam, als vor dem Beenden angezeigt
    // war oder sich ein früherer Verlauf nicht lesen ließ (QTMUX-238); sie verschwindet mit × oder 15 s nach der ersten Eingabe. Der Zähler in der
    // Statusleiste steht unabhängig davon, solange eine Sitzung betroffen ist; ein Klick
    // darauf holt die Zeile mit offener Liste zurück.
    property var restoreReport: ({})
    readonly property int restoreEntries: (restoreReport.notExact || 0) + (restoreReport.historyUnread || 0)
    property bool restoreNoticeDismissed: false
    property bool restoreNoticeForced: false
    // Der Lauf davor endete hart (kein sauberes Beenden): eigener Anlass für die Zeile.
    property bool restoreHardEnd: false
    property double restoreSavedAt: 0
    readonly property bool restoreNoticeShown:
        !window._starting
        && (((restoreReport.notExact || 0) > 0
             && (restoreNoticeForced || (restoreReport.showsNotice === true && !restoreNoticeDismissed)))
            || ((restoreReport.historyUnread || 0) > 0 && (restoreNoticeForced || !restoreNoticeDismissed))
            || (restoreHardEnd && !restoreNoticeDismissed))
    function refreshRestoreReport() {
        window.restoreReport = sessions.restoreReport(window.resumeAgentMode, window.restoreAgents)
        if (window.restoreEntries === 0) window.restoreNoticeForced = false
    }
    function dismissRestoreNotice() {
        window.restoreNoticeDismissed = true
        window.restoreNoticeForced = false
        restoreNoticeTimer.stop()
    }
    // Den Bericht (wieder) zeigen: Zähler der Statusleiste und Befehlspalette — die
    // Palette ist der Tastaturweg, weil Tab im Terminal landet.
    function showRestoreReport() {
        const n = window.restoreEntries
        if (n === 0 && !window.restoreHardEnd) {
            window.notifyToast(qsTr("Nichts zu berichten: Alle Agenten sind exakt zurück."))
            return
        }
        window.restoreNoticeDismissed = false
        window.restoreNoticeForced = n > 0
        restoreNoticeTimer.stop()
        if (n > 0) Qt.callLater(restoreNotice.openList)
    }
    // Zeigt das Fenster der Sitzung UND macht ihr Pane aktiv (QTMUX-168, Nachbesserung P3):
    // Liegt die Sitzung in einem geteilten Fenster, war vorher das zuletzt aktive Pane dran.
    function openSessionById(sid) {
        const row = window.rowForSessionId(sid)
        const s = row >= 0 ? sessions.sessionAt(row) : null
        if (!s || s.windowId < 0) return
        const w = windows.windowById(s.windowId)
        if (!w) return
        if (s.windowId === window.activeWindowId) {
            const pid = window.paneIdOfSessionIn(window.layout, sid)
            // Ein gezoomtes anderes Pane verdeckte das Ziel (R3).
            if (pid >= 0 && window.zoomedPane >= 0 && window.zoomedPane !== pid) window.zoomedPane = -1
            if (pid >= 0) window.setActivePaneById(pid, window.paneItems[pid])
            window.focusActivePane()
            return
        }
        let tree = null
        try { tree = JSON.parse(w.layoutJson) } catch (e) { tree = null }
        const pid = window.paneIdOfSessionIn(tree, sid)
        if (pid >= 0) w.activePaneId = pid     // loadWindow übernimmt das gemerkte Pane
        window.loadWindow(s.windowId)
    }
    // --- Sitzungsnummern im Terminaltext und der Rückweg (QTMUX-222) ---------
    readonly property var openSessionIds: {
        const out = []
        if (window.sessionsRevision < 0 || window.windowsRevision < 0) return out
        for (let i = 0; i < sessions.count; ++i) {
            const s = sessions.sessionAt(i)
            if (s && s.windowId >= 0) out.push(s.sessionId)
        }
        return out
    }
    function followSessionLink(sid) {
        window.leaveOverview()
        window.openSessionById(sid)
        window.focusActivePane()
    }
    // Die Pille über „#19“. Name und Titel stammen von Programmen: einfacher Text, gekürzt, ohne Steuer- und
    // Richtungszeichen, und nur durch das letzte `arg` eines Satzes (ein „%1“ darin bleibt stehen). Seit wann die Nummer gilt, steht dabei: Jeder
    // Lauf von QTmux zählt neu, und Text, der älter ist (ein Protokoll, eine fortgesetzte Unterhaltung), meint eine andere.
    function sessionLinkText(sid) {
        const s = window.sessionsRevision >= 0 && window.windowsRevision >= 0 ? window.sessionById(sid) : null
        if (!s || s.windowId < 0) return qsTr("Die Sitzung #%1 ist nicht mehr offen").arg(sid)
        const plain = function(t, most = 40) {
            const c = Array.from((t || "").replace(/[\u0000-\u001f\u007f-\u009f\u2028\u2029]+/g, " ")
                                          .replace(/[\u00ad\u061c\u200b-\u200f\u202a-\u202e\u2060-\u206f\ufeff]/g, "").trim())
            return c.length > most ? c.slice(0, most - 1).join("") + "…" : c.join("")
        }
        const since = new Date(s.numberSinceMs)
        const today = since.toDateString() === new Date().toDateString()
        const name = plain(sessions.displayNameOf(sid))
        const m = sessions.membershipFor(sid)
        const place = m.projectName ? qsTr("Projekt: %1").arg(plain(m.projectName))
                    : m.familyName ? qsTr("Familie: %1").arg(plain(m.familyName)) : ""
        return [(Qt.platform.os === "osx" ? qsTr("⌘-Klick wechselt zu #%1") : qsTr("Strg-Klick wechselt zu #%1")).arg(sid)
                    + (name.length > 0 ? " " + qsTr("„%1“").arg(name) : ""),
                place, m.roleName || "", plain(window.sidebarStateText(sid), 120),
                qsTr("Nummer gilt seit %1").arg(today ? since.toLocaleTimeString(Qt.locale(App.language), "HH:mm")
                                                       : since.toLocaleString(Qt.locale(App.language), Locale.ShortFormat))]
                   .filter(t => t.length > 0).join(" · ")
    }
    // Zuletzt gezeigte Sitzungen, die jüngste zuerst; gleich, wodurch gewechselt wurde.
    property var shownSids: []
    readonly property int lastShownSid: {
        const now = statusBar.activeSid
        const sid = window.shownSids.find(s => s !== now && window.openSessionIds.includes(s))
        return sid === undefined ? -1 : sid
    }
    // Während ein Fenster lädt, nennt `activeSid` kurz andere Sitzungen. Gemerkt wird darum erst danach.
    function noteShownSession() {
        const now = statusBar.activeSid
        if (now < 0 || window.shownSids[0] === now) return
        window.shownSids = [now].concat(window.shownSids.filter(s => s !== now && window.openSessionIds.includes(s))).slice(0, 32)
    }
    Connections { target: statusBar; function onActiveSidChanged() { Qt.callLater(window.noteShownSession) } }
    function goBackToLastSession() {
        window.noteShownSession()
        const sid = window.lastShownSid
        if (sid >= 0) window.followSessionLink(sid)
    }
    function paneIdOfSessionIn(tree, sid) {
        let pid = -1
        window.forEachLeaf(tree, function(l) { if (pid < 0 && l.sessionId === sid) pid = l.paneId })
        return pid
    }
    function groupOfSession(sid) {
        const row = window.rowForSessionId(sid)
        const s = row >= 0 ? sessions.sessionAt(row) : null
        const w = (s && s.windowId >= 0) ? windows.windowById(s.windowId) : null
        return w ? (w.group || "") : ""
    }
    // Die Zeile im Flyout: Vorhersage für die Sitzung (`RestoreOutcome` als Zahl).
    // 0 = kein Agent, 7 = Fortsetzen abgeschaltet: Dort erscheint nichts.
    function restorePredictionOf(sid) {
        const row = window.rowForSessionId(sid)
        return row >= 0 ? sessions.restorePrediction(row, window.resumeAgentMode, window.restoreAgents) : 0
    }
    function restorePredictionReason(p) {
        switch (p) {
        case 2: return qsTr("Der Agent meldet seine Kennung nicht. Nach einem Neustart beginnt ein neues Gespräch.")
        case 4: return qsTr("Einstellung „Jüngste im Verzeichnis“: Nach einem Neustart läuft das jüngste Gespräch dieses Ordners.")
        case 6: return qsTr("Einstellung „Auswahl beim Start“: Nach einem Neustart wählen Sie das Gespräch selbst.")
        case 8: return qsTr("Der Agent kann ein Gespräch nicht gezielt fortsetzen. Nach einem Neustart beginnt ein neues.")
        }
        return ""
    }
    Connections {
        target: sessions
        function onRestoreReportChanged() { window.refreshRestoreReport() }
        function onCountChanged() { window.refreshRestoreReport() }
        // 15 s nach der nächsten Eingabe verschwindet die Zeile — auch eine, die über
        // den Zähler zurückgeholt wurde (am echten Fenster gemeldet: Sie blieb stehen).
        function onOwnerTyped() {
            if (window.restoreNoticeShown && !restoreNoticeTimer.running) restoreNoticeTimer.start()
        }
    }
    onResumeAgentModeChanged: window.refreshRestoreReport()
    onRestoreAgentsChanged: window.refreshRestoreReport()
    Timer { id: restoreNoticeTimer; interval: 15000; onTriggered: window.dismissRestoreNotice() }

    // QTMUX-166: Laufend speichern. Bisher schrieb nur das saubere Beenden; nach einem
    // Absturz oder Stromausfall kam der Stand vom letzten Beenden zurück. Geschrieben wird
    // die STRUKTUR (Windows, Panes, Sitzungs-Einträge), nicht der Verlauf: Die Dumps je
    // Pane schreibt weiter nur das Beenden. Wann das erlaubt ist, entscheidet
    // windows.mayAutosave (nie während des Starts, nie nach dem Beenden, nie ohne Window);
    // ob sich etwas geändert hat, windows.writeWindowsIfChanged.
    // ⚠️ Das aktive Window wird hier frisch aus `layout` gelesen, OHNE syncActiveTree():
    // das zählte `windowsRevision` hoch und ließe alle Kacheln neu rechnen, im Takt.
    function autosaveWindows() {
        if (typeof qtmuxScreenshotMode !== "undefined" && qtmuxScreenshotMode) return false
        if (!windows.mayAutosave(window.restoreSessionMode, window._starting, window._persisted)) return false
        captureSplitStates()
        const active = activeWindowObj()
        const wins = []
        for (let i = 0; i < windows.count; ++i) {
            const w = windows.windowAt(i)
            const isActive = (w === active)
            const json = isActive ? JSON.stringify(serializeLayoutNode(window.layout)) : w.layoutJson
            wins.push({ id: w.windowId, name: w.name || "", group: w.group || "",
                        activePaneId: isActive ? window.activePaneId : w.activePaneId,
                        layoutJson: window._enrichTree(json, [], false) })
        }
        return windows.writeWindowsIfChanged(wins, windows.activeRow, window.nextPaneId)
    }
    // Takt: spätestens alle 30 s, und 2 s nach einer Änderung an Windows oder Sitzungen.
    Timer {
        interval: 30000; repeat: true; running: !window._starting
        onTriggered: window.autosaveWindows()
    }
    Timer { id: autosaveSoon; interval: 2000; onTriggered: window.autosaveWindows() }
    Connections { target: windows; function onCountChanged() { autosaveSoon.restart() } }
    Connections { target: sessions; function onCountChanged() { autosaveSoon.restart() } }
    onWindowsRevisionChanged: autosaveSoon.restart()
    on_StartingChanged: if (!window._starting) {
        autosaveSoon.restart()
        window.refreshRestoreReport()
        Qt.callLater(() => { window.announcesRises = true })
    }

    // Persistierbaren Baum bauen: Blatt {paneId, cfg}; Scrollback je Pane sichern
    // (`withHistory` false = nur die Struktur, für das laufende Speichern).
    function _enrichTree(json, paneKeys, withHistory) {
        let tree = null; try { tree = JSON.parse(json) } catch (e) { return "null" }
        const walk = function(n) {
            if (!n) return null
            if (n.children === undefined) {
                const row = window.rowForSessionId(n.sessionId)
                let cfg = {}
                if (row >= 0) {
                    cfg = sessions.sessionConfig(row)
                    // QTMUX-166: die Vorhersage „exakt wiederherstellbar“ mitschreiben —
                    // der Bericht nach dem nächsten Start vergleicht damit (Hinweiszeile
                    // nur, wenn es anders kam, als hier angezeigt war).
                    cfg.restorePredicted = sessions.restorePrediction(row, window.resumeAgentMode,
                                                                      window.restoreAgents)
                    if (withHistory !== false) sessions.saveHistoryFor(row, n.paneId)
                    paneKeys.push(n.paneId)
                }
                return { paneId: n.paneId, cfg: cfg }
            }
            const kids = []
            for (let i = 0; i < n.children.length; ++i) { const c = walk(n.children[i]); if (c) kids.push(c) }
            if (kids.length === 0) return null
            if (kids.length === 1) return kids[0]
            const o = { orientation: n.orientation, children: kids }
            if (n.sizes) o.sizes = n.sizes
            return o
        }
        const built = walk(tree)
        return JSON.stringify(built)
    }
    // paneIds aller Windows sammeln und fremde .ans-Dumps entfernen.
    function pruneAllHistory() {
        const keys = []
        for (let i = 0; i < windows.count; ++i) {
            const w = windows.windowAt(i)
            const ids = w.paneIds()
            for (let k = 0; k < ids.length; ++k) keys.push(ids[k])
        }
        sessions.pruneHistoryExcept(keys)
    }

    // Beschneidet einen (als JSON übergebenen) Layout-Baum um alle Blätter, deren
    // sessionId in `idset` liegt; kollabiert leere/einelementige Splits. Für die NICHT
    // aktiven Windows (deren Baum als JSON im Window-Objekt liegt).
    function pruneTreeJson(json, idset) {
        let tree = null
        try { tree = JSON.parse(json) } catch (e) { return { json: "null", empty: true } }
        const prune = function(n) {
            if (!n) return null
            if (n.children === undefined) return (idset.indexOf(n.sessionId) >= 0) ? null : n
            const kept = []
            for (let i = 0; i < n.children.length; ++i) { const c = prune(n.children[i]); if (c) kept.push(c) }
            if (kept.length === 0) return null
            if (kept.length === 1) return kept[0]
            n.children = kept
            if (n.sizes && n.sizes.length !== kept.length) delete n.sizes
            return n
        }
        tree = prune(tree)
        return { json: JSON.stringify(tree), empty: !tree }
    }

    // Entfernte Sessions aus ALLEN Window-Bäumen tilgen; leer gewordene Windows schließen.
    function pruneSessionsFromWindows(ids) {
        if (!ids || ids.length === 0) return
        syncActiveTree()                       // aktives Window in sein layoutJson spiegeln
        const closeRows = []
        for (let i = 0; i < windows.count; ++i) {
            const w = windows.windowAt(i)
            const r = pruneTreeJson(w.layoutJson, ids)
            if (r.empty) closeRows.push(i)
            else w.layoutJson = r.json
        }
        let activeClosed = false
        for (let k = closeRows.length - 1; k >= 0; --k) {
            const w = windows.windowAt(closeRows[k])
            if (w && w.windowId === window.activeWindowId) activeClosed = true
            windows.closeWindow(closeRows[k])
        }
        // Verschwindet damit das LETZTE Fenster (z. B. `exit` in der einzigen Shell), ist
        // QTmux leer — dann beenden statt ein Geister-Fenster nachzuschieben (QTMUX-87).
        // Der Startup-Guard verhindert, dass ein kurzzeitig leerer Zustand während des
        // Restores die App beendet.
        if (windows.count === 0) {
            window.activeWindowId = -1
            window.layout = null
            if (!window._starting) window.requestQuit()
            return
        }
        if (activeClosed) {
            const nr = Math.max(0, Math.min(windows.activeRow >= 0 ? windows.activeRow : 0, windows.count - 1))
            const nw = windows.windowAt(nr)
            window.activeWindowId = -1
            window.loadWindow(nw.windowId)
        } else {
            // Aktives Window überlebte → Live-Baum aus dem (evtl. beschnittenen) layoutJson neu laden
            const w = activeWindowObj()
            let tree = null; try { tree = JSON.parse(w.layoutJson) } catch (e) { tree = null }
            window.layout = tree
            if (!findLeaf(window.activePaneId)) { const fl = firstLeaf(window.layout); window.activePaneId = fl ? fl.paneId : -1 }
            syncCurrentRow()
            window.windowsRevision = window.nextRevision(window.windowsRevision)
            window.rebuildLayout()
        }
    }

    // Ein Window (Tab) samt seiner Sessions schließen.
    // Das LETZTE Fenster zu schließen beendet QTmux (Anwender-Entscheidung, QTMUX-87):
    // vorher entstand stattdessen sofort ein neues, leeres Fenster mit höherer ID — das
    // sah aus wie ein durchlaufender Zähler und wirkte, als sei nichts geschlossen worden.
    // requestQuit() nutzt die normale Beenden-Rückfrage (listet die offenen Sitzungen).
    function closeWindowRow(row) {
        const w = windows.windowAt(row)
        if (!w) return
        if (windows.count <= 1) { window.requestQuit(); return }
        const wasActive = (w.windowId === window.activeWindowId)
        const sids = w.sessionIds()            // C++ QList<int> -> JS-Array
        // Erst das Window aus dem Model nehmen, damit das Session-Pruning es nicht mehr sieht.
        windows.closeWindow(row)
        if (wasActive) {
            window.activeWindowId = -1
            window.layout = null
            if (windows.count > 0) {
                const nr = Math.max(0, Math.min(windows.activeRow >= 0 ? windows.activeRow : row, windows.count - 1))
                const nw = windows.windowAt(nr)
                window.loadWindow(nw.windowId)
            }
        }
        for (let i = 0; i < sids.length; ++i) {
            const rr = window.rowForSessionId(sids[i])
            if (rr >= 0) sessions.closeSession(rr)
        }
    }

    function rebuildLayout() {
        // Pane-Zoom (QTMUX-59): zeigt ein Zoom-Pane das nicht mehr existiert, Zoom aufheben.
        if (window.zoomedPane >= 0 && !findLeaf(window.zoomedPane)) window.zoomedPane = -1
        window.paneCount = leafCount()
        paneTreeLoader.sourceComponent = null
        paneTreeLoader.sourceComponent = paneTreeComp
        focusActivePane()
        persistLayout()
    }

    // Pane-Zoom (QTMUX-59): das aktive Pane maximieren, OHNE den Layout-Baum neu zu bauen.
    // `zoomedPane` hält die gezoomte paneId; SplitNode blendet die Zweige, deren Teilbaum
    // die Zoom-Pane NICHT enthält, per visible:false aus (SplitView schließt sie aus, der
    // sichtbare Zweig füllt). Kein Rebuild → Fokus, SplitView-Proportionen und die
    // TerminalItems bleiben unangetastet; beim Aufheben kehrt exakt das alte Layout zurück.
    property int zoomedPane: -1
    function subtreeHasPane(node, id) {
        if (!node) return false
        if (node.children === undefined) return node.paneId === id       // Blatt
        for (let i = 0; i < node.children.length; ++i)
            if (subtreeHasPane(node.children[i], id)) return true
        return false
    }
    function toggleZoom() {
        if (window.zoomedPane >= 0) { window.zoomedPane = -1; return }
        if (leafCount() <= 1) return                       // nichts zu zoomen
        if (window.activePaneId < 0 || !findLeaf(window.activePaneId)) return
        window.zoomedPane = window.activePaneId
    }
    function zoomPaneById(id) {                              // für MCP zoom_pane
        if (id < 0) { window.zoomedPane = -1; return true }
        if (!findLeaf(id)) return false
        window.zoomedPane = id
        return true
    }

    // Aktives Pane setzen (per paneId) und currentRow nachziehen.
    function setActivePaneById(id, term) {
        window.activePaneId = id
        if (term) window.activeTerminal = term
        const f = findLeaf(id)
        if (f && f.leaf) window.currentRow = window.rowForSessionId(f.leaf.sessionId)
        const w = activeWindowObj()
        if (w) w.activePaneId = id       // aktives Pane im Window-Objekt merken
    }
    // Aktives Pane zyklisch wechseln (dir = +1/-1) — das Tastatur-/Befehls-Pendant zum
    // Mausklick ins Pane. Reihenfolge = Blattreihenfolge des Layout-Baums (forEachLeaf).
    function cyclePane(dir) {
        if (window.paneCount <= 1) return
        const ids = []
        forEachLeaf(window.layout, function(l) { ids.push(l.paneId) })
        if (ids.length === 0) return
        let i = ids.indexOf(window.activePaneId)
        if (i < 0) i = 0
        const ni = (i + dir + ids.length) % ids.length
        const t = window.paneItems[ids[ni]]
        window.setActivePaneById(ids[ni], t)
        if (t) t.forceActiveFocus()
    }
    readonly property bool paletteOpen: headerBar.paletteOpen
    // 🔑 Die Tastatur liegt nie auf dem bloßen Fensterinhalt, sonst gingen Tasten bis zum nächsten Klick ins
    // Leere. Dahin fällt sie, wenn verschwindet, was sie zurückbekommen sollte: Ein Dialog schließt, und die
    // Sitzung dahinter ist inzwischen zu Ende. Die Regel hängt am Fenster statt an den Dialogen; so gilt sie
    // für jeden, auch für den nächsten. Ein offener Dialog holt sie sich vorher selbst (DialogFocusGuard).
    // Ebenso die leere Hülle der geschlossenen Übersicht: Öffnet ein Dialog im selben Augenblick, merkt er sich
    // diese als Rückweg, und der wartende Griff nach dem Terminal kommt nicht mehr durch.
    function focusLost() {      // keine Bindung: Sie wäre im Handler noch die von vorher
        const f = window.activeFocusItem
        return f !== null && (f === window.contentItem || (f === overviewLoader && !window.overviewVisible))
    }
    onActiveFocusItemChanged: if (focusLost()) Qt.callLater(rescueFocus)
    // Prüfung und Zugriff im selben Augenblick: Was inzwischen den Fokus nahm, behält ihn.
    function rescueFocus() { if (window.focusLost()) window.focusPaneNow() }
    // Fokus (nach Item-Erzeugung) auf das aktive Pane legen.
    function focusActivePane() { Qt.callLater(function() { window.focusPaneNow() }) }
    function focusPaneNow() {
        // P2: Mit offener Übersicht gehört die Tastatur ihr, nicht dem verdeckten Terminal.
        if (window.overviewVisible) { window.focusOverview(); return }
        // Eine offene Befehlspalette behält sie: Entsteht oder endet dabei ein Fenster, tippte der
        // Mensch sonst mitten im Wort ins Terminal.
        if (window.paletteOpen) return
        const t = window.paneItems[window.activePaneId]
        if (t) { window.activeTerminal = t; t.forceActiveFocus() }
    }

    // Zeilenindex einer stabilen sessionId (sessions.rowForId ist nicht Q_INVOKABLE).
    function rowForSessionId(sid) {
        for (let i = 0; i < sessions.count; ++i) {
            const s = sessions.sessionAt(i)
            if (s && s.sessionId === sid) return i
        }
        return -1
    }
    // Window-Gruppen-Verschiebung (Palette/Menü/Drag). Reine Reihenfolge im WindowModel —
    // die Layout-Bäume bleiben unberührt (Blätter binden per sessionId).
    function moveGroupBy(name, dir)     { windows.moveGroup(name, dir) }
    function moveGroupToRow(name, row)  { windows.moveGroupToRow(name, row) }
    // Window per Drag umsortieren (übernimmt die Gruppe der neuen Nachbarschaft).
    function moveWindowRow(from, to)    { windows.moveWindow(from, to) }

    // Teilen: aktives Blatt im AKTIVEN Window durch einen Split [Blatt, neues Blatt]
    // ersetzen. Hat der Eltern-Split bereits dieselbe Orientierung, wird nur ein
    // Geschwister eingefügt — saubere verschachtelte H+V-Mischungen (QTMUX-3). Die neue
    // Session gehört demselben Window. Gibt die neue sessionId zurück (für MCP).
    // `activate` (Vorgabe true = GUI-Split) macht das neue Pane aktiv; mit false (MCP-
    // Vorgabe) behält das bisherige Pane Fokus und currentRow.
    function splitPane(orientation, activate) {
        const row = sessions.createShellSession("", window.defaultShellProgram)
        const s = sessions.sessionAt(row)
        if (s) s.windowId = window.activeWindowId
        const sid = s ? s.sessionId : -1
        const newLeaf = { paneId: window.nextPaneId++, sessionId: sid }
        const f = findLeaf(window.activePaneId)
        if (!f) {                                   // Fallback: ersetze die Wurzel
            window.layout = { orientation: orientation,
                              children: [window.layout, newLeaf] }
        } else if (f.parent && f.parent.orientation === orientation) {
            f.parent.children.splice(f.idx + 1, 0, newLeaf)
        } else {
            const replacement = { orientation: orientation,
                                  children: [f.leaf, newLeaf] }
            if (f.parent) f.parent.children[f.idx] = replacement
            else window.layout = replacement
        }
        if (activate !== false) {
            window.activePaneId = newLeaf.paneId
            window.currentRow = row
        }
        rebuildLayout()
        return sid
    }

    // Aktives Pane schließen. Ist es das letzte Pane des Windows, schließt das ganze
    // Window (Tab) — sonst nur dieses Pane samt seiner Session.
    function closePane() {
        if (leafCount() <= 1) { window.closeWindowRow(windows.rowForId(window.activeWindowId)); return }
        const f = findLeaf(window.activePaneId)
        if (!f || !f.parent) return
        const sid = f.leaf.sessionId
        const parent = f.parent
        parent.children.splice(f.idx, 1)
        collapseSplit(parent)        // Eltern-Split mit nur einem Kind kollabieren
        // Neues aktives Blatt wählen (irgendein verbleibendes).
        const fl = firstLeaf(window.layout)
        window.activePaneId = fl ? fl.paneId : -1
        syncCurrentRow()
        const r = window.rowForSessionId(sid)
        if (r >= 0) sessions.closeSession(r)   // -> onRowsRemoved beschneidet die Bäume
        rebuildLayout()
    }

    // Pane-Reorder (QTMUX-4): Inhalte (Session) zweier Blätter im aktiven Window tauschen.
    function swapPanes(idA, idB) {
        if (idA === idB) return
        const a = findLeaf(idA), b = findLeaf(idB)
        if (!a || !b) return
        const tmp = a.leaf.sessionId
        a.leaf.sessionId = b.leaf.sessionId
        b.leaf.sessionId = tmp
        window.activePaneId = idB
        syncCurrentRow()
        rebuildLayout()
    }

    // Welches Pane liegt unter einem Szenenpunkt? (für Drag-Reorder-Hit-Test)
    function paneIdAt(pt) {
        if (!pt) return -1
        for (const id in window.paneItems) {
            const t = window.paneItems[id]
            if (!t) continue
            const tl = t.mapToItem(null, 0, 0)   // Szenenkoordinaten der Term-Ecke
            if (pt.x >= tl.x && pt.x < tl.x + t.width &&
                pt.y >= tl.y && pt.y < tl.y + t.height)
                return parseInt(id)
        }
        return -1
    }
    // Drag-Reorder-Lebenszyklus (vom Greifpunkt im Pane-Header gesteuert).
    function beginPaneDrag(id) {
        window.dragPaneId = id
        window.dragOverPaneId = -1
    }
    function updatePaneDrag(scenePt) {
        window.dragScenePt = scenePt
        window.dragOverPaneId = paneIdAt(scenePt)
    }
    function endPaneDrag() {
        const target = paneIdAt(window.dragScenePt)
        const src = window.dragPaneId
        window.dragPaneId = -1
        window.dragOverPaneId = -1
        window.dragScenePt = null
        if (target >= 0 && src >= 0 && target !== src) swapPanes(src, target)
    }

    // --- Wiederhergestellte Fenstergeometrie auf einen VORHANDENEN Bildschirm holen ---
    // Ohne das startet QTmux unsichtbar, sobald der Monitor fehlt, auf dem es zuletzt
    // stand: der Prozess läuft, das Fenster existiert, gemalt wird daneben. Am 2026-07-31
    // genau so passiert — gespeichert war `window/x = 2881`, angeschlossen war nur ein
    // Bildschirm mit 2560 px Breite; gemessenes Fensterrechteck X = 2873…3847.
    // Nimmt das Fenster als Argument, weil das Einstellungsfenster dieselbe Prüfung
    // braucht (es persistiert `ui/prefsX|Y` genauso) und über `host.app` hier hereinruft.
    // Liefert true, wenn korrigiert wurde.
    function ensureWindowOnScreen(win) {
        return win ? App.ensureOnScreen(win) : false   // Regeln: WindowFit.h
    }

    // Beim Start die persistierten Sessions wiederherstellen; sonst eine neue öffnen.
    Component.onCompleted: {
        // Gespeichert sein kann eine kleinere Größe (Stände ohne Mindestgröße); die Einstellungen setzen sie
        // am Fenstersystem vorbei, das nur das Ziehen begrenzt.
        window.width = Math.max(window.width, window.minimumWidth)
        window.height = Math.max(window.height, window.minimumHeight)
        window.sidebarReady = true
        window.startSidebar()
        // ZUERST: sonst restauriert der Rest in ein unsichtbares Fenster hinein.
        if (window.ensureWindowOnScreen(window))
            console.log("QTmux: Fensterposition lag außerhalb aller Bildschirme — zurückgeholt.")
        if (terminalFontFamily === "") terminalFontFamily = App.defaultMonospaceFont()
        if (quakeMode) QuakeHotkey.setEnabled(true)
        // Eingeklappte Gruppen (QTMUX-42) aus den Einstellungen holen. Als JSON-Text
        // persistiert, weil Settings keine Listen speichert; defekter Inhalt darf den
        // Start nicht verhindern.
        try { window.collapsedGroups = JSON.parse(window.collapsedGroupsJson) || [] }
        catch (e) { window.collapsedGroups = [] }
        // Per-Window-Persistenz (Stufe 3): Windows + Layout + Proportionen + farbiger
        // Scrollback aus dem `windows`-Schema wiederherstellen (migriert einmalig ein
        // altes `sessions`-Profil). Kein sessions.restoreState() mehr — die Sessions
        // entstehen je Blatt aus dem gespeicherten cfg.
        // Gespeicherten Schalter an das Model durchreichen (QTMUX-89). Ausdrücklich hier
        // und nicht nur über onPreventSleepChanged: Entspricht der gespeicherte Wert der
        // Vorgabe, feuert beim Start gar kein Änderungssignal.
        sessions.preventSleep = window.preventSleep
        sessions.announceHyperlinks = window.announceHyperlinks   // VOR restoreWindows: gilt ab Start
        sessions.stallMinutes = window.stallMinutes   // QTMUX-139, derselbe Grund
        // QTMUX-166: Einstellung einmalig umstellen, VOR der Wiederherstellung.
        if (!window.resumeModeMigrated) {
            const mig = sessions.migratedResumeMode(window.resumeAgentMode, false)
            window.resumeAgentMode = mig.mode
            if (mig.transition) window.resumeTransition = true
            window.resumeModeMigrated = true
        }
        window.restoreWindows()
        window._starting = false   // ab jetzt darf ein leerer Fensterstand beenden
    }

    // Wird das Fenster (wieder) aktiv, den Tastaturfokus auf das aktive Pane legen,
    // damit man ohne Klick ins Terminal sofort tippen kann.
    onActiveChanged: if (active) { QuakeHotkey.refresh(); focusActivePane() }

    // Beim Schließen erst nachfragen (QTMUX-41), dann den Zustand sichern (braucht
    // laufende Prozesse für das aktuelle Arbeitsverzeichnis) und alle Prozesse/
    // Verbindungen beenden.
    // Dieser Handler ist der ZENTRALE Wächter: Seit Qt 6.5 läuft auch ein
    // Anwendungs-Quit (natives macOS-Menü/Cmd+Q, Qt.quit()) über das Schließen aller
    // Fenster — lehnt eines ab, bricht der Quit ab. Deshalb genügt es NICHT, nur die
    // Beenden-Aktion abzufangen; umgekehrt greift die Rückfrage hier auch für das
    // Fenster-Schließkreuz und Alt+F4.
    onClosing: (close) => {
        if (window.draftHoldsWindow()) { close.accepted = false; return }
        if (window.confirmQuit && !window.quitConfirmed && sessions.count > 0) {
            close.accepted = false
            quitConfirmDialog.open()
            return
        }
        if (!window._persisted) { window.persistWindows(); window._persisted = true }   // Stufe 3
        sessions.shutdownAll()
    }

    // Schutz vor SIGTERM/SIGINT (main.cpp ruft QCoreApplication::quit()): dann feuert
    // onClosing NICHT (kein Fenster-Schließen), aber aboutToQuit — hier noch persistieren,
    // solange die Screens leben. Der _persisted-Guard verhindert Doppel-Speichern (das
    // zweite liefe nach shutdownAll auf toten Screens → leerer Scrollback).
    property bool _persisted: false
    Connections {
        target: Qt.application
        function onAboutToQuit() {
            // Im stillen Screenshot-Modus NICHT persistieren (frischer Zustand würde sonst
            // das gespeicherte Layout überschreiben).
            if (typeof qtmuxScreenshotMode !== "undefined" && qtmuxScreenshotMode) return
            if (!window._persisted) { window.persistWindows(); window._persisted = true; sessions.shutdownAll() }
        }
    }

    // Fenstergeometrie + gewählter Session-Typ über Neustarts erhalten.
    Settings {
        category: "window"
        // Nicht überflüssig (QTMUX-246): Fehlt ein Schlüssel, merkt Settings beim Laden auch alles Folgende vor, mit der
        // Vorgabe statt dem gespeicherten Wert. Irgendein Änderungssignal NACH dem Laden merkt alles neu und richtig vor.
        Component.onCompleted: confirmQuitChanged()
        property alias x: window.x
        property alias y: window.y
        property alias width: window.width
        property alias height: window.height
        property alias newSessionType: window.newSessionType
        property alias defaultShellProgram: window.defaultShellProgram
        property alias terminalFontSize: window.terminalFontSize
        property alias terminalFontFamily: window.terminalFontFamily
        property alias terminalLigatures: window.terminalLigatures
        property alias terminalGpuRendering: window.terminalGpuRendering
        property alias announceHyperlinks: window.announceHyperlinks
        property alias quakeMode: window.quakeMode
        property alias copyOnSelect: window.copyOnSelect
        property alias rightClickPaste: window.rightClickPaste
        property alias pasteWarnMultiline: window.pasteWarnMultiline
        property alias altScrollMode: window.altScrollMode
        property alias appClipboardWrite: window.appClipboardWrite
        property alias confirmQuit: window.confirmQuit
        property alias confirmClose: window.confirmClose
        property alias restoreSessionMode: window.restoreSessionMode
        property alias preventSleep: window.preventSleep
        property alias mcpEnabled: window.mcpEnabled
        property alias stallMinutes: window.stallMinutes
        property alias restoreAgents: window.restoreAgents
        property alias resumeAgentMode: window.resumeAgentMode
        property alias resumeModeMigrated: window.resumeModeMigrated
        property alias resumeTransition: window.resumeTransition
        property alias collapsedGroups: window.collapsedGroupsJson

        // (paneLayout entfällt: das Split-Layout lebt jetzt je Window; die per-Window-
        //  Persistenz über Neustarts kommt in Stufe 3 als eigenes `windows`-Schema.)
    }

    // Ansichtszustand des Fensters. Bewusst ein ZWEITER Block mit eigener Kategorie
    // (`ui/*`), weil das keine Einstellungen im Sinne des Einstellungsdialogs sind,
    // sondern Zustand, den das Fenster über Neustarts mitnimmt — dieselbe Trennung, die
    // `windows/*` in WindowModel.cpp schon macht. Wer den Dialog auf Vollständigkeit
    // prüft, muss also BEIDE Blöcke lesen (Notiz in CLAUDE.md).
    Settings {
        category: "ui"
        Component.onCompleted: sidebarWidthChanged()   // wie oben (QTMUX-246)
        property alias sidebarWidth: window.sidebarWidth
        property alias sidebarCollapsed: window.sidebarCollapsed
        property alias statusBarVisible: window.statusBarVisible
    }

    // --- Einstellungen nach Reset/Import nachziehen (Stufe 6) ----------------
    // Ein `Settings`-Alias liest seinen Schlüssel nur beim Aufbau der Komponente. Wenn
    // `SettingsIo` die Schlüssel direkt entfernt oder überschreibt, zeigt die laufende
    // App also weiter den alten Stand — bis zum Neustart. Deshalb bekommt jeder Schlüssel
    // hier den Weg zurück in seine LIVE-Property; die Standardwerte stehen dabei genau
    // dort, wo die Property deklariert ist (nicht doppelt in C++).
    // Nicht behandelt (bewusst): `colorSchemes/*`, `hotkeys/*`, `profiles/*` — die halten
    // C++-Registries, die `SettingsIo` selbst neu einlesen lässt.
    // 🔑 Nebeneffekt, den wir NICHT bekämpfen: setzt eine Zeile hier eine Property auf
    // ihren Standard, merkt QML-`Settings` die Änderung und schreibt den Standardwert
    // wieder in die Einstellungen. Der Wert ist dann korrekt der Standard — der Schlüssel
    // kann aber wieder auftauchen. Das zu verhindern hieße, die Settings-Bindung zu
    // umgehen, und wäre teurer als der Nutzen.
    function applySettingValue(key) {
        const v = SettingsIo.valueFor(key)
        const missing = (v === undefined || v === null || v === "")
        const b = (def) => (v === undefined || v === null)
                           ? def : (v === true || v === 1 || v === "true" || v === "1")
        const i = (def) => missing ? def : parseInt(v)
        const s = (def) => (v === undefined || v === null) ? def : String(v)
        switch (key) {
        // Diese drei kennen ihren Standard in C++ (System-Sprache, System-Design,
        // QTMUX_MCP_PORT) — dort neu einlesen statt hier zu raten.
        case "ui/language":  App.reloadLanguage(); break
        case "ui/themeMode": Theme.reload(); break
        case "mcp/port":     mcp.reloadPort(); if (window.mcpEnabled) mcp.start(); break
        // Beide laden nur neu, was schon hört; nach einem Fehlschlag ist der neue Wert der nächste Versuch (start() tut nichts,
        // wenn er läuft).
        // Nur vom Zurücksetzen (SettingsIo::resetOnlyKeys), also immer der Standard.
        case "window/mcpEnabled": window.setMcpEnabled(true); break
        // QTMUX-127: Bind-Adresse liegt ebenfalls in C++ (Env vor Einstellung).
        // `mcp/token` steht bewusst NICHT in der Export-Allowlist (SettingsIo) — ein
        // Geheimnis gehört nicht in eine Datei, die weitergegeben wird — und kann
        // deshalb auch hier nicht ankommen.
        case "mcp/bindAddress": mcp.reloadNetworkConfig(); if (window.mcpEnabled) mcp.start(); break

        case "window/confirmQuit":          window.confirmQuit = b(true); break
        case "window/confirmClose":         window.confirmClose = i(0); break
        case "window/restoreSessionMode":   window.restoreSessionMode = i(2); break
        case "window/quakeMode":            window.quakeMode = b(false); break
        case "window/preventSleep":         window.preventSleep = b(false); break
        case "window/stallMinutes":         window.stallMinutes = i(5); break
        case "window/terminalFontFamily":   window.terminalFontFamily = s(""); break
        case "window/terminalFontSize":     window.terminalFontSize = i(13); break
        case "window/terminalLigatures":    window.terminalLigatures = b(false); break
        case "window/terminalGpuRendering": window.terminalGpuRendering = b(true); break
        case "window/announceHyperlinks":   window.announceHyperlinks = b(false); break
        case "window/defaultShellProgram":  window.defaultShellProgram = s(""); break
        case "window/copyOnSelect":         window.copyOnSelect = b(false); break
        case "window/rightClickPaste":      window.rightClickPaste = b(false); break
        case "window/pasteWarnMultiline":   window.pasteWarnMultiline = b(true); break
        case "window/altScrollMode":        window.altScrollMode = i(0); break
        case "window/appClipboardWrite":    window.appClipboardWrite = b(true); break
        case "window/restoreAgents":        window.restoreAgents = b(false); break
        case "window/resumeAgentMode":      window.resumeAgentMode = i(3); break
        }
    }
    Connections {
        target: SettingsIo
        function onChanged(keys) {
            for (let i = 0; i < keys.length; ++i) window.applySettingValue(keys[i])
            // Import und „Zurücksetzen“ schreiben an RoleSetup vorbei; der Hinweis liest neu.
            if (keys.indexOf("roles/suggestMode") >= 0) {
                window.proposalsRevision = window.nextRevision(window.proposalsRevision)
                if (roleSetup.suggestMode !== "never") roleSetup.refreshProposals()
            }
        }
    }

    // --- Zentrale Aktionen: im Menü UND per Shortcut/Button nutzbar ----------
    Action {
        id: actNewSession
        text: qsTr("Neue Session")
        shortcut: Hotkeys.bindings["actNewSession"]
        enabled: !prefs.capturing
        onTriggered: { window.leaveOverview(); window.newSession() }
    }
    // Neue, unabhängige QTmux-Instanz (eigener Prozess, eigenes Profil, freier MCP-Port).
    Action {
        id: actNewInstance
        text: qsTr("Neues Fenster")
        shortcut: Hotkeys.bindings["actNewInstance"]
        enabled: !prefs.capturing
        onTriggered: {
            const port = App.openNewInstance()
            if (port < 0) window.notifyToast(qsTr("Kein freier MCP-Port für eine neue Instanz gefunden."))
            else window.notifyToast(qsTr("Neues Fenster gestartet (MCP-Port %1).").arg(port))
        }
    }
    Action {
        id: actCloseSession
        text: window.overviewVisible ? qsTr("Übersicht schließen") : qsTr("Session schließen")
        shortcut: Hotkeys.bindings["actCloseSession"]
        // QTMUX-168, P1: Mit offener Übersicht schließt das Kürzel die Übersicht, nie ein
        // Terminal, das man nicht sieht (Annahme, Owner-Frage).
        enabled: (window.currentRow >= 0 || window.overviewVisible) && !prefs.capturing
        onTriggered: window.overviewVisible ? window.toggleOverview() : window.closeCurrent()
    }
    Action {
        id: actToggleTheme
        text: Theme.dark ? qsTr("Helles Design") : qsTr("Dunkles Design")
        shortcut: Hotkeys.bindings["actToggleTheme"]
        enabled: !prefs.capturing
        onTriggered: Theme.toggle()
    }
    Action {
        id: actQuit
        text: qsTr("Beenden")
        shortcut: Hotkeys.bindings["actQuit"]
        enabled: !prefs.capturing
        onTriggered: window.requestQuit()
    }
    // Einstellungen-Dialog öffnen (macOS: Cmd+, ; sonst Strg+,).
    Action {
        id: actSettings
        text: qsTr("Einstellungen …")
        // Bewusst KEIN StandardKey.Preferences: macOS verschiebt solche Aktionen ins
        // App-Menü und der In-Window-Shortcut greift dann nicht (Komma lief ins Terminal).
        // „Ctrl+," wird auf macOS zu Cmd+, gemappt — native Optik, aber zuverlässig.
        shortcut: Hotkeys.bindings["actSettings"]
        enabled: !prefs.capturing
        onTriggered: prefs.open()
    }
    // Terminal-Zoom: Schriftgröße global vergrößern/verkleinern/zurücksetzen.
    Action {
        id: actZoomIn
        text: qsTr("Schrift vergrößern")
        shortcut: StandardKey.ZoomIn        // Cmd++/Strg++ (inkl. „=" ohne Shift)
        enabled: !prefs.capturing
        onTriggered: (window.overviewVisible ? window.zoomOverview(1) : window.zoomTerminal(1))
    }
    Action {
        id: actZoomOut
        text: qsTr("Schrift verkleinern")
        shortcut: StandardKey.ZoomOut        // Cmd+-/Strg+-
        enabled: !prefs.capturing
        onTriggered: (window.overviewVisible ? window.zoomOverview(-1) : window.zoomTerminal(-1))
    }
    Action {
        id: actZoomReset
        text: qsTr("Schriftgröße zurücksetzen")
        shortcut: Hotkeys.bindings["actZoomReset"]
        enabled: !prefs.capturing
        onTriggered: (window.overviewVisible ? window.zoomOverview(0) : window.resetTerminalZoom())
    }
    // Seitenleiste ein-/ausklappen (Design 2a). Reine Ansichtseigenschaft des Fensters —
    // deshalb darf sie als checkbarer Menüeintrag bleiben (Regel: Menüs enthalten
    // Befehle, keine Einstellungen; Ausnahmen sind Ansichtsumschalter).
    Action {
        id: actToggleSidebar
        text: qsTr("Seitenleiste")
        shortcut: Hotkeys.bindings["actToggleSidebar"]
        checkable: true
        checked: !sidebarAuto.collapsed
        enabled: !prefs.capturing
        onTriggered: window.toggleSidebar()
    }

    // Statusleiste ein-/ausblenden (Design 1a, Teil B). Wie die Seitenleiste ein
    // Ansichtsumschalter, darf also checkbar im Menü stehen. Bewusst ohne Standard-
    // Kürzel: Tasten sind im Terminal knapp, und die Leiste blendet man selten um.
    Action {
        id: actToggleStatusBar
        text: qsTr("Statusleiste anzeigen")
        checkable: true
        checked: window.statusBarVisible
        enabled: !prefs.capturing
        onTriggered: window.statusBarVisible = !window.statusBarVisible
    }

    // Bildschirm leeren, Verlauf behalten (QTMUX-61).
    Action {
        id: actClearScreen
        text: qsTr("Bildschirm leeren")
        shortcut: Hotkeys.bindings["actClearScreen"]
        enabled: window.currentRow >= 0 && !prefs.capturing && !window.overviewVisible
        onTriggered: window.clearActiveScreen()
    }
    // Terminal-Eingabe zurücksetzen: hängende Maus-/Paste-Modi lösen (QTMUX-104).
    Action {
        id: actResetInput
        text: qsTr("Terminal-Eingabe zurücksetzen")
        shortcut: Hotkeys.bindings["actResetInput"]
        enabled: window.currentRow >= 0 && !prefs.capturing && !window.overviewVisible
        onTriggered: window.resetActiveInput()
    }
    // Broadcast-Input umschalten: Eingabe an alle Sessions.
    Action {
        id: actBroadcast
        text: qsTr("Eingabe an alle Sessions")
        shortcut: Hotkeys.bindings["actBroadcast"]
        enabled: !prefs.capturing && !window.overviewVisible
        checkable: true
        checked: window.broadcastInput
        onTriggered: window.broadcastInput = !window.broadcastInput
    }
    // Kopieren/Einfügen. Shortcut nur auf macOS (Cmd+C/V) — kapert dort NICHT das
    // Terminal-Ctrl+C (SIGINT). Auf Windows/Linux handhabt das TerminalItem selbst
    // Ctrl+Shift+C/V, damit Ctrl+C im Terminal weiter SIGINT bleibt.
    Action {
        id: actCopy
        text: qsTr("Kopieren")
        enabled: window.activeHasSelection && !prefs.capturing && !window.overviewVisible
        shortcut: Qt.platform.os === "osx" ? StandardKey.Copy : ""
        // Aus dem Pane mit Auswahl kopieren, nicht nur dem fokussierten (Copy-Bug):
        onTriggered: window.copyActiveSelection()
    }
    Action {
        id: actPaste
        text: qsTr("Einfügen")
        enabled: !prefs.capturing && !window.overviewVisible
        shortcut: Qt.platform.os === "osx" ? StandardKey.Paste : ""
        onTriggered: if (window.activeTerminal) window.activeTerminal.paste()
    }
    // Scrollback-Suche im aktiven Terminal öffnen (QTMUX-71). Die Find-Bar sitzt im Pane
    // (SplitNode.qml) und fokussiert sich selbst, sobald searchActive wird.
    Action {
        id: actFind
        text: qsTr("Im Terminal suchen …")
        shortcut: Hotkeys.bindings["actFind"]
        enabled: window.activeTerminal && !prefs.capturing && !window.overviewVisible
        onTriggered: if (window.activeTerminal) window.activeTerminal.beginSearch()
    }
    // Split-Panes: nebeneinander / untereinander teilen, aktives Pane schließen.
    Action {
        id: actSplitH
        text: qsTr("Nebeneinander teilen")
        shortcut: Hotkeys.bindings["actSplitH"]
        enabled: !prefs.capturing && !window.overviewVisible
        onTriggered: window.splitPane(Qt.Horizontal)
    }
    Action {
        id: actSplitV
        text: qsTr("Untereinander teilen")
        shortcut: Hotkeys.bindings["actSplitV"]
        enabled: !prefs.capturing && !window.overviewVisible
        onTriggered: window.splitPane(Qt.Vertical)
    }
    Action {
        id: actClosePane
        text: qsTr("Pane schließen")
        shortcut: Hotkeys.bindings["actClosePane"]
        enabled: window.paneCount > 1 && !prefs.capturing && !window.overviewVisible
        onTriggered: window.askClosePane(window.activePaneId)
    }
    Action {
        id: actNextPane
        text: qsTr("Nächstes Pane")
        shortcut: Hotkeys.bindings["actNextPane"]
        enabled: window.paneCount > 1 && !prefs.capturing && !window.overviewVisible
        onTriggered: window.cyclePane(1)
    }
    Action {
        id: actPrevPane
        text: qsTr("Vorheriges Pane")
        shortcut: Hotkeys.bindings["actPrevPane"]
        enabled: window.paneCount > 1 && !prefs.capturing && !window.overviewVisible
        onTriggered: window.cyclePane(-1)
    }
    Action {
        id: actZoomPane
        text: window.zoomedPane >= 0 ? qsTr("Pane-Zoom aufheben") : qsTr("Pane zoomen")
        shortcut: Hotkeys.bindings["actZoomPane"]
        enabled: (window.paneCount > 1 || window.zoomedPane >= 0) && !prefs.capturing && !window.overviewVisible
        onTriggered: window.toggleZoom()
    }
    // Befehlspalette: fokussiert das dauerhafte Such-/Befehlsfeld in der Toolbar
    // (öffnet dadurch das Befehls-Popup) und markiert den Inhalt zum Überschreiben.
    Action {
        id: actCommandPalette
        text: qsTr("Befehlspalette …")
        shortcut: Hotkeys.bindings["actCommandPalette"]
        enabled: !prefs.capturing
        onTriggered: headerBar.openPalette()
    }
    // Session-Navigation (nächste/vorige, mit Umlauf).
    Action {
        id: actNextSession
        text: qsTr("Nächste Session")
        shortcut: Hotkeys.bindings["actNextSession"]
        enabled: sessions.count > 1 && !prefs.capturing
        onTriggered: { window.leaveOverview(); window.cycleSession(1) }
    }
    Action {
        id: actPrevSession
        text: qsTr("Vorige Session")
        shortcut: Hotkeys.bindings["actPrevSession"]
        enabled: sessions.count > 1 && !prefs.capturing
        onTriggered: { window.leaveOverview(); window.cycleSession(-1) }
    }
    Action {
        id: actLastSession
        objectName: "actLastSession"
        text: qsTr("Zuletzt gezeigte Sitzung")
        shortcut: Hotkeys.bindings["actLastSession"]
        enabled: window.lastShownSid >= 0 && !prefs.capturing
        onTriggered: window.goBackToLastSession()
    }
    // Verbindungs-/Dialog-Aktionen (vorher nur Toolbar/Menü ohne Kürzel).
    Action {
        id: actNewSsh
        text: qsTr("Neue SSH-Verbindung …")
        shortcut: Hotkeys.bindings["actNewSsh"]
        enabled: !prefs.capturing
        onTriggered: { window.leaveOverview(); sshDialog.open() }
    }
    Action {
        id: actNewSerial
        text: qsTr("Neue serielle Verbindung …")
        shortcut: Hotkeys.bindings["actNewSerial"]
        enabled: !prefs.capturing
        onTriggered: { window.leaveOverview(); serialDialog.openDialog() }
    }
    Action {
        id: actConnections
        text: qsTr("Verbindungen verwalten …")
        shortcut: Hotkeys.bindings["actConnections"]
        enabled: !prefs.capturing
        onTriggered: prefs.open("verbindungen")
    }
    Action {
        id: actVault
        text: qsTr("Secrets-Vault …")
        shortcut: Hotkeys.bindings["actVault"]
        enabled: !prefs.capturing
        onTriggered: prefs.open("vault")
    }
    Action {
        id: actMcpToggle
        // Befehl, kein Zustand (Regel aus Teil A): der Text sagt, was der Klick TUT.
        text: mcp.listening ? qsTr("MCP-Server stoppen (%1:%2)").arg(mcp.effectiveBindAddress).arg(mcp.port)
                            : qsTr("MCP-Server starten")
        shortcut: Hotkeys.bindings["actMcpToggle"]
        enabled: !prefs.capturing
        onTriggered: window.toggleMcp()
    }
    // Online-Update, Vertrag V2: „Nach Updates suchen …“ ist der Weg von Hand. Der
    // Ablauf entscheidet, ob er einen schon bekannten Stand zeigt (Fund der stillen
    // Prüfung, laufender oder gescheiterter Download) oder neu prüft, und öffnet den
    // Dialog in beiden Fällen sofort (Signal dialogRequested).
    Action {
        id: actCheckUpdates
        text: qsTr("Nach Updates suchen …")
        enabled: !prefs.capturing
        onTriggered: Updates.openByHand()
    }
    Action {
        id: actAbout
        text: qsTr("Über QTmux")
        shortcut: Hotkeys.bindings["actAbout"]
        enabled: !prefs.capturing
        onTriggered: aboutDialog.open()
    }
    // Gesamten Inhalt selektieren (Design 1a, Bearbeiten-Menü). Kürzel NUR auf macOS:
    // Ctrl+A gehört unter Windows/Linux der Shell (readline `beginning-of-line`) —
    // dieselbe Abwägung wie bei Kopieren/Einfügen.
    Action {
        id: actSelectAll
        text: qsTr("Alles auswählen")
        shortcut: Qt.platform.os === "osx" ? StandardKey.SelectAll : ""
        enabled: window.activeTerminal && !prefs.capturing && !window.overviewVisible
        onTriggered: if (window.activeTerminal) window.activeTerminal.selectAll()
    }
    // Aktives Fenster (Sidebar-Kachel) umbenennen — bisher nur im Rechtsklick-Menü.
    Action {
        id: actRenameWindow
        text: qsTr("Umbenennen …")
        enabled: windows.count > 0 && !prefs.capturing && !window.overviewVisible
        onTriggered: {
            const w = window.activeWindowObj()
            if (w) windowRenameDialog.start(w.windowId, w.name)
        }
    }
    // Agent-Menü: Ereignis-Abos bzw. die Agenten-Seite der Einstellungen.
    Action {
        id: actAgentEvents
        text: qsTr("Agent-Ereignisse …")
        enabled: !prefs.capturing
        onTriggered: prefs.open("agenten", "agenten.notifications")
    }
    Action {
        id: actAgentPrefs
        text: qsTr("Agenten-Einstellungen …")
        enabled: !prefs.capturing
        onTriggered: prefs.open("agenten")
    }
    // Hilfe-Menü. Die Dokumentation liegt im öffentlichen Repository — im installierten
    // Programm ist das der einzige verlässlich erreichbare Ort (die Shell-Helfer und
    // docs/ liegen NICHT in den Paketen, s. QTMUX-38).
    Action {
        id: actDocs
        text: qsTr("Dokumentation")
        enabled: !prefs.capturing
        onTriggered: Qt.openUrlExternally("https://github.com/RealNobser/QTmux#readme")
    }
    Action {
        id: actHotkeyList
        text: qsTr("Tastenkürzel-Übersicht")
        enabled: !prefs.capturing
        onTriggered: prefs.open("hotkeys")
    }
    // Nur macOS: Standard-Einträge des Fenster-Menüs (s. Menüleiste unten).
    Action {
        id: actMinimizeWindow
        text: qsTr("Minimieren")
        shortcut: Qt.platform.os === "osx" ? "Ctrl+M" : ""
        enabled: !prefs.capturing
        onTriggered: window.showMinimized()
    }
    Action {
        id: actZoomWindow
        text: qsTr("Zoomen")
        enabled: !prefs.capturing
        onTriggered: window.visibility = (window.visibility === Window.Maximized
                                          ? Window.Windowed : Window.Maximized)
    }
    // Direktsprung zu Session 1..9 (feste, nicht konfigurierbare Kürzel — sonst
    // würden 9 Einträge die Kürzel-Liste überladen). Ctrl+<N> lädt Session N.
    Shortcut { sequence: "Ctrl+1"; enabled: !prefs.capturing; onActivated: if (windows.count > 0) { window.leaveOverview(); window.loadWindowRow(sidebarModel.sourceRow(0)) } }
    Shortcut { sequence: "Ctrl+2"; enabled: !prefs.capturing; onActivated: if (windows.count > 1) { window.leaveOverview(); window.loadWindowRow(sidebarModel.sourceRow(1)) } }
    Shortcut { sequence: "Ctrl+3"; enabled: !prefs.capturing; onActivated: if (windows.count > 2) { window.leaveOverview(); window.loadWindowRow(sidebarModel.sourceRow(2)) } }
    Shortcut { sequence: "Ctrl+4"; enabled: !prefs.capturing; onActivated: if (windows.count > 3) { window.leaveOverview(); window.loadWindowRow(sidebarModel.sourceRow(3)) } }
    Shortcut { sequence: "Ctrl+5"; enabled: !prefs.capturing; onActivated: if (windows.count > 4) { window.leaveOverview(); window.loadWindowRow(sidebarModel.sourceRow(4)) } }
    Shortcut { sequence: "Ctrl+6"; enabled: !prefs.capturing; onActivated: if (windows.count > 5) { window.leaveOverview(); window.loadWindowRow(sidebarModel.sourceRow(5)) } }
    Shortcut { sequence: "Ctrl+7"; enabled: !prefs.capturing; onActivated: if (windows.count > 6) { window.leaveOverview(); window.loadWindowRow(sidebarModel.sourceRow(6)) } }
    Shortcut { sequence: "Ctrl+8"; enabled: !prefs.capturing; onActivated: if (windows.count > 7) { window.leaveOverview(); window.loadWindowRow(sidebarModel.sourceRow(7)) } }
    Shortcut { sequence: "Ctrl+9"; enabled: !prefs.capturing; onActivated: if (windows.count > 8) { window.leaveOverview(); window.loadWindowRow(sidebarModel.sourceRow(8)) } }

    // Klick auf „wartet“, „Fehler“, „steht still“ (QTMUX-204): die nächste solche Sitzung hinter der aktiven,
    // in der Reihenfolge der Seitenleiste, mit Umlauf. Ist die aktive die einzige, gibt eine offene Übersicht den
    // Blick auf sie frei; sonst geschieht nichts, die Tastatur gehört danach aber in jedem Fall dem Terminal.
    function openNextSessionWith(alert) {
        const sid = sidebarModel.nextSessionWith(alert, statusBar.activeSid)
        if (sid < 0 || (sid === statusBar.activeSid && !window.overviewVisible)) { window.focusActivePane(); return }
        window.leaveOverview()
        window.openSessionById(sid)
    }

    // --- Statusleiste und Kopfleiste (qml/bars/) ------------------------------
    // Je Leiste EIN Block mit allem, was hinein- und herausgeht.
    footer: StatusBar {
        id: statusBar
        readonly property var actWin: window.windowsRevision >= 0 ? windows.windowById(window.activeWindowId) : null
        visible: window.statusBarVisible
        monoFamily: window.terminalFontFamily
        activeSid: window.sessionsRevision >= 0 ? window.windowActiveSessionId(actWin) : -1
        activeTitle: window.windowTitle(actWin)
        activePath: window.windowWorkingDir(actWin)
        activeDir: window.prettyDir(activePath)
        activeRunState: window.windowRunState(actWin)
        activeAttention: window.windowAttention(actWin)
        activeStateText: function() { return window.sidebarStateText(statusBar.activeSid) }
        gridText: window.windowsRevision >= 0 && window.sessionsRevision >= 0
                  ? window.windowGridText(windows.windowById(window.activeWindowId)) : ""
        sessionCount: sessions.count
        waitingCount: sessions.waitingCount
        errorCount: sessions.errorCount
        stalledCount: sessions.stalledCount
        // Ohne Familie und Projekt wird das Auftragsbuch nicht gefragt.
        decisionCount: sidebarModel.hasNodes ? taskBoard.waitingCount : 0
        notExactCount: window._starting ? 0 : window.restoreReport.notExact || 0
        mcpListening: mcp.listening
        mcpNetworkAccess: mcp.networkAccess
        mcpAddress: mcp.effectiveBindAddress
        mcpPort: mcp.port
        vaultUnlocked: Vault.unlocked
        broadcastOn: window.broadcastInput
        locked: window.overviewVisible
        schemeName: ColorSchemes.current
        onSessionRequested: window.focusActivePane()
        onOverviewRequested: window.overviewVisible = true
        onNextWaitingRequested: window.openNextSessionWith(SessionModel.WaitingAlert)
        onNextErrorRequested: window.openNextSessionWith(SessionModel.ErrorAlert)
        onNextStalledRequested: window.openNextSessionWith(SessionModel.StalledAlert)
        onRestoreReportRequested: window.showRestoreReport()
        onMcpToggleRequested: window.toggleMcp()
        onMcpSettingsRequested: prefs.open("agenten")
        onVaultRequested: prefs.open("vault")
        onBroadcastToggleRequested: window.broadcastInput = !window.broadcastInput
        onThemeToggleRequested: Theme.toggle()
        onAppearanceRequested: prefs.open("erscheinungsbild")
        announces: window.announcesRises
        onStationRequested: (forward) => window.nextStation("status", forward)
    }

    header: HeaderBar {
        id: headerBar
        newTypeLabel: window.typeLabel(window.newSessionType)
        hasSession: window.currentRow >= 0
        vaultUnlocked: Vault.unlocked
        broadcastOn: window.broadcastInput
        mcpListening: mcp.listening
        mcpNetworkAccess: mcp.networkAccess
        mcpAddress: mcp.effectiveBindAddress
        mcpPort: mcp.port
        overviewOpen: window.overviewVisible
        statusBarShown: window.statusBarVisible
        searchShortcutText: window.paletteKeys("actCommandPalette")
        shortcutOf: function(action) { return window.paletteKeys(action) }
        commandSource: function() { return window.paletteCommands() }
        onNewSessionRequested: window.openNewSession(window.newSessionType)
        onTypeMenuRequested: (anchor) => typeMenu.popup(anchor, 0, anchor.height)
        onSshRequested: { window.leaveOverview(); sshDialog.open() }
        onSerialRequested: { window.leaveOverview(); serialDialog.openDialog() }
        onConnectionsRequested: prefs.open("verbindungen")
        onVaultRequested: prefs.open("vault")
        onCloseRequested: window.closeCurrent()
        onSplitRequested: (orientation) => window.splitPane(orientation)
        onBroadcastToggleRequested: window.broadcastInput = !window.broadcastInput
        onOverviewToggleRequested: actOverview.trigger()
        onThemeToggleRequested: Theme.toggle()
        onMcpToggleRequested: window.toggleMcp()
        onSettingsRequested: prefs.open()
        onAboutRequested: aboutDialog.open()
        onLeaveRequested: window.focusActivePane()
        onStationRequested: (forward) => window.nextStation("header", forward)
    }
    // --- Leisten mit der Tastatur (QTMUX-204) ---
    // Tab geht Kopfleiste, Seitenleiste, Statusleiste, dann ins Terminal; was fehlt, wird übersprungen. Bei offener
    // Übersicht steht sie an der Stelle des Terminals, und die Seitenleiste ist keine Station.
    readonly property var stations: ["header", "sidebar", "status"]
    function enterStation(name) {
        return name === "header" ? headerBar.enterStation()
             : name === "status" ? statusBar.enterStation() : !window.overviewVisible && sidebar.enterNavigation()
    }
    // Ausdrücklich verlangt (Suche oder Kürzel): Eine ausgeblendete Statusleiste kommt dafür zurück.
    function showStatusStation() { window.statusBarVisible = true; window.enterStation("status") }
    function nextStation(from, forward) {
        const step = forward ? 1 : -1
        for (let i = window.stations.indexOf(from) + step; i >= 0 && i < window.stations.length; i += step)
            if (window.enterStation(window.stations[i])) return
        window.focusActivePane()
    }
    // Ab Werk ohne Kürzel: Die F-Tasten gehören dem Terminal.
    Action {
        id: actHeaderBarKeys
        text: qsTr("Kopfleiste mit der Tastatur bedienen")
        shortcut: Hotkeys.bindings["actHeaderBarKeys"]
        enabled: !prefs.capturing
        onTriggered: window.enterStation("header")
    }
    Action {
        id: actStatusBarKeys
        text: qsTr("Statusleiste mit der Tastatur bedienen")
        shortcut: Hotkeys.bindings["actStatusBarKeys"]
        enabled: !prefs.capturing
        onTriggered: window.showStatusStation()
    }
    // Erst nach dem Wiederherstellen, einen Durchlauf später: Was dann schon dasteht, ist nicht gestiegen.
    property bool announcesRises: false

    // Befehlspalette: feste Aktionen + je offener Session ein „Wechseln zu: …".
    // Kürzel-Anzeige der Palette: an die LIVE-Belegung (Hotkeys.bindings)
    // gebunden und nativ formatiert (macOS ⌘-Symbole) — wie in den Menüs.
    function paletteKeys(id) { return App.shortcutText(Hotkeys.bindings[id] || "") }
    function paletteCommands() {
        var c = [
            { safe: true, title: qsTr("Neues Fenster"),              sub: window.paletteKeys("actNewInstance"), icon: "terminal-window", run: function(){ actNewInstance.trigger() } },
            { shows: true, title: qsTr("Neue Session"),               sub: window.paletteKeys("actNewSession"), icon: "plus",            run: function(){ window.newSession() } },
            { title: qsTr("In die Warteschlange einreihen …"), sub: "", icon: "plus", keywords: "queue prompt warteschlange einreihen",
              run: function(){ queueTextDialog.start() } },
            { shows: true, title: qsTr("Neue SSH-Verbindung …"),      sub: window.paletteKeys("actNewSsh"), icon: "plugs",           run: function(){ sshDialog.open() } },
            { shows: true, title: qsTr("Neue serielle Verbindung …"), sub: window.paletteKeys("actNewSerial"), icon: "usb",             run: function(){ serialDialog.openDialog() } },
            { safe: true, title: qsTr("Verbindungen verwalten …"),   sub: window.paletteKeys("actConnections"), icon: "bookmark",        run: function(){ prefs.open("verbindungen") } },
            { safe: true, title: qsTr("Secrets-Vault …"),            sub: window.paletteKeys("actVault"), icon: "key",             run: function(){ prefs.open("vault") } },
            { safe: true, title: qsTr("Sicht speichern …"), sub: "", icon: "bookmark", keywords: "view save layout fenster speichern ansicht",
              run: function(){ viewSaveDialog.start() } },
            { safe: true, title: qsTr("Sichten …"), sub: "", icon: "bookmark", keywords: "view restore layout wiederherstellen gespeicherte sicht laden",
              run: function(){ viewsDialog.start() } },
            { title: qsTr("Session schließen"),          sub: window.paletteKeys("actCloseSession"), icon: "x",               run: function(){ window.closeCurrent() } },
            { title: qsTr("Nebeneinander teilen"),       sub: window.paletteKeys("actSplitH"), icon: "split-h",         run: function(){ window.splitPane(Qt.Horizontal) } },
            { title: qsTr("Untereinander teilen"),       sub: window.paletteKeys("actSplitV"), icon: "split-v",         run: function(){ window.splitPane(Qt.Vertical) } },
            { title: qsTr("Pane schließen"),             sub: window.paletteKeys("actClosePane"), icon: "x",               run: function(){ window.askClosePane(window.activePaneId) } },
            { title: qsTr("Schrift vergrößern"),         sub: "",             icon: "plus",            run: function(){ window.zoomTerminal(1) } },
            { title: qsTr("Schrift verkleinern"),        sub: "",             icon: "x",               run: function(){ window.zoomTerminal(-1) } },
            { title: qsTr("Schriftgröße zurücksetzen"),  sub: window.paletteKeys("actZoomReset"), icon: "gear",            run: function(){ window.resetTerminalZoom() } },
            { title: qsTr("Bildschirm leeren"),          sub: window.paletteKeys("actClearScreen"), icon: "x",             run: function(){ window.clearActiveScreen() } },
            { title: qsTr("Terminal-Eingabe zurücksetzen"), sub: window.paletteKeys("actResetInput"), icon: "terminal-window", run: function(){ window.resetActiveInput() } },
            { title: qsTr("Eingabe an alle Sessions"),   sub: window.paletteKeys("actBroadcast"), icon: "broadcast-input", run: function(){ window.broadcastInput = !window.broadcastInput } },
            { safe: true, title: qsTr("Design umschalten"),          sub: window.paletteKeys("actToggleTheme"), icon: "moon",            run: function(){ Theme.toggle() } },
            // Ansichtsumschalter auch hier, sonst wäre er nur im Menü und
            // am Splitter erreichbar (Regel aus QTMUX-46).
            { safe: true, title: sidebarAuto.collapsed ? qsTr("Seitenleiste ausklappen")
                                             : qsTr("Seitenleiste einklappen"),
              sub: window.paletteKeys("actToggleSidebar"), icon: "split-h",
              run: function(){ window.toggleSidebar() } },
            { safe: true, title: window.statusBarVisible ? qsTr("Statusleiste ausblenden")
                                             : qsTr("Statusleiste anzeigen"),
              sub: "", icon: "split-v",
              run: function(){ window.statusBarVisible = !window.statusBarVisible } },
            { safe: true, title: qsTr("Einstellungen …"),            sub: window.paletteKeys("actSettings"), icon: "gear",            run: function(){ prefs.open() } },
            { safe: true, title: qsTr("MCP-Server umschalten"),      sub: window.paletteKeys("actMcpToggle"), icon: "broadcast",       run: function(){ window.toggleMcp() } },
            // QTMUX-127: Der Netzzugang ist eine Sicherheitsentscheidung
            // und gehört deshalb NICHT als Ein-Klick-Schalter hierher —
            // die Palette führt zur Seite, entschieden wird dort (mit
            // Erklärtext und sichtbarem Token).
            { safe: true, title: mcp.networkAccess ? qsTr("MCP-Netzzugang: eingeschaltet (%1) …").arg(mcp.effectiveBindAddress)
                                       : qsTr("MCP im Netzwerk erreichbar machen …"),
              sub: "", icon: "broadcast",
              run: function(){ prefs.open("agenten", "agenten.mcp") } },
            { title: qsTr("Kopieren"),                   sub: App.shortcutText("Ctrl+C"), icon: "copy",            run: function(){ if (window.activeTerminal) window.activeTerminal.copy() } },
            { title: qsTr("Einfügen"),                   sub: App.shortcutText("Ctrl+V"), icon: "clipboard",       run: function(){ if (window.activeTerminal) window.activeTerminal.paste() } },
            { title: qsTr("Suchen (Scrollback)"),        sub: window.paletteKeys("actFind"), icon: "eye",             run: function(){ if (window.activeTerminal) window.activeTerminal.beginSearch() } },
            { shows: true, title: qsTr("Nächste Session"),            sub: window.paletteKeys("actNextSession"), icon: "terminal-window", run: function(){ window.cycleSession(1) } },
            { shows: true, title: qsTr("Vorige Session"),             sub: window.paletteKeys("actPrevSession"), icon: "terminal-window", run: function(){ window.cycleSession(-1) } },
            ...(window.lastShownSid < 0 ? [] : [
            { shows: true, title: qsTr("Zuletzt gezeigte Sitzung"),  sub: window.paletteKeys("actLastSession"), icon: "terminal-window", run: function(){ window.goBackToLastSession() } }]),
            { title: qsTr("Nächstes Pane"),              sub: window.paletteKeys("actNextPane"), icon: "split-h",         run: function(){ window.cyclePane(1) } },
            { title: qsTr("Vorheriges Pane"),            sub: window.paletteKeys("actPrevPane"), icon: "split-h",         run: function(){ window.cyclePane(-1) } },
            { title: window.zoomedPane >= 0 ? qsTr("Pane-Zoom aufheben") : qsTr("Pane zoomen"), sub: window.paletteKeys("actZoomPane"), icon: "eye", run: function(){ window.toggleZoom() } },
            { safe: true, title: qsTr("Ligaturen umschalten"),       sub: "",             icon: "terminal-window", run: function(){ window.terminalLigatures = !window.terminalLigatures } },
            { safe: true, title: qsTr("GPU-Rendering umschalten"),   sub: "",             icon: "terminal-window", run: function(){ window.terminalGpuRendering = !window.terminalGpuRendering } },
            { safe: true, title: window.announceHyperlinks ? qsTr("Hyperlinks der Programme nicht mehr ankündigen") : qsTr("Programmen melden, dass QTmux Hyperlinks versteht"),
              sub: "", icon: "terminal-window", run: function(){ window.announceHyperlinks = !window.announceHyperlinks } },
            { safe: true, title: qsTr("Auswahl automatisch kopieren"), sub: "",           icon: "copy",            run: function(){ window.copyOnSelect = !window.copyOnSelect } },
            { safe: true, title: qsTr("Rechtsklick fügt ein"),       sub: "",             icon: "clipboard",       run: function(){ window.rightClickPaste = !window.rightClickPaste } },
            { safe: true, title: qsTr("Programme dürfen die Zwischenablage füllen"), sub: "", icon: "clipboard", run: function(){ window.appClipboardWrite = !window.appClipboardWrite } },
            { safe: true, title: qsTr("Vor mehrzeiligem Einfügen warnen"), sub: "",       icon: "info",            run: function(){ window.pasteWarnMultiline = !window.pasteWarnMultiline } },
            { safe: true, title: qsTr("Mausrad in Vollbild-Anwendungen: nur auf Anforderung"), sub: "", icon: "terminal-window", run: function(){ window.altScrollMode = 0 } },
            { safe: true, title: qsTr("Mausrad in Vollbild-Anwendungen: immer"), sub: "", icon: "terminal-window", run: function(){ window.altScrollMode = 1 } },
            { safe: true, title: qsTr("Vor dem Beenden nachfragen"),  sub: "",             icon: "info",            run: function(){ window.confirmQuit = !window.confirmQuit } },
            { safe: true, title: qsTr("Vor dem Schließen nachfragen: immer"), sub: "",     icon: "info",            run: function(){ window.confirmClose = 0 } },
            { safe: true, title: qsTr("Vor dem Schließen nachfragen: nur wenn etwas läuft"), sub: "", icon: "info", run: function(){ window.confirmClose = 1 } },
            { safe: true, title: qsTr("Vor dem Schließen nachfragen: nie"), sub: "",       icon: "info",            run: function(){ window.confirmClose = 2 } },
            { safe: true, title: qsTr("Sessions wiederherstellen: gar nicht"), sub: "",    icon: "terminal-window", run: function(){ window.restoreSessionMode = 0 } },
            { safe: true, title: qsTr("Sessions wiederherstellen: ohne Verlauf"), sub: "", icon: "terminal-window", run: function(){ window.restoreSessionMode = 1 } },
            { safe: true, title: qsTr("Sessions wiederherstellen: alles"), sub: "",        icon: "terminal-window", run: function(){ window.restoreSessionMode = 2 } },
            { safe: true, title: window.preventSleep ? qsTr("Ruhezustand wieder zulassen") : qsTr("Ruhezustand verhindern, solange Agenten arbeiten"),
              sub: "", icon: "robot", run: function(){ window.preventSleep = !window.preventSleep } },
            // QTMUX-103: was im Kontextmenü liegt, muss auch die Palette können (QTMUX-46).
            { title: qsTr("Arbeitsverzeichnis öffnen"),   sub: "",             icon: "bookmark",        run: function(){ window.openWorkingDir(window.currentWorkingDir()) } },
            { title: qsTr("Pfad kopieren"),               sub: "",             icon: "copy",            run: function(){
                  const d = window.currentWorkingDir()
                  if (d.length === 0) { window.notifyToast(qsTr("Diese Session hat kein Arbeitsverzeichnis.")); return }
                  App.copyToClipboard(d); window.notifyToast(qsTr("Pfad kopiert: %1").arg(d)) } },
            // QTMUX-168: Köpfe und Kacheln ohne Maus.
            { safe: true, title: qsTr("Kopfleiste mit der Tastatur bedienen"), sub: window.paletteKeys("actHeaderBarKeys"), icon: "terminal-window",
              run: function(){ window.enterStation("header") } },
            { title: qsTr("Seitenleiste mit der Tastatur bedienen"), sub: "", icon: "terminal-window", run: function(){ sidebar.enterNavigation() } },
            { safe: true, title: qsTr("Statusleiste mit der Tastatur bedienen"), sub: window.paletteKeys("actStatusBarKeys"), icon: "terminal-window",
              run: function(){ window.showStatusStation() } },
            // QTMUX-166: Tastaturweg zum Wiederherstellungsbericht.
            { title: qsTr("Wiederherstellungsbericht zeigen"), sub: "", icon: "info", run: function(){ window.showRestoreReport() } },
            // QTMUX-167/172: dieselben Wege wie im Menü.
            { safe: true, title: qsTr("Projekt anlegen …"),          sub: "",             icon: "bookmark",        run: function(){ window.openProjectDialog(true) } },
            { safe: true, title: qsTr("Familie anlegen …"),          sub: "",             icon: "bookmark",        keywords: "familie gruppe projekte zuordnen family", run: function(){ window.openFamilyDialog("") } },
            { safe: true, title: qsTr("Rollensatz anlegen …"),       sub: "",             icon: "robot",           run: function(){ window.openRoleSetDialog() } },
            { safe: true, title: qsTr("Agenten beim Start wiederherstellen"), sub: "",     icon: "robot",           run: function(){ window.restoreAgents = !window.restoreAgents } },
            // Seit 2026-08-13 wieder da (Stufe 2b, QTMUX-132): Das Fortsetzen
            // wirkt wieder, also darf die Palette es wieder anbieten.
            { safe: true, title: qsTr("Unterhaltung fortsetzen: gar nicht"), sub: "",      icon: "robot",           run: function(){ window.resumeAgentMode = 0 } },
            { safe: true, title: qsTr("Unterhaltung fortsetzen: jüngste im Verzeichnis"), sub: "", icon: "robot",   run: function(){ window.resumeAgentMode = 1 } },
            { safe: true, title: qsTr("Unterhaltung fortsetzen: Auswahl beim Start"), sub: "", icon: "robot",       run: function(){ window.resumeAgentMode = 2 } },
            { safe: true, title: qsTr("Unterhaltung fortsetzen: gemeldete Sitzung"), sub: "", icon: "robot",        run: function(){ window.resumeAgentMode = 3 } },
            { safe: true, title: qsTr("Design: Wie System"),         sub: "",             icon: "gear",            run: function(){ Theme.mode = Theme.System } },
            { safe: true, title: qsTr("Design: Hell"),               sub: "",             icon: "sun",             run: function(){ Theme.mode = Theme.Light } },
            { safe: true, title: qsTr("Design: Dunkel"),             sub: "",             icon: "moon",            run: function(){ Theme.mode = Theme.Dark } },
            { safe: true, title: qsTr("Sprache: Deutsch"),           sub: "",             icon: "translate",       run: function(){ App.language = "de" } },
            { safe: true, title: qsTr("Sprache: English"),           sub: "",             icon: "translate",       run: function(){ App.language = "en" } },
            // Neu bzw. verschoben mit der Menü-Neuordnung (Design 1a, Teil A4):
            // was ein Menü zeigt, muss die Palette finden — und was die Menüs
            // verlassen hat, erst recht (Regel aus QTMUX-46).
            { title: qsTr("Alles auswählen"),            sub: Qt.platform.os === "osx" ? App.shortcutText("Ctrl+A") : "",
              icon: "copy",            run: function(){ if (window.activeTerminal) window.activeTerminal.selectAll() } },
            { title: qsTr("Fenster umbenennen …"),       sub: "",             icon: "terminal-window", run: function(){ actRenameWindow.trigger() } },
            { safe: true, title: qsTr("Agent-Ereignisse …"),         sub: "",             icon: "broadcast",       run: function(){ prefs.open("agenten", "agenten.notifications") } },
            { safe: true, title: qsTr("Dokumentation"),              sub: "",             icon: "info",            run: function(){ actDocs.trigger() } },
            { safe: true, title: qsTr("Tastenkürzel-Übersicht"),     sub: "",             icon: "command",         run: function(){ prefs.open("hotkeys") } },
            { safe: true, title: qsTr("Nach Updates suchen …"),      sub: "",             icon: "info",            run: function(){ actCheckUpdates.trigger() } },
            { safe: true, title: Updates.textRevision >= 0 ? Updates.text("set.auto") : "", sub: "", icon: "gear", run: function(){ Updates.autoCheck = !Updates.autoCheck } },
            { safe: true, title: qsTr("Über QTmux"),                 sub: window.paletteKeys("actAbout"), icon: "info",            run: function(){ aboutDialog.open() } },
            { safe: true, title: qsTr("Beenden"),                    sub: window.paletteKeys("actQuit"), icon: "x",               run: function(){ window.requestQuit() } },
        ]
        // Quake-Modus ist nur auf macOS aktiv (globaler Carbon-Hotkey).
        if (Qt.platform.os === "osx")
            c.push({ title: qsTr("Quake-Modus umschalten"), sub: "", icon: "terminal-window",
                     run: function(){ window.toggleQuake() } })
        c = c.concat(window.roleCommands())   // QTMUX-168
        // Je geladenem Plugin-Backend ein Eintrag (wie im „+"-Menü).
        var pts = Plugins.backendTypes
        for (let k = 0; k < pts.length; ++k) {
            c.push({ shows: true, title: qsTr("%1 (Plugin)").arg(pts[k].name), sub: qsTr("Neue Plugin-Session"),
                     icon: "robot",
                     run: (function(pt){ return function(){ window.newPluginSession(pt.pluginId, pt.typeId) } })(pts[k]) })
        }
        // Standard-Shell: hat mit der Menü-Neuordnung das Datei-Menü verlassen
        // (jetzt Einstellungen › Terminal) — je Shell ein Eintrag, damit die
        // Wahl ohne Umweg über den Dialog erreichbar bleibt.
        if (window.hasShellChoice) {
            let shs = sessions.availableShells()
            for (let s = 0; s < shs.length; ++s) {
                c.push({ safe: true, title: qsTr("Standard-Shell: %1").arg(shs[s].name),
                         sub: qsTr("Einstellungen"), icon: "terminal-window",
                         run: (function(p){ return function(){ window.defaultShellProgram = p } })(shs[s].program) })
            }
        }
        // Je Einstellungs-Kategorie ein Direktsprung (Teil A4) — die Menüs
        // führen jetzt nur noch auf zwei Seiten (Agenten, Tastenkürzel).
        var cats = prefs.categories
        for (let ci = 0; ci < cats.length; ++ci) {
            c.push({ safe: true, title: qsTr("Einstellungen: %1 …").arg(cats[ci].label),
                     sub: "", icon: cats[ci].icon,
                     run: (function(id){ return function(){ prefs.open(id) } })(cats[ci].id) })
        }
        // Je gespeichertem Profil ein Schnellverbinden.
        var profs = Profiles.profiles
        for (let j = 0; j < profs.length; ++j) {
            c.push({ shows: true, title: qsTr("Verbinden: %1").arg(profs[j].name),
                     sub: window.profileSummary(profs[j]),
                     icon: window.profileIcon(profs[j].type),
                     run: (function(p){ return function(){ window.connectProfile(p) } })(profs[j]) })
            // SFTP war bisher NUR über einen Profil-Button tief in den
            // Einstellungen erreichbar — hier je SSH-Profil (type 1) auffindbar.
            if (profs[j].type === 1)
                c.push({ safe: true, title: qsTr("SFTP: %1").arg(profs[j].name),
                         sub: window.profileSummary(profs[j]),
                         icon: "bookmark",
                         run: (function(p){ return function(){ window.openSftp(p) } })(profs[j]) })
        }
        // Window-Gruppen (QTMUX-83, Stufe 5): dieselben Operationen wie das
        // Rechtsklick-Menü der Kachel bzw. des Gruppenkopfs. Wirken auf das
        // AKTIVE Window (windows.activeRow wird ERST beim Ausführen gelesen).
        if (windows.count > 0) {
            let cw = window.activeWindowObj()
            let cwTitle = cw ? window.windowTitle(cw) : qsTr("Aktives Fenster")
            c.push({ title: qsTr("Fenster gruppieren …"), sub: cwTitle, icon: "bookmark",
                     run: function(){ window.askGroupName(window.activeWindowId) } })
            let gs = windows.groups()
            for (let gi = 0; gi < gs.length; ++gi) {
                c.push({ title: qsTr("Fenster zu Gruppe: %1").arg(gs[gi]), sub: cwTitle,
                         icon: "bookmark",
                         run: (function(n){ return function(){ window.groupWindow(windows.activeRow, n) } })(gs[gi]) })
            }
            c.push({ title: qsTr("Fenster aus Gruppe nehmen"), sub: cwTitle, icon: "x",
                     run: function(){ window.groupWindow(windows.activeRow, "") } })
            for (let gj = 0; gj < gs.length; ++gj) {
                c.push({ safe: true, title: qsTr("Gruppe umbenennen: %1 …").arg(gs[gj]), sub: qsTr("Gruppe"),
                         icon: "bookmark",
                         run: (function(n){ return function(){ groupNameDialog.startRename(n) } })(gs[gj]) })
                c.push({ safe: true, title: qsTr("Gruppe auflösen: %1").arg(gs[gj]), sub: qsTr("Gruppe"),
                         icon: "trash",
                         run: (function(n){ return function(){ windows.renameGroup(n, "") } })(gs[gj]) })
                c.push({ safe: true, title: qsTr("Gruppe nach oben: %1").arg(gs[gj]), sub: qsTr("Gruppe"),
                         icon: "bookmark",
                         run: (function(n){ return function(){ window.moveGroupBy(n, -1) } })(gs[gj]) })
                c.push({ safe: true, title: qsTr("Gruppe nach unten: %1").arg(gs[gj]), sub: qsTr("Gruppe"),
                         icon: "bookmark",
                         run: (function(n){ return function(){ window.moveGroupBy(n, 1) } })(gs[gj]) })
            }
        }
        for (let i = 0; i < windows.count; ++i) {
            let w = windows.windowAt(i)
            let t = window.windowTitle(w)
            c.push({ shows: true, title: qsTr("Wechseln zu: %1").arg(t), sub: qsTr("Fenster"),
                     icon: "terminal-window",
                     run: (function(id){ return function(){ window.loadWindow(id) } })(w.windowId) })
        }
        // QTMUX-96: was das PROJEKT im Arbeitsverzeichnis der aktiven
        // Session mitbringt — `.claude/commands`, `.claude/skills`,
        // `.gemini/commands`, `.junie/commands`, `.agents/skills`.
        // Ans Ende, weil die Liste projektabhängig lang wird; gefunden
        // wird sie über den Titel `/name` (ein getipptes „/" zeigt sie).
        // Läuft in der Session ein erkannter Agent, kommen nur dessen
        // eigene und die agentenneutralen zurück (Regel in C++).
        const pcDir = window.currentWorkingDir()
        if (pcDir.length > 0) {
            const pcSess = window.currentSession()
            const pcs = App.projectCommands(pcDir, pcSess ? (pcSess.agentId || "") : "")
            for (let pi = 0; pi < pcs.length; ++pi) {
                c.push({ title: "/" + pcs[pi].name,
                         // Ohne Beschreibung sagt wenigstens der Fundort,
                         // woher der Befehl kommt — erfunden wird nichts.
                         sub: pcs[pi].description.length > 0 ? pcs[pi].description
                                                             : pcs[pi].source,
                         icon: "command",
                         // Beschreibung mitsuchen: „test" soll den Befehl
                         // auch finden, wenn nur seine Beschreibung es sagt.
                         keywords: pcs[pi].description,
                         run: (function(n){ return function(){ window.runProjectCommand(n) } })(pcs[pi].name) })
            }
        }
        // QTMUX-168: Mit offener Übersicht ist nur da, was ausdrücklich gekennzeichnet
        // ist: `safe` (wirkt auf kein Terminal) oder `shows` (zeigt gezielt eine
        // Sitzung und schließt die Übersicht vorher). Ein neuer Eintrag ohne
        // Kennzeichen fehlt dort.
        return window.overviewVisible ? window.commandsForOverview(c) : c
    }

    // --- Menüleiste: sechs Menüs (Design 1a, Teil A) -------------------------
    // Leitregel: **ein Menü enthält Befehle, keine Zustände.** Checkbar bleiben genau die
    // drei Ansichtsumschalter dieses Fensters (Seitenleiste, Statusleiste, Broadcast);
    // alle früheren Einstellungs-Einträge (Standard-Shell, Beenden-Rückfrage, Restore-
    // Modi, Clipboard-Schalter, Design, Sprache, Agenten-Wiederherstellung) leben jetzt
    // in den Einstellungen UND in der Befehlspalette — nichts wurde unerreichbar
    // (Regel aus QTMUX-46, Abnahmekriterium der Arbeitsanweisung).
    menuBar: MenuBar {
        id: appMenuBar
        // ⚠️ `visible: false` an einem Menü blendet dessen Eintrag in der MenuBar NICHT aus
        // (am Bild belegt: „Fenster" stand auf Windows trotzdem da). Der MenuBar-Eintrag
        // verschwindet nur, wenn das Menü gar nicht mehr enthalten ist → auf Nicht-macOS
        // einmalig entfernen.
        Component.onCompleted: if (Qt.platform.os !== "osx") appMenuBar.removeMenu(macWindowMenu)
        ThemedMenu {
            title: qsTr("&Datei")
            ShortcutMenuItem { action: actNewInstance; icon.source: window.icon("terminal-window"); icon.color: Theme.menuIcon; icon.width: 16; icon.height: 16 }
            ShortcutMenuItem { action: actNewSession; icon.source: window.icon("plus"); icon.color: Theme.menuIcon; icon.width: 16; icon.height: 16 }
            // „Neu ▸“ bündelt die Session-Arten, die einen Dialog bzw. ein Plugin brauchen.
            ThemedMenu {
                title: qsTr("Neu")
                ShortcutMenuItem { action: actNewSsh;    icon.source: window.icon("plugs"); icon.color: Theme.menuIcon; icon.width: 16; icon.height: 16 }
                ShortcutMenuItem { action: actNewSerial; icon.source: window.icon("usb");   icon.color: Theme.menuIcon; icon.width: 16; icon.height: 16 }
                // Plugin-Backends (QTMUX-8): je geladenem Typ ein Eintrag, wie im „+"-Menü.
                Repeater {
                    model: Plugins.backendTypes
                    delegate: NameMenuItem {
                        required property var modelData
                        label: qsTr("%1 (Plugin)").arg(modelData.name)
                        icon.source: window.icon("robot")
                        icon.color: Theme.menuIcon; icon.width: 16; icon.height: 16
                        onTriggered: { window.leaveOverview(); window.newPluginSession(modelData.pluginId, modelData.typeId) }
                    }
                }
            }
            MenuSeparator {}
            ShortcutMenuItem { action: actConnections; icon.source: window.icon("bookmark"); icon.color: Theme.menuIcon; icon.width: 16; icon.height: 16 }
            ShortcutMenuItem { action: actVault;      icon.source: window.icon("key");      icon.color: Theme.menuIcon; icon.width: 16; icon.height: 16 }
            MenuSeparator {}
            // Unter macOS stehen beide im Programm-Menü statt hier: Qt erkennt sie am Text
            // (QQuickNativeMenuItem setzt TextHeuristicRole, qcocoamenuitem.mm vergleicht). Das gilt für
            // jeden Eintrag dieser Leiste, dessen Text so beginnt wie eines der Wörter dort. Gewollt sind nur
            // Einstellungen, Beenden, Über und die drei Einträge zum Bearbeiten; Wächter: test_menuroles.
            ShortcutMenuItem { action: actSettings; icon.source: window.icon("gear"); icon.color: Theme.menuIcon; icon.width: 16; icon.height: 16 }
            ShortcutMenuItem { action: actQuit }
        }
        ThemedMenu {
            title: qsTr("&Bearbeiten")
            // Strg+C/Strg+V sind im TerminalItem fest verdrahtet (Smart-Copy: kopiert bei
            // Auswahl, sonst SIGINT) — daher als Override anzeigen. macOS nutzt die
            // StandardKey-Shortcuts der Action (Cmd+C/V).
            ShortcutMenuItem { action: actCopy;  icon.source: window.icon("copy");      icon.color: Theme.menuIcon; icon.width: 16; icon.height: 16
                               shortcutOverride: Qt.platform.os === "osx" ? "" : "Ctrl+C" }
            ShortcutMenuItem { action: actPaste; icon.source: window.icon("clipboard"); icon.color: Theme.menuIcon; icon.width: 16; icon.height: 16
                               shortcutOverride: Qt.platform.os === "osx" ? "" : "Ctrl+V" }
            ShortcutMenuItem { action: actSelectAll }
            MenuSeparator {}
            ShortcutMenuItem { action: actFind; icon.source: window.icon("eye"); icon.color: Theme.menuIcon; icon.width: 16; icon.height: 16 }
            ShortcutMenuItem { action: actCommandPalette; icon.source: window.icon("command"); icon.color: Theme.menuIcon; icon.width: 16; icon.height: 16 }
        }
        ThemedMenu {
            title: qsTr("&Ansicht")
            ThemedMenu {
                title: qsTr("Teilen")
                ShortcutMenuItem {
                    action: actSplitH
                    icon.source: window.icon("split-h"); icon.color: Theme.menuIcon; icon.width: 16; icon.height: 16
                }
                ShortcutMenuItem {
                    action: actSplitV
                    icon.source: window.icon("split-v"); icon.color: Theme.menuIcon; icon.width: 16; icon.height: 16
                }
            }
            ShortcutMenuItem { action: actZoomPane; icon.source: window.icon("eye"); icon.color: Theme.menuIcon; icon.width: 16; icon.height: 16 }
            ShortcutMenuItem { action: actClosePane; icon.source: window.icon("x"); icon.color: Theme.menuIcon; icon.width: 16; icon.height: 16 }
            ShortcutMenuItem { action: actNextPane; enabled: window.paneCount > 1 && !window.overviewVisible }
            ShortcutMenuItem { action: actPrevPane; enabled: window.paneCount > 1 && !window.overviewVisible }
            MenuSeparator {}
            ThemedMenu {
                title: qsTr("Zoom")
                ShortcutMenuItem { action: actZoomIn }
                ShortcutMenuItem { action: actZoomOut }
                ShortcutMenuItem { action: actZoomReset }
            }
            MenuSeparator {}
            // QTMUX-61: leert nur die Ansicht, der Verlauf bleibt im Scrollback.
            ShortcutMenuItem { action: actClearScreen; icon.source: window.icon("x"); icon.color: Theme.menuIcon; icon.width: 16; icon.height: 16 }
            ShortcutMenuItem { action: actResetInput }
            MenuSeparator {}
            // Ansichtsumschalter (Design 1a): dürfen als checkbare Einträge bleiben, weil sie
            // Eigenschaften DIESES Fensters umschalten und keine Einstellungen.
            ShortcutMenuItem { action: actToggleSidebar }
            ShortcutMenuItem { action: actToggleStatusBar }
            ShortcutMenuItem { action: actOverview }   // QTMUX-168
            ShortcutMenuItem { action: actSaveView }   // QTMUX-210, bewusst ohne Kürzel
            ShortcutMenuItem { action: actViews }
            MenuSeparator {}
            // QTMUX-167: Projekt aus einem Vorschlag anlegen; abgelehnte zurückholen.
            ShortcutMenuItem {
                text: qsTr("Projekt anlegen …")
                icon.source: window.icon("bookmark"); icon.color: Theme.menuIcon; icon.width: 16; icon.height: 16
                onTriggered: window.openProjectDialog(true)
            }
            ShortcutMenuItem {
                objectName: "barCreateFamily"
                text: qsTr("Familie anlegen …")
                icon.source: window.icon("bookmark"); icon.color: Theme.menuIcon; icon.width: 16; icon.height: 16
                onTriggered: window.openFamilyDialog("")
            }
        }
        ThemedMenu {
            title: qsTr("&Session")
            ShortcutMenuItem { action: actNextSession }
            ShortcutMenuItem { action: actPrevSession }
            ShortcutMenuItem { action: actLastSession }
            MenuSeparator {}
            // ⚠️ Umbenennen und Gruppe wirken auf das **Window** (die Sidebar-Kachel), nicht
            // auf die einzelne Session — seit QTMUX-83 ist die Kachel ein Window mit eigenem
            // Split-Layout. Die Arbeitsanweisung sprach noch vom Split-Modell.
            ShortcutMenuItem { action: actRenameWindow; icon.source: window.icon("terminal-window"); icon.color: Theme.menuIcon; icon.width: 16; icon.height: 16 }
            ThemedMenu {
                id: barGroupMenu
                objectName: "barGroupMenu"
                title: qsTr("Gruppe")
                enabled: windows.count > 0 && !window.overviewVisible   // wirkt aufs aktive Fenster
                // Fenster im Projekt: der Grund als erste Zeile, darunter alles gesperrt (QTMUX-168).
                NameMenuItem {
                    objectName: "groupLockEntry"
                    label: window.activeGroupLock
                    enabled: false
                    visible: label.length > 0
                    height: visible ? implicitHeight : 0
                }
                // Kein Repeater: Der reiht Einträge, die nach dem Erzeugen des Menüs dazukommen, an
                // falscher Stelle ein (wie in WindowContextMenu.qml).
                Instantiator {
                    model: JSON.parse(window.shownGroups)
                    onObjectAdded: (index, object) => barGroupMenu.insertItem(index + 1, object)
                    onObjectRemoved: (index, object) => barGroupMenu.removeItem(object)
                    delegate: NameMenuItem {
                        required property string modelData
                        label: modelData
                        enabled: window.activeGroupLock.length === 0
                        icon.source: window.icon("bookmark"); icon.color: Theme.menuIcon; icon.width: 16; icon.height: 16
                        checkable: true
                        checked: window.groupsRevision >= 0 && window.activeWindowGroup() === modelData
                        onTriggered: window.groupWindow(windows.activeRow,
                                         window.activeWindowGroup() === modelData ? "" : modelData)
                    }
                }
                ShortcutMenuItem {
                    text: qsTr("Neue Gruppe …")
                    icon.source: window.icon("plus"); icon.color: Theme.menuIcon; icon.width: 16; icon.height: 16
                    enabled: window.activeGroupLock.length === 0
                    onTriggered: window.askGroupName(window.activeWindowId)
                }
                ShortcutMenuItem {
                    text: qsTr("Aus Gruppe entfernen")
                    icon.source: window.icon("x"); icon.color: Theme.menuIcon; icon.width: 16; icon.height: 16
                    enabled: window.groupsRevision >= 0 && window.activeWindowGroup().length > 0
                    onTriggered: window.groupWindow(windows.activeRow, "")
                }
            }
            MenuSeparator {}
            ShortcutMenuItem {
                action: actBroadcast
                icon.source: window.icon("broadcast-input"); icon.color: Theme.menuIcon; icon.width: 16; icon.height: 16
            }
            MenuSeparator {}
            ShortcutMenuItem { action: actCloseSession; icon.source: window.icon("x"); icon.color: Theme.menuIcon; icon.width: 16; icon.height: 16 }
        }
        ThemedMenu {
            title: qsTr("A&gent")
            ShortcutMenuItem {
                text: qsTr("Neue Agent-Session …")
                icon.source: window.icon("robot"); icon.color: Theme.menuIcon; icon.width: 16; icon.height: 16
                onTriggered: { window.leaveOverview(); window.newSession() }
            }
            ShortcutMenuItem { action: actAgentEvents; icon.source: window.icon("broadcast"); icon.color: Theme.menuIcon; icon.width: 16; icon.height: 16 }
            // QTMUX-172: je Rolle der Vorlage eine Sitzung für ein Verzeichnis.
            ShortcutMenuItem {
                text: qsTr("Rollensatz anlegen …")
                icon.source: window.icon("robot"); icon.color: Theme.menuIcon; icon.width: 16; icon.height: 16
                enabled: !roleSetDialog.busy
                onTriggered: window.openRoleSetDialog()
            }
            MenuSeparator {}
            // Befehl, kein Zustand: der Text benennt, was der Klick TUT.
            ShortcutMenuItem { action: actMcpToggle; icon.source: window.icon("broadcast"); icon.color: Theme.menuIcon; icon.width: 16; icon.height: 16 }
            MenuSeparator {}
            ShortcutMenuItem { action: actAgentPrefs; icon.source: window.icon("gear"); icon.color: Theme.menuIcon; icon.width: 16; icon.height: 16 }
        }
        // Nur macOS: dort erwartet man ein Fenster-Menü. „Alle nach vorne" fehlt bewusst —
        // QTmux fährt ein Fenster je Prozess (actNewInstance startet einen neuen), und Qt
        // Quick bietet dafür keine Aktion.
        ThemedMenu {
            id: macWindowMenu
            title: qsTr("&Fenster")
            ShortcutMenuItem { action: actMinimizeWindow }
            ShortcutMenuItem { action: actZoomWindow }
        }
        ThemedMenu {
            title: qsTr("&Hilfe")
            ShortcutMenuItem { action: actDocs; icon.source: window.icon("info"); icon.color: Theme.menuIcon; icon.width: 16; icon.height: 16 }
            ShortcutMenuItem { action: actHotkeyList; icon.source: window.icon("command"); icon.color: Theme.menuIcon; icon.width: 16; icon.height: 16 }
            MenuSeparator {}
            ShortcutMenuItem { action: actCheckUpdates; icon.source: window.icon("info"); icon.color: Theme.menuIcon; icon.width: 16; icon.height: 16 }
            ShortcutMenuItem { action: actAbout; icon.source: window.icon("info"); icon.color: Theme.menuIcon; icon.width: 16; icon.height: 16 }
        }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // --- Vertikale Sidebar ----------------------------------------------
        Sidebar {
            id: sidebar
            windowModel: windows
            activeRow: windows.activeRow
            orderModel: sidebarModel
            dropCheck: function(row, kind, nodeId) {
                return roleOverview.dropCheck(roleOverview.uidForId(window.memberSidOf(row)), kind, nodeId, "")
            }
            compact: sidebarAuto.collapsed
            autoCollapsed: sidebarAuto.autoCollapsed
            sudden: window.sidebarSudden
            targetWidth: window.sidebarEffectiveWidth
            sessionsRevision: window.sessionsRevision
            windowsRevision: window.windowsRevision
            groupsRevision: window.groupsRevision
            monoFamily: window.terminalFontFamily
            newTypeLabel: window.typeLabel(window.newSessionType)
            toggleShortcutText: App.shortcutText(actToggleSidebar.shortcut)
            describeWindow: function(w) { return window.describeWindow(w) }
            isGroupCollapsed: function(name) { return window.isGroupCollapsed(name) }
            groupSize: function(name) { return window.groupSize(name) }
            stateText: function(sid) { return window.sidebarStateText(sid) }
            restorePrediction: function(sid) { return window.restorePredictionOf(sid) }
            restoreReason: function(p) { return window.restorePredictionReason(p) }
            // Der Chevron schaltet über die Aktion (sie trägt `enabled: !prefs.capturing`).
            onToggleRequested: actToggleSidebar.trigger()
            onNewSessionRequested: window.openNewSession(window.newSessionType)
            onTypeMenuRequested: (anchor) => { sidebar.openMenu = typeMenu; typeMenu.popup(anchor, 0, anchor.height) }
            onGroupToggleRequested: (name) => window.toggleGroupCollapsed(name)
            onGroupMenuRequested: (name) => { groupMenu.groupName = name; window.popupSidebarMenu(groupMenu) }
            onNavigationLeft: window.focusActivePane()
            onStationRequested: (forward) => window.nextStation("sidebar", forward)
            onGroupMoveRequested: (name, row) => window.moveGroupToRow(name, row)
            // P1: Ein Klick zeigt gezielt dieses Fenster; die Übersicht geht vorher zu.
            onWindowActivated: (row) => { window.leaveOverview(); window.loadWindowRow(row); window.focusActivePane() }
            onWindowCloseRequested: (row) => { const w = windows.windowAt(row); if (w) window.askCloseWindow(w.windowId) }
            onWindowMoveRequested: (from, to) => window.moveWindowRow(from, to)
            // Rechtsklick: Window-Kontextmenü. Was die Kachel bisher im Moment des
            // Klicks rechnete, wird auch jetzt im Moment des Klicks gerechnet.
            onWindowContextMenuRequested: (tile) => {
                const now = window.describeWindow(tile.wobj)
                windowMenu.windowId = tile.windowId
                windowMenu.currentName = (tile.wobj && tile.wobj.name) ? tile.wobj.name : ""
                windowMenu.currentGroup = tile.group
                windowMenu.groupLock = sidebarModel.groupLock(tile.wobj)
                windowMenu.isController = tile.controller
                windowMenu.currentDir = now.dir
                windowMenu.dirSid = now.activeSid
                windowMenu.queueSid = tile.queueSid
                windowMenu.typingSid = now.typingSid
                windowMenu.groupList = windows.groups()
                windowMenu.roleSid = window.memberSidOf(windows.rowForId(tile.windowId))
                windowMenu.moveTargets = windowMenu.roleSid >= 0 && roleOverview.nodeChoices().length > 1 ? window.moveTargetsOf(windowMenu.roleSid) : []
                window.popupSidebarMenu(windowMenu)
            }
            onQueueViewRequested: (sid) => queueViewDialog.start(sid)
            proposalName: window.firstProposalName
            proposalJoins: window.firstProposal !== null && (window.firstProposal.joinProjectId || "").length > 0
            onProposalViewRequested: window.openProjectDialog(false)
            onProposalDismissRequested: roleSetup.dismissProposals()
            onNodeMenuRequested: (kind, id) => window.openNodeMenu(kind, id, false)
            // Ablegen ändert nichts selbst: Der Dialog öffnet mit dem Ziel vorbelegt.
            onNodeDropRequested: (row, kind, id) => window.moveWindowToNode(row, kind, id)
            onNodeDropRefused: (reason) => window.notifyToast(reason)
        }

        // --- Splitter: Breite ziehen, unter 140 px einrasten ------------------
        // Die Seitenleiste war bisher fest 240 px breit; einen Splitter gab es hier
        // NICHT (die SplitViews gehören den Terminal-Panes). Er entsteht daher neu.
        Item {
            id: sidebarSplitter
            objectName: "sidebarSplitter"
            Layout.preferredWidth: 5
            Layout.fillHeight: true
            // Breite bei Drag-Beginn: `activeTranslation` ist relativ zum Start,
            // gerechnet wird aber absolut.
            property int startWidth: 0

            Rectangle {
                anchors.fill: parent
                color: splitHover.hovered || splitDrag.active ? Theme.border : "transparent"
            }
            HoverHandler { id: splitHover; cursorShape: Qt.SplitHCursor }
            DragHandler {
                id: splitDrag
                // `target: null` wie beim Kachel-Drag (QTMUX-100): die Position gehört
                // dem RowLayout: wir ändern nur Werte, nicht die Geometrie des Items.
                target: null
                xAxis.enabled: true
                yAxis.enabled: false
                onActiveChanged: {
                    if (!active) { sidebarAuto.dragEnded(); return }
                    sidebarSplitter.startWidth = window.sidebarEffectiveWidth
                    sidebarAuto.dragStarted()
                }
                onActiveTranslationChanged: if (active)
                    window.foldSidebar(() => sidebarAuto.dragged(window.width, Math.round(sidebarSplitter.startWidth + activeTranslation.x)))
            }
            TapHandler { onDoubleTapped: actToggleSidebar.trigger() }
        }

        // --- Hauptbereich: Broadcast-Banner + Terminal-Panes (Split-View) ---
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            // Warn-Banner, solange die Eingabe an alle Sessions geht.
            BroadcastBand {
                visible: window.broadcastInput
                Layout.fillWidth: true
                shortcutText: window.paletteKeys("actBroadcast")
            }

            LockedNotice {
                id: lockedNotice
                visible: structure || tasks
                Layout.fillWidth: true
                missing: taskBoard.notLoaded
                maxHeight: window.height * 0.4
            }

            // Wiederherstellungsbericht (QTMUX-166): Hinweiszeile über der Terminalfläche.
            RestoreNotice {
                id: restoreNotice
                visible: window.restoreNoticeShown
                Layout.fillWidth: true
                report: window.restoreReport
                hardEnd: window.restoreHardEnd
                savedAtText: window.restoreSavedAt > 0
                             ? new Date(window.restoreSavedAt).toLocaleString(Qt.locale(App.language), Locale.ShortFormat) : ""
                groupOf: function(sid) { return window.groupOfSession(sid) }
                monoFamily: window.terminalFontFamily
                closeIcon: window.icon("x")
                onDismissed: window.dismissRestoreNotice()
                onSessionChosen: (sid) => { window.leaveOverview(); window.openSessionById(sid) }
                onListClosed: window.focusActivePane()
            }

        // Rekursiver Split-Baum (QTMUX-3). Strukturänderungen bauen den Baum über
        // window.rebuildLayout() neu auf (sourceComponent kurz null setzen).
        Loader {
            id: paneTreeLoader
            objectName: "paneTreeLoader"
            Layout.fillWidth: true
            Layout.fillHeight: true
            sourceComponent: paneTreeComp
        }
        Component {
            id: paneTreeComp
            SplitNode { node: window.layout; win: window }
        }
        }   // ColumnLayout (Banner + SplitView)
    }

    // --- SSH-Verbindung öffnen ---------------------------------------------
    AppDialog {
        id: sshDialog
        width: 420
        title: qsTr("SSH-Verbindung")
        standardButtons: Dialog.Ok | Dialog.Cancel
        // Erstes Feld fokussieren (statt des OK-Buttons); Enter aus den Feldern bestätigt
        // über deren onAccepted.
        onOpened: sshHost.forceActiveFocus()

        onAccepted: {
            if (sshHost.text.length > 0) {
                // Eigenes Window, aktiviert (GUI-Weg) — ausdrücklich, nicht über das
                // Hintergrund-Sicherheitsnetz _wrapPending.
                window.openWindowWithSession(sessions.createSshSession(
                    sshHost.text, parseInt(sshPort.text) || 22, sshUser.text, sshIdentity.text), "")
            }
        }

        ColumnLayout {
            anchors.fill: parent
            spacing: 10
            // Enter aus einem Eingabefeld bestätigt den Dialog (TextField.onAccepted ist
            // der einzige Weg, der greift, solange ein Feld den Fokus hat — der fokussierte
            // TextField beansprucht Return selbst, sodass weder der Fenster-Shortcut noch
            // ein Eltern-Keys-Handler feuert).
            GridLayout {
                columns: 2
                columnSpacing: 10
                rowSpacing: 8
                Layout.fillWidth: true
                Text { text: qsTr("Host"); color: Theme.textBright }
                TextField { id: sshHost; Layout.fillWidth: true; placeholderText: "example.com"; onAccepted: sshDialog.accept() }
                Text { text: qsTr("Benutzer"); color: Theme.textBright }
                TextField { id: sshUser; Layout.fillWidth: true; placeholderText: Qt.platform.os; text: ""; onAccepted: sshDialog.accept() }
                Text { text: qsTr("Port"); color: Theme.textBright }
                TextField { id: sshPort; Layout.fillWidth: true; text: "22"; onAccepted: sshDialog.accept() }
                Text { text: qsTr("Identity-Datei"); color: Theme.textBright }
                TextField { id: sshIdentity; Layout.fillWidth: true; placeholderText: "~/.ssh/id_ed25519 (optional)"; onAccepted: sshDialog.accept() }
            }
            Text {
                text: qsTr("Passwort/Schlüssel werden im Terminal abgefragt (System-ssh).")
                color: Theme.textDim
                font.pixelSize: 11
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
            }
        }
    }

    // --- Serielle Verbindung öffnen ----------------------------------------
    AppDialog {
        id: serialDialog
        width: 420
        title: qsTr("Serielle Verbindung")
        standardButtons: Dialog.Ok | Dialog.Cancel

        function openDialog() {
            portCombo.model = sessions.availableSerialPorts()
            open()
        }
        onAccepted: {
            if (portCombo.currentText.length > 0) {
                window.openWindowWithSession(sessions.createSerialSession(   // wie SSH-Dialog
                    portCombo.currentText, parseInt(baudCombo.currentText)), "")
            }
        }

        ColumnLayout {
            anchors.fill: parent
            spacing: 10
            Text { text: qsTr("Port"); color: Theme.textBright }
            AppComboBox {
                id: portCombo
                Layout.fillWidth: true
                model: []
            }
            Text { text: qsTr("Baudrate"); color: Theme.textBright }
            AppComboBox {
                id: baudCombo
                Layout.fillWidth: true
                editable: true
                model: ["9600", "19200", "38400", "57600", "115200", "230400", "460800", "921600"]
                currentIndex: 4
            }
            Text {
                visible: portCombo.model.length === 0
                text: qsTr("Keine seriellen Ports gefunden.")
                color: Theme.textDim
                font.pixelSize: 11
            }
        }
    }


    // --- Profil-Editor (anlegen/bearbeiten) ---------------------------------
    AppDialog {
        id: profileEditDialog
        width: Math.min(460, window.width)
        title: qsTr("Verbindungsprofil")
        standardButtons: Dialog.Ok | Dialog.Cancel
        // Enter bestätigt über den In-Dialog-Shortcut, solange kein Eingabefeld den Fokus
        // hat; das mehrzeilige Login-Skript-Feld behält Enter für Zeilenumbrüche.

        // Ursprungsname: leer = neues Profil; gesetzt = Bearbeiten (Upsert-/Umbenenn-Schlüssel).
        property string originalName: ""
        property bool onWindows: Qt.platform.os === "windows"   // im Test umgestellt
        // Gewähltes Vault-Geheimnis für die SSH-Passwortabfrage (Name, nicht der Wert).
        property string pwSecret: ""
        // Ein vergebener Name ersetzt nie das andere Profil (QTMUX-253).
        readonly property string newName: pName.text.trim()
        readonly property bool nameTaken: newName.length > 0 && newName !== originalName
                                          && Profiles.profiles.some(p => p.name === newName)
        okAllowed: newName.length > 0 && !nameTaken
        onAboutToShow: profileBody.toTop()
        onOpened: pName.forceActiveFocus()   // sonst stünde er, wo er zuletzt war, womöglich weiter unten

        function openNew() {
            originalName = ""
            pName.text = ""
            pType.currentIndex = 0
            pHost.text = ""; pUser.text = ""; pPort.text = "22"; pIdentity.text = ""
            pProgram.text = ""; pWorkdir.text = ""
            pSerialPort.text = ""; pBaud.editText = "115200"
            pLogin.text = ""
            pwSecret = ""
            open()
        }
        function openEdit(p) {
            originalName = p.name
            pName.text = p.name
            pType.currentIndex = p.type
            pHost.text = p.host || ""; pUser.text = p.user || ""
            pPort.text = (p.port || 22).toString(); pIdentity.text = p.identity || ""
            pProgram.text = p.program || ""; pWorkdir.text = p.workingDir || ""
            pSerialPort.text = p.serialPort || ""
            pBaud.editText = (p.baud || 115200).toString()
            pLogin.text = p.loginScript || ""
            pwSecret = p.passwordSecret || ""
            open()
        }
        onAccepted: {
            const saved = Profiles.storeProfile(originalName, {
                name: newName, type: pType.currentIndex,
                host: pHost.text, port: parseInt(pPort.text) || 22,
                user: pUser.text, identity: pIdentity.text,
                passwordSecret: pwSecret,
                program: pProgram.text, workingDir: pWorkdir.text,
                serialPort: pSerialPort.text, baud: parseInt(pBaud.editText) || 115200,
                loginScript: pLogin.text
            })
            if (!saved) reopen()
        }

        ColumnLayout {
            anchors.fill: parent
            // Im niedrigen Fenster rollt der Inhalt, statt die Sätze unten abzuschneiden.
            DialogBody {
                id: profileBody
                objectName: "profileBody"
                spacing: 10
                pages: !pLogin.activeFocus

                GridLayout {
                    columns: 2
                    columnSpacing: 10
                    rowSpacing: 8
                    Layout.fillWidth: true
                    Text { text: qsTr("Name"); color: Theme.textBright }
                    TextField { id: pName; Layout.fillWidth: true; placeholderText: qsTr("z. B. Prod-Server") }
                    Item { visible: profileEditDialog.nameTaken }
                    Text {
                        visible: profileEditDialog.nameTaken
                        Layout.fillWidth: true
                        text: qsTr("Ein Verbindungsprofil mit diesem Namen gibt es schon.")
                        textFormat: Text.PlainText
                        color: Theme.warn
                        font.pixelSize: 11
                        wrapMode: Text.WordWrap
                    }
                    Text { text: qsTr("Typ"); color: Theme.textBright }
                    AppComboBox {
                        id: pType
                        Layout.fillWidth: true
                        model: [ qsTr("Shell"), qsTr("SSH"), qsTr("Seriell") ]
                    }
                }

                // SSH-Felder.
                GridLayout {
                    visible: pType.currentIndex === 1
                    columns: 2
                    columnSpacing: 10
                    rowSpacing: 8
                    Layout.fillWidth: true
                    Text { text: qsTr("Host"); color: Theme.textBright }
                    TextField { id: pHost; Layout.fillWidth: true; placeholderText: "example.com" }
                    Text { text: qsTr("Benutzer"); color: Theme.textBright }
                    TextField { id: pUser; Layout.fillWidth: true }
                    Text { text: qsTr("Port"); color: Theme.textBright }
                    TextField { id: pPort; Layout.fillWidth: true; text: "22" }
                    Text { text: qsTr("Identity-Datei"); color: Theme.textBright }
                    TextField { id: pIdentity; Layout.fillWidth: true; placeholderText: "~/.ssh/id_ed25519 (optional)" }
                    Text { text: qsTr("Passwort (Vault)"); color: Theme.textBright }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        // Auswahl eines Vault-Geheimnisses, dessen Wert bei der SSH-Passwort-
                        // abfrage automatisch gesendet wird. Gespeichert wird nur der Name.
                        AppComboBox {
                            id: pPwSecret
                            Layout.fillWidth: true
                            property var opts: {
                                var o = [ qsTr("(keines)") ]
                                var names = Vault.names
                                for (let i = 0; i < names.length; i++) o.push(names[i])
                                // Bei gesperrtem Vault den gespeicherten Namen trotzdem zeigen.
                                if (profileEditDialog.pwSecret && o.indexOf(profileEditDialog.pwSecret) < 0)
                                    o.push(profileEditDialog.pwSecret)
                                return o
                            }
                            model: opts
                            currentIndex: Math.max(0, opts.indexOf(profileEditDialog.pwSecret))
                            onActivated: (i) => profileEditDialog.pwSecret = (i > 0 ? opts[i] : "")
                        }
                        Text {
                            objectName: "passwordRule"
                            Layout.fillWidth: true
                            text: profileEditDialog.onWindows
                                  ? qsTr("Unter Windows trägt QTmux das Passwort nicht ein. Geben Sie es im Terminal selbst ein.")
                                  : qsTr("Läuft die Verbindung über einen Zwischenrechner, geben Sie das Passwort im Terminal selbst ein.")
                            color: Theme.textDim; font.pixelSize: 11; wrapMode: Text.WordWrap
                        }
                        Text {
                            visible: !Vault.unlocked && !profileEditDialog.onWindows
                            Layout.fillWidth: true
                            text: qsTr("Vault gesperrt – beim Verbinden entsperren, sonst kein Auto-Fill.")
                            color: Theme.textDim; font.pixelSize: 11; wrapMode: Text.WordWrap
                        }
                    }
                }

                // Shell-Felder.
                GridLayout {
                    visible: pType.currentIndex === 0
                    columns: 2
                    columnSpacing: 10
                    rowSpacing: 8
                    Layout.fillWidth: true
                    Text { text: qsTr("Programm"); color: Theme.textBright }
                    TextField { id: pProgram; Layout.fillWidth: true; placeholderText: qsTr("leer = Standard-Shell") }
                    Text { text: qsTr("Arbeitsverzeichnis"); color: Theme.textBright }
                    TextField { id: pWorkdir; Layout.fillWidth: true; placeholderText: qsTr("leer = Home") }
                }

                // Seriell-Felder.
                GridLayout {
                    visible: pType.currentIndex === 2
                    columns: 2
                    columnSpacing: 10
                    rowSpacing: 8
                    Layout.fillWidth: true
                    Text { text: qsTr("Port"); color: Theme.textBright }
                    TextField { id: pSerialPort; Layout.fillWidth: true; placeholderText: "/dev/tty… · COM3" }
                    Text { text: qsTr("Baudrate"); color: Theme.textBright }
                    AppComboBox {
                        id: pBaud
                        Layout.fillWidth: true
                        editable: true
                        model: ["9600", "19200", "38400", "57600", "115200", "230400", "460800", "921600"]
                    }
                }

                Text {
                    visible: pType.currentIndex === 1
                    text: qsTr("Passwort/Schlüssel werden im Terminal abgefragt (System-ssh).")
                    color: Theme.textDim
                    font.pixelSize: 11
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                }

                // Login-Script: Auto-Befehle nach Verbindungsaufbau (QTMUX-23), eine pro Zeile.
                Text { text: qsTr("Befehle nach Verbindung (eine pro Zeile)"); color: Theme.textBright }
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 84
                    radius: 6
                    color: Theme.bgElevated
                    border.width: 1
                    border.color: pLogin.activeFocus ? Theme.accent : Theme.border
                    ScrollView {
                        anchors.fill: parent
                        anchors.margins: 6
                        clip: true
                        TextArea {
                            id: pLogin
                            wrapMode: TextArea.NoWrap
                            color: Theme.textBright
                            font.family: window.terminalFontFamily
                            font.pixelSize: 13
                            background: null
                            placeholderText: qsTr("z. B. cd ~/projekt\\nsource .venv/bin/activate")
                            placeholderTextColor: Theme.textDim
                        }
                    }
                }
                Text {
                    objectName: "loginScriptRule"
                    text: profileEditDialog.onWindows ? qsTr("Werden nach der Anmeldung gesendet. Ohne Shell-Integration auf dem anderen Rechner klicken Sie dann im Terminal auf „Startzeilen jetzt senden“.")
                                                      : qsTr("Werden nach der Anmeldung gesendet, sobald die Shell bereit ist.")
                    color: Theme.textDim
                    font.pixelSize: 11
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                }
            }
        }
    }

    // --- SFTP-Browser (QTMUX-7-Rest) ----------------------------------------
    SftpClient {
        id: sftpClient
        onError: (m) => { sftpDialog.lastError = m }
        onTransferFinished: (ok, m) => { sftpDialog.lastError = ok ? "" : m }
        onBusyChanged: if (busy) sftpDialog.lastError = ""   // die Meldung galt dem vorigen Versuch
    }
    FolderDialog {
        id: sftpDestDialog
        property string fileName: ""
        title: qsTr("Zielordner für den Download")
        onAccepted: sftpClient.download(fileName, selectedFolder.toString())
    }
    FileDialog {
        id: sftpUploadDialog
        title: qsTr("Datei zum Hochladen")
        onAccepted: sftpClient.upload(selectedFile.toString())
    }
    AppDialog {
        id: sftpDialog
        width: Math.min(660, window.width)
        property string targetLabel: ""
        property string lastError: ""
        title: qsTr("SFTP – %1").arg(targetLabel)
        standardButtons: Dialog.Close
        onClosed: sftpClient.close()

        ColumnLayout {
            id: sftpColumn
            anchors.fill: parent
            spacing: 8

            // Navigationsleiste: hoch / Pfad / aktualisieren.
            RowLayout {
                id: sftpNav
                Layout.fillWidth: true
                spacing: 6
                IconToolButton {
                    icon.source: window.icon("caret-down")   // gedreht als „hoch"
                    rotation: 180
                    tip: qsTr("Übergeordnetes Verzeichnis")
                    enabled: sftpClient.connected && !sftpClient.busy
                    onClicked: sftpClient.cdUp()
                }
                Label {
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    text: sftpClient.currentPath || "…"
                    color: Theme.textBright
                    font.family: window.terminalFontFamily
                    elide: Text.ElideMiddle
                }
                BusyIndicator {
                    running: sftpClient.busy
                    visible: sftpClient.busy
                    implicitWidth: 20; implicitHeight: 20
                }
                IconToolButton {
                    icon.source: window.icon("plus")
                    rotation: 45                              // „+" gedreht ≈ Refresh-Ersatz
                    tip: qsTr("Aktualisieren")
                    enabled: sftpClient.connected && !sftpClient.busy
                    onClicked: sftpClient.refresh()
                }
            }

            ListView {
                id: sftpList
                Layout.fillWidth: true
                // Den Platz der Meldung gibt die Liste her: Der Dialog bleibt gleich hoch, kein Knopf wandert.
                Layout.preferredHeight: Math.max(0, 320 - (sftpNote.visible ? sftpNote.implicitHeight + sftpColumn.spacing : 0))
                Layout.fillHeight: true        // im niedrigen Fenster gibt die Liste nach, nicht die Knöpfe
                Layout.minimumHeight: sftpNote.visible ? 0 : 60
                clip: true
                model: sftpClient.entries
                currentIndex: -1
                delegate: Rectangle {
                    width: ListView.view.width
                    height: 30
                    // Theme.selection/Theme.hover existieren nicht (waren undefiniert) →
                    // die echten Selektionsfarben (im Dark Mode dunkel, helle Schrift lesbar).
                    color: sftpList.currentIndex === index ? Theme.sidebarSelected
                                                           : (hov.hovered ? Theme.sidebarHover : "transparent")
                    radius: 4
                    HoverHandler { id: hov }
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 8
                        anchors.rightMargin: 8
                        spacing: 8
                        Image {
                            source: window.icon(modelData.isDir ? "terminal-window" : "copy")
                            sourceSize.width: 16; sourceSize.height: 16
                            opacity: 0.8
                            // Monochromes SVG themegerecht tönen (sonst schwarz/dunkel im
                            // Dark Mode). brightness hebt es erst auf Weiß, dann colorize.
                            layer.enabled: true
                            layer.effect: MultiEffect {
                                brightness: 1.0
                                colorization: 1.0
                                colorizationColor: Theme.textBright
                            }
                        }
                        Label {
                            textFormat: Text.PlainText
                            Layout.fillWidth: true
                            text: modelData.name + (modelData.isDir ? "/" : "")
                            color: Theme.textBright
                            elide: Text.ElideRight
                        }
                        Label {
                            textFormat: Text.PlainText
                            visible: !modelData.isDir
                            text: window.humanSize(modelData.size)
                            color: Theme.textDim
                            font.pixelSize: 11
                        }
                    }
                    TapHandler {
                        onTapped: sftpList.currentIndex = index
                        onDoubleTapped: {
                            if (modelData.isDir) sftpClient.cd(modelData.name)
                        }
                    }
                }
            }

            // Was nicht ging und was hilft, als ganzer Satz (QTMUX-254). Reicht die Höhe nicht einmal dafür, rollt er.
            DialogBody {
                id: sftpNote
                objectName: "sftpNote"
                messageArea: true
                visible: sftpDialog.lastError !== ""
                Layout.fillHeight: false
                Layout.preferredHeight: implicitHeight
                Layout.maximumHeight: implicitHeight
                Layout.minimumHeight: Math.min(implicitHeight, Math.max(40, sftpColumn.height - sftpNav.height - sftpActions.height
                                                                            - 3 * sftpColumn.spacing))
                NoticeBox {
                    Layout.fillWidth: true
                    color: Theme.bgMain
                    level: sftpClient.keyAlarm ? "severe" : "warn"
                    text: sftpDialog.lastError
                }
            }

            // Aktionen + Status.
            RowLayout {
                id: sftpActions
                Layout.fillWidth: true
                spacing: 6
                Button {
                    objectName: "sftpDownload"
                    text: qsTr("Herunterladen")
                    enabled: sftpClient.connected && !sftpClient.busy
                             && sftpList.currentIndex >= 0
                             && !(sftpClient.entries[sftpList.currentIndex]
                                  && sftpClient.entries[sftpList.currentIndex].isDir)
                    onClicked: {
                        sftpDestDialog.fileName = sftpClient.entries[sftpList.currentIndex].name
                        sftpDestDialog.open()
                    }
                }
                Button {
                    text: qsTr("Hochladen …")
                    enabled: sftpClient.connected && !sftpClient.busy
                    onClicked: sftpUploadDialog.open()
                }
                Item { Layout.fillWidth: true }
                Label {
                    textFormat: Text.PlainText
                    objectName: "sftpStatus"
                    text: sftpDialog.lastError === "" ? sftpClient.status : ""   // kurze Zustände, Sätze stehen darüber
                    color: Theme.textDim
                    font.pixelSize: 11
                    elide: Text.ElideRight
                    Layout.maximumWidth: 320
                }
            }
        }
    }


    // --- Vault: Geheimnis anlegen/bearbeiten --------------------------------
    AppDialog {
        id: secretEditDialog
        width: 440
        title: qsTr("Geheimnis")
        standardButtons: Dialog.Ok | Dialog.Cancel
        property bool editing: false
        // Ein vergebener Name ersetzt nie das andere Geheimnis (QTMUX-253).
        readonly property string newName: sName.text.trim()
        readonly property bool nameTaken: !editing && Vault.names.indexOf(newName) >= 0
        property string problem: ""
        okAllowed: newName.length > 0 && !nameTaken
        function openNew() { problem = ""; editing = false; sName.text = ""; sValue.text = ""; sReveal.checked = false; open() }
        function openEdit(name) { problem = ""; editing = true; sName.text = name; sValue.text = Vault.secret(name); sReveal.checked = false; open() }
        onOpened: (editing ? sValue : sName).forceActiveFocus()
        onAccepted: {
            problem = ""
            if (editing ? Vault.setSecret(sName.text, sValue.text) : Vault.addSecret(newName, sValue.text)) return
            if (!Vault.unlocked) problem = qsTr("Nicht gespeichert: Der Vault ist gesperrt.")
            else if (Vault.writeFailed()) problem = qsTr("Der Vault ließ sich nicht speichern. Es gilt weiter der gespeicherte Stand.")
            reopen()
        }
        ColumnLayout {
            anchors.fill: parent
            spacing: 10
            GridLayout {
                columns: 2; columnSpacing: 10; rowSpacing: 8; Layout.fillWidth: true
                Text { text: qsTr("Name"); color: Theme.textBright }
                TextField { id: sName; Layout.fillWidth: true; readOnly: secretEditDialog.editing; placeholderText: qsTr("z. B. ssh/prod"); onAccepted: if (secretEditDialog.okAllowed) secretEditDialog.accept() }
                Item { visible: secretEditDialog.nameTaken }
                Text {
                    visible: secretEditDialog.nameTaken
                    Layout.fillWidth: true
                    text: qsTr("Ein Geheimnis mit diesem Namen gibt es schon.")
                    textFormat: Text.PlainText
                    color: Theme.warn
                    font.pixelSize: 11
                    wrapMode: Text.WordWrap
                }
                Text { text: qsTr("Wert"); color: Theme.textBright }
                TextField { id: sValue; Layout.fillWidth: true; echoMode: sReveal.checked ? TextInput.Normal : TextInput.Password; placeholderText: qsTr("Passwort / Token / Passphrase"); onAccepted: if (secretEditDialog.okAllowed) secretEditDialog.accept() }
            }
            CheckBox { id: sReveal; text: qsTr("Wert anzeigen") }
            Text {
                visible: secretEditDialog.problem.length > 0
                Layout.fillWidth: true
                text: secretEditDialog.problem
                textFormat: Text.PlainText
                color: Theme.danger
                font.pixelSize: 12
                wrapMode: Text.WordWrap
            }
        }
    }

    // --- Vault: Master-Passwort ändern --------------------------------------
    AppDialog {
        id: vaultChangePwDialog
        width: 420
        title: qsTr("Master-Passwort ändern")
        standardButtons: Dialog.Cancel
        property string err: ""
        onOpened: { cpOld.text = ""; cpNew.text = ""; cpConfirm.text = ""; err = ""; cpOld.forceActiveFocus() }
        ColumnLayout {
            anchors.fill: parent
            spacing: 8
            TextField { id: cpOld; Layout.fillWidth: true; echoMode: TextInput.Password; placeholderText: qsTr("Aktuelles Master-Passwort") }
            TextField { id: cpNew; Layout.fillWidth: true; echoMode: TextInput.Password; placeholderText: qsTr("Neues Master-Passwort") }
            TextField { id: cpConfirm; Layout.fillWidth: true; echoMode: TextInput.Password; placeholderText: qsTr("Neues Passwort bestätigen") }
            Text { textFormat: Text.PlainText; visible: vaultChangePwDialog.err.length > 0; text: vaultChangePwDialog.err; color: Theme.warn; font.pixelSize: 11; Layout.fillWidth: true; wrapMode: Text.WordWrap }
            Button {
                text: qsTr("Ändern")
                onClicked: {
                    vaultChangePwDialog.err = ""
                    if (cpNew.text.length === 0) vaultChangePwDialog.err = qsTr("Bitte ein neues Passwort eingeben.")
                    else if (cpNew.text !== cpConfirm.text) vaultChangePwDialog.err = qsTr("Die neuen Passwörter stimmen nicht überein.")
                    else if (!Vault.changeMasterPassword(cpOld.text, cpNew.text)) vaultChangePwDialog.err = Vault.writeFailed()
                                                  ? qsTr("Der Vault ließ sich nicht speichern. Es gilt weiter das bisherige Master-Passwort.")
                                                  : qsTr("Das aktuelle Master-Passwort ist falsch.")
                    else vaultChangePwDialog.close()
                }
            }
        }
    }

    // --- Über-Dialog --------------------------------------------------------
    AppDialog {
        id: aboutDialog
        width: 420
        title: qsTr("Über QTmux")
        standardButtons: Dialog.Ok
        enterWaits: aboutPcbusb.linkFocused   // Enter öffnet dann den Link
        forgetFocus: true   // sonst läge er beim nächsten Öffnen noch auf dem Link
        Column {
            width: 380
            spacing: 10
            Label {
                textFormat: Text.PlainText
                width: parent.width
                wrapMode: Text.WordWrap
                color: Theme.textBright
                // Qt.application.version ist die APP-Version (setApplicationVersion) —
                // nicht die Qt-Bibliotheksversion; Label entsprechend "Version".
                text: qsTr("QTmux — plattformübergreifender Multi-KI-Agenten-Terminal.\nVersion %1").arg(Qt.application.version || "1.0")
            }
            // Welches TLS-Backend Qt wirklich geladen hat (QTMUX-163); Sätze aus dem
            // Hub-Katalog, Wächter test_abouttls.
            AboutTlsLines { width: parent.width }
            // Quelle der mitgelieferten CAN-Bibliothek (QTMUX-260), wenn sie dabei ist.
            AboutPcbusb { id: aboutPcbusb; width: parent.width }
        }
    }

    // --- Online-Update, Vertrag V2 (K2) ---------------------------------------
    // Beide Flächen öffnen und schließen sich auf Signale des Ablaufs
    // (dialogRequested, closeDialogRequested, proxyAuth.pending). Ein Fund der stillen
    // Prüfung öffnet KEIN Fenster, nur den Hinweis in der Kopfleiste (Regel: ein Fund
    // beim Start unterbricht die Arbeit nicht); einmalig von selbst geht der
    // Dialog nur nach einer gescheiterten Installation auf (Entwurf, Zustand 13).
    UpdateDialog { id: updateDialog }
    ProxyAuthDialog { id: proxyAuthDialog }
    // „Was endet“ im Zustand „Bereit“: die Zahl der Sitzungen (Daten; den Satz
    // liefert der Hub-Katalog).
    Binding { target: Updates; property: "runningSessions"; value: sessions.count }
    Connections {
        target: Updates.flow
        // Zustand 10, „Proxy-Einstellungen“: Einstellungen › Updates.
        function onProxySettingsRequested() { prefs.open("updates") }
    }
    Connections {
        target: Updates
        // Das Bildziel öffnet so die Seite „Updates“ (src/app/UpdatePicture.h).
        function onSettingsPageRequested() { prefs.open("updates") }
    }
    // Einstiegspunkt für das Einstellungsfenster (eigenes Window, sieht die IDs aus
    // Main.qml nicht — es kommt über `host.app` hierher, s. PrefsWindow-Brücke).
    function checkForUpdates() { actCheckUpdates.trigger() }

    // --- Farbschema importieren (iTerm .itermcolors / Xresources / Ghostty) -
    FileDialog {
        id: schemeFileDialog
        title: qsTr("Farbschema importieren")
        nameFilters: [ qsTr("Farbschemata (*.itermcolors *.Xresources *.conf *.txt)"),
                       qsTr("Alle Dateien (*)") ]
        onAccepted: {
            const name = ColorSchemes.importFile(selectedFile)
            if (name.length === 0) schemeImportError.open()
        }
    }
    AppDialog {
        id: schemeImportError
        width: 380
        title: qsTr("Import fehlgeschlagen")
        standardButtons: Dialog.Ok
        Label {
            width: 340
            wrapMode: Text.WordWrap
            color: Theme.textBright
            text: qsTr("Die Datei konnte nicht als Farbschema gelesen werden (unterstützt: iTerm .itermcolors, Xresources, Ghostty).")
        }
    }

    // --- Rückfrage vor dem Öffnen einer ausführbaren Datei (QTMUX-151) -----
    // --- Projekt anlegen und Rollensatz (QTMUX-167/172, Stufe 2, Tranche 6) -------------------
    ProjectCreateDialog {
        id: projectDialog
        setup: roleSetup
        nameOf: function(id, title) { return window.sessionNameOf(id, title) }
        prettyPath: function(p) { return window.prettyDir(p) }
        onProjectCreated: (name) => window.notifyToast(qsTr("Projekt „%1“ angelegt.").arg(name))
        onProjectJoined: (name) => window.notifyToast(qsTr("Zum Projekt „%1“ hinzugefügt.").arg(name))
        onChooseFolderRequested: projectFolderDialog.open()
        onClosed: {
            const back = window.roleDialogAfter
            window.roleDialogAfter = null
            if (!back) { window.focusActivePane(); return }
            // Zurück zu „Rolle und Zugehörigkeit“, mit dem neuen Projekt vorbelegt, wenn es eines gibt.
            const id = roleSetup.projectIdOfDirectory(back.dir)
            roleDialog.openFor(back.uid, id.length > 0 ? "project" : "", id)
            roleDialog.windowNote = back.note
            if (!roleDialog.visible) window.focusActivePane()   // die Sitzung ist inzwischen beendet
        }
    }
    FolderDialog {
        id: projectFolderDialog
        title: qsTr("Verzeichnis für das Projekt")
        onAccepted: projectDialog.useDirectory(App.localPathOf(selectedFolder))
    }
    RoleSetDialog {
        id: roleSetDialog
        setup: roleSetup
        prettyPath: function(p) { return window.prettyDir(p) }
        onChooseFolderRequested: {
            if (roleSetDialog.dir.length > 0)
                roleSetFolderDialog.currentFolder = App.folderUrl(roleSetDialog.dir)
            roleSetFolderDialog.open()
        }
        onFamilySetCreated: (name, n) => window.notifyToast(
            n === 0 ? qsTr("Die neue Sitzung der Familie „%1“ ist schon wieder geschlossen.").arg(name)
                    : qsTr("Meta-Coordinator der Familie „%1“ angelegt.").arg(name))
        // Kein qsTr-Plural: Die Formen der Quellsprache bleiben beim Finalisieren leer.
        onRoleSetCreated: (name, n) => window.notifyToast(
            n === 0 ? qsTr("Alle neuen Sitzungen im Projekt „%1“ sind schon wieder geschlossen.").arg(name)
          : n === 1 ? qsTr("Rollensatz angelegt: 1 Sitzung im Projekt „%1“.").arg(name)
          : qsTr("Rollensatz angelegt: %1 Sitzungen im Projekt „%2“.").arg(n).arg(name))
        onClosed: window.focusActivePane()
    }
    FolderDialog {
        id: roleSetFolderDialog
        title: qsTr("Verzeichnis für den Rollensatz")
        onAccepted: roleSetDialog.setDirectory(App.localPathOf(selectedFolder))
    }

    ExecOpenDialog {
        id: execOpenDialog
        onAccepted: if (window.pendingExecTerm) window.pendingExecTerm.confirmOpenExecutable()
        onRejected: if (window.pendingExecTerm) window.pendingExecTerm.cancelOpenExecutable()
    }

    // --- Rollen und Übersicht (QTMUX-168, Stufe 3) -------------------------------------
    // Gebündelt an EINER Stelle. Der Aufbau ändert sich nur hierüber und nie über MCP (F10).
    // P6: Gerechnet wird nur, solange Übersicht oder Dialog offen sind.
    RoleOverview { id: roleOverview; sessions: sessions; active: window.overviewVisible || roleDialog.visible || projectSettingsDialog.visible }
    property var roleDialogAfter: null
    RoleMembershipDialog {
        id: roleDialog
        overview: roleOverview
        projectOffer: function(uid) { return projectSettingsDialog.away ? ({}) : roleSetup.projectOfferFor(uid) }
        onProjectRequested: (uid, dir) => {
            window.roleDialogAfter = { uid: uid, dir: dir, note: roleDialog.windowNote }
            roleDialog.close()
            projectDialog.startFor(dir)
        }
        onSettingsRequested: (projectId) => {
            // Kam der Mensch von dort, wartet dort sein Entwurf: zurück statt neu geöffnet.
            if (projectSettingsDialog.away) {
                projectSettingsDialog.choose("@profiles")
                roleDialog.close()
                return
            }
            roleDialog.close()
            window.roleDialogWaits = window.openProfileSettings(projectId)
            if (!window.roleDialogWaits) roleDialog.resume()   // der Grund steht im Hinweis
        }
    }
    property bool roleDialogWaits: false   // „Projekteinstellungen“ kam aus dem Rollen-Dialog und führt dorthin zurück
    FamilyDialog { id: familyDialog; setup: FamilySetup {} }
    ProjectSettingsDialog {
        id: projectSettingsDialog
        core: ProjectSettingsDraft {}
        overview: roleOverview
        monoFamily: window.terminalFontFamily
        onRoleRequested: (uid, role, profile) => {
            roleDialog.openForCheck(uid, projectSettingsDialog.projectId, role, profile)
            if (!roleDialog.visible) projectSettingsDialog.resume()   // die Sitzung ist inzwischen fort
        }
    }
    function openProjectSettings(projectId) {
        projectSettingsDialog.roleOffered = true
        return window.settingsShown(projectSettingsDialog.openFor(projectId))
    }
    // Aus „Rolle und Zugehörigkeit“: zuerst die Prüfprofile, und kein zweiter Weg dorthin.
    function openProfileSettings(projectId) {
        projectSettingsDialog.roleOffered = false
        return window.settingsShown(projectSettingsDialog.openAt(projectId, "@profiles"))
    }
    function settingsShown(why) {
        if (why.length > 0) window.notifyToast(why)
        return why.length === 0
    }
    TaskDecisionDialog { id: decisionDialog; board: taskBoard }
    TaskCloseDialog {
        id: taskCloseDialog
        board: taskBoard
        stageText: (t) => overviewLoader.item ? overviewLoader.item.stageText(t) : ""
        onClosed: window.focusAfterDialog()
    }
    ProjectDeleteDialog {
        id: projectDeleteDialog
        setup: ProjectSettingsSetup {}
        familySetup: familyDialog.setup
        board: taskBoard
        onClosed: window.focusAfterDialog()
    }
    // --- Familien-Ebene: Menüs, Knöpfe und Ziehen enden alle hier.
    function openFamilyDialog(projectId) { familyDialog.openCreateWith(projectId ? [projectId] : []) }
    function projectEntry(projectId) { return familyDialog.setup.projects().find(p => p.id === projectId) || null }
    // Ein Projekt umhängen (familyId "" = herausnehmen). 🔑 Ändert sich für offene Aufträge etwas, sieht
    // und bestätigt der Mensch das vorher im Dialog; sonst geschieht es sofort, und der Hinweis sagt es.
    function moveProjectToFamily(projectId, familyId) {
        const setup = familyDialog.setup
        const plan = setup.planMove(projectId, familyId)
        if (!plan.ok) { window.notifyToast(plan.error); return }
        if (plan.affected || plan.blocked.length > 0) {
            const p = window.projectEntry(projectId)
            familyDialog.openMoveTo(projectId, p ? p.familyId : "", p ? p.name : "", familyId)
            return
        }
        const r = setup.moveProject(projectId, familyId, plan.confirm)
        window.notifyToast(r.ok ? plan.summary : r.error)
    }
    // Knopf an der Projektkarte: wählen, solange es etwas zu wählen gibt, sonst gleich eine anlegen.
    function chooseFamilyOf(projectId, familyId, name) {
        if (familyDialog.setup.families().length === 0) window.openFamilyDialog(projectId)
        else familyDialog.openMove(projectId, familyId, name)
    }
    function dissolveFamily(familyId) {
        const f = (roleOverview.structure().families || []).find(x => x.id === familyId)
        const names = {}
        for (const s of f ? f.sessions : []) names[s.uid] = s.label
        projectDeleteDialog.openForFamily(familyId, names)
    }
    function openNodeMenu(kind, id, inOverview) {
        const p = kind === "project" ? window.projectEntry(id) : null
        nodeMenu.kind = kind
        nodeMenu.nodeId = id
        nodeMenu.inOverview = inOverview
        nodeMenu.collapsed = !inOverview && sidebarModel.isCollapsed(kind, id)
        nodeMenu.dir = kind === "project" ? sidebarModel.projectDir(id) : ""
        nodeMenu.families = familyDialog.setup.families()
        nodeMenu.familyId = p ? p.familyId : ""
        if (inOverview) window.popupMenu(nodeMenu, overviewLoader.item ? overviewLoader.item.menuAnchor : null)
        else window.popupSidebarMenu(nodeMenu)
    }
    function openRoleDialogForCurrent() {
        const s = window.currentSession()
        if (!s) { window.notifyToast(qsTr("Keine aktive Session.")); return }
        roleDialog.openFor(roleOverview.uidForId(s.sessionId))
    }
    // Einträge der Befehlspalette (eingehängt in paletteCommands).
    function roleCommands() {
        return [
            { title: qsTr("Rolle und Zugehörigkeit …"), sub: "", icon: "robot",
              keywords: "rolle projekt familie coordinator worker reviewer tester role",
              run: function(){ window.openRoleDialogForCurrent() } },
            { safe: true, title: window.overviewVisible ? qsTr("Übersicht schließen") : qsTr("Übersicht"),
              sub: App.shortcutText(Hotkeys.bindings["actOverview"]), icon: "eye",
              keywords: "übersicht projekte rollen familie overview",
              run: function(){ window.toggleOverview() } },
        ].concat(roleOverview.nodeChoices().filter(n => n.kind === "project").map(n => (
            { safe: true, title: qsTr("Projekteinstellungen: %1 …").arg(n.label), sub: "", icon: "gear",
              keywords: "projekt prüfkette prüfprofil höchstzahl auslieferung prüfschritt prüfanweisung prüfer review test",
              run: function(){ window.openProjectSettings(n.id) } })),
            familyDialog.setup.families().map(f => (
            { safe: true, title: qsTr("Rollensatz für die Familie: %1 …").arg(f.name), sub: "", icon: "robot",
              keywords: "familie meta-coordinator rollensatz",
              run: function(){ window.openFamilySetDialog(f.id) } })))
    }

    // Übersicht (Entwurf Tafel 4): liegt über der Terminalfläche, die darunter unverändert
    // weiterläuft (kein Umbau des Pane-Baums, Fokus und Scrollposition bleiben). Geschlossen
    // ist sie ganz abgebaut, das Fenster damit pixelgleich zum Stand ohne Übersicht.
    property bool overviewVisible: false
    function toggleOverview() {
        window.overviewVisible = !window.overviewVisible
        if (!window.overviewVisible) window.focusActivePane()
    }
    // Nachbesserung P1: Solange die Übersicht offen ist, wirkt kein Kürzel und kein Menüpunkt
    // auf ein Terminal, das man nicht sieht. Was schließt, leert, teilt oder sendet, ist an der
    // Aktion gesperrt (`enabled: … && !window.overviewVisible`) und fehlt in der Palette (dort
    // ist nur, was `safe` oder `shows` trägt);
    // was gezielt eine Sitzung zeigt (Fensterwechsel, neue Sitzung, Klick in der Seitenleiste),
    // schließt die Übersicht vorher (`leaveOverview`, Palette: `shows`). MCP-Wege bleiben, wie
    // sie sind: Ein Agent, der ein Fenster wechselt, nimmt dem Menschen die Übersicht nicht.
    function leaveOverview() { window.overviewVisible = false }
    // Schriftgröße-Kürzel wirken bei offener Übersicht auf deren Zoom (dir 0 = zurücksetzen).
    function zoomOverview(dir) {
        const o = overviewLoader.item
        if (!o) return
        o.setZoom(dir === 0 ? 1.0 : o.zoom + dir * 0.1)
    }
    function commandsForOverview(list) {
        const out = []
        for (let i = 0; i < list.length; ++i) {
            const e = list[i]
            if (e.shows !== true && e.safe !== true) continue
            if (e.shows === true) {
                const run = e.run
                e.run = function() { window.leaveOverview(); run() }
            }
            e.forOverview = true
            out.push(e)
        }
        return out
    }
    // Nachbesserung P2: EIN Ort entscheidet, wohin die Tastatur gehört (qml/overview/
    // OverviewFocusGuard.qml). Solange die Übersicht offen ist, gehört sie ihr oder einem
    // offenen Dialog, dem Befehlsfeld oder der Menüleiste; von überall sonst holt die Wache sie zurück.
    function focusOverview() {
        if (overviewLoader.item) overviewLoader.item.forceActiveFocus()
    }
    OverviewFocusGuard {
        id: overviewFocusGuard
        hostWindow: window
        active: window.overviewVisible
        stillOpen: function() { return window.overviewVisible }
        overlay: window.Overlay.overlay
        allowed: [headerBar, statusBar, appMenuBar]     // Knöpfe und Anzeigen nehmen den Fokus nur mit der Tastatur
        target: overviewLoader.item
    }
    Action {
        id: actOverview
        text: qsTr("Übersicht")
        shortcut: Hotkeys.bindings["actOverview"]
        checkable: true
        checked: window.overviewVisible
        enabled: !prefs.capturing
        onTriggered: { window.overviewVisible = checked; if (!checked) window.focusActivePane() }
    }
    TaskBoard {
        id: taskBoard
        sessions: sessions
        // Kommt auch bei jeder Änderung an Kacheln. Ohne Aufbau zeigt die Leiste nichts davon.
        onWaitingChanged: if (sidebarModel.hasNodes) window.sessionsRevision = window.nextRevision(window.sessionsRevision)
    }
    Loader {
        id: overviewLoader
        objectName: "overviewLoader"
        active: window.overviewVisible
        // Geometrie der Terminalfläche, ohne Teil des Layouts zu werden.
        x: paneTreeLoader.parent.x + paneTreeLoader.x
        y: paneTreeLoader.parent.y + paneTreeLoader.y
        width: paneTreeLoader.width
        height: paneTreeLoader.height
        z: 5
        sourceComponent: OverviewView {
            overview: roleOverview
            board: taskBoard
            dialogOpen: roleDialog.visible || familyDialog.visible || projectSettingsDialog.visible || roleSetDialog.visible
                        || decisionDialog.visible || taskCloseDialog.visible || projectDeleteDialog.visible
                        || projectDialog.visible || viewSaveDialog.visible || viewsDialog.visible || viewRestoreDialog.visible
            createProjectEnabled: true
            onCreateProjectRequested: window.openProjectDialog(true)
            familyEnabled: true
            onFamilyCreateRequested: window.openFamilyDialog("")
            onFamilyRenameRequested: (id) => familyDialog.openRename(id)
            onFamilyAssignRequested: (id) => familyDialog.openAssign(id)
            onFamilyMenuRequested: (id) => window.openNodeMenu("family", id, true)
            onProjectFamilyRequested: (id, familyId, name) => window.chooseFamilyOf(id, familyId, name)
            onProjectMoveRequested: (id, familyId) => window.moveProjectToFamily(id, familyId)
            familySetup: familyDialog.setup
            settingsEnabled: true
            onProjectSettingsRequested: (id) => window.openProjectSettings(id)
            onFamilySetRequested: (id) => window.openFamilySetDialog(id)
            monoFamily: window.terminalFontFamily
            onCloseRequested: window.toggleOverview()
            onReviewRequested: (key) => decisionDialog.openFor(key)
            onTaskCloseRequested: (node, number) => taskCloseDialog.openFor(node, number)
            onProjectMenuRequested: (id) => window.openNodeMenu("project", id, true)
            onSessionOpenRequested: (sid) => {
                window.overviewVisible = false
                window.openSessionById(sid)
                window.focusActivePane()
            }
            onDialogRequested: (uid, kind, nodeId, role) => roleDialog.openFor(uid, kind, nodeId, role)
        }
        onLoaded: item.forceActiveFocus()
    }
    // Nach einem Dialog über der Übersicht gehört ihr die Tastatur wieder.
    function focusAfterDialog() { if (overviewLoader.item) overviewLoader.item.forceActiveFocus() }
    Connections {
        target: roleDialog
        function onClosed() {
            // Aus den Projekteinstellungen geöffnet („Sitzung zum Tester machen …“): dorthin zurück.
            if (projectSettingsDialog.away) projectSettingsDialog.resume()
            else window.focusAfterDialog()
        }
    }
    Connections {
        target: projectSettingsDialog
        function onClosed() {
            if (projectSettingsDialog.away) return
            if (window.roleDialogWaits) { window.roleDialogWaits = false; roleDialog.resume() }
            else window.focusAfterDialog()
        }
    }
    Connections {
        target: familyDialog
        function onClosed() { window.focusAfterDialog() }
    }

    Connections {
        target: decisionDialog
        function onClosed() { window.focusAfterDialog() }
    }

    // --- Mehrzeilige-Einfügung-Warnung -------------------------------------
    AppDialog {
        id: pasteWarnDialog
        width: 420
        property int lineCount: 0
        property int terminalCount: 0   // „Eingabe an alle“: so viele bekommen den Text
        title: qsTr("Mehrzeilig einfügen?")
        standardButtons: Dialog.Ok | Dialog.Cancel
        onAccepted: {
            const ids = window.pendingPasteIds, data = window.pendingPasteData
            window.pendingPasteData = null
            if (data) sessions.pasteFromUser(ids, data)
            else if (window.pendingPasteTerm) window.pendingPasteTerm.confirmPaste()
        }
        onRejected: {
            window.pendingPasteData = null
            if (window.pendingPasteTerm) window.pendingPasteTerm.cancelPaste()
        }
        Label {
            textFormat: Text.PlainText
            width: 380
            wrapMode: Text.WordWrap
            color: Theme.textBright
            text: pasteWarnDialog.terminalCount > 1
                  ? qsTr("Der Inhalt der Zwischenablage hat %1 Zeilen und könnte mehrere Befehle ausführen. "
                       + "Er geht an alle %2 Terminals, denn „Eingabe an alle Sessions“ ist eingeschaltet. Trotzdem einfügen?")
                        .arg(pasteWarnDialog.lineCount).arg(pasteWarnDialog.terminalCount)
                  : qsTr("Der Inhalt der Zwischenablage hat %1 Zeilen und könnte mehrere Befehle ausführen. Trotzdem einfügen?").arg(pasteWarnDialog.lineCount)
        }
    }

    // Toast-Overlay (window.notifyToast): kurzer Hinweis unten mittig, blendet sich weg.
    Rectangle {
        id: toast
        property string text: ""
        function restart() { opacity = 1; hideTimer.restart() }
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 24
        z: 1000
        visible: opacity > 0
        opacity: 0
        width: toastText.width + 28
        height: toastText.implicitHeight + 18
        radius: 8
        color: Theme.bgElevated
        border.color: Theme.border
        border.width: 1
        Behavior on opacity { NumberAnimation { duration: 200 } }
        Text {
            id: toastText
            anchors.centerIn: parent
            // Toasts nennen Namen von Projekten, Gruppen und Pfaden: nie als Rich Text lesen.
            textFormat: Text.PlainText
            text: toast.text
            // Ein langer Grund bricht um: Er läuft nicht aus dem Fenster und verliert sein Ende nicht. Erst was
            // weit über einen Grund hinausgeht, kürzt am Ende; sonst wüchse der Hinweis oben hinaus.
            maximumLineCount: 12
            elide: Text.ElideRight
            width: Math.min(Math.ceil(implicitWidth), window.width - 60)
            wrapMode: Text.Wrap
            color: Theme.textBright
            font.pixelSize: 12
        }
        Timer { id: hideTimer; interval: Math.min(10000, Math.max(2600, toast.text.length * 60))   // Zeit zum Lesen
                onTriggered: toast.opacity = 0 }
    }

    // --- Gruppen-Kontextmenüs (QTMUX-42) ------------------------------------
    // Rechtsklick auf eine Gruppen-Kopfzeile: verschieben, umbenennen oder auflösen
    // (qml/sidebar/GroupContextMenu.qml). Die Instanz bleibt hier, damit Elternteil und
    // Fokusrückgabe des Popups unverändert bleiben.
    GroupContextMenu {
        id: groupMenu
        onMoveRequested: (name, dir) => window.moveGroupBy(name, dir)
        onRenameRequested: (name) => groupNameDialog.startRename(name)
        onDissolveRequested: (name) => windows.renameGroup(name, "")
    }

    // Name für eine neue Gruppe bzw. für das Umbenennen einer bestehenden.
    // Prompt einreihen (QTMUX-90). Der Weg für den Menschen: Was hier landet, geht erst
    // raus, wenn die Session frei ist — statt mitten in die Ausgabe eines arbeitenden
    // Agenten. Über MCP macht `queue_text` dasselbe.
    AppDialog {
        id: queueTextDialog
        width: 460
        title: qsTr("In die Warteschlange einreihen")
        standardButtons: Dialog.Ok | Dialog.Cancel

        function start() { queueField.text = ""; open() }

        onOpened: queueField.forceActiveFocus()
        onAccepted: {
            const sid = window.windowActiveSessionId(windows.windowById(window.activeWindowId))
            const row = sid >= 0 ? window.rowForSessionId(sid) : -1
            if (row < 0 || queueField.text.trim().length === 0) return
            sessions.queueText(row, queueField.text)
        }
        ColumnLayout {
            spacing: 8
            Label {
                Layout.preferredWidth: 420
                wrapMode: Text.WordWrap
                color: Theme.textDim
                font.pixelSize: 11
                text: qsTr("Der Text wird abgeschickt, sobald die Session frei ist. Arbeitet dort gerade ein Agent, wartet er — so landet er nicht mitten in dessen Ausgabe.")
            }
            TextField {
                id: queueField
                Layout.preferredWidth: 420
                placeholderText: qsTr("z. B. Danach bitte die Tests laufen lassen")
                onAccepted: queueTextDialog.accept()
            }
        }
    }

    // Wartende Nachrichten einer Session ansehen (Vorrang der Eingabe des Menschen):
    // wer hat geschickt, was steht drin — und der ausdrückliche Weg, sie trotz des
    // Merkers zuzustellen. Bewusst OHNE Bestätigen-Knopf: Enter soll hier nichts
    // auslösen, was in einen Entwurf schreiben könnte.
    AppDialog {
        id: queueViewDialog
        width: 540
        property int sid: -1
        property var texts: []
        property var froms: []
        property bool typing: false
        title: qsTr("Wartende Nachrichten")
        standardButtons: Dialog.Close

        function row() { return sid >= 0 ? window.rowForSessionId(sid) : -1 }
        function refresh() {
            const r = row()
            texts = r >= 0 ? sessions.queuedEntries(r) : []
            froms = r >= 0 ? sessions.queuedSenders(r) : []
            const s = sid >= 0 ? window.sessionById(sid) : null
            typing = s ? s.ownerTyping : false
        }
        function start(sessionId) {
            if (sessionId < 0) return
            sid = sessionId
            refresh()
            open()
        }
        Connections {
            target: window
            function onSessionsRevisionChanged() { if (queueViewDialog.visible) queueViewDialog.refresh() }
        }
        ColumnLayout {
            spacing: 10
            Label {
                textFormat: Text.PlainText
                Layout.preferredWidth: 500
                wrapMode: Text.WordWrap
                color: Theme.textDim
                font.pixelSize: 11
                text: queueViewDialog.typing
                      ? qsTr("Sie haben in Session #%1 getippt und noch nicht abgeschickt. Die Nachrichten warten, bis Sie dort mit Enter abschicken oder mit Strg+C verwerfen — so landet nichts in Ihrem Entwurf.").arg(queueViewDialog.sid)
                      : qsTr("Die Nachrichten gehen an Session #%1, sobald sie frei ist.").arg(queueViewDialog.sid)
            }
            Label {
                visible: queueViewDialog.texts.length === 0
                color: Theme.textBright
                text: qsTr("Es wartet nichts mehr.")
            }
            ScrollView {
                visible: queueViewDialog.texts.length > 0
                Layout.preferredWidth: 500
                Layout.preferredHeight: Math.min(queueList.implicitHeight, 300)
                clip: true
                ColumnLayout {
                    id: queueList
                    width: 484
                    spacing: 10
                    Repeater {
                        model: queueViewDialog.texts.length
                        ColumnLayout {
                            id: queueEntry
                            required property int index
                            Layout.fillWidth: true
                            spacing: 2
                            RowLayout {
                                Layout.fillWidth: true
                                Label {
                                    textFormat: Text.PlainText
                                    Layout.fillWidth: true
                                    elide: Label.ElideRight
                                    color: Theme.textBright
                                    font.bold: true
                                    font.pixelSize: 12
                                    text: {
                                        const f = queueViewDialog.froms[queueEntry.index] || ""
                                        return f.length > 0 ? qsTr("Von %1").arg(f) : qsTr("Absender unbekannt")
                                    }
                                }
                                Label {
                                    color: Theme.accent
                                    font.pixelSize: 11
                                    text: qsTr("Entfernen")
                                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                                    TapHandler {
                                        onTapped: {
                                            const r = queueViewDialog.row()
                                            if (r >= 0) sessions.removeQueuedAt(r, queueEntry.index)
                                            queueViewDialog.refresh()
                                        }
                                    }
                                }
                            }
                            Label {
                                textFormat: Text.PlainText
                                Layout.fillWidth: true
                                wrapMode: Text.Wrap
                                maximumLineCount: 14
                                elide: Text.ElideRight
                                color: Theme.textBright
                                font.family: window.terminalFontFamily
                                font.pixelSize: 11
                                text: queueViewDialog.texts[queueEntry.index] || ""
                            }
                        }
                    }
                }
            }
            Label {
                visible: queueViewDialog.typing && queueViewDialog.texts.length > 0
                color: Theme.accent
                font.pixelSize: 12
                text: qsTr("Meine Eingabezeile ist leer — jetzt zustellen")
                HoverHandler { cursorShape: Qt.PointingHandCursor }
                TapHandler {
                    onTapped: {
                        const r = queueViewDialog.row()
                        if (r >= 0) sessions.releaseOwnerDraft(r)
                        queueViewDialog.close()
                    }
                }
            }
            Label {
                visible: queueViewDialog.typing && queueViewDialog.texts.length > 0
                Layout.preferredWidth: 500
                wrapMode: Text.WordWrap
                color: Theme.textDim
                font.pixelSize: 11
                text: qsTr("Nur wählen, wenn in der Eingabezeile der Session nichts von Ihnen steht. Sonst wird die Nachricht an Ihren Text angehängt und mit ihm abgeschickt.")
            }
        }
    }

    AppDialog {
        id: groupNameDialog
        width: 380
        property int windowId: -1     // >= 0: dieses Window zuordnen; Kennung, die Zeile kann wandern
        property string renaming: ""  // nicht leer: bestehende Gruppe umbenennen
        title: renaming.length > 0 ? qsTr("Gruppe umbenennen") : qsTr("Neue Gruppe")
        standardButtons: Dialog.Ok | Dialog.Cancel

        function start(id) { windowId = id; renaming = ""; groupNameField.text = ""; open() }
        function startRename(name) { windowId = -1; renaming = name; groupNameField.text = name; open() }

        onOpened: { groupNameField.forceActiveFocus(); groupNameField.selectAll() }
        onAccepted: {
            const name = groupNameField.text.trim()
            if (name.length === 0) return
            if (renaming.length > 0) windows.renameGroup(renaming, name)
            else window.groupWindow(windows.rowForId(windowId), name)
        }
        ColumnLayout {
            spacing: 8
            Label {
                Layout.preferredWidth: 340
                wrapMode: Text.WordWrap
                color: Theme.textDim
                font.pixelSize: 11
                text: qsTr("Fenster einer Gruppe stehen in der Seitenleiste zusammen und lassen sich gemeinsam ein- und ausklappen.")
            }
            TextField {
                id: groupNameField
                Layout.preferredWidth: 340
                placeholderText: qsTr("z. B. Release 1.5")
                onAccepted: groupNameDialog.accept()
            }
        }
    }

    // --- Window-Kontextmenü (QTMUX-83) --------------------------------------
    // Rechtsklick auf ein Projekt oder eine Familie, in Seitenleiste und Übersicht (QTMUX-168).
    NodeContextMenu {
        id: nodeMenu
        overviewShortcut: window.overviewVisible ? "" : Hotkeys.bindings["actOverview"]
        onOverviewRequested: if (!window.overviewVisible) window.toggleOverview()
        onToggleRequested: (kind, id) => sidebarModel.toggleCollapsed(kind, id)
        onRoleSetRequested: (dir) => window.openRoleSetDialog(dir)
        onFamilySetRequested: (id) => window.openFamilySetDialog(id)
        onSettingsRequested: (id) => window.openProjectSettings(id)
        onRemoveRequested: (id) => projectDeleteDialog.openFor(id)
        onFamilyMoveRequested: (id, familyId) => window.moveProjectToFamily(id, familyId)
        onFamilyCreateRequested: (id) => window.openFamilyDialog(id)
        onFamilyAssignRequested: (id) => familyDialog.openAssign(id)
        onFamilyRenameRequested: (id) => familyDialog.openRename(id)
        onDissolveRequested: (id) => window.dissolveFamily(id)
    }

    // Rechtsklick auf eine Sidebar-Kachel (= Window): qml/sidebar/WindowContextMenu.qml. Die
    // Instanz bleibt hier, damit Elternteil und Fokusrückgabe des Popups unverändert bleiben;
    // die Handler sind der Code, der vorher in den Einträgen stand.
    WindowContextMenu {
        id: windowMenu
        // „Session schließen“ schließt das vordere Fenster nur, wenn es ein einziges Pane hat und keine Übersicht darüberliegt.
        closeShortcut: windowMenu.windowId === window.activeWindowId && window.paneCount === 1 && !window.overviewVisible
                       ? Hotkeys.bindings["actCloseSession"] : ""
        onQueueViewRequested: (sid) => queueViewDialog.start(sid)
        onReleaseDraftRequested: (sid) => {
            const row = window.rowForSessionId(sid)
            if (row >= 0) sessions.releaseOwnerDraft(row)
        }
        onRenameRequested: (windowId, currentName) => windowRenameDialog.start(windowId, currentName)
        onAutoNameRequested: (windowId) => { const w = windows.windowById(windowId); if (w) w.name = "" }
        onOpenDirRequested: (dir) => window.openWorkingDir(dir)
        onCopyPathRequested: (dir) => {
            App.copyToClipboard(dir)
            window.notifyToast(qsTr("Pfad kopiert: %1").arg(dir))
        }
        // Gibt es das Fenster nicht mehr, ist die Zeile -1, und es geschieht nichts.
        onGroupRequested: (id, group) => window.groupWindow(windows.rowForId(id), group)
        onNewGroupRequested: (id) => { if (windows.windowById(id)) window.askGroupName(id) }
        onRoleSetRequested: (dir, sid) => window.openRoleSetDialog(dir, sid)
        // Die Ziele galten der Sitzung beim Öffnen. Steckt sie nicht mehr in diesem Fenster, geschieht nichts.
        onMoveRequested: (windowId, sid, kind, id) => {
            const w = windows.windowById(windowId)
            if (w && w.sessionIds().indexOf(sid) >= 0) window.moveSessionToNode(sid, windows.rowForId(windowId), kind, id)
        }
        onRoleRequested: (sid) => roleDialog.openFor(roleOverview.uidForId(sid))
        onCloseRequested: (id) => window.askCloseWindow(id)
        onClearControllerRequested: (windowId) => {
            const w = windows.windowById(windowId)
            if (!w) return
            const ids = w.sessionIds()
            for (let i = 0; i < ids.length; ++i) {
                const r = window.rowForSessionId(ids[i])
                if (r >= 0) sessions.clearMcpController(r)
            }
        }
    }

    AppDialog {
        id: windowRenameDialog
        width: 380
        property int windowId: -1
        title: qsTr("Fenster umbenennen")
        standardButtons: Dialog.Ok | Dialog.Cancel
        function start(id, name) { windowId = id; windowRenameField.text = name; open() }
        onOpened: { windowRenameField.forceActiveFocus(); windowRenameField.selectAll() }
        onAccepted: {
            const w = windows.windowById(windowRenameDialog.windowId)
            if (w) w.name = windowRenameField.text.trim()
        }
        ColumnLayout {
            spacing: 8
            Label {
                Layout.preferredWidth: 340
                wrapMode: Text.WordWrap
                color: Theme.textDim
                font.pixelSize: 11
                text: qsTr("Leer lassen = automatischer Name (Titel des aktiven Panes).")
            }
            TextField {
                id: windowRenameField
                Layout.preferredWidth: 340
                placeholderText: qsTr("z. B. Build, Server, Logs")
                onAccepted: windowRenameDialog.accept()
            }
        }
    }

    // --- Beenden bestätigen (QTMUX-41) --------------------------------------
    // Bewusst mit Aufzählung der offenen Sitzungen: Wer mehrere Agenten laufen
    // hat, sieht so, was er gerade mitreißen würde. Abschaltbar in den
    // Einstellungen (Abschnitt „Fenster").
    AppDialog {
        id: quitConfirmDialog
        width: 420
        title: qsTr("QTmux beenden?")
        standardButtons: Dialog.Ok | Dialog.Cancel
        onAboutToShow: closeAskDialog.close()   // nie beide Rückfragen: Das Beenden schließt auch, wonach jene fragt
        // `quitConfirmed` verhindert, dass der onClosing-Wächter gleich noch einmal fragt.
        onAccepted: { window.quitConfirmed = true; window.close() }
        ColumnLayout {
            spacing: 8
            Label {
                Layout.preferredWidth: 380
                wrapMode: Text.WordWrap
                color: Theme.textBright
                // Bewusst ohne Zahl im Satz: Singular/Plural wäre in jeder Sprache
                // anders zu bilden — die Anzahl zeigt die Aufzählung darunter.
                text: qsTr("Beim Beenden werden alle offenen Sitzungen samt ihrer laufenden Prozesse und Verbindungen geschlossen.")
            }
            Label {
                text: qsTr("Offene Sitzungen:")
                color: Theme.textBright
                font.pixelSize: 12
                font.bold: true
            }
            ColumnLayout {
                spacing: 2
                Layout.leftMargin: 4
                Repeater {
                    model: sessions
                    delegate: Label {
                        required property int index
                        required property string title
                        visible: index < 8
                        Layout.preferredWidth: 376
                        elide: Label.ElideRight
                        color: Theme.textDim
                        font.pixelSize: 12
                        textFormat: Text.PlainText   // Titel kommen von Programmen
                        text: "• " + title
                    }
                }
                Label {
                    textFormat: Text.PlainText
                    visible: sessions.count > 8
                    color: Theme.textDim
                    font.pixelSize: 12
                    text: qsTr("… und %1 weitere").arg(Math.max(0, sessions.count - 8))
                }
            }
        }
    }



}
