// QTMUX-204: die Statusleiste (qml/bars/StatusBar.qml) allein, mit festen Eingängen. Dass Main.qml sie richtig
// verdrahtet, prüft test_overviewmain (barsAreWired).
#include "BarTestEnv.h"

class tst_statusbarqml : public QObject {
    Q_OBJECT
    BarTestEnv m_env;

private slots:
    void initTestCase() { QVERIFY(m_env.prepare({QStringLiteral("AppToolTip"), QStringLiteral("AppPopupBg")})); }
    void init() { QTest::failOnWarning(QRegularExpression(QStringLiteral("ReferenceError|TypeError|Unable to assign|Binding loop"))); }

    void showsWhatItIsGiven()
    {
        auto b = m_env.load("footer: StatusBar { id: bar }");
        QVERIFY(b.bar);
        const auto labels = [&] {
            QStringList out;
            for (QQuickItem *i : b.all())
                if (i->isVisible() && i->property("clickable").isValid()) out << i->property("label").toString();
            return out;
        };
        QCOMPARE(labels(), (QStringList{"keine Session", "0 Sessions", "UTF-8", "MCP aus", "Vault zu", "Broadcast", "Hell · "}));
        for (const auto &[k, v] : std::initializer_list<std::pair<const char *, QVariant>>{
                 {"activeSid", 3}, {"activeTitle", "<b>A</b>"}, {"activeDir", "~/x"}, {"gridText", "80×24"}, {"sessionCount", 5}, {"waitingCount", 2},
                 {"errorCount", 1}, {"stalledCount", 4}, {"notExactCount", 6}, {"mcpListening", true}, {"mcpPort", 7000}, {"vaultUnlocked", true}, {"schemeName", "S"}})
            QVERIFY2(b.bar->setProperty(k, v), k);
        QCOMPARE(labels(), (QStringList{"#3  <b>A</b>  ~/x", "5 Sessions · 2 wartet · 1 Fehler · 4 steht still", "6 nicht exakt", "80×24", "UTF-8",
                                        "MCP :7000", "Vault offen", "Broadcast", "Hell · S"}));
        b.bar->setProperty("mcpNetworkAccess", true);
        b.bar->setProperty("activeDir", QString());
        QCOMPARE(labels().first(), QStringLiteral("#3  <b>A</b>"));
        QVERIFY(labels().contains(QStringLiteral("MCP LAN :7000")));
        QCOMPARE(b.bar->height(), 26.0);
        b.bar->setProperty("visible", false);
        QCOMPARE(b.bar->height(), 0.0);
    }

    void everyClickSaysItsOwn()
    {
        auto b = m_env.load("footer: StatusBar { id: bar; notExactCount: 1; gridText: \"80×24\"; schemeName: \"S\" }");
        QVERIFY(b.bar);
        BarTestEnv::Told told(b.bar);
        QCOMPARE(told.count(), 9);   // ein neues Signal gehört unten in die Liste
        const struct { const char *label; QStringList left, right; } cases[] = {
            {"keine Session", {"session"}, {}}, {"0 Sessions", {}, {}}, {"1 nicht exakt", {"restoreReport"}, {}}, {"80×24", {}, {}}, {"UTF-8", {}, {}},
            {"MCP aus", {"mcpToggle"}, {"mcpSettings"}}, {"Vault zu", {"vault"}, {"vault"}}, {"Broadcast", {"broadcastToggle"}, {}},
            {"Hell", {"themeToggle"}, {"appearance"}}};
        for (const auto &c : cases) {
            QQuickItem *f = b.with("label", QString::fromUtf8(c.label));
            QVERIFY2(f, c.label);
            b.click(f);
            QCOMPARE(told.take(), c.left);
            b.click(f, Qt::RightButton);
            QCOMPARE(told.take(), c.right);
        }
        b.bar->setProperty("locked", true);   // Übersicht offen
        b.click(b.with("label", QStringLiteral("Broadcast")));
        QCOMPARE(told.take(), QStringList{});
    }

    void englishTexts()
    {
        QCOMPARE(BarTestEnv::english("StatusBar", "keine Session"), QStringLiteral("no session"));
        QCOMPARE(BarTestEnv::english("StatusBar", "Vault zu"), QStringLiteral("Vault locked"));
    }
};

QTEST_MAIN(tst_statusbarqml)
#include "tst_statusbarqml.moc"
