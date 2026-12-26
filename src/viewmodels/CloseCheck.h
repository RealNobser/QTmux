#pragma once

#include "CloseRule.h"
#include "SessionModel.h"   // vollständige Typen für Q_PROPERTY
#include "TaskBoard.h"

#include <QObject>
#include <QPointer>
#include <QVariantList>
#include <qqmlintegration.h>

namespace qtmux {

/// Was die Rückfrage vor dem Schließen (QTMUX-221) wissen muss: ob gefragt wird und was je Sitzung verloren
/// geht. Die Regel steht in `closerule`; geschlossen wird hier nichts.
class CloseCheck : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(qtmux::SessionModel *sessions READ sessions WRITE setSessions NOTIFY sessionsChanged)
    Q_PROPERTY(qtmux::TaskBoard *board READ board WRITE setBoard NOTIFY boardChanged)
public:
    explicit CloseCheck(QObject *parent = nullptr) : QObject(parent) {}

    SessionModel *sessions() const { return m_sessions; }
    void setSessions(SessionModel *m);
    TaskBoard *board() const { return m_board; }
    void setBoard(TaskBoard *b);

    /// Der gespeicherte Wert als einer der bekannten (0 immer, 1 nur wenn etwas läuft, 2 nie).
    Q_INVOKABLE int knownMode(int stored) const { return int(closerule::askFromStored(stored)); }
    Q_INVOKABLE bool mustAsk(int stored, const QList<int> &sessionIds) const;
    /// Je Sitzung {sid, name, work: ended|idle|unknown|busy, kind: shell|ssh|serial|plugin, agent, program,
    /// role, place, taskId, taskTitle, taskMore}. Namen, Programm und Titel sind fremder Text: eine Zeile,
    /// in der Länge begrenzt, als Klartext anzuzeigen. Unbekannte Sitzungen fehlen.
    Q_INVOKABLE QVariantList describe(const QList<int> &sessionIds) const;

signals:
    void sessionsChanged();
    void boardChanged();

private:
    closerule::Facts factsOf(const Session *s, const QVariantMap &task, QString *program) const;
    QVariantMap taskOf(int sessionId) const;
    QPointer<SessionModel> m_sessions;
    QPointer<TaskBoard> m_board;
};

}  // namespace qtmux
