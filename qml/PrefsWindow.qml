pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import QtQuick.Effects
import QtCore
import QTmux

// Nicht-modales Einstellungsfenster mit Kategorie-Rail links und View rechts
// (QTMUX-47, Umsetzungsanweisung Schritt 2, Variante 1c). Ersetzt den modalen
// settingsDialog; die Kategorie-Inhalte ziehen in Schritt 3 als qml/prefs/Cat*.qml ein.
Window {
    id: root
    // 1c: großzügiges Fenster mit Vorschau-Spalte.
    width: 1060
    height: 700
    minimumWidth: 820
    minimumHeight: 560
    flags: Qt.Window
    title: qsTr("Einstellungen")
    color: Theme.bgMain

    // Schließen und Beenden übernehmen das Feld mit Fokus (nichts geht still verloren).
    CommitOnClose { id: commitOnClose; window: root }

    // Ein separates Window erbt die überschriebene palette des ApplicationWindow NICHT
    // (sonst wären Basic-Controls im Hell-Modus falsch gefärbt) — deshalb hier derselbe
    // palette.*-Block wie in Main.qml. Popups/Menüs brauchen zusätzlich ihre eigene
    // Palette + AppPopupBg (kommt mit den Kategorie-Seiten).
    palette.window: Theme.bgMain
    palette.windowText: Theme.textBright
    palette.base: Theme.bgElevated
    palette.alternateBase: Theme.bgSidebar
    palette.text: Theme.textBright
    palette.button: Theme.bgElevated
    palette.buttonText: Theme.textBright
    palette.highlight: Theme.accent
    palette.highlightedText: Theme.accentText
    palette.mid: Theme.border
    palette.dark: Theme.border
    palette.placeholderText: Theme.textDim
    palette.toolTipBase: Theme.bgElevated
    palette.toolTipText: Theme.textBright

    // Aktuelle Kategorie (ID); steuert den View. Persistiert (ui/prefsCategory).
    property string category: "allgemein"
    // Ziel-Einstellung eines Sprungs (Suche/Deep-Link) — von der Kategorie-Seite gelesen
    // und nach dem Hervorheben zurückgesetzt. Wird in Schritt 7 genutzt.
    property string pendingSetting: ""

    // Läuft gerade eine Kürzel-Inline-Aufnahme (Schritt 5)? Solange true, deaktiviert
    // Main.qml alle globalen App-Shortcuts, damit die gedrückten Tasten aufgenommen
    // statt ausgeführt werden. Wird von der Hotkeys-Seite gesetzt/zurückgesetzt.
    property bool capturing: false

    // --- Brücken zu Main.qml ------------------------------------------------
    // Ein eigenes Window sieht die IDs aus Main.qml (window, sessions, mcp, die
    // modalen Editier-Dialoge) NICHT — sie werden hier als Handles hereingereicht
    // und von den Kategorie-Seiten über `host.*` genutzt. Globale Singletons
    // (Theme, App, ColorSchemes, Profiles, Hotkeys, Vault, AgentEvents, Plugins)
    // sind dagegen Context-Properties und überall direkt verfügbar.
    property var app                 // ApplicationWindow (Terminal-Einstellungen, Helfer)
    property var sessions            // SessionModel
    property var mcp                 // McpServer
    property var profileEditDialog   // Profil anlegen/bearbeiten (bleibt modal)
    property var secretEditDialog    // Secret anlegen/bearbeiten (bleibt modal)
    property var masterPwDialog      // Master-Passwort ändern (bleibt modal)
    property var schemeFileDialog    // Farbschema-Import-Dateidialog
    property var roleSetup           // RoleSetup (Vorlage des Rollensatzes, Hinweis „Projekt erkannt“)

    // Icon-Pfad-Helfer (window.icon ist hier nicht erreichbar — eigenes Fenster).
    function iconSrc(name) { return "qrc:/icons/" + name + ".svg" }

    // Öffnet das Fenster, optional auf eine Kategorie + Einstellung. Ein zweiter Aufruf
    // öffnet KEIN zweites Fenster, sondern hebt das bestehende nach vorn.
    function open(categoryId, settingKey) {
        if (categoryId && categoryId.length > 0) selectCategory(categoryId)
        if (settingKey && settingKey.length > 0) pendingSetting = settingKey
        if (!visible) {
            // Beim ersten Öffnen versetzt zum Hauptfenster platzieren, damit die Sidebar
            // sichtbar bleibt (Teil B). Nur wenn keine gespeicherte Position vorliegt.
            if (x <= 0 && y <= 0) { x = 120; y = 90 }
            // Dieses Fenster persistiert seine Position genauso wie das Hauptfenster
            // (`ui/prefsX|Y`) — und wäre nach einem Monitorwechsel genauso unsichtbar.
            // Prüfung VOR dem Anzeigen, damit es gar nicht erst daneben aufblitzt.
            if (app && app.ensureWindowOnScreen(root))
                console.log("QTmux: Einstellungsfenster lag außerhalb aller Bildschirme — zurückgeholt.")
            show()
        }
        raise()
        requestActivate()
    }

    // Persistenz: Position/Größe und zuletzt gewählte Kategorie. Die Design-Referenz
    // nennt ui/prefsGeometry + ui/prefsCategory; Geometrie hier als Einzelkomponenten,
    // da QML-Settings keinen Rect an einen Schlüssel binden.
    Settings {
        id: prefsSettings
        category: "ui"
        Component.onCompleted: prefsCategoryChanged()   // nicht überflüssig, siehe Main.qml (QTMUX-246)
        property alias prefsX: root.x
        property alias prefsY: root.y
        property alias prefsWidth: root.width
        property alias prefsHeight: root.height
        property alias prefsCategory: root.category
    }

    // Kategorien und Zuordnung nach Tabelle A4 der Design-Referenz.
    readonly property var categories: [
        { id: "allgemein",       icon: "gear",            label: qsTr("Allgemein") },
        // Online-Update, Vertrag V2 (K2): eigene Seite wie in den Widgets-Apps; der Name
        // kommt aus dem Hub-Katalog wie jeder Satz der Seite.
        { id: "updates",         icon: "arrow-circle-up", label: Updates.textRevision >= 0 ? Updates.text("set.section") : "" },
        { id: "erscheinungsbild",icon: "moon",            label: qsTr("Erscheinungsbild") },
        { id: "terminal",        icon: "terminal-window", label: qsTr("Darstellung & Shell") },
        { id: "eingabe",         icon: "clipboard",       label: qsTr("Eingabe & Zwischenablage") },
        { id: "agenten",         icon: "robot",           label: qsTr("Agenten & MCP") },
        { id: "rollensatz",      icon: "shield-check",    label: qsTr("Rollensatz") },
        { id: "rechte",          icon: "lock-key",        label: qsTr("Rechte der Rollen") },
        { id: "hotkeys",         icon: "command",         label: qsTr("Tastenkürzel") },
        { id: "verbindungen",    icon: "bookmark",        label: qsTr("Verbindungen") },
        { id: "vault",           icon: "key",             label: qsTr("Secrets-Vault") },
        { id: "erweiterungen",   icon: "plugs",           label: qsTr("Erweiterungen") }
    ]

    // Rail-Gliederung (Design 1a, Teil C2): drei Gruppen über denselben neun Kategorien.
    // `categories` bleibt bewusst die flache Liste der ECHTEN Kategorien — sie ist die
    // Quelle für den Loader, die Suche und die Befehlspalette in Main.qml
    // (`prefs.categories`). Die Überschriften leben nur in dieser Anzeige-Liste; damit
    // überspringt die Tastatur-Navigation sie automatisch, ohne Sonderfall.
    readonly property var railGroups: [
        { heading: qsTr("Arbeitsplatz"), ids: ["allgemein", "updates", "erscheinungsbild"] },
        { heading: qsTr("Terminal"),     ids: ["terminal", "eingabe", "hotkeys"] },
        { heading: qsTr("Agenten & Geräte"), ids: ["agenten", "rollensatz", "rechte", "verbindungen", "vault", "erweiterungen"] }
    ]
    // Flache Zeichenliste für den Repeater: {heading} oder {cat}.
    readonly property var railItems: {
        const out = []
        for (let g = 0; g < railGroups.length; ++g) {
            out.push({ heading: railGroups[g].heading, cat: null })
            for (let i = 0; i < railGroups[g].ids.length; ++i) {
                const id = railGroups[g].ids[i]
                for (let k = 0; k < categories.length; ++k)
                    if (categories[k].id === id) out.push({ heading: "", cat: categories[k] })
            }
        }
        return out
    }

    // Badge je Kategorie (Statusanzeige, kein Selbstzweck — s. Design-Referenz A4):
    // zeigt nur, was man von außen wissen will (aktives Schema, Anzahl Abos/Profile/
    // Plugins, geänderte Kürzel, Vault-Sperrzustand). `badgeRev` erzwingt die
    // Neuauswertung bei Registry-Änderungen, deren Quelle eine Methode statt einer
    // beobachtbaren Property ist (AgentEvents.subscriptions()).
    property int badgeRev: 0
    Connections { target: AgentEvents; function onSubscriptionsChanged() { root.badgeRev++ } }
    Connections { target: Hotkeys;     function onChanged()             { root.badgeRev++ } }
    function badgeFor(id) {
        root.badgeRev   // Abhängigkeit erzwingen
        switch (id) {
        case "erscheinungsbild":
            // Ohne den eigenen Namen als Präfix: „QTmux Dunkel" ist in der 236 px breiten
            // Rail so lang, dass die Kategorie zu „Erscheinu…" verkürzt wird — die Kategorie
            // ist aber das Wichtigere. Der volle Schemaname steht auf der Seite selbst.
            return ColorSchemes.current.replace(/^QTmux\s+/, "")
        case "agenten": {
            const n = AgentEvents.subscriptions().length
            return n > 0 ? qsTr("%1 Abos").arg(n) : ""
        }
        case "hotkeys": {
            let n = 0
            const ids = Hotkeys.actionIds()
            for (let i = 0; i < ids.length; ++i)
                if (Hotkeys.bindings[ids[i]] !== Hotkeys.defaultSequence(ids[i])) n++
            return n > 0 ? qsTr("%1 geändert").arg(n) : ""
        }
        case "verbindungen": {
            const n = Profiles.profiles.length
            return n > 0 ? String(n) : ""
        }
        case "vault":
            return Vault.unlocked ? "" : qsTr("gesperrt")
        case "erweiterungen": {
            const n = Plugins.backendTypes.length
            return n > 0 ? String(n) : ""
        }
        }
        return ""
    }

    // Kategorie wechseln (Rail-Klick / Tastatur).
    // Vorher das Feld mit Fokus übernehmen: Der Wechsel baut die Seite ab, und das Getippte wäre fort.
    function selectCategory(id) { commitOnClose.commit(); category = id }
    // Während die neue Seite entsteht: Sie nimmt der Leiste den Fokus dann nicht weg, sonst endeten die Pfeile dort.
    property bool byArrow: false
    function selectDelta(delta) {
        const shown = railItems.filter(r => r.cat !== null).map(r => r.cat.id)
        const i = Math.max(0, Math.min(shown.length - 1, Math.max(0, shown.indexOf(category)) + delta))
        if (shown[i] === category) return
        byArrow = true
        selectCategory(shown[i])
        byArrow = false
    }

    // --- Suche (Schritt 7) --------------------------------------------------
    function categoryLabel(id) {
        for (let i = 0; i < categories.length; ++i)
            if (categories[i].id === id) return categories[i].label
        return id
    }
    // Durchsuchbare Einstellungen: Label + Stichworte je Eintrag, Schlüssel = Sektions-
    // Anker (mehrere Einträge dürfen denselben Anker teilen). Kürzel werden dynamisch aus
    // der Registry angehängt (Sprung in die Kürzel-Kategorie).
    readonly property var searchEntries: {
        const e = [
            { cat: "allgemein",        key: "allgemein.general",     label: qsTr("Design"),                            keywords: "design darstellung hell dunkel system theme modus" },
            { cat: "allgemein",        key: "allgemein.general",     label: qsTr("Sprache"),                           keywords: "sprache language deutsch englisch locale" },
            { cat: "allgemein",        key: "allgemein.window",      label: qsTr("Vor dem Beenden nachfragen"),        keywords: "beenden quit schließen rückfrage confirm warnung" },
            { cat: "allgemein",        key: "allgemein.window",      label: qsTr("Vor dem Schließen nachfragen"),      keywords: "schließen fenster pane session terminal rückfrage close confirm warnung versehentlich" },
            { cat: "allgemein",        key: "allgemein.window",      label: qsTr("Sessions beim Start wiederherstellen"), keywords: "sessions sitzungen wiederherstellen restore start neustart layout fenster panes verlauf scrollback leer" },
            { cat: "allgemein",        key: "allgemein.window",      label: qsTr("Quake-Modus"),                       keywords: "quake hotkey einblenden ausblenden global" },
            { cat: "allgemein",        key: "allgemein.energie",     label: qsTr("Ruhezustand verhindern"),            keywords: "ruhezustand schlaf sleep energie akku wach standby agenten arbeiten" },
            { cat: "updates",          key: "updates.check",         label: Updates.textRevision >= 0 ? Updates.text("set.auto") : "",                  keywords: "update updates aktualisierung version neu download herunterladen installer prüfen" },
            { cat: "updates",          key: "updates.proxy",         label: Updates.textRevision >= 0 ? Updates.text("set.proxy.group") : "",           keywords: "proxy netzwerk firma http socks5 server port anmeldung passwort" },
            { cat: "erscheinungsbild", key: "erscheinung.schemes",   label: qsTr("Farbschema (Dunkel)"),               keywords: "farbschema schema dunkel ansi farben iterm ghostty xresources import" },
            { cat: "erscheinungsbild", key: "erscheinung.schemes",   label: qsTr("Farbschema (Hell)"),                 keywords: "farbschema schema hell ansi farben import" },
            { cat: "terminal",         key: "terminal.options",      label: qsTr("Schriftart"),                        keywords: "schrift font monospace terminal" },
            { cat: "terminal",         key: "terminal.options",      label: qsTr("Schriftgröße"),                      keywords: "schriftgröße größe font size zoom" },
            { cat: "terminal",         key: "terminal.options",      label: qsTr("Ligaturen"),                         keywords: "ligaturen firacode glyph programmier calt liga" },
            { cat: "terminal",         key: "terminal.options",      label: qsTr("GPU-Glyph-Atlas"),                   keywords: "gpu rendering glyph atlas qpainter beschleunigung" },
            { cat: "terminal",         key: "terminal.links",        label: qsTr("Programmen melden, dass QTmux Hyperlinks versteht"), keywords: "link links hyperlink url adresse osc8 osc 8 umbrochen umbruch klickbar claude force_hyperlink" },
            { cat: "terminal",         key: "terminal.shell",        label: qsTr("Standard-Shell"),                    keywords: "shell zsh bash powershell cmd standard" },
            { cat: "eingabe",          key: "eingabe.clipboard",     label: qsTr("Auswahl automatisch kopieren"),      keywords: "kopieren auswahl copy select zwischenablage" },
            { cat: "eingabe",          key: "eingabe.clipboard",     label: qsTr("Rechtsklick fügt ein"),              keywords: "rechtsklick einfügen paste zwischenablage" },
            { cat: "eingabe",          key: "eingabe.clipboard",     label: qsTr("Vor mehrzeiligem Einfügen warnen"),  keywords: "einfügen paste warnung mehrzeilig multiline" },
            { cat: "eingabe",          key: "eingabe.clipboard",     label: qsTr("Programme dürfen die Zwischenablage füllen"), keywords: "osc52 osc 52 zwischenablage clipboard ssh container agent kopieren remote" },
            { cat: "eingabe",          key: "eingabe.maus",          label: qsTr("Mausrad in Vollbild-Anwendungen"),   keywords: "maus mausrad scrollen scroll rad wheel vollbild alternate screen codex less vim pfeiltasten 1007" },
            { cat: "agenten",          key: "agenten.restore",       label: qsTr("Agenten beim Start wiederherstellen"), keywords: "agent wiederherstellen neustart restore claude codex starten sitzung" },
            { cat: "agenten",          key: "agenten.restore",       label: qsTr("Unterhaltung fortsetzen"),           keywords: "fortsetzen continue resume unterhaltung konversation agent auswahl gemeldet juengste" },
            { cat: "agenten",          key: "agenten.stall",         label: qsTr("Stillstand melden"),                 keywords: "stillstand haengt haengen eingefroren freeze stall agent dialog systemdialog tcc aufmerksamkeit minuten ueberwachung" },
            { cat: "agenten",          key: "agenten.notifications", label: qsTr("Benachrichtigungen"),                keywords: "agent benachrichtigung abo matrix ereignis subscribe" },
            { cat: "agenten",          key: "agenten.mcp",           label: qsTr("MCP-Server"),                        keywords: "mcp server port agenten steuerung 127.0.0.1 netzwerk lan bind adresse token bearer fernsteuerung 0.0.0.0" },
            { cat: "rollensatz",       key: "rollensatz.template",   label: qsTr("Vorlage des Rollensatzes"),          keywords: "rollensatz rollen vorlage coordinator reviewer tester worker agent modell optionen" },
            { cat: "rollensatz",       key: "rollensatz.hint",       label: qsTr("Hinweis „Projekt erkannt“ zeigen"),  keywords: "projekt erkannt hinweis vorschlag seitenleiste band nie rollen" },
            { cat: "rechte",           key: "rechte.enforce",        label: qsTr("Rechte durchsetzen"),                keywords: "rechte durchsetzen rollen mcp ablehnen erlauben agenten sicherheit nicht erkannt programm" },
            { cat: "rechte",           key: "rechte.report",         label: qsTr("Abgelehnte Aufrufe"),                keywords: "protokoll abgelehnt rechte rollen audit verlauf" },
            { cat: "verbindungen",     key: "verbindungen.list",     label: qsTr("Verbindungsprofile"),                keywords: "verbindung profil ssh seriell sftp profile" },
            { cat: "vault",            key: "vault.section",         label: qsTr("Secrets-Vault"),                     keywords: "vault secret passwort geheimnis master token" },
            { cat: "erweiterungen",    key: "erweiterungen.list",    label: qsTr("Erweiterungen"),                     keywords: "plugin erweiterung backend echo macpcan can" }
        ]
        if (app) {
            const ids = Hotkeys.actionIds()
            for (let i = 0; i < ids.length; ++i)
                e.push({ cat: "hotkeys", key: "hotkeys.list", label: app.hotkeyLabel(ids[i]),
                         keywords: "kürzel shortcut taste " + ids[i] + " " + (Hotkeys.bindings[ids[i]] || "") })
        }
        return e
    }
    readonly property var searchResults: {
        const q = searchQuery.trim().toLowerCase()
        if (q.length === 0) return []
        const out = []
        for (let i = 0; i < searchEntries.length && out.length < 8; ++i) {
            const e = searchEntries[i]
            const hay = (e.label + " " + e.keywords + " " + categoryLabel(e.cat)).toLowerCase()
            if (hay.indexOf(q) >= 0) out.push(e)
        }
        return out
    }
    // Von der Suche gesetzter Text (getrennt vom TextField, damit die Ergebnisliste nicht
    // vom Fokus abhängt).
    property string searchQuery: ""
    readonly property bool searchActive: searchQuery.length > 0

    // Springt zu einem Treffer: Kategorie wechseln, Sektion markieren (pendingSetting →
    // PrefAnchor blendet auf + scrollt), Suche schließen.
    function jumpTo(entry) {
        selectCategory(entry.cat)
        pendingSetting = entry.key
        searchQuery = ""
        searchField.text = ""
    }

    // Esc und ⌘W/Strg+W schließen nur dieses Fenster (nicht die Session im Hauptfenster).
    // Während einer Kürzel-Aufnahme abgeschaltet, damit Esc/⌘W als Kürzel erfassbar sind
    // (die Hotkeys-Seite fängt sie dann selbst ab); bei aktiver Suche fängt Esc erst die
    // Suche ab (leert sie), statt das Fenster zu schließen.
    Shortcut { sequences: ["Escape"]; enabled: !root.capturing && !root.searchActive; onActivated: root.close() }
    Shortcut { sequences: [StandardKey.Close]; enabled: !root.capturing; onActivated: root.close() }
    // ⌘F/Strg+F fokussiert die Suche (Funktion folgt in Schritt 7).
    Shortcut { sequences: [StandardKey.Find]; enabled: !root.capturing; onActivated: searchField.forceActiveFocus() }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Fensterkopf (1c, Maße aus Design 1a C1): Titel + Suchfeld.
        // Die beiden Textknöpfe „Zurücksetzen" und „Import / Export" aus C1 kommen mit
        // Stufe 6 (`SettingsIo`) — ein Knopf ohne Funktion wäre schlechter als keiner.
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 56
            color: Theme.bgSidebar
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 20
                anchors.rightMargin: 18
                spacing: 16
                Text {
                    text: qsTr("Einstellungen")
                    color: Theme.textBright
                    font.pixelSize: 17
                    font.bold: true
                }
                Item { Layout.fillWidth: true }
                Rectangle {
                    Layout.preferredWidth: 320
                    Layout.preferredHeight: 30
                    radius: 6
                    color: Theme.bgMain
                    border.color: searchField.activeFocus ? Theme.accent : Theme.border
                    border.width: 1
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 14
                        anchors.rightMargin: 14
                        spacing: 9
                        TextField {
                            id: searchField
                            Layout.fillWidth: true
                            background: null
                            color: Theme.textBright
                            placeholderText: qsTr("Suchen — z. B. „Ligaturen“")
                            placeholderTextColor: Theme.textDim
                            font.pixelSize: 13
                            selectByMouse: true
                            onTextChanged: root.searchQuery = text
                            // Esc leert die Suche (bzw. blurrt, wenn schon leer).
                            Keys.onEscapePressed: (event) => {
                                if (text.length > 0) { text = ""; root.searchQuery = "" }
                                else focus = false
                                event.accepted = true
                            }
                            // Enter übernimmt den ersten Treffer.
                            Keys.onReturnPressed: (event) => {
                                if (root.searchResults.length > 0) { root.jumpTo(root.searchResults[0]); event.accepted = true }
                            }
                        }
                        Text {
                            textFormat: Text.PlainText
                            text: App.shortcutText("Ctrl+F")
                            color: Theme.textDim
                            font.pixelSize: 11
                        }
                    }

                    // Ergebnisliste unter dem Suchfeld (Kategorie · Einstellung).
                    Popup {
                        id: searchPopup
                        y: parent.height + 4
                        x: 0
                        width: parent.width
                        padding: 4
                        visible: root.searchActive && root.searchResults.length > 0
                        closePolicy: Popup.NoAutoClose
                        background: Rectangle {
                            color: Theme.bgElevated
                            border.color: Theme.border
                            border.width: 1
                            radius: 8
                        }
                        contentItem: ColumnLayout {
                            spacing: 1
                            Repeater {
                                model: root.searchResults
                                delegate: Rectangle {
                                    id: resRow
                                    required property var modelData
                                    Layout.fillWidth: true
                                    implicitHeight: 38
                                    radius: 6
                                    color: resHover.hovered ? Theme.sidebarHover : "transparent"
                                    HoverHandler { id: resHover }
                                    TapHandler { onTapped: root.jumpTo(resRow.modelData) }
                                    ColumnLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 10
                                        anchors.rightMargin: 10
                                        spacing: 0
                                        Text {
                                            textFormat: Text.PlainText
                                            text: resRow.modelData.label
                                            color: Theme.textBright
                                            font.pixelSize: 13
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }
                                        Text {
                                            textFormat: Text.PlainText
                                            text: root.categoryLabel(resRow.modelData.cat)
                                            color: Theme.textDim
                                            font.pixelSize: 11
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // Stufe 6 (Teil C4): Zurücksetzen + Import/Export. Bewusst schlichte
                // Buttons wie auf den Seiten — die Kopfzeile bekommt keine Sonderoptik.
                Button {
                    id: resetBtn
                    text: qsTr("Zurücksetzen")
                    font.pixelSize: 12
                    implicitHeight: 28
                    onClicked: resetMenu.popup(0, resetBtn.height + 4)
                    ThemedMenu {
                        id: resetMenu
                        AppMenuItem {
                            text: qsTr("Diese Seite zurücksetzen")
                            // ioRev als Anker: keysForCategory ist eine Funktion, keine
                            // Property — ohne ihn bliebe „ausgegraut" nach einem Reset stehen.
                            enabled: root.ioRev >= 0
                                     && SettingsIo.keysForCategory(root.category).length > 0
                            onTriggered: root.resetPage()
                        }
                        AppMenuItem {
                            text: qsTr("Alle Einstellungen zurücksetzen …")
                            onTriggered: root.askResetAll()
                        }
                    }
                }
                Button {
                    id: ioBtn
                    text: qsTr("Import / Export")
                    font.pixelSize: 12
                    implicitHeight: 28
                    onClicked: ioMenu.popup(0, ioBtn.height + 4)
                    ThemedMenu {
                        id: ioMenu
                        AppMenuItem {
                            text: qsTr("Exportieren …")
                            onTriggered: exportFileDialog.open()
                        }
                        AppMenuItem {
                            text: qsTr("Importieren …")
                            onTriggered: importFileDialog.open()
                        }
                    }
                }
            }
        }
        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.border }

        // Körper: Rail + View.
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            // --- Kategorie-Rail -------------------------------------------------
            Rectangle {
                Layout.preferredWidth: 236
                Layout.fillHeight: true
                color: Theme.bgSidebar
                objectName: "prefsRail"
                focus: true
                Keys.onUpPressed: root.selectDelta(-1)
                Keys.onDownPressed: root.selectDelta(1)

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: 3

                    Repeater {
                        model: root.railItems
                        // Ein Delegate für BEIDE Zeilenarten (Überschrift oder Kachel): ein
                        // Repeater kann keine zwei Typen liefern, und ein Loader je Zeile
                        // wäre für neun Einträge Overhead. Die nicht benutzte Hälfte ist
                        // unsichtbar und trägt keine Höhe.
                        delegate: Item {
                            id: railItem
                            required property var modelData
                            readonly property bool isHeading: modelData.cat === null
                            readonly property var cat: modelData.cat
                            Layout.fillWidth: true
                            Layout.preferredHeight: isHeading ? 26 : 36
                            Layout.topMargin: isHeading ? 8 : 0

                            // Gruppen-Überschrift: Versalien, gedimmt, nicht anklickbar.
                            Text {
                                textFormat: Text.PlainText
                                visible: railItem.isHeading
                                anchors.left: parent.left
                                anchors.leftMargin: 12
                                anchors.bottom: parent.bottom
                                text: railItem.modelData.heading.toUpperCase()
                                color: Theme.textDim
                                font.pixelSize: 11
                                font.bold: true
                                font.letterSpacing: 0.6
                            }

                        Rectangle {
                            id: railTile
                            visible: !railItem.isHeading
                            anchors.fill: parent
                            radius: 8
                            readonly property var modelData: railItem.cat ? railItem.cat
                                                                          : ({ id: "", icon: "gear", label: "" })
                            readonly property bool current: root.category === modelData.id
                            color: current ? Theme.sidebarSelected
                                 : railHover.hovered ? Theme.sidebarHover : "transparent"
                            readonly property color ink: current ? Theme.textBright : Theme.textDim
                            readonly property string badge: root.badgeFor(modelData.id)

                            HoverHandler { id: railHover; enabled: !railItem.isHeading }
                            TapHandler {
                                enabled: !railItem.isHeading
                                onTapped: root.selectCategory(railTile.modelData.id)
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 11
                                anchors.rightMargin: 11
                                spacing: 11
                                // Icon: explizite MultiEffect-Form (layer.effect greift in
                                // Delegates nicht zuverlässig — s. Umsetzungsanweisung).
                                Item {
                                    Layout.preferredWidth: 17
                                    Layout.preferredHeight: 17
                                    Image {
                                        id: railIco
                                        anchors.fill: parent
                                        source: root.iconSrc(railTile.modelData.icon)
                                        sourceSize.width: 17
                                        sourceSize.height: 17
                                        visible: false
                                    }
                                    MultiEffect {
                                        anchors.fill: railIco
                                        source: railIco
                                        // Schwarzes SVG (fill="currentColor") erst auf Weiß
                                        // heben, dann colorize — sonst gewichtet die Colorization
                                        // mit der Quell-Luminanz ~0 und das Icon bleibt dunkel.
                                        brightness: 1.0
                                        colorization: 1.0
                                        colorizationColor: railTile.ink
                                    }
                                }
                                Text {
                                    textFormat: Text.PlainText
                                    Layout.fillWidth: true
                                    text: railTile.modelData.label
                                    color: railTile.ink
                                    font.pixelSize: 13
                                    font.weight: Font.Medium
                                    elide: Text.ElideRight
                                }
                                // Badge als Pille (Text hat kein background — deshalb ein
                                // Rectangle mit Text darin).
                                Rectangle {
                                    visible: railTile.badge.length > 0
                                    radius: 8
                                    color: Theme.bgElevated
                                    // Deckel auf die Badge-Breite: der Name des aktiven
                                    // Farbschemas kann lang sein („QTmux Dunkel") und
                                    // verdrängte in der 236-px-Rail den Kategorie-Namen zu
                                    // „Erscheinu…". Die Kategorie hat Vorrang, das Badge elidiert.
                                    implicitWidth: Math.min(badgeText.implicitWidth + 14, 84)
                                    implicitHeight: badgeText.implicitHeight + 4
                                    Text {
                                        textFormat: Text.PlainText
                                        id: badgeText
                                        anchors.centerIn: parent
                                        width: Math.min(implicitWidth, parent.width - 12)
                                        text: railTile.badge
                                        color: Theme.textDim
                                        font.pixelSize: 11
                                        elide: Text.ElideRight
                                        horizontalAlignment: Text.AlignHCenter
                                    }
                                }
                            }
                        }
                        }
                    }

                    Item { Layout.fillHeight: true }

                    // Doppelrolle: normalerweise der Hinweis „Alles wirkt sofort.",
                    // nach Reset/Import für vier Sekunden die Rückmeldung dazu (Stufe 6).
                    // Bewusst kein weiterer Dialog — bestätigen musste der Anwender schon.
                    Text {
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                        Layout.leftMargin: 4
                        Layout.bottomMargin: 4
                        text: root.ioStatus.length > 0 ? root.ioStatus : qsTr("Alles wirkt sofort.")
                        color: root.ioStatus.length > 0 ? Theme.accent : Theme.textDim
                        font.pixelSize: 11
                        wrapMode: Text.WordWrap
                    }
                }
            }
            Rectangle { Layout.preferredWidth: 1; Layout.fillHeight: true; color: Theme.border }

            // --- View (Kategorie-Inhalt) ---------------------------------------
            // Jede Kategorie ist eine eigene Datei qml/prefs/Cat*.qml (ein CatPage,
            // das selbst scrollt). Der Loader wählt sie nach der aktiven Kategorie;
            // die inline-Components reichen `host: root` durch, damit die Seiten über
            // host.app/host.sessions/host.mcp/host.*Dialog auf Main.qml zugreifen.
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: Theme.bgMain
                Loader {
                    anchors.fill: parent
                    sourceComponent: root.viewFor(root.category)
                }
            }
        }
    }

    // Kategorie → Inhalts-Component. Der Vorschlag der Design-Referenz ist eine Datei
    // je Kategorie; hier zusammengeführt, damit `host` sauber gebunden wird.
    function viewFor(id) {
        switch (id) {
        case "allgemein":        return cAllgemein
        case "updates":          return cUpdates
        case "erscheinungsbild": return cErscheinungsbild
        case "terminal":         return cTerminal
        case "eingabe":          return cEingabe
        case "agenten":          return cAgenten
        case "rollensatz":       return cRollensatz
        case "rechte":           return cRechte
        case "hotkeys":          return cHotkeys
        case "verbindungen":     return cVerbindungen
        case "vault":            return cVault
        case "erweiterungen":    return cErweiterungen
        }
        return cAllgemein
    }

    Component { id: cAllgemein;        CatAllgemein        { host: root } }
    Component { id: cUpdates;          CatUpdates          { host: root } }
    Component { id: cErscheinungsbild; CatErscheinungsbild { host: root } }
    Component { id: cTerminal;         CatTerminal         { host: root } }
    Component { id: cEingabe;          CatEingabe          { host: root } }
    Component { id: cAgenten;          CatAgenten          { host: root } }
    Component { id: cRollensatz;       CatRollensatz       { host: root } }
    Component { id: cRechte;           CatRechte           { host: root } }
    Component { id: cHotkeys;          CatHotkeys          { host: root } }
    Component { id: cVerbindungen;     CatVerbindungen     { host: root } }
    Component { id: cVault;            CatVault            { host: root } }
    Component { id: cErweiterungen;    CatErweiterungen    { host: root } }

    // --- Zurücksetzen / Import / Export (Stufe 6, Teil C4) ------------------
    // Zähler als Bindungs-Anker für die Menüpunkte: `SettingsIo.keysForCategory()` ist
    // eine Funktion — ohne eine beobachtbare Abhängigkeit bliebe „ausgegraut" stehen.
    property int ioRev: 0
    Connections {
        target: SettingsIo
        function onChanged(keys) {
            root.ioRev++
            // Import/Zurücksetzen von außen: Die Seite „Updates“ liest neu.
            Updates.reloadSettings()
        }
    }

    // Gefragt wird, wenn dabei etwas verloren geht, das der Mensch selbst angelegt hat (ResetAskDialog.qml), vor „alles“ immer.
    function resetPage() { askReset("page", root.category) }
    function askResetAll() { askReset("all", "") }
    function askReset(what, category) {
        if (what === "page" && resetAsk.lossesOf(what, category).length === 0) { resetCategoryNow(category); return }
        resetAsk.ask(what, category, root.categoryLabel(category))
    }
    function resetCategoryNow(category) {
        // Die Seite „Updates“ setzt der gemeinsame Ablauf zurück (Vorgaben der Familie,
        // dazu Benutzername und Sitzungspasswort) — nicht nur ihre exportierbaren Schlüssel.
        if (category === "updates") {
            Updates.restoreDefaults()
            root.ioStatus = qsTr("%1 zurückgesetzt").arg(root.categoryLabel(category))
            return
        }
        const keys = SettingsIo.resetCategory(category)
        root.ioStatus = keys.length > 0
            ? qsTr("%1 zurückgesetzt: %2 Einstellungen").arg(root.categoryLabel(category)).arg(keys.length)
            : qsTr("Nichts zurückzusetzen — diese Seite steht auf den Standardwerten.")
    }

    // Kurze Rückmeldung in der Kopfzeile der Rail (statt eines weiteren Dialogs).
    property string ioStatus: ""
    onIoStatusChanged: if (ioStatus.length > 0) ioStatusTimer.restart()
    Timer { id: ioStatusTimer; interval: 4000; onTriggered: root.ioStatus = "" }

    readonly property alias deleteEntryDialog: deleteEntry
    DeleteEntryDialog { id: deleteEntry; objectName: "deleteEntryDialog" }

    readonly property alias resetAskDialog: resetAsk
    ResetAskDialog {
        id: resetAsk
        objectName: "resetAskDialog"
        roleSetup: root.roleSetup
        onConfirmed: (what, category) => {
            if (what === "template") root.roleSetup.resetRoleSetTemplate()
            else if (what === "page") root.resetCategoryNow(category)
            else {
                const keys = SettingsIo.resetAll()
                Updates.restoreDefaults()
                root.ioStatus = qsTr("%1 Einstellungen zurückgesetzt.").arg(keys.length)
            }
        }
    }

    // Import: erst die Vorschau der zu ändernden Schlüssel, dann schreiben.
    property url pendingImport: ""
    property var importEntries: []
    property var importLosses: []
    readonly property alias importPreviewDialog: importDialog
    function previewImport(file) {
        root.pendingImport = file
        root.importEntries = SettingsIo.importPreview(file)
        root.importLosses = SettingsIo.importLosses(file)
        if (SettingsIo.lastError.length > 0) { ioErrorDialog.open(); return }
        if (root.importEntries.length === 0) {
            root.ioStatus = qsTr("Die Datei enthält keine abweichenden Einstellungen.")
            return
        }
        importDialog.open()
    }
    AppDialog {
        id: importDialog
        title: qsTr("Einstellungen importieren")
        standardButtons: Dialog.Ok | Dialog.Cancel
        width: 560
        onAccepted: {
            const keys = SettingsIo.importFile(root.pendingImport)
            root.ioStatus = keys.length > 0
                ? qsTr("%1 Einstellungen übernommen.").arg(keys.length)
                : qsTr("Keine Einstellung geändert.")
        }
        contentItem: ColumnLayout {
            spacing: 8
            Text {
                visible: root.importLosses.length > 0
                textFormat: Text.PlainText
                Layout.fillWidth: true
                text: qsTr("Die Datei ersetzt Ihre Verbindungsprofile und Farbschemata. Danach fehlen: %1").arg(root.importLosses.join(", "))
                color: Theme.warn
                font.pixelSize: 13
                font.bold: true
                wrapMode: Text.Wrap
                maximumLineCount: 6
                elide: Text.ElideRight
            }
            Text {
                textFormat: Text.PlainText
                Layout.fillWidth: true
                text: qsTr("Diese Schlüssel würden geändert (%1):").arg(root.importEntries.length)
                color: Theme.textBright
                font.pixelSize: 13
                wrapMode: Text.WordWrap
            }
            ListView {
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(300, Math.max(60, root.importEntries.length * 34))
                clip: true
                model: root.importEntries
                ScrollBar.vertical: ScrollBar {}
                delegate: Item {
                    id: impRow
                    required property var modelData
                    width: ListView.view.width
                    implicitHeight: 34
                    RowLayout {
                        anchors.fill: parent
                        spacing: 10
                        Text {
                            textFormat: Text.PlainText
                            Layout.preferredWidth: 230
                            text: impRow.modelData.key
                            color: impRow.modelData.skipped ? Theme.textDim : Theme.textBright
                            font.family: root.app ? root.app.terminalFontFamily : "monospace"
                            font.pixelSize: 12
                            elide: Text.ElideMiddle
                        }
                        Text {
                            textFormat: Text.PlainText
                            Layout.fillWidth: true
                            text: impRow.modelData.skipped
                                  ? qsTr("wird übersprungen (unbekannter Schlüssel)")
                                  : qsTr("%1 → %2").arg(impRow.modelData.from.length > 0
                                                        ? impRow.modelData.from : qsTr("(nicht gesetzt)"))
                                                   .arg(impRow.modelData.to)
                            color: Theme.textDim
                            font.pixelSize: 12
                            elide: Text.ElideRight
                        }
                    }
                }
            }
        }
    }

    AppDialog {
        id: ioErrorDialog
        title: qsTr("Fehler")
        standardButtons: Dialog.Ok
        width: 440
        contentItem: Text {
            textFormat: Text.PlainText
            text: SettingsIo.lastError
            color: Theme.textBright
            font.pixelSize: 13
            wrapMode: Text.WordWrap
        }
    }

    FileDialog {
        id: exportFileDialog
        title: qsTr("Einstellungen exportieren")
        fileMode: FileDialog.SaveFile
        // `defaultSuffix` hängt .json an, wenn der Anwender keine Endung tippt.
        // KEIN `selectedFile` als Namensvorschlag: das erwartet eine EXISTIERENDE Datei
        // und warnt sonst („Cannot set … because it doesn't exist") — am Log aufgefallen.
        defaultSuffix: "json"
        currentFolder: StandardPaths.writableLocation(StandardPaths.DocumentsLocation)
        nameFilters: [ qsTr("QTmux-Einstellungen (*.json)"), qsTr("Alle Dateien (*)") ]
        onAccepted: {
            if (SettingsIo.exportToFile(selectedFile))
                root.ioStatus = qsTr("Exportiert nach %1").arg(selectedFile.toString().split("/").pop())
            else
                ioErrorDialog.open()
        }
    }
    FileDialog {
        id: importFileDialog
        title: qsTr("Einstellungen importieren")
        fileMode: FileDialog.OpenFile
        nameFilters: [ qsTr("QTmux-Einstellungen (*.json)"), qsTr("Alle Dateien (*)") ]
        onAccepted: root.previewImport(selectedFile)
    }
}
