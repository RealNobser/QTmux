import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QTmux

// Ein Knoten des Split-Baums — rekursiv:
//   Blatt:  { paneId, sessionId }                        -> Terminal-Pane
//   Split:  { orientation, children: [node, node, ...] } -> verschachtelter SplitView
// Erlaubt beliebige H+V-Mischungen (QTMUX-3). Der Knoten redet ausschließlich mit
// `win` (der ApplicationWindow aus Main.qml) — keine direkten Modell-Zugriffe.
Item {
    id: root
    property var node                                   // Layout-Knoten (Blatt oder Split)
    property var win                                    // ApplicationWindow (Globals/Callbacks)
    readonly property bool isLeaf: node && node.children === undefined

    // Greifen, sobald dieser Knoten direktes Kind eines Eltern-SplitView ist.
    SplitView.fillWidth: true
    SplitView.fillHeight: true
    SplitView.minimumWidth: 140
    SplitView.minimumHeight: 90

    Loader {
        anchors.fill: parent
        // Nichts laden, solange noch kein Knoten gesetzt ist (vermeidet Null-Zugriffe).
        sourceComponent: !root.node ? null : (root.isLeaf ? leafComp : splitComp)
    }

    // --- Verschachtelter Split (rekursiv) --------------------------------
    Component {
        id: splitComp
        SplitView {
            id: splitView
            orientation: (root.node && root.node.orientation !== undefined)
                         ? root.node.orientation : Qt.Horizontal

            // Anfangsgrößen EINMALIG explizit setzen (QTMUX-81): SplitView verteilt bei
            // Repeater-erzeugten Kindern `fillWidth` NICHT gleichmäßig (das erste Kind füllt,
            // die übrigen bleiben am Minimum). Wir setzen preferredWidth/Height je Kind
            // imperativ — gleich verteilt, oder auf die gesicherten Proportionen (node.sizes).
            // Imperativ statt Bindung, damit späteres Ziehen der Balken HÄLT (eine Bindung
            // würde beim nächsten Layout zurückspringen). __sv stasht die Live-SplitView für
            // captureSplitStates() (Proportionen-Persistenz).
            property bool _sized: false
            function applyInitialSizes() {
                if (_sized || !root.node || !root.node.children) return
                const n = root.node.children.length
                const horiz = (orientation === Qt.Horizontal)
                const total = horiz ? width : height
                if (total <= 0 || contentChildren.length !== n) return
                const saved = (root.node.sizes && root.node.sizes.length === n) ? root.node.sizes : null
                for (let i = 0; i < n; ++i) {
                    const it = contentChildren[i]
                    const px = saved ? saved[i] * total : total / n
                    if (horiz) it.SplitView.preferredWidth = px
                    else       it.SplitView.preferredHeight = px
                }
                _sized = true
            }
            onWidthChanged: applyInitialSizes()
            onHeightChanged: applyInitialSizes()
            onContentChildrenChanged: applyInitialSizes()
            Component.onCompleted: { if (root.node) root.node.__sv = splitView; applyInitialSizes() }
            Component.onDestruction: { if (root.node && root.node.__sv === splitView) root.node.__sv = null }

            handle: Rectangle {
                implicitWidth: 6
                implicitHeight: 6
                color: SplitHandle.pressed ? Theme.accent
                     : SplitHandle.hovered ? Theme.border : Theme.bgMain
            }
            Repeater {
                model: (root.node && root.node.children) ? root.node.children.length : 0
                // Rekursion über einen Loader mit source-URL: QML verbietet die
                // statische Selbst-Instanziierung eines Typs, dynamisches Laden umgeht das.
                // Wichtig: node/win per setSource VOR dem Laden setzen — sonst evaluieren
                // die inneren Bindungen (session: win.sessionObject(...)) kurz mit win===undefined
                // und brechen dauerhaft (weißer Header, kein Inhalt).
                delegate: Loader {
                    required property int index
                    SplitView.fillWidth: true
                    SplitView.fillHeight: true
                    SplitView.minimumWidth: 140
                    SplitView.minimumHeight: 90
                    // Pane-Zoom (QTMUX-59, ohne Rebuild): ist ein Pane gezoomt, nur den Zweig
                    // zeigen, dessen Teilbaum es enthält — SplitView schließt unsichtbare
                    // Kinder aus, sodass der sichtbare Zweig den Platz füllt. Ohne Zoom alle
                    // sichtbar; das Wiederanzeigen stellt die vorherigen Größen wieder her.
                    visible: root.win.zoomedPane < 0
                             || root.win.subtreeHasPane(root.node.children[index], root.win.zoomedPane)
                    Component.onCompleted: setSource(Qt.resolvedUrl("SplitNode.qml"),
                                                     { node: root.node.children[index], win: root.win })
                }
            }
        }
    }

    // --- Blatt: Terminal-Pane --------------------------------------------
    Component {
        id: leafComp
        Rectangle {
            id: pane
            readonly property int paneId: root.node.paneId
            readonly property int sessionId: root.node.sessionId
            property alias term: paneTerm

            color: Theme.bgMain
            radius: win.paneCount > 1 ? 6 : 0
            // Aktives Pane bei Mehrfach-Layout durch Akzentrahmen markieren.
            border.width: win.paneCount > 1 && paneId === win.activePaneId ? 2 : 0
            border.color: Theme.accent

            // Auswahl JEDES Panes an das Fenster melden, damit Cmd+C sie findet, auch wenn
            // der Fokus inzwischen woanders liegt (Copy-Bug). Ohne das wüsste `window` nur
            // von der Auswahl des aktiven Panes.
            Connections {
                target: paneTerm
                function onSelectionChanged() { win.refreshActiveSelection() }
            }
            // Registrierung (Fokus nach Baum-Rebuild) + aktives Pane fokussieren.
            Component.onCompleted: {
                win.registerPane(paneId, paneTerm)
                if (paneId === win.activePaneId) {
                    win.activeTerminal = paneTerm
                    if (!win.paletteOpen) paneTerm.forceActiveFocus()
                }
            }
            Component.onDestruction: win.unregisterPane(paneId)

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 6
                spacing: 0

                // Pane-Kopf nur im Mehrfach-Layout: Greifpunkt (Reorder), Titel, Schließen.
                Rectangle {
                    id: header
                    visible: win.paneCount > 1
                    Layout.fillWidth: true
                    Layout.maximumHeight: visible ? 22 : 0
                    implicitHeight: visible ? 22 : 0
                    radius: 4
                    color: paneId === win.activePaneId
                           ? Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.18)
                           : Theme.bgElevated

                    // Greifpunkt (sechs Punkte) — Pane-Reorder per Drag (QTMUX-4).
                    // Deterministischer DragHandler + Hit-Test in window.paneIdAt:
                    // beim Loslassen tauscht das überfahrene Pane den Inhalt.
                    Rectangle {
                        id: grip
                        width: 22; height: 18; radius: 4
                        anchors.left: parent.left
                        anchors.leftMargin: 2
                        anchors.verticalCenter: parent.verticalCenter
                        color: dragGrip.active ? Theme.accent
                             : gripHover.hovered ? Theme.sidebarHover : "transparent"
                        z: 100

                        Grid {
                            anchors.centerIn: parent
                            columns: 2
                            rowSpacing: 3
                            columnSpacing: 3
                            Repeater {
                                model: 6
                                delegate: Rectangle {
                                    width: 2; height: 2; radius: 1
                                    color: dragGrip.active ? Theme.accentText : Theme.textDim
                                }
                            }
                        }

                        HoverHandler { id: gripHover; cursorShape: Qt.OpenHandCursor }
                        DragHandler {
                            id: dragGrip
                            target: null                  // nichts bewegen — nur Geste verfolgen
                            onActiveChanged: {
                                if (active) win.beginPaneDrag(pane.paneId)
                                else win.endPaneDrag()
                            }
                            onCentroidChanged: if (active) win.updatePaneDrag(centroid.scenePosition)
                        }
                    }

                    Text {
                        anchors.centerIn: parent
                        width: parent.width - 64
                        horizontalAlignment: Text.AlignHCenter
                        elide: Text.ElideMiddle
                        textFormat: Text.PlainText   // der Titel kommt vom Programm
                        text: paneTerm.session ? paneTerm.session.title : ""
                        color: paneId === win.activePaneId ? Theme.textBright : Theme.textDim
                        font.pixelSize: 11
                        font.bold: paneId === win.activePaneId
                    }

                    // Schließen-Knopf des Panes.
                    Rectangle {
                        objectName: "paneClose"
                        anchors.right: parent.right
                        anchors.rightMargin: 2
                        anchors.verticalCenter: parent.verticalCenter
                        width: 18; height: 18; radius: 4
                        color: closeMA.containsMouse ? Theme.sidebarHover : "transparent"
                        Text {
                            anchors.centerIn: parent
                            text: "×"
                            color: Theme.textDim
                            font.pixelSize: 14
                        }
                        MouseArea {
                            id: closeMA
                            anchors.fill: parent
                            hoverEnabled: true
                            onClicked: { win.setActivePaneById(pane.paneId, paneTerm); win.askClosePane(pane.paneId) }
                        }
                    }
                }

                TerminalItem {
                    id: paneTerm
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    pointSize: win.terminalFontSize          // globaler Zoom
                    fontFamily: win.terminalFontFamily
                    ligatures: win.terminalLigatures
                    gpuRendering: win.terminalGpuRendering
                    backgroundColor: Theme.terminalBg
                    foregroundColor: Theme.terminalFg
                    cursorColor: Theme.terminalCursor
                    session: win.sessionById(pane.sessionId)
                    // Broadcast-Modus: Eingabe an ALLE Sessions verteilen.
                    broadcast: win.broadcastInput
                    onInputForBroadcast: (data) => win.broadcastWrite(data)
                    onPasteForBroadcast: (data) => win.broadcastPaste(data)
                    // Komfortoptionen (PuTTY-Stil) + Multiline-Paste-Warnung.
                    copyOnSelect: win.copyOnSelect
                    rightClickPaste: win.rightClickPaste
                    appClipboardWrite: win.appClipboardWrite
                    pasteWarnMultiline: win.pasteWarnMultiline
                    // Rad in Vollbild-Apps ohne Maus-Tracking (Codex): s. core/AltScroll.h.
                    altScrollMode: win.altScrollMode
                    onMultilinePasteWarning: (lines) => win.askMultilinePaste(paneTerm, lines)
                    openSessions: win.openSessionIds
                    onSessionLinkActivated: (sid) => win.followSessionLink(sid)
                    onExecutableOpenRequested: (path) => win.askOpenExecutable(paneTerm, path)
                    // Fokus (Klick/Tab) macht dieses Pane aktiv.
                    onActiveFocusChanged: if (activeFocus) win.setActivePaneById(pane.paneId, paneTerm)
                    // Cmd/Strg+Mausrad -> global zoomen.
                    onZoomRequested: (delta) => win.zoomTerminal(delta)
                    // Rechtsklick -> erst Pane aktivieren, dann Kontextmenü.
                    onContextMenuRequested: {
                        win.setActivePaneById(pane.paneId, paneTerm)
                        win.popupTermContextMenu(paneTerm)
                    }
                }
            }

            // Aufmerksamkeit (QTMUX-48): braucht die Session in diesem Pane Aufmerksamkeit
            // (needsAttention: Bell / OSC 9/777), pulsiert der Pane-Rand mit Akzentrahmen —
            // analog zur Sidebar-Kachel (QTMUX-47 Teil B). Nur im Mehrfach-Layout, damit man
            // das betroffene Pane findet. Bei „Bewegung reduzieren" statischer Rahmen.
            Rectangle {
                id: attentionFrame
                anchors.fill: parent
                z: 60
                radius: pane.radius
                color: "transparent"
                readonly property bool attention: win.paneCount > 1
                                                  && paneTerm.session && paneTerm.session.needsAttention
                visible: attention
                border.color: Theme.accent
                border.width: 2
                SequentialAnimation on opacity {
                    running: attentionFrame.attention && !App.reduceMotion
                    loops: Animation.Infinite
                    alwaysRunToEnd: true
                    NumberAnimation { to: 0.25; duration: 600 }
                    NumberAnimation { to: 1.0; duration: 600 }
                    onStopped: attentionFrame.opacity = 1.0
                }
            }

            // Scrollback-Suche (QTMUX-71): Find-Bar oben rechts im Pane, sichtbar wenn
            // paneTerm.searchActive. ⌘/Strg+F öffnet sie (Action → beginSearch), das Feld
            // fokussiert sich selbst; Enter = nächster, Shift+Enter = voriger Treffer, Esc
            // schließt und gibt den Fokus ans Terminal zurück.
            Rectangle {
                id: findBar
                visible: paneTerm.searchActive
                z: 80
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.rightMargin: 10
                anchors.topMargin: win.paneCount > 1 ? 30 : 8   // unter dem Pane-Kopf
                radius: 6
                color: Theme.bgElevated
                border.color: Theme.border
                border.width: 1
                implicitWidth: findRow.implicitWidth + 16
                implicitHeight: findRow.implicitHeight + 10
                function close() { paneTerm.endSearch(); paneTerm.forceActiveFocus() }
                onVisibleChanged: if (visible) {
                    findField.forceActiveFocus(); findField.selectAll()
                    if (findField.text.length) paneTerm.updateSearch(findField.text)
                }

                RowLayout {
                    id: findRow
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 8
                    spacing: 6

                    TextField {
                        id: findField
                        Layout.preferredWidth: 180
                        placeholderText: qsTr("Scrollback durchsuchen …")
                        color: Theme.textBright
                        placeholderTextColor: Theme.textDim
                        font.pixelSize: 12
                        background: Rectangle { color: "transparent" }
                        onTextChanged: paneTerm.updateSearch(text)
                        Keys.onPressed: (event) => {
                            if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                                if (event.modifiers & Qt.ShiftModifier) paneTerm.searchPrev()
                                else paneTerm.searchNext()
                                event.accepted = true
                            } else if (event.key === Qt.Key_Escape) {
                                findBar.close(); event.accepted = true
                            }
                        }
                    }
                    Text {
                        textFormat: Text.PlainText
                        text: paneTerm.matchCount > 0 ? (paneTerm.currentMatch + "/" + paneTerm.matchCount)
                            : (findField.text.length ? qsTr("0") : "")
                        color: Theme.textDim
                        font.pixelSize: 11
                        Layout.minimumWidth: 28
                        horizontalAlignment: Text.AlignRight
                    }
                    Text {
                        text: "‹"; color: Theme.textBright; font.pixelSize: 16
                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: paneTerm.searchPrev() }
                    }
                    Text {
                        text: "›"; color: Theme.textBright; font.pixelSize: 16
                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: paneTerm.searchNext() }
                    }
                    Text {
                        text: "×"; color: Theme.textDim; font.pixelSize: 14
                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: findBar.close() }
                    }
                }
            }

            // Link-Hinweis (QTMUX-39): schwebt die Maus über einem erkannten Link, erscheint
            // unten links eine dezente Statuszeilen-Pille „⌘/Strg-Klick zum Öffnen: <ziel>" —
            // so ist der (Cmd/Ctrl-gebundene) Klick überhaupt auffindbar. Nicht-interaktiv.
            Rectangle {
                id: linkHint
                objectName: "linkHint"
                visible: paneTerm.hoverLinkTarget !== "" || paneTerm.hoverSession > 0 || paneTerm.linkNotice !== ""
                z: 70
                anchors.left: parent.left
                anchors.bottom: parent.bottom
                anchors.leftMargin: 8
                anchors.bottomMargin: 8
                radius: 6
                color: Theme.bgElevated
                border.color: Theme.border
                border.width: 1
                width: Math.min(hintText.implicitWidth + 20, pane.width - 16)
                height: hintText.implicitHeight + 10
                Text {
                    id: hintText
                    objectName: "linkHintText"
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideMiddle
                    font.pixelSize: 11
                    textFormat: Text.PlainText
                    // QTMUX-138: Bei lokal existierenden Zielen (Datei, Ordner, file://)
                    // zusätzlich die „Zeigen"-Geste nennen; bei URLs gibt es nichts zu zeigen.
                    readonly property bool revealable: paneTerm.hoverLinkTarget !== ""
                        && App.canRevealInFileManager(paneTerm.hoverLinkTarget)
                    // Die Rückmeldung einer Geste hat Vorrang vor dem Hinweis auf die Geste.
                    text: paneTerm.linkNotice !== "" ? paneTerm.linkNotice
                          : paneTerm.hoverSession > 0 ? win.sessionLinkText(paneTerm.hoverSession)
                          : (paneTerm.hoverLinkRevealOnly
                           // Der Linktext nennt nicht diese Datei: geöffnet wird sie nie.
                           ? (Qt.platform.os === "osx"
                              ? qsTr("Linktext weicht ab · nur zeigen mit ⌘⌥-Klick: %1")
                              : qsTr("Linktext weicht ab · nur zeigen mit Strg+Umschalt-Klick: %1"))
                           : Qt.platform.os === "osx"
                           ? (revealable ? qsTr("⌘-Klick öffnen · ⌘⌥-Klick im Finder zeigen: %1")
                                         : qsTr("⌘-Klick zum Öffnen: %1"))
                           : Qt.platform.os === "windows"
                           ? (revealable ? qsTr("Strg-Klick öffnen · Strg+Umschalt-Klick im Explorer anzeigen: %1")
                                         : qsTr("Strg-Klick zum Öffnen: %1"))
                           : (revealable ? qsTr("Strg-Klick öffnen · Strg+Umschalt-Klick im Dateimanager anzeigen: %1")
                                         : qsTr("Strg-Klick zum Öffnen: %1")))
                          .arg(paneTerm.hoverLinkTarget)
                    color: Theme.textBright
                }
            }

            // Hinweise zur Anmeldung. In einem sehr kleinen Pane rollen sie, statt oben hinauszuragen.
            Flickable {
                id: loginHints
                objectName: "loginHints"
                z: 72
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 8
                width: Math.min(420, pane.width - 16)
                height: Math.max(0, Math.min(contentHeight, paneTerm.height - 16))
                contentWidth: width
                contentHeight: loginHintColumn.implicitHeight
                interactive: contentHeight > height + 0.5
                clip: interactive
                boundsBehavior: Flickable.StopAtBounds
                onContentHeightChanged: contentY = 0
                // Rollt die Fläche, nimmt sie dem Terminal darunter den Klick ab; das Pane wird trotzdem aktiv.
                TapHandler {
                    enabled: loginHints.interactive
                    onTapped: { win.setActivePaneById(pane.paneId, paneTerm); paneTerm.forceActiveFocus() }
                }
                ScrollBar.vertical: ScrollBar { policy: loginHints.interactive ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff }
                Column {
                    id: loginHintColumn
                    width: loginHints.width
                    spacing: 8
                    // QTmux trägt das Passwort des Profils hier nicht ein (QTMUX-254); ohne diesen Satz wartete man darauf.
                    Rectangle {
                        objectName: "passwordByHand"
                        property int why: paneTerm.session ? paneTerm.session.passwordByHand : 0
                        visible: why > 0
                        radius: 6
                        color: Theme.bgElevated
                        border.color: Theme.border
                        border.width: 1
                        width: parent.width
                        height: byHandText.implicitHeight + 16
                        Text {
                            id: byHandText
                            x: 10; y: 8
                            width: parent.width - 20
                            text: parent.why === 1 ? qsTr("Passwort bitte selbst eingeben. Unter Windows trägt QTmux es nicht ein.")
                                  : parent.why === 2 ? qsTr("Passwort bitte selbst eingeben, die Verbindung läuft über einen Zwischenrechner.")
                                  : parent.why === 4 ? qsTr("Passwort bitte selbst eingeben. Der Schlüssel dieses Rechners war vorher nicht bekannt, bitte vergleichen Sie ihn.")
                                  : parent.why === 5 ? qsTr("Passwort bitte selbst eingeben. Ihre ssh-Konfiguration nimmt neue Schlüssel an, ohne es zu melden.")
                                  : qsTr("Passwort bitte selbst eingeben. QTmux konnte die Frage dem Rechner aus dem Profil nicht zuordnen.")
                            textFormat: Text.PlainText
                            wrapMode: Text.Wrap
                            color: Theme.textBright
                            font.pixelSize: 11
                        }
                    }

                    // Startzeilen warten, weil QTmux die Anmeldung nicht erkennen kann (Windows, QTMUX-254): Der Mensch schickt sie selbst.
                    Rectangle {
                        objectName: "loginHeld"
                        visible: !!paneTerm.session && paneTerm.session.loginScriptHeld
                        radius: 6
                        color: Theme.bgElevated
                        border.color: Theme.border
                        border.width: 1
                        width: parent.width
                        height: loginHeldRow.implicitHeight + 16
                        ColumnLayout {
                            id: loginHeldRow
                            x: 10; y: 8
                            width: parent.width - 20
                            spacing: 6
                            Text {
                                Layout.fillWidth: true
                                text: qsTr("Die Startzeilen warten, bis Sie angemeldet sind. Senden Sie sie erst, wenn der Rechner Befehle annimmt.")
                                textFormat: Text.PlainText
                                wrapMode: Text.Wrap
                                color: Theme.textBright
                                font.pixelSize: 11
                            }
                            UpdateButton {
                                objectName: "loginHeldSend"
                                Layout.maximumWidth: loginHeldRow.width
                                text: qsTr("Startzeilen jetzt senden")
                                singleHeight: 24
                                wrapText: true
                                focusPolicy: Qt.NoFocus   // die Tasten bleiben beim Terminal
                                onClicked: paneTerm.session.sendLoginScriptNow()
                            }
                        }
                    }
                }
            }

            // Maus-Hinweis: Hält die Anwendung die Maus (Vollbild-TUI mit Maus-Tracking,
            // z. B. ein Agent), markiert ein Ziehen DORT — QTmux hat dann gar keine
            // Auswahl, und Kopieren wirkt wirkungslos. Ohne diesen Hinweis findet man die
            // Shift-Geste nicht; dieselbe Erfahrung wie bei den klickbaren Links (QTMUX-39).
            Rectangle {
                id: appMouseHintPill
                visible: paneTerm.appMouseHint
                z: 71
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 8
                radius: 6
                color: Theme.bgElevated
                border.color: Theme.border
                border.width: 1
                width: Math.min(appMouseHintText.implicitWidth + 20, pane.width - 16)
                height: appMouseHintText.implicitHeight + 10
                opacity: visible ? 1 : 0
                Behavior on opacity { enabled: !App.reduceMotion; NumberAnimation { duration: 120 } }
                Text {
                    id: appMouseHintText
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    font.pixelSize: 11
                    textFormat: Text.PlainText
                    text: qsTr("Die Anwendung steuert die Maus · Shift halten zum Markieren")
                    color: Theme.textBright
                }
            }

            // Hervorhebung, solange ein gezogenes Pane über diesem schwebt (Tausch-Ziel).
            Rectangle {
                anchors.fill: parent
                visible: win.dragPaneId >= 0 && win.dragOverPaneId === pane.paneId
                         && win.dragPaneId !== pane.paneId
                radius: pane.radius
                color: Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.15)
                border.width: 2
                border.color: Theme.accent
            }
        }
    }
}
