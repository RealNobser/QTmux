import QtQuick
import QtQuick.Shapes
import QTmux

// Rollenzeichen (QTMUX-168, Entwurf „Rollen-Hierarchie“, Abschnitt „Farbrollen“): eine einfache
// Form je Rolle im Raster 12 × 12, gefüllt in der Rollenfarbe; der Meta-Coordinator ist nur
// Strich (Breite 2 im Raster, runde Enden). „ohne Rolle“ und Unbekanntes zeichnen nichts, der
// Platz bleibt (wie der Rollenstreifen der Kachel).
//
// `role` ist der Schlüssel der Ablage (`hierarchy::roleKey`: meta-coordinator, coordinator,
// worker, reviewer, tester). `size` ist die Kantenlänge in px (Entwurf: 10 an Kachel und Dialog,
// 9 in der Prüfkette). `color` ist überschreibbar (z. B. für das gesperrte Zeichen im Dialog).
Item {
    id: glyph

    property string role: ""
    property real size: 10
    // `Theme.roleColor()` ist eine Funktion: Eine Bindung nur an sie hinge an nichts, was sich
    // beim Design-Wechsel meldet, und das Zeichen behielte die alte Farbe. Das Lesen von
    // `Theme.dark` und `Theme.bgMain` (beide NOTIFY changed) bindet an den Wechsel.
    property color color: {
        Theme.dark; Theme.bgMain
        return Theme.roleColor(role)
    }

    // Pfade wörtlich aus dem Entwurf (README.md, „Zeichen als Pfade im Raster 12 × 12“).
    readonly property var paths: ({
        "meta-coordinator": "M1.5 6.5 L6 2 L10.5 6.5 M1.5 10.5 L6 6 L10.5 10.5",
        "coordinator": "M6 0.5 L11.5 6 L6 11.5 L0.5 6 Z",
        "worker": "M1.5 1.5 H10.5 V10.5 H1.5 Z",
        "reviewer": "M0.5 1.5 H11.5 L6 11 Z",
        "tester": "M1.5 0.5 L11.5 6 L1.5 11.5 Z"
    })
    readonly property string path: paths[role] !== undefined ? paths[role] : ""
    readonly property bool strokeOnly: role === "meta-coordinator"

    implicitWidth: size
    implicitHeight: size
    width: size
    height: size

    Accessible.role: Accessible.Graphic
    Accessible.ignored: path === ""

    Shape {
        visible: glyph.path !== ""
        width: 12
        height: 12
        scale: glyph.size / 12
        transformOrigin: Item.TopLeft
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            fillColor: glyph.strokeOnly ? "transparent" : glyph.color
            strokeColor: glyph.strokeOnly ? glyph.color : "transparent"
            strokeWidth: glyph.strokeOnly ? 2 : 0
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            PathSvg { path: glyph.path }
        }
    }
}
