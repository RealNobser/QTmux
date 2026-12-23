#include "FamilyRules.h"

#include <QCoreApplication>
#include <QSet>

#include <algorithm>

namespace qtmux::familyrules {

namespace {

QString tr(const char *text) { return QCoreApplication::translate("qtmux::familyrules", text); }

bool refuse(QString *why, const QString &text)
{
    if (why) *why = text;
    return false;
}

/// Zeichen, die eine Zeile vortäuschen oder die Anzeige drehen (dieselben, die `cleanName` entfernt).
bool hasControl(const QString &s)
{
    for (const QChar c : s) {
        const char16_t u = c.unicode();
        if (c.category() == QChar::Other_Control || c.category() == QChar::Separator_Line
            || c.category() == QChar::Separator_Paragraph || (u >= 0x202A && u <= 0x202E) || (u >= 0x2066 && u <= 0x2069)
            || u == 0x200E || u == 0x200F || u == 0x061C)
            return true;
    }
    return false;
}

/// Offene Tore des Auftrags, für die es keinen Prüfer gibt.
QSet<QString> unstaffedGates(const Hierarchy &h, const taskbook::Task &t)
{
    QSet<QString> out;
    for (const hierarchy::Gate &g : taskbook::gatesOf(h, t)) {
        const QString key = hierarchy::gateKey(g);
        const taskbook::GateState s = taskbook::gateState(t, key);
        if (s != taskbook::GateState::Passed && s != taskbook::GateState::Waived
            && taskbook::gateJudges(h, t, key).isEmpty())
            out << key;
    }
    return out;
}

/// Leer, doppelt oder mit Steuerzeichen? Prüfprofile unterscheiden Groß und Klein (`gateAccepts`),
/// zwei nur darin verschiedene verwechselt aber der Mensch.
QString profilesProblem(const QStringList &profiles)
{
    QSet<QString> seen;
    for (const QString &p : profiles) {
        if (p.trimmed().isEmpty()) return tr("Ein Prüfprofil braucht einen Namen.");
        if (hasControl(p)) return tr("Ein Name darf keine Zeilenumbrüche und keine Steuerzeichen enthalten.");
        const QString k = p.trimmed().toCaseFolded();
        if (seen.contains(k)) return tr("Das Prüfprofil „%1“ steht zweimal in der Liste.").arg(p.trimmed());
        seen << k;
    }
    return {};
}

}  // namespace

QString familyByName(const Hierarchy &h, const QString &name)
{
    const QString n = name.trimmed();
    if (n.isEmpty()) return {};
    for (const hierarchy::Family &f : h.families())
        if (f.name.trimmed().compare(n, Qt::CaseInsensitive) == 0) return f.id;
    return {};
}

QString projectNameProblem(const QString &name, const QString &shortName)
{
    if (name.trimmed().isEmpty()) return tr("Der Name des Projekts darf nicht leer sein.");
    return hasControl(name.trimmed()) || hasControl(shortName.trimmed())
               ? tr("Ein Name darf keine Zeilenumbrüche und keine Steuerzeichen enthalten.") : QString();
}

QString nameProblem(const Hierarchy &h, const QString &name, const QString &exceptId)
{
    const QString n = name.trimmed();
    if (n.isEmpty()) return tr("Der Name der Familie darf nicht leer sein.");
    if (hasControl(n)) return tr("Ein Name darf keine Zeilenumbrüche und keine Steuerzeichen enthalten.");
    for (const hierarchy::Family &f : h.families())
        if (f.id != exceptId && f.name.trimmed().compare(n, Qt::CaseInsensitive) == 0)
            return tr("Eine Familie „%1“ gibt es schon.").arg(f.name);
    return {};
}

bool create(Hierarchy *h, const QString &id, const QString &name, QString *why)
{
    if (h->family(id)) return refuse(why, tr("Diese Familie gibt es schon."));
    if (const QString p = nameProblem(*h, name); !p.isEmpty()) return refuse(why, p);
    return h->upsertFamily({id, name.trimmed()}, why);
}

bool rename(Hierarchy *h, const QString &id, const QString &name, QString *why)
{
    if (!h->family(id)) return refuse(why, tr("Diese Familie gibt es nicht."));
    if (const QString p = nameProblem(*h, name, id); !p.isEmpty()) return refuse(why, p);
    return h->upsertFamily({id, name.trimmed()}, why);
}

bool moveProject(Hierarchy *h, const QString &projectId, const QString &familyId, QString *why)
{
    const hierarchy::Project *p = h->project(projectId);
    if (!p) return refuse(why, tr("Dieses Projekt gibt es nicht."));
    if (!familyId.isEmpty() && !h->family(familyId)) return refuse(why, tr("Diese Familie gibt es nicht."));
    hierarchy::Project moved = *p;
    moved.familyId = familyId;
    return h->upsertProject(moved, why);
}

Impact impactBetween(const Hierarchy &before, const Hierarchy &after, const taskbook::Book &book)
{
    Impact out;
    for (const taskbook::Task &t : book.tasks()) {
        if (taskbook::isClosed(t.state)) continue;
        const bool detached = !taskbook::orphansOf(before, t).any() && taskbook::orphansOf(after, t).any();
        const bool release = taskbook::releaseApprovers(before, t).sessions != taskbook::releaseApprovers(after, t).sessions;
        const bool gate = unstaffedGates(before, t).isEmpty() && !unstaffedGates(after, t).isEmpty();
        out.detached += detached;
        out.releaseChanged += release;
        out.gatesUnstaffed += gate;
        if (detached || release || gate)
            out.affected << taskbook::nodeKey(t.ref.node) + QLatin1Char('#') + QString::number(t.ref.number);
    }
    out.affected.sort();
    return out;
}

bool changeSettings(Hierarchy *h, const QString &projectId, const SettingsChange &change, QString *why)
{
    const hierarchy::Project *now = h->project(projectId);
    if (!now) return refuse(why, tr("Dieses Projekt gibt es nicht."));
    hierarchy::Project p = *now;
    if (change.profiles) {
        if (const QString bad = profilesProblem(*change.profiles); !bad.isEmpty()) return refuse(why, bad);
        p.reviewProfiles.clear();
        for (const QString &name : *change.profiles) p.reviewProfiles << name.trimmed();
    }
    if (change.gates) {
        p.gates = *change.gates;
        for (hierarchy::Gate &g : p.gates) {
            if (hasControl(g.profile))
                return refuse(why, tr("Ein Name darf keine Zeilenumbrüche und keine Steuerzeichen enthalten."));
            g.profile = g.profile.trimmed();
            if (!g.id.isEmpty()) continue;
            // Der bisherige Dialog kennt weder Kennung noch Name noch Prüfanweisung. Sie bleiben stehen.
            for (const hierarchy::Gate &old : now->gates)
                if (old.kind == g.kind && old.profile == g.profile
                    && std::none_of(p.gates.cbegin(), p.gates.cend(), [&old](const hierarchy::Gate &x) { return x.id == old.id; })) {
                    g = old;
                    break;
                }
        }
    }
    if (change.gates || change.profiles) {
        QSet<QString> seen;
        for (const hierarchy::Gate &g : std::as_const(p.gates)) {
            // Ein neuer (ohne Kennung) neben einem gleichen: Dieser Weg kann sie nicht unterscheiden.
            const bool twin = g.id.isEmpty() && std::count_if(p.gates.cbegin(), p.gates.cend(), [&g](const hierarchy::Gate &x) {
                                  return x.kind == g.kind && x.profile == g.profile; }) > 1;
            const QString key = hierarchy::gateKey(g);
            if (twin || seen.contains(key)) return refuse(why, tr("Derselbe Prüfschritt steht zweimal in der Prüfkette."));
            seen << key;
            if (g.kind == hierarchy::GateKind::Review && !g.profile.isEmpty() && !p.reviewProfiles.contains(g.profile))
                return refuse(why, tr("Ein Prüfschritt verlangt das Prüfprofil „%1“, das nicht in der Liste steht.").arg(g.profile));
        }
    }
    if (change.maxSessions) {
        if (*change.maxSessions < 0 || *change.maxSessions > hierarchy::limits::kMaxMembers)
            return refuse(why, tr("Die Höchstzahl der Sitzungen liegt zwischen 0 (keine) und %1.").arg(hierarchy::limits::kMaxMembers));
        p.maxSessions = *change.maxSessions;
    }
    if (change.release) p.release = *change.release;
    return h->upsertProject(p, why);
}

SettingsImpact settingsImpact(const Hierarchy &before, const Hierarchy &after, const QString &projectId,
                              const taskbook::Book &book, qint64 nowMs)
{
    using taskbook::GateState;
    using taskbook::State;
    SettingsImpact out;
    const hierarchy::Project *was = before.project(projectId), *will = after.project(projectId);
    if (!was || !will) return out;
    out.chainEmptied = !was->gates.isEmpty() && will->gates.isEmpty();
    out.agentsRelease = was->release != will->release && will->release == hierarchy::ReleaseRule::NextHigher;
    taskbook::Book then = book;
    then.reevaluate(after, nowMs);
    for (const taskbook::Task &t : book.tasks()) {
        if (taskbook::isClosed(t.state) || taskbook::isFamilyTask(t) || t.projectId != projectId) continue;
        const taskbook::Task *next = then.find(t.ref);
        if (!next) continue;
        const TaskName name{t.ref, t.title};
        bool hit = false;
        const auto note = [&](QList<TaskName> &list) { list << name; hit = true; };
        if (next->state != t.state) {
            if (next->state == State::InReview) note(out.backToReview);
            else if (next->state == State::Rework) note(out.backToRework);
            else if (next->state == State::Approved) note(out.approvedNow);
        }
        QSet<QString> kept;
        for (const hierarchy::Gate &g : taskbook::gatesOf(after, t)) kept << hierarchy::gateKey(g);
        bool flagged = false, done = false, asked = false;
        for (const hierarchy::Gate &g : taskbook::gatesOf(before, t)) {
            const QString key = hierarchy::gateKey(g);
            if (kept.contains(key)) continue;
            const GateState s = taskbook::gateState(t, key);
            flagged |= s == GateState::Flagged;
            done |= s == GateState::Passed || s == GateState::Waived;
            for (const taskbook::Exception &e : t.exceptions)
                asked |= e.gate == key && e.status == taskbook::Exception::Status::Pending;
        }
        if (flagged) note(out.flagsDropped);
        if (done) note(out.verdictsUnused);
        if (asked) note(out.requestsDropped);
        if (!(unstaffedGates(after, t) - unstaffedGates(before, t)).isEmpty()) note(out.gatesUnstaffed);
        // Eine schon erteilte Freigabe bleibt gültig; dann entscheidet niemand mehr.
        if (next->state != State::ReleaseApproved
            && taskbook::releaseApprovers(before, t).sessions != taskbook::releaseApprovers(after, t).sessions)
            note(out.releaseChanged);
        if (hit)
            out.affected << QStringLiteral("%1#%2/%3/%4>%5").arg(taskbook::nodeKey(t.ref.node)).arg(t.ref.number)
                                .arg(t.submission).arg(taskbook::stateKey(t.state), taskbook::stateKey(next->state));
    }
    out.affected.sort();
    return out;
}

QStringList gateStaff(const Hierarchy &h, const QString &projectId, const hierarchy::Gate &gate)
{
    const hierarchy::Project *p = h.project(projectId);
    if (!p) return {};
    // Dieselbe Regel wie für einen Auftrag, an dem noch niemand Partei ist.
    Hierarchy with = h;
    hierarchy::Project trial = *p;
    trial.gates = {gate};
    if (trial.gates.first().id.isEmpty()) trial.gates.first().id = QStringLiteral("trial");
    if (!with.upsertProject(trial)) return {};
    taskbook::Task t;
    t.ref.node = {hierarchy::NodeKind::Project, projectId};
    t.projectId = projectId;
    return taskbook::gateJudges(with, t, trial.gates.first().id);
}

}  // namespace qtmux::familyrules
