#include <QtTest>
#include <QAbstractItemModelTester>
#include <QRandomGenerator>
#include <QSignalSpy>
#include <QTemporaryDir>

#include "gate_helpers.h"
#include "HierarchyStore.h"
#include "ITerminalBackend.h"
#include "Session.h"
#include "SessionModel.h"
#include "SidebarModel.h"
#include "TaskBoard.h"
#include "TaskBookStore.h"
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
            QVERIFY(store.upsertProject(gatehelp::old(p)));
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

    // Ein Fenster im Projekt oder an der Familie kommt in keine Gruppe, und der Grund nennt beide.
    // Was schon gespeichert ist, bleibt und gilt wieder, sobald das Fenster heraus ist.
    void noGroupInsideTheStructure()
    {
        Rig r;
        r.family("fam", "Werkstatt");
        r.project("p", "Kiosk", "fam");
        Window *w1 = r.addWindow(1, QStringLiteral("Alt"));
        Window *w2 = r.addWindow(2);
        Window *w3 = r.addWindow(3);
        const auto put = [&](Window *w, const char *g) { return r.windows.setWindowGroup(r.windows.rowForId(w->id()), QString::fromUtf8(g)); };
        QVERIFY(r.model.groupLock(w1).isEmpty());
        r.set(1, NodeKind::Project, "p", Role::Worker);
        r.set(2, NodeKind::Family, "fam", Role::MetaCoordinator);
        QSignalSpy groups(&r.windows, &WindowModel::groupsChanged);
        const QString project = put(w1, "Neu"), family = put(w2, "Neu");
        QVERIFY2(project.contains(QStringLiteral("Kiosk")), qPrintable(project));
        QVERIFY2(family.contains(QStringLiteral("Werkstatt")), qPrintable(family));
        QCOMPARE(project, r.model.groupLock(w1));
        QCOMPARE(w1->group(), QStringLiteral("Alt"));
        QVERIFY(w2->group().isEmpty());
        QCOMPARE(groups.count(), 0);
        QVERIFY(put(w3, "Neu").isEmpty());          // ohne Zugehörigkeit wie immer
        QCOMPARE(w3->group(), QStringLiteral("Neu"));
        r.unset(1);
        QCOMPARE(r.at(r.model.rowForSource(r.windows.rowForId(w1->id())), WindowModel::GroupRole).toString(), QStringLiteral("Alt"));
        QVERIFY(put(w1, "Neu").isEmpty());
        // Heraus geht immer, auch im Projekt.
        r.set(1, NodeKind::Project, "p", Role::Worker);
        QVERIFY(put(w1, "").isEmpty());
        QVERIFY(w1->group().isEmpty());
    }

    // Angeboten wird nur, was in der Leiste einen Kopf hat: Eine Gruppe, die nur ruht, nennt niemand.
    void restingGroupsAreNotOffered()
    {
        Rig r;
        r.project("p", "Kiosk");
        Window *w1 = r.addWindow(1, QStringLiteral("KI"));
        r.addWindow(2, QStringLiteral("Frei"));
        QCOMPARE(r.windows.groups(), (QStringList{"KI", "Frei"}));
        r.set(1, NodeKind::Project, "p", Role::Worker);
        QCOMPARE(r.windows.groups(), QStringList{"Frei"});
        QCOMPARE(w1->group(), QStringLiteral("KI"));
        Window *w3 = r.addWindow(3, QStringLiteral("KI"));      // jetzt trägt sie ein freies Fenster
        QCOMPARE(r.windows.groups(), (QStringList{"KI", "Frei"}));
        r.windows.setWindowGroup(r.windows.rowForId(w3->id()), QString());
        r.unset(1);
        QCOMPARE(r.windows.groups(), (QStringList{"KI", "Frei"}));
    }

    // Auf jedem Weg der Oberfläche steht `windowId` vor dem Baum. Nach dem letzten Schritt kommt die Meldung,
    // und der Name stimmt: beim Wiederherstellen, bei einem neuen Fenster und beim Teilen.
    void namesAreToldOnceTheWindowIsComplete()
    {
        Rig r;
        const int a = r.addSession(1);
        Session *s = r.sessions.sessionById(a);
        QStringList told;
        connect(&r.sessions, &SessionModel::displayNamesChanged, this, [&] { told << r.sessions.displayName(s); });
        s->setWindowId(900);                                   // wiederherstellen: Fenster noch nicht da
        auto *w = static_cast<Window *>(r.windows.windowAt(r.windows.createWindowWithId(900, QStringLiteral("Build"))));
        w->setLayoutJson(onePane(90, a));
        QVERIFY(!told.isEmpty());
        QCOMPARE(told.last(), QStringLiteral("Build"));
        const int b = r.addSession(2);                         // teilen
        Session *t = r.sessions.sessionById(b);
        t->setTitle(QStringLiteral("make"));
        t->setWindowId(900);
        told.clear();
        w->setLayoutJson(QStringLiteral(R"({"children":[{"paneId":90,"sessionId":%1},{"paneId":91,"sessionId":%2}]})").arg(a).arg(b));
        QVERIFY(!told.isEmpty() && told.last().startsWith(QStringLiteral("Build · ")));
        QCOMPARE(r.sessions.displayName(t), QStringLiteral("Build · make"));
    }

    // Ein Profil von früher: Die Fenster eines Rollensatzes liegen noch in der Gruppe mit dem Kürzel. Beim
    // Laden (derselbe Weg wie in Main.qml) lehnt die Sperre nichts ab und hängt nichts um; die Gruppe
    // ruht, solange das Fenster im Projekt steht, und wird mit ihm wieder gespeichert.
    // Schutz gegen Rückschritt: Ohne die Sperre war das auch vorher so.
    void oldGroupsSurviveLoading()
    {
        Rig r;
        r.project("p", "Kiosk", "", "KI");
        for (int n : {1, 2, 3}) r.set(n, NodeKind::Project, "p", n == 1 ? Role::Coordinator : Role::Worker);
        const QStringList stored{"KI", "KI", "KI", "KI"};   // das vierte steht in keinem Projekt
        QList<Window *> made;
        for (int n = 1; n <= 4; ++n) {
            const int s = r.addSession(n);
            const int row = r.windows.createWindowWithId(500 + n, QStringLiteral("w%1").arg(n), stored.at(n - 1));
            made << static_cast<Window *>(r.windows.windowAt(row));
            made.last()->setLayoutJson(onePane(70 + n, s));
        }
        r.windows.normalizeGroups();
        QCOMPARE(r.sourceTitles(), (QStringList{"w1", "w2", "w3", "w4"}));
        for (Window *w : std::as_const(made)) QCOMPARE(w->group(), QStringLiteral("KI"));   // was gespeichert wird
        // Zu sehen ist sie nur am Fenster ohne Projekt; die drei anderen stehen unter dem Projekt.
        QCOMPARE(r.model.groupSize(QStringLiteral("KI")), 1);
        for (int i = 0; i < 3; ++i) {
            const int row = r.model.rowForSource(i);
            QVERIFY(r.at(row, WindowModel::GroupRole).toString().isEmpty());
            QCOMPARE(r.at(row, SidebarModel::ProjectIdRole).toString(), QStringLiteral("p"));
        }
        r.unset(2);
        QCOMPARE(r.model.groupSize(QStringLiteral("KI")), 2);
    }

    // Umsortieren übernimmt die Gruppe der Nachbarn, aber nie die ruhende eines Fensters im Projekt.
    void draggingIgnoresRestingGroups()
    {
        Rig r;
        r.project("p", "Kiosk");
        Window *w1 = r.addWindow(1, QStringLiteral("Ruht"));
        Window *w2 = r.addWindow(2);
        Window *w3 = r.addWindow(3);
        r.set(1, NodeKind::Project, "p", Role::Worker);
        QCOMPARE(r.sourceTitles(), (QStringList{"w1", "w2", "w3"}));
        r.windows.moveWindow(2, 1);                 // w3 direkt hinter das Fenster im Projekt
        QCOMPARE(r.sourceTitles(), (QStringList{"w1", "w3", "w2"}));
        QVERIFY(w3->group().isEmpty() && w2->group().isEmpty());
        r.windows.moveWindow(0, 2);                 // und das im Projekt behält seine
        QCOMPARE(w1->group(), QStringLiteral("Ruht"));
    }

    // Der eine Name einer Sitzung ist der ihres Fensters; mehrere im selben Fenster bleiben erkennbar.
    void displayNameIsTheWindowName()
    {
        Rig r;
        Window *w = r.addWindow(1);
        Session *s1 = r.sessions.sessionById(r.sid.value(1));
        s1->setTitle(QStringLiteral("Claude Code"));
        QCOMPARE(r.sessions.displayName(s1), QStringLiteral("Claude Code"));   // noch in keinem Fenster
        s1->setWindowId(w->id());
        QCOMPARE(r.sessions.displayName(s1), QStringLiteral("w1"));
        s1->setTitle(QStringLiteral("◐ Baut"));
        QCOMPARE(r.sessions.displayName(s1), QStringLiteral("◐ w1"));
        QSignalSpy told(&r.sessions, &SessionModel::displayNamesChanged);
        w->setName(QString());
        QVERIFY(told.count() > 0);
        QCOMPARE(r.sessions.displayName(s1), QStringLiteral("◐ Baut"));

        const int id2 = r.addSession(2);
        Session *s2 = r.sessions.sessionById(id2);
        s2->setTitle(QStringLiteral("make"));
        s1->setTitle(QStringLiteral("Claude Code"));
        w->setLayoutJson(QStringLiteral(R"({"children":[{"paneId":61,"sessionId":%1},{"paneId":62,"sessionId":%2}]})").arg(s1->id()).arg(id2));
        s2->setWindowId(w->id());
        w->setActivePaneId(61);
        w->setName(QStringLiteral("Build"));
        QCOMPARE(r.sessions.displayName(s1), QStringLiteral("Build · Claude Code"));
        QCOMPARE(r.sessions.displayName(s2), QStringLiteral("Build · make"));
        w->setName(QString());
        QCOMPARE(r.sessions.displayName(s1), QStringLiteral("Claude Code"));
        QCOMPARE(r.sessions.displayName(s2), QStringLiteral("Claude Code · make"));
        // Im Aufbau spricht die Sitzung mit dem Platz, wie bei der Kachel.
        r.project("p", "Kiosk");
        r.set(2, NodeKind::Project, "p", Role::Worker);
        QCOMPARE(r.sessions.displayName(s2), QStringLiteral("make"));
        QCOMPARE(r.sessions.displayName(s1), QStringLiteral("make · Claude Code"));
        QCOMPARE(r.sessions.displayNameOf(-5), QString());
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
        auto others = [&] { return r.model.details(w).value(QStringLiteral("others")).toList(); };
        QCOMPARE(r.model.speakerSid(w), s2);
        QCOMPARE(r.model.details(w).value(QStringLiteral("sid")).toInt(), s2);
        QCOMPARE(others().size(), 1);   // die Shell ohne Zugehörigkeit zählt nicht
        QCOMPARE(others().first().toMap().value(QStringLiteral("sid")).toInt(), s3);
        QCOMPARE(others().first().toMap().value(QStringLiteral("place")).toString(), QStringLiteral("Geraet"));
        QCOMPARE(others().first().toMap().value(QStringLiteral("roleName")).toString(), QStringLiteral("Coordinator"));
        // Beim Ziehen geht nur die eine; die beiden anderen nennt der Satz.
        const QString note = r.model.moveNote(w, s2);
        QVERIFY2(note.contains(QStringLiteral("#%1").arg(s2)) && note.contains(QStringLiteral("#%1").arg(s3))
                     && note.contains(QStringLiteral("#%1").arg(r.sid.value(1)))
                     && note.indexOf(QStringLiteral("#%1").arg(s2)) < note.indexOf(QStringLiteral("#%1").arg(s3)),
                 qPrintable(note));
        w->setActivePaneId(52);
        QCOMPARE(r.at(0, SidebarModel::ProjectIdRole).toString(), QStringLiteral("au"));
        QCOMPARE(r.model.speakerSid(w), s2);
        // Derselbe Knoten mit anderer Rolle ist eine andere Zugehörigkeit, dieselbe Rolle nicht.
        r.set(3, NodeKind::Project, "au", Role::Tester);
        QCOMPARE(others().size(), 1);
        r.set(3, NodeKind::Project, "au", Role::Worker);
        QCOMPARE(others().size(), 0);
        // Ein Fenster ohne Platz sagt nichts, und eines mit einem Pane braucht keinen Satz.
        Window *w9 = r.addWindow(9);
        QCOMPARE(r.model.speakerSid(w9), -1);
        QVERIFY(r.model.details(w9).isEmpty());
        QVERIFY(r.model.moveNote(w9, r.sid.value(9)).isEmpty());
    }

    // V3: Was auf den Menschen wartet, zählen Seitenfeld, Kopf und Kachel aus derselben Liste:
    // jede Art, über alle Panes, jeden Eintrag einmal, auch nach „Später“ und bei Eingeklapptem.
    void waitingIsCountedOnceEverywhere()
    {
        using taskbook::Op;
        using roleaccess::Caller;
        Rig r;
        TaskBookStore book(r.dir.filePath(TaskBookStore::fileName()));
        book.setSaveDelayMs(0);
        book.load();
        TaskBoard board;
        board.setStoresForTest(&r.store, &book);
        board.setSessions(&r.sessions);
        r.model.setBoard(&board);
        r.family("fam", "Mess");
        r.project("ge", "Geraet", "fam");
        r.project("au", "Auswertung", "fam");
        Project ge = *r.store.hierarchy().project(QStringLiteral("ge"));
        ge.gates = {hierarchy::Gate{hierarchy::GateKind::Test, {}}};
        QVERIFY(r.store.upsertProject(gatehelp::old(ge)));
        // Fenster 1: Coordinator (bestimmt den Platz) und Worker. Fenster 2: Worker in „au“, das
        // keinen Coordinator hat.
        Window *w1 = r.addWindow(1);
        const int s1 = r.sid.value(1), s2 = r.addSession(2);
        w1->setLayoutJson(twoPanes(50, s1, 51, s2));
        Window *w3 = r.addWindow(3);
        r.set(1, NodeKind::Project, "ge", Role::Coordinator);
        r.set(2, NodeKind::Project, "ge", Role::Worker);
        r.set(3, NodeKind::Project, "au", Role::Worker);
        auto wait = [&](Window *w) { return r.model.details(w).value(QStringLiteral("wait")).toMap(); };
        auto head = [&](const char *kind, const char *id, const char *what) {
            return r.model.waiting(QString::fromLatin1(kind), QString::fromLatin1(id)).value(QString::fromLatin1(what)).toInt();
        };
        // Unbesetzte Stelle: an keiner Kachel, darum lose am Kopf.
        QCOMPARE(board.waitingCount(), 1);
        QCOMPARE(head("project", "au", "count"), 1);
        QCOMPARE(head("project", "au", "loose"), 1);
        QCOMPARE(head("family", "fam", "count"), 1);
        QCOMPARE(head("family", "fam", "loose"), 0);   // sagt der Kopf des Projekts
        QCOMPARE(head("project", "ge", "count"), 0);
        QVERIFY(wait(w3).isEmpty() && wait(w1).isEmpty());

        // Die ZWEITE Sitzung in Fenster 1 bittet um eine Ausnahme.
        const taskbook::Result t = book.assign(r.store.hierarchy(), Caller::session(uid(1)), uid(2), QStringLiteral("Bauen"), {});
        QVERIFY(t.ok);
        taskbook::OpArgs a;
        QVERIFY(book.apply(r.store.hierarchy(), Caller::session(uid(2)), t.task.ref, Op::Start, a).ok);
        a.commit = QStringLiteral("aaaaaaa1111");
        QVERIFY(book.apply(r.store.hierarchy(), Caller::session(uid(2)), t.task.ref, Op::Submit, a).ok);
        a.commit.clear();
        a.gate = QStringLiteral("test");
        a.text = QStringLiteral("kein Tester");
        QVERIFY(book.apply(r.store.hierarchy(), Caller::session(uid(2)), t.task.ref, Op::RequestException, a).ok);
        QCOMPARE(board.waitingCount(), 2);
        QCOMPARE(wait(w1).value(QStringLiteral("count")).toInt(), 1);
        QCOMPARE(wait(w1).value(QStringLiteral("sid")).toInt(), s2);
        QCOMPARE(wait(w1).value(QStringLiteral("text")).toString(),
                 QStringLiteral("#%1 %2: Ausnahme vom Prüfschritt „Test“").arg(s2).arg(t.task.label()));
        QCOMPARE(head("project", "ge", "count"), 1);
        QCOMPARE(head("project", "ge", "loose"), 0);
        QCOMPARE(head("family", "fam", "count"), 2);

        // Eingeklappt ändert keine Zahl; „Später“ räumt nur das Seitenfeld auf.
        r.model.setCollapsed(QStringLiteral("project"), QStringLiteral("ge"), true);
        for (const QVariant &v : board.waiting()) board.later(v.toMap().value(QStringLiteral("key")).toString());
        QCOMPARE(board.waitingCount(), 0);
        QCOMPARE(board.laterCount(), 2);
        QCOMPARE(head("project", "ge", "count"), 1);
        QCOMPARE(head("family", "fam", "count"), 2);
        QCOMPARE(wait(w1).value(QStringLiteral("count")).toInt(), 1);

        // Meldet sich die zweite Sitzung, zählt der Kopf auch das, über alle Panes.
        QCOMPARE(head("project", "ge", "attention"), 0);
        r.sessions.sessionById(s2)->flagAttention({});
        QCOMPARE(head("project", "ge", "attention"), 1);
        QCOMPARE(head("family", "fam", "attention"), 1);

        // Was die Köpfe der Projekte zählen, ist genau das, was die Kacheln unter ihnen zeigen, dazu
        // die losen Zeilen; zusammen jeder Eintrag einmal.
        auto headsMatchTiles = [&](std::initializer_list<Window *> windows) {
            int heads = 0;
            for (const char *p : {"ge", "au"}) {
                int tiles = head("project", p, "loose");
                for (Window *w : windows)
                    if (r.model.place(int(r.windows.windows().indexOf(w))).value(QStringLiteral("nodeId")).toString() == QLatin1String(p))
                        tiles += wait(w).value(QStringLiteral("count")).toInt();
                if (tiles != head("project", p, "count")) return false;
                heads += head("project", p, "count");
            }
            return heads == board.waitingAll().size() && heads == head("family", "fam", "count");
        };
        QVERIFY(headsMatchTiles({w1, w3}));

        // Ein Fenster in „au“ mit einer Sitzung aus „ge“: Der Eintrag steht an der Kachel in „au“,
        // darum zählt ihn dieser Kopf, und nur dieser.
        w1->setLayoutJson(onePane(60, s1));
        w3->setLayoutJson(twoPanes(61, r.sid.value(3), 62, s2));
        QCOMPARE(wait(w3).value(QStringLiteral("sid")).toInt(), s2);
        QVERIFY(wait(w1).isEmpty());
        QCOMPARE(head("project", "ge", "count"), 0);
        QCOMPARE(head("project", "au", "count"), 2);
        QCOMPARE(head("family", "fam", "count"), 2);
        QVERIFY(headsMatchTiles({w1, w3}));

        // Läuft die Sitzung nicht mehr, bleibt der Eintrag am Kopf.
        w3->setLayoutJson(onePane(63, r.sid.value(3)));
        for (int i = 0; i < r.sessions.rowCount(); ++i)
            if (static_cast<Session *>(r.sessions.sessionAt(i))->id() == s2) { r.sessions.closeSession(i); break; }
        QCOMPARE(head("project", "ge", "count"), 1);
        QCOMPARE(head("project", "ge", "loose"), 1);
        QVERIFY(headsMatchTiles({w1, w3}));
    }

    // Dasselbe mit zwei Familien, einem Fenster direkt an der Familie und losen Zeilen am Kopf der
    // Familie: Jeder Eintrag zählt an genau einer Familie, und jeder Kopf nennt, was unter ihm steht.
    void headsMatchTilesInTwoFamilies()
    {
        using taskbook::Op;
        using roleaccess::Caller;
        Rig r;
        TaskBookStore book(r.dir.filePath(TaskBookStore::fileName()));
        book.setSaveDelayMs(0);
        book.load();
        TaskBoard board;
        board.setStoresForTest(&r.store, &book);
        board.setSessions(&r.sessions);
        r.model.setBoard(&board);
        r.family("fa", "Eins");
        r.family("fb", "Zwei");
        r.project("a", "Alpha", "fa");
        r.project("b", "Beta", "fb");
        for (const char *id : {"a", "b"}) {
            Project p = *r.store.hierarchy().project(QString::fromLatin1(id));
            p.gates = {hierarchy::Gate{hierarchy::GateKind::Test, {}}};
            QVERIFY(r.store.upsertProject(gatehelp::old(p)));
        }
        // 1 Meta an fa, 2 Coordinator a, 3 Worker a; 4 Meta an fb, 5 Coordinator b, 6 Worker b.
        for (int n = 1; n <= 6; ++n) r.addWindow(n);
        r.set(1, NodeKind::Family, "fa", Role::MetaCoordinator);
        r.set(2, NodeKind::Project, "a", Role::Coordinator);
        r.set(3, NodeKind::Project, "a", Role::Worker);
        r.set(4, NodeKind::Family, "fb", Role::MetaCoordinator);
        r.set(5, NodeKind::Project, "b", Role::Coordinator);
        r.set(6, NodeKind::Project, "b", Role::Worker);
        auto head = [&](const char *kind, const char *id, const char *what) {
            return r.model.waiting(QString::fromLatin1(kind), QString::fromLatin1(id)).value(QString::fromLatin1(what)).toInt();
        };
        auto tilesAt = [&](const char *kind, const char *id) {
            int n = 0;
            for (Window *w : r.windows.windows()) {
                const QVariantMap p = r.model.place(r.model.rowForSource(int(r.windows.windows().indexOf(w))));
                if (p.value(QStringLiteral("nodeKind")).toString() == QLatin1String(kind) && p.value(QStringLiteral("nodeId")).toString() == QLatin1String(id))
                    n += r.model.details(w).value(QStringLiteral("wait")).toMap().value(QStringLiteral("count")).toInt();
            }
            return n;
        };
        auto check = [&](const char *when) {
            int all = 0;
            for (const auto &[fam, proj] : {std::pair{"fa", "a"}, std::pair{"fb", "b"}}) {
                const int project = tilesAt("project", proj) + head("project", proj, "loose");
                QVERIFY2(head("project", proj, "count") == project, when);
                QVERIFY2(head("family", fam, "count") == project + tilesAt("family", fam) + head("family", fam, "loose"), when);
                all += head("family", fam, "count");
            }
            QVERIFY2(all == board.waitingAll().size(), when);
        };
        auto exceptionBy = [&](int from, int to) {
            const taskbook::Result t = book.assign(r.store.hierarchy(), Caller::session(uid(from)), uid(to), QStringLiteral("Bauen"), {});
            QVERIFY2(t.ok, qPrintable(taskbook::reasonText(t.reason)));
            taskbook::OpArgs a;
            QVERIFY(book.apply(r.store.hierarchy(), Caller::session(uid(to)), t.task.ref, Op::Start, a).ok);
            a.commit = QStringLiteral("aaaaaaa1111");
            QVERIFY(book.apply(r.store.hierarchy(), Caller::session(uid(to)), t.task.ref, Op::Submit, a).ok);
            a.commit.clear();
            a.gate = QStringLiteral("test");
            a.text = QStringLiteral("kein Tester");
            const taskbook::Result e = book.apply(r.store.hierarchy(), Caller::session(uid(to)), t.task.ref, Op::RequestException, a);
            QVERIFY2(e.ok, qPrintable(taskbook::reasonText(e.reason)));
        };
        check("leer");
        exceptionBy(2, 3);
        exceptionBy(5, 6);
        QCOMPARE(head("family", "fa", "count"), 1);
        QCOMPARE(head("family", "fb", "count"), 1);
        check("je Familie eine Bitte");

        // Das Fenster an der Familie fa zeigt auch die Sitzung 6 aus fb: Der Eintrag wechselt den Kopf.
        r.win.value(6)->setLayoutJson(onePane(90, r.sid.value(5)));
        r.win.value(1)->setLayoutJson(twoPanes(91, r.sid.value(1), 92, r.sid.value(6)));
        QCOMPARE(tilesAt("family", "fa"), 1);
        QCOMPARE(head("family", "fa", "count"), 2);
        QCOMPARE(head("family", "fb", "count"), 0);
        check("Fenster direkt an der Familie");

        // fb hat noch einen Reviewer, aber keinen Meta-Coordinator mehr: eine lose Zeile an der Familie.
        r.set(4, NodeKind::Family, "fb", Role::Reviewer);
        QVERIFY2(head("family", "fb", "loose") == 1, "Positivkontrolle: Die Familie braucht hier eine lose Zeile");
        QCOMPARE(head("project", "b", "count"), 0);
        check("lose Zeile an der Familie");

        // Eine lose Zeile am Projekt nennt dessen Kopf, nicht noch einmal der der Familie.
        r.set(2, NodeKind::Project, "a", Role::Reviewer);
        QVERIFY2(head("project", "a", "loose") == 1, "Positivkontrolle: Das Projekt braucht hier eine lose Zeile");
        QCOMPARE(head("family", "fa", "loose"), 0);
        check("lose Zeile am Projekt");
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

    // V5: Kommt das AKTIVE Fenster an einen eingeklappten Knoten, klappt dessen Weg auf; ein
    // anderes nicht, und wer den Kopf selbst zuklappt, behält ihn zu.
    void activeWindowStaysVisibleWhenItMoves()
    {
        Rig r;
        r.family("fam", "Mess");
        r.project("ge", "Geraet", "fam");
        r.project("au", "Auswertung", "fam");
        for (int n = 1; n <= 4; ++n) r.addWindow(n);
        r.set(3, NodeKind::Project, "ge", Role::Coordinator);
        r.set(4, NodeKind::Project, "au", Role::Coordinator);
        r.windows.setActiveRow(0);
        const QString project = QStringLiteral("project"), family = QStringLiteral("family");
        r.model.setCollapsed(project, QStringLiteral("ge"), true);
        r.model.setCollapsed(project, QStringLiteral("au"), true);
        r.model.setCollapsed(family, QStringLiteral("fam"), true);
        r.set(2, NodeKind::Project, "ge", Role::Worker);   // nicht das aktive
        QVERIFY(r.model.isCollapsed(project, QStringLiteral("ge")));
        r.set(1, NodeKind::Project, "ge", Role::Worker);
        QVERIFY(!r.at(r.model.rowForSource(0), SidebarModel::NodeCollapsedRole).toBool());
        QVERIFY(!r.model.isCollapsed(project, QStringLiteral("ge")) && !r.model.isCollapsed(family, QStringLiteral("fam")));
        QVERIFY(r.model.isCollapsed(project, QStringLiteral("au")));   // nur der eigene Weg
        r.model.setCollapsed(project, QStringLiteral("ge"), true);
        QVERIFY(r.at(r.model.rowForSource(0), SidebarModel::NodeCollapsedRole).toBool());
    }

    // V7: Auch ein Knoten ohne Fenster hat einen Kopf, an seinem Platz in der Ordnung; sonst wäre
    // er kein Ziel. Je Knoten genau ein Kopf, und `stops()` nennt, was die Tastatur ansteuert.
    void nodesWithoutWindowsHaveHeads()
    {
        Rig r;
        auto shown = [&] {
            QStringList out;
            for (const QVariant &v : r.model.stops()) {
                const QVariantMap m = v.toMap();
                const QString kind = m.value("kind").toString();
                out << kind.left(1) + QLatin1Char(':') + m.value("id").toString() + (m.value("collapsed").toBool() ? QStringLiteral("+") : QString());
            }
            return out.join(QLatin1Char(' '));
        };
        const int w1 = r.addWindow(1)->id();
        QCOMPARE(shown(), QStringLiteral("w:%1").arg(w1));
        QVERIFY(!r.model.hasNodes());
        r.family("fam", "Mess");
        r.project("a", "Leer A", "fam");
        r.project("b", "Voll", "fam");
        r.project("c", "Leer C", "fam");
        r.project("d", "Leer D", "");
        // Noch kein Fenster im Aufbau: alle Köpfe hinter der letzten Kachel.
        QVERIFY(r.model.hasNodes() && !r.model.hasStructure());
        QCOMPARE(shown(), QStringLiteral("w:%1 f:fam p:a p:b p:c p:d").arg(w1));
        QCOMPARE(r.model.trailingHeads().size(), 5);
        // Ein Fenster in b: davor Familie und a, dahinter c und d.
        const int w2 = r.addWindow(2)->id();
        r.set(2, NodeKind::Project, "b", Role::Worker);
        QCOMPARE(shown(), QStringLiteral("w:%1 f:fam p:a p:b w:%2 p:c p:d").arg(w1).arg(w2));
        const QVariantList over = r.model.heads(sec("fam", "b"));
        QCOMPARE(over.size(), 3);
        QCOMPARE(over.at(0).toMap().value("firstOfFamily").toBool(), true);
        QCOMPARE(over.at(0).toMap().value("projectId").toString(), QString());
        QCOMPARE(over.at(1).toMap().value("projectName").toString(), QStringLiteral("Leer A"));
        QCOMPARE(over.at(1).toMap().value("projectCount").toInt(), 0);
        QCOMPARE(over.at(2).toMap().value("projectCount").toInt(), 1);
        // Einklappen meldet sich auch an einem leeren Knoten; eine geschlossene Familie verbirgt.
        QSignalSpy changed(&r.model, &SidebarModel::changed);
        r.model.setCollapsed(QStringLiteral("project"), QStringLiteral("a"), true);
        QVERIFY(changed.size() >= 1);
        QCOMPARE(shown(), QStringLiteral("w:%1 f:fam p:a+ p:b w:%2 p:c p:d").arg(w1).arg(w2));
        r.model.setCollapsed(QStringLiteral("family"), QStringLiteral("fam"), true);
        QCOMPARE(shown(), QStringLiteral("w:%1 f:fam+ p:d").arg(w1));
        r.model.setCollapsed(QStringLiteral("family"), QStringLiteral("fam"), false);
        // Umbenannt: Kein Platz ändert sich, der Kopf erfährt es trotzdem.
        changed.clear();
        r.project("c", "Neu", "fam");
        QCOMPARE(changed.size(), 1);
        QCOMPARE(r.model.trailingHeads().first().toMap().value("projectName").toString(), QStringLiteral("Neu"));
        // Das Fenster geht: Der Knoten behält seinen Kopf.
        r.windows.closeWindow(r.windows.rowForId(w2));
        QCOMPARE(shown(), QStringLiteral("w:%1 f:fam p:a+ p:b p:c p:d").arg(w1));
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

    // Eine Zugehörigkeit zu einem Knoten, den es nicht gibt (beschädigte oder ältere Ablage):
    // Das Fenster steht ohne Projekt da, statt aus der Leiste zu verschwinden.
    void windowOfAnUnknownNodeStays()
    {
        Rig r;
        r.addWindow(1);
        r.addWindow(2);
        r.set(1, NodeKind::Project, "weg", Role::Worker);
        QCOMPARE(r.titles(), QStringList({"w1", "w2"}));
        QVERIFY(!r.at(0, SidebarModel::InHierarchyRole).toBool());
    }

    // Beim Wiederherstellen kann das Layout vor der Sitzung da sein, die es nennt.
    void sessionArrivingAfterItsWindowPlacesIt()
    {
        Rig r;
        r.project("solo", "Solo");
        const int known = r.addSession(1);
        const int row = r.windows.createWindow(QStringLiteral("w2"));
        static_cast<Window *>(r.windows.windowAt(row))->setLayoutJson(onePane(1, known + 1));
        r.set(2, NodeKind::Project, "solo", Role::Worker);
        QVERIFY(!r.at(0, SidebarModel::InHierarchyRole).toBool());
        QSignalSpy structure(&r.model, &SidebarModel::structureChanged);
        r.windows.createWindow(QStringLiteral("w3"));   // ohne Aufbau: der Schalter schweigt
        QCOMPARE(structure.count(), 0);
        QCOMPARE(r.addSession(2), known + 1);
        QCOMPARE(structure.count(), 1);
        QVERIFY(r.model.hasStructure());
        r.model.setCollapsed("project", "solo", true);
        QCOMPARE(structure.count(), 1);
        QVERIFY(r.at(1, SidebarModel::InHierarchyRole).toBool());   // hinter dem Fenster ohne Projekt
    }

    // R10, Eigenschaft statt Beispiel: Eine zufällige Folge von Handgriffen (Fenster anlegen,
    // schließen, verschieben, gruppieren, Rollen, Knoten, Einklappen, zwei Panes). Nach JEDEM
    // Schritt steht jedes Fenster genau einmal in der Leiste, jede Sitzung bestimmt höchstens
    // einen Platz und hängt am richtigen Fenster, und jeder Abschnitt ist zusammenhängend.
    void randomSceneLosesNothing_data()
    {
        QTest::addColumn<quint32>("seed");
        for (quint32 s = 1; s <= 12; ++s) QTest::addRow("%u", s) << s;
    }
    void randomSceneLosesNothing()
    {
        QFETCH(quint32, seed);
        QRandomGenerator rnd(seed);
        Rig r;
        QAbstractItemModelTester tester(&r.model, QAbstractItemModelTester::FailureReportingMode::QtTest);
        const char *fams[] = {"f1", "f2"}, *projs[] = {"p1", "p2", "p3", "p4", "weg"};   // „weg“ gibt es nicht
        r.family("f1", "Eins");
        r.family("f2", "Zwei");
        for (int i = 0; i < 4; ++i) r.project(projs[i], projs[i], i < 2 ? "f1" : i == 2 ? "f2" : "");
        const Role roles[] = {Role::Coordinator, Role::Worker, Role::Reviewer, Role::Tester, Role::MetaCoordinator, Role::None};
        int next = 1, structured = 0, several = 0, moved = 0, hidden = 0;
        for (int step = 0; step < 160; ++step) {
            const int rows = r.windows.rowCount();
            // Höchstens EIN Zug je Ausdruck: Die Reihenfolge, in der Argumente ausgewertet werden,
            // legt C++ nicht fest. GCC zog anders als Clang, und dieselbe Saat ergab unter Linux
            // eine andere Szene, die zu wenig abdeckte.
            const auto any = [&](int n) { return int(rnd.bounded(n)); };
            const int op = rows < 3 ? 0 : any(11);
            if (op <= 1 && rows < 14) {
                const QString group = any(3) ? QString() : QStringLiteral("G%1").arg(any(2));
                r.addWindow(next++, group);
            }
            else if (op == 2) r.windows.closeWindow(any(rows));
            else if (op == 3) { const int from = any(rows), to = any(rows); r.windows.moveWindow(from, to); }
            else if (op == 4) {
                const int row = any(rows);
                r.windows.setWindowGroup(row, any(2) ? QString() : QStringLiteral("G%1").arg(any(2)));
            }
            else if (op == 5) r.store.clearMembership(uid(1 + any(next)));
            else if (op == 6) {
                const bool project = any(2);
                const char *id = project ? projs[any(4)] : fams[any(2)];
                r.model.setCollapsed(project ? "project" : "family", id, any(2));
            }
            else if (op == 7) {
                // Zwei beliebige Zeilen liegen selten im selben Knoten: Danach das erste
                // Nachbarpaar ab hier, das sich tauschen lässt.
                const int from = any(rows), to = any(rows);
                bool ok = r.model.moveInNode(from, to);
                for (int k = 0; k + 1 < rows && !ok; ++k) ok = r.model.moveInNode(k, k + 1);
                moved += ok;
            }
            else if (op == 8) {
                auto *w = static_cast<Window *>(r.windows.windowAt(any(rows)));
                const int extra = r.addSession(next++);
                w->setLayoutJson(twoPanes(r.nextPane, w->sessionIds().first(), r.nextPane + 1, extra));
                r.nextPane += 2;
            } else {   // Was die Regeln nicht erlauben, lehnt die Ablage ab; auch das gehört zur Szene.
                const bool fam = any(4) == 0;
                const QString who = uid(1 + any(next));
                const QString node = QString::fromLatin1(fam ? fams[any(2)] : projs[any(5)]);
                const Role role = roles[any(6)];
                (void)r.store.setMembership(Membership{who, {fam ? NodeKind::Family : NodeKind::Project, node}, role, {}});
            }

            const QByteArray where = QByteArray("Schritt ") + QByteArray::number(step) + ", Handgriff " + QByteArray::number(op);
            const int n = r.windows.rowCount();
            QVERIFY2(r.model.rowCount() == n, where);
            QSet<int> source, sids;
            QSet<QString> closedSections, headSections;
            QString last;
            for (int i = 0; i < n; ++i) {
                const int src = r.model.sourceRow(i);
                QVERIFY2(src >= 0 && src < n && !source.contains(src), where);
                source << src;
                QVERIFY2(r.model.rowForSource(src) == i, where);
                const int sid = r.at(i, SidebarModel::MemberSidRole).toInt();
                if (sid >= 0) {
                    QVERIFY2(!sids.contains(sid), where);
                    sids << sid;
                    QVERIFY2(static_cast<Window *>(r.windows.windowAt(src))->sessionIds().contains(sid), where);
                    ++structured;
                }
                several += !r.model.details(r.windows.windowAt(src)).value(QStringLiteral("others")).toList().isEmpty();
                hidden += r.at(i, SidebarModel::NodeCollapsedRole).toBool();
                const QString section = r.at(i, SidebarModel::SectionRole).toString();
                if (section.startsWith(kSep)) headSections.insert(section);
                if (i && section != last) closedSections << last;
                // Nur in der Hierarchie; Gruppen dürfen ohne Aufbau wie bisher verstreut stehen.
                if (section.startsWith(kSep)) QVERIFY2(!closedSections.contains(section), where);
                last = section;
            }
            // Je Familie und Projekt genau ein Kopf, auch ohne Fenster.
            QStringList heads;
            const auto gather = [&heads](const QVariantList &l) {
                for (const QVariant &v : l) {
                    const QVariantMap m = v.toMap();
                    if (m.value(QStringLiteral("firstOfFamily")).toBool()) heads << QStringLiteral("f:") + m.value(QStringLiteral("familyId")).toString();
                    if (const QString p = m.value(QStringLiteral("projectId")).toString(); !p.isEmpty()) heads << QStringLiteral("p:") + p;
                }
            };
            for (const QString &section : std::as_const(headSections)) gather(r.model.heads(section));
            gather(r.model.trailingHeads());
            heads.sort();
            QVERIFY2(heads == (QStringList{"f:f1", "f:f2", "p:p1", "p:p2", "p:p3", "p:p4"}), where + ": " + heads.join(QLatin1Char(' ')).toUtf8());
            // Die Köpfe zählen dieselben Fenster.
            int inNodes = 0;
            QSet<QString> familiesSeen;
            for (const QString &section : std::as_const(headSections)) {
                const QVariantMap h = r.model.header(section);
                const QString f = h.value(QStringLiteral("familyId")).toString();
                if (f.isEmpty()) inNodes += h.value(QStringLiteral("projectCount")).toInt();
                else if (!familiesSeen.contains(f)) { familiesSeen.insert(f); inNodes += h.value(QStringLiteral("familyCount")).toInt(); }
            }
            QVERIFY2(inNodes == sids.size(), where);
        }
        s_structured += structured; s_several += several; s_moved += moved; s_hidden += hidden;
    }
    void randomSceneCoveredTheCases()
    {
        if (!s_structured) QSKIP("gehört zu randomSceneLosesNothing");
        // Positivkontrolle: Die Szenen enthielten, wovon die Aussagen handeln.
        const QString seen = QStringLiteral("in der Hierarchie %1 (> 1000), mehrere Knoten %2 (> 50), umsortiert %3 (> 20), eingeklappt %4 (> 50)")
                                 .arg(s_structured).arg(s_several).arg(s_moved).arg(s_hidden);
        qInfo().noquote() << seen;
        QVERIFY2(s_structured > 1000 && s_several > 50 && s_moved > 20 && s_hidden > 50, qPrintable(seen));
    }

private:
    int s_structured = 0, s_several = 0, s_moved = 0, s_hidden = 0;
};

}  // namespace qtmux

QTEST_GUILESS_MAIN(qtmux::TestSidebarModel)
#include "tst_sidebarmodel.moc"
