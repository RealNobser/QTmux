#include "ProjectSettingsSetup.h"

#include "FamilyRules.h"
#include "HierarchyStore.h"
#include "RoleBrief.h"
#include "TaskBookStore.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QStringList>
#include <QVariantList>

#include <algorithm>
#include <cmath>
#include <optional>

namespace qtmux {

using hierarchy::Gate;
using hierarchy::GateKind;
using hierarchy::Hierarchy;
using hierarchy::NodeKind;
using hierarchy::Project;
using hierarchy::ReleaseRule;
using hierarchy::Role;

namespace {

QVariantMap failed(const QString &why) { return {{"ok", false}, {"error", why}}; }

QString kindKey(GateKind k) { return k == GateKind::Test ? QStringLiteral("test") : QStringLiteral("review"); }
QString releaseKey(ReleaseRule r) { return r == ReleaseRule::NextHigher ? QStringLiteral("next-higher") : QStringLiteral("human-only"); }

/// Ein Name aus einer von Hand bearbeiteten Datei, für einen Text aus mehreren Zeilen.
QString shown(const QString &name) { return rolebrief::cleanName(name); }

QString gateLabel(const Gate &g)
{
    return shown(g.name.isEmpty() ? hierarchy::defaultGateName(g) : g.name);
}

/// Sitzungen am Projekt und an dessen Familie mit dieser Rolle; `profile` nur bei Reviewern.
int count(const Hierarchy &h, const Project &p, Role role, const std::optional<QString> &profile = std::nullopt)
{
    const auto &all = h.memberships();
    return int(std::count_if(all.cbegin(), all.cend(), [&](const hierarchy::Membership &m) {
        const bool here = m.node.kind == NodeKind::Project ? m.node.id == p.id
                                                           : !p.familyId.isEmpty() && m.node.id == p.familyId;
        return here && m.role == role && (!profile || m.reviewProfile == *profile);
    }));
}

/// Liest eine Änderung aus QML. Nichts wird still übergangen: Ein Tippfehler im Feld hieße sonst
/// „gespeichert“, ohne dass sich etwas geändert hat.
bool parse(const QVariantMap &in, familyrules::SettingsChange *out)
{
    for (auto it = in.cbegin(); it != in.cend(); ++it) {
        const QString &key = it.key();
        const QVariant &v = it.value();
        if (key == QLatin1String("gates")) {
            if (!v.canConvert<QVariantList>()) return false;
            QList<Gate> gates;
            for (const QVariant &x : v.toList()) {
                const QVariantMap g = x.toMap();
                const QString kind = g.value(QStringLiteral("kind")).toString();
                if (kind != QLatin1String("test") && kind != QLatin1String("review")) return false;
                gates << Gate{kind == QLatin1String("test") ? GateKind::Test : GateKind::Review,
                              g.value(QStringLiteral("profile")).toString()};
            }
            out->gates = gates;
        } else if (key == QLatin1String("profiles")) {
            if (!v.canConvert<QVariantList>()) return false;
            QStringList names;
            for (const QVariant &x : v.toList()) {
                if (x.typeId() != QMetaType::QString) return false;
                names << x.toString();
            }
            out->profiles = names;
        } else if (key == QLatin1String("maxSessions")) {
            bool ok = false;
            const double d = v.toDouble(&ok);
            if (!ok || v.typeId() == QMetaType::QString || d != std::floor(d) || std::abs(d) > 1e9) return false;
            out->maxSessions = int(d);
        } else if (key == QLatin1String("release")) {
            const QString r = v.toString();
            if (r == QLatin1String("next-higher")) out->release = ReleaseRule::NextHigher;
            else if (r == QLatin1String("human-only")) out->release = ReleaseRule::HumanOnly;
            else return false;
        } else {
            return false;
        }
    }
    return true;
}

/// „<Satz>: <Zahl> (A-1 „x“, A-2 „y“ und 3 weitere)“; nichts bei einer leeren Liste.
void line(QStringList *lines, const QString &sentence, const QStringList &tasks);
void line(QStringList *lines, const QString &sentence, const QList<familyrules::TaskName> &tasks)
{
    QStringList names;
    for (const familyrules::TaskName &t : tasks) names << t.text();
    line(lines, sentence, names);
}
void line(QStringList *lines, const QString &sentence, const QStringList &tasks)
{
    constexpr qsizetype kNamed = 8;
    if (tasks.isEmpty()) return;
    QStringList names;
    for (const QString &t : tasks.first(std::min(kNamed, tasks.size()))) names << shown(t);
    QString all = names.join(QStringLiteral(", "));
    if (tasks.size() > kNamed) all = ProjectSettingsSetup::tr("%1 und %2 weitere").arg(all, QString::number(tasks.size() - kNamed));
    *lines << QStringLiteral("%1 %2 (%3)").arg(sentence, QString::number(tasks.size()), all);
}

}  // namespace

ProjectSettingsSetup::ProjectSettingsSetup(QObject *parent) : QObject(parent) {}

HierarchyStore *ProjectSettingsSetup::store() const { return m_storeForTest ? m_storeForTest : HierarchyStore::instance(); }
TaskBookStore *ProjectSettingsSetup::book() const { return m_bookForTest ? m_bookForTest : TaskBookStore::instance(); }

QVariantMap ProjectSettingsSetup::settings(const QString &projectId) const
{
    const HierarchyStore *st = store();
    if (!st) return failed(tr("Der Aufbau ist nicht verfügbar."));
    const Hierarchy &h = st->hierarchy();
    const Project *p = h.project(projectId);
    if (!p) return failed(tr("Dieses Projekt gibt es nicht."));

    QVariantList gates;
    for (const Gate &g : p->gates)
        gates << QVariantMap{{"key", hierarchy::gateKey(g)}, {"kind", kindKey(g.kind)}, {"profile", g.profile},
                             {"label", gateLabel(g)},
                             {"judges", int(familyrules::gateStaff(h, projectId, g).size())}};
    QVariantList profiles;
    for (const QString &name : p->reviewProfiles)
        profiles << QVariantMap{{"name", name}, {"reviewers", count(h, *p, Role::Reviewer, name)},
                                {"usedByGate", std::any_of(p->gates.cbegin(), p->gates.cend(), [&name](const Gate &g) {
                                     return g.kind == GateKind::Review && g.profile == name;
                                 })}};
    QStringList findings;
    const hierarchy::NodeRef node{NodeKind::Project, projectId};
    for (const hierarchy::Finding &f : h.check(hierarchy::lexicalNormalizer)) {   // Verzeichnisse stehen hier nicht
        if (f.node != node) continue;
        using FK = hierarchy::Finding::Kind;
        if (f.kind == FK::DuplicateGate) {
            findings << tr("Zwei Prüfschritte heißen „%1“.").arg(shown(f.detail));
        } else if (f.kind == FK::UnknownGateProfile) {
            findings << tr("Ein Prüfschritt verlangt das Prüfprofil „%1“, das nicht in der Liste steht.").arg(shown(f.detail));
        } else if (f.kind == FK::UnknownReviewProfile) {
            findings << tr("Ein Prüfer trägt das Prüfprofil „%1“, das nicht in der Liste steht.").arg(shown(f.detail));
        } else if (f.kind == FK::TooManySessions) {
            findings << tr("Das Projekt hat mehr Sitzungen als erlaubt: %1 von höchstens %2.").arg(f.sessionUids.size()).arg(p->maxSessions);
        }
    }
    findings.removeDuplicates();

    QVariantMap suggestion;
    if (p->gates.isEmpty()) {
        const int testers = count(h, *p, Role::Tester), reviewers = count(h, *p, Role::Reviewer);
        const QString hint = !testers && !reviewers ? tr("Es gibt noch keinen Tester und keinen Reviewer; bis dahin warten Aufträge an beiden Prüfschritten.")
                             : !testers             ? tr("Es gibt noch keinen Tester; bis dahin warten Aufträge am Prüfschritt „Test“.")
                             : !reviewers           ? tr("Es gibt noch keinen Reviewer; bis dahin warten Aufträge am Prüfschritt „Review“.")
                                                    : QString();
        const QVariantList chain{QVariantMap{{"kind", "test"}, {"profile", QString()}},
                                 QVariantMap{{"kind", "review"}, {"profile", QString()}}};
        suggestion = {{"label", tr("Test und Review")}, {"change", QVariantMap{{"gates", chain}}},
                      {"testers", testers}, {"reviewers", reviewers}, {"staffed", testers && reviewers}, {"hint", hint}};
    }
    return QVariantMap{{"ok", true}, {"error", QString()}, {"project", shown(p->name)}, {"gates", gates},
                       {"profiles", profiles}, {"maxSessions", p->maxSessions}, {"sessions", int(h.sessionsOf(node).size())},
                       {"release", releaseKey(p->release)}, {"findings", findings}, {"suggestion", suggestion}};
}

QVariantMap ProjectSettingsSetup::planChange(const QString &projectId, const QVariantMap &change) const
{
    const HierarchyStore *st = store();
    if (!st) return failed(tr("Der Aufbau ist nicht verfügbar."));
    familyrules::SettingsChange c;
    if (!parse(change, &c)) return failed(tr("Diese Änderung versteht QTmux nicht."));
    const Hierarchy &now = st->hierarchy();
    Hierarchy after = now;
    QString why;
    if (!familyrules::changeSettings(&after, projectId, c, &why)) return failed(why);
    const Project was = *now.project(projectId), will = *after.project(projectId);
    if (was == will) return failed(tr("Es hat sich nichts geändert."));
    static const taskbook::Book kEmpty;
    const TaskBookStore *ts = book();
    // Nimmt das Buch gerade nichts an, käme die Neubeurteilung erst später, und die Zahlen, die der
    // Mensch bestätigt, stimmten dann nicht mehr. Höchstzahl und Profile berühren es nicht.
    if (ts && !ts->acceptsChanges() && (was.gates != will.gates || was.release != will.release))
        return failed(ts->problem());
    const familyrules::SettingsImpact i = familyrules::settingsImpact(
        now, after, projectId, ts ? ts->book() : kEmpty, QDateTime::currentMSecsSinceEpoch());

    QStringList lines{tr("Das Projekt „%1“ bekommt andere Einstellungen.").arg(shown(will.name))};
    if (i.chainEmptied) lines << tr("Die Prüfkette ist danach leer: Aufträge sind dann mit der Fertigmeldung freigegeben.");
    if (i.agentsRelease) lines << tr("Die Auslieferung gibt danach die nächsthöhere Stelle frei, also auch ein Agent.");
    else if (was.release != will.release) lines << tr("Die Auslieferung geben danach nur noch Sie frei.");
    line(&lines, tr("Gehen zurück zur Prüfung:"), i.backToReview);
    line(&lines, tr("Gehen in die Nachbesserung, weil eine frühere Beanstandung wieder gilt:"), i.backToRework);
    line(&lines, tr("Sind sofort freigegeben:"), i.approvedNow);
    line(&lines, tr("Verlieren eine Beanstandung, ohne dass nachgebessert wurde:"), i.flagsDropped);
    line(&lines, tr("Haben Urteile oder Ausnahmen, die nicht mehr zählen:"), i.verdictsUnused);
    line(&lines, tr("Haben eine erbetene Ausnahme, die sich damit erledigt:"), i.requestsDropped);
    line(&lines, tr("Warten an einem Prüfschritt, für den es keinen Prüfer gibt:"), i.gatesUnstaffed);
    line(&lines, tr("Über die Auslieferung entscheidet jemand anderes:"), i.releaseChanged);
    if (i.affected.isEmpty()) lines << tr("Offene Aufträge sind nicht betroffen.");
    if (was.gates != will.gates)
        for (const Gate &g : will.gates)
            if (familyrules::gateStaff(after, projectId, g).isEmpty())
                lines << tr("Für den Prüfschritt „%1“ gibt es noch keinen Prüfer.").arg(gateLabel(g));
    for (const QString &name : was.reviewProfiles)
        if (const int n = will.reviewProfiles.contains(name) ? 0 : count(after, will, Role::Reviewer, name))
            lines << tr("Das Prüfprofil „%1“ fällt weg, Reviewer tragen es noch: %2.").arg(shown(name), QString::number(n));
    if (const int n = int(now.sessionsOf({NodeKind::Project, projectId}).size());
        was.maxSessions != will.maxSessions && will.maxSessions > 0 && n > will.maxSessions)
        lines << tr("Das Projekt hat schon %1 Sitzungen. Geschlossen wird keine, neue legt der Coordinator nicht an.").arg(n);

    // Der Abdruck deckt den Text, die Änderung, die betroffenen Aufträge samt Zustand und den Stand
    // des Aufbaus: Eine alte Bestätigung gilt nie für einen anderen Stand.
    const QString text = lines.join(QLatin1Char('\n'));
    QStringList print{projectId, text, i.affected.join(QLatin1Char(',')), QString::number(st->revision()),
                      QString::number(will.maxSessions), releaseKey(will.release)};
    for (const Gate &g : will.gates) print << hierarchy::legacyGateKey(g) << g.name;   // die Kennung eines neuen ist jedes Mal eine andere
    print << QStringLiteral("profiles") << will.reviewProfiles;
    return QVariantMap{{"ok", true}, {"error", QString()}, {"project", shown(will.name)},
                       {"backToReview", int(i.backToReview.size())}, {"backToRework", int(i.backToRework.size())},
                       {"approvedNow", int(i.approvedNow.size())}, {"flagsDropped", int(i.flagsDropped.size())},
                       {"verdictsUnused", int(i.verdictsUnused.size())},
                       {"requestsDropped", int(i.requestsDropped.size())}, {"gatesUnstaffed", int(i.gatesUnstaffed.size())},
                       {"releaseChanged", int(i.releaseChanged.size())}, {"needsConfirm", i.any()}, {"severe", i.severe()},
                       {"text", text},
                       {"confirm", QString::fromLatin1(QCryptographicHash::hash(print.join(QChar(0x1f)).toUtf8(),
                                                                                QCryptographicHash::Sha256).toHex().left(32))}};
}

QVariantMap ProjectSettingsSetup::applyChange(const QString &projectId, const QVariantMap &change, const QString &confirm,
                                              bool acknowledged)
{
    const QVariantMap plan = planChange(projectId, change);
    if (!plan.value("ok").toBool()) return failed(plan.value("error").toString());
    if (confirm.isEmpty() || plan.value("confirm").toString() != confirm)
        return failed(tr("Seit der Anzeige hat sich etwas geändert. Bitte die Folgen noch einmal ansehen."));
    if (plan.value("severe").toBool() && !acknowledged)
        return failed(tr("Diese Änderung hat schwere Folgen. Bitte bestätigen Sie sie ausdrücklich."));
    familyrules::SettingsChange c;
    HierarchyStore *st = store();
    Hierarchy h = st->hierarchy();
    QString why;
    if (!parse(change, &c) || !familyrules::changeSettings(&h, projectId, c, &why)) return failed(why);
    if (!st->commit(h, &why)) return failed(why);
    return QVariantMap{{"ok", true}, {"error", QString()}};
}

QVariantMap ProjectSettingsSetup::planRemove(const QString &projectId) const
{
    const HierarchyStore *st = store();
    if (!st) return failed(tr("Der Aufbau ist nicht verfügbar."));
    const Project *p = st->hierarchy().project(projectId);
    if (!p) return failed(tr("Dieses Projekt gibt es nicht."));
    QStringList own, family, affected;
    const TaskBookStore *ts = book();
    if (ts)
        for (const taskbook::Task &t : ts->book().tasks()) {
            if (taskbook::isClosed(t.state) || t.projectId != projectId) continue;
            (taskbook::isFamilyTask(t) ? family : own) << t.label() + QStringLiteral(" „") + t.title + QStringLiteral("“");
            affected << QStringLiteral("%1#%2/%3").arg(taskbook::nodeKey(t.ref.node)).arg(t.ref.number).arg(taskbook::stateKey(t.state));
        }
    if (!affected.isEmpty() && !ts->acceptsChanges()) return failed(ts->problem());   // sonst blieben sie ohne Projekt stehen
    const int sessions = int(st->hierarchy().sessionsOf({NodeKind::Project, projectId}).size());
    QStringList lines{tr("Das Projekt „%1“ wird gelöscht. Verzeichnisse und Dateien bleiben.").arg(shown(p->name))};
    line(&lines, tr("Seine offenen Aufträge werden zurückgezogen:"), own);
    line(&lines, tr("Auch Aufträge der Familie an seinen Coordinator werden zurückgezogen:"), family);
    if (affected.isEmpty()) lines << tr("Offene Aufträge sind nicht betroffen.");
    if (sessions) lines << tr("Sitzungen, die Projekt und Rolle verlieren, aber weiterlaufen: %1.").arg(sessions);
    const QString text = lines.join(QLatin1Char('\n'));
    const QString print = QStringList{QStringLiteral("remove"), projectId, text, affected.join(QLatin1Char(',')), QString::number(st->revision())}
                              .join(QChar(0x1f));
    return QVariantMap{{"ok", true}, {"error", QString()}, {"project", shown(p->name)}, {"openTasks", int(own.size())},
                       {"familyTasks", int(family.size())}, {"sessions", sessions}, {"text", text},
                       {"confirm", QString::fromLatin1(QCryptographicHash::hash(print.toUtf8(), QCryptographicHash::Sha256).toHex().left(32))}};
}

QVariantMap ProjectSettingsSetup::removeProject(const QString &projectId, const QString &confirm)
{
    const QVariantMap plan = planRemove(projectId);
    if (!plan.value("ok").toBool()) return failed(plan.value("error").toString());
    if (confirm.isEmpty() || plan.value("confirm").toString() != confirm)
        return failed(tr("Seit der Anzeige hat sich etwas geändert. Bitte die Folgen noch einmal ansehen."));
    HierarchyStore *st = store();
    Hierarchy h = st->hierarchy();
    QString why;
    if (!h.removeProject(projectId)) return failed(tr("Dieses Projekt gibt es nicht."));
    if (!st->commit(h, &why)) return failed(why);   // zieht über `TaskBookStore::followHierarchy` die Aufträge zurück
    // Gleich schreiben: Endete QTmux vor dem verzögerten Speichern, stünden sie ohne Projekt da. Scheitert
    // es, versucht die Ablage es weiter und sagt es unter „Wartet auf Sie“.
    if (TaskBookStore *ts = book()) ts->saveNow();
    return QVariantMap{{"ok", true}, {"error", QString()}};
}

}  // namespace qtmux
