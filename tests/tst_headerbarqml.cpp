// QTMUX-204: die Kopfleiste (qml/bars/HeaderBar.qml) allein, mit festen Eingängen. Dass Main.qml sie richtig
// verdrahtet, prüft test_overviewmain (barsAreWired).
#include "BarTestEnv.h"
#include "BarWarnings.h"
#include "ButtonArea.h"
#include "UiTestEnv.h"

#include <QAccessible>

namespace {
// Feste Textbreiten aus dem Entwurf: So hängt keine Stufe an einer Schrift.
const QByteArray kFixed = "textWidth: function(t, form) { return form === \"lan\" ? 24 : t.length > 10 ? 134 : 42 }; ";
const QByteArray kBusy = "vaultUnlocked: true; broadcastOn: true; mcpListening: true; mcpNetworkAccess: true; mcpAddress: \"192.0.2.7\"; mcpPort: 7345; ";
// Ein Feld mit Tastatur steht für das Terminal; `ran` sammelt, was geschah.
QByteArray header(const QByteArray &props)
{
    return "property var ran: []\nfunction did(w) { ran = ran.concat([w]) }\n"
           "TextInput { id: pane; objectName: \"terminal\"; focus: true; y: 300; width: 50; height: 20 }\n"
           "TextInput { id: dialog; objectName: \"dialog\"; y: 330; width: 50; height: 20 }\n"
           "header: HeaderBar { id: bar; hasSession: true; newTypeLabel: \"Shell\"; searchShortcutText: \"⌘K\"; shortcutOf: function(a) { return \"⇧⌘S\" }\n"
           // Wie in Main.qml: Das Terminal bekommt die Tastatur einen Durchlauf später. „Über QTmux“ steht für einen Dialog.
           "  onLeaveRequested: Qt.callLater(pane.forceActiveFocus)\n  onAboutRequested: dialog.forceActiveFocus()\n"
           "  commandSource: function() { return [{ title: \"Alpha\", sub: \"\", icon: \"plus\", run: function() { win.did(\"a\") } },\n"
           "      { title: \"Beta\", sub: \"\", icon: \"gear\", run: function() { win.did(\"b\") } }] }\n  " + props + " }";
}
QVariantMap news(const char *kind, const QString &text, bool closable)
{
    return {{"visible", true}, {"kind", QString::fromLatin1(kind)}, {"text", text}, {"dismissable", closable}, {"dismissLabel", "Hinweis schließen"},
            {"iconName", "arrow-circle-up"}, {"iconRole", "accent"}, {"surfaceRole", "accentTint"}};
}
}

class tst_headerbarqml : public QObject {
    Q_OBJECT
    BarTestEnv m_env;

    static QQuickItem *named(const BarTestEnv::Bar &b, const QString &name)
    {
        for (QQuickItem *i : b.all()) if (i->objectName() == name) return i;
        return nullptr;
    }
    static QObject *menuOf(const BarTestEnv::Bar &b) { return b.bar->property("menu").value<QObject *>(); }
    static QVariantMap plan(const BarTestEnv::Bar &b) { return b.bar->property("plan").toMap(); }
    static void hint(const BarTestEnv::Bar &b, const QVariantMap &h, int permille = 0)
    {
        b.updates->setProperty("flow", QVariantMap{{"hint", h}, {"view", QVariantMap{{"progressPermille", permille}}}});
    }
    static bool open(const BarTestEnv::Bar &b) { return QTest::qWaitFor([&] { return menuOf(b)->property("opened").toBool(); }); }
    static bool shut(const BarTestEnv::Bar &b) { return QTest::qWaitFor([&] { return !menuOf(b)->property("visible").toBool(); }); }
    static QList<QQuickItem *> menuItems(const BarTestEnv::Bar &b)
    {
        QList<QQuickItem *> out;
        for (int i = 0; i < menuOf(b)->property("count").toInt(); ++i) {
            QQuickItem *r = nullptr;
            QMetaObject::invokeMethod(menuOf(b), "itemAt", Q_RETURN_ARG(QQuickItem *, r), Q_ARG(int, i));
            if (r && r->isVisible()) out << r;
        }
        return out;
    }
    // Zeilen des offenen Menüs, Trennlinien als „-“.
    static QString rows(const BarTestEnv::Bar &b)
    {
        QStringList out;
        for (QQuickItem *r : menuItems(b)) out << (r->property("key").isValid() ? r->property("key").toString() : QStringLiteral("-"));
        return out.join(u' ');
    }
    static QQuickItem *row(const BarTestEnv::Bar &b, const QString &key)
    {
        for (QQuickItem *r : menuItems(b)) if (r->property("key").toString() == key) return r;
        return nullptr;
    }
    static QString focusName(const BarTestEnv::Bar &b)
    {
        return b.win->activeFocusItem() ? b.win->activeFocusItem()->objectName() : QString();
    }
    // So breit, dass alles ausgeschrieben Platz hat. `kFixed` nennt der Leiste feste Textbreiten; ist der Hinweis mit der
    // Schrift dieses Rechners breiter als geplant, kommt der Unterschied dazu.
    static qreal roomFor(const BarTestEnv::Bar &b)
    {
        const qreal real = b.bar->findChild<QQuickItem *>(QStringLiteral("updateHint"))->width();
        return 1400 + qMax(0.0, real - plan(b).value("hintWidth").toReal());
    }
    static bool active(const BarTestEnv::Bar &b) { b.win->requestActivate(); return QTest::qWaitForWindowActive(b.win); }

private slots:
    void initTestCase()
    {
        QVERIFY(m_env.prepare({QStringLiteral("IconToolButton"), QStringLiteral("AppPopupBg"), QStringLiteral("ThemedMenu"),
                               QStringLiteral("DialogFocusGuard"), QStringLiteral("UpdateHint")}));
    }

    // Jede Stufe einmal: Was der Plan ins Menü schickt, steht dort und nur dort, in fester Reihenfolge, ohne lose Linien.
    void everyStepShowsItsButtons_data()
    {
        QTest::addColumn<bool>("busy");
        QTest::addColumn<QStringList>("expected");
        // Zeilen im Menü | Suche | Hinweis | Punkt
        QTest::newRow("voll, mit Hinweis") << true << QStringList{
            "|Feld|full|none", "design about|Feld|full|none", "ssh serial connections - design about|Feld|full|none",
            "ssh serial connections - design about|Knopf|full|none", "ssh serial connections - splitH splitV - design about|Knopf|full|none",
            "ssh serial connections - splitH splitV - design about|Knopf|short|none",
            "ssh serial connections - splitH splitV - overview design about|Knopf|short|none", "ssh serial connections - splitH splitV - overview design about|Knopf|icon|none",
            "ssh serial connections - closeSession - splitH splitV - overview design about|Knopf|icon|none",
            "ssh serial connections vault - closeSession - splitH splitV - broadcast mcp - overview design about|Knopf|icon|warn"};
        QTest::newRow("ruhig, ohne Hinweis") << false << QStringList{
            "|Feld|none|none", "design about|Feld|none|none", "ssh serial connections - design about|Feld|none|none",
            "ssh serial connections - design about|Knopf|none|none", "ssh serial connections - splitH splitV - design about|Knopf|none|none",
            "ssh serial connections vault - splitH splitV - broadcast mcp - overview design about|Knopf|none|none",
            "ssh serial connections vault - closeSession - splitH splitV - broadcast mcp - overview design about|Knopf|none|none"};
    }
    void everyStepShowsItsButtons()
    {
        QFETCH(bool, busy);
        QFETCH(QStringList, expected);
        auto b = m_env.load(header(kFixed + (busy ? kBusy : QByteArray("mcpListening: true;"))));
        QVERIFY(b.bar);
        if (busy) hint(b, news("Available", QStringLiteral("Update 1.12.1 verfügbar"), true));
        const QStringList keys{"ssh", "serial", "connections", "vault", "closeSession", "splitH", "splitV", "broadcast", "overview", "design", "mcp", "about"};
        QStringList seen;
        int last = -1;
        for (int w = 1400; w >= 190; w -= 4) {
            b.bar->setWidth(w);
            if (b.bar->property("step").toInt() == last) continue;
            last = b.bar->property("step").toInt();
            const QVariantMap p = plan(b), in = p.value("shows").toMap();
            QString now;
            for (const QString &k : keys)
                QCOMPARE(named(b, QStringLiteral("tb") + k.at(0).toUpper() + k.mid(1))->isVisible(), in.value(k).toBool());
            QCOMPARE(named(b, QStringLiteral("tbMore"))->isVisible(), p.value("more").toBool());
            if (p.value("more").toBool()) {
                QVERIFY(QMetaObject::invokeMethod(menuOf(b), "toggle", Q_ARG(QVariant, false)));
                QVERIFY(open(b));
                now = rows(b);
                QVERIFY(QMetaObject::invokeMethod(menuOf(b), "close"));
                QVERIFY(shut(b));
            }
            const bool button = named(b, QStringLiteral("tbSearch"))->isVisible();
            QCOMPARE(b.bar->property("searchField").value<QQuickItem *>()->isVisible(), !button);
            const QQuickItem *dot = named(b, QStringLiteral("moreDot"));
            if (dot->isVisible())   // Farben der Attrappe, siehe BarTestEnv::prepare
                QCOMPARE(dot->property("color").value<QColor>().name(), QString(u'#' + QString::fromLatin1(p.value("dot").toByteArray().toHex().left(6))));
            now += QStringLiteral("|%1|%2|%3").arg(QLatin1String(button ? "Knopf" : "Feld"), p.value("hint").toString(),
                                                   dot->isVisible() ? p.value("dot").toString() : QStringLiteral("none"));
            // Eine Linie steht nur vor einer Gruppe, die da ist.
            int lines = 0;
            for (QQuickItem *i : b.all()) lines += i->inherits("QQuickToolSeparator") && i->isVisible();
            QCOMPARE(lines, int(in.value("connections").toBool() || in.value("vault").toBool()) + in.value("closeSession").toInt()
                                + in.value("splitH").toInt() + in.value("broadcast").toInt());
            if (seen.isEmpty() || seen.last() != now) seen << now;
        }
        QCOMPARE(seen, expected);
        const QString name = named(b, QStringLiteral("tbMore"))->property("fullName").toString();
        QCOMPARE(name, busy ? QStringLiteral("Weitere Knöpfe, darin aktiv: Secrets-Vault, Eingabe an alle Sessions, MCP-Server") : QStringLiteral("Weitere Knöpfe"));
        // Zurück erst mit Spielraum, am Ende wieder alles.
        b.bar->setWidth(1400);
        QCOMPARE(b.bar->property("step").toInt(), 0);
    }

    // Mit den echten Schriften: Nichts überlappt und nichts ragt hinaus, der Hinweis ist so breit wie geplant.
    void nothingLeavesTheBar_data()
    {
        QTest::addColumn<int>("width");
        QTest::addColumn<bool>("english");
        for (const int w : {240, 400, 520, 640, 720, 1100, 1400})
            for (const bool en : {false, true}) QTest::addRow("%d %s", w, en ? "en" : "de") << w << en;
    }
    void nothingLeavesTheBar()
    {
        QFETCH(int, width);
        QFETCH(bool, english);
        QTranslator en;
        if (english) QVERIFY(en.load(QStringLiteral(QTMUX_EN_QM)) && QCoreApplication::installTranslator(&en));
        const auto back = qScopeGuard([&] { QCoreApplication::removeTranslator(&en); });
        auto b = m_env.load(header(kBusy + "statusBarShown: false"), width);
        QVERIFY(b.bar);
        const QString text = english ? QStringLiteral("Update 1.12.1 available") : QStringLiteral("Update 1.12.1 verfügbar");
        for (const bool update : {false, true}) {
            hint(b, update ? news("Available", text, true) : QVariantMap{});
            b.win->grabWindow();
            QList<QRectF> boxes;
            QStringList names;
            for (QQuickItem *i : b.all()) {
                const bool field = i == b.bar->property("searchField").value<QQuickItem *>();
                const bool news = i->property("shortText").isValid();
                if (!i->isVisible() || !(field || news || i->objectName().startsWith(QLatin1String("tb")))) continue;
                boxes << i->mapRectToItem(b.bar, QRectF(0, 0, i->width(), i->height()));
                names << (field ? QStringLiteral("Feld") : news ? QStringLiteral("Hinweis") : i->objectName());
                if (news) QVERIFY2(qAbs(i->width() - plan(b).value("hintWidth").toReal()) <= 2,
                                   qPrintable(QStringLiteral("Hinweis %1, geplant %2").arg(i->width()).arg(plan(b).value("hintWidth").toReal())));
            }
            QVERIFY2(boxes.size() >= 4, qPrintable(names.join(u' ')));
            for (int i = 0; i < boxes.size(); ++i) {
                QVERIFY2(boxes.at(i).left() >= 7.5 && boxes.at(i).right() <= width - 7.5, qPrintable(names.at(i)));
                for (int k = 0; k < i; ++k)
                    QVERIFY2(!boxes.at(i).adjusted(0.5, 0, -0.5, 0).intersects(boxes.at(k)), qPrintable(names.at(i) + u' ' + names.at(k)));
            }
            QCOMPARE(buttonWithoutArea(b.bar), QString());
            // „LAN“ hat in seinem Knopf Platz.
            if (QQuickItem *mcp = named(b, QStringLiteral("tbMcp")); mcp->isVisible()) {
                auto *content = mcp->property("contentItem").value<QQuickItem *>();
                QVERIFY2(content->implicitWidth() + 4 <= mcp->width(), qPrintable(QStringLiteral("%1 in %2").arg(content->implicitWidth()).arg(mcp->width())));
            }
            if (!plan(b).value("more").toBool() || width < 400) continue;   // schmaler als das Menü
            QVERIFY(QMetaObject::invokeMethod(menuOf(b), "toggle", Q_ARG(QVariant, false)));
            QVERIFY(open(b));
            auto *content = menuOf(b)->property("contentItem").value<QQuickItem *>();
            const QRectF at = content->mapRectToScene(QRectF(0, 0, content->width(), content->height()));
            QVERIFY2(at.left() >= 0 && at.right() <= width && at.top() >= 40, qPrintable(QStringLiteral("%1–%2").arg(at.left()).arg(at.right())));
            for (QQuickItem *r : menuItems(b)) {
                if (!r->property("key").isValid()) continue;
                QCOMPARE(r->height(), 34.0);
                qreal right = -1;   // Name, Zustand, Kürzel: keins auf dem anderen
                for (QQuickItem *t : r->property("contentItem").value<QQuickItem *>()->childItems()) {
                    if (!t->inherits("QQuickText") || t->width() <= 0) continue;
                    QVERIFY2(t->x() > right, qPrintable(r->objectName()));
                    right = t->x() + t->width();
                }
                QVERIFY2(right <= r->property("contentItem").value<QQuickItem *>()->width() + 0.5, qPrintable(r->objectName()));
            }
            QVERIFY(QMetaObject::invokeMethod(menuOf(b), "close"));
            QVERIFY(shut(b));
        }
    }

    // Das Menü: Klick auf den Knopf, Klick auf die Zeile; jede tut dasselbe wie ihr Knopf. Danach die Tastatur ins Terminal.
    void theMenuActsLikeTheButtons()
    {
        auto b = m_env.load(header(kFixed + "mcpListening: true"));
        QVERIFY(b.bar && active(b));
        b.bar->setWidth(200);              // nur die Leiste schmal: Das Menü braucht seinen Platz im Fenster
        QQuickItem *more = named(b, QStringLiteral("tbMore"));
        QVERIFY(more->isVisible());
        BarTestEnv::Told told(b.bar);
        const QList<QPair<QString, QString>> cases{{"ssh", "ssh"}, {"serial", "serial"}, {"connections", "connections"}, {"vault", "vault"},
            {"closeSession", "close"}, {"splitH", "split 1"}, {"splitV", "split 2"}, {"broadcast", "broadcastToggle"}, {"mcp", "mcpToggle"},
            {"overview", "overviewToggle"}, {"design", "themeToggle"}, {"about", "about"}};
        for (const auto &[key, says] : cases) {
            b.click(more);
            QVERIFY(open(b));
            b.click(more);                       // noch einmal: zu
            QVERIFY(shut(b));
            b.click(more);
            QVERIFY(open(b));
            told.take();
            QQuickItem *r = row(b, key);
            QVERIFY2(r, qPrintable(key));
            b.win->grabWindow();                 // Menü und Zeilen stehen erst mit dem nächsten Bild an ihrem Platz
            b.click(r);
            QVERIFY(shut(b));
            QStringList got;
            QTRY_VERIFY2((got += told.take()).size() >= 2, qPrintable(key + u'|' + got.join(u' ')));
            QCOMPARE(got, (QStringList{"leave", says}));      // erst die Tastatur zurück, dann handeln
            for (int i = 0; i < 5; ++i) QCoreApplication::processEvents();
            QCOMPARE(focusName(b), key == u"about" ? QStringLiteral("dialog") : QStringLiteral("terminal"));
        }
        // Was auf ein verdecktes Terminal wirkte, ist bei offener Übersicht auch hier gesperrt.
        b.bar->setProperty("overviewOpen", true);
        b.click(more);
        QVERIFY(open(b));
        QStringList off;
        for (QQuickItem *r : menuItems(b)) if (!r->isEnabled() && r->property("key").isValid()) off << r->property("key").toString();
        QCOMPARE(off, (QStringList{"closeSession", "splitH", "splitV", "broadcast"}));
        // Wird das Fenster breit, geht das Menü zu.
        b.bar->setWidth(1400);
        QVERIFY(shut(b));
    }

    // Mit der Tastatur: Pfeile gehen nur über Zeilen, die da sind; danach steht der Fokus auf dem Mehr-Knopf.
    void theMenuByKeyboard()
    {
        auto b = m_env.load(header(kFixed + "mcpListening: true"), 420);
        QVERIFY(b.bar);
        if (!active(b)) QSKIP("Das Fenster ist hier nicht aktiv.");
        QQuickItem *more = named(b, QStringLiteral("tbMore"));
        for (const Qt::Key key : {Qt::Key_Return, Qt::Key_Space}) {
            more->forceActiveFocus(Qt::TabFocusReason);
            QTest::keyClick(b.win, key);
            QVERIFY(open(b));
            QStringList way;
            const auto at = [&] { QQuickItem *r = nullptr; QMetaObject::invokeMethod(menuOf(b), "itemAt", Q_RETURN_ARG(QQuickItem *, r), Q_ARG(int, menuOf(b)->property("currentIndex").toInt()));
                                  return r ? r->property("key").toString() : QString(); };
            QTRY_VERIFY(!at().isEmpty());
            way << at();
            for (int i = 0; i < 20; ++i) { QTest::keyClick(b.win, Qt::Key_Down); if (way.last() != at()) way << at(); }
            QCOMPARE(way.join(u' '), rows(b).remove(QStringLiteral("- ")));
            QTest::keyClick(b.win, Qt::Key_Escape);
            QVERIFY(shut(b));
            QTRY_COMPARE(focusName(b), QStringLiteral("tbMore"));
        }
        BarTestEnv::Told told(b.bar);
        QTest::keyClick(b.win, Qt::Key_Return);
        QVERIFY(open(b));
        QTest::keyClick(b.win, Qt::Key_Return);
        QVERIFY(shut(b));
        QStringList got;
        QTRY_VERIFY(!(got += told.take()).isEmpty());
        QCOMPARE(got, QStringList{"ssh"});
        QCOMPARE(focusName(b), QStringLiteral("tbMore"));
    }

    // Die Leiste mit der Tastatur: betreten, wandern, auslösen, verlassen, und was mit dem Fokus beim Weichen geschieht.
    void theBarByKeyboard()
    {
        auto b = m_env.load(header(kFixed), 1400);
        QVERIFY(b.bar);
        if (!active(b)) QSKIP("Das Fenster ist hier nicht aktiv.");
        hint(b, news("Available", QStringLiteral("Update 1.12.1 verfügbar"), true));
        b.win->grabWindow();
        const qreal room = roomFor(b);
        b.bar->setWidth(room);
        QTRY_VERIFY(b.bar->property("step").toInt() == 0 && !b.bar->property("searchAsButton").toBool());
        BarTestEnv::Told told(b.bar);
        const auto key = [&](Qt::Key k, Qt::KeyboardModifiers m = {}) { QTest::keyClick(b.win, k, m); return focusName(b); };
        const auto enter = [&] { QVariant ok; QMetaObject::invokeMethod(b.bar, "enterStation", Q_RETURN_ARG(QVariant, ok)); return ok.toBool(); };
        const auto ringed = [&] {
            QStringList out;
            for (QQuickItem *i : b.all()) if (i->objectName() == QLatin1String("focusRing") && i->isVisible()) out << i->parentItem()->objectName();
            return out;
        };
        QVERIFY(enter());
        const struct { const char *name; QStringList says; } stops[] = {
            {"tbNew", {"newSession"}}, {"tbType", {"typeMenu"}}, {"tbSsh", {"ssh"}}, {"tbSerial", {"serial"}}, {"tbConnections", {"connections"}},
            {"tbVault", {"vault"}}, {"tbCloseSession", {"close"}}, {"tbSplitH", {"split 1"}}, {"tbSplitV", {"split 2"}},
            {"tbBroadcast", {"broadcastToggle"}}, {"tbOverview", {"overviewToggle"}}, {"tbDesign", {"themeToggle"}}, {"tbMcp", {"mcpToggle"}}, {"tbSettings", {"settings"}}};
        for (const auto &s : stops) {
            const QString name = QString::fromLatin1(s.name);
            QCOMPARE(focusName(b), name);
            QCOMPARE(ringed(), QStringList{name});
            for (const Qt::Key k : {Qt::Key_Return, Qt::Key_Enter, Qt::Key_Space}) {
                QCOMPARE(key(k), name);
                QCOMPARE(told.take(), s.says);
            }
            QCOMPARE(key(Qt::Key_Menu), name);                 // oben hat nichts einen Rechtsklick
            QCOMPARE(told.take(), QStringList{});
            key(Qt::Key_Right);
        }
        QCOMPARE(focusName(b), QStringLiteral("tbAbout"));
        QCOMPARE(key(Qt::Key_Right), QStringLiteral("updateHint"));
        key(Qt::Key_Return);
        QCOMPARE(b.updates->property("told").toString(), QStringLiteral("auf "));
        QCOMPARE(key(Qt::Key_Right), QStringLiteral("hintDismiss"));
        key(Qt::Key_Space);
        QCOMPARE(b.updates->property("told").toString(), QStringLiteral("auf weg "));
        QCOMPARE(key(Qt::Key_Home), QStringLiteral("tbNew"));
        QCOMPARE(key(Qt::Key_End), QStringLiteral("updateHint"));
        // Geht der Hinweis, während der Fokus darauf liegt: ohne Mehr-Knopf ins Terminal.
        told.take();
        hint(b, {});
        QTRY_COMPARE(focusName(b), QStringLiteral("terminal"));
        QCOMPARE(told.take(), QStringList{"leave"});
        QVERIFY(enter());
        QCOMPARE(key(Qt::Key_End), QStringLiteral("tbAbout"));
        key(Qt::Key_Tab);
        key(Qt::Key_Backtab, Qt::ShiftModifier);
        QCOMPARE(told.take(), (QStringList{"station vor", "station zurück"}));
        key(Qt::Key_Escape);
        QTRY_COMPARE(focusName(b), QStringLiteral("terminal"));
        // Weicht der Knopf mit dem Fokus ins Menü, geht es am Mehr-Knopf weiter; verschwindet auch der, im Terminal.
        QVERIFY(enter());
        key(Qt::Key_Right);
        QCOMPARE(key(Qt::Key_Right), QStringLiteral("tbSsh"));
        b.bar->setWidth(300);
        QTRY_COMPARE(focusName(b), QStringLiteral("tbMore"));
        QCOMPARE(key(Qt::Key_Right), QStringLiteral("tbMore"));
        // Der Suchknopf ist ein Halt; Enter öffnet das Feld, und das Loslassen führt darin nichts aus.
        while (focusName(b) != QLatin1String("tbSearch") && focusName(b) != QLatin1String("tbNew")) key(Qt::Key_Left);
        for (const Qt::Key k : {Qt::Key_Return, Qt::Key_Space}) {
            QCOMPARE(focusName(b), QStringLiteral("tbSearch"));
            QCOMPARE(key(k), QStringLiteral("cmdInput"));
            for (int i = 0; i < 5; ++i) QCoreApplication::processEvents();
            QCOMPARE(b.root->property("ran").toList().size(), 0);
            QCOMPARE(b.win->activeFocusItem()->property("text").toString(), QString());
            key(Qt::Key_Escape);
            QTRY_COMPARE(focusName(b), QStringLiteral("terminal"));
            QVERIFY(enter());
            while (focusName(b) != QLatin1String("tbSearch") && focusName(b) != QLatin1String("tbMore")) key(Qt::Key_Right);
        }
        key(Qt::Key_End);
        QCOMPARE(focusName(b), QStringLiteral("tbMore"));
        b.bar->setWidth(room);
        QTRY_COMPARE(focusName(b), QStringLiteral("terminal"));
        // Bei offener Übersicht sind die gesperrten Knöpfe kein Halt.
        b.bar->setProperty("overviewOpen", true);
        QVERIFY(enter());
        QStringList way{focusName(b)};
        for (int i = 0; i < 14; ++i) if (const QString n = key(Qt::Key_Right); n != way.last()) way << n;
        QCOMPARE(way, (QStringList{"tbNew", "tbType", "tbSsh", "tbSerial", "tbConnections", "tbVault", "tbOverview", "tbDesign", "tbMcp", "tbSettings", "tbAbout"}));
    }

    // Wird der Halt mit der Tastatur gesperrt, geht es am nächsten weiter; sie steht nie auf der Leiste selbst.
    void aLockedStopHandsOn_data()
    {
        QTest::addColumn<QString>("from");
        QTest::addColumn<QByteArray>("what");
        QTest::addColumn<QString>("to");
        QTest::newRow("teilen") << "tbSplitH" << QByteArray("overviewOpen") << "tbOverview";
        QTest::newRow("Broadcast") << "tbBroadcast" << QByteArray("overviewOpen") << "tbOverview";
        QTest::newRow("schließen, Übersicht") << "tbCloseSession" << QByteArray("overviewOpen") << "tbOverview";
        QTest::newRow("schließen, keine Sitzung") << "tbCloseSession" << QByteArray("hasSession") << "tbSplitH";
    }
    void aLockedStopHandsOn()
    {
        QFETCH(QString, from);
        QFETCH(QByteArray, what);
        QFETCH(QString, to);
        for (const bool behind : {false, true}) {       // auch, während ein anderes Fenster aktiv ist
            auto b = m_env.load(header(kFixed), 1400);
            QVERIFY(b.bar);
            if (!active(b)) QSKIP("Das Fenster ist hier nicht aktiv.");
            BarTestEnv::Told told(b.bar);
            QMetaObject::invokeMethod(b.bar, "enterStation");
            while (focusName(b) != from && focusName(b) != QLatin1String("tbAbout")) QTest::keyClick(b.win, Qt::Key_Right);
            QCOMPARE(focusName(b), from);
            std::unique_ptr<QWindow> other;
            if (behind) { other = BarTestEnv::takeFocusFrom(b.win); if (b.win->isActive()) QSKIP(BarTestEnv::kStays); }
            b.bar->setProperty(what.constData(), what == "overviewOpen");
            BarTestEnv::spin();
            if (behind) { other.reset(); if (!active(b)) QSKIP(BarTestEnv::kNotBack); }
            QTRY_COMPARE(focusName(b), to);
            QCOMPARE(told.take(), QStringList{});
            QTest::keyClick(b.win, Qt::Key_Home);
            QCOMPARE(focusName(b), QStringLiteral("tbNew"));
            QTest::keyClick(b.win, Qt::Key_Escape);
            QTRY_COMPARE(focusName(b), QStringLiteral("terminal"));
        }
    }
    // Wandert ein Knopf ins Menü, während ein anderes Fenster aktiv ist, löst Enter ihn danach nicht unsichtbar aus. Hat das
    // Terminal die Tastatur, holt das Weichen sie nicht in die Leiste.
    void aStopGivesWayBehindAnotherWindow()
    {
        auto b = m_env.load(header(kFixed), 1400);
        QVERIFY(b.bar);
        if (!active(b)) QSKIP("Das Fenster ist hier nicht aktiv.");
        BarTestEnv::Told told(b.bar);
        QMetaObject::invokeMethod(b.bar, "enterStation");
        while (focusName(b) != QLatin1String("tbSsh") && focusName(b) != QLatin1String("tbAbout")) QTest::keyClick(b.win, Qt::Key_Right);
        const auto narrow = [&](int w) {
            const auto other = BarTestEnv::takeFocusFrom(b.win);
            const bool gone = !b.win->isActive();
            b.bar->setWidth(w);
            BarTestEnv::spin();
            return gone;
        };
        if (!narrow(300)) QSKIP(BarTestEnv::kStays);
        if (!active(b)) QSKIP(BarTestEnv::kNotBack);
        QTRY_COMPARE(focusName(b), QStringLiteral("tbMore"));
        QCOMPARE(told.take(), QStringList{});
        b.bar->setWidth(1400);
        QTRY_COMPARE(focusName(b), QStringLiteral("terminal"));
        QMetaObject::invokeMethod(b.bar, "enterStation");
        while (focusName(b) != QLatin1String("tbSsh") && focusName(b) != QLatin1String("tbAbout")) QTest::keyClick(b.win, Qt::Key_Right);
        b.win->findChild<QQuickItem *>(QStringLiteral("terminal"))->forceActiveFocus();
        told.take();
        if (!narrow(300)) QSKIP(BarTestEnv::kStays);
        if (!active(b)) QSKIP(BarTestEnv::kNotBack);
        BarTestEnv::spin();
        QCOMPARE(focusName(b), QStringLiteral("terminal"));
        QCOMPARE(told.take(), QStringList{});
    }
    // Gedrückt, dann ein Dialog und zurück: Das Loslassen gehört nicht mehr dazu.
    void aKeyIsForgottenBehindADialog()
    {
        auto b = m_env.load(header(kFixed), 1400);
        QVERIFY(b.bar);
        if (!active(b)) QSKIP("Das Fenster ist hier nicht aktiv.");
        BarTestEnv::Told told(b.bar);
        QMetaObject::invokeMethod(b.bar, "enterStation");
        BarTestEnv::press(b.win, Qt::Key_Return);
        b.win->findChild<QQuickItem *>(QStringLiteral("dialog"))->forceActiveFocus();
        named(b, QStringLiteral("tbNew"))->forceActiveFocus();      // wie ein Popup, das zugeht: ohne die Station
        BarTestEnv::release(b.win, Qt::Key_Return);
        QCOMPARE(told.take(), QStringList{});
        QTest::keyClick(b.win, Qt::Key_Return);
        QCOMPARE(told.take(), QStringList{"newSession"});
    }
    // Jeder Halt sagt, was er ist, auch der Hinweis und sein ×, in jeder Form und beiden Sprachen.
    void everyStopSaysWhatItIs()
    {
        QTranslator en;
        QVERIFY(en.load(QStringLiteral(QTMUX_EN_QM)));
        const auto back = qScopeGuard([&] { QCoreApplication::removeTranslator(&en); });
        for (const bool english : {false, true}) {
            if (english) QVERIFY(QCoreApplication::installTranslator(&en));
            for (const int w : {1400, 700, 300})
                for (const bool labelled : {true, false}) {
                    auto b = m_env.load(header(kFixed + kBusy), w);
                    QVERIFY(b.bar);
                    QVariantMap h = news("Available", QStringLiteral("Update 1.12.1 verfügbar"), true);
                    if (!labelled) h.remove(QStringLiteral("dismissLabel"));
                    hint(b, h);
                    b.win->grabWindow();
                    QStringList names;
                    for (QQuickItem *i : BarTestEnv::stops(b)) names << i->objectName();
                    QVERIFY2(names.contains(QStringLiteral("updateHint")) && (w < 1400 || names.contains(QStringLiteral("hintDismiss"))), qPrintable(names.join(u' ')));
                    QCOMPARE(BarTestEnv::silentStops(b), QString());
                    QAccessibleInterface *a = QAccessible::queryAccessibleInterface(named(b, QStringLiteral("updateHint")));
                    QCOMPARE(a->text(QAccessible::Name), QStringLiteral("Update 1.12.1 verfügbar"));
                    QCOMPARE(a->role(), QAccessible::Button);
                }
        }
    }

    // Die Befehlssuche in jeder Stufe: öffnen, tippen, Enter; danach Liste zu, Feld leer, Tastatur im Terminal.
    void theSearchWorksInEveryStep_data()
    {
        QTest::addColumn<int>("width");
        QTest::addColumn<bool>("button");
        QTest::newRow("breit") << 1400 << false;
        QTest::newRow("kurz") << 720 << false;
        QTest::newRow("Knopf") << 520 << true;
        QTest::newRow("sehr schmal") << 240 << true;
    }
    void theSearchWorksInEveryStep()
    {
        QFETCH(int, width);
        QFETCH(bool, button);
        auto b = m_env.load(header(kFixed), width);
        QVERIFY(b.bar);
        if (!active(b)) QSKIP("Das Fenster ist hier nicht aktiv; ohne das öffnet das Feld nicht.");
        QQuickItem *input = named(b, QStringLiteral("cmdInput")), *knob = named(b, QStringLiteral("tbSearch"));
        auto *field = b.bar->property("searchField").value<QQuickItem *>();
        QCOMPARE(knob->isVisible(), button);
        QCOMPARE(field->isVisible(), !button);
        const qreal center = knob->mapToItem(b.bar, QPointF(18, 0)).x();
        for (int way = 0; way < 4; ++way) {   // Kürzel und Klick, Enter und Esc
            b.win->setProperty("ran", QVariantList{});
            if (way % 2) QVERIFY(QMetaObject::invokeMethod(b.bar, "openPalette"));
            else b.click(button ? knob : input);
            QTRY_VERIFY(b.bar->property("paletteOpen").toBool());
            QCOMPARE(focusName(b), QStringLiteral("cmdInput"));
            QVERIFY(field->isVisible());
            if (button) {
                b.win->grabWindow();
                const QRectF r = field->mapRectToItem(b.bar, QRectF(0, 0, field->width(), field->height()));
                QCOMPARE(r.width(), qMin(340.0, width - 16.0));
                QVERIFY2(r.left() >= 7.5 && r.right() <= width - 7.5 && r.left() <= center && r.right() >= center, qPrintable(QStringLiteral("%1–%2").arg(r.left()).arg(r.right())));
            }
            for (const char c : {'b', 'e'}) QTest::keyClick(b.win, c);
            QTest::keyClick(b.win, way < 2 ? Qt::Key_Return : Qt::Key_Escape);
            QTRY_COMPARE(focusName(b), QStringLiteral("terminal"));
            QVERIFY(!b.bar->property("paletteOpen").toBool());
            QCOMPARE(field->isVisible(), !button);
            QTRY_COMPARE(b.win->property("ran").value<QJSValue>().toVariant().toList(), way < 2 ? QVariantList{"b"} : QVariantList{});
            if (way < 2) QCOMPARE(input->property("text").toString(), QString());
            input->setProperty("text", QString());
            QVERIFY(!b.bar->property("paletteOpen").toBool());
        }
        // Wird es eng, während jemand tippt, behält er das Feld.
        if (button) return;
        QVERIFY(QMetaObject::invokeMethod(b.bar, "openPalette"));
        b.bar->setWidth(520);
        QVERIFY(field->isVisible() && b.bar->property("searchAsButton").toBool());
        QCOMPARE(focusName(b), QStringLiteral("cmdInput"));
    }

    // Kein Klick auf die Leiste nimmt dem Terminal die Tastatur. Unter Windows und Linux nähme ein Knopf sie
    // (StrongFocus); die Gegenprobe stellt das auf jedem System nach.
    void clicksKeepTheTerminal()
    {
        // Gemessen mit der echten Schrift: Mit festen Breiten wäre der Hinweis breiter als geplant, und ein Klick träfe das
        // Suchfeld statt des Knopfs (rot auf dem Windows-Runner, Lauf 51485714351).
        auto b = m_env.load("IconToolButton { objectName: \"other\"; y: 200; focusPolicy: Qt.StrongFocus }\n" + header(""), 1400);
        QVERIFY(b.bar);
        if (!active(b)) QSKIP("Das Fenster ist hier nicht aktiv.");
        hint(b, news("Available", QStringLiteral("Update 1.12.1 verfügbar"), true));
        b.win->grabWindow();
        auto *other = b.win->findChild<QQuickItem *>(QStringLiteral("other"));
        auto *terminal = b.win->findChild<QQuickItem *>(QStringLiteral("terminal"));
        b.click(other);
        QCOMPARE(focusName(b), QStringLiteral("other"));   // Gegenprobe
        terminal->forceActiveFocus();
        int clicked = 0;
        for (const int width : {1400, 300}) {
            b.bar->setWidth(width);
            b.win->grabWindow();
            for (QQuickItem *i : b.all()) {
                if (!i->inherits("QQuickAbstractButton")) continue;
                QCOMPARE(i->property("focusPolicy").toInt(), int(Qt::NoFocus));
                if (!i->isVisible() || i->objectName() == QLatin1String("tbSearch") || i->objectName() == QLatin1String("tbMore")
                    || i->objectName() == QLatin1String("tbAbout")) continue;   // „Dialog“ der Attrappe
                // Nichts liegt über der Mitte des Knopfs; sonst sagte der Klick nichts über ihn.
                auto *field = b.bar->property("searchField").value<QQuickItem *>();
                QVERIFY2(!field->isVisible() || !field->mapRectToScene(QRectF(0, 0, field->width(), field->height()))
                              .contains(i->mapToScene(QPointF(i->width() / 2, i->height() / 2))), qPrintable(i->objectName()));
                b.click(i);
                QVERIFY2(focusName(b) == QLatin1String("terminal"), qPrintable(i->objectName()));
                ++clicked;
            }
        }
        QTest::failOnWarning(QRegularExpression(QStringLiteral("HeaderBar")));   // mit der echten Schrift stimmt der Plan
        QTest::qWait(300);
        QVERIFY2(clicked >= 10, qPrintable(QString::number(clicked)));
        QCOMPARE(b.updates->property("told").toString(), QStringLiteral("weg "));
    }

    // Aufgeklappt liegt das Feld über Knöpfen: Weder Klick noch Überfahren kommt neben dem Text hindurch.
    void nothingPassesThroughTheOpenField()
    {
        for (const int width : {240, 420, 520}) {
            auto b = m_env.load(header(kFixed), width);
            QVERIFY(b.bar);
            if (!active(b)) QSKIP("Das Fenster ist hier nicht aktiv; ohne das öffnet das Feld nicht.");
            auto *field = b.bar->property("searchField").value<QQuickItem *>();
            BarTestEnv::Told told(b.bar);
            QVERIFY(QMetaObject::invokeMethod(b.bar, "openPalette"));
            QTRY_VERIFY(field->isVisible() && b.bar->property("paletteOpen").toBool());
            b.win->grabWindow();
            for (qreal x = 2; x < field->width(); x += 6) {
                const QPoint at = field->mapToScene(QPointF(x, field->height() / 2)).toPoint();
                QTest::mouseMove(b.win, at);
                for (QQuickItem *i : b.all())
                    if (i->inherits("QQuickAbstractButton")) QVERIFY2(!i->property("hovered").toBool(), qPrintable(i->objectName()));
                QTest::mouseClick(b.win, Qt::LeftButton, {}, at);
                QCOMPARE(told.take(), QStringList{});
                QCOMPARE(focusName(b), QStringLiteral("cmdInput"));
            }
        }
    }

    // Liste offen, Klick auf einen Knopf der Leiste: Er wirkt, Liste und Feld sind zu, die Tastatur ist im Terminal, und ein
    // Enter danach führt nichts aus. Auch sonst läuft nie ein Befehl aus einer Liste, die nicht offen ist.
    void aClickOnTheBarEndsTheSearch()
    {
        for (const int width : {1400, 520}) {
            auto b = m_env.load(header(kFixed), width);
            QVERIFY(b.bar);
            if (!active(b)) QSKIP("Das Fenster ist hier nicht aktiv; ohne das öffnet das Feld nicht.");
            BarTestEnv::Told told(b.bar);
            QVERIFY(QMetaObject::invokeMethod(b.bar, "openPalette"));
            QTRY_VERIFY(b.bar->property("paletteOpen").toBool());
            b.win->grabWindow();
            b.click(named(b, width == 1400 ? QStringLiteral("tbMcp") : QStringLiteral("tbNew")));   // schmal liegt das Feld über den übrigen
            QTRY_COMPARE(focusName(b), QStringLiteral("terminal"));
            QVERIFY(!b.bar->property("paletteOpen").toBool());
            QCOMPARE(b.bar->property("searchField").value<QQuickItem *>()->isVisible(), width == 1400);
            QCOMPARE(told.take(), (QStringList{"leave", width == 1400 ? "mcpToggle" : "newSession"}));
            QTest::keyClick(b.win, Qt::Key_Return);
            QTest::qWait(50);
            QCOMPARE(b.win->property("ran").value<QJSValue>().toVariant().toList(), QVariantList{});
            QObject *list = b.win->findChild<QObject *>(QStringLiteral("cmdPopup"));
            QVERIFY(list && QMetaObject::invokeMethod(list, "runCurrent"));
            QTest::qWait(50);
            QCOMPARE(b.win->property("ran").value<QJSValue>().toVariant().toList(), QVariantList{});
            QVERIFY(b.bar->property("paletteOpen").toBool());   // Enter öffnet sie nur
        }
    }

    // Die Befehlsliste liegt auch im sehr schmalen Fenster ganz darin.
    void theListStaysInTheWindow()
    {
        for (const int width : {320, 440, 720}) {
            auto b = m_env.load(header(kFixed), width);
            QVERIFY(b.bar);
            if (!active(b)) QSKIP("Das Fenster ist hier nicht aktiv; ohne das öffnet das Feld nicht.");
            QVERIFY(QMetaObject::invokeMethod(b.bar, "openPalette"));
            QTRY_VERIFY(b.bar->property("paletteOpen").toBool());
            b.win->grabWindow();
            auto *box = b.win->findChild<QObject *>(QStringLiteral("cmdPopup"))->property("contentItem").value<QQuickItem *>()->parentItem();
            const QRectF r = box->mapRectToScene(QRectF(0, 0, box->width(), box->height()));
            QVERIFY2(r.left() >= 0 && r.right() <= width && r.bottom() <= 500, qPrintable(QStringLiteral("%1–%2 bei %3").arg(r.left()).arg(r.right()).arg(width)));
            QVERIFY(r.width() >= qMin(400, width - 20));
        }
    }

    // In einem inaktiven Fenster hat das Feld den Fokus nur vorgemerkt; ein Befehl gibt ihn trotzdem dem Terminal.
    void theSearchInAnInactiveWindow()
    {
        auto b = m_env.load(header(kFixed), 1400);
        QVERIFY(b.bar);
        QWindow other;
        other.resize(50, 50);
        other.show();
        other.requestActivate();
        QTRY_VERIFY(!b.win->isActive());
        BarTestEnv::Told told(b.bar);
        QVERIFY(QMetaObject::invokeMethod(b.bar, "openPalette"));
        QTRY_VERIFY(b.bar->property("paletteOpen").toBool());
        QObject *list = b.win->findChild<QObject *>(QStringLiteral("cmdPopup"));
        QVERIFY(QMetaObject::invokeMethod(list, "runCurrent"));
        QTRY_COMPARE(b.win->property("ran").value<QJSValue>().toVariant().toList(), QVariantList{"a"});
        QCOMPARE(told.take(), QStringList{"leave"});
        QVERIFY(!b.bar->property("paletteOpen").toBool());
    }

    // Stimmt ein Maß nicht, wird das Feld zum Knopf, statt ohne Platz dazustehen, und der Debug-Bau sagt es.
    void aWrongMeasureGivesTheButton()
    {
#ifdef QT_DEBUG
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("HeaderBar: Suchfeld \\d+ geplant, Platz \\d+")));
#endif
        auto b = m_env.load(header("textWidth: function(t, form) { return 1 }"), 860);
        QVERIFY(b.bar);
        hint(b, news("Available", QString(QStringLiteral("Update 1.12.1 verfügbar")).repeated(qtmux_test::realFonts() ? 2 : 1), true));
        b.win->grabWindow();
        QVERIFY(!plan(b).value("searchAsButton").toBool());
        QTRY_VERIFY(b.bar->property("searchAsButton").toBool());
        QVERIFY(named(b, QStringLiteral("tbSearch"))->isVisible() && !b.bar->property("searchField").value<QQuickItem *>()->isVisible());
        QTest::qWait(300);
    }

    // Mehr-Menü: Esc und Klick daneben nach der Maus, schmaler werden bei offenem Menü, offene Übersicht; und der
    // Mehr-Knopf gibt die Tastatur her, wenn er verschwindet oder jemand Esc drückt.
    void theMenuCloses()
    {
        auto b = m_env.load(header(kFixed + "mcpListening: true"));
        QVERIFY(b.bar);
        if (!active(b)) QSKIP("Das Fenster ist hier nicht aktiv.");
        QQuickItem *more = named(b, QStringLiteral("tbMore"));
        if (qtmux_test::realFonts()) hint(b, news("Available", QStringLiteral("Update 1.12.1 verfügbar"), true));   // auch mit Hinweis daneben
        const auto accessible = [](QQuickItem *i) { return QAccessible::queryAccessibleInterface(i)->text(QAccessible::Name); };
        b.bar->setWidth(520);
        for (const bool overview : {false, true}) {
            b.bar->setProperty("overviewOpen", overview);
            for (const bool esc : {true, false}) {
                more->forceActiveFocus(Qt::TabFocusReason);   // auch dann gilt ein Mausklick als Maus
                b.win->grabWindow();
                QCOMPARE(accessible(more), QStringLiteral("Weitere Knöpfe, zu"));
                b.click(more);
                QVERIFY(open(b));
                QCOMPARE(accessible(more), QStringLiteral("Weitere Knöpfe, offen"));
                if (esc) QTest::keyClick(b.win, Qt::Key_Escape);
                else QTest::mouseClick(b.win, Qt::LeftButton, {}, QPoint(1300, 480));
                QVERIFY(shut(b));
                QTRY_COMPARE(focusName(b), QStringLiteral("terminal"));
            }
        }
        b.bar->setProperty("overviewOpen", false);
        b.click(more);
        QVERIFY(open(b));
        const QString before = rows(b);
        b.bar->setWidth(200);
        QTRY_VERIFY(rows(b).size() > before.size());
        QStringList spoken;
        for (QQuickItem *r : menuItems(b)) if (r->property("key").isValid()) spoken << accessible(r);
        QCOMPARE(spoken, (QStringList{"Neue SSH-Verbindung …", "Neue serielle Verbindung …", "Verbindungen verwalten …", "Secrets-Vault …, zu",
                                      "Session schließen", "Nebeneinander teilen", "Untereinander teilen", "Eingabe an alle Sessions, aus", "MCP-Server, an",
                                      "Übersicht, geschlossen", "Design umschalten", "Über QTmux"}));
        QTest::keyClick(b.win, Qt::Key_Escape);
        QVERIFY(shut(b));
        more->forceActiveFocus(Qt::TabFocusReason);
        QTest::keyClick(b.win, Qt::Key_Escape);
        QCOMPARE(focusName(b), QStringLiteral("terminal"));
        more->forceActiveFocus(Qt::TabFocusReason);
        b.bar->setWidth(1400);
        QTRY_COMPARE(focusName(b), QStringLiteral("terminal"));
    }

    // Die Kurzformen des Hinweises; Tooltip und vorgelesener Name bleiben der volle Satz.
    void shortHints_data()
    {
        QTest::addColumn<QByteArray>("kind");
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("brief");
        QTest::newRow("da") << QByteArray("Available") << "Update 1.12.1 verfügbar" << "Update";
        QTest::newRow("lädt") << QByteArray("Loading") << "Update wird geladen · 39%" << "39%";
        QTest::newRow("lädt, deutsch") << QByteArray("Loading") << QStringLiteral("Update wird geladen · 39 %") << QStringLiteral("39 %");
        QTest::newRow("bereit") << QByteArray("Ready") << "Update 1.12.1 bereit" << "Bereit";
        QTest::newRow("fertig") << QByteArray("Updated") << "Aktualisiert auf 1.12.1" << "Fertig";
        QTest::newRow("gescheitert") << QByteArray("InstallFailed") << "Installation fehlgeschlagen" << "Fehler";
        QTest::newRow("unbekannt") << QByteArray("Neu") << "Etwas Neues vom Hub" << "Etwas Neues vom Hub";
    }
    void shortHints()
    {
        QFETCH(QByteArray, kind);
        QFETCH(QString, text);
        QFETCH(QString, brief);
        auto b = m_env.load(header(kFixed), 1400);
        QVERIFY(b.bar);
        const bool closable = kind != "Loading" && kind != "Ready";
        hint(b, news(kind, text, closable), 871);   // der Ablauf ist schon weiter als der gedrosselte Satz
        QQuickItem *h = nullptr;
        for (QQuickItem *i : b.all()) if (i->property("shortText").isValid()) h = i;
        QVERIFY(h && h->isVisible());
        const auto shown = [&] {
            QString t;
            QList<QQuickItem *> all{h};
            for (qsizetype i = 0; i < all.size(); ++i) {
                all << all.at(i)->childItems();
                if (all.at(i)->inherits("QQuickText") && all.at(i)->isVisible()) t += all.at(i)->property("text").toString();
            }
            return t;
        };
        QStringList seen{shown()};
        for (int w = 1400; w >= 200; w -= 4) {
            b.bar->setWidth(w);
            if (seen.last() != shown()) seen << shown();
            QCOMPARE(named(b, QStringLiteral("hintDismiss"))->isVisible(), closable && plan(b).value("hint").toString() != u"icon");
        }
        seen.removeDuplicates();
        QStringList expected{text, brief, QString()};
        expected.removeDuplicates();
        QCOMPARE(seen, expected);
        QCOMPARE(h->width(), 30.0);
        b.win->grabWindow();
        b.click(h);
        QCOMPARE(b.updates->property("told").toString(), QStringLiteral("auf "));
    }

    // Offen oder zu sagen Strich, Tooltip, vorgelesener Name und die Zeile im Menü; alles aus `overviewOpen`.
    void theOverviewButtonShowsItsState()
    {
        auto b = m_env.load(header(kFixed), 1400);
        QVERIFY(b.bar);
        QQuickItem *btn = named(b, QStringLiteral("tbOverview")), *more = named(b, QStringLiteral("tbMore"));
        const auto name = [](QQuickItem *i) { return QAccessible::queryAccessibleInterface(i)->text(QAccessible::Name); };
        for (const bool open : {false, true, false}) {
            b.bar->setWidth(1400);
            b.bar->setProperty("overviewOpen", open);
            QVERIFY(btn->isVisible() && btn->isEnabled());
            QCOMPARE(itemStroke(btn)->isVisible(), open);
            QCOMPARE(btn->property("tip").toString(), open ? QStringLiteral("Übersicht schließen (⇧⌘S)") : QStringLiteral("Übersicht öffnen (⇧⌘S)"));
            QCOMPARE(name(btn), open ? QStringLiteral("Übersicht, geöffnet") : QStringLiteral("Übersicht, geschlossen"));
            QCOMPARE(QAccessible::queryAccessibleInterface(btn)->state().checked, open);
            b.bar->setWidth(421);                       // die schmalste Leiste, in der sie offen noch dasteht
            QCOMPARE(btn->isVisible(), open);
            b.bar->setWidth(200);
            QVERIFY(!btn->isVisible());
            QCOMPARE(named(b, QStringLiteral("moreDot"))->isVisible(), open);
            QCOMPARE(more->property("fullName").toString(), open ? QStringLiteral("Weitere Knöpfe, darin aktiv: Übersicht") : QStringLiteral("Weitere Knöpfe"));
            QVERIFY(QMetaObject::invokeMethod(menuOf(b), "toggle", Q_ARG(QVariant, false)));
            QVERIFY(this->open(b));
            QCOMPARE(row(b, QStringLiteral("overview"))->property("value").toString(), open ? QStringLiteral("geöffnet") : QString());
            QVERIFY(QMetaObject::invokeMethod(menuOf(b), "close"));
            QVERIFY(shut(b));
        }
    }

    void lanStandsAtTheButtonWithoutTheStatusBar()
    {
        auto b = m_env.load(header(kFixed + kBusy), 1400);
        QVERIFY(b.bar);
        QQuickItem *mcp = named(b, QStringLiteral("tbMcp"));
        QCOMPARE(mcp->width(), 36.0);
        b.bar->setProperty("statusBarShown", false);
        b.win->grabWindow();
        QCOMPARE(mcp->width(), 62.0);
        QCOMPARE(mcp->property("display").toInt(), 2);            // Text neben dem Zeichen
        QCOMPARE(mcp->property("text").toString(), QStringLiteral("LAN"));
        QVERIFY(mcp->property("activeColor") != named(b, QStringLiteral("tbVault"))->property("activeColor"));
        b.bar->setProperty("mcpNetworkAccess", false);
        b.win->grabWindow();
        QCOMPARE(mcp->width(), 36.0);
        QVERIFY(itemStroke(mcp)->isVisible());
        b.bar->setProperty("mcpListening", false);
        QVERIFY(!itemStroke(mcp)->isVisible());
    }
    static QQuickItem *itemStroke(QQuickItem *btn)
    {
        for (QQuickItem *c : btn->childItems()) if (c->objectName() == QLatin1String("activeStroke")) return c;
        return nullptr;
    }

    void init() { failOnBarWarnings(); QTest::failOnWarning(QRegularExpression(QStringLiteral("ReferenceError|TypeError|Unable to assign|Binding loop|SmallWindow|Cannot open"))); }

    void everyClickSaysItsOwn()
    {
        auto b = m_env.load("header: HeaderBar { id: bar; hasSession: true; newTypeLabel: \"Shell\" }");
        QVERIFY(b.bar);
        BarTestEnv::Told told(b.bar);
        QCOMPARE(told.count(), 16);   // ein neues Signal gehört unten in die Liste
        const struct { const char *tip; const char *says; bool locked; } cases[] = {
            {"Neue Session: Shell", "newSession", false}, {"Session-Typ wählen", "typeMenu", false}, {"Neue SSH-Verbindung", "ssh", false},
            {"Neue serielle Verbindung", "serial", false}, {"Verbindungen verwalten", "connections", false}, {"Secrets-Vault", "vault", false},
            {"Session schließen", "close", true}, {"Nebeneinander teilen", "split 1", true}, {"Untereinander teilen", "split 2", true},
            {"Eingabe an alle Sessions", "broadcastToggle", true}, {"Übersicht ", "overviewToggle", false}, {"Dunkles Design", "themeToggle", false}, {"MCP-Server: aus", "mcpToggle", false},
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
        QCOMPARE(named(b, QStringLiteral("tbOverview"))->property("tip").toString(), QStringLiteral("Übersicht öffnen"));   // ohne Kürzel keine leere Klammer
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
        QCOMPARE(BarTestEnv::english("HeaderBar", "Weitere Knöpfe, darin aktiv: %1"), QStringLiteral("More buttons, active inside: %1"));
        QCOMPARE(BarTestEnv::english("UpdateHint", "Bereit"), QStringLiteral("Ready"));
    }
};

int main(int argc, char **argv)
{
    QTEST_SET_MAIN_SOURCE_PATH
    QGuiApplication app(argc, argv);
    // Unter macOS wirkt der Zeiger offscreen auf keinen Knopf, unter Linux schon: überall gleich.
    if (!qEnvironmentVariableIsSet("QT_QUICK_CONTROLS_HOVER_ENABLED")) qputenv("QT_QUICK_CONTROLS_HOVER_ENABLED", "1");
    qtmux_test::applyWideFontIfAsked();
    tst_headerbarqml t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_headerbarqml.moc"
