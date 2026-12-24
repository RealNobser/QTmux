pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Effects
import QTmux

// Seitenleiste (Design 1a/2a, QTMUX-83): Kopfzeile mit Schriftzug und Chevron, Liste der
// Windows mit Gruppenköpfen (SidebarGroupHeader), Kacheln (SidebarTile) und der Neu-Knopfzeile.
// Die Leiste zeigt nur und meldet: Zustand, Menüs, Dialoge und Modellaufrufe bleiben in
// Main.qml, das die Signale behandelt (QTMUX-167, Stufe 2, Tranche 4).
Rectangle {
    id: sidebar

    // --- Eingänge aus Main.qml -------------------------------------------------------------
    property var windowModel: null
    property int activeRow: -1
    // Anzeige-Reihenfolge nach Familie und Projekt (SidebarModel, QTMUX-168); null = die Liste
    // zeigt `windowModel` selbst. Alle Zeilen in den Signalen sind Zeilen von `windowModel`.
    property var orderModel: null
    readonly property int orderRevision: orderModel ? orderModel.revision : 0
    readonly property bool structured: orderModel ? orderModel.hasStructure : false
    // Köpfe und Ziele gibt es auch, solange noch kein Fenster in einem Projekt steht.
    readonly property bool hasNodes: orderModel ? orderRevision >= 0 && orderModel.hasNodes === true : false
    function sourceRow(row) { return orderModel ? orderModel.sourceRow(row) : row }

    // Ziehen über Knotengrenzen (QTMUX-168): Ob ein Ziel erlaubt ist, sagt allein
    // `dropCheck(row, kind, id)` → {allowed, text}; losgelassen wird nur gemeldet.
    property var dropCheck: function(row, kind, nodeId) { return { allowed: false, text: "" } }
    property string dropKey: ""
    property bool dropAllowed: false
    property string dropText: ""
    property real dropY: 0          // Höhe des Zeigers in der Leiste
    function clearDrop() { dropKey = ""; dropAllowed = false; dropText = "" }
    // Was gerade gezogen wird (Kachel oder Gruppenkopf); Esc bricht es ab. Das Kürzel gilt nur so
    // lange, sonst gehört Esc dem Terminal.
    property Item dragItem: null
    function trackDragging(item, on) { if (on) dragItem = item; else if (dragItem === item) dragItem = null }
    function abortHeld(item) { if (item) item.abortDrag() }
    Shortcut {
        sequence: "Escape"
        enabled: sidebar.dragItem !== null
        onActivated: sidebar.abortHeld(sidebar.dragItem)
    }

    // --- Tastatur (Entwurf: Pfeile bewegen den Fokus, ←/→ klappt Köpfe, Enter öffnet, Menütaste) ---
    // Wo sie steht: „w:<Fenster>“, „g:<Gruppe>“, „f:<Familie>“, „p:<Projekt>“; leer = nirgends.
    property string navKey: ""
    // Anker für das nächste Menü, wenn die Tastatur es öffnet; mit der Maus null.
    property Item menuAnchor: null
    // Wo Enter oder Leertaste gedrückt wurde; ausgelöst wird beim Loslassen (wie in bars/BarStation.qml). Sonst bekäme die
    // Sitzung, die dabei aufgeht, die Wiederholungen einer gehaltenen Taste als Eingabe.
    property string navHeld: ""
    function navActs(key) { return key === Qt.Key_Return || key === Qt.Key_Enter || key === Qt.Key_Space }
    function navPlain(modifiers) { return (modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier)) === 0 }
    signal navigationLeft()
    signal stationRequested(bool forward)   // Tab: weiter zur Nachbarleiste

    function navKeyOf(s) { return (s.kind === "window" ? "w:" : s.kind === "group" ? "g:" : s.kind === "family" ? "f:" : s.kind === "button" ? "b:" : "p:") + s.id }
    // Haltepunkte in sichtbarer Reihenfolge. Gruppenköpfe gibt es in der schmalen Leiste nicht.
    function navStops() {
        const all = orderModel ? orderModel.stops() : []
        return all.filter(s => s.kind === "group" ? !compact : !(s.kind === "window" && s.group && isGroupCollapsed(s.group)))
                  .concat([{ kind: "button", id: "new", row: -1 }], compact ? [] : [{ kind: "button", id: "type", row: -1 }])
    }
    // Wahr = betreten.
    function enterNavigation() {
        const stops = navStops()
        const cur = stops.find(s => s.kind === "window" && s.row === sessionList.currentIndex) || stops[0]
        navigator.forceActiveFocus()
        navTo(cur)
        return true
    }
    function navTo(stop) {
        navHeld = ""
        navKey = navKeyOf(stop)
        if (stop.row >= 0) sessionList.positionViewAtIndex(stop.row, ListView.Contain)
        else sessionList.positionViewAtEnd()
    }
    function navToggle(s) {
        if (s.kind === "group") groupToggleRequested(s.id)
        else orderModel.toggleCollapsed(s.kind, s.id)
    }
    function navItem(s) {
        if (s.kind === "window") return sessionList.itemAtIndex(s.row)
        const kids = sessionList.contentItem.children
        for (let i = 0; i < kids.length; ++i) {
            const r = kids[i].isSectionHead === true ? kids[i].rowOf(navKeyOf(s)) : null
            if (r) return r
        }
        return null
    }
    function navMenu(s) {
        menuAnchor = navItem(s)
        if (s.kind === "window") { if (menuAnchor) windowContextMenuRequested(menuAnchor) }
        else if (s.kind === "group") groupMenuRequested(s.id)
        else nodeMenuRequested(s.kind, s.id)
        menuAnchor = null
    }
    // Wahr = verbraucht. Klappt der Knoten unter dem Fokus zu oder verschwindet, geht es am
    // nächsten Haltepunkt weiter.
    function navPress(key, modifiers, repeated) {
        if (navActs(key)) {
            if (!navPlain(modifiers)) navHeld = ""
            else if (!repeated) navHeld = navKey
            return true
        }
        const stops = navStops()
        let i = stops.findIndex(s => navKeyOf(s) === navKey)
        if (i < 0) i = 0
        const s = stops[i]
        if (key === Qt.Key_Tab || key === Qt.Key_Backtab) {
            stationRequested(key === Qt.Key_Tab && !(modifiers & Qt.ShiftModifier))
            return true
        }
        if (s.kind === "button") {
            switch (key) {
            case Qt.Key_Left: navTo(stops.find(o => o.kind === "button")); return true
            case Qt.Key_Right: navTo(stops[stops.length - 1]); return true
            case Qt.Key_Menu: return true
            }
        }
        const head = s.kind !== "window" && s.kind !== "button"
        const closed = s.kind === "group" ? isGroupCollapsed(s.id) : s.collapsed
        switch (key) {
        case Qt.Key_Up: navTo(stops[Math.max(0, i - 1)]); return true
        case Qt.Key_Down: navTo(stops[Math.min(stops.length - 1, i + 1)]); return true
        case Qt.Key_Home: navTo(stops[0]); return true
        case Qt.Key_End: {      // die letzte Zeile der Liste; die Knöpfe darunter erreicht ↓
            const rows = stops.filter(o => o.kind !== "button")
            navTo(rows.length > 0 ? rows[rows.length - 1] : stops[0])
            return true
        }
        case Qt.Key_Left:
            // Offener Kopf: zuklappen. Sonst zum Kopf darüber (Kachel → Projekt → Familie).
            if (head && !closed) { navToggle(s); return true }
            for (let k = i - 1; k >= 0; --k) {
                const up = stops[k]
                if (up.kind === "window") continue
                if (s.kind === "window" ? (up.kind === "group" ? up.id === s.group : !s.group)
                                        : up.kind === "family" && up.id === s.familyId) { navTo(up); break }
            }
            return true
        case Qt.Key_Right:
            if (head && closed) navToggle(s)
            else if (head) navTo(stops[Math.min(stops.length - 1, i + 1)])
            return true
        case Qt.Key_Menu: navMenu(s); return true
        case Qt.Key_F10:
            if (!(modifiers & Qt.ShiftModifier)) return false
            if (s.kind !== "button") navMenu(s)
            return true
        case Qt.Key_Escape: navigationLeft(); return true
        }
        return false
    }
    function navRelease(key, modifiers, repeated) {
        if (!navActs(key)) return false
        if (repeated) return true
        const held = navHeld
        navHeld = ""
        const s = held.length > 0 && held === navKey && navPlain(modifiers) ? navStops().find(o => navKeyOf(o) === held) : undefined
        if (!s) return true
        if (s.kind === "window") windowActivated(sourceRow(s.row))
        else if (s.kind !== "button") navToggle(s)
        else if (s.id === "new") newSessionRequested()
        else typeMenuRequested(caretBtn)
        return true
    }
    component NavFrame: Rectangle {
        property bool shown: false
        objectName: "navButtonFrame"
        visible: shown
        anchors.fill: parent
        radius: 8
        color: "transparent"
        border.width: 2
        border.color: Theme.accent
    }
    Item {
        id: navigator
        objectName: "sidebarNavigator"
        Accessible.role: Accessible.List
        Accessible.name: qsTr("Seitenleiste")
        Keys.onPressed: (e) => { e.accepted = sidebar.navPress(e.key, e.modifiers, e.isAutoRepeat) }
        onActiveFocusChanged: sidebar.navHeld = ""      // auch hinter einem anderen Fenster vergessen
        Keys.onReleased: (e) => { e.accepted = sidebar.navRelease(e.key, e.modifiers, e.isAutoRepeat) }
        // Ein Menü nimmt den Fokus und gibt ihn beim Schließen zurück: Dann geht es an derselben
        // Zeile weiter. `focus`, nicht `activeFocus`, damit es auch im inaktiven Fenster stimmt.
        property string lastKey: ""
        onFocusChanged: {
            if (!focus) lastKey = sidebar.navKey
            sidebar.navKey = focus ? lastKey : ""
        }
    }

    function keyOfPlace(p) {
        if (!p || p.inHierarchy !== true) return ""
        return (p.nodeKind === "family" ? "f:" : "p:") + p.nodeId
    }
    // Knoten an einer Höhe der Liste: „f:<id>“, „p:<id>“, „none“ (ohne Projekt), "" (Lücke).
    function nodeKeyAt(cy, exclude) {
        const kids = sessionList.contentItem.children
        for (let i = 0; i < kids.length; ++i) {
            const k = kids[i]
            if (!k.visible || cy < k.y || cy >= k.y + k.height) continue
            if (k.isSectionHead === true) return k.node ? k.keyAt(cy - k.y) : "none"
        }
        for (let r = 0; r < sessionList.count; ++r) {
            if (r === exclude) continue
            const it = sessionList.itemAtIndex(r)
            if (!it || it.height <= 0 || cy < it.y || cy >= it.y + it.height) continue
            const p = orderModel.place(r)
            return p.inHierarchy === true ? keyOfPlace(p) : "none"
        }
        return ""
    }
    // Liegt die gezogene Kachel über einem ANDEREN Knoten, trägt das Ziel das Urteil.
    function trackDrop(row, cy) {
        if (!hasNodes) return
        dropY = sidebar.mapFromItem(sessionList.contentItem, 0, cy).y
        const own = keyOfPlace(orderModel.place(row)) || "none"
        const key = nodeKeyAt(cy, row)
        if (key === "" || key === own) { clearDrop(); return }
        if (key === dropKey) return
        const r = dropCheck(sourceRow(row), key === "none" ? "none" : key[0] === "f" ? "family" : "project",
                            key === "none" ? "" : key.substring(2))
        dropKey = key
        dropAllowed = r.allowed === true
        dropText = r.text || ""
    }
    property bool compact: false
    // Das gerade aus der Leiste offene Menü, wem es auch gehört (dasselbe Menü öffnet auch die Kopfleiste). Klappt sie, zeigte es auf eine Stelle, die es nicht
    // mehr gibt; Main.qml schließt es dann (foldSidebar).
    property var openMenu: null
    function closeOpenMenu() { if (openMenu && openMenu.visible) openMenu.close(); openMenu = null }
    Connections { target: sidebar.openMenu; function onClosed() { sidebar.openMenu = null } }
    readonly property bool narrow: !compact && targetWidth < 210     // Zielbreite, sonst flackerte es beim Ausklappen
    property bool autoCollapsed: false  // von selbst eingeklappt, kommt im breiten Fenster zurück (QTMUX-204)
    property bool sudden: false         // die Breite springt, ohne Animation
    property real targetWidth: 240
    property int sessionsRevision: 0
    property int windowsRevision: 0
    property int groupsRevision: 0
    property string monoFamily: ""
    property string newTypeLabel: ""
    property string toggleShortcutText: ""
    // Auskünfte aus Main.qml als Funktionen (dort liegen Zustand und Modell).
    property var describeWindow: function(w) { return ({}) }
    property var isGroupCollapsed: function(name) { return false }
    property var groupSize: function(name) { return 0 }
    property var stateText: function(sid) { return "" }
    property var restorePrediction: function(sid) { return 0 }
    property var restoreReason: function(prediction) { return "" }
    // Hinweis „Projekt erkannt“ (QTMUX-167, Tranche 6): Name des ersten Vorschlags, leer = kein
    // Hinweis. Ohne Vorschlag nimmt er keinen Platz ein (die Leiste bleibt pixelgleich).
    property string proposalName: ""
    property bool proposalJoins: false   // passt zu einem Projekt, das es schon gibt

    // --- Handlungen (Main.qml entscheidet) -------------------------------------------------
    signal toggleRequested()
    signal newSessionRequested()
    signal typeMenuRequested(Item anchor)
    signal groupToggleRequested(string name)
    signal groupMenuRequested(string name)
    signal groupMoveRequested(string name, int row)
    signal windowActivated(int row)
    signal windowCloseRequested(int row)
    signal windowMoveRequested(int from, int to)
    signal windowContextMenuRequested(var tile)
    signal queueViewRequested(int sessionId)
    signal proposalViewRequested()
    signal proposalDismissRequested()
    signal nodeMenuRequested(string kind, string nodeId)
    // Über einem anderen Knoten losgelassen (`kind` project | family | none). Nur gemeldet, wenn
    // das Ziel erlaubt ist; sonst `nodeDropRefused` mit dem Grund, und nichts ändert sich.
    signal nodeDropRequested(int row, string kind, string nodeId)
    signal nodeDropRefused(string reason)

    // Gleiche Adresse wie window.icon in Main.qml. Der Wächter test_icons erfasst Aufrufe
    // von icon und iconSrc; darum dieser Name und kein anderer.
    function iconSrc(name) { return "qrc:/icons/" + name + ".svg" }

    readonly property var waitingOf: sessionsRevision >= 0 && orderRevision >= 0 ? function(kind, id) { return sidebar.orderModel.waiting(kind, id) } : null

    // Zeile, deren Kachel dem übergebenen y-Mittelpunkt am nächsten liegt
    // (`exclude` = die gerade gezogene). Ignoriert eingeklappte Kacheln (Höhe 0).
    function rowNearestTo(cy, exclude) {
        let best = -1, bestD = Number.MAX_VALUE
        for (let i = 0; i < sessionList.count; ++i) {
            if (i === exclude) continue
            const it = sessionList.itemAtIndex(i)
            if (!it || it.height <= 0) continue
            const d = Math.abs(it.y + it.height / 2 - cy)
            if (d < bestD) { bestD = d; best = i }
        }
        return best
    }

    // Farbe deterministisch aus dem Namen ableiten: gleiche Gruppe = gleiche Farbe,
    // über Neustarts hinweg und ohne dass irgendwo eine Zuordnung gepflegt werden muss.
    function groupColor(name) {
        let h = 0
        for (let i = 0; i < name.length; ++i) h = (h * 31 + name.charCodeAt(i)) % 360
        return Qt.hsla(h / 360, 0.55, Theme.dark ? 0.62 : 0.45, 1.0)
    }

    // Weicher Übergang zwischen Icon-Breite und Liste; bei „Bewegung reduzieren"
    // sofort (dieselbe Linie wie die Sidebar-Pulse, QTMUX-47).
    // 🔑 Das `Behavior` MUSS auf einer eigenen Property sitzen: auf einer
    // *attached property* (`Layout.preferredWidth`) ist es nicht erlaubt und
    // macht die Datei unparsebar (die Arbeitsanweisung schlug genau das vor).
    property real animWidth: sidebar.targetWidth
    Behavior on animWidth {
        enabled: !App.reduceMotion && !sidebar.sudden
        NumberAnimation { duration: 120; easing.type: Easing.OutCubic }
    }
    Layout.preferredWidth: animWidth
    Layout.fillHeight: true
    color: Theme.bgSidebar
    clip: true      // beim Einklappen darf nichts über die Kante hinausragen

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: sidebar.compact ? 6 : 12
        spacing: 8

        RowLayout {
            Layout.fillWidth: true
            Layout.bottomMargin: 8
            spacing: 6
            Text {
                textFormat: Text.PlainText
                // Eingeklappt weicht der Schriftzug dem Chevron: In der 52-px-Leiste
                // ist nur EIN Element sinnvoll unterzubringen, und das muss die
                // Bedienung sein, nicht die Marke.
                text: "QTmux"
                visible: !sidebar.compact
                color: Theme.textBright
                font.pixelSize: 18
                font.bold: true
                Layout.fillWidth: true
            }
            // Chevron: klappt ein UND aus. Die Spitze zeigt, was der Klick TUT —
            // nach links = einklappen, nach rechts = ausklappen.
            // 🔑 Eingeklappt war er früher ausgeblendet („kein Platz, Splitter/Kürzel/
            //    Menü bleiben als Wege"). Das trug nicht: Ohne sichtbaren Knopf findet
            //    man den Rückweg nicht — Kürzel und Menü muss man erst kennen, und der
            //    Splitter ist eine unbeschriftete Kante. Deshalb ist er jetzt immer da
            //    und der Schriftzug weicht.
            // 🔑 Zwei Fehler steckten hier, beide erst am Bild aufgefallen:
            //   (1) `rotation: -90` dreht die Spitze nach RECHTS. Positive Rotation
            //       ist im Bildschirm-Koordinatensystem (y nach unten) im
            //       Uhrzeigersinn — „unten" wird also erst bei +90 zu „links".
            //   (2) Das Tinting lief über `layer.effect` OHNE `brightness: 1.0` und
            //       ließ das schwarze SVG im Dunkel-Design dunkel: colorize wichtet
            //       mit der Quell-Luminanz (bei Schwarz ≈ 0). Deshalb die explizite
            //       Form mit versteckter Quelle — dieselbe wie in der Befehlspalette.
            Rectangle {
                Layout.preferredWidth: 22
                Layout.preferredHeight: 22
                // Eingeklappt ist er das einzige Element der Zeile und gehört mittig.
                Layout.alignment: Qt.AlignVCenter | Qt.AlignHCenter
                radius: 11
                color: chevHover.hovered ? Theme.sidebarHover : "transparent"
                Item {
                    anchors.centerIn: parent
                    width: 14; height: 14
                    rotation: sidebar.compact ? -90 : 90
                    Image {
                        id: chevIcon
                        anchors.fill: parent
                        source: sidebar.iconSrc("caret-down")
                        sourceSize.width: 14; sourceSize.height: 14
                        visible: false
                    }
                    MultiEffect {
                        anchors.fill: parent
                        source: chevIcon
                        brightness: 1.0
                        colorization: 1.0
                        colorizationColor: chevHover.hovered ? Theme.textBright : Theme.textDim
                    }
                }
                HoverHandler { id: chevHover }
                TapHandler { onTapped: sidebar.toggleRequested() }
                AppToolTip {
                    visible: chevHover.hovered
                    text: (sidebar.autoCollapsed ? qsTr("Seitenleiste ausklappen (%1). Im breiten Fenster klappt sie von selbst wieder auf.")
                                                   : sidebar.compact ? qsTr("Seitenleiste ausklappen (%1)")
                                                   : qsTr("Seitenleiste einklappen (%1)"))
                          .arg(sidebar.toggleShortcutText)
                }
            }
        }

        // Eingeklappt (52 px) ist kein Platz für den Satz: dann ein Knopf an derselben Stelle.
        ProjectHint {
            objectName: "projectHint"
            visible: sidebar.proposalName.length > 0
            compact: sidebar.compact
            Layout.bottomMargin: -2     // 6 px bis zur Liste wie im Entwurf (Abstand der Spalte 8)
            name: sidebar.proposalName
            joins: sidebar.proposalJoins
            onViewRequested: sidebar.proposalViewRequested()
            onDismissRequested: sidebar.proposalDismissRequested()
            onMenuOpened: (menu) => sidebar.openMenu = menu
        }

        ListView {
            id: sessionList
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 4
            // Sidebar = Windows (Tabs, QTMUX-83). Jede Kachel ist ein Window mit
            // eigenem Split-Layout; Klick aktiviert das Window. Gruppen (Window-
            // Gruppen, Stufe 5) über ListView-Sections — das Model hält sie als
            // zusammenhängende Blöcke.
            model: sidebar.orderModel ? sidebar.orderModel : sidebar.windowModel
            currentIndex: sidebar.orderModel && sidebar.orderRevision >= 0 ? sidebar.orderModel.rowForSource(sidebar.activeRow)
                                             : sidebar.activeRow

            // Ein Abschnitt trägt entweder eine Gruppe oder einen Platz in der Hierarchie; ohne Aufbau
            // immer die Gruppe, genau der Kopf von heute.
            // 🔴 Den Bauplan nie im Betrieb wechseln (etwa an `structured` binden): Stehen schon Köpfe da,
            // stürzt Qt dabei ab (Qt 6.10.3), hier also, sobald neben einer Gruppe die erste
            // Sitzung in ein Projekt kam.
            section.property: sidebar.orderModel ? "section" : "group"
            section.criteria: ViewSection.FullString
            section.delegate: sidebar.orderModel ? structuredSection : groupSection

            Component {
                id: structuredSection
                Item {
                    id: sec
                    required property string section
                    readonly property var heads: sidebar.structured && sidebar.orderRevision >= 0 ? sidebar.orderModel.heads(sec.section) : []
                    readonly property bool node: heads.length > 0
                    readonly property bool isSectionHead: true
                    function keyAt(y) { return nodeHead.keyAt(y) }
                    function rowOf(key) { return node ? nodeHead.rowOf(key) : key === "g:" + section ? plainHead : null }
                    width: sessionList.width
                    height: node ? nodeHead.height : plainHead.height
                    z: plainHead.z
                    SidebarNodeHeads {
                        id: nodeHead
                        width: parent.width
                        heads: sec.heads
                        compact: sidebar.compact
                        narrow: sidebar.narrow
                        dropKey: sidebar.dropKey
                        dropAllowed: sidebar.dropAllowed
                        navKey: sidebar.navKey
                        waitingOf: sidebar.waitingOf
                        onToggleRequested: (kind, id) => sidebar.orderModel.toggleCollapsed(kind, id)
                        onMenuRequested: (kind, id) => sidebar.nodeMenuRequested(kind, id)
                    }
                    SidebarGroupHeader {
                        id: plainHead
                        section: sec.node ? "" : sec.section
                        named: sidebar.hasNodes     // neben Projekten sagt die Gruppe, was sie ist
                        width: parent.width
                        compact: sidebar.compact
                        collapsed: sidebar.isGroupCollapsed(plainHead.section)
                        groupColor: sidebar.groupColor(plainHead.section)
                        navFocus: section.length > 0 && sidebar.navKey === "g:" + section
                        onDraggingChanged: sidebar.trackDragging(plainHead, dragging)
                        groupCount: sidebar.structured ? (sidebar.orderRevision >= 0 ? sidebar.orderModel.groupSize(plainHead.section) : 0)
                                                       : sidebar.groupsRevision >= 0 ? sidebar.groupSize(plainHead.section) : 0
                        onToggleRequested: sidebar.groupToggleRequested(plainHead.section)
                        onMenuRequested: sidebar.groupMenuRequested(plainHead.section)
                        onDropRequested: (centerY) => {
                            const target = sidebar.rowNearestTo(sec.y + centerY, -1)
                            // Eine Gruppe steht nur unter den Fenstern ohne Projekt.
                            if (target >= 0 && !sidebar.orderModel.place(target).inHierarchy)
                                sidebar.groupMoveRequested(plainHead.section, sidebar.sourceRow(target))
                            sessionList.forceLayout()
                        }
                    }
                }
            }
            Component {
            id: groupSection
            SidebarGroupHeader {
                id: groupHeader
                width: sessionList.width
                compact: sidebar.compact
                collapsed: sidebar.isGroupCollapsed(groupHeader.section)
                groupColor: sidebar.groupColor(groupHeader.section)
                navFocus: section.length > 0 && sidebar.navKey === "g:" + section
                readonly property bool isSectionHead: true
                readonly property bool node: false
                function rowOf(key) { return key === "g:" + section ? groupHeader : null }
                onDraggingChanged: sidebar.trackDragging(groupHeader, dragging)
                groupCount: sidebar.groupsRevision >= 0 ? sidebar.groupSize(groupHeader.section) : 0
                onToggleRequested: sidebar.groupToggleRequested(groupHeader.section)
                onMenuRequested: sidebar.groupMenuRequested(groupHeader.section)
                onDropRequested: (centerY) => {
                    const target = sidebar.rowNearestTo(centerY, -1)
                    if (target >= 0) sidebar.groupMoveRequested(groupHeader.section, sidebar.sourceRow(target))
                    sessionList.forceLayout()
                }
            }
            }

            // Knoten ohne Fenster hinter der letzten Kachel. Ohne sie ist der Fuß 0 hoch.
            footer: SidebarNodeHeads {
                readonly property bool isSectionHead: true
                readonly property bool node: true
                width: sessionList.width
                topPadding: heads.length > 0 ? sessionList.spacing : 0
                heads: sidebar.hasNodes && sidebar.orderRevision >= 0 ? sidebar.orderModel.trailingHeads() : []
                compact: sidebar.compact
                narrow: sidebar.narrow
                dropKey: sidebar.dropKey
                dropAllowed: sidebar.dropAllowed
                navKey: sidebar.navKey
                waitingOf: sidebar.waitingOf
                onToggleRequested: (kind, id) => sidebar.orderModel.toggleCollapsed(kind, id)
                onMenuRequested: (kind, id) => sidebar.nodeMenuRequested(kind, id)
            }

            delegate: SidebarTile {
                id: tile
                navFocus: sidebar.navKey === "w:" + tile.windowId
                info: sidebar.sessionsRevision >= 0 && sidebar.windowsRevision >= 0
                      && (!sidebar.structured || sidebar.orderRevision >= 0) ? sidebar.describeWindow(tile.windowObject) : ({})
                activeRow: sessionList.currentIndex
                place: sidebar.orderModel && sidebar.orderRevision >= 0 ? sidebar.orderModel.place(tile.index) : ({})
                groupCollapsed: sidebar.isGroupCollapsed(tile.group)
                compact: sidebar.compact
                barWidth: sidebar.targetWidth
                groupColor: sidebar.groupColor(tile.group)
                monoFamily: sidebar.monoFamily
                stateText: function(sid) { return sidebar.stateText(sid) }
                restorePrediction: function(sid) { return sidebar.restorePrediction(sid) }
                restoreReason: function(p) { return sidebar.restoreReason(p) }
                onActivateRequested: sidebar.windowActivated(sidebar.sourceRow(tile.index))
                // Rechtsklick: Window-Kontextmenü; Main.qml füllt und öffnet es.
                onContextMenuRequested: sidebar.windowContextMenuRequested(tile)
                dropTarget: sidebar.dropKey.length > 0 && sidebar.keyOfPlace(tile.place) === sidebar.dropKey
                dropAllowed: sidebar.dropAllowed
                onDragMoved: (pointerY) => sidebar.trackDrop(tile.index, pointerY)
                onDraggingChanged: sidebar.trackDragging(tile, dragging)
                onDragCanceled: sidebar.clearDrop()
                // Schließt das Fenster, während man seine Kachel zieht, kommt weder Loslassen noch Abbruch.
                Component.onDestruction: if (sidebar.dragItem === tile) { sidebar.dragItem = null; sidebar.clearDrop() }
                onDropRequested: (centerY) => {
                    const from = tile.index
                    if (sidebar.dropKey.length > 0) {
                        const key = sidebar.dropKey, ok = sidebar.dropAllowed, why = sidebar.dropText
                        sidebar.clearDrop()
                        sessionList.forceLayout()
                        if (ok) sidebar.nodeDropRequested(sidebar.sourceRow(from),
                                    key === "none" ? "none" : key[0] === "f" ? "family" : "project",
                                    key === "none" ? "" : key.substring(2))
                        else sidebar.nodeDropRefused(why)
                        return
                    }
                    const ni = sidebar.rowNearestTo(centerY, from)
                    if (ni >= 0 && ni !== from) {
                        const a = tile.place.inHierarchy === true
                        const b = sidebar.orderModel ? sidebar.orderModel.place(ni).inHierarchy === true : false
                        // Im Projekt merkt sich die Leiste die Reihenfolge; WindowModel bleibt.
                        // Über die Grenze zwischen Projekt und „ohne Projekt“ bewegt das nichts.
                        if (a && b) sidebar.orderModel.moveInNode(from, ni)
                        else if (!a && !b) sidebar.windowMoveRequested(sidebar.sourceRow(from), sidebar.sourceRow(ni))
                    }
                    sessionList.forceLayout()
                }
                onCloseRequested: sidebar.windowCloseRequested(sidebar.sourceRow(tile.index))
                onQueueViewRequested: (sid) => sidebar.queueViewRequested(sid)
            }
        }

        // Split-Button: "+ <Typ>" öffnet den gewählten Typ; Caret "▾" wählt den Typ.
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: false
            Layout.preferredHeight: 40
            Layout.maximumHeight: 40
            spacing: 1

            Button {
                id: newBtn
                focusPolicy: Qt.NoFocus     // ein Klick nimmt dem Terminal die Tastatur nicht (Windows, Linux)
                Layout.fillWidth: true
                Layout.fillHeight: true
                // Eingeklappt bleibt nur das „+" (Design 2a): gleiche Aktion,
                // nur ohne Beschriftung — der Typ wird dann über die Toolbar
                // oder die Palette gewählt.
                text: sidebar.compact ? "" : sidebar.newTypeLabel
                icon.source: sidebar.iconSrc("plus")
                icon.color: Theme.textBright
                icon.width: 15; icon.height: 15
                display: sidebar.compact ? AbstractButton.IconOnly
                                                 : AbstractButton.TextBesideIcon
                spacing: 6
                palette.buttonText: Theme.textBright
                font.pixelSize: 13
                onClicked: sidebar.newSessionRequested()
                Accessible.name: sidebar.newTypeLabel
                NavFrame { shown: sidebar.navKey === "b:new" }
                background: Rectangle {
                    // links abgerundet, rechts eckig (verschmilzt mit dem Caret).
                    radius: 8
                    color: newBtn.down ? Theme.sidebarSelected
                         : newBtn.hovered ? Theme.sidebarHover : Theme.bgElevated
                    border.color: Theme.border
                    border.width: 1
                    Rectangle {
                        anchors.right: parent.right
                        width: parent.radius; height: parent.height
                        color: parent.color
                        border.color: parent.border.color
                        border.width: parent.border.width
                    }
                }
            }

            Button {
                id: caretBtn
                objectName: "sidebarTypeButton"
                focusPolicy: Qt.NoFocus
                visible: !sidebar.compact   // kein Platz auf 52 px
                Layout.preferredWidth: 32
                Layout.fillHeight: true
                display: AbstractButton.IconOnly
                icon.source: sidebar.iconSrc("caret-down")
                icon.color: Theme.textBright
                icon.width: 14; icon.height: 14
                onClicked: sidebar.typeMenuRequested(caretBtn)
                Accessible.name: qsTr("Session-Typ wählen")
                NavFrame { shown: sidebar.navKey === "b:type" }
                background: Rectangle {
                    // rechts abgerundet, links eckig.
                    radius: 8
                    color: caretBtn.down ? Theme.sidebarSelected
                         : caretBtn.hovered ? Theme.sidebarHover : Theme.bgElevated
                    border.color: Theme.border
                    border.width: 1
                    Rectangle {
                        anchors.left: parent.left
                        width: parent.radius; height: parent.height
                        color: parent.color
                        border.color: parent.border.color
                        border.width: parent.border.width
                    }
                }
            }
        }
    }

    readonly property string dropVerdict: dropText.length > 0 ? (dropAllowed ? "✓ " : "✕ ") + dropText : ""
    // In der schmalen Leiste hat das Band keinen Platz; derselbe Satz steht rechts daneben.
    AppToolTip {
        objectName: "compactDropHint"
        visible: sidebar.compact && sidebar.dropVerdict.length > 0
        delay: 0
        closePolicy: Popup.NoAutoClose
        textFormat: Text.PlainText
        x: sidebar.width + 8
        y: Math.max(0, Math.min(sidebar.height - height, sidebar.dropY - height / 2))
        text: sidebar.dropVerdict
    }
    // Zeiger über einem anderen Knoten. Eine eigene Fläche über der Leiste: Unter dem Zeiger liegt
    // sonst mal die gezogene Kachel, mal das Ziel.
    MouseArea {
        objectName: "dropCursor"
        anchors.fill: parent
        z: 20
        visible: sidebar.dropKey.length > 0
        acceptedButtons: Qt.NoButton
        cursorShape: sidebar.dropAllowed ? Qt.DragMoveCursor : Qt.ForbiddenCursor
    }

    // Was beim Loslassen passiert bzw. warum es nicht geht. An fester Stelle über dem unteren
    // Rand der Liste, damit sich beim Ziehen nichts verschiebt.
    Rectangle {
        objectName: "nodeDropHint"
        visible: sidebar.dropText.length > 0 && !sidebar.compact
        z: 10
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.leftMargin: 12
        anchors.rightMargin: 12
        anchors.bottomMargin: 60       // über der Knopfzeile (40 + Rand 12 + Abstand 8)
        height: dropHintText.implicitHeight + 16
        radius: 8
        color: Theme.bgElevated
        border.color: sidebar.dropAllowed ? Theme.accent : Theme.danger
        Text {
            id: dropHintText
            objectName: "nodeDropText"
            anchors.fill: parent
            anchors.margins: 8
            text: sidebar.dropVerdict
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            color: sidebar.dropAllowed ? Theme.textBright : Theme.danger
            font.pixelSize: 12
        }
    }
}
