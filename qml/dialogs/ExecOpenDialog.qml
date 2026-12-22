import QtQuick
import QtQuick.Controls.Basic
import QTmux

// Rückfrage vor dem Öffnen einer ausführbaren Datei (QTMUX-151). Der Pfad stammt aus der Ausgabe
// im Terminal; ohne Rückfrage startete ein Strg-/Cmd-Klick das Programm sofort.
//
// Die Vorgabe ist ABBRECHEN: `Dialog.Open` zählt in AppDialog nicht als Bestätigen-Knopf, Enter
// bestätigt also nicht, und `onEnterPressed` lehnt ausdrücklich ab. Es gibt bewusst kein „nicht
// mehr fragen“. Gezeigt wird der vollständige Pfad, umbrochen statt gekürzt.
AppDialog {
    id: dlg
    width: 460
    property string path: ""
    title: qsTr("Ausführbare Datei öffnen?")
    standardButtons: Dialog.Open | Dialog.Cancel

    ownEnter: true
    enterIsSafe: true   // Enter lehnt ab
    onEnterPressed: dlg.reject()

    Column {
        width: 420
        spacing: 10
        Label {
            width: parent.width
            wrapMode: Text.WordWrap
            color: Theme.textBright
            text: qsTr("Diese Datei kann beim Öffnen ein Programm starten. Der Pfad stammt aus der Ausgabe im Terminal:")
        }
        Label {
            textFormat: Text.PlainText
            objectName: "pathLabel"
            width: parent.width
            wrapMode: Text.WrapAnywhere
            color: Theme.textBright
            font.bold: true
            text: dlg.path
        }
        Label {
            width: parent.width
            wrapMode: Text.WordWrap
            color: Theme.textBright
            text: qsTr("Öffnen Sie sie nur, wenn Sie der Datei vertrauen.")
        }
    }

    // Der Dialog entsteht aus einem Klick; der zweite Klick derselben Geste darf „Öffnen“ nicht treffen.
    // Darum ist es nach jedem Öffnen kurz gesperrt. Abbrechen, Enter und Esc gelten sofort.
    // Absichtlich ohne die Sperrzeit von AppDialog: Der Schutz soll für sich stehen.
    Timer {
        id: openLock
        objectName: "openLock"
        interval: Math.max(500, Application.styleHints.mouseDoubleClickInterval + 100)
        onTriggered: dlg.standardButton(Dialog.Open).enabled = true
    }
    onAboutToShow: {
        dlg.standardButton(Dialog.Open).enabled = false
        openLock.restart()
    }
}
