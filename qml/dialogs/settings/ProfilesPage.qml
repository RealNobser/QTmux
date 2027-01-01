pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QTmux

// „Projekteinstellungen“ (QTMUX-187): die Prüfprofile des Projekts.
ColumnLayout {
    id: page
    required property var host
    readonly property ProjectDraft draft: host.draft
    property string asking: ""          // Prüfprofil, dessen Entfernen gerade rückgefragt wird
    spacing: 12

    function focusFirst() { addButton.forceActiveFocus(Qt.TabFocusReason) }
    function drop(id) {
        page.host.restFocus()
        page.asking = ""
        page.draft.removeProfile(id)
        addButton.forceActiveFocus(Qt.TabFocusReason)
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 8
        Text {
            objectName: "profilesTitle"
            textFormat: Text.PlainText
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("Prüfprofile")
            color: Theme.textBright
            font.pixelSize: 14
            font.bold: true
        }
        UpdateButton {
            id: addButton
            objectName: "addProfile"
            singleHeight: 28
            Layout.fillWidth: true
            Layout.maximumWidth: Math.ceil(implicitWidth)
            wrapText: true
            text: qsTr("Prüfprofil hinzufügen")
            onClicked: {
                const id = page.draft.addProfile(page.draft.freeName(page.draft.profiles, qsTr("Neues Prüfprofil")), "")
                for (let i = 0; i < rows.count; ++i) if (rows.itemAt(i).sid === id) rows.itemAt(i).focusName()
            }
        }
    }
    Text {
        textFormat: Text.PlainText
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        text: qsTr("Ein Prüfprofil sagt, was ein Reviewer kann oder darf. Ein Review kann es verlangen. Welcher Reviewer es trägt, legen Sie unter „Rolle und Zugehörigkeit“ fest.")
        color: Theme.textBright
        font.pixelSize: 13
    }
    Repeater {
        model: page.host.strayReviewers
        delegate: Text {
            required property var modelData
            objectName: "strayProfile"
            textFormat: Text.PlainText
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: page.host.fill(modelData.reviewers.length === 1
                    ? qsTr("%1 trägt das Prüfprofil „%2“, das es im Projekt nicht gibt.")
                    : qsTr("%1 tragen das Prüfprofil „%2“, das es im Projekt nicht gibt."),
                    [page.host.people(modelData.reviewers.map(r => r.uid)), modelData.name])
            color: Theme.warn
            font.pixelSize: 13
        }
    }
    Text {
        objectName: "noProfiles"
        textFormat: Text.PlainText
        visible: rows.count === 0
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        text: qsTr("Noch keine Prüfprofile. Ohne Prüfprofil darf jeder Reviewer urteilen.")
        color: Theme.muted
        font.pixelSize: 13
    }
    Repeater {
        id: rows
        model: page.draft.profiles
        delegate: Rectangle {
            id: row
            objectName: "profileRow"
            required property string sid
            required property bool gone
            required property string name
            required property string description
            readonly property var required: page.draft.rev >= 0 ? page.draft.requiredBy(sid).map(s => s.name.trim()) : []
            readonly property var reviewers: page.host.reviewersOf(sid)
            readonly property var stillWorn: page.host.leftWith(sid)
            readonly property bool asked: page.asking === sid
            Layout.fillWidth: true
            implicitHeight: inner.implicitHeight + 20
            radius: 8
            color: "transparent"
            border.width: 1
            border.color: Theme.border
            function focusName() { nameField.forceActiveFocus(Qt.TabFocusReason); nameField.selectAll() }
            ColumnLayout {
                id: inner
                x: 12; y: 10
                width: parent.width - 24
                spacing: 8
                RowLayout {
                    visible: row.gone
                    Layout.fillWidth: true
                    spacing: 8
                    Text {
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        text: row.name
                        color: Theme.muted
                        font.pixelSize: 13
                        font.strikeout: true
                    }
                    Text { textFormat: Text.PlainText; text: qsTr("entfernt"); color: Theme.muted; font.pixelSize: 13 }
                    UpdateButton {
                        objectName: "profileUndo"
                        role: "InText"
                        singleHeight: 24
                        text: qsTr("Rückgängig")
                        Accessible.name: page.host.fill(qsTr("%1 zurückholen"), [row.name])
                        onClicked: { page.host.restFocus(); page.draft.restoreProfile(row.sid); row.focusName() }
                    }
                }
                ColumnLayout {
                    visible: !row.gone
                    Layout.fillWidth: true
                    spacing: 4
                    Text { textFormat: Text.PlainText; Layout.fillWidth: true; wrapMode: Text.Wrap; text: qsTr("Name"); color: Theme.muted; font.pixelSize: 12 }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        DialogField {
                            id: nameField
                            objectName: "profileName"
                            Layout.fillWidth: true
                            maximumLength: page.draft.limits.name || 120
                            faulty: nameError.text.length > 0
                            Accessible.name: qsTr("Name")
                            Accessible.description: nameError.text
                            Component.onCompleted: text = row.name
                            onTextEdited: page.draft.setProfile(row.sid, "name", text)
                        }
                        UpdateButton {
                            objectName: "profileRemove"
                            singleHeight: 28
                            enabled: !page.host.settling && !row.asked
                            text: qsTr("Entfernen")
                            Accessible.name: page.host.fill(qsTr("%1 entfernen"), [row.name.trim()])
                            onClicked: {
                                if (row.required.length === 0 && row.stillWorn.length === 0) { page.drop(row.sid); return }
                                page.host.restFocus()
                                page.asking = row.sid
                                page.host.settle()
                                keep.forceActiveFocus(Qt.TabFocusReason)
                            }
                        }
                    }
                    Text {
                        id: nameError
                        objectName: "profileNameError"
                        textFormat: Text.PlainText
                        visible: text.length > 0
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        text: page.host.errorAt("profile", row.sid, "name")
                        color: Theme.danger
                        font.pixelSize: 12
                    }
                }
                ColumnLayout {
                    visible: !row.gone
                    Layout.fillWidth: true
                    spacing: 4
                    Text {
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        text: qsTr("Beschreibung (steht im Rollenbrief des Reviewers)")
                        color: Theme.muted
                        font.pixelSize: 12
                    }
                    DialogTextArea {
                        objectName: "profileAbout"
                        Layout.fillWidth: true
                        Layout.preferredHeight: 48
                        maximumLength: page.draft.limits.description || 500
                        placeholderText: qsTr("Was kann oder darf ein Reviewer mit diesem Profil?")
                        accessibleName: qsTr("Beschreibung (steht im Rollenbrief des Reviewers)")
                        faulty: aboutError.text.length > 0
                        value: row.description
                        onEdited: (t) => page.draft.setProfile(row.sid, "description", t)
                        onSubmitted: page.host.main()
                    }
                    Text {
                        id: aboutError
                        textFormat: Text.PlainText
                        visible: text.length > 0
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        text: page.host.errorAt("profile", row.sid, "description")
                        color: Theme.danger
                        font.pixelSize: 12
                    }
                }
                Flow {
                    visible: !row.gone && !row.asked
                    Layout.fillWidth: true
                    spacing: 16
                    Text {
                        objectName: "profileUsed"
                        textFormat: Text.PlainText
                        width: Math.min(implicitWidth, inner.width)
                        wrapMode: Text.Wrap
                        text: row.required.length > 0 ? page.host.fill(qsTr("Verlangt von: %1"), [page.host.quoted(row.required)])
                                                      : qsTr("Von keinem Prüfschritt verlangt")
                        color: Theme.muted
                        font.pixelSize: 12
                    }
                    Text {
                        objectName: "profileWorn"
                        textFormat: Text.PlainText
                        width: Math.min(implicitWidth, inner.width)
                        wrapMode: Text.Wrap
                        text: row.reviewers.length > 0 ? page.host.fill(qsTr("Reviewer: %1"), [page.host.people(row.reviewers.map(r => r.uid))])
                                                       : qsTr("Noch kein Reviewer")
                        color: Theme.muted
                        font.pixelSize: 12
                    }
                }
                NoticeBox {
                    objectName: "profileStillUsed"
                    visible: !row.gone && row.asked
                    Layout.fillWidth: true
                    level: "warn"
                    title: page.host.fill(qsTr("„%1“ wird noch gebraucht."), [row.name.trim()])
                    text: page.host.sentences([
                        row.required.length === 0 ? "" : page.host.fill(row.required.length === 1
                            ? qsTr("%1 nimmt danach jeden Reviewer.") : qsTr("%1 nehmen danach jeden Reviewer."), [page.host.quoted(row.required)]),
                        row.stillWorn.length === 0 ? "" : qsTr("Reviewer, die es noch tragen: %1.").arg(row.stillWorn.length)])
                    Flow {
                        id: choice
                        Layout.fillWidth: true
                        spacing: 8
                        UpdateButton {
                            id: keep
                            objectName: "profileKeep"
                            singleHeight: 28
                            text: qsTr("Behalten")
                            onClicked: { page.host.restFocus(); page.asking = ""; row.focusName() }
                        }
                        UpdateButton {
                            objectName: "profileDrop"
                            role: "Warning"
                            singleHeight: 28
                            enabled: !page.host.settling
                            width: Math.min(implicitWidth, choice.width)
                            wrapText: true
                            text: qsTr("Trotzdem entfernen")
                            onClicked: page.drop(row.sid)
                        }
                    }
                }
            }
        }
    }
}
