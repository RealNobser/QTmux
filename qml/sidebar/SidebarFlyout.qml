pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QTmux

// Hover-Flyout einer eingeklappten Kachel (Design 2a, D3): Titel, Nummer, Verzeichnis, Zustand
// als Text, Pane-Zahl, Gruppe, Vorhersage der Wiederherstellung (QTMUX-166). Lage, Öffnen und
// Schließen bestimmt die Kachel (SidebarTile.qml); hier steht nur die Anzeige
// (QTMUX-167, Stufe 2, Tranche 4).
Popup {
    id: flyout
    // --- Eingänge aus der Kachel ------------------------------------------------------------
    property string title: ""
    property string prettyDir: ""
    property bool attention: false
    property int aggState: 0
    property int alert: 0               // SessionModel.Alert
    property string alertText: ""       // Meldezustände aller Panes
    property int activeSid: -1
    property int paneN: 0
    property string group: ""
    property color groupColor: Theme.textDim
    property string monoFamily: ""
    // QTMUX-167: „Projekt: {Name}“, mit Rolle „Projekt: {Name} · {Rolle}“; leer = keine Zeile.
    property string projectLine: ""
    // QTMUX-187: Prüfschritte des Auftrags, ohne Aufklapper: Das Flyout schließt, sobald die Maus die Kachel verlässt.
    property var steps: []
    property string moreSteps: ""
    // Zeitabhängige Auskünfte; je Takt neu gefragt (Funktionen aus Main.qml über die Kachel).
    property var stateText: function(sid) { return "" }
    property var restorePrediction: function(sid) { return 0 }
    property var restoreReason: function(prediction) { return "" }

    width: steps.length > 0 ? 320 : 250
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
            SidebarStateSign {
                // Im Layout zählen die implicit-Werte.
                implicitWidth: flyout.alert > 0 ? 12 : 8; implicitHeight: implicitWidth
                Layout.alignment: Qt.AlignVCenter
                dotSize: 8
                pulses: false
                alert: flyout.alert
                attention: flyout.attention
                aggState: flyout.aggState
            }
            Text {
                textFormat: Text.PlainText
                text: flyout.title
                color: Theme.textBright
                font.pixelSize: 13
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
            Text {
                textFormat: Text.PlainText
                text: flyout.activeSid >= 0 ? "#" + flyout.activeSid : ""
                color: Theme.textDim
                font.pixelSize: 10
                font.family: flyout.monoFamily
            }
        }
        Text {
            textFormat: Text.PlainText
            visible: text.length > 0
            text: flyout.prettyDir
            color: Theme.textDim
            font.pixelSize: 11
            elide: Text.ElideLeft
            Layout.fillWidth: true
        }
        Text {
            textFormat: Text.PlainText
            visible: text.length > 0
            // Zustand steht als TEXT da, nicht nur als Punktfarbe
            // (D4: kein Informationsverlust allein über Farbe).
            // `flyout.tick` ist der Anker, der die Dauer weiterzählt.
            text: flyout.tick >= 0 ? flyout.stateText(flyout.activeSid) : ""
            color: Theme.textDim
            font.pixelSize: 11
            Layout.fillWidth: true
        }
        Text {
            objectName: "flyoutAlerts"
            textFormat: Text.PlainText
            visible: text.length > 0
            text: flyout.alertText
            color: flyout.alert === 3 ? Theme.danger : Theme.warn
            font.pixelSize: 11
            Layout.fillWidth: true
        }
        Text {
            textFormat: Text.PlainText
            visible: flyout.paneN > 1
            text: qsTr("%1 Panes").arg(flyout.paneN)
            color: Theme.textDim
            font.pixelSize: 11
        }
        Text {
            textFormat: Text.PlainText
            objectName: "projectLine"
            visible: text.length > 0
            text: flyout.projectLine
            color: Theme.textDim
            font.pixelSize: 11
            elide: Text.ElideRight
            Layout.fillWidth: true
        }
        TaskChecks {
            objectName: "flyoutChecks"
            visible: flyout.steps.length > 0
            Layout.fillWidth: true
            Layout.topMargin: 2
            steps: flyout.steps
            expandable: false
            subColor: Theme.textDim
            spacing: 3
        }
        Text {
            textFormat: Text.PlainText
            visible: text.length > 0
            text: flyout.moreSteps
            color: Theme.textDim
            font.pixelSize: 11
        }
        Text {
            textFormat: Text.PlainText
            visible: flyout.group.length > 0
            text: qsTr("Gruppe: %1").arg(flyout.group)
            color: flyout.groupColor
            font.pixelSize: 11
        }
        // QTMUX-166: Käme der Agent dieser Sitzung nach einem
        // Neustart mit genau seinem Gespräch zurück? `flyout.tick`
        // hält die Auskunft frisch, solange das Flyout offen ist.
        Text {
            textFormat: Text.PlainText
            readonly property int prediction:
                flyout.tick >= 0 && flyout.opened ? flyout.restorePrediction(flyout.activeSid) : 0
            visible: prediction !== 0 && prediction !== 7
            text: prediction === 1 ? qsTr("Exakt wiederherstellbar")
                                   : qsTr("Nicht exakt wiederherstellbar")
            color: prediction === 1 ? Theme.textDim : Theme.warn
            font.pixelSize: 11
            Layout.fillWidth: true
        }
        Text {
            textFormat: Text.PlainText
            readonly property int prediction:
                flyout.tick >= 0 && flyout.opened ? flyout.restorePrediction(flyout.activeSid) : 0
            visible: text.length > 0
            text: flyout.restoreReason(prediction)
            color: Theme.textDim
            font.pixelSize: 11
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }
    }
}
