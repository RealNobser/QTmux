// Seitenleiste klappt von selbst ein (QTMUX-204), am ECHTEN Main.qml: die Tabelle „Ein- und Ausklappen“ aus
// docs/design/kleines-fenster/README.md als Folge von Breiten und Handgriffen. Die Regel selbst prüft tst_sidebarauto.
//
// Messpunkt „neue Größe am Programm“: Session::sizeChanged. Es kommt je Aufruf von ITerminalBackend::resize genau einmal,
// nach der Entprellung von 60 ms (TerminalItem). Die Animation ist hier an.

#include "AgentEventHub.h"
#include "AppController.h"
#include "BarWarnings.h"
#include "ColorScheme.h"
#include "ConnectionProfile.h"
#include "GlobalHotkey.h"
#include "HierarchyStore.h"
#include "HotkeyRegistry.h"
#include "PluginHost.h"
#include "SceneStill.h"
#include "SecretsVault.h"
#include "Session.h"
#include "SessionModel.h"
#include "SettingsIo.h"
#include "TaskBookStore.h"
#include "TerminalGrid.h"
#include "TestShell.h"
#include "Theme.h"
#include "UpdateBridge.h"
#include "VtScreen.h"
#include "WindowModel.h"

#include <QElapsedTimer>
#include <QGuiApplication>
#include <QJSValue>
#include <QPointer>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlError>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QScopeGuard>
#include <QSettings>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QTest>
#include <QtQml/QQmlExtensionPlugin>

#include <functional>
#include <memory>

Q_IMPORT_QML_PLUGIN(QTmuxPlugin)

using qtmux::Session;

namespace {
constexpr int kIcon = 52, kOpen = 240, kSplitter = 5;
}

class TestSidebarMain : public QObject {
    Q_OBJECT

    QTemporaryDir m_dir;
    std::unique_ptr<qtmux::HierarchyStore> m_store;
    std::unique_ptr<qtmux::TaskBookStore> m_tasks;
    std::unique_ptr<qtmux::UpdateBridge> m_updates;
    std::unique_ptr<qtmux::SettingsIo> m_settingsIo;
    std::unique_ptr<qtmux::GlobalHotkey> m_quake;
    std::unique_ptr<QQmlApplicationEngine> m_engine;
    QStringList m_warnings;
    QQuickWindow *m_win = nullptr;

    QQuickItem *item(const char *name) const { return m_win->findChild<QQuickItem *>(QString::fromLatin1(name)); }
    QQuickItem *splitter() const { return item("sidebarSplitter"); }
    /// Was zu sehen ist: Der Rand der Leiste ist der Anfang des Splitters.
    int shown() const { return qRound(splitter()->x()); }
    bool userCollapsed() const { return m_win->property("sidebarCollapsed").toBool(); }
    QObject *toggleAction() const
    {
        for (QObject *o : m_win->findChildren<QObject *>())
            if (o->inherits("QQuickAction") && o->property("text").toString() == QStringLiteral("Seitenleiste")) return o;
        return nullptr;
    }
    Session *session() const
    {
        auto *model = m_win->findChild<qtmux::SessionModel *>();
        return model && model->count() ? qobject_cast<Session *>(model->sessionAt(0)) : nullptr;
    }

    void load()
    {
        m_engine = std::make_unique<QQmlApplicationEngine>();
        QQmlContext *ctx = m_engine->rootContext();
        ctx->setContextProperty(QStringLiteral("ColorSchemes"), qtmux::ColorSchemeRegistry::instance());
        ctx->setContextProperty(QStringLiteral("Profiles"), qtmux::ConnectionProfileRegistry::instance());
        ctx->setContextProperty(QStringLiteral("Hotkeys"), qtmux::HotkeyRegistry::instance());
        ctx->setContextProperty(QStringLiteral("Vault"), qtmux::SecretsVault::instance());
        ctx->setContextProperty(QStringLiteral("AgentEvents"), qtmux::AgentEventHub::instance());
        ctx->setContextProperty(QStringLiteral("SettingsIo"), m_settingsIo.get());
        ctx->setContextProperty(QStringLiteral("QuakeHotkey"), m_quake.get());
        ctx->setContextProperty(QStringLiteral("Plugins"), &qtmux::PluginHost::instance());
        ctx->setContextProperty(QStringLiteral("Updates"), m_updates.get());
        ctx->setContextProperty(QStringLiteral("qtmuxScreenshotMode"), true);
        connect(m_engine.get(), &QQmlEngine::warnings, this, [this](const QList<QQmlError> &ws) {
            for (const QQmlError &e : ws) m_warnings << e.toString();
        });
        m_engine->loadFromModule("QTmux", "Main");
        QCOMPARE(m_engine->rootObjects().size(), 1);
        m_win = qobject_cast<QQuickWindow *>(m_engine->rootObjects().first());
        QVERIFY(m_win && splitter() && toggleAction());
        QVERIFY(QTest::qWaitForWindowExposed(m_win));
        QTRY_VERIFY_WITH_TIMEOUT(session(), 10000);
        settle();
    }
    /// Programmstart mit gespeicherten Werten.
    void startWith(int windowWidth, int sidebarWidth, bool collapsed)
    {
        m_engine.reset();
        {
            QSettings s;
            s.setValue(QStringLiteral("window/width"), windowWidth);
            s.setValue(QStringLiteral("window/height"), 700);
            s.setValue(QStringLiteral("ui/sidebarWidth"), sidebarWidth);
            s.setValue(QStringLiteral("ui/sidebarCollapsed"), collapsed);
        }
        load();
    }
    void settle() { QVERIFY(sceneStill(m_win)); }
    void resizeTo(int w)
    {
        m_win->resize(w, 700);
        QTRY_COMPARE(m_win->width(), w);
        settle();
    }
    void click()
    {
        QVERIFY(QMetaObject::invokeMethod(toggleAction(), "trigger"));
        settle();
    }
    /// Zug am Rand über die angegebenen Stellen, losgelassen an der letzten.
    void drag(std::initializer_list<int> stops)
    {
        const int y = int(splitter()->mapToScene(QPointF(0, 300)).y());
        int at = shown() + 2;
        QTest::mousePress(m_win, Qt::LeftButton, {}, QPoint(at, y));
        for (const int stop : stops) {
            const int from = at;
            at = stop + 2;
            for (int step = 1; step <= 10; ++step) {
                QTest::mouseMove(m_win, QPoint(from + (at - from) * step / 10, y));
                QTest::qWait(10);
            }
        }
        QTest::mouseRelease(m_win, Qt::LeftButton, {}, QPoint(at, y));
        settle();
    }
    /// Gespeichert ist nur die Wahl des Menschen. `Settings` schreibt verzögert, aber alles Ausstehende eines Blocks
    /// zusammen: Steht die danach geänderte Statusleiste in der Datei, steht auch alles davor darin.
    void savedIs(int width, bool collapsed)
    {
        const auto saved = [](const char *key) { QSettings s; s.sync(); return s.value(QString::fromLatin1(key)); };
        const bool marker = !m_win->property("statusBarVisible").toBool();
        m_win->setProperty("statusBarVisible", marker);
        QTRY_VERIFY(saved("ui/statusBarVisible").isValid() && saved("ui/statusBarVisible").toBool() == marker);
        QCOMPARE(saved("ui/sidebarWidth").toInt(), width);
        QCOMPARE(saved("ui/sidebarCollapsed").toBool(), collapsed);
        settle();
    }
    QQuickItem *terminal() const
    {
        QList<QQuickItem *> stack{m_win->contentItem()};
        while (!stack.isEmpty()) {
            QQuickItem *i = stack.takeLast();
            if (i->isVisible() && i->inherits("qtmux::TerminalItem")) return i;
            stack << i->childItems();
        }
        return nullptr;
    }
    QQuickItem *tile() const
    {
        QList<QQuickItem *> stack{splitter()->parentItem()};
        while (!stack.isEmpty()) {
            QQuickItem *i = stack.takeLast();
            if (i->isVisible() && i->property("windowId").isValid() && i->property("compact").isValid()) return i;
            stack << i->childItems();
        }
        return nullptr;
    }
    /// Spalten, die in das sichtbare Terminal passen.
    int fitting() const
    {
        const QQuickItem *t = terminal();
        return t ? qtmux::gridFor(t->width(), t->height(), t->property("cellWidth").toReal(), t->property("cellHeight").toReal()).cols : -1;
    }

    std::function<void()> m_onFrame;

public slots:
    void frame() { if (m_onFrame) m_onFrame(); }

private slots:
    void initTestCase()
    {
        failOnBarWarnings();
        QVERIFY(m_dir.isValid());
        const QString d = m_dir.path();
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, d + QStringLiteral("/settings"));
        QGuiApplication::setOrganizationName(QStringLiteral("QTmux"));
        QGuiApplication::setApplicationName(QStringLiteral("QTmux-sidebarmain"));
        QGuiApplication::setQuitOnLastWindowClosed(false);
        qtmux::SessionModel::setDataDirOverride(d + QStringLiteral("/data"));
        {
            QSettings s;
            s.setValue(QStringLiteral("window/confirmQuit"), false);
            s.setValue(QStringLiteral("window/confirmClose"), 2);   // die Rückfrage prüft tst_closeask.cpp
            s.setValue(QStringLiteral("window/restoreSessionMode"), 0);
            s.setValue(QStringLiteral("window/defaultShellProgram"),
                       QLatin1Char('"') + QCoreApplication::applicationFilePath() + QStringLiteral("\" --test-shell"));
        }
        qputenv("QTMUX_NO_GPU", "1");
        qputenv("QTMUX_REDUCE_MOTION", "0");
        QTcpServer probe;       // MCP nie auf dem Port der Instanz des Anwenders
        QVERIFY(probe.listen(QHostAddress::LocalHost, 0));
        qputenv("QTMUX_MCP_PORT", QByteArray::number(probe.serverPort()));
        probe.close();
        QQuickStyle::setStyle(QStringLiteral("Basic"));
        m_store = std::make_unique<qtmux::HierarchyStore>(d + QStringLiteral("/h.json"), d + QStringLiteral("/a.jsonl"));
        qtmux::HierarchyStore::setInstance(m_store.get());
        m_tasks = std::make_unique<qtmux::TaskBookStore>(d + QStringLiteral("/t.json"));
        qtmux::TaskBookStore::setInstance(m_tasks.get());
        m_store->load();
        m_tasks->load();
        m_settingsIo = std::make_unique<qtmux::SettingsIo>();
        m_quake = std::make_unique<qtmux::GlobalHotkey>();
        qtmux::UpdateBridge::Wiring w;
        w.language = QStringLiteral("de");
        w.requestQuit = [] { return false; };
        m_updates = std::make_unique<qtmux::UpdateBridge>(std::move(w));
        startWith(1100, kOpen, false);
    }
    void cleanupTestCase()
    {
        m_engine.reset();
        qtmux::TaskBookStore::setInstance(nullptr);
        qtmux::HierarchyStore::setInstance(nullptr);
        QVERIFY2(m_warnings.isEmpty(), qPrintable(m_warnings.join(QLatin1Char('\n'))));
    }
    /// Jeder Fall beginnt breit, offen und ohne Merker.
    void init()
    {
        failOnBarWarnings();
        resizeTo(1100);
        m_win->setProperty("sidebarWidth", kOpen);
        m_win->setProperty("sidebarCollapsed", false);
        settle();
        QCOMPARE(shown(), kOpen);
    }

    // Zeilen 1 und 2, dazu der Streifen zwischen den Schwellen: Dort bleibt alles, wie es ist.
    void closesAndOpensByItself()
    {
        for (const auto &[width, sidebar] : {std::pair{845, kOpen}, {844, kIcon}, {860, kIcon}, {884, kIcon}, {885, kOpen},
                                             {860, kOpen}, {845, kOpen}, {720, kIcon}, {1100, kOpen}}) {
            resizeTo(width);
            QVERIFY2(shown() == sidebar, qPrintable(QStringLiteral("%1: %2 statt %3").arg(width).arg(shown()).arg(sidebar)));
            QCOMPARE(toggleAction()->property("checked").toBool(), sidebar == kOpen);
            QVERIFY(!userCollapsed());
        }
        savedIs(kOpen, false);
    }

    // Zeilen 3 und 4.
    void openedByHandInANarrowWindow()
    {
        resizeTo(720);
        click();
        QCOMPARE(shown(), kOpen);
        for (const int width : {740, 720, 860, 730}) { resizeTo(width); QCOMPARE(shown(), kOpen); }
        savedIs(kOpen, false);
        resizeTo(900);                      // einmal breit: Die Regel gilt neu
        resizeTo(720);
        QCOMPARE(shown(), kIcon);
        click();
        click();                            // dort geöffnet und wieder geschlossen
        QCOMPARE(shown(), kIcon);
        savedIs(kOpen, false);
        resizeTo(1100);
        QCOMPARE(shown(), kOpen);
    }

    // Zeile 5.
    void closedByHandInAWideWindow()
    {
        click();
        QCOMPARE(shown(), kIcon);
        savedIs(kOpen, true);
        for (const int width : {720, 1100, 1300}) { resizeTo(width); QCOMPARE(shown(), kIcon); }
        savedIs(kOpen, true);
        click();
        QCOMPARE(shown(), kOpen);
        savedIs(kOpen, false);
    }

    // Zeile 6, mit der Maus am Rand. Unter 140 rastet sie ein, auch von selbst eingeklappt.
    void draggedInANarrowWindow()
    {
        resizeTo(720);
        drag({100});
        QCOMPARE(shown(), kIcon);
        savedIs(kOpen, false);
        drag({200});
        QCOMPARE(shown(), 200);
        savedIs(200, false);
        resizeTo(730);
        QCOMPARE(shown(), 200);
        drag({60});                           // im schmalen Fenster geöffnet und wieder zugezogen
        QCOMPARE(shown(), kIcon);
        QVERIFY(!userCollapsed());
        resizeTo(1100);
        QCOMPARE(shown(), 200);             // mit der alten Breite, nicht mit der kleinsten
        drag({60});                         // im breiten: die Wahl des Menschen
        QCOMPARE(shown(), kIcon);
        savedIs(200, true);
        click();
        QCOMPARE(shown(), 200);
        drag({60, 260, 100});               // ein Zug hin und her: Es zählt nur, wo er endet
        QCOMPARE(shown(), kIcon);
        savedIs(200, true);
    }

    // Zwischen den Schwellen zugemacht, seit dem breiten Fenster offen: Zuziehen bedeutet dasselbe wie der Klick.
    void closedBetweenTheThresholds_data()
    {
        QTest::addColumn<bool>("byDragging");
        QTest::newRow("Klick") << false;
        QTest::newRow("am Rand") << true;
    }
    void closedBetweenTheThresholds()
    {
        QFETCH(bool, byDragging);
        resizeTo(860);
        if (byDragging) drag({60}); else click();
        QCOMPARE(shown(), kIcon);
        resizeTo(1100);
        QCOMPARE(shown(), kIcon);
        savedIs(kOpen, true);
    }

    // Von außen gesetzt: ohne Animation, und gespeichert wird die Breite, die gilt.
    void setFromOutside()
    {
        QQuickItem *bar = splitter()->parentItem()->childItems().first();
        QSignalSpy widths(bar, SIGNAL(animWidthChanged()));
        m_win->setProperty("sidebarWidth", 420);
        QCOMPARE(widths.count(), 1);
        m_win->setProperty("sidebarWidth", 1000);
        QCOMPARE(m_win->property("sidebarWidth").toInt(), 420);
        savedIs(420, false);
    }

    // Zeile 7.
    void restart_data()
    {
        QTest::addColumn<int>("window");
        QTest::addColumn<bool>("collapsed");
        QTest::addColumn<int>("sidebar");
        QTest::newRow("schmal") << 720 << false << kIcon;
        QTest::newRow("breit") << 1100 << false << 300;
        QTest::newRow("im Band") << 930 << false << 300;
        QTest::newRow("schmal, von Hand zu") << 720 << true << kIcon;
        QTest::newRow("breit, von Hand zu") << 1100 << true << kIcon;
    }
    void restart()
    {
        QFETCH(int, window);
        QFETCH(bool, collapsed);
        QFETCH(int, sidebar);
        startWith(window, 300, collapsed);
        QCOMPARE(m_win->width(), window);
        QCOMPARE(shown(), sidebar);
        savedIs(300, collapsed);
        resizeTo(1100);
        QCOMPARE(shown(), collapsed ? kIcon : 300);
    }

    // Das laufende Programm bekommt je Übergang genau eine neue Größe, und es ist die endgültige.
    void theProgramSeesOneSize_data()
    {
        QTest::addColumn<int>("from");
        QTest::addColumn<int>("to");        // 0 = Klick statt neuer Breite
        // Immer 30 Punkte und mehr: Käme die Leiste später als das Fenster, wären es zwei Größen.
        QTest::newRow("klappt von selbst ein") << 860 << 830;
        QTest::newRow("klappt von selbst aus") << 870 << 900;
        QTest::newRow("grosser Sprung") << 1100 << 720;
        QTest::newRow("von Hand") << 1100 << 0;
    }
    void theProgramSeesOneSize()
    {
        QFETCH(int, from);
        QFETCH(int, to);
        if (from == 870) resizeTo(720);
        resizeTo(from);
        QTRY_COMPARE(session()->cols(), fitting());     // die Größe des Anfangs ist angekommen
        const int before = shown(), colsBefore = session()->cols();
        QSignalSpy sizes(session(), &Session::sizeChanged);
        // Längste Pause zwischen zwei Bildern der Animation. Ab 60 ms hält das Terminal sie für das Ende.
        QQuickItem *bar = splitter()->parentItem()->childItems().first();
        QElapsedTimer since;
        qint64 longest = 0;
        since.start();
        const auto watch = connect(bar, SIGNAL(animWidthChanged()), this, SLOT(frame()));
        m_onFrame = [&] { longest = qMax(longest, since.restart()); };
        const auto stop = qScopeGuard([&] { disconnect(watch); m_onFrame = nullptr; });
        if (to) resizeTo(to); else click();
        QTRY_COMPARE(session()->cols(), fitting());
        QVERIFY(session()->cols() != colsBefore);
        QTest::qWait(400);                              // Zeit für eine zweite Größe
        QCOMPARE(session()->cols(), fitting());
        QCOMPARE(terminal()->mapToScene(QPointF(0, 0)).x() >= shown() + kSplitter, true);
        if (!to && longest >= 50) qInfo() << "Bilder zu langsam für die Zählung:" << longest << "ms, Größen" << sizes.count();
        else QCOMPARE(sizes.count(), 1);
        QVERIFY(shown() != before);
    }

    // Von selbst springt die Leiste: Schon im selben Augenblick steht die neue Breite, ohne Zwischenbild.
    void byItselfWithoutAnimation()
    {
        QQuickItem *bar = splitter()->parentItem()->childItems().first();
        QVERIFY(bar->property("animWidth").isValid());
        QSignalSpy widths(bar, SIGNAL(animWidthChanged()));
        resizeTo(720);
        QCOMPARE(widths.count(), 1);
        resizeTo(1100);
        QCOMPARE(widths.count(), 2);
        click();
        QVERIFY(widths.count() > 3);        // von Hand mit Animation
    }

    // Flyout und Übersicht gehen mit der von selbst eingeklappten Leiste um wie mit der von Hand eingeklappten.
    void flyoutAndOverview()
    {
        resizeTo(720);
        QQuickItem *tile = this->tile();
        QVERIFY(tile && tile->property("compact").toBool());
        QObject *flyout = nullptr;
        for (QObject *o : tile->findChildren<QObject *>()) if (o->property("prettyDir").isValid()) flyout = o;
        QVERIFY(flyout);
        QTest::mouseMove(m_win, tile->mapToScene(QPointF(tile->width() / 2, tile->height() / 2)).toPoint());
        QTRY_VERIFY(flyout->property("opened").toBool());
        QTest::mouseMove(m_win, QPoint(500, 400));
        QTRY_VERIFY(!flyout->property("visible").toBool());

        QVERIFY(QMetaObject::invokeMethod(m_win, "toggleOverview"));
        QTRY_VERIFY(m_win->property("overviewVisible").toBool());
        settle();
        QCOMPARE(shown(), kIcon);
        resizeTo(1100);
        QCOMPARE(shown(), kOpen);
        resizeTo(720);
        QCOMPARE(shown(), kIcon);
        QVERIFY(QMetaObject::invokeMethod(m_win, "toggleOverview"));
        QTRY_VERIFY(!m_win->property("overviewVisible").toBool());
    }

    // Befehlssuche und Pfeil sagen, was der nächste Klick tut; von selbst eingeklappt steht der Rückweg dabei.
    void theLabelsFollowWhatIsShown()
    {
        const auto command = [this] {
            QVariant all;
            QMetaObject::invokeMethod(m_win, "paletteCommands", Q_RETURN_ARG(QVariant, all));
            if (all.metaType() == QMetaType::fromType<QJSValue>()) all = all.value<QJSValue>().toVariant();
            QStringList titles;
            for (const QVariant &c : all.toList()) titles << c.toMap().value(QStringLiteral("title")).toString();
            return titles.filter(QStringLiteral("Seitenleiste ")).filter(QStringLiteral("klappen")).join(QLatin1Char('|'));
        };
        const auto tip = [this] {
            for (QObject *o : splitter()->parentItem()->childItems().first()->findChildren<QObject *>())
                if (const QString t = o->property("text").toString(); t.startsWith(QStringLiteral("Seitenleiste "))) return t;
            return QString();
        };
        QCOMPARE(command(), QStringLiteral("Seitenleiste einklappen"));
        QVERIFY2(tip().startsWith(QStringLiteral("Seitenleiste einklappen (")), qPrintable(tip()));
        resizeTo(720);
        QCOMPARE(command(), QStringLiteral("Seitenleiste ausklappen"));
        QVERIFY2(tip().endsWith(QStringLiteral("). Im breiten Fenster klappt sie von selbst wieder auf.")), qPrintable(tip()));
        resizeTo(1100);
        click();
        QVERIFY2(tip().startsWith(QStringLiteral("Seitenleiste ausklappen (")) && tip().endsWith(QLatin1Char(')')), qPrintable(tip()));
    }

    // Die Tastatur ist nach jedem Einklappen im Terminal, wo sie auch vorher war. In der Leiste haben sie die Pfeiltasten,
    // unter Windows und Linux auch ein geklickter Knopf; hier bekommt ihn ein Element auf jedem System von Hand.
    void theKeysEndUpInTheTerminal_data()
    {
        QTest::addColumn<QString>("where");
        QTest::addColumn<QString>("how");
        for (const char *how : {"von selbst", "Befehl", "Ziehen", "von außen"}) {
            const auto row = [&](const char *name, const char *where) {
                QTest::addRow("%s, %s", name, how) << QString::fromUtf8(where) << QString::fromUtf8(how);
            };
            row("Pfeiltasten", "sidebarNavigator");
            row("Hinweis Projekt erkannt", "hintName");      // eingeklappt nicht zu sehen
            if (qstrcmp(how, "von selbst") != 0) continue;   // die übrigen Wege gehen durch dieselbe Funktion
            row("Terminal", "");
            row("Kachel", "Kachel");
        }
    }
    void theKeysEndUpInTheTerminal()
    {
        QFETCH(QString, where);
        QFETCH(QString, how);
        QQuickItem *bar = splitter()->parentItem()->childItems().first();
        m_win->requestActivate();
        if (!QTest::qWaitFor([&] { return m_win->isActive(); }, 5000))
            QSKIP("Das Fenster ist hier nicht aktiv; ohne aktives Fenster kennt Qt Quick kein Fokuselement.");
        QVERIFY(QMetaObject::invokeMethod(m_win, "focusActivePane"));
        QTRY_COMPARE(m_win->activeFocusItem(), terminal());
        if (!where.isEmpty()) {
            if (where == QStringLiteral("hintName")) bar->setProperty("proposalName", QStringLiteral("messgeraet"));
            settle();
            if (where == QStringLiteral("sidebarNavigator")) QVERIFY(QMetaObject::invokeMethod(bar, "enterNavigation"));
            else (where == QStringLiteral("Kachel") ? tile() : item(where.toLatin1().constData()))->forceActiveFocus();
            QTRY_COMPARE(m_win->activeFocusItem(), where == QStringLiteral("Kachel") ? tile() : item(where.toLatin1().constData()));
            QVERIFY(m_win->activeFocusItem()->isVisible());
        }
        if (how == QStringLiteral("von selbst")) resizeTo(720);
        else if (how == QStringLiteral("Befehl")) click();
        else if (how == QStringLiteral("Ziehen")) drag({60});
        else { m_win->setProperty("sidebarCollapsed", true); settle(); }
        QCOMPARE(shown(), kIcon);
        QTRY_COMPARE(m_win->activeFocusItem(), terminal());
        if (how == QStringLiteral("von selbst")) resizeTo(1100);
        else click();
        QVERIFY(shown() > kIcon);
        QCOMPARE(m_win->activeFocusItem(), terminal());
    }

    // Wer gerade im Suchfeld oder in einem Dialog tippt, tippt dort weiter, auch wenn vorher eine Kachel die Tastatur hatte.
    void typingElsewhereGoesOn_data()
    {
        QTest::addColumn<bool>("dialog");
        QTest::newRow("Suchfeld") << false;
        QTest::newRow("Dialog") << true;
    }
    void typingElsewhereGoesOn()
    {
        QFETCH(bool, dialog);
        m_win->requestActivate();
        if (!QTest::qWaitFor([&] { return m_win->isActive(); }, 5000))
            QSKIP("Das Fenster ist hier nicht aktiv; ohne aktives Fenster kennt Qt Quick kein Fokuselement.");
        tile()->forceActiveFocus();
        QTRY_COMPARE(m_win->activeFocusItem(), tile());
        if (dialog) {
            QQuickItem *ssh = item("tbSsh");
            QVERIFY(ssh && ssh->isVisible());
            QTest::mouseClick(m_win, Qt::LeftButton, {}, ssh->mapToScene(QPointF(ssh->width() / 2, ssh->height() / 2)).toPoint());
        } else {
            item("cmdInput")->forceActiveFocus();
        }
        QTRY_VERIFY(m_win->activeFocusItem() && m_win->activeFocusItem()->property("cursorPosition").isValid());
        QPointer<QQuickItem> field = m_win->activeFocusItem();
        const auto leave = qScopeGuard([&] { QTest::keyClick(m_win, Qt::Key_Escape); });
        const QString before = field->property("text").toString();
        QTest::keyClick(m_win, Qt::Key_A);
        QCOMPARE(field->property("text").toString(), before + QLatin1Char('a'));
        QTest::qWait(50);
        QCOMPARE(m_win->activeFocusItem(), field.data());
        // Kein einziger Wechsel: Ein Dialog holt sich die Tastatur zwar zurück, aber sie war kurz fort.
        QSignalSpy moves(m_win, &QQuickWindow::activeFocusItemChanged);
        resizeTo(720);
        QCOMPARE(shown(), kIcon);
        QTest::qWait(100);                  // focusActivePane wirkt erst im nächsten Durchlauf
        QCOMPARE(m_win->activeFocusItem(), field.data());
        QCOMPARE(moves.count(), 0);
        QTest::keyClick(m_win, Qt::Key_B);
        QCOMPARE(field->property("text").toString(), before + QStringLiteral("ab"));
        QVERIFY(!session()->ownerTyping());
    }

    // Schließt die Trefferliste, gehört die Tastatur dem Terminal (HeaderBar); klappt danach die Leiste, bleibt sie dort,
    // und jede Taste kommt genau einmal an.
    void typingInTheTerminalGoesOn()
    {
        m_win->requestActivate();
        if (!QTest::qWaitFor([&] { return m_win->isActive(); }, 5000))
            QSKIP("Das Fenster ist hier nicht aktiv; ohne aktives Fenster kennt Qt Quick kein Fokuselement.");
        tile()->forceActiveFocus();
        item("cmdInput")->forceActiveFocus();
        QTRY_VERIFY(m_win->property("paletteOpen").toBool());
        QVERIFY(QMetaObject::invokeMethod(m_win->findChild<QObject *>(QStringLiteral("cmdPopup")), "close"));
        QTRY_COMPARE(m_win->activeFocusItem(), terminal());
        QTRY_VERIFY(session()->screen()->screenText().contains(QStringLiteral("bereit>")));
        const auto typed = [this] { return session()->screen()->screenText().count(QLatin1Char('w')); };
        const auto before = typed();
        const QString field = item("cmdInput")->property("text").toString();
        QTest::keyClick(m_win, Qt::Key_W);
        QTRY_COMPARE(typed(), before + 1);
        QSignalSpy moves(m_win, &QQuickWindow::activeFocusItemChanged);
        resizeTo(720);
        QCOMPARE(shown(), kIcon);
        QTest::qWait(100);
        QCOMPARE(m_win->activeFocusItem(), terminal());
        QCOMPARE(moves.count(), 0);
        QTest::keyClick(m_win, Qt::Key_W);
        QTRY_COMPARE(typed(), before + 2);
        QTest::qWait(100);
        QCOMPARE(typed(), before + 2);
        QCOMPARE(item("cmdInput")->property("text").toString(), field);
        QTest::keyClick(m_win, Qt::Key_Backspace);
        QTest::keyClick(m_win, Qt::Key_Backspace);
        m_win->findChild<qtmux::SessionModel *>()->releaseOwnerDraft(0);
        QTRY_VERIFY(!session()->ownerTyping());
    }

    // Klappt die Leiste, während der Zeiger ruht: Das Flyout der eingeklappten Kachel schließt, von selbst wie von Hand.
    void theFlyoutClosesWhenTheBarUnfolds()
    {
        for (const bool byItself : {true, false}) {
            resizeTo(720);
            if (shown() != kIcon) click();
            QCOMPARE(shown(), kIcon);
            QObject *flyout = nullptr;
            for (QObject *o : tile()->findChildren<QObject *>()) if (o->property("prettyDir").isValid()) flyout = o;
            QVERIFY(flyout);
            QTest::mouseMove(m_win, QPoint(500, 400));
            QTest::mouseMove(m_win, tile()->mapToScene(QPointF(tile()->width() / 2, tile()->height() / 2)).toPoint());
            QTRY_VERIFY(flyout->property("opened").toBool());
            if (byItself) resizeTo(1100); else click();
            QCOMPARE(shown(), kOpen);
            QTRY_VERIFY(!flyout->property("visible").toBool());
            QTest::qWait(450);                  // auch der Zeitgeber öffnet es nicht nachträglich
            QVERIFY(!flyout->property("visible").toBool());
        }
        QTest::mouseMove(m_win, QPoint(500, 400));
    }

    // Klappt die Leiste, schließt das aus ihr geöffnete Menü, von selbst wie von Hand; die Tastatur ist danach im Terminal.
    void menusOfTheBarCloseWhenItFolds_data()
    {
        QTest::addColumn<QString>("which");
        QTest::addColumn<bool>("byItself");
        for (const char *m : {"Fenster", "Fenster mit der Tastatur", "Gruppe", "Projekt erkannt", "Art der Sitzung"})
            for (const bool byItself : {true, false}) QTest::addRow("%s, %s", m, byItself ? "von selbst" : "von Hand") << QString::fromUtf8(m) << byItself;
    }
    void menusOfTheBarCloseWhenItFolds()
    {
        QFETCH(QString, which);
        QFETCH(bool, byItself);
        QQuickItem *bar = splitter()->parentItem()->childItems().first();
        auto *windows = m_win->findChild<qtmux::WindowModel *>();
        const bool hint = which == QStringLiteral("Projekt erkannt");
        const auto tidy = qScopeGuard([&] { windows->setWindowGroup(0, QString()); bar->setProperty("proposalName", QString()); });
        if (which == QStringLiteral("Gruppe")) windows->setWindowGroup(0, QStringLiteral("Alpha"));
        if (hint) { bar->setProperty("proposalName", QStringLiteral("messgeraet")); resizeTo(720); if (shown() != kIcon) click(); QCOMPARE(shown(), kIcon); }
        settle();
        QVERIFY(QMetaObject::invokeMethod(m_win, "focusActivePane"));
        const auto center = [](QQuickItem *i) { return i->mapToScene(QPointF(i->width() / 2, i->height() / 2)).toPoint(); };
        if (which == QStringLiteral("Fenster")) QTest::mouseClick(m_win, Qt::RightButton, {}, center(tile()));
        else if (which == QStringLiteral("Fenster mit der Tastatur")) {
            QVERIFY(QMetaObject::invokeMethod(bar, "enterNavigation"));
            QVERIFY(QMetaObject::invokeMethod(bar, "navPress", Q_ARG(QVariant, int(Qt::Key_Menu)), Q_ARG(QVariant, 0), Q_ARG(QVariant, false)));
        }
        else if (which == QStringLiteral("Gruppe")) QVERIFY(QMetaObject::invokeMethod(bar, "groupMenuRequested", Q_ARG(QString, QStringLiteral("Alpha"))));
        else if (hint) QTest::mouseClick(m_win, Qt::RightButton, {}, center(item("projectHint")));
        else QVERIFY(QMetaObject::invokeMethod(bar, "typeMenuRequested", Q_ARG(QQuickItem *, tile())));
        QPointer<QObject> menu = bar->property("openMenu").value<QObject *>();
        QVERIFY(menu);
        QTRY_VERIFY(menu->property("opened").toBool());
        if (!byItself) click();
        else resizeTo(hint ? 1100 : 720);
        QVERIFY(shown() == (hint ? kOpen : kIcon));
        QTRY_VERIFY(!menu->property("visible").toBool());
        if (m_win->isActive()) QTRY_COMPARE(m_win->activeFocusItem(), terminal());
    }

    // Bilder für den Beleg, nur auf Wunsch.
    void pictures()
    {
        const QString dir = qEnvironmentVariable("QTMUX_SIDEBAR_SHOT_DIR");
        if (dir.isEmpty()) QSKIP("QTMUX_SIDEBAR_SHOT_DIR ist nicht gesetzt.");
        auto *theme = m_engine->singletonInstance<qtmux::Theme *>("QTmux", "Theme");
        QVERIFY(theme);
        const auto mode = theme->mode();
        const auto back = qScopeGuard([&] { theme->setMode(mode); });
        for (const bool dark : {false, true}) {
            theme->setMode(dark ? qtmux::Theme::Dark : qtmux::Theme::Light);
            const auto shoot = [&](const char *name) {
                settle();
                const QString file = QStringLiteral("%1/%2-%3.png").arg(dir, QLatin1String(name), QLatin1String(dark ? "dunkel" : "hell"));
                QVERIFY(m_win->grabWindow().save(file));
            };
            resizeTo(1100); shoot("1-breit-1100");
            resizeTo(845); shoot("2-noch-offen-845");
            resizeTo(844); shoot("3-eingeklappt-844");
            resizeTo(720); shoot("4-schmal-720");
            click(); shoot("5-schmal-von-hand-offen-720");
        }
    }
};

int main(int argc, char **argv)
{
    if (argc > 1 && qstrcmp(argv[1], "--test-shell") == 0) return testShell();
#ifdef Q_OS_WIN
    endChildrenWithThisProcess();
#endif
    QTEST_SET_MAIN_SOURCE_PATH
    QGuiApplication app(argc, argv);
    TestSidebarMain t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_sidebarmain.moc"
