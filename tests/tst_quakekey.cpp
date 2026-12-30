// QTMUX-252: Welche Taste holt mit Control das Fenster, und zieht sie nach, wenn Belegung oder Tastatur wechseln?
// Die Zeichen je Tastencode sind mit UCKeyTranslate auf macOS 27 gelesen (Codes 0x0A, 0x32, 0x21, 0x2A).
#include "SilentHotkey.h"

#include <QSignalSpy>
#include <QtTest>

using namespace qtmux;

class TestQuakeKey : public QObject {
    Q_OBJECT
    static QuakeKeyboard board(bool iso, const char *section, const char *grave, const char *k21 = "[", const char *k2a = "\\")
    {
        return {iso, {{0x0A, QString::fromUtf8(section)}, {0x32, QString::fromUtf8(grave)}, {0x21, QString::fromUtf8(k21)}, {0x2A, QString::fromUtf8(k2a)}}};
    }

private slots:
    void theKey_data()
    {
        QTest::addColumn<QuakeKeyboard>("kb");
        QTest::addColumn<int>("code");
        QTest::addColumn<QString>("name");
        const auto row = [](const char *n, const QuakeKeyboard &kb, int code, const char *name) { QTest::newRow(n) << kb << code << QString::fromUtf8(name); };
        row("deutsch, ISO", board(true, "^", "<", "ü", "#"), 0x0A, "^");
        row("US, ANSI", board(false, "§", "`"), 0x32, "`");
        row("US, ISO", board(true, "§", "`"), 0x32, "`");
        // Die Taste 0x0A gibt es auf einer ANSI-Tastatur nicht: „^“ stünde auf einer Taste, die niemand drücken kann.
        row("deutsch, ANSI", board(false, "^", "<", "ü", "#"), 0x32, "<");
        row("französisch, ISO", board(true, "@", "<", "^", "`"), 0x2A, "`");
        row("spanisch, ISO", board(true, "º", "<", "`", "ç"), 0x21, "`");
        // Weder „^“ noch „`“ auf einer eigenen Taste: die Taste links neben der 1, mit ihrem wirklichen Zeichen.
        row("schwedisch, ISO", board(true, "§", "<", "å", "'"), 0x0A, "§");
        row("russisch, ISO", board(true, ">", "]", "х", "ё"), 0x0A, ">");
        row("russisch, ANSI", board(false, ">", "]", "х", "ё"), 0x32, "]");
        row("System nennt nichts, ISO", {true, {}}, 0x0A, "");
        row("System nennt nichts, ANSI", {false, {}}, 0x32, "");
    }
    void theKey()
    {
        QFETCH(QuakeKeyboard, kb);
        const QuakeKey k = quakeKeyFor(kb);
        QTEST(k.code, "code");
        QTEST(k.name, "name");
    }

    void theLayoutChangesWhileItRuns()
    {
        SilentHotkey h;
        QSignalSpy named(&h, &GlobalHotkey::keyChanged);
        QCOMPARE(h.keyName(), QStringLiteral("^"));
        QVERIFY(h.registered.isEmpty());   // Nennen meldet nichts an
        QVERIFY(h.setEnabled(true));
        QCOMPARE(h.registered, QList<int>{0x0A});
        h.board = board(true, "§", "`");
        h.refresh();
        QCOMPARE(h.registered, QList<int>{0x32});
        QCOMPARE(h.keyName(), QStringLiteral("`"));
        QCOMPARE(named.size(), 1);
        const int before = h.attempts;
        h.refresh();   // nichts geändert: nicht ab- und wieder anmelden
        QCOMPARE(h.attempts, before);
        QCOMPARE(named.size(), 1);
        QVERIFY(h.setEnabled(false));
        QVERIFY(h.registered.isEmpty());
        h.board = board(true, "^", "<");
        h.refresh();   // ausgeschaltet: nur der Name zieht nach
        QVERIFY(h.registered.isEmpty());
        QCOMPARE(h.keyName(), QStringLiteral("^"));
    }

    void aRefusalIsToldAndTriedAgain()
    {
        SilentHotkey h;
        QSignalSpy told(&h, &GlobalHotkey::failedChanged);
        h.accepts = false;
        QVERIFY(!h.setEnabled(true));
        QVERIFY(h.failed() && !h.isEnabled());
        QCOMPARE(told.size(), 1);
        h.refresh();
        QVERIFY(h.failed());
        QCOMPARE(told.size(), 1);
        h.accepts = true;
        h.refresh();
        QVERIFY(!h.failed() && h.isEnabled());
        QCOMPARE(h.registered, QList<int>{0x0A});
        // Ausschalten nach einem Fehlschlag nimmt auch die Meldung mit.
        SilentHotkey g;
        g.accepts = false;
        g.setEnabled(true);
        QVERIFY(g.setEnabled(false));
        QVERIFY(!g.failed());
    }
};

QTEST_GUILESS_MAIN(TestQuakeKey)
#include "tst_quakekey.moc"
