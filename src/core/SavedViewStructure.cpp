#include "SavedViewStructure.h"

#include "SavedViewPaths.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QHash>
#include <QSet>

#include <algorithm>

// Übersetzung: Kontext ausdrücklich, Grund in Hierarchy.cpp.
namespace qtmux::savedview {
namespace {

using hierarchy::Family;
using hierarchy::Gate;
using hierarchy::GateKind;
using hierarchy::Hierarchy;
using hierarchy::NodeKind;
using hierarchy::NodeRef;
using hierarchy::Project;
using hierarchy::ProjectDir;
using hierarchy::ReleaseRule;
using What = Difference::What;

template <typename T, typename Match>
const T *find(const QList<T> &list, Match match)
{
    const auto it = std::find_if(list.cbegin(), list.cend(), match);
    return it == list.cend() ? nullptr : &*it;
}

QString releaseText(ReleaseRule r) { return r == ReleaseRule::NextHigher ? QStringLiteral("next-higher") : QStringLiteral("human-only"); }
QString kindText(hierarchy::DirKind k) { return k == hierarchy::DirKind::GitRoot ? QStringLiteral("git-root") : QStringLiteral("worktree"); }

struct Profile {
    QString id, name, description;
};
QList<Profile> profilesOf(const Project &p)
{
    QList<Profile> out;
    for (const QString &name : p.reviewProfiles) {
        const hierarchy::ProfileDetail d = p.profileDetails.value(name);
        out.append({d.id.isEmpty() ? name : d.id, name, d.description});
    }
    return out;
}

/// Wer über den Schritt urteilen darf, unabhängig davon, wie das Prüfprofil heißt. Dieselbe Frage stellt
/// `projectdraft::apply`, bevor ein Schritt seine Kennung behält.
QString demandOf(const Project &p, const Gate &g)
{
    if (g.kind == GateKind::Test) return QStringLiteral("test");
    if (g.profile.isEmpty()) return QStringLiteral("review");
    const QString id = p.profileDetails.value(g.profile).id;
    return QStringLiteral("review:") + (p.reviewProfiles.contains(g.profile) && !id.isEmpty() ? id : QStringLiteral("name:") + g.profile);
}
bool sameDemand(const Project &a, const Gate &ga, const Project &b, const Gate &gb)
{
    if (demandOf(a, ga) == demandOf(b, gb)) return true;
    // Fehlt das Prüfprofil auf einer Seite, zählt sein Name: Verlangt war es schon.
    const bool missing = !a.reviewProfiles.contains(ga.profile) || !b.reviewProfiles.contains(gb.profile);
    return ga.kind == GateKind::Review && gb.kind == GateKind::Review && !ga.profile.isEmpty() && missing && ga.profile == gb.profile;
}

/// Schlüssel → erster Eintrag; für viele Nachschläge in derselben Liste.
template <typename T, typename Key>
QHash<QString, const T *> indexOf(const QList<T> &list, Key key)
{
    QHash<QString, const T *> out;
    for (const T &x : list)
        if (!out.contains(key(x))) out.insert(key(x), &x);
    return out;
}

/// Unterschiede zweier Listen über einen Schlüssel: nur hier, nur dort, Reihenfolge der gemeinsamen.
template <typename T, typename Key, typename Show, typename Text>
void compareLists(const QList<T> &here, const QList<T> &there, Key key, Show show, Text text, What onlyHere, What onlyThere, What order,
                  QList<Difference> *out)
{
    const auto keys = [&](const QList<T> &list) {
        QSet<QString> all;
        for (const T &x : list) all.insert(key(x));
        return all;
    };
    const QSet<QString> keysHere = keys(here), keysThere = keys(there);
    QStringList commonHere, commonThere, allHere, allThere;
    for (const T &x : here) {
        allHere << show(x);
        if (keysThere.contains(key(x))) commonHere << key(x);
        else out->append({onlyHere, key(x), show(x), text(x), {}});
    }
    for (const T &x : there) {
        allThere << show(x);
        if (keysHere.contains(key(x))) commonThere << key(x);
        else out->append({onlyThere, key(x), show(x), {}, text(x)});
    }
    if (commonHere != commonThere) out->append({order, {}, {}, allHere.join(u'\n'), allThere.join(u'\n')});
}

QString familyName(const Hierarchy &h, const QString &id)
{
    if (id.isEmpty()) return {};
    const Family *f = h.family(id);
    return f && !f->name.isEmpty() ? f->name : id;
}

QList<Difference> differences(const Hierarchy &hereAll, const Project &here, const Hierarchy &thereAll, const Project &there)
{
    QList<Difference> out;
    const auto field = [&out](What what, const QString &a, const QString &b, const QString &id = {}, const QString &subject = {}) {
        if (a != b) out.append({what, id, subject, a, b});
    };
    field(What::Name, here.name, there.name);
    field(What::ShortName, here.shortName, there.shortName);
    if (here.familyId != there.familyId)
        out.append({What::Family, {}, {}, familyName(hereAll, here.familyId), familyName(thereAll, there.familyId)});
    field(What::Release, releaseText(here.release), releaseText(there.release));
    field(What::MaxSessions, QString::number(here.maxSessions), QString::number(there.maxSessions));

    const auto path = [](const ProjectDir &d) { return d.path; };
    compareLists(here.dirs, there.dirs, path, path, path, What::DirectoryOnlyHere, What::DirectoryOnlyThere, What::DirectoryOrder, &out);
    const auto dirsHere = indexOf(here.dirs, path);
    for (const ProjectDir &d : there.dirs)
        if (const ProjectDir *old = dirsHere.value(d.path))
            field(What::DirectoryKind, kindText(old->kind), kindText(d.kind), d.path, d.path);

    const auto stepId = [](const Gate &g) { return g.id; };
    compareLists(here.gates, there.gates, stepId, [](const Gate &g) { return g.name; }, [](const Gate &g) { return g.instructions; },
                 What::StepOnlyHere, What::StepOnlyThere, What::StepOrder, &out);
    const auto gatesHere = indexOf(here.gates, stepId);
    for (const Gate &g : there.gates)
        if (const Gate *old = gatesHere.value(g.id)) {
            field(What::StepName, old->name, g.name, g.id, old->name);
            if (g.kind == GateKind::Review && old->kind == g.kind) field(What::StepProfile, old->profile, g.profile, g.id, old->name);
            field(What::StepInstructions, old->instructions, g.instructions, g.id, old->name);
        }

    const QList<Profile> ph = profilesOf(here), pt = profilesOf(there);
    compareLists(ph, pt, [](const Profile &p) { return p.id; }, [](const Profile &p) { return p.name; },
                 [](const Profile &p) { return p.description; }, What::ProfileOnlyHere, What::ProfileOnlyThere, What::ProfileOrder, &out);
    const auto profilesHere = indexOf(ph, [](const Profile &p) { return p.id; });
    for (const Profile &p : pt)
        if (const Profile *old = profilesHere.value(p.id)) {
            field(What::ProfileName, old->name, p.name, p.id, old->name);
            field(What::ProfileDescription, old->description, p.description, p.id, old->name);
        }

    // Ungleich darf nie als gleich durchgehen, auch wenn ein neues Feld hier vergessen wurde.
    if (out.isEmpty() && !(here == there)) out.append({What::Other, {}, {}, {}, {}});
    return out;
}

QString directoryKey(const QString &path, const StructureInput &in)
{
    const QString known = in.normalize && mayAskFor(path, in.system) ? in.normalize(path) : path;
    return pathKey(known.isEmpty() ? path : known);
}
QSet<QString> directoriesOf(const Project &p, const StructureInput &in)
{
    QSet<QString> out;
    for (const ProjectDir &d : p.dirs) out.insert(directoryKey(d.path, in));
    return out;
}

bool hasNothing(const Hierarchy &h) { return h.families().isEmpty() && h.projects().isEmpty() && !h.hasMemberships(); }

class Comparer {
public:
    Comparer(const SavedView &view, const StructureInput &input) : m_in(input), m_there(view.structure.value_or(Hierarchy())) {}

    StructureComparison run(const SavedView &view)
    {
        m_out.rights = compareRights(view.rights, m_in.rights);
        m_out.nothingHere = hasNothing(m_in.here);
        QHash<QString, QString> earlier;       // Name → Kennung, weiter vorn in der Sicht
        for (const Family &f : m_there.families()) family(f, &earlier);
        if (!m_there.projects().isEmpty())
            for (const Project &p : m_in.here.projects())
                for (const ProjectDir &d : p.dirs)
                    if (QStringList &owners = m_owners[directoryKey(d.path, m_in)]; !owners.contains(p.id)) owners << p.id;
        for (const Project &p : m_there.projects()) project(p);
        stamp();
        return m_out;
    }

private:
    void family(const Family &f, QHash<QString, QString> *earlier)
    {
        FamilyComparison c;
        c.id = f.id;
        c.there = f;
        const Family *here = m_in.here.family(f.id);
        if (here) {
            c.here = *here;
            if (here->name != f.name) c.differences.append({What::Name, {}, {}, here->name, f.name});
        }
        c.match = !here ? Match::MissingHere : c.differences.isEmpty() ? Match::Equal : Match::Differs;
        const QString name = f.name.trimmed().toCaseFolded();
        if (c.match != Match::Equal) {
            QString other;
            for (const Family &x : m_in.here.families())
                if (x.id != f.id && x.name.trimmed().compare(f.name.trimmed(), Qt::CaseInsensitive) == 0) other = x.id;
            if (other.isEmpty()) other = earlier->value(name);
            if (!other.isEmpty()) {
                const Family *x = m_in.here.family(other);
                c.conflicts.append({Conflict::Kind::FamilyName, other, x ? x->name : f.name, {}});
            } else if (const QString why = familyrules::nameProblem({}, f.name); !why.isEmpty()) {
                c.conflicts.append({Conflict::Kind::BadName, f.id, f.name, why});
            }
            if (!c.conflicts.isEmpty()) c.match = Match::Conflict;
        }
        if (!earlier->contains(name)) earlier->insert(name, f.id);
        m_out.families.append(c);
    }

    void project(const Project &p)
    {
        ProjectComparison c;
        c.id = p.id;
        c.there = p;
        const Project *here = m_in.here.project(p.id);
        if (here) {
            c.here = *here;
            c.differences = differences(m_in.here, *here, m_there, p);
            if (c.differences.isEmpty()) {
                m_out.projects.append(c);
                return;
            }
        }
        c.match = here ? Match::Differs : Match::MissingHere;
        conflicts(here, p, &c);
        if (!c.conflicts.isEmpty()) c.match = Match::Conflict;
        if (c.match == Match::Differs) impact(*here, p, &c);
        m_out.projects.append(c);
    }

    void conflicts(const Project *here, const Project &p, ProjectComparison *c)
    {
        using Kind = Conflict::Kind;
        if (const QString why = familyrules::projectNameProblem(p.name, p.shortName); !why.isEmpty())
            c->conflicts.append({Kind::BadName, p.id, p.name, why});
        for (const ProjectDir &d : p.dirs)
            for (const QString &owner : m_owners.value(directoryKey(d.path, m_in)))
                if (owner != p.id) c->conflicts.append({Kind::Directory, owner, m_in.here.project(owner)->name, d.path});
        if (!p.familyId.isEmpty() && !m_in.here.family(p.familyId) && !(here && here->familyId == p.familyId)) {
            const FamilyComparison *f = find(m_out.families, [&](const FamilyComparison &x) { return x.id == p.familyId; });
            if (f && f->match == Match::MissingHere) c->needsFamily = p.familyId;
            else c->conflicts.append({Kind::FamilyUnavailable, p.familyId, familyName(m_there, p.familyId), {}});
        }
        if (!here) return;
        for (const Gate &g : p.gates)
            if (const Gate *old = find(here->gates, [&](const Gate &x) { return x.id == g.id; }); old && !sameDemand(*here, *old, p, g))
                c->conflicts.append({Kind::StepMeansOther, g.id, old->name, {}});
    }

    void impact(const Project &here, const Project &there, ProjectComparison *c)
    {
        static const taskbook::Book kEmpty;
        const taskbook::Book &book = m_in.book ? *m_in.book : kEmpty;
        const Hierarchy &before = m_in.here;
        Hierarchy after = before;
        if (!c->needsFamily.isEmpty()) after.upsertFamily(*m_there.family(c->needsFamily));
        if (!after.upsertProject(there)) return;      // dann lehnt `adoptStructure` das Projekt ab
        const Project now = *after.project(there.id);

        projectdraft::Applied applied;
        for (const Gate &g : now.gates) applied.stepOf.insert(g.id, g.id);
        c->consequences = projectdraft::consequences(before, after, there.id, projectdraft::fromProject(now), applied, book, m_in.nowMs);
        if (here.familyId != there.familyId) c->familyImpact = familyrules::impactBetween(before, after, book);

        const QList<Profile> old = profilesOf(here);
        for (const Profile &p : profilesOf(now)) {
            const Profile *was = find(old, [&](const Profile &x) { return x.id == p.id; });
            if (!was || was->name == p.name) continue;
            QStringList sessions;
            for (const hierarchy::Membership &m : before.memberships())
                if (m.role == hierarchy::Role::Reviewer && m.reviewProfile == was->name
                    && (m.node == NodeRef{NodeKind::Project, here.id} || (!here.familyId.isEmpty() && m.node == NodeRef{NodeKind::Family, here.familyId})))
                    sessions << m.sessionUid;
            if (!sessions.isEmpty()) c->keepOldProfile.append({p.name, sessions});
        }
    }

    void stamp()
    {
        QCryptographicHash hash(QCryptographicHash::Sha256);
        const auto add = [&hash](const QByteArray &part) {
            hash.addData(QByteArray::number(part.size()) + ':');
            hash.addData(part);
        };
        add(m_in.here.toJson());
        add(m_there.toJson());
        add(QByteArray::number(int(m_in.rights.mode)) + ',' + QByteArray::number(int(m_in.rights.unknownCaller)));
        for (const FamilyComparison &f : std::as_const(m_out.families)) add(QByteArray::number(int(f.match)));
        for (const ProjectComparison &p : std::as_const(m_out.projects)) {
            // Auch ein Konflikt: Ein Verzeichnis kann inzwischen ein Verweis auf ein anderes geworden sein.
            add(QByteArray::number(int(p.match)));
            add(p.consequences.affected.join(u'\n').toUtf8());
            for (const projectdraft::Consequence &c : p.consequences.all)
                add((QStringList{c.kind, c.id, QString::number(c.count)} + c.sessions + c.steps).join(u'\n').toUtf8());
            add(p.familyImpact.affected.join(u'\n').toUtf8());
        }
        m_out.stamp = hash.result();
    }

    const StructureInput &m_in;
    const Hierarchy m_there;
    QHash<QString, QStringList> m_owners;      ///< Verzeichnis → Projekte hier
    StructureComparison m_out;
};

}  // namespace

RightsComparison compareRights(const std::optional<Rights> &there, const Rights &here)
{
    using Relation = RightsComparison::Relation;
    RightsComparison out{Relation::NotSaved, here, there};
    if (!there) return out;
    const auto step = [](int a, int b) { return (a > b) - (a < b); };
    // Beide Aufzählungen stehen in der Reihenfolge ihrer Strenge; `test_savedviewstructure` hält das fest.
    const int mode = step(int(there->mode), int(here.mode));
    const int caller = step(int(there->unknownCaller), int(here.unknownCaller));
    if (mode * caller < 0) out.relation = Relation::Mixed;
    else if (mode + caller == 0) out.relation = Relation::Same;
    else out.relation = mode + caller > 0 ? Relation::Stricter : Relation::Weaker;
    return out;
}

StructureComparison compareStructure(const SavedView &view, const StructureInput &input) { return Comparer(view, input).run(view); }

StructureAdoption adoptStructure(const SavedView &view, const StructureInput &input, const StructureComparison &seen,
                                 const StructureChoice &choice)
{
    using Error = StructureAdoption::Error;
    StructureAdoption out;
    out.structure = input.here;
    out.comparison = compareStructure(view, input);
    const auto fail = [&](Error e, const QString &message) {
        out.error = e;
        out.message = message;
        out.structure = input.here;
        out.conflicts.clear();
        return out;
    };
    if (out.comparison.stamp != seen.stamp)
        return fail(Error::Changed, QCoreApplication::translate("qtmux::savedview", "Der Aufbau oder ein Auftrag hat sich inzwischen geändert. Sehen Sie "
                                                                                   "sich den Vergleich noch einmal an."));

    Hierarchy next = input.here;
    QHash<QString, QString> taken;             // Verzeichnis → Name des Projekts, das es eben bekam
    int families = 0, projects = 0;
    for (const FamilyComparison &f : std::as_const(out.comparison.families)) {
        if (!choice.families.contains(f.id)) continue;
        ++families;
        QString why;
        if (f.match == Match::Conflict) out.conflicts << f.id;
        else if (f.match != Match::Equal && !next.upsertFamily(f.there, &why)) return fail(Error::Refused, why);
    }
    for (const ProjectComparison &p : std::as_const(out.comparison.projects)) {
        if (!choice.projects.contains(p.id)) continue;
        ++projects;
        if (p.match == Match::Conflict) {
            out.conflicts << p.id;
            continue;
        }
        if (p.match == Match::Equal) continue;
        if (!p.needsFamily.isEmpty() && !next.family(p.needsFamily))
            return fail(Error::FamilyNotChosen, QCoreApplication::translate("qtmux::savedview", "„%1“ gehört zur Familie „%2“, die es hier nicht gibt. "
                                                                                              "Übernehmen Sie die Familie mit.")
                                                    .arg(p.there.name, familyName(*view.structure, p.needsFamily)));
        QString why;
        if (!next.upsertProject(p.there, &why)) return fail(Error::Refused, why);
        for (const QString &d : directoriesOf(p.there, input))
            if (const QString other = taken.value(d); taken.contains(d))
                return fail(Error::Refused, QCoreApplication::translate("qtmux::savedview", "„%1“ und „%2“ haben in dieser Sicht dasselbe Verzeichnis. "
                                                                                            "Übernehmen Sie nur eines davon.").arg(other, p.there.name));
        for (const QString &d : directoriesOf(p.there, input)) taken.insert(d, p.there.name);
    }
    if (families != QSet<QString>(choice.families.cbegin(), choice.families.cend()).size()
        || projects != QSet<QString>(choice.projects.cbegin(), choice.projects.cend()).size())
        return fail(Error::UnknownChoice, QCoreApplication::translate("qtmux::savedview", "Gewählt ist etwas, das in dieser Sicht nicht steht."));
    out.structure = next;
    return out;
}

}  // namespace qtmux::savedview
