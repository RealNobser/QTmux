#include <functional>
// Übersicht am ECHTEN Main.qml (QTMUX-168, Nachbesserung Teil A, P1, P2, P11).
//
// tst_roleui lädt die Dateien der Übersicht in ein Attrappen-Modul und kann darum nicht zeigen,
// was die Kürzel und Menüpunkte des Hauptfensters tun, während die Übersicht offen ist. Dieser
// Test lädt das echte Main.qml aus dem echten Modul im eigenen Prozess (wie main.cpp, aber mit
// Einstellungen und Daten im Temp-Ordner, MCP auf einem freien Port, ohne Update-Prüfung) und
// schickt echte Tastenereignisse an das Fenster.
//
//   P1: Jedes Kürzel, das auf ein Terminal wirken würde, ändert bei offener Übersicht nichts;
//       Strg/Cmd+W schließt die Übersicht und keine Sitzung; was gezielt ein Fenster zeigt,
//       schließt die Übersicht zuerst.
//   P2: Die Tastatur gehört der offenen Übersicht, auch nachdem das Fenster die Aktivierung
//       verloren und zurückbekommen hat und nachdem ein MCP-Aufruf ein Fenster im Vordergrund
//       angelegt hat. Danach schließt Esc die Übersicht, und kein Zeichen kam im Terminal an.
//
// Messpunkt „kam im Terminal an“: Session::ownerTyping. Jedes getippte oder eingefügte Zeichen
// geht über writeFromUser bzw. pasteFromUser und setzt den Merker (OwnerDraft.h).

#include "AgentEventHub.h"
#include "ColorScheme.h"
#include "ConnectionProfile.h"
#include "GlobalHotkey.h"
#include "HierarchyStore.h"
#include "HotkeyRegistry.h"
#include "PluginHost.h"
#include "RoleSetup.h"
#include "SecretsVault.h"
#include "Session.h"
#include "SessionModel.h"
#include "AppController.h"
#include "SettingsIo.h"
#include "SidebarModel.h"
#include "TaskBoard.h"
#include "TaskBookStore.h"
#include "DialogSettled.h"
#include "TestShell.h"
#include "TestSpeaks.h"
#include "UiTestEnv.h"
#include "UpdateBridge.h"
#include "UpdateQuit.h"
#include "Theme.h"
#include "VtScreen.h"
#include "Window.h"
#include "WindowModel.h"

#include "BarWarnings.h"
#include "ButtonArea.h"
#include "SceneStill.h"
#include "SecondClick.h"
#include <QClipboard>
#include <QGuiApplication>
#include <QImageWriter>
#include <QJSValue>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeySequence>
#include <QPointer>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlError>
#include <QQmlExpression>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSettings>
#include <QTcpServer>
#include <QTcpSocket>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QTranslator>
#include <QtQml/QQmlExtensionPlugin>

#include <cstdio>
#include <memory>

Q_IMPORT_QML_PLUGIN(QTmuxPlugin)

// Der Lauf ohne aktives Fenster sagt nur etwas, wenn es das wirklich nicht ist.
#define SKIP_IF_ACTIVE_AGAINST_ORDER() \
    do { if (qEnvironmentVariableIsSet("QTMUX_TEST_INACTIVE") && m_win->isActive()) \
        QSKIP("Das Fenster ist aktiv, obwohl der Lauf ein inaktives verlangt; er sagt darüber nichts."); } while (false)
// Kürzel wirken nur im aktiven Fenster. Macht das System es nicht aktiv (Windows-Runner, Lauf
// 50962039113), wird der Fall mit diesem Satz übersprungen statt je 5 s zu warten.
#undef NEEDS_ACTIVE_WINDOW   // die Fassung aus UiTestEnv.h wartet je Fall und nimmt das Fenster als Argument
#define NEEDS_ACTIVE_WINDOW() \
    do { if (!m_win->isActive()) QSKIP("Das Fenster ist hier nicht aktiv; Tastenkürzel wirken nur im aktiven Fenster."); } while (false)

namespace {

// QTest::keyClicks gibt es nur für Widgets.
void typeText(QQuickWindow *win, const QString &text)
{
    for (const QChar c : text) QTest::keyClick(win, c.toLatin1());
}

bool isInside(QQuickItem *item, QQuickItem *area)
{
    for (QQuickItem *p = item; p; p = p->parentItem())
        if (p == area) return true;
    return false;
}

// Alle Elemente unter `root` im Elementbaum (Delegates eines Repeaters hängen dort, nicht
// zwingend als QObject-Kinder).
void allItems(QQuickItem *root, QList<QQuickItem *> &out)
{
    if (!root) return;
    out << root;
    for (QQuickItem *c : root->childItems()) allItems(c, out);
}
QQuickItem *itemNamed(QQuickItem *root, const QString &name)
{
    QList<QQuickItem *> all;
    allItems(root, all);
    for (QQuickItem *it : all)
        if (it->objectName() == name) return it;
    return nullptr;
}

} // namespace

class TestOverviewMain : public QObject {
    Q_OBJECT

    QTemporaryDir m_dir;
    std::unique_ptr<qtmux::HierarchyStore> m_store;
    std::unique_ptr<qtmux::TaskBookStore> m_tasks;
    std::unique_ptr<qtmux::UpdateBridge> m_updates;
    std::unique_ptr<qtmux::SettingsIo> m_settingsIo;
    std::unique_ptr<qtmux::GlobalHotkey> m_quake;
    std::unique_ptr<QQmlApplicationEngine> m_engine;
    QTranslator m_qtTexts;
    std::unique_ptr<QWindow> m_decoy;
    QQuickWindow *m_win = nullptr;
    qtmux::SessionModel *m_sessions = nullptr;
    qtmux::WindowModel *m_windows = nullptr;
    QString m_shell;             // Programm der Sitzungen, s. testShell()
    QString m_saidInactive;   // siehe keysArrive()
    bool m_reportedInactive = false;
    QStringList m_qmlWarnings;   // alle Warnungen der Engine seit dem Laden (P9)

    QVariant prop(const char *name) const { return m_win->property(name); }
    bool overviewOpen() const { return prop("overviewVisible").toBool(); }
    void call(const char *fn)
    {
        QVERIFY2(QMetaObject::invokeMethod(m_win, fn), fn);
    }
    QQuickItem *child(const char *objectName) const
    {
        return m_win->findChild<QQuickItem *>(QString::fromLatin1(objectName));
    }
    // Ein Feld der Statusleiste. Die meisten baut ein Repeater, `findChild` sieht sie nicht.
    QQuickItem *barField(const char *objectName) const
    {
        QList<QQuickItem *> all;
        allItems(qobject_cast<QQuickItem *>(qmlContext(m_win)->objectForName(QStringLiteral("statusBar"))), all);
        for (QQuickItem *i : std::as_const(all)) if (i->objectName() == QLatin1String(objectName)) return i;
        return nullptr;
    }
    QQuickItem *overviewItem() const
    {
        QQuickItem *loader = child("overviewLoader");
        return loader ? loader->property("item").value<QQuickItem *>() : nullptr;
    }
    bool anyOwnerTyping() const
    {
        for (int r = 0; r < m_sessions->count(); ++r) {
            auto *s = qobject_cast<qtmux::Session *>(m_sessions->sessionAt(r));
            if (s && s->ownerTyping()) return true;
        }
        return false;
    }
    QString screens() const
    {
        QString all;
        for (int r = 0; r < m_sessions->count(); ++r) {
            auto *s = qobject_cast<qtmux::Session *>(m_sessions->sessionAt(r));
            if (s && s->screen()) all += s->screen()->screenText() + QLatin1Char('\x1e');
        }
        return all;
    }
    // Stand der Sitzungen für eine Fehlermeldung: Programm, Ordner, Zustand, Bildschirm.
    // Mit „/“ auf jeder Plattform: Unter Windows meldet die Sitzung `C:\\…\\geraet`. Ein Vergleich mit „/geraet“
    // wartete dort je Fall 50 s umsonst (gemessen im Lauf 51168187472).
    static QString folderOf(const qtmux::Session *s) { return QDir::fromNativeSeparators(s->workingDirectory()); }
    QString sessionReport() const
    {
        QString out = QStringLiteral("Programm %1 · Datei da %2 · Ordner %3 · Hauptfenster sichtbar %4 · Fenster %5 · Sitzungen %6")
                          .arg(m_shell).arg(QFileInfo::exists(QCoreApplication::applicationFilePath()))
                          .arg(QDir::currentPath()).arg(m_win && m_win->isVisible()).arg(m_windows->count()).arg(m_sessions->count());
        for (int r = 0; r < m_sessions->count(); ++r)
            if (auto *s = qobject_cast<qtmux::Session *>(m_sessions->sessionAt(r)))
                out += QStringLiteral(" · #%1 Zustand %2 Ordner %3 Text „%4“").arg(s->id()).arg(s->stateInt())
                           .arg(s->workingDirectory(), s->screen() ? s->screen()->screenText().simplified().left(200) : QString());
        return out;
    }
    // Alles, was ein Kürzel am Terminal ändern könnte. Ohne Leerraum und ohne die Marken von
    // `afterEcho`: Übrig bleibt, was jemand geschrieben oder gelöscht hat.
    QString snapshot() const
    {
        QString text = screens();
        text.remove(QLatin1Char('~'));
        text.remove(QLatin1Char('^'));
        text = text.simplified().remove(QLatin1Char(' '));
        return QStringLiteral("windows=%1 sessions=%2 panes=%3 activePane=%4 activeRow=%5 "
                              "zoomed=%6 broadcast=%7 typing=%8 screens=%9")
            .arg(m_windows->count())
            .arg(m_sessions->count())
            .arg(prop("paneCount").toInt())
            .arg(prop("activePaneId").toInt())
            .arg(m_windows->activeRow())
            .arg(prop("zoomedPane").toInt())
            .arg(prop("broadcastInput").toBool())
            .arg(anyOwnerTyping())
            .arg(text);
    }
    // Tastatur ins Hauptfenster. Ob das System es aktiv macht, ist keine Vorbedingung des ganzen
    // Tests: Ohne aktives Fenster kennt Qt Quick kein Fokuselement, dann entfallen nur die
    // Aussagen über Fokus und Tasten (NEEDS_ACTIVE_WINDOW). QTMUX_TEST_INACTIVE stellt den
    // Rechner nach, auf dem ein Fenster nie aktiv wird.
    void focusMainWindow()
    {
        const bool never = qEnvironmentVariableIsSet("QTMUX_TEST_INACTIVE");
        if (never) {
            if (!m_decoy) { m_decoy = std::make_unique<QWindow>(); m_decoy->resize(50, 50); m_decoy->show(); }
            m_decoy->requestActivate();
            (void)QTest::qWaitFor([&] { return m_decoy->isActive() && !m_win->isActive(); }, 2000);
            SKIP_IF_ACTIVE_AGAINST_ORDER();
        } else {
            m_win->requestActivate();
        }
        if (QTest::qWaitFor([&] { return m_win->isActive(); }, m_reportedInactive || never ? 100 : 5000)) return;
#ifndef Q_OS_WIN
        // Nur unter Windows ist das beobachtet; anderswo darf nichts still entfallen.
        QVERIFY2(never, "Das Hauptfenster wird nicht aktiv");
#endif
        if (!m_reportedInactive) {
            m_reportedInactive = true;
            const QWindow *f = QGuiApplication::focusWindow();
            qInfo().noquote() << "Hauptfenster wird nicht aktiv. Plattform" << QGuiApplication::platformName()
                              << "· sichtbar" << m_win->isVisible() << "· belichtet" << m_win->isExposed()
                              << "· Zustand der App" << QGuiApplication::applicationState() << "· Fokusfenster"
                              << (f ? QLatin1String(f->metaObject()->className()) + QLatin1Char(' ') + f->title() : QStringLiteral("keins"));
        }
    }
    void showWindow(int row)
    {
        QVERIFY(QMetaObject::invokeMethod(m_win, "loadWindowRow", Q_ARG(QVariant, row)));
        call("focusActivePane");
    }
    // „Es kam nichts an“ ohne feste Wartezeit: Je Sitzung geht eine Marke denselben Weg wie ein
    // Tastendruck (Eingabe → PTY → Echo → Bildschirm), nur ohne den Merker des Menschen. Steht
    // sie da, stünde auch alles Frühere da, und was die Oberfläche aufgeschoben hatte
    // (Qt.callLater), ist gelaufen.
    // Zwei Zeichen: Wird ein Pane schmaler, schneidet das Terminal ab und der Cursor steht AUF der
    // letzten Marke; die nächste ersetzt sie und wäre als gleiche nicht zu sehen.
    void afterEcho()
    {
        for (int r = 0; r < m_sessions->count(); ++r) {
            auto *s = qobject_cast<qtmux::Session *>(m_sessions->sessionAt(r));
            if (!s || !s->screen() || s->state() != qtmux::BackendState::Running) continue;
            // 🔑 Das Terminal übernimmt eine neue Größe erst 60 ms nach der letzten Änderung. Fällt das zwischen Zählen
            // und Echo, schneidet es gezählte Marken ab, und die neue ersetzt die letzte: Die Zahl käme nie mehr
            // darüber (CI-Lauf 51591770478, Linux). Dann gilt die alte Zählung nicht; es wird neu gezählt.
            for (int again = 0; again < 10; ++again) {
                const char mark = s->screen()->screenText().endsWith(QLatin1Char('~')) ? '^' : '~';
                // Auch im Verlauf zählen: In einem schmalen Pane rollen die Marken aus dem Bild.
                const auto marks = [s, mark] {
                    qsizetype n = s->screen()->screenText().count(QLatin1Char(mark));
                    for (int l = 0; l < s->screen()->scrollbackCount(); ++l)
                        for (const auto &c : s->screen()->scrollbackLine(l)) n += c.text == QLatin1String(&mark, 1);
                    return n;
                };
                const QSize size(s->screen()->cols(), s->screen()->rows());
                const auto resized = [&] { return QSize(s->screen()->cols(), s->screen()->rows()) != size; };
                const auto n = marks();
                if (m_beforeMark) std::exchange(m_beforeMark, {})();
                s->write(QByteArray(1, mark));
                // Kein QTRY: Das wartet nach einem Fehlschlag im selben Fall nicht mehr und meldete dann einen zweiten.
                const bool done = QTest::qWaitFor([&] { return marks() > n || resized(); }, 5000);
                if (marks() > n) break;
                QVERIFY2(done && again < 9, qPrintable(QStringLiteral("keine Marke '%1' nach %2, %3 Spalten:\n%4").arg(QLatin1Char(mark))
                                                           .arg(n).arg(s->screen()->cols()).arg(s->screen()->screenText())));
            }
        }
    }
    std::function<void()> m_beforeMark;   // nur für echoOutlivesANarrowerPane: zwischen Zählen und Schreiben
    void openOverview()
    {
        if (!overviewOpen()) call("toggleOverview");
        QTRY_VERIFY(overviewItem());
        QTRY_VERIFY(overviewHasFocus());
    }
    void closeOverview()
    {
        if (overviewOpen()) call("toggleOverview");
        QTRY_VERIFY(!overviewItem());
    }
    void releaseDrafts()
    {
        for (int r = 0; r < m_sessions->count(); ++r) m_sessions->releaseOwnerDraft(r);
        QTRY_VERIFY(!anyOwnerTyping());
    }
    // Blätter des aktiven Layouts: paneId → sessionId.
    static void leaves(const QVariantMap &n, QList<QPair<int, int>> &out)
    {
        const QVariantList kids = n.value(QStringLiteral("children")).toList();
        if (kids.isEmpty()) {
            out.append({n.value(QStringLiteral("paneId")).toInt(), n.value(QStringLiteral("sessionId")).toInt()});
            return;
        }
        for (const QVariant &k : kids) leaves(k.toMap(), out);
    }
    QList<QPair<int, int>> activeLeaves() const
    {
        QList<QPair<int, int>> out;
        QVariant v = prop("layout");
        if (v.metaType() == QMetaType::fromType<QJSValue>()) v = v.value<QJSValue>().toVariant();
        leaves(v.toMap(), out);
        return out;
    }
    QKeySequence binding(const QString &id) const
    {
        return QKeySequence(qtmux::HotkeyRegistry::instance()->sequence(id));
    }

    // --- Seitenleiste mit Aufbau (Teil B) --------------------------------------------------
    qtmux::SidebarModel *sidebarModel() const { return m_win->findChild<qtmux::SidebarModel *>(); }
    static QPoint sceneCenter(QQuickItem *it)
    {
        return it->mapToScene(QPointF(it->width() / 2, it->height() / 2)).toPoint();
    }
    // Kachel des Fensters `windowId` in der Leiste (nullptr = nicht erzeugt).
    QQuickItem *tileOf(int windowId) const
    {
        QList<QQuickItem *> all;
        allItems(m_win->contentItem(), all);
        for (QQuickItem *it : all)
            if (it->property("groupCollapsed").isValid() && it->property("windowId").toInt() == windowId) return it;
        return nullptr;
    }
    // Sichtbare Kopfzeile eines Projekts oder einer Familie nach ihrem Namen.
    QQuickItem *headOf(const QString &label) const
    {
        QList<QQuickItem *> all;
        allItems(m_win->contentItem(), all);
        for (QQuickItem *it : all)
            if ((it->objectName() == QLatin1String("projectHead") || it->objectName() == QLatin1String("familyHead"))
                && it->isVisible() && it->property("label").toString() == label) return it;
        return nullptr;
    }
    qtmux::Session *sessionOfWindow(int row) const
    {
        const QList<int> ids = m_windows->windows().at(row)->sessionIds();
        return m_sessions->sessionById(ids.first());
    }
    // Neues Fenster am Ende, aktiv, seine Shell mit Bildschirm. Aufgeteilt wird immer das aktive.
    qtmux::Session *addWindow()
    {
        const int n = m_windows->count();
        QMetaObject::invokeMethod(m_win, "newSession", Q_ARG(QVariant, true));
        if (!QTest::qWaitFor([&] { return m_windows->count() == n + 1 && m_windows->activeRow() == n
                                          && sessionOfWindow(n) && sessionOfWindow(n)->screen(); })) return nullptr;
        return sessionOfWindow(n);
    }
    // Hält den Takt an, der alle paar Sekunden nach Stillstand sieht: Er misst mit seiner eigenen Uhr und höbe einen
    // im Test herbeigeführten Stillstand zu jeder Zeit wieder auf.
    auto pauseStallClock()
    {
        const int minutes = m_sessions->stallMinutes();
        m_sessions->setStallMinutes(0);
        return qScopeGuard([this, minutes] { m_sessions->setStallMinutes(minutes); });
    }
    // Eine geschlossene Kachel lebt bis zum nächsten Bild; ein sofort danach angelegtes Fenster
    // ließe sie sonst mit ihrem toten Fenster noch einmal rechnen.
    void dropClosedTiles()
    {
        m_win->grabWindow();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
    int activePaneSid() const
    {
        QVariant sid;
        QMetaObject::invokeMethod(m_win, "windowActiveSessionId", Q_RETURN_ARG(QVariant, sid),
                                  Q_ARG(QVariant, QVariant::fromValue<QObject *>(m_windows->windowAt(m_windows->activeRow()))));
        return sid.toInt();
    }
    QList<int> windowIds() const
    {
        QList<int> out;
        for (const auto *w : m_windows->windows()) out << w->id();
        return out;
    }
    void drag(QPoint from, QPoint to, bool release = true)
    {
        QTest::mousePress(m_win, Qt::LeftButton, {}, from);
        for (int i = 1; i <= 12; ++i) QTest::mouseMove(m_win, from + (to - from) * i / 12, 10);
        if (release) QTest::mouseRelease(m_win, Qt::LeftButton, {}, to);
    }
    static void emitMove(QObject *menu, int windowId, int sid, const QString &kind, const QString &id)
    {
        QMetaObject::invokeMethod(menu, "moveRequested", Q_ARG(int, windowId), Q_ARG(int, sid), Q_ARG(QString, kind), Q_ARG(QString, id));
    }
    // Das Kontextmenü der Fenster-Kacheln.
    QObject *windowMenu() const
    {
        for (QObject *o : m_win->findChildren<QObject *>())
            if (o->property("currentGroup").isValid() && o->property("typingSid").isValid() && o->property("moveTargets").isValid()) return o;
        return nullptr;
    }
    // Wohin die Tasten gehen (oder gingen, sobald das System das Fenster aktiv macht): die Kette der
    // Fokusbereiche. `activeFocusItem` ist ohne aktives Fenster leer; damit sagte jede Prüfung nichts.
    QQuickItem *focusTarget() const
    {
        QQuickItem *i = m_win->contentItem();
        while (QQuickItem *n = i->scopedFocusItem()) i = n;
        return i;
    }
    // Im aktiven Fenster zählt, was die Tasten wirklich bekommt; die Kette allein sieht auch dann heil aus, wenn
    // es nichts oder etwas anderes ist.
    bool terminalHasFocus() const
    {
        QQuickItem *i = m_win->isActive() ? m_win->activeFocusItem() : focusTarget();
        return i && isInside(i, child("paneTreeLoader"));
    }
    bool overviewHasFocus() const { return isInside(focusTarget(), overviewItem()); }
    // Kommen Tasten und Fokus hier an? Ohne aktives Fenster entfällt die Prüfung dahinter, und die Ausgabe sagt
    // es, je Fall einmal: Ein grüner Fall soll nicht verschweigen, was er ausließ.
    bool keysArrive()
    {
        if (m_win->isActive()) return true;
        const QString now = QString::fromLatin1(QTest::currentTestFunction()) + u'(' + QString::fromLatin1(QTest::currentDataTag()) + u')';
        if (now != m_saidInactive)
            qInfo().noquote() << "Ungeprüft in" << now << "– das Fenster ist hier nicht aktiv: Fokus und Tasten.";
        m_saidInactive = now;
        return false;
    }
    // Rollt die Fläche um `it`, bis es oben steht, wie es ein Mensch mit dem Rad tut.
    void rollTo(QQuickItem *it)
    {
        QQuickItem *area = it->parentItem();
        while (area && !area->inherits("QQuickFlickable")) area = area->parentItem();
        if (!area) return;
        const qreal most = qMax<qreal>(0, area->property("contentHeight").toReal() - area->height());
        area->setProperty("contentY", qBound<qreal>(0, area->property("contentY").toReal() + it->mapToItem(area, QPointF()).y() - 20, most));
        (void)sceneStill(m_win);
    }
    // Eine Taste direkt an das Element mit dem Fokus, ohne aktives Fenster.
    void sendKey(Qt::Key key, const QString &text = {}, QQuickItem *to = nullptr)
    {
        if (!to) to = focusTarget();
        QKeyEvent down(QEvent::KeyPress, key, Qt::NoModifier, text), up(QEvent::KeyRelease, key, Qt::NoModifier, text);
        QCoreApplication::sendEvent(to, &down);
        QCoreApplication::sendEvent(to, &up);
    }
    // Was das Kürzel auslöst, ohne den Weg über das aktive Fenster: die Action bzw. der Shortcut
    // selbst, mit seiner eigenen Sperre. false = gesperrt, fehlt es, scheitert der Fall.
    bool fire(const QKeySequence &seq)
    {
        int known = 0;
        QList<QObject *> hits;
        for (QObject *o : m_win->findChildren<QObject *>()) {
            const bool action = o->inherits("QQuickAction");
            if (!action && !o->inherits("QQuickShortcut")) continue;
            // Die ganze Folge, nicht nur die erste Taste.
            if (QKeySequence(o->property(action ? "shortcut" : "sequence").toString()) != seq) continue;
            ++known;
            if (o->property("enabled").toBool()) hits << o;
        }
        // Zwei freie Kürzel mit derselben Folge lösten als Taste keines von beiden aus.
        if (known == 0 || hits.size() > 1) {
            QTest::qFail(qPrintable(QStringLiteral("%1 Kürzel mit %2, davon %3 frei").arg(known).arg(seq.toString()).arg(hits.size())),
                         __FILE__, __LINE__);
            return false;
        }
        if (hits.isEmpty()) return false;
        return QMetaObject::invokeMethod(hits.first(), hits.first()->inherits("QQuickAction") ? "trigger" : "activated");
    }
    // Kürzel als Taste, wo das Fenster aktiv ist, sonst über `fire`.
    void shortcut(const QKeySequence &seq)
    {
        if (keysArrive()) QTest::keySequence(m_win, seq);
        else QVERIFY2(fire(seq), qPrintable(seq.toString()));
    }

private slots:
    void initTestCase()
    {
        failOnBarWarnings();
        QVERIFY(m_dir.isValid());
        const QString d = m_dir.path();
        m_shell = QLatin1Char('"') + QCoreApplication::applicationFilePath() + QStringLiteral("\" --test-shell");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, d + QStringLiteral("/settings"));
        QGuiApplication::setOrganizationName(QStringLiteral("QTmux"));
        QGuiApplication::setApplicationName(QStringLiteral("QTmux-overviewmain"));
        qtmux::SessionModel::setDataDirOverride(d + QStringLiteral("/data"));
        {
            QSettings s;
            s.setValue(QStringLiteral("window/confirmQuit"), false);
            s.setValue(QStringLiteral("window/confirmClose"), 2);   // die Rückfrage prüft tst_closeask.cpp
            s.setValue(QStringLiteral("window/width"), 300);    // ein Stand ohne Mindestgröße
            s.setValue(QStringLiteral("window/height"), 200);
            s.setValue(QStringLiteral("window/restoreSessionMode"), 0);
            s.setValue(QStringLiteral("window/defaultShellProgram"), m_shell);
        }
        qputenv("QTMUX_NO_GPU", "1");
        qputenv("QTMUX_REDUCE_MOTION", "1");   // Bilder werden verglichen; Pulse stehen still
        // MCP nie auf dem Port der Instanz des Anwenders.
        QTcpServer probe;
        QVERIFY(probe.listen(QHostAddress::LocalHost, 0));
        if (!qEnvironmentVariableIsSet("QTMUX_BAR_SHOT_DIR"))   // dort steht der Port im Bild
            qputenv("QTMUX_MCP_PORT", QByteArray::number(probe.serverPort()));
        probe.close();

        QQuickStyle::setStyle(QStringLiteral("Basic"));
        m_store = std::make_unique<qtmux::HierarchyStore>(d + QStringLiteral("/h.json"),
                                                          d + QStringLiteral("/a.jsonl"));
        qtmux::HierarchyStore::setInstance(m_store.get());
        m_tasks = std::make_unique<qtmux::TaskBookStore>(d + QStringLiteral("/t.json"));
        qtmux::TaskBookStore::setInstance(m_tasks.get());
        m_store->load();
        m_tasks->load();

        m_engine = std::make_unique<QQmlApplicationEngine>();
        // Standardknöpfe beschriftet Qt. Die Engine lädt dafür nur die Sprache des Rechners; die App lädt danach
        // wie hier die eigene (main.cpp, applyLanguage). Ohne das hieße „Abbrechen“ auf einem englischen „Cancel“.
        QVERIFY(m_qtTexts.load(QStringLiteral("qtbase_de"), QStringLiteral(":/i18n")));
        QVERIFY(QCoreApplication::installTranslator(&m_qtTexts));
        QQmlContext *ctx = m_engine->rootContext();
        ctx->setContextProperty(QStringLiteral("ColorSchemes"), qtmux::ColorSchemeRegistry::instance());
        ctx->setContextProperty(QStringLiteral("Profiles"), qtmux::ConnectionProfileRegistry::instance());
        ctx->setContextProperty(QStringLiteral("Hotkeys"), qtmux::HotkeyRegistry::instance());
        ctx->setContextProperty(QStringLiteral("Vault"), qtmux::SecretsVault::instance());
        ctx->setContextProperty(QStringLiteral("AgentEvents"), qtmux::AgentEventHub::instance());
        m_settingsIo = std::make_unique<qtmux::SettingsIo>();
        ctx->setContextProperty(QStringLiteral("SettingsIo"), m_settingsIo.get());
        m_quake = std::make_unique<qtmux::GlobalHotkey>();
        ctx->setContextProperty(QStringLiteral("QuakeHotkey"), m_quake.get());
        ctx->setContextProperty(QStringLiteral("Plugins"), &qtmux::PluginHost::instance());
        qtmux::UpdateBridge::Wiring w;
        w.language = QStringLiteral("de");
        w.requestQuit = [] { return false; };
        // Ohne start(): kein Netz, keine Prüfung beim Start.
        m_updates = std::make_unique<qtmux::UpdateBridge>(std::move(w));
        ctx->setContextProperty(QStringLiteral("Updates"), m_updates.get());
        // Wie der stille Screenshot: beim Beenden nichts ins Profil schreiben.
        ctx->setContextProperty(QStringLiteral("qtmuxScreenshotMode"), true);

        QObject::connect(m_engine.get(), &QQmlEngine::warnings, m_engine.get(),
                         [this](const QList<QQmlError> &ws) {
                             for (const QQmlError &e : ws) m_qmlWarnings << e.toString();
                         });
        m_engine->loadFromModule("QTmux", "Main");
        QCOMPARE(m_engine->rootObjects().size(), 1);
        // Schon das Laden darf nichts melden: Jede QML-Meldung hier steht auch in der App.
        QVERIFY2(m_qmlWarnings.isEmpty(), qPrintable(m_qmlWarnings.join(QLatin1Char('\n'))));
        m_win = qobject_cast<QQuickWindow *>(m_engine->rootObjects().first());
        QVERIFY(m_win);
        QCOMPARE(m_win->size(), m_win->minimumSize());   // die gespeicherte Größe ist angehoben
        m_win->resize(1100, 720);
        m_sessions = m_win->findChild<qtmux::SessionModel *>();
        m_windows = m_win->findChild<qtmux::WindowModel *>();
        QVERIFY(m_sessions && m_windows);
        m_win->show();
        QVERIFY(QTest::qWaitForWindowExposed(m_win));
        QTRY_VERIFY_WITH_TIMEOUT(m_sessions->count() >= 1 && m_windows->count() >= 1, 10000);
        QVERIFY(child("paneTreeLoader"));
        QVERIFY(child("overviewLoader"));
        // Zwei Panes, damit Pane-Kürzel ohne die Sperre wirklich etwas täten.
        QVERIFY(QMetaObject::invokeMethod(m_win, "splitPane", Q_ARG(QVariant, int(Qt::Horizontal)),
                                          Q_ARG(QVariant, true)));
        QTRY_COMPARE(prop("paneCount").toInt(), 2);
        // Ein zweites Fenster im Hintergrund, damit Fensterwechsel etwas zeigen.
        QVERIFY(QMetaObject::invokeMethod(m_win, "newSession", Q_ARG(QVariant, false)));
        QTRY_COMPARE(m_windows->count(), 2);
        // Alle Prompts stehen und bleiben stehen; ein später Prompt sähe sonst wie die Wirkung
        // eines Kürzels aus.
        // Starten die Sitzungen nicht, ist jede Aussage danach wertlos, und das Hauptfenster
        // schließt sich mit der letzten: Dann endet der Test hier, mit dem Stand als Satz.
        QString last;
        QVERIFY2(QTest::qWaitFor([&] {
            const QString now = screens();
            const bool all = m_sessions->count() == 3 && now.count(QStringLiteral("bereit>")) == 3;
            const bool still = all && now == last;
            last = now;
            if (!still) QTest::qWait(300);
            return still;
        }, 20000), qPrintable(QStringLiteral("Die Test-Shell läuft nicht in drei Sitzungen. ") + sessionReport()));
    }

    void cleanupTestCase()
    {
        m_engine.reset();
        qtmux::TaskBookStore::setInstance(nullptr);
        qtmux::HierarchyStore::setInstance(nullptr);
    }

    void init()
    {
        QVERIFY2(m_win->isVisible() && m_windows->count() >= 1 && m_sessions->count() >= 1,
                 qPrintable(QStringLiteral("Ohne Fenster oder Sitzung sagt der Fall nichts. ") + sessionReport()));
        failOnBarWarnings();
        closeOverview();
        releaseDrafts();
        focusMainWindow();
    }

    // P1: Jedes Kürzel, das auf ein verdecktes Terminal wirken würde, ändert nichts.
    void lockedShortcutsChangeNothing_data()
    {
        QTest::addColumn<QString>("action");
        for (const char *a : {"actClearScreen", "actResetInput", "actBroadcast", "actFind",
                              "actSplitH", "actSplitV", "actClosePane", "actNextPane",
                              "actPrevPane", "actZoomPane", "actRenameWindow"})
            QTest::newRow(a) << QString::fromLatin1(a);
    }
    void lockedShortcutsChangeNothing()
    {
        QFETCH(QString, action);
        const QKeySequence seq = binding(action);
        if (seq.isEmpty()) QSKIP("keine Belegung in dieser Plattform-Vorgabe");
        NEEDS_ACTIVE_WINDOW();
        openOverview();
        const QString before = snapshot();
        QTest::keySequence(m_win, seq);
        afterEcho();
        QVERIFY2(overviewOpen(), qPrintable(action));
        QCOMPARE(snapshot(), before);
        QVERIFY(isInside(m_win->activeFocusItem(), overviewItem()));
    }

    // Gegenprobe zu den Sperren: Ohne Übersicht wirkt dasselbe Kürzel (sonst prüfte der Fall
    // oben nur, dass die Taste nicht ankommt).
    void withoutOverviewTheShortcutsAct()
    {
        NEEDS_ACTIVE_WINDOW();
        const int panes = prop("paneCount").toInt();
        QTest::keySequence(m_win, binding(QStringLiteral("actSplitH")));
        QTRY_COMPARE(prop("paneCount").toInt(), panes + 1);
        QTest::keySequence(m_win, binding(QStringLiteral("actClosePane")));
        QTRY_COMPARE(prop("paneCount").toInt(), panes);
        // Auch das Echo der Shell abwarten: Es kommt später als der Merker und sähe im nächsten
        // Testfall wie eine Eingabe trotz Übersicht aus.
        const auto xs = screens().count(QLatin1Char('x'));
        typeText(m_win, QStringLiteral("x"));
        QTRY_VERIFY(anyOwnerTyping());
        QTRY_VERIFY(screens().count(QLatin1Char('x')) > xs);
        releaseDrafts();
    }

    // P1: Kopieren, Einfügen, Alles auswählen und Tippen landen nicht im Terminal.
    void pasteAndTypingDoNotReachTheTerminal()
    {
        NEEDS_ACTIVE_WINDOW();
        QGuiApplication::clipboard()->setText(QStringLiteral("echo nicht-im-terminal"));
        openOverview();
        const QString before = snapshot();
        QTest::keySequence(m_win, QKeySequence(QKeySequence::Paste));
        QTest::keySequence(m_win, QKeySequence(QKeySequence::SelectAll));
        QTest::keySequence(m_win, QKeySequence(QKeySequence::Copy));
        typeText(m_win, QStringLiteral("xyz"));
        afterEcho();
        QVERIFY(overviewOpen());
        QCOMPARE(snapshot(), before);
    }

    // P1 (Annahme, Owner-Frage): Strg/Cmd+W schließt die Übersicht, keine Sitzung.
    void closeShortcutClosesTheOverviewOnly()
    {
        NEEDS_ACTIVE_WINDOW();
        openOverview();
        const int sessions = m_sessions->count();
        const int panes = prop("paneCount").toInt();
        QTest::keySequence(m_win, binding(QStringLiteral("actCloseSession")));
        QTRY_VERIFY(!overviewOpen());
        QCOMPARE(m_sessions->count(), sessions);
        QCOMPARE(prop("paneCount").toInt(), panes);
        QTRY_VERIFY(isInside(m_win->activeFocusItem(), child("paneTreeLoader")));
    }

    // P1: Was gezielt ein Fenster zeigt, schließt die Übersicht zuerst.
    void showingShortcutsLeaveTheOverviewFirst()
    {
        NEEDS_ACTIVE_WINDOW();
        openOverview();
        const int other = m_windows->activeRow() == 0 ? 1 : 0;
        QTest::keySequence(m_win, QKeySequence(QStringLiteral("Ctrl+%1").arg(other + 1)));
        QTRY_VERIFY(!overviewOpen());
        QCOMPARE(m_windows->activeRow(), other);
        QTRY_VERIFY(isInside(m_win->activeFocusItem(), child("paneTreeLoader")));

        openOverview();
        QTest::keySequence(m_win, binding(QStringLiteral("actNextSession")));
        QTRY_VERIFY(!overviewOpen());
        QCOMPARE(m_windows->activeRow(), other == 0 ? 1 : 0);
    }

    // Dieselben Regeln (P1, P2, R10) ohne aktives Fenster: Kürzel lösen ihre Action selbst aus,
    // Tasten gehen direkt an das Element mit dem Fokus. So belegt sie auch ein Rechner, auf dem das
    // Fenster nie aktiv wird (Windows-Runner); dass die Taste beim Kürzel ankommt, sagen nur die
    // Fälle mit NEEDS_ACTIVE_WINDOW.
    void overviewRulesHoldWithoutAnActiveWindow()
    {
        showWindow(0);
        QTRY_COMPARE(m_windows->activeRow(), 0);
        QTRY_VERIFY(terminalHasFocus());
        if (keysArrive()) QCOMPARE(focusTarget(), m_win->activeFocusItem());   // die Kette stimmt
        const int panes = prop("paneCount").toInt();

        // Gegenprobe zuerst: Ohne Übersicht wirken Kürzel und Taste.
        QVERIFY(fire(binding(QStringLiteral("actSplitH"))));
        QTRY_COMPARE(prop("paneCount").toInt(), panes + 1);
        QVERIFY(fire(binding(QStringLiteral("actClosePane"))));
        QTRY_COMPARE(prop("paneCount").toInt(), panes);
        QTRY_VERIFY(terminalHasFocus());
        const auto xs = screens().count(QLatin1Char('x'));
        sendKey(Qt::Key_X, QStringLiteral("x"));
        QTRY_VERIFY(anyOwnerTyping());
        QTRY_VERIFY(screens().count(QLatin1Char('x')) > xs);
        releaseDrafts();

        openOverview();
        const QString before = snapshot();
        int locked = 0;
        QStringList unbound;
        for (const char *a : {"actClearScreen", "actResetInput", "actBroadcast", "actFind", "actSplitH", "actSplitV",
                              "actClosePane", "actNextPane", "actPrevPane", "actZoomPane", "actRenameWindow"}) {
            const QKeySequence seq = binding(QString::fromLatin1(a));
            if (seq.isEmpty()) { unbound << QString::fromLatin1(a); continue; }
            QVERIFY2(!fire(seq), a);
            ++locked;
        }
        qInfo().noquote() << "gesperrt geprüft:" << locked << "· ohne Belegung hier:" << unbound.size() << unbound.join(QStringLiteral(", "));
        QVERIFY(locked >= 8);
        sendKey(Qt::Key_Q, QStringLiteral("q"));
        afterEcho();
        QVERIFY(overviewOpen() && overviewHasFocus());
        QCOMPARE(snapshot(), before);

        // Ein neues Fenster im Vordergrund und das Ende seiner Sitzung lassen die Tastatur hier.
        const int count = m_windows->count();
        QVERIFY(QMetaObject::invokeMethod(m_win, "newSession", Q_ARG(QVariant, true)));
        QTRY_COMPARE(m_windows->count(), count + 1);
        QPointer<qtmux::Session> ending = sessionOfWindow(count);
        QTRY_VERIFY(ending && ending->screen()->screenText().contains(QStringLiteral("bereit>")));
        afterEcho();
        QVERIFY(overviewOpen() && overviewHasFocus());
        ending->write("\rexit\r");   // die Marke aus afterEcho steht noch in der Zeile
        QTRY_VERIFY(!ending || ending->state() != qtmux::BackendState::Running);
        afterEcho();
        QVERIFY(overviewOpen() && overviewHasFocus());
        sendKey(Qt::Key_Escape);
        QTRY_VERIFY(!overviewOpen());
        QTRY_VERIFY(terminalHasFocus());
        while (m_windows->count() > count) {
            const int n = m_windows->count();
            QVERIFY(QMetaObject::invokeMethod(m_win, "closeWindowRow", Q_ARG(QVariant, n - 1)));
            QTRY_COMPARE(m_windows->count(), n - 1);
        }

        // Was ein Fenster zeigt, schließt die Übersicht zuerst; „Schließen“ schließt nur sie.
        openOverview();
        const int other = m_windows->activeRow() == 0 ? 1 : 0;
        QVERIFY(fire(QKeySequence(QStringLiteral("Ctrl+%1").arg(other + 1))));
        QTRY_VERIFY(!overviewOpen());
        QCOMPARE(m_windows->activeRow(), other);
        QTRY_VERIFY(terminalHasFocus());
        openOverview();
        QVERIFY(fire(binding(QStringLiteral("actNextSession"))));
        QTRY_VERIFY(!overviewOpen());
        QVERIFY(m_windows->activeRow() != other);
        openOverview();
        const int sessions = m_sessions->count();
        QVERIFY(fire(binding(QStringLiteral("actCloseSession"))));
        QTRY_VERIFY(!overviewOpen());
        QCOMPARE(m_sessions->count(), sessions);
        QTRY_VERIFY(terminalHasFocus());
        SKIP_IF_ACTIVE_AGAINST_ORDER();
    }

    // P3: Eine Karte öffnet das Pane DIESER Sitzung, nicht das zuletzt aktive des Fensters.
    // Einmal im aktiven Fenster, einmal aus einem anderen Fenster heraus.
    void openingACardActivatesThatPane()
    {
        showWindow(0);
        QTRY_COMPARE(m_windows->activeRow(), 0);
        QList<QPair<int, int>> ls = activeLeaves();
        QCOMPARE(ls.size(), 2);
        // Das erste Pane aktiv machen, dann die Karte der Sitzung im zweiten öffnen.
        QVERIFY(QMetaObject::invokeMethod(m_win, "setActivePaneById", Q_ARG(QVariant, ls[0].first),
                                          Q_ARG(QVariant, QVariant())));
        QCOMPARE(prop("activePaneId").toInt(), ls[0].first);
        openOverview();
        QVERIFY(QMetaObject::invokeMethod(overviewItem(), "sessionOpenRequested", Q_ARG(int, ls[1].second)));
        QTRY_VERIFY(!overviewOpen());
        QCOMPARE(prop("activePaneId").toInt(), ls[1].first);

        // Aus Fenster 2 heraus: zuerst dorthin, dann die Karte der Sitzung im ersten Pane von
        // Fenster 1 (dessen gemerktes Pane ist jetzt das zweite).
        showWindow(1);
        QTRY_COMPARE(m_windows->activeRow(), 1);
        openOverview();
        QVERIFY(QMetaObject::invokeMethod(overviewItem(), "sessionOpenRequested", Q_ARG(int, ls[0].second)));
        QTRY_VERIFY(!overviewOpen());
        QTRY_COMPARE(m_windows->activeRow(), 0);
        QTRY_COMPARE(prop("activePaneId").toInt(), ls[0].first);
        QTRY_VERIFY(terminalHasFocus());
    }

    // R3: Ein echter Klick auf die Karte zeigt das Pane auch dann, wenn ein anderes gezoomt ist.
    void clickingACardEndsTheZoomOfAnotherPane()
    {
        showWindow(0);
        QTRY_COMPARE(m_windows->activeRow(), 0);
        const QList<QPair<int, int>> ls = activeLeaves();
        QCOMPARE(ls.size(), 2);
        qtmux::hierarchy::Project p;
        p.id = QStringLiteral("zoom");
        p.name = QStringLiteral("Zoom");
        QVERIFY(m_store->upsertProject(p));
        qtmux::Session *s[2] = {m_sessions->sessionById(ls[0].second), m_sessions->sessionById(ls[1].second)};
        for (auto *x : s)
            QVERIFY(m_store->setMembership({x->uid(), {qtmux::hierarchy::NodeKind::Project, p.id},
                                            qtmux::hierarchy::Role::Worker, {}}));
        // `own`: Das gezoomte Pane ist selbst das Ziel, dann bleibt der Zoom.
        for (const bool own : {false, true}) {
            m_win->setProperty("zoomedPane", ls[0].first);
            openOverview();
            const QString name = QStringLiteral("card-") + s[own ? 0 : 1]->uid();
            QTRY_VERIFY(itemNamed(overviewItem(), name));
            // Erst klicken, wenn die Karte steht; beim Aufbau rückt sie noch.
            QPoint at, last(-1, -1);
            QVERIFY(QTest::qWaitFor([&] {
                last = at;
                QTest::qWait(30);
                at = sceneCenter(itemNamed(overviewItem(), name));
                return at == last;
            }));
            QTest::mouseClick(m_win, Qt::LeftButton, {}, at);
            QTRY_VERIFY(!overviewOpen());
            QTRY_COMPARE(prop("activePaneId").toInt(), ls[own ? 0 : 1].first);
            QCOMPARE(prop("zoomedPane").toInt(), own ? ls[0].first : -1);
            QTRY_VERIFY(terminalHasFocus());
            QVERIFY2(focusTarget()->isVisible(), "das Pane der Karte ist zu sehen");
        }
        m_win->setProperty("zoomedPane", -1);
        for (auto *x : s) m_store->clearMembership(x->uid());
        m_store->removeProject(p.id);
    }

    // P2: Aktivierung verlieren und zurückbekommen, MCP legt ein Fenster im Vordergrund an:
    // die Tastatur bleibt bei der Übersicht, Esc schließt sie, kein Zeichen im Terminal.
    void focusStaysWithTheOverview()
    {
        NEEDS_ACTIVE_WINDOW();
        openOverview();
        QQuickWindow other;
        other.resize(120, 80);
        other.show();
        other.requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(&other));
        m_win->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(m_win));
        afterEcho();   // Qt.callLater von focusActivePane ist gelaufen
        QVERIFY(isInside(m_win->activeFocusItem(), overviewItem()));

        // Derselbe Weg wie MCP new_window mit focus=true (Main.qml, onNewWindowRequested).
        const int windowsBefore = m_windows->count();
        QVERIFY(QMetaObject::invokeMethod(m_win, "newSession", Q_ARG(QVariant, true)));
        QTRY_COMPARE(m_windows->count(), windowsBefore + 1);
        afterEcho();   // neuer Pane-Baum, SplitNode.onCompleted, callLater; die neue Shell antwortet
        QVERIFY(overviewOpen());
        QVERIFY(isInside(m_win->activeFocusItem(), overviewItem()));

        typeText(m_win, QStringLiteral("q"));
        QTest::keyClick(m_win, Qt::Key_Escape);
        QTRY_VERIFY(!overviewOpen());
        QTRY_VERIFY(isInside(m_win->activeFocusItem(), child("paneTreeLoader")));
        afterEcho();
        QVERIFY2(!anyOwnerTyping(), "ein Zeichen kam im Terminal an");
    }

    // R10: Auch wenn unter der Übersicht eine Sitzung endet, ein Dialog schließt oder ein Klick
    // ins Leere geht, bleibt die Tastatur bei der Übersicht.
    void focusSurvivesSessionEndDialogAndEmptyClick()
    {
        NEEDS_ACTIVE_WINDOW();
        auto focusHere = [&] { return isInside(m_win->activeFocusItem(), overviewItem()); };

        // Sitzung endet: ein eigenes Fenster, das gerade vorn steht.
        const int windowsBefore = m_windows->count();
        QVERIFY(QMetaObject::invokeMethod(m_win, "newSession", Q_ARG(QVariant, true)));
        QTRY_COMPARE(m_windows->count(), windowsBefore + 1);
        QPointer<qtmux::Session> ending = sessionOfWindow(windowsBefore);
        QVERIFY(ending);
        QTRY_VERIFY(ending->screen()->screenText().contains(QStringLiteral("bereit>")));
        openOverview();
        ending->write("exit\r");
        QTRY_VERIFY(!ending || ending->state() != qtmux::BackendState::Running);
        afterEcho();
        QVERIFY(overviewOpen());
        QVERIFY2(focusHere(), "nach dem Ende der Sitzung");
        typeText(m_win, QStringLiteral("q"));

        // Dialog schließen.
        QObject *role = nullptr;
        for (QObject *o : m_win->findChildren<QObject *>())
            if (o->property("sessionUid").isValid() && o->property("nodeKind").isValid() && o->inherits("QQuickPopup")) role = o;
        QVERIFY(role);
        QVERIFY(QMetaObject::invokeMethod(overviewItem(), "requestDialog", Q_ARG(QVariant, sessionOfWindow(0)->uid()),
                                          Q_ARG(QVariant, QString()), Q_ARG(QVariant, QString()), Q_ARG(QVariant, QString())));
        QTRY_VERIFY(role->property("opened").toBool());
        QVERIFY2(!focusHere(), "Positivkontrolle: Im Dialog liegt die Tastatur im Dialog");
        QTest::keyClick(m_win, Qt::Key_Escape);
        QTRY_VERIFY(!role->property("visible").toBool());
        QTRY_VERIFY2(focusHere(), "nach dem Schließen des Dialogs");
        QVERIFY(overviewOpen());

        // Klick ins Leere: unten links auf der Fläche, wo keine Karte liegt.
        QQuickItem *canvas = itemNamed(overviewItem(), QStringLiteral("canvas"));
        QVERIFY(canvas);
        QTest::mouseClick(m_win, Qt::LeftButton, {}, canvas->mapToScene(QPointF(6, canvas->height() - 6)).toPoint());
        QVERIFY2(focusHere(), "nach dem Klick ins Leere");
        typeText(m_win, QStringLiteral("q"));
        afterEcho();
        QVERIFY2(!anyOwnerTyping(), "ein Zeichen kam im Terminal an");
        QVERIFY(overviewOpen());
        closeOverview();
        while (m_windows->count() > windowsBefore) {
            const int n = m_windows->count();
            QVERIFY(QMetaObject::invokeMethod(m_win, "closeWindowRow", Q_ARG(QVariant, n - 1)));
            QTRY_COMPARE(m_windows->count(), n - 1);
        }
    }

    // R10: Freigeben am echten Fenster, mit der Ablage der App und nur mit der Maus, über den Dialog.
    // Kommt bei offenem Dialog ein neuer Commit, entscheidet der Klick nichts; „Zurückweisen“ gibt den
    // Auftrag zurück; eine erbetene Ausnahme wird erteilt.
    void waitingPanelActsOnTheRealTaskBook()
    {
        using namespace qtmux::hierarchy;
        using qtmux::roleaccess::Caller;
        using qtmux::taskbook::Op;
        m_win->resize(1200, 900);
        const QString c = sessionOfWindow(0)->uid(), w = sessionOfWindow(1)->uid();
        Project p;
        p.id = QStringLiteral("frei"); p.name = QStringLiteral("Frei"); p.release = ReleaseRule::HumanOnly;
        QVERIFY(m_store->upsertProject(p));
        QVERIFY(m_store->setMembership({c, {NodeKind::Project, p.id}, Role::Coordinator, {}}));
        QVERIFY(m_store->setMembership({w, {NodeKind::Project, p.id}, Role::Worker, {}}));
        auto apply = [&](const Caller &who, const qtmux::taskbook::TaskRef &ref, Op op, const char *commit = "", const char *gate = "") {
            qtmux::taskbook::OpArgs a;
            a.commit = QString::fromLatin1(commit);
            a.gate = QString::fromLatin1(gate);
            const auto r = m_tasks->apply(m_store->hierarchy(), who, ref, op, a);
            if (!r.ok) qWarning() << "apply" << int(op) << int(r.reason);
            return r.ok;
        };
        auto statusOf = [&](const qtmux::taskbook::TaskRef &ref) { return m_tasks->book().find(ref)->state; };
        auto button = [&](const QString &prefix) -> QQuickItem * {
            QList<QQuickItem *> all;
            allItems(m_win->contentItem(), all);   // samt Dialog
            for (QQuickItem *it : all)
                if (it->objectName().startsWith(prefix) && it->isVisible()) return it;
            return nullptr;
        };
        auto press = [&](const QString &prefix) {
            // Erst klicken, wenn der Knopf steht: Nach einer Änderung ordnet sich das Feld neu.
            QPoint last(-1, -1);
            QVERIFY2(QTest::qWaitFor([&] {
                QQuickItem *b = button(prefix);
                if (b && !b->isEnabled()) b = nullptr;   // der zweite Schritt ist kurz gesperrt
                const QPoint now = b ? sceneCenter(b) : QPoint(-1, -1);
                const bool still = b && now == last;
                last = now;
                if (!still) QTest::qWait(30);
                return still;
            }, 5000), qPrintable(prefix));
            QTest::mouseClick(m_win, Qt::LeftButton, {}, sceneCenter(button(prefix)));
        };
        const Caller worker = Caller::session(w);
        auto order = [&](const char *title) {
            const auto r = m_tasks->assign(m_store->hierarchy(), Caller::session(c), w, QString::fromLatin1(title), {});
            return r.ok ? r.task.ref : qtmux::taskbook::TaskRef{};
        };
        const auto tidy = qScopeGuard([&] {
            for (const QString &u : {c, w}) m_store->clearMembership(u);
            m_store->removeProject(p.id);
        });
        openOverview();

        // Neuer Commit, während der Dialog offen ist.
        const auto t1 = order("Erster");
        QVERIFY(apply(worker, t1, Op::Start));
        QVERIFY(apply(worker, t1, Op::Submit, "abcdef0123456789"));
        press(QStringLiteral("review-release|"));
        press(QStringLiteral("decisionAgree"));
        QTRY_VERIFY(button(QStringLiteral("decisionGrant")) && button(QStringLiteral("decisionGrant"))->isEnabled());
        const QPoint yes = sceneCenter(button(QStringLiteral("decisionGrant")));
        QVERIFY(apply(Caller::human(), t1, Op::SendBack));
        QVERIFY(apply(worker, t1, Op::Submit, "fedcba9876543210"));
        const auto waiting = statusOf(t1);
        QTest::mouseClick(m_win, Qt::LeftButton, {}, yes);   // der Mensch klickt dorthin, wo der Hauptknopf stand
        QCOMPARE(int(statusOf(t1)), int(waiting));
        QTRY_VERIFY(button(QStringLiteral("decisionMessage")));
        press(QStringLiteral("decisionLater"));
        QTRY_VERIFY(!button(QStringLiteral("decisionLater")));
        // Ohne Zwischenfall wirkt derselbe Weg.
        press(QStringLiteral("review-release|"));
        press(QStringLiteral("decisionAgree"));
        press(QStringLiteral("decisionGrant"));
        QTRY_VERIFY(int(statusOf(t1)) != int(waiting));
        QTRY_VERIFY(!button(QStringLiteral("waiting-release|")));

        // Zurückweisen gibt den Auftrag zurück.
        const auto t2 = order("Zweiter");
        QVERIFY(apply(worker, t2, Op::Start));
        QVERIFY(apply(worker, t2, Op::Submit, "abcdef0123456789"));
        press(QStringLiteral("review-release|"));
        press(QStringLiteral("decisionDecline"));
        press(QStringLiteral("decisionSend"));
        QTRY_COMPARE(int(statusOf(t2)), int(qtmux::taskbook::State::Rework));
        QTRY_VERIFY(!button(QStringLiteral("waiting-release|")));

        // Ausnahme von einem Tor.
        p.gates = {{GateKind::Test, {}}};
        QVERIFY(m_store->upsertProject(p));
        const auto t3 = order("Dritter");
        QVERIFY(apply(worker, t3, Op::Start));
        QVERIFY(apply(worker, t3, Op::Submit, "abcdef0123456789", "test"));
        QVERIFY(apply(worker, t3, Op::RequestException, "abcdef0123456789", "test"));
        press(QStringLiteral("review-exception|"));
        press(QStringLiteral("decisionAgree"));
        press(QStringLiteral("decisionGrant"));
        QTRY_VERIFY(!button(QStringLiteral("waiting-exception|")));
        // Das Tor ist erledigt, der Auftrag wartet jetzt auf die Auslieferung.
        QTRY_VERIFY(button(QStringLiteral("review-release|")));
        closeOverview();
    }

    // V7: Das Band „Projekt erkannt“ geht mit × bis zum nächsten Start fort (der Dialog kennt den
    // Vorschlag weiter), und mit der Einstellung „nie“ kommt es auf keinem Weg, auch nicht, wenn
    // „Projekt anlegen …“ die Vorschläge neu gezählt hat.
    void projectHintObeysCloseAndNever()
    {
        auto *setup = m_win->findChild<qtmux::RoleSetup *>();
        QVERIFY(setup);
        const QString group = QStringLiteral("Bandprobe");
        const QStringList dismissed = prop("dismissedProposals").toStringList();
        const auto tidy = qScopeGuard([&] {
            setup->setSuggestMode(QStringLiteral("start"));
            m_win->setProperty("dismissedProposals", dismissed);
            m_windows->setWindowGroup(0, QString());
            setup->refreshProposals();
        });
        m_windows->setWindowGroup(0, group);
        auto hint = [&] { QQuickItem *h = child("projectHint"); return h && h->isVisible(); };
        auto offered = [&] {
            for (const QVariant &p : setup->proposals())
                if (p.toMap().value("key").toString() == QStringLiteral("group:") + group) return true;
            return false;
        };
        setup->setSuggestMode(QStringLiteral("never"));
        setup->refreshProposals();                 // der Weg von „Projekt anlegen …“
        QVERIFY(offered());
        QCoreApplication::processEvents();
        QVERIFY(!hint());
        setup->setSuggestMode(QStringLiteral("start"));
        QTRY_VERIFY(hint());
        // Eingeklappt ist es ein Knopf; der Dialog bekommt die Tastatur und gibt sie dem Terminal zurück (QTMUX-204).
        if (keysArrive()) {
            showWindow(0);
            QTRY_VERIFY(terminalHasFocus());
            const QVariant collapsed = prop("sidebarCollapsed");
            m_win->setProperty("sidebarCollapsed", true);
            QTRY_COMPARE(child("projectHint")->height(), 36.0);
            QVERIFY(sceneStill(m_win));
            QObject *dlg = byId(QStringLiteral("projectDialog"));
            QTest::mouseClick(m_win, Qt::LeftButton, {}, sceneCenter(child("projectHint")));
            QTRY_VERIFY(dlg->property("opened").toBool());
            QTRY_VERIFY(!terminalHasFocus());
            QVERIFY(QMetaObject::invokeMethod(dlg, "close"));
            QTRY_VERIFY(terminalHasFocus());
            m_win->setProperty("sidebarCollapsed", collapsed);
            QTRY_COMPARE(child("projectHint")->height(), 24.0);
        }
        QVERIFY(sceneStill(m_win));
        m_win->grabWindow();                       // das Band hat jetzt seine Lage
        QQuickItem *close = child("hintClose");
        QVERIFY(close);
        QTest::mouseClick(m_win, Qt::LeftButton, {}, sceneCenter(close));
        QTRY_VERIFY(!hint());
        QVERIFY(offered());
        setup->refreshProposals();
        QCoreApplication::processEvents();
        QVERIFY(!hint());
    }

    // P9: Die Rollen-Dateien aus dem ECHTEN Modul (Unterordner qml/Ui, qml/overview), nicht flach
    // kopiert wie in tst_roleui. RoleGlyph findet `Theme`, malt in der Rollenfarbe und folgt dem
    // Design-Wechsel; die offene Übersicht mit besetztem Projekt erzeugt keine QML-Warnung.
    void roleGlyphFromTheRealModuleFollowsTheDesign()
    {
        auto *theme = m_engine->singletonInstance<qtmux::Theme *>("QTmux", "Theme");
        QVERIFY(theme);
        const qtmux::Theme::Mode before = theme->mode();
        theme->setMode(qtmux::Theme::Light);
        const int w0 = int(m_qmlWarnings.size());
        QQmlComponent c(m_engine.get());
        c.setData("import QtQuick\nimport QTmux\nRoleGlyph { role: \"worker\" }\n",
                  QUrl(QStringLiteral("qrc:/tst_overviewmain/glyph.qml")));
        std::unique_ptr<QObject> g(c.create());
        QVERIFY2(g, qPrintable(c.errorString()));
        const QColor light = theme->roleColor(QStringLiteral("worker"));
        QCOMPARE(g->property("color").value<QColor>(), light);
        theme->setMode(qtmux::Theme::Dark);
        const QColor dark = theme->roleColor(QStringLiteral("worker"));
        QVERIFY2(dark != light, "Positivkontrolle: Hell und Dunkel haben verschiedene Rollenfarben");
        QCOMPARE(g->property("color").value<QColor>(), dark);
        theme->setMode(before);
        const QStringList ws = m_qmlWarnings.mid(w0);
        QVERIFY2(ws.isEmpty(), qPrintable(ws.join(QLatin1Char('\n'))));
    }
    void overviewWithMembersLoadsWithoutWarnings()
    {
        auto *s1 = qobject_cast<qtmux::Session *>(m_sessions->sessionAt(0));
        auto *s2 = qobject_cast<qtmux::Session *>(m_sessions->sessionAt(1));
        QVERIFY(s1 && s2);
        qtmux::hierarchy::Project p;
        p.id = QStringLiteral("probe");
        p.name = QStringLiteral("Probe");
        QVERIFY(m_store->upsertProject(p));
        QVERIFY(m_store->setMembership({s1->uid(), {qtmux::hierarchy::NodeKind::Project, p.id},
                                        qtmux::hierarchy::Role::Coordinator, {}}));
        QVERIFY(m_store->setMembership({s2->uid(), {qtmux::hierarchy::NodeKind::Project, p.id},
                                        qtmux::hierarchy::Role::Worker, {}}));
        const int w0 = int(m_qmlWarnings.size());
        openOverview();
        QTRY_VERIFY(itemNamed(overviewItem(), QStringLiteral("project-probe")));
        QVERIFY(sceneStill(m_win));
        int glyphs = 0;
        QList<QQuickItem *> all;
        allItems(overviewItem(), all);
        for (QQuickItem *it : all)
            if (it->property("strokeOnly").isValid() && it->property("role").toString() == QLatin1String("worker"))
                ++glyphs;
        QVERIFY2(glyphs >= 1, "Positivkontrolle: ein Rollenzeichen wurde erzeugt");
        const QStringList ws = m_qmlWarnings.mid(w0);
        closeOverview();
        m_store->clearMembership(s1->uid());
        m_store->clearMembership(s2->uid());
        QVERIFY2(ws.isEmpty(), qPrintable(ws.join(QLatin1Char('\n'))));
    }

    // Familien-Dialog am echten Hauptfenster: Die Übersicht öffnet ihn, die Ablage der App bekommt
    // die Familie, und das Projekt kommt über seine Karte hinein.
    void familyFromTheRealOverview()
    {
        m_win->resize(1200, 900);
        qtmux::hierarchy::Project p;
        p.id = QStringLiteral("probe");
        p.name = QStringLiteral("Probe");
        QVERIFY(m_store->upsertProject(p));
        const int w0 = int(m_qmlWarnings.size());
        openOverview();
        const auto item = [&](const QString &name) -> QQuickItem * {
            QList<QQuickItem *> all;
            allItems(m_win->contentItem(), all);
            for (QQuickItem *it : std::as_const(all))
                if (it->objectName() == name && it->isVisible()) return it;
            return nullptr;
        };
        const auto press = [&](const QString &name) {
            QPoint last(-1, -1);   // erst klicken, wenn der Knopf steht und bedienbar ist
            QVERIFY2(QTest::qWaitFor([&] {
                QQuickItem *b = item(name);
                const QPoint now = b && b->isEnabled() ? sceneCenter(b) : QPoint(-1, -1);
                const bool still = now.x() >= 0 && now == last;
                last = now;
                if (!still) QTest::qWait(30);
                return still;
            }, 5000), qPrintable(name));
            QTest::mouseClick(m_win, Qt::LeftButton, {}, last);
        };
        press(QStringLiteral("createFamily"));
        QTRY_VERIFY(item(QStringLiteral("familyName")));
        item(QStringLiteral("familyName"))->setProperty("text", QStringLiteral("Sippe"));
        press(QStringLiteral("familyApply"));
        QTRY_COMPARE(m_store->hierarchy().families().size(), 1);
        const QString id = m_store->hierarchy().families().first().id;
        const auto tidy = qScopeGuard([&] { p.familyId.clear(); m_store->upsertProject(p); m_store->removeFamily(id); });
        QTRY_VERIFY(!item(QStringLiteral("familyName")));
        press(QStringLiteral("projectFamily-probe"));
        QTRY_VERIFY(item(QStringLiteral("familyTarget")));
        QVERIFY(QMetaObject::invokeMethod(item(QStringLiteral("familyTarget")), "activated", Q_ARG(int, 1)));
        QTRY_VERIFY(item(QStringLiteral("familyPlan")));
        QVERIFY(m_store->hierarchy().project(p.id)->familyId.isEmpty());
        press(QStringLiteral("familyApply"));
        QTRY_COMPARE(m_store->hierarchy().project(p.id)->familyId, id);
        QTRY_VERIFY(!item(QStringLiteral("familyTarget")));
        closeOverview();
        const QStringList ws = m_qmlWarnings.mid(w0);
        QVERIFY2(ws.isEmpty(), qPrintable(ws.join(QLatin1Char('\n'))));
    }

    // Teil B: die Seitenleiste am echten Hauptfenster, mit echten Mausereignissen.
    // Steht eine Gruppe in der Leiste und kommt die erste Sitzung in ein Projekt, wechselt die Leiste vom
    // Zustand ohne Aufbau in den mit. Früher tauschte sie dabei den Bauplan ihrer Köpfe, und Qt stürzte ab.
    void firstProjectBesideAGroup()
    {
        using namespace qtmux::hierarchy;
        QVERIFY(!sidebarModel()->hasStructure());
        // Ein einziges Fenster, dann drei: Der Absturz hing daran, dass die Kachel beim Zuordnen stehen bleibt
        // und nur ihr Kopf wechselt.
        while (m_windows->count() > 1) {
            const int n = m_windows->count();
            QVERIFY(QMetaObject::invokeMethod(m_win, "closeWindowRow", Q_ARG(QVariant, n - 1)));
            QTRY_COMPARE(m_windows->count(), n - 1);
            dropClosedTiles();
        }
        Project p; p.id = QStringLiteral("erstes"); p.name = QStringLiteral("Erstes"); p.shortName = QStringLiteral("ER");
        for (const int rows : {1, 3}) {
            while (m_windows->count() < rows) QVERIFY(addWindow());
            m_windows->setWindowGroup(rows - 1, QStringLiteral("Eins"));
            QVERIFY(sceneStill(m_win));
            for (int round = 0; round < 2; ++round) {
                QVERIFY(m_store->upsertProject(p));
                QTRY_VERIFY(headOf(p.name));
                QVERIFY(sceneStill(m_win));
                for (int i = rows - 1; i >= 0; i -= 2) {
                    QVERIFY(m_store->setMembership({sessionOfWindow(i)->uid(), {NodeKind::Project, p.id}, Role::None, {}}));
                    QVERIFY(sidebarModel()->hasStructure());
                    QVERIFY(sceneStill(m_win));
                }
                QTRY_VERIFY(headOf(p.name));
                // Ein leerer Knoten davor macht den stehenden Kopf höher; die Kacheln rücken nach.
                QVERIFY(m_store->upsertFamily({QStringLiteral("leer"), QStringLiteral("Leer")}));
                QTRY_VERIFY(headOf(QStringLiteral("Leer")));
                QVERIFY(sceneStill(m_win));
                const QRectF head = headOf(p.name)->mapRectToScene(headOf(p.name)->boundingRect());
                for (int i = 0; i < rows; ++i) {
                    QQuickItem *t = tileOf(m_windows->windows().at(i)->id());
                    QVERIFY(t && t->height() > 0);
                    QVERIFY2(!head.intersects(t->mapRectToScene(t->boundingRect())), "Der Kopf liegt über einer Kachel");
                }
                for (int i = rows - 1; i >= 0; i -= 2) m_store->clearMembership(sessionOfWindow(i)->uid());
                QVERIFY(m_store->removeFamily(QStringLiteral("leer")));
                QVERIFY(m_store->removeProject(p.id));
                QVERIFY(!sidebarModel()->hasStructure());
                QVERIFY(sceneStill(m_win));
            }
            m_windows->setWindowGroup(rows - 1, QString());
        }
    }

    void sidebarFollowsTheStructure()
    {
        using namespace qtmux::hierarchy;
        // Die Leiste braucht Platz für alle Kacheln und die Köpfe.
        m_win->resize(1200, 900);
        while (m_windows->count() < 4) {
            const int n = m_windows->count();
            QVERIFY(QMetaObject::invokeMethod(m_win, "newSession", Q_ARG(QVariant, false)));
            QTRY_COMPARE(m_windows->count(), n + 1);
        }
        while (m_windows->count() > 4) {
            const int n = m_windows->count();
            QVERIFY(QMetaObject::invokeMethod(m_win, "closeWindowRow", Q_ARG(QVariant, n - 1)));
            QTRY_COMPARE(m_windows->count(), n - 1);
        }
        auto *model = sidebarModel();
        QVERIFY(model);
        QVERIFY(!model->hasStructure());
        QVERIFY(!headOf(QStringLiteral("Alpha")));
        const QList<int> order = windowIds();
        const int w0 = int(m_qmlWarnings.size());

        // Fenster 3 = Coordinator und Fenster 1 = Worker in Alpha (Familie), Fenster 2 in Beta,
        // Fenster 4 ohne Projekt. Beta ist voll (höchstens eine Sitzung).
        QVERIFY(m_store->upsertFamily({QStringLiteral("fam"), QStringLiteral("Werkstatt")}));
        Project a; a.id = QStringLiteral("alpha"); a.name = QStringLiteral("Alpha"); a.familyId = QStringLiteral("fam");
        a.shortName = QStringLiteral("AL");
        Project b; b.id = QStringLiteral("beta"); b.name = QStringLiteral("Beta"); b.maxSessions = 1;
        QVERIFY(m_store->upsertProject(a) && m_store->upsertProject(b));
        qtmux::Session *s[4];
        for (int i = 0; i < 4; ++i) { s[i] = sessionOfWindow(i); QVERIFY(s[i]); }
        QVERIFY(m_store->setMembership({s[2]->uid(), {NodeKind::Project, a.id}, Role::Coordinator, {}}));
        QVERIFY(m_store->setMembership({s[0]->uid(), {NodeKind::Project, a.id}, Role::Worker, {}}));
        QVERIFY(m_store->setMembership({s[1]->uid(), {NodeKind::Project, b.id}, Role::Worker, {}}));
        QTRY_VERIFY(headOf(QStringLiteral("Alpha")) && headOf(QStringLiteral("Beta")) && headOf(QStringLiteral("Werkstatt")));
        // Anzeige: 4 (ohne Projekt), 3 (Coordinator), 1 (Worker), 2; das Fenstermodell bleibt.
        QTRY_COMPARE((QList<int>{model->sourceRow(0), model->sourceRow(1), model->sourceRow(2), model->sourceRow(3)}),
                     (QList<int>{3, 2, 0, 1}));
        QCOMPARE(windowIds(), order);
        QQuickItem *t1 = tileOf(order[0]), *t2 = tileOf(order[1]), *t3 = tileOf(order[2]), *t4 = tileOf(order[3]);
        QVERIFY(t1 && t2 && t3 && t4);
        QTRY_VERIFY(sceneCenter(t4).y() < sceneCenter(headOf(QStringLiteral("Werkstatt"))).y()
                    && sceneCenter(headOf(QStringLiteral("Alpha"))).y() < sceneCenter(t3).y()
                    && sceneCenter(t3).y() < sceneCenter(t1).y()
                    && sceneCenter(t1).y() < sceneCenter(headOf(QStringLiteral("Beta"))).y()
                    && sceneCenter(headOf(QStringLiteral("Beta"))).y() < sceneCenter(t2).y());
        // Kein Kopf liegt über einer Kachel; die Liste ordnet erst beim nächsten Bildaufbau.
        auto edge = [](QQuickItem *i, bool bottom) { return i->mapToScene(QPointF(0, bottom ? i->height() : 0)).y(); };
        QTRY_VERIFY2(edge(headOf(QStringLiteral("Werkstatt")), false) >= edge(t4, true)
                     && edge(headOf(QStringLiteral("Alpha")), true) <= edge(t3, false)
                     && edge(headOf(QStringLiteral("Beta")), false) >= edge(t1, true)
                     && edge(headOf(QStringLiteral("Beta")), true) <= edge(t2, false), "Ein Kopf liegt über einer Kachel");
        QCOMPARE(t3->property("role").toString(), QStringLiteral("coordinator"));
        QCOMPARE(t1->property("treeIndent").toReal(), 12.0);
        QCOMPARE(t3->property("treeIndent").toReal(), 0.0);

        // Klick trifft das Fenster dieser Kachel, Strg/Cmd+Ziffer zählt wie die Leiste zeigt.
        QTest::mouseClick(m_win, Qt::LeftButton, {}, sceneCenter(t3));
        QTRY_COMPARE(m_windows->activeRow(), 2);
        QVERIFY(t3->property("selected").toBool() && !t1->property("selected").toBool());
        QTRY_VERIFY(terminalHasFocus());
        shortcut(QKeySequence(QStringLiteral("Ctrl+1")));
        QTRY_COMPARE(m_windows->activeRow(), 3);
        shortcut(QKeySequence(QStringLiteral("Ctrl+3")));
        QTRY_COMPARE(m_windows->activeRow(), 0);
        shortcut(binding(QStringLiteral("actNextSession")));
        QTRY_COMPARE(m_windows->activeRow(), 1);

        // Fortschritt über die echte Sequenz am Bildschirm der Sitzung.
        s[0]->screen()->inputWrite(QByteArray("\x1b]9;4;1;40\x07"));
        QTRY_VERIFY(itemNamed(t1, QStringLiteral("progressTrack"))->isVisible());
        QVERIFY(!itemNamed(t3, QStringLiteral("progressTrack"))->isVisible());
        s[0]->screen()->inputWrite(QByteArray("\x1b]9;4;0;0\x07"));
        QTRY_VERIFY(!itemNamed(t1, QStringLiteral("progressTrack"))->isVisible());

        // Auftrag aus dem Buch: Kennung an der Kachel des Workers, sonst nirgends.
        QVERIFY(m_tasks->assign(m_store->hierarchy(), qtmux::roleaccess::Caller::session(s[2]->uid()),
                                s[0]->uid(), QStringLiteral("Bauen"), {}).ok);
        QTRY_VERIFY(itemNamed(t1, QStringLiteral("taskId"))->isVisible());
        QCOMPARE(itemNamed(t1, QStringLiteral("taskId"))->property("text").toString(), QStringLiteral("A-1"));
        QVERIFY(!itemNamed(t3, QStringLiteral("taskId"))->isVisible());
        // Ein zweites Pane mit eigener Rolle und eigenem Auftrag: Die Kachel spricht weiter für den
        // Worker, der ihren Platz bestimmt, gleich welches Pane den Fokus hat; das zweite nennt sie.
        {
            const int row = m_windows->activeRow();
            QVERIFY(QMetaObject::invokeMethod(m_win, "loadWindowRow", Q_ARG(QVariant, 0)));
            const int panes = m_windows->windows().at(0)->sessionIds().size();
            QVERIFY(QMetaObject::invokeMethod(m_win, "splitPane", Q_ARG(QVariant, int(Qt::Horizontal)), Q_ARG(QVariant, true)));
            QTRY_COMPARE(m_windows->windows().at(0)->sessionIds().size(), panes + 1);
            const int activeId = m_sessions->sessions().last()->id();
            qtmux::Session *second = m_sessions->sessionById(activeId);
            const QString secondUid = second->uid();
            QVERIFY(m_store->setMembership({secondUid, {NodeKind::Project, a.id}, Role::Reviewer, {}}));
            QVERIFY(m_tasks->assign(m_store->hierarchy(), qtmux::roleaccess::Caller::session(s[2]->uid()),
                                    secondUid, QStringLiteral("Lesen"), {}).ok);
            second->screen()->inputWrite(QByteArray("\x1b]9;4;1;70\x07"));
            auto info = [&](const char *k) { return t1->property("info").value<QJSValue>().property(QLatin1String(k)); };
            QTRY_COMPARE(info("others").property(QStringLiteral("length")).toInt(), 1);
            for (qtmux::Session *focus : {second, s[0]}) {
                QVERIFY(QMetaObject::invokeMethod(m_win, "openSessionById", Q_ARG(QVariant, focus->id())));
                QTRY_COMPARE(activePaneSid(), focus->id());
                QVERIFY(sceneStill(m_win));
                QCOMPARE(info("activeSid").toInt(), s[0]->id());
                QCOMPARE(t1->property("role").toString(), QStringLiteral("worker"));
                QCOMPARE(itemNamed(t1, QStringLiteral("taskId"))->property("text").toString(), QStringLiteral("A-1"));
                QVERIFY(!itemNamed(t1, QStringLiteral("progressTrack"))->isVisible());   // der des anderen Panes
                QCOMPARE(info("projectLine").toString(), QStringLiteral("Projekt: Alpha · Worker"));
                QCOMPARE(itemNamed(t1, QStringLiteral("otherNodes"))->property("text").toString(), QStringLiteral("+1"));
                const QString line = t1->property("othersText").toString();
                QVERIFY2(line.contains(QStringLiteral("#%1").arg(second->id())) && line.contains(QStringLiteral("Reviewer"))
                             && line.contains(QStringLiteral("A-2")), qPrintable(line));
                QVariant moved;   // was Ziehen umhängt
                QVERIFY(QMetaObject::invokeMethod(m_win, "memberSidOf", Q_RETURN_ARG(QVariant, moved), Q_ARG(QVariant, 0)));
                QCOMPARE(moved.toInt(), s[0]->id());
            }
            // V3: Das ZWEITE Pane legt vor; ohne Tore wartet die Auslieferung auf den Menschen. Die
            // Kachel nennt es, der eingeklappte Kopf auch. Beta hat keinen Coordinator: das steht
            // an keiner Kachel, darum am Kopf, obwohl er offen ist.
            {
                using qtmux::taskbook::Op;
                const auto who = qtmux::roleaccess::Caller::session(secondUid);
                const qtmux::taskbook::TaskRef ref = m_tasks->book().openFor(secondUid).first().ref;
                qtmux::taskbook::OpArgs args;
                args.commit = QStringLiteral("abcdef0123456789");
                QVERIFY(m_tasks->apply(m_store->hierarchy(), who, ref, Op::Start, {}).ok);
                QVERIFY(m_tasks->apply(m_store->hierarchy(), who, ref, Op::Submit, args).ok);
                QTRY_COMPARE(itemNamed(t1, QStringLiteral("taskId"))->property("text").toString(),
                             QStringLiteral("#%1 A-2").arg(second->id()));
                QVERIFY(itemNamed(t1, QStringLiteral("tileFrame"))->isVisible());
                auto pill = [&](const char *name) {
                    QQuickItem *row = headOf(QString::fromLatin1(name));
                    return row ? itemNamed(row, QStringLiteral("nodeWaiting")) : nullptr;
                };
                QVERIFY(pill("Beta") && pill("Alpha"));
                QTRY_VERIFY(pill("Beta")->isVisible());
                QVERIFY(!pill("Alpha")->isVisible());
                model->setCollapsed(QStringLiteral("project"), a.id, true);
                QTRY_VERIFY(pill("Alpha")->isVisible());
                model->setCollapsed(QStringLiteral("project"), a.id, false);
            }
            // Der Dialog nach dem Ziehen sagt, wer bleibt.
            const QString note = model->moveNote(m_windows->windows().at(0), s[0]->id());
            QVERIFY2(note.contains(QStringLiteral("#%1").arg(second->id())), qPrintable(note));

            // Gleiche Rolle am selben Projekt: Den Auftrag des Reviewers führt sie nicht mehr (V4),
            // damit entfällt das „+1“; ein neuer Auftrag allein bringt es wieder.
            QVERIFY(m_store->setMembership({secondUid, {NodeKind::Project, a.id}, Role::Worker, {}}));
            QTRY_COMPARE(info("others").property(QStringLiteral("length")).toInt(), 0);
            QCOMPARE(itemNamed(t1, QStringLiteral("taskId"))->property("text").toString(), QStringLiteral("A-1"));
            QVERIFY(m_tasks->assign(m_store->hierarchy(), qtmux::roleaccess::Caller::session(s[2]->uid()),
                                    secondUid, QStringLiteral("Mitbauen"), {}).ok);
            QTRY_COMPARE(info("others").property(QStringLiteral("length")).toInt(), 1);
            QVERIFY(t1->property("othersText").toString().contains(QStringLiteral("A-3")));

            QVERIFY(QMetaObject::invokeMethod(m_win, "openSessionById", Q_ARG(QVariant, second->id())));
            QTRY_COMPARE(activePaneSid(), second->id());
            QVERIFY(QMetaObject::invokeMethod(m_win, "closePane"));
            QTRY_COMPARE(m_windows->windows().at(0)->sessionIds().size(), panes);
            QTRY_VERIFY(!itemNamed(t1, QStringLiteral("otherNodes"))->isVisible());
            QVERIFY(QMetaObject::invokeMethod(m_win, "loadWindowRow", Q_ARG(QVariant, row)));
        }

        // Einklappen: Kacheln weg, Fenster bleiben, Fokus bleibt im Terminal; wird das Fenster
        // aktiv, klappt sein Weg auf.
        QTRY_VERIFY(terminalHasFocus());
        QTest::mouseClick(m_win, Qt::LeftButton, {}, sceneCenter(headOf(QStringLiteral("Alpha"))));
        QTRY_VERIFY(!t1->isVisible() && !t3->isVisible());
        QVERIFY(t2->isVisible() && t4->isVisible());
        QCOMPARE(m_windows->count(), 4);
        QVERIFY(terminalHasFocus());
        QVERIFY(QMetaObject::invokeMethod(m_win, "loadWindowRow", Q_ARG(QVariant, 0)));
        QTRY_VERIFY(t1->isVisible() && t3->isVisible());

        // Ziehen: Fenster 4 auf Beta (voll) → Grund am Kopf, nichts ändert sich.
        QVERIFY(sceneStill(m_win));
        QObject *role = nullptr;
        for (QObject *o : m_win->findChildren<QObject *>())
            if (o->property("sessionUid").isValid() && o->property("nodeKind").isValid() && o->inherits("QQuickPopup")) role = o;
        QVERIFY(role);
        // Was die Leiste selbst meldet: Main.qml prüft ein Ziel noch einmal und verdeckte sonst
        // einen Fehler der Leiste.
        QObject *side = nullptr;
        for (QObject *o : m_win->findChildren<QObject *>())
            if (o->metaObject()->indexOfSignal("nodeDropRefused(QString)") >= 0) side = o;
        QVERIFY(side);
        QSignalSpy asked(side, SIGNAL(nodeDropRequested(int,QString,QString)));
        QSignalSpy refused(side, SIGNAL(nodeDropRefused(QString)));
        QVERIFY(asked.isValid() && refused.isValid());
        const QPoint from = sceneCenter(t4);
        QPoint to = sceneCenter(headOf(QStringLiteral("Beta")));
        drag(from, to, false);
        QQuickItem *bar = m_win->contentItem();
        QTRY_VERIFY(itemNamed(bar, QStringLiteral("nodeDropText"))->isVisible());
        QVERIFY2(itemNamed(bar, QStringLiteral("nodeDropText"))->property("text").toString().startsWith(QStringLiteral("✕ Nicht möglich")),
                 qPrintable(itemNamed(bar, QStringLiteral("nodeDropText"))->property("text").toString()));
        QTest::mouseRelease(m_win, Qt::LeftButton, {}, to);
        afterEcho();
        QVERIFY(!role->property("visible").toBool());
        QVERIFY(!m_store->hierarchy().membershipOf(s[3]->uid()));
        QVERIFY(!itemNamed(bar, QStringLiteral("nodeDropText"))->isVisible());
        QCOMPARE(refused.count(), 1);
        QCOMPARE(asked.count(), 0);

        // Über dem eigenen Projekt gibt es kein Ziel: kein Satz, keine Meldung.
        QVERIFY(sceneStill(m_win));
        to = sceneCenter(headOf(QStringLiteral("Alpha")));
        drag(sceneCenter(t1), to, false);
        QVERIFY(sceneStill(m_win));
        QVERIFY(!itemNamed(bar, QStringLiteral("nodeDropText"))->isVisible());
        QTest::mouseRelease(m_win, Qt::LeftButton, {}, to);
        QVERIFY(sceneStill(m_win));
        QCOMPARE(refused.count() + asked.count(), 1);
        QCOMPARE(windowIds(), order);

        // Unterhalb der letzten Kachel losgelassen: Die nächste gehört zu einem Projekt, darum
        // bleibt die Reihenfolge der Fenster, wie sie ist.
        to = sceneCenter(t2) + QPoint(0, int(t2->height()));
        drag(sceneCenter(t4), to);
        QVERIFY(sceneStill(m_win));
        QCOMPARE(refused.count() + asked.count(), 1);
        QCOMPARE(windowIds(), order);

        // Rechtsklick und „×“ treffen das Fenster der Kachel, nicht die Zeile der Leiste.
        QObject *menu = windowMenu();
        QVERIFY(menu);
        QTest::mouseClick(m_win, Qt::RightButton, {}, sceneCenter(t1));
        QTRY_VERIFY(menu->property("visible").toBool());
        QCOMPARE(menu->property("windowId").toInt(), order[0]);
        QMetaObject::invokeMethod(menu, "close");
        QTRY_VERIFY(!menu->property("visible").toBool());

        QVERIFY(QMetaObject::invokeMethod(m_win, "newSession", Q_ARG(QVariant, false)));
        QTRY_COMPARE(m_windows->count(), 5);
        const QString fifth = sessionOfWindow(4)->uid();
        QVERIFY(m_store->setMembership({fifth, {NodeKind::Project, a.id}, Role::Worker, {}}));
        QVERIFY(QMetaObject::invokeMethod(m_win, "loadWindowRow", Q_ARG(QVariant, 4)));
        QTRY_COMPARE(model->rowForSource(4), 3);
        QQuickItem *t5 = tileOf(windowIds().at(4));
        QVERIFY(t5);
        QTRY_VERIFY(t5->property("selected").toBool());
        // Umsortieren im Knoten mit sichtbarer Wirkung: 5 über 1 gezogen steht danach darüber; die
        // Reihenfolge der Fenster selbst bleibt.
        QVERIFY(sceneStill(m_win));
        QVERIFY(sceneCenter(t5).y() > sceneCenter(t1).y());
        const QList<int> five = windowIds();
        drag(sceneCenter(t5), QPoint(sceneCenter(t5).x(), sceneCenter(t1).y() - 8));
        QTRY_VERIFY(tileOf(five.at(4)) && sceneCenter(tileOf(five.at(4))).y() < sceneCenter(tileOf(order[0])).y());
        QVERIFY(sceneCenter(tileOf(five.at(4))).y() > sceneCenter(tileOf(order[2])).y());   // unter dem Coordinator
        QCOMPARE(windowIds(), five);
        t5 = tileOf(five.at(4));
        QVERIFY(sceneStill(m_win));
        QTest::mouseClick(m_win, Qt::LeftButton, {}, t5->mapToScene(QPointF(t5->width() - 20, t5->height() / 2)).toPoint());
        QTRY_COMPARE(m_windows->count(), 4);
        QCOMPARE(windowIds(), order);
        m_store->clearMembership(fifth);
        QVERIFY(QMetaObject::invokeMethod(m_win, "loadWindowRow", Q_ARG(QVariant, 0)));

        // Auf Alpha: Der Dialog öffnet mit dem Ziel vorbelegt; geändert ist noch nichts.
        QVERIFY(sceneStill(m_win));
        drag(sceneCenter(t4), sceneCenter(headOf(QStringLiteral("Alpha"))));
        QTRY_VERIFY(role->property("opened").toBool());
        QCOMPARE(role->property("sessionUid").toString(), s[3]->uid());
        QCOMPARE(role->property("nodeId").toString(), QStringLiteral("alpha"));
        QVERIFY(!m_store->hierarchy().membershipOf(s[3]->uid()));
        // Dass Esc hier schließt und der Fokus ins Terminal zurückgeht: escLeavesTheRoleDialog.
        QMetaObject::invokeMethod(role, "close");
        QTRY_VERIFY(!role->property("visible").toBool());

        // „Verschieben nach“ im Kontextmenü führt an dieselbe Stelle: derselbe Dialog, dasselbe Ziel.
        QTest::mouseClick(m_win, Qt::RightButton, {}, sceneCenter(t4));
        QTRY_VERIFY(menu->property("visible").toBool());
        const QVariantList targets = menu->property("moveTargets").toList();
        QStringList names;
        for (const QVariant &t : targets) names << t.toMap().value("label").toString();
        names.removeAll(QStringLiteral("Probe"));   // aus einem früheren Fall
        QCOMPARE(names, (QStringList{QStringLiteral("Alpha (Werkstatt)"), QStringLiteral("Beta"), QStringLiteral("Familie Werkstatt")}));
        QMetaObject::invokeMethod(menu, "close");
        QTRY_VERIFY(!menu->property("visible").toBool());
        emitMove(menu, order[3], m_windows->windowById(order[3])->sessionIds().value(0), QStringLiteral("project"), QStringLiteral("alpha"));
        QTRY_VERIFY(role->property("opened").toBool());
        QCOMPARE(role->property("sessionUid").toString(), s[3]->uid());
        QCOMPARE(role->property("nodeId").toString(), QStringLiteral("alpha"));
        QMetaObject::invokeMethod(role, "close");
        QTRY_VERIFY(!role->property("visible").toBool());

        // Tastatur (V7): Der Rahmen folgt den Pfeilen, Enter öffnet das Fenster, Esc gibt ab. Die
        // Tasten gehen direkt an das Element, der Fall braucht kein aktives Fenster.
        auto *nav = m_win->findChild<QQuickItem *>(QStringLiteral("sidebarNavigator"));
        QVERIFY(nav);
        QQuickItem *leiste = nav->parentItem();
        auto key = [&](Qt::Key k) { sendKey(k, {}, nav); };
        QVERIFY(QMetaObject::invokeMethod(leiste, "enterNavigation"));
        QVERIFY(nav->hasFocus());
        QCOMPARE(leiste->property("navKey").toString(), QStringLiteral("w:%1").arg(order[0]));
        key(Qt::Key_Left);
        QCOMPARE(leiste->property("navKey").toString(), QStringLiteral("p:alpha"));
        key(Qt::Key_Left);
        QVERIFY(model->isCollapsed(QStringLiteral("project"), QStringLiteral("alpha")));
        QCOMPARE(leiste->property("navKey").toString(), QStringLiteral("p:alpha"));
        key(Qt::Key_Right);
        QVERIFY(!model->isCollapsed(QStringLiteral("project"), QStringLiteral("alpha")));
        key(Qt::Key_Right);
        QCOMPARE(leiste->property("navKey").toString(), QStringLiteral("w:%1").arg(order[2]));
        key(Qt::Key_Menu);
        QTRY_VERIFY(menu->property("visible").toBool());
        QCOMPARE(menu->property("windowId").toInt(), order[2]);
        QMetaObject::invokeMethod(menu, "close");
        QTRY_VERIFY(!menu->property("visible").toBool());
        // Nach dem Menü geht es an derselben Zeile weiter.
        // Ein Popup gibt den Fokus nur im aktiven Fenster zurück; sonst tut es hier der Test.
        if (!keysArrive()) nav->forceActiveFocus();
        QVERIFY(nav->hasFocus());
        QCOMPARE(leiste->property("navKey").toString(), QStringLiteral("w:%1").arg(order[2]));
        key(Qt::Key_Return);
        QTRY_COMPARE(m_windows->activeRow(), 2);
        QTRY_VERIFY(!nav->hasFocus() && leiste->property("navKey").toString().isEmpty());
        // Erst wenn das Öffnen des Fensters seinen Fokus gesetzt hat, sagt der Verlust etwas über Esc.
        auto stays = [&] {
            QMetaObject::invokeMethod(leiste, "enterNavigation");
            for (int i = 0; i < 5; ++i) QCoreApplication::processEvents();
            return nav->hasFocus();
        };
        QTRY_VERIFY(stays());
        key(Qt::Key_Escape);
        QTRY_VERIFY(!nav->hasFocus());

        // Bei allem blieb die Reihenfolge der Fenster selbst (MCP, Speichern) unberührt.
        QCOMPARE(windowIds(), order);
        const QStringList ws = m_qmlWarnings.mid(w0);
        for (auto *x : s) m_store->clearMembership(x->uid());
        QTRY_VERIFY(!model->hasStructure());
        // Projekte ohne Fenster behalten ihren Kopf (V7); fort sind sie erst ohne Projekt.
        QTRY_VERIFY(headOf(QStringLiteral("Alpha")) && headOf(QStringLiteral("Werkstatt")));
        // Kopien: Die Listen des Speichers ändern sich beim Entfernen.
        const QList<qtmux::hierarchy::Project> projects = m_store->hierarchy().projects();
        for (const auto &p : projects) QVERIFY(m_store->removeProject(p.id));
        const QList<qtmux::hierarchy::Family> families = m_store->hierarchy().families();
        for (const auto &f : families) QVERIFY(m_store->removeFamily(f.id));
        QTRY_VERIFY(!model->hasNodes() && !headOf(QStringLiteral("Alpha")) && !headOf(QStringLiteral("Werkstatt")));
        QTRY_COMPARE((QList<int>{model->sourceRow(0), model->sourceRow(3)}), (QList<int>{0, 3}));
        QVERIFY2(ws.isEmpty(), qPrintable(ws.join(QLatin1Char('\n'))));
        SKIP_IF_ACTIVE_AGAINST_ORDER();
    }

    // Esc im Rollen-Dialog über dem Terminal: Er schließt, die Tastatur geht zurück ins Terminal.
    // Beides hängt am aktiven Fenster (ein Popup gibt nur einen Fokus zurück, den es hatte).
    void escLeavesTheRoleDialog()
    {
        NEEDS_ACTIVE_WINDOW();
        showWindow(0);
        QTRY_VERIFY(terminalHasFocus());
        QObject *role = nullptr;
        for (QObject *o : m_win->findChildren<QObject *>())
            if (o->property("sessionUid").isValid() && o->property("nodeKind").isValid() && o->inherits("QQuickPopup")) role = o;
        QVERIFY(role);
        qtmux::hierarchy::Project p;
        p.id = QStringLiteral("esc");
        p.name = QStringLiteral("Esc");
        QVERIFY(m_store->upsertProject(p));
        QVERIFY(QMetaObject::invokeMethod(m_win, "moveWindowToNode", Q_ARG(QVariant, 0),
                                          Q_ARG(QVariant, QStringLiteral("project")), Q_ARG(QVariant, p.id)));
        QTRY_VERIFY(role->property("opened").toBool());
        QVERIFY2(!terminalHasFocus(), "Positivkontrolle: Im Dialog liegt die Tastatur im Dialog");
        QTest::keyClick(m_win, Qt::Key_Escape);
        QTRY_VERIFY(!role->property("visible").toBool());
        QTRY_VERIFY(terminalHasFocus());
        QVERIFY(!m_store->hierarchy().membershipOf(sessionOfWindow(0)->uid()));
        QVERIFY(m_store->removeProject(p.id));
    }

    // Befund des Owners: „Später“ nahm den Vorschlag auf jedem Weg fort, und „Rolle und Zugehörigkeit“ bot
    // kein Projekt aus dem Verzeichnis der Sitzung an. Am echten Fenster: Später → der Hinweis ist fort,
    // der Menüweg zeigt den Vorschlag; Eintrag „Projekt aus …“ → Projekt anlegen → zurück, vorbelegt.
    void projectFromTheRoleDialog()
    {
        showWindow(0);
        auto *setup = m_win->findChild<qtmux::RoleSetup *>();
        QObject *role = nullptr, *project = nullptr;
        for (QObject *o : m_win->findChildren<QObject *>()) {
            if (!o->inherits("QQuickPopup")) continue;
            if (o->property("sessionUid").isValid() && o->property("nodeKind").isValid()) role = o;
            if (o->property("onRequestOnly").isValid()) project = o;
        }
        QVERIFY(setup && role && project);
        qtmux::Session *s = sessionOfWindow(0);
        const QString was = s->workingDirectory();
        QTemporaryDir place;
        const QString dir = place.filePath(QStringLiteral("geraet"));
        QVERIFY(QDir().mkpath(dir));
        const auto tidy = qScopeGuard([&] {
            for (QObject *d : {role, project}) QMetaObject::invokeMethod(d, "close");
            const auto all = m_store->hierarchy().projects();
            for (const auto &p : all) m_store->removeProject(p.id);
            m_windows->setWindowGroup(0, QString());
            s->write("cd " + was.toLocal8Bit() + "\r");
            (void)QTest::qWaitFor([&] { return s->workingDirectory() == was; }, 5000);
        });
        s->write("\r");   // was frühere Fälle ohne Enter tippten, steht sonst vor dem Befehl
        s->write("cd " + dir.toLocal8Bit() + "\r");
        QTRY_VERIFY2_WITH_TIMEOUT(folderOf(s).endsWith(QStringLiteral("/geraet")), qPrintable(sessionReport()), 15000);

        m_windows->setWindowGroup(0, QStringLiteral("Spaeterprobe"));
        setup->refreshProposals();
        auto hint = [&] { QQuickItem *h = child("projectHint"); return h && h->isVisible(); };
        QTRY_VERIFY(hint());
        setup->postponeProposal(QStringLiteral("group:Spaeterprobe"));
        QTRY_VERIFY(!hint());
        QVERIFY(QMetaObject::invokeMethod(m_win, "openProjectDialog", Q_ARG(QVariant, true)));
        QTRY_VERIFY(project->property("opened").toBool());
        QCOMPARE(project->property("current").toMap().value("key").toString(), QStringLiteral("group:Spaeterprobe"));
        QVERIFY(QMetaObject::invokeMethod(project, "close"));
        QTRY_VERIFY(!project->property("visible").toBool());
        m_windows->setWindowGroup(0, QString());

        for (const bool create : {false, true}) {
            QVERIFY(QMetaObject::invokeMethod(role, "openFor", Q_ARG(QVariant, s->uid()), Q_ARG(QVariant, QVariant()),
                                              Q_ARG(QVariant, QVariant()), Q_ARG(QVariant, QVariant())));
            QTRY_VERIFY(role->property("opened").toBool());
            QCOMPARE(role->property("sessionUid").toString(), s->uid());
            QQuickItem *box = nullptr;
            QList<QQuickItem *> all;
            allItems(role->property("contentItem").value<QQuickItem *>(), all);
            for (QQuickItem *i : all) if (i->objectName() == QLatin1String("nodeBox")) box = i;
            QVERIFY(box);
            const QVariantList choices = box->property("model").toList();
            QCOMPARE(choices.last().toMap().value("label").toString(), QStringLiteral("Projekt aus „geraet“ anlegen …"));
            QObject *popup = box->property("popup").value<QObject *>();
            QVERIFY(QMetaObject::invokeMethod(popup, "open"));
            QTRY_VERIFY(popup->property("opened").toBool());
            QVERIFY(QMetaObject::invokeMethod(box, "activated", Q_ARG(int, int(choices.size()) - 1)));
            QTRY_VERIFY(project->property("opened").toBool());
            QTRY_VERIFY(!role->property("visible").toBool());
            QCOMPARE(project->property("current").toMap().value("name").toString(), QStringLiteral("geraet"));
            if (create) {
                QVERIFY(dialogsSettled(project));
                QVERIFY(QMetaObject::invokeMethod(project, "createProject"));
            } else {
                QVERIFY(QMetaObject::invokeMethod(project, "close"));
            }
            // Zurück im Rollen-Dialog derselben Sitzung.
            QTRY_VERIFY(role->property("opened").toBool() && !project->property("visible").toBool());
            QCOMPARE(role->property("sessionUid").toString(), s->uid());
            QCOMPARE(role->property("nodeKind").toString(), create ? QStringLiteral("project") : QStringLiteral("none"));
            QCOMPARE(m_store->hierarchy().projects().size(), create ? 1 : 0);
            if (create) {
                QCOMPARE(role->property("nodeId").toString(), m_store->hierarchy().projects().first().id);
                QVERIFY(m_store->hierarchy().membershipOf(s->uid()));
            }
            // Ein späteres „Projekt anlegen“ führt nicht noch einmal hierher.
            QVERIFY(QMetaObject::invokeMethod(role, "close"));
            QTRY_VERIFY(!role->property("visible").toBool());
            QVERIFY(QMetaObject::invokeMethod(m_win, "openProjectDialog", Q_ARG(QVariant, true)));
            QTRY_VERIFY(project->property("opened").toBool());
            QVERIFY(QMetaObject::invokeMethod(project, "close"));
            QTRY_VERIFY(!project->property("visible").toBool());
            QCoreApplication::processEvents();
            QVERIFY(!role->property("visible").toBool());
        }
    }

    // Befund des Owners: Wer ein Fenster der GRUPPE „geraet“ zuweist, bekommt die Gruppe und keinen Dialog
    // zum gleichnamigen PROJEKT. Es kommt nur ein Hinweis, und der führt in das vorhandene Projekt.
    // Befund des Owners: Ohne ein einziges Projekt fehlte „Rolle und Zugehörigkeit …“ im Kontextmenü. Der Weg mit
    // der Maus vom Menü bis zum ersten Projekt.
    void roleEntryWithoutAnyProject()
    {
        showWindow(0);
        QVERIFY(!sidebarModel()->hasStructure());
        QObject *role = nullptr, *project = nullptr;
        for (QObject *o : m_win->findChildren<QObject *>()) {
            if (!o->inherits("QQuickPopup")) continue;
            if (o->property("sessionUid").isValid() && o->property("nodeKind").isValid()) role = o;
            if (o->property("onRequestOnly").isValid()) project = o;
        }
        QObject *menu = windowMenu();
        QVERIFY(menu && role && project);
        QVariant spoken;
        QVERIFY(QMetaObject::invokeMethod(m_win, "memberSidOf", Q_RETURN_ARG(QVariant, spoken), Q_ARG(QVariant, 0)));
        qtmux::Session *s = m_sessions->sessionById(spoken.toInt());
        QVERIFY(s);
        const QString was = s->workingDirectory();
        QTemporaryDir place;
        const QString dir = place.filePath(QStringLiteral("erstes"));
        QVERIFY(QDir().mkpath(dir));
        const auto tidy = qScopeGuard([&] {
            for (QObject *d : {menu, role, project}) QMetaObject::invokeMethod(d, "close");
            const auto all = m_store->hierarchy().projects();
            for (const auto &p : all) m_store->removeProject(p.id);
            s->write("cd " + was.toLocal8Bit() + "\r");
            (void)QTest::qWaitFor([&] { return s->workingDirectory() == was; }, 5000);
        });
        s->write("\r");
        s->write("cd " + dir.toLocal8Bit() + "\r");
        QTRY_VERIFY2_WITH_TIMEOUT(folderOf(s).endsWith(QStringLiteral("/erstes")), qPrintable(sessionReport()), 15000);
        QTRY_VERIFY(tileOf(m_windows->windowAt(0) ? qobject_cast<qtmux::Window *>(m_windows->windowAt(0))->id() : -1));
        QVERIFY(sceneStill(m_win));
        QTest::mouseClick(m_win, Qt::RightButton, {}, sceneCenter(tileOf(qobject_cast<qtmux::Window *>(m_windows->windowAt(0))->id())));
        QTRY_VERIFY2(menu->property("opened").toBool(), qPrintable(QStringLiteral("Klick auf %1, Maus trifft %2").arg(QDebug::toString(sceneCenter(tileOf(qobject_cast<qtmux::Window *>(m_windows->windowAt(0))->id()))), QDebug::toString(m_win->contentItem()->childAt(60, 160)))));
        QQuickItem *entry = nullptr;
        for (int i = 0; i < menu->property("count").toInt(); ++i) {
            QQuickItem *it = nullptr;
            QMetaObject::invokeMethod(menu, "itemAt", Q_RETURN_ARG(QQuickItem *, it), Q_ARG(int, i));
            if (it && it->property("text").toString() == QStringLiteral("Rolle und Zugehörigkeit …")) entry = it;
        }
        QVERIFY(entry && entry->isVisible() && entry->height() > 10);
        QVERIFY(menu->property("moveTargets").toList().isEmpty());
        QVERIFY(QMetaObject::invokeMethod(entry, "triggered"));
        QMetaObject::invokeMethod(menu, "close");
        QTRY_VERIFY(role->property("opened").toBool());
        // Ohne Projekt keine Rollenliste, sondern ein Satz und der Weg zum ersten.
        const auto part = [&](const char *n) {
            QList<QQuickItem *> all;
            allItems(role->property("contentItem").value<QQuickItem *>(), all);
            for (QQuickItem *i : all) if (i->objectName() == QLatin1String(n)) return i;
            return static_cast<QQuickItem *>(nullptr);
        };
        // Keine offene Liste vom letzten Mal: Sie verdeckte Satz und Knopf, und der Klick unten träfe ihren Eintrag.
        QVERIFY(!part("nodeBox")->property("popup").value<QObject *>()->property("visible").toBool());
        QVERIFY(part("bareNote") && part("bareNote")->isVisible());
        QVERIFY(part("role-worker") && !part("role-worker")->isVisible());
        QVERIFY(!part("applyButton")->isVisible() && !part("capabilities")->isVisible());
        QTRY_VERIFY(!role->property("settling").toBool());
        QVERIFY(sceneStill(m_win));
        if (const QString d = qEnvironmentVariable("QTMUX_SIDEBAR_SHOT_DIR"); !d.isEmpty())
            m_win->grabWindow().save(d + QStringLiteral("/rolle-ohne-projekt.png"));
        QTest::mouseClick(m_win, Qt::LeftButton, {}, sceneCenter(part("bareCreate")));
        QTRY_VERIFY(project->property("opened").toBool() && !role->property("visible").toBool());
        QCOMPARE(project->property("current").toMap().value("name").toString(), QStringLiteral("erstes"));
        QVERIFY(dialogsSettled(project));
        QVERIFY(QMetaObject::invokeMethod(project, "createProject"));
        QTRY_VERIFY(role->property("opened").toBool() && !project->property("visible").toBool());
        QCOMPARE(m_store->hierarchy().projects().size(), 1);
        QCOMPARE(role->property("nodeId").toString(), m_store->hierarchy().projects().first().id);
        QVERIFY(!part("bareNote")->isVisible() && part("role-worker")->isVisible());
        // Der geklickte Knopf ist jetzt unsichtbar; das Fenster behält die Tastatur trotzdem.
        QVERIFY(!keysArrive() || (m_win->activeFocusItem() && m_win->contentItem()->hasActiveFocus()));
        QVERIFY(!terminalHasFocus());
        QVERIFY(QMetaObject::invokeMethod(role, "close"));
        QTRY_VERIFY(!role->property("visible").toBool());

        // Solange „Projekt anlegen“ offen ist, baut die Übersicht dahinter nicht um.
        QVERIFY(QMetaObject::invokeMethod(m_win, "toggleOverview"));
        QObject *view = nullptr;
        QTRY_VERIFY([&] {
            for (QObject *o : m_win->findChildren<QObject *>())
                if (o->property("frozen").isValid() && o->property("dialogOpen").isValid()) view = o;
            return view != nullptr;
        }());
        QVERIFY(!view->property("frozen").toBool());
        QVERIFY(QMetaObject::invokeMethod(m_win, "openProjectDialog", Q_ARG(QVariant, true)));
        QTRY_VERIFY(project->property("opened").toBool());
        QVERIFY(view->property("frozen").toBool());
        QVERIFY(QMetaObject::invokeMethod(project, "close"));
        QTRY_VERIFY(!project->property("visible").toBool());
        QTRY_VERIFY(!view->property("frozen").toBool());
        QVERIFY(QMetaObject::invokeMethod(m_win, "toggleOverview"));
    }
    // Vom Rollen-Dialog in die Projekteinstellungen und zurück, im kleinsten Fenster: abgebrochen, Profil angelegt,
    // Profil entfernt, übernommen. Einmal mit der Maus, einmal nur mit Tasten, mit und ohne Übersicht dahinter.
    void profileFromTheRoleDialog_data()
    {
        QTest::addColumn<bool>("keys");
        QTest::addColumn<bool>("overview");
        QTest::newRow("maus") << false << false;
        QTest::newRow("tasten") << true << false;
        QTest::newRow("maus-uebersicht") << false << true;
        QTest::newRow("tasten-uebersicht") << true << true;
    }
    void profileFromTheRoleDialog()
    {
        QFETCH(bool, keys);
        QFETCH(bool, overview);
        if (keys) NEEDS_ACTIVE_WINDOW();
        showWindow(0);
        QObject *role = byId(QStringLiteral("roleDialog")), *settings = byId(QStringLiteral("projectSettingsDialog"));
        QVERIFY(role && settings);
        const QString who = sessionOfWindow(0)->uid();
        qtmux::hierarchy::Project stored, chosen;
        stored.id = stored.name = QStringLiteral("gespeichert");
        chosen.id = chosen.name = QStringLiteral("gewaehlt");
        QVERIFY(m_store->upsertProject(stored) && m_store->upsertProject(chosen));
        const qtmux::hierarchy::Membership member{who, {qtmux::hierarchy::NodeKind::Project, stored.id}, qtmux::hierarchy::Role::Worker, {}};
        QVERIFY(m_store->setMembership(member));
        const QSize was = m_win->size();
        const auto tidy = qScopeGuard([&] {
            for (QObject *d : {settings, role}) QMetaObject::invokeMethod(d, "close");
            QMetaObject::invokeMethod(role, "close");
            if (overviewOpen()) call("toggleOverview");
            m_store->clearMembership(who);
            m_store->removeProject(stored.id);
            m_store->removeProject(chosen.id);
            m_win->resize(was);
        });
        m_win->resize(m_win->minimumSize());
        if (overview) openOverview();

        const auto part = [&](QObject *d, const char *n) { return itemNamed(d->property("contentItem").value<QQuickItem *>(), QString::fromLatin1(n)); };
        const auto only = [&](QObject *up, QObject *down) {
            return QTest::qWaitFor([&] { return up->property("opened").toBool() && !down->property("visible").toBool(); }, 3000)
                   && dialogsSettled(up) && (!keysArrive() || !terminalHasFocus());
        };
        // Wie ein Mensch: Mit der Tastatur trägt der Knopf den Fokusring, und Enter löst ihn aus. Mit der Maus wird erst
        // hingerollt (das kleinste Fenster zeigt nicht alles) und dann getroffen, was im Bild steht.
        const auto hit = [&](QObject *d, const char *n) {
            QQuickItem *b = part(d, n);
            if (!b || !b->isVisible() || !b->isEnabled()) { qWarning() << n << "ist nicht da oder nicht frei"; return false; }
            b->forceActiveFocus(keys ? Qt::TabFocusReason : Qt::OtherFocusReason);
            QCoreApplication::processEvents();
            if (!sceneStill(m_win)) return false;
            if (!keysArrive()) rollTo(b);   // sonst rollt der Fokus hin
            for (QQuickItem *p = b->parentItem(); p; p = p->parentItem())
                if (p->clip() && !p->mapRectToScene(QRectF(0, 0, p->width(), p->height())).contains(sceneCenter(b))) {
                    qWarning() << n << "ist hinausgerollt" << sceneCenter(b);
                    return false;
                }
            if (keys) QTest::keyClick(m_win, Qt::Key_Return);
            else QTest::mouseClick(m_win, Qt::LeftButton, {}, sceneCenter(b));
            return true;
        };
        const auto same = [&](const QString &profile) {
            return role->property("sessionUid").toString() == who && role->property("nodeId").toString() == chosen.id
                   && role->property("role").toString() == QLatin1String("reviewer") && role->property("reviewProfile").toString() == profile;
        };
        const auto untouched = [&] {
            const auto m = m_store->hierarchy().membershipOf(who);
            return m && m->node.id == stored.id && m->role == qtmux::hierarchy::Role::Worker;
        };
        // Profil anlegen und speichern; mit Tasten ist das Speichern ein Enter aus dem Feld.
        const auto create = [&](const QString &name) {
            if (!hit(settings, "addProfile")) return false;
            if (!QTest::qWaitFor([&] { return part(settings, "profileName") != nullptr; })) return false;
            QQuickItem *field = part(settings, "profileName");
            field->forceActiveFocus();
            if (keysArrive()) {
                typeText(m_win, name);
            } else {
                field->setProperty("text", name);
                QMetaObject::invokeMethod(field, "textEdited");
            }
            if (!QTest::qWaitFor([&] { return settings->property("canApply").toBool(); }) || !dialogsSettled(settings)) return false;
            if (!keys) return hit(settings, "settingsApply");
            QTest::keyClick(m_win, Qt::Key_Return);
            return true;
        };
        const auto choose = [&](int index) {
            QQuickItem *box = part(role, "profileBox");
            box->setProperty("currentIndex", index);
            return QMetaObject::invokeMethod(box, "activated", Q_ARG(int, index));
        };

        QVERIFY(QMetaObject::invokeMethod(role, "openFor", Q_ARG(QVariant, who), Q_ARG(QVariant, QStringLiteral("project")),
                                          Q_ARG(QVariant, chosen.id), Q_ARG(QVariant, QStringLiteral("reviewer"))));
        QVERIFY(only(role, settings));
        QVERIFY(!part(role, "profileBox")->isEnabled());   // der Fall des Owners: nur „ohne Prüfprofil“

        // Hin und abgebrochen. Esc schließt nur das Oberste.
        QVERIFY(hit(role, "settingsButton"));
        QVERIFY(only(settings, role));
        QCOMPARE(settings->property("projectId").toString(), chosen.id);
        if (keys) QTest::keyClick(m_win, Qt::Key_Escape);
        else QVERIFY(hit(settings, "settingsCancel"));
        QVERIFY(only(role, settings));
        QVERIFY(same(QString()) && untouched());

        // Hin, Profil angelegt, zurück, wählbar.
        QVERIFY(hit(role, "settingsButton") && only(settings, role));
        QVERIFY(create(QStringLiteral("sicherheit")));
        QVERIFY(only(role, settings));
        QVERIFY(same(QString()) && untouched());
        QCOMPARE(m_store->hierarchy().project(chosen.id)->reviewProfiles, QStringList{QStringLiteral("sicherheit")});
        QCOMPARE(role->property("profiles").toStringList(), QStringList({QString(), QStringLiteral("sicherheit")}));
        QVERIFY(part(role, "profileBox")->isEnabled());
        if (keysArrive()) QVERIFY2(part(role, "profileBox")->hasActiveFocus(), "Nach dem Anlegen steht die Tastatur am Prüfprofil");
        QVERIFY(choose(1) && same(QStringLiteral("sicherheit")));

        // Das gewählte fällt in den Einstellungen weg.
        QVERIFY(hit(role, "settingsButton") && only(settings, role));
        QVERIFY(hit(settings, "profileRemove"));
        QTRY_VERIFY(settings->property("canApply").toBool());
        QVERIFY(dialogsSettled(settings) && hit(settings, "settingsApply"));
        QVERIFY(only(role, settings));
        QVERIFY(same(QString()) && untouched());
        QCOMPARE(part(role, "profileNote")->property("text").toString(),
                 QStringLiteral("Das Prüfprofil „sicherheit“ gibt es hier nicht. Es ist auf „ohne Prüfprofil“ zurückgesetzt."));

        // Noch einmal anlegen, wählen, übernehmen.
        QVERIFY(hit(role, "settingsButton") && only(settings, role));
        QVERIFY(create(QStringLiteral("sicherheit")) && only(role, settings) && choose(1));
        QVERIFY(dialogsSettled(role) && hit(role, "applyButton"));
        QTRY_VERIFY(!role->property("visible").toBool());
        const auto m = m_store->hierarchy().membershipOf(who);
        QVERIFY(m);
        QCOMPARE(m->node.id, chosen.id);
        QCOMPARE(m->reviewProfile, QStringLiteral("sicherheit"));
        const auto home = [&] { return overview ? overviewHasFocus() : terminalHasFocus(); };
        if (keysArrive()) QTRY_VERIFY(home());

        // Projekteinstellungen auf ihrem eigenen Weg führen nicht hierher.
        QVERIFY(QMetaObject::invokeMethod(m_win, "openProjectSettings", Q_ARG(QVariant, chosen.id)));
        QVERIFY(only(settings, role));
        QVERIFY(QMetaObject::invokeMethod(settings, "close"));
        QTRY_VERIFY(!settings->property("visible").toBool());
        QCoreApplication::processEvents();
        QVERIFY(!role->property("visible").toBool());
        if (keysArrive()) QTRY_VERIFY(home());

        // Das Projekt ist inzwischen fort: ein Hinweis, und der Rollen-Dialog bleibt.
        QVERIFY(QMetaObject::invokeMethod(role, "openFor", Q_ARG(QVariant, who), Q_ARG(QVariant, QVariant()), Q_ARG(QVariant, QVariant()), Q_ARG(QVariant, QVariant())));
        QVERIFY(only(role, settings));
        QVERIFY(QMetaObject::invokeMethod(role, "settingsRequested", Q_ARG(QString, QStringLiteral("gibt-es-nicht"))));
        QVERIFY(only(role, settings));
        if (keys) QTest::keyClick(m_win, Qt::Key_Escape);
        else QVERIFY(hit(role, "cancelButton"));
        QTRY_VERIFY(!role->property("visible").toBool());
        if (keysArrive()) QTRY_VERIFY(home());
    }
    // Der andere Weg (QTMUX-187): Ein Schritt hat keinen Prüfer; „Sitzung zum Tester machen …“ führt in den
    // Rollen-Dialog und zurück, auch nach „Abbrechen“ und über dessen Wegweiser. Der Entwurf bleibt.
    void checkerFromTheSettings()
    {
        using namespace qtmux::hierarchy;
        showWindow(0);
        QObject *role = byId(QStringLiteral("roleDialog")), *settings = byId(QStringLiteral("projectSettingsDialog"));
        const QString who = sessionOfWindow(0)->uid(), id = QStringLiteral("pruefer");
        Project p;
        p.id = p.name = id;
        p.reviewProfiles = QStringList{QStringLiteral("genau")};
        p.gates = {Gate{GateKind::Review, QStringLiteral("genau"), QStringLiteral("g1"), QStringLiteral("Lesen"), {}}};
        QVERIFY(m_store->upsertProject(p));
        const auto tidy = qScopeGuard([&] {
            settings->setProperty("away", false);
            for (QObject *d : {role, settings}) QMetaObject::invokeMethod(d, "close");
            m_store->clearMembership(who);
            m_store->removeProject(id);
        });
        const auto part = [&](QObject *d, const char *n) { return itemNamed(d->property("contentItem").value<QQuickItem *>(), QString::fromLatin1(n)); };
        const auto only = [&](QObject *up, QObject *down) {
            return QTest::qWaitFor([&] { return up->property("opened").toBool() && !down->property("visible").toBool(); }, 3000)
                   && dialogsSettled(up) && (!keysArrive() || !terminalHasFocus());
        };
        const auto press = [&](QObject *d, const char *n) {
            QQuickItem *b = part(d, n);
            return b && b->isVisible() && b->isEnabled() && QMetaObject::invokeMethod(b, "clicked");
        };
        const auto toRole = [&] {
            if (!press(settings, "makeChecker")) return false;
            QObject *menu = nullptr;
            for (QObject *o : settings->findChildren<QObject *>(QStringLiteral("makeCheckerMenu"))) if (o->property("visible").toBool()) menu = o;
            QQuickItem *entry = nullptr;
            for (int i = 0; menu && i < menu->property("count").toInt(); ++i) {
                QQuickItem *it = nullptr;
                QMetaObject::invokeMethod(menu, "itemAt", Q_RETURN_ARG(QQuickItem *, it), Q_ARG(int, i));
                if (it && it->property("modelData").toMap().value(QStringLiteral("uid")).toString() == who) entry = it;
            }
            return entry && QMetaObject::invokeMethod(entry, "triggered") && only(role, settings);
        };
        const auto kept = [&] { return only(settings, role) && part(settings, "stepName") && part(settings, "stepName")->property("text").toString() == QStringLiteral("Anders"); };

        QVERIFY(QMetaObject::invokeMethod(m_win, "openProjectSettings", Q_ARG(QVariant, id)));
        QVERIFY(only(settings, role));
        part(settings, "stepName")->setProperty("text", QStringLiteral("Anders"));
        QMetaObject::invokeMethod(part(settings, "stepName"), "textEdited");

        QVERIFY(toRole());
        QCOMPARE(role->property("nodeId").toString(), id);
        QCOMPARE(role->property("role").toString(), QStringLiteral("reviewer"));
        QCOMPARE(role->property("reviewProfile").toString(), QStringLiteral("genau"));
        QVERIFY(press(role, "cancelButton") && kept());
        QVERIFY(part(settings, "noChecker")->isVisible());

        // Der Wegweiser des Rollen-Dialogs zu den Prüfprofilen lädt nicht neu.
        QVERIFY(toRole() && press(role, "settingsButton") && only(settings, role));
        QCOMPARE(settings->property("place").toString(), QStringLiteral("@profiles"));
        QVERIFY(QMetaObject::invokeMethod(settings, "choose", Q_ARG(QVariant, QStringLiteral("g1"))) && kept());

        QVERIFY(toRole() && press(role, "applyButton") && kept());
        QCOMPARE(m_store->hierarchy().membershipOf(who)->reviewProfile, QStringLiteral("genau"));
        QTRY_VERIFY(!part(settings, "noChecker")->isVisible());
        QVERIFY(dialogsSettled(settings) && press(settings, "settingsApply"));
        QTRY_VERIFY(!settings->property("visible").toBool());
        QVERIFY(!role->property("visible").toBool());
        QCOMPARE(m_store->hierarchy().project(id)->gates.first().name, QStringLiteral("Anders"));
        if (keysArrive()) QTRY_VERIFY(terminalHasFocus() && m_win->activeFocusItem());
    }
    // Fenster schließen oder QTmux beenden mit ungespeichertem Entwurf (QTMUX-187): Es fragt erst der Dialog, und nur er.
    void closingAsksForTheDraftFirst()
    {
        using namespace qtmux::hierarchy;
        showWindow(0);
        QObject *role = byId(QStringLiteral("roleDialog")), *settings = byId(QStringLiteral("projectSettingsDialog")), *quit = byId(QStringLiteral("quitConfirmDialog"));
        const QString who = sessionOfWindow(0)->uid(), id = QStringLiteral("entwurf");
        const QVariant asked = m_win->property("confirmQuit");
        Project p;
        p.id = p.name = id;
        p.gates = {Gate{GateKind::Test, {}, QStringLiteral("g1"), QStringLiteral("Test"), {}}};
        QVERIFY(m_store->upsertProject(p));
        const auto tidy = qScopeGuard([&] {
            settings->setProperty("away", false);
            m_win->setProperty("confirmQuit", asked);
            for (QObject *d : {role, settings, quit}) QMetaObject::invokeMethod(d, "close");
            m_store->clearMembership(who);
            m_store->removeProject(id);
        });
        const auto part = [&](const char *n) { return itemNamed(settings->property("contentItem").value<QQuickItem *>(), QString::fromLatin1(n)); };
        const auto asksOnlyHere = [&] {
            return QTest::qWaitFor([&] { return settings->property("asking").toBool(); }) && settings->property("visible").toBool()
                   && !quit->property("visible").toBool() && m_win->isVisible();
        };
        const auto edit = [&] {
            part("stepName")->setProperty("text", QStringLiteral("Anders"));
            return QMetaObject::invokeMethod(part("stepName"), "textEdited");
        };
        QVERIFY(QMetaObject::invokeMethod(m_win, "openProjectSettings", Q_ARG(QVariant, id)));
        QTRY_VERIFY(settings->property("opened").toBool());
        QVERIFY(edit());
        m_win->close();
        QVERIFY(asksOnlyHere());
        QVERIFY(dialogsSettled(settings) && QMetaObject::invokeMethod(part("settingsCancel"), "clicked"));      // weiter bearbeiten
        QVERIFY(QMetaObject::invokeMethod(m_win, "requestQuit"));
        QVERIFY(asksOnlyHere());
        QVERIFY(dialogsSettled(settings) && QMetaObject::invokeMethod(part("settingsCancel"), "clicked"));
        // Wartet der Entwurf hinter dem Rollen-Dialog, kommt er dafür zurück.
        QVERIFY(QMetaObject::invokeMethod(settings, "requestRole", Q_ARG(QVariant, who), Q_ARG(QVariant, QStringLiteral("tester")), Q_ARG(QVariant, QString())));
        QTRY_VERIFY(role->property("opened").toBool() && !settings->property("visible").toBool());
        m_win->close();
        QVERIFY(asksOnlyHere());
        QTRY_VERIFY(!role->property("visible").toBool());
        QVERIFY(dialogsSettled(settings) && QMetaObject::invokeMethod(part("settingsApply"), "clicked"));       // verwerfen
        QTRY_VERIFY(!settings->property("visible").toBool());
        QCOMPARE(m_store->hierarchy().project(id)->gates.first().name, QStringLiteral("Test"));
        if (keysArrive()) QTRY_VERIFY2(terminalHasFocus() && m_win->activeFocusItem(), "nach dem Verwerfen gehoert die Tastatur wieder dem Terminal");
        // Ohne Entwurf fragt wie immer nur QTmux.
        m_win->setProperty("confirmQuit", true);
        m_win->close();
        QTRY_VERIFY(quit->property("opened").toBool());
        QVERIFY(m_win->isVisible());
        QVERIFY(QMetaObject::invokeMethod(quit, "reject"));
        QTRY_VERIFY(!quit->property("visible").toBool());
        // `activeFocusItem` dazu: Die Fokuskette allein sieht auch dann heil aus, wenn keine Taste mehr ankommt.
        if (keysArrive()) QTRY_VERIFY(terminalHasFocus() && m_win->activeFocusItem());
    }
    // Ziehen und Menü hängen ein Projekt sofort um, wenn nichts daran hängt. Verliert ein Prüfschritt dabei seinen
    // letzten Prüfer, fragt vorher der Dialog, auch ohne offene Aufträge.
    void movingAwayTheLastCheckerAsks()
    {
        using namespace qtmux::hierarchy;
        showWindow(0);
        QObject *family = byId(QStringLiteral("familyDialog"));
        const QString who = sessionOfWindow(0)->uid();
        QVERIFY(m_store->upsertFamily({"f-alt", "Alt"}));
        Project p;
        p.id = p.name = QStringLiteral("umzug");
        p.familyId = QStringLiteral("f-alt");
        p.gates = {Gate{GateKind::Test, {}, QStringLiteral("g1"), QStringLiteral("Test"), {}}};
        QVERIFY(m_store->upsertProject(p));
        const auto tidy = qScopeGuard([&] {
            QMetaObject::invokeMethod(family, "close");
            m_store->clearMembership(who);
            m_store->removeProject(p.id);
            m_store->removeFamily(QStringLiteral("f-alt"));
        });
        const auto move = [&] { return QMetaObject::invokeMethod(m_win, "moveProjectToFamily", Q_ARG(QVariant, p.id), Q_ARG(QVariant, QString())); };
        QVERIFY(m_store->setMembership({who, {NodeKind::Family, "f-alt"}, Role::Tester, {}}));
        QVERIFY(move());
        QTRY_VERIFY(family->property("opened").toBool());
        QCOMPARE(m_store->hierarchy().project(p.id)->familyId, QStringLiteral("f-alt"));
        QMetaObject::invokeMethod(family, "close");
        QTRY_VERIFY(!family->property("visible").toBool());
        // Ohne Prüfer gibt es nichts zu verlieren: sofort.
        m_store->clearMembership(who);
        QVERIFY(move());
        QCOMPARE(m_store->hierarchy().project(p.id)->familyId, QString());
        QVERIFY(!family->property("visible").toBool());
    }
    // „Beenden und aktualisieren“ (UpdateQuit.cpp) wirft einen Entwurf nicht still weg: Es lehnt ab, und die Rückfrage
    // liegt oben, nicht unter dem Update-Dialog, der sich nach einer Ablehnung wieder zeigt.
    void updateDoesNotDropTheDraft_data()
    {
        QTest::addColumn<bool>("away");
        QTest::newRow("offen") << false;
        QTest::newRow("hinter-dem-rollen-dialog") << true;
    }
    // Auch allein durch einen nicht kopierten Text oder ein angefangenes Prüfprofil, ohne Änderung am Entwurf.
    void updateWaitsForTextAlone()
    {
        using namespace qtmux::hierarchy;
        showWindow(0);
        QObject *settings = byId(QStringLiteral("projectSettingsDialog"));
        const QString id = QStringLiteral("textallein");
        Project p;
        p.id = p.name = id;
        p.gates = {Gate{GateKind::Review, {}, QStringLiteral("g1"), QStringLiteral("Lesen"), {}}};
        QVERIFY(m_store->upsertProject(p));
        const auto tidy = qScopeGuard([&] {
            QMetaObject::invokeMethod(settings, "close");
            m_store->removeProject(id);
        });
        for (const bool typed : {true, false}) {
            QVERIFY(QMetaObject::invokeMethod(m_win, "openProjectSettings", Q_ARG(QVariant, id)));
            QTRY_VERIFY(settings->property("opened").toBool());
            QVariant held;
            QVERIFY(QMetaObject::invokeMethod(m_win, "draftHoldsUpdate", Q_RETURN_ARG(QVariant, held)));
            QVERIFY(!held.toBool());
            if (typed) {
                settings->setProperty("newFor", QStringLiteral("g1"));
                settings->setProperty("newName", QStringLiteral("Neu"));
            } else {
                settings->setProperty("uncopied", 1);
            }
            QVERIFY(!settings->property("draft").value<QObject *>()->property("dirty").toBool());
            QVERIFY(!qtmux::quitForUpdate(*m_engine));
            QTRY_VERIFY(settings->property("asking").toBool());
            QVERIFY(m_win->isVisible() && QMetaObject::invokeMethod(settings, "discard"));
            QTRY_VERIFY(!settings->property("visible").toBool());
        }
    }
    void updateDoesNotDropTheDraft()
    {
        QFETCH(bool, away);
        showWindow(0);
        QObject *role = byId(QStringLiteral("roleDialog")), *settings = byId(QStringLiteral("projectSettingsDialog")), *update = byId(QStringLiteral("updateDialog"));
        const QString who = sessionOfWindow(0)->uid(), id = QStringLiteral("update");
        qtmux::hierarchy::Project p;
        p.id = p.name = id;
        QVERIFY(m_store->upsertProject(p));
        const auto tidy = qScopeGuard([&] {
            settings->setProperty("away", false);
            for (QObject *d : {update, role, settings}) QMetaObject::invokeMethod(d, "close");
            m_store->removeProject(id);
        });
        QVERIFY(QMetaObject::invokeMethod(m_win, "openProjectSettings", Q_ARG(QVariant, id)));
        QTRY_VERIFY(settings->property("opened").toBool() && dialogsSettled(settings));
        QVERIFY(QMetaObject::invokeMethod(settings, "suggestChain"));
        if (away) {
            QVERIFY(QMetaObject::invokeMethod(settings, "requestRole", Q_ARG(QVariant, who), Q_ARG(QVariant, QStringLiteral("tester")), Q_ARG(QVariant, QString())));
            QTRY_VERIFY(role->property("opened").toBool());
        }
        QVERIFY(!qtmux::quitForUpdate(*m_engine));
        QVERIFY(QMetaObject::invokeMethod(update, "open"));     // das tut der Ablauf nach einer Ablehnung
        QTRY_VERIFY(settings->property("asking").toBool() && !update->property("visible").toBool());
        QVERIFY(settings->property("visible").toBool() && m_win->isVisible());
        QVERIFY(!m_win->property("quitConfirmed").toBool());
        QVERIFY(m_store->hierarchy().project(id)->gates.isEmpty());
        // Danach ist der Weg frei. Bis zum Schließen selbst fährt ihn tst_updatequit.
        QQuickItem *drop = itemNamed(settings->property("contentItem").value<QQuickItem *>(), QStringLiteral("settingsApply"));
        QVERIFY(dialogsSettled(settings) && QMetaObject::invokeMethod(drop, "clicked"));
        QTRY_VERIFY(!settings->property("visible").toBool());
        QVariant held;
        QVERIFY(QMetaObject::invokeMethod(m_win, "draftHoldsUpdate", Q_RETURN_ARG(QVariant, held)));
        QVERIFY(!held.toBool());
    }
    // Nach dem Weg über den Rollen-Dialog gehört die Tastatur wieder dem Terminal, gleich wie der Dialog endet, auch
    // wenn die Übersicht eben erst geschlossen wurde.
    void focusReturnsAfterTheRole_data()
    {
        QTest::addColumn<QString>("end");
        for (const char *e : {"verwerfen", "speichern", "abbrechen", "esc"}) QTest::newRow(e) << QString::fromLatin1(e);
    }
    void focusReturnsAfterTheRole()
    {
        NEEDS_ACTIVE_WINDOW();
        QFETCH(QString, end);
        // Die Übersicht schließt, und im selben Augenblick öffnet der Dialog: Sein Rückweg ist dann die leere Übersicht.
        openOverview();
        call("toggleOverview");
        QObject *role = byId(QStringLiteral("roleDialog")), *settings = byId(QStringLiteral("projectSettingsDialog"));
        const QString who = sessionOfWindow(0)->uid(), id = QStringLiteral("fokus");
        qtmux::hierarchy::Project p;
        p.id = p.name = id;
        QVERIFY(m_store->upsertProject(p));
        const auto tidy = qScopeGuard([&] {
            settings->setProperty("away", false);
            for (QObject *d : {role, settings, role}) QMetaObject::invokeMethod(d, "close");
            m_store->removeProject(id);
        });
        const auto up = [&](QObject *d, QObject *other) {
            return QTest::qWaitFor([&] { return d->property("opened").toBool() && !other->property("visible").toBool(); }) && dialogsSettled(d);
        };
        const auto press = [&](QObject *d, const char *n) {
            QQuickItem *b = itemNamed(d->property("contentItem").value<QQuickItem *>(), QString::fromLatin1(n));
            if (!b || !b->isEnabled()) return false;
            b->forceActiveFocus(Qt::TabFocusReason);        // mit der Tastatur bedient: Der Knopf hält den Fokus beim Schließen
            QTest::keyClick(m_win, Qt::Key_Return);
            return true;
        };
        QVERIFY(QMetaObject::invokeMethod(role, "openFor", Q_ARG(QVariant, who), Q_ARG(QVariant, QStringLiteral("project")), Q_ARG(QVariant, id), Q_ARG(QVariant, QStringLiteral("reviewer"))));
        QVERIFY(up(role, settings) && press(role, "settingsButton") && up(settings, role));
        QVERIFY(press(settings, "settingsCancel") && up(role, settings) && press(role, "cancelButton"));
        QTRY_VERIFY(!role->property("visible").toBool());

        QVERIFY(QMetaObject::invokeMethod(m_win, "openProjectSettings", Q_ARG(QVariant, id)));
        QVERIFY(up(settings, role));
        const bool changes = end == QLatin1String("verwerfen") || end == QLatin1String("speichern");
        if (changes) QVERIFY(QMetaObject::invokeMethod(settings->property("draft").value<QObject *>(), "setMax", Q_ARG(QVariant, QStringLiteral("5"))));
        QVERIFY(QMetaObject::invokeMethod(settings, "requestRole", Q_ARG(QVariant, who), Q_ARG(QVariant, QStringLiteral("tester")), Q_ARG(QVariant, QString())));
        QVERIFY(up(role, settings) && press(role, "cancelButton") && up(settings, role));
        if (end == QLatin1String("verwerfen")) {
            QVERIFY(press(settings, "settingsCancel") && dialogsSettled(settings) && press(settings, "settingsApply"));
        } else if (end == QLatin1String("speichern")) {
            QVERIFY(press(settings, "settingsApply"));
        } else if (end == QLatin1String("abbrechen")) {
            QVERIFY(press(settings, "settingsCancel"));
        } else {
            QTest::keyClick(m_win, Qt::Key_Escape);
        }
        QTRY_VERIFY(!settings->property("visible").toBool());
        QCOMPARE(m_store->hierarchy().project(id)->maxSessions, end == QLatin1String("speichern") ? 5 : 0);
        QTRY_VERIFY(m_win->activeFocusItem() && terminalHasFocus());
    }
    // Während die Projekteinstellungen aus dem Rollen-Dialog offen sind, endet die Sitzung oder verschwindet das
    // Projekt: Der Rollen-Dialog kommt zurück, sagt es und lässt nichts übernehmen.
    void theWorldChangesBehindTheSettings_data()
    {
        QTest::addColumn<bool>("session");
        QTest::newRow("sitzung-endet") << true;
        QTest::newRow("projekt-fort") << false;
    }
    void theWorldChangesBehindTheSettings()
    {
        using namespace qtmux::hierarchy;
        QFETCH(bool, session);
        showWindow(0);
        QObject *role = byId(QStringLiteral("roleDialog")), *settings = byId(QStringLiteral("projectSettingsDialog"));
        const int windows = m_windows->count();
        qtmux::Session *s = addWindow();
        QVERIFY(s);
        const QString who = s->uid(), project = QStringLiteral("wandel");
        QVERIFY(m_store->upsertProject({.id = project, .name = QStringLiteral("Wandel")}));
        QVERIFY(m_store->setMembership({who, {NodeKind::Project, project}, Role::Worker, {}}));
        const auto drop = [&] {
            if (m_windows->count() == windows) return;
            QMetaObject::invokeMethod(m_win, "closeWindowRow", Q_ARG(QVariant, m_windows->count() - 1));
            dropClosedTiles();
        };
        const auto tidy = qScopeGuard([&] {
            for (QObject *d : {settings, role, role}) QMetaObject::invokeMethod(d, "close");
            drop();
            m_store->clearMembership(who);
            m_store->removeProject(project);
        });
        const auto press = [&](QObject *d, const char *n) {
            QQuickItem *b = itemNamed(d->property("contentItem").value<QQuickItem *>(), QString::fromLatin1(n));
            if (!b || !b->isVisible() || !b->isEnabled()) return false;
            b->forceActiveFocus();   // rollt hin
            if (!sceneStill(m_win)) return false;
            QTest::mouseClick(m_win, Qt::LeftButton, {}, sceneCenter(b));
            return true;
        };
        const auto only = [&](QObject *up, QObject *down) {
            return QTest::qWaitFor([&] { return up->property("opened").toBool() && !down->property("visible").toBool(); }, 3000) && dialogsSettled(up);
        };
        QVERIFY(QMetaObject::invokeMethod(role, "openFor", Q_ARG(QVariant, who), Q_ARG(QVariant, QStringLiteral("project")),
                                          Q_ARG(QVariant, project), Q_ARG(QVariant, QStringLiteral("reviewer"))));
        QVERIFY(only(role, settings));
        QVERIFY(itemNamed(role->property("contentItem").value<QQuickItem *>(), QStringLiteral("applyButton"))->isEnabled());
        QVERIFY(press(role, "settingsButton") && only(settings, role));

        if (session) drop();
        else QVERIFY(m_store->removeProject(project));
        QVERIFY(QTest::qWaitFor([&] { return settings->property("opened").toBool(); }) && dialogsSettled(settings));
        QVERIFY(press(settings, "settingsCancel") && only(role, settings));

        QCOMPARE(role->property("sessionUid").toString(), who);
        QCOMPARE(role->property("sessionEnded").toBool(), session);
        const auto part = [&](const char *n) { return itemNamed(role->property("contentItem").value<QQuickItem *>(), QString::fromLatin1(n)); };
        QVERIFY(!part("applyButton")->isEnabled());
        const QString said = role->property("outsideText").toString();
        if (session) {
            QTRY_VERIFY(part("endedLabel")->isVisible());
            QVERIFY(!part("outsideLabel")->isVisible());
        } else {
            QVERIFY(role->property("orphaned").toBool());
            QTRY_VERIFY(part("outsideLabel")->isVisible());
            QVERIFY2(said.startsWith(QStringLiteral("Die Zugehörigkeit wurde inzwischen an anderer Stelle geändert. Jetzt gilt: "))
                         && !said.contains(QStringLiteral("undefined")), qPrintable(said));
        }
        QVERIFY(press(role, "cancelButton"));
        QTRY_VERIFY(!role->property("visible").toBool());
        if (keysArrive()) QVERIFY2(QTest::qWaitFor([&] { return terminalHasFocus(); }, 3000), qPrintable(QDebug::toString(focusTarget())));
    }

    // Ein Hinweis verliert sein Ende nicht und läuft nicht aus dem Fenster; ein kurzer bleibt einzeilig.
    void aLongToastWraps()
    {
        QObject *toast = byId(QStringLiteral("toast"));
        auto *text = qobject_cast<QQuickItem *>(byId(QStringLiteral("toastText")));
        QVERIFY(toast && text);
        const QSize was = m_win->size();
        const auto tidy = qScopeGuard([&] { m_win->resize(was); });
        m_win->resize(m_win->minimumSize());
        const auto show = [&](const QString &t) { QMetaObject::invokeMethod(m_win, "notifyToast", Q_ARG(QVariant, t)); return sceneStill(m_win); };
        QVERIFY(show(QStringLiteral("Kurz.")));
        QCOMPARE(text->property("lineCount").toInt(), 1);
        const QString longText = QStringLiteral("Der Aufbau ließ sich nicht speichern: ") + QStringLiteral("kein Platz auf dem Datenträger, ").repeated(8) + QStringLiteral("Ende.");
        QVERIFY(show(longText));
        QCOMPARE(text->property("text").toString(), longText);
        QVERIFY(text->property("lineCount").toInt() > 1 && !text->property("truncated").toBool());
        const auto lasts = [&] { return qobject_cast<QObject *>(byId(QStringLiteral("hideTimer")))->property("interval").toInt(); };
        QVERIFY(lasts() > 2600 && lasts() <= 10000);
        auto *box = qobject_cast<QQuickItem *>(toast);
        const QRectF frame = box->mapRectToScene(QRectF(0, 0, box->width(), box->height()));
        QVERIFY(QRectF(QPointF(), QSizeF(m_win->size())).contains(frame));
        QVERIFY(frame.contains(text->mapRectToScene(QRectF(0, 0, text->property("contentWidth").toReal(), text->property("contentHeight").toReal()))));
        if (const QString d = qEnvironmentVariable("QTMUX_SIDEBAR_SHOT_DIR"); !d.isEmpty()) m_win->grabWindow().save(d + QStringLiteral("/hinweis-lang.png"));
        // Was weit darüber hinausgeht, kürzt am Ende: Der Anfang bleibt im Fenster.
        QVERIFY(show(longText.repeated(30)));
        QVERIFY(text->property("truncated").toBool());
        QVERIFY(QRectF(QPointF(), QSizeF(m_win->size())).contains(box->mapRectToScene(QRectF(0, 0, box->width(), box->height()))));
        QCOMPARE(lasts(), 10000);
    }

    // Die Rettung des Fokus nimmt ihn nur, solange er auf dem bloßen Fensterinhalt liegt. Was ihn in der nächsten
    // Runde der Ereignisschleife bekommt, behält ihn.
    void theRescueTakesTheFocusFromNobody()
    {
        NEEDS_ACTIVE_WINDOW();
        showWindow(0);
        QTRY_VERIFY(terminalHasFocus());
        QTest::qWait(100);   // ein noch ausstehender Zugriff vom Aufbau käme der Regel zuvor
        auto *content = m_win->property("contentItem").value<QQuickItem *>();
        QVERIFY(content);
        QQuickItem field(content);
        content->forceActiveFocus();
        QCOMPARE(m_win->activeFocusItem(), content);
        // In derselben Runde, gleich nach der Prüfung der Regel: Ein erst später folgender Zugriff nähme ihn weg.
        QQmlComponent later(qmlEngine(m_win));
        later.setData("import QtQuick\nQtObject { required property Item to; function go() { Qt.callLater(function() { to.forceActiveFocus() }) } }", {});
        const std::unique_ptr<QObject> probe(later.createWithInitialProperties({{QStringLiteral("to"), QVariant::fromValue(&field)}}));
        QVERIFY2(probe, qPrintable(later.errorString()));
        QVERIFY(QMetaObject::invokeMethod(probe.get(), "go"));
        QTRY_VERIFY(field.hasActiveFocus());
        QTest::qWait(100);
        QVERIFY(field.hasActiveFocus());
        // Und ohne einen solchen bekommt ihn das Terminal.
        content->forceActiveFocus();
        QTRY_VERIFY(terminalHasFocus());
    }

    // Geht ein Menü nach einem Mausklick wieder auf, ist nichts hervorgehoben; dann darf auch kein Eintrag den Fokus
    // haben. Leertaste und Enter lösten ihn sonst unsichtbar aus („Aus der Familie nehmen“ wirkt ohne Rückfrage).
    // 🔑 Gefragt wird das Fenster: `activeFocus` am Eintrag bleibt nach dem Schließen veraltet auf wahr stehen.
    // Datum und Uhrzeit folgen der Sprache der App, nicht der des Systems: Sonst stand im englischen Dialog
    // „23.12.26 16:03“. Beide Sprachen, damit der Test nicht an der Einstellung des Rechners hängt.
    void datesFollowTheLanguageOfTheApp()
    {
        QObject *app = m_engine->singletonInstance<qtmux::AppController *>("QTmux", "App");
        const QVariant spoken = app->property("language"), saved = prop("restoreSavedAt");
        const auto back = qScopeGuard([&] {
            app->setProperty("language", spoken);
            m_win->setProperty("restoreSavedAt", saved);
        });
        const QDateTime at(QDate(2026, 12, 23), QTime(16, 3));
        QObject *decision = byId(QStringLiteral("decisionDialog")), *notice = byId(QStringLiteral("restoreNotice"));
        QVERIFY(decision && notice);
        m_win->setProperty("restoreSavedAt", double(at.toMSecsSinceEpoch()));
        QStringList seen;
        for (const char *lang : {"de", "en"}) {
            app->setProperty("language", QString::fromLatin1(lang));
            const QString want = QLocale(QString::fromLatin1(lang)).toString(at, QLocale::ShortFormat);
            QVariant said;
            QVERIFY(QMetaObject::invokeMethod(decision, "when", Q_RETURN_ARG(QVariant, said),
                                              Q_ARG(QVariant, double(at.toMSecsSinceEpoch()))));
            QCOMPARE(said.toString(), want);
            QCOMPARE(notice->property("savedAtText").toString(), want);
            seen << want;
        }
        QVERIFY(seen.first() != seen.last());
    }
    void aReopenedMenuHasNoHiddenChoice_data()
    {
        QTest::addColumn<int>("key");
        QTest::addColumn<bool>("pointerOnMenu");
        for (int key : {int(Qt::Key_Space), int(Qt::Key_Return), int(Qt::Key_Enter)})
            for (bool on : {false, true})
                QTest::addRow("%s-%s", key == Qt::Key_Space ? "leer" : key == Qt::Key_Return ? "return" : "enter", on ? "zeiger-darueber" : "zeiger-daneben") << key << on;
    }
    void aReopenedMenuHasNoHiddenChoice()
    {
        NEEDS_ACTIVE_WINDOW();
        QFETCH(int, key);
        QFETCH(bool, pointerOnMenu);
        showWindow(0);
        QVERIFY(m_store->upsertFamily({QStringLiteral("mf"), QStringLiteral("Menüfamilie")}));
        const qtmux::hierarchy::Project project{.id = QStringLiteral("mp"), .name = QStringLiteral("Menüprojekt"), .familyId = QStringLiteral("mf")};
        QVERIFY(m_store->upsertProject(project));
        QObject *menu = byId(QStringLiteral("nodeMenu"));
        QVERIFY(menu);
        const auto tidy = qScopeGuard([&] {
            QMetaObject::invokeMethod(menu, "close");
            m_store->removeProject(QStringLiteral("mp"));
            m_store->removeFamily(QStringLiteral("mf"));
        });
        const auto family = [&] { return m_store->hierarchy().project(QStringLiteral("mp"))->familyId; };
        const auto openMenu = [&] {
            return QMetaObject::invokeMethod(m_win, "openNodeMenu", Q_ARG(QVariant, QStringLiteral("project")), Q_ARG(QVariant, QStringLiteral("mp")), Q_ARG(QVariant, false))
                && QTest::qWaitFor([&] { return menu->property("opened").toBool(); }) && sceneStill(m_win);
        };
        const auto entries = [&] {
            QList<QQuickItem *> all, out;
            allItems(m_win->contentItem(), all);
            for (QQuickItem *i : all) if (i->inherits("QQuickMenuItem") && i->isVisible()) out << i;
            return out;
        };
        QTest::mouseMove(m_win, QPoint(1, 1));
        QVERIFY(openMenu());
        QQuickItem *leave = nullptr;
        for (QQuickItem *i : entries()) if (i->objectName() == QLatin1String("leaveFamilyEntry")) leave = i;
        QVERIFY(leave);
        const QPoint at = sceneCenter(leave);
        QTest::mouseMove(m_win, at);
        QTest::mouseClick(m_win, Qt::LeftButton, {}, at);
        QTRY_COMPARE(family(), QString());
        QTRY_VERIFY(!menu->property("visible").toBool());

        // Wieder drin, und das Menü geht unter dem Zeiger oder daneben noch einmal auf.
        QVERIFY(m_store->upsertProject(project));
        if (!pointerOnMenu) QTest::mouseMove(m_win, QPoint(m_win->width() - 2, m_win->height() - 2));
        QVERIFY(sceneStill(m_win));
        QVERIFY(openMenu());
        QString hidden;
        bool visible = false;
        for (QQuickItem *i : entries()) {
            if (m_win->activeFocusItem() == i && !i->property("highlighted").toBool()) hidden = i->property("text").toString();
            if (i->property("highlighted").toBool()) visible = i == leave;
        }
        QCOMPARE(visible, pointerOnMenu);   // unter dem Zeiger ist der Eintrag zu sehen, dann gilt ihm die Taste
        QTest::keyClick(m_win, Qt::Key(key));
        QTest::qWait(100);
        QVERIFY2(family() == (visible ? QString() : QStringLiteral("mf")), qPrintable(QStringLiteral("Taste, Fokus ohne Hervorhebung auf: ") + hidden));
        QCOMPARE(hidden, QString());
        // Die Tasten gehören trotzdem dem Menü: Pfeil-ab wählt den ersten Eintrag, sichtbar.
        if (!menu->property("opened").toBool()) QVERIFY(openMenu());
        QTest::keyClick(m_win, Qt::Key_Down);
        const auto chosen = [&] { for (QQuickItem *i : entries()) if (m_win->activeFocusItem() == i && i->property("highlighted").toBool()) return true; return false; };
        QTRY_VERIFY(chosen());
    }

    // Der Fokus fällt nie auf den bloßen Fensterinhalt: „Familie auflösen …“ aus der Seitenleiste, die Sitzung,
    // in der man zuletzt tippte, endet hinter der Rückfrage. Ebenso ein allgemeiner Dialog.
    void theKeyboardSurvivesASessionEndingBehindADialog_data()
    {
        QTest::addColumn<QString>("id");
        QTest::newRow("familie-aufloesen") << "projectDeleteDialog";
        QTest::newRow("auftrag-beenden") << "taskCloseDialog";
        QTest::newRow("allgemein") << "sshDialog";
    }
    void theKeyboardSurvivesASessionEndingBehindADialog()
    {
        NEEDS_ACTIVE_WINDOW();
        QFETCH(QString, id);
        showWindow(0);
        QObject *dlg = byId(id), *menu = byId(QStringLiteral("nodeMenu"));
        const int windows = m_windows->count();
        QVERIFY(m_store->upsertFamily({QStringLiteral("ende"), QStringLiteral("Endfamilie")}));
        QVERIFY(m_store->upsertProject({.id = QStringLiteral("ep"), .name = QStringLiteral("Endprojekt"), .familyId = QStringLiteral("ende")}));
        const auto drop = [&] {
            if (m_windows->count() == windows) return;
            QMetaObject::invokeMethod(m_win, "closeWindowRow", Q_ARG(QVariant, m_windows->count() - 1));
            dropClosedTiles();
        };
        const auto tidy = qScopeGuard([&] {
            for (QObject *d : {dlg, menu}) QMetaObject::invokeMethod(d, "close");
            drop();
            m_store->removeProject(QStringLiteral("ep"));
            m_store->removeFamily(QStringLiteral("ende"));
        });
        QVERIFY(addWindow());
        QTRY_VERIFY(terminalHasFocus());
        if (id == QLatin1String("projectDeleteDialog")) {
            QTRY_VERIFY(headOf(QStringLiteral("Endfamilie")));
            QVERIFY(sceneStill(m_win));
            QTest::mouseClick(m_win, Qt::RightButton, {}, sceneCenter(headOf(QStringLiteral("Endfamilie"))));
            QTRY_VERIFY(menu->property("opened").toBool());
            QVERIFY(sceneStill(m_win));
            QList<QQuickItem *> all;
            allItems(m_win->contentItem(), all);
            QQuickItem *entry = nullptr;
            for (QQuickItem *i : all) if (i->inherits("QQuickMenuItem") && i->isVisible() && i->property("text").toString() == QStringLiteral("Familie auflösen …")) entry = i;
            QVERIFY(entry);
            QTest::mouseClick(m_win, Qt::LeftButton, {}, sceneCenter(entry));
        } else {
            QVERIFY(QMetaObject::invokeMethod(dlg, "open"));
        }
        QTRY_VERIFY(dlg->property("opened").toBool() && !terminalHasFocus());
        drop();
        // Erst zur Ruhe kommen lassen: Schlösse er sofort, holte das neue Fenster den Fokus gerade noch selbst.
        QVERIFY(sceneStill(m_win));
        QTest::qWait(100);
        QVERIFY(dlg->property("opened").toBool() && !terminalHasFocus());
        QVERIFY(QMetaObject::invokeMethod(dlg, "close"));
        QTRY_VERIFY(!dlg->property("visible").toBool());
        QVERIFY2(QTest::qWaitFor([&] { return terminalHasFocus(); }, 3000), qPrintable(QDebug::toString(focusTarget())));
    }

    // Das Rezept „Rollen und Projekteinstellungen“ (Schritte 1 bis 14) aus docs/owner-abnahmen.md, Schritt für Schritt mit der Maus und in
    // dieser Reihenfolge. Ein Rezept, das niemand nachgefahren hat, versprach schon einmal einen Menüeintrag, den es
    // nicht gab. Eigener ctest-Lauf (`_recipe`), denn er braucht ein frisches Profil.
    void ownerRecipe()
    {
        if (!qEnvironmentVariableIsSet("QTMUX_TEST_RECIPE")) QSKIP("eigener Lauf: test_overviewmain_recipe");
        const QString shots = qEnvironmentVariable("QTMUX_SIDEBAR_SHOT_DIR");
        const auto shot = [&](const char *n) {
            if (!shots.isEmpty()) m_win->grabWindow().save(shots + QLatin1Char('/') + QLatin1String(n) + QStringLiteral(".png"));
        };
        // Was ohne aktives Fenster ausfällt, steht am Ende als übersprungen da. Nur der Windows-Runner darf das:
        // Sonst wird das Fenster offscreen aktiv, und „nicht aktiv“ ist ein Fehler.
        QStringList unchecked;
        const auto keys = [&](const char *what) {
            if (m_win->isActive()) return true;
            if (!unchecked.contains(QString::fromUtf8(what))) unchecked << QString::fromUtf8(what);
            return false;
        };
#ifndef Q_OS_WIN
        if (!qEnvironmentVariableIsSet("QTMUX_TEST_INACTIVE"))   // von Hand: den Weg des Windows-Runners nachstellen
            QTRY_VERIFY2(m_win->isActive(), "Das Fenster ist nicht aktiv: Das Rezept braucht Tasten.");
#endif
        QTemporaryDir place;
        QObject *role = nullptr, *project = nullptr;
        for (QObject *o : m_win->findChildren<QObject *>()) {
            if (!o->inherits("QQuickPopup")) continue;
            if (o->property("sessionUid").isValid() && o->property("nodeKind").isValid()) role = o;
            if (o->property("onRequestOnly").isValid()) project = o;
        }
        QObject *menu = windowMenu();
        auto *setup = m_win->findChild<qtmux::RoleSetup *>();
        QVERIFY(role && project && menu && setup);
        // Freier, sichtbarer Knopf oder Eintrag mit diesem Text, wo immer er steht.
        const auto button = [&](const QString &text) {
            QList<QQuickItem *> all;
            allItems(m_win->contentItem(), all);
            for (QQuickItem *i : all)
                if (i->inherits("QQuickAbstractButton") && i->isVisible() && i->isEnabled() && i->height() > 4
                    && i->property("text").toString() == text) return i;
            // „Ansehen …“ im Hinweis ist ein Text mit eigener Maussteuerung.
            for (QQuickItem *i : all)
                if (i->inherits("QQuickText") && i->isVisible() && isInside(i, child("projectHint")) && i->property("text").toString() == text) return i;
            return static_cast<QQuickItem *>(nullptr);
        };
        const auto says = [&](const QString &text) {
            QList<QQuickItem *> all;
            allItems(m_win->contentItem(), all);
            for (QQuickItem *i : all)
                if (i->isVisible() && i->property("text").toString().contains(text)) return true;
            return false;
        };
        // Sichtbar da und gesperrt: Ein fehlender Knopf ist kein gesperrter.
        const auto barred = [&](const QString &text) {
            QList<QQuickItem *> all;
            allItems(m_win->contentItem(), all);
            for (QQuickItem *i : all)
                if (i->inherits("QQuickAbstractButton") && i->isVisible() && i->height() > 4 && i->property("text").toString() == text)
                    return !i->isEnabled();
            return false;
        };
        // Rollt mit dem Rad über der Fläche, bis die Mitte von `it` darin steht.
        const auto wheelTo = [&](QQuickItem *it) {
            QQuickItem *area = it->parentItem();
            while (area && !area->inherits("QQuickFlickable")) area = area->parentItem();
            for (int i = 0; area && i < 80; ++i) {
                const QRectF seen = area->mapRectToScene(QRectF(0, 0, area->width(), area->height())).intersected(QRectF({}, QSizeF(m_win->size())));
                const QPointF at = sceneCenter(it);
                if (at.y() > seen.top() + 12 && at.y() < seen.bottom() - 12)   // solange die Fläche läuft, hält ein Klick sie nur an
                    return QTest::qWaitFor([&] { return !area->property("moving").toBool(); }) && sceneStill(m_win);
                QTest::wheelEvent(m_win, seen.center(), QPoint(0, at.y() > seen.center().y() ? -120 : 120), QPoint(0, at.y() > seen.center().y() ? -40 : 40));
                if (!sceneStill(m_win)) return false;
            }
            qWarning().noquote() << "Mit dem Rad nicht zu erreichen:" << it;
            return false;
        };
        const auto press = [&](const QString &text) {
            if (!QTest::qWaitFor([&] { return button(text) != nullptr; }, 3000) || !sceneStill(m_win)) {
                qWarning().noquote() << "Kein freier Knopf" << text;
                return false;
            }
            QQuickItem *b = button(text);
            if (!b) return false;
            for (QQuickItem *c = b->parentItem(); c; c = c->parentItem())   // hinausgerollt: hinrollen wie ein Mensch
                if (c->clip() && !c->mapRectToScene(QRectF(0, 0, c->width(), c->height())).contains(sceneCenter(b))) {
                    if (!wheelTo(b)) return false;
                    break;
                }
            const QPoint p = sceneCenter(b);
            // Nach dem Rollen noch abgeschnitten: Der Knopf steht seitlich über dem Rand, der Klick träfe nichts.
            for (QQuickItem *c = b->parentItem(); c; c = c->parentItem())
                if (c->clip() && !c->mapRectToScene(QRectF(0, 0, c->width(), c->height())).contains(p)) {
                    qWarning().noquote() << text << "ist abgeschnitten: Mitte" << c->mapFromScene(p) << "in einer Fläche von" << c->width() << "x" << c->height();
                    return false;
                }
            if (!QRect({}, m_win->size()).contains(p)) { qWarning().noquote() << text << "liegt außerhalb" << p; return false; }
            // Verliert der Knopf unter dem Druck den Fokus, bricht Qt ihn ab, und der Klick ist weg. Das war
            // nicht die Ursache des roten Linux-Laufs 51874222332 (dort lag der Knopf im abgeschnittenen Rand, siehe oben).
            // Kein zweiter Klick: Er verdeckte es. Die Meldung nennt, wer den Fokus nahm.
            QStringList path;
            const auto name = [](QQuickItem *i) { return i ? QString::fromLatin1(i->metaObject()->className()) + QLatin1Char('/') + i->objectName() : QStringLiteral("niemand"); };
            const auto follow = connect(m_win, &QQuickWindow::activeFocusItemChanged, m_win, [&] { path << name(m_win->activeFocusItem()); });
            const QPointer<QQuickItem> held(b);
            const bool isButton = b->inherits("QQuickAbstractButton");
            QTest::mousePress(m_win, Qt::LeftButton, {}, p);
            const bool broken = isButton && (!held || !held->property("pressed").toBool());
            QTest::mouseRelease(m_win, Qt::LeftButton, {}, p);
            disconnect(follow);
            if (broken) qWarning().noquote() << "Der Druck auf" << text << "wurde abgebrochen. Fokus nacheinander:" << path.join(QStringLiteral(" → "));
            return !broken;
        };
        const auto open = [](QObject *d) { return QTest::qWaitFor([d] { return d->property("opened").toBool(); }, 3000); };
        const auto gone = [](QObject *d) { return QTest::qWaitFor([d] { return !d->property("visible").toBool(); }, 3000); };
        const auto rightClick = [&](int row) {
            QQuickItem *t = tileOf(m_windows->windows().at(row)->id());
            if (!t || !sceneStill(m_win)) return false;
            QTest::mouseClick(m_win, Qt::RightButton, {}, sceneCenter(t));
            return open(menu);
        };
        const auto fromMenuBar = [&](const QString &text) {   // unter macOS ist die Menüleiste nativ
            for (QObject *o : m_win->findChildren<QObject *>())
                if (o->inherits("QQuickMenuItem") && o->property("text").toString() == text) return QMetaObject::invokeMethod(o, "triggered");
            return false;
        };
        const auto shown = [&] { return project->property("current").toMap().value("name").toString(); };
        const auto hint = [&] { QQuickItem *h = child("projectHint"); return h && h->isVisible(); };

        // Vorbereitung: #1 im Heimatverzeichnis, drei Fenster in „geraet“, zwei in „auswertung“.
        for (const char *p : {"geraet", "auswertung"}) {
            const QString g = place.filePath(QString::fromLatin1(p)) + QStringLiteral("/.git");
            QVERIFY(QDir().mkpath(g + QStringLiteral("/objects")) && QDir().mkpath(g + QStringLiteral("/refs/heads")));
            QFile head(g + QStringLiteral("/HEAD"));
            QVERIFY(head.open(QIODevice::WriteOnly) && head.write("ref: refs/heads/main\n") > 0);
        }
        while (m_windows->count() < 6) QVERIFY(addWindow());
        for (int row = 1; row < 6; ++row) {
            const QString name = row < 4 ? QStringLiteral("geraet") : QStringLiteral("auswertung");
            qtmux::Session *s = sessionOfWindow(row);
            s->write("cd " + place.filePath(name).toLocal8Bit() + "\r");
            QTRY_VERIFY2_WITH_TIMEOUT(folderOf(s).endsWith(QLatin1Char('/') + name), qPrintable(sessionReport()), 15000);
        }
        m_win->resize(1100, 760);
        setup->refreshProposals();
        QTRY_VERIFY(hint());

        // Schritt 1
        QVERIFY(press(QStringLiteral("Ansehen …")) && open(project));
        QCOMPARE(shown(), QStringLiteral("geraet"));
        QVERIFY(says(QStringLiteral("Vorschlag 1 von 2 · noch 2 offen")));
        shot("n1-erster");
        QTRY_VERIFY(button(QStringLiteral("Später")));
        QVERIFY(sceneStill(m_win));
        const QPoint later = sceneCenter(button(QStringLiteral("Später")));
        QVERIFY(press(QStringLiteral("Später")));
        QTRY_COMPARE(shown(), QStringLiteral("auswertung"));
        // Der zweite Klick eines Doppelklicks trifft die Sperre. Auf einem langsamen Rechner kann sie schon vorbei sein.
        if (barred(QStringLiteral("Später"))) {
            QTest::mouseClick(m_win, Qt::LeftButton, {}, later);
            QCOMPARE(shown(), QStringLiteral("auswertung"));
            QVERIFY(project->property("visible").toBool());
        } else {
            unchecked << QStringLiteral("Klick in der Sperrzeit (1)");
        }
        QVERIFY(says(QStringLiteral("„geraet“ ist zurückgestellt. Hier steht der nächste Vorschlag.")));
        QVERIFY(says(QStringLiteral("Vorschlag 2 von 2 · noch 1 offen")));
        shot("n1-zweiter");
        QVERIFY(press(QStringLiteral("Später")) && gone(project));
        QTRY_VERIFY(!hint());
        QVERIFY(fromMenuBar(QStringLiteral("Projekt anlegen …")) && open(project));
        QCOMPARE(shown(), QStringLiteral("geraet"));
        QVERIFY(press(QStringLiteral("›")));
        QTRY_COMPARE(shown(), QStringLiteral("auswertung"));
        QVERIFY(press(QStringLiteral("‹")));
        QTRY_COMPARE(shown(), QStringLiteral("geraet"));
        QVERIFY(press(QStringLiteral("×")) && gone(project));
        QVERIFY(!hint());
        QCOMPARE(m_store->hierarchy().projects().size(), 0);

        // Schritt 2
        QVERIFY(rightClick(1));
        QVERIFY(press(QStringLiteral("Rolle und Zugehörigkeit …")) && open(role));
        QVERIFY(says(QStringLiteral("Noch gibt es kein Projekt.")));
        shot("n2-ohne-projekt");
        QVERIFY(press(QStringLiteral("Projekt aus „geraet“ anlegen …")) && open(project));
        QVERIFY(!says(QStringLiteral("Vorschlag 1 von")));
        QVERIFY(button(QStringLiteral("Abbrechen")) && !button(QStringLiteral("Später")));
        QVERIFY(press(QStringLiteral("Projekt anlegen")) && gone(project) && open(role));
        QCOMPARE(m_store->hierarchy().projects().size(), 1);
        const QString id = m_store->hierarchy().projects().first().id;
        QCOMPARE(role->property("nodeId").toString(), id);
        shot("n2-zurueck");
        QVERIFY(press(QStringLiteral("Abbrechen")) && gone(role));
        QTRY_VERIFY(headOf(QStringLiteral("geraet")));
        for (int i = 0; i < m_windows->count(); ++i) {
            const auto m = m_store->hierarchy().membershipOf(sessionOfWindow(i)->uid());
            QCOMPARE(m.has_value(), folderOf(sessionOfWindow(i)).endsWith(QStringLiteral("/geraet")));
        }

        // Schritt 3
        QVERIFY(rightClick(0));
        QVERIFY(press(QStringLiteral("Rolle und Zugehörigkeit …")) && open(role));
        QList<QQuickItem *> parts;
        allItems(role->property("contentItem").value<QQuickItem *>(), parts);
        QQuickItem *box = nullptr;
        for (QQuickItem *i : parts) if (i->objectName() == QLatin1String("nodeBox")) box = i;
        QVERIFY(box && sceneStill(m_win));
        QTest::mouseClick(m_win, Qt::LeftButton, {}, sceneCenter(box));
        QVERIFY(open(box->property("popup").value<QObject *>()));
        shot("n3-liste");
        auto *list = box->property("popup").value<QObject *>()->property("contentItem").value<QQuickItem *>();
        QQuickItem *entry = nullptr;   // 0 ist „Kein Projekt“
        QTRY_VERIFY(QMetaObject::invokeMethod(list, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, entry), Q_ARG(int, 1)) && entry);
        QVERIFY(sceneStill(m_win));
        QTest::mouseClick(m_win, Qt::LeftButton, {}, sceneCenter(entry));
        QTRY_COMPARE(role->property("nodeId").toString(), id);
        QCOMPARE(box->property("displayText").toString(), QStringLiteral("geraet"));
        QTRY_VERIFY(button(QStringLiteral("Übernehmen")));
        QVERIFY(press(QStringLiteral("Abbrechen")) && gone(role));

        // Schritt 4
        QVERIFY(rightClick(0));
        QVERIFY(press(QStringLiteral("Neue Gruppe …")));
        QTRY_VERIFY(says(QStringLiteral("Fenster einer Gruppe stehen in der Seitenleiste zusammen")));
        QVERIFY(sceneStill(m_win));
        if (keys("Gruppenname tippen (4)")) {
            typeText(m_win, QStringLiteral("geraet"));
            QTest::keyClick(m_win, Qt::Key_Return);
        } else {
            QVERIFY(focusTarget()->setProperty("text", QStringLiteral("geraet")) && press(QStringLiteral("OK")));
        }
        QTRY_COMPARE(m_windows->windows().at(0)->group(), QStringLiteral("geraet"));
        QTRY_VERIFY(hint());
        QVERIFY(!project->property("visible").toBool() && !role->property("visible").toBool());
        QVERIFY(says(QStringLiteral("Passt zu Projekt: geraet")));
        QVERIFY(headOf(QStringLiteral("geraet")) && says(QStringLiteral("Gruppe")));
        shot("n4-koepfe");
        QVERIFY(press(QStringLiteral("Ansehen …")) && open(project));
        QVERIFY(says(QStringLiteral("Nur der Name passt")));
        QVERIFY(!project->property("joining").toBool());
        shot("n4-dialog");
        QVERIFY(says(QStringLiteral("Zum vorhandenen Projekt „geraet“ hinzufügen")));
        parts.clear();
        allItems(project->property("contentItem").value<QQuickItem *>(), parts);
        QQuickItem *check = nullptr;   // erst suchen, dann klicken: Der Klick baut Zeilen neu
        for (QQuickItem *i : parts) if (i->objectName() == QLatin1String("joinCheck")) check = i;
        QVERIFY(check);
        QVERIFY(sceneStill(m_win));
        QTest::mouseClick(m_win, Qt::LeftButton, {}, sceneCenter(check));
        QTRY_VERIFY(project->property("joining").toBool());
        QVERIFY(press(QStringLiteral("Hinzufügen")) && gone(project));
        QCOMPARE(m_store->hierarchy().projects().size(), 1);
        QTRY_VERIFY(m_store->hierarchy().membershipOf(sessionOfWindow(0)->uid()).has_value());
        QTRY_VERIFY(!hint());
        shot("n4-danach");

        // Klick auf ein Teil mit Namen (Rollenzeile, Feld), das ganz im Bild steht.
        const auto clickOn = [&](QObject *d, const QString &name) {
            const auto find = [&] { return itemNamed(d ? d->property("contentItem").value<QQuickItem *>() : m_win->contentItem(), name); };
            if (!QTest::qWaitFor([&] { QQuickItem *i = find(); return i && i->isVisible() && i->isEnabled(); }, 3000) || !sceneStill(m_win)) {
                qWarning().noquote() << "Nicht zu sehen oder gesperrt:" << name;
                return false;
            }
            QQuickItem *i = find();
            const QPoint at = sceneCenter(i);
            for (QQuickItem *c = i->parentItem(); c; c = c->parentItem())
                if (c->clip() && !c->mapRectToScene(QRectF(0, 0, c->width(), c->height())).contains(at)) { qWarning().noquote() << name << "ist hinausgerollt"; return false; }
            QTest::mouseClick(m_win, Qt::LeftButton, {}, at);
            return true;
        };
        // Eintrag einer Auswahlliste, mit der Maus aufgeklappt und gewählt.
        const auto pick = [&](QObject *d, const QString &name, const QString &text) {
            if (!clickOn(d, name)) return false;
            QQuickItem *b = itemNamed(d->property("contentItem").value<QQuickItem *>(), name);
            auto *pop = b->property("popup").value<QObject *>();
            if (!open(pop)) return false;
            auto *view = pop->property("contentItem").value<QQuickItem *>();
            for (int i = 0; i < b->property("count").toInt(); ++i) {
                QString label;
                QMetaObject::invokeMethod(b, "textAt", Q_RETURN_ARG(QString, label), Q_ARG(int, i));
                if (label != text) continue;
                QQuickItem *row = nullptr;
                if (!QTest::qWaitFor([&] { return QMetaObject::invokeMethod(view, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, row), Q_ARG(int, i)) && row; }) || !sceneStill(m_win)) return false;
                QTest::mouseClick(m_win, Qt::LeftButton, {}, sceneCenter(row));
                return QTest::qWaitFor([&] { return b->property("displayText").toString() == text; });
            }
            qWarning().noquote() << name << "hat keinen Eintrag" << text;
            return false;
        };
        const auto enter = [&](QObject *d, const QString &name, const QString &text) {
            if (!clickOn(d, name)) return false;
            QQuickItem *f = itemNamed(d->property("contentItem").value<QQuickItem *>(), name);
            if (keys("Namen tippen (5, 6, 11, 12)")) {
                QTest::keySequence(m_win, QKeySequence(QKeySequence::SelectAll));   // ein neues Prüfprofil hat schon einen Namen
                typeText(m_win, text);
            }
            else { f->setProperty("text", text); QMetaObject::invokeMethod(f, "textEdited"); }
            if (QTest::qWaitFor([&] { return f->property("text").toString() == text; })) return true;
            qWarning().noquote() << name << "enthaelt" << f->property("text").toString() << "Fokus" << m_win->activeFocusItem();
            return false;
        };
        QObject *settings = byId(QStringLiteral("projectSettingsDialog")), *family = byId(QStringLiteral("familyDialog"));
        const auto memberOf = [&](int row) { return m_store->hierarchy().membershipOf(sessionOfWindow(row)->uid()); };

        // Schritt 5
        m_win->resize(1100, 760);
        QVERIFY(rightClick(1));
        QVERIFY(press(QStringLiteral("Rolle und Zugehörigkeit …")) && open(role));
        QVERIFY(says(QStringLiteral("Meta-Coordinator: Dafür braucht es eine Familie.")));
        QVERIFY(clickOn(role, QStringLiteral("role-reviewer")));
        QTRY_VERIFY(says(QStringLiteral("Prüfprofile legen Sie in den Projekteinstellungen an.")));
        shot("n6-wegweiser");
        QVERIFY(press(QStringLiteral("Projekteinstellungen …")) && open(settings) && gone(role));
        QVERIFY(press(QStringLiteral("Prüfprofil hinzufügen")));
        QVERIFY(enter(settings, QStringLiteral("profileName"), QStringLiteral("Sicherheit")));
        shot("n6-einstellungen");
        QVERIFY(press(QStringLiteral("Speichern")) && gone(settings) && open(role));
        QCOMPARE(role->property("nodeId").toString(), id);
        QCOMPARE(role->property("role").toString(), QStringLiteral("reviewer"));
        QVERIFY(pick(role, QStringLiteral("profileBox"), QStringLiteral("Sicherheit")));
        shot("n6-zurueck");
        QVERIFY(press(QStringLiteral("Übernehmen")) && gone(role));
        QVERIFY(memberOf(1));
        QCOMPARE(int(memberOf(1)->role), int(qtmux::hierarchy::Role::Reviewer));
        QCOMPARE(memberOf(1)->reviewProfile, QStringLiteral("Sicherheit"));

        // Schritt 6
        QVERIFY(rightClick(0));
        QVERIFY(press(QStringLiteral("Rolle und Zugehörigkeit …")) && open(role));
        QVERIFY(says(QStringLiteral("Meta-Coordinator: Dafür braucht es eine Familie.")));
        QVERIFY(!itemNamed(role->property("contentItem").value<QQuickItem *>(), QStringLiteral("role-meta-coordinator"))->property("modelData").toMap().value("allowed").toBool());
        QVERIFY(press(QStringLiteral("Abbrechen")) && gone(role));
        // Rechtsklick auf den Kopf: Das Menü liegt offscreen in der Ecke, also in die Mitte damit.
        QObject *headMenu = byId(QStringLiteral("nodeMenu")), *dissolve = byId(QStringLiteral("projectDeleteDialog"));
        const auto onHead = [&](const QString &name) {
            if (!QTest::qWaitFor([&] { return headOf(name) != nullptr; }) || !sceneStill(m_win)) return false;
            QTest::mouseClick(m_win, Qt::RightButton, {}, sceneCenter(headOf(name)));
            if (!open(headMenu)) return false;
            headMenu->setProperty("x", 300);
            headMenu->setProperty("y", 200);
            return true;
        };
        QVERIFY(onHead(QStringLiteral("geraet")));
        shot("n7-menue");
        QVERIFY(press(QStringLiteral("Zu neuer Familie hinzufügen …")) && open(family));
        QCOMPARE(family->property("picked").toList(), QVariantList{id});
        QVERIFY(enter(family, QStringLiteral("familyName"), QStringLiteral("Messplatz")));
        shot("n7-anlegen");
        QVERIFY(clickOn(family, QStringLiteral("familyApply")) && gone(family));
        QTRY_COMPARE(m_store->hierarchy().families().size(), 1);
        const QString messplatz = m_store->hierarchy().families().first().id;
        QCOMPARE(m_store->hierarchy().project(id)->familyId, messplatz);
        QTRY_VERIFY(headOf(QStringLiteral("Messplatz")));

        // Zweites Projekt, per Hand in den Rahmen gezogen.
        QVERIFY(fromMenuBar(QStringLiteral("Projekt anlegen …")) && open(project));
        QTRY_COMPARE(shown(), QStringLiteral("auswertung"));
        QVERIFY(press(QStringLiteral("Projekt anlegen")) && gone(project));
        QTRY_COMPARE(m_store->hierarchy().projects().size(), 2);
        QString other;
        for (const auto &p : m_store->hierarchy().projects()) if (p.id != id) other = p.id;
        openOverview();
        QTRY_VERIFY(itemNamed(overviewItem(), QStringLiteral("project-") + other));
        QVERIFY(sceneStill(m_win));
        // Immer frisch gesucht: Die Übersicht baut ihre Karten neu, auch während gerollt wird.
        const auto card = [&] { return itemNamed(overviewItem(), QStringLiteral("project-") + other); };
        const auto frame = [&] { return itemNamed(overviewItem(), QStringLiteral("family-") + messplatz); };
        shot("n7-vor-dem-ziehen");
        // In der schmalen Fläche stehen die Knöpfe unter dem Namen, nicht statt seiner.
        QList<QQuickItem *> inFrame;
        allItems(itemNamed(overviewItem(), QStringLiteral("family-") + messplatz), inFrame);
        for (QQuickItem *i : inFrame) if (i->property("text").toString() == QLatin1String("MESSPLATZ")) QVERIFY(!i->property("truncated").toBool());
        // Die Karte liegt unter dem Rahmen: so weit rollen, dass sie ganz zu sehen ist.
        QQuickItem *canvas = itemNamed(overviewItem(), QStringLiteral("canvas"));
        const auto below = [&] { return card()->mapRectToItem(canvas, QRectF(0, 0, card()->width(), 60)).bottom() > canvas->height() - 40; };
        for (int i = 0; i < 80 && below(); ++i) {
            QTest::wheelEvent(m_win, sceneCenter(canvas), QPoint(0, -90), QPoint(0, -30));
            QVERIFY(sceneStill(m_win));
        }
        QVERIFY(!below());
        const QPoint from = card()->mapToScene(QPointF(card()->width() / 2, 6)).toPoint(), to = frame()->mapToScene(QPointF(frame()->width() / 2, frame()->height() - 8)).toPoint();
        QVERIFY(QRect({}, m_win->size()).contains(from) && QRect({}, m_win->size()).contains(to));
        QTest::mousePress(m_win, Qt::LeftButton, {}, from);
        for (int i = 1; i <= 12; ++i) { QTest::mouseMove(m_win, from + (to - from) * i / 12); QTest::qWait(10); }
        QTRY_VERIFY(says(QStringLiteral("Loslassen: Das Projekt „auswertung“ kommt in die Familie „Messplatz“.")));
        shot("n7-ziehen");
        QTest::mouseRelease(m_win, Qt::LeftButton, {}, to);
        QTRY_COMPARE(m_store->hierarchy().project(other)->familyId, messplatz);
        QTRY_VERIFY(says(QStringLiteral("Das Projekt „auswertung“ kommt in die Familie „Messplatz“.")));
        QVERIFY(sceneStill(m_win));
        shot("n7-uebersicht");
        closeOverview();
        QVERIFY(rightClick(0));
        QVERIFY(press(QStringLiteral("Rolle und Zugehörigkeit …")) && open(role));
        QVERIFY(says(QStringLiteral("Meta-Coordinator: Wählen Sie dafür oben unter „Gehört zu“ eine Familie.")));
        shot("n7-wegweiser");
        QVERIFY(pick(role, QStringLiteral("nodeBox"), QStringLiteral("Familie Messplatz")));
        QTRY_VERIFY(!says(QStringLiteral("Meta-Coordinator: Wählen Sie")));
        QVERIFY(clickOn(role, QStringLiteral("role-meta-coordinator")));
        shot("n7-familie");
        QVERIFY(press(QStringLiteral("Übernehmen")) && gone(role));
        QVERIFY(memberOf(0));
        QCOMPARE(memberOf(0)->node.id, messplatz);
        QCOMPARE(int(memberOf(0)->role), int(qtmux::hierarchy::Role::MetaCoordinator));
        QTRY_VERIFY(headOf(QStringLiteral("Messplatz")));
        QVERIFY(sceneStill(m_win));
        shot("n7-danach");

        // Wieder auflösen: erst „Abbrechen“, dann wirklich.
        for (const bool yes : {false, true}) {
            QVERIFY(onHead(QStringLiteral("Messplatz")));
            QVERIFY(press(QStringLiteral("Familie auflösen …")) && open(dissolve));
            const QString asks = dissolve->property("plan").toMap().value("text").toString();
            QVERIFY(says(asks));
            for (const char *part : {"Die Familie „Messplatz“ wird aufgelöst.", "gehören: 2 (", "geraet", "auswertung", "als Meta-Coordinator"})
                QVERIFY2(asks.contains(QString::fromUtf8(part)), qPrintable(QString::fromUtf8(part) + QStringLiteral(" fehlt in: ") + asks));
            shot("n7-aufloesen");
            QVERIFY(press(yes ? QStringLiteral("Familie auflösen") : QStringLiteral("Abbrechen")) && gone(dissolve));
            QCOMPARE(m_store->hierarchy().families().size(), yes ? 0 : 1);
        }
        QTRY_VERIFY(!headOf(QStringLiteral("Messplatz")) && headOf(QStringLiteral("geraet")) && headOf(QStringLiteral("auswertung")));
        QVERIFY(!memberOf(0) && sessionOfWindow(0));
        QCOMPARE(m_store->hierarchy().project(id)->familyId + m_store->hierarchy().project(other)->familyId, QString());
        shot("n7-aufgeloest");

        // Schritt 7, Rollen für den Auftrag: #1 Coordinator in „geraet“, #3 Worker. #2 ist schon Reviewer, #4 noch nichts.
        QVERIFY(rightClick(0) && press(QStringLiteral("Rolle und Zugehörigkeit …")) && open(role));
        // Das erste Fenster dieser Tests ist geteilt: Der Dialog sagt, welche seiner Sitzungen er meint.
        qtmux::Session *lead = nullptr;
        for (int r = 0; r < m_sessions->count(); ++r) {
            auto *s = qobject_cast<qtmux::Session *>(m_sessions->sessionAt(r));
            if (s && s->uid() == role->property("sessionUid").toString()) lead = s;
        }
        QVERIFY(lead);
        QVERIFY(pick(role, QStringLiteral("nodeBox"), QStringLiteral("geraet")) && clickOn(role, QStringLiteral("role-coordinator")));
        QVERIFY(press(QStringLiteral("Übernehmen")) && gone(role));
        const auto rowOf = [&](const qtmux::Session *s) {
            for (int i = 0; i < m_windows->count(); ++i) if (sessionOfWindow(i) == s) return i;
            return -1;
        };
        qtmux::Session *worker = nullptr, *tester = nullptr;
        for (int i = 1; i < m_windows->count(); ++i) {
            const auto m = memberOf(i);
            if (m && m->node.id == id && m->role == qtmux::hierarchy::Role::None) (worker ? tester : worker) = sessionOfWindow(i);
        }
        QVERIFY(worker && tester);
        QVERIFY(rightClick(rowOf(worker)) && press(QStringLiteral("Rolle und Zugehörigkeit …")) && open(role));
        QVERIFY(clickOn(role, QStringLiteral("role-worker")) && press(QStringLiteral("Übernehmen")) && gone(role));
        QCOMPARE(int(m_store->hierarchy().membershipOf(lead->uid())->role), int(qtmux::hierarchy::Role::Coordinator));
        QCOMPARE(int(m_store->hierarchy().membershipOf(worker->uid())->role), int(qtmux::hierarchy::Role::Worker));

        const auto toSettings = [&] {
            return onHead(QStringLiteral("geraet")) && press(QStringLiteral("Projekteinstellungen …")) && open(settings) && dialogsSettled(settings);
        };
        const auto part = [&](const char *n) { return itemNamed(settings->property("contentItem").value<QQuickItem *>(), QString::fromLatin1(n)); };
        const auto stepRow = [&](int n) -> QQuickItem * {
            QList<QQuickItem *> all;
            allItems(m_win->contentItem(), all);
            for (QQuickItem *i : all) if (i->objectName() == QLatin1String("stepRow") && i->isVisible() && n-- == 0) return i;
            return nullptr;
        };
        const auto choose = [&](int n) {
            if (!QTest::qWaitFor([&] { return stepRow(n) != nullptr; }) || !sceneStill(m_win)) return false;
            QTest::mouseClick(m_win, Qt::LeftButton, {}, sceneCenter(stepRow(n)));
            return QTest::qWaitFor([&] { return says(QStringLiteral("Prüfschritt %1 von").arg(n + 1)); });
        };
        const auto line = [&] { return settings->property("lineText").toString(); };
        const auto gates = [&] { return m_store->hierarchy().project(id)->gates; };

        // Schritt 8
        QVERIFY(toSettings());
        QVERIFY(says(QStringLiteral("Noch wird nichts geprüft")));
        QVERIFY(press(QStringLiteral("Test und Review anlegen")));
        QTRY_VERIFY(says(QStringLiteral("kein Prüfer, hält alles an")));
        QVERIFY(says(QStringLiteral("Reviewer #")));
        QVERIFY(press(QStringLiteral("Vorlage einsetzen")));
        const QString before = QStringLiteral("Alle Tests im Release-Bau ausführen.");
        QTRY_VERIFY(says(before));
        shot("p1-kette");

        // Schritt 9
        QVERIFY(press(QStringLiteral("Sitzung zum Tester machen …")));
        QTRY_VERIFY(says(QStringLiteral("Ihr Entwurf bleibt erhalten, die Rolle gilt sofort.")));
        QVERIFY(sceneStill(m_win));
        QQuickItem *who = nullptr;
        {
            QList<QQuickItem *> all;
            allItems(m_win->contentItem(), all);
            for (QQuickItem *i : all)
                if (i->objectName() == QLatin1String("makeCheckerItem") && i->isVisible()
                    && i->property("modelData").toMap().value(QStringLiteral("uid")).toString() == tester->uid()) who = i;
        }
        QVERIFY(who);
        shot("p2-menue");
        QTest::mouseClick(m_win, Qt::LeftButton, {}, sceneCenter(who));
        QVERIFY(open(role) && gone(settings));
        QCOMPARE(role->property("role").toString(), QStringLiteral("tester"));
        QCOMPARE(role->property("nodeId").toString(), id);
        QVERIFY(press(QStringLiteral("Übernehmen")) && gone(role) && open(settings));
        QVERIFY(says(before));
        QTRY_VERIFY(!says(QStringLiteral("kein Prüfer, hält alles an")));
        shot("p2-zurueck");
        QVERIFY(press(QStringLiteral("Speichern")) && gone(settings));
        QCOMPARE(gates().size(), 2);

        // Schritt 10: was die Agenten melden. Hier direkt ans Buch; im Rezept ruft jedes Fenster den MCP-Server auf
        // (die Shell dieser Tests kennt nur `cd`).
        using qtmux::taskbook::Op;
        const auto task = [&]() -> const qtmux::taskbook::Task * {
            for (const auto &t : m_tasks->book().tasks()) if (t.projectId == id) return &t;
            return nullptr;
        };
        const auto by = [](const qtmux::Session *s) { return qtmux::roleaccess::Caller::session(s->uid()); };
        const auto &tree = m_store->hierarchy();
        const auto made = m_tasks->assign(tree, by(lead), worker->uid(), QStringLiteral("Messwerte"), {});
        QVERIFY2(made.ok, qPrintable(made.message()));
        const auto begun = m_tasks->apply(tree, by(worker), made.task.ref, Op::Start, {});
        QVERIFY2(begun.ok, qPrintable(begun.message()));
        qtmux::taskbook::OpArgs args;
        args.commit = QStringLiteral("abcdef0123456789");
        QVERIFY(m_tasks->apply(tree, by(worker), made.task.ref, Op::Submit, args).ok);
        args.gate = QStringLiteral("Test");
        args.verdict = qtmux::taskbook::Verdict::Passed;
        args.text = QStringLiteral("12 Tests");
        QVERIFY(m_tasks->apply(tree, by(tester), made.task.ref, Op::Verdict, args).ok);
        const QString key = QStringLiteral("pendingReview-project:") + id + QLatin1Char('#') + QString::number(task()->ref.number);
        const auto lookAt = [&](const QString &wanted) {   // Auftrag und Prüfanweisung von „Test“ aufklappen
            openOverview();
            const auto row = [&] { return itemNamed(overviewItem(), key); };
            if (!QTest::qWaitFor([&] { return row() && row()->isVisible(); })) return false;
            for (const char *n : {"reviewCaret", "checkToggle"}) {
                if (!QTest::qWaitFor([&] { return itemNamed(row(), QString::fromLatin1(n)) != nullptr; }) || !sceneStill(m_win)) return false;
                if (says(wanted)) break;
                QQuickItem *toggle = itemNamed(row(), QString::fromLatin1(n));
                if (qstrcmp(n, "reviewCaret") != 0 || !toggle->property("open").toBool()) QTest::mouseClick(m_win, Qt::LeftButton, {}, sceneCenter(toggle));
            }
            return QTest::qWaitFor([&] { return says(wanted); });
        };
        QVERIFY(lookAt(before));
        QVERIFY(says(QStringLiteral("12 Tests")) && says(QStringLiteral("bestanden")));
        shot("p3-auftrag");
        closeOverview();
        QVERIFY(toSettings());
        QQuickItem *text = part("stepInstructions");
        QVERIFY(text && text->property("field").value<QQuickItem *>());
        text = text->property("field").value<QQuickItem *>();
        QTest::mouseClick(m_win, Qt::LeftButton, {}, sceneCenter(text));
        if (keys("Prüfanweisung tippen, Enter macht eine neue Zeile (10)")) {
            QTest::keySequence(m_win, QKeySequence(QKeySequence::SelectAll));
            typeText(m_win, QStringLiteral("Nur die Messwerte."));
            QTest::keyClick(m_win, Qt::Key_Return);
            typeText(m_win, QStringLiteral("Zahl nennen."));
        } else {
            text->setProperty("text", QStringLiteral("Nur die Messwerte.\nZahl nennen."));
        }
        QTRY_VERIFY(settings->property("canApply").toBool());
        QVERIFY(press(QStringLiteral("Speichern")) && gone(settings));
        QCOMPARE(gates().first().instructions, QStringLiteral("Nur die Messwerte.\nZahl nennen."));
        QVERIFY(lookAt(before));
        QVERIFY(says(QStringLiteral("Prüfanweisung, nach der geurteilt wurde")));
        shot("p3-geurteilt");
        closeOverview();

        // Schritt 11
        QVERIFY(toSettings() && choose(1));
        QVERIFY(press(QStringLiteral("Entfernen")));
        QTRY_COMPARE(line(), QStringLiteral("Schwere Folge: Aufträge gelten sofort als freigegeben."));
        QVERIFY(button(QStringLiteral("Rückgängig")) && button(QStringLiteral("Folgen ansehen …")) && sceneStill(m_win));
        QTest::mouseDClick(m_win, Qt::LeftButton, {}, sceneCenter(button(QStringLiteral("Folgen ansehen …"))));
        QTRY_VERIFY(says(QStringLiteral("Folgen vor dem Speichern")));
        QVERIFY(dialogsSettled(settings));
        QVERIFY(says(QStringLiteral("A-1")) && barred(QStringLiteral("Trotzdem speichern")));
        QCOMPARE(gates().size(), 2);
        shot("p4-folgen");
        QVERIFY(press(QStringLiteral("Zurück")) && press(QStringLiteral("Rückgängig")));
        QTRY_COMPARE(line(), QStringLiteral("Keine Änderungen."));
        QVERIFY(clickOn(settings, QStringLiteral("addStep")));
        QTRY_VERIFY(says(QStringLiteral("Liest die Änderung und beanstandet.")));
        QVERIFY(sceneStill(m_win));
        {
            QList<QQuickItem *> all;
            allItems(m_win->contentItem(), all);
            QQuickItem *add = nullptr;
            for (QQuickItem *i : all) if (i->objectName() == QLatin1String("addReview") && i->isVisible()) add = i;
            QVERIFY(add);
            QTest::mouseClick(m_win, Qt::LeftButton, {}, sceneCenter(add));
        }
        QTRY_VERIFY(says(QStringLiteral("Prüfschritt 3 von 3")));
        const auto startProfile = [&] {   // „Neues Prüfprofil …“ bleibt nicht gewählt, darum nicht über `pick`
            QVERIFY(clickOn(settings, QStringLiteral("stepProfile")));
            QQuickItem *b = part("stepProfile"), *last = nullptr;
            QPointer<QObject> pop = b->property("popup").value<QObject *>();
            QVERIFY(open(pop));
            auto *view = pop->property("contentItem").value<QQuickItem *>();
            QTRY_VERIFY(QMetaObject::invokeMethod(view, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, last), Q_ARG(int, b->property("count").toInt() - 1)) && last);
            QVERIFY(sceneStill(m_win));
            QTest::mouseClick(m_win, Qt::LeftButton, {}, sceneCenter(last));
            QTRY_VERIFY(!pop || !pop->property("visible").toBool());
        };
        const auto inName = [&] { QQuickItem *n = part("newProfileName"); return n && n->isVisible() && isInside(focusTarget(), n); };
        startProfile();
        QVERIFY(!QTest::currentTestFailed());
        QTRY_VERIFY(inName());
        QVERIFY(enter(settings, QStringLiteral("newProfileName"), QStringLiteral("Weg")));
        QVERIFY(clickOn(settings, QStringLiteral("newProfileCancel")));   // „Abbrechen“ im Kasten nimmt ihn fort
        QTRY_VERIFY(!part("newProfileName") || !part("newProfileName")->isVisible());
        startProfile();
        QVERIFY(!QTest::currentTestFailed());
        QTRY_VERIFY(inName());
        QCOMPARE(part("newProfileName")->property("text").toString(), QString());
        QVERIFY(enter(settings, QStringLiteral("newProfileName"), QStringLiteral("Funk")));
        QVERIFY(choose(0));   // der angefangene Kasten wartet am dritten Schritt
        QTRY_VERIFY(says(QStringLiteral("neues Prüfprofil angefangen")));
        QVERIFY(barred(QStringLiteral("Speichern")));
        shot("p4-neu");
        // Ein zweites an „Review“ gibt es nicht: Der Dialog springt zum angefangenen, und die Tastatur mit.
        QVERIFY(choose(1));
        startProfile();
        QVERIFY(!QTest::currentTestFailed());
        QTRY_VERIFY(says(QStringLiteral("Prüfschritt 3 von 3")));
        QTRY_VERIFY2(inName(), qPrintable(QDebug::toString(focusTarget())));
        QVERIFY(sceneStill(m_win) && inName());
        if (keys("Tippen nach dem Sprung (11)")) {
            QTest::keyClick(m_win, Qt::Key_End);
            typeText(m_win, QStringLiteral("x"));
            QTRY_COMPARE(part("newProfileName")->property("text").toString(), QStringLiteral("Funkx"));
            QTest::keyClick(m_win, Qt::Key_Backspace);
        }
        QTRY_VERIFY(part("newProfileName") && part("newProfileName")->property("text").toString() == QStringLiteral("Funk"));
        const QString bare = buttonWithoutArea(settings->property("contentItem").value<QQuickItem *>());
        QVERIFY2(bare.isEmpty(), qPrintable(bare));
        QVERIFY(press(QStringLiteral("Anlegen und verlangen")));
        QTRY_COMPARE(line(), QStringLiteral("Schwere Folge: Mindestens ein Prüfschritt hat danach keinen Prüfer."));
        shot("p4-kein-pruefer");
        QVERIFY(press(QStringLiteral("Folgen ansehen …")));
        QTRY_VERIFY(says(QStringLiteral("hat danach keinen Prüfer. Jeder Auftrag bleibt daran stehen.")));
        QVERIFY(dialogsSettled(settings) && barred(QStringLiteral("Trotzdem speichern")));
        QVERIFY(press(QStringLiteral("Zurück")) && press(QStringLiteral("Abbrechen")));
        QTRY_VERIFY(says(QStringLiteral("Änderungen verwerfen?")));
        QVERIFY(dialogsSettled(settings) && press(QStringLiteral("Verwerfen")) && gone(settings));
        QCOMPARE(gates().size(), 2);

        // Schritt 12
        QVERIFY(toSettings() && enter(settings, QStringLiteral("stepName"), QStringLiteral("Probe")));
        QVERIFY(sceneStill(m_win));
        QTest::mouseMove(m_win, QPoint(m_win->width() / 2, m_win->height() - 6));
        QTest::mouseClick(m_win, Qt::LeftButton, {}, QPoint(m_win->width() / 2, m_win->height() - 6));
        QTRY_VERIFY(settings->property("asking").toBool());
        QVERIFY(says(QStringLiteral("Änderungen verwerfen?")));
        shot("p5-verwerfen");
        QVERIFY(dialogsSettled(settings));
        if (keys("Esc bearbeitet weiter (12)")) QTest::keyClick(m_win, Qt::Key_Escape);
        else QVERIFY(press(QStringLiteral("Weiter bearbeiten")));
        QTRY_VERIFY(!settings->property("asking").toBool() && settings->property("visible").toBool());
        QVERIFY(QMetaObject::invokeMethod(m_win, "requestQuit"));
        QTRY_VERIFY(settings->property("asking").toBool());
        QObject *quit = byId(QStringLiteral("quitConfirmDialog"));
        QVERIFY(!quit->property("visible").toBool());
        QVERIFY(dialogsSettled(settings) && press(QStringLiteral("Verwerfen")) && gone(settings));
        const QVariant asked = m_win->property("confirmQuit");   // die Tests schalten die Rückfrage sonst ab
        const auto asBefore = qScopeGuard([&] { m_win->setProperty("confirmQuit", asked); });
        m_win->setProperty("confirmQuit", true);
        QVERIFY(QMetaObject::invokeMethod(m_win, "requestQuit") && open(quit));
        QVERIFY(dialogsSettled(quit) && press(QStringLiteral("Abbrechen")) && gone(quit));
        QCOMPARE(gates().first().name, QStringLiteral("Test"));

        // Schritt 13
        QVERIFY(toSettings());
        const auto rowIs = [&](int n, const char *name) { QQuickItem *i = stepRow(n) ? itemNamed(stepRow(n), QStringLiteral("rowName")) : nullptr; return i && i->property("text").toString() == QLatin1String(name); };
        if (keys("↓ ↑ Alt+↓ Alt+↑ Entf Enter Tab (13)")) {
            QTest::keyClick(m_win, Qt::Key_Down);
            QTRY_VERIFY(says(QStringLiteral("Prüfschritt 2 von 2")));
            QTest::keyClick(m_win, Qt::Key_Up);
            QTRY_VERIFY(says(QStringLiteral("Prüfschritt 1 von 2")));
            QTest::keyClick(m_win, Qt::Key_Down, Qt::AltModifier);
            QTRY_VERIFY(rowIs(1, "Test"));
            QTest::keyClick(m_win, Qt::Key_Up, Qt::AltModifier);
            QTRY_VERIFY(rowIs(0, "Test"));
            QTest::keyClick(m_win, Qt::Key_Delete);
            QTRY_VERIFY(button(QStringLiteral("Rückgängig")));
            QTest::keyClick(m_win, Qt::Key_Return);
            QTRY_VERIFY(!button(QStringLiteral("Rückgängig")));
            QCOMPARE(line(), QStringLiteral("Keine Änderungen."));
            QVERIFY(isInside(focusTarget(), part("pathList")));
            const qreal left = focusTarget()->mapToScene(QPointF()).x();
            QTest::keyClick(m_win, Qt::Key_Tab);   // nach rechts
            QVERIFY(!isInside(focusTarget(), part("pathList")) && focusTarget()->mapToScene(QPointF()).x() > left + part("pathList")->width() / 2);
        }
        // Ziehen: Esc bricht ab, Loslassen verschiebt.
        for (const bool stop : {true, false}) {
            if (stop && !keys("Esc beim Ziehen (13)")) continue;
            QVERIFY(sceneStill(m_win));
            const QPoint from = sceneCenter(stepRow(0)), at = sceneCenter(stepRow(1)) + QPoint(0, 14);
            QTest::mousePress(m_win, Qt::LeftButton, {}, from);
            for (int i = 1; i <= 12; ++i) { QTest::mouseMove(m_win, from + (at - from) * i / 12); QTest::qWait(10); }
            QTRY_VERIFY(part("pathList")->property("dragging").toBool());
            if (stop) QTest::keyClick(m_win, Qt::Key_Escape);
            QTest::mouseRelease(m_win, Qt::LeftButton, {}, at);
            QTRY_VERIFY(rowIs(stop ? 0 : 1, "Test"));
            QVERIFY(settings->property("visible").toBool());
        }
        QVERIFY(press(QStringLiteral("Abbrechen")));
        QTRY_VERIFY(settings->property("asking").toBool());
        QVERIFY(dialogsSettled(settings) && press(QStringLiteral("Verwerfen")) && gone(settings));

        // Schritt 14
        m_win->resize(m_win->minimumSize());
        QVERIFY(m_win->minimumWidth() <= 720 && m_win->minimumHeight() <= 620);
        QVERIFY(toSettings());
        QVERIFY(settings->property("twoColumns").toBool());
        const auto everyButtonFits = [&](QObject *d) {   // was in einer Rollfläche liegt, darf hinausgerollt sein
            auto *content = d->property("contentItem").value<QQuickItem *>();
            if (const QString bad = buttonWithoutArea(content); !bad.isEmpty()) return bad;
            QList<QQuickItem *> all;
            allItems(content, all);
            int seen = 0;
            for (QQuickItem *i : all) {
                if (!i->inherits("QQuickAbstractButton") || !i->isVisible()) continue;
                bool rolls = false;
                for (QQuickItem *c = i->parentItem(); c && c != content; c = c->parentItem()) rolls = rolls || c->inherits("QQuickFlickable");
                if (rolls) continue;
                ++seen;
                if (!QRectF({}, QSizeF(m_win->size())).contains(i->mapRectToScene(QRectF(0, 0, i->width(), i->height()))))
                    return i->property("text").toString() + QStringLiteral(" ragt hinaus");
            }
            return seen > 1 ? QString() : QStringLiteral("keine festen Knöpfe gefunden");
        };
        QCOMPARE(everyButtonFits(settings), QString());
        shot("p7-klein");
        QVERIFY(press(QStringLiteral("Abbrechen")) && gone(settings));
        QVERIFY(rightClick(rowOf(worker)) && press(QStringLiteral("Rolle und Zugehörigkeit …")) && open(role));
        QVERIFY(dialogsSettled(role) && sceneStill(m_win));
        QCOMPARE(everyButtonFits(role), QString());
        QVERIFY(press(QStringLiteral("Abbrechen")) && gone(role));
        if (!unchecked.isEmpty()) QSKIP(qPrintable(QStringLiteral("Rezept sonst durchlaufen; hier nicht geprüft: ") + unchecked.join(QStringLiteral("; "))));
    }
    void groupOfTheSameNameStaysAGroup()
    {
        showWindow(0);
        auto *setup = m_win->findChild<qtmux::RoleSetup *>();
        // Sobald die Leiste sich neu aufbaut, gehen Tooltips alter Zeilen fort.
        QList<QPointer<QObject>> popups;
        QObject *project = nullptr;
        for (QObject *o : m_win->findChildren<QObject *>()) {
            if (!o->inherits("QQuickPopup")) continue;
            popups << o;
            if (o->property("onRequestOnly").isValid()) project = o;
        }
        QVERIFY(setup && project);
        qtmux::hierarchy::Project p;
        p.id = QStringLiteral("g1");
        p.name = QStringLiteral("geraet");
        p.shortName = QStringLiteral("GE");
        QVERIFY(m_store->upsertProject(p));
        qtmux::Session *s = sessionOfWindow(0);
        auto *w = qobject_cast<qtmux::Window *>(m_windows->windowAt(0));
        const auto tidy = qScopeGuard([&] {
            QMetaObject::invokeMethod(project, "close");
            m_store->clearMembership(s->uid());
            m_store->removeProject(p.id);
            m_windows->setWindowGroup(m_windows->rowForId(w->id()), QString());
        });
        QTRY_VERIFY(headOf(QStringLiteral("geraet")));
        QObject *menu = nullptr;
        for (const auto &o : popups) if (o && o->property("groupList").isValid() && o->property("moveTargets").isValid()) menu = o;
        QVERIFY(menu);
        QVERIFY(QMetaObject::invokeMethod(menu, "groupRequested", Q_ARG(int, w->id()), Q_ARG(QString, QStringLiteral("geraet"))));
        QCOMPARE(w->group(), QStringLiteral("geraet"));
        QVERIFY(!m_store->hierarchy().membershipOf(s->uid()));
        // Der Hinweis kommt nach der Ruhezeit von selbst; bis dahin und danach ist kein Dialog offen.
        auto text = [&] { QQuickItem *h = child("projectHint"); QQuickItem *n = h && h->isVisible() ? itemNamed(h, QStringLiteral("hintName")) : nullptr;
                          return n ? n->property("text").toString() : QString(); };
        QTRY_COMPARE_WITH_TIMEOUT(text(), QStringLiteral("Passt zu Projekt: geraet"), 10000);
        for (const auto &o : popups) if (o && o->property("modal").toBool()) QVERIFY2(!o->property("visible").toBool(), o->metaObject()->className());
        QQuickItem *word = nullptr;
        QList<QQuickItem *> all;
        allItems(m_win->contentItem(), all);
        for (QQuickItem *i : all) if (i->objectName() == QLatin1String("groupWord") && i->isVisible()) word = i;
        QVERIFY2(word, "Der Gruppenkopf neben einem Projekt trägt kein „Gruppe“");

        QVERIFY(QMetaObject::invokeMethod(m_win, "openProjectDialog", Q_ARG(QVariant, false)));
        QTRY_VERIFY(project->property("opened").toBool());
        // Nur der Name passt: angeboten, nicht vorbelegt. Ein Handgriff wählt es.
        QVERIFY(!project->property("joining").toBool());
        QCOMPARE(project->property("current").toMap().value("joinProjectId").toString(), p.id);
        project->setProperty("joinOn", true);
        QVERIFY(project->property("joining").toBool());
        // Schon während der Sperrzeit liegt die Tastatur im Dialog, nicht im Terminal dahinter.
        QCOMPARE(focusTarget()->objectName(), QStringLiteral("joinCheck"));
        QVERIFY(!terminalHasFocus());
        // Das Fenster selbst behält die Tastatur, auch wenn das Namensfeld mit Fokus verschwindet und
        // wiederkommt; sonst hielte sie danach kein Dialog mehr.
        auto windowKeeps = [&] { return !keysArrive() || (m_win->activeFocusItem() && m_win->contentItem()->hasActiveFocus()); };
        QVERIFY(windowKeeps());
        project->setProperty("joinOn", false);
        for (QObject *o : project->findChildren<QObject *>())
            if (o->objectName() == QLatin1String("nameField")) QVERIFY(QMetaObject::invokeMethod(o, "forceActiveFocus"));
        QCOMPARE(focusTarget()->objectName(), QStringLiteral("nameField"));
        project->setProperty("joinOn", true);
        if (keysArrive()) QCOMPARE(focusTarget()->objectName(), QStringLiteral("joinCheck"));   // der Wächter folgt dem aktiven Fenster
        QVERIFY(windowKeeps());
        QVERIFY(dialogsSettled(project));
        QVERIFY(QMetaObject::invokeMethod(project, "createProject"));
        QTRY_VERIFY(!project->property("visible").toBool());
        QCOMPARE(m_store->hierarchy().projects().size(), 1);
        QVERIFY(m_store->hierarchy().membershipOf(s->uid()));
        QCOMPARE(m_store->hierarchy().membershipOf(s->uid())->node.id, p.id);
        QTRY_VERIFY(windowKeeps() && terminalHasFocus());
    }

    // Fenster im Projekt: Menüleiste gesperrt mit Grund, die übrigen Wege lehnen mit demselben Satz ab.
    // Und ein Name überall: Übersicht und Rollen-Dialog nennen die Sitzung wie die Seitenleiste.
    void projectWindowHasNoGroupAndOneName()
    {
        int row = 0;     // eines mit nur einer Sitzung: Sonst folgt deren Titel dem Namen
        while (row < m_windows->rowCount() && m_windows->windows().at(row)->paneCount() != 1) ++row;
        QVERIFY(row < m_windows->rowCount());
        showWindow(row);
        qtmux::Session *s = sessionOfWindow(row);
        auto *w = m_windows->windows().at(row);
        const QString was = w->name();
        qtmux::hierarchy::Project p;
        p.id = QStringLiteral("eins");
        p.name = QStringLiteral("Kiosk");
        QObject *bar = m_win->findChild<QObject *>(QStringLiteral("barGroupMenu"));
        QObject *lock = m_win->findChild<QObject *>(QStringLiteral("groupLockEntry"));
        QObject *menu = nullptr, *role = nullptr;
        for (QObject *o : m_win->findChildren<QObject *>()) {
            if (o->property("groupList").isValid() && o->property("moveTargets").isValid()) menu = o;
            if (o->property("sessionUid").isValid() && o->property("sessionLabel").isValid()) role = o;
        }
        QVERIFY(bar && lock && menu && role);
        const auto tidy = qScopeGuard([&] {
            QMetaObject::invokeMethod(role, "close");
            w->setName(was);
            m_store->clearMembership(s->uid());
            m_store->removeProject(p.id);
            for (int n = 0; n < m_windows->rowCount(); ++n)
                for (int i = 0; i < m_windows->rowCount(); ++i) m_windows->setWindowGroup(i, {});
        });
        // Zwei Gruppen: eine nur an diesem Fenster (sie ruht gleich), eine sichtbare an einem anderen.
        const auto entries = [&] {
            QHash<QString, QQuickItem *> out;
            for (int i = 0; i < bar->property("count").toInt(); ++i) {
                QQuickItem *it = nullptr;
                QMetaObject::invokeMethod(bar, "itemAt", Q_RETURN_ARG(QQuickItem *, it), Q_ARG(int, i));
                if (it) out.insert(it->property("text").toString(), it);
            }
            return out;
        };
        const QString rests = QStringLiteral("Ruht"), shown = QStringLiteral("Sichtbar"), fresh = QStringLiteral("Neue Gruppe …");
        m_windows->setWindowGroup(m_windows->rowForId(w->id()), rests);
        qtmux::Window *other = nullptr;
        for (qtmux::Window *x : m_windows->windows()) if (x != w) other = x;
        QVERIFY(other);
        m_windows->setWindowGroup(m_windows->rowForId(other->id()), shown);
        QTRY_VERIFY(entries().contains(rests) && entries().contains(shown));
        QVERIFY(entries().value(rests)->property("checked").toBool() && entries().value(shown)->property("enabled").toBool());
        QVERIFY(entries().value(fresh)->property("enabled").toBool());
        QVERIFY(!lock->property("visible").toBool() && m_win->property("activeGroupLock").toString().isEmpty());
        QVERIFY(m_store->upsertProject(p));
        QVERIFY(m_store->setMembership({s->uid(), {qtmux::hierarchy::NodeKind::Project, p.id}, qtmux::hierarchy::Role::Worker, {}}));
        QTRY_VERIFY(m_win->property("activeGroupLock").toString().contains(QStringLiteral("Kiosk")));
        QCOMPARE(lock->property("label").toString(), m_win->property("activeGroupLock").toString());
        for (int i = 0; i < bar->property("count").toInt(); ++i) {
            QQuickItem *it = nullptr;
            QMetaObject::invokeMethod(bar, "itemAt", Q_RETURN_ARG(QQuickItem *, it), Q_ARG(int, i));
            QVERIFY(it && !it->property("enabled").toBool());
        }
        // Die ruhende bietet niemand an, und nichts ist angehakt.
        QTRY_VERIFY(!entries().contains(rests));
        QVERIFY(entries().contains(shown) && !entries().value(shown)->property("checked").toBool());
        // Kontextmenü und Palette: Es geschieht nichts, und der Mensch liest denselben Satz.
        QObject *toast = byId(QStringLiteral("toast")), *ask = byId(QStringLiteral("groupNameDialog"));
        QVERIFY(toast && ask);
        const QString why = m_win->property("activeGroupLock").toString();
        const auto refused = [&](const char *way) {
            QVERIFY2(toast->property("text").toString() == why, way);
            QVERIFY2(w->group() == rests && !ask->property("visible").toBool(), way);
            toast->setProperty("text", QString());
        };
        toast->setProperty("text", QString());
        QVERIFY(QMetaObject::invokeMethod(menu, "groupRequested", Q_ARG(int, w->id()), Q_ARG(QString, shown)));
        refused("Kontextmenü");
        QVariant list;
        QVERIFY(QMetaObject::invokeMethod(m_win, "paletteCommands", Q_RETURN_ARG(QVariant, list)));
        const QJSValue commands = list.value<QJSValue>();
        QStringList titles, ways{QStringLiteral("Fenster gruppieren …"), QStringLiteral("Fenster aus Gruppe nehmen"),
                                 QStringLiteral("Fenster zu Gruppe: Sichtbar")};
        for (int i = 0; i < commands.property(QStringLiteral("length")).toInt(); ++i) {
            const QJSValue c = commands.property(quint32(i));
            titles << c.property(QStringLiteral("title")).toString();
            if (!ways.removeOne(titles.last())) continue;
            QVERIFY(!c.property(QStringLiteral("run")).call().isError());
            refused(qPrintable(titles.last()));
            if (QTest::currentTestFailed()) return;
        }
        QVERIFY2(ways.isEmpty(), qPrintable(ways.join(QLatin1Char(','))));   // jeder Weg wurde gegangen
        for (const QString &t : std::as_const(titles)) QVERIFY2(!t.contains(rests), qPrintable(t));

        w->setName(QStringLiteral("KI Coordinator"));
        QVERIFY(s->title() != w->name());
        QVariant tile, dialog;
        QVERIFY(QMetaObject::invokeMethod(m_win, "windowTitle", Q_RETURN_ARG(QVariant, tile), Q_ARG(QVariant, QVariant::fromValue<QObject *>(w)),
                                          Q_ARG(QVariant, s->id())));
        QVERIFY(QMetaObject::invokeMethod(m_win, "sessionNameOf", Q_RETURN_ARG(QVariant, dialog), Q_ARG(QVariant, s->id()), Q_ARG(QVariant, QString())));
        QVERIFY(tile.toString().endsWith(w->name()));
        QCOMPARE(dialog.toString(), tile.toString());
        QVERIFY(QMetaObject::invokeMethod(role, "openFor", Q_ARG(QVariant, s->uid()), Q_ARG(QVariant, QVariant()),
                                          Q_ARG(QVariant, QVariant()), Q_ARG(QVariant, QVariant())));
        QTRY_VERIFY(role->property("opened").toBool());
        const QString label = QStringLiteral("%1 (#%2)").arg(tile.toString()).arg(s->id());
        QTRY_COMPARE(role->property("sessionLabel").toString(), label);
        auto *overview = role->property("overview").value<QObject *>();
        QVERIFY(overview);
        QVariantMap entry;
        QVERIFY(QMetaObject::invokeMethod(overview, "session", Q_RETURN_ARG(QVariantMap, entry), Q_ARG(QString, s->uid())));
        QCOMPARE(entry.value(QStringLiteral("title")).toString(), tile.toString());
        // Umbenannt, während die Übersicht zählt: Sie rechnet neu.
        QCoreApplication::processEvents();     // was noch gebündelt aussteht, zählt nicht mit
        const int before = overview->property("revision").toInt();
        QCoreApplication::processEvents();
        QCOMPARE(overview->property("revision").toInt(), before);
        w->setName(QStringLiteral("Leitung"));
        QTRY_VERIFY(overview->property("revision").toInt() != before);
    }

    // Solange ein Dialog offen ist, landet keine Taste dahinter: auch nicht, wenn etwas anderes
    // (neues Fenster per MCP, Rollensatz) das aktive Pane fokussiert.
    void noKeyReachesTheTerminalBehindADialog_data()
    {
        QTest::addColumn<QString>("dialog");
        QTest::newRow("rolle") << QStringLiteral("role");
        QTest::newRow("familie") << QStringLiteral("family");
        QTest::newRow("familie-wechseln") << QStringLiteral("move");
        QTest::newRow("entscheidung") << QStringLiteral("decision");
        QTest::newRow("auftrag-beenden") << QStringLiteral("close");
        QTest::newRow("projekt-loeschen") << QStringLiteral("delete");
    }
    void noKeyReachesTheTerminalBehindADialog()
    {
        NEEDS_ACTIVE_WINDOW();
        QFETCH(QString, dialog);
        showWindow(0);
        QTRY_VERIFY(terminalHasFocus());
        qtmux::hierarchy::Project p;
        p.id = QStringLiteral("dicht");
        p.name = QStringLiteral("Dicht");
        QVERIFY(m_store->upsertProject(p));
        const bool closing = dialog == QLatin1String("close");
        const bool decision = closing || dialog == QLatin1String("decision");
        const bool deleting = dialog == QLatin1String("delete");
        const char *own = deleting ? "nodeId" : dialog == QLatin1String("role") ? "nodeKind" : closing ? "gone" : decision ? "lapsed" : "familyId";
        QObject *dlg = nullptr;
        for (QObject *o : m_win->findChildren<QObject *>())
            if (o->inherits("QQuickPopup") && o->property(own).isValid() && o->metaObject()->indexOfProperty(deleting ? "plan" : closing ? "number" : decision ? "declining" : "canApply") >= 0) dlg = o;
        QVERIFY(dlg);
        if (deleting) {
            QVERIFY(QMetaObject::invokeMethod(dlg, "openFor", Q_ARG(QVariant, p.id)));
        } else if (dialog == QLatin1String("role"))
            QVERIFY(QMetaObject::invokeMethod(m_win, "moveWindowToNode", Q_ARG(QVariant, 0),
                                              Q_ARG(QVariant, QStringLiteral("project")), Q_ARG(QVariant, p.id)));
        else if (dialog == QLatin1String("family"))
            QVERIFY(QMetaObject::invokeMethod(dlg, "openCreate"));
        else if (decision) {
            // Eine Auslieferung, die auf den Menschen wartet.
            using namespace qtmux::hierarchy;
            using qtmux::roleaccess::Caller;
            using qtmux::taskbook::Op;
            const QString c = sessionOfWindow(0)->uid(), w = sessionOfWindow(1)->uid();
            QVERIFY(m_store->setMembership({c, {NodeKind::Project, p.id}, Role::Coordinator, {}}));
            QVERIFY(m_store->setMembership({w, {NodeKind::Project, p.id}, Role::Worker, {}}));
            const auto r = m_tasks->assign(m_store->hierarchy(), Caller::session(c), w, QStringLiteral("Dicht"), {});
            QVERIFY(r.ok);
            qtmux::taskbook::OpArgs a;
            a.commit = QStringLiteral("abcdef0123456789");
            QVERIFY(m_tasks->apply(m_store->hierarchy(), Caller::session(w), r.task.ref, Op::Start, {}).ok);
            QVERIFY(m_tasks->apply(m_store->hierarchy(), Caller::session(w), r.task.ref, Op::Submit, a).ok);
            auto *board = m_win->findChild<qtmux::TaskBoard *>();
            QVERIFY(board);
            QString key;
            for (const QVariant &v : board->waiting())
                if (v.toMap().value("title").toString() == QLatin1String("Dicht")) key = v.toMap().value("key").toString();
            QVERIFY(!key.isEmpty());
            if (closing)
                QVERIFY(QMetaObject::invokeMethod(dlg, "openFor", Q_ARG(QVariant, QStringLiteral("project:") + p.id), Q_ARG(QVariant, r.task.ref.number)));
            else
                QVERIFY(QMetaObject::invokeMethod(dlg, "openFor", Q_ARG(QVariant, key)));
        } else
            QVERIFY(QMetaObject::invokeMethod(dlg, "openMove", Q_ARG(QVariant, p.id), Q_ARG(QVariant, QString()), Q_ARG(QVariant, p.name)));
        QTRY_VERIFY(dlg->property("opened").toBool());
        releaseDrafts();
        const QString before = snapshot();
        for (int i = 0; i < 3; ++i) {
            call("focusActivePane");
            QCoreApplication::processEvents();
            QVERIFY2(!terminalHasFocus(), "Das Terminal hinter dem Dialog hat die Tastatur");
            QTest::keyClick(m_win, Qt::Key_X);
        }
        // Zurück geht der Fokus dorthin, wo er im Dialog lag, samt Fokusring.
        const QString wanted = deleting ? QStringLiteral("projectDeleteCancel") : dialog == QLatin1String("role") ? QStringLiteral("cancelButton")
                             : closing ? QStringLiteral("closeTaskCancel") : decision ? QStringLiteral("decisionLater") : QStringLiteral("familyCancel");
        QQuickItem *cancel = nullptr;
        QList<QQuickItem *> todo{dlg->property("contentItem").value<QQuickItem *>()};
        while (!todo.isEmpty() && !cancel) {
            QQuickItem *it = todo.takeFirst();
            if (it->objectName() == wanted) cancel = it;
            todo << it->childItems();
        }
        QVERIFY(cancel);
        cancel->forceActiveFocus(Qt::TabFocusReason);
        QTRY_VERIFY(cancel->property("visualFocus").toBool());
        call("focusActivePane");
        QCoreApplication::processEvents();
        QCOMPARE(m_win->activeFocusItem(), cancel);
        QVERIFY(cancel->property("visualFocus").toBool());
        // Dasselbe, wenn das Pane den Fokus bekommt, während das Fenster nicht aktiv ist: Sobald es
        // aktiv wird, hat ihn der Dialog.
        QWindow other;
        other.resize(50, 50);
        other.show();
        other.requestActivate();
        QTRY_VERIFY(!m_win->isActive());
        call("focusActivePane");
        QCoreApplication::processEvents();
        QVERIFY2(terminalHasFocus(), "Positivkontrolle: Im inaktiven Fenster liegt der Fokus jetzt am Terminal");
        m_win->requestActivate();
        QTRY_VERIFY(m_win->isActive());
        QVERIFY(!terminalHasFocus());
        QTRY_COMPARE(m_win->activeFocusItem(), cancel);
        QVERIFY2(cancel->property("visualFocus").toBool(), "Der Knopf hat den Fokus, aber keinen Ring");
        QTest::keyClick(m_win, Qt::Key_X);
        afterEcho();
        QCOMPARE(snapshot(), before);
        QVERIFY(!anyOwnerTyping());
        QVERIFY(QMetaObject::invokeMethod(dlg, "close"));
        QTRY_VERIFY(!dlg->property("visible").toBool());
        QTRY_VERIFY(terminalHasFocus());
        if (decision) for (int i : {0, 1}) m_store->clearMembership(sessionOfWindow(i)->uid());
        QVERIFY(m_store->removeProject(p.id));
    }

    // Dieselbe Regel für jeden anderen Dialog des Hauptfensters (R3-9), über seine Kennung in Main.qml.
    // Was dort modal ist und hier fehlt, meldet everyModalDialogIsInTheList.
    static QStringList modalDialogs()
    {
        return {QStringLiteral("sshDialog"), QStringLiteral("serialDialog"), QStringLiteral("profileEditDialog"),
                QStringLiteral("sftpDialog"), QStringLiteral("secretEditDialog"), QStringLiteral("vaultChangePwDialog"),
                QStringLiteral("aboutDialog"), QStringLiteral("schemeImportError"), QStringLiteral("pasteWarnDialog"),
                QStringLiteral("queueTextDialog"), QStringLiteral("queueViewDialog"), QStringLiteral("groupNameDialog"),
                QStringLiteral("windowRenameDialog"), QStringLiteral("quitConfirmDialog"), QStringLiteral("execOpenDialog"),
                QStringLiteral("updateDialog"), QStringLiteral("proxyAuthDialog"), QStringLiteral("projectDialog"),
                QStringLiteral("roleSetDialog"), QStringLiteral("roleDialog"), QStringLiteral("familyDialog"),
                QStringLiteral("projectSettingsDialog"), QStringLiteral("decisionDialog"), QStringLiteral("taskCloseDialog"),
                QStringLiteral("projectDeleteDialog"), QStringLiteral("closeAskDialog"), QStringLiteral("viewSaveDialog"),
                QStringLiteral("viewsDialog"), QStringLiteral("viewRestoreDialog")};
    }
    // Kennung in Main.qml; was in eigenen Dateien steht (qml/bars/), trägt denselben Namen als objectName.
    QObject *byId(const QString &id) const
    {
        QObject *o = qmlContext(m_win)->objectForName(id);
        return o ? o : m_win->findChild<QObject *>(id);
    }
    void everyModalDialogIsInTheList()
    {
        QSet<QObject *> listed;
        for (const QString &id : modalDialogs()) {
            QVERIFY2(byId(id), qPrintable(id));
            listed << byId(id);
        }
        QStringList missing;
        for (QObject *o : m_win->findChildren<QObject *>())
            // Dialoge des Einstellungsfensters liegen in einem eigenen Fenster, nie über einem Terminal.
            if (o->inherits("QQuickPopup") && o->property("modal").toBool() && !listed.contains(o)
                && qmlContext(o) == qmlContext(m_win))
                missing << o->property("title").toString() + QLatin1Char('/') + QLatin1String(o->metaObject()->className());
        QVERIFY2(missing.isEmpty(), qPrintable(missing.join(QStringLiteral(", "))));
    }
    // Im kleinsten Fenster liegt jeder Dialog ganz im Fenster, samt seinen Knöpfen. Eine kleinere
    // gespeicherte Größe hebt schon der Start an (initTestCase legt eine ab).
    void everyDialogFitsTheSmallestWindow()
    {
        const QSize was = m_win->size(), least = m_win->minimumSize();
        QVERIFY2(least.width() > 0 && least.height() > 0, "Das Hauptfenster hat keine Mindestgröße");
        // Eigener ctest-Lauf mit kleinem Bildschirm (`_smallscreen`): Das Minimum gibt nach, die Knöpfe bleiben.
        const QRect screen = m_win->screen()->availableGeometry();
        const bool lowScreen = qEnvironmentVariableIsSet("QTMUX_TEST_SMALL_SCREEN");
        QCOMPARE(lowScreen, screen.height() < 620);
        QVERIFY2(m_win->frameGeometry().top() >= screen.top(), "Die Titelleiste liegt über dem Bildschirm");
        QVERIFY(least.width() <= screen.width() && least.height() + m_win->frameMargins().top() <= screen.height());
        if (lowScreen) qInfo() << "Bildschirm" << screen << "Fenster" << m_win->frameGeometry() << "Minimum" << least;
        const auto back = qScopeGuard([&] { m_win->resize(was); });
        m_win->resize(least);
        QTRY_COMPARE(m_win->contentItem()->size().toSize(), least);
        QVERIFY(sceneStill(m_win));
        if (const QString dir = qEnvironmentVariable("QTMUX_SIDEBAR_SHOT_DIR"); !dir.isEmpty())
            m_win->grabWindow().save(dir + QStringLiteral("/kleinstes-fenster.png"));
        QStringList bad;
        for (const QString &id : modalDialogs()) {
            QObject *dlg = byId(id);
            QVERIFY(dlg && QMetaObject::invokeMethod(dlg, "open"));
            if (!QTest::qWaitFor([&] { return dlg->property("opened").toBool(); })) { bad << id + QStringLiteral(": öffnet nicht"); continue; }
            if (!sceneStill(m_win)) bad << id + QStringLiteral(": kommt nicht zur Ruhe");
            auto *content = dlg->property("contentItem").value<QQuickItem *>();
            QQuickItem *face = content->parentItem();
            const QRectF at = face->mapRectToScene(QRectF(0, 0, face->width(), face->height()));
            const QString size = QStringLiteral("%1: %2×%3 bei %4,%5").arg(id).arg(at.width()).arg(at.height()).arg(at.x()).arg(at.y());
            if (qEnvironmentVariableIsSet("QTMUX_TEST_SIZES")) qInfo().noquote() << size << dlg->property("implicitHeight").toReal();
            // Qt staucht einen zu hohen Dialog auf das Fenster; dann fehlt ihm unten etwas.
            const qreal wants = dlg->property("implicitHeight").toReal();
            // Wer seinen Inhalt rollt, darf niedriger sein; seine Knopfreihe steht dann fest im Bild.
            auto *row = dlg->property("buttonArea").value<QQuickItem *>();
            if (!row && lowScreen) row = dlg->property("footer").value<QQuickItem *>();   // Knopfreihe von Qt
            const bool rolls = row && at.contains(row->mapRectToScene(QRectF(0, 0, row->width(), row->height())));
            if (!QRectF(QPointF(), QSizeF(least)).contains(at) || (wants > at.height() + 1 && !rolls))
                bad << size + QStringLiteral(" (braucht %1)").arg(wants);
            // Mit den Wegweisern (Reviewer in einem Projekt) ist der Rollen-Dialog am höchsten.
            if (id == QLatin1String("roleDialog")) {
                const QString who = sessionOfWindow(0)->uid();
                QVERIFY(m_store->upsertProject({.id = QStringLiteral("hoch"), .name = QStringLiteral("Hoch")}));
                QMetaObject::invokeMethod(dlg, "openFor", Q_ARG(QVariant, who), Q_ARG(QVariant, QStringLiteral("project")), Q_ARG(QVariant, QStringLiteral("hoch")), Q_ARG(QVariant, QStringLiteral("reviewer")));
                QQuickItem *guide = itemNamed(content, QStringLiteral("settingsButton"));
                if (!QTest::qWaitFor([&] { return guide && guide->isVisible(); }) || !sceneStill(m_win)) bad << id + QStringLiteral(": kein Wegweiser");
                for (const char *n : {"applyButton", "cancelButton"}) {
                    QQuickItem *b = itemNamed(content, QString::fromLatin1(n));
                    const QRectF r = b->mapRectToScene(QRectF(0, 0, b->width(), b->height()));
                    if (!b->isVisible() || !QRectF(QPointF(), QSizeF(least)).contains(r)) bad << id + QStringLiteral(": ") + QString::fromLatin1(n) + QStringLiteral(" steht nicht ganz im Bild");
                }
                m_store->removeProject(QStringLiteral("hoch"));
            }
            // Der Familien-Dialog wächst mit der Zahl der Projekte: Die Liste rollt, die Knöpfe bleiben.
            if (id == QLatin1String("familyDialog")) {
                for (int i = 0; i < 30; ++i) QVERIFY(m_store->upsertProject({.id = QStringLiteral("viel%1").arg(i), .name = QStringLiteral("Projekt mit einem langen Namen %1").arg(i)}));
                QMetaObject::invokeMethod(dlg, "openCreateWith", Q_ARG(QVariant, QVariantList{QStringLiteral("viel3")}));
                if (!QTest::qWaitFor([&] { return itemNamed(content, QStringLiteral("familyProject-viel29")) != nullptr; }) || !sceneStill(m_win)) bad << id + QStringLiteral(": keine Projekte");
                for (const char *n : {"familyApply", "familyCancel"}) {
                    QQuickItem *b = itemNamed(content, QString::fromLatin1(n));
                    const QRectF r = b->mapRectToScene(QRectF(0, 0, b->width(), b->height()));
                    if (!b->isVisible() || !QRectF(QPointF(), QSizeF(least)).contains(r)) bad << id + QStringLiteral(": ") + QString::fromLatin1(n) + QStringLiteral(" steht nicht ganz im Bild");
                }
                for (int i = 0; i < 30; ++i) m_store->removeProject(QStringLiteral("viel%1").arg(i));
            }
            if (lowScreen && id == QLatin1String("sftpDialog")) {   // höher als der Bildschirm: Die Liste gibt nach
                auto *list = qobject_cast<QQuickItem *>(byId(QStringLiteral("sftpList")));
                const qreal end = list->mapRectToScene(QRectF(0, 0, list->width(), list->height())).bottom();
                if (end > row->mapToScene(QPointF()).y()) bad << id + QStringLiteral(": die Liste liegt über den Knöpfen");
            }
            QMetaObject::invokeMethod(dlg, "close");
            if (!QTest::qWaitFor([&] { return !dlg->property("visible").toBool(); })) bad << id + QStringLiteral(": schließt nicht");
        }
        QVERIFY2(bad.isEmpty(), qPrintable(bad.join(QStringLiteral("; "))));
    }
    /// Die drei Dialoge mit dem Hinweis „Rechte werden durchgesetzt“, in beiden Sprachen, in normaler Höhe und so
    /// niedrig, dass der Inhalt rollt (unter der Mindesthöhe, wie auf einem kleinen Bildschirm). Der Hinweis passt in
    /// die Breite, die Knopfreihe bleibt im Bild. QTMUX_DIALOG_SHOT_DIR=<Ordner> schreibt die zwölf Bilder dazu.
    void setupDialogsInALowWindow()
    {
        const QString shots = qEnvironmentVariable("QTMUX_DIALOG_SHOT_DIR");
        QTemporaryDir place;
        const QString dir = place.filePath(QStringLiteral("kasse"));
        QVERIFY(QDir().mkpath(dir));
        const QSize was = m_win->size(), least = m_win->minimumSize();
        QTranslator en;
        QVERIFY(en.load(QStringLiteral(QTMUX_EN_QM)));
        auto *app = m_engine->singletonInstance<qtmux::AppController *>("QTmux", "App");
        const QVariant language = app->property("language");
        const auto back = qScopeGuard([&] {
            QCoreApplication::removeTranslator(&en);
            app->setProperty("language", language);
            m_engine->retranslate();
            m_win->setMinimumSize(least);
            m_win->resize(was);
        });
        m_win->setMinimumSize(QSize(320, 240));
        // Ohne echte Schriften ist der Inhalt höher; „genug Platz“ heißt dann mehr.
        const int tall = qtmux_test::realFonts() ? 900 : 1800, low = 440;
        for (const bool english : {false, true}) {
            app->setProperty("language", english ? QStringLiteral("en") : QStringLiteral("de"));
            if (english) QCoreApplication::installTranslator(&en);
            m_engine->retranslate();
            for (const int height : {tall, low}) {
                m_win->resize(1000, height);
                QTRY_COMPARE(m_win->contentItem()->size().toSize(), QSize(1000, height));
                for (const char *id : {"projectDialog", "familyDialog", "roleSetDialog"}) {
                    const QString what = QStringLiteral("%1-%2-%3").arg(QLatin1String(id), english ? QStringLiteral("en") : QStringLiteral("de")).arg(height);
                    QObject *dlg = byId(QLatin1String(id));
                    QVERIFY(dlg);
                    // Vor dem Öffnen, wie beim ersten Aufbau.
                    QQuickItem *note = itemNamed(dlg->property("contentItem").value<QQuickItem *>(), QStringLiteral("firstSetupNote"));
                    QVERIFY2(note, qPrintable(what));
                    note->setProperty("enforces", true);
                    const auto calm = qScopeGuard([&] { note->setProperty("enforces", false); });
                    if (qstrcmp(id, "projectDialog") == 0) QMetaObject::invokeMethod(dlg, "startFor", Q_ARG(QVariant, dir));
                    else if (qstrcmp(id, "familyDialog") == 0) QMetaObject::invokeMethod(dlg, "openCreateWith", Q_ARG(QVariant, QVariantList()));
                    else QMetaObject::invokeMethod(dlg, "start", Q_ARG(QVariant, dir));
                    const auto shut = qScopeGuard([&] { QMetaObject::invokeMethod(dlg, "close"); });
                    QTRY_VERIFY2(dlg->property("opened").toBool(), qPrintable(what));
                    QTRY_VERIFY2(note->isVisible(), qPrintable(what));
                    QVERIFY2(sceneStill(m_win) && dialogsSettled(dlg), qPrintable(what));
                    if (!shots.isEmpty()) QVERIFY(m_win->grabWindow().save(shots + QLatin1Char('/') + what + QStringLiteral(".png")));

                    QQuickItem *area = note->parentItem();
                    while (area && !area->inherits("QQuickFlickable")) area = area->parentItem();
                    QVERIFY2(area, qPrintable(what));
                    QVERIFY2(area->property("interactive").toBool() == (height == low), qPrintable(what));
                    const QRectF n = note->mapRectToItem(area, QRectF(0, 0, note->width(), note->height()));
                    QVERIFY2(n.left() >= 0 && n.right() <= area->width(), qPrintable(QStringLiteral("%1: %2 bis %3 von %4").arg(what).arg(n.left()).arg(n.right()).arg(area->width())));
                    const auto *row = dlg->property("buttonArea").value<QQuickItem *>();
                    QVERIFY2(row && QRectF(0, 0, 1000, height).contains(row->mapRectToScene(QRectF(0, 0, row->width(), row->height()))), qPrintable(what));
                    QMetaObject::invokeMethod(dlg, "close");
                    QTRY_VERIFY2(!dlg->property("visible").toBool(), qPrintable(what));
                }
            }
        }
    }
    /// Ist eine Zeile breiter als der Dialog, schiebt sie den ganzen Inhalt mit, auch „›“; rollt er, schneidet die
    /// Fläche den Rand ab, und der Klick dort trifft nichts (Linux-Lauf 51874222332). Darum: Bei rollendem Inhalt ragt
    /// kein sichtbarer Knopf und keine Zeile der drei Dialoge über die Breite. Scharf ist das erst mit breiten Zeichen
    /// (ctest: `_dialogs_wide`).
    void dialogLinesStayInside_data()
    {
        QTest::addColumn<QString>("id");
        QTest::addColumn<bool>("english");
        for (const char *id : {"projectDialog", "familyDialog", "familyDialog-move", "roleSetDialog", "roleSetDialog-busy"})
            for (const bool english : {false, true}) QTest::addRow("%s-%s", id, english ? "en" : "de") << QString::fromLatin1(id) << english;
    }
    void dialogLinesStayInside()
    {
        QFETCH(QString, id);
        QFETCH(bool, english);
        const QString state = id.section(QLatin1Char('-'), 1);
        id = id.section(QLatin1Char('-'), 0, 0);
        QTemporaryDir place;
        const QString dir = place.filePath(QStringLiteral("kasse"));
        QVERIFY(QDir().mkpath(dir));
        const QSize was = m_win->size(), least = m_win->minimumSize();
        QTranslator en;
        QVERIFY(en.load(QStringLiteral(QTMUX_EN_QM)));
        auto *app = m_engine->singletonInstance<qtmux::AppController *>("QTmux", "App");
        const QVariant language = app->property("language");
        QObject *dlg = byId(id);
        QVERIFY(dlg);
        QQuickItem *content = dlg->property("contentItem").value<QQuickItem *>();
        QQuickItem *note = itemNamed(content, QStringLiteral("firstSetupNote"));
        QVERIFY(note);
        const auto back = qScopeGuard([&] {
            if (state == QLatin1String("busy")) dlg->setProperty("busy", false);
            QMetaObject::invokeMethod(dlg, "close");
            note->setProperty("enforces", false);
            QCoreApplication::removeTranslator(&en);
            app->setProperty("language", language);
            m_engine->retranslate();
            m_win->setMinimumSize(least);
            m_win->resize(was);
        });
        app->setProperty("language", english ? QStringLiteral("en") : QStringLiteral("de"));
        if (english) QCoreApplication::installTranslator(&en);
        m_engine->retranslate();
        m_win->setMinimumSize(QSize(320, 240));
        m_win->resize(1000, state == QLatin1String("move") ? 260 : 440);
        note->setProperty("enforces", true);
        if (id == QLatin1String("projectDialog")) {
            // Alles, was der Dialog zeigen kann: blättern, abgelehnte Vorschläge, anderes Verzeichnis.
            QMetaObject::invokeMethod(dlg, "startFor", Q_ARG(QVariant, dir));
            const QVariant shown = dlg->property("current");
            const QString key = (shown.canConvert<QJSValue>() ? shown.value<QJSValue>().toVariant() : shown).toMap().value(QStringLiteral("key")).toString();
            QVERIFY(!key.isEmpty());
            dlg->setProperty("onlyDir", QString());
            dlg->setProperty("showRejected", true);
            dlg->setProperty("run", QStringList{key, QStringLiteral("zweiter")});
            dlg->setProperty("rejected", QStringList{dir});
        } else if (id == QLatin1String("familyDialog")) {
            const QString said = QStringLiteral("Das Projekt „Kasse“ gehört danach zur Familie „Laden“, und seine Sitzungen sind für sie zu sehen.");
            QMetaObject::invokeMethod(dlg, "openCreateWith", Q_ARG(QVariant, QVariantList()));
            if (state == QLatin1String("move")) { dlg->setProperty("projectName", QStringLiteral("Kasse")); dlg->setProperty("mode", state); }
            else dlg->setProperty("projects", QVariantList{QVariantMap{{"id", "p1"}, {"name", "Kasse"}, {"label", "Kasse (Familie Laden)"}, {"familyId", "x"}}});
            dlg->setProperty("plan", QVariantMap{{"ok", true}, {"text", said}, {"blocked", said}, {"confirm", "x"}});
        } else {
            QMetaObject::invokeMethod(dlg, "start", Q_ARG(QVariant, dir));
            dlg->setProperty("families", QStringList{QStringLiteral("Laden")});
        }
        QTRY_VERIFY(dlg->property("opened").toBool());
        if (id == QLatin1String("roleSetDialog")) {
            QTRY_VERIFY(!dlg->property("plan").isNull() && !dlg->property("busy").toBool());
            if (state == QLatin1String("busy")) dlg->setProperty("busy", true);
        }
        QVERIFY(sceneStill(m_win) && dialogsSettled(dlg));
        QQuickItem *body = itemNamed(content, QStringLiteral("body"));
        QVERIFY(body && body->property("interactive").toBool());   // sonst schnitte niemand etwas ab

        QList<QQuickItem *> all;
        allItems(content, all);
        QStringList wide;
        int texts = 0, buttons = 0;
        for (QQuickItem *i : all) {
            const bool text = i->inherits("QQuickText"), button = i->inherits("QQuickAbstractButton");
            if (!i->isVisible() || i->width() <= 0 || (!text && !button)) continue;
            if (text && i->property("text").toString().size() < 2) continue;   // Häkchen und Pfeile zählen über ihren Knopf
            ++(text ? texts : buttons);
            // Ohne Umbruch und Kürzung malt ein Text über seine eigene Breite hinaus.
            const bool cut = text && i->property("elide").toInt() != int(Qt::ElideNone);
            const qreal painted = text && !cut ? qMax(i->width(), i->property("contentWidth").toReal()) : i->width();
            const QRectF r = i->mapRectToItem(content, QRectF(0, 0, painted, i->height()));
            if (r.left() < -0.5 || r.right() > content->width() + 0.5)
                wide << QStringLiteral("%1 „%2“: %3 bis %4").arg(text ? QStringLiteral("Zeile") : QStringLiteral("Knopf"),
                                                                i->property("text").toString().left(40)).arg(r.left()).arg(r.right());
        }
        QVERIFY(texts > 3 && buttons > 1);
        QVERIFY2(wide.isEmpty(), qPrintable(QStringLiteral("Breite %1: ").arg(content->width()) + wide.join(QStringLiteral("; "))));
    }
    void olderDialogsKeepTheKeyboard_data()
    {
        QTest::addColumn<QString>("id");
        for (const QString &id : modalDialogs()) QTest::newRow(qPrintable(id)) << id;
        QTest::newRow("cmdPopup") << QStringLiteral("cmdPopup");
        for (const char *m : {"typeMenu", "termContextMenu", "windowMenu", "groupMenu", "nodeMenu", "restoreNotice"})
            QTest::newRow(m) << QString::fromLatin1(m);
    }
    void olderDialogsKeepTheKeyboard()
    {
        NEEDS_ACTIVE_WINDOW();
        QFETCH(QString, id);
        showWindow(0);
        QTRY_VERIFY(terminalHasFocus());
        QObject *dlg = byId(id);
        if (dlg && id == QLatin1String("restoreNotice"))   // die Liste hinter dem Hinweis
            for (QObject *o : dlg->findChildren<QObject *>()) if (o->inherits("QQuickPopup") && !o->inherits("QQuickToolTip")) { dlg = o; break; }
        QVERIFY(dlg && dlg->inherits("QQuickPopup"));
        for (int i = 0; i < 5; ++i) QCoreApplication::processEvents();   // `showWindow` fokussiert verzögert
        releaseDrafts();
        const QString before = snapshot();
        const bool palette = id == QLatin1String("cmdPopup");
        const auto shut = qScopeGuard([&] {
            QMetaObject::invokeMethod(dlg, "close");
            byId(QStringLiteral("cmdInput"))->setProperty("text", QString());
        });
        if (palette) QVERIFY(QMetaObject::invokeMethod(byId(QStringLiteral("cmdInput")), "forceActiveFocus"));
        else QVERIFY(QMetaObject::invokeMethod(dlg, "open"));
        QTRY_VERIFY(dlg->property("opened").toBool());
        QCoreApplication::processEvents();
        QVERIFY2(!terminalHasFocus(), "Schon beim Öffnen liegt die Tastatur im Terminal");
        for (int i = 0; i < 3; ++i) {
            call("focusActivePane");   // was ein neues Fenster oder ein beendetes Pane auslöst
            QCoreApplication::processEvents();
            QVERIFY2(!terminalHasFocus(), "Das Terminal dahinter hat die Tastatur");
            QTest::keyClick(m_win, Qt::Key_X);
        }
        afterEcho();
        QCOMPARE(snapshot(), before);
        QVERIFY(!anyOwnerTyping());
        QVERIFY(dlg->property("visible").toBool());
        QVERIFY(QMetaObject::invokeMethod(dlg, "close"));
        QTRY_VERIFY(!dlg->property("visible").toBool());
        call("focusActivePane");
        QTRY_VERIFY(terminalHasFocus());   // danach gehört sie wieder dem Terminal
    }

    // Dieselbe Regel mit dem echten Auslöser: ein Agent ruft über HTTP `create_session` mit
    // focus=true und danach `close_session` auf.
    QString mcp(const QString &tool, const QJsonObject &args)
    {
        const QByteArray body = QJsonDocument(QJsonObject{{"jsonrpc", "2.0"}, {"id", 1}, {"method", "tools/call"},
            {"params", QJsonObject{{"name", tool}, {"arguments", args}}}}).toJson(QJsonDocument::Compact);
        QTcpSocket s;
        s.connectToHost(QHostAddress(QHostAddress::LocalHost), quint16(qgetenv("QTMUX_MCP_PORT").toUInt()));
        s.write("POST /mcp HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: "
                + QByteArray::number(body.size()) + "\r\n\r\n" + body);
        QByteArray in;
        (void)QTest::qWaitFor([&] { in += s.readAll(); return in.contains("\r\n\r\n") && in.contains("\"id\":1"); }, 5000);
        return QString::fromUtf8(in);
    }
    void anAgentOverMcpNeverTakesTheKeyboard_data()
    {
        QTest::addColumn<QString>("id");
        for (const char *d : {"", "vaultChangePwDialog", "quitConfirmDialog", "windowMenu", "cmdPopup"})
            QTest::newRow(*d ? d : "ohne-Dialog") << QString::fromLatin1(d);
    }
    void anAgentOverMcpNeverTakesTheKeyboard()
    {
        NEEDS_ACTIVE_WINDOW();
        QFETCH(QString, id);
        QObject *server = byId(QStringLiteral("mcp"));
        QVERIFY(server);
        if (!server->property("listening").toBool()) QVERIFY(QMetaObject::invokeMethod(server, "start"));
        QTRY_VERIFY(server->property("listening").toBool());
        showWindow(0);
        for (int i = 0; i < 5; ++i) QCoreApplication::processEvents();
        releaseDrafts();
        const int n = m_windows->count();
        QObject *dlg = id.isEmpty() ? nullptr : byId(id);
        const auto shut = qScopeGuard([&] {
            if (dlg) QMetaObject::invokeMethod(dlg, "close");
            byId(QStringLiteral("cmdInput"))->setProperty("text", QString());
            dropClosedTiles();
        });
        if (id == QLatin1String("cmdPopup")) QVERIFY(QMetaObject::invokeMethod(byId(QStringLiteral("cmdInput")), "forceActiveFocus"));
        else if (dlg) QVERIFY(QMetaObject::invokeMethod(dlg, "open"));
        if (dlg) QTRY_VERIFY(dlg->property("opened").toBool());

        const QString made = mcp(QStringLiteral("create_session"), {{"focus", true}});
        QTRY_VERIFY2(m_windows->count() == n + 1, qPrintable(made));
        QTRY_COMPARE(m_windows->activeRow(), n);
        for (int i = 0; i < 5; ++i) QCoreApplication::processEvents();
        if (!dlg) QTRY_VERIFY(terminalHasFocus());   // Positivkontrolle: Der Auslöser nimmt den Fokus wirklich
        else QVERIFY2(!terminalHasFocus(), "create_session nahm dem Dialog die Tastatur");
        const int sid = sessionOfWindow(n)->id();
        const QString gone = mcp(QStringLiteral("close_session"), {{"id", sid}});
        QTRY_VERIFY2(m_windows->count() == n, qPrintable(gone));
        for (int i = 0; i < 5; ++i) QCoreApplication::processEvents();
        if (!dlg) return;
        QVERIFY2(!terminalHasFocus(), "close_session nahm dem Dialog die Tastatur");
        QTest::keyClick(m_win, Qt::Key_X);
        QVERIFY(!anyOwnerTyping());
    }

    // Einstellungen: Wer die Seite wechselt, während er tippt, verliert nichts, gleich auf welchem
    // Weg. Und die Seite „Rollensatz“ hängt am RoleSetup des Hauptfensters.
    void leavingASettingsPageKeepsTheTypedText()
    {
        QObject *prefs = byId(QStringLiteral("prefs"));
        auto *setup = qobject_cast<qtmux::RoleSetup *>(byId(QStringLiteral("roleSetup")));
        auto *pw = qobject_cast<QQuickWindow *>(prefs);
        QVERIFY(pw && setup);
        const auto shut = qScopeGuard([&] { setup->resetRoleSetTemplate(); QMetaObject::invokeMethod(prefs, "close"); });
        for (int way = 0; way < 3; ++way) {
            QVERIFY(QMetaObject::invokeMethod(prefs, "open", Q_ARG(QVariant, QStringLiteral("rollensatz")), Q_ARG(QVariant, QString())));
            QTRY_VERIFY(pw->isVisible());
            pw->requestActivate();
            if (!QTest::qWaitFor([&] { return pw->isActive(); }, 3000)) QSKIP("Das Einstellungsfenster wird hier nicht aktiv; ohne Fokus gibt es nichts zu übernehmen.");
            QQuickItem *field = nullptr;
            QTRY_VERIFY((field = itemNamed(pw->contentItem(), QStringLiteral("slotModel"))));
            const QString text = QStringLiteral("modell-weg-%1").arg(way);
            field->forceActiveFocus();
            QTRY_VERIFY(field->hasActiveFocus());
            field->setProperty("text", text);
            if (way == 0) QMetaObject::invokeMethod(prefs, "selectCategory", Q_ARG(QVariant, QStringLiteral("agenten")));
            else if (way == 1) QMetaObject::invokeMethod(prefs, "selectDelta", Q_ARG(QVariant, 1));
            else QMetaObject::invokeMethod(prefs, "open", Q_ARG(QVariant, QStringLiteral("vault")), Q_ARG(QVariant, QString()));
            QTRY_VERIFY(!itemNamed(pw->contentItem(), QStringLiteral("slotModel")));
            QVERIFY2(setup->roleSetTemplate().contains(text), qPrintable(QStringLiteral("Weg %1: %2").arg(way).arg(setup->roleSetTemplate())));
        }
    }

    // Die Wege zu „Projekteinstellungen“ und zum Rollensatz einer Familie: Kopf-Menü der Leiste,
    // Übersicht, Palette. Jeder öffnet den Dialog für den richtigen Knoten.
    void settingsAndFamilySetOpenFromEverywhere()
    {
        qtmux::hierarchy::Family f{QStringLiteral("wege-f"), QStringLiteral("Wege-Familie")};
        QVERIFY(m_store->upsertFamily(f));
        qtmux::hierarchy::Project p;
        p.id = QStringLiteral("wege-p");
        p.name = p.shortName = QStringLiteral("WP");
        p.familyId = f.id;
        QVERIFY(m_store->upsertProject(p));
        QObject *settings = byId(QStringLiteral("projectSettingsDialog")), *set = byId(QStringLiteral("roleSetDialog")), *menu = byId(QStringLiteral("nodeMenu"));
        QVERIFY(settings && set && menu);
        const auto shut = qScopeGuard([&] {
            for (QObject *d : {settings, set}) QMetaObject::invokeMethod(d, "close");
            closeOverview();
            m_store->removeProject(p.id);
            m_store->removeFamily(f.id);
        });
        const auto opened = [&](QObject *d, const char *prop, const QString &id) {
            const bool ok = QTest::qWaitFor([&] { return d->property("opened").toBool(); }) && d->property(prop).toString() == id;
            QMetaObject::invokeMethod(d, "close");
            return QTest::qWaitFor([&] { return !d->property("visible").toBool(); }) && ok;
        };
        // Über die Einträge des echten Menüs, nicht über seine Signale.
        const auto trigger = [&](const QString &kind, const QString &id, const QString &text) {
            menu->setProperty("kind", kind);
            menu->setProperty("nodeId", id);
            menu->setProperty("dir", QString());
            // Offen, denn in einem geschlossenen Menü gilt jeder Eintrag als unsichtbar.
            if (!QMetaObject::invokeMethod(menu, "open") || !QTest::qWaitFor([&] { return menu->property("opened").toBool(); })) return false;
            QQuickItem *hit = nullptr;
            for (int i = 0; i < menu->property("count").toInt(); ++i) {
                QQuickItem *it = nullptr;
                QMetaObject::invokeMethod(menu, "itemAt", Q_RETURN_ARG(QQuickItem *, it), Q_ARG(int, i));
                if (it && it->property("text").toString() == text && it->isEnabled() && it->isVisible()) hit = it;
            }
            QMetaObject::invokeMethod(menu, "close");
            return QTest::qWaitFor([&] { return !menu->property("visible").toBool(); }) && hit && QMetaObject::invokeMethod(hit, "triggered");
        };
        QVERIFY(trigger(QStringLiteral("project"), p.id, QStringLiteral("Projekteinstellungen …")));
        QVERIFY(opened(settings, "projectId", p.id));
        QVERIFY(trigger(QStringLiteral("family"), f.id, QStringLiteral("Rollensatz anlegen …")));
        QVERIFY(opened(set, "familyId", f.id));
        QVERIFY2(!trigger(QStringLiteral("family"), f.id, QStringLiteral("Projekteinstellungen …")), "Eine Familie hat keine Projekteinstellungen");

        openOverview();
        QQuickItem *button = nullptr;
        QTRY_VERIFY((button = itemNamed(overviewItem(), QStringLiteral("projectSettings-wege-p"))) && button->isVisible());
        QVERIFY(QMetaObject::invokeMethod(button, "clicked"));
        QVERIFY(opened(settings, "projectId", p.id));
        QTRY_VERIFY((button = itemNamed(overviewItem(), QStringLiteral("familySet-wege-f"))) && button->isVisible());
        QVERIFY(QMetaObject::invokeMethod(button, "clicked"));
        QVERIFY(opened(set, "familyId", f.id));
        QVERIFY(overviewOpen());
        closeOverview();

        QVariant commands;
        QVERIFY(QMetaObject::invokeMethod(m_win, "roleCommands", Q_RETURN_ARG(QVariant, commands)));
        int found = 0;
        const QJSValue list = commands.value<QJSValue>();
        for (int i = 0; i < list.property(QStringLiteral("length")).toInt(); ++i) {
            const QJSValue c = list.property(i);
            const QString title = c.property(QStringLiteral("title")).toString();
            if (!title.contains(QStringLiteral("WP")) && !title.contains(f.name)) continue;
            if (title.startsWith(QStringLiteral("Projekteinstellungen: WP"))) {
                c.property(QStringLiteral("run")).call();
                QVERIFY(opened(settings, "projectId", p.id));
                ++found;
            } else if (title.startsWith(QStringLiteral("Rollensatz für die Familie"))) {
                c.property(QStringLiteral("run")).call();
                QVERIFY(opened(set, "familyId", f.id));
                ++found;
            }
        }
        QCOMPARE(found, 2);
    }

    // Ein neues Fenster (Agent per MCP) baut die Panes neu und fokussiert sie auf eigenem Weg.
    void paletteKeepsTheKeyboardWhenAWindowAppears()
    {
        NEEDS_ACTIVE_WINDOW();
        showWindow(0);
        for (int i = 0; i < 5; ++i) QCoreApplication::processEvents();
        QObject *input = byId(QStringLiteral("cmdInput")), *palette = byId(QStringLiteral("cmdPopup"));
        QVERIFY(input && palette);
        const int n = m_windows->count();
        const auto shut = qScopeGuard([&] {
            input->setProperty("text", QString());
            QMetaObject::invokeMethod(palette, "close");
            if (m_windows->count() > n) call("closeCurrent");
            dropClosedTiles();
        });
        QVERIFY(QMetaObject::invokeMethod(input, "forceActiveFocus"));
        QTRY_VERIFY(palette->property("opened").toBool());
        QTest::keyClick(m_win, Qt::Key_X);
        qtmux::Session *s = addWindow();
        QVERIFY(s);
        for (int i = 0; i < 5; ++i) QCoreApplication::processEvents();
        QTest::keyClick(m_win, Qt::Key_Y);
        QVERIFY2(!terminalHasFocus(), "Das neue Fenster nahm der Palette die Tastatur");
        QCOMPARE(input->property("text").toString(), QStringLiteral("xy"));
        QVERIFY(!anyOwnerTyping());
        // Esc schließt sie, die Tastatur geht ins neue Fenster.
        QTest::keyClick(m_win, Qt::Key_Escape);
        QTRY_VERIFY(!palette->property("visible").toBool());
        QTRY_VERIFY(terminalHasFocus());
    }

    // Nach dem Befehl ist die Liste zu und die Tastatur im Terminal, auch wenn vorher etwas im Feld stand.
    void theKeyboardReturnsAfterThePalette_data()
    {
        QTest::addColumn<QString>("typed");
        QTest::addColumn<int>("key");   // 0: Klick auf den Eintrag
        QTest::newRow("tippen, Enter") << QStringLiteral("ligaturen") << int(Qt::Key_Return);
        QTest::newRow("tippen, Klick") << QStringLiteral("ligaturen") << 0;
        QTest::newRow("leeres Feld, Enter") << QString() << int(Qt::Key_Return);
        QTest::newRow("tippen, Esc") << QStringLiteral("ligaturen") << int(Qt::Key_Escape);
        QTest::newRow("leeres Feld, Esc") << QString() << int(Qt::Key_Escape);
    }
    void theKeyboardReturnsAfterThePalette()
    {
        NEEDS_ACTIVE_WINDOW();
        QFETCH(QString, typed);
        QFETCH(int, key);
        showWindow(0);
        QTRY_VERIFY(terminalHasFocus());
        auto *input = qobject_cast<QQuickItem *>(byId(QStringLiteral("cmdInput")));
        QObject *palette = byId(QStringLiteral("cmdPopup"));
        const QVariant ligatures = prop("terminalLigatures");
        const auto tidy = qScopeGuard([&] {
            m_win->setProperty("terminalLigatures", ligatures);
            input->setProperty("text", QString());
            QMetaObject::invokeMethod(palette, "close");
        });
        QTest::mouseClick(m_win, Qt::LeftButton, {}, sceneCenter(input));
        QTRY_VERIFY(palette->property("opened").toBool());
        typeText(m_win, typed);
        QCOMPARE(input->property("text").toString(), typed);
        // Immer derselbe harmlose Eintrag, auch in der ungefilterten Liste.
        const QVariantList shown = palette->property("filtered").value<QJSValue>().toVariant().toList();
        const QString title = QStringLiteral("Ligaturen umschalten");
        int at = 0;
        while (at < shown.size() && shown.at(at).toMap().value(QStringLiteral("title")).toString() != title) ++at;
        QVERIFY(at < shown.size());
        for (int i = 0; i < at; ++i) QTest::keyClick(m_win, Qt::Key_Down);
        if (key) {
            QTest::keyClick(m_win, Qt::Key(key));
        } else {
            QList<QQuickItem *> all;
            allItems(palette->property("contentItem").value<QQuickItem *>(), all);
            QQuickItem *hit = nullptr;
            for (QQuickItem *i : std::as_const(all)) if (i->isVisible() && i->property("text").toString() == title) hit = i;
            QVERIFY(hit && sceneStill(m_win));
            QTest::mouseClick(m_win, Qt::LeftButton, {}, sceneCenter(hit));
        }
        QTRY_VERIFY(terminalHasFocus());
        QVERIFY(!palette->property("visible").toBool());
        const bool ran = key != Qt::Key_Escape;
        QTRY_COMPARE(prop("terminalLigatures") != ligatures, ran);
        const QString left = ran ? QString() : typed;   // Esc lässt den Text stehen
        QCOMPARE(input->property("text").toString(), left);
        // Das nächste Zeichen kommt im Terminal an.
        const auto count = [this] { return screens().count(QLatin1Char('q')); };
        const auto before = count();
        QTest::keyClick(m_win, Qt::Key_Q);
        QTRY_COMPARE(count(), before + 1);
        QCOMPARE(input->property("text").toString(), left);
        QVERIFY(!palette->property("visible").toBool());
        QTest::keyClick(m_win, Qt::Key_Backspace);
    }

    // Menüleiste, Session ▸ Gruppe: Gruppen, die nach dem Start entstehen, stehen vor „Neue Gruppe …“.
    // „Session ▸ Gruppe“: Das Häkchen folgt der Gruppe auch, nachdem es schon einmal angeklickt wurde, und
    // „Aus Gruppe entfernen“ ist nur frei, wenn es etwas zu entfernen gibt.
    void groupTickInTheMenuBarFollows()
    {
        auto *menu = m_win->findChild<QObject *>(QStringLiteral("barGroupMenu"));
        QVERIFY(menu);
        QVERIFY(m_windows->rowCount() >= 2);
        const auto entry = [&](const QString &text) {
            QQuickItem *found = nullptr;
            for (int i = 0; i < menu->property("count").toInt(); ++i) {
                QQuickItem *it = nullptr;
                QMetaObject::invokeMethod(menu, "itemAt", Q_RETURN_ARG(QQuickItem *, it), Q_ARG(int, i));
                if (it && it->property("text").toString() == text) found = it;
            }
            return found;
        };
        const auto ticked = [&](const char *g) { QQuickItem *it = entry(QString::fromLatin1(g)); return it && it->property("checked").toBool(); };
        const auto removable = [&] { QQuickItem *it = entry(QStringLiteral("Aus Gruppe entfernen")); return it && it->property("enabled").toBool(); };
        const auto choose = [&](const char *g) { QQuickItem *it = entry(QString::fromLatin1(g)); return it && QMetaObject::invokeMethod(it, "click"); };
        const int row = m_windows->property("activeRow").toInt(), other = row == 0 ? 1 : 0;
        // Mehrfach: Beim Setzen ordnen sich die Zeilen um.
        const auto tidy = qScopeGuard([&] {
            for (int n = 0; n < m_windows->rowCount() && !m_windows->groups().isEmpty(); ++n)
                for (int i = 0; i < m_windows->rowCount(); ++i) m_windows->setWindowGroup(i, {});
        });
        // Beide Gruppen bleiben bestehen, weil je ein weiteres Fenster darin sitzt oder sitzen bleibt.
        m_windows->setWindowGroup(other, QStringLiteral("Eins"));
        QTRY_VERIFY(entry(QStringLiteral("Eins")));
        QVERIFY(!ticked("Eins") && !removable());
        for (int round = 0; round < 3; ++round) {
            QVERIFY(choose("Eins"));
            QTRY_VERIFY(ticked("Eins"));
            QVERIFY(removable());
            QVERIFY(choose("Eins"));   // noch einmal: wieder heraus
            QTRY_VERIFY(!ticked("Eins"));
            QVERIFY(!removable());
        }
        // Von anderer Stelle geändert, nachdem der Eintrag schon angeklickt war.
        const int now = m_windows->property("activeRow").toInt();
        m_windows->setWindowGroup(now, QStringLiteral("Eins"));
        QTRY_VERIFY(ticked("Eins") && removable());
        m_windows->setWindowGroup(m_windows->property("activeRow").toInt(), QStringLiteral("Zwei"));
        QTRY_VERIFY(ticked("Zwei") && !ticked("Eins"));
    }
    void groupsComeFirstInTheMenuBar()
    {
        auto *menu = m_win->findChild<QObject *>(QStringLiteral("barGroupMenu"));
        QVERIFY(menu);
        const auto texts = [&] {
            QStringList out;
            for (int i = 0; i < menu->property("count").toInt(); ++i) {
                QQuickItem *it = nullptr;
                QMetaObject::invokeMethod(menu, "itemAt", Q_RETURN_ARG(QQuickItem *, it), Q_ARG(int, i));
                out << (it ? it->property("text").toString() : QStringLiteral("?"));
            }
            return out;
        };
        // Vorn steht, unsichtbar und leer, die Zeile für den Grund bei einem Fenster im Projekt.
        const QStringList reason{QString()};
        const QStringList plain{QStringLiteral("Neue Gruppe …"), QStringLiteral("Aus Gruppe entfernen")};
        QVERIFY(m_windows->groups().isEmpty());
        QCOMPARE(texts(), reason + plain);
        const auto tidy = qScopeGuard([&] { m_windows->setWindowGroup(0, {}); m_windows->setWindowGroup(1, {}); });
        m_windows->setWindowGroup(0, QStringLiteral("Eins"));
        QTRY_COMPARE(texts(), reason + QStringList{QStringLiteral("Eins")} + plain);
        m_windows->setWindowGroup(1, QStringLiteral("Zwei"));
        QTRY_COMPARE(texts(), reason + m_windows->groups() + plain);
        QCOMPARE(texts().size(), 5);
        m_windows->setWindowGroup(0, {});
        QTRY_COMPARE(texts(), reason + QStringList{QStringLiteral("Zwei")} + plain);
    }

    // Das Fenstermenü wirkt auf das Fenster, für das es geöffnet wurde, auch wenn davor inzwischen eines
    // entstand oder endete. Gibt es das gemeinte nicht mehr, geschieht nichts.
    void windowMenuKeepsItsWindow_data()
    {
        QTest::addColumn<QString>("change");
        QTest::addColumn<QString>("entry");
        for (const char *c : {"davor-neu", "davor-weg", "selbst-weg"})
            for (const char *e : {"schliessen", "gruppe", "neue-gruppe", "verschieben"})
                QTest::addRow("%s-%s", c, e) << QString::fromLatin1(c) << QString::fromLatin1(e);
    }
    void windowMenuKeepsItsWindow()
    {
        using namespace qtmux::hierarchy;
        QFETCH(QString, change);
        QFETCH(QString, entry);
        const int before = m_windows->count();
        Project p;
        p.id = QStringLiteral("wm");
        p.name = QStringLiteral("Menueprobe");
        QVERIFY(m_store->upsertProject(p));
        QObject *role = nullptr, *naming = byId(QStringLiteral("groupNameDialog"));
        for (QObject *o : m_win->findChildren<QObject *>())
            if (o->inherits("QQuickPopup") && o->property("sessionUid").isValid() && o->property("windowNote").isValid()) role = o;
        QVERIFY(role && naming);
        QList<qtmux::Session *> s;
        for (int i = 0; i < 3; ++i) { s << addWindow(); QVERIFY(s.last()); }
        const QList<int> ids = windowIds();
        const int first = ids[before], meant = ids[before + 1], after = ids[before + 2];
        const QString meantUid = s[1]->uid();
        const auto closeId = [&](int id) {
            const int row = m_windows->rowForId(id);
            if (row >= 0) QMetaObject::invokeMethod(m_win, "closeWindowRow", Q_ARG(QVariant, row));
        };
        const auto tidy = qScopeGuard([&] {
            QMetaObject::invokeMethod(role, "close");
            QMetaObject::invokeMethod(naming, "close");
            QMetaObject::invokeMethod(windowMenu(), "close");
            (void)QTest::qWaitFor([&] { return !windowMenu()->property("visible").toBool() && !role->property("visible").toBool() && !naming->property("visible").toBool(); });
            while (m_windows->count() > before) closeId(m_windows->windows().last()->id());
            m_store->removeProject(QStringLiteral("wm"));
            dropClosedTiles();
        });
        QTRY_VERIFY(tileOf(meant));
        QVERIFY(sceneStill(m_win));
        QObject *menu = windowMenu();
        QVERIFY(menu);
        QTest::mouseClick(m_win, Qt::RightButton, {}, sceneCenter(tileOf(meant)));
        QTRY_VERIFY(menu->property("opened").toBool());
        QCOMPARE(menu->property("windowId").toInt(), meant);

        if (change == QLatin1String("davor-neu")) {
            QVERIFY(addWindow());
            m_windows->moveWindow(m_windows->count() - 1, before);
            QCOMPARE(m_windows->rowForId(meant), before + 2);
        } else {
            closeId(change == QLatin1String("davor-weg") ? first : meant);
        }
        const bool gone = change == QLatin1String("selbst-weg");
        const QList<int> now = windowIds();
        const auto groups = [&] { QStringList g; for (auto *w : m_windows->windows()) g << w->group(); return g; };
        const QStringList plain = groups();
        const auto choose = [&](QObject *in, const QString &text) {
            for (int i = 0; i < in->property("count").toInt(); ++i) {
                QQuickItem *it = nullptr;
                QMetaObject::invokeMethod(in, "itemAt", Q_RETURN_ARG(QQuickItem *, it), Q_ARG(int, i));
                if (it && it->property("text").toString() == text) return QMetaObject::invokeMethod(it, "triggered");
            }
            return false;
        };
        const auto groupOf = [&](int id) { auto *w = m_windows->windowById(id); return w ? w->group() : QStringLiteral("fort"); };
        if (entry == QLatin1String("schliessen")) {
            QVERIFY(choose(menu, QStringLiteral("Fenster schließen")));
            QList<int> want = now;
            want.removeAll(meant);
            QCOMPARE(windowIds(), want);
        } else if (entry == QLatin1String("gruppe")) {
            QVERIFY(QMetaObject::invokeMethod(menu, "groupRequested", Q_ARG(int, menu->property("windowId").toInt()), Q_ARG(QString, QStringLiteral("Gemeint"))));
            QCOMPARE(groupOf(meant), gone ? QStringLiteral("fort") : QStringLiteral("Gemeint"));
            QCOMPARE(groups().count(QStringLiteral("Gemeint")), gone ? 0 : 1);
        } else if (entry == QLatin1String("neue-gruppe")) {
            QVERIFY(choose(menu, QStringLiteral("Neue Gruppe …")));
            if (gone) { QTest::qWait(50); QVERIFY(!naming->property("visible").toBool()); return; }
            QTRY_VERIFY(naming->property("opened").toBool());
            // Auch solange der Dialog offen steht, darf sich die Liste ändern.
            m_windows->moveWindow(m_windows->rowForId(after), before);
            byId(QStringLiteral("groupNameField"))->setProperty("text", QStringLiteral("Getauft"));
            QVERIFY(QMetaObject::invokeMethod(naming, "accept"));
            QCOMPARE(groupOf(meant), QStringLiteral("Getauft"));
            QCOMPARE(groups().count(QStringLiteral("Getauft")), 1);
        } else {
            QVERIFY(choose(menu->findChild<QObject *>(QStringLiteral("moveMenu")), QStringLiteral("Menueprobe")));
            if (gone) { QTest::qWait(50); QVERIFY(!role->property("visible").toBool()); return; }
            QTRY_VERIFY(role->property("opened").toBool());
            QCOMPARE(role->property("sessionUid").toString(), meantUid);
        }
        if (gone) QCOMPARE(groups(), plain);
    }

    // QTMUX-222: „#<Nummer>“ führt zur Sitzung, auch aus der Übersicht und zu einem verdeckten Pane; der Rückweg geht hin
    // und her, gleich wodurch gewechselt wurde, und nie zu einer geschlossenen.
    void sessionNumberLeadsThereAndBack()
    {
        const int before = m_windows->count();
        const auto tidy = qScopeGuard([&] {
            m_win->setProperty("overviewVisible", false);
            while (m_windows->count() > before) QMetaObject::invokeMethod(m_win, "closeWindowRow", Q_ARG(QVariant, m_windows->count() - 1));
            dropClosedTiles();
        });
        const auto shown = [&] { QCoreApplication::processEvents(); return byId(QStringLiteral("statusBar"))->property("activeSid").toInt(); };
        const auto back = [&] { QMetaObject::invokeMethod(byId(QStringLiteral("actLastSession")), "trigger"); };
        qtmux::Session *a = addWindow(), *b = a ? addWindow() : nullptr, *c = b ? addWindow() : nullptr;
        QVERIFY(a && b && c);
        QTRY_COMPARE(shown(), c->id());
        const auto ids = m_win->property("openSessionIds").toList();
        const int first = a->id();          // `a` wird unten geschlossen
        QVERIFY(ids.contains(a->id()) && ids.contains(b->id()) && ids.contains(c->id()));
        m_win->setProperty("overviewVisible", true);
        QVERIFY(QMetaObject::invokeMethod(m_win, "followSessionLink", Q_ARG(QVariant, a->id())));
        QTRY_COMPARE(shown(), a->id());
        QVERIFY(!m_win->property("overviewVisible").toBool());
        back();
        QTRY_COMPARE(shown(), c->id());
        back();
        QTRY_COMPARE(shown(), a->id());
        QMetaObject::invokeMethod(m_win, "loadWindowRow", Q_ARG(QVariant, before + 1));       // wie ein Klick in der Leiste
        QTRY_COMPARE(shown(), b->id());
        QCOMPARE(m_win->property("lastShownSid").toInt(), a->id());
        QMetaObject::invokeMethod(m_win, "closeWindowRow", Q_ARG(QVariant, before));          // die vorige ist zu
        QTRY_VERIFY(!m_win->property("openSessionIds").toList().contains(first));
        QTRY_COMPARE(shown(), b->id());
        back();
        QTRY_COMPARE(shown(), c->id());

        // Die Pille: Name als einfacher, gekürzter Text ohne Richtungszeichen.
        b->setTitle(QStringLiteral("x%1\u202Ey\nz") + QString(80, QLatin1Char('w')));
        const auto pill = [&](int sid) {
            QVariant v;
            QMetaObject::invokeMethod(m_win, "sessionLinkText", Q_RETURN_ARG(QVariant, v), Q_ARG(QVariant, sid));
            return v.toString();
        };
        const QString text = pill(b->id());
        QVERIFY2(text.contains(QStringLiteral("#%1 ").arg(b->id())) && text.contains(QStringLiteral("x%1y z")), qPrintable(text));
        QVERIFY(text.contains(QStringLiteral("…“")) && !text.contains(QChar(0x202E)) && !text.contains(QLatin1Char('\n')));
        QVERIFY2(text.contains(QStringLiteral("Nummer gilt seit ")), qPrintable(text));
        QCOMPARE(pill(99999), QStringLiteral("Die Sitzung #99999 ist nicht mehr offen"));
    }

    // QTMUX-209: Aus dem Kontextmenü geht der Rollensatz von der angeklickten Kachel aus, sonst vom aktiven Fenster.
    void theRoleSetStartsFromTheClickedTile()
    {
        const int before = m_windows->count();
        QObject *dlg = byId(QStringLiteral("roleSetDialog"));
        QVERIFY(dlg);
        const auto shut = [&](QObject *o) {
            QMetaObject::invokeMethod(o, "close");
            return QTest::qWaitFor([o] { return !o->property("visible").toBool(); });
        };
        const auto tidy = qScopeGuard([&] {
            shut(dlg);
            shut(windowMenu());
            while (m_windows->count() > before) QMetaObject::invokeMethod(m_win, "closeWindowRow", Q_ARG(QVariant, m_windows->count() - 1));
            dropClosedTiles();
        });
        qtmux::Session *clicked = addWindow(), *active = clicked ? addWindow() : nullptr;
        QVERIFY(clicked && active);
        const int tile = windowIds()[before];
        QTRY_VERIFY(tileOf(tile));
        QVERIFY(sceneStill(m_win));
        QObject *menu = windowMenu();
        QTest::mouseClick(m_win, Qt::RightButton, {}, sceneCenter(tileOf(tile)));
        QTRY_VERIFY(menu->property("opened").toBool());
        QCOMPARE(m_windows->activeRow(), before + 1);           // der Klick wechselt das Fenster nicht
        bool chosen = false;
        for (int i = 0; i < menu->property("count").toInt() && !chosen; ++i) {
            QQuickItem *it = nullptr;
            QMetaObject::invokeMethod(menu, "itemAt", Q_RETURN_ARG(QQuickItem *, it), Q_ARG(int, i));
            chosen = it && it->property("text").toString() == QStringLiteral("Rollensatz anlegen …") && QMetaObject::invokeMethod(it, "triggered");
        }
        QVERIFY(chosen);
        QTRY_VERIFY(dlg->property("opened").toBool());
        QCOMPARE(dlg->property("originUid").toString(), clicked->uid());
        QVERIFY(shut(dlg) && shut(menu));
        QVERIFY(QMetaObject::invokeMethod(m_win, "openRoleSetDialog", Q_ARG(QVariant, QVariant()), Q_ARG(QVariant, QVariant())));
        QTRY_VERIFY(dlg->property("opened").toBool());
        QCOMPARE(dlg->property("originUid").toString(), active->uid());
    }

    // Die Zähler, an denen Bindungen hängen, laufen um, statt am Ende von `int` negativ zu werden: Danach
    // lieferte jede Bindung `zaehler >= 0 ? … : …` nur noch ihren Ersatzwert.
    void revisionCountersWrapAround()
    {
        const QVariant before = m_win->property("sessionsRevision");
        QVERIFY(before.isValid());
        const auto restore = qScopeGuard([&] { m_win->setProperty("sessionsRevision", before); });
        m_win->setProperty("sessionsRevision", 1000000);
        const QModelIndex first = m_sessions->index(0, 0);
        QVERIFY(first.isValid());
        emit m_sessions->dataChanged(first, first);
        const int now = m_win->property("sessionsRevision").toInt();
        QVERIFY2(now >= 0 && now < 1000, qPrintable(QString::number(now)));
    }

    // „Verschieben nach“ gilt der Sitzung, für die das Menü die Ziele berechnet hat: Spricht das Fenster beim
    // Klick für eine andere (hier bekam die zweite Pane eine Rolle), bleibt es bei der ersten. Ist sie nicht
    // mehr da, geschieht nichts.
    void moveMenuKeepsItsSession_data()
    {
        QTest::addColumn<bool>("gone");
        QTest::newRow("andere-spricht") << false;
        QTest::newRow("fort") << true;
    }
    void moveMenuKeepsItsSession()
    {
        using namespace qtmux::hierarchy;
        QFETCH(bool, gone);
        const int before = m_windows->count();
        for (const char *id : {"mk", "mz"}) {
            Project p;
            p.id = QString::fromLatin1(id);
            p.name = QStringLiteral("Ziel ") + p.id;
            QVERIFY(m_store->upsertProject(p));
        }
        QObject *role = nullptr;
        for (QObject *o : m_win->findChildren<QObject *>())
            if (o->inherits("QQuickPopup") && o->property("sessionUid").isValid() && o->property("windowNote").isValid()) role = o;
        QVERIFY(role);
        qtmux::Session *a = addWindow();
        QVERIFY(a);
        const QString uidA = a->uid();
        const int sidA = a->id(), win = windowIds().last();
        QString uidB;
        const auto tidy = qScopeGuard([&] {
            QMetaObject::invokeMethod(role, "close");
            QMetaObject::invokeMethod(windowMenu(), "close");
            (void)QTest::qWaitFor([&] { return !windowMenu()->property("visible").toBool() && !role->property("visible").toBool(); });
            while (m_windows->count() > before)
                QMetaObject::invokeMethod(m_win, "closeWindowRow", Q_ARG(QVariant, m_windows->rowForId(m_windows->windows().last()->id())));
            m_store->clearMembership(uidB);
            for (const char *id : {"mk", "mz"}) m_store->removeProject(QString::fromLatin1(id));
            dropClosedTiles();
        });
        showWindow(m_windows->rowForId(win));
        QVERIFY(QMetaObject::invokeMethod(m_win, "splitPane", Q_ARG(QVariant, int(Qt::Horizontal)), Q_ARG(QVariant, true)));
        QTRY_COMPARE(m_windows->windowById(win)->sessionIds().size(), 2);
        int sidB = -1;
        for (int id : m_windows->windowById(win)->sessionIds()) if (id != sidA) sidB = id;
        uidB = m_sessions->sessionById(sidB)->uid();
        QObject *menu = windowMenu();
        QTRY_VERIFY(tileOf(win));
        QVERIFY(sceneStill(m_win));
        // Das Fenster spricht für die Pane mit Rolle, sonst für die aktive: erst A, dann B.
        QVERIFY(m_store->setMembership({uidA, {NodeKind::Project, "mz"}, Role::Worker, {}}));
        QTRY_VERIFY(tileOf(win));
        QVERIFY(sceneStill(m_win));
        QTest::mouseClick(m_win, Qt::RightButton, {}, sceneCenter(tileOf(win)));
        QTRY_VERIFY(menu->property("opened").toBool());
        QCOMPARE(menu->property("roleSid").toInt(), sidA);
        QVERIFY(m_store->clearMembership(uidA));
        QVERIFY(m_store->setMembership({uidB, {NodeKind::Project, "mz"}, Role::Worker, {}}));
        const auto speaks = [&] {
            QVariant v;
            QMetaObject::invokeMethod(m_win, "memberSidOf", Q_RETURN_ARG(QVariant, v), Q_ARG(QVariant, m_windows->rowForId(win)));
            return v.toInt();
        };
        QTRY_COMPARE(speaks(), sidB);   // Positivkontrolle
        if (gone) {
            for (int r = 0; r < m_sessions->count(); ++r)
                if (static_cast<qtmux::Session *>(m_sessions->sessionAt(r))->id() == sidA) { m_sessions->closeSession(r); break; }
            QTRY_VERIFY(!m_windows->windowById(win) || !m_windows->windowById(win)->sessionIds().contains(sidA));
        }
        QObject *targets = menu->findChild<QObject *>(QStringLiteral("moveMenu"));
        QVERIFY(targets);
        bool chosen = false;
        for (int i = 0; i < targets->property("count").toInt() && !chosen; ++i) {
            QQuickItem *it = nullptr;
            QMetaObject::invokeMethod(targets, "itemAt", Q_RETURN_ARG(QQuickItem *, it), Q_ARG(int, i));
            if (it && it->property("text").toString() == QLatin1String("Ziel mk")) chosen = QMetaObject::invokeMethod(it, "triggered");
        }
        QVERIFY(chosen);
        if (gone) { QTest::qWait(50); QVERIFY(!role->property("visible").toBool()); return; }
        QTRY_VERIFY(role->property("opened").toBool());
        QCOMPARE(role->property("sessionUid").toString(), uidA);
    }

    // Familie ohne Umweg über die Übersicht (QTMUX-168): Menüleiste, Befehlspalette und die Kontextmenüs;
    // ein Projekt wechselt sofort, solange kein offener Auftrag betroffen ist, sonst fragt der Dialog vorher.
    void familyWaysInTheProgram()
    {
        using namespace qtmux::hierarchy;
        showWindow(0);
        QObject *dlg = byId(QStringLiteral("familyDialog")), *del = byId(QStringLiteral("projectDeleteDialog")), *menu = byId(QStringLiteral("nodeMenu"));
        QVERIFY(dlg && del && menu);
        const auto h = [&]() -> const Hierarchy & { return m_store->hierarchy(); };
        const int families = int(h().families().size());
        for (const char *id : {"fa", "fb"}) QVERIFY(m_store->upsertProject({.id = QString::fromLatin1(id), .name = QString::fromLatin1(id).toUpper()}));
        const QString lead = sessionOfWindow(0)->uid();
        QStringList made;
        const auto tidy = qScopeGuard([&] {
            for (QObject *d : {dlg, del, menu}) QMetaObject::invokeMethod(d, "close");
            m_store->clearMembership(lead);
            for (const char *id : {"fa", "fb"}) m_store->removeProject(QString::fromLatin1(id));
            for (const QString &f : made) m_store->removeFamily(f);
        });
        const auto open = [](QObject *d) { return QTest::qWaitFor([d] { return d->property("opened").toBool(); }); };
        const auto close = [](QObject *d) { QMetaObject::invokeMethod(d, "close"); return QTest::qWaitFor([d] { return !d->property("visible").toBool(); }); };

        QQuickItem *bar = nullptr;
        for (QObject *o : m_win->findChildren<QObject *>()) if (o->objectName() == QLatin1String("barCreateFamily")) bar = qobject_cast<QQuickItem *>(o);
        QVERIFY(bar && bar->property("text").toString() == QStringLiteral("Familie anlegen …"));
        QVERIFY(QMetaObject::invokeMethod(bar, "triggered") && open(dlg));
        QCOMPARE(dlg->property("mode").toString(), QStringLiteral("create"));
        QVERIFY(dlg->property("picked").toList().isEmpty() && close(dlg));

        QObject *input = byId(QStringLiteral("cmdInput")), *palette = byId(QStringLiteral("cmdPopup"));
        if (keysArrive()) {   // im inaktiven Fenster klappt die Palette nicht auf
            QVERIFY(QMetaObject::invokeMethod(input, "forceActiveFocus"));
            QTRY_VERIFY(palette->property("opened").toBool());
            typeText(m_win, QStringLiteral("Familie anlegen"));
            QTest::keyClick(m_win, Qt::Key_Return);
            QVERIFY(open(dlg) && close(dlg));
        }

        // Der Eintrag eines Menüs, so geöffnet, wie Main.qml es tut.
        const auto choose = [&](const QString &kind, const QString &id, const QString &text) {
            if (!QMetaObject::invokeMethod(m_win, "openNodeMenu", Q_ARG(QVariant, kind), Q_ARG(QVariant, id), Q_ARG(QVariant, false)) || !open(menu)) return false;
            QQuickItem *hit = nullptr;
            const auto look = [&](QObject *m) {
                for (int i = 0; i < m->property("count").toInt(); ++i) {
                    QQuickItem *it = nullptr;
                    QMetaObject::invokeMethod(m, "itemAt", Q_RETURN_ARG(QQuickItem *, it), Q_ARG(int, i));
                    if (it && it->isVisible() && it->isEnabled() && (it->property("text").toString() == text || it->property("label").toString() == text)) hit = it;
                }
            };
            look(menu);
            for (int i = 0; !hit && i < menu->property("count").toInt(); ++i) {
                QQuickItem *it = nullptr;
                QMetaObject::invokeMethod(menu, "itemAt", Q_RETURN_ARG(QQuickItem *, it), Q_ARG(int, i));
                auto *below = it && it->isVisible() ? it->property("subMenu").value<QObject *>() : nullptr;
                if (below && QMetaObject::invokeMethod(below, "open") && open(below)) { look(below); if (hit) break; }
            }
            const bool ok = hit && QMetaObject::invokeMethod(hit, "triggered");
            return close(menu) && ok;
        };
        const auto apply = [&](const QString &name) {
            QQuickItem *box = dlg->property("contentItem").value<QQuickItem *>();
            if (!name.isEmpty()) itemNamed(box, QStringLiteral("familyName"))->setProperty("text", name);
            QQuickItem *go = itemNamed(box, QStringLiteral("familyApply"));
            return QTest::qWaitFor([&] { return go->isEnabled(); }) && QMetaObject::invokeMethod(go, "clicked")
                && QTest::qWaitFor([&] { return !dlg->property("visible").toBool(); });
        };
        QVERIFY(choose(QStringLiteral("project"), QStringLiteral("fa"), QStringLiteral("Zu neuer Familie hinzufügen …")) && open(dlg));
        QCOMPARE(dlg->property("picked").toList(), QVariantList{QStringLiteral("fa")});
        QVERIFY(close(dlg));
        QCOMPARE(int(h().families().size()), families);   // Abbruch ändert nichts
        QVERIFY(choose(QStringLiteral("project"), QStringLiteral("fa"), QStringLiteral("Zu neuer Familie hinzufügen …")) && open(dlg) && apply(QStringLiteral("Erste")));
        made << h().families().last().id;
        QCOMPARE(h().project("fa")->familyId, made[0]);
        QVERIFY(choose(QStringLiteral("project"), QStringLiteral("fb"), QStringLiteral("Neue Familie …")) && open(dlg) && apply(QStringLiteral("Zweite")));
        made << h().families().last().id;
        QCOMPARE(h().project("fb")->familyId, made[1]);

        // Ohne offene Aufträge sofort, mit einem Hinweis.
        QObject *toast = byId(QStringLiteral("toast"));
        QVERIFY(choose(QStringLiteral("project"), QStringLiteral("fb"), QStringLiteral("Erste")));
        QCOMPARE(h().project("fb")->familyId, made[0]);
        QVERIFY(!dlg->property("visible").toBool());
        QVERIFY(toast && toast->property("text").toString().contains(QStringLiteral("„FB“")));
        QVERIFY(choose(QStringLiteral("project"), QStringLiteral("fb"), QStringLiteral("Aus der Familie nehmen")));
        QCOMPARE(h().project("fb")->familyId, QString());

        // Derselbe Weg mit der Hand: Rechtsklick auf die Projektkarte, das Untermenü der Familien, Klick auf den
        // Eintrag; und zurück mit den Tasten.
        openOverview();
        const auto closeOverview = qScopeGuard([&] { if (overviewOpen()) call("toggleOverview"); });
        const auto shown = [&](const QString &text) -> QQuickItem * {
            QList<QQuickItem *> all;
            allItems(m_win->contentItem(), all);
            for (QQuickItem *it : all) if (it->inherits("QQuickMenuItem") && it->isVisible() && it->property("text").toString() == text) return it;
            return nullptr;
        };
        const auto clickEntry = [&](const QString &text) {
            if (!QTest::qWaitFor([&] { return shown(text) != nullptr; }) || !sceneStill(m_win) || !shown(text)) return false;
            const QPoint at = sceneCenter(shown(text));
            if (!QRect({}, m_win->size()).contains(at)) return false;
            QTest::mouseMove(m_win, at);
            QTest::mouseClick(m_win, Qt::LeftButton, {}, at);
            return true;
        };
        const auto cardOf = [&] { return itemNamed(overviewItem(), QStringLiteral("project-fb")); };
        QTRY_VERIFY(cardOf());
        QVERIFY(sceneStill(m_win));
        rollTo(cardOf());
        QTest::mouseClick(m_win, Qt::RightButton, {}, cardOf()->mapToScene(QPointF(cardOf()->width() / 2, 6)).toPoint());
        QVERIFY(open(menu));
        menu->setProperty("x", 40);   // offscreen steht der Mauszeiger in der Ecke, das Menü also auch
        menu->setProperty("y", 40);
        QVERIFY(clickEntry(QStringLiteral("Zu Familie hinzufügen")));
        QVERIFY(clickEntry(QStringLiteral("Erste")));
        QTRY_COMPARE(h().project("fb")->familyId, made[0]);
        QTRY_VERIFY(!menu->property("visible").toBool());
        QVERIFY(toast->property("text").toString().contains(QStringLiteral("„FB“")));
        if (keysArrive()) {
            // Der Zeiger liegt noch, wo zuletzt geklickt wurde. Das Menü soll sich nicht darunter öffnen.
            QTest::mouseMove(m_win, QPoint(1, 1));
            QTRY_VERIFY(cardOf() && sceneStill(m_win));
            itemNamed(cardOf(), QStringLiteral("projectSettings-fb"))->forceActiveFocus(Qt::TabFocusReason);
            QTest::keyClick(m_win, Qt::Key_Menu);
            QVERIFY(open(menu));
            // Was im innersten offenen Menü gewählt ist. Gefragt wird das Fenster: Nach einem Klick bleibt
            // `activeFocus` am Eintrag veraltet auf wahr, auch wenn beim nächsten Öffnen noch nichts gewählt ist.
            const auto current = [&]() -> QString {
                QString out;
                QList<QQuickItem *> all;
                allItems(m_win->contentItem(), all);
                for (QQuickItem *it : all) if (it->inherits("QQuickMenuItem") && it->isVisible() && m_win->activeFocusItem() == it && it->property("highlighted").toBool()) out = it->property("text").toString();
                return out;
            };
            const auto walkTo = [&](const QString &text) {
                for (int i = 0; i < 12 && current() != text; ++i) QTest::keyClick(m_win, Qt::Key_Down);
                return current() == text;
            };
            QVERIFY(walkTo(QStringLiteral("In andere Familie verschieben")));
            QTest::keyClick(m_win, Qt::Key_Right);
            QTRY_VERIFY(shown(QStringLiteral("Zweite")));
            QVERIFY(sceneStill(m_win));
            QVERIFY(walkTo(QStringLiteral("Zweite")));
            QTest::keyClick(m_win, Qt::Key_Return);
            QTRY_COMPARE(h().project("fb")->familyId, made[1]);
            QTRY_VERIFY(!menu->property("visible").toBool());
        }
        // Mit der Tastatur hing das Menü an der Übersicht. Auch wenn die fort ist, geht es in der Seitenleiste
        // wieder auf (der nächste Schritt öffnet es dort).
        call("toggleOverview");
        QTRY_VERIFY(!overviewOpen() && terminalHasFocus());
        QVERIFY(sceneStill(m_win));
        QVERIFY(choose(QStringLiteral("project"), QStringLiteral("fb"), QStringLiteral("Aus der Familie nehmen")));
        QCOMPARE(h().project("fb")->familyId, QString());

        // Ein Auftrag der Familie am Coordinator des Projekts bliebe zurück: erst sehen, dann bestätigen.
        const QString who = sessionOfWindow(1)->uid();
        QVERIFY(m_store->setMembership({lead, {NodeKind::Family, made[0]}, Role::MetaCoordinator, {}}));
        QVERIFY(m_store->setMembership({who, {NodeKind::Project, QStringLiteral("fa")}, Role::Coordinator, {}}));
        const auto free = qScopeGuard([&] { m_store->clearMembership(who); });
        qtmux::TaskBookStore *book = qtmux::TaskBookStore::instance();
        QVERIFY(book && book->assign(h(), qtmux::roleaccess::Caller::session(lead), who, QStringLiteral("Bleibt zurück"), {}).ok);
        QVERIFY(choose(QStringLiteral("project"), QStringLiteral("fa"), QStringLiteral("Zweite")) && open(dlg));
        QCOMPARE(dlg->property("mode").toString(), QStringLiteral("move"));
        QCOMPARE(dlg->property("target").toString(), made[1]);
        QCOMPARE(h().project("fa")->familyId, made[0]);
        QVERIFY(close(dlg));
        QCOMPARE(h().project("fa")->familyId, made[0]);
        QVERIFY(choose(QStringLiteral("project"), QStringLiteral("fa"), QStringLiteral("Zweite")) && open(dlg) && apply({}));
        QCOMPARE(h().project("fa")->familyId, made[1]);

        // Am Kopf der Familie: umbenennen, Projekte zuordnen, auflösen.
        QVERIFY(choose(QStringLiteral("family"), made[1], QStringLiteral("Umbenennen …")) && open(dlg) && apply(QStringLiteral("Dritte")));
        QCOMPARE(h().family(made[1])->name, QStringLiteral("Dritte"));
        QVERIFY(choose(QStringLiteral("family"), made[1], QStringLiteral("Projekte zuordnen …")) && open(dlg));
        QCOMPARE(dlg->property("picked").toList(), QVariantList{QStringLiteral("fa")});
        QVERIFY(close(dlg));
        QVERIFY(choose(QStringLiteral("family"), made[0], QStringLiteral("Familie auflösen …")) && open(del));
        const QString text = del->property("plan").toMap().value("text").toString();
        QVERIFY2(text.contains(QStringLiteral("„Bleibt zurück“")) && text.contains(QStringLiteral("#%1").arg(sessionOfWindow(0)->id())), qPrintable(text));
        QQuickItem *yes = itemNamed(del->property("contentItem").value<QQuickItem *>(), QStringLiteral("projectDeleteConfirm"));
        QTRY_VERIFY(yes->isEnabled());
        QVERIFY(QMetaObject::invokeMethod(yes, "clicked"));
        QTRY_VERIFY(!h().family(made[0]));
        for (const auto &t : book->book().tasks()) QVERIFY2(qtmux::taskbook::isClosed(t.state) || t.ref.node.id != made[0], qPrintable(t.title));
    }

    // „Projekt löschen …“ an beiden Stellen im echten Fenster: Rechtsklick, Eintrag, Rückfrage; erst deren
    // Knopf löscht. An einer Familie fehlt der Eintrag.
    void projectIsDeletedFromBothMenus()
    {
        using namespace qtmux::hierarchy;
        showWindow(0);
        QVERIFY(m_store->upsertFamily({QStringLiteral("lf"), QStringLiteral("Loeschfamilie")}));
        const auto tidy = qScopeGuard([&] {
            if (prop("overviewVisible").toBool()) QMetaObject::invokeMethod(m_win, "toggleOverview");
            m_store->removeProject(QStringLiteral("l1"));
            m_store->removeFamily(QStringLiteral("lf"));
        });
        QObject *dlg = nullptr;
        for (QObject *o : m_win->findChildren<QObject *>())
            if (o->inherits("QQuickPopup") && o->property("nodeId").isValid() && o->metaObject()->indexOfProperty("plan") >= 0
                && o->metaObject()->indexOfProperty("acting") >= 0) dlg = o;
        QVERIFY(dlg);
        const auto inDialog = [&](const char *name) -> QQuickItem * {
            QList<QQuickItem *> all;
            allItems(dlg->property("contentItem").value<QQuickItem *>(), all);
            for (QQuickItem *it : all) if (it->objectName() == QLatin1String(name)) return it;
            return nullptr;
        };
        const auto entry = [&](const char *name) -> QQuickItem * {
            QList<QQuickItem *> all;
            allItems(m_win->contentItem(), all);
            for (QQuickItem *it : all) if (it->objectName() == QLatin1String(name) && it->isVisible()) return it;
            return nullptr;
        };
        const auto press = [&](QQuickItem *it) { QTest::mouseClick(m_win, Qt::LeftButton, {}, sceneCenter(it)); };
        for (const bool overview : {false, true}) {
            Project p;
            p.id = QStringLiteral("l1");
            p.name = QStringLiteral("Loeschprobe");
            p.familyId = QStringLiteral("lf");
            QVERIFY(m_store->upsertProject(p));
            const char *name = "nodeRemoveEntry";
            QPoint at;
            if (overview) {
                QVERIFY(QMetaObject::invokeMethod(m_win, "toggleOverview"));
                QTRY_VERIFY(entry("project-l1"));
                QVERIFY(sceneStill(m_win));
                QQuickItem *card = entry("project-l1");
                at = card->mapToScene(QPointF(card->width() / 2, 6)).toPoint();
            } else {
                QTRY_VERIFY(headOf(p.name) && headOf(QStringLiteral("Loeschfamilie")));
                QVERIFY(sceneStill(m_win));
                QTest::mouseClick(m_win, Qt::RightButton, {}, sceneCenter(headOf(QStringLiteral("Loeschfamilie"))));
                QTest::qWait(300);
                QObject *menu = nullptr;   // nicht mit Esc schließen: im inaktiven Fenster kommt keine Taste an
                for (QObject *o : m_win->findChildren<QObject *>())
                    if (o->inherits("QQuickMenu") && o->property("nodeId").isValid() && o->property("kind").isValid()) menu = o;
                QVERIFY(menu);
                QVERIFY2(menu->property("opened").toBool(), "Positivkontrolle: das Menü der Familie ist offen");
                QVERIFY2(!entry(name), "an der Familie steht „Projekt löschen …“");
                QVERIFY(QMetaObject::invokeMethod(menu, "close"));
                QTRY_VERIFY(!menu->property("visible").toBool());
                QVERIFY(sceneStill(m_win));
                at = sceneCenter(headOf(p.name));
            }
            for (const bool yes : {false, true}) {
                QTest::mouseClick(m_win, Qt::RightButton, {}, at);
                QTRY_VERIFY(entry(name));
                QVERIFY(sceneStill(m_win));
                // Offscreen steht der Mauszeiger des Systems in der Ecke, das Menü also auch: in die Mitte.
                if (overview)
                    for (QObject *o : m_win->findChildren<QObject *>())
                        if (o->inherits("QQuickMenu") && o->property("opened").toBool()) { o->setProperty("x", m_win->width() / 2); o->setProperty("y", m_win->height() / 2); }
                QVERIFY(sceneStill(m_win));
                const QPoint chosen = sceneCenter(entry(name));
                press(entry(name));
                if (overview && !yes) {   // der zweite Klick eines Doppelklicks; in der Leiste liegt der Eintrag links vom Dialog
                    QTRY_VERIFY(dlg->property("visible").toBool());
                    const QString why = secondClick(m_win, dlg, inDialog("projectDeleteConfirm"), chosen);
                    QVERIFY2(why.isEmpty(), qPrintable(why));
                    QVERIFY(m_store->hierarchy().project(p.id));
                }
                QTRY_VERIFY(dlg->property("opened").toBool());
                QCOMPARE(dlg->property("nodeId").toString(), p.id);
                QVERIFY(sceneStill(m_win));
                QVERIFY(m_store->hierarchy().project(p.id));
                QTRY_VERIFY(inDialog("projectDeleteConfirm")->isEnabled());
                press(inDialog(yes ? "projectDeleteConfirm" : "projectDeleteCancel"));
                QTRY_VERIFY(!dlg->property("visible").toBool());
                QCOMPARE(m_store->hierarchy().project(p.id) == nullptr, yes);
                QVERIFY(sceneStill(m_win));
            }
        }
    }

    // Zweite Nachbesserung, R2: Tab wandert nicht aus der Übersicht in Haupt- oder Seitenleiste,
    // und was dort auf ein Pane wirkt, ist gesperrt, gleich ob per Taste oder Maus.
    void tabAndToolbarStayAwayFromTheHiddenPane()
    {
        NEEDS_ACTIVE_WINDOW();
        // Ein besetztes Projekt, damit die Übersicht Karten und Knöpfe hat.
        qtmux::Session *a = sessionOfWindow(0), *b = sessionOfWindow(1);
        QVERIFY(a && b);
        for (auto *x : {a, b})
            QVERIFY(m_store->setMembership({x->uid(), {qtmux::hierarchy::NodeKind::Project, QStringLiteral("alpha")},
                                            x == a ? qtmux::hierarchy::Role::Coordinator : qtmux::hierarchy::Role::Worker, {}}));
        openOverview();
        const QString before = snapshot();
        for (Qt::Key k : {Qt::Key_Tab, Qt::Key_Backtab}) {
            QSet<QQuickItem *> seen;
            QStringList path;
            overviewItem()->forceActiveFocus();   // je Richtung ab der Wurzel
            for (int i = 0; i < 60; ++i) {
                QTest::keyClick(m_win, k, k == Qt::Key_Backtab ? Qt::ShiftModifier : Qt::NoModifier);
                QQuickItem *f = m_win->activeFocusItem();
                QVERIFY(f);
                seen << f;
                if (seen.size() <= 3) path << f->objectName() + QLatin1Char('/') + QLatin1String(f->metaObject()->className());
                QVERIFY2(isInside(f, overviewItem()), qPrintable(QStringLiteral("%1 %2: Fokus in %3 %4")
                    .arg(k == Qt::Key_Tab ? "Tab" : "Umschalt+Tab").arg(i).arg(QLatin1String(f->metaObject()->className()), f->objectName())));
            }
            qInfo() << (k == Qt::Key_Tab ? "Tab:" : "Umschalt+Tab:") << seen.size() << "Halte," << path.mid(0, 4);
            QVERIFY2(seen.size() > 3, qPrintable(QStringLiteral("Der Fokus wandert nicht durch die Übersicht, nur %1 Halt").arg(seen.size())));
        }
        const char *names[] = {"tbCloseSession", "tbSplitH", "tbSplitV", "tbBroadcast", "sfBroadcast"};
        for (const char *n : names) {
            QQuickItem *btn = qstrcmp(n, "sfBroadcast") == 0 ? barField(n) : child(n);
            QVERIFY2(btn, n);
            if (qstrcmp(n, "sfBroadcast") == 0) QVERIFY(!btn->property("clickable").toBool());
            else QVERIFY2(!btn->isEnabled(), n);
            QTest::mouseClick(m_win, Qt::LeftButton, {}, sceneCenter(btn));
        }
        afterEcho();
        QVERIFY(overviewOpen());
        QCOMPARE(snapshot(), before);
        closeOverview();
        for (auto *x : {a, b}) m_store->clearMembership(x->uid());
        for (int i = 0; i < 4; ++i) QVERIFY2(child(names[i])->isEnabled(), names[i]);
        // Positivkontrolle: Ohne Übersicht wirkt derselbe Klick.
        const int panes = prop("paneCount").toInt();
        QTest::mouseClick(m_win, Qt::LeftButton, {}, sceneCenter(child("tbSplitH")));
        QTRY_COMPARE(prop("paneCount").toInt(), panes + 1);
        call("closePane");
        QTRY_COMPARE(prop("paneCount").toInt(), panes);
    }

    // V2: Ohne Familie und Projekt fragt die Leiste das Auftragsbuch nie, was auch immer die
    // Sitzungen tun; mit Aufbau fragt sie (Gegenprobe, sonst zählte der Zähler nichts).
    void withoutStructureNobodyAsksTheTaskBook()
    {
        using namespace qtmux::hierarchy;
        auto *board = m_win->findChild<qtmux::TaskBoard *>();
        QVERIFY(board);
        QVERIFY(!sidebarModel()->hasStructure());
        QCOMPARE(sidebarModel()->board(), board);
        const int before = board->queryCount();
        const int rev = prop("sessionsRevision").toInt();
        const int count = m_windows->count();
        const int active = m_windows->activeRow();
        qtmux::Session *s = addWindow();
        QVERIFY2(s, qPrintable(screens()));
        for (int i = 0; i < 20; ++i) {
            s->screen()->inputWrite(QStringLiteral("\x1b]0;titel %1\x07\x1b]9;4;1;%1\x07").arg(i).toUtf8());
            QCoreApplication::processEvents();
        }
        QVERIFY(QMetaObject::invokeMethod(m_win, "splitPane", Q_ARG(QVariant, int(Qt::Horizontal)), Q_ARG(QVariant, true)));
        QTRY_COMPARE(m_windows->windows().at(count)->sessionIds().size(), 2);
        QTRY_VERIFY(prop("sessionsRevision").toInt() > rev + 5);   // die Kacheln haben neu gerechnet
        qInfo() << "Fragen ohne Aufbau:" << board->queryCount() - before << "bei"
                << prop("sessionsRevision").toInt() - rev << "Aenderungen," << m_windows->count() << "Fenstern";
        QCOMPARE(board->queryCount(), before);

        Project p; p.id = QStringLiteral("v2"); p.name = QStringLiteral("V2");
        QVERIFY(m_store->upsertProject(p));
        QVERIFY(m_store->setMembership({s->uid(), {NodeKind::Project, p.id}, Role::Worker, {}}));
        QTRY_VERIFY(board->queryCount() > before);
        m_store->clearMembership(s->uid());
        m_store->removeProject(p.id);
        QTRY_VERIFY(!sidebarModel()->hasStructure());
        QVERIFY(QMetaObject::invokeMethod(m_win, "closeWindowRow", Q_ARG(QVariant, count)));
        QTRY_COMPARE(m_windows->count(), count);
        dropClosedTiles();
        QVERIFY(QMetaObject::invokeMethod(m_win, "loadWindowRow", Q_ARG(QVariant, active)));
    }

    // V2: Ohne Aufbau zeichnet die Leiste Pixel für Pixel, was sie vor QTMUX-168 zeichnete. Die
    // Referenz sind die alten QML-Dateien (tests/data/sidebar-ohne-aufbau), gezeichnet im selben
    // Fenster mit denselben Daten: Schrift, Qt-Version und Plattform sind damit gleich.
    void withoutStructureTheSidebarIsUnchanged()
    {
        auto *app = m_engine->singletonInstance<qtmux::AppController *>("QTmux", "App");
        auto *theme = m_engine->singletonInstance<qtmux::Theme *>("QTmux", "Theme");
        QVERIFY(app->property("reduceMotion").toBool());   // main(): der Puls ist sonst zu jeder Zeit anders
        const auto mode = theme->mode();
        auto restore = qScopeGuard([&] { theme->setMode(mode); });

        m_win->resize(1200, 900);
        // Drei Fenster: geteilt mit Name, in einer Gruppe mit Aufmerksamkeit, in einer Gruppe ohne.
        // Fortschritt (OSC 9;4) zeigt die Leiste seit QTMUX-168 auch ohne Aufbau; er kommt unten dazu.
        const int start = m_windows->count(), active = m_windows->activeRow();
        for (int i = 0; i < 3; ++i) QVERIFY2(addWindow(), qPrintable(screens()));
        QVERIFY(QMetaObject::invokeMethod(m_win, "loadWindowRow", Q_ARG(QVariant, start)));
        QVERIFY(QMetaObject::invokeMethod(m_win, "splitPane", Q_ARG(QVariant, int(Qt::Horizontal)), Q_ARG(QVariant, true)));
        QTRY_COMPARE(m_windows->windows().at(start)->sessionIds().size(), 2);
        m_windows->windows().at(start)->setName(QStringLiteral("Build"));
        m_windows->setWindowGroup(start + 1, QStringLiteral("Alpha"));
        m_windows->setWindowGroup(start + 2, QStringLiteral("Alpha"));
        sessionOfWindow(start + 1)->screen()->inputWrite(QByteArray("\x1b]9;Hinweis\x07"));
        QVERIFY(!sidebarModel()->hasStructure());

        // Alte Dateien unter eigenem Namen, sonst gewönnen die gleichnamigen Typen des Moduls.
        QTemporaryDir dir;
        const QStringList types{QStringLiteral("SidebarGroupHeader"), QStringLiteral("SidebarFlyout"),
                                QStringLiteral("SidebarTile"), QStringLiteral("Sidebar")};
        for (const QString &t : types) {
            QFile in(QStringLiteral(QTMUX_SOURCE_DIR "/tests/data/sidebar-ohne-aufbau/") + t + QStringLiteral(".qml"));
            QVERIFY2(in.open(QIODevice::ReadOnly), qPrintable(in.fileName()));
            QString text = QString::fromUtf8(in.readAll());
            for (const QString &n : types)
                text.replace(QRegularExpression(QStringLiteral("\\b%1(?=\\s*\\{)").arg(n)), QStringLiteral("Alt") + n);
            QFile out(dir.filePath(QStringLiteral("Alt") + t + QStringLiteral(".qml")));
            QVERIFY(out.open(QIODevice::WriteOnly));
            out.write(text.toUtf8());
        }
        QObject *side = nullptr;
        for (QObject *o : m_win->findChildren<QObject *>())
            if (o->metaObject()->indexOfSignal("nodeDropRefused(QString)") >= 0) side = o;
        QVERIFY(side);

        // Beide Leisten bekommen dieselben Eingänge wie die der App und liegen über ihr.
        auto draw = [&](bool old, bool compact, int wide = 240) {
            QQmlComponent c(m_engine.get());
            if (old) c.loadUrl(QUrl::fromLocalFile(dir.filePath(QStringLiteral("AltSidebar.qml"))));
            else c.setData("import QTmux\nSidebar {}\n", QUrl::fromLocalFile(dir.filePath(QStringLiteral("neu.qml"))));
            QVariantMap in;
            for (const char *k : {"windowModel", "activeRow", "sessionsRevision", "windowsRevision", "groupsRevision",
                                  "monoFamily", "newTypeLabel", "toggleShortcutText", "describeWindow", "isGroupCollapsed",
                                  "groupSize", "stateText", "restorePrediction", "restoreReason"})
                in.insert(QString::fromLatin1(k), side->property(k));
            in.insert(QStringLiteral("compact"), compact);
            in.insert(QStringLiteral("targetWidth"), compact ? 52 : wide);
            if (!old) in.insert(QStringLiteral("orderModel"), side->property("orderModel"));
            std::unique_ptr<QObject> o(c.createWithInitialProperties(in));
            auto *item = qobject_cast<QQuickItem *>(o.get());
            if (!item) { qWarning() << c.errorString(); return QImage(); }
            item->setParentItem(m_win->contentItem());
            item->setZ(1000);
            item->setSize(QSizeF(compact ? 52 : wide, m_win->height()));
            if (!sceneStill(m_win)) { qWarning() << "Szene kommt nicht zur Ruhe"; return QImage(); }
            int tiles = 0;       // jede Kachel steht im Bild
            QList<QQuickItem *> all;
            allItems(item, all);
            for (QQuickItem *t : std::as_const(all))
                if (t->property("windowObject").isValid())
                    tiles += t->mapToItem(item, QPointF(0, t->height())).y() < m_win->height() - 60;
            if (tiles != m_windows->count()) { qWarning() << tiles << "von" << m_windows->count() << "Kacheln im Bild"; return QImage(); }
            const QImage img = m_win->grabWindow();
            const qreal d = img.devicePixelRatio();
            return img.copy(0, 0, int(item->width() * d), img.height()).convertToFormat(QImage::Format_RGB32);
        };
        QTest::mouseMove(m_win, QPoint(m_win->width() - 5, m_win->height() - 5));
        for (const bool dark : {false, true})
            for (const bool compact : {false, true}) {
                theme->setMode(dark ? qtmux::Theme::Dark : qtmux::Theme::Light);
                // Alt, neu, alt: Erst wenn beide alten Bilder gleich sind, hat sich an den Daten
                // dazwischen nichts geändert (Verzeichnis und Titel der Shells kommen später).
                QImage was, now;
                bool still = false;
                for (int i = 0; i < 10 && !still; ++i) {
                    was = draw(true, compact);
                    now = draw(false, compact);
                    still = was == draw(true, compact);
                }
                QVERIFY2(still, "Die Referenz zeichnet nicht zweimal dasselbe Bild.");
                QVERIFY(!was.isNull() && was.size() == now.size());
                // Leere Bilder wären auch gleich.
                QSet<QRgb> colors;
                for (int y = 0; y < was.height(); ++y)
                    for (int x = 0; x < was.width(); ++x) colors.insert(was.pixel(x, y));
                QVERIFY2(colors.size() > 8, qPrintable(QString::number(colors.size())));
                int diff = 0; QRect box;
                for (int y = 0; y < was.height(); ++y)
                    for (int x = 0; x < was.width(); ++x)
                        if (was.pixel(x, y) != now.pixel(x, y)) { ++diff; box |= QRect(x, y, 1, 1); }
                if (diff) {
                    const QString shots = qEnvironmentVariable("QTMUX_SIDEBAR_SHOT_DIR");
                    if (!shots.isEmpty()) { was.save(shots + QStringLiteral("/alt.png")); now.save(shots + QStringLiteral("/neu.png")); }
                }
                QVERIFY2(diff == 0, qPrintable(QStringLiteral("%1 Pixel anders in %2,%3 %4x%5 (dunkel %6, schmal %7)")
                    .arg(diff).arg(box.x()).arg(box.y()).arg(box.width()).arg(box.height()).arg(dark).arg(compact)));

                // Meldet ein Programm Fortschritt, kommt genau ein 2 px hoher Balken dazu; meldet es
                // das Ende, ist das Bild wieder das alte.
                qtmux::Session *busy = sessionOfWindow(start + 2);
                // Auch hier zählt nur ein Durchgang, in dem sich dazwischen nichts anderes änderte (ein Verzeichnis kommt
                // im Takt von Sekunden nach). Ein echter Rest bliebe in jedem Durchgang.
                QImage bar;
                bool same = false;
                for (int i = 0; i < 10 && !same; ++i) {
                    now = draw(false, compact);
                    busy->screen()->inputWrite(QByteArray("\x1b]9;4;1;60\x07"));
                    QTRY_VERIFY(busy->progressActive());
                    bar = draw(false, compact);
                    busy->screen()->inputWrite(QByteArray("\x1b]9;4;0;0\x07"));
                    QTRY_VERIFY(!busy->progressActive());
                    same = draw(false, compact) == now;
                }
                QVERIFY2(same, "nach dem Ende bleibt ein Rest");
                QCOMPARE(bar.size(), now.size());
                QRect grown;
                for (int y = 0; y < bar.height(); ++y)
                    for (int x = 0; x < bar.width(); ++x)
                        if (bar.pixel(x, y) != now.pixel(x, y)) grown |= QRect(x, y, 1, 1);
                const int dpr = qRound(m_win->devicePixelRatio());
                QVERIFY2(!grown.isEmpty() && grown.height() <= 2 * dpr && grown.width() > (compact ? 10 : 150) * dpr,
                         qPrintable(QStringLiteral("Balken %1,%2 %3x%4 (schmal %5)").arg(grown.x()).arg(grown.y())
                                        .arg(grown.width()).arg(grown.height()).arg(compact)));
            }
        // Wo die neue Fassung abweicht, und nur dort (QTMUX-204): mit einem Zustand das Zeichen an der Stelle des Punkts,
        // unter 210 Punkten der Text der Kacheln, nie Zeichenspalte oder Rahmen links.
        const auto changed = [&](const QImage &a, const QImage &b) {
            QRect r;
            for (int y = 0; y < a.height(); ++y) for (int x = 0; x < a.width(); ++x) if (a.pixel(x, y) != b.pixel(x, y)) r |= QRect(x, y, 1, 1);
            return r;
        };
        const int dpr = qRound(m_win->devicePixelRatio());
        for (const bool compact : {false, true}) {
            sessionOfWindow(start + 2)->screen()->inputWrite(QByteArray("\x1b]133;D;1\x07"));
            QTRY_COMPARE(sessionOfWindow(start + 2)->activity(), qtmux::Session::Activity::Error);
            const QRect sign = changed(draw(true, compact), draw(false, compact));
            QVERIFY2(!sign.isEmpty() && sign.width() <= 13 * dpr && sign.height() <= 13 * dpr,
                     qPrintable(QStringLiteral("%1,%2 %3x%4").arg(sign.x()).arg(sign.y()).arg(sign.width()).arg(sign.height())));
            sessionOfWindow(start + 2)->requestActivity(QStringLiteral("idle"));
        }
        const QRect narrow = changed(draw(true, false, 200), draw(false, false, 200));
        QVERIFY2(!narrow.isEmpty() && narrow.left() >= 40 * dpr, qPrintable(QStringLiteral("%1 %2").arg(narrow.left()).arg(narrow.width())));
        while (m_windows->count() > start) {
            const int n = m_windows->count();
            QVERIFY(QMetaObject::invokeMethod(m_win, "closeWindowRow", Q_ARG(QVariant, n - 1)));
            QTRY_COMPARE(m_windows->count(), n - 1);
            dropClosedTiles();
        }
        QVERIFY(QMetaObject::invokeMethod(m_win, "loadWindowRow", Q_ARG(QVariant, active)));
    }

    // Bilder der Seitenleiste mit Aufbau für die Abnahme, nur mit QTMUX_SIDEBAR_SHOT_DIR. Kein
    // Urteil, darum ohne Zusicherung über das Aussehen.
    void sidebarPictures()
    {
        const QString dir = qEnvironmentVariable("QTMUX_SIDEBAR_SHOT_DIR");
        if (dir.isEmpty()) QSKIP("nur mit QTMUX_SIDEBAR_SHOT_DIR");
        using namespace qtmux::hierarchy;
        using qtmux::roleaccess::Caller;
        using qtmux::taskbook::Op;
        QDir().mkpath(dir);
        auto *app = m_engine->singletonInstance<qtmux::AppController *>("QTmux", "App");
        auto *theme = m_engine->singletonInstance<qtmux::Theme *>("QTmux", "Theme");
        auto *model = sidebarModel();
        m_win->resize(900, 900);
        auto windowsTo = [&](int want) {
            while (m_windows->count() < want) {
                const int n = m_windows->count();
                QVERIFY(QMetaObject::invokeMethod(m_win, "newSession", Q_ARG(QVariant, false)));
                QTRY_COMPARE(m_windows->count(), n + 1);
            }
        };
        windowsTo(9);
        const char *names[] = {"notizen", "leitung", "geraet", "treiber", "pruefung", "abnahme", "auswertung", "berichte", "server"};
        QStringList u;
        for (int i = 0; i < 9; ++i) {
            m_windows->windows().at(i)->setName(QString::fromLatin1(names[i]));
            u << sessionOfWindow(i)->uid();
        }
        m_windows->setWindowGroup(8, QStringLiteral("Infra"));
        QVERIFY(m_store->upsertFamily({QStringLiteral("fam"), QStringLiteral("Messwerk")}));
        Project a; a.id = QStringLiteral("a"); a.name = QStringLiteral("Gerät"); a.shortName = QStringLiteral("GE"); a.familyId = QStringLiteral("fam");
        a.gates = {{GateKind::Test, {}}, {GateKind::Review, {}}};
        Project b; b.id = QStringLiteral("b"); b.name = QStringLiteral("Auswertung"); b.shortName = QStringLiteral("AW"); b.familyId = QStringLiteral("fam");
        Project c; c.id = QStringLiteral("c"); c.name = QStringLiteral("Handbuch"); c.shortName = QStringLiteral("HB"); c.familyId = QStringLiteral("fam");
        QVERIFY(m_store->upsertProject(a) && m_store->upsertProject(b) && m_store->upsertProject(c));   // c bleibt leer
        auto put = [&](int i, NodeKind k, const char *id, Role r) { QVERIFY(m_store->setMembership({u.at(i), {k, QString::fromLatin1(id)}, r, {}})); };
        put(1, NodeKind::Family, "fam", Role::MetaCoordinator);
        put(2, NodeKind::Project, "a", Role::Coordinator);
        put(3, NodeKind::Project, "a", Role::Worker);
        put(4, NodeKind::Project, "a", Role::Reviewer);
        put(5, NodeKind::Project, "a", Role::Tester);
        put(6, NodeKind::Project, "b", Role::Coordinator);
        put(7, NodeKind::Project, "b", Role::Worker);
        const auto t = m_tasks->assign(m_store->hierarchy(), Caller::session(u.at(2)), u.at(3), QStringLiteral("Treiber umbauen"), {});
        QVERIFY(t.ok);
        qtmux::taskbook::OpArgs args;
        args.commit = QStringLiteral("abcdef0123456789");
        QVERIFY(m_tasks->apply(m_store->hierarchy(), Caller::session(u.at(3)), t.task.ref, Op::Start, {}).ok);
        QVERIFY(m_tasks->apply(m_store->hierarchy(), Caller::session(u.at(3)), t.task.ref, Op::Submit, args).ok);
        sessionOfWindow(7)->screen()->inputWrite(QByteArray("\x1b]9;4;1;60\x07"));
        // Zweiter Knoten im Fenster der Auswertung.
        QVERIFY(QMetaObject::invokeMethod(m_win, "loadWindowRow", Q_ARG(QVariant, 7)));
        const int panes = prop("paneCount").toInt();
        QVERIFY(QMetaObject::invokeMethod(m_win, "splitPane", Q_ARG(QVariant, int(Qt::Horizontal)), Q_ARG(QVariant, true)));
        QTRY_COMPARE(prop("paneCount").toInt(), panes + 1);
        QTRY_COMPARE(m_windows->windows().at(7)->sessionIds().size(), 2);
        const QString second = m_sessions->sessionById(m_windows->windows().at(7)->sessionIds().last())->uid();
        QVERIFY(m_store->setMembership({second, {NodeKind::Project, a.id}, Role::Worker, {}}));
        const QVariant width = prop("sidebarWidth"), collapsed = prop("sidebarCollapsed");
        // Meldezustände (QTMUX-204): Fehler und wartet; „steht still“ braucht Minuten und fehlt hier.
        sessionOfWindow(5)->screen()->inputWrite(QByteArray("\x1b]133;D;1\x07"));
        sessionOfWindow(4)->requestActivity(QStringLiteral("waiting"));
        QTRY_COMPARE(m_sessions->errorCount() + m_sessions->waitingCount(), 2);
        for (QObject *o : m_win->findChildren<QObject *>())
            if (o->metaObject()->indexOfSignal("nodeDropRefused(QString)") >= 0) o->setProperty("proposalName", QStringLiteral("Kalibrierstand"));
        // main.cpp tauscht den Übersetzer beim Wechsel der Sprache; hier geschieht es von Hand.
        QTranslator en;
        QVERIFY(en.load(QStringLiteral(QTMUX_EN_QM)));
        auto speak = [&](const char *lang) {
            app->setProperty("language", QString::fromLatin1(lang));
            QCoreApplication::removeTranslator(&en);
            if (qstrcmp(lang, "en") == 0) QCoreApplication::installTranslator(&en);
            m_engine->retranslate();
        };
        auto shoot = [&](const QString &name) {
            QVERIFY(sceneStill(m_win));
            const QImage img = m_win->grabWindow();
            const qreal d = img.devicePixelRatio();
            QVERIFY(img.copy(0, 0, int(520 * d), img.height()).save(dir + QLatin1Char('/') + name + QStringLiteral(".png")));
        };
        const auto mode = theme->mode();
        for (const bool dark : {false, true})
            for (const char *lang : {"de", "en"}) {
                theme->setMode(dark ? qtmux::Theme::Dark : qtmux::Theme::Light);
                speak(lang);
                m_win->setProperty("sidebarWidth", 280);
                // Kontextmenü einer Kachel, einmal mit und einmal ohne Ziele für „Verschieben nach“.
                {
                    QObject *menu = windowMenu();
                    QVERIFY(menu);
                    const QString tail = QStringLiteral("-%1-%2").arg(QLatin1String(dark ? "dunkel" : "hell"), QLatin1String(lang));
                    QVERIFY(sceneStill(m_win));
                    QTest::mouseClick(m_win, Qt::RightButton, {}, sceneCenter(tileOf(windowIds().at(3))));
                    QTRY_VERIFY(menu->property("opened").toBool());
                    shoot(QStringLiteral("menue") + tail);
                    menu->setProperty("moveTargets", QVariantList{});
                    shoot(QStringLiteral("menue-ohne-ziele") + tail);
                    QMetaObject::invokeMethod(menu, "close");
                    QTRY_VERIFY(!menu->property("visible").toBool());
                }
                shoot(QStringLiteral("aufbau-%1-%2").arg(dark ? "dunkel" : "hell", QString::fromLatin1(lang)));
            }
        speak("de");
        for (const bool dark : {false, true}) {
            const QString suffix = dark ? QStringLiteral("-dunkel") : QStringLiteral("-hell");
            theme->setMode(dark ? qtmux::Theme::Dark : qtmux::Theme::Light);
            for (int w : {180, 209, 210, 240, 420}) {
                m_win->setProperty("sidebarWidth", w);
                shoot(QStringLiteral("breite-%1").arg(w) + suffix);
            }
            m_win->setProperty("sidebarWidth", 280);
            model->setCollapsed(QStringLiteral("project"), a.id, true);
            shoot(QStringLiteral("projekt-eingeklappt") + suffix);
            model->setCollapsed(QStringLiteral("project"), a.id, false);
            m_win->setProperty("sidebarCollapsed", true);
            shoot(QStringLiteral("leiste-eingeklappt") + suffix);
            m_win->setProperty("sidebarCollapsed", false);
        }
        windowsTo(26);
        for (int i = 9; i < 26; ++i) {
            m_windows->windows().at(i)->setName(QStringLiteral("messung-%1").arg(i - 8));
            QVERIFY(m_store->setMembership({sessionOfWindow(i)->uid(), {NodeKind::Project, i % 2 ? a.id : b.id}, Role::Worker, {}}));
        }
        shoot(QStringLiteral("viele-dunkel"));
        theme->setMode(mode);
        m_win->setProperty("sidebarWidth", width);
        m_win->setProperty("sidebarCollapsed", collapsed);
        while (m_windows->count() > 2) {
            const int n = m_windows->count();
            QVERIFY(QMetaObject::invokeMethod(m_win, "closeWindowRow", Q_ARG(QVariant, n - 1)));
            QTRY_COMPARE(m_windows->count(), n - 1);
        }
        for (const QString &x : u + QStringList{second}) m_store->clearMembership(x);
        m_store->removeProject(a.id); m_store->removeProject(b.id); m_store->removeFamily(QStringLiteral("fam"));
    }

    // Ein Klick auf eine Leiste und die Tastatur (QTMUX-204): Die Felder unten nehmen dem Terminal den Fokus
    // nie, die Knöpfe oben genau dann, wenn ihre Fokusregel es sagt (die ist je System verschieden), das
    // Befehlsfeld immer, und Esc gibt ihn zurück.
    void clicksOnTheBarsAndTheKeyboard()
    {
        showWindow(0);
        QTRY_VERIFY(terminalHasFocus());
        const auto label = [](QQuickItem *i) { return i->property("label").toString(); };
        QList<QQuickItem *> all, fields;
        allItems(qobject_cast<QQuickItem *>(byId(QStringLiteral("statusBar"))), all);
        for (QQuickItem *i : std::as_const(all))
            if (i->property("clickable").isValid() && i->isVisible() && i->objectName() != QLatin1String("sfMore")) fields << i;
        QStringList names;
        for (QQuickItem *f : std::as_const(fields)) names << label(f);
        QVERIFY2(fields.size() >= 6, qPrintable(names.join(u'|')));   // Bericht und Raster kommen und gehen
        for (QQuickItem *f : std::as_const(fields)) {
            if (f->property("key").toString() == QLatin1String("vault")) continue;   // öffnet das Einstellungsfenster
            for (int twice = 0; twice < 2; ++twice) {   // Schalter stehen danach wieder wie vorher
                QTest::mouseClick(m_win, Qt::LeftButton, {}, sceneCenter(f));
                QVERIFY2(terminalHasFocus(), qPrintable(label(f)));
            }
        }
        QVERIFY(!prop("broadcastInput").toBool());
        QQuickItem *button = child("tbBroadcast");
        const bool takes = button->property("focusPolicy").toInt() & Qt::ClickFocus;
        for (const bool on : {true, false}) {
            QTest::mouseClick(m_win, Qt::LeftButton, {}, sceneCenter(button));
            QCOMPARE(prop("broadcastInput").toBool(), on);
            QCOMPARE(terminalHasFocus(), !takes);
        }
        call("focusActivePane");
        QTRY_VERIFY(terminalHasFocus());
        auto *input = qobject_cast<QQuickItem *>(byId(QStringLiteral("cmdInput")));
        QObject *palette = byId(QStringLiteral("cmdPopup"));
        QTest::mouseClick(m_win, Qt::LeftButton, {}, sceneCenter(input));
        QVERIFY(isInside(focusTarget(), input));
        if (keysArrive()) QTRY_VERIFY(palette->property("opened").toBool());
        sendKey(Qt::Key_Escape);
        QTRY_VERIFY(!palette->property("visible").toBool());
        QTRY_VERIFY(terminalHasFocus());
    }

    // Jede Meldung der beiden Leisten tut in Main.qml das Ihre (QTMUX-204). Schalter kommen zweimal.
    // Klick auf „wartet“ (QTMUX-204): zur nächsten solchen Sitzung, mit Umlauf, und die Tastatur bleibt im Terminal.
    void clicksGoToTheNextSuchSession()
    {
        const int before = m_windows->count();
        const QList<qtmux::Session *> s{nullptr, addWindow(), addWindow()};
        QObject *foot = byId(QStringLiteral("statusBar"));
        const auto active = [&] { return foot->property("activeSid").toInt(); };
        const auto click = [&](const char *field) {
            QQuickItem *f = barField(field);
            if (!f || !f->isVisible() || !sceneStill(m_win)) return false;
            QTest::mouseClick(m_win, Qt::LeftButton, {}, sceneCenter(f));
            return true;
        };
        for (const auto &[state, field] : std::initializer_list<std::pair<const char *, const char *>>{{"waiting", "sfWaiting"}, {"error", "sfErrors"}}) {
            showWindow(0);
            QTRY_COMPARE(m_windows->activeRow(), 0);
            for (int i : {1, 2}) s.at(i)->requestActivity(QString::fromLatin1(state));
            QTRY_VERIFY2(barField(field)->isVisible(), field);
            for (int i : {1, 2, 1}) {                                  // der dritte Klick beginnt von vorn
                QVERIFY(click(field));
                QTRY_COMPARE(active(), s.at(i)->id());
                QTRY_VERIFY(terminalHasFocus());
            }
            s.at(2)->requestActivity(QStringLiteral("idle"));
            QVERIFY(click(field));                                      // nur noch die aktive: nichts geschieht
            afterEcho();
            QCOMPARE(active(), s.at(1)->id());
            QVERIFY(terminalHasFocus());
            openOverview();
            QVERIFY(click(field));                                      // die Übersicht gibt den Blick auf sie frei
            QTRY_VERIFY(!overviewOpen());
            QTRY_VERIFY(terminalHasFocus());
            s.at(1)->requestActivity(QStringLiteral("idle"));
            QTRY_VERIFY2(!barField(field)->isVisible(), field);
        }
        while (m_windows->count() > before) {
            const int n = m_windows->count();
            QVERIFY(QMetaObject::invokeMethod(m_win, "closeWindowRow", Q_ARG(QVariant, n - 1)));
            QTRY_COMPARE(m_windows->count(), n - 1);
        }
        showWindow(0);
    }

    void barsAreWired()
    {
        QObject *foot = byId(QStringLiteral("statusBar")), *head = byId(QStringLiteral("headerBar")), *prefs = byId(QStringLiteral("prefs")),
                *mcp = byId(QStringLiteral("mcp"));
        QVERIFY(foot && head && prefs && mcp);
        auto *theme = m_engine->singletonInstance<qtmux::Theme *>("QTmux", "Theme");
        const auto mode = theme->mode();
        const auto restore = qScopeGuard([&] {
            theme->setMode(mode);
            m_win->setProperty("restoreReport", QVariantMap{});
            call("dismissRestoreNotice");
        });
        const auto say = [](QObject *bar, const char *signal) { return QMetaObject::invokeMethod(bar, signal); };

        for (QObject *bar : {foot, head}) {
            const bool dark = theme->dark(), on = mcp->property("listening").toBool();
            for (const bool back : {false, true}) {
                QVERIFY(say(bar, "themeToggleRequested") && say(bar, "broadcastToggleRequested") && say(bar, "mcpToggleRequested"));
                QCOMPARE(theme->dark(), back ? dark : !dark);
                QCOMPARE(prop("broadcastInput").toBool(), !back);
                QCOMPARE(foot->property("broadcastOn").toBool() && head->property("broadcastOn").toBool(), !back);
                QTRY_COMPARE(mcp->property("listening").toBool(), back ? on : !on);
                QCOMPARE(foot->property("mcpListening").toBool(), head->property("mcpListening").toBool());
            }
        }
        for (const auto &[signal, id] : std::initializer_list<std::pair<const char *, const char *>>{
                 {"sshRequested", "sshDialog"}, {"serialRequested", "serialDialog"}, {"aboutRequested", "aboutDialog"}}) {
            QObject *dlg = byId(QString::fromLatin1(id));
            QVERIFY(say(head, signal));
            QTRY_VERIFY2(dlg->property("opened").toBool(), id);
            QVERIFY(QMetaObject::invokeMethod(dlg, "close"));
            QTRY_VERIFY(!dlg->property("visible").toBool());
        }
        QObject *types = byId(QStringLiteral("typeMenu"));
        auto *anchor = child("tbSplitH");
        QVERIFY(QMetaObject::invokeMethod(head, "typeMenuRequested", Q_ARG(QQuickItem *, anchor)));
        QTRY_VERIFY(types->property("opened").toBool());
        QCOMPARE(types->property("parent").value<QQuickItem *>(), anchor);
        QVERIFY(QMetaObject::invokeMethod(types, "close"));
        QTRY_VERIFY(!types->property("visible").toBool());

        m_win->setProperty("restoreReport", QVariantMap{{QStringLiteral("notExact"), 1}});
        QCOMPARE(foot->property("notExactCount").toInt(), 1);
        QVERIFY(!prop("restoreNoticeShown").toBool());
        QVERIFY(say(foot, "restoreReportRequested"));
        QVERIFY(prop("restoreNoticeShown").toBool());
        QTRY_VERIFY(focusTarget()->inherits("QQuickPopupItem"));   // die Liste ist offen und hat die Tastatur; Esc schließt sie
        sendKey(Qt::Key_Escape);
        QTRY_VERIFY(terminalHasFocus());

        const int windows = m_windows->count(), active = m_windows->activeRow();
        QVERIFY(say(head, "newSessionRequested"));
        QTRY_COMPARE(m_windows->count(), windows + 1);
        for (const int o : {int(Qt::Horizontal), int(Qt::Vertical)}) {
            const int panes = prop("paneCount").toInt();
            QVERIFY(QMetaObject::invokeMethod(head, "splitRequested", Q_ARG(int, o)));
            QTRY_COMPARE(prop("paneCount").toInt(), panes + 1);
        }
        QVariant layout = prop("layout");
        if (layout.metaType() == QMetaType::fromType<QJSValue>()) layout = layout.value<QJSValue>().toVariant();
        QCOMPARE(layout.toMap().value(QStringLiteral("orientation")).toInt(), int(Qt::Horizontal));
        QCOMPARE(foot->property("activeSid").toInt(), activePaneSid());
        while (m_windows->count() > windows) {
            const int sessions = m_sessions->count();
            QVERIFY(say(head, "closeRequested"));
            QTRY_VERIFY(m_sessions->count() < sessions);
        }
        dropClosedTiles();
        showWindow(active);

        QVERIFY(QMetaObject::invokeMethod(anchor, "forceActiveFocus"));
        QVERIFY(!terminalHasFocus());
        QVERIFY(say(head, "leaveRequested"));
        QTRY_VERIFY(terminalHasFocus());
        QVERIFY(QMetaObject::invokeMethod(anchor, "forceActiveFocus"));
        QVERIFY(say(foot, "sessionRequested"));
        QTRY_VERIFY(terminalHasFocus());
        QVERIFY(say(foot, "overviewRequested"));
        QVERIFY(overviewOpen() && foot->property("locked").toBool() && head->property("overviewOpen").toBool());
        closeOverview();

        // Zuletzt: Das zweite Fenster nimmt dem Hauptfenster offscreen den Fokus.
        for (const auto &[bar, signal, page] : std::initializer_list<std::tuple<QObject *, const char *, const char *>>{
                 {foot, "mcpSettingsRequested", "agenten"}, {foot, "vaultRequested", "vault"}, {foot, "appearanceRequested", "erscheinungsbild"},
                 {head, "connectionsRequested", "verbindungen"}, {head, "vaultRequested", "vault"}, {head, "settingsRequested", "vault"}}) {
            QVERIFY(say(bar, signal));
            QVERIFY2(prefs->property("visible").toBool(), signal);
            QCOMPARE(prefs->property("category").toString(), QLatin1String(page));   // ohne Seite: die letzte
            QVERIFY(QMetaObject::invokeMethod(prefs, "close"));
        }
    }

    // Reihum auch zwischen den Teilfenstern eines Fensters und für „steht still“ (QTMUX-204).
    void nextSessionAmongPanesAndStalled()
    {
        const auto clock = pauseStallClock();
        const int before = m_windows->count();
        qtmux::Session *a = addWindow();
        QVERIFY(a);
        QVERIFY(QMetaObject::invokeMethod(m_win, "splitPane", Q_ARG(QVariant, int(Qt::Horizontal)), Q_ARG(QVariant, true)));
        const auto panes = [&] { return m_windows->windows().at(before)->sessionIds(); };
        QTRY_COMPARE(panes().size(), 2);
        qtmux::Session *b = m_sessions->sessionById(panes().first() == a->id() ? panes().last() : panes().first());
        QTRY_VERIFY(b && b->screen());
        QObject *foot = byId(QStringLiteral("statusBar"));
        const auto active = [&] { return foot->property("activeSid").toInt(); };
        for (const char *field : {"sfWaiting", "sfStalled"}) {
            const bool stall = qstrcmp(field, "sfStalled") == 0;
            for (qtmux::Session *s : {a, b}) {
                if (!stall) { s->requestActivity(QStringLiteral("waiting")); continue; }
                s->requestActivity(QStringLiteral("idle"));
                s->setRestoredAgent(QStringLiteral("claude"), QStringLiteral("claude"));
                s->setStallThresholdMs(1000);
                s->setStallMaxGapMs(0);
                s->screen()->inputWrite("\x1b[2J\x1b[Hesc to interrupt");     // kurz: in einem schmalen Teilfenster bräche es um
                s->sampleStall(0);
                s->sampleStall(2000);
                QVERIFY(s->stalled());
            }
            QTRY_VERIFY2(barField(field)->isVisible(), field);
            for (int i = 0; i < 3; ++i) {
                const int from = active();
                QVERIFY(sceneStill(m_win));
                QTest::mouseClick(m_win, Qt::LeftButton, {}, sceneCenter(barField(field)));
                QTRY_COMPARE(active(), from == a->id() ? b->id() : a->id());
                QTRY_VERIFY(terminalHasFocus());
            }
        }
        QVERIFY(QMetaObject::invokeMethod(m_win, "closeWindowRow", Q_ARG(QVariant, before)));
        QTRY_COMPARE(m_windows->count(), before);
        showWindow(0);
    }

    // Wohin die Tastatur nach dem Mehr-Menü geht: ins Terminal, es sei denn, der Mensch klickte daneben auf etwas,
    // das sie selbst nimmt (QTMUX-204).
    void theKeyboardAfterTheMoreMenus()
    {
        // Tasten über das Fenster, nicht an ein Element: Im Menü steigen sie von der Liste zum Popup auf.
        NEEDS_ACTIVE_WINDOW();
        const QSize was = m_win->size();
        const auto back = qScopeGuard([&] { m_win->resize(was); });
        showWindow(0);
        QTRY_VERIFY(terminalHasFocus());
        QObject *foot = byId(QStringLiteral("statusBar")), *head = byId(QStringLiteral("headerBar"));
        QQuickItem *input = child("cmdInput");
        // Eine Breite, in der beides dasteht: der Mehr-Knopf der Kopfleiste und das Suchfeld als Feld.
        for (int w = 1100; w > 600 && !child("tbMore")->isVisible(); w -= 20) {
            m_win->resize(w, 620);
            QTRY_COMPARE(head->property("width").toInt(), w);
            QVERIFY(sceneStill(m_win));
        }
        QVERIFY(child("tbMore")->isVisible() && !child("tbSearch")->isVisible());
        const auto shot = [&](QQuickItem *i) { QVERIFY(sceneStill(m_win)); QTest::mouseClick(m_win, Qt::LeftButton, {}, sceneCenter(i)); };
        for (QObject *bar : {foot, head}) {
            QQuickItem *more = bar == foot ? barField("sfMore") : child("tbMore");
            QObject *menu = bar->property("menu").value<QObject *>();
            shot(more);
            QTRY_VERIFY(menu->property("opened").toBool());
            shot(input);
            QTRY_VERIFY(!menu->property("visible").toBool());
            typeText(m_win, QStringLiteral("lig"));
            QCOMPARE(input->property("text").toString(), QStringLiteral("lig"));
            afterEcho();
            QVERIFY(isInside(m_win->activeFocusItem(), input));
            input->setProperty("text", QString());
            QTest::keyClick(m_win, Qt::Key_Escape);
            QTRY_VERIFY(terminalHasFocus());
            // Esc und ein zweiter Klick auf den Knopf: ins Terminal.
            shot(more);
            QTRY_VERIFY(menu->property("opened").toBool());
            QTest::keyClick(m_win, Qt::Key_Escape);
            QTRY_VERIFY(!menu->property("visible").toBool());
            QTRY_VERIFY(terminalHasFocus());
            shot(more);
            QTRY_VERIFY(menu->property("opened").toBool());
            shot(more);
            QTRY_VERIFY(!menu->property("visible").toBool());
            afterEcho();
            QVERIFY(terminalHasFocus());
        }

        // Eine Zeile, die nichts bewirkt: Die aktive Sitzung ist die einzige wartende.
        qtmux::Session *only = sessionOfWindow(0);
        only->requestActivity(QStringLiteral("waiting"));
        QObject *menu = foot->property("menu").value<QObject *>();
        QTRY_COMPARE(foot->property("waitingCount").toInt(), 1);
        for (const bool keyboard : {false, true}) {
            QTest::mouseMove(m_win, QPoint(m_win->width() / 2, m_win->height() / 3));   // ein Zeiger über einer Zeile markierte sie
            QVERIFY(QMetaObject::invokeMethod(menu, "toggle", Q_ARG(QVariant, keyboard)));
            QTRY_VERIFY(menu->property("opened").toBool());
            QVERIFY(sceneStill(m_win));
            QQuickItem *row = nullptr;
            for (int i = 0; i < menu->property("count").toInt(); ++i) {
                QQuickItem *r = nullptr;
                QMetaObject::invokeMethod(menu, "itemAt", Q_RETURN_ARG(QQuickItem *, r), Q_ARG(int, i));
                if (r && r->objectName() == QLatin1String("row_waiting")) row = r;
            }
            QVERIFY(row && row->isVisible());
            if (keyboard) {
                QTest::keyClick(m_win, Qt::Key_Down);       // die Zeile unter der Sitzung
                QTRY_VERIFY(row->property("highlighted").toBool());
                QTest::keyClick(m_win, Qt::Key_Return);
            } else {
                shot(row);
            }
            QTRY_VERIFY(!menu->property("visible").toBool());
            QTRY_VERIFY2(terminalHasFocus(), keyboard ? "Tasten" : "Maus");
            afterEcho();
            QVERIFY(terminalHasFocus());
            QCOMPARE(foot->property("activeSid").toInt(), only->id());
        }
        // Zwischen Anzeige und Klick wird die Zahl 0.
        only->requestActivity(QStringLiteral("idle"));
        QTRY_COMPARE(foot->property("waitingCount").toInt(), 0);
        QVERIFY(QMetaObject::invokeMethod(foot, "nextWaitingRequested"));
        afterEcho();
        QCOMPARE(foot->property("activeSid").toInt(), only->id());
        QVERIFY(terminalHasFocus());
    }

    // Kopfleiste, Seitenleiste, Statusleiste, Terminal: über die Befehlssuche oder ein eigenes Kürzel betreten, mit Tab
    // reihum, mit Esc zurück. Im Terminal gehört Tab dem Programm (QTMUX-204).
    void theBarsByKeyboard()
    {
        NEEDS_ACTIVE_WINDOW();
        showWindow(0);
        QTRY_VERIFY(terminalHasFocus());
        QObject *foot = byId(QStringLiteral("statusBar")), *head = byId(QStringLiteral("headerBar"));
        const auto at = [&] { return m_win->activeFocusItem() ? m_win->activeFocusItem()->objectName() : QString(); };
        const auto command = [&](const QString &words) {
            QVERIFY(QMetaObject::invokeMethod(head, "openPalette"));
            typeText(m_win, words);
            QTest::keyClick(m_win, Qt::Key_Return);
        };
        QTRY_VERIFY(prop("announcesRises").toBool() && foot->property("announces").toBool());

        // Tab kommt als Zeichen beim Programm an und verlässt das Terminal nicht.
        qtmux::Session *shell = m_sessions->sessionById(activePaneSid());
        // Auf einer frischen Zeile: Die Marken aus afterEcho früherer Fälle reichen in einem schmalen Terminal bis an
        // den Rand, und dort bräche der Text um (CI-Lauf 51605290799, Windows).
        shell->write("\r");
        QTRY_VERIFY2(shell->screen()->screenText().trimmed().endsWith(QStringLiteral("bereit>")), qPrintable(shell->screen()->screenText()));
        typeText(m_win, QStringLiteral("q"));
        QTest::keyClick(m_win, Qt::Key_Tab);
        QVERIFY(terminalHasFocus());
        typeText(m_win, QStringLiteral("j"));
        QTRY_VERIFY2(QRegularExpression(QStringLiteral("bereit> q {1,8}j")).match(shell->screen()->screenText()).hasMatch(),
                     qPrintable(shell->screen()->screenText()));
        releaseDrafts();

        command(QStringLiteral("Statusleiste mit"));
        QTRY_COMPARE(at(), QStringLiteral("sfSession"));                 // keine Meldung
        QTest::keyClick(m_win, Qt::Key_Escape);
        QTRY_VERIFY(terminalHasFocus());
        command(QStringLiteral("Kopfleiste mit"));
        QTRY_COMPARE(at(), QStringLiteral("tbNew"));
        QStringList round;
        const auto step = [&](Qt::Key k, Qt::KeyboardModifiers m) {
            QTest::keyClick(m_win, k, m);
            afterEcho();                                                  // focusActivePane wartet einen Durchlauf
            round << (terminalHasFocus() ? QStringLiteral("Terminal") : at());
        };
        for (int i = 0; i < 3; ++i) step(Qt::Key_Tab, {});
        QCOMPARE(round, (QStringList{"sidebarNavigator", "sfSession", "Terminal"}));
        round.clear();
        QVERIFY(QMetaObject::invokeMethod(m_win, "enterStation", Q_ARG(QVariant, QStringLiteral("status"))));
        for (int i = 0; i < 3; ++i) step(Qt::Key_Backtab, Qt::ShiftModifier);
        QCOMPARE(round, (QStringList{"sidebarNavigator", "tbNew", "Terminal"}));

        // Pfeile neben „Neue Session“, in der Seitenleiste und oben: Enter und Leertaste öffnen die Liste, und dasselbe
        // Loslassen wählt nicht schon ihre erste Zeile.
        QObject *types = byId(QStringLiteral("typeMenu"));
        const int sessions = m_sessions->count();
        for (const char *station : {"sidebar", "header"})
            for (const Qt::Key k : {Qt::Key_Return, Qt::Key_Space}) {
                QVERIFY(QMetaObject::invokeMethod(m_win, "enterStation", Q_ARG(QVariant, QString::fromLatin1(station))));
                if (qstrcmp(station, "sidebar") == 0) { QTest::keyClick(m_win, Qt::Key_End); QTest::keyClick(m_win, Qt::Key_Down); }
                QTest::keyClick(m_win, Qt::Key_Right);
                QTest::keyClick(m_win, k);
                QTRY_VERIFY2(types->property("opened").toBool(), station);
                afterEcho();
                QVERIFY2(types->property("opened").toBool() && m_sessions->count() == sessions, station);
                QTest::keyClick(m_win, Qt::Key_Escape);
                QTRY_VERIFY(!types->property("visible").toBool());
                QTest::keyClick(m_win, Qt::Key_Escape);                   // eine Ebene je Esc
                QTRY_VERIFY(terminalHasFocus());
            }

        // Ein eigenes Kürzel; ab Werk gibt es keins.
        auto *keys = qtmux::HotkeyRegistry::instance();
        for (const auto &[action, name] : std::initializer_list<std::pair<const char *, const char *>>{{"actHeaderBarKeys", "tbNew"}, {"actStatusBarKeys", "sfSession"}}) {
            const QString id = QString::fromLatin1(action);
            QCOMPARE(keys->sequence(id), QString());
            keys->setBinding(id, QStringLiteral("Ctrl+Alt+Shift+K"));
            const auto off = qScopeGuard([&] { keys->setBinding(id, QString()); });
            QTest::keySequence(m_win, binding(id));
            QTRY_COMPARE(at(), QString::fromLatin1(name));
            QTest::keyClick(m_win, Qt::Key_Escape);
            QTRY_VERIFY(terminalHasFocus());
        }

        // Bei offener Übersicht: dieselben Wege ohne die Seitenleiste, und nichts kommt im verdeckten Terminal an.
        openOverview();
        const QString before = snapshot();
        command(QStringLiteral("Kopfleiste mit"));
        QTRY_COMPARE(at(), QStringLiteral("tbNew"));
        typeText(m_win, QStringLiteral("xyz"));
        QTest::keyClick(m_win, Qt::Key_Right);
        QCOMPARE(at(), QStringLiteral("tbType"));
        QTest::keyClick(m_win, Qt::Key_Tab);
        QTRY_COMPARE(at(), QStringLiteral("sfSession"));
        typeText(m_win, QStringLiteral("xyz"));
        QTest::keyClick(m_win, Qt::Key_End);
        QTest::keyClick(m_win, Qt::Key_Return);                          // das Mehr-Menü, und zurück auf seinen Knopf
        QObject *menu = foot->property("menu").value<QObject *>();
        QTRY_VERIFY(menu->property("opened").toBool());
        QTest::keyClick(m_win, Qt::Key_Escape);
        QTRY_VERIFY(!menu->property("visible").toBool());
        QTRY_COMPARE(at(), QStringLiteral("sfMore"));
        QTest::keyClick(m_win, Qt::Key_Tab);
        QTRY_VERIFY(overviewHasFocus());
        afterEcho();
        QCOMPARE(snapshot(), before);
        call("toggleOverview");
        QTRY_VERIFY(!overviewOpen());
        QTRY_VERIFY(terminalHasFocus());

        // Ausgeblendet ist die Statusleiste keine Station; der Befehl in der Suche blendet sie ein.
        m_win->setProperty("statusBarVisible", false);
        QVERIFY(QMetaObject::invokeMethod(m_win, "enterStation", Q_ARG(QVariant, QStringLiteral("sidebar"))));
        round.clear();
        step(Qt::Key_Tab, {});
        QCOMPARE(round, QStringList{"Terminal"});
        command(QStringLiteral("Statusleiste mit"));
        QTRY_COMPARE(at(), QStringLiteral("sfSession"));
        QVERIFY(prop("statusBarVisible").toBool());
        QTest::keyClick(m_win, Qt::Key_Escape);
        QTRY_VERIFY(terminalHasFocus());
    }

    // Wo der Fokus zwischen Drücken und Loslassen wandert (QTMUX-204): mit Ereignisschleife dazwischen und gehaltener Taste.
    void barStation(const char *name, const QString &at)   // betreten und bis `at` gehen
    {
        QVERIFY(QMetaObject::invokeMethod(m_win, "enterStation", Q_ARG(QVariant, QString::fromLatin1(name))));
        QObject *side = byId(QStringLiteral("sidebar"));
        const bool bar = qstrcmp(name, "sidebar") != 0;
        const auto here = [&] { return bar ? (m_win->activeFocusItem() ? m_win->activeFocusItem()->objectName() : QString()) : side->property("navKey").toString(); };
        QTest::keyClick(m_win, Qt::Key_Home);
        for (int i = 0; i < 40 && here() != at; ++i) QTest::keyClick(m_win, bar || here() == u"b:new" ? Qt::Key_Right : Qt::Key_Down);
        QCOMPARE(here(), at);
    }
    void holdKey(Qt::Key k, int repeats)
    {
        const auto spin = [] { for (int i = 0; i < 3; ++i) QCoreApplication::processEvents(); };
        QTest::keyPress(m_win, k);
        spin();
        for (int i = 0; i < repeats; ++i) {
            QKeyEvent up(QEvent::KeyRelease, k, {}, QStringLiteral("\r"), true), down(QEvent::KeyPress, k, {}, QStringLiteral("\r"), true);
            QCoreApplication::sendEvent(m_win, &up);
            QCoreApplication::sendEvent(m_win, &down);
            spin();
        }
        QTest::keyRelease(m_win, k);
        spin();
    }
    // Der Helfer selbst: Wird das Terminal zwischen Zählen und Echo schmaler, kommt er trotzdem durch.
    void echoOutlivesANarrowerPane()
    {
        const QSize was = m_win->size();
        const auto back = qScopeGuard([&] { m_beforeMark = {}; m_win->resize(was); });
        m_win->resize(1600, 800);
        showWindow(0);
        qtmux::Session *s = sessionOfWindow(0);
        const auto cols = [&] { return s->screen()->cols(); };
        QTRY_VERIFY(cols() > 60);
        afterEcho();
        s->write(QByteArray("~^").repeated(30));       // länger als die schmale Zeile
        afterEcho();
        const int wide = cols();
        bool ran = false;
        m_beforeMark = [&] {
            m_win->resize(420, 800);
            ran = QTest::qWaitFor([&] { return cols() < wide; }, 5000);
        };
        afterEcho();
        QVERIFY(ran && cols() < 60);
    }
    // Weicht ein Halt, während ein Dialog oder Menü offen ist, bleibt die Tastatur dort, ohne Umweg. Ist er zu, steht sie
    // an einem sichtbaren Ort (QTMUX-204). ⚠️ `way == {}` ist der einzige Beleg, dass bei offenem Dialog kein Halt als
    // gehalten gilt (`BarStation.held`): Der Fall muss unter macOS oder Linux als bestanden im Log stehen, nicht als SKIP.
    void aStopGivesWayBehindADialog_data()
    {
        QTest::addColumn<QString>("station");
        QTest::addColumn<QString>("stop");
        QTest::addColumn<int>("key");
        QTest::newRow("Dialog, oben") << "header" << "tbSsh" << int(Qt::Key_Return);
        QTest::newRow("Dialog, unten") << "status" << "sfMcp" << 0;          // 0 = von anderswo geöffnet
        QTest::newRow("Menü, oben") << "header" << "tbSplitH" << 1;
        QTest::newRow("Menü, unten") << "status" << "sfMcp" << 1;             // 1 = ein Menü, von anderswo geöffnet
    }
    void aStopGivesWayBehindADialog()
    {
        NEEDS_ACTIVE_WINDOW();
        QFETCH(QString, station);
        QFETCH(QString, stop);
        QFETCH(int, key);
        const QSize was = m_win->size();
        const auto back = qScopeGuard([&] { m_win->resize(was); });
        m_win->resize(1600, 800);
        showWindow(0);
        afterEcho();
        QTRY_VERIFY(terminalHasFocus());
        barStation(station.toLatin1().constData(), stop);
        if (QTest::currentTestFailed()) return;
        QQuickItem *it = m_win->activeFocusItem();
        QObject *popup = byId(key == 1 ? QStringLiteral("typeMenu") : QStringLiteral("sshDialog"));
        if (key > 1) QTest::keyClick(m_win, Qt::Key(key));
        else QVERIFY(QMetaObject::invokeMethod(popup, "open"));
        QTRY_VERIFY(popup->property("opened").toBool());
        const auto inPopup = [&] {
            for (QQuickItem *i = m_win->activeFocusItem(); i; i = i->parentItem()) if (i->inherits("QQuickPopupItem")) return true;
            return false;
        };
        QTRY_VERIFY(inPopup());
        afterEcho();
        QPointer<QQuickItem> held = m_win->activeFocusItem();
        QStringList way;
        const auto listen = connect(m_win, &QQuickWindow::activeFocusItemChanged, this, [&] {
            QQuickItem *f = m_win->activeFocusItem();
            way << (f ? QLatin1String(f->metaObject()->className()) + u':' + f->objectName() : QStringLiteral("nichts"));
        });
        m_win->resize(420, 800);
        QTRY_VERIFY(!it->isVisible());
        afterEcho();
        disconnect(listen);
        QCOMPARE(way, QStringList{});
        QVERIFY(inPopup() && m_win->activeFocusItem() == held);
        QTest::keyClick(m_win, Qt::Key_Escape);
        QTRY_VERIFY(!inPopup());
        afterEcho();
        QQuickItem *now = m_win->activeFocusItem();
        qInfo().noquote() << "Nach dem Schließen:" << (now ? QLatin1String(now->metaObject()->className()) + u':' + now->objectName() : QStringLiteral("nichts"));
        QVERIFY2(terminalHasFocus() || (now && now->isVisible() && now->isEnabled()
                 && QStringList({"tbMore", "sfMore"}).contains(now->objectName())), qPrintable(now ? now->objectName() : QString()));
        call("focusActivePane");
        QTRY_VERIFY(terminalHasFocus());
    }

    void heldKeysAndTheBars_data()
    {
        QTest::addColumn<QString>("what");
        for (const char *w : {"Suche", "Neu oben", "Neu links", "Kachel", "Kachel, Fenster", "Typ-Menü", "Übersicht", "Klappen", "Kürzel"}) QTest::newRow(w) << QString::fromUtf8(w);
    }
    void heldKeysAndTheBars()
    {
        NEEDS_ACTIVE_WINDOW();
        QFETCH(QString, what);
        showWindow(0);
        afterEcho();                        // focusActivePane wartet einen Durchlauf und nähme der Leiste sonst die Tastatur
        QTRY_VERIFY(terminalHasFocus());
        const auto at = [&] { return m_win->activeFocusItem() ? m_win->activeFocusItem()->objectName() : QString(); };
        QObject *side = byId(QStringLiteral("sidebar")), *types = byId(QStringLiteral("typeMenu"));
        const int windows = m_windows->count();
        const auto prompts = [](qtmux::Session *s) { return s->screen()->screenText().count(QStringLiteral("bereit>")); };

        if (what == u"Suche") {             // Enter in der Suche, gehalten; das Loslassen landet in der Leiste
            for (const auto &[words, first] : std::initializer_list<std::pair<const char *, const char *>>{
                     {"Kopfleiste mit", "tbNew"}, {"Statusleiste mit", "sfSession"}, {"Seitenleiste mit", "sidebarNavigator"}}) {
                QVERIFY(QMetaObject::invokeMethod(byId(QStringLiteral("headerBar")), "openPalette"));
                typeText(m_win, QString::fromLatin1(words));
                holdKey(Qt::Key_Return, 3);
                QTRY_COMPARE(at(), QString::fromLatin1(first));
                afterEcho();
                QCOMPARE(at(), QString::fromLatin1(first));
                QCOMPARE(m_windows->count(), windows);
            }
            // Hängengeblieben: Enter auf „Neue Session“ gedrückt, mit Esc fort, im Terminal losgelassen.
            barStation("header", QStringLiteral("tbNew"));
            if (QTest::currentTestFailed()) return;
            QTest::keyPress(m_win, Qt::Key_Return);
            QTest::keyClick(m_win, Qt::Key_Escape);
            QTRY_VERIFY(terminalHasFocus());
            QTest::keyRelease(m_win, Qt::Key_Return);
            QVERIFY(QMetaObject::invokeMethod(byId(QStringLiteral("headerBar")), "openPalette"));
            typeText(m_win, QStringLiteral("Kopfleiste mit"));
            holdKey(Qt::Key_Return, 0);
            afterEcho();
            QCOMPARE(at(), QStringLiteral("tbNew"));
            QCOMPARE(m_windows->count(), windows);
        } else if (what.startsWith(u"Neu")) {   // gehaltenes Enter: genau eine Sitzung, und in ihr kommt nichts an
            for (const Qt::Key k : {Qt::Key_Return, Qt::Key_Space}) {
                const int n = m_windows->count();
                if (what == u"Neu oben") barStation("header", QStringLiteral("tbNew"));
                else barStation("sidebar", QStringLiteral("b:new"));
                if (QTest::currentTestFailed()) return;
                holdKey(k, 5);
                QTRY_COMPARE(m_windows->count(), n + 1);
                qtmux::Session *fresh = sessionOfWindow(n);
                QTRY_VERIFY(fresh && prompts(fresh) > 0);
                QTRY_VERIFY(terminalHasFocus());
                afterEcho();
                QCOMPARE(m_windows->count(), n + 1);
                QCOMPARE(prompts(fresh), 1);
                QVERIFY(!fresh->ownerTyping());
                QVERIFY(QMetaObject::invokeMethod(m_win, "closeWindowRow", Q_ARG(QVariant, n)));
                QTRY_COMPARE(m_windows->count(), n);
                dropClosedTiles();
                showWindow(0);
                afterEcho();
                QTRY_VERIFY(terminalHasFocus());
            }
        } else if (what == u"Kachel") {
            qtmux::Session *s = m_sessions->sessionById(activePaneSid());
            const auto before = prompts(s);
            barStation("sidebar", QStringLiteral("w:%1").arg(m_windows->windows().at(0)->id()));
            if (QTest::currentTestFailed()) return;
            holdKey(Qt::Key_Return, 5);
            QTRY_VERIFY(terminalHasFocus());
            afterEcho();
            QCOMPARE(prompts(s), before);
        } else if (what == u"Kachel, Fenster") {     // gedrückt, ein anderes Fenster und zurück: Das Loslassen gehört nicht dazu
            QVERIFY(QMetaObject::invokeMethod(m_win, "openWindowWithSession", Q_ARG(QVariant, m_sessions->createShellSession({}, m_shell)),
                                              Q_ARG(QVariant, QVariant()), Q_ARG(QVariant, false)));
            QTRY_COMPARE(m_windows->count(), windows + 1);
            showWindow(0);
            afterEcho();
            QTRY_VERIFY(terminalHasFocus());
            barStation("sidebar", QStringLiteral("w:%1").arg(m_windows->windows().at(windows)->id()));
            if (QTest::currentTestFailed()) return;
            QTest::keyPress(m_win, Qt::Key_Return);
            {
                QWindow other;
                other.resize(50, 50);
                other.show();
                other.requestActivate();
                if (!QTest::qWaitFor([&] { return !m_win->isActive(); }, 3000)) QSKIP("Das Fenster gibt die Tastatur hier nicht ab.");
            }
            focusMainWindow();
            NEEDS_ACTIVE_WINDOW();
            QTRY_COMPARE(at(), QStringLiteral("sidebarNavigator"));
            QTest::keyRelease(m_win, Qt::Key_Return);
            afterEcho();
            QCOMPARE(m_windows->activeRow(), 0);
            QVERIFY(QMetaObject::invokeMethod(m_win, "closeWindowRow", Q_ARG(QVariant, windows)));
            QTRY_COMPARE(m_windows->count(), windows);
            dropClosedTiles();
        } else if (what == u"Typ-Menü") {   // Esc schließt genau eine Ebene
            for (const char *station : {"header", "sidebar"}) {
                const bool top = qstrcmp(station, "header") == 0;
                for (const Qt::Key k : {Qt::Key_Return, Qt::Key_Space}) {
                    barStation(station, top ? QStringLiteral("tbType") : QStringLiteral("b:type"));
                    if (QTest::currentTestFailed()) return;
                    holdKey(k, 2);
                    QTRY_VERIFY2(types->property("opened").toBool(), station);
                    QTest::keyClick(m_win, Qt::Key_Escape);
                    QTRY_VERIFY(!types->property("visible").toBool());
                    afterEcho();
                    QCOMPARE(at(), top ? QStringLiteral("tbType") : QStringLiteral("sidebarNavigator"));
                    if (!top) QCOMPARE(side->property("navKey").toString(), QStringLiteral("b:type"));
                    QTest::keyClick(m_win, Qt::Key_Escape);
                    QTRY_VERIFY(terminalHasFocus());
                }
            }
            // Mit der Maus geöffnet: danach das Terminal.
            for (QQuickItem *b : {child("tbType"), child("sidebarTypeButton")}) {
                QVERIFY(b);
                QTest::mouseClick(m_win, Qt::LeftButton, {}, sceneCenter(b));
                QTRY_VERIFY(types->property("opened").toBool());
                QTest::keyClick(m_win, Qt::Key_Escape);
                QTRY_VERIFY(!types->property("visible").toBool());
                QTRY_VERIFY(terminalHasFocus());
            }
        } else if (what == u"Übersicht") {  // der Halt wird mit dem Öffnen gesperrt
            for (const char *stop : {"tbSplitH", "tbBroadcast", "tbCloseSession"}) {
                barStation("header", QString::fromLatin1(stop));
                if (QTest::currentTestFailed()) return;
                const QString before = snapshot();
                QTest::keySequence(m_win, binding(QStringLiteral("actOverview")));
                QTRY_VERIFY(overviewItem());
                afterEcho();
                qInfo().noquote() << "Tastatur nach dem Öffnen:" << stop << "→" << (overviewHasFocus() ? QStringLiteral("Übersicht") : at());
                QVERIFY2(overviewHasFocus() || at().startsWith(QLatin1String("tb")), qPrintable(at()));
                QTest::keyClick(m_win, Qt::Key_Left);
                QVERIFY2(overviewHasFocus() || at().startsWith(QLatin1String("tb")), qPrintable(at()));
                if (!overviewHasFocus()) QTest::keyClick(m_win, Qt::Key_Escape);
                QTRY_VERIFY(overviewHasFocus());
                afterEcho();
                QCOMPARE(snapshot(), before);
                closeOverview();
                afterEcho();
                QTRY_VERIFY(terminalHasFocus());
            }
        } else if (what == u"Klappen") {    // `openMenu` nennt nur ein Menü, das gerade aus der Seitenleiste offen ist
            barStation("sidebar", QStringLiteral("b:type"));
            if (QTest::currentTestFailed()) return;
            QTest::keyClick(m_win, Qt::Key_Return);
            QTRY_VERIFY(types->property("opened").toBool());
            QVERIFY(side->property("openMenu").value<QObject *>() == types);
            QTest::keyClick(m_win, Qt::Key_Escape);
            QTRY_VERIFY(!types->property("visible").toBool());
            QVERIFY(!side->property("openMenu").value<QObject *>());
            barStation("header", QStringLiteral("tbType"));
            if (QTest::currentTestFailed()) return;
            QTest::keyClick(m_win, Qt::Key_Return);
            QTRY_VERIFY(types->property("opened").toBool());
            for (int i = 0; i < 2; ++i) { call("toggleSidebar"); afterEcho(); QVERIFY(types->property("opened").toBool()); }
            QTest::keyClick(m_win, Qt::Key_Escape);
            QTRY_VERIFY(!types->property("visible").toBool());
        } else {                            // auch das Kürzel blendet die Statusleiste ein
            auto *keys = qtmux::HotkeyRegistry::instance();
            const QString id = QStringLiteral("actStatusBarKeys");
            keys->setBinding(id, QStringLiteral("Ctrl+Alt+Shift+K"));
            const auto off = qScopeGuard([&] { keys->setBinding(id, QString()); m_win->setProperty("statusBarVisible", true); });
            m_win->setProperty("statusBarVisible", false);
            QTest::keySequence(m_win, binding(id));
            QTRY_COMPARE(at(), QStringLiteral("sfSession"));
            QVERIFY(prop("statusBarVisible").toBool());
        }
        call("focusActivePane");
        QTRY_VERIFY(terminalHasFocus());
    }

    // Der Durchgang von breit nach schmal und zurück: Beide Leisten weichen und kommen wieder (QTMUX-204).
    void bothBarsGiveWayAndComeBack()
    {
        NEEDS_ACTIVE_WINDOW();
        const QSize was = m_win->size(), least = m_win->minimumSize();
        const auto back = qScopeGuard([&] { m_win->setMinimumSize(least); m_win->resize(was); });
        m_win->setMinimumSize(QSize(400, 400));     // so schmal wird es sonst nur auf einem kleinen Bildschirm
        showWindow(0);
        QObject *foot = byId(QStringLiteral("statusBar")), *head = byId(QStringLiteral("headerBar"));
        const auto look = [&](int width) {
            m_win->resize(width, 620);
            (void)QTest::qWaitFor([&] { return foot->property("width").toInt() == width && head->property("width").toInt() == width; });
            (void)sceneStill(m_win);
            QStringList out;
            QList<QQuickItem *> all;
            allItems(qobject_cast<QQuickItem *>(foot), all);
            allItems(qobject_cast<QQuickItem *>(head), all);
            for (QQuickItem *i : std::as_const(all)) {
                const QString n = i->objectName();
                if (!i->isVisible() || i->width() <= 0 || !(n.startsWith(u"sf") || n.startsWith(u"tb"))) continue;
                out << n;
                const QRectF r = i->mapRectToScene(QRectF(0, 0, i->width(), i->height()));
                if (r.left() < -0.5 || r.right() > width + 0.5) out << QStringLiteral("RAGT HINAUS: %1 bei %2").arg(n).arg(width);
            }
            return out;
        };
        const QStringList wide = look(1400);
        QVERIFY(wide.contains(QStringLiteral("sfDesign")) && !wide.contains(QStringLiteral("tbMore")));
        for (const int w : {1100, 900, 720, 560, 440, 560, 720, 900, 1100}) {
            const QStringList now = look(w);
            QVERIFY2(now.filter(QStringLiteral("RAGT")).isEmpty(), qPrintable(now.filter(QStringLiteral("RAGT")).join(u' ')));
            if (w > 440) continue;
            QVERIFY(now.contains(QStringLiteral("tbMore")) && now.contains(QStringLiteral("sfMore")) && !now.contains(QStringLiteral("sfDesign")));
            for (QObject *bar : {foot, head}) {
                QObject *menu = bar->property("menu").value<QObject *>();
                QTest::mouseClick(m_win, Qt::LeftButton, {}, sceneCenter(bar == foot ? barField("sfMore") : child("tbMore")));
                QTRY_VERIFY(menu->property("opened").toBool());
                QTest::keyClick(m_win, Qt::Key_Escape);
                QTRY_VERIFY(!menu->property("visible").toBool());
                QTRY_VERIFY(terminalHasFocus());
            }
        }
        QCOMPARE(look(1400), wide);
    }

    static QObject *entryOf(QObject *menu, const QString &text)
    {
        for (int i = 0; i < menu->property("count").toInt(); ++i) {
            QQuickItem *e = nullptr;
            QMetaObject::invokeMethod(menu, "itemAt", Q_RETURN_ARG(QQuickItem *, e), Q_ARG(int, i));
            if (e && e->property("text").toString() == text) return e;
        }
        return nullptr;
    }
    // Ein Kontextmenü nennt das eingestellte Kürzel, und nur, wo es gerade dasselbe täte (QTMUX-228).
    void contextMenusNameTheirShortcut()
    {
        auto *app = m_engine->singletonInstance<qtmux::AppController *>("QTmux", "App");
        auto *keys = qtmux::HotkeyRegistry::instance();
        const QStringList ids{QStringLiteral("actCloseSession"), QStringLiteral("actOverview"), QStringLiteral("actSplitH"),
                              QStringLiteral("actSplitV"), QStringLiteral("actClosePane")};
        const auto back = qScopeGuard([&] { for (const QString &id : ids) keys->reset(id); closeOverview(); });
        const auto shown = [](QObject *menu, const char *text) {
            QObject *e = entryOf(menu, QString::fromUtf8(text));
            return e ? e->property("shortcutText").toString() : QStringLiteral("fehlt");
        };
        const auto set = [&](const QString &id) { return app->shortcutText(keys->sequence(id)); };

        // Zwei eigene Fenster: das vordere mit einem Pane, dahinter eines, das nicht vorn ist.
        const int first = m_windows->count();
        QVERIFY(addWindow() && addWindow());
        showWindow(first + 1);
        const int front = m_windows->windows().at(first + 1)->id(), behind = m_windows->windows().at(first)->id();
        QTRY_COMPARE(prop("activeWindowId").toInt(), front);
        QTRY_VERIFY(tileOf(front) && tileOf(behind));
        QCOMPARE(prop("paneCount").toInt(), 1);

        QObject *menu = windowMenu();
        const char *close = "Fenster schließen";
        const auto on = [&](int window) {
            QMetaObject::invokeMethod(byId(QStringLiteral("sidebar")), "windowContextMenuRequested", Q_ARG(QVariant, QVariant::fromValue(tileOf(window))));
            const bool open = QTest::qWaitFor([&] { return menu->property("opened").toBool(); });
            const QString got = open && menu->property("windowId").toInt() == window ? shown(menu, close) : QStringLiteral("nicht offen");
            return got;
        };
        const auto shut = [](QObject *m) {
            QMetaObject::invokeMethod(m, "close");
            return QTest::qWaitFor([&] { return !m->property("visible").toBool(); });
        };
        QVERIFY(!set(ids[0]).isEmpty());
        QCOMPARE(on(front), set(ids[0]));
        // Die Einstellung ändert sich, während das Menü offen ist.
        const QString old = set(ids[0]);
        keys->setBinding(ids[0], QStringLiteral("Ctrl+Alt+J"));
        QVERIFY(set(ids[0]) != old);
        QCOMPARE(shown(menu, close), set(ids[0]));
        // Kein anderer Eintrag trägt eines.
        for (int i = 0; i < menu->property("count").toInt(); ++i) {
            QQuickItem *e = nullptr;
            QMetaObject::invokeMethod(menu, "itemAt", Q_RETURN_ARG(QQuickItem *, e), Q_ARG(int, i));
            if (e->property("text").toString() != QString::fromUtf8(close)) QCOMPARE(e->property("shortcutText").toString(), QString());
        }
        QVERIFY(shut(menu));
        QCOMPARE(on(behind), QString());                          // das Kürzel schlösse das vordere
        QVERIFY(shut(menu));
        // Bei zwei Panes schlösse es nur eines, bei offener Übersicht diese.
        QVERIFY(QMetaObject::invokeMethod(m_win, "splitPane", Q_ARG(QVariant, int(Qt::Horizontal)), Q_ARG(QVariant, true)));
        QTRY_COMPARE(prop("paneCount").toInt(), 2);
        QCOMPARE(on(front), QString());
        QVERIFY(shut(menu));
        call("closePane");
        QTRY_COMPARE(prop("paneCount").toInt(), 1);
        QCOMPARE(on(front), set(ids[0]));
        QVERIFY(shut(menu));
        openOverview();
        QCOMPARE(on(front), QString());
        QVERIFY(shut(menu));
        closeOverview();

        // „Übersicht öffnen“ am Projektkopf: solange sie zu ist.
        QObject *node = byId(QStringLiteral("nodeMenu"));
        QVERIFY(node);
        const char *open = "Übersicht öffnen";
        QCOMPARE(shown(node, open), set(ids[1]));
        keys->setBinding(ids[1], QStringLiteral("Ctrl+Alt+K"));
        QCOMPARE(shown(node, open), app->shortcutText(QStringLiteral("Ctrl+Alt+K")));
        openOverview();
        QCOMPARE(shown(node, open), QString());
        closeOverview();
        QCOMPARE(shown(node, open), set(ids[1]));

        // Das Menü im Terminal: dasselbe wie in der Menüleiste, Kopieren und Einfügen wie unter „Bearbeiten“.
        QObject *term = byId(QStringLiteral("termContextMenu"));
#ifdef Q_OS_MACOS
        const QString copy = app->shortcutText(int(QKeySequence::Copy)), paste = app->shortcutText(int(QKeySequence::Paste));
#else
        const QString copy = app->shortcutText(QStringLiteral("Ctrl+C")), paste = app->shortcutText(QStringLiteral("Ctrl+V"));
#endif
        QVERIFY(!copy.isEmpty() && !paste.isEmpty());
        QCOMPARE(shown(term, "Kopieren"), copy);
        QCOMPARE(shown(term, "Einfügen"), paste);
        for (const auto &[id, text] : {std::pair{ids[2], "Nebeneinander teilen"}, {ids[3], "Untereinander teilen"}, {ids[4], "Pane schließen"}}) {
            QCOMPARE(shown(term, text), set(id));
            keys->setBinding(id, QStringLiteral("Ctrl+Alt+L"));
            QCOMPARE(shown(term, text), app->shortcutText(QStringLiteral("Ctrl+Alt+L")));
            keys->reset(id);
        }
        QCOMPARE(shown(term, "Link kopieren"), QString());
        for (int row : {first + 1, first}) QVERIFY(QMetaObject::invokeMethod(m_win, "closeWindowRow", Q_ARG(QVariant, row)));
        QTRY_COMPARE(m_windows->count(), first);
        dropClosedTiles();
    }

    // Bildreihe der Kontextmenüs, nur mit QTMUX_MENU_SHOT_DIR: jedes Menü hell und dunkel, in beiden Sprachen, im breiten und im schmalen Fenster.
    void menuPictures()
    {
        const QString dir = qEnvironmentVariable("QTMUX_MENU_SHOT_DIR");
        if (dir.isEmpty()) QSKIP("nur mit QTMUX_MENU_SHOT_DIR");
        QVERIFY(QDir().mkpath(dir));
        auto *app = m_engine->singletonInstance<qtmux::AppController *>("QTmux", "App");
        auto *theme = m_engine->singletonInstance<qtmux::Theme *>("QTmux", "Theme");
        QTranslator en;
        QVERIFY(en.load(QStringLiteral(QTMUX_EN_QM)));
        const int row = m_windows->count();
        QVERIFY(addWindow());
        showWindow(row);
        const int front = m_windows->windows().at(row)->id();
        QTRY_VERIFY(tileOf(front));
        m_win->setMinimumSize(QSize(400, 400));
        const int behind = m_windows->windows().at(0)->id();
        QObject *side = byId(QStringLiteral("sidebar")), *group = byId(QStringLiteral("groupMenu")), *node = byId(QStringLiteral("nodeMenu")),
                *term = byId(QStringLiteral("termContextMenu"));
        for (const int step : {0, 1, 2, 3, 4, 5, 6, 7}) {
                const bool english = step & 1, dark = step & 2, narrow = step & 4;
                m_win->resize(narrow ? 440 : 1100, 900);
                app->setProperty("language", english ? QStringLiteral("en") : QStringLiteral("de"));
                QCoreApplication::removeTranslator(&en);
                if (english) QCoreApplication::installTranslator(&en);
                m_engine->retranslate();
                theme->setMode(dark ? qtmux::Theme::Dark : qtmux::Theme::Light);
                const auto shoot = [&](QObject *menu, const char *name) {
                    QTRY_VERIFY(menu->property("opened").toBool());
                    QVERIFY(sceneStill(m_win));
                    auto *body = menu->property("background").value<QQuickItem *>();
                    const QRectF r = body->mapRectToScene(QRectF(0, 0, body->width(), body->height()));
                    const QImage img = m_win->grabWindow();
                    const qreal k = img.devicePixelRatio();
                    QVERIFY(img.copy(QRectF(r.x() * k, r.y() * k, r.width() * k, r.height() * k).toAlignedRect())
                                .save(QStringLiteral("%1/%2-%3-%4%5.png").arg(dir, QLatin1String(name), QLatin1String(english ? "en" : "de"), QLatin1String(dark ? "dunkel" : "hell"), QLatin1String(narrow ? "-schmal" : ""))));
                    QVERIFY(QMetaObject::invokeMethod(menu, "close"));
                    QTRY_VERIFY(!menu->property("visible").toBool());
                };
                for (const bool active : {true, false}) {
                    QMetaObject::invokeMethod(side, "windowContextMenuRequested", Q_ARG(QVariant, QVariant::fromValue(tileOf(active ? front : behind))));
                    shoot(windowMenu(), active ? "fenster-vorn" : "fenster-hinten");
                }
                for (const char *kind : {"project", "family"}) {
                    node->setProperty("inOverview", false);
                    node->setProperty("kind", QString::fromLatin1(kind));
                    QVERIFY(QMetaObject::invokeMethod(node, "popup"));
                    shoot(node, kind);
                }
                QVERIFY(QMetaObject::invokeMethod(group, "popup"));
                shoot(group, "gruppe");
                term->setProperty("linkTarget", QStringLiteral("https://example.com"));
                QVERIFY(QMetaObject::invokeMethod(term, "popup"));
                shoot(term, "terminal");
                term->setProperty("linkTarget", QString());
            }
    }

    // Der Knopf „Übersicht“ (QTMUX-226): Er folgt ihr auf jedem Weg, auf und zu, und schaltet sie selbst um.
    void theOverviewButtonFollowsEveryWay()
    {
        NEEDS_ACTIVE_WINDOW();
        QVERIFY(!overviewOpen());
        auto *btn = child("tbOverview");
        QVERIFY(btn && btn->isVisible());
        call("focusActivePane");
        QTRY_VERIFY(terminalHasFocus());
        const auto is = [&](bool open) { return overviewOpen() == open && btn->property("active").toBool() == open; };
        const auto click = [&] { QTest::mouseClick(m_win, Qt::LeftButton, {}, btn->mapToScene(QPointF(btn->width() / 2, btn->height() / 2)).toPoint()); };
        const auto trigger = [&] { QVERIFY(QMetaObject::invokeMethod(byId(QStringLiteral("actOverview")), "trigger")); };   // Kürzel und Menü
        const auto palette = [&](const QString &text) {
            QQmlExpression run(qmlContext(m_win), m_win, QStringLiteral("(function(t) { const c = paletteCommands().find(e => e.title === t); if (!c) return false; c.run(); return true })(\"%1\")").arg(text));
            QVERIFY(run.evaluate().toBool());
        };
        const auto esc = [&] { sendKey(Qt::Key_Escape); };
        const auto keyboard = [&] {
            btn->forceActiveFocus(Qt::TabFocusReason);
            QTRY_COMPARE(m_win->activeFocusItem(), btn);
            sendKey(Qt::Key_Return);
        };
        const QList<std::function<void()>> opens{click, trigger, [&] { palette(QStringLiteral("Übersicht")); }, keyboard};
        const QList<std::function<void()>> closes{click, trigger, [&] { palette(QStringLiteral("Übersicht schließen")); }, esc, keyboard};
        for (int o = 0; o < opens.size(); ++o)
            for (int c = 0; c < closes.size(); ++c) {
                opens.at(o)();
                QTRY_VERIFY2(is(true), qPrintable(QStringLiteral("auf %1").arg(o)));
                if (c == 3) { call("focusOverview"); QTRY_VERIFY(isInside(m_win->activeFocusItem(), overviewItem())); }
                closes.at(c)();
                QTRY_VERIFY2(is(false), qPrintable(QStringLiteral("auf %1, zu %2").arg(o).arg(c)));
                QTRY_VERIFY2(terminalHasFocus(), qPrintable(QStringLiteral("auf %1, zu %2").arg(o).arg(c)));
            }
        // Der Tooltip nennt das eingestellte Kürzel, auch nach einer Änderung.
        auto *keys = qtmux::HotkeyRegistry::instance();
        const QString id = QStringLiteral("actOverview"), before = keys->sequence(id);
        const auto back = qScopeGuard([&] { keys->reset(id); });
        auto *app = m_engine->singletonInstance<qtmux::AppController *>("QTmux", "App");
        for (const QString &k : {before, QStringLiteral("Ctrl+Alt+J")}) {
            keys->setBinding(id, k);
            QTRY_COMPARE(btn->property("tip").toString(), QStringLiteral("Übersicht öffnen (%1)").arg(app->shortcutText(k)));
        }
    }

    // Bildreihe der Kopfleiste für die Abnahme, nur mit QTMUX_HEADER_SHOT_DIR: vier Breiten, beide Sprachen, beide
    // Designs, je ruhig und voll, dazu Mehr-Menü und aufgeklapptes Suchfeld. Den Update-Hinweis zeigt das Bildziel qtmux-bilder.
    void headerPictures()
    {
        const QString dir = qEnvironmentVariable("QTMUX_HEADER_SHOT_DIR");
        if (dir.isEmpty()) QSKIP("nur mit QTMUX_HEADER_SHOT_DIR");
        QVERIFY(QDir().mkpath(dir));
        auto *app = m_engine->singletonInstance<qtmux::AppController *>("QTmux", "App");
        auto *theme = m_engine->singletonInstance<qtmux::Theme *>("QTmux", "Theme");
        QTranslator en;
        QVERIFY(en.load(QStringLiteral(QTMUX_EN_QM)));
        QObject *head = byId(QStringLiteral("headerBar"));
        QObject *menu = head->property("menu").value<QObject *>();
        m_win->setMinimumSize(QSize(400, 400));   // schmaler als sonst erlaubt: so klein ist nur ein kleiner Bildschirm
        for (const bool full : {false, true})
            for (const bool english : {false, true})
                for (const bool dark : {false, true}) {
                    app->setProperty("language", english ? QStringLiteral("en") : QStringLiteral("de"));
                    QCoreApplication::removeTranslator(&en);
                    if (english) QCoreApplication::installTranslator(&en);
                    m_engine->retranslate();
                    theme->setMode(dark ? qtmux::Theme::Dark : qtmux::Theme::Light);
                    head->setProperty("vaultUnlocked", full);
                    head->setProperty("mcpListening", true);
                    head->setProperty("mcpNetworkAccess", full);
                    head->setProperty("statusBarShown", !full);
                    m_win->setProperty("broadcastInput", full);
                    for (const int width : {440, 640, 720, 1100, 1400}) {
                        m_win->resize(width, 620);
                        const auto shoot = [&](const char *what) {
                            QVERIFY(sceneStill(m_win));
                            const QImage img = m_win->grabWindow();
                            QVERIFY(img.copy(0, 0, img.width(), int(460 * img.devicePixelRatio())).save(QStringLiteral("%1/%2-%3-%4-%5%6.png").arg(dir, QLatin1String(full ? "voll" : "ruhig"))
                                .arg(width).arg(QLatin1String(english ? "en" : "de"), QLatin1String(dark ? "dunkel" : "hell"), QLatin1String(what))));
                        };
                        shoot("");
                        openOverview();
                        shoot("-uebersicht");
                        closeOverview();
                        if (width > 720) continue;
                        QVERIFY(QMetaObject::invokeMethod(menu, "toggle", Q_ARG(QVariant, false)));
                        QTRY_VERIFY(menu->property("opened").toBool());
                        shoot("-menue");
                        QVERIFY(QMetaObject::invokeMethod(menu, "close"));
                        QTRY_VERIFY(!menu->property("visible").toBool());
                        QVERIFY(QMetaObject::invokeMethod(head, "openPalette"));
                        QTRY_VERIFY(prop("paletteOpen").toBool());
                        shoot("-suche");
                        sendKey(Qt::Key_Escape);
                        QTRY_VERIFY(!prop("paletteOpen").toBool());
                    }
                }
    }

    // Was der Kern meldet, steht an der Kachel und in der Statusleiste, und geht wieder (QTMUX-204).
    void theTileShowsWhatTheCoreReports()
    {
        // Ein eigenes Fenster: Eines, das ein früherer Fall geteilt zurückließ, pulste für das andere Teilfenster zu Recht.
        const auto clock = pauseStallClock();
        const int row = m_windows->count();
        qtmux::Session *s = addWindow();
        QVERIFY(s);
        QTRY_VERIFY(tileOf(m_windows->windows().at(row)->id()));
        QQuickItem *tile = tileOf(m_windows->windows().at(row)->id());
        QVERIFY(s && tile);
        QCOMPARE(tile->property("alert").toInt(), 0);
        s->screen()->inputWrite(QByteArray("\x1b]133;D;1\x07"));
        QTRY_COMPARE(tile->property("alert").toInt(), int(qtmux::SessionModel::ErrorAlert));
        QCOMPARE(byId(QStringLiteral("statusBar"))->property("errorCount").toInt(), 1);
        s->requestActivity(QStringLiteral("waiting"));
        QTRY_COMPARE(tile->property("alert").toInt(), int(qtmux::SessionModel::WaitingAlert));
        // Gepulst wird, weil der Mensch ein anderes Fenster vor sich hat.
        showWindow(0);
        if (keysArrive()) {
            QTRY_VERIFY(tile->property("pulses").toBool());
            showWindow(row);
            QTRY_VERIFY2(!tile->property("pulses").toBool(),
                         qPrintable(QStringLiteral("vorn #%1, Kachel #%2 mit %3 Sitzungen, Aufmerksamkeit %4, Fenster aktiv %5, Übersicht %6, Zeile %7")
                                        .arg(prop("frontSid").toInt()).arg(s->id()).arg(m_windows->windows().at(row)->sessionIds().size())
                                        .arg(s->needsAttention()).arg(prop("active").toBool()).arg(prop("overviewVisible").toBool()).arg(m_windows->activeRow())));
            openOverview();
            QTRY_VERIFY(tile->property("pulses").toBool());
            closeOverview();
        }
        // Gleiche Summe, anderer Zustand; und ein Teilfenster, das dazukommt.
        s->requestActivity(QStringLiteral("error"));
        QTRY_COMPARE(tile->property("alert").toInt(), int(qtmux::SessionModel::ErrorAlert));
        s->requestActivity(QStringLiteral("idle"));
        QTRY_COMPARE(tile->property("alert").toInt(), 0);
        showWindow(row);
        QVERIFY(QMetaObject::invokeMethod(m_win, "splitPane", Q_ARG(QVariant, int(Qt::Horizontal)), Q_ARG(QVariant, true)));
        QTRY_COMPARE(m_windows->windows().at(row)->sessionIds().size(), 2);
        qtmux::Session *second = m_sessions->sessionById(m_windows->windows().at(row)->sessionIds().last());
        // „steht still“ über die Regel des Kerns: Der Agent zeigt „arbeitet“, sein Bildschirm steht.
        second->setRestoredAgent(QStringLiteral("claude"), QStringLiteral("claude"));
        second->setStallThresholdMs(1000);
        second->setStallMaxGapMs(0);
        second->screen()->inputWrite(QByteArray("\x1b[2J\x1b[Hesc to interrupt"));
        second->sampleStall(0);
        second->sampleStall(2000);
        QVERIFY(second->stalled());
        QTRY_COMPARE(tile->property("alert").toInt(), int(qtmux::SessionModel::StalledAlert));
        call("closePane");
        QTRY_COMPARE(m_windows->windows().at(row)->sessionIds().size(), 1);
        QTRY_COMPARE(tile->property("alert").toInt(), 0);
        // Eine Verbindung, die nicht zustande kommt, ist ein Fehler, ohne dass sich jemand meldet.
        const int n = m_windows->count();
        QVERIFY(QMetaObject::invokeMethod(m_win, "openWindowWithSession",
                                          Q_ARG(QVariant, m_sessions->createSerialSession(QStringLiteral("qtmux-test-kein-port"), 9600)),
                                          Q_ARG(QVariant, QVariant()), Q_ARG(QVariant, false)));
        QTRY_COMPARE(m_windows->count(), n + 1);
        QTRY_VERIFY(tileOf(m_windows->windows().at(n)->id()));
        QTRY_COMPARE(tileOf(m_windows->windows().at(n)->id())->property("alert").toInt(), int(qtmux::SessionModel::ErrorAlert));
        QVERIFY(QMetaObject::invokeMethod(m_win, "closeWindowRow", Q_ARG(QVariant, n)));
        QTRY_COMPARE(m_windows->count(), n);
        dropClosedTiles();
        QVERIFY(QMetaObject::invokeMethod(m_win, "closeWindowRow", Q_ARG(QVariant, row)));
        QTRY_COMPARE(m_windows->count(), row);
        dropClosedTiles();
        showWindow(0);
    }

    // „Vor sich“ hat der Mensch das Teilfenster, in dem er arbeitet, nicht das daneben: Wartet das andere, pulst die Kachel auch
    // des Fensters, das er ansieht (QTMUX-204).
    void theOtherPanePulses()
    {
        NEEDS_ACTIVE_WINDOW();
        const auto clock = pauseStallClock();
        const int row = m_windows->count();
        qtmux::Session *left = addWindow();
        QVERIFY(left);
        QVERIFY(QMetaObject::invokeMethod(m_win, "splitPane", Q_ARG(QVariant, int(Qt::Horizontal)), Q_ARG(QVariant, true)));
        QTRY_COMPARE(activeLeaves().size(), 2);
        const auto panes = activeLeaves();
        qtmux::Session *right = m_sessions->sessionById(panes.last().second);
        QVERIFY(right && right != left);
        QQuickItem *tile = tileOf(m_windows->windows().at(row)->id());
        QVERIFY(tile);
        const auto work = [&](int pane) {
            QVERIFY(QMetaObject::invokeMethod(m_win, "setActivePaneById", Q_ARG(QVariant, panes.at(pane).first), Q_ARG(QVariant, QVariant())));
            QTRY_COMPARE(prop("frontSid").toInt(), panes.at(pane).second);
        };
        right->requestActivity(QStringLiteral("waiting"));
        for (const bool zoomed : {false, true}) {
            work(0);
            if (zoomed) call("toggleZoom");
            QCOMPARE(prop("zoomedPane").toInt() >= 0, zoomed);
            QTRY_VERIFY(tile->property("pulses").toBool());
            if (zoomed) call("toggleZoom");
            work(1);
            if (zoomed) call("toggleZoom");
            QTRY_VERIFY(!tile->property("pulses").toBool());
            QCOMPARE(tile->property("alert").toInt(), int(qtmux::SessionModel::WaitingAlert));
            if (zoomed) call("toggleZoom");
        }
        QVERIFY(QMetaObject::invokeMethod(m_win, "closeWindowRow", Q_ARG(QVariant, row)));
        QTRY_COMPARE(m_windows->count(), row);
        dropClosedTiles();
        showWindow(0);
    }

    // Bei offener Übersicht sind auch im schmalen Fenster Mehr-Knopf und Suchfeld zu betreten; Esc führt zurück (QTMUX-204).
    void narrowHeaderWithTheOverview()
    {
        NEEDS_ACTIVE_WINDOW();
        const QSize was = m_win->size(), least = m_win->minimumSize();
        QObject *head = byId(QStringLiteral("headerBar"));
        QQuickItem *more = child("tbMore"), *input = child("cmdInput");
        const auto back = qScopeGuard([&] { m_win->setMinimumSize(least); m_win->resize(was); });
        m_win->setMinimumSize(QSize(400, 400));   // wie auf einem kleinen Bildschirm
        m_win->resize(520, 620);
        QTRY_VERIFY(more->isVisible());
        openOverview();
        for (int i = 0; i < 5; ++i) QCoreApplication::processEvents();   // was den Fokus noch vormerkte
        more->forceActiveFocus();
        for (int i = 0; i < 5; ++i) QCoreApplication::processEvents();
        QCOMPARE(m_win->activeFocusItem(), more);
        QTest::keyClick(m_win, Qt::Key_Return);
        QObject *menu = head->property("menu").value<QObject *>();
        QTRY_VERIFY(menu->property("opened").toBool());
        QTest::keyClick(m_win, Qt::Key_Escape);
        QTRY_COMPARE(m_win->activeFocusItem(), more);
        QVERIFY(QMetaObject::invokeMethod(head, "openPalette"));
        QTRY_VERIFY(prop("paletteOpen").toBool());
        for (int i = 0; i < 5; ++i) QCoreApplication::processEvents();
        QVERIFY(isInside(m_win->activeFocusItem(), input));
        QTest::keyClick(m_win, Qt::Key_Escape);
        QTRY_VERIFY(overviewHasFocus() && !prop("paletteOpen").toBool());
        QVERIFY(overviewOpen());
        closeOverview();

        // Eine Zeile, die einen Dialog öffnet, gibt ihm die Tastatur; danach hat sie wieder das Terminal.
        QTRY_VERIFY(terminalHasFocus());
        QObject *dlg = byId(QStringLiteral("sshDialog"));
        QTest::mouseClick(m_win, Qt::LeftButton, {}, sceneCenter(more));
        QTRY_VERIFY(menu->property("opened").toBool());
        QVERIFY(sceneStill(m_win));
        QQuickItem *row = nullptr;
        QMetaObject::invokeMethod(menu, "itemAt", Q_RETURN_ARG(QQuickItem *, row), Q_ARG(int, 0));
        QCOMPARE(row->property("key").toString(), QStringLiteral("ssh"));
        QTest::mouseClick(m_win, Qt::LeftButton, {}, sceneCenter(row));
        QTRY_VERIFY(dlg->property("opened").toBool());
        for (int i = 0; i < 5; ++i) QCoreApplication::processEvents();
        QVERIFY(isInside(m_win->activeFocusItem(), dlg->property("contentItem").value<QQuickItem *>()->parentItem()));
        QVERIFY(QMetaObject::invokeMethod(dlg, "close"));
        QTRY_VERIFY(terminalHasFocus());

        m_win->setMinimumSize(least);
        m_win->resize(1100, 720);
        QVERIFY(sceneStill(m_win));
        // Liste offen, Klick auf einen Knopf der Leiste: Liste und Feld zu, das nächste Zeichen kommt im Terminal an.
        QVERIFY(QMetaObject::invokeMethod(head, "openPalette"));
        QTRY_VERIFY(prop("paletteOpen").toBool());
        QTest::mouseClick(m_win, Qt::LeftButton, {}, sceneCenter(child("tbMcp")));
        QTRY_VERIFY(terminalHasFocus() && !prop("paletteOpen").toBool());
        const auto count = [this] { return screens().count(QLatin1Char('q')); };
        const auto before = count();
        QTest::keyClick(m_win, Qt::Key_Q);
        QTRY_COMPARE(count(), before + 1);
        QTest::keyClick(m_win, Qt::Key_Backspace);
        QTest::mouseClick(m_win, Qt::LeftButton, {}, sceneCenter(child("tbMcp")));   // Schalter wieder wie vorher
    }

    // Bilder der Kopf- und der Statusleiste für den Vergleich zweier Stände, nur mit QTMUX_BAR_SHOT_DIR.
    void barPictures()
    {
        const QString dir = qEnvironmentVariable("QTMUX_BAR_SHOT_DIR");
        if (dir.isEmpty()) QSKIP("nur mit QTMUX_BAR_SHOT_DIR");
        QVERIFY(QDir().mkpath(dir));
        auto *theme = m_engine->singletonInstance<qtmux::Theme *>("QTmux", "Theme");
        const auto mode = theme->mode();
        auto *mcp = byId(QStringLiteral("mcp"));
        QMetaObject::invokeMethod(mcp, "stop");
        // Der Tresor liegt neben den Einstellungen des Programms, nicht im Temp-Ordner: danach wieder weg.
        const QString vault = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/vault.json");
        QVERIFY2(!QFile::exists(vault), qPrintable(vault));
        const auto tidy = qScopeGuard([&] { QFile::remove(vault); QDir().rmdir(QFileInfo(vault).path()); });
        for (const char *state : {"ruhig", "voll", "uebersicht"}) {
            if (qstrcmp(state, "voll") == 0) {
                m_windows->windows().at(0)->setName(QStringLiteral("Messdaten der Kalibrierung vom Prüfstand auswerten und vergleichen"));
                m_win->setProperty("broadcastInput", true);
                m_win->setProperty("restoreReport", QVariantMap{{QStringLiteral("notExact"), 2}});
                QVERIFY(QMetaObject::invokeMethod(mcp, "start"));
                QTRY_VERIFY(mcp->property("listening").toBool());
                QVERIFY(qtmux::SecretsVault::instance()->create(QStringLiteral("nur im Test")));
                m_sessions->sessionById(m_windows->windows().at(1)->sessionIds().first())->screen()->inputWrite(QByteArray("\x1b]133;D;1\x07"));
                QTRY_COMPARE(m_sessions->errorCount(), 1);
            }
            if (qstrcmp(state, "uebersicht") == 0) openOverview();
            for (const int width : {720, 1100, 1400})
                for (const bool dark : {false, true})
                    for (const bool collapsed : {false, true})
                        {
                            m_win->resize(width, 720);
                            theme->setMode(dark ? qtmux::Theme::Dark : qtmux::Theme::Light);
                            m_win->setProperty("sidebarCollapsed", collapsed);
                            QTest::qWait(150);   // die neue Größe erreicht die Sitzung nach 60 ms
                            QVERIFY(sceneStill(m_win));
                            const QImage img = m_win->grabWindow();
                            QCOMPARE(img.width(), int(width * img.devicePixelRatio()));
                            QVERIFY(img.save(QStringLiteral("%1/%2-%3-%4-%5.png").arg(dir, QLatin1String(state)).arg(width)
                                .arg(QLatin1String(dark ? "dunkel" : "hell"), QLatin1String(collapsed ? "zu" : "auf"))));
                        }
        }
        theme->setMode(mode);
    }

    void manualPictures();   // Bilder für das Handbuch, s. manualpictures.inc

    // Zweite Nachbesserung, R1: Bei offener Übersicht ist in der Palette nur, was ausdrücklich
    // gekennzeichnet ist. Jeder Eintrag, der da ist, wird ausgeführt; kein Terminal merkt etwas.
    void paletteTouchesNoHiddenTerminal()
    {
        QObject *popup = m_win->findChild<QObject *>(QStringLiteral("cmdPopup"));
        QVERIFY(popup);
        auto build = [&] {
            QVariant v;
            QMetaObject::invokeMethod(popup, "buildCommands", Q_RETURN_ARG(QVariant, v));
            return v.value<QJSValue>();
        };
        auto titles = [](const QJSValue &list) {
            QStringList out;
            for (int i = 0; i < list.property(QStringLiteral("length")).toInt(); ++i)
                out << list.property(quint32(i)).property(QStringLiteral("title")).toString();
            return out;
        };
        // Ein Projekt mit eigenem Befehl, damit auch „/name“ in der Liste stünde.
        const QString proj = m_dir.path() + QStringLiteral("/projekt");
        QVERIFY(QDir().mkpath(proj + QStringLiteral("/.claude/commands")));
        QFile f(proj + QStringLiteral("/.claude/commands/probe.md"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("Probe\n");
        f.close();
        QTRY_VERIFY(terminalHasFocus());
        QTRY_COMPARE(prop("paneCount").toInt() >= 1, true);
        qtmux::Session *cur = nullptr;
        for (const auto &l : activeLeaves())
            if (l.first == prop("activePaneId").toInt()) cur = m_sessions->sessionById(l.second);
        QVERIFY(cur);
        cur->write("\r");     // schließt ab, was ein früherer Fall in der Zeile ließ
        cur->write("cd " + proj.toLocal8Bit() + "\r");
        QTRY_VERIFY2_WITH_TIMEOUT(titles(build()).contains(QStringLiteral("/probe")), qPrintable(cur->workingDirectory() + screens()), 15000);
        const QStringList closed = titles(build());
        const QStringList hidden = {QStringLiteral("/probe"), QStringLiteral("Pane schließen"), QStringLiteral("Session schließen"),
                                    QStringLiteral("Pfad kopieren"), QStringLiteral("Arbeitsverzeichnis öffnen"),
                                    QStringLiteral("Einfügen"), QStringLiteral("Fenster umbenennen …"),
                                    QStringLiteral("Rolle und Zugehörigkeit …")};
        for (const QString &h : hidden) QVERIFY2(closed.contains(h), qPrintable(h));

        // Eine Liste aus der Zeit vor der Übersicht führt nichts mehr aus.
        QVERIFY(QMetaObject::invokeMethod(popup, "openFor"));
        QVERIFY(QMetaObject::invokeMethod(popup, "applyFilter", Q_ARG(QVariant, QStringLiteral("Pane schließen"))));
        const int panesBefore = prop("paneCount").toInt(), windowsBefore = m_windows->count();
        QVERIFY(QMetaObject::invokeMethod(popup, "close"));
        openOverview();
        QVERIFY(QMetaObject::invokeMethod(popup, "runCurrent"));
        afterEcho();
        QCOMPARE(prop("paneCount").toInt(), panesBefore);
        QCOMPARE(m_windows->count(), windowsBefore);
        QVERIFY(QMetaObject::invokeMethod(popup, "close"));

        const QStringList open = titles(build());
        for (const QString &h : hidden) QVERIFY2(!open.contains(h), qPrintable(h));
        QVERIFY(open.size() > 40 && open.size() < closed.size());
        // Bei offener Liste geöffnet: Sie wird neu gebaut.
        closeOverview();
        QVERIFY(QMetaObject::invokeMethod(popup, "openFor"));
        QVERIFY(titles(popup->property("allCommands").value<QJSValue>()).contains(QStringLiteral("Pane schließen")));
        m_win->setProperty("overviewVisible", true);
        QTRY_VERIFY(!titles(popup->property("allCommands").value<QJSValue>()).contains(QStringLiteral("Pane schließen")));
        QVERIFY(QMetaObject::invokeMethod(popup, "close"));

        // Nicht ausgeführt, weil der Test sonst den Rechner berührte (nicht das Terminal):
        const QStringList outside = {
            QStringLiteral("Neues Fenster"),            // startet einen zweiten QTmux-Prozess
            QStringLiteral("Dokumentation"),            // öffnet den Browser
            QStringLiteral("Nach Updates suchen …"),    // geht ins Netz
            QStringLiteral("Beenden"),                  // schließt das Fenster des Tests
        };
        auto settled = [&] {   // Bildschirme in Ruhe, ohne Leerraum (die Leiste ändert die Breite)
            QString last, now;
            (void)QTest::qWaitFor([&] {
                now = snapshot().simplified().remove(QLatin1Char(' '));
                const bool same = now == last;
                last = now;
                if (!same) QTest::qWait(30);
                return same;
            }, 5000);
            return now;
        };
        const int home = prop("activeWindowId").toInt();
        int ran = 0;
        QStringList left;
        for (int i = 0; i < open.size(); ++i) {
            if (outside.contains(open.at(i))) continue;
            // Verdeckt ist immer dasselbe Fenster: das mit Text auf dem Bildschirm. An einem
            // frischen Prompt sähe man z. B. ein Leeren nicht.
            closeOverview();
            QVERIFY(QMetaObject::invokeMethod(m_win, "loadWindow", Q_ARG(QVariant, home)));
            QTRY_COMPARE(prop("activeWindowId").toInt(), home);
            openOverview();
            const QJSValue list = build();
            QCOMPARE(titles(list).at(i), open.at(i));
            const QJSValue e = list.property(quint32(i));
            const QString before = settled();
            const int n = m_windows->count();
            const QJSValue r = e.property(QStringLiteral("run")).call();
            QVERIFY2(!r.isError(), qPrintable(open.at(i) + r.toString()));
            QCoreApplication::processEvents();
            ++ran;
            if (e.property(QStringLiteral("shows")).toBool()) {
                // Zeigt gezielt etwas: Die Übersicht ist zu, man sieht das Ziel.
                QVERIFY2(!overviewOpen(), qPrintable(open.at(i)));
                QVERIFY(m_windows->count() >= n);
            } else {
                if (!overviewOpen()) left << open.at(i);
                QVERIFY2(settled() == before, qPrintable(open.at(i) + QLatin1String(": ") + settled() + QLatin1String(" statt ") + before));
            }
            for (QObject *o : m_win->findChildren<QObject *>()) {
                if (o->inherits("QQuickPopup") && o->property("visible").toBool()) QMetaObject::invokeMethod(o, "close");
                if (auto *w = qobject_cast<QQuickWindow *>(o); w && w->isVisible()) w->close();
            }
            m_engine->singletonInstance<qtmux::AppController *>("QTmux", "App")->setProperty("language", QStringLiteral("de"));
            m_win->setProperty("defaultShellProgram", m_shell);
            focusMainWindow();
        }
        // Nur der Eintrag „Übersicht schließen“ selbst schließt sie sonst noch.
        QCOMPARE(left, QStringList{QStringLiteral("Übersicht schließen")});
        QVERIFY2(ran > 40, qPrintable(QString::number(ran)));
        closeOverview();
    }
};

#ifdef Q_OS_WIN
// Der Durchgang braucht /bin/zsh und ein Shell-Skript als Agenten; unter Windows wird er nicht übersetzt.
void TestOverviewMain::manualPictures() { QSKIP("nur macOS und Linux"); }
#else
#include "manualpictures.inc"
#endif

int main(int argc, char **argv)
{
    if (argc > 1 && qstrcmp(argv[1], "--test-shell") == 0) return testShell();
#ifdef Q_OS_WIN
    endChildrenWithThisProcess();
#endif
    QTEST_SET_MAIN_SOURCE_PATH
    QGuiApplication app(argc, argv);
    // Unter macOS wirkt der Zeiger offscreen auf keinen Knopf und keinen Menüeintrag, unter Linux schon. Überall
    // gleich, sonst zeigt nur die CI, was dabei schiefgeht.
    if (!qEnvironmentVariableIsSet("QT_QUICK_CONTROLS_HOVER_ENABLED")) qputenv("QT_QUICK_CONTROLS_HOVER_ENABLED", "1");
    qtmux_test::applyWideFontIfAsked();   // breite Zeichen wie auf einem Rechner ohne Schriften
    // Die Sprache des Rechners nachstellen, auf dem die CI läuft.
    if (const QString l = qEnvironmentVariable("QTMUX_TEST_SYSTEM_LOCALE"); !l.isEmpty()) QLocale::setDefault(QLocale(l));
    TestOverviewMain t;
    // In ctest zwei Teile: 1 bis vor `kSecondPart`, 2 ab dort. Nicht abwechselnd wie in tst_roleui: Manche Fälle
    // brauchen, was frühere hinterlassen (gemessen: abwechselnd fallen dreizehn). Ein neuer Fall landet so in genau
    // einem Teil; ohne die Variable läuft alles.
    constexpr const char *kSecondPart = "everyModalDialogIsInTheList()";
    const int part = qEnvironmentVariableIntValue("QTMUX_TEST_PART");
    QStringList args = app.arguments();
    if (part == 1 || part == 2) {
        const QByteArrayList frame{"initTestCase", "cleanupTestCase", "init", "cleanup"};
        const QMetaObject *mo = t.metaObject();
        const int cut = mo->indexOfMethod(kSecondPart);
        if (cut < 0) qFatal("Testfunktion %s gibt es nicht mehr", kSecondPart);
        for (int i = mo->methodOffset(); i < mo->methodCount(); ++i) {
            const QMetaMethod m = mo->method(i);
            if (m.methodType() != QMetaMethod::Slot || m.returnMetaType().id() != QMetaType::Void || m.parameterCount() > 0
                || m.name().endsWith("_data") || frame.contains(m.name())) continue;
            if ((i >= cut) == (part == 2)) args << QString::fromLatin1(m.name());
        }
    }
    if (args.contains(QLatin1String("--list-part"))) {       // für CheckTestParts.cmake
        for (const QString &name : args.mid(app.arguments().size())) printf("%s()\n", qPrintable(name));
        return 0;
    }
    return QTest::qExec(&t, args);
}
#include "tst_overviewmain.moc"
