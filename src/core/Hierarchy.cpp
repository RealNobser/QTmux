#include "Hierarchy.h"

#include "GitWorktrees.h"

#include <QCoreApplication>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QSet>
#include <QUuid>

#include <cmath>

namespace qtmux::hierarchy {
namespace {

QString tr(const char *text)
{
    return QCoreApplication::translate("Hierarchy", text);
}

/// Die Tabelle der Rollen. Reihenfolge = `enum class Role`.
const RoleTraits kTraits[] = {
    //  key                 Projekt Familie einzig  Prüfprofil
    {"none",                true,   true,   false,  false},
    {"meta-coordinator",    false,  true,   true,   false},
    {"coordinator",         true,   false,  true,   false},
    {"worker",              true,   false,  false,  false},
    {"reviewer",            true,   true,   false,  true},
    {"tester",              true,   true,   false,  false},
};

constexpr const char *kFormatMarker = "qtmux-hierarchy";

QString nodeKindKey(NodeKind k) { return k == NodeKind::Project ? QStringLiteral("project") : QStringLiteral("family"); }
QString dirKindKey(DirKind k) { return k == DirKind::GitRoot ? QStringLiteral("git-root") : QStringLiteral("worktree"); }
QString gateKindKey(GateKind k) { return k == GateKind::Test ? QStringLiteral("test") : QStringLiteral("review"); }
QString releaseKey(ReleaseRule r) { return r == ReleaseRule::NextHigher ? QStringLiteral("next-higher") : QStringLiteral("human-only"); }

bool placementAllowed(Role role, NodeKind kind)
{
    const RoleTraits &t = traits(role);
    return kind == NodeKind::Project ? t.atProject : t.atFamily;
}

// --- Lesen: kleine Helfer, die bei jedem Fehler einen Grund setzen ---------

struct Reader {
    LoadResult result;

    bool fail(LoadResult::Error e, const QString &msg)
    {
        if (result.error == LoadResult::Error::None) {
            result.error = e;
            result.message = msg;
        }
        return false;
    }

    /// Text-Feld; fehlt es, gilt `fallback` (nur wenn `required` false).
    bool text(const QJsonObject &o, const char *key, QString *out, bool required,
              int maxLen = limits::kMaxTextLength)
    {
        const QJsonValue v = o.value(QLatin1String(key));
        if (v.isUndefined() || v.isNull()) {
            if (required)
                return fail(LoadResult::Error::Invalid,
                            tr("Pflichtfeld „%1“ fehlt.").arg(QLatin1String(key)));
            out->clear();
            return true;
        }
        if (!v.isString())
            return fail(LoadResult::Error::Invalid,
                        tr("Feld „%1“ ist kein Text.").arg(QLatin1String(key)));
        const QString s = v.toString();
        if (s.size() > maxLen)
            return fail(LoadResult::Error::Invalid,
                        tr("Feld „%1“ ist zu lang (%2 Zeichen, erlaubt sind %3).")
                            .arg(QLatin1String(key)).arg(s.size()).arg(maxLen));
        if (required && s.isEmpty())
            return fail(LoadResult::Error::Invalid,
                        tr("Pflichtfeld „%1“ ist leer.").arg(QLatin1String(key)));
        *out = s;
        return true;
    }

    /// Liste; fehlt sie, ist sie leer. `maxCount` begrenzt die Anzahl.
    bool array(const QJsonObject &o, const char *key, QJsonArray *out, int maxCount)
    {
        const QJsonValue v = o.value(QLatin1String(key));
        if (v.isUndefined() || v.isNull()) {
            *out = QJsonArray();
            return true;
        }
        if (!v.isArray())
            return fail(LoadResult::Error::Invalid,
                        tr("Feld „%1“ ist keine Liste.").arg(QLatin1String(key)));
        *out = v.toArray();
        if (out->size() > maxCount)
            return fail(LoadResult::Error::TooMany,
                        tr("Feld „%1“ hat zu viele Einträge (%2, erlaubt sind %3).")
                            .arg(QLatin1String(key)).arg(out->size()).arg(maxCount));
        return true;
    }

    bool object(const QJsonValue &v, const char *what, QJsonObject *out)
    {
        if (!v.isObject())
            return fail(LoadResult::Error::Invalid,
                        tr("Ein Eintrag in „%1“ ist kein Objekt.").arg(QLatin1String(what)));
        *out = v.toObject();
        return true;
    }

    /// Text aus einer festen Menge; fehlt er, gilt der erste Wert.
    template <typename E>
    bool choice(const QJsonObject &o, const char *key, const QList<QPair<QString, E>> &values,
                E *out)
    {
        QString s;
        if (!text(o, key, &s, false))
            return false;
        if (s.isEmpty()) {
            *out = values.first().second;
            return true;
        }
        for (const auto &[k, e] : values) {
            if (k == s) {
                *out = e;
                return true;
            }
        }
        return fail(LoadResult::Error::Invalid,
                    tr("Feld „%1“ hat den unbekannten Wert „%2“.").arg(QLatin1String(key), s));
    }
};

}  // namespace

// --- Rollen ---------------------------------------------------------------

const RoleTraits &traits(Role role)
{
    return kTraits[static_cast<int>(role)];
}

std::optional<Role> roleFromKey(const QString &key)
{
    for (const Role r : allRoles()) {
        if (roleKey(r) == key)
            return r;
    }
    return std::nullopt;
}

QList<Role> allRoles()
{
    return {Role::None, Role::MetaCoordinator, Role::Coordinator,
            Role::Worker, Role::Reviewer, Role::Tester};
}

// --- Pfade ----------------------------------------------------------------

QString diskNormalizer(const QString &path)
{
    return gitrepo::normalizePath(path);
}

QString lexicalNormalizer(const QString &path)
{
    return path.isEmpty() ? QString() : QDir::cleanPath(QDir::fromNativeSeparators(path));
}

bool pathIsInside(const QString &path, const QString &dir)
{
    if (path.isEmpty() || dir.isEmpty())
        return false;
#ifdef Q_OS_WIN
    const Qt::CaseSensitivity cs = Qt::CaseInsensitive;
#else
    const Qt::CaseSensitivity cs = Qt::CaseSensitive;
#endif
    if (path.compare(dir, cs) == 0)
        return true;
    // 🔑 Mit Trenner vergleichen: `/a/b` darf nicht auf `/a/bc` passen.
    const QString prefix = dir.endsWith(u'/') ? dir : dir + u'/';
    return path.startsWith(prefix, cs);
}

// --- Bestand --------------------------------------------------------------

QString Hierarchy::newId()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

const Family *Hierarchy::family(const QString &id) const
{
    for (const Family &f : m_families) {
        if (f.id == id)
            return &f;
    }
    return nullptr;
}

const Project *Hierarchy::project(const QString &id) const
{
    for (const Project &p : m_projects) {
        if (p.id == id)
            return &p;
    }
    return nullptr;
}

bool Hierarchy::hasNode(const NodeRef &node) const
{
    return node.kind == NodeKind::Project ? project(node.id) != nullptr
                                          : family(node.id) != nullptr;
}

bool Hierarchy::upsertFamily(const Family &f)
{
    if (f.id.isEmpty())
        return false;
    for (Family &e : m_families) {
        if (e.id == f.id) {
            e = f;
            return true;
        }
    }
    m_families.append(f);
    return true;
}

bool Hierarchy::upsertProject(const Project &p)
{
    if (p.id.isEmpty())
        return false;
    for (Project &e : m_projects) {
        if (e.id == p.id) {
            e = p;
            return true;
        }
    }
    m_projects.append(p);
    return true;
}

bool Hierarchy::removeProject(const QString &id)
{
    const auto before = m_projects.size();
    m_projects.removeIf([&](const Project &p) { return p.id == id; });
    if (m_projects.size() == before)
        return false;
    m_members.removeIf([&](const auto &it) {
        return it.value().node == NodeRef{NodeKind::Project, id};
    });
    return true;
}

bool Hierarchy::removeFamily(const QString &id)
{
    const auto before = m_families.size();
    m_families.removeIf([&](const Family &f) { return f.id == id; });
    if (m_families.size() == before)
        return false;
    // Vorschlag aus dem Auftrag, umgesetzt: Die Projekte bleiben und stehen ohne Familie oben.
    for (Project &p : m_projects) {
        if (p.familyId == id)
            p.familyId.clear();
    }
    m_members.removeIf([&](const auto &it) {
        return it.value().node == NodeRef{NodeKind::Family, id};
    });
    return true;
}

bool Hierarchy::setMembership(const Membership &m)
{
    if (m.sessionUid.isEmpty() || m.node.id.isEmpty())
        return false;
    m_members.insert(m.sessionUid, m);
    return true;
}

bool Hierarchy::clearMembership(const QString &sessionUid)
{
    return m_members.remove(sessionUid) > 0;
}

std::optional<Membership> Hierarchy::membershipOf(const QString &sessionUid) const
{
    const auto it = m_members.constFind(sessionUid);
    if (it == m_members.cend())
        return std::nullopt;
    return it.value();
}

QStringList Hierarchy::sessionsOf(const NodeRef &node) const
{
    QStringList out;
    for (const Membership &m : m_members) {
        if (m.node == node)
            out.append(m.sessionUid);
    }
    return out;   // QMap: schon nach Kennung sortiert
}

QString Hierarchy::projectForDirectory(const QString &path, const PathNormalizer &normalize) const
{
    const QString np = normalize(path);
    if (np.isEmpty())
        return QString();
    QString best;
    qsizetype bestLen = -1;
    for (const Project &p : m_projects) {
        for (const ProjectDir &d : p.dirs) {
            const QString nd = normalize(d.path);
            if (pathIsInside(np, nd) && nd.size() > bestLen) {   // „>“: Gleichstand → das erste
                best = p.id;
                bestLen = nd.size();
            }
        }
    }
    return best;
}

Superior Hierarchy::superiorOf(const QString &sessionUid) const
{
    using K = Superior::Kind;
    using I = Superior::Irregularity;
    const auto m = membershipOf(sessionUid);
    if (!m || m->role == Role::None)
        return {};
    if (!hasNode(m->node))
        return {K::Human, QString(), I::UnknownNode};
    if (!placementAllowed(m->role, m->node.kind))
        return {K::Human, QString(), I::Misplaced};

    // Wer hat am Knoten `node` die Rolle `role`? Eine → sie; keine → unbesetzt; mehrere → unklar.
    const auto holderAt = [this](const NodeRef &node, Role role) -> Superior {
        QStringList uids;
        for (const Membership &x : m_members) {
            if (x.node == node && x.role == role)
                uids.append(x.sessionUid);
        }
        if (uids.size() == 1)
            return {K::Session, uids.first(), I::None};
        return {K::Human, QString(), uids.isEmpty() ? I::Vacant : I::Ambiguous};
    };

    switch (m->role) {
    case Role::Worker:
    case Role::Reviewer:
    case Role::Tester:
        if (m->node.kind == NodeKind::Project)
            return holderAt(m->node, Role::Coordinator);
        // Reviewer und Tester an einer Familie unterstehen deren Meta-Coordinator.
        return holderAt(m->node, Role::MetaCoordinator);
    case Role::Coordinator: {
        const Project *p = project(m->node.id);
        if (p->familyId.isEmpty() || !family(p->familyId))
            return {K::Human, QString(), I::None};   // ohne Familie: der Mensch, regulär
        Superior s = holderAt({NodeKind::Family, p->familyId}, Role::MetaCoordinator);
        if (s.irregularity == I::Vacant)
            s.irregularity = I::None;                 // Familie ohne Meta-Coordinator: regulär der Mensch
        return s;
    }
    case Role::MetaCoordinator:
        return {K::Human, QString(), I::None};
    case Role::None:
        break;
    }
    return {};
}

QList<Finding> Hierarchy::check(const PathNormalizer &normalize) const
{
    using FK = Finding::Kind;
    QList<Finding> out;

    // 1. Je Zugehörigkeit: Knoten fehlt, Rolle am falschen Knoten.
    for (const Membership &m : m_members) {
        if (!hasNode(m.node)) {
            out.append({FK::UnknownNode, m.node, {m.sessionUid}, {}, QString()});
            continue;
        }
        if (m.role != Role::None && !placementAllowed(m.role, m.node.kind))
            out.append({FK::MisplacedRole, m.node, {m.sessionUid}, {}, roleKey(m.role)});
    }

    const auto holders = [this](const NodeRef &node, Role role) {
        QStringList uids;
        for (const Membership &x : m_members) {
            if (x.node == node && x.role == role)
                uids.append(x.sessionUid);
        }
        return uids;
    };

    // 2. Je Familie: mehr als ein Meta-Coordinator.
    for (const Family &f : m_families) {
        const NodeRef node{NodeKind::Family, f.id};
        const QStringList metas = holders(node, Role::MetaCoordinator);
        if (metas.size() > 1)
            out.append({FK::SeveralMetaCoordinators, node, metas, {}, QString()});
    }

    // 3. Je Projekt: Familie fehlt, mehrere Coordinators, Höchstzahl, unbekanntes Prüfprofil.
    for (const Project &p : m_projects) {
        const NodeRef node{NodeKind::Project, p.id};
        if (!p.familyId.isEmpty() && !family(p.familyId))
            out.append({FK::UnknownFamily, node, {}, {}, p.familyId});
        const QStringList coords = holders(node, Role::Coordinator);
        if (coords.size() > 1)
            out.append({FK::SeveralCoordinators, node, coords, {}, QString()});
        const QStringList members = sessionsOf(node);
        if (p.maxSessions > 0 && members.size() > p.maxSessions)
            out.append({FK::TooManySessions, node, members, {},
                        QStringLiteral("%1/%2").arg(members.size()).arg(p.maxSessions)});
        for (const QString &uid : members) {
            const Membership &m = m_members[uid];
            if (m.role == Role::Reviewer && !m.reviewProfile.isEmpty()
                && !p.reviewProfiles.contains(m.reviewProfile))
                out.append({FK::UnknownReviewProfile, node, {uid}, {}, m.reviewProfile});
        }
    }

    // 4. Dasselbe Verzeichnis in mehr als einem Projekt (nach Normalisierung).
    QList<QString> dirOrder;
    QMap<QString, QStringList> dirProjects;
    for (const Project &p : m_projects) {
        for (const ProjectDir &d : p.dirs) {
            const QString nd = normalize(d.path);
            if (nd.isEmpty())
                continue;
#ifdef Q_OS_WIN
            const QString key = nd.toLower();
#else
            const QString &key = nd;
#endif
            if (!dirProjects.contains(key))
                dirOrder.append(key);
            QStringList &ids = dirProjects[key];
            if (!ids.contains(p.id))
                ids.append(p.id);
        }
    }
    for (const QString &key : dirOrder) {
        const QStringList &ids = dirProjects[key];
        if (ids.size() > 1)
            out.append({FK::SharedDirectory, {NodeKind::Project, ids.first()}, {}, ids, key});
    }
    return out;
}

// --- Ablage ---------------------------------------------------------------

QByteArray Hierarchy::toJson() const
{
    QJsonArray fams;
    for (const Family &f : m_families)
        fams.append(QJsonObject{{"id", f.id}, {"name", f.name}});

    QJsonArray projs;
    for (const Project &p : m_projects) {
        QJsonArray dirs;
        for (const ProjectDir &d : p.dirs)
            dirs.append(QJsonObject{{"path", d.path}, {"kind", dirKindKey(d.kind)}});
        QJsonArray gates;
        for (const Gate &g : p.gates) {
            QJsonObject o{{"kind", gateKindKey(g.kind)}};
            if (!g.profile.isEmpty())
                o.insert("profile", g.profile);
            gates.append(o);
        }
        QJsonObject o{{"id", p.id},
                      {"name", p.name},
                      {"shortName", p.shortName},
                      {"dirs", dirs},
                      {"gates", gates},
                      {"reviewProfiles", QJsonArray::fromStringList(p.reviewProfiles)},
                      {"maxSessions", p.maxSessions},
                      {"release", releaseKey(p.release)}};
        if (!p.familyId.isEmpty())
            o.insert("family", p.familyId);
        projs.append(o);
    }

    QJsonArray members;
    for (const Membership &m : m_members) {
        QJsonObject o{{"session", m.sessionUid},
                      {"node", nodeKindKey(m.node.kind)},
                      {"nodeId", m.node.id},
                      {"role", roleKey(m.role)}};
        if (!m.reviewProfile.isEmpty())
            o.insert("reviewProfile", m.reviewProfile);
        members.append(o);
    }

    const QJsonObject root{{"format", QString::fromLatin1(kFormatMarker)},
                           {"version", kFormatVersion},
                           {"families", fams},
                           {"projects", projs},
                           {"members", members}};
    return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

LoadResult Hierarchy::fromJson(const QByteArray &json, Hierarchy *out)
{
    using E = LoadResult::Error;
    Reader r;

    if (json.size() > limits::kMaxJsonBytes) {
        r.fail(E::TooLarge, tr("Der gespeicherte Aufbau ist zu groß (%1 Bytes, erlaubt sind %2).")
                                .arg(json.size()).arg(limits::kMaxJsonBytes));
        return r.result;
    }
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
        r.fail(E::NotJson, tr("Der gespeicherte Aufbau ist kein lesbares JSON-Objekt."));
        return r.result;
    }
    const QJsonObject root = doc.object();
    if (root.value(QLatin1String("format")).toString() != QLatin1String(kFormatMarker)) {
        r.fail(E::Foreign, tr("Die Daten sind kein gespeicherter Aufbau von QTmux."));
        return r.result;
    }
    const QJsonValue vv = root.value(QLatin1String("version"));
    const double vd = vv.toDouble(-1);
    if (!vv.isDouble() || vd != std::floor(vd) || vd < 1 || vd > 1e6) {
        r.fail(E::BadVersion, tr("Die Fassung des gespeicherten Aufbaus ist ungültig."));
        return r.result;
    }
    r.result.version = static_cast<int>(vd);
    if (r.result.version > kFormatVersion) {
        // 🔑 Nicht lesen und nicht überschreiben: Eine neuere Fassung kann Felder tragen, die
        // diese nicht kennt; beim Zurückschreiben gingen sie verloren.
        r.fail(E::NewerVersion,
               tr("Der gespeicherte Aufbau stammt aus einer neueren QTmux-Fassung (Format %1, "
                  "bekannt ist %2). Er wird nicht gelesen und nicht überschrieben.")
                   .arg(r.result.version).arg(kFormatVersion));
        return r.result;
    }

    Hierarchy h;
    QJsonArray arr;

    // Familien
    if (!r.array(root, "families", &arr, limits::kMaxFamilies))
        return r.result;
    QSet<QString> famIds;
    for (const QJsonValue &v : std::as_const(arr)) {
        QJsonObject o;
        Family f;
        if (!r.object(v, "families", &o) || !r.text(o, "id", &f.id, true)
            || !r.text(o, "name", &f.name, false))
            return r.result;
        if (famIds.contains(f.id)) {
            r.fail(E::Invalid, tr("Die Familie „%1“ steht doppelt im Aufbau.").arg(f.id));
            return r.result;
        }
        famIds.insert(f.id);
        h.m_families.append(f);
    }

    // Projekte
    if (!r.array(root, "projects", &arr, limits::kMaxProjects))
        return r.result;
    QSet<QString> projIds;
    for (const QJsonValue &v : std::as_const(arr)) {
        QJsonObject o;
        Project p;
        if (!r.object(v, "projects", &o) || !r.text(o, "id", &p.id, true)
            || !r.text(o, "name", &p.name, false) || !r.text(o, "shortName", &p.shortName, false)
            || !r.text(o, "family", &p.familyId, false))
            return r.result;
        if (projIds.contains(p.id)) {
            r.fail(E::Invalid, tr("Das Projekt „%1“ steht doppelt im Aufbau.").arg(p.id));
            return r.result;
        }
        projIds.insert(p.id);

        QJsonArray sub;
        if (!r.array(o, "dirs", &sub, limits::kMaxDirsPerProject))
            return r.result;
        for (const QJsonValue &dv : std::as_const(sub)) {
            QJsonObject d;
            ProjectDir pd;
            if (!r.object(dv, "dirs", &d) || !r.text(d, "path", &pd.path, true, limits::kMaxPathLength)
                || !r.choice<DirKind>(d, "kind", {{"git-root", DirKind::GitRoot},
                                                  {"worktree", DirKind::Worktree}}, &pd.kind))
                return r.result;
            p.dirs.append(pd);
        }
        if (!r.array(o, "gates", &sub, limits::kMaxGatesPerProject))
            return r.result;
        for (const QJsonValue &gv : std::as_const(sub)) {
            QJsonObject g;
            Gate gate;
            if (!r.object(gv, "gates", &g)
                || !r.choice<GateKind>(g, "kind", {{"test", GateKind::Test},
                                                   {"review", GateKind::Review}}, &gate.kind)
                || !r.text(g, "profile", &gate.profile, false))
                return r.result;
            p.gates.append(gate);
        }
        if (!r.array(o, "reviewProfiles", &sub, limits::kMaxReviewProfiles))
            return r.result;
        for (const QJsonValue &pv : std::as_const(sub)) {
            if (!pv.isString() || pv.toString().size() > limits::kMaxTextLength) {
                r.fail(E::Invalid, tr("Ein Prüfprofil ist kein gültiger Text."));
                return r.result;
            }
            p.reviewProfiles.append(pv.toString());
        }
        const QJsonValue mv = o.value(QLatin1String("maxSessions"));
        if (!mv.isUndefined() && !mv.isNull()) {
            const double md = mv.toDouble(-1);
            if (!mv.isDouble() || md != std::floor(md) || md < 0 || md > limits::kMaxMembers) {
                r.fail(E::Invalid, tr("Die Höchstzahl an Sitzungen ist ungültig."));
                return r.result;
            }
            p.maxSessions = static_cast<int>(md);
        }
        if (!r.choice<ReleaseRule>(o, "release", {{"next-higher", ReleaseRule::NextHigher},
                                                  {"human-only", ReleaseRule::HumanOnly}},
                                   &p.release))
            return r.result;
        h.m_projects.append(p);
    }

    // Zugehörigkeiten
    if (!r.array(root, "members", &arr, limits::kMaxMembers))
        return r.result;
    for (const QJsonValue &v : std::as_const(arr)) {
        QJsonObject o;
        Membership m;
        QString roleText;
        if (!r.object(v, "members", &o) || !r.text(o, "session", &m.sessionUid, true)
            || !r.choice<NodeKind>(o, "node", {{"project", NodeKind::Project},
                                               {"family", NodeKind::Family}}, &m.node.kind)
            || !r.text(o, "nodeId", &m.node.id, true) || !r.text(o, "role", &roleText, false)
            || !r.text(o, "reviewProfile", &m.reviewProfile, false))
            return r.result;
        const auto role = roleText.isEmpty() ? std::optional<Role>(Role::None) : roleFromKey(roleText);
        if (!role) {
            r.fail(E::Invalid, tr("Die Rolle „%1“ ist unbekannt.").arg(roleText));
            return r.result;
        }
        m.role = *role;
        if (h.m_members.contains(m.sessionUid)) {
            // Genau EIN Knoten je Sitzung: Ein doppelter Eintrag ist ein Widerspruch, den die
            // Ablage nicht still auflöst.
            r.fail(E::Invalid, tr("Die Sitzung „%1“ steht doppelt im Aufbau.").arg(m.sessionUid));
            return r.result;
        }
        h.m_members.insert(m.sessionUid, m);
    }

    *out = h;
    return r.result;
}

}  // namespace qtmux::hierarchy
