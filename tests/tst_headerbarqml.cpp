// QTMUX-204: die Kopfleiste (qml/bars/HeaderBar.qml) allein, mit festen Eingängen. Dass Main.qml sie richtig
// verdrahtet, prüft test_overviewmain (barsAreWired).
#include "BarTestEnv.h"

class tst_headerbarqml : public QObject {
    Q_OBJECT
    BarTestEnv m_env;

private slots:
    void initTestCase() { QVERIFY(m_env.prepare({QStringLiteral("IconToolButton"), QStringLiteral("AppPopupBg")})); }
    void init() { QTest::failOnWarning(QRegularExpression(QStringLiteral("ReferenceError|TypeError|Unable to assign|Binding loop"))); }

    void everyClickSaysItsOwn()
    {
        auto b = m_env.load("header: HeaderBar { id: bar; hasSession: true; newTypeLabel: \"Shell\" }");
        QVERIFY(b.bar);
        BarTestEnv::Told told(b.bar);
        QCOMPARE(told.count(), 14);   // ein neues Signal gehört unten in die Liste
        const struct { const char *tip; const char *says; bool locked; } cases[] = {
            {"Neue Session: Shell", "newSession", false}, {"Session-Typ wählen", "typeMenu", false}, {"Neue SSH-Verbindung", "ssh", false},
            {"Neue serielle Verbindung", "serial", false}, {"Verbindungen verwalten", "connections", false}, {"Secrets-Vault", "vault", false},
            {"Session schließen", "close", true}, {"Nebeneinander teilen", "split 1", true}, {"Untereinander teilen", "split 2", true},
            {"Eingabe an alle Sessions", "broadcastToggle", true}, {"Dunkles Design", "themeToggle", false}, {"MCP-Server: aus", "mcpToggle", false},
            {"Einstellungen", "settings", false}, {"Über QTmux", "about", false}};
        for (const bool open : {false, true}) {   // bei offener Übersicht ist gesperrt, was auf ein Terminal wirkt
            b.bar->setProperty("overviewOpen", open);
            for (const auto &c : cases) {
                QQuickItem *btn = b.with("tip", QString::fromUtf8(c.tip));
                QVERIFY2(btn, c.tip);
                b.click(btn);
                QCOMPARE(told.take(), open && c.locked ? QStringList{} : QStringList{QString::fromLatin1(c.says)});
            }
        }
        b.bar->setProperty("overviewOpen", false);
        b.bar->setProperty("hasSession", false);
        QVERIFY(!b.with("tip", QStringLiteral("Session schließen"))->isEnabled());
    }

    // Die Befehle kommen von außen, frisch bei jedem Öffnen; Enter gibt erst die Tastatur zurück, dann läuft der Befehl.
    void theSearchRunsWhatItIsGiven()
    {
        auto b = m_env.load("property int asked: 0; property var ran: []; Item { id: pane }\n"
                            "header: HeaderBar { id: bar; commandSource: function() { ++win.asked; return [\n"
                            "    { title: \"Alpha\", sub: \"\", icon: \"plus\", run: function() { win.ran = win.ran.concat([\"a\"]) } },\n"
                            "    { title: \"Beta\", sub: \"B\", icon: \"gear\", keywords: \"zwei\", forOverview: true, run: function() { win.ran = win.ran.concat([\"b\"]) } }] }\n"
                            "  onLeaveRequested: { win.ran = win.ran.concat([\"weg\"]); pane.forceActiveFocus() } }");
        QVERIFY(b.bar);
        b.win->requestActivate();
        if (!QTest::qWaitForWindowActive(b.win)) QSKIP("Das Fenster ist hier nicht aktiv; ohne das öffnet das Feld nicht.");
        QVERIFY(!b.bar->property("paletteOpen").toBool());
        QVERIFY(QMetaObject::invokeMethod(b.bar, "openPalette"));
        QTRY_VERIFY(b.bar->property("paletteOpen").toBool());
        const int asked = b.root->property("asked").toInt();
        QVERIFY(asked >= 1);
        QVERIFY(b.bar->property("searchField").value<QQuickItem *>()->isAncestorOf(b.win->activeFocusItem()));
        for (const char c : {'z', 'w'}) QTest::keyClick(b.win, c);
        QTest::keyClick(b.win, Qt::Key_Return);
        QTRY_COMPARE(b.root->property("ran").toList(), (QVariantList{"weg", "b"}));
        QVERIFY(!b.bar->property("paletteOpen").toBool());
        QVERIFY(QMetaObject::invokeMethod(b.bar, "openPalette"));
        QTRY_VERIFY(b.bar->property("paletteOpen").toBool());
        QVERIFY(b.root->property("asked").toInt() > asked);
        // Geht die Übersicht auf, während die Liste steht, wird neu gefragt.
        const int before = b.root->property("asked").toInt();
        b.bar->setProperty("overviewOpen", true);
        QCOMPARE(b.root->property("asked").toInt(), before + 1);
        QTest::keyClick(b.win, Qt::Key_Escape);
        QTRY_VERIFY(!b.bar->property("paletteOpen").toBool());
        QCOMPARE(b.root->property("ran").toList(), (QVariantList{"weg", "b", "weg"}));
    }

    void englishTexts()
    {
        QCOMPARE(BarTestEnv::english("HeaderBar", "Befehl suchen …"), QStringLiteral("Search command …"));
        QCOMPARE(BarTestEnv::english("HeaderBar", "Über QTmux"), QStringLiteral("About QTmux"));
    }
};

QTEST_MAIN(tst_headerbarqml)
#include "tst_headerbarqml.moc"
