#include <QtTest>

#include "RoleEnforce.h"

/// Rechte-Regel durchsetzen, Kern (QTMUX-169, Stufe 4, Teil 5): Schalter für nicht erkannte
/// Aufrufer, „ändert nichts“, Texte je Grund und das Urteil als Tabelle über Modus, Bestand,
/// Aufrufer und Ablehnungsart.
namespace qtmux {

using hierarchy::Membership;
using hierarchy::NodeKind;
using hierarchy::NodeRef;
using hierarchy::Role;
using roleaccess::Caller;
using roleaccess::Reason;
using roleaudit::Denial;
using roleaudit::Evaluation;
using roleaudit::Mode;
using roleenforce::UnknownCaller;

namespace {

hierarchy::Hierarchy bestand()
{
    hierarchy::Hierarchy h;
    hierarchy::Project p;
    p.id = QStringLiteral("P1");
    p.name = QStringLiteral("Eins");
    p.shortName = QStringLiteral("E1");
    h.upsertProject(p);
    h.setMembership(Membership{QStringLiteral("w"), NodeRef{NodeKind::Project, "P1"}, Role::Worker, {}});
    return h;
}

Evaluation denied(mcptoolroles::TargetKind k, Reason r = Reason::NotControllable)
{
    Denial d;
    d.targetKind = k;
    d.decision.allowed = false;
    d.decision.reason = r;
    Evaluation ev;
    ev.denials << d;
    return ev;
}

}  // namespace

class TestRoleEnforce : public QObject {
    Q_OBJECT
private slots:
    void unknownCallerKeys()
    {
        QCOMPARE(roleenforce::unknownCallerFromKey(""), UnknownCaller::Allow);
        QCOMPARE(roleenforce::unknownCallerFromKey("quatsch"), UnknownCaller::Allow);
        QCOMPARE(roleenforce::unknownCallerFromKey(" READ "), UnknownCaller::Read);
        QCOMPARE(roleenforce::unknownCallerFromKey("deny"), UnknownCaller::Deny);
        for (UnknownCaller u : {UnknownCaller::Allow, UnknownCaller::Read, UnknownCaller::Deny})
            QCOMPARE(roleenforce::unknownCallerFromKey(roleenforce::unknownCallerKey(u)), u);
        QCOMPARE(QString::fromLatin1(roleenforce::kUnknownCallerKey), QStringLiteral("roles/unknownCaller"));
    }

    void changesNothing_data()
    {
        QTest::addColumn<QString>("tool");
        QTest::addColumn<bool>("readOnly");
        for (const char *t : {"list_sessions", "list_windows", "get_layout", "read_screen", "list_tasks",
                              "list_team", "list_subscriptions", "get_server_info", "list_profiles",
                              "whoami", "message_status"})
            QTest::newRow(t) << QString::fromLatin1(t) << true;
        for (const char *t : {"send_text", "send_keys", "send_message", "queue_text", "create_session",
                              "close_session", "focus_window", "set_theme", "post_event", "set_activity",
                              "subscribe_events", "wait_for_events", "await_events", "await_message",
                              "task_assign", "task_report", "task_verdict", "task_release",
                              "task_request_exception", "set_agent_session", "rename_window", "xyz"})
            QTest::newRow(t) << QString::fromLatin1(t) << false;
    }
    void changesNothing()
    {
        QFETCH(QString, tool);
        QFETCH(bool, readOnly);
        QCOMPARE(roleenforce::changesNothing(tool), readOnly);
    }

    void everyReasonHasAText()
    {
        for (int i = int(Reason::StructureHumanOnly); i <= int(Reason::FocusHumanOnly); ++i)
            QVERIFY2(!roleenforce::reasonText(Reason(i)).isEmpty(), qPrintable(roleaccess::reasonKey(Reason(i))));
        QVERIFY(roleenforce::reasonText(Reason::None).isEmpty());
    }

    void verdictForm()
    {
        const auto v = roleenforce::judge(Mode::Enforce, UnknownCaller::Allow, bestand(), Caller::session("w"),
                                          "send_text", denied(mcptoolroles::TargetKind::Session));
        QVERIFY(v.refused);
        const QJsonObject o = v.toJson();
        QCOMPARE(o.keys(), (QStringList{"error", "message", "reason"}));
        QCOMPARE(o.value("error").toString(), QStringLiteral("role-denied"));
        QCOMPARE(o.value("reason").toString(), QStringLiteral("not-controllable"));
        QCOMPARE(o.value("message").toString(), roleenforce::reasonText(Reason::NotControllable));
    }

    /// D2: dieselbe Ablehnung, Wort für Wort, für die drei Fälle.
    void unseenTargetsLookAlike()
    {
        const hierarchy::Hierarchy h = bestand();
        const Caller w = Caller::session("w");
        const auto run = [&](const Evaluation &ev) {
            return roleenforce::judge(roleaudit::Mode::Enforce, roleenforce::UnknownCaller::Allow, h, w,
                                      QStringLiteral("read_screen"), ev).toJson();
        };
        Evaluation missing;
        missing.errors << roleaudit::EvalError{1, QStringLiteral("target-unresolved"), QStringLiteral("session 9999")};
        const QJsonObject a = run(denied(mcptoolroles::TargetKind::Session, Reason::NotVisible));
        QCOMPARE(run(denied(mcptoolroles::TargetKind::Session, Reason::TargetOutsideHierarchy)), a);
        QCOMPARE(run(missing), a);
        QVERIFY(!a.value("message").toString().contains(QStringLiteral("9999")));
    }

    /// Befunde der Sicherheitsprüfung: Eine leere Gruppe sieht aus wie eine verborgene, und bei
    /// mehreren Zielen entscheidet nicht die Reihenfolge, ob ein genauer Grund hinausgeht.
    void unseenAcrossTheWholeCall()
    {
        hierarchy::Hierarchy h = bestand();
        hierarchy::Project p2;
        p2.id = QStringLiteral("P2");
        p2.name = QStringLiteral("Zwei");
        p2.shortName = QStringLiteral("Z2");
        h.upsertProject(p2);
        h.setMembership(Membership{QStringLiteral("c"), NodeRef{NodeKind::Project, "P1"}, Role::Coordinator, {}});
        h.setMembership(Membership{QStringLiteral("x"), NodeRef{NodeKind::Project, "P2"}, Role::Worker, {}});
        const Caller w = Caller::session("w");
        const auto run = [&](const Evaluation &ev) {
            return roleenforce::judge(roleaudit::Mode::Enforce, roleenforce::UnknownCaller::Allow, h, w,
                                      QStringLiteral("set_window_group"), ev).reason;
        };
        auto denial = [](Reason r, const char *uid, int check) {
            Denial d;
            d.check = check;
            d.targetKind = mcptoolroles::TargetKind::Session;
            d.targetUid = QString::fromLatin1(uid);
            d.decision.reason = r;
            return d;
        };
        Evaluation empty;
        empty.denials << denial(Reason::EmptyTarget, "", 1);
        QCOMPARE(run(empty), QStringLiteral("not-visible"));
        // Bekanntes Ziel zuerst (der eigene Coordinator: melden ja, steuern nein), dann ein
        // unbekanntes bzw. eines, das es nicht gibt: nie der genaue Grund des ersten.
        Evaluation known;
        known.denials << denial(Reason::NotControllable, "c", 0);
        QCOMPARE(run(known), QStringLiteral("not-controllable"));
        Evaluation thenHidden = known;
        thenHidden.denials << denial(Reason::NotControllable, "x", 1);
        QCOMPARE(run(thenHidden), QStringLiteral("not-visible"));
        Evaluation thenMissing = known;
        thenMissing.errors << roleaudit::EvalError{1, QStringLiteral("target-unresolved"), QStringLiteral("window 77")};
        QCOMPARE(run(thenMissing), QStringLiteral("not-visible"));
        Evaluation thenEmpty = known;
        thenEmpty.denials << denial(Reason::EmptyTarget, "", 1);
        QCOMPARE(run(thenEmpty), QStringLiteral("not-visible"));
        // Ein optional genanntes Ziel, das es nicht gibt, neben einer Ablehnung am bekannten:
        // dieselbe Antwort wie für ein verborgenes (thenHidden).
        Evaluation namedMissing = known;
        namedMissing.namedButEmpty << 1;
        QCOMPARE(run(namedMissing), QStringLiteral("not-visible"));
        // Ohne Ablehnung lehnt das allein nicht ab (eine neue Gruppe anzulegen ist erlaubt).
        Evaluation onlyNamed;
        onlyNamed.namedButEmpty << 1;
        QCOMPARE(run(onlyNamed), QString());
        // Was von keinem Ziel abhängt, geht zuerst und gleich hinaus, wie es um das übrige steht.
        Evaluation create;
        create.denials << denial(Reason::CreateNotPermitted, "", 0);
        Evaluation createHidden = create;
        createHidden.denials << denial(Reason::NotVisible, "x", 1);
        Evaluation createKnown = create;
        createKnown.denials << denial(Reason::NotControllable, "c", 1);
        QCOMPARE(run(create), QStringLiteral("create-not-permitted"));
        QCOMPARE(run(createHidden), QStringLiteral("create-not-permitted"));
        QCOMPARE(run(createKnown), QStringLiteral("create-not-permitted"));
        Evaluation hiddenFirst;
        hiddenFirst.denials << denial(Reason::NotVisible, "x", 0) << denial(Reason::CreateNotPermitted, "", 1);
        QCOMPARE(run(hiddenFirst), QStringLiteral("create-not-permitted"));
    }

    void checkFailedRefuses()
    {
        const auto v = roleenforce::checkFailed();
        QVERIFY(v.refused);
        QCOMPARE(v.reason, QStringLiteral("role-check-failed"));
        QVERIFY(!v.message.isEmpty());
    }

    /// Die Tabelle: wer wird wann abgelehnt.
    void judgeTable_data()
    {
        QTest::addColumn<QString>("mode");
        QTest::addColumn<QString>("unknown");
        QTest::addColumn<bool>("setup");
        QTest::addColumn<QString>("caller");   // human | ? | w | ~w (nur behauptet)
        QTest::addColumn<QString>("tool");
        QTest::addColumn<QString>("denial");   // none | session | listing | error
        QTest::addColumn<QString>("expect");   // Grund oder leer = nicht abgelehnt

        // Bestandsschutz: log, off, leerer Bestand, der Mensch.
        QTest::newRow("log mit Ablehnung") << "log" << "deny" << true << "w" << "send_text" << "session" << "";
        QTest::newRow("off mit Ablehnung") << "off" << "deny" << true << "w" << "send_text" << "session" << "";
        QTest::newRow("log unbekannt deny") << "log" << "deny" << true << "?" << "send_text" << "none" << "";
        QTest::newRow("leerer Bestand") << "enforce" << "deny" << false << "w" << "send_text" << "session" << "";
        QTest::newRow("leerer Bestand unbekannt") << "enforce" << "deny" << false << "?" << "send_text" << "none" << "";
        QTest::newRow("Mensch") << "enforce" << "deny" << true << "human" << "send_text" << "session" << "";
        // Rolle.
        QTest::newRow("Rolle abgelehnt") << "enforce" << "allow" << true << "w" << "send_text" << "session" << "not-controllable";
        QTest::newRow("Rolle erlaubt") << "enforce" << "allow" << true << "w" << "send_text" << "none" << "";
        QTest::newRow("Auflistung kuerzen statt ablehnen") << "enforce" << "allow" << true << "w" << "list_sessions" << "listing" << "";
        // Nicht erkannt (E18).
        QTest::newRow("unbekannt wie heute") << "enforce" << "allow" << true << "?" << "send_text" << "none" << "";
        QTest::newRow("unbekannt lesen, liest") << "enforce" << "read" << true << "?" << "read_screen" << "none" << "";
        QTest::newRow("unbekannt lesen, schreibt") << "enforce" << "read" << true << "?" << "send_text" << "none" << "unknown-caller-read-only";
        QTest::newRow("unbekannt ablehnen") << "enforce" << "deny" << true << "?" << "whoami" << "none" << "unknown-caller";
        // Nur behauptet: unter allow wie die genannte Sitzung, sonst wie nicht erkannt (F20).
        QTest::newRow("behauptet allow, Regel greift") << "enforce" << "allow" << true << "~w" << "send_text" << "session" << "not-controllable";
        QTest::newRow("behauptet allow, erlaubt") << "enforce" << "allow" << true << "~w" << "send_text" << "none" << "";
        QTest::newRow("behauptet lesen, schreibt") << "enforce" << "read" << true << "~w" << "send_text" << "none" << "unknown-caller-read-only";
        QTest::newRow("behauptet lesen, liest") << "enforce" << "read" << true << "~w" << "list_sessions" << "none" << "";
        QTest::newRow("behauptet ablehnen") << "enforce" << "deny" << true << "~w" << "list_sessions" << "none" << "unknown-caller";
        QTest::newRow("erkannt bei deny") << "enforce" << "deny" << true << "w" << "send_text" << "none" << "";
        // Lieber nein als ungeprüft.
        // D2: Für eine Rolle sehen „gibt es nicht“, „außerhalb des Aufbaus“ und „nicht sichtbar“
        // gleich aus; ohne Rolle (kein begrenzter Blick) bleibt der genaue Grund.
        QTest::newRow("Prueffehler lehnt ab") << "enforce" << "allow" << true << "w" << "subscribe_events" << "error" << "not-visible";
        QTest::newRow("Prueffehler ohne Rolle") << "enforce" << "allow" << true << "n" << "subscribe_events" << "error" << "target-unresolved";
        QTest::newRow("anderer Pruefehler bleibt") << "enforce" << "allow" << true << "w" << "subscribe_events" << "error-exception" << "exception";
        QTest::newRow("Rolle, nicht sichtbar") << "enforce" << "allow" << true << "w" << "read_screen" << "invisible" << "not-visible";
        QTest::newRow("Rolle, ausserhalb") << "enforce" << "allow" << true << "w" << "read_screen" << "outside" << "not-visible";
        // D10: Für Sitzungen ohne Rolle schützt der Aufrufer (fragt judge nicht); judge selbst
        // urteilt nach `ev`: leer = nicht abgelehnt, mit Ablehnung = abgelehnt.
        QTest::newRow("ohne Rolle, leeres Urteil") << "enforce" << "deny" << true << "n" << "send_text" << "none" << "";
        QTest::newRow("ohne Rolle, mit Ablehnung") << "enforce" << "allow" << true << "n" << "send_text" << "session" << "not-controllable";
        QTest::newRow("ohne Rolle, ausserhalb") << "enforce" << "allow" << true << "n" << "read_screen" << "outside" << "target-outside-hierarchy";
        QTest::newRow("Prueffehler unter log nicht") << "log" << "allow" << true << "w" << "subscribe_events" << "error" << "";
    }
    void judgeTable()
    {
        QFETCH(QString, mode);
        QFETCH(QString, unknown);
        QFETCH(bool, setup);
        QFETCH(QString, caller);
        QFETCH(QString, tool);
        QFETCH(QString, denial);
        QFETCH(QString, expect);
        const Caller c = caller == "human" ? Caller::human()
                         : caller == "?"   ? Caller::unrecognized()
                         : caller == "~w"  ? Caller::claimedSession("w")
                                           : Caller::session(caller);
        Evaluation ev = denial == "session" ? denied(mcptoolroles::TargetKind::Session)
                        : denial == "listing" ? denied(mcptoolroles::TargetKind::AllSessions, Reason::NotVisible)
                        : denial == "invisible" ? denied(mcptoolroles::TargetKind::Session, Reason::NotVisible)
                        : denial == "outside" ? denied(mcptoolroles::TargetKind::Session, Reason::TargetOutsideHierarchy)
                                              : Evaluation{};
        if (denial == "error") ev.errors << roleaudit::EvalError{1, QStringLiteral("target-unresolved"), {}};
        if (denial == "error-exception") ev.errors << roleaudit::EvalError{1, QStringLiteral("exception"), {}};
        const auto v = roleenforce::judge(roleaudit::modeFromKey(mode), roleenforce::unknownCallerFromKey(unknown),
                                          setup ? bestand() : hierarchy::Hierarchy{}, c, tool, ev);
        QCOMPARE(v.refused, !expect.isEmpty());
        QCOMPARE(v.reason, expect);
        QCOMPARE(v.message.isEmpty(), expect.isEmpty());
    }
};

}  // namespace qtmux

QTEST_GUILESS_MAIN(qtmux::TestRoleEnforce)
#include "tst_roleenforce.moc"
