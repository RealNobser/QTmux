#pragma once

#include <QString>

#include "AgentRegistry.h"

/// Wiederherstellungsbericht (QTMUX-166): Was ist aus dem Agenten einer Sitzung beim
/// Neustart geworden, und war das vorher so angezeigt? Reine Regeln, Gui-frei.
///
/// Zwei Fragen, dieselbe Antwortmenge:
/// - **Vorhersage** (`predictRestore`), solange die Sitzung läuft: Käme der Agent nach einem
///   Neustart mit genau seinem Gespräch zurück? Das zeigt das Flyout.
/// - **Ergebnis** (`restoreOutcome`), beim Wiederherstellen: Was ist geschehen?
///
/// Beide leiten sich aus `AgentRegistry::restorePlan` ab. Es gibt keine zweite Stelle, die
/// rät, wie ein Agent zurückkommt — sonst sagte das Flyout etwas anderes voraus, als der
/// Start dann tut.
namespace qtmux {

/// Die Werte gehen als Zahl in den gespeicherten Stand und an die Oberfläche: nur anhängen.
enum class RestoreOutcome {
    NoAgent = 0,           ///< kein Agent zurückzuholen
    Exact = 1,             ///< mit der bekannten Kennung fortgesetzt
    UnknownId = 2,         ///< Kennung nicht bekannt: frischer Start
    UnknownIdSeveral = 3,  ///< wie 2, im einmaligen Übergang: mehrere Agenten im Verzeichnis
    LatestInDir = 4,       ///< Einstellung „jüngste im Verzeichnis“
    LatestInDirOnce = 5,   ///< einmaliger Übergang: allein im Verzeichnis, jüngste dort
    Picked = 6,            ///< Einstellung „Auswahl beim Start“
    FreshBySetting = 7,    ///< Einstellung „nicht fortsetzen“
    CannotResume = 8,      ///< der Agent kann so nicht fortsetzen (keine Vorlage)
    ResumeFailed = 9       ///< Fortsetzen gescheitert, einmal frisch gestartet
};

/// Hat der Agent belegt sein Gespräch zurück? Nur dann, wenn er mit seiner Kennung
/// fortgesetzt wurde. „Jüngste im Verzeichnis“ kann dasselbe Gespräch treffen, belegt ist
/// es nicht.
constexpr bool isExact(RestoreOutcome o) { return o == RestoreOutcome::Exact; }

/// Zählt die Sitzung im Bericht? Gezählt werden Agenten, nicht Sitzungen ohne Agent — und
/// nicht die, bei denen der Anwender das Fortsetzen abgeschaltet hat: Dort erscheint nichts.
constexpr bool countsInReport(RestoreOutcome o) {
    return o != RestoreOutcome::NoAgent && o != RestoreOutcome::FreshBySetting;
}

/// Kam es anders, als vor dem Beenden angezeigt war? Nur dann erscheint die Hinweiszeile.
/// `hasPrediction` false = der gespeicherte Stand trägt keine Vorhersage (er stammt aus
/// einer älteren Version): Dann war nichts angezeigt, und jede Abweichung überrascht.
/// Wer das Gespräch beim Start selbst auswählt, wird davon nie überrascht.
constexpr bool isSurprise(RestoreOutcome outcome, bool hasPrediction, RestoreOutcome predicted) {
    if (!countsInReport(outcome) || isExact(outcome)) return false;
    if (outcome == RestoreOutcome::Picked) return false;
    if (!hasPrediction) return true;
    return isExact(predicted);
}

/// Liest eine gespeicherte Zahl als Ergebnis; Unbekanntes (auch aus einer neueren Version)
/// gilt als „kein Agent“, also als „keine Vorhersage, die etwas verspricht“.
constexpr RestoreOutcome restoreOutcomeFromInt(int v) {
    return (v >= 0 && v <= 9) ? static_cast<RestoreOutcome>(v) : RestoreOutcome::NoAgent;
}

/// Das Ergebnis zu einem Plan. `storedLine`, `mode`, `rawRef`, `transition` und
/// `aloneInDir` sind dieselben Werte, mit denen der Plan gebildet wurde.
inline RestoreOutcome restoreOutcome(const RestorePlan &plan, const QString &storedLine,
                                     ResumeMode mode, const QString &rawRef, bool transition,
                                     bool aloneInDir) {
    const bool hadRef = AgentRegistry::isSafeSessionRef(rawRef.trimmed());
    switch (plan.kind) {
    case RestoreKind::NoAgent:
        // Eine aufbewahrte Zeile, die die Registry nicht (mehr) kennt, geht unverändert
        // hinaus: ein Agent, den QTmux nicht fortsetzen kann.
        return storedLine.trimmed().isEmpty() ? RestoreOutcome::NoAgent
                                              : RestoreOutcome::CannotResume;
    case RestoreKind::ResumeRef:
        return RestoreOutcome::Exact;
    case RestoreKind::ContinueLast:
        return mode == ResumeMode::Reported ? RestoreOutcome::LatestInDirOnce
                                            : RestoreOutcome::LatestInDir;
    case RestoreKind::Pick:
        return RestoreOutcome::Picked;
    case RestoreKind::Fresh:
    case RestoreKind::FreshWithId:
        if (mode == ResumeMode::None) return RestoreOutcome::FreshBySetting;
        if (mode != ResumeMode::Reported) return RestoreOutcome::CannotResume;
        if (hadRef) return RestoreOutcome::CannotResume;
        return (transition && !aloneInDir) ? RestoreOutcome::UnknownIdSeveral
                                           : RestoreOutcome::UnknownId;
    }
    return RestoreOutcome::NoAgent;
}

/// Die Vorhersage für eine laufende Sitzung: was geschähe mit `storedLine` und `ref` beim
/// nächsten Start im Modus `mode`? Ohne Übergang gerechnet — der ist dann verbraucht.
inline RestoreOutcome predictRestore(const QString &storedLine, ResumeMode mode,
                                     const QString &ref) {
    const RestorePlan plan = AgentRegistry::restorePlan(storedLine, mode, ref, QString(), false, false);
    return restoreOutcome(plan, storedLine, mode, ref, false, false);
}

/// Die Zahlen der Hinweiszeile.
struct RestoreTally {
    int agents = 0;     ///< gezählte Agenten
    int exact = 0;      ///< davon mit ihrem Gespräch zurück
    int notExact = 0;   ///< davon nicht
    int surprises = 0;  ///< davon anders, als vorher angezeigt war

    void add(RestoreOutcome outcome, bool hasPrediction, RestoreOutcome predicted) {
        if (!countsInReport(outcome)) return;
        ++agents;
        if (isExact(outcome)) ++exact;
        else ++notExact;
        if (isSurprise(outcome, hasPrediction, predicted)) ++surprises;
    }
    /// Erscheint die Hinweiszeile?
    bool showsNotice() const { return surprises > 0; }
};

/// Kurzname für Protokolle und MCP (`list_sessions`).
inline QString restoreOutcomeName(RestoreOutcome o) {
    switch (o) {
    case RestoreOutcome::NoAgent:          return QStringLiteral("none");
    case RestoreOutcome::Exact:            return QStringLiteral("exact");
    case RestoreOutcome::UnknownId:        return QStringLiteral("unknown-id");
    case RestoreOutcome::UnknownIdSeveral: return QStringLiteral("unknown-id-several");
    case RestoreOutcome::LatestInDir:      return QStringLiteral("latest-in-dir");
    case RestoreOutcome::LatestInDirOnce:  return QStringLiteral("latest-in-dir-once");
    case RestoreOutcome::Picked:           return QStringLiteral("picked");
    case RestoreOutcome::FreshBySetting:   return QStringLiteral("fresh-by-setting");
    case RestoreOutcome::CannotResume:     return QStringLiteral("cannot-resume");
    case RestoreOutcome::ResumeFailed:     return QStringLiteral("resume-failed");
    }
    return QStringLiteral("none");
}

} // namespace qtmux
