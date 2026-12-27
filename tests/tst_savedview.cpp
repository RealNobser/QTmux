#include <QtTest>
#include "OwnSettings.h"
#include "TestSpeaks.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>

#include <functional>

#include "SavedView.h"
#include "Session.h"
#include "SessionModel.h"

/// Das Format der gespeicherten Sicht (QTMUX-210): hin und zurück, Grenzen, was abgelehnt wird und was einzeln
/// wegfällt. Nach jedem abgelehnten Lesen ist das Ziel unverändert (`refuses`).
namespace qtmux {

using namespace savedview;
using RE = Result::Error;

namespace {

QString uid(int n) { return QStringLiteral("00000000-0000-4000-8000-%1").arg(n, 12, 10, QLatin1Char('0')); }

SessionEntry shell(int n, const QString &dir = QStringLiteral("/home/anna/projekt"))
{
    SessionEntry s;
    s.uid = uid(n);
    s.workingDir = dir;
    return s;
}

Layout split(Qt::Orientation o, const QList<Layout> &children, const QList<double> &sizes = {})
{
    Layout l;
    l.orientation = o;
    l.children = children;
    l.sizes = sizes;
    return l;
}

/// Drei Ebenen Teilung, jede Art von Sitzung, jedes Feld einmal belegt.
SavedView full()
{
    SessionEntry a = shell(1);
    a.program = QStringLiteral("/bin/zsh -l");
    a.agentId = QStringLiteral("claude");
    a.agentCommand = QStringLiteral("claude --model claude-opus-5-6 \"Übersicht prüfen\"");
    a.agentSessionRef = QStringLiteral("0b1c2d3e-aaaa-4bbb-8ccc-1234567890ab");
    a.agentModel = QStringLiteral("claude-opus-5-6[1m]");
    a.node = hierarchy::NodeRef{hierarchy::NodeKind::Project, QStringLiteral("p1")};
    a.role = hierarchy::Role::Reviewer;
    a.reviewProfile = QStringLiteral("intern");
    a.history = QByteArray("\x1b[31mrot\x1b[0m\r\n\0\xff", 16);

    SessionEntry b;
    b.uid = uid(2);
    b.kind = SessionKind::Ssh;
    b.host = QStringLiteral("server.example");
    b.sshPort = 2222;
    b.user = QStringLiteral("anna");
    b.identity = QStringLiteral("/home/anna/.ssh/id_ed25519");
    b.node = hierarchy::NodeRef{hierarchy::NodeKind::Family, QStringLiteral("f1")};
    b.role = hierarchy::Role::MetaCoordinator;

    SessionEntry c;
    c.uid = uid(3);
    c.kind = SessionKind::Serial;
    c.serialPort = QStringLiteral("/dev/ttyUSB0");
    c.baud = 9600;

    SessionEntry d;
    d.uid = uid(4);
    d.kind = SessionKind::Plugin;
    d.pluginId = QStringLiteral("com.example.echo");
    d.pluginType = QStringLiteral("echo");

    SavedWindow w1;
    w1.name = QStringLiteral("Entwicklung  mit zwei Leerzeichen");
    w1.group = QStringLiteral("Gruppe „Süd“");
    w1.sessions = {a, b, c, d};
    w1.activeSession = 2;
    w1.layout = split(Qt::Horizontal,
                      {Layout::pane(3), split(Qt::Vertical, {Layout::pane(0), split(Qt::Horizontal, {Layout::pane(2), Layout::pane(1)}, {0.1, 0.9})},
                                              {0.3333333333333333, 0.6666666666666666})},
                      {0.25, 0.75});
    SavedWindow w2;
    w2.sessions = {shell(5, {})};

    SavedView v;
    v.id = uid(900);
    v.name = QStringLiteral("Montag früh");
    v.createdMs = 1798156417123;
    v.installation = uid(901);
    v.windows = {w1, w2};
    v.activeWindow = 1;
    v.appearance.sidebarWidth = 260;
    v.appearance.sidebarCollapsed = true;
    v.appearance.statusBarVisible = false;
    v.appearance.collapsedGroups = {QStringLiteral("Gruppe „Süd“")};
    v.appearance.geometry = QRect(-1200, 40, 1440, 900);
    v.settings = {{"ui/language", "de"}, {"window/terminalFontSize", 14}, {"window/copyOnSelect", true},
                  {"hotkeys/newTab", QJsonArray{"Ctrl+T", "Ctrl+Shift+T"}}, {"colorSchemes/eigen", "{\n  \"bg\": 1\n}"}};
    hierarchy::Hierarchy h;
    if (!h.upsertFamily({QStringLiteral("f1"), QStringLiteral("Familie")})) qFatal("upsertFamily");
    hierarchy::Project p;
    p.id = QStringLiteral("p1");
    p.name = QStringLiteral("Projekt");
    p.familyId = QStringLiteral("f1");
    p.dirs = {{QStringLiteral("/home/anna/projekt"), hierarchy::DirKind::GitRoot}};
    p.reviewProfiles = {QStringLiteral("intern")};
    p.gates = {{hierarchy::GateKind::Review, QStringLiteral("intern"), {}, {}, QStringLiteral("Zeile 1\nZeile 2")}};
    if (!h.upsertProject(p)) qFatal("upsertProject");
    v.structure = h;
    v.rights = Rights{roleaudit::Mode::Enforce, roleenforce::UnknownCaller::Read};
    return v;
}

SavedView simple()
{
    SavedView v;
    v.id = uid(900);
    v.name = QStringLiteral("Einfach");
    v.installation = uid(901);
    SavedWindow w;
    w.name = QStringLiteral("Fenster");
    w.sessions = {shell(1), shell(2)};
    w.layout = split(Qt::Horizontal, {Layout::pane(0), Layout::pane(1)}, {0.5, 0.5});
    v.windows = {w};
    return v;
}

QJsonObject written(const SavedView &v)
{
    QByteArray json;
    const Result r = toJson(v, &json);
    if (!r.ok()) qFatal("toJson: %s", qPrintable(r.message));
    return QJsonDocument::fromJson(json).object();
}

QByteArray bytes(const QJsonObject &o) { return QJsonDocument(o).toJson(QJsonDocument::Compact); }

/// Ändert das erste Fenster bzw. die erste Sitzung einer geschriebenen Sicht.
QByteArray withWindow(const std::function<void(QJsonObject &)> &change, const SavedView &v = simple())
{
    QJsonObject root = written(v);
    QJsonArray windows = root["windows"].toArray();
    QJsonObject w = windows[0].toObject();
    change(w);
    windows[0] = w;
    root["windows"] = windows;
    return bytes(root);
}
QByteArray withSession(const QString &key, const QJsonValue &value)
{
    return withWindow([&](QJsonObject &w) {
        QJsonArray sessions = w["sessions"].toArray();
        QJsonObject s = sessions[0].toObject();
        s[key] = value;
        sessions[0] = s;
        w["sessions"] = sessions;
    });
}
QByteArray withRoot(const QString &key, const QJsonValue &value)
{
    QJsonObject root = written(simple());
    root[key] = value;
    return bytes(root);
}

/// Der Grund der Ablehnung; das Ziel muss dabei unverändert bleiben.
RE refuses(const QByteArray &json)
{
    static const SavedView before = full();   // der Aufbau vergibt eigene Kennungen, zwei gleichen sich nicht
    SavedView target = before;
    const Result r = fromJson(json, &target);
    if (r.ok()) return RE::None;
    if (!(target == before)) qFatal("Das Ziel wurde trotz Fehler geändert.");
    if (r.message.isEmpty()) qFatal("Ein Fehler ohne Satz.");
    return r.error;
}

}  // namespace

class TestSavedView : public QObject {
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QVERIFY(qtmux_test::useOwnSettings(QStringLiteral("savedview")));
    }

    void roundTripKeepsEverything()
    {
        const SavedView v = full();
        QByteArray json;
        const Result w = toJson(v, &json);
        QVERIFY2(w.ok(), qPrintable(w.message));
        QCOMPARE(w.cleaned, 0);
        QVERIFY(w.omitted.isEmpty());
        SavedView back;
        const Result r = fromJson(json, &back);
        QVERIFY2(r.ok(), qPrintable(r.message));
        QCOMPARE(r.cleaned, 0);
        QVERIFY(r.omitted.isEmpty());
        QCOMPARE(r.version, kFormatVersion);
        // Einzeln, damit ein Fehler sagt, wo er steckt.
        QCOMPARE(back.windows.size(), v.windows.size());
        for (int i = 0; i < v.windows.size(); ++i) {
            for (int k = 0; k < v.windows[i].sessions.size(); ++k) QVERIFY(back.windows[i].sessions[k] == v.windows[i].sessions[k]);
            QVERIFY(back.windows[i].layout == v.windows[i].layout);
        }
        QVERIFY(back.appearance == v.appearance);
        QCOMPARE(back.settings, v.settings);
        QVERIFY(back.structure == v.structure);
        QVERIFY(back.rights == v.rights);
        QVERIFY(back == v);
    }

    /// Ein neues Feld in `sessionConfig` fiele sonst still aus jeder Sicht.
    void sessionConfigTranslatesWithoutLoss()
    {
#ifdef Q_OS_WIN
        QSKIP("Braucht eine Shell; die Felder sind auf jeder Plattform dieselben.");
#else
        SessionModel model;
        const int row = model.createShellSession(QStringLiteral("/"), QStringLiteral("/bin/sh"));
        QVERIFY(row >= 0);
        const QVariantMap config = model.sessionConfig(row);
        const auto s = sessionFromConfig(config);
        QVERIFY(s);
        QCOMPARE(sessionToConfig(*s), config);
#endif
        const SavedView v = full();   // benannt: Die Schleife hielte nur eine Referenz in den Rückgabewert
        for (const SessionEntry &e : v.windows.first().sessions) {
            SessionEntry plain = e;   // Zugehörigkeit und Verlauf stehen nicht in sessionConfig
            plain.node.reset();
            plain.role = hierarchy::Role::None;
            plain.reviewProfile.clear();
            plain.history.clear();
            QVERIFY(sessionFromConfig(sessionToConfig(e)) == plain);
        }
        QVERIFY(!sessionFromConfig({{QStringLiteral("type"), 9}}));
    }

    /// Das Modell kommt aus der Sitzung, die Rolle aus dem Aufbau. Beide an einer Sitzung: Keines verdrängt das andere,
    /// und woher das Modell stammt, steht nicht in der Sicht: Zwei Herkünfte ergeben dieselbe Datei.
    void aModelAndARoleTravelTogether()
    {
#ifdef Q_OS_WIN
        QSKIP("Braucht eine Shell; die Felder sind auf jeder Plattform dieselben.");
#else
        SessionModel model;
        const int row = model.createShellSession(QStringLiteral("/"), QStringLiteral("/bin/sh"));
        QVERIFY(row >= 0);
        const QString name = QStringLiteral("claude-opus-5-6[1m]");
        const SavedView base = full();
        QByteArray firstJson;
        for (const AgentModelSource source : {AgentModelSource::Chosen, AgentModelSource::Switched}) {
            model.setAgentModel(row, name, source);
            QVariantMap config = model.sessionConfig(row);
            // Wird an der laufenden Shell gemessen; kurz nach dem Start steht dort noch der Ordner des Testprogramms.
            config[QStringLiteral("workingDir")] = QStringLiteral("/");
            QCOMPARE(config.value(QStringLiteral("agentModel")).toString(), name);
            const auto fromSession = sessionFromConfig(config);
            QVERIFY(fromSession);

            SavedView v = base;
            SessionEntry &e = v.windows.first().sessions.first();
            const SessionEntry member = e;
            e = *fromSession;
            e.node = member.node;
            e.role = hierarchy::Role::Worker;
            const SessionEntry saved = e;

            QByteArray json;
            const Result w = toJson(v, &json);
            QVERIFY2(w.ok(), qPrintable(w.message));
            QCOMPARE(w.cleaned, 0);
            if (firstJson.isEmpty()) firstJson = json;
            QCOMPARE(json, firstJson);
            SavedView back;
            const Result r = fromJson(json, &back);
            QVERIFY2(r.ok(), qPrintable(r.message));
            QCOMPARE(r.cleaned, 0);
            const SessionEntry &restored = back.windows.first().sessions.first();
            QCOMPARE(restored.agentModel, name);
            QCOMPARE(int(restored.role), int(hierarchy::Role::Worker));
            QVERIFY(restored.node == member.node);
            QVERIFY(restored == saved);
            QCOMPARE(sessionToConfig(restored), config);
        }
#endif
    }

    void refusesWhatIsNoView_data()
    {
        QTest::addColumn<QByteArray>("json");
        QTest::addColumn<int>("error");
        const auto row = [](const char *name, const QByteArray &json, RE e) { QTest::newRow(name) << json << int(e); };
        const QByteArray good = bytes(written(simple()));
        row("leer", {}, RE::Empty);
        row("nur Leerraum", " \n\t", RE::Empty);
        row("abgeschnitten", good.first(good.size() / 2), RE::NotJson);
        row("kein JSON", "Hallo", RE::NotJson);
        row("eine Liste", "[1,2]", RE::NotJson);
        row("fremdes JSON", R"({"name":"x"})", RE::Foreign);
        row("fremdes Format", withRoot("format", "qtmux-hierarchy"), RE::Foreign);
        row("neuere Fassung", withRoot("version", kFormatVersion + 1), RE::NewerVersion);
        row("viel neuere Fassung", withRoot("version", 1e300), RE::NewerVersion);
        row("Fassung null", withRoot("version", 0), RE::BadVersion);
        row("Fassung mit Bruch", withRoot("version", 1.5), RE::BadVersion);
        row("Fassung als Text", withRoot("version", "1"), RE::BadVersion);
    }
    void refusesWhatIsNoView()
    {
        QFETCH(QByteArray, json);
        QFETCH(int, error);
        QCOMPARE(int(refuses(json)), error);
    }

    void refusesWrongTypesAndValues_data()
    {
        QTest::addColumn<QByteArray>("json");
        const auto row = [](const char *name, const QByteArray &json) { QTest::newRow(name) << json; };
        row("Name als Zahl", withRoot("name", 5));
        row("Name fehlt", withRoot("name", ""));
        row("Kennung", withRoot("id", "../../etwas"));
        row("Installation", withRoot("installation", "annas-rechner"));
        row("Zeitpunkt negativ", withRoot("created", -1));
        row("Zeitpunkt riesig", withRoot("created", 1e18));
        row("Fenster als Objekt", withRoot("windows", QJsonObject()));
        row("ein Fenster als Zahl", withRoot("windows", QJsonArray{1}));
        row("aktives Fenster", withRoot("activeWindow", 7));
        row("Einstellungen als Liste", withRoot("settings", QJsonArray()));
        row("Einstellung als Objekt", withRoot("settings", QJsonObject{{"ui/language", QJsonObject()}}));
        row("Ansicht als Text", withRoot("appearance", "breit"));
        row("Fenstermaß", withRoot("appearance", QJsonObject{{"geometry", QJsonObject{{"x", 0}, {"y", 0}, {"width", 2147483647}, {"height", 5}}}}));
        row("Breite negativ", withRoot("appearance", QJsonObject{{"sidebarWidth", -5}}));
        row("Aufbau kaputt", withRoot("structure", QJsonObject{{"format", "x"}}));
        row("Stufe unbekannt", withRoot("rights", QJsonObject{{"mode", "alles"}, {"unknownCaller", "allow"}}));
        row("Startzeile als Zahl", withSession("agentCommand", 5));
        row("Art unbekannt", withSession("kind", "docker"));
        row("Rolle unbekannt", withSession("role", "chef"));
        row("Knotenart unbekannt", withSession("node", "firma"));
        row("Port mit Bruch", withSession("sshPort", 22.5));
        row("Verlauf kein Base64", withSession("history", "%%%"));
        row("keine Sitzung", withWindow([](QJsonObject &w) { w["sessions"] = QJsonArray(); }));
        row("aktiver Bereich", withWindow([](QJsonObject &w) { w["activeSession"] = 2; }));
        row("Baum fehlt", withWindow([](QJsonObject &w) { w.remove("layout"); }));
        const QJsonObject zero{{"session", 0}}, one{{"session", 1}}, two{{"session", 2}};
        const auto tree = [&row](const char *name, const QJsonValue &layout) {
            row(name, withWindow([&](QJsonObject &w) { w["layout"] = layout; }));
        };
        const auto node = [](const QJsonArray &children) { return QJsonObject{{"orientation", "vertical"}, {"children", children}}; };
        tree("Sitzung ohne Platz", zero);
        tree("Sitzung zweimal im Baum", node({zero, one, zero}));
        tree("Stelle außerhalb", node({zero, one, two}));
        tree("Teilung mit einem Kind", node({zero, node({one})}));
        tree("Teilung ohne Kinder", node({zero, one, node({})}));
        tree("Richtung unbekannt", QJsonObject{{"orientation", "schräg"}, {"children", QJsonArray{zero, one}}});
        tree("Anteil als Text", QJsonObject{{"orientation", "vertical"}, {"children", QJsonArray{zero, one}}, {"sizes", QJsonArray{"halb", 0.5}}});
    }
    void refusesWrongTypesAndValues()
    {
        QFETCH(QByteArray, json);
        QCOMPARE(refuses(json), RE::Invalid);
    }

    void refusesDuplicateSessions()
    {
        QCOMPARE(refuses(withSession("uid", uid(2))), RE::Invalid);
        SavedView v = simple();
        v.windows << v.windows.first();   // dieselben Sitzungen in einem zweiten Fenster
        QByteArray json("unberührt");
        QCOMPARE(toJson(v, &json).error, RE::Invalid);
        // Ohne gültige Kennung sind zwei Sitzungen nicht dieselbe; sie fallen einzeln weg.
        SavedView two = simple();
        two.windows[0].sessions[0].uid.clear();
        two.windows[0].sessions[1].uid.clear();
        QByteArray other;
        const Result r = toJson(two, &other);
        QVERIFY(r.ok());
        QCOMPARE(r.omitted.size(), 2);
        QCOMPARE(json, QByteArray("unberührt"));
    }

    void refusesTooDeep()
    {
        const auto nested = [](int depth) {
            SavedView v = simple();
            SavedWindow &w = v.windows.first();
            w.sessions = {shell(0)};
            w.layout = Layout::pane(0);
            for (int i = 1; i <= depth; ++i) {
                w.sessions << shell(i);
                w.layout = split(Qt::Vertical, {w.layout, Layout::pane(i)});
            }
            return v;
        };
        QByteArray json;
        QVERIFY(toJson(nested(limits::kMaxSplitDepth), &json).ok());
        SavedView back;
        QVERIFY(fromJson(json, &back).ok());   // die Klammergrenze lässt die tiefste erlaubte Teilung durch
        QVERIFY(back == nested(limits::kMaxSplitDepth));
        QCOMPARE(toJson(nested(limits::kMaxSplitDepth + 1), &json).error, RE::TooDeep);

        // Dieselbe Teilung von außen: eine Stufe zu tief, noch unter der Klammergrenze.
        QJsonObject layout{{"session", 0}};
        for (int i = 1; i <= limits::kMaxSplitDepth + 1; ++i)
            layout = {{"orientation", "vertical"}, {"children", QJsonArray{layout, QJsonObject{{"session", i}}}}};
        QCOMPARE(refuses(withWindow([&](QJsonObject &w) { w["layout"] = layout; })), RE::TooDeep);

        // Weit darüber: abgelehnt, bevor das Zerlegen beginnt, auch wenn es kein gültiges JSON ist.
        QCOMPARE(refuses(QByteArray(5000000, '[')), RE::TooDeep);
        QCOMPARE(refuses(QByteArray(limits::kMaxJsonDepth + 1, '[')), RE::TooDeep);
        QCOMPARE(refuses(QByteArray(limits::kMaxJsonDepth, '[')), RE::NotJson);
        // Klammern in einem Text zählen nicht.
        SavedView v = simple();
        v.name = QString(limits::kMaxName / 2, QLatin1Char('[')) + QStringLiteral("\"\\[[[[");
        QVERIFY(toJson(v, &json).ok());
        QVERIFY(fromJson(json, &back).ok());
        QCOMPARE(back.name, v.name);
    }

    void refusesTooMany()
    {
        const auto many = [](int windows, int sessions) {
            SavedView v = simple();
            v.windows.clear();
            int n = 0;
            for (int i = 0; i < windows; ++i) {
                SavedWindow w;
                QList<Layout> panes;
                for (int k = 0; k < sessions; ++k) {
                    w.sessions << shell(++n);
                    panes << Layout::pane(k);
                }
                w.layout = sessions == 1 ? panes.first() : split(Qt::Horizontal, panes);
                v.windows << w;
            }
            return v;
        };
        QByteArray json;
        QVERIFY(toJson(many(limits::kMaxWindows, 1), &json).ok());
        QCOMPARE(toJson(many(limits::kMaxWindows + 1, 1), &json).error, RE::TooMany);
        QCOMPARE(toJson(many(1, limits::kMaxSessionsPerWindow + 1), &json).error, RE::TooMany);
        const int fullWindows = limits::kMaxSessions / limits::kMaxSessionsPerWindow;
        QVERIFY(toJson(many(fullWindows, limits::kMaxSessionsPerWindow), &json).ok());
        QCOMPARE(toJson(many(fullWindows + 1, limits::kMaxSessionsPerWindow), &json).error, RE::TooMany);

        // Von außen, am Schreiben vorbei.
        QJsonObject root = written(many(1, 1));
        const QJsonObject w = root["windows"].toArray().first().toObject();
        QJsonArray windows;
        for (int i = 0; i <= limits::kMaxWindows; ++i) windows << w;
        QCOMPARE(refuses(withRoot("windows", windows)), RE::TooMany);
        QJsonArray sessions;
        for (int i = 0; i <= limits::kMaxSessionsPerWindow; ++i) sessions << w["sessions"].toArray().first();
        QCOMPARE(refuses(withWindow([&](QJsonObject &o) { o["sessions"] = sessions; })), RE::TooMany);
        QJsonArray groups;
        for (int i = 0; i <= limits::kMaxCollapsedGroups; ++i) groups << QStringLiteral("g");
        QCOMPARE(refuses(withRoot("appearance", QJsonObject{{"collapsedGroups", groups}})), RE::TooMany);
        QJsonObject settings;
        for (int i = 0; i <= limits::kMaxSettings; ++i) settings[QStringLiteral("hotkeys/%1").arg(i)] = "x";
        QCOMPARE(refuses(withRoot("settings", settings)), RE::TooMany);
    }

    void refusesTooLarge()
    {
        QByteArray json = bytes(written(simple()));
        json.append(QByteArray(limits::kMaxFileBytes - json.size(), ' '));
        QCOMPARE(refuses(json), RE::None);
        QCOMPARE(refuses(json + ' '), RE::TooLarge);

        // Beim Schreiben: zu groß auch ohne einen einzigen Verlauf (drei Bytes je Zeichen).
        SavedView v = simple();
        for (int i = 0; i < 400; ++i) v.settings[QStringLiteral("hotkeys/%1").arg(i)] = QString(limits::kMaxSettingText, QChar(0x20ac));
        QByteArray out("unberührt");
        QCOMPARE(toJson(v, &out).error, RE::TooLarge);
        QCOMPARE(out, QByteArray("unberührt"));
    }

    /// Jeder Verlauf ist erlaubt, zusammen sind sie zu viel: Die größten fallen weg, die Sicht wird gespeichert.
    void historiesTogetherOverTheLimitAreOmitted()
    {
        SavedView v = simple();
        SavedWindow &w = v.windows.first();
        w.sessions.clear();
        QList<Layout> panes;
        for (int i = 0; i < 8; ++i) {
            w.sessions << shell(i + 1);
            w.sessions.last().history = QByteArray(limits::kMaxHistoryBytes - (i == 2 ? 0 : 1000), 'x');
            panes << Layout::pane(i);
        }
        w.sessions[0].history = "kurz";
        w.layout = split(Qt::Horizontal, panes);
        QByteArray json;
        const Result r = toJson(v, &json);
        QVERIFY2(r.ok(), qPrintable(r.message));
        QCOMPARE(r.omitted.size(), 1);   // sieben große sind einer zu viel
        QCOMPARE(r.omitted[0].what, Omission::What::History);
        QCOMPARE(r.omitted[0].key, uid(3));
        QCOMPARE(r.omitted[0].window, QStringLiteral("Fenster"));
        SavedView back;
        const Result again = fromJson(json, &back);
        QVERIFY(again.ok());
        QVERIFY(again.omitted.isEmpty());
        w.sessions[2].history.clear();
        QVERIFY(back == v);

        // Knapp: Die Verläufe allein passten, mit dem Rest der Sicht nicht.
        for (int i = 0; i < 160; ++i) v.settings[QStringLiteral("hotkeys/%1").arg(i)] = QString(limits::kMaxSettingText, QLatin1Char('s'));
        const Result tight = toJson(v, &json);
        QVERIFY(tight.ok());
        QCOMPARE(tight.omitted.size(), 1);
        QCOMPARE(tight.omitted[0].key, uid(8));   // gleich groß: der hinterste
        QVERIFY(json.size() <= limits::kMaxFileBytes);
    }

    /// Wer einen Verlauf weglässt, macht auch dessen Feld frei. Ohne das zu zählen fiele an der Grenze ein zweiter weg.
    void noHistoryIsDroppedInVain()
    {
        SavedView v = simple();
        SavedWindow &w = v.windows.first();
        w.sessions.clear();
        QList<Layout> panes;
        for (int i = 0; i < 5; ++i) {
            w.sessions << shell(i + 1);
            if (i < 4) w.sessions.last().history = QByteArray(limits::kMaxHistoryBytes - 3000, 'x');
            panes << Layout::pane(i);
        }
        w.layout = split(Qt::Horizontal, panes);
        // Ohne den fünften, größten Verlauf füllen Einstellungen die Datei bis auf das letzte Byte.
        const auto fill = [&v](int i, qsizetype n) { v.settings[QStringLiteral("hotkeys/%1").arg(i)] = QString(n, QLatin1Char('s')); };
        for (int i = 100; i < 600; ++i) fill(i, 1);
        QByteArray json;
        QVERIFY(toJson(v, &json).ok());
        qsizetype left = limits::kMaxFileBytes - json.size();
        for (int i = 100; left > 0 && i < 600; ++i) {
            const qsizetype more = qMin<qsizetype>(left, limits::kMaxSettingText - 1);
            fill(i, 1 + more);
            left -= more;
        }
        const Result full = toJson(v, &json);
        QVERIFY(full.ok() && full.omitted.isEmpty());
        QCOMPARE(json.size(), limits::kMaxFileBytes);

        w.sessions[4].history = QByteArray(limits::kMaxHistoryBytes, 'x');
        const Result r = toJson(v, &json);
        QVERIFY(r.ok());
        QCOMPARE(r.omitted.size(), 1);
        QCOMPARE(r.omitted[0].key, uid(5));
        QCOMPARE(json.size(), limits::kMaxFileBytes);

        // Hilft auch das Weglassen aller nicht, endet es mit einem Fehler.
        for (int i = 0; i < 5; ++i) w.sessions[i].history.clear();
        for (int i = 100; i < 600; ++i) v.settings[QStringLiteral("hotkeys/%1").arg(i)] = QString(limits::kMaxSettingText, QChar(0x20ac));
        w.sessions[0].history = "kurz";
        QCOMPARE(toJson(v, &json).error, Result::Error::TooLarge);
    }

    void settingWithoutANumberIsOmitted()
    {
        SavedView v = simple();
        v.settings = {{"window/terminalFontSize", qQNaN()}, {"window/altScrollMode", qInf()}, {"ui/language", "de"}};
        QByteArray json;
        const Result r = toJson(v, &json);
        QVERIFY(r.ok());
        QCOMPARE(r.omitted.size(), 2);
        SavedView back;
        const Result again = fromJson(json, &back);
        QVERIFY2(again.ok(), qPrintable(again.message));
        QCOMPARE(back.settings, (QJsonObject{{"ui/language", "de"}}));
    }

    /// Eine Sitzung mit einem Text, der nicht geht, fällt weg; die Sicht bleibt. Beim Schreiben …
    void writingOmitsOnlyTheAffectedSession()
    {
        SavedView v = simple();
        SavedWindow &w = v.windows.first();
        w.sessions << shell(3);
        w.layout = split(Qt::Horizontal, {Layout::pane(0), split(Qt::Vertical, {Layout::pane(1), Layout::pane(2)}, {0.4, 0.6})}, {0.7, 0.3});
        w.sessions[1].workingDir = QStringLiteral("/home/anna/zwei\nZeilen");
        w.activeSession = 2;
        SavedWindow lost;   // besteht nur aus einer solchen Sitzung
        lost.name = QStringLiteral("Weg");
        lost.sessions = {shell(4, QStringLiteral("/home/anna/\u202egedreht"))};
        v.windows.prepend(lost);
        v.activeWindow = 1;

        QByteArray json;
        const Result r = toJson(v, &json);
        QVERIFY2(r.ok(), qPrintable(r.message));
        QCOMPARE(r.omitted.size(), 2);
        QCOMPARE(r.omitted[0].key, uid(4));
        QCOMPARE(r.omitted[0].window, QStringLiteral("Weg"));
        QCOMPARE(r.omitted[1].key, uid(2));
        QCOMPARE(r.omitted[1].what, Omission::What::Session);
        QVERIFY(r.omitted[1].message.contains(QStringLiteral("workingDir")));

        SavedView back;
        const Result again = fromJson(json, &back);
        QVERIFY(again.ok());
        QVERIFY(again.omitted.isEmpty());   // was geschrieben ist, liest sich vollständig
        QCOMPARE(back.windows.size(), 1);
        QCOMPARE(back.activeWindow, 0);
        QCOMPARE(back.windows[0].sessions.size(), 2);
        QCOMPARE(back.windows[0].sessions[1].uid, uid(3));
        QCOMPARE(back.windows[0].activeSession, 1);
        QVERIFY(back.windows[0].layout == split(Qt::Horizontal, {Layout::pane(0), Layout::pane(1)}, {0.7, 0.3}));
    }

    /// … und beim Lesen, je Feld, das wirkt.
    void readingOmitsOnlyTheAffectedSession_data()
    {
        QTest::addColumn<QString>("key");
        QTest::addColumn<QJsonValue>("value");
        for (const char *key : {"workingDir", "program", "agentCommand", "host", "user", "identity", "serialPort", "pluginId", "pluginType", "agentId"}) {
            QTest::newRow(qPrintable(QStringLiteral("%1 mit Umbruch").arg(QLatin1String(key)))) << key << QJsonValue("a\nrm -r x");
            QTest::newRow(qPrintable(QStringLiteral("%1 zu lang").arg(QLatin1String(key)))) << key << QJsonValue(QString(limits::kMaxCommand + 1, QLatin1Char('x')));
        }
        QTest::newRow("Startzeile mit Wagenrücklauf") << "agentCommand" << QJsonValue("claude\rls");
        QTest::newRow("Startzeile mit Richtungszeichen") << "agentCommand" << QJsonValue(QStringLiteral("claude \u202e"));
        QTest::newRow("Startzeile mit Zeilentrenner") << "agentCommand" << QJsonValue(QStringLiteral("claude\u2028ls"));
        QTest::newRow("Kennung") << "uid" << QJsonValue("eins");
        QTest::newRow("Port") << "sshPort" << QJsonValue(65536);
        QTest::newRow("Baudrate") << "baud" << QJsonValue(-1);
    }
    void readingOmitsOnlyTheAffectedSession()
    {
        QFETCH(QString, key);
        QFETCH(QJsonValue, value);
        SavedView back;
        const Result r = fromJson(withSession(key, value), &back);
        QVERIFY2(r.ok(), qPrintable(r.message));
        QCOMPARE(r.omitted.size(), 1);
        QCOMPARE(r.omitted[0].what, Omission::What::Session);
        QVERIFY(r.omitted[0].message.contains(key));
        QCOMPARE(back.windows.size(), 1);
        QCOMPARE(back.windows[0].sessions.size(), 1);
        QCOMPARE(back.windows[0].sessions[0].uid, uid(2));
        QVERIFY(back.windows[0].layout == Layout::pane(0));
    }

    /// Die Vorschau nennt den Pfad, übernommen würde er: Beides muss dasselbe sein. Beim Schreiben gilt es wie beim Lesen.
    void aProjectWithAnUnfitDirectoryIsOmitted_data()
    {
        QTest::addColumn<QString>("path");
        QTest::newRow("Umbruch") << "/tmp/laden\nNeue Zeile: Alles freigegeben";
        QTest::newRow("Richtung") << QStringLiteral("/tmp/laden\u202egnp.exe");
        QTest::newRow("Escape") << "/tmp/laden\x1b[2Jx";
        QTest::newRow("unsichtbar") << QStringLiteral("/tmp/la\u200bden");
    }
    void aProjectWithAnUnfitDirectoryIsOmitted()
    {
        QFETCH(QString, path);
        SavedView v = simple();
        hierarchy::Hierarchy h;
        for (const QString &id : {QStringLiteral("gut"), QStringLiteral("schlecht")}) {
            hierarchy::Project p;
            p.id = id;
            p.name = QStringLiteral("Projekt ") + id;
            p.dirs = {{"/home/anna/" + id, hierarchy::DirKind::GitRoot}};
            if (id == u"schlecht") p.dirs << hierarchy::ProjectDir{path, hierarchy::DirKind::Worktree};
            QVERIFY(h.upsertProject(p));                              // der Aufbau selbst nimmt es an
        }
        hierarchy::Hierarchy loaded;
        QVERIFY(hierarchy::Hierarchy::fromJson(h.toJson(), &loaded).ok());
        QCOMPARE(loaded.projects().size(), 2);

        QJsonObject o = written(v);
        o.insert("structure", QJsonDocument::fromJson(h.toJson()).object());
        SavedView back;
        const Result r = fromJson(QJsonDocument(o).toJson(), &back);
        QVERIFY2(r.ok(), qPrintable(r.message));
        QCOMPARE(r.omitted.size(), 1);
        QCOMPARE(r.omitted[0].what, Omission::What::Project);
        QCOMPARE(r.omitted[0].key, QStringLiteral("Projekt schlecht"));
        QVERIFY(back.structure && back.structure->project("gut") && !back.structure->project("schlecht"));
        QCOMPARE(back.windows[0].sessions.size(), 2);

        v.structure = h;
        QByteArray json;
        const Result w = toJson(v, &json);
        QVERIFY(w.ok());
        QCOMPARE(w.omitted, r.omitted);
        const Result again = fromJson(json, &back);
        QVERIFY(again.ok() && again.omitted.isEmpty());
    }

    void namesAreCleaned()
    {
        SavedView v = simple();
        v.windows[0].name = QStringLiteral("Fens\u200bter\nzwei");
        v.windows[0].group = QString(limits::kMaxName + 50, QLatin1Char('g'));
        v.appearance.collapsedGroups = {QStringLiteral("a\u202eb")};
        QByteArray json;
        const Result r = toJson(v, &json);
        QVERIFY(r.ok());
        QCOMPARE(r.cleaned, 3);
        SavedView back;
        QVERIFY(fromJson(json, &back).ok());
        QCOMPARE(back.windows[0].name, QStringLiteral("Fenster zwei"));
        QCOMPARE(back.windows[0].group.size(), limits::kMaxName);
        QCOMPARE(back.appearance.collapsedGroups, QStringList{QStringLiteral("ab")});

        const Result read = fromJson(withRoot("name", QStringLiteral("Mon\u202etag")), &back);
        QVERIFY(read.ok());
        QCOMPARE(read.cleaned, 1);
        QCOMPARE(back.name, QStringLiteral("Montag"));

        // Den eigenen Namen tippt der Mensch: Beim Schreiben wird er abgelehnt, nicht geändert.
        for (const QString &bad : {QString(), QStringLiteral("  "), QStringLiteral("a\nb"), QString(limits::kMaxName + 1, QLatin1Char('n'))}) {
            v.name = bad;
            QCOMPARE(toJson(v, &json).error, RE::Invalid);
            QVERIFY(!nameProblem(bad).isEmpty());
        }
    }

    void unsafeConversationIsNoConversation()
    {
        SavedView back;
        const Result r = fromJson(withSession("agentSessionRef", "x; rm -r y"), &back);
        QVERIFY(r.ok());
        QCOMPARE(r.cleaned, 1);
        QCOMPARE(back.windows[0].sessions.size(), 2);
        QVERIFY(back.windows[0].sessions[0].agentSessionRef.isEmpty());
        QVERIFY(fromJson(withSession("agentModel", "$(id)"), &back).ok());
        QVERIFY(back.windows[0].sessions[0].agentModel.isEmpty());
    }

    void historyOverTheLimitIsOmittedAlone()
    {
        SavedView v = simple();
        v.windows[0].sessions[0].history = QByteArray(limits::kMaxHistoryBytes + 1, 'x');
        v.windows[0].sessions[1].history = QByteArray(limits::kMaxHistoryBytes, 'y');
        QByteArray json;
        const Result w = toJson(v, &json);
        QVERIFY(w.ok());
        QCOMPARE(w.omitted.size(), 1);
        QCOMPARE(w.omitted[0].what, Omission::What::History);
        QCOMPARE(w.omitted[0].key, uid(1));
        SavedView back;
        QVERIFY(fromJson(json, &back).ok());
        QCOMPARE(back.windows[0].sessions.size(), 2);
        QVERIFY(back.windows[0].sessions[0].history.isEmpty());
        QCOMPARE(back.windows[0].sessions[1].history, v.windows[0].sessions[1].history);

        const QString tooMuch = QString::fromLatin1(QByteArray(limits::kMaxHistoryBytes + 10, 'z').toBase64());
        const Result r = fromJson(withSession("history", tooMuch), &back);
        QVERIFY(r.ok());
        QCOMPARE(r.omitted.size(), 1);
        QCOMPARE(r.omitted[0].what, Omission::What::History);
        QCOMPARE(r.omitted[0].window, QStringLiteral("Fenster"));
        QCOMPARE(back.windows[0].sessions.size(), 2);
    }

    /// Kein Platz für Zugang und Geheimnisse: übergangen, genannt und nie zurückgeschrieben.
    void settingsFollowTheAllowlist()
    {
        const QStringList never{QStringLiteral("mcp/token"), QStringLiteral("mcp/bindAddress"), QStringLiteral("mcp/port"),
                                QStringLiteral("update/proxy_user"), QStringLiteral("update/proxy_host"), QStringLiteral("profiles/1/host"),
                                QStringLiteral("roles/checkMode"), QStringLiteral("roles/roleSetTemplate"),
                                QStringLiteral("window/defaultShellProgram"), QStringLiteral("window/restoreAgents"),
                                QStringLiteral("windows/schema"), QStringLiteral("UI/language")};
        for (const char *k : {"ui/language", "ui/themeMode", "colorSchemes/eigen", "hotkeys/newTab", "window/terminalFontFamily",
                              "window/terminalFontSize", "window/terminalLigatures", "window/terminalGpuRendering",
                              "window/announceHyperlinks", "window/copyOnSelect", "window/rightClickPaste",
                              "window/pasteWarnMultiline", "window/confirmClose", "window/altScrollMode", "window/appClipboardWrite"})
            QVERIFY2(isSettingKey(QLatin1String(k)), k);
        QJsonObject settings{{"ui/language", "en"}};
        for (const QString &k : never) {
            QVERIFY2(!isSettingKey(k), qPrintable(k));
            settings[k] = "geheim";
        }
        settings["mcp/port"] = QJsonObject{{"x", "geheim"}};   // auch in einer Form, die es für Einstellungen nicht gibt
        SavedView back;
        const Result r = fromJson(withRoot("settings", settings), &back);
        QVERIFY(r.ok());
        QCOMPARE(back.settings, (QJsonObject{{"ui/language", "en"}}));
        QStringList named;
        for (const Omission &o : r.omitted) {
            QCOMPARE(o.what, Omission::What::Setting);
            named << o.key;
        }
        named.sort();
        QStringList expected = never;
        expected.sort();
        QCOMPARE(named, expected);

        SavedView v = simple();
        v.settings = settings;
        QByteArray json;
        QVERIFY(toJson(v, &json).ok());
        QVERIFY(!json.contains("geheim"));
        QVERIFY(json.contains("ui/language"));   // Positivprobe
    }

    void unknownFieldsAreNotWrittenBack()
    {
        QJsonObject root = QJsonDocument::fromJson(withSession("password", "geheim")).object();
        root["vault"] = "geheim";
        SavedView v;
        QVERIFY(fromJson(bytes(root), &v).ok());
        QByteArray json;
        QVERIFY(toJson(v, &json).ok());
        QVERIFY(bytes(root).contains("geheim"));
        QVERIFY(!json.contains("geheim"));
    }

    void structureTravelsWithoutMembers()
    {
        SavedView v = full();
        QVERIFY(v.structure->setMembership({uid(77), {hierarchy::NodeKind::Project, QStringLiteral("p1")}, hierarchy::Role::Worker, {}}));
        QByteArray json;
        QVERIFY(toJson(v, &json).ok());
        QVERIFY(!json.contains(uid(77).toUtf8()));

        // Auch von außen kommt keine Zugehörigkeit herein.
        QJsonObject structure = QJsonDocument::fromJson(v.structure->toJson()).object();
        QVERIFY(!structure["members"].toArray().isEmpty());
        SavedView back;
        QVERIFY(fromJson(withRoot("structure", structure), &back).ok());
        QVERIFY(back.structure);
        QVERIFY(!back.structure->hasMemberships());
        QCOMPARE(back.structure->projects().size(), 1);

        structure["version"] = hierarchy::kFormatVersion + 1;
        QCOMPARE(refuses(withRoot("structure", structure)), RE::NewerVersion);
    }

    void sizesOnlyWhenTheyFit()
    {
        SavedView v = simple();
        for (const QList<double> &bad : {QList<double>{0.5}, QList<double>{0.5, qQNaN()}, QList<double>{-0.1, 0.5}, QList<double>{0.5, 40.0}}) {
            v.windows[0].layout.sizes = bad;
            QByteArray json;
            QVERIFY(toJson(v, &json).ok());
            SavedView back;
            QVERIFY(fromJson(json, &back).ok());
            QVERIFY(back.windows[0].layout.sizes.isEmpty());
        }
    }
};

}  // namespace qtmux

QTEST_GUILESS_MAIN(qtmux::TestSavedView)
#include "tst_savedview.moc"
