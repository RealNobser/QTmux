#include "CloseRule.h"

namespace qtmux::closerule {

Ask askFromStored(int stored)
{
    switch (stored) {
    case int(Ask::WhenRunning): return Ask::WhenRunning;
    case int(Ask::Never): return Ask::Never;
    default: return Ask::Always;
    }
}

Work workOf(const Facts &f)
{
    if (f.ended) return Work::Ended;
    if (f.agent || f.connection || f.openTask) return Work::Busy;
    switch (f.foreground) {
    case Foreground::Shell: return Work::Idle;
    case Foreground::Other: return Work::Busy;
    case Foreground::Unknown: break;
    }
    return Work::Unknown;
}

bool mustAsk(Ask ask, const QList<Facts> &sessions)
{
    if (ask == Ask::Never) return false;
    for (const Facts &f : sessions) {
        const Work w = workOf(f);
        if (w == Work::Ended) continue;
        if (ask == Ask::Always || w != Work::Idle) return true;
    }
    return false;
}

}  // namespace qtmux::closerule
