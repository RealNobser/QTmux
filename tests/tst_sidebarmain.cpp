// Seitenleiste klappt von selbst ein (QTMUX-204), am ECHTEN Main.qml: die Tabelle „Ein- und Ausklappen“ aus
// docs/design/kleines-fenster/README.md als Folge von Breiten und Handgriffen. Die Regel selbst prüft tst_sidebarauto.
//
// Messpunkt „neue Größe am Programm“: Session::sizeChanged. Es kommt je Aufruf von ITerminalBackend::resize genau einmal,
// nach der Entprellung von 60 ms (TerminalItem). Die Animation ist hier an.

#include "AgentEventHub.h"
#include "AppController.h"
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
#include "Theme.h"
#include "UpdateBridge.h"

#include <QGuiApplication>
#include <QJSValue>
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
#include <QThread>
#include <QtQml/QQmlExtensionPlugin>

#include <cstdio>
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
    void drag(int toX)
    {
        const int y = int(splitter()->mapToScene(QPointF(0, 300)).y());
        const int from = shown() + 2;
        QTest::mousePress(m_win, Qt::LeftButton, {}, QPoint(from, y));
        for (int step = 1; step <= 10; ++step) {
            QTest::mouseMove(m_win, QPoint(from + (toX + 2 - from) * step / 10, y));
            QTest::qWait(10);
        }
        QTest::mouseRelease(m_win, Qt::LeftButton, {}, QPoint(toX + 2, y));
        settle();
    }
    /// Gespeichert ist nur die Wahl des Menschen. `Settings` schreibt verzögert.
    void savedIs(int width, bool collapsed)
    {
        const auto saved = [](const char *key) { QSettings s; s.sync(); return s.value(QString::fromLatin1(key)); };
        QTRY_COMPARE(saved("ui/sidebarWidth").toInt(), width);
        QTRY_COMPARE(saved("ui/sidebarCollapsed").toBool(), collapsed);
    }
    /// Ein wahrer Satz gleich nach der Handlung könnte der alte Stand sein: erst dem Schreiben Zeit geben.
    void savedStays(int width, bool collapsed) { QTest::qWait(600); savedIs(width, collapsed); }

private slots:
    void initTestCase()
    {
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
        savedStays(kOpen, false);
    }

    // Zeilen 3 und 4.
    void openedByHandInANarrowWindow()
    {
        resizeTo(720);
        click();
        QCOMPARE(shown(), kOpen);
        for (const int width : {740, 720, 860, 730}) { resizeTo(width); QCOMPARE(shown(), kOpen); }
        savedStays(kOpen, false);
        resizeTo(900);                      // einmal breit: Die Regel gilt neu
        resizeTo(720);
        QCOMPARE(shown(), kIcon);
        click();
        click();                            // dort geöffnet und wieder geschlossen
        QCOMPARE(shown(), kIcon);
        savedStays(kOpen, false);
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
        savedStays(kOpen, true);
        click();
        QCOMPARE(shown(), kOpen);
        savedIs(kOpen, false);
    }

    // Zeile 6, mit der Maus am Rand. Unter 140 rastet sie ein, auch von selbst eingeklappt.
    void draggedInANarrowWindow()
    {
        resizeTo(720);
        drag(100);
        QCOMPARE(shown(), kIcon);
        savedStays(kOpen, false);
        drag(200);
        QCOMPARE(shown(), 200);
        savedIs(200, false);
        resizeTo(730);
        QCOMPARE(shown(), 200);
        drag(60);                           // im schmalen Fenster geöffnet und wieder zugezogen
        QCOMPARE(shown(), kIcon);
        QVERIFY(!userCollapsed());
        resizeTo(1100);
        QVERIFY(shown() >= 180);
        drag(60);                           // im breiten: die Wahl des Menschen
        QCOMPARE(shown(), kIcon);
        QVERIFY(userCollapsed());
    }

    // Zeile 7.
    void restart_data()
    {
        QTest::addColumn<int>("window");
        QTest::addColumn<bool>("collapsed");
        QTest::addColumn<int>("sidebar");
        QTest::newRow("schmal") << 720 << false << kIcon;
        QTest::newRow("breit") << 1100 << false << 300;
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
        savedStays(300, collapsed);
        resizeTo(1100);
        QCOMPARE(shown(), collapsed ? kIcon : 300);
    }

    // Das laufende Programm bekommt je Übergang genau eine neue Größe, und es ist die endgültige.
    void theProgramSeesOneSize_data()
    {
        QTest::addColumn<int>("from");
        QTest::addColumn<int>("to");        // 0 = Klick statt neuer Breite
        QTest::newRow("klappt von selbst ein") << 845 << 844;
        QTest::newRow("klappt von selbst aus") << 884 << 885;
        QTest::newRow("grosser Sprung") << 1100 << 720;
        QTest::newRow("von Hand") << 1100 << 0;
    }
    void theProgramSeesOneSize()
    {
        QFETCH(int, from);
        QFETCH(int, to);
        if (from == 884) resizeTo(720);
        resizeTo(from);
        QTest::qWait(150);                  // die Größe des Anfangs ist angekommen
        const int before = shown();
        QSignalSpy sizes(session(), &Session::sizeChanged);
        if (to) resizeTo(to); else click();
        QTest::qWait(400);                  // eine zweite Größe käme nach der Entprellung
        QVERIFY(shown() != before);
        QCOMPARE(sizes.count(), 1);
        // Das Terminal füllt, was die Leiste übrig lässt.
        QCOMPARE(qRound(splitter()->x() + splitter()->width()), shown() + kSplitter);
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
        QQuickItem *tile = nullptr;
        QList<QQuickItem *> stack{splitter()->parentItem()};
        while (!tile && !stack.isEmpty()) {
            QQuickItem *i = stack.takeLast();
            if (i->isVisible() && i->property("windowId").isValid() && i->property("compact").toBool()) tile = i;
            stack << i->childItems();
        }
        QVERIFY(tile);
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

    // Wer im Terminal tippt, tippt dort weiter.
    void theFocusStaysInTheTerminal()
    {
        m_win->requestActivate();
        if (!QTest::qWaitFor([&] { return m_win->isActive(); }, 5000))
            QSKIP("Das Fenster ist hier nicht aktiv; ohne aktives Fenster kennt Qt Quick kein Fokuselement.");
        QVERIFY(QMetaObject::invokeMethod(m_win, "focusActivePane"));
        QQuickItem *focus = m_win->activeFocusItem();
        QVERIFY(focus && focus->inherits("qtmux::TerminalItem"));
        for (const int width : {720, 1100}) { resizeTo(width); QCOMPARE(m_win->activeFocusItem(), focus); }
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

/// Die „Shell“: dieses Programm mit `--test-shell`. Sie tut nichts und endet spätestens nach drei Minuten von selbst.
/// Sie hält keine Ausgabe offen: Unter Windows wäre es die Pipe von ctest.
int main(int argc, char **argv)
{
    if (argc > 1 && qstrcmp(argv[1], "--test-shell") == 0) {
        std::fclose(stdout);
        std::fclose(stderr);
        QThread::sleep(170);
        return 0;
    }
    QTEST_SET_MAIN_SOURCE_PATH
    QGuiApplication app(argc, argv);
    TestSidebarMain t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_sidebarmain.moc"
