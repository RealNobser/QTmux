// QTMUX-254, am ECHTEN Main.qml: Kann QTmux nicht erkennen, ob die Anmeldung vorbei ist (Windows), warten die Startzeilen einer
// SSH-Sitzung, und der Mensch schickt sie mit einem Knopf. `ssh` ist ein Skript im Testordner, es verbindet sich mit nichts.
#include "SceneStill.h"
#include "Session.h"
#include "SessionModel.h"
#include "Theme.h"
#include "UiTestEnv.h"
#include "UnseenMain.h"

#include <QDir>
#include <QFile>
#include <QQmlExpression>
#include <QtQml/QQmlExtensionPlugin>

Q_IMPORT_QML_PLUGIN(QTmuxPlugin)

using namespace qtmux;

class TestLoginHeld : public QObject {
    Q_OBJECT
    UnseenMain m_main;
    QTemporaryDir m_dir;

    static QQuickItem *itemNamed(QQuickItem *root, const QString &name)
    {
        if (!root || !root->isVisible()) return nullptr;
        if (root->objectName() == name) return root;
        for (QQuickItem *c : root->childItems())
            if (QQuickItem *hit = itemNamed(c, name)) return hit;
        return nullptr;
    }
    QQuickItem *part(const char *name) const { return itemNamed(m_main.win->contentItem(), QString::fromLatin1(name)); }
    void shot(const QString &name)
    {
        const QString d = qEnvironmentVariable("QTMUX_FIX_SHOT_DIR");
        if (d.isEmpty()) return;
        Theme *t = qmlEngine(m_main.win)->singletonInstance<Theme *>("QTmux", "Theme");
        for (const Theme::Mode m : {Theme::Light, Theme::Dark}) {
            t->setMode(m);
            QVERIFY(sceneStill(m_main.win) && m_main.win->grabWindow().save(d + u'/' + name + (m == Theme::Light ? u"-hell.png" : u"-dunkel.png")));
        }
    }

private slots:
    void initTestCase()
    {
#ifndef Q_OS_UNIX
        QSKIP("Das nachgestellte ssh ist ein Shell-Skript.");
#endif
        QFile f(m_dir.filePath(QStringLiteral("ssh")));
        QVERIFY(f.open(QIODevice::WriteOnly) && f.write("#!/bin/sh\nprintf \"me@a.example.org's password: \"\nexec cat -v\n") > 0);
        f.close();
        QVERIFY(f.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        qputenv("PATH", QFile::encodeName(m_dir.path()) + ':' + qgetenv("PATH"));
        m_main.prepare(QStringLiteral("QTmux-Test-loginheld-%1").arg(QCoreApplication::applicationPid()));
    }
    void cleanup() { m_main.stop(); }

    void theHumanSendsTheLines_data()
    {
        QTest::addColumn<QString>("lang");
        QTest::addColumn<int>("width");
        QTest::newRow("de") << "de" << 1000;
        QTest::newRow("en, schmal") << "en" << 420;
    }
    void theHumanSendsTheLines()
    {
        QFETCH(QString, lang);
        QFETCH(int, width);
        m_main.start(lang);
        if (QTest::currentTestFailed()) return;
        m_main.win->resize(width, 600);
        m_main.win->show();
        QVERIFY(QTest::qWaitForWindowExposed(m_main.win));
        auto *model = m_main.win->findChild<SessionModel *>();
        QVERIFY(model);
        QTRY_COMPARE(model->count(), 1);
        QQmlExpression e(qmlContext(m_main.win), m_main.win, QStringLiteral("connectProfile({name: 'x', type: 1, host: 'a.example.org', port: 22, loginScript: 'make'})"));
        e.evaluate();
        QVERIFY2(!e.hasError(), qPrintable(e.error().toString()));
        QTRY_COMPARE(model->count(), 2);
        Session *s = model->sessions().last();
        QCOMPARE(s->type(), Session::Type::Ssh);
        s->setTerminalModeForTest(Pty::Mode::Unknown);
        QTRY_VERIFY(part("loginHeld"));
        QTest::qWait(1000);
        QVERIFY2(s->screenText().contains(QStringLiteral("password")) && !s->screenText().contains(QStringLiteral("make")), qPrintable(s->screenText()));
        shot(QStringLiteral("startzeilen-warten-") + lang);
        QQuickItem *focus = m_main.win->activeFocusItem(), *b = part("loginHeldSend");
        QVERIFY(b);
        QTest::mouseClick(m_main.win, Qt::LeftButton, {}, b->mapToScene(QPointF(b->width() / 2, b->height() / 2)).toPoint());
        QTRY_VERIFY2(s->screenText().contains(QStringLiteral("make")), qPrintable(s->screenText()));
        QTRY_VERIFY(!part("loginHeld"));
        QCOMPARE(m_main.win->activeFocusItem(), focus);   // weitertippen geht im Terminal
    }

    void theHumanLearnsIt_data() { theHumanSendsTheLines_data(); }
    // Am Pane und im Profil steht, wann man das Passwort selbst eingibt.
    void theHumanLearnsIt()
    {
        QFETCH(QString, lang);
        QFETCH(int, width);
        m_main.start(lang);
        if (QTest::currentTestFailed()) return;
        m_main.win->resize(width, 700);
        m_main.win->show();
        QVERIFY(QTest::qWaitForWindowExposed(m_main.win));
        auto *model = m_main.win->findChild<SessionModel *>();
        QTRY_COMPARE(model->count(), 1);
        const auto run = [&](const QString &js) {
            QQmlExpression e(qmlContext(m_main.win), m_main.win, js);
            e.evaluate();
            QVERIFY2(!e.hasError(), qPrintable(e.error().toString()));
        };
        run(QStringLiteral("openWindowWithSession(sessions.createSshSession('a.example.org', 22, '', '', 'make', 'nur-ein-test'), '')"));
        if (QTest::currentTestFailed()) return;
        QTRY_COMPARE(model->count(), 2);
        Session *s = model->sessions().last();
        s->setTerminalModeForTest(Pty::Mode::Unknown);
        QTRY_VERIFY(part("passwordByHand") && part("loginHeld"));
        QCOMPARE(s->passwordByHand(), Session::ByHand::Windows);
        QQuickItem *hint = part("passwordByHand"), *held = part("loginHeld");
        QVERIFY(hint->y() + hint->height() <= held->y());   // beide lesbar
        shot(QStringLiteral("passwort-selbst-") + lang);
        s->writeFromUser("x");
        QTRY_VERIFY(!part("passwordByHand"));

        for (const bool windows : {false, true}) {
            run(QStringLiteral("profileEditDialog.onWindows = %1; profileEditDialog.openEdit({name: 'x', type: 1, host: 'a.example.org', passwordSecret: 'x'})").arg(windows ? "true" : "false"));
            if (QTest::currentTestFailed()) return;
            QQmlExpression e(qmlContext(m_main.win), m_main.win, QStringLiteral("profileEditDialog"));
            QObject *dialog = e.evaluate().value<QObject *>();
            QVERIFY(dialog);
            QTRY_VERIFY(dialog->property("opened").toBool());
            QQuickItem *rule = itemNamed(dialog->property("contentItem").value<QQuickItem *>(), QStringLiteral("passwordRule"));
            QVERIFY(rule);
            QCOMPARE(rule->property("text").toString().contains(QStringLiteral("Windows")), windows);
            QVERIFY(rule->property("contentHeight").toReal() <= rule->height() + 0.5);
            QQuickItem *lines = itemNamed(dialog->property("contentItem").value<QQuickItem *>(), QStringLiteral("loginScriptRule"));
            QVERIFY(lines);
            QTRY_VERIFY2(lines->property("contentHeight").toReal() <= lines->height() + 0.5, qPrintable(QStringLiteral("%1 > %2").arg(lines->property("contentHeight").toReal()).arg(lines->height())));
            QCOMPARE(lines->property("text").toString().contains(lang == u"de" ? u"Shell-Integration" : u"shell integration"), windows);
            shot(QStringLiteral("profil-passwort-%1-%2").arg(windows ? "windows" : "sonst", lang));
            QMetaObject::invokeMethod(dialog, "close");
            QTRY_VERIFY(!dialog->property("visible").toBool());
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
    qputenv("QTMUX_NO_GPU", "1");
    qputenv("QTMUX_REDUCE_MOTION", "1");
    QGuiApplication app(argc, argv);
    qtmux_test::applyWideFontIfAsked();
    TestLoginHeld t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_loginheld.moc"
