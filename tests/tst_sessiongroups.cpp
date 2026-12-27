#include <QtTest>
#include "TestSpeaks.h"
#include <QSignalSpy>
#include <QSettings>
#include <QTemporaryDir>
#include "SessionModel.h"
#include "Session.h"
#include "ITerminalBackend.h"

#include <cstddef>
#include <cstdlib>
#include <new>

using namespace qtmux;

// Für closedSessionNeverTakesTheNextOneAlong: Solange `s_reuse` gilt, bekommt jede Sitzung denselben Platz. Ob der Speicher eine
// Adresse von allein wieder vergibt, ist Zufall (unter Windows gemessen: 0 mal in 23 Runden zu je 32 Sitzungen).
namespace {
alignas(std::max_align_t) unsigned char s_place[sizeof(Session)];
bool s_reuse = false, s_taken = false;
}
void *operator new(std::size_t size)
{
    if (s_reuse && !s_taken && size == sizeof(Session)) {
        s_taken = true;
        return s_place;
    }
    if (void *p = std::malloc(size ? size : 1)) return p;
    throw std::bad_alloc();
}
void operator delete(void *p) noexcept
{
    if (p == s_place) s_taken = false;
    else std::free(p);
}
void operator delete(void *p, std::size_t) noexcept { operator delete(p); }

// Sitzungsgruppen (QTMUX-42): Die Sidebar zeigt Gruppen über ListView-Sections,
// und die setzen zusammenhängende Blöcke voraus. Diese Blockbildung ist deshalb
// Aufgabe des Models — hier getestet, weil sie in der GUI nur mühsam zu prüfen
// und leicht zu zerstören ist (jedes Zuordnen und Ziehen greift ein).
class TestSessionGroups : public QObject {
    Q_OBJECT
private slots:
    void closedSessionNeverTakesTheNextOneAlong_data();
    void closedSessionNeverTakesTheNextOneAlong();
    void initTestCase();
    void init();
    void statusBarCounters();
    void groupsFormContiguousBlocks();
    void firstMemberStaysInPlace();
    void newGroupLeavesForeignBlockIntact();
    void dragAdoptsNeighbourGroup();
    void removeFromGroupNotifiesFinalRow();
    void moveGroupReordersBlock();
    void renameMergesAndDissolves();
    void groupSurvivesSaveAndRestore();
    void hyperlinkAnnouncementIsOptIn();
    void uidIsWellFormedAndValidated();
    void storedUidComesBackOnceAndOnlyOnce();
    void uidReachesTheShellEnvironment();
    void restoreReportCountsAgentsAndFollowsTheSessions();

private:
    QTemporaryDir m_settings;

    /// Gruppen aller Zeilen in Sidebar-Reihenfolge — das ist die Größe, auf die
    /// es ankommt (Reihenfolge + Zuordnung in einem).
    static QStringList layout(const SessionModel &m) {
        QStringList out;
        for (const Session *s : m.sessions()) out << s->group();
        return out;
    }
    /// Alle Titel/IDs in Reihenfolge, um Verschiebungen nachzuweisen.
    static QList<int> ids(const SessionModel &m) {
        QList<int> out;
        for (const Session *s : m.sessions()) out << s->id();
        return out;
    }
};

void TestSessionGroups::initTestCase() {
    // Eigene Einstellungen je Prozess: Der Persistenztest darf keine echte Sitzungsliste
    // überschreiben, und zwei Suiten zugleich nicht die der anderen (gemessen: 14 von 25 rot).
    QVERIFY(m_settings.isValid());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_settings.path());
    QCoreApplication::setOrganizationName(QStringLiteral("QTmux"));
    QCoreApplication::setApplicationName(QStringLiteral("QTmuxGroupsTest"));
}

void TestSessionGroups::init() {
    QSettings().clear();
}

// Aggregat-Zähler der Statusleiste (Design 1a, Teil B): wie viele Sessions warten auf
// Eingabe bzw. melden einen Fehler. Gezählt wird die selbst gemeldete Activity — der
// Startwert Running darf NICHT als „wartet" durchgehen (Gegenprobe unten).
void TestSessionGroups::statusBarCounters() {
    SessionModel m;
    for (int i = 0; i < 3; ++i) QVERIFY(m.createShellSession() >= 0);
    QCOMPARE(m.count(), 3);
    // Frisch angelegt: niemand wartet, niemand meldet Fehler.
    QCOMPARE(m.waitingCount(), 0);
    QCOMPARE(m.errorCount(), 0);

    auto *s0 = qobject_cast<Session *>(m.sessionAt(0));
    auto *s1 = qobject_cast<Session *>(m.sessionAt(1));
    auto *s2 = qobject_cast<Session *>(m.sessionAt(2));
    QVERIFY(s0 && s1 && s2);

    QSignalSpy spy(&m, &SessionModel::countersChanged);
    s0->requestActivity(QStringLiteral("waiting"));
    s1->requestActivity(QStringLiteral("waiting"));
    s2->requestActivity(QStringLiteral("error"));
    QCOMPARE(m.waitingCount(), 2);
    QCOMPARE(m.errorCount(), 1);
    QVERIFY(spy.count() >= 3);      // die Anzeige wird über countersChanged angestoßen

    // Zurück auf „arbeitet": beide Zähler müssen wieder fallen — sonst bliebe in der
    // Statusleiste für immer „1 Fehler" stehen.
    s2->requestActivity(QStringLiteral("busy"));
    QCOMPARE(m.errorCount(), 0);
    QCOMPARE(m.waitingCount(), 2);

    // Gegenprobe: Schließen einer wartenden Session senkt den Zähler.
    m.closeSession(0);
    QCOMPARE(m.waitingCount(), 1);
}

// Vier Sessions, zwei davon in dieselbe Gruppe: die Gruppe muss danach ein
// zusammenhängender Block sein, egal wie verstreut die Zeilen vorher lagen.
void TestSessionGroups::groupsFormContiguousBlocks() {
    SessionModel m;
    for (int i = 0; i < 4; ++i) QVERIFY(m.createShellSession() >= 0);
    const QList<int> before = ids(m);

    m.setSessionGroup(0, QStringLiteral("Release"));
    m.setSessionGroup(2, QStringLiteral("Release"));

    const QStringList l = layout(m);
    QCOMPARE(l.count(QStringLiteral("Release")), 2);
    // Beide Mitglieder stehen nebeneinander.
    QCOMPARE(l.indexOf(QStringLiteral("Release")) + 1,
             l.lastIndexOf(QStringLiteral("Release")));
    // Und in der Reihenfolge ihrer Zuordnung (erst 0, dann die verschobene).
    QCOMPARE(ids(m).at(l.indexOf(QStringLiteral("Release"))), before.at(0));
    QCOMPARE(m.groupSize(QStringLiteral("Release")), 2);
    QCOMPARE(m.groups(), QStringList{QStringLiteral("Release")});
}

// Die erste Zuordnung darf die Kachel nicht wegspringen lassen: solange sie
// keinen fremden Block zerreißt, bleibt sie stehen, wo der Nutzer sie sieht.
void TestSessionGroups::firstMemberStaysInPlace() {
    SessionModel m;
    for (int i = 0; i < 3; ++i) QVERIFY(m.createShellSession() >= 0);
    const QList<int> before = ids(m);

    m.setSessionGroup(1, QStringLiteral("Doku"));

    QCOMPARE(ids(m), before);
    QCOMPARE(layout(m), (QStringList{QString(), QStringLiteral("Doku"), QString()}));
}

// Liegt die Zeile mitten in einem fremden Block, muss sie ihn beim Umgruppieren
// verlassen — sonst erschiene die fremde Gruppe in der Sidebar zweimal.
void TestSessionGroups::newGroupLeavesForeignBlockIntact() {
    SessionModel m;
    for (int i = 0; i < 4; ++i) QVERIFY(m.createShellSession() >= 0);
    for (int i = 0; i < 3; ++i) m.setSessionGroup(i, QStringLiteral("A"));
    QCOMPARE(layout(m).mid(0, 3),
             (QStringList{QStringLiteral("A"), QStringLiteral("A"), QStringLiteral("A")}));

    m.setSessionGroup(1, QStringLiteral("B"));   // mitten aus dem A-Block heraus

    const QStringList l = layout(m);
    QCOMPARE(l.count(QStringLiteral("A")), 2);
    QCOMPARE(l.indexOf(QStringLiteral("A")) + 1, l.lastIndexOf(QStringLiteral("A")));
    QCOMPARE(l.count(QStringLiteral("B")), 1);
}

// Ziehen in einen Gruppenblock nimmt die Session in die Gruppe auf — das ist die
// einzige Stelle, an der eine Bewegung die Zuordnung ändern darf.
void TestSessionGroups::dragAdoptsNeighbourGroup() {
    SessionModel m;
    for (int i = 0; i < 3; ++i) QVERIFY(m.createShellSession() >= 0);
    m.setSessionGroup(0, QStringLiteral("Team"));
    m.setSessionGroup(1, QStringLiteral("Team"));
    QCOMPARE(layout(m).at(2), QString());

    m.moveSession(2, 1);   // ungruppierte Kachel mitten in den Team-Block ziehen

    QCOMPARE(m.groupSize(QStringLiteral("Team")), 3);
    QCOMPARE(layout(m), (QStringList{QStringLiteral("Team"), QStringLiteral("Team"),
                                     QStringLiteral("Team")}));

    // Und wieder heraus: ans Ende gezogen, wo niemand mehr eine Gruppe hat …
    m.setSessionGroup(2, QString());
    QCOMPARE(m.groupSize(QStringLiteral("Team")), 2);
}

// Bug-Regression: Wird eine Session aus einer Gruppe genommen und dabei umsortiert,
// muss die dataChanged-Benachrichtigung am ENDGÜLTIGEN Index (nach dem Move) kommen.
// Andernfalls (dataChanged VOR dem beginMoveRows) cachte der ListView-Delegate beim
// direkt folgenden Move den alten Gruppenwert wieder ein → Farbmarke/Einrückung blieben
// sporadisch stehen, obwohl das Model bereits stimmte.
void TestSessionGroups::removeFromGroupNotifiesFinalRow() {
    SessionModel m;
    for (int i = 0; i < 3; ++i) QVERIFY(m.createShellSession() >= 0);
    m.setSessionGroup(0, QStringLiteral("X"));
    m.setSessionGroup(1, QStringLiteral("X"));   // Layout: X X ""
    const int idB = m.sessions().at(1)->id();

    const int groupRole = m.roleNames().key("group", -1);
    QVERIFY(groupRole >= 0);

    QSignalSpy spy(&m, &QAbstractItemModel::dataChanged);
    m.setSessionGroup(1, QString());             // B aus Gruppe X nehmen → wird verschoben

    // B ist jetzt ungruppiert und aus dem X-Block heraus (X bleibt zusammenhängend).
    QCOMPARE(m.groupSize(QStringLiteral("X")), 1);
    int finalRowB = -1;
    for (int i = 0; i < m.count(); ++i)
        if (m.sessions().at(i)->id() == idB) { finalRowB = i; break; }
    QVERIFY(finalRowB >= 0);
    QVERIFY(m.sessions().at(finalRowB)->group().isEmpty());

    // Das LETZTE dataChanged mit der group-Rolle muss auf B's endgültige Zeile zeigen.
    int lastRow = -1;
    for (const QList<QVariant> &args : spy) {
        const QList<int> roles = args.at(2).value<QList<int>>();
        if (roles.contains(groupRole))
            lastRow = args.at(0).value<QModelIndex>().row();
    }
    QCOMPARE(lastRow, finalRowB);
}

// moveGroup verschiebt eine ganze Gruppe als Block über die benachbarte Sektion; die
// Mitglieder bleiben zusammenhängend und identisch, nur die Blockreihenfolge ändert sich.
void TestSessionGroups::moveGroupReordersBlock() {
    SessionModel m;
    for (int i = 0; i < 4; ++i) QVERIFY(m.createShellSession() >= 0);
    m.setSessionGroup(0, QStringLiteral("A"));
    m.setSessionGroup(1, QStringLiteral("A"));
    m.setSessionGroup(2, QStringLiteral("B"));
    m.setSessionGroup(3, QStringLiteral("B"));
    const QStringList AABB{"A","A","B","B"};
    QCOMPARE(layout(m), AABB);
    // IDs der A-Mitglieder merken (müssen erhalten bleiben, nur die Position ändert sich).
    QList<int> aIds;
    for (int i = 0; i < m.count(); ++i)
        if (m.sessions().at(i)->group() == QLatin1String("A")) aIds << m.sessions().at(i)->id();

    m.moveGroup(QStringLiteral("A"), 1);          // A nach unten → über den B-Block
    QCOMPARE(layout(m), (QStringList{"B","B","A","A"}));
    QList<int> aIdsAfter;
    for (int i = 0; i < m.count(); ++i)
        if (m.sessions().at(i)->group() == QLatin1String("A")) aIdsAfter << m.sessions().at(i)->id();
    QCOMPARE(aIdsAfter, aIds);                     // dieselben Mitglieder, nur verschoben

    m.moveGroup(QStringLiteral("A"), -1);          // wieder hoch → Ausgangslage
    QCOMPARE(layout(m), AABB);

    m.moveGroup(QStringLiteral("A"), -1);          // schon ganz oben → No-op
    QCOMPARE(layout(m), AABB);

    m.moveGroup(QStringLiteral("Gibtsnicht"), 1);  // unbekannte Gruppe → No-op
    QCOMPARE(layout(m), AABB);

    // Direkter moveGroupToRow (Header-Drag-Pfad): A auf eine Zeile im B-Block fallen
    // lassen → A landet hinter B.
    m.moveGroupToRow(QStringLiteral("A"), 3);
    QCOMPARE(layout(m), (QStringList{"B","B","A","A"}));
    // Auf die eigene Gruppe fallen lassen → No-op.
    m.moveGroupToRow(QStringLiteral("A"), 2);
    QCOMPARE(layout(m), (QStringList{"B","B","A","A"}));
}

// Umbenennen zieht alle Mitglieder mit; auf einen bereits vergebenen Namen
// verschmelzen die Blöcke, ein leerer Name löst die Gruppe auf.
void TestSessionGroups::renameMergesAndDissolves() {
    SessionModel m;
    for (int i = 0; i < 4; ++i) QVERIFY(m.createShellSession() >= 0);
    m.setSessionGroup(0, QStringLiteral("Alt"));
    m.setSessionGroup(1, QStringLiteral("Alt"));
    m.setSessionGroup(2, QStringLiteral("Andere"));

    m.renameGroup(QStringLiteral("Alt"), QStringLiteral("Neu"));
    QCOMPARE(m.groupSize(QStringLiteral("Neu")), 2);
    QCOMPARE(m.groupSize(QStringLiteral("Alt")), 0);

    m.renameGroup(QStringLiteral("Andere"), QStringLiteral("Neu"));   // verschmelzen
    QCOMPARE(m.groupSize(QStringLiteral("Neu")), 3);
    const QStringList l = layout(m);
    QCOMPARE(l.indexOf(QStringLiteral("Neu")) + 2, l.lastIndexOf(QStringLiteral("Neu")));

    m.renameGroup(QStringLiteral("Neu"), QString());                  // auflösen
    QVERIFY(m.groups().isEmpty());
}

// Die Zuordnung muss einen Neustart überleben — sie ist Teil der Sitzungsliste.
void TestSessionGroups::groupSurvivesSaveAndRestore() {
    {
        SessionModel m;
        for (int i = 0; i < 3; ++i) QVERIFY(m.createShellSession() >= 0);
        m.setSessionGroup(0, QStringLiteral("Release 1.5"));
        m.setSessionGroup(1, QStringLiteral("Release 1.5"));
        m.saveState();
    }
    SessionModel restored;
    QCOMPARE(restored.restoreState() >= -1, true);
    QCOMPARE(restored.count(), 3);
    QCOMPARE(restored.groupSize(QStringLiteral("Release 1.5")), 2);
    // Blockbildung bleibt erhalten, ohne dass beim Restore umsortiert wird.
    const QStringList l = layout(restored);
    QCOMPARE(l.at(0), QStringLiteral("Release 1.5"));
    QCOMPARE(l.at(1), QStringLiteral("Release 1.5"));
    QCOMPARE(l.at(2), QString());
}

// Hyperlinks ankündigen: Die Umgebungsvariable gibt es nur auf Wunsch, und der Schalter steht
// als Vorgabe auf AUS. Sie verändert das Verhalten fremder Programme (auch beim Schreiben in
// Dateien und Pipes), das entscheidet der Anwender.
void TestSessionGroups::hyperlinkAnnouncementIsOptIn() {
    SessionModel m;
    QVERIFY(!m.announceHyperlinks());
    QCOMPARE(SessionModel::shellEnvironment(7, false), QStringList{QStringLiteral("QTMUX_SESSION_ID=7")});
    QCOMPARE(SessionModel::shellEnvironment(7, true),
             (QStringList{QStringLiteral("QTMUX_SESSION_ID=7"), QStringLiteral("FORCE_HYPERLINK=1")}));
    QSignalSpy changed(&m, &SessionModel::announceHyperlinksChanged);
    m.setAnnounceHyperlinks(true);
    m.setAnnounceHyperlinks(true);
    QCOMPARE(changed.count(), 1);
    QVERIFY(m.announceHyperlinks());
}

// QTMUX-166: Die Sitzungsnummer ist ein Zähler der laufenden Anwendung; nach einem
// Neustart trägt dieselbe Sitzung eine andere. Die dauerhafte Kennung bleibt.
void TestSessionGroups::uidIsWellFormedAndValidated() {
    Session a, b;
    QVERIFY(Session::isValidUid(a.uid()));
    QVERIFY(a.uid() != b.uid());
    const QString own = a.uid();
    const QString good = QStringLiteral("0f8fad5b-d9cb-469f-a165-70867728950e");
    // Abgelehnt wird alles, was nicht genau die eigene Schreibweise ist — die Kennung
    // kommt aus dem gespeicherten Stand und geht in eine Umgebungsvariable.
    for (const QString &bad : {QString(), QStringLiteral("x"), QStringLiteral("{") + good + QStringLiteral("}"),
                               good.toUpper(), good.left(35), good + QStringLiteral("0"),
                               QStringLiteral("0f8fad5b-d9cb-469f-a165-70867728950;"),
                               QStringLiteral("0f8fad5bd9cb-469f-a165-70867728950e0"),
                               QStringLiteral("00000000-0000-0000-0000-000000000000")}) {
        QVERIFY2(!Session::isValidUid(bad), qPrintable(bad));
        QVERIFY2(!a.setUid(bad), qPrintable(bad));
        QCOMPARE(a.uid(), own);
    }
    QVERIFY(a.setUid(good));
    QCOMPARE(a.uid(), good);
}

void TestSessionGroups::storedUidComesBackOnceAndOnlyOnce() {
    const QString stored = QStringLiteral("0f8fad5b-d9cb-469f-a165-70867728950e");
    SessionModel m;
    m.setNextSessionUid(stored);
    const int first = m.createSerialSession(QStringLiteral("/dev/qtmux-gibt-es-nicht"), 9600);
    QVERIFY(first >= 0);
    QCOMPARE(m.sessions().at(first)->uid(), stored);
    QCOMPARE(m.sessionConfig(first).value(QStringLiteral("sessionUid")).toString(), stored);
    // Verbraucht: Die nächste Sitzung erbt sie nicht.
    const int second = m.createSerialSession(QStringLiteral("/dev/qtmux-gibt-es-nicht"), 9600);
    QVERIFY(second >= 0);
    QVERIFY(m.sessions().at(second)->uid() != stored);
    QVERIFY(Session::isValidUid(m.sessions().at(second)->uid()));
    // Ein doppelter Eintrag im gespeicherten Stand: Die Kennung trägt schon eine
    // laufende Sitzung, die zweite bekommt eine eigene.
    m.setNextSessionUid(stored);
    const int third = m.createSerialSession(QStringLiteral("/dev/qtmux-gibt-es-nicht"), 9600);
    QVERIFY(m.sessions().at(third)->uid() != stored);
    // Unbrauchbares aus dem gespeicherten Stand: eigene, wohlgeformte Kennung.
    m.setNextSessionUid(QStringLiteral("$(reboot)"));
    const int fourth = m.createSerialSession(QStringLiteral("/dev/qtmux-gibt-es-nicht"), 9600);
    QVERIFY(Session::isValidUid(m.sessions().at(fourth)->uid()));
    // Drei verschiedene neben der gespeicherten.
    QSet<QString> all;
    for (const Session *s : m.sessions()) all << s->uid();
    QCOMPARE(all.size(), m.count());

    // Verbraucht heißt verbraucht: Ist die Sitzung mit der gespeicherten Kennung wieder
    // fort, erbt eine spätere, fremde sie nicht.
    SessionModel m2;
    m2.setNextSessionUid(stored);
    const int only = m2.createSerialSession(QStringLiteral("/dev/qtmux-gibt-es-nicht"), 9600);
    QCOMPARE(m2.sessions().at(only)->uid(), stored);
    m2.closeSession(only);
    QCOMPARE(m2.count(), 0);
    const int later = m2.createSerialSession(QStringLiteral("/dev/qtmux-gibt-es-nicht"), 9600);
    QVERIFY(m2.sessions().at(later)->uid() != stored);
}

void TestSessionGroups::uidReachesTheShellEnvironment() {
    QCOMPARE(SessionModel::shellEnvironment(7, false, QStringLiteral("u-1")),
             (QStringList{QStringLiteral("QTMUX_SESSION_ID=7"), QStringLiteral("QTMUX_SESSION_UID=u-1")}));
    QCOMPARE(SessionModel::shellEnvironment(7, true, QStringLiteral("u-1")).size(), 3);
#if !defined(Q_OS_WIN)
    // … und kommt in einer echten Shell an, VOR deren erstem Befehl.
    const QString stored = QStringLiteral("0f8fad5b-d9cb-469f-a165-70867728950e");
    SessionModel m;
    m.setNextSessionUid(stored);
    const int row = m.createShellSession(QString(), QStringLiteral("/bin/sh"));
    QVERIFY(row >= 0);
    Session *s = m.sessions().at(row);
    s->write("echo \"KENNUNG=<$QTMUX_SESSION_UID>\"\r");
    bool seen = false;
    for (int i = 0; i < 100 && !seen; ++i) {
        QTest::qWait(100);
        seen = s->screenText().contains(QStringLiteral("KENNUNG=<") + stored + QStringLiteral(">"));
    }
    QVERIFY2(seen, qPrintable(s->screenText()));
#endif
}

// QTMUX-166, Wiederherstellungsbericht im Modell: gezählt werden Agenten; „betroffen“ ist
// eine Sitzung nur, solange sie auch jetzt nicht exakt wiederherstellbar wäre.
void TestSessionGroups::restoreReportCountsAgentsAndFollowsTheSessions() {
    const QString ref = QStringLiteral("0f8fad5b-d9cb-469f-a165-70867728950e");
    SessionModel m;
    QSignalSpy changed(&m, &SessionModel::restoreReportChanged);
    auto add = [&m] { return m.createSerialSession(QStringLiteral("/dev/qtmux-gibt-es-nicht"), 9600); };
    const int plain = add();          // Sitzung ohne Agent
    const int exact = add();          // mit Kennung fortgesetzt
    const int fresh = add();          // Kennung war nicht bekannt
    const int failed = add();         // Fortsetzen gescheitert

    // Die erste Eingabe des Menschen erreicht das Modell (die Hinweiszeile zählt ab da
    // ihre 15 s); eine Taste, die nichts stehen lässt (Enter), meldet nichts.
    {
        QSignalSpy typed(&m, &SessionModel::ownerTyped);
        m.sessions().at(plain)->writeFromUser("\r");
        QCOMPARE(typed.count(), 0);
        m.sessions().at(plain)->writeFromUser("l");
        QCOMPARE(typed.count(), 1);
        m.sessions().at(plain)->writeFromUser("\r");   // abgeschickt: kein zweites Mal
        QCOMPARE(typed.count(), 1);
    }
    m.markRestoredAgent(exact, QStringLiteral("claude"), QStringLiteral("claude --model a"), ref, true);
    m.markRestoredAgent(fresh, QStringLiteral("claude"), QStringLiteral("claude --model b"), QString(), false);
    m.markRestoredAgent(failed, QStringLiteral("claude"), QStringLiteral("claude --model c"),
                        QStringLiteral("1f8fad5b-d9cb-469f-a165-70867728950e"), true);
    m.setRestoreOutcome(exact, 1, 1);
    m.setRestoreOutcome(fresh, 2, 2);     // nicht exakt, aber so war es angezeigt
    m.setRestoreOutcome(failed, 9, 1);    // angezeigt war „exakt“
    QVERIFY(changed.count() >= 3);

    // Die Brücke zum Hauptfenster liefert das Ergebnis mit dem Plan.
    QCOMPARE(m.agentRestorePlan(QStringLiteral("claude"), 3, ref, false, false).value("outcome").toInt(), 1);
    QCOMPARE(m.agentRestorePlan(QStringLiteral("claude"), 3, QString(), false, false).value("outcome").toInt(), 2);
    QCOMPARE(m.agentRestorePlan(QStringLiteral("claude"), 3, QString(), true, false).value("outcome").toInt(), 3);
    QCOMPARE(m.agentRestorePlan(QStringLiteral("claude"), 3, QString(), true, true).value("outcome").toInt(), 5);

    // Vorhersage je Sitzung: dieselbe Regel wie der nächste Start.
    QCOMPARE(m.restorePrediction(plain, 3, true), 0);
    QCOMPARE(m.restorePrediction(exact, 3, true), 1);
    QCOMPARE(m.restorePrediction(fresh, 3, true), 2);
    QCOMPARE(m.restorePrediction(exact, 1, true), 4);    // „jüngste im Verzeichnis“
    QCOMPARE(m.restorePrediction(exact, 0, true), 7);    // „nicht fortsetzen“
    QCOMPARE(m.restorePrediction(exact, 3, false), 7);   // Agenten kommen gar nicht zurück
    QCOMPARE(m.restorePrediction(plain, 3, false), 0);
    QCOMPARE(m.restorePrediction(99, 3, true), 0);

    QVariantMap r = m.restoreReport(3, true);
    QCOMPARE(r.value("agents").toInt(), 3);
    QCOMPARE(r.value("exact").toInt(), 1);
    QCOMPARE(r.value("notExact").toInt(), 2);
    QCOMPARE(r.value("surprises").toInt(), 1);
    QVERIFY(r.value("showsNotice").toBool());
    const QVariantList items = r.value("items").toList();
    QCOMPARE(items.size(), 2);
    QCOMPARE(items.at(0).toMap().value("sessionId").toInt(), m.sessions().at(fresh)->id());
    QCOMPARE(items.at(0).toMap().value("outcome").toInt(), 2);
    QVERIFY(!items.at(0).toMap().value("surprise").toBool());
    QCOMPARE(items.at(1).toMap().value("sessionId").toInt(), m.sessions().at(failed)->id());
    QVERIFY(items.at(1).toMap().value("surprise").toBool());
    // Betroffen ist nur, wer auch JETZT nicht exakt wiederherstellbar wäre: Die Sitzung
    // mit dem gescheiterten Fortsetzen trägt ihre Kennung weiter, die frische keine.
    QCOMPARE(r.value("affected").toInt(), 1);
    QVERIFY(items.at(0).toMap().value("stillOpen").toBool());
    QVERIFY(!items.at(1).toMap().value("stillOpen").toBool());

    // Meldet der Agent seine Kennung, ist die Sitzung nicht mehr betroffen — der Eintrag
    // im Bericht bleibt (er sagt, was beim Start geschah).
    const int before = changed.count();
    m.setAgentSessionRef(fresh, ref);
    QVERIFY(changed.count() > before);
    r = m.restoreReport(3, true);
    QCOMPARE(r.value("affected").toInt(), 0);
    QCOMPARE(r.value("notExact").toInt(), 2);
    // Ohne Überraschung keine Hinweiszeile.
    m.setRestoreOutcome(failed, 1, 1);
    r = m.restoreReport(3, true);
    QCOMPARE(r.value("surprises").toInt(), 0);
    QVERIFY(!r.value("showsNotice").toBool());
    QCOMPARE(r.value("exact").toInt(), 2);
}

// Eine geschlossene Sitzung meldet noch aus ihrem Destruktor „Closed“. Der verzögerte Aufruf
// daraus darf nie die nächste Sitzung treffen, auch wenn sie dieselbe Speicheradresse bekommt.
void TestSessionGroups::closedSessionNeverTakesTheNextOneAlong_data() {
    QTest::addColumn<bool>("endsByItself");
    QTest::addRow("geschlossen, meldet aus dem Destruktor") << false;
    QTest::addRow("endet selbst, geschlossen, bevor der Aufruf dran ist") << true;
}
void TestSessionGroups::closedSessionNeverTakesTheNextOneAlong() {
    QFETCH(bool, endsByItself);
    class NullBackend final : public ITerminalBackend {
    public:
        bool start(int, int) override { setState(BackendState::Running); return true; }
        void write(const QByteArray &) override {}
        void resize(int, int) override {}
        void terminate() override { setState(BackendState::Closed); }
        ~NullBackend() override { terminate(); }
        qint64 processId() const override { return -1; }
    };
    SessionModel m;
    NullBackend *backend = nullptr;
    auto add = [&] {
        auto *s = static_cast<Session *>(m.sessionAt(m.createSerialSession(QStringLiteral("qtmux-test-kein-port"), 9600)));
        s->attachBackend(backend = new NullBackend, Session::Type::Shell, 80, 24);
        s->start(80, 24);
        return s;
    };
    add();
    // Beide Sitzungen kommen auf denselben Platz (operator new oben); dazwischen läuft kein Ereignis.
    const auto normal = qScopeGuard([] { s_reuse = false; });
    s_reuse = true;
    const quintptr old = quintptr(add());
    QCOMPARE(old, quintptr(s_place));
    if (endsByItself) backend->terminate();
    m.closeSession(1);
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    const Session *next = add();
    QCOMPARE(quintptr(next), old);
    const int id = next->id();
    QCoreApplication::processEvents();
    QCOMPARE(m.count(), 2);
    QCOMPARE(m.sessions().at(1)->id(), id);
}

QTEST_MAIN(TestSessionGroups)
#include "tst_sessiongroups.moc"
