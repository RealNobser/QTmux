pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QTmux

// „Projekteinstellungen“ (QTMUX-187): ein Prüfschritt. Der Dialog legt die Seite für jeden Schritt neu an;
// Felder lesen den Entwurf darum nur beim Entstehen und schreiben danach hinein.
ColumnLayout {
    id: page
    required property var host
    required property string stepId
    readonly property ProjectDraft draft: host.draft
    readonly property var step: draft.rev >= 0 ? draft.step(stepId) : null
    readonly property bool review: step !== null && step.kind === "review"
    readonly property string wanted: draft.rev >= 0 ? draft.profileOf(step) : ""
    readonly property string instructions: step ? step.instructions : ""
    readonly property bool blank: instructions.trim().length === 0
    readonly property int number: draft.rev >= 0 ? draft.numberOf(stepId) : 0
    readonly property int total: draft.rev >= 0 ? draft.liveSteps().length : 0
    readonly property int most: draft.limits.instructions || 2000
    readonly property bool holdsTyped: host.typedProfile && host.newFor === stepId
    readonly property string stepName: step ? step.name.trim() : ""
    spacing: 12

    function focusFirst(select) {
        nameField.forceActiveFocus(Qt.TabFocusReason)
        if (select) nameField.selectAll()
    }

    function createProfile() { createBox.create() }

    Text {
        objectName: "stepTitle"
        textFormat: Text.PlainText
        Layout.fillWidth: true
        text: qsTr("Prüfschritt %1 von %2").arg(page.number).arg(page.total)
        color: Theme.textBright
        font.pixelSize: 14
        font.bold: true
    }
    GridLayout {
        Layout.fillWidth: true
        columns: page.width >= kindPart.implicitWidth + 172 ? 2 : 1
        columnSpacing: 12
        rowSpacing: 12
        ColumnLayout {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignTop
            spacing: 4
            Text { textFormat: Text.PlainText; Layout.fillWidth: true; wrapMode: Text.Wrap; text: qsTr("Name"); color: Theme.muted; font.pixelSize: 12 }
            DialogField {
                id: nameField
                objectName: "stepName"
                Layout.fillWidth: true
                maximumLength: page.draft.limits.name || 120
                faulty: nameError.text.length > 0
                Accessible.name: qsTr("Name")
                Accessible.description: nameError.text
                Component.onCompleted: text = page.step ? page.step.name : ""
                onTextEdited: page.draft.setStep(page.stepId, "name", text)
            }
            Text {
                id: nameError
                objectName: "stepNameError"
                textFormat: Text.PlainText
                visible: text.length > 0
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: page.host.errorAt("step", page.stepId, "name")
                color: Theme.danger
                font.pixelSize: 12
            }
        }
        ColumnLayout {
            id: kindPart
            Layout.alignment: Qt.AlignTop
            spacing: 4
            Text { textFormat: Text.PlainText; text: qsTr("Art"); color: Theme.muted; font.pixelSize: 12 }
            KindSwitch {
                objectName: "stepKind"
                accessibleName: qsTr("Art")
                model: page.host.kinds
                currentId: page.step ? page.step.kind : ""
                onActivated: (id) => { if (id === "test") page.host.dropTyped(page.stepId); page.draft.setKind(page.stepId, id); page.host.creating = page.holdsTyped }
            }
        }
    }

    // --- Wer das Review machen darf ---
    ColumnLayout {
        visible: page.review
        Layout.fillWidth: true
        spacing: 4
        Text { textFormat: Text.PlainText; Layout.fillWidth: true; wrapMode: Text.Wrap; text: qsTr("Wer das Review machen darf"); color: Theme.muted; font.pixelSize: 12 }
        AppComboBox {
            id: profileBox
            objectName: "stepProfile"
            Layout.fillWidth: true
            Layout.preferredWidth: 160          // der längste Eintrag darf den Dialog nicht breiter machen
            implicitHeight: 28
            leftPadding: 8
            fieldColor: Theme.bgMain
            textRole: "title"
            subRole: "sub"
            Accessible.name: qsTr("Wer das Review machen darf")
            // Über Text verglichen: Beim Tippen in der Anweisung bleibt die Liste dieselbe.
            readonly property string content: JSON.stringify(page.review ? page.host.profileOptions(page.wanted) : [])
            readonly property var options: JSON.parse(content)
            model: options
            function sync() { currentIndex = options.findIndex(o => o.id === page.wanted) }
            onOptionsChanged: Qt.callLater(sync)
            Component.onCompleted: sync()
            Connections { target: page; function onWantedChanged() { profileBox.sync() } }
            onActivated: (i) => {
                const o = options[i]
                if (o.id !== "+") { page.host.creating = page.holdsTyped; page.draft.setStep(page.stepId, "profile", o.id); return }
                sync()
                if (page.host.beginCreating(page.stepId)) createBox.begin()
            }
        }
        Text {
            objectName: "stepProfileAbout"
            textFormat: Text.PlainText
            readonly property bool missing: page.wanted.startsWith("missing:")
            readonly property var chosen: profileBox.options.find(o => o.id === page.wanted)
            visible: page.wanted.length > 0
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: missing ? page.host.fill(qsTr("Verlangt das Prüfprofil „%1“, das es im Projekt nicht gibt."), [page.host.profileLabel(page.wanted)])
                          : chosen ? chosen.sub : ""
            color: missing ? Theme.warn : Theme.muted
            font.pixelSize: 12
        }
        ProfileCreateBox {
            id: createBox
            objectName: "profileCreateBox"
            Layout.fillWidth: true
            Layout.topMargin: 4
            visible: page.host.creating
            host: page.host
            onCreated: (id) => {
                page.draft.setStep(page.stepId, "profile", id)
                page.host.endCreating()
            }
        }
        Connections {
            target: page.host
            function onCreatingEnded() { profileBox.forceActiveFocus(Qt.TabFocusReason) }
        }
    }

    // --- Prüfanweisung ---
    ColumnLayout {
        Layout.fillWidth: true
        spacing: 4
        Text {
            textFormat: Text.PlainText
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("Prüfanweisung: was zu tun ist und wann der Schritt bestanden ist")
            color: Theme.muted
            font.pixelSize: 12
        }
        DialogTextArea {
            objectName: "stepInstructions"
            Layout.fillWidth: true
            Layout.preferredHeight: page.review ? 76 : 112
            maximumLength: page.most
            faulty: instructionsError.text.length > 0
            accessibleName: qsTr("Prüfanweisung: was zu tun ist und wann der Schritt bestanden ist")
            value: page.instructions
            onEdited: (t) => page.draft.setStep(page.stepId, "instructions", t)
            onSubmitted: page.host.main()
        }
        Text {
            id: instructionsError
            objectName: "stepInstructionsError"
            textFormat: Text.PlainText
            visible: text.length > 0
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: page.host.errorAt("step", page.stepId, "instructions")
            color: Theme.danger
            font.pixelSize: 12
        }
        GridLayout {
            Layout.fillWidth: true
            // Bleibt neben „Vorlage einsetzen“ kaum Platz für den Satz, steht der Knopf darunter.
            columns: template.visible && page.width < template.implicitWidth + 180 ? 1 : 3
            columnSpacing: 8
            rowSpacing: 4
            Text {
                objectName: "instructionsHint"
                textFormat: Text.PlainText
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: page.blank ? qsTr("Ohne Prüfanweisung prüft der Agent nach eigenem Ermessen.")
                                 : qsTr("Geht wörtlich an den Agenten, der prüft.")
                color: page.blank ? Theme.warn : Theme.muted
                font.pixelSize: 12
            }
            Text {
                objectName: "instructionsCount"
                textFormat: Text.PlainText
                visible: page.instructions.length >= page.most - 200
                text: qsTr("%1 von %2 Zeichen").arg(page.instructions.length).arg(page.most)
                color: page.instructions.length >= page.most ? Theme.warn : Theme.muted
                font.pixelSize: 12
            }
            UpdateButton {
                id: template
                objectName: "useTemplate"
                visible: page.blank
                role: "InText"
                singleHeight: 20
                font.pixelSize: 12
                text: qsTr("Vorlage einsetzen")
                onClicked: {
                    page.host.restFocus()       // der Knopf verschwindet gleich
                    page.draft.setStep(page.stepId, "instructions", page.review
                        ? qsTr("Nur die Änderung dieses Commits lesen. Beanstanden: fehlende Fehlerbehandlung, ungeprüfte Eingaben von außen, Texte ohne Übersetzung.")
                        : qsTr("Alle Tests im Release-Bau ausführen. Bestanden nur, wenn kein Test fehlschlägt und keiner übersprungen wurde. Zahl der Tests im Befund nennen."))
                    page.host.focusIn("stepInstructions")
                }
            }
        }
    }

    CheckerList {
        Layout.fillWidth: true
        host: page.host
        step: page.step
    }

    // --- Verschieben, Entfernen ---
    Flow {
        id: actions
        Layout.fillWidth: true
        spacing: 8
        // Am Ende der Kette sperrt sich der Knopf unter dem Fokus; dann übernimmt der andere.
        function shift(button, other, by) {
            const ring = button.visualFocus ? Qt.TabFocusReason : Qt.OtherFocusReason, had = button.activeFocus
            const at = page.number + by
            if (had && (at <= 1 || at >= page.total)) page.host.restFocus()
            page.host.moveStep(page.stepId, by)
            if (had) (button.enabled ? button : other).forceActiveFocus(ring)
        }
        UpdateButton {
            id: up
            objectName: "stepUp"
            singleHeight: 28
            enabled: page.number > 1
            text: qsTr("Nach vorn")
            Accessible.name: page.host.fill(qsTr("%1 nach vorn"), [page.stepName])
            onClicked: actions.shift(up, down, -1)
        }
        UpdateButton {
            id: down
            objectName: "stepDown"
            singleHeight: 28
            enabled: page.number > 0 && page.number < page.total
            text: qsTr("Nach hinten")
            Accessible.name: page.host.fill(qsTr("%1 nach hinten"), [page.stepName])
            onClicked: actions.shift(down, up, 1)
        }
        Item {   // „Entfernen“ steht rechts, solange alle drei in eine Zeile passen
            width: Math.max(0, actions.width - up.width - down.width - remove.width - 3 * actions.spacing)
            height: 1
            visible: width > 0
        }
        UpdateButton {
            id: remove
            objectName: "stepRemove"
            singleHeight: 28
            enabled: !page.host.settling        // ein Doppelklick nähme sonst den nächsten Schritt mit
            text: qsTr("Entfernen")
            Accessible.name: page.host.fill(qsTr("%1 entfernen"), [page.stepName])
            onClicked: page.host.removeStep(page.stepId)
        }
    }
}
