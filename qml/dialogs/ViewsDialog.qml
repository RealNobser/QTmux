import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QTmux

// Gespeicherte Sichten (QTMUX-210): Liste, umbenennen, löschen mit Rückfrage. „Wiederherstellen …“ zeigt erst die Vorschau
// (ViewRestoreDialog). Dateien, die sich nicht lesen lassen, stehen mit ihrem Grund in der Liste und lassen sich nur löschen.
AppDialog {
    id: dlg
    width: parent ? Math.min(560, parent.width - 16) : 560
    height: parent ? Math.min(implicitHeight, parent.height - 16) : implicitHeight
    closePolicy: Popup.NoAutoClose        // Esc geht erst eine Stufe zurück, siehe unten
    forgetFocus: true

    required property SavedViews views
    signal restoreRequested(string id)
    signal saveRequested()

    property var entries: []
    property int skipped: 0
    property string phase: "list"         // list | rename | remove
    property string message: ""
    property string chosen: ""            // Dateiname; nie die Stelle in der Liste
    readonly property var entry: entries.find(e => e.file === chosen) || null

    title: phase === "rename" ? qsTr("Sicht umbenennen") : phase === "remove" ? qsTr("Sicht löschen?") : qsTr("Sichten")
    shownState: phase + chosen

    function start() {
        message = ""
        phase = "list"
        read("")
        open()
        toList()
    }
    function read(keep) {
        const all = views.list()
        entries = all.entries
        skipped = all.skipped
        chosen = entries.some(e => e.file === keep) ? keep : entries.length > 0 ? entries[0].file : ""
    }
    function toList() {
        restFocus()
        phase = "list"
        rows.currentIndex = Math.max(0, entries.findIndex(e => e.file === chosen))
        if (entries.length > 0) rows.forceActiveFocus(Qt.TabFocusReason)
        else cancelButton.forceActiveFocus(Qt.TabFocusReason)
    }
    function choose(index) { if (index >= 0 && index < entries.length) chosen = entries[index].file }
    function restore() {
        if (!entry || !entry.readable || settling) return
        const id = entry.id
        close()
        restoreRequested(id)
    }
    function askRename() {
        if (!entry || !entry.readable) return
        message = ""
        restFocus()
        phase = "rename"
        nameField.text = entry.name
        nameField.selectAll()
        nameField.forceActiveFocus(Qt.TabFocusReason)
    }
    function askRemove() {
        if (!entry) return
        message = ""
        restFocus()
        phase = "remove"
        cancelButton.forceActiveFocus(Qt.TabFocusReason)
    }
    function rename() {
        message = views.rename(entry.id, nameField.text)
        if (message.length > 0) return
        read(chosen)
        toList()
    }
    function remove() {
        if (settling || !entry) return
        message = views.remove(entry.file)
        read(chosen)
        toList()
    }
    function back() {
        message = ""
        if (phase === "list") close()
        else toList()
    }
    function meta(e) {
        if (!e.readable) return e.problem
        const parts = [e.when.toLocaleString(Qt.locale(App.language), Locale.ShortFormat),
                       e.windows === 1 ? qsTr("1 Fenster") : qsTr("%1 Fenster").arg(e.windows),
                       e.sessions === 1 ? qsTr("1 Sitzung") : qsTr("%1 Sitzungen").arg(e.sessions),
                       e.history ? qsTr("mit Verlauf") : qsTr("ohne Verlauf")]
        if (e.foreign) parts.push(qsTr("von einer anderen Installation, hier noch nicht wiederherstellbar"))
        return parts.join(" · ")
    }

    standardButtons: Dialog.NoButton
    focusTarget: cancelButton
    ownEnter: true
    enterIsSafe: phase !== "remove"
    buttonArea: buttonRow
    onEnterPressed: {
        for (const b of [cancelButton, restoreButton, renameButton, removeButton, saveButton, renameNow, removeNow])
            if (b.activeFocus && b.visible && b.enabled) { b.clicked(); return }
        if (phase === "list" && restoreButton.enabled) restore()
        else if (phase === "rename") rename()
    }

    ColumnLayout {
        id: parts
        width: dlg.availableWidth
        height: parent ? parent.height : implicitHeight
        spacing: buttonRow.height > 28 ? 6 : 14

        Shortcut { sequence: "Escape"; enabled: dlg.visible; onActivated: dlg.back() }
        Text {
            objectName: "viewsEmpty"
            visible: dlg.phase === "list" && dlg.entries.length === 0
            Layout.fillWidth: true
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            text: qsTr("Es gibt noch keine gespeicherte Sicht.")
            color: Theme.muted
            font.pixelSize: 13
        }
        ListView {
            id: rows
            objectName: "viewsList"
            visible: dlg.phase === "list" && dlg.entries.length > 0
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 40
            Layout.preferredHeight: Math.min(320, Math.max(56, contentHeight))
            clip: true
            model: dlg.entries
            boundsBehavior: Flickable.StopAtBounds
            activeFocusOnTab: true
            keyNavigationEnabled: true
            onCurrentIndexChanged: if (activeFocus) dlg.choose(currentIndex)
            Accessible.role: Accessible.List
            Accessible.name: qsTr("Gespeicherte Sichten")
            ScrollBar.vertical: ScrollBar { policy: rows.contentHeight > rows.height ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff }
            delegate: Rectangle {
                id: row
                required property var modelData
                required property int index
                readonly property bool isChosen: modelData.file === dlg.chosen
                width: rows.width - 12
                height: texts.implicitHeight + 12
                radius: 6
                color: isChosen ? Theme.bgMain : "transparent"
                border.width: 1
                border.color: isChosen && rows.activeFocus ? Theme.accent : isChosen ? Theme.border : "transparent"
                Accessible.role: Accessible.ListItem
                Accessible.name: modelData.name + ", " + dlg.meta(modelData)
                Accessible.selected: isChosen
                ColumnLayout {
                    id: texts
                    x: 8; y: 6
                    width: parent.width - 16
                    spacing: 2
                    Text {
                        objectName: "viewRowName"
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        text: row.modelData.name
                        color: Theme.textBright
                        font.pixelSize: 13
                        font.bold: true
                    }
                    Text {
                        objectName: "viewRowMeta"
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                        text: dlg.meta(row.modelData)
                        color: row.modelData.readable ? Theme.muted : Theme.danger
                        font.pixelSize: 12
                    }
                }
                TapHandler {
                    onTapped: { rows.currentIndex = row.index; dlg.choose(row.index); rows.forceActiveFocus(Qt.MouseFocusReason) }
                    onDoubleTapped: if (restoreButton.enabled) dlg.restore()
                }
            }
        }
        DialogBody {
            objectName: "viewsBody"
            visible: dlg.phase !== "list" || dlg.message.length > 0 || dlg.skipped > 0
            Layout.fillHeight: dlg.phase !== "list"
            Layout.minimumHeight: Math.min(implicitHeight, 28)
            Layout.maximumHeight: implicitHeight
            spacing: 10
            Text {
                visible: dlg.phase === "list" && dlg.skipped > 0
                Layout.fillWidth: true
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                text: dlg.skipped === 1 ? qsTr("Eine weitere Datei zeigt QTmux nicht: Es sind zu viele.") : qsTr("%1 weitere Dateien zeigt QTmux nicht: Es sind zu viele.").arg(dlg.skipped)
                color: Theme.muted
                font.pixelSize: 12
            }
            DialogField {
                id: nameField
                objectName: "viewNewName"
                visible: dlg.phase === "rename"
                Layout.fillWidth: true
                maximumLength: 200
                faulty: dlg.message.length > 0
                Accessible.name: qsTr("Name der Sicht")
                onTextEdited: dlg.message = ""
            }
            Text {
                objectName: "viewRemoveText"
                visible: dlg.phase === "remove"
                Layout.fillWidth: true
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                text: dlg.entry ? qsTr("„%1“ wird gelöscht. Offene Sitzungen bleiben, wie sie sind. Das lässt sich nicht rückgängig machen.").arg(dlg.entry.name) : ""
                color: Theme.textBright
                font.pixelSize: 13
            }
            Text {
                objectName: "viewsMessage"
                visible: dlg.message.length > 0
                Layout.fillWidth: true
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                text: dlg.message
                color: Theme.danger
                font.pixelSize: 13
            }
        }
        Flow {
            id: buttonRow
            Layout.fillWidth: true
            layoutDirection: Qt.RightToLeft
            spacing: 8
            component RowButton: UpdateButton {
                singleHeight: 28
                wrapText: true
                width: Math.min(implicitWidth, dlg.availableWidth)
            }
            RowButton {
                id: restoreButton
                objectName: "viewRestore"
                visible: dlg.phase === "list" && dlg.entries.length > 0
                role: "Primary"
                text: qsTr("Wiederherstellen …")
                enabled: !!dlg.entry && dlg.entry.readable && !dlg.entry.foreign && !dlg.settling
                onClicked: dlg.restore()
            }
            RowButton {
                id: saveButton
                objectName: "viewsSave"
                visible: dlg.phase === "list" && dlg.entries.length === 0
                role: "Primary"
                text: qsTr("Sicht speichern …")
                onClicked: { dlg.close(); dlg.saveRequested() }
            }
            RowButton {
                id: renameButton
                objectName: "viewRename"
                visible: dlg.phase === "list" && dlg.entries.length > 0
                text: qsTr("Umbenennen …")
                enabled: !!dlg.entry && dlg.entry.readable
                onClicked: dlg.askRename()
            }
            RowButton {
                id: removeButton
                objectName: "viewRemove"
                visible: dlg.phase === "list" && dlg.entries.length > 0
                text: qsTr("Löschen …")
                enabled: !!dlg.entry
                onClicked: dlg.askRemove()
            }
            RowButton {
                id: renameNow
                objectName: "viewRenameNow"
                visible: dlg.phase === "rename"
                role: "Primary"
                text: qsTr("Umbenennen")
                enabled: nameField.text.trim().length > 0
                onClicked: dlg.rename()
            }
            RowButton {
                id: removeNow
                objectName: "viewRemoveNow"
                visible: dlg.phase === "remove"
                role: "Warning"
                text: qsTr("Löschen")
                enabled: !dlg.settling
                onClicked: dlg.remove()
            }
            RowButton {
                id: cancelButton
                objectName: "viewsCancel"
                text: dlg.phase === "list" ? qsTr("Schließen") : qsTr("Abbrechen")
                onClicked: dlg.back()
            }
        }
    }
}
