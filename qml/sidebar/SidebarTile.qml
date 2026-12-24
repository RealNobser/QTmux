pragma ComponentBehavior: Bound
import QtQuick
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
    // Platz in der Hierarchie (SidebarModel.place); leer = ohne Aufbau.
    property var place: ({})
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
    // Während des Ziehens; `dragCanceled`: das Ziehen wurde abgebrochen, nichts wird abgelegt.
    signal dragMoved(real pointerY)
    signal dragCanceled()
    property bool dropTarget: false
    property bool dropAllowed: false
    // Die Tastatur steht auf dieser Kachel (Rahmen, unabhängig von der Auswahl).
    property bool navFocus: false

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
    // Dringlichster Meldezustand über alle Panes (SessionModel::alertFor, QTMUX-204); 0 = keiner.
    readonly property var alerts: info.alerts || ({})
    readonly property int alert: alerts.alert || 0
    readonly property bool pulses: alerts.pulses !== undefined ? alerts.pulses : attention
    // Jeder zutreffende Zustand in Worten; bei mehreren Panes, wie viele Sitzungen es sind.
    readonly property string alertText: {
        const lines = [], one = tile.paneN <= 1
        const e = alerts.errors || 0, w = alerts.waiting || 0, s = alerts.stalled || 0
        if (e > 0) lines.push(one ? qsTr("Fehler") : e === 1 ? qsTr("1 Sitzung meldet einen Fehler") : qsTr("%1 Sitzungen melden einen Fehler").arg(e))
        if (w > 0) lines.push(one ? qsTr("wartet auf Eingabe") : w === 1 ? qsTr("1 Sitzung wartet auf Eingabe") : qsTr("%1 Sitzungen warten auf Eingabe").arg(w))
        if (s > 0) lines.push(one ? qsTr("steht still") : s === 1 ? qsTr("1 Sitzung steht still") : qsTr("%1 Sitzungen stehen still").arg(s))
        return lines.join("\n")
    }
    // Vorgelesen, in jeder Breite gleich: Nummer, Name, Zustand, Projekt und Rolle, was auf den Menschen wartet.
    readonly property string spokenName: {
        const state = alertText.length > 0 ? alertText.replace(/\n/g, ", ")
                    : attention ? qsTr("braucht Aufmerksamkeit")
                    : aggState === 4 ? qsTr("beendet") : aggState === 0 ? qsTr("startet") : qsTr("läuft")
        const parts = [(activeSid >= 0 ? "#" + activeSid + " " : "") + dispTitle, state]
        if (projectLine.length > 0) parts.push(projectLine)
        if (wait) parts.push(wait.count > 1 ? qsTr("wartet auf Sie (%1)").arg(wait.count) : qsTr("wartet auf Sie"))
        return parts.join(", ")
    }
    Accessible.role: Accessible.Button
    Accessible.name: spokenName
    Accessible.onPressAction: tile.activateRequested()
    readonly property bool controller: info.controller
    readonly property int activeSid: info.activeSid
    readonly property string projectLine: info.projectLine || ""
    readonly property bool selected: tile.index === tile.activeRow
    // Rolle, Auftrag und Fortschritt (QTMUX-168). Ohne Aufbau, Auftrag und Meldung zeichnet
    // nichts davon, die Kachel bleibt wie vorher.
    readonly property bool inHierarchy: place.inHierarchy === true
    readonly property string role: inHierarchy && place.role !== "none" ? (place.role || "") : ""
    // `Theme.roleColor()` ist eine Funktion; die beiden Werte binden an den Design-Wechsel.
    readonly property color roleColor: { Theme.dark; Theme.bgMain; return Theme.roleColor(role) }
    readonly property var task: info.task && info.task.hasTask ? info.task : null
    // Was im ganzen Fenster auf den Menschen wartet, dieselben Einträge wie im Seitenfeld der
    // Übersicht (SidebarModel.details().wait). Es geht der Stufe des eigenen Auftrags vor.
    readonly property var wait: info.wait && info.wait.count > 0 ? info.wait : null
    readonly property bool taskWaits: wait !== null
    readonly property bool taskLine: (task !== null || taskWaits) && queueNote.length === 0
    readonly property bool waitIsOwn: wait !== null && wait.sid === activeSid
    readonly property string lineId: !wait ? (task ? task.taskId : "") : (waitIsOwn ? "" : "#" + wait.sid + " ") + wait.taskId
    readonly property string stageText: !wait ? stageOf(task)
        : wait.count > 1 ? qsTr("wartet auf Sie (%1)").arg(wait.count) : qsTr("wartet auf Sie")
    function stageOf(task) {
        if (!task) return ""
        if (task.waitsForYou === true) return qsTr("wartet auf Sie")
        switch (task.state) {
        case "assigned": return qsTr("beauftragt")
        case "in-progress": return qsTr("in Arbeit")
        case "in-review": return qsTr("zur Prüfung")
        case "rework": return qsTr("Nachbesserung")
        case "approved": return qsTr("freigegeben")
        case "release-approved": return qsTr("darf ausliefern")
        }
        return qsTr("Stand unbekannt")   // nie der rohe Schlüssel
    }
    // Zeichen und Wort je Prüfschritt: Die Farbe allein unterscheidet nichts.
    function gateSign(state) {
        return state === "passed" ? "✓" : state === "flagged" ? "✕" : state === "waived" ? "–" : state === "open" ? "" : "?"
    }
    function gateWord(state, waitsFor) {
        switch (state) {
        case "passed": return qsTr("bestanden")
        case "flagged": return qsTr("beanstandet")
        case "waived": return qsTr("ausgenommen")
        case "open": return waitsFor > 0 ? qsTr("wartet auf Schritt %1").arg(waitsFor) : qsTr("offen")
        }
        return qsTr("Stand unbekannt")
    }
    // Was die Kurzform „3 von 5“ sonst verschwiege: beanstandet und ausgenommen, mit demselben Zeichen
    // wie am einzelnen Prüfschritt.
    readonly property bool anyFlagged: hasGate("flagged")
    readonly property string gateRemarks: (anyFlagged ? " " + gateSign("flagged") : "")
                                          + (hasGate("waived") ? " " + gateSign("waived") : "")
    function hasGate(state) {
        const gs = task && task.gates ? task.gates : []
        for (let i = 0; i < gs.length; ++i) if (gs[i].state === state) return true
        return false
    }
    // Je Prüfschritt eine Zeile. Die Prüfkette ist nicht begrenzt, der Tooltip schon.
    readonly property int gateLines: 12
    function moreText(n) { return n === 1 ? qsTr("… und 1 weiterer Prüfschritt") : qsTr("… und %1 weitere Prüfschritte").arg(n) }
    readonly property string gatesText: {
        const gs = task && task.gates ? task.gates : []
        let lines = []
        for (let i = 0; i < gs.length && i < gateLines; ++i) {
            const sign = gateSign(gs[i].state)
            lines.push((sign.length > 0 ? sign : "○") + " " + (gs[i].name || gs[i].gate) + ": " + gateWord(gs[i].state, gs[i].waitsFor))
        }
        const rest = gs.length - gateLines
        if (rest > 0) lines.push(moreText(rest))
        return lines.join("\n")
    }
    // Fertig: Haken statt Punkt, fett nur „darf ausliefern“ (Entwurf). Wartet etwas auf den
    // Menschen, geht das vor.
    readonly property bool stageDone: !taskWaits && task !== null && task.waitsForYou !== true
                                      && (task.state === "approved" || task.state === "release-approved")
    readonly property bool stageUrgent: taskWaits || (task !== null && task.state === "rework")
    // Die Prüfschritte gehören zum Auftrag dieser Sitzung; nennt die Zeile einen anderen, fehlen sie.
    readonly property bool showGates: taskLine && task !== null && task.state === "in-review"
                                      && (!wait || (waitIsOwn && wait.taskId === task.taskId))
    // Panes dieses Fensters mit anderer Zugehörigkeit oder eigenem Auftrag, je eine Zeile.
    readonly property var others: info.others || []
    readonly property string othersText: {
        let lines = []
        for (let i = 0; i < others.length; ++i) {
            const o = others[i]
            let l = "#" + o.sid + " " + o.title
            if (o.roleName) l += " · " + o.roleName
            if (o.place) l += " · " + o.place
            if (o.task) l += " · " + o.task.taskId + " · " + stageOf(o.task)
            lines.push(l)
        }
        return lines.join("\n")
    }
    readonly property var progress: info.progress && info.progress.active ? info.progress : null
    // Eingeklappte Gruppen: Kachel verschwindet (Window läuft weiter).
    readonly property bool hidden: (group.length > 0 && tile.groupCollapsed) || tile.place.collapsed === true
    // Gruppierte Kacheln eingerückt (QTMUX-45-Muster): Zugehörigkeit an der
    // Form erkennbar; die Farbmarke sitzt in der Einzugsspalte.
    // Im Projekt trägt dieselbe Spalte den Rollenstreifen; wer unter dem Coordinator steht,
    // rückt an der Führungslinie weiter ein.
    readonly property real treeIndent: place.nested === true && !compact ? 12 : 0
    // Unter 210 Punkten Leiste (nicht Kachel) bekommt der Name den Platz von Pane-Zahl und „×“ (das nur noch unter
    // dem Zeiger steht), und Zeile 2 nennt nur den Branch, ohne ihn das Verzeichnis. Alles steht weiter im ToolTip.
    // Gemeint ist die Zielbreite: An der animierten schaltete die Kachel beim Aus- und Einklappen hin und zurück.
    property real barWidth: width + 24
    readonly property bool tight: !compact && barWidth < 210
    // Neben dem Abzeichen der Warteschlange bliebe dem Namen kaum Platz: Dann weichen Pane-Zahl und „+n“ schon früher.
    readonly property bool queueCrowds: queuedN > 0 && barWidth < (inHierarchy ? 300 : 240)
    readonly property real groupIndent: group.length > 0 ? 12 : inHierarchy ? (compact ? 6 : 10) + treeIndent : 0

    width: ListView.view.width
    visible: !hidden
    // Eingeklappt (Design 2a) eine kompaktere Zeile: 44 statt 52 px.
    height: hidden ? 0 : (tile.compact ? 44 : 52)
    color: "transparent"      // Kachel-Optik liegt im `card`

    // Wahr, solange die gezogene Kachel noch abgelegt würde (nach Esc nicht mehr, auch wenn die
    // Taste noch gedrückt ist).
    readonly property bool dragging: dragH.active && dragH.dropped
    // Bricht das Ziehen ab: Die Kachel steht wieder an ihrem Platz, das Loslassen legt nichts ab.
    function abortDrag() {
        if (!dragging && !dragH.ending) return
        dragH.dropped = false
        dragH.ending = false
        tile.dragDy = 0
        tile.dragCanceled()
    }
    z: dragging ? 2 : 0
    opacity: dragging ? 0.85 : 1.0
    scale: dragging ? 1.02 : 1.0
    // Optischer Versatz beim Ziehen. Bewusst eine Transform statt einer
    // Positionsänderung: die Layout-Position gehört dem ListView (s. dragH).
    property real dragDy: 0
    transform: Translate { y: tile.dragDy }

    HoverHandler { id: hover }
    // 🔑 Rückt die Kachel unter einem ruhenden Zeiger weg (Hinweis erscheint oder verschwindet,
    // Liste scrollt, Zeilen kommen dazu), schließt ihr ToolTip und bleibt zu, bis sich der Zeiger
    // bewegt. Qt meldet das Ende des Überfahrens sonst erst mit der nächsten Bewegung; der
    // ToolTip stünde dann über dem Hinweis und verdeckte ihn.
    property bool tipDismissed: false
    readonly property real tipAnchor: tile.y + (tile.ListView.view
                                                ? tile.ListView.view.y - tile.ListView.view.contentY : 0)
    readonly property point tipPointer: hover.point.scenePosition
    onTipAnchorChanged: tile.tipDismissed = hover.hovered
    onTipPointerChanged: tile.tipDismissed = false
    TapHandler { onTapped: tile.activateRequested() }
    // Voller Titel + Verzeichnis + Session-ID (QTMUX-101): Die Kachel
    // elidiert lange Titel, und bei mehreren Agenten im selben Projekt
    // sind die Titel vorne identisch — ohne ToolTip ist nicht
    // unterscheidbar, welche Kachel welche ist.
    AppToolTip {
        objectName: "tileTip"
        textFormat: Text.PlainText   // Titel, Pfad, Branch und Notiz kommen von Programmen
        // Prüfschritte, weitere Sitzungen und Wartendes brauchen je eine Zeile; ohne Aufbau wie immer.
        // Ebenso, wenn die Kachel etwas weglässt, das nur noch hier steht, oder Zustände dazukommen.
        maxLines: tile.task || tile.wait || tile.others.length > 0 || tile.tight || tile.alert > 0 ? 40 : 4
        // Eingeklappt übernimmt das Flyout (D3) — sonst stehen beide
        // übereinander (am Bild gesehen, 2026-07-30).
        visible: hover.hovered && !dragH.active && text.length > 0
                 && !tile.compact && !tile.tipDismissed
        text: {
            const dir = tile.dispDir
            let t = tile.dispTitle
            if (tile.activeSid >= 0) t += "  #" + tile.activeSid
            // Bewusst kein qsTr-Plural: Der Zähler erscheint erst ab 2,
            // und die Pluralformen der Quellsprache bleiben beim
            // automatischen Finalisieren leer (numerusform ohne Inhalt).
            if (tile.paneN > 1) t += "  (" + qsTr("%1 Panes").arg(tile.paneN) + ")"
            if (tile.alertText.length > 0) t += "\n" + tile.alertText
            if (dir.length > 0) t += "\n" + dir
            // Branch ungekürzt (QTMUX-58) — auf der Kachel ist er auf die
            // halbe Zeile gedeckelt, hier steht er vollständig.
            if (tile.dispBranch.length > 0)
                t += "\n" + (tile.dispDetached ? qsTr("Commit: %1") : qsTr("Branch: %1"))
                          .arg(tile.dispBranch)
            if (tile.queueNote.length > 0)
                t += "\n" + tile.queueNote + " — " + qsTr("Klick auf ⏱ zeigt den Text")
            // QTMUX-167: Projekt und Rolle, sobald die Sitzung zu einem Projekt gehört.
            if (tile.projectLine.length > 0) t += "\n" + tile.projectLine
            if (tile.others.length > 0) t += "\n" + qsTr("Weitere Sitzungen hier:") + "\n" + tile.othersText
            if (tile.task) {
                t += "\n" + tile.task.taskId + " · " + tile.stageOf(tile.task)
                if (tile.task.title) t += " · " + tile.task.title
                if (tile.task.gateCount > 0)
                    t += "\n" + qsTr("Prüfschritte: %1 von %2 bestanden").arg(tile.task.passed).arg(tile.task.gateCount)
                         + "\n" + tile.gatesText
            }
            if (tile.wait) t += "\n" + qsTr("Wartet auf Sie:") + "\n" + tile.wait.text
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
            if (!active || !dropped) return
            const minDy = -tile.y
            const maxDy = Math.max(minDy, tile.ListView.view.contentHeight - tile.height - tile.y)
            tile.dragDy = Math.max(minDy, Math.min(maxDy, activeTranslation.y))
            // Welcher Knoten gemeint ist, sagt der Zeiger, nicht die (geklemmte) Kachel.
            const area = tile.ListView.view.contentItem
            tile.dragMoved(area.mapFromItem(null, centroid.scenePosition.x, centroid.scenePosition.y).y)
        }
        // Bricht das System das Ziehen ab, wird nichts abgelegt. Qt meldet dabei zuerst „nicht mehr
        // aktiv“ und danach erst den Abbruch; das Ende von `active` allein sagt also nicht, dass
        // jemand losgelassen hat. Abgelegt wird erst, wenn der Griff nach einem Loslassen endet.
        property bool dropped: true
        property bool ending: false
        onCanceled: tile.abortDrag()
        onActiveChanged: {
            if (active) { tile.dragDy = 0; dropped = true; ending = false }
            else ending = dropped
        }
        onGrabChanged: (transition, point) => {
            if (!ending || transition !== PointerDevice.UngrabExclusive) return
            if (point.state !== EventPoint.Released) { tile.abortDrag(); return }
            ending = false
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

    // Führungslinie der Unterordnung; reicht über den Abstand bis zur nächsten Kachel.
    Rectangle {
        visible: tile.treeIndent > 0
        x: 6; width: 1
        height: parent.height + 4
        color: Theme.border
    }
    // Rollenstreifen in der Einzugsspalte (Platz des Gruppenstreifens).
    Rectangle {
        objectName: "roleStrip"
        visible: tile.role.length > 0
        width: 3; radius: 1.5
        height: tile.compact ? parent.height : parent.height - 16
        color: tile.roleColor
        x: tile.compact ? 0 : tile.treeIndent + 3
        anchors.verticalCenter: parent.verticalCenter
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
        SidebarStateSign {
            objectName: "tileState"
            // In einem Layout ist die Größe fremdverwaltet: `width`/`height`
            // hier zu setzen ist laut Qt undefiniertes Verhalten (der Punkt
            // kann beim nächsten Neuaufbau auf 0 zusammenfallen). Die
            // implicit-Werte sind das, woraus das Layout die Größe ableitet.
            // 10 wie der Punkt; das Zeichen (12) ragt je 1 darüber hinaus, der Name rückt nicht.
            implicitWidth: 10; implicitHeight: 10
            // Mit Rolle rückt der Punkt nach oben, darunter steht das Rollenzeichen.
            Layout.bottomMargin: tile.role.length > 0 ? 18 : 0
            alert: tile.alert
            attention: tile.attention
            pulses: tile.pulses
            aggState: tile.aggState
        }
        ColumnLayout {
            spacing: 1
            Layout.fillWidth: true
            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Text {
                    textFormat: Text.PlainText
                    objectName: "tileTitle"
                    text: tile.dispTitle
                    color: Theme.textBright
                    font.pixelSize: 13
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                // Pane-Zahl (nur bei Splits) als kleines Badge.
                Text {
                    textFormat: Text.PlainText
                    visible: tile.paneN > 1 && !tile.tight && !tile.queueCrowds
                    text: "▦ " + tile.paneN
                    color: Theme.textDim
                    font.pixelSize: 10
                    Layout.alignment: Qt.AlignVCenter
                }
                // Weitere Panes mit eigener Rolle oder eigenem Auftrag; welche, sagt der ToolTip.
                Text {
                    objectName: "otherNodes"
                    textFormat: Text.PlainText
                    visible: tile.others.length > 0 && !tile.queueCrowds
                    text: "+" + tile.others.length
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
                        textFormat: Text.PlainText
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
                    textFormat: Text.PlainText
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
                    textFormat: Text.PlainText
                    visible: tile.queueNote.length > 0
                    text: "✉ " + tile.queueNote
                    color: Theme.warn
                    font.pixelSize: 10
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                // Auftrag statt Branch und Verzeichnis (Entwurf, „Zeile 2“): Kennung, Stufe
                // und bei „zur Prüfung“ die Prüfschritte. Der Pfad steht weiter im ToolTip.
                Text {
                    objectName: "taskId"
                    textFormat: Text.PlainText
                    visible: tile.taskLine
                    text: tile.lineId
                    color: Theme.textBright
                    font.pixelSize: 10
                    font.family: tile.monoFamily
                    elide: Text.ElideRight
                    Layout.maximumWidth: parent.width * 0.5
                }
                Text {
                    objectName: "taskStage"
                    textFormat: Text.PlainText
                    visible: tile.taskLine
                    text: (tile.stageDone ? "✓ " : "· ") + tile.stageText
                    color: tile.stageUrgent ? Theme.warn : tile.stageDone ? Theme.ok : Theme.textDim
                    font.pixelSize: 10
                    font.bold: tile.stageUrgent || (tile.stageDone && tile.task.state === "release-approved")
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                Text {
                    objectName: "gateCount"
                    textFormat: Text.PlainText
                    visible: tile.showGates && tile.task.showCount === true
                    text: tile.task ? qsTr("%1 von %2").arg(tile.task.passed).arg(tile.task.gateCount) + tile.gateRemarks : ""
                    color: tile.anyFlagged ? Theme.danger : Theme.textDim
                    font.pixelSize: 10
                }
                Repeater {
                    model: tile.showGates && tile.task.showCount !== true ? tile.task.gates : []
                    delegate: Rectangle {
                        id: gateMark
                        objectName: "gateMark"
                        required property var modelData
                        implicitWidth: 10; implicitHeight: 10
                        // Bestanden rund, beanstandet eckig, dazu das Zeichen; offen und
                        // Ausnahme nur mit Rand.
                        radius: modelData.state === "passed" ? 5 : 2
                        color: modelData.state === "passed" ? Theme.ok
                             : modelData.state === "flagged" ? Theme.danger : "transparent"
                        border.width: 1.5
                        border.color: modelData.state === "passed" ? Theme.ok
                                    : modelData.state === "flagged" ? Theme.danger : Theme.muted
                        Text {
                            objectName: "gateSign"
                            anchors.centerIn: parent
                            text: tile.gateSign(gateMark.modelData.state)
                            textFormat: Text.PlainText
                            color: gateMark.modelData.state === "passed" || gateMark.modelData.state === "flagged"
                                   ? Theme.bgMain : Theme.textBright
                            font.pixelSize: 8
                            font.bold: true
                        }
                    }
                }
                Text {
                    textFormat: Text.PlainText
                    visible: tile.dispBranch.length > 0 && tile.queueNote.length === 0 && !tile.taskLine
                    text: (tile.dispDetached ? "➟ " : "⎇ ") + tile.dispBranch
                    color: Theme.textDim
                    font.pixelSize: 10
                    objectName: "tileBranch"
                    elide: Text.ElideRight
                    Layout.maximumWidth: tile.tight ? parent.width : parent.width * 0.5
                }
                Text {
                    objectName: "tileDir"
                    textFormat: Text.PlainText
                    visible: tile.dispDir.length > 0 && tile.queueNote.length === 0 && !tile.taskLine
                             && !(tile.tight && tile.dispBranch.length > 0)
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
            objectName: "tileClose"
            Layout.preferredWidth: 20
            Layout.preferredHeight: 20
            radius: 4
            visible: hover.hovered || (tile.selected && !tile.tight)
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

    // Rollenzeichen: ausgeklappt unter dem Statuspunkt, eingeklappt oben links im Feld.
    RoleGlyph {
        objectName: "roleGlyph"
        visible: tile.role.length > 0
        role: tile.role
        size: 10
        x: tile.compact ? card.x + 3 : 10 + tile.groupIndent
        y: tile.compact ? 3 : parent.height / 2 + 5
    }

    // Fortschritt des Programms (OSC 9;4): Balken am unteren Rand der Kachel. Zustände der
    // Sequenz: 1 normal, 2 Fehler, 3 unbestimmt, 4 angehalten.
    Rectangle {
        id: progressTrack
        objectName: "progressTrack"
        visible: tile.progress !== null
        anchors.left: card.left; anchors.right: card.right; anchors.bottom: card.bottom
        anchors.leftMargin: 8; anchors.rightMargin: 8; anchors.bottomMargin: 1
        height: 2; radius: 1
        color: Theme.border
        clip: true
        Rectangle {
            id: progressBar
            objectName: "progressBar"
            readonly property bool indeterminate: tile.progress !== null && tile.progress.state === 3
            height: parent.height; radius: 1
            // Unbestimmt: ein wanderndes Stück; mit „weniger Bewegung“ steht es über die Breite.
            width: !tile.progress ? 0
                 : indeterminate ? (App.reduceMotion ? parent.width : parent.width * 0.3)
                 : parent.width * Math.max(0, Math.min(100, tile.progress.value)) / 100
            opacity: indeterminate && App.reduceMotion ? 0.5 : 1.0
            color: !tile.progress ? "transparent"
                 : tile.progress.state === 2 ? Theme.danger
                 : tile.progress.state === 4 ? Theme.warn : Theme.accent
            NumberAnimation on x {
                running: progressBar.indeterminate && !App.reduceMotion && progressTrack.visible && !tile.hidden
                loops: Animation.Infinite
                from: -progressTrack.width * 0.3; to: progressTrack.width
                duration: 1400
                onStopped: progressBar.x = 0
            }
        }
    }

    // Etwas wartet auf den Menschen: Rahmen in `warn` (Entwurf). Beim Ziehen: Ziel erlaubt
    // oder gesperrt. Die Aufmerksamkeit (unten) liegt darüber.
    Rectangle {
        objectName: "tileFrame"
        visible: tile.taskWaits || tile.dropTarget
        anchors.fill: card
        radius: 8
        color: "transparent"
        border.width: tile.compact ? 1.5 : 1
        border.color: tile.dropTarget ? (tile.dropAllowed ? Theme.accent : Theme.danger) : Theme.warn
    }

    Rectangle {
        objectName: "navFrame"
        visible: tile.navFocus
        anchors.fill: card
        radius: 8
        color: "transparent"
        border.width: 2
        border.color: Theme.accent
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
            textFormat: Text.PlainText
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 3
            text: tile.activeSid >= 0 ? tile.activeSid : ""
            font.pixelSize: 9
            font.family: tile.monoFamily
            color: tile.selected ? Theme.textBright : Theme.textDim
        }
        // Zustand oben rechts; der Punkt mit Rand in Kachelfarbe, damit er auch
        // auf der ausgewählten Kachel abgesetzt bleibt.
        SidebarStateSign {
            objectName: "compactState"
            width: tile.alert > 0 ? 12 : 8; height: width
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.rightMargin: 2
            anchors.topMargin: 2
            dotSize: 8
            dotRim: tile.selected ? Theme.sidebarSelected : Theme.bgSidebar
            alert: tile.alert
            attention: tile.attention
            pulses: tile.pulses
            aggState: tile.aggState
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
    // Klappt die Leiste aus, gleich warum, gilt es nicht mehr; der Zeiger bewegt sich dabei nicht.
    onCompactChanged: { flyTimer.stop(); flyout.close() }
    SidebarFlyout {
        id: flyout
        x: tile.width + 8
        y: -6
        title: tile.dispTitle
        prettyDir: tile.info.prettyDir
        attention: tile.attention
        aggState: tile.aggState
        alert: tile.alert
        // Ein Pane: Seinen Zustand nennt schon die Zeile darunter, mit Dauer.
        alertText: tile.paneN > 1 ? tile.alertText : ""
        activeSid: tile.activeSid
        paneN: tile.paneN
        group: tile.group
        groupColor: tile.groupColor
        monoFamily: tile.monoFamily
        stateText: function(sid) { return tile.stateText(sid) }
        restorePrediction: function(sid) { return tile.restorePrediction(sid) }
        restoreReason: function(p) { return tile.restoreReason(p) }
        steps: tile.task && tile.task.gates ? tile.task.gates.slice(0, tile.gateLines) : []
        moreSteps: tile.task && tile.task.gates && tile.task.gates.length > tile.gateLines ? tile.moreText(tile.task.gates.length - tile.gateLines) : ""
        projectLine: [tile.projectLine, tile.task ? tile.task.taskId + " · " + tile.stageOf(tile.task) : ""]
                         .filter(s => s.length > 0).join("\n")
                     + (tile.others.length > 0
                         ? "\n" + qsTr("Weitere Sitzungen hier:") + "\n" + tile.othersText : "")
                     + (tile.wait ? "\n" + qsTr("Wartet auf Sie:") + "\n" + tile.wait.text : "")
    }

    // Aufmerksamkeit: der ganze Tab pulsiert mit blauem Rahmen.
    Rectangle {
        id: attentionFrame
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
            onStopped: attentionFrame.opacity = 1.0
        }
    }
}
