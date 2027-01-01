pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QTmux

// Rechtsklick auf eine Kachel der Seitenleiste (= Window, QTMUX-83): Warteschlange,
// Umbenennen, Arbeitsverzeichnis (QTMUX-103), Gruppe (QTMUX-83, Stufe 5), Schließen und die
// Controller-Markierung. Das Menü zeigt nur und meldet; was ein Eintrag bewirkt, entscheidet
// der Besitzer (Main.qml) über die Signale. Die Instanz lebt in Main.qml und nicht in der
// Leiste: Ein anderer `parent` könnte ändern, wohin der Fokus nach dem Schließen geht
// (QTMUX-167, Stufe 2, Tranche 4).
ThemedMenu {
    id: root

    // Setzt der Öffnende vor popup().
    // 🔑 Die Kennung, nie die Zeile: Entsteht oder endet bei offenem Menü ein Fenster davor, meinte
    // die Zeile ein anderes.
    property int windowId: -1
    property string currentName: ""
    property string currentGroup: ""
    property var groupList: []
    // Warum dieses Fenster in keine Gruppe kann (Fenster im Projekt, QTMUX-168); leer = es kann.
    // Dann steht der Satz unter „Gruppe“, und was hineinführt, ist gesperrt.
    property string groupLock: ""
    property bool isController: false
    // Arbeitsverzeichnis des aktiven Panes (QTMUX-103) — beim Öffnen des Menüs gesetzt,
    // damit die beiden Einträge nicht bei jedem Zeichnen einen Getter aufrufen.
    property string currentDir: ""
    // Die Sitzung, der dieses Verzeichnis gehört (-1 = keine).
    property int dirSid: -1
    // Vorrang der Eingabe des Menschen: Session mit wartenden Einträgen bzw. mit
    // getipptem, nicht abgeschicktem Text (-1 = keine).
    property int queueSid: -1
    property int typingSid: -1

    signal queueViewRequested(int sessionId)
    signal releaseDraftRequested(int sessionId)
    signal renameRequested(int windowId, string currentName)
    signal autoNameRequested(int windowId)
    signal openDirRequested(string dir)
    signal copyPathRequested(string dir)
    // group = "" heißt: aus der Gruppe nehmen.
    signal groupRequested(int windowId, string group)
    signal newGroupRequested(int windowId)
    signal closeRequested(int windowId)
    // Kürzel (QTMUX-228), das jetzt genau dieses Fenster schlösse; leer = keines. Das entscheidet der Einbinder.
    property string closeShortcut: ""
    // Für alle Panes des Windows.
    signal clearControllerRequested(int windowId)
    // QTMUX-168: Sitzung, deren Rolle der Dialog zeigt (-1 = das Fenster hat keine, der Eintrag fehlt). Auch
    // ohne Projekt: Der Dialog bietet dann den Weg zum ersten an.
    property int roleSid: -1
    signal roleRequested(int sessionId)
    // Zweiter Weg neben dem Ziehen: Knoten, an die das Fenster kann, [{kind, id, label, allowed}].
    // Leer = kein Aufbau, das Untermenü fehlt.
    property var moveTargets: []
    // `sessionId`: für wen die Ziele berechnet sind (`roleSid`); das Fenster kann inzwischen für eine andere sprechen.
    signal moveRequested(int windowId, int sessionId, string kind, string nodeId)
    // Der Eintrag eines Untermenüs entsteht aus dieser Vorlage; Aussehen wie die übrigen, und ohne
    // Ziele nimmt er keinen Platz. Sein Zeichen steht am Untermenü selbst (siehe dort).
    delegate: AppMenuItem {
        id: subEntry
        readonly property bool moves: subEntry.subMenu === moveMenu
        objectName: moves ? "moveEntry" : ""
        visible: !moves || root.moveTargets.length > 0
        height: !moves || root.moveTargets.length > 0 ? implicitHeight : 0
    }
    // QTMUX-172: Rollensatz für das Verzeichnis dieses Windows, aus dieser Sitzung heraus.
    signal roleSetRequested(string dir, int sessionId)

    // Gleiche Adresse wie window.icon in Main.qml. Der Wächter test_icons erfasst Aufrufe
    // von icon und iconSrc mit festem Namen; darum dieser Name und kein anderer. Nicht
    // `icon` genannt: Menu hat eine eigene Eigenschaft `icon`.
    function iconSrc(name) { return "qrc:/icons/" + name + ".svg" }

    AppMenuItem {
        text: qsTr("Wartende Nachrichten …")
        enabled: root.queueSid >= 0
        icon.source: root.iconSrc("broadcast")
        onTriggered: root.queueViewRequested(root.queueSid)
    }
    AppMenuItem {
        // Der Ausweg aus einem Merker, der ohne Entwurf steht (eine einzelne Taste in
        // einem Auswahldialog sieht für QTmux wie ein angefangener Entwurf aus).
        text: qsTr("Eingabe freigeben (Zeile ist leer)")
        enabled: root.typingSid >= 0
        icon.source: root.iconSrc("terminal-window")
        onTriggered: root.releaseDraftRequested(root.typingSid)
    }
    MenuSeparator {}
    AppMenuItem {
        text: qsTr("Umbenennen …")
        icon.source: root.iconSrc("terminal-window")
        onTriggered: root.renameRequested(root.windowId, root.currentName)
    }
    AppMenuItem {
        text: qsTr("Automatischer Name")
        enabled: root.currentName.length > 0
        icon.source: root.iconSrc("x")
        onTriggered: root.autoNameRequested(root.windowId)
    }
    MenuSeparator {}
    // --- Arbeitsverzeichnis (QTMUX-103) ---
    // Beide deaktiviert, wenn es keines gibt: serielle Sessions und Plugin-Backends
    // haben kein Verzeichnis, ein ausgegrauter Eintrag erklärt das besser als ein
    // fehlender.
    AppMenuItem {
        text: qsTr("Arbeitsverzeichnis öffnen")
        enabled: root.currentDir.length > 0
        icon.source: root.iconSrc("bookmark")
        onTriggered: root.openDirRequested(root.currentDir)
    }
    AppMenuItem {
        text: qsTr("Pfad kopieren")
        enabled: root.currentDir.length > 0
        icon.source: root.iconSrc("copy")
        onTriggered: root.copyPathRequested(root.currentDir)
    }
    AppMenuItem {
        text: qsTr("Rollensatz anlegen …")
        enabled: root.currentDir.length > 0
        icon.source: root.iconSrc("robot")
        onTriggered: root.roleSetRequested(root.currentDir, root.dirSid)
    }
    AppMenuItem {
        text: qsTr("Rolle und Zugehörigkeit …")
        visible: root.roleSid >= 0
        height: visible ? implicitHeight : 0
        icon.source: root.iconSrc("robot")
        onTriggered: root.roleRequested(root.roleSid)
    }
    ThemedMenu {
        id: moveMenu
        objectName: "moveMenu"
        title: qsTr("Verschieben nach")
        // Qt gibt dem Eintrag Text und die ganze Gruppe `icon` seines Untermenüs; die Größe aus
        // AppMenuItem gilt dann nicht mehr. Ohne Größe stünde das Zeichen mit der Rohbreite des
        // SVG (256) in der Zeile und schöbe den Text an den Pfeil.
        icon.source: root.iconSrc("bookmark")
        icon.width: 16
        icon.height: 16
        icon.color: Theme.textBright
        Repeater {
            model: root.moveTargets
            delegate: NameMenuItem {
                required property var modelData
                label: modelData.label       // Namen von Projekten und Familien: wörtlich
                enabled: modelData.allowed === true
                onTriggered: root.moveRequested(root.windowId, root.roleSid, modelData.kind, modelData.id)
            }
        }
    }
    MenuSeparator {}
    // --- Window-Gruppen (QTMUX-83, Stufe 5) ---
    MenuItem {
        id: groupHeading
        objectName: "groupHeading"
        enabled: false
        // 🔑 Die Höhe kommt fertig aus der Spalte. Fragte ein Ausdruck hier `implicitHeight` des umbrechenden
        // Textes ab, bräche der beim Fragen um, meldete die neue Höhe mitten in der Rechnung, und der
        // Ausdruck hinge an sich selbst (Binding loop).
        topPadding: 0; bottomPadding: 0
        implicitWidth: root.groupLock.length > 0 ? 260 : headingText.implicitWidth   // der Grund bricht um
        implicitHeight: implicitContentHeight
        Accessible.name: root.groupLock.length > 0 ? headingText.text + ". " + root.groupLock : headingText.text
        contentItem: Column {
            Text {
                id: headingText
                textFormat: Text.PlainText
                text: qsTr("Gruppe"); color: Theme.textDim
                font.pixelSize: 10; font.bold: true
                height: 26
                verticalAlignment: Text.AlignVCenter; leftPadding: 8
            }
            Text {
                id: lockText
                objectName: "groupLockText"
                visible: root.groupLock.length > 0
                width: 260 - groupHeading.leftPadding - groupHeading.rightPadding
                bottomPadding: 6
                textFormat: Text.PlainText      // trägt den Namen des Projekts
                text: root.groupLock
                color: Theme.textDim
                font.pixelSize: 11
                wrapMode: Text.Wrap
                leftPadding: 8; rightPadding: 8
            }
        }
    }
    // Kein Repeater: Ändert sich sein Modell nach dem Erzeugen des Menüs, reiht Qt die neuen Einträge
    // an falscher Stelle ein (hinter dem zweiten Eintrag). Darum mit ausdrücklichem Platz.
    Instantiator {
        model: root.groupList
        onObjectAdded: (index, object) => {
            let at = 0
            while (at < root.count && root.itemAt(at) !== groupHeading) ++at
            root.insertItem(at + 1 + index, object)
        }
        onObjectRemoved: (index, object) => root.removeItem(object)
        delegate: NameMenuItem {
            id: wGroupItem
            required property string modelData
            label: modelData       // Gruppennamen kommen auch über MCP herein: wörtlich
            enabled: root.groupLock.length === 0
            checkable: true
            onTriggered: root.groupRequested(root.windowId,
                             wGroupItem.modelData === root.currentGroup ? "" : wGroupItem.modelData)
            Binding {
                target: wGroupItem
                property: "checked"
                value: root.opened && wGroupItem.modelData === root.currentGroup
            }
        }
    }
    AppMenuItem {
        text: qsTr("Neue Gruppe …")
        enabled: root.groupLock.length === 0
        icon.source: root.iconSrc("plus")
        onTriggered: root.newGroupRequested(root.windowId)
    }
    AppMenuItem {
        text: qsTr("Aus Gruppe entfernen")
        enabled: root.currentGroup.length > 0
        icon.source: root.iconSrc("x")
        onTriggered: root.groupRequested(root.windowId, "")
    }
    MenuSeparator {}
    AppMenuItem {
        text: qsTr("Fenster schließen")
        shortcutOverride: root.closeShortcut
        icon.source: root.iconSrc("x")
        onTriggered: root.closeRequested(root.windowId)
    }
    // Roter MCP-Controller-Tab lässt sich sonst vom Menschen nicht zurücksetzen
    // (attach_controller ist MCP-only) — für alle Panes des Windows entfernen.
    MenuSeparator { visible: root.isController }
    AppMenuItem {
        text: qsTr("Controller-Markierung entfernen")
        visible: root.isController
        height: visible ? implicitHeight : 0
        icon.source: root.iconSrc("robot")
        onTriggered: root.clearControllerRequested(root.windowId)
    }
}
