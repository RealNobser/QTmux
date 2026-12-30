import QtQuick
import QtQuick.Controls.Basic
import QTmux

// Themen-Dialog: abgerundete erhobene Fläche, gestylter Titel, abgedunkelter Hintergrund.
Dialog {
    id: dlg
    anchors.centerIn: parent
    modal: true
    padding: 20
    // Tastatur-Unterstützung für modale Dialoge:
    //  • ESC = Abbrechen/Schließen — via closePolicy (CloseOnEscape → reject()/close()).
    //  • Enter = OK — über einen Shortcut INNERHALB des Dialogs (im Fokus-Scope des
    //    modalen Popups; ein fensterweiter Shortcut feuert dort NICHT). Greift nur, wenn
    //    der Dialog einen Bestätigen-Button hat oder `ownEnter` setzt. Auch aus einem
    //    einzeiligen Feld kommt Enter hier an, nicht als `accepted` des Feldes; ein
    //    mehrzeiliges TextArea behält Enter für Zeilenumbrüche.
    //  • Gehalten zählt Enter einmal (`autoRepeat`): Eine Wiederholung träfe sonst den Stand,
    //    den der Dialog nach einer Ablehnung neu zeigt.
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    property bool hasAccept: (standardButtons & Dialog.Ok)
                             || (standardButtons & Dialog.Save)
                             || (standardButtons & Dialog.Yes)
    // Eigene Enter-Regel: `ownEnter` setzen und `onEnterPressed` behandeln, kein eigenes Kürzel.
    // `enterWaits`: Enter wirkt gerade nicht. Eine offene Auswahlliste braucht das nicht: Solange ein
    // Popup über dem Dialog steht, sperrt Qt das Kürzel (gemessen mit Qt 6.10.3 und 6.11.2).
    property bool ownEnter: false
    property bool enterWaits: false
    // Darf „OK“ gerade? Sperrt den Standardknopf und Enter. Wer über ein eigenes Feld annimmt, fragt es selbst.
    property bool okAllowed: true
    function showOkAllowed() {
        const ok = dlg.standardButton(Dialog.Ok)
        if (!ok) return
        ok.enabled = dlg.okAllowed
        ok.opacity = dlg.okAllowed ? 1 : 0.4   // der Stil „Basic“ zeigt einen gesperrten Knopf sonst wie einen freien
    }
    onOkAllowedChanged: showOkAllowed()
    // Aus `onAccepted`, wenn nichts gespeichert wurde: Das Getippte bleibt stehen. Erst im nächsten Durchgang, denn während
    // `accepted` läuft, schließt der Dialog noch (gemessen: ein `open()` dort bleibt wirkungslos).
    function reopen() { Qt.callLater(() => dlg.open()) }
    Component.onCompleted: showOkAllowed()
    // Während der Sperrzeit löst eine eigene Enter-Regel nur aus, was sichtbar den Fokus trägt und frei ist
    // (etwa „Abbrechen“ oder eine Auswahlliste). `enterIsSafe`: Enter führt hier gerade nichts
    // Unwiderrufliches aus (es lehnt ab oder zeigt nur den Plan) und gilt sofort.
    property bool enterIsSafe: false
    function enterCounts() {
        if (!dlg.settling || dlg.enterIsSafe) return true
        const f = focusRest.Window.activeFocusItem
        if (!f || f.visualFocus !== true || !f.enabled || !holds(f)) return false
        return (typeof f.clicked === "function" && f.checkable === false) || (f.popup && typeof f.popup.open === "function")
    }
    signal enterPressed()
    Shortcut {
        objectName: "dialogEnter"
        sequences: ["Return", "Enter"]
        autoRepeat: false
        enabled: dlg.visible && !dlg.enterWaits && (dlg.ownEnter || (dlg.hasAccept && dlg.okAllowed))
        onActivated: {
            if (!dlg.ownEnter) dlg.accept()
            else if (dlg.enterCounts()) dlg.enterPressed()
        }
    }
    // Sperrzeit: Ein Klick, der dem galt, was eben noch dastand (auch der zweite eines Doppelklicks),
    // soll keinen Knopf treffen, der sich nicht zurücknehmen lässt. Solche Knöpfe binden `enabled` an
    // `!settling`. Sie beginnt mit jedem Öffnen und mit jeder Änderung von `shownState`: Der Dialog
    // bindet daran, was er zeigt und welche Knöpfe er anbietet. Nach einer Ablehnung, die beides
    // gleich lässt, ruft er `settle()` selbst.
    property string shownState: ""
    onShownStateChanged: settle()
    readonly property bool settling: settleLock.running
    // Auch ein Knopf, der nur den Platz wechselt, liegt plötzlich unter dem Zeiger: Ändern sich Lage oder
    // Breite eines Knopfs in der Knopfreihe (`buttonArea`: Umbruch, anderer Text) oder die Sprache, beginnt
    // die Sperrzeit ebenso. Wandert die ganze Reihe, weil der Dialog wächst, zählt das NICHT: Das geschieht
    // auch beim Tippen (Folgen, Fehlertext), und dann wirkte das Enter danach nicht. Wächst er durch einen
    // fremden Stand, sperrt schon `shownState`.
    property Item buttonArea: null
    readonly property string buttonLines: {
        const out = []
        const row = dlg.buttonArea ? dlg.buttonArea.children : []
        for (let i = 0; i < row.length; ++i)
            if (row[i].visible) out.push(Math.round(row[i].x), Math.round(row[i].y), Math.round(row[i].width))
        return out.join()
    }
    onButtonLinesChanged: if (dlg.visible) lock(true)
    readonly property string inLanguage: qsTr("Abbrechen")   // ändert sich genau mit der Sprache
    onInLanguageChanged: if (dlg.visible) settle()
    readonly property Timer settleLock: Timer {
        interval: Math.max(500, Application.styleHints.mouseDoubleClickInterval + 100)
    }
    function settle() { lock(false) }
    // `rowOnly`: Nur die Knopfreihe hat sich verschoben, der Inhalt ist derselbe.
    function lock(rowOnly) {
        // Der Knopf mit Fokus könnte einer der gesperrten sein (siehe `restFocus`).
        const f = focusRest.Window.activeFocusItem
        const button = dlg.visible && f && typeof f.clicked === "function" && f.checkable !== undefined && holds(f)
        if (!button) { settleLock.restart(); return }
        const reason = f.visualFocus ? Qt.TabFocusReason : Qt.OtherFocusReason
        // 🔑 Verliert ein Knopf den Fokus, während er gedrückt ist, bricht Qt den Druck ab, und der Klick ist weg.
        // Ein Knopf außerhalb der Reihe, der frei bleibt, behält ihn darum. Ändert sich der Inhalt, bricht der
        // Druck weiter ab: Das Loslassen träfe sonst etwas, das der Mensch noch nicht gesehen hat.
        if (rowOnly && f.pressed === true && !within(f, dlg.buttonArea)) {
            settleLock.restart()
            if (f.enabled && f.visible) return
        }
        restFocus()
        settleLock.restart()
        const to = f.enabled && f.visible ? f : dlg.focusTarget
        if (to) to.forceActiveFocus(reason)
    }
    // Meldung aus mehreren Sätzen: leere fallen weg, derselbe steht einmal da (der Grund des Kerns kann
    // schon der Satz des Dialogs sein).
    function sentences(list) { return list.filter((s, i) => s && s.length > 0 && list.indexOf(s) === i).join(" ") }
    function within(item, area) {
        for (let p = item; p; p = p.parent) if (p === area) return true
        return false
    }
    function holds(item) { return within(item, dlg.contentItem) }
    onAboutToShow: settle()
    // 🔑 Ein Knopf, der mit Fokus gesperrt oder unsichtbar wird, behält in Qt seine Eigenschaft `focus`
    // und nimmt sich den Fokus, sobald er wieder frei ist: im nächsten Durchgang entschiede dann Enter
    // mit dem Knopf vom vorigen. Wer Knöpfe sperrt oder austauscht, legt den Fokus vorher mit
    // `restFocus()` ab; `forgetFocus` tut es bei jedem Schließen.
    property bool forgetFocus: false
    function restFocus() { focusRest.forceActiveFocus() }
    onAboutToHide: if (forgetFocus) restFocus()
    // Solange der Dialog offen ist, landet keine Taste im Terminal dahinter (DialogFocusGuard.qml).
    // `focusTarget`: wohin der Fokus zurück soll, wenn er noch nirgends im Dialog lag; ohne Angabe an
    // den Dialog selbst. `focusWaits`: Der Dialog wartet und schluckt jede Taste.
    property Item focusTarget: null
    property bool focusWaits: false
    background: Rectangle {
        Item { id: focusRest }
        // Hier statt im Inhalt: Den Inhalt ersetzt mancher Dialog, die Fläche keiner.
        DialogFocusGuard { popup: dlg; target: dlg.focusTarget; waiting: dlg.focusWaits }
        color: Theme.bgElevated
        radius: 12
        border.color: Theme.border
        border.width: 1
    }
    header: Label {
        textFormat: Text.PlainText
        text: dlg.title
        visible: dlg.title.length > 0
        color: Theme.textBright
        font.pixelSize: 16
        font.bold: true
        elide: Label.ElideRight
        padding: 20
        bottomPadding: 6
    }
    Overlay.modal: Rectangle { objectName: "dialogDim"; color: "#88000000" }
}
