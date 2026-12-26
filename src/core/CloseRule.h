#pragma once

#include "AgentPresence.h"

#include <QList>

namespace qtmux::closerule {

/// Rückfrage vor dem Schließen einer Sitzung durch den Menschen (QTMUX-221). Reine Regel ohne Zustand;
/// die Messwerte liefert `Session::closeFacts`, den offenen Auftrag das Auftragsbuch.

/// Einstellung `window/confirmClose`. Die Zahlen stehen in Einstellungs- und Exportdateien.
enum class Ask { Always = 0, WhenRunning = 1, Never = 2 };
/// Was keine dieser Zahlen ist, gilt als `Always`.
Ask askFromStored(int stored);

struct Facts {
    bool ended = false;        // das Programm ist fort, oder es kam nie zustande
    bool connection = false;   // SSH, seriell oder Plugin
    bool agent = false;
    Foreground foreground = Foreground::Unknown;   // nur ohne `connection` von Belang
    bool openTask = false;
};

enum class Work {
    Ended,     // nichts mehr zu verlieren
    Idle,      // die Shell wartet am Prompt
    Unknown,   // nicht feststellbar (Windows): zählt als laufend
    Busy,
};
Work workOf(const Facts &facts);

/// Fragen, bevor diese Sitzungen schließen? Beendete zählen nie; ohne eine andere wird nicht gefragt.
bool mustAsk(Ask ask, const QList<Facts> &sessions);

}  // namespace qtmux::closerule
