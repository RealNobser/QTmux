#include <QtTest>
#include <QAbstractItemModelTester>
#include <QSignalSpy>
#include <QTemporaryDir>

#include "HierarchyStore.h"
#include "ITerminalBackend.h"
#include "Session.h"
#include "SessionModel.h"
#include "SidebarModel.h"
#include "Window.h"
#include "WindowModel.h"
#include "TestSpeaks.h"

/// Anzeige-Modell der Seitenleiste (QTMUX-168, Stufe 3, Teil B): echtes SessionModel, echtes
/// WindowModel, echte Ablage im Temp-Ordner, keine Oberfläche. Geprüft wird:
///   - ohne Aufbau die Identität (Reihenfolge, Abschnitt = Gruppe, jedes Signal der Quelle
///     kommt als dasselbe Signal an, nie ein Zurücksetzen);
///   - mit Aufbau Reihenfolge, Abschnitte, Einzug und Rolle als Tabelle;
///   - welche Sitzung den Platz eines Fensters bestimmt, und das Kennzeichen „weitere Knoten“;
///   - die Gruppe eines Fensters im Projekt wirkt nicht, bleibt aber gespeichert;
///   - Einklappen, Aufklappen für das aktive Fenster, Umsortieren im Knoten ohne WindowModel;
///   - Änderungen zur Laufzeit kommen als Verschiebung an (kleinste Zahl), nicht als Reset.
/// QAbstractItemModelTester prüft bei jedem Schritt die Folgerichtigkeit der Signale.

namespace qtmux {

using hierarchy::Family;
using hierarchy::Membership;
using hierarchy::NodeKind;
using hierarchy::Project;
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

QString uid(int n) { return QStringLiteral("b0000000-0000-4000-8000-%1").arg(n, 12, 10, QLatin1Char('0')); }

QString onePane(int pane, int sid)
{
    return QStringLiteral(R"({"paneId":%1,"sessionId":%2,"cfg":{"type":0}})").arg(pane).arg(sid);
}
QString twoPanes(int pa, int sa, int pb, int sb)
{
    return QStringLiteral(R"({"orientation":1,"sizes":[0.5,0.5],"children":[)"
                          R"({"paneId":%1,"sessionId":%2,"cfg":{"type":0}},)"
                          R"({"paneId":%3,"sessionId":%4,"cfg":{"type":0}}]})")
        .arg(pa).arg(sa).arg(pb).arg(sb);
}

const QChar kSep(0x1F);
QString sec(const char *fam, const char *proj)
{
    return QString(kSep) + QString::fromLatin1(fam) + kSep + QString::fromLatin1(proj);
}

}  // namespace

class TestSidebarModel : public QObject {
    Q_OBJECT

    /// Je Fenster eine Sitzung (Fenster n trägt Sitzung uid(n)); Name des Fensters „wn“.
    struct Rig {
        QTemporaryDir dir;
        SessionModel sessions;
        WindowModel windows;
        HierarchyStore store;
        SidebarModel model;
        QHash<int, int> sid;   // n → laufende Nummer
        QHash<int, Window *> win;
        int nextPane = 1;

        Rig() : store(dir.filePath(QStringLiteral("h.json")), dir.filePath(QStringLiteral("a.jsonl")))
        {
            store.setSaveDelayMs(0);
            store.load();
            model.setPersistForTest(false);
            model.setStoreForTest(&store);
            model.setSessions(&sessions);
            model.setWindows(&windows);
        }
        int addSession(int n)
        {
            sessions.setNextSessionUid(uid(n));
            const int row = sessions.createSerialSession(QStringLiteral("qtmux-test-kein-port"), 9600);
            auto *s = static_cast<Session *>(sessions.sessionAt(row));
            s->attachBackend(new NullBackend, Session::Type::Shell, 80, 24);
            s->start(80, 24);
            sid.insert(n, s->id());
            return s->id();
        }
        Window *addWindow(int n, const QString &group = {})
        {
            const int s = addSession(n);
            const int row = windows.createWindow(QStringLiteral("w%1").arg(n));
            Window *w = static_cast<Window *>(windows.windowAt(row));
            w->setLayoutJson(onePane(nextPane++, s));
            if (!group.isEmpty()) windows.setWindowGroup(windows.rowForId(w->id()), group);
            win.insert(n, w);
            return w;
        }
        void family(const char *id, const char *name)
        {
            QVERIFY(store.upsertFamily(Family{QString::fromLatin1(id), QString::fromLatin1(name)}));
        }
        void project(const char *id, const char *name, const char *fam = "", const char *shortName = "")
        {
            Project p;
            p.id = QString::fromLatin1(id);
            p.name = QString::fromLatin1(name);
            p.familyId = QString::fromLatin1(fam);
            p.shortName = QString::fromLatin1(shortName);
            QVERIFY(store.upsertProject(p));
        }
        void set(int n, NodeKind k, const char *id, Role r)
        {
            QString why;
            QVERIFY2(store.setMembership(Membership{uid(n), {k, QString::fromLatin1(id)}, r, {}}, &why),
                     qPrintable(why));
        }
        void unset(int n) { QVERIFY(store.clearMembership(uid(n))); }
        QVariant at(int row, int role) const { return model.data(model.index(row), role); }
        QString title(int row) const { return at(row, WindowModel::TitleRole).toString(); }
        QStringList titles() const
        {
            QStringList out;
            for (int i = 0; i < model.rowCount(); ++i) out << title(i);
            return out;
        }
        QStringList sourceTitles() const
        {
            QStringList out;
            for (int i = 0; i < windows.rowCount(); ++i)
                out << windows.data(windows.index(i), WindowModel::TitleRole).toString();
            return out;
        }
    };

    /// Familie „Mess“ (fam) mit Projekten „Geraet“ (ge) und „Auswertung“ (au); Projekt „Solo“
    /// ohne Familie. Fenster 1–9 in dieser Reihenfolge in WindowModel; 1, 2 ohne Projekt (2 in
    /// Gruppe „G“), 3 Meta an der Familie, 4 Worker ge, 5 Coordinator ge, 6 Tester ge,
    /// 7 Coordinator au, 8 Worker solo, 9 Reviewer an der Familie.
    static void fill(Rig &r)
    {
        for (int n = 1; n <= 9; ++n) r.addWindow(n, n == 2 ? QStringLiteral("G") : QString());
        r.family("fam", "Mess");
        r.project("ge", "Geraet", "fam", "GS");
        r.project("au", "Auswertung", "fam");
        r.project("solo", "Solo");
        r.set(3, NodeKind::Family, "fam", Role::MetaCoordinator);
        r.set(4, NodeKind::Project, "ge", Role::Worker);
        r.set(5, NodeKind::Project, "ge", Role::Coordinator);
        r.set(6, NodeKind::Project, "ge", Role::Tester);
        r.set(7, NodeKind::Project, "au", Role::Coordinator);
        r.set(8, NodeKind::Project, "solo", Role::Worker);
        r.set(9, NodeKind::Family, "fam", Role::Reviewer);
    }

private slots:
    // Ohne Aufbau: dieselbe Liste, Abschnitt = Gruppe, kein Zurücksetzen.
    void identityWithoutStructure()
    {
        Rig r;
        QAbstractItemModelTester tester(&r.model, QAbstractItemModelTester::FailureReportingMode::QtTest);
        QSignalSpy resets(&r.model, &QAbstractItemModel::modelReset);
        QSignalSpy moves(&r.model, &QAbstractItemModel::rowsMoved);
        for (int n = 1; n <= 5; ++n) r.addWindow(n, n >= 3 ? QStringLiteral("G") : QString());
        QCOMPARE(r.titles(), r.sourceTitles());
        QVERIFY(!r.model.hasStructure());
        for (int i = 0; i < r.model.rowCount(); ++i) {
            QCOMPARE(r.at(i, SidebarModel::SectionRole).toString(), r.at(i, WindowModel::GroupRole).toString());
            QCOMPARE(r.at(i, SidebarModel::SourceRowRole).toInt(), i);
            QCOMPARE(r.model.rowForSource(i), i);
            QVERIFY(!r.at(i, SidebarModel::InHierarchyRole).toBool());
        }
        QCOMPARE(r.model.groupSize(QStringLiteral("G")), r.windows.groupSize(QStringLiteral("G")));
        // Eine Verschiebung in der Quelle ist genau eine Verschiebung in der Leiste.
        moves.clear();
        r.windows.moveWindow(0, 1);
        QCOMPARE(r.titles(), r.sourceTitles());
        QCOMPARE(moves.size(), 1);
        // Schließen und Anlegen.
        r.windows.closeWindow(1);
        QCOMPARE(r.titles(), r.sourceTitles());
        r.addWindow(6);
        QCOMPARE(r.titles(), r.sourceTitles());
        QCOMPARE(resets.size(), 0);
    }

    // Reihenfolge, Abschnitt, Einzug, Rolle als Tabelle.
    void orderWithStructure()
    {
        Rig r;
        QAbstractItemModelTester tester(&r.model, QAbstractItemModelTester::FailureReportingMode::QtTest);
        fill(r);
        QVERIFY(r.model.hasStructure());
        struct E { const char *title; QString section; bool nested; const char *role; };
        const QList<E> want = {
            {"w1", QString(), false, "none"},
            {"w2", QStringLiteral("G"), false, "none"},
            {"w3", sec("fam", ""), false, "meta-coordinator"},
            {"w9", sec("fam", ""), false, "reviewer"},
            {"w5", sec("fam", "ge"), false, "coordinator"},   // Coordinator oben
            {"w4", sec("fam", "ge"), true, "worker"},
            {"w6", sec("fam", "ge"), true, "tester"},
            {"w7", sec("fam", "au"), false, "coordinator"},
            {"w8", sec("", "solo"), true, "worker"},
        };
        QCOMPARE(r.model.rowCount(), int(want.size()));
        for (int i = 0; i < want.size(); ++i) {
            QCOMPARE(r.title(i), QString::fromLatin1(want[i].title));
            QCOMPARE(r.at(i, SidebarModel::SectionRole).toString(), want[i].section);
            QCOMPARE(r.at(i, SidebarModel::NestedRole).toBool(), want[i].nested);
            QCOMPARE(r.at(i, SidebarModel::MemberRoleRole).toString(), QString::fromLatin1(want[i].role));
            // Zurückrechnen trifft das Fenster gleichen Namens in der Quelle.
            const int src = r.model.sourceRow(i);
            QCOMPARE(r.windows.data(r.windows.index(src), WindowModel::TitleRole).toString(), r.title(i));
            QCOMPARE(r.model.rowForSource(src), i);
        }
        // WindowModel unverändert.
        QCOMPARE(r.sourceTitles(), QStringList({"w1", "w2", "w3", "w4", "w5", "w6", "w7", "w8", "w9"}));

        // Köpfe.
        const QVariantMap ge = r.model.header(sec("fam", "ge"));
        QCOMPARE(ge.value("hierarchy").toBool(), true);
        QCOMPARE(ge.value("familyName").toString(), QStringLiteral("Mess"));
        QCOMPARE(ge.value("familyShort").toString(), QStringLiteral("ME"));
        QCOMPARE(ge.value("familyCount").toInt(), 6);
        QCOMPARE(ge.value("projectName").toString(), QStringLiteral("Geraet"));
        QCOMPARE(ge.value("projectShort").toString(), QStringLiteral("GS"));   // aus dem Projekt
        QCOMPARE(ge.value("projectCount").toInt(), 3);
        QCOMPARE(ge.value("firstOfFamily").toBool(), false);
        QCOMPARE(r.model.header(sec("fam", "")).value("firstOfFamily").toBool(), true);
        QCOMPARE(r.model.header(sec("fam", "au")).value("projectShort").toString(), QStringLiteral("AU"));
        QCOMPARE(r.model.header(sec("", "solo")).value("familyName").toString(), QString());
        QCOMPARE(r.model.header(QStringLiteral("G")).value("hierarchy").toBool(), false);
        QCOMPARE(r.model.sessionIdsIn(QStringLiteral("family"), QStringLiteral("fam")).size(), 6);
        QCOMPARE(r.model.sessionIdsIn(QStringLiteral("project"), QStringLiteral("ge")).size(), 3);
    }

    // Ohne Fenster an der Familie steht der Familienkopf über ihrem ersten Projekt.
    void familyHeadOverFirstProject()
    {
        Rig r;
        r.addWindow(1);
        r.family("fam", "Mess");
        r.project("ge", "Geraet", "fam");
        r.set(1, NodeKind::Project, "ge", Role::Worker);
        QCOMPARE(r.model.header(sec("fam", "ge")).value("firstOfFamily").toBool(), true);
    }

    // Platz eines Fensters: erste Sitzung MIT Zugehörigkeit in der Pane-Reihenfolge; weitere
    // Knoten zählen und werden genannt; die aktive Sitzung spielt keine Rolle.
    void windowWithSessionsOfTwoNodes()
    {
        Rig r;
        QAbstractItemModelTester tester(&r.model, QAbstractItemModelTester::FailureReportingMode::QtTest);
        r.family("fam", "Mess");
        r.project("ge", "Geraet", "fam");
        r.project("au", "Auswertung", "fam");
        Window *w = r.addWindow(1);
        const int s2 = r.addSession(2);
        const int s3 = r.addSession(3);
        // Pane 1: ohne Zugehörigkeit; Pane 2: au; dazu Sitzung 3 in ge.
        w->setLayoutJson(QStringLiteral(R"({"orientation":1,"sizes":[0.3,0.3,0.4],"children":[)"
                                        R"({"paneId":50,"sessionId":%1,"cfg":{"type":0}},)"
                                        R"({"paneId":51,"sessionId":%2,"cfg":{"type":0}},)"
                                        R"({"paneId":52,"sessionId":%3,"cfg":{"type":0}}]})")
                             .arg(r.sid.value(1)).arg(s2).arg(s3));
        r.set(2, NodeKind::Project, "au", Role::Worker);
        r.set(3, NodeKind::Project, "ge", Role::Coordinator);
        QCOMPARE(r.at(0, SidebarModel::ProjectIdRole).toString(), QStringLiteral("au"));
        QCOMPARE(r.at(0, SidebarModel::MemberSidRole).toInt(), s2);
        QCOMPARE(r.at(0, SidebarModel::MemberRoleRole).toString(), QStringLiteral("worker"));
        QCOMPARE(r.at(0, SidebarModel::OtherNodesRole).toInt(), 1);
        QCOMPARE(r.at(0, SidebarModel::OtherNodesTextRole).toString(), QStringLiteral("Geraet"));
        w->setActivePaneId(52);
        QCOMPARE(r.at(0, SidebarModel::ProjectIdRole).toString(), QStringLiteral("au"));
        // Zwei Sitzungen desselben Knotens sind kein „weiterer Knoten“.
        r.set(3, NodeKind::Project, "au", Role::Tester);
        QCOMPARE(r.at(0, SidebarModel::OtherNodesRole).toInt(), 0);
    }

    // Die Gruppe eines Fensters im Projekt wirkt nicht, bleibt aber am Fenster.
    void groupOfWindowInProject()
    {
        Rig r;
        r.addWindow(1, QStringLiteral("G"));
        r.addWindow(2, QStringLiteral("G"));
        r.project("solo", "Solo");
        r.set(2, NodeKind::Project, "solo", Role::Worker);
        QCOMPARE(r.model.groupSize(QStringLiteral("G")), 1);
        QCOMPARE(r.windows.groupSize(QStringLiteral("G")), 2);
        const int row = r.model.rowForSource(1);
        QCOMPARE(r.at(row, WindowModel::GroupRole).toString(), QString());
        QCOMPARE(r.win.value(2)->group(), QStringLiteral("G"));
        r.unset(2);
        QCOMPARE(r.model.groupSize(QStringLiteral("G")), 2);
        QCOMPARE(r.at(r.model.rowForSource(1), WindowModel::GroupRole).toString(), QStringLiteral("G"));
    }

    // Änderung zur Laufzeit: eine Verschiebung, kein Zurücksetzen, und die Rolle kommt an.
    void runtimeChangeMovesRows()
    {
        Rig r;
        QAbstractItemModelTester tester(&r.model, QAbstractItemModelTester::FailureReportingMode::QtTest);
        for (int n = 1; n <= 4; ++n) r.addWindow(n);
        r.project("solo", "Solo");
        QSignalSpy resets(&r.model, &QAbstractItemModel::modelReset);
        QSignalSpy moves(&r.model, &QAbstractItemModel::rowsMoved);
        QSignalSpy changes(&r.model, &QAbstractItemModel::dataChanged);
        r.set(1, NodeKind::Project, "solo", Role::Worker);
        QCOMPARE(r.titles(), QStringList({"w2", "w3", "w4", "w1"}));
        QCOMPARE(moves.size(), 1);
        QVERIFY(changes.size() >= 1);
        QCOMPARE(r.at(3, SidebarModel::MemberRoleRole).toString(), QStringLiteral("worker"));
        r.set(1, NodeKind::Project, "solo", Role::Coordinator);
        QCOMPARE(r.at(3, SidebarModel::MemberRoleRole).toString(), QStringLiteral("coordinator"));
        QCOMPARE(r.at(3, SidebarModel::NestedRole).toBool(), false);
        r.unset(1);
        QCOMPARE(r.titles(), r.sourceTitles());
        QCOMPARE(resets.size(), 0);
    }

    // Einklappen: Kacheln verborgen, Zustand am Kopf; Aufklappen nur für den Weg des Fensters.
    void collapseAndReveal()
    {
        Rig r;
        fill(r);
        QSignalSpy changed(&r.model, &SidebarModel::changed);
        r.model.toggleCollapsed(QStringLiteral("project"), QStringLiteral("ge"));
        QVERIFY(changed.size() >= 1);
        QVERIFY(r.model.isCollapsed(QStringLiteral("project"), QStringLiteral("ge")));
        for (int i = 0; i < r.model.rowCount(); ++i)
            QCOMPARE(r.at(i, SidebarModel::NodeCollapsedRole).toBool(),
                     r.at(i, SidebarModel::ProjectIdRole).toString() == QLatin1String("ge"));
        QCOMPARE(r.model.header(sec("fam", "ge")).value("projectCollapsed").toBool(), true);
        // Familie zu: alle ihre Kacheln verborgen, „solo“ nicht.
        r.model.setCollapsed(QStringLiteral("family"), QStringLiteral("fam"), true);
        for (int i = 0; i < r.model.rowCount(); ++i)
            QCOMPARE(r.at(i, SidebarModel::NodeCollapsedRole).toBool(),
                     r.at(i, SidebarModel::FamilyIdRole).toString() == QLatin1String("fam"));
        // Das aktive Fenster liegt in ge: Familie und ge gehen auf, au bleibt, wie es war.
        r.model.setCollapsed(QStringLiteral("project"), QStringLiteral("au"), true);
        QVERIFY(r.model.reveal(r.windows.rowForId(r.win.value(4)->id())));
        QVERIFY(!r.model.isCollapsed(QStringLiteral("project"), QStringLiteral("ge")));
        QVERIFY(!r.model.isCollapsed(QStringLiteral("family"), QStringLiteral("fam")));
        QVERIFY(r.model.isCollapsed(QStringLiteral("project"), QStringLiteral("au")));
        QVERIFY(!r.model.reveal(r.windows.rowForId(r.win.value(1)->id())));   // ohne Projekt: nichts
    }

    // Umsortieren im Knoten: Leiste ändert sich, WindowModel nicht; Coordinator bleibt oben;
    // über Abschnittsgrenzen geht es nicht.
    void moveInNodeKeepsWindowModel()
    {
        Rig r;
        QAbstractItemModelTester tester(&r.model, QAbstractItemModelTester::FailureReportingMode::QtTest);
        fill(r);
        const QStringList before = r.sourceTitles();
        const int w4 = r.titles().indexOf(QStringLiteral("w4"));
        const int w6 = r.titles().indexOf(QStringLiteral("w6"));
        QVERIFY(r.model.moveInNode(w6, w4));
        QCOMPARE(r.titles().mid(4, 3), QStringList({"w5", "w6", "w4"}));
        QCOMPARE(r.sourceTitles(), before);
        QCOMPARE(r.win.value(6)->group(), QString());
        // Coordinator nach unten gezogen: bleibt oben.
        QVERIFY(r.model.moveInNode(r.titles().indexOf(QStringLiteral("w5")), r.titles().indexOf(QStringLiteral("w4"))));
        QCOMPARE(r.titles().mid(4, 3).first(), QStringLiteral("w5"));
        // Andere Abschnitte: nein.
        QVERIFY(!r.model.moveInNode(r.titles().indexOf(QStringLiteral("w7")), r.titles().indexOf(QStringLiteral("w4"))));
        QVERIFY(!r.model.moveInNode(0, 1));   // ohne Projekt: dort sortiert WindowModel
    }

    // Ein neues Fenster in einem Projekt landet dort, nicht oben in der Liste.
    void newWindowJoinsItsNode()
    {
        Rig r;
        QAbstractItemModelTester tester(&r.model, QAbstractItemModelTester::FailureReportingMode::QtTest);
        r.project("solo", "Solo");
        r.addWindow(1);
        r.set(1, NodeKind::Project, "solo", Role::Worker);
        r.set(2, NodeKind::Project, "solo", Role::Worker);   // Zugehörigkeit vor der Sitzung
        r.addWindow(3);
        r.addWindow(2);
        QCOMPARE(r.titles(), QStringList({"w3", "w1", "w2"}));
    }
};

}  // namespace qtmux

QTEST_GUILESS_MAIN(qtmux::TestSidebarModel)
#include "tst_sidebarmodel.moc"
