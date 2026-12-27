// Eine gespeicherte Sicht auf einem anderen Rechner (QTMUX-210): das echte Main.qml mit zwei getrennten Profilen, vom Sichern der
// Datei bis zum Neustart. Sitzungen laufen mit der Test-Shell, Agenten sind vorgemerkte Zeilen, `ssh` ist ein Ersatzprogramm.
#include "DialogSettled.h"
#include "InstallationId.h"
#include "SavedViews.h"
#include "SavedViewsPrepared.h"
#include "SceneStill.h"
#include "Session.h"
#include "Theme.h"
#include "UiTestEnv.h"
#include "UnseenMain.h"
#include "VtScreen.h"
#include "Window.h"

#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlExpression>
#include <QtQml/QQmlExtensionPlugin>

Q_IMPORT_QML_PLUGIN(QTmuxPlugin)

using namespace qtmux;
using namespace qtmux::savedview;
using hierarchy::NodeKind;
using hierarchy::ReleaseRule;
using hierarchy::Role;

#ifdef Q_OS_UNIX
#include <sys/resource.h>
#endif

namespace {
void itemsNamed(QQuickItem *root, const QString &name, QList<QQuickItem *> *out)
{
    if (!root) return;
    if (root->objectName() == name && root->isVisible()) *out << root;
    for (QQuickItem *c : root->childItems()) itemsNamed(c, name, out);
}
hierarchy::Project project(const QString &id, const QString &name, const QString &dir, ReleaseRule release = ReleaseRule::HumanOnly)
{
    hierarchy::Project p;
    p.id = id;
    p.name = name;
    p.dirs = {hierarchy::ProjectDir{dir, {}}};
    p.release = release;
    hierarchy::Gate g;
    g.kind = hierarchy::GateKind::Review;
    g.id = id + QStringLiteral("-tor");
    g.name = QStringLiteral("Durchsicht");
    g.profile = QStringLiteral("Recht");
    g.instructions = QStringLiteral("Prüfen Sie <b>alles</b> in ") + name;
    p.gates = {g};
    p.reviewProfiles = {QStringLiteral("Recht")};
    p.profileDetails.insert(QStringLiteral("Recht"), {id + QStringLiteral("-profil"), QStringLiteral("Kennt Lizenzen")});
    return p;
}
QVariantMap choiceOf(const QStringList &families, const QStringList &projects) { return {{"families", families}, {"projects", projects}}; }
}  // namespace

// So lange darf eine Shell auf einem ausgelasteten Rechner brauchen. Ein QTRY, das scheitert, wartet dreimal so lange: Das muss
// unter der Frist je Testfunktion bleiben (TestSpeaks.h, 60 s), sonst endet das Programm, bevor es sagt, was fehlte.
constexpr int kShellMs = 15000;

class TestViewsTravel : public QObject {
    Q_OBJECT
    std::unique_ptr<UnseenMain> m_main;
    QTemporaryDir m_dir;
    QString m_folder;
    int m_profiles = 0;
    SessionModel *m_sessions = nullptr;
    WindowModel *m_windows = nullptr;
    SavedViews *m_views = nullptr;
    QObject *m_list = nullptr, *m_restore = nullptr;

    HierarchyStore *hs() const { return HierarchyStore::instance(); }
    SavedViewStore store() const { return SavedViewStore(m_folder + QStringLiteral("/views")); }
    QString path(const QString &name) const { return m_dir.path() + u'/' + name; }
    QUrl url(const QString &name) const { return QUrl::fromLocalFile(path(name)); }
    QVariant js(const QString &code) const
    {
        QQmlExpression e(qmlContext(m_main->win), m_main->win, code);
        const QVariant v = e.evaluate();
        if (e.hasError()) qWarning().noquote() << code << e.error().toString();
        return v;
    }
    static bool shown(QObject *d) { return d->property("visible").toBool(); }
    QList<QQuickItem *> parts(QObject *dialog, const char *name) const
    {
        QList<QQuickItem *> out;
        itemsNamed(dialog->property("contentItem").value<QQuickItem *>(), QString::fromLatin1(name), &out);
        return out;
    }
    QQuickItem *part(QObject *dialog, const char *name) const { return parts(dialog, name).value(0); }
    QStringList texts(QObject *dialog, const char *name) const
    {
        QStringList out;
        for (QQuickItem *i : parts(dialog, name)) out << i->property("text").toString();
        return out;
    }
    void click(QObject *dialog, const char *name, int which = 0)
    {
        QVERIFY(dialogsSettled(dialog) && sceneStill(m_main->win));
        QQuickItem *i = parts(dialog, name).value(which);
        QVERIFY2(i && i->isEnabled(), name);
        QMetaObject::invokeMethod(i, "forceActiveFocus");
        QVERIFY(sceneStill(m_main->win));
        QTest::mouseClick(m_main->win, Qt::LeftButton, {}, i->mapToScene(QPointF(8, std::min(8.0, i->height() / 2))).toPoint());
    }
    void key(Qt::Key k) { QTest::keyClick(m_main->win, k); }
    QString focused() const { return m_main->win->activeFocusItem() ? m_main->win->activeFocusItem()->objectName() : QString(); }
    Session *byUid(const QString &uid) const
    {
        for (Session *s : m_sessions->sessions())
            if (s->uid() == uid) return s;
        return nullptr;
    }
    /// Schirm ohne Leerraum: Je nach Schrift bricht er eine Zeile woanders um.
    static QString flat(const Session *s) { return s->screen()->screenText().simplified().remove(u' '); }
    /// Dasselbe mit dem, was darüber liegt: Unter ConPTY steht ein wiederhergestellter Verlauf nur dort.
    static QString flatAll(const Session *s) { return (s->screen()->scrollbackText() + s->screen()->screenText()).simplified().remove(u' '); }
    QString stampOf(const QString &id) const
    {
        for (const ViewInfo &i : store().list().views) if (i.id == id) return i.stamp;
        return {};
    }
    qtmux::Window *window(int row) const { return qobject_cast<qtmux::Window *>(m_windows->windowAt(row)); }
    void find()
    {
        m_sessions = m_main->win->findChild<SessionModel *>();
        m_windows = m_main->win->findChild<WindowModel *>();
        m_views = m_main->win->findChild<SavedViews *>();
        m_list = m_main->named("viewsDialog");
        m_restore = m_main->named("viewRestoreDialog");
        QVERIFY(m_sessions && m_windows && m_views && m_list && m_restore);
        m_main->win->resize(1000, 700);
        m_main->win->show();
        QVERIFY(QTest::qWaitForWindowExposed(m_main->win));
    }
    /// Ein neues Profil: eigene Einstellungen, eigener Aufbau, eigene Kennung, nichts darin.
    void freshProfile(const QString &lang = QStringLiteral("de"))
    {
        m_main.reset();
        m_folder = path(QStringLiteral("profil-%1").arg(++m_profiles));
        QVERIFY(QDir().mkpath(m_folder));
        SavedViews::setFolderForTest(m_folder);
        m_main = std::make_unique<UnseenMain>();
        m_main->prepare(QStringLiteral("test-viewstravel-%1").arg(m_profiles));
        if (QTest::currentTestFailed()) return;
        {
            QSettings s;
            s.setValue(QStringLiteral("window/confirmClose"), 2);
        }
        HotkeyRegistry::instance()->reload();
        m_main->start(lang);
        if (QTest::currentTestFailed()) return;
        find();
        if (QTest::currentTestFailed()) return;
        QTRY_VERIFY(m_sessions->count() == 1 && m_windows->count() == 1);
    }
    SessionEntry shell(const QString &dir) const
    {
        SessionEntry s;
        s.uid = newId();
        s.workingDir = dir;
        s.program = m_sessions->sessionConfig(0).value("program").toString();
        return s;
    }
    /// Eine Sicht mit einem Fenster, nicht von hier.
    SavedView foreignView(const QList<SessionEntry> &sessions) const
    {
        SavedView v;
        v.id = newId();
        v.name = QStringLiteral("Von drüben");
        v.createdMs = 1798000000000;
        v.installation = newId();
        SavedWindow w;
        w.name = QStringLiteral("Arbeit");
        w.sessions = sessions;
        if (sessions.size() > 1) {
            w.layout = Layout();
            for (int i = 0; i < sessions.size(); ++i) w.layout.children << Layout::pane(i);
        }
        v.windows << w;
        return v;
    }
    /// Legt die Sicht als Datei ab und liest sie ein.
    QString import(const SavedView &v)
    {
        QByteArray json;
        if (!toJson(v, &json).ok()) return {};
        QFile f(path(QStringLiteral("einlesen.json")));
        if (!f.open(QIODevice::WriteOnly) || f.write(json) != json.size()) return {};
        f.close();
        const QVariantMap r = m_views->importFrom(QUrl::fromLocalFile(f.fileName()), {}, true);
        if (!r.value("ok").toBool()) qWarning() << r;
        return r.value("id").toString();
    }
    QVariantMap run(const QString &id, QVariantMap choice, bool confirm = true)
    {
        const QVariantMap p = m_views->preview(id, true, choice);
        if (confirm) choice.insert("confirmed", p.value("stamp"));
        return m_views->restore(id, p.value("stamp").toString(), true, false, {}, choice);
    }
    void openRestore(const QString &id)
    {
        js(QStringLiteral("viewRestoreDialog.openFor('%1')").arg(id));
        QTRY_VERIFY(m_restore->property("opened").toBool());
    }
    static QByteArray contents(const QString &file)
    {
        QFile f(file);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }

private slots:
    void cleanup() { m_main.reset(); }

    // Prüfkriterium 1: sichern, im leeren Profil einlesen, bestätigen, Ordner ersetzen, Aufbau übernehmen, neu starten.
    void theWholeWay()
    {
        const QString oldHome = path(QStringLiteral("alt")), newHome = path(QStringLiteral("neu"));
        QVERIFY(QDir().mkpath(oldHome + "/laden/web") && QDir().mkpath(newHome + "/laden/web"));
        freshProfile();
        if (QTest::currentTestFailed()) return;
        hierarchy::Family f;
        f.id = QStringLiteral("f-1");
        f.name = QStringLiteral("Geschäfte");
        QVERIFY(hs()->upsertFamily(f));
        hierarchy::Project p = project(QStringLiteral("p-1"), QStringLiteral("Laden"), oldHome + "/laden", ReleaseRule::NextHigher);
        p.familyId = f.id;
        QVERIFY(hs()->upsertProject(p));
        js(QStringLiteral("newSession(true)"));
        js(QStringLiteral("splitPane(Qt.Horizontal, true)"));
        QTRY_VERIFY(m_windows->count() == 2 && m_sessions->count() == 3);
        window(1)->setName(QStringLiteral("Web"));
        QStringList uids;
        for (int sid : window(1)->sessionIds()) uids << m_sessions->sessionById(sid)->uid();
        const int row = m_sessions->rowForId(byUid(uids.at(0))->id());
        m_sessions->seedAgentConfig(row, QStringLiteral("claude"), QStringLiteral("claude --verbose"), QStringLiteral("11111111-2222-4333-8444-555555555555"));
        m_sessions->setRestoredAgentModel(row, QStringLiteral("claude-opus-5-6"));
        QVERIFY(hs()->setMembership({uids.at(0), {NodeKind::Project, p.id}, Role::Worker, {}}));
        QVERIFY(hs()->setMembership({uids.at(1), {NodeKind::Project, p.id}, Role::Reviewer, QStringLiteral("Recht")}));
        const QString id = m_views->save(QStringLiteral("Umzug"), false).value("id").toString();
        SavedView v;
        QVERIFY(store().load(id, &v).ok());
        QCOMPARE(v.windows.size(), 2);
        v.windows.removeFirst();                       // nur das Arbeitsfenster
        v.activeWindow = 0;
        for (SessionEntry &s : v.windows[0].sessions) s.workingDir = oldHome + "/laden/web";
        QVERIFY(store().save(v).ok());

        js(QStringLiteral("viewsDialog.start()"));
        QTRY_VERIFY(m_list->property("opened").toBool());
        click(m_list, "viewExport");
        if (QTest::currentTestFailed()) return;
        QVERIFY2(texts(m_list, "viewExportText").value(0).contains(QStringLiteral("Pfade, Rechner- und Benutzernamen")), qPrintable(texts(m_list, "viewExportText").join('|')));
        QVERIFY(!texts(m_list, "viewExportText").value(0).contains(QStringLiteral("Verlauf")));
        QMetaObject::invokeMethod(m_list, "exportTo", Q_ARG(QVariant, url(QStringLiteral("umzug.json"))));
        QVERIFY2(texts(m_list, "viewsNews").value(0).contains(QStringLiteral("gesichert")), qPrintable(texts(m_list, "viewsMessage").join('|')));
        const QByteArray json = contents(path(QStringLiteral("umzug.json")));
        QVERIFY(!json.isEmpty());

        // Der andere Rechner.
        QVERIFY(QDir(oldHome).removeRecursively());
        freshProfile();
        if (QTest::currentTestFailed()) return;
        QVERIFY(hs()->hierarchy().projects().isEmpty());
        js(QStringLiteral("viewsDialog.start()"));
        QTRY_VERIFY(m_list->property("opened").toBool());
        QMetaObject::invokeMethod(m_list, "importFrom", Q_ARG(QVariant, url(QStringLiteral("umzug.json"))), Q_ARG(QVariant, QString()), Q_ARG(QVariant, false));
        QCOMPARE(texts(m_list, "viewRowName"), QStringList{QStringLiteral("Umzug")});
        QVERIFY(texts(m_list, "viewRowMeta").value(0).contains(QStringLiteral("anderen Installation")));
        QCOMPARE(m_sessions->count(), 1);
        click(m_list, "viewRestore");
        if (QTest::currentTestFailed()) return;
        QTRY_VERIFY(m_restore->property("opened").toBool());
        QVERIFY(part(m_restore, "viewOutside"));
        QCOMPARE(focused(), QStringLiteral("viewRestoreCancel"));
        QCOMPARE(texts(m_restore, "viewRestoreCounts"), QStringList{QStringLiteral("läuft noch: 0 · wird angelegt: 0 · nicht möglich: 2")});

        // Der Ordner.
        QCOMPARE(parts(m_restore, "viewMissing").size(), 1);
        QCOMPARE(texts(m_restore, "viewRuleFrom"), QStringList{QDir::toNativeSeparators(oldHome + "/laden")});
        part(m_restore, "viewRuleFrom")->setProperty("text", oldHome);
        part(m_restore, "viewRuleTo")->setProperty("text", newHome);
        click(m_restore, "viewRuleApply");
        if (QTest::currentTestFailed()) return;
        QVERIFY(parts(m_restore, "viewMissing").isEmpty());
        QCOMPARE(parts(m_restore, "viewRule").size(), 1);
        QCOMPARE(texts(m_restore, "viewRestoreCounts"), QStringList{QStringLiteral("läuft noch: 0 · wird angelegt: 2 · nicht möglich: 0")});

        // Der Aufbau: Das Projekt nimmt seine Familie mit; vorab ist nichts gewählt.
        QCOMPARE(parts(m_restore, "viewSetupCheck").size(), 2);
        for (QQuickItem *c : parts(m_restore, "viewSetupCheck")) QVERIFY(!c->property("checked").toBool());
        QVERIFY(!part(m_restore, "viewFirstSetup"));
        QCOMPARE(parts(m_restore, "viewSetupWeaker").size(), 1);
        click(m_restore, "viewSetupCheck", 1);
        if (QTest::currentTestFailed()) return;
        for (QQuickItem *c : parts(m_restore, "viewSetupCheck")) QVERIFY(c->property("checked").toBool());
        QVERIFY2(texts(m_restore, "viewLineText").contains(p.gates.constFirst().instructions), qPrintable(texts(m_restore, "viewLineText").join('|')));
        QVERIFY(texts(m_restore, "viewLineText").contains(newHome + "/laden"));
        QCOMPARE(bool(part(m_restore, "viewFirstSetup")), hs()->enforcesFirstSetup());
        QVERIFY(!part(m_restore, "viewRestoreNow")->isEnabled());
        click(m_restore, "viewConfirm");
        if (QTest::currentTestFailed()) return;
        QVERIFY(part(m_restore, "viewConfirm")->property("checked").toBool());
        const bool enforces = hs()->enforcesFirstSetup();
        click(m_restore, "viewRestoreNow");
        if (QTest::currentTestFailed()) return;
        QTRY_VERIFY2(part(m_restore, "viewReportCounts"), qPrintable(texts(m_restore, "viewRestoreMessage").join('|')));
        QVERIFY2(texts(m_restore, "viewReportCounts").value(0).contains(QStringLiteral("2 Familien und Projekte übernommen.")), qPrintable(texts(m_restore, "viewReportCounts").join('|')));
        QVERIFY(texts(m_restore, "viewTalk").value(0).contains(QStringLiteral("Gespräche der Agenten")));
        QCOMPARE(hs()->checkMode() == roleaudit::Mode::Enforce, enforces);
        const auto check = [&](const hierarchy::Hierarchy &h) {
            QVERIFY(h.family(f.id) && h.project(p.id));
            QCOMPARE(h.project(p.id)->dirs.constFirst().path, newHome + "/laden");
            QCOMPARE(h.project(p.id)->gates.constFirst().instructions, p.gates.constFirst().instructions);
            const auto worker = h.membershipOf(uids.at(0)), reviewer = h.membershipOf(uids.at(1));
            QVERIFY(worker && worker->role == Role::Worker && worker->node.id == p.id);
            QVERIFY(reviewer && reviewer->role == Role::Reviewer && reviewer->reviewProfile == u"Recht");
        };
        check(hs()->hierarchy());
        if (QTest::currentTestFailed()) return;
        QCOMPARE(m_sessions->count(), 3);
        QCOMPARE(byUid(uids.at(0))->agentModel(), QStringLiteral("claude-opus-5-6"));
        QTRY_VERIFY2_WITH_TIMEOUT(flat(byUid(uids.at(0))).contains(QStringLiteral("--verbose")), qPrintable(byUid(uids.at(0))->screen()->screenText()), kShellMs);
        QVERIFY(!flat(byUid(uids.at(0))).contains(QStringLiteral("resume")));   // das Gespräch liegt nicht hier
        js(QStringLiteral("viewRestoreDialog.close()"));
        QTRY_VERIFY(!shown(m_restore));

        // Neustart: Sitzungen, Rollen und Aufbau sind noch da, die gelesene Datei auch.
        m_main->win->setProperty("restoreSessionMode", 1);
        QVERIFY(hs()->saveNow());
        m_main->win->close();
        QTRY_VERIFY(!m_main->win->isVisible());
        m_main->stop();
        hs()->load();
        check(hs()->hierarchy());
        if (QTest::currentTestFailed()) return;
        QCOMPARE(hs()->checkMode() == roleaudit::Mode::Enforce, enforces);
        m_main->start(QStringLiteral("de"));
        if (QTest::currentTestFailed()) return;
        find();
        if (QTest::currentTestFailed()) return;
        QTRY_COMPARE(m_sessions->count(), 3);
        QVERIFY(byUid(uids.at(0)) && byUid(uids.at(1)));
        QCOMPARE(byUid(uids.at(0))->agentModel(), QStringLiteral("claude-opus-5-6"));
        QCOMPARE(contents(path(QStringLiteral("umzug.json"))), json);
        SavedView kept;
        QVERIFY(store().load(id, &kept).ok());
        QCOMPARE(kept.windows.constFirst().sessions.constFirst().workingDir, oldHome + "/laden/web");
    }

    // Prüfkriterium 2: Es gibt hier schon einen Aufbau, und er ist anders.
    void anotherSetupStaysUnlessChosen()
    {
        freshProfile();
        if (QTest::currentTestFailed()) return;
        QVERIFY(hs()->upsertProject(project(QStringLiteral("a"), QStringLiteral("Eins"), path(QStringLiteral("eins")))));
        QVERIFY(hs()->upsertProject(project(QStringLiteral("b"), QStringLiteral("Zwei"), path(QStringLiteral("zwei")))));
        QVERIFY(hs()->upsertProject(project(QStringLiteral("nur-hier"), QStringLiteral("Hier"), path(QStringLiteral("hier")))));
        SavedView v = foreignView({shell(m_dir.path())});
        hierarchy::Hierarchy there;
        for (const char *id : {"a", "b"}) {
            hierarchy::Project p = *hs()->hierarchy().project(QString::fromLatin1(id));
            p.gates[0].instructions = QStringLiteral("Anders in ") + p.name;
            p.release = ReleaseRule::NextHigher;
            QVERIFY(there.upsertProject(p));
        }
        QVERIFY(there.upsertProject(project(QStringLiteral("neu"), QStringLiteral("Neu"), path(QStringLiteral("neues")))));
        v.structure = there;
        const QString id = import(v);
        const hierarchy::Hierarchy before = hs()->hierarchy();
        const QVariantMap p = m_views->preview(id, true);
        QVERIFY(!p.value("firstSetup").toBool());
        QCOMPARE(p.value("items").toList().size(), 3);
        QStringList seen;
        for (const QVariant &i : p.value("items").toList()) {
            const QVariantMap m = i.toMap();
            QVERIFY(!m.value("chosen").toBool() && m.value("weaker").toBool() == (m.value("id").toString() != u"neu"));
            for (const QVariant &l : m.value("lines").toList()) seen << l.toMap().value("here").toString() << l.toMap().value("there").toString() << l.toMap().value("text").toString();
        }
        QVERIFY(seen.contains(QStringLiteral("Anders in Eins")) && seen.contains(QStringLiteral("Prüfen Sie <b>alles</b> in Eins"))
                && seen.contains(QStringLiteral("Prüfen Sie <b>alles</b> in Neu")));
        QVERIFY(run(id, {}).value("done").toBool());
        QCOMPARE(hs()->hierarchy(), before);

        const QVariantMap r = run(id, choiceOf({}, {QStringLiteral("a")}));
        QVERIFY(r.value("done").toBool());
        QCOMPARE(r.value("adopted").toInt(), 1);
        const hierarchy::Hierarchy &now = hs()->hierarchy();
        QCOMPARE(now.project(QStringLiteral("a"))->gates.constFirst().instructions, QStringLiteral("Anders in Eins"));
        QCOMPARE(*now.project(QStringLiteral("b")), *before.project(QStringLiteral("b")));
        QCOMPARE(*now.project(QStringLiteral("nur-hier")), *before.project(QStringLiteral("nur-hier")));
        QVERIFY(!now.project(QStringLiteral("neu")));
    }

    // Prüfkriterium 3: Ohne Bestätigung geschieht nichts, danach genau das, was dastand.
    void nothingBeforeTheConfirmation()
    {
#ifdef Q_OS_WIN
        QSKIP("Das Ersatzprogramm für ssh ist ein Shell-Skript.");
#else
        freshProfile();
        if (QTest::currentTestFailed()) return;
        const QString bin = path(QStringLiteral("bin")), log = path(QStringLiteral("ssh.log"));
        QVERIFY(QDir().mkpath(bin));
        QFile ssh(bin + QStringLiteral("/ssh"));
        QVERIFY(ssh.open(QIODevice::WriteOnly));
        ssh.write("#!/bin/sh\nIFS='|'; echo \"$*\" >> '" + log.toUtf8() + "'\nsleep 20\n");
        ssh.close();
        QVERIFY(ssh.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        const QByteArray oldPath = qgetenv("PATH");
        qputenv("PATH", bin.toUtf8() + ':' + oldPath);
        const auto back = qScopeGuard([&] { qputenv("PATH", oldPath); });

        const QString mark = path(QStringLiteral("gestartet"));
        SessionEntry program = shell(m_dir.path());
        program.program = QStringLiteral("/usr/bin/touch ") + mark;
        SessionEntry remote;
        remote.uid = newId();
        remote.kind = SessionKind::Ssh;
        remote.host = QStringLiteral("-oProxyCommand=touch ") + mark;
        remote.user = QString();
        SessionEntry named = remote;
        named.uid = newId();
        named.host = QStringLiteral("rechner.invalid");
        named.user = QStringLiteral("anna");
        named.sshPort = 2222;
        named.identity = QStringLiteral("/home/anna/.ssh/schluessel");
        SessionEntry serial;
        serial.uid = newId();
        serial.kind = SessionKind::Serial;
        serial.serialPort = QStringLiteral("/dev/gibt-es-nicht");
        serial.baud = 9600;
        SessionEntry net = shell(QStringLiteral("//server.invalid/freigabe"));
        SessionEntry agent = shell(m_dir.path());
        agent.agentId = QStringLiteral("claude");
        agent.agentCommand = QStringLiteral("claude --verbose");
        SavedView v = foreignView({program, remote, named, serial, net, agent});
        v.settings.insert(QStringLiteral("window/terminalFontSize"), 30);
        const QString id = import(v);
        QSettings().sync();
        const auto all = [] { QVariantMap m; QSettings s; for (const QString &k : s.allKeys()) m.insert(k, s.value(k)); return m; };
        const QVariantMap before = all();

        openRestore(id);
        if (QTest::currentTestFailed()) return;
        const QStringList lines = texts(m_restore, "viewLineText");
        for (const QString &want : {program.program, agent.agentCommand, remote.host, QStringLiteral("anna@rechner.invalid, Port 2222, Schlüssel /home/anna/.ssh/schluessel"),
                                    QStringLiteral("/dev/gibt-es-nicht, 9600 Baud"), net.workingDir})
            QVERIFY2(lines.contains(want), qPrintable(want + " fehlt in " + lines.join('|')));
        // Enter allein, der gesperrte Knopf und der Aufruf ohne Bestätigung: nichts davon.
        QVERIFY(!part(m_restore, "viewRestoreNow")->isEnabled());
        js(QStringLiteral("viewRestoreDialog.run()"));
        const QVariantMap r = run(id, {}, false);
        QVERIFY(r.value("unconfirmed").toBool() && !r.contains("done"));
        const QVariantMap wrong = m_views->restore(id, m_views->preview(id, true).value("stamp").toString(), true, true, {}, {{"confirmed", "x"}});
        QVERIFY(wrong.value("unconfirmed").toBool());
        QTest::qWait(400);
        QVERIFY(shown(m_restore) && !part(m_restore, "viewReportCounts"));
        QCOMPARE(m_sessions->count(), 1);
        QVERIFY(!QFileInfo::exists(mark) && !QFileInfo::exists(log));
        QCOMPARE(all(), before);

        // Eine Bestätigung gilt nur für das, was dastand: Ohne Agenten ist es eine andere Vorschau.
        click(m_restore, "viewConfirm");
        if (QTest::currentTestFailed()) return;
        QVERIFY(part(m_restore, "viewConfirm")->property("checked").toBool());
        click(m_restore, "viewAgents");
        if (QTest::currentTestFailed()) return;
        QVERIFY(!part(m_restore, "viewConfirm")->property("checked").toBool());
        click(m_restore, "viewConfirm");
        click(m_restore, "viewRestoreNow");
        if (QTest::currentTestFailed()) return;
        QTRY_VERIFY(part(m_restore, "viewReportCounts"));
        QTRY_VERIFY(QFileInfo::exists(mark));                         // das Programm aus der Liste, bestätigt
        QTRY_VERIFY_WITH_TIMEOUT(contents(log).contains("anna@rechner.invalid"), kShellMs);
        QTRY_VERIFY_WITH_TIMEOUT(contents(log).contains("ProxyCommand"), kShellMs);
        // Der Rechnername kommt hinter `--`: ssh liest ihn nie als Option.
        const QStringList calls = QString::fromUtf8(contents(log)).split(u'\n', Qt::SkipEmptyParts);
        QCOMPARE(calls.size(), 2);
        for (const QString &c : calls) QVERIFY2(c.endsWith("|--|" + remote.host) || c.endsWith(u"|--|anna@rechner.invalid"), qPrintable(c));
#endif
    }

    // Prüfkriterium 4: Was sich nicht lesen lässt, ergibt einen Satz und keinen Eintrag.
    void badFiles_data()
    {
        QTest::addColumn<QByteArray>("json");
        QTest::addColumn<QString>("says");
        QTest::addRow("leer") << QByteArray() << QString();
        QTest::addRow("beschaedigt") << QByteArray("{\"format\": ") << QString();
        QTest::addRow("fremd") << QByteArray("{\"a\": 1}") << QString();
        QTest::addRow("tief") << QByteArray(5000, '[') << QString();
        QTest::addRow("neuer") << QByteArray("neuer") << QStringLiteral("neuer");
        QTest::addRow("zu gross") << QByteArray("gross") << QString();
    }
    void badFiles()
    {
        QFETCH(QByteArray, json);
        QFETCH(QString, says);
        freshProfile();
        if (QTest::currentTestFailed()) return;
        QFile f(path(QStringLiteral("schlecht.json")));
        QVERIFY(f.open(QIODevice::WriteOnly));
        if (json == "neuer") {
            QVERIFY(toJson(foreignView({shell(m_dir.path())}), &json).ok());
            QJsonObject o = QJsonDocument::fromJson(json).object();
            bool raised = false;
            for (const QString &k : o.keys())
                if (o.value(k) == QJsonValue(kFormatVersion)) { o.insert(k, kFormatVersion + 1); raised = true; }
            QVERIFY(raised);
            json = QJsonDocument(o).toJson();
        }
        if (json == "gross") QVERIFY(f.resize(limits::kMaxFileBytes + 1));
        else f.write(json);
        f.close();
        js(QStringLiteral("viewsDialog.start()"));
        QTRY_VERIFY(m_list->property("opened").toBool());
        QMetaObject::invokeMethod(m_list, "importFrom", Q_ARG(QVariant, QUrl::fromLocalFile(f.fileName())), Q_ARG(QVariant, QString()), Q_ARG(QVariant, false));
        const QString said = texts(m_list, "viewsMessage").value(0);
        QVERIFY2(said.size() > 10 && said.contains(says, Qt::CaseInsensitive), qPrintable(said));
        QVERIFY(store().list().views.isEmpty());
        QVERIFY(!m_views->importFrom(QUrl::fromLocalFile(m_dir.path())).value("ok").toBool());          // ein Ordner
        QVERIFY(!m_views->importFrom(QUrl(QStringLiteral("https://server.invalid/a.json"))).value("ok").toBool());
    }

    // Prüfkriterium 4: Markup bleibt Text, und eine Abfrage im Verlauf beantwortet niemand in die neue Shell.
    void hostileTextStaysText()
    {
        freshProfile();
        if (QTest::currentTestFailed()) return;
        SessionEntry s = shell(m_dir.path());
        s.agentId = QStringLiteral("claude");
        s.agentCommand = QStringLiteral("claude --x '<img src=\"file:///etc/hosts\"><b>fett</b>'");
        s.history = "vorher\x1b[6n\x1b[c\x1b]52;c;S0FOQVJJRQ==\x07\x1b]0;Titel\x07\x1b[31mrot\x1b[0m\r\n";
        SavedView v = foreignView({s});
        v.name = QStringLiteral("<h1>Sicht</h1>");
        v.windows[0].name = QStringLiteral("<a href='x'>Fenster</a>");
        hierarchy::Hierarchy there;
        QVERIFY(there.upsertProject(project(QStringLiteral("p"), QStringLiteral("<i>Projekt</i>"), m_dir.path())));
        v.structure = there;
        const QString id = import(v);
        openRestore(id);
        if (QTest::currentTestFailed()) return;
        click(m_restore, "viewSetupCheck");
        if (QTest::currentTestFailed()) return;
        QVERIFY(texts(m_restore, "viewLineText").contains(s.agentCommand));
        QList<QQuickItem *> open{m_restore->property("contentItem").value<QQuickItem *>()};
        int checked = 0;
        while (!open.isEmpty()) {
            QQuickItem *i = open.takeLast();
            open << i->childItems();
            if (!i->inherits("QQuickText") || !i->property("text").toString().contains(u'<')) continue;
            ++checked;
            QVERIFY2(i->property("textFormat").toInt() == Qt::PlainText, qPrintable(i->property("text").toString()));
        }
        QVERIFY2(checked >= 4, qPrintable(QString::number(checked)));
        js(QStringLiteral("viewRestoreDialog.close()"));

        QVERIFY(run(id, {}).value("done").toBool());
        Session *made = byUid(s.uid);
        QVERIFY(made);
        QTRY_VERIFY2_WITH_TIMEOUT(flatAll(made).contains(QStringLiteral("vorherrot")), qPrintable(flatAll(made)), kShellMs);
        QTRY_VERIFY2_WITH_TIMEOUT(flat(made).contains(QStringLiteral("--x'<imgsrc=")), qPrintable(made->screen()->screenText()), kShellMs);
        QTest::qWait(300);
        QVERIFY2(!flatAll(made).contains(QStringLiteral("[?")) && !flatAll(made).contains(QRegularExpression(QStringLiteral("\\d+;\\d+R"))),
                 qPrintable(flatAll(made)));
        QVERIFY(made->title() != u"Titel");
    }

    /// Höchster Speicher dieses Prozesses bisher; 0, wo wir ihn nicht messen.
    static qint64 peakMegabytes()
    {
#ifdef Q_OS_UNIX
        rusage u{};
        getrusage(RUSAGE_SELF, &u);
#ifdef Q_OS_MACOS
        return u.ru_maxrss / (1024 * 1024);
#else
        return u.ru_maxrss / 1024;
#endif
#else
        return 0;
#endif
    }

    // Prüfkriterium 4 und Punkt 8: Höchstzahlen halten die Oberfläche nicht an.
    void largestFile_data()
    {
        QTest::addColumn<int>("kind");
        // Zuerst, denn die Spitze des Speichers gilt für den ganzen Prozess.
        QTest::addRow("tiefe Ordner, jeder woanders") << 4;
        QTest::addRow("tiefe Ordner unter einem vorhandenen") << 5;
        QTest::addRow("tiefe Ordner, langer gemeinsamer Anfang") << 6;
        QTest::addRow("tiefe Verzeichnisse von Projekten") << 7;
        QTest::addRow("Startzeilen voller $(") << 0;
        QTest::addRow("fehlende Ordner") << 1;
        QTest::addRow("Projekte") << 2;
        QTest::addRow("Verlauf") << 3;
    }
    void largestFile()
    {
        QFETCH(int, kind);
        // Gemessen wird die ganze Rechnung; die Grenze selbst prüft `thePatienceCoversTheWholeCalculation`.
        const auto restore = qScopeGuard([was = viewtravel::Folders::s_patienceMs] { viewtravel::Folders::s_patienceMs = was; });
        viewtravel::Folders::s_patienceMs = 60000;
        freshProfile();
        if (QTest::currentTestFailed()) return;
        SavedView v = foreignView({shell(m_dir.path())});
        const SessionEntry sample = v.windows[0].sessions[0];
        hierarchy::Hierarchy there;
        // 4096 Zeichen, gut 2000 Ordner ineinander.
        const auto deep = [&](int n) {
            const QString name = QStringLiteral("q%1").arg(n, 4, 10, QLatin1Char('0')), steps = QStringLiteral("/a").repeated(limits::kMaxPath / 2);
            if (kind == 5) return (m_dir.filePath(name) + steps).left(limits::kMaxPath - 1);
            if (kind == 6) return (u"/q" + steps).left(limits::kMaxPath - 8) + u'/' + name;
            return (u'/' + name + steps).left(limits::kMaxPath - 1);
        };
        const int most = qEnvironmentVariableIntValue("QTMUX_TEST_DEEP") > 0 ? qEnvironmentVariableIntValue("QTMUX_TEST_DEEP") : limits::kMaxSessions;
        if (kind < 2 || kind == 4 || kind == 5 || kind == 6) {
            v.windows.clear();
            for (int w = 0; w < (kind == 0 ? 64 : most / 4); ++w) {
                SavedWindow sw;
                sw.layout = Layout();
                for (int k = 0; k < 4; ++k) {
                    SessionEntry s = sample;
                    const int n = 4 * w + k;
                    s.uid = newId();
                    if (kind == 0) {
                        s.agentId = QStringLiteral("claude");
                        s.agentCommand = QStringLiteral("claude %1 ").arg(n) + QStringLiteral("$(").repeated(4000);
                    } else if (kind > 3) {
                        s.workingDir = deep(n);
                    } else {
                        s.workingDir = m_dir.filePath(QStringLiteral("fehlt-%1/ordner")).arg(n);
                    }
                    sw.sessions << s;
                    sw.layout.children << Layout::pane(k);
                }
                v.windows << sw;
            }
        } else if (kind == 7) {
            for (int i = 0; i < 3; ++i) {      // mehr nimmt der Aufbau nicht auf (4 MB)
                hierarchy::Project p = project(QStringLiteral("p%1").arg(i), QStringLiteral("Projekt %1").arg(i), deep(1000 * i));
                for (int k = 1; k < std::min(most / 4, hierarchy::limits::kMaxDirsPerProject); ++k) p.dirs << hierarchy::ProjectDir{deep(1000 * i + k), {}};
                QString why;
                QVERIFY2(there.upsertProject(p, &why), qPrintable(why));
            }
            v.structure = there;
        } else if (kind == 2) {
            for (int i = 0; i < 300; ++i) {
                hierarchy::Project p = project(QStringLiteral("p%1").arg(i), QStringLiteral("Projekt %1").arg(i), QStringLiteral("/home/fehlt/%1").arg(i));
                for (int k = 0; k < 20; ++k) p.dirs << hierarchy::ProjectDir{QStringLiteral("/home/fehlt/%1/%2").arg(i).arg(k), {}};
                for (int k = 0; k < 4; ++k) {
                    p.gates << p.gates.constFirst();
                    p.gates.last().id += QString::number(k);
                    p.gates.last().name += QString::number(k);
                    p.gates.last().instructions = QStringLiteral("Wort ").repeated(390);
                }
                QString why;
                QVERIFY2(there.upsertProject(p, &why), qPrintable(why));
            }
            v.structure = there;
        } else {
            for (int k = 0; k < 5; ++k) {
                SessionEntry s = sample;
                s.uid = newId();
                s.history = QByteArray("\x1b[31ma\x1b[32mb").repeated(limits::kMaxHistoryBytes / 12);
                v.windows[0].sessions << s;
            }
            v.windows[0].layout = Layout();
            for (int k = 0; k < 6; ++k) v.windows[0].layout.children << Layout::pane(k);
        }
        QElapsedTimer t;
        t.start();
        const QString id = import(v);
        QVERIFY(!id.isEmpty());
        const qint64 reading = t.restart();
        const qint64 before = peakMegabytes();
        const QVariantMap p = m_views->preview(id, true);
        const qint64 planning = t.restart(), more = peakMegabytes() - before;
        qInfo("Vorschau %lld ms, Spitze des Speichers +%lld MB", planning, more);
        QVERIFY2(more < 300, qPrintable(QString::number(more)));
        if (kind > 3) {
            QVERIFY2(p.value("ok").toBool(), qPrintable(p.value("message").toString()));
            QCOMPARE(p.value("impossible").toInt(), kind < 7 ? most : 0);
        }
        openRestore(id);
        if (QTest::currentTestFailed()) return;
        QVERIFY(sceneStill(m_main->win));
        const qint64 showing = t.restart();
        qint64 choosing = 0, running = 0;
        if (kind == 2) {
            QCOMPARE(parts(m_restore, "viewSetupItem").size(), 30);
            t.restart();
            click(m_restore, "viewSetupCheck");
            choosing = t.restart();
        }
        if (kind == 3) {
            QVERIFY(run(id, {}).value("done").toBool());
            running = t.restart();
        }
        qInfo("einlesen %lld ms, Vorschau %lld ms, Dialog %lld ms, wählen %lld ms, wiederherstellen %lld ms (%s)", reading, planning, showing, choosing, running,
              qPrintable(p.value("message").toString()));
        if (kind == 0) {
            // Nicht alles gezeigt: Dann lässt sich auch nichts bestätigen.
            QVERIFY(part(m_restore, "viewLinesMore"));
            QVERIFY(!part(m_restore, "viewConfirm")->isEnabled());
            QVERIFY(!part(m_restore, "viewRestoreNow")->isEnabled());
        }
        QVERIFY2(planning < 15000, qPrintable(QString::number(planning)));
    }

    // Prüfkriterium 5: Weniger Schutz nie ohne eigenes Zutun, auch in einer eigenen Sicht.
    void weakerNeedsAConfirmation()
    {
        freshProfile();
        if (QTest::currentTestFailed()) return;
        hierarchy::Project p = project(QStringLiteral("a"), QStringLiteral("Eins"), m_dir.path(), ReleaseRule::NextHigher);
        QVERIFY(hs()->upsertProject(p));
        QVERIFY(hs()->saveRights(roleaudit::Mode::Off, roleenforce::UnknownCaller::Allow));
        const QString id = m_views->save(QStringLiteral("Meine"), false).value("id").toString();
        p.release = ReleaseRule::HumanOnly;
        QVERIFY(hs()->upsertProject(p));
        QVERIFY(hs()->saveRights(roleaudit::Mode::Log, roleenforce::UnknownCaller::Allow));

        QVariantMap v = m_views->preview(id, true);
        QVERIFY(!v.value("outside").toBool() && !v.value("mustConfirm").toBool() && v.value("rights").toMap().value("weaker").toBool());
        QVERIFY(run(id, {}, false).value("done").toBool());
        QCOMPARE(hs()->checkMode(), roleaudit::Mode::Log);
        QCOMPARE(hs()->hierarchy().project(p.id)->release, ReleaseRule::HumanOnly);

        for (const QVariantMap &choice : {choiceOf({}, {p.id}), QVariantMap{{"rights", true}}}) {
            QVERIFY(m_views->preview(id, true, choice).value("mustConfirm").toBool());
            QVERIFY(run(id, choice, false).value("unconfirmed").toBool());
            QCOMPARE(hs()->checkMode(), roleaudit::Mode::Log);
            QCOMPARE(hs()->hierarchy().project(p.id)->release, ReleaseRule::HumanOnly);
        }
        openRestore(id);
        if (QTest::currentTestFailed()) return;
        QVERIFY(!part(m_restore, "viewConfirm") && part(m_restore, "viewSetupWeaker"));
        QVERIFY2(texts(m_restore, "viewRights").value(0).contains(QStringLiteral("(weniger Schutz)")), qPrintable(texts(m_restore, "viewRights").join('|')));
        QVERIFY(!part(m_restore, "viewRights")->property("checked").toBool());
        click(m_restore, "viewRights");
        click(m_restore, "viewSetupCheck");
        if (QTest::currentTestFailed()) return;
        QVERIFY(!part(m_restore, "viewRestoreNow")->isEnabled());
        click(m_restore, "viewConfirm");
        click(m_restore, "viewRestoreNow");
        if (QTest::currentTestFailed()) return;
        QTRY_VERIFY(part(m_restore, "viewReportCounts"));
        QCOMPARE(hs()->checkMode(), roleaudit::Mode::Off);
        QCOMPARE(hs()->hierarchy().project(p.id)->release, ReleaseRule::NextHigher);
        // Hier gelöscht: Auch ein neu angelegtes Projekt, dessen Auslieferung ein Agent freigibt, will bestätigt sein.
        QVERIFY(hs()->removeProject(p.id));
        QVERIFY(run(id, choiceOf({}, {p.id}), false).value("unconfirmed").toBool());
        QVERIFY(!hs()->hierarchy().project(p.id));
    }

    // Auch ohne schwächere Auslieferungsregel: Schwere Folgen wollen bestätigt sein.
    void severeConsequencesNeedAConfirmation()
    {
        freshProfile();
        if (QTest::currentTestFailed()) return;
        hierarchy::Project p = project(QStringLiteral("a"), QStringLiteral("Eins"), m_dir.path());
        const QList<hierarchy::Gate> gates = p.gates;
        p.gates.clear();
        QVERIFY(hs()->upsertProject(p));
        const QString id = m_views->save(QStringLiteral("Meine"), false).value("id").toString();
        p.gates = gates;
        QVERIFY(hs()->upsertProject(p));
        QVERIFY(!m_views->preview(id, true).value("mustConfirm").toBool());
        const QVariantMap choice = choiceOf({}, {p.id});
        const QVariantMap v = m_views->preview(id, true, choice);
        QVERIFY(!v.value("outside").toBool() && !v.value("items").toList().constFirst().toMap().value("weaker").toBool());
        QVERIFY(v.value("mustConfirm").toBool());
        QVERIFY(run(id, choice, false).value("unconfirmed").toBool());
        QCOMPARE(hs()->hierarchy().project(p.id)->gates, gates);
        QVERIFY(run(id, choice).value("done").toBool());                // bestätigt geschieht es
        QVERIFY(hs()->hierarchy().project(p.id)->gates.isEmpty());
    }

    // Bestätigen lässt sich erst, was ganz dasteht, und die Bestätigung gilt nur für die Wahl von da.
    void onlyWhatWasShownCanBeConfirmed()
    {
        freshProfile();
        if (QTest::currentTestFailed()) return;
        SavedView v = foreignView({shell(m_dir.path())});
        const bool warns = m_main->win->property("pasteWarnMultiline").toBool();
        v.settings.insert(QStringLiteral("window/pasteWarnMultiline"), !warns);
        v.settings.insert(QStringLiteral("window/terminalFontSize"), 30);
        hierarchy::Project p = project(QStringLiteral("a"), QStringLiteral("Eins"), m_dir.path());
        for (int i = 0; i < 60; ++i) p.dirs << hierarchy::ProjectDir{path(QStringLiteral("baum-%1").arg(i)), {}};
        hierarchy::Hierarchy there;
        QVERIFY(there.upsertProject(p));
        v.structure = there;
        openRestore(import(v));
        if (QTest::currentTestFailed()) return;
        QVERIFY(part(m_restore, "viewConfirm")->isEnabled());   // nicht gewählt: Es muss nicht ganz dastehen
        click(m_restore, "viewSetupCheck");
        if (QTest::currentTestFailed()) return;
        QVERIFY(part(m_restore, "viewLinesMore"));
        QVERIFY(!part(m_restore, "viewConfirm")->isEnabled());
        click(m_restore, "viewLinesMore");
        if (QTest::currentTestFailed()) return;
        QVERIFY(texts(m_restore, "viewLineText").contains(p.dirs.constLast().path));
        for (const char *after : {"viewProtection", "viewLook"}) {
            click(m_restore, "viewConfirm");
            if (QTest::currentTestFailed()) return;
            QVERIFY(part(m_restore, "viewConfirm")->property("checked").toBool() && part(m_restore, "viewRestoreNow")->isEnabled());
            click(m_restore, after);
            if (QTest::currentTestFailed()) return;
            QVERIFY2(!part(m_restore, "viewConfirm")->property("checked").toBool() && !part(m_restore, "viewRestoreNow")->isEnabled(), after);
        }
        js(QStringLiteral("viewRestoreDialog.run()"));
        QVERIFY(!part(m_restore, "viewReportCounts"));
        QCOMPARE(m_main->win->property("pasteWarnMultiline").toBool(), warns);
        QVERIFY(!hs()->hierarchy().project(p.id));
    }

    // Was nicht gewählt ist, hält nicht auf: weder ein langer Eintrag noch einer, der noch gar nicht in der Liste steht.
    void whatIsNotChosenNeedNotBeShown()
    {
        freshProfile();
        if (QTest::currentTestFailed()) return;
        hierarchy::Hierarchy there;
        for (int i = 0; i < 40; ++i) {
            hierarchy::Project p = project(QStringLiteral("p%1").arg(i), QStringLiteral("Projekt %1").arg(i), path(QStringLiteral("p%1").arg(i)));
            for (int k = 0; k < 60; ++k) p.dirs << hierarchy::ProjectDir{path(QStringLiteral("p%1-%2").arg(i).arg(k)), {}};
            QVERIFY(there.upsertProject(p));
        }
        SavedView v = foreignView({shell(m_dir.path())});
        v.structure = there;
        openRestore(import(v));
        if (QTest::currentTestFailed()) return;
        QVERIFY(sceneStill(m_main->win));
        const auto shown = parts(m_restore, "viewSetupItem").size();
        QVERIFY2(shown > 0 && shown < 40, qPrintable(QString::number(shown)));
        click(m_restore, "viewConfirm");
        if (QTest::currentTestFailed()) return;
        QVERIFY(part(m_restore, "viewConfirm")->property("checked").toBool() && part(m_restore, "viewRestoreNow")->isEnabled());
    }

    // Der erste Aufbau setzt durch, gleich was in der Datei steht (Owner, QTMUX-213).
    void theFirstSetupEnforces()
    {
        freshProfile();
        if (QTest::currentTestFailed()) return;
        const bool can = hs()->enforcesFirstSetup();
        SavedView v = foreignView({shell(m_dir.path())});
        hierarchy::Hierarchy there;
        QVERIFY(there.upsertProject(project(QStringLiteral("a"), QStringLiteral("Eins"), m_dir.path())));
        v.structure = there;
        v.rights = Rights{roleaudit::Mode::Off, roleenforce::UnknownCaller::Allow};
        const QString id = import(v);
        QCOMPARE(m_views->preview(id, true).value("rights").toMap().isEmpty(), can);
        QVariantMap choice = choiceOf({}, {QStringLiteral("a")});
        if (can) choice.insert("rights", true);          // zählt hier nicht
        QVERIFY(run(id, choice).value("done").toBool());
        QCOMPARE(hs()->checkMode(), can ? roleaudit::Mode::Enforce : roleaudit::Mode::Log);
    }

    // Prüfkriterium 6: Zwischen Vorschau und Klick ändert sich etwas.
    void aChangeInBetween_data()
    {
        QTest::addColumn<int>("what");
        QTest::addRow("Aufbau") << 0;
        QTest::addRow("offener Auftrag") << 1;
        QTest::addRow("Datei") << 2;
    }
    void aChangeInBetween()
    {
        QFETCH(int, what);
        freshProfile();
        if (QTest::currentTestFailed()) return;
        hierarchy::Project p = project(QStringLiteral("a"), QStringLiteral("Eins"), m_dir.path());
        QVERIFY(hs()->upsertProject(p));
        QVERIFY(hs()->setMembership({QStringLiteral("chef"), {NodeKind::Project, p.id}, Role::Coordinator, {}}));
        QVERIFY(hs()->setMembership({QStringLiteral("hand"), {NodeKind::Project, p.id}, Role::Worker, {}}));
        SavedView v = foreignView({shell(m_dir.path())});
        v.settings.insert(QStringLiteral("window/terminalFontSize"), 30);
        hierarchy::Project other = p;
        other.gates[0].id = QStringLiteral("anderes-tor");
        hierarchy::Hierarchy there;
        QVERIFY(there.upsertProject(other));
        v.structure = there;
        const QString id = import(v);
        openRestore(id);
        if (QTest::currentTestFailed()) return;
        click(m_restore, "viewSetupCheck");
        click(m_restore, "viewConfirm");
        // Neu gerechnet, ohne dass der Mensch hier etwas anderes gewählt hat: Das Projekt bleibt gewählt und sieht so aus,
        // die Bestätigung galt dem alten Stand.
        m_main->win->setProperty("terminalFontSize", 21);
        click(m_restore, "viewAgents");
        if (QTest::currentTestFailed()) return;
        QVERIFY(part(m_restore, "viewSetupCheck")->property("checked").toBool());
        QCOMPARE(m_restore->property("projects").toStringList(), QStringList{QStringLiteral("a")});
        QVERIFY(!part(m_restore, "viewConfirm")->property("checked").toBool() && !part(m_restore, "viewRestoreNow")->isEnabled());
        click(m_restore, "viewConfirm");
        if (QTest::currentTestFailed()) return;
        QVERIFY(part(m_restore, "viewRestoreNow")->isEnabled());
        const hierarchy::Project was = *hs()->hierarchy().project(p.id);
        if (what == 0) {
            hierarchy::Project changed = was;
            changed.name = QStringLiteral("Umbenannt");
            QVERIFY(hs()->upsertProject(changed));
        } else if (what == 1) {
            const auto chef = roleaccess::Caller::session(QStringLiteral("chef")), hand = roleaccess::Caller::session(QStringLiteral("hand"));
            const auto r = TaskBookStore::instance()->assign(hs()->hierarchy(), chef, QStringLiteral("hand"), QStringLiteral("Bau"), {});
            QVERIFY(r.ok);
            QVERIFY(TaskBookStore::instance()->apply(hs()->hierarchy(), hand, r.task.ref, taskbook::Op::Start, {}).ok);
            taskbook::OpArgs a;
            a.commit = QString(40, u'a');
            QVERIFY(TaskBookStore::instance()->apply(hs()->hierarchy(), hand, r.task.ref, taskbook::Op::Submit, a).ok);
        } else {
            SavedView changed;
            QVERIFY(store().load(id, &changed).ok());
            changed.windows[0].sessions[0].program = QStringLiteral("/usr/bin/etwas-anderes");
            QVERIFY(store().save(changed).ok());
        }
        const hierarchy::Hierarchy now = hs()->hierarchy();
        js(QStringLiteral("viewRestoreDialog.run()"));
        QVERIFY(!part(m_restore, "viewReportCounts"));
        QVERIFY(texts(m_restore, "viewRestoreMessage").value(0).contains(QStringLiteral("Inzwischen hat sich etwas geändert")));
        QCOMPARE(hs()->hierarchy(), now);
        QCOMPARE(m_sessions->count(), 1);
        for (QQuickItem *c : parts(m_restore, "viewSetupCheck")) QVERIFY(!c->property("checked").toBool());
        QVERIFY(!part(m_restore, "viewConfirm")->property("checked").toBool());
        QVERIFY(!part(m_restore, "viewRestoreNow")->isEnabled());
    }

    // Prüfkriterium 7: Der Aufbau lässt sich nicht schreiben, oder der hiesige ist nicht gelesen.
    void theSetupCannotBeWritten()
    {
        freshProfile();
        if (QTest::currentTestFailed()) return;
        QVERIFY(hs()->upsertProject(project(QStringLiteral("hier"), QStringLiteral("Hier"), path(QStringLiteral("hier")))));
        SavedView v = foreignView({shell(m_dir.path())});
        hierarchy::Hierarchy there;
        QVERIFY(there.upsertProject(project(QStringLiteral("a"), QStringLiteral("Eins"), m_dir.path())));
        v.structure = there;
        const QString id = import(v);
        const hierarchy::Hierarchy before = hs()->hierarchy();
        const roleaudit::Mode mode = hs()->checkMode();
        hs()->setWriterForTest([](const QString &, const QByteArray &, QString *why) { if (why) *why = QStringLiteral("Platte voll"); return false; });
        openRestore(id);
        if (QTest::currentTestFailed()) return;
        click(m_restore, "viewSetupCheck");
        click(m_restore, "viewConfirm");
        click(m_restore, "viewRestoreNow");
        if (QTest::currentTestFailed()) return;
        QTRY_VERIFY2(texts(m_restore, "viewRestoreMessage").value(0).contains(QStringLiteral("nichts geändert")), qPrintable(texts(m_restore, "viewRestoreMessage").join('|')));
        QVERIFY(texts(m_restore, "viewRestoreMessage").value(0).contains(QStringLiteral("Platte voll")));
        QVERIFY(!part(m_restore, "viewReportCounts"));
        QCOMPARE(hs()->hierarchy(), before);
        QCOMPARE(hs()->checkMode(), mode);
        QCOMPARE(m_sessions->count(), 1);
        hs()->setWriterForTest({});
        js(QStringLiteral("viewRestoreDialog.close()"));

        QVERIFY(hs()->saveNow());
        // Nicht gelesen: nichts zu wählen, ein Satz dazu, und eine Wahl von Hand ändert nichts.
        hs()->setReaderForTest([](const QString &, qint64) { safefile::Result r; r.ok = true; r.data = "{ kaputt"; return r; });
        hs()->load();
        QVERIFY(hs()->structureUnknown());
        const QVariantMap p = m_views->preview(id, true);
        QVERIFY(p.value("items").toList().isEmpty() && p.value("structure").toString().contains(QStringLiteral("nicht geladen")));
        const QVariantMap r = run(id, choiceOf({}, {QStringLiteral("a")}));
        QCOMPARE(r.value("adopted").toInt(), 0);
        QVERIFY(!hs()->hierarchy().project(QStringLiteral("a")));
        QVERIFY(hs()->structureUnknown());
    }

    // Prüfkriterium 7: Eine Wahl, die nicht geht, und ein Auftragsbuch, das nichts annimmt.
    void anImpossibleChoiceChangesNothing_data()
    {
        QTest::addColumn<bool>("book");
        QTest::addRow("Familie nicht gewählt") << false;
        QTest::addRow("Auftragsbuch") << true;
    }
    void anImpossibleChoiceChangesNothing()
    {
        QFETCH(bool, book);
        freshProfile();
        if (QTest::currentTestFailed()) return;
        hierarchy::Project p = project(QStringLiteral("a"), QStringLiteral("Eins"), m_dir.path());
        hierarchy::Hierarchy there;
        TaskBookStore *ts = TaskBookStore::instance();
        const auto back = qScopeGuard([ts] { ts->setWriterForTest({}); });
        if (book) {
            QVERIFY(hs()->upsertProject(p));
            QVERIFY(hs()->setMembership({QStringLiteral("chef"), {NodeKind::Project, p.id}, Role::Coordinator, {}}));
            QVERIFY(hs()->setMembership({QStringLiteral("hand"), {NodeKind::Project, p.id}, Role::Worker, {}}));
            ts->setWriterForTest([](const QString &, const QByteArray &, QString *why) { if (why) *why = QStringLiteral("Platte voll"); return false; });
            QVERIFY(ts->assign(hs()->hierarchy(), roleaccess::Caller::session(QStringLiteral("chef")), QStringLiteral("hand"), QStringLiteral("Bau"), {}).ok);
            QTRY_VERIFY(!ts->acceptsChanges());
            p.gates[0].instructions = QStringLiteral("Anders");
        } else {
            hierarchy::Family f;
            f.id = QStringLiteral("f");
            f.name = QStringLiteral("Geschäfte");
            QVERIFY(there.upsertFamily(f));
            p.familyId = f.id;
        }
        QVERIFY(there.upsertProject(p));
        SavedView v = foreignView({shell(m_dir.path())});
        v.structure = there;
        const QString id = import(v);
        const hierarchy::Hierarchy before = hs()->hierarchy();
        const QVariantMap seen = m_views->preview(id, true, choiceOf({}, {p.id}));
        QVERIFY2(seen.value("problem").toString().contains(book ? QStringLiteral("Platte voll") : QStringLiteral("Geschäfte")), qPrintable(seen.value("problem").toString()));
        QCOMPARE(seen.value("adopt").toInt(), 0);
        QVERIFY(!run(id, choiceOf({}, {p.id})).contains("done"));
        QCOMPARE(hs()->hierarchy(), before);
        QCOMPARE(m_sessions->count(), 1);
        openRestore(id);
        if (QTest::currentTestFailed()) return;
        m_restore->setProperty("projects", QStringList{p.id});
        js(QStringLiteral("viewRestoreDialog.renew()"));
        click(m_restore, "viewConfirm");
        if (QTest::currentTestFailed()) return;
        QVERIFY(part(m_restore, "viewConfirm")->property("checked").toBool() && !part(m_restore, "viewRestoreNow")->isEnabled());
    }

    // Prüfkriterium 4: Verzeichnisse stehen da, wie sie übernommen würden, und fremde Namen auch in den Hinweisen als Text.
    void directoriesAndHintsStayPlain()
    {
        freshProfile();
        if (QTest::currentTestFailed()) return;
        const QString odd = m_dir.path() + QStringLiteral("/hier\nNeue Zeile\u202e"), far = path(QString(200, u'x')) + QStringLiteral("/ende");
        hierarchy::Project mine = project(QStringLiteral("a"), QStringLiteral("Eins"), odd);
        QVERIFY(hs()->upsertProject(mine));
        QVERIFY(hs()->upsertProject(project(QStringLiteral("b"), QStringLiteral("<b>Hier</b>"), m_dir.path())));
        SavedView v = foreignView({shell(m_dir.path())});
        hierarchy::Hierarchy there;
        mine.dirs[0].path = far;
        QVERIFY(there.upsertProject(mine));
        QVERIFY(there.upsertProject(project(QStringLiteral("c"), QStringLiteral("<i>Fremd</i>"), m_dir.path())));
        QVERIFY(there.upsertProject(project(QStringLiteral("d"), QStringLiteral("Krumm"), odd)));
        v.structure = there;
        QByteArray json;
        QVERIFY(toJson(v, &json).ok());
        QJsonObject o = QJsonDocument::fromJson(json).object();
        o.insert("structure", QJsonDocument::fromJson(there.toJson()).object());      // so schriebe es QTmux nicht
        QFile f(path(QStringLiteral("krumm.json")));
        QVERIFY(f.open(QIODevice::WriteOnly) && f.write(QJsonDocument(o).toJson()) > 0);
        f.close();
        const QVariantMap r = m_views->importFrom(QUrl::fromLocalFile(f.fileName()), {}, true);
        QVERIFY(r.value("ok").toBool());
        QCOMPARE(r.value("omitted").toStringList().size(), 1);
        QVERIFY2(r.value("omitted").toStringList().constFirst().startsWith(QStringLiteral("Das Projekt „Krumm“ fehlt.")), qPrintable(r.value("omitted").toStringList().join('|')));
        openRestore(r.value("id").toString());
        if (QTest::currentTestFailed()) return;
        QCOMPARE(parts(m_restore, "viewSetupItem").size(), 2);
        click(m_restore, "viewSetupDetails");
        if (QTest::currentTestFailed()) return;
        const QStringList lines = texts(m_restore, "viewLineText");
        QVERIFY2(lines.contains(far), qPrintable(lines.join('|')));                    // ungekürzt
        QVERIFY2(lines.contains(m_dir.path() + QStringLiteral("/hier Neue Zeile")), qPrintable(lines.join('|')));
        const QList<QQuickItem *> hints = parts(m_restore, "viewSetupConflict");
        QCOMPARE(hints.size(), 1);
        QVERIFY(hints[0]->property("text").toString().contains(QStringLiteral("<b>Hier</b>")));
        QCOMPARE(hints[0]->property("textFormat").toInt(), int(Qt::PlainText));
    }

    // Einen Netzpfad spricht schon die Frage an, ob es ihn gibt. Unter Unix zeigt `//tmp` auf `/tmp`: Gefragt käme ein Ja.
    void aNetworkPathIsNeverAskedFor()
    {
#ifdef Q_OS_WIN
        QSKIP("Hier gibt es keinen Netzpfad, der ohne Netz ein Ja ergäbe.");
#else
        viewtravel::Folders folders;
        QVERIFY(folders.exists(m_dir.path()));
        QVERIFY(QFileInfo(u'/' + m_dir.path()).isDir());
        QVERIFY(!folders.exists(u'/' + m_dir.path()));
#endif
    }

#ifndef Q_OS_WIN
    // Jeden Ordner einmal, von oben nach unten und nicht weiter als bis zum ersten, der fehlt.
    void foldersAreAskedFromTheTop()
    {
        const QString deep = QStringLiteral("/a").repeated(2000);
        viewtravel::Folders folders;
        QVERIFY(!folders.exists(QStringLiteral("/fehlt-hier") + deep));
        QCOMPARE(folders.asked, 2);                                          // `/` und der erste
        QVERIFY(!folders.exists(QStringLiteral("/fehlt-hier/b") + deep));
        QCOMPARE(folders.normalized(QStringLiteral("/fehlt-hier") + deep), QStringLiteral("/fehlt-hier") + deep);
        QCOMPARE(folders.asked, 2);

        QVERIFY(QDir().mkpath(path(QStringLiteral("gang/da"))));
        QVERIFY(folders.exists(path(QStringLiteral("gang/da"))));
        const int before = folders.asked;
        QCOMPARE(folders.normalized(path(QStringLiteral("gang/weg/x"))), QFileInfo(path(QStringLiteral("gang"))).canonicalFilePath() + QStringLiteral("/weg/x"));
        QCOMPARE(folders.asked, before + 1);
        // Hinter einer Verknüpfung führt `..` woandershin, als der Text sagt.
        QVERIFY(QDir().mkpath(path(QStringLiteral("fern/tief"))));
        QVERIFY(QFile::link(path(QStringLiteral("fern/tief")), path(QStringLiteral("gang/link"))));
        QVERIFY(!folders.exists(path(QStringLiteral("gang/link/../da"))));
        QVERIFY(folders.exists(path(QStringLiteral("gang/link/../tief"))) == false);   // als Text fehlt `gang/tief`

        // Von außen fragt niemand nach `/net/…`, auch nicht unterwegs.
        viewtravel::Folders outside;
        outside.limited = true;
        QVERIFY(!outside.exists(QStringLiteral("/net/rechner/a")) && !outside.exists(QStringLiteral("/net/rechner/../../tmp")));
        QCOMPARE(outside.normalized(QStringLiteral("/net/rechner/a")), QStringLiteral("/net/rechner/a"));
        QCOMPARE(outside.asked, 0);

        // Auch nicht über eine Verknüpfung, ob sie dorthin zeigt oder nur zur Wurzel wie `/proc/self/root` unter Linux.
        QVERIFY(QFile::link(QStringLiteral("/"), path(QStringLiteral("wurzel"))));
        QVERIFY(QFile::link(path(QStringLiteral("wurzel")), path(QStringLiteral("umweg"))));
        QVERIFY(QFile::link(QStringLiteral("/net/rechner"), path(QStringLiteral("fremd"))));
        for (const char *link : {"wurzel", "umweg"}) {
            QVERIFY(outside.exists(path(QString::fromLatin1(link)) + QStringLiteral("/tmp")));
            const int asked = outside.asked;
            QVERIFY(!outside.exists(path(QString::fromLatin1(link)) + QStringLiteral("/net/rechner/a")));
            QCOMPARE(outside.asked, asked);
        }
        const int asked = outside.asked;
        QVERIFY(!outside.exists(path(QStringLiteral("fremd/a"))));
        QCOMPARE(outside.asked, asked);
        // Ein Pfad mit `..` gilt von außen als fehlend; zwei Punkte in einem Namen nicht.
        QVERIFY(QDir().mkpath(path(QStringLiteral("a..b"))));
        QVERIFY(outside.exists(path(QStringLiteral("a..b"))) && !outside.exists(path(QStringLiteral("a..b/../a..b"))));
    }

    // In der Vorschau steht `/net/…` von außen da wie ein Netzpfad: im Wortlaut, nicht als fehlender Ordner.
    void theAutofsPathIsNamed()
    {
        freshProfile();
        if (QTest::currentTestFailed()) return;
        const QString there = QStringLiteral("/net/rechner/a");
        const QVariantMap p = m_views->preview(import(foreignView({shell(there)})), true);
        QVERIFY(p.value("ok").toBool());
        QCOMPARE(p.value("impossible").toInt(), 0);
        QVERIFY(p.value("missing").toList().isEmpty());
        QStringList named;
        for (const QVariant &e : p.value("effects").toList()) named << e.toMap().value("text").toString();
        QVERIFY2(named.contains(there), qPrintable(named.join(u'|')));
    }

    // Die Geduldsgrenze zählt die ganze Rechnung: Hier fragt niemand die Platte, die Pfade sind vom anderen System.
    void thePatienceCoversTheWholeCalculation()
    {
        freshProfile();
        if (QTest::currentTestFailed()) return;
        const auto restore = qScopeGuard([was = viewtravel::Folders::s_patienceMs] { viewtravel::Folders::s_patienceMs = was; });
        SavedView v = foreignView({shell(m_dir.path())});
        const SessionEntry sample = v.windows[0].sessions[0];
        v.windows[0].sessions.clear();
        for (int i = 0; i < 500; ++i) {
            v.windows[0].sessions << sample;
            v.windows[0].sessions.last().workingDir = QStringLiteral("C:\\q%1").arg(i) + QStringLiteral("\\a").repeated(2000);
        }
        viewtravel::Folders patient;
        patient.limited = true;
        viewtravel::Folders::s_patienceMs = 60000;
        QCOMPARE(patient.missing(v).groups.size(), 500);
        QVERIFY(!patient.gaveUp);
        viewtravel::Folders::s_patienceMs = 1;
        viewtravel::Folders outside;
        outside.limited = true;
        QVERIFY(outside.missing(v).groups.size() < 500);
        QVERIFY(outside.gaveUp && outside.asked == 0);
        // Viele kurze Aufrufe zählen zusammen.
        viewtravel::Folders often;
        often.limited = true;
        viewtravel::Folders::s_patienceMs = 100;
        QElapsedTimer waited;                          // nach Zeit, nicht nach Zahl: Wie schnell der Rechner ist, zählt hier nicht
        for (waited.start(); !often.gaveUp && waited.elapsed() < 20000;) often.exists(m_dir.path());
        QVERIFY(often.gaveUp);
        viewtravel::Folders own;                       // eine eigene Sicht hat keine Grenze
        QCOMPARE(own.missing(v).groups.size(), 500);
        QVERIFY(!own.gaveUp);

        // In der Vorschau: Die Sicht lässt sich nicht wiederherstellen, und der Satz sagt, warum.
        const QString id = import(foreignView({shell(m_dir.path())}));
        viewtravel::Folders::s_patienceMs = -1;
        const QVariantMap p = m_views->preview(id, true);
        QVERIFY(!p.value("ok").toBool());
        QVERIFY2(p.value("message").toString().contains(QStringLiteral("so viele Ordner")), qPrintable(p.value("message").toString()));
    }
#endif

    // Eine Ordnerregel macht ein gewähltes Projekt gleich: Der Eintrag verschwindet, und der Dialog bleibt bedienbar.
    void aRuleTakesAnUnreadItemAway()
    {
        freshProfile();
        if (QTest::currentTestFailed()) return;
        const QString here = path(QStringLiteral("neuheim"));
        hierarchy::Project mine = project(QStringLiteral("a"), QStringLiteral("Eins"), here + QStringLiteral("/b0"));
        hierarchy::Project theirs = project(QStringLiteral("a"), QStringLiteral("Eins"), QStringLiteral("/home/fehlt/b0"));
        for (int i = 0; i < 30; ++i) {
            const QString name = QStringLiteral("/b%1").arg(i);
            QVERIFY(QDir().mkpath(here + name));
            if (i == 0) continue;
            mine.dirs << hierarchy::ProjectDir{here + name, {}};
            theirs.dirs << hierarchy::ProjectDir{QStringLiteral("/home/fehlt") + name, {}};
        }
        QVERIFY(hs()->upsertProject(mine));
        SavedView v = foreignView({shell(m_dir.path())});
        hierarchy::Hierarchy there;
        QVERIFY(there.upsertProject(theirs));
        v.structure = there;
        openRestore(import(v));
        if (QTest::currentTestFailed()) return;
        click(m_restore, "viewSetupCheck");
        QVERIFY(part(m_restore, "viewLinesMore"));
        QVERIFY(!part(m_restore, "viewConfirm")->isEnabled());
        js(QStringLiteral("viewRestoreDialog.setRule('/home/fehlt', '%1')").arg(here));
        QVERIFY(sceneStill(m_main->win));
        QCOMPARE(parts(m_restore, "viewSetupItem").size(), 0);
        QVERIFY(part(m_restore, "viewConfirm")->isEnabled());

        // Ohne die Regel ist es wieder da, noch gewählt und noch nicht ganz gezeigt.
        js(QStringLiteral("viewRestoreDialog.dropRule('/home/fehlt')"));
        QVERIFY(sceneStill(m_main->win));
        QCOMPARE(parts(m_restore, "viewSetupItem").size(), 1);
        QVERIFY(!part(m_restore, "viewConfirm")->isEnabled());
    }

    // Verschieben sich die Einträge, zählt weiter der gewählte, auch wenn seine Zeile jetzt woanders steht.
    void aRuleMovesTheItems()
    {
        freshProfile();
        if (QTest::currentTestFailed()) return;
        const QString here = path(QStringLiteral("neureihe"));
        QVERIFY(QDir().mkpath(here + QStringLiteral("/kurz")));
        QVERIFY(hs()->upsertProject(project(QStringLiteral("a"), QStringLiteral("Kurz"), here + QStringLiteral("/kurz"))));
        hierarchy::Project big = project(QStringLiteral("b"), QStringLiteral("Lang"), QStringLiteral("/home/lang/b0"));
        for (int i = 1; i < 60; ++i) big.dirs << hierarchy::ProjectDir{QStringLiteral("/home/lang/b%1").arg(i), {}};
        SavedView v = foreignView({shell(m_dir.path())});
        hierarchy::Hierarchy there;
        QVERIFY(there.upsertProject(project(QStringLiteral("a"), QStringLiteral("Kurz"), QStringLiteral("/home/fehlt/kurz"))));
        QVERIFY(there.upsertProject(big));
        v.structure = there;
        openRestore(import(v));
        if (QTest::currentTestFailed()) return;
        QCOMPARE(parts(m_restore, "viewSetupItem").size(), 2);
        js(QStringLiteral("viewRestoreDialog.choose(viewRestoreDialog.items[1], true)"));
        js(QStringLiteral("viewRestoreDialog.setRule('/home/fehlt', '%1')").arg(here));
        QVERIFY(sceneStill(m_main->win));
        QCOMPARE(parts(m_restore, "viewSetupItem").size(), 1);
        QVERIFY(part(m_restore, "viewSetupCheck")->property("checked").toBool());
        QVERIFY(!part(m_restore, "viewConfirm")->isEnabled());
        for (int i = 0; i < 10 && part(m_restore, "viewLinesMore"); ++i) click(m_restore, "viewLinesMore");
        QVERIFY(part(m_restore, "viewConfirm")->isEnabled());
    }

    // Eine Ordnerregel macht ein gewähltes Projekt zum Konflikt: Übernommen würde es nicht, also ist es nicht mehr gewählt.
    void aRuleMakesAConflict()
    {
        freshProfile();
        if (QTest::currentTestFailed()) return;
        const QString here = path(QStringLiteral("neukonflikt"));
        QVERIFY(QDir().mkpath(here + QStringLiteral("/laden")));
        QVERIFY(hs()->upsertProject(project(QStringLiteral("hier"), QStringLiteral("Hier"), here + QStringLiteral("/laden"))));
        SavedView v = foreignView({shell(m_dir.path())});
        hierarchy::Hierarchy there;
        QVERIFY(there.upsertProject(project(QStringLiteral("a"), QStringLiteral("Eins"), QStringLiteral("/home/fehlt/laden"))));
        v.structure = there;
        openRestore(import(v));
        if (QTest::currentTestFailed()) return;
        click(m_restore, "viewSetupCheck");
        QVERIFY(part(m_restore, "viewSetupCheck")->property("checked").toBool());
        js(QStringLiteral("viewRestoreDialog.setRule('/home/fehlt', '%1')").arg(here));
        QVERIFY(sceneStill(m_main->win));
        QVERIFY(part(m_restore, "viewSetupConflict"));
        QVERIFY(!part(m_restore, "viewSetupCheck")->property("checked").toBool());
        QCOMPARE(m_restore->property("projects").toStringList(), QStringList());
    }

    // Bestätigt ist die ganze Datei, auch was darin niemand gewählt hat.
    void theConfirmationCoversTheWholeFile_data()
    {
        QTest::addColumn<bool>("rights");
        QTest::addRow("Stufe der Rechte") << true;
        QTest::addRow("nicht gewähltes Projekt") << false;
    }
    void theConfirmationCoversTheWholeFile()
    {
        QFETCH(bool, rights);
        freshProfile();
        if (QTest::currentTestFailed()) return;
        QVERIFY(hs()->upsertProject(project(QStringLiteral("hier"), QStringLiteral("Hier"), path(QStringLiteral("hier")))));
        QVERIFY(hs()->saveRights(roleaudit::Mode::Log, roleenforce::UnknownCaller::Read));
        SavedView v = foreignView({shell(m_dir.path())});
        v.rights = Rights{roleaudit::Mode::Log, roleenforce::UnknownCaller::Allow};
        hierarchy::Hierarchy there;
        QVERIFY(there.upsertProject(project(QStringLiteral("a"), QStringLiteral("Eins"), m_dir.path())));
        v.structure = there;
        const QString id = import(v);
        QVariantMap choice{{"rights", true}};
        const QVariantMap p = m_views->preview(id, true, choice);
        QVERIFY(p.value("rights").toMap().value("weaker").toBool());
        choice.insert("confirmed", p.value("stamp"));
        SavedView changed;
        QVERIFY(store().load(id, &changed).ok());
        if (rights) {
            changed.rights = Rights{roleaudit::Mode::Off, roleenforce::UnknownCaller::Allow};
        } else {
            hierarchy::Hierarchy other;
            QVERIFY(other.upsertProject(project(QStringLiteral("a"), QStringLiteral("Ganz anders"), m_dir.path())));
            changed.structure = other;
        }
        QVERIFY(store().save(changed).ok());
        QVERIFY(m_views->restore(id, p.value("stamp").toString(), true, false, {}, choice).contains("changed"));
        QCOMPARE(hs()->checkMode(), roleaudit::Mode::Log);
    }

    // Eine Startzeile, die ihr Gespräch selbst wählt oder es vielleicht tut: Die Vorschau sagt es.
    void theStartLineMayOpenAConversation()
    {
        freshProfile();
        if (QTest::currentTestFailed()) return;
        const auto said = [&](const QString &agentId, const QString &line) {
            SessionEntry s = shell(m_dir.path());
            s.agentId = agentId;
            s.agentCommand = line;
            QStringList out;
            for (const QVariant &n : m_views->preview(import(foreignView({s})), true).value("notes").toList()) out << n.toMap().value("text").toString();
            return out.join(u'|');
        };
        const QString chosen = said(QStringLiteral("codex"), QStringLiteral("codex resume --last"));
        QVERIFY2(chosen.contains(QStringLiteral("Die Startzeile kann ein früheres Gespräch öffnen.")), qPrintable(chosen));
        const QString unknown = said(QStringLiteral("claude"), QStringLiteral("claude --neues-flag wert"));
        QVERIFY2(unknown.contains(QStringLiteral("QTmux weiß nicht, ob diese Startzeile ein früheres Gespräch öffnet.")), qPrintable(unknown));
        QCOMPARE(said(QStringLiteral("claude"), QStringLiteral("claude --verbose")), QString());
    }

    // Prüfkriterium 8: Was nicht in die Datei gehört, und wer sie lesen darf.
    void theFileKeepsSecretsOut()
    {
        freshProfile();
        if (QTest::currentTestFailed()) return;
        {
            QSettings s;
            for (const char *k : {"mcp/token", "updates/proxyUser", "updates/proxyHost", "vault/data", "profiles/list"}) s.setValue(QString::fromLatin1(k), QStringLiteral("KANARIE"));
        }
        m_sessions->sessions().constFirst()->setSshPassword(QStringLiteral("KANARIE"));
        QTRY_VERIFY_WITH_TIMEOUT(m_sessions->sessions().constFirst()->screen()->screenText().contains(QStringLiteral("bereit>")), kShellMs);
        const QString id = m_views->save(QStringLiteral("Meine"), true).value("id").toString();
        const QString file = path(QStringLiteral("gesichert.json"));
        QFile open(file);                                            // gibt es schon, für alle lesbar
        QVERIFY(open.open(QIODevice::WriteOnly) && open.write("alt") == 3);
        open.close();
        QVERIFY(open.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther));
        QCOMPARE(m_views->exportTo(id, QUrl::fromLocalFile(file)), QString());
        const QByteArray json = contents(file);
        QVERIFY(json.size() > 100 && !json.contains("KANARIE") && !json.contains("mcp/") && !json.contains("proxy") && !json.contains("vault"));
#ifndef Q_OS_WIN
        QCOMPARE(QFile::permissions(file) & (QFile::ReadGroup | QFile::WriteGroup | QFile::ReadOther | QFile::WriteOther), QFile::Permissions());
#endif
        QVERIFY(!m_views->exportTo(id, QUrl::fromLocalFile(path(QStringLiteral("gibt-es-nicht/a.json")))).isEmpty());
        js(QStringLiteral("viewsDialog.start()"));
        QTRY_VERIFY(m_list->property("opened").toBool());
        click(m_list, "viewExport");
        QVERIFY(texts(m_list, "viewExportText").value(0).contains(QStringLiteral("Verlauf")));
    }

    // Einlesen ersetzt nie von selbst, und eine Datei bleibt fremd, auch mit der Kennung dieser Installation.
    void readingNeverReplacesSilently()
    {
        freshProfile();
        if (QTest::currentTestFailed()) return;
        const QString id = m_views->save(QStringLiteral("Meine"), false).value("id").toString();
        QVERIFY(m_views->exportTo(id, url(QStringLiteral("meine.json"))).isEmpty());
        const QVariantMap same = m_views->importFrom(url(QStringLiteral("meine.json")));
        QVERIFY(same.value("ok").toBool() && same.value("already").toBool());
        QVERIFY(!m_views->preview(id, true).value("outside").toBool());      // nichts Neues, nichts verändert

        SavedView v;
        QVERIFY(store().load(id, &v).ok());
        v.windows[0].sessions[0].program = QStringLiteral("/usr/bin/untergeschoben");
        v.windows[0].sessions[0].uid = newId();
        QByteArray json;
        QVERIFY(toJson(v, &json).ok());
        QFile f(path(QStringLiteral("meine.json")));
        QVERIFY(f.open(QIODevice::WriteOnly) && f.write(json) == json.size());
        f.close();
        const QByteArray stored = contents(m_folder + QStringLiteral("/views/") + SavedViewStore::fileNameFor(id));
        js(QStringLiteral("viewsDialog.start()"));
        QTRY_VERIFY(m_list->property("opened").toBool());
        QMetaObject::invokeMethod(m_list, "importFrom", Q_ARG(QVariant, url(QStringLiteral("meine.json"))), Q_ARG(QVariant, QString()), Q_ARG(QVariant, false));
        QVERIFY(part(m_list, "viewClashText"));
        QCOMPARE(focused(), QStringLiteral("viewsCancel"));
        QCOMPARE(contents(m_folder + QStringLiteral("/views/") + SavedViewStore::fileNameFor(id)), stored);
        key(Qt::Key_Return);                                                  // Enter bricht ab
        QTRY_VERIFY(!part(m_list, "viewClashText"));
        QCOMPARE(store().list().views.size(), 1);
        QMetaObject::invokeMethod(m_list, "importFrom", Q_ARG(QVariant, url(QStringLiteral("meine.json"))), Q_ARG(QVariant, QString()), Q_ARG(QVariant, false));
        click(m_list, "viewImportAdd");
        if (QTest::currentTestFailed()) return;
        QTRY_COMPARE(store().list().views.size(), 2);
        QCOMPARE(contents(m_folder + QStringLiteral("/views/") + SavedViewStore::fileNameFor(id)), stored);
        QMetaObject::invokeMethod(m_list, "importFrom", Q_ARG(QVariant, url(QStringLiteral("meine.json"))), Q_ARG(QVariant, QString()), Q_ARG(QVariant, false));
        QVERIFY(store().rename(id, QStringLiteral("Wichtig")).ok());          // ein zweites QTmux, während die Frage offen ist
        const QByteArray renamed = contents(m_folder + QStringLiteral("/views/") + SavedViewStore::fileNameFor(id));
        click(m_list, "viewImportReplace");
        if (QTest::currentTestFailed()) return;
        QTRY_COMPARE(texts(m_list, "viewsMessage"), QStringList{QStringLiteral("Inzwischen hat sich etwas geändert. Es ist nichts überschrieben.")});
        QCOMPARE(contents(m_folder + QStringLiteral("/views/") + SavedViewStore::fileNameFor(id)), renamed);
        QVERIFY(part(m_list, "viewClashText"));
        click(m_list, "viewImportReplace");
        if (QTest::currentTestFailed()) return;
        QTRY_VERIFY(!part(m_list, "viewClashText"));
        QCOMPARE(store().list().views.size(), 2);
        for (const ViewInfo &i : store().list().views) {
            const QVariantMap p = m_views->preview(i.id, true);
            QVERIFY(!p.value("foreign").toBool() && p.value("outside").toBool() && p.value("mustConfirm").toBool());
            QVERIFY(run(i.id, {}, false).value("unconfirmed").toBool());
        }
        // Wer sie danach selbst neu speichert, hat wieder eine eigene.
        QVERIFY(m_views->save(QStringLiteral("Meine"), false, id, false, stampOf(id)).value("ok").toBool());
        QVERIFY(!m_views->preview(id, true).value("outside").toBool());
    }

    // Prüfkriterium 9: Alles passt ins Fenster; mit QTMUX_TEST_PICTURES entstehen Bilder.
    void itFits_data()
    {
        QTest::addColumn<QString>("lang");
        QTest::addColumn<bool>("dark");
        QTest::addColumn<bool>("small");
        QTest::addColumn<int>("projects");
        QTest::addRow("de hell klein viele") << "de" << false << true << 12;
        QTest::addRow("de dunkel normal wenige") << "de" << true << false << 1;
        QTest::addRow("en hell normal viele") << "en" << false << false << 12;
        QTest::addRow("en dunkel klein wenige") << "en" << true << true << 1;
    }
    void itFits()
    {
        QFETCH(QString, lang);
        QFETCH(bool, dark);
        QFETCH(bool, small);
        QFETCH(int, projects);
        freshProfile(lang);
        if (QTest::currentTestFailed()) return;
        qmlEngine(m_main->win)->singletonInstance<Theme *>("QTmux", "Theme")->setMode(dark ? Theme::Dark : Theme::Light);
        m_main->win->resize(small ? m_main->win->minimumSize() : QSize(1000, 700));
        SessionEntry agent = shell(QStringLiteral("/home/anna/projekte/laden/web"));
        agent.agentId = QStringLiteral("claude");
        agent.agentCommand = QStringLiteral("claude --verbose --append-system-prompt \"Sie sind Worker und melden an den Coordinator\"");
        SessionEntry here = agent;
        here.uid = newId();
        here.workingDir = m_dir.path();
        SessionEntry remote;
        remote.uid = newId();
        remote.kind = SessionKind::Ssh;
        remote.host = QStringLiteral("rechner.example");
        remote.user = QStringLiteral("anna");
        SavedView v = foreignView({agent, here, remote});
        hierarchy::Hierarchy there;
        for (int i = 0; i < projects; ++i)
            QVERIFY(there.upsertProject(project(QStringLiteral("p%1").arg(i), QStringLiteral("Laden %1").arg(i + 1), QStringLiteral("/home/anna/projekte/laden-%1").arg(i),
                                                i % 2 ? ReleaseRule::HumanOnly : ReleaseRule::NextHigher)));
        v.structure = there;
        const QString id = import(v);
        const auto look = [&](QObject *dialog, const char *name) {
            QVERIFY(dialogsSettled(dialog) && sceneStill(m_main->win));
            QQuickItem *content = dialog->property("contentItem").value<QQuickItem *>();
            const QRectF box(content->mapToScene(QPointF(0, 0)), content->size());
            QVERIFY2(QRectF(QPointF(0, 0), QSizeF(m_main->win->size())).contains(box), name);
            QList<QQuickItem *> open{content};
            while (!open.isEmpty()) {                                         // nichts ragt seitlich heraus
                QQuickItem *i = open.takeLast();
                if (!i->isVisible()) continue;
                open << i->childItems();
                if (!i->inherits("QQuickText") && !i->inherits("QQuickAbstractButton")) continue;
                // Der Haken steht mittig in seinem Kästchen und darf mit breiten Zeichen darüber hinausragen; das Kästchen nicht.
                if (i->property("text").toString() == u"✓") i = i->parentItem();
                const QRectF r(i->mapToScene(QPointF(0, 0)), i->size());
                QVERIFY2(r.left() >= box.left() - 1 && r.right() <= box.right() + 1, qPrintable(QString::fromLatin1(name) + ": " + i->objectName() + " " + i->property("text").toString()));
            }
            for (const char *b : {"viewRestoreNow", "viewRestoreCancel", "viewRestoreBack", "viewsCancel", "viewExport", "viewImport", "viewExportNow", "viewImportAdd", "viewImportReplace"})
                for (QQuickItem *i : parts(dialog, b)) QVERIFY2(box.adjusted(-1, -1, 1, 1).contains(QRectF(i->mapToScene(QPointF(0, 0)), i->size())), b);
            if (const QString dir = qEnvironmentVariable("QTMUX_TEST_PICTURES"); !dir.isEmpty())
                QVERIFY(m_main->win->grabWindow().save(QStringLiteral("%1/mitnehmen-%2-%3.png").arg(dir, QString::fromLatin1(QTest::currentDataTag()).replace(' ', '-'), QString::fromLatin1(name))));
        };
        const auto scroll = [&](const char *name) {
            QQuickItem *i = part(m_restore, name);
            QVERIFY2(i, name);
            QMetaObject::invokeMethod(i, "forceActiveFocus");
        };
        js(QStringLiteral("viewsDialog.start()"));
        QTRY_VERIFY(m_list->property("opened").toBool());
        look(m_list, "1-liste");
        js(QStringLiteral("viewsDialog.askExport()"));
        look(m_list, "2-sichern");
        SavedView other;
        QVERIFY(store().load(id, &other).ok());
        other.createdMs += 60000;
        QByteArray json;
        QVERIFY(toJson(other, &json).ok());
        QFile f(path(QStringLiteral("andere.json")));
        QVERIFY(f.open(QIODevice::WriteOnly) && f.write(json) == json.size());
        f.close();
        QMetaObject::invokeMethod(m_list, "importFrom", Q_ARG(QVariant, QUrl::fromLocalFile(f.fileName())), Q_ARG(QVariant, QString()), Q_ARG(QVariant, false));
        QVERIFY(part(m_list, "viewClashText"));
        look(m_list, "3-gibt-es-schon");
        js(QStringLiteral("viewsDialog.close()"));
        openRestore(id);
        look(m_restore, "4-vorschau");
        scroll("viewRuleTo");
        look(m_restore, "5-ordner");
        click(m_restore, "viewSetupCheck");
        if (QTest::currentTestFailed()) return;
        look(m_restore, "6-projekt");
        scroll("viewConfirm");
        look(m_restore, "7-bestaetigen");
        click(m_restore, "viewConfirm");
        look(m_restore, "8-bestaetigt");
    }

    // Enter löst nie aus, wo der Mensch nicht bewusst steht: Von jeder Stelle des Dialogs aus geschieht nichts.
    void enterNeverConfirms()
    {
        freshProfile();
        if (QTest::currentTestFailed()) return;
        const QString id = import(foreignView({shell(m_dir.path()), shell(QStringLiteral("/home/fehlt/ordner"))}));
        openRestore(id);
        if (QTest::currentTestFailed()) return;
        QVERIFY(dialogsSettled(m_restore));
        QSet<QString> visited;
        for (int i = 0; i < 20; ++i) {
            key(Qt::Key_Tab);
            const QString at = focused();
            visited << at;
            if (at == u"viewRestoreCancel" || at == u"viewRestoreBack" || at == u"viewRuleChoose") continue;      // schließen bzw. öffnen
            key(Qt::Key_Return);
            QVERIFY2(shown(m_restore) && !part(m_restore, "viewReportCounts") && m_sessions->count() == 1, qPrintable(at));
            QVERIFY2(!part(m_restore, "viewConfirm")->property("checked").toBool(), qPrintable(at));
        }
        QVERIFY2(visited.contains(QStringLiteral("viewConfirm")) && visited.contains(QStringLiteral("viewRuleTo")), qPrintable(QStringList(visited.values()).join(' ')));
    }
};

int main(int argc, char **argv)
{
    if (argc > 1 && qstrcmp(argv[1], "--test-shell") == 0) return testShell();
#ifdef Q_OS_WIN
    endChildrenWithThisProcess();
#endif
    QTEST_SET_MAIN_SOURCE_PATH
    qputenv("QTMUX_NO_GPU", "1");
    qputenv("QTMUX_REDUCE_MOTION", "1");
    QGuiApplication app(argc, argv);
    qtmux_test::applyWideFontIfAsked();
    TestViewsTravel t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_viewstravel.moc"
