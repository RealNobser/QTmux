#include "FamilySetup.h"

#include "FamilyRules.h"
#include "HierarchyStore.h"
#include "RoleBrief.h"
#include "TaskBookStore.h"

#include <QCryptographicHash>
#include <QStringList>
#include <QUuid>

#include <algorithm>

namespace qtmux {

namespace {

QVariantMap failed(const QString &why) { return {{"ok", false}, {"error", why}}; }
QVariantMap done() { return {{"ok", true}, {"error", QString()}}; }

/// Ein Name aus einer von Hand bearbeiteten Datei, für einen Text aus mehreren Zeilen.
QString shown(const QString &name) { return rolebrief::cleanName(name); }

/// „<Satz> <Zahl> (a, b und 3 weitere)“; nichts bei einer leeren Liste. `all`: jeden nennen.
void line(QStringList *lines, const QString &sentence, const QStringList &names, bool each = false)
{
    const qsizetype kNamed = each ? names.size() : 8;
    if (names.isEmpty()) return;
    QString all = names.first(std::min(kNamed, names.size())).join(QStringLiteral(", "));
    if (names.size() > kNamed) all = FamilySetup::tr("%1 und %2 weitere").arg(all, QString::number(names.size() - kNamed));
    *lines << QStringLiteral("%1 %2 (%3)").arg(sentence, QString::number(names.size()), all);
}

/// Was sich für offene Aufträge ändert, in Zahlen.
void impactLines(QStringList *lines, const familyrules::Impact &i)
{
    if (i.detached)
        *lines << FamilySetup::tr("Offene Aufträge, die zurückbleiben und als verwaist gelten: %1.").arg(i.detached);
    if (i.releaseChanged)
        *lines << FamilySetup::tr("Offene Aufträge, über deren Auslieferung danach jemand anderes entscheidet: %1.").arg(i.releaseChanged);
    if (i.gatesUnstaffed)
        *lines << FamilySetup::tr("Offene Aufträge mit einem Prüfschritt, für den es danach keinen Prüfer gibt: %1.").arg(i.gatesUnstaffed);
}

/// Prüfschritte, die ihren letzten Prüfer verlieren: Der Dialog verlangt dafür ein Häkchen.
QString blockedBy(const hierarchy::Hierarchy &now, const hierarchy::Hierarchy &after)
{
    return familyrules::lostStepsText(after, familyrules::stepsLosingCheckers(now, after));
}

QString digest(const QStringList &parts)
{
    return QString::fromLatin1(QCryptographicHash::hash(parts.join(QChar(0x1f)).toUtf8(), QCryptographicHash::Sha256).toHex().left(32));
}

/// „A-3 „Titel““, für einen Satz.
QString taskName(const taskbook::Task &t) { return shown(FamilySetup::tr("%1 „%2“").arg(t.label(), t.title)); }

QList<taskbook::Task> openTasksOf(const taskbook::Book &b, const QString &familyId)
{
    QList<taskbook::Task> out;
    for (const taskbook::Task &t : b.tasks())
        if (!taskbook::isClosed(t.state) && t.ref.node == hierarchy::NodeRef{hierarchy::NodeKind::Family, familyId}) out << t;
    return out;
}

taskbook::OpArgs withdrawArgs()
{
    taskbook::OpArgs a;
    // Steht dauerhaft am Auftrag, auch wenn die Familie danach doch stehen bleibt: Es sagt nur, was wahr ist.
    a.text = FamilySetup::tr("Beim Auflösen der Familie");
    return a;
}

QString nameOfFamily(const hierarchy::Hierarchy &h, const QString &id)
{
    const hierarchy::Family *f = h.family(id);
    return f ? shown(f->name) : QString();
}

QList<hierarchy::Project> sorted(QList<hierarchy::Project> list)
{
    std::sort(list.begin(), list.end(), [](const hierarchy::Project &a, const hierarchy::Project &b) {
        const int c = a.name.compare(b.name, Qt::CaseInsensitive);
        return c != 0 ? c < 0 : a.id < b.id;
    });
    return list;
}

/// Setzt die Projekte von `familyId` auf genau `wanted`. Bei `false` nennt `*bad` das Projekt.
bool setProjects(hierarchy::Hierarchy *h, const QString &familyId, const QStringList &wanted, QString *bad, QString *why)
{
    for (const QString &id : wanted)
        if (!familyrules::moveProject(h, id, familyId, why)) { *bad = id; return false; }
    const QList<hierarchy::Project> all = h->projects();
    for (const hierarchy::Project &p : all)
        if (p.familyId == familyId && !wanted.contains(p.id) && !familyrules::moveProject(h, p.id, {}, why)) {
            *bad = p.id;
            return false;
        }
    return true;
}

QVariantMap failedAt(const QString &projectId, const QString &why)
{
    return {{"ok", false}, {"error", why}, {"projectId", projectId}};
}

QString staleText() { return FamilySetup::tr("Seit der Anzeige hat sich etwas geändert. Bitte die Folgen noch einmal ansehen."); }

}  // namespace

FamilySetup::FamilySetup(QObject *parent) : QObject(parent) {}

HierarchyStore *FamilySetup::store() const { return m_storeForTest ? m_storeForTest : HierarchyStore::instance(); }
TaskBookStore *FamilySetup::book() const { return m_bookForTest ? m_bookForTest : TaskBookStore::instance(); }

QVariantList FamilySetup::families() const
{
    const HierarchyStore *st = store();
    if (!st) return {};
    const hierarchy::Hierarchy &h = st->hierarchy();
    QList<hierarchy::Family> list = h.families();
    std::sort(list.begin(), list.end(), [](const hierarchy::Family &a, const hierarchy::Family &b) {
        const int c = a.name.compare(b.name, Qt::CaseInsensitive);
        return c != 0 ? c < 0 : a.id < b.id;
    });
    QVariantList out;
    for (const hierarchy::Family &f : std::as_const(list)) {
        const auto projects = std::count_if(h.projects().cbegin(), h.projects().cend(),
                                            [&f](const hierarchy::Project &p) { return p.familyId == f.id; });
        out << QVariantMap{{"id", f.id}, {"name", f.name}, {"projects", int(projects)},
                           {"sessions", int(h.sessionsOf({hierarchy::NodeKind::Family, f.id}).size())}};
    }
    return out;
}

QVariantMap FamilySetup::createFamily(const QString &name)
{
    HierarchyStore *st = store();
    if (!st) return failed(tr("Der Aufbau ist nicht verfügbar."));
    hierarchy::Hierarchy h = st->hierarchy();
    const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    QString why;
    if (!familyrules::create(&h, id, name, &why)) return failed(why);
    if (!st->commitSetup(h, &why)) return failed(why);
    QVariantMap r = done();
    r.insert("familyId", id);
    return r;
}

QVariantMap FamilySetup::renameFamily(const QString &familyId, const QString &name)
{
    HierarchyStore *st = store();
    if (!st) return failed(tr("Der Aufbau ist nicht verfügbar."));
    hierarchy::Hierarchy h = st->hierarchy();
    QString why;
    if (!familyrules::rename(&h, familyId, name, &why)) return failed(why);
    if (!st->commit(h, &why)) return failed(why);
    return done();
}

QVariantMap FamilySetup::planMove(const QString &projectId, const QString &familyId) const
{
    const HierarchyStore *st = store();
    if (!st) return failed(tr("Der Aufbau ist nicht verfügbar."));
    const hierarchy::Hierarchy &now = st->hierarchy();
    hierarchy::Hierarchy after = now;
    QString why;
    if (!familyrules::moveProject(&after, projectId, familyId, &why)) return failed(why);
    const hierarchy::Project p = *now.project(projectId);
    if (p.familyId == familyId) return failed(tr("Das Projekt steht schon dort."));
    const QString from = nameOfFamily(now, p.familyId), to = nameOfFamily(now, familyId);
    static const taskbook::Book kEmpty;
    const TaskBookStore *ts = book();
    const familyrules::Impact i = familyrules::impactBetween(now, after, ts ? ts->book() : kEmpty);

    QStringList lines{to.isEmpty() ? tr("Das Projekt „%1“ verlässt die Familie „%2“.").arg(shown(p.name), from)
                      : from.isEmpty() ? tr("Das Projekt „%1“ kommt in die Familie „%2“.").arg(shown(p.name), to)
                                       : tr("Das Projekt „%1“ wechselt von der Familie „%2“ in die Familie „%3“.")
                                             .arg(shown(p.name), from, to)};
    const QString summary = lines.first();
    impactLines(&lines, i);
    if (!i.any()) lines << tr("Offene Aufträge sind nicht betroffen.");
    // Der Abdruck deckt alles, was der Text sagt, welche Aufträge gemeint sind und den Stand des
    // Aufbaus: Nach einem Hin- und Rückwechsel gilt eine alte Bestätigung nicht wieder (H5).
    const QString text = lines.join(QLatin1Char('\n')), blocked = blockedBy(now, after);
    return QVariantMap{{"ok", true}, {"error", QString()}, {"project", shown(p.name)}, {"from", from}, {"to", to},
                       {"detached", i.detached}, {"releaseChanged", i.releaseChanged},
                       {"gatesUnstaffed", i.gatesUnstaffed}, {"affected", i.any()}, {"summary", summary}, {"text", text}, {"blocked", blocked},
                       {"confirm", digest({projectId, p.familyId, familyId, text, blocked, i.affected.join(QLatin1Char(',')),
                                           QString::number(st->revision())})}};
}

QVariantMap FamilySetup::moveProject(const QString &projectId, const QString &familyId, const QString &confirm)
{
    const QVariantMap plan = planMove(projectId, familyId);
    if (!plan.value("ok").toBool()) return failed(plan.value("error").toString());
    if (confirm.isEmpty() || plan.value("confirm").toString() != confirm)
        return failed(staleText());
    HierarchyStore *st = store();
    hierarchy::Hierarchy h = st->hierarchy();
    QString why;
    if (!familyrules::moveProject(&h, projectId, familyId, &why)) return failed(why);
    if (!st->commit(h, &why)) return failed(why);
    return done();
}

QVariantList FamilySetup::projects() const
{
    const HierarchyStore *st = store();
    if (!st) return {};
    QVariantList out;
    for (const hierarchy::Project &p : sorted(st->hierarchy().projects())) {
        const QString family = nameOfFamily(st->hierarchy(), p.familyId);
        out << QVariantMap{{"id", p.id}, {"name", p.name}, {"familyId", p.familyId}, {"familyName", family},
                           {"label", family.isEmpty() ? shown(p.name) : tr("%1 (in der Familie „%2“)").arg(shown(p.name), family)}};
    }
    return out;
}

QVariantMap FamilySetup::planFamily(const QString &familyId, const QStringList &projectIds) const
{
    const HierarchyStore *st = store();
    if (!st) return failed(tr("Der Aufbau ist nicht verfügbar."));
    const hierarchy::Hierarchy &now = st->hierarchy();
    hierarchy::Hierarchy after = now;
    QString why, bad;
    // Eine neue Familie gibt es im Vergleich schon, unter vorläufiger Kennung: Ihr Name ändert keine Folge.
    // Sie ist bei gleichem Aufbau immer dieselbe (der Abdruck enthält sie) und nie die einer vorhandenen.
    QString id = familyId.isEmpty() ? QStringLiteral("new-family") : familyId;
    while (familyId.isEmpty() && now.family(id)) id += QLatin1Char('-');
    if (familyId.isEmpty() && !after.upsertFamily({id, id}, &why)) return failed(why);
    if (!after.family(id)) return failed(tr("Diese Familie gibt es nicht."));
    if (!setProjects(&after, id, projectIds, &bad, &why)) return failedAt(bad, why);

    QStringList moved, freed, print{familyId, QString::number(st->revision())};
    for (const hierarchy::Project &p : sorted(now.projects())) {
        const QString to = after.project(p.id)->familyId;
        if (to == p.familyId) continue;
        print << p.id + QLatin1Char('>') + to;
        if (to.isEmpty()) freed << shown(p.name);
        else if (!p.familyId.isEmpty()) moved << tr("%1 aus „%2“").arg(shown(p.name), nameOfFamily(now, p.familyId));
    }
    static const taskbook::Book kEmpty;
    const TaskBookStore *ts = book();
    const familyrules::Impact i = familyrules::impactBetween(now, after, ts ? ts->book() : kEmpty);
    QStringList lines;
    line(&lines, tr("Projekte, die dafür eine andere Familie verlassen:"), moved);
    line(&lines, tr("Projekte, die danach zu keiner Familie gehören:"), freed);
    impactLines(&lines, i);
    const QString text = lines.join(QLatin1Char('\n'));
    const QString blocked = blockedBy(now, after);
    print << text << blocked << i.affected.join(QLatin1Char(','));
    return QVariantMap{{"ok", true}, {"error", QString()}, {"text", text}, {"blocked", blocked}, {"confirm", digest(print)}};
}

QVariantMap FamilySetup::applyFamily(const QString &familyId, const QString &name, const QStringList &projectIds,
                                     const QString &confirm)
{
    const QVariantMap plan = planFamily(familyId, projectIds);
    if (!plan.value("ok").toBool()) return plan;
    if (confirm.isEmpty() || plan.value("confirm").toString() != confirm) return failed(staleText());
    HierarchyStore *st = store();
    hierarchy::Hierarchy h = st->hierarchy();   // Kopie: Bis zum `commit` ist nichts geschehen
    const QString id = familyId.isEmpty() ? QUuid::createUuid().toString(QUuid::WithoutBraces) : familyId;
    QString why, bad;
    if (!(familyId.isEmpty() ? familyrules::create(&h, id, name, &why) : familyrules::rename(&h, id, name, &why)))
        return failed(why);
    if (!setProjects(&h, id, projectIds, &bad, &why)) return failedAt(bad, why);
    if (!st->commitSetup(h, &why)) return failed(why);
    QVariantMap r = done();
    r.insert("familyId", id);
    return r;
}

QVariantMap FamilySetup::planDissolve(const QString &familyId, const QVariantMap &sessionNames) const
{
    const HierarchyStore *st = store();
    if (!st) return failed(tr("Der Aufbau ist nicht verfügbar."));
    const hierarchy::Hierarchy &now = st->hierarchy();
    const hierarchy::Family *f = now.family(familyId);
    if (!f) return failed(tr("Diese Familie gibt es nicht."));
    hierarchy::Hierarchy after = now;
    after.removeFamily(familyId);

    QStringList projects, sessions, tasks, others, print{QStringLiteral("dissolve"), familyId, QString::number(st->revision())};
    for (const hierarchy::Project &p : sorted(now.projects()))
        if (p.familyId == familyId) projects << shown(p.name);
    for (const QString &uid : now.sessionsOf({hierarchy::NodeKind::Family, familyId})) {
        const QString role = rolebrief::roleName(now.membershipOf(uid)->role), title = shown(sessionNames.value(uid).toString());
        sessions << (title.isEmpty() ? role : tr("%1 als %2").arg(title, role));
    }
    // Ein Buch, das nicht gelesen ist, sieht leer aus: Ob die Familie offene Aufträge hat, weiß dann niemand.
    const TaskBookStore *ts = book();
    if (!ts) return failed(tr("Das Auftragsbuch ist nicht verfügbar."));
    if (!ts->acceptsChanges()) return failed(ts->problem());
    if (!st->writable()) return failed(st->status().value(QLatin1String("message")).toString());
    const auto note = [&print](QStringList *to, const taskbook::Task &t) {
        *to << taskName(t);
        print << taskbook::nodeKey(t.ref.node) + QLatin1Char('#') + QString::number(t.ref.number) + QLatin1Char('/')
                     + taskbook::stateKey(t.state) + to->last();
    };
    // Die Folgen zählen am Buch von danach: Was zurückgezogen wird, ist weder verwaist noch wartet es auf
    // eine Freigabe. Ginge ein Rückzug nicht, zeigte es sich hier, bevor etwas geschieht.
    taskbook::Book b = ts->book();
    for (const taskbook::Task &t : openTasksOf(ts->book(), familyId)) {
        note(&tasks, t);
        const taskbook::Result r = b.apply(now, roleaccess::Caller::human(), t.ref, taskbook::Op::Withdraw, withdrawArgs(), t.updatedMs);
        if (!r.ok) return failed(taskName(t) + QStringLiteral(": ") + r.message());
    }
    const familyrules::Impact i = familyrules::impactBetween(now, after, b);
    for (const taskbook::Task &t : b.tasks())
        if (i.affected.contains(taskbook::nodeKey(t.ref.node) + QLatin1Char('#') + QString::number(t.ref.number))) note(&others, t);

    QStringList lines{tr("Die Familie „%1“ wird aufgelöst. Ihre Projekte bleiben, und keine Sitzung wird beendet.").arg(shown(f->name))};
    line(&lines, tr("Projekte, die danach zu keiner Familie gehören:"), projects);
    line(&lines, tr("Sitzungen an der Familie, die Rolle und Platz verlieren, aber weiterlaufen:"), sessions);
    line(&lines, tr("Offene Aufträge der Familie, die zurückgezogen werden:"), tasks, true);   // was endet, steht einzeln da
    line(&lines, tr("Offene Aufträge in den Projekten, für die sich etwas ändert:"), others);
    impactLines(&lines, i);
    if (tasks.isEmpty() && !i.any()) lines << tr("Offene Aufträge sind nicht betroffen.");
    const QString blocked = blockedBy(now, after);
    print << blocked;
    return QVariantMap{{"ok", true}, {"error", QString()}, {"text", lines.join(QLatin1Char('\n'))}, {"blocked", blocked},
                       {"projects", int(projects.size())}, {"sessions", int(sessions.size())},
                       {"familyTasks", int(tasks.size())}, {"confirm", digest(print)}};
}

QVariantMap FamilySetup::dissolveFamily(const QString &familyId, const QString &confirm)
{
    const QVariantMap plan = planDissolve(familyId);
    if (!plan.value("ok").toBool()) return failed(plan.value("error").toString());
    if (confirm.isEmpty() || plan.value("confirm").toString() != confirm) return failed(staleText());
    HierarchyStore *st = store();
    TaskBookStore *ts = book();
    // Erst die Aufträge, dann der Aufbau: Bricht es dazwischen ab, steht die Familie noch da und ihre
    // Aufträge sind zurückgezogen, zu sehen und zu wiederholen. Umgekehrt blieben sie offen an einer
    // Familie, die es nicht mehr gibt, und niemand sähe sie.
    const QList<taskbook::Task> open = openTasksOf(ts->book(), familyId);
    QStringList stored, unsaved, left;
    const auto settle = [&] { if (!ts->dirty()) { stored += unsaved; unsaved.clear(); } };
    QStringList why;   // jeder Grund einmal; ein späterer verdrängt keinen früheren
    const auto because = [&why](const QString &r) { if (!r.isEmpty() && !why.contains(r)) why << r; };
    for (const taskbook::Task &t : open) {
        // Nach dem ersten Fehlschlag nichts mehr anfassen. Reine Absicherung: Die Rückfrage hat jeden Rückzug
        // vorher durchgespielt, und ein Buch, das nicht schreibt, lehnt die übrigen ohnehin ab.
        if (!left.isEmpty()) { left << taskName(t); continue; }
        const taskbook::Result r = ts->apply(st->hierarchy(), roleaccess::Caller::human(), t.ref, taskbook::Op::Withdraw, withdrawArgs());
        if (r.ok) { unsaved << taskName(t); settle(); continue; }
        left << taskName(t);
        because(ts->acceptsChanges() ? r.message() : ts->problem());
    }
    bool written = left.isEmpty();
    // Nur schreiben, was sich geändert hat; ein leeres Buch braucht keine Datei.
    if (!open.isEmpty() && !ts->saveNow()) { written = false; because(ts->problem()); }
    settle();
    if (written) {
        hierarchy::Hierarchy h = st->hierarchy();
        QString reason = tr("Diese Familie gibt es nicht.");
        if (h.removeFamily(familyId) && st->commit(h, &reason)) return done();
        because(reason);
    }
    QStringList said{tr("Die Familie ist nicht aufgelöst.")};
    if (!left.isEmpty()) said << tr("Noch offen: %1.").arg(left.join(QStringLiteral(", ")));
    if (!stored.isEmpty()) said << tr("Schon zurückgezogen: %1.").arg(stored.join(QStringLiteral(", ")));
    if (!unsaved.isEmpty()) said << tr("Zurückgezogen, aber noch nicht gespeichert: %1.").arg(unsaved.join(QStringLiteral(", ")));
    said << why;
    return failed(said.join(QLatin1Char(' ')));
}

}  // namespace qtmux
