#include "ProjectDraft.h"

#include "PlainText.h"

#include <QMap>
#include <QSet>

#include <algorithm>
#include <optional>

namespace qtmux::projectdraft {

using hierarchy::Gate;
using hierarchy::GateKind;
using hierarchy::Membership;
using hierarchy::NodeKind;
using hierarchy::NodeRef;
using hierarchy::Project;
using hierarchy::ReleaseRule;
using hierarchy::Role;

namespace {

constexpr QLatin1String kMissing("missing:");

template <typename T>
const T *byId(const QList<T> &list, const QString &id)
{
    for (const T &x : list)
        if (!x.isNew && x.id == id) return &x;
    return nullptr;
}

template <typename T>
QStringList savedIds(const QList<T> &list)
{
    QStringList out;
    for (const T &x : list)
        if (!x.isNew) out << x.id;
    return out;
}

/// Die Einträge von `list`, die auch in `other` stehen, in ihrer Reihenfolge.
QStringList common(const QStringList &list, const QStringList &other)
{
    QStringList out;
    for (const QString &x : list)
        if (other.contains(x)) out << x;
    return out;
}

/// `list` in der Reihenfolge `order`; was `order` nicht nennt, kommt hinter seinen Vorgänger in `list`.
template <typename T, typename Key>
QList<T> arranged(const QList<T> &list, const QStringList &order, Key key)
{
    QList<T> out;
    for (const QString &id : order)
        for (const T &x : list)
            if (key(x) == id) { out << x; break; }
    for (qsizetype i = 0; i < list.size(); ++i) {
        const auto has = [&](const QString &k) {
            return std::any_of(out.cbegin(), out.cend(), [&](const T &x) { return key(x) == k; });
        };
        if (has(key(list.at(i)))) continue;
        qsizetype at = 0;
        for (qsizetype j = i - 1; j >= 0; --j) {
            const auto it = std::find_if(out.cbegin(), out.cend(), [&](const T &x) { return key(x) == key(list.at(j)); });
            if (it != out.cend()) { at = it - out.cbegin() + 1; break; }
        }
        out.insert(at, list.at(i));
    }
    return out;
}

/// Neue tragen eine Kennung des Dialogs; sie darf nie mit einer gespeicherten verwechselt werden.
template <typename T>
QString keyOf(const T &x) { return (x.isNew ? QLatin1Char('+') : QLatin1Char('=')) + x.id; }

}  // namespace

QString missingProfile(const QString &name) { return kMissing + name; }

Draft fromProject(const Project &p)
{
    Draft d;
    d.maxSessions = p.maxSessions;
    d.release = p.release;
    for (const QString &name : p.reviewProfiles) {
        const hierarchy::ProfileDetail detail = p.profileDetails.value(name);
        d.profiles << Profile{detail.id, false, name, detail.description};
    }
    for (const Gate &g : p.gates) {
        QString profile;
        if (g.kind == GateKind::Review && !g.profile.isEmpty())
            profile = p.profileDetails.contains(g.profile) ? p.profileDetails.value(g.profile).id : missingProfile(g.profile);
        d.steps << Step{hierarchy::gateKey(g), false, g.name, g.kind, profile, g.instructions};
    }
    return d;
}

QString profileName(const Draft &d, const QString &profile)
{
    if (profile.isEmpty() || profile.startsWith(kMissing)) return {};
    for (const Profile &p : d.profiles)
        if (p.id == profile) return p.name;
    return {};
}

/// Name des Prüfprofils, den ein Schritt mit diesem Verweis verlangt; auch der eines fehlenden.
static QString requiredName(const Draft &d, const QString &profile)
{
    return profile.startsWith(kMissing) ? profile.mid(kMissing.size()) : profileName(d, profile);
}

Draft tidied(Draft d)
{
    for (Step &s : d.steps) {
        s.name = s.name.trimmed();
        s.instructions = plaintext::tidy(s.instructions);
        if (s.kind == GateKind::Test) s.profile.clear();
    }
    for (Profile &p : d.profiles) {
        p.name = p.name.trimmed();
        p.description = plaintext::tidy(p.description);
    }
    return d;
}

QList<InputError> check(const Draft &d, const Draft &now)
{
    namespace lim = hierarchy::limits;
    QList<InputError> out;
    const auto text = [&](const QString &place, const QString &id, const QString &field, const QString &value,
                          const QString *saved, int maxLen) {
        if (saved && *saved == value) return;     // so steht es schon da
        if (value.size() > maxLen) out << InputError{QStringLiteral("text-too-long"), place, id, field, 0};
        if (plaintext::hasForbidden(value, true)) out << InputError{QStringLiteral("bad-characters"), place, id, field, 0};
    };
    const auto names = [&](const QString &place, const auto &list, const auto &savedList) {
        for (qsizetype i = 0; i < list.size(); ++i) {
            const auto &x = list.at(i);
            const auto *saved = x.isNew ? nullptr : byId(savedList, x.id);
            const bool untouched = saved && saved->name == x.name;
            const QString field = QStringLiteral("name");
            if (x.name.isEmpty()) {
                out << InputError{QStringLiteral("name-empty"), place, x.id, field, 0};
                continue;
            }
            if (!untouched && x.name.size() > lim::kMaxGateName)
                out << InputError{QStringLiteral("name-too-long"), place, x.id, field, 0};
            if (!untouched && plaintext::hasForbidden(x.name, false))
                out << InputError{QStringLiteral("bad-characters"), place, x.id, field, 0};
            // Beide Stellen nennen einander: Welche der Mensch eben geändert hat, weiß nur der Dialog.
            for (qsizetype j = 0; j < list.size(); ++j) {
                const auto &y = list.at(j);
                if (i == j || y.name.toCaseFolded() != x.name.toCaseFolded()) continue;
                const auto *other = y.isNew ? nullptr : byId(savedList, y.id);
                if (untouched && other && other->name == y.name) continue;   // stand schon doppelt da
                out << InputError{QStringLiteral("name-duplicate"), place, x.id, field, int(j) + 1};
                break;
            }
        }
    };
    const QString step = QStringLiteral("step"), profile = QStringLiteral("profile");
    names(step, d.steps, now.steps);
    for (const Step &s : d.steps) {
        const Step *saved = s.isNew ? nullptr : byId(now.steps, s.id);
        text(step, s.id, QStringLiteral("instructions"), s.instructions, saved ? &saved->instructions : nullptr, lim::kMaxInstructions);
        if (s.kind == GateKind::Review && !s.profile.isEmpty() && profileName(d, s.profile).isEmpty()
            && !(saved && saved->profile == s.profile && s.profile.startsWith(kMissing)))
            out << InputError{QStringLiteral("profile-missing"), step, s.id, profile, 0};
    }
    names(profile, d.profiles, now.profiles);
    for (const Profile &p : d.profiles) {
        const Profile *saved = p.isNew ? nullptr : byId(now.profiles, p.id);
        text(profile, p.id, QStringLiteral("description"), p.description, saved ? &saved->description : nullptr,
             lim::kMaxProfileDescription);
    }
    if (d.steps.size() > lim::kMaxGatesPerProject) out << InputError{QStringLiteral("too-many"), step, {}, {}, 0};
    if (d.profiles.size() > lim::kMaxReviewProfiles) out << InputError{QStringLiteral("too-many"), profile, {}, {}, 0};
    if (d.maxSessions < 0 || d.maxSessions > lim::kMaxMembers)
        out << InputError{QStringLiteral("out-of-range"), QStringLiteral("maxSessions"), {}, {}, 0};
    return out;
}

Rebased rebase(const Draft &base, const Draft &draft, const Draft &now)
{
    Rebased r;
    r.draft = draft;
    if (base == now) return r;
    r.changedElsewhere = true;
    const auto drop = [&r](const char *what, const QString &id, const QString &name) {
        r.dropped << Dropped{QString::fromLatin1(what), id, name};
    };
    // Ein Feld: Der Entwurf gilt, außer dort hat inzwischen jemand anderes etwas anderes eingetragen.
    const auto field = [&](auto &mine, const auto &was, const auto &is, const char *what, const QString &id, const QString &name) {
        if (mine == was || mine == is) { mine = is; return; }
        if (is != was) { drop(what, id, name); mine = is; }
    };
    /// Gemeinsam für Schritte und Profile. `merge` gleicht die Felder ab.
    const auto lists = [&](const auto &baseList, const auto &draftList, const auto &nowList, const char *whole,
                           const char *removal, auto merge) {
        std::remove_cvref_t<decltype(draftList)> out;
        for (auto x : draftList) {
            if (x.isNew) { out << x; continue; }
            const auto *was = byId(baseList, x.id), *is = byId(nowList, x.id);
            if (!is) {
                // Anderswo entfernt. Etwas verloren ist nur, wenn hier daran gearbeitet wurde.
                if (!was || !(*was == x)) drop(whole, x.id, x.name);
                continue;
            }
            merge(x, was ? *was : *is, *is);
            out << x;
        }
        for (const auto &is : nowList) {
            if (byId(draftList, is.id)) continue;
            const auto *was = byId(baseList, is.id);
            if (!was) { out << is; continue; }                    // anderswo hinzugekommen
            if (!(*was == is)) { drop(removal, is.id, is.name); out << is; }   // hier entfernt, dort geändert
        }
        return out;
    };

    r.draft.profiles = lists(base.profiles, draft.profiles, now.profiles, "profile", "profile-removal",
                             [&](Profile &x, const Profile &was, const Profile &is) {
                                 const QString name = x.name;
                                 field(x.name, was.name, is.name, "profile-name", x.id, name);
                                 field(x.description, was.description, is.description, "profile-description", x.id, name);
                             });
    QList<Step> steps = lists(base.steps, draft.steps, now.steps, "step", "step-removal",
                              [&](Step &x, const Step &was, const Step &is) {
                                  const QString name = x.name;
                                  field(x.name, was.name, is.name, "step-name", x.id, name);
                                  field(x.kind, was.kind, is.kind, "step-kind", x.id, name);
                                  field(x.profile, was.profile, is.profile, "step-profile", x.id, name);
                                  field(x.instructions, was.instructions, is.instructions, "step-instructions", x.id, name);
                              });
    // Ein Prüfprofil, das anderswo entfernt wurde, behält am Schritt seinen Namen: Der Mensch soll
    // sehen, was dort verlangt war.
    for (Step &s : steps) {
        if (s.profile.isEmpty() || s.profile.startsWith(kMissing)
            || std::any_of(r.draft.profiles.cbegin(), r.draft.profiles.cend(), [&s](const Profile &p) { return p.id == s.profile; }))
            continue;
        const Profile *was = byId(base.profiles, s.profile);
        s.profile = was ? missingProfile(was->name) : QString();
    }

    // Reihenfolge: bewegt nur gegenüber dem, was beide Seiten kennen.
    const QStringList b = savedIds(base.steps), d = savedIds(draft.steps), n = savedIds(now.steps);
    const bool movedHere = common(b, d) != common(d, b), movedThere = common(b, n) != common(n, b);
    const auto key = [](const Step &s) { return keyOf(s); };
    const auto keys = [](const QList<Step> &list) {
        QStringList out;
        for (const Step &s : list) out << keyOf(s);
        return out;
    };
    if (movedHere && movedThere && common(d, n) != common(n, d)) drop("order", {}, {});
    // `steps` steht in der Reihenfolge des Entwurfs, dahinter, was anderswo hinzukam. Für dessen Platz
    // zählt die Reihenfolge des heutigen Stands.
    if (movedHere && !movedThere) {
        QList<Step> withPlace = arranged(steps, keys(now.steps), key);
        r.draft.steps = arranged(withPlace, keys(draft.steps), key);
    } else {
        QList<Step> withPlace = arranged(steps, keys(draft.steps), key);
        r.draft.steps = arranged(withPlace, keys(now.steps), key);
    }

    field(r.draft.maxSessions, base.maxSessions, now.maxSessions, "maxSessions", {}, {});
    field(r.draft.release, base.release, now.release, "release", {}, {});
    return r;
}

bool apply(Hierarchy *h, const QString &projectId, const Draft &d, Applied *applied, QString *why)
{
    const Project *saved = h->project(projectId);
    if (!saved) return false;
    const Project was = *saved;
    const Draft now = fromProject(was);
    Project p = was;
    p.maxSessions = d.maxSessions;
    p.release = d.release;
    p.reviewProfiles.clear();
    p.profileDetails.clear();
    QHash<QString, QString> renamed;        // alter Name → neuer
    for (const Profile &x : d.profiles) {
        const Profile *old = x.isNew ? nullptr : byId(now.profiles, x.id);
        p.reviewProfiles << x.name;
        p.profileDetails.insert(x.name, {old ? x.id : Hierarchy::newId(), x.description});
        if (old && old->name != x.name) renamed.insert(old->name, x.name);
    }
    p.gates.clear();
    Applied out;
    for (const Step &s : d.steps) {
        const Step *old = s.isNew ? nullptr : byId(now.steps, s.id);
        Gate g;
        g.kind = s.kind;
        // Ändert sich, wer urteilen darf, zählt es wie ein neuer Schritt: Ein Urteil eines Testers ist keines
        // eines Reviewers, und eines ohne das verlangte Prüfprofil ist keines mit ihm. Verglichen wird die
        // KENNUNG des Prüfprofils, ein umbenanntes ist dasselbe. Legt der Mensch ein bisher fehlendes unter
        // seinem Namen an, bleibt es auch dabei: Verlangt war es schon.
        const auto sameProfile = [&] {
            return old->profile == s.profile
                   || (old->profile.startsWith(kMissing) && old->profile.mid(kMissing.size()) == profileName(d, s.profile));
        };
        g.id = old && old->kind == s.kind && sameProfile() ? s.id : Hierarchy::newId();
        g.name = s.name;
        g.instructions = s.instructions;
        if (s.kind == GateKind::Review) g.profile = requiredName(d, s.profile);
        out.stepOf.insert(g.id, s.id);
        p.gates << g;
    }
    Hierarchy next = *h;
    if (!next.upsertProject(p, why)) return false;

    // Reviewer, die ein umbenanntes Prüfprofil tragen, gehen mit.
    if (!renamed.isEmpty()) {
        QHash<QString, QStringList> behind;
        for (Membership m : h->memberships()) {
            if (m.role != Role::Reviewer || !renamed.contains(m.reviewProfile)) continue;
            const QString to = renamed.value(m.reviewProfile);
            if (m.node == NodeRef{NodeKind::Family, was.familyId} && !was.familyId.isEmpty()) {
                // Er prüft für alle Projekte der Familie und trägt nur EINEN Namen.
                const auto &all = h->projects();
                const bool elsewhere = std::any_of(all.cbegin(), all.cend(), [&](const Project &x) {
                    return x.id != projectId && x.familyId == was.familyId && x.reviewProfiles.contains(m.reviewProfile);
                });
                if (elsewhere) { behind[to] << m.sessionUid; continue; }
            } else if (m.node != NodeRef{NodeKind::Project, projectId}) {
                continue;
            }
            m.reviewProfile = to;
            if (!next.setMembership(m, why)) return false;
        }
        for (const Profile &x : d.profiles)
            if (behind.contains(x.name)) out.leftBehind << qMakePair(x.name, behind.value(x.name));
    }
    *h = next;
    if (applied) *applied = out;
    return true;
}

QString weightKey(Weight w)
{
    switch (w) {
    case Weight::None: return QStringLiteral("none");
    case Weight::Info: return QStringLiteral("info");
    case Weight::Confirm: return QStringLiteral("confirm");
    case Weight::Severe: return QStringLiteral("severe");
    }
    return {};
}

QStringList checkers(const Hierarchy &h, const QString &projectId, GateKind kind, const QString &profileName)
{
    Gate g;
    g.kind = kind;
    g.profile = kind == GateKind::Review ? profileName : QString();
    return familyrules::gateStaff(h, projectId, g);
}

QStringList carriers(const Hierarchy &h, const QString &projectId, const QString &profileName)
{
    const Project *p = h.project(projectId);
    QStringList out;
    if (!p || profileName.isEmpty()) return out;
    for (const Membership &m : h.memberships()) {
        const bool here = m.node == NodeRef{NodeKind::Project, projectId}
                          || (!p->familyId.isEmpty() && m.node == NodeRef{NodeKind::Family, p->familyId});
        if (here && m.role == Role::Reviewer && m.reviewProfile == profileName) out << m.sessionUid;
    }
    return out;
}

QList<std::pair<QString, QStringList>> strayProfiles(const Hierarchy &h, const QString &projectId, QStringList required)
{
    QList<std::pair<QString, QStringList>> out;
    const Project *p = h.project(projectId);
    if (!p) return out;
    for (const Membership &m : h.memberships())
        if (m.node == NodeRef{NodeKind::Project, projectId} && m.role == Role::Reviewer) required << m.reviewProfile;
    required.removeDuplicates();
    for (const QString &name : std::as_const(required))
        if (!name.isEmpty() && !p->reviewProfiles.contains(name)) out.append({name, carriers(h, projectId, name)});
    return out;
}

Staff staff(const Hierarchy &h, const QString &projectId, const Draft &given)
{
    Staff out;
    const Project *p = h.project(projectId);
    if (!p) return out;
    const Draft now = fromProject(*p);
    Draft d = tidied(given);
    QSet<QString> bad, used;
    for (const InputError &e : check(d, now))
        if (e.place == QLatin1String("profile") && e.field == QLatin1String("name")) bad.insert(e.id);
    for (const Profile &x : std::as_const(d.profiles))
        if (!bad.contains(x.id)) used.insert(x.name.toCaseFolded());
    for (Profile &x : d.profiles) {
        x.description.clear();
        if (!bad.contains(x.id)) continue;
        // Eine frische Kennung als Platzhalter: Diesen Namen trägt niemand, und er stößt an keinen anderen.
        const Profile *saved = x.isNew ? nullptr : byId(now.profiles, x.id);
        x.name = saved && !used.contains(saved->name.toCaseFolded()) ? saved->name : Hierarchy::newId();
        used.insert(x.name.toCaseFolded());
    }
    // `apply` bekommt nur, was über Reviewer entscheidet: Ein halb getippter Schritt oder eine zu große Zahl hielte es
    // sonst auf. Die Schritte fragt danach jeder für sich.
    Draft people = d;
    people.steps.clear();
    people.maxSessions = now.maxSessions;
    Hierarchy after = h;
    if (!apply(&after, projectId, people)) return out;
    for (const Profile &x : std::as_const(d.profiles)) out.profiles.insert(x.id, carriers(after, projectId, x.name));
    QStringList required;
    for (const Step &s : std::as_const(d.steps)) {
        const QString name = requiredName(d, s.profile);
        // Ein Verweis ins Leere verlangt etwas, das niemand trägt; ohne Namen hieße es „jeder Reviewer“.
        if (!s.profile.isEmpty() && name.isEmpty()) { out.steps.insert(s.id, {}); continue; }
        out.steps.insert(s.id, checkers(after, projectId, s.kind, name));
        if (s.kind == GateKind::Review) required << name;
    }
    out.stray = strayProfiles(after, projectId, required);
    return out;
}

Consequences consequences(const Hierarchy &before, const Hierarchy &after, const QString &projectId,
                          const Draft &d, const Applied &applied, const taskbook::Book &book, qint64 nowMs)
{
    Consequences out;
    const Project *was = before.project(projectId), *will = after.project(projectId);
    if (!was || !will) return out;
    const familyrules::SettingsImpact i = familyrules::settingsImpact(before, after, projectId, book, nowMs);
    out.affected = i.affected;
    out.tasks = int(i.affected.size());
    const auto tasks = [&out](const char *kind, Weight w, const QList<familyrules::TaskName> &list, const QStringList &steps = {}) {
        if (list.isEmpty()) return;
        Consequence c;
        c.kind = QString::fromLatin1(kind);
        c.weight = w;
        c.tasks = list;
        c.steps = steps;
        c.count = int(list.size());
        out.all << c;
    };
    const auto plain = [&out](const char *kind, Weight w) {
        Consequence c;
        c.kind = QString::fromLatin1(kind);
        c.weight = w;
        out.all << c;
    };
    // 🔑 Diese Reihenfolge ist die der Anzeige und bestimmt, welche schwere Folge in der Folgenzeile
    // steht: die erste.
    if (i.chainEmptied) plain("chain-emptied", Weight::Severe);
    if (i.agentsRelease) plain("agent-releases", Weight::Severe);
    tasks("approved-now", Weight::Severe, i.approvedNow);
    tasks("flag-dropped", Weight::Severe, i.flagsDropped, i.flagSteps);
    for (const Gate &g : will->gates) {
        if (!familyrules::gateStaff(after, projectId, g).isEmpty()) continue;
        // Nur, was die Änderung mit sich bringt: Ein Schritt, der heute schon keinen hat, ist keine Folge.
        const auto old = std::find_if(was->gates.cbegin(), was->gates.cend(), [&g](const Gate &x) { return x.id == g.id; });
        if (old != was->gates.cend() && familyrules::gateStaff(before, projectId, *old).isEmpty()) continue;
        Consequence c;
        c.kind = QStringLiteral("step-without-checker");
        c.weight = Weight::Severe;      // danach bleibt jeder Auftrag daran stehen, auch jeder künftige
        c.id = applied.stepOf.value(g.id);
        c.name = g.name;
        out.all << c;
    }
    tasks("back-to-review", Weight::Confirm, i.backToReview, i.reviewSteps);
    tasks("back-to-rework", Weight::Confirm, i.backToRework);
    tasks("unstaffed", Weight::Confirm, i.gatesUnstaffed, i.unstaffedSteps);
    tasks("verdicts-unused", Weight::Confirm, i.verdictsUnused, i.verdictSteps);
    tasks("release-changed", Weight::Confirm, i.releaseChanged);
    const auto sessionsOf = [&](const QString &kind, const QString &name, const QStringList &sessions, const QStringList &steps = {}) {
        Consequence c;
        c.kind = kind;
        c.weight = Weight::Confirm;
        c.name = name;
        for (const Profile &p : d.profiles)
            if (p.name == name) c.id = p.id;
        c.sessions = sessions;
        c.count = int(sessions.size());
        c.steps = steps;
        out.all << c;
    };
    for (const auto &[name, sessions] : applied.leftBehind) sessionsOf(QStringLiteral("profile-left-behind"), name, sessions);
    const bool open = std::any_of(book.tasks().cbegin(), book.tasks().cend(), [&](const taskbook::Task &t) {
        return !taskbook::isClosed(t.state) && !taskbook::isFamilyTask(t) && t.projectId == projectId;
    });
    // 🔑 Darf über einen bestehenden Schritt jemand neu urteilen, sagt es diese Folge, gleich auf welchem Weg:
    // Verglichen wird, wer vorher durfte und wer nachher darf, nicht, was der Entwurf tat.
    // (Etwa: Ein Prüfprofil bekommt einen Namen, den ein Reviewer noch von einem entfernten trägt.)
    // Zählt der Schritt als neuer, weil er etwas anderes verlangt, betrifft es nur offene Aufträge; ohne sie
    // sagt die Folge nichts, was der Mensch nicht gerade selbst eingestellt hat.
    struct Joined { QStringList sessions, steps; };
    QMap<QString, Joined> joined;       // Name des Prüfprofils
    for (const Gate &g : will->gates) {
        const QString draftId = applied.stepOf.value(g.id, g.id);     // im Entwurf behält der Schritt seine Kennung
        const auto old = std::find_if(was->gates.cbegin(), was->gates.cend(), [&](const Gate &x) { return x.id == draftId; });
        if (old == was->gates.cend() || (old->id != g.id && !open)) continue;    // neu: Dort gibt es kein Vorher
        const QStringList before1 = familyrules::gateStaff(before, projectId, *old);
        for (const QString &uid : familyrules::gateStaff(after, projectId, g)) {
            if (before1.contains(uid)) continue;
            Joined &j = joined[g.profile];
            if (!j.sessions.contains(uid)) j.sessions << uid;
            if (!j.steps.contains(g.name)) j.steps << g.name;
        }
    }
    for (auto it = joined.cbegin(); it != joined.cend(); ++it)
        sessionsOf(QStringLiteral("profile-joined"), it.key(), it->sessions, it->steps);
    tasks("request-dropped", Weight::Info, i.requestsDropped, i.requestSteps);
    // K1: Ein Schritt steht jetzt hinter einem offenen, ist aber schon bestanden oder ausgenommen.
    for (const Gate &g : will->gates) {
        QList<familyrules::TaskName> list;
        for (const taskbook::Task &t : book.tasks()) {
            if (taskbook::isClosed(t.state) || taskbook::isFamilyTask(t) || t.projectId != projectId) continue;
            const taskbook::GateState st = taskbook::gateState(t, g.id);
            if ((st == taskbook::GateState::Passed || st == taskbook::GateState::Waived)
                && taskbook::waitsFor(after, t, g.id) && !taskbook::waitsFor(before, t, g.id))
                list << familyrules::TaskName{t.ref, t.title};
        }
        if (list.isEmpty()) continue;
        tasks("step-stays-passed", Weight::Info, list, {g.name});
        out.all.last().id = applied.stepOf.value(g.id);
        out.all.last().name = g.name;
    }
    if (was->release != will->release && !i.agentsRelease) plain("human-releases", Weight::Info);
    const Draft now = fromProject(*was);
    for (const Profile &p : now.profiles) {
        // Führt der Entwurf den Namen wieder (neu angelegt oder umbenannt), fällt er nicht weg.
        if (byId(d.profiles, p.id) || will->reviewProfiles.contains(p.name)) continue;
        Consequence c;
        c.kind = QStringLiteral("profile-removed");
        c.id = p.id;
        c.name = p.name;
        for (const Membership &m : after.memberships()) {
            const bool here = m.node == NodeRef{NodeKind::Project, projectId}
                              || (!will->familyId.isEmpty() && m.node == NodeRef{NodeKind::Family, will->familyId});
            if (here && m.role == Role::Reviewer && m.reviewProfile == p.name)
                c.sessions << m.sessionUid;
        }
        c.count = int(c.sessions.size());
        out.all << c;
    }
    const bool texts = std::any_of(will->gates.cbegin(), will->gates.cend(), [&](const Gate &g) {
        return std::any_of(was->gates.cbegin(), was->gates.cend(), [&g](const Gate &x) {
            return x.id == g.id && (x.name != g.name || x.instructions != g.instructions);
        });
    });
    if (texts && open) plain("texts-apply-next", Weight::Info);
    return out;
}

}  // namespace qtmux::projectdraft
