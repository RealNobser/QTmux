import QtQuick
import QTmux

// Warnband über der Terminalfläche, solange die Eingabe an alle Sitzungen geht. Unter 480 Punkten Breite der kurze
// Satz (QTMUX-204). Das Kürzel ist frei belegbar; ohne Belegung nennt das Band keines.
Rectangle {
    id: band
    property string shortcutText
    implicitHeight: 26
    color: Theme.accent
    Text {
        objectName: "bandText"
        anchors.fill: parent
        anchors.leftMargin: 8
        anchors.rightMargin: 8
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        textFormat: Text.PlainText
        text: band.width < 480
              ? (band.shortcutText.length > 0 ? qsTr("⟫ Eingabe an ALLE Sessions · %1 beendet").arg(band.shortcutText)
                                              : qsTr("⟫ Eingabe an ALLE Sessions"))
              : (band.shortcutText.length > 0 ? qsTr("⟫ Eingabe geht an ALLE Sessions — %1 zum Beenden").arg(band.shortcutText)
                                              : qsTr("⟫ Eingabe geht an ALLE Sessions"))
        color: Theme.accentText
        font.pixelSize: 12
        font.bold: true
        elide: Text.ElideRight
    }
}
