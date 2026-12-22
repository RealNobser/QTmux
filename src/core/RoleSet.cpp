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
    return Template{QList<Slot>{
        Slot{Role::Coordinator, QStringLiteral("claude"), QStringLiteral("claude-opus-5-5"), {}},
        Slot{Role::Reviewer, QStringLiteral("claude"), QStringLiteral("claude-fable-5-2"), {}},
        Slot{Role::Tester, QStringLiteral("claude"), QStringLiteral("claude-opus-5-5"), {}},
    }};
}

bool isSafeExtraArgs(const QString &args)
{
    return args.size() <= limits::kMaxTextLength && onlyAllowed(args, QStringLiteral(" -_=./:,@+"));
}

QByteArray toJson(const Template &t)
{
    QJsonArray rows;
    for (const Slot &s : t.entries) {
        QJsonObject o{{"role", hierarchy::roleKey(s.role)}, {"agent", s.agentId}};
        if (!s.model.isEmpty()) o.insert("model", s.model);
        if (!s.extraArgs.isEmpty()) o.insert("extraArgs", s.extraArgs);
        rows.append(o);
    }
    return QJsonDocument(QJsonObject{{"format", "qtmux-roleset"},
                                     {"version", kTemplateFormatVersion},
                                     {"slots", rows}})
        .toJson(QJsonDocument::Compact);
}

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
        s.role = *role;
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
        t.entries << s;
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
    }
    return {};
}

QString issueText(const Issue &i)
{
    switch (i.kind) {
    case Problem::NoDirectory: return tr("Das Verzeichnis gibt es nicht.");
    case Problem::HomeOrRoot: return tr("Das Heimatverzeichnis und die Wurzel sind kein Projektverzeichnis.");
    case Problem::EmptyTemplate: return tr("Die Vorlage des Rollensatzes ist leer.");
    case Problem::LimitReached: return tr("Das Projekt erlaubt höchstens %1 Sitzungen.").arg(i.detail);
    case Problem::NothingToCreate: return tr("Es bleibt keine Sitzung zum Anlegen.");
    case Problem::CoordinatorExists:
        return i.detail.isEmpty() ? tr("Projekt hat schon einen Coordinator.")
                                  : tr("Projekt hat schon einen (#%1)").arg(i.detail);
    case Problem::AgentUnknown: return tr("QTmux kennt den Agenten „%1“ nicht.").arg(i.detail);
    case Problem::AgentNotInstalled: return tr("„%1“ ist auf diesem Rechner nicht aufrufbar.").arg(i.detail);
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
    const QJsonObject o{{"dir", dir}, {"unchecked", dirUnchecked}, {"exists", projectExists}, {"id", projectId}, {"name", name},
                        {"short", shortName}, {"family", familyName}, {"dirs", ds}, {"sessions", ss},
                        {"issues", is}};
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

Plan plan(const QString &dirIn, const Template &tpl, const Hierarchy &h, const Environment &envIn)
{
    Plan p;
    // J8: Kein Schritt des Plans fasst einen Netzpfad an, auch keinen, der als Verzeichnis eines
    // vorhandenen Projekts gespeichert ist.
    Environment env = envIn;
    const hierarchy::PathNormalizer disk = env.git.normalize ? env.git.normalize : hierarchy::lexicalNormalizer;
    const hierarchy::PathNormalizer norm = [disk](const QString &path) {
        return LinkDetector::isNetworkPath(path) ? networkPathText(path) : disk(path);
    };
    env.git.normalize = norm;
    p.dirUnchecked = LinkDetector::isNetworkPath(dirIn.trimmed());
    p.dir = p.dirUnchecked ? norm(dirIn.trimmed()) : dirIn.isEmpty() ? QString() : norm(dirIn);
    auto number = [&env](const QString &uid) { return env.sessionNumber ? env.sessionNumber(uid) : -1; };

    // Das Verzeichnis.
    const bool isDir = p.dirUnchecked || (!p.dir.isEmpty() && env.isDirectory && env.isDirectory(p.dir));
    if (!isDir) {
        p.issues << Issue{Problem::NoDirectory, -1, {}, true};
    } else {
        const QString home = env.git.homeDir.isEmpty() ? QString() : norm(env.git.homeDir);
        if ((!home.isEmpty() && p.dir == home) || QDir(p.dir).isRoot())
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
    QHash<int, int> perRole;            // Rolle → laufende Zahl für den Titel
    bool coordinatorPlanned = false;
    for (int i = 0; i < tpl.entries.size(); ++i) {
        const Slot &slot = tpl.entries.at(i);
        PlannedSession s;
        s.slot = i;
        s.role = slot.role;
        s.agentId = slot.agentId;
        s.model = slot.model;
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
        const AgentInfo *agent = AgentRegistry::byId(slot.agentId);
        if (!s.skipped && !agent) skip(Problem::AgentUnknown, slot.agentId);
        if (!s.skipped && agent && env.isInstalled && !env.isInstalled(agent->command))
            skip(Problem::AgentNotInstalled, agent->command);
        if (!s.skipped && !slot.model.isEmpty() && !AgentRegistry::isSafeModelName(slot.model))
            skip(Problem::BadModel);
        if (!s.skipped && !isSafeExtraArgs(slot.extraArgs)) skip(Problem::BadExtraArgs);

        if (agent) {
            QString line = agent->command;
            const QString modelArgs = AgentRegistry::modelArgsFor(agent->id, slot.model);
            if (!slot.model.isEmpty() && modelArgs.isEmpty() && !s.skipped)
                p.issues << Issue{Problem::ModelNotSettable, i, agent->displayName, false};
            if (!modelArgs.isEmpty()) line += QLatin1Char(' ') + modelArgs;
            const QString extra = slot.extraArgs.simplified();
            if (!extra.isEmpty() && isSafeExtraArgs(extra)) {
                // N2: Jedes Wort einzeln so, dass die Shell es nie deutet (`=x` in zsh, `@x`
                // in PowerShell).
                for (const QString &w : extra.split(QLatin1Char(' '), Qt::SkipEmptyParts))
                    line += QLatin1Char(' ') + AgentRegistry::shellWord(w);
            }
            s.baseLine = line;
            if (!s.skipped) {
                if (AgentRegistry::supportsStartId(line) && env.newRef) {
                    s.ref = env.newRef();
                    if (!AgentRegistry::isSafeSessionRef(s.ref)) s.ref.clear();
                }
                if (s.ref.isEmpty())
                    p.issues << Issue{Problem::NoStartId, i, agent->displayName, false};
                s.startLine = s.ref.isEmpty() ? line : AgentRegistry::startCommandWithId(line, s.ref);
            }
        }
        if (slot.role == Role::Coordinator && !s.skipped) coordinatorPlanned = true;

        const int nth = ++perRole[int(slot.role)];
        const QString roleText = rolebrief::roleName(slot.role);
        QString title = p.shortName.isEmpty() ? roleText : p.shortName + QLatin1Char(' ') + roleText;
        if (nth > 1) title += QStringLiteral(" %1").arg(nth);
        s.title = title;
        p.sessions << s;
    }

    // Höchstzahl: was schon am Projekt hängt plus was dazukäme.
    if (maxSessions > 0 && existingMembers + p.createCount() > maxSessions)
        p.issues << Issue{Problem::LimitReached, -1, QString::number(maxSessions), true};
    if (!tpl.entries.isEmpty() && p.createCount() == 0)
        p.issues << Issue{Problem::NothingToCreate, -1, {}, true};
    return p;
}

}  // namespace qtmux::roleset
