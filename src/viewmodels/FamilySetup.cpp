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

/// Ersetzt und schreibt sofort. Gelingt das nicht, steht wieder der alte Stand da, und der Satz sagt
/// warum: Ein „gelungen“, das der nächste Start nicht kennt, wäre keins (H5).
QString commit(HierarchyStore *st, const hierarchy::Hierarchy &h)
{
    const hierarchy::Hierarchy before = st->hierarchy();
    st->replace(h);
    if (st->saveNow()) return {};
    st->replace(before);
    return FamilySetup::tr("Die Änderung ließ sich nicht speichern und wurde zurückgenommen.");
}

/// Ein Name aus einer von Hand bearbeiteten Datei, für einen Text aus mehreren Zeilen.
QString shown(const QString &name) { return rolebrief::cleanName(name); }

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
    if (const QString e = commit(st, h); !e.isEmpty()) return failed(e);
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
    if (const QString e = commit(st, h); !e.isEmpty()) return failed(e);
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
    const auto nameOf = [&now](const QString &id) {
        const hierarchy::Family *f = now.family(id);
        return f ? shown(f->name) : QString();
    };
    const QString from = nameOf(p.familyId), to = nameOf(familyId);
    static const taskbook::Book kEmpty;
    const TaskBookStore *ts = book();
    const familyrules::Impact i = familyrules::impactBetween(now, after, ts ? ts->book() : kEmpty);

    QStringList lines{to.isEmpty() ? tr("Das Projekt „%1“ verlässt die Familie „%2“.").arg(shown(p.name), from)
                      : from.isEmpty() ? tr("Das Projekt „%1“ kommt in die Familie „%2“.").arg(shown(p.name), to)
                                       : tr("Das Projekt „%1“ wechselt von der Familie „%2“ in die Familie „%3“.")
                                             .arg(shown(p.name), from, to)};
    if (i.detached)
        lines << tr("Offene Aufträge, die zurückbleiben und als verwaist gelten: %1.").arg(i.detached);
    if (i.releaseChanged)
        lines << tr("Offene Aufträge, über deren Auslieferung danach jemand anderes entscheidet: %1.").arg(i.releaseChanged);
    if (i.gatesUnstaffed)
        lines << tr("Offene Aufträge mit einem Tor, für das es danach keinen Prüfer gibt: %1.").arg(i.gatesUnstaffed);
    if (!i.any()) lines << tr("Offene Aufträge sind nicht betroffen.");
    // Der Abdruck deckt alles, was der Text sagt, welche Aufträge gemeint sind und den Stand des
    // Aufbaus: Nach einem Hin- und Rückwechsel gilt eine alte Bestätigung nicht wieder (H5).
    const QString text = lines.join(QLatin1Char('\n'));
    const QString print = QStringList{projectId, p.familyId, familyId, text, i.affected.join(QLatin1Char(',')),
                                      QString::number(st->revision())}
                              .join(QChar(0x1f));
    return QVariantMap{{"ok", true}, {"error", QString()}, {"project", shown(p.name)}, {"from", from}, {"to", to},
                       {"detached", i.detached}, {"releaseChanged", i.releaseChanged},
                       {"gatesUnstaffed", i.gatesUnstaffed}, {"text", text},
                       {"confirm", QString::fromLatin1(
                                       QCryptographicHash::hash(print.toUtf8(), QCryptographicHash::Sha256).toHex().left(32))}};
}

QVariantMap FamilySetup::moveProject(const QString &projectId, const QString &familyId, const QString &confirm)
{
    const QVariantMap plan = planMove(projectId, familyId);
    if (!plan.value("ok").toBool()) return failed(plan.value("error").toString());
    if (confirm.isEmpty() || plan.value("confirm").toString() != confirm)
        return failed(tr("Seit der Anzeige hat sich etwas geändert. Bitte die Folgen noch einmal ansehen."));
    HierarchyStore *st = store();
    hierarchy::Hierarchy h = st->hierarchy();
    QString why;
    if (!familyrules::moveProject(&h, projectId, familyId, &why)) return failed(why);
    if (const QString e = commit(st, h); !e.isEmpty()) return failed(e);
    return done();
}

}  // namespace qtmux
