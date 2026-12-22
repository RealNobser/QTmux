// Kittys Grafik-Protokoll empfangen, entpacken, aufbewahren (QTMUX-171). Alles ohne Bildschirm und ohne Oberfläche.
#include "ImageStore.h"
#include "Inflate.h"
#include "KittyGraphics.h"

#include <QElapsedTimer>
#include <QRandomGenerator>
#include <QTest>

#include <cstdio>

using namespace qtmux;
using kitty::Action;
using kitty::Error;

namespace {

/// zlib, wie Qt es packt, ohne die vier Längen-Bytes davor.
QByteArray packed(const QByteArray &d, int level = -1) { return qCompress(d, level).mid(4); }

QByteArray noise(QRandomGenerator &r, qsizetype n)
{
    QByteArray b(n, Qt::Uninitialized);
    for (char &c : b) c = char(r.bounded(256));
    return b;
}

/// Ein PNG-Kopf mit diesen Maßen; dekodiert wird hier nichts.
QByteArray pngHead(quint32 w, quint32 h)
{
    const auto be = [](quint32 v) { const char b[4] = {char(v >> 24), char(v >> 16), char(v >> 8), char(v)}; return QByteArray(b, 4); };
    return QByteArray("\x89PNG\r\n\x1a\n", 8) + be(13) + "IHDR" + be(w) + be(h) + QByteArray("\x08\x06\x00\x00\x00", 5) + QByteArray(4, '\0');
}

std::optional<kitty::Transfer> whole(kitty::Receiver &r, const QByteArray &sequence, qint64 now = 0) { return r.feed(sequence, true, true, now); }

}  // namespace

class TestKittyGraphics : public QObject {
    Q_OBJECT
private slots:
    void inflateMatchesWhatWasPacked()
    {
        QRandomGenerator r(7);
        QByteArray repeating;
        for (int i = 0; i < 9000; ++i) repeating += "abcabcab" + QByteArray::number(i % 37);
        const QList<QByteArray> samples{"", "a", "hallo hallo hallo", QByteArray(300000, '\0'), noise(r, 100000), repeating, noise(r, 40000) + QByteArray(40000, 'x')};
        for (const QByteArray &s : samples)
            for (const int level : {0, 1, 6, 9}) {
                if (s.isEmpty()) continue;   // qCompress liefert dafür nur die Länge
                const Inflated i = inflateZlib(packed(s, level), s.size());
                QVERIFY(i.ok);
                QCOMPARE(i.data, s);
            }
        QVERIFY(inflateZlib(QByteArray::fromHex("789c030000000001"), 0).ok);   // leer, feste Tabellen
    }

    /// Kein Byte über die Grenze, auch nicht vorübergehend: Aus 300 KB würden hier 300 MB.
    void inflateStopsAtTheLimit()
    {
        const QByteArray bomb = packed(QByteArray(300 * 1000 * 1000, '\0'), 9);
        QVERIFY(bomb.size() < 400000);
        const Inflated i = inflateZlib(bomb, 1000);
        QVERIFY(!i.ok && i.data.isEmpty());
        const QByteArray small = packed("0123456789");
        QVERIFY(inflateZlib(small, 10).ok);
        QVERIFY(!inflateZlib(small, 9).ok);
        QVERIFY(!inflateZlib(small, 0).ok && !inflateZlib(small, -1).ok);
        QVERIFY(!inflateZlib(packed("0123456789", 0), 9).ok);   // ungepackter Block
    }

    /// Jede Verkürzung und jedes gekippte Bit: abgelehnt oder zufällig gleichwertig, nie falscher Inhalt.
    void inflateRejectsDamage()
    {
        const QByteArray plain = "Der schnelle braune Fuchs, der schnelle braune Fuchs und noch einmal der Fuchs.";
        for (const int level : {0, 9}) {
            const QByteArray good = packed(plain, level);
            for (qsizetype n = 0; n < good.size(); ++n) QVERIFY(!inflateZlib(good.first(n), 4096).ok);
            for (qsizetype bit = 0; bit < good.size() * 8; ++bit) {
                QByteArray bad = good;
                bad[bit / 8] = char(bad[bit / 8] ^ (1 << bit % 8));
                const Inflated i = inflateZlib(bad, 4096);
                QVERIFY(!i.ok || i.data == plain);
            }
        }
    }

    void controlKeys()
    {
        const auto p = kitty::parseControl("a=T,f=24,t=d,o=z,s=10,v=20,i=4294967295,p=7,c=3,r=4,x=1,y=2,w=5,h=6,C=1,U=1,z=-9,q=2,m=1");
        QCOMPARE(p.error, Error::None);
        const kitty::Command &c = p.command;
        QCOMPARE(c.action, Action::TransmitAndShow);
        QVERIFY(c.format == 24 && c.packed && c.width == 10 && c.height == 20 && c.id == 4294967295u && c.placement == 7);
        QVERIFY(c.cols == 3 && c.rows == 4 && c.cropX == 1 && c.cropY == 2 && c.cropWidth == 5 && c.cropHeight == 6);
        QVERIFY(c.keepCursor && c.placeholders && c.z == -9 && c.quiet == 2 && c.more && !c.continuation);
        QVERIFY(kitty::parseControl("m=1").command.continuation);
        QVERIFY(kitty::parseControl("m=0,q=1").command.continuation);
        QVERIFY(!kitty::parseControl("").command.continuation);
        QCOMPARE(kitty::parseControl("k=neu,i=5").error, Error::None);   // unbekannter Schlüssel
        for (const char *bad : {"i=4294967296", "i=99999999999", "i=-1", "i=", "i", "s=1e3", "a=x", "z=2147483648", "z=-", "z=--1", "m=2", "q=3", "d=ab", "i=1,I=2", "c=10001", "s= 1"})
            QCOMPARE(kitty::parseControl(bad).error, Error::Invalid);
        // Auch bei einem Fehler steht die Kennung für die Antwort da.
        QCOMPARE(kitty::parseControl("a=x,i=12").command.id, 12u);
    }

    /// Dateien und gemeinsamen Speicher gibt es nicht, auch nicht mit Kennung oder als Frage.
    void onlyDirectData()
    {
        for (const char *way : {"t=f", "t=t", "t=s"}) {
            kitty::Receiver r;
            const auto t = whole(r, QByteArray("Ga=q,i=3,f=100,") + way + ";" + QByteArray("/etc/hosts").toBase64());
            QVERIFY(t && t->error == Error::NotSupported && t->data.isEmpty());
            QCOMPARE(kitty::prepare(*t).error, Error::NotSupported);
            QCOMPARE(kitty::reply(t->command, t->error), QByteArray("\x1b_Gi=3;ENOTSUP:not supported\x1b\\"));
        }
    }

    /// Dieselbe Folge, an jeder Stelle geteilt, und Byte für Byte.
    void piecesDoNotMatter()
    {
        QRandomGenerator r(3);
        for (const int size : {1, 2, 3, 47}) {
            const QByteArray data = noise(r, size);
            for (const auto option : {QByteArray::Base64Encoding, QByteArray::OmitTrailingEquals}) {
                const QByteArray s = "Ga=t,i=9;" + data.toBase64(option);
                for (qsizetype cut = 0; cut <= s.size(); ++cut) {
                    kitty::Receiver k;
                    QVERIFY(!k.feed(s.first(cut), true, false, 0));
                    const auto t = k.feed(s.sliced(cut), false, true, 0);
                    QVERIFY(t && t->error == Error::None && t->command.id == 9);
                    QCOMPARE(t->data, data);
                }
                kitty::Receiver k;
                for (qsizetype i = 0; i < s.size(); ++i) QVERIFY(!k.feed(QByteArrayView(s).sliced(i, 1), i == 0, false, 0));
                const auto t = k.feed({}, false, true, 0);
                QVERIFY(t && t->data == data);
            }
        }
    }

    void chunksBecomeOneTransfer()
    {
        QRandomGenerator r(5);
        const QByteArray data = noise(r, 3000), b = data.toBase64();
        kitty::Receiver k;
        QVERIFY(!whole(k, "Ga=T,f=24,s=10,v=100,i=2,m=1;" + b.first(1024)));
        QVERIFY(!whole(k, "Gm=1;" + b.sliced(1024, 1024)));
        QVERIFY(!whole(k, "Xetwas anderes"));   // dazwischen gehört es niemandem und stört nicht
        const auto t = whole(k, "Gm=0;" + b.sliced(2048));
        QVERIFY(t && t->error == Error::None);
        QCOMPARE(t->command.action, Action::TransmitAndShow);
        QCOMPARE(t->data, data);
        QCOMPARE(kitty::prepare(*t).size, QSize(10, 100));
        QCOMPARE(k.heldBytes(), 0);

        // Eine neue verdrängt eine unfertige.
        QVERIFY(!whole(k, "Ga=t,i=1,m=1;QUJD"));
        const auto next = whole(k, "Ga=t,i=2;REVG");
        QVERIFY(next && next->command.id == 2 && next->data == "DEF");
        // Nach einem Fehler wird bis zum letzten Stück geschluckt; danach geht es normal weiter.
        QVERIFY(!whole(k, "Ga=t,i=3,m=1;Q!"));
        QVERIFY(!whole(k, "Gm=1;QUJD"));
        const auto failed = whole(k, "Gm=0;QUJD");
        QVERIFY(failed && failed->error == Error::Invalid && failed->command.id == 3 && failed->data.isEmpty());
        QVERIFY(whole(k, "Ga=t,i=4;QUJD")->error == Error::None);
    }

    void badBase64()
    {
        for (const char *b : {"Q", "QUJDR", "=", "Q=", "QU=JD=", "QUJD=", "QQ===", "QU JD", "Q\nJD", "QU-_", "\x80\xff"}) {
            kitty::Receiver k;
            const auto t = whole(k, QByteArray("Gi=1;") + b);
            if (qstrcmp(b, "QU=JD=") == 0) continue;   // zwei gültige Stücke hintereinander, wie sie beim Teilen entstehen
            QVERIFY2(t && t->error == Error::Invalid && t->data.isEmpty(), b);
        }
    }

    /// Was über die Grenze geht, wird verworfen und nicht gehalten.
    void transfersAreBounded()
    {
        kitty::Receiver k;
        const QByteArray mega(1024 * 1024, 'A');
        QVERIFY(!k.feed("Gi=1;", true, false, 0));
        qsizetype most = 0;
        for (int i = 0; i < 64; ++i) {
            QVERIFY(!k.feed(mega, false, false, 0));
            most = qMax(most, k.heldBytes());
        }
        QVERIFY(most <= 2 * kitty::kMaxTransferBytes);
        QCOMPARE(k.heldBytes(), 0);
        const auto t = k.feed({}, false, true, 0);
        QVERIFY(t && t->error == Error::TooBig && t->data.isEmpty());
        // Genau an der Grenze: 16 MiB gehen, ein Byte mehr nicht.
        QCOMPARE(whole(k, "Gi=1;" + QByteArray(kitty::kMaxTransferBytes, 'x').toBase64())->data.size(), kitty::kMaxTransferBytes);
        QCOMPARE(whole(k, "Gi=1;" + QByteArray(kitty::kMaxTransferBytes + 1, 'x').toBase64())->error, Error::TooBig);
        // Ein endloser Kopf.
        QVERIFY(!k.feed("Gi=1", true, false, 0));
        for (int i = 0; i < 100; ++i) QVERIFY(!k.feed(QByteArray(1000, ','), false, false, 0));
        QVERIFY(!k.feed(";QUJD", false, true, 0));
    }

    void anAbandonedTransferExpires()
    {
        kitty::Receiver k;
        QVERIFY(!whole(k, "Gi=1,m=1;QUJD", 1000));
        QVERIFY(!whole(k, "Gm=1;QUJD", 1000 + kitty::kMaxPauseMs));   // noch rechtzeitig
        k.expire(1000 + 2 * kitty::kMaxPauseMs);
        QVERIFY(k.heldBytes() > 0);
        k.expire(1001 + 2 * kitty::kMaxPauseMs);
        QCOMPARE(k.heldBytes(), 0);
        // Mitten in einer Folge: Der Rest gehört zu nichts mehr.
        QVERIFY(!k.feed("Gi=1;QU", true, false, 50000));
        QVERIFY(!k.feed("JD", false, true, 50001 + kitty::kMaxPauseMs));
    }

    void imagesAreCheckedBeforeDecoding()
    {
        const auto made = [](const QByteArray &control, const QByteArray &data) {
            kitty::Receiver k;
            return kitty::prepare(*k.feed("G" + control + ";" + data.toBase64(), true, true, 0));
        };
        QCOMPARE(made("f=32,s=2,v=3", QByteArray(24, 'x')).data.size(), 24);
        QCOMPARE(made("f=24,s=2,v=3", QByteArray(18, 'x')).bytesPerPixel, 3);
        QCOMPARE(made("f=32,s=2,v=3", QByteArray(23, 'x')).error, Error::Incomplete);
        QCOMPARE(made("f=32,s=2,v=3", QByteArray(25, 'x')).error, Error::Invalid);
        QCOMPARE(made("f=32,s=2,v=3,o=z", packed(QByteArray(24, 'x'))).data, QByteArray(24, 'x'));
        QCOMPARE(made("f=32,s=2,v=3,o=z", packed(QByteArray(25, 'x'))).error, Error::Invalid);   // ein Byte mehr als behauptet
        QCOMPARE(made("f=32,s=2,v=3,o=z", packed(QByteArray(23, 'x'))).error, Error::Incomplete);
        // Produkte, die in 32 Bit auf eine kleine Zahl überliefen.
        for (const char *size : {"s=65536,v=65536", "s=1073741824,v=4", "s=4294967295,v=4294967295", "s=32768,v=32769", "s=8193,v=1", "s=8192,v=8192"})
            QCOMPARE(made(QByteArray("f=32,") + size, QByteArray(16, 'x')).error, Error::TooBig);
        QCOMPARE(made("f=32,s=0,v=3", "xxxx").error, Error::Invalid);
        QCOMPARE(made("f=32", "xxxx").error, Error::Invalid);
        QCOMPARE(made("f=100", "kein PNG").error, Error::Invalid);
        QCOMPARE(made("f=100", "").error, Error::Incomplete);
        QCOMPARE(made("f=100", pngHead(8193, 1)).error, Error::TooBig);
        QCOMPARE(made("f=100", pngHead(4294967295u, 4294967295u)).error == Error::None, false);
        QCOMPARE(made("f=100", "GIF89a\x10\x00\x10\x00").error, Error::Invalid);   // ein anderes Format unter diesem Namen
        const kitty::Image png = made("f=100,o=z", packed(pngHead(30, 40)));
        QVERIFY(png.error == Error::None && png.png);
        QCOMPARE(png.size, QSize(30, 40));
    }

    /// Eine Antwort ist nie Text des Programms: Sie käme sonst als Eingabe zurück.
    void repliesCarryOnlyNumbers()
    {
        kitty::Receiver k;
        const auto t = whole(k, "Ga=q,i=31,s=1,v=1,f=24;AAAA");
        QCOMPARE(kitty::reply(t->command, Error::None), QByteArray("\x1b_Gi=31;OK\x1b\\"));
        const QByteArray evil = "Ga=x\rrm,i=31\r,p=5,I=7;!";
        const auto e = whole(k, evil);
        QCOMPARE(kitty::reply(e->command, e->error), QByteArray("\x1b_GI=7,p=5;EINVAL:invalid\x1b\\"));
        kitty::Command c;
        QCOMPARE(kitty::reply(c, Error::None), QByteArray());   // ohne Kennung fragt niemand
        c.id = 1;
        c.quiet = 1;
        QCOMPARE(kitty::reply(c, Error::None), QByteArray());
        QVERIFY(!kitty::reply(c, Error::TooBig).isEmpty());
        c.quiet = 2;
        QCOMPARE(kitty::reply(c, Error::TooBig), QByteArray());
    }

    void storeKeepsSessionsApart()
    {
        ImageStore a, b;
        const auto picture = [](int side) { return ImageStore::Picture{QSize(side, side), QByteArray(side * side * 4, 'x')}; };
        QCOMPARE(a.insert(5, 0, picture(10)), 5u);
        QVERIFY(a.contains(5) && !b.contains(5));
        QVERIFY(b.show(5) == nullptr);
        b.remove(5);
        QVERIFY(a.show(5));
        const quint32 own = a.insert(0, 77, picture(2));
        QVERIFY(own && own != 5 && a.idForNumber(77) == own && b.idForNumber(77) == 0 && a.idForNumber(0) == 0);
        const quint32 newer = a.insert(0, 77, picture(2));
        QCOMPARE(a.idForNumber(77), newer);
        QCOMPARE(a.insert(5, 0, picture(4)), 5u);   // ersetzt
        QCOMPARE(a.bytes(), qint64(64 + 16 + 16));
        QCOMPARE(a.insert(6, 0, {QSize(3, 3), QByteArray(35, 'x')}), 0u);
        QCOMPARE(a.insert(6, 0, {QSize(65536, 65536), {}}), 0u);
        QCOMPARE(a.insert(6, 0, {QSize(0, 4), {}}), 0u);
        a.clear();
        QCOMPARE(ImageStore::bytesInApp(), 0);
    }

    void storeStaysWithinItsLimits()
    {
        const auto mega = [](int n) { return ImageStore::Picture{QSize(1024, 256 * n), QByteArray(qsizetype(n) * 1024 * 1024, 'x')}; };
        {
            ImageStore a;
            QList<quint32> gone;
            a.onGone = [&](quint32 id) { gone << id; };
            for (quint32 i = 1; i <= 4; ++i) QVERIFY(a.insert(i, 0, mega(16)));
            QCOMPARE(a.bytes(), ImageStore::kMaxBytes);
            QVERIFY(a.show(1));   // eben gezeigt: Es geht das nächste
            QVERIFY(a.insert(9, 0, mega(16)));
            QCOMPARE(gone, QList<quint32>{2});
            QCOMPARE(a.insert(10, 0, mega(65)), 0u);
            QCOMPARE(a.count(), 4);
            a.clear();
            for (int i = 0; i < ImageStore::kMaxImages + 5; ++i) QVERIFY(a.insert(0, 0, {QSize(1, 1), QByteArray(4, 'x')}));
            QCOMPARE(a.count(), ImageStore::kMaxImages);
        }
        QCOMPARE(ImageStore::bytesInApp(), 0);
        // Über alle Sitzungen: Die älteste gibt nach.
        ImageStore s[5];
        for (ImageStore &one : s) QVERIFY(one.insert(1, 0, mega(60)));
        QVERIFY(ImageStore::bytesInApp() <= ImageStore::kMaxBytesInApp);
        QVERIFY(!s[0].contains(1) && s[1].contains(1) && s[4].contains(1));
    }

    /// Beliebige Bytes, beliebig geteilt, dazu gültige Folgen mit einem Fehler darin. Länger mit QTMUX_FUZZ_SECONDS.
    void anyBytesAreSafe()
    {
        const int seconds = qEnvironmentVariableIntValue("QTMUX_FUZZ_SECONDS");
        quint32 seed = quint32(qEnvironmentVariableIntValue("QTMUX_FUZZ_SEED"));
        QElapsedTimer t;
        t.start();
        int runs = 0, transfers = 0, images = 0;
        const char *keys = "aftomqsviIpcrxywhCUzdk";
        const QByteArrayList values{"t", "T", "q", "p", "d", "0", "1", "2", "3", "24", "32", "100", "z", "65536", "4294967295", "4294967296", "-1", "8192", "", "99999999999999999999"};
        while (seconds ? t.elapsed() < seconds * 1000 : runs < 3000) {
            if (seconds) std::fprintf(stderr, "%u ", seed);   // vorher, falls er abbricht
            QRandomGenerator r(seed++);
            ++runs;
            kitty::Receiver k;
            ImageStore store;
            qint64 now = 0;
            for (int n = 0; n < 12; ++n) {
                QByteArray s;
                const int w = 1 + r.bounded(12), h = 1 + r.bounded(12), bpp = r.bounded(2) ? 4 : 3;
                QByteArray data = r.bounded(5) == 0 ? pngHead(r.generate() >> r.bounded(32), r.generate() >> r.bounded(32)) : noise(r, w * h * bpp + (r.bounded(6) == 0 ? r.bounded(3) - 1 : 0));
                const bool zip = r.bounded(2);
                if (zip) data = packed(data, r.bounded(10));
                if (r.bounded(3) == 0 && !data.isEmpty()) data[r.bounded(data.size())] = char(r.bounded(256));
                s = "Gi=" + QByteArray::number(r.bounded(4)) + ",f=" + (data.startsWith("\x89PNG") ? "100" : QByteArray::number(bpp * 8)) + ",s=" + QByteArray::number(w) + ",v=" + QByteArray::number(h) + (zip ? ",o=z" : "") + (r.bounded(3) == 0 ? ",m=1" : "");
                for (int e = r.bounded(4); e > 1; --e) s += QByteArray(",") + keys[r.bounded(22)] + '=' + values.at(r.bounded(values.size()));
                s += ';' + data.toBase64();
                if (r.bounded(4) == 0) s = "Gm=" + QByteArray::number(r.bounded(2)) + ';' + data.toBase64();
                if (r.bounded(4) == 0) s = noise(r, r.bounded(200));
                for (int e = r.bounded(4); e > 2 && !s.isEmpty(); --e) s[r.bounded(s.size())] = char(r.bounded(256));
                bool initial = true;
                for (qsizetype at = 0;;) {
                    const qsizetype take = qMin<qsizetype>(s.size() - at, r.bounded(1, 80));
                    const bool final = at + take == s.size() && r.bounded(20) != 0;
                    // Eigener Speicher je Stück: ASan sieht so jeden Griff daneben.
                    const QByteArray piece(s.constData() + at, take);
                    now += r.bounded(40) == 0 ? 11000 : 1;
                    if (const auto got = k.feed(piece, initial, final, now)) {
                        ++transfers;
                        const kitty::Image i = kitty::prepare(*got);
                        const QByteArray answer = kitty::reply(got->command, i.error);
                        for (qsizetype c = 1; c + 2 < answer.size(); ++c) QVERIFY(uchar(answer[c]) >= 0x20 && uchar(answer[c]) < 0x7F);
                        if (i.error == Error::None) {
                            ++images;
                            QVERIFY(i.size.width() <= kitty::kMaxSide && i.size.height() <= kitty::kMaxSide);
                            if (!i.png) QCOMPARE(i.data.size(), qsizetype(i.size.width()) * i.size.height() * i.bytesPerPixel);
                            if (i.bytesPerPixel == 4) QVERIFY(store.insert(got->command.id, got->command.number, {i.size, i.data}));
                        }
                    }
                    initial = false;
                    at += take;
                    if (at >= s.size()) break;
                }
            }
            inflateZlib(QByteArray("\x78\x9c", 2) + noise(r, r.bounded(300)), r.bounded(5000));
        }
        qInfo("%d Läufe in %lld ms, %d Übertragungen, %d Bilder, zuletzt %u", runs, t.elapsed(), transfers, images, seed - 1);
        QVERIFY(images > runs / 4);   // sonst übte er nur das Ablehnen
    }
};

QTEST_GUILESS_MAIN(TestKittyGraphics)
#include "tst_kittygraphics.moc"
