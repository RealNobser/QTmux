import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Effects
import QTmux

// Kopfleiste: Schnellzugriff mit Phosphor-Icons, in der Mitte die Befehlssuche, rechts der Update-Hinweis.
//
// Die Leiste zeigt nur und meldet: Zustand, Menüs, Dialoge, Modellaufrufe und die Liste der Befehle bleiben in
// Main.qml, das sie in EINEM Block verdrahtet (QTMUX-204, wie qml/sidebar/Sidebar.qml). Der Update-Hinweis
// spricht selbst mit `Updates`.
//
// Was bei dieser Breite dasteht und was im Mehr-Menü, sagt der Plan (`HeaderBarPlan`, Regeln in core/BarPlan.h,
// Entwurf docs/design/kleines-fenster/README.md): Knöpfe weichen mit ihrer Gruppe und deren Trennlinie, das
// Suchfeld wird erst schmaler und dann selbst zum Knopf.
ToolBar {
    id: bar

    // --- Eingänge aus Main.qml -------------------------------------------------------------
    property string newTypeLabel
    property bool hasSession: false
    property bool vaultUnlocked: false
    property bool broadcastOn: false
    property bool mcpListening: false
    property string mcpAddress
    property int mcpPort: 0
    // Übersicht offen: Was auf ein verdecktes Terminal wirkte, ist gesperrt, die Befehlsliste kürzer.
    property bool overviewOpen: false
    // Liefert die Befehle, frisch bei jedem Öffnen: [{title, sub, icon, keywords?, forOverview?, run}].
    property var commandSource: function() { return [] }
    property bool mcpNetworkAccess: false
    property bool statusBarShown: true  // ist sie aus, steht „LAN“ am MCP-Knopf
    property string searchShortcutText
    property var shortcutOf: function(action) { return "" }   // Kürzel einer Aktion, fertig zum Anzeigen
    // Misst einen Text: (Text, Form) → Breite; Form „hint“ (Update-Hinweis) oder „lan“. Austauschbar, damit
    // ein Test nicht von Schriften abhängt.
    property var textWidth: function(text, form) { return bar.measured(text, form) }

    // --- Handlungen (Main.qml entscheidet) -------------------------------------------------
    signal newSessionRequested()
    signal typeMenuRequested(Item anchor)
    signal sshRequested()
    signal serialRequested()
    signal connectionsRequested()
    signal vaultRequested()
    signal closeRequested()
    signal splitRequested(int orientation)
    signal broadcastToggleRequested()
    signal overviewToggleRequested()
    signal themeToggleRequested()
    signal mcpToggleRequested()
    signal settingsRequested()
    signal aboutRequested()
    signal leaveRequested()             // die Tastatur gehört wieder dem Terminal
    signal stationRequested(bool forward)   // Tab: weiter zur Nachbarleiste

    // --- Tastatur --------------------------------------------------------------------------
    // Beginnt bei „Neue Session“. Das offene Suchfeld ist kein Halt: Dort gehören die Pfeile dem Text, und es hat
    // sein eigenes Kürzel; als Knopf ist es einer.
    function enterStation() { return bar.visible && barStation.enter(null) }
    BarStation {
        id: barStation
        host: bar
        scoped: true
        more: moreBtn
        end: updateHint
        stops: function() {
            const out = []
            for (let i = 0; i < buttons.children.length; ++i) {
                const c = buttons.children[i]
                if (c === searchSlot) out.push(searchKnob)
                else if (c.trigger) out.push(c)
            }
            return out.concat([updateHint, updateHint.dismissButton])
        }
        onQuit: bar.leaveRequested()
        onTabbed: (forward) => bar.stationRequested(forward)
    }

    // --- Befehlssuche ----------------------------------------------------------------------
    readonly property bool paletteOpen: cmdPopup.visible
    readonly property Item searchField: cmdBar
    readonly property Item moreButton: moreBtn
    // Explizit öffnen (nicht nur über onActiveFocusChanged) — sonst bleibt die Palette tot, wenn das
    // Feld nach einem Befehl noch den Fokus hat.
    function openPalette() { cmdInput.forceActiveFocus(); cmdInput.selectAll(); cmdPopup.openFor() }

    // Gleiche Adresse wie window.icon in Main.qml. Der Wächter test_icons erfasst Aufrufe
    // von icon und iconSrc; darum dieser Name und kein anderer.
    function iconSrc(name) { return "qrc:/icons/" + name + ".svg" }

    // --- Plan ------------------------------------------------------------------------------
    readonly property alias plan: rule.plan
    readonly property alias step: rule.step
    readonly property alias menu: moreMenu
    readonly property string mcpState: !bar.mcpListening ? "off" : bar.mcpNetworkAccess ? "lan" : "local"
    readonly property color mcpColor: bar.mcpState === "lan" ? Theme.warn : Theme.accent
    function shows(key) { return bar.plan.shows ? bar.plan.shows[key] : true }
    // Auch dann als Knopf, wenn neben den Knöpfen weniger Platz ist, als der Plan ausrechnete: lieber ein Knopf als
    // ein Feld ohne Platz. Der Kern meldet den Unterschied im Debug-Bau (`checkRoom`).
    readonly property bool searchAsButton: bar.plan.searchAsButton === true
                                           || (buttons.width > 0 && searchSlot.width < Math.min(130, bar.plan.searchWidth || 0))
    Timer { id: roomCheck; interval: 200; onTriggered: rule.checkRoom(searchSlot.width) }
    // Alles, wovon Breiten abhängen, in EINEM Wert; gemessen wird im Handler, nicht in dieser Bindung (Schleife,
    // siehe StatusBar.qml).
    readonly property var facts: ({
        state: { mcp: bar.mcpState, vaultOpen: bar.vaultUnlocked, broadcast: bar.broadcastOn, overviewOpen: bar.overviewOpen,
                 statusBarHidden: !bar.statusBarShown, hint: updateHint.shown, hintClosable: updateHint.closable },
        full: updateHint.fullText, short: updateHint.shortText, lan: qsTr("LAN"), measure: bar.textWidth
    })
    onFactsChanged: bar.measure()
    Component.onCompleted: bar.measure()
    function measure() {
        const f = bar.facts
        if (!f) return
        const input = f.state
        input.hintTextFull = Math.ceil(f.measure(f.full, "hint"))
        input.hintTextShort = Math.ceil(f.measure(f.short, "hint"))
        input.mcpLan = Math.max(62, Math.ceil(f.measure(f.lan, "lan")) + 36)   // Zeichen, Abstand, Rand
        rule.input = input
    }
    function measured(text, form) {
        const m = form === "lan" ? lanMetrics : hintMetrics
        m.text = text
        return m.advanceWidth
    }
    TextMetrics { id: hintMetrics; font.pixelSize: 12; font.weight: Font.Medium; font.features: { "tnum": 1 } }
    TextMetrics { id: lanMetrics; font.pixelSize: 11; font.weight: Font.DemiBold }
    HeaderBarPlan { id: rule; available: bar.visible ? bar.width : 0 }

    // --- Knöpfe, die ins Mehr-Menü weichen können --------------------------------------------
    // Name im Menü, ob er wirkt, und was er tut: eine Quelle für Leiste und Menü.
    function buttonName(key) {
        switch (key) {
        case "ssh":          return qsTr("Neue SSH-Verbindung …")
        case "serial":       return qsTr("Neue serielle Verbindung …")
        case "connections":  return qsTr("Verbindungen verwalten …")
        case "vault":        return qsTr("Secrets-Vault …")
        case "closeSession": return qsTr("Session schließen")
        case "splitH":       return qsTr("Nebeneinander teilen")
        case "splitV":       return qsTr("Untereinander teilen")
        case "broadcast":    return qsTr("Eingabe an alle Sessions")
        case "overview":     return qsTr("Übersicht")
        case "mcp":          return qsTr("MCP-Server")
        case "design":       return qsTr("Design umschalten")
        case "about":        return qsTr("Über QTmux")
        }
        return ""
    }
    function buttonShortcut(key) {
        const actions = { ssh: "actNewSsh", serial: "actNewSerial", connections: "actConnections", vault: "actVault",
                          closeSession: "actCloseSession", splitH: "actSplitH", splitV: "actSplitV", broadcast: "actBroadcast", overview: "actOverview",
                          mcp: "actMcpToggle", design: "actToggleTheme", about: "actAbout" }
        return bar.shortcutOf(actions[key])
    }
    // Bei offener Übersicht ist gesperrt, was auf ein verdecktes Terminal wirkte.
    function buttonEnabled(key) {
        if (key === "closeSession") return bar.hasSession && !bar.overviewOpen
        return !bar.overviewOpen || (key !== "splitH" && key !== "splitV" && key !== "broadcast")
    }
    // Zustand in einem Wort; leer = aus.
    function buttonState(key) {
        return key === "vault" ? (bar.vaultUnlocked ? qsTr("offen") : "")
             : key === "broadcast" ? (bar.broadcastOn ? qsTr("an") : "")
             : key === "overview" ? (bar.overviewOpen ? qsTr("geöffnet") : "")
             : key === "mcp" ? (bar.mcpState === "lan" ? qsTr("LAN") : bar.mcpState === "local" ? qsTr("an") : "") : ""
    }
    // Vorgelesen auch, dass etwas aus ist.
    function buttonSpoken(key) {
        const state = bar.buttonState(key)
        const off = key === "vault" ? qsTr("zu") : key === "overview" ? qsTr("geschlossen") : key === "broadcast" || key === "mcp" ? qsTr("aus") : ""
        const words = state.length > 0 ? state : off
        return words.length > 0 ? bar.buttonName(key) + ", " + words : bar.buttonName(key)
    }
    function act(key) {
        if (!bar.buttonEnabled(key)) return
        switch (key) {
        case "ssh":          bar.sshRequested(); break
        case "serial":       bar.serialRequested(); break
        case "connections":  bar.connectionsRequested(); break
        case "vault":        bar.vaultRequested(); break
        case "closeSession": bar.closeRequested(); break
        case "splitH":       bar.splitRequested(Qt.Horizontal); break
        case "splitV":       bar.splitRequested(Qt.Vertical); break
        case "broadcast":    bar.broadcastToggleRequested(); break
        case "overview":     bar.overviewToggleRequested(); break
        case "mcp":          bar.mcpToggleRequested(); break
        case "design":       bar.themeToggleRequested(); break
        case "about":        bar.aboutRequested(); break
        }
    }
    component BarButton: IconToolButton {
        id: btn
        property string key                 // leer: Der Knopf bleibt immer
        keepsFocus: true
        visible: btn.key.length === 0 || bar.shows(btn.key)
        enabled: bar.buttonEnabled(btn.key)
        tip: bar.buttonName(btn.key)
        // Ein Schalter sagt auch, dass er aus ist; das Aussehen sagt es einem Vorleseprogramm nicht.
        Accessible.name: ["vault", "broadcast", "overview", "mcp"].indexOf(btn.key) >= 0 ? bar.buttonSpoken(btn.key) : btn.tip
        onClicked: if (btn.key.length > 0) bar.act(btn.key)
        function trigger() { btn.clicked() }
        Keys.onPressed: (e) => { e.accepted = barStation.press(btn, e) }
        Keys.onReleased: (e) => { e.accepted = barStation.released(btn, e) }
        onVisibleChanged: barStation.lost()
        onEnabledChanged: barStation.lost()
        Rectangle {                         // eingeschaltet: nicht nur an der Farbe zu sehen
            objectName: "activeStroke"
            visible: btn.active
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 1
            width: 14; height: 2; radius: 1
            color: btn.enabled ? btn.activeColor : Theme.border
        }
    }

    // Feste Höhe: das innen mit anchors.fill verankerte RowLayout liefert
    // sonst keine implizite Höhe, die ToolBar würde auf 0 kollabieren.
    height: 44
    Accessible.role: Accessible.ToolBar
    Accessible.name: qsTr("Kopfleiste")
    background: Rectangle {
        color: Theme.bgElevated
        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width; height: 1
            color: Theme.border
        }
    }
    // Die Leiste endet vor dem Update-Hinweis und schneidet bei schmalem Fenster
    // ab; der Hinweis selbst ist rechts verankert und bleibt immer sichtbar
    // (Entwurf §8: „der Hinweis bleibt“).
    Item {
        id: area
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.right: updateHint.visible ? updateHint.left : parent.right
        anchors.rightMargin: updateHint.visible ? 6 : 0
        clip: true
    RowLayout {
        id: buttons
        anchors.fill: parent
        anchors.leftMargin: 8
        anchors.rightMargin: updateHint.visible ? 0 : 8
        spacing: 3

        BarButton {
            objectName: "tbNew"
            icon.source: bar.iconSrc("plus")
            tip: qsTr("Neue Session: %1").arg(bar.newTypeLabel)
            onClicked: bar.newSessionRequested()
        }
        BarButton {
            objectName: "tbType"
            icon.source: bar.iconSrc("caret-down")
            icon.width: 14; icon.height: 14
            implicitWidth: 22
            tip: qsTr("Session-Typ wählen")
            onClicked: bar.typeMenuRequested(this)
        }

        ToolSeparator { visible: bar.shows("connections") || bar.shows("vault") }

        BarButton { key: "ssh"; objectName: "tbSsh"; icon.source: bar.iconSrc("plugs") }
        BarButton { key: "serial"; objectName: "tbSerial"; icon.source: bar.iconSrc("usb") }
        BarButton { key: "connections"; objectName: "tbConnections"; icon.source: bar.iconSrc("bookmark") }
        BarButton { key: "vault"; objectName: "tbVault"; icon.source: bar.iconSrc("key"); active: bar.vaultUnlocked }

        ToolSeparator { visible: bar.shows("closeSession") }

        BarButton { key: "closeSession"; objectName: "tbCloseSession"; icon.source: bar.iconSrc("x") }

        ToolSeparator { visible: bar.shows("splitH") }

        BarButton { key: "splitH"; objectName: "tbSplitH"; icon.source: bar.iconSrc("split-h") }
        BarButton { key: "splitV"; objectName: "tbSplitV"; icon.source: bar.iconSrc("split-v") }

        ToolSeparator { visible: bar.shows("broadcast") }

        BarButton {
            key: "broadcast"
            objectName: "tbBroadcast"
            icon.source: bar.iconSrc("broadcast-input")
            active: bar.broadcastOn
            tip: bar.broadcastOn ? qsTr("Broadcast-Eingabe: an (an alle Sessions)")
                                       : qsTr("Eingabe an alle Sessions (Broadcast)")
        }

        // Platz des Suchfelds: alles, was übrig ist, das Feld steht in der Mitte.
        Item {
            id: searchSlot
            onWidthChanged: roomCheck.restart()       // erst, wenn die Reihe steht
            Layout.fillWidth: true
            Layout.fillHeight: true
            BarButton {
                id: searchKnob
                objectName: "tbSearch"
                visible: bar.searchAsButton
                anchors.centerIn: parent
                icon.source: bar.iconSrc("command")
                icon.width: 16; icon.height: 16
                tip: bar.searchShortcutText.length > 0 ? qsTr("Befehl suchen … (%1)").arg(bar.searchShortcutText)
                                                       : qsTr("Befehl suchen …")
                background: Rectangle { radius: 6; color: Theme.bgMain; border.width: 1; border.color: Theme.border }
                onClicked: bar.openPalette()
            }
        }

        // Gedrückt, solange die Übersicht offen ist, egal womit sie auf- oder zuging: Es zählt `overviewOpen`.
        BarButton {
            key: "overview"
            objectName: "tbOverview"
            icon.source: bar.iconSrc("eye")
            active: bar.overviewOpen
            readonly property string shortcut: bar.buttonShortcut("overview")
            readonly property string what: bar.overviewOpen ? qsTr("Übersicht schließen") : qsTr("Übersicht öffnen")
            tip: shortcut.length > 0 ? what + " (" + shortcut + ")" : what
            Accessible.checkable: true
            Accessible.checked: bar.overviewOpen
        }
        BarButton {
            key: "design"
            objectName: "tbDesign"
            icon.source: Theme.dark ? bar.iconSrc("sun") : bar.iconSrc("moon")
            tip: Theme.dark ? qsTr("Helles Design") : qsTr("Dunkles Design")
        }
        BarButton {
            key: "mcp"
            objectName: "tbMcp"
            icon.source: bar.iconSrc("broadcast")
            active: bar.mcpListening
            activeColor: bar.mcpColor
            tip: bar.mcpListening ? qsTr("MCP-Server: an (%1:%2)").arg(bar.mcpAddress).arg(bar.mcpPort)
                               : qsTr("MCP-Server: aus")
            // Ohne Statusleiste steht hier, dass er aus dem Netz erreichbar ist.
            text: qsTr("LAN")
            display: bar.plan.mcpLabel === true ? AbstractButton.TextBesideIcon : AbstractButton.IconOnly
            font.pixelSize: 11
            font.weight: Font.DemiBold
            spacing: 4
            palette.windowText: Theme.textBright
            implicitWidth: bar.plan.mcpLabel === true ? rule.input.mcpLan : 36
        }
        BarButton {
            objectName: "tbSettings"
            icon.source: bar.iconSrc("gear")
            tip: qsTr("Einstellungen …")
            onClicked: bar.settingsRequested()
        }
        BarButton { key: "about"; objectName: "tbAbout"; icon.source: bar.iconSrc("info") }
        BarButton {
            id: moreBtn
            objectName: "tbMore"
            visible: bar.plan.more === true
            readonly property string dot: bar.plan.dot || "none"
            // Welche eingeschalteten Knöpfe darin liegen, sagt auch der vorgelesene Name.
            readonly property var inside: ["vault", "broadcast", "overview", "mcp"].filter(k => !bar.shows(k) && (k !== "mcp" || bar.mcpState === "lan")
                                                                                    && bar.buttonState(k).length > 0)
            icon.source: bar.iconSrc("dots-three-bold")
            tip: moreMenu.visible ? "" : fullName
            readonly property string fullName: dot === "none" ? qsTr("Weitere Knöpfe")
                : qsTr("Weitere Knöpfe, darin aktiv: %1").arg(inside.map(k => bar.buttonName(k).replace(/ …$/, "")).join(", "))
            Accessible.role: Accessible.ButtonMenu
            Accessible.name: moreMenu.visible ? qsTr("%1, offen").arg(fullName) : qsTr("%1, zu").arg(fullName)
            onClicked: moreMenu.toggle(barStation.acting)
            Rectangle {
                objectName: "moreDot"
                visible: moreBtn.dot !== "none"
                anchors.right: parent.right
                anchors.rightMargin: 5
                y: 4
                width: 7; height: 7; radius: 3.5
                border.width: 1.5
                border.color: Theme.bgElevated
                color: moreBtn.dot === "warn" ? Theme.warn : Theme.accent
            }
            HeaderMenu {
                id: moreMenu
                host: bar
                more: moreBtn
            }
        }
    }

        // --- Dauerhaftes Such-/Befehlsfeld (VSCode-Stil) -----------------
        // Bei Fokus (Klick oder Strg/Cmd+K) klappt darunter
        // die Befehlsliste (cmdPopup) auf. Tippen filtert, ↑/↓ wählt, Enter führt aus.
        Rectangle {
            id: cmdBar
            // 🔑 Dasselbe Feld in jeder Stufe: an seinem Platz in der Reihe oder, wenn dort nur der Knopf steht,
            // offen über den Nachbarn. Es liegt darum neben der Reihe, nicht in ihr.
            visible: !bar.searchAsButton || cmdInput.activeFocus
            width: bar.searchAsButton ? Math.min(340, area.width - 16)
                                      : Math.min(bar.plan.searchWidth || 340, searchSlot.width)   // nie über die Nachbarn
            height: 28
            x: Math.max(8, Math.min(area.width - width - 8, buttons.x + searchSlot.x + (searchSlot.width - width) / 2))
            y: (area.height - height) / 2
            radius: 6
            color: Theme.bgMain
            border.color: cmdInput.activeFocus ? Theme.accent : Theme.border
            border.width: 1
            // Die ganze Fläche nimmt die Maus an: Aufgeklappt liegt das Feld über Knöpfen, die sonst Klick und
            // Überfahren neben dem Text bekämen.
            MouseArea {
                anchors.fill: parent
                hoverEnabled: true
                acceptedButtons: Qt.AllButtons
                cursorShape: Qt.IBeamCursor
                onPressed: cmdInput.forceActiveFocus()
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 9
                anchors.rightMargin: 8
                spacing: 7

                // Command-Icon (getönt, folgt Fokus).
                Item {
                    implicitWidth: 15; implicitHeight: 15
                    Layout.alignment: Qt.AlignVCenter
                    Image {
                        id: cmdBarIco
                        anchors.fill: parent
                        source: bar.iconSrc("command")
                        sourceSize.width: 15; sourceSize.height: 15
                        visible: false
                    }
                    MultiEffect {
                        anchors.fill: parent
                        source: cmdBarIco
                        brightness: 1.0   // s. cmdPopup-Delegate: erst weiß, dann colorize
                        colorization: 1.0
                        colorizationColor: cmdInput.activeFocus ? Theme.accent : Theme.textDim
                    }
                }

                TextField {
                    id: cmdInput
                    objectName: "cmdInput"
                    activeFocusOnTab: false        // Klick oder Kürzel; Tab gehört dem Programm bzw. der Übersicht
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignVCenter
                    placeholderText: bar.plan.searchShortText === true && !bar.searchAsButton ? qsTr("Suchen …") : qsTr("Befehl suchen …")
                    Accessible.name: qsTr("Befehl suchen …")
                    font.pixelSize: 12
                    color: Theme.textBright
                    placeholderTextColor: Theme.textDim
                    verticalAlignment: TextInput.AlignVCenter
                    background: null
                    padding: 0
                    // Fokus öffnet das Popup, Fokusverlust schließt es (Klick ins
                    // Terminal/anderswo); Item-Klicks im Popup nehmen keinen Fokus.
                    onActiveFocusChanged: activeFocus ? cmdPopup.openFor() : cmdPopup.close()
                    // Tippen filtert; falls das Popup (nach einem Befehl) zu war, wieder öffnen.
                    onTextChanged: {
                        cmdPopup.applyFilter(text)
                        if (activeFocus && !cmdPopup.visible) cmdPopup.openFor()
                    }
                    Keys.onDownPressed: cmdList.incrementCurrentIndex()
                    Keys.onUpPressed: cmdList.decrementCurrentIndex()
                    Keys.onReturnPressed: cmdPopup.runCurrent()
                    Keys.onEnterPressed: cmdPopup.runCurrent()
                    // Schließt die Liste; onClosed gibt die Tastatur zurück. Ohne Liste (selten: das Fenster war weg) direkt.
                    Keys.onEscapePressed: if (cmdPopup.visible) cmdPopup.close(); else bar.leaveRequested()
                }

                // Tastenkürzel-Hinweis.
                Text {
                    textFormat: Text.PlainText
                    text: bar.searchShortcutText
                    color: Theme.textDim
                    font.pixelSize: 10
                    Layout.alignment: Qt.AlignVCenter
                }
            }

            // Aufklappende Befehlsliste, unter dem Feld verankert.
            Popup {
                id: cmdPopup
                objectName: "cmdPopup"
                parent: cmdBar
                y: cmdBar.height + 4
                x: 0
                width: Math.min(420, bar.width - 8)
                margins: 4             // ragt im schmalen Fenster nicht hinaus
                padding: 4
                focus: false           // Textfeld behält den Fokus
                // Ein Klick daneben schließt sie, bevor er wirkt; ein neues Fenster aus der
                // Werkzeugleiste bekommt so weiter die Tastatur.
                closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
                // 🔑 Ohne Liste behält das Feld die Tastatur nie: Ein Klick auf einen Knopf der Leiste nähme sie ihm nicht
                // (`keepsFocus`), und das nächste Enter träfe eine Liste, die niemand sieht.
                onClosed: if (cmdInput.activeFocus) bar.leaveRequested()
                background: AppPopupBg {}

                property var allCommands: []
                property var filtered: []

                // Die Übersicht geht auf oder zu, während die Liste steht: neu bauen.
                Connections {
                    target: bar
                    function onOverviewOpenChanged() {
                        if (!cmdPopup.visible) return
                        cmdPopup.allCommands = cmdPopup.buildCommands()
                        cmdPopup.applyFilter(cmdInput.text)
                    }
                }

                function buildCommands() { return bar.commandSource() }

                // Gesucht wird im Titel und — falls der Eintrag eines mitbringt — in
                // seinen `keywords` (QTMUX-96: die Beschreibung eines Projekt-Befehls).
                // Bewusst NICHT in `sub` aller Einträge: dort stehen Kürzel und
                // Sammelbegriffe wie „Fenster", die sonst massenhaft mitträfen.
                function applyFilter(text) {
                    var q = text.trim().toLowerCase()
                    filtered = (q.length === 0)
                        ? allCommands
                        : allCommands.filter(function(cmd){
                              if (cmd.title.toLowerCase().indexOf(q) >= 0) return true
                              return cmd.keywords !== undefined
                                     && cmd.keywords.toLowerCase().indexOf(q) >= 0 })
                    cmdList.currentIndex = filtered.length > 0 ? 0 : -1
                }

                // Bei Fokus öffnen: Befehle frisch zusammenstellen (aktuelle Sessions)
                // und nach dem aktuellen Feldinhalt filtern.
                function openFor() {
                    allCommands = buildCommands()
                    applyFilter(cmdInput.text)
                    if (!visible) open()
                }

                // Markierten Befehl ausführen: erst Feld leeren + schließen, dann
                // via Qt.callLater ausführen (damit Folge-Dialoge nicht verdeckt werden).
                function runCurrent() {
                    if (!visible) { openFor(); return }     // nie etwas ausführen, das niemand sieht
                    if (cmdList.currentIndex < 0 || cmdList.currentIndex >= filtered.length) return
                    var cmd = filtered[cmdList.currentIndex]
                    // Stammt die Liste noch aus der Zeit vor der Übersicht, gilt sie nicht.
                    if (bar.overviewOpen && !cmd.forOverview) { openFor(); return }
                    // In dieser Reihenfolge: Bei geschlossener Liste öffnet jede Textänderung sie neu.
                    cmdInput.text = ""
                    // Gibt den Fokus ins Terminal zurück (onClosed) → Feld-Status ist sauber „unfokussiert",
                    // sodass das nächste Cmd+K / der nächste Klick zuverlässig öffnet. In einem inaktiven Fenster hat
                    // das Feld ihn nicht, dann hier.
                    const had = cmdInput.activeFocus
                    close()
                    if (!had) bar.leaveRequested()
                    Qt.callLater(cmd.run)
                }

                contentItem: ListView {
                    id: cmdList
                    implicitHeight: Math.min(contentHeight, 360)
                    clip: true
                    model: cmdPopup.filtered
                    currentIndex: 0
                    ScrollIndicator.vertical: ScrollIndicator {}

                    delegate: Rectangle {
                        id: cmdRow
                        required property var modelData
                        required property int index
                        width: ListView.view.width
                        height: 38
                        radius: 6
                        color: index === cmdList.currentIndex ? Theme.sidebarSelected
                             : rowHover.hovered ? Theme.sidebarHover : "transparent"
                        HoverHandler { id: rowHover }
                        TapHandler {
                            onTapped: { cmdList.currentIndex = cmdRow.index; cmdPopup.runCurrent() }
                        }
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            spacing: 10
                            // Monochromes SVG themegerecht einfärben (explizite
                            // MultiEffect-Form: layer.effect greift im Delegate nicht).
                            Item {
                                implicitWidth: 16; implicitHeight: 16
                                Image {
                                    id: cmdIcon
                                    anchors.fill: parent
                                    source: bar.iconSrc(cmdRow.modelData.icon)
                                    sourceSize.width: 16; sourceSize.height: 16
                                    visible: false
                                }
                                MultiEffect {
                                    anchors.fill: parent
                                    source: cmdIcon
                                    // Schwarzes SVG erst auf Weiß heben (brightness),
                                    // dann colorize → volle Zielhelligkeit (sonst
                                    // gewichtet colorize mit der Quell-Luminanz ~0).
                                    brightness: 1.0
                                    colorization: 1.0
                                    colorizationColor: cmdRow.index === cmdList.currentIndex
                                                       ? Theme.accent : Theme.textBright
                                }
                            }
                            Text {
                                textFormat: Text.PlainText   // auch Sitzungstitel
                                text: cmdRow.modelData.title
                                color: Theme.textBright
                                font.pixelSize: 13
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                            Text {
                                textFormat: Text.PlainText
                                text: cmdRow.modelData.sub
                                visible: cmdRow.modelData.sub.length > 0
                                color: Theme.textDim
                                font.pixelSize: 11
                                // 🔑 Beides Pflicht, sonst verschwindet der NAME des Befehls.
                                // `sub` hatte weder Deckel noch elide und bekam im RowLayout
                                // seine volle implicitWidth; der Titel daneben hat
                                // `fillWidth` und damit ein Minimum von 0 — er wurde also
                                // auf null gequetscht. Jahrelang unauffällig, weil `sub`
                                // immer nur ein kurzes Tastenkürzel war; erst die
                                // Projekt-Befehle aus QTMUX-96 bringen lange Beschreibungen
                                // mit, und dann fehlte ausgerechnet bei den ausführlich
                                // beschriebenen Einträgen der Name.
                                elide: Text.ElideRight
                                Layout.maximumWidth: cmdRow.width * 0.55
                            }
                        }
                    }

                    Text {
                        anchors.centerIn: parent
                        visible: cmdList.count === 0
                        text: qsTr("Keine Treffer")
                        color: Theme.textDim
                        font.pixelSize: 12
                    }
                }
            }
        }
    }
    // Hinweis des Update-Ablaufs (Entwurf §8). Der Entwurf setzt ihn ans rechte
    // Ende einer Tab-Leiste über dem Terminal; QTmux hat keine — seine
    // Sitzungen stehen in der senkrechten Seitenleiste. Die waagerechte Leiste
    // über dem Terminal ist diese Kopfleiste: immer sichtbar (anders als die
    // abschaltbare Statusleiste), nie über dem Terminal, schiebt nichts weg.
    UpdateHint {
        id: updateHint
        objectName: "updateHint"
        station: barStation
        form: bar.plan.hint === "short" || bar.plan.hint === "icon" ? bar.plan.hint : "full"
        anchors.right: parent.right
        anchors.rightMargin: 8
        anchors.verticalCenter: parent.verticalCenter
    }
}
