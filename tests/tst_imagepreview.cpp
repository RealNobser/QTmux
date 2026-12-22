#include <QtTest>

#include <QBuffer>
#include <QDir>
#include <QHoverEvent>
#include <QImage>
#include <QMutex>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QProcess>
#include <QQuickWindow>
#include <QThread>
#include <QThreadPool>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtEndian>
#ifndef Q_OS_WIN
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#ifdef Q_OS_MACOS
#include <sys/mount.h>
#include <sys/param.h>
#endif
#endif

#include "ITerminalBackend.h"
#include "LocalVolume.h"
#include "ImagePreview.h"
#include "ImageWork.h"
#include "StoredImage.h"
#include "ImageProbe.h"
#include "PreviewPicture.h"
#include "Session.h"
#include "TerminalItem.h"
#include "VtScreen.h"

using namespace qtmux;
using imageprobe::Format;

namespace {

class SilentBackend final : public ITerminalBackend {
public:
    bool start(int, int) override { return true; }
    void write(const QByteArray &) override {}
    void resize(int, int) override {}
    void terminate() override {}
};

QByteArray encode(const QSize &size, const char *format, QColor color = Qt::red)
{
    QImage i(size, QImage::Format_RGB32);
    i.fill(color);
    QByteArray out;
    QBuffer b(&out);
    b.open(QIODevice::WriteOnly);
    return i.save(&b, format) ? out : QByteArray();
}

/// Ein PNG, dessen Kopf eine andere Größe behauptet (Prüfsumme stimmt).
QByteArray pngClaiming(quint32 w, quint32 h, char depth = 8)
{
    QByteArray d = encode({4, 4}, "PNG");
    qToBigEndian(w, d.data() + 16);
    qToBigEndian(h, d.data() + 20);
    d[24] = depth;
    quint32 crc = 0xFFFFFFFF;
    for (int i = 12; i < 29; ++i) {
        crc ^= uchar(d.at(i));
        for (int k = 0; k < 8; ++k) crc = crc & 1 ? 0xEDB88320 ^ (crc >> 1) : crc >> 1;
    }
    qToBigEndian(crc ^ 0xFFFFFFFF, d.data() + 29);
    return d;
}

/// GIF 3 × 2, ein Bild, von Hand.
QByteArray smallGif()
{
    return QByteArray("GIF89a\x03\x00\x02\x00\x80\x00\x00\xC8\x1E\x28\x00\x00\x00\x2C\x00\x00\x00\x00\x03\x00\x02\x00\x00\x02\x03\x84\x8F\x05\x00\x3B", 35);
}

/// Nur der Kopf eines JPEG: Maße, Zahl der Farben, und wie viele davon der erste Durchgang enthält.
QByteArray jpegHead(quint16 w, quint16 h, uchar frame, uchar inFirstScan, uchar components = 3)
{
    QByteArray d("\xFF\xD8\xFF\xE0\x00\x04\x00\x00\xFF", 9);
    d += char(frame);
    d += QByteArray("\x00\x11\x08\x00\x00\x00\x00", 7) + char(components);
    qToBigEndian(h, d.data() + d.size() - 5);
    qToBigEndian(w, d.data() + d.size() - 3);
    d += QByteArray(9, 1) + QByteArray("\xFF\xDA\x00\x0C", 4);
    return d + char(inFirstScan) + QByteArray(9, 0);
}

/// JPEG 60 × 20 mit EXIF-Vermerk „um 90° gedreht“ (Orientation 6).
QByteArray rotatedJpeg()
{
    QByteArray exif("Exif\0\0MM\0*\0\0\0\x08\0\x01\x01\x12\0\x03\0\0\0\x01\0\x06\0\0\0\0\0\0", 32);
    QByteArray length(2, 0);
    qToBigEndian<quint16>(quint16(exif.size() + 2), length.data());
    QByteArray d = encode({60, 20}, "JPG");
    return d.left(2) + QByteArray("\xFF\xE1", 2) + length + exif + d.mid(2);
}

}  // namespace

/// Bildvorschau (QTMUX-171): Bildkopf, Grenzen, Laden, die gehaltene Taste und die Karte.
class TestImagePreview : public QObject {
    Q_OBJECT

    QTemporaryDir m_dir;
    QString path(const QString &name) const { return QDir(m_dir.path()).canonicalPath() + QLatin1Char('/') + name; }
    QString put(const QString &name, const QByteArray &data)
    {
        QFile f(path(name));
        return f.open(QIODevice::WriteOnly) && f.write(data) == data.size() ? path(name) : QString();
    }

    struct Pane {
        Session session;
        TerminalItem item;
        bool held = false;
        int shortPress = 0;   ///< so viele Abfragen lang gilt die Taste als gedrückt
        explicit Pane(Session::Type type = Session::Type::Shell)
        {
            session.attachBackend(new SilentBackend, type, 200, 10);
            item.setSession(&session);
            item.setSize(QSizeF(item.cellWidth() * 200 + 1, item.cellHeight() * 10 + 1));
            item.setPreviewKeyForTest([this] { return held || (shortPress > 0 && shortPress--); });
        }
        bool ready() const { return session.screen() && session.screen()->cols() == 200; }
        void show(int row, const QString &text)
        {
            session.screen()->inputWrite("\x1b[" + QByteArray::number(row + 1) + ";1H" + text.toUtf8());
        }
        void hover(int row, int col = 5)
        {
            const QPointF p((col + 0.5) * item.cellWidth(), (row + 0.5) * item.cellHeight());
            QHoverEvent ev(QEvent::HoverMove, p, p, p, Qt::NoModifier);
            QCoreApplication::sendEvent(&item, &ev);
        }
        void leave()
        {
            QHoverEvent ev(QEvent::HoverLeave, QPointF(-1, -1), QPointF(-1, -1), QPointF(1, 1), Qt::NoModifier);
            QCoreApplication::sendEvent(&item, &ev);
        }
    };

private slots:
    void initTestCase() { QVERIFY(m_dir.isValid()); }

    void probeAgreesWithQt_data()
    {
        QTest::addColumn<QByteArray>("format");
        QTest::addColumn<int>("kind");
        QTest::newRow("png") << QByteArray("PNG") << int(Format::Png);
        QTest::newRow("jpeg") << QByteArray("JPG") << int(Format::Jpeg);
        QTest::newRow("bmp") << QByteArray("BMP") << int(Format::Bmp);
    }
    void probeAgreesWithQt()
    {
        QFETCH(QByteArray, format);
        QFETCH(int, kind);
        const QByteArray d = encode({301, 47}, format);
        QVERIFY(!d.isEmpty());
        const imageprobe::Info i = imageprobe::probe(d);
        QCOMPARE(int(i.format), kind);
        QCOMPARE(i.size, QSize(301, 47));
        // An jeder Stelle abgeschnitten: nie eine erfundene Größe.
        for (int n = 0; n < qMin(d.size(), 700); ++n) {
            const imageprobe::Info cut = imageprobe::probe(d.left(n));
            QVERIFY2(cut.size.isEmpty() || cut.size == QSize(301, 47), qPrintable(QString::number(n)));
        }
    }

    void probeOtherHeaders()
    {
        const imageprobe::Info gif = imageprobe::probe(QByteArray("GIF89a\x2C\x01\x2F\x00", 10));
        QCOMPARE(gif.format, Format::Gif);
        QCOMPARE(gif.size, QSize(300, 47));
        for (int n = 0; n < 10; ++n) QVERIFY2(!imageprobe::probe(smallGif().left(n)).ok(), qPrintable(QString::number(n)));
        QCOMPARE(imageprobe::probe(smallGif()).size, QSize(3, 2));
        // Ein Abschnitt vor den Maßen, der selbst wie ein Kopf aussieht: Seine Länge zählt, nicht sein Inhalt.
        const QByteArray decoy("\xFF\xE1\x00\x0D\xFF\xC0\x00\x11\x08\x00\x01\x00\x01\x03\x01", 15);
        const QByteArray jpg = jpegHead(300, 200, 0xC0, 3);
        QCOMPARE(imageprobe::probe(jpg.left(2) + decoy + jpg.mid(2)).size, QSize(300, 200));
        // Ebenso eine Farbtabelle (C4): Sie gehört nicht zu den Kennzeichen, die Maße tragen.
        QByteArray table = decoy;
        table[1] = char(0xC4);
        QCOMPARE(imageprobe::probe(jpg.left(2) + table + jpg.mid(2)).size, QSize(300, 200));
        QByteArray bmp = encode({8, 6}, "BMP");
        qToLittleEndian<qint32>(-6, bmp.data() + 22);
        QCOMPARE(imageprobe::probe(bmp).size, QSize(8, 6));
        qToLittleEndian<qint32>(std::numeric_limits<qint32>::min(), bmp.data() + 22);
        QVERIFY(!imageprobe::probe(bmp).ok());
        QVERIFY(!imageprobe::probe(pngClaiming(0, 5)).ok());
        QVERIFY(!imageprobe::probe(pngClaiming(0xFFFFFFFF, 5)).ok());
        // Ein Abschnitt mit unmöglicher Länge: kein Endlosdurchlauf.
        QVERIFY(!imageprobe::probe(QByteArray("\xFF\xD8\xFF\xE0\x00\x00\xFF\xC0\x00\x11\x08\x00\x10\x00\x10", 15)).ok());
        QVERIFY(!imageprobe::probe("<svg xmlns='http://www.w3.org/2000/svg' width='5' height='5'/>").ok());
        QVERIFY(!imageprobe::probe({}).ok());
        QVERIFY(imageprobe::withinLimits({8000, 8000}));
        QVERIFY(!imageprobe::withinLimits({8001, 8000}));
        QVERIFY(!imageprobe::withinLimits({16385, 1}));
        // Speicherbedarf je Format, auch ohne dass Qt das Bild je sieht.
        const auto pays = [](const QByteArray &d) { return imageprobe::affordable(imageprobe::probe(d)); };
        QVERIFY(pays(pngClaiming(7680, 3840)) && !pays(pngClaiming(6000, 6000)));
        QVERIFY(pays(pngClaiming(3900, 4000, 16)) && !pays(pngClaiming(4100, 4100, 16)));
        QVERIFY(pays(jpegHead(8000, 8000, 0xC0, 3)));
        QVERIFY(!pays(jpegHead(8000, 8000, 0xC2, 3)) && pays(jpegHead(6000, 6000, 0xC2, 3)));   // progressiv
        QVERIFY(!pays(jpegHead(8000, 8000, 0xC0, 1)));                                          // Farbe für Farbe
        QVERIFY(!pays(jpegHead(8000, 8000, 0xC0, 3).chopped(12)));                              // nicht zu erkennen
        QVERIFY(pays(jpegHead(6000, 6000, 0xC2, 3)) && !pays(jpegHead(6000, 6000, 0xC2, 4, 4)));  // vier Farben
        const auto gifHead = [](quint16 w, quint16 h) {
            QByteArray d = smallGif();
            qToLittleEndian(w, d.data() + 6);
            qToLittleEndian(h, d.data() + 8);
            return d;
        };
        QVERIFY(pays(gifHead(7000, 7000)) && !pays(gifHead(7500, 7500)));
        const auto bmpHead = [](qint32 w, qint32 h, quint16 bits) {
            QByteArray d = encode({8, 6}, "BMP");
            qToLittleEndian(w, d.data() + 18);
            qToLittleEndian(h, d.data() + 22);
            qToLittleEndian(bits, d.data() + 28);
            return d;
        };
        QVERIFY(pays(bmpHead(7000, 7000, 32)) && !pays(bmpHead(7500, 7500, 32)));
        QVERIFY(pays(bmpHead(6000, 6000, 8)) && !pays(bmpHead(7000, 7000, 8)));
        QVERIFY(imageprobe::looksLikeImage("/a/B.JPeG"));
        QVERIFY(!imageprobe::looksLikeImage("/a/b.svg"));
        QVERIFY(!imageprobe::looksLikeImage("/a/png"));
    }

    void load()
    {
        ImagePreview::Result r = ImagePreview::load(put("klein.png", encode({30, 20}, "PNG", Qt::blue)));
        QCOMPARE(r.error, QString());
        QCOMPARE(r.image.size(), QSize(30, 20));
        QCOMPARE(r.image.pixelColor(5, 5), QColor(Qt::blue));

        r = ImagePreview::load(put("gross.jpg", encode({4000, 1000}, "JPG")));
        QCOMPARE(r.error, QString());
        QCOMPARE(r.fullSize, QSize(4000, 1000));
        QCOMPARE(r.image.size(), QSize(960, 240));
        // Sehr schmal: Die kurze Kante fällt nicht auf null.
        r = ImagePreview::load(put("strich.png", encode({4000, 1}, "PNG")));
        QCOMPARE(r.error, QString());
        QCOMPARE(r.image.size(), QSize(960, 1));

        r = ImagePreview::load(put("hochkant.jpg", rotatedJpeg()));
        QCOMPARE(r.error, QString());
        QCOMPARE(r.image.size(), QSize(20, 60));
        QCOMPARE(r.fullSize, QSize(20, 60));
    }

    /// Nennt jeden Schritt vor dem Start: Hängt einer, steht im Log der CI, welcher.
    static ImagePreview::Result loud(const QString &path)
    {
        std::fprintf(stderr, "lade %s\n", qPrintable(QFileInfo(path).fileName()));
        std::fflush(stderr);
        return ImagePreview::load(path);
    }

    /// GIF an jeder Stelle abgeschnitten: ohne Bilddaten keine Vorschau, und der Leser kommt immer zurück.
    void truncatedGif()
    {
        QCOMPARE(loud(put("ganz.gif", smallGif())).image.size(), QSize(3, 2));
        for (int n = 0; n < smallGif().size(); ++n) {
            const auto r = loud(put(QStringLiteral("teil%1.gif").arg(n), smallGif().left(n)));
            QVERIFY2(n >= 29 || (r.image.isNull() && !r.error.isEmpty()), qPrintable(QString::number(n)));
        }
    }

    void refusals()
    {
        const auto refused = [](const ImagePreview::Result &r, const char *word) {
            return r.image.isNull() && r.error.contains(QString::fromUtf8(word));
        };
        // Klein auf der Platte, riesig im Speicher.
        QVERIFY(refused(loud(put("bombe.png", pngClaiming(16000, 16000))), "Bild ist zu groß"));
        QVERIFY(refused(loud(put("bombe2.png", pngClaiming(6000, 6000))), "Bild ist zu groß"));
        // Der Inhalt bestimmt das Format, und nur das wird gelesen: ein GIF unter dem Namen `.png`.
        QCOMPARE(loud(put("doch.png", smallGif())).image.size(), QSize(3, 2));
        QVERIFY(refused(loud(put("kaputt.png", encode({40, 40}, "PNG").left(60))), "nicht lesen"));
        QVERIFY(refused(loud(put("text.png", "kein Bild")), "kein PNG"));
        // Der Inhalt entscheidet, nicht der Name: Ein SVG kann auf andere Dateien verweisen.
        QVERIFY(refused(loud(put("svg.png", "<svg xmlns='http://www.w3.org/2000/svg' width='5' height='5'/>")), "kein PNG"));
        QVERIFY(refused(loud(path("fehlt.png")), "nicht lesbar"));
        QVERIFY(QDir(m_dir.path()).mkdir("ordner.png"));
        QVERIFY(refused(loud(path("ordner.png")), "nicht lesbar"));
        {
            QFile f(path("riese.png"));
            QVERIFY(f.open(QIODevice::WriteOnly) && f.write(encode({4, 4}, "PNG")) > 0 && f.resize(imageprobe::kMaxFileBytes + 1));
        }
        QVERIFY(refused(loud(path("riese.png")), "zu groß"));
        QVERIFY(QFile::remove(path("riese.png")));
#ifndef Q_OS_WIN
        // Ein FIFO blockierte für immer.
        QCOMPARE(mkfifo(QFile::encodeName(path("rohr.png")).constData(), 0600), 0);
        QVERIFY(refused(loud(path("rohr.png")), "nicht lesbar"));
        QVERIFY(QFile::remove(path("rohr.png")));
#endif
    }

    /// Ein Netzlaufwerk trägt einen gewöhnlichen Pfad. Entschieden wird am aufgelösten Ziel.
    void onlyLocalVolumes()
    {
        QVERIFY(localvolume::holds(m_dir.path()));
        QVERIFY(!localvolume::holds(QString()));
        for (const quint32 fs : {0x6969u, 0xFF534D42u, 0xFE534D42u, 0x517Bu, 0x65735546u, 0x01021997u, 0x00C36400u, 0x5346414Fu, 0x0187u, 0u})   // NFS, SMB, FUSE, 9P, Ceph, AFS, autofs
            QVERIFY(!localvolume::isLocalLinuxType(fs));
        for (const quint32 fs : {0xEF53u, 0x9123683Eu, 0x58465342u, 0x01021994u, 0x794C7630u}) QVERIFY(localvolume::isLocalLinuxType(fs));
#ifdef Q_OS_MACOS
        struct statfs home {};   // autofs, vom Kern nicht als lokal gekennzeichnet
        if (::statfs("/System/Volumes/Data/home", &home) == 0 && QByteArray(home.f_fstypename) == "autofs") QVERIFY(!localvolume::holds("/System/Volumes/Data/home"));
#endif
        // Platzhalter einer Cloud-Ablage.
        QVERIFY(localvolume::isDatalessFlag(0x40000000) && !localvolume::isDatalessFlag(0x20));
        QVERIFY(localvolume::isRecallAttribute(0x00400020) && localvolume::isRecallAttribute(0x00040000) && localvolume::isRecallAttribute(0x1000));
        QVERIFY(!localvolume::isRecallAttribute(0x20) && !localvolume::isRecallAttribute(0xFFFFFFFF));
        QVERIFY(!localvolume::needsDownload(m_dir.path()));
        QVERIFY(localvolume::isLocalDriveType(3) && !localvolume::isLocalDriveType(4) && !localvolume::isLocalDriveType(1) && !localvolume::isLocalDriveType(0));
#ifndef Q_OS_WIN
        put("fern-ziel.png", encode({4, 4}, "PNG"));
        QVERIFY(QFile::link(path("fern-ziel.png"), path("hier.png")));
        const auto far = [](const QString &real) { return !real.endsWith("fern-ziel.png"); };
        QVERIFY(ImagePreview::load(path("hier.png")).error.isEmpty());
        const auto r = ImagePreview::load(path("hier.png"), false, far);
        QVERIFY(r.image.isNull() && r.bytes == 0 && r.error.contains("nicht auf diesem Rechner"));
#endif
    }

    void oneAtATimeAndNeverTwice()
    {
        ImagePreview p;
        std::atomic_int now = 0, most = 0;
        QMutex m;
        QStringList loaded, seen;
        p.setLoaderForTest([&](const QString &path, const std::atomic_bool &stop) {
            most = qMax(int(most), int(++now));
            QThread::msleep(150);
            { const QMutexLocker lock(&m); loaded << path; }
            --now;
            ImagePreview::Result r;
            r.aborted = stop;
            return r;
        }, 5000);
        connect(&p, &ImagePreview::ready, this, [&](const QString &path, const ImagePreview::Result &) { seen << path; });
        p.request("a");
        p.request("b");
        p.request("c");
        p.request("a");      // läuft noch: kein zweites Mal
        QTRY_COMPARE(seen, QStringList{"a"});
        p.request("b");
        QTest::qWait(30);
        p.cancel();
        p.request("d");
        QTRY_COMPARE(seen, (QStringList{"a", "d"}));
        QCOMPARE(loaded, (QStringList{"a", "b", "d"}));
        QCOMPARE(int(most), 1);
    }

    /// Hängt ein Auftrag, sagt das Pane es und nimmt den nächsten an. Das späte Ergebnis zählt nicht mehr.
    void timeoutFreesThePane()
    {
        ImagePreview p;
        std::atomic_int runs = 0;
        std::atomic_bool wasStopped = false;
        p.setLoaderForTest([&](const QString &, const std::atomic_bool &stop) {
            ImagePreview::Result r;
            if (++runs == 1) {
                QThread::msleep(600);
                wasStopped = stop.load();
            }
            r.bytes = runs;
            return r;
        }, 200);
        QList<ImagePreview::Result> seen;
        connect(&p, &ImagePreview::ready, this, [&](const QString &, const ImagePreview::Result &r) { seen << r; });
        p.request("haengt");
        QTRY_COMPARE(seen.size(), 1);
        QVERIFY(seen.first().error.contains("dauert zu lange"));
        p.request("geht");
        QTRY_COMPARE(seen.size(), 2);
        QVERIFY(seen.last().error.isEmpty());
        QTRY_VERIFY(wasStopped);   // der hängende erfuhr, dass niemand mehr wartet
        QTest::qWait(300);
        QCOMPARE(seen.size(), 2);
    }

    /// Zwei hängende Vorschauen belegen beide Fäden. Eine dritte wird sofort abgelehnt, nicht eingereiht; ein Bild
    /// einzufügen, geht trotzdem. Kommen sie zurück, geht auch die Vorschau wieder.
    void stuckPreviewsBlockNothingElse()
    {
        QCOMPARE(ImageWork::threads(ImageWork::Lane::Preview), 2);
        QCOMPARE(ImageWork::threads(ImageWork::Lane::Store), 1);
        QCOMPARE(ImageWork::threads(ImageWork::Lane::Output), 1);
        std::atomic_bool release = false;
        std::atomic_int loads = 0;
        const auto hang = [&](const QString &, const std::atomic_bool &) {
            ++loads;
            while (!release) QThread::msleep(5);
            return ImagePreview::Result{};
        };
        ImagePreview a, b, c;
        QStringList errors;
        for (ImagePreview *p : {&a, &b, &c}) {
            p->setLoaderForTest(hang, 150);
            connect(p, &ImagePreview::ready, this, [&](const QString &, const ImagePreview::Result &r) { errors << r.error; });
        }
        a.request("a");
        b.request("b");
        QTRY_COMPARE(errors.size(), 2);
        QVERIFY(ImageWork::allStuck(ImageWork::Lane::Preview));
        c.request("c");
        c.request("d");
        QElapsedTimer t;
        t.start();
        QTRY_COMPARE(errors.size(), 3);
        QVERIFY(t.elapsed() < 140 && errors.last().contains(QString::fromUtf8("hängen noch")));

        QImage image(20, 20, QImage::Format_RGB32);
        image.fill(Qt::red);
        StoredImage store;
        QSignalSpy done(&store, &StoredImage::done);
        store.start(image, path("ablage"));
        QTRY_COMPARE(done.count(), 1);
        QVERIFY(done.first().first().value<pastedimages::Result>().ok());
        ImageWork output(ImageWork::Lane::Output);
        bool drawn = false;
        QVERIFY(output.start([&]() -> ImageWork::Report { return [&] { drawn = true; }; }, 5000));
        QTRY_VERIFY(drawn);

        release = true;
        QTRY_VERIFY(!ImageWork::allStuck(ImageWork::Lane::Preview));
        QCOMPARE(int(loads), 2);
        c.request("e");
        QTRY_COMPARE(errors.size(), 4);
        QCOMPARE(errors.last(), QString());
    }

    /// Die Frist gilt der Arbeit, nicht dem Warten auf einen Faden.
    void theLimitCountsFromTheStartOfTheWork()
    {
        ImageWork a(ImageWork::Lane::Store), b(ImageWork::Lane::Store);
        bool late = false, aDone = false, bDone = false;
        connect(&a, &ImageWork::timedOut, this, [&] { late = true; });
        connect(&b, &ImageWork::timedOut, this, [&] { late = true; });
        const auto work = [](bool *flag) { return [flag]() -> ImageWork::Report { QThread::msleep(300); return [flag] { *flag = true; }; }; };
        QVERIFY(a.start(work(&aDone), 500) && b.start(work(&bDone), 500));   // b beginnt erst nach 300 ms
        QVERIFY(!a.start(work(&aDone), 500));                                 // eines zur Zeit
        QTRY_VERIFY(aDone && bDone);
        QVERIFY(!late);
    }

    /// Schließt ein Pane, während sein Auftrag noch wartet, gehen dessen Daten sofort, nicht erst mit dem Faden.
    void waitingWorkLetsGoOfItsData()
    {
        std::atomic_bool release = false;
        ImageWork busy(ImageWork::Lane::Output);
        QVERIFY(busy.start([&]() -> ImageWork::Report { while (!release) QThread::msleep(5); return {}; }, 10000));
        auto waiting = std::make_unique<ImageWork>(ImageWork::Lane::Output);
        auto data = std::make_shared<int>(1);
        const std::weak_ptr<int> held = data;
        bool ran = false;
        QVERIFY(waiting->start([data = std::move(data), &ran]() -> ImageWork::Report { ran = true; return {}; }, 10000));
        QVERIFY(!held.expired());
        waiting.reset();
        QVERIFY(held.expired());
        release = true;
        QTRY_VERIFY(!busy.isBusy());
        QTest::qWait(50);
        QVERIFY(!ran);
    }

    /// Ein eingefügtes Bild wird abgelegt, auch wenn sein Pane schließt, während es noch wartet. Ein leerer Auftrag ist keiner.
    void waitingStoreRunsWithoutItsPane()
    {
        std::atomic_bool release = false, stored = false;
        ImageWork busy(ImageWork::Lane::Store);
        QVERIFY(!busy.start({}, 1000) && !busy.isBusy());
        QVERIFY(busy.start([&]() -> ImageWork::Report { while (!release) QThread::msleep(5); return {}; }, 10000));
        auto waiting = std::make_unique<ImageWork>(ImageWork::Lane::Store);
        QVERIFY(waiting->start([&]() -> ImageWork::Report { stored = true; return {}; }, 10000));
        waiting.reset();
        QVERIFY(!stored);
        release = true;
        QTRY_VERIFY(stored);
    }

    /// Lief die Frist ab, bevor er an der Reihe war, beginnt der Auftrag nicht mehr: Dem Menschen ist schon gesagt, dass
    /// nichts daraus wurde. Und ein hängender zählt auch dann, wenn sein Pane verschwunden ist.
    void expiredWorkNeverStarts()
    {
        std::atomic_bool release = false, started = false;
        auto a = std::make_unique<ImageWork>(ImageWork::Lane::Store);
        ImageWork b(ImageWork::Lane::Store);
        bool late = false;
        connect(&b, &ImageWork::timedOut, this, [&] { late = true; });
        QVERIFY(a->start([&]() -> ImageWork::Report { while (!release) QThread::msleep(5); return {}; }, 400));
        QTest::qWait(50);
        QVERIFY(b.start([&]() -> ImageWork::Report { started = true; return {}; }, 150));
        a.reset();
        QVERIFY(!ImageWork::allStuck(ImageWork::Lane::Store));
        QTRY_VERIFY(late);
        QTRY_VERIFY(ImageWork::allStuck(ImageWork::Lane::Store));
        QVERIFY(!b.start([]() -> ImageWork::Report { return {}; }, 100));
        release = true;
        QTRY_VERIFY(!ImageWork::allStuck(ImageWork::Lane::Store));
        QTest::qWait(100);
        QVERIFY(!started);
    }

    void hangingStoreFreesThePane()
    {
        std::atomic_bool release = false;
        QImage image(20, 20, QImage::Format_RGB32);
        image.fill(Qt::red);
        StoredImage s;
        QSignalSpy done(&s, &StoredImage::done);
        s.setStorerForTest([&](const QString &, const QByteArray &) { while (!release) QThread::msleep(5); return pastedimages::Result{"spaet", {}}; }, 150);
        s.start(image, "x");
        QTRY_COMPARE(done.count(), 1);
        QVERIFY(done.last().first().value<pastedimages::Result>().error.contains("nicht rechtzeitig"));
        QVERIFY(!s.isBusy());
        s.start(image, "x");   // der eine Faden hängt noch: sofortige Absage
        QTRY_COMPARE(done.count(), 2);
        QVERIFY(done.last().first().value<pastedimages::Result>().error.contains(QString::fromUtf8("hängt")));
        release = true;
        QTRY_VERIFY(!ImageWork::allStuck(ImageWork::Lane::Store));
        QCOMPARE(done.count(), 2);
        bool tooBig = false;
        QVERIFY(StoredImage::toPng(image, 20, &tooBig).isEmpty() && tooBig);
        QVERIFY(!StoredImage::toPng(image, 4096, &tooBig).isEmpty() && !tooBig);
    }

    /// Ein laufender Auftrag hält das Beenden nur kurz auf, auch wenn er im System wartet und nie zurückkommt. Der
    /// Gegenfall zeigt, warum es ein eigener Vorrat ist. Ein begonnenes Ablegen wird noch fertig.
    void quittingDoesNotWait()
    {
        const auto quit = [this](const char *mode) {
            QProcess p;
            p.start(QCoreApplication::applicationFilePath(), {QString::fromLatin1(mode), m_dir.path()});
            const bool ok = p.waitForFinished(20000) && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
            const QByteArray out = p.readAllStandardOutput().trimmed();   // Zeit vom Ende von main an, selbst gemessen
            if (!ok) p.kill();
            return ok ? out.toInt() : -1;
        };
        const int own = quit("--quit-own"), shared = quit("--quit-shared"), busy = quit("--quit-busy"), store = quit("--quit-store"), stuck = quit("--quit-stuck"), useless = quit("--quit-useless");
        QVERIFY2(stuck >= 0 && stuck < 2500, qPrintable(QString::number(stuck)));       // seine Frist ist vorbei
        QVERIFY2(useless >= 0 && useless < 2500, qPrintable(QString::number(useless)));   // auf sein Ergebnis wartet niemand mehr
        qInfo("Beenden: wartende Vorschau %d ms, rechnende %d ms, Vorrat von Qt %d ms, Ablegen %d ms", own, busy, shared, store);
        QVERIFY(own >= 0 && own < 1500);
        QVERIFY(busy >= 0 && busy < 1500);
        QVERIFY(shared >= 2500);
        QVERIFY(store >= 3100 && store < 9000);   // länger als eine kurze Wartezeit, und beide werden fertig
        QCOMPARE(QDir(path("ende")).entryList(QDir::Files).size(), 2);   // auch das eingereihte
        QVERIFY(QDir(path("ende")).entryList({"*.part"}, QDir::Files).isEmpty());
#ifndef Q_OS_WIN
        const int blocked = quit("--quit-blocked");   // ein FIFO, das niemand schreibt
        QVERIFY(blocked >= 0 && blocked < 1500);
#endif
    }

    void onlyThisKeyAndOnlyInFront()
    {
        QVERIFY(TerminalItem::previewKeyCounts(Qt::ApplicationActive, Qt::ControlModifier));
        QVERIFY(!TerminalItem::previewKeyCounts(Qt::ApplicationInactive, Qt::ControlModifier));
        QVERIFY(!TerminalItem::previewKeyCounts(Qt::ApplicationActive, Qt::ControlModifier | Qt::ShiftModifier));
        QVERIFY(!TerminalItem::previewKeyCounts(Qt::ApplicationActive, Qt::NoModifier));
    }

    /// Es meldet sich nur der letzte Wunsch, und nach `cancel` keiner.
    void onlyTheLastRequestReports()
    {
        const QString a = put("a.png", encode({30, 20}, "PNG")), b = put("b.png", encode({40, 20}, "PNG"));
        ImagePreview p;
        QStringList seen;
        connect(&p, &ImagePreview::ready, this, [&](const QString &name, const ImagePreview::Result &) { seen << name; });
        p.request(a);
        p.request(a);
        p.request(b);
        QTRY_COMPARE(seen, QStringList{b});
        p.request(a);
        p.cancel();
        QTest::qWait(200);
        QCOMPARE(seen, QStringList{b});
        p.request(a);
        QTRY_COMPARE(seen, (QStringList{b, a}));
        // Verschwindet der Empfänger, während geladen wird, stürzt nichts ab.
        { ImagePreview gone; gone.request(a); }
        QTest::qWait(100);
    }

    void heldKeyShowsAndReleaseHides()
    {
        const QString a = put("bild a.png", encode({30, 20}, "PNG")).replace(' ', '_');
        QVERIFY(QFile::rename(path("bild a.png"), a));
        const QString b = put("zwei.png", encode({50, 20}, "PNG")), text = put("notiz.txt", "x");
        Pane p;
        QTRY_VERIFY(p.ready());
        p.show(0, a);
        p.show(1, b);
        p.show(2, text);
        p.show(3, QStringLiteral("https://example.invalid/bild.png"));

        p.hover(0);
        QCOMPARE(p.item.hoverLinkTarget(), a);
        QVERIFY(p.item.hoverLinkPreviewable());
        QTest::qWait(500);
        QCOMPARE(p.item.previewName(), QString());   // ohne Taste nichts

        QSignalSpy changed(&p.item, &TerminalItem::previewChanged);
        p.shortPress = 2;                            // nur kurz gedrückt, wie bei Strg+C
        QTRY_COMPARE(p.shortPress, 0);
        QTest::qWait(300);
        QCOMPARE(changed.count(), 0);

        p.held = true;
        QTRY_COMPARE(p.item.previewName(), QStringLiteral("bild_a.png"));
        QCOMPARE(p.item.previewImage().size(), QSize(30, 20));
        QVERIFY2(p.item.previewText().startsWith(QStringLiteral("30 × 20 · ")), qPrintable(p.item.previewText()));
        p.hover(1);                                  // anderes Ziel: alte Vorschau weg, neue kommt
        QCOMPARE(p.item.previewName(), QString());
        QTRY_COMPARE(p.item.previewName(), QStringLiteral("zwei.png"));
        p.held = false;
        QTRY_COMPARE(p.item.previewName(), QString());
        QVERIFY(p.item.previewImage().isNull());

        p.held = true;
        QTRY_COMPARE(p.item.previewName(), QStringLiteral("zwei.png"));
        p.leave();
        QCOMPARE(p.item.previewName(), QString());
        for (int row : {2, 3}) {
            p.hover(row);
            QVERIFY(!p.item.hoverLinkTarget().isEmpty());
            QVERIFY(!p.item.hoverLinkPreviewable());
            QTest::qWait(500);
            QCOMPARE(p.item.previewName(), QString());
        }

        p.hover(1);
        QTRY_COMPARE(p.item.previewName(), QStringLiteral("zwei.png"));
        p.item.setSession(nullptr);
        QCOMPARE(p.item.previewName(), QString());
    }

    /// Am anderen Ende meint derselbe Pfad eine andere Datei.
    void remoteSessionsShowNothing_data()
    {
        QTest::addColumn<int>("type");
        QTest::newRow("ssh") << int(Session::Type::Ssh);
        QTest::newRow("seriell") << int(Session::Type::Serial);
        QTest::newRow("Plugin") << int(Session::Type::App);
    }
    void remoteSessionsShowNothing()
    {
        QFETCH(int, type);
        const QString a = put("fern.png", encode({30, 20}, "PNG"));
        Pane p{Session::Type(type)};
        QTRY_VERIFY(p.ready());
        p.show(0, a);
        p.held = true;
        p.hover(0);
        QCOMPARE(p.item.hoverLinkTarget(), a);
        QVERIFY(!p.item.hoverLinkPreviewable());
        QTest::qWait(500);
        QCOMPARE(p.item.previewName(), QString());
    }

    /// Die echte Karte: Bild sichtbar, bleibt im Fenster, eine Absage zeigt nur Text.
    void card()
    {
        QVERIFY(QDir(m_dir.path()).mkpath("qml/QTmux"));
        QFile real(QStringLiteral(QTMUX_SOURCE_DIR "/qml/Ui/ImagePreviewCard.qml"));
        QVERIFY(real.open(QIODevice::ReadOnly));
        QVERIFY(!put("qml/QTmux/ImagePreviewCard.qml", real.readAll().replace("import QTmux", "import QTmux\nimport Drawn")).isEmpty());
        QVERIFY(!put("qml/QTmux/qmldir", "module QTmux\nsingleton Theme 1.0 Theme.qml\nImagePreviewCard 1.0 ImagePreviewCard.qml\n").isEmpty());
        QVERIFY(!put("qml/QTmux/Theme.qml", "pragma Singleton\nimport QtQuick\nQtObject { property color bgElevated: '#202020';"
                                           " property color border: '#404040'; property color textBright: 'white'; property color textDim: 'gray' }\n").isEmpty());
        qmlRegisterType<PreviewPicture>("Drawn", 1, 0, "PreviewPicture");

        const QString big = put("karte.png", encode({2000, 1500}, "PNG", QColor(0, 200, 0)));
        Pane p;
        QTRY_VERIFY(p.ready());
        p.show(8, big);
        p.show(1, put("text2.png", "kein Bild"));
        QQmlEngine engine;
        engine.addImportPath(path("qml"));
        engine.rootContext()->setContextProperty("pane", &p.item);
        QQmlComponent c(&engine);
        c.setData("import QtQuick\nimport QTmux\nWindow { width: 420; height: 300; visible: true; color: 'black'\n"
                  " ImagePreviewCard { objectName: 'card'; term: pane } }", QUrl("inline.qml"));
        std::unique_ptr<QObject> root(c.create());
        QVERIFY2(root, qPrintable(c.errorString()));
        auto *win = qobject_cast<QQuickWindow *>(root.get());
        auto *card = win->findChild<QQuickItem *>("card");
        auto *picture = win->findChild<QQuickItem *>("previewPicture");
        QVERIFY(card && picture && !card->isVisible());
        QVERIFY(QTest::qWaitForWindowExposed(win));

        const auto inside = [&] {
            return QRectF(0, 0, 420, 300).contains(QRectF(card->x(), card->y(), card->width(), card->height()));
        };
        p.held = true;
        const int col = qMin(40, int(big.size()) - 3);   // auf dem Pfad: Der ist je System verschieden lang
        p.hover(8, col);   // unten rechts: Die Karte muss nach oben und innen ausweichen
        QTRY_VERIFY(card->isVisible());
        QTRY_VERIFY(picture->isVisible() && picture->height() > 100);
        QTRY_VERIFY(inside());
        QCOMPARE(qRound(picture->width() / picture->height() * 100), 133);
        const auto middle = [&] {   // je Versuch neu: Die Karte wandert, bis ihre Höhe feststeht
            const QPointF at = picture->mapToScene(QPointF(picture->width() / 2, picture->height() / 2));
            return win->grabWindow().pixelColor((at * win->effectiveDevicePixelRatio()).toPoint());
        };
        QTRY_COMPARE(middle(), QColor(0, 200, 0));

        p.hover(1);
        QTRY_COMPARE(p.item.previewName(), QStringLiteral("text2.png"));
        QTRY_VERIFY(card->isVisible() && !picture->isVisible() && card->height() < 100 && inside());
        // Sehr niedriges Pane: Die Karte ragt nirgends heraus.
        p.hover(8, col);
        QTRY_VERIFY(picture->isVisible());
        for (int height : {120, 60, 30}) {
            win->setHeight(height);
            QTRY_COMPARE(qRound(card->parentItem()->height()), height);
            QTRY_VERIFY2(card->y() >= 0 && card->y() + card->height() <= height, qPrintable(QStringLiteral("%1: %2 + %3").arg(height).arg(card->y()).arg(card->height())));
        }
        p.held = false;
        QTRY_VERIFY(!card->isVisible());
        engine.rootContext()->setContextProperty("pane", QVariant::fromValue<QObject *>(nullptr));   // ohne Terminal: still
        QVERIFY(!card->isVisible());
    }
};

int main(int argc, char **argv)
{
    if (argc > 1 && QByteArray(argv[1]).startsWith("--quit-")) {
        const QByteArray mode = argv[1];
        const QString dir = QString::fromLocal8Bit(argc > 2 ? argv[2] : "");
        QElapsedTimer t;
        {
            QGuiApplication app(argc, argv);
            std::atomic_bool runs = false;
            ImageWork work(ImageWork::Lane::Preview);
            StoredImage first, second;
            const auto job = [&](std::function<void()> f) { work.start([&runs, f]() -> ImageWork::Report { runs = true; f(); return {}; }, 10000); };
            if (mode == "--quit-own") job([] { QThread::msleep(3000); });
            else if (mode == "--quit-busy") job([] {   // rechnet weiter, während die App abgebaut wird
                const QByteArray png = encode({1500, 1500}, "PNG");
                for (;;) ImagePreview::load(QString()), QImage::fromData(png).scaled(300, 300);
            });
#ifndef Q_OS_WIN
            else if (mode == "--quit-blocked") job([dir] {
                const QByteArray fifo = QFile::encodeName(dir + "/ewig");
                mkfifo(fifo.constData(), 0600);
                ::close(::open(fifo.constData(), O_RDONLY));
            });
#endif
            else if (mode == "--quit-stuck" || mode == "--quit-useless") {
                static ImageWork hang(ImageWork::Lane::Store);
                const bool stuck = mode == "--quit-stuck";
                hang.start([&runs]() -> ImageWork::Report { runs = true; QThread::msleep(5000); return {}; }, stuck ? 100 : 10000, stuck);
            }
            else if (mode == "--quit-store") {
                QImage image(400, 400, QImage::Format_RGB32);
                image.fill(Qt::red);
                const auto slow = [&runs](const QString &d, const QByteArray &png) { runs = true; QThread::msleep(1700); return pastedimages::store(d, png); };
                first.setStorerForTest(slow, 10000);
                second.setStorerForTest(slow, 10000);
                first.start(image, dir + "/ende");
                second.start(image, dir + "/ende");
            } else QThreadPool::globalInstance()->start([&runs] { runs = true; QThread::msleep(3000); });
            while (!runs) QThread::msleep(5);
            QThread::msleep(50);
            t.start();
        }
        std::printf("%lld\n", t.elapsed());
        std::fflush(stdout);
        ImageWork::leaveIfRunning(0);   // wie am Ende von main in der App
        return 0;
    }
    qputenv("QT_QUICK_BACKEND", "software");
    QGuiApplication app(argc, argv);
    TestImagePreview t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_imagepreview.moc"
