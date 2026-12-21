// QTMUX-168, Stufe 3: die QML-Teile der Rollen (Rollenzeichen, Dialog „Rolle und Zugehörigkeit“,
// Übersicht) laden und an echten Daten prüfen.
//
// Die ECHTEN Dateien aus qml/ werden byte-gleich in ein Attrappen-Modul „QTmux“ kopiert (wie
// test_execopendialog). `Theme` ist dort eine QML-Hülle, die jede Farbe an das ECHTE
// `qtmux::Theme` weiterreicht (Kontext-Eigenschaft `realTheme`): Die Bilder zeigen also die
// Farben, die die App malt, nicht abgeschriebene Werte.
//
// QTMUX_ROLEUI_SHOT_DIR=<ordner> legt Bilder ab (Beleg für Berichte), sonst nichts.
#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

#include "ColorScheme.h"
#include "HierarchyStore.h"
#include "ITerminalBackend.h"
#include "RoleOverview.h"
#include "Session.h"
#include "SessionModel.h"
#include "Theme.h"

using qtmux::ColorSchemeRegistry;
using qtmux::Theme;

namespace {
const QStringList kRoles = {QStringLiteral("meta-coordinator"), QStringLiteral("coordinator"),
                            QStringLiteral("worker"), QStringLiteral("reviewer"),
                            QStringLiteral("tester")};

// Die Theme-Hülle: jede benutzte Eigenschaft an das echte Theme. Fehlt hier eine, die eine
// geladene Datei nutzt, meldet QML einen Fehler, und der Ladetest wird rot.
const char *kThemeShim =
    "pragma Singleton\nimport QtQuick\nQtObject {\n"
    "  readonly property bool dark: realTheme.dark\n"
    "  readonly property color bgSidebar: realTheme.bgSidebar\n"
    "  readonly property color bgMain: realTheme.bgMain\n"
    "  readonly property color bgElevated: realTheme.bgElevated\n"
    "  readonly property color sidebarHover: realTheme.sidebarHover\n"
    "  readonly property color sidebarSelected: realTheme.sidebarSelected\n"
    "  readonly property color border: realTheme.border\n"
    "  readonly property color accent: realTheme.accent\n"
    "  readonly property color accentText: realTheme.accentText\n"
    "  readonly property color textBright: realTheme.textBright\n"
    "  readonly property color textDim: realTheme.textDim\n"
    "  readonly property color ok: realTheme.ok\n"
    "  readonly property color warn: realTheme.warn\n"
    "  readonly property color danger: realTheme.danger\n"
    "  readonly property color muted: realTheme.muted\n"
    "  readonly property color roleMeta: realTheme.roleMeta\n"
    "  readonly property color roleCoordinator: realTheme.roleCoordinator\n"
    "  readonly property color roleWorker: realTheme.roleWorker\n"
    "  readonly property color roleReviewer: realTheme.roleReviewer\n"
    "  readonly property color roleTester: realTheme.roleTester\n"
    "  function roleColor(k) { return realTheme.roleColor(k) }\n"
    "}\n";

// UpdateIcon liest das Update-Viewmodel (`Updates`), das hier fehlt; die Knöpfe des Dialogs
// zeigen kein Zeichen. Darum eine leere Hülle mit denselben Eigenschaften.
const char *kUpdateIconShim =
    "import QtQuick\nItem { property string name; property color color; property int size: 14 }\n";

class NullBackend final : public qtmux::ITerminalBackend {
public:
    bool start(int, int) override { setState(qtmux::BackendState::Running); return true; }
    void write(const QByteArray &) override {}
    void resize(int, int) override {}
    void terminate() override { setState(qtmux::BackendState::Closed); }
    qint64 processId() const override { return -1; }
};

QString uid(int n) { return QStringLiteral("b0000000-0000-4000-8000-%1").arg(n, 12, 10, QLatin1Char('0')); }

QQuickItem *findItem(QQuickItem *root, const QString &name)
{
    if (!root) return nullptr;
    if (root->objectName() == name) return root;
    for (QQuickItem *c : root->childItems())
        if (QQuickItem *f = findItem(c, name)) return f;
    return nullptr;
}
} // namespace

class tst_roleui : public QObject {
    Q_OBJECT

private:
    QTemporaryDir m_dir;
    QTemporaryDir m_settings;
    Theme *m_theme = nullptr;

    bool writeFile(const QString &rel, const QByteArray &content)
    {
        QFile f(m_dir.filePath(rel));
        return f.open(QIODevice::WriteOnly) && f.write(content) == content.size();
    }
    bool copyReal(const QString &source, const QString &rel)
    {
        QFile real(QStringLiteral(QTMUX_SOURCE_DIR "/") + source);
        return real.open(QIODevice::ReadOnly) && writeFile(rel, real.readAll());
    }
    void setDark(bool dark)
    {
        ColorSchemeRegistry::instance()->setDarkScheme(QStringLiteral("QTmux Dunkel"));
        ColorSchemeRegistry::instance()->setLightScheme(QStringLiteral("QTmux Hell"));
        m_theme->setMode(dark ? Theme::Dark : Theme::Light);
    }
    QObject *create(QQmlEngine &engine, const QByteArray &qml, QString *err)
    {
        engine.addImportPath(m_dir.path());
        engine.rootContext()->setContextProperty(QStringLiteral("realTheme"), m_theme);
        QQmlComponent comp(&engine);
        comp.setData(qml, QUrl::fromLocalFile(m_dir.filePath(QStringLiteral("probe.qml"))));
        QObject *o = comp.create();
        if (!o && err) *err = comp.errorString();
        return o;
    }
    static void shoot(QQuickWindow *win, const QString &name, int upscale = 1)
    {
        const QString dir = qEnvironmentVariable("QTMUX_ROLEUI_SHOT_DIR");
        if (dir.isEmpty()) return;
        QImage img = win->grabWindow();
        if (upscale > 1)
            img = img.scaled(img.size() * upscale, Qt::IgnoreAspectRatio, Qt::FastTransformation);
        QVERIFY(img.save(QDir(dir).filePath(name + QStringLiteral(".png"))));
    }

private slots:
    void initTestCase()
    {
        QVERIFY(m_dir.isValid() && m_settings.isValid());
        QStandardPaths::setTestModeEnabled(true);
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_settings.path());
        m_theme = new Theme(this);
        QVERIFY(QDir(m_dir.path()).mkpath(QStringLiteral("QTmux")));
        QVERIFY(copyReal(QStringLiteral("qml/Ui/RoleGlyph.qml"), QStringLiteral("QTmux/RoleGlyph.qml")));
        for (const char *f : {"qml/Ui/AppDialog.qml", "qml/Ui/AppComboBox.qml", "qml/Ui/AppPopupBg.qml",
                              "qml/Ui/UpdateButton.qml", "qml/dialogs/RoleMembershipDialog.qml"})
            QVERIFY(copyReal(QString::fromLatin1(f),
                             QStringLiteral("QTmux/") + QFileInfo(QString::fromLatin1(f)).fileName()));
        QVERIFY(writeFile(QStringLiteral("QTmux/UpdateIcon.qml"), kUpdateIconShim));
        QVERIFY(writeFile(QStringLiteral("QTmux/Theme.qml"), kThemeShim));
        QVERIFY(writeFile(QStringLiteral("QTmux/qmldir"),
                          "module QTmux\n"
                          "singleton Theme 1.0 Theme.qml\n"
                          "RoleGlyph 1.0 RoleGlyph.qml\n"
                          "AppDialog 1.0 AppDialog.qml\n"
                          "AppComboBox 1.0 AppComboBox.qml\n"
                          "AppPopupBg 1.0 AppPopupBg.qml\n"
                          "UpdateButton 1.0 UpdateButton.qml\n"
                          "UpdateIcon 1.0 UpdateIcon.qml\n"
                          "RoleMembershipDialog 1.0 RoleMembershipDialog.qml\n"));
        qmlRegisterType<qtmux::RoleOverview>("QTmux", 1, 0, "RoleOverview");
    }

    // Jede Rolle hat ein Zeichen in ihrer Farbe; „none“ und Unbekanntes zeichnen nichts.
    void glyphPerRole_data()
    {
        QTest::addColumn<bool>("dark");
        QTest::newRow("hell") << false;
        QTest::newRow("dunkel") << true;
    }
    void glyphPerRole()
    {
        QFETCH(bool, dark);
        setDark(dark);
        QQmlEngine engine;
        QString err;
        QScopedPointer<QObject> root(create(engine,
            "import QtQuick\nimport QTmux\n"
            "Window {\n"
            "  width: 6 * 22 + 6; height: 54; visible: true; color: Theme.bgSidebar\n"
            "  property alias row: row\n"
            "  Column { x: 6; y: 6; spacing: 8\n"
            "    Row { id: row; spacing: 12\n"
            "      Repeater { model: [\"meta-coordinator\", \"coordinator\", \"worker\", \"reviewer\", \"tester\", \"none\"]\n"
            "        RoleGlyph { role: modelData } } }\n"
            "    Row { spacing: 6\n"
            "      Repeater { model: [\"meta-coordinator\", \"coordinator\", \"worker\", \"reviewer\", \"tester\"]\n"
            "        RoleGlyph { role: modelData; size: 16 } } }\n"
            "  }\n"
            "}\n", &err));
        QVERIFY2(root, qPrintable(err));
        auto *win = qobject_cast<QQuickWindow *>(root.data());
        QVERIFY(win);
        QQuickItem *row = root->property("row").value<QQuickItem *>();
        QVERIFY(row);
        QList<QQuickItem *> glyphs;
        for (QQuickItem *c : row->childItems())
            if (c->property("role").isValid()) glyphs << c;
        QCOMPARE(glyphs.size(), 6);
        for (int i = 0; i < 5; ++i) {
            QCOMPARE(glyphs[i]->property("role").toString(), kRoles[i]);
            QVERIFY2(!glyphs[i]->property("path").toString().isEmpty(), qPrintable(kRoles[i]));
            QCOMPARE(glyphs[i]->property("color").value<QColor>(), m_theme->roleColor(kRoles[i]));
            QCOMPARE(glyphs[i]->width(), 10.0);
        }
        QCOMPARE(glyphs[0]->property("strokeOnly").toBool(), true);
        QCOMPARE(glyphs[1]->property("strokeOnly").toBool(), false);
        QVERIFY(glyphs[5]->property("path").toString().isEmpty());
        QCOMPARE(glyphs[5]->width(), 10.0);   // Platz bleibt
        QVERIFY(QTest::qWaitForWindowExposed(win));

        // Das Zeichen malt wirklich in der Rollenfarbe: In seinem Feld gibt es Pixel nahe der
        // Rollenfarbe, im leeren Feld („none“) keine.
        const QImage img = win->grabWindow();
        QVERIFY(!img.isNull());
        const qreal dpr = img.devicePixelRatio();
        auto hits = [&](QQuickItem *g, const QColor &want) {
            const QPointF tl = g->mapToScene(QPointF(0, 0)) * dpr;
            int n = 0;
            for (int y = int(tl.y()); y < int(tl.y() + 10 * dpr); ++y)
                for (int x = int(tl.x()); x < int(tl.x() + 10 * dpr); ++x) {
                    const QColor c = img.pixelColor(x, y);
                    if (qAbs(c.red() - want.red()) < 12 && qAbs(c.green() - want.green()) < 12
                        && qAbs(c.blue() - want.blue()) < 12)
                        ++n;
                }
            return n;
        };
        for (int i = 0; i < 5; ++i)
            QVERIFY2(hits(glyphs[i], m_theme->roleColor(kRoles[i])) >= 8,
                     qPrintable(kRoles[i] + QStringLiteral(": ") + QString::number(hits(glyphs[i], m_theme->roleColor(kRoles[i])))));
        QCOMPARE(hits(glyphs[5], m_theme->roleWorker()), 0);
        shoot(win, QStringLiteral("rollenzeichen-%1").arg(dark ? u"dunkel" : u"hell"));
        shoot(win, QStringLiteral("rollenzeichen-%1-x8").arg(dark ? u"dunkel" : u"hell"), 8);
    }

    // --- Dialog „Rolle und Zugehörigkeit“ ------------------------------------------------

private:
    /// Echte Ablage, echte Sitzungen, echtes Viewmodel; der Dialog im Fenster.
    /// Projekt „alpha“ (Coordinator #1, Worker #2), Sitzung #3 ohne Zugehörigkeit.
    struct DialogRig {
        QTemporaryDir dir;
        qtmux::SessionModel sessions;
        qtmux::HierarchyStore store;
        qtmux::RoleOverview view;
        QQmlEngine engine;
        QScopedPointer<QObject> root;
        QQuickWindow *win = nullptr;
        QObject *dlg = nullptr;

        DialogRig() : store(dir.filePath("h.json"), dir.filePath("a.jsonl"))
        {
            store.setSaveDelayMs(0);
            store.load();
            view.setStoreForTest(&store);
            for (int n = 1; n <= 3; ++n) {
                sessions.setNextSessionUid(uid(n));
                const int row = sessions.createSerialSession(QStringLiteral("qtmux-test-kein-port"), 9600);
                auto *s = static_cast<qtmux::Session *>(sessions.sessionAt(row));
                s->attachBackend(new NullBackend, qtmux::Session::Type::Shell, 80, 24);
                s->start(80, 24);
                s->setTitle(QStringLiteral("Sitzung %1").arg(n));
            }
            view.setSessions(&sessions);
            qtmux::hierarchy::Project a;
            a.id = "alpha";
            a.name = "Alpha";
            a.reviewProfiles = {"sicherheit"};
            store.upsertProject(a);
            store.setMembership({uid(1), {qtmux::hierarchy::NodeKind::Project, "alpha"},
                                 qtmux::hierarchy::Role::Coordinator, {}});
            store.setMembership({uid(2), {qtmux::hierarchy::NodeKind::Project, "alpha"},
                                 qtmux::hierarchy::Role::Worker, {}});
        }
        QQuickItem *item(const QString &name) const
        {
            if (QQuickItem *f = findItem(win->contentItem(), name)) return f;
            auto *popupItem = dlg->property("contentItem").value<QQuickItem *>();
            return findItem(popupItem ? popupItem->parentItem() : nullptr, name);
        }
        void click(const QString &name)
        {
            QQuickItem *it = item(name);
            QVERIFY2(it, qPrintable(name));
            // Nach einer Änderung legt das Layout erst beim nächsten Bild neu aus (Polieren);
            // bis dahin hat eine neue Zeile die Breite 0, und der Klick ginge ins Leere.
            QTRY_VERIFY2(it->width() > 0 && it->height() > 0, qPrintable(name));
            const QPointF c = it->mapToScene(QPointF(it->width() / 2, it->height() / 2));
            QTest::mouseClick(win, Qt::LeftButton, {}, c.toPoint());
        }
        qtmux::hierarchy::Role roleOf(int n) const
        {
            const auto m = store.hierarchy().membershipOf(uid(n));
            return m ? m->role : qtmux::hierarchy::Role::None;
        }
    };

    bool openDialog(DialogRig &rig, const QString &args)
    {
        QString err;
        rig.engine.rootContext()->setContextProperty("theOverview", &rig.view);
        rig.root.reset(create(rig.engine,
            "import QtQuick\nimport QTmux\n"
            "Window { width: 560; height: 700; visible: true; color: Theme.bgMain\n"
            // Palette wie am Hauptfenster (qml/Main.qml): Felder und Knöpfe erben sie.
            "  palette.window: Theme.bgMain; palette.windowText: Theme.textBright\n"
            "  palette.base: Theme.bgElevated; palette.alternateBase: Theme.bgSidebar\n"
            "  palette.text: Theme.textBright; palette.button: Theme.bgElevated\n"
            "  palette.buttonText: Theme.textBright; palette.highlight: Theme.accent\n"
            "  palette.highlightedText: Theme.accentText; palette.mid: Theme.border\n"
            "  palette.dark: Theme.border; palette.placeholderText: Theme.textDim\n"
            "  property alias dlg: d\n"
            "  RoleMembershipDialog { id: d; overview: theOverview }\n"
            "}\n", &err));
        if (!rig.root) { qWarning() << err; return false; }
        rig.win = qobject_cast<QQuickWindow *>(rig.root.data());
        rig.dlg = rig.root->property("dlg").value<QObject *>();
        if (!rig.win || !rig.dlg || !QTest::qWaitForWindowExposed(rig.win)) return false;
        rig.win->requestActivate();
        QMetaObject::invokeMethod(rig.dlg, "openFor", Q_ARG(QVariant, args.section('|', 0, 0)),
                                  Q_ARG(QVariant, args.section('|', 1, 1)), Q_ARG(QVariant, args.section('|', 2, 2)),
                                  Q_ARG(QVariant, args.section('|', 3, 3)));
        return QTest::qWaitFor([&] { return rig.dlg->property("opened").toBool(); }, 3000);
    }

private slots:
    void dialogShowsLockedRolesWithReason_data()
    {
        QTest::addColumn<bool>("dark");
        QTest::newRow("hell") << false;
        QTest::newRow("dunkel") << true;
    }
    void dialogShowsLockedRolesWithReason()
    {
        QFETCH(bool, dark);
        setDark(dark);
        DialogRig rig;
        QVERIFY(openDialog(rig, uid(3) + "|project|alpha|worker"));
        QCOMPARE(rig.dlg->property("width").toReal(), 440.0);
        QVERIFY(rig.dlg->property("title").toString().startsWith("Rolle und Zugehörigkeit · Sitzung 3 (#"));
        // Sechs Rollen in der Reihenfolge des Entwurfs; gesperrte bleiben sichtbar mit Grund.
        for (const char *r : {"meta-coordinator", "coordinator", "worker", "reviewer", "tester", "none"})
            QVERIFY2(rig.item(QStringLiteral("role-") + r), r);
        QQuickItem *coord = rig.item("role-coordinator");
        QVERIFY(coord->opacity() < 1.0);
        const QVariantList opts = rig.dlg->property("options").toList();
        QCOMPARE(opts.at(1).toMap().value("reason").toString(), QStringLiteral("Projekt hat schon einen (#%1)")
                     .arg(static_cast<qtmux::Session *>(rig.sessions.sessionAt(0))->id()));
        QCOMPARE(opts.at(0).toMap().value("reason").toString(), QStringLiteral("nur an einer Familie"));
        // Kasten „Was ein Worker darf“ mit dem Satz des Entwurfs.
        QVERIFY(rig.item("capabilities"));
        QVERIFY(rig.dlg->property("capabilityLines").toStringList().first().startsWith("Setzt einen Auftrag um"));
        // Prüfprofil nur für Reviewer.
        QCOMPARE(rig.item("profileBox")->isEnabled(), false);
        QTRY_VERIFY(rig.item("role-none")->width() > 0 && rig.item("capabilities")->height() > 0);
        QVERIFY(rig.item("role-worker")->property("selected").toBool());
        QVERIFY(!rig.item("role-coordinator")->activeFocusOnTab());   // gesperrt: nicht per Tab
        shoot(rig.win, QStringLiteral("dialog-rolle-%1").arg(dark ? u"dunkel" : u"hell"));
    }

    void dialogSetsRoleByMouseAndEnter()
    {
        setDark(false);
        DialogRig rig;
        QVERIFY(openDialog(rig, uid(3) + "|project|alpha|"));
        QCOMPARE(rig.dlg->property("role").toString(), QStringLiteral("none"));
        rig.click("role-reviewer");
        QCOMPARE(rig.dlg->property("role").toString(), QStringLiteral("reviewer"));
        QVERIFY(rig.item("profileBox")->isEnabled());
        // Klick auf eine gesperrte Rolle ändert nichts.
        rig.click("role-coordinator");
        QCOMPARE(rig.dlg->property("role").toString(), QStringLiteral("reviewer"));
        rig.click("role-tester");
        QTest::keyClick(rig.win, Qt::Key_Return);
        QTRY_VERIFY(!rig.dlg->property("visible").toBool());
        QCOMPARE(rig.roleOf(3), qtmux::hierarchy::Role::Tester);
    }

    void dialogApplyButtonByMouse()
    {
        setDark(false);
        DialogRig rig;
        QVERIFY(openDialog(rig, uid(2)));
        QCOMPARE(rig.dlg->property("role").toString(), QStringLiteral("worker"));   // Bestand vorbelegt
        rig.click("role-reviewer");
        rig.click("applyButton");
        QTRY_VERIFY(!rig.dlg->property("visible").toBool());
        QCOMPARE(rig.roleOf(2), qtmux::hierarchy::Role::Reviewer);
    }

    void dialogRefusesForbiddenPreset()
    {
        setDark(false);
        DialogRig rig;
        const QByteArray before = rig.store.hierarchy().toJson();
        // Vorbelegung aus einem verbotenen Ziehen: zweiter Coordinator.
        QVERIFY(openDialog(rig, uid(3) + "|project|alpha|coordinator"));
        QCOMPARE(rig.dlg->property("canApply").toBool(), false);
        QCOMPARE(rig.item("applyButton")->isEnabled(), false);
        QTest::keyClick(rig.win, Qt::Key_Return);   // Enter löst nichts aus
        QVERIFY(rig.dlg->property("visible").toBool());
        QTest::keyClick(rig.win, Qt::Key_Escape);   // Esc schließt ohne Änderung
        QTRY_VERIFY(!rig.dlg->property("visible").toBool());
        QCOMPARE(rig.store.hierarchy().toJson(), before);
    }

    // Sitzungstitel kommen vom laufenden Programm (OSC): Markup darin bleibt Text.
    void dialogShowsForeignTitleAsText()
    {
        setDark(false);
        DialogRig rig;
        static_cast<qtmux::Session *>(rig.sessions.sessionAt(0))->setTitle("<b>fett</b><img src=\"file:///nicht-da.png\">");
        QVERIFY(openDialog(rig, uid(3) + "|project|alpha|worker"));
        QQuickItem *title = rig.item("titleLabel");
        QVERIFY(title);
        QCOMPARE(title->property("textFormat").toInt(), 0);   // Text.PlainText
        // Der Worker meldet an Sitzung 1: deren Titel steht in den Rechten.
        QTRY_VERIFY(rig.item("capLine"));
        QList<QQuickItem *> lines;
        std::function<void(QQuickItem *)> walk = [&](QQuickItem *i) {
            if (i->objectName() == "capLine") lines << i;
            for (QQuickItem *c : i->childItems()) walk(c);
        };
        walk(rig.item("capabilities"));
        bool seen = false;
        for (QQuickItem *l : lines) {
            QCOMPARE(l->property("textFormat").toInt(), 0);
            seen = seen || l->property("text").toString().contains("<b>fett</b>");
        }
        QVERIFY(seen);
    }

    void dialogLeavesProject()
    {
        setDark(false);
        DialogRig rig;
        QVERIFY(openDialog(rig, uid(2) + "|none||"));
        QCOMPARE(rig.dlg->property("role").toString(), QStringLiteral("none"));
        QTest::keyClick(rig.win, Qt::Key_Return);
        QTRY_VERIFY(!rig.dlg->property("visible").toBool());
        QVERIFY(!rig.store.hierarchy().membershipOf(uid(2)));
    }
};

int main(int argc, char **argv)
{
    if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM")) qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("QTmuxTest"));
    QCoreApplication::setApplicationName(QStringLiteral("tst_roleui"));
    tst_roleui t;
    return QTest::qExec(&t, argc, argv);
}

#include "tst_roleui.moc"
