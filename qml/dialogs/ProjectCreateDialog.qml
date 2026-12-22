pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QTmux

// Dialog „Projekt anlegen“ (Entwurf Rollen-Hierarchie, Tafel 5; QTMUX-167, Stufe 2, Tranche 6).
// Maße nach Entwurf: Breite 440, Innenabstand 20, Blockabstand 14, Titel 15 px fett,
// Beschriftung 12 px `muted`, Felder und Knöpfe 28 px, Hauptknopf rechts außen. Enter löst den
// Hauptknopf aus, Esc schließt ohne Änderung. Das Feld „Familie“ entfällt bis Stufe 5
// (Entscheid 12).
//
// Die Daten kommen aus `setup` (in der App der QML-Typ RoleSetup): proposals(), acceptProposal(),
// postponeProposal(), rejectProposal(), rejectedProposals(), unrejectProposal().
// Häkchen je Verzeichnis und Sitzung (Z1): Ist alles angehakt, geht die Auswahl nicht mit
// (undefined = alles; so lehnt der Kern nicht ab, wenn inzwischen eine Sitzung endete).
// Über Menü und Befehlspalette (`showRejected`) zusätzlich „Anderes Verzeichnis …“ (Z2,
// proposalForDirectory) und die abgelehnten Vorschläge zum Zurückholen.
AppDialog {
    id: dlg

    property var setup: null
    // Pfad für die Anzeige (in der App: `~` statt des Heimatverzeichnisses).
    property var prettyPath: function(p) { return p }
    // Über das Menü geöffnet: auch die abgelehnten Vorschläge zeigen (zum Zurückholen).
    property bool showRejected: false

    property var items: []
    property var rejected: []
    property int index: 0
    readonly property var current: index >= 0 && index < items.length ? items[index] : null
    property string errorText: ""

    // Häkchen des angezeigten Vorschlags: Pfad bzw. uid → angehakt.
    property var dirOn: ({})
    property var sessionOn: ({})

    signal projectCreated(string name)
    signal chooseFolderRequested()

    // 440 px wie im Entwurf; in einem schmaleren Fenster mit Rand 16 px je Seite (Q11).
    width: parent ? Math.min(440, parent.width - 32) : 440
    padding: 20
    header: null
    standardButtons: Dialog.NoButton
    // Nie aus dem Fenster wachsen: die Listen scrollen, der Rest bleibt stehen.
    readonly property real maxBodyHeight: parent ? parent.height - 80 : 600

    // Öffnen. `withRejected`: Weg über Menü oder Befehlspalette.
    function start(withRejected) {
        dlg.showRejected = withRejected === true
        dlg.reload(0)
        dlg.open()
    }
    function reload(keepIndex) {
        dlg.items = dlg.setup ? dlg.setup.proposals() : []
        dlg.rejected = (dlg.showRejected && dlg.setup) ? dlg.setup.rejectedProposals() : []
        dlg.index = Math.max(0, Math.min(keepIndex || 0, dlg.items.length - 1))
        dlg.errorText = ""
        dlg.fillFields()
    }
    function fillFields() {
        nameField.text = dlg.current ? dlg.current.name : ""
        shortField.text = dlg.current ? dlg.current.shortName : ""
        const d = {}, se = {}
        if (dlg.current) {
            for (let i = 0; i < dlg.current.dirs.length; ++i) d[dlg.current.dirs[i].path] = true
            for (let j = 0; j < dlg.current.sessions.length; ++j) se[dlg.current.sessions[j].uid] = true
        }
        dlg.dirOn = d
        dlg.sessionOn = se
    }
    function toggle(map, key, on) {
        const m = Object.assign({}, map)
        m[key] = on
        return m
    }
    // Angehakte Einträge; null = alle (dann geht keine Auswahl an den Kern).
    function chosen(map) {
        const out = []
        let all = true
        for (const k in map) { if (map[k]) out.push(k); else all = false }
        return all ? null : out
    }
    // Vom Ordnerdialog in Main.qml: Vorschlag für ein beliebiges Verzeichnis (Z2).
    function useDirectory(path) {
        if (!dlg.setup) return
        const p = dlg.setup.proposalForDirectory(path)
        if (p.error && p.error.length > 0) { dlg.errorText = p.error; return }
        const list = dlg.items.filter(function(x) { return x.key !== p.key })
        list.unshift(p)
        dlg.items = list
        dlg.index = 0
        dlg.fillFields()
        dlg.errorText = ""
        nameField.forceActiveFocus()
        nameField.selectAll()
    }
    readonly property bool canCreate: dlg.current !== null && nameField.text.trim().length > 0
                                      && shortField.text.trim().length > 0

    function createProject() {
        if (!dlg.canCreate || !dlg.setup) return
        const name = nameField.text.trim()
        const ds = dlg.chosen(dlg.dirOn), ss = dlg.chosen(dlg.sessionOn)
        const why = (ds === null && ss === null)
                ? dlg.setup.acceptProposal(dlg.current.key, name, shortField.text.trim(), "")
                : dlg.setup.acceptProposal(dlg.current.key, name, shortField.text.trim(), "",
                                           ds === null ? undefined : ds, ss === null ? undefined : ss)
        if (why.length > 0) { dlg.errorText = why; return }
        dlg.projectCreated(name)
        dlg.close()
    }
    function later() {
        if (dlg.current && dlg.setup) dlg.setup.postponeProposal(dlg.current.key)
        dlg.close()
    }
    function never() {
        if (dlg.current && dlg.setup) dlg.setup.rejectProposal(dlg.current.key)
        dlg.close()
    }
    function unreject(key) {
        if (!dlg.setup) return
        dlg.setup.unrejectProposal(key)
        dlg.setup.refreshProposals()
        dlg.reload(dlg.index)
    }

    // Schlüssel eines abgelehnten Vorschlags („root:<Pfad>“, „group:<Name>“) als Text.
    function rejectedText(key) {
        if (key.startsWith("group:")) return qsTr("Gruppe „%1“").arg(key.substring(6))
        if (key.startsWith("root:")) return dlg.prettyPath(key.substring(5))
        return key
    }
    // Ein Satz je Grenzfall eines Vorschlags (`occasions`).
    function occasionText(key) {
        switch (key) {
        case "root-shared-by-groups":
            return qsTr("Dieses Verzeichnis nutzen auch Sitzungen einer anderen Gruppe. Legen Sie beide Projekte an, meldet QTmux das geteilte Verzeichnis.")
        case "group-spans-repos":
            return qsTr("Die Sitzungen dieser Gruppe arbeiten in mehreren Git-Projekten. Alle kommen als Verzeichnisse in dieses eine Projekt.")
        case "group-without-repo":
            return qsTr("Keine Sitzung dieser Gruppe arbeitet in einem Git-Projekt. Das Projekt bekommt darum kein Verzeichnis.")
        case "repo-split-across-group":
            return qsTr("Sitzungen ohne Gruppe arbeiten im selben Git-Projekt. Sie kommen mit in dieses Projekt.")
        case "root-already-in-project":
            return qsTr("Ein Verzeichnis dieser Gruppe gehört schon zu einem anderen Projekt und fehlt hier.")
        case "ungrouped-in-several-groups":
            return qsTr("Eine Sitzung ohne Gruppe steht auch in einem anderen Vorschlag. Sie kommt zu dem Projekt, das Sie zuerst anlegen.")
        case "no-free-short-name":
            return qsTr("Alle Kürzel aus zwei Zeichen sind vergeben. Bitte tragen Sie eines ein.")
        }
        return ""
    }

    Shortcut {
        sequences: ["Return", "Enter"]
        enabled: dlg.visible
        onActivated: dlg.current ? dlg.createProject() : dlg.close()
    }

    contentItem: ColumnLayout {
        id: body
        spacing: 14

        // Fokus zurückholen, wenn ein Fenster, das währenddessen entsteht oder verschwindet,
        // ihn ins Terminal legt.
        DialogFocusGuard { popup: dlg; target: dlg.current ? nameField : createButton }

        Text {
            textFormat: Text.PlainText
            Layout.fillWidth: true
            text: qsTr("Projekt anlegen")
            color: Theme.textBright
            font.pixelSize: 15
            font.bold: true
            elide: Text.ElideRight
        }

        // Mehrere Vorschläge: blättern (der Hinweis nennt den ersten).
        RowLayout {
            objectName: "pager"
            visible: dlg.items.length > 1
            Layout.fillWidth: true
            spacing: 6
            Text {
                textFormat: Text.PlainText
                Layout.fillWidth: true
                text: qsTr("Vorschlag %1 von %2").arg(dlg.index + 1).arg(dlg.items.length)
                color: Theme.muted
                font.pixelSize: 12
            }
            UpdateButton {
                objectName: "prevButton"
                role: "Quiet"; text: "‹"; implicitHeight: 28
                Accessible.name: qsTr("Voriger Vorschlag")
                enabled: dlg.index > 0
                onClicked: { dlg.index--; dlg.errorText = ""; dlg.fillFields() }
            }
            UpdateButton {
                objectName: "nextButton"
                role: "Quiet"; text: "›"; implicitHeight: 28
                Accessible.name: qsTr("Nächster Vorschlag")
                enabled: dlg.index < dlg.items.length - 1
                onClicked: { dlg.index++; dlg.errorText = ""; dlg.fillFields() }
            }
        }

        Text {
            textFormat: Text.PlainText
            objectName: "emptyText"
            visible: dlg.current === null
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            color: Theme.textBright
            font.pixelSize: 13
            text: dlg.showRejected
                  ? qsTr("Gerade gibt es keinen Vorschlag. Wählen Sie mit „Anderes Verzeichnis …“ ein Verzeichnis, aus dem ein Projekt werden soll.")
                  : qsTr("Gerade gibt es keinen Vorschlag. QTmux schlägt ein Projekt vor, sobald Sitzungen in einem Git-Projekt oder in einer Gruppe arbeiten, die noch zu keinem Projekt gehören.")
        }

        Text {
            textFormat: Text.PlainText
            objectName: "sourceText"
            visible: dlg.current !== null
            Layout.fillWidth: true
            wrapMode: Text.WrapAtWordBoundaryOrAnywhere
            color: Theme.textBright
            font.pixelSize: 13
            text: !dlg.current ? ""
                  : dlg.current.source === "group"
                    ? qsTr("Die Gruppe „%1“ kann ein Projekt werden.").arg(dlg.current.groupName)
                    : qsTr("QTmux hat in %1 ein Git-Projekt erkannt.")
                          .arg(dlg.current.dirs.length > 0 ? dlg.prettyPath(dlg.current.dirs[0].path) : "")
        }

        // Name und Kürzel nebeneinander (Kürzel 64 px, Abstand 10).
        RowLayout {
            visible: dlg.current !== null
            Layout.fillWidth: true
            spacing: 10
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                Text { textFormat: Text.PlainText; text: qsTr("Name"); color: Theme.muted; font.pixelSize: 12 }
                DialogField {
                    id: nameField
                    objectName: "nameField"
                    Layout.fillWidth: true
                    focus: true
                    KeyNavigation.tab: shortField
                    onAccepted: dlg.createProject()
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
                    onAccepted: dlg.createProject()
                }
            }
        }

        ColumnLayout {
            visible: dlg.current !== null
            Layout.fillWidth: true
            spacing: 4
            Text { textFormat: Text.PlainText; text: qsTr("Verzeichnisse"); color: Theme.muted; font.pixelSize: 12 }
            Text {
                textFormat: Text.PlainText
                visible: dlg.current !== null && dlg.current.dirs.length === 0
                text: qsTr("Keine")
                color: Theme.textBright
                font.pixelSize: 13
            }
            ListView {
                objectName: "dirList"
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(contentHeight, 19 * 4)
                visible: count > 0
                clip: true
                interactive: contentHeight > height
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar { policy: dirList.interactive ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff }
                id: dirList
                model: dlg.current ? dlg.current.dirs : []
                delegate: DialogCheck {
                    required property var modelData
                    objectName: "dirCheck"
                    width: ListView.view.width
                    elideMode: Text.ElideMiddle
                    checked: dlg.dirOn[modelData.path] === true
                    onToggled: dlg.dirOn = dlg.toggle(dlg.dirOn, modelData.path, checked)
                    text: dlg.prettyPath(modelData.path) + "  ·  "
                          + (modelData.worktree ? qsTr("Worktree") : qsTr("Git-Wurzel"))
                }
            }
        }

        ColumnLayout {
            visible: dlg.current !== null
            Layout.fillWidth: true
            spacing: 4
            Text { textFormat: Text.PlainText; text: qsTr("Sitzungen, die dazugehören würden"); color: Theme.muted; font.pixelSize: 12 }
            Text {
                textFormat: Text.PlainText
                visible: dlg.current !== null && dlg.current.sessions.length === 0
                text: qsTr("Keine")
                color: Theme.textBright
                font.pixelSize: 13
            }
            ListView {
                id: sessionList
                objectName: "sessionList"
                Layout.fillWidth: true
                // Höchstens sechs Zeilen; mehr scrollt, der Dialog wächst nicht aus dem Fenster.
                Layout.preferredHeight: Math.min(contentHeight, 19 * 6,
                                                 Math.max(19 * 2, dlg.maxBodyHeight - 420))
                clip: true
                interactive: contentHeight > height
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar { policy: sessionList.interactive ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff }
                model: dlg.current ? dlg.current.sessions : []
                delegate: DialogCheck {
                    required property var modelData
                    objectName: "sessionCheck"
                    width: ListView.view.width - (sessionList.interactive ? 10 : 0)
                    checked: dlg.sessionOn[modelData.uid] === true
                    onToggled: dlg.sessionOn = dlg.toggle(dlg.sessionOn, modelData.uid, checked)
                    text: (modelData.id >= 0 ? "#" + modelData.id + " " : "") + modelData.title
                }
            }
        }

        // Grenzfälle des Vorschlags, je ein Satz. Viele Sätze scrollen (Q11).
        ListView {
            id: occasionList
            objectName: "occasionList"
            visible: count > 0
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(contentHeight, Math.max(60, Math.min(180, dlg.maxBodyHeight - 440)))
            clip: true
            spacing: 6
            cacheBuffer: 2000       // alle Sätze anlegen, sonst schätzt die Liste ihre Höhe
            interactive: contentHeight > height
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { policy: occasionList.interactive ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff }
            model: dlg.current ? dlg.current.occasions.filter(function(k) { return dlg.occasionText(k).length > 0 }) : []
            delegate: Text {
                textFormat: Text.PlainText
                required property string modelData
                objectName: "occasion"
                width: ListView.view.width - (occasionList.interactive ? 10 : 0)
                wrapMode: Text.WordWrap
                color: Theme.textBright
                font.pixelSize: 12
                text: "• " + dlg.occasionText(modelData)
            }
        }

        Text {
            textFormat: Text.PlainText
            visible: dlg.current !== null
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            color: Theme.muted
            font.pixelSize: 12
            text: qsTr("Die Sitzungen bekommen noch keine Rolle. Rollen vergeben Sie danach hier im Kontextmenü oder in der Übersicht.")
        }

        // Abgelehnte Vorschläge (nur über Menü und Befehlspalette).
        ColumnLayout {
            objectName: "rejectedBox"
            visible: dlg.showRejected && dlg.rejected.length > 0
            Layout.fillWidth: true
            spacing: 4
            Text { textFormat: Text.PlainText; text: qsTr("Nicht mehr vorgeschlagen"); color: Theme.muted; font.pixelSize: 12 }
            ListView {
                id: rejectedList
                objectName: "rejectedList"
                Layout.fillWidth: true
                // Höchstens drei Zeilen, bei wenig Platz zwei; mehr scrollt (Q11).
                Layout.preferredHeight: Math.min(contentHeight, 32 * (dlg.maxBodyHeight > 560 ? 3 : 2))
                clip: true
                spacing: 4
                interactive: contentHeight > height
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar { policy: rejectedList.interactive ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff }
                model: dlg.rejected
                delegate: RowLayout {
                    id: rejRow
                    required property string modelData
                    width: ListView.view.width - (rejectedList.interactive ? 10 : 0)
                    spacing: 8
                    Text {
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                        text: dlg.rejectedText(rejRow.modelData)
                        color: Theme.textBright
                        font.pixelSize: 13
                        elide: Text.ElideMiddle
                    }
                    UpdateButton {
                        objectName: "unrejectButton"
                        role: "Secondary"; implicitHeight: 28
                        text: qsTr("Wieder vorschlagen")
                        onClicked: dlg.unreject(rejRow.modelData)
                    }
                }
            }
        }

        // Über Menü und Befehlspalette: ein Projekt aus einem beliebigen Verzeichnis (Z2).
        UpdateButton {
            objectName: "otherDirButton"
            visible: dlg.showRejected
            role: "Secondary"
            implicitHeight: 28
            text: qsTr("Anderes Verzeichnis …")
            onClicked: dlg.chooseFolderRequested()
        }

        Text {
            textFormat: Text.PlainText
            objectName: "errorText"
            visible: dlg.errorText.length > 0
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            color: Theme.danger
            font.pixelSize: 12
            text: dlg.errorText
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 4
            spacing: 8
            Item { Layout.fillWidth: true }
            UpdateButton {
                id: neverButton
                objectName: "neverButton"
                visible: dlg.current !== null
                implicitHeight: 28
                text: qsTr("Nicht mehr vorschlagen")
                onClicked: dlg.never()
            }
            UpdateButton {
                id: laterButton
                objectName: "laterButton"
                visible: dlg.current !== null
                implicitHeight: 28
                text: qsTr("Später")
                onClicked: dlg.later()
            }
            UpdateButton {
                id: createButton
                objectName: "createButton"
                role: "Primary"
                implicitHeight: 28
                text: dlg.current ? qsTr("Projekt anlegen") : qsTr("Schließen")
                enabled: dlg.current ? dlg.canCreate : true
                onClicked: dlg.current ? dlg.createProject() : dlg.close()
            }
        }
    }

    onOpened: {
        if (dlg.current) { nameField.forceActiveFocus(); nameField.selectAll() }
        else createButton.forceActiveFocus()
    }
}
