#include "TerminalGrid.h"

#include <algorithm>

namespace qtmux {

TerminalGrid gridFor(qreal width, qreal height, qreal cellW, qreal cellH) {
    TerminalGrid g;
    // Bewusst `!(x > 0)` statt `x <= 0`: fängt auch NaN mit ab (dort sind BEIDE
    // Vergleiche false, `<=` würde NaN also durchlassen).
    if (!(width > 0) || !(height > 0) || !(cellW > 0) || !(cellH > 0))
        return g;                      // valid bleibt false → Aufrufer resizt nicht

    g.cols = static_cast<int>(std::clamp(width / cellW, qreal(1), qreal(kMaxCols)));
    g.rows = static_cast<int>(std::clamp(height / cellH, qreal(1), qreal(kMaxRows)));
    g.valid = true;
    return g;
}

} // namespace qtmux
