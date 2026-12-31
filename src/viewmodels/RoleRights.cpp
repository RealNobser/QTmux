#include "RoleRights.h"

#include "HierarchyStore.h"

#include <QDateTime>

#include <algorithm>
#include <optional>

namespace qtmux {

using roleaudit::Mode;
using roleenforce::UnknownCaller;

RoleRights::RoleRights(QObject *parent) : QObject(parent) { follow(); }

HierarchyStore *RoleRights::store() const { return m_storeForTest ? m_storeForTest : HierarchyStore::instance(); }

void RoleRights::follow()
{
    HierarchyStore *st = store();
    if (!st) return;
    connect(st, &HierarchyStore::rightsChanged, this, &RoleRights::changed, Qt::UniqueConnection);
    connect(st, &HierarchyStore::rightsChanged, this, &RoleRights::firstSetupChanged, Qt::UniqueConnection);
    connect(st, &HierarchyStore::changed, this, &RoleRights::firstSetupChanged, Qt::UniqueConnection);
}

bool RoleRights::firstSetupEnforces() const { return store() && store()->enforcesFirstSetup(); }

bool RoleRights::enforcing() const { return store() && store()->checkMode() == Mode::Enforce; }

bool RoleRights::switchable() const
{
    return m_windowsForTest ? roleenforce::switchable(true) : roleenforce::switchable();
}

QString RoleRights::unavailableText() const
{
    return switchable() ? QString()
                        : tr("Unter Windows lässt sich das noch nicht einschalten: Ob QTmux dort jeden Aufruf sicher der "
                             "richtigen Sitzung zuordnet, ist noch nicht belegt.");
}

QString RoleRights::unknownCaller() const
{
    return roleenforce::unknownCallerKey(store() ? store()->unknownCaller() : UnknownCaller::Allow);
}

QString RoleRights::setEnforcing(bool on)
{
    HierarchyStore *st = store();
    if (!st) return tr("Der Aufbau ist nicht verfügbar.");
    if (on == enforcing()) return {};
    if (on && !switchable()) return unavailableText();
    QString why;
    return st->saveRights(on ? Mode::Enforce : Mode::Log, st->unknownCaller(), &why) ? QString() : why;
}

QString RoleRights::setUnknownCaller(const QString &key)
{
    HierarchyStore *st = store();
    if (!st) return tr("Der Aufbau ist nicht verfügbar.");
    const UnknownCaller u = roleenforce::unknownCallerFromKey(key);
    if (roleenforce::unknownCallerKey(u) != key) return tr("Diese Stufe gibt es nicht.");
    QString why;
    return st->saveRights(st->checkMode(), u, &why) ? QString() : why;
}

QVariantList RoleRights::unknownCallerLevels() const
{
    return {QVariantMap{{"key", "allow"}, {"label", tr("Wie heute")},
                        {"text", tr("Ein Programm, das QTmux keiner Sitzung zuordnen kann, darf weiter alles; Rollen halten nur "
                                    "erkannte Sitzungen auf. Kann QTmux das Programm selbst nicht feststellen, lehnt es den Aufruf ab.")}},
            QVariantMap{{"key", "read"}, {"label", tr("Nur lesen")},
                        {"text", tr("Ein Programm, das QTmux keiner Sitzung zuordnen kann, liest alles, ändert aber nichts. "
                                    "Kann QTmux das Programm selbst nicht feststellen, lehnt es den Aufruf ab.")}},
            QVariantMap{{"key", "deny"}, {"label", tr("Ablehnen")},
                        {"text", tr("Ein Programm, das QTmux keiner Sitzung zuordnen kann, wird immer abgelehnt, auch Agenten auf "
                                    "anderen Rechnern.")}}};
}

QVariantMap RoleRights::refusals(int daysIn) const
{
    constexpr qsizetype kMaxRows = 50;
    const HierarchyStore *st = store();
    if (!st) return {{"rows", QVariantList()}, {"more", 0}, {"hasSetup", false}, {"complete", false},
                     {"error", tr("Der Aufbau ist nicht verfügbar.")}};
    const int days = std::clamp(daysIn, 1, 90);
    const qint64 from = QDateTime::currentDateTime().addDays(-days).toMSecsSinceEpoch();
    const roleaudit::RefusalSummary s = st->audit().refusals(from);
    QVariantList rows;
    for (const roleaudit::RefusalSummary::Row &r : s.rows.first(std::min(kMaxRows, s.rows.size()))) {
        const std::optional<hierarchy::Role> role = hierarchy::roleFromKey(r.role);
        rows << QVariantMap{{"role", role ? r.role : QString()}, {"roleName", rolebrief::roleName(role.value_or(hierarchy::Role::None))},
                            {"tool", r.tool}, {"wouldRefuse", r.wouldRefuse}, {"refused", r.refused},
                            {"last", QDateTime::fromMSecsSinceEpoch(r.lastMs)}};
    }
    // Belegt ist nur, was das Protokoll wirklich abdeckt, ab seinem ältesten Eintrag: Ob es davor
    // schon lief und nichts geschah, weiß es nicht. Eine kurze Liste hieße sonst „war nichts“.
    const bool whole = s.error.isEmpty() && s.oldestMs > 0 && s.oldestMs <= from;
    const QDateTime since = s.oldestMs > 0 ? QDateTime::fromMSecsSinceEpoch(std::max(from, s.oldestMs)) : QDateTime();
    return {{"rows", rows}, {"more", int(s.rows.size() - rows.size())}, {"hasSetup", roleenforce::hasSetup(st->hierarchy())},
            {"notLoaded", st->structureUnknown()}, {"days", days}, {"since", since},
            {"complete", whole}, {"error", s.error}};
}

}  // namespace qtmux
