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
        if (!structured) return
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
        enabled: !App.reduceMotion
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
                    text: (sidebar.compact ? qsTr("Seitenleiste ausklappen (%1)")
                                                   : qsTr("Seitenleiste einklappen (%1)"))
                          .arg(sidebar.toggleShortcutText)
                }
            }
        }

        // Eingeklappt (52 px) ist kein Platz für den Satz; der Weg bleibt über Menü und Palette.
        ProjectHint {
            objectName: "projectHint"
            visible: !sidebar.compact && sidebar.proposalName.length > 0
            Layout.bottomMargin: -2     // 6 px bis zur Liste wie im Entwurf (Abstand der Spalte 8)
            name: sidebar.proposalName
            onViewRequested: sidebar.proposalViewRequested()
            onDismissRequested: sidebar.proposalDismissRequested()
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
            currentIndex: sidebar.orderModel ? (sidebar.orderRevision, sidebar.orderModel.rowForSource(sidebar.activeRow))
                                             : sidebar.activeRow

            // Ohne Aufbau genau der Kopf von heute; mit Aufbau trägt ein Abschnitt entweder
            // eine Gruppe oder einen Platz in der Hierarchie.
            section.property: sidebar.orderModel ? "section" : "group"
            section.criteria: ViewSection.FullString
            section.delegate: sidebar.structured ? structuredSection : groupSection

            Component {
                id: structuredSection
                Item {
                    id: sec
                    required property string section
                    readonly property var head: (sidebar.orderRevision, sidebar.orderModel ? sidebar.orderModel.header(sec.section) : ({}))
                    readonly property bool node: head.hierarchy === true
                    readonly property bool isSectionHead: true
                    function keyAt(y) { return nodeHead.keyAt(y) }
                    width: sessionList.width
                    height: node ? nodeHead.height : plainHead.height
                    z: plainHead.z
                    SidebarNodeHeader {
                        id: nodeHead
                        width: parent.width
                        visible: sec.node && height > 0
                        head: sec.node ? sec.head : ({})
                        compact: sidebar.compact
                        dropKey: sidebar.dropKey
                        dropAllowed: sidebar.dropAllowed
                        familyWait: sec.node && sec.head.firstOfFamily
                            ? (sidebar.sessionsRevision, sidebar.orderModel.waiting("family", sec.head.familyId)) : ({})
                        projectWait: sec.node && (sec.head.projectId || "").length > 0
                            ? (sidebar.sessionsRevision, sidebar.orderModel.waiting("project", sec.head.projectId)) : ({})
                        onToggleRequested: (kind, id) => sidebar.orderModel.toggleCollapsed(kind, id)
                        onMenuRequested: (kind, id) => sidebar.nodeMenuRequested(kind, id)
                    }
                    SidebarGroupHeader {
                        id: plainHead
                        section: sec.node ? "" : sec.section
                        width: parent.width
                        compact: sidebar.compact
                        collapsed: sidebar.isGroupCollapsed(plainHead.section)
                        groupColor: sidebar.groupColor(plainHead.section)
                        onDraggingChanged: sidebar.trackDragging(plainHead, dragging)
                        groupCount: (sidebar.orderRevision, sidebar.orderModel ? sidebar.orderModel.groupSize(plainHead.section) : 0)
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
                onDraggingChanged: sidebar.trackDragging(groupHeader, dragging)
                groupCount: (sidebar.groupsRevision, sidebar.groupSize(groupHeader.section))
                onToggleRequested: sidebar.groupToggleRequested(groupHeader.section)
                onMenuRequested: sidebar.groupMenuRequested(groupHeader.section)
                onDropRequested: (centerY) => {
                    const target = sidebar.rowNearestTo(centerY, -1)
                    if (target >= 0) sidebar.groupMoveRequested(groupHeader.section, sidebar.sourceRow(target))
                    sessionList.forceLayout()
                }
            }
            }

            delegate: SidebarTile {
                id: tile
                info: (sidebar.sessionsRevision, sidebar.windowsRevision, sidebar.structured ? sidebar.orderRevision : 0,
                       sidebar.describeWindow(tile.windowObject))
                activeRow: sessionList.currentIndex
                place: sidebar.orderModel ? (sidebar.orderRevision, sidebar.orderModel.place(tile.index)) : ({})
                groupCollapsed: sidebar.isGroupCollapsed(tile.group)
                compact: sidebar.compact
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
                visible: !sidebar.compact   // kein Platz auf 52 px
                Layout.preferredWidth: 32
                Layout.fillHeight: true
                display: AbstractButton.IconOnly
                icon.source: sidebar.iconSrc("caret-down")
                icon.color: Theme.textBright
                icon.width: 14; icon.height: 14
                onClicked: sidebar.typeMenuRequested(caretBtn)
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
