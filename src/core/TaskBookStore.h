#pragma once

#include "TaskBook.h"

#include <QJsonObject>
#include <QObject>
#include <QString>

#include <functional>

class QTimer;

namespace qtmux {

/// Ablage des Auftragsbuchs (QTMUX-169, Stufe 4, Teil 2) in einer eigenen Datei des Profils
/// (`taskbook.json`), nach dem Muster von `HierarchyStore`:
/// - Lesen über `safefile::read` mit der Grenze des Buchs (`taskbook::limits::kMaxJsonBytes`).
/// - Kaputt oder fremd: mit leerem Buch weiter, vor dem ersten Schreiben eine Sicherung
///   `<datei>.bak-<zeitmarke>`, die nie überschrieben wird; scheitert sie, wird nicht
///   geschrieben.
/// - Neuere Fassung, zu groß, keine reguläre Datei: leeres Buch, in dieser Laufzeit NIE
///   schreiben (sonst gingen Aufträge einer neueren Fassung verloren).
/// - Schreiben atomar (`QSaveFile`), verzögert, und beim Beenden (`saveNow`).
///
/// Geändert wird das Buch nur über `assign`/`apply`; beide prüfen die Regeln des Buchs
/// (`taskbook::whoMay`, `stateAllows`). Gui-frei (QtCore).
class TaskBookStore : public QObject {
    Q_OBJECT
public:
    enum class LoadState { NotLoaded, Missing, Loaded, Unreadable, Refused };
    Q_ENUM(LoadState)

    explicit TaskBookStore(const QString &filePath, QObject *parent = nullptr);
    ~TaskBookStore() override;

    static QString fileName() { return QStringLiteral("taskbook.json"); }
    static TaskBookStore *instance();
    static void setInstance(TaskBookStore *store);

    void load();
    LoadState loadState() const { return m_state; }
    bool writable() const { return m_state != LoadState::Refused; }
    QString filePath() const { return m_path; }
    QString backupPath() const { return m_backupPath; }
    /// {state, message, path, writable, backup, lastWriteError, dirty, open, total}
    QJsonObject status() const;

    const taskbook::Book &book() const { return m_book; }

    taskbook::Result assign(const hierarchy::Hierarchy &h, const roleaccess::Caller &c,
                            const QString &recipientUid, const QString &title,
                            const QString &pointer, const taskbook::NumberOf &number = {},
                            const std::optional<taskbook::TaskRef> &partOf = std::nullopt);
    taskbook::Result apply(const hierarchy::Hierarchy &h, const roleaccess::Caller &c,
                           const taskbook::TaskRef &ref, taskbook::Op op,
                           const taskbook::OpArgs &args, const taskbook::NumberOf &number = {});

    void setSaveDelayMs(int ms) { m_saveDelayMs = ms; }
    bool dirty() const { return m_dirty; }
    bool saveNow();
    QString lastWriteError() const { return m_lastWriteError; }

    /// Test-Nähte: Uhr und Schreiben.
    void setClockForTest(std::function<qint64()> c) { m_clockForTest = std::move(c); }
    void setWriterForTest(std::function<bool(const QString &, const QByteArray &, QString *)> w)
    {
        m_writerForTest = std::move(w);
    }
    void setMaxBytesForTest(qint64 n) { m_book.setMaxBytesForTest(n); }

signals:
    /// Ein Auftrag hat sich geändert (vergeben, gemeldet, beurteilt …).
    void taskChanged(const QString &nodeKey, int number);
    void changed();
    void saveFailed(const QString &reason);
    /// Benachrichtigungen eines gelungenen Handgriffs, gleich wer ihn tat (MCP oder der Mensch
    /// an der Oberfläche). Zugestellt werden sie vom MCP-Server (`McpServer::watchTasks`).
    void noticesRaised(const QList<taskbook::Notice> &notices);

private:
    qint64 now() const;
    void touch();
    bool makeBackup();

    QString m_path;
    taskbook::Book m_book;
    LoadState m_state = LoadState::NotLoaded;
    QString m_message;
    QString m_backupPath;
    QString m_lastWriteError;
    bool m_dirty = false;
    int m_saveDelayMs = 2000;
    QTimer *m_saveTimer = nullptr;
    std::function<qint64()> m_clockForTest;
    std::function<bool(const QString &, const QByteArray &, QString *)> m_writerForTest;
};

}  // namespace qtmux
