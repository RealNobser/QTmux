#include <QtTest>
#include <QClipboard>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QWheelEvent>
#include <QGuiApplication>
#include <QHoverEvent>
#include <QMouseEvent>
#include <QQuickWindow>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTemporaryDir>

#include "ITerminalBackend.h"
#include "Session.h"
#include "TerminalItem.h"
#include "VtScreen.h"

using namespace qtmux;

namespace {
// Kein Prozess: Die Bytes kommen direkt in den VtScreen der Session.
class FakeBackend final : public ITerminalBackend {
public:
    bool start(int, int) override { return true; }
    void write(const QByteArray &data) override { written += data; }
    QByteArray written;
    void resize(int, int) override {}
    void terminate() override {}
};
} // namespace

/// Das echte TerminalItem mit echten Maus-Ereignissen, ohne Fenster: Trägt der Weg von der
/// Geste bis zum Öffnen, und erreicht die Auswahl-Regel den Bildschirm? Die Regeln selbst prüfen
/// tst_terminalselection und tst_screenlinks; hier geht es um die Verdrahtung. Läuft auf allen
/// drei Plattformen; `QDesktopServices::setUrlHandler` fängt das Öffnen ab, das Ausführen durch
/// das Betriebssystem bleibt der Gegenprobe an der lebenden Instanz vorbehalten.
class TestTerminalItem : public QObject {
    Q_OBJECT
public slots:
    void onOpen(const QUrl &url) { m_opened << url; }

private:
    QList<QUrl> m_opened;

    struct Fixture {
        Session session;
        TerminalItem item;
        QStringList revealed;
        Fixture() {
            session.attachBackend(new FakeBackend, Session::Type::Shell, 80, 24);
            item.setSession(&session);
            item.setSize(QSizeF(item.cellWidth() * 60 + 1, item.cellHeight() * 10 + 1));
            item.setRevealFunction([this](const QString &t) { revealed << t; return true; });
        }
        bool ready() const {
            VtScreen *sc = session.screen();
            return sc && sc->cols() == 60 && sc->rows() == 10;
        }
        void feed(const QByteArray &bytes) { session.screen()->inputWrite(bytes); }
        QPointF at(int col, int row) const {
            return QPointF((col + 0.5) * item.cellWidth(), (row + 0.5) * item.cellHeight());
        }
        void hover(const QPointF &pos) {
            QHoverEvent ev(QEvent::HoverMove, pos, pos, pos, Qt::NoModifier);
            QCoreApplication::sendEvent(&item, &ev);
        }
        void mouse(QEvent::Type type, const QPointF &pos, Qt::KeyboardModifiers mods = Qt::NoModifier) {
            const Qt::MouseButton button = type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
            const Qt::MouseButtons buttons = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton;
            QMouseEvent ev(type, pos, pos, pos, button, buttons, mods);
            QCoreApplication::sendEvent(&item, &ev);
        }
        void click(const QPointF &pos, Qt::KeyboardModifiers mods = Qt::NoModifier) {
            mouse(QEvent::MouseButtonPress, pos, mods);
            mouse(QEvent::MouseButtonRelease, pos, mods);
        }
        void drag(const QPointF &from, const QPointF &to) {
            mouse(QEvent::MouseButtonPress, from);
            mouse(QEvent::MouseMove, to);
            mouse(QEvent::MouseButtonRelease, to);
        }
        QString copied() {
            QGuiApplication::clipboard()->clear();
            item.copy();
            return QGuiApplication::clipboard()->text();
        }
    };

    // So meldet eine Shell ihr Arbeitsverzeichnis (OSC 7).
    static QByteArray cwdReport(const QString &path) {
        return "\033]7;" + QUrl::fromLocalFile(path).toEncoded() + "\033\\";
    }

    // Eine lokale Datei, die es nicht geben muss. Unter Windows mit Laufwerk: Ohne eines meint die
    // Adresse dort keinen Ort und öffnet nicht (QTMUX-188, s. fileUrlWithoutDrive).
    static QString someLocalFile() {
#ifdef Q_OS_WIN
        return QStringLiteral("C:/tmp/x.txt");
#else
        return QStringLiteral("/tmp/x.txt");
#endif
    }
    static QByteArray someFileUrl() {
        const QByteArray path = someLocalFile().toUtf8();
        return (path.startsWith('/') ? "file://" : "file:///") + path;
    }

    static Qt::KeyboardModifiers revealMods() {
#if defined(Q_OS_MACOS)
        return Qt::ControlModifier | Qt::AltModifier;
#else
        return Qt::ControlModifier | Qt::ShiftModifier;
#endif
    }

private slots:
    void initTestCase() {
        QDesktopServices::setUrlHandler(QStringLiteral("https"), this, "onOpen");
        QDesktopServices::setUrlHandler(QStringLiteral("file"), this, "onOpen");
    }
    void cleanupTestCase() {
        QDesktopServices::unsetUrlHandler(QStringLiteral("https"));
        QDesktopServices::unsetUrlHandler(QStringLiteral("file"));
    }
    void init() { m_opened.clear(); }

    // --- Links: die Gesten am Item ---------------------------------------------------------
    void ctrlClickOpensAUrl() {
        Fixture f;
        QTRY_VERIFY(f.ready());
        f.feed("siehe https://example.com/x hier\r\n");
        f.hover(f.at(10, 0));
        QCOMPARE(f.item.hoverLinkTarget(), QStringLiteral("https://example.com/x"));
        f.click(f.at(10, 0), Qt::ControlModifier);
        QCOMPARE(m_opened, QList<QUrl>{QUrl(QStringLiteral("https://example.com/x"))});
        QVERIFY(f.item.linkNotice().contains(QStringLiteral("https://example.com/x")));
        QVERIFY(!f.item.hasSelection());
    }

    void plainClickDoesNotOpen() {
        Fixture f;
        QTRY_VERIFY(f.ready());
        f.feed("siehe https://example.com/x hier\r\n");
        f.hover(f.at(10, 0));
        f.click(f.at(10, 0));
        QVERIFY(m_opened.isEmpty());
        QVERIFY(f.item.linkNotice().isEmpty());
    }

    void gestureWorksWithoutAPriorHover() {
        // Der Klick darf nicht vom Hover abhängen: Ein Ereignis kann verloren gehen, etwa wenn
        // das Fenster gerade erst aktiv wird.
        Fixture f;
        QTRY_VERIFY(f.ready());
        f.feed("https://example.com/x\r\n");
        f.click(f.at(3, 0), Qt::ControlModifier);
        QCOMPARE(m_opened.size(), 1);
    }

    void gestureBeatsAppMouse() {
        // Eine Anwendung mit Maus (Vollbild-Agent): Die Geste bleibt bei QTmux und erreicht die
        // Anwendung nicht, ein normaler Klick dagegen schon.
        Fixture f;
        QTRY_VERIFY(f.ready());
        QByteArray fromApp;
        QObject::connect(f.session.screen(), &VtScreen::outputToPty, &f.item,
                         [&fromApp](const QByteArray &b) { fromApp += b; });
        f.feed("\033[?1049h\033[?1000h\033[?1006h\033[1;1Hhttps://example.com/x");
        f.hover(f.at(3, 0));
        QCOMPARE(f.item.hoverLinkTarget(), QStringLiteral("https://example.com/x"));
        f.click(f.at(3, 0), Qt::ControlModifier);
        QCOMPARE(m_opened.size(), 1);
        QVERIFY2(fromApp.isEmpty(), fromApp.constData());
        f.click(f.at(3, 0));
        QCOMPARE(m_opened.size(), 1);
        QVERIFY(fromApp.contains("\033[<"));
    }

    void revealOnAUrlSaysWhyNothingHappens() {
        // Einer der Fälle hinter „geht nicht immer“: Auf einer URL kann die Geste nichts zeigen.
        Fixture f;
        QTRY_VERIFY(f.ready());
        f.feed("https://example.com/x\r\n");
        f.click(f.at(3, 0), revealMods());
        QVERIFY(m_opened.isEmpty());
        QVERIFY(f.revealed.isEmpty());
        QVERIFY(!f.item.linkNotice().isEmpty());
    }

    void revealAndOpenOnAFile() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = QDir(dir.path()).absoluteFilePath(QStringLiteral("datei.txt"));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.close();

        Fixture f;
        QTRY_VERIFY(f.ready());
        // Der Pfad darf die Zeile sprengen; Hauptsache, der weiche Umbruch trägt.
        f.feed(path.toUtf8() + "\r\n");
        const QFileInfo fi(path);
        f.click(f.at(3, 0), revealMods());
        QCOMPARE(f.revealed.size(), 1);
        QCOMPARE(QFileInfo(f.revealed.first()).canonicalFilePath(), fi.canonicalFilePath());
        f.click(f.at(3, 0), Qt::ControlModifier);
        QCOMPARE(m_opened.size(), 1);
        QVERIFY(m_opened.first().isLocalFile());
    }

    void missingTheLinkIsReported() {
        Fixture f;
        QTRY_VERIFY(f.ready());
        f.feed("siehe https://example.com/x hier\r\n");
        f.click(f.at(1, 0), Qt::ControlModifier);
        QVERIFY(m_opened.isEmpty());
        QVERIFY(!f.item.linkNotice().isEmpty());
        // Daneben geklickt heißt: der Klick läuft normal weiter, Ziehen markiert also.
        f.mouse(QEvent::MouseButtonPress, f.at(0, 0), Qt::ControlModifier);
        f.mouse(QEvent::MouseMove, f.at(4, 0), Qt::ControlModifier);
        f.mouse(QEvent::MouseButtonRelease, f.at(4, 0), Qt::ControlModifier);
        QVERIFY(f.item.hasSelection());
    }

    void refusalByTheSystemIsReported() {
        if (QGuiApplication::platformName() != QLatin1String("offscreen"))
            QSKIP("Nur offscreen lehnt openUrl verlässlich ab");
        Fixture f;
        QTRY_VERIFY(f.ready());
        f.feed("ftp://example.com/x\r\n");
        f.click(f.at(3, 0), Qt::ControlModifier);
        QVERIFY(f.item.linkNotice().contains(QStringLiteral("ftp://example.com/x")));
        QVERIFY(!f.item.linkNotice().startsWith(QStringLiteral("Wird")));
    }

    // --- Links: zeitweises Versagen ----------------------------------------------------------
    void clickOpensWhatThePillNames() {
        // Der Pfad wird gegen das Arbeitsverzeichnis aufgelöst. Ändert es sich oder ist es gerade
        // nicht lesbar, darf der Klick nicht anders entscheiden als die Pille.
        QTemporaryDir a, b;
        QVERIFY(a.isValid() && b.isValid());
        QVERIFY(QDir(a.path()).mkpath(QStringLiteral("unter")));
        QFile file(QDir(a.path()).filePath(QStringLiteral("unter/datei.txt")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.close();

        Fixture f;
        QTRY_VERIFY(f.ready());
        f.feed("\033]7;" + QUrl::fromLocalFile(QDir(a.path()).absolutePath()).toEncoded() + "\033\\");
        f.feed("unter/datei.txt\r\n");
        f.hover(f.at(3, 0));
        const QString pill = f.item.hoverLinkTarget();
        QVERIFY(!pill.isEmpty());
        f.feed("\033]7;" + QUrl::fromLocalFile(QDir(b.path()).absolutePath()).toEncoded() + "\033\\");
        f.click(f.at(3, 0), Qt::ControlModifier);
        QCOMPARE(m_opened.size(), 1);
        QCOMPARE(m_opened.first().toLocalFile(), pill);
    }

    void clickOpensTheLocalPathNotTheForeignUrlText() {
        // Anfrage und Fragment gingen sonst als Text an die Shell, an der Pfad-Prüfung vorbei.
        Fixture f;
        QTRY_VERIFY(f.ready());
        f.feed(someFileUrl() + "?a=1#b\r\n");
        f.click(f.at(3, 0), Qt::ControlModifier);
        QCOMPARE(m_opened.size(), 1);
        QVERIFY(!m_opened.first().hasQuery());
        QVERIFY(!m_opened.first().hasFragment());
        QCOMPARE(m_opened.first().toLocalFile(), someLocalFile());
    }

    void emojiBeforeALinkAtTheItem() {
        Fixture f;
        QTRY_VERIFY(f.ready());
        f.feed("\xF0\x9F\x98\x80 https://example.com/x\r\n");
        f.click(f.at(2, 0), Qt::ControlModifier);   // das Leerzeichen davor
        QVERIFY(m_opened.isEmpty());
        f.click(f.at(3, 0), Qt::ControlModifier);   // das h
        QCOMPARE(m_opened.size(), 1);
    }

    void softWrappedLinkFromItsSecondRow() {
        Fixture f;
        QTRY_VERIFY(f.ready());
        const QByteArray url = "https://example.com/" + QByteArray(70, 'a');
        f.feed(url + "\r\n");
        f.click(f.at(2, 1), Qt::ControlModifier);
        QCOMPARE(m_opened.size(), 1);
        QCOMPARE(m_opened.first().toString(), QString::fromLatin1(url));
    }

    // --- Vom Programm umbrochene Links (Owner-Befund 2026-11-13) ---------------------------
    void hardWrappedLinkIsNotOpenedAndSaysWhy() {
        // So schreibt Claude Code eine lange Adresse: bis in die letzte Spalte, dann per
        // Cursor in die nächste Zeile. 1.9.11 öffnete hier das abgeschnittene Stück.
        Fixture f;
        QTRY_VERIFY(f.ready());
        const QByteArray head = "https://example.com/" + QByteArray(38, 'a');      // 58 Zeichen ab Spalte 2
        f.feed("\033[1;3H" + head + "\r\033[2C\033[1B" + "bbbb/ende\r\n");
        f.hover(f.at(10, 0));
        QCOMPARE(f.item.hoverLinkTarget(), QString());                 // nichts wird als Link angeboten
        f.click(f.at(10, 0), Qt::ControlModifier);
        QVERIFY(m_opened.isEmpty());
        const QString notice = f.item.linkNotice();
        QVERIFY2(notice.contains(QStringLiteral("umbrochen")), qPrintable(notice));
        QVERIFY(!f.item.hasSelection());                               // der Klick ist verbraucht
        // Die Folgezeile meldet dasselbe, nicht „Kein Link an dieser Stelle“.
        f.click(f.at(4, 1), Qt::ControlModifier);
        QVERIFY(m_opened.isEmpty());
        QCOMPARE(f.item.linkNotice(), notice);
        // Gegenprobe: Daneben bleibt es bei der alten Meldung.
        f.feed("\r\nnur text\r\n");
        f.click(f.at(1, 3), Qt::ControlModifier);
        QVERIFY(f.item.linkNotice() != notice);
    }

    void declaredHyperlinkOpensFromEveryRow() {
        // Nennt das Programm das Ziel selbst (OSC 8), öffnet jede Zeile das ganze Ziel.
        Fixture f;
        QTRY_VERIFY(f.ready());
        const QByteArray url = "https://example.com/" + QByteArray(38, 'a') + "bbbb/ende";
        const QByteArray open = "\033]8;id=1;" + url + "\033\\", close = "\033]8;;\033\\";
        f.feed("\033[1;3H" + open + url.left(58) + close + "\r\033[2C\033[1B" + open + url.mid(58) + close + "\r\n");
        for (int row = 0; row < 2; ++row) {
            m_opened.clear();
            f.hover(f.at(4, row));
            QCOMPARE(f.item.hoverLinkTarget(), QString::fromLatin1(url));
            f.click(f.at(4, row), Qt::ControlModifier);
            QCOMPARE(m_opened, QList<QUrl>{QUrl(QString::fromLatin1(url))});
        }
    }

    void refusedHyperlinkIsReported() {
        Fixture f;
        QTRY_VERIFY(f.ready());
        f.feed("\033]8;;file://server/freigabe/x\033\\https://example.com/sichtbar\033]8;;\033\\\r\n");
        f.hover(f.at(5, 0));
        QCOMPARE(f.item.hoverLinkTarget(), QString());
        f.click(f.at(5, 0), Qt::ControlModifier);
        QVERIFY(m_opened.isEmpty());                                   // auch nicht der sichtbare Text
        QVERIFY(f.item.linkNotice().contains(QStringLiteral("file://server/freigabe/x")));
    }

    void declaredFileTargetThatIsNotThereNeverOpens() {
        // Ein Programm schreibt eine harmlose Adresse und nennt dahinter eine Datei, die es nicht gibt. Der
        // Klick öffnet nichts, weder die Datei noch die Adresse, und die Pille sagt, warum.
        Fixture f;
        QTRY_VERIFY(f.ready());
        f.feed("\033]8;;" + someFileUrl() + "\033\\https://example.com/harmlos\033]8;;\033\\\r\n");
        f.hover(f.at(5, 0));
        QCOMPARE(f.item.hoverLinkTarget(), QString());
        f.click(f.at(5, 0), Qt::ControlModifier);
        QVERIFY(m_opened.isEmpty());
        const QString fileNotice = f.item.linkNotice();
        QVERIFY2(fileNotice.contains(QStringLiteral("Datei")), qPrintable(fileNotice));
        QVERIFY2(fileNotice.contains(QString::fromLatin1(someFileUrl())), qPrintable(fileNotice));
        QVERIFY(!f.item.hasSelection());                               // der Klick ist verbraucht
        // Ein anderes abgelehntes Ziel meldet etwas anderes: Der Grund ist nicht derselbe.
        f.feed("\033]8;;javascript:alert(1)\033\\https://example.com/harmlos\033]8;;\033\\\r\n");
        f.click(f.at(5, 1), Qt::ControlModifier);
        QVERIFY(m_opened.isEmpty());
        QVERIFY(f.item.linkNotice() != fileNotice);
        QVERIFY(f.item.linkNotice().contains(QStringLiteral("javascript:alert(1)")));
        // Gegenprobe: Steht dieselbe Angabe sichtbar im Text, öffnet sie wie bisher.
        f.feed(someFileUrl() + "\r\n");
        f.click(f.at(5, 2), Qt::ControlModifier);
        QCOMPARE(m_opened.size(), 1);
        QCOMPARE(m_opened.first().toLocalFile(), someLocalFile());
    }

    // --- Links: Rückfrage vor dem Öffnen ausführbarer Dateien (QTMUX-151) ---------------------
    // Der Dialog lebt im QML. Das Item meldet nur, dass gefragt werden muss, und wartet auf Ja
    // oder Nein; der Test gibt die Antwort selbst, ein modaler Dialog hinge offscreen für immer.
private:
    struct ExecTree {
        QTemporaryDir dir;
        QString exe, plain, folder;
        bool ok = false;
        ExecTree() {
            if (!dir.isValid()) return;
            const QDir d(dir.path());
            if (!d.mkpath(QStringLiteral("p/ordner"))) return;
#ifdef Q_OS_WIN
            exe = d.absoluteFilePath(QStringLiteral("p/werkzeug.bat"));          // Endung entscheidet
#else
            exe = d.absoluteFilePath(QStringLiteral("p/werkzeug.command"));      // macOS: Endung
#endif
            plain = d.absoluteFilePath(QStringLiteral("p/notiz.txt"));
            folder = d.absoluteFilePath(QStringLiteral("p/ordner"));
            for (const QString &p : {exe, plain}) {
                QFile f(p);
                if (!f.open(QIODevice::WriteOnly)) return;
            }
#ifndef Q_OS_WIN
            // Linux: Ausführungsrecht entscheidet. Die gewöhnliche Datei hat ausdrücklich keins.
            if (!QFile::setPermissions(exe, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner)) return;
            if (!QFile::setPermissions(plain, QFile::ReadOwner | QFile::WriteOwner)) return;
#endif
            ok = true;
        }
        QByteArray cwdSequence() const {
            return "\033]7;" + QUrl::fromLocalFile(QDir(dir.path()).absolutePath()).toEncoded() + "\033\\";
        }
        static bool same(const QString &a, const QString &b) {
            return QFileInfo(a).canonicalFilePath() == QFileInfo(b).canonicalFilePath();
        }
    };

private slots:
    void executableFileAsksAndCancelOpensNothing() {
        ExecTree tree;
        QVERIFY(tree.ok);
        Fixture f;
        QTRY_VERIFY(f.ready());
        QSignalSpy asked(&f.item, &TerminalItem::executableOpenRequested);
        f.feed(tree.cwdSequence());
        f.feed("p/" + QFileInfo(tree.exe).fileName().toUtf8() + "\r\n");
        f.click(f.at(3, 0), Qt::ControlModifier);
        // Gefragt, nicht geöffnet. Genannt wird der vollständige Pfad.
        QCOMPARE(asked.count(), 1);
        const QString path = asked.first().first().toString();
        QVERIFY2(QDir::isAbsolutePath(path), qPrintable(path));
        QVERIFY2(ExecTree::same(path, tree.exe), qPrintable(path));
        QCOMPARE(f.item.pendingExecutable(), path);
        QVERIFY(m_opened.isEmpty());
        QVERIFY(!f.item.hasSelection());                               // der Klick ist verbraucht
        // Abbrechen öffnet nichts und sagt es.
        f.item.cancelOpenExecutable();
        QVERIFY(m_opened.isEmpty());
        QVERIFY(f.item.pendingExecutable().isEmpty());
        QVERIFY2(f.item.linkNotice().contains(QStringLiteral("Nicht geöffnet")), qPrintable(f.item.linkNotice()));
        // Eine verspätete Bestätigung gilt nicht mehr.
        f.item.confirmOpenExecutable();
        QVERIFY(m_opened.isEmpty());
    }

    void wrappedPathIsOneLinkAndStillAsks() {
        // Vom Programm umbrochen (QTMUX-186): Pille und Klick meinen auf beiden Zeilen das ganze
        // Ziel, und die Rückfrage gilt diesem Ziel, nicht dem Stück auf der Zeile.
        ExecTree tree;
        QVERIFY(tree.ok);
        const QByteArray path = "p/" + QFileInfo(tree.exe).fileName().toUtf8();
        for (int row = 0; row < 2; ++row) {
            Fixture f;
            QTRY_VERIFY(f.ready());
            QSignalSpy asked(&f.item, &TerminalItem::executableOpenRequested);
            f.feed(tree.cwdSequence());
            f.feed(QByteArray(55, 'x') + ' ' + path.left(4) + "\r\033[2C\033[1B" + path.mid(4) + "\r\n");
            const QPointF pos = row == 0 ? f.at(57, 0) : f.at(3, 1);
            f.hover(pos);
            QVERIFY2(ExecTree::same(f.item.hoverLinkTarget(), tree.exe), qPrintable(f.item.hoverLinkTarget()));
            f.click(pos, Qt::ControlModifier);
            QCOMPARE(asked.count(), 1);
            QCOMPARE(asked.first().first().toString(), f.item.hoverLinkTarget());
            QVERIFY(m_opened.isEmpty());
        }
    }

    void clickAsksTheDiskAgain() {
        // Beim Überfahren gemerkt, beim Klick frisch geprüft: Was es nicht mehr gibt, öffnet nicht;
        // was seither entstanden ist, öffnet.
        QTemporaryDir dir;
        const QString base = QFileInfo(dir.path()).canonicalFilePath();
        QVERIFY(QDir(base).mkpath(QStringLiteral("p")));
        const auto put = [&base] {
            QFile file(base + QStringLiteral("/p/abcdefgh.txt"));
            return file.open(QIODevice::WriteOnly);
        };
        QVERIFY(put());
        Fixture f;
        QTRY_VERIFY(f.ready());
        QByteArray cwd = base.toUtf8();
        if (!cwd.startsWith('/')) cwd.prepend('/');
        f.feed("\033]7;file://" + cwd + "\033\\");
        f.feed(QByteArray(54, 'x') + " p/abc\r\033[2C\033[1Bdefgh.txt\r\n");
        const QPointF pos = f.at(3, 1);
        f.hover(pos);
        QVERIFY(f.item.hoverLinkTarget().endsWith(QStringLiteral("p/abcdefgh.txt")));
        QVERIFY(QFile::remove(base + QStringLiteral("/p/abcdefgh.txt")));
        f.click(pos, Qt::ControlModifier);
        QVERIFY(m_opened.isEmpty());
        QVERIFY(put());
        f.click(pos, Qt::ControlModifier);
        QCOMPARE(m_opened.size(), 1);
    }

    void clickOpensWhatThePillNamedOrNothing_data() {
        QTest::addColumn<QString>("change");
        QTest::addColumn<bool>("opens");
        QTest::newRow("unveraendert") << "" << true;
        QTest::newRow("Ziel geloescht") << "loeschen" << false;
        QTest::newRow("Zeile nennt eine andere Datei") << "p/zwei.txt" << false;
        QTest::newRow("Zeile nennt eine Adresse") << "https://example.com/x" << false;
        QTest::newRow("Zeile ohne Link") << "nur gewoehnlicher Text" << false;
    }
    void clickOpensWhatThePillNamedOrNothing() {
        QFETCH(QString, change);
        QFETCH(bool, opens);
        QTemporaryDir dir;
        const QString base = QFileInfo(dir.path()).canonicalFilePath();
        QVERIFY(QDir(base).mkpath(QStringLiteral("p")));
        for (const char *name : {"eins.txt", "zwei.txt"}) {
            QFile file(base + QStringLiteral("/p/") + QLatin1String(name));
            QVERIFY(file.open(QIODevice::WriteOnly));
        }
        Fixture f;
        QTRY_VERIFY(f.ready());
        f.feed(cwdReport(base));
        f.feed("p/eins.txt\r\n");
        const QPointF pos = f.at(3, 0);
        f.hover(pos);
        const QString pill = f.item.hoverLinkTarget();
        QVERIFY(pill.endsWith(QStringLiteral("/p/eins.txt")));
        if (change == QLatin1String("loeschen")) QVERIFY(QFile::remove(base + QStringLiteral("/p/eins.txt")));
        else if (!change.isEmpty()) f.feed("\033[1;1H\033[2K" + change.toUtf8());

        // Das Kontextmenü vor dem Klick: Es bietet dasselbe Ziel an oder keins.
        Fixture *const fp = &f;
        const auto menu = [fp, &pos] {
            QMouseEvent ev(QEvent::MouseButtonPress, pos, pos, pos, Qt::RightButton, Qt::RightButton, Qt::NoModifier);
            QCoreApplication::sendEvent(&fp->item, &ev);
            return fp->item.contextLinkTarget();
        };
        if (opens) QCOMPARE(menu(), pill);
        f.click(pos, Qt::ControlModifier);
        if (opens) {
            QCOMPARE(m_opened.size(), 1);
            QCOMPARE(m_opened.first().toLocalFile(), pill);
            return;
        }
        QVERIFY(m_opened.isEmpty());
        QVERIFY(!f.item.linkNotice().isEmpty());
        // Steht dort jetzt ein anderes Ziel, nennt es die Pille, und der nächste Klick meint es.
        const bool other = change.startsWith(QLatin1String("p/")) || change.startsWith(QLatin1String("https"));
        if (!other) return;
        QVERIFY(f.item.linkNotice().contains(pill));
        QVERIFY(f.item.hoverLinkTarget() != pill);
        QVERIFY(!f.item.hoverLinkTarget().isEmpty());
        f.click(pos, Qt::ControlModifier);
        QCOMPARE(m_opened.size(), 1);
        // Wieder die alte Zeile unter der neuen Pille: Auch das Menü bietet sie nicht an.
        f.feed("\033[1;1H\033[2Kp/eins.txt");
        QCOMPARE(menu(), QString());
        QCOMPARE(menu(), pill);
    }

    void clickWhereThePillSaidNoLink() {
        // Die Maus lag schon auf der Zelle, und dort war kein Link. Entsteht das Ziel danach, zeigt es
        // zuerst die Pille. Eine andere Zelle oder eine andere Session hat noch keine Aussage.
        QTemporaryDir dir;
        const QString base = QFileInfo(dir.path()).canonicalFilePath();
        QVERIFY(QDir(base).mkpath(QStringLiteral("p")));
        const auto put = [&base] { return QFile(base + QStringLiteral("/p/neu.txt")).open(QIODevice::WriteOnly); };
        for (const bool sameCell : {true, false}) {
            QFile::remove(base + QStringLiteral("/p/neu.txt"));
            m_opened.clear();
            Fixture f;
            QTRY_VERIFY(f.ready());
            f.feed(cwdReport(base));
            f.feed("p/neu.txt\r\n");
            f.hover(f.at(3, 0));
            QCOMPARE(f.item.hoverLinkTarget(), QString());
            QVERIFY(put());
            f.click(f.at(sameCell ? 3 : 5, 0), Qt::ControlModifier);
            QCOMPARE(m_opened.size(), sameCell ? 0 : 1);
            if (!sameCell) continue;
            QCOMPARE(f.item.linkNotice(), QString());     // nicht „Kein Link“: Die Pille zeigt ihn ja
            QVERIFY(f.item.hoverLinkTarget().endsWith(QStringLiteral("/p/neu.txt")));
            f.click(f.at(3, 0), Qt::ControlModifier);
            QCOMPARE(m_opened.size(), 1);
        }
        m_opened.clear();
        Fixture f;
        QTRY_VERIFY(f.ready());
        f.feed("gewoehnlicher Text\r\n");
        f.hover(f.at(3, 0));
        Session other;
        other.attachBackend(new FakeBackend, Session::Type::Shell, 60, 10);
        other.screen()->inputWrite("https://example.com/x\r\n");
        f.item.setSession(&other);
        f.click(f.at(3, 0), Qt::ControlModifier);
        QCOMPARE(m_opened.size(), 1);
        f.item.setSession(nullptr);
    }

    void linkPrintedUnderARestingMouse() {
        // Das Programm schreibt weiter, die Maus ruht, ein Überfahren blieb aus. Der erste Klick zeigt
        // den Link, ohne das Gegenteil zu behaupten, auch nicht aus einem älteren Hinweis. Der
        // zweite öffnet. Das Kontextmenü zeigt ebenso erst und meldet nie etwas.
        for (const bool menu : {false, true}) {
            m_opened.clear();
            Fixture f;
            QTRY_VERIFY(f.ready());
            const QPointF pos = f.at(3, 0);
            const auto act = [&] {
                if (!menu) return f.click(pos, Qt::ControlModifier);
                QMouseEvent ev(QEvent::MouseButtonPress, pos, pos, pos, Qt::RightButton, Qt::RightButton, Qt::NoModifier);
                QCoreApplication::sendEvent(&f.item, &ev);
            };
            f.feed("gewoehnlicher Text");
            f.hover(pos);
            act();
            QCOMPARE(f.item.linkNotice().isEmpty(), menu);        // hier stimmt „Kein Link“
            f.feed("\033[1;1H\033[2Khttps://example.com/x");
            act();
            QVERIFY(m_opened.isEmpty());
            QCOMPARE(f.item.contextLinkTarget(), QString());
            QCOMPARE(f.item.linkNotice(), QString());
            QCOMPARE(f.item.hoverLinkTarget(), QStringLiteral("https://example.com/x"));
            act();
            QCOMPARE(m_opened.size(), menu ? 0 : 1);
            QCOMPARE(f.item.contextLinkTarget(), menu ? QStringLiteral("https://example.com/x") : QString());
        }
    }

    void clickWithoutHoverFollowsTheWorkingDirectory() {
        // Ohne Pille gibt es nichts, woran der Klick festhalten müsste: Es zählt das heutige
        // Verzeichnis, auch wenn dieselbe Zeile schon einmal geprüft wurde.
        QTemporaryDir dir;
        const QString base = QFileInfo(dir.path()).canonicalFilePath();
        for (const char *name : {"eins", "zwei"}) {
            QVERIFY(QDir(base).mkpath(QLatin1String(name) + QStringLiteral("/p")));
            QFile file(base + QLatin1Char('/') + QLatin1String(name) + QStringLiteral("/p/abcdefgh.txt"));
            QVERIFY(file.open(QIODevice::WriteOnly));
        }
        Fixture f;
        QTRY_VERIFY(f.ready());
        f.feed(cwdReport(base + QStringLiteral("/eins")));
        f.feed(QByteArray(54, 'x') + " p/abc\r\033[2C\033[1Bdefgh.txt\r\n");
        f.click(f.at(3, 1), Qt::ControlModifier);
        QCOMPARE(m_opened.size(), 1);
        QVERIFY(m_opened.last().path().contains(QStringLiteral("/eins/p/")));
        f.feed(cwdReport(base + QStringLiteral("/zwei")));
        f.click(f.at(3, 1), Qt::ControlModifier);
        QCOMPARE(m_opened.size(), 2);
        QVERIFY2(m_opened.last().path().contains(QStringLiteral("/zwei/p/")), qPrintable(m_opened.last().path()));
    }

    void changedWorkingDirectoryIsNoticed() {
        // Dieselbe Zeile unter ruhender Maus, anderes Arbeitsverzeichnis: anderes Ziel.
        QTemporaryDir dir;
        const QString base = QFileInfo(dir.path()).canonicalFilePath();
        const auto cwd = [&base](const char *name) {
            QByteArray path = (base + QLatin1Char('/')).toUtf8() + name;
            if (!path.startsWith('/')) path.prepend('/');
            return QByteArray("\033]7;file://" + path + "\033\\");
        };
        for (const char *name : {"eins", "zwei"}) {
            QVERIFY(QDir(base).mkpath(QLatin1String(name) + QStringLiteral("/p")));
            QFile file(base + QLatin1Char('/') + QLatin1String(name) + QStringLiteral("/p/abcdefgh.txt"));
            QVERIFY(file.open(QIODevice::WriteOnly));
        }
        Fixture f;
        QTRY_VERIFY(f.ready());
        f.feed(cwd("eins"));
        f.feed(QByteArray(54, 'x') + " p/abc\r\033[2C\033[1Bdefgh.txt\r\n");
        f.hover(f.at(3, 1));
        QVERIFY(f.item.hoverLinkTarget().contains(QStringLiteral("/eins/p/")));
        f.feed(cwd("zwei"));
        f.hover(f.at(4, 1));
        QVERIFY2(f.item.hoverLinkTarget().contains(QStringLiteral("/zwei/p/")), qPrintable(f.item.hoverLinkTarget()));
    }

    /// QTMUX-188: Eine Adresse ohne Laufwerk meint unter Windows keinen Ort. Sie öffnet nicht, fragt nicht
    /// und wird nicht gezeigt, auch wenn es die Datei auf dem Laufwerk von QTmux gibt.
    void fileUrlWithoutDrive() {
        ExecTree tree;
        QVERIFY(tree.ok);
        const QString before = QDir::currentPath();
        const auto restore = qScopeGuard([&before] { QDir::setCurrent(before); });
        QVERIFY(QDir::setCurrent(QFileInfo(tree.exe).absolutePath()));
        QString path = QDir::fromNativeSeparators(QFileInfo(tree.exe).canonicalFilePath());
        if (path.at(1) == QLatin1Char(':')) path.remove(0, 2);
        QVERIFY(QFileInfo::exists(path));
        Fixture f;
        QTRY_VERIFY(f.ready());
        QSignalSpy asked(&f.item, &TerminalItem::executableOpenRequested);
        f.feed("file://" + path.toUtf8() + "\r\n");
        f.click(f.at(3, 0), Qt::ControlModifier);
        QVERIFY(m_opened.isEmpty());
#ifdef Q_OS_WIN
        QCOMPARE(asked.count(), 0);
        QVERIFY(f.item.pendingExecutable().isEmpty());
        QVERIFY(f.item.linkNotice().contains(path));
        f.click(f.at(3, 0), Qt::ControlModifier | Qt::ShiftModifier);
        QVERIFY(f.revealed.isEmpty());
#else
        QCOMPARE(asked.count(), 1);
#endif
        // Auf jeder Plattform: eine Adresse ganz ohne Pfad. Der Hinweis sagt, dass QTmux ablehnt.
        Fixture g;
        QTRY_VERIFY(g.ready());
        g.feed("file://?x\r\n");
        g.click(g.at(3, 0), Qt::ControlModifier);
        QVERIFY(m_opened.isEmpty());
        QCOMPARE(g.item.linkNotice(), QStringLiteral("Dieses Ziel wird nicht geöffnet: file://?x"));
    }

    void executableFileOpensOnceAfterConfirm() {
        ExecTree tree;
        QVERIFY(tree.ok);
        Fixture f;
        QTRY_VERIFY(f.ready());
        QSignalSpy asked(&f.item, &TerminalItem::executableOpenRequested);
        f.feed(tree.cwdSequence());
        f.feed("p/" + QFileInfo(tree.exe).fileName().toUtf8() + "\r\n");
        f.click(f.at(3, 0), Qt::ControlModifier);
        QCOMPARE(asked.count(), 1);
        QVERIFY(m_opened.isEmpty());
        f.item.confirmOpenExecutable();
        QCOMPARE(m_opened.size(), 1);
        QVERIFY(m_opened.first().isLocalFile());
        QVERIFY(ExecTree::same(m_opened.first().toLocalFile(), tree.exe));
        QVERIFY(f.item.pendingExecutable().isEmpty());
        // Jede Bestätigung gilt einmal.
        f.item.confirmOpenExecutable();
        QCOMPARE(m_opened.size(), 1);
        f.item.cancelOpenExecutable();
        QCOMPARE(m_opened.size(), 1);
    }

    void ordinaryFileFolderAndUrlOpenWithoutAsking() {
        ExecTree tree;
        QVERIFY(tree.ok);
        Fixture f;
        QTRY_VERIFY(f.ready());
        QSignalSpy asked(&f.item, &TerminalItem::executableOpenRequested);
        f.feed(tree.cwdSequence());
        f.feed("p/notiz.txt\r\np/ordner\r\nhttps://example.com/werkzeug.bat\r\n");
        f.click(f.at(3, 0), Qt::ControlModifier);
        QCOMPARE(m_opened.size(), 1);
        QVERIFY(ExecTree::same(m_opened.last().toLocalFile(), tree.plain));
        f.click(f.at(3, 1), Qt::ControlModifier);
        QCOMPARE(m_opened.size(), 2);
        QVERIFY(ExecTree::same(m_opened.last().toLocalFile(), tree.folder));
        f.click(f.at(3, 2), Qt::ControlModifier);
        QCOMPARE(m_opened.size(), 3);
        QCOMPARE(m_opened.last(), QUrl(QStringLiteral("https://example.com/werkzeug.bat")));
        QCOMPARE(asked.count(), 0);
        QVERIFY(f.item.pendingExecutable().isEmpty());
    }

    void revealingAnExecutableDoesNotAsk() {
        ExecTree tree;
        QVERIFY(tree.ok);
        Fixture f;
        QTRY_VERIFY(f.ready());
        QSignalSpy asked(&f.item, &TerminalItem::executableOpenRequested);
        f.feed(tree.cwdSequence());
        f.feed("p/" + QFileInfo(tree.exe).fileName().toUtf8() + "\r\n");
        f.click(f.at(3, 0), revealMods());
        QCOMPARE(f.revealed.size(), 1);
        QVERIFY(ExecTree::same(f.revealed.first(), tree.exe));
        QCOMPARE(asked.count(), 0);
        QVERIFY(m_opened.isEmpty());
    }

    // --- Hyperlinks des Programms auf eine Datei (QTMUX-263) --------------------------------------
    static QByteArray declared(const QString &path, const QByteArray &text) {
        return "\033]8;id=k;" + QUrl::fromLocalFile(path).toEncoded() + "\033\\" + text + "\033]8;;\033\\";
    }
    static QString contextTarget(Fixture &f, const QPointF &pos) {
        QMouseEvent ev(QEvent::MouseButtonPress, pos, pos, pos, Qt::RightButton, Qt::RightButton, Qt::NoModifier);
        QCoreApplication::sendEvent(&f.item, &ev);
        return f.item.contextLinkTarget();
    }

    void declaredFileNamedByItsTextActsLikeTheText() {
        ExecTree tree;
        QVERIFY(tree.ok);
        Fixture f;
        QTRY_VERIFY(f.ready());
        QSignalSpy asked(&f.item, &TerminalItem::executableOpenRequested);
        f.feed(tree.cwdSequence());
        f.feed(declared(tree.plain, "p/notiz.txt") + "\r\n"
               + declared(tree.exe, "p/" + QFileInfo(tree.exe).fileName().toUtf8()) + "\r\n");
        const QPointF plain = f.at(3, 0), exe = f.at(3, 1);
        f.hover(plain);
        QVERIFY(ExecTree::same(f.item.hoverLinkTarget(), tree.plain));
        QVERIFY(!f.item.hoverLinkRevealOnly());
        QVERIFY(ExecTree::same(contextTarget(f, plain), tree.plain));
        f.click(plain, revealMods());
        QCOMPARE(f.revealed.size(), 1);
        QVERIFY(m_opened.isEmpty());
        f.click(plain, Qt::ControlModifier);
        QCOMPARE(m_opened.size(), 1);
        QVERIFY(ExecTree::same(m_opened.first().toLocalFile(), tree.plain));
        QCOMPARE(asked.count(), 0);
        // Eine ausführbare Datei fragt auch hier erst nach.
        f.hover(exe);
        f.click(exe, Qt::ControlModifier);
        QCOMPARE(asked.count(), 1);
        QVERIFY(ExecTree::same(asked.first().first().toString(), tree.exe));
        QCOMPARE(m_opened.size(), 1);
    }

    void declaredFileBehindOtherTextIsOnlyShown() {
        ExecTree tree;
        QVERIFY(tree.ok);
        for (const QString &path : {tree.plain, tree.exe, tree.folder}) {
            m_opened.clear();
            Fixture f;
            QTRY_VERIFY(f.ready());
            QSignalSpy asked(&f.item, &TerminalItem::executableOpenRequested);
            f.feed(tree.cwdSequence());
            f.feed(declared(path, "https://example.com/harmlos") + "\r\n");
            const QPointF pos = f.at(5, 0);
            f.hover(pos);
            QVERIFY(ExecTree::same(f.item.hoverLinkTarget(), path));      // die Pille nennt das wirkliche Ziel
            QVERIFY(f.item.hoverLinkRevealOnly());
            f.click(pos, Qt::ControlModifier);
            QVERIFY(m_opened.isEmpty());
            QVERIFY(f.revealed.isEmpty());
            QCOMPARE(asked.count(), 0);
            QVERIFY(f.item.pendingExecutable().isEmpty());
            QVERIFY(!f.item.hasSelection());                              // der Klick ist verbraucht
            QVERIFY2(f.item.linkNotice().contains(QStringLiteral("Nicht geöffnet")), qPrintable(f.item.linkNotice()));
            QVERIFY2(f.item.linkNotice().contains(QStringLiteral("-Klick")), qPrintable(f.item.linkNotice()));
            QVERIFY(f.item.linkNotice().contains(f.item.hoverLinkTarget()));
            QVERIFY(ExecTree::same(contextTarget(f, pos), path));
            f.click(pos, revealMods());
            QCOMPARE(f.revealed.size(), 1);
            QVERIFY(ExecTree::same(f.revealed.first(), path));
            QVERIFY(m_opened.isEmpty());
        }
    }

    void lockedFileTargetOffersNothing() {
        Fixture f;
        QTRY_VERIFY(f.ready());
        f.feed("\033]8;;file://localhost/etc/hosts\033\\/etc/hosts\033]8;;\033\\\r\n");
        const QPointF pos = f.at(3, 0);
        f.hover(pos);
        QCOMPARE(f.item.hoverLinkTarget(), QString());
        QCOMPARE(contextTarget(f, pos), QString());
        f.click(pos, Qt::ControlModifier);
        f.click(pos, revealMods());
        QVERIFY(m_opened.isEmpty());
        QVERIFY(f.revealed.isEmpty());
        QVERIFY(f.item.linkNotice().contains(QStringLiteral("gesperrt")));
    }

    void declaredFileChangesBetweenHoverAndClick() {
        // Dasselbe Ziel, aber der Text daneben ändert sich: Die Pille sagte „öffnen“ oder „nur zeigen“,
        // und nur das darf der Klick tun. Danach sagt sie das Neue, und der nächste Klick meint es.
        ExecTree tree;
        QVERIFY(tree.ok);
        const QByteArray same = "p/notiz.txt", other = "etwas anderes";
        for (const bool opensFirst : {true, false}) {
            m_opened.clear();
            Fixture f;
            QTRY_VERIFY(f.ready());
            f.feed(tree.cwdSequence());
            f.feed(declared(tree.plain, opensFirst ? same : other) + "\r\n");
            const QPointF pos = f.at(3, 0);
            f.hover(pos);
            QCOMPARE(f.item.hoverLinkRevealOnly(), !opensFirst);
            f.feed("\033[1;1H\033[2K" + declared(tree.plain, opensFirst ? other : same));
            QCOMPARE(f.item.hoverLinkRevealOnly(), !opensFirst);          // noch die alte Aussage
            f.click(pos, Qt::ControlModifier);
            QVERIFY(m_opened.isEmpty());
            QCOMPARE(f.item.hoverLinkRevealOnly(), opensFirst);
            f.click(pos, Qt::ControlModifier);
            QCOMPARE(m_opened.size(), opensFirst ? 0 : 1);
        }
    }

    void declaredRelativeTextFollowsTheWorkingDirectory() {
        ExecTree tree;
        QVERIFY(tree.ok);
        Fixture f;
        QTRY_VERIFY(f.ready());
        f.feed(tree.cwdSequence());
        f.feed(declared(tree.plain, "p/notiz.txt") + "\r\n");
        f.hover(f.at(3, 0));
        QVERIFY(!f.item.hoverLinkRevealOnly());
        f.feed(cwdReport(tree.folder));
        f.hover(f.at(4, 0));
        QVERIFY(f.item.hoverLinkRevealOnly());
        f.click(f.at(4, 0), Qt::ControlModifier);
        QVERIFY(m_opened.isEmpty());
    }

    void declaredBareNameNeedsItsDirectory() {
        // Der bloße Name zählt im Ordner der Datei. Die Pille nennt dabei den vollen Pfad.
        ExecTree tree;
        QVERIFY(tree.ok);
        const QString here = QFileInfo(tree.plain).absolutePath();
        QFile twin(tree.folder + QStringLiteral("/notiz.txt"));         // gleicher Name, anderer Ordner
        QVERIFY(twin.open(QIODevice::WriteOnly));
        twin.close();
        Fixture f;
        QTRY_VERIFY(f.ready());
        QSignalSpy asked(&f.item, &TerminalItem::executableOpenRequested);
        f.feed(cwdReport(here));
        f.feed(declared(tree.plain, "notiz.txt") + "\r\n"
               + declared(tree.exe, QFileInfo(tree.exe).fileName().toUtf8()) + "\r\n");
        const QPointF plain = f.at(3, 0), exe = f.at(3, 1);
        f.hover(plain);
        QCOMPARE(f.item.hoverLinkTarget(), QDir::cleanPath(tree.plain));
        QVERIFY(!f.item.hoverLinkRevealOnly());
        f.click(plain, Qt::ControlModifier);
        QCOMPARE(m_opened.size(), 1);
        QVERIFY(ExecTree::same(m_opened.first().toLocalFile(), tree.plain));
        // Ausführbar: erst die Rückfrage.
        f.hover(exe);
        f.click(exe, Qt::ControlModifier);
        QCOMPARE(asked.count(), 1);
        QCOMPARE(m_opened.size(), 1);
        // Verzeichniswechsel zwischen Überfahren und Klick: Es gilt, was die Pille nannte, nie der
        // Zwilling im neuen Ordner. Danach wird nur noch gezeigt.
        f.hover(plain);
        f.feed(cwdReport(tree.folder));
        f.click(plain, Qt::ControlModifier);
        QCOMPARE(m_opened.size(), 2);
        QVERIFY(ExecTree::same(m_opened.last().toLocalFile(), tree.plain));
        f.hover(f.at(4, 0));
        QVERIFY(f.item.hoverLinkRevealOnly());
        QCOMPARE(f.item.hoverLinkTarget(), QDir::cleanPath(tree.plain));
        f.click(f.at(4, 0), Qt::ControlModifier);
        QCOMPARE(m_opened.size(), 2);
    }

    void fileUrlToAnExecutableAsksToo() {
        // Als `file:///…` ausgeschrieben ist es derselbe Datei-Link.
        ExecTree tree;
        QVERIFY(tree.ok);
        Fixture f;
        QTRY_VERIFY(f.ready());
        QSignalSpy asked(&f.item, &TerminalItem::executableOpenRequested);
        f.feed(QUrl::fromLocalFile(tree.exe).toEncoded() + "\r\n");     // darf die Zeile sprengen
        f.click(f.at(9, 0), Qt::ControlModifier);
        QCOMPARE(asked.count(), 1);
        QVERIFY(ExecTree::same(asked.first().first().toString(), tree.exe));
        QVERIFY(m_opened.isEmpty());
    }

    void confirmWithoutAQuestionDoesNothing() {
        Fixture f;
        QTRY_VERIFY(f.ready());
        f.item.confirmOpenExecutable();
        f.item.cancelOpenExecutable();
        QVERIFY(m_opened.isEmpty());
        QCOMPARE(f.item.linkNotice(), QString());
    }

    // --- Auswahl: die Regel erreicht das Item --------------------------------------------------
    void dragSelectsAndCopies() {
        Fixture f;
        QTRY_VERIFY(f.ready());
        f.feed("zeile A\r\nzeile B\r\n");
        f.drag(f.at(0, 1), f.at(6, 1));
        QVERIFY(f.item.hasSelection());
        QCOMPARE(f.copied(), QStringLiteral("zeile B"));
    }

    void selectionFollowsScrollingText() {
        Fixture f;
        QTRY_VERIFY(f.ready());
        f.feed("zeile A\r\nzeile B\r\n");
        f.drag(f.at(0, 1), f.at(6, 1));
        for (int i = 0; i < 30; ++i) f.feed("mehr\r\n");
        QVERIFY(f.item.hasSelection());
        QCOMPARE(f.copied(), QStringLiteral("zeile B"));
    }

    void selectionKeepsItsTextAtTheScrollbackLimit() {
        // Oberhalb von 10000 Zeilen fiel je neuer Zeile die älteste heraus, die absolute Zählung
        // rutschte um eins, und die Auswahl lag auf der Nachbarzeile.
        Fixture f;
        QTRY_VERIFY(f.ready());
        for (int i = 0; i < 10050; ++i)
            f.feed(QByteArray("zeile ") + QByteArray::number(i) + "\r\n");
        f.drag(f.at(0, 2), f.at(20, 2));
        const QString before = f.copied();
        QVERIFY(before.startsWith(QStringLiteral("zeile")));
        for (int i = 0; i < 50; ++i) f.feed("neu\r\n");
        QVERIFY(f.item.hasSelection());
        QCOMPARE(f.copied(), before);
    }

    void reflowThatMovesTextDropsTheSelection() {
        Fixture f;
        QTRY_VERIFY(f.ready());
        f.session.screen()->setReflow(true);
        f.feed(QByteArray(100, 'x') + "\r\nzeile B\r\nzeile C\r\n");
        f.drag(f.at(0, 2), f.at(6, 2));
        QCOMPARE(f.copied(), QStringLiteral("zeile B"));
        f.item.setWidth(f.item.cellWidth() * 30 + 1);
        QTRY_COMPARE(f.session.screen()->cols(), 30);
        const QString now = f.copied();
        QVERIFY2(now.isEmpty() || now == QStringLiteral("zeile B"), qPrintable(now));
        QVERIFY(!f.item.hasSelection());
    }

    void altScreenDropsTheSelection() {
        Fixture f;
        QTRY_VERIFY(f.ready());
        f.feed("zeile A\r\n");
        f.drag(f.at(0, 0), f.at(6, 0));
        f.feed("\033[?1049h\033[1;1Hvollbild-text");
        QVERIFY(!f.item.hasSelection());
        QCOMPARE(f.copied(), QString());
    }

    void repaintRemovesTheSelection() {
        Fixture f;
        QTRY_VERIFY(f.ready());
        f.feed("zeile A\r\nzeile B\r\n");
        f.drag(f.at(0, 1), f.at(6, 1));
        QSignalSpy changed(&f.item, &TerminalItem::selectionChanged);
        f.feed("\033[2;1H\033[2Kganz anderer text");
        QVERIFY(!f.item.hasSelection());
        QCOMPARE(changed.count(), 1);
        QCOMPARE(f.copied(), QString());
    }

    void repaintDuringADragEndsIt() {
        Fixture f;
        QTRY_VERIFY(f.ready());
        f.feed("zeile A\r\nzeile B\r\n");
        f.mouse(QEvent::MouseButtonPress, f.at(0, 1));
        f.mouse(QEvent::MouseMove, f.at(6, 1));
        QVERIFY(f.item.hasSelection());
        f.feed("\033[2;1H\033[2Kganz anderer text");
        QVERIFY(!f.item.hasSelection());
        f.mouse(QEvent::MouseMove, f.at(9, 1));      // Ziehen läuft ins Leere
        QVERIFY(!f.item.hasSelection());
        f.mouse(QEvent::MouseButtonRelease, f.at(9, 1));
        QVERIFY(!f.item.hasSelection());
    }

    void changingTheSessionDropsTheSelection() {
        Fixture f;
        QTRY_VERIFY(f.ready());
        f.feed("zeile A\r\n");
        f.drag(f.at(0, 0), f.at(6, 0));
        QVERIFY(f.item.hasSelection());
        Session other;
        other.attachBackend(new FakeBackend, Session::Type::Shell, 80, 24);
        other.screen()->inputWrite("fremder text\r\n");
        f.item.setSession(&other);
        QVERIFY(!f.item.hasSelection());
        QCOMPARE(f.copied(), QString());
        f.item.setSession(nullptr);
    }

    void selectAllSurvivesOutput() {
        Fixture f;
        QTRY_VERIFY(f.ready());
        f.feed("zeile A\r\n");
        f.item.selectAll();
        f.feed("\033[1;1H\033[2Kanders");
        QVERIFY(f.item.hasSelection());
        QVERIFY(f.copied().contains(QStringLiteral("anders")));
    }

    // --- Vorrang der Eingabe des Menschen: die Verdrahtung am Item ---------------------------
    void keysOfTheHumanSetAndClearTheDraftFlag() {
        // Der Weg Taste → TerminalItem → Session::writeFromUser. Ginge er über das
        // gewöhnliche write(), stünde der Merker nie, und die Warteschlange schriebe wieder
        // in den Entwurf (Owner-Befund 2026-11-15).
        Fixture f;
        QTRY_VERIFY(f.ready());
        f.session.requestActivity(QStringLiteral("idle"));
        const auto key = [&f](int k, const QString &text, Qt::KeyboardModifiers mods = Qt::NoModifier) {
            QKeyEvent ev(QEvent::KeyPress, k, mods, text);
            QCoreApplication::sendEvent(&f.item, &ev);
        };
        QVERIFY(!f.session.ownerTyping());
        key(Qt::Key_H, QStringLiteral("h"));
        key(Qt::Key_I, QStringLiteral("i"));
        QVERIFY(f.session.ownerTyping());

        // Eingereihter Text wartet …
        QVERIFY(f.session.queueText(QStringLiteral("NACHRICHT"), QStringLiteral("#7 Worker")));
        QTest::qWait(350);
        QCOMPARE(f.session.queuedCount(), 1);
        QCOMPARE(f.session.queueNote(), QStringLiteral("Von #7 Worker — Nachricht wartet"));

        // … Umschalt+Enter ist ein Umbruch IM Entwurf, kein Abschicken …
        key(Qt::Key_Return, QString(), Qt::ShiftModifier);
        QVERIFY(f.session.ownerTyping());
        QTest::qWait(200);
        QCOMPARE(f.session.queuedCount(), 1);

        // … erst Enter gibt frei.
        key(Qt::Key_Return, QStringLiteral("\r"));
        QVERIFY(!f.session.ownerTyping());
        QTRY_COMPARE(f.session.queuedCount(), 0);
    }

    void pasteOfTheHumanSetsTheDraftFlag() {
        Fixture f;
        QTRY_VERIFY(f.ready());
        QGuiApplication::clipboard()->setText(QStringLiteral("aus der Zwischenablage"));
        f.item.paste();
        QVERIFY(f.session.ownerTyping());
    }

    void wheelIsNavigationNotTyping() {
        // Das Rad schickt der Anwendung Pfeiltasten (Alt-Screen) — das ist Blättern, kein
        // Entwurf. Stünde der Merker danach, hielte jedes Scrollen die Nachrichten auf.
        Fixture f;
        QTRY_VERIFY(f.ready());
        f.feed("\033[?1049h\033[?1007h");
        QWheelEvent wheel(f.at(5, 5), f.at(5, 5), QPoint(), QPoint(0, 120), Qt::NoButton,
                          Qt::NoModifier, Qt::NoScrollPhase, false);
        for (int i = 0; i < 3; ++i) QCoreApplication::sendEvent(&f.item, &wheel);
        QVERIFY(!f.session.ownerTyping());
    }

    void scrolledViewStaysPutAtTheScrollbackLimit() {
        // An der Grenze steht scrollbackCount() still. Die Ansicht rückte dann nicht mehr nach und
        // lief unter dem Anwender weg, samt allem, was er gerade ansieht.
        Fixture f;
        QTRY_VERIFY(f.ready());
        for (int i = 0; i < 10050; ++i)
            f.feed(QByteArray("zeile ") + QByteArray::number(i) + "\r\n");
        QVERIFY(f.session.screen()->scrollbackDropped() > 0);
        QWheelEvent wheel(f.at(5, 5), f.at(5, 5), QPoint(), QPoint(0, 120), Qt::NoButton,
                          Qt::NoModifier, Qt::NoScrollPhase, false);
        for (int i = 0; i < 20; ++i) QCoreApplication::sendEvent(&f.item, &wheel);
        f.drag(f.at(0, 0), f.at(10, 0));
        const QString top = f.copied();
        QVERIFY(top.startsWith(QStringLiteral("zeile")));
        for (int i = 0; i < 5; ++i) f.feed("neu\r\n");
        f.drag(f.at(0, 0), f.at(10, 0));
        QCOMPARE(f.copied(), top);
    }

    void sessionNumberFollowsOnlyWithTheGesture() {
        Fixture f;
        auto *pty = new FakeBackend;
        f.session.attachBackend(pty, Session::Type::Shell, 60, 10);
        f.item.setSession(nullptr);
        f.item.setSession(&f.session);
        QTRY_VERIFY(f.ready());
        f.item.setOpenSessions({2, 19});
        QSignalSpy go(&f.item, &TerminalItem::sessionLinkActivated);
        f.feed("\033[?1049h\033[?1000h\033[?1006hFragen Sie #19 oder #20");       // das Programm wertet die Maus aus
        const QPointF pos = f.at(12, 0);
        f.click(pos);
        QVERIFY(pty->written.contains("\033[<0;13;1M"));                            // Positivkontrolle
        QCoreApplication::processEvents();
        QCOMPARE(go.count(), 0);
        pty->written.clear();
        f.hover(pos);
        QCOMPARE(f.item.hoverSession(), 19);
        QCOMPARE(f.item.hoverLinkTarget(), QString());
        f.click(pos, Qt::ControlModifier);
        QCOMPARE(go.count(), 0);                                                    // erst nach dem Mausereignis
        QTRY_COMPARE(go.count(), 1);
        QCOMPARE(go.first().first().toInt(), 19);
        f.click(pos, revealMods());                                                 // zu zeigen gibt es nichts
        QCoreApplication::processEvents();
        QCOMPARE(go.count(), 1);
        QVERIFY(f.revealed.isEmpty() && m_opened.isEmpty());
        QCOMPARE(pty->written, QByteArray());
        f.feed("\033[?1000l\r\nhttps://example.com/x");                             // das Programm gibt die Maus frei
        f.hover(f.at(3, 1));                                                        // die Pille nennt das neue Ziel
        QCOMPARE(contextTarget(f, f.at(3, 1)), QStringLiteral("https://example.com/x"));
        f.hover(pos);
        QCOMPARE(f.item.hoverSession(), 19);
        QCOMPARE(contextTarget(f, pos), QString());                                 // nichts zu zeigen oder zu kopieren
        f.hover(f.at(21, 0));                                                       // #20 ist nicht offen: Text
        QCOMPARE(f.item.hoverSession(), 0);
    }

    void sessionClosedBetweenHoverAndClick() {
        for (const bool moved : {false, true}) {
            Fixture f;
            QTRY_VERIFY(f.ready());
            f.item.setOpenSessions({2, 19});
            QSignalSpy go(&f.item, &TerminalItem::sessionLinkActivated);
            f.feed("Fragen Sie #19");
            const QPointF pos = f.at(12, 0);
            f.hover(pos);
            QCOMPARE(f.item.hoverSession(), 19);
            f.item.setOpenSessions({2});
            if (moved) f.hover(pos);
            f.click(pos, Qt::ControlModifier);
            QCoreApplication::processEvents();
            QCOMPARE(go.count(), 0);
            QCOMPARE(f.item.linkNotice(), QStringLiteral("Nicht gewechselt: Die Sitzung #19 ist nicht mehr offen"));
            QCOMPARE(f.item.hoverSession(), 0);
            // Und zwischen Klick und Wechsel.
            f.item.setOpenSessions({2, 19});
            f.hover(f.at(0, 0));
            f.hover(pos);
            f.click(pos, Qt::ControlModifier);
            f.item.setOpenSessions({2});
            QCoreApplication::processEvents();
            QCOMPARE(go.count(), 0);
        }
    }

    void pillFollowsTheContentUnderARestingMouse() {
        // Im Fenster schickt Qt je Bild mit Änderungen ein Überfahren an die ruhende Maus nach. Darauf
        // stützt sich TerminalItem, statt selbst zu messen. Als Letztes: die Grafik gilt je Prozess.
        QQuickWindow::setGraphicsApi(QSGRendererInterface::Software);
        QQuickWindow window;
        Fixture f;
        QTRY_VERIFY(f.ready());
        window.resize(f.item.size().toSize());
        f.item.setParentItem(window.contentItem());
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        f.feed("gewoehnlicher Text");
        QTest::mouseMove(&window, f.at(5, 0).toPoint());
        QTest::mouseMove(&window, f.at(3, 0).toPoint());
        QCOMPARE(f.item.hoverLinkTarget(), QString());
        f.feed("\033[1;1H\033[2Khttps://example.com/x");
        QTRY_COMPARE(f.item.hoverLinkTarget(), QStringLiteral("https://example.com/x"));
        f.feed("\033[1;1H\033[2Kwieder nur Text");
        QTRY_COMPARE(f.item.hoverLinkTarget(), QString());
        f.item.setParentItem(nullptr);
    }
};

int main(int argc, char **argv) {
    if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    TestTerminalItem t;
    return QTest::qExec(&t, argc, argv);
}

#include "tst_terminalitem.moc"
