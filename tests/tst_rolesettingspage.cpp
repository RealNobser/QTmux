// Seite „Rollensatz“ der Einstellungen (qml/prefs/CatRollensatz.qml) aus dem echten Modul, mit dem
// echten RoleSetup und den echten Einstellungen in einem Temp-Ordner (QTMUX-172).
//
// Wird rot, wenn
//   1. eine Änderung an Rolle, Agent, Modell oder Optionen nicht sofort gespeichert ist;
//   2. der Kern eine Vorlage ablehnt und die Seite schweigt, das Getippte verwirft oder den
//      letzten gültigen Stand verliert;
//   3. Zurücksetzen oder Import an der offenen Seite vorbeigehen;
//   4. die Vorlage den Weg durch Export und Import nicht übersteht (sie liegt als QByteArray ab);
//   5. der Schalter den Hinweis „Projekt erkannt“ nicht abstellt.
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

class TestRoleSettingsPage : public QObject {
    Q_OBJECT
    QTemporaryDir m_dir;

    struct Page {
        qtmux::SettingsIo io;
        qtmux::RoleSetup setup;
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
    };
    void load(Page &p)
    {
        p.engine = std::make_unique<QQmlApplicationEngine>();
        QQmlContext *c = p.engine->rootContext();
        c->setContextProperty(QStringLiteral("SettingsIo"), &p.io);
        c->setContextProperty(QStringLiteral("Updates"), &p.updates);
        c->setContextProperty(QStringLiteral("testSetup"), &p.setup);
        p.engine->loadData(R"qml(
            import QtQuick
            import QtQuick.Controls.Basic
            import QTmux
            ApplicationWindow {
                width: 800; height: 900; visible: true
                color: Theme.bgMain          // wie PrefsWindow
                palette.text: Theme.textBright
                palette.windowText: Theme.textBright
                palette.buttonText: Theme.textBright
                QtObject { id: bridge; property var roleSetup: testSetup; property string pendingSetting: "" }
                CatRollensatz { anchors.fill: parent; host: bridge }
            })qml");
        QVERIFY(!p.engine->rootObjects().isEmpty());
        p.win = qobject_cast<QQuickWindow *>(p.engine->rootObjects().first());
        QVERIFY(p.win && QTest::qWaitForWindowExposed(p.win));
        QTRY_COMPARE(p.all("slotRow").size(), p.stored().size());
    }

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
        QTest::failOnWarning(QRegularExpression(QStringLiteral("ReferenceError|TypeError|is not defined|Unable to assign")));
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

    void theSwitchTurnsTheHintOff()
    {
        Page p;
        load(p);
        if (QTest::currentTestFailed()) return;
        QQuickItem *sw = p.item("hintSwitch");
        QVERIFY(sw && sw->property("checked").toBool());
        QTest::mouseClick(p.win, Qt::LeftButton, {}, sw->mapToScene(QPointF(sw->width() / 2, sw->height() / 2)).toPoint());
        QTRY_COMPARE(p.setup.suggestMode(), QStringLiteral("never"));
        QCOMPARE(QSettings().value(QStringLiteral("roles/suggestMode")).toString(), QStringLiteral("never"));
    }

    // In der schmalsten Seite des Einstellungsfensters (820 − 236 px) ragt nichts über den Rand, auch
    // englisch. Bilder für die Abnahme mit QTMUX_ROLES_SHOT_DIR.
    void fitsTheNarrowPage_data()
    {
        QTest::addColumn<bool>("english");
        QTest::addColumn<int>("theme");
        QTest::newRow("de-hell") << false << 1;
        QTest::newRow("de-dunkel") << false << 2;
        QTest::newRow("en-hell") << true << 1;
        QTest::newRow("en-dunkel") << true << 2;
    }
    void fitsTheNarrowPage()
    {
        QFETCH(bool, english);
        QFETCH(int, theme);
        QTranslator en;
        if (english) {
            QVERIFY(en.load(QStringLiteral(QTMUX_EN_QM)));
            QCoreApplication::installTranslator(&en);
        }
        Page p;
        load(p);
        if (QTest::currentTestFailed()) return;
        QObject *t = p.engine->singletonInstance<QObject *>("QTmux", "Theme");
        QVERIFY(t && t->setProperty("mode", theme));
        QMetaObject::invokeMethod(p.item("slotAgent", 1), "activated", Q_ARG(int, 1));   // eine Zeile mit Hinweis
        p.win->resize(583, 940);
        QTRY_COMPARE(p.win->width(), 583);
        QTest::qWait(100);
        for (const char *n : {"slotRow", "familyRow", "slotRemove", "slotArgs", "slotAdd", "templateReset", "hintSwitch"})
            for (QQuickItem *it : p.all(n)) {
                const QRectF r = it->mapRectToScene(QRectF(0, 0, it->width(), it->height()));
                QVERIFY2(r.left() >= 0 && r.right() <= 583 - 20, qPrintable(QStringLiteral("%1: %2 bis %3").arg(QLatin1String(n)).arg(r.left()).arg(r.right())));
            }
        const QString dir = qEnvironmentVariable("QTMUX_ROLES_SHOT_DIR");
        if (!dir.isEmpty()) QVERIFY(p.win->grabWindow().save(dir + QStringLiteral("/rollensatz-") + QLatin1String(QTest::currentDataTag()) + QStringLiteral(".png")));
    }
};

QTEST_MAIN(TestRoleSettingsPage)
#include "tst_rolesettingspage.moc"
