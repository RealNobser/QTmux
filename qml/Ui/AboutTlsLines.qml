import QtQuick
import QtQuick.Controls

// Die TLS-Zeilen des Über-Dialogs (QTMUX-163): welches TLS-Backend Qt wirklich geladen
// hat, und eine Warnung, wenn es nicht die eigene OpenSSL 3 ist (der Update-Server nimmt
// nur TLS 1.3 an). Satz und Warnung kommen aus dem Hub-Katalog (x.tls.line,
// x.tls.missing) über die Context-Property `Updates`, in der Sprache des Update-Ablaufs;
// darum hier kein qsTr. Eigene Datei, damit test_abouttls genau diese Zeilen mit der
// echten UpdateBridge in beiden Sprachen rendern kann.
Column {
    id: root
    spacing: 10

    Label {
        objectName: "tlsLine"
        width: root.width
        wrapMode: Text.WordWrap
        color: Theme.textBright
        textFormat: Text.PlainText
        text: Updates.tlsLine
    }
    Label {
        objectName: "tlsWarning"
        width: root.width
        visible: text.length > 0
        wrapMode: Text.WordWrap
        color: Theme.warn
        textFormat: Text.PlainText
        text: Updates.tlsWarning
    }
}
