// Seiten „Rollensatz“ und „Rechte der Rollen“ der Einstellungen aus dem echten Modul, mit dem
// echten RoleSetup und den echten Einstellungen in einem Temp-Ordner (QTMUX-172).
//
// Wird rot, wenn
//   1. eine Änderung an Rolle, Agent, Modell oder Optionen nicht sofort gespeichert ist;
//   2. der Kern eine Vorlage ablehnt und die Seite schweigt, das Getippte verwirft oder den
//      letzten gültigen Stand verliert;
//   3. Zurücksetzen oder Import an der offenen Seite vorbeigehen;
//   4. die Vorlage den Weg durch Export und Import nicht übersteht (sie liegt als QByteArray ab);
//   5. der Schalter den Hinweis „Projekt erkannt“ nicht abstellt;
//   6. „Rechte durchsetzen“ nicht sofort gilt, oder die Liste mehr behauptet als das Protokoll hergibt.
#include "HierarchyStore.h"
#include "RoleRights.h"
#include "RoleSetup.h"
#include "SettingsIo.h"
#include "UiTestEnv.h"
#include "UpdateBridge.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QTranslator>
#include <QtQml/QQmlExtensionPlugin>

#include <memory>

Q_IMPORT_QML_PLUGIN(QTmuxPlugin)

namespace qtmux {
class TestRoleRights {   // befreundet mit RoleRights: „hier nicht einschaltbar“ auf jedem System nachstellen
public:
    static void makeUnavailable(RoleRights &r) { r.m_windowsForTest = true; }
};
}

class TestRoleSettingsPage : public QObject {
    Q_OBJECT
    QTemporaryDir m_dir;

    struct Page {
        qtmux::SettingsIo io;
        qtmux::RoleSetup setup;
        std::unique_ptr<qtmux::RoleRights> rights;   // gesetzt: statt des eigenen der Seite
        qtmux::UpdateBridge updates{[] {   // UpdateButton fragt den Kontext „Updates“ der App
            qtmux::UpdateBridge::Wiring w;
            w.language = QStringLiteral("de");
            w.requestQuit = [] { return false; };
            return w;
        }()};
        std::unique_ptr<QQmlApplicationEngine> engine;
        QQuickWindow *win = nullptr;

        static void collect(QQuickItem *it, const QString &name, QList<QQuickItem *> &out)
        {
            if (it->objectName() == name) out << it;
            for (QQuickItem *c : it->childItems()) collect(c, name, out);
        }
        QList<QQuickItem *> all(const char *name) const
        {
            QList<QQuickItem *> out;
            collect(win->contentItem(), QString::fromLatin1(name), out);
            return out;
        }
        QQuickItem *item(const char *name, int n = 0) const { return all(name).value(n); }
        QJsonArray stored() const
        {
            return QJsonDocument::fromJson(setup.roleSetTemplate().toUtf8()).object().value("slots").toArray();
        }
        void type(QQuickItem *field, const QString &text)
        {
            field->forceActiveFocus();
            field->setProperty("text", text);
            QMetaObject::invokeMethod(field, "editingFinished");
        }
        /// Liegt die Mitte des Elements im Fenster?
        bool inView(QQuickItem *it) const
        {
            return QRectF(0, 0, win->width(), win->height()).contains(it->mapToScene(QPointF(it->width() / 2, it->height() / 2)));
        }
        /// Rollt das Element in den Blick und klickt darauf. Wie hoch die Seite ist, hängt an der Schrift und daran,
        /// welche Agenten der Rechner hat; ein Klick unter den Fensterrand träfe nichts.
        void click(QQuickItem *it)
        {
            QVERIFY(it);
            QTRY_VERIFY((inView(it) || QMetaObject::invokeMethod(page(), "scrollTo", Q_ARG(QVariant, QVariant::fromValue(it)))) && inView(it));
            QTest::mouseClick(win, Qt::LeftButton, {}, it->mapToScene(QPointF(it->width() / 2, it->height() / 2)).toPoint());
        }
        QQuickItem *page() const { return item("page"); }
    };
    void load(Page &p, const QByteArray &type = "CatRollensatz")
    {
        p.engine = std::make_unique<QQmlApplicationEngine>();
        QQmlContext *c = p.engine->rootContext();
        c->setContextProperty(QStringLiteral("SettingsIo"), &p.io);
        c->setContextProperty(QStringLiteral("Updates"), &p.updates);
        c->setContextProperty(QStringLiteral("testRights"), p.rights.get());
        c->setContextProperty(QStringLiteral("testSetup"), &p.setup);
        p.engine->loadData(QByteArray(R"qml(
            import QtQuick
            import QtQuick.Controls.Basic
            import QTmux
            ApplicationWindow {
                width: 800; height: 900; visible: true
                color: Theme.bgMain          // wie PrefsWindow
                palette.text: Theme.textBright
                palette.windowText: Theme.textBright
                palette.buttonText: Theme.textBright
                QtObject { id: bridge; property var roleSetup: testSetup; property string pendingSetting: ""
                    function askReset(what, category) { if (what === "template") testSetup.resetRoleSetTemplate() } }
                CatRollensatz { objectName: "page"; anchors.fill: parent; host: bridge }
            })qml").replace("CatRollensatz", type).replace("host: bridge }", p.rights ? "host: bridge; rights: testRights }" : "host: bridge }"));
        QVERIFY(!p.engine->rootObjects().isEmpty());
        p.win = qobject_cast<QQuickWindow *>(p.engine->rootObjects().first());
        QVERIFY(p.win && QTest::qWaitForWindowExposed(p.win));
        if (type == "CatRollensatz") QTRY_COMPARE(p.all("slotRow").size(), p.stored().size());
    }

    struct Rights {   // Aufbau und Protokoll als Prozess-Instanz
        QTemporaryDir dir;
        std::unique_ptr<qtmux::HierarchyStore> store;
        explicit Rights(bool project, qtmux::roleaudit::AuditLimits limits = {})
        {
            store = std::make_unique<qtmux::HierarchyStore>(dir.filePath(QStringLiteral("h.json")), dir.filePath(QStringLiteral("a.jsonl")), limits);
            store->setSaveDelayMs(0);
            store->load();
            if (project) {
                qtmux::hierarchy::Project p;
                p.id = p.name = p.shortName = QStringLiteral("P1");
                store->upsertProject(p);
                store->setMembership({QStringLiteral("w1"), {qtmux::hierarchy::NodeKind::Project, p.id}, qtmux::hierarchy::Role::Worker, {}});
            }
            qtmux::HierarchyStore::setInstance(store.get());
        }
        ~Rights() { qtmux::HierarchyStore::setInstance(nullptr); }
        void logged(const char *tool, qint64 ms, int target = 0)
        {
            qtmux::roleaudit::Entry e;
            e.tool = QString::fromLatin1(tool);
            e.callerUid = QStringLiteral("w1");
            e.callerRole = QStringLiteral("worker");
            e.targetKind = QStringLiteral("session");
            e.targetUid = QStringLiteral("ziel-%1").arg(target);
            store->audit().record(e, ms);
            store->audit().flush(ms, true);
        }
    };

private slots:
    void initTestCase()
    {
        qtmux_test::applyWideFontIfAsked();
        QStandardPaths::setTestModeEnabled(true);
        QVERIFY(m_dir.isValid());
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_dir.path());
        QCoreApplication::setOrganizationName(QStringLiteral("QTmuxTest"));
        QCoreApplication::setApplicationName(QStringLiteral("QTmux-rolesettingspage-test"));
    }
    void init()
    {
        QSettings().clear();
        QTest::failOnWarning(QRegularExpression(QStringLiteral("ReferenceError|TypeError|is not defined|Unable to assign|outside target window")));
    }

    void everyChangeIsStoredAtOnce()
    {
        Page p;
        load(p);
        if (QTest::currentTestFailed()) return;
        QCOMPARE(p.stored().size(), 3);
        QVERIFY(!p.item("templateReset")->property("enabled").toBool());

        p.type(p.item("slotModel", 1), QStringLiteral("  modell-x "));
        QCOMPARE(p.stored().at(1)["model"].toString(), QStringLiteral("modell-x"));
        p.type(p.item("slotArgs", 1), QStringLiteral("--verbose"));
        QCOMPARE(p.stored().at(1)["extraArgs"].toString(), QStringLiteral("--verbose"));
        QMetaObject::invokeMethod(p.item("slotRole", 1), "activated", Q_ARG(int, 3));
        QCOMPARE(p.stored().at(1)["role"].toString(), QStringLiteral("tester"));
        QMetaObject::invokeMethod(p.item("slotAgent", 1), "activated", Q_ARG(int, 1));
        QCOMPARE(p.stored().at(1)["agent"].toString(), QStringLiteral("codex"));
        QVERIFY(p.item("slotNote", 1)->isVisible());   // Modell gesetzt, aber nicht vorgebbar
        QVERIFY(p.item("templateReset")->property("enabled").toBool());

        QMetaObject::invokeMethod(p.item("slotAdd"), "clicked");
        QTRY_COMPARE(p.all("slotRow").size(), 4);
        QCOMPARE(p.stored().size(), 4);
        QMetaObject::invokeMethod(p.item("slotRemove", 0), "clicked");
        QTRY_COMPARE(p.all("slotRow").size(), 3);
        QCOMPARE(p.stored().first()["agent"].toString(), QStringLiteral("codex"));

        QMetaObject::invokeMethod(p.item("templateReset"), "clicked");
        QTRY_COMPARE(p.item("slotModel", 1)->property("text").toString(), p.stored().at(1)["model"].toString());
        QCOMPARE(p.stored().at(0)["role"].toString(), QStringLiteral("coordinator"));
    }

    // Die Zeile der Familie: fest der Meta-Coordinator, und keine andere Änderung wirft sie weg.
    void theFamilyRowIsKept()
    {
        Page p;
        load(p);
        if (QTest::currentTestFailed()) return;
        const auto family = [&] { return QJsonDocument::fromJson(p.setup.roleSetTemplate().toUtf8()).object().value("family").toObject(); };
        const int n = int(p.all("slotModel").size()) - 1;   // die letzte Zeile
        p.type(p.item("slotModel", n), QStringLiteral("modell-familie"));
        QCOMPARE(family()["model"].toString(), QStringLiteral("modell-familie"));
        QCOMPARE(family()["role"].toString(), QStringLiteral("meta-coordinator"));
        QVERIFY(!p.item("slotRemove", n)->isEnabled());
        p.type(p.item("slotArgs", n), QStringLiteral("--familie"));
        QMetaObject::invokeMethod(p.item("slotAgent", n), "activated", Q_ARG(int, 1));
        QCOMPARE(family()["extraArgs"].toString(), QStringLiteral("--familie"));
        QCOMPARE(family()["agent"].toString(), QStringLiteral("codex"));
        QCOMPARE(family()["model"].toString(), QStringLiteral("modell-familie"));
        p.type(p.item("slotModel", 0), QStringLiteral("modell-x"));
        QCOMPARE(family()["model"].toString(), QStringLiteral("modell-familie"));
    }

    void aRefusedTemplateSaysSoAndKeepsTheOldOne()
    {
        Page p;
        load(p);
        if (QTest::currentTestFailed()) return;
        const QJsonArray before = p.stored();
        p.type(p.item("slotArgs", 0), QStringLiteral("--a; rm"));
        QVERIFY(p.item("templateError")->isVisible());
        QCOMPARE(p.stored(), before);
        QCOMPARE(p.item("slotArgs", 0)->property("text").toString(), QStringLiteral("--a; rm"));
        p.type(p.item("slotArgs", 0), QStringLiteral("--a"));
        QVERIFY(!p.item("templateError")->isVisible());
        QCOMPARE(p.stored().at(0)["extraArgs"].toString(), QStringLiteral("--a"));

        // Zu viele Zeilen: die abgelehnte verschwindet wieder, der Satz bleibt.
        for (int i = 0; i < 20; ++i) QMetaObject::invokeMethod(p.item("slotAdd"), "clicked");
        QTRY_COMPARE(p.all("slotRow").size(), 16);
        QCOMPARE(p.stored().size(), 16);
        QVERIFY(p.item("templateError")->isVisible());
    }

    void resetAndImportReachTheOpenPage()
    {
        Page p;
        load(p);
        if (QTest::currentTestFailed()) return;
        p.type(p.item("slotModel", 0), QStringLiteral("modell-export"));
        p.setup.setSuggestMode(QStringLiteral("never"));
        const QUrl file = QUrl::fromLocalFile(m_dir.filePath(QStringLiteral("export.json")));
        QVERIFY(p.io.exportToFile(file));
        QVERIFY(!p.io.resetCategory(QStringLiteral("rollensatz")).isEmpty());
        QTRY_VERIFY(p.item("slotModel", 0)->property("text").toString() != QStringLiteral("modell-export"));
        QVERIFY(p.item("hintSwitch")->property("checked").toBool());
        QVERIFY(!p.io.importFile(file).isEmpty());
        QTRY_COMPARE(p.item("slotModel", 0)->property("text").toString(), QStringLiteral("modell-export"));
        QVERIFY(!p.item("hintSwitch")->property("checked").toBool());
    }

    // Eine ungültige importierte Vorlage fällt nicht still auf die Vorgabe zurück.
    void anInvalidImportIsNamed()
    {
        QSettings().setValue(QStringLiteral("roles/roleSetTemplate"),
                             QStringLiteral("{\"format\":\"qtmux-roleset\",\"version\":1,\"slots\":[{\"role\":\"tester\",\"agent\":\"claude\",\"extraArgs\":\"; x\"}]}"));
        Page p;
        load(p);
        if (QTest::currentTestFailed()) return;
        QCOMPARE(p.stored().size(), 3);   // die Vorgabe
        QTRY_VERIFY(p.item("templateInvalid")->isVisible());
        QVERIFY(p.item("templateInvalid")->property("text").toString().contains(QStringLiteral("Zusatzoptionen")));
        p.type(p.item("slotModel", 0), QStringLiteral("modell-x"));
        QVERIFY(!p.item("templateInvalid")->isVisible());
    }

    void theSwitchTurnsTheHintOff()
    {
        Page p;
        load(p);
        if (QTest::currentTestFailed()) return;
        QQuickItem *sw = p.item("hintSwitch");
        QVERIFY(sw && sw->property("checked").toBool());
        p.click(sw);
        if (QTest::currentTestFailed()) return;
        QTRY_COMPARE(p.setup.suggestMode(), QStringLiteral("never"));
        QCOMPARE(QSettings().value(QStringLiteral("roles/suggestMode")).toString(), QStringLiteral("never"));
    }

    // Kleinstes Einstellungsfenster (820 × 560, die Seite ist 583 breit), lange Seite: Das Mausrad bringt den
    // untersten Schalter in den Blick, und dort lässt er sich bedienen.
    void theWheelReachesTheLastSwitch()
    {
        Page p;
        load(p);
        if (QTest::currentTestFailed()) return;
        p.win->resize(583, 560);
        QTRY_COMPARE(p.win->height(), 560);
        QQuickItem *sw = p.item("hintSwitch");
        QTRY_VERIFY(p.page()->property("contentHeight").toReal() > p.page()->height());
        QTRY_VERIFY(!p.inView(sw));
        const QPointF at(20, 300);          // neben den Feldern
        for (int i = 0; i < 100 && !p.page()->property("atYEnd").toBool(); ++i) {
            QTest::wheelEvent(p.win, at, QPoint(0, -120), QPoint(0, -40));
            QTest::qWait(20);
        }
        QTRY_VERIFY(p.page()->property("atYEnd").toBool());
        QTRY_VERIFY(!p.page()->property("moving").toBool());
        const QRectF r = sw->mapRectToScene(QRectF(0, 0, sw->width(), sw->height()));
        QVERIFY2(QRectF(0, 0, 583, 560).contains(r), qPrintable(QStringLiteral("%1 bis %2").arg(r.top()).arg(r.bottom())));
        const qreal y = p.page()->property("contentY").toReal();
        p.click(sw);
        if (QTest::currentTestFailed()) return;
        QCOMPARE(p.page()->property("contentY").toReal(), y);   // gerollt hat nur das Rad
        QTRY_COMPARE(p.setup.suggestMode(), QStringLiteral("never"));
    }

    void rightsSwitchAndLevelTakeEffectAtOnce()
    {
        Rights r(true);
        Page p;
        load(p, "CatRechte");
        if (QTest::currentTestFailed()) return;
        QQuickItem *sw = p.item("enforceSwitch");
        QVERIFY(sw && !sw->property("checked").toBool());
        const auto click = [&] { p.click(sw); };
        click();
#ifdef Q_OS_WIN
        QVERIFY(!sw->isEnabled() && r.store->checkMode() != qtmux::roleaudit::Mode::Enforce);   // dort noch gesperrt
#else
        QTRY_COMPARE(r.store->checkMode(), qtmux::roleaudit::Mode::Enforce);
        QVERIFY(sw->property("checked").toBool());
        click();
        QTRY_COMPARE(r.store->checkMode(), qtmux::roleaudit::Mode::Log);
        QVERIFY(!sw->property("checked").toBool());
        // Von anderswo geändert: Der Schalter folgt, auch nachdem er bedient war.
        QVERIFY(r.store->saveRights(qtmux::roleaudit::Mode::Enforce, r.store->unknownCaller()));
        QTRY_VERIFY(sw->property("checked").toBool());
#endif
        QMetaObject::invokeMethod(p.item("unknownBox"), "activated", Q_ARG(int, 2));
        QCOMPARE(r.store->unknownCaller(), qtmux::roleenforce::UnknownCaller::Deny);
        QCOMPARE(p.item("unknownBox")->property("currentIndex").toInt(), 2);
        QVERIFY(!p.item("rightsError")->isVisible());
    }

    // Wo es sich nicht einschalten lässt, ist der Schalter gesperrt und der Grund steht da.
    void unavailableMeansLocked()
    {
        Rights r(true);
        Page p;
        p.rights = std::make_unique<qtmux::RoleRights>();
        qtmux::TestRoleRights::makeUnavailable(*p.rights);
        QVERIFY(!p.rights->switchable());
        load(p, "CatRechte");
        if (QTest::currentTestFailed()) return;
        QQuickItem *sw = p.item("enforceSwitch");
        QVERIFY(!sw->isEnabled());
        p.click(sw);
        if (QTest::currentTestFailed()) return;
        QVERIFY(!sw->property("checked").toBool() && r.store->checkMode() != qtmux::roleaudit::Mode::Enforce);
    }

    // Lehnt der Kern ab, steht der Grund da, und der Schalter zeigt den wahren Stand.
    void aRefusedSwitchGoesBack()
    {
        auto r = std::make_unique<Rights>(true);
        Page p;
        load(p, "CatRechte");
        if (QTest::currentTestFailed()) return;
        r.reset();   // kein Aufbau mehr
        QQuickItem *sw = p.item("enforceSwitch");
        if (!sw->isEnabled()) QSKIP("Hier lässt es sich nicht einschalten.");
        p.click(sw);
        if (QTest::currentTestFailed()) return;
        QTRY_VERIFY(p.item("rightsError")->isVisible());
        QVERIFY(p.item("rightsError")->property("text").toString().contains(QStringLiteral("nicht verfügbar")));
        QVERIFY(!sw->property("checked").toBool());
    }

    /// Ließ sich der Aufbau nicht lesen, behauptet die Seite nicht, es gebe keinen.
    void theReportSaysTheStructureIsMissing()
    {
        Rights r(true);
        QFile f(r.store->filePath());
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate) && f.write("{") == 1);
        f.close();
        r.store->load();
        r.store->setCheckMode(qtmux::roleaudit::Mode::Enforce);
        Page p;
        load(p, "CatRechte");
        if (QTest::currentTestFailed()) return;
        const auto text = [&] { return p.item("reportRange")->property("text").toString(); };
        QVERIFY2(text().contains(QStringLiteral("nicht geladen")) && text().contains(QStringLiteral("höchstens lesen")), qPrintable(text()));
        // „Wie heute“ heißt dann nicht mehr, dass ein nicht erkanntes Programm alles darf.
        const auto unknown = [&] { return p.item("unknownRow")->property("description").toString(); };
        const QString all = QStringLiteral("darf weiter alles"), reads = QStringLiteral("liest so lange alles, ändert aber nichts");
        QVERIFY2(unknown().contains(reads) && !unknown().contains(all), qPrintable(unknown()));
        QVERIFY(r.store->saveRights(qtmux::roleaudit::Mode::Enforce, qtmux::roleenforce::UnknownCaller::Deny));
        QTRY_VERIFY2(unknown().contains(QStringLiteral("wird immer abgelehnt")) && !unknown().contains(reads), qPrintable(unknown()));
        QVERIFY(r.store->saveRights(qtmux::roleaudit::Mode::Log, qtmux::roleenforce::UnknownCaller::Allow));
        QTRY_VERIFY(text().contains(QStringLiteral("nichts wegen einer Rolle abgelehnt")));
        QTRY_VERIFY2(unknown().contains(all) && !unknown().contains(reads), qPrintable(unknown()));
    }

    void theReportSaysHowFarItReaches()
    {
        {
            Rights r(false);
            Page p;
            load(p, "CatRechte");
            if (QTest::currentTestFailed()) return;
            QVERIFY(p.item("reportRange")->property("text").toString().contains(QStringLiteral("noch kein Projekt")));
        }
        Rights r(true);
        Page p;
        load(p, "CatRechte");
        if (QTest::currentTestFailed()) return;
        QVERIFY(p.item("reportRange")->property("text").toString().startsWith(QStringLiteral("Das Protokoll ist noch leer.")));
        // Der Satz passt zur Stufe: „worden wäre“ nur beim Mitschreiben.
        for (const bool on : {true, false}) {
            r.store->setCheckMode(on ? qtmux::roleaudit::Mode::Enforce : qtmux::roleaudit::Mode::Log);
            emit r.store->rightsChanged();
            QTRY_COMPARE(p.item("reportRange")->property("text").toString().endsWith(QStringLiteral("was abgelehnt wird.")), on);
        }
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        r.logged("close_session", now - 60000, 1);
        r.logged("close_session", now - 50000, 2);
        r.logged("send_text", now - 40000);
        QMetaObject::invokeMethod(p.item("reportRefresh"), "clicked");
        QTRY_COMPARE(p.all("refusalRow").size(), 2);
        QCOMPARE(p.item("refusalWhat")->property("text").toString(), QStringLiteral("Worker  ·  close_session"));
        QVERIFY(p.item("refusalCount")->property("text").toString().startsWith(QStringLiteral("wäre 2-mal abgelehnt worden, zuletzt ")));
        QVERIFY(p.item("refusalCount", 1)->property("text").toString().startsWith(QStringLiteral("wäre einmal abgelehnt worden")));
        const auto range = [&] { return p.item("reportRange")->property("text").toString(); };
        // Das Protokoll beginnt eben erst: Die Seite behauptet keine sieben Tage.
        QVERIFY2(range().contains(QStringLiteral("nicht zurück")) && !range().contains(QStringLiteral("nichts abgelehnt")), qPrintable(range()));

        // Reicht es weiter zurück als der Zeitraum, fehlt der Vorbehalt; der alte Eintrag zählt nicht mit.
        Rights old(true);
        old.logged("close_session", now - qint64(9) * 86400000);
        QMetaObject::invokeMethod(p.item("reportRefresh"), "clicked");
        QTRY_COMPARE(p.all("refusalRow").size(), 0);
        QVERIFY2(!range().contains(QStringLiteral("nicht zurück")) && range().contains(QStringLiteral("nichts abgelehnt worden")), qPrintable(range()));
    }

    // In der schmalsten Seite des Einstellungsfensters (820 − 236 px) ragt nichts über den Rand, auch
    // englisch. Bilder für die Abnahme mit QTMUX_ROLES_SHOT_DIR.
    void fitsTheNarrowPage_data()
    {
        QTest::addColumn<bool>("english");
        QTest::addColumn<int>("theme");
        QTest::addColumn<QByteArray>("type");
        for (const QByteArray type : {"CatRollensatz", "CatRechte"})
            for (const bool en : {false, true})
                for (const int theme : {1, 2})
                    QTest::addRow("%s-%s-%s", type.mid(3).toLower().constData(), en ? "en" : "de", theme == 1 ? "hell" : "dunkel") << en << theme << type;
    }
    void fitsTheNarrowPage()
    {
        QFETCH(QByteArray, type);
        Rights r(true);
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        for (int i = 0; i < 3; ++i) r.logged("close_session", now - 60000 * (i + 1), i);
        r.logged("send_text", now - 40000);
        QFETCH(bool, english);
        QFETCH(int, theme);
        QTranslator en;
        if (english) {
            QVERIFY(en.load(QStringLiteral(QTMUX_EN_QM)));
            QCoreApplication::installTranslator(&en);
        }
        Page p;
        load(p, type);
        if (QTest::currentTestFailed()) return;
        QObject *t = p.engine->singletonInstance<QObject *>("QTmux", "Theme");
        QVERIFY(t && t->setProperty("mode", theme));
        if (type == "CatRollensatz") QMetaObject::invokeMethod(p.item("slotAgent", 1), "activated", Q_ARG(int, 1));   // eine Zeile mit Hinweis
        p.win->resize(583, 940);
        QTRY_COMPARE(p.win->width(), 583);
        QTest::qWait(100);
        for (const char *n : {"slotRow", "familyRow", "slotRemove", "slotArgs", "slotAdd", "templateReset", "hintSwitch",
                              "enforceSwitch", "unknownBox", "reportRange", "refusalRow", "reportRefresh"})
            for (QQuickItem *it : p.all(n)) {
                const QRectF r = it->mapRectToScene(QRectF(0, 0, it->width(), it->height()));
                QVERIFY2(r.left() >= 0 && r.right() <= 583 - 20, qPrintable(QStringLiteral("%1: %2 bis %3").arg(QLatin1String(n)).arg(r.left()).arg(r.right())));
            }
        const QString dir = qEnvironmentVariable("QTMUX_ROLES_SHOT_DIR");
        if (!dir.isEmpty()) QVERIFY(p.win->grabWindow().save(dir + QStringLiteral("/") + QLatin1String(QTest::currentDataTag()) + QStringLiteral(".png")));
    }
};

QTEST_MAIN(TestRoleSettingsPage)
#include "tst_rolesettingspage.moc"
