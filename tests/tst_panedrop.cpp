// QTMUX-171: Künstliches Ziehen auf ein Fenster mit der echten qml/Ui/PaneDropArea.qml und einem
// echten TerminalItem samt Sitzung. Geprüft wird, was bei der Shell ankommt.
#include <QClipboard>
#include <QDir>
#include <QElapsedTimer>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QGuiApplication>
#include <QMimeData>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include <functional>

#include "SkipSummary.h"
#include "TestSpeaks.h"

#include "DropText.h"
#include "ITerminalBackend.h"
#include "Pty.h"
#include "PtyBackend.h"
#include "Session.h"
#include "TerminalItem.h"
#include "VtScreen.h"

using namespace qtmux;

namespace {
class CaptureBackend final : public ITerminalBackend {
public:
    bool start(int, int) override { setState(BackendState::Running); return true; }
    void write(const QByteArray &d) override { captured += d; }
    void resize(int, int) override {}
    void terminate() override { setState(BackendState::Closed); }
    QByteArray captured;
};
}  // namespace

class TestPaneDrop : public QObject {
    Q_OBJECT
    QTemporaryDir m_dir;
    SkipSummary m_summary;

    struct Pane {
        Session session;
        TerminalItem item;
        CaptureBackend *backend = new CaptureBackend;
        explicit Pane(Session::Type type = Session::Type::Shell)
        {
            session.attachBackend(backend, type, 80, 24);
            session.start(80, 24);
            item.setSession(&session);
            session.screen()->inputWrite("\x1b[?2004h");   // das Programm nimmt Einfügungen an
            backend->captured.clear();
        }
    };
    struct Window {
        QQmlEngine engine;
        QScopedPointer<QObject> root;
        QQuickWindow *win = nullptr;
        QQuickItem *left = nullptr, *right = nullptr;
    };
    /// Zwei Panes nebeneinander, darunter eine MouseArea: Sie steht für alles, was Klicks bekommt.
    void open(Window &w, Pane &a, Pane &b)
    {
        w.engine.addImportPath(m_dir.path());
        w.engine.rootContext()->setContextProperty("termA", &a.item);
        w.engine.rootContext()->setContextProperty("termB", &b.item);
        QQmlComponent c(&w.engine);
        c.setData("import QtQuick\nimport QTmux\nWindow { width: 400; height: 200; visible: true\n"
                  " property int clicks: 0; property int handled: 0\n"
                  " MouseArea { anchors.fill: parent; onPressed: parent.Window.window.clicks++ }\n"
                  " PaneDropArea { objectName: 'left'; width: 200; height: 200; term: termA; onHandled: parent.Window.window.handled++ }\n"
                  " PaneDropArea { objectName: 'right'; x: 200; width: 200; height: 200; term: termB }\n}\n",
                  QUrl::fromLocalFile(m_dir.filePath("probe.qml")));
        w.root.reset(c.create());
        QVERIFY2(w.root, qPrintable(c.errorString()));
        w.win = qobject_cast<QQuickWindow *>(w.root.data());
        QVERIFY(w.win);
        QVERIFY(QTest::qWaitForWindowExposed(w.win));
        w.left = w.win->findChild<QQuickItem *>("left");
        w.right = w.win->findChild<QQuickItem *>("right");
        QVERIFY(w.left && w.right);
    }
    static bool lit(QQuickItem *area)
    {
        const auto *h = area->findChild<QQuickItem *>("dropHighlight");
        return h && h->isVisible();
    }
    static bool enter(QQuickWindow *win, const QMimeData &m, QPoint at)
    {
        QDragEnterEvent e(at, Qt::CopyAction | Qt::MoveAction | Qt::LinkAction, &m, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(win, &e);
        return e.isAccepted();
    }
    static Qt::DropAction drop(QQuickWindow *win, const QMimeData &m, QPoint at)
    {
        QDropEvent e(at, Qt::CopyAction | Qt::MoveAction | Qt::LinkAction, &m, Qt::LeftButton, Qt::NoModifier);
        e.setDropAction(Qt::MoveAction);   // der Dateimanager schlägt „Verschieben“ vor
        QCoreApplication::sendEvent(win, &e);
        return e.isAccepted() ? e.dropAction() : Qt::IgnoreAction;
    }

    /// Eine Datei dieses Rechners. Ihr Pfad steht genau so in der Einfügung.
    static QString path(const QString &rest)
    {
        return droptext::hostOs() == droptext::Os::Windows ? QStringLiteral("C:/tmp/") + rest : QStringLiteral("/tmp/") + rest;
    }
    static QUrl url(const QString &rest) { return QUrl::fromLocalFile(path(rest)); }
    static QByteArray pasted(const QString &a, const QString &b = {})
    {
        return "\x1b[200~" + path(a).toUtf8() + (b.isEmpty() ? QByteArray() : ' ' + path(b).toUtf8()) + " \x1b[201~";
    }

    /// Eine echte Shell im echten PTY, die ihren Prompt meldet: bash und zsh mit der mitgelieferten
    /// Shell-Integration, sh und dash mit der Marke im PS1. Alles aus der Startdatei, wie beim Menschen.
    struct Shell {
        QTemporaryDir home;
        PtyBackend *pty = new PtyBackend;
        Session session;
        TerminalItem item;
        int m_marks = 0;
        explicit Shell(const QString &program, bool marks = true)
        {
            const QString kind = program.section('/', -1);
            const bool own = kind == QLatin1String("bash") || kind == QLatin1String("zsh");
            QByteArray rc;
            if (own && marks) rc = ". '" QTMUX_SOURCE_DIR "/shell-integration/qtmux." + kind.toUtf8() + "'\n";
            rc += own || !marks ? "PS1='bereit> '\n" : "PS1=$(printf '\\033]133;A\\007bereit> ')\n";
            put(kind == QLatin1String("bash") ? ".bashrc" : kind == QLatin1String("zsh") ? ".zshrc" : ".shrc", rc);
            pty->setProgram(program);
            pty->setWorkingDirectory(home.path());
            pty->setExtraEnv({"HOME=" + home.path(), "ZDOTDIR=" + home.path(), "HISTFILE=", "ENV=" + home.filePath(".shrc")});
            // Manche Systeme rufen `compinit` für jeden Benutzer auf, und das fragt nach. Nur die eigenen Startdateien.
            if (kind == QLatin1String("zsh")) put(".zshenv", "unsetopt GLOBAL_RCS\n");
            session.attachBackend(pty, Session::Type::Shell, 200, 24);
        }
        void start()
        {
            session.start(200, 24);
            item.setSession(&session);
        }
        ~Shell() { pty->terminate(); }
        bool put(const QString &file, const QByteArray &data, bool run = false)
        {
            QFile f(home.filePath(file));
            if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size()) return false;
            return !run || f.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        }
        bool has(const QString &file) const { return QFile::exists(home.filePath(file)); }
        QString screen() { return session.screen()->screenText(); }
        bool accepts() { return session.pathTarget().accepts; }
        /// Am Prompt, gleich was in der Zeile steht: Die Shell hat das Terminal und hat ihn gemeldet.
        bool waitPrompt() { return QTest::qWaitFor([this] { return pty->foregroundProcessGroup() == pty->processId() && accepts(); }, 5000); }
        /// Strg+C, bis die Shell wieder an der Reihe ist. Ein Abbruch, bevor ein Programm läuft, geht verloren.
        /// Danach ein Lebenszeichen: Was unmittelbar auf Strg+C folgt, kann mit verworfen werden (gesehen
        /// unter Linux). Erst wenn sie einen Befehl ausgeführt hat, liest sie wieder zuverlässig.
        bool interrupt()
        {
            for (int k = 0; k < 10; ++k) {
                session.writeFromUser("\x03");
                if (!QTest::qWaitFor([this] { return pty->foregroundProcessGroup() == pty->processId(); }, 1000)) continue;
                // Liest die Shell selbst (`read`), hielt sie das Terminal die ganze Zeit: Dann ging nichts voraus, und der
                // Befehl käme noch in derselben Lieferung wie Strg+C an. Darum etwas warten und nur ihn wiederholen.
                const QString mark = QStringLiteral("wach.%1").arg(++m_marks);
                for (int n = 0; n < 3; ++n) {
                    QTest::qWait(50);
                    session.writeFromUser("touch " + mark.toUtf8() + "\r");
                    if (QTest::qWaitFor([&] { return has(mark); }, 1000)) return true;
                }
            }
            qWarning("Nach Strg+C kein Lebenszeichen. Vordergrund %lld, Shell %lld, verdeckt %d, Bildschirm:\n%s", pty->foregroundProcessGroup(),
                     pty->processId(), int(pty->hidesInput()), qPrintable(screen().trimmed()));
            return false;
        }
        /// Tippt das Kommando, bis `seen` gilt, und bricht es danach ab.
        bool during(const QByteArray &line, const std::function<bool()> &seen)
        {
            for (int attempt = 0; attempt < 5; ++attempt) {
                if (!waitPrompt()) return false;
                session.writeFromUser(line + "\r");
                const bool ok = QTest::qWaitFor(seen, 2000);
                if (!ok)
                    qWarning("Versuch %d, „%s“: Vordergrund %lld, Shell %lld, verdeckt %d, Grund %d", attempt, line.constData(),
                             pty->foregroundProcessGroup(), pty->processId(), int(pty->hidesInput()), int(session.pathTarget().why));
                if (!interrupt()) return false;
                if (ok) return true;
            }
            return false;
        }
    };

private slots:
    void init() { m_summary.caseStarted(); }
    void cleanupTestCase() { m_summary.print("test_panedrop"); }
    void initTestCase()
    {
        QVERIFY(QDir(m_dir.path()).mkpath("QTmux"));
        const auto write = [&](const char *rel, const QByteArray &d) {
            QFile f(m_dir.filePath(QString::fromLatin1(rel)));
            return f.open(QIODevice::WriteOnly) && f.write(d) == d.size();
        };
        QFile real(QStringLiteral(QTMUX_SOURCE_DIR "/qml/Ui/PaneDropArea.qml"));
        QVERIFY(real.open(QIODevice::ReadOnly));
        QVERIFY(write("QTmux/PaneDropArea.qml", real.readAll()));
        QVERIFY(write("QTmux/qmldir", "module QTmux\nsingleton Theme 1.0 Theme.qml\nPaneDropArea 1.0 PaneDropArea.qml\n"));
        QVERIFY(write("QTmux/Theme.qml", "pragma Singleton\nimport QtQuick\nQtObject { property color accent: '#0055ff' }\n"));
    }

    void dropReachesExactlyOnePane()
    {
        Pane a, b;
        Window w;
        open(w, a, b);
        if (QTest::currentTestFailed()) return;
        QMimeData m;
        m.setUrls({url("eins"), url("drei")});
        QVERIFY(!lit(w.left) && !lit(w.right));
        QVERIFY(enter(w.win, m, {50, 50}));
        QVERIFY(lit(w.left) && !lit(w.right));   // nur das Ziel leuchtet
        QCOMPARE(drop(w.win, m, {50, 50}), Qt::CopyAction);   // nie „Verschieben“
        QVERIFY(!lit(w.left));
        QCOMPARE(w.root->property("handled").toInt(), 1);
        QCOMPARE(a.backend->captured, pasted("eins", "drei"));
        QVERIFY(!a.backend->captured.contains('\r') && !a.backend->captured.contains('\n'));
        QVERIFY(b.backend->captured.isEmpty());
        QVERIFY(a.session.ownerTyping());        // gilt als Entwurf des Menschen
        QVERIFY(!b.session.ownerTyping());
    }

    /// Auch wenn die Eingabe an alle geht, landet ein Drop nur im Ziel.
    void broadcastDoesNotSpreadIt()
    {
        Pane a, b;
        a.item.setBroadcast(true);
        QSignalSpy all(&a.item, &TerminalItem::inputForBroadcast);
        QVERIFY(a.item.dropUrls({url("x")}));
        QCOMPARE(all.count(), 0);
        QVERIFY(!a.backend->captured.isEmpty());
        QVERIFY(a.item.linkNotice().contains(QStringLiteral("Nur in dieses Pane")));   // und der Mensch erfährt es
    }

    /// Wer keine Einfügung angefordert hat und keinen Prompt belegt, bekommt nichts, in jeder Sitzung.
    void withoutAFrameNothingIsInserted()
    {
        for (const Session::Type type : {Session::Type::Shell, Session::Type::Ssh, Session::Type::Serial}) {
            Pane a(type);
            QVERIFY(a.item.dropUrls({url("x")}));
            QCOMPARE(a.backend->captured, pasted("x"));
            a.session.screen()->inputWrite("\x1b[?2004l");
            a.backend->captured.clear();
            QVERIFY(!a.item.dropUrls({url("x")}));
            QVERIFY(a.item.linkNotice().contains(QStringLiteral("anfordert")));
            QVERIFY(a.backend->captured.isEmpty());   // auch die Frage nach dem Modus schreibt nichts
            // Meldet die Shell ihren Prompt, nimmt sie an, ohne Klammer; mitten in einem Befehl nicht.
            a.session.screen()->inputWrite("\x1b]133;A\x07\x1b]133;C\x07");
            QVERIFY(!a.item.dropUrls({url("x")}));
            a.session.screen()->inputWrite("\x1b]133;D;0\x07\x1b]133;A\x07");
            QVERIFY(a.item.dropUrls({url("x y")}));
            QCOMPARE(a.backend->captured, '\'' + path("x y").toUtf8() + "' ");
        }
    }

    void refusedDropsSayWhyAndTypeNothing()
    {
        Pane a;
        QVERIFY(!a.item.dropUrls({QUrl("https://example.org/x.png")}));
        QVERIFY(!a.item.linkNotice().isEmpty());
        QVERIFY(!a.item.dropUrls({url("a\nb")}));
        QVERIFY(a.item.linkNotice().contains(QStringLiteral("Zeilenumbruch")));
        QVERIFY(a.backend->captured.isEmpty());
        QVERIFY(!a.session.ownerTyping());
        // Beendete Sitzung.
        a.backend->terminate();
        QVERIFY(!a.item.dropUrls({url("x")}));
        QVERIFY(a.item.linkNotice().contains(QStringLiteral("beendet")));
        QVERIFY(a.backend->captured.isEmpty());
        TerminalItem empty;
        QVERIFY(!empty.dropUrls({url("x")}));
    }

    void theOtherEndSaysWhoseFileItIs()
    {
        for (const Session::Type type : {Session::Type::Ssh, Session::Type::Serial}) {
            Pane a(type);
            QVERIFY(a.item.dropUrls({url("x")}));
            QVERIFY(!a.backend->captured.isEmpty());
            QVERIFY(a.item.linkNotice().contains(QStringLiteral("diesem Rechner")));
        }
        Pane local;
        QVERIFY(local.item.dropUrls({url("x")}));
        QVERIFY(local.item.linkNotice().isEmpty());
    }

    /// Ein verdecktes Pane (anderes Window, oder ein Nachbar ist gezoomt) nimmt nichts an.
    void hiddenPaneTakesNothing()
    {
        Pane a, b;
        Window w;
        open(w, a, b);
        if (QTest::currentTestFailed()) return;
        QMimeData m;
        m.setUrls({url("x")});
        w.left->setVisible(false);
        QVERIFY(!enter(w.win, m, {50, 50}));
        QCOMPARE(drop(w.win, m, {50, 50}), Qt::IgnoreAction);
        QVERIFY(a.backend->captured.isEmpty());
        w.right->setX(0);   // gezoomt: das andere liegt jetzt dort
        w.right->setWidth(400);
        QVERIFY(enter(w.win, m, {50, 50}));
        QCOMPARE(drop(w.win, m, {50, 50}), Qt::CopyAction);
        QVERIFY(a.backend->captured.isEmpty() && !b.backend->captured.isEmpty());
    }

    /// Fragt das Programm Mausbewegungen ab, bekommt es vom Ziehen trotzdem nur den Text.
    void mouseReportingSeesNothingOfTheDrag()
    {
        Pane a, b;
        Window w;
        open(w, a, b);
        if (QTest::currentTestFailed()) return;
        a.item.setParentItem(w.win->contentItem());
        a.item.setSize(QSizeF(200, 200));
        a.item.setZ(-1);
        a.session.screen()->inputWrite("\x1b[?1003h\x1b[?1006h");
        a.backend->captured.clear();
        QMimeData m;
        m.setUrls({url("x")});
        QVERIFY(enter(w.win, m, {50, 50}));
        for (int x = 50; x < 150; x += 10) {
            QDragMoveEvent e(QPoint(x, 60), Qt::CopyAction, &m, Qt::LeftButton, Qt::NoModifier);
            QCoreApplication::sendEvent(w.win, &e);
        }
        QVERIFY(a.backend->captured.isEmpty());
        QCOMPARE(drop(w.win, m, {150, 60}), Qt::CopyAction);
        QCOMPARE(a.backend->captured, pasted("x"));
        a.item.setParentItem(nullptr);
    }

    /// Text ohne Adresse wird nicht angenommen, und Klicks gehen durch die Fläche hindurch.
    void otherGesturesPassThrough()
    {
        Pane a, b;
        Window w;
        open(w, a, b);
        if (QTest::currentTestFailed()) return;
        QMimeData text;
        text.setText("rm -rf /");
        QVERIFY(!enter(w.win, text, {50, 50}));
        QVERIFY(!lit(w.left));
        QCOMPARE(drop(w.win, text, {50, 50}), Qt::IgnoreAction);
        QVERIFY(a.backend->captured.isEmpty());
        QTest::mouseClick(w.win, Qt::LeftButton, Qt::NoModifier, {50, 50});
        QTest::mouseClick(w.win, Qt::LeftButton, Qt::NoModifier, {250, 50});
        QCOMPARE(w.root->property("clicks").toInt(), 2);
    }

    /// Der Text steht in der Zeile, nichts wird ausgeführt, bis der Mensch Enter drückt; dann kommt genau
    /// die Datei an, auch hinter einem schon getippten Befehl.
    void realShellReceivesTheNameAndWaits_data()
    {
        QTest::addColumn<QString>("shell");
        for (const char *sh : {"sh", "dash", "bash", "zsh"}) QTest::newRow(sh) << QStringLiteral("/bin/") + QLatin1String(sh);
    }
    void realShellReceivesTheNameAndWaits()
    {
#ifdef Q_OS_WIN
        SKIP_WITH_REASON(QStringLiteral("Braucht ein PTY mit messbarem Vordergrund; die Regel für Windows prüft tst_pathreader."));
#endif
        QFETCH(QString, shell);
        if (!QFile::exists(shell)) SKIP_WITH_REASON(QStringLiteral("Die Shell „%1“ gibt es auf diesem Rechner nicht.").arg(shell));
        Shell sh(shell);
        const QString shot = QStringLiteral("Bildschirmfoto 2026-12-22 um 13.45.12.png");
        QVERIFY(sh.put(shot, "BILD-KAM-AN\n"));
        QVERIFY(QDir(sh.home.path()).mkpath("Eigene Bilder"));
        QVERIFY(sh.put("Eigene Bilder/x.txt", "ORDNER-KAM-AN\n"));
        QVERIFY(sh.put("zahl", "#!/bin/sh\necho \"WORTE:$#:\"\ncat \"$1\" \"$2/x.txt\"\n", true));
        sh.start();
        QVERIFY2(sh.waitPrompt(), qPrintable(sh.screen()));
        const auto foreign = [&] { return sh.pty->foregroundProcessGroup() != sh.pty->processId(); };
        const auto nothing = [&] { return foreign() && !sh.accepts(); };

        // Ein Programm, das keine Einfügung erwartet: nichts, auch wenn es selbst eine Marke schreibt.
        QVERIFY(sh.put("ahmt", "#!/bin/sh\nprintf '\\033]133;A\\007'\ntouch ahmt.laeuft\nexec sleep 30\n", true));
        QVERIFY(sh.during("./ahmt", [&] { return sh.has("ahmt.laeuft") && nothing(); }));
        // Ein Skript, das selbst liest oder ein Programm darin.
        QVERIFY(sh.put("fragt", "#!/bin/sh\ntouch fragt.laeuft\nread x\n", true));
        QVERIFY(sh.during("./fragt", [&] { return sh.has("fragt.laeuft") && nothing(); }));
        // Ein Agent, der die Klammer anfordert. Per Pfad, nie ein echter.
        QVERIFY(sh.put("claude", "#!/bin/sh\nprintf '\\033[?2004h'\nexec sleep 30\n", true));
        QVERIFY(sh.during("./claude 30", [&] { return foreign() && sh.accepts(); }));
        sh.session.screen()->inputWrite("\x1b[?2004l");   // der abgebrochene räumte seinen Modus nicht auf

        // Eine verdeckte Abfrage, von der Shell selbst: nichts, obwohl sie ihren Prompt gemeldet hat.
        QVERIFY(sh.during("stty -echo; touch geheim.laeuft; read x; stty echo", [&] { 
            return sh.has("geheim.laeuft") && sh.session.pathTarget().why == pathreader::Why::InputHidden;
        }));
        sh.session.writeFromUser("stty echo\r");
        {   // Ein Bild landet dann auch nicht auf der Platte.
            QImage picture(32, 20, QImage::Format_ARGB32);
            picture.fill(Qt::red);
            QGuiApplication::clipboard()->setImage(picture);
            const QString dir = sh.home.filePath("bilder");
            sh.item.setPasteFolderForTest(dir);
            QVERIFY(sh.during("stty -echo; touch geheim2.laeuft; read x; stty echo", [&] {
                if (!sh.has("geheim2.laeuft") || sh.session.pathTarget().why != pathreader::Why::InputHidden) return false;
                sh.item.paste();
                return sh.item.linkNotice().contains("verdeckt");
            }));
            QTest::qWait(200);
            QVERIFY(!QFileInfo::exists(dir));
            sh.session.writeFromUser("stty echo\r");
            // Eine kopierte Datei kommt dort auch nicht an, auch nicht als Text; bloßer Text schon, wie ein Passwort aus
            // dem Passwortmanager.
            QVERIFY(sh.during("stty -echo; touch geheim3.laeuft; read x; stty echo; printf %s \"$x\" > gelesen", [&] {
                if (!sh.has("geheim3.laeuft") || sh.session.pathTarget().why != pathreader::Why::InputHidden) return false;
                auto *m = new QMimeData;
                m->setUrls({QUrl::fromLocalFile(sh.home.filePath("zahl"))});
                QGuiApplication::clipboard()->setMimeData(m);
                const quint64 before = sh.session.inputSerial();
                sh.item.paste();
                if (sh.session.inputSerial() != before || !sh.item.linkNotice().contains("verdeckt")) return false;
                // Ist der Text nur die Schreibweise des Verweises, ist er keiner.
                const QUrl same = QUrl::fromLocalFile(sh.home.filePath("zahl"));
                for (const QString &t : {same.toLocalFile(), same.toString(), same.fileName(), same.toString() + "\r\n"}) {
                    m = new QMimeData;
                    m->setUrls({same});
                    m->setText(t);
                    QGuiApplication::clipboard()->setMimeData(m);
                    sh.item.paste();
                }
                if (sh.session.inputSerial() != before) return false;
                m = new QMimeData;   // Verweis und Text zusammen: der Text
                m->setUrls({QUrl::fromLocalFile(sh.home.filePath("zahl"))});
                m->setText("pass");
                QGuiApplication::clipboard()->setMimeData(m);
                sh.item.paste();
                QGuiApplication::clipboard()->setText("wort");
                sh.item.paste();
                sh.session.writeFromUser("\r");
                return QTest::qWaitFor([&] {
                    QFile f(sh.home.filePath("gelesen"));
                    return f.open(QIODevice::ReadOnly) && f.readAll() == "passwort";
                }, 1500);
            }));
            QGuiApplication::clipboard()->clear();
        }
        sh.session.writeFromUser("stty echo\r");   // der Abbruch ließ es aus; dash nähme am Prompt sonst nichts mehr an
        // Ohne Auftragssteuerung läuft ein Programm in der Gruppe der Shell: Es liest, nicht sie.
        if (!shell.endsWith("zsh")) {   // zsh lässt sie interaktiv nicht abschalten
            QVERIFY(sh.during("set +m; touch gruppe.laeuft; sleep 30", [&] { return sh.has("gruppe.laeuft") && !foreign() && !sh.accepts(); }));
            QVERIFY(sh.during("set -m; touch gruppe.fertig", [&] { return sh.has("gruppe.fertig"); }));
        }

        // Hinter einem getippten Befehl: ein Screenshot und ein Ordner, beide mit Leerzeichen. Ohne Enter läuft nichts.
        QVERIFY(sh.waitPrompt());
        sh.session.writeFromUser("./zahl ");
        // Steht der Befehl da, ist der Prompt fertig: Davor startet bash dafür kurz selbst Programme.
        QTRY_VERIFY(sh.screen().trimmed().endsWith("bereit> ./zahl"));
        QVERIFY(sh.waitPrompt());
        const auto file = [&](const QString &n) { return QUrl::fromLocalFile(sh.home.filePath(n)); };
        QVERIFY2(sh.item.dropUrls({file(shot), file("Eigene Bilder")}), qPrintable(sh.item.linkNotice()));
        QTRY_VERIFY(sh.screen().contains("Eigene Bilder'"));
        QTest::qWait(300);
        QVERIFY2(!sh.screen().contains("WORTE:"), "ohne Enter ausgeführt");
        // Ein abgelehnter Name dazwischen ändert die Zeile nicht.
        QVERIFY(!sh.item.dropUrls({file("a $(touch AUSGEFUEHRT).txt")}));
        QVERIFY2(sh.item.linkNotice().contains("Zeichen $"), qPrintable(sh.item.linkNotice()));
        sh.session.writeFromUser("\r");
        QTRY_VERIFY2(sh.screen().contains("ORDNER-KAM-AN"), qPrintable(sh.screen()));
        QVERIFY(sh.screen().contains("WORTE:2:") && sh.screen().contains("BILD-KAM-AN"));
        QVERIFY(!sh.has("AUSGEFUEHRT"));
    }

    /// Ersetzt ein Programm die Shell (`exec`), behält es deren Prozessnummer. Ihr Prompt von vorher zählt dann nicht.
    void replacedShellTakesNothing()
    {
#ifdef Q_OS_WIN
        SKIP_WITH_REASON(QStringLiteral("Braucht ein PTY mit messbarem Vordergrund; die Regel für Windows prüft tst_pathreader."));
#endif
        Shell sh("/bin/sh");
        sh.start();
        QVERIFY(sh.waitPrompt());
        sh.session.writeFromUser("exec sleep 30\r");
        QTRY_VERIFY(!sh.accepts());
        QTest::qWait(300);
        QVERIFY(!sh.accepts());
        QCOMPARE(sh.pty->foregroundProcessGroup(), sh.pty->processId());
        QCOMPARE(sh.session.pathTarget().why, pathreader::Why::NotAsked);
    }

    /// Eine Shell, die weder Prompt noch Klammer meldet, bekommt nichts, mit dem Satz dazu.
    void silentShellTakesNothing()
    {
#ifdef Q_OS_WIN
        SKIP_WITH_REASON(QStringLiteral("Braucht ein PTY mit messbarem Vordergrund; die Regel für Windows prüft tst_pathreader."));
#endif
        Shell silent("/bin/sh", false);
        silent.start();
        QTRY_VERIFY(silent.screen().contains("bereit>"));
        silent.session.screen()->inputWrite("\x1b[?2004l");   // eine neuere bash fordert die Klammer von selbst an
        QCOMPARE(silent.session.pathTarget().why, pathreader::Why::NoShellMarks);
        QVERIFY(!silent.item.dropUrls({QUrl::fromLocalFile("/tmp/x")}));
        QVERIFY(silent.item.linkNotice().contains("Shell-Integration"));
    }

    /// Ein Bild in der Zwischenablage wird zur Datei, ihr Pfad steht in der Zeile. Text geht vor.
    void clipboardImageBecomesAPath()
    {
        QTemporaryDir store;
        const QString dir = store.filePath("eigene bilder");
        const auto files = [&] { return QDir(dir).entryList(QDir::Files); };
        const auto copy = [](const QImage &image, const QString &text = {}) {
            auto *m = new QMimeData;
            m->setImageData(image);
            if (!text.isEmpty()) m->setText(text);
            QGuiApplication::clipboard()->setMimeData(m);
        };
        QImage picture(320, 200, QImage::Format_ARGB32);
        picture.fill(Qt::red);
        Pane a;
        a.item.setPasteFolderForTest(dir);
        copy(picture, "Text aus einer Tabelle");
        a.item.paste();
        QVERIFY(a.backend->captured.contains("Tabelle") && files().isEmpty());
        a.backend->captured.clear();

        copy(picture);
        a.item.paste();
        QTRY_VERIFY(!a.backend->captured.isEmpty());
        QCOMPARE(files().size(), 1);
        const QString stored = dir + '/' + files().first();
        QCOMPARE(a.backend->captured, "\x1b[200~'" + stored.toUtf8() + "' \x1b[201~");   // nichts abgeschickt
        QCOMPARE(QImage(stored).size(), picture.size());
        QCOMPARE(QImage(stored).pixelColor(5, 5), QColor(Qt::red));
        QVERIFY2(a.item.linkNotice().contains("320") && a.item.linkNotice().contains("7 Tagen"), qPrintable(a.item.linkNotice()));

        // Wo nichts eingefügt würde, liegt danach auch nichts da: niemand liest, anderes Ende, beendet.
        a.backend->captured.clear();
        a.session.screen()->inputWrite("\x1b[?2004l");
        a.item.paste();
        QVERIFY(a.item.linkNotice().contains("anfordert"));
        Pane ssh(Session::Type::Ssh);
        ssh.item.setPasteFolderForTest(dir);
        ssh.item.paste();
        QVERIFY(ssh.item.linkNotice().contains("noch nicht"));
        a.session.screen()->inputWrite("\x1b[?2004h");
        a.item.setPasteFolderForTest(store.filePath("O'Brien"));
        a.item.paste();
        QVERIFY2(a.item.linkNotice().contains("O'Brien"), qPrintable(a.item.linkNotice()));
        QVERIFY(!QFileInfo::exists(store.filePath("O'Brien")));
        a.item.setPasteFolderForTest(dir);
        a.backend->terminate();
        a.item.paste();
        QVERIFY(a.item.linkNotice().contains("beendet"));
        QVERIFY(a.backend->captured.isEmpty() && ssh.backend->captured.isEmpty());
        QCOMPARE(files().size(), 1);

        // Auch bei „Eingabe an alle“ nur in dieses Pane.
        Pane one;
        one.item.setPasteFolderForTest(dir);
        one.item.setBroadcast(true);
        QSignalSpy all(&one.item, &TerminalItem::inputForBroadcast);
        one.item.paste();
        QTRY_VERIFY(!one.backend->captured.isEmpty());
        QCOMPARE(all.count(), 0);
        QVERIFY(!one.backend->captured.isEmpty() && one.item.linkNotice().contains("Nur in dieses Pane"));
        QGuiApplication::clipboard()->clear();
        one.backend->captured.clear();
        one.item.paste();   // leer: nichts
        QVERIFY(one.backend->captured.isEmpty());
    }

    /// Zwischen Einfügen und fertiger Datei vergeht Zeit. Hat sich inzwischen etwas geändert, bleibt die Datei
    /// liegen, in der Zeile steht nichts, und die Pille sagt, wo sie ist.
    void imageIsNotInsertedIntoAChangedSituation_data()
    {
        QTest::addColumn<QString>("change");
        for (const char *c : {"getippt", "andere Sitzung", "liest nicht mehr", "beendet"}) QTest::newRow(c) << QString::fromLatin1(c);
    }
    void imageIsNotInsertedIntoAChangedSituation()
    {
        QFETCH(QString, change);
        QTemporaryDir store;
        const QString dir = store.filePath("bilder");
        QImage picture(320, 200, QImage::Format_ARGB32);
        picture.fill(Qt::red);
        QGuiApplication::clipboard()->setImage(picture);
        Pane a, b;
        a.item.setPasteFolderForTest(dir);
        a.item.paste();   // die Antwort kommt frühestens in der nächsten Runde der Ereignisschleife
        QByteArray typed;
        if (change == "getippt") a.session.writeFromUser(typed = "x");
        else if (change == "andere Sitzung") a.item.setSession(&b.session);
        else if (change == "liest nicht mehr") a.session.screen()->inputWrite("\x1b[?2004l");
        else a.backend->terminate();
        QTRY_VERIFY2(a.item.linkNotice().contains("Nicht eingef"), qPrintable(a.item.linkNotice()));
        const QStringList files = QDir(dir).entryList(QDir::Files);
        QCOMPARE(files.size(), 1);
        QVERIFY(a.item.linkNotice().contains(files.first()));
        QCOMPARE(a.backend->captured, typed);
        QVERIFY(b.backend->captured.isEmpty());
        QGuiApplication::clipboard()->clear();
    }

    /// Solange ein Bild abgelegt wird, wartet das nächste nicht im Verborgenen, sondern wird abgelehnt.
    void secondImageWhileStoringIsRefused()
    {
        QTemporaryDir store;
        QImage picture(320, 200, QImage::Format_ARGB32);
        picture.fill(Qt::red);
        QGuiApplication::clipboard()->setImage(picture);
        Pane a;
        a.item.setPasteFolderForTest(store.filePath("bilder"));
        a.item.paste();
        a.item.paste();
        QVERIFY(a.item.linkNotice().contains("noch abgelegt"));
        QTRY_VERIFY(!a.backend->captured.isEmpty());
        QTest::qWait(200);
        QCOMPARE(a.backend->captured.count("qtmux-"), 1);
        QCOMPARE(QDir(store.filePath("bilder")).entryList(QDir::Files).size(), 1);
        QGuiApplication::clipboard()->clear();
    }

    /// Im Dateimanager kopiert: der Pfad wie beim Ziehen, nicht der Name und nicht das Symbol.
    void copiedFilesAreLikeDroppedOnes()
    {
        QTemporaryDir store;
        const auto copy = [](const QList<QUrl> &urls) {
            auto *m = new QMimeData;
            m->setUrls(urls);
            m->setText("a.txt");
            QImage icon(32, 32, QImage::Format_ARGB32);
            icon.fill(Qt::blue);
            m->setImageData(icon);
            QGuiApplication::clipboard()->setMimeData(m);
        };
#ifdef Q_OS_WIN
        const QString file = "C:/x/a b.txt";
#else
        const QString file = "/x/a b.txt";
#endif
        Pane a;
        a.item.setPasteFolderForTest(store.filePath("bilder"));
        copy({QUrl::fromLocalFile(file)});
        a.item.paste();
        QCOMPARE(a.backend->captured, "\x1b[200~'" + file.toUtf8() + "' \x1b[201~");
        a.backend->captured.clear();
        const QUrl one = QUrl::fromLocalFile(file), web("https://example.invalid/a.txt");
        const auto pasted = [](Pane &p) { p.backend->captured.clear(); p.item.paste(); return p.backend->captured; };
        copy({one, one});
        QCOMPARE(pasted(a), "\x1b[200~'" + file.toUtf8() + "' '" + file.toUtf8() + "' \x1b[201~");
        // Alles, was das Ziehen ablehnt, fügt weiter den Text ein wie bisher: Webadresse (auch dazwischen), Zusätze,
        // zu viele Dateien, ein verbotenes Zeichen, niemand fordert die Klammer an, „Eingabe an alle“.
        const QByteArray text = "\x1b[200~a.txt\x1b[201~";
        QUrl fragment = one, query = one, dollar = QUrl::fromLocalFile(file + "$");
        fragment.setFragment("x");
        query.setQuery("x");
        for (const QList<QUrl> &urls : {QList<QUrl>{web}, {one, web}, {web, one}, {fragment}, {query}, QList<QUrl>(101, one), {dollar}}) {
            copy(urls);
            QCOMPARE(pasted(a), text);
        }
        copy({one});
        a.session.screen()->inputWrite("\x1b[?2004l");
        QCOMPARE(pasted(a), QByteArray("a.txt"));
        a.session.screen()->inputWrite("\x1b[?2004h");
        a.item.setBroadcast(true);
        QSignalSpy all(&a.item, &TerminalItem::inputForBroadcast);
        QCOMPARE(pasted(a), QByteArray());
        QCOMPARE(all.count(), 1);
        QCOMPARE(all.first().first().toByteArray(), QByteArray("a.txt"));
        a.item.setBroadcast(false);
        // Über SSH: der Pfad wie beim Ziehen, mit dem Hinweis, dass er drüben nicht gilt; ohne Klammer der Text.
        Pane ssh(Session::Type::Ssh);
        QVERIFY(pasted(ssh).contains("a b.txt") && ssh.item.linkNotice().contains("gilt auf diesem Rechner"));
        ssh.session.screen()->inputWrite("\x1b[?2004l");
        QCOMPARE(pasted(ssh), QByteArray("a.txt"));
        QVERIFY(!QFileInfo::exists(store.filePath("bilder")));
        QGuiApplication::clipboard()->clear();
    }

    /// So lange wartet der Mensch bei einem Bildschirmfoto von 5120 × 2880 (Messwert im Lauf).
    void largeScreenshotIsQuick()
    {
        QTemporaryDir store;
        QImage shot(5120, 2880, QImage::Format_ARGB32);
        for (int y = 0; y < shot.height(); ++y) {   // weder leer noch Rauschen
            auto *line = reinterpret_cast<QRgb *>(shot.scanLine(y));
            for (int x = 0; x < shot.width(); ++x) line[x] = qRgb((x / 7) & 255, (y / 5) & 255, (x * y) & 63);
        }
        QGuiApplication::clipboard()->setImage(shot);
        Pane a;
        a.item.setPasteFolderForTest(store.path());
        QElapsedTimer t;
        t.start();
        QVERIFY2(a.item.pasteImage(), qPrintable(a.item.linkNotice()));
        const qint64 blocked = t.elapsed();
        QTRY_VERIFY_WITH_TIMEOUT(!a.backend->captured.isEmpty(), 20000);
        qInfo("Bild %d x %d: Oberfläche %lld ms angehalten, Pfad nach %lld ms, %lld Bytes", shot.width(), shot.height(), blocked, t.elapsed(),
              QDir(store.path()).entryInfoList(QDir::Files).first().size());
        QVERIFY(t.elapsed() < 20000);
    }

    /// Die Grenze des Kerns gilt auch für den Drop: Eine Shell ohne Zeileneditor nähme mehr nicht an.
    void lineLimitReachesTheDrop()
    {
#ifdef Q_OS_WIN
        SKIP_WITH_REASON(QStringLiteral("Den zeilenweisen Modus des Terminals gibt es unter Windows so nicht."));
#endif
        if (!QFile::exists("/bin/dash")) SKIP_WITH_REASON(QStringLiteral("Die Shell „/bin/dash“ gibt es auf diesem Rechner nicht."));
        Shell sh("/bin/dash");
        sh.start();
        QVERIFY(sh.waitPrompt());
        const int limit = sh.pty->lineLimit();
        QVERIFY(limit > 0);
        QVERIFY(!sh.item.dropUrls({QUrl::fromLocalFile("/" + QString(limit / 2, 'x'))}));
        QVERIFY(sh.item.linkNotice().contains(QStringLiteral("zu lang")));
        QVERIFY(sh.item.dropUrls({QUrl::fromLocalFile("/" + QString(limit / 2 - 10, 'x'))}));
    }

    /// Ein Programm, das über den Kern zeilenweise liest, bekommt höchstens `lineLimit` Bytes; was
    /// darüber ist, verschwindet still. Gemessen, nicht angenommen: Genau die Grenze kommt noch an.
    void lineModeCutsLongLines()
    {
#ifdef Q_OS_WIN
        SKIP_WITH_REASON(QStringLiteral("Den zeilenweisen Modus des Terminals gibt es unter Windows so nicht."));
#endif
        const auto arrives = [](int count, int *limit) {
            auto *pty = new PtyBackend;
            pty->setProgram("/bin/sh");
            pty->setArguments({"-c", "stty -echo; echo BEREIT; IFS= read -r x; echo \"LEN:${#x}:\"; sleep 5"});
            Session s;
            s.attachBackend(pty, Session::Type::Shell, 80, 24);
            s.start(80, 24);
            if (!QTest::qWaitFor([&] { return s.screen()->screenText().contains("BEREIT"); }, 10000)) return -1;
            *limit = pty->lineLimit();
            // Über der Grenze verwirft der Kern auch das Zeilenende: darum wiederholt, bis die Shell liest.
            pty->write(QByteArray(count, 'a') + '\n');
            for (int k = 0; k < 50 && !QTest::qWaitFor([&] { return s.screen()->screenText().contains("LEN:"); }, 100); ++k)
                pty->write("\n");
            if (!QTest::qWaitFor([&] { return s.screen()->screenText().contains("LEN:"); }, 5000)) return -2;
            const QString t = s.screen()->screenText();
            const int n = t.section("LEN:", 1, 1).section(':', 0, 0).toInt();
            pty->terminate();
            return n;
        };
        int limit = 0;
        QCOMPARE(arrives(100, &limit), 100);
        QVERIFY(limit > 100);
        QCOMPARE(arrives(limit - 1, &limit), limit - 1);
        const int cut = arrives(limit + 500, &limit);
        QVERIFY2(cut < limit + 500, qPrintable(QStringLiteral("nichts gekürzt: %1").arg(cut)));
    }
};

int main(int argc, char **argv)
{
    if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM")) qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    TestPaneDrop t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_panedrop.moc"
