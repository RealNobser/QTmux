// QTMUX-204: die Statusleiste (qml/bars/StatusBar.qml) allein, mit festen Eingängen. Dass Main.qml sie richtig
// verdrahtet, prüft test_overviewmain (barsAreWired, clicksGoToTheNextSuchSession).
#include "BarTestEnv.h"
#include "BarWarnings.h"
#include "UiTestEnv.h"
#include "BarPlan.h"
#include "ButtonArea.h"

#include <QAccessible>
#include <QElapsedTimer>
#include <QFont>
#include <QGuiApplication>
#include <QSet>

using namespace qtmux::barplan;

namespace {
// Feste Breite je Zeichen: So hängt keine Stufe an einer Schrift. `asked` zählt, wie oft gemessen wurde.
const QByteArray kFixed = "textWidth: function(t, form) { if (form !== \"dir\") win.asked++; return t.length * 6.62 }";
// Alles hat etwas zu sagen, wie in den Tafeln des Entwurfs.
const QByteArray kFull = "activeSid: 3; activeTitle: \"Kalibrierung Temperaturfühler\"; activeRunState: 1;"
                         " activePath: \"/home/demo/projekte/messgeraet/firmware/kalibrierung/temperaturfuehler\";"
                         " activeDir: \"~/projekte/messgeraet/firmware/kalibrierung/temperaturfuehler\"; gridText: \"120×40\";"
                         " sessionCount: 12; decisionCount: 1; waitingCount: 2; errorCount: 1; stalledCount: 1; notExactCount: 2;"
                         " mcpListening: true; mcpNetworkAccess: true; mcpAddress: \"192.0.2.7\"; mcpPort: 7345; vaultUnlocked: true;"
                         " broadcastOn: true; schemeName: \"QTmux Hell\"";
QByteArray footer(const QByteArray &props)
{
    // Ein Feld mit Tastatur steht für das Terminal.
    return "property int asked: 0\nTextInput { objectName: \"terminal\"; focus: true; width: 50; height: 20 }\n"
           "footer: StatusBar { id: bar; monoFamily: \"Menlo\"; " + props + " }";
}
}

class tst_statusbarqml : public QObject {
    Q_OBJECT
    BarTestEnv m_env;

    static QStringList labels(const BarTestEnv::Bar &b)
    {
        QStringList out;
        for (QQuickItem *i : b.all())
            if (i->isVisible() && i->property("clickable").isValid() && i->objectName() != QLatin1String("sfMore"))
                out << i->property("label").toString();
        return out;
    }
    static QQuickItem *named(const BarTestEnv::Bar &b, const QString &name)
    {
        for (QQuickItem *i : b.all()) if (i->objectName() == name) return i;
        return nullptr;
    }
    static QString fieldName(const QString &key) { return QStringLiteral("sf") + key.at(0).toUpper() + key.mid(1); }
    static QObject *menuOf(const BarTestEnv::Bar &b) { return b.bar->property("menu").value<QObject *>(); }
    // Sichtbare Zeilen des offenen Menüs: „Zeile=Wert“.
    static QStringList rows(const BarTestEnv::Bar &b)
    {
        QStringList out;
        for (int i = 0; i < menuOf(b)->property("count").toInt(); ++i)
            if (QQuickItem *r = row(b, i); r && r->isVisible() && r->property("key").isValid())
                out << r->property("key").toString() + u'=' + r->property("value").toString();
        return out;
    }
    static QQuickItem *row(const BarTestEnv::Bar &b, int i)
    {
        QQuickItem *r = nullptr;
        QMetaObject::invokeMethod(menuOf(b), "itemAt", Q_RETURN_ARG(QQuickItem *, r), Q_ARG(int, i));
        return r;
    }
    static QQuickItem *row(const BarTestEnv::Bar &b, const QString &key)
    {
        for (int i = 0; i < menuOf(b)->property("count").toInt(); ++i)
            if (QQuickItem *r = row(b, i); r && r->property("key").toString() == key) return r;
        return nullptr;
    }
    // Reihen und Listen rücken erst mit dem nächsten Bild an ihren Platz.
    static void settle(const BarTestEnv::Bar &b) { b.win->grabWindow(); }
    static QString focusName(const BarTestEnv::Bar &b)
    {
        return b.win->activeFocusItem() ? b.win->activeFocusItem()->objectName() : QString();
    }
    // Was der Plan sagt, ein Zeichen je Feld: F ausgeschrieben, K kurz, Z Zeichen, m im Menü, s in der Summe, - fehlt.
    static QString forms(const BarTestEnv::Bar &b)
    {
        const QVariantMap fields = b.bar->property("plan").toMap().value(QStringLiteral("fields")).toMap();
        QString out;
        for (const QString &k : b.bar->property("keys").toStringList()) {
            const QString f = fields.value(k).toMap().value(QStringLiteral("form")).toString();
            out += f == u"full" ? u'F' : f == u"short" ? u'K' : f == u"icon" ? u'Z' : f == u"menu" ? u'm' : f == u"summed" ? u's' : u'-';
        }
        return out;
    }

private slots:
    void initTestCase()
    {
        QVERIFY(m_env.prepare({QStringLiteral("AppToolTip"), QStringLiteral("AppPopupBg"), QStringLiteral("ThemedMenu"),
                               QStringLiteral("DialogFocusGuard"), QStringLiteral("IconToolButton")}));
    }
    void init() { failOnBarWarnings(); QTest::failOnWarning(QRegularExpression(QStringLiteral("ReferenceError|TypeError|Unable to assign|Binding loop|SmallWindow|Cannot open"))); }

    void showsWhatItIsGiven()
    {
        auto b = m_env.load(footer(kFixed), 1600);
        QVERIFY(b.bar);
        QCOMPARE(labels(b), (QStringList{"keine Session", "0 Sessions", "MCP aus", "Vault zu", "Broadcast", "Hell · "}));
        for (const auto &[k, v] : std::initializer_list<std::pair<const char *, QVariant>>{
                 {"activeSid", 3}, {"activeTitle", "<b>A</b>"}, {"activeDir", "~/x"}, {"gridText", "80×24"}, {"sessionCount", 5}, {"waitingCount", 2},
                 {"errorCount", 1}, {"stalledCount", 4}, {"notExactCount", 6}, {"decisionCount", 7}, {"mcpListening", true}, {"mcpPort", 7000},
                 {"vaultUnlocked", true}, {"schemeName", "S"}})
            QVERIFY2(b.bar->setProperty(k, v), k);
        QCOMPARE(labels(b), (QStringList{"#3  <b>A</b>", "5 Sessions", "Wartet auf Sie: 7", "2 wartet", "1 Fehler", "4 steht still", "6 nicht exakt",
                                         "80×24", "MCP :7000", "Vault offen", "Broadcast", "Hell · S"}));
        QCOMPARE(named(b, QStringLiteral("sfSession"))->property("detail").toString(), QStringLiteral("~/x"));
        b.bar->setProperty("sessionCount", 1);
        b.bar->setProperty("mcpNetworkAccess", true);
        b.bar->setProperty("activeDir", QString());
        QVERIFY(labels(b).contains(QStringLiteral("MCP LAN :7000")) && labels(b).contains(QStringLiteral("1 Session")));
        QCOMPARE(named(b, QStringLiteral("sfSession"))->property("detail").toString(), QString());
        QCOMPARE(b.bar->height(), 26.0);
        b.bar->setProperty("visible", false);
        QCOMPARE(b.bar->height(), 0.0);
    }

    // Jede Stufe einmal: Der Plan nennt die Form, die Leiste zeigt genau sie, und das Menü kennt jede Anzeige.
    void everyStepShowsItsForms_data()
    {
        QTest::addColumn<bool>("busy");
        QTest::addColumn<QStringList>("expected");
        // Felder: Sitzungen, Wartet auf Sie, wartet, Fehler, steht still, nicht exakt, Summe, Raster, MCP, Vault, Broadcast, Design
        QTest::newRow("voll") << true << QStringList{
            "FFFFFF-FFFFF", "FFFFFF-FFFFK", "FFFFFF-FFFFm", "FFFFFF-mFFFm", "mFFFFF-mFFFm", "mFFFFF-mKFFm", "mFFFFF-mKZFm",
            "mFFFFF-mKZZm", "mFFFFZ-mKZZm", "mFFFZZ-mKZZm", "mZFFZZ-mKZZm", "mZZFZZ-mKZZm", "mZZZZZ-mKZZm", "mZZZZZ-mKZZm", "msssssZmKZZm"};
        QTest::newRow("ruhig") << false << QStringList{
            "F------FFFFF", "F------FFFFK", "F------FFFFm", "F------FFFmm", "F------FFmmm", "F------mFmmm", "F------mmmmm",
            "m------mmmmm", "m------mmmmm"};
    }
    void everyStepShowsItsForms()
    {
        QFETCH(bool, busy);
        QFETCH(QStringList, expected);
        auto b = m_env.load(footer(kFixed + ";" + (busy ? kFull : QByteArray("activeSid: 1; activeTitle: \"Notizen\"; activeDir: \"~\";"
            " gridText: \"80×29\"; sessionCount: 7; mcpListening: true; mcpPort: 7345; schemeName: \"QTmux Hell\""))), 1600);
        QVERIFY(b.bar);
        const QMap<QString, QStringList> words{   // ausgeschrieben, kurz, Zeichen
            {"sessions", {busy ? "12 Sessions" : "7 Sessions", "", ""}}, {"ownerWaits", {"Wartet auf Sie: 1", "", "1"}},
            {"waiting", {"2 wartet", "", "2"}}, {"errors", {"1 Fehler", "", "1"}}, {"stalled", {"1 steht still", "", "1"}},
            {"inexact", {"2 nicht exakt", "", "2"}}, {"summary", {"", "", "7"}}, {"grid", {busy ? "120×40" : "80×29", "", ""}},
            {"mcp", {busy ? "MCP LAN :7345" : "MCP :7345", "LAN", ""}}, {"vault", {busy ? "Vault offen" : "Vault zu", "", ""}},
            {"broadcast", {"Broadcast", "", ""}}, {"design", {"Hell · QTmux Hell", "Hell", ""}}};
        const QStringList keys = b.bar->property("keys").toStringList();
        QCOMPARE(keys.size(), kFieldCount);
        QStringList seen;
        int last = -1;
        for (int w = 1600; w >= 160; w -= 3) {
            b.bar->setWidth(w);
            if (b.bar->property("step").toInt() == last) continue;
            last = b.bar->property("step").toInt();
            const QString now = forms(b);
            settle(b);
            seen << now;
            qreal right = 6;
            for (int i = 0; i < keys.size(); ++i) {
                QQuickItem *f = named(b, fieldName(keys.at(i)));
                QVERIFY(f);
                const int form = QStringLiteral("FKZ").indexOf(now.at(i));
                const QByteArray at = keys.at(i).toUtf8() + " bei " + QByteArray::number(w) + " " + now.toUtf8();
                QVERIFY2(f->isVisible() == (form >= 0), at);
                if (form < 0) continue;
                QVERIFY2(f->property("label").toString() == words.value(keys.at(i)).at(form), at + f->property("label").toByteArray());
                // Wichtiges trägt sein Zeichen in jeder Form, Ruhiges nie.
                const bool icon = busy && keys.at(i) != u"sessions" && keys.at(i) != u"grid" && keys.at(i) != u"design";
                QVERIFY2(f->property("iconName").toString().isEmpty() == !icon, at);
                right = f->mapToItem(b.bar, QPointF(f->width(), 0)).x();
            }
            QVERIFY(right <= w - 6);
        }
        QCOMPARE(seen, expected);
    }

    void theTitleMovesNothing()
    {
        auto b = m_env.load(footer(kFixed + ";" + kFull), 900);
        QVERIFY(b.bar);
        const int step = b.bar->property("step").toInt(), asked = b.root->property("asked").toInt();
        QVERIFY(asked > 0);
        QSignalSpy plan(b.bar, SIGNAL(planChanged()));
        QQuickItem *s = named(b, QStringLiteral("sfSession")), *w = named(b, QStringLiteral("sfWaiting"));
        const qreal x = w->mapToScene({}).x();
        for (const QString &t : {QStringLiteral("x"), QString(300, u'W'), QStringLiteral("⠂ arbeitet"), QStringLiteral("Notizen")}) {
            b.bar->setProperty("activeTitle", t);
            QCOMPARE(b.bar->property("step").toInt(), step);
            QCOMPARE(w->mapToScene({}).x(), x);
            QVERIFY(s->x() + s->width() <= 6 + b.bar->property("plan").toMap().value("sessionWidth").toReal() + 0.5);
        }
        QCOMPARE(plan.count(), 0);
        QCOMPARE(b.root->property("asked").toInt(), asked);
        // Erst weicht das Verzeichnis, von vorn; unter zehn Zeichen Platz ganz. Der ganze Pfad bleibt im Tooltip.
        // Ein kurzer Titel: Seine Breite misst die echte Schrift, und mit deren breitesten Zeichen ließe schon „Notizen“
        // dem Verzeichnis nichts.
        b.bar->setProperty("activeTitle", QStringLiteral("x"));
        const QString dir = s->property("detail").toString();
        QVERIFY2(dir.startsWith(u'…'), qPrintable(QStringLiteral("„%1“, Platz %2").arg(dir).arg(s->property("dirRoom").toReal())));
        b.bar->setProperty("activeTitle", QString(300, u'W'));
        QCOMPARE(s->property("detail").toString(), QString());
        QVERIFY(s->property("tip").toString().contains(b.bar->property("activePath").toString()));
        b.bar->setProperty("waitingCount", 3);
        QVERIFY(b.root->property("asked").toInt() > asked);      // Positivprobe
    }

    // Gekürzt wird nach Zeichen, gepasst nach Breite: chinesische Zeichen sind hier doppelt so breit.
    void aDirectoryOfWideCharacters()
    {
        auto b = m_env.load(footer("textWidth: function(t, form) { let w = 0; for (const c of t) w += c.charCodeAt(0) > 0x2fff ? 13.24 : 6.62; return w };"
                                   + kFull), 1600);
        QVERIFY(b.bar);
        b.bar->setProperty("activeTitle", QStringLiteral("A"));
        QQuickItem *s = named(b, QStringLiteral("sfSession"));
        const QString wide = QString(60, QChar(0x6e2c));
        for (const QString &dir : {QStringLiteral("~/") + wide, QStringLiteral("~/") + QString(60, u'x')}) {
            b.bar->setProperty("activeDir", dir);
            const QString shown = s->property("detail").toString();
            QVERIFY(shown.startsWith(u'…') && shown.size() >= 10);
            qreal w = 0;
            for (const QChar c : shown) w += c.unicode() > 0x2fff ? 13.24 : 6.62;
            const qreal room = s->property("dirRoom").toReal();
            QVERIFY2(w <= room && w > room - 2 * 13.24, qPrintable(QStringLiteral("%1 von %2").arg(w).arg(room)));
        }
    }

    // Überfahren: `muted` wäre auf der helleren Fläche im dunklen Design zu schwach.
    void quietTextBrightensUnderThePointer()
    {
        auto b = m_env.load(footer(kFixed + "; sessionCount: 3"), 1600);
        QVERIFY(b.bar);
        QObject *theme = b.engine->singletonInstance<QObject *>("QTmux", "Theme");
        QQuickItem *vault = named(b, QStringLiteral("sfVault")), *count = named(b, QStringLiteral("sfSessions"));
        const auto color = [](QQuickItem *f) {
            for (QQuickItem *t : f->findChildren<QQuickItem *>())
                if (t->inherits("QQuickText") && t->isVisible()) return t->property("color").value<QColor>();
            return QColor();
        };
        const QColor muted = theme->property("muted").value<QColor>(), bright = theme->property("textBright").value<QColor>();
        QVERIFY(muted != bright);
        for (const bool dark : {true, false}) {
            theme->setProperty("dark", dark);
            QTest::mouseMove(b.win, QPoint(300, 100));
            QTRY_VERIFY(!vault->property("hovered").toBool());
            QCOMPARE(color(vault), muted);
            QTest::mouseMove(b.win, vault->mapToScene(QPointF(vault->width() / 2, 13)).toPoint());
            QTRY_VERIFY(vault->property("hovered").toBool());
            QCOMPARE(color(vault), dark ? bright : muted);
            QTest::mouseMove(b.win, count->mapToScene(QPointF(count->width() / 2, 13)).toPoint());
            QTRY_VERIFY(count->property("hovered").toBool());
            QCOMPARE(color(count), muted);           // keine Fläche, kein Klick: bleibt ruhig
        }
    }

    void everyClickSaysItsOwn()
    {
        auto b = m_env.load(footer(kFixed + ";" + kFull), 1600);
        QVERIFY(b.bar);
        BarTestEnv::Told told(b.bar);
        QCOMPARE(told.count(), 13);   // ein neues Signal gehört unten in die Liste
        const struct { const char *key; QStringList left, right; } cases[] = {
            {"session", {"session"}, {}}, {"sessions", {}, {}}, {"ownerWaits", {"overview"}, {}}, {"waiting", {"nextWaiting"}, {}},
            {"errors", {"nextError"}, {}}, {"stalled", {"nextStalled"}, {}}, {"inexact", {"restoreReport"}, {}}, {"grid", {}, {}},
            {"mcp", {"mcpToggle"}, {"mcpSettings"}}, {"vault", {"vault"}, {"vault"}}, {"broadcast", {"broadcastToggle"}, {}},
            {"design", {"themeToggle"}, {"appearance"}}};
        QTRY_COMPARE(focusName(b), QStringLiteral("terminal"));
        for (const int w : {1600, 700}) {    // ausgeschrieben und als Zeichen
            b.bar->setWidth(w);
            settle(b);
            for (const auto &c : cases) {
                QQuickItem *f = named(b, fieldName(QString::fromLatin1(c.key)));
                QVERIFY2(f, c.key);
                if (!f->isVisible()) continue;
                b.click(f);
                QCOMPARE(told.take(), c.left);
                b.click(f, Qt::RightButton);
                QCOMPARE(told.take(), c.right);
                QCOMPARE(focusName(b), QStringLiteral("terminal"));
            }
        }
        b.bar->setProperty("locked", true);   // Übersicht offen
        b.click(named(b, QStringLiteral("sfBroadcast")));
        QCOMPARE(told.take(), QStringList{});
    }

    void theMenuNamesEverything()
    {
        auto b = m_env.load(footer(kFixed + ";" + kFull), 700);
        QVERIFY(b.bar);
        b.win->setHeight(620);
        QTRY_COMPARE(b.bar->mapToScene({}).y(), 594.0);
        QVERIFY(b.bar);
        BarTestEnv::Told told(b.bar);
        QQuickItem *more = named(b, QStringLiteral("sfMore"));
        QTRY_COMPARE(focusName(b), QStringLiteral("terminal"));
        const auto open = [&] {
            b.click(more);
            const bool ok = QTest::qWaitFor([&] { return menuOf(b)->property("opened").toBool(); });
            settle(b);
            return ok;
        };
        const auto gone = [&] { return QTest::qWaitFor([&] { return !menuOf(b)->property("visible").toBool(); }); };
        QVERIFY(open());
        const QStringList all{"session=/home/demo/projekte/messgeraet/firmware/kalibrierung/temperaturfuehler", "ownerWaits=1", "waiting=2", "errors=1",
                              "stalled=1", "inexact=2", "sessions=12", "grid=120×40", "encoding=UTF-8", "mcp=im Netz, :7345", "vault=offen",
                              "broadcast=an", "design=Hell", "scheme=QTmux Hell"};
        QCOMPARE(rows(b), all);
        auto *content = menuOf(b)->property("contentItem").value<QQuickItem *>();
        QCOMPARE(buttonWithoutArea(content), QString());
        // Über der Leiste, im Fenster, Werte an EINER rechten Kante.
        const QRectF box = content->mapRectToScene(QRectF(0, 0, content->width(), content->height()));
        QVERIFY(box.left() >= 0 && box.right() <= b.win->width() && box.top() >= 0 && box.bottom() <= b.bar->mapToScene({}).y() + 1);
        b.click(more);                                   // derselbe Knopf schließt
        QVERIFY(gone());
        QTRY_COMPARE(focusName(b), QStringLiteral("terminal"));
        QCOMPARE(told.take(), QStringList{"session"});   // Maus: Tastatur ins Terminal

        const struct { const char *key; QStringList says; } cases[] = {
            // Immer zuerst die Tastatur zurück ins Terminal, dann handeln: Was die Zeile öffnet, bekommt sie als Letztes.
            {"session", {"session"}}, {"ownerWaits", {"overview"}}, {"waiting", {"nextWaiting"}}, {"errors", {"nextError"}},
            {"stalled", {"nextStalled"}}, {"inexact", {"restoreReport"}}, {"mcp", {"mcpToggle"}}, {"vault", {"vault"}},
            {"broadcast", {"broadcastToggle"}}, {"design", {"themeToggle"}}, {"scheme", {"appearance"}}};
        for (const auto &c : cases) {
            QVERIFY(open());
            QQuickItem *r = row(b, QString::fromLatin1(c.key));
            QVERIFY2(r, c.key);
            b.click(r);
            QVERIFY2(gone(), c.key);
            QStringList says;
            QTRY_VERIFY2((says += told.take()).size() >= 2, c.key);
            QCOMPARE(says, QStringList{"session"} + c.says);
        }
        // Das Zahnrad an der Zeile führt in die Einstellungen und schaltet nichts.
        QVERIFY(open());
        auto *gear = row(b, QStringLiteral("mcp"))->findChild<QQuickItem *>(QStringLiteral("mcpGear"));
        QVERIFY(gear);
        b.click(gear);
        QVERIFY(gone());
        QStringList says;
        QTRY_VERIFY((says += told.take()).size() >= 2);
        QCOMPARE(says, (QStringList{"session", "mcpSettings"}));
        // Auskunft tut nichts und schließt nichts.
        QVERIFY(open());
        for (const char *k : {"sessions", "grid", "encoding"}) b.click(row(b, QString::fromLatin1(k)));
        QCOMPARE(told.take(), QStringList{});
        QVERIFY(menuOf(b)->property("opened").toBool());
        // Zähler mit 0 und das Raster ohne Sitzung entfallen, auch während das Menü offen ist.
        for (const char *k : {"decisionCount", "waitingCount", "errorCount", "stalledCount", "notExactCount"}) b.bar->setProperty(k, 0);
        for (const char *k : {"mcpNetworkAccess", "vaultUnlocked", "broadcastOn"}) b.bar->setProperty(k, false);
        b.bar->setProperty("gridText", QString());
        b.bar->setProperty("activeSid", -1);
        QCOMPARE(rows(b), (QStringList{"session=", "sessions=12", "encoding=UTF-8", "mcp=an, :7345", "vault=zu", "broadcast=aus", "design=Hell",
                                       "scheme=QTmux Hell"}));
        b.bar->setProperty("sessionCount", 0);
        QCOMPARE(rows(b), (QStringList{"session=", "encoding=UTF-8", "mcp=an, :7345", "vault=zu", "broadcast=aus", "design=Hell", "scheme=QTmux Hell"}));
        QTest::keyClick(b.win, Qt::Key_Escape);
        QVERIFY(gone());

        // Mit der Tastatur geöffnet, geht der Fokus auf den Knopf zurück.
        QVERIFY(QMetaObject::invokeMethod(menuOf(b), "toggle", Q_ARG(QVariant, true)));
        QTRY_VERIFY(menuOf(b)->property("opened").toBool());
        told.take();
        QTest::keyClick(b.win, Qt::Key_Escape);
        QVERIFY(gone());
        QTRY_COMPARE(focusName(b), QStringLiteral("sfMore"));
        QCOMPARE(told.take(), QStringList{});
    }

    // --- Die Leiste mit der Tastatur (Entwurf „Tastatur und Vorleseprogramm“) ---
    static QStringList ringed(const BarTestEnv::Bar &b)
    {
        QStringList out;
        for (QQuickItem *i : b.all()) if (i->objectName() == QLatin1String("focusRing") && i->isVisible()) out << i->parentItem()->objectName();
        return out;
    }
    static bool enter(const BarTestEnv::Bar &b)
    {
        QVariant ok;
        QMetaObject::invokeMethod(b.bar, "enterStation", Q_RETURN_ARG(QVariant, ok));
        return ok.toBool();
    }
    void theBarByKeyboard()
    {
        auto b = m_env.load(footer(kFixed + ";" + kFull), 1600);
        QVERIFY(b.bar);
        if (!QTest::qWaitFor([&] { return b.win->isActive(); }, 2000)) QSKIP("Das Fenster ist hier nicht aktiv.");
        BarTestEnv::Told told(b.bar);
        const auto key = [&](Qt::Key k, Qt::KeyboardModifiers m = {}) { QTest::keyClick(b.win, k, m); return focusName(b); };
        QCOMPARE(ringed(b), QStringList{});
        QVERIFY(enter(b));
        QCOMPARE(focusName(b), QStringLiteral("sfOwnerWaits"));       // die erste Meldung
        QCOMPARE(ringed(b), QStringList{"sfOwnerWaits"});
        QCOMPARE(key(Qt::Key_Home), QStringLiteral("sfSession"));
        QCOMPARE(key(Qt::Key_Left), QStringLiteral("sfSession"));
        // → durch alles, auch die Auskünfte. An jedem Halt: Enter und Leertaste wie ein Klick, Menütaste und Umschalt+F10
        // wie ein Rechtsklick; der Fokus bleibt.
        const struct { const char *name; QStringList left, right; } stops[] = {
            {"sfSession", {"session"}, {}}, {"sfSessions", {}, {}}, {"sfOwnerWaits", {"overview"}, {}}, {"sfWaiting", {"nextWaiting"}, {}},
            {"sfErrors", {"nextError"}, {}}, {"sfStalled", {"nextStalled"}, {}}, {"sfInexact", {"restoreReport"}, {}}, {"sfGrid", {}, {}},
            {"sfMcp", {"mcpToggle"}, {"mcpSettings"}}, {"sfVault", {"vault"}, {"vault"}}, {"sfBroadcast", {"broadcastToggle"}, {}},
            {"sfDesign", {"themeToggle"}, {"appearance"}}};
        for (const auto &s : stops) {
            const QString name = QString::fromLatin1(s.name);
            QCOMPARE(focusName(b), name);
            QCOMPARE(ringed(b), QStringList{name});
            for (const Qt::Key k : {Qt::Key_Return, Qt::Key_Enter, Qt::Key_Space}) {
                QCOMPARE(key(k), name);
                QCOMPARE(told.take(), s.left);
            }
            QCOMPARE(key(Qt::Key_Menu), name);
            QCOMPARE(told.take(), s.right);
            QCOMPARE(key(Qt::Key_F10, Qt::ShiftModifier), name);
            QCOMPARE(told.take(), s.right);
            QCOMPARE(key(Qt::Key_F10), name);                         // ohne Umschalt gehört F10 nicht der Leiste
            QCOMPARE(told.take(), QStringList{});
            key(Qt::Key_Right);
        }
        QCOMPARE(focusName(b), QStringLiteral("sfMore"));
        QCOMPARE(key(Qt::Key_Right), QStringLiteral("sfMore"));
        QCOMPARE(key(Qt::Key_Left), QStringLiteral("sfDesign"));
        QCOMPARE(key(Qt::Key_End), QStringLiteral("sfMore"));
        // Ausgelöst wird beim Loslassen, und nur, was hier gedrückt wurde.
        key(Qt::Key_Home);
        QTest::keyPress(b.win, Qt::Key_Return);
        QCOMPARE(told.take(), QStringList{});
        key(Qt::Key_Right);
        QTest::keyRelease(b.win, Qt::Key_Return);
        QCOMPARE(told.take(), QStringList{});
        key(Qt::Key_Tab);
        key(Qt::Key_Backtab, Qt::ShiftModifier);
        QCOMPARE(told.take(), (QStringList{"station vor", "station zurück"}));
        key(Qt::Key_Escape);
        QCOMPARE(told.take(), QStringList{"session"});

        // Weicht die Anzeige mit dem Fokus ins Menü oder verschwindet sie, geht es am Mehr-Knopf weiter.
        for (const bool narrow : {true, false}) {
            QVERIFY(enter(b));
            if (narrow) { key(Qt::Key_End); QCOMPARE(key(Qt::Key_Left), QStringLiteral("sfDesign")); b.bar->setWidth(700); }
            else b.bar->setProperty("decisionCount", 0);
            QTRY_COMPARE(focusName(b), QStringLiteral("sfMore"));
            b.bar->setWidth(1600);
        }
        QCOMPARE(told.take(), QStringList{});
        // Ohne Meldung: die aktive Sitzung.
        for (const char *k : {"waitingCount", "errorCount", "stalledCount", "notExactCount"}) b.bar->setProperty(k, 0);
        QVERIFY(enter(b));
        QCOMPARE(focusName(b), QStringLiteral("sfSession"));
        // Schmal steht statt der Meldungen ihre Summe da.
        b.bar->setProperty("errorCount", 1);
        b.bar->setWidth(300);
        if (named(b, QStringLiteral("sfSummary"))->isVisible()) { QVERIFY(enter(b)); QCOMPARE(focusName(b), QStringLiteral("sfSummary")); }
        // Wird die Leiste ausgeblendet, gehört die Tastatur dem Terminal.
        told.take();
        b.bar->setProperty("visible", false);
        QTRY_COMPARE(told.log(), QStringList{"session"});
        told.take();
        QVERIFY(!enter(b));
    }

    // Das Mehr-Menü mit der Tastatur: Auskünfte sind ein Halt und tun nichts, → geht auf das Zahnrad, ← zurück.
    void theMenuByKeyboard()
    {
        auto b = m_env.load(footer(kFixed + ";" + kFull), 700);
        QVERIFY(b.bar);
        if (!QTest::qWaitFor([&] { return b.win->isActive(); }, 2000)) QSKIP("Das Fenster ist hier nicht aktiv.");
        BarTestEnv::Told told(b.bar);
        const auto key = [&](Qt::Key k) { QTest::keyClick(b.win, k); return focusName(b); };
        const auto opened = [&] { return QTest::qWaitFor([&] { return menuOf(b)->property("opened").toBool(); }); };
        const auto gone = [&] { return QTest::qWaitFor([&] { return !menuOf(b)->property("visible").toBool(); }); };
        QQuickItem *more = named(b, QStringLiteral("sfMore"));
        const auto spoken = [&] { return QAccessible::queryAccessibleInterface(more)->text(QAccessible::Name); };
        QVERIFY(enter(b));
        key(Qt::Key_End);
        QCOMPARE(spoken(), QStringLiteral("Alle Anzeigen, zu"));
        for (const Qt::Key k : {Qt::Key_Return, Qt::Key_Space}) {
            key(k);
            QVERIFY(opened());
            QCOMPARE(spoken(), QStringLiteral("Alle Anzeigen, offen"));
            QCOMPARE(focusName(b), QStringLiteral("row_session"));
            QCOMPARE(key(Qt::Key_End), QStringLiteral("row_scheme"));
            QCOMPARE(key(Qt::Key_Down), QStringLiteral("row_scheme"));
            QCOMPARE(key(Qt::Key_Home), QStringLiteral("row_session"));
            QCOMPARE(key(Qt::Key_Up), QStringLiteral("row_session"));
            key(Qt::Key_Escape);
            QVERIFY(gone());
            QTRY_COMPARE(focusName(b), QStringLiteral("sfMore"));
            QCOMPARE(told.take(), QStringList{});
        }
        key(Qt::Key_Return);
        QVERIFY(opened());
        while (focusName(b) != QLatin1String("row_sessions") && focusName(b) != QLatin1String("row_scheme")) key(Qt::Key_Down);
        for (const Qt::Key k : {Qt::Key_Return, Qt::Key_Enter, Qt::Key_Space}) QCOMPARE(key(k), QStringLiteral("row_sessions"));
        QVERIFY(menuOf(b)->property("opened").toBool());
        while (focusName(b) != QLatin1String("row_mcp") && focusName(b) != QLatin1String("row_scheme")) key(Qt::Key_Down);
        QCOMPARE(key(Qt::Key_Right), QStringLiteral("mcpGear"));
        QCOMPARE(QAccessible::queryAccessibleInterface(b.win->activeFocusItem())->text(QAccessible::Name), QStringLiteral("Einstellungen zum MCP-Server …"));
        QCOMPARE(key(Qt::Key_Right), QStringLiteral("mcpGear"));
        QCOMPARE(key(Qt::Key_Left), QStringLiteral("row_mcp"));
        key(Qt::Key_Right);
        QCOMPARE(key(Qt::Key_Down), QStringLiteral("row_vault"));
        QCOMPARE(key(Qt::Key_Up), QStringLiteral("row_mcp"));
        for (const Qt::Key k : {Qt::Key_Return, Qt::Key_Space}) {
            if (!menuOf(b)->property("visible").toBool()) {
                key(Qt::Key_Return);
                QVERIFY(opened());
                while (focusName(b) != QLatin1String("row_mcp") && focusName(b) != QLatin1String("row_scheme")) key(Qt::Key_Down);
            }
            key(Qt::Key_Right);
            key(k);
            QVERIFY(gone());
            QTRY_COMPARE(told.log(), QStringList{"mcpSettings"});
            told.take();
            QCOMPARE(focusName(b), QStringLiteral("sfMore"));
        }
    }

    // Weicht ein Halt, während ein anderes Fenster aktiv ist, löst Enter danach nichts Unsichtbares aus.
    void aStopGivesWayBehindAnotherWindow()
    {
        auto b = m_env.load(footer(kFixed + ";" + kFull), 1600);
        QVERIFY(b.bar);
        if (!QTest::qWaitFor([&] { return b.win->isActive(); }, 2000)) QSKIP("Das Fenster ist hier nicht aktiv.");
        BarTestEnv::Told told(b.bar);
        QVERIFY(enter(b));
        while (focusName(b) != QLatin1String("sfWaiting") && focusName(b) != QLatin1String("sfMore")) QTest::keyClick(b.win, Qt::Key_Right);
        QCOMPARE(focusName(b), QStringLiteral("sfWaiting"));
        {
            const auto other = BarTestEnv::takeFocusFrom(b.win);
            if (b.win->isActive()) QSKIP(BarTestEnv::kStays);
            b.bar->setProperty("waitingCount", 0);
            BarTestEnv::spin();
        }
        b.win->requestActivate();
        if (!QTest::qWaitForWindowActive(b.win)) QSKIP(BarTestEnv::kNotBack);
        QTRY_COMPARE(focusName(b), QStringLiteral("sfMore"));
        QCOMPARE(ringed(b), QStringList{"sfMore"});
        QCOMPARE(told.take(), QStringList{});
    }

    // Eine Taste, deren Loslassen woanders landete, ist vergessen; mit Strg oder Alt geschieht nichts, und nichts bleibt
    // gedrückt. Auch das Zahnrad handelt erst beim Loslassen.
    void aKeyCountsOnlyWhereItWentDown()
    {
        auto b = m_env.load(footer(kFixed + ";" + kFull), 1600);
        QVERIFY(b.bar);
        if (!QTest::qWaitFor([&] { return b.win->isActive(); }, 2000)) QSKIP("Das Fenster ist hier nicht aktiv.");
        BarTestEnv::Told told(b.bar);
        auto *terminal = b.win->findChild<QQuickItem *>(QStringLiteral("terminal"));
        QVERIFY(enter(b));
        for (const Qt::Key away : {Qt::Key_Escape, Qt::Key_Tab}) {
            BarTestEnv::press(b.win, Qt::Key_Return);
            QTest::keyClick(b.win, away);
            terminal->forceActiveFocus();
            BarTestEnv::release(b.win, Qt::Key_Return);
            QVERIFY(enter(b));
            told.take();
            BarTestEnv::release(b.win, Qt::Key_Return);     // das Enter, mit dem man sie über die Suche betritt
            QCOMPARE(told.take(), QStringList{});
        }
        // Esc und Tab vergessen sie auch, wenn die Tastatur dabei stehen bleibt (hier holt sie niemand ab).
        for (const Qt::Key away : {Qt::Key_Escape, Qt::Key_Tab}) {
            const QString stop = focusName(b);
            BarTestEnv::press(b.win, Qt::Key_Return);
            QTest::keyClick(b.win, away);
            QCOMPARE(focusName(b), stop);
            told.take();
            BarTestEnv::release(b.win, Qt::Key_Return);
            QCOMPARE(told.take(), QStringList{});
        }
        // Ohne Esc und Tab fort, etwa weil ein Dialog die Tastatur nahm: Auch das Betreten vergisst die Taste.
        BarTestEnv::press(b.win, Qt::Key_Return);
        terminal->forceActiveFocus();
        QVERIFY(enter(b));
        told.take();
        BarTestEnv::release(b.win, Qt::Key_Return);
        QCOMPARE(told.take(), QStringList{});
        for (const Qt::KeyboardModifier m : {Qt::ControlModifier, Qt::AltModifier, Qt::MetaModifier})
            for (const Qt::Key k : {Qt::Key_Space, Qt::Key_Return}) {
                BarTestEnv::press(b.win, k, m);
                BarTestEnv::release(b.win, k, m);
                BarTestEnv::press(b.win, k);
                BarTestEnv::release(b.win, k, m);
                QCOMPARE(told.take(), QStringList{});
            }
        QTest::keyClick(b.win, Qt::Key_End);
        QTest::keyClick(b.win, Qt::Key_Return);
        QTRY_VERIFY(menuOf(b)->property("opened").toBool());
        while (focusName(b) != QLatin1String("row_mcp") && focusName(b) != QLatin1String("row_scheme")) QTest::keyClick(b.win, Qt::Key_Down);
        QTest::keyClick(b.win, Qt::Key_Right);
        QCOMPARE(focusName(b), QStringLiteral("mcpGear"));
        for (const Qt::Key k : {Qt::Key_Return, Qt::Key_Enter, Qt::Key_Space}) {
            BarTestEnv::press(b.win, k, Qt::ControlModifier);
            BarTestEnv::release(b.win, k, Qt::ControlModifier);
            BarTestEnv::press(b.win, k);
            QTest::keyClick(b.win, Qt::Key_Left);
            QTest::keyClick(b.win, Qt::Key_Right);
            QCOMPARE(focusName(b), QStringLiteral("mcpGear"));
            BarTestEnv::release(b.win, k);                  // dazwischen woanders gewesen
            QVERIFY2(menuOf(b)->property("opened").toBool(), qPrintable(QString::number(k)));
        }
        QCOMPARE(told.take(), QStringList{});
        BarTestEnv::press(b.win, Qt::Key_Return);
        QVERIFY(menuOf(b)->property("opened").toBool());
        BarTestEnv::release(b.win, Qt::Key_Return);
        QTRY_VERIFY(!menuOf(b)->property("visible").toBool());
        QTRY_COMPARE(told.log(), QStringList{"mcpSettings"});
    }

    // Gedrückt, dann ein anderes Fenster und zurück: Das Loslassen gehört nicht mehr dazu.
    void aKeyIsForgottenBehindAnotherWindow()
    {
        auto b = m_env.load(footer(kFixed + ";" + kFull), 1600);
        QVERIFY(b.bar);
        if (!QTest::qWaitFor([&] { return b.win->isActive(); }, 2000)) QSKIP("Das Fenster ist hier nicht aktiv.");
        BarTestEnv::Told told(b.bar);
        QVERIFY(enter(b));
        const QString stop = focusName(b);
        BarTestEnv::press(b.win, Qt::Key_Return);
        { const auto other = BarTestEnv::takeFocusFrom(b.win); if (b.win->isActive()) QSKIP(BarTestEnv::kStays); }
        b.win->requestActivate();
        if (!QTest::qWaitForWindowActive(b.win)) QSKIP(BarTestEnv::kNotBack);
        QTRY_COMPARE(focusName(b), stop);
        BarTestEnv::release(b.win, Qt::Key_Return);
        QCOMPARE(told.take(), QStringList{});
        QTest::keyClick(b.win, Qt::Key_Return);
        QCOMPARE(told.take().size(), 1);
    }

    // Die Maus setzt die Zeile beim Überfahren: Auch von dort geht es weiter.
    void theMenuMovesOnFromAHoveredRow()
    {
        auto b = m_env.load(footer(kFixed + ";" + kFull), 700);
        QVERIFY(b.bar);
        if (!QTest::qWaitFor([&] { return b.win->isActive(); }, 2000)) QSKIP("Das Fenster ist hier nicht aktiv.");
        for (int round = 0; round < 3; ++round) {               // auch wieder geöffnet, auf derselben Zeile
            QMetaObject::invokeMethod(menuOf(b), "toggle", Q_ARG(QVariant, round == 0));
            QTRY_VERIFY(menuOf(b)->property("opened").toBool());
            settle(b);
            QQuickItem *r = row(b, QStringLiteral("broadcast"));
            QVERIFY(r);
            r->setProperty("hoverEnabled", true);               // unter macOS offscreen sonst aus
            const QPoint at = r->mapToScene(QPointF(r->width() / 2, r->height() / 2)).toPoint();
            QTest::mouseMove(b.win, at - QPoint(3, 0));
            QTest::mouseMove(b.win, at);
            QTRY_COMPARE(focusName(b), QStringLiteral("row_broadcast"));
            if (round == 2) break;
            QTest::mouseMove(b.win, QPoint(2, 2));
            QTest::keyClick(b.win, Qt::Key_Escape);
            QTRY_VERIFY(!menuOf(b)->property("visible").toBool());
            QCOMPARE(menuOf(b)->property("currentIndex").toInt(), -1);     // Qt setzt ihn zurück; darauf baut BarMenu._row
        }
        b.bar->setProperty("locked", true);
        QTRY_COMPARE(focusName(b), QStringLiteral("row_design"));
        QTest::mouseMove(b.win, QPoint(2, 2));
        QTest::keyClick(b.win, Qt::Key_Escape);
        QTRY_VERIFY(!menuOf(b)->property("visible").toBool());
    }

    // Wird eine Zeile gesperrt oder verschwindet sie, während die Tastatur darauf steht, geht es an der nächsten weiter.
    void theMenuMovesOnWhenARowGoes()
    {
        auto b = m_env.load(footer(kFixed + ";" + kFull), 700);
        QVERIFY(b.bar);
        if (!QTest::qWaitFor([&] { return b.win->isActive(); }, 2000)) QSKIP("Das Fenster ist hier nicht aktiv.");
        QMetaObject::invokeMethod(menuOf(b), "toggle", Q_ARG(QVariant, true));
        QTRY_VERIFY(menuOf(b)->property("opened").toBool());
        while (focusName(b) != QLatin1String("row_waiting") && focusName(b) != QLatin1String("row_scheme")) QTest::keyClick(b.win, Qt::Key_Down);
        b.bar->setProperty("waitingCount", 0);
        QTRY_COMPARE(focusName(b), QStringLiteral("row_errors"));
        while (focusName(b) != QLatin1String("row_broadcast") && focusName(b) != QLatin1String("row_scheme")) QTest::keyClick(b.win, Qt::Key_Down);
        b.bar->setProperty("locked", true);
        QTRY_COMPARE(focusName(b), QStringLiteral("row_design"));
        QTest::keyClick(b.win, Qt::Key_Up);
        QCOMPARE(focusName(b), QStringLiteral("row_vault"));
        QTest::keyClick(b.win, Qt::Key_Escape);
        QTRY_COMPARE(focusName(b), QStringLiteral("sfMore"));
    }

    // Was das Vorleseprogramm erfährt: ein Name an jedem Halt, „angehakt“ nur an Schaltern.
    void everyStopSaysWhatItIs()
    {
        QTranslator en;
        QVERIFY(en.load(QStringLiteral(QTMUX_EN_QM)));
        const auto back = qScopeGuard([&] { QCoreApplication::removeTranslator(&en); });
        for (const bool english : {false, true}) {
            if (english) QVERIFY(QCoreApplication::installTranslator(&en));
            for (const QByteArray &props : {kFull, QByteArray("activeSid: -1")})
                for (const int w : {1600, 300}) {
                    auto b = m_env.load(footer(kFixed + ";" + props), w);
                    QVERIFY(b.bar);
                    QVERIFY(BarTestEnv::stops(b).size() >= 2);
                    QCOMPARE(BarTestEnv::silentStops(b), QString());
                }
        }
        QCoreApplication::removeTranslator(&en);
        auto b = m_env.load(footer(kFixed + ";" + kFull), 1600);
        const auto state = [&](const char *name) {
            const QAccessible::State s = QAccessible::queryAccessibleInterface(named(b, QString::fromLatin1(name)))->state();
            return QStringLiteral("%1%2").arg(s.checkable ? u"schaltbar " : u"").arg(s.checked ? u"an" : u"aus");
        };
        for (const char *f : {"sfSession", "sfWaiting", "sfVault", "sfDesign", "sfMore"}) QCOMPARE(state(f), QStringLiteral("aus"));
        QCOMPARE(state("sfBroadcast"), QStringLiteral("schaltbar an"));
        QCOMPARE(state("sfMcp"), QStringLiteral("schaltbar an"));
        b.bar->setProperty("mcpListening", false);
        QCOMPARE(state("sfMcp"), QStringLiteral("schaltbar aus"));
        b.bar->setProperty("locked", true);     // bei offener Übersicht nur Auskunft
        QCOMPARE(state("sfBroadcast"), QStringLiteral("aus"));
        const auto session = [&] { return QAccessible::queryAccessibleInterface(named(b, QStringLiteral("sfSession")))->text(QAccessible::Name); };
        QVERIFY2(session().contains(QLatin1String("Verzeichnis /home/demo")), qPrintable(session()));
        b.bar->setProperty("activePath", QString());
        QVERIFY2(!session().contains(QLatin1String("Verzeichnis")) && session().startsWith(QLatin1String("Aktive Sitzung #3, Kalibrierung")), qPrintable(session()));
    }

    // Die Ansage kommt an der Schnittstelle des Vorleseprogramms an, höflich.
    void theAnnouncementReachesTheInterface()
    {
        static QStringList heard;
        heard.clear();
        const bool was = QAccessible::isActive();
        QAccessible::setActive(true);
        const auto before = QAccessible::installUpdateHandler([](QAccessibleEvent *e) {
            if (e->type() != QAccessible::Announcement) return;
            const auto *a = static_cast<QAccessibleAnnouncementEvent *>(e);
            heard << (a->politeness() == QAccessible::AnnouncementPoliteness::Polite ? QStringLiteral("höflich: ") : QStringLiteral("dringend: ")) + a->message();
        });
        const auto back = qScopeGuard([&] { QAccessible::installUpdateHandler(before); QAccessible::setActive(was); });
        auto b = m_env.load(footer(kFixed + "; waitingCount: 1; announces: true"), 1600);
        QVERIFY(b.bar);
        QCOMPARE(heard, QStringList{});
        b.bar->setProperty("waitingCount", 2);
        QCOMPARE(heard, QStringList{"höflich: 2 Sitzungen warten auf Eingabe"});
    }

    // Vorgelesen, wenn eine Zahl steigt: höflich, höchstens alle fünf Sekunden, nicht beim Sinken, nicht beim Start,
    // nicht bei verborgener Leiste.
    void risesAreAnnounced()
    {
        auto b = m_env.load(footer(kFixed + "; waitingCount: 1"), 1600);
        QVERIFY(b.bar);
        QSignalSpy spy(b.bar, SIGNAL(announced(QString)));
        QVERIFY(spy.isValid());
        const auto take = [&] { QStringList out; while (!spy.isEmpty()) out << spy.takeFirst().at(0).toString(); return out; };
        b.bar->setProperty("waitingCount", 2);              // noch nicht freigegeben: das Wiederherstellen
        b.bar->setProperty("announces", true);
        QCOMPARE(take(), QStringList{});
        b.bar->setProperty("waitingCount", 1);              // sinkt
        QCOMPARE(take(), QStringList{});
        QElapsedTimer since;
        since.start();
        b.bar->setProperty("waitingCount", 3);
        QCOMPARE(take(), QStringList{"3 Sitzungen warten auf Eingabe"});
        b.bar->setProperty("errorCount", 1);                // binnen fünf Sekunden: kommt danach, nicht dazwischen
        QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 9000);
        QVERIFY2(since.elapsed() >= 4900, qPrintable(QString::number(since.elapsed())));
        QCOMPARE(take(), QStringList{"1 Sitzung meldet einen Fehler"});
        b.bar->setProperty("visible", false);
        b.bar->setProperty("errorCount", 4);
        b.bar->setProperty("visible", true);
        QTest::qWait(5300);                                 // länger als die Sperre: Es kommt auch nicht verspätet
        QCOMPARE(take(), QStringList{});
        b.bar->setProperty("decisionCount", 1);
        QCOMPARE(take(), QStringList{"1 Entscheidung wartet auf Sie"});
    }

    // Die Pfeiltasten halten auf jeder Zeile, die zu sehen ist, und nur dort.
    void arrowsStopAtEveryVisibleRow()
    {
        auto b = m_env.load(footer(kFixed + ";" + kFull), 700);
        QVERIFY(b.bar);
        const auto walk = [&] {
            QStringList keys;
            QMetaObject::invokeMethod(menuOf(b), "toggle", Q_ARG(QVariant, true));
            if (!QTest::qWaitFor([&] { return menuOf(b)->property("opened").toBool(); })) return keys;
            settle(b);
            for (int i = 0; i < menuOf(b)->property("count").toInt() + 2; ++i) {
                QQuickItem *r = row(b, menuOf(b)->property("currentIndex").toInt());
                const QString key = !r ? QStringLiteral("nichts") : r->isVisible() ? r->property("key").toString() : QStringLiteral("unsichtbar");
                if (keys.isEmpty() || keys.last() != key) keys << key;
                QTest::keyClick(b.win, Qt::Key_Down);
            }
            QTest::keyClick(b.win, Qt::Key_Escape);
            if (!QTest::qWaitFor([&] { return !menuOf(b)->property("visible").toBool(); })) keys << QStringLiteral("offen");
            return keys;
        };
        const QStringList rest{"sessions", "grid", "encoding", "mcp", "vault", "broadcast", "design", "scheme"};
        QCOMPARE(walk(), (QStringList{"session", "ownerWaits", "waiting", "errors", "stalled", "inexact"} + rest));
        for (const char *k : {"decisionCount", "waitingCount", "errorCount", "notExactCount"}) b.bar->setProperty(k, 0);
        QCOMPARE(walk(), (QStringList{"session", "stalled"} + rest));
        b.bar->setProperty("stalledCount", 0);
        QCOMPARE(walk(), QStringList{"session"} + rest);
        b.bar->setProperty("waitingCount", 2);          // kommt wieder
        QCOMPARE(walk(), (QStringList{"session", "waiting"} + rest));
    }

    // Die Zahl aller Meldungen öffnet das Menü; in einem niedrigen Fenster bleibt es darin und rollt.
    void theSumOpensTheMenuInALowWindow()
    {
        auto b = m_env.load(footer(kFixed + ";" + kFull), 300);
        QVERIFY(b.bar);
        b.win->setHeight(240);
        QTRY_COMPARE(b.bar->mapToScene({}).y(), 214.0);
        QQuickItem *sum = named(b, QStringLiteral("sfSummary"));
        QVERIFY(sum && sum->isVisible());
        b.click(sum);
        QTRY_VERIFY(menuOf(b)->property("opened").toBool());
        settle(b);
        auto *content = menuOf(b)->property("contentItem").value<QQuickItem *>();
        QVERIFY(content->property("contentHeight").toReal() > content->height());
        QVERIFY(content->property("interactive").toBool());
        QVERIFY(content->mapToScene({}).y() >= 0 && content->mapToScene(QPointF(0, content->height())).y() <= 214);
        // Die markierte Zeile rollt mit.
        const auto shown = [&] {
            QQuickItem *r = row(b, menuOf(b)->property("currentIndex").toInt());
            const QRectF at = r ? r->mapRectToItem(content, QRectF(0, 0, r->width(), r->height())) : QRectF(0, -99, 1, 1);
            return at.top() >= -0.5 && at.bottom() <= content->height() + 0.5;
        };
        QTest::keyClick(b.win, Qt::Key_Down);
        for (const auto key : {Qt::Key_Down, Qt::Key_Up})
            for (int i = 0; i < 12; ++i) {
                QTest::keyClick(b.win, key);
                settle(b);
                QTRY_VERIFY(shown());
            }
    }

    void namesAndTooltips()
    {
        auto b = m_env.load(footer(kFixed + ";" + kFull + "; activeStateText: function() { return \"arbeitet\" }"), 1600);
        QVERIFY(b.bar);
        const auto text = [&](const char *key, const char *what) { return named(b, fieldName(QString::fromLatin1(key)))->property(what).toString(); };
        const QMap<QString, QString> tips{
            {"session", "Kalibrierung Temperaturfühler  #3\n/home/demo/projekte/messgeraet/firmware/kalibrierung/temperaturfuehler\nKlick: Tastatur ins Terminal"},
            {"sessions", "12 Sitzungen insgesamt"}, {"ownerWaits", "1 Entscheidung wartet auf Sie\nKlick: Übersicht öffnen"},
            {"waiting", "2 Sitzungen warten auf Eingabe\nKlick: zur nächsten wechseln"},
            {"errors", "1 Sitzung meldet einen Fehler\nKlick: zur nächsten wechseln"}, {"stalled", "1 Sitzung steht still\nKlick: zur nächsten wechseln"},
            {"inexact", "2 Agenten sind nicht mit ihrem Gespräch zurück\nKlick: Liste zeigen"}, {"summary", "7 Meldungen\nKlick: alle zeigen"},
            {"grid", "Terminal 120 Spalten, 40 Zeilen, UTF-8"},
            {"mcp", "MCP-Server aus dem Netz erreichbar, Port 7345\nAnfragen an 192.0.2.7:7345 brauchen ein Token.\n"
                    "Klick: ein- oder ausschalten · Rechtsklick: Einstellungen"},
            {"vault", "Vault offen\nKlick: Vault verwalten"}, {"broadcast", "Broadcast an, Eingabe geht an alle Sitzungen\nKlick: ein- oder ausschalten"},
            {"design", "Design Hell, Farbschema QTmux Hell\nKlick: Design umschalten · Rechtsklick: Erscheinungsbild"}, {"more", "Alle Anzeigen"}};
        for (const int w : {1600, 700, 300}) {          // in jeder Form gleich
            b.bar->setWidth(w);
            for (auto it = tips.cbegin(); it != tips.cend(); ++it) {
                const QByteArray key = it.key().toUtf8();
                QCOMPARE(text(key, "tip"), it.value());
                if (key == "session")
                    QCOMPARE(text(key, "name"), QStringLiteral("Aktive Sitzung #3, Kalibrierung Temperaturfühler, arbeitet, Verzeichnis %1")
                                                    .arg(b.bar->property("activePath").toString()));
                else
                    QVERIFY2(!text(key, "name").isEmpty() && it.value().startsWith(text(key, "name")), key);
            }
        }
    }

    // Mit der Schrift des Rechners (und in `_wide` mit breiten Zeichen): Nichts ragt hinaus, nichts liegt übereinander,
    // und kein Wort eines Felds ist breiter als das Feld.
    void nothingSticksOut_data()
    {
        QTest::addColumn<QString>("lang");
        QTest::addColumn<bool>("dark");
        for (const char *l : {"de", "en"})
            for (const bool d : {false, true}) QTest::addRow("%s-%s", l, d ? "dunkel" : "hell") << QString::fromLatin1(l) << d;
    }
    void nothingSticksOut()
    {
        QFETCH(QString, lang);
        QFETCH(bool, dark);
        QTranslator en;
        QVERIFY(en.load(QStringLiteral(QTMUX_EN_QM)));
        if (lang == u"en") QCoreApplication::installTranslator(&en);
        auto b = m_env.load(footer(kFull), 1400);
        QVERIFY(b.bar);
        QObject *theme = b.engine->singletonInstance<QObject *>("QTmux", "Theme");
        QVERIFY(theme && theme->setProperty("dark", dark));
        QCOMPARE(b.with("label", lang == u"en" ? QStringLiteral("Waiting for you: 1") : QStringLiteral("Wartet auf Sie: 1")) != nullptr
                     || b.bar->property("step").toInt() >= OwnerWaitsIcon, true);
        for (const int w : {1400, 1100, 900, 720}) {
            b.win->setWidth(w);
            QTRY_COMPARE(b.bar->width(), qreal(w));
            settle(b);
            qreal right = 0;
            QQuickItem *session = named(b, QStringLiteral("sfSession"));
            QList<QQuickItem *> fields{session};
            for (const QString &k : b.bar->property("keys").toStringList())
                if (QQuickItem *f = named(b, fieldName(k)); f->isVisible()) fields << f;
            fields << named(b, QStringLiteral("sfMore"));
            for (QQuickItem *f : std::as_const(fields)) {
                const QByteArray at = f->objectName().toUtf8() + " bei " + QByteArray::number(w);
                const qreal x = f->mapToItem(b.bar, QPointF(0, 0)).x();
                QVERIFY2(x >= right, at);
                right = x + f->width();
                QVERIFY2(right <= w, at);
                for (QQuickItem *t : f->findChildren<QQuickItem *>())
                    if (t->isVisible() && t->inherits("QQuickText")) {
                        const QRectF r = t->mapRectToItem(f, QRectF(0, 0, t->width(), t->height()));
                        QVERIFY2(r.left() >= -0.5 && r.right() <= f->width() + 0.5, at + " Text " + QByteArray::number(r.right()));
                        if (f != session) QVERIFY2(!t->property("truncated").toBool(), at);
                    }
            }
            b.click(fields.last());
            QTRY_VERIFY(menuOf(b)->property("opened").toBool());
            auto *content = menuOf(b)->property("contentItem").value<QQuickItem *>();
            QVERIFY(content->mapToScene({}).x() >= 0 && content->mapToScene(QPointF(content->width(), 0)).x() <= w);
            for (int i = 0; i < menuOf(b)->property("count").toInt(); ++i)
                for (QQuickItem *t : row(b, i)->findChildren<QQuickItem *>())
                    if (t->isVisible() && t->inherits("QQuickText"))
                        QVERIFY(t->mapToItem(content, QPointF(t->width(), 0)).x() <= content->width() - 9.5);
            QVERIFY(QMetaObject::invokeMethod(menuOf(b), "close"));
            QTRY_VERIFY(!menuOf(b)->property("visible").toBool());
        }
    }

    // Ein Sprachwechsel misst neu: derselbe Plan wie in einer Leiste, die gleich in der Sprache entstand.
    void anotherLanguageMeasuresAgain()
    {
        auto b = m_env.load(footer(kFixed + ";" + kFull), 900);
        QVERIFY(b.bar);
        const QVariantMap german = b.bar->property("plan").toMap();
        QTranslator en;
        QVERIFY(en.load(QStringLiteral(QTMUX_EN_QM)));
        QCoreApplication::installTranslator(&en);
        const auto off = qScopeGuard([&] { QCoreApplication::removeTranslator(&en); });
        b.engine->retranslate();
        auto fresh = m_env.load(footer(kFixed + ";" + kFull), 900);
        QVERIFY(fresh.bar);
        QCOMPARE(b.bar->property("plan").toMap(), fresh.bar->property("plan").toMap());
        QVERIFY(b.bar->property("plan").toMap() != german);
        QVERIFY(named(b, QStringLiteral("sfDesign"))->property("name").toString().startsWith(QStringLiteral("Theme light, ")));
        for (const char *k : {"decisionCount", "waitingCount", "errorCount", "stalledCount", "notExactCount"}) b.bar->setProperty(k, 0);
        b.bar->setProperty("errorCount", 1);
        QCOMPARE(named(b, QStringLiteral("sfSummary"))->property("name").toString(), QStringLiteral("1 message"));
        b.bar->setProperty("errorCount", 2);
        QCOMPARE(named(b, QStringLiteral("sfSummary"))->property("name").toString(), QStringLiteral("2 messages"));
    }

    void englishTexts()
    {
        QCOMPARE(BarTestEnv::english("StatusBar", "keine Session"), QStringLiteral("no session"));
        QCOMPARE(BarTestEnv::english("StatusBar", "Vault zu"), QStringLiteral("Vault locked"));
        QCOMPARE(BarTestEnv::english("StatusBar", "Wartet auf Sie: %1"), QStringLiteral("Waiting for you: %1"));
        QCOMPARE(BarTestEnv::english("StatusMenu", "Stehen still"), QStringLiteral("Stalled"));
    }
};

int main(int argc, char **argv)
{
    QTEST_SET_MAIN_SOURCE_PATH
    QGuiApplication app(argc, argv);
    qtmux_test::applyWideFontIfAsked();
    tst_statusbarqml t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_statusbarqml.moc"
