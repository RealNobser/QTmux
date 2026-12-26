#include "CloseCheck.h"

#include "AgentRegistry.h"
#include "PlainText.h"
#include "Session.h"

namespace qtmux {

using closerule::Work;

void CloseCheck::setSessions(SessionModel *m)
{
    if (m == m_sessions) return;
    m_sessions = m;
    emit sessionsChanged();
}

void CloseCheck::setBoard(TaskBoard *b)
{
    if (b == m_board) return;
    m_board = b;
    emit boardChanged();
}

QVariantMap CloseCheck::taskOf(int sessionId) const
{
    const QVariantMap t = m_board ? m_board->tileFor(sessionId) : QVariantMap();
    return t.value(QStringLiteral("hasTask")).toBool() ? t : QVariantMap();
}

closerule::Facts CloseCheck::factsOf(const Session *s, const QVariantMap &task, QString *program) const
{
    closerule::Facts f = s->closeFacts(program);
    f.openTask = !task.isEmpty();
    return f;
}

bool CloseCheck::mustAsk(int stored, const QList<int> &sessionIds) const
{
    QList<closerule::Facts> all;
    for (int id : sessionIds)
        if (const Session *s = m_sessions ? m_sessions->sessionById(id) : nullptr) all << factsOf(s, taskOf(id), nullptr);
    return closerule::mustAsk(closerule::askFromStored(stored), all);
}

QVariantList CloseCheck::describe(const QList<int> &sessionIds) const
{
    QVariantList out;
    for (int id : sessionIds) {
        const Session *s = m_sessions ? m_sessions->sessionById(id) : nullptr;
        if (!s) continue;
        const QVariantMap task = taskOf(id), member = m_sessions->membershipFor(id);
        QString program;
        const closerule::Facts f = factsOf(s, task, &program);
        const auto word = [](Work w) {
            switch (w) {
            case Work::Ended: return QStringLiteral("ended");
            case Work::Idle: return QStringLiteral("idle");
            case Work::Unknown: return QStringLiteral("unknown");
            case Work::Busy: break;
            }
            return QStringLiteral("busy");
        };
        const auto kind = [s] {
            switch (s->type()) {
            case Session::Type::Ssh: return QStringLiteral("ssh");
            case Session::Type::Serial: return QStringLiteral("serial");
            case Session::Type::App: return QStringLiteral("plugin");
            case Session::Type::Shell: break;
            }
            return QStringLiteral("shell");
        };
        QString agent;
        if (f.agent) {
            const AgentInfo *info = AgentRegistry::byId(s->agentId());
            agent = info ? info->displayName : s->agentId();
        }
        const QString place = member.value(member.value(QStringLiteral("nodeKind")) == QLatin1String("project")
                                               ? QStringLiteral("projectName") : QStringLiteral("familyName")).toString();
        out << QVariantMap{
            {QStringLiteral("sid"), id},
            {QStringLiteral("name"), plaintext::oneLine(m_sessions->displayNameOf(id), 120)},
            {QStringLiteral("work"), word(closerule::workOf(f))},
            {QStringLiteral("kind"), kind()},
            {QStringLiteral("agent"), plaintext::oneLine(agent, 60)},
            {QStringLiteral("program"), plaintext::oneLine(program, 60)},
            {QStringLiteral("role"), member.value(QStringLiteral("roleName")).toString()},
            {QStringLiteral("place"), plaintext::oneLine(place, 60)},
            {QStringLiteral("taskId"), task.value(QStringLiteral("taskId")).toString()},
            {QStringLiteral("taskTitle"), plaintext::oneLine(task.value(QStringLiteral("title")).toString(), 100)},
            {QStringLiteral("taskMore"), task.value(QStringLiteral("more")).toInt()}};
    }
    return out;
}

}  // namespace qtmux
