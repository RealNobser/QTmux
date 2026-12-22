#include <QtTest>
#include <QTemporaryDir>

#include "HierarchyStore.h"
#include "ITerminalBackend.h"
#include "Session.h"
#include "SessionModel.h"

/// `SessionModel::membershipFor` (QTMUX-167, Stufe 2, Tranche 6): die nur lesende Auskunft für
/// Flyout und Toast. Echte Ablage im Temp-Ordner, Sitzungen ohne Prozess.
/// Rot, wenn die Auskunft eine falsche Sitzung, ein falsches Projekt oder eine Rolle meldet, die
/// nicht gesetzt ist, oder wenn eine Änderung am Aufbau kein Signal gibt.

namespace qtmux {

using hierarchy::NodeKind;
using hierarchy::NodeRef;
using hierarchy::Role;

namespace {
class NullBackend final : public ITerminalBackend {
public:
    bool start(int, int) override { setState(BackendState::Running); return true; }
    void write(const QByteArray &) override {}
    void resize(int, int) override {}
    void terminate() override { setState(BackendState::Closed); }
    qint64 processId() const override { return -1; }
};
}  // namespace

class TestSessionMembership : public QObject {
    Q_OBJECT

    static int addSession(SessionModel &m, const QString &uid)
    {
        m.setNextSessionUid(uid);
        const int row = m.createSerialSession(QStringLiteral("qtmux-test-kein-port"), 9600);
        auto *s = static_cast<Session *>(m.sessionAt(row));
        s->attachBackend(new NullBackend, Session::Type::Shell, 80, 24);
        s->start(80, 24);
        return s->id();
    }

private slots:
    void reportsProjectRoleAndFamily()
    {
        QTemporaryDir dir;
        HierarchyStore store(dir.filePath(QStringLiteral("h.json")));
        store.setSaveDelayMs(0);
        store.load();
        HierarchyStore::setInstance(&store);
        {
            SessionModel m;   // verbindet sich im Konstruktor mit der Ablage
            const int a = addSession(m, QStringLiteral("a0000000-0000-4000-8000-000000000001"));
            const int b = addSession(m, QStringLiteral("a0000000-0000-4000-8000-000000000002"));
            const int c = addSession(m, QStringLiteral("a0000000-0000-4000-8000-000000000003"));
            QVERIFY(m.membershipFor(a).isEmpty());
            QVERIFY(m.membershipFor(-1).isEmpty());

            QSignalSpy spy(&m, &SessionModel::membershipsChanged);
            QString why;
            QVERIFY2(store.upsertFamily({QStringLiteral("f1"), QStringLiteral("Messtechnik")}, &why), qPrintable(why));
            hierarchy::Project p;
            p.id = QStringLiteral("p1");
            p.name = QStringLiteral("Kalibrierung");
            p.shortName = QStringLiteral("KA");
            p.familyId = QStringLiteral("f1");
            QVERIFY2(store.upsertProject(p, &why), qPrintable(why));
            QVERIFY2(store.setMembership({QStringLiteral("a0000000-0000-4000-8000-000000000001"),
                                          NodeRef{NodeKind::Project, QStringLiteral("p1")}, Role::Worker, {}}, &why),
                     qPrintable(why));
            QVERIFY2(store.setMembership({QStringLiteral("a0000000-0000-4000-8000-000000000002"),
                                          NodeRef{NodeKind::Project, QStringLiteral("p1")}, Role::None, {}}, &why),
                     qPrintable(why));
            QVERIFY(spy.count() >= 1);

            const QVariantMap ma = m.membershipFor(a);
            QCOMPARE(ma.value("projectId").toString(), QStringLiteral("p1"));
            QCOMPARE(ma.value("projectName").toString(), QStringLiteral("Kalibrierung"));
            QCOMPARE(ma.value("familyName").toString(), QStringLiteral("Messtechnik"));
            QCOMPARE(ma.value("role").toString(), hierarchy::roleKey(Role::Worker));
            QVERIFY(!ma.value("roleName").toString().isEmpty());
            // Dieselbe Lesart für Seitenleiste und Übersicht (MembershipInfo.h, QTMUX-168).
            QCOMPARE(ma.value("nodeKind").toString(), QStringLiteral("project"));
            QCOMPARE(ma.value("nodeId").toString(), QStringLiteral("p1"));
            QCOMPARE(ma.value("familyId").toString(), QStringLiteral("f1"));

            // Ohne Rolle: Projekt ja, Rollenname leer (das Flyout zeigt dann nur das Projekt).
            const QVariantMap mb = m.membershipFor(b);
            QCOMPARE(mb.value("projectName").toString(), QStringLiteral("Kalibrierung"));
            QVERIFY(mb.value("roleName").toString().isEmpty());

            // Die dritte Sitzung gehört zu nichts.
            QVERIFY(m.membershipFor(c).isEmpty());

            spy.clear();
            QVERIFY(store.clearMembership(QStringLiteral("a0000000-0000-4000-8000-000000000001")));
            QVERIFY(spy.count() >= 1);
            QVERIFY(m.membershipFor(a).isEmpty());
        }
        HierarchyStore::setInstance(nullptr);
    }

    // Ohne Ablage (Tests, Bauten ohne Aufbau): leer, kein Absturz.
    void withoutStoreIsEmpty()
    {
        HierarchyStore::setInstance(nullptr);
        SessionModel m;
        const int a = addSession(m, QStringLiteral("a0000000-0000-4000-8000-00000000000a"));
        QVERIFY(m.membershipFor(a).isEmpty());
    }
};

}  // namespace qtmux

QTEST_MAIN(qtmux::TestSessionMembership)
#include "tst_sessionmembership.moc"
