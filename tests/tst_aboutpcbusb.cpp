// QTMUX-260, am ECHTEN Main.qml: „Über QTmux“ nennt MacCAN als Quelle der Bibliothek PCBUSB, wenn das CAN-Plugin geladen
// ist oder die Bibliothek im Bündel liegt (nur macOS), und der Link öffnet genau eine Adresse. Den Browser ersetzt ein eigener Empfänger, es öffnet sich nichts.
#include "AppController.h"
#include "PluginHost.h"
#include "SceneStill.h"
#include "Theme.h"
#include "UiTestEnv.h"
#include "UnseenMain.h"

#include <QDesktopServices>
#include <QStyleHints>
#include <QtQml/QQmlExtensionPlugin>

Q_IMPORT_QML_PLUGIN(QTmuxPlugin)

using namespace qtmux;

#ifdef Q_OS_MACOS
static constexpr bool kMac = true;
#else
static constexpr bool kMac = false;
#endif

class TestAboutPcbusb : public QObject {
    Q_OBJECT
    UnseenMain m_main;
    QList<QUrl> m_opened;
    QTemporaryDir m_frameworks;   // steht für Contents/Frameworks
    QString library() const { return m_frameworks.filePath(QStringLiteral("libPCBUSB.0.13.dylib")); }

    /// Ausgeschrieben, nicht aus App.pcbusbUrl, ebenso die Version in den Sätzen: Die Adresse ist die Zusage an den Rechteinhaber.
    const QString m_url = QStringLiteral("https://github.com/mac-can/PCBUSB-Library/releases/tag/v0.13");

    static QQuickItem *itemNamed(QQuickItem *root, const QString &name)
    {
        if (!root) return nullptr;
        if (root->objectName() == name) return root;
        for (QQuickItem *c : root->childItems())
            if (QQuickItem *hit = itemNamed(c, name)) return hit;
        return nullptr;
    }
    QQuickItem *part(const char *name) const { return itemNamed(m_main.win->contentItem(), QString::fromLatin1(name)); }
    QObject *dialog() const { return m_main.named("aboutDialog"); }
    static void loadStandIn()
    {
        if (PluginHost::instance().pluginCount() == 0)
            QCOMPARE(PluginHost::instance().loadFile(QStringLiteral(QTMUX_STANDIN_PLUGIN)), QStringLiteral("macpcan"));
    }
    void openAbout(const QString &lang)
    {
        m_main.start(lang);
        if (QTest::currentTestFailed()) return;
        m_main.win->resize(900, 600);
        m_main.win->show();
        QVERIFY(QTest::qWaitForWindowExposed(m_main.win));
        QVERIFY(QMetaObject::invokeMethod(dialog(), "open"));
        QTRY_VERIFY(dialog()->property("opened").toBool());
    }

private slots:
    void browse(const QUrl &url) { m_opened << url; }

    void initTestCase()
    {
        m_main.prepare(QStringLiteral("QTmux-Test-aboutpcbusb-%1").arg(QCoreApplication::applicationPid()));
        QCOMPARE(AppController::frameworksDir(), QDir::cleanPath(QCoreApplication::applicationDirPath() + QStringLiteral("/../Frameworks")));
        QVERIFY(m_frameworks.isValid());
        AppController::setFrameworksDirOverride(m_frameworks.path());
        QDesktopServices::setUrlHandler(QStringLiteral("https"), this, "browse");
    }
    void cleanup() { m_main.stop(); }
    void cleanupTestCase() { QDesktopServices::unsetUrlHandler(QStringLiteral("https")); }

    // Zuerst: Ein geladenes Plugin bleibt bis zum Ende des Programms.
    void withNeitherNothingIsSaid()
    {
        QCOMPARE(PluginHost::instance().pluginCount(), 0);
        openAbout(QStringLiteral("de"));
        if (QTest::currentTestFailed()) return;
        QVERIFY(part("aboutPcbusb"));
        QVERIFY(!part("aboutPcbusb")->isVisible());
        QVERIFY(!part("pcbusbLink")->isVisible());
    }

    // Die Bibliothek liegt im Bündel, das Plugin lädt nicht: Der Hinweis steht trotzdem da.
    void theLibraryAloneIsEnough()
    {
        QCOMPARE(PluginHost::instance().pluginCount(), 0);
        QFile f(library());
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.close();
        openAbout(QStringLiteral("de"));
        QVERIFY(QFile::remove(library()));
        if (QTest::currentTestFailed()) return;
        QCOMPARE(part("aboutPcbusb")->isVisible(), kMac);
        QCOMPARE(part("pcbusbLink")->isVisible(), kMac);
    }

    void withThePluginTheSourceIsNamed_data()
    {
        QTest::addColumn<QString>("line");
        QTest::newRow("de") << QStringLiteral("CAN-Anbindung: Bibliothek PCBUSB 0.13 von MacCAN (UV Software)");
        QTest::newRow("en") << QStringLiteral("CAN connection: PCBUSB 0.13 library from MacCAN (UV Software)");
    }
    void withThePluginTheSourceIsNamed()
    {
        QFETCH(QString, line);
        loadStandIn();
        if (QTest::currentTestFailed()) return;
        QVERIFY(!QFile::exists(library()));
        const QString lang = QString::fromLatin1(QTest::currentDataTag());
        openAbout(lang);
        if (QTest::currentTestFailed()) return;
        QCOMPARE(part("aboutPcbusb")->isVisible(), kMac);
        if (!kMac) return;
        QCOMPARE(part("pcbusbLine")->property("text").toString(), line);
        QCOMPARE(part("pcbusbLink")->property("text").toString(), m_url);

        // Beides steht ganz da, innerhalb des Dialogs.
        auto *content = dialog()->property("contentItem").value<QQuickItem *>();
        const QRectF area = content->mapRectToScene(QRectF(0, 0, content->width(), content->height()));
        for (const char *name : {"pcbusbLine", "pcbusbLink"}) {
            QQuickItem *t = part(name);
            QVERIFY2(t->property("contentWidth").toReal() <= t->width() + 0.5, name);
            QVERIFY2(t->property("contentHeight").toReal() <= t->height() + 0.5, name);
            QVERIFY2(area.adjusted(-0.5, -0.5, 0.5, 0.5).contains(t->mapRectToScene(QRectF(0, 0, t->width(), t->height()))), name);
        }
        const QString dir = qEnvironmentVariable("QTMUX_ABOUT_SHOT_DIR");
        if (!dir.isEmpty()) {
            Theme *theme = qmlEngine(m_main.win)->singletonInstance<Theme *>("QTmux", "Theme");
            for (const Theme::Mode m : {Theme::Light, Theme::Dark}) {
                theme->setMode(m);
                QVERIFY(sceneStill(m_main.win));
                QVERIFY(m_main.win->grabWindow().save(QStringLiteral("%1/about-%2-%3.png").arg(dir, lang,
                        m == Theme::Light ? QStringLiteral("hell") : QStringLiteral("dunkel"))));
            }
        }
    }

    void theLinkOpensExactlyThatPage()
    {
        if (!kMac) QSKIP("Den Hinweis gibt es nur unter macOS.");
        loadStandIn();
        if (QTest::currentTestFailed()) return;
        openAbout(QStringLiteral("de"));
        if (QTest::currentTestFailed()) return;
        QQuickItem *link = part("pcbusbLink");
        QVERIFY(link && link->isVisible());
        m_opened.clear();
        // Ein Doppelklick ist ein Klick und noch einer: Die Seite öffnet sich einmal.
        QTest::mouseDClick(m_main.win, Qt::LeftButton, {}, link->mapToScene(QPointF(20, link->height() / 4)).toPoint());
        QTRY_VERIFY(!m_opened.isEmpty());
        QTest::qWait(50);
        QCOMPARE(m_opened, QList<QUrl>{QUrl(m_url)});

        // Mit Tab erreichbar; Enter und Leertaste öffnen die Seite, und der Dialog bleibt offen.
        const Qt::TabFocusBehavior was = QGuiApplication::styleHints()->tabFocusBehavior();
        QGuiApplication::styleHints()->setTabFocusBehavior(Qt::TabFocusAllControls);
        const auto back = qScopeGuard([&] { QGuiApplication::styleHints()->setTabFocusBehavior(was); });
        for (int i = 0; i < 10 && !link->hasActiveFocus(); ++i) QTest::keyClick(m_main.win, Qt::Key_Tab);
        QVERIFY(link->hasActiveFocus());
        for (const Qt::Key key : {Qt::Key_Return, Qt::Key_Enter, Qt::Key_Space}) {
            m_opened.clear();
            QTest::keyClick(m_main.win, key);
            QTRY_COMPARE(m_opened, QList<QUrl>{QUrl(m_url)});
            QVERIFY(dialog()->property("opened").toBool());
        }
        // Gehalten zählt die Taste einmal.
        m_opened.clear();
        QKeyEvent held(QEvent::KeyPress, Qt::Key_Return, {}, QString(), true);
        QCoreApplication::sendEvent(m_main.win, &held);
        QCoreApplication::processEvents();
        QVERIFY(m_opened.isEmpty());
        QVERIFY(dialog()->property("opened").toBool());

        // Beim nächsten Öffnen liegt der Fokus nicht mehr auf dem Link: Enter schließt den Dialog wie bisher.
        QTest::keyClick(m_main.win, Qt::Key_Escape);
        QTRY_VERIFY(!dialog()->property("visible").toBool());
        QVERIFY(QMetaObject::invokeMethod(dialog(), "open"));
        QTRY_VERIFY(dialog()->property("opened").toBool());
        QVERIFY(!link->hasActiveFocus());
        QTest::keyClick(m_main.win, Qt::Key_Return);
        QTRY_VERIFY(!dialog()->property("visible").toBool());
        QVERIFY(m_opened.isEmpty());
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
    TestAboutPcbusb t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_aboutpcbusb.moc"
