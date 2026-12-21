pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Effects
import QTmux

// Kachel der Seitenleiste = ein Window (QTMUX-83): Statusring, Titel, Pane-Zahl, Warteschlange,
// Session-Nummer, Branch und Verzeichnis, Schließen; eingeklappt (Design 2a) Icon, Nummer und
// Statuspunkt mit Hover-Flyout. Die Datei zeigt nur und meldet: Was angezeigt wird, kommt als
// `info` (describeWindow in Main.qml), was eine Handlung bewirkt, entscheidet Main.qml über die
// Signale (QTMUX-167, Stufe 2, Tranche 4).
Rectangle {
    id: tile
    required property int index
    required property int windowId
    required property string group
    required property var windowObject
    // --- Eingänge aus Main.qml -------------------------------------------------------------
    // Zeile des aktiven Windows (Auswahl), Gruppe eingeklappt, Seitenleiste eingeklappt.
    property int activeRow: -1
    property bool groupCollapsed: false
    property bool compact: false
    property color groupColor: Theme.textDim
    property string monoFamily: ""
    // Zeitabhängige Auskünfte fürs Flyout; werden je Takt neu gefragt (Funktionen aus Main.qml).
    property var stateText: function(sid) { return "" }
    property var restorePrediction: function(sid) { return 0 }
    property var restoreReason: function(prediction) { return "" }

    // --- Handlungen (Main.qml entscheidet) -------------------------------------------------
    signal activateRequested()
    signal contextMenuRequested()
    signal closeRequested()
    signal queueViewRequested(int sessionId)
    // Losgelassen nach dem Ziehen: y-Mittelpunkt der gezogenen Lage in Koordinaten der Liste.
    signal dropRequested(real centerY)

    // Gleiche Adresse wie window.icon in Main.qml. Der Wächter test_icons erfasst Aufrufe
    // von icon und iconSrc; darum dieser Name und kein anderer.
    function iconSrc(name) { return "qrc:/icons/" + name + ".svg" }

    readonly property var wobj: windowObject
    // Alle Anzeigewerte in einem Objekt; Main.qml bindet es an describeWindow(windowObject)
    // mit den Revision-Ankern (sessionsRevision/windowsRevision), die es live halten. Die
    // Vorgabe ist die Beschreibung ohne Window (gilt nur, solange niemand bindet).
    property var info: ({ title: "", dir: "", prettyDir: "", branch: "", detached: false,
                          queuedN: 0, queueNote: "", queueSid: -1, paneN: 0, runState: 0,
                          attention: false, controller: false, activeSid: -1, typingSid: -1,
                          icon: "terminal-window" })
    // Aggregierte Anzeige aus den Panes/Sessions — in QML berechnet;
    // die Revision-Anker (sessionsRevision/windowsRevision) halten die
    // Bindungen live (analog groupsRevision).
    readonly property string dispTitle: info.title
    // Arbeitsverzeichnis des aktiven Panes. `sessionsRevision` genügt als
    // Anker: SessionModel meldet die CWD-Änderung als dataChanged auf
    // WorkingDirRole (Poll alle 1500 ms), und der Handler erhöht die Revision.
    readonly property string dispDir: info.dir
    // QTMUX-58: Branch des aktiven Panes. Gleicher Anker wie dispDir —
    // SessionModel meldet die Aenderung als dataChanged auf GitBranchRole.
    readonly property string dispBranch: info.branch
    readonly property bool dispDetached: info.detached
    readonly property int queuedN: info.queuedN
    // „Von … — Nachricht wartet“: steht, solange ein Eintrag nur auf
    // den Menschen wartet (er hat getippt und nicht abgeschickt).
    readonly property string queueNote: info.queueNote
    readonly property int queueSid: info.queueSid
    readonly property int paneN: info.paneN
    readonly property int aggState: info.runState
    readonly property bool attention: info.attention
    readonly property bool controller: info.controller
    readonly property int activeSid: info.activeSid
    readonly property bool selected: tile.index === tile.activeRow
    // Eingeklappte Gruppen: Kachel verschwindet (Window läuft weiter).
    readonly property bool hidden: group.length > 0 && tile.groupCollapsed
    // Gruppierte Kacheln eingerückt (QTMUX-45-Muster): Zugehörigkeit an der
    // Form erkennbar; die Farbmarke sitzt in der Einzugsspalte.
    readonly property real groupIndent: group.length > 0 ? 12 : 0

    width: ListView.view.width
    visible: !hidden
    // Eingeklappt (Design 2a) eine kompaktere Zeile: 44 statt 52 px.
    height: hidden ? 0 : (tile.compact ? 44 : 52)
    color: "transparent"      // Kachel-Optik liegt im `card`

    z: dragH.active ? 2 : 0
    opacity: dragH.active ? 0.85 : 1.0
    scale: dragH.active ? 1.02 : 1.0
    // Optischer Versatz beim Ziehen. Bewusst eine Transform statt einer
    // Positionsänderung: die Layout-Position gehört dem ListView (s. dragH).
    property real dragDy: 0
    transform: Translate { y: tile.dragDy }

    HoverHandler { id: hover }
    TapHandler { onTapped: tile.activateRequested() }
    // Voller Titel + Verzeichnis + Session-ID (QTMUX-101): Die Kachel
    // elidiert lange Titel, und bei mehreren Agenten im selben Projekt
    // sind die Titel vorne identisch — ohne ToolTip ist nicht
    // unterscheidbar, welche Kachel welche ist.
    AppToolTip {
        // Eingeklappt übernimmt das Flyout (D3) — sonst stehen beide
        // übereinander (am Bild gesehen, 2026-07-30).
        visible: hover.hovered && !dragH.active && text.length > 0
                 && !tile.compact
        text: {
            const dir = tile.dispDir
            let t = tile.dispTitle
            if (tile.activeSid >= 0) t += "  #" + tile.activeSid
            // Bewusst kein qsTr-Plural: Der Zähler erscheint erst ab 2,
            // und die Pluralformen der Quellsprache bleiben beim
            // automatischen Finalisieren leer (numerusform ohne Inhalt).
            if (tile.paneN > 1) t += "  (" + qsTr("%1 Panes").arg(tile.paneN) + ")"
            if (dir.length > 0) t += "\n" + dir
            // Branch ungekürzt (QTMUX-58) — auf der Kachel ist er auf die
            // halbe Zeile gedeckelt, hier steht er vollständig.
            if (tile.dispBranch.length > 0)
                t += "\n" + (tile.dispDetached ? qsTr("Commit: %1") : qsTr("Branch: %1"))
                          .arg(tile.dispBranch)
            if (tile.queueNote.length > 0)
                t += "\n" + tile.queueNote + " — " + qsTr("Klick auf ⏱ zeigt den Text")
            return t
        }
    }
    // Rechtsklick: Window-Kontextmenü (umbenennen/Gruppe/schließen).
    TapHandler {
        acceptedButtons: Qt.RightButton
        onTapped: tile.contextMenuRequested()
    }
    // Drag-to-Reorder: vertikal ziehen, Zielzeile aus der Position bestimmen.
    DragHandler {
        id: dragH
        // ⚠️ `target` bleibt NULL — die Kachel wird optisch über eine
        // Translate-Transform versetzt (s. `transform` oben), nicht über
        // ihre Position. Ein ListView vergibt die `y` seiner Delegates
        // selbst und leitet daraus die Ausdehnung des Inhalts ab; wird
        // die LETZTE Kachel per `target` nach oben gezogen, schrumpft
        // diese Ausdehnung, Flickable korrigiert `contentY` ins Negative
        // und schiebt damit alle übrigen Kacheln nach unten. Die
        // Korrektur verschiebt die gezogene Kachel erneut gegenüber dem
        // Zeiger → nächste Korrektur: die Liste läuft weg, bis nichts
        // mehr im Bild ist. Gemessen: contentY 0 → −6 → −52 → −100 →
        // −163 → −213 …, und nur beim Ziehen der letzten Kachel.
        // Eine Transform ist rein visuell und lässt das Layout in Ruhe.
        target: null
        xAxis.enabled: false
        yAxis.enabled: true
        // Versatz auf den Inhaltsbereich der Liste begrenzen (QTMUX-102):
        // sonst lässt sich die Kachel beliebig weit hinausziehen (gemessen
        // −372 px bei 164 px Listenhöhe) und man sieht nicht mehr, was man
        // gerade zieht. Geklemmt wird der optische Versatz, nicht die Geste.
        onActiveTranslationChanged: {
            if (!active) return
            const minDy = -tile.y
            const maxDy = Math.max(minDy, tile.ListView.view.contentHeight - tile.height - tile.y)
            tile.dragDy = Math.max(minDy, Math.min(maxDy, activeTranslation.y))
        }
        onActiveChanged: {
            if (active) { tile.dragDy = 0; return }
            // Zielzeile aus der GEZOGENEN Lage (Layout-y + optischer Versatz); die Zeile
            // bestimmt und verschiebt Main.qml.
            const cy = tile.y + tile.dragDy + tile.height / 2
            tile.dragDy = 0
            tile.dropRequested(cy)
        }
    }

    // Kachelfläche (Auswahl/Hover) — respektiert den Einzug.
    Rectangle {
        id: card
        anchors.fill: parent
        anchors.leftMargin: tile.groupIndent
        radius: 8
        color: tile.selected ? Theme.sidebarSelected
             : hover.hovered ? Theme.sidebarHover : "transparent"
    }

    // Farbmarke der Gruppe (in der Einzugsspalte links vor der Kachel).
    Rectangle {
        visible: tile.group.length > 0
        width: 3; radius: 1.5
        color: tile.groupColor
        anchors.left: parent.left
        anchors.leftMargin: 4
        anchors.verticalCenter: parent.verticalCenter
        height: parent.height - 14
    }

    // Roter Tab: irgendein Pane dieses Windows ist MCP-Controller.
    Rectangle {
        visible: tile.controller
        width: 3; radius: 1.5
        color: Theme.danger
        anchors.left: parent.left
        anchors.leftMargin: tile.groupIndent
        anchors.verticalCenter: parent.verticalCenter
        height: parent.height - 14
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 10 + tile.groupIndent
        anchors.rightMargin: 10
        spacing: 10
        visible: !tile.compact

        // Aggregierter Status-Ring: Aufmerksamkeit (blau, pulsierend) hat
        // Vorrang, sonst der dringlichste Pane-Zustand
        // (0=Start 1=Läuft 2=WartetEingabe 3=Fehler 4=Zu).
        Rectangle {
            id: statusRing
            // In einem Layout ist die Größe fremdverwaltet: `width`/`height`
            // hier zu setzen ist laut Qt undefiniertes Verhalten (der Punkt
            // kann beim nächsten Neuaufbau auf 0 zusammenfallen). Die
            // implicit-Werte sind das, woraus das Layout die Größe ableitet.
            implicitWidth: 10; implicitHeight: 10; radius: 5
            color: tile.attention ? Theme.accent
                 : tile.aggState === 1 ? Theme.ok
                 : tile.aggState === 2 ? Theme.warn
                 : tile.aggState === 3 ? Theme.danger
                 : tile.aggState === 4 ? Theme.muted
                 : Theme.textDim
            SequentialAnimation on opacity {
                running: tile.attention && !App.reduceMotion
                loops: Animation.Infinite
                alwaysRunToEnd: true
                NumberAnimation { to: 0.3; duration: 600 }
                NumberAnimation { to: 1.0; duration: 600 }
                onStopped: statusRing.opacity = 1.0
            }
        }
        ColumnLayout {
            spacing: 1
            Layout.fillWidth: true
            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Text {
                    text: tile.dispTitle
                    color: Theme.textBright
                    font.pixelSize: 13
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                // Pane-Zahl (nur bei Splits) als kleines Badge.
                Text {
                    visible: tile.paneN > 1
                    text: "▦ " + tile.paneN
                    color: Theme.textDim
                    font.pixelSize: 10
                    Layout.alignment: Qt.AlignVCenter
                }
                // Stabile SESSION-ID des aktiven Panes (QTMUX-44): genau
                // die Nummer für send_text/read_screen. Bewusst NICHT die
                // Window-ID — die ist ein internes, stetig wachsendes
                // Adress-Token und wirkte als Kachel-Nummer wie ein
                // durchlaufender Zähler (QTMUX-87).
                // Warteschlange (QTMUX-90): Abzeichen mit der Anzahl
                // wartender Eingaben. Nur sichtbar, wenn wirklich etwas
                // ansteht — im Normalfall soll die Kachel ruhig bleiben.
                Rectangle {
                    visible: tile.queuedN > 0
                    Layout.alignment: Qt.AlignVCenter
                    implicitWidth: qLabel.implicitWidth + 8
                    implicitHeight: 14
                    radius: 7
                    color: Theme.accent
                    Text {
                        id: qLabel
                        anchors.centerIn: parent
                        text: "⏱ " + tile.queuedN
                        color: Theme.accentText
                        font.pixelSize: 9
                    }
                    // Klick zeigt, was wartet und von wem.
                    TapHandler { onTapped: tile.queueViewRequested(tile.queueSid) }
                }
                Text {
                    text: tile.activeSid >= 0 ? "#" + tile.activeSid : ""
                    color: Theme.textDim
                    font.pixelSize: 10
                    font.family: tile.monoFamily
                    Layout.alignment: Qt.AlignVCenter
                }
            }
            // Arbeitsverzeichnis als zweite Zeile: Der Titel kommt
            // ausschließlich aus dem OSC-Titel der Shell und sagt nichts
            // über den Ort — Claude Code schreibt dort das Gesprächsthema,
            // `cmd.exe` gar nichts. Für den direkten Blick braucht die
            // Kachel das Verzeichnis darum selbst.
            // ElideLeft, weil bei Pfaden das ENDE die Information trägt;
            // den vollen Pfad zeigt weiter der ToolTip (QTMUX-101).
            RowLayout {
                Layout.fillWidth: true
                spacing: 5
                // Git-Branch (QTMUX-58) VOR dem Verzeichnis: Laufen mehrere
                // Agenten im selben Repo, sind Titel und Pfad identisch und
                // der Branch ist das einzige Unterscheidungsmerkmal — er darf
                // also nicht als Erstes wegelidiert werden.
                // 🔑 Beide Texte brauchen elide UND eine Grenze; sonst quetscht
                // einer den anderen auf null (Lektion aus QTMUX-96/-121).
                // Wartet eine Nachricht auf den Menschen, steht das HIER statt
                // Branch und Verzeichnis: Die Kachel ist zwei Zeilen hoch,
                // und diese Auskunft ist die dringendere (beides zeigt der
                // ToolTip weiterhin).
                Text {
                    visible: tile.queueNote.length > 0
                    text: "✉ " + tile.queueNote
                    color: Theme.warn
                    font.pixelSize: 10
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                Text {
                    visible: tile.dispBranch.length > 0 && tile.queueNote.length === 0
                    text: (tile.dispDetached ? "➟ " : "⎇ ") + tile.dispBranch
                    color: Theme.textDim
                    font.pixelSize: 10
                    elide: Text.ElideRight
                    Layout.maximumWidth: parent.width * 0.5
                }
                Text {
                    visible: tile.dispDir.length > 0 && tile.queueNote.length === 0
                    text: tile.info.prettyDir
                    color: Theme.textDim
                    font.pixelSize: 10
                    elide: Text.ElideLeft
                    Layout.fillWidth: true
                }
            }
        }

        // Schließen-Button (×) — schließt das ganze Window (alle Panes).
        Rectangle {
            Layout.preferredWidth: 20
            Layout.preferredHeight: 20
            radius: 4
            visible: hover.hovered || tile.selected
            color: closeHover.hovered ? Theme.border : "transparent"
            Image {
                anchors.centerIn: parent
                source: tile.iconSrc("x")
                sourceSize.width: 12
                sourceSize.height: 12
                layer.enabled: true
                layer.effect: MultiEffect {
                    brightness: 1.0
                    colorization: 1.0
                    colorizationColor: Theme.textDim
                }
            }
            HoverHandler { id: closeHover }
            TapHandler { onTapped: tile.closeRequested() }
        }
    }

    // --- Eingeklappte Darstellung (52 px, Design 2a) --------------
    // Bewusst KEIN zweites Delegate, sondern ein zweiter Inhalt in
    // DERSELBEN Kachel: Drag-Reorder, Gruppen-Sections und die
    // Aufmerksamkeits-Animation bleiben damit an EINER Stelle. Ein
    // eigenes Delegate müsste die Rückkopplungs-Falle aus QTMUX-100
    // (kein ListView-Delegat als DragHandler.target) ein zweites Mal
    // richtig vermeiden — genau die Art Doppelführung, die hier schon
    // einmal auseinandergelaufen ist.
    Item {
        anchors.fill: parent
        visible: tile.compact

        Image {
            anchors.centerIn: parent
            anchors.verticalCenterOffset: -5
            source: tile.iconSrc(tile.info.icon)
            sourceSize.width: 18; sourceSize.height: 18
            layer.enabled: true
            layer.effect: MultiEffect {
                brightness: 1.0
                colorization: 1.0
                colorizationColor: tile.selected ? Theme.textBright : Theme.textDim
            }
        }
        // Session-Nummer darunter — ohne „#", dafür ist kein Platz.
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 3
            text: tile.activeSid >= 0 ? tile.activeSid : ""
            font.pixelSize: 9
            font.family: tile.monoFamily
            color: tile.selected ? Theme.textBright : Theme.textDim
        }
        // Statuspunkt oben rechts; Rand in Kachelfarbe, damit er auch
        // auf der ausgewählten Kachel abgesetzt bleibt.
        Rectangle {
            width: 8; height: 8; radius: 4
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.rightMargin: 2
            anchors.topMargin: 2
            color: tile.attention ? Theme.accent
                 : tile.aggState === 1 ? Theme.ok
                 : tile.aggState === 2 ? Theme.warn
                 : tile.aggState === 3 ? Theme.danger
                 : tile.aggState === 4 ? Theme.muted
                 : Theme.textDim
            border.width: 1.5
            border.color: tile.selected ? Theme.sidebarSelected : Theme.bgSidebar
            SequentialAnimation on opacity {
                running: tile.attention && !App.reduceMotion
                loops: Animation.Infinite
                alwaysRunToEnd: true
                NumberAnimation { to: 0.3; duration: 600 }
                NumberAnimation { to: 1.0; duration: 600 }
                onStopped: parent.opacity = 1.0
            }
        }
    }

    // Hover-Flyout (Design 2a, D3): ersetzt im eingeklappten Zustand
    // den ToolTip — auf 52 px ist sonst nicht erkennbar, welche Kachel
    // welche Session ist. 350 ms Verzögerung wie spezifiziert.
    Timer {
        id: flyTimer
        interval: 350
        onTriggered: if (hover.hovered && tile.compact) flyout.open()
    }
    Connections {
        target: hover
        function onHoveredChanged() {
            if (hover.hovered && tile.compact && !dragH.active)
                flyTimer.restart()
            else { flyTimer.stop(); flyout.close() }
        }
    }
    Popup {
        id: flyout
        x: tile.width + 8
        y: -6
        width: 250
        padding: 10
        closePolicy: Popup.NoAutoClose
        background: AppPopupBg {}
        // 🔑 Der Popup-INHALT entsteht mit der Kachel, nicht beim
        // Öffnen — und `Date.now()` ist keine reaktive Größe. Ohne
        // diesen Takt wurde die Dauer EINMAL beim App-Start gerechnet
        // und stand danach für immer auf „seit 0 s" (am Bild gesehen).
        property int tick: 0
        onOpened: tick++
        Timer {
            running: flyout.opened
            interval: 1000
            repeat: true
            onTriggered: flyout.tick++
        }
        contentItem: ColumnLayout {
            spacing: 4
            RowLayout {
                spacing: 6
                Rectangle {
                    // s. statusRing: im Layout zählen die implicit-Werte.
                    implicitWidth: 8; implicitHeight: 8; radius: 4
                    Layout.alignment: Qt.AlignVCenter
                    color: tile.attention ? Theme.accent
                         : tile.aggState === 1 ? Theme.ok
                         : tile.aggState === 2 ? Theme.warn
                         : tile.aggState === 3 ? Theme.danger
                         : tile.aggState === 4 ? Theme.muted
                         : Theme.textDim
                }
                Text {
                    text: tile.dispTitle
                    color: Theme.textBright
                    font.pixelSize: 13
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                Text {
                    text: tile.activeSid >= 0 ? "#" + tile.activeSid : ""
                    color: Theme.textDim
                    font.pixelSize: 10
                    font.family: tile.monoFamily
                }
            }
            Text {
                visible: text.length > 0
                text: tile.info.prettyDir
                color: Theme.textDim
                font.pixelSize: 11
                elide: Text.ElideLeft
                Layout.fillWidth: true
            }
            Text {
                visible: text.length > 0
                // Zustand steht als TEXT da, nicht nur als Punktfarbe
                // (D4: kein Informationsverlust allein über Farbe).
                // `flyout.tick` ist der Anker, der die Dauer weiterzählt.
                text: (flyout.tick, tile.stateText(tile.activeSid))
                color: Theme.textDim
                font.pixelSize: 11
                Layout.fillWidth: true
            }
            Text {
                visible: tile.paneN > 1
                text: qsTr("%1 Panes").arg(tile.paneN)
                color: Theme.textDim
                font.pixelSize: 11
            }
            Text {
                visible: tile.group.length > 0
                text: qsTr("Gruppe: %1").arg(tile.group)
                color: tile.groupColor
                font.pixelSize: 11
            }
            // QTMUX-166: Käme der Agent dieser Sitzung nach einem
            // Neustart mit genau seinem Gespräch zurück? `flyout.tick`
            // hält die Auskunft frisch, solange das Flyout offen ist.
            Text {
                readonly property int prediction:
                    (flyout.tick, flyout.opened ? tile.restorePrediction(tile.activeSid) : 0)
                visible: prediction !== 0 && prediction !== 7
                text: prediction === 1 ? qsTr("Exakt wiederherstellbar")
                                       : qsTr("Nicht exakt wiederherstellbar")
                color: prediction === 1 ? Theme.textDim : Theme.warn
                font.pixelSize: 11
                Layout.fillWidth: true
            }
            Text {
                readonly property int prediction:
                    (flyout.tick, flyout.opened ? tile.restorePrediction(tile.activeSid) : 0)
                visible: text.length > 0
                text: tile.restoreReason(prediction)
                color: Theme.textDim
                font.pixelSize: 11
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
        }
    }

    // Aufmerksamkeit: der ganze Tab pulsiert mit blauem Rahmen.
    Rectangle {
        anchors.fill: parent
        radius: 8
        color: "transparent"
        visible: tile.attention
        border.color: Theme.accent
        border.width: 2
        SequentialAnimation on opacity {
            running: tile.attention && !App.reduceMotion
            loops: Animation.Infinite
            alwaysRunToEnd: true
            NumberAnimation { to: 0.25; duration: 600 }
            NumberAnimation { to: 1.0; duration: 600 }
            onStopped: parent.opacity = 1.0
        }
    }
}
