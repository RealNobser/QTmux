import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Effects
import QTmux

// Themen-ComboBox: gerahmtes Feld, Caret-Icon, abgerundetes Popup.
ComboBox {
    id: cb
    implicitHeight: 32
    font.pixelSize: 13
    // Eigene Breite aus dem LÄNGSTEN Eintrag (QTMUX-145). Der Basic-Stil holt seine
    // Mindestbreite aus dem Hintergrund (implicitWidth 140) — unser Rectangle hat keine,
    // und die Standard-Politik misst nur den gerade angezeigten Text über ein TextField,
    // das hier implicitWidth 0 meldet. Gemessen an der Proxy-Art (HTTP/SOCKS5, eine Box
    // ohne Layout-Breite): implicitWidth 14 = nur der Caret, Text unsichtbar, Caret bei
    // x = −10 links außerhalb der Pille. Boxen mit Layout.fillWidth in fester Breite
    // merkten davon nichts; jede Box ohne Breitenangabe fiel so zusammen.
    implicitContentWidthPolicy: ComboBox.WidestText
    // Rechts Platz für den Caret samt seinem Rand (indicator.x unten: 10 px), damit
    // der längste Eintrag nicht unter dem Caret verschwindet.
    rightPadding: indicator.width + 16
    // Reiner Text: Listen zeigen auch Namen aus fremder Hand (Profile, Familien).
    property int textFormat: Text.PlainText
    // Freiwillig: Feld des Eintrags für eine zweite, erklärende Zeile in der offenen Liste (nur Listen aus
    // JS-Objekten). Die erste Zeile steht dann halbfett.
    property string subRole: ""
    // Auf `bgMain` steht das Feld wie ein Eingabefeld in dessen Farbe.
    property color fieldColor: Theme.bgElevated
    background: Rectangle {
        radius: 6
        color: cb.fieldColor
        border.color: cb.activeFocus ? Theme.accent : Theme.border
        border.width: 1
    }
    // Eigener, themengebundener Popup-Eintrag. WICHTIG: das Default-ItemDelegate des
    // Basic-Styles färbt das Highlight über palette.light und lässt die Textfarbe auf
    // palette.text — beides stammt im Popup NICHT vom App-Theme (Popups erben die Palette
    // nicht), was im Dark Mode helle Schrift auf hellem Highlight ergab. Daher explizit
    // (gleiche Lösung wie ShortcutMenuItem).
    delegate: ItemDelegate {
        id: cbItem
        width: ListView.view ? ListView.view.width : implicitWidth
        highlighted: cb.highlightedIndex === index
        contentItem: Column {
            readonly property string text: first.text
            Text {
                id: first
                width: parent.width
                // ⚠️ NICHT über `Array.isArray(cb.model)` verzweigen — gemessen liefert das
                // **false**, auch wenn das Model ein JS-Array ist: Die `model`-Property reicht
                // den Wert als QVariant durch, und der ist beim Auslesen kein JS-Array mehr.
                // Damit lief der Ausdruck immer in den `model[textRole]`-Zweig, den es bei
                // einem Array-Model gar nicht gibt → `undefined` → LEERE Einträge im Popup,
                // während das geschlossene Feld (`currentText`) korrekt blieb. Genau so
                // gemeldet (Sprachauswahl, 2026-08-07): Feld lesbar, Liste leer.
                // Richtig ist, `modelData` zu FRAGEN statt den Modelltyp zu raten: Es ist bei
                // Array-Models gesetzt und bei rollenbasierten Models undefined.
                text: {
                    if (!cb.textRole) return modelData
                    if (modelData !== undefined && modelData !== null
                        && modelData[cb.textRole] !== undefined) return modelData[cb.textRole]
                    return (typeof model !== "undefined" && model) ? (model[cb.textRole] || "") : ""
                }
                textFormat: cb.textFormat
                color: Theme.textBright
                font.pixelSize: 13
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
                font.weight: cb.subRole.length > 0 ? Font.DemiBold : Font.Normal
            }
            Text {
                id: second
                objectName: "comboSub"
                width: parent.width
                visible: text.length > 0
                text: cb.subRole.length > 0 && modelData ? (modelData[cb.subRole] || "") : ""
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: Theme.textBright
                font.pixelSize: 12
            }
        }
        background: Rectangle {
            radius: 6
            color: cbItem.highlighted ? Theme.sidebarHover : "transparent"
        }
    }

    indicator: Image {
        x: cb.width - width - 10
        y: (cb.height - height) / 2
        // Früher window.icon("caret-down"); beim Herausziehen (QTMUX-47) direkt auf
        // den qrc-Pfad gesetzt, damit die Komponente ohne den window-Kontext auskommt.
        source: "qrc:/icons/caret-down.svg"
        sourceSize.width: 14
        sourceSize.height: 14
        layer.enabled: true
        layer.effect: MultiEffect {
            // Schwarzes SVG (fill="currentColor") erst auf Weiß heben, dann colorize —
            // sonst gewichtet die Colorization mit der Quell-Luminanz ~0 (dunkles Icon).
            brightness: 1.0
            colorization: 1.0
            colorizationColor: Theme.textDim
        }
    }
    popup: Popup {
        y: cb.height + 4
        width: cb.width
        padding: 4
        implicitHeight: Math.min(contentItem.implicitHeight + 8, 260)
        background: AppPopupBg {}
        contentItem: ListView {
            clip: true
            implicitHeight: contentHeight
            model: cb.popup.visible ? cb.delegateModel : null
            currentIndex: cb.highlightedIndex
            ScrollIndicator.vertical: ScrollIndicator {}
        }
    }
}
