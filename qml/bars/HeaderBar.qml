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
    // Schon verdrahtet, noch nicht gezeigt (Entwurf docs/design/kleines-fenster/README.md):
    property bool mcpNetworkAccess: false
    property bool statusBarShown: true  // ist sie aus, steht „LAN“ am MCP-Knopf
    property string searchShortcutText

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
    signal themeToggleRequested()
    signal mcpToggleRequested()
    signal settingsRequested()
    signal aboutRequested()
    signal leaveRequested()             // die Tastatur gehört wieder dem Terminal

    // --- Befehlssuche ----------------------------------------------------------------------
    readonly property bool paletteOpen: cmdPopup.visible
    readonly property Item searchField: cmdBar
    // Explizit öffnen (nicht nur über onActiveFocusChanged) — sonst bleibt die Palette tot, wenn das
    // Feld nach einem Befehl noch den Fokus hat.
    function openPalette() { cmdInput.forceActiveFocus(); cmdInput.selectAll(); cmdPopup.openFor() }

    // Gleiche Adresse wie window.icon in Main.qml. Der Wächter test_icons erfasst Aufrufe
    // von icon und iconSrc; darum dieser Name und kein anderer.
    function iconSrc(name) { return "qrc:/icons/" + name + ".svg" }

    // Feste Höhe: das innen mit anchors.fill verankerte RowLayout liefert
    // sonst keine implizite Höhe, die ToolBar würde auf 0 kollabieren.
    height: 44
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
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.right: updateHint.visible ? updateHint.left : parent.right
        anchors.rightMargin: updateHint.visible ? 6 : 0
        clip: true
    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 8
        anchors.rightMargin: updateHint.visible ? 0 : 8
        spacing: 3

        IconToolButton {
            icon.source: bar.iconSrc("plus")
            tip: qsTr("Neue Session: %1").arg(bar.newTypeLabel)
            onClicked: bar.newSessionRequested()
        }
        IconToolButton {
            icon.source: bar.iconSrc("caret-down")
            icon.width: 14; icon.height: 14
            implicitWidth: 22
            tip: qsTr("Session-Typ wählen")
            onClicked: bar.typeMenuRequested(this)
        }

        ToolSeparator {}

        IconToolButton {
            icon.source: bar.iconSrc("plugs")
            tip: qsTr("Neue SSH-Verbindung …")
            onClicked: bar.sshRequested()
        }
        IconToolButton {
            icon.source: bar.iconSrc("usb")
            tip: qsTr("Neue serielle Verbindung …")
            onClicked: bar.serialRequested()
        }
        IconToolButton {
            icon.source: bar.iconSrc("bookmark")
            tip: qsTr("Verbindungen verwalten …")
            onClicked: bar.connectionsRequested()
        }
        IconToolButton {
            icon.source: bar.iconSrc("key")
            active: bar.vaultUnlocked
            tip: qsTr("Secrets-Vault …")
            onClicked: bar.vaultRequested()
        }

        ToolSeparator {}

        IconToolButton {
            icon.source: bar.iconSrc("x")
            objectName: "tbCloseSession"
            tip: qsTr("Session schließen")
            enabled: bar.hasSession && !bar.overviewOpen
            onClicked: bar.closeRequested()
        }

        ToolSeparator {}

        IconToolButton {
            icon.source: bar.iconSrc("split-h")
            objectName: "tbSplitH"
            tip: qsTr("Nebeneinander teilen")
            enabled: !bar.overviewOpen
            onClicked: bar.splitRequested(Qt.Horizontal)
        }
        IconToolButton {
            icon.source: bar.iconSrc("split-v")
            objectName: "tbSplitV"
            tip: qsTr("Untereinander teilen")
            enabled: !bar.overviewOpen
            onClicked: bar.splitRequested(Qt.Vertical)
        }

        ToolSeparator {}

        IconToolButton {
            objectName: "tbBroadcast"
            icon.source: bar.iconSrc("broadcast-input")
            enabled: !bar.overviewOpen
            active: bar.broadcastOn
            tip: bar.broadcastOn ? qsTr("Broadcast-Eingabe: an (an alle Sessions)")
                                       : qsTr("Eingabe an alle Sessions (Broadcast)")
            onClicked: bar.broadcastToggleRequested()
        }

        Item { Layout.fillWidth: true }   // linker Abstandhalter (zentriert das Feld)

        // --- Dauerhaftes Such-/Befehlsfeld (VSCode-Stil) -----------------
        // Immer sichtbar; bei Fokus (Klick oder Strg/Cmd+K) klappt darunter
        // die Befehlsliste (cmdPopup) auf. Tippen filtert, ↑/↓ wählt, Enter führt aus.
        Rectangle {
            id: cmdBar
            Layout.preferredWidth: 340
            Layout.maximumWidth: 340
            // Darf schmaler werden, damit die Knöpfe rechts neben dem Update-Hinweis
            // Platz behalten (sonst schnitte die Leiste sie bei 1100 px ab).
            Layout.minimumWidth: 140
            Layout.fillWidth: true
            Layout.preferredHeight: 28
            Layout.alignment: Qt.AlignVCenter
            radius: 6
            color: Theme.bgMain
            border.color: cmdInput.activeFocus ? Theme.accent : Theme.border
            border.width: 1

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
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignVCenter
                    placeholderText: qsTr("Befehl suchen …")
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
                    Keys.onEscapePressed: { cmdPopup.close(); bar.leaveRequested() }
                }

                // Tastenkürzel-Hinweis.
                Text {
                    textFormat: Text.PlainText
                    text: Qt.platform.os === "osx" ? "⌘K" : "Ctrl+K"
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
                width: 420
                padding: 4
                focus: false           // Textfeld behält den Fokus
                // Ein Klick daneben schließt sie, bevor er wirkt; ein neues Fenster aus der
                // Werkzeugleiste bekommt so weiter die Tastatur.
                closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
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
                    if (cmdList.currentIndex < 0 || cmdList.currentIndex >= filtered.length) return
                    var cmd = filtered[cmdList.currentIndex]
                    // Stammt die Liste noch aus der Zeit vor der Übersicht, gilt sie nicht.
                    if (bar.overviewOpen && !cmd.forOverview) { openFor(); return }
                    // In dieser Reihenfolge: Bei geschlossener Liste öffnet jede Textänderung sie neu.
                    cmdInput.text = ""
                    close()
                    // Fokus zurück ins Terminal → Feld-Status ist sauber „unfokussiert",
                    // sodass das nächste Cmd+K / der nächste Klick zuverlässig öffnet.
                    bar.leaveRequested()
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

        Item { Layout.fillWidth: true }   // rechter Abstandhalter (zentriert das Feld)

        IconToolButton {
            icon.source: Theme.dark ? bar.iconSrc("sun") : bar.iconSrc("moon")
            tip: Theme.dark ? qsTr("Helles Design") : qsTr("Dunkles Design")
            onClicked: bar.themeToggleRequested()
        }
        IconToolButton {
            icon.source: bar.iconSrc("broadcast")
            active: bar.mcpListening
            tip: bar.mcpListening ? qsTr("MCP-Server: an (%1:%2)").arg(bar.mcpAddress).arg(bar.mcpPort)
                               : qsTr("MCP-Server: aus")
            onClicked: bar.mcpToggleRequested()
        }
        IconToolButton {
            icon.source: bar.iconSrc("gear")
            tip: qsTr("Einstellungen …")
            onClicked: bar.settingsRequested()
        }
        IconToolButton {
            icon.source: bar.iconSrc("info")
            tip: qsTr("Über QTmux")
            onClicked: bar.aboutRequested()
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
        anchors.right: parent.right
        anchors.rightMargin: 8
        anchors.verticalCenter: parent.verticalCenter
    }
}
