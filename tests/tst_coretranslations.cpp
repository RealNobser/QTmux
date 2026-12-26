#include <QRegularExpression>
#include <QScopeGuard>
#include <QtTest>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTranslator>

#include "GitWorktrees.h"
#include "Hierarchy.h"
#include "HierarchyStore.h"
#include "RoleBrief.h"
#include "RoleSet.h"
#include "SavedViewPaths.h"
#include "SavedViewSettings.h"
#include "SavedViewStore.h"
#include "SavedViewStructure.h"
#include "TaskBook.h"

// QTMUX-167, Nachbesserung N1: Die Texte der Kern-Einheiten Hierarchie, Ablage und Git-Suche
// müssen mit der GEBAUTEN englischen Übersetzung englisch herauskommen. Der Katalog allein
// beweist das nicht: lupdate legt einen Text unter dem Kontext ab, den es aus dem Quelltext
// ableitet, der Aufruf zur Laufzeit fragt mit dem Kontext, den der Code nennt. Stimmen beide
// nicht überein, steht die Übersetzung im Katalog und greift trotzdem nie (so war es bis zur
// Nachbesserung: Kontext „Hierarchy“ im Code, „qtmux::hierarchy…“ im Katalog).
//
// Je Einheit ein Text, und je Weg, über den lupdate einen anderen Kontext ableiten würde
// (freie Funktion im Namensraum, Memberfunktion einer Klasse, eines Hilfs-Structs), einer.
// Die Gegenprobe ohne Übersetzer stellt sicher, dass der Test die Übersetzung misst und nicht
// einen Text, der zufällig schon englisch ist.

using namespace qtmux;

class TestCoreTranslations : public QObject {
    Q_OBJECT

    QTranslator m_en;

    static QString foreignJsonMessage()
    {
        hierarchy::Hierarchy h;
        return hierarchy::Hierarchy::fromJson(R"({"format":"etwas-anderes","version":1})", &h).message;
    }
    static QString readerMessage()
    {
        // Ein Feld mit falschem Typ: der Grund kommt aus dem Hilfs-Struct des Lesers.
        hierarchy::Hierarchy h;
        return hierarchy::Hierarchy::fromJson(
                   R"({"format":"qtmux-hierarchy","version":1,"families":[{"id":5}]})", &h)
            .message;
    }
    static QString ruleMessage()
    {
        // Leere Kennung: der Grund kommt aus einer freien Prüffunktion des Namensraums.
        hierarchy::Hierarchy h;
        hierarchy::Family f;
        QString why;
        h.upsertFamily(f, &why);
        return why;
    }
    static QString storeMessage(const QString &dir)
    {
        // Ein Verzeichnis an der Stelle der Datei: die Ablage verweigert und sagt es.
        QDir().mkpath(dir + QStringLiteral("/hierarchy.json"));
        HierarchyStore st(dir + QStringLiteral("/hierarchy.json"));
        st.load();
        return st.status().value(QStringLiteral("message")).toString();
    }
    static QString gitMessage(const QString &dir)
    {
        // Eine `.git`-Datei ohne den Vorsatz `gitdir:` ist kein Zeiger.
        QFile f(dir + QStringLiteral("/.git"));
        if (!f.open(QIODevice::WriteOnly)) return {};
        f.write("kein zeiger\n");
        f.close();
        return gitrepo::locate(dir).error;
    }

    // Rollenbrief und Rollensatz (Tranche 5): ein Worker ohne Vorgesetzten, eine kaputte Vorlage.
    static QString briefMessage()
    {
        hierarchy::Hierarchy h;
        hierarchy::Project p;
        p.id = QStringLiteral("P");
        p.name = QStringLiteral("Pe");
        h.upsertProject(p);
        h.setMembership(hierarchy::Membership{QStringLiteral("w"), hierarchy::NodeRef{hierarchy::NodeKind::Project, "P"},
                                              hierarchy::Role::Worker, {}});
        return rolebrief::briefFor(h, QStringLiteral("w"));
    }
    static QString roleSetMessage()
    {
        roleset::Template t;
        QString why;
        roleset::fromJson("{", &t, &why);
        return why;
    }

    // Auftragsbuch: Texte entstehen auch in Memberfunktionen von `Book`; lupdate legt sie unter deren
    // Klasse ab, gefragt wird mit dem Namensraum.
    static QString bookMessage()
    {
        using namespace taskbook;
        hierarchy::Hierarchy h;
        hierarchy::Project p;
        p.id = QStringLiteral("P");
        h.upsertProject(p);
        const hierarchy::NodeRef at{hierarchy::NodeKind::Project, "P"};
        h.setMembership({QStringLiteral("c"), at, hierarchy::Role::Coordinator, {}});
        h.setMembership({QStringLiteral("w"), at, hierarchy::Role::Worker, {}});
        Book b;
        const TaskRef ref = b.assign(h, Caller::session("c"), "w", "T", {}, 1).task.ref;
        return b.apply(h, Caller::session("w"), ref, Op::Start, {}, 2).notices.value(0).text;
    }

    // Gespeicherte Sicht: der Leser und die Ablage.
    static QString viewMessage()
    {
        savedview::SavedView v;
        return savedview::fromJson("{}", &v).message;
    }
    static QString viewStoreMessage(const QString &dir)
    {
        return savedview::SavedViewStore(dir).remove(QStringLiteral("fehlt.json")).message;
    }
    /// Je ein Satz aus den drei übrigen Dateien der Sicht, die mit dem Menschen sprechen.
    static QStringList viewPartMessages()
    {
        return {savedview::rulesProblem({{QStringLiteral("/a"), QStringLiteral("/b")}, {QStringLiteral("/a"), QStringLiteral("/c")}}),
                savedview::settingProblem(QStringLiteral("window/terminalFontSize"), 99, {}),
                savedview::adoptStructure({}, {}, {}, {}).message};
    }

private slots:
    void builtCatalogIsThere()
    {
        QVERIFY2(QFile::exists(QStringLiteral(QTMUX_EN_QM)), QTMUX_EN_QM);
    }

    // Gegenprobe zuerst, solange kein Übersetzer installiert ist.
    void withoutTranslatorTheTextsAreGerman()
    {
        QTemporaryDir d1, d2;
        QVERIFY(foreignJsonMessage().startsWith(QStringLiteral("Die Daten sind kein")));
        QVERIFY(readerMessage().startsWith(QStringLiteral("Feld „")));
        QVERIFY(ruleMessage().startsWith(QStringLiteral("Die Kennung „")));
        QVERIFY(storeMessage(d1.path()).contains(QStringLiteral("ist keine reguläre Datei")));
        QVERIFY(gitMessage(d2.path()).startsWith(QStringLiteral("Die Datei „")));
        QVERIFY(briefMessage().startsWith(QStringLiteral("QTmux-Rollenbrief: Sie sind Worker")));
        QCOMPARE(roleSetMessage(), QStringLiteral("Die Vorlage ist kein gültiges JSON."));
        QCOMPARE(bookMessage(), QStringLiteral("Auftrag A-1 „T“: in Arbeit."));
        QCOMPARE(viewMessage(), QStringLiteral("Die Datei ist keine gespeicherte Sicht von QTmux."));
        QCOMPARE(viewStoreMessage(d1.path()), QStringLiteral("Diese Sicht gibt es nicht mehr."));
        QCOMPARE(viewPartMessages().value(0), QStringLiteral("Für „/a“ stehen zwei neue Ordner da."));
        QCOMPARE(viewPartMessages().value(1), QStringLiteral("Der Wert passt nicht zu dieser Einstellung."));
        QVERIFY(viewPartMessages().value(2).startsWith(QStringLiteral("Der Aufbau oder ein Auftrag")));
    }

    void withTheBuiltEnglishCatalogTheTextsAreEnglish()
    {
        QVERIFY(m_en.load(QStringLiteral(QTMUX_EN_QM)));
        QVERIFY(QCoreApplication::installTranslator(&m_en));
        QTemporaryDir d1, d2;
        QCOMPARE(foreignJsonMessage(), QStringLiteral("The data is not a structure saved by QTmux."));
        QCOMPARE(readerMessage(), QStringLiteral("Field “id” is not text."));
        QCOMPARE(ruleMessage(), QStringLiteral("The identifier “id” is empty."));
        const QString store = storeMessage(d1.path());
        QVERIFY2(store.contains(QStringLiteral("is not a regular file")), qPrintable(store));
        const QString git = gitMessage(d2.path());
        QVERIFY2(git.startsWith(QStringLiteral("The file “")) && git.endsWith(QStringLiteral("” is not a Git pointer.")),
                 qPrintable(git));
        const QString brief = briefMessage();
        QVERIFY2(brief.startsWith(QStringLiteral("QTmux role brief: You are Worker in the project “Pe”.")), qPrintable(brief));
        QVERIFY2(brief.contains(QStringLiteral("The position above you is vacant")), qPrintable(brief));
        QCOMPARE(roleSetMessage(), QStringLiteral("The template is not valid JSON."));
        QCOMPARE(viewMessage(), QStringLiteral("The file is not a view saved by QTmux."));
        QCOMPARE(viewStoreMessage(d1.path()), QStringLiteral("This view no longer exists."));
        QCOMPARE(viewPartMessages(), (QStringList{QStringLiteral("Two new folders are given for “/a”."), QStringLiteral("The value does not fit this setting."),
                                                  QStringLiteral("The structure or a task has changed in the meantime. Look at the comparison again.")}));
        const QString task = bookMessage();
        QVERIFY2(task.startsWith(QStringLiteral("Task A-1 “T”: ")) && !task.contains(QStringLiteral("Arbeit")), qPrintable(task));
        QVERIFY(QCoreApplication::removeTranslator(&m_en));
    }

    // Die Werte der Werkzeuge stehen in Klammern im Text. Fehlt einer in der Übersetzung, rät ein Agent, welchen
    // Zustand er melden soll.
    void theNextStepKeepsTheToolValues()
    {
        QVERIFY(m_en.load(QStringLiteral(QTMUX_EN_QM)));
        QVERIFY(QCoreApplication::installTranslator(&m_en));
        const auto away = qScopeGuard([this] { QCoreApplication::removeTranslator(&m_en); });
        const auto keys = [](const QString &text) {
            QStringList out;
            for (auto it = QRegularExpression(QStringLiteral("\\([a-z_-]+\\)")).globalMatch(text); it.hasNext();) out << it.next().captured();
            return out;
        };
        for (const char *source : {
                 "Er ist vergeben (assigned). Als Nächstes meldet der Empfänger, dass er daran arbeitet (in-progress).",
                 "Er ist in Arbeit (in-progress). Als Nächstes meldet der Empfänger ihn mit Commit zur Prüfung (in-review).",
                 "Er steht zur Prüfung (in-review). Als Nächstes urteilt, wer an der Reihe ist (task_verdict).",
                 "Er ist in Nachbesserung (rework). Als Nächstes meldet der Empfänger einen neuen Commit zur Prüfung (in-review).",
                 "Er ist freigegeben (approved). Als Nächstes gibt die zuständige Stelle die Auslieferung frei (task_release).",
                 "Die Auslieferung ist freigegeben (release-approved). Als Nächstes meldet der Auftraggeber sie als ausgeliefert (released)."}) {
            const QString german = QString::fromUtf8(source), english = QCoreApplication::translate("qtmux::taskbook", source);
            QVERIFY2(english != german, source);      // Satz geändert: hier nachziehen
            QCOMPARE(keys(english), keys(german));
            QCOMPARE(keys(german).size(), 2);
        }
    }
};

QTEST_GUILESS_MAIN(TestCoreTranslations)
#include "tst_coretranslations.moc"
