#include "HierarchyStore.h"

#include "FileBackup.h"

#include "SafeFileRead.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QtDebug>

namespace qtmux {

// Übersetzung: Alle Texte stehen in Memberfunktionen und nutzen `HierarchyStore::tr` (Q_OBJECT),
// Kontext `qtmux::HierarchyStore` wie im Katalog. Wächter: `tests/tst_coretranslations.cpp`.

namespace {

HierarchyStore *&instanceSlot()
{
    static HierarchyStore *s = nullptr;
    return s;
}

QString stateKey(HierarchyStore::LoadState s)
{
    switch (s) {
    case HierarchyStore::LoadState::NotLoaded: return QStringLiteral("not-loaded");
    case HierarchyStore::LoadState::Missing: return QStringLiteral("missing");
    case HierarchyStore::LoadState::Loaded: return QStringLiteral("loaded");
    case HierarchyStore::LoadState::Unreadable: return QStringLiteral("unreadable");
    case HierarchyStore::LoadState::Refused: return QStringLiteral("refused");
    }
    return {};
}

}  // namespace

HierarchyStore::HierarchyStore(const QString &filePath, const QString &auditPath,
                               roleaudit::AuditLog::Limits auditLimits, QObject *parent)
    : QObject(parent), m_path(filePath),
      m_audit(std::make_unique<roleaudit::AuditLog>(auditPath, auditLimits))
{
    m_saveTimer = new QTimer(this);
    m_saveTimer->setSingleShot(true);
    connect(m_saveTimer, &QTimer::timeout, this, [this] { saveNow(); });
    m_auditTimer = new QTimer(this);
    m_auditTimer->setSingleShot(true);
    connect(m_auditTimer, &QTimer::timeout, this, [this] {
        m_audit->flush(QDateTime::currentMSecsSinceEpoch());
        scheduleAuditFlush();
    });
    reloadSettings();
}

HierarchyStore::~HierarchyStore()
{
    if (instanceSlot() == this) instanceSlot() = nullptr;
    if (m_audit) m_audit->flush(QDateTime::currentMSecsSinceEpoch(), true);
}

HierarchyStore *HierarchyStore::instance() { return instanceSlot(); }

QString HierarchyStore::profileFilePath(const QString &fileName)
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QLatin1Char('/') + fileName;
}
void HierarchyStore::setInstance(HierarchyStore *store) { instanceSlot() = store; }

void HierarchyStore::load()
{
    m_h = hierarchy::Hierarchy();
    m_dirty = false;
    m_backupFirst = false;
    m_cleanedNotice.clear();
    m_message.clear();
    m_locked = false;
    m_replaced = false;
    m_problemKey.clear();
    m_emptyIsTrue = false;
    const QFileInfo fi(m_path);
    if (!fi.exists() && !fi.isSymLink()) {
        m_state = LoadState::Missing;
        m_emptyIsTrue = true;
        return;
    }
    // Keine reguläre Datei (Verzeichnis, FIFO, Gerät, verwaister Link): nicht lesen und nie
    // ersetzen. Ein QSaveFile an dieser Stelle verdrängte, was immer dort liegt.
    if (!fi.isFile()) {
        m_state = LoadState::Refused;
        m_problemKey = QStringLiteral("not-a-file");
        m_message = tr("„%1“ ist keine reguläre Datei. QTmux arbeitet ohne gespeicherten Aufbau "
                       "und schreibt diese Datei nicht.").arg(m_path);
        qWarning("QTmux: %s", qPrintable(m_message));
        return;
    }
    const safefile::Result rd = safefile::readWaiting(m_path, hierarchy::limits::kMaxReadBytes, m_reader);
    if (!rd.ok) {
        m_locked = rd.busy;
        m_problemKey = rd.busy ? QStringLiteral("locked")
                     : fi.size() > hierarchy::limits::kMaxReadBytes ? QStringLiteral("too-large") : QStringLiteral("no-access");
        // Zu groß oder nicht lesbar: Was nicht gelesen ist, darf nicht überschrieben werden.
        m_state = LoadState::Refused;
        m_message = tr("Der gespeicherte Aufbau wurde nicht gelesen: %1 QTmux schreibt die "
                       "Datei in dieser Laufzeit nicht.").arg(rd.error);
        qWarning("QTmux: %s", qPrintable(m_message));
        return;
    }
    hierarchy::Hierarchy h;
    const hierarchy::LoadResult lr = hierarchy::Hierarchy::fromJson(rd.data, &h);
    switch (lr.overwrite()) {
    case hierarchy::LoadResult::Overwrite::Allowed:
        m_h = h;
        m_state = lr.ok() ? LoadState::Loaded : LoadState::Missing;
        if (!lr.ok()) m_problemKey = QStringLiteral("empty");
        m_emptyIsTrue = lr.ok();   // eine Datei ohne Inhalt kann ein verlorener Aufbau sein
        // Umgestellt wird mit dem nächsten Schreiben, nicht beim Lesen: Wer nur startet und beendet,
        // behält die alte Datei. Ohne Projekte gibt es nichts umzustellen.
        m_backupFirst = lr.ok() && ((lr.version < hierarchy::kFormatVersion && !h.projects().isEmpty()) || lr.cleaned > 0);
        if (lr.ok() && lr.cleaned > 0) {
            m_cleanedNotice = tr("Im gespeicherten Aufbau standen unzulässige Zeichen; QTmux hat sie beim Lesen entfernt "
                                 "(betroffene Angaben: %1). Namen, die dadurch gleich hießen, tragen jetzt eine Zahl. Vor dem nächsten "
                                 "Speichern entsteht eine Sicherung der Datei.").arg(lr.cleaned);
            qWarning("QTmux: %s", qPrintable(m_cleanedNotice));
        }
        return;
    case hierarchy::LoadResult::Overwrite::AfterBackup:
        m_state = LoadState::Unreadable;
        m_problemKey = QStringLiteral("damaged");
        m_message = tr("Der gespeicherte Aufbau ist nicht lesbar (%1). QTmux arbeitet ohne ihn "
                       "und legt vor dem ersten Schreiben eine Sicherung an.").arg(lr.message);
        qWarning("QTmux: %s", qPrintable(m_message));
        return;
    case hierarchy::LoadResult::Overwrite::Never:
        m_state = LoadState::Refused;
        m_problemKey = lr.error == hierarchy::LoadResult::Error::NewerVersion ? QStringLiteral("newer") : QStringLiteral("too-large");
        m_message = tr("Der gespeicherte Aufbau wird nicht verwendet (%1). QTmux schreibt die "
                       "Datei in dieser Laufzeit nicht.").arg(lr.message);
        qWarning("QTmux: %s", qPrintable(m_message));
        return;
    }
}

bool HierarchyStore::structureUnknown() const
{
    return m_state == LoadState::Refused || (!m_problemKey.isEmpty() && (!m_replaced || !roleenforce::hasSetup(m_h)));
}

QJsonObject HierarchyStore::status() const
{
    return QJsonObject{{"state", stateKey(m_state)},
                       {"message", m_message},
                       {"path", m_path},
                       {"writable", writable()},
                       {"backup", m_backupPath},
                       {"cleanedNotice", m_cleanedNotice},
                       {"lastWriteError", m_lastWriteError},
                       {"dirty", m_dirty},
                       {"checkMode", roleaudit::modeKey(m_mode)},
                       {"unknownCaller", roleenforce::unknownCallerKey(m_unknownCaller)}};
}

void HierarchyStore::touch()
{
    m_dirty = true;
    ++m_revision;
    emit changed();
    if (!writable()) return;
    if (m_saveDelayMs <= 0) {
        saveNow();
        return;
    }
    m_saveTimer->start(m_saveDelayMs);
}

bool HierarchyStore::upsertFamily(const hierarchy::Family &f, QString *why)
{
    if (!m_h.upsertFamily(f, why)) return false;
    touch();
    return true;
}

bool HierarchyStore::upsertProject(const hierarchy::Project &p, QString *why)
{
    if (!m_h.upsertProject(p, why)) return false;
    touch();
    return true;
}

bool HierarchyStore::removeProject(const QString &id)
{
    if (!m_h.removeProject(id)) return false;
    touch();
    return true;
}

bool HierarchyStore::removeFamily(const QString &id)
{
    if (!m_h.removeFamily(id)) return false;
    touch();
    return true;
}

bool HierarchyStore::setMembership(const hierarchy::Membership &m, QString *why)
{
    if (!m_h.setMembership(m, why)) return false;
    touch();
    return true;
}

bool HierarchyStore::clearMembership(const QString &sessionUid)
{
    if (!m_h.clearMembership(sessionUid)) return false;
    touch();
    return true;
}

void HierarchyStore::replace(const hierarchy::Hierarchy &h)
{
    m_h = h;
    touch();
}

void HierarchyStore::sessionClosed(const QString &sessionUid)
{
    if (sessionUid.isEmpty()) return;
    m_expectStart.remove(sessionUid);
    if (!m_ledger.isEmpty()) {
        m_ledger.forget(sessionUid);
        emit briefStateChanged(sessionUid);
    }
    if (!m_h.membershipOf(sessionUid)) return;
    clearMembership(sessionUid);
}

void HierarchyStore::noteBrief(const QString &sessionUid, rolebrief::Way way, bool ok,
                               const QString &text, const QString &via, const QString &detail)
{
    if (sessionUid.isEmpty() || text.isEmpty()) return;
    const QString basis = rolebrief::basisFor(m_h, sessionUid);
    if (basis.isEmpty()) return;
    m_ledger.note(sessionUid, way, ok, QDateTime::currentMSecsSinceEpoch(), basis, via, detail);
    if (ok) m_expectStart.remove(sessionUid);
    emit briefStateChanged(sessionUid);
}

rolebrief::State HierarchyStore::briefState(const QString &sessionUid) const
{
    return m_ledger.state(sessionUid, rolebrief::basisFor(m_h, sessionUid));
}

QJsonObject HierarchyStore::briefStateJson(const QString &sessionUid) const
{
    return m_ledger.toJson(sessionUid, rolebrief::basisFor(m_h, sessionUid));
}

bool HierarchyStore::makeBackup()
{
    if (!m_backupPath.isEmpty()) return true;
    QString wanted;
    const QString target = filebackup::makeCopy(m_path, &wanted);
    if (target.isEmpty() && wanted.isEmpty()) return true;   // nichts zu sichern
    if (target.isEmpty()) {
        m_lastWriteError = tr("Die Sicherung „%1“ ließ sich nicht anlegen; der Aufbau wird "
                              "nicht gespeichert.").arg(wanted);
        return false;
    }
    m_backupPath = target;
    qWarning("QTmux: Sicherung des Aufbaus angelegt: %s", qPrintable(target));
    return true;
}

void HierarchyStore::dismissCleanedNotice()
{
    if (m_cleanedNotice.isEmpty()) return;
    m_cleanedNotice.clear();
    touch();   // schreibt die bereinigte Fassung (nach der Sicherung); sonst käme der Satz beim nächsten Start wieder
}

bool HierarchyStore::saveNow()
{
    m_saveTimer->stop();
    if (!m_dirty) return true;
    if (!writeOut(m_h.toJson())) return false;
    m_dirty = false;
    return true;
}

bool HierarchyStore::commit(const hierarchy::Hierarchy &h, QString *why)
{
    // Erst schreiben, dann gilt es: Scheitert das Schreiben, hat niemand einen Stand gesehen, der
    // gleich wieder verschwindet (Briefe, Neubeurteilung und Oberfläche hängen an `changed`).
    m_saveTimer->stop();
    if (!writeOut(h.toJson())) {
        if (why) *why = m_lastWriteError.isEmpty() ? m_message : m_lastWriteError;
        if (m_dirty && writable()) m_saveTimer->start(m_saveDelayMs);
        return false;
    }
    m_h = h;
    m_dirty = false;
    ++m_revision;
    emit changed();
    return true;
}

namespace {
bool hasNothing(const hierarchy::Hierarchy &h)
{
    return h.families().isEmpty() && h.projects().isEmpty() && !h.hasMemberships();
}
}  // namespace

bool HierarchyStore::enforcesFirstSetup() const
{
    if (!m_switchable || !m_emptyIsTrue || !hasNothing(m_h)) return false;
    const QSettings s;
    return s.status() == QSettings::NoError && !s.contains(QLatin1String(roleaudit::kSettingKey));
}

bool HierarchyStore::commitSetup(const hierarchy::Hierarchy &h, QString *why)
{
    const bool first = enforcesFirstSetup() && !hasNothing(h);
    m_firstSetup = false;
    if (!first) return commit(h, why);
    // Erst die Stufe, dann der Aufbau: Kein Augenblick, in dem er gilt und die Stufe noch nicht. Wer an
    // `changed` hängt (Rollenbriefe), liest schon die neue.
    QSettings s;
    const auto back = [&s] {
        s.remove(QLatin1String(roleaudit::kSettingKey));
        s.sync();
    };
    s.setValue(QLatin1String(roleaudit::kSettingKey), roleaudit::modeKey(roleaudit::Mode::Enforce));
    s.sync();
    if (s.status() != QSettings::NoError) {
        back();
        if (why) *why = tr("Die Einstellung ließ sich nicht speichern.");
        return false;
    }
    const roleaudit::Mode before = std::exchange(m_mode, roleaudit::Mode::Enforce);
    if (!commit(h, why)) {
        m_mode = before;
        back();
        return false;
    }
    m_firstSetup = true;
    emit rightsChanged();
    return true;
}

void HierarchyStore::revertFirstSetup()
{
    if (!m_firstSetup || !hasNothing(m_h)) return;
    m_firstSetup = false;
    QSettings s;
    s.remove(QLatin1String(roleaudit::kSettingKey));
    s.sync();
    reloadSettings();
    emit rightsChanged();
}

bool HierarchyStore::writeOut(const QByteArray &data)
{
    if (!writable()) return false;
    if ((m_state == LoadState::Unreadable || m_backupFirst) && !makeBackup()) {
        qWarning("QTmux: %s", qPrintable(m_lastWriteError));
        emit saveFailed(m_lastWriteError);
        return false;
    }
    QString err;
    bool ok = false;
    if (m_writerForTest) {
        ok = m_writerForTest(m_path, data, &err);
    } else {
        QDir().mkpath(QFileInfo(m_path).absolutePath());
        QSaveFile f(m_path);
        if (!f.open(QIODevice::WriteOnly)) {
            err = f.errorString();
        } else if (f.write(data) != data.size()) {
            err = f.errorString();
            f.cancelWriting();
        } else if (!f.commit()) {
            err = f.errorString();
        } else {
            ok = true;
        }
    }
    if (!ok) {
        m_lastWriteError = tr("Der Aufbau ließ sich nicht speichern: %1").arg(err);
        qWarning("QTmux: %s", qPrintable(m_lastWriteError));
        emit saveFailed(m_lastWriteError);
        return false;
    }
    m_lastWriteError.clear();
    m_dirty = false;
    m_replaced = true;
    m_backupFirst = false;
    return true;
}

void HierarchyStore::reloadSettings()
{
    QSettings s;
    m_mode = roleenforce::effectiveMode(roleaudit::modeFromKey(s.value(QLatin1String(roleaudit::kSettingKey)).toString()));
    m_unknownCaller =
        roleenforce::unknownCallerFromKey(s.value(QLatin1String(roleenforce::kUnknownCallerKey)).toString());
}

bool HierarchyStore::saveRights(roleaudit::Mode m, roleenforce::UnknownCaller u, QString *why)
{
    QSettings s;
    const QVariant oldMode = s.value(QLatin1String(roleaudit::kSettingKey));
    const QVariant oldUnknown = s.value(QLatin1String(roleenforce::kUnknownCallerKey));
    if (oldMode.isValid() || m != m_mode) s.setValue(QLatin1String(roleaudit::kSettingKey), roleaudit::modeKey(m));
    s.setValue(QLatin1String(roleenforce::kUnknownCallerKey), roleenforce::unknownCallerKey(u));
    s.sync();
    if (s.status() != QSettings::NoError) {
        const auto back = [&s](const char *key, const QVariant &v) {
            if (v.isValid()) s.setValue(QLatin1String(key), v);
            else s.remove(QLatin1String(key));
        };
        back(roleaudit::kSettingKey, oldMode);
        back(roleenforce::kUnknownCallerKey, oldUnknown);
        if (why) *why = tr("Die Einstellung ließ sich nicht speichern.");
        return false;
    }
    if (m != m_mode) m_firstSetup = false;   // jetzt hat der Mensch gewählt
    if (m == m_mode && u == m_unknownCaller) return true;
    m_mode = m;
    m_unknownCaller = u;
    emit rightsChanged();
    return true;
}

void HierarchyStore::recordAudit(const QList<roleaudit::Entry> &entries)
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    for (roleaudit::Entry e : entries) {
        e.enforced = e.enforced || m_mode == roleaudit::Mode::Enforce;
        m_audit->record(e, now);
    }
    scheduleAuditFlush();
}

void HierarchyStore::scheduleAuditFlush()
{
    if (!m_audit->hasPending()) return;
    if (!m_auditTimer->isActive())
        m_auditTimer->start(static_cast<int>(m_audit->limits().mergeWindowMs) + 200);
}

}  // namespace qtmux
