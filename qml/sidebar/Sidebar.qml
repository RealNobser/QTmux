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

    // Gleiche Adresse wie window.icon in Main.qml. Der Wächter test_icons erfasst Aufrufe
    // von icon und iconSrc; darum dieser Name und kein anderer.
    function iconSrc(name) { return "qrc:/icons/" + name + ".svg" }

    // Zeile, deren Kachel dem übergebenen y-Mittelpunkt am nächsten liegt
    // (`exclude` = die gerade gezogene). Ignoriert eingeklappte Kacheln (Höhe 0).
    function rowNearestTo(cy, exclude) {
        let best = -1, bestD = Number.MAX_VALUE
        for (let i = 0; i < sidebar.windowModel.count; ++i) {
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
            model: sidebar.windowModel
            currentIndex: sidebar.activeRow

            section.property: "group"
            section.criteria: ViewSection.FullString
            section.delegate: SidebarGroupHeader {
                id: groupHeader
                width: sessionList.width
                compact: sidebar.compact
                collapsed: sidebar.isGroupCollapsed(groupHeader.section)
                groupColor: sidebar.groupColor(groupHeader.section)
                groupCount: (sidebar.groupsRevision, sidebar.groupSize(groupHeader.section))
                onToggleRequested: sidebar.groupToggleRequested(groupHeader.section)
                onMenuRequested: sidebar.groupMenuRequested(groupHeader.section)
                onDropRequested: (centerY) => {
                    const target = sidebar.rowNearestTo(centerY, -1)
                    if (target >= 0) sidebar.groupMoveRequested(groupHeader.section, target)
                    sessionList.forceLayout()
                }
            }

            delegate: SidebarTile {
                id: tile
                info: (sidebar.sessionsRevision, sidebar.windowsRevision, sidebar.describeWindow(tile.windowObject))
                activeRow: sidebar.activeRow
                groupCollapsed: sidebar.isGroupCollapsed(tile.group)
                compact: sidebar.compact
                groupColor: sidebar.groupColor(tile.group)
                monoFamily: sidebar.monoFamily
                stateText: function(sid) { return sidebar.stateText(sid) }
                restorePrediction: function(sid) { return sidebar.restorePrediction(sid) }
                restoreReason: function(p) { return sidebar.restoreReason(p) }
                onActivateRequested: sidebar.windowActivated(tile.index)
                // Rechtsklick: Window-Kontextmenü; Main.qml füllt und öffnet es.
                onContextMenuRequested: sidebar.windowContextMenuRequested(tile)
                onDropRequested: (centerY) => {
                    const from = tile.index
                    const ni = sidebar.rowNearestTo(centerY, from)
                    if (ni >= 0 && ni !== from) sidebar.windowMoveRequested(from, ni)
                    sessionList.forceLayout()
                }
                onCloseRequested: sidebar.windowCloseRequested(tile.index)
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
}
