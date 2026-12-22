// QTMUX-171: Künstliches Ziehen auf ein Fenster mit der echten qml/Ui/PaneDropArea.qml und einem
// echten TerminalItem samt Sitzung. Geprüft wird, was bei der Shell ankommt.
#include <QDir>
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

    /// Eine Datei dieses Rechners. In der strengen Form steht ihr Pfad genau so in der Einfügung.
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
        bool free() { return session.pathTarget().why == pathreader::Why::Free; }
        bool waitFree() { return QTest::qWaitFor([this] { return free(); }, 5000); }
        /// Strg+C, bis die Shell ihre leere Zeile belegt. Ein Abbruch in dem Augenblick, bevor ein Programm
        /// läuft, geht verloren.
        bool interrupt()
        {
            for (int k = 0; k < 10; ++k) {
                session.writeFromUser("\x03");
                if (QTest::qWaitFor([this] { return free(); }, 1000)) return true;
            }
            return false;
        }
        /// Tippt das Kommando, bis `seen` gilt, und bricht es danach ab.
        bool during(const QByteArray &line, const std::function<bool()> &seen)
        {
            for (int attempt = 0; attempt < 5; ++attempt) {
                if (!waitFree()) return false;
                session.writeFromUser(line + "\r");
                const bool ok = QTest::qWaitFor(seen, 2000);
                if (!interrupt()) return false;
                if (ok) return true;
            }
            return false;
        }
    };

private slots:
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
            QVERIFY(a.item.linkNotice().contains(QStringLiteral("Shell-Integration")));
            a.session.screen()->inputWrite("\x1b]133;A\x07");   // eine Marke ohne messbaren Vordergrund genügt nicht
            QVERIFY(!a.item.dropUrls({url("x")}));
            QVERIFY(a.item.linkNotice().contains(QStringLiteral("Strg+C")));
            QVERIFY(a.backend->captured.isEmpty());   // auch die Frage nach dem Modus schreibt nichts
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
    /// die Datei an. Der Name enthielte sonst ein Kommando.
    void realShellReceivesTheNameAndWaits_data()
    {
        QTest::addColumn<QString>("shell");
        for (const char *sh : {"sh", "dash", "bash", "zsh"}) QTest::newRow(sh) << QStringLiteral("/bin/") + QLatin1String(sh);
    }
    void realShellReceivesTheNameAndWaits()
    {
#ifdef Q_OS_WIN
        QSKIP("Braucht ein PTY mit messbarem Vordergrund; ohne ihn gilt nie die freie Form (tst_pathreader).");
#endif
        QFETCH(QString, shell);
        if (!QFile::exists(shell)) QSKIP(qPrintable(QStringLiteral("Die Shell „%1“ gibt es auf diesem Rechner nicht.").arg(shell)));
        using shellquote::Style;
        Shell sh(shell);
        const QString name = QStringLiteral("a'b $(touch AUSGEFUEHRT) !x.txt");
        QVERIFY(sh.put(name, "INHALT-KAM-AN\n"));
        sh.start();
        QVERIFY2(sh.waitFree(), qPrintable(sh.screen()));
        QCOMPARE(sh.session.pathTarget().style, Style::Posix);
        const auto nothing = [&] { return !sh.session.pathTarget().accepts; };
        const auto foreign = [&] { return sh.pty->foregroundProcessGroup() != sh.pty->processId(); };

        // Ein Programm, das keine Einfügung erwartet: nichts, auch wenn es selbst eine Marke schreibt.
        QVERIFY(sh.put("ahmt", "#!/bin/sh\nprintf '\\033]133;A\\007'\ntouch ahmt.laeuft\nexec sleep 30\n", true));
        QVERIFY(sh.during("./ahmt", [&] { return sh.has("ahmt.laeuft") && foreign() && nothing(); }));
        // Ein Skript heißt wie eine Shell, aber es liest ein Programm darin.
        QVERIFY(sh.put("huelle", "#!/bin/sh\nsh -c 'touch laeuft; exec cat' >/dev/null\necho ende\n", true));
        QVERIFY(sh.during("./huelle", [&] { return sh.has("laeuft") && nothing(); }));
        // Eine Shell in einem eingebauten Lesebefehl, im Skript und getippt.
        QVERIFY(sh.put("fragt", "#!/bin/sh\ntouch fragt.laeuft\nread x\n", true));
        QVERIFY(sh.during("./fragt", [&] { return sh.has("fragt.laeuft") && foreign() && nothing(); }));
        QVERIFY(sh.during("touch liest; read x", [&] { return sh.has("liest") && !foreign() && nothing(); }));
        // Ein Agent: nur in der Einfügeklammer und nur die strenge Form. Per Pfad, nie ein echter.
        QVERIFY(sh.put("claude", "#!/bin/sh\nprintf '\\033[?2004h'\nexec sleep 30\n", true));
        QVERIFY(sh.during("./claude 30", [&] {
            const auto t = sh.session.pathTarget();
            return foreign() && t.accepts && t.style == Style::Strict;
        }));
        sh.session.screen()->inputWrite("\x1b[?2004l");   // der abgebrochene räumte seinen Modus nicht auf

        // Der Drop. Ohne Enter läuft nichts: Ein zweiter, eigener Befehl danach antwortet, der erste nicht.
        const auto dropName = [&] { return sh.item.dropUrls({QUrl::fromLocalFile(sh.home.filePath(name))}); };
        QVERIFY(sh.waitFree());
        QVERIFY2(dropName(), qPrintable(sh.item.linkNotice()));
        QVERIFY(!sh.free());   // jetzt steht etwas in der Zeile
        QTRY_VERIFY(sh.screen().contains("x.txt"));
        QVERIFY(sh.interrupt());
        sh.session.writeFromUser("echo ZWEI''TER\r");
        QTRY_VERIFY(sh.screen().contains("ZWEITER"));
        QVERIFY2(!sh.has("AUSGEFUEHRT"), "ohne Enter ausgeführt");
        // Erst die Datei auf die leere Zeile, dann den Befehl davor, wie es der Satz sagt.
        QVERIFY(sh.waitFree());
        QVERIFY2(dropName(), qPrintable(sh.item.linkNotice()));
        const bool editor = shell.endsWith("bash") || shell.endsWith("zsh");
        if (editor) sh.session.writeFromUser("\x01");
        sh.session.writeFromUser(editor ? "cat \r" : "\r");
        if (editor) QTRY_VERIFY2(sh.screen().contains("INHALT-KAM-AN"), qPrintable(sh.screen()));
        QVERIFY(sh.waitFree());   // die Zeile ist abgearbeitet
        QVERIFY2(!sh.has("AUSGEFUEHRT"), "der Name wurde als Kommando ausgeführt");
    }

    /// Jedes Byte zählt, gleich woher es kommt: Danach gilt die Zeile nicht mehr als leer.
    void everySourceEndsTheProof()
    {
#ifdef Q_OS_WIN
        QSKIP("Braucht ein PTY mit messbarem Vordergrund; ohne ihn gilt nie die freie Form (tst_pathreader).");
#endif
        Shell sh("/bin/sh");
        sh.start();
        Session &s = sh.session;
        const QList<std::pair<const char *, std::function<void()>>> sources{
            {"Taste", [&] { s.writeFromUser("x"); }},
            {"Einfügen", [&] { s.pasteFromUser("x"); }},
            {"MCP", [&] { s.write("x"); }},
            {"MCP mit Einfügung", [&] { s.writePasted("x"); }},
            {"Warteschlange", [&] { s.writeWithEnter("true", 0); }},
            {"Antwort des Terminals", [&] { s.screen()->inputWrite("\x1b[c"); }},
            {"Strg+C als Text", [&] { s.write("\x03"); }},
        };
        for (const auto &[what, send] : sources) {
            QVERIFY2(sh.waitFree() || sh.interrupt(), what);
            send();
            QVERIFY2(!sh.free(), what);
            QVERIFY2(sh.interrupt(), what);
        }
        // Eine nachgeahmte Marke, während etwas in der Zeile steht, belegt nichts.
        s.writeFromUser("echo \"");
        s.screen()->inputWrite("\x1b]133;A\x07");
        QVERIFY(!sh.free());

        // Das Startskript: Mehrere Zeilen auf einmal sind vorausgetippt.
        Shell scripted("/bin/sh");
        scripted.session.setLoginScript("true\necho \"");
        scripted.start();
        QTRY_VERIFY(scripted.screen().contains("echo \""));
        QVERIFY(!scripted.free());
        // Ohne Marken: nie frei, mit dem Satz dazu.
        Shell silent("/bin/sh", false);
        silent.start();
        QTRY_VERIFY(silent.screen().contains("bereit>"));
        QCOMPARE(silent.session.pathTarget().why, pathreader::Why::NoShellMarks);
        QVERIFY(!silent.session.pathTarget().accepts);
    }

    /// Die Grenze des Kerns gilt auch für den Drop: Eine Shell ohne Zeileneditor nähme mehr nicht an.
    void lineLimitReachesTheDrop()
    {
#ifdef Q_OS_WIN
        QSKIP("Den zeilenweisen Modus des Terminals gibt es unter Windows so nicht.");
#endif
        if (!QFile::exists("/bin/dash")) QSKIP("Die Shell „/bin/dash“ gibt es auf diesem Rechner nicht.");
        Shell sh("/bin/dash");
        sh.start();
        QVERIFY(sh.waitFree());
        const int limit = sh.pty->lineLimit();
        QVERIFY(limit > 0);
        QVERIFY(!sh.item.dropUrls({QUrl::fromLocalFile("/" + QString(limit, 'x'))}));
        QVERIFY(sh.item.linkNotice().contains(QStringLiteral("zu lang")));
        QVERIFY(sh.free());   // nichts ging hinaus
        QVERIFY(sh.item.dropUrls({QUrl::fromLocalFile("/" + QString(limit - 10, 'x'))}));
    }

    /// Ein Programm, das über den Kern zeilenweise liest, bekommt höchstens `lineLimit` Bytes; was
    /// darüber ist, verschwindet still. Gemessen, nicht angenommen: Genau die Grenze kommt noch an.
    void lineModeCutsLongLines()
    {
#ifdef Q_OS_WIN
        QSKIP("Den zeilenweisen Modus des Terminals gibt es unter Windows so nicht.");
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
            pty->write(QByteArray(count, 'a'));
            QTest::qWait(50);   // erst die Zeile, dann das Ende (ein Zustand dazwischen ist von hier nicht zu sehen)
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
