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

    /// Von Hand gebaute Ströme mit je einem Fehler, den kein Packer macht.
    void inflateRejectsBrokenTables()
    {
        // Bits in der Reihenfolge des Formats: Zahlen vom niedrigsten Bit an, Codes vom höchsten.
        struct Bits {
            QByteArray out = QByteArray("\x78\x9c", 2);
            int used = 8;
            void bit(int b) { if (used == 8) { out.append('\0'); used = 0; } out.back() = char(uchar(out.back()) | b << used++); }
            void number(int v, int n) { for (int i = 0; i < n; ++i) bit(v >> i & 1); }
            void code(int v, int n) { for (int i = n - 1; i >= 0; --i) bit(v >> i & 1); }
            QByteArray end(quint32 adler) const { return out + char(adler >> 24) + char(adler >> 16) + char(adler >> 8) + char(adler); }
        };
        // Ein Block mit eigenen Tabellen. Codelängen-Codes: 0, 1, 2, 16, 17, 18 je mit 3 Bit (000 … 101), 3 und 4 füllen auf.
        const auto head = [](Bits &b) {
            b.number(1, 1); b.number(2, 2);
            b.number(0, 5); b.number(0, 5); b.number(15, 4);
            const int order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
            for (const int s : order) b.number(s <= 4 || s >= 16 ? 3 : 0, 3);
        };
        enum { L0, L1, L2, L3, L4, R16, R17, R18 };
        const auto zeros = [](Bits &b, int n) { while (n > 0) { const int k = qMin(n, 138); b.code(R18, 3); b.number(k - 11, 7); n -= k; } };
        // Gut: 'a' und das Ende je ein Bit, kein Abstand. Ergibt „aa“.
        const auto block = [&](bool withEnd, bool full, bool repeatFirst) {
            Bits b;
            head(b);
            if (repeatFirst) { b.code(R16, 3); b.number(0, 2); zeros(b, 94); } else zeros(b, 97);
            b.code(full ? L1 : L2, 3);                          // 'a'
            if (withEnd) { zeros(b, 158); b.code(full ? L1 : L2, 3); }
            else { b.code(L1, 3); zeros(b, 157); b.code(L0, 3); b.code(L0, 3); }
            if (withEnd) b.code(L0, 3);                         // kein Abstand
            if (!full) {   // mit der Lücke wären das „a“ und das Ende
                b.code(0, 2); b.code(1, 2);
                return b.end(0x00620062);
            }
            b.bit(0); b.bit(0); b.bit(1);
            return b.end(0x012500C3);
        };
        const Inflated good = inflateZlib(block(true, true, false), 100);
        QVERIFY(good.ok);
        QCOMPARE(good.data, QByteArray("aa"));
        QVERIFY(!inflateZlib(block(true, false, false), 100).ok);    // Lücke: zwei Codes zu zwei Bit
        QVERIFY(!inflateZlib(block(false, true, false), 100).ok);    // kein Endezeichen
        QVERIFY(!inflateZlib(block(true, true, true), 100).ok);      // „wie vorher“ am Anfang
        // Ein vorgegebenes Wörterbuch hat hier niemand.
        QByteArray dictionary = packed("hallo");
        dictionary[1] = char(0x20);
        while ((uchar(dictionary[0]) * 256 + uchar(dictionary[1])) % 31) ++dictionary[1];
        QVERIFY(uchar(dictionary[1]) & 0x20);
        QVERIFY(!inflateZlib(dictionary, 100).ok);
        QVERIFY(!inflateZlib(packed("hallo") + 'x', 100).ok);        // etwas dahinter
    }

    /// Die Arbeit folgt der Eingabe: 16 MiB in den teuersten Formen, je gegen dieselbe Menge gewöhnlicher Daten auf diesem Rechner.
    void inflateStaysFast()
    {
        constexpr qsizetype n = 16 * 1024 * 1024;
        const QByteArray zlib("\x78\x9c", 2), one = QByteArray::fromHex("000100feff41");   // davor ein „A“, auf das Treffer zeigen
        const auto timed = [&](const char *what, const QByteArray &head, const QByteArray &unit) {
            const QByteArray d = zlib + head + unit.repeated((n - head.size() - 2) / unit.size());
            QElapsedTimer t;
            t.start();
            const bool ok = inflateZlib(d, 64 * 1024 * 1024).ok;
            qInfo("%s: %lld ms", what, t.elapsed());
            return ok ? -1 : t.elapsed();   // keine davon ist ganz; angenommen würde ein Fehler
        };
        // Der Maßstab: ein Block, dessen Zeichen alle fünfzehn Bit haben, also die meiste Arbeit je Byte Eingabe ohne jeden Trick.
        const qint64 plain = timed("lange Codes", QByteArray::fromHex("04e0d19224499224cb7e1b128b9a4756cf9e7fb8ffff1317ff7f"), QByteArray::fromHex("ffbfffdfffeffff7fffbfffdfffe7f"));
        QVERIFY(plain > 0);
        const qint64 most = 5 * plain + 100;
        const auto good = [&](qint64 ms) { return ms >= 0 && ms < most; };
        QVERIFY(good(timed("leere, feste Tabellen", {}, QByteArray("\x02\x08\x20\x80\x00", 5))));   // je zehn Bit
        QVERIFY(good(timed("leere, roh", {}, QByteArray("\x00\x00\x00\xff\xff", 5))));
        const QByteArray own = QByteArray::fromHex("04c081000000000090ff6b100007020000000040feaf41001c080000000000f9bf060170200000000000e4ff1a");
        QVERIFY(good(timed("leere, eigene Tabellen", {}, own)));
        // Eigene Tabellen und etwas Ausgabe je Block: acht Blöcke zu 16 und zu 258 Bytes.
        const QByteArray little = QByteArray::fromHex("5cc021010000000090ffaf75860b38240000000000f2ffb5ce700187040000000040febfd6192ee0900000000000c8ffd73ac3051c120000000000f9ff5a67b88043020000000020ff5feb0c1770480000000000e4ff6b9de1020e090000000080fc7fad33");
        const QByteArray much = QByteArray::fromHex("ecc081000000000090ff6b23841d38100000000000f27f6d84b00307020000000040feaf8d1076e0400000000000c8ffb511c20e1c080000000000f9bf3642d88103010000000020ffd746083b70200000000000e4ffda0861070e040000000080fc5f1b21");
        QVERIFY(good(timed("eigene Tabellen, 16 Bytes je Block", one, little)));
        QVERIFY(good(timed("eigene Tabellen, 258 Bytes je Block", one, much)));

        // Wo die Grenze liegt. Jeder Strom hier ist ganz und richtig, abgelehnt wird allein die Zahl der Tabellen.
        const auto accepted = [&](const QByteArray &head, const QByteArray &unit, int times, qsizetype bytes) {
            quint32 a = 1, b = 0;
            for (qsizetype i = 0; i < bytes; ++i) { a = (a + 'A') % 65521; b = (b + a) % 65521; }
            const quint32 sum = b << 16 | a;
            const char end[] = {1, 0, 0, char(0xff), char(0xff), char(sum >> 24), char(sum >> 16), char(sum >> 8), char(sum)};
            const Inflated i = inflateZlib(zlib + head + unit.repeated(times) + QByteArray(end, 9), 64 * 1024 * 1024);
            return i.ok && i.data == QByteArray(bytes, 'A');
        };
        QVERIFY(accepted({}, own, 256, 0));          // vier je Muster: tausendvierundzwanzig
        QVERIFY(!accepted({}, own, 257, 0));
        int most16 = 0;   // die letzte Tabelle zählt gegen das, was vor ihr herauskam
        while (8 * (most16 + 1) <= 1024 + (1 + 128 * (most16 + 1) - 16) / 256) ++most16;
        QVERIFY(accepted(one, little, most16, 1 + 128 * most16));
        QVERIFY(!accepted(one, little, most16 + 1, 1 + 128 * (most16 + 1)));
        QVERIFY(accepted(one, much, 30000, 1 + 2064 * 30000));   // mit genug Ausgabe beliebig viele
    }

    /// Der Speicher ist von vornherein der, den die Ausgabe braucht, nicht das Doppelte.
    void inflateReservesOnce()
    {
        const Inflated big = inflateZlib(packed(QByteArray(50 * 1000 * 1000, 'x')), 50 * 1000 * 1000);
        QVERIFY(big.ok && big.data.capacity() < 51 * 1000 * 1000);
        const Inflated small = inflateZlib(packed("klein"), 50 * 1000 * 1000);
        QVERIFY(small.ok && small.data.capacity() < 100);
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
                QVERIFY(t->data.size() <= t->held.bytes());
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
        QCOMPARE(k.heldBytes(), qint64(0));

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
        qint64 most = 0;
        for (int i = 0; i < 64; ++i) {
            QVERIFY(!k.feed(mega, false, false, 0));
            most = qMax(most, k.heldBytes());
        }
        QVERIFY(most <= kitty::kMaxTransferBytes + 16);
        QCOMPARE(k.heldBytes(), qint64(0));
        const auto t = k.feed({}, false, true, 0);
        QVERIFY(t && t->error == Error::TooBig && t->data.isEmpty());
        // Genau an der Grenze: 16 MiB gehen, ein Byte mehr nicht.
        QCOMPARE(whole(k, "Gi=1;" + QByteArray(kitty::kMaxTransferBytes, 'x').toBase64())->data.size(), kitty::kMaxTransferBytes);
        QCOMPARE(whole(k, "Gi=1;" + QByteArray(kitty::kMaxTransferBytes + 1, 'x').toBase64())->error, Error::TooBig);
        {   // Ein einziges Stück, das nicht passt, wird gar nicht erst angefangen.
            QVERIFY(!k.feed("Gi=1;", true, false, 0));
            QVERIFY(!k.feed(QByteArray(kitty::kMaxTransferBytes * 2, 'A'), false, false, 0));
            QCOMPARE(k.heldBytes(), qint64(0));
            QCOMPARE(k.feed({}, false, true, 0)->error, Error::TooBig);
        }
        {   // Alle Sitzungen zusammen.
            using kitty::Budget;
            using kitty::Held;
            {   // Die Rechnung selbst, auf das Byte.
                Held a(Budget::Collected), b(Budget::Collected);
                QVERIFY(a.set(kitty::kMaxHeldInApp) && !b.set(1));
                QVERIFY(!a.set(kitty::kMaxHeldInApp + 1) && a.bytes() == kitty::kMaxHeldInApp);
                QVERIFY(a.set(kitty::kMaxHeldInApp - 1) && b.set(1) && !b.set(2));
                QCOMPARE(Held::inApp(Budget::Collected), kitty::kMaxHeldInApp);
            }
            const auto full4 = [] { const qint64 n = Held::inApp(Budget::Collected); return n > 4 * kitty::kMaxTransferBytes && n <= kitty::kMaxHeldInApp; };
            const QByteArray more = "Gi=1;" + QByteArray(100, 'x').toBase64();
            {   // Vier der größten gehen, eine fünfte nicht.
                kitty::Receiver full[5];
                for (int i = 0; i < 5; ++i) QVERIFY(!full[i].feed("Gi=1,m=1;" + QByteArray(kitty::kMaxTransferBytes, 'x').toBase64(), true, true, 0));
                QVERIFY(full4());
                QVERIFY(full[3].heldBytes() > 0 && full[4].heldBytes() == 0);
            }
            QCOMPARE(Held::inApp(Budget::Collected), qint64(0));
            {   // Fertig und wartend zählt weiter, bis es weg ist, auch als Kopie.
                kitty::Receiver one;
                QList<kitty::Transfer> waiting;
                for (int i = 0; i < 4; ++i) waiting << *whole(one, "Gi=1;" + QByteArray(kitty::kMaxTransferBytes, 'x').toBase64());
                QCOMPARE(one.heldBytes(), qint64(0));
                QVERIFY(full4());
                QCOMPARE(whole(one, more)->error, Error::TooBig);
                const kitty::Transfer copy = waiting.first();
                waiting.removeFirst();
                QCOMPARE(whole(one, more)->error, Error::TooBig);
                waiting.removeLast();
                QCOMPARE(whole(one, more)->error, Error::None);
            }
            QCOMPARE(Held::inApp(Budget::Collected), qint64(0));
            kitty::Receiver many[5];
            for (int i = 0; i < 5; ++i) QVERIFY(!many[i].feed("Gi=1,m=1;" + QByteArray(kitty::kMaxTransferBytes - 3, 'x').toBase64(), true, true, 0));
            QVERIFY(Held::inApp(Budget::Collected) <= kitty::kMaxHeldInApp);
            QVERIFY(many[0].heldBytes() > 0);
            QCOMPARE(many[4].heldBytes(), qint64(0));
        }
        QCOMPARE(kitty::Held::inApp(kitty::Budget::Collected), qint64(0));
        // Ein endloser Kopf.
        QVERIFY(!k.feed("Gi=1", true, false, 0));
        for (int i = 0; i < 100; ++i) QVERIFY(!k.feed(QByteArray(1000, ','), false, false, 0));
        QVERIFY(!k.feed(";QUJD", false, true, 0));
    }

    void anAbandonedTransferExpires()
    {
        const qint64 pause = kitty::kMaxPauseMs;
        kitty::Receiver k;
        QVERIFY(!whole(k, "Gi=1,m=1;QUJD", 1000));
        QVERIFY(!whole(k, "Gm=1;QUJD", 1000 + pause));   // noch rechtzeitig
        k.expire(1000 + 2 * pause);
        QVERIFY(k.isOpen() && k.heldBytes() > 0);
        k.expire(1001 + 2 * pause);
        QVERIFY(!k.isOpen() && k.heldBytes() == 0);
        // Der Rest einer verfallenen beginnt keine neue.
        QVERIFY(!whole(k, "Gm=1;QUJD", 1002 + 2 * pause));
        QVERIFY(!whole(k, "Gm=0;QUJD", 1003 + 2 * pause));
        QVERIFY(!k.isOpen());
        // Mitten in einer Folge: Der Rest gehört zu nichts mehr.
        QVERIFY(!k.feed("Gi=1;QU", true, false, 50000));
        QVERIFY(!k.feed("JD", false, true, 50001 + pause));
        // Fremde Folgen und leere Stücke halten sie nicht am Leben.
        qint64 now = 100000;
        QVERIFY(!whole(k, "Gi=1,m=1;QUJD", now));
        for (int i = 0; i < 11; ++i) {
            whole(k, i % 2 ? "Xfremd" : "Gm=1;", now += 1000);
            QCOMPARE(k.isOpen(), i < 10);
        }
        // Tröpfeln auch nicht ewig.
        QVERIFY(!whole(k, "Gi=1,m=1;QUJD", now));
        for (qint64 t = 0; t <= kitty::kMaxTransferMs + 5000; t += 5000) whole(k, "Gm=1;QUJD", now += 5000);
        QVERIFY(!k.isOpen());
        // Geht die Uhr zurück, verfällt nichts vorzeitig, und die Frist läuft danach weiter.
        QVERIFY(!whole(k, "Gi=1,m=1;QUJD", now));
        k.expire(now - 5000000);
        QVERIFY(k.isOpen());
        k.expire(now - 5000000 + pause);
        QVERIFY(k.isOpen());
        k.expire(now - 5000000 + pause + 1);
        QVERIFY(!k.isOpen());
    }

    /// libvterm meldet einer abgebrochenen Folge kein Ende. Dann fehlt der Übertragung etwas, und sie ist verloren.
    void anAbortedSequenceEndsTheTransfer()
    {
        kitty::Receiver k;
        QVERIFY(!whole(k, "Gi=1,m=1;QUJD"));
        QVERIFY(!k.feed("Gm=1;QUJ", true, false, 0));   // hier kam CAN
        QVERIFY(!whole(k, "Gm=0;REVG"));
        QVERIFY(!k.isOpen());
        QVERIFY(!whole(k, "Gi=1,m=1;QUJD"));
        QVERIFY(!k.feed("Gm=", true, false, 0));         // schon im Kopf
        QVERIFY(!whole(k, "Gm=0;REVG"));
        // Eine fremde, die abbricht, stört nicht.
        QVERIFY(!whole(k, "Gi=1,m=1;QUJD"));
        QVERIFY(!k.feed("Xabc", true, false, 0));
        QCOMPARE(whole(k, "Gm=0;REVG")->data, QByteArray("ABCDEF"));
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
        for (const char *size : {"s=65536,v=65536", "s=1073741824,v=4", "s=4294967295,v=4294967295", "s=32768,v=32769", "s=8193,v=1", "s=8192,v=8192", "s=4097,v=4096"})
            QCOMPARE(made(QByteArray("f=32,") + size, QByteArray(16, 'x')).error, Error::TooBig);
        // Erst die Maße, dann das Entpacken: Diese Daten sind keine, und niemand merkt es.
        for (const char *size : {"s=8192,v=8192", "s=65536,v=65536"})
            QCOMPARE(made(QByteArray("f=32,o=z,") + size, "kein zlib").error, Error::TooBig);
        QCOMPARE(made("f=32,o=z,s=2,v=3", "kein zlib").error, Error::Invalid);
        {   // Ausgepacktes zählt, bis es weg ist.
            using kitty::Budget;
            using kitty::Held;
            const QByteArray largest = packed(QByteArray(ImageStore::kMaxBytes, 'x'));
            const kitty::Image a = made("f=32,s=4096,v=4096,o=z", largest);
            {
                const kitty::Image b = made("f=32,s=4096,v=4096,o=z", largest);
                QVERIFY(a.error == Error::None && b.error == Error::None);
                QCOMPARE(Held::inApp(Budget::Unpacked), kitty::kMaxUnpackedInApp);
                QCOMPARE(made("f=32,s=1,v=1,o=z", packed("abcd")).error, Error::TooBig);
                QCOMPARE(made("f=32,s=1,v=1", "abcd").error, Error::None);   // ungepackt steht es schon in der anderen Rechnung
            }
            QCOMPARE(made("f=32,s=1,v=1,o=z", packed("abcd")).error, Error::None);
        }
        QCOMPARE(kitty::Held::inApp(kitty::Budget::Unpacked), qint64(0));
        QCOMPARE(made("f=32,s=0,v=3", "xxxx").error, Error::Invalid);
        QCOMPARE(made("f=32", "xxxx").error, Error::Invalid);
        QCOMPARE(made("f=100", "kein PNG").error, Error::Invalid);
        QCOMPARE(made("f=100", "").error, Error::Incomplete);
        QCOMPARE(made("f=100", pngHead(8193, 1)).error, Error::TooBig);
        QCOMPARE(made("f=100", pngHead(4294967295u, 4294967295u)).error == Error::None, false);
        QCOMPARE(made("f=100", QByteArray("GIF89a\x10\x00\x10\x00\x00\x00\x00", 13)).error, Error::Invalid);   // ein anderes Format unter diesem Namen
        QCOMPARE(made("f=100,o=z", packed(pngHead(3, 3) + QByteArray(kitty::kMaxTransferBytes, '\0'))).error, Error::Invalid);   // gepackt klein, entpackt über der Grenze
        QCOMPARE(made("f=32,s=4096,v=4096,o=z", packed(QByteArray(ImageStore::kMaxBytes, 'x'))).data.size(), ImageStore::kMaxBytes);   // das größte, das der Speicher nimmt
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
        QVERIFY(kitty::mayReply("abc", 0) && kitty::mayReply("abc", kitty::kMaxPendingReplies - 3));
        QVERIFY(!kitty::mayReply("abc", kitty::kMaxPendingReplies - 2) && !kitty::mayReply({}, 0));
    }

    void storeKeepsSessionsApart()
    {
        ImageStore a, b;
        const auto picture = [](int side) { return ImageStore::Picture{QSize(side, side), QByteArray(side * side * 4, 'x')}; };
        QCOMPARE(a.insert(5, 0, picture(10)), 5u);
        QVERIFY(a.contains(5) && !b.contains(5));
        QVERIFY(b.show(5).rgba.isEmpty());
        b.remove(5);
        const ImageStore::Picture shown = a.show(5);
        QCOMPARE(shown.size, QSize(10, 10));
        const quint32 own = a.insert(0, 77, picture(2));
        QVERIFY(own && own != 5 && a.idForNumber(77) == own && b.idForNumber(77) == 0 && a.idForNumber(0) == 0);
        const quint32 newer = a.insert(0, 77, picture(2));
        QCOMPARE(a.idForNumber(77), newer);
        QCOMPARE(a.insert(5, 0, picture(4)), 5u);   // ersetzt
        QVERIFY(shown.rgba.size() == 400 && shown.rgba.endsWith('x'));   // das gezeigte lebt weiter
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
            QVERIFY(!a.show(1).rgba.isEmpty());   // eben gezeigt: Es geht das nächste
            QVERIFY(a.insert(9, 0, mega(16)));
            QCOMPARE(gone, QList<quint32>{2});
            QCOMPARE(a.insert(10, 0, mega(65)), 0u);
            QCOMPARE(a.count(), 4);
            a.clear();
            for (int i = 0; i < ImageStore::kMaxImages + 5; ++i) QVERIFY(a.insert(0, 0, {QSize(1, 1), QByteArray(4, 'x')}));
            QCOMPARE(a.count(), ImageStore::kMaxImages);
        }
        QCOMPARE(ImageStore::bytesInApp(), 0);
        // Ist die App voll, geht nichts Fremdes: Wer noch nichts hat, bekommt eine Absage, wer etwas hat, ersetzt Eigenes.
        ImageStore s[6];
        for (int i = 0; i < 4; ++i) QVERIFY(s[i].insert(1, 0, mega(60)));
        QCOMPARE(s[4].insert(1, 0, mega(16)), 1u);
        QCOMPARE(ImageStore::bytesInApp(), ImageStore::kMaxBytesInApp);
        QCOMPARE(s[5].insert(1, 0, mega(1)), 0u);
        QCOMPARE(s[4].insert(1, 0, mega(17)), 0u);
        QCOMPARE(s[4].show(1).size, mega(16).size);   // das alte bleibt, wenn das neue nicht passt
        QList<quint32> gone;
        s[4].onGone = [&](quint32 id) { gone << id; QVERIFY(ImageStore::bytesInApp() <= ImageStore::kMaxBytesInApp); s[4].remove(id); };
        QCOMPARE(s[4].insert(2, 0, mega(8)), 2u);
        QCOMPARE(gone, QList<quint32>{1});
        // Ersetzt: Im Moment der Meldung gibt es unter der Kennung keines. Wer sie dabei entfernt, trifft nicht das neue.
        gone.clear();
        s[4].onGone = [&](quint32 id) { gone << id; QVERIFY(!s[4].contains(id)); s[4].remove(id); };
        QCOMPARE(s[4].insert(2, 0, mega(4)), 2u);
        QCOMPARE(gone, QList<quint32>{2});
        QCOMPARE(s[4].show(2).size, mega(4).size);
        for (int i = 0; i < 4; ++i) QVERIFY(s[i].contains(1));
    }

    /// Beliebige Bytes, beliebig geteilt, dazu gültige Folgen mit einem Fehler darin. Länger mit QTMUX_FUZZ_SECONDS.
    void anyBytesAreSafe()
    {
        const int seconds = qEnvironmentVariableIntValue("QTMUX_FUZZ_SECONDS");
        quint32 seed = quint32(qEnvironmentVariableIntValue("QTMUX_FUZZ_SEED"));
        QElapsedTimer t;
        t.start();
        int runs = 0, transfers = 0, images = 0, kinds = 0;
        const char *keys = "aftomqsviIpcrxywhCUzdk";
        const QByteArrayList values{"t", "T", "q", "p", "d", "0", "1", "2", "3", "24", "32", "100", "z", "65536", "4294967295", "4294967296", "-1", "8192", "", "99999999999999999999"};
        while (seconds ? t.elapsed() < seconds * 1000 : runs < 3000) {
            std::fprintf(stderr, "%u ", seed);   // vorher, falls er abbricht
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
                s = "Gi=" + QByteArray::number(r.bounded(4)) + ",f=" + (data.startsWith("\x89PNG") ? QByteArray("100") : QByteArray::number(bpp * 8)) + ",s=" + QByteArray::number(w) + ",v=" + QByteArray::number(h) + (zip ? ",o=z" : "") + (r.bounded(3) == 0 ? ",m=1" : "");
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
                        QVERIFY(got->data.isEmpty() || got->data.capacity() <= got->held.bytes() + 32);   // nie mehr als gebucht (32: Aufrunden)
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
            // Gültige Ströme aller drei Blockarten, dann einer mit wenigen Fehlern.
            for (const int kind : {0, 1, 2}) {
                QByteArray plain = kind == 1 ? QByteArray("kurz").left(1 + r.bounded(4)) : noise(r, 1 + r.bounded(60));
                if (kind == 2) for (int k = r.bounded(200); k > 0; --k) plain += char('a' + r.bounded(1 + r.bounded(9)));
                QByteArray stream = packed(plain, kind == 0 ? 0 : 9);
                kinds |= 1 << (uchar(stream[2]) >> 1 & 3);
                const Inflated right = inflateZlib(stream, plain.size());
                QVERIFY(right.ok && right.data == plain);
                for (int e = 1 + r.bounded(3); e > 0; --e) stream[r.bounded(stream.size())] = char(r.bounded(256));
                const Inflated bent = inflateZlib(stream, 5000);
                QVERIFY(bent.data.size() <= 5000);
            }
        }
        std::fprintf(stderr, "\n");
        qInfo("%d L\xC3\xA4ufe in %lld ms, %d \xC3\x9C" "bertragungen, %d Bilder, zuletzt %u", runs, t.elapsed(), transfers, images, seed - 1);
        QCOMPARE(kinds, 7);
        QVERIFY(images > runs / 4);   // sonst übte er nur das Ablehnen
    }
};

QTEST_GUILESS_MAIN(TestKittyGraphics)
#include "tst_kittygraphics.moc"
