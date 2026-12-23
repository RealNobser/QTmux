#include "Hierarchy.h"

#include "PlainText.h"

#include "GitWorktrees.h"

#include <QCoreApplication>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QHash>
#include <QSet>
#include <QUuid>

#include <climits>
#include <cmath>

// Übersetzung: Jeder Text nennt seinen Kontext ausdrücklich (`QCoreApplication::translate("qtmux::hierarchy", …)`).
// Ein `tr()` ohne Klasse ließe lupdate den Kontext aus der umgebenden Stelle ableiten (Namensraum,
// Klasse oder Hilfs-Struct, je Aufruf verschieden), während der Aufruf zur Laufzeit einen
// anderen nannte: Die Übersetzung stand dann im Katalog und griff nie. Wächter:
// `tests/tst_coretranslations.cpp` gegen die gebaute englische Übersetzung.
namespace qtmux::hierarchy {
namespace {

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

void setWhy(QString *why, const QString &text)
{
    if (why)
        *why = text;
}

// --- Prüfregeln: EINE Stelle für Eintragen und Lesen ----------------------

/// Kennung: nicht leer, höchstens `kMaxTextLength` Zeichen.
bool checkId(const QString &v, const char *what, QString *why)
{
    if (v.isEmpty()) {
        setWhy(why, QCoreApplication::translate("qtmux::hierarchy", "Die Kennung „%1“ ist leer.").arg(QLatin1String(what)));
        return false;
    }
    if (v.size() > limits::kMaxTextLength) {
        setWhy(why, QCoreApplication::translate("qtmux::hierarchy", "Die Kennung „%1“ ist zu lang (%2 Zeichen, erlaubt sind %3).")
                        .arg(QLatin1String(what)).arg(v.size()).arg(limits::kMaxTextLength));
        return false;
    }
    // Kennungen stehen in Antworten an Agenten und im Rollenbrief. Beim Lesen ist eine beschädigte hier schon
    // ersetzt (`safeId`).
    if (plaintext::hasForbidden(v, false)) {
        setWhy(why, QCoreApplication::translate("qtmux::hierarchy", "Das Feld „%1“ enthält Steuer-, Format- oder Richtungszeichen.")
                        .arg(QLatin1String(what)));
        return false;
    }
    return true;
}

/// Freier Text (darf leer sein), höchstens `maxLen` Zeichen.
bool checkText(const QString &v, const char *what, QString *why, int maxLen = limits::kMaxTextLength)
{
    if (v.size() > maxLen) {
        setWhy(why, QCoreApplication::translate("qtmux::hierarchy", "Das Feld „%1“ ist zu lang (%2 Zeichen, erlaubt sind %3).")
                        .arg(QLatin1String(what)).arg(v.size()).arg(maxLen));
        return false;
    }
    return true;
}

bool checkCount(qsizetype n, int max, const char *what, QString *why)
{
    if (n > max) {
        setWhy(why, QCoreApplication::translate("qtmux::hierarchy", "Zu viele Einträge in „%1“ (%2, erlaubt sind %3).")
                        .arg(QLatin1String(what)).arg(n).arg(max));
        return false;
    }
    return true;
}

bool validFamily(const Family &f, QString *why)
{
    return checkId(f.id, "id", why) && checkText(f.name, "name", why);
}

/// Text des Menschen: Länge und Zeichen (`plaintext::hasForbidden`), für Name, Prüfanweisung, Beschreibung und
/// die Namen der Prüfprofile. Dieselbe Regel nennt der Entwurf der Einstellungen je Feld (`projectdraft::check`).
bool checkPlain(const QString &v, const char *what, QString *why, int maxLen, bool multiLine)
{
    if (!checkText(v, what, why, maxLen))
        return false;
    if (plaintext::hasForbidden(v, multiLine)) {
        setWhy(why, QCoreApplication::translate("qtmux::hierarchy", "Das Feld „%1“ enthält Steuer-, Format- oder Richtungszeichen.")
                        .arg(QLatin1String(what)));
        return false;
    }
    return true;
}

/// Mengen und Längen, noch ohne die Zeichen: So weit prüft auch das Lesen, bevor es bereinigt.
bool validSizes(const Project &p, QString *why)
{
    if (!checkId(p.id, "id", why) || !checkText(p.name, "name", why)
        || !checkText(p.shortName, "shortName", why) || (!p.familyId.isEmpty() && !checkId(p.familyId, "family", why))
        || !checkCount(p.dirs.size(), limits::kMaxDirsPerProject, "dirs", why)
        || !checkCount(p.gates.size(), limits::kMaxGatesPerProject, "gates", why)
        || !checkCount(p.reviewProfiles.size(), limits::kMaxReviewProfiles, "reviewProfiles", why))
        return false;
    for (const ProjectDir &d : p.dirs) {
        if (d.path.isEmpty()) {
            setWhy(why, QCoreApplication::translate("qtmux::hierarchy", "Ein Verzeichnis des Projekts „%1“ hat keinen Pfad.").arg(p.id));
            return false;
        }
        if (!checkText(d.path, "path", why, limits::kMaxPathLength))
            return false;
    }
    for (const Gate &g : p.gates) {
        if (!checkText(g.profile, "profile", why) || !checkText(g.id, "gate id", why)
            || !checkText(g.name, "gate name", why, limits::kMaxGateName)
            || !checkText(g.instructions, "instructions", why, limits::kMaxInstructions))
            return false;
    }
    for (const QString &rp : p.reviewProfiles) {
        if (!checkText(rp, "reviewProfiles", why))
            return false;
    }
    for (const ProfileDetail &d : p.profileDetails) {
        if (!checkText(d.id, "profile id", why)
            || !checkText(d.description, "description", why, limits::kMaxProfileDescription))
            return false;
    }
    if (p.maxSessions < 0 || p.maxSessions > limits::kMaxMembers) {
        setWhy(why, QCoreApplication::translate("qtmux::hierarchy", "Die Höchstzahl an Sitzungen muss zwischen 0 und %1 liegen.")
                        .arg(limits::kMaxMembers));
        return false;
    }
    return true;
}

bool validProject(const Project &p, QString *why)
{
    if (!validSizes(p, why))
        return false;
    for (const Gate &g : p.gates) {
        if (!checkPlain(g.name, "gate name", why, limits::kMaxGateName, false)
            || !checkPlain(g.profile, "profile", why, limits::kMaxTextLength, false)
            || !checkPlain(g.instructions, "instructions", why, limits::kMaxInstructions, true))
            return false;
    }
    for (const QString &name : p.reviewProfiles) {
        if (!checkPlain(name, "reviewProfiles", why, limits::kMaxTextLength, false))
            return false;
    }
    for (const ProfileDetail &d : p.profileDetails) {
        if (!checkPlain(d.description, "description", why, limits::kMaxProfileDescription, true))
            return false;
    }
    return true;
}

/// Wie `validSizes`: So weit prüft das Lesen, bevor es bereinigt.
bool membershipSizes(const Membership &m, QString *why)
{
    return checkId(m.sessionUid, "session", why) && checkId(m.node.id, "nodeId", why)
        && checkText(m.reviewProfile, "reviewProfile", why);
}

bool validMembership(const Membership &m, QString *why)
{
    return membershipSizes(m, why) && checkPlain(m.reviewProfile, "reviewProfile", why, limits::kMaxTextLength, false);
}

// --- Ablage: Objekte und ihre Größe ---------------------------------------

QJsonObject familyObject(const Family &f)
{
    return QJsonObject{{"id", f.id}, {"name", f.name}};
}

QJsonObject projectObject(const Project &p)
{
    QJsonArray dirs;
    for (const ProjectDir &d : p.dirs)
        dirs.append(QJsonObject{{"path", d.path}, {"kind", dirKindKey(d.kind)}});
    QJsonArray gates;
    for (const Gate &g : p.gates) {
        QJsonObject o{{"id", g.id}, {"kind", gateKindKey(g.kind)}, {"name", g.name}};
        if (!g.profile.isEmpty())
            o.insert("profile", g.profile);
        if (!g.instructions.isEmpty())
            o.insert("instructions", g.instructions);
        gates.append(o);
    }
    QJsonObject details;
    for (auto it = p.profileDetails.cbegin(); it != p.profileDetails.cend(); ++it) {
        QJsonObject o{{"id", it->id}};
        if (!it->description.isEmpty())
            o.insert("description", it->description);
        details.insert(it.key(), o);
    }
    QJsonObject o{{"id", p.id},
                  {"name", p.name},
                  {"shortName", p.shortName},
                  {"dirs", dirs},
                  {"gates", gates},
                  {"reviewProfiles", QJsonArray::fromStringList(p.reviewProfiles)},
                  {"maxSessions", p.maxSessions},
                  {"release", releaseKey(p.release)}};
    if (!details.isEmpty())
        o.insert("profileDetails", details);
    if (!p.familyId.isEmpty())
        o.insert("family", p.familyId);
    return o;
}

QJsonObject memberObject(const Membership &m)
{
    QJsonObject o{{"session", m.sessionUid},
                  {"node", nodeKindKey(m.node.kind)},
                  {"nodeId", m.node.id},
                  {"role", roleKey(m.role)}};
    if (!m.reviewProfile.isEmpty())
        o.insert("reviewProfile", m.reviewProfile);
    return o;
}

/// Größe eines Eintrags im kompakten JSON. Im kompakten Format ist die Größe des Ganzen genau
/// die Summe der Teile plus Klammern und Kommas; darauf beruht `storedSize()`.
qint64 compactSize(const QJsonObject &o)
{
    return QJsonDocument(o).toJson(QJsonDocument::Compact).size();
}

/// Mehr an Bytes, wenn ein Eintrag der Größe `size` an eine Liste mit `count` Einträgen kommt
/// (ab dem zweiten mit einem Komma).
qint64 appendDelta(qsizetype count, qint64 size)
{
    return size + (count > 0 ? 1 : 0);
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

    /// Text-Feld; fehlt es, ist es leer. Typ und Länge prüft hier nur der Typ; die Länge prüfen
    /// die gemeinsamen Regeln (`validFamily` usw.), damit Eintragen und Lesen gleich urteilen.
    bool text(const QJsonObject &o, const char *key, QString *out)
    {
        const QJsonValue v = o.value(QLatin1String(key));
        if (v.isUndefined() || v.isNull()) {
            out->clear();
            return true;
        }
        if (!v.isString())
            return fail(LoadResult::Error::Invalid,
                        QCoreApplication::translate("qtmux::hierarchy", "Feld „%1“ ist kein Text.").arg(QLatin1String(key)));
        *out = v.toString();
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
                        QCoreApplication::translate("qtmux::hierarchy", "Feld „%1“ ist keine Liste.").arg(QLatin1String(key)));
        *out = v.toArray();
        if (out->size() > maxCount)
            return fail(LoadResult::Error::TooMany,
                        QCoreApplication::translate("qtmux::hierarchy", "Feld „%1“ hat zu viele Einträge (%2, erlaubt sind %3).")
                            .arg(QLatin1String(key)).arg(out->size()).arg(maxCount));
        return true;
    }

    bool object(const QJsonValue &v, const char *what, QJsonObject *out)
    {
        if (!v.isObject())
            return fail(LoadResult::Error::Invalid,
                        QCoreApplication::translate("qtmux::hierarchy", "Ein Eintrag in „%1“ ist kein Objekt.").arg(QLatin1String(what)));
        *out = v.toObject();
        return true;
    }

    /// Text aus einer festen Menge; fehlt er, gilt der erste Wert.
    template <typename E>
    bool choice(const QJsonObject &o, const char *key, const QList<QPair<QString, E>> &values,
                E *out)
    {
        QString s;
        if (!text(o, key, &s))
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
                    QCoreApplication::translate("qtmux::hierarchy", "Feld „%1“ hat den unbekannten Wert „%2“.").arg(QLatin1String(key), s));
    }

    /// Gemeinsame Regel anwenden; ihr Grund wird zum Lesefehler.
    template <typename T>
    bool valid(bool (*rule)(const T &, QString *), const T &value)
    {
        QString why;
        return rule(value, &why) || fail(LoadResult::Error::Invalid, why);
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

QString legacyGateKey(const Gate &g)
{
    const QString base = gateKindKey(g.kind);
    return g.profile.isEmpty() ? base : base + QLatin1Char(':') + g.profile;
}

namespace {
QString derivedId(const QString &projectId, const QString &what)
{
    // Fester Namensraum, nur für diesen Zweck; der Wert darf sich nie ändern.
    static const QUuid ns(QStringLiteral("{8d6f2c1e-5b0a-4e53-9c2d-3a7f41e0b187}"));
    return QUuid::createUuidV5(ns, projectId + QChar(0x1f) + what).toString(QUuid::WithoutBraces);
}
}  // namespace

QString derivedGateId(const QString &projectId, const QString &legacyKey)
{
    return derivedId(projectId, QStringLiteral("gate") + QChar(0x1f) + legacyKey);
}

QString defaultGateName(const Gate &g)
{
    const QString base = g.kind == GateKind::Test ? QStringLiteral("Test") : QStringLiteral("Review");
    const QString profile = plaintext::oneLine(g.profile, limits::kMaxGateName);
    if (profile.isEmpty())
        return base;
    return g.kind == GateKind::Test ? profile
                                    : plaintext::oneLine(base + QLatin1Char(' ') + profile, limits::kMaxGateName);
}

namespace {

/// Jeder Prüfschritt bekommt Kennung und Namen, jedes Prüfprofil eine Kennung. `gateId` und `profileId`
/// liefern die fehlenden.
template <typename GateId, typename ProfileId>
void complete(Project *p, GateId gateId, ProfileId profileId)
{
    QSet<QString> ids, names;
    QList<Gate> gates;
    for (Gate g : std::as_const(p->gates)) {
        if (g.id.isEmpty())
            g.id = gateId(g);
        if (ids.contains(g.id))
            continue;
        ids.insert(g.id);
        if (!g.name.isEmpty())
            names.insert(g.name.toCaseFolded());
        gates.append(g);
    }
    for (Gate &g : gates) {
        if (!g.name.isEmpty())
            continue;
        const QString base = defaultGateName(g);
        QString name = base;
        for (int n = 2; names.contains(name.toCaseFolded()); ++n) {
            const QString tail = QStringLiteral(" %1").arg(n);
            name = plaintext::oneLine(base, limits::kMaxGateName - int(tail.size())) + tail;
        }
        names.insert(name.toCaseFolded());
        g.name = name;
    }
    p->gates = gates;
    QMap<QString, ProfileDetail> details;
    for (const QString &name : std::as_const(p->reviewProfiles)) {
        ProfileDetail d = p->profileDetails.value(name);
        if (d.id.isEmpty())
            d.id = profileId(name);
        details.insert(name, d);
    }
    p->profileDetails = details;
}

}  // namespace

void adoptProject(Project *p)
{
    complete(p, [p](const Gate &g) { return derivedGateId(p->id, legacyGateKey(g)); },
             [p](const QString &name) { return derivedId(p->id, QStringLiteral("profile") + QChar(0x1f) + name); });
}

QString safeId(const QString &stored)
{
    return plaintext::hasForbidden(stored, false) ? derivedId(stored, QStringLiteral("damaged")) : stored;
}

namespace {

/// Nimmt verbotene Zeichen aus einem gelesenen Aufbau, OHNE Verschiedenes gleich zu machen.
///
/// 🔑 Zwei Namen, die sich nur in einem unsichtbaren Zeichen unterscheiden, sähen danach gleich aus. Bei einem
/// Prüfprofil vereinigte das still zwei Kreise von Prüfern. Darum bekommt der bereinigte dann eine Zahl
/// („intern 2“); wer unbeschädigt dasteht, behält seinen Namen. Die Zuordnung gilt für den ganzen Aufbau,
/// weil ein Reviewer an der Familie einen Namen aus mehreren Projekten trägt.
class Cleaner {
public:
    plaintext::Restorer texts;

    /// Kennungen von Knoten und Sitzungen: ersetzt, sobald sie gelesen sind, also VOR jeder Prüfung auf Doppelte.
    /// Eine zu lange bleibt stehen, die lehnt `checkId` ab.
    void identity(QString *id)
    {
        if (id->size() > limits::kMaxTextLength) return;
        if (const QString safe = safeId(*id); safe != *id) { *id = safe; ++texts.cleaned; }
    }

    /// Zuerst alle Namen von Prüfprofilen melden, gleich wo sie stehen.
    void see(const QString &profile)
    {
        if (!m_seen.contains(profile)) m_seen << profile;
    }
    void settle()
    {
        QSet<QString> taken;
        for (const QString &raw : std::as_const(m_seen))
            if (!plaintext::hasForbidden(raw, false)) taken.insert(raw.toCaseFolded());
        for (const QString &raw : std::as_const(m_seen))
            if (plaintext::hasForbidden(raw, false)) m_names.insert(raw, available(raw, QStringLiteral("Profil"), limits::kMaxTextLength, &taken));
    }
    void profile(QString *name)
    {
        const auto it = m_names.constFind(*name);
        if (it == m_names.cend()) return;
        *name = *it;
        ++texts.cleaned;
    }
    void project(Project *p)
    {
        QSet<QString> steps;
        for (const Gate &g : std::as_const(p->gates))
            if (!plaintext::hasForbidden(g.name, false)) steps.insert(g.name.toCaseFolded());
        for (Gate &g : p->gates) {
            identity(&g.id);
            if (plaintext::hasForbidden(g.name, false)) {
                g.name = available(g.name, defaultGateName(Gate{g.kind, {}}), limits::kMaxGateName, &steps);
                ++texts.cleaned;
            }
            texts.block(&g.instructions);
            profile(&g.profile);
        }
        QMap<QString, ProfileDetail> details;
        for (QString &name : p->reviewProfiles) {
            ProfileDetail d = p->profileDetails.value(name);
            texts.block(&d.description);
            identity(&d.id);
            profile(&name);
            details.insert(name, d);
        }
        p->profileDetails = details;
    }

private:
    /// Der bereinigte Name, falls schon vergeben mit einer Zahl; `fallback`, wenn nichts übrig bleibt.
    static QString available(const QString &raw, const QString &fallback, int maxLen, QSet<QString> *taken)
    {
        QString base = plaintext::oneLine(raw, maxLen);
        if (base.isEmpty()) base = fallback;
        QString name = base;
        for (int n = 2; taken->contains(name.toCaseFolded()); ++n) {
            const QString tail = QStringLiteral(" %1").arg(n);
            name = plaintext::oneLine(base, maxLen - int(tail.size())) + tail;
        }
        taken->insert(name.toCaseFolded());
        return name;
    }

    QStringList m_seen;
    QHash<QString, QString> m_names;
};

}  // namespace

std::optional<Gate> gateFromKey(const QString &key)
{
    const qsizetype colon = key.indexOf(QLatin1Char(':'));
    const QString base = colon < 0 ? key : key.left(colon);
    Gate g;
    if (base == QLatin1String("test"))
        g.kind = GateKind::Test;
    else if (base == QLatin1String("review"))
        g.kind = GateKind::Review;
    else
        return std::nullopt;
    if (colon >= 0) {
        g.profile = key.mid(colon + 1);
        if (g.profile.isEmpty())
            return std::nullopt;   // „review:“ ohne Profil ist kein Schlüssel, den gateKey bildet
    }
    return g;
}

bool gateAccepts(const Gate &g, Role role, const QString &reviewProfile)
{
    if (g.kind == GateKind::Test)
        return role == Role::Tester;
    return role == Role::Reviewer && (g.profile.isEmpty() || g.profile == reviewProfile);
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

qint64 Hierarchy::storedSize() const
{
    if (m_bytes < 0)
        m_bytes = toJson().size();
    return m_bytes;
}

bool Hierarchy::fitsAfter(qint64 delta, QString *why) const
{
    const qint64 after = storedSize() + delta;
    if (after > limits::kMaxJsonBytes) {
        setWhy(why, QCoreApplication::translate("qtmux::hierarchy", "Der Aufbau würde zu groß (%1 Bytes, erlaubt sind %2).")
                        .arg(after).arg(limits::kMaxJsonBytes));
        return false;
    }
    return true;
}

bool Hierarchy::upsertFamily(const Family &f, QString *why)
{
    if (!validFamily(f, why))
        return false;
    const qint64 size = compactSize(familyObject(f));
    for (Family &e : m_families) {
        if (e.id == f.id) {
            const qint64 delta = size - compactSize(familyObject(e));
            if (!fitsAfter(delta, why))
                return false;
            m_bytes = storedSize() + delta;
            e = f;
            return true;
        }
    }
    if (!checkCount(m_families.size() + 1, limits::kMaxFamilies, "families", why))
        return false;
    const qint64 delta = appendDelta(m_families.size(), size);
    if (!fitsAfter(delta, why))
        return false;
    m_bytes = storedSize() + delta;
    m_families.append(f);
    return true;
}

bool Hierarchy::upsertProject(const Project &given, QString *why)
{
    // Erst die Mengen: `complete` soll nicht über eine unbegrenzte Kette laufen.
    if (!validProject(given, why))
        return false;
    Project p = given;
    // Neu heißt neu: eine zufällige Kennung, nie die berechnete der Übernahme.
    complete(&p, [](const Gate &) { return newId(); }, [](const QString &) { return newId(); });
    if (!validProject(p, why))
        return false;
    const qint64 size = compactSize(projectObject(p));
    for (Project &e : m_projects) {
        if (e.id == p.id) {
            const qint64 delta = size - compactSize(projectObject(e));
            if (!fitsAfter(delta, why))
                return false;
            m_bytes = storedSize() + delta;
            e = p;
            return true;
        }
    }
    if (!checkCount(m_projects.size() + 1, limits::kMaxProjects, "projects", why))
        return false;
    const qint64 delta = appendDelta(m_projects.size(), size);
    if (!fitsAfter(delta, why))
        return false;
    m_bytes = storedSize() + delta;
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
    m_bytes = -1;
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
    m_bytes = -1;
    return true;
}

bool Hierarchy::setMembership(const Membership &m, QString *why)
{
    if (!validMembership(m, why))
        return false;
    const qint64 size = compactSize(memberObject(m));
    const auto it = m_members.find(m.sessionUid);
    qint64 delta = 0;
    if (it != m_members.end()) {
        delta = size - compactSize(memberObject(it.value()));
    } else {
        if (!checkCount(m_members.size() + 1, limits::kMaxMembers, "members", why))
            return false;
        delta = appendDelta(m_members.size(), size);
    }
    if (!fitsAfter(delta, why))
        return false;
    m_bytes = storedSize() + delta;
    m_members.insert(m.sessionUid, m);
    return true;
}

bool Hierarchy::clearMembership(const QString &sessionUid)
{
    if (m_members.remove(sessionUid) == 0)
        return false;
    m_bytes = -1;
    return true;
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
        if (p->familyId.isEmpty())
            return {K::Human, QString(), I::None};   // ohne Familie: der Mensch, regulär
        if (!family(p->familyId))
            return {K::Human, QString(), I::UnknownFamily};   // wie `check()`: UnknownFamily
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

QList<Finding> Hierarchy::check(const PathNormalizer &normalize, const RunningCheck &isRunning) const
{
    using FK = Finding::Kind;
    QList<Finding> out;
    // Wie viele der genannten Sitzungen gerade nicht laufen; -1 ohne Laufzeitwissen (N7).
    const auto notRunning = [&isRunning](const QStringList &uids) {
        if (!isRunning) return -1;
        int n = 0;
        for (const QString &uid : uids)
            if (!isRunning(uid)) ++n;
        return n;
    };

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
            out.append({FK::SeveralCoordinators, node, coords, {}, QString(), notRunning(coords)});
        const QStringList members = sessionsOf(node);
        if (p.maxSessions > 0 && members.size() > p.maxSessions)
            out.append({FK::TooManySessions, node, members, {},
                        QStringLiteral("%1/%2").arg(members.size()).arg(p.maxSessions),
                        notRunning(members)});
        for (const QString &uid : members) {
            const Membership &m = m_members[uid];
            if (m.role == Role::Reviewer && !m.reviewProfile.isEmpty()
                && !p.reviewProfiles.contains(m.reviewProfile))
                out.append({FK::UnknownReviewProfile, node, {uid}, {}, m.reviewProfile});
        }
        // QTMUX-169: Prüfkette. Ein doppelter Name je einmal, in Reihenfolge der Kette (nur aus einer
        // von Hand bearbeiteten Datei; über den Namen spricht MCP einen Schritt an).
        QSet<QString> seenGates, reportedGates;
        for (const Gate &g : p.gates) {
            const QString key = g.name.toCaseFolded();
            if (seenGates.contains(key) && !reportedGates.contains(key)) {
                out.append({FK::DuplicateGate, node, {}, {}, g.name});
                reportedGates.insert(key);
            }
            seenGates.insert(key);
            if (g.kind == GateKind::Review && !g.profile.isEmpty()
                && !p.reviewProfiles.contains(g.profile))
                out.append({FK::UnknownGateProfile, node, {}, {}, g.profile});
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
        fams.append(familyObject(f));
    QJsonArray projs;
    for (const Project &p : m_projects)
        projs.append(projectObject(p));
    QJsonArray members;
    for (const Membership &m : m_members)
        members.append(memberObject(m));

    const QJsonObject root{{"format", QString::fromLatin1(kFormatMarker)},
                           {"version", kFormatVersion},
                           {"families", fams},
                           {"projects", projs},
                           {"members", members}};
    // Kompakt: Nur so ist die Größe genau die Summe der Teile (`storedSize`).
    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

LoadResult Hierarchy::fromJson(const QByteArray &json, Hierarchy *out)
{
    using E = LoadResult::Error;
    Reader r;

    if (json.trimmed().isEmpty()) {
        r.fail(E::Empty, QCoreApplication::translate("qtmux::hierarchy", "Es gibt keinen gespeicherten Aufbau."));
        return r.result;
    }
    if (json.size() > limits::kMaxReadBytes) {
        // Nicht gelesen heißt nicht „darf überschrieben werden“: Eine so große Datei hat diese
        // Fassung nie geschrieben (`upsert*` lehnt es ab), sie stammt also von woanders.
        r.fail(E::TooLarge, QCoreApplication::translate("qtmux::hierarchy", "Der gespeicherte Aufbau ist zu groß (%1 Bytes, erlaubt sind %2). "
                               "Er wird nicht gelesen und nicht überschrieben.")
                                .arg(json.size()).arg(limits::kMaxReadBytes));
        return r.result;
    }
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
        r.fail(E::NotJson, QCoreApplication::translate("qtmux::hierarchy", "Der gespeicherte Aufbau ist kein lesbares JSON-Objekt."));
        return r.result;
    }
    const QJsonObject root = doc.object();
    if (root.value(QLatin1String("format")).toString() != QLatin1String(kFormatMarker)) {
        r.fail(E::Foreign, QCoreApplication::translate("qtmux::hierarchy", "Die Daten sind kein gespeicherter Aufbau von QTmux."));
        return r.result;
    }
    const QJsonValue vv = root.value(QLatin1String("version"));
    if (!vv.isDouble()) {
        r.fail(E::BadVersion, QCoreApplication::translate("qtmux::hierarchy", "Die Fassung des gespeicherten Aufbaus ist ungültig."));
        return r.result;
    }
    const double vd = vv.toDouble();
    if (vd != std::floor(vd)) {
        // Eine Bruchzahl hat keine Fassung je geschrieben: ungültig, nicht „neuer“.
        r.fail(E::BadVersion, QCoreApplication::translate("qtmux::hierarchy", "Die Fassung des gespeicherten Aufbaus ist ungültig."));
        return r.result;
    }
    if (vd > kFormatVersion) {
        // 🔑 Jede ganze Zahl über der bekannten ist „neuer“, gleich wie groß (auch 1e300):
        // Nicht lesen und nicht überschreiben, sonst gingen Felder der neueren Fassung verloren.
        r.result.version = vd >= double(INT_MAX) ? INT_MAX : static_cast<int>(std::ceil(vd));
        r.fail(E::NewerVersion,
               QCoreApplication::translate("qtmux::hierarchy", "Der gespeicherte Aufbau stammt aus einer neueren QTmux-Fassung (Format %1, "
                  "bekannt ist %2). Er wird nicht gelesen und nicht überschrieben.")
                   .arg(vv.toVariant().toString()).arg(kFormatVersion));
        return r.result;
    }
    if (vd < 1) {
        r.fail(E::BadVersion, QCoreApplication::translate("qtmux::hierarchy", "Die Fassung des gespeicherten Aufbaus ist ungültig."));
        return r.result;
    }
    r.result.version = static_cast<int>(vd);

    Hierarchy h;
    QJsonArray arr;
    Cleaner cleaner;

    // Familien
    if (!r.array(root, "families", &arr, limits::kMaxFamilies))
        return r.result;
    QSet<QString> famIds;
    for (const QJsonValue &v : std::as_const(arr)) {
        QJsonObject o;
        Family f;
        if (!r.object(v, "families", &o) || !r.text(o, "id", &f.id) || !r.text(o, "name", &f.name))
            return r.result;
        cleaner.identity(&f.id);
        if (!r.valid(validFamily, f)) return r.result;
        if (famIds.contains(f.id)) {
            r.fail(E::Invalid, QCoreApplication::translate("qtmux::hierarchy", "Die Familie „%1“ steht doppelt im Aufbau.").arg(f.id));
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
        if (!r.object(v, "projects", &o) || !r.text(o, "id", &p.id) || !r.text(o, "name", &p.name)
            || !r.text(o, "shortName", &p.shortName) || !r.text(o, "family", &p.familyId))
            return r.result;
        cleaner.identity(&p.id);
        cleaner.identity(&p.familyId);

        QJsonArray sub;
        if (!r.array(o, "dirs", &sub, limits::kMaxDirsPerProject))
            return r.result;
        for (const QJsonValue &dv : std::as_const(sub)) {
            QJsonObject d;
            ProjectDir pd;
            if (!r.object(dv, "dirs", &d) || !r.text(d, "path", &pd.path)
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
                || !r.text(g, "profile", &gate.profile) || !r.text(g, "id", &gate.id)
                || !r.text(g, "name", &gate.name) || !r.text(g, "instructions", &gate.instructions))
                return r.result;
            p.gates.append(gate);
        }
        if (!r.array(o, "reviewProfiles", &sub, limits::kMaxReviewProfiles))
            return r.result;
        for (const QJsonValue &pv : std::as_const(sub)) {
            if (!pv.isString()) {
                r.fail(E::Invalid, QCoreApplication::translate("qtmux::hierarchy", "Ein Prüfprofil ist kein Text."));
                return r.result;
            }
            p.reviewProfiles.append(pv.toString());
        }
        if (const QJsonValue dv = o.value(QLatin1String("profileDetails")); !dv.isUndefined()) {
            QJsonObject all;
            if (!r.object(dv, "profileDetails", &all))
                return r.result;
            for (auto it = all.constBegin(); it != all.constEnd(); ++it) {
                QJsonObject d;
                ProfileDetail detail;
                if (!r.object(it.value(), "profileDetails", &d) || !r.text(d, "id", &detail.id)
                    || !r.text(d, "description", &detail.description))
                    return r.result;
                if (p.reviewProfiles.contains(it.key()))
                    p.profileDetails.insert(it.key(), detail);
            }
        }
        const QJsonValue mv = o.value(QLatin1String("maxSessions"));
        if (!mv.isUndefined() && !mv.isNull()) {
            const double md = mv.toDouble(-1);
            if (!mv.isDouble() || md != std::floor(md) || md < 0 || md > limits::kMaxMembers) {
                r.fail(E::Invalid, QCoreApplication::translate("qtmux::hierarchy", "Die Höchstzahl an Sitzungen ist ungültig."));
                return r.result;
            }
            p.maxSessions = static_cast<int>(md);
        }
        if (!r.choice<ReleaseRule>(o, "release", {{"next-higher", ReleaseRule::NextHigher},
                                                  {"human-only", ReleaseRule::HumanOnly}},
                                   &p.release)
            || !r.valid(validSizes, p))
            return r.result;
        if (projIds.contains(p.id)) {
            r.fail(E::Invalid, QCoreApplication::translate("qtmux::hierarchy", "Das Projekt „%1“ steht doppelt im Aufbau.").arg(p.id));
            return r.result;
        }
        projIds.insert(p.id);
        // Übernahme einer Ablage vor QTMUX-187 und Schutz vor einer von Hand bearbeiteten.
        adoptProject(&p);
        h.m_projects.append(p);
    }

    // Zugehörigkeiten
    if (!r.array(root, "members", &arr, limits::kMaxMembers))
        return r.result;
    for (const QJsonValue &v : std::as_const(arr)) {
        QJsonObject o;
        Membership m;
        QString roleText;
        if (!r.object(v, "members", &o) || !r.text(o, "session", &m.sessionUid)
            || !r.choice<NodeKind>(o, "node", {{"project", NodeKind::Project},
                                               {"family", NodeKind::Family}}, &m.node.kind)
            || !r.text(o, "nodeId", &m.node.id) || !r.text(o, "role", &roleText)
            || !r.text(o, "reviewProfile", &m.reviewProfile))
            return r.result;
        cleaner.identity(&m.sessionUid);
        cleaner.identity(&m.node.id);
        if (!r.valid(membershipSizes, m)) return r.result;
        const auto role = roleText.isEmpty() ? std::optional<Role>(Role::None) : roleFromKey(roleText);
        if (!role) {
            r.fail(E::Invalid, QCoreApplication::translate("qtmux::hierarchy", "Die Rolle „%1“ ist unbekannt.").arg(roleText));
            return r.result;
        }
        m.role = *role;
        if (h.m_members.contains(m.sessionUid)) {
            // Genau EIN Knoten je Sitzung: Ein doppelter Eintrag ist ein Widerspruch, den die
            // Ablage nicht still auflöst. Das gilt auch, wenn erst eine ersetzte Kennung mit einer anderen
            // zusammenfällt.
            r.fail(E::Invalid, QCoreApplication::translate("qtmux::hierarchy", "Die Sitzung „%1“ steht doppelt im Aufbau.").arg(m.sessionUid));
            return r.result;
        }
        h.m_members.insert(m.sessionUid, m);
    }

    // Zuletzt die Zeichen in den Texten, über den ganzen Aufbau, damit kein Verweis an seinem Namen vorbeigeht.
    for (const Project &p : std::as_const(h.m_projects)) {
        for (const QString &name : p.reviewProfiles) cleaner.see(name);
        for (const Gate &g : p.gates) cleaner.see(g.profile);
    }
    for (const Membership &m : std::as_const(h.m_members)) cleaner.see(m.reviewProfile);
    cleaner.settle();
    for (Project &p : h.m_projects) cleaner.project(&p);
    for (Membership &m : h.m_members) cleaner.profile(&m.reviewProfile);
    r.result.cleaned = cleaner.texts.cleaned;

    h.m_bytes = -1;
    *out = h;
    return r.result;
}

}  // namespace qtmux::hierarchy
