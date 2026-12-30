// QTMUX-221: Rückfrage vor dem Schließen, am ECHTEN Main.qml. Je Fall ein eigener Programmstart. Aufbau: Fenster 0 mit einem
// Pane, Fenster 1 (vorn) mit zwei Panes. Die Shell ist das Testprogramm selbst; sie zählt als laufendes Programm, bis ein Fall
// etwas anderes vorgibt (`idle`).
#include "DialogSettled.h"
#include "SceneStill.h"
#include "Session.h"
#include "Theme.h"
#include "UiTestEnv.h"
#include "UnseenMain.h"
#include "UpdateQuit.h"
#include "VtScreen.h"
#include "Window.h"

#include <QQmlExpression>
#include <QTimer>
#include <QtQml/QQmlExtensionPlugin>

Q_IMPORT_QML_PLUGIN(QTmuxPlugin)

using namespace qtmux;

namespace {
QQuickItem *itemNamed(QQuickItem *root, const QString &name, bool visibleOnly = false)
{
    if (!root) return nullptr;
    if (root->objectName() == name && (!visibleOnly || root->isVisible())) return root;
    for (QQuickItem *c : root->childItems())
        if (QQuickItem *hit = itemNamed(c, name, visibleOnly)) return hit;
    return nullptr;
}
void itemsNamed(QQuickItem *root, const QString &name, QList<QQuickItem *> *out)
{
    if (!root) return;
    if (root->objectName() == name && root->isVisible()) *out << root;
    for (QQuickItem *c : root->childItems()) itemsNamed(c, name, out);
}
QPoint centre(QQuickItem *i) { return i->mapToScene(QPointF(i->width() / 2, i->height() / 2)).toPoint(); }
} // namespace

class TestCloseAsk : public QObject {
    Q_OBJECT
    UnseenMain m_main;
    QObject *m_ask = nullptr, *m_quit = nullptr;
    SessionModel *m_sessions = nullptr;
    WindowModel *m_windows = nullptr;

    QVariant js(const QString &code) const
    {
        QQmlExpression e(qmlContext(m_main.win), m_main.win, code);
        const QVariant v = e.evaluate();
        if (e.hasError()) qWarning().noquote() << code << e.error().toString();
        return v;
    }
    void start(bool confirmQuit, const QVariant &confirmClose, const QString &lang = QStringLiteral("de"))
    {
        m_main.stop();
        {
            // Jeder Fall beginnt wie ein erster Start: Was der vorige gespeichert hat, soll nicht mitreden.
            QSettings s;
            const QVariant shell = s.value(QStringLiteral("window/defaultShellProgram"));
            s.clear();
            s.setValue(QStringLiteral("window/defaultShellProgram"), shell);
            s.setValue(QStringLiteral("window/restoreSessionMode"), 0);
            s.setValue(QStringLiteral("window/confirmQuit"), confirmQuit);
            if (confirmClose.isValid()) s.setValue(QStringLiteral("window/confirmClose"), confirmClose);
        }
        m_main.start(lang);
        if (QTest::currentTestFailed()) return;
        m_ask = m_main.named("closeAskDialog");
        m_quit = m_main.named("quitConfirmDialog");
        m_sessions = m_main.win->findChild<SessionModel *>();
        m_windows = m_main.win->findChild<WindowModel *>();
        QVERIFY(m_ask && m_quit && m_sessions && m_windows);
        m_main.win->resize(1000, 700);
        m_main.win->show();
        QVERIFY(QTest::qWaitForWindowExposed(m_main.win));
        QVERIFY2(QTest::qWaitFor([&] { return m_sessions->count() == 1 && m_windows->count() == 1; }), qPrintable(QStringLiteral("Sitzungen %1, Fenster %2, Modus %3").arg(m_sessions->count()).arg(m_windows->count()).arg(m_main.win->property("restoreSessionMode").toInt())));
    }
    void twoWindows()
    {
        js(QStringLiteral("newSession(true)"));
        js(QStringLiteral("splitPane(Qt.Horizontal, true)"));
        QTRY_VERIFY(m_windows->count() == 2 && js(QStringLiteral("paneCount")).toInt() == 2 && m_sessions->count() == 3);
    }
    QList<int> sids() const
    {
        QList<int> out;
        for (Session *s : m_sessions->sessions()) out << s->id();
        std::sort(out.begin(), out.end());
        return out;
    }
    QList<int> sidsOfWindow(int row) const { return m_windows->windowAt(row) ? static_cast<qtmux::Window *>(m_windows->windowAt(row))->sessionIds() : QList<int>(); }
    int idOfWindow(int row) const { return static_cast<qtmux::Window *>(m_windows->windowAt(row))->id(); }
    /// Ein Titel, der bleibt: Was das Programm der Sitzung meldet, gilt sonst danach. ConPTY meldet den ersten irgendwann
    /// nach dem Start (Lauf 52007106949). Der nachgestellte späte Titel gehört dazu.
    static void entitle(Session *s, const QString &title)
    {
        disconnect(s->screen(), &VtScreen::titleChanged, s, nullptr);
        s->setTitle(title);
        s->screen()->inputWrite("\x1b]0;spaet.exe\x07");
    }
    Session *session(int sid) const { return m_sessions->sessionById(sid); }
    void idle() { for (Session *s : m_sessions->sessions()) s->setPresenceProbeForTest(Foreground::Shell, false); }
    /// Was die Rückfrage je Sitzung über das Laufende weiß, für eine rote Zeile.
    QString works() const { return js(QStringLiteral("closeAskDialog.now.rows.map(r => r.work).join()")).toString(); }
    bool asking() const { return m_ask->property("visible").toBool(); }
    bool quitting() const { return m_quit->property("visible").toBool(); }
    bool opened() const { return QTest::qWaitFor([&] { return m_ask->property("opened").toBool(); }); }
    bool gone() const { return QTest::qWaitFor([&] { return !asking(); }); }
    QQuickItem *part(const char *name) const { return itemNamed(m_ask->property("contentItem").value<QQuickItem *>(), QString::fromLatin1(name)); }
    QString title() const { return m_ask->property("title").toString(); }
    QStringList texts(const char *name) const
    {
        QList<QQuickItem *> items;
        itemsNamed(m_ask->property("contentItem").value<QQuickItem *>(), QString::fromLatin1(name), &items);
        QStringList out;
        for (QQuickItem *i : items) out << i->property("text").toString();
        return out;
    }
    QList<int> listed() const
    {
        QList<int> out;
        for (const QString &t : texts("closeAskName")) out << t.mid(1, t.indexOf(QLatin1Char(' ')) - 1).toInt();
        std::sort(out.begin(), out.end());
        return out;
    }
    /// Taste und Zustand für eine rote Zeile.
    QString state(Qt::Key key) const
    {
        const QQuickItem *f = m_main.win->activeFocusItem();
        return QStringLiteral("Taste 0x%1; offen %2, Sperre %3, Fenster aktiv %4, Fokus %5 (Fokusring %6, Grund %7), gedrückt %8, Zeilen %9, Knopfreihe %10, revision %11, message „%12“")
            .arg(key, 0, 16).arg(asking()).arg(m_ask->property("settling").toBool()).arg(m_main.win->isActive())
            .arg(!f ? QStringLiteral("keiner") : f->objectName().isEmpty() ? QString::fromLatin1(f->metaObject()->className()) : f->objectName())
            .arg(f && f->property("visualFocus").toBool()).arg(f ? f->property("focusReason").toInt() : -1).arg(f && f->property("pressed").toBool())
            .arg(texts("closeAskName").join(QLatin1Char('|')), m_ask->property("buttonLines").toString(), m_ask->property("revision").toString(), m_ask->property("message").toString());
    }
    void click(QQuickItem *i) { QTest::mouseClick(m_main.win, Qt::LeftButton, {}, centre(i)); }
    void agree()
    {
        QVERIFY(dialogsSettled(m_ask) && sceneStill(m_main.win));
        QVERIFY(part("closeAskConfirm")->isEnabled());
        click(part("closeAskConfirm"));
    }
    // Ein Weg des Menschen, wie er ihn geht.
    void go(const QString &way)
    {
        QQuickItem *scene = m_main.win->contentItem();
        const auto palette = [&](const char *name) {
            const QVariant hit = js(QStringLiteral("(function(){ const c = paletteCommands().filter(c => c.title === '%1'); if (c.length !== 1) return false; c[0].run(); return true })()").arg(QString::fromUtf8(name)));
            QVERIFY2(hit.toBool(), name);
        };
        const auto key = [&](const char *action) {
            const QKeySequence seq(HotkeyRegistry::instance()->bindings().value(QString::fromLatin1(action)).toString());
            QVERIFY2(!seq.isEmpty(), action);
            QTest::keySequence(m_main.win, seq);
        };
        if (way == u"tile-x") {
            QQuickItem *x = nullptr;
            QTRY_VERIFY((x = itemNamed(scene, QStringLiteral("tileClose"), true)));   // sichtbar nur an der vorderen Kachel
            QVERIFY(sceneStill(m_main.win));
            click(x);
        } else if (way == u"tile-menu") {
            QObject *menu = m_main.named("windowMenu");
            menu->setProperty("windowId", idOfWindow(1));
            int hits = 0;
            for (int i = 0; i < menu->property("count").toInt(); ++i) {
                QQuickItem *item = nullptr;
                QMetaObject::invokeMethod(menu, "itemAt", qReturnArg(item), i);
                if (item && item->property("text").toString() == QStringLiteral("Fenster schließen")) { ++hits; QMetaObject::invokeMethod(item, "triggered"); }
            }
            QCOMPARE(hits, 1);
        } else if (way == u"header") {
            QQuickItem *b = nullptr;
            QTRY_VERIFY((b = itemNamed(scene, QStringLiteral("tbCloseSession"), true)));
            QVERIFY(sceneStill(m_main.win));
            click(b);
        } else if (way == u"pane-x") {
            QList<QQuickItem *> all;
            QVERIFY(QTest::qWaitFor([&] { all.clear(); itemsNamed(scene, QStringLiteral("paneClose"), &all); return all.size() == 2; }));
            QVERIFY(sceneStill(m_main.win));
            click(all.at(1));
        } else if (way == u"menu-session") QMetaObject::invokeMethod(m_main.named("actCloseSession"), "trigger");
        else if (way == u"menu-pane") QMetaObject::invokeMethod(m_main.named("actClosePane"), "trigger");
        else if (way == u"key-session") key("actCloseSession");
        else if (way == u"key-pane") key("actClosePane");
        else if (way == u"palette-session") palette("Session schließen");
        else if (way == u"palette-pane") palette("Pane schließen");
        else QFAIL("unbekannter Weg");
    }

private slots:
    void initTestCase()
    {
        QGuiApplication::setQuitOnLastWindowClosed(false);
        m_main.prepare(QStringLiteral("QTmux-closeask"));
    }
    void cleanup() { m_main.stop(); }

    // Ohne Antwort läuft alles weiter, mit „Abbrechen“ auch, mit Zustimmung ist genau das Gemeinte zu.
    void everyWayAsks_data()
    {
        QTest::addColumn<bool>("window");
        QTest::addColumn<bool>("keys");
        for (const char *w : {"tile-x", "tile-menu"}) QTest::newRow(w) << true << false;
        for (const char *w : {"pane-x", "header", "menu-session", "menu-pane", "palette-session", "palette-pane"}) QTest::newRow(w) << false << false;
        for (const char *w : {"key-session", "key-pane"}) QTest::newRow(w) << false << true;
    }
    void everyWayAsks()
    {
        QFETCH(bool, window);
        QFETCH(bool, keys);
        const QString way = QString::fromLatin1(QTest::currentDataTag());
        start(true, {});   // Vorgaben: Beides fragt
        twoWindows();
        if (keys) NEEDS_ACTIVE_WINDOW(m_main.win);
        const QList<int> all = sids(), front = sidsOfWindow(1);
        go(way);
        QVERIFY(opened());
        QVERIFY(!quitting());
        QCOMPARE(title(), window ? QStringLiteral("Fenster schließen?") : QStringLiteral("Pane schließen?"));
        QCOMPARE(part("closeAskConfirm")->property("text").toString(), window ? QStringLiteral("Fenster schließen") : QStringLiteral("Pane schließen"));
        const QList<int> meant = listed();
        if (window) QCOMPARE(meant, front);
        else QVERIFY(meant.size() == 1 && front.contains(meant.first()));
        QCOMPARE(sids(), all);
        QVERIFY(sceneStill(m_main.win));
        click(part("closeAskCancel"));
        QVERIFY(gone());
        QCOMPARE(sids(), all);

        go(way);
        QVERIFY(opened());
        QCOMPARE(listed(), meant);
        agree();
        QVERIFY(gone());
        QList<int> left = all;
        for (int s : meant) left.removeOne(s);
        QTRY_COMPARE(sids(), left);
        QCOMPARE(m_windows->count(), window ? 1 : 2);
        QVERIFY(m_main.win->isVisible() && !quitting());
    }

    // Menüleiste und Terminal-Kontextmenü hängen an denselben zwei Aktionen, die oben ausgelöst werden.
    void theMenusUseTheTwoActions()
    {
        QFile f(QStringLiteral(QTMUX_SOURCE_DIR "/qml/Main.qml"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QString text = QString::fromUtf8(f.readAll());
        QCOMPARE(text.count(QStringLiteral("action: actClosePane;")), 2);
        QCOMPARE(text.count(QStringLiteral("action: actCloseSession;")), 1);
    }

    // Direkt nach dem Öffnen schließt keine Taste und kein zweiter Klick etwas.
    void nothingClosesByAccident()
    {
        start(true, {});
        twoWindows();
        NEEDS_ACTIVE_WINDOW(m_main.win);
        const QList<int> all = sids();
        QObject *lock = m_ask->property("settleLock").value<QObject *>();
        QVERIFY(lock && lock->property("interval").toInt() >= 500);
        const QVariant was = lock->property("interval");
        lock->setProperty("interval", 60000);   // alle vier Tasten fallen in die Sperre, auch auf einem langsamen Rechner
        for (const auto k : {Qt::Key_Return, Qt::Key_Enter, Qt::Key_Space, Qt::Key_Escape}) {
            go(QStringLiteral("tile-x"));
            // Erst wenn er gezeichnet ist: Das erste Layout rückt die Knopfreihe, und eine eben gedrückte Leertaste verfällt.
            QVERIFY2(opened() && sceneStill(m_main.win), qPrintable(state(k)));
            QVERIFY2(m_ask->property("settling").toBool(), qPrintable(state(k)));
            QCOMPARE(m_main.win->activeFocusItem(), part("closeAskCancel"));
            const QString before = state(k);
            QTest::keyClick(m_main.win, k);
            QVERIFY2(gone(), qPrintable(QStringLiteral("vorher %1\nnachher %2").arg(before, state(k))));
            QCOMPARE(sids(), all);
        }
        lock->setProperty("interval", was);
        // Gehaltenes Kürzel: Wiederholungen treffen auf den offenen Dialog, und danach steht genau einer da.
        const QKeySequence seq(HotkeyRegistry::instance()->bindings().value(QStringLiteral("actCloseSession")).toString());
        const Qt::Key key = seq[0].key();
        const Qt::KeyboardModifiers mods = seq[0].keyboardModifiers();
        for (int i = 0; i < 25; ++i) { QTest::simulateEvent(m_main.win, true, key, mods, {}, i > 0); if (i % 8 == 0) QTest::qWait(20); }
        QTest::simulateEvent(m_main.win, false, key, mods, {}, false);
        QVERIFY(opened());
        QTest::qWait(700);   // über die Sperrzeit hinaus
        QVERIFY(asking());
        QCOMPARE(sids(), all);
        QTest::keyClick(m_main.win, Qt::Key_Escape);
        QVERIFY(gone());

        // Gehaltenes Enter
        go(QStringLiteral("tile-x"));
        QVERIFY(opened());
        for (int i = 0; i < 10; ++i) QTest::simulateEvent(m_main.win, true, Qt::Key_Return, Qt::NoModifier, QStringLiteral("\r"), true);
        QCOMPARE(sids(), all);
        if (asking()) QTest::keyClick(m_main.win, Qt::Key_Escape);
        QVERIFY(gone());

        // Doppelklick auf das „×“: Der zweite Klick fällt daneben …
        QQuickItem *x = itemNamed(m_main.win->contentItem(), QStringLiteral("tileClose"), true);
        QVERIFY(x && sceneStill(m_main.win));
        const QPoint at = centre(x);
        QTest::mouseClick(m_main.win, Qt::LeftButton, {}, at);
        QTest::mouseClick(m_main.win, Qt::LeftButton, {}, at);
        QVERIFY(opened());
        QCOMPARE(sids(), all);
        // … oder genau auf „Fenster schließen“.
        QMetaObject::invokeMethod(m_ask, "settle");
        lock->setProperty("interval", 60000);   // sonst entschiede das Tempo des Rechners
        QVERIFY(sceneStill(m_main.win));
        click(part("closeAskConfirm"));
        QVERIFY(asking());
        QCOMPARE(sids(), all);
    }

    // Was in der Sperre verfällt, macht den Dialog nicht taub: Dieselbe Taste wirkt danach, Escape immer.
    // Verfallen kann die Leertaste, wenn die Knopfreihe zwischen Druck und Loslassen rückt (so beim ersten Layout nach dem
    // Öffnen) oder sich der Inhalt ändert, und Enter, wenn das Fenster kurz nicht vorn war und kein Fokusring mehr da ist.
    void aDroppedKeyLeavesNothingDeaf()
    {
        start(true, {});
        twoWindows();
        NEEDS_ACTIVE_WINDOW(m_main.win);
        const QList<int> all = sids();
        QObject *lock = m_ask->property("settleLock").value<QObject *>();
        QVERIFY(lock);
        const QVariant was = lock->property("interval");
        const auto open = [&] {
            lock->setProperty("interval", 60000);   // die Sperre läuft, bis der Fall sie beendet
            go(QStringLiteral("tile-x"));
            return opened() && sceneStill(m_main.win) && m_ask->property("settling").toBool() && m_main.win->activeFocusItem() == part("closeAskCancel");
        };
        const auto unlock = [&] {
            lock->setProperty("interval", 1);
            return QTest::qWaitFor([&] { return !m_ask->property("settling").toBool(); });
        };
        const auto drop = [&](Qt::Key k, const char *how) {
            if (k == Qt::Key_Space) {
                QTest::keyPress(m_main.win, k);
                if (!part("closeAskCancel")->property("pressed").toBool()) return false;
                if (qstrcmp(how, "Knopfreihe") == 0) QMetaObject::invokeMethod(m_ask, "lock", Q_ARG(QVariant, true));
                else QMetaObject::invokeMethod(m_ask, "settle");
                QTest::keyRelease(m_main.win, k);
            } else {
                QWindow other;
                other.resize(50, 50);
                other.show();
                other.requestActivate();
                if (!QTest::qWaitForWindowActive(&other, 3000)) return false;
                other.close();
                m_main.win->requestActivate();
                if (!QTest::qWaitForWindowActive(m_main.win, 3000) || !sceneStill(m_main.win)) return false;
                if (part("closeAskCancel")->property("visualFocus").toBool()) return false;
                QTest::keyClick(m_main.win, k);
            }
            QTest::qWait(50);
            return asking() && sids() == all;
        };
        const QList<std::pair<Qt::Key, const char *>> cases{{Qt::Key_Space, "Knopfreihe"}, {Qt::Key_Space, "Inhalt"}, {Qt::Key_Return, "Fenster"}, {Qt::Key_Enter, "Fenster"}};
        for (const auto &[k, how] : cases) {
            for (const Qt::Key next : {k, Qt::Key_Escape}) {
                const auto told = [&](const char *when) { return qPrintable(QStringLiteral("%1, %2, danach %3: %4").arg(state(k), QString::fromUtf8(how)).arg(next, 0, 16).arg(QString::fromUtf8(when))); };
                QVERIFY2(open(), told("öffnen"));
                QVERIFY2(drop(k, how), told("verfallen"));
                QVERIFY2(unlock(), told("Sperre"));
                QTest::keyClick(m_main.win, next);
                QVERIFY2(gone(), told("nach der Sperre"));
                QCOMPARE(sids(), all);
            }
            // Escape wirkt auch schon in der Sperre.
            QVERIFY2(open() && drop(k, how) && m_ask->property("settling").toBool(), qPrintable(state(k)));
            QTest::keyClick(m_main.win, Qt::Key_Escape);
            QVERIFY2(gone(), qPrintable(state(Qt::Key_Escape)));
            QCOMPARE(sids(), all);
        }
        lock->setProperty("interval", was);
    }

    // Letztes Fenster: jede Verbindung der beiden Einstellungen, immer höchstens EINE Rückfrage.
    void theLastWindow_data()
    {
        QTest::addColumn<bool>("confirmQuit");
        QTest::addColumn<int>("confirmClose");
        QTest::addColumn<bool>("busy");
        QTest::addColumn<QString>("way");
        for (const char *way : {"tile-x", "menu-session"})
            for (bool q : {true, false})
                for (int c : {0, 1, 2})
                    for (bool b : {true, false})
                        QTest::addRow("%s, Beenden %s, Schließen %d, %s", way, q ? "fragt" : "fragt nicht", c, b ? "läuft" : "leer") << q << c << b << QString::fromLatin1(way);
    }
    void theLastWindow()
    {
        QFETCH(bool, confirmQuit);
        QFETCH(int, confirmClose);
        QFETCH(bool, busy);
        QFETCH(QString, way);
        start(confirmQuit, confirmClose);
        if (!busy) idle();
        go(way);
        if (confirmQuit) {
            QTRY_VERIFY(m_quit->property("opened").toBool());
            QVERIFY(!asking() && m_main.win->isVisible());
            QCOMPARE(m_sessions->count(), 1);
            QMetaObject::invokeMethod(m_quit, "accept");
        } else if (confirmClose == 0 || (confirmClose == 1 && busy)) {
            QVERIFY(opened());
            QVERIFY(!quitting() && m_main.win->isVisible());
            QCOMPARE(title(), QStringLiteral("QTmux beenden?"));
            QCOMPARE(part("closeAskConfirm")->property("text").toString(), QStringLiteral("QTmux beenden"));
            QMetaObject::invokeMethod(m_ask, "close");
            QVERIFY(gone());
            QVERIFY(m_main.win->isVisible());
            go(way);
            QVERIFY(opened());
            agree();
        }
        QTRY_VERIFY(!m_main.win->isVisible());
        QVERIFY(!asking() && !quitting());
    }

    // „Nur wenn etwas läuft“ und „Nie“ abseits des letzten Fensters.
    void theSettingDecides()
    {
        start(true, 1);
        twoWindows();
        go(QStringLiteral("menu-pane"));
        QVERIFY(opened());
        QMetaObject::invokeMethod(m_ask, "close");
        QVERIFY(gone());
        idle();
        go(QStringLiteral("menu-pane"));
        QTRY_COMPARE(m_sessions->count(), 2);
        QVERIFY(!asking());
        m_main.win->setProperty("confirmClose", 2);   // wirkt sofort
        session(sidsOfWindow(1).first())->setPresenceProbeForTest(Foreground::Other, true);
        go(QStringLiteral("tile-x"));
        QTRY_COMPARE(m_windows->count(), 1);
        QVERIFY(!asking() && !quitting());
    }
    void anUnknownValueMeansAlways_data()
    {
        QTest::addColumn<QVariant>("stored");
        QTest::addColumn<int>("mode");
        QTest::newRow("7") << QVariant(7) << 0;
        QTest::newRow("-1") << QVariant(-1) << 0;
        QTest::newRow("Wort") << QVariant(QStringLiteral("nie")) << 0;
        QTest::newRow("leer") << QVariant(QString()) << 0;
        QTest::newRow("Text 1") << QVariant(QStringLiteral("1")) << 1;
        QTest::newRow("Text 2") << QVariant(QStringLiteral("2")) << 2;
    }
    void anUnknownValueMeansAlways()
    {
        QFETCH(QVariant, stored);
        QFETCH(int, mode);
        start(true, stored);
        QCOMPARE(m_main.win->property("closeAskMode").toInt(), mode);
        // Derselbe Wert aus einer importierten Datei, und das Zurücksetzen.
        m_main.win->setProperty("confirmClose", 1);
        QSettings().setValue(QStringLiteral("window/confirmClose"), stored);
        js(QStringLiteral("applySettingValue('window/confirmClose')"));
        QCOMPARE(m_main.win->property("closeAskMode").toInt(), mode);
        QSettings().remove(QStringLiteral("window/confirmClose"));
        js(QStringLiteral("applySettingValue('window/confirmClose')"));
        QCOMPARE(m_main.win->property("closeAskMode").toInt(), 0);
    }
    void thePaletteSetsIt()
    {
        start(true, {});
        const QStringList names{QStringLiteral("immer"), QStringLiteral("nur wenn etwas läuft"), QStringLiteral("nie")};
        for (int want : {1, 2, 0}) {
            js(QStringLiteral("paletteCommands().find(c => c.title === 'Vor dem Schließen nachfragen: %1').run()").arg(names.at(want)));
            QCOMPARE(m_main.win->property("closeAskMode").toInt(), want);
        }
    }

    // Die Wahl auf der Seite „Allgemein“, mit der Maus und in beiden Sprachen.
    void thePageSetsIt_data()
    {
        QTest::addColumn<QString>("lang");
        QTest::newRow("de") << QStringLiteral("de");
        QTest::newRow("en") << QStringLiteral("en");
    }
    void thePageSetsIt()
    {
        QFETCH(QString, lang);
        start(true, {}, lang);
        qmlEngine(m_main.win)->singletonInstance<Theme *>("QTmux", "Theme")->setMode(Theme::Light);
        auto *prefs = qobject_cast<QQuickWindow *>(m_main.named("prefs"));
        QVERIFY(prefs && QMetaObject::invokeMethod(prefs, "open", Q_ARG(QVariant, QStringLiteral("allgemein")), Q_ARG(QVariant, QString())));
        QVERIFY(QTest::qWaitForWindowExposed(prefs) && sceneStill(prefs));
        if (const QString d = qEnvironmentVariable("QTMUX_CLOSE_SHOT_DIR"); !d.isEmpty()) QVERIFY(prefs->grabWindow().save(d + QStringLiteral("/general-%1.png").arg(lang)));
        QQuickItem *choice = itemNamed(prefs->contentItem(), QStringLiteral("confirmCloseChoice"), true);
        QVERIFY(choice);
        const QRectF at = choice->mapRectToScene(QRectF(0, 0, choice->width(), choice->height()));
        QVERIFY(QRectF(QPointF(), QSizeF(prefs->size())).contains(at));
        for (int want : {2, 1, 0}) {
            const qreal x = want == 0 ? 12 : want == 1 ? at.width() / 2 : at.width() - 12;
            QTest::mouseClick(prefs, Qt::LeftButton, {}, (at.topLeft() + QPointF(x, at.height() / 2)).toPoint());
            QCOMPARE(m_main.win->property("closeAskMode").toInt(), want);
            QCOMPARE(choice->property("currentIndex").toInt(), want);
        }
        prefs->close();
    }

    // --- Ausnahmen ---
    void anEndedProgramIsNotAskedFor()
    {
        start(true, 0);
        js(QStringLiteral("openWindowWithSession(sessions.createSerialSession('gibt-es-nicht', 9600), '')"));
        QTRY_COMPARE(m_windows->count(), 2);
        QCOMPARE(session(sidsOfWindow(1).first())->state(), BackendState::Error);
        go(QStringLiteral("tile-x"));
        QTRY_COMPARE(m_windows->count(), 1);
        QVERIFY(!asking() && !quitting());
    }
    void mcpClosesWithoutAsking()
    {
        start(true, 0);
        twoWindows();
        QObject *mcp = m_main.named("mcp");
        QVERIFY(mcp);
        QVERIFY(QMetaObject::invokeMethod(mcp, "closePaneRequested", Q_ARG(int, -1)));
        QTRY_COMPARE(m_sessions->count(), 2);
        QVERIFY(!asking());
        QVERIFY(QMetaObject::invokeMethod(mcp, "closeWindowRequested", Q_ARG(int, idOfWindow(1))));
        QTRY_COMPARE(m_windows->count(), 1);
        QVERIFY(!asking());
        // close_session schließt am Modell (McpServer.cpp).
        js(QStringLiteral("newSession(true)"));
        QTRY_COMPARE(m_windows->count(), 2);
        m_sessions->closeSession(m_sessions->rowForId(sidsOfWindow(1).first()));
        QTRY_COMPARE(m_windows->count(), 1);
        QVERIFY(!asking() && !quitting());
    }
    void updatingClosesWithoutAsking_data()
    {
        QTest::addColumn<bool>("open");
        QTest::newRow("sonst nichts offen") << false;
        QTest::newRow("Rückfrage offen") << true;
    }
    void updatingClosesWithoutAsking()
    {
        QFETCH(bool, open);
        start(true, 0);
        twoWindows();
        if (open) { go(QStringLiteral("tile-x")); QVERIFY(opened()); }
        QVERIFY(quitForUpdate(*qobject_cast<QQmlApplicationEngine *>(qmlEngine(m_main.win))));
        QVERIFY(!m_main.win->isVisible());
        QVERIFY(!quitting() && asking() == open);   // mit dem Fenster ist auch eine offene Rückfrage fort
        QCoreApplication::processEvents();   // das nachgereichte quit() trifft hier keine Ereignisschleife
    }
    // SIGTERM und SIGINT enden in QCoreApplication::quit() (main.cpp).
    void aSignalEndsWithoutThisQuestion()
    {
        start(false, 0);
        twoWindows();
        bool asked = false;
        QTimer::singleShot(0, qApp, [] { QCoreApplication::quit(); });
        QTimer late;
        late.setSingleShot(true);
        connect(&late, &QTimer::timeout, qApp, [&] { asked = asking(); QCoreApplication::exit(7); });
        late.start(5000);
        QCOMPARE(QCoreApplication::exec(), 0);
        QVERIFY(!asked && !asking());
    }
    // Beenden bei offener Rückfrage: Es bleibt eine.
    void quittingReplacesTheQuestion()
    {
        start(true, 0);
        twoWindows();
        go(QStringLiteral("tile-x"));
        QVERIFY(opened());
        m_main.win->close();
        QTRY_VERIFY(m_quit->property("opened").toBool());
        QVERIFY(gone());
        QCOMPARE(m_sessions->count(), 3);
        // Und umgekehrt öffnet kein Weg die Rückfrage dahinter.
        go(QStringLiteral("menu-session"));
        QVERIFY(!asking());
        QCOMPARE(m_sessions->count(), 3);
    }

    // --- Es ändert sich etwas, während gefragt wird ---
    void theSessionEnds()
    {
        start(true, 0);
        twoWindows();
        go(QStringLiteral("menu-pane"));
        QVERIFY(opened());
        const int meant = listed().first();
        const QList<int> rest = [&] { QList<int> l = sids(); l.removeOne(meant); return l; }();
        session(meant)->write("exit\r");
        QVERIFY(gone());
        QTRY_COMPARE(sids(), rest);
        QTest::qWait(100);
        QCOMPARE(sids(), rest);
    }
    void theWindowGoesAway()
    {
        start(true, 0);
        twoWindows();
        js(QStringLiteral("newSession(true)"));
        QTRY_COMPARE(m_windows->count(), 3);
        go(QStringLiteral("tile-menu"));   // Fenster 1
        QVERIFY(opened());
        const QList<int> meant = listed();
        // Über MCP geschlossen; die Antwort, die gerade unterwegs ist, trifft nicht das Fenster, das nachrückt.
        QVERIFY(dialogsSettled(m_ask));
        QVERIFY(QMetaObject::invokeMethod(m_main.named("mcp"), "closeWindowRequested", Q_ARG(int, idOfWindow(1))));
        const QList<int> rest = sids();
        QCOMPARE(rest.size(), 2);
        QMetaObject::invokeMethod(m_ask, "confirm");
        QVERIFY(gone());
        QTest::qWait(50);
        QCOMPARE(sids(), rest);
        for (int s : meant) QVERIFY(!rest.contains(s));
    }
    void aPaneIsAdded()
    {
        start(true, 0);
        twoWindows();
        go(QStringLiteral("tile-x"));
        QVERIFY(opened());
        QCOMPARE(listed().size(), 2);
        QVERIFY(dialogsSettled(m_ask));
        js(QStringLiteral("splitPane(Qt.Vertical, false)"));
        QCOMPARE(m_sessions->count(), 4);
        QMetaObject::invokeMethod(m_ask, "confirm");   // bevor der Dialog von selbst nachzieht
        QCOMPARE(m_sessions->count(), 4);
        QVERIFY(asking());
        QCOMPARE(listed(), [&] { QList<int> l = sidsOfWindow(1); std::sort(l.begin(), l.end()); return l; }());
        QCOMPARE(listed().size(), 3);
        QVERIFY(part("closeAskMessage")->isVisible());
        QVERIFY(m_ask->property("settling").toBool());
        // Ohne Zutun zieht er ebenso nach.
        js(QStringLiteral("splitPane(Qt.Vertical, false)"));
        QTRY_COMPARE(listed().size(), 4);
        const QString before = works();
        agree();
        QTRY_VERIFY2(m_sessions->count() == 1, qPrintable(QStringLiteral("%1 Sitzungen, Arbeit %2 -> %3; %4").arg(m_sessions->count()).arg(before, works(), state(Qt::Key_unknown))));
        QCOMPARE(m_windows->count(), 1);
    }
    // Gleich nach dem Start ist oft noch nicht feststellbar, was läuft. Das gilt schon als laufend: Zeigt sich dann, dass etwas
    // läuft, ist nichts schlimmer geworden, und der Klick gilt (unter Last blieb das Fenster sonst offen). Aus „nichts läuft“ schon.
    void unknownTurnsBusy_data()
    {
        QTest::addColumn<int>("before");
        QTest::addColumn<bool>("closes");
        QTest::newRow("nicht feststellbar") << int(Foreground::Unknown) << true;
        QTest::newRow("am Prompt") << int(Foreground::Shell) << false;
    }
    void unknownTurnsBusy()
    {
        QFETCH(int, before);
        QFETCH(bool, closes);
        start(true, 0);
        twoWindows();
        const auto all = [&](Foreground f) { for (Session *s : m_sessions->sessions()) s->setPresenceProbeForTest(f, false); };
        all(Foreground(before));
        go(QStringLiteral("tile-x"));
        QVERIFY(opened());
        QVERIFY(dialogsSettled(m_ask));
        all(Foreground::Other);
        QMetaObject::invokeMethod(m_ask, "confirm");
        QCOMPARE(m_sessions->count(), closes ? 1 : 3);
        QCOMPARE(asking(), !closes);
    }
    // Ein Pane war gemeint und stand allein: Kommt eines dazu, schließt nur noch das gemeinte.
    void aPaneJoinsTheOnlyOne()
    {
        start(true, 0);
        twoWindows();
        js(QStringLiteral("newSession(true)"));
        QTRY_COMPARE(m_windows->count(), 3);
        go(QStringLiteral("menu-session"));
        QVERIFY(opened());
        QCOMPARE(title(), QStringLiteral("Fenster schließen?"));
        const int meant = listed().first();
        js(QStringLiteral("splitPane(Qt.Vertical, true)"));
        QTRY_COMPARE(title(), QStringLiteral("Pane schließen?"));
        QCOMPARE(listed(), QList<int>{meant});
        const int before = m_sessions->count();
        agree();
        QTRY_COMPARE(m_sessions->count(), before - 1);
        QVERIFY(!sids().contains(meant));
        QCOMPARE(m_windows->count(), 3);
    }
    void theOrderChanges()
    {
        start(true, 0);
        twoWindows();
        go(QStringLiteral("tile-x"));
        QVERIFY(opened());
        const QList<int> meant = listed();
        const int id = idOfWindow(1);
        js(QStringLiteral("windows.moveWindow(1, 0)"));
        QCOMPARE(idOfWindow(0), id);
        agree();
        QTRY_COMPARE(m_windows->count(), 1);
        for (int s : meant) QVERIFY(!sids().contains(s));
        QCOMPARE(m_sessions->count(), 1);
    }
    // Das gemeinte Pane, auch wenn inzwischen ein anderes Fenster vorn ist oder ein anderes Pane aktiv.
    void anotherWindowComesToTheFront()
    {
        start(true, 0);
        twoWindows();
        go(QStringLiteral("menu-pane"));
        QVERIFY(opened());
        const int meant = listed().first();
        js(QStringLiteral("loadWindow(%1)").arg(idOfWindow(0)));
        QTRY_COMPARE(js(QStringLiteral("activeWindowId")).toInt(), idOfWindow(0));
        agree();
        QTRY_COMPARE(m_sessions->count(), 2);
        QVERIFY(!sids().contains(meant));
        QCOMPARE(m_windows->count(), 2);
        QCOMPARE(sidsOfWindow(1).size(), 1);
    }
    // Die übrigen Fenster verschwinden: Jetzt beendete die Antwort QTmux. Das steht erst da, und es fragt danach nichts mehr.
    void itBecomesTheLastWindow()
    {
        start(true, 0);
        twoWindows();
        go(QStringLiteral("tile-x"));
        QVERIFY(opened());
        QVERIFY(dialogsSettled(m_ask));
        m_sessions->closeSession(0);
        QTRY_COMPARE(m_windows->count(), 1);
        QMetaObject::invokeMethod(m_ask, "confirm");
        QVERIFY(asking() && m_main.win->isVisible());
        QCOMPARE(title(), QStringLiteral("QTmux beenden?"));
        agree();
        QTRY_VERIFY(!m_main.win->isVisible());
        QVERIFY(!quitting());
    }
    // Ein Titel, der laufend wechselt, sperrt den Knopf nicht; ein Agent, der erst jetzt startet, zeigt sich vorher.
    void onlyWhatMattersStopsTheAnswer()
    {
        start(true, 0);
        twoWindows();
        idle();
        go(QStringLiteral("menu-pane"));
        QVERIFY(opened());
        QVERIFY(dialogsSettled(m_ask));
        Session *s = session(listed().first());
        for (int i = 0; i < 5; ++i) { s->setTitle(QStringLiteral("Schritt %1").arg(i)); s->setPresenceProbeForTest(Foreground::Shell, false); QCoreApplication::processEvents(); }
        QVERIFY(!m_ask->property("settling").toBool());
        s->setProgramAgent(QStringLiteral("claude"));
        QMetaObject::invokeMethod(m_ask, "confirm");
        QVERIFY(asking());
        QCOMPARE(m_sessions->count(), 3);
        QVERIFY2(texts("closeAskDetail").join(u'|').contains(QStringLiteral("Agent: Claude")), qPrintable(texts("closeAskDetail").join(u'|')));
        agree();
        QTRY_COMPARE(m_sessions->count(), 2);
    }

    // Bekommt die Sitzung bei offener Rückfrage eine Rolle oder einen Auftrag, muss der Mensch das erst sehen.
    void aNewRoleOrTaskStopsTheAnswer_data()
    {
        QTest::addColumn<bool>("task");
        QTest::newRow("Rolle") << false;
        QTest::newRow("Auftrag") << true;
    }
    void aNewRoleOrTaskStopsTheAnswer()
    {
        using namespace hierarchy;
        QFETCH(bool, task);
        start(true, 0);
        twoWindows();
        idle();
        HierarchyStore *store = HierarchyStore::instance();
        const auto tidy = qScopeGuard([&] { store->removeProject(QStringLiteral("p")); });
        QVERIFY(store->upsertProject({.id = QStringLiteral("p"), .name = QStringLiteral("Wetter")}));
        Session *lead = m_sessions->sessions().first(), *worker = session(js(QStringLiteral("findLeaf(activePaneId).leaf.sessionId")).toInt());
        QVERIFY(worker && worker != lead);
        QVERIFY(store->setMembership({lead->uid(), {NodeKind::Project, QStringLiteral("p")}, Role::Coordinator}));
        const auto join = [&] { return store->setMembership({worker->uid(), {NodeKind::Project, QStringLiteral("p")}, Role::Worker}); };
        // Beim Auftrag läuft schon etwas: Sonst hielte schon der Wechsel von „frei“ auf „beschäftigt“ die Antwort an.
        if (task) { QVERIFY(join()); worker->setPresenceProbeForTest(Foreground::Other, false); }
        go(QStringLiteral("menu-pane"));
        QVERIFY(opened());
        QVERIFY(dialogsSettled(m_ask));
        QCOMPARE(listed(), QList<int>{worker->id()});
        if (task) QVERIFY(TaskBookStore::instance()->assign(store->hierarchy(), roleaccess::Caller::session(lead->uid()), worker->uid(), QStringLiteral("Messwerte"), {}).ok);
        else QVERIFY(join());
        QMetaObject::invokeMethod(m_ask, "confirm");
        QVERIFY(asking());
        QCOMPARE(m_sessions->count(), 3);
        QVERIFY(part("closeAskMessage")->isVisible());
        const QString now = texts("closeAskDetail").join(u'|');
        QVERIFY2(now.contains(task ? QStringLiteral("Offener Auftrag: ") : QStringLiteral("Rolle: Worker in Wetter")), qPrintable(now));
        agree();
        QTRY_COMPARE(m_sessions->count(), 2);
    }
    // „Nur wenn etwas läuft“: Ein offener Auftrag zählt, auch wenn die Shell am Prompt wartet.
    void anOpenTaskCounts_data()
    {
        QTest::addColumn<bool>("task");
        QTest::newRow("mit Auftrag") << true;
        QTest::newRow("nur die Rolle") << false;
    }
    void anOpenTaskCounts()
    {
        using namespace hierarchy;
        QFETCH(bool, task);
        start(true, 1);
        twoWindows();
        idle();
        HierarchyStore *store = HierarchyStore::instance();
        const auto tidy = qScopeGuard([&] { store->removeProject(QStringLiteral("p")); });
        QVERIFY(store->upsertProject({.id = QStringLiteral("p"), .name = QStringLiteral("Wetter")}));
        Session *lead = m_sessions->sessions().first(), *worker = session(js(QStringLiteral("findLeaf(activePaneId).leaf.sessionId")).toInt());
        QVERIFY(worker && worker != lead);
        QVERIFY(store->setMembership({lead->uid(), {NodeKind::Project, QStringLiteral("p")}, Role::Coordinator}));
        QVERIFY(store->setMembership({worker->uid(), {NodeKind::Project, QStringLiteral("p")}, Role::Worker}));
        if (task) QVERIFY(TaskBookStore::instance()->assign(store->hierarchy(), roleaccess::Caller::session(lead->uid()), worker->uid(), QStringLiteral("Messwerte"), {}).ok);
        go(QStringLiteral("menu-pane"));
        if (task) {
            QVERIFY(opened());
            QCOMPARE(m_sessions->count(), 3);
        } else {
            QTRY_COMPARE(m_sessions->count(), 2);
            QVERIFY(!asking());
        }
    }

    // --- Was dasteht ---
    void itSaysWhatIsLost()
    {
        using namespace hierarchy;
        start(true, 0);
        twoWindows();
        const QList<int> two = sidsOfWindow(1);
        Session *lead = m_sessions->sessions().first(), *worker = session(two.at(0)), *plain = session(two.at(1));
        HierarchyStore *store = HierarchyStore::instance();
        QVERIFY(store->upsertProject({.id = QStringLiteral("p"), .name = QStringLiteral("Wetter <b>")}));
        QVERIFY(store->setMembership({lead->uid(), {NodeKind::Project, QStringLiteral("p")}, Role::Coordinator}));
        QVERIFY(store->setMembership({worker->uid(), {NodeKind::Project, QStringLiteral("p")}, Role::Worker}));
        const auto made = TaskBookStore::instance()->assign(store->hierarchy(), roleaccess::Caller::session(lead->uid()), worker->uid(), QStringLiteral("Messwerte <img src=x> %1 prüfen"), {});
        QVERIFY(made.ok);
        const auto tidy = qScopeGuard([&] { store->removeProject(QStringLiteral("p")); });
        worker->setProgramAgent(QStringLiteral("claude"));
        plain->setPresenceProbeForTest(Foreground::Shell, false);
        entitle(plain, QStringLiteral("<img src=x>\n") + QChar(0x202e) + QString(500, u'x'));

        go(QStringLiteral("tile-x"));
        QVERIFY(opened());
        QCOMPARE(listed(), [&] { QList<int> l = two; std::sort(l.begin(), l.end()); return l; }());
        const QString all = texts("closeAskDetail").join(u'\n');
        for (const char *want : {"Agent: Claude", "Rolle: Worker in Wetter <b>", "Offener Auftrag: ", "Messwerte <img src=x> %1 prüfen", "Es läuft kein Programm"})
            QVERIFY2(all.contains(QString::fromUtf8(want)), qPrintable(QString::fromUtf8(want) + QStringLiteral(" fehlt in\n") + all));
        for (const QString &name : texts("closeAskName")) {
            QVERIFY(name.size() <= 130);
            QVERIFY(!name.contains(QChar(0x202e)) && !name.contains(u'\n'));
        }
        QVERIFY2(texts("closeAskName").join(u'\n').contains(QStringLiteral("<img src=x>")), qPrintable(texts("closeAskName").join(u'\n')));
        QList<QQuickItem *> items;
        for (const char *n : {"closeAskName", "closeAskDetail"}) itemsNamed(m_ask->property("contentItem").value<QQuickItem *>(), QString::fromLatin1(n), &items);
        for (QQuickItem *i : items) QCOMPARE(i->property("textFormat").toInt(), int(Qt::PlainText));
    }
    void everyKindHasItsSentence_data()
    {
        QTest::addColumn<QVariantMap>("row");
        QTest::addColumn<QString>("want");
        const auto r = [](const char *work, const char *kind, const char *agent, const char *program) {
            return QVariantMap{{"work", QString::fromLatin1(work)}, {"kind", QString::fromLatin1(kind)}, {"agent", QString::fromLatin1(agent)}, {"program", QString::fromLatin1(program)}};
        };
        QTest::newRow("Programm") << r("busy", "shell", "", "make") << QStringLiteral("Läuft: make");
        QTest::newRow("Agent") << r("busy", "shell", "Codex", "node") << QStringLiteral("Agent: Codex");
        QTest::newRow("SSH mit Agent") << r("busy", "ssh", "Codex", "") << QStringLiteral("Agent: Codex · SSH-Verbindung");
        QTest::newRow("seriell") << r("busy", "serial", "", "") << QStringLiteral("Serielle Verbindung");
        QTest::newRow("Plugin") << r("busy", "plugin", "", "") << QStringLiteral("Verbindung eines Plugins");
        QTest::newRow("leer") << r("idle", "shell", "", "") << QStringLiteral("Es läuft kein Programm");
        QTest::newRow("unbekannt") << r("unknown", "shell", "", "") << QStringLiteral("Nicht feststellbar, ob etwas läuft");
        QTest::newRow("beendet") << r("ended", "shell", "", "") << QStringLiteral("Programm beendet");
    }
    void everyKindHasItsSentence()
    {
        QFETCH(QVariantMap, row);
        QFETCH(QString, want);
        start(true, 0);
        QVariant said;
        QVERIFY(QMetaObject::invokeMethod(m_ask, "runs", qReturnArg(said), QVariant(row)));
        QCOMPARE(said.toString(), want);
    }

    // Bilder: QTMUX_CLOSE_SHOT_DIR=<Ordner>. Geprüft wird immer: Dialog ganz im Fenster, Knöpfe sichtbar, nichts abgeschnitten.
    void itFits_data()
    {
        QTest::addColumn<bool>("dark");
        QTest::addColumn<QString>("lang");
        QTest::addColumn<int>("panes");
        QTest::addColumn<bool>("least");
        for (bool dark : {false, true})
            for (const char *lang : {"de", "en"})
                for (int panes : {1, 14})
                    for (bool least : {false, true})
                        QTest::addRow("%s-%s-%d-%s", dark ? "dunkel" : "hell", lang, panes, least ? "klein" : "normal") << dark << QString::fromLatin1(lang) << panes << least;
    }
    void itFits()
    {
        QFETCH(bool, dark);
        QFETCH(QString, lang);
        QFETCH(int, panes);
        QFETCH(bool, least);
        start(true, 0, lang);
        auto *theme = qmlEngine(m_main.win)->singletonInstance<Theme *>("QTmux", "Theme");
        QVERIFY(theme);
        theme->setMode(dark ? Theme::Dark : Theme::Light);
        js(QStringLiteral("newSession(true)"));
        for (int i = 1; i < panes; ++i) js(QStringLiteral("splitPane(%1, true)").arg(i % 2 ? "Qt.Horizontal" : "Qt.Vertical"));
        QTRY_COMPARE(m_sessions->count(), panes + 1);
        const QStringList names{QStringLiteral("Wetterdaten einlesen"), QStringLiteral("anna@messrechner: ~/projekt"), QStringLiteral("npm run dev")};
        const QList<int> ids = sidsOfWindow(1);
        for (int i = 0; i < ids.size(); ++i) {
            Session *s = session(ids.at(i));
            if (i % 3 == 0) s->setProgramAgent(QStringLiteral("claude"));
            entitle(s, names.at(i % 3));
            if (i % 3 == 1) s->setPresenceProbeForTest(Foreground::Shell, false);
        }
        if (least) m_main.win->resize(m_main.win->minimumSize());
        entitle(m_sessions->sessions().first(), QStringLiteral("Protokoll"));   // sonst stünde der Pfad des Testprogramms im Bild
        QCOMPARE(QVariant(js(QStringLiteral("askCloseWindow(%1)").arg(idOfWindow(1)))).isValid(), false);
        QVERIFY(opened());
        QVERIFY(dialogsSettled(m_ask) && sceneStill(m_main.win));
        if (const QString d = qEnvironmentVariable("QTMUX_CLOSE_SHOT_DIR"); !d.isEmpty())
            QVERIFY(m_main.win->grabWindow().save(d + u'/' + QString::fromLatin1(QTest::currentDataTag()) + QStringLiteral(".png")));
        if (const QString d = qEnvironmentVariable("QTMUX_CLOSE_SHOT_DIR"); !d.isEmpty() && !dark && !least && panes == 1) {   // fürs Handbuch: nur der Dialog
            const QImage img = m_main.win->grabWindow();
            const qreal f = qreal(img.width()) / m_main.win->width();
            QQuickItem *face = m_ask->property("contentItem").value<QQuickItem *>()->parentItem();
            const QRectF r = face->mapRectToScene(QRectF(0, 0, face->width(), face->height())).adjusted(-24, -24, 24, 24);
            QVERIFY(img.copy(QRectF(r.topLeft() * f, r.size() * f).toRect()).save(d + QStringLiteral("/close-ask-%1.png").arg(lang)));
        }
        const QRectF view(QPointF(), QSizeF(m_main.win->size()));
        const auto at = [](QQuickItem *i) { return i->mapRectToScene(QRectF(0, 0, i->width(), i->height())); };
        QQuickItem *content = m_ask->property("contentItem").value<QQuickItem *>(), *body = part("closeAskBody");
        QVERIFY(view.contains(at(content)));
        for (const char *n : {"closeAskConfirm", "closeAskCancel"}) QVERIFY2(at(content).adjusted(-1, -1, 1, 1).contains(at(part(n))) && part(n)->isVisible(), n);
        QVERIFY(at(body).bottom() <= at(part("closeAskCancel")).top());
        QVERIFY(body->height() >= qMin<qreal>(60, body->implicitHeight()));
        QCOMPARE(listed().size(), panes);
        QCOMPARE(body->property("interactive").toBool(), body->implicitHeight() > body->height() + 0.5);
        if (panes == 14) QVERIFY(body->property("interactive").toBool() || !least);
        QList<QQuickItem *> lines;
        for (const char *n : {"closeAskIntro", "closeAskName", "closeAskDetail"}) itemsNamed(content, QString::fromLatin1(n), &lines);
        for (QQuickItem *i : lines) QVERIFY2(i->property("contentWidth").toReal() <= i->width() + 0.5, qPrintable(i->property("text").toString()));
        if (body->property("interactive").toBool() && m_main.win->isActive()) {   // Bild ab erreicht das Ende
            for (int i = 0; i < 40; ++i) QTest::keyClick(m_main.win, Qt::Key_PageDown);
            QVERIFY(at(lines.last()).bottom() <= at(part("closeAskCancel")).top());
        }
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
    TestCloseAsk t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_closeask.moc"
