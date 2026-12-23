// Entwurf der „Projekteinstellungen“ (qml/dialogs/settings/ProjectDraft.qml) ohne Fenster und ohne Kern (QTMUX-187).
//
// Wird rot, wenn
//   1. ein unveränderter Entwurf als geändert gilt, oder ein geänderter nicht;
//   2. Entferntes nicht mit allem zurückkommt, was es hatte;
//   3. ein Vorgabename zweimal vorkommt, auch mit einem entfernten Schritt;
//   4. ein entfernter Schritt beim Verschieben mitzählt;
//   5. ein Schritt ein entferntes Prüfprofil verlangt, oder es nach „Rückgängig“ nicht wieder verlangt;
//   6. nach einer Änderung von außen Entferntes nicht mehr dasteht oder am falschen Platz.
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlExpression>
#include <QRegularExpression>
#include <QTest>
#include <QtQml/QQmlExtensionPlugin>

#include <memory>

Q_IMPORT_QML_PLUGIN(QTmuxPlugin)

class TestProjectDraft : public QObject {
    Q_OBJECT
    std::unique_ptr<QQmlApplicationEngine> m_engine;

    QString js(const QString &code)
    {
        QObject *root = m_engine->rootObjects().first();
        QVariant out;
        QMetaObject::invokeMethod(root, "run", Q_RETURN_ARG(QVariant, out), Q_ARG(QVariant, code));
        return out.toString();
    }
#define JS(code, wanted) QCOMPARE(js(QStringLiteral(code)), QStringLiteral(wanted))

private slots:
    void init()
    {
        QTest::failOnWarning(QRegularExpression(QStringLiteral("ReferenceError|TypeError|is not defined|Unable to assign|Binding loop|SyntaxError")));
        m_engine = std::make_unique<QQmlApplicationEngine>();
        m_engine->loadData(R"qml(
            import QtQuick
            import QTmux
            QtObject {
                id: root
                property int signals_: 0
                property ProjectDraft d: ProjectDraft { onChanged: ++root.signals_ }
                readonly property var data: ({
                    base: "b1", maxSessions: 8, release: "human-only", limits: { name: 120 },
                    steps: [{ id: "s1", name: "Unit-Tests", kind: "test", profile: "", instructions: "alle" },
                            { id: "s2", name: "Abnahme", kind: "test", profile: "", instructions: "" },
                            { id: "s3", name: "Code-Review", kind: "review", profile: "", instructions: "lesen" },
                            { id: "s4", name: "Sicherheit", kind: "review", profile: "p1", instructions: "streng" }],
                    profiles: [{ id: "p1", name: "Sicherheit", description: "kennt" }, { id: "p2", name: "Betrieb", description: "" }] })
                function names() { return d.liveSteps().map(s => s.name).join(",") }
                function all() { return d.rowsOf(d.steps).map(s => (s.gone ? "-" : "") + s.sid).join(",") }
                function run(code) {
                    const r = (new Function("d", "data", "names", "all", "root", "return " + code))(d, data, names, all, root)
                    return typeof r === "string" ? r : JSON.stringify(r)
                }
                Component.onCompleted: d.load(data)
            })qml");
        QVERIFY(!m_engine->rootObjects().isEmpty());
    }
    void cleanup() { m_engine.reset(); }

    void loadedIsUnchanged()
    {
        JS("d.dirty", "false");
        JS("d.draft().base", "b1");
        JS("d.draft().steps.map(s => [s.id, s.isNew, s.kind, s.profile, s.instructions].join('/')).join(' ')",
           "s1/false/test//alle s2/false/test// s3/false/review//lesen s4/false/review/p1/streng");
        JS("d.draft().profiles.map(p => [p.id, p.name, p.description].join('/')).join(' ')", "p1/Sicherheit/kennt p2/Betrieb/");
        JS("[d.draft().maxSessions, d.draft().release]", "[8,\"human-only\"]");
    }

    // Jede Änderung zählt, und zurückgenommen zählt sie nicht mehr.
    void everyChangeAndItsWayBack_data()
    {
        QTest::addColumn<QString>("there");
        QTest::addColumn<QString>("back");
        QTest::newRow("Name") << "d.setStep('s1','name','X')" << "d.setStep('s1','name','Unit-Tests')";
        QTest::newRow("Anweisung") << "d.setStep('s1','instructions','')" << "d.setStep('s1','instructions','alle')";
        QTest::newRow("Prüfprofil") << "d.setStep('s3','profile','p2')" << "d.setStep('s3','profile','')";
        QTest::newRow("Reihenfolge") << "d.moveBy('s1',1)" << "d.moveBy('s1',-1)";
        QTest::newRow("Schritt entfernen") << "d.removeStep('s2')" << "d.restoreStep('s2')";
        QTest::newRow("neuer Schritt") << "d.addStep('test','Test')" << "d.removeStep('new-1')";
        QTest::newRow("Profil entfernen") << "d.removeProfile('p1')" << "d.restoreProfile('p1')";
        QTest::newRow("neues Profil") << "d.addProfile('Neu','')" << "d.removeProfile('new-1')";
        QTest::newRow("Beschreibung") << "d.setProfile('p2','description','b')" << "d.setProfile('p2','description','')";
        QTest::newRow("Höchstzahl") << "d.setMax('')" << "d.setMax('8')";
        QTest::newRow("Auslieferung") << "d.setRelease('next-higher')" << "d.setRelease('human-only')";
    }
    void everyChangeAndItsWayBack()
    {
        QFETCH(QString, there);
        QFETCH(QString, back);
        js(QStringLiteral("root.signals_ = 0"));
        js(there);
        JS("[d.dirty, root.signals_]", "[true,1]");
        js(there.startsWith(QLatin1String("d.add")) || there.startsWith(QLatin1String("d.move")) ? QStringLiteral("0") : there);
        JS("root.signals_", "1");   // dasselbe noch einmal ist keine Änderung
        js(back);
        JS("d.dirty", "false");
    }
    void blanksAndZeroAreNoChange()
    {
        js(QStringLiteral("d.setStep('s1','name',' Unit-Tests ')"));
        JS("d.dirty", "false");
        js(QStringLiteral("d.setMax('')"));
        JS("d.draft().maxSessions", "0");
        js(QStringLiteral("d.setMax('0')"));
        JS("d.draft().maxSessions", "0");
    }

    void removedComesBackWhole()
    {
        js(QStringLiteral("d.setStep('s4','instructions','neu')"));
        js(QStringLiteral("d.removeStep('s4')"));
        JS("d.draft().steps.length", "3");
        JS("all()", "s1,s2,s3,-s4");
        JS("d.numberOf('s4')", "0");
        js(QStringLiteral("d.restoreStep('s4')"));
        JS("d.draft().steps[3]", "{\"id\":\"s4\",\"isNew\":false,\"name\":\"Sicherheit\",\"kind\":\"review\",\"profile\":\"p1\",\"instructions\":\"neu\"}");
    }

    void defaultNamesAreFree()
    {
        js(QStringLiteral("d.addStep('test','Test')"));
        js(QStringLiteral("d.addStep('test','Test')"));
        js(QStringLiteral("d.removeStep('new-2')"));
        js(QStringLiteral("d.addStep('test','Test')"));
        JS("names()", "Unit-Tests,Abnahme,Code-Review,Sicherheit,Test,Test 3");
        js(QStringLiteral("d.setStep('s1','name','REVIEW')"));   // Groß und klein zählt nicht
        js(QStringLiteral("d.addStep('review','Review')"));
        JS("d.liveSteps().pop().name", "Review 2");
        JS("d.draft().steps.pop().isNew", "true");
    }

    void kindTakesTheProfileAway()
    {
        js(QStringLiteral("d.setKind('s4','test')"));
        JS("[d.step('s4').profile, d.step('s4').instructions]", "[\"\",\"streng\"]");
        js(QStringLiteral("d.setKind('s4','review')"));
        JS("d.step('s4').profile", "");
        JS("d.dirty", "true");
    }

    void movingSkipsTheRemoved()
    {
        js(QStringLiteral("d.removeStep('s2')"));
        JS("d.moveBy('s1',1)", "true");
        JS("names()", "Code-Review,Unit-Tests,Sicherheit");
        JS("d.moveBy('s1',-1)", "true");
        JS("names()", "Unit-Tests,Code-Review,Sicherheit");
        JS("d.moveBy('s1',-1)", "false");
        JS("d.moveBy('s4',1)", "false");
        JS("d.moveBy('s2',1)", "false");   // entfernt: bewegt sich nicht
        JS("d.moveTo('s4',1)", "true");
        JS("names()", "Sicherheit,Unit-Tests,Code-Review");
        JS("d.moveTo('s4',99)", "true");
        JS("names()", "Unit-Tests,Code-Review,Sicherheit");
    }

    void removedProfileIsNotRequired()
    {
        JS("d.requiredBy('p1').map(s => s.sid)", "[\"s4\"]");
        js(QStringLiteral("d.removeProfile('p1')"));
        JS("d.draft().steps[3].profile", "");
        JS("d.profileOf(d.step('s4'))", "");
        JS("d.draft().profiles.length", "1");
        js(QStringLiteral("d.restoreProfile('p1')"));
        JS("d.draft().steps[3].profile", "p1");
        // Ein Profil, das es im Projekt nie gab, geht unverändert zurück.
        js(QStringLiteral("d.setStep('s3','profile','missing:Alt')"));
        JS("[d.draft().steps[2].profile, d.profileOf(d.step('s3'))]", "[\"missing:Alt\",\"missing:Alt\"]");
    }

    void adoptedKeepsWhatWasRemoved()
    {
        // Außen kam s5 dazu und p2 heißt anders; der Mensch hatte s1 und s3 entfernt und s2 umbenannt.
        js(QStringLiteral("(() => { const n = JSON.parse(JSON.stringify(data)); n.base = 'b2'; n.profiles[1].name = 'Umgebung';"
                          " n.steps.push({ id: 's5', name: 'Neu', kind: 'test', profile: '', instructions: '' });"
                          " d.adopt(n, { steps: [Object.assign({}, n.steps[1], { name: 'Gerät' }), n.steps[3], n.steps[4],"
                          " { id: 'new-1', isNew: true, name: 'Test', kind: 'test', profile: '', instructions: '' }],"
                          " profiles: n.profiles, maxSessions: 0, release: 'human-only' }) })()"));
        JS("all()", "-s1,s2,-s3,s4,s5,new-1");
        JS("names()", "Gerät,Sicherheit,Neu,Test");
        JS("[d.base, d.dirty, d.profile('p2').name, d.draft().maxSessions]", "[\"b2\",true,\"Umgebung\",0]");
        js(QStringLiteral("d.restoreStep('s1')"));
        js(QStringLiteral("d.restoreStep('s3')"));
        js(QStringLiteral("d.setStep('s2','name','Abnahme')"));
        js(QStringLiteral("d.removeStep('new-1')"));
        js(QStringLiteral("d.setMax('8')"));
        JS("d.dirty", "false");   // wieder genau der neue Stand
    }
};

QTEST_MAIN(TestProjectDraft)
#include "tst_projectdraft.moc"
