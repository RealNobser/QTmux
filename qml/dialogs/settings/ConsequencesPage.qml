pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QTmux

// „Folgen vor dem Speichern“ (QTMUX-187). Arten und Werte liefert der Kern (`core/ProjectDraft.h`), die Sätze
// stehen hier. 🔑 Eine Folge unbekannter Art fällt nicht weg: Sie steht mit einem allgemeinen Satz da.
ColumnLayout {
    id: page
    required property var host
    property var list: []               // `consequences` aus `plan`
    spacing: 12

    function headline(c) {
        const steps = host.quoted(c.steps || [])
        switch (c.kind) {
        case "chain-emptied": return qsTr("Künftig wird nichts mehr geprüft. Jede Arbeit gilt mit der Fertigmeldung als freigegeben.")
        case "agent-releases": return qsTr("Künftig gibt ein Agent die Auslieferung frei, nicht mehr Sie.")
        case "approved-now": return qsTr("Sofort freigegeben, weil ein offener Prüfschritt wegfällt")
        case "flag-dropped": return qsTr("Verlieren eine Beanstandung, ohne dass nachgebessert wurde")
        case "back-to-review": return qsTr("Gehen zurück zur Prüfung")
        case "back-to-rework": return qsTr("Gehen in die Nachbesserung, weil eine frühere Beanstandung wieder gilt")
        case "unstaffed": return qsTr("Bleiben an einem Prüfschritt ohne Prüfer stehen")
        case "verdicts-unused":
            return steps.length > 0 ? host.fill(qsTr("Haben Urteile oder Ausnahmen zu %1, die nicht mehr zählen"), [steps])
                                    : qsTr("Haben Urteile oder Ausnahmen, die nicht mehr zählen")
        case "release-changed": return qsTr("Über ihre Auslieferung entscheidet jemand anderes")
        case "profile-left-behind":
            return host.fill(qsTr("Diese Prüfer der Familie behalten das alte Prüfprofil statt „%1“, weil ein anderes Projekt es auch führt: %2."), [c.name, host.people(c.sessions)])
        case "profile-joined":
            // Ohne Namen: Der Schritt verlangt danach kein Prüfprofil mehr, oder er ist ein Test geworden.
            if (!c.name) return host.fill(qsTr("Auch diese Sitzungen dürfen danach über %1 urteilen: %2."), [steps, host.people(c.sessions)])
            return host.fill(qsTr("Auch diese Prüfer dürfen danach über %1 urteilen, weil sie das Prüfprofil „%2“ tragen: %3."), [steps, c.name, host.people(c.sessions)])
        case "request-dropped": return qsTr("Haben eine erbetene Ausnahme, die sich damit erledigt")
        case "step-stays-passed":
            return c.count === 1 ? host.fill(qsTr("„%1“ ist bei 1 Auftrag schon bestanden oder ausgenommen und wird nicht wiederholt."), [c.name])
                                 : host.fill(qsTr("„%1“ ist bei %2 Aufträgen schon bestanden oder ausgenommen und wird nicht wiederholt."), [c.name, c.count])
        case "human-releases": return qsTr("Die Auslieferung geben künftig nur noch Sie frei.")
        case "step-without-checker": return host.fill(qsTr("Der Prüfschritt „%1“ hat danach keinen Prüfer. Jeder Auftrag bleibt daran stehen."), [c.name])
        case "profile-removed":
            return c.count === 0 ? host.fill(qsTr("Das Prüfprofil „%1“ fällt weg."), [c.name])
                                 : host.fill(qsTr("Das Prüfprofil „%1“ fällt weg. Reviewer, die es noch tragen: %2."), [c.name, c.count])
        case "texts-apply-next": return qsTr("Neue Namen und Prüfanweisungen gelten ab dem nächsten Urteil. Schon gefällte Urteile bleiben gültig.")
        }
        return qsTr("Diese Änderung hat eine weitere Folge, die dieses Fenster nicht genauer nennen kann.")
    }

    ColumnLayout {
        Layout.fillWidth: true
        spacing: 0
        Text {
            objectName: "planTitle"
            textFormat: Text.PlainText
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("Folgen vor dem Speichern")
            color: Theme.textBright
            font.pixelSize: 14
            font.bold: true
        }
        Text {
            textFormat: Text.PlainText
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("Noch ist nichts gespeichert. Das ändert sich, wenn Sie speichern:")
            color: Theme.muted
            font.pixelSize: 13
        }
    }
    Text {
        objectName: "planHarmless"
        textFormat: Text.PlainText
        visible: page.list.length === 0 && page.host.line === "none"
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        text: qsTr("Offene Aufträge sind nicht betroffen.")
        color: Theme.textBright
        font.pixelSize: 13
    }
    Repeater {
        model: page.list
        delegate: NoticeBox {
            id: box
            objectName: "consequence-" + modelData.kind
            required property var modelData
            readonly property string sentence: page.headline(modelData)
            readonly property var tasks: modelData.tasks || []
            property bool open: false
            Layout.fillWidth: true
            level: modelData.weight === "severe" ? "severe" : modelData.weight === "info" ? "info" : "warn"
            // Auskünfte ohne Gewicht, darum nicht fett.
            title: level === "info" ? "" : sentence
            text: level === "info" ? sentence : ""
            count: tasks.length
            ColumnLayout {
                visible: box.tasks.length > 0
                Layout.fillWidth: true
                spacing: 4
                Repeater {
                    // Vier stehen alle da; „und 1 weiteren“ sparte keine Zeile.
                    model: box.open || box.tasks.length <= 4 ? box.tasks : box.tasks.slice(0, 3)
                    delegate: RowLayout {
                        id: task
                        objectName: "consequenceTask"
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: 6
                        Text {
                            textFormat: Text.PlainText
                            Layout.alignment: Qt.AlignTop
                            text: task.modelData.label
                            color: Theme.textBright
                            font.family: page.host.monoFamily
                            font.pixelSize: 12
                        }
                        Text {
                            textFormat: Text.PlainText
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            text: task.modelData.title
                            color: Theme.textBright
                            font.pixelSize: 13
                        }
                    }
                }
                UpdateButton {
                    objectName: "consequenceMore"
                    visible: !box.open && box.tasks.length > 4
                    role: "InText"
                    singleHeight: 24
                    Layout.fillWidth: true
                    Layout.maximumWidth: Math.ceil(implicitWidth)
                    wrapText: true
                    text: qsTr("und %1 weitere zeigen").arg(box.tasks.length - 3)
                    onClicked: { page.host.focusBack(); box.open = true }
                }
            }
        }
    }
}
