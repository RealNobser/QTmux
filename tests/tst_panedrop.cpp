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
        m.setUrls({QUrl::fromLocalFile("/tmp/eins zwei"), QUrl::fromLocalFile("/tmp/drei")});
        QVERIFY(!lit(w.left) && !lit(w.right));
        QVERIFY(enter(w.win, m, {50, 50}));
        QVERIFY(lit(w.left) && !lit(w.right));   // nur das Ziel leuchtet
        QCOMPARE(drop(w.win, m, {50, 50}), Qt::CopyAction);   // nie „Verschieben“
        QVERIFY(!lit(w.left));
        QCOMPARE(w.root->property("handled").toInt(), 1);
        // Attrappe ohne Prozess: Shell unbekannt, also doppelte Anführungszeichen.
#ifndef Q_OS_WIN
        QCOMPARE(a.backend->captured, QByteArray("\"/tmp/eins zwei\" /tmp/drei "));
#endif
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
        QVERIFY(a.item.dropUrls({QUrl::fromLocalFile("/tmp/x")}));
        QCOMPARE(all.count(), 0);
        QVERIFY(!a.backend->captured.isEmpty());
    }

    void pasteFrameIsUsed()
    {
        Pane a;
        a.session.screen()->inputWrite("\x1b[?2004h");
        QVERIFY(a.item.dropUrls({QUrl::fromLocalFile("/tmp/x")}));
#ifndef Q_OS_WIN
        QCOMPARE(a.backend->captured, QByteArray("\x1b[200~/tmp/x \x1b[201~"));
#endif
    }

    void refusedDropsSayWhyAndTypeNothing()
    {
        Pane a;
        QVERIFY(!a.item.dropUrls({QUrl("https://example.org/x.png")}));
        QVERIFY(!a.item.linkNotice().isEmpty());
        QVERIFY(!a.item.dropUrls({QUrl::fromLocalFile("/tmp/a\nb")}));
        QVERIFY(a.item.linkNotice().contains(QStringLiteral("Zeilenumbruch")));
        QVERIFY(a.backend->captured.isEmpty());
        QVERIFY(!a.session.ownerTyping());
        // Beendete Sitzung.
        a.backend->terminate();
        QVERIFY(!a.item.dropUrls({QUrl::fromLocalFile("/tmp/x")}));
        QVERIFY(a.item.linkNotice().contains(QStringLiteral("beendet")));
        QVERIFY(a.backend->captured.isEmpty());
        TerminalItem empty;
        QVERIFY(!empty.dropUrls({QUrl::fromLocalFile("/tmp/x")}));
    }

    void sshSaysWhoseFileItIs()
    {
        Pane a(Session::Type::Ssh);
        QVERIFY(a.item.dropUrls({QUrl::fromLocalFile("/tmp/x")}));
        QVERIFY(!a.backend->captured.isEmpty());
        QVERIFY(a.item.linkNotice().contains(QStringLiteral("diesem Rechner")));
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

#ifndef Q_OS_WIN
    /// An einer echten Shell im echten PTY: Der Text steht in der Zeile, nichts wird ausgeführt, bis
    /// der Mensch Enter drückt; dann kommt genau die Datei an. Der Name enthielte sonst ein Kommando.
    void realShellReceivesTheNameAndWaits_data()
    {
        QTest::addColumn<QString>("shell");
        QTest::newRow("sh") << QStringLiteral("/bin/sh");
        QTest::newRow("bash") << QStringLiteral("/bin/bash");
        QTest::newRow("zsh") << QStringLiteral("/bin/zsh");
    }
    void realShellReceivesTheNameAndWaits()
    {
        QFETCH(QString, shell);
        if (!QFile::exists(shell)) QSKIP("Diese Shell gibt es hier nicht.");
        QTemporaryDir home;
        const QString made = home.filePath("AUSGEFUEHRT");
        const QString name = QStringLiteral("a'b $(touch AUSGEFUEHRT) !x.txt");
        {
            QFile f(home.filePath(name));
            QVERIFY(f.open(QIODevice::WriteOnly) && f.write("INHALT-KAM-AN\n") > 0);
        }
        auto *pty = new PtyBackend;
        pty->setProgram(shell);
        pty->setWorkingDirectory(home.path());
        pty->setExtraEnv({"HOME=" + home.path(), "ZDOTDIR=" + home.path(), "HISTFILE=", "ENV="});
        Session s;
        TerminalItem item;
        s.attachBackend(pty, Session::Type::Shell, 200, 24);
        s.start(200, 24);
        item.setSession(&s);
        s.writeFromUser("PS1='bereit> '\r");
        // Am ZEILENANFANG: Das Echo der getippten Zeile enthält den Text schon, bevor die Shell läuft.
        QTRY_VERIFY_WITH_TIMEOUT(s.screen()->screenText().split('\n').contains(QStringLiteral("bereit>"))
                                     || s.screen()->screenText().contains("\nbereit> "), 10000);
        QTRY_COMPARE(s.pathStyle(), shellquote::Style::Posix);
        // Der Prompt steht und ist zur Ruhe gekommen: Was man einer Shell davor tippt, verwirft sie.
        const auto atPrompt = [&](int tries = 400) {
            const auto lastLine = [&] { return s.screen()->screenText().trimmed().split('\n').last(); };
            for (int calm = 0, n = 0; n < tries; ++n) {
                calm = lastLine() == QLatin1String("bereit>") ? calm + 1 : 0;
                if (calm >= 6) return true;
                QTest::qWait(25);
            }
            return false;
        };
        // Tippt das Kommando, bis `seen` gilt, und bricht es danach ab.
        const auto during = [&](const QByteArray &line, const std::function<bool()> &seen) {
            for (int attempt = 0; attempt < 5; ++attempt) {
                if (!atPrompt()) return false;
                s.writeFromUser(line + "\r");
                const bool ok = QTest::qWaitFor(seen, 2000);
                // Ein Abbruch in dem Augenblick, bevor das Programm läuft, geht verloren.
                bool back = false;
                for (int k = 0; k < 10 && !back; ++k) {
                    s.writeFromUser("\x03");
                    back = atPrompt(40);
                }
                if (ok) return back;
            }
            return false;
        };
        const auto style = [&](shellquote::Style want) { return [&s, want] { return s.pathStyle() == want; }; };
        // Hält ein anderes Programm das Terminal, gilt nur, was überall gleich ankommt.
        QVERIFY(during("sleep 30", style(shellquote::Style::Unknown)));
        QTRY_COMPARE(s.pathStyle(), shellquote::Style::Posix);
        // Ein Skript heißt wie eine Shell, aber es liest ein Programm darin. Erst nachsehen, wenn
        // dieses läuft (es legt eine Datei an).
        {
            QFile f(home.filePath("huelle"));
            QVERIFY(f.open(QIODevice::WriteOnly) && f.write("#!/bin/sh\nsh -c 'touch laeuft; exec cat' >/dev/null\necho ende\n") > 0);
            f.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        }
        QVERIFY(during("./huelle", [&] {
            return QFile::exists(home.filePath("laeuft")) && s.pathStyle() == shellquote::Style::Unknown;
        }));
        QTRY_COMPARE(s.pathStyle(), shellquote::Style::Posix);
        // Eine darin gestartete Shell am Prompt.
        QVERIFY(atPrompt());
        s.writeFromUser("PS1='innen> ' /bin/bash --norc\r");
        QTRY_VERIFY(s.screen()->screenText().trimmed().split('\n').last() == QLatin1String("innen>"));
        QTRY_COMPARE(s.pathStyle(), shellquote::Style::Posix);
        s.writeFromUser("exit\r");
        QVERIFY(atPrompt());
        // Ein Agent: erst, wenn er selbst gesehen wurde, und danach nicht mehr.
        QVERIFY(QFile::link("/bin/sleep", home.filePath("claude")));
        // Per Pfad: nie ein echter Agent aus dem Suchpfad. Gewartet wird, bis das Programm selbst
        // läuft; davor hält für einen Augenblick eine Kopie der Shell das Terminal.
        QVERIFY(during("./claude 30", [&] {
            s.refreshAgentPresence();
            const QString name = Pty::processName(pty->foregroundProcessGroup());
            return !name.isEmpty() && !isShellProcessName(name) && s.agentId() == QLatin1String("claude")
                   && s.pathStyle() == shellquote::Style::Posix;
        }));
        QVERIFY(!s.agentId().isEmpty());          // der Vermerk steht noch, der Agent ist fort
        QVERIFY(during("sleep 30", style(shellquote::Style::Unknown)));
        QTRY_COMPARE(s.pathStyle(), shellquote::Style::Posix);
        QVERIFY(atPrompt());
        s.writeFromUser("cat ");
        QVERIFY(item.dropUrls({QUrl::fromLocalFile(home.filePath(name))}));
        QTRY_VERIFY(s.screen()->screenText().contains("!x.txt"));
        QTest::qWait(400);
        QVERIFY2(!s.screen()->screenText().contains("INHALT-KAM-AN"), "ohne Enter ausgeführt");
        s.writeFromUser("\r");
        QTRY_VERIFY2(s.screen()->screenText().contains("INHALT-KAM-AN"), qPrintable(s.screen()->screenText()));
        QVERIFY2(!QFile::exists(made), "der Name wurde als Kommando ausgeführt");
        pty->terminate();
    }
#endif

    /// Die Regel folgt der Sitzung: im Agenten POSIX, am Prompt die Shell.
    void styleFollowsTheSession()
    {
        Pane a;
        QCOMPARE(a.session.pathStyle(), shellquote::Style::Unknown);
        a.session.setProgramAgent("claude");
        QCOMPARE(a.session.pathStyle(), shellquote::Style::Posix);
        // Ein vermerkter Agent, von dem niemand weiß, ob er noch läuft: nicht die freiere Form.
        Pane b;
        b.session.writeFromUser("claude\r");
        QVERIFY(!b.session.agentId().isEmpty());
        QCOMPARE(b.session.pathStyle(), shellquote::Style::Unknown);
        Pane ssh(Session::Type::Ssh);
        QCOMPARE(ssh.session.pathStyle(), shellquote::Style::Unknown);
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
