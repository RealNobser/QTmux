import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QTmux

// Wiederherstellungsbericht (QTMUX-166, Entwurf Tafel 6): eine Hinweiszeile über der
// Terminalfläche, 36 px, kein Fenster, kein Fokuswechsel. „Welche?“ klappt die Liste der
// Agenten auf, die nicht exakt zurück sind; ein Klick auf einen Eintrag öffnet sein
// Terminal. Die Zahlen und Einträge kommen fertig aus `SessionModel::restoreReport`
// (Regeln: core/RestoreReport.h) — hier wird nur gezeichnet und getextet.
// Gezählt werden Agenten, nicht Sitzungen ohne Agent (Entscheid 8). Daneben stehen Terminals, deren früherer Verlauf
// sich nicht lesen ließ (QTMUX-238), gleich ob mit Agent.
Rectangle {
    id: root

    /// Der Bericht: {agents, exact, notExact, items:[{sessionId, title, outcome, historyUnread}], historyUnread}.
    property var report: ({})
    /// Der Lauf davor endete hart; `savedAtText` nennt, von wann der Stand ist (leer =
    /// unbekannt).
    property bool hardEnd: false
    property string savedAtText: ""
    readonly property string countText:
        qsTr("%1 von %2 Agenten sind exakt zurück. %3 nicht.")
            .arg(root.report.exact || 0).arg(root.report.agents || 0).arg(root.report.notExact || 0)
    readonly property string hardEndText:
        root.savedAtText.length > 0
            ? qsTr("Nicht sauber beendet. Stand von %1 wiederhergestellt; der Verlauf im Terminal kann älter sein.").arg(root.savedAtText)
            : qsTr("Nicht sauber beendet. Der Verlauf im Terminal kann älter sein.")
    readonly property int unread: root.report.historyUnread || 0
    readonly property string unreadText: root.unread === 0 ? ""
        : root.unread === 1 ? qsTr("Bei einem Terminal ließ sich der frühere Verlauf nicht lesen; er bleibt gespeichert.")
        : qsTr("Bei %1 Terminals ließ sich der frühere Verlauf nicht lesen; er bleibt gespeichert.").arg(root.unread)
    /// Gruppe je Sitzung für die zweite Zeile eines Eintrags (leer = keine).
    property var groupOf: function(sessionId) { return "" }
    /// Schrift der Nummern (die Terminalschrift, wie in Seitenleiste und Statusleiste).
    property string monoFamily: ""
    /// Das ×-Symbol (kommt aus dem Symbolsatz des Hauptfensters).
    property url closeIcon
    signal dismissed()
    signal sessionChosen(int sessionId)
    /// Die Liste ist zu: Der Aufrufer gibt den Tastaturfokus ans Terminal zurück.
    signal listClosed()

    function openList() { list.open() }
    function closeList() { list.close() }

    // Der eine Satz Grund je Ergebnis (`RestoreOutcome` als Zahl).
    function reasonText(outcome) {
        switch (outcome) {
        case 2: return qsTr("Der Agent meldet seine Kennung nicht. Es läuft ein neues Gespräch.")
        case 3: return qsTr("Mehrere Agenten in diesem Ordner, Kennung nicht bekannt. Es läuft ein neues Gespräch.")
        case 4: return qsTr("Einstellung „Jüngste im Verzeichnis“: Es läuft das jüngste Gespräch dieses Ordners.")
        case 5: return qsTr("Kennung nicht bekannt. Einmalig läuft das jüngste Gespräch dieses Ordners.")
        case 6: return qsTr("Einstellung „Auswahl beim Start“: Sie wählen das Gespräch selbst.")
        case 8: return qsTr("Der Agent kann ein Gespräch nicht gezielt fortsetzen. Es läuft ein neues.")
        case 9: return qsTr("Gespräch nicht gefunden. Der Agent ist frisch gestartet.")
        }
        return ""
    }

    function reasonOf(item) {
        const out = [root.reasonText(item.outcome)]
        if (item.historyUnread === true)
            out.push(qsTr("Der frühere Verlauf ließ sich nicht lesen. Beim nächsten Start versucht QTmux es wieder; was bis dahin im Terminal steht, wird nicht gespeichert."))
        return out.filter(s => s.length > 0).join(" ")
    }

    implicitHeight: 36
    color: Theme.bgSidebar
    Accessible.role: Accessible.AlertMessage
    Accessible.name: summary.text

    Rectangle {   // Linie unten
        anchors.bottom: parent.bottom
        width: parent.width; height: 1
        color: Theme.border
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 12
        anchors.rightMargin: 6
        spacing: 10

        Rectangle {
            implicitWidth: 8; implicitHeight: 8; radius: 4
            color: Theme.warn
            Layout.alignment: Qt.AlignVCenter
        }
        Text {
            textFormat: Text.PlainText
            id: summary
            objectName: "restoreSummary"
            // Die Zahl zuerst: Sie ist der Teil, zu dem es etwas zu tun gibt; wird die
            // Zeile zu lang, fällt das Ende weg (der Tooltip zeigt alles).
            text: [(root.report.notExact || 0) > 0 || (!root.hardEnd && root.unread === 0) ? root.countText : "",
                   root.unreadText, root.hardEnd ? root.hardEndText : ""].filter(s => s.length > 0).join(" ")
            color: Theme.textBright
            font.pixelSize: 12
            elide: Text.ElideRight
            Layout.fillWidth: false
            Layout.maximumWidth: root.width - (link.visible ? 160 : 70)
            HoverHandler { id: summaryHover }
            AppToolTip { visible: summaryHover.hovered && summary.truncated; text: summary.text }
        }
        Text {
            id: link
            text: qsTr("Welche?")
            visible: (root.report.notExact || 0) + root.unread > 0
            color: Theme.accent
            font.pixelSize: 12
            font.underline: linkHover.hovered || link.activeFocus
            activeFocusOnTab: true
            Accessible.role: Accessible.Link
            Accessible.name: text
            Keys.onReturnPressed: list.opened ? list.close() : list.open()
            Keys.onEnterPressed: list.opened ? list.close() : list.open()
            Keys.onSpacePressed: list.opened ? list.close() : list.open()
            HoverHandler { id: linkHover; cursorShape: Qt.PointingHandCursor }
            TapHandler { onTapped: list.opened ? list.close() : list.open() }
        }
        Item { Layout.fillWidth: true }
        IconToolButton {
            id: closeBtn
            icon.source: root.closeIcon
            icon.width: 14; icon.height: 14
            implicitWidth: 28; implicitHeight: 26
            Layout.alignment: Qt.AlignVCenter
            tip: qsTr("Hinweis schließen")
            Accessible.name: tip
            onClicked: { list.close(); root.dismissed() }
        }
    }

    Popup {
        id: list
        x: Math.max(8, Math.min(link.x, root.width - width - 8))
        y: root.height + 2
        width: Math.min(440, root.width - 16)
        // Viele Einträge rollen, statt unten aus dem Fenster zu laufen.
        height: Math.min(implicitHeight, Math.max(120, (root.Window.height || 600) - (visible ? root.mapToItem(null, 0, 0).y : 0) - root.height - 12))
        padding: 10
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
        background: AppPopupBg { DialogFocusGuard { popup: list } }
        // Tastatur: Die offene Liste nimmt den Fokus (Tab landete sonst im Terminal, das
        // ihn selbst braucht). Pfeiltasten und Tab wandern durch die Einträge, Enter
        // öffnet, Esc schließt; danach geht der Fokus zurück ans Terminal. Die
        // Hinweiszeile selbst nimmt weiterhin nie den Fokus.
        focus: true
        onOpened: { const first = entries.itemAt(0); if (first) first.forceActiveFocus() }
        onClosed: root.listClosed()
        contentItem: ColumnLayout {
            spacing: 6
            Text {
                text: qsTr("Nicht exakt wiederhergestellt")
                color: Theme.textBright
                font.pixelSize: 13
                font.bold: true
                Layout.fillWidth: true
            }
            DialogBody {
                spacing: 6
                Repeater {
                    id: entries
                    model: root.report.items || []
                    delegate: Rectangle {
                        id: entry
                        objectName: "restoreEntry" + index
                        required property var modelData
                        required property int index
                        readonly property string group: root.groupOf(modelData.sessionId)
                        Layout.fillWidth: true
                        implicitHeight: entryCol.implicitHeight + 10
                        radius: 6
                        color: (entryHover.hovered || entry.activeFocus) ? Theme.sidebarHover : "transparent"
                        activeFocusOnTab: true
                        Accessible.role: Accessible.Button
                        Accessible.name: modelData.title + " #" + modelData.sessionId
                        Keys.onReturnPressed: { list.close(); root.sessionChosen(modelData.sessionId) }
                        Keys.onEnterPressed: { list.close(); root.sessionChosen(modelData.sessionId) }
                        Keys.onDownPressed: { const n = entries.itemAt(index + 1); if (n) n.forceActiveFocus() }
                        Keys.onUpPressed: { const p = entries.itemAt(index - 1); if (p) p.forceActiveFocus() }
                        ColumnLayout {
                            id: entryCol
                            anchors.left: parent.left; anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.leftMargin: 8; anchors.rightMargin: 8
                            spacing: 2
                            RowLayout {
                                spacing: 6
                                Text {
                                    textFormat: Text.PlainText   // Titel kommen von Programmen
                                    text: entry.modelData.title
                                    color: Theme.textBright
                                    font.pixelSize: 12
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }
                                Text {
                                    visible: entry.group.length > 0
                                    textFormat: Text.PlainText
                                    text: entry.group
                                    color: Theme.textDim
                                    font.pixelSize: 11
                                    elide: Text.ElideRight
                                    Layout.maximumWidth: 140
                                }
                                Text {
                                    textFormat: Text.PlainText
                                    text: "#" + entry.modelData.sessionId
                                    color: Theme.textDim
                                    font.pixelSize: 10
                                    font.family: root.monoFamily
                                }
                            }
                            Text {
                                textFormat: Text.PlainText
                                objectName: "restoreReason" + entry.index
                                text: root.reasonOf(entry.modelData)
                                color: Theme.textDim
                                font.pixelSize: 11
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
                        }
                        HoverHandler { id: entryHover; cursorShape: Qt.PointingHandCursor }
                        TapHandler { onTapped: { list.close(); root.sessionChosen(entry.modelData.sessionId) } }
                    }
                }
            }
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 1
                color: Theme.border
            }
            Text {
                textFormat: Text.PlainText
                objectName: "restoreFoot"
                // Nur das Belegte (Entscheid 7).
                text: (root.report.exact || 0) > 0
                      ? qsTr("Klicken öffnet das Terminal. Alle übrigen Agenten haben ihr Gespräch zurück.")
                      : qsTr("Klicken öffnet das Terminal.")
                color: Theme.textDim
                font.pixelSize: 11
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
        }
    }
}
