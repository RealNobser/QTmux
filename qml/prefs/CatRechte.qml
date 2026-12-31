pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QTmux

// Kategorie „Rechte der Rollen“ (QTMUX-169): der Schalter „Rechte durchsetzen“, die Stufe für nicht
// erkannte Aufrufer und darunter, was abgelehnt worden wäre. Alles kommt aus `RoleRights` und wirkt
// sofort. 🔑 Beide Einstellungen stehen bewusst nicht in `SettingsIo`: Weder eine importierte Datei noch
// „Zurücksetzen“ soll still Rechte abschalten.
CatPage {
    id: page
    heading: qsTr("Rechte der Rollen")
    subtitle: qsTr("Was Agenten über MCP dürfen, hängt an ihrer Rolle.")

    property RoleRights rights: RoleRights {}

    readonly property var levels: page.rights.unknownCallerLevels()
    readonly property var level: levels.find(l => l.key === page.rights.unknownCaller) || levels[0]
    property string errorText: ""
    property var report: ({ rows: [], more: 0, hasSetup: false, complete: true, error: "" })
    function refresh() { page.report = page.rights.refusals(7) }
    Component.onCompleted: page.refresh()

    function dateText(d) { return Qt.formatDateTime(d, Qt.locale(App.language).dateTimeFormat(Locale.ShortFormat)) }
    function times(n) { return n === 1 ? qsTr("einmal") : qsTr("%1-mal").arg(n) }

    PrefAnchor {
        settingKey: "rechte.enforce"
        page: page
        PrefGroup {
            PrefRow {
                title: qsTr("Rechte durchsetzen")
                description: !page.rights.switchable ? page.rights.unavailableText
                           : page.rights.enforcing ? qsTr("Ein: QTmux lehnt ab, was die Rolle einer Sitzung nicht erlaubt.")
                                              : qsTr("Aus: QTmux lehnt nichts wegen einer Rolle ab. Es schreibt mit, was abgelehnt worden wäre.")
                rowEnabled: page.rights.switchable || page.rights.enforcing   // ausschalten geht immer
                AppSwitch {
                    objectName: "enforceSwitch"
                    checked: page.rights.enforcing
                    Accessible.name: qsTr("Rechte durchsetzen")
                    onToggled: {
                        page.errorText = page.rights.setEnforcing(checked)
                        checked = Qt.binding(() => page.rights.enforcing)   // abgelehnt: zurück auf den wahren Stand
                    }
                }
            }
            PrefRow {
                objectName: "unknownRow"
                title: qsTr("Nicht erkannte Programme")
                // Ohne geladenen Aufbau liest auch „Wie heute“ nur (`roleenforce::judgeWithoutStructure`).
                description: (page.report.notLoaded === true && page.rights.enforcing && page.level.key === "allow"
                              ? qsTr("Familien, Projekte und Rollen sind nicht geladen. Ein Programm, das QTmux keiner Sitzung zuordnen kann, liest so lange alles, ändert aber nichts. Kann QTmux das Programm selbst nicht feststellen, lehnt es den Aufruf ab.")
                              : page.level.text) + " " + qsTr("Gilt nur, solange Rechte durchgesetzt werden.")
                controlWidth: 160
                AppComboBox {
                    objectName: "unknownBox"
                    Layout.fillWidth: true
                    textRole: "label"
                    model: page.levels
                    currentIndex: page.levels.findIndex(l => l.key === page.rights.unknownCaller)
                    Accessible.name: qsTr("Nicht erkannte Programme")
                    onActivated: (i) => {
                        page.errorText = page.rights.setUnknownCaller(page.levels[i].key)
                        currentIndex = Qt.binding(() => page.levels.findIndex(l => l.key === page.rights.unknownCaller))
                    }
                }
            }
        }
    }
    Text {
        objectName: "rightsError"
        textFormat: Text.PlainText
        visible: page.errorText.length > 0
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        text: qsTr("Nicht geändert: %1").arg(page.errorText)
        color: Theme.danger
        font.pixelSize: 12
    }

    PrefAnchor {
        settingKey: "rechte.report"
        page: page
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 8
            RowLayout {
                Layout.fillWidth: true
                SectionLabel { Layout.fillWidth: true; text: qsTr("Abgelehnte Aufrufe") }
                UpdateButton {
                    objectName: "reportRefresh"
                    role: "Quiet"
                    implicitHeight: 24
                    font.pixelSize: 12
                    text: qsTr("Neu lesen")
                    onClicked: page.refresh()
                }
            }
            // Von wann bis heute die Zahlen gelten. Reicht das Protokoll nicht so weit zurück, steht das da.
            Text {
                objectName: "reportRange"
                textFormat: Text.PlainText
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: page.report.error.length > 0 ? Theme.danger : Theme.textDim
                font.pixelSize: 12
                text: {
                    const r = page.report
                    if (r.error.length > 0) return r.error
                    if (r.notLoaded === true)
                        return page.rights.enforcing ? qsTr("Familien, Projekte und Rollen sind nicht geladen. Agenten dürfen so lange höchstens lesen. Was deshalb abgelehnt wird, schreibt QTmux nicht mit.")
                                                     : qsTr("Familien, Projekte und Rollen sind nicht geladen. So lange wird nichts wegen einer Rolle abgelehnt und dazu nichts mitgeschrieben.")
                    if (!r.hasSetup) return qsTr("Es gibt noch kein Projekt mit Rollen. Ohne sie wird nichts wegen einer Rolle abgelehnt und nichts mitgeschrieben.")
                    // Leeres Protokoll: Es belegt nichts, auch nicht, dass nichts geschah.
                    if (isNaN(r.since))
                        return page.rights.enforcing ? qsTr("Das Protokoll ist noch leer. Mitgeschrieben wird ab jetzt, was abgelehnt wird.")
                                                     : qsTr("Das Protokoll ist noch leer. Mitgeschrieben wird ab jetzt, was abgelehnt worden wäre.")
                    const from = page.dateText(r.since)
                    const out = [r.complete ? qsTr("Seit %1.").arg(from)
                                            : qsTr("Seit %1; weiter reicht das Protokoll nicht zurück.").arg(from)]
                    if (r.rows.length === 0) out.push(qsTr("In dieser Zeit wäre nichts abgelehnt worden."))
                    out.push(qsTr("Nicht erkannte Programme stehen nicht in der Liste."))
                    return out.join(" ")
                }
            }
            Rectangle {
                visible: page.report.rows.length > 0
                Layout.fillWidth: true
                implicitHeight: rowsCol.implicitHeight
                radius: 10
                color: "transparent"
                border.width: 1
                border.color: Theme.border
                ColumnLayout {
                    id: rowsCol
                    anchors.left: parent.left
                    anchors.right: parent.right
                    spacing: 0
                    Repeater {
                        model: page.report.rows
                        delegate: Item {
                            id: refusal
                            required property var modelData
                            required property int index
                            objectName: "refusalRow"
                            Layout.fillWidth: true
                            implicitHeight: refCol.implicitHeight + 16
                            Rectangle { visible: refusal.index > 0; width: parent.width; height: 1; color: Theme.border }
                            ColumnLayout {
                                id: refCol
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                anchors.leftMargin: 16
                                anchors.rightMargin: 16
                                spacing: 1
                                Text {
                                    objectName: "refusalWhat"
                                    textFormat: Text.PlainText
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                    text: (refusal.modelData.roleName.length > 0 ? refusal.modelData.roleName : qsTr("ohne Rolle"))
                                          + "  ·  " + refusal.modelData.tool
                                    color: Theme.textBright
                                    font.pixelSize: 13
                                }
                                Text {
                                    objectName: "refusalCount"
                                    textFormat: Text.PlainText
                                    Layout.fillWidth: true
                                    wrapMode: Text.WordWrap
                                    color: Theme.textDim
                                    font.pixelSize: 12
                                    text: {
                                        const m = refusal.modelData, out = []
                                        if (m.wouldRefuse > 0) out.push(qsTr("wäre %1 abgelehnt worden").arg(page.times(m.wouldRefuse)))
                                        if (m.refused > 0) out.push(qsTr("%1 abgelehnt").arg(page.times(m.refused)))
                                        out.push(qsTr("zuletzt %1").arg(page.dateText(m.last)))
                                        return out.join(", ")
                                    }
                                }
                            }
                        }
                    }
                }
            }
            Text {
                objectName: "reportMore"
                textFormat: Text.PlainText
                visible: page.report.more > 0
                text: page.report.more === 1 ? qsTr("und 1 weitere Zeile") : qsTr("und %1 weitere Zeilen").arg(page.report.more)
                color: Theme.textDim
                font.pixelSize: 12
            }
        }
    }
}
