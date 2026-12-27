// Gespeicherte Sichten am ganzen Programm (QTMUX-210): das echte Main.qml, die echten Dialoge, Sitzungen mit der Test-Shell.
// Agenten sind nur vorgemerkte Startzeilen: Die Test-Shell nimmt sie an und führt nichts davon aus.
#include "ColorScheme.h"
#include "DialogSettled.h"
#include "InstallationId.h"
#include "SavedViews.h"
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

namespace {
void itemsNamed(QQuickItem *root, const QString &name, QList<QQuickItem *> *out)
{
    if (!root) return;
    if (root->objectName() == name && root->isVisible()) *out << root;
    for (QQuickItem *c : root->childItems()) itemsNamed(c, name, out);
}
constexpr int kShellMs = 15000;   // eine Shell auf einem ausgelasteten Rechner; dreimal so lange (QTRY) bleibt unter der Frist je Testfunktion
const QString kRef = QStringLiteral("11111111-2222-4333-8444-555555555555");
}  // namespace

class TestViewsMain : public QObject {
    Q_OBJECT
    UnseenMain m_main;
    QTemporaryDir m_dir;
    SessionModel *m_sessions = nullptr;
    WindowModel *m_windows = nullptr;
    SavedViews *m_views = nullptr;
    QObject *m_save = nullptr, *m_list = nullptr, *m_restore = nullptr;

    QString folder() const { return m_dir.path() + QStringLiteral("/v"); }
    SavedViewStore store() const { return SavedViewStore(folder() + QStringLiteral("/views")); }
    QVariant js(const QString &code) const
    {
        QQmlExpression e(qmlContext(m_main.win), m_main.win, code);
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
    QStringList texts(QObject *dialog, const char *name, const char *property = "text") const
    {
        QStringList out;
        for (QQuickItem *i : parts(dialog, name)) out << i->property(property).toString();
        return out;
    }
    void click(QObject *dialog, const char *name, int which = 0)
    {
        QVERIFY(dialogsSettled(dialog) && sceneStill(m_main.win));
        QQuickItem *i = parts(dialog, name).value(which);
        QVERIFY2(i && i->isEnabled(), name);
        QMetaObject::invokeMethod(i, "forceActiveFocus");
        QVERIFY(sceneStill(m_main.win));                       // eine Liste rollt den Knopf erst herein
        QTest::mouseClick(m_main.win, Qt::LeftButton, {}, i->mapToScene(QPointF(8, i->height() / 2)).toPoint());
    }
    void key(Qt::Key k, Qt::KeyboardModifiers m = {}) { QTest::keyClick(m_main.win, k, m); }
    QString focused() const { return m_main.win->activeFocusItem() ? m_main.win->activeFocusItem()->objectName() : QString(); }
    Session *byUid(const QString &uid) const
    {
        for (Session *s : m_sessions->sessions())
            if (s->uid() == uid) return s;
        return nullptr;
    }
    qtmux::Window *window(int row) const { return qobject_cast<qtmux::Window *>(m_windows->windowAt(row)); }
    void start(const QString &lang = QStringLiteral("de"))
    {
        m_main.stop();
        QDir(folder()).removeRecursively();
        QVERIFY(QDir().mkpath(folder()));
        SavedViews::setFolderForTest(folder());
        {
            QSettings s;
            const QVariant shell = s.value(QStringLiteral("window/defaultShellProgram"));
            s.clear();
            s.setValue(QStringLiteral("window/defaultShellProgram"), shell);
            s.setValue(QStringLiteral("window/restoreSessionMode"), 0);
            s.setValue(QStringLiteral("window/confirmQuit"), false);
            s.setValue(QStringLiteral("window/confirmClose"), 2);
        }
        HotkeyRegistry::instance()->reload();
        ColorSchemeRegistry::instance()->reload();
        HierarchyStore *hs = HierarchyStore::instance();
        const auto was = hs->hierarchy();
        for (const auto &m : was.memberships()) hs->clearMembership(m.sessionUid);
        m_main.start(lang);
        if (QTest::currentTestFailed()) return;
        m_sessions = m_main.win->findChild<SessionModel *>();
        m_windows = m_main.win->findChild<WindowModel *>();
        m_views = m_main.win->findChild<SavedViews *>();
        m_save = m_main.named("viewSaveDialog");
        m_list = m_main.named("viewsDialog");
        m_restore = m_main.named("viewRestoreDialog");
        QVERIFY(m_sessions && m_windows && m_views && m_save && m_list && m_restore);
        m_main.win->resize(1000, 700);
        m_main.win->show();
        QVERIFY(QTest::qWaitForWindowExposed(m_main.win));
        QTRY_VERIFY(m_sessions->count() == 1 && m_windows->count() == 1);
    }
    /// Ein zweites Fenster mit zwei Bereichen in Verzeichnissen, mit Namen und Gruppe; liefert die Kennungen der Bereiche.
    QStringList workWindow()
    {
        js(QStringLiteral("newSession(true)"));
        js(QStringLiteral("splitPane(Qt.Horizontal, true)"));
        if (!QTest::qWaitFor([&] { return m_windows->count() == 2 && m_sessions->count() == 3; })) return {};
        window(1)->setName(QStringLiteral("Web <b>ü</b> %1"));
        window(1)->setGroup(QStringLiteral("Kunde"));
        QStringList uids;
        for (int sid : window(1)->sessionIds()) uids << m_sessions->sessionById(sid)->uid();
        return uids;
    }
    QString save(const QString &name, bool history = false)
    {
        const QVariantMap r = m_views->save(name, history);
        if (!r.value("ok").toBool()) qWarning() << r;
        return r.value("id").toString();
    }
    /// Die Shell ist bereit, und auch danach kommt keine Startzeile (der Schirm bricht sie um, darum ohne Zwischenraum).
    static bool noAgentStarts(Session *s)
    {
        const auto text = [s] { return s->screen()->screenText().simplified().remove(u' '); };
        if (!QTest::qWaitFor([&] { return text().contains(QStringLiteral("bereit>")); }, kShellMs)) return false;
        return !QTest::qWaitFor([&] { return text().contains(QStringLiteral("claude")); }, 1500);
    }
    /// Führt eine Vorschau sofort aus, ohne Dialog.
    QVariantMap run(const QString &id, bool look = false, const QStringList &protection = {}, bool agents = true)
    {
        return m_views->restore(id, m_views->preview(id, agents).value("stamp").toString(), agents, look, protection);
    }
    void closeWork() { js(QStringLiteral("closeWindowRow(1)")); QTRY_VERIFY(m_windows->count() == 1 && m_sessions->count() == 1); }
    static QJsonObject tree(const qtmux::Window *w) { return QJsonDocument::fromJson(w->layoutJson().toUtf8()).object(); }

private slots:
    void initTestCase()
    {
        m_main.prepare(QStringLiteral("test-viewsmain"));
        if (QTest::currentTestFailed()) return;
        hierarchy::Project p;
        p.id = QStringLiteral("p-1");
        p.name = QStringLiteral("Laden");
        p.dirs = {hierarchy::ProjectDir{m_dir.path(), {}}};
        QString why;
        QVERIFY2(HierarchyStore::instance()->upsertProject(p, &why), qPrintable(why));
    }
    void cleanup() { m_main.stop(); }

    // Der ganze Weg des Menschen, nur mit der Tastatur: speichern, Fenster schließen, wiederherstellen.
    void theWholeWay()
    {
        start();
        if (QTest::currentTestFailed()) return;
        const QStringList uids = workWindow();
        QCOMPARE(uids.size(), 2);
        const QString d1 = m_dir.path() + QStringLiteral("/eins");
        QVERIFY(QDir().mkpath(d1));
        Session *first = byUid(uids.at(0));
        const int firstRow = m_sessions->rowForId(first->id());
        first->write("cd " + d1.toLocal8Bit() + "\r");
        const auto dirNow = [&](Session *s) { return QFileInfo(m_sessions->sessionConfig(m_sessions->rowForId(s->id())).value("workingDir").toString()).canonicalFilePath(); };
#ifndef Q_OS_WIN
        QTRY_COMPARE_WITH_TIMEOUT(dirNow(first), QFileInfo(d1).canonicalFilePath(), kShellMs);
#endif
        m_sessions->seedAgentConfig(firstRow, QStringLiteral("claude"), QStringLiteral("claude --verbose"), kRef);
        m_sessions->setRestoredAgentModel(firstRow, QStringLiteral("claude-opus-5-6"));
        m_main.win->setProperty("resumeAgentMode", 1);     // „das jüngste“ gilt nur für den Neustart: Die Sicht nimmt genau dieses Gespräch
        QVERIFY(HierarchyStore::instance()->setMembership({uids.at(1), {hierarchy::NodeKind::Project, QStringLiteral("p-1")}, hierarchy::Role::Tester, {}}));
        const QJsonObject before = tree(window(1));
        const int stays = window(0)->sessionIds().constFirst(), highest = m_sessions->sessions().constLast()->id(), highestWindow = window(1)->id();
        const qint64 staysPid = m_sessions->sessionById(stays)->property("processId").toLongLong();

        js(QStringLiteral("actSaveView.trigger()"));
        QTRY_VERIFY(m_save->property("opened").toBool());
        QCOMPARE(focused(), QStringLiteral("viewName"));
        for (const char c : {'A', 'b', 'e', 'n', 'd'}) QTest::keyClick(m_main.win, c);
        key(Qt::Key_Return);
        QTRY_VERIFY(!shown(m_save));
        QCOMPARE(store().list().views.size(), 1);
        QCOMPARE(store().list().views.constFirst().name, QStringLiteral("Abend"));

        closeWork();
        if (QTest::currentTestFailed()) return;
        HierarchyStore::instance()->clearMembership(uids.at(1));

        js(QStringLiteral("actViews.trigger()"));
        QTRY_VERIFY(m_list->property("opened").toBool());
        QVERIFY(part(m_list, "viewsList")->hasActiveFocus());
        QVERIFY(dialogsSettled(m_list));
        key(Qt::Key_Return);
        QTRY_VERIFY(m_restore->property("opened").toBool());
        QCOMPARE(texts(m_restore, "viewRestoreCounts"), QStringList{QStringLiteral("läuft noch: 1 · wird angelegt: 2 · nicht möglich: 0")});
        QCOMPARE(focused(), QStringLiteral("viewRestoreCancel"));    // Enter allein stellt nichts her
        QVERIFY(dialogsSettled(m_restore));
        for (int i = 0; i < 12 && focused() != u"viewRestoreNow"; ++i) key(Qt::Key_Tab);
        QCOMPARE(focused(), QStringLiteral("viewRestoreNow"));
        key(Qt::Key_Return);
        QTRY_VERIFY(!parts(m_restore, "viewReportCounts").isEmpty());
        QVERIFY2(texts(m_restore, "viewReportCounts").constFirst().startsWith(QStringLiteral("Angelegt: 2 Sitzungen. 1 Sitzung lief schon.")),
                 qPrintable(texts(m_restore, "viewReportCounts").join('|')));
        QVERIFY(texts(m_restore, "viewReportFailed", "what").isEmpty());
        key(Qt::Key_Escape);
        QTRY_VERIFY(!shown(m_restore));

        QCOMPARE(m_windows->count(), 2);
        QCOMPARE(m_sessions->count(), 3);
        QVERIFY(m_sessions->sessionById(stays) && window(0)->sessionIds() == QList<int>{stays});
        QCOMPARE(m_sessions->sessionById(stays)->property("processId").toLongLong(), staysPid);
        const qtmux::Window *w = window(1);
        QCOMPARE(w->name(), QStringLiteral("Web <b>ü</b> %1"));
        QCOMPARE(w->group(), QStringLiteral("Kunde"));
        QVERIFY(w->id() > highestWindow);
        const QJsonObject after = tree(w);
        QCOMPARE(after.value("orientation"), before.value("orientation"));
        QCOMPARE(after.value("children").toArray().size(), 2);
        QStringList back;
        for (int sid : w->sessionIds()) {
            QVERIFY(sid > highest);
            QCOMPARE(m_sessions->sessionById(sid)->windowId(), w->id());
            back << m_sessions->sessionById(sid)->uid();
        }
        QCOMPARE(back, uids);
        Session *one = byUid(uids.at(0));
#ifndef Q_OS_WIN
        QTRY_COMPARE_WITH_TIMEOUT(dirNow(one), QFileInfo(d1).canonicalFilePath(), kShellMs);
#endif
        QTRY_VERIFY2_WITH_TIMEOUT(one->screen()->screenText().simplified().remove(' ').contains(QStringLiteral("--resume") + kRef), qPrintable(one->screen()->screenText()), kShellMs);
        QCOMPARE(one->agentModel(), QStringLiteral("claude-opus-5-6"));
        const auto m = HierarchyStore::instance()->hierarchy().membershipOf(uids.at(1));
        QVERIFY(m && m->role == hierarchy::Role::Tester && m->node.id == u"p-1");
        // Das wiederhergestellte Fenster ist vorn und bedienbar: teilen nimmt freie Nummern.
        QCOMPARE(js(QStringLiteral("activeWindowId")).toInt(), w->id());
        js(QStringLiteral("splitPane(Qt.Vertical, true)"));
        QTRY_COMPARE(window(1)->paneIds().size(), 3);
        const QList<int> panes = window(1)->paneIds() + window(0)->paneIds();
        QCOMPARE(QSet<int>(panes.begin(), panes.end()).size(), panes.size());
    }

    // Zweimal hintereinander: Beim zweiten Mal läuft alles, und nichts entsteht doppelt.
    void twiceAddsNothing()
    {
        start();
        if (QTest::currentTestFailed()) return;
        workWindow();
        const QString id = save(QStringLiteral("A"));
        closeWork();
        QCOMPARE(run(id).value("sessions").toInt(), 2);
        const QVariantMap p = m_views->preview(id, true);
        QCOMPARE(p.value("create").toInt(), 0);
        QCOMPARE(p.value("running").toInt(), 3);
        QCOMPARE(run(id).value("sessions").toInt(), 0);
        QCOMPARE(m_sessions->count(), 3);
        QCOMPARE(m_windows->count(), 2);
    }

    // Zwei Fenster kommen zurück, nur eines wird gezeigt: Ein danach geteiltes Fenster nimmt keine Nummer des anderen.
    void paneNumbersStayUnique()
    {
        start();
        if (QTest::currentTestFailed()) return;
        workWindow();
        js(QStringLiteral("newSession(true)"));
        js(QStringLiteral("splitPane(Qt.Horizontal, true)"));
        js(QStringLiteral("openSessionById(%1)").arg(window(1)->sessionIds().constFirst()));
        QTRY_COMPARE(m_windows->activeRow(), 1);
        const QString id = save(QStringLiteral("A"));
        js(QStringLiteral("closeWindowRow(2)"));
        closeWork();
        QVERIFY(!QTest::currentTestFailed());
        js(QStringLiteral("viewRestoreDialog.openFor('%1')").arg(id));
        QTRY_VERIFY(m_restore->property("opened").toBool());
        click(m_restore, "viewRestoreNow");
        QTRY_COMPARE(m_windows->count(), 3);
        js(QStringLiteral("splitPane(Qt.Vertical, true)"));
        QTRY_COMPARE(m_sessions->count(), 6);
        QList<int> panes;
        for (int i = 0; i < 3; ++i) panes += window(i)->paneIds();
        QCOMPARE(panes.size(), 6);
        QCOMPARE(QSet<int>(panes.begin(), panes.end()).size(), 6);
    }

    // Eine Sitzung läuft noch in ihrem Fenster: Das Fenster bleibt, wie es ist, die fehlende bekommt ein eigenes.
    void aRunningWindowIsNotRebuilt()
    {
        start();
        if (QTest::currentTestFailed()) return;
        const QStringList uids = workWindow();
        const QString id = save(QStringLiteral("A"));
        js(QStringLiteral("closePane()"));
        QTRY_COMPARE(m_sessions->count(), 2);
        const QString was = window(1)->layoutJson();
        const QList<int> ids = window(1)->sessionIds();
        QCOMPARE(run(id).value("sessions").toInt(), 1);
        QCOMPARE(m_windows->count(), 3);
        int same = -1;
        for (int i = 0; i < 3; ++i)
            if (window(i)->sessionIds() == ids) same = i;
        QVERIFY(same >= 0);
        QCOMPARE(QJsonDocument::fromJson(window(same)->layoutJson().toUtf8()).object().value("sessionId"), QJsonDocument::fromJson(was.toUtf8()).object().value("sessionId"));
        QVERIFY(byUid(uids.at(0)) && byUid(uids.at(1)));
    }

    // Das Gespräch läuft schon in einer anderen Sitzung: Der Agent startet nicht ein zweites Mal. Die Rolle ist vergeben: ohne Rolle.
    void aRunningConversationAndATakenRole()
    {
        start();
        if (QTest::currentTestFailed()) return;
        const QStringList uids = workWindow();
        HierarchyStore *hs = HierarchyStore::instance();
        const hierarchy::NodeRef node{hierarchy::NodeKind::Project, QStringLiteral("p-1")};
        m_sessions->seedAgentConfig(m_sessions->rowForId(byUid(uids.at(0))->id()), QStringLiteral("claude"), QStringLiteral("claude"), kRef);
        QVERIFY(hs->setMembership({uids.at(0), node, hierarchy::Role::Coordinator, {}}));
        const QString id = save(QStringLiteral("A"));
        closeWork();
        hs->clearMembership(uids.at(0));
        Session *other = m_sessions->sessions().constFirst();
        const int row = m_sessions->rowForId(other->id());
        m_sessions->markRestoredAgent(row, QStringLiteral("claude"), QStringLiteral("claude"), kRef, true);
        QCOMPARE(other->agentSessionRef(), kRef);
        QVERIFY(hs->setMembership({other->uid(), node, hierarchy::Role::Coordinator, {}}));

        const QVariantMap r = run(id);
        QCOMPARE(r.value("sessions").toInt(), 2);
        QStringList said;
        for (const QVariant &n : r.value("notes").toList()) said << n.toMap().value("text").toString();
        const QString number = QStringLiteral("(Sitzung #%1)").arg(other->id());
        QVERIFY2(said.filter(QStringLiteral("Gespräch läuft schon ") + number).size() == 1, qPrintable(said.join('|')));
        QVERIFY2(said.filter(QStringLiteral("schon vergeben ") + number).size() == 1, qPrintable(said.join('|')));
        QVERIFY(!hs->hierarchy().membershipOf(uids.at(0)));
        QCOMPARE(byUid(uids.at(0))->agentSessionRef(), QString());
        QVERIFY(noAgentStarts(byUid(uids.at(0))));
    }

    // Zwischen Vorschau und Klick ändert sich etwas: Nichts geschieht, die neue Vorschau steht da.
    void aChangeInBetweenShowsAnew_data()
    {
        QTest::addColumn<QString>("what");
        for (const char *w : {"session-ends", "session-starts", "file-gone", "file-replaced", "setting"}) QTest::newRow(w) << w;
    }
    void aChangeInBetweenShowsAnew()
    {
        QFETCH(QString, what);
        start();
        if (QTest::currentTestFailed()) return;
        workWindow();
        const QString id = save(QStringLiteral("A"));
        if (what != u"session-ends") closeWork();
        js(QStringLiteral("viewRestoreDialog.openFor('%1')").arg(id));
        QTRY_VERIFY(m_restore->property("opened").toBool());
        const QString before = texts(m_restore, "viewRestoreCounts").value(0);
        if (what == u"session-ends") {
            closeWork();
        } else if (what == u"session-starts") {
            QCOMPARE(run(id).value("sessions").toInt(), 2);
        } else if (what == u"file-gone") {
            QVERIFY(QFile::remove(folder() + QStringLiteral("/views/") + SavedViewStore::fileNameFor(id)));
        } else if (what == u"file-replaced") {
            SavedView v;
            QVERIFY(store().load(id, &v).ok());
            v.windows.removeLast();
            v.activeWindow = 0;
            v.createdMs += 1000;
            QVERIFY(store().save(v).ok());
        } else {
            m_main.win->setProperty("terminalFontSize", 21);
        }
        const int sessions = m_sessions->count(), windows = m_windows->count();
        // Der Knopf kann gesperrt sein (nichts anzulegen); der Weg dahinter muss es trotzdem sehen.
        QVERIFY(dialogsSettled(m_restore));
        m_restore->setProperty("allowed", QStringList{QStringLiteral("x")});
        QMetaObject::invokeMethod(m_restore, "run");
        QCOMPARE(m_sessions->count(), sessions);
        QCOMPARE(m_windows->count(), windows);
        QVERIFY(parts(m_restore, "viewReportCounts").isEmpty());
        QVERIFY(!texts(m_restore, "viewRestoreMessage").value(0).isEmpty());
        if (what == u"file-gone") QVERIFY(!part(m_restore, "viewRestoreNow"));
        else if (what != u"setting") QVERIFY(texts(m_restore, "viewRestoreCounts").value(0) != before);
        QCOMPARE(focused(), QStringLiteral("viewRestoreCancel"));
    }

    // Eine Sicht von anderswo: in der Liste, mit Grund, und ohne Bestätigung wirkt nichts daraus. Der ganze Weg: test_viewstravel.
    void aForeignViewWaitsForAConfirmation()
    {
        start();
        if (QTest::currentTestFailed()) return;
        workWindow();
        const QString id = save(QStringLiteral("Von drüben"));
        closeWork();
        SavedView v;
        QVERIFY(store().load(id, &v).ok());
        v.installation = newId();
        v.windows[1].sessions[0].workingDir = QStringLiteral("//server.invalid/freigabe");
        v.settings.insert(QStringLiteral("window/terminalFontSize"), 30);
        v.settings.insert(QStringLiteral("window/pasteWarnMultiline"), false);
        QVERIFY(store().save(v).ok());
        js(QStringLiteral("actViews.trigger()"));
        QTRY_VERIFY(m_list->property("opened").toBool());
        QVERIFY2(texts(m_list, "viewRowMeta").value(0).contains(QStringLiteral("anderen Installation")), qPrintable(texts(m_list, "viewRowMeta").join('|')));
        QVERIFY(dialogsSettled(m_list));
        js(QStringLiteral("viewsDialog.close()"));
        QSettings().sync();
        const auto all = [] { QVariantMap m; QSettings s; for (const QString &k : s.allKeys()) m.insert(k, s.value(k)); return m; };
        const QVariantMap before = all();
        const QVariantMap p = m_views->preview(id, true);
        QVERIFY(p.value("ok").toBool() && p.value("foreign").toBool() && p.value("mustConfirm").toBool());
        const QVariantMap r = m_views->restore(id, p.value("stamp").toString(), true, true, {QStringLiteral("window/pasteWarnMultiline")});
        QVERIFY(r.value("unconfirmed").toBool() && !r.contains("done"));
        QCOMPARE(m_sessions->count(), 1);
        QCOMPARE(m_windows->count(), 1);
        QCOMPARE(all(), before);
    }

    // Einstellungen: Aussehen mit dem Häkchen, Schutz nur einzeln; alles andere steht weder in der Datei noch ändert es sich.
    void settingsAndProtection()
    {
        start();
        if (QTest::currentTestFailed()) return;
        const QStringList never{QStringLiteral("mcp/token"), QStringLiteral("mcp/port"), QStringLiteral("mcp/bindAddress"), QStringLiteral("rights/geheim"),
                                QStringLiteral("updates/proxyUser"), QStringLiteral("updates/proxyHost"), QStringLiteral("profiles/list"),
                                QStringLiteral("window/defaultShellProgram")};
        QVariantMap kept;
        {
            QSettings s;
            for (const QString &k : never) {
                if (k != u"window/defaultShellProgram") s.setValue(k, QStringLiteral("KANARIE-") + k.section(u'/', 1));
                kept.insert(k, s.value(k));
            }
        }
        // „Agenten wiederherstellen“ gehört dem laufenden Fenster: Ein Wert nur in der Datei würde bei der nächsten Änderung
        // irgendeiner Einstellung überschrieben, auch ohne Sicht. Darum ein echter Wert, eingeschaltet wie vom Menschen.
        m_main.win->setProperty("restoreAgents", true);
        m_sessions->sessions().constFirst()->setSshPassword(QStringLiteral("KANARIE-passwort"));
        const QString id = save(QStringLiteral("A"));             // Schrift 13, Warnen an, Nachfragen: nie
        QFile f(folder() + QStringLiteral("/views/") + SavedViewStore::fileNameFor(id));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray json = f.readAll();
        QVERIFY(json.contains("terminalFontSize") && !json.contains("KANARIE") && !json.contains("mcp/") && !json.contains("proxy")
                && !json.contains("restoreAgents"));
#ifndef Q_OS_WIN
        QCOMPARE(f.permissions() & (QFile::ReadGroup | QFile::WriteGroup | QFile::ReadOther | QFile::WriteOther), QFile::Permissions());
#endif
        QObject *win = m_main.win;
        win->setProperty("terminalFontSize", 20);
        win->setProperty("pasteWarnMultiline", false);
        win->setProperty("confirmClose", 0);
        win->setProperty("statusBarVisible", false);
        js(QStringLiteral("viewRestoreDialog.openFor('%1')").arg(id));
        QTRY_VERIFY(m_restore->property("opened").toBool());
        const QStringList guard = texts(m_restore, "viewProtection");
        QCOMPARE(guard.size(), 2);
        QVERIFY2(guard.at(0).contains(QStringLiteral("immer → nie (weniger Schutz)")), qPrintable(guard.join('|')));
        QCOMPARE(guard.at(1), QStringLiteral("Vor mehrzeiligem Einfügen warnen: aus → an"));
        for (QQuickItem *i : parts(m_restore, "viewProtection")) QVERIFY(!i->property("checked").toBool());
        QVERIFY(texts(m_restore, "viewLookRow").contains(QStringLiteral("Schriftgröße: 20 → 13")));
        QVERIFY(texts(m_restore, "viewLookRow").contains(QStringLiteral("Statusleiste: aus → an")));
        click(m_restore, "viewProtection", 1);
        if (QTest::currentTestFailed()) return;
        click(m_restore, "viewRestoreNow");
        if (QTest::currentTestFailed()) return;
        QTRY_VERIFY(!parts(m_restore, "viewReportCounts").isEmpty());
        QCOMPARE(win->property("terminalFontSize").toInt(), 13);
        QCOMPARE(win->property("statusBarVisible").toBool(), true);
        QCOMPARE(win->property("pasteWarnMultiline").toBool(), true);    // gewählt
        QCOMPARE(win->property("confirmClose").toInt(), 0);              // nicht gewählt
        win->setProperty("terminalFontSize", 20);
        run(id);                                                         // ohne das Häkchen bleibt auch das Aussehen
        QCOMPARE(win->property("terminalFontSize").toInt(), 20);
        // Erst wenn die Schriftgröße gespeichert ist, ist es auch alles andere, was sich seither änderte.
        QTRY_COMPARE_WITH_TIMEOUT(QSettings().value(QStringLiteral("window/terminalFontSize")).toInt(), 20, 15000);
        QCOMPARE(win->property("restoreAgents").toBool(), true);
        QCOMPARE(QSettings().value(QStringLiteral("window/restoreAgents")).toBool(), true);
        QSettings s;
        for (auto it = kept.cbegin(); it != kept.cend(); ++it) QCOMPARE(s.value(it.key()), it.value());
    }

    // Eigene Farbschemata und Tastenkürzel, die seit dem Speichern dazukamen, überstehen das Wiederherstellen.
    void whatCameLaterStays()
    {
        const auto line = [](const QString &name, const QString &fg) { return name + '|' + fg + QStringLiteral("|101010|abcdef|1|0,1,2,3,4,5,6,7,8,9,a,b,c,d,e,f"); };
        ColorSchemeRegistry *colors = ColorSchemeRegistry::instance();
        const auto have = [&](const QStringList &lines) {
            QSettings().setValue(QStringLiteral("colorSchemes/imported"), lines);
            colors->reload();
        };
        start();
        if (QTest::currentTestFailed()) return;
        const auto clean = qScopeGuard([&] { have({}); colors->setDarkScheme(QStringLiteral("QTmux Dunkel")); HotkeyRegistry::instance()->resetAll(); });
        have({line("A", "aa0000")});
        colors->setDarkScheme(QStringLiteral("A"));
        HotkeyRegistry::instance()->setBinding(QStringLiteral("actVault"), QStringLiteral("Ctrl+J"));
        const QString id = save(QStringLiteral("S"));

        have({line("A", "aa0000"), line("B", "bb0000")});               // B kam dazu, das ist kein Unterschied; die Schriftgröße schon
        m_main.win->setProperty("terminalFontSize", 20);
        js(QStringLiteral("viewRestoreDialog.openFor('%1')").arg(id));
        QTRY_VERIFY(m_restore->property("opened").toBool());
        QVERIFY2(!texts(m_restore, "viewLookRow").join('|').contains(QStringLiteral("Farbschema")), qPrintable(texts(m_restore, "viewLookRow").join('|')));
        click(m_restore, "viewRestoreNow");
        if (QTest::currentTestFailed()) return;
        QTRY_VERIFY(!parts(m_restore, "viewReportCounts").isEmpty());
        js(QStringLiteral("viewRestoreDialog.close()"));
        QVERIFY(colors->names().contains(QStringLiteral("A")) && colors->names().contains(QStringLiteral("B")));

        have({line("A", "00aa00"), line("B", "bb0000")});               // A heißt gleich und sieht anders aus
        HotkeyRegistry::instance()->reset(QStringLiteral("actVault"));
        HotkeyRegistry::instance()->setBinding(QStringLiteral("actAbout"), QStringLiteral("Ctrl+J"));
        js(QStringLiteral("viewRestoreDialog.openFor('%1')").arg(id));
        QTRY_VERIFY(m_restore->property("opened").toBool());
        const QStringList look = texts(m_restore, "viewLookRow");
        QVERIFY2(look.contains(QStringLiteral("Eigene Farbschemata kommen dazu: „A (2)“")), qPrintable(look.join('|')));
        QVERIFY2(look.contains(QStringLiteral("Farbschema (Dunkel): A → A (2)")), qPrintable(look.join('|')));
        const QStringList left = texts(m_restore, "viewUnusable");
        QVERIFY2(left.size() == 1 && left.first().contains(QStringLiteral("gehört hier zu")), qPrintable(left.join('|')));
        click(m_restore, "viewRestoreNow");
        if (QTest::currentTestFailed()) return;
        QTRY_VERIFY(!parts(m_restore, "viewReportCounts").isEmpty());
        js(QStringLiteral("viewRestoreDialog.close()"));
        QCOMPARE(colors->names().filter(QRegularExpression(QStringLiteral("\\A[AB]( |\\z)"))), (QStringList{"A", "B", "A (2)"}));
        QCOMPARE(colors->scheme(QStringLiteral("A")).fg, 0x00aa00u);
        QCOMPARE(colors->scheme(QStringLiteral("A (2)")).fg, 0xaa0000u);
        QCOMPARE(colors->darkScheme(), QStringLiteral("A (2)"));
        QCOMPARE(HotkeyRegistry::instance()->sequence(QStringLiteral("actAbout")), QStringLiteral("Ctrl+J"));
        QCOMPARE(HotkeyRegistry::instance()->sequence(QStringLiteral("actVault")), QString());

        QVERIFY(run(id, true).value("done").toBool());                  // noch einmal: nichts doppelt
        QCOMPARE(colors->names().filter(QStringLiteral("A (")), QStringList{"A (2)"});
    }

    // Jede Einstellung des Fensters, die in eine Sicht gehört, kommt aus dem Fenster selbst: gespeichert ist sie erst später.
    void windowSettingsAreLive()
    {
        start();
        if (QTest::currentTestFailed()) return;
        const QVariantMap now = js(QStringLiteral("savedState().settings")).toMap();
        const QStringList keys = settingPatterns().filter(QStringLiteral("window/"));
        QVERIFY(keys.size() > 5);
        for (const QString &k : keys) QVERIFY2(now.contains(k), qPrintable(k));
    }

    // Verlauf nur mit Häkchen; damit kommt er zurück.
    void historyOnlyWhenAsked()
    {
        start();
        if (QTest::currentTestFailed()) return;
        const QStringList uids = workWindow();
        const QByteArray mark("VERTRAULICH-4711");
        byUid(uids.at(0))->screen()->inputWrite(mark + "\r\n");
        SavedView v;
        const QString without = save(QStringLiteral("ohne"));
        QVERIFY(store().load(without, &v).ok());
        for (const SavedWindow &w : v.windows)
            for (const SessionEntry &s : w.sessions) QVERIFY(s.history.isEmpty());
        const QString with = save(QStringLiteral("mit"), true);
        QVERIFY(store().load(with, &v).ok() && v.windows.at(1).sessions.at(0).history.contains(mark));
        closeWork();
        run(without);
        QTest::qWait(300);
        QVERIFY(!byUid(uids.at(0))->screen()->serializeAnsi().contains(mark));
        closeWork();
        run(with);
        // Noch nicht gezeigt, gleich wieder gespeichert: Der Verlauf ist auch in der neuen Sicht.
        QVERIFY(byUid(uids.at(0))->hasPendingHistory());
        const QString again = save(QStringLiteral("gleich danach"), true);
        QVERIFY(store().load(again, &v).ok());
        bool kept = false;
        for (const SavedWindow &w : v.windows)
            for (const SessionEntry &s : w.sessions) kept |= s.uid == uids.at(0) && s.history.contains(mark);
        QVERIFY(kept);
        QTRY_VERIFY(!byUid(uids.at(0))->hasPendingHistory());
        QVERIFY(byUid(uids.at(0))->screen()->serializeAnsi().contains(mark));
    }

    // Ein vorhandener Name: gefragt wird, Enter ersetzt nie von selbst.
    void anExistingNameAsks()
    {
        start();
        if (QTest::currentTestFailed()) return;
        const QString id = save(QStringLiteral("Abend"));
        const auto ask = [&] {
            js(QStringLiteral("viewSaveDialog.start()"));
            QTRY_VERIFY(m_save->property("opened").toBool());
            part(m_save, "viewName")->setProperty("text", QStringLiteral("abend "));
            key(Qt::Key_Return);
            QTRY_VERIFY(part(m_save, "viewReplace"));
        };
        ask();
        if (QTest::currentTestFailed()) return;
        QCOMPARE(focused(), QStringLiteral("viewSaveCancel"));
        QVERIFY(dialogsSettled(m_save));
        key(Qt::Key_Return);                                             // „Abbrechen“ trägt den Fokus
        QTRY_VERIFY(!shown(m_save));
        QCOMPARE(store().list().views.size(), 1);
        QCOMPARE(store().list().views.constFirst().name, QStringLiteral("Abend"));
        ask();
        click(m_save, "viewReplace");
        QTRY_VERIFY(!shown(m_save));
        QCOMPARE(store().list().views.size(), 1);
        QCOMPARE(store().list().views.constFirst().id, id);
        QCOMPARE(store().list().views.constFirst().name, QStringLiteral("abend"));
        ask();
        click(m_save, "viewSaveSecond");
        QTRY_VERIFY(!shown(m_save));
        QCOMPARE(store().list().views.size(), 2);
    }

    // Umbenennen und Löschen mit der Tastatur; eine beschädigte Datei steht mit Grund da und stört die übrigen nicht.
    void renameRemoveAndADamagedFile()
    {
        start();
        if (QTest::currentTestFailed()) return;
        save(QStringLiteral("Abend"));
        QFile bad(folder() + QStringLiteral("/views/") + SavedViewStore::fileNameFor(newId()));
        QVERIFY(bad.open(QIODevice::WriteOnly) && bad.write("{") == 1);
        bad.close();
        js(QStringLiteral("viewsDialog.start()"));
        QTRY_VERIFY(m_list->property("opened").toBool());
        QTRY_COMPARE(parts(m_list, "viewRowName").size(), 2);
        QVERIFY(!texts(m_list, "viewRowMeta").at(1).isEmpty());
        click(m_list, "viewRename");
        QCOMPARE(focused(), QStringLiteral("viewNewName"));
        part(m_list, "viewNewName")->setProperty("text", QStringLiteral("Morgen"));
        key(Qt::Key_Return);
        QTRY_COMPARE(texts(m_list, "viewRowName").at(0), QStringLiteral("Morgen"));
        QVERIFY(part(m_list, "viewsList")->hasActiveFocus());
        QVERIFY(dialogsSettled(m_list));
        click(m_list, "viewRemove");
        QCOMPARE(focused(), QStringLiteral("viewsCancel"));
        QVERIFY(dialogsSettled(m_list));
        key(Qt::Key_Return);                                             // löscht nicht
        QTRY_VERIFY(part(m_list, "viewsList"));
        QCOMPARE(store().list().views.size(), 2);
        click(m_list, "viewRemove");
        key(Qt::Key_Escape);                                             // eine Stufe zurück, der Dialog bleibt
        QTRY_VERIFY(part(m_list, "viewsList"));
        QVERIFY(shown(m_list));
        click(m_list, "viewRemove");
        click(m_list, "viewRemoveNow");
        QTRY_COMPARE(store().list().views.size(), 1);
        QVERIFY(bad.exists());
    }

    // Ein Schritt scheitert: Die übrigen laufen weiter, und der Bericht nennt ihn.
    void oneFailureDoesNotStopTheRest()
    {
        start();
        if (QTest::currentTestFailed()) return;
        const QStringList uids = workWindow();
        const QString id = save(QStringLiteral("A"));
        closeWork();
        SavedView v;
        QVERIFY(store().load(id, &v).ok());
        SessionEntry &s = v.windows[1].sessions[0];
        s.kind = SessionKind::Plugin;
        s.pluginId = QStringLiteral("gibt.es.nicht");
        s.pluginType = QStringLiteral("x");
        s.node = hierarchy::NodeRef{hierarchy::NodeKind::Project, QStringLiteral("p-1")};
        s.role = hierarchy::Role::Worker;
        QVERIFY(store().save(v).ok());
        js(QStringLiteral("viewRestoreDialog.openFor('%1')").arg(id));
        QTRY_VERIFY(m_restore->property("opened").toBool());
        click(m_restore, "viewRestoreNow");
        QTRY_VERIFY(!parts(m_restore, "viewReportCounts").isEmpty());
        QCOMPARE(texts(m_restore, "viewReportFailed", "what").size(), 1);
        QVERIFY(texts(m_restore, "viewReportFailed", "what").constFirst().contains(QStringLiteral("Web <b>ü</b> %1")));
        QCOMPARE(m_sessions->count(), 2);
        QVERIFY(!byUid(uids.at(0)) && byUid(uids.at(1)));
        QVERIFY(!HierarchyStore::instance()->hierarchy().membershipOf(uids.at(0)));
        QCOMPARE(window(1)->sessionIds().size(), 1);
    }

    // Zwei Agenten, deren Startzeile „das jüngste Gespräch hier“ nimmt: Beide können dasselbe bekommen. Die Zeile bleibt,
    // wie der Mensch sie gestartet hat; Vorschau und Bericht nennen beide. Einer allein braucht keinen Hinweis.
    void twoTimesTheLatest()
    {
        start();
        if (QTest::currentTestFailed()) return;
        const QStringList uids = workWindow();
        for (const QString &u : uids)
            m_sessions->seedAgentConfig(m_sessions->rowForId(byUid(u)->id()), QStringLiteral("codex"), QStringLiteral("codex resume --last"), QString());
        const QString id = save(QStringLiteral("A"));
        closeWork();
        js(QStringLiteral("viewRestoreDialog.openFor('%1')").arg(id));
        QTRY_VERIFY(m_restore->property("opened").toBool());
        const auto warned = [&] { return texts(m_restore, "viewNote", "what").filter(QStringLiteral("kann dasselbe bekommen")).size(); };
        QCOMPARE(warned(), 2);
        click(m_restore, "viewRestoreNow");
        if (QTest::currentTestFailed()) return;
        for (const QString &u : uids) QTRY_VERIFY_WITH_TIMEOUT(byUid(u) && byUid(u)->screen()->screenText().simplified().remove(' ').contains(QStringLiteral("codexresume--last")), kShellMs);   // bricht je nach Schrift um
        QCOMPARE(warned(), 2);
        // Das Ergebnis steht fest, der Bericht zeigt es trotzdem nicht: „Es läuft ein neues Gespräch“ wäre hier falsch.
        for (const QString &u : uids) QTRY_COMPARE(byUid(u)->restoreOutcome(), 2);
        QCOMPARE(texts(m_restore, "viewReportAgent", "what"), QStringList());
        js(QStringLiteral("viewRestoreDialog.close()"));
        SavedView v;
        QVERIFY(store().load(id, &v).ok());
        v.windows[1].sessions[1].agentCommand.clear();
        v.windows[1].sessions[1].agentId.clear();
        QVERIFY(store().save(v).ok());
        closeWork();
        QCOMPARE(m_views->preview(id, true).value("notes").toList().size(), 0);
        // Der zweite läuft schon hier, im selben Ordner: Auch dann der Hinweis.
        QVERIFY(store().load(id, &v).ok());
        const int row = m_sessions->rowForId(m_sessions->sessions().constFirst()->id());
        v.windows[1].sessions[0].workingDir = m_sessions->sessionConfig(row).value("workingDir").toString();
        QVERIFY(store().save(v).ok());
        QCOMPARE(m_views->preview(id, true).value("notes").toList().size(), 0);
        m_sessions->markRestoredAgent(row, QStringLiteral("codex"), QStringLiteral("codex"), {}, true);
        const QVariantList notes = m_views->preview(id, true).value("notes").toList();
        QCOMPARE(notes.size(), 1);
        QVERIFY(notes.constFirst().toMap().value("text").toString().contains(QStringLiteral("kann dasselbe bekommen")));
    }

    // `claude` allein beginnt wirklich neu, und der Bericht sagt es.
    void aNewTalkIsNamed()
    {
        start();
        if (QTest::currentTestFailed()) return;
        const QStringList uids = workWindow();
        m_sessions->seedAgentConfig(m_sessions->rowForId(byUid(uids.at(0))->id()), QStringLiteral("claude"), QStringLiteral("claude"), QString());
        const QString id = save(QStringLiteral("A"));
        closeWork();
        js(QStringLiteral("viewRestoreDialog.openFor('%1')").arg(id));
        QTRY_VERIFY(m_restore->property("opened").toBool());
        click(m_restore, "viewRestoreNow");
        if (QTest::currentTestFailed()) return;
        QTRY_COMPARE_WITH_TIMEOUT(texts(m_restore, "viewReportAgent", "what"),
                                  QStringList{QStringLiteral("Der Agent meldet seine Kennung nicht. Es läuft ein neues Gespräch.")}, kShellMs);
    }

    // „Ersetzen“ gilt der Sicht, nach der gefragt wurde, in dem Stand, in dem sie war.
    void replacingAsksAgainAfterAChange_data()
    {
        QTest::addColumn<QString>("what");
        QTest::addRow("umbenannt") << "name";
        QTest::addRow("Inhalt geändert") << "content";
        QTest::addRow("gelöscht") << "gone";
    }
    void replacingAsksAgainAfterAChange()
    {
        QFETCH(QString, what);
        start();
        if (QTest::currentTestFailed()) return;
        const QString id = save(QStringLiteral("Abend"));
        js(QStringLiteral("viewSaveDialog.start()"));
        QTRY_VERIFY(m_save->property("opened").toBool());
        part(m_save, "viewName")->setProperty("text", QStringLiteral("Abend"));
        click(m_save, "viewSave");
        QTRY_VERIFY(part(m_save, "viewReplace"));
        // Ein zweites QTmux mit demselben Profil ändert sie, während hier die Frage offen ist.
        SavedView v;
        QVERIFY(store().load(id, &v).ok());
        if (what == u"name") QVERIFY(store().rename(id, QStringLiteral("Wichtig")).ok());
        else if (what == u"gone") QVERIFY(store().remove(SavedViewStore::fileNameFor(id)).ok());
        else { v.windows[0].name = QStringLiteral("Anders"); QVERIFY(store().save(v).ok()); }
        const auto bytes = [&] { QFile f(folder() + QStringLiteral("/views/") + SavedViewStore::fileNameFor(id)); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); };
        const QByteArray changed = bytes();
        QCOMPARE(changed.isEmpty(), what == u"gone");
        click(m_save, "viewReplace");
        if (QTest::currentTestFailed()) return;
        QTRY_VERIFY(part(m_save, "viewSaveMessage"));
        QCOMPARE(bytes(), changed);
        QCOMPARE(store().list().views.size(), what == u"gone" ? 0 : 1);
        QVERIFY(m_save->property("opened").toBool());
        if (what != u"content") {                                       // der Name ist frei: Speichern legt eine neue an
            QTRY_VERIFY(part(m_save, "viewSave"));
            click(m_save, "viewSave");
            QTRY_COMPARE(store().list().views.size(), what == u"gone" ? 1 : 2);
            QCOMPARE(bytes(), changed);
            return;
        }
        QTRY_VERIFY(part(m_save, "viewReplace"));                       // dieselbe Frage zum neuen Stand
        click(m_save, "viewReplace");
        QTRY_VERIFY(bytes() != changed);
        QCOMPARE(store().list().views.size(), 1);
    }

    // Der zweite Klick eines Doppelklicks träfe schon die neue Frage zum geänderten Stand, die niemand gelesen hat.
    void aDoubleClickReplacesNothingUnread()
    {
        start();
        if (QTest::currentTestFailed()) return;
        const QString id = save(QStringLiteral("Abend"));
        js(QStringLiteral("viewSaveDialog.start()"));
        QTRY_VERIFY(m_save->property("opened").toBool());
        part(m_save, "viewName")->setProperty("text", QStringLiteral("Abend"));
        click(m_save, "viewSave");
        QTRY_VERIFY(part(m_save, "viewReplace"));
        SavedView v;
        QVERIFY(store().load(id, &v).ok());
        v.windows[0].name = QStringLiteral("Anders");
        QVERIFY(store().save(v).ok());
        click(m_save, "viewReplace");
        if (QTest::currentTestFailed()) return;
        QVERIFY(part(m_save, "viewSaveMessage"));                       // die neue Frage steht schon da
        QQuickItem *again = part(m_save, "viewReplace");
        QVERIFY(again);
        QTest::mouseClick(m_main.win, Qt::LeftButton, {}, again->mapToScene(QPointF(8, again->height() / 2)).toPoint());
        QVERIFY(m_save->property("opened").toBool());
        SavedView now;
        QVERIFY(store().load(id, &now).ok());
        QCOMPARE(now.windows[0].name, QStringLiteral("Anders"));
        // Nach der Sperrzeit ersetzt derselbe Knopf: Der Klick oben traf ihn also und blieb nur wegen der Sperre folgenlos.
        click(m_save, "viewReplace");
        QTRY_VERIFY(!m_save->property("opened").toBool());
        QVERIFY(store().load(id, &now).ok());
        QVERIFY(now.windows[0].name != u"Anders");
    }

    // Was angekreuzt aussieht, geschieht, und nur das: auch wenn die Liste neu entsteht oder die Vorschau neu kommt.
    void theCheckMarkSaysWhatHappens_data()
    {
        QTest::addColumn<bool>("renewed");
        QTest::addRow("Liste neu gebaut") << false;
        QTest::addRow("Vorschau neu gezeigt") << true;
    }
    void theCheckMarkSaysWhatHappens()
    {
        QFETCH(bool, renewed);
        start();
        if (QTest::currentTestFailed()) return;
        workWindow();
        QObject *win = m_main.win;
        win->setProperty("confirmClose", 2);
        const QString id = save(QStringLiteral("A"));
        closeWork();
        win->setProperty("confirmClose", 0);
        js(QStringLiteral("viewRestoreDialog.openFor('%1')").arg(id));
        QTRY_VERIFY(m_restore->property("opened").toBool());
        QCOMPARE(parts(m_restore, "viewProtection").size(), 1);
        click(m_restore, "viewProtection");
        if (QTest::currentTestFailed()) return;
        QVERIFY(part(m_restore, "viewProtection")->property("checked").toBool());
        // Einmal entsteht die Liste der Schutzeinstellungen neu, einmal bleibt sie gleich.
        if (renewed) win->setProperty("terminalFontSize", 21);
        else win->setProperty("pasteWarnMultiline", !win->property("pasteWarnMultiline").toBool());
        click(m_restore, renewed ? "viewRestoreNow" : "viewAgents");
        if (QTest::currentTestFailed()) return;
        QTRY_COMPARE(parts(m_restore, "viewProtection").size(), renewed ? 1 : 2);
        QVERIFY(!part(m_restore, "viewReportCounts"));
        QQuickItem *close = nullptr;
        for (QQuickItem *i : parts(m_restore, "viewProtection"))
            if (i->property("text").toString().contains(QStringLiteral("weniger Schutz"))) close = i;
        QVERIFY(close);
        const bool looksChosen = close->property("checked").toBool();
        QCOMPARE(looksChosen, !renewed);                                 // nach einer neuen Vorschau entscheidet der Mensch neu
        click(m_restore, "viewRestoreNow");
        if (QTest::currentTestFailed()) return;
        QTRY_VERIFY(part(m_restore, "viewReportCounts"));
        QCOMPARE(win->property("confirmClose").toInt(), looksChosen ? 2 : 0);
    }

    // Ungleiche Größen, auch geschachtelt, stehen nach dem Wiederherstellen wieder so auf dem Schirm.
    void splitSizesComeBack()
    {
        start();
        if (QTest::currentTestFailed()) return;
        workWindow();
        js(QStringLiteral("splitPane(Qt.Vertical, true)"));
        QTRY_COMPARE(m_sessions->count(), 4);
        const QString id = save(QStringLiteral("A"));
        SavedView v;
        QVERIFY(store().load(id, &v).ok());
        Layout &outer = v.windows[1].layout;
        QCOMPARE(outer.children.size(), 2);
        const int at = outer.children.at(0).children.isEmpty() ? 1 : 0;
        QCOMPARE(outer.children.at(at).children.size(), 2);
        outer.sizes = {0.3, 0.7};
        outer.children[at].sizes = {0.65, 0.35};
        QVERIFY(store().save(v).ok());
        closeWork();
        QCOMPARE(run(id).value("sessions").toInt(), 3);
        js(QStringLiteral("openSessionById(%1)").arg(window(1)->sessionIds().constFirst()));
        QVERIFY(sceneStill(m_main.win));
        const QJsonObject now = QJsonDocument::fromJson(js(QStringLiteral("savedState().windows[1].layoutJson")).toString().toUtf8()).object();
        const auto is = [](const QJsonObject &o, double first) {
            const QJsonArray s = o.value("sizes").toArray();
            return s.size() == 2 && std::abs(s.at(0).toDouble() - first) < 0.04;
        };
        QVERIFY2(is(now, 0.3) && is(now.value("children").toArray().at(at).toObject(), 0.65), QJsonDocument(now).toJson().constData());
    }

    // Seitenleiste, eingeklappte Gruppen und Fenstergröße kommen mit „Aussehen und Bedienung“, ohne das Häkchen nicht.
    void theWindowLooksAsSaved()
    {
        start();
        if (QTest::currentTestFailed()) return;
        QObject *win = m_main.win;
        workWindow();
        win->setProperty("sidebarWidth", 300);
        js(QStringLiteral("collapsedGroups = ['Kunde']"));
        m_main.win->resize(780, 690);
        const QString id = save(QStringLiteral("A"));
        const auto look = [&] {
            return QStringList{QString::number(win->property("sidebarWidth").toInt()), js(QStringLiteral("collapsedGroups.join()")).toString(),
                               QString::number(m_main.win->width()), QString::number(m_main.win->height()), js(QStringLiteral("sidebarCollapsed")).toString()};
        };
        const QStringList saved = look();
        win->setProperty("sidebarWidth", 220);
        js(QStringLiteral("collapsedGroups = []"));
        js(QStringLiteral("sidebarCollapsed = true"));
        m_main.win->resize(740, 640);
        const QStringList other = look();
        for (int i = 0; i < saved.size(); ++i) QVERIFY2(saved.at(i) != other.at(i), qPrintable(saved.at(i)));
        run(id, false);
        js(QStringLiteral("viewRestoreDialog.openFor('%1')").arg(id));
        QTRY_VERIFY(m_restore->property("opened").toBool());
        QCOMPARE(look(), other);
        click(m_restore, "viewRestoreNow");
        if (QTest::currentTestFailed()) return;
        QTRY_VERIFY(part(m_restore, "viewReportCounts"));
        QTRY_COMPARE(look(), saved);
    }

    // Ersetzen darf nur eine eigene Sicht, auch wenn jemand die Kennung einer fremden nennt.
    void aForeignViewIsNeverReplaced()
    {
        start();
        if (QTest::currentTestFailed()) return;
        const QString id = save(QStringLiteral("A"));
        SavedView v;
        QVERIFY(store().load(id, &v).ok());
        v.installation = newId();
        QVERIFY(store().save(v).ok());
        const QVariantMap r = m_views->save(QStringLiteral("A"), false, id, false, store().list().views.constFirst().stamp);
        QVERIFY(!r.value("ok").toBool() && r.value("existsForeign").toBool());
        SavedView still;
        QVERIFY(store().load(id, &still).ok());
        QCOMPARE(still.installation, v.installation);
    }

    // Ohne das Häkchen kommen die Agenten nicht; ihre Startzeile bleibt vorgemerkt.
    void withoutAgents()
    {
        start();
        if (QTest::currentTestFailed()) return;
        const QStringList uids = workWindow();
        m_sessions->seedAgentConfig(m_sessions->rowForId(byUid(uids.at(0))->id()), QStringLiteral("claude"), QStringLiteral("claude"), kRef);
        const QString id = save(QStringLiteral("A"));
        closeWork();
        QCOMPARE(run(id, false, {}, false).value("sessions").toInt(), 2);
        QVERIFY(noAgentStarts(byUid(uids.at(0))));
        QCOMPARE(m_sessions->sessionConfig(m_sessions->rowForId(byUid(uids.at(0))->id())).value("agentSessionRef").toString(), kRef);

#ifndef Q_OS_WIN
        // Auch nicht, wenn der Agent selbst das Programm der Sitzung war: Es kommt die Shell.
        // Ohne Programm ist das die Anmelde-Shell; hier steht dafür die Shell der Tests, nie die des Rechners.
        const QString login = m_dir.filePath(QStringLiteral("anmelde-shell"));
        QFile script(login);
        QVERIFY(script.open(QIODevice::WriteOnly));
        script.write("#!/bin/sh\nexec \"" + QCoreApplication::applicationFilePath().toUtf8() + "\" --test-shell\n");
        script.close();
        QVERIFY(script.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        const QByteArray shellWas = qgetenv("SHELL");
        const auto shellBack = qScopeGuard([&] { qputenv("SHELL", shellWas); });
        qputenv("SHELL", login.toUtf8());
        closeWork();
        SavedView v;
        QVERIFY(store().load(id, &v).ok());
        savedview::SessionEntry &s = v.windows[1].sessions[0];
        QCOMPARE(s.uid, uids.at(0));
        s.program = s.agentCommand;
        s.agentCommand.clear();
        QVERIFY(!s.program.isEmpty() && store().save(v).ok());
        QCOMPARE(run(id, false, {}, false).value("sessions").toInt(), 2);
        QVERIFY(noAgentStarts(byUid(uids.at(0))));
        QCOMPARE(m_sessions->sessionConfig(m_sessions->rowForId(byUid(uids.at(0))->id())).value("program").toString(), QString());
#endif
    }

    // Viele Sichten und große Verläufe: Es bleibt bedienbar; die Dauer steht im Protokoll.
    void manyAndLarge()
    {
        start();
        if (QTest::currentTestFailed()) return;
        const QString id = save(QStringLiteral("A"));
        SavedView v;
        QVERIFY(store().load(id, &v).ok());
        const SessionEntry sample = v.windows.constFirst().sessions.constFirst();
        for (int i = 0; i < 40; ++i) {
            v.id = newId();
            v.name = QStringLiteral("Sicht %1").arg(i);
            v.createdMs += 1;
            QVERIFY(store().save(v).ok());
        }
        v.id = newId();
        v.name = QStringLiteral("groß");
        v.createdMs += 1;
        v.windows.clear();
        for (int w = 0; w < limits::kMaxWindows; ++w) {
            SavedWindow sw;
            sw.name = QStringLiteral("Fenster %1").arg(w);
            for (int k = 0; k < 4; ++k) {
                SessionEntry s = sample;
                s.uid = newId();
                s.workingDir = k == 0 ? m_dir.path() + QStringLiteral("/gibt-es-nicht/%1").arg(w) : m_dir.path();
                s.history = QByteArray(20000, 'x');
                sw.sessions << s;
            }
            sw.layout = Layout();
            for (int k = 0; k < 4; ++k) sw.layout.children << Layout::pane(k);
            v.windows << sw;
        }
        QElapsedTimer t;
        t.start();
        const StoreResult r = store().save(v);
        QVERIFY2(r.ok(), qPrintable(r.message));
        const qint64 saving = t.restart();
        js(QStringLiteral("viewsDialog.start()"));
        const qint64 listing = t.restart();
        QTRY_VERIFY(m_list->property("opened").toBool());
        t.restart();
        const QVariantMap p = m_views->preview(v.id, true);
        const qint64 planning = t.elapsed();
        QCOMPARE(p.value("impossible").toInt(), limits::kMaxWindows);
        QCOMPARE(p.value("create").toInt(), limits::kMaxWindows * 3);
        QCOMPARE(p.value("notes").toList().size(), 200);
        QCOMPARE(p.value("moreNotes").toInt(), limits::kMaxWindows - 200);
        qInfo("1024 Sitzungen mit 20 MB Verlauf: speichern %lld ms, Liste mit 42 Sichten %lld ms, Vorschau %lld ms", saving, listing, planning);
        js(QStringLiteral("viewsDialog.close()"));
        t.restart();
        js(QStringLiteral("viewRestoreDialog.openFor('%1')").arg(v.id));
        QTRY_VERIFY(m_restore->property("opened").toBool());
        QVERIFY(sceneStill(m_main.win));
        qInfo("Dialog mit 200 Hinweisen offen nach %lld ms", t.elapsed());
        QQuickItem *now = part(m_restore, "viewRestoreNow");
        QVERIFY(now->mapToScene(QPointF(0, now->height())).y() <= m_main.win->height());
    }

    // Jeder Dialog passt ins kleine Fenster, in beiden Sprachen; mit QTMUX_TEST_PICTURES entstehen Bilder.
    void itFits_data()
    {
        QTest::addColumn<QString>("lang");
        QTest::addColumn<bool>("dark");
        QTest::addColumn<QSize>("size");
        for (const char *l : {"de", "en"})
            for (bool dark : {false, true})
                for (const QSize s : {QSize(0, 0), QSize(1000, 700)})
                    QTest::addRow("%s %s %s", l, dark ? "dunkel" : "hell", s.isEmpty() ? "klein" : "normal") << l << dark << s;
    }
    void itFits()
    {
        QFETCH(QString, lang);
        QFETCH(bool, dark);
        QFETCH(QSize, size);
        start(lang);
        if (QTest::currentTestFailed()) return;
        qmlEngine(m_main.win)->singletonInstance<Theme *>("QTmux", "Theme")->setMode(dark ? Theme::Dark : Theme::Light);
        workWindow();
        const QString id = save(QStringLiteral("Projekt mit einem recht langen Namen für diese Sicht"));
        SavedView v;
        QVERIFY(store().load(id, &v).ok());
        v.windows[1].sessions[0].workingDir = QStringLiteral("/home/anna/projekte/ein-ordner/der/fehlt/und/lang/ist");
        for (int i = 0; i < 6; ++i) {
            QVERIFY(store().save(v).ok());
            v.id = newId();
            v.name = QStringLiteral("Weitere Sicht %1").arg(i);
        }
        closeWork();
        m_main.win->setProperty("terminalFontSize", 20);
        m_main.win->setProperty("pasteWarnMultiline", false);
        m_main.win->setProperty("confirmClose", 0);
        m_main.win->resize(size.isEmpty() ? m_main.win->minimumSize() : size);
        const auto look = [&](QObject *dialog, const char *name) {
            QVERIFY(dialogsSettled(dialog) && sceneStill(m_main.win));
            QQuickItem *content = dialog->property("contentItem").value<QQuickItem *>();
            const QRectF all(QPointF(0, 0), QSizeF(m_main.win->size()));
            const QRectF box(content->mapToScene(QPointF(0, 0)), content->size());
            QVERIFY2(all.contains(box), name);
            for (const char *b : {"viewSave", "viewSaveSecond", "viewReplace", "viewSaveCancel", "viewRestore", "viewRename", "viewRemove", "viewRemoveNow",
                                  "viewsCancel", "viewRestoreNow", "viewRestoreCancel", "viewRestoreBack"})
                for (QQuickItem *i : parts(dialog, b))
                    QVERIFY2(box.adjusted(-1, -1, 1, 1).contains(QRectF(i->mapToScene(QPointF(0, 0)), i->size())), b);
            if (const QString dir = qEnvironmentVariable("QTMUX_TEST_PICTURES"); !dir.isEmpty())
                QVERIFY(m_main.win->grabWindow().save(QStringLiteral("%1/views-%2-%3-%4-%5.png").arg(dir, QString::fromLatin1(name), lang, dark ? QStringLiteral("dunkel") : QStringLiteral("hell")).arg(m_main.win->width())));
        };
        js(QStringLiteral("viewSaveDialog.start()"));
        QTRY_VERIFY(m_save->property("opened").toBool());
        look(m_save, "speichern");
        part(m_save, "viewName")->setProperty("text", QStringLiteral("Weitere Sicht 1"));
        key(Qt::Key_Return);
        QTRY_VERIFY(part(m_save, "viewReplace"));
        look(m_save, "ersetzen");
        js(QStringLiteral("viewSaveDialog.close(); viewsDialog.start()"));
        QTRY_VERIFY(m_list->property("opened").toBool());
        look(m_list, "liste");
        js(QStringLiteral("viewsDialog.askRemove()"));
        look(m_list, "loeschen");
        js(QStringLiteral("viewsDialog.close(); viewRestoreDialog.openFor('%1')").arg(id));
        QTRY_VERIFY(m_restore->property("opened").toBool());
        look(m_restore, "vorschau");
        js(QStringLiteral("viewRestoreDialog.run()"));
        QTRY_VERIFY(!parts(m_restore, "viewReportCounts").isEmpty());
        look(m_restore, "bericht");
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
    TestViewsMain t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_viewsmain.moc"
