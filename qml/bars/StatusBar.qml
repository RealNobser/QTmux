import QtQuick
import QtQuick.Controls.Basic
import QTmux

// Statusleiste unten (Design 1a, Teil B; Fassung für das kleine Fenster QTMUX-204).
// Die Leiste zeigt nur und meldet: Zustand, Menüs, Dialoge und Modellaufrufe bleiben in Main.qml, das sie in
// EINEM Block verdrahtet (wie qml/sidebar/Sidebar.qml).
//
// Welche Anzeige in welcher Form dasteht, sagt der Plan (`StatusBarPlan`, Regeln in core/BarPlan.h). Regel des
// Entwurfs (docs/design/kleines-fenster/README.md): Das Wort geht, das Zeichen bleibt; was ruht, weicht zuerst ins
// Mehr-Menü. Den Rest bekommt die aktive Sitzung.
Rectangle {
    id: bar

    // --- Eingänge aus Main.qml -------------------------------------------------------------
    property string monoFamily
    // Aktive Sitzung; activeSid < 0 = keine. Der Laufzustand ist der ungünstigste ihres Fensters.
    property int activeSid: -1
    property string activeTitle
    property string activePath          // ganzer Pfad: Tooltip und Mehr-Menü
    property string activeDir           // derselbe, das Heimverzeichnis als „~“
    property int activeRunState: 0
    property bool activeAttention: false
    property var activeStateText: function() { return "" }   // Zustand in Worten, hängt an der Uhr
    property string gridText            // „Spalten×Zeilen“; leer = keine Größe bekannt
    property int sessionCount: 0
    property int decisionCount: 0       // „Wartet auf Sie“
    property int waitingCount: 0
    property int errorCount: 0
    property int stalledCount: 0
    property int notExactCount: 0
    property bool mcpListening: false
    property bool mcpNetworkAccess: false
    property string mcpAddress
    property int mcpPort: 0
    property bool vaultUnlocked: false
    property bool broadcastOn: false
    property bool locked: false         // Übersicht offen: nichts, was auf ein verdecktes Terminal wirkt
    property string schemeName
    // Misst einen Text: (Text, Form) → Breite; Form „full“, „short“, „icon“ oder „dir“ (Verzeichnis). Austauschbar, damit ein Test nicht von Schriften abhängt.
    property var textWidth: function(text, form) { return bar.measured(text, form !== "dir") }

    // --- Handlungen (Main.qml entscheidet) -------------------------------------------------
    signal sessionRequested()           // Tastatur ins Terminal
    signal overviewRequested()
    signal nextWaitingRequested()       // zur nächsten solchen Sitzung
    signal nextErrorRequested()
    signal nextStalledRequested()
    signal restoreReportRequested()
    signal mcpToggleRequested()
    signal mcpSettingsRequested()
    signal vaultRequested()
    signal broadcastToggleRequested()
    signal themeToggleRequested()
    signal appearanceRequested()
    signal stationRequested(bool forward)   // Tab: weiter zur Nachbarleiste

    // --- Tastatur und Vorleseprogramm ------------------------------------------------------
    // Beginnt auf der ersten Meldung, ohne Meldung auf der aktiven Sitzung. Wahr = betreten.
    function enterStation() {
        return bar.visible && barStation.enter(barStation.stops().find(i => i.visible
            && ["ownerWaits", "waiting", "errors", "stalled", "inexact", "summary"].indexOf(i.key) >= 0) || sessionField)
    }
    BarStation {
        id: barStation
        host: bar
        more: moreField
        stops: function() {
            const out = [sessionField]
            for (let i = 0; i < fields.count; ++i) out.push(fields.itemAt(i))
            return out.concat([moreField])
        }
        onQuit: bar.sessionRequested()
        onTabbed: (forward) => bar.stationRequested(forward)
    }
    // Steigt eine Meldung, sagt es das Vorleseprogramm, höflich und höchstens alle fünf Sekunden. Nicht beim Start (erst
    // wenn Main.qml es freigibt; bis dahin gibt es keine Zahlen, also keinen Bezug) und nicht bei verborgener Leiste.
    property bool announces: false
    signal announced(string text)
    onAnnounced: (text) => bar.Accessible.announce(text, Accessible.Polite)
    RiseAnnouncer {
        readonly property var order: ["ownerWaits", "errors", "waiting", "stalled", "inexact"]
        values: bar.announces && bar.visible
                ? [bar.decisionCount, bar.errorCount, bar.waitingCount, bar.stalledCount, bar.notExactCount] : []
        onAnnounce: (index) => bar.announced(bar.fieldName(order[index]))
    }

    // Reihenfolge von links nach rechts, wie `barplan::Field`.
    readonly property var keys: ["sessions", "ownerWaits", "waiting", "errors", "stalled", "inexact", "summary",
                                 "grid", "mcp", "vault", "broadcast", "design"]
    readonly property string mcpState: !bar.mcpListening ? "off" : bar.mcpNetworkAccess ? "lan" : "local"
    readonly property int messageCount: bar.decisionCount + bar.waitingCount + bar.errorCount + bar.stalledCount
                                        + bar.notExactCount
    readonly property color sessionDot: {
        const st = bar.activeRunState
        return bar.activeAttention ? Theme.accent
             : st === 1 ? Theme.ok : st === 2 ? Theme.warn
             : st === 3 ? Theme.danger : st === 4 ? Theme.muted : Theme.textDim
    }
    readonly property alias plan: rule.plan
    readonly property alias step: rule.step
    readonly property alias menu: moreMenu

    height: visible ? 26 : 0
    color: Theme.bgSidebar
    Accessible.role: Accessible.ToolBar
    Accessible.name: qsTr("Statusleiste")

    // --- Was in einem Feld steht -----------------------------------------------------------
    // EINE Quelle für Anzeige und Messung.
    function fieldText(key, form) {
        const word = form === "full"
        switch (key) {
        case "sessions":   return bar.sessionCount === 1 ? qsTr("1 Session") : qsTr("%1 Sessions").arg(bar.sessionCount)
        case "ownerWaits": return word ? qsTr("Wartet auf Sie: %1").arg(bar.decisionCount) : String(bar.decisionCount)
        case "waiting":    return word ? qsTr("%1 wartet").arg(bar.waitingCount) : String(bar.waitingCount)
        case "errors":     return word ? qsTr("%1 Fehler").arg(bar.errorCount) : String(bar.errorCount)
        case "stalled":    return word ? qsTr("%1 steht still").arg(bar.stalledCount) : String(bar.stalledCount)
        case "inexact":    return word ? qsTr("%1 nicht exakt").arg(bar.notExactCount) : String(bar.notExactCount)
        case "summary":    return String(bar.messageCount)
        case "grid":       return bar.gridText
        case "mcp":        return !bar.mcpListening ? qsTr("MCP aus")
                                : !bar.mcpNetworkAccess ? qsTr("MCP :%1").arg(bar.mcpPort)
                                : word ? qsTr("MCP LAN :%1").arg(bar.mcpPort) : qsTr("LAN")
        case "vault":      return !word ? "" : bar.vaultUnlocked ? qsTr("Vault offen") : qsTr("Vault zu")
        case "broadcast":  return !word ? "" : qsTr("Broadcast")
        case "design":     return (Theme.dark ? qsTr("Dunkel") : qsTr("Hell")) + (word ? " · " + bar.schemeName : "")
        }
        return ""
    }
    // Zeichen trägt nur, was wichtig ist, und dann in jeder Form.
    // (Hier stehen nur Namen von Zeichen in Anführungszeichen: test_icons liest sie.)
    function fieldIcon(key) {
        const names = {
            ownerWaits: "bell-bold", waiting: "chat-circle-bold", errors: "x-circle-bold", stalled: "pause-circle-bold",
            inexact: "restore-inexact", summary: "warning-bold",
            mcp: bar.mcpListening && bar.mcpNetworkAccess ? "broadcast-bold" : undefined,
            vault: bar.vaultUnlocked ? "lock-open-bold" : undefined,
            broadcast: bar.broadcastOn ? "broadcast-input-bold" : undefined
        }
        return names[key] || ''
    }
    function fieldTone(key) {
        return key === "errors" || (key === "summary" && bar.errorCount > 0) ? Theme.danger
             : key === "vault" || key === "broadcast" ? Theme.accent : Theme.warn
    }
    // Vorgelesen, in jeder Form gleich; der Tooltip beginnt damit.
    function fieldName(key) {
        const n = key === "sessions" ? bar.sessionCount : key === "ownerWaits" ? bar.decisionCount
                : key === "waiting" ? bar.waitingCount : key === "errors" ? bar.errorCount
                : key === "stalled" ? bar.stalledCount : key === "inexact" ? bar.notExactCount : bar.messageCount
        switch (key) {
        case "sessions":   return n === 1 ? qsTr("1 Sitzung insgesamt") : qsTr("%1 Sitzungen insgesamt").arg(n)
        case "ownerWaits": return n === 1 ? qsTr("1 Entscheidung wartet auf Sie") : qsTr("%1 Entscheidungen warten auf Sie").arg(n)
        case "waiting":    return n === 1 ? qsTr("1 Sitzung wartet auf Eingabe") : qsTr("%1 Sitzungen warten auf Eingabe").arg(n)
        case "errors":     return n === 1 ? qsTr("1 Sitzung meldet einen Fehler") : qsTr("%1 Sitzungen melden einen Fehler").arg(n)
        case "stalled":    return n === 1 ? qsTr("1 Sitzung steht still") : qsTr("%1 Sitzungen stehen still").arg(n)
        case "inexact":    return n === 1 ? qsTr("1 Agent ist nicht mit seinem Gespräch zurück")
                                          : qsTr("%1 Agenten sind nicht mit ihrem Gespräch zurück").arg(n)
        case "summary":    return n === 1 ? qsTr("1 Meldung") : qsTr("%1 Meldungen").arg(n)
        case "grid": {
            const size = bar.gridText.split("×")
            return size.length === 2 ? qsTr("Terminal %1 Spalten, %2 Zeilen, UTF-8").arg(size[0]).arg(size[1]) : ""
        }
        case "mcp":        return bar.mcpState === "off" ? qsTr("MCP-Server aus")
                                : bar.mcpState === "lan" ? qsTr("MCP-Server aus dem Netz erreichbar, Port %1").arg(bar.mcpPort)
                                                         : qsTr("MCP-Server an, nur dieser Rechner, Port %1").arg(bar.mcpPort)
        case "vault":      return bar.vaultUnlocked ? qsTr("Vault offen") : qsTr("Vault zu")
        case "broadcast":  return bar.broadcastOn ? qsTr("Broadcast an, Eingabe geht an alle Sitzungen") : qsTr("Broadcast aus")
        case "design":     return qsTr("Design %1, Farbschema %2").arg(Theme.dark ? qsTr("Dunkel", "mitten im Satz") : qsTr("Hell", "mitten im Satz")).arg(bar.schemeName)
        }
        return ""
    }
    function fieldHint(key) {
        switch (key) {
        case "ownerWaits": return qsTr("Klick: Übersicht öffnen")
        case "waiting": case "errors": case "stalled": return qsTr("Klick: zur nächsten wechseln")
        case "inexact":    return qsTr("Klick: Liste zeigen")
        case "summary":    return qsTr("Klick: alle zeigen")
        case "mcp": {
            const click = qsTr("Klick: ein- oder ausschalten · Rechtsklick: Einstellungen")
            return bar.mcpState !== "lan" ? click
                 : qsTr("Anfragen an %1:%2 brauchen ein Token.").arg(bar.mcpAddress).arg(bar.mcpPort) + "\n" + click
        }
        case "vault":      return qsTr("Klick: Vault verwalten")
        case "broadcast":  return qsTr("Klick: ein- oder ausschalten")
        case "design":     return qsTr("Klick: Design umschalten · Rechtsklick: Erscheinungsbild")
        }
        return ""
    }
    // Der Klick auf eine Anzeige und auf ihre Zeile im Mehr-Menü.
    function act(key) {
        switch (key) {
        case "session":    bar.sessionRequested(); break
        case "ownerWaits": bar.overviewRequested(); break
        case "waiting":    bar.nextWaitingRequested(); break
        case "errors":     bar.nextErrorRequested(); break
        case "stalled":    bar.nextStalledRequested(); break
        case "inexact":    bar.restoreReportRequested(); break
        case "summary":    moreMenu.toggle(barStation.acting); break
        case "mcp":        bar.mcpToggleRequested(); break
        case "mcpSettings": bar.mcpSettingsRequested(); break
        case "vault":      bar.vaultRequested(); break
        case "broadcast":  if (!bar.locked) bar.broadcastToggleRequested(); break
        case "design":     bar.themeToggleRequested(); break
        case "scheme":     bar.appearanceRequested(); break
        }
    }
    function actRight(key) {
        if (key === "mcp") bar.mcpSettingsRequested()
        else if (key === "vault") bar.vaultRequested()
        else if (key === "design") bar.appearanceRequested()
    }

    // --- Messen und Umschalten -------------------------------------------------------------
    // Alles, wovon Texte und Zustand abhängen, in EINEM Wert; der Titel gehört bewusst nicht dazu.
    // 🔑 Gemessen wird im Handler, nicht in dieser Bindung: Dort hinge sie an `metrics`, das die
    // Messung selbst ändert, eine Schleife.
    readonly property var facts: {
        const texts = {}
        for (const key of bar.keys)
            for (const form of ["full", "short", "icon"]) texts[key + "." + form] = bar.fieldText(key, form)
        return {
            state: { sessions: bar.sessionCount, ownerWaits: bar.decisionCount, waiting: bar.waitingCount,
                     errors: bar.errorCount, stalled: bar.stalledCount, inexact: bar.notExactCount,
                     grid: bar.gridText.length > 0, mcp: bar.mcpState, vaultOpen: bar.vaultUnlocked,
                     broadcast: bar.broadcastOn },
            texts: texts, font: bar.monoFamily, measure: bar.textWidth
        }
    }
    property real charWidth: 0          // Breite eines Zeichens, für das gekürzte Verzeichnis
    onFactsChanged: bar.measure()
    Component.onCompleted: bar.measure()
    function measure() {
        const f = bar.facts
        if (!f) return
        const widths = {}
        for (const key of bar.keys) {
            const w = {}
            for (const form of ["full", "short", "icon"]) w[form] = f.measure(f.texts[key + "." + form], form)
            widths[key] = w
        }
        bar.charWidth = f.measure("0", "full")
        const input = f.state
        input.widths = widths
        rule.input = input
        bar.fitDir()
    }
    // Gemerkt je Text; eine andere Schrift beginnt von vorn.
    property var _known: ({})
    property string _knownFont
    function measured(text, keep) {
        if (bar._knownFont !== bar.monoFamily) { bar._known = {}; bar._knownFont = bar.monoFamily }
        if (bar._known[text] !== undefined) return bar._known[text]
        metrics.font.family = bar.monoFamily
        metrics.text = text
        const w = metrics.advanceWidth
        if (keep) bar._known[text] = w      // Verzeichnisse nicht: Es werden immer neue
        return w
    }
    // Das Verzeichnis, von vorn gekürzt, bis es GEMESSEN passt: Gekürzt wird nach Zeichen, und ein Emoji oder ein
    // chinesisches Zeichen ist breiter als die anderen.
    property string shownDir
    function fitDir() {
        const room = sessionField.dirRoom
        let chars = bar.charWidth > 0 ? Math.floor(room / bar.charWidth) : 0
        let text = rule.shortenPath(bar.activeDir, chars)
        while (text.length > 0) {
            const w = bar.textWidth(text, "dir")
            if (w <= room) break
            chars = Math.min(chars - 1, Math.floor(chars * room / w))
            text = rule.shortenPath(bar.activeDir, chars)
        }
        bar.shownDir = text
    }
    onActiveDirChanged: bar.fitDir()
    TextMetrics { id: metrics; font.pixelSize: 11 }
    StatusBarPlan { id: rule; available: bar.visible ? bar.width : 0 }

    // --- Darstellung -----------------------------------------------------------------------
    Rectangle {   // Oberkante
        anchors.top: parent.top
        width: parent.width; height: 1
        color: Theme.border
    }

    StatusField {
        id: sessionField
        objectName: "sfSession"
        key: "session"
        station: barStation
        x: 6
        // Punkt, Abstand und Rand kosten 26; vor dem Verzeichnis stehen noch einmal 12.
        readonly property real room: Math.max(0, (bar.plan.sessionWidth || 0) - 26)
        readonly property real dirRoom: Math.max(0, room - Math.min(labelWidth, room) - 12)
        onDirRoomChanged: bar.fitDir()
        fontFamily: bar.monoFamily
        important: true
        hasDot: true
        dotColor: bar.sessionDot
        label: bar.activeSid < 0 ? qsTr("keine Session") : "#" + bar.activeSid + "  " + bar.activeTitle
        detail: bar.activeSid < 0 ? "" : bar.shownDir
        maxLabelWidth: Math.max(1, room)
        maxDetailWidth: dirRoom + 8
        // Der Zustand nennt eine Dauer: neu gefragt, sobald jemand hinsieht.
        name: bar.activeSid < 0 ? qsTr("keine Session")
            : (bar.activePath.length > 0 ? qsTr("Aktive Sitzung %1, %2, %3, Verzeichnis %4") : qsTr("Aktive Sitzung %1, %2, %3"))
                  .replace("%4", () => bar.activePath).replace("%3", () => bar.activeStateText(sessionField.hovered || sessionField.activeFocus))
                  .replace("%2", () => bar.activeTitle).replace("%1", "#" + bar.activeSid)
        tip: (bar.activeSid < 0 ? qsTr("keine Session")
                                : bar.activeTitle + "  #" + bar.activeSid + (bar.activePath.length > 0 ? "\n" + bar.activePath : ""))
             + "\n" + qsTr("Klick: Tastatur ins Terminal")
        onClicked: bar.act(key)
    }

    Row {
        anchors.right: parent.right
        anchors.rightMargin: 6
        spacing: 2
        Repeater {
            id: fields
            model: bar.keys
            delegate: StatusField {
                required property string modelData
                readonly property var planned: bar.plan.fields ? bar.plan.fields[modelData] : null
                key: modelData
                station: barStation
                objectName: "sf" + modelData.charAt(0).toUpperCase() + modelData.substring(1)
                visible: planned ? planned.inBar : false
                width: planned ? planned.width : 0
                fontFamily: bar.monoFamily
                label: planned ? bar.fieldText(key, planned.form) : ""
                iconName: bar.fieldIcon(key)
                iconColor: bar.fieldTone(key)
                important: iconName.length > 0
                name: bar.fieldName(key)
                tip: bar.fieldHint(key).length > 0 ? name + "\n" + bar.fieldHint(key) : name
                clickable: key !== "sessions" && key !== "grid" && !(key === "broadcast" && bar.locked)
                opacity: key === "broadcast" && bar.locked ? 0.5 : 1.0
                toggles: key === "mcp" || key === "broadcast"
                on: key === "mcp" ? bar.mcpListening : bar.broadcastOn
                onClicked: bar.act(key)
                onRightClicked: bar.actRight(key)
            }
        }
        StatusField {
            id: moreField
            objectName: "sfMore"
            key: "more"
            station: barStation
            width: 28
            iconName: "dots-three-bold"
            iconSize: 14
            iconColor: hovered || moreMenu.visible || activeFocus ? Theme.textBright : Theme.muted
            name: qsTr("Alle Anzeigen")
            tip: moreMenu.visible ? "" : name
            Accessible.role: Accessible.ButtonMenu
            Accessible.name: moreMenu.visible ? qsTr("%1, offen").arg(name) : qsTr("%1, zu").arg(name)
            onClicked: moreMenu.toggle(barStation.acting)

            StatusMenu {
                id: moreMenu
                host: bar
                more: moreField
            }
        }
    }
}
