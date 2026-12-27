// QTMUX-238: Eine Verlaufsdatei, die beim Start da ist und sich nicht lesen lässt, geht nicht verloren. Kurz gesperrt: Der
// Verlauf kommt. Sonst: Kein Speichern, kein Beenden und kein Aufräumen dieses Laufs fasst sie an, der Bericht nennt sie, und
// der nächste Start holt sie. Sperre und Lesefehler sind nachgestellt, „zu groß“ ist eine wirkliche Datei.
// QTMUX-239: Auch ein Start „Ohne Verlauf“ und ein misslungenes Speichern lassen den alten Verlauf ganz.
#include "HistoryDump.h"
#include "SafeFileRead.h"
#include "SceneStill.h"
#include "Session.h"
#include "Theme.h"
#include "UiTestEnv.h"
#include "UnseenMain.h"
#include "VtScreen.h"

#include <QElapsedTimer>
#include <QQmlExpression>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSaveFile>
#include <QtQml/QQmlExtensionPlugin>

#include <array>
#ifndef Q_OS_WIN
#include <csignal>
#include <sys/resource.h>
#endif

Q_IMPORT_QML_PLUGIN(QTmuxPlugin)

using namespace qtmux;

namespace {
const QByteArray kOld = "ALTER VERLAUF\r\n";

QByteArray bytesOf(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("nicht lesbar");
}
void put(const QString &path, const QByteArray &data)
{
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QCOMPARE(f.write(data), data.size());
}
/// `name` ist die ersten `times` Male nicht zu lesen (-1 = nie), alles andere schon.
safefile::Reader failing(const QString &name, bool busy, int times, int *reads)
{
    return [=](const QString &path, qint64 most) {
        if (!name.isEmpty() && !path.endsWith(QLatin1Char('/') + name)) return safefile::read(path, most);
        if (++*reads > times && times >= 0) return safefile::read(path, most);
        safefile::Result r;
        r.error = QStringLiteral("nachgestellt");
        r.busy = busy;
        return r;
    };
}
QQuickItem *itemNamed(QQuickItem *root, const QString &name)
{
    if (!root || !root->isVisible()) return nullptr;
    if (root->objectName() == name) return root;
    for (QQuickItem *c : root->childItems())
        if (QQuickItem *hit = itemNamed(c, name)) return hit;
    return nullptr;
}
} // namespace

class TestHistoryKept : public QObject {
    Q_OBJECT
    UnseenMain m_main;
    SessionModel *m_sessions = nullptr;
    QString m_folder;

    QVariant js(const QString &code) const
    {
        QQmlExpression e(qmlContext(m_main.win), m_main.win, code);
        bool undefined = false;
        const QVariant v = e.evaluate(&undefined);
        if (e.hasError()) qWarning("%s", qPrintable(e.error().toString()));
        return v;
    }
    void start(const QString &lang = QStringLiteral("de"))
    {
        m_main.start(lang);
        if (QTest::currentTestFailed()) return;
        m_sessions = qobject_cast<SessionModel *>(m_main.named("sessions"));
        QVERIFY(m_sessions);
        m_main.win->resize(1000, 600);
        m_main.win->show();
        QVERIFY(QTest::qWaitForWindowExposed(m_main.win));
        for (Session *s : m_sessions->sessions()) QTRY_VERIFY(!s->hasPendingHistory());
    }
    void quit()
    {
        m_main.win->close();
        QTRY_VERIFY(!m_main.win->isVisible());
        m_main.stop();
        m_sessions = nullptr;
    }
    QString fileOf(int pane) const { return m_folder + QStringLiteral("/%1.ans").arg(pane); }
    /// Text der Sitzung im Bereich `pane`.
    QString textOf(int pane) const
    {
        const int sid = js(QStringLiteral("(findLeaf(%1) || {leaf: {sessionId: -1}}).leaf.sessionId").arg(pane)).toInt();
        Session *s = m_sessions->sessionById(sid);
        return s ? QString::fromUtf8(s->screen()->serializeAnsi()) : QStringLiteral("<keine Sitzung>");
    }
    QVariantMap report() const { return m_sessions->restoreReport(3, true); }

private slots:
    void initTestCase()
    {
        QGuiApplication::setQuitOnLastWindowClosed(false);
        m_main.prepare(QStringLiteral("QTmux-historykept"));
        m_folder = QFileInfo(QSettings().fileName()).absolutePath() + QStringLiteral("/../../data/history");
    }
    void cleanup()
    {
        m_main.stop();
        SessionModel::setHistoryReaderForTest({});
    }

    void twoRuns_data()
    {
        QTest::addColumn<QString>("fault");
        QTest::addColumn<bool>("closesIt");
        for (const char *f : {"gesperrt", "anderer Fehler", "zu groß"}) {
            QTest::addRow("%s", f) << QString::fromUtf8(f) << false;
            QTest::addRow("%s, Bereich geschlossen", f) << QString::fromUtf8(f) << true;
        }
    }
    void twoRuns()
    {
        QFETCH(QString, fault);
        QFETCH(bool, closesIt);
        QSettings().setValue(QStringLiteral("window/restoreSessionMode"), 2);
        QSettings().remove(QStringLiteral("windows"));
        QSettings().remove(QStringLiteral("sessions"));   // was andere Tests hier ließen, zöge der Start um
        start();
        if (QTest::currentTestFailed()) return;
        js(QStringLiteral("splitPane(Qt.Horizontal, true)"));
        QTRY_COMPARE(js(QStringLiteral("paneCount")).toInt(), 2);
        const int kept = js(QStringLiteral("firstLeaf(layout).paneId")).toInt(), other = js(QStringLiteral("activePaneId")).toInt();
        QVERIFY(kept > 0 && other > 0 && kept != other);
        quit();
        if (QTest::currentTestFailed()) return;
        const bool huge = fault == QStringLiteral("zu groß");
        put(fileOf(kept), kOld);
        put(fileOf(other), kOld);
        if (huge) {
            QFile f(fileOf(kept));
            QVERIFY(f.open(QIODevice::ReadWrite) && f.resize(safefile::limits::kHistoryDump + 1));
        }
        const QFileInfo was(fileOf(kept));
        const QDateTime stamp = was.lastModified();
        const qint64 size = was.size();
        const auto untouched = [&] {
            QFile f(fileOf(kept));
            return f.open(QIODevice::ReadOnly) && f.size() == size && f.read(kOld.size()) == kOld && QFileInfo(f).lastModified() == stamp;
        };

        int reads = 0;
        if (!huge) SessionModel::setHistoryReaderForTest(failing(QFileInfo(fileOf(kept)).fileName(), fault == u"gesperrt", -1, &reads));
        start();
        if (QTest::currentTestFailed()) return;
        QVERIFY(untouched());                                             // Aufräumen beim Start
        QVERIFY(!textOf(kept).contains("ALTER") && textOf(other).contains("ALTER"));
        QCOMPARE(report().value("historyUnread").toInt(), 1);
        js(QStringLiteral("autosaveWindows()"));
        QVERIFY(untouched());                                             // laufendes Speichern
        if (closesIt) {
            js(QStringLiteral("activePaneId = %1; closePane()").arg(kept));
            QTRY_COMPARE(js(QStringLiteral("paneCount")).toInt(), 1);
            QCOMPARE(report().value("historyUnread").toInt(), 0);
            js(QStringLiteral("pruneAllHistory()"));
            QVERIFY(untouched());
        }
        quit();
        if (QTest::currentTestFailed()) return;
        QVERIFY(untouched());                                             // Beenden
        QVERIFY(bytesOf(fileOf(other)) != kOld);                          // der andere Bereich wird gespeichert wie immer

        if (closesIt || huge) return;
        SessionModel::setHistoryReaderForTest({});
        start();
        if (QTest::currentTestFailed()) return;
        QVERIFY2(textOf(kept).contains("ALTER"), qPrintable(textOf(kept)));
        QCOMPARE(report().value("historyUnread").toInt(), 0);
        quit();
        QVERIFY(bytesOf(fileOf(kept)).contains("ALTER") && !untouched());  // und wird wieder gespeichert
    }

    void aShortLockCostsNothing()
    {
        QDir().mkpath(m_folder);
        put(fileOf(901), kOld);
        int reads = 0;
        SessionModel::setHistoryReaderForTest(failing({}, true, 3, &reads));
        SessionModel m;
        const int row = m.createSerialSession(QStringLiteral("qtmux-test-kein-port"), 9600);
        m.loadHistoryFor(row, 901);
        QVERIFY(m.sessions().at(row)->hasPendingHistory());
        QCOMPARE(reads, 4);
        QCOMPARE(m.restoreReport(3, true).value("historyUnread").toInt(), 0);
    }

#ifndef Q_OS_WIN
    /// Ein Verweis, dessen Ziel gerade fehlt (etwa ein nicht eingehängtes Laufwerk), ist auch ein vorhandener Verlauf.
    void aLinkWithoutItsTargetIsKept()
    {
        QDir().mkpath(m_folder);
        const QString away = QDir::cleanPath(m_folder + QStringLiteral("/fort/ziel"));
        QVERIFY(QFile::link(away, fileOf(902)));
        SessionModel::setHistoryReaderForTest({});
        SessionModel m;
        const int row = m.createSerialSession(QStringLiteral("qtmux-test-kein-port"), 9600);
        m.loadHistoryFor(row, 902);
        QCOMPARE(m.restoreReport(3, true).value("historyUnread").toInt(), 1);
        m.pruneHistoryExcept({});
        QCOMPARE(QFileInfo(fileOf(902)).symLinkTarget(), away);
        QVERIFY(QFile::remove(fileOf(902)));
    }
#endif

    // Viele gesperrte Verläufe halten den Start zusammen so lange auf wie einer.
    void theWaitIsSharedByAll()
    {
        constexpr int kFiles = 20;
        QDir().mkpath(m_folder);
        for (int i = 0; i < kFiles; ++i) put(fileOf(910 + i), kOld);
        int reads = 0;
        SessionModel::setHistoryReaderForTest(failing({}, true, -1, &reads));
        SessionModel m;
        QList<int> rows;
        for (int i = 0; i < kFiles; ++i) rows << m.createSerialSession(QStringLiteral("qtmux-test-kein-port"), 9600);
        QElapsedTimer t;
        t.start();
        for (int i = 0; i < kFiles; ++i) m.loadHistoryFor(rows.at(i), 910 + i);
        QVERIFY2(t.elapsed() >= safefile::kBusyWaitMs - 20 && t.elapsed() < 4 * safefile::kBusyWaitMs, qPrintable(QString::number(t.elapsed())));
        QVERIFY(reads >= kFiles + 1);
        QCOMPARE(m.restoreReport(3, true).value("historyUnread").toInt(), kFiles);
        m.pruneHistoryExcept({});
        for (int i = 0; i < kFiles; ++i) m.saveHistoryFor(rows.at(i), 910 + i);
        for (int i = 0; i < kFiles; ++i) QCOMPARE(bytesOf(fileOf(910 + i)), kOld);
    }

    void theReportSaysSo_data()
    {
        QTest::addColumn<int>("count");
        QTest::addColumn<QString>("lang");
        QTest::addColumn<bool>("dark");
        QTest::addColumn<int>("width");
        QTest::addColumn<QString>("text");
        QTest::newRow("eins") << 1 << "de" << false << 1000 << "Bei einem Terminal ließ sich der frühere Verlauf nicht lesen; er bleibt gespeichert.";
        QTest::newRow("viele") << 14 << "de" << true << 1000 << "Bei 14 Terminals ließ sich der frühere Verlauf nicht lesen; er bleibt gespeichert.";
        QTest::newRow("viele, englisch, klein") << 14 << "en" << false << 420 << "The earlier history of 14 terminals could not be read; it stays saved.";
    }
    void theReportSaysSo()
    {
        QFETCH(int, count);
        QFETCH(QString, lang);
        QFETCH(bool, dark);
        QFETCH(int, width);
        QFETCH(QString, text);
        QSettings().setValue(QStringLiteral("window/restoreSessionMode"), 2);
        QSettings().remove(QStringLiteral("windows"));
        QSettings().remove(QStringLiteral("sessions"));   // was andere Tests hier ließen, zöge der Start um
        start(lang);
        if (QTest::currentTestFailed()) return;
        for (int i = 1; i < count; ++i) js(QStringLiteral("newSession(true)"));
        QTRY_COMPARE(m_sessions->count(), count);
        for (Session *x : m_sessions->sessions()) QTRY_VERIFY(!x->screen()->serializeAnsi().isEmpty());   // sonst entsteht keine Datei
        quit();
        if (QTest::currentTestFailed()) return;
        for (const QFileInfo &f : QDir(m_folder).entryInfoList({QStringLiteral("*.ans")})) put(f.filePath(), kOld);
        int reads = 0;
        SessionModel::setHistoryReaderForTest(failing({}, false, -1, &reads));
        start(lang);
        if (QTest::currentTestFailed()) return;
        qmlEngine(m_main.win)->singletonInstance<Theme *>("QTmux", "Theme")->setMode(dark ? Theme::Dark : Theme::Light);
        m_main.win->resize(width, 600);
        QVERIFY(sceneStill(m_main.win));
        QQuickItem *notice = qobject_cast<QQuickItem *>(m_main.named("restoreNotice"));
        QVERIFY(notice && notice->isVisible());
        QQuickItem *line = itemNamed(notice, QStringLiteral("restoreSummary"));
        QVERIFY(line);
        QCOMPARE(line->property("text").toString(), text);
        js(QStringLiteral("restoreNotice.openList()"));
        QQuickItem *top = m_main.win->contentItem();
        QTRY_VERIFY(itemNamed(top, QStringLiteral("restoreEntry0")));
        QVERIFY(sceneStill(m_main.win));
        const auto grab = [&](const char *what) {
            if (const QString dir = qEnvironmentVariable("QTMUX_TEST_PICTURES"); !dir.isEmpty())
                QVERIFY(m_main.win->grabWindow().save(dir + QStringLiteral("/history-%1-%2-%3.png").arg(count).arg(lang, QLatin1String(what))));
        };
        grab("anfang");
        QQuickItem *reason = itemNamed(top, QStringLiteral("restoreReason0"));
        QVERIFY(reason && !reason->property("truncated").toBool());
        QVERIFY(reason->property("text").toString().contains(lang == u"de" ? QStringLiteral("wird nicht gespeichert") : QStringLiteral("is not saved")));
        // Der letzte Eintrag ist mit der Tastatur zu erreichen und liegt dann im Fenster, ebenso der Satz darunter.
        for (int i = 1; i < count; ++i) QTest::keyClick(m_main.win, Qt::Key_Down);
        QQuickItem *last = itemNamed(top, QStringLiteral("restoreEntry%1").arg(count - 1)), *foot = itemNamed(top, QStringLiteral("restoreFoot"));
        QVERIFY(last && foot && last->hasActiveFocus());
        QVERIFY(sceneStill(m_main.win));
        grab("ende");
        QTRY_VERIFY(last->mapToScene(QPointF(0, last->height())).y() <= foot->mapToScene(QPointF(0, 0)).y() + 0.5);
        QVERIFY(foot->mapToScene(QPointF(0, foot->height())).y() <= m_main.win->height());
        // Schließen und wiederholen: über die Befehlspalette kommt der Bericht zurück.
        js(QStringLiteral("restoreNotice.closeList(); dismissRestoreNotice()"));
        QTRY_VERIFY(!notice->isVisible());
        js(QStringLiteral("showRestoreReport()"));
        QTRY_VERIFY(notice->isVisible() && itemNamed(top, QStringLiteral("restoreEntry0")));
        js(QStringLiteral("restoreNotice.closeList()"));
        quit();
    }

    // „Ohne Verlauf“, zweimal hintereinander: Der gespeicherte Verlauf bleibt byte-gleich liegen und kommt mit „Alles“ zurück.
    void withoutHistoryKeepsWhatIsSaved()
    {
        const auto mode = [](int m) { QSettings().setValue(QStringLiteral("window/restoreSessionMode"), m); };
        mode(2);
        QSettings().remove(QStringLiteral("windows"));
        QSettings().remove(QStringLiteral("sessions"));
        start();
        if (QTest::currentTestFailed()) return;
        js(QStringLiteral("splitPane(Qt.Horizontal, true)"));
        QTRY_COMPARE(js(QStringLiteral("paneCount")).toInt(), 2);
        const int kept = js(QStringLiteral("firstLeaf(layout).paneId")).toInt(), closed = js(QStringLiteral("activePaneId")).toInt();
        quit();
        if (QTest::currentTestFailed()) return;
        put(fileOf(kept), kOld);
        put(fileOf(closed), kOld);

        const auto sessionIn = [&](int pane) {
            return m_sessions->sessionById(js(QStringLiteral("(findLeaf(%1) || {leaf: {sessionId: -1}}).leaf.sessionId").arg(pane)).toInt());
        };
        mode(1);
        int added = 0;
        for (int run = 1; run <= 2; ++run) {
            start();
            if (QTest::currentTestFailed()) return;
            QCOMPARE(js(QStringLiteral("paneCount")).toInt(), run == 1 ? 2 : 3);
            QCOMPARE(bytesOf(fileOf(kept)), kOld);                        // Aufräumen beim Start
            QCOMPARE(bytesOf(fileOf(closed)), kOld);
            QVERIFY(!textOf(kept).contains("ALTER"));
            QCOMPARE(report().value("historyUnread").toInt(), 0);         // gewollt, kein Lesefehler
            Session *s = sessionIn(kept);
            QVERIFY(s);
            s->screen()->inputWrite("NEUER TEXT\r\n");
            if (run == 1) {
                js(QStringLiteral("splitPane(Qt.Horizontal, true)"));
                QTRY_COMPARE(js(QStringLiteral("paneCount")).toInt(), 3);
                added = js(QStringLiteral("activePaneId")).toInt();
                QTRY_VERIFY(sessionIn(added) && !sessionIn(added)->hasPendingHistory());
                sessionIn(added)->screen()->inputWrite("ERSTER LAUF\r\n");
            } else {
                js(QStringLiteral("activePaneId = %1; closePane()").arg(closed));
                QTRY_COMPARE(js(QStringLiteral("paneCount")).toInt(), 2);
                mode(2);                                                  // Umstellen im Betrieb gibt den alten nicht preis
                js(QStringLiteral("restoreSessionMode = 2"));
            }
            quit();
            if (QTest::currentTestFailed()) return;
            QCOMPARE(bytesOf(fileOf(kept)), kOld);                        // Beenden
            QVERIFY(bytesOf(fileOf(added)).contains("ERSTER LAUF"));      // wo nichts lag, wird gespeichert
            if (run == 1) QCOMPARE(bytesOf(fileOf(closed)), kOld);
            else QVERIFY(!QFile::exists(fileOf(closed)));                 // geschlossen heißt: auch der Verlauf geht
        }
        start();
        if (QTest::currentTestFailed()) return;
        QVERIFY2(textOf(kept).contains("ALTER"), qPrintable(textOf(kept)));
        QVERIFY(textOf(added).contains("ERSTER LAUF"));
        quit();
        QVERIFY(bytesOf(fileOf(kept)) != kOld);                           // und wird wieder gespeichert
    }

    // „Ohne Verlauf“ und es lag keiner da: Dann wird er gespeichert, es gibt nichts zu schützen.
    void withoutHistorySavesWhereNoneWas()
    {
        QDir().mkpath(m_folder);
        QFile::remove(fileOf(955));
        SessionModel m;
        const int row = m.createSerialSession(QStringLiteral("qtmux-test-kein-port"), 9600);
        m.skipHistoryFor(row, 955);
        m.sessions().at(row)->start(80, 24);
        QTRY_VERIFY(!m.sessions().at(row)->hasPendingHistory());
        m.sessions().at(row)->screen()->inputWrite("NEUER TEXT\r\n");
        m.saveHistoryFor(row, 955);
        QVERIFY(bytesOf(fileOf(955)).contains("NEUER TEXT"));
        m.pruneHistoryExcept({});
    }

    // Wer die Datei offen hat, sieht beim Speichern nie einen halben Stand (unter Windows gelingt es dann nicht).
    void savingReplacesTheWholeFile()
    {
        QDir().mkpath(m_folder);
        put(fileOf(960), kOld);
        SessionModel m;
        const int row = m.createSerialSession(QStringLiteral("qtmux-test-kein-port"), 9600);
        m.sessions().at(row)->screen()->inputWrite("NEUER TEXT\r\n");
        {
            QFile reader(fileOf(960));
            QVERIFY(reader.open(QIODevice::ReadOnly));
            m.saveHistoryFor(row, 960);
            QCOMPARE(reader.readAll(), kOld);
        }
        m.saveHistoryFor(row, 960);
        QVERIFY(bytesOf(fileOf(960)).contains("NEUER TEXT"));
        {
            // So heißt die Zwischendatei von Qt wirklich; danach sucht das Aufräumen. Unter Linux hat sie beim Schreiben keinen
            // Namen, wenn das Dateisystem es erlaubt (O_TMPFILE); steht dort einer, gilt dieselbe Form.
            QSaveFile half(fileOf(960));
            QVERIFY(half.open(QIODevice::WriteOnly));
            const QStringList names = QDir(m_folder).entryList({QStringLiteral("960.ans.*")}, QDir::Files);
#ifdef Q_OS_LINUX
            QVERIFY2(names.size() <= 1, qPrintable(names.join(u' ')));
#else
            QCOMPARE(names.size(), 1);
#endif
            for (const QString &n : names) QVERIFY2(QRegularExpression(QStringLiteral("\\A960\\.ans\\.[A-Za-z]{6}\\z")).match(n).hasMatch(), qPrintable(n));
        }
        // Der Rest eines Schreibens, das mittendrin endete, bleibt nicht für immer liegen; Fremdes schon.
        put(fileOf(960) + QStringLiteral(".aBcdEf"), kOld);
        put(m_folder + QStringLiteral("/notiz.ans.aBcdEf"), kOld);
        m.pruneHistoryExcept({960});
        QCOMPARE(QDir(m_folder).entryList({QStringLiteral("960*"), QStringLiteral("notiz*")}, QDir::Files, QDir::Name),
                 (QStringList{"960.ans", "notiz.ans.aBcdEf"}));
        QFile::remove(m_folder + QStringLiteral("/notiz.ans.aBcdEf"));
        m.pruneHistoryExcept({});
    }

    // Nie mehr schreiben, als wieder gelesen wird: Sonst bliebe die Datei für immer liegen, und das Terminal speicherte
    // keinen Verlauf mehr. Weg fallen die ältesten Zeilen.
    void tooMuchKeepsTheNewest()
    {
        const auto back = qScopeGuard([] { SessionModel::setHistoryLimitForTest(0); });
        SessionModel::setHistoryLimitForTest(20000);
        QDir().mkpath(m_folder);
        SessionModel m;
        const int row = m.createSerialSession(QStringLiteral("qtmux-test-kein-port"), 9600);
        VtScreen *screen = m.sessions().at(row)->screen();
        screen->inputWrite("\x1b[38;2;200;30;30m\x1b]8;;https://example.org/ziel\x1b\\");   // gilt für alle Zeilen, steht im Strom nur einmal
        for (int i = 0; i < 1000; ++i) screen->inputWrite("Zeile " + QByteArray::number(i) + " ä" + QByteArray(40, 'x') + "\r\n");
        QVERIFY(screen->serializeAnsi().size() > 40000);
        m.saveHistoryFor(row, 962);
        const QByteArray saved = bytesOf(fileOf(962));
        QVERIFY2(saved.size() <= 20000 && saved.size() > 14000, qPrintable(QString::number(saved.size())));
        QVERIFY2(saved.left(200).contains("\x1b[0;38;2;200;30;30m"), saved.left(200).toPercentEncoding(" ;[").constData());
        QVERIFY(saved.contains("Zeile 999 ") && !saved.contains("Zeile 0 "));

        SessionModel again;                                              // der nächste Start liest sie und speichert wieder
        const int back2 = again.createSerialSession(QStringLiteral("qtmux-test-kein-port"), 9600);
        again.loadHistoryFor(back2, 962);
        QCOMPARE(again.restoreReport(3, true).value("historyUnread").toInt(), 0);
        QTRY_VERIFY(!again.sessions().at(back2)->hasPendingHistory());
        const VtScreen *shown = again.sessions().at(back2)->screen();
        const QByteArray text = shown->serializeAnsi();
        QVERIFY(text.contains("Zeile 999 "));
        const qsizetype first = text.indexOf("Zeile ");                  // die erste ist ganz, rot und noch ein Link
        QVERIFY2(first > 0 && text.left(first).contains("\x1b[0;38;2;") && text.left(first).contains("https://example.org/ziel"), text.left(300).toPercentEncoding(" ;[").constData());
        QVERIFY(text.mid(first, 60).contains("ä" + QByteArray(40, 'x')));
        m.pruneHistoryExcept({});
    }

    // Eine einzige Zeile, länger als die Grenze, so wie `serializeAnsi` sie wirklich liefert: Dahinter stehen immer ein
    // Umbruch und das Ende von Farbe und Link. Das allein ist kein Verlauf.
    void oneLongLineKeepsItsEnd_data()
    {
        QTest::addColumn<QByteArray>("before");
        QTest::addColumn<bool>("styled");
        QTest::addColumn<bool>("links");
        const QByteArray link("\x1b]8;;https://example.org/ziel\x1b\\");
        QTest::newRow("Farbwechsel") << QByteArray() << true << false;
        QTest::newRow("Farbwechsel, offener Link") << link << true << false;
        QTest::newRow("nur Text") << QByteArray() << false << false;
        QTest::newRow("nur Text, offener Link") << link << false << false;
        QTest::newRow("viele Links") << QByteArray() << false << true;
    }
    void oneLongLineKeepsItsEnd()
    {
        QFETCH(QByteArray, before);
        QFETCH(bool, styled);
        QFETCH(bool, links);
        const auto back = qScopeGuard([] { SessionModel::setHistoryLimitForTest(0); });
        QDir().mkpath(m_folder);
        SessionModel m;
        const int row = m.createSerialSession(QStringLiteral("qtmux-test-kein-port"), 9600);
        VtScreen *screen = m.sessions().at(row)->screen();
        screen->inputWrite(before);
        for (int i = 0; i < 300; ++i) {
            if (styled) screen->inputWrite(i % 2 ? "\x1b[1m" : "\x1b[22m");
            if (links) screen->inputWrite("\x1b]8;;https://example.org/" + QByteArray::number(i) + "\x1b\\");
            screen->inputWrite("w" + QByteArray::number(1000 + i));
        }
        const QByteArray whole = screen->serializeAnsi();
        QCOMPARE(whole.count("\r\n"), 1);
        QVERIFY(whole.endsWith("\x1b[0m"));
        const auto plain = [](const QByteArray &ansi) {
            VtScreen s(24, 80);
            s.inputWrite(ansi);
            return s.screenText().remove(u'\n').trimmed();
        };
        const QString all = plain(whole);
        for (int most = 400; most < 480; ++most) {                       // jede Stelle, auch mitten in Farbe und Link
            SessionModel::setHistoryLimitForTest(most);
            m.saveHistoryFor(row, 963);
            QByteArray saved = bytesOf(fileOf(963));
            QVERIFY2(!saved.isEmpty() && saved.size() <= most, qPrintable(QString::number(saved.size())));
            QVERIFY(historydump::takeHeader(saved) > 0);
            const QString text = plain(saved);
            QVERIFY2(text.endsWith(QStringLiteral("w1299")) && all.endsWith(text), qPrintable(QString::number(most) + u' ' + text));
        }
        m.pruneHistoryExcept({});
    }

    // Der Platz wird genutzt: Eine überlange Zeile bleibt zum Teil, auch wenn nach ihr noch kurze kommen.
    void theRoomIsUsed_data()
    {
        QTest::addColumn<bool>("styled");
        QTest::addColumn<int>("letters");
        QTest::addColumn<QByteArray>("after");
        QTest::newRow("bunt, ohne Umbruch") << true << 6000 << QByteArray();
        QTest::newRow("bunt, mit Zeilenende") << true << 6000 << QByteArray("\r\n");
        QTest::newRow("schlicht") << false << 48000 << QByteArray();
        QTest::newRow("schlicht, mit Zeilenende") << false << 48000 << QByteArray("\r\n");
        QTest::newRow("schlicht, letztes Wort bunt") << false << 48000 << QByteArray("\x1b[31mFEHLER\x1b[0m");
        QTest::newRow("schlicht, letztes Wort ein Link") << false << 48000 << QByteArray("\x1b]8;;https://example.org/ziel\x1b\\hier\x1b]8;;\x1b\\");
        QTest::newRow("bunt, danach drei kurze") << true << 6000 << QByteArray("\r\nkurz 1\r\nkurz 2\r\nkurz 3\r\n");
        QTest::newRow("schlicht, danach drei kurze") << false << 48000 << QByteArray("\r\nkurz 1\r\nkurz 2\r\nkurz 3\r\n");
    }
    void theRoomIsUsed()
    {
        QFETCH(bool, styled);
        QFETCH(int, letters);
        QFETCH(QByteArray, after);
        const auto back = qScopeGuard([] { SessionModel::setHistoryLimitForTest(0); });
        SessionModel::setHistoryLimitForTest(20000);
        QDir().mkpath(m_folder);
        SessionModel m;
        const int row = m.createSerialSession(QStringLiteral("qtmux-test-kein-port"), 9600);
        VtScreen *screen = m.sessions().at(row)->screen();
        QByteArray in;
        for (int i = 0; i < letters; ++i) {
            if (styled) in += i % 2 ? "\x1b[38;2;200;30;30m" : "\x1b[38;2;30;200;30m";
            in += char('a' + i % 26);
        }
        screen->inputWrite(in + after);
        const auto plain = [](const QByteArray &ansi) {
            VtScreen s(24, 80);
            s.inputWrite(ansi);
            QByteArray out;
            const QByteArray all = s.serializeAnsi();
            for (qsizetype i = 0; i < all.size(); ++i) {
                if (all.at(i) == '\x1b') i = all.indexOf('m', i);
                else out += all.at(i);
            }
            return out;
        };
        const QByteArray whole = screen->serializeAnsi();
        QVERIFY2(whole.size() > 40000, qPrintable(QString::number(whole.size())));
        m.saveHistoryFor(row, 966);
        QByteArray saved = bytesOf(fileOf(966));
        QVERIFY2(saved.size() <= 20000 && saved.size() > 14000, qPrintable(QString::number(saved.size())));
        QVERIFY(historydump::takeHeader(saved) > 0);
        QVERIFY(plain(whole).endsWith(plain(saved)));
        QCOMPARE(saved.count("kurz"), after.count("kurz"));
        m.pruneHistoryExcept({});
    }

    /// Jedes Zeichen des Stroms mit dem, was dort gilt: Farbangabe und Linkangabe im Wortlaut.
    static QList<std::array<QByteArray, 3>> letters(const QByteArray &ansi)
    {
        QList<std::array<QByteArray, 3>> out;
        QByteArray style = "\x1b[0m", link = "\x1b]8;;\x1b\\";
        for (qsizetype i = 0; i < ansi.size();) {
            if (ansi.at(i) == '\x1b') {
                const bool isLink = ansi.at(i + 1) == ']';
                const qsizetype to = isLink ? ansi.indexOf("\x1b\\", i + 1) + 2 : ansi.indexOf('m', i) + 1;
                (isLink ? link : style) = ansi.mid(i, to - i);
                i = to;
                continue;
            }
            qsizetype n = 1;
            while (i + n < ansi.size() && (uchar(ansi.at(i + n)) & 0xc0) == 0x80) ++n;
            out << std::array<QByteArray, 3>{ansi.mid(i, n), style, link};
            i += n;
        }
        return out;
    }
    // Zufällige Verläufe mit festem Startwert, jede vierte Zeile überlang: Der Rest ist nie zu groß, nutzt mindestens die
    // Hälfte dessen, was die Regel lässt, und ist Zeichen für Zeichen das Ende des Ganzen, samt Farbe und Link.
    void anyHistoryKeepsItsEnd()
    {
        QRandomGenerator random(239);
        const auto below = [&random](int n) { return int(random.bounded(n)); };
        int shortened = 0;
        for (int round = 0; round < 400; ++round) {
            VtScreen screen(24, 80);
            const int rows = 1 + below(12);
            for (int l = 0; l < rows; ++l) {
                const int length = below(4) == 0 ? 2000 + below(6000) : below(200);
                const int changes = below(3) == 0 ? 0 : 1 + below(40);       // im Mittel nach so vielen Zeichen
                QByteArray in;
                for (int i = 0; i < length; ++i) {
                    if (changes && below(changes) == 0) {
                        switch (below(5)) {
                        case 0: in += "\x1b[0m"; break;
                        case 1: in += "\x1b[1m"; break;
                        case 2: in += "\x1b[38;2;" + QByteArray::number(below(256)) + ";30;30m"; break;
                        case 3: in += "\x1b]8;;https://example.org/" + QByteArray::number(below(50)) + "\x1b\\"; break;
                        default: in += "\x1b]8;;\x1b\\"; break;
                        }
                    }
                    const int kind = below(20);
                    in += kind == 0 ? QByteArray("ä") : kind == 1 ? QByteArray("漢") : kind < 5 ? QByteArray(" ") : QByteArray(1, char('a' + below(26)));
                }
                if (below(3) == 0) in += "\x1b[1;31mFEHLER\x1b[0m";
                screen.inputWrite(in + (l + 1 < rows || below(2) ? "\r\n" : ""));
            }
            const QByteArray whole = screen.serializeAnsi();
            const int most = 1000 + below(8000);
            const QByteArray rest = historydump::newestOf(whole, most);
            const QByteArray at = "Runde " + QByteArray::number(round) + ", Grenze " + QByteArray::number(most) + ", " + QByteArray::number(rest.size()) + " von " + QByteArray::number(whole.size());
            if (whole.size() <= most) { QCOMPARE(rest, whole); continue; }
            ++shortened;
            QVERIFY2(rest.size() <= most && rest.size() >= (most - most / 4) / 2, at.constData());
            const auto all = letters(whole), left = letters(rest);
            QVERIFY2(!left.isEmpty() && left.size() < all.size() && left == all.last(left.size()), at.constData());
            QVERIFY2(historydump::hasText(rest) || !historydump::hasText(whole.right(most / 4)), at.constData());
        }
        QVERIFY2(shortened > 150, qPrintable(QString::number(shortened)));
    }

    // Kopfzeile und Verlauf zusammen genau an der Grenze: nichts fällt weg, und der nächste Start liest es. Ein Byte weniger
    // Platz, und die älteste Zeile geht.
    void exactlyAtTheLimit()
    {
        const auto back = qScopeGuard([] { SessionModel::setHistoryLimitForTest(0); });
        QDir().mkpath(m_folder);
        SessionModel m;
        const int row = m.createSerialSession(QStringLiteral("qtmux-test-kein-port"), 9600);
        Session *s = m.sessions().at(row);
        for (int i = 0; i < 100; ++i) s->screen()->inputWrite("Zeile " + QByteArray::number(i) + "\r\n");
        const QByteArray whole = historydump::header(s->cols()) + s->screen()->serializeAnsi();
        SessionModel::setHistoryLimitForTest(whole.size());
        m.saveHistoryFor(row, 964);
        QCOMPARE(bytesOf(fileOf(964)), whole);
        SessionModel again;
        const int next = again.createSerialSession(QStringLiteral("qtmux-test-kein-port"), 9600);
        again.loadHistoryFor(next, 964);
        QCOMPARE(again.restoreReport(3, true).value("historyUnread").toInt(), 0);
        SessionModel::setHistoryLimitForTest(whole.size() - 1);
        m.saveHistoryFor(row, 964);
        const QByteArray less = bytesOf(fileOf(964));
        QVERIFY(less.size() < whole.size() && less.contains("Zeile 99\r\n") && !less.contains("Zeile 0\r\n"));
        m.pruneHistoryExcept({});
    }

    // Passt nur Leeres hinein, bleibt der alte Verlauf.
    void nothingLeftKeepsTheOld_data()
    {
        QTest::addColumn<bool>("links");
        QTest::newRow("Farben") << false;
        QTest::newRow("Links") << true;
    }
    void nothingLeftKeepsTheOld()
    {
        QFETCH(bool, links);
        const auto back = qScopeGuard([] { SessionModel::setHistoryLimitForTest(0); });
        QDir().mkpath(m_folder);
        SessionModel m;
        const int row = m.createSerialSession(QStringLiteral("qtmux-test-kein-port"), 9600);
        VtScreen *screen = m.sessions().at(row)->screen();
        screen->inputWrite("ALT\r\n");
        m.saveHistoryFor(row, 965);
        const QByteArray old = bytesOf(fileOf(965));
        QVERIFY(old.contains("ALT"));
        if (links) screen->inputWrite("\x1b[48;2;10;20;30m");            // sonst fielen Leerzeichen am Zeilenende weg
        for (int i = 0; i < 300; ++i)
            screen->inputWrite(links ? "\x1b]8;;https://example.org/" + QByteArray::number(i) + "\x1b\\ " : QByteArray(i % 2 ? "\x1b[48;2;10;20;30m " : "\x1b[48;2;30;20;10m "));
        SessionModel::setHistoryLimitForTest(600);
        QVERIFY(screen->serializeAnsi().size() > 2000);
        m.saveHistoryFor(row, 965);
        QCOMPARE(bytesOf(fileOf(965)), old);
        m.pruneHistoryExcept({});
    }

    void newestOfCutsWhereItMay()
    {
        const auto cut = [](const QByteArray &d, qsizetype most) { return historydump::newestOf(d, most); };
        QCOMPARE(cut("a\r\nb\r\n", 6), QByteArray("a\r\nb\r\n"));               // genau so viel: unverändert
        const QByteArray lines = QByteArray("\x1b[0;1m") + QByteArray("abcdefghi\r\n").repeated(100);
        const QByteArray left = cut(lines, 200);
        QVERIFY(left.size() <= 200 && left.startsWith("\x1b[0;1mabcdefghi\r\n") && left.endsWith("abcdefghi\r\n"));
        const QByteArray one = cut(QByteArray("ä").repeated(500), 201);           // eine Zeile ohne Ende: an ganzen Zeichen
        QVERIFY(!one.isEmpty() && one.size() <= 201 && one.startsWith("ä"));
        const QByteArray styled = cut(QByteArray("\x1b[0;1mxx\x1b[0;3myy").repeated(200) + "\r\n", 400);
        QVERIFY(!styled.isEmpty() && styled.size() <= 400 && styled.startsWith("\x1b[0;"));
        // Ohne Umbruch: genau dort, wo der Platz beginnt (ein Viertel bleibt frei für das, was davor stehen muss).
        const QByteArray colors = "\x1b[0;1m" + QByteArray(60, 'y') + "\x1b[0;3m" + QByteArray(60, 'z');
        QCOMPARE(cut(QByteArray(1000, 'x') + colors, 200), QByteArray(150 - colors.size(), 'x') + colors);
        const QByteArray linked = "\x1b]8;;a:1\x1b\\" + QByteArray(60, 'y') + "\x1b]8;;a:2\x1b\\" + QByteArray(60, 'z');
        QCOMPARE(cut(QByteArray(1000, 'x') + linked, 200), QByteArray(150 - linked.size(), 'x') + linked);
        const QByteArray edge = QByteArray(1000, 'x') + "\r\n" + QByteArray(148, 'y') + "\r\n";   // der Platz beginnt genau am Zeilenanfang
        QCOMPARE(cut(edge, 200), edge.right(150));
        const QByteArray inside = QByteArray(1000, 'x') + "\r\n" + QByteArray(147, 'y') + "\r\n";  // und hier zwischen den zwei Zeichen des Umbruchs
        QCOMPARE(cut(inside, 200), inside.right(149));
        const QByteArray target = "vorn\x1b]8;id=q1;https://example.org/" + QByteArray(300, 'z') + "\x1b\\hallo\r\n\x1b]8;;\x1b\\\x1b[0m";
        for (int most = 60; most < 300; ++most)                                   // mitten in einem langen Link: erst dahinter
            QVERIFY2(cut(target, most).startsWith("hallo\r\n"), cut(target, most).constData());
    }

#ifndef Q_OS_WIN
    // Der Platz reicht nicht: Der alte Verlauf bleibt, und kein Rest liegt herum. Nachgestellt mit einer Grenze für Dateien.
    void aFailedSaveKeepsTheOld()
    {
        QDir().mkpath(m_folder);
        put(fileOf(961), kOld);
        SessionModel m;
        const int row = m.createSerialSession(QStringLiteral("qtmux-test-kein-port"), 9600);
        for (int i = 0; i < 400; ++i) m.sessions().at(row)->screen()->inputWrite("NEUER TEXT " + QByteArray(60, 'x') + "\r\n");
        const auto before = std::signal(SIGXFSZ, SIG_IGN);
        rlimit was{};
        QCOMPARE(getrlimit(RLIMIT_FSIZE, &was), 0);
        rlimit tight = was;
        tight.rlim_cur = 4096;
        QCOMPARE(setrlimit(RLIMIT_FSIZE, &tight), 0);
        m.saveHistoryFor(row, 961);
        setrlimit(RLIMIT_FSIZE, &was);
        std::signal(SIGXFSZ, before);
        QCOMPARE(bytesOf(fileOf(961)), kOld);
        QCOMPARE(QDir(m_folder).entryList({QStringLiteral("961*")}, QDir::Files).size(), 1);
        m.saveHistoryFor(row, 961);                                       // Gegenprobe: mit Platz wird ersetzt
        QVERIFY(QFileInfo(fileOf(961)).size() > 4096 && !bytesOf(fileOf(961)).contains("ALTER"));
        m.pruneHistoryExcept({});
    }
#endif

    // Keine Datei ist kein Lesefehler: Es gibt nichts zu schützen und nichts zu melden.
    void noFileIsNoFault()
    {
        QDir().mkpath(m_folder);
        QFile::remove(fileOf(950));
        SessionModel m;
        const int row = m.createSerialSession(QStringLiteral("qtmux-test-kein-port"), 9600);
        m.loadHistoryFor(row, 950);
        QCOMPARE(m.restoreReport(3, true).value("historyUnread").toInt(), 0);
        put(fileOf(950), kOld);                // entstand erst danach
        m.pruneHistoryExcept({});
        QVERIFY(!QFile::exists(fileOf(950)));
    }
};

int main(int argc, char **argv)
{
    if (argc > 1 && qstrcmp(argv[1], "--test-shell") == 0) return testShell();
#ifdef Q_OS_WIN
    endChildrenWithThisProcess();
#endif
    QTEST_SET_MAIN_SOURCE_PATH
    qputenv("QTMUX_NO_GPU", "1");
    qputenv("QTMUX_REDUCE_MOTION", "1");
    QGuiApplication app(argc, argv);
    qtmux_test::applyWideFontIfAsked();
    TestHistoryKept t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_historykept.moc"
