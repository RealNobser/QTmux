#include <QtTest>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "Hierarchy.h"

using namespace qtmux::hierarchy;

/// Projekteinstellungen im Datenmodell (QTMUX-169, Stufe 4, Teil 1): Prüfkette, Prüfprofile,
/// Auslieferungsregel, Höchstzahl. Die Felder lagen seit Stufe 2 in `Hierarchy`; neu sind die
/// Vorgabe „nur der Mensch“, der feste Schlüssel je Tor, wer über ein Tor urteilen darf, und
/// zwei Befunde an der Kette.
class TestProjectSettings : public QObject {
    Q_OBJECT

private:
    static QByteArray j(const char *text) { return QByteArray(text).replace('\'', '"'); }

    static Project project(const QString &id) {
        Project p;
        p.id = id;
        p.name = id;
        return p;
    }

    static QList<Finding::Kind> kinds(const QList<Finding> &f) {
        QList<Finding::Kind> out;
        for (const Finding &x : f) out.append(x.kind);
        return out;
    }

private slots:
    void newProjectDefaults() {
        const Project p;
        QVERIFY(p.gates.isEmpty());
        QCOMPARE(p.release, ReleaseRule::HumanOnly);
        QCOMPARE(p.maxSessions, 0);
        QVERIFY(p.reviewProfiles.isEmpty());
    }

    /// Ein Bestand aus Stufe 2 (Feld `release` steht immer drin) lädt unverändert, und eine
    /// Datei OHNE das Feld liest weiter „nächsthöhere Stelle“, wie bisher.
    void earlierStoreLoadsUnchanged() {
        const QByteArray stage2 = j(
            "{'format':'qtmux-hierarchy','version':1,'families':[],"
            "'projects':[{'id':'P','name':'p','shortName':'P','dirs':[{'path':'/p','kind':'git-root'}],"
            "'gates':[{'kind':'test'},{'kind':'review','profile':'intern'}],'reviewProfiles':['intern'],"
            "'maxSessions':4,'release':'next-higher'}],'members':[]}");
        Hierarchy h;
        const LoadResult r = Hierarchy::fromJson(stage2, &h);
        QVERIFY2(r.ok(), qPrintable(r.message));
        const Project *p = h.project("P");
        QVERIFY(p);
        QCOMPARE(p->release, ReleaseRule::NextHigher);
        QCOMPARE(p->maxSessions, 4);
        QCOMPARE(p->gates.size(), 2);
        // Wieder geschrieben: dieselben Felder, dieselben Werte.
        Hierarchy back;
        QVERIFY(Hierarchy::fromJson(h.toJson(), &back).ok());
        QVERIFY(back == h);

        const QByteArray noRelease = j(
            "{'format':'qtmux-hierarchy','version':1,'projects':[{'id':'P'}]}");
        Hierarchy h2;
        QVERIFY(Hierarchy::fromJson(noRelease, &h2).ok());
        QCOMPARE(h2.project("P")->release, ReleaseRule::NextHigher);
    }

    void settingsRoundTrip() {
        Hierarchy h;
        Project p = project("P");
        p.reviewProfiles = {"intern", "extern"};
        p.gates = {{GateKind::Test, {}}, {GateKind::Review, "intern"}, {GateKind::Review, {}},
                   {GateKind::Test, "hardware"}, {GateKind::Review, "extern"}};
        p.maxSessions = 7;
        p.release = ReleaseRule::HumanOnly;
        QVERIFY(h.upsertProject(p));
        Hierarchy back;
        QVERIFY(Hierarchy::fromJson(h.toJson(), &back).ok());
        const Project full = *h.project("P");   // samt Kennungen und Namen
        QCOMPARE(*back.project("P"), full);
        QCOMPARE(full.reviewProfiles, p.reviewProfiles);
        QCOMPARE(full.maxSessions, 7);
        // Die Kette ist im Modell nicht auf vier begrenzt (Entscheid 16).
        QCOMPARE(back.project("P")->gates.size(), 5);
    }

    void gateKeys_data() {
        QTest::addColumn<int>("kind");
        QTest::addColumn<QString>("profile");
        QTest::addColumn<QString>("key");
        QTest::newRow("test") << int(GateKind::Test) << QString() << QStringLiteral("test");
        QTest::newRow("test-label") << int(GateKind::Test) << QStringLiteral("hw") << QStringLiteral("test:hw");
        QTest::newRow("review") << int(GateKind::Review) << QString() << QStringLiteral("review");
        QTest::newRow("review-profile") << int(GateKind::Review) << QStringLiteral("intern")
                                        << QStringLiteral("review:intern");
        QTest::newRow("profile-with-colon") << int(GateKind::Review) << QStringLiteral("a:b")
                                            << QStringLiteral("review:a:b");
    }
    void gateKeys() {
        QFETCH(int, kind);
        QFETCH(QString, profile);
        QFETCH(QString, key);
        const Gate g{GateKind(kind), profile};
        QCOMPARE(gateKey(g), key);
        const auto back = gateFromKey(key);
        QVERIFY(back.has_value());
        QCOMPARE(*back, g);
    }

    void badGateKeys() {
        for (const QString &k : {QString(), QStringLiteral("x"), QStringLiteral("review:"),
                                 QStringLiteral("Test"), QStringLiteral(":intern")})
            QVERIFY2(!gateFromKey(k).has_value(), qPrintable(k));
    }

    /// Wer über welches Tor urteilen darf, als Tabelle über alle Rollen.
    void gateAcceptance() {
        const Gate test{GateKind::Test, {}};
        const Gate testHw{GateKind::Test, "hw"};
        const Gate review{GateKind::Review, {}};
        const Gate reviewIntern{GateKind::Review, "intern"};
        for (const Role r : allRoles()) {
            QCOMPARE(gateAccepts(test, r, {}), r == Role::Tester);
            QCOMPARE(gateAccepts(testHw, r, {}), r == Role::Tester);
            QCOMPARE(gateAccepts(review, r, {}), r == Role::Reviewer);
            QCOMPARE(gateAccepts(review, r, "intern"), r == Role::Reviewer);
            QCOMPARE(gateAccepts(reviewIntern, r, "intern"), r == Role::Reviewer);
            QCOMPARE(gateAccepts(reviewIntern, r, "extern"), false);
            QCOMPARE(gateAccepts(reviewIntern, r, {}), false);
        }
    }

    void chainFindings() {
        Hierarchy h;
        Project p = project("P");
        p.reviewProfiles = {"intern"};
        // Zwei alte mit demselben Schlüssel werden ein Schritt; doppelt heißen sie nur, wenn es so dasteht.
        p.gates = {{GateKind::Review, "intern", "a", "Lesen"}, {GateKind::Test, {}}, {GateKind::Review, "intern", "b", "LESEN"},
                   {GateKind::Review, "geheim"}, {GateKind::Review, "geheim"}, {GateKind::Review, "intern", "c", "Lesen"}};
        adoptProject(&p);   // wie aus einer alten Datei
        QVERIFY(h.upsertProject(p));
        const QList<Finding> f = h.check(lexicalNormalizer);
        QCOMPARE(kinds(f), (QList<Finding::Kind>{Finding::Kind::DuplicateGate,
                                                 Finding::Kind::UnknownGateProfile}));
        QCOMPARE(h.project("P")->gates.size(), 5);
        QCOMPARE(f[0].detail, QStringLiteral("LESEN"));   // einmal, nicht zweimal
        QCOMPARE(f[1].detail, QStringLiteral("geheim"));
        QCOMPARE(f[0].node, (NodeRef{NodeKind::Project, "P"}));

        // Eine saubere Kette meldet nichts.
        p.gates = {{GateKind::Test, {}}, {GateKind::Review, "intern"}, {GateKind::Review, {}}};
        QVERIFY(h.upsertProject(p));
        QVERIFY(h.check(lexicalNormalizer).isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestProjectSettings)
#include "tst_projectsettings.moc"
