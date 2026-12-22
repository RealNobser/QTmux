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

    /// Eine Datei dieses Rechners, wie das System sie schreibt, und das Wort dafür in der strengen Form.
    static QString path(const QString &rest)
    {
        return droptext::hostOs() == droptext::Os::Windows ? QStringLiteral("C:/tmp/") + rest : QStringLiteral("/tmp/") + rest;
    }
    static QUrl url(const QString &rest) { return QUrl::fromLocalFile(path(rest)); }
    static QByteArray word(const QString &rest)
    {
        const QString p = QDir::toNativeSeparators(path(rest));
        const bool bare = droptext::hostOs() == droptext::Os::Unix && !p.contains(QLatin1Char(' '));
        return (bare ? p : QLatin1Char('"') + p + QLatin1Char('"')).toUtf8();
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
        m.setUrls({url("eins zwei"), url("drei")});
        QVERIFY(!lit(w.left) && !lit(w.right));
        QVERIFY(enter(w.win, m, {50, 50}));
        QVERIFY(lit(w.left) && !lit(w.right));   // nur das Ziel leuchtet
        QCOMPARE(drop(w.win, m, {50, 50}), Qt::CopyAction);   // nie „Verschieben“
        QVERIFY(!lit(w.left));
        QCOMPARE(w.root->property("handled").toInt(), 1);
        // Attrappe ohne Prozess: Shell unbekannt, also doppelte Anführungszeichen.
        QCOMPARE(a.backend->captured, word("eins zwei") + ' ' + word("drei") + ' ');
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

    void pasteFrameIsUsed()
    {
        Pane a;
        a.session.screen()->inputWrite("\x1b[?2004h");
        QVERIFY(a.item.dropUrls({url("x")}));
        QCOMPARE(a.backend->captured, "\x1b[200~" + word("x") + " \x1b[201~");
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

    /// Kann in der Zeile eine Anführung offen sein, geht ein Name mit Leerzeichen erst, wenn die Zeile
    /// geleert ist. Zwei Drops hintereinander stören sich nicht.
    void openQuoteIsRespected()
    {
        Pane a;
        a.session.writeFromUser("cat ");
        QVERIFY(a.item.dropUrls({url("eins zwei")}));
        QVERIFY(a.item.dropUrls({url("drei vier")}));
        a.session.writeFromUser("echo \"");
        a.backend->captured.clear();
        QVERIFY(!a.item.dropUrls({url("eins zwei")}));
        QVERIFY2(a.item.linkNotice().contains(QStringLiteral("Strg+C")), qPrintable(a.item.linkNotice()));
        QVERIFY(a.backend->captured.isEmpty());
        a.session.writeFromUser("\x03");
        QVERIFY(a.item.dropUrls({url("eins zwei")}));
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
        QCOMPARE(a.backend->captured, word("x") + ' ');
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

    /// An einer echten Shell im echten PTY: Der Text steht in der Zeile, nichts wird ausgeführt, bis
    /// der Mensch Enter drückt; dann kommt genau die Datei an. Der Name enthielte sonst ein Kommando.
    /// Mit Shell-Integration (bash, zsh) belegt die Shell selbst ihren Prompt, ohne (sh) gilt die strenge Form.
    void realShellReceivesTheNameAndWaits_data()
    {
        QTest::addColumn<QString>("shell");
        QTest::addColumn<QString>("integration");
        QTest::newRow("sh") << QStringLiteral("/bin/sh") << QString();
        QTest::newRow("dash") << QStringLiteral("/bin/dash") << QString();
        QTest::newRow("bash") << QStringLiteral("/bin/bash") << QStringLiteral("qtmux.bash");
        QTest::newRow("zsh") << QStringLiteral("/bin/zsh") << QStringLiteral("qtmux.zsh");
    }
    void realShellReceivesTheNameAndWaits()
    {
#ifdef Q_OS_WIN
        QSKIP("Braucht ein PTY mit messbarem Vordergrund; unter Windows gilt immer die strenge Form (tst_pathreader).");
#endif
        QFETCH(QString, shell);
        QFETCH(QString, integration);
        if (!QFile::exists(shell)) QSKIP(qPrintable(QStringLiteral("Die Shell „%1“ gibt es auf diesem Rechner nicht.").arg(shell)));
        using shellquote::Style;
        const bool reports = !integration.isEmpty();
        const Style prompt = reports ? Style::Posix : Style::Unknown;
        QTemporaryDir home;
        const QString made = home.filePath("AUSGEFUEHRT");
        const QString name = reports ? QStringLiteral("a'b $(touch AUSGEFUEHRT) !x.txt") : QStringLiteral("a'b ;touch AUSGEFUEHRT; x.txt");
        const auto put = [&home](const QString &file, const QByteArray &data, bool run = false) {
            QFile f(home.filePath(file));
            if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size()) return false;
            return !run || f.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        };
        QVERIFY(put(name, "INHALT-KAM-AN\n"));
        auto *pty = new PtyBackend;
        pty->setProgram(shell);
        pty->setWorkingDirectory(home.path());
        pty->setExtraEnv({"HOME=" + home.path(), "ZDOTDIR=" + home.path(), "HISTFILE=", "ENV="});
        Session s;
        TerminalItem item;
        s.attachBackend(pty, Session::Type::Shell, 200, 24);
        s.start(200, 24);
        item.setSession(&s);
        const auto lastLine = [&] { return s.screen()->screenText().trimmed().split('\n').last(); };
        const auto target = [&] { return s.pathTarget(); };
        if (reports) s.writeFromUser(". '" QTMUX_SOURCE_DIR "/shell-integration/" + integration.toUtf8() + "'\r");
        s.writeFromUser("PS1='bereit> '\r");
        // Am ENDE der letzten Zeile: Das Echo der getippten enthält den Text schon, bevor die Shell läuft,
        // und die dash schreibt ihn hinter ihren ersten Prompt.
        QTRY_VERIFY_WITH_TIMEOUT(lastLine().endsWith(QStringLiteral("bereit>")), 10000);
        // Der Prompt steht und ist zur Ruhe gekommen: Was man einer Shell davor tippt, verwirft sie.
        const auto atPrompt = [&](int tries = 400) {
            for (int calm = 0, n = 0; n < tries; ++n) {
                calm = lastLine().endsWith(QLatin1String("bereit>")) ? calm + 1 : 0;
                if (calm >= 6) return true;
                QTest::qWait(25);
            }
            return false;
        };
        const auto interrupt = [&] {
            // Ein Abbruch in dem Augenblick, bevor das Programm läuft, geht verloren.
            for (int k = 0; k < 10; ++k) {
                s.writeFromUser("\x03");
                if (atPrompt(40)) return true;
            }
            return false;
        };
        // Tippt das Kommando, bis `seen` gilt, und bricht es danach ab.
        const auto during = [&](const QByteArray &line, const std::function<bool()> &seen) {
            for (int attempt = 0; attempt < 5; ++attempt) {
                if (!atPrompt()) return false;
                s.writeFromUser(line + "\r");
                const bool ok = QTest::qWaitFor(seen, 2000);
                const bool back = interrupt();
                if (ok) return back;
            }
            return false;
        };
        const auto refused = [&] { return !target().accepts; };
        const auto strict = [&] { return target().style == Style::Unknown; };
        QVERIFY(interrupt());   // die Zeile davor trug Anführungszeichen
        QTRY_COMPARE(target().style, prompt);
        QVERIFY(target().accepts && target().lineClean);

        // Ein Programm, das keine Einfügung erwartet: gar nichts.
        QVERIFY(during("sleep 30", refused));
        QTRY_COMPARE(target().style, prompt);
        // Ein Skript heißt wie eine Shell, aber es liest ein Programm darin. Erst nachsehen, wenn
        // dieses läuft (es legt eine Datei an).
        QVERIFY(put("huelle", "#!/bin/sh\nsh -c 'touch laeuft; exec cat' >/dev/null\necho ende\n", true));
        QVERIFY(during("./huelle", [&] { return QFile::exists(home.filePath("laeuft")) && refused(); }));
        // Eines, das in einem eingebauten Befehl wartet, sieht von außen aus wie eine Shell am Prompt.
        QVERIFY(put("fragt", "#!/bin/sh\ntouch fragt.laeuft\nread x\n", true));
        QVERIFY(during("./fragt", [&] {
            return QFile::exists(home.filePath("fragt.laeuft")) && !Pty::processGroupHasOthers(pty->foregroundProcessGroup())
                   && pty->foregroundProcessGroup() != pty->processId() && strict();
        }));
        QVERIFY(during("read x", [&] { return !lastLine().endsWith(QLatin1String("bereit>")) && strict(); }));
        QTRY_COMPARE(target().style, prompt);
        // Ein Agent: solange er selbst im Vordergrund läuft und die Einfügeklammer will. Per Pfad, nie ein
        // echter aus dem Suchpfad.
        QVERIFY(put("claude", "#!/bin/sh\nprintf '\\033[?2004h'\nexec sleep 30\n", true));
        QVERIFY(during("./claude 30", [&] {
            s.refreshAgentPresence();
            const QString running = Pty::processName(pty->foregroundProcessGroup());
            return running == QLatin1String("sleep") && s.agentId() == QLatin1String("claude") && target().accepts
                   && target().style == Style::Posix;
        }));
        QVERIFY(!s.agentId().isEmpty());          // der Vermerk steht noch, der Agent ist fort
        QVERIFY(during("sleep 30", strict));
        s.screen()->inputWrite("\x1b[?2004l");   // der abgebrochene Agent räumte seinen Modus nicht auf
        QTRY_COMPARE(target().style, prompt);

        // Der Drop selbst. Ohne Enter läuft nichts: Ein zweiter, eigener Befehl danach antwortet, der erste
        // nicht.
        const auto screen = [&] { return s.screen()->screenText(); };
        const auto dropName = [&] {
            s.writeFromUser("cat ");
            return item.dropUrls({QUrl::fromLocalFile(home.filePath(name))});
        };
        QVERIFY(atPrompt());
        QVERIFY2(dropName(), qPrintable(item.linkNotice()));
        QTRY_VERIFY(screen().contains("x.txt"));
        QVERIFY(interrupt());
        s.writeFromUser("echo ZWEI''TER\r");
        QTRY_VERIFY(screen().contains("ZWEITER"));
        QVERIFY2(!screen().contains("INHALT-KAM-AN") && !QFile::exists(made), "ohne Enter ausgeführt");
        QVERIFY(interrupt());
        QVERIFY2(dropName(), qPrintable(item.linkNotice()));
        s.writeFromUser("\r");
        QTRY_VERIFY2(screen().contains("INHALT-KAM-AN"), qPrintable(screen()));
        QVERIFY2(!QFile::exists(made), "der Name wurde als Kommando ausgeführt");
        pty->terminate();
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
            QTest::qWait(100);   // erst die Zeile, dann das Ende: sonst hilft der Puffer davor mit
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

    /// Was sich nicht messen lässt, bleibt streng; ein Agent ohne Einfügeklammer bekommt nichts.
    void withoutMeasuringItStaysStrict()
    {
        using shellquote::Style;
        Pane a;
        QCOMPARE(a.session.pathTarget().style, Style::Unknown);
        QVERIFY(a.session.pathTarget().accepts);
        a.session.setProgramAgent("claude");
        QVERIFY(!a.item.dropUrls({url("x")}));
        QVERIFY(a.item.linkNotice().contains(QStringLiteral("keine Einfügung erwartet")));
        a.session.screen()->inputWrite("\x1b[?2004h");
        a.backend->captured.clear();
        QVERIFY(a.session.pathTarget().accepts);
        QVERIFY(a.backend->captured.isEmpty());   // die Frage nach dem Modus schreibt nichts
        QCOMPARE(a.session.pathTarget().style, Style::Unknown);
        // Ein vermerkter Agent, von dem niemand weiß, ob er noch läuft.
        Pane b;
        b.session.writeFromUser("claude\r");
        QVERIFY(!b.session.agentId().isEmpty());
        QCOMPARE(b.session.pathTarget().style, Style::Unknown);
        // Auch eine Marke genügt nicht, solange der Vordergrund nicht messbar ist.
        b.session.screen()->inputWrite("\x1b]133;A\x07");
        QCOMPARE(b.session.pathTarget().style, Style::Unknown);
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
