#include <QtTest>

#include <QClipboard>
#include <QGuiApplication>
#include <QHoverEvent>
#include <QImage>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTemporaryDir>
#include "TestSpeaks.h"

#include "ITerminalBackend.h"
#include "RemoteFiles.h"
#include "Session.h"
#include "SftpServer.h"
#include "SkipSummary.h"
#include "TerminalItem.h"
#include "VtScreen.h"

using namespace qtmux;

namespace {
class CaptureBackend final : public ITerminalBackend {
public:
    QByteArray captured;
    bool start(int, int) override { return true; }
    void write(const QByteArray &d) override { captured += d; }
    void resize(int, int) override {}
    void terminate() override {}
};
}

/// Bild einfügen und Vorschau in einer SSH-Sitzung (QTMUX-171), am echten Pane und am echten `sftp`, ohne Netz.
class TestRemoteImages : public QObject {
    Q_OBJECT
    SkipSummary m_summary;
    QTemporaryDir m_tmp;
    QString m_home;
    int m_serial = 0;

    struct Pane {
        Session session;
        TerminalItem item;
        CaptureBackend *backend = new CaptureBackend;
        bool held = false;
        explicit Pane(const SftpRunner::Options &o)
        {
            session.attachBackend(backend, Session::Type::Ssh, 200, 10);
            session.setRemoteFilesForTest(o);
            item.setSession(&session);
            item.setSize(QSizeF(item.cellWidth() * 200 + 1, item.cellHeight() * 10 + 1));
            item.setPreviewKeyForTest([this] { return held; });
            session.screen()->inputWrite("\x1b[?2004h");
        }
        bool ready() const { return session.screen()->cols() == 200; }
        void hover(int row, int col)
        {
            const QPointF p((col + 0.5) * item.cellWidth(), (row + 0.5) * item.cellHeight());
            QHoverEvent ev(QEvent::HoverMove, p, p, p, Qt::NoModifier);
            QCoreApplication::sendEvent(&item, &ev);
        }
    };
    static QImage picture(QSize s = {320, 200}, QColor c = Qt::red)
    {
        QImage i(s, QImage::Format_ARGB32);
        i.fill(c);
        return i;
    }
    QStringList arrived() const { return QDir(m_home + "/.cache/qtmux/paste").entryList(QDir::Files); }

private slots:
    void cleanupTestCase() { m_summary.print("test_remoteimages"); }
    void init()
    {
        m_summary.caseStarted();
        RemoteFiles::forgetRefusalsForTest();   // ein Fall lässt die Anmeldung scheitern; gemerkt wird das je Ziel, für alle
        m_home = QDir(m_tmp.path()).canonicalPath() + QStringLiteral("/home%1").arg(++m_serial);
        QVERIFY(QDir().mkpath(m_home));
        QGuiApplication::clipboard()->setImage(picture());
    }

    void imageArrivesThereAndItsPathHere()
    {
        NEEDS_SERVER();
        Pane p(sftpInto(m_home));
        p.item.paste();
        QVERIFY(p.item.transferRunning() && p.item.transferText().contains("build01"));
        QVERIFY(p.session.pastesRemotely() && !p.session.remoteFiles()->isPasting());   // es wird noch gepackt
        bool gap = false;   // vom Packen bis zum Ablegen ohne Lücke
        connect(&p.session, &Session::remotePasteChanged, this, [&] { gap = gap || (p.item.transferRunning() && !p.session.pastesRemotely() && arrived().isEmpty()); });
        QTRY_VERIFY_WITH_TIMEOUT(!p.backend->captured.isEmpty(), 20000);
        QCOMPARE(arrived().size(), 1);
        const QString path = m_home + "/.cache/qtmux/paste/" + arrived().first();
        QCOMPARE(p.backend->captured, "\x1b[200~" + path.toUtf8() + " \x1b[201~");   // nichts abgeschickt
        QCOMPARE(QImage(path).size(), QSize(320, 200));
        QVERIFY(p.item.transferText().isEmpty() && !p.item.transferRunning());
        QVERIFY(!gap && !p.session.pastesRemotely());
        QVERIFY2(p.item.linkNotice().contains("build01") && !p.item.linkNotice().contains("gilt auf diesem Rechner"), qPrintable(p.item.linkNotice()));
    }

    /// Während übertragen wird, tippt der Mensch: Der Pfad kommt nicht in die Zeile, ist aber zu kopieren.
    void typingMeanwhileKeepsThePathOut()
    {
        NEEDS_SERVER();
        Pane p(sftpInto(m_home));
        p.item.paste();
        p.session.writeFromUser("x");
        QTRY_VERIFY_WITH_TIMEOUT(p.item.transferHasPath(), 20000);
        QCOMPARE(p.backend->captured, QByteArray("x"));
        QCOMPARE(arrived().size(), 1);
        QVERIFY(p.item.transferText().contains(arrived().first()));
        p.item.copyTransferPath();
        QCOMPARE(QGuiApplication::clipboard()->text(), m_home + "/.cache/qtmux/paste/" + arrived().first());
        QVERIFY(p.item.transferText().isEmpty());
    }

    void cancelledAndFailedInsertNothing()
    {
        NEEDS_SERVER();
        Pane p(sftpInto(m_home));
        p.item.paste();
        p.item.paste();   // eines zur Zeit
        QVERIFY(p.item.linkNotice().contains("noch abgelegt"));
        p.item.cancelTransfer();
        QVERIFY(!p.item.transferRunning() && p.item.transferText().isEmpty());
        QTest::qWait(500);
        QVERIFY(p.backend->captured.isEmpty());

        SftpRunner::Options none = sftpInto(m_home);
        none.program = m_home + "/gibt-es-nicht";
        Pane q(none);
        q.item.paste();
        QTRY_VERIFY_WITH_TIMEOUT(!q.item.transferRunning(), 20000);
        QVERIFY2(q.item.transferText().contains("Kein SFTP-Zugang zu build01"), qPrintable(q.item.transferText()));
        QVERIFY(!q.item.transferHasPath() && q.backend->captured.isEmpty());
        q.item.dismissTransfer();
        QVERIFY(q.item.transferText().isEmpty());

        // Nimmt drüben niemand an, wird gar nicht erst übertragen.
        Pane r(sftpInto(m_home));
        r.session.screen()->inputWrite("\x1b[?2004l");
        r.item.paste();
        QVERIFY(!r.item.transferRunning() && !r.item.linkNotice().isEmpty());
        // Pane und Sitzung verschwinden mitten darin.
        { Pane gone(sftpInto(m_home)); gone.item.paste(); QTest::qWait(30); }
        QTest::qWait(200);
    }

    void previewFetchesWhileTheKeyIsHeld()
    {
        NEEDS_SERVER();
        QVERIFY(picture({30, 20}, Qt::blue).save(m_home + "/a.png") && picture({50, 20}).save(m_home + "/b.png"));
        Pane p(sftpInto(m_home));
        QTRY_VERIFY(p.ready());
        p.session.screen()->inputWrite("\x1b[1;1H~/a.png\x1b[2;1Hb.png\x1b[3;1H~/fehlt.png\x1b[4;1Hhttps://example.invalid/x.png");
        p.hover(0, 3);
        QCOMPARE(p.item.remoteImage(), QString("~/a.png"));
        QCOMPARE(p.item.remoteHost(), QString("build01"));
        QVERIFY(p.item.hoverLinkTarget().isEmpty() && !p.item.hoverLinkPreviewable());   // kein Link, nichts zum Klicken
        QTest::qWait(400);
        QVERIFY(p.item.previewName().isEmpty());
        p.held = true;
        QTRY_COMPARE(p.item.previewName(), QString("a.png"));
        QTRY_COMPARE_WITH_TIMEOUT(p.item.previewImage().size(), QSize(30, 20), 20000);
        QVERIFY(p.item.previewText().startsWith(QString::fromUtf8("30 × 20")));
        p.hover(1, 2);      // ohne gemeldetes Verzeichnis ist ein bloßer Name nichts
        QVERIFY(p.item.remoteImage().isEmpty() && p.item.previewName().isEmpty());
        p.session.screen()->inputWrite("\x1b]7;file://build01" + m_home.toUtf8() + "\x07");
        p.hover(5, 2);
        p.hover(1, 2);
        QCOMPARE(p.item.remoteImage(), m_home + "/b.png");
        QTRY_COMPARE_WITH_TIMEOUT(p.item.previewImage().size(), QSize(50, 20), 20000);
        p.held = false;
        QTRY_VERIFY(p.item.previewName().isEmpty());
        p.held = true;
        p.hover(2, 3);
        QTRY_VERIFY_WITH_TIMEOUT(p.item.previewText().startsWith("Keine Vorschau"), 20000);
        // Drüben leer, hier liegt unter demselben Pfad ein Bild: Gezeigt wird nie das hiesige.
        QTemporaryDir here;
        const QString same = QDir(here.path()).canonicalPath() + "/gleich.png";
        QVERIFY(picture({40, 40}).save(same));
        ImagePreview direct;
        QList<ImagePreview::Result> seen;
        connect(&direct, &ImagePreview::ready, this, [&](const QString &, const ImagePreview::Result &r) { seen << r; });
        direct.requestData(same, {});
        QTRY_COMPARE(seen.size(), 1);
        QVERIFY(seen.first().image.isNull() && !seen.first().error.isEmpty());
        p.hover(3, 24);
        QVERIFY(p.item.remoteImage().isEmpty());
    }

    /// Von dort weiter auf einen anderen Rechner: Die Shell meldet einen anderen Namen als zuerst. Dann keine Vorschau und kein
    /// Einfügen, mit Satz. Kurzname und voller Name sind derselbe Rechner.
    void anotherHostMeansNoTransfer()
    {
        NEEDS_SERVER();
        QVERIFY(picture({30, 20}).save(m_home + "/a.png"));
        Pane p(sftpInto(m_home));
        QTRY_VERIFY(p.ready());
        const auto report = [&](const char *host) { p.session.screen()->inputWrite("\x1b]7;file://" + QByteArray(host) + "/home/ich\x07\x1b[1;1H~/a.png"); p.hover(5, 0); p.hover(0, 3); };
        report("srv-0815");      // so nennt sich „build01“ selbst; das ist kein Widerspruch
        QCOMPARE(p.item.remoteImage(), QString("~/a.png"));
        report("SRV-0815.example.com");
        QCOMPARE(p.item.remoteImage(), QString("~/a.png"));
        report("container7");
        QVERIFY(p.item.remoteImage().isEmpty());
        p.item.paste();
        QVERIFY(!p.item.transferRunning() && p.item.linkNotice().contains("anderen Rechner als build01"));
        report("srv-0815.anderswo.example");   // gleicher Kurzname wie zuerst; mehr weiß QTmux hier nicht
        QCOMPARE(p.item.remoteImage(), QString("~/a.png"));
        report("build01.firma.example");      // das Ziel selbst: Ab hier ist es der Maßstab
        report("build01.andere.example");
        QVERIFY(p.item.remoteImage().isEmpty());
        report("srv-0815");
        QVERIFY(p.item.remoteImage().isEmpty());
        report("build01");      // zurück
        QCOMPARE(p.item.remoteImage(), QString("~/a.png"));
        QVERIFY(arrived().isEmpty());
    }

    /// Die Vorschau bricht kein laufendes Einfügen ab, auch nicht beim Loslassen.
    void previewNeverInterruptsAPaste()
    {
        NEEDS_SERVER();
        QVERIFY(picture({30, 20}).save(m_home + "/a.png"));
        Pane p(sftpInto(m_home));
        QTRY_VERIFY(p.ready());
        p.session.screen()->inputWrite("\x1b[1;1H~/a.png");
        p.held = true;
        p.hover(0, 3);
        QTRY_VERIFY(!p.item.previewName().isEmpty());
        p.session.remoteFiles()->paste(QByteArray(4 * 1024 * 1024, 'p'));
        QSignalSpy pasted(p.session.remoteFiles(), &RemoteFiles::pasted), failed(p.session.remoteFiles(), &RemoteFiles::pasteFailed);
        p.held = false;
        p.hover(5, 0);
        p.held = true;
        p.hover(0, 3);
        QTRY_VERIFY_WITH_TIMEOUT(pasted.count() + failed.count(), 20000);
        QVERIFY2(failed.isEmpty(), qPrintable(failed.value(0).value(0).toString()));
        QCOMPARE(QFileInfo(pasted.first().first().toString()).path(), m_home + "/.cache/qtmux/paste");
        QTRY_VERIFY2_WITH_TIMEOUT(p.item.previewImage().size() == QSize(30, 20), qPrintable(p.item.previewName() + '|' + p.item.previewText()), 5000);   // danach geht sie wieder
    }

    void card()
    {
        NEEDS_SERVER();
        const auto put = [this](const QString &name, const QByteArray &d) {
            QDir().mkpath(m_home + "/qml/QTmux");
            QFile f(m_home + "/qml/QTmux/" + name);
            return f.open(QIODevice::WriteOnly) && f.write(d) == d.size();
        };
        QFile real(QStringLiteral(QTMUX_SOURCE_DIR "/qml/Ui/TransferCard.qml"));
        QVERIFY(real.open(QIODevice::ReadOnly));
        QVERIFY(put("TransferCard.qml", real.readAll()));
        QVERIFY(put("qmldir", "module QTmux\nsingleton Theme 1.0 Theme.qml\nTransferCard 1.0 TransferCard.qml\n"));
        QVERIFY(put("Theme.qml", "pragma Singleton\nimport QtQuick\nQtObject { property color bgElevated: '#202020'; property color border: '#404040';"
                                 " property color textBright: 'white'; property color accent: '#4090ff' }\n"));
        Pane p(sftpInto(m_home));
        QQmlEngine engine;
        engine.addImportPath(m_home + "/qml");
        engine.rootContext()->setContextProperty("pane", &p.item);
        QQmlComponent c(&engine);
        c.setData("import QtQuick\nimport QTmux\nWindow { width: 420; height: 300; visible: true\n"
                  " property int under: 0\n MouseArea { anchors.fill: parent; onClicked: parent.Window.window.under++ }\n"
                  " TransferCard { objectName: 'card'; term: pane; x: 8; y: 100 } }", QUrl("inline.qml"));
        std::unique_ptr<QObject> root(c.create());
        QVERIFY2(root, qPrintable(c.errorString()));
        auto *win = qobject_cast<QQuickWindow *>(root.get());
        const auto item = [win](const char *name) { return win->findChild<QQuickItem *>(QString::fromLatin1(name)); };
        QVERIFY(QTest::qWaitForWindowExposed(win));
        QVERIFY(!item("card")->isVisible());
        const auto click = [&](const char *name) {
            QTest::mouseClick(win, Qt::LeftButton, Qt::NoModifier, item(name)->mapToScene({4, 4}).toPoint());
        };
        // Klicken kann man erst, was gezeichnet ist: Vor dem ersten Bild der Karte liegen ihre Knöpfe noch nicht, wo sie dann
        // stehen, und ein Klick geht daneben. Darum auf ein Bild warten, nicht auf eine Zeit.
        const auto drawn = [win] { QSignalSpy frame(win, &QQuickWindow::frameSwapped); win->update(); return frame.wait(20000); };
        p.item.paste();
        QVERIFY(item("card")->isVisible() && item("transferCancel")->isVisible() && !item("transferCopy")->isVisible());
        QVERIFY(drawn());
        click("transferCancel");
        QVERIFY(!item("card")->isVisible());
        p.item.paste();
        p.session.writeFromUser("x");
        QTRY_VERIFY_WITH_TIMEOUT(item("transferCopy")->isVisible(), 20000);
        QVERIFY(!item("transferCancel")->isVisible());
        QVERIFY(drawn());
        click("transferCopy");
        QTRY_VERIFY(!item("card")->isVisible());
        QVERIFY(QGuiApplication::clipboard()->text().contains("/.cache/qtmux/paste/"));
        QCOMPARE(root->property("under").toInt(), 0);
    }
};

int main(int argc, char **argv)
{
    qputenv("QT_QUICK_BACKEND", "software");
    QGuiApplication app(argc, argv);
    TestRemoteImages t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_remoteimages.moc"
