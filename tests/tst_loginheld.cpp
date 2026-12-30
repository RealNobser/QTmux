// QTMUX-254, am ECHTEN Main.qml: Kann QTmux nicht erkennen, ob die Anmeldung vorbei ist (Windows), warten die Startzeilen einer
// SSH-Sitzung, und der Mensch schickt sie mit einem Knopf. `ssh` ist ein Skript im Testordner, es verbindet sich mit nichts.
// Unter Windows läuft nur `theButton`, der ohne Programm auskommt.
#include "SceneStill.h"
#include "Session.h"
#include "SessionModel.h"
#include "Theme.h"
#include "UiTestEnv.h"
#include "UnseenMain.h"
#include "WireBackend.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QQmlExpression>
#include <QRegularExpression>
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
    QVariant js(const QString &code) const
    {
        QQmlExpression e(qmlContext(m_main.win), m_main.win, code);
        const QVariant v = e.evaluate();
        if (e.hasError()) QTest::qFail(qPrintable(e.error().toString()), __FILE__, __LINE__);
        return v;
    }
    static QRectF inScene(const QQuickItem *i) { return i->mapRectToScene(QRectF(0, 0, i->width(), i->height())); }
    static void texts(QQuickItem *root, QList<QQuickItem *> &out)
    {
        if (!root->isVisible()) return;
        if (root->inherits("QQuickText") && !root->property("text").toString().isEmpty()) out << root;
        for (QQuickItem *c : root->childItems()) texts(c, out);
    }
    /// Was an diesem Text fehlt; leer: Er steht ganz da und ganz in `area`.
    static QString cut(QQuickItem *t, const QRectF &area)
    {
        const QRectF r = inScene(t);
        if (t->property("truncated").toBool()) return QStringLiteral("mit … gekürzt");
        if (t->property("contentHeight").toReal() > t->height() + 0.5) return QStringLiteral("unten abgeschnitten");
        if (t->property("contentWidth").toReal() > t->width() + 0.5) return QStringLiteral("rechts abgeschnitten");
        if (!area.adjusted(-0.5, -0.5, 0.5, 0.5).contains(r)) return QStringLiteral("ragt hinaus: %1 bis %2 von %3 bis %4").arg(r.top()).arg(r.bottom()).arg(area.top()).arg(area.bottom());
        return {};
    }
    /// Jeder Satz, den der SFTP-Browser melden kann, aus dem Quelltext: Ein neuer ist von selbst dabei.
    static QStringList sftpSentences()
    {
        QFile f(QStringLiteral(QTMUX_SOURCE_DIR "/src/viewmodels/SftpClient.cpp"));
        if (!f.open(QIODevice::ReadOnly)) return {};
        QStringList out;
        static const QRegularExpression tr(QStringLiteral("(fail|error|return|transferFinished)\\W[^\\n]*?\\btr\\(\"([^\"]+)\"\\)"));
        for (auto it = tr.globalMatch(QString::fromUtf8(f.readAll())); it.hasNext();) out << it.next().captured(2);
        return out;
    }
    void openAt(const QString &lang, const QSize &size)
    {
        m_main.start(lang);
        if (QTest::currentTestFailed()) return;
        m_main.win->setMinimumSize({140, 90});
        m_main.win->resize(size);
        m_main.win->show();
        QVERIFY(QTest::qWaitForWindowExposed(m_main.win));
        QTRY_COMPARE(m_main.win->contentItem()->size().toSize(), size);
        QTRY_COMPARE(m_main.win->findChild<SessionModel *>()->count(), 1);
    }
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
        m_main.prepare(QStringLiteral("QTmux-Test-loginheld-%1").arg(QCoreApplication::applicationPid()));
#ifdef Q_OS_UNIX
        QFile f(m_dir.filePath(QStringLiteral("ssh")));
        QVERIFY(f.open(QIODevice::WriteOnly) && f.write("#!/bin/sh\nprintf \"me@a.example.org's password: \"\nexec cat -v\n") > 0);
        f.close();
        QVERIFY(f.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        qputenv("PATH", QFile::encodeName(m_dir.path()) + ':' + qgetenv("PATH"));
#endif
    }
    void init()
    {
#ifndef Q_OS_UNIX
        if (qstrcmp(QTest::currentTestFunction(), "theButton") != 0) QSKIP("Das nachgestellte ssh ist ein Shell-Skript.");
#endif
    }
    void cleanup() { m_main.stop(); }

    // Hinweis und Knopf am Pane, auf jedem System: Ein Klick schickt die Startzeilen genau einmal, das Passwort nie.
    void theButton()
    {
        m_main.start(QStringLiteral("de"));
        if (QTest::currentTestFailed()) return;
        m_main.win->resize(1000, 600);
        m_main.win->show();
        QVERIFY(QTest::qWaitForWindowExposed(m_main.win));
        auto *model = m_main.win->findChild<SessionModel *>();
        QVERIFY(model);
        QTRY_COMPARE(model->count(), 1);
        Session *s = model->sessions().first();
        auto *b = new WireBackend;
        s->setLoginScript(QStringLiteral("make"));
        s->setSshPassword(QStringLiteral("tresor"));
        s->attachBackend(b, Session::Type::Ssh, 80, 24);
        s->start(80, 24);
        QVERIFY(!part("loginHeld") && !part("passwordByHand"));
        emit b->dataReceived("me@a.example.org's password: ");
        QTRY_VERIFY(part("loginHeld") && part("passwordByHand"));
        QVERIFY(sceneStill(m_main.win));
        QTest::qWait(1000);
        QCOMPARE(b->written, QByteArray());
        QQuickItem *send = part("loginHeldSend");
        QVERIFY(send);
        const QPoint at = inScene(send).center().toPoint();
        QTest::mouseClick(m_main.win, Qt::LeftButton, {}, at);
        QTRY_VERIFY(!part("loginHeld"));
        QCOMPARE(b->written, QByteArray("make\r"));
        QTest::mouseClick(m_main.win, Qt::LeftButton, {}, at);   // der Knopf ist fort
        QTest::qWait(1000);
        QCOMPARE(b->written, QByteArray("make\r"));
    }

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

    void sizes_data()
    {
        QTest::addColumn<QString>("lang");
        QTest::addColumn<QSize>("size");
        for (const char *lang : {"de", "en"}) {
            QTest::addRow("%s, kleinstes Fenster", lang) << lang << QSize(720, 620);
            QTest::addRow("%s, schmal", lang) << lang << QSize(420, 620);
            QTest::addRow("%s, 1280 × 800 bei 200 %%", lang) << lang << QSize(640, 370);   // was Menüleiste und Rahmen lassen
        }
    }
    // Ein Satz, der sagt, was hilft, steht im SFTP-Dialog ganz da, und kein Knopf wandert.
    void sftpSaysItWhole_data() { sizes_data(); }
    void sftpSaysItWhole()
    {
        QFETCH(QString, lang);
        QFETCH(QSize, size);
        const QStringList sentences = sftpSentences();
        QVERIFY2(sentences.size() >= 15, qPrintable(sentences.join(u'\n')));
        openAt(lang, size);
        if (QTest::currentTestFailed()) return;
        QFile sftp(m_dir.filePath(QStringLiteral("sftp")));   // nennt einen geänderten Schlüssel, sobald `go` da ist
        QVERIFY(sftp.open(QIODevice::WriteOnly | QIODevice::Truncate));
        const QString go = m_dir.filePath(QStringLiteral("go"));
        QFile::remove(go);
        sftp.write(QStringLiteral("#!/bin/sh\nwhile [ ! -e '%1' ]; do sleep 0.1; done\necho 'WARNING: REMOTE HOST IDENTIFICATION HAS CHANGED!'\nexit 255\n").arg(go).toUtf8());
        sftp.close();
        QVERIFY(sftp.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

        js(QStringLiteral("openSftp({type: 1, host: 'ein-rechner.abteilung.example.org', user: 'me'})"));
        auto *dialog = js(QStringLiteral("sftpDialog")).value<QObject *>();
        QVERIFY(dialog);
        QTRY_VERIFY(dialog->property("opened").toBool());
        QVERIFY(sceneStill(m_main.win));
        QQuickItem *button = part("sftpDownload"), *state = part("sftpStatus");
        QVERIFY(button && state && !part("sftpNote"));
        QVERIFY(state->property("text").toString().contains(QStringLiteral("ein-rechner")));
        const QRectF at = inScene(button), window(QPointF(0, 0), QSizeF(size));
        QVERIFY(window.contains(at));

        QStringList bad;
        const auto check = [&](const QString &text, const QString &level) {
            if (!QTest::qWaitFor([&] { return part("sftpNote") != nullptr; }) || !sceneStill(m_main.win)) { bad << text + QStringLiteral(": kein Hinweis"); return; }
            QQuickItem *note = part("sftpNote");
            QList<QQuickItem *> shown;
            texts(note, shown);
            if (shown.size() != 1 || shown.first()->property("text").toString() != text) { bad << text + QStringLiteral(": steht nicht da"); return; }
            if (shown.first()->property("textFormat").toInt() != 0) bad << text + QStringLiteral(": kein reiner Text");
            // Ohne echte Schriften sind die Zeichen viel breiter: Dann darf der Satz rollen.
            if (!note->property("interactive").toBool() || qtmux_test::realFonts())
                if (const QString why = cut(shown.first(), inScene(note) & window); !why.isEmpty()) bad << text + QStringLiteral(": ") + why;
            if (inScene(note).bottom() > at.top()) bad << text + QStringLiteral(": liegt über den Knöpfen");
            if (inScene(button) != at) bad << text + QStringLiteral(": der Knopf ist gewandert");
            QQuickItem *box = shown.first();
            while (box && !box->property("level").isValid()) box = box->parentItem();
            if (!box || box->property("level").toString() != level) bad << text + QStringLiteral(": falsche Stufe");
        };
        // Der echte Weg für die Warnung, die übrigen Sätze über dasselbe Signal.
        QFile g(go);
        QVERIFY(g.open(QIODevice::WriteOnly));
        g.close();
        QTRY_VERIFY(js(QStringLiteral("sftpClient.keyAlarm")).toBool());
        QVERIFY(js(QStringLiteral("sftpDialog.lastError")).toString().contains(QStringLiteral("ein-rechner")));
        check(js(QStringLiteral("sftpDialog.lastError")).toString(), QStringLiteral("severe"));
        shot(QStringLiteral("sftp-%1-%2-warnung").arg(lang).arg(size.width()));
        js(QStringLiteral("sftpClient.connectTo('', 22, '', '', '')"));
        QVERIFY(!js(QStringLiteral("sftpClient.keyAlarm")).toBool());
        int n = 0;
        QStringList all;
        for (const QString &s : sentences) {
            QString text = QCoreApplication::translate("qtmux::SftpClient", s.toUtf8().constData());
            if (lang == u"en" && text == s) bad << s + QStringLiteral(": nicht übersetzt");
            if (text.contains(QStringLiteral("%1"))) text = text.arg(QStringLiteral("ein-rechner.abteilung.example.org"));
            all << text;
        }
        all << QString(300, u'x') << QStringLiteral("<b>") + QStringLiteral("wort ").repeated(59);   // das Längste, was ein Rechner beiträgt
        for (const QString &text : std::as_const(all)) {
            js(QStringLiteral("sftpClient.error(%1)").arg(QString::fromUtf8(QJsonDocument(QJsonArray{text}).toJson(QJsonDocument::Compact)) + QStringLiteral("[0]")));
            check(text, QStringLiteral("warn"));
            if (size.height() == 620) shot(QStringLiteral("sftp-%1-%2-%3").arg(lang).arg(size.width()).arg(++n, 2, 10, u'0'));
        }
        QVERIFY2(bad.isEmpty(), qPrintable(bad.join(u'\n')));
        // Die Meldung galt dem vorigen Versuch: Beginnt der nächste, ist sie fort.
        QVERIFY(part("sftpNote"));
        QVERIFY(QFile::remove(go));   // das nachgestellte sftp wartet
        js(QStringLiteral("sftpClient.connectTo('ein-rechner.abteilung.example.org', 22, 'me', '', '')"));
        QVERIFY(js(QStringLiteral("sftpClient.busy")).toBool());
        QCOMPARE(js(QStringLiteral("sftpDialog.lastError")).toString(), QString());
        QTRY_VERIFY(!part("sftpNote"));
        js(QStringLiteral("sftpDialog.close()"));
        QTRY_VERIFY(!dialog->property("visible").toBool());
    }

    // Dieselbe Prüfung an den Hinweisen im Pane. In einem winzigen Pane rollen sie, statt hinauszuragen.
    void paneSaysItWhole_data()
    {
        sizes_data();
        for (const char *lang : {"de", "en"}) QTest::addRow("%s, winzig", lang) << lang << QSize(300, 185);
    }
    void paneSaysItWhole()
    {
        QFETCH(QString, lang);
        QFETCH(QSize, size);
        openAt(lang, size);
        if (QTest::currentTestFailed()) return;
        js(QStringLiteral("openWindowWithSession(sessions.createSshSession('a.example.org', 22, '', '', 'make', 'nur-ein-test'), '')"));
        auto *model = m_main.win->findChild<SessionModel *>();
        QTRY_COMPARE(model->count(), 2);
        model->sessions().last()->setTerminalModeForTest(Pty::Mode::Unknown);
        QTRY_VERIFY(part("passwordByHand") && part("loginHeld"));
        QStringList bad, seen;
        const QRectF window(QPointF(0, 0), QSizeF(size));
        for (const int why : {1, 2, 3, 4, 5}) {
            QQuickItem *hint = part("passwordByHand"), *area = part("loginHints");
            QVERIFY(hint && area && hint->setProperty("why", why) && sceneStill(m_main.win));
            if (!window.contains(inScene(area))) bad << QStringLiteral("%1: ragt aus dem Fenster").arg(why);
            const bool rolls = area->property("interactive").toBool();
            if (size.height() >= 370 && rolls && qtmux_test::realFonts()) bad << QStringLiteral("%1: rollt").arg(why);
            if (size.height() == 185 && !rolls) bad << QStringLiteral("%1: rollt nicht").arg(why);
            QList<QQuickItem *> shown;
            texts(area, shown);
            if (shown.size() != 3) bad << QStringLiteral("%1: %2 Texte statt 3").arg(why).arg(shown.size());
            for (QQuickItem *t : std::as_const(shown)) {
                if (const QString w = cut(t, rolls ? inScene(t) : inScene(area)); !w.isEmpty()) bad << t->property("text").toString() + QStringLiteral(": ") + w;
            }
            seen << shown.value(0)->property("text").toString();
            if (rolls) {   // bis ans Ende gerollt, steht der Knopf im Bild
                area->setProperty("contentY", area->property("contentHeight").toReal() - area->height());
                QQuickItem *b = part("loginHeldSend");
                if (!b || !inScene(area).adjusted(-0.5, -0.5, 0.5, 0.5).contains(inScene(b))) bad << QStringLiteral("%1: der Knopf ist nicht zu erreichen, %2 bis %3 in %4 bis %5").arg(why).arg(b ? inScene(b).top() : -1).arg(b ? inScene(b).bottom() : -1).arg(inScene(area).top()).arg(inScene(area).bottom());
                area->setProperty("contentY", 0);
                // Ein Klick auf den Text gehört dem Pane darunter.
                js(QStringLiteral("activeTerminal.focus = false"));
                QVERIFY(!js(QStringLiteral("activeTerminal.activeFocus")).toBool());
                QTest::mouseClick(m_main.win, Qt::LeftButton, {}, inScene(area).center().toPoint());
                if (!QTest::qWaitFor([&] { return js(QStringLiteral("activeTerminal.activeFocus")).toBool(); }, 1000)) bad << QStringLiteral("%1: der Klick kommt nicht an").arg(why);
            }
        }
        seen.removeDuplicates();
        QCOMPARE(seen.size(), 5);
        QVERIFY2(bad.isEmpty(), qPrintable(bad.join(u'\n')));
        shot(QStringLiteral("pane-%1-%2").arg(lang).arg(size.width()));
    }

    // Und im Profil-Dialog: Die Knöpfe bleiben im Bild, jeder Satz ist mit Bild ab zu erreichen.
    void profileSaysItWhole_data() { sizes_data(); }
    void profileSaysItWhole()
    {
        QFETCH(QString, lang);
        QFETCH(QSize, size);
        openAt(lang, size);
        if (QTest::currentTestFailed()) return;
        const QRectF window(QPointF(0, 0), QSizeF(size));
        for (const bool windows : {false, true}) {
            // Vom letzten Mal steht er womöglich weiter unten. Schon das erste Bild zeigt den Anfang, nicht erst der Fokus rollt ihn her.
            auto *flick = js(QStringLiteral("profileBody.children[0]")).value<QQuickItem *>();
            QVERIFY(flick && flick->inherits("QQuickFlickable"));
            flick->setProperty("contentY", 60);
            QCOMPARE(flick->property("contentY").toReal(), 60.0);
            js(QStringLiteral("profileEditDialog.onWindows = %1; profileEditDialog.openEdit({name: 'x', type: 1, host: 'a.example.org', passwordSecret: 'x'})").arg(windows ? "true" : "false"));
            auto *dialog = js(QStringLiteral("profileEditDialog")).value<QObject *>();
            QVERIFY(dialog);
            QCOMPARE(flick->property("contentY").toReal(), 0.0);
            QTRY_VERIFY(dialog->property("opened").toBool());
            QVERIFY(sceneStill(m_main.win));
            auto *row = dialog->property("footer").value<QQuickItem *>();
            QQuickItem *body = part("profileBody");
            QVERIFY(row && body);
            QVERIFY(window.contains(inScene(row)));
            // Er beginnt oben, auch wenn er beim letzten Mal gerollt war.
            auto *first = js(QStringLiteral("pName")).value<QQuickItem *>();
            QVERIFY(first && inScene(body).adjusted(-1, -1, 1, 1).contains(inScene(first)));
            QVERIFY(inScene(body).bottom() <= inScene(row).top() + 0.5);
            shot(QStringLiteral("profil-%1-%2-%3").arg(lang).arg(size.width()).arg(windows ? "windows" : "sonst"));
            for (const char *name : {"passwordRule", "loginScriptRule"}) {
                QQuickItem *t = part(name);
                QVERIFY(t);
                for (int i = 0; i < 8 && !cut(t, inScene(body)).isEmpty(); ++i) QTest::keyClick(m_main.win, Qt::Key_PageDown);
                QVERIFY2(cut(t, inScene(body)).isEmpty(), qPrintable(QString::fromLatin1(name) + QStringLiteral(": ") + cut(t, inScene(body))));
            }
            // Langes Startskript, innen ans Ende gerollt: Beim Zurückkehren steht das Feld im Bild.
            js(QStringLiteral("pLogin.text = 'zeile\\n'.repeat(40); pLogin.forceActiveFocus(); pLogin.cursorPosition = pLogin.length"));
            QVERIFY(sceneStill(m_main.win));
            js(QStringLiteral("pName.forceActiveFocus()"));
            QTRY_VERIFY(inScene(body).adjusted(-1, -1, 1, 1).contains(inScene(first)));
            js(QStringLiteral("pLogin.forceActiveFocus()"));
            auto *field = js(QStringLiteral("pLogin.parent.parent")).value<QQuickItem *>();
            QVERIFY(field && field->inherits("QQuickFlickable"));
            QTRY_VERIFY2(inScene(body).adjusted(-1, -1, 1, 1).contains(inScene(field)), qPrintable(QStringLiteral("%1 in %2").arg(inScene(field).top()).arg(inScene(body).top())));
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
