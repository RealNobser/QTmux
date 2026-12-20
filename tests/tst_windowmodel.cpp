#include <QtTest>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>

#include "RestoreMode.h"

#include "Window.h"
#include "WindowModel.h"

using namespace qtmux;

// Per-Window-Layouts (QTMUX-83, Modul A): Das WindowModel ist künftig die Sidebar,
// und jedes Window trägt seinen eigenen Layout-Baum. Getestet wird hier die Kern-
// Invariante der Datenschicht: stabile IDs (auch über das Schließen hinweg), die
// Ableitung der Panes AUS dem Baum (single source of truth = layoutJson) und die
// Nachführung der aktiven Zeile — alles Dinge, die in der GUI nur mühsam zu prüfen sind.
class TestWindowModel : public QObject {
    Q_OBJECT
private slots:
    void createAndCloseWindow();
    void lookupByIdAndRow();
    void paneCountFollowsLayout();
    void sessionIdsInLeafOrder();
    void activeRowFollowsClose();
    void windowIdsStayUniqueAfterSetNextId();
    void migrateOldSessionsToWindows();
    void groupsStayContiguous();
    void groupNameIsTrimmed();
    void normalizeGroupsMergesScatteredBlocks();
    void restoreModeGatesLayoutHistoryAndPersistence();
    void unknownRestoreModeFallsBackToFull();
    void continuousSavingIsBlockedWhileStateIsIncomplete();
    void storedStateCarriesSchemaAndOldStateIsBackedUpOnce();
    void writesOnlyWhenTheStateChanged();
    void hardEndIsVisibleAtTheNextStart();

private:
    /// Ein Split-Baum mit zwei Blättern (Format wie im QML-Layout-Baum).
    static QString twoPaneLayout(int paneA, int sessA, int paneB, int sessB) {
        return QStringLiteral(
                   R"({"orientation":1,"sizes":[0.5,0.5],"children":[)"
                   R"({"paneId":%1,"sessionId":%2,"cfg":{"type":0}},)"
                   R"({"paneId":%3,"sessionId":%4,"cfg":{"type":0}}]})")
            .arg(paneA)
            .arg(sessA)
            .arg(paneB)
            .arg(sessB);
    }
    static QString onePaneLayout(int paneId, int sessionId) {
        return QStringLiteral(R"({"paneId":%1,"sessionId":%2,"cfg":{"type":0}})")
            .arg(paneId)
            .arg(sessionId);
    }
};

// Anlegen liefert die Zeile, zählt hoch und meldet es; Schließen entfernt genau eines.
void TestWindowModel::createAndCloseWindow() {
    WindowModel m;
    QCOMPARE(m.count(), 0);
    QSignalSpy countSpy(&m, &WindowModel::countChanged);

    QCOMPARE(m.createWindow(), 0);
    QCOMPARE(m.createWindow(QStringLiteral("Build")), 1);
    QCOMPARE(m.count(), 2);
    QCOMPARE(countSpy.count(), 2);
    QCOMPARE(m.rowCount(), 2);

    auto *w1 = qobject_cast<Window *>(m.windowAt(1));
    QVERIFY(w1);
    QCOMPARE(w1->name(), QStringLiteral("Build"));
    // Ohne Namen springt der Titel auf einen automatischen ein (nie leer).
    const int titleRole = m.roleNames().key("title", -1);
    QVERIFY(titleRole >= 0);
    QVERIFY(!m.data(m.index(0), titleRole).toString().isEmpty());
    QCOMPARE(m.data(m.index(1), titleRole).toString(), QStringLiteral("Build"));

    const int id0 = qobject_cast<Window *>(m.windowAt(0))->id();
    m.closeWindow(0);
    QCOMPARE(m.count(), 1);
    QCOMPARE(m.rowForId(id0), -1);
    QVERIFY(!m.windowById(id0));
    // Das verbliebene Window ist unverändert dasselbe Objekt.
    QCOMPARE(qobject_cast<Window *>(m.windowAt(0))->name(), QStringLiteral("Build"));

    m.closeWindow(5);   // außerhalb → No-op
    m.closeWindow(-1);
    QCOMPARE(m.count(), 1);
}

// Die Window-ID ist der stabile Anker (wie Session::id); Zeilen sind es nicht.
void TestWindowModel::lookupByIdAndRow() {
    WindowModel m;
    m.createWindow(QStringLiteral("A"));
    m.createWindow(QStringLiteral("B"));
    m.createWindow(QStringLiteral("C"));

    auto *a = qobject_cast<Window *>(m.windowAt(0));
    auto *b = qobject_cast<Window *>(m.windowAt(1));
    auto *c = qobject_cast<Window *>(m.windowAt(2));
    QVERIFY(a && b && c);
    // IDs sind paarweise verschieden und monoton.
    QVERIFY(a->id() < b->id());
    QVERIFY(b->id() < c->id());

    QCOMPARE(m.windowById(b->id()), b);
    QCOMPARE(m.rowForId(b->id()), 1);
    QCOMPARE(m.rowForId(c->id()), 2);

    // Nach dem Schließen von A rutscht C hoch — die ID bleibt derselbe Anker.
    m.closeWindow(0);
    QCOMPARE(m.rowForId(c->id()), 1);
    QCOMPARE(m.windowById(c->id()), c);
    QCOMPARE(m.rowForId(9999), -1);
    QVERIFY(!m.windowById(9999));
    QVERIFY(!m.windowAt(7));
}

// paneCount wird AUS dem Baum abgeleitet — es gibt keine zweite, driftende Quelle.
void TestWindowModel::paneCountFollowsLayout() {
    WindowModel m;
    m.createWindow();
    auto *w = qobject_cast<Window *>(m.windowAt(0));
    QVERIFY(w);

    const int paneRole = m.roleNames().key("paneCount", -1);
    QVERIFY(paneRole >= 0);
    // Frisches Window: leerer Baum = keine Panes (kein Absturz an leerem/kaputtem JSON).
    QCOMPARE(m.data(m.index(0), paneRole).toInt(), 0);
    w->setLayoutJson(QStringLiteral("null"));
    QCOMPARE(w->paneCount(), 0);
    w->setLayoutJson(QStringLiteral("{kaputt"));
    QCOMPARE(w->paneCount(), 0);

    QSignalSpy changed(&m, &QAbstractItemModel::dataChanged);
    w->setLayoutJson(twoPaneLayout(1, 11, 2, 12));

    QCOMPARE(w->paneCount(), 2);
    QCOMPARE(m.data(m.index(0), paneRole).toInt(), 2);
    // Der Baum ist die Authority: seine Änderung muss die Zeile melden, sonst friert
    // die Sidebar auf dem alten Stand ein.
    QVERIFY(changed.count() >= 1);
    QCOMPARE(changed.last().at(0).value<QModelIndex>().row(), 0);
    QVERIFY(changed.last().at(2).value<QList<int>>().contains(paneRole));

    w->setLayoutJson(onePaneLayout(1, 11));
    QCOMPARE(m.data(m.index(0), paneRole).toInt(), 1);

    // TODO-Stubs (Modul B): neutral, bis die Aggregation über die Sessions steht.
    QCOMPARE(m.data(m.index(0), m.roleNames().key("runState", -1)).toInt(), 0);
    QCOMPARE(m.data(m.index(0), m.roleNames().key("needsAttention", -1)).toBool(), false);
    QCOMPARE(m.data(m.index(0), m.roleNames().key("mcpController", -1)).toBool(), false);
}

// Die Panes eines Windows sind seine Blätter — in Baum-Reihenfolge, verschachtelt wie flach.
void TestWindowModel::sessionIdsInLeafOrder() {
    Window w(Window::nextId());
    QVERIFY(w.sessionIds().isEmpty());

    w.setLayoutJson(onePaneLayout(3, 42));
    QCOMPARE(w.sessionIds(), QList<int>{42});
    QCOMPARE(w.paneIds(), QList<int>{3});

    // Verschachtelt: linkes Blatt, rechts ein Unter-Split mit zwei Blättern.
    w.setLayoutJson(QStringLiteral(
        R"({"orientation":1,"children":[)"
        R"({"paneId":1,"sessionId":10},)"
        R"({"orientation":2,"children":[{"paneId":2,"sessionId":20},)"
        R"({"paneId":3,"sessionId":30}]}]})"));
    QCOMPARE(w.sessionIds(), (QList<int>{10, 20, 30}));
    QCOMPARE(w.paneIds(), (QList<int>{1, 2, 3}));
    QCOMPARE(w.paneCount(), 3);

    QSignalSpy nameSpy(&w, &Window::nameChanged);
    QSignalSpy groupSpy(&w, &Window::groupChanged);
    w.setName(QStringLiteral("Release"));
    w.setName(QStringLiteral("Release"));   // gleicher Wert → kein zweites Signal
    w.setGroup(QStringLiteral("Team"));
    QCOMPARE(nameSpy.count(), 1);
    QCOMPARE(groupSpy.count(), 1);
    w.setActivePaneId(2);
    QCOMPARE(w.activePaneId(), 2);
}

// Beim Schließen darf die Auswahl weder ins Leere zeigen noch auf ein fremdes Window springen.
void TestWindowModel::activeRowFollowsClose() {
    WindowModel m;
    for (int i = 0; i < 3; ++i) m.createWindow();
    auto *last = qobject_cast<Window *>(m.windowAt(2));
    QVERIFY(last);
    last->setLayoutJson(onePaneLayout(7, 77));

    m.setActiveRow(2);
    QCOMPARE(m.activeRow(), 2);
    m.setActiveRow(9);          // außerhalb → ignoriert
    QCOMPARE(m.activeRow(), 2);

    QSignalSpy closedSpy(&m, &WindowModel::windowClosed);
    m.closeWindow(0);           // Zeile darüber weg → Auswahl rutscht mit
    QCOMPARE(m.activeRow(), 1);
    QCOMPARE(closedSpy.count(), 1);
    QCOMPARE(closedSpy.at(0).at(1).value<QList<int>>(), QList<int>{});

    m.closeWindow(1);           // die aktive Zeile selbst → letzte verbleibende
    QCOMPARE(m.activeRow(), 0);
    // Das Schließen meldet die Sessions der Panes, damit der Besitzer sie beenden kann.
    QCOMPARE(closedSpy.at(1).at(1).value<QList<int>>(), QList<int>{77});

    m.closeWindow(0);           // nichts mehr übrig
    QCOMPARE(m.count(), 0);
    QCOMPARE(m.activeRow(), -1);
}

// Anders als Session::id muss die Window-ID Neustarts überleben: der Restore schreibt
// den Zähler auf den höchsten geladenen Wert fort, sonst vergäbe das nächste
// createWindow() eine bereits belegte ID.
void TestWindowModel::windowIdsStayUniqueAfterSetNextId() {
    WindowModel m;
    Window::setNextId(5000);
    Window restored(5000);      // „geladenes" Window mit hoher ID
    QCOMPARE(restored.id(), 5000);

    m.createWindow();
    auto *fresh = qobject_cast<Window *>(m.windowAt(0));
    QVERIFY(fresh);
    QVERIFY(fresh->id() > 5000);

    // Ein noch höheres restauriertes Window zieht den Zähler ebenfalls mit (der
    // Konstruktor selbst schreibt fort) — und zurück geht er nie.
    Window high(9000);
    Window::setNextId(10);      // kleinerer Wert → wirkungslos
    m.createWindow();
    auto *next = qobject_cast<Window *>(m.windowAt(1));
    QVERIFY(next);
    QVERIFY(next->id() > high.id());
}

// Migration (QTMUX-83): das alte flache `sessions`-Array wird zu einem `windows`-Array,
// je Session ein Ein-Pane-Window — Gruppe erhalten, Blatt trägt den SessionConfig, aktive
// Zeile übernommen, idempotent. Reiner QSettings-Transform, hier gegen eine Temp-INI geprüft.
void TestWindowModel::migrateOldSessionsToWindows() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("t.ini"));
    {   // Altes Schema seeden: Shell(+Gruppe), SSH, Seriell.
        QSettings s(path, QSettings::IniFormat);
        s.beginWriteArray(QStringLiteral("sessions"), 3);
        s.setArrayIndex(0);
        s.setValue(QStringLiteral("type"), 0);
        s.setValue(QStringLiteral("program"), QStringLiteral("/bin/zsh"));
        s.setValue(QStringLiteral("workingDir"), QStringLiteral("/tmp"));
        s.setValue(QStringLiteral("group"), QStringLiteral("Alpha"));
        s.setArrayIndex(1);
        s.setValue(QStringLiteral("type"), 1);
        s.setValue(QStringLiteral("host"), QStringLiteral("example.com"));
        s.setValue(QStringLiteral("sshPort"), 2222);
        s.setValue(QStringLiteral("user"), QStringLiteral("nob"));
        s.setArrayIndex(2);
        s.setValue(QStringLiteral("type"), 2);
        s.setValue(QStringLiteral("serialPort"), QStringLiteral("/dev/tty"));
        s.setValue(QStringLiteral("baud"), 9600);
        s.endArray();
        s.setValue(QStringLiteral("sessions/activeRow"), 1);
        s.sync();
    }
    {   // Migrieren.
        QSettings s(path, QSettings::IniFormat);
        WindowModel::migrateSessionsToWindows(s);
        s.sync();
    }

    QSettings s(path, QSettings::IniFormat);
    QCOMPARE(s.beginReadArray(QStringLiteral("windows")), 3);

    // Window 1 (SSH): Blatt-cfg farbtreu übernommen, sessionId als Restore-Platzhalter -1.
    s.setArrayIndex(1);
    QCOMPARE(s.value(QStringLiteral("group")).toString(), QString());   // SSH war ohne Gruppe
    const QString lj = s.value(QStringLiteral("layoutJson")).toString();
    s.setArrayIndex(0);
    QCOMPARE(s.value(QStringLiteral("group")).toString(), QStringLiteral("Alpha"));  // Gruppe erhalten
    s.endArray();

    QVERIFY(!lj.isEmpty());
    const QJsonObject leaf = QJsonDocument::fromJson(lj.toUtf8()).object();
    QVERIFY(leaf.contains(QStringLiteral("paneId")));
    QCOMPARE(leaf.value(QStringLiteral("sessionId")).toInt(), -1);
    const QJsonObject cfg = leaf.value(QStringLiteral("cfg")).toObject();
    QCOMPARE(cfg.value(QStringLiteral("type")).toInt(), 1);
    QCOMPARE(cfg.value(QStringLiteral("host")).toString(), QStringLiteral("example.com"));
    QCOMPARE(cfg.value(QStringLiteral("sshPort")).toInt(), 2222);

    QCOMPARE(s.value(QStringLiteral("windows/activeRow")).toInt(), 1);   // aus sessions/activeRow

    // Idempotenz: erneuter Aufruf lässt das neue Schema unangetastet.
    WindowModel::migrateSessionsToWindows(s);
    QCOMPARE(s.beginReadArray(QStringLiteral("windows")), 3);
    s.endArray();
}

// Window-Gruppen (Stufe 5): jede Gruppe bleibt ein zusammenhängender Block (die Sidebar
// zeigt sie über ListView-Sections). setWindowGroup rückt an den Block; renameGroup
// verschmilzt; moveGroup verschiebt als Block — alles ohne Lücken.
void TestWindowModel::groupsStayContiguous() {
    WindowModel m;
    for (int i = 0; i < 4; ++i) m.createWindow(QStringLiteral("w%1").arg(i));   // Zeilen 0..3
    auto grp = [&](int r) { return qobject_cast<Window *>(m.windowAt(r))->group(); };
    auto contiguous = [&](const QString &g) {
        int first = -1, last = -1;
        for (int i = 0; i < m.count(); ++i)
            if (grp(i) == g) { if (first < 0) first = i; last = i; }
        if (first < 0) return true;
        for (int i = first; i <= last; ++i)
            if (grp(i) != g) return false;   // Lücke im Block
        return true;
    };

    // Zeile 0 und 2 in Gruppe A: das zweite Mitglied rückt an das erste → Block.
    m.setWindowGroup(0, QStringLiteral("A"));
    m.setWindowGroup(2, QStringLiteral("A"));
    QVERIFY(contiguous(QStringLiteral("A")));
    QCOMPARE(m.groupSize(QStringLiteral("A")), 2);
    QCOMPARE(m.groups(), (QStringList{QStringLiteral("A")}));

    // Ein drittes Mitglied in einer anderen Gruppe.
    m.setWindowGroup(m.count() - 1, QStringLiteral("B"));
    QVERIFY(contiguous(QStringLiteral("A")));
    QVERIFY(contiguous(QStringLiteral("B")));
    QCOMPARE(m.groups().size(), 2);

    // Reines Umbenennen (kein Merge) hält den Block zusammen und tauscht nur den Namen.
    m.renameGroup(QStringLiteral("A"), QStringLiteral("C"));
    QCOMPARE(m.groupSize(QStringLiteral("A")), 0);
    QCOMPARE(m.groupSize(QStringLiteral("C")), 2);
    QVERIFY(contiguous(QStringLiteral("C")));

    // Ein Mitglied aus der Gruppe nehmen — der Rest bleibt zusammenhängend.
    int cr = -1;
    for (int i = 0; i < m.count(); ++i)
        if (grp(i) == QStringLiteral("C")) { cr = i; break; }
    m.setWindowGroup(cr, QString());
    QCOMPARE(m.groupSize(QStringLiteral("C")), 1);
    QVERIFY(contiguous(QStringLiteral("C")));

    // Auflösen (leerer Zielname) entfernt die Gruppe ganz.
    m.renameGroup(QStringLiteral("B"), QString());
    QCOMPARE(m.groupSize(QStringLiteral("B")), 0);

    // Gruppe als Block verschieben — bleibt zusammenhängend.
    m.setWindowGroup(0, QStringLiteral("C"));   // C wieder auf 2 Mitglieder bringen
    QVERIFY(contiguous(QStringLiteral("C")));
    m.moveGroup(QStringLiteral("C"), 1);
    QVERIFY(contiguous(QStringLiteral("C")));
}

// Gemessen 2026-12-19 (QTMUX-165, M12): `set_window_group` mit "Team " neben "Team" ergab
// zwei gleich aussehende Gruppen, weil der Vergleich kürzte, das Setzen aber nicht.
void TestWindowModel::groupNameIsTrimmed() {
    WindowModel m;
    for (int i = 0; i < 3; ++i) m.createWindow(QStringLiteral("w%1").arg(i));
    m.setWindowGroup(0, QStringLiteral("Team"));
    m.setWindowGroup(2, QStringLiteral("Team "));
    QCOMPARE(m.groups(), (QStringList{QStringLiteral("Team")}));
    QCOMPARE(m.groupSize(QStringLiteral("Team")), 2);
    // Auch der Weg über die Wiederherstellung legt gekürzt ab.
    const int r = m.createWindowWithId(900, QStringLiteral("alt"), QStringLiteral("  Team  "));
    QCOMPARE(qobject_cast<Window *>(m.windowAt(r))->group(), QStringLiteral("Team"));
    QCOMPARE(m.groups(), (QStringList{QStringLiteral("Team")}));
}

// Die Wiederherstellung hängt Windows nur an. Trägt der gespeicherte Stand eine Gruppe
// verstreut, zeigte die Seitenleiste sie zweimal (Darstellung über Nachbarschaft).
void TestWindowModel::normalizeGroupsMergesScatteredBlocks() {
    WindowModel m;
    // Gespeicherte Reihenfolge: A · B · (ohne) · A · B · A
    m.createWindowWithId(11, QStringLiteral("a1"), QStringLiteral("A"));
    m.createWindowWithId(12, QStringLiteral("b1"), QStringLiteral("B"));
    m.createWindowWithId(13, QStringLiteral("frei"), QString());
    m.createWindowWithId(14, QStringLiteral("a2"), QStringLiteral("A "));
    m.createWindowWithId(15, QStringLiteral("b2"), QStringLiteral("B"));
    m.createWindowWithId(16, QStringLiteral("a3"), QStringLiteral("A"));
    m.setActiveRow(3);                       // a2 ist aktiv
    auto ids = [&] {
        QList<int> out;
        for (int i = 0; i < m.count(); ++i)
            out << qobject_cast<Window *>(m.windowAt(i))->id();
        return out;
    };
    QCOMPARE(ids(), (QList<int>{11, 12, 13, 14, 15, 16}));   // Vorbedingung: verstreut

    QSignalSpy spy(&m, &WindowModel::groupsChanged);
    QVERIFY(m.normalizeGroups());
    // Der erste Block je Gruppe bleibt stehen, spätere Mitglieder rücken in ihrer
    // Reihenfolge dahinter; das Window ohne Gruppe rückt nur nach hinten.
    QCOMPARE(ids(), (QList<int>{11, 14, 16, 12, 15, 13}));
    QCOMPARE(m.groups(), (QStringList{QStringLiteral("A"), QStringLiteral("B")}));
    QCOMPARE(spy.count(), 1);
    // Die aktive Zeile folgt dem Window, nicht der Zeilennummer.
    QCOMPARE(qobject_cast<Window *>(m.windowAt(m.activeRow()))->id(), 14);

    // Zweiter Lauf: nichts mehr zu tun, kein Signal.
    QVERIFY(!m.normalizeGroups());
    QCOMPARE(spy.count(), 1);
}

// --- Umfang der Wiederherstellung (QTMUX-99) -------------------------------------
// Drei Entscheidungen hängen an einer Zahl, und eine davon ist datenkritisch: ob beim
// Beenden überhaupt gespeichert werden darf. Deshalb hier festgenagelt statt in QML
// verstreut abgefragt.
void TestWindowModel::restoreModeGatesLayoutHistoryAndPersistence() {
    WindowModel m;

    // 0 = gar nicht: nichts kommt zurück — und es wird auch NICHT gespeichert, sonst
    // überschriebe das erste Beenden den gespeicherten Stand mit der leeren Session.
    QVERIFY(!m.restoresLayout(0));
    QVERIFY(!m.restoresHistory(0));
    QVERIFY(!m.persistsOnQuit(0));

    // 1 = ohne Verlauf: Fenster, Panes und Arbeitsverzeichnisse ja, Scrollback nein.
    // Gespeichert wird normal — nur das Laden des Verlaufs entfällt.
    QVERIFY(m.restoresLayout(1));
    QVERIFY(!m.restoresHistory(1));
    QVERIFY(m.persistsOnQuit(1));

    // 2 = alles (Vorgabe, bisheriges Verhalten).
    QVERIFY(m.restoresLayout(2));
    QVERIFY(m.restoresHistory(2));
    QVERIFY(m.persistsOnQuit(2));
}

// Ein unlesbarer Wert darf NIE als „gar nicht" durchgehen: das unterdrückt zusätzlich
// das Speichern und fröre den letzten Stand stillschweigend ein — für den Anwender
// nicht von einem Datenverlust zu unterscheiden. Sichere Richtung ist „alles".
void TestWindowModel::unknownRestoreModeFallsBackToFull() {
    WindowModel m;
    const int garbage[] = { 3, 99, -1, -7 };
    for (int v : garbage) {
        QVERIFY2(m.restoresLayout(v),  qPrintable(QStringLiteral("Modus %1").arg(v)));
        QVERIFY2(m.restoresHistory(v), qPrintable(QStringLiteral("Modus %1").arg(v)));
        QVERIFY2(m.persistsOnQuit(v),  qPrintable(QStringLiteral("Modus %1").arg(v)));
    }
}

// QTMUX-166: Laufendes Speichern darf nie einen halben Stand über einen ganzen schreiben.
void TestWindowModel::continuousSavingIsBlockedWhileStateIsIncomplete() {
    using qtmux::persistsContinuously;
    using qtmux::RestoreMode;
    QVERIFY(persistsContinuously(RestoreMode::Full, false, false, 1));
    QVERIFY(persistsContinuously(RestoreMode::WithoutHistory, false, false, 3));
    // „Gar nicht wiederherstellen“ friert den Stand ein — auch im laufenden Betrieb.
    QVERIFY(!persistsContinuously(RestoreMode::None, false, false, 1));
    // Während der Wiederherstellung, nach dem Beenden, ohne Window: nie.
    QVERIFY(!persistsContinuously(RestoreMode::Full, true, false, 1));
    QVERIFY(!persistsContinuously(RestoreMode::Full, false, true, 1));
    QVERIFY(!persistsContinuously(RestoreMode::Full, false, false, 0));
    // Die QML-Brücke nimmt die Zahl der Windows aus dem Modell.
    WindowModel m;
    QVERIFY(!m.mayAutosave(2, false, false));
    m.createWindow(QStringLiteral("A"));
    QVERIFY(m.mayAutosave(2, false, false));
    QVERIFY(!m.mayAutosave(2, true, false));
    QVERIFY(!m.mayAutosave(2, false, true));
    QVERIFY(!m.mayAutosave(0, false, false));
}

void TestWindowModel::storedStateCarriesSchemaAndOldStateIsBackedUpOnce() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString backupDir = dir.path() + QStringLiteral("/daten");
    const QString backupFile = backupDir + QStringLiteral("/restore-backup-schema1.json");
    QSettings s(dir.path() + QStringLiteral("/stand.ini"), QSettings::IniFormat);
    auto win = [](int id, const QString &name, const QString &layout) {
        return QVariantMap{{"id", id}, {"name", name}, {"group", QString()},
                           {"activePaneId", 1}, {"layoutJson", layout}};
    };

    // Leerer Speicher: nichts zu sichern.
    QCOMPARE(WindowModel::storeWindows(s, {win(1, "neu", onePaneLayout(1, 1))}, 0, 2, backupDir), QString());
    QVERIFY(!QFile::exists(backupFile));
    QCOMPARE(WindowModel::loadWindows(s).value("schema").toInt(), WindowModel::kWindowsSchema);

    // Ein Stand der alten Fassung: wie ihn 1.11.x schrieb, ohne das Feld.
    s.remove(QStringLiteral("windows"));
    s.beginWriteArray(QStringLiteral("windows"), 2);
    s.setArrayIndex(0); s.setValue("id", 7); s.setValue("name", "alt-a"); s.setValue("group", "g");
    s.setValue("activePaneId", 3); s.setValue("layoutJson", onePaneLayout(3, 0));
    s.setArrayIndex(1); s.setValue("id", 8); s.setValue("name", "alt-b"); s.setValue("group", "g");
    s.setValue("activePaneId", 4); s.setValue("layoutJson", onePaneLayout(4, 0));
    s.endArray();
    s.setValue("windows/activeRow", 1);
    s.setValue("windows/nextPaneId", 5);
    // … bleibt lesbar und gilt als Fassung 1.
    const QVariantMap old = WindowModel::loadWindows(s);
    QVERIFY(old.value("present").toBool());
    QCOMPARE(old.value("schema").toInt(), 1);
    QCOMPARE(old.value("windows").toList().size(), 2);

    // Das erste Überschreiben sichert ihn vorher, vollständig.
    const QString written = WindowModel::storeWindows(s, {win(9, "neu", onePaneLayout(9, 1))}, 0, 10, backupDir);
    QCOMPARE(written, backupFile);
    QFile f(backupFile);
    QVERIFY(f.open(QIODevice::ReadOnly));
    const QJsonObject b = QJsonDocument::fromJson(f.readAll()).object();
    f.close();
    QCOMPARE(b.value("schema").toInt(), 1);
    QCOMPARE(b.value("activeRow").toInt(), 1);
    QCOMPARE(b.value("nextPaneId").toInt(), 5);
    const QJsonArray bw = b.value("windows").toArray();
    QCOMPARE(bw.size(), 2);
    QCOMPARE(bw.at(0).toObject().value("name").toString(), QStringLiteral("alt-a"));
    QCOMPARE(bw.at(1).toObject().value("id").toInt(), 8);
    QCOMPARE(bw.at(1).toObject().value("layoutJson").toString(), onePaneLayout(4, 0));
    // Der neue Stand liegt in den Einstellungen, mit Feld.
    const QVariantMap now = WindowModel::loadWindows(s);
    QCOMPARE(now.value("schema").toInt(), WindowModel::kWindowsSchema);
    QCOMPARE(now.value("windows").toList().size(), 1);
    QCOMPARE(now.value("nextPaneId").toInt(), 10);

    // Jedes weitere Schreiben lässt die Sicherung in Ruhe (gleiche Fassung).
    QCOMPARE(WindowModel::storeWindows(s, {win(9, "neuer", onePaneLayout(9, 1))}, 0, 11, backupDir), QString());
    // Und selbst ein zweiter alter Stand überschreibt sie nicht: Sie ist der Stand vor der
    // ERSTEN Umstellung.
    s.remove(QStringLiteral("windows/schema"));
    QCOMPARE(WindowModel::storeWindows(s, {win(9, "dritter", onePaneLayout(9, 1))}, 0, 12, backupDir), QString());
    QVERIFY(f.open(QIODevice::ReadOnly));
    QCOMPARE(QJsonDocument::fromJson(f.readAll()).object().value("nextPaneId").toInt(), 5);
}

void TestWindowModel::writesOnlyWhenTheStateChanged() {
    // Die Brücke schreibt in die Standard-Einstellungen: in einen Wegwerf-Ordner umlenken.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QStandardPaths::setTestModeEnabled(true);
    QCoreApplication::setOrganizationName(QStringLiteral("qtmux-test"));
    QCoreApplication::setApplicationName(QStringLiteral("tst_windowmodel-autosave"));
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir.path());
    { QSettings clean; clean.clear(); }

    auto win = [](const QString &name, const QString &layout) {
        return QVariantMap{{"id", 1}, {"name", name}, {"group", QString()},
                           {"activePaneId", 1}, {"layoutJson", layout}};
    };
    WindowModel m;
    QVERIFY(m.writeWindowsIfChanged({win("a", onePaneLayout(1, 1))}, 0, 2));    // erstes Mal: immer
    QVERIFY(!m.writeWindowsIfChanged({win("a", onePaneLayout(1, 1))}, 0, 2));   // unverändert
    // Zwischen zwei gleichen Aufrufen wird die Datei wirklich nicht angefasst: Ein Wert,
    // den jemand anderes hineinschreibt, bleibt stehen.
    { QSettings s; s.setValue(QStringLiteral("windows/1/name"), QStringLiteral("fremd")); }
    QVERIFY(!m.writeWindowsIfChanged({win("a", onePaneLayout(1, 1))}, 0, 2));
    QCOMPARE(m.readWindows().value("windows").toList().first().toMap().value("name").toString(), QStringLiteral("fremd"));
    // Jede einzelne Größe zählt als Änderung.
    QVERIFY(m.writeWindowsIfChanged({win("b", onePaneLayout(1, 1))}, 0, 2));
    QVERIFY(m.writeWindowsIfChanged({win("b", onePaneLayout(1, 2))}, 0, 2));
    QVERIFY(m.writeWindowsIfChanged({win("b", onePaneLayout(1, 2))}, 0, 3));
    QVERIFY(m.writeWindowsIfChanged({win("b", onePaneLayout(1, 2))}, 1, 3));
    QVERIFY(m.writeWindowsIfChanged({win("b", onePaneLayout(1, 2)), win("c", onePaneLayout(2, 3))}, 1, 3));
    QVERIFY(!m.writeWindowsIfChanged({win("b", onePaneLayout(1, 2)), win("c", onePaneLayout(2, 3))}, 1, 3));
    QCOMPARE(m.readWindows().value("windows").toList().size(), 2);
    // Das Speichern beim Beenden (writeWindows) setzt denselben Merker.
    m.writeWindows({win("z", onePaneLayout(1, 2))}, 0, 3);
    QVERIFY(!m.writeWindowsIfChanged({win("z", onePaneLayout(1, 2))}, 0, 3));
    // Eine zweite Instanz weiß nichts vom Merker der ersten und schreibt.
    WindowModel other;
    QVERIFY(other.writeWindowsIfChanged({win("z", onePaneLayout(1, 2))}, 0, 3));
}

QTEST_MAIN(TestWindowModel)
// Hartes Ende: Der Takt im laufenden Betrieb vermerkt „nicht sauber beendet“, das Speichern
// beim Beenden nimmt den Vermerk zurück. Der nächste Start liest beides samt Zeitpunkt.
void TestWindowModel::hardEndIsVisibleAtTheNextStart() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString backupDir = dir.path() + QStringLiteral("/daten");
    QSettings s(dir.path() + QStringLiteral("/stand.ini"), QSettings::IniFormat);
    const QVariantList wins{QVariantMap{{"id", 1}, {"name", "a"}, {"group", QString()},
                                        {"activePaneId", 1}, {"layoutJson", onePaneLayout(1, 1)}}};
    // Stand einer älteren Fassung (kein Feld): gilt als sauber, Zeitpunkt unbekannt.
    s.beginWriteArray(QStringLiteral("windows"), 1);
    s.setArrayIndex(0);
    s.setValue(QStringLiteral("id"), 1);
    s.endArray();
    QCOMPARE(WindowModel::loadWindows(s).value("clean").toBool(), true);
    QCOMPARE(WindowModel::loadWindows(s).value("savedAt").toLongLong(), 0);
    // Takt im laufenden Betrieb.
    WindowModel::storeWindows(s, wins, 0, 2, backupDir, false, 1234567890123);
    QCOMPARE(WindowModel::loadWindows(s).value("clean").toBool(), false);
    QCOMPARE(WindowModel::loadWindows(s).value("savedAt").toLongLong(), 1234567890123);
    // Sauberes Beenden.
    WindowModel::storeWindows(s, wins, 0, 2, backupDir, true, 1234567890999);
    QCOMPARE(WindowModel::loadWindows(s).value("clean").toBool(), true);
    QCOMPARE(WindowModel::loadWindows(s).value("savedAt").toLongLong(), 1234567890999);
    // Ohne Zeitangabe steht die Uhrzeit des Schreibens.
    const qint64 before = QDateTime::currentMSecsSinceEpoch();
    WindowModel::storeWindows(s, wins, 0, 2, backupDir, false);
    QVERIFY(WindowModel::loadWindows(s).value("savedAt").toLongLong() >= before);

    // Am Modell: Der Takt vermerkt „nicht sauber“, das Beenden „sauber“ — und der erste
    // Takt einer neuen Instanz nimmt den Vermerk des vorigen Endes zurück.
    QStandardPaths::setTestModeEnabled(true);
    QCoreApplication::setOrganizationName(QStringLiteral("qtmux-test"));
    QCoreApplication::setApplicationName(QStringLiteral("tst_windowmodel-hardend"));
    { QSettings clear; clear.clear(); }
    WindowModel m;
    QVERIFY(m.writeWindowsIfChanged(wins, 0, 2));
    QCOMPARE(m.readWindows().value("clean").toBool(), false);
    m.writeWindows(wins, 0, 2);
    QCOMPARE(m.readWindows().value("clean").toBool(), true);
    WindowModel next;
    QVERIFY(next.writeWindowsIfChanged(wins, 0, 2));
    QCOMPARE(next.readWindows().value("clean").toBool(), false);
    { QSettings clear; clear.clear(); }
}

#include "tst_windowmodel.moc"
