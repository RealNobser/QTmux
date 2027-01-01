pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QTmux

// Dialog „Rollensatz anlegen“ (QTMUX-172, Stufe 2, Tranche 6). Für ihn gibt es keinen Entwurf
// des Designers: Aufbau und Maße wie „Projekt anlegen“ (Breite 440, Innenabstand 20,
// Blockabstand 14, Felder und Knöpfe 28 px). Texte sind Vorschläge (Bericht der Tranche 6).
//
// Ablauf: Verzeichnis (Vorgabe das der aktiven Sitzung, änderbar) → Plan (`planRoleSet`) zeigen
// → erst der Hauptknopf führt aus (`executeRoleSet`). Die Fenster der Sitzungen entstehen erst
// nach der Rückkehr; der Dialog wartet auf `roleSetPlaced` und schließt erst danach.
// Ein Fehler steht im Klartext im Dialog; der Dialog selbst schließt keine Sitzung: Scheitert
// der Lauf in der Mitte oder bekommt eine Sitzung kein Fenster (Z3), nimmt der Kern zurück und
// liefert den fertigen Satz; er nennt auch, was sich nicht zurücknehmen ließ.
AppDialog {
    id: dlg

    property var setup: null
    property var prettyPath: function(p) { return p }

    property string dir: ""
    property var plan: null
    property bool busy: false
    property bool starting: false       // während des Aufrufs; der Aufbau steht schon vor seiner Rückkehr
    property string errorText: ""
    // Familie eines neuen Projekts (Stufe 5, freiwillig). Leer = keine; gewählt wird nur unter den
    // vorhandenen. Ein vorhandenes Projekt behält seine; wechseln geht nicht über den Rollensatz.
    property var families: []
    property string family: ""
    property string pendingNodeId: ""
    property string pendingName: ""
    property int pendingCount: 0

    signal chooseFolderRequested()
    signal roleSetCreated(string projectName, int count)
    signal familySetCreated(string familyName, int count)

    // 440 px; in einem schmaleren Fenster mit Rand 16 px je Seite (Q11).
    width: parent ? Math.min(440, parent.width - 32) : 440
    height: parent ? Math.min(implicitHeight, parent.height - 32) : implicitHeight
    padding: 20
    header: null
    focusTarget: dirField
    focusWaits: dlg.busy    // gerade beim Warten legen die Fenster des Laufs den Fokus ins Terminal
    standardButtons: Dialog.NoButton
    // Während auf die Fenster gewartet wird, schließt nichts den Dialog.
    closePolicy: dlg.busy ? Popup.NoAutoClose : (Popup.CloseOnEscape | Popup.CloseOnPressOutside)
    readonly property real maxBodyHeight: parent ? parent.height - 80 : 600

    // 🔑 Ein offener Dialog startet nicht neu (Menü, Palette, Kontextmenü): Beim Warten ginge sonst
    // das Ergebnis des laufenden Rollensatzes verloren, samt Fehlschlag und Rücknahme (Q4).
    // `uid`: die Sitzung, aus der heraus der Mensch anlegt (QTMUX-209). Gemerkt ist sie beim Öffnen, damit ein
    // Wechsel des Fensters danach keine andere ins Projekt nimmt.
    property string originUid: ""
    function start(startDir) { dlg.startFrom(startDir, "") }
    // `uid`: die Sitzung, aus der heraus der Mensch den Dialog öffnet; sie kommt ohne Rolle mit (QTMUX-209).
    function startFrom(startDir, uid) {
        if (dlg.busy || dlg.visible) return
        dlg.familyId = ""
        dlg.originUid = uid || ""
        dlg.errorText = ""
        dlg.family = ""
        dlg.dir = startDir || ""
        dirField.text = dlg.dir
        dlg.replan()
        dlg.open()
    }
    // Für eine Familie: nur der Meta-Coordinator. Vorgabe ist das gemeinsame Elternverzeichnis der
    // Projekte; gibt es keines, wählt der Mensch.
    property string familyId: ""
    readonly property bool forFamily: familyId.length > 0
    property string familyName: ""
    function startFamily(id) {
        if (dlg.busy || dlg.visible) return
        dlg.familyId = id
        dlg.originUid = ""
        dlg.errorText = ""
        dlg.family = ""
        const first = dlg.setup.planFamilySet(id)
        dlg.familyName = first.family || ""
        dlg.dir = first.suggestedDir || ""
        dirField.text = dlg.dir
        dlg.replan()
        dlg.open()
    }
    // Vom Ordnerdialog in Main.qml.
    function setDirectory(d) {
        dlg.dir = d
        dirField.text = d
        dlg.errorText = ""
        dlg.replan()
    }
    // Darf beim Tippen laufen: Einen Netzpfad (`//server`, `\\server`) fasst der Kern beim Planen nicht
    // an, sondern erst beim Anlegen, und sagt das in `dirNote`.
    // `keepNames`: nach einem Fehlschlag bleiben getippter Name und Kürzel stehen (Q8).
    function replan(keepNames) {
        dlg.plan = (dlg.setup && dlg.dir.length > 0)
                 ? (dlg.forFamily ? dlg.setup.planFamilySet(dlg.familyId, dlg.dir) : dlg.setup.planRoleSet(dlg.dir, dlg.originUid)) : null
        dlg.families = dlg.setup ? dlg.setup.familyNames() : []
        if (dlg.families.indexOf(dlg.family) < 0) dlg.family = ""
        familyBox.currentIndex = dlg.families.indexOf(dlg.family) + 1
        if (keepNames === true && dlg.newProject) return
        nameField.text = dlg.plan ? dlg.plan.name : ""
        shortField.text = dlg.plan ? dlg.plan.shortName : ""
    }
    readonly property bool newProject: !dlg.forFamily && dlg.plan !== null && !dlg.plan.projectExists
    readonly property bool canRun: !dlg.busy && dlg.plan !== null && dlg.plan.executable === true
                                   && (!dlg.newProject || (nameField.text.trim().length > 0
                                                           && shortField.text.trim().length > 0))
    readonly property var blocking: {
        const out = []
        const is = dlg.plan ? dlg.plan.issues : []
        for (let i = 0; i < is.length; ++i) if (is[i].blocking) out.push(is[i].text)
        return out
    }
    // Befunde einer Zeile (übersprungen oder Hinweis), als ein Satz.
    function issuesOfSlot(slot) {
        const out = []
        const is = dlg.plan ? dlg.plan.issues : []
        for (let i = 0; i < is.length; ++i)
            if (!is[i].blocking && is[i].slot === slot) out.push(is[i].text)
        return out.join(" ")
    }
    function created() {
        const ss = dlg.plan ? dlg.plan.sessions : []
        let n = 0
        for (let i = 0; i < ss.length; ++i) if (!ss[i].skipped) n++
        return n
    }

    function execute() {
        if (replanTimer.running) { replanTimer.stop(); dlg.replan(); return }
        if (!dlg.canRun || dlg.settling) return
        const name = dlg.newProject ? nameField.text.trim() : dlg.forFamily ? dlg.plan.family : dlg.plan.name
        dlg.starting = true
        const r = dlg.forFamily ? dlg.setup.executeFamilySet(dlg.familyId, dlg.plan.dir, dlg.plan.fingerprint)
                                : dlg.setup.executeRoleSet(dlg.dir, dlg.plan.fingerprint,
                                           dlg.newProject ? name : "",
                                           dlg.newProject ? shortField.text.trim() : "",
                                           dlg.newProject ? dlg.family : "", dlg.originUid)
        if (!r.ok) { dlg.starting = false; dlg.showFailure(r); return }
        dlg.errorText = ""
        dlg.pendingNodeId = dlg.forFamily ? r.familyId : r.projectId
        dlg.pendingName = name
        dlg.pendingCount = r.sessions ? r.sessions.length : 0
        dlg.busy = true
        dlg.starting = false
    }

    // Ein Weg für beide Fälle (S4): gescheitert mitten im Anlegen (gleich beim Ausführen) oder beim
    // Warten auf die Fenster. Der Satz des Kerns sagt alles, was der Mensch wissen muss: Grund, was
    // zurückgenommen ist, was bleibt (`remaining`) und was auf der Platte gilt (`onDisk`). Darum
    // zeigt der Dialog nur ihn; die Felder daneben wären eine zweite Fassung.
    function showFailure(result) {
        dlg.errorText = result.error && result.error.length > 0
                ? result.error : qsTr("Der Rollensatz ließ sich nicht vollständig anlegen.")
        dlg.replan(true)
        dlg.settle()
    }

    Connections {
        target: dlg.setup
        ignoreUnknownSignals: true
        function onRoleSetPlaced(result) {
            if (!dlg.busy || (dlg.forFamily ? result.familyId : result.projectId) !== dlg.pendingNodeId) return
            dlg.busy = false
            if (result.ok) {
                // Was der Mensch inzwischen selbst geschlossen hat, zählt nicht mit.
                const n = dlg.pendingCount - (result.closed ? result.closed.length : 0)
                if (dlg.forFamily) dlg.familySetCreated(dlg.pendingName, n)
                else dlg.roleSetCreated(dlg.pendingName, n)
                dlg.close()
            } else {
                dlg.showFailure(result)
            }
        }
    }

    Timer {
        id: replanTimer
        interval: 300
        onTriggered: dlg.replan()
    }

    // Jeder neue Plan beginnt die Sperrzeit.
    shownState: dlg.plan ? JSON.stringify([dlg.plan.fingerprint, dlg.plan.executable, dlg.plan.issues, dlg.plan.sessions]) : ""
    // Im Verzeichnisfeld zeigt Enter nur den Plan für das getippte Verzeichnis; ausgeführt
    // wird erst danach (sonst liefe ein Plan, den der Mensch nicht gesehen hat).
    ownEnter: true
    buttonArea: buttonRow
    enterWaits: dlg.busy
    enterIsSafe: dirField.activeFocus || replanTimer.running   // zeigt nur den Plan
    onEnterPressed: {
        if (dirField.activeFocus || replanTimer.running) { replanTimer.stop(); dlg.replan() }
        else dlg.execute()
    }

    contentItem: ColumnLayout {
        spacing: 14

        // Inhalt rollt, die Knopfzeile darunter bleibt stehen (S5).
        DialogBody {
            objectName: "body"
            spacing: 14

            Text {
                textFormat: Text.PlainText
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: qsTr("Rollensatz anlegen")
                color: Theme.textBright
                font.pixelSize: 15
                font.bold: true
            }
            Text {
                textFormat: Text.PlainText
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: Theme.textBright
                font.pixelSize: 13
                text: dlg.forFamily
                      ? qsTr("Legt für die Familie „%1“ den Meta-Coordinator an. Er verteilt Aufträge an die Coordinator der Projekte.").arg(dlg.familyName)
                      : qsTr("Legt für ein Verzeichnis je Rolle der Vorlage eine Sitzung mit ihrem Agenten und Modell an. Worker legt danach der Coordinator an.")
            }

            // Oben, weil die Zeile selbst weiter unten in der rollenden Liste stehen kann.
            Text {
                objectName: "extraHint"
                textFormat: Text.PlainText
                visible: dlg.plan !== null && dlg.plan.sessions.some(s => !s.skipped && s.extraArgs.length > 0)
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: Theme.warn
                font.pixelSize: 13
                text: qsTr("Mindestens eine Sitzung startet mit zusätzlichen Optionen; sie stehen unten bei der Sitzung.")
            }

            FirstSetupNote {
                objectName: "firstSetupNote"
                // Der Aufbau entsteht vor den Fenstern: Beim Warten gibt es ihn schon.
                hold: dlg.busy || dlg.starting
                visible: enforces && dlg.newProject
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                Text { textFormat: Text.PlainText; text: qsTr("Verzeichnis"); color: Theme.muted; font.pixelSize: 12 }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    DialogField {
                        id: dirField
                        objectName: "dirField"
                        Layout.fillWidth: true
                        enabled: !dlg.busy
                        focus: true
                        KeyNavigation.tab: chooseButton
                        onTextEdited: { dlg.dir = text.trim(); dlg.errorText = ""; replanTimer.restart() }
                        // Enter im Verzeichnisfeld zeigt nur den Plan; ausgeführt wird erst nach dem Ansehen.
                    }
                    UpdateButton {
                        id: chooseButton
                        objectName: "chooseButton"
                        implicitHeight: 28
                        enabled: !dlg.busy
                        text: qsTr("Auswählen …")
                        onClicked: dlg.chooseFolderRequested()
                    }
                }
            }

            // Projekt: vorhanden (nur nennen) oder neu (Name und Kürzel änderbar).
            Text {
                textFormat: Text.PlainText
                objectName: "existingText"
                visible: dlg.plan !== null && dlg.plan.projectExists
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: Theme.textBright
                font.pixelSize: 13
                text: dlg.plan ? qsTr("Das Verzeichnis gehört zum Projekt „%1“. Angelegt werden nur die Rollen, die dort noch fehlen.")
                                    .arg(dlg.plan.name) : ""
            }
            RowLayout {
                visible: dlg.newProject
                Layout.fillWidth: true
                spacing: 10
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 4
                    Text { Layout.fillWidth: true; wrapMode: Text.Wrap; textFormat: Text.PlainText; text: qsTr("Neues Projekt"); color: Theme.muted; font.pixelSize: 12 }
                    DialogField {
                        id: nameField
                        objectName: "nameField"
                        Layout.fillWidth: true
                        enabled: !dlg.busy
                    }
                }
                ColumnLayout {
                    objectName: "shortColumn"
                    // Layouts füllen als Kind von selbst die Breite; das Kürzel bleibt 64 px (Entwurf).
                    Layout.fillWidth: false
                    // Breiter nur, wenn es die Beschriftung ist (englisch „Short name“); sonst ragte das
                    // Feld über den Rand des Dialogs.
                    Layout.preferredWidth: Math.max(64, Math.ceil(shortLabel.implicitWidth))
                    spacing: 4
                    Text { id: shortLabel; textFormat: Text.PlainText; text: qsTr("Kürzel"); color: Theme.muted; font.pixelSize: 12 }
                    DialogField {
                        id: shortField
                        objectName: "shortField"
                        Layout.fillWidth: true
                        maximumLength: 4
                        enabled: !dlg.busy
                    }
                }
            }

            // Familie: nur, wenn es welche gibt. Neues Projekt: Wahl, Vorgabe „keine“. Vorhandenes: nennen.
            ColumnLayout {
                objectName: "familyRow"
                visible: dlg.newProject && dlg.families.length > 0
                Layout.fillWidth: true
                spacing: 4
                Text { textFormat: Text.PlainText; text: qsTr("Familie"); color: Theme.muted; font.pixelSize: 12 }
                AppComboBox {
                    id: familyBox
                    objectName: "familyBox"
                    Layout.fillWidth: true
                    implicitHeight: 28
                    enabled: !dlg.busy
                    textFormat: Text.PlainText
                    Accessible.name: qsTr("Familie")
                    model: [qsTr("keine")].concat(dlg.families)
                    onActivated: (i) => dlg.family = i > 0 ? dlg.families[i - 1] : ""
                }
            }
            Text {
                textFormat: Text.PlainText
                objectName: "existingFamily"
                visible: dlg.plan !== null && dlg.plan.projectExists && (dlg.plan.family || "").length > 0
                Layout.fillWidth: true
                elide: Text.ElideRight
                color: Theme.muted
                font.pixelSize: 12
                text: dlg.plan && dlg.plan.family ? qsTr("Familie: %1").arg(dlg.plan.family) : ""
            }

            // Der Plan: je Zeile Rolle, Agent, Modell; übersprungene Zeilen blass mit Grund.
            ColumnLayout {
                visible: dlg.plan !== null && dlg.plan.sessions.length > 0
                Layout.fillWidth: true
                spacing: 4
                Text { textFormat: Text.PlainText; text: qsTr("Sitzungen"); color: Theme.muted; font.pixelSize: 12 }
                ListView {
                    id: planList
                    objectName: "planList"
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(contentHeight, Math.max(80, dlg.maxBodyHeight - 360))
                    clip: true
                    interactive: contentHeight > height
                    boundsBehavior: Flickable.StopAtBounds
                    spacing: 4
                    ScrollBar.vertical: ScrollBar { policy: planList.interactive ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff }
                    model: dlg.plan ? dlg.plan.sessions : []
                    delegate: ColumnLayout {
                        id: row
                        required property var modelData
                        width: ListView.view.width - (planList.interactive ? 10 : 0)
                        spacing: 1
                        opacity: row.modelData.skipped ? 0.55 : 1.0
                        readonly property string note: dlg.issuesOfSlot(row.modelData.slot)
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6
                            Text {
                                textFormat: Text.PlainText
                                text: row.modelData.roleName
                                color: Theme.textBright
                                font.pixelSize: 13
                                font.weight: Font.DemiBold
                                font.strikeout: row.modelData.skipped
                            }
                            Text {
                                textFormat: Text.PlainText
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                                color: Theme.muted
                                font.pixelSize: 12
                                text: row.modelData.agent + "  ·  "
                                      + (row.modelData.model.length > 0 ? row.modelData.model
                                                                         : qsTr("Modell des Agenten"))
                            }
                        }
                        // 🔑 Mit Zusatzoptionen steht die ganze Startzeile da, ungekürzt: Sie können aus einer importierten
                        // Einstellungsdatei stammen und dem Agenten Rückfragen abnehmen. Ob welche dabei sind,
                        // sagt der Kern (`extraArgs`); aus der Zeile raten lässt es sich nicht.
                        Text {
                            textFormat: Text.PlainText
                            objectName: "slotLine"
                            readonly property string line: row.modelData.line || ""
                            visible: row.modelData.extraArgs.length > 0
                            Layout.fillWidth: true
                            wrapMode: Text.WrapAnywhere
                            color: Theme.warn
                            font.pixelSize: 12
                            // Eine übersprungene Zeile startet nichts; abgelehnte Optionen fehlen in `line`.
                            text: row.modelData.skipped ? qsTr("Zusätzliche Optionen: %1").arg(row.modelData.extraArgs)
                                                        : qsTr("Startet mit: %1").arg(line)
                        }
                        Text {
                            textFormat: Text.PlainText
                            objectName: "slotNote"
                            visible: text.length > 0
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            color: row.modelData.skipped ? Theme.warn : Theme.muted
                            font.pixelSize: 12
                            text: row.modelData.skipped
                                  ? qsTr("Wird übersprungen: %1").arg(row.note.length > 0 ? row.note : qsTr("ohne Angabe"))
                                  : row.note
                        }
                    }
                }
            }

            // Die Ausgangssitzung: kommt sie mit, und wenn nicht, warum.
            Text {
                objectName: "originText"
                textFormat: Text.PlainText
                readonly property var origin: dlg.plan && dlg.plan.executable === true && dlg.plan.origin ? dlg.plan.origin : ({})
                visible: text.length > 0
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: origin.joins === true ? Theme.textBright : Theme.muted
                font.pixelSize: 12
                text: origin.text || ""
            }

            // Hinweise zum ganzen Satz, die nichts verhindern (Heimatverzeichnis bei einer Familie).
            Repeater {
                model: dlg.plan ? dlg.plan.issues.filter(i => !i.blocking && i.slot < 0) : []
                delegate: Text {
                    required property var modelData
                    objectName: "planHint"
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    color: Theme.warn
                    font.pixelSize: 12
                    text: modelData.text
                }
            }

            // Was den ganzen Satz verhindert.
            Repeater {
                model: dlg.blocking
                delegate: Text {
                    textFormat: Text.PlainText
                    required property string modelData
                    objectName: "blockingText"
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    color: Theme.danger
                    font.pixelSize: 12
                    text: modelData
                }
            }

            Text {
                textFormat: Text.PlainText
                objectName: "emptyDirText"
                visible: dlg.plan === null && !dlg.busy
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: Theme.muted
                font.pixelSize: 12
                text: qsTr("Wählen Sie das Verzeichnis, in dem die Sitzungen arbeiten sollen.")
            }
            // Vorbehalt zum Verzeichnis, Satz des Kerns (Netzpfad).
            Text {
                textFormat: Text.PlainText
                objectName: "dirNote"
                visible: text.length > 0 && !dlg.busy
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: Theme.muted
                font.pixelSize: 12
                text: dlg.plan ? (dlg.plan.dirNote || "") : ""
            }

            Text {
                textFormat: Text.PlainText
                objectName: "busyText"
                visible: dlg.busy
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: Theme.textBright
                font.pixelSize: 12
                text: qsTr("Die Sitzungen werden angelegt …")
            }
        }

        // Eigene Fläche statt im rollenden Teil: Eine neue Meldung ist zu sehen, bevor der nächste
        // Klick wirkt, auch in einem niedrigen Fenster.
        DialogBody {
            objectName: "messages"
            messageArea: true
            visible: dlg.errorText.length > 0
            Layout.minimumHeight: Math.min(implicitHeight, 28)
            Text {
                textFormat: Text.PlainText
                objectName: "errorText"
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: Theme.danger
                font.pixelSize: 12
                text: dlg.errorText
            }
        }

        // Passen die Knöpfe nicht nebeneinander, stehen sie untereinander (wie „Projekt anlegen“).
        GridLayout {
            id: buttonRow
            readonly property bool stacked: dlg.availableWidth
                < cancelButton.implicitWidth + runButton.implicitWidth + columnSpacing
            Layout.fillWidth: true
            Layout.topMargin: 4
            columnSpacing: 8
            rowSpacing: 8
            columns: buttonRow.stacked ? 1 : 3
            Item { visible: !buttonRow.stacked; Layout.fillWidth: true }
            UpdateButton {
                id: cancelButton
                objectName: "cancelButton"
                Layout.fillWidth: buttonRow.stacked
                singleHeight: 28
                wrapText: true
                enabled: !dlg.busy
                text: qsTr("Abbrechen")
                onClicked: dlg.close()
            }
            UpdateButton {
                id: runButton
                objectName: "runButton"
                Layout.fillWidth: buttonRow.stacked
                role: "Primary"
                singleHeight: 28
                wrapText: true
                enabled: dlg.canRun && !dlg.settling
                text: qsTr("Rollensatz anlegen")
                onClicked: dlg.execute()
            }
        }
    }

    onOpened: { dirField.forceActiveFocus(); dirField.selectAll() }
}
