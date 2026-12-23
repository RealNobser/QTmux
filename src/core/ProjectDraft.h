#pragma once

#include "FamilyRules.h"
#include "Hierarchy.h"
#include "TaskBook.h"

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

/// Entwurf der Projekteinstellungen (QTMUX-187): mehrere Änderungen auf einmal, geprüft, gegen einen
/// inzwischen geänderten Stand abgeglichen und mit ihren Folgen. Gui-frei und rein; die Oberfläche
/// spricht damit über `ProjectSettingsDraft`. Kein MCP-Werkzeug führt hierher.
///
/// 🔑 Dieses Modul liefert Arten und Werte, keine Sätze: Die stehen in der Oberfläche.
namespace qtmux::projectdraft {

using hierarchy::Hierarchy;

struct Step {
    QString id;               ///< Kennung des Schritts; bei `isNew` eine vorläufige des Dialogs
    bool isNew = false;
    QString name;
    hierarchy::GateKind kind = hierarchy::GateKind::Test;
    /// Kennung des verlangten Prüfprofils, leer = jeder Reviewer, `missing:<Name>` = ein Name, den es
    /// im Projekt nicht (mehr) gibt.
    QString profile;
    QString instructions;
    bool operator==(const Step &) const = default;
};
struct Profile {
    QString id;
    bool isNew = false;
    QString name;
    QString description;
    bool operator==(const Profile &) const = default;
};
struct Draft {
    QList<Step> steps;
    QList<Profile> profiles;
    int maxSessions = 0;
    hierarchy::ReleaseRule release = hierarchy::ReleaseRule::HumanOnly;
    bool operator==(const Draft &) const = default;
};

/// Die gespeicherten Einstellungen als Entwurf.
Draft fromProject(const hierarchy::Project &p);
/// Kennzeichen eines Verweises auf ein Prüfprofil, das es nicht gibt.
QString missingProfile(const QString &name);
/// Name zum Verweis `profile` in diesem Entwurf; leer, wenn er ins Leere zeigt oder leer ist.
QString profileName(const Draft &d, const QString &profile);

// --- Eingabefehler ---------------------------------------------------------------

struct InputError {
    QString kind;        ///< name-empty, name-too-long, name-duplicate, text-too-long, bad-characters, profile-missing, too-many, out-of-range
    QString place;       ///< step, profile, maxSessions
    QString id;          ///< Kennung der Stelle wie im Entwurf
    QString field;       ///< name, instructions, description, profile; sonst leer
    int other = 0;       ///< bei name-duplicate: Nummer (ab 1) des anderen
    bool operator==(const InputError &) const = default;
};
/// Alle Fehler auf einmal. `now` ist der gespeicherte Stand: Was dort schon so steht (aus einer alten
/// oder von Hand bearbeiteten Ablage), hält eine andere Änderung nicht auf.
QList<InputError> check(const Draft &d, const Draft &now);

/// Bringt Texte in die Form, in der sie gespeichert werden (Rand, Zeilenenden).
Draft tidied(Draft d);

// --- Von anderer Stelle geändert ---------------------------------------------------

struct Dropped {
    /// step, step-removal, step-name, step-kind, step-profile, step-instructions, order, profile,
    /// profile-removal, profile-name, profile-description, maxSessions, release
    QString what;
    QString id;
    QString name;        ///< Name der Stelle, leer bei order, maxSessions und release
    bool operator==(const Dropped &) const = default;
};
struct Rebased {
    Draft draft;
    QList<Dropped> dropped;
    bool changedElsewhere = false;
};
/// Setzt den Entwurf auf den heutigen Stand um. `base` ist der Stand, von dem er ausging. Hat dieselbe
/// Stelle jemand anderes geändert, gewinnt der heutige Stand; alles Übrige im Entwurf bleibt.
Rebased rebase(const Draft &base, const Draft &draft, const Draft &now);

// --- Anwenden und Folgen -------------------------------------------------------------

struct Applied {
    QHash<QString, QString> stepOf;   ///< Kennung danach → Kennung im Entwurf
    /// Umbenanntes Prüfprofil: Reviewer an der Familie, die den alten Namen behalten, weil ein anderes
    /// Projekt der Familie ihn auch führt. Neuer Name → Sitzungen.
    QList<QPair<QString, QStringList>> leftBehind;
    /// Umgekehrt: Der neue Name gilt in einem anderen Projekt der Familie schon, und diese Reviewer an der
    /// Familie tragen ihn. Ein Schritt, der das Prüfprofil verlangt, nimmt danach auch ihr Urteil.
    QList<QPair<QString, QStringList>> joined;
};
/// Trägt einen fehlerfreien Entwurf ein. Eine neue Kennung bekommen neue Schritte und solche, bei denen
/// sich ändert, WER urteilen darf: andere Art, anderes verlangtes Prüfprofil, von „jeder Reviewer“ auf ein
/// Prüfprofil oder zurück. Ein Urteil von vorher sagt darüber nichts. Ein umbenanntes Prüfprofil nimmt Schritte und Reviewer mit. Bei `false` ist `*h`
/// unverändert.
bool apply(Hierarchy *h, const QString &projectId, const Draft &d, Applied *applied = nullptr, QString *why = nullptr);

enum class Weight { None, Info, Confirm, Severe };
QString weightKey(Weight w);

struct Consequence {
    /// Schwer: chain-emptied, agent-releases, approved-now, flag-dropped. Zu bestätigen:
    /// back-to-review, back-to-rework, unstaffed, verdicts-unused, release-changed,
    /// profile-left-behind, profile-joined. Auskunft: request-dropped, step-stays-passed, human-releases,
    /// step-without-checker, profile-removed, texts-apply-next.
    QString kind;
    Weight weight = Weight::Info;
    QList<familyrules::TaskName> tasks;
    QString id;              ///< Schritt bzw. Prüfprofil wie im Entwurf, wo es um eines geht
    QString name;
    int count = 0;           ///< Zahl der Aufträge bzw. Sitzungen
    QStringList sessions;    ///< Sitzungskennungen, wo es um Sitzungen geht
    QStringList steps;       ///< Namen der Prüfschritte, um die es bei den Aufträgen geht
};
struct Consequences {
    QList<Consequence> all;  ///< in fester Reihenfolge, die schwerste zuerst
    int tasks = 0;           ///< betroffene Aufträge, jeder einmal
    QStringList affected;    ///< samt Zustand; für die Bestätigung
    Weight weight() const { return all.isEmpty() ? Weight::None : all.first().weight; }
};
Consequences consequences(const Hierarchy &before, const Hierarchy &after, const QString &projectId,
                          const Draft &d, const Applied &applied, const taskbook::Book &book, qint64 nowMs);

/// Prüfer für einen Schritt dieser Art mit diesem Prüfprofil (Name, leer = jeder), im Projekt und an
/// dessen Familie, sortiert.
QStringList checkers(const Hierarchy &h, const QString &projectId, hierarchy::GateKind kind, const QString &profileName);

}  // namespace qtmux::projectdraft
