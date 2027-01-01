#include "RoleSet.h"

#include "AgentRegistry.h"
#include "LinkDetector.h"
#include "RoleBrief.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QStandardPaths>
#include <QUuid>

// Übersetzung: Kontext ausdrücklich „qtmux::roleset“ (wie in RoleBrief.cpp).

namespace qtmux::roleset {

using hierarchy::Membership;
using hierarchy::NodeKind;
using hierarchy::NodeRef;

namespace {

QString tr(const char *text)
{
    return QCoreApplication::translate("qtmux::roleset", text);
}

void setWhy(QString *why, const QString &text)
{
    if (why) *why = text;
}

bool onlyAllowed(const QString &s, const QString &extra)
{
    for (const QChar c : s) {
        const ushort u = c.unicode();
        const bool alnum = (u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z') || (u >= '0' && u <= '9');
        if (!alnum && !extra.contains(c)) return false;
    }
    return true;
}

}  // namespace

Template defaultTemplate()
{
    // ENTSCHIEDEN (Owner 2026-12-21, Auftrag Tranche 5): Coordinator Opus, Reviewer Fable,
    // Tester Opus, alle Claude Code. Die Namen sind die Modellkennungen, mit denen die Familie
    // ihre Worker startet; die einzige Stelle im Code mit Modellnamen.
    Template t;
    t.entries = QList<Slot>{
        Slot{Role::Coordinator, QStringLiteral("claude"), QStringLiteral("claude-opus-5-6"), {}},
        Slot{Role::Reviewer, QStringLiteral("claude"), QStringLiteral("claude-fable-5-2"), {}},
        Slot{Role::Tester, QStringLiteral("claude"), QStringLiteral("claude-opus-5-6"), {}},
    };
    t.family = Slot{Role::MetaCoordinator, QStringLiteral("claude"), QStringLiteral("claude-opus-5-6"), {}};
    return t;
}

bool isSafeExtraArgs(const QString &args)
{
    return args.size() <= limits::kMaxTextLength && onlyAllowed(args, QStringLiteral(" -_=./:,@+"));
}

QByteArray toJson(const Template &t)
{
    const auto row = [](const Slot &s) {
        QJsonObject o{{"role", hierarchy::roleKey(s.role)}, {"agent", s.agentId}};
        if (!s.model.isEmpty()) o.insert("model", s.model);
        if (!s.extraArgs.isEmpty()) o.insert("extraArgs", s.extraArgs);
        return o;
    };
    QJsonArray rows;
    for (const Slot &s : t.entries) rows.append(row(s));
    return QJsonDocument(QJsonObject{{"format", "qtmux-roleset"},
                                     {"version", kTemplateFormatVersion},
                                     {"slots", rows},
                                     {"family", row(t.family)}})
        .toJson(QJsonDocument::Compact);
}

namespace {
/// Agent, Modell und Zusatzoptionen einer Zeile; geprüft, bevor sie je in eine Startzeile kommen.
bool readSlot(const QJsonObject &o, Role role, Slot *out, QString *why)
{
    Slot s;
    s.role = role;
    s.agentId = o.value("agent").toString();
    s.model = o.value("model").toString();
    s.extraArgs = o.value("extraArgs").toString();
    if (s.agentId.isEmpty() || s.agentId.size() > limits::kMaxTextLength
        || !onlyAllowed(s.agentId, QStringLiteral("-_."))) {
        setWhy(why, tr("Eine Zeile der Vorlage nennt keinen gültigen Agenten."));
        return false;
    }
    if (!s.model.isEmpty() && !AgentRegistry::isSafeModelName(s.model)) {
        setWhy(why, tr("Das Modell „%1“ darf nicht in eine Startzeile.").arg(s.model.left(64)));
        return false;
    }
    if (!isSafeExtraArgs(s.extraArgs)) {
        setWhy(why, tr("Die Zusatzoptionen einer Zeile enthalten Zeichen, die QTmux nicht in "
                       "eine Startzeile schreibt."));
        return false;
    }
    *out = s;
    return true;
}
}  // namespace

bool fromJson(const QByteArray &json, Template *out, QString *why)
{
    if (json.size() > limits::kMaxJsonBytes) {
        setWhy(why, tr("Die Vorlage ist zu groß."));
        return false;
    }
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(json, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        setWhy(why, tr("Die Vorlage ist kein gültiges JSON."));
        return false;
    }
    const QJsonObject root = doc.object();
    if (root.value("format").toString() != QLatin1String("qtmux-roleset")) {
        setWhy(why, tr("Das ist keine Vorlage für einen Rollensatz."));
        return false;
    }
    if (root.value("version").toInt(-1) != kTemplateFormatVersion) {
        setWhy(why, tr("Die Fassung der Vorlage ist unbekannt."));
        return false;
    }
    const QJsonValue sv = root.value("slots");
    if (!sv.isArray()) {
        setWhy(why, tr("Die Vorlage hat keine Liste „slots“."));
        return false;
    }
    const QJsonArray arr = sv.toArray();
    if (arr.size() > limits::kMaxSlots) {
        setWhy(why, tr("Die Vorlage hat zu viele Zeilen (%1, erlaubt sind %2).")
                        .arg(arr.size()).arg(limits::kMaxSlots));
        return false;
    }
    Template t;
    for (const QJsonValue &v : arr) {
        const QJsonObject o = v.toObject();
        const auto role = hierarchy::roleFromKey(o.value("role").toString());
        if (!v.isObject() || !role) {
            setWhy(why, tr("Eine Zeile der Vorlage nennt keine bekannte Rolle."));
            return false;
        }
        if (*role == Role::None || !hierarchy::traits(*role).atProject) {
            setWhy(why, tr("Die Rolle „%1“ gehört nicht an ein Projekt.").arg(rolebrief::roleName(*role)));
            return false;
        }
        Slot s;
        if (!readSlot(o, *role, &s, why)) return false;
        t.entries << s;
    }
    t.family = defaultTemplate().family;
    if (const QJsonValue fv = root.value("family"); !fv.isUndefined()) {
        const QJsonObject o = fv.toObject();
        if (o.value("role").toString() != hierarchy::roleKey(Role::MetaCoordinator)) {
            setWhy(why, tr("Die Zeile für die Familie ist immer der Meta-Coordinator."));
            return false;
        }
        if (!readSlot(o, Role::MetaCoordinator, &t.family, why)) return false;
    }
    *out = t;
    return true;
}

// --- Plan -------------------------------------------------------------------------

Environment Environment::disk()
{
    Environment e;
    e.isDirectory = [](const QString &d) { return QFileInfo(d).isDir(); };
    e.isInstalled = [](const QString &cmd) { return !QStandardPaths::findExecutable(cmd).isEmpty(); };
    e.newRef = [] { return QUuid::createUuid().toString(QUuid::WithoutBraces); };
    e.git = proposal::GitSource::disk();
    return e;
}

QString problemKey(Problem p)
{
    switch (p) {
    case Problem::NoDirectory: return QStringLiteral("no-directory");
    case Problem::HomeOrRoot: return QStringLiteral("home-or-root");
    case Problem::EmptyTemplate: return QStringLiteral("empty-template");
    case Problem::LimitReached: return QStringLiteral("limit-reached");
    case Problem::NothingToCreate: return QStringLiteral("nothing-to-create");
    case Problem::CoordinatorExists: return QStringLiteral("coordinator-exists");
    case Problem::AgentUnknown: return QStringLiteral("agent-unknown");
    case Problem::AgentNotInstalled: return QStringLiteral("agent-not-installed");
    case Problem::BadModel: return QStringLiteral("bad-model");
    case Problem::BadExtraArgs: return QStringLiteral("bad-extra-args");
    case Problem::ModelNotSettable: return QStringLiteral("model-not-settable");
    case Problem::NoStartId: return QStringLiteral("no-start-id");
    case Problem::MetaCoordinatorExists: return QStringLiteral("meta-coordinator-exists");
    case Problem::NoFamily: return QStringLiteral("no-family");
    case Problem::ChooseDirectory: return QStringLiteral("choose-directory");
    }
    return {};
}

QString issueText(const Issue &i)
{
    switch (i.kind) {
    case Problem::NoDirectory: return tr("Das Verzeichnis gibt es nicht.");
    case Problem::MetaCoordinatorExists:
        return i.detail.isEmpty() ? tr("Die Familie hat schon einen Meta-Coordinator.")
                                  : tr("Die Familie hat schon einen (#%1)").arg(i.detail);
    case Problem::NoFamily: return tr("Diese Familie gibt es nicht.");
    case Problem::ChooseDirectory: return tr("Bitte ein Verzeichnis wählen.");
    case Problem::HomeOrRoot:
        if (!i.blocking)
            return tr("Sie haben das Heimatverzeichnis oder die Wurzel gewählt; der Meta-Coordinator arbeitet dann dort.");
        return tr("Das Heimatverzeichnis und die Wurzel sind kein Projektverzeichnis.");
    case Problem::EmptyTemplate: return tr("Die Vorlage des Rollensatzes ist leer.");
    case Problem::LimitReached: return tr("Das Projekt erlaubt höchstens %1 Sitzungen.").arg(i.detail);
    case Problem::NothingToCreate: return tr("Es bleibt keine Sitzung zum Anlegen.");
    case Problem::CoordinatorExists:
        return i.detail.isEmpty() ? tr("Projekt hat schon einen Coordinator.")
                                  : tr("Projekt hat schon einen (#%1)").arg(i.detail);
    case Problem::AgentUnknown: return tr("QTmux kennt den Agenten „%1“ nicht.").arg(i.detail);
    case Problem::AgentNotInstalled:
        return tr("QTmux findet „%1“ nicht selbst. Die Sitzung startet trotzdem; findet Ihre Shell es auch nicht, "
                  "steht das im Terminal.").arg(i.detail);
    case Problem::BadModel: return tr("Das Modell darf nicht in eine Startzeile.");
    case Problem::BadExtraArgs: return tr("Die Zusatzoptionen dürfen nicht in eine Startzeile.");
    case Problem::ModelNotSettable:
        return tr("%1 nimmt keine Modellangabe; er startet mit seinem eigenen Modell.").arg(i.detail);
    case Problem::NoStartId:
        return tr("%1 nimmt keine vorgegebene Kennung; nach einem Neustart kommt das Gespräch nicht "
                  "exakt zurück.").arg(i.detail);
    }
    return {};
}

QString originText(const PlannedOrigin &o, const QString &label)
{
    using O = PlannedOrigin::Outcome;
    // `arg` mit beiden zugleich: Ein Titel darf „%2“ enthalten.
    switch (o.outcome) {
    case O::None: break;
    case O::Joins: return tr("%1 kommt ohne Rolle in das Projekt. Der Coordinator darf die Sitzung dann lesen, bedienen und schließen.").arg(label);
    case O::Gone: return tr("Die Sitzung, von der Sie ausgegangen sind, gibt es nicht mehr.");
    case O::HasPlace:
        return (o.place.kind == NodeKind::Family ? tr("%1 gehört schon zur Familie „%2“ und bleibt dort.")
                                                 : tr("%1 gehört schon zum Projekt „%2“ und bleibt dort.")).arg(label, o.detail);
    case O::NoDirectory: return tr("%1 kommt nicht mit: Das Arbeitsverzeichnis der Sitzung ist nicht bekannt.").arg(label);
    case O::OtherDirectory: return tr("%1 kommt nicht mit: Die Sitzung arbeitet in keinem Verzeichnis dieses Projekts.").arg(label);
    case O::LimitReached: return tr("%1 kommt nicht mit: Das Projekt erlaubt höchstens %2 Sitzungen.").arg(label, o.detail);
    }
    return {};
}

bool Plan::executable() const
{
    for (const Issue &i : issues)
        if (i.blocking) return false;
    return createCount() > 0;
}

int Plan::createCount() const
{
    int n = 0;
    for (const PlannedSession &s : sessions)
        if (!s.skipped) ++n;
    return n;
}

QByteArray Plan::fingerprint() const
{
    QJsonArray ss;
    for (const PlannedSession &s : sessions)
        ss.append(QJsonObject{{"slot", s.slot}, {"role", hierarchy::roleKey(s.role)}, {"agent", s.agentId},
                              {"model", s.model}, {"title", s.title}, {"line", s.baseLine},
                              {"withRef", !s.ref.isEmpty()}, {"skipped", s.skipped}});
    QJsonArray is;
    for (const Issue &i : issues)
        is.append(QJsonObject{{"kind", problemKey(i.kind)}, {"slot", i.slot}, {"detail", i.detail},
                              {"blocking", i.blocking}});
    QJsonArray ds;
    for (const auto &d : dirs)
        ds.append(QJsonObject{{"path", d.path}, {"worktree", d.kind == hierarchy::DirKind::Worktree}});
    QJsonObject o{{"dir", dir}, {"unchecked", dirUnchecked}, {"exists", projectExists}, {"id", projectId}, {"name", name},
                        {"short", shortName}, {"family", familyName}, {"dirs", ds}, {"sessions", ss},
                        {"issues", is}};
    if (!familyId.isEmpty()) o.insert("familyId", familyId);
    if (!origin.uid.isEmpty())
        o.insert("origin", QJsonObject{{"uid", origin.uid}, {"outcome", int(origin.outcome)}, {"place", origin.place.id}});
    return QCryptographicHash::hash(QJsonDocument(o).toJson(QJsonDocument::Compact),
                                    QCryptographicHash::Sha256)
        .toHex()
        .left(32);
}

QString uncheckedDirText() { return tr("Netzpfad, wird erst beim Anlegen geprüft."); }

namespace {
/// Ein Netzpfad als reiner Text vereinheitlicht: Schrägstriche, Punkt-Segmente, führendes `//` bleibt.
QString networkPathText(const QString &path)
{
    QString s = path;
    s.replace(QLatin1Char('\\'), QLatin1Char('/'));
    if (s.startsWith(QLatin1String("/??/"))) return s;
    s = QDir::cleanPath(s);
    return s.startsWith(QLatin1String("//")) ? s : QLatin1Char('/') + s;
}
}  // namespace

namespace {
/// Startzeile und Kennung einer Zeile, oder der Grund, warum sie nicht angelegt wird. Eine schon
/// übersprungene bleibt es.
void fillStart(Plan &p, const Slot &slot, const Environment &env, PlannedSession *s)
{
    const auto skip = [&](Problem kind, const QString &detail = {}) {
        s->skipped = true;
        p.issues << Issue{kind, s->slot, detail, false};
    };
    const AgentInfo *agent = AgentRegistry::byId(slot.agentId);
    if (!s->skipped && !agent) skip(Problem::AgentUnknown, slot.agentId);
    if (!s->skipped && !slot.model.isEmpty() && !AgentRegistry::isSafeModelName(slot.model))
        skip(Problem::BadModel);
    if (!s->skipped && !isSafeExtraArgs(slot.extraArgs)) skip(Problem::BadExtraArgs);

    if (agent) {
        QString line = agent->command;
        const QString modelArgs = AgentRegistry::modelArgsFor(agent->id, slot.model);
        if (!slot.model.isEmpty() && modelArgs.isEmpty() && !s->skipped)
            p.issues << Issue{Problem::ModelNotSettable, s->slot, agent->displayName, false};
        if (!modelArgs.isEmpty()) line += QLatin1Char(' ') + modelArgs;
        const QString extra = slot.extraArgs.simplified();
        if (!extra.isEmpty() && isSafeExtraArgs(extra)) {
            // N2: Jedes Wort einzeln so, dass die Shell es nie deutet (`=x` in zsh, `@x`
            // in PowerShell).
            for (const QString &w : extra.split(QLatin1Char(' '), Qt::SkipEmptyParts))
                line += QLatin1Char(' ') + AgentRegistry::shellWord(w);
        }
        s->baseLine = line;
        if (!s->skipped) {
            // Kein Grund zum Überspringen: Gestartet wird in der Shell der Sitzung, und deren PATH kennt QTmux
            // nicht. Aus Dock oder Finder gestartet hat die App nur den knappen von macOS, ohne ~/.local/bin.
            if (env.isInstalled && !env.isInstalled(agent->command))
                p.issues << Issue{Problem::AgentNotInstalled, s->slot, agent->command, false};
            if (AgentRegistry::supportsStartId(line) && env.newRef) {
                s->ref = env.newRef();
                if (!AgentRegistry::isSafeSessionRef(s->ref)) s->ref.clear();
            }
            if (s->ref.isEmpty())
                p.issues << Issue{Problem::NoStartId, s->slot, agent->displayName, false};
            s->startLine = s->ref.isEmpty() ? line : AgentRegistry::startCommandWithId(line, s->ref);
        }
    }
}

/// Netzpfade werden nur als Text vereinheitlicht (J8), alles andere wie in der Umgebung.
hierarchy::PathNormalizer planNormalizer(const Environment &env)
{
    const hierarchy::PathNormalizer disk = env.git.normalize ? env.git.normalize : hierarchy::lexicalNormalizer;
    return [disk](const QString &path) { return LinkDetector::isNetworkPath(path) ? networkPathText(path) : disk(path); };
}

bool homeOrRoot(const QString &dir, const Environment &env, const hierarchy::PathNormalizer &norm)
{
    const QString home = env.git.homeDir.isEmpty() ? QString() : norm(env.git.homeDir);
    return (!home.isEmpty() && dir == home) || QDir(dir).isRoot();
}
}  // namespace

/// Gehört die Ausgangssitzung danach zum Projekt? `members` sind die Sitzungen, die es mit dem Satz hätte.
static PlannedOrigin planOrigin(const Origin &origin, const Plan &p, const Hierarchy &h, int members, int maxSessions,
                                const hierarchy::PathNormalizer &norm)
{
    using O = PlannedOrigin::Outcome;
    PlannedOrigin out;
    out.uid = origin.uid;
    if (origin.uid.isEmpty()) return out;
    if (!origin.exists) { out.outcome = O::Gone; return out; }
    if (const auto m = h.membershipOf(origin.uid)) {
        out.outcome = O::HasPlace;
        out.place = m->node;
        if (const hierarchy::Project *pr = m->node.kind == NodeKind::Project ? h.project(m->node.id) : nullptr) out.detail = pr->name;
        if (const hierarchy::Family *f = m->node.kind == NodeKind::Family ? h.family(m->node.id) : nullptr) out.detail = f->name;
        return out;
    }
    if (origin.workingDir.isEmpty()) { out.outcome = O::NoDirectory; return out; }
    // Dieselbe Regel, nach der QTmux sonst ein Verzeichnis einem Projekt zuordnet (Ordnergrenzen, Worktrees, das
    // nächstliegende Projekt gewinnt); ein neues steht dafür schon im Aufbau.
    QString target = p.projectId;
    Hierarchy with = h;
    if (!p.projectExists) {
        hierarchy::Project fresh;
        fresh.id = target = Hierarchy::newId();
        fresh.name = QStringLiteral("neu");
        fresh.dirs = p.dirs;
        if (!with.upsertProject(fresh)) { out.outcome = O::OtherDirectory; return out; }
    }
    if (target.isEmpty() || with.projectForDirectory(origin.workingDir, norm) != target) {
        out.outcome = O::OtherDirectory;
        return out;
    }
    if (maxSessions > 0 && members + 1 > maxSessions) {
        out.outcome = O::LimitReached;      // der Satz geht vor
        out.detail = QString::number(maxSessions);
        return out;
    }
    out.outcome = O::Joins;
    return out;
}

Plan plan(const QString &dirIn, const Template &tpl, const Hierarchy &h, const Environment &envIn, const Origin &origin)
{
    Plan p;
    // J8: Kein Schritt des Plans fasst einen Netzpfad an, auch keinen, der als Verzeichnis eines
    // vorhandenen Projekts gespeichert ist.
    Environment env = envIn;
    const hierarchy::PathNormalizer norm = planNormalizer(envIn);
    env.git.normalize = norm;
    p.dirUnchecked = LinkDetector::isNetworkPath(dirIn.trimmed());
    p.dir = p.dirUnchecked ? norm(dirIn.trimmed()) : dirIn.isEmpty() ? QString() : norm(dirIn);
    auto number = [&env](const QString &uid) { return env.sessionNumber ? env.sessionNumber(uid) : -1; };

    // Das Verzeichnis.
    const bool isDir = p.dirUnchecked || (!p.dir.isEmpty() && env.isDirectory && env.isDirectory(p.dir));
    if (!isDir) {
        p.issues << Issue{Problem::NoDirectory, -1, {}, true};
    } else {
        if (homeOrRoot(p.dir, env, norm))
            p.issues << Issue{Problem::HomeOrRoot, -1, {}, true};
    }
    if (tpl.entries.isEmpty()) p.issues << Issue{Problem::EmptyTemplate, -1, {}, true};

    // Das Projekt: ein vorhandenes, in dessen Verzeichnis der Pfad liegt; sonst ein neues, aus
    // der Git-Wurzel vorgeschlagen; sonst (kein Repository) das Verzeichnis selbst.
    QStringList existingCoordinators;
    int existingMembers = 0;
    int maxSessions = 0;
    if (isDir) {
        const QString pid = h.projectForDirectory(p.dir, norm);
        if (const hierarchy::Project *pr = pid.isEmpty() ? nullptr : h.project(pid)) {
            p.projectExists = true;
            p.projectId = pr->id;
            p.name = pr->name;
            p.shortName = pr->shortName;
            if (const hierarchy::Family *f = h.family(pr->familyId)) p.familyName = f->name;
            maxSessions = pr->maxSessions;
            const QStringList members = h.sessionsOf(NodeRef{NodeKind::Project, pr->id});
            existingMembers = int(members.size());
            for (const QString &uid : members)
                if (const auto m = h.membershipOf(uid); m && m->role == Role::Coordinator)
                    existingCoordinators << uid;
        } else {
            const QList<proposal::Proposal> props =
                p.dirUnchecked ? QList<proposal::Proposal>{}
                               : proposal::fromGitRoots({proposal::SessionInfo{QStringLiteral("rollensatz-plan"), p.dir, {}}},
                                                        h, {}, env.git);
            QStringList taken;
            for (const hierarchy::Project &pr : h.projects()) taken << pr.shortName;
            if (!props.isEmpty()) {
                p.name = props.first().name;
                p.shortName = props.first().shortName;
                for (const proposal::ProposedDir &d : props.first().dirs) p.dirs << hierarchy::ProjectDir{d.path, d.kind};
            } else {
                // ANNAHME (Bericht, Frage an den Owner): Ein Verzeichnis ohne Repository wird
                // als ein Projekt mit diesem einen Verzeichnis vorgeschlagen (Art „Git-Wurzel“,
                // das Modell kennt keine dritte).
                p.name = QFileInfo(p.dir).fileName();
                p.shortName = proposal::suggestShortName(p.name, taken);
                p.dirs << hierarchy::ProjectDir{p.dir, hierarchy::DirKind::GitRoot};
            }
        }
    }

    // Die Zeilen.
    bool coordinatorPlanned = false;
    for (int i = 0; i < tpl.entries.size(); ++i) {
        const Slot &slot = tpl.entries.at(i);
        PlannedSession s;
        s.slot = i;
        s.role = slot.role;
        s.agentId = slot.agentId;
        s.model = slot.model;
        s.extraArgs = slot.extraArgs.simplified();
        auto skip = [&](Problem kind, const QString &detail = {}) {
            s.skipped = true;
            p.issues << Issue{kind, i, detail, false};
        };

        if (slot.role == Role::Coordinator) {
            if (!existingCoordinators.isEmpty()) {
                const int n = number(existingCoordinators.first());
                skip(Problem::CoordinatorExists, n > 0 ? QString::number(n) : QString());
            } else if (coordinatorPlanned) {
                skip(Problem::CoordinatorExists);
            }
        }
        fillStart(p, slot, env, &s);
        if (slot.role == Role::Coordinator && !s.skipped) coordinatorPlanned = true;

        p.sessions << s;
    }
    nameSessions(&p, env);

    // Höchstzahl: was schon am Projekt hängt plus was dazukäme.
    if (maxSessions > 0 && existingMembers + p.createCount() > maxSessions)
        p.issues << Issue{Problem::LimitReached, -1, QString::number(maxSessions), true};
    if (!tpl.entries.isEmpty() && p.createCount() == 0)
        p.issues << Issue{Problem::NothingToCreate, -1, {}, true};
    p.origin = planOrigin(origin, p, h, existingMembers + p.createCount(), maxSessions, norm);
    return p;
}

void nameSessions(Plan *p, const Environment &env)
{
    QSet<QString> taken;
    if (env.windowNames)
        for (const QString &n : env.windowNames()) taken.insert(n.trimmed().toCaseFolded());
    const QString lead = p->familyId.isEmpty() ? p->shortName : rolebrief::cleanName(p->familyName);
    for (PlannedSession &s : p->sessions) {
        const QString role = rolebrief::roleName(s.role);
        const QString base = lead.isEmpty() ? role : lead + QLatin1Char(' ') + role;
        s.title = base;
        for (int n = 2; taken.contains(s.title.toCaseFolded()); ++n) s.title = QStringLiteral("%1 %2").arg(base).arg(n);
        if (!s.skipped) taken.insert(s.title.toCaseFolded());
    }
}

QString familyDirectory(const Hierarchy &h, const QString &familyId, const Environment &env)
{
#if defined(Q_OS_WIN)
    constexpr Qt::CaseSensitivity kPathCase = Qt::CaseInsensitive;   // wie `hierarchy::pathIsInside`
#else
    constexpr Qt::CaseSensitivity kPathCase = Qt::CaseSensitive;
#endif
    const hierarchy::PathNormalizer norm = planNormalizer(env);
    QStringList common;
    bool first = true, network = false;
    for (const hierarchy::Project &p : h.projects()) {
        if (p.familyId != familyId || familyId.isEmpty()) continue;
        QStringList dirs, trees;
        for (const hierarchy::ProjectDir &d : p.dirs)
            (d.kind == hierarchy::DirKind::Worktree ? trees : dirs) << norm(d.path);
        for (const QString &d : std::as_const(dirs.isEmpty() ? trees : dirs)) {
            QStringList parts = d.split(QLatin1Char('/'));
            parts.removeLast();   // das Elternverzeichnis, auch bei nur einem Projekt
            network |= LinkDetector::isNetworkPath(d);
            if (first) {
                common = parts;
                first = false;
                continue;
            }
            qsizetype n = 0;
            while (n < common.size() && n < parts.size()
                   && common.at(n).compare(parts.at(n), kPathCase) == 0)
                ++n;
            common = common.first(n);
        }
    }
    if (first) return {};
    // „C:“ allein ist unter Windows die Wurzel des Laufwerks; ein Netzpfad braucht Rechner und Freigabe.
    QString dir = common.join(QLatin1Char('/'));
    if (dir.isEmpty() || (dir.size() == 2 && dir.at(1) == QLatin1Char(':')) || (network && common.size() < 4)) return {};
    // Auch nichts oberhalb des Heimatverzeichnisses: Dort liegen die Ordner anderer Benutzer.
    const QString home = env.git.homeDir.isEmpty() ? QString() : norm(env.git.homeDir);
    return homeOrRoot(dir, env, norm) || (!home.isEmpty() && hierarchy::pathIsInside(home, dir)) ? QString() : dir;
}

Plan planFamily(const QString &familyId, const QString &dirIn, const Template &tpl, const Hierarchy &h,
                const Environment &envIn)
{
    Plan p;
    p.familyId = familyId;
    Environment env = envIn;
    const hierarchy::PathNormalizer norm = planNormalizer(envIn);
    env.git.normalize = norm;
    const hierarchy::Family *f = h.family(familyId);
    if (!f) {
        p.issues << Issue{Problem::NoFamily, -1, {}, true};
        return p;
    }
    p.name = p.familyName = f->name;
    const QString typed = dirIn.trimmed();
    p.dir = typed.isEmpty() ? familyDirectory(h, familyId, env) : norm(typed);
    p.dirUnchecked = LinkDetector::isNetworkPath(p.dir);
    if (p.dir.isEmpty()) p.issues << Issue{Problem::ChooseDirectory, -1, {}, true};
    else if (!p.dirUnchecked && !(env.isDirectory && env.isDirectory(p.dir))) p.issues << Issue{Problem::NoDirectory, -1, {}, true};
    else if (homeOrRoot(p.dir, env, norm)) p.issues << Issue{Problem::HomeOrRoot, -1, {}, false};

    PlannedSession s;
    s.slot = 0;
    s.role = Role::MetaCoordinator;
    s.agentId = tpl.family.agentId;
    s.model = tpl.family.model;
    s.extraArgs = tpl.family.extraArgs.simplified();
    for (const QString &uid : h.sessionsOf(NodeRef{NodeKind::Family, familyId})) {
        if (const auto m = h.membershipOf(uid); s.skipped || !m || m->role != Role::MetaCoordinator) continue;
        const int n = env.sessionNumber ? env.sessionNumber(uid) : -1;
        s.skipped = true;
        p.issues << Issue{Problem::MetaCoordinatorExists, 0, n > 0 ? QString::number(n) : QString(), false};
    }
    fillStart(p, tpl.family, env, &s);
    p.sessions << s;
    nameSessions(&p, env);
    if (s.skipped) p.issues << Issue{Problem::NothingToCreate, -1, {}, true};
    return p;
}

}  // namespace qtmux::roleset
