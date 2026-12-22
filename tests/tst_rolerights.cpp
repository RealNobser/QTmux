#include <QtTest>
#include "TestSpeaks.h"
#include <QDir>
#include <QFile>
#include <QSettings>
#include <QTemporaryDir>

#include "HierarchyStore.h"
#include "RoleRights.h"

/// Schalter „Rechte durchsetzen“ (QTMUX-169): wirkt sofort und übersteht den Neustart; die Auskunft
/// zählt Aufrufe aus dem Protokoll und nennt keine Sitzung.
namespace qtmux {

using namespace hierarchy;
using roleaudit::Entry;
using roleaudit::Mode;

class TestRoleRights : public QObject {
    Q_OBJECT

    QTemporaryDir m_dir;

    struct Rig {
        QTemporaryDir dir;
        HierarchyStore store;
        RoleRights rights;
        explicit Rig(roleaudit::AuditLimits limits = {})
            : store(dir.filePath(QStringLiteral("h.json")), dir.filePath(QStringLiteral("a.jsonl")), limits)
        {
            store.setSaveDelayMs(0);
            store.load();
            rights.m_storeForTest = &store;
            rights.follow();
        }
        /// Ein Eintrag, der schon in der Datei steht.
        void logged(const char *uid, const char *role, const char *tool, qint64 ms, int target = 0, const char *kind = "session")
        {
            store.audit().record(entry(uid, role, tool, target, kind), ms);
            store.audit().flush(ms, true);
        }
        static Entry entry(const char *uid, const char *role, const char *tool, int target = 0, const char *kind = "session")
        {
            Entry e;
            e.tool = QString::fromLatin1(tool);
            e.callerUid = QString::fromLatin1(uid);
            e.callerRole = QString::fromLatin1(role);
            e.targetKind = QString::fromLatin1(kind);
            e.targetUid = QStringLiteral("ziel-%1").arg(target);
            return e;
        }
    };
    static QVariantMap row(const QVariantMap &r, int i) { return r.value("rows").toList().value(i).toMap(); }
    static qint64 ago(double days) { return QDateTime::currentMSecsSinceEpoch() - qint64(days * 86400000.0); }

private slots:
    void initTestCase()
    {
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_dir.path());
        QCoreApplication::setOrganizationName(QStringLiteral("qtmux-test"));
        QCoreApplication::setApplicationName(QStringLiteral("rolerights"));
    }
    void init() { QSettings().clear(); }

    void switchActsAtOnceAndSurvives()
    {
        Rig rig;
        QVERIFY(!rig.rights.enforcing());
        QCOMPARE(rig.rights.unknownCaller(), QStringLiteral("allow"));
        QSignalSpy changed(&rig.rights, &RoleRights::changed);
        QCOMPARE(rig.rights.setUnknownCaller("read"), QString());
        QCOMPARE(rig.store.unknownCaller(), roleenforce::UnknownCaller::Read);
        QVERIFY(!rig.rights.setUnknownCaller("alles").isEmpty());
        QCOMPARE(changed.count(), 1);
        if (!rig.rights.switchable()) {   // Windows
            QVERIFY(!rig.rights.setEnforcing(true).isEmpty());
            QCOMPARE(rig.store.checkMode(), Mode::Log);
            return;
        }
        QCOMPARE(rig.rights.setEnforcing(true), QString());
        QCOMPARE(rig.store.checkMode(), Mode::Enforce);   // ohne Neustart
        QCOMPARE(changed.count(), 2);
        Rig again;                                        // liest dieselben Einstellungen
        QVERIFY(again.rights.enforcing());
        QCOMPARE(again.rights.unknownCaller(), QStringLiteral("read"));
        QCOMPARE(rig.rights.setEnforcing(false), QString());
        QCOMPARE(rig.store.checkMode(), Mode::Log);       // aus heißt: weiter protokollieren
    }

    /// Unter Windows bleibt „ein“ gesperrt, bis die Zuordnung belegt ist; „aus“ geht immer.
    void windowsCannotSwitchOnYet()
    {
        Rig rig;
        rig.rights.m_windowsForTest = true;
        QVERIFY(!rig.rights.switchable());
        QCOMPARE(rig.rights.setEnforcing(true), rig.rights.unavailableText());
        QVERIFY(!rig.rights.unavailableText().isEmpty());
        QCOMPARE(rig.store.checkMode(), Mode::Log);
        rig.store.setCheckMode(Mode::Enforce);   // von Hand in den Einstellungen
        QCOMPARE(rig.rights.setEnforcing(false), QString());
        QCOMPARE(rig.store.checkMode(), Mode::Log);
    }

    void levelsNameEveryStep()
    {
        const Rig rig;
        QStringList keys;
        for (const QVariant &v : rig.rights.unknownCallerLevels()) {
            keys << v.toMap().value("key").toString();
            QVERIFY(!v.toMap().value("label").toString().isEmpty() && !v.toMap().value("text").toString().isEmpty());
        }
        QCOMPARE(keys, (QStringList{"allow", "read", "deny"}));
    }

    void refusalsCountCallsPerRoleAndTool()
    {
        Rig rig;
        QVariantMap r = rig.rights.refusals();
        QVERIFY(r.value("rows").toList().isEmpty() && !r.value("complete").toBool() && !r.value("hasSetup").toBool());
        QVERIFY(!r.value("since").toDateTime().isValid());   // leer: nichts ist belegt
        // Ein Aufruf mit zwei verbotenen Zielen zählt einmal, zwei Sitzungen derselben Rolle zusammen.
        const qint64 t = ago(2);
        rig.store.audit().record(Rig::entry("geheim-1", "worker", "send_text", 1), t);
        rig.store.audit().record(Rig::entry("geheim-1", "worker", "send_text", 2), t);
        rig.store.audit().flush(t, true);
        rig.logged("geheim-2", "worker", "send_text", ago(1));
        rig.logged("geheim-3", "tester", "close_session", ago(3));
        rig.logged("geheim-1", "worker", "close_session", ago(8));             // außerhalb
        rig.logged("geheim-1", "worker", "list_sessions", ago(1), 0, "all-sessions");   // gekürzt, nicht abgelehnt
        rig.store.setCheckMode(Mode::Enforce);
        rig.store.recordAudit({Rig::entry("geheim-1", "worker", "send_text")});   // jetzt, noch nicht geschrieben
        r = rig.rights.refusals();
        QCOMPARE(r.value("rows").toList().size(), 2);
        QCOMPARE(row(r, 0).value("tool").toString(), QStringLiteral("send_text"));
        QCOMPARE(row(r, 0).value("role").toString(), QStringLiteral("worker"));
        QCOMPARE(row(r, 0).value("wouldRefuse").toInt(), 2);
        QCOMPARE(row(r, 0).value("refused").toInt(), 1);
        QVERIFY(row(r, 0).value("last").toDateTime().secsTo(QDateTime::currentDateTime()) < 60);
        QCOMPARE(row(r, 1).value("tool").toString(), QStringLiteral("close_session"));
        QCOMPARE(row(r, 1).value("role").toString(), QStringLiteral("tester"));
        QCOMPARE(rig.rights.refusals(30).value("rows").toList().size(), 3);
        QVERIFY(!QString::fromUtf8(QJsonDocument::fromVariant(r).toJson()).contains(QStringLiteral("geheim")));
        QVERIFY(!QString::fromUtf8(QJsonDocument::fromVariant(r).toJson()).contains(QStringLiteral("ziel-")));
    }

    /// Läuft das Protokoll erst seit gestern, behauptet die Auskunft keine sieben Tage.
    void youngLogClaimsNoWeek()
    {
        Rig rig;
        rig.logged("u", "worker", "send_text", ago(1));
        QVariantMap r = rig.rights.refusals();
        QVERIFY(!r.value("complete").toBool());
        QVERIFY(std::abs(r.value("since").toDateTime().secsTo(QDateTime::currentDateTime()) - 86400) < 60);
        QVERIFY(rig.rights.refusals(1).value("days").toInt() == 1);
        Rig old;
        old.logged("u", "worker", "send_text", ago(8));
        old.logged("u", "worker", "send_text", ago(1));
        r = old.rights.refusals();
        QVERIFY(r.value("complete").toBool());
        QVERIFY(std::abs(r.value("since").toDateTime().secsTo(QDateTime::currentDateTime()) - 7 * 86400) < 3700);   // Zeitumstellung
    }

    /// Ein gespeichertes „durchsetzen“ wirkt nicht, wo es sich nicht einschalten lässt.
    void storedEnforceDoesNotActWhereItCannotBeSwitchedOn()
    {
        QCOMPARE(roleenforce::effectiveMode(Mode::Enforce, false), Mode::Log);
        QCOMPARE(roleenforce::effectiveMode(Mode::Enforce, true), Mode::Enforce);
        QCOMPARE(roleenforce::effectiveMode(Mode::Off, false), Mode::Off);
        QSettings().setValue(QLatin1String(roleaudit::kSettingKey), "enforce");
        const Rig rig;   // liest die Einstellung wie beim Start
        QCOMPARE(rig.rights.enforcing(), rig.rights.switchable());
        QCOMPARE(rig.rights.unavailableText().isEmpty(), rig.rights.switchable());
    }

    /// Dauer am vollen Protokoll (Messwert im Lauf; die Grenze ist nur ein Netz gegen Ausreißer).
    void fullLogIsReadQuickly()
    {
        Rig rig;
        const qint64 start = ago(6);
        const QString path = rig.store.audit().filePath(), older = path + QStringLiteral(".1");
        for (int i = 0; i < 40000; ++i) {
            rig.store.audit().record(Rig::entry("sitzung-kennung-0123456789", "worker", "send_text", i), start + i);
            if (i % 200) continue;
            rig.store.audit().flush(start + i, true);
            if (QFileInfo::exists(older) && QFileInfo(path).size() > 900000) break;
        }
        const qint64 size = QFileInfo(path).size() + QFileInfo(older).size();
        QVERIFY(size > 1500000);
        QElapsedTimer t;
        t.start();
        const QVariantMap r = rig.rights.refusals();
        qInfo("refusals: %lld Bytes in %lld ms", size, t.elapsed());
        QVERIFY(!r.value("rows").toList().isEmpty());
        QVERIFY(t.elapsed() < 5000);
    }

    /// Ist das Protokoll voll und reicht nicht so weit zurück, sagt es die Auskunft.
    void refusalsSayHowFarTheyReach()
    {
        roleaudit::AuditLimits small;
        small.maxFileBytes = 2000;
        Rig rig(small);
        for (int i = 0; i < 40; ++i) rig.logged("u", "worker", "send_text", ago(5) + i * 60000);
        const QVariantMap r = rig.rights.refusals();
        QVERIFY(!r.value("complete").toBool());
        QVERIFY(r.value("since").toDateTime() > QDateTime::currentDateTime().addDays(-6));
        const int n = row(r, 0).value("wouldRefuse").toInt();
        QVERIFY(n > 0 && n < 40);
    }

    /// Eine von Hand veränderte oder kaputte Datei bringt keine fremden Namen in die Liste.
    void damagedLogIsHarmless()
    {
        Rig rig;
        rig.logged("u", "worker", "send_text", ago(1));
        QFile f(rig.store.audit().filePath());
        QVERIFY(f.open(QIODevice::Append));
        const QByteArray now = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs).toLatin1();
        f.write("{kaputt\n\n[1]\n{\"tool\":\"<b>x</b>\",\"caller\":{\"role\":\"<i>\"},\"first\":\"" + now + "\",\"last\":\"" + now
                + "\",\"count\":-5}\n");
        f.close();
        const QVariantMap r = rig.rights.refusals();
        QCOMPARE(r.value("rows").toList().size(), 2);
        for (const QVariant &v : r.value("rows").toList()) {
            QVERIFY(!v.toMap().value("tool").toString().contains(QLatin1Char('<')));
            QVERIFY(!v.toMap().value("role").toString().contains(QLatin1Char('<')));
            QCOMPARE(v.toMap().value("wouldRefuse").toInt(), 1);
        }
        // Keine reguläre Datei: gesagt, nicht gelesen.
        QVERIFY(QFile::remove(rig.store.audit().filePath()));
        QVERIFY(QDir().mkpath(rig.store.audit().filePath()));
        const QVariantMap bad = rig.rights.refusals();
        QVERIFY(!bad.value("error").toString().isEmpty() && !bad.value("complete").toBool());
    }
};

}  // namespace qtmux

QTEST_GUILESS_MAIN(qtmux::TestRoleRights)
#include "tst_rolerights.moc"
