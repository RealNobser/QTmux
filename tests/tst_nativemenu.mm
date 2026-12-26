// Das native Menü unter macOS (QTMUX-225), am ECHTEN Main.qml und aus NSApp.mainMenu gelesen, also dort, wo der Mensch es sieht.
// Qt verschiebt Einträge, die es am Text erkennt, ins Programm-Menü; „Übersicht“ hielt es für „Über“.
//
// Nichts davon ist zu sehen: Das Hauptfenster bleibt unsichtbar, und den Fokus erfährt nur Qt, nicht das System.

#include "UnseenMain.h"

#include <QtQml/QQmlExtensionPlugin>
#include <qpa/qwindowsysteminterface.h>

#import <AppKit/AppKit.h>

Q_IMPORT_QML_PLUGIN(QTmuxPlugin)

namespace {

NSMenu *appMenu() { return [NSApp.mainMenu itemAtIndex:0].submenu; }
/// Das Menü, in dem ein Eintrag stehen muss. Der Titel in der Leiste folgt der Sprache.
NSMenu *menuCalled(const QString &title)
{
    for (NSMenuItem *i in NSApp.mainMenu.itemArray)
        if (QString::fromNSString(i.submenu.title) == title) return i.submenu;
    return nil;
}

/// Was in einem Menü zu sehen ist, ohne Trenner.
QStringList shown(NSMenu *menu)
{
    QStringList out;
    for (NSMenuItem *i in menu.itemArray)
        if (!i.hidden && !i.separatorItem) out << QString::fromNSString(i.title);
    return out;
}

NSMenuItem *entry(NSMenu *menu, const QString &title)
{
    for (NSMenuItem *i in menu.itemArray)
        if (!i.hidden && QString::fromNSString(i.title) == title) return i;
    return nil;
}

/// Wie ein Klick auf den Eintrag: Vor dem Zeigen prüft AppKit, was wählbar ist.
bool choose(NSMenu *menu, const QString &title)
{
    [menu update];
    NSMenuItem *i = entry(menu, title);
    return i && i.enabled && [NSApp sendAction:i.action to:i.target from:i];
}

} // namespace

class TestNativeMenu : public QObject {
    Q_OBJECT
    UnseenMain m_main;

    void start(const QString &lang)
    {
        m_main.start(lang);
        if (QTest::currentTestFailed()) return;
        m_main.win->create();
        QWindowSystemInterface::handleFocusWindowChanged<QWindowSystemInterface::SynchronousDelivery>(m_main.win);
        QCOMPARE(QGuiApplication::focusWindow(), m_main.win);
        QTRY_VERIFY(NSApp.mainMenu.numberOfItems >= 8);
    }
    void trigger(const char *action)
    {
        QVERIFY2(m_main.named(action), action);
        QVERIFY(QMetaObject::invokeMethod(m_main.named(action), "trigger"));
    }
    /// „Übersicht“ genau einmal unter „Ansicht“, und das Programm-Menü mit seinen drei Einträgen.
    void menusAreRight(const QString &lang)
    {
        const bool de = lang == QLatin1String("de");
        const QString overview = de ? QStringLiteral("Übersicht") : QStringLiteral("Overview");
        // Qt gleicht das native Menü verzögert ab.
        QTRY_VERIFY2(menuCalled(de ? QStringLiteral("Ansicht") : QStringLiteral("View")), qPrintable(lang));
        const auto view = [&] { return shown(menuCalled(de ? QStringLiteral("Ansicht") : QStringLiteral("View"))); };
        QTRY_VERIFY2(view().count(overview) == 1, qPrintable(view().join(QStringLiteral(" | "))));
        // Titel im Programm-Menü macht Qt selbst, mit dem Namen des Programms. Gefragt ist, welcher Platz belegt ist.
        const QStringList app = shown(appMenu());
        QVERIFY2(app.size() == 7 && app.first().contains(QStringLiteral("test_nativemenu")), qPrintable(app.join(QStringLiteral(" | "))));
        QVERIFY2(!app.contains(overview), qPrintable(app.join(QStringLiteral(" | "))));
    }
    bool open(const char *dialog) const { return m_main.named(dialog)->property("visible").toBool(); }

private slots:
    void initTestCase()
    {
        QCOMPARE(QGuiApplication::platformName(), QStringLiteral("cocoa"));
        m_main.prepare(QStringLiteral("QTmux-nativemenu"));
    }
    void cleanup()
    {
        if (m_main.win) QVERIFY(!m_main.win->isVisible());
        m_main.stop();
    }

    void overviewStaysInTheViewMenu_data()
    {
        QTest::addColumn<QString>("lang");
        QTest::newRow("de") << "de";
        QTest::newRow("en") << "en";
    }
    void overviewStaysInTheViewMenu()
    {
        QFETCH(QString, lang);
        const QString other = lang == QLatin1String("de") ? QStringLiteral("en") : QStringLiteral("de");
#define STEP(what) do { what; if (QTest::currentTestFailed()) return; } while (false)
        STEP(start(lang));
        STEP(menusAreRight(lang));
        for (const char *action : {"actOverview", "actOverview", "actToggleSidebar", "actToggleStatusBar"}) {
            STEP(trigger(action));
            STEP(menusAreRight(lang));
        }
        // Ein Projekt und eine Familie dazu.
        qtmux::hierarchy::Project p;
        p.id = QStringLiteral("p1");
        p.name = QStringLiteral("Wetterstation");
        STEP(QVERIFY(qtmux::HierarchyStore::instance()->upsertProject(p)));
        STEP(QVERIFY(qtmux::HierarchyStore::instance()->upsertFamily({QStringLiteral("f1"), QStringLiteral("Familie")})));
        STEP(menusAreRight(lang));
        STEP(m_main.app->setLanguage(other));
        STEP(menusAreRight(other));
        STEP(m_main.app->setLanguage(lang));
        STEP(menusAreRight(lang));
    }

    // Jeder Eintrag löst aus, was er sagt.
    void everyEntryDoesWhatItSays_data() { overviewStaysInTheViewMenu_data(); }
    void everyEntryDoesWhatItSays()
    {
        QFETCH(QString, lang);
        const bool de = lang == QLatin1String("de");
        STEP(start(lang));
        STEP(menusAreRight(lang));
        for (int round = 0; round < 2; ++round) {   // frisch und nach dem Weg durch die Übersicht
            const QStringList app = shown(appMenu());
            QVERIFY(!open("aboutDialog"));
            QVERIFY(choose(appMenu(), app.at(0)));
            QTRY_VERIFY(open("aboutDialog"));
            QVERIFY(!m_main.win->property("overviewVisible").toBool());
            QVERIFY(QMetaObject::invokeMethod(m_main.named("aboutDialog"), "close"));
            QTRY_VERIFY(!open("aboutDialog"));

            m_main.win->setProperty("confirmQuit", true);
            QTRY_VERIFY(m_main.win->findChild<qtmux::SessionModel *>()->count() > 0);
            QVERIFY(choose(appMenu(), app.last()));
            QTRY_VERIFY(open("quitConfirmDialog"));
            QVERIFY(QMetaObject::invokeMethod(m_main.named("quitConfirmDialog"), "close"));
            QTRY_VERIFY(!open("quitConfirmDialog"));

            // Die Einstellungen sind ein eigenes Fenster: ganz durchsichtig, damit nichts davon zu sehen ist.
            auto *prefs = qobject_cast<QWindow *>(m_main.named("prefs"));
            QVERIFY(prefs);
            prefs->setOpacity(0);
            QVERIFY(choose(appMenu(), app.at(1)));
            QTRY_VERIFY(prefs->isVisible());
            prefs->close();
            QTRY_VERIFY(!prefs->isVisible());
            QWindowSystemInterface::handleFocusWindowChanged<QWindowSystemInterface::SynchronousDelivery>(m_main.win);

            for (const bool visible : {true, false}) {
                QVERIFY(choose(menuCalled(de ? QStringLiteral("Ansicht") : QStringLiteral("View")),
                               de ? QStringLiteral("Übersicht") : QStringLiteral("Overview")));
                QTRY_COMPARE(m_main.win->property("overviewVisible").toBool(), visible);
            }
            STEP(menusAreRight(lang));
        }
    }
};

int main(int argc, char **argv)
{
    if (argc > 1 && qstrcmp(argv[1], "--test-shell") == 0) return testShell();
    QTEST_SET_MAIN_SOURCE_PATH
    QGuiApplication app(argc, argv);
    TestNativeMenu t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_nativemenu.moc"
