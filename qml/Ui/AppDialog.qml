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
    // `enterWaits`: Enter gehört gerade jemand anderem (offene Auswahlliste).
    property bool ownEnter: false
    property bool enterWaits: false
    signal enterPressed()
    Shortcut {
        objectName: "dialogEnter"
        sequences: ["Return", "Enter"]
        autoRepeat: false
        enabled: dlg.visible && !dlg.enterWaits && (dlg.ownEnter || dlg.hasAccept)
        onActivated: dlg.ownEnter ? dlg.enterPressed() : dlg.accept()
    }
    // Sperrzeit: Ein Klick, der dem galt, was eben noch dastand (auch der zweite eines Doppelklicks),
    // soll keinen Knopf treffen, der sich nicht zurücknehmen lässt. Solche Knöpfe binden `enabled` an
    // `!settling`. Sie beginnt mit jedem Öffnen und mit jeder Änderung von `shownState`: Der Dialog
    // bindet daran, was er zeigt und welche Knöpfe er anbietet. Nach einer Ablehnung, die beides
    // gleich lässt, ruft er `settle()` selbst.
    property string shownState: ""
    onShownStateChanged: settle()
    readonly property bool settling: settleLock.running
    readonly property Timer settleLock: Timer {
        interval: Math.max(500, Application.styleHints.mouseDoubleClickInterval + 100)
    }
    function settle() {
        // Der Knopf mit Fokus könnte einer der gesperrten sein (siehe `restFocus`).
        const f = focusRest.Window.activeFocusItem
        const button = dlg.visible && f && typeof f.clicked === "function" && f.checkable !== undefined && holds(f)
        if (!button) { settleLock.restart(); return }
        const reason = f.visualFocus ? Qt.TabFocusReason : Qt.OtherFocusReason
        restFocus()
        settleLock.restart()
        const to = f.enabled && f.visible ? f : dlg.focusTarget
        if (to) to.forceActiveFocus(reason)
    }
    // Meldung aus mehreren Sätzen: leere fallen weg, derselbe steht einmal da (der Grund des Kerns kann
    // schon der Satz des Dialogs sein).
    function sentences(list) { return list.filter((s, i) => s && s.length > 0 && list.indexOf(s) === i).join(" ") }
    function holds(item) {
        for (let p = item; p; p = p.parent) if (p === dlg.contentItem) return true
        return false
    }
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
    Overlay.modal: Rectangle { color: "#88000000" }
}
