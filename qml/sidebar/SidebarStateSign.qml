import QtQuick
import QtQuick.Controls.impl
import QTmux

// Zustand eines Fensters an seiner Kachel (QTMUX-204): „Fehler“, „wartet“ und „steht still“ tragen dasselbe Zeichen
// wie in der Statusleiste, alles andere ist ein farbiger Punkt. Welcher Zustand gilt, sagt der Kern
// (`SessionModel::alertFor`: Fehler vor wartet vor steht still).
// 🔑 Das Zeichen geht auch dem blauen Punkt („fordert Aufmerksamkeit“) vor. Ob es pulst, sagt ebenfalls der Kern
// (`alertPulses` in core/SessionAlert.h).
Item {
    id: sign
    property int alert: 0               // SessionModel.Alert: 0 nichts, 1 steht still, 2 wartet, 3 Fehler
    property bool attention: false
    property int aggState: 0            // 0 Start, 1 läuft, 2 wartet, 3 Fehler, 4 zu
    property real dotSize: 10
    property color dotRim: "transparent"
    property bool pulses: false
    readonly property string iconName: sign.alert === 3 ? "x-circle-bold" : sign.alert === 2 ? "chat-circle-bold"
                                     : sign.alert === 1 ? "pause-circle-bold" : ''

    Rectangle {
        objectName: "stateDot"
        visible: sign.alert === 0
        anchors.centerIn: parent
        width: sign.dotSize; height: sign.dotSize; radius: sign.dotSize / 2
        color: sign.attention ? Theme.accent
             : sign.aggState === 1 ? Theme.ok
             : sign.aggState === 2 ? Theme.warn
             : sign.aggState === 3 ? Theme.danger
             : sign.aggState === 4 ? Theme.muted
             : Theme.textDim
        border.width: sign.dotRim.a > 0 ? 1.5 : 0
        border.color: sign.dotRim
    }
    IconImage {
        objectName: "stateIcon"
        visible: sign.alert > 0
        anchors.centerIn: parent
        width: 12; height: 12
        source: sign.iconName.length > 0 ? "qrc:/icons/" + sign.iconName + ".svg" : ""
        sourceSize.width: 12
        sourceSize.height: 12
        color: sign.alert === 3 ? Theme.danger : Theme.warn
    }
    SequentialAnimation on opacity {
        // Nur, was zu sehen ist: Jede Kachel hat zwei davon, breit und eingeklappt.
        running: sign.pulses && sign.visible && !App.reduceMotion
        loops: Animation.Infinite
        alwaysRunToEnd: true
        NumberAnimation { to: 0.3; duration: 600 }
        NumberAnimation { to: 1.0; duration: 600 }
        // Ziel beim Namen: Eine Animation hat kein `parent` (QTMUX-174).
        onStopped: sign.opacity = 1.0
    }
}
