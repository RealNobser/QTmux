#include "ProjectSettingsSetup.h"

#include "HierarchyStore.h"
#include "RoleBrief.h"
#include "TaskBookStore.h"

#include <QCryptographicHash>
#include <QStringList>
#include <QVariantList>

#include <algorithm>

namespace qtmux {

using hierarchy::Hierarchy;
using hierarchy::NodeKind;
using hierarchy::Project;

namespace {

QVariantMap failed(const QString &why) { return {{"ok", false}, {"error", why}}; }

/// Ein Name aus einer von Hand bearbeiteten Datei, für einen Text aus mehreren Zeilen.
QString shown(const QString &name) { return rolebrief::cleanName(name); }

/// „<Satz>: <Zahl> (A-1 „x“, A-2 „y“ und 3 weitere)“; nichts bei einer leeren Liste.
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
