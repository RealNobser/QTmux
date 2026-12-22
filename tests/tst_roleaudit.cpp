#include <QtTest>

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <optional>
#include <utility>

#include "RoleAudit.h"

#if !defined(Q_OS_WIN)
#  include <sys/stat.h>
#  include <unistd.h>
#endif

/// Rechte-Regel im Protokollmodus, Gui-frei (QTMUX-167, Stufe 2): Auflösung jeder Zielart
/// über eine Attrappe der Laufzeit, Urteile, Fehler der Beurteilung, und das Protokoll (Ring,
/// Datei mit Obergrenze, Zusammenfassen, Zähler, nie Inhalte).
namespace qtmux {

using namespace hierarchy;
using namespace roleaudit;
using roleaccess::Caller;
using roleaccess::Reason;

namespace {

/// Laufzeit-Attrappe. Sitzungen 1–5 (Kennungen c, w1, w2, x, u); Windows 10 [1], 11 [2, 3],
/// 12 [4], 13 [5]; Gruppen: 10 und 11 „A“, 12 und 13 ohne. Panes 100→1, 110→2, 111→3,
/// 120→4, 130→5. Aktiv: Window 11, Pane 110.
class FakeWorld final : public World {
public:
    QMap<int, QString> uids{{1, "c"}, {2, "w1"}, {3, "w2"}, {4, "x"}, {5, "u"}};
    QList<int> order{10, 11, 12, 13};
    QMap<int, QList<int>> windows{{10, {1}}, {11, {2, 3}}, {12, {4}}, {13, {5}}};
    QMap<int, QString> groups{{10, "A"}, {11, "A"}};
    QMap<int, QPair<int, int>> panes{{100, {10, 1}}, {110, {11, 2}}, {111, {11, 3}}, {120, {12, 4}}, {130, {13, 5}}};
    int active = 11;
    int activePaneId = 110;
    QMap<int, QList<int>> senders;
    QList<QList<int>> listing;
    bool listingSet = false;

    QString uidOf(int id) const override { return uids.value(id); }
    QList<int> allSessions() const override { return uids.keys(); }
    QList<int> windowOrder() const override { return order; }
    std::optional<QList<int>> sessionsOfWindow(int w) const override
    {
        if (!windows.contains(w)) return std::nullopt;
        return windows.value(w);
    }
    QString groupOfWindow(int w) const override { return groups.value(w); }
    int windowOfSession(int s) const override
    {
        for (auto it = windows.cbegin(); it != windows.cend(); ++it)
            if (it.value().contains(s)) return it.key();
        return -1;
    }
    int windowOfPane(int p) const override { return panes.contains(p) ? panes.value(p).first : -1; }
    int sessionOfPane(int p) const override { return panes.contains(p) ? panes.value(p).second : -1; }
    int activeWindow() const override { return active; }
    int activePane() const override { return activePaneId; }
    QList<QList<int>> listingEntries(const QString &) const override
    {
        if (listingSet) return listing;
        QList<QList<int>> out;
        for (int id : uids.keys()) out.append(QList<int>{id});
        return out;
    }
    QList<int> queueSenders(int s) const override { return senders.value(s); }
};

/// P1: Coordinator c, Worker w1 und w2. P2: Worker x. u ohne Zugehörigkeit.
Hierarchy bestand()
{
    Hierarchy h;
    Project p1;
    p1.id = "P1";
    p1.name = "Eins";
    Project p2;
    p2.id = "P2";
    p2.name = "Zwei";
    if (!h.upsertProject(p1) || !h.upsertProject(p2)) qFatal("upsertProject");
    auto put = [&h](const char *uid, const char *node, Role r) {
        if (!h.setMembership({uid, {NodeKind::Project, node}, r, {}})) qFatal("setMembership");
    };
    put("c", "P1", Role::Coordinator);
    put("w1", "P1", Role::Worker);
    put("w2", "P1", Role::Worker);
    put("x", "P2", Role::Worker);
    return h;
}

Evaluation judge(const QString &tool, const QJsonObject &args, const World &w,
                const Caller &caller = Caller::session("w1"))
{
    return evaluate(bestand(), caller, tool, args, w);
}

QString reasonOf(const Denial &d) { return roleaccess::reasonKey(d.decision.reason); }

}  // namespace

class TestRoleAudit : public QObject {
    Q_OBJECT

private slots:
    void modeKeys()
    {
        QCOMPARE(modeFromKey(""), Mode::Log);
        QCOMPARE(modeFromKey(" OFF "), Mode::Off);
        QCOMPARE(modeFromKey("log"), Mode::Log);
        QCOMPARE(modeFromKey("enforce"), Mode::Enforce);
        for (Mode m : {Mode::Off, Mode::Log, Mode::Enforce}) QCOMPARE(modeFromKey(modeKey(m)), m);
    }

    void callerFollowsTheDetectedProcess()
    {
        FakeWorld w;
        QCOMPARE(callerFor(w, 2, false, 2).sessionUid, QStringLiteral("w1"));
        // Widerspruch: Das Argument (1 = Coordinator) macht den Aufrufer nicht zum Coordinator.
        const Caller c = callerFor(w, 1, true, 2);
        QCOMPARE(c.kind, Caller::Kind::Session);
        QCOMPARE(c.sessionUid, QStringLiteral("w1"));
        QCOMPARE(callerFor(w, -1, false, -1).kind, Caller::Kind::Unrecognized);
        QCOMPARE(callerFor(w, 77, false, -1).kind, Caller::Kind::Unrecognized);   // gibt es nicht
    }

    void ownSessionIsAllowed()
    {
        FakeWorld w;
        for (const char *tool : {"read_screen", "send_text", "send_keys", "close_session"}) {
            const Evaluation ev = judge(tool, {{"id", 2}}, w);
            QVERIFY2(ev.denials.isEmpty() && ev.errors.isEmpty(), tool);
        }
        QVERIFY(judge("whoami", {}, w).denials.isEmpty());
        QVERIFY(judge("list_team", {}, w).denials.isEmpty());
        QVERIFY(judge("post_event", {{"text", "x"}}, w).denials.isEmpty());
    }

    void singleSessionDenied()
    {
        FakeWorld w;
        const Evaluation ev = judge("read_screen", {{"id", 3}}, w);
        QCOMPARE(ev.denials.size(), 1);
        QCOMPARE(ev.denials.first().targetUid, QStringLiteral("w2"));
        QCOMPARE(reasonOf(ev.denials.first()), QStringLiteral("not-visible"));
        QCOMPARE(ev.denials.first().check, 0);
    }

    void notRestrictedCallersAreNeverDenied_data()
    {
        QTest::addColumn<int>("kind");
        QTest::newRow("nicht erkannt") << int(Caller::Kind::Unrecognized);
        QTest::newRow("ohne zugehörigkeit") << int(Caller::Kind::Session);
        QTest::newRow("mensch") << int(Caller::Kind::Human);
    }
    void notRestrictedCallersAreNeverDenied()
    {
        QFETCH(int, kind);
        FakeWorld w;
        Caller c = kind == int(Caller::Kind::Unrecognized) ? Caller::unrecognized()
                  : kind == int(Caller::Kind::Human)      ? Caller::human()
                                                          : Caller::session("u");
        for (const char *tool : {"read_screen", "send_text", "list_sessions", "set_theme", "create_session"})
            QVERIFY2(judge(tool, {{"id", 3}, {"broadcast", true}}, w, c).denials.isEmpty(), tool);
    }

    void broadcastChecksEverySession()
    {
        FakeWorld w;
        const Evaluation one = judge("send_text", {{"id", 2}, {"broadcast", false}}, w);
        QVERIFY(one.denials.isEmpty());
        const Evaluation all = judge("send_text", {{"id", 2}, {"broadcast", true}}, w);
        QCOMPARE(all.denials.size(), 1);
        QCOMPARE(all.denials.first().targetUid, QStringLiteral("c"));   // die erste fremde
    }

    void sourcesListOrFuture()
    {
        FakeWorld w;
        Evaluation ev = judge("subscribe_events", {}, w);
        QCOMPARE(ev.denials.size(), 1);
        QCOMPARE(reasonOf(ev.denials.first()), QStringLiteral("unbounded-target"));
        ev = judge("subscribe_events", {{"sources", QJsonArray{}}}, w);
        QCOMPARE(reasonOf(ev.denials.first()), QStringLiteral("unbounded-target"));
        QVERIFY(judge("subscribe_events", {{"sources", QJsonArray{2}}}, w).denials.isEmpty());
        ev = judge("subscribe_events", {{"sources", QJsonArray{2, 3}}}, w);
        QCOMPARE(ev.denials.size(), 1);
        QCOMPARE(ev.denials.first().targetUid, QStringLiteral("w2"));
        // Ungültige Kennungen: ein Fehler der Beurteilung, nicht still gestrichen.
        for (const QJsonValue &bad : {QJsonValue("2"), QJsonValue(0), QJsonValue(-1), QJsonValue(2.5), QJsonValue(99)}) {
            ev = judge("subscribe_events", {{"sources", QJsonArray{2, bad}}}, w);
            QVERIFY(ev.denials.isEmpty());
            QCOMPARE(ev.errors.size(), 1);
            QCOMPARE(ev.errors.first().key, QStringLiteral("target-unresolved"));
            QCOMPARE(ev.errors.first().check, 1);
        }
    }

    void windowsPanesAndActive()
    {
        FakeWorld w;
        // Fokus (entschieden F12): für eine Rolle immer abgelehnt, auch zur eigenen Sitzung,
        // und ohne Ziel aufzulösen (ein Eintrag, kein Fehler).
        for (const char *tool : {"focus_session", "focus_window", "focus_pane", "zoom_pane"}) {
            const Evaluation ev = judge(tool, {{"id", 2}, {"windowId", 11}, {"paneId", 110}}, w);
            QVERIFY2(ev.errors.isEmpty(), tool);
            QCOMPARE(ev.denials.size(), 1);
            QCOMPARE(reasonOf(ev.denials.first()), QStringLiteral("focus-human-only"));
            QVERIFY(judge(tool, {{"id", 2}}, w, Caller::session("u")).denials.isEmpty());
        }
        Evaluation ev = judge("focus_session", {{"id", 2}}, w);
        w.windows[11] = {2};
        w.panes.remove(111);
        // Pane: mit und ohne paneId.
        QVERIFY(judge("close_pane", {{"paneId", 110}}, w).denials.isEmpty());
        QVERIFY(judge("close_pane", {}, w).denials.isEmpty());            // aktives Pane 110
        ev = judge("close_pane", {{"paneId", 120}}, w);
        QCOMPARE(ev.denials.first().targetUid, QStringLiteral("x"));
        ev = judge("close_pane", {{"paneId", 999}}, w);
        QCOMPARE(ev.errors.size(), 1);
        QVERIFY(ev.errors.first().detail.contains(QStringLiteral("999")));
        w.activePaneId = 120;
        QCOMPARE(judge("close_pane", {}, w).denials.first().targetUid, QStringLiteral("x"));
        // Aktives Window als Ziel (split_pane bleibt bei „umordnen, aktives Window“).
        w.active = 12;
        QCOMPARE(judge("split_pane", {}, w, Caller::session("c")).denials.first().targetUid, QStringLiteral("x"));
        w.active = 10;
        QVERIFY(judge("split_pane", {}, w, Caller::session("c")).denials.isEmpty());
        w.active = 12;
        // Window unbekannt: Fehler, kein Urteil.
        ev = judge("close_window", {{"windowId", 77}}, w);
        QVERIFY(ev.denials.isEmpty());
        QCOMPARE(ev.errors.size(), 1);
        // Kein aktives Window: leere Auflösung, für eine Rolle abgelehnt.
        w.active = -1;
        ev = judge("split_pane", {}, w);
        QCOMPARE(reasonOf(ev.denials.last()), QStringLiteral("empty-target"));
    }

    /// Ein optional genanntes Ziel, das sich zu nichts auflöst, wird vermerkt (für
    /// `roleenforce::judge`); ein leeres oder fehlendes Argument nicht.
    void namedOptionalTargetThatResolvesToNothing()
    {
        FakeWorld w;
        QCOMPARE(judge("set_window_group", {{"windowId", 10}, {"group", "gibt-es-nicht"}}, w).namedButEmpty,
                 QList<int>{1});
        QVERIFY(judge("set_window_group", {{"windowId", 10}, {"group", ""}}, w).namedButEmpty.isEmpty());
        QVERIFY(judge("set_window_group", {{"windowId", 10}}, w).namedButEmpty.isEmpty());
        QVERIFY(judge("set_window_group", {{"windowId", 10}, {"group", "A"}}, w).namedButEmpty.isEmpty());
    }

    void groupsAndNeighbourSection()
    {
        FakeWorld w;
        // set_window_group ohne Zielgruppe: nur das Window (10 = Coordinator) zählt.
        Evaluation ev = judge("set_window_group", {{"windowId", 10}, {"group", ""}}, w);
        QCOMPARE(ev.denials.size(), 1);
        QCOMPARE(ev.denials.first().check, 0);
        // Zielgruppe A enthält fremde Sitzungen.
        w.windows[10] = {2};
        w.windows[11] = {2};
        w.windows[13] = {2};
        ev = judge("set_window_group", {{"windowId", 13}, {"group", "A"}}, w);
        QVERIFY(ev.denials.isEmpty());
        w.windows[11] = {2, 3};
        ev = judge("set_window_group", {{"windowId", 13}, {"group", "A"}}, w);
        QCOMPARE(ev.denials.size(), 1);
        QCOMPARE(ev.denials.first().check, 1);
        // move_group: übersprungene Sektion nach unten ist Window 12 (x).
        w.windows[11] = {2};
        ev = judge("move_group", {{"name", "A"}, {"direction", "down"}}, w);
        QCOMPARE(ev.denials.size(), 1);
        QCOMPARE(ev.denials.first().targetUid, QStringLiteral("x"));
        QCOMPARE(ev.denials.first().targetKind, mcptoolroles::TargetKind::NeighbourSection);
        // Ganz oben, Richtung up: keine Nachbarsektion → leer → für die Rolle abgelehnt.
        ev = judge("move_group", {{"name", "A"}, {"direction", "up"}}, w);
        QCOMPARE(reasonOf(ev.denials.first()), QStringLiteral("empty-target"));
        ev = judge("move_group", {{"name", "A"}, {"direction", "seitwärts"}}, w);
        QCOMPARE(ev.errors.size(), 1);
        // Der Gruppenname steht in keinem Fehlertext.
        QVERIFY(!ev.errors.first().detail.contains(QStringLiteral("A")) || ev.errors.first().detail == QStringLiteral("direction"));
    }

    void createAndFocus()
    {
        FakeWorld w;
        Evaluation ev = judge("create_session", {}, w);
        QCOMPARE(ev.denials.size(), 1);
        QCOMPARE(reasonOf(ev.denials.first()), QStringLiteral("create-not-permitted"));
        ev = judge("create_session", {{"focus", true}}, w);
        QCOMPARE(ev.denials.size(), 2);
        QCOMPARE(reasonOf(ev.denials.at(1)), QStringLiteral("focus-human-only"));
        // Der Coordinator erschafft, aber nicht mit Fokus.
        ev = judge("create_session", {{"focus", true}}, w, Caller::session("c"));
        QCOMPARE(ev.denials.size(), 1);
        QCOMPARE(reasonOf(ev.denials.first()), QStringLiteral("focus-human-only"));
        QVERIFY(judge("create_session", {{"focus", false}}, w, Caller::session("c")).denials.isEmpty());
        // Der Coordinator darf an seinem Projekt erschaffen.
        QVERIFY(judge("create_session", {}, w, Caller::session("c")).denials.isEmpty());
    }

    /// N7: Die Ablehnung „Höchstzahl erreicht“ nennt, wie viele der gezählten Sitzungen gerade
    /// nicht laufen (eine Zugehörigkeit fällt nur beim Schließen weg).
    void sessionLimitNamesSessionsThatAreNotRunning()
    {
        Hierarchy h = bestand();
        Project p1 = *h.project("P1");
        p1.maxSessions = 4;
        QVERIFY(h.upsertProject(p1));
        QVERIFY(h.setMembership({"weg", {NodeKind::Project, "P1"}, Role::Worker, {}}));   // läuft nicht
        FakeWorld w;
        Evaluation ev = evaluate(h, Caller::session("c"), "create_session", {}, w);
        QCOMPARE(ev.denials.size(), 1);
        QCOMPARE(reasonOf(ev.denials.first()), QStringLiteral("session-limit-reached"));
        QCOMPARE(ev.denials.first().notRunning, 1);
        const QList<Entry> es = entriesFor(h, Caller::session("c"), "create_session", ev);
        QCOMPARE(es.size(), 1);
        QCOMPARE(es.first().toJson().value("notRunning").toInt(-1), 1);
        // Läuft auch w2 nicht mehr: 2.
        w.uids.remove(3);
        QCOMPARE(evaluate(h, Caller::session("c"), "create_session", {}, w).denials.first().notRunning, 2);
        // Andere Ablehnungen tragen das Feld nicht.
        const Evaluation other = evaluate(h, Caller::session("w1"), "create_session", {}, w);
        QCOMPARE(other.denials.first().notRunning, -1);
        QVERIFY(!entriesFor(h, Caller::session("w1"), "create_session", other).first().toJson().contains("notRunning"));
    }

    void listingsPerEntry()
    {
        FakeWorld w;
        Evaluation ev = judge("list_sessions", {}, w);
        // w1 sieht nur sich: c, w2, x, u erscheinen nicht.
        QCOMPARE(ev.denials.size(), 4);
        for (const Denial &d : ev.denials) QCOMPARE(d.withheld, 1);
        w.listingSet = true;
        w.listing = {{2, 3}, {2}, {}};          // gemischt, ganz, ohne Sitzung
        ev = judge("list_windows", {}, w);
        QCOMPARE(ev.denials.size(), 1);
        QCOMPARE(ev.denials.first().targetUid, QStringLiteral("w2"));
        QCOMPARE(ev.denials.first().withheld, 1);
        // Der Coordinator sieht sein Projekt ganz.
        w.listing = {{1, 2, 3}};
        QVERIFY(judge("list_windows", {}, w, Caller::session("c")).denials.isEmpty());
    }

    void queueSenders()
    {
        FakeWorld w;
        QVERIFY(judge("queue_text", {{"id", 2}}, w).denials.isEmpty());   // leer: nichts zu prüfen
        w.senders[2] = {0, 3, 2};                                          // Mensch, w2, sich
        Evaluation ev = judge("queue_text", {{"id", 2}}, w);
        QCOMPARE(ev.denials.size(), 1);
        QCOMPARE(ev.denials.first().targetUid, QStringLiteral("w2"));
        QCOMPARE(ev.denials.first().check, 1);
    }

    void unknownToolAndMissingArguments()
    {
        FakeWorld w;
        Evaluation ev = judge("gibt_es_nicht", {{"id", 3}}, w);
        QVERIFY(ev.denials.isEmpty() && ev.errors.isEmpty());
        ev = judge("read_screen", {}, w);
        QCOMPARE(ev.errors.size(), 1);
        QCOMPARE(ev.errors.first().detail, QStringLiteral("id"));
        ev = judge("read_screen", {{"id", "3"}}, w);
        QCOMPARE(ev.errors.size(), 1);
    }

    // --- Protokoll ---

    void entriesCarryNoContent()
    {
        FakeWorld w;
        const QJsonObject args{{"id", 1}, {"text", "GEHEIMER-TEXT-4711"}, {"broadcast", true}};
        const Evaluation ev = judge("send_text", args, w);
        QVERIFY(!ev.denials.isEmpty());
        const QList<Entry> es = entriesFor(bestand(), Caller::session("w1"), "send_text", ev);
        QVERIFY(!es.isEmpty());
        for (const Entry &e : es) {
            const QByteArray line = QJsonDocument(e.toJson()).toJson(QJsonDocument::Compact);
            QVERIFY2(!line.contains("GEHEIMER-TEXT"), line.constData());
            QVERIFY(line.contains("\"tool\":\"send_text\""));
            QVERIFY(line.contains("\"reason\":\"not-controllable\""));
            QCOMPARE(e.callerRole, QStringLiteral("worker"));
        }
    }

    void mergesEqualEntriesWithinTheWindow()
    {
        AuditLog log({}, AuditLimits{16, 1 << 20, 1000});
        Entry e;
        e.tool = "read_screen";
        e.callerUid = "w1";
        e.callerRole = "worker";
        e.decision = QJsonObject{{"reason", "not-visible"}};
        for (int i = 0; i < 50; ++i) log.record(e, 10'000 + i * 10);   // Schleife eines Agenten
        QCOMPARE(log.recent().size(), 1);
        QCOMPARE(log.recent().first().count, 50);
        log.record(e, 10'000 + 49 * 10 + 1001);                          // Fenster vorbei
        QCOMPARE(log.recent().size(), 2);
        Entry other = e;
        other.targetUid = "w2";
        log.record(other, 20'000);
        QCOMPARE(log.recent().size(), 3);
        QCOMPARE(log.counters().value("not-visible").toObject().value("worker").toInt(), 52);
    }

#if !defined(Q_OS_WIN)
    static Entry deniedEntry(const QString &target)
    {
        Entry e;
        e.tool = "read_screen";
        e.callerRole = "worker";
        e.targetUid = target;
        e.decision = QJsonObject{{"reason", "not-visible"}};
        return e;
    }

    /// N4: Liegt an der Stelle der Datei ein FIFO, wird nicht geöffnet (das Öffnen blockierte
    /// sonst für immer); der Eintrag bleibt im Ring, `lastError` nennt den Grund.
    void aFifoIsNotOpened()
    {
        QTemporaryDir d;
        const QString path = d.filePath("role-audit.jsonl");
        QCOMPARE(::mkfifo(QFile::encodeName(path).constData(), 0600), 0);
        AuditLog log(path, AuditLimits{16, 1 << 20, 0});
        log.record(deniedEntry("t1"), 1000);
        log.flush(0, true);                                   // darf nicht blockieren
        QCOMPARE(log.recent().size(), 1);
        QVERIFY2(log.lastError().contains("not a regular file"), qPrintable(log.lastError()));
        QVERIFY(!QFileInfo(path).isFile());                   // der FIFO steht noch
    }

    /// N4: Über einen Verweis wird nicht in dessen Ziel geschrieben.
    void aLinkIsNotFollowed()
    {
        QTemporaryDir d;
        const QString target = d.filePath("fremd.txt");
        const QString path = d.filePath("role-audit.jsonl");
        QFile t(target);
        QVERIFY(t.open(QIODevice::WriteOnly));
        t.write("fremd\n");
        t.close();
        QVERIFY(QFile::link(target, path));
        AuditLog log(path, AuditLimits{16, 1 << 20, 0});
        log.record(deniedEntry("t1"), 1000);
        log.flush(0, true);
        QVERIFY(t.open(QIODevice::ReadOnly));
        QCOMPARE(t.readAll(), QByteArray("fremd\n"));
        QVERIFY2(log.lastError().contains("link"), qPrintable(log.lastError()));
    }

    /// N4: Ist die zweite Generation keine reguläre Datei, wird nicht weitergeschoben und nichts
    /// entfernt; die volle Datei bleibt, wie sie ist.
    void aStrangeSecondGenerationIsLeftAlone()
    {
        QTemporaryDir d;
        const QString path = d.filePath("role-audit.jsonl");
        QVERIFY(QDir().mkpath(path + ".1"));
        QFile marker(path + ".1/inhalt");
        QVERIFY(marker.open(QIODevice::WriteOnly));
        marker.close();
        AuditLog log(path, AuditLimits{64, 600, 0});
        for (int i = 0; i < 20; ++i) log.record(deniedEntry(QStringLiteral("ziel-%1").arg(i)), 1000 + i);
        log.flush(0, true);
        QVERIFY(QFileInfo(path + ".1").isDir());
        QVERIFY(QFileInfo::exists(path + ".1/inhalt"));
        QVERIFY(QFileInfo(path).size() <= 600);
        QVERIFY2(log.lastError().contains(".1"), qPrintable(log.lastError()));
    }
#endif

    /// N3: Ein fremder Werkzeugname steht weder im Ring noch in der Datei in voller Länge, und
    /// verschiedene fremde Namen werden zu EINEM Eintrag zusammengefasst.
    void anUnknownToolNameIsNeverKept()
    {
        QTemporaryDir d;
        const QString path = d.filePath("role-audit.jsonl");
        AuditLog log(path, AuditLimits{512, 1 << 20, 10'000});
        Entry e;
        e.kind = Entry::Kind::Error;
        e.error = "exception";
        e.callerRole = "worker";
        for (int i = 0; i < 100; ++i) {
            e.tool = QStringLiteral("ZZ-FREMD-%1-").arg(i) + QString(4096, QLatin1Char('z'));
            log.record(e, 1000 + i);
        }
        QCOMPARE(log.recent().size(), 1);
        QCOMPARE(log.recent().first().tool, QString::fromLatin1(kUnknownTool));
        QCOMPARE(log.recent().first().count, 100);
        log.flush(0, true);
        QFile f(path);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray all = f.readAll();
        QVERIFY(!all.contains("ZZ-FREMD"));
        QVERIFY2(all.size() < 1024, qPrintable(QString::number(all.size())));
        // Gegenprobe: ein bekanntes Werkzeug behält seinen Namen.
        QCOMPARE(toolKey(QStringLiteral("read_screen")), QStringLiteral("read_screen"));
        QCOMPARE(toolKey(QStringLiteral("read_screenX")), QString::fromLatin1(kUnknownTool));
    }

    /// N2: Eine Schleife, die schneller wiederholt als das Fenster, erreicht trotzdem die Datei,
    /// spätestens ein Fenster nach dem Beginn eines Eintrags. Die Summe der Zähler in der Datei
    /// ist am Ende genau die Zahl der Ablehnungen: nichts doppelt, nichts verloren.
    void aLoopReachesTheFileWithinOneWindow()
    {
        QTemporaryDir d;
        const QString path = d.filePath("role-audit.jsonl");
        AuditLog log(path, AuditLimits{512, 1 << 20, 10'000});
        Entry e;
        e.tool = "send_text";
        e.callerUid = "w1";
        e.callerRole = "worker";
        e.decision = QJsonObject{{"reason", "not-controllable"}};
        const auto fileCounts = [&path] {
            QFile f(path);
            qint64 sum = 0;
            int lines = 0;
            if (f.open(QIODevice::ReadOnly)) {
                for (const QByteArray &l : f.readAll().split('\n')) {
                    if (l.isEmpty()) continue;
                    ++lines;
                    sum += QJsonDocument::fromJson(l).object().value("count").toInteger();
                }
            }
            return std::pair<int, qint64>{lines, sum};
        };
        for (int i = 0; i < 120; ++i) {
            const qint64 now = 1'000'000 + qint64(i) * 5'000;   // alle fünf Sekunden
            log.record(e, now);
            log.flush(now);                                       // wie der Zeitgeber der Ablage
            if (i == 3) QVERIFY2(fileCounts().first >= 1, "nach 15 s noch nichts in der Datei");
        }
        // Höchstens die letzten drei Aufrufe (ein Fenster) stehen noch offen.
        const auto [linesBefore, sumBefore] = fileCounts();
        QVERIFY2(sumBefore >= 117, qPrintable(QString::number(sumBefore)));
        log.flush(0, true);
        const auto [lines, sum] = fileCounts();
        QCOMPARE(sum, qint64(120));
        QVERIFY(lines > linesBefore || sumBefore == 120);
        QVERIFY2(lines >= 40, qPrintable(QString::number(lines)));   // je höchstens drei zusammen
    }

    void fileIsBoundedAndRotates()
    {
        QTemporaryDir d;
        const QString path = d.filePath("role-audit.jsonl");
        AuditLog log(path, AuditLimits{8, 2000, 0});
        Entry e;
        e.tool = "read_screen";
        e.callerRole = "worker";
        e.decision = QJsonObject{{"reason", "not-visible"}};
        for (int i = 0; i < 200; ++i) {
            e.targetUid = QStringLiteral("ziel-%1").arg(i);   // je ein eigener Eintrag
            log.record(e, 1000 + i * 10);
        }
        log.flush(1'000'000, true);
        QVERIFY(QFileInfo::exists(path));
        QVERIFY(QFileInfo::exists(path + ".1"));
        QVERIFY(!QFileInfo::exists(path + ".2"));
        QVERIFY2(QFileInfo(path).size() <= 2000, qPrintable(QString::number(QFileInfo(path).size())));
        QVERIFY(QFileInfo(path + ".1").size() <= 2000);
        QCOMPARE(log.recent().size(), 8);                     // Ring begrenzt
        // Die jüngsten Einträge stehen in der aktuellen Datei, jede Zeile ist JSON.
        QFile f(path);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QList<QByteArray> lines = f.readAll().trimmed().split('\n');
        QVERIFY(!lines.isEmpty());
        for (const QByteArray &l : lines) QVERIFY2(QJsonDocument::fromJson(l).isObject(), l.constData());
        QVERIFY(lines.last().contains("ziel-199"));
        QVERIFY(log.lastError().isEmpty());
    }

    /// Ein Eintrag, der aus dem Ring fällt, bevor sein Fenster vorbei ist, geht nicht verloren.
    void evictedOpenEntryIsWritten()
    {
        QTemporaryDir d;
        const QString path = d.filePath("a.jsonl");
        AuditLog log(path, AuditLimits{2, 1 << 20, 1'000'000});
        Entry e;
        e.tool = "t";
        e.decision = QJsonObject{{"reason", "not-visible"}};
        for (int i = 0; i < 3; ++i) {
            e.targetUid = QString::number(i);
            log.record(e, 1000 + i);
        }
        QFile f(path);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray all = f.readAll();
        QVERIFY2(all.contains("\"targetUid\":\"0\""), all.constData());
        QVERIFY(log.hasPending());
    }

    void errorEntriesAreCountedSeparately()
    {
        FakeWorld w;
        const Evaluation ev = judge("close_window", {{"windowId", 77}}, w);
        const QList<Entry> es = entriesFor(bestand(), Caller::session("w1"), "close_window", ev);
        QCOMPARE(es.size(), 1);
        QCOMPARE(es.first().kind, Entry::Kind::Error);
        QCOMPARE(es.first().counterKey(), QStringLiteral("error:target-unresolved"));
        QCOMPARE(es.first().toJson().value("detail").toString(), QStringLiteral("window 77"));
    }
};

}  // namespace qtmux

QTEST_GUILESS_MAIN(qtmux::TestRoleAudit)
#include "tst_roleaudit.moc"
