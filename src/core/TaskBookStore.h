#pragma once

#include "SafeFileRead.h"
#include "TaskBook.h"

#include <QJsonObject>
#include <QHash>
#include <QJsonValue>
#include <QObject>
#include <QPointer>
#include <QString>

#include <functional>

class QTimer;

namespace qtmux {

class HierarchyStore;

/// Ablage des Auftragsbuchs (QTMUX-169, Stufe 4, Teil 2) in einer eigenen Datei des Profils
/// (`taskbook.json`), nach dem Muster von `HierarchyStore`:
/// - Lesen über `safefile::read` mit der Grenze des Buchs (`taskbook::limits::kMaxJsonBytes`).
/// - D5: Ein Buch, das sich nicht speichern lässt, nimmt keine Änderung an. Kaputt, fremd, aus
///   einer neueren Fassung, zu groß oder keine reguläre Datei: leeres Buch, jede Änderung wird
///   abgelehnt (`book-unavailable`), die Datei nie geschrieben. So beginnt die Zählung nie neu,
///   während das alte Buch daliegt. Scheitert ein Schreiben, wird ab dann abgelehnt, bis ein
///   erneuter Versuch gelingt (alle `retryDelayMs`). `problem()` sagt den Grund in einem Satz.
/// - D5: erst speichern, dann benachrichtigen. `noticesRaised` kommt erst nach gelungenem
///   Schreiben, auch für die Änderung, bei der es scheiterte (die bleibt im Speicher angenommen,
///   weil das verzögerte Schreiben erst danach davon weiß).
/// - Schreiben atomar (`QSaveFile`), verzögert, und beim Beenden (`saveNow`).
///
/// - J2: Was noch zuzustellen ist und was verloren ging (`Delivery`), steht in derselben Datei unter
///   `delivery`, begrenzt und mit eigener Fassung; fehlt es (Stand von vorher), beginnt es leer. Beim
///   Schreiben zählen die gerade entstandenen Notizen schon als vorgemerkt: Endet QTmux zwischen
///   Schreiben und Zustellen, kommt eine Notiz nach dem Start noch einmal, nie gar nicht.
///
/// Geändert wird das Buch nur über `assign`/`apply`; beide prüfen die Regeln des Buchs
/// (`taskbook::whoMay`, `stateAllows`). Gui-frei (QtCore).
struct Delivery {
    static constexpr int kVersion = 1;
    static constexpr int kMaxRecipients = 256;
    static constexpr int kMaxPerRecipient = 50;
    static constexpr int kMaxTasks = 2000;                 ///< Aufträge mit Verlusten
    static constexpr qint64 kMaxBytes = 1024 * 1024;       ///< zusätzlich zur Grenze des Buchs
    QHash<QString, QList<taskbook::Notice>> pending;       ///< je Empfänger, in Reihenfolge
    QHash<QString, QHash<QString, int>> lost;              ///< je Auftrag (`taskKey`) und Empfänger
    static QString taskKey(const taskbook::TaskRef &ref);
    bool operator==(const Delivery &) const = default;
};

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
    /// Nahm das Lesen verbotene Zeichen aus der Datei, der Satz dazu für den Menschen; leer = nein oder
    /// abgehakt. Vor dem nächsten Schreiben entsteht eine Sicherung.
    QString cleanedNotice() const { return m_cleanedNotice; }
    void dismissCleanedNotice();
    /// Darf die Datei geschrieben werden (gelesen oder nicht vorhanden)?
    bool writable() const { return m_state == LoadState::Loaded || m_state == LoadState::Missing; }
    /// D5: Nimmt das Buch Änderungen an? Nur, wenn es geschrieben werden darf und das letzte
    /// Schreiben nicht gescheitert ist.
    bool acceptsChanges() const { return writable() && m_lastWriteError.isEmpty(); }
    /// Warum nicht (ein Satz in der Sprache der App), sonst leer.
    QString problem() const;
    /// Wie `HierarchyStore::lockedAtLoad`.
    bool lockedAtLoad() const { return m_locked; }
    QString filePath() const { return m_path; }
    /// M4: War der Teil der Zustellung beim Laden nicht brauchbar, der Satz dazu (das Buch selbst ist
    /// geladen), bis der Mensch ihn abhakt.
    QString deliveryProblem() const { return m_deliveryProblem; }
    void dismissDeliveryProblem();
    /// {state, message, path, writable, acceptsChanges, problem, lastWriteError, dirty, open, total}
    QJsonObject status() const;

    const taskbook::Book &book() const { return m_book; }

    /// Zustand der Zustellung; geführt vom MCP-Server. Nach jeder Änderung `deliveryChanged()`.
    Delivery &delivery() { return m_delivery; }
    const Delivery &delivery() const { return m_delivery; }
    void deliveryChanged();

    taskbook::Result assign(const hierarchy::Hierarchy &h, const roleaccess::Caller &c,
                            const QString &recipientUid, const QString &title,
                            const QString &pointer, const taskbook::NumberOf &number = {},
                            const std::optional<taskbook::TaskRef> &partOf = std::nullopt);
    taskbook::Result apply(const hierarchy::Hierarchy &h, const roleaccess::Caller &c,
                           const taskbook::TaskRef &ref, taskbook::Op op,
                           const taskbook::OpArgs &args, const taskbook::NumberOf &number = {});

    /// D6: offene Aufträge nach einer Änderung der Prüfkette neu beurteilen (`Book::reevaluate`).
    /// Liefert, wie viele sich geändert haben. Nimmt das Buch nichts an (D5), geschieht nichts.
    /// Offene Aufträge ohne ihr Projekt werden zurückgezogen, auch Familien-Aufträge an dessen
    /// Coordinator, gleich ob es eben gelöscht wurde oder schon beim Laden fehlt (QTmux endete zwischen
    /// den beiden Dateien). Nur wenn der Aufbau nicht gelesen werden konnte, bleiben sie stehen.
    int reevaluate(const hierarchy::Hierarchy &h);
    /// Offene Aufträge, deren Projekt es nicht (mehr) gibt und die QTmux nicht selbst zurückziehen
    /// konnte. Im Regelfall leer; sonst zieht sie nur der Mensch zurück („Wartet auf Sie“).
    QList<taskbook::TaskRef> tasksWithoutProject() const;
    /// D6: bei jeder Änderung der Hierarchie neu beurteilen (und einmal sofort). Die Hierarchie
    /// ändert die Prüfkette nur auf Handgriff des Menschen; jede andere Änderung findet nichts.
    void followHierarchy(HierarchyStore *hs);

    void setSaveDelayMs(int ms) { m_saveDelayMs = ms; }
    void setRetryDelayMs(int ms) { m_retryDelayMs = ms; }
    bool dirty() const { return m_dirty; }
    bool saveNow();
    QString lastWriteError() const { return m_lastWriteError; }

    /// Test-Nähte: Uhr und Schreiben.
    void setClockForTest(std::function<qint64()> c) { m_clockForTest = std::move(c); }
    void setReaderForTest(const safefile::Reader &r) { m_reader = r; }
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
    /// Benachrichtigungen gelungener Handgriffe, gleich wer sie tat (MCP oder der Mensch an der
    /// Oberfläche), erst nachdem sie gespeichert sind (D5). Zugestellt werden sie vom MCP-Server
    /// (`McpServer::watchTasks`).
    void noticesRaised(const QList<taskbook::Notice> &notices);

private:
    qint64 now() const;
    void touch();
    void scheduleSave();
    QByteArray encodeDelivery() const;
    bool decodeDelivery(const QJsonValue &v);
    void releaseHeld();
    QList<taskbook::TaskRef> tasksWithoutProject(const hierarchy::Hierarchy &h) const;
    void withdrawWithoutProject(const hierarchy::Hierarchy &h, QList<taskbook::TaskRef> *changed);
    taskbook::Result unavailable() const;

    QString m_path;
    taskbook::Book m_book;
    Delivery m_delivery;
    QString m_deliveryProblem;
    QByteArray m_savedDelivery;   ///< wie zuletzt geschrieben
    LoadState m_state = LoadState::NotLoaded;
    bool m_locked = false;
    safefile::Reader m_reader = safefile::read;
    QString m_message;
    QString m_lastWriteError;
    bool m_dirty = false;
    /// Gelesen aus einer älteren Fassung oder beim Lesen bereinigt: Vor dem ersten Schreiben kommt eine Sicherung.
    bool m_backupFirst = false;
    QString m_cleanedNotice;
    int m_saveDelayMs = 2000;
    int m_retryDelayMs = 5000;
    QTimer *m_saveTimer = nullptr;
    QTimer *m_retryTimer = nullptr;
    QList<taskbook::Notice> m_held;   // D5: bis zum gelungenen Schreiben
    QPointer<HierarchyStore> m_follow;   // D6
    std::optional<hierarchy::Hierarchy> m_judgedBy;   // Aufbau der letzten Neubeurteilung
    QHash<QString, hierarchy::Hierarchy> m_lastWith;   // je verschwundenem Projekt der letzte Aufbau mit ihm
    bool m_reevaluatePending = false;    // eine Neubeurteilung wartet, bis das Buch wieder annimmt
    std::function<qint64()> m_clockForTest;
    std::function<bool(const QString &, const QByteArray &, QString *)> m_writerForTest;
};

}  // namespace qtmux
