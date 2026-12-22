#pragma once

namespace qtmux {

/// Zähler, an den QML bindet (`revision >= 0 ? … : …`): Er läuft um, bevor er das Ende von `int` erreicht.
/// Danach wäre er negativ, und jede solche Bindung lieferte nur noch ihren Ersatzwert.
constexpr int nextRevision(int n) { return n < 1000000 ? n + 1 : 0; }
static_assert(nextRevision(0) == 1 && nextRevision(999999) == 1000000 && nextRevision(1000000) == 0);

}  // namespace qtmux
