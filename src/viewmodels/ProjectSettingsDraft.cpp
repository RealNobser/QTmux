#include "ProjectSettingsDraft.h"

#include "HierarchyStore.h"
#include "ProjectDraft.h"
#include "RoleBrief.h"
#include "TaskBookStore.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QVariantList>

#include <cmath>
#include <limits>
#include <optional>

namespace qtmux {

using hierarchy::GateKind;
using hierarchy::Hierarchy;
using hierarchy::NodeKind;
using hierarchy::Project;
using hierarchy::ReleaseRule;
using projectdraft::Draft;

/// Was `save` über die Antwort von `plan` hinaus braucht.
class PlannedDraft {
public:
    Hierarchy after;
    bool severe = false;
};

namespace {

QVariantMap failed(const char *error, const QString &problem = {})
{
    QVariantMap m{{"ok", false}, {"error", QString::fromLatin1(error)}};
    if (!problem.isEmpty()) m.insert("problem", problem);
    return m;
}

QString kindKey(GateKind k) { return k == GateKind::Test ? QStringLiteral("test") : QStringLiteral("review"); }
QString releaseKey(ReleaseRule r) { return r == ReleaseRule::NextHigher ? QStringLiteral("next-higher") : QStringLiteral("human-only"); }

QVariantMap toMap(const Draft &d)
{
    QVariantList steps, profiles;
    for (const projectdraft::Step &s : d.steps)
        steps << QVariantMap{{"id", s.id}, {"isNew", s.isNew}, {"name", s.name}, {"kind", kindKey(s.kind)},
                             {"profile", s.profile}, {"instructions", s.instructions}};
    for (const projectdraft::Profile &p : d.profiles)
        profiles << QVariantMap{{"id", p.id}, {"isNew", p.isNew}, {"name", p.name}, {"description", p.description}};
    return {{"steps", steps}, {"profiles", profiles}, {"maxSessions", d.maxSessions}, {"release", releaseKey(d.release)}};
}

/// Undurchsichtig für QML: der Entwurf, von dem es ausging, als Text.
QString baseOf(const Draft &d)
{
    return QString::fromUtf8(QJsonDocument(QJsonObject::fromVariantMap(toMap(d))).toJson(QJsonDocument::Compact));
}

/// Liest einen Entwurf. Nichts wird still übergangen oder ergänzt: Ein Tippfehler im Feld hieße sonst
/// „gespeichert“, ohne dass sich etwas geändert hat, und ein fehlendes Feld löschte etwas.
bool parse(const QVariantMap &in, bool withBase, Draft *out)
{
    static const QStringList kTop{"steps", "profiles", "maxSessions", "release"};
    static const QStringList kStep{"id", "isNew", "name", "kind", "profile", "instructions"};
    static const QStringList kProfile{"id", "isNew", "name", "description"};
    const auto exactly = [](const QVariantMap &m, QStringList keys) {
        keys.sort();
        return m.keys() == keys;
    };
    const auto text = [](const QVariant &v, QString *s) {
        if (v.typeId() != QMetaType::QString) return false;
        *s = v.toString();
        return true;
    };
    if (!exactly(in, withBase ? kTop + QStringList{"base"} : kTop)) return false;
    if (!in.value("steps").canConvert<QVariantList>() || !in.value("profiles").canConvert<QVariantList>()) return false;
    Draft d;
    QSet<QString> ids;
    for (const QVariant &x : in.value("steps").toList()) {
        const QVariantMap m = x.toMap();
        projectdraft::Step s;
        QString kind;
        if (!exactly(m, kStep) || !text(m.value("id"), &s.id) || !text(m.value("name"), &s.name)
            || !text(m.value("kind"), &kind) || !text(m.value("profile"), &s.profile)
            || !text(m.value("instructions"), &s.instructions) || m.value("isNew").typeId() != QMetaType::Bool
            || s.id.isEmpty() || ids.contains(s.id) || (kind != QLatin1String("test") && kind != QLatin1String("review")))
            return false;
        ids.insert(s.id);
        s.isNew = m.value("isNew").toBool();
        s.kind = kind == QLatin1String("test") ? GateKind::Test : GateKind::Review;
        d.steps << s;
    }
    ids.clear();
    for (const QVariant &x : in.value("profiles").toList()) {
        const QVariantMap m = x.toMap();
        projectdraft::Profile p;
        if (!exactly(m, kProfile) || !text(m.value("id"), &p.id) || !text(m.value("name"), &p.name)
            || !text(m.value("description"), &p.description) || m.value("isNew").typeId() != QMetaType::Bool
            || p.id.isEmpty() || ids.contains(p.id))
            return false;
        ids.insert(p.id);
        p.isNew = m.value("isNew").toBool();
        d.profiles << p;
    }
    const QVariant max = in.value("maxSessions");
    bool ok = false;
    const double n = max.toDouble(&ok);
    if (!ok || max.typeId() == QMetaType::QString || max.typeId() == QMetaType::Bool || n != std::floor(n)) return false;
    d.maxSessions = std::abs(n) > 1e9 ? std::numeric_limits<int>::max() : int(n);   // `out-of-range`, nicht `malformed`
    QString release;
    if (!text(in.value("release"), &release)) return false;
    if (release == QLatin1String("next-higher")) d.release = ReleaseRule::NextHigher;
    else if (release == QLatin1String("human-only")) d.release = ReleaseRule::HumanOnly;
    else return false;
    *out = d;
    return true;
}

QVariantList checkerList(const Hierarchy &h, const QStringList &uids)
{
    QVariantList out;
    for (const QString &uid : uids) {
        const std::optional<hierarchy::Membership> m = h.membershipOf(uid);
        if (!m) continue;
        out << QVariantMap{{"uid", uid}, {"role", hierarchy::roleKey(m->role)}, {"family", m->node.kind == NodeKind::Family}};
    }
    return out;
}

/// Reviewer am Projekt und an dessen Familie, die genau dieses Prüfprofil tragen.
QStringList carriers(const Hierarchy &h, const Project &p, const QString &profile)
{
    QStringList out;
    for (const hierarchy::Membership &m : h.memberships()) {
        const bool here = m.node.kind == NodeKind::Project ? m.node.id == p.id : !p.familyId.isEmpty() && m.node.id == p.familyId;
        if (here && m.role == hierarchy::Role::Reviewer && m.reviewProfile == profile) out << m.sessionUid;
    }
    return out;
}

}  // namespace

ProjectSettingsDraft::ProjectSettingsDraft(QObject *parent) : QObject(parent) { watch(); }

HierarchyStore *ProjectSettingsDraft::store() const { return m_storeForTest ? m_storeForTest : HierarchyStore::instance(); }
TaskBookStore *ProjectSettingsDraft::book() const { return m_bookForTest ? m_bookForTest : TaskBookStore::instance(); }

void ProjectSettingsDraft::watch()
{
    const auto bump = [this] { ++m_revision; emit changed(); };
    if (HierarchyStore *h = store(); h != m_watchedH) {
        if (m_watchedH) disconnect(m_watchedH, nullptr, this, nullptr);
        m_watchedH = h;
        if (h) connect(h, &HierarchyStore::changed, this, bump);
    }
    if (TaskBookStore *t = book(); t != m_watchedT) {
        if (m_watchedT) disconnect(m_watchedT, nullptr, this, nullptr);
        m_watchedT = t;
        if (t) connect(t, &TaskBookStore::changed, this, bump);
    }
}

QVariantMap ProjectSettingsDraft::load(const QString &projectId) const
{
    const HierarchyStore *st = store();
    if (!st) return failed("unavailable");
    const Hierarchy &h = st->hierarchy();
    const Project *p = h.project(projectId);
    if (!p) return failed("project-gone");
    const Draft d = projectdraft::fromProject(*p);

    QVariantList steps, profiles, stray;
    for (qsizetype i = 0; i < d.steps.size(); ++i) {
        const projectdraft::Step &s = d.steps.at(i);
        steps << QVariantMap{{"id", s.id}, {"number", int(i) + 1}, {"name", s.name}, {"kind", kindKey(s.kind)},
                             {"profile", s.profile}, {"instructions", s.instructions},
                             {"checkers", checkerList(h, familyrules::gateStaff(h, projectId, p->gates.at(i)))}};
    }
    QStringList strayNames;
    for (const hierarchy::Gate &g : p->gates)
        if (g.kind == GateKind::Review && !g.profile.isEmpty() && !p->reviewProfiles.contains(g.profile)) strayNames << g.profile;
    // Nur am Projekt selbst: Ein Prüfer der Familie darf ein Prüfprofil eines anderen Projekts tragen.
    for (const hierarchy::Membership &m : h.memberships())
        if (m.node == hierarchy::NodeRef{NodeKind::Project, projectId} && m.role == hierarchy::Role::Reviewer
            && !m.reviewProfile.isEmpty() && !p->reviewProfiles.contains(m.reviewProfile))
            strayNames << m.reviewProfile;
    strayNames.removeDuplicates();
    const auto requiring = [&d](const QString &profile) {
        QStringList out;
        for (const projectdraft::Step &s : d.steps)
            if (s.kind == GateKind::Review && s.profile == profile) out << s.id;
        return out;
    };
    for (const projectdraft::Profile &x : d.profiles)
        profiles << QVariantMap{{"id", x.id}, {"name", x.name}, {"description", x.description},
                                {"requiredBy", requiring(x.id)}, {"reviewers", checkerList(h, carriers(h, *p, x.name))}};
    for (const QString &name : strayNames)
        stray << QVariantMap{{"name", name}, {"reviewers", checkerList(h, carriers(h, *p, name))},
                             {"steps", requiring(projectdraft::missingProfile(name))}};
    namespace lim = hierarchy::limits;
    return {{"ok", true}, {"error", QString()}, {"project", rolebrief::cleanName(p->name)}, {"base", baseOf(d)},
            {"steps", steps}, {"profiles", profiles}, {"strayProfiles", stray}, {"maxSessions", d.maxSessions},
            {"sessions", int(h.sessionsOf({NodeKind::Project, projectId}).size())}, {"release", releaseKey(d.release)},
            {"limits", QVariantMap{{"name", lim::kMaxGateName}, {"instructions", lim::kMaxInstructions},
                                   {"description", lim::kMaxProfileDescription}, {"steps", lim::kMaxGatesPerProject},
                                   {"profiles", lim::kMaxReviewProfiles}, {"maxSessions", lim::kMaxMembers}}}};
}

QVariantMap ProjectSettingsDraft::checkersFor(const QString &projectId, const QString &kind, const QString &profile) const
{
    const HierarchyStore *st = store();
    if (!st) return failed("unavailable");
    const Hierarchy &h = st->hierarchy();
    const Project *p = h.project(projectId);
    if (!p) return failed("project-gone");
    if (kind != QLatin1String("test") && kind != QLatin1String("review")) return failed("malformed");
    const GateKind k = kind == QLatin1String("test") ? GateKind::Test : GateKind::Review;
    QStringList uids;
    if (k == GateKind::Test || profile.isEmpty()) {
        uids = projectdraft::checkers(h, projectId, k, {});
    } else if (const QString missing = projectdraft::missingProfile({}); profile.startsWith(missing)) {
        uids = projectdraft::checkers(h, projectId, k, profile.mid(missing.size()));
    } else if (const QString name = projectdraft::profileName(projectdraft::fromProject(*p), profile); !name.isEmpty()) {
        uids = projectdraft::checkers(h, projectId, k, name);
    }
    return {{"ok", true}, {"error", QString()}, {"checkers", checkerList(h, uids)}};
}

QVariantMap ProjectSettingsDraft::plan(const QString &projectId, const QVariantMap &draft) const
{
    return planned(projectId, draft, nullptr);
}

QVariantMap ProjectSettingsDraft::planned(const QString &projectId, const QVariantMap &in, PlannedDraft *out) const
{
    const HierarchyStore *st = store();
    if (!st) return failed("unavailable");
    const Hierarchy &before = st->hierarchy();
    const Project *p = before.project(projectId);
    if (!p) return failed("project-gone");
    Draft given, base;
    const QJsonDocument baseDoc = QJsonDocument::fromJson(in.value("base").toString().toUtf8());
    if (!parse(in, true, &given) || !baseDoc.isObject() || !parse(baseDoc.object().toVariantMap(), false, &base))
        return failed("malformed");

    const Draft now = projectdraft::fromProject(*p);
    const projectdraft::Rebased r = projectdraft::rebase(base, projectdraft::tidied(given), now);
    const Draft d = projectdraft::tidied(r.draft);
    // Der Entwurf geht zurück, wie er getippt wurde; nur auf neuem Stand ist er ein anderer.
    QVariantMap back = toMap(r.changedElsewhere ? r.draft : given);
    back.insert("base", baseOf(now));
    QVariantList dropped, errors, consequences;
    for (const projectdraft::Dropped &x : r.dropped) dropped << QVariantMap{{"what", x.what}, {"id", x.id}, {"name", x.name}};
    QVariantMap answer{{"ok", true}, {"error", QString()}, {"errors", errors}, {"weight", QStringLiteral("none")},
                       {"consequences", consequences}, {"changedElsewhere", r.changedElsewhere}, {"dropped", dropped},
                       {"draft", back}, {"confirm", QString()}};
    const auto line = [&answer](const QString &kind, int count = 0) {
        answer.insert("line", QVariantMap{{"kind", kind}, {"count", count}});
    };

    for (const projectdraft::InputError &e : projectdraft::check(d, now))
        errors << QVariantMap{{"kind", e.kind}, {"place", e.place}, {"id", e.id}, {"field", e.field}, {"other", e.other}};
    if (!errors.isEmpty()) {
        answer.insert("errors", errors);
        line(QStringLiteral("input-error"));
        return answer;
    }
    if (d == now) {
        line(QStringLiteral("unchanged"));
        return answer;
    }
    Hierarchy after = before;
    projectdraft::Applied applied;
    if (!projectdraft::apply(&after, projectId, d, &applied)) return failed("too-large");
    // Nimmt das Buch gerade nichts an, käme die Neubeurteilung erst später, und die Folgen, die der
    // Mensch bestätigt, stimmten dann nicht mehr. Texte, Prüfprofile und Höchstzahl berühren es nicht.
    static const taskbook::Book kEmpty;
    const TaskBookStore *ts = book();
    const auto shape = [](const Draft &x) {
        QStringList s{releaseKey(x.release)};
        for (const projectdraft::Step &y : x.steps) s << y.id + kindKey(y.kind) + (y.isNew ? QStringLiteral("+") : QString());
        return s;
    };
    if (ts && !ts->acceptsChanges() && shape(d) != shape(now)) return failed("book-unavailable", ts->problem());

    const projectdraft::Consequences c = projectdraft::consequences(before, after, projectId, d, applied,
                                                                    ts ? ts->book() : kEmpty, QDateTime::currentMSecsSinceEpoch());
    QStringList print{projectId, baseOf(d), QString::number(st->revision()), c.affected.join(QLatin1Char(','))};
    consequences = consequenceRows(c);
    const projectdraft::Weight weight = c.weight();
    answer.insert("weight", projectdraft::weightKey(weight));
    answer.insert("consequences", consequences);
    if (weight == projectdraft::Weight::Severe) line(c.all.first().kind, c.all.first().count);
    else if (c.tasks > 0) line(QStringLiteral("tasks"), c.tasks);
    else line(QStringLiteral("none"));
    // Der Abdruck deckt den Entwurf, die Folgen als Ganzes, wie die Folgenseite sie zeigt, die betroffenen
    // Aufträge samt Zustand und den Stand des Aufbaus: Eine alte Bestätigung gilt nie für einen anderen Stand.
    print << QString::fromUtf8(QJsonDocument(QJsonArray::fromVariantList(consequences)).toJson(QJsonDocument::Compact));
    answer.insert("confirm", QString::fromLatin1(QCryptographicHash::hash(print.join(QChar(0x1f)).toUtf8(),
                                                                           QCryptographicHash::Sha256).toHex().left(32)));
    if (out) *out = PlannedDraft{after, weight == projectdraft::Weight::Severe};
    return answer;
}

QVariantList ProjectSettingsDraft::consequenceRows(const projectdraft::Consequences &c)
{
    QVariantList rows;
    for (const projectdraft::Consequence &x : c.all) {
        QVariantList tasks;
        for (const familyrules::TaskName &t : x.tasks)
            tasks << QVariantMap{{"node", taskbook::nodeKey(t.ref.node)}, {"number", t.ref.number},
                                 {"label", QStringLiteral("A-%1").arg(t.ref.number)}, {"title", t.title}};
        rows << QVariantMap{{"kind", x.kind}, {"weight", projectdraft::weightKey(x.weight)}, {"tasks", tasks},
                                    {"id", x.id}, {"name", x.name}, {"count", x.count}, {"sessions", x.sessions}, {"steps", x.steps}};
    }
    return rows;
}

QVariantMap ProjectSettingsDraft::save(const QString &projectId, const QVariantMap &draft, const QString &confirm, bool acknowledged)
{
    PlannedDraft p;
    const QVariantMap plan = planned(projectId, draft, &p);
    if (!plan.value("ok").toBool()) return plan;
    const auto refuse = [&plan](const char *why) {
        QVariantMap m = failed(why);
        m.insert("plan", plan);
        return m;
    };
    // Auf neuem Stand gilt erst der zurückgegebene Entwurf; der Mensch hat ihn noch nicht gesehen.
    if (plan.value("changedElsewhere").toBool()) return refuse("changed");
    if (!plan.value("errors").toList().isEmpty()) return refuse("input-error");
    const QString now = plan.value("confirm").toString();
    if (now.isEmpty()) return {{"ok", true}, {"error", QString()}};   // nichts zu ändern
    if (now != confirm) return refuse("changed");
    if (p.severe && !acknowledged) return refuse("not-acknowledged");
    QString why;
    if (!store()->commit(p.after, &why)) return failed("write-failed", why);
    return {{"ok", true}, {"error", QString()}};
}

}  // namespace qtmux
