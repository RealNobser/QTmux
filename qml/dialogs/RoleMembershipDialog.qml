import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QTmux

// Dialog „Rolle und Zugehörigkeit“ (QTMUX-168, Stufe 3, Entwurf Tafel 5). Der Mensch setzt hier
// für EINE Sitzung, zu welchem Projekt oder welcher Familie sie gehört und welche Rolle sie hat.
//
// Was erlaubt ist, sagt allein `RoleOverview` (dieselbe Probe wie beim Ziehen): Gesperrte Rollen
// bleiben sichtbar und nennen den Grund, „Übernehmen“ ist dann gesperrt. Lehnt die Ablage doch ab
// (etwa weil sie nicht schreibbar ist), bleibt der Dialog offen und nennt den Grund.
//
// Öffnen mit einer Zeile: `roleDialog.openFor(uid)`; aus dem Ziehen vorbelegt mit
// `openFor(uid, art, knoten, rolle)`. Enter löst den Knopf mit Fokusring aus, sonst „Übernehmen“;
// Esc schließt.
AppDialog {
    id: dlg
    // Im schmalen Fenster schmaler (R9); alles darin füllt die Breite oder bricht um.
    width: parent ? Math.min(440, parent.width - 16) : 440
    height: parent ? Math.min(implicitHeight, parent.height - 16) : implicitHeight
    title: sessionLabel.length > 0 ? qsTr("Rolle und Zugehörigkeit · %1").arg(sessionLabel) : ""

    required property RoleOverview overview

    property string sessionUid: ""
    property string sessionLabel: ""
    property string nodeKind: "none"
    property string nodeId: ""
    property string role: "none"
    property string reviewProfile: ""
    property string error: ""
    // Nachbesserung P4: Satz, wenn ein Prüfprofil am gewählten Knoten nicht gilt und darum
    // zurückgesetzt wurde. Was der Dialog zeigt, ist, was er schickt.
    property string profileNote: ""
    // Nachbesserung P5: Lief die Sitzung beim Öffnen und endet sie, während der Dialog offen
    // ist, sperrt er sich mit einem Satz (die Ablage hat die Zugehörigkeit dann schon entfernt).
    property bool openedRunning: false
    property bool sessionEnded: false
    // R8: Zugehörigkeit beim Öffnen. Ändert sie jemand anderes, während der Dialog offen ist
    // (ein Coordinator über MCP, ein Rollensatz), sperrt er sich und bietet „Neu laden“ an: Sonst
    // überschriebe „Übernehmen“ einen Stand, den der Mensch nie gesehen hat.
    property string loadedState: ""
    property bool changedOutside: false
    property string outsideText: ""
    function stateOf(s) { return JSON.stringify([s.nodeKind, s.nodeId, s.role, s.reviewProfile]) }
    // R11: Folgen für offene Aufträge, VOR dem Zuordnen genannt. `apply()` fragt noch einmal:
    // Kam inzwischen eine Folge dazu, steht sie erst da, bevor sie eintritt.
    property string consequences: ""
    // Aus dem Ziehen einer Kachel mit mehreren Panes: welche Sitzung umgehängt wird, welche bleiben.
    property string windowNote: ""
    function currentConsequences() {
        return sessionUid.length > 0 && chosen !== null && chosen.allowed
               ? overview.consequences(sessionUid, nodeKind, nodeId, role, role === "reviewer" ? reviewProfile : "") : ""
    }
    // Nachbesserung P10: Der gewählte Knoten steht nicht (mehr) im Aufbau.
    property bool orphaned: false

    // Nachbesserung P7: Die Listen des Dialogs (Rollen, Knoten, Profile, Rechte) werden nur
    // ersetzt, wenn sich ihr Inhalt ändert, jede für sich. Neu gefragt wird bei jeder Wahl im
    // Dialog und bei jeder Änderung an der Übersicht, solange er offen ist. Eine geänderte Liste
    // baut alle ihre Zeilen neu auf (die fokussierte Rolle verliert dann den Fokus).
    property var options: []
    property var nodeChoices: []
    property var profiles: [""]
    property var capabilityLines: []
    function keep(name, value) {
        if (JSON.stringify(dlg[name]) !== JSON.stringify(value)) dlg[name] = value
    }
    function recompute() {
        const has = sessionUid.length > 0
        // Nachbesserung P10: Eine verwaiste Zugehörigkeit (der Knoten ist aus dem Aufbau
        // verschwunden) steht ehrlich als eigener Eintrag in der Liste, statt dass die Liste
        // „Kein Projekt“ zeigt und der Dialog alles sperrt. „Kein Projekt“ bleibt sofort wählbar.
        const choices = overview.nodeChoices()
        let found = nodeKind === "none"
        for (let i = 0; !found && i < choices.length; ++i)
            found = choices[i].kind === nodeKind && choices[i].id === nodeId
        orphaned = !found
        if (!found)
            choices.splice(1, 0, {kind: nodeKind, id: nodeId, orphan: true,
                                  label: nodeKind === "family"
                                         ? qsTr("Familie „%1“ (gibt es nicht mehr)").arg(nodeId)
                                         : qsTr("Projekt „%1“ (gibt es nicht mehr)").arg(nodeId)})
        keep("nodeChoices", choices)
        keep("options", has ? overview.roleOptions(sessionUid, nodeKind, nodeId) : [])
        keep("profiles", overview.reviewProfiles(nodeKind, nodeId))
        keep("capabilityLines", has ? overview.capabilities(sessionUid, nodeKind, nodeId, role) : [])
        consequences = currentConsequences()
        if (visible && openedRunning && has) {
            const s = overview.session(sessionUid)
            sessionEnded = !s || !s.uid || !s.running
        } else {
            sessionEnded = false
        }
        if (visible && has && !sessionEnded && loadedState.length > 0) {
            const now = overview.session(sessionUid)
            changedOutside = stateOf(now) !== loadedState
            if (changedOutside) {
                let place = ""
                for (let k = 0; k < choices.length; ++k)
                    if (choices[k].kind === now.nodeKind && (now.nodeKind === "none" || choices[k].id === now.nodeId)) place = choices[k].label
                outsideText = qsTr("Die Zugehörigkeit wurde inzwischen an anderer Stelle geändert. Jetzt gilt: %1.")
                                  .arg(place.length > 0 ? place + " · " + now.roleName : now.roleName)
            }
        } else {
            changedOutside = false
        }
    }
    onSessionUidChanged: recompute()
    onNodeKindChanged: recompute()
    onNodeIdChanged: recompute()
    onReviewProfileChanged: recompute()
    onRoleChanged: recompute()
    onVisibleChanged: recompute()
    onNodeChoicesChanged: nodeBox.currentIndex = nodeBox.indexFor(nodeKind, nodeId)
    Connections {
        target: dlg.overview
        function onChanged() { if (dlg.visible) dlg.recompute() }
    }
    readonly property var chosen: {
        for (let i = 0; i < options.length; ++i)
            if (options[i].role === role) return options[i]
        return null
    }
    readonly property bool canApply: chosen !== null && chosen.allowed && !sessionEnded && !changedOutside
    // Gilt das gemerkte Prüfprofil am gewählten Knoten nicht (anderes Projekt, Vorbelegung aus
    // dem Ziehen), wird es auf das erste gültige gesetzt, und ein Satz sagt es. Ohne diesen
    // Schritt zeigte die Auswahlliste das erste Profil, geschickt wurde aber das alte.
    function fitProfile() {
        const ps = profiles
        if (ps.indexOf(reviewProfile) >= 0) return
        const old = reviewProfile
        reviewProfile = ps.length > 0 ? ps[0] : ""
        if (old.length > 0)
            profileNote = qsTr("Das Prüfprofil „%1“ gibt es hier nicht. Es ist auf „%2“ zurückgesetzt.")
                              .arg(old).arg(reviewProfile.length > 0 ? reviewProfile : qsTr("ohne Prüfprofil"))
    }
    onProfilesChanged: fitProfile()


    function openFor(uid, presetKind, presetId, presetRole) {
        const s = overview.session(uid)
        if (!s || !s.uid) return
        sessionUid = uid
        sessionLabel = s.label
        openedRunning = s.running === true
        sessionEnded = false
        changedOutside = false
        loadedState = stateOf(s)
        nodeKind = presetKind !== undefined && presetKind !== "" ? presetKind : s.nodeKind
        nodeId = presetKind !== undefined && presetKind !== "" ? (presetId || "") : s.nodeId
        role = presetRole !== undefined && presetRole !== "" ? presetRole : s.role
        // Ohne Knoten bleibt nur „ohne Rolle“.
        if (nodeKind === "none") role = "none"
        reviewProfile = s.reviewProfile
        profileNote = ""
        windowNote = ""
        fitProfile()
        error = ""
        nodeBox.currentIndex = nodeBox.indexFor(nodeKind, nodeId)
        open()
    }

    function apply() {
        if (!canApply) return
        const now = currentConsequences()
        if (now !== consequences) { consequences = now; return }
        const why = overview.assign(sessionUid, nodeKind, nodeId, role,
                                    role === "reviewer" ? reviewProfile : "")
        if (why.length > 0) { error = why; return }
        loadedState = ""    // die eigene Änderung ist keine fremde
        close()
    }

    // Eigene Knöpfe (Hauptknopf rechts außen), darum keine Standardknöpfe. Enter wirkt nicht,
    // solange eine Auswahlliste offen ist (dort wählt Enter).
    standardButtons: Dialog.NoButton
    Shortcut {
        objectName: "enterApplies"
        sequences: ["Return", "Enter"]
        enabled: dlg.visible && !nodeBox.popup.visible && !profileBox.popup.visible
        // Nachbesserung P10, Regel der Familie: Enter löst nie etwas anderes aus als das sichtbar
        // Hervorgehobene. Trägt ein Knopf den Fokusring, löst Enter DIESEN aus (auch
        // „Abbrechen“); sonst den Hauptknopf. Abweichung vom Entwurf, der Enter immer an
        // „Übernehmen“ gab.
        onActivated: {
            if (cancelButton.visualFocus) dlg.close()
            else if (reloadButton.visualFocus) dlg.openFor(dlg.sessionUid)
            else dlg.apply()
        }
    }

    // 🔑 Klartext überall, wo Fremdes steht: Sitzungstitel setzt das laufende Programm per OSC,
    // und ein Label mit AutoText deutete „<img src=…>“ als Rich Text (lädt die Quelle).
    header: Label {
        objectName: "titleLabel"
        text: dlg.title
        textFormat: Text.PlainText
        color: Theme.textBright
        font.pixelSize: 15
        font.bold: true
        elide: Label.ElideRight
        padding: 20
        bottomPadding: 6
    }

    // Jede Beschriftung füllt die Breite und bricht um: Eine Zeile, die ihre Textbreite verlangt,
    // schiebt sonst die ganze Spalte aus einem schmalen Dialog.
    // Ist der Dialog höher als das Fenster (niedriges Fenster, große Schrift), rollt der obere Teil;
    // Meldungen und Knöpfe bleiben immer erreichbar.
    ColumnLayout {
        width: dlg.availableWidth
        height: parent ? parent.height : implicitHeight   // availableHeight zählt den Titel mit
        spacing: 14

        DialogFocusGuard { popup: dlg; target: nodeBox }   // keine Taste ins Terminal dahinter

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            implicitHeight: body.implicitHeight
            Flickable {
                id: scroll
                objectName: "dialogScroll"
                anchors.fill: parent
                contentWidth: width
                contentHeight: body.implicitHeight
                interactive: contentHeight > height + 0.5
                clip: interactive
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: scrollBar
                // Wer mit Tab weitergeht, sieht, wo er ist.
                readonly property Item focused: Window.activeFocusItem
                onFocusedChanged: {
                    let p = focused
                    while (p && p !== body) p = p.parent
                    if (!p) return
                    const y = focused.mapToItem(body, 0, 0).y
                    const below = y + focused.height - height
                    contentY = Math.max(0, Math.min(contentHeight - height, Math.max(below, Math.min(contentY, y))))
                }
                ColumnLayout {
                    id: body
                    width: scroll.width
                    spacing: 14

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4
                        Label { text: qsTr("Gehört zu"); Layout.fillWidth: true; wrapMode: Text.WordWrap; color: Theme.muted; font.pixelSize: 12 }
                        AppComboBox {
                            id: nodeBox
                            objectName: "nodeBox"
                            Layout.fillWidth: true
                            implicitHeight: 28
                            textRole: "label"
                            model: dlg.nodeChoices
                            function indexFor(kind, id) {
                                // Aus der Liste des Dialogs, nicht aus `model`: Beim Aufbau meldet sich die
                                // Liste, bevor die Auswahlbox ihr Modell hat.
                                const m = dlg.nodeChoices
                                for (let i = 0; i < m.length; ++i)
                                    if (m[i].kind === kind && (kind === "none" || m[i].id === id)) return i
                                return 0
                            }
                            onActivated: (i) => {
                                dlg.nodeKind = model[i].kind
                                dlg.nodeId = model[i].id
                                if (dlg.nodeKind === "none") dlg.role = "none"
                                dlg.error = ""
                            }
                            Accessible.name: qsTr("Gehört zu")
                        }
                        Label {
                            objectName: "orphanNote"
                            visible: dlg.orphaned
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            textFormat: Text.PlainText
                            color: Theme.warn
                            font.pixelSize: 12
                            text: dlg.nodeKind === "family"
                                  ? qsTr("Diese Familie gibt es nicht mehr. Wählen Sie „Kein Projekt“ oder einen anderen Platz.")
                                  : qsTr("Dieses Projekt gibt es nicht mehr. Wählen Sie „Kein Projekt“ oder einen anderen Platz.")
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 5
                        Label { text: qsTr("Rolle"); Layout.fillWidth: true; wrapMode: Text.WordWrap; color: Theme.muted; font.pixelSize: 12 }
                        Repeater {
                            id: roleRows
                            model: dlg.options
                            delegate: Item {
                                id: row
                                required property var modelData
                                required property int index
                                readonly property bool selected: dlg.role === modelData.role
                                objectName: "role-" + modelData.role
                                Layout.fillWidth: true
                                implicitHeight: 22
                                opacity: modelData.allowed ? 1.0 : 0.55
                                activeFocusOnTab: modelData.allowed
                                Accessible.role: Accessible.RadioButton
                                Accessible.name: modelData.name
                                Accessible.description: modelData.reason
                                Accessible.checked: selected
                                function choose() {
                                    if (!modelData.allowed) return
                                    dlg.role = modelData.role
                                    dlg.error = ""
                                }
                                Keys.onSpacePressed: choose()
                                Keys.onDownPressed: {
                                    for (let i = index + 1; i < roleRows.count; ++i)
                                        if (roleRows.itemAt(i).modelData.allowed) { roleRows.itemAt(i).forceActiveFocus(); roleRows.itemAt(i).choose(); return }
                                }
                                Keys.onUpPressed: {
                                    for (let i = index - 1; i >= 0; --i)
                                        if (roleRows.itemAt(i).modelData.allowed) { roleRows.itemAt(i).forceActiveFocus(); roleRows.itemAt(i).choose(); return }
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    enabled: row.modelData.allowed
                                    cursorShape: row.modelData.allowed ? Qt.PointingHandCursor : Qt.ArrowCursor
                                    onClicked: { row.forceActiveFocus(); row.choose() }
                                }
                                RowLayout {
                                    anchors.fill: parent
                                    spacing: 8
                                    Rectangle {   // Optionsknopf
                                        implicitWidth: 14; implicitHeight: 14; radius: 7
                                        color: "transparent"
                                        border.width: 1
                                        border.color: row.selected ? Theme.accent : (row.activeFocus ? Theme.accent : Theme.border)
                                        Rectangle {
                                            anchors.centerIn: parent
                                            width: 8; height: 8; radius: 4
                                            color: Theme.accent
                                            visible: row.selected
                                        }
                                    }
                                    Item {
                                        implicitWidth: 10; implicitHeight: 10
                                        RoleGlyph { role: row.modelData.role; size: 10 }
                                    }
                                    Label {
                                        text: row.modelData.name
                                        textFormat: Text.PlainText
                                        // Der Name geht vor; gekürzt wird zuerst der Grund daneben.
                                        Layout.minimumWidth: Math.min(Math.ceil(implicitWidth), row.width - 48)
                                        Layout.maximumWidth: Layout.minimumWidth
                                        elide: Label.ElideRight
                                        color: Theme.textBright
                                        font.pixelSize: 13
                                    }
                                    Label {
                                        Layout.fillWidth: true
                                        text: row.modelData.reason
                                        textFormat: Text.PlainText
                                        color: Theme.muted
                                        font.pixelSize: 12
                                        elide: Label.ElideRight
                                    }
                                }
                            }
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4
                        opacity: dlg.role === "reviewer" ? 1.0 : 0.5
                        Label { text: qsTr("Prüfprofil (nur für Reviewer)"); Layout.fillWidth: true; wrapMode: Text.WordWrap; color: Theme.muted; font.pixelSize: 12 }
                        AppComboBox {
                            id: profileBox
                            objectName: "profileBox"
                            Layout.fillWidth: true
                            implicitHeight: 28
                            enabled: dlg.role === "reviewer" && dlg.profiles.length > 1
                            model: dlg.profiles.map(p => p.length > 0 ? p : qsTr("ohne Prüfprofil"))
                            currentIndex: Math.max(0, dlg.profiles.indexOf(dlg.reviewProfile))
                            onActivated: (i) => { dlg.reviewProfile = dlg.profiles[i]; dlg.profileNote = "" }
                            Accessible.name: qsTr("Prüfprofil (nur für Reviewer)")
                        }
                        Label {
                            objectName: "profileNote"
                            Layout.fillWidth: true
                            visible: dlg.profileNote.length > 0 && dlg.role === "reviewer"
                            text: dlg.profileNote
                            textFormat: Text.PlainText
                            color: Theme.warn
                            font.pixelSize: 12
                            wrapMode: Text.WordWrap
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: capCol.implicitHeight + 20
                        radius: 8
                        color: Theme.bgSidebar
                        border.color: Theme.border
                        border.width: 1
                        ColumnLayout {
                            id: capCol
                            objectName: "capabilities"
                            anchors.fill: parent
                            anchors.margins: 10
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            spacing: 4
                            Label {
                                textFormat: Text.PlainText
                                text: dlg.role === "none" ? qsTr("Was eine Sitzung ohne Rolle darf")
                                                          : qsTr("Was ein %1 darf").arg(dlg.chosen ? dlg.chosen.name : "")
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                                color: Theme.textBright
                                font.pixelSize: 12
                                font.bold: true
                            }
                            Repeater {
                                model: dlg.capabilityLines
                                delegate: Label {
                                    required property string modelData
                                    required property int index
                                    objectName: "capLine"
                                    textFormat: Text.PlainText
                                    Layout.fillWidth: true
                                    wrapMode: Text.WordWrap
                                    text: modelData
                                    // Zuerst der Satz des Entwurfs, darunter die aus der Rechte-Regel
                                    // abgeleiteten Zeilen, kleiner.
                                    color: index === 0 ? Theme.textBright : Theme.muted
                                    font.pixelSize: index === 0 ? 13 : 12
                                }
                            }
                        }
                    }

                    Label {
                        objectName: "windowNoteLabel"
                        Layout.fillWidth: true
                        visible: dlg.windowNote.length > 0
                        text: dlg.windowNote
                        textFormat: Text.PlainText
                        color: Theme.textDim
                        wrapMode: Text.WordWrap
                    }
                }
            }
            ScrollBar {
                id: scrollBar
                objectName: "dialogScrollBar"
                anchors { left: scroll.right; leftMargin: 6; top: scroll.top; bottom: scroll.bottom }
                policy: scroll.interactive ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
            }
        }

        Label {
            objectName: "consequencesLabel"
            Layout.fillWidth: true
            visible: dlg.consequences.length > 0 && dlg.canApply
            text: dlg.consequences
            textFormat: Text.PlainText
            color: Theme.warn
            wrapMode: Text.WordWrap
        }
        Label {
            objectName: "endedLabel"
            Layout.fillWidth: true
            visible: dlg.sessionEnded
            text: qsTr("Die Sitzung ist beendet. Hier wird nichts mehr geändert.")
            textFormat: Text.PlainText
            color: Theme.danger
            wrapMode: Text.WordWrap
        }
        Label {
            objectName: "outsideLabel"
            Layout.fillWidth: true
            visible: dlg.changedOutside
            text: dlg.outsideText
            textFormat: Text.PlainText
            color: Theme.warn
            wrapMode: Text.WordWrap
        }
        Label {
            objectName: "errorLabel"
            Layout.fillWidth: true
            visible: dlg.error.length > 0
            text: dlg.error
            textFormat: Text.PlainText
            color: Theme.danger
            wrapMode: Text.WordWrap
        }

        // Rechts angeschlagen, Hauptknopf zuletzt; passt die Reihe nicht, bricht sie um.
        Flow {
            id: buttonRow
            Layout.alignment: Qt.AlignRight
            Layout.topMargin: 4
            Layout.preferredWidth: Math.min(dlg.availableWidth, applyButton.width + cancelButton.width + spacing
                                                                + (reloadButton.visible ? reloadButton.width + spacing : 0))
            spacing: 8
            UpdateButton {
                id: reloadButton
                objectName: "reloadButton"
                visible: dlg.changedOutside
                text: qsTr("Neu laden")
                implicitHeight: 28
                width: Math.min(implicitWidth, dlg.availableWidth)
                textElide: Text.ElideRight
                onClicked: dlg.openFor(dlg.sessionUid)
            }
            UpdateButton {
                id: cancelButton
                objectName: "cancelButton"
                text: qsTr("Abbrechen")
                implicitHeight: 28
                width: Math.min(implicitWidth, dlg.availableWidth)
                textElide: Text.ElideRight
                onClicked: dlg.close()
            }
            UpdateButton {
                id: applyButton
                objectName: "applyButton"
                role: "Primary"
                text: qsTr("Übernehmen")
                implicitHeight: 28
                width: Math.min(implicitWidth, dlg.availableWidth)
                textElide: Text.ElideRight
                enabled: dlg.canApply
                onClicked: dlg.apply()
            }
        }
    }
}
