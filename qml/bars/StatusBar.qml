import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QTmux

// Statusleiste unten (Design 1a, Teil B).
// Zweck: Zustände, die vorher nur in Menüs standen, dauerhaft ablesbar machen —
// und per Klick umschaltbar. Damit können die entsprechenden Menü-Umschalter in
// Stufe 4 verschwinden, ohne dass Funktion verloren geht.
//
// Die Leiste zeigt nur und meldet: Zustand, Menüs, Dialoge und Modellaufrufe bleiben in Main.qml, das sie in
// EINEM Block verdrahtet (QTMUX-204, wie qml/sidebar/Sidebar.qml).
Rectangle {
    id: bar

    // --- Eingänge aus Main.qml -------------------------------------------------------------
    property string monoFamily
    // Aktive Sitzung; activeSid < 0 = keine. Der Laufzustand ist der ungünstigste ihres Fensters.
    property int activeSid: -1
    property string activeTitle
    property string activeDir           // gekürzt, wie es dasteht
    property int activeRunState: 0
    property bool activeAttention: false
    property string gridText            // „Spalten×Zeilen“; leer = keine Größe bekannt
    property int sessionCount: 0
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
    // Schon verdrahtet, noch nicht gezeigt (Entwurf docs/design/kleines-fenster/README.md):
    property string activePath          // ganzer Pfad für Tooltip und Mehr-Menü
    property var activeStateText: function() { return "" }   // Zustand in Worten, hängt an der Uhr
    property int decisionCount: 0       // „Wartet auf Sie“

    // --- Handlungen (Main.qml entscheidet) -------------------------------------------------
    signal sessionRequested()           // Tastatur ins Terminal
    signal restoreReportRequested()
    signal mcpToggleRequested()
    signal mcpSettingsRequested()
    signal vaultRequested()
    signal broadcastToggleRequested()
    signal themeToggleRequested()
    signal appearanceRequested()
    signal overviewRequested()          // schon verdrahtet, löst noch niemand aus

    height: visible ? 26 : 0
    color: Theme.bgSidebar

    Rectangle {   // Oberkante
        anchors.top: parent.top
        width: parent.width; height: 1
        color: Theme.border
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 6
        anchors.rightMargin: 6
        spacing: 2

        // 1) Aktive Session: Statuspunkt, #id, Titel, Arbeitsverzeichnis.
        StatusField {
            fontFamily: bar.monoFamily
            dotColor: {
                const st = bar.activeRunState
                return bar.activeAttention ? Theme.accent
                     : st === 1 ? Theme.ok : st === 2 ? Theme.warn
                     : st === 3 ? Theme.danger : st === 4 ? Theme.muted : Theme.textDim
            }
            label: {
                if (bar.activeSid < 0) return qsTr("keine Session")
                const t = "#" + bar.activeSid + "  " + bar.activeTitle
                return bar.activeDir.length > 0 ? t + "  " + bar.activeDir : t
            }
            labelColor: Theme.textBright
            tip: qsTr("Klick: Fokus ins aktive Pane")
            // Einziges Feld mit unbegrenzt langem Inhalt (Titel + Arbeitsverzeichnis) —
            // deshalb hier der Deckel. Der ToolTip zeigt weiterhin alles.
            maxLabelWidth: 440
            onClicked: bar.sessionRequested()
        }

        // 2) Zusammenfassung — Zähler nur, wenn sie etwas zu sagen haben.
        StatusField {
            fontFamily: bar.monoFamily
            clickable: false
            label: {
                let t = qsTr("%1 Sessions").arg(bar.sessionCount)
                if (bar.waitingCount > 0) t += " · " + qsTr("%1 wartet").arg(bar.waitingCount)
                if (bar.errorCount > 0)   t += " · " + qsTr("%1 Fehler").arg(bar.errorCount)
                if (bar.stalledCount > 0) t += " · " + qsTr("%1 steht still").arg(bar.stalledCount)
                return t
            }
            tip: qsTr("Sessions insgesamt, wartend, mit Fehler, stillstehend")
        }

        // 2b) Wiederherstellungsbericht (QTMUX-166): Agenten, die nicht exakt zurück
        //     sind — solange dieser Agent läuft; mit seinem Ende oder Neustart fällt
        //     der Eintrag weg. Steht unabhängig von der Hinweiszeile (Entscheid 10);
        //     ein Klick holt sie mit offener Liste zurück.
        StatusField {
            fontFamily: bar.monoFamily
            visible: bar.notExactCount > 0
            label: qsTr("%1 nicht exakt").arg(bar.notExactCount)
            labelColor: Theme.warn
            tip: qsTr("Agenten, die nach dem Start nicht mit ihrem Gespräch zurück sind. Klick zeigt die Liste.")
            onClicked: bar.restoreReportRequested()
        }

        // 3) Rastergröße des aktiven Panes (QTMUX-120). Verschwindet, wenn keine
        //    Session da ist — eine Größe ohne Terminal wäre eine Erfindung.
        StatusField {
            fontFamily: bar.monoFamily
            clickable: false
            visible: label.length > 0
            label: bar.gridText
            tip: qsTr("Rastergröße des aktiven Panes: Spalten × Zeilen")
        }

        // 4) Kodierung
        StatusField {
            fontFamily: bar.monoFamily
            clickable: false
            label: "UTF-8"
            tip: qsTr("Kodierung des Terminals")
        }

        Item { Layout.fillWidth: true }   // ab hier rechtsbündig

        // 5) MCP-Server
        StatusField {
            fontFamily: bar.monoFamily
            // Ein im Netz erreichbarer Server MUSS im Normalbild sichtbar sein
            // (QTMUX-127) — sonst merkt niemand, dass die Fernsteuerung offensteht.
            label: !bar.mcpListening ? qsTr("MCP aus")
                 : bar.mcpNetworkAccess ? qsTr("MCP LAN :%1").arg(bar.mcpPort)
                                     : qsTr("MCP :%1").arg(bar.mcpPort)
            // Amber wie „wartet" in Feld 2. Als TEXT muss warn hier >= 4,5:1 auf
            // bgSidebar UND sidebarHover halten (Vertrag in Theme.h, QTMUX-142).
            labelColor: !bar.mcpListening ? Theme.textDim
                      : bar.mcpNetworkAccess ? Theme.warn : Theme.accent
            tip: !bar.mcpListening
                 ? qsTr("Klick: MCP-Server starten · Rechtsklick: Einstellungen")
                 : (bar.mcpNetworkAccess
                    ? qsTr("Erreichbar auf %1:%2 — Anfragen brauchen ein Token.\n"
                         + "Klick: MCP-Server stoppen · Rechtsklick: Einstellungen")
                      .arg(bar.mcpAddress).arg(bar.mcpPort)
                    : qsTr("Klick: MCP-Server stoppen · Rechtsklick: Einstellungen"))
            onClicked: bar.mcpToggleRequested()
            onRightClicked: bar.mcpSettingsRequested()
        }

        // 6) Vault
        StatusField {
            fontFamily: bar.monoFamily
            label: bar.vaultUnlocked ? qsTr("Vault offen") : qsTr("Vault zu")
            labelColor: bar.vaultUnlocked ? Theme.accent : Theme.textDim
            tip: qsTr("Klick: Vault verwalten")
            onClicked: bar.vaultRequested()
            onRightClicked: bar.vaultRequested()
        }

        // 7) Broadcast-Eingabe
        StatusField {
            fontFamily: bar.monoFamily
            objectName: "sfBroadcast"
            label: qsTr("Broadcast")
            clickable: !bar.locked
            opacity: clickable ? 1.0 : 0.5
            labelColor: bar.broadcastOn ? Theme.accent : Theme.textDim
            tip: qsTr("Klick: Eingabe an alle Sessions umschalten")
            onClicked: bar.broadcastToggleRequested()
        }

        // 8) Design + Farbschema
        StatusField {
            fontFamily: bar.monoFamily
            label: (Theme.dark ? qsTr("Dunkel") : qsTr("Hell")) + " · " + bar.schemeName
            tip: qsTr("Klick: Design umschalten · Rechtsklick: Erscheinungsbild")
            onClicked: bar.themeToggleRequested()
            onRightClicked: bar.appearanceRequested()
        }
    }
}
