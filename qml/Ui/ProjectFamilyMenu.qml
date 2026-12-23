import QtQuick
import QtQuick.Controls.Basic
import QTmux

// Untermenü „Zu Familie hinzufügen“ am Projekt (QTMUX-168): die vorhandenen Familien, darunter der
// Weg zu einer neuen. Es zeigt nur und meldet; was ein Eintrag bewirkt, entscheidet Main.qml.
ThemedMenu {
    id: root
    objectName: "projectFamilyMenu"

    // Setzt der Öffnende vor popup(): alle Familien [{id, name}] und die des Projekts ("" = keine).
    property var families: []
    property string familyId: ""
    readonly property var others: families.filter(f => f.id !== familyId)

    signal familyChosen(string familyId)
    signal newFamilyRequested()

    title: familyId.length > 0 ? qsTr("In andere Familie verschieben") : qsTr("Zu Familie hinzufügen")
    // Größe und Farbe stehen am Untermenü (Grund in WindowContextMenu.qml, „Verschieben nach“).
    icon.source: "qrc:/icons/bookmark.svg"
    icon.width: 16
    icon.height: 16
    icon.color: Theme.textBright

    // Kein Repeater: Der reiht Einträge, die nach dem Erzeugen des Menüs dazukommen, an falscher
    // Stelle ein (wie in WindowContextMenu.qml).
    Instantiator {
        model: root.others
        onObjectAdded: (index, object) => root.insertItem(index, object)
        onObjectRemoved: (index, object) => root.removeItem(object)
        delegate: NameMenuItem {
            required property var modelData
            label: modelData.name        // Namen von Familien: wörtlich
            onTriggered: root.familyChosen(modelData.id)
        }
    }
    MenuSeparator { visible: root.others.length > 0; height: visible ? implicitHeight : 0 }
    AppMenuItem {
        objectName: "newFamilyEntry"
        text: qsTr("Neue Familie …")
        icon.source: "qrc:/icons/plus.svg"
        onTriggered: root.newFamilyRequested()
    }
}
