// QTMUX-171: Bilder aus der Zwischenablage ablegen und nur die eigenen wieder löschen.
#include <QtTest>
#include "TestSpeaks.h"
#include <QDir>
#include <QTemporaryDir>
#include <QTimeZone>

#include "PastedImages.h"
#include "ShellQuote.h"

using namespace qtmux;

class TestPastedImages : public QObject {
    Q_OBJECT

    const QDateTime m_now{QDate(2026, 12, 22), QTime(13, 45, 12), QTimeZone::UTC};

    static bool put(const QString &path, qint64 size = 3)
    {
        QFile f(path);
        return f.open(QIODevice::WriteOnly) && f.resize(size);
    }
    QString own(int daysAgo, quint32 n = 1) const { return pastedimages::fileName(m_now.addDays(-daysAgo), n); }
    static QStringList in(const QString &dir)
    {
        return QDir(dir).entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDir::Name);
    }

private slots:
    void namesAreRecognized()
    {
        const QString n = pastedimages::fileName(m_now, 0xFFABCDEF);
        QCOMPARE(n, QStringLiteral("qtmux-20261222-134512-abcdef.png"));
        QCOMPARE(pastedimages::timeOf(n), m_now);
        QCOMPARE(shellquote::quote("/a/" + n).text, "/a/" + n);   // ohne Anführungszeichen einfügbar
        for (const QString &foreign : {QStringLiteral("qtmux-20261222-134512-abcdef.png.bak"), QStringLiteral("x-qtmux-20261222-134512-abcdef.png"),
                                       QStringLiteral("qtmux-20261222-134512-ABCDEF.png"), QStringLiteral("qtmux-20261399-134512-abcdef.png"),
                                       QStringLiteral("qtmux-20261222-134512-abcdef.png\n"), QStringLiteral("qtmux-wichtig.png"), QString()})
            QVERIFY2(!pastedimages::timeOf(foreign).isValid(), qPrintable(foreign));
    }

    void storesPrivatelyAndNeverOverwrites()
    {
        QTemporaryDir d;
        const QString dir = d.filePath("neu/pasted-images");
        const auto a = pastedimages::store(dir, "PNG1", m_now), b = pastedimages::store(dir, "PNG2", m_now);
        QVERIFY2(a.ok() && b.ok(), qPrintable(a.error + b.error));
        QVERIFY(a.path != b.path);
        QFile f(a.path);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), QByteArray("PNG1"));
        QVERIFY(pastedimages::timeOf(QFileInfo(a.path).fileName()).isValid());
#ifndef Q_OS_WIN
        const auto others = QFile::ReadGroup | QFile::WriteGroup | QFile::ExeGroup | QFile::ReadOther | QFile::WriteOther | QFile::ExeOther;
        QVERIFY(!(QFileInfo(dir).permissions() & others));
        QVERIFY(!(QFileInfo(a.path).permissions() & others));
#endif
    }

    void refusesWhatItCannotStore()
    {
        QTemporaryDir d;
        QVERIFY(!pastedimages::store(d.filePath("x"), {}, m_now).ok());
        QVERIFY(!pastedimages::store(d.filePath("x"), QByteArray(pastedimages::kMaxImageBytes + 1, 'a'), m_now).ok());
        QVERIFY(!QFileInfo::exists(d.filePath("x")));
        QVERIFY(put(d.filePath("datei")));
        const auto r = pastedimages::store(d.filePath("datei"), "PNG", m_now);
        QVERIFY(!r.ok() && r.path.isEmpty() && !r.error.isEmpty());
#ifndef Q_OS_WIN
        // Ein echter Ordner, aber nicht unserer.
        if (QFileInfo("/usr").ownerId() != QFileInfo(d.path()).ownerId())
            QVERIFY(pastedimages::store("/usr", "PNG", m_now).error.contains(QString::fromUtf8("kein gewöhnlicher Ordner")));
#endif
    }

    /// Nur eigene, gewöhnliche Dateien, die zu alt sind; alles andere bleibt.
    void cleansOnlyItsOwn()
    {
        QTemporaryDir d;
        const QString old = own(8), edge = own(7), fresh = own(1);
        for (const QString &n : {old, edge, fresh, QStringLiteral("qtmux-wichtig.png"), QStringLiteral("urlaub.png"), old + ".bak"})
            QVERIFY(put(d.filePath(n)));
        QVERIFY(QDir(d.path()).mkdir(own(9, 2)));   // ein Ordner mit eigenem Namen
        QCOMPARE(pastedimages::cleanUp(d.path(), m_now), 1);
        QStringList left{edge, fresh, "qtmux-wichtig.png", "urlaub.png", old + ".bak", own(9, 2)};
        left.sort();
        QCOMPARE(in(d.path()), left);
        QCOMPARE(pastedimages::cleanUp(d.filePath("fehlt"), m_now), 0);
        // Aus der Zukunft (die Uhr ging falsch), auch wenn die Änderungszeit dasselbe sagt: überaltert. Eine Uhr, die
        // etwas nachgeht, löscht dagegen nichts.
        const auto writtenAt = [&](const QString &n, const QDateTime &when) {
            QFile f(d.filePath(n));
            return f.open(QIODevice::ReadWrite) && f.setFileTime(when, QFileDevice::FileModificationTime);
        };
        QVERIFY(put(d.filePath(own(-30, 5))) && writtenAt(own(-30, 5), m_now.addDays(30)));
        const QString slightly = pastedimages::fileName(m_now.addSecs(3600), 6);
        QVERIFY(put(d.filePath(slightly)));
        QCOMPARE(pastedimages::cleanUp(d.path(), m_now), 1);
        QVERIFY(!QFile::exists(d.filePath(own(-30, 5))) && QFile::exists(d.filePath(slightly)));
        // Reste abgebrochenen Ablegens: nach einem Tag.
        const QString running = pastedimages::fileName(m_now.addSecs(-60), 7) + ".part", torn = own(2, 8) + ".part";
        QVERIFY(put(d.filePath(running)) && put(d.filePath(torn)) && put(d.filePath("x.part")));
        QCOMPARE(pastedimages::cleanUp(d.path(), m_now), 1);
        QVERIFY(QFile::exists(d.filePath(running)) && !QFile::exists(d.filePath(torn)) && QFile::exists(d.filePath("x.part")));
    }

    /// Nie über einen Link hinweg: weder eine verlinkte Datei noch ein verlinkter Ordner.
    void neverFollowsALink()
    {
#ifdef Q_OS_WIN
        QSKIP("Links anzulegen, verlangt unter Windows besondere Rechte.");
#endif
        QTemporaryDir d, elsewhere;
        const QString target = elsewhere.filePath(own(30));
        QVERIFY(put(target));
        QVERIFY(QFile::link(target, d.filePath(own(30))));
        QCOMPARE(pastedimages::cleanUp(d.path(), m_now), 0);
        QVERIFY(QFile::exists(target) && QFileInfo(d.filePath(own(30))).isSymLink());
        const QString link = d.filePath("ordner");
        QVERIFY(QFile::link(elsewhere.path(), link));
        QCOMPARE(pastedimages::cleanUp(link, m_now), 0);
        QVERIFY(!pastedimages::store(link, "PNG", m_now).ok());
        QCOMPARE(in(elsewhere.path()), QStringList{own(30)});
        QVERIFY(QFile::link(elsewhere.filePath("gibt-es-nicht"), d.filePath("tot")));
        QVERIFY(!pastedimages::store(d.filePath("tot"), "PNG", m_now).ok());
        QCOMPARE(in(elsewhere.path()).size(), 1);
    }

    void keepsWithinItsLimits()
    {
        QTemporaryDir d;
        for (int i = 0; i < pastedimages::kMaxFiles + 5; ++i)
            QVERIFY(put(d.filePath(pastedimages::fileName(m_now.addSecs(-i), quint32(i)))));
        const auto r = pastedimages::store(d.path(), "NEU", m_now.addSecs(-80000));   // selbst als ältestes bleibt es
        QVERIFY(r.ok());
        QCOMPARE(in(d.path()).size(), pastedimages::kMaxFiles);
        QVERIFY(QFile::exists(r.path));
        QVERIFY(QFile::exists(d.filePath(pastedimages::fileName(m_now, 0))));   // die ältesten gingen
        QTemporaryDir big;
        // Fremdes zählt nicht mit und weicht nicht, auch wenn der Platz knapp ist.
        QVERIFY(put(big.filePath("urlaub.png"), pastedimages::kMaxTotalBytes));
        for (int i = 0; i < 4; ++i) QVERIFY(put(big.filePath(own(i, quint32(i))), pastedimages::kMaxTotalBytes / 3));
        QCOMPARE(pastedimages::cleanUp(big.path(), m_now), 1);
        QVERIFY(!QFile::exists(big.filePath(own(3, 3))));
        QVERIFY(QFile::exists(big.filePath("urlaub.png")));
    }
};

QTEST_GUILESS_MAIN(TestPastedImages)
#include "tst_pastedimages.moc"
