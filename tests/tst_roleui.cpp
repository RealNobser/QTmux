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
#include <QFontDatabase>
#include <QMetaMethod>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QImage>
#include <QJsonDocument>
#include <QQmlComponent>
#include <functional>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlProperty>
#include <QPointer>
#include <QFontInfo>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QQmlExpression>
#include <QRegularExpression>
#include <QDirIterator>
#include <QTranslator>
#include <QtTest>

#include "UiTestEnv.h"
#include "gate_helpers.h"
#include "ColorScheme.h"
#include "FamilySetup.h"
#include "RoleRights.h"
#include "HierarchyStore.h"
#include "ITerminalBackend.h"
#include "KeyedListModel.h"
#include "RoleOverview.h"
#include "Session.h"
#include "SessionModel.h"
#include "TaskBoard.h"
#include "ProjectSettingsSetup.h"
#include "TaskBookStore.h"
#include "Theme.h"
#include "SceneStill.h"
#include "ButtonArea.h"
#include "DialogSettled.h"
#include "SecondClick.h"
#include "TestSpeaks.h"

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

/// Klickt die Mitte des Elements an, aber nur, wenn sie im Fenster liegt. Liegt sie in einer
/// rollbaren Fläche außerhalb, wird erst hingerollt. Sonst ein Satz statt eines Klicks ins Leere
/// (auf dem Windows-Runner lag ein Knopf bei x = 1296 in einem 1280 breiten Fenster).
QString clickProblem(QQuickWindow *win, QQuickItem *it, Qt::MouseButton button = Qt::LeftButton)
{
    if (!it) return QStringLiteral("Klickziel fehlt");
    const QPointF mid(it->width() / 2, it->height() / 2);
    for (QQuickItem *a = it->parentItem(); a; a = a->parentItem()) {
        if (!a->inherits("QQuickFlickable")) continue;
        const qreal y = it->mapToItem(a, mid).y();
        if (y >= 0 && y < a->height()) continue;
        const qreal most = qMax<qreal>(0, a->property("contentHeight").toReal() - a->height());
        a->setProperty("contentY", qBound<qreal>(0, a->property("contentY").toReal() + y - a->height() / 2, most));
    }
    const QPointF c = it->mapToScene(mid);
    if (!QRectF(0, 0, win->width(), win->height()).contains(c))
        return QStringLiteral("Klickziel „%1“ liegt bei %2, %3 außerhalb des Fensters (%4 × %5)")
            .arg(it->objectName()).arg(c.x()).arg(c.y()).arg(win->width()).arg(win->height());
    QTest::mouseClick(win, button, {}, c.toPoint());
    return {};
}

/// Ziehen mit echten Mausereignissen, losgelassen wird nicht. Das Fenster muss hoch genug sein, dass
/// Quelle und Ziel auch mit den breiten Zeichen eines Systems ohne Schriften zugleich zu sehen sind. Beide Enden liegen nachweislich im
/// Fenster und in der rollenden Fläche: Es wird so weit gerollt, dass die Quelle oben steht, und
/// das Ziel an der Mitte seines SICHTBAREN Teils getroffen (Abstand zum Rand, sonst rollt die
/// Fläche beim Ziehen mit). Geht das nicht, sagt ein Satz, warum; `end` ist der Ort des Loslassens.
QString dragProblem(QQuickWindow *win, QQuickItem *from, QQuickItem *to, QPoint *end)
{
    if (!from || !to) return QStringLiteral("Quelle oder Ziel fehlt");
    QQuickItem *area = to->parentItem();
    while (area && !area->inherits("QQuickFlickable")) area = area->parentItem();
    const auto sceneRect = [](QQuickItem *i) { return i->mapRectToScene(QRectF(0, 0, i->width(), i->height())); };
    QRectF room(0, 0, win->width(), win->height());
    constexpr qreal edge = 40;   // etwas mehr als der Randstreifen `edgeBand` der Übersicht
    if (area) {
        room = room.intersected(sceneRect(area)).adjusted(0, edge, 0, -edge);
        const auto seen = [&] { return sceneRect(to).intersected(room).height(); };
        if (seen() < 16) {
            const qreal most = qMax<qreal>(0, area->property("contentHeight").toReal() - area->height());
            const qreal up = sceneRect(from).top() - sceneRect(area).top() - 4;
            area->setProperty("contentY", qBound<qreal>(0, area->property("contentY").toReal() + up, most));
        }
    }
    const QRectF part = sceneRect(to).intersected(room);
    const QPointF a = sceneRect(from).center();
    if (part.height() < 8 || part.width() < 8)
        return QStringLiteral("Ziel „%1“ ist nicht sichtbar: %2 bis %3, sichtbar ist %4 bis %5")
            .arg(to->objectName()).arg(sceneRect(to).top()).arg(sceneRect(to).bottom()).arg(room.top()).arg(room.bottom());
    if (!QRectF(0, 0, win->width(), win->height()).contains(a))
        return QStringLiteral("Quelle „%1“ liegt bei %2, %3 außerhalb des Fensters").arg(from->objectName()).arg(a.x()).arg(a.y());
    const QPoint p = a.toPoint(), q = part.center().toPoint();
    QTest::mousePress(win, Qt::LeftButton, {}, p);
    for (int i = 1; i <= 10; ++i) {
        QTest::mouseMove(win, p + (q - p) * i / 10);
        QTest::qWait(10);
    }
    *end = q;
    return {};
}
} // namespace

#define DRAG(win, from, to, end) do { const QString why_ = dragProblem(win, from, to, end); QVERIFY2(why_.isEmpty(), qPrintable(why_)); } while (false)
#define CLICK(...) do { const QString why_ = clickProblem(__VA_ARGS__); QVERIFY2(why_.isEmpty(), qPrintable(why_)); } while (false)

class Caller : public QObject {       // ein Signal eines Elements, dessen Klasse nicht öffentlich ist
    Q_OBJECT
    std::function<void()> m_what;
public:
    explicit Caller(std::function<void()> what) : m_what(std::move(what)) {}
public slots:
    void call() { m_what(); }
};

class tst_roleui : public QObject {
    Q_OBJECT

private:
    QTemporaryDir m_dir;
    QTemporaryDir m_settings;
    Theme *m_theme = nullptr;
    /// Warum `openDialog`/`openOverview` scheiterte: ein Satz statt eines stummen „false“ nach
    /// Zeitablauf (die Vorbedingung Fenster, Aktivierung, Fokus, Dialog wird einzeln genannt).
    QString m_why;
    static QString windowState(QQuickWindow *w)
    {
        return QStringLiteral("Plattform %1, Fenster %2 × %3, belichtet %4, aktiv %5, Fokus bei „%6“")
            .arg(QGuiApplication::platformName())
            .arg(w ? w->width() : -1).arg(w ? w->height() : -1)
            .arg(int(w && w->isExposed())).arg(int(w && w->isActive()))
            .arg(w && w->activeFocusItem() ? w->activeFocusItem()->objectName() : QStringLiteral("niemand"));
    }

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
        qtmux_test::applyWideFontIfAsked();
        QVERIFY(m_dir.isValid() && m_settings.isValid());
        QStandardPaths::setTestModeEnabled(true);
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_settings.path());
        m_theme = new Theme(this);
        QVERIFY(QDir(m_dir.path()).mkpath(QStringLiteral("QTmux")));
        QVERIFY(copyReal(QStringLiteral("qml/Ui/RoleGlyph.qml"), QStringLiteral("QTmux/RoleGlyph.qml")));
        for (const char *f : {"qml/Ui/AppDialog.qml", "qml/Ui/AppComboBox.qml", "qml/Ui/AppPopupBg.qml",
                              "qml/Ui/UpdateButton.qml", "qml/Ui/DialogField.qml", "qml/Ui/DialogFocusGuard.qml", "qml/Ui/DialogBody.qml",
                              "qml/dialogs/RoleMembershipDialog.qml", "qml/dialogs/FamilyDialog.qml", "qml/Ui/NoticeBox.qml", "qml/Ui/FirstSetupNote.qml",
                              "qml/dialogs/TaskDecisionDialog.qml", "qml/dialogs/TaskCloseDialog.qml", "qml/dialogs/ProjectDeleteDialog.qml", "qml/Ui/DialogCheck.qml",
                              "qml/overview/OverviewView.qml", "qml/overview/OverviewCard.qml",
                              "qml/overview/ProjectCard.qml", "qml/overview/TaskList.qml", "qml/overview/TaskChecks.qml", "qml/overview/FamilyFrame.qml",
                              "qml/overview/WaitingPanel.qml", "qml/overview/ScrollKeeper.qml", "qml/overview/DashedFrame.qml",
                              "qml/overview/Caret.qml"})
            QVERIFY(copyReal(QString::fromLatin1(f),
                             QStringLiteral("QTmux/") + QFileInfo(QString::fromLatin1(f)).fileName()));
        QVERIFY(writeFile(QStringLiteral("QTmux/UpdateIcon.qml"), kUpdateIconShim));
        QVERIFY(writeFile(QStringLiteral("QTmux/Theme.qml"), kThemeShim));
        QVERIFY(writeFile(QStringLiteral("QTmux/App.qml"),
                          "pragma Singleton\nimport QtQuick\nQtObject { property string language: \"de\" }\n"));
        QVERIFY(writeFile(QStringLiteral("QTmux/qmldir"),
                          "module QTmux\n"
                          "singleton Theme 1.0 Theme.qml\n"
                          "singleton App 1.0 App.qml\n"
                          "RoleGlyph 1.0 RoleGlyph.qml\n"
                          "AppDialog 1.0 AppDialog.qml\n"
                          "AppComboBox 1.0 AppComboBox.qml\n"
                          "AppPopupBg 1.0 AppPopupBg.qml\n"
                          "UpdateButton 1.0 UpdateButton.qml\n"
                          "UpdateIcon 1.0 UpdateIcon.qml\n"
                          "RoleMembershipDialog 1.0 RoleMembershipDialog.qml\n"
                          "DialogField 1.0 DialogField.qml\n"
                          "DialogFocusGuard 1.0 DialogFocusGuard.qml\n"
                          "DialogBody 1.0 DialogBody.qml\n"
                          "FamilyDialog 1.0 FamilyDialog.qml\n"
                          "NoticeBox 1.0 NoticeBox.qml\n"
                          "FirstSetupNote 1.0 FirstSetupNote.qml\n"
                          "TaskDecisionDialog 1.0 TaskDecisionDialog.qml\n"
                          "TaskCloseDialog 1.0 TaskCloseDialog.qml\n"
                          "ProjectDeleteDialog 1.0 ProjectDeleteDialog.qml\n"
                          "DialogCheck 1.0 DialogCheck.qml\n"
                          "OverviewView 1.0 OverviewView.qml\n"
                          "OverviewCard 1.0 OverviewCard.qml\n"
                          "ProjectCard 1.0 ProjectCard.qml\n"
                          "FamilyFrame 1.0 FamilyFrame.qml\n"
                          "TaskList 1.0 TaskList.qml\n"
                          "TaskChecks 1.0 TaskChecks.qml\n"
                          "WaitingPanel 1.0 WaitingPanel.qml\n"
                          "ScrollKeeper 1.0 ScrollKeeper.qml\n"
                          "DashedFrame 1.0 DashedFrame.qml\n"
                          "Caret 1.0 Caret.qml\n"));
        qmlRegisterType<qtmux::RoleOverview>("QTmux", 1, 0, "RoleOverview");
        qmlRegisterType<qtmux::KeyedListModel>("QTmux", 1, 0, "KeyedListModel");
        qmlRegisterType<qtmux::TaskBoard>("QTmux", 1, 0, "TaskBoard");
        qmlRegisterType<qtmux::RoleRights>("QTmux", 1, 0, "RoleRights");
        qmlRegisterType<qtmux::FamilySetup>("QTmux", 1, 0, "FamilySetup");
        qmlRegisterType<qtmux::ProjectSettingsSetup>("QTmux", 1, 0, "ProjectSettingsSetup");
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
        qtmux::TaskBoard board;
        QQmlEngine engine;
        QScopedPointer<QObject> root;
        QQuickWindow *win = nullptr;
        QObject *dlg = nullptr;

        explicit DialogRig(int count = 3, bool withAlpha = true)
            : store(dir.filePath("h.json"), dir.filePath("a.jsonl"))
        {
            store.setSaveDelayMs(0);
            store.load();
            view.setStoreForTest(&store);
            for (int n = 1; n <= count; ++n) {
                sessions.setNextSessionUid(uid(n));
                const int row = sessions.createSerialSession(QStringLiteral("qtmux-test-kein-port"), 9600);
                auto *s = static_cast<qtmux::Session *>(sessions.sessionAt(row));
                s->attachBackend(new NullBackend, qtmux::Session::Type::Shell, 80, 24);
                s->start(80, 24);
                s->setTitle(QStringLiteral("Sitzung %1").arg(n));
            }
            view.setSessions(&sessions);
            board.setStoresForTest(&store, nullptr);
            board.setSessions(&sessions);
            if (!withAlpha) return;
            qtmux::hierarchy::Project a;
            a.id = "alpha";
            a.name = "Alpha";
            a.reviewProfiles = {"sicherheit"};
            store.upsertProject(gatehelp::old(a));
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
            QVERIFY2(dialogsSettled(root.data()), qPrintable(name + QStringLiteral(": der Dialog bleibt gesperrt")));
            CLICK(win, it);
        }
        // Ein Häkchen setzen, mit der Maus. Fehlt es, ist der Fall rot, statt dass das ganze Programm abstürzt.
        void tick(const char *name)
        {
            QTRY_VERIFY2(item(name) && item(name)->isVisible() && !item(name)->property("checked").toBool(), name);
            click(QString::fromLatin1(name));
            if (QTest::currentTestFailed()) return;
            QTRY_VERIFY2(item(name)->property("checked").toBool(), name);
        }
        // Eine Taste, wie ein Mensch sie drückt: nachdem er gesehen hat, was dasteht.
        void press(Qt::Key key)
        {
            QVERIFY2(dialogsSettled(root.data()), "der Dialog bleibt gesperrt");
            QTest::keyClick(win, key);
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
        m_why.clear();
        if (!rig.root) { m_why = QStringLiteral("QML lädt nicht: ") + err; return false; }
        rig.win = qobject_cast<QQuickWindow *>(rig.root.data());
        rig.dlg = rig.root->property("dlg").value<QObject *>();
        if (!rig.win || !rig.dlg) { m_why = QStringLiteral("kein Fenster oder kein Dialog im Aufbau"); return false; }
        if (!QTest::qWaitForWindowExposed(rig.win)) {
            m_why = QStringLiteral("Fenster wurde nicht belichtet: ") + windowState(rig.win);
            return false;
        }
        // Aktivierung ist keine Vorbedingung: Tasten gehen an das Fokuselement des Fensters,
        // auch wenn das System das Fenster nicht aktiv macht.
        rig.win->requestActivate();
        QMetaObject::invokeMethod(rig.dlg, "openFor", Q_ARG(QVariant, args.section('|', 0, 0)),
                                  Q_ARG(QVariant, args.section('|', 1, 1)), Q_ARG(QVariant, args.section('|', 2, 2)),
                                  Q_ARG(QVariant, args.section('|', 3, 3)));
        if (!QTest::qWaitFor([&] { return rig.dlg->property("opened").toBool(); }, 3000)) {
            m_why = QStringLiteral("Dialog ging nicht auf (openFor mit „%1“): ").arg(args) + windowState(rig.win);
            return false;
        }
        return true;
    }

    // Denselben Dialog noch einmal öffnen (Eigenschaften, die der Test setzte, bleiben).
    bool openDialogAgain(DialogRig &rig, const QString &who)
    {
        m_why = QStringLiteral("Dialog ging nicht wieder auf");
        return QMetaObject::invokeMethod(rig.dlg, "openFor", Q_ARG(QVariant, who), Q_ARG(QVariant, QVariant()),
                                         Q_ARG(QVariant, QVariant()), Q_ARG(QVariant, QVariant()))
               && QTest::qWaitFor([&] { return rig.dlg->property("opened").toBool(); }, 3000);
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
        QVERIFY2(openDialog(rig, uid(3) + "|project|alpha|worker"), qPrintable(m_why));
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
        QVERIFY2(openDialog(rig, uid(3) + "|project|alpha|"), qPrintable(m_why));
        QCOMPARE(rig.dlg->property("role").toString(), QStringLiteral("none"));
        rig.click("role-reviewer");
        QCOMPARE(rig.dlg->property("role").toString(), QStringLiteral("reviewer"));
        QVERIFY(rig.item("profileBox")->isEnabled());
        // Klick auf eine gesperrte Rolle ändert nichts.
        rig.click("role-coordinator");
        QCOMPARE(rig.dlg->property("role").toString(), QStringLiteral("reviewer"));
        rig.click("role-tester");
        rig.press(Qt::Key_Return);
        QTRY_VERIFY(!rig.dlg->property("visible").toBool());
        QCOMPARE(rig.roleOf(3), qtmux::hierarchy::Role::Tester);
    }

    void dialogApplyButtonByMouse()
    {
        setDark(false);
        DialogRig rig;
        QVERIFY2(openDialog(rig, uid(2)), qPrintable(m_why));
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
        QVERIFY2(openDialog(rig, uid(3) + "|project|alpha|coordinator"), qPrintable(m_why));
        QCOMPARE(rig.dlg->property("canApply").toBool(), false);
        QCOMPARE(rig.item("applyButton")->isEnabled(), false);
        rig.press(Qt::Key_Return);   // Enter löst nichts aus
        QVERIFY(rig.dlg->property("visible").toBool());
        QTest::keyClick(rig.win, Qt::Key_Escape);   // Esc schließt ohne Änderung
        QTRY_VERIFY(!rig.dlg->property("visible").toBool());
        QCOMPARE(rig.store.hierarchy().toJson(), before);
    }

    // Nachbesserung P4: Was der Dialog zeigt, ist, was er schickt. Ein Prüfprofil, das am neuen
    // Knoten nicht gilt, wird sichtbar zurückgesetzt: bei der Vorbelegung aus dem Ziehen und
    // beim Wechsel in „Gehört zu“.
    void dialogResetsProfileThatDoesNotFitTheNode_data()
    {
        QTest::addColumn<bool>("viaBox");
        QTest::newRow("vorbelegt (Ziehen)") << false;
        QTest::newRow("Wechsel in Gehört zu") << true;
    }
    void dialogResetsProfileThatDoesNotFitTheNode()
    {
        QFETCH(bool, viaBox);
        setDark(false);
        DialogRig rig(4);
        qtmux::hierarchy::Project b;
        b.id = "beta";
        b.name = "Beta";
        b.reviewProfiles = {"leistung"};
        QVERIFY(rig.store.upsertProject(gatehelp::old(b)));
        QVERIFY(rig.store.setMembership({uid(4), {qtmux::hierarchy::NodeKind::Project, "alpha"},
                                         qtmux::hierarchy::Role::Reviewer, "sicherheit"}));
        if (viaBox) {
            QVERIFY2(openDialog(rig, uid(4)), qPrintable(m_why));
            QCOMPARE(rig.dlg->property("reviewProfile").toString(), QStringLiteral("sicherheit"));
            QCOMPARE(rig.dlg->property("profileNote").toString(), QString());
            QQuickItem *box = rig.item("nodeBox");
            const QVariantList m = box->property("model").toList();
            int beta = -1;
            for (int i = 0; i < m.size(); ++i)
                if (m.at(i).toMap().value("id").toString() == QLatin1String("beta")) beta = i;
            QVERIFY(beta >= 0);
            box->setProperty("currentIndex", beta);
            QVERIFY(QMetaObject::invokeMethod(box, "activated", Q_ARG(int, beta)));
        } else {
            QVERIFY2(openDialog(rig, uid(4) + "|project|beta|reviewer"), qPrintable(m_why));
        }
        QCOMPARE(rig.dlg->property("nodeId").toString(), QStringLiteral("beta"));
        QCOMPARE(rig.dlg->property("reviewProfile").toString(), QString());   // „ohne Prüfprofil“
        QCOMPARE(rig.item("profileBox")->property("currentIndex").toInt(), 0);
        QTRY_VERIFY(rig.item("profileNote")->isVisible());
        QVERIFY(rig.item("profileNote")->property("text").toString().contains("„sicherheit“"));
        QCOMPARE(rig.item("profileNote")->property("textFormat").toInt(), 0);
        rig.click("applyButton");
        QTRY_VERIFY(!rig.dlg->property("visible").toBool());
        const auto mem = rig.store.hierarchy().membershipOf(uid(4));
        QVERIFY(mem);
        QCOMPARE(mem->node.id, QStringLiteral("beta"));
        QCOMPARE(mem->reviewProfile, QString());
    }

    // Der Dialog sagt, woher ein Prüfprofil und woher eine Familie kommen, und nur dort, wo es hilft.
    void dialogShowsTheWayToProfilesAndFamilies()
    {
        setDark(false);
        DialogRig rig(4);
        qtmux::hierarchy::Project b;
        b.id = "beta";
        b.name = "Beta";
        b.reviewProfiles = {"leistung"};
        QVERIFY(rig.store.upsertProject(gatehelp::old(b)));
        QVERIFY2(openDialog(rig, uid(2) + "|||"), qPrintable(m_why));   // Worker in „alpha“
        const auto text = [&](const char *n) { return rig.item(n)->property("text").toString(); };
        const auto seen = [&](const char *n) { return rig.item(n)->isVisible(); };
        const auto place = [&](const char *kind, const char *id) {
            QVERIFY(QMetaObject::invokeMethod(rig.dlg, "placeAt", Q_ARG(QVariant, QString::fromLatin1(kind)), Q_ARG(QVariant, QString::fromLatin1(id))));
        };
        QVERIFY(!seen("profileGuide") && !seen("settingsButton"));
        QVERIFY(seen("familyHint"));
        QCOMPARE(text("familyHint"), QStringLiteral("Meta-Coordinator: Dafür braucht es eine Familie. Sie legen sie mit Ansicht › „Familie anlegen …“ an."));

        rig.click("role-reviewer");
        QTRY_VERIFY(seen("profileGuide") && seen("settingsButton"));
        QCOMPARE(text("profileHint"), QStringLiteral("Prüfprofile legen Sie in den Projekteinstellungen an."));
        // Zum GEWÄHLTEN Projekt, nicht zum gespeicherten.
        place("project", "beta");
        QSignalSpy asked(rig.dlg, SIGNAL(settingsRequested(QString)));
        QVERIFY(asked.isValid());
        rig.click("settingsButton");
        QCOMPARE(asked.size(), 1);
        QCOMPARE(asked.first().first().toString(), QStringLiteral("beta"));

        // Eine Familie: Ihre Profile sind die ihrer Projekte. Ein einzelnes Ziel gibt es nicht, also kein Knopf.
        QVERIFY(rig.store.upsertFamily({QStringLiteral("fam"), QStringLiteral("Fam")}));
        b.familyId = "fam";
        QVERIFY(rig.store.upsertProject(gatehelp::old(b)));
        QTRY_COMPARE(text("familyHint"), QStringLiteral("Meta-Coordinator: Wählen Sie dafür oben unter „Gehört zu“ eine Familie."));
        place("family", "fam");
        QTRY_VERIFY(seen("profileGuide") && !seen("settingsButton"));
        QVERIFY(!seen("familyHint"));
        QVERIFY(text("profileHint").startsWith(QStringLiteral("Zur Wahl stehen die Prüfprofile aller Projekte dieser Familie.")));
        QCOMPARE(rig.dlg->property("profiles").toStringList(), QStringList({QString(), QStringLiteral("leistung")}));

        // Ohne Projekt und an einem Platz, den es nicht mehr gibt, führt kein Weg weiter.
        place("none", "");
        QTRY_VERIFY(!seen("familyHint") && !seen("profileGuide"));
        place("project", "fort");
        rig.dlg->setProperty("role", QStringLiteral("reviewer"));
        QTRY_VERIFY(seen("orphanNote"));
        QVERIFY(!seen("familyHint") && !seen("profileGuide"));
    }

    // Zurück aus den Projekteinstellungen (`resume`): derselbe Stand, aber mit dem, was unterwegs geschah.
    void dialogResumesWhereItWasLeft()
    {
        setDark(false);
        DialogRig rig(4);
        qtmux::hierarchy::Project b;
        b.id = "beta";
        b.name = "Beta";
        b.reviewProfiles = {"leistung"};
        QVERIFY(rig.store.upsertProject(gatehelp::old(b)));
        QVERIFY2(openDialog(rig, uid(2) + "|project|beta|reviewer"), qPrintable(m_why));
        rig.dlg->setProperty("reviewProfile", QStringLiteral("leistung"));
        const auto away = [&] {
            QMetaObject::invokeMethod(rig.dlg, "close");
            return QTest::qWaitFor([&] { return !rig.dlg->property("visible").toBool(); });
        };
        const auto back = [&] {
            QMetaObject::invokeMethod(rig.dlg, "resume");
            return QTest::qWaitFor([&] { return rig.dlg->property("opened").toBool(); });
        };
        QVERIFY(away() && back());
        for (const auto &[name, want] : {std::pair{"nodeId", "beta"}, {"role", "reviewer"}, {"reviewProfile", "leistung"}, {"profileNote", ""}})
            QCOMPARE(rig.dlg->property(name).toString(), QString::fromLatin1(want));
        QCOMPARE(rig.dlg->property("changedOutside").toBool(), false);

        // Das gewählte Profil fällt unterwegs weg: die vorhandene Meldung.
        QVERIFY(away());
        b.reviewProfiles = {"ablauf"};
        QVERIFY(rig.store.upsertProject(gatehelp::old(b)));
        QVERIFY(back());
        QCOMPARE(rig.dlg->property("reviewProfile").toString(), QString());
        QCOMPARE(rig.item("profileNote")->property("text").toString(),
                 QStringLiteral("Das Prüfprofil „leistung“ gibt es hier nicht. Es ist auf „ohne Prüfprofil“ zurückgesetzt."));
        QTRY_VERIFY(rig.item("profileNote")->isVisible());
        QCOMPARE(rig.dlg->property("profiles").toStringList(), QStringList({QString(), QStringLiteral("ablauf")}));

        // Jemand anderes ändert unterwegs die Rolle: gesperrt mit Satz, nicht still überschrieben.
        QVERIFY(away());
        QVERIFY(rig.store.setMembership({uid(2), {qtmux::hierarchy::NodeKind::Project, "alpha"}, qtmux::hierarchy::Role::Tester, {}}));
        QVERIFY(back());
        QVERIFY(rig.dlg->property("changedOutside").toBool());
        QVERIFY(!rig.item("applyButton")->isEnabled());
    }

    // Eine Sitzung, die beim Öffnen schon nicht lief und unterwegs ganz verschwand, ist beendet und nicht
    // „inzwischen geändert“ (dort stand „Jetzt gilt: undefined.“).
    void dialogResumesWithoutItsSession()
    {
        setDark(false);
        DialogRig rig(4);
        const QString gone = QStringLiteral("laeuft-nicht");
        QVERIFY(rig.store.setMembership({gone, {qtmux::hierarchy::NodeKind::Project, "alpha"}, qtmux::hierarchy::Role::Worker, {}}));
        QVERIFY2(openDialog(rig, gone + "|project|alpha|tester"), qPrintable(m_why));
        QVERIFY(!rig.dlg->property("sessionEnded").toBool());   // sie läuft nicht, ist aber noch da
        QMetaObject::invokeMethod(rig.dlg, "close");
        QTRY_VERIFY(!rig.dlg->property("visible").toBool());
        QVERIFY(rig.store.clearMembership(gone));
        QMetaObject::invokeMethod(rig.dlg, "resume");
        QTRY_VERIFY(rig.dlg->property("opened").toBool());
        QVERIFY(rig.dlg->property("sessionEnded").toBool() && !rig.dlg->property("changedOutside").toBool());
        QTRY_VERIFY(rig.item("endedLabel")->isVisible());
        QVERIFY(!rig.item("outsideLabel")->isVisible() && !rig.item("applyButton")->isEnabled());
    }

    // Kleinstes Hauptfenster (720 × 620): Mit beiden Wegweisern bleiben die Knöpfe ganz im Bild, kein Text
    // läuft hinaus, und der Weg ist mit der Tastatur in Sicht zu holen. Auch mit den breiten Kästen eines
    // Rechners ohne Schriften, in beiden Sprachen.
    void dialogGuidesFitTheSmallestWindow_data()
    {
        QTest::addColumn<bool>("english");
        QTest::addColumn<int>("spacing");
        QTest::addColumn<bool>("family");
        QTest::addColumn<QSize>("size");
        for (const bool en : {false, true})
            for (const int s : {0, 11, 18})
                for (const bool f : {false, true})
                    for (const QSize &z : {QSize(720, 620), QSize(320, 560)})
                        QTest::addRow("%s-%d-%s-%d", en ? "en" : "de", s, f ? "familie" : "projekt", z.width()) << en << s << f << z;
    }
    void dialogGuidesFitTheSmallestWindow()
    {
        QFETCH(bool, english);
        QFETCH(int, spacing);
        QFETCH(bool, family);
        QFETCH(QSize, size);
        setDark(false);
        QTranslator en;
        if (english) QVERIFY(en.load(QStringLiteral(QTMUX_EN_QM)) && QCoreApplication::installTranslator(&en));
        const QFont before = QGuiApplication::font();
        const auto restore = qScopeGuard([&] { QGuiApplication::setFont(before); if (english) QCoreApplication::removeTranslator(&en); });
        QFont wide = before;
        wide.setLetterSpacing(QFont::AbsoluteSpacing, spacing);
        QGuiApplication::setFont(wide);
        DialogRig rig;
        QVERIFY(rig.store.upsertFamily({QStringLiteral("fam"), QStringLiteral("Fam")}));
        if (!family) QVERIFY(rig.store.removeFamily(QStringLiteral("fam")));   // der längere Satz
        QVERIFY2(openDialog(rig, uid(3) + (family ? "|family|fam|reviewer" : "|project|alpha|reviewer")), qPrintable(m_why));
        rig.win->resize(size);
        QTRY_COMPARE(rig.win->size(), size);
        QVERIFY(sceneStill(rig.win));
        shoot(rig.win, QStringLiteral("wegweiser-") + QString::fromLatin1(QTest::currentDataTag()));
        QStringList texts{QStringLiteral("profileHint")}, inside{QStringLiteral("profileHint")};
        if (!family) { texts << QStringLiteral("familyHint"); inside << QStringLiteral("familyHint") << QStringLiteral("settingsButton"); }
        if (english) QVERIFY2(rig.item("profileHint")->property("text").toString().contains(QStringLiteral("review profiles"), Qt::CaseInsensitive),
                              qPrintable(rig.item("profileHint")->property("text").toString()));
        for (const char *n : {"applyButton", "cancelButton"}) {
            QQuickItem *b = rig.item(n);
            const QRectF r = b->mapRectToScene(QRectF(0, 0, b->width(), b->height()));
            QVERIFY2(b->isVisible() && r.top() >= 0 && r.bottom() <= size.height() - 8 && r.left() >= 8 && r.right() <= size.width() - 8,
                     qPrintable(QStringLiteral("%1: %2 bis %3").arg(QString::fromLatin1(n)).arg(r.top()).arg(r.bottom())));
        }
        QQuickItem *body = rig.item("body");
        for (const QString &n : inside) {
            QQuickItem *it = rig.item(n);
            QVERIFY2(it && it->isVisible(), qPrintable(n));
            const QRectF r = it->mapRectToItem(body, QRectF(0, 0, it->width(), it->height()));
            QVERIFY2(r.left() >= -0.5 && r.right() <= body->width() + 0.5, qPrintable(QStringLiteral("%1: %2 bis %3 von %4").arg(n).arg(r.left()).arg(r.right()).arg(body->width())));
        }
        for (const QString &n : texts) {
            QQuickItem *it = rig.item(n);
            QVERIFY2(!it->property("truncated").toBool() && it->property("contentHeight").toReal() <= it->height() + 0.5, qPrintable(n));
        }
        if (family) return;
        QQuickItem *b = rig.item("settingsButton");
        auto *label = b->property("contentItem").value<QQuickItem *>();
        QVERIFY2(label->implicitHeight() <= b->height() + 0.5, "Der Knopftext läuft über");
        b->forceActiveFocus(Qt::TabFocusReason);
        const auto seen = [&] {
            const qreal y = b->mapToItem(body, QPointF(0, 0)).y();
            return y >= -0.5 && y + b->height() <= body->height() + 0.5;
        };
        if (rig.win->isActive()) QTRY_VERIFY(seen());
        else qInfo("Das Fenster ist nicht aktiv; dass der Fokus hinrollt, ist hier nicht geprüft.");
    }

    // Nachbesserung P5: Endet die Sitzung, während der Dialog offen ist, sperrt er sich mit
    // einem Satz; Übernehmen und Enter ändern nichts.
    void dialogLocksWhenTheSessionEnds()
    {
        setDark(false);
        DialogRig rig;
        QVERIFY2(openDialog(rig, uid(3) + "|project|alpha|worker"), qPrintable(m_why));
        QVERIFY(rig.dlg->property("canApply").toBool());
        QVERIFY(!rig.item("endedLabel")->isVisible());
        rig.sessions.closeSession(2);   // Sitzung 3
        QTRY_VERIFY(rig.item("endedLabel")->isVisible());
        QCOMPARE(rig.item("endedLabel")->property("textFormat").toInt(), 0);
        QCOMPARE(rig.dlg->property("canApply").toBool(), false);
        QCOMPARE(rig.item("applyButton")->isEnabled(), false);
        const QByteArray before = rig.store.hierarchy().toJson();
        rig.press(Qt::Key_Return);
        QVERIFY(rig.dlg->property("visible").toBool());
        QCOMPARE(rig.store.hierarchy().toJson(), before);
        QVERIFY(!rig.store.hierarchy().membershipOf(uid(3)));
        QTest::keyClick(rig.win, Qt::Key_Escape);
        QTRY_VERIFY(!rig.dlg->property("visible").toBool());
    }

    // Sitzungstitel kommen vom laufenden Programm (OSC): Markup darin bleibt Text.
    void dialogShowsForeignTitleAsText()
    {
        setDark(false);
        DialogRig rig;
        static_cast<qtmux::Session *>(rig.sessions.sessionAt(0))->setTitle("<b>fett</b><img src=\"file:///nicht-da.png\">");
        QVERIFY2(openDialog(rig, uid(3) + "|project|alpha|worker"), qPrintable(m_why));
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
        QVERIFY2(openDialog(rig, uid(2) + "|none||"), qPrintable(m_why));
        QCOMPARE(rig.dlg->property("role").toString(), QStringLiteral("none"));
        rig.press(Qt::Key_Return);
        QTRY_VERIFY(!rig.dlg->property("visible").toBool());
        QVERIFY(!rig.store.hierarchy().membershipOf(uid(2)));
    }

    // Nachbesserung P10: Verwaiste Zugehörigkeit (das Projekt ist weg). Die Liste zeigt sie
    // ehrlich, ein Satz sagt es, und „Kein Projekt“ geht sofort. Vorher zeigte die Liste „Kein
    // Projekt“, während der Dialog den verschwundenen Knoten hielt und alles sperrte.
    void dialogShowsAnOrphanedMembership()
    {
        setDark(false);
        DialogRig rig;
        QString why;
        QVERIFY2(rig.store.setMembership({uid(3), {qtmux::hierarchy::NodeKind::Project, "weg"},
                                          qtmux::hierarchy::Role::Worker, {}}, &why), qPrintable(why));
        QVERIFY2(openDialog(rig, uid(3) + "|||"), qPrintable(m_why));
        QCOMPARE(rig.dlg->property("orphaned").toBool(), true);
        QQuickItem *box = rig.item("nodeBox");
        QVERIFY(box);
        QVERIFY2(box->property("currentText").toString().contains(QStringLiteral("gibt es nicht mehr")),
                 qPrintable(box->property("currentText").toString()));
        QVERIFY(rig.item("orphanNote")->isVisible());
        QVERIFY(!rig.item("applyButton")->isEnabled());
        // „Kein Projekt“ wählen: übernehmbar, danach ist die Zugehörigkeit fort.
        QVERIFY(QMetaObject::invokeMethod(box, "activated", Q_ARG(int, 0)));
        QTRY_COMPARE(rig.dlg->property("nodeKind").toString(), QStringLiteral("none"));
        QTRY_VERIFY(rig.item("applyButton")->isEnabled());
        rig.click("applyButton");
        QTRY_VERIFY(!rig.dlg->property("visible").toBool());
        QVERIFY(!rig.store.hierarchy().membershipOf(uid(3)));
    }

    // Nachbesserung P10, Regel der Familie: Enter löst den Knopf mit Fokusring aus. Vorher gab
    // Enter immer „Übernehmen“ (hier: aus dem Projekt nehmen), auch mit Fokus auf „Abbrechen“.
    void dialogEnterFollowsTheFocusRing()
    {
        setDark(false);
        DialogRig rig;
        QVERIFY2(openDialog(rig, uid(2) + "|none||"), qPrintable(m_why));
        QQuickItem *cancel = rig.item("cancelButton");
        QVERIFY(cancel);
        cancel->forceActiveFocus(Qt::TabFocusReason);
        QTRY_VERIFY(cancel->property("visualFocus").toBool());
        rig.press(Qt::Key_Return);
        QTRY_VERIFY(!rig.dlg->property("visible").toBool());
        QCOMPARE(rig.roleOf(2), qtmux::hierarchy::Role::Worker);   // nichts übernommen
        // Gegenprobe: ohne Fokusring am Knopf übernimmt Enter.
        QVERIFY2(openDialog(rig, uid(2) + "|none||"), qPrintable(m_why));
        rig.press(Qt::Key_Return);
        QTRY_VERIFY(!rig.dlg->property("visible").toBool());
        QVERIFY(!rig.store.hierarchy().membershipOf(uid(2)));
    }

    // Nachbesserung P9: Namen in „Gehört zu“ sind reiner Text (die gemeinsame Auswahlbox deutete
    // „<b>…</b>“ als Rich Text).
    void dialogNodeNamesArePlainText()
    {
        setDark(false);
        DialogRig rig;
        qtmux::hierarchy::Project p;
        p.id = "fett";
        p.name = "<b>Fett</b>";
        QVERIFY(rig.store.upsertProject(gatehelp::old(p)));
        QVERIFY2(openDialog(rig, uid(3) + "|||"), qPrintable(m_why));
        QQuickItem *box = rig.item("nodeBox");
        QObject *popup = box->property("popup").value<QObject *>();
        QVERIFY(popup);
        popup->setProperty("visible", true);
        QTRY_VERIFY(popup->property("opened").toBool());
        auto *content = popup->property("contentItem").value<QQuickItem *>();
        QVERIFY(content);
        // Das neue Projekt steht am Ende; die Liste legt nur sichtbare Einträge an.
        QVERIFY(QMetaObject::invokeMethod(content, "positionViewAtEnd"));
        QQuickItem *hit = nullptr;
        const auto find = [&] {
            QList<QQuickItem *> stack{content};
            while (!stack.isEmpty() && !hit) {
                QQuickItem *it = stack.takeLast();
                if (it->property("text").toString() == QLatin1String("<b>Fett</b>")
                    && it->property("textFormat").isValid())
                    hit = it;
                stack << it->childItems();
            }
            return hit != nullptr;
        };
        QVERIFY2(QTest::qWaitFor(find, 3000), "Eintrag „<b>Fett</b>“ in der offenen Liste");
        QCOMPARE(hit->property("textFormat").toInt(), int(Qt::PlainText));
        popup->setProperty("visible", false);
    }

    // „Gehört zu“ endet mit „Projekt aus … anlegen …“, wenn das Verzeichnis der Sitzung ein Projekt
    // werden kann. Die Zeile ist keine Wahl: Aus der offenen Liste führt sie weiter, die Pfeiltaste am
    // geschlossenen Feld öffnet nichts, und das Feld zeigt danach wieder, was gilt.
    // Verschwindet das letzte Projekt bei offenem Dialog, trägt „Neu laden“ den Fokusring: Enter lädt dann neu und
    // legt kein Projekt an.
    void enterReloadsWhenTheLastProjectIsGone()
    {
        setDark(false);
        DialogRig rig;
        QVERIFY2(openDialog(rig, uid(2) + "|||"), qPrintable(m_why));
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "close"));
        QTRY_VERIFY(!rig.dlg->property("visible").toBool());
        QQmlExpression give(rig.engine.contextForObject(rig.dlg), rig.dlg,
                            QStringLiteral("projectOffer = function(u) { return {name: 'geraet', dir: '/w/geraet'} }"));
        give.evaluate();
        QVERIFY2(!give.hasError(), qPrintable(give.error().toString()));
        QVERIFY2(openDialogAgain(rig, uid(2)), qPrintable(m_why));
        QSignalSpy asked(rig.dlg, SIGNAL(projectRequested(QString,QString)));
        // Erst „Kein Projekt“ gewählt: Sonst stünde das fehlende Projekt noch als Eintrag in der Liste.
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "placeAt", Q_ARG(QVariant, QStringLiteral("none")), Q_ARG(QVariant, QString())));
        QVERIFY(rig.store.removeProject(QStringLiteral("alpha")));
        QTRY_VERIFY(rig.dlg->property("bare").toBool() && rig.item("reloadButton")->isVisible());
        QVERIFY(dialogsSettled(rig.root.data()));
        rig.item("reloadButton")->forceActiveFocus(Qt::TabFocusReason);
        QVERIFY(rig.item("reloadButton")->property("visualFocus").toBool());
        rig.press(Qt::Key_Return);
        QCOMPARE(asked.count(), 0);
        QTRY_VERIFY(!rig.item("reloadButton")->isVisible());
        QVERIFY(rig.dlg->property("visible").toBool());
        rig.press(Qt::Key_Return);   // Positivkontrolle: ohne ihn gilt der Hauptknopf
        QCOMPARE(asked.count(), 1);
    }
    void nodeBoxOffersAProjectFromTheDirectory()
    {
        setDark(false);
        DialogRig rig;
        QVERIFY2(openDialog(rig, uid(3) + "|||"), qPrintable(m_why));
        QQuickItem *box = rig.item("nodeBox");
        const auto labels = [&] {
            QStringList out;
            for (const QVariant &v : box->property("model").toList()) out << v.toMap().value("label").toString();
            return out;
        };
        QCOMPARE(labels(), (QStringList{QStringLiteral("Kein Projekt"), QStringLiteral("Alpha")}));   // ohne Angebot
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "close"));
        QTRY_VERIFY(!rig.dlg->property("visible").toBool());

        QQmlExpression give(rig.engine.contextForObject(rig.dlg), rig.dlg,
                            QStringLiteral("projectOffer = function(u) { return {name: '<b>geraet</b>', dir: '/w/geraet'} }"));
        give.evaluate();
        QVERIFY2(!give.hasError(), qPrintable(give.error().toString()));
        QVERIFY2(openDialogAgain(rig, uid(3)), qPrintable(m_why));
        QCOMPARE(labels(), (QStringList{QStringLiteral("Kein Projekt"), QStringLiteral("Alpha"),
                                        QStringLiteral("Projekt aus „<b>geraet</b>“ anlegen …")}));
        QSignalSpy asked(rig.dlg, SIGNAL(projectRequested(QString,QString)));
        QVERIFY(asked.isValid());
        box->forceActiveFocus();
        rig.press(Qt::Key_Down);
        QCOMPARE(rig.dlg->property("nodeId").toString(), QStringLiteral("alpha"));
        rig.press(Qt::Key_Down);
        QCOMPARE(asked.count(), 0);
        QCOMPARE(rig.dlg->property("nodeId").toString(), QStringLiteral("alpha"));
        QCOMPARE(box->property("currentText").toString(), QStringLiteral("Alpha"));

        // Mit der Maus und mit Enter aus der offenen Liste.
        QObject *popup = box->property("popup").value<QObject *>();
        for (const bool mouse : {true, false}) {
            asked.clear();
            box->forceActiveFocus();
            rig.press(Qt::Key_Space);
            QTRY_VERIFY(popup->property("opened").toBool());
            auto *list = popup->property("contentItem").value<QQuickItem *>();
            if (mouse) {
                QQuickItem *entry = nullptr;
                QTRY_VERIFY(QMetaObject::invokeMethod(list, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, entry), Q_ARG(int, 2)) && entry);
                CLICK(rig.win, entry);
            } else {
                rig.press(Qt::Key_Down);
                QTRY_COMPARE(box->property("highlightedIndex").toInt(), 2);
                rig.press(Qt::Key_Return);
            }
            QTRY_COMPARE(asked.count(), 1);
            QCOMPARE(asked.first().at(0).toString(), uid(3));
            QCOMPARE(asked.first().at(1).toString(), QStringLiteral("/w/geraet"));
            QTRY_VERIFY(!popup->property("visible").toBool());
            QCOMPARE(box->property("currentText").toString(), QStringLiteral("Alpha"));
            QCOMPARE(rig.dlg->property("nodeId").toString(), QStringLiteral("alpha"));
        }
        QVERIFY(!rig.store.hierarchy().membershipOf(uid(3)));
    }

    // Wer in „Gehört zu“ von „Kein Projekt“ auf ein Projekt wechselt, bekommt genau dieses. Art und Kennung
    // wurden einzeln gesetzt; dazwischen baute der Dialog seine Liste für ein Projekt ohne Kennung um, las
    // die Kennung aus der neuen Liste und stand auf „Projekt „“ (gibt es nicht mehr)“.
    void choosingAProjectFromNoneKeepsIt()
    {
        setDark(false);
        DialogRig rig;
        QVERIFY2(openDialog(rig, uid(3) + "|||"), qPrintable(m_why));
        QQuickItem *box = rig.item("nodeBox");
        box->setProperty("currentIndex", 1);   // wie die Liste: erst der Eintrag, dann das Signal
        QVERIFY(QMetaObject::invokeMethod(box, "activated", Q_ARG(int, 1)));
        QCOMPARE(rig.dlg->property("nodeKind").toString(), QStringLiteral("project"));
        QCOMPARE(rig.dlg->property("nodeId").toString(), QStringLiteral("alpha"));
        QVERIFY(!rig.dlg->property("orphaned").toBool());
        QCOMPARE(box->property("currentText").toString(), QStringLiteral("Alpha"));
        QTRY_VERIFY(rig.item("applyButton")->isEnabled());
        rig.click("applyButton");
        QTRY_VERIFY(!rig.dlg->property("visible").toBool());
        QVERIFY(rig.store.hierarchy().membershipOf(uid(3)));
        QCOMPARE(rig.store.hierarchy().membershipOf(uid(3))->node.id, QStringLiteral("alpha"));
    }

    // --- Übersicht ------------------------------------------------------------------------

private:
    /// Übersicht und Dialog im selben Fenster, nachgebaut nach qml/Main.qml (nicht dieselbe
    /// Verdrahtung: die echte prüft tst_overviewmain am geladenen Hauptfenster).
    bool openOverview(DialogRig &rig, int w = 1280, int h = 820)
    {
        QString err;
        rig.engine.rootContext()->setContextProperty("theOverview", &rig.view);
        rig.engine.rootContext()->setContextProperty("theBoard", &rig.board);
        rig.root.reset(create(rig.engine,
            "import QtQuick\nimport QTmux\n"
            "Window { width: " + QByteArray::number(w) + "; height: " + QByteArray::number(h)
            + "; visible: true; color: Theme.bgMain\n"
            "  palette.window: Theme.bgMain; palette.windowText: Theme.textBright\n"
            "  palette.base: Theme.bgElevated; palette.alternateBase: Theme.bgSidebar\n"
            "  palette.text: Theme.textBright; palette.button: Theme.bgElevated\n"
            "  palette.buttonText: Theme.textBright; palette.highlight: Theme.accent\n"
            "  palette.highlightedText: Theme.accentText; palette.mid: Theme.border\n"
            "  palette.dark: Theme.border; palette.placeholderText: Theme.textDim\n"
            "  property alias dlg: d\n"
            "  property alias ov: o\n"
            "  property int opened: -1\n"
            "  property bool closed: false\n"
            "  OverviewView { id: o; anchors.fill: parent; overview: theOverview; board: theBoard\n"
            "    focus: true\n"
            "    onCloseRequested: closed = true\n"
            "    onSessionOpenRequested: (sid) => opened = sid\n"
            "    onDialogRequested: (u, k, n, r) => d.openFor(u, k, n, r)\n"
            "    dialogOpen: d.visible || f.visible || t.visible || tc.visible || pd.visible; familyEnabled: true\n"
            "    onReviewRequested: (k) => t.openFor(k)\n    onTaskCloseRequested: (n, i) => tc.openFor(n, i)\n"
            "    onProjectMenuRequested: (id) => projectMenus = projectMenus.concat([id])\n"
            "    onFamilyCreateRequested: f.openCreate()\n"
            "    onFamilyRenameRequested: (id) => f.openRename(id)\n"
            "    onFamilyAssignRequested: (id) => f.openAssign(id)\n    familySetup: fs\n"
            "    onProjectMoveRequested: (id, fam) => moves = moves.concat([id + '>' + fam])\n    onFamilyMenuRequested: (id) => familyMenus = familyMenus.concat([id])\n"
            "    onProjectFamilyRequested: (id, fam, name) => f.openMove(id, fam, name) }\n  property var moves: []\n  property var familyMenus: []\n"
            "  property var projectMenus: []\n  property alias deleting: pd\n"
            "  ProjectDeleteDialog { id: pd; board: theBoard; setup: ProjectSettingsSetup {}\n    familySetup: fs\n    onClosed: o.forceActiveFocus() }\n"
            "  property alias fam: f\n  property alias decision: t\n  property alias closing: tc\n"
            "  TaskCloseDialog { id: tc; board: theBoard; stageText: (x) => o.stageText(x)\n    onClosed: o.forceActiveFocus() }\n"
            "  TaskDecisionDialog { id: t; board: theBoard\n    onClosed: o.forceActiveFocus() }\n"
            "  FamilyDialog { id: f; setup: FamilySetup { id: fs }\n    onClosed: o.forceActiveFocus() }\n"
            "  RoleMembershipDialog { id: d; overview: theOverview\n"
            "    onClosed: o.forceActiveFocus() }\n"
            "}\n", &err));
        m_why.clear();
        if (!rig.root) { m_why = QStringLiteral("QML lädt nicht: ") + err; return false; }
        rig.win = qobject_cast<QQuickWindow *>(rig.root.data());
        rig.dlg = rig.root->property("dlg").value<QObject *>();
        if (!rig.win || !rig.dlg) { m_why = QStringLiteral("kein Fenster oder kein Dialog im Aufbau"); return false; }
        if (!QTest::qWaitForWindowExposed(rig.win)) {
            m_why = QStringLiteral("Fenster wurde nicht belichtet: ") + windowState(rig.win);
            return false;
        }
        rig.win->requestActivate();
        auto *ov = rig.root->property("ov").value<QQuickItem *>();
        ov->forceActiveFocus();
        if (!QTest::qWaitFor([&] { return ov->hasActiveFocus(); }, 3000)) {
            m_why = QStringLiteral("Übersicht bekam den Fokus nicht: ") + windowState(rig.win);
            return false;
        }
        return true;
    }
    QQuickItem *ov(DialogRig &rig) { return rig.root->property("ov").value<QQuickItem *>(); }
    static void typeText(QQuickWindow *win, const char *text)
    {
        for (const char *c = text; *c; ++c) QTest::keyClick(win, *c);
    }
    static QPoint centerOf(QQuickItem *it)
    {
        return it->mapToScene(QPointF(it->width() / 2, it->height() / 2)).toPoint();
    }
    /// Der volle Aufbau für Bilder und Ziehen: Familie mit Meta-Coordinator und einem Tester an
    /// der Familie, zwei Projekte darin, ein Projekt ohne Familie ohne Coordinator (wartet),
    /// Sitzung 3 ohne Zugehörigkeit.
    static void buildFull(DialogRig &rig)
    {
        using namespace qtmux::hierarchy;
        auto &st = rig.store;
        st.upsertFamily({"fam", "Werkstatt"});
        Project a;
        a.id = "alpha"; a.name = "Alpha"; a.shortName = "AL"; a.familyId = "fam";
        a.reviewProfiles = {"sicherheit"};
        a.gates = {{GateKind::Test, {}}, {GateKind::Review, "sicherheit"}};
        a.release = ReleaseRule::NextHigher;
        QVERIFY(st.upsertProject(gatehelp::old(a)));
        Project b;
        b.id = "beta"; b.name = "Beta"; b.shortName = "BE"; b.familyId = "fam";
        b.gates = {{GateKind::Test, {}}};
        QVERIFY(st.upsertProject(gatehelp::old(b)));
        Project g;
        g.id = "gamma"; g.name = "Gamma"; g.maxSessions = 3;
        QVERIFY(st.upsertProject(gatehelp::old(g)));
        auto set = [&](int n, NodeKind k, const QString &id, Role r, const QString &prof = {}) {
            QVERIFY(st.setMembership({uid(n), {k, id}, r, prof}));
        };
        set(1, NodeKind::Project, "alpha", Role::Coordinator);
        set(2, NodeKind::Project, "alpha", Role::Worker);
        set(4, NodeKind::Family, "fam", Role::MetaCoordinator);
        set(5, NodeKind::Project, "alpha", Role::Reviewer, "sicherheit");
        set(6, NodeKind::Project, "alpha", Role::Worker);
        set(7, NodeKind::Project, "beta", Role::Coordinator);
        set(8, NodeKind::Family, "fam", Role::Tester);
        set(9, NodeKind::Project, "gamma", Role::Worker);
    }

private slots:
    // QTMUX-213: Die erste Familie sagt vorher, dass damit „durchsetzen“ gilt; nur beim Anlegen, nur ohne
    // Aufbau und nur, wenn der Mensch die Stufe nie gewählt hat.
    void firstFamilySaysThatRightsAreEnforced_data()
    {
        QTest::addColumn<bool>("setup");
        QTest::addColumn<bool>("chosen");
        QTest::addColumn<bool>("shown");
        QTest::newRow("erster Aufbau") << false << false << true;
        QTest::newRow("Stufe gewählt") << false << true << false;
        QTest::newRow("Aufbau vorhanden") << true << false << false;
    }
    void firstFamilySaysThatRightsAreEnforced()
    {
        QFETCH(bool, setup);
        QFETCH(bool, chosen);
        QFETCH(bool, shown);
        const auto key = QLatin1String(qtmux::roleaudit::kSettingKey);
        const auto clean = qScopeGuard([key] { QSettings().remove(key); });
        QSettings().remove(key);
        if (chosen) QSettings().setValue(key, QStringLiteral("log"));
        for (const bool dark : {false, true}) {
            setDark(dark);
            DialogRig rig(9, false);
            if (setup) buildFull(rig);
            rig.store.setSwitchableForTest(true);
            qtmux::HierarchyStore::setInstance(&rig.store);
            const auto reset = qScopeGuard([] { qtmux::HierarchyStore::setInstance(nullptr); });
            QVERIFY2(openOverview(rig), qPrintable(m_why));
            rig.dlg = rig.root->property("fam").value<QObject *>();
            QVERIFY(QMetaObject::invokeMethod(rig.dlg, "openCreate"));
            QTRY_VERIFY(rig.dlg->property("opened").toBool());
            QCOMPARE(rig.item("firstSetupNote")->isVisible(), shown);
            QTest::qWait(300);
            if (shown) shoot(rig.win, QStringLiteral("erste-familie-%1").arg(dark ? "dunkel" : "hell"));
            if (!setup) continue;
            QVERIFY(QMetaObject::invokeMethod(rig.dlg, "openRename", Q_ARG(QVariant, QStringLiteral("fam"))));
            QVERIFY(!rig.item("firstSetupNote")->isVisible());
        }
    }

    // Familien-Ebene bedienen: anlegen (Knopf, Name, Enter), umbenennen, Projekt zuordnen. Vor dem
    // Zuordnen steht da, was es heißt, und bis zur Bestätigung ändert sich nichts.
    void familyCreateRenameAndMove()
    {
        setDark(false);
        DialogRig rig(9, false);
        buildFull(rig);
        qtmux::HierarchyStore::setInstance(&rig.store);
        const auto reset = qScopeGuard([] { qtmux::HierarchyStore::setInstance(nullptr); });
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        rig.dlg = rig.root->property("fam").value<QObject *>();
        const auto opened = [&] { return rig.dlg->property("opened").toBool(); };
        const auto shut = [&] { return !rig.dlg->property("visible").toBool(); };
        const auto nameOf = [&](const QString &id) { return rig.store.hierarchy().family(id)->name; };

        // Anlegen. Ein vergebener Name lässt den Dialog offen und nennt den Grund.
        rig.click("createFamily");
        QTRY_VERIFY(opened());
        QVERIFY(!rig.item("familyApply")->isEnabled());
        typeText(rig.win, "werkstatt");
        QTRY_VERIFY(rig.item("familyApply")->isEnabled());
        // Tab in Lesereihenfolge: Feld, Projekte, „Abbrechen“, Hauptknopf.
        QStringList order;
        for (int i = 0; i < 5; ++i) {
            QTest::keyClick(rig.win, Qt::Key_Tab);
            order << rig.win->activeFocusItem()->objectName();
        }
        QCOMPARE(order, (QStringList{QStringLiteral("familyProject-alpha"), QStringLiteral("familyProject-beta"), QStringLiteral("familyProject-gamma"),
                                     QStringLiteral("familyCancel"), QStringLiteral("familyApply")}));
        for (int i = 0; i < 5; ++i) QTest::keyClick(rig.win, Qt::Key_Backtab);
        QCOMPARE(rig.win->activeFocusItem()->objectName(), QStringLiteral("familyName"));
        rig.press(Qt::Key_Return);
        QTRY_VERIFY(rig.item("familyError")->isVisible());
        QVERIFY(opened());
        QCOMPARE(rig.store.hierarchy().families().size(), 1);
        typeText(rig.win, "2");
        QTRY_VERIFY(!rig.item("familyError")->isVisible());
        rig.press(Qt::Key_Return);
        QTRY_VERIFY(shut());
        QCOMPARE(rig.store.hierarchy().families().size(), 2);
        const QString second = rig.store.hierarchy().families().last().id;
        QCOMPARE(nameOf(second), QStringLiteral("werkstatt2"));
        QTRY_VERIFY(rig.item("family-" + second));   // steht sofort in der Übersicht

        // Umbenennen: Der alte Name ist markiert, Tippen ersetzt ihn; Esc verwirft.
        rig.click("renameFamily-fam");
        QTRY_VERIFY(opened());
        QCOMPARE(rig.item("familyName")->property("text").toString(), QStringLiteral("Werkstatt"));
        typeText(rig.win, "X");
        QTest::keyClick(rig.win, Qt::Key_Escape);
        QTRY_VERIFY(shut());
        QCOMPARE(nameOf("fam"), QStringLiteral("Werkstatt"));
        rig.click("renameFamily-fam");
        QTRY_VERIFY(opened());
        typeText(rig.win, "<b>Halle</b>");
        rig.click("familyApply");
        QTRY_VERIFY(shut());
        QCOMPARE(nameOf("fam"), QStringLiteral("<b>Halle</b>"));

        // Zuordnen, mit den Pfeiltasten in der Liste.
        rig.click("projectFamily-gamma");
        QTRY_VERIFY(opened());
        QVERIFY(!rig.item("familyApply")->isEnabled());   // am bisherigen Platz gibt es nichts zu tun
        QVERIFY(!rig.item("familyPlan")->isVisible());
        QTest::keyClick(rig.win, Qt::Key_Down);
        QTRY_VERIFY(rig.item("familyPlan")->isVisible());
        const QString text = rig.item("familyPlan")->property("text").toString();
        QVERIFY2(text.contains(QStringLiteral("Gamma")) && text.contains(QStringLiteral("<b>Halle</b>")), qPrintable(text));
        QCOMPARE(rig.item("familyPlan")->property("textFormat").toInt(), int(Qt::PlainText));
        QCOMPARE(rig.store.hierarchy().project("gamma")->familyId, QString());   // noch nichts geschehen
        QVERIFY(sceneStill(rig.win));
        shoot(rig.win, QStringLiteral("familie-zuordnen"));

        // Inzwischen ändert jemand den Aufbau: Die alte Bestätigung gilt nicht, der Dialog bleibt
        // offen und sagt es; mit dem neuen Text geht es.
        QVERIFY(rig.store.setMembership({uid(3), {qtmux::hierarchy::NodeKind::Project, "gamma"}, qtmux::hierarchy::Role::Worker, {}}));
        rig.click("familyApply");
        QTRY_VERIFY(rig.item("familyError")->isVisible());
        QVERIFY(opened());
        QCOMPARE(rig.store.hierarchy().project("gamma")->familyId, QString());
        rig.click("familyApply");
        QTRY_VERIFY(shut());
        QCOMPARE(rig.store.hierarchy().project("gamma")->familyId, QStringLiteral("fam"));

        // Und wieder heraus.
        rig.click("projectFamily-gamma");
        QTRY_VERIFY(opened());
        QTest::keyClick(rig.win, Qt::Key_Up);
        QTRY_VERIFY(rig.item("familyApply")->isEnabled());
        rig.click("familyApply");
        QTRY_VERIFY(shut());
        QCOMPARE(rig.store.hierarchy().project("gamma")->familyId, QString());
    }

    // N13: Verliert ein Prüfschritt durch den Wechsel oder das Auflösen der Familie seinen letzten Prüfer, braucht es das
    // Häkchen; es gilt nur für den Plan, der dasteht.
    void familyChangesThatTakeTheLastCheckerNeedATick()
    {
        using namespace qtmux::hierarchy;
        setDark(false);
        DialogRig rig(9, false);
        buildFull(rig);
        qtmux::HierarchyStore::setInstance(&rig.store);
        qtmux::TaskBookStore book(rig.dir.filePath(qtmux::TaskBookStore::fileName()));
        book.setSaveDelayMs(0);
        book.load();
        qtmux::TaskBookStore::setInstance(&book);
        const auto reset = qScopeGuard([] { qtmux::HierarchyStore::setInstance(nullptr); qtmux::TaskBookStore::setInstance(nullptr); });
        const auto &h = rig.store.hierarchy();
        QStringList testers;
        for (const Membership &m : h.memberships()) if (m.role == Role::Tester) testers << m.sessionUid;
        for (const QString &t : testers) rig.store.clearMembership(t);
        for (const char *id : {"alpha", "beta", "gamma"}) {
            Project p = *h.project(QString::fromLatin1(id));
            p.gates = p.id == QLatin1String("alpha") ? QList<Gate>{Gate{GateKind::Test, {}, "g1", "Gerät", {}}} : QList<Gate>{};
            QVERIFY(rig.store.upsertProject(p));
        }
        QVERIFY(rig.store.setMembership({uid(9), {NodeKind::Family, "fam"}, Role::Tester, {}}));
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        const auto check = [&](const char *tick, const char *apply) {
            QQuickItem *t = rig.item(tick), *a = rig.item(apply);
            return t && t->isVisible() && !t->property("checked").toBool() && dialogsSettled(rig.dlg) && !a->isEnabled();
        };
        rig.dlg = rig.root->property("fam").value<QObject *>();
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "openMoveTo", Q_ARG(QVariant, "alpha"), Q_ARG(QVariant, "fam"), Q_ARG(QVariant, "Alpha"), Q_ARG(QVariant, "")));
        QTRY_VERIFY(rig.dlg->property("opened").toBool());
        QVERIFY(check("familyBlockedCheck", "familyApply"));
        QVERIFY(textOf(rig, "familyBlocked").contains(QStringLiteral("„Gerät“ in „Alpha“")));
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "apply"));       // auch nicht über Enter
        QCOMPARE(h.project("alpha")->familyId, QStringLiteral("fam"));
        rig.tick("familyBlockedCheck"); if (QTest::currentTestFailed()) return;
        QTRY_VERIFY(rig.item("familyApply")->isEnabled());
        shoot(rig.win, QStringLiteral("familie-letzter-pruefer"));
        QCOMPARE(buttonWithoutArea(rig.dlg->property("contentItem").value<QQuickItem *>()), QString());
        // Inzwischen änderte sich der Aufbau: abgelehnt, und das Häkchen beginnt neu.
        Project g = *h.project("gamma");
        g.maxSessions = 3;
        QVERIFY(rig.store.upsertProject(g));
        rig.click("familyApply");
        QVERIFY(check("familyBlockedCheck", "familyApply"));
        QCOMPARE(h.project("alpha")->familyId, QStringLiteral("fam"));
        rig.click("familyCancel");
        QTRY_VERIFY(!rig.dlg->property("visible").toBool());

        // Häkchen am Projekt weg, in „Familie bearbeiten“.
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "openAssign", Q_ARG(QVariant, "fam")));
        QTRY_VERIFY(rig.dlg->property("opened").toBool());
        QVERIFY(!rig.item("familyBlockedCheck")->isVisible());
        rig.click("familyProject-alpha");
        QTRY_VERIFY(check("familyBlockedCheck", "familyApply"));
        rig.click("familyCancel");
        QTRY_VERIFY(!rig.dlg->property("visible").toBool());

        rig.dlg = rig.root->property("deleting").value<QObject *>();
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "openForFamily", Q_ARG(QVariant, "fam"), Q_ARG(QVariant, QVariantMap())));
        QTRY_VERIFY(rig.dlg->property("opened").toBool());
        QVERIFY(check("dissolveBlockedCheck", "projectDeleteConfirm"));
        shoot(rig.win, QStringLiteral("familie-aufloesen-letzter-pruefer"));
        QCOMPARE(buttonWithoutArea(rig.dlg->property("contentItem").value<QQuickItem *>()), QString());
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "remove"));
        QVERIFY(h.family("fam"));
        rig.tick("dissolveBlockedCheck"); if (QTest::currentTestFailed()) return;
        QTRY_VERIFY(rig.item("projectDeleteConfirm")->isEnabled());
        rig.click("projectDeleteConfirm");
        QTRY_VERIFY(!h.family("fam"));
    }

    // Projekte im Familien-Dialog ankreuzen (QTMUX-168): Vorwahl aus dem Kontextmenü, die bisherige
    // Familie steht am Namen, alles in einem Schritt; geht etwas nicht, geschieht nichts davon.
    void familyDialogPicksProjects()
    {
        setDark(false);
        DialogRig rig(9, false);
        buildFull(rig);
        qtmux::HierarchyStore::setInstance(&rig.store);
        const auto reset = qScopeGuard([] { qtmux::HierarchyStore::setInstance(nullptr); });
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        rig.dlg = rig.root->property("fam").value<QObject *>();
        const auto opened = [&] { return rig.dlg->property("opened").toBool(); };
        const auto shut = [&] { return !rig.dlg->property("visible").toBool(); };
        const auto h = [&]() -> const qtmux::hierarchy::Hierarchy & { return rig.store.hierarchy(); };
        const auto ticked = [&](const char *id) { return rig.item(QStringLiteral("familyProject-") + QLatin1String(id))->property("checked").toBool(); };

        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "openCreateWith", Q_ARG(QVariant, QVariantList{QStringLiteral("gamma")})));
        QTRY_VERIFY(opened());
        QVERIFY(ticked("gamma") && !ticked("alpha") && !ticked("beta"));
        QVERIFY(!rig.item("familyPlan")->isVisible());   // ein freies Projekt verlässt nichts
        QCOMPARE(rig.item("familyProject-alpha")->property("text").toString(), QStringLiteral("Alpha (in der Familie „Werkstatt“)"));
        typeText(rig.win, "Neu");
        rig.click("familyProject-alpha");
        QTRY_VERIFY(rig.item("familyPlan")->isVisible());
        QVERIFY(textOf(rig, "familyPlan").contains(QStringLiteral("Alpha aus „Werkstatt“")));
        QCOMPARE(h().families().size(), 1);
        shoot(rig.win, QStringLiteral("familie-ankreuzen"));
        rig.click("familyCancel");
        QTRY_VERIFY(shut());
        QCOMPARE(h().families().size(), 1);

        // Der Fokus bleibt beim Ankreuzen auf dem Häkchen, auch mit der Leertaste.
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "openCreateWith", Q_ARG(QVariant, QVariantList{QStringLiteral("gamma")})));
        QTRY_VERIFY(opened());
        typeText(rig.win, "Neu");
        QTest::keyClick(rig.win, Qt::Key_Tab);
        QCOMPARE(rig.win->activeFocusItem(), rig.item("familyProject-alpha"));
        QTest::keyClick(rig.win, Qt::Key_Space);
        QTRY_VERIFY(rig.item("familyPlan")->isVisible());
        QCOMPARE(rig.win->activeFocusItem(), rig.item("familyProject-alpha"));
        rig.tick("familyBlockedCheck"); if (QTest::currentTestFailed()) return;     // Alpha verliert den Tester der Familie
        QVERIFY(dialogsSettled(rig.root.data()));
        rig.click("familyApply");
        QTRY_VERIFY(shut());
        QCOMPARE(h().families().size(), 2);
        const QString neu = h().families().last().id;
        QCOMPARE(h().project("alpha")->familyId, neu);
        QCOMPARE(h().project("gamma")->familyId, neu);
        QCOMPARE(h().project("beta")->familyId, QStringLiteral("fam"));

        // „Projekte zuordnen …“ am Rahmen: Die Tastatur steht am ersten Häkchen. Inzwischen verschwindet ein
        // angekreuztes Projekt: Es wird genannt, nichts ist geschehen, die übrigen Häkchen bleiben.
        rig.click("assignProjects-fam");
        QTRY_VERIFY(opened());
        QCOMPARE(rig.win->activeFocusItem(), rig.item("familyProject-alpha"));
        QVERIFY(ticked("beta") && !ticked("gamma"));
        QCOMPARE(rig.item("familyProject-beta")->property("text").toString(), QStringLiteral("Beta"));
        rig.click("familyProject-beta");
        rig.click("familyProject-gamma");
        QVERIFY(rig.store.removeProject("gamma"));
        QVERIFY(dialogsSettled(rig.root.data()));
        rig.tick("familyBlockedCheck"); if (QTest::currentTestFailed()) return;     // Beta verliert den Tester der Familie
        rig.click("familyApply");
        QTRY_VERIFY(rig.item("familyError")->isVisible());
        QVERIFY2(textOf(rig, "familyError").contains(QStringLiteral("„Gamma“")), qPrintable(textOf(rig, "familyError")));
        QVERIFY(opened());
        QCOMPARE(h().project("beta")->familyId, QStringLiteral("fam"));
        QTRY_VERIFY(!rig.item("familyProject-gamma"));
        QVERIFY(!ticked("beta"));
        QVERIFY(dialogsSettled(rig.root.data()));
        rig.tick("familyBlockedCheck"); if (QTest::currentTestFailed()) return;     // neuer Plan, neues Häkchen
        rig.click("familyApply");
        QTRY_VERIFY(shut());
        QCOMPARE(h().project("beta")->familyId, QString());
        QVERIFY(h().family("fam"));

        // Ohne ein einziges Projekt sagt der Dialog es und legt die Familie trotzdem an.
        QVERIFY(rig.store.removeProject("alpha") && rig.store.removeProject("beta"));
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "openCreate"));
        QTRY_VERIFY(opened());
        QVERIFY(textOf(rig, "familyProjectsLabel").contains(QStringLiteral("Noch gibt es kein Projekt")));
        typeText(rig.win, "Leer");
        rig.click("familyApply");
        QTRY_VERIFY(shut());
        QCOMPARE(h().families().size(), 3);
    }

    // Der Name der Familie bleibt lesbar, wenn es eng wird: Erst weichen die Knöpfe in ihre eigene Zeile, dann
    // kürzen die Zahlen. Auch mit den breiten Zeichen eines Rechners ohne Schriften (Windows-Runner). Der Name
    // hat seinen eigenen Zeichenabstand; für ihn steht darum ein längerer.
    void familyHeadKeepsTheName_data()
    {
        QTest::addColumn<int>("spacing");
        QTest::addColumn<int>("width");
        for (const int s : {0, 6, 12})
            for (const int w : {480, 720, 1000, 1280}) QTest::addRow("%d-%d", s, w) << s << w;
    }
    void familyHeadKeepsTheName()
    {
        QFETCH(int, spacing);
        QFETCH(int, width);
        setDark(false);
        const QFont before = QGuiApplication::font();
        const auto restore = qScopeGuard([&] { QGuiApplication::setFont(before); });
        QFont wide = before;
        wide.setLetterSpacing(QFont::AbsoluteSpacing, spacing);
        QGuiApplication::setFont(wide);
        DialogRig rig(9, false);
        buildFull(rig);
        QVERIFY(rig.store.upsertFamily({"fam", QStringLiteral("Messplatz Halle")}));
        QVERIFY2(openOverview(rig, width, 900), qPrintable(m_why));
        const auto within = [&](const char *n) {
            QQuickItem *i = rig.item(QString::fromLatin1(n)), *frame = rig.item("family-fam");
            const QRectF r = i->mapRectToItem(frame, QRectF(0, 0, i->width(), i->height()));
            return i->isVisible() && r.left() >= 0 && r.right() <= frame->width() + 0.5;
        };
        const auto fits = [&] {
            for (const char *n : {"familyTitle-fam", "familyCount-fam", "assignProjects-fam", "renameFamily-fam"})
                if (!within(n)) { qWarning() << n << "ragt hinaus"; return false; }
            return true;
        };
        QVERIFY(sceneStill(rig.win));
        shoot(rig.win, QStringLiteral("familienkopf-") + QString::fromLatin1(QTest::currentDataTag()));
        QQuickItem *title = rig.item("familyTitle-fam");
        QVERIFY2(!title->property("truncated").toBool(), qPrintable(QStringLiteral("%1 von %2").arg(title->width()).arg(title->implicitWidth())));
        QVERIFY(fits());
        // Ein Name, der auch allein nicht passt, kürzt und schiebt nichts hinaus.
        QVERIFY(rig.store.upsertFamily({"fam", QStringLiteral("Messplatz ").repeated(20).trimmed()}));
        QTRY_VERIFY(rig.item("familyTitle-fam")->property("truncated").toBool());
        QVERIFY(sceneStill(rig.win));
        QVERIFY(fits());
    }

    // Projektkarten ziehen (QTMUX-168): in eine Familie, heraus, auf die eigene, daneben und abgebrochen.
    void projectCardIsDragged_data()
    {
        QTest::addColumn<QString>("project");
        QTest::addColumn<QString>("to");
        QTest::addColumn<QString>("moved");
        QTest::newRow("hinein") << "gamma" << "family-fam" << "gamma>fam";
        QTest::newRow("ueber-karte") << "gamma" << "family-fam" << "gamma>fam";
        QTest::newRow("ueber-kopf") << "gamma" << "family-fam" << "gamma>fam";
        QTest::newRow("maus-verloren") << "gamma" << "family-fam" << "";
        QTest::newRow("abgebrochen") << "gamma" << "family-fam" << "";
        QTest::newRow("eigene") << "alpha" << "family-fam" << "";
        QTest::newRow("daneben") << "gamma" << "project-gamma" << "";
        QTest::newRow("heraus") << "alpha" << "freeZone" << "alpha>";
        QTest::newRow("ohne-familie") << "gamma" << "canvas" << "";
    }
    void projectCardIsDragged()
    {
        QFETCH(QString, project);
        QFETCH(QString, to);
        QFETCH(QString, moved);
        const QString tag = QString::fromLatin1(QTest::currentDataTag());
        setDark(false);
        DialogRig rig(9, false);
        buildFull(rig);
        qtmux::HierarchyStore::setInstance(&rig.store);
        const auto reset = qScopeGuard([] { qtmux::HierarchyStore::setInstance(nullptr); });
        if (tag == QLatin1String("ohne-familie")) {
            for (const char *p : {"alpha", "beta"}) QVERIFY(rig.store.removeProject(QString::fromLatin1(p)));
            QVERIFY(rig.store.removeFamily("fam"));
        }
        QVERIFY2(openOverview(rig, 1280, 1400), qPrintable(m_why));
        const auto before = rig.store.hierarchy();
        const auto moves = [&] { return rig.root->property("moves").value<QVariantList>(); };
        const auto text = [&] { QQuickItem *z = rig.item("freeZone"); return z ? z->property("dropText").toString() : QString(); };
        QQuickItem *card = rig.item("project-" + project);
        QVERIFY(card && sceneStill(rig.win));
        const QPoint a = card->mapToScene(QPointF(card->width() / 2, 6)).toPoint();
        QTest::mousePress(rig.win, Qt::LeftButton, {}, a);
        for (int i = 1; i <= 3; ++i) { QTest::mouseMove(rig.win, a + QPoint(0, 4 * i)); QTest::qWait(10); }
        if (tag == QLatin1String("ohne-familie")) {
            QVERIFY(!ov(rig)->property("dragging").toBool());
            QTest::mouseRelease(rig.win, Qt::LeftButton, {}, a + QPoint(0, 12));
            QCOMPARE(moves().size(), 0);
            return;
        }
        QTRY_VERIFY(ov(rig)->property("dragging").toBool());
        QCOMPARE(ov(rig)->property("dragKind").toString(), QStringLiteral("project"));
        QVERIFY(card->opacity() < 0.9);
        // Das Ziel zum Herausnehmen steht nur da, wenn es etwas herauszunehmen gibt.
        QCOMPARE(rig.item("freeZone") && rig.item("freeZone")->isVisible(), project == QLatin1String("alpha"));
        QVERIFY(sceneStill(rig.win));
        QQuickItem *goal = rig.item(to);
        QVERIFY(goal);
        // Beim Rahmen unten, zwischen dessen Rand und den Karten: Der ganze Rahmen nimmt an.
        const QPointF inside(goal->width() / 2, to == QLatin1String("family-fam") ? goal->height() - 8 : goal->height() / 2);
        QPoint z = goal->mapToScene(inside).toPoint();
        const QPoint s = a + QPoint(0, 12);
        // Über einer Karte darin und über dem Kopf gilt dasselbe: Deren eigene Ziele sind für Sitzungen da.
        if (tag == QLatin1String("ueber-karte")) z = rig.item("card-" + uid(2))->mapToScene(QPointF(20, 10)).toPoint();
        if (tag == QLatin1String("ueber-kopf")) z = rig.item("renameFamily-fam")->mapToScene(QPointF(4, 4)).toPoint();
        QVERIFY(QRect({}, rig.win->size()).contains(z));
        for (int i = 1; i <= 10; ++i) { QTest::mouseMove(rig.win, s + (z - s) * i / 10); QTest::qWait(10); }
        const bool aims = !moved.isEmpty() || tag == QLatin1String("abgebrochen") || tag == QLatin1String("maus-verloren");
        QTRY_COMPARE(ov(rig)->property("hoverTarget").value<QObject *>() != nullptr, aims);
        QCOMPARE(ov(rig)->property("dragForbidden").toBool(), false);
        if (to == QLatin1String("family-fam")) QCOMPARE(goal->property("projectOver").toBool(), aims);
        if (to == QLatin1String("freeZone")) QVERIFY2(text().startsWith(QStringLiteral("Loslassen: ")) && text().contains(QStringLiteral("Alpha")), qPrintable(text()));
        shoot(rig.win, QStringLiteral("projekt-ziehen-") + tag);
        QVERIFY(rig.store.hierarchy() == before);
        if (tag == QLatin1String("abgebrochen")) QTest::keyClick(rig.win, Qt::Key_Escape);
        if (tag == QLatin1String("maus-verloren")) {   // das System nimmt sie weg, ein Loslassen kommt nie an
            QQuickItem *grip = rig.item("projectGrip-gamma");
            QVERIFY(grip && rig.win->mouseGrabberItem() == grip);
            grip->ungrabMouse();
            QVERIFY(!ov(rig)->property("dragging").toBool());
            QVERIFY(ov(rig)->property("hoverTarget").value<QObject *>() == nullptr && !goal->property("projectOver").toBool());
        }
        QTest::mouseRelease(rig.win, Qt::LeftButton, {}, z);
        QTRY_VERIFY(!ov(rig)->property("dragging").toBool());
        QVERIFY(sceneStill(rig.win));
        QCOMPARE(moves(), moved.isEmpty() ? QVariantList() : QVariantList{moved});
        QVERIFY(ov(rig)->property("hoverTarget").value<QObject *>() == nullptr);
        QCOMPARE(ov(rig)->property("dragUid").toString() + ov(rig)->property("dragFamily").toString(), QString());
        QVERIFY(!rig.item("freeZone") || !rig.item("freeZone")->isVisible());
        QVERIFY(!rig.root->property("closed").toBool());

        // Menü des Rahmens und der Karte: mit der Maus und mit der Menütaste.
        const auto familyMenus = [&] { return rig.root->property("familyMenus").value<QVariantList>(); };
        QQuickItem *frame = rig.item("family-fam");
        QTest::mouseClick(rig.win, Qt::RightButton, {}, frame->mapToScene(QPointF(frame->width() / 2, frame->height() - 8)).toPoint());
        QTRY_COMPARE(familyMenus(), QVariantList{QStringLiteral("fam")});
        rig.item("renameFamily-fam")->forceActiveFocus(Qt::TabFocusReason);
        QTest::keyClick(rig.win, Qt::Key_Menu);
        QCOMPARE(familyMenus().size(), 2);
        rig.item("projectSettings-alpha")->forceActiveFocus(Qt::TabFocusReason);
        QTest::keyClick(rig.win, Qt::Key_F10, Qt::ShiftModifier);
        QCOMPARE(rig.root->property("projectMenus").value<QVariantList>(), QVariantList{QStringLiteral("alpha")});
        QCOMPARE(familyMenus().size(), 2);
    }

    // Das Auftragsbuch lässt sich mitten im Auflösen nicht schreiben: Der Dialog bleibt offen und nennt, was
    // offen und was schon zurückgezogen ist. Sobald es wieder geht, führt derselbe Dialog es zu Ende.
    void failedDissolvingIsTold()
    {
        setDark(false);
        DialogRig rig(9, false);
        buildFull(rig);
        qtmux::TaskBookStore book(rig.dir.filePath(qtmux::TaskBookStore::fileName()));
        book.setSaveDelayMs(0);
        book.setRetryDelayMs(0);
        book.load();
        rig.board.setStoresForTest(&rig.store, &book);
        qtmux::HierarchyStore::setInstance(&rig.store);
        qtmux::TaskBookStore::setInstance(&book);
        const auto unset = qScopeGuard([] { qtmux::HierarchyStore::setInstance(nullptr); qtmux::TaskBookStore::setInstance(nullptr); });
        book.followHierarchy(&rig.store);
        for (const char *t : {"Handbuch", "Werbung"})
            QVERIFY(book.assign(rig.store.hierarchy(), qtmux::roleaccess::Caller::session(uid(4)), uid(1), QString::fromLatin1(t), {}).ok);
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        auto *dlg = rig.root->property("deleting").value<QObject *>();
        QVERIFY(QMetaObject::invokeMethod(dlg, "openForFamily", Q_ARG(QVariant, QStringLiteral("fam")), Q_ARG(QVariant, QVariantMap())));
        QTRY_VERIFY(dlg->property("opened").toBool());
        QVERIFY(dialogsSettled(rig.root.data()));
        book.setWriterForTest([](const QString &, const QByteArray &, QString *why) { *why = QStringLiteral("Platte voll"); return false; });
        rig.tick("dissolveBlockedCheck"); if (QTest::currentTestFailed()) return;     // die Familie stellt den einzigen Tester
        rig.click("projectDeleteConfirm");
        QTRY_VERIFY(rig.item("projectDeleteMessage")->isVisible());
        const QString said = textOf(rig, "projectDeleteMessage");
        qInfo().noquote() << "MELDUNG" << said;
        QVERIFY2(said.contains(QStringLiteral("Noch offen: A-2 „Werbung“. Zurückgezogen, aber noch nicht gespeichert: A-1 „Handbuch“.")), qPrintable(said));
        QCOMPARE(said.count(QStringLiteral("Platte voll")), 1);
        QVERIFY(rig.store.hierarchy().family("fam") && dlg->property("opened").toBool());
        QVERIFY(!rig.item("projectDeleteConfirm")->isEnabled());
        QCOMPARE(rig.win->activeFocusItem(), rig.item("projectDeleteCancel"));
        shoot(rig.win, QStringLiteral("familie-aufloesen-gescheitert"));
        book.setWriterForTest(nullptr);
        QVERIFY(book.saveNow());
        QTRY_VERIFY(textOf(rig, "projectDeleteText").contains(QStringLiteral("„Werbung“")));
        rig.tick("dissolveBlockedCheck"); if (QTest::currentTestFailed()) return;     // andere Folgen, neues Häkchen
        QVERIFY(!textOf(rig, "projectDeleteText").contains(QStringLiteral("„Handbuch“")));
        QTRY_VERIFY(rig.item("projectDeleteConfirm")->isEnabled());
        rig.click("projectDeleteConfirm");
        QTRY_VERIFY(!dlg->property("visible").toBool());
        QVERIFY(!rig.store.hierarchy().family("fam"));
        QCOMPARE(book.book().openCount(), 0);
    }

    // Familie auflösen: dieselbe Rückfrage wie vor dem Löschen eines Projekts. Jeder Auftrag, der
    // zurückgezogen wird, steht mit Namen da; danach steht kein offener ohne Platz im Buch.
    void familyIsDissolvedOnlyAfterAsking_data() { projectIsDeletedOnlyAfterAsking_data(); }
    void familyIsDissolvedOnlyAfterAsking()
    {
        QFETCH(bool, english);
        QFETCH(bool, dark);
        QTranslator en;
        const auto remove = qScopeGuard([&] { QCoreApplication::removeTranslator(&en); });
        if (english) {
            QVERIFY(en.load(QStringLiteral(QTMUX_EN_QM)));
            QCoreApplication::installTranslator(&en);
        }
        setDark(dark);
        DialogRig rig(9, false);
        buildFull(rig);
        qtmux::TaskBookStore book(rig.dir.filePath(qtmux::TaskBookStore::fileName()));
        book.setSaveDelayMs(0);
        book.load();
        rig.board.setStoresForTest(&rig.store, &book);
        qtmux::HierarchyStore::setInstance(&rig.store);
        qtmux::TaskBookStore::setInstance(&book);
        const auto unset = qScopeGuard([] { qtmux::HierarchyStore::setInstance(nullptr); qtmux::TaskBookStore::setInstance(nullptr); });
        book.followHierarchy(&rig.store);
        const auto h = [&]() -> const qtmux::hierarchy::Hierarchy & { return rig.store.hierarchy(); };
        QVERIFY(rig.store.upsertFamily({"fam", QStringLiteral("<b>Werkstatt</b> %1")}));
        const auto assign = [&](const QString &title) {
            QVERIFY(book.assign(h(), qtmux::roleaccess::Caller::session(uid(4)), uid(1), title, {}).ok);
        };
        assign(QStringLiteral("Release vorbereiten"));
        assign(QStringLiteral("Handbuch abstimmen"));
        QVERIFY(book.assign(h(), qtmux::roleaccess::Caller::session(uid(1)), uid(2), QStringLiteral("Bauen"), {}).ok);
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        auto *dlg = rig.root->property("deleting").value<QObject *>();
        const auto openIt = [&] {
            QVERIFY(QMetaObject::invokeMethod(dlg, "openForFamily", Q_ARG(QVariant, QStringLiteral("fam")),
                                              Q_ARG(QVariant, (QVariantMap{{uid(4), QStringLiteral("#4 Leitung")}, {uid(8), QStringLiteral("#8 Prüfstand")}}))));
            QTRY_VERIFY(dlg->property("opened").toBool());
            QVERIFY(sceneStill(rig.win));
        };
        openIt();
        const QString text = textOf(rig, "projectDeleteText");
        qInfo().noquote() << "RÜCKFRAGE\n" + text;
        for (const char *part : {"<b>Werkstatt</b> %1", "Alpha", "Beta", "#4 Leitung", "#8 Prüfstand", "Release vorbereiten", "Handbuch abstimmen"})
            QVERIFY2(text.contains(QString::fromUtf8(part)), part);
        QCOMPARE(rig.item("projectDeleteText")->property("textFormat").toInt(), int(Qt::PlainText));
        QCOMPARE(textOf(rig, "projectDeleteConfirm"), english ? QStringLiteral("Dissolve family") : QStringLiteral("Familie auflösen"));
        QCOMPARE(dlg->property("title").toString(), textOf(rig, "projectDeleteConfirm"));
        QCOMPARE(rig.win->activeFocusItem(), rig.item("projectDeleteCancel"));
        shoot(rig.win, QStringLiteral("familie-aufloesen-") + QString::fromLatin1(QTest::currentDataTag()));
        const auto before = h();
        rig.press(Qt::Key_Return);
        QTRY_VERIFY(!dlg->property("visible").toBool());
        QVERIFY(h() == before);
        QCOMPARE(book.book().openCount(), 3);

        openIt();
        assign(QStringLiteral("Nachzügler"));
        QTRY_VERIFY(textOf(rig, "projectDeleteText").contains(QStringLiteral("Nachzügler")));
        QCOMPARE(textOf(rig, "projectDeleteMessage"), english ? QStringLiteral("The consequences have changed. Please review them again.")
                                                             : QStringLiteral("Die Folgen haben sich geändert. Bitte prüfen Sie sie noch einmal."));
        QVERIFY(!rig.item("projectDeleteConfirm")->isEnabled());   // Sperrzeit nach neuem Inhalt
        rig.tick("dissolveBlockedCheck"); if (QTest::currentTestFailed()) return;
        rig.click("projectDeleteConfirm");
        QTRY_VERIFY(!dlg->property("visible").toBool());
        QVERIFY(!h().family("fam") && h().project("alpha") && h().project("beta"));
        QCOMPARE(h().project("alpha")->familyId, QString());
        QVERIFY(!h().membershipOf(uid(4)) && !h().membershipOf(uid(8)) && h().membershipOf(uid(1)));
        for (const auto &t : book.book().tasks())
            QVERIFY2(qtmux::taskbook::isClosed(t.state) || h().hasNode(t.ref.node), qPrintable(t.title));
        QCOMPARE(book.book().openCount(), 1);
        QTRY_VERIFY(!rig.item("family-fam") && rig.item("project-alpha"));

        // Danach wieder ein Projekt: Titel und Weg wechseln mit.
        QVERIFY(QMetaObject::invokeMethod(dlg, "openFor", Q_ARG(QVariant, QStringLiteral("gamma"))));
        QTRY_VERIFY(dlg->property("opened").toBool());
        QCOMPARE(textOf(rig, "projectDeleteConfirm"), english ? QStringLiteral("Delete project") : QStringLiteral("Projekt löschen"));
        rig.click("projectDeleteConfirm");
        QTRY_VERIFY(!h().project("gamma"));
    }

    // Einzahl im Familienkopf: eine Sitzung, ein Projekt (nicht „1 Sitzungen · 1 Projekte“).
    void overviewFamilyCountSingular()
    {
        using namespace qtmux::hierarchy;
        DialogRig rig(2, false);
        rig.store.upsertFamily({"fam", "Werkstatt"});
        Project a;
        a.id = "alpha"; a.name = "Alpha"; a.shortName = "AL"; a.familyId = "fam";
        QVERIFY(rig.store.upsertProject(gatehelp::old(a)));
        QVERIFY(rig.store.setMembership({uid(1), {NodeKind::Project, "alpha"}, Role::Worker, {}}));
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        QCOMPARE(rig.item("familyCount-fam")->property("text").toString(),
                 QStringLiteral("Familie · 1 Sitzung · 1 Projekt"));
    }

    // Ohne Aufbau: leerer Zustand, „Projekt anlegen“ ausgegraut, Seitenfeld leer.
    void overviewEmpty_data()
    {
        QTest::addColumn<bool>("dark");
        QTest::addColumn<QString>("lang");
        QTest::newRow("hell") << false << QString();
        QTest::newRow("dunkel") << true << QString();
    }
    void overviewEmpty()
    {
        QFETCH(bool, dark);
        setDark(dark);
        DialogRig rig(2, false);
        QVERIFY2(openOverview(rig, 1100, 640), qPrintable(m_why));
        QQuickItem *empty = rig.item("emptyState");
        QVERIFY(empty);
        QTRY_VERIFY(empty->isVisible());
        QQuickItem *create = rig.item("createProject");
        QVERIFY(create);
        QVERIFY(!create->isEnabled());
        QQuickItem *we = rig.item("waitingEmpty");
        QVERIFY(we && we->isVisible());
        QVERIFY(!rig.item("collapseAll")->isEnabled());
        // Die beiden Sitzungen stehen als Chips unter „Ohne Projekt“.
        QVERIFY(rig.item("card-" + uid(1)) && rig.item("card-" + uid(2)));
        QVERIFY(sceneStill(rig.win));
        shoot(rig.win, QStringLiteral("uebersicht-leer-%1").arg(dark ? "dunkel" : "hell"));
    }

    // Voller Aufbau: alle Rollen, Familie, Linien, Prüfkette, Befund-freier Stand, eine
    // unbesetzte Stelle im Seitenfeld; „Später“ blendet sie aus.
    void overviewFull_data()
    {
        QTest::addColumn<bool>("dark");
        QTest::newRow("hell") << false;
        QTest::newRow("dunkel") << true;
    }
    void overviewFull()
    {
        QFETCH(bool, dark);
        setDark(dark);
        DialogRig rig(9, false);
        buildFull(rig);
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        for (const char *n : {"family-fam", "project-alpha", "project-beta", "project-gamma"})
            QVERIFY2(rig.item(QString::fromLatin1(n)), n);
        for (int n = 1; n <= 9; ++n)
            QVERIFY2(rig.item("card-" + uid(n)), qPrintable(uid(n)));
        QVERIFY(!rig.item("emptyState")->isVisible());
        // Mit normaler Schrift kürzt nichts, was Platz hat: Eine Breite, die das Layout auf
        // ganze Pixel abrundet, machte aus „Gamma“ ein „Gam…“.
        QVERIFY(sceneStill(rig.win));
        QStringList cut;
        int texts = 0;
        const std::function<void(QQuickItem *)> look = [&](QQuickItem *i) {
            if (!i->isVisible()) return;
            if (i->inherits("QQuickText") && !i->property("text").toString().isEmpty()) {
                ++texts;
                if (i->property("truncated").toBool()) cut << i->property("text").toString();
            }
            for (QQuickItem *c : i->childItems()) look(c);
        };
        look(rig.win->contentItem());
        QVERIFY2(texts > 40, qPrintable(QString::number(texts)));
        const int families = int(QFontDatabase::families().size());
#ifndef Q_OS_WIN
        QVERIFY2(families > 0, "ohne Schriften prüfte der Fall unten nichts");
#endif
        if (families > 0) {
            QVERIFY2(cut.isEmpty(), qPrintable(cut.join(QStringLiteral("; "))));
        } else {
            // Der Windows-Runner hat keine Schrift, jedes Zeichen ist ein Kasten; „nichts
            // gekürzt“ ist eine Aussage über echte Schrift. Der Rest des Falls läuft weiter.
            const QFontMetricsF fm(QGuiApplication::font());
            qInfo().noquote() << QStringLiteral("„Nichts gekürzt“ nicht geprüft: 0 Schriftfamilien, Ziffer %1 breit; gekürzt: %2")
                                     .arg(fm.horizontalAdvance(QLatin1Char('1'))).arg(cut.join(QStringLiteral("; ")));
        }
        // „Befund-freier Stand“ belegt statt behauptet (P11): kein Befund an Familie und Projekten.
        {
            const QVariantMap st = rig.view.structure();
            int nodes = 0;
            auto none = [&](const QVariantMap &n) {
                ++nodes;
                QVERIFY2(n.value("findings").toList().isEmpty(), qPrintable(n.value("id").toString()));
            };
            for (const QVariant &f : st.value("families").toList()) {
                none(f.toMap());
                for (const QVariant &p : f.toMap().value("projects").toList()) none(p.toMap());
            }
            for (const QVariant &p : st.value("projects").toList()) none(p.toMap());
            QCOMPARE(nodes, 4);   // Familie, Alpha, Beta, Gamma
            QVERIFY(!rig.item("familyFinding"));
        }
        // Zählwörter nach Einzahl und Mehrzahl (ein „1 Projekte“ fiel erst am englischen Bild auf).
        QCOMPARE(rig.item("familyCount-fam")->property("text").toString(),
                 QStringLiteral("Familie · %1 Sitzungen · 2 Projekte")
                     .arg(rig.item("family-fam")->property("family").toMap().value("sessionCount").toInt()));
        // Gamma hat Beteiligte, aber keinen Coordinator: wartet auf Sie.
        const QString vacancy = QStringLiteral("waiting-vacancy|project:gamma|coordinator");
        QTRY_VERIFY(rig.item(vacancy));
        QVERIFY(sceneStill(rig.win));
        shoot(rig.win, QStringLiteral("uebersicht-voll-%1").arg(dark ? "dunkel" : "hell"));
        QQuickItem *later = nullptr;
        std::function<void(QQuickItem *)> walk = [&](QQuickItem *i) {
            if (i->objectName() == "later" && !later) later = i;
            for (QQuickItem *c : i->childItems()) walk(c);
        };
        walk(rig.item(vacancy));
        QVERIFY(later);
        QTRY_VERIFY(later->width() > 0);
        CLICK(rig.win, later);
        QTRY_VERIFY(!rig.item(vacancy));
        QTRY_VERIFY(rig.item("waitingEmpty")->isVisible());
    }

    // Klick (echte Maus) auf eine Karte öffnet das Terminal dieser Sitzung; Esc schließt.
    void overviewClickOpensTerminal()
    {
        setDark(false);
        DialogRig rig(9, false);
        buildFull(rig);
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        QQuickItem *card = rig.item("card-" + uid(2));
        QVERIFY(card);
        QTRY_VERIFY(card->width() > 0);
        CLICK(rig.win, card);
        // Nummern zählen prozessweit weiter: mit der Nummer der Sitzung vergleichen.
        QTRY_COMPARE(rig.root->property("opened").toInt(),
                     static_cast<qtmux::Session *>(rig.sessions.sessionAt(1))->id());
        QVERIFY(!rig.dlg->property("visible").toBool());
        QTest::keyClick(rig.win, Qt::Key_Escape);
        QTRY_VERIFY(rig.root->property("closed").toBool());
    }

    // Ohne Ziehen: Rechtsklick und Menütaste öffnen den Dialog für die Sitzung.
    void overviewDialogWithoutDragging()
    {
        setDark(false);
        DialogRig rig(9, false);
        buildFull(rig);
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        QQuickItem *card = rig.item("card-" + uid(3));
        QVERIFY(card);
        QTRY_VERIFY(card->width() > 0);
        CLICK(rig.win, card, Qt::RightButton);
        QTRY_VERIFY(rig.dlg->property("opened").toBool());
        QCOMPARE(rig.dlg->property("sessionUid").toString(), uid(3));
        QTest::keyClick(rig.win, Qt::Key_Escape);
        QTRY_VERIFY(!rig.dlg->property("visible").toBool());
        QVERIFY(!rig.root->property("closed").toBool());   // Esc schloss nur den Dialog
        // Tastatur: Karte fokussieren, Menütaste.
        card->forceActiveFocus();
        QTRY_VERIFY(card->hasActiveFocus());
        QTest::keyClick(rig.win, Qt::Key_Menu);
        QTRY_VERIFY(rig.dlg->property("opened").toBool());
        QCOMPARE(rig.dlg->property("sessionUid").toString(), uid(3));
    }

    // Ziehen erlaubt: Sitzung 3 auf Projekt Gamma, der Satz sagt, was passiert; Loslassen öffnet
    // den Dialog vorbelegt, Enter übernimmt, die Ablage trägt die Zugehörigkeit.
    void overviewDragAllowedOpensPresetDialog()
    {
        setDark(false);
        DialogRig rig(9, false);
        buildFull(rig);
        QVERIFY2(openOverview(rig, 1280, 1200), qPrintable(m_why));
        QQuickItem *card = rig.item("card-" + uid(3));
        QQuickItem *gamma = rig.item("project-gamma");
        QVERIFY(card && gamma);
        QTRY_VERIFY(card->width() > 0 && gamma->width() > 0);
        QPoint end;
        DRAG(rig.win, card, gamma, &end);
        QTRY_VERIFY(ov(rig)->property("dragging").toBool());
        QTRY_COMPARE(gamma->property("dropAllowed").toBool(), true);
        QVERIFY(gamma->property("dropText").toString().startsWith(QStringLiteral("Loslassen:")));
        shoot(rig.win, QStringLiteral("uebersicht-ziehen-erlaubt"));
        QTest::mouseRelease(rig.win, Qt::LeftButton, {}, end);
        QTRY_VERIFY(rig.dlg->property("opened").toBool());
        QCOMPARE(rig.dlg->property("sessionUid").toString(), uid(3));
        QCOMPARE(rig.dlg->property("nodeKind").toString(), QStringLiteral("project"));
        QCOMPARE(rig.dlg->property("nodeId").toString(), QStringLiteral("gamma"));
        QVERIFY(rig.store.hierarchy().membershipOf(uid(3)) == std::nullopt);   // erst der Dialog ändert
        // Rolle wählen (Worker) und mit Enter übernehmen.
        rig.click("role-worker");
        QTRY_COMPARE(rig.dlg->property("role").toString(), QStringLiteral("worker"));
        rig.press(Qt::Key_Return);
        QTRY_VERIFY(!rig.dlg->property("visible").toBool());
        const auto m = rig.store.hierarchy().membershipOf(uid(3));
        QVERIFY(m);
        QCOMPARE(m->node.id, QStringLiteral("gamma"));
        QCOMPARE(m->role, qtmux::hierarchy::Role::Worker);
    }

    // Ziehen verboten: Rolle „Coordinator“ auf den Worker in Alpha (Alpha hat schon einen).
    // Der Grund steht da, Loslassen öffnet nichts, die Ablage bleibt.
    void overviewDragForbiddenShowsReason()
    {
        setDark(false);
        DialogRig rig(9, false);
        buildFull(rig);
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        QQuickItem *chip = rig.item("roleChip-coordinator");
        QQuickItem *card = rig.item("card-" + uid(2));
        QVERIFY(chip && card);
        QTRY_VERIFY(chip->width() > 0 && card->width() > 0);
        const QByteArray before = QFile(rig.dir.filePath("h.json")).exists()
            ? [&] { QFile f(rig.dir.filePath("h.json")); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }() : QByteArray();
        QPoint end;
        DRAG(rig.win, chip, card, &end);
        QTRY_VERIFY(ov(rig)->property("dragging").toBool());
        QTRY_VERIFY(card->property("dropText").toString().length() > 0);
        QCOMPARE(card->property("dropAllowed").toBool(), false);
        QVERIFY2(card->property("dropText").toString().startsWith(QStringLiteral("Nicht möglich:")),
                 qPrintable(card->property("dropText").toString()));
        QVERIFY(ov(rig)->property("dragForbidden").toBool());
        // Der Grund steht sichtbar unter der Maus, nicht nur am Rahmen.
        QQuickItem *hint = rig.item("dropHint");
        QVERIFY(hint);
        QTRY_VERIFY(hint->isVisible());
        QCOMPARE(ov(rig)->property("hoverText").toString(), card->property("dropText").toString());
        shoot(rig.win, QStringLiteral("uebersicht-ziehen-verboten"));
        QTest::mouseRelease(rig.win, Qt::LeftButton, {}, end);
        QVERIFY(sceneStill(rig.win));
        QVERIFY(!rig.dlg->property("visible").toBool());
        QCOMPARE(rig.roleOf(2), qtmux::hierarchy::Role::Worker);
        QFile f(rig.dir.filePath("h.json"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), before);
    }

    // Esc bricht ein Ziehen ab: kein Dialog beim Loslassen, und die Übersicht bleibt offen.
    void overviewEscCancelsDrag()
    {
        setDark(false);
        DialogRig rig(9, false);
        buildFull(rig);
        QVERIFY2(openOverview(rig, 1280, 1200), qPrintable(m_why));
        QQuickItem *card = rig.item("card-" + uid(3));
        QQuickItem *gamma = rig.item("project-gamma");
        QTRY_VERIFY(card->width() > 0 && gamma->width() > 0);
        QPoint end;
        DRAG(rig.win, card, gamma, &end);
        QTRY_VERIFY(ov(rig)->property("dragging").toBool());
        // Ohne Esc würde das Loslassen hier den Dialog öffnen; sonst belegte der Test nichts.
        QTRY_COMPARE(gamma->property("dropAllowed").toBool(), true);
        QVERIFY(gamma->property("dropText").toString().length() > 0);
        QTest::keyClick(rig.win, Qt::Key_Escape);
        QTRY_VERIFY(!ov(rig)->property("dragging").toBool());
        QTest::mouseRelease(rig.win, Qt::LeftButton, {}, end);
        QVERIFY(sceneStill(rig.win));
        QVERIFY(!rig.dlg->property("visible").toBool());
        QVERIFY(!rig.root->property("closed").toBool());
        QVERIFY(!rig.store.hierarchy().membershipOf(uid(3)));
    }

    // Nachbesserung P10: „Rolle zuweisen …“ setzt den Filter sichtbar (Feld und Zustand gleich);
    // Esc löscht erst den Filter, beim zweiten Mal schließt es.
    void overviewAssignSetsTheVisibleFilter()
    {
        setDark(false);
        DialogRig rig(9, false);
        buildFull(rig);
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        QQuickItem *assign = nullptr;
        QTRY_VERIFY([&] {
            QList<QQuickItem *> stack{rig.win->contentItem()};
            while (!stack.isEmpty()) {
                QQuickItem *it = stack.takeLast();
                if (it->objectName().startsWith(QLatin1String("assign-vacancy")) && it->isVisible()) { assign = it; return true; }
                stack << it->childItems();
            }
            return false;
        }());
        rig.click(assign->objectName());
        QQuickItem *field = rig.item("filterField");
        QTRY_COMPARE(ov(rig)->property("filterText").toString(), QStringLiteral("Gamma"));
        QCOMPARE(field->property("text").toString(), QStringLiteral("Gamma"));
        ov(rig)->forceActiveFocus();
        QTest::keyClick(rig.win, Qt::Key_Escape);
        QTRY_COMPARE(ov(rig)->property("filterText").toString(), QString());
        QCOMPARE(field->property("text").toString(), QString());
        QVERIFY(!rig.root->property("closed").toBool());
        QTest::keyClick(rig.win, Qt::Key_Escape);
        QTRY_VERIFY(rig.root->property("closed").toBool());
    }

    // Nachbesserung P10: Befunde am Familienknoten stehen im Familienrahmen.
    void overviewShowsFamilyFindings()
    {
        setDark(false);
        DialogRig rig(9, false);
        buildFull(rig);
        QVERIFY(rig.store.setMembership({uid(3), {qtmux::hierarchy::NodeKind::Family, "fam"},
                                         qtmux::hierarchy::Role::MetaCoordinator, {}}));
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        QQuickItem *f = nullptr;
        QTRY_VERIFY((f = rig.item("familyFinding")) != nullptr);
        QVERIFY2(f->property("text").toString().startsWith(QStringLiteral("Mehrere Meta-Coordinatoren")),
                 qPrintable(f->property("text").toString()));
        QTRY_VERIFY(f->isVisible() && f->height() > 0);
    }

    // Nachbesserung P10: Coordinator von Beta auf Alpha (hat schon einen) ziehen: Das Ziel ist
    // nicht gesperrt, der Satz sagt „andere Rolle wählen“, das Ablegen öffnet den Dialog mit
    // Alpha und ohne Rolle. Vorher: gesperrt, „Nicht möglich …“.
    void overviewDropWithUnfittingRoleOpensTheDialog()
    {
        setDark(false);
        DialogRig rig(9, false);
        buildFull(rig);
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        QQuickItem *card = rig.item("card-" + uid(7));
        QQuickItem *alpha = rig.item("project-alpha");
        QVERIFY(card && alpha);
        QTRY_VERIFY(card->width() > 0 && alpha->width() > 0);
        QPoint end;
        DRAG(rig.win, card, alpha, &end);
        QTRY_VERIFY(ov(rig)->property("dragging").toBool());
        QTRY_COMPARE(alpha->property("dropAllowed").toBool(), true);
        QVERIFY2(alpha->property("dropText").toString().contains(QStringLiteral("andere Rolle wählen")),
                 qPrintable(alpha->property("dropText").toString()));
        QTest::mouseRelease(rig.win, Qt::LeftButton, {}, end);
        QTRY_VERIFY(rig.dlg->property("opened").toBool());
        QCOMPARE(rig.dlg->property("nodeId").toString(), QStringLiteral("alpha"));
        QCOMPARE(rig.dlg->property("role").toString(), QStringLiteral("none"));
        QCOMPARE(rig.roleOf(7), qtmux::hierarchy::Role::Coordinator);   // erst der Dialog ändert
    }

    // Nachbesserung P10: Ziehen an den unteren Rand rollt die Fläche mit; zurück in die Mitte
    // hört es auf.
    void overviewDragScrollsAtTheEdge()
    {
        setDark(false);
        DialogRig rig(9, false);
        buildFull(rig);
        QVERIFY2(openOverview(rig, 1100, 420), qPrintable(m_why));
        QQuickItem *canvas = rig.item("canvas");
        QQuickItem *card = rig.item("card-" + uid(3));
        QVERIFY(canvas && card);
        QTRY_VERIFY(card->width() > 0);
        QVERIFY2(canvas->property("contentHeight").toReal() > canvas->height() + 50,
                 "Positivkontrolle: die Fläche ist höher als ihr Fenster");
        const qreal y0 = canvas->property("contentY").toReal();
        const QPoint a = centerOf(card);
        const QPoint edge = canvas->mapToScene(QPointF(canvas->width() / 2, canvas->height() - 6)).toPoint();
        QTest::mousePress(rig.win, Qt::LeftButton, {}, a);
        for (int i = 1; i <= 10; ++i) {
            QTest::mouseMove(rig.win, a + (edge - a) * i / 10);
            QTest::qWait(10);
        }
        QTRY_VERIFY(ov(rig)->property("dragging").toBool());
        QTRY_VERIFY(canvas->property("contentY").toReal() > y0 + 20);
        QTest::keyClick(rig.win, Qt::Key_Escape);
        QTRY_VERIFY(!ov(rig)->property("dragging").toBool());
        const qreal y1 = canvas->property("contentY").toReal();
        QVERIFY(sceneStill(rig.win));
        QCOMPARE(canvas->property("contentY").toReal(), y1);   // ohne Ziehen kein Rollen
        QTest::mouseRelease(rig.win, Qt::LeftButton, {}, edge);
    }

    // Nachbesserung P7, Messung (gleich unter Qt 6.10.3 und 6.11.2): Ein neues, inhaltsgleiches
    // Array lässt die Delegates eines Repeaters stehen. Ändert sich EIN Eintrag, baut er ALLE neu.
    // Darum friert die Übersicht beim Ziehen und bei offenem Dialog ein.
    void measureRepeaterRebuildsAllOnOneChange()
    {
        QQmlEngine engine;
        QString err;
        QScopedPointer<QObject> root(create(engine,
            "import QtQuick\n"
            "Item { id: probe; property var m: [{a: 1}, {a: 2}]; property int made: 0\n"
            "  function same() { m = [{a: 1}, {a: 2}] }\n"
            "  function oneChanged() { m = [{a: 1}, {a: 3}] }\n"
            "  Repeater { model: probe.m; Item { Component.onCompleted: probe.made++ } } }\n", &err));
        QVERIFY2(root, qPrintable(err));
        QTRY_COMPARE(root->property("made").toInt(), 2);
        QVERIFY(QMetaObject::invokeMethod(root.data(), "same"));
        QCoreApplication::processEvents();
        QCOMPARE(root->property("made").toInt(), 2);
        QVERIFY(QMetaObject::invokeMethod(root.data(), "oneChanged"));
        QTRY_COMPARE(root->property("made").toInt(), 4);
    }

    // Nachbesserung P7: Während des Ziehens baut ein geänderter Titel die gezogene Karte nicht neu
    // auf; nach dem Abbrechen wird nachgeholt und nichts bleibt hängen.
    void overviewKeepsCardsWhileDragging()
    {
        setDark(false);
        DialogRig rig(9, false);
        buildFull(rig);
        QVERIFY2(openOverview(rig, 1280, 1200), qPrintable(m_why));
        QPointer<QQuickItem> card = rig.item("card-" + uid(3));
        QQuickItem *gamma = rig.item("project-gamma");
        QVERIFY(card && gamma);
        QTRY_VERIFY(card->width() > 0 && gamma->width() > 0);
        QPoint end;
        DRAG(rig.win, card, gamma, &end);
        QTRY_VERIFY(ov(rig)->property("dragging").toBool());
        const int rebuilds = ov(rig)->property("rebuilds").toInt();
        auto *s3 = qobject_cast<qtmux::Session *>(rig.sessions.sessionAt(2));
        s3->setTitle(QStringLiteral("neuer Titel während des Ziehens"));
        QVERIFY(sceneStill(rig.win));
        QVERIFY2(!card.isNull(), "die gezogene Karte wurde neu aufgebaut");
        QCOMPARE(ov(rig)->property("rebuilds").toInt(), rebuilds);
        QVERIFY(ov(rig)->property("stStale").toBool());
        QTest::keyClick(rig.win, Qt::Key_Escape);
        QTRY_VERIFY(!ov(rig)->property("dragging").toBool());
        QTRY_COMPARE(ov(rig)->property("rebuilds").toInt(), rebuilds + 1);   // nachgeholt
        QTest::mouseRelease(rig.win, Qt::LeftButton, {}, end);
        QCOMPARE(ov(rig)->property("dragUid").toString(), QString());
        QVERIFY(ov(rig)->property("hoverTarget").value<QObject *>() == nullptr);
        QTRY_VERIFY(rig.item("card-" + uid(3)));
        QCOMPARE(rig.item("card-" + uid(3))->property("entry").toMap().value("label").toString().contains(
                     QStringLiteral("neuer Titel")), true);
    }

    // Nachbesserung P7: Bei offenem Dialog bleibt die fokussierte Rollenzeile bestehen, auch wenn
    // sich anderswo etwas ändert.
    void dialogKeepsRowsWhileOpen()
    {
        setDark(false);
        DialogRig rig;
        QVERIFY2(openDialog(rig, uid(2) + "|||"), qPrintable(m_why));
        QPointer<QQuickItem> row = rig.item("role-reviewer");
        QVERIFY(row);
        row->forceActiveFocus(Qt::TabFocusReason);
        QTRY_VERIFY(row->hasActiveFocus());
        auto *s3 = qobject_cast<qtmux::Session *>(rig.sessions.sessionAt(2));
        s3->setTitle(QStringLiteral("anders"));
        QVERIFY(rig.view.assign(uid(3), "project", "alpha", "worker").isEmpty());
        QVERIFY(sceneStill(rig.win));
        QVERIFY2(!row.isNull(), "die Rollenzeile wurde neu aufgebaut");
        QVERIFY(row->hasActiveFocus());
    }

    // R8: Ändert jemand anderes die Zugehörigkeit, sperrt sich der offene Dialog, sagt den neuen
    // Stand und lädt auf Wunsch neu. Eine Änderung an einer anderen Sitzung sperrt nichts.
    void dialogNoticesAChangeFromOutside_data()
    {
        QTest::addColumn<int>("spacing");
        QTest::newRow("wie-gewohnt") << 100;
        QTest::newRow("breite-zeichen") << 220;   // wie der Windows-Runner ohne Schriften: Die Knöpfe brechen um
    }
    void dialogNoticesAChangeFromOutside()
    {
        QFETCH(int, spacing);
        setDark(false);
        const QFont before = QGuiApplication::font();
        const auto restore = qScopeGuard([&] { QGuiApplication::setFont(before); });
        if (spacing != 100) {
            QFont wide = before;
            wide.setLetterSpacing(QFont::PercentageSpacing, spacing);
            QGuiApplication::setFont(wide);
        }
        DialogRig rig;
        QVERIFY2(openDialog(rig, uid(2) + "|||"), qPrintable(m_why));
        rig.click("role-reviewer");
        QTRY_VERIFY(rig.dlg->property("canApply").toBool());
        QVERIFY(rig.view.assign(uid(3), "project", "alpha", "tester").isEmpty());
        QTRY_VERIFY(rig.view.session(uid(3)).value("role") == QLatin1String("tester"));
        QCoreApplication::processEvents();
        QVERIFY(rig.dlg->property("canApply").toBool() && !rig.item("outsideLabel")->isVisible());

        QVERIFY(rig.view.assign(uid(2), "project", "alpha", "tester").isEmpty());
        QTRY_VERIFY(rig.item("outsideLabel")->isVisible());
        QCOMPARE(rig.item("outsideLabel")->property("text").toString(),
                 QStringLiteral("Die Zugehörigkeit wurde inzwischen an anderer Stelle geändert. Jetzt gilt: Alpha · Tester."));
        QVERIFY(!rig.dlg->property("canApply").toBool());
        rig.press(Qt::Key_Return);
        QCOMPARE(rig.roleOf(2), qtmux::hierarchy::Role::Tester);
        QCOMPARE(rig.dlg->property("role").toString(), QStringLiteral("reviewer"));   // die Wahl bleibt sichtbar
        // Drei Knöpfe in Lesereihenfolge (Zeile, dann von links), der Hauptknopf zuletzt. Eine Zeile,
        // solange sie hineinpassen; bei breiten Zeichen brechen sie um.
        QVERIFY(sceneStill(rig.win));
        const auto sceneRect = [](QQuickItem *i) { return i->mapRectToScene(QRectF(0, 0, i->width(), i->height())); };
        const QRectF reload = sceneRect(rig.item("reloadButton")), cancel = sceneRect(rig.item("cancelButton")),
                     apply = sceneRect(rig.item("applyButton"));
        const auto reads = [](const QRectF &a, const QRectF &b) {
            return b.top() >= a.bottom() || (qFuzzyCompare(1 + a.top(), 1 + b.top()) && b.left() >= a.right());
        };
        const auto at = [](const QRectF &r) { return QStringLiteral("%1,%2 (%3 breit)").arg(r.x()).arg(r.y()).arg(r.width()); };
        const QString where = QStringLiteral("Neu laden %1, Abbrechen %2, Übernehmen %3").arg(at(reload), at(cancel), at(apply));
        QVERIFY2(reads(reload, cancel) && reads(cancel, apply), qPrintable(where));
        const qreal needed = reload.width() + cancel.width() + apply.width() + 2 * 8;
        const bool fits = needed <= rig.dlg->property("availableWidth").toReal();
        QVERIFY2((reload.top() == apply.top()) == fits, qPrintable(where));
        if (spacing != 100) QVERIFY2(!fits, qPrintable("Positivkontrolle: Die Knöpfe sollten hier nicht nebeneinander passen. " + where));
        rig.click("reloadButton");
        QTRY_COMPARE(rig.dlg->property("role").toString(), QStringLiteral("tester"));
        QVERIFY(!rig.item("outsideLabel")->isVisible() && !rig.item("reloadButton")->isVisible());
        rig.click("role-worker");
        rig.click("applyButton");
        QTRY_COMPARE(rig.roleOf(2), qtmux::hierarchy::Role::Worker);
    }

    // --- „Wartet auf Sie“ (Nachbesserung P8) -------------------------------------------

private:
    /// Projekt „E1“ mit „nur der Mensch gibt frei“, Coordinator #1 vergibt an Worker #2, der meldet
    /// Commit `kCommit`: Die Auslieferung wartet auf den Menschen.
    static constexpr const char *kCommit = "abcdef0123456789";
    static void buildRelease(DialogRig &rig, qtmux::TaskBookStore &book, qtmux::hierarchy::ReleaseRule rule)
    {
        using namespace qtmux::hierarchy;
        Project p;
        p.id = "e1"; p.name = "Eins"; p.shortName = "E1"; p.release = rule;
        QVERIFY(rig.store.upsertProject(gatehelp::old(p)));
        QVERIFY(rig.store.setMembership({uid(1), {NodeKind::Project, "e1"}, Role::Coordinator, {}}));
        QVERIFY(rig.store.setMembership({uid(2), {NodeKind::Project, "e1"}, Role::Worker, {}}));
        book.setSaveDelayMs(0);
        book.load();
        rig.board.setStoresForTest(&rig.store, &book);
        const auto me = qtmux::roleaccess::Caller::session(uid(1));
        const qtmux::taskbook::Result r = book.assign(rig.store.hierarchy(), me, uid(2), "Bauen", {});
        QVERIFY(r.ok);
        const auto w = qtmux::roleaccess::Caller::session(uid(2));
        QVERIFY(book.apply(rig.store.hierarchy(), w, r.task.ref, qtmux::taskbook::Op::Start, {}).ok);
        qtmux::taskbook::OpArgs a;
        a.commit = QString::fromLatin1(kCommit);
        QVERIFY(book.apply(rig.store.hierarchy(), w, r.task.ref, qtmux::taskbook::Op::Submit, a).ok);
    }
    static QString keyOf(DialogRig &rig, const QString &kind)
    {
        for (const QVariant &v : rig.board.waiting())
            if (v.toMap().value("kind").toString() == kind) return v.toMap().value("key").toString();
        return {};
    }
    static QString releaseKey(DialogRig &rig) { return keyOf(rig, QStringLiteral("release")); }
    /// Zu `buildRelease`: Prüfkette Test und Review, Test bestanden (Tester #3), um eine Ausnahme vom
    /// Review ist gebeten.
    static qtmux::taskbook::TaskRef buildException(DialogRig &rig, qtmux::TaskBookStore &book, const QString &reason)
    {
        using namespace qtmux::hierarchy;
        using qtmux::taskbook::Op;
        using qtmux::roleaccess::Caller;
        Project e = *rig.store.hierarchy().project("e1");
        e.reviewProfiles = {"sicherheit"};
        e.gates = {{GateKind::Test, {}}, {GateKind::Review, "sicherheit"}};
        rig.store.upsertProject(gatehelp::old(e));
        rig.store.setMembership({uid(3), {NodeKind::Project, "e1"}, Role::Tester, {}});
        const auto r = book.assign(rig.store.hierarchy(), Caller::session(uid(1)), uid(2), "Zweiter", {});
        qtmux::taskbook::OpArgs a;
        a.commit = QString::fromLatin1(kCommit);
        a.branch = QStringLiteral("feature/zwei%2");
        a.gate = QStringLiteral("review:sicherheit");
        a.text = reason;
        bool ok = r.ok && book.apply(rig.store.hierarchy(), Caller::session(uid(2)), r.task.ref, Op::Start, {}).ok
                  && book.apply(rig.store.hierarchy(), Caller::session(uid(2)), r.task.ref, Op::Submit, a).ok
                  && book.apply(rig.store.hierarchy(), Caller::session(uid(2)), r.task.ref, Op::RequestException, a).ok;
        a.gate = QStringLiteral("test");
        a.text = QStringLiteral("42 Fälle, keiner rot");
        ok = ok && book.apply(rig.store.hierarchy(), Caller::session(uid(3)), r.task.ref, Op::Verdict, a).ok;
        if (!ok) qFatal("buildException");
        return r.task.ref;
    }
    static QObject *decision(DialogRig &rig) { return rig.root->property("decision").value<QObject *>(); }
    static QString textOf(DialogRig &rig, const char *name)
    {
        QQuickItem *it = rig.item(QString::fromLatin1(name));
        return it && it->isVisible() ? it->property("text").toString() : QString();
    }
    static bool shown(DialogRig &rig, const char *name)
    {
        QQuickItem *it = rig.item(QString::fromLatin1(name));
        return it && it->isVisible();
    }
    /// „Prüfen …“ im Seitenfeld, dann steht der Dialog.
    void review(DialogRig &rig, const QString &key)
    {
        QTRY_VERIFY(rig.item("review-" + key));
        rig.click("review-" + key);
        QTRY_VERIFY(decision(rig)->property("opened").toBool());
        QVERIFY(sceneStill(rig.win));
    }

private slots:
    // Freigeben: Der Dialog zeigt den Commit; ohne Häkchen ist der Hauptknopf gesperrt und ein Klick
    // darauf wirkungslos, mit Häkchen gibt er genau diesen Commit frei.
    void waitingReleaseCanBeGranted()
    {
        setDark(false);
        DialogRig rig(3, false);
        qtmux::TaskBookStore book(rig.dir.filePath(qtmux::TaskBookStore::fileName()));
        buildRelease(rig, book, qtmux::hierarchy::ReleaseRule::HumanOnly);
        const QString key = releaseKey(rig);
        QVERIFY2(!key.isEmpty(), "Positivkontrolle: die Auslieferung wartet auf den Menschen");
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        QTRY_VERIFY(rig.item("commit-" + key));
        QVERIFY(rig.item("commit-" + key)->property("text").toString().contains(QStringLiteral("abcdef012345")));
        review(rig, key);
        QVERIFY2(textOf(rig, "factStateValue").contains(QStringLiteral("abcdef012345")), qPrintable(textOf(rig, "factStateValue")));
        QVERIFY2(textOf(rig, "decisionAgree").contains(QStringLiteral("abcdef012345")), qPrintable(textOf(rig, "decisionAgree")));
        QCOMPARE(textOf(rig, "factShipmentValue"), QStringLiteral("nicht angegeben"));
        QVERIFY(!rig.item("decisionGrant")->isEnabled());
        rig.click("decisionGrant");
        QCOMPARE(releaseKey(rig), key);
        QVERIFY(decision(rig)->property("opened").toBool());
        rig.click("decisionAgree");
        QTRY_VERIFY(rig.item("decisionGrant")->isEnabled());
        QCOMPARE(releaseKey(rig), key);
        rig.click("decisionGrant");
        QTRY_VERIFY(releaseKey(rig).isEmpty());
        QTRY_VERIFY(!decision(rig)->property("visible").toBool());
        QCOMPARE(book.book().tasks().first().state, qtmux::taskbook::State::ReleaseApproved);
        QCOMPARE(book.book().tasks().first().release->commit, QString::fromLatin1(kCommit));
        QTRY_VERIFY(ov(rig)->hasActiveFocus());
    }

    // Abbrechen („Später“ und Esc) entscheidet nichts, der Eintrag bleibt stehen, und beim nächsten
    // Öffnen ist das Häkchen wieder fort.
    void decisionCancelLeavesTheEntry()
    {
        setDark(false);
        DialogRig rig(3, false);
        qtmux::TaskBookStore book(rig.dir.filePath(qtmux::TaskBookStore::fileName()));
        buildRelease(rig, book, qtmux::hierarchy::ReleaseRule::HumanOnly);
        const QString key = releaseKey(rig);
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        for (const bool esc : {false, true}) {
            review(rig, key);
            QVERIFY(!rig.item("decisionAgree")->property("checked").toBool());
            rig.click("decisionAgree");
            QVERIFY(rig.item("decisionAgree")->property("checked").toBool());
            if (esc) QTest::keyClick(rig.win, Qt::Key_Escape);
            else rig.click("decisionLater");
            QTRY_VERIFY(!decision(rig)->property("visible").toBool());
            QCOMPARE(releaseKey(rig), key);
            QCOMPARE(rig.board.laterCount(), 0);
            QVERIFY(rig.item("waiting-" + key));
            QVERIFY(!rig.root->property("closed").toBool());   // Esc traf nur den Dialog
        }
        QCOMPARE(book.book().tasks().first().state, qtmux::taskbook::State::Approved);
    }

    // Kein Standardknopf: Der Fokus startet auf „Später“; Enter löst nur den Knopf mit Fokus aus. Mit
    // Fokus auf dem angehakten Feld geschieht nichts.
    void decisionEnterFollowsTheFocus()
    {
        setDark(false);
        DialogRig rig(3, false);
        qtmux::TaskBookStore book(rig.dir.filePath(qtmux::TaskBookStore::fileName()));
        buildRelease(rig, book, qtmux::hierarchy::ReleaseRule::HumanOnly);
        const QString key = releaseKey(rig);
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        review(rig, key);
        QCOMPARE(rig.win->activeFocusItem(), rig.item("decisionLater"));
        rig.press(Qt::Key_Return);
        QTRY_VERIFY(!decision(rig)->property("visible").toBool());
        QCOMPARE(releaseKey(rig), key);

        review(rig, key);
        rig.item("decisionAgree")->forceActiveFocus(Qt::TabFocusReason);
        rig.press(Qt::Key_Space);
        QTRY_VERIFY(rig.item("decisionGrant")->isEnabled());
        for (const Qt::Key k : {Qt::Key_Return, Qt::Key_Enter}) {
            rig.press(k);
            QCoreApplication::processEvents();
            QVERIFY2(decision(rig)->property("opened").toBool() && releaseKey(rig) == key, "Enter auf dem Feld hat entschieden");
        }
        rig.item("decisionGrant")->forceActiveFocus(Qt::TabFocusReason);
        rig.press(Qt::Key_Return);
        QTRY_VERIFY(releaseKey(rig).isEmpty());
        QCOMPARE(book.book().tasks().first().state, qtmux::taskbook::State::ReleaseApproved);
    }

    // Zweimal nacheinander entschieden: Der Fokus vom vorigen Mal kehrt nicht zurück, sobald ein Knopf
    // wieder frei wird. Sonst entschiede das nächste Enter, obwohl der Fokus anderswo stand.
    void focusOfTheLastDecisionDoesNotReturn_data()
    {
        QTest::addColumn<bool>("grant");
        QTest::newRow("freigeben") << true;
        QTest::newRow("zurueckweisen") << false;
    }
    void focusOfTheLastDecisionDoesNotReturn()
    {
        using qtmux::roleaccess::Caller;
        using qtmux::taskbook::Op;
        QFETCH(bool, grant);
        setDark(false);
        DialogRig rig(3, false);
        qtmux::TaskBookStore book(rig.dir.filePath(qtmux::TaskBookStore::fileName()));
        buildRelease(rig, book, qtmux::hierarchy::ReleaseRule::HumanOnly);
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        const auto submit = [&](const qtmux::taskbook::TaskRef &ref, const char *commit) {
            qtmux::taskbook::OpArgs a;
            a.commit = QString::fromLatin1(commit);
            (void)book.apply(rig.store.hierarchy(), Caller::session(uid(2)), ref, Op::Start, {});
            return book.apply(rig.store.hierarchy(), Caller::session(uid(2)), ref, Op::Submit, a).ok;
        };
        const auto toButton = [&] {
            QTRY_VERIFY(rig.item("review-" + releaseKey(rig)));
            review(rig, releaseKey(rig));
            QTRY_VERIFY(decision(rig)->property("opened").toBool());
            QVERIFY(sceneStill(rig.win));
            if (grant) {
                rig.item("decisionAgree")->forceActiveFocus(Qt::TabFocusReason);
                rig.press(Qt::Key_Space);
            } else rig.click("decisionDecline");
        };
        toButton();
        rig.click(grant ? "decisionGrant" : "decisionSend");
        QTRY_VERIFY(!decision(rig)->property("visible").toBool());

        const auto r = book.assign(rig.store.hierarchy(), Caller::session(uid(1)), uid(2), QStringLiteral("Zweiter"), {});
        QVERIFY(r.ok && submit(r.task.ref, "0123456789ab"));
        QTRY_VERIFY(!releaseKey(rig).isEmpty());
        const QString key = releaseKey(rig);
        toButton();
        const QString home = grant ? QStringLiteral("decisionAgree") : QStringLiteral("decisionNote");
        QTest::qWait(700);   // länger als die Sperrzeit
        QCOMPARE(rig.win->activeFocusItem(), rig.item(home));
        rig.press(Qt::Key_Return);
        QTest::qWait(50);
        QCOMPARE(releaseKey(rig), key);
        QTest::keyClick(rig.win, Qt::Key_Escape);
    }

    // Dasselbe nach Esc mit Fokus auf dem Hauptknopf: Beim nächsten Öffnen steht der Fokus auf „Abbrechen“
    // und bleibt dort, auch wenn die Sperrzeit endet.
    void focusOfAClosedDialogDoesNotReturn_data()
    {
        QTest::addColumn<QString>("which");
        QTest::addColumn<QString>("main");
        QTest::addColumn<QString>("cancel");
        QTest::newRow("beenden") << QStringLiteral("closing") << QStringLiteral("closeTaskWithdraw") << QStringLiteral("closeTaskCancel");
        QTest::newRow("loeschen") << QStringLiteral("deleting") << QStringLiteral("projectDeleteConfirm") << QStringLiteral("projectDeleteCancel");
    }
    void focusOfAClosedDialogDoesNotReturn()
    {
        QFETCH(QString, which);
        QFETCH(QString, main);
        QFETCH(QString, cancel);
        setDark(false);
        DialogRig rig(3, false);
        qtmux::TaskBookStore book(rig.dir.filePath(qtmux::TaskBookStore::fileName()));
        buildRelease(rig, book, qtmux::hierarchy::ReleaseRule::HumanOnly);
        qtmux::HierarchyStore::setInstance(&rig.store);
        qtmux::TaskBookStore::setInstance(&book);
        const auto unset = qScopeGuard([] { qtmux::HierarchyStore::setInstance(nullptr); qtmux::TaskBookStore::setInstance(nullptr); });
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        auto *dlg = rig.root->property(which.toLatin1()).value<QObject *>();
        for (int round = 0; round < 2; ++round) {
            if (which == QLatin1String("closing"))
                QVERIFY(QMetaObject::invokeMethod(dlg, "openFor", Q_ARG(QVariant, QStringLiteral("project:e1")), Q_ARG(QVariant, 1)));
            else QVERIFY(QMetaObject::invokeMethod(dlg, "openFor", Q_ARG(QVariant, QStringLiteral("e1"))));
            QTRY_VERIFY(dlg->property("opened").toBool());
            QTRY_VERIFY(rig.item(main)->isEnabled());
            QCOMPARE(rig.win->activeFocusItem(), rig.item(cancel));
            QVERIFY(!rig.item(main)->hasActiveFocus());
            rig.item(main)->forceActiveFocus(Qt::TabFocusReason);
            QTest::keyClick(rig.win, Qt::Key_Escape);
            QTRY_VERIFY(!dlg->property("visible").toBool());
        }
    }

    // V7: Ein Doppelklick entscheidet nichts. Der zweite Klick auf „Prüfen …“ landet neben dem Dialog
    // und schließt ihn nicht; der zweite auf „Zurückweisen …“ träfe einen Knopf des zweiten Schritts.
    void doubleClickNeverAnswersTheQuestion()
    {
        setDark(false);
        DialogRig rig(3, false);
        qtmux::TaskBookStore book(rig.dir.filePath(qtmux::TaskBookStore::fileName()));
        buildRelease(rig, book, qtmux::hierarchy::ReleaseRule::HumanOnly);
        const QString key = releaseKey(rig);
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        QTRY_VERIFY(rig.item("review-" + key) && rig.item("review-" + key)->width() > 0);
        const QPoint at = centerOf(rig.item("review-" + key));
        review(rig, key);
        QTest::mouseClick(rig.win, Qt::LeftButton, {}, at);
        QCoreApplication::processEvents();
        QVERIFY(decision(rig)->property("opened").toBool());

        QObject *lock = decision(rig)->property("settleLock").value<QObject *>();
        QVERIFY(lock && dialogsSettled(rig.root.data()));
        lock->setProperty("interval", 60000);   // sonst entschiede ein langsamer Rechner
        rig.click("decisionDecline");
        QTRY_VERIFY(shown(rig, "decisionSend") && rig.item("decisionSend")->width() > 0);
        for (const char *b : {"decisionSend", "decisionBack"}) {
            CLICK(rig.win, rig.item(b));
            QCOMPARE(releaseKey(rig), key);
            QVERIFY2(shown(rig, "decisionSend"), b);
        }
        lock->setProperty("interval", 500);   // läuft aus; sofort geklickt, zählte es als Doppelklick mit eben
        // Danach wirkt „Zurück“, und beim zweiten Mal „Zurückweisen“ samt Begründung.
        rig.click("decisionBack");
        QTRY_VERIFY(shown(rig, "decisionGrant"));
        QVERIFY(sceneStill(rig.win));   // die Knopfreihe ordnet sich neu
        rig.click("decisionDecline");
        QTRY_VERIFY(shown(rig, "decisionNote"));
        QTRY_VERIFY(rig.item("decisionNote")->hasActiveFocus());
        typeText(rig.win, "zu frueh");
        rig.press(Qt::Key_Return);   // auch hier kein Standardknopf
        QCoreApplication::processEvents();
        QCOMPARE(releaseKey(rig), key);
        rig.click("decisionSend");
        QTRY_VERIFY(releaseKey(rig).isEmpty());
        const auto &t = book.book().tasks().first();
        QCOMPARE(t.state, qtmux::taskbook::State::Rework);
        QCOMPARE(t.history.last().detail, QStringLiteral("zu frueh"));
    }

    // Was der Dialog zeigt, in beiden Sprachen und Designs: Auftrag, Tore mit Stand und Prüfer,
    // Bittsteller, Begründung. Texte von Programmen bleiben Text.
    static QString gateItem(const char *legacy) { return QStringLiteral("check-") + gatehelp::id("e1", QString::fromLatin1(legacy)); }
    void decisionShowsWhatIsDecided_data()
    {
        QTest::addColumn<bool>("release");
        QTest::addColumn<bool>("english");
        QTest::addColumn<bool>("dark");
        for (const bool r : {false, true})
            for (const bool e : {false, true})
                for (const bool d : {false, true})
                    QTest::addRow("%s-%s-%s", r ? "auslieferung" : "ausnahme", e ? "en" : "de", d ? "dunkel" : "hell") << r << e << d;
    }
    void decisionShowsWhatIsDecided()
    {
        QFETCH(bool, release);
        QFETCH(bool, english);
        QFETCH(bool, dark);
        QTranslator en;
        const auto remove = qScopeGuard([&] { QCoreApplication::removeTranslator(&en); });
        if (english) {
            QVERIFY(en.load(QStringLiteral(QTMUX_EN_QM)));
            QCoreApplication::installTranslator(&en);
        }
        setDark(dark);
        DialogRig rig(3, false);
        qtmux::TaskBookStore book(rig.dir.filePath(qtmux::TaskBookStore::fileName()));
        buildRelease(rig, book, qtmux::hierarchy::ReleaseRule::HumanOnly);
        const QString reason = QStringLiteral("Nur <b>Testdaten</b> geändert.");
        const auto ref = buildException(rig, book, reason);
        static_cast<qtmux::Session *>(rig.sessions.sessionAt(1))->setTitle(QStringLiteral("Lauf %4"));
        const auto idOf = [&](int row) { return static_cast<qtmux::Session *>(rig.sessions.sessionAt(row))->id(); };
        const QString ask = keyOf(rig, "exception");
        if (release) {
            QVERIFY(rig.board.grant(ask).isEmpty());
            qtmux::taskbook::OpArgs a;
            a.shipment = qtmux::taskbook::Shipment{qtmux::taskbook::Shipment::Kind::Push, QStringLiteral("<b>main</b> %1")};
            QVERIFY(book.apply(rig.store.hierarchy(), qtmux::roleaccess::Caller::human(), ref, qtmux::taskbook::Op::DescribeShipment, a).ok);
        }
        QString key = ask;
        if (release) {
            for (const QVariant &v : rig.board.waiting())
                if (v.toMap().value("title").toString() == QLatin1String("Zweiter")) key = v.toMap().value("key").toString();
            QVERIFY2(key != ask, "Positivkontrolle: Der Auftrag wartet jetzt auf die Auslieferung");
        }
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        review(rig, key);
        shoot(rig.win, QStringLiteral("entscheidung-") + QString::fromLatin1(QTest::currentDataTag()));
        const QString label = book.book().find(ref)->label();
        const auto has = [&](const char *name, const QString &want) {
            QVERIFY2(textOf(rig, name).contains(want), qPrintable(QStringLiteral("%1: „%2“ ohne „%3“").arg(QString::fromLatin1(name), textOf(rig, name), want)));
        };
        has("factTaskValue", QStringLiteral("%1 Zweiter · Lauf %4 (#%2) · Eins").replace("%1", label).replace("%2", QString::number(idOf(1))));
        const auto gate = [&](const QString &name) {
            QQuickItem *g = rig.item(name);
            if (!g || !g->isVisible()) return QStringLiteral("(fehlt)");
            QStringList out;
            for (const char *n : {"checkName", "checkState", "checkWho"})
                if (QQuickItem *t = findItem(g, n); t && t->isVisible()) out << t->property("text").toString();
            return out.join(QStringLiteral(" · "));
        };
        const QString test = gate(gateItem("test")), start = QStringLiteral("Test · %2 · Sitzung 3 (#%1) · ").arg(idOf(2)).arg(english ? "passed" : "bestanden");
        QVERIFY2(test.startsWith(start) && test.size() > start.size(), qPrintable(test));      // dahinter die Zeit
        // Die Prüfanweisung klappt auf; ohne eine steht das da.
        QVERIFY(!findItem(rig.item(gateItem("test")), "checkInstructions")->isVisible());
        QVERIFY(QMetaObject::invokeMethod(findItem(rig.item(gateItem("test")), "checkToggle"), "clicked"));
        QTRY_VERIFY(findItem(rig.item(gateItem("test")), "checkInstructions")->isVisible());
        QCOMPARE(findItem(rig.item(gateItem("test")), "checkInstructions")->property("text").toString(),
                 english ? QStringLiteral("No instructions are stored for this verdict.") : QStringLiteral("Zu diesem Urteil ist keine Prüfanweisung gespeichert."));
        QVERIFY(QMetaObject::invokeMethod(findItem(rig.item(gateItem("test")), "checkToggle"), "clicked"));
        QCOMPARE(findItem(rig.item(gateItem("test")), "checkFinding")->property("text").toString(), QStringLiteral("42 Fälle, keiner rot"));
        if (release) {
            const QString by = gate(gateItem("review:sicherheit"));
            QVERIFY2(by.startsWith(QStringLiteral("Review sicherheit · ") + (english ? "skipped · by you, " : "ausgenommen · von Ihnen, ")), qPrintable(by));
            has("factStateValue", english ? "Branch feature/zwei%2 · commit abcdef012345, reviewed " : "Zweig feature/zwei%2 · Commit abcdef012345, geprüft ");
            QCOMPARE(textOf(rig, "factShipmentValue"), QStringLiteral("Push: <b>main</b> %1"));
            QCOMPARE(rig.item("factShipmentValue")->property("textFormat").toInt(), int(Qt::PlainText));
            has("decisionHint", english ? "In “Eins”, only you approve releases. If the state changes" : "In „Eins“ geben nur Sie Auslieferungen frei. Ändert sich der Stand");
            has("decisionAgree", english ? "I approve exactly this state (abcdef012345)." : "Ich gebe genau diesen Stand frei (abcdef012345).");
            QVERIFY(!shown(rig, "decisionWarning") && !shown(rig, "decisionReason") && !shown(rig, "factRequester"));
        } else {
            QCOMPARE(gate(gateItem("review:sicherheit")),
                     QStringLiteral("Review sicherheit · ") + (english ? "open · no checker in the project" : "offen · kein Prüfer im Projekt"));
            has("decisionWarning", (english ? QStringLiteral("Applies to %1 only. The check chain of “Eins” stays unchanged.")
                                            : QStringLiteral("Gilt nur für %1. Die Prüfkette von „Eins“ bleibt unverändert.")).arg(label));
            has("factRequesterValue", QStringLiteral("Lauf %4 (#%2) · ").replace("%2", QString::number(idOf(1))));
            QCOMPARE(textOf(rig, "decisionReason"), reason);
            QCOMPARE(rig.item("decisionReason")->property("textFormat").toInt(), int(Qt::PlainText));
            has("decisionAgree", english ? "grant the exception for " + label + " only." : "erteile die Ausnahme nur für " + label + ".");
            QVERIFY(!shown(rig, "decisionHint") && !shown(rig, "factStateValue"));
        }
        rig.click("decisionDecline");
        QTRY_VERIFY(shown(rig, "decisionNote"));
        QTRY_VERIFY(rig.item("decisionSend")->isEnabled());
        QVERIFY(sceneStill(rig.win));
        has("declineEffect", release ? (english ? "goes back for rework" : "zur Nachbesserung zurück") : (english ? "stays in the check chain" : "bleibt in der Prüfkette"));
        shoot(rig.win, QStringLiteral("entscheidung-") + QString::fromLatin1(QTest::currentDataTag()) + QStringLiteral("-ablehnen"));
        const bool texts = !textOf(rig, "decisionSend").contains(QStringLiteral("undefined"));
        QVERIFY(texts);
    }

    // Projekt löschen: Die Rückfrage nennt die Folgen, Abbrechen und Enter ändern nichts, geänderte Folgen
    // werden neu gezeigt statt gelöscht, und erst dann verschwindet das Projekt samt seinen Aufträgen.
    void projectIsDeletedOnlyAfterAsking_data()
    {
        QTest::addColumn<bool>("english");
        QTest::addColumn<bool>("dark");
        QTest::newRow("de-hell") << false << false;
        QTest::newRow("en-dunkel") << true << true;
    }
    void projectIsDeletedOnlyAfterAsking()
    {
        QFETCH(bool, english);
        QFETCH(bool, dark);
        QTranslator en;
        const auto remove = qScopeGuard([&] { QCoreApplication::removeTranslator(&en); });
        if (english) {
            QVERIFY(en.load(QStringLiteral(QTMUX_EN_QM)));
            QCoreApplication::installTranslator(&en);
        }
        setDark(dark);
        DialogRig rig(3, false);
        qtmux::TaskBookStore book(rig.dir.filePath(qtmux::TaskBookStore::fileName()));
        buildRelease(rig, book, qtmux::hierarchy::ReleaseRule::HumanOnly);
        qtmux::HierarchyStore::setInstance(&rig.store);
        qtmux::TaskBookStore::setInstance(&book);
        const auto unset = qScopeGuard([] { qtmux::HierarchyStore::setInstance(nullptr); qtmux::TaskBookStore::setInstance(nullptr); });
        book.followHierarchy(&rig.store);
        qtmux::hierarchy::Project p = *rig.store.hierarchy().project("e1");
        p.name = QStringLiteral("<b>Eins</b> %1");
        QVERIFY(rig.store.upsertProject(gatehelp::old(p)));
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        auto *dlg = rig.root->property("deleting").value<QObject *>();
        QVERIFY(dlg);

        // Rechtsklick auf die Karte meldet das Projekt; auf einer Sitzungskarte gehört er ihr.
        QQuickItem *card = rig.item("project-e1");
        QVERIFY(card && sceneStill(rig.win));
        const auto menus = [&] { return rig.root->property("projectMenus").value<QVariantList>(); };
        QTest::mouseClick(rig.win, Qt::RightButton, {}, card->mapToScene(QPointF(card->width() / 2, 6)).toPoint());
        QTRY_COMPARE(menus(), QVariantList{QStringLiteral("e1")});
        QVERIFY(!dlg->property("visible").toBool());

        const auto openIt = [&] {
            QVERIFY(QMetaObject::invokeMethod(dlg, "openFor", Q_ARG(QVariant, QStringLiteral("e1"))));
            QTRY_VERIFY(dlg->property("opened").toBool());
            QVERIFY(sceneStill(rig.win));
        };
        openIt();
        const QString text = textOf(rig, "projectDeleteText");
        QVERIFY2(text.contains(QStringLiteral("<b>Eins</b> %1")) && text.contains(QStringLiteral("A-1 „Bauen“")), qPrintable(text));
        QCOMPARE(rig.item("projectDeleteText")->property("textFormat").toInt(), int(Qt::PlainText));
        QCOMPARE(rig.win->activeFocusItem(), rig.item("projectDeleteCancel"));
        shoot(rig.win, QStringLiteral("projekt-loeschen-") + QString::fromLatin1(QTest::currentDataTag()));
        rig.press(Qt::Key_Return);
        QTRY_VERIFY(!dlg->property("visible").toBool());
        QVERIFY(rig.store.hierarchy().project("e1"));
        openIt();
        QTest::keyClick(rig.win, Qt::Key_Escape);
        QTRY_VERIFY(!dlg->property("visible").toBool());
        QVERIFY(rig.store.hierarchy().project("e1"));

        // Ein neuer Auftrag bei offenem Dialog: einmal mit Meldung, einmal ohne (Klick auf den alten Stand).
        openIt();
        const auto assign = [&](const QString &title) {
            QVERIFY(book.assign(rig.store.hierarchy(), qtmux::roleaccess::Caller::session(uid(1)), uid(2), title, {}).ok);
        };
        assign(QStringLiteral("Zweiter"));
        QTRY_VERIFY(textOf(rig, "projectDeleteText").contains(QStringLiteral("Zweiter")));
        QCOMPARE(textOf(rig, "projectDeleteMessage"), english ? QStringLiteral("The consequences have changed. Please review them again.")
                                                             : QStringLiteral("Die Folgen haben sich geändert. Bitte prüfen Sie sie noch einmal."));
        const bool was = rig.board.blockSignals(true);
        assign(QStringLiteral("Dritter"));
        QVERIFY(sceneStill(rig.win));
        rig.click("projectDeleteConfirm");
        rig.board.blockSignals(was);
        QTRY_VERIFY(textOf(rig, "projectDeleteText").contains(QStringLiteral("Dritter")));
        QVERIFY(!textOf(rig, "projectDeleteMessage").isEmpty());
        QVERIFY(rig.store.hierarchy().project("e1"));
        QCOMPARE(rig.win->activeFocusItem(), rig.item("projectDeleteCancel"));

        rig.win->resize(560, 240);
        QVERIFY(sceneStill(rig.win));
        for (const char *n : {"projectDeleteCancel", "projectDeleteConfirm"}) {
            QQuickItem *b = rig.item(QString::fromLatin1(n));
            const QRectF r = b->mapRectToScene(QRectF(0, 0, b->width(), b->height()));
            QVERIFY2(r.top() >= 0 && r.bottom() <= 232 && r.left() >= 8 && r.right() <= 552, n);
        }
        shoot(rig.win, QStringLiteral("projekt-loeschen-niedrig-") + QString::fromLatin1(QTest::currentDataTag()));
        rig.click("projectDeleteConfirm");
        QTRY_VERIFY(!dlg->property("visible").toBool());
        QVERIFY(!rig.store.hierarchy().project("e1"));
        for (const auto &t : book.book().tasks()) QCOMPARE(t.state, qtmux::taskbook::State::Withdrawn);
        QTRY_VERIFY(!rig.item("project-e1"));

        // Gibt es das Projekt nicht mehr, sagt der Dialog das und bietet nichts an.
        openIt();
        QVERIFY(dialogsSettled(rig.root.data()));
        QVERIFY(!rig.item("projectDeleteConfirm")->isEnabled() && !shown(rig, "projectDeleteText"));
        QVERIFY(!textOf(rig, "projectDeleteMessage").isEmpty());
        rig.click("projectDeleteCancel");
        QTRY_VERIFY(!dlg->property("visible").toBool());
    }

    // In der Oberfläche löscht nur ProjectDeleteDialog ein Projekt; die Übersicht hat keinen eigenen Weg,
    // auch nicht für Familien.
    void onlyTheDialogDeletesProjects()
    {
        const QMetaObject &mo = qtmux::RoleOverview::staticMetaObject;
        for (int i = 0; i < mo.methodCount(); ++i) QVERIFY(!mo.method(i).name().startsWith("remove"));
        QStringList callers, dissolvers;
        QDirIterator it(QStringLiteral(QTMUX_SOURCE_DIR "/qml"), {QStringLiteral("*.qml")}, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            QFile f(it.next());
            QVERIFY(f.open(QIODevice::ReadOnly));
            const QByteArray all = f.readAll();
            QVERIFY2(!all.contains("removeFamily("), qPrintable(f.fileName()));
            if (all.contains("dissolveFamily(nodeId")) dissolvers << it.fileName();
            if (all.contains("removeProject")) callers << it.fileName();
        }
        QCOMPARE(callers, QStringList{QStringLiteral("ProjectDeleteDialog.qml")});
        QCOMPARE(dissolvers, callers);
    }

    // Ändert sich ein Tor, während der Dialog offen ist, zeigt er den neuen Stand, sagt es und
    // verlangt das Häkchen neu. Ein neuer Titel einer Sitzung tut das nicht.
    void decisionAsksAgainWhenAGateChanges()
    {
        setDark(false);
        DialogRig rig(3, false);
        qtmux::TaskBookStore book(rig.dir.filePath(qtmux::TaskBookStore::fileName()));
        buildRelease(rig, book, qtmux::hierarchy::ReleaseRule::HumanOnly);
        const auto ref = buildException(rig, book, QStringLiteral("kein Prüfer da"));
        const QString key = keyOf(rig, "exception");
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        review(rig, key);
        rig.click("decisionAgree");
        QTRY_VERIFY(rig.item("decisionGrant")->isEnabled());
        static_cast<qtmux::Session *>(rig.sessions.sessionAt(1))->setTitle(QStringLiteral("anders"));
        emit rig.board.waitingChanged();
        QCoreApplication::processEvents();
        QVERIFY2(rig.item("decisionGrant")->isEnabled() && textOf(rig, "decisionMessage").isEmpty(), "ein Titel nahm das Häkchen zurück");

        qtmux::hierarchy::Project e = *rig.store.hierarchy().project("e1");
        e.gates.removeFirst();   // „Test“ fällt aus der Kette
        QVERIFY(rig.store.upsertProject(gatehelp::old(e)));
        QTRY_VERIFY(!rig.item("decisionGrant")->isEnabled());
        QCOMPARE(textOf(rig, "decisionMessage"), QStringLiteral("Der Stand der Prüfschritte hat sich geändert. Bitte prüfen Sie ihn noch einmal."));
        QTRY_VERIFY(!rig.item(gateItem("test")));
        QCOMPARE(rig.win->activeFocusItem(), rig.item("decisionLater"));
        rig.click("decisionAgree");
        rig.click("decisionGrant");
        QTRY_VERIFY(keyOf(rig, "exception").isEmpty());
        QCOMPARE(book.book().find(ref)->exceptions.first().status, qtmux::taskbook::Exception::Status::Granted);
    }

    // Lehnt das Buch ab, während der Eintrag weiter wartet, zeigt der Dialog den Grund und die Tore, wie sie
    // jetzt sind; er gilt nicht als überholt. Ohne Änderung an den Toren steht nur der Grund da.
    void refusedDecisionShowsTheCurrentGates()
    {
        using namespace qtmux::hierarchy;
        setDark(false);
        DialogRig rig(3, false);
        qtmux::TaskBookStore book(rig.dir.filePath(qtmux::TaskBookStore::fileName()));
        buildRelease(rig, book, ReleaseRule::HumanOnly);
        const QString key = releaseKey(rig);
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        review(rig, key);
        rig.click("decisionAgree");
        QTRY_VERIFY(rig.item("decisionGrant")->isEnabled());
        const bool was = rig.board.blockSignals(true);   // die Meldung kommt nicht an
        Project e = *rig.store.hierarchy().project("e1");
        e.gates = {{GateKind::Test, {}}};
        QVERIFY(rig.store.upsertProject(gatehelp::old(e)));
        rig.click("decisionGrant");
        rig.board.blockSignals(was);
        const QString why = qtmux::taskbook::reasonText(qtmux::taskbook::Reason::GatesOpen);
        QTRY_COMPARE(textOf(rig, "decisionMessage"), why + QStringLiteral(" Der Stand der Prüfschritte hat sich geändert. Bitte prüfen Sie ihn noch einmal."));
        QCOMPARE(releaseKey(rig), key);
        QTRY_VERIFY(shown(rig, "decisionGrant") && shown(rig, "decisionDecline") && rig.item(gateItem("test")));
        QVERIFY(!rig.item("decisionGrant")->isEnabled());
        QCOMPARE(rig.win->activeFocusItem(), rig.item("decisionLater"));
        rig.click("decisionAgree");
        rig.click("decisionGrant");
        QTRY_COMPARE(textOf(rig, "decisionMessage"), why);
        // Der andere Handgriff geht weiter.
        rig.click("decisionDecline");
        rig.click("decisionSend");
        QTRY_VERIFY(!decision(rig)->property("visible").toBool());
        QCOMPARE(book.book().tasks().first().state, qtmux::taskbook::State::Rework);
    }

    // „Auftrag beenden“ zeigt alles frisch, was dasteht: Empfänger fort, Projekt umbenannt. Ein neuer Titel
    // der Sitzung ist keine Änderung. Die getippte Begründung kommt am Auftrag an.
    void closingATaskFollowsWhatItShows_data()
    {
        QTest::addColumn<QString>("what");
        QTest::addColumn<bool>("silent");
        for (const char *w : {"verwaist", "projektname"})
            for (const bool silent : {false, true}) QTest::addRow("%s%s", w, silent ? "-stumm" : "") << QString::fromLatin1(w) << silent;
    }
    void closingATaskFollowsWhatItShows()
    {
        QFETCH(QString, what);
        QFETCH(bool, silent);
        setDark(false);
        DialogRig rig(3, false);
        qtmux::TaskBookStore book(rig.dir.filePath(qtmux::TaskBookStore::fileName()));
        buildRelease(rig, book, qtmux::hierarchy::ReleaseRule::HumanOnly);
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        auto *dlg = rig.root->property("closing").value<QObject *>();
        QVERIFY(QMetaObject::invokeMethod(dlg, "openFor", Q_ARG(QVariant, QStringLiteral("project:e1")), Q_ARG(QVariant, 1)));
        QTRY_VERIFY(dlg->property("opened").toBool());
        static_cast<qtmux::Session *>(rig.sessions.sessionAt(1))->setTitle(QStringLiteral("anders"));
        emit rig.board.waitingChanged();
        QTRY_VERIFY(textOf(rig, "closeTaskState").contains(QStringLiteral("anders")));
        QVERIFY(textOf(rig, "closeTaskMessage").isEmpty());
        QTRY_VERIFY(rig.item("closeTaskWithdraw")->isEnabled());

        const bool was = rig.board.blockSignals(silent);
        if (what == QLatin1String("verwaist")) {
            rig.store.clearMembership(uid(2));
        } else {
            qtmux::hierarchy::Project e = *rig.store.hierarchy().project("e1");
            e.name = QStringLiteral("Umbenannt");
            QVERIFY(rig.store.upsertProject(gatehelp::old(e)));
        }
        if (silent) rig.click("closeTaskWithdraw");
        rig.board.blockSignals(was);
        QTRY_COMPARE(textOf(rig, "closeTaskMessage"), QStringLiteral("Der Auftrag hat sich geändert. Bitte prüfen Sie ihn noch einmal."));
        QVERIFY(textOf(rig, "closeTaskState").contains(what == QLatin1String("verwaist") ? QStringLiteral("niemand führt ihn") : QStringLiteral("Umbenannt")));
        QCOMPARE(book.book().tasks().first().state, qtmux::taskbook::State::Approved);
        QCOMPARE(rig.win->activeFocusItem(), rig.item("closeTaskCancel"));

        rig.item("closeTaskNote")->forceActiveFocus(Qt::TabFocusReason);
        typeText(rig.win, "doppelt vergeben");
        rig.click("closeTaskWithdraw");
        QTRY_VERIFY(!dlg->property("visible").toBool());
        QCOMPARE(book.book().tasks().first().state, qtmux::taskbook::State::Withdrawn);
        QCOMPARE(book.book().tasks().first().history.last().detail, QStringLiteral("doppelt vergeben"));
    }

    // Gehaltenes Enter löst den Hauptknopf nicht aus (nur ein neuer Druck), und ein Klick daneben schließt
    // keinen der drei Dialoge.
    void heldEnterAndAClickBesideDoNothing_data()
    {
        QTest::addColumn<QString>("which");
        QTest::addColumn<QString>("main");
        QTest::newRow("beenden") << QStringLiteral("closing") << QStringLiteral("closeTaskWithdraw");
        QTest::newRow("loeschen") << QStringLiteral("deleting") << QStringLiteral("projectDeleteConfirm");
        QTest::newRow("entscheiden") << QStringLiteral("decision") << QStringLiteral("decisionGrant");
    }
    void heldEnterAndAClickBesideDoNothing()
    {
        QFETCH(QString, which);
        QFETCH(QString, main);
        setDark(false);
        DialogRig rig(3, false);
        qtmux::TaskBookStore book(rig.dir.filePath(qtmux::TaskBookStore::fileName()));
        buildRelease(rig, book, qtmux::hierarchy::ReleaseRule::HumanOnly);
        qtmux::HierarchyStore::setInstance(&rig.store);
        qtmux::TaskBookStore::setInstance(&book);
        const auto unset = qScopeGuard([] { qtmux::HierarchyStore::setInstance(nullptr); qtmux::TaskBookStore::setInstance(nullptr); });
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        auto *dlg = rig.root->property(which.toLatin1()).value<QObject *>();
        if (which == QLatin1String("closing"))
            QVERIFY(QMetaObject::invokeMethod(dlg, "openFor", Q_ARG(QVariant, QStringLiteral("project:e1")), Q_ARG(QVariant, 1)));
        else QVERIFY(QMetaObject::invokeMethod(dlg, "openFor", Q_ARG(QVariant, which == QLatin1String("deleting") ? QStringLiteral("e1") : releaseKey(rig))));
        QTRY_VERIFY(dlg->property("opened").toBool());
        QVERIFY(sceneStill(rig.win));
        QTest::mouseClick(rig.win, Qt::LeftButton, {}, QPoint(6, 6));
        QTest::qWait(50);
        QVERIFY2(dlg->property("opened").toBool(), "ein Klick daneben hat den Dialog geschlossen");

        if (which == QLatin1String("decision")) rig.click("decisionAgree");
        QTRY_VERIFY(rig.item(main)->isEnabled());
        rig.item(main)->forceActiveFocus(Qt::TabFocusReason);
        QTRY_COMPARE(rig.win->activeFocusItem(), rig.item(main));
        const auto before = book.book().tasks().first().state;
        for (int i = 0; i < 5; ++i) qt_handleKeyEvent(rig.win, QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier, QStringLiteral("\r"), true);
        QTest::qWait(50);
        QVERIFY2(dlg->property("opened").toBool(), "gehaltenes Enter hat gehandelt");
        QCOMPARE(book.book().tasks().first().state, before);
        QVERIFY(rig.store.hierarchy().project("e1"));
        QTest::keyRelease(rig.win, Qt::Key_Return);
        rig.press(Qt::Key_Return);
        QTRY_VERIFY(!dlg->property("visible").toBool());
        QVERIFY(!rig.store.hierarchy().project("e1") || book.book().tasks().first().state != before);
    }

    // Jeder Dialog mit einem Knopf, der sich nicht zurücknehmen lässt: Ändert sich bei offenem Dialog, was
    // er zeigt, wirkt ein sofortiger Klick auf diesen Knopf nicht, auch wenn der Knopf eben erst entstand.
    // Dasselbe gilt für den zweiten Klick eines Doppelklicks, dessen erster abgelehnt wurde (`refused`).
    // Danach wirkt er.
    void aRebuiltDialogIsNotArmed_data()
    {
        QTest::addColumn<QString>("which");
        QTest::addColumn<QString>("button");
        QTest::addColumn<bool>("refused");
        const struct { const char *name, *which, *button; } rows[] = {
            {"loeschen", "deleting", "projectDeleteConfirm"}, {"zurueckziehen", "closing", "closeTaskWithdraw"},
            {"ausgeliefert", "closing", "closeTaskReleased"}, {"freigeben", "decision", "decisionGrant"},
            {"haekchen", "decision", "decisionAgree"}, {"zurueckweisen", "decision", "decisionSend"},
            {"familie", "fam", "familyApply"}, {"rolle", "dlg", "applyButton"}};
        for (const auto &r : rows) {
            for (const bool refused : {false, true}) {
                // Das Häkchen lehnt nichts ab, und „Zurückweisen“ scheitert nicht an einem geänderten Tor.
                if (refused && (qstrcmp(r.name, "haekchen") == 0 || qstrcmp(r.name, "zurueckweisen") == 0)) continue;
                QTest::addRow("%s-%s", r.name, refused ? "abgelehnt" : "neu") << QString::fromLatin1(r.which) << QString::fromLatin1(r.button) << refused;
            }
        }
    }
    void aRebuiltDialogIsNotArmed()
    {
        using namespace qtmux::hierarchy;
        QFETCH(QString, which);
        QFETCH(QString, button);
        QFETCH(bool, refused);
        setDark(false);
        DialogRig rig(3, false);
        qtmux::TaskBookStore book(rig.dir.filePath(qtmux::TaskBookStore::fileName()));
        buildRelease(rig, book, ReleaseRule::HumanOnly);
        qtmux::HierarchyStore::setInstance(&rig.store);
        qtmux::TaskBookStore::setInstance(&book);
        const auto unset = qScopeGuard([] { qtmux::HierarchyStore::setInstance(nullptr); qtmux::TaskBookStore::setInstance(nullptr); });
        QVERIFY(rig.store.upsertFamily({QStringLiteral("fam"), QStringLiteral("Werk")}));
        const bool shipped = button == QLatin1String("closeTaskReleased");
        if (shipped && refused) QCOMPARE(rig.board.grant(releaseKey(rig)), QString());
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        auto *dlg = rig.root->property(which.toLatin1()).value<QObject *>();
        QVERIFY(dlg);
        if (which == QLatin1String("deleting"))
            QVERIFY(QMetaObject::invokeMethod(dlg, "openFor", Q_ARG(QVariant, refused ? QStringLiteral("e1") : QStringLiteral("e2"))));
        else if (which == QLatin1String("closing"))
            QVERIFY(QMetaObject::invokeMethod(dlg, "openFor", Q_ARG(QVariant, QStringLiteral("project:e1")), Q_ARG(QVariant, 1)));
        else if (which == QLatin1String("decision"))
            QVERIFY(QMetaObject::invokeMethod(dlg, "openFor", Q_ARG(QVariant, releaseKey(rig))));
        else if (which == QLatin1String("fam"))
            QVERIFY(QMetaObject::invokeMethod(dlg, "openMove", Q_ARG(QVariant, QStringLiteral("e1")), Q_ARG(QVariant, QString()), Q_ARG(QVariant, QStringLiteral("Eins"))));
        else
            QVERIFY(QMetaObject::invokeMethod(dlg, "openFor", Q_ARG(QVariant, uid(3)), Q_ARG(QVariant, QStringLiteral("project")), Q_ARG(QVariant, QStringLiteral("e1")), Q_ARG(QVariant, QStringLiteral("tester"))));
        QTRY_VERIFY(dlg->property("opened").toBool());
        rig.dlg = dlg;   // `item` sucht auch dort
        if (button == QLatin1String("decisionSend")) rig.click("decisionDecline");
        if (button == QLatin1String("decisionGrant")) rig.click("decisionAgree");
        QVERIFY(dialogsSettled(rig.root.data()));
        QVERIFY(sceneStill(rig.win));

        // Was geschehen würde, wirkte der Klick.
        const auto world = [&] {
            const auto &t = book.book().tasks().first();
            const auto p = rig.store.hierarchy().project("e1"), q = rig.store.hierarchy().project("e2");
            return QStringLiteral("%1 %2 %3 %4 %5").arg(int(t.state)).arg(p != nullptr).arg(q != nullptr)
                .arg(p ? p->familyId : QString()).arg(int(rig.roleOf(3)))
                + (button == QLatin1String("decisionAgree") ? QString::number(rig.item(button)->property("checked").toBool()) : QString());
        };
        QObject *lock = dlg->property("settleLock").value<QObject *>();
        QVERIFY(lock);
        lock->setProperty("interval", 60000);   // sonst entschiede ein langsamer Rechner
        const auto change = [&] {
            Project e = *rig.store.hierarchy().project("e1");
            if (which == QLatin1String("deleting")) {
                if (refused) QVERIFY(book.assign(rig.store.hierarchy(), qtmux::roleaccess::Caller::session(uid(1)), uid(2), QStringLiteral("Zweiter"), {}).ok);
                else { Project n; n.id = "e2"; n.name = "Zwei"; n.shortName = "E2"; QVERIFY(rig.store.upsertProject(gatehelp::old(n))); }
            } else if (shipped && !refused) {
                QCOMPARE(rig.board.grant(releaseKey(rig)), QString());
            } else if (which == QLatin1String("decision") && !(refused && button != QLatin1String("decisionGrant"))) {
                e.gates = {{GateKind::Test, {}}};
                QVERIFY(rig.store.upsertProject(gatehelp::old(e)));
            } else if (which == QLatin1String("fam")) {
                if (refused) QVERIFY(rig.store.setMembership({uid(3), {NodeKind::Project, "e1"}, Role::Worker, {}}));
                else QVERIFY(QMetaObject::invokeMethod(dlg, "choose", Q_ARG(QVariant, QStringLiteral("fam"))));
            } else if (which == QLatin1String("dlg")) {
                dlg->setProperty("consequences", QStringLiteral("Eine Folge, die eben noch nicht dastand."));
            } else {
                e.name = QStringLiteral("Umbenannt");
                QVERIFY(rig.store.upsertProject(gatehelp::old(e)));
            }
        };
        const auto hit = [&] {
            QQuickItem *b = rig.item(button);
            QVERIFY2(b && b->isVisible(), qPrintable(button));
            QTest::mouseClick(rig.win, Qt::LeftButton, {}, centerOf(b));
            QCoreApplication::processEvents();
        };
        if (refused) {
            if (which == QLatin1String("fam")) {
                lock->setProperty("interval", 500);
                QVERIFY(QMetaObject::invokeMethod(dlg, "choose", Q_ARG(QVariant, QStringLiteral("fam"))));
                QVERIFY(dialogsSettled(rig.root.data()));
                QVERIFY(sceneStill(rig.win));
                lock->setProperty("interval", 60000);
            }
            const bool was = rig.board.blockSignals(true);   // die Oberfläche erfährt es erst durch die Ablehnung
            if (which == QLatin1String("dlg")) lock->setProperty("interval", 1);   // hier kommt der alte Stand von Hand
            change();
            QVERIFY(dialogsSettled(rig.root.data()));
            lock->setProperty("interval", 60000);
            const QString before = world();
            QVERIFY(rig.item(button)->isEnabled());
            hit();
            rig.board.blockSignals(was);
            QCOMPARE(world(), before);
        } else change();
        if (QTest::currentTestFailed()) return;
        QTRY_VERIFY(rig.item(button)->isVisible());
        QVERIFY(sceneStill(rig.win));
        const QString before = world();
        hit();
        QVERIFY2(dlg->property("visible").toBool(), "der Klick hat den Dialog geschlossen");
        QCOMPARE(world(), before);
        if (button == QLatin1String("decisionSend")) QCOMPARE(rig.win->activeFocusItem(), rig.item("decisionNote"));   // wer tippt, behält das Feld

        lock->setProperty("interval", 500);   // läuft aus; sofort geklickt, zählte es als Doppelklick mit eben
        if (which == QLatin1String("dlg") && !refused) dlg->setProperty("consequences", QString());
        if (button == QLatin1String("decisionGrant")) return;   // offene Tore: Freigeben lehnt der Kern weiter ab
        rig.click(button);
        QTRY_VERIFY(world() != before);
    }

    // Die Sperre hält auf jedem Weg, nicht nur, weil daneben noch etwas anderes sperrt: Der Knopf ist gesperrt,
    // und auch die Funktion dahinter tut nichts (Enter und jeder künftige Aufrufer kommen dort an). Danach
    // geschieht es. Beim Freigeben ist das Häkchen schon gesetzt, sonst verdeckte es die Sperre.
    void theLockHoldsOnItsOwn_data()
    {
        QTest::addColumn<QString>("which");
        QTest::addColumn<QString>("button");
        QTest::addColumn<QString>("call");
        QTest::addColumn<QVariant>("arg");
        QTest::newRow("loeschen") << "deleting" << "projectDeleteConfirm" << "remove" << QVariant();
        QTest::newRow("zurueckziehen") << "closing" << "closeTaskWithdraw" << "act" << QVariant(true);
        QTest::newRow("ausgeliefert") << "closing" << "closeTaskReleased" << "act" << QVariant(false);
        QTest::newRow("freigeben") << "decision" << "decisionGrant" << "decide" << QVariant(true);
        QTest::newRow("zurueckweisen") << "decision" << "decisionSend" << "decide" << QVariant(false);
        QTest::newRow("familie") << "fam" << "familyApply" << "apply" << QVariant();
        QTest::newRow("rolle") << "dlg" << "applyButton" << "apply" << QVariant();
    }
    void theLockHoldsOnItsOwn()
    {
        using namespace qtmux::hierarchy;
        QFETCH(QString, which);
        QFETCH(QString, button);
        QFETCH(QString, call);
        QFETCH(QVariant, arg);
        setDark(false);
        DialogRig rig(3, false);
        qtmux::TaskBookStore book(rig.dir.filePath(qtmux::TaskBookStore::fileName()));
        buildRelease(rig, book, ReleaseRule::HumanOnly);
        qtmux::HierarchyStore::setInstance(&rig.store);
        qtmux::TaskBookStore::setInstance(&book);
        const auto unset = qScopeGuard([] { qtmux::HierarchyStore::setInstance(nullptr); qtmux::TaskBookStore::setInstance(nullptr); });
        QVERIFY(rig.store.upsertFamily({QStringLiteral("fam"), QStringLiteral("Werk")}));
        const QString key = releaseKey(rig);
        if (button == QLatin1String("closeTaskReleased")) QCOMPARE(rig.board.grant(key), QString());
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        auto *dlg = rig.root->property(which.toLatin1()).value<QObject *>();
        QObject *lock = dlg->property("settleLock").value<QObject *>();
        QVERIFY(lock);
        lock->setProperty("interval", 60000);   // sonst entschiede ein langsamer Rechner
        const auto open = [&](const QVariantList &a) {
            const auto v = [&](int i) { return a.value(i); };
            if (a.size() == 1) return QMetaObject::invokeMethod(dlg, "openFor", Q_ARG(QVariant, v(0)));
            if (a.size() == 2) return QMetaObject::invokeMethod(dlg, "openFor", Q_ARG(QVariant, v(0)), Q_ARG(QVariant, v(1)));
            if (a.size() == 3) return QMetaObject::invokeMethod(dlg, "openMove", Q_ARG(QVariant, v(0)), Q_ARG(QVariant, v(1)), Q_ARG(QVariant, v(2)));
            return QMetaObject::invokeMethod(dlg, "openFor", Q_ARG(QVariant, v(0)), Q_ARG(QVariant, v(1)), Q_ARG(QVariant, v(2)), Q_ARG(QVariant, v(3)));
        };
        QVERIFY(open(which == QLatin1String("deleting") ? QVariantList{"e1"} : which == QLatin1String("closing") ? QVariantList{"project:e1", 1}
                   : which == QLatin1String("decision") ? QVariantList{key} : which == QLatin1String("fam") ? QVariantList{"e1", "", "Eins"}
                                                        : QVariantList{uid(3), "project", "e1", "tester"}));
        QTRY_VERIFY(dlg->property("opened").toBool());
        rig.dlg = dlg;
        if (which == QLatin1String("fam")) QVERIFY(QMetaObject::invokeMethod(dlg, "choose", Q_ARG(QVariant, QStringLiteral("fam"))));
        if (button == QLatin1String("decisionSend")) QVERIFY(QMetaObject::invokeMethod(dlg, "startDecline"));
        if (button == QLatin1String("decisionGrant")) rig.item("decisionAgree")->setProperty("checked", true);
        const auto world = [&] {
            const auto *p = rig.store.hierarchy().project("e1");
            return QStringLiteral("%1 %2 %3 %4 %5").arg(int(book.book().tasks().first().state)).arg(p != nullptr)
                .arg(p ? p->familyId : QString()).arg(int(rig.roleOf(3))).arg(releaseKey(rig));
        };
        const auto run = [&] { return arg.isValid() ? QMetaObject::invokeMethod(dlg, call.toLatin1().constData(), Q_ARG(QVariant, arg))
                                                    : QMetaObject::invokeMethod(dlg, call.toLatin1().constData()); };
        const QString before = world();
        QVERIFY(dlg->property("settling").toBool());
        QVERIFY2(rig.item(button)->isVisible() && !rig.item(button)->isEnabled(), "der Knopf ist frei");
        QVERIFY(run());
        QVERIFY2(world() == before && dlg->property("visible").toBool(), "die Funktion hat trotz Sperrzeit gehandelt");
        lock->setProperty("running", false);
        QVERIFY(rig.item(button)->isEnabled());
        QVERIFY(run());
        QVERIFY(world() != before);
    }

    // Beginnt die Sperrzeit, während ein Knopf den Fokus hat: Der gesperrte gibt ihn ab und holt ihn danach
    // nicht zurück, ein freier behält ihn samt Ring.
    void theLockMovesTheFocusOnce()
    {
        setDark(false);
        DialogRig rig(3, false);
        QVERIFY(rig.store.upsertFamily({QStringLiteral("fam"), QStringLiteral("Werk")}));
        qtmux::HierarchyStore::setInstance(&rig.store);
        const auto unset = qScopeGuard([] { qtmux::HierarchyStore::setInstance(nullptr); });
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        rig.dlg = rig.root->property("fam").value<QObject *>();
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "openCreate"));
        QTRY_VERIFY(rig.dlg->property("opened").toBool());
        auto *field = rig.dlg->property("focusTarget").value<QQuickItem *>();
        field->setProperty("text", QStringLiteral("Neu"));
        QVERIFY(dialogsSettled(rig.root.data()));
        rig.item("familyApply")->forceActiveFocus(Qt::TabFocusReason);
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "settle"));
        QCOMPARE(rig.win->activeFocusItem(), field);
        QVERIFY2(!rig.item("familyApply")->hasFocus(), "der gesperrte Knopf hat seinen Fokuswunsch behalten");
        QVERIFY(dialogsSettled(rig.root.data()));
        QCOMPARE(rig.win->activeFocusItem(), field);
        rig.item("familyCancel")->forceActiveFocus(Qt::TabFocusReason);
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "settle"));
        QCOMPARE(rig.win->activeFocusItem(), rig.item("familyCancel"));
        QVERIFY(rig.item("familyCancel")->property("visualFocus").toBool());
    }

    // Wer im zweiten Schritt tippt, tippt weiter, auch wenn sich die Tore ändern oder der Eintrag verfällt:
    // Sonst löste das nächste Leerzeichen „Zurück“ oder „Schließen“ aus. Von einem Knopf geht der Fokus zurück.
    void typingKeepsTheFocus()
    {
        using namespace qtmux::hierarchy;
        setDark(false);
        DialogRig rig(3, false);
        qtmux::TaskBookStore book(rig.dir.filePath(qtmux::TaskBookStore::fileName()));
        buildRelease(rig, book, ReleaseRule::HumanOnly);
        const QString key = releaseKey(rig);
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        QTRY_VERIFY(rig.item("review-" + key) && rig.item("review-" + key)->width() > 0);
        review(rig, key);
        QObject *dlg = decision(rig);
        QVERIFY(dialogsSettled(rig.root.data()));
        QVERIFY(QMetaObject::invokeMethod(dlg, "startDecline"));
        QTRY_VERIFY(rig.item("decisionNote")->hasActiveFocus());
        typeText(rig.win, "noch");
        const auto gates = [&](QList<Gate> g) { Project e = *rig.store.hierarchy().project("e1"); e.gates = g; return rig.store.upsertProject(gatehelp::old(e)); };
        QVERIFY(gates({{GateKind::Test, {}}}));
        QTRY_VERIFY(!dlg->property("message").toString().isEmpty());
        QCOMPARE(rig.win->activeFocusItem(), rig.item("decisionNote"));
        QVERIFY(dlg->property("settling").toBool() || rig.item("decisionSend")->isEnabled());
        QVERIFY(dialogsSettled(rig.root.data()));
        typeText(rig.win, " nicht");
        QCOMPARE(rig.item("decisionNote")->property("text").toString(), QStringLiteral("noch nicht"));
        QVERIFY(dlg->property("declining").toBool());

        rig.item("decisionSend")->forceActiveFocus(Qt::TabFocusReason);
        QVERIFY(gates({}));
        QTRY_COMPARE(rig.win->activeFocusItem(), rig.item("decisionBack"));

        rig.item("decisionNote")->forceActiveFocus(Qt::TabFocusReason);
        QCOMPARE(rig.board.decline(key, {}), QString());   // anderswo entschieden
        QTRY_VERIFY(dlg->property("lapsed").toBool());
        QCOMPARE(rig.win->activeFocusItem(), rig.item("decisionNote"));
        QVERIFY(dialogsSettled(rig.root.data()));
        typeText(rig.win, " x");
        QCOMPARE(rig.item("decisionNote")->property("text").toString(), QStringLiteral("noch nicht"));   // nur noch lesbar
        QVERIFY(dlg->property("visible").toBool());
    }

    // Dasselbe im Dialog „Auftrag beenden“: Wer die Begründung tippt, tippt weiter, die Sperre gilt trotzdem.
    void typingAReasonKeepsTheFocus()
    {
        setDark(false);
        DialogRig rig(3, false);
        qtmux::TaskBookStore book(rig.dir.filePath(qtmux::TaskBookStore::fileName()));
        buildRelease(rig, book, qtmux::hierarchy::ReleaseRule::HumanOnly);
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        rig.dlg = rig.root->property("closing").value<QObject *>();
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "openFor", Q_ARG(QVariant, QStringLiteral("project:e1")), Q_ARG(QVariant, 1)));
        QTRY_VERIFY(rig.dlg->property("opened").toBool());
        QVERIFY(dialogsSettled(rig.root.data()));
        rig.dlg->property("settleLock").value<QObject *>()->setProperty("interval", 60000);
        QQuickItem *note = rig.item("closeTaskNote");
        note->forceActiveFocus(Qt::TabFocusReason);
        typeText(rig.win, "nicht");
        QVERIFY(!rig.dlg->property("settling").toBool());
        rig.store.clearMembership(uid(2));   // niemand führt ihn mehr
        QTRY_VERIFY(!textOf(rig, "closeTaskMessage").isEmpty());
        QCOMPARE(rig.win->activeFocusItem(), note);
        QVERIFY(rig.dlg->property("settling").toBool() && !rig.item("closeTaskWithdraw")->isEnabled());
        typeText(rig.win, " mehr");
        QCOMPARE(note->property("text").toString(), QStringLiteral("nicht mehr"));
        QVERIFY(rig.dlg->property("visible").toBool());

        QCOMPARE(rig.board.withdraw(rig.dlg->property("info").toMap().value("key").toString(), {}), QString());   // anderswo beendet
        QTRY_VERIFY(rig.dlg->property("gone").toBool());
        QCOMPARE(rig.win->activeFocusItem(), note);
        typeText(rig.win, " x");
        QCOMPARE(note->property("text").toString(), QStringLiteral("nicht mehr"));
        QVERIFY(rig.dlg->property("visible").toBool());
    }

    // Die Sperrzeit, wie das Produkt sie vorgibt: Während sie läuft, wirkt der Klick nicht; sie endet von
    // selbst, und dann wirkt er. Der einzige Fall, der die halbe Sekunde wirklich abwartet.
    void theLockEndsOnItsOwn()
    {
        setDark(false);
        DialogRig rig(3, false);
        qtmux::TaskBookStore book(rig.dir.filePath(qtmux::TaskBookStore::fileName()));
        buildRelease(rig, book, qtmux::hierarchy::ReleaseRule::HumanOnly);
        qtmux::HierarchyStore::setInstance(&rig.store);
        qtmux::TaskBookStore::setInstance(&book);
        const auto unset = qScopeGuard([] { qtmux::HierarchyStore::setInstance(nullptr); qtmux::TaskBookStore::setInstance(nullptr); });
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        rig.dlg = rig.root->property("deleting").value<QObject *>();
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "openFor", Q_ARG(QVariant, QStringLiteral("e1"))));
        QTRY_VERIFY(rig.dlg->property("opened").toBool());
        QVERIFY(sceneStill(rig.win));
        const auto click = [&] { QTest::mouseClick(rig.win, Qt::LeftButton, {}, centerOf(rig.item("projectDeleteConfirm"))); };
        QVERIFY(rig.dlg->property("settleLock").value<QObject *>()->property("interval").toInt() >= 500);
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "settle"));   // sonst entschiede das Tempo des Rechners
        QElapsedTimer since;
        since.start();
        click();
        QVERIFY(rig.store.hierarchy().project("e1") && rig.dlg->property("visible").toBool());
        QTRY_VERIFY(!rig.dlg->property("settling").toBool());
        QVERIFY2(since.elapsed() >= 450, qPrintable(QString::number(since.elapsed())));
        click();
        QTRY_VERIFY(!rig.store.hierarchy().project("e1"));
    }

    // Enter während der Sperrzeit: Der Baustein selbst lässt es nicht durch, auch wenn ein Dialog die Prüfung
    // vergisst. „Abbrechen“ mit Fokusring gilt sofort.
    void enterWaitsForTheLock()
    {
        setDark(false);
        DialogRig rig(3, false);
        QVERIFY(rig.store.upsertFamily({QStringLiteral("fam"), QStringLiteral("Werk")}));
        qtmux::HierarchyStore::setInstance(&rig.store);
        const auto unset = qScopeGuard([] { qtmux::HierarchyStore::setInstance(nullptr); });
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        rig.dlg = rig.root->property("fam").value<QObject *>();
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "openCreate"));
        QTRY_VERIFY(rig.dlg->property("opened").toBool());
        QVERIFY(dialogsSettled(rig.root.data()));
        QSignalSpy enter(rig.dlg, SIGNAL(enterPressed()));
        rig.dlg->property("settleLock").value<QObject *>()->setProperty("interval", 60000);
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "settle"));
        rig.dlg->property("focusTarget").value<QQuickItem *>()->forceActiveFocus(Qt::TabFocusReason);
        QTest::keyClick(rig.win, Qt::Key_Return);
        QCOMPARE(enter.count(), 0);
        rig.item("familyCancel")->forceActiveFocus(Qt::TabFocusReason);
        QTest::keyClick(rig.win, Qt::Key_Return);
        QCOMPARE(enter.count(), 1);
        QTRY_VERIFY(!rig.dlg->property("visible").toBool());
    }

    // Ändert sich die Auswahl der Rollen von außen, während man mit den Pfeiltasten wählt, bleibt der Fokus bei
    // den Rollen; der nächste Pfeil ändert die Rolle, nicht das Projekt.
    void arrowKeysStayWithTheRoles()
    {
        using namespace qtmux::hierarchy;
        setDark(false);
        DialogRig rig(3, false);
        qtmux::TaskBookStore book(rig.dir.filePath(qtmux::TaskBookStore::fileName()));
        buildRelease(rig, book, ReleaseRule::HumanOnly);
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "openFor", Q_ARG(QVariant, uid(3)), Q_ARG(QVariant, QStringLiteral("project")),
                                          Q_ARG(QVariant, QStringLiteral("e1")), Q_ARG(QVariant, QStringLiteral("tester"))));
        QTRY_VERIFY(rig.dlg->property("opened").toBool());
        QVERIFY(dialogsSettled(rig.root.data()));
        rig.item("role-tester")->forceActiveFocus(Qt::TabFocusReason);
        const QPointer<QQuickItem> old = rig.item("role-tester");
        QVERIFY(rig.store.clearMembership(uid(1)));
        QTRY_VERIFY(rig.item("role-tester") != old);   // die Zeilen sind neu
        QCoreApplication::processEvents();
        QCOMPARE(rig.win->activeFocusItem(), rig.item("role-tester"));
        QTest::keyClick(rig.win, Qt::Key_Up);
        QVERIFY(rig.dlg->property("role").toString() != QLatin1String("tester"));
        QCOMPARE(rig.dlg->property("nodeId").toString(), QStringLiteral("e1"));
    }

    // Eigener Klick VOR der Meldung der Übersicht: Er rechnet den fremden Stand schon ein. Gesperrt wird trotzdem.
    void anOwnClickDoesNotHideAChangeFromOutside()
    {
        using namespace qtmux::hierarchy;
        setDark(false);
        DialogRig rig(3, false);
        qtmux::TaskBookStore book(rig.dir.filePath(qtmux::TaskBookStore::fileName()));
        buildRelease(rig, book, ReleaseRule::HumanOnly);
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "openFor", Q_ARG(QVariant, uid(3)), Q_ARG(QVariant, QStringLiteral("project")),
                                          Q_ARG(QVariant, QStringLiteral("e1")), Q_ARG(QVariant, QStringLiteral("worker"))));
        QTRY_VERIFY(rig.dlg->property("opened").toBool());
        QVERIFY(dialogsSettled(rig.root.data()));
        rig.dlg->property("settleLock").value<QObject *>()->setProperty("interval", 60000);
        rig.dlg->setProperty("role", QStringLiteral("tester"));
        QVERIFY(!rig.dlg->property("settling").toBool());   // die eigene Wahl sperrt nicht
        QVERIFY(rig.store.clearMembership(uid(1)));
        QVERIFY(!rig.dlg->property("settling").toBool());   // Positivkontrolle: die Meldung kommt erst später
        rig.dlg->setProperty("role", QStringLiteral("worker"));
        QVERIFY(rig.dlg->property("settling").toBool());
    }

    // Was eine Rolle darf und welche erlaubt sind, ändert sich von außen: Der Klick, der dem alten Bild galt,
    // wirkt nicht. Die eigene Wahl sperrt dagegen nicht.
    void whatARoleMayDoIsPartOfThePicture()
    {
        using namespace qtmux::hierarchy;
        setDark(false);
        DialogRig rig(3, false);
        qtmux::TaskBookStore book(rig.dir.filePath(qtmux::TaskBookStore::fileName()));
        buildRelease(rig, book, ReleaseRule::HumanOnly);
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "openFor", Q_ARG(QVariant, uid(3)), Q_ARG(QVariant, QStringLiteral("project")),
                                          Q_ARG(QVariant, QStringLiteral("e1")), Q_ARG(QVariant, QStringLiteral("coordinator"))));
        QTRY_VERIFY(rig.dlg->property("opened").toBool());
        QVERIFY(dialogsSettled(rig.root.data()));
        QVERIFY(!rig.item("applyButton")->isEnabled());   // der Platz ist besetzt
        rig.dlg->property("settleLock").value<QObject *>()->setProperty("interval", 60000);
        QVERIFY(rig.store.clearMembership(uid(1)));
        QTRY_VERIFY(rig.dlg->property("canApply").toBool());
        QVERIFY(!rig.item("applyButton")->isEnabled());
        QTest::mouseClick(rig.win, Qt::LeftButton, {}, centerOf(rig.item("applyButton")));
        QVERIFY(rig.roleOf(3) != Role::Coordinator);
        rig.dlg->property("settleLock").value<QObject *>()->setProperty("interval", 500);
        QVERIFY(dialogsSettled(rig.root.data()));
        rig.dlg->setProperty("role", QStringLiteral("tester"));
        QVERIFY(!rig.dlg->property("settling").toBool());
        rig.dlg->setProperty("role", QStringLiteral("coordinator"));
        rig.click("applyButton");
        QTRY_COMPARE(rig.roleOf(3), Role::Coordinator);
    }

    // Den Titel der vorgesetzten Sitzung setzt ihr Programm laufend. Er steht im Dialog, beim Worker in zwei
    // Zeilen, sonst in einer; „Übernehmen“ bleibt dabei frei, auch während die Maustaste gedrückt ist.
    void aNewTitleAboveLeavesTheButtonFree_data()
    {
        QTest::addColumn<QString>("role");
        QTest::addColumn<int>("lines");
        QTest::newRow("Worker") << QStringLiteral("worker") << 2;
        QTest::newRow("Reviewer") << QStringLiteral("reviewer") << 1;
        QTest::newRow("Tester") << QStringLiteral("tester") << 1;
    }
    void aNewTitleAboveLeavesTheButtonFree()
    {
        QFETCH(QString, role);
        QFETCH(int, lines);
        setDark(false);
        DialogRig rig;
        QVERIFY2(openDialog(rig, uid(3) + "|project|alpha|" + role), qPrintable(m_why));
        QVERIFY(dialogsSettled(rig.root.data()));
        QVERIFY(sceneStill(rig.win));
        QVERIFY(rig.item("applyButton")->isEnabled());
        rig.dlg->property("settleLock").value<QObject *>()->setProperty("interval", 60000);
        QSignalSpy settling(rig.dlg, SIGNAL(settlingChanged()));
        QSignalSpy enabled(rig.item("applyButton"), SIGNAL(enabledChanged()));
        QVERIFY(settling.isValid() && enabled.isValid());
        auto *above = static_cast<qtmux::Session *>(rig.sessions.sessionAt(0));
        // In wie vielen Zeilen des Dialogs steht dieser Text?
        const auto shown = [&](const QString &title) {
            int n = 0;
            const std::function<void(QQuickItem *)> walk = [&](QQuickItem *i) {
                if (i->objectName() == QLatin1String("capLine") && i->property("text").toString().contains(title)) ++n;
                for (QQuickItem *c : i->childItems()) walk(c);
            };
            walk(rig.item("capabilities"));
            return n;
        };
        for (const QString &title : {QStringLiteral("✳ Bauen"), QStringLiteral("· Bauen"), QStringLiteral("✳ Bauen"), QStringLiteral("Prüfen")}) {
            above->setTitle(title);
            QTRY_COMPARE(shown(title), lines);   // Positivkontrolle: der neue Name ist angekommen
            QVERIFY(rig.item("applyButton")->isEnabled());
        }
        QVERIFY(sceneStill(rig.win));
        const QPoint at = centerOf(rig.item("applyButton"));
        QTest::mousePress(rig.win, Qt::LeftButton, {}, at);
        above->setTitle(QStringLiteral("Packen"));
        QTRY_COMPARE(shown(QStringLiteral("Packen")), lines);
        QCOMPARE(settling.count(), 0);
        QCOMPARE(enabled.count(), 0);
        QTest::mouseRelease(rig.win, Qt::LeftButton, {}, at);
        QTRY_COMPARE(qtmux::hierarchy::roleKey(rig.roleOf(3)), role);
    }

    // Eine andere vorgesetzte Sitzung ist eine echte Änderung, auch wenn sie genauso heißt. Der Platz liegt an der
    // Familie: Das Rollenangebot am Projekt bleibt dabei gleich, die Sperre kommt allein aus dieser Kennung.
    void anotherSessionAboveLocksEvenWithTheSameTitle()
    {
        using namespace qtmux::hierarchy;
        setDark(false);
        DialogRig rig(3, false);
        QVERIFY(rig.store.upsertFamily({QStringLiteral("fam"), QStringLiteral("Familie")}));
        Project p;
        p.id = "e1"; p.name = "Eins"; p.shortName = "E1"; p.familyId = "fam";
        QVERIFY(rig.store.upsertProject(gatehelp::old(p)));
        QVERIFY(rig.store.setMembership({uid(1), {NodeKind::Family, "fam"}, Role::MetaCoordinator, {}}));
        for (int row : {0, 1}) static_cast<qtmux::Session *>(rig.sessions.sessionAt(row))->setTitle(QStringLiteral("Leitung"));
        QVERIFY2(openDialog(rig, uid(3) + "|project|e1|coordinator"), qPrintable(m_why));
        QVERIFY(dialogsSettled(rig.root.data()));
        QVERIFY(rig.item("applyButton")->isEnabled());
        rig.dlg->property("settleLock").value<QObject *>()->setProperty("interval", 60000);
        const auto offered = [&] { return QJsonDocument::fromVariant(rig.view.roleOptions(uid(3), "project", "e1")).toJson(); };
        const QByteArray before = offered();
        QVERIFY(rig.store.clearMembership(uid(1)));
        QVERIFY(rig.store.setMembership({uid(2), {NodeKind::Family, "fam"}, Role::MetaCoordinator, {}}));
        QCOMPARE(offered(), before);
        QTRY_VERIFY(rig.dlg->property("settling").toBool());
        QVERIFY(!rig.item("applyButton")->isEnabled());
    }

    // Auch ein Knopf, der nur den Platz wechselt, liegt plötzlich unter dem Zeiger: Bricht die Reihe anders um
    // oder wechselt die Sprache, beginnt die Sperrzeit.
    void movedButtonsAreNotArmed()
    {
        setDark(false);
        DialogRig rig(3, false);
        qtmux::TaskBookStore book(rig.dir.filePath(qtmux::TaskBookStore::fileName()));
        buildRelease(rig, book, qtmux::hierarchy::ReleaseRule::HumanOnly);
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        auto *dlg = rig.root->property("deleting").value<QObject *>();
        qtmux::HierarchyStore::setInstance(&rig.store);
        qtmux::TaskBookStore::setInstance(&book);
        const auto unset = qScopeGuard([] { qtmux::HierarchyStore::setInstance(nullptr); qtmux::TaskBookStore::setInstance(nullptr); });
        QVERIFY(QMetaObject::invokeMethod(dlg, "openFor", Q_ARG(QVariant, QStringLiteral("e1"))));
        QTRY_VERIFY(dlg->property("opened").toBool());
        QVERIFY(sceneStill(rig.win));
        QVERIFY(dialogsSettled(rig.root.data()));
        dlg->property("settleLock").value<QObject *>()->setProperty("interval", 60000);
        const auto top = [&](const char *n) { return rig.item(QString::fromLatin1(n))->y(); };
        QCOMPARE(top("projectDeleteConfirm"), top("projectDeleteCancel"));
        rig.win->resize(1100, 820);   // schmaler, aber in der Reihe rückt nichts
        QVERIFY(sceneStill(rig.win));
        QVERIFY(!dlg->property("settling").toBool());
        rig.win->resize(240, 820);
        QTRY_VERIFY(top("projectDeleteConfirm") != top("projectDeleteCancel"));
        QTRY_VERIFY(dlg->property("settling").toBool());
        QVERIFY(!rig.item("projectDeleteConfirm")->isEnabled());

        dlg->property("settleLock").value<QObject *>()->setProperty("running", false);
        QTranslator en;
        QVERIFY(en.load(QStringLiteral(QTMUX_EN_QM)));
        QVERIFY(QCoreApplication::installTranslator(&en));
        const auto back = qScopeGuard([&] { QCoreApplication::removeTranslator(&en); });
        rig.engine.retranslate();
        QVERIFY(dlg->property("settling").toBool());
    }

    // Erscheint „Ausgeliefert melden“ oder geht „Projekt löschen“ auf, bleiben die übrigen Knöpfe, wo sie sind,
    // und an der Stelle des neuen stand keiner mit anderer Wirkung. Auch, wenn die Reihe umbricht: Mit breiten
    // Zeichen tut sie das schon im großen Fenster.
    void buttonsKeepTheirPlace_data()
    {
        QTest::addColumn<int>("width");
        QTest::newRow("breit") << 0;
        QTest::newRow("umbrochen") << 280;
        QTest::newRow("jeder-in-eigener-zeile") << 200;
    }
    void buttonsKeepTheirPlace()
    {
        QFETCH(int, width);
        setDark(false);
        DialogRig rig(3, false);
        qtmux::TaskBookStore book(rig.dir.filePath(qtmux::TaskBookStore::fileName()));
        buildRelease(rig, book, qtmux::hierarchy::ReleaseRule::HumanOnly);
        qtmux::HierarchyStore::setInstance(&rig.store);
        qtmux::TaskBookStore::setInstance(&book);
        const auto unset = qScopeGuard([] { qtmux::HierarchyStore::setInstance(nullptr); qtmux::TaskBookStore::setInstance(nullptr); });
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        if (width > 0) rig.win->resize(width, 820);
        const auto inRow = [&](const char *n) { QQuickItem *b = rig.item(QString::fromLatin1(n)); return QRectF(b->x(), b->y(), b->width(), b->height()); };
        const auto span = [&](const char *n) { QQuickItem *b = rig.item(QString::fromLatin1(n)); return b->mapRectToScene(QRectF(0, 0, b->width(), b->height())); };
        auto *closing = rig.root->property("closing").value<QObject *>();
        QVERIFY(QMetaObject::invokeMethod(closing, "openFor", Q_ARG(QVariant, QStringLiteral("project:e1")), Q_ARG(QVariant, 1)));
        QTRY_VERIFY(closing->property("opened").toBool());
        QVERIFY(sceneStill(rig.win));
        QVERIFY(!shown(rig, "closeTaskReleased"));
        const QRectF withdraw = inRow("closeTaskWithdraw"), cancel = inRow("closeTaskCancel");
        const qreal rowHeight = rig.item("closeTaskCancel")->parentItem()->height();
        QCOMPARE(rig.board.grant(releaseKey(rig)), QString());
        QTRY_VERIFY(shown(rig, "closeTaskReleased"));
        QVERIFY(sceneStill(rig.win));
        // In der Reihe gemessen: Die Meldung darüber darf den Dialog höher machen, die Reihe selbst wächst nicht.
        QCOMPARE(inRow("closeTaskWithdraw"), withdraw);
        QCOMPARE(inRow("closeTaskCancel"), cancel);
        QCOMPARE(rig.item("closeTaskCancel")->parentItem()->height(), rowHeight);
        const QRectF released = inRow("closeTaskReleased");
        QVERIFY(!released.intersects(withdraw) && !released.intersects(cancel));
        if (width > 0) QVERIFY2(released.top() > withdraw.top(), "die Reihe bricht hier gar nicht um");
        QTest::keyClick(rig.win, Qt::Key_Escape);
        QTRY_VERIFY(!closing->property("visible").toBool());

        auto *deleting = rig.root->property("deleting").value<QObject *>();
        QVERIFY(QMetaObject::invokeMethod(deleting, "openFor", Q_ARG(QVariant, QStringLiteral("e2"))));
        QTRY_VERIFY(deleting->property("opened").toBool());
        QVERIFY(sceneStill(rig.win));
        const qreal right = span("projectDeleteCancel").right();
        QVERIFY(dialogsSettled(rig.root.data()));
        QVERIFY(!rig.item("projectDeleteConfirm")->isEnabled());
        qtmux::hierarchy::Project n;
        n.id = "e2"; n.name = "Zwei"; n.shortName = "E2";
        QVERIFY(rig.store.upsertProject(gatehelp::old(n)));
        QTRY_VERIFY(rig.item("projectDeleteConfirm")->isEnabled());
        QVERIFY(sceneStill(rig.win));
        QCOMPARE(span("projectDeleteCancel").right(), right);
    }

    // Gehaltenes Enter in „Rolle und Zugehörigkeit“ und „Familie des Projekts“: Nach einem neuen Stand führt
    // keine Wiederholung ihn aus, auch nicht nach der Sperrzeit; ein neuer Druck tut es.
    void heldEnterNeverAppliesANewPlan_data()
    {
        QTest::addColumn<bool>("family");
        QTest::newRow("rolle") << false;
        QTest::newRow("familie") << true;
    }
    void heldEnterNeverAppliesANewPlan()
    {
        using namespace qtmux::hierarchy;
        QFETCH(bool, family);
        setDark(false);
        DialogRig rig(3, false);
        qtmux::TaskBookStore book(rig.dir.filePath(qtmux::TaskBookStore::fileName()));
        buildRelease(rig, book, ReleaseRule::HumanOnly);
        qtmux::HierarchyStore::setInstance(&rig.store);
        qtmux::TaskBookStore::setInstance(&book);
        const auto unset = qScopeGuard([] { qtmux::HierarchyStore::setInstance(nullptr); qtmux::TaskBookStore::setInstance(nullptr); });
        QVERIFY(rig.store.upsertFamily({QStringLiteral("fam"), QStringLiteral("Werk")}));
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        if (family) rig.dlg = rig.root->property("fam").value<QObject *>();
        if (family) QVERIFY(QMetaObject::invokeMethod(rig.dlg, "openMove", Q_ARG(QVariant, QStringLiteral("e1")), Q_ARG(QVariant, QString()), Q_ARG(QVariant, QStringLiteral("Eins"))));
        else QVERIFY(QMetaObject::invokeMethod(rig.dlg, "openFor", Q_ARG(QVariant, uid(3)), Q_ARG(QVariant, QStringLiteral("project")), Q_ARG(QVariant, QStringLiteral("e1")), Q_ARG(QVariant, QStringLiteral("tester"))));
        QTRY_VERIFY(rig.dlg->property("opened").toBool());
        if (family) QVERIFY(QMetaObject::invokeMethod(rig.dlg, "choose", Q_ARG(QVariant, QStringLiteral("fam"))));
        QVERIFY(dialogsSettled(rig.root.data()));
        const auto done = [&] { return family ? rig.store.hierarchy().project("e1")->familyId == QLatin1String("fam") : rig.roleOf(3) == Role::Tester; };
        if (family) QVERIFY(rig.store.setMembership({uid(3), {NodeKind::Project, "e1"}, Role::Worker, {}}));
        else rig.dlg->setProperty("consequences", QStringLiteral("veraltet"));
        QVERIFY(dialogsSettled(rig.root.data()));
        const auto press = [&](bool repeat) { qt_handleKeyEvent(rig.win, QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier, QStringLiteral("\r"), repeat); };
        press(false);
        for (int i = 0; i < 5; ++i) press(true);
        QVERIFY(!done());
        QVERIFY(dialogsSettled(rig.root.data()));
        for (int i = 0; i < 5; ++i) press(true);
        QTest::qWait(50);
        QVERIFY2(!done() && rig.dlg->property("visible").toBool(), "eine Wiederholung hat den neuen Stand ausgeführt");
        QTest::keyRelease(rig.win, Qt::Key_Return);
        rig.press(Qt::Key_Return);
        QTRY_VERIFY(done());
    }

    // Der Grund des Kerns geht nicht verloren, wenn sich zugleich der Stand geändert hat: erst der Grund, dann
    // der Satz des Dialogs. Mit einer Attrappe, damit beides sicher zusammenfällt.
    void theReasonStaysWithTheChange()
    {
        setDark(false);
        QQmlEngine engine;
        QString err;
        QScopedPointer<QObject> root(create(engine,
            "import QtQuick\nimport QTmux\n"
            "Window { width: 560; height: 600; visible: true\n"
            "  property alias closing: c\n  property alias decision: d\n"
            "  QtObject { id: mock\n"
            "    signal waitingChanged()\n    property bool moved: false\n"
            "    function closeDetails(n, i) { return { ok: true, key: 'k', taskId: 'A-1', title: moved ? 'Neu' : 'Alt', place: 'P', recipient: '', recipientId: -1, commit: '', canReport: false } }\n"
            "    function withdraw(k, t) { moved = true; return 'Grund des Kerns.' }\n"
            "    function details(k) { return moved ? { ok: false } : { ok: true, kind: 'release', commit: 'abc', gates: [], taskId: 'A-1', title: 'T', recipient: '', recipientId: -1 } }\n"
            "    function decline(k, t) { moved = true; return 'Grund des Kerns.' } }\n"
            "  TaskCloseDialog { id: c; board: mock; stageText: (x) => '' }\n"
            "  TaskDecisionDialog { id: d; board: mock } }\n", &err));
        QVERIFY2(root, qPrintable(err));
        auto *win = qobject_cast<QQuickWindow *>(root.data());
        QVERIFY(QTest::qWaitForWindowExposed(win));
        QObject *closing = root->property("closing").value<QObject *>(), *decide = root->property("decision").value<QObject *>();
        QVERIFY(QMetaObject::invokeMethod(closing, "openFor", Q_ARG(QVariant, QStringLiteral("n")), Q_ARG(QVariant, 1)));
        QTRY_VERIFY(closing->property("opened").toBool());
        QVERIFY(dialogsSettled(root.data()));
        QVERIFY(QMetaObject::invokeMethod(closing, "act", Q_ARG(QVariant, true)));
        QCOMPARE(closing->property("message").toString(), QStringLiteral("Grund des Kerns. Der Auftrag hat sich geändert. Bitte prüfen Sie ihn noch einmal."));
        QMetaObject::invokeMethod(closing, "close");
        QTRY_VERIFY(!closing->property("visible").toBool());
        for (QObject *o : root->findChildren<QObject *>()) if (o->property("moved").isValid()) o->setProperty("moved", false);
        QVERIFY(QMetaObject::invokeMethod(decide, "openFor", Q_ARG(QVariant, QStringLiteral("k"))));
        QTRY_VERIFY(decide->property("opened").toBool());
        QVERIFY(QMetaObject::invokeMethod(decide, "startDecline"));
        QVERIFY(dialogsSettled(root.data()));
        QVERIFY(QMetaObject::invokeMethod(decide, "decide", Q_ARG(QVariant, false)));
        QCOMPARE(decide->property("message").toString(), QStringLiteral("Grund des Kerns. Dieser Eintrag wartet nicht mehr auf Sie."));
        QVERIFY(decide->property("lapsed").toBool());
    }

    // Schmales Fenster und sehr breite Zeichen: Kein Knopftext ist gekürzt, zwei Knöpfe einer Zeile sind also
    // nie gleich zu lesen („Zurück…“ neben „Zurück“). Ein langer Grund bei wenig Höhe schiebt keinen Knopf
    // aus dem Dialog.
    void buttonTextsAreWhole_data()
    {
        QTest::addColumn<QString>("which");
        QTest::addColumn<QStringList>("names");
        QTest::addColumn<QSize>("size");
        QTest::addColumn<int>("spacing");
        const QStringList close{"closeTaskReleased", "closeTaskWithdraw", "closeTaskCancel"}, del{"projectDeleteConfirm", "projectDeleteCancel"},
            second{"decisionSend", "decisionBack"}, first{"decisionGrant", "decisionDecline", "decisionLater"};
        QTest::newRow("beenden-schmal") << "closing" << close << QSize(320, 560) << 14;
        QTest::newRow("loeschen-schmal") << "deleting" << del << QSize(320, 560) << 14;
        QTest::newRow("zurueckweisen-schmal") << "decision" << second << QSize(260, 560) << 20;
        QTest::newRow("entscheiden-schmal") << "decision" << first << QSize(320, 560) << 14;
        QTest::newRow("beenden-niedrig") << "closing" << close << QSize(560, 240) << 0;
        QTest::newRow("loeschen-niedrig") << "deleting" << del << QSize(560, 240) << 0;
        QTest::newRow("beenden-niedrig-breit") << "closing" << close << QSize(560, 260) << 6;
        QTest::newRow("loeschen-niedrig-breit") << "deleting" << del << QSize(320, 240) << 6;
    }
    void buttonTextsAreWhole()
    {
        QFETCH(QString, which);
        QFETCH(QStringList, names);
        QFETCH(QSize, size);
        QFETCH(int, spacing);
        setDark(false);
        const QFont before = QGuiApplication::font();
        const auto restore = qScopeGuard([&] { QGuiApplication::setFont(before); });
        QFont wide = before;
        wide.setLetterSpacing(QFont::AbsoluteSpacing, spacing);
        QGuiApplication::setFont(wide);
        DialogRig rig(3, false);
        qtmux::TaskBookStore book(rig.dir.filePath(qtmux::TaskBookStore::fileName()));
        buildRelease(rig, book, qtmux::hierarchy::ReleaseRule::HumanOnly);
        qtmux::HierarchyStore::setInstance(&rig.store);
        qtmux::TaskBookStore::setInstance(&book);
        const auto unset = qScopeGuard([] { qtmux::HierarchyStore::setInstance(nullptr); qtmux::TaskBookStore::setInstance(nullptr); });
        const QString key = releaseKey(rig);
        if (which == QLatin1String("closing")) QCOMPARE(rig.board.grant(key), QString());
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        auto *dlg = rig.root->property(which.toLatin1()).value<QObject *>();
        if (which == QLatin1String("closing")) QVERIFY(QMetaObject::invokeMethod(dlg, "openFor", Q_ARG(QVariant, QStringLiteral("project:e1")), Q_ARG(QVariant, 1)));
        else QVERIFY(QMetaObject::invokeMethod(dlg, "openFor", Q_ARG(QVariant, which == QLatin1String("deleting") ? QStringLiteral("e1") : key)));
        QTRY_VERIFY(dlg->property("opened").toBool());
        if (names.contains(QStringLiteral("decisionSend"))) QVERIFY(QMetaObject::invokeMethod(dlg, "startDecline"));
        dlg->setProperty("message", QStringLiteral("Ein langer Grund des Kerns, der über viele Zeilen geht. ").repeated(12));
        rig.win->resize(size);
        QTRY_COMPARE(rig.win->size(), size);
        QVERIFY(sceneStill(rig.win));
        shoot(rig.win, QStringLiteral("knopftexte-") + QString::fromLatin1(QTest::currentDataTag()));
        for (const QString &n : names) {
            QQuickItem *b = rig.item(n);
            QVERIFY2(b && b->isVisible(), qPrintable(n));
            QQuickItem *text = nullptr;
            for (QQuickItem *c : b->property("contentItem").value<QQuickItem *>()->childItems()) if (c->inherits("QQuickText")) text = c;
            QVERIFY(text);
            const qreal top = text->mapToItem(b, QPointF(0, (text->height() - text->property("contentHeight").toReal()) / 2)).y();
            QVERIFY2(!text->property("truncated").toBool() && text->property("contentWidth").toReal() <= b->width()
                         && top >= 0 && top + text->property("contentHeight").toReal() <= b->height(),
                     qPrintable(n + QStringLiteral(" ist gekürzt oder läuft über")));
            const QRectF r = b->mapRectToScene(QRectF(0, 0, b->width(), b->height()));
            QVERIFY2(r.left() >= 8 && r.right() <= size.width() - 8 && r.top() >= 0 && r.bottom() <= size.height() - 8,
                     qPrintable(QStringLiteral("%1: %2,%3 bis %4,%5").arg(n).arg(r.left()).arg(r.top()).arg(r.right()).arg(r.bottom())));
        }
    }

    // Auch „Auftrag beenden“ und „Projekt löschen“ halten ihre Knöpfe im schmalen Fenster, wenn der Text
    // breiter ist als der Dialog: Dann kürzt der Knopf seinen Text.
    void longButtonsStayInTheDialog_data()
    {
        QTest::addColumn<QString>("which");
        QTest::newRow("beenden") << QStringLiteral("closing");
        QTest::newRow("loeschen") << QStringLiteral("deleting");
    }
    void longButtonsStayInTheDialog()
    {
        QFETCH(QString, which);
        setDark(false);
        const QFont before = QGuiApplication::font();
        const auto restore = qScopeGuard([&] { QGuiApplication::setFont(before); });
        QFont wide = before;
        wide.setLetterSpacing(QFont::AbsoluteSpacing, 14);
        QGuiApplication::setFont(wide);
        DialogRig rig(3, false);
        qtmux::TaskBookStore book(rig.dir.filePath(qtmux::TaskBookStore::fileName()));
        buildRelease(rig, book, qtmux::hierarchy::ReleaseRule::HumanOnly);
        qtmux::HierarchyStore::setInstance(&rig.store);
        qtmux::TaskBookStore::setInstance(&book);
        const auto unset = qScopeGuard([] { qtmux::HierarchyStore::setInstance(nullptr); qtmux::TaskBookStore::setInstance(nullptr); });
        const bool closing = which == QLatin1String("closing");
        if (closing) QCOMPARE(rig.board.grant(releaseKey(rig)), QString());   // dann gibt es „Ausgeliefert melden“
        QVERIFY2(openOverview(rig, 1280, 820), qPrintable(m_why));
        auto *dlg = rig.root->property(which.toLatin1()).value<QObject *>();
        if (closing) QVERIFY(QMetaObject::invokeMethod(dlg, "openFor", Q_ARG(QVariant, QStringLiteral("project:e1")), Q_ARG(QVariant, 1)));
        else QVERIFY(QMetaObject::invokeMethod(dlg, "openFor", Q_ARG(QVariant, QStringLiteral("e1"))));
        QTRY_VERIFY(dlg->property("opened").toBool());
        const QSize size(320, 560);
        rig.win->resize(size);
        QTRY_COMPARE(rig.win->size(), size);
        QVERIFY(sceneStill(rig.win));
        const QStringList names = closing ? QStringList{"closeTaskReleased", "closeTaskWithdraw", "closeTaskCancel"}
                                          : QStringList{"projectDeleteConfirm", "projectDeleteCancel"};
        QVERIFY2(rig.item(names.first())->implicitWidth() > size.width(), "Positivkontrolle: Der Text sollte breiter sein als das Fenster");
        for (const QString &n : names) {
            const QRectF r = rig.item(n)->mapRectToScene(QRectF(0, 0, rig.item(n)->width(), rig.item(n)->height()));
            QVERIFY2(r.height() >= 19 && r.left() >= 8 && r.right() <= size.width() - 8 && r.top() >= 0 && r.bottom() <= size.height() - 8,
                     qPrintable(QStringLiteral("%1: %2,%3 bis %4,%5").arg(n).arg(r.left()).arg(r.top()).arg(r.right()).arg(r.bottom())));
        }
    }

    // Niedriges und schmales Fenster, auch mit breiter Schrift: Knöpfe und Bestätigung bleiben im
    // Bild, der Rest rollt, und der Handgriff wirkt.
    void decisionFitsALowWindow_data()
    {
        QTest::addColumn<bool>("release");
        QTest::addColumn<int>("spacing");
        QTest::newRow("ausnahme") << false << 100;
        QTest::newRow("auslieferung") << true << 100;
        QTest::newRow("ausnahme-breit") << false << 140;
        QTest::newRow("auslieferung-breit") << true << 140;
        // Negativ = feste Pixel je Zeichen dazu: So breit sind die Kästen eines Rechners ohne Schriften
        // (Windows-Runner), einmal in normaler und einmal in großer Schrift.
        for (const int px : {6, 11}) {
            QTest::addRow("ausnahme-kaesten-%d", px) << false << -px;
            QTest::addRow("auslieferung-kaesten-%d", px) << true << -px;
        }
    }
    void decisionFitsALowWindow()
    {
        QFETCH(bool, release);
        QFETCH(int, spacing);
        setDark(false);
        const QFont before = QGuiApplication::font();
        const auto restore = qScopeGuard([&] { QGuiApplication::setFont(before); });
        QFont wide = before;
        if (spacing < 0) wide.setLetterSpacing(QFont::AbsoluteSpacing, -spacing);
        else wide.setLetterSpacing(QFont::PercentageSpacing, spacing);
        QGuiApplication::setFont(wide);
        DialogRig rig(3, false);
        qtmux::TaskBookStore book(rig.dir.filePath(qtmux::TaskBookStore::fileName()));
        buildRelease(rig, book, qtmux::hierarchy::ReleaseRule::HumanOnly);
        if (!release) buildException(rig, book, QStringLiteral("Lange Begründung. ").repeated(60));
        const QString kind = release ? QStringLiteral("release") : QStringLiteral("exception");
        const QString key = keyOf(rig, kind);
        QVERIFY2(openOverview(rig, 1280, 820), qPrintable(m_why));
        review(rig, key);
        for (const QSize size : {QSize(560, 240), QSize(320, 400)}) {
            rig.win->resize(size);
            QTRY_COMPARE(rig.win->size(), size);
            QVERIFY(sceneStill(rig.win));
            shoot(rig.win, QStringLiteral("entscheidung-%1-%2x%3").arg(QString::fromLatin1(QTest::currentDataTag())).arg(size.width()).arg(size.height()));
            for (const char *n : {"decisionGrant", "decisionDecline", "decisionLater", "decisionMessages"}) {
                QQuickItem *b = rig.item(QString::fromLatin1(n));
                const QRectF r = b->mapRectToScene(QRectF(0, 0, b->width(), b->height()));
                QVERIFY2(r.height() >= 19 && r.top() >= 0 && r.left() >= 8 && r.bottom() <= size.height() - 8 && r.right() <= size.width() - 8,
                         qPrintable(QStringLiteral("%1 bei %2x%3: %4,%5 bis %6,%7").arg(QString::fromLatin1(n)).arg(size.width()).arg(size.height())
                                        .arg(r.left()).arg(r.top()).arg(r.right()).arg(r.bottom())));
            }
            QVERIFY(rig.item("decisionBody")->property("interactive").toBool());
        }
        rig.click("decisionAgree");
        QTRY_VERIFY(rig.item("decisionGrant")->isEnabled());
        rig.click("decisionGrant");
        QTRY_VERIFY(keyOf(rig, kind).isEmpty());
    }

    // Die Karte zeigt jeden offenen Auftrag ihres Knotens: auch den zweiten derselben Sitzung (a), den
    // einer geschlossenen Sitzung (b) und beide A-1, den der Familie und den des Projekts (c).
    void overviewListsEveryOpenTask()
    {
        using namespace qtmux::hierarchy;
        using qtmux::roleaccess::Caller;
        setDark(false);
        DialogRig rig(4, false);
        qtmux::TaskBookStore book(rig.dir.filePath(qtmux::TaskBookStore::fileName()));
        buildRelease(rig, book, ReleaseRule::HumanOnly);   // A-1 bei #2
        Hierarchy h = rig.store.hierarchy();
        h.upsertFamily({QStringLiteral("f1"), QStringLiteral("Familie")});
        Project p = *h.project("e1");
        p.familyId = QStringLiteral("f1");
        h.upsertProject(gatehelp::old(p));
        h.setMembership({uid(3), {NodeKind::Family, "f1"}, Role::MetaCoordinator, {}});
        h.setMembership({uid(4), {NodeKind::Project, "e1"}, Role::Worker, {}});
        rig.store.replace(h);
        const auto give = [&](int by, int to, const QString &title) {
            const auto r = book.assign(rig.store.hierarchy(), Caller::session(uid(by)), uid(to), title, {});
            if (!r.ok) qWarning() << title << qtmux::taskbook::reasonText(r.reason);
            return r.ok;
        };
        QVERIFY(give(1, 2, QStringLiteral("Zweiter derselben Sitzung")));
        QVERIFY(give(1, 4, QStringLiteral("Verwaist")));
        QVERIFY(give(3, 1, QStringLiteral("Für die Familie")));
        rig.sessions.closeSession(3);
        rig.store.clearMembership(uid(4));
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        const auto lines = [&](const QString &item) {
            QStringList out;
            QQuickItem *it = rig.item(item);
            for (const QVariant &v : it ? it->property("tasks").toList() : QVariantList{}) {
                const QVariantMap m = v.toMap();
                out << m.value("taskId").toString() + ' ' + m.value("title").toString() + ' ' + m.value("who").toString();
            }
            return out;
        };
        const auto n = [&](int row) { return QString::number(static_cast<qtmux::Session *>(rig.sessions.sessionAt(row))->id()); };
        const QString first = book.book().tasks().first().title;
        const QStringList want{"A-1 " + first + " #" + n(1), "A-2 Zweiter derselben Sitzung #" + n(1), "A-3 Verwaist niemand"};
        QTRY_COMPARE(lines("project-e1"), want);
        QCOMPARE(lines("family-f1"), QStringList{"A-1 Für die Familie #" + n(0)});
        shoot(rig.win, QStringLiteral("uebersicht-auftraege"));
    }

    // Auftrag beenden: Abbrechen und Enter ändern nichts, ein neuer Stand wird gezeigt statt
    // entschieden, dann wirken „Ausgeliefert melden“ bzw. „Zurückziehen“. Auch im niedrigen Fenster.
    void humanFinishesATask_data()
    {
        QTest::addColumn<bool>("withdraw");
        QTest::addColumn<bool>("english");
        QTest::addColumn<bool>("dark");
        QTest::newRow("zurueckziehen-de-hell") << true << false << false;
        QTest::newRow("zurueckziehen-en-dunkel") << true << true << true;
        QTest::newRow("ausgeliefert-de-dunkel") << false << false << true;
        QTest::newRow("ausgeliefert-en-hell") << false << true << false;
    }
    void humanFinishesATask()
    {
        QFETCH(bool, withdraw);
        QFETCH(bool, english);
        QFETCH(bool, dark);
        QTranslator en;
        const auto remove = qScopeGuard([&] { QCoreApplication::removeTranslator(&en); });
        if (english) {
            QVERIFY(en.load(QStringLiteral(QTMUX_EN_QM)));
            QCoreApplication::installTranslator(&en);
        }
        setDark(dark);
        DialogRig rig(3, false);
        qtmux::TaskBookStore book(rig.dir.filePath(qtmux::TaskBookStore::fileName()));
        buildRelease(rig, book, qtmux::hierarchy::ReleaseRule::HumanOnly);
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        const auto state = [&] { return book.book().tasks().first().state; };
        const auto closing = [&] { return rig.root->property("closing").value<QObject *>(); };
        const auto open = [&] {
            rig.click("closeTask-project:e1-1");
            QTRY_VERIFY(closing()->property("opened").toBool());
            QVERIFY(sceneStill(rig.win));
        };
        open();
        QCOMPARE(rig.win->activeFocusItem(), rig.item("closeTaskCancel"));
        QVERIFY(!shown(rig, "closeTaskReleased"));   // noch nicht freigegeben
        rig.press(Qt::Key_Return);
        QTRY_VERIFY(!closing()->property("visible").toBool());
        QCOMPARE(state(), qtmux::taskbook::State::Approved);
        open();
        QTest::keyClick(rig.win, Qt::Key_Escape);
        QTRY_VERIFY(!closing()->property("visible").toBool());
        QCOMPARE(state(), qtmux::taskbook::State::Approved);

        // Der Stand ändert sich bei offenem Dialog, ohne dass die Meldung ankommt.
        open();
        QTRY_VERIFY(rig.item("closeTaskWithdraw")->isEnabled());   // Sperrzeit nach dem Öffnen
        const QPoint at = centerOf(rig.item("closeTaskWithdraw"));
        const bool was = rig.board.blockSignals(true);
        QCOMPARE(rig.board.grant(releaseKey(rig)), QString());
        rig.board.blockSignals(was);
        QTest::mouseClick(rig.win, Qt::LeftButton, {}, at);
        QTRY_COMPARE(textOf(rig, "closeTaskMessage"),
                     english ? QStringLiteral("The task has changed. Please review it again.")
                             : QStringLiteral("Der Auftrag hat sich geändert. Bitte prüfen Sie ihn noch einmal."));
        QCOMPARE(state(), qtmux::taskbook::State::ReleaseApproved);
        QTRY_VERIFY(shown(rig, "closeTaskReleased"));
        QCOMPARE(textOf(rig, "closeTaskShipment"), english ? QStringLiteral("What ships: not stated") : QStringLiteral("Was ausgeliefert wird: nicht angegeben"));
        QVERIFY(textOf(rig, "closeTaskState").contains(english ? "cleared to ship" : "darf ausliefern"));
        shoot(rig.win, QStringLiteral("beenden-") + QString::fromLatin1(QTest::currentDataTag()));

        rig.win->resize(560, 240);
        QVERIFY(sceneStill(rig.win));
        for (const char *n : {"closeTaskCancel", "closeTaskWithdraw", "closeTaskReleased"}) {
            QQuickItem *b = rig.item(QString::fromLatin1(n));
            const QRectF r = b->mapRectToScene(QRectF(0, 0, b->width(), b->height()));
            QVERIFY2(r.top() >= 0 && r.bottom() <= 232 && r.left() >= 8 && r.right() <= 552, n);
        }
        shoot(rig.win, QStringLiteral("beenden-niedrig-") + QString::fromLatin1(QTest::currentDataTag()));
        rig.click(withdraw ? "closeTaskWithdraw" : "closeTaskReleased");
        QTRY_COMPARE(state(), withdraw ? qtmux::taskbook::State::Withdrawn : qtmux::taskbook::State::Released);
        QTRY_VERIFY(!closing()->property("visible").toBool());
        QTRY_VERIFY(rig.item("project-e1")->property("tasks").toList().isEmpty());
    }

    // Doppelklick auf „Beenden …“: Liegt „Zurückziehen“ oder „Ausgeliefert melden“ dort, wo eben
    // geklickt wurde, geschieht nichts. Danach wirkt der Knopf.
    void doubleClickNeverEndsATask_data()
    {
        QTest::addColumn<QString>("button");
        QTest::newRow("zurueckziehen") << QStringLiteral("closeTaskWithdraw");
        QTest::newRow("ausgeliefert") << QStringLiteral("closeTaskReleased");
    }
    void doubleClickNeverEndsATask()
    {
        QFETCH(QString, button);
        setDark(false);
        DialogRig rig(3, false);
        qtmux::TaskBookStore book(rig.dir.filePath(qtmux::TaskBookStore::fileName()));
        buildRelease(rig, book, qtmux::hierarchy::ReleaseRule::HumanOnly);
        QCOMPARE(rig.board.grant(releaseKey(rig)), QString());
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        auto *dlg = rig.root->property("closing").value<QObject *>();
        QTRY_VERIFY(rig.item("closeTask-project:e1-1"));
        QVERIFY(sceneStill(rig.win));
        const QPoint at = centerOf(rig.item("closeTask-project:e1-1"));
        rig.click("closeTask-project:e1-1");
        QTRY_VERIFY(dlg->property("visible").toBool());
        const QString why = secondClick(rig.win, dlg, rig.item(button), at);
        QVERIFY2(why.isEmpty(), qPrintable(why));
        QVERIFY(dlg->property("visible").toBool());
        QCOMPARE(book.book().tasks().first().state, qtmux::taskbook::State::ReleaseApproved);
        rig.click(button);
        QTRY_VERIFY(!dlg->property("visible").toBool());
        QVERIFY(book.book().tasks().first().state != qtmux::taskbook::State::ReleaseApproved);
    }

    // „Später“ blendet den Eintrag aus, die Auftragszeile behält „wartet auf Sie“, und er steht
    // nicht unter „Wartende Freigaben anderer“.
    void waitingLaterKeepsTheMark()
    {
        setDark(false);
        DialogRig rig(3, false);
        qtmux::TaskBookStore book(rig.dir.filePath(qtmux::TaskBookStore::fileName()));
        buildRelease(rig, book, qtmux::hierarchy::ReleaseRule::HumanOnly);
        const QString key = releaseKey(rig);
        QVERIFY(!key.isEmpty());
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        QTRY_VERIFY(rig.item("waiting-" + key));
        QVERIFY(ov(rig)->property("pendingOthers").toList().isEmpty());
        rig.click("later");
        QTRY_VERIFY(!rig.item("waiting-" + key));
        const QVariantList tasks = rig.item("project-e1")->property("tasks").toList();
        QCOMPARE(tasks.size(), 1);
        QVERIFY(tasks.first().toMap().value("waitsForYou").toBool());
        QCOMPARE(tasks.first().toMap().value("stateText").toString(), QStringLiteral("freigegeben · wartet auf Sie"));
        QVERIFY2(ov(rig)->property("pendingOthers").toList().isEmpty(),
                 "„Später“ sortierte den Eintrag unter „Freigaben anderer“ ein");
    }

    // Zweite Nachbesserung, R4: Jede Art, die der Kern liefert, hat Titel, vollständigen Satz und
    // einen Handgriff, der wirkt, auf Deutsch und Englisch.
    // „Wartende Prüfungen“ (QTMUX-187): Der Auftrag klappt auf und nennt seine Prüfschritte; gezeigt wird die
    // Prüfanweisung, nach der geurteilt wurde, sonst die heutige. Was offen ist, übersteht eine Änderung am Buch.
    void pendingReviewsShowTheirChecks()
    {
        using namespace qtmux::hierarchy;
        using qtmux::roleaccess::Caller;
        using qtmux::taskbook::Op;
        // Uhrzeiten folgen der Sprache der App (hier Deutsch), nicht der des Rechners.
        const QLocale before;
        const auto restore = qScopeGuard([&] { QLocale::setDefault(before); });
        QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates));
        setDark(false);
        DialogRig rig(3, false);
        qtmux::TaskBookStore book(rig.dir.filePath(qtmux::TaskBookStore::fileName()));
        buildRelease(rig, book, ReleaseRule::HumanOnly);
        Project e = *rig.store.hierarchy().project("e1");
        e.gates = {Gate{GateKind::Test, {}, "a", "Einheit %2", "Von damals <b>."}, Gate{GateKind::Test, {}, "b", "Gerät", "Flashen."},
                   Gate{GateKind::Review, {}, "c", "Lesen", {}}};
        QVERIFY(rig.store.upsertProject(e));
        QVERIFY(rig.store.setMembership({uid(3), {NodeKind::Project, "e1"}, Role::Tester, {}}));
        const auto ref = book.assign(rig.store.hierarchy(), Caller::session(uid(1)), uid(2), "Titel %1 %2", {}).task.ref;
        qtmux::taskbook::OpArgs a;
        a.commit = QString::fromLatin1(kCommit);
        QVERIFY(book.apply(rig.store.hierarchy(), Caller::session(uid(2)), ref, Op::Start, {}).ok);
        QVERIFY(book.apply(rig.store.hierarchy(), Caller::session(uid(2)), ref, Op::Submit, a).ok);
        a.gate = QStringLiteral("a");
        QVERIFY(book.apply(rig.store.hierarchy(), Caller::session(uid(3)), ref, Op::Verdict, a).ok);
        e = *rig.store.hierarchy().project("e1");
        e.gates[0].instructions = QStringLiteral("Von heute.");
        QVERIFY(rig.store.upsertProject(e));
        QVERIFY2(openOverview(rig), qPrintable(m_why));

        const QString name = QStringLiteral("pendingReview-project:e1#%1").arg(ref.number);
        QTRY_VERIFY2(rig.item(name), qPrintable(name));
        const auto part = [&](const char *check, const char *what) {
            QQuickItem *row = findItem(rig.item(name), QString::fromLatin1(check));
            QQuickItem *t = row ? findItem(row, what) : nullptr;
            return t && t->isVisible() ? t->property("text").toString() : QStringLiteral("(fehlt)");
        };
        QCOMPARE(part("check-a", "checkName"), QStringLiteral("(fehlt)"));
        QVERIFY(QMetaObject::invokeMethod(findItem(rig.item(name), "reviewCaret"), "toggled"));
        QTRY_COMPARE(part("check-a", "checkName"), QStringLiteral("Einheit %2"));
        QCOMPARE(part("check-a", "checkState"), QStringLiteral("bestanden"));
        QVERIFY2(part("check-a", "checkWho").startsWith(QStringLiteral("Sitzung 3 (#")), qPrintable(part("check-a", "checkWho")));
        QVERIFY2(QRegularExpression(QStringLiteral("\\d\\d\\.\\d\\d\\.\\d\\d,? \\d\\d:\\d\\d$")).match(part("check-a", "checkWho")).hasMatch(), qPrintable(part("check-a", "checkWho")));
        QCOMPARE(part("check-b", "checkState"), QStringLiteral("offen"));
        QCOMPARE(part("check-c", "checkState"), QStringLiteral("wartet auf Schritt 2"));
        QCOMPARE(part("check-c", "checkWho"), QStringLiteral("kein Prüfer im Projekt"));
        QCOMPARE(findItem(findItem(rig.item(name), "check-c"), "checkSign")->property("text").toString(), QString());
        for (const char *c : {"check-a", "check-b"}) QVERIFY(QMetaObject::invokeMethod(findItem(findItem(rig.item(name), QString::fromLatin1(c)), "checkToggle"), "clicked"));
        QTRY_COMPARE(part("check-a", "checkInstructions"), QStringLiteral("Von damals <b>."));
        // Weicht sie von der heutigen ab, sagt die Zeile es; bei einem offenen Schritt nie.
        QVERIFY2(part("check-a", "checkToggle").endsWith(QStringLiteral("Prüfanweisung, nach der geurteilt wurde")), qPrintable(part("check-a", "checkToggle")));
        QVERIFY2(part("check-b", "checkToggle").endsWith(QStringLiteral(" Prüfanweisung")), qPrintable(part("check-b", "checkToggle")));
        QCOMPARE(findItem(findItem(rig.item(name), "check-a"), "checkToggle")->property("textAlign").toInt(), int(Qt::AlignLeft));     // auch umgebrochen
        // Nichts ragt aus dem Seitenfeld, auch nicht mit breiten Zeichen.
        QVERIFY(sceneStill(rig.win));
        const QRectF panel = rig.item("waitingPanel")->mapRectToScene(QRectF(0, 0, rig.item("waitingPanel")->width(), 1));
        const std::function<void(QQuickItem *)> inside = [&](QQuickItem *i) {
            if (!i->isVisible()) return;
            const QRectF s = i->mapRectToScene(QRectF(0, 0, i->width(), 1));
            if (i->inherits("QQuickText"))
                QVERIFY2(s.right() <= panel.right() + 1, qPrintable(i->objectName() + u' ' + i->property("text").toString() + QStringLiteral(" bis %1 von %2").arg(s.right()).arg(panel.right())));
            for (QQuickItem *c : i->childItems()) inside(c);
        };
        inside(rig.item(name));
        // Ändert sich das Buch anderswo, bleiben die Zeilen dieselben, und mit ihnen der Fokus darauf.
        QQuickItem *top = rig.item("waitingPanel");
        while (top && !top->property("boardRev").isValid()) top = top->parentItem();
        QVERIFY(top);
        const int rev = top->property("boardRev").toInt();
        QPointer<QQuickItem> toggle = findItem(findItem(rig.item(name), "check-b"), "checkToggle");
        toggle->forceActiveFocus(Qt::TabFocusReason);
        QVERIFY(book.assign(rig.store.hierarchy(), Caller::session(uid(1)), uid(2), "Anderswo", {}).ok);
        QTRY_VERIFY(top->property("boardRev").toInt() > rev);
        QVERIFY(sceneStill(rig.win));
        QVERIFY(toggle && findItem(findItem(rig.item(name), "check-b"), "checkToggle") == toggle);
        if (rig.win->isActive()) QVERIFY(toggle->hasActiveFocus());
        QCOMPARE(part("check-b", "checkInstructions"), QStringLiteral("Flashen."));
        QCOMPARE(part("check-c", "checkInstructions"), QStringLiteral("(fehlt)"));
        shoot(rig.win, QStringLiteral("wartende-pruefung-schritte"));
        a.gate = QStringLiteral("b");
        a.verdict = qtmux::taskbook::Verdict::Flagged;
        a.text = QStringLiteral("Bootet nicht");
        QVERIFY(book.apply(rig.store.hierarchy(), Caller::session(uid(3)), ref, Op::Verdict, a).ok);
        // Beanstandet geht der Auftrag in die Nachbesserung und verlässt die Liste; neu gemeldet steht er offen da.
        QTRY_VERIFY(!rig.item(name));
        a = {};
        a.commit = QString::fromLatin1(kCommit).replace('a', 'c');
        QVERIFY(book.apply(rig.store.hierarchy(), Caller::session(uid(2)), ref, Op::Submit, a).ok);
        QTRY_VERIFY(rig.item(name));
        QTRY_COMPARE(part("check-b", "checkInstructions"), QStringLiteral("Flashen."));
        QCOMPARE(part("check-a", "checkInstructions"), QStringLiteral("Von heute."));
    }

    // Eine beim Lesen bereinigte Datei (QTMUX-187): Titel, Satz des Kerns, „Verstanden“, kein „gesperrt“.
    void aCleanedFileIsToldAndDismissed()
    {
        using namespace qtmux::hierarchy;
        setDark(false);
        DialogRig rig(2, false);
        qtmux::TaskBookStore book(rig.dir.filePath(qtmux::TaskBookStore::fileName()));
        book.load();
        rig.board.setStoresForTest(&rig.store, &book);
        Project p;
        p.id = "e1";
        p.name = p.shortName = "Eins";
        p.gates = {Gate{GateKind::Test, {}, "u", "Einheit", {}}};
        QVERIFY(rig.store.upsertProject(p));
        QVERIFY(rig.store.saveNow());
        QFile f(rig.store.filePath());
        QVERIFY(f.open(QIODevice::ReadOnly));
        QByteArray data = f.readAll();
        f.close();
        QVERIFY(data.contains("Einheit"));
        data.replace("Einheit", "Ein\\u200bheit");
        QVERIFY(f.open(QIODevice::WriteOnly) && f.write(data) == data.size());
        f.close();
        rig.store.load();
        QCOMPARE(rig.board.cleanedNotices().size(), 1);
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        QTRY_VERIFY(rig.item("waiting-cleaned-structure"));
        QStringList texts;
        for (QQuickItem *i : rig.item("waiting-cleaned-structure")->findChildren<QQuickItem *>())
            if (i->inherits("QQuickText") && i->isVisible()) texts << i->property("text").toString();
        QVERIFY2(texts.contains(QStringLiteral("Datei bereinigt")) && texts.contains(rig.store.cleanedNotice()), qPrintable(texts.join(u'|')));
        QVERIFY(!texts.contains(QStringLiteral("Später")) && !texts.contains(QStringLiteral("Erneut speichern")));
        rig.click("dismiss-cleaned-structure");
        QTRY_VERIFY(!rig.item("waiting-cleaned-structure"));
        QVERIFY(rig.store.cleanedNotice().isEmpty());
    }

    void everyWaitingKindSpeaksAndActs_data()
    {
        QTest::addColumn<QString>("kind");
        QTest::addColumn<QString>("title");
        QTest::addColumn<QString>("detail");
        QTest::addColumn<QString>("handle");   // Präfix des Knopfs
        QTest::addColumn<bool>("english");
        const struct { const char *kind, *title, *detail, *handle, *titleEn, *detailEn; } rows[] = {
            {"exception", "Ausnahme von der Prüfkette",
             "„Lauf %4“ (#%2) bittet in Projekt „Eins“ um eine Ausnahme vom Prüfschritt „Review sicherheit“. Begründung: kein Prüfer da", "review-",
             "Exception to the check chain",
             "“Lauf %4” (#%2) asks for an exception from the check “Review sicherheit” in project “Eins”. Reason: kein Prüfer da"},
            {"exception-gone", "Ausnahme von der Prüfkette",
             "In Projekt „Eins“ ist eine Ausnahme vom Prüfschritt „Review sicherheit“ erbeten. Die Sitzung läuft nicht mehr. Begründung: kein Prüfer da", "review-decline",
             "Exception to the check chain",
             "An exception from the check “Review sicherheit” was requested in project “Eins”. The session is no longer running. Reason: kein Prüfer da"},
            {"release", "Auslieferung freigeben", "Die Prüfung in Projekt „Eins“ ist abgeschlossen. Die Auslieferung geben Sie frei.", "review-",
             "Approve release", "The review in project “Eins” is complete. You approve the release."},
            {"release-vacant", "Auslieferung freigeben",
             "Die Prüfung in Projekt „Eins“ ist abgeschlossen. Die Familie hat keinen Meta-Coordinator, darum geben Sie die Auslieferung frei.", "review-decline",
             "Approve release", "The review in project “Eins” is complete. The family has no meta coordinator, so you approve the release."},
            {"release-gone", "Auslieferung freigeben",
             "Die Prüfung in Projekt „Eins“ ist abgeschlossen. Wer die Auslieferung freigeben darf, läuft nicht. Darum liegt es bei Ihnen.", "review-",
             "Approve release", "The review in project “Eins” is complete. Whoever may approve the release isn't running, so it is up to you."},
            {"vacancy", "Stelle unbesetzt", "Das Projekt „Eins“ hat keinen Coordinator.", "assign-",
             "Position vacant", "The project “Eins” has no coordinator."},
            {"vacancy-family", "Stelle unbesetzt", "Die Familie „Werkstatt“ hat keinen Meta-Coordinator.", "assign-",
             "Position vacant", "The family “Werkstatt” has no meta coordinator."},
            {"orphan", "Auftrag ohne Projekt",
             "Das Projekt dieses Auftrags fehlt, und QTmux konnte ihn nicht selbst zurückziehen. Das können Sie tun.", "end-",
             "Task without a project", "This task's project is missing, and QTmux could not withdraw the task on its own. You can."},
            {"book", "Auftragsbuch gesperrt", "Platte voll", "retry-", "Task book locked", "Platte voll"},
            {"book-notice", "Meldungen entfallen", "Die Aufträge selbst sind vollständig.", "dismiss-",
             "Notifications lost", ""},
            {"book-broken", "Auftragsbuch gesperrt", "", "later", "Task book locked", ""},
        };
        for (const auto &r : rows) {
            QTest::addRow("%s-de", r.kind) << r.kind << QString::fromUtf8(r.title) << QString::fromUtf8(r.detail) << r.handle << false;
            QTest::addRow("%s-en", r.kind) << r.kind << QString::fromUtf8(r.titleEn) << QString::fromUtf8(r.detailEn) << r.handle << true;
        }
    }
    void everyWaitingKindSpeaksAndActs()
    {
        using namespace qtmux::hierarchy;
        using qtmux::taskbook::Op;
        QFETCH(QString, kind);
        QFETCH(QString, title);
        QFETCH(QString, detail);
        QFETCH(QString, handle);
        QFETCH(bool, english);
        QTranslator en;
        const auto remove = qScopeGuard([&] { QCoreApplication::removeTranslator(&en); });
        if (english) {
            QVERIFY(en.load(QStringLiteral(QTMUX_EN_QM)));
            QCoreApplication::installTranslator(&en);
        }
        setDark(false);
        DialogRig rig(3, false);
        const QString path = rig.dir.filePath(qtmux::TaskBookStore::fileName());
        if (kind == QLatin1String("book-broken")) {
            QFile f(path);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("{ kaputt");
        }
        if (kind == QLatin1String("book-notice")) {
            QFile f(path);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("{\"delivery\":{\"version\":99},\"format\":\"qtmux-taskbook\",\"tasks\":[],\"version\":1}");
        }
        const bool fileCase = kind == QLatin1String("book-broken") || kind == QLatin1String("book-notice");
        qtmux::TaskBookStore book(path);
        const Project *p = nullptr;
        bool fail = false;
        if (kind.startsWith(QLatin1String("vacancy")) || fileCase) {
            const bool fam = kind == QLatin1String("vacancy-family");
            QVERIFY(rig.store.upsertFamily({"fam", "Werkstatt"}));
            Project e; e.id = "e1"; e.name = "Eins"; e.shortName = "E1";
            if (fam) e.familyId = "fam";
            QVERIFY(rig.store.upsertProject(gatehelp::old(e)));
            if (fam) QVERIFY(rig.store.setMembership({uid(2), {NodeKind::Project, "e1"}, Role::Worker, {}}));
            if (!fileCase)
                QVERIFY(rig.store.setMembership({uid(1), {fam ? NodeKind::Family : NodeKind::Project, fam ? "fam" : "e1"}, Role::Tester, {}}));
            book.load();
            rig.board.setStoresForTest(&rig.store, &book);
        } else {
            const bool next = kind == QLatin1String("release-vacant") || kind == QLatin1String("release-gone");
            QVERIFY(rig.store.upsertFamily({"fam", "Werkstatt"}));
            buildRelease(rig, book, next ? ReleaseRule::NextHigher : ReleaseRule::HumanOnly);
            p = rig.store.hierarchy().project("e1");
            QVERIFY(p);
            Project e = *p;
            if (next) e.familyId = "fam";
            const bool ask = kind.startsWith(QLatin1String("exception"));
            if (ask) { e.reviewProfiles = {"sicherheit"}; e.gates = {{GateKind::Review, "sicherheit"}}; }
            QVERIFY(rig.store.upsertProject(gatehelp::old(e)));
            if (kind == QLatin1String("release-gone"))
                QVERIFY(rig.store.setMembership({uid(8), {NodeKind::Family, "fam"}, Role::MetaCoordinator, {}}));
            if (ask) {
                const auto w = qtmux::roleaccess::Caller::session(uid(2));
                const auto r = book.assign(rig.store.hierarchy(), qtmux::roleaccess::Caller::session(uid(1)), uid(2), "Zweiter", {});
                QVERIFY(r.ok);
                QVERIFY(book.apply(rig.store.hierarchy(), w, r.task.ref, Op::Start, {}).ok);
                qtmux::taskbook::OpArgs a;
                a.commit = QString::fromLatin1(kCommit);
                QVERIFY(book.apply(rig.store.hierarchy(), w, r.task.ref, Op::Submit, a).ok);
                a.gate = "review:sicherheit";
                a.text = QStringLiteral("kein Prüfer da");
                QVERIFY(book.apply(rig.store.hierarchy(), w, r.task.ref, Op::RequestException, a).ok);
            }
            if (kind == QLatin1String("orphan")) {   // der Aufbau fehlte beim Laden: QTmux zieht nichts zurück
                QVERIFY(rig.store.removeProject("e1"));
                book.followHierarchy(&rig.store);
            }
            if (kind == QLatin1String("book")) {
                fail = true;
                book.setRetryDelayMs(0);
                book.setWriterForTest([&fail](const QString &, const QByteArray &, QString *err) {
                    if (fail) *err = QStringLiteral("Platte voll");
                    return !fail;
                });
                QVERIFY(book.assign(rig.store.hierarchy(), qtmux::roleaccess::Caller::session(uid(1)), uid(2), "Zweiter", {}).ok);
            }
        }
        const int id2 = static_cast<qtmux::Session *>(rig.sessions.sessionAt(1))->id();
        if (kind == QLatin1String("exception-gone")) rig.sessions.closeSession(1);
        else static_cast<qtmux::Session *>(rig.sessions.sessionAt(1))->setTitle(QStringLiteral("Lauf %4"));   // Titel mit Platzhalter
        auto entryOf = [&]() -> QVariantMap {
            for (const QVariant &v : rig.board.waiting())
                if (v.toMap().value("kind").toString() == kind.section('-', 0, 0)) return v.toMap();
            return {};
        };
        const QString key = entryOf().value("key").toString();
        QVERIFY2(!key.isEmpty(), "Positivkontrolle: der Kern liefert den Eintrag");
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        QTRY_VERIFY(rig.item("waiting-" + key));
        QStringList texts;
        const std::function<void(QQuickItem *)> collect = [&](QQuickItem *i) {
            if (!i->isVisible()) return;
            if (i->inherits("QQuickText") && !i->property("text").toString().isEmpty()) texts << i->property("text").toString();
            for (QQuickItem *c : i->childItems()) collect(c);
        };
        collect(rig.item("waiting-" + key));
        const QString all = texts.join(QLatin1Char('\n'));
        QVERIFY2(texts.contains(title), qPrintable(all));
        QVERIFY2(all.contains(detail.replace(QStringLiteral("%2"), QString::number(id2))), qPrintable(all));
        if (kind == QLatin1String("book-broken")) QVERIFY2(all.contains(book.problem()), qPrintable(all));
        static const QRegularExpression raw(QStringLiteral("undefined|null|NaN|%\\d|review:|human-only|not-running|\\bvacan(cy|t)-|\\bbook\\b.*\\|"));
        QVERIFY2(!raw.match(QString(all).remove(QStringLiteral("Lauf %4"))).hasMatch(), qPrintable(all));

        // Der Handgriff wirkt.
        const QString button = handle == QLatin1String("later") ? handle : handle.section('-', 0, 0) + QLatin1Char('-') + key;
        QVERIFY(rig.item(button) && rig.item(button)->isVisible());
        if (handle == QLatin1String("retry-")) {
            fail = false;
            rig.click(button);
            QTRY_VERIFY(entryOf().isEmpty());
            QVERIFY(book.problem().isEmpty());
        } else if (handle == QLatin1String("dismiss-")) {
            QVERIFY(!rig.item("retry-" + key)->isVisible());
            QVERIFY(!findItem(rig.item("waiting-" + key), "later")->isVisible());
            rig.click(button);
            QTRY_VERIFY(!rig.item("waiting-" + key));
            QVERIFY(book.deliveryProblem().isEmpty());   // endgültig, nicht nur ausgeblendet
        } else if (handle == QLatin1String("end-")) {
            auto *closing = rig.root->property("closing").value<QObject *>();
            QVERIFY(!book.book().tasks().first().commit.isEmpty() && !rig.item("review-" + key)->isVisible());
            shoot(rig.win, QStringLiteral("auftrag-ohne-projekt-") + (english ? "en" : "de"));
            rig.click(button);
            QTRY_VERIFY(closing->property("opened").toBool());
            QVERIFY(sceneStill(rig.win));
            QCOMPARE(book.book().openCount(), 1);
            const QString state = textOf(rig, "closeTaskState");
            QVERIFY2(!state.contains(QStringLiteral("undefined")) && !state.startsWith(QStringLiteral(" ·")), qPrintable(state));
            rig.click("closeTaskWithdraw");
            QTRY_VERIFY(!rig.item("waiting-" + key));
            QCOMPARE(book.book().tasks().first().state, qtmux::taskbook::State::Withdrawn);
        } else if (handle == QLatin1String("later")) {
            QVERIFY(!rig.item("retry-" + key)->isVisible());
            rig.click(button);
            QTRY_VERIFY(!rig.item("waiting-" + key));
        } else if (handle == QLatin1String("assign-")) {
            // Der Filter zeigt den Knoten MIT seinen Sitzungen.
            rig.click(button);
            QTRY_COMPARE(ov(rig)->property("filterText").toString(),
                         kind == QLatin1String("vacancy") ? QStringLiteral("Eins") : QStringLiteral("Werkstatt"));
            QTRY_VERIFY2(rig.item("card-" + uid(1)) && rig.item("card-" + uid(1))->isVisible(), "die Sitzung am Knoten fehlt");
            if (kind != QLatin1String("vacancy"))
                QVERIFY2(rig.item("card-" + uid(2)), "die Familie steht ohne ihre Projekte da");
            QVERIFY2(!rig.item("card-" + uid(3)), "Gegenprobe: der Filter wirkt");
        } else {
            const bool grant = handle == QLatin1String("review-");
            review(rig, key);
            texts.clear();
            collect(decision(rig)->property("contentItem").value<QQuickItem *>());
            const QString shownText = texts.join(QLatin1Char('\n'));
            QVERIFY2(texts.size() > 5 && !raw.match(QString(shownText).remove(QStringLiteral("Lauf %4"))).hasMatch(), qPrintable(shownText));
            if (kind == QLatin1String("release-vacant"))
                QVERIFY2(shownText.contains(english ? "no meta coordinator" : "keinen Meta-Coordinator"), qPrintable(shownText));
            rig.click(grant ? "decisionAgree" : "decisionDecline");
            rig.click(grant ? "decisionGrant" : "decisionSend");
            QTRY_VERIFY(entryOf().isEmpty());
            const auto &t = book.book().tasks();
            using S = qtmux::taskbook::State;
            if (kind.startsWith(QLatin1String("release")))
                QCOMPARE(t.first().state, grant ? S::ReleaseApproved : S::Rework);
            else
                QCOMPARE(t.last().exceptions.first().status, grant ? qtmux::taskbook::Exception::Status::Granted
                                                                   : qtmux::taskbook::Exception::Status::Declined);
        }
    }

    // R8, N2-5: Während der Dialog offen ist, ändert sich die Sache: eine neu gestellte Ausnahme am
    // selben Tor, ein neuer oder ein zurückgeholter Commit (A, dann B, dann wieder A). Der Dialog sagt es,
    // behält den alten Stand im Bild und entscheidet nichts. `stumm`: Die Meldung der Quelle bleibt aus,
    // der Klick selbst wird abgelehnt.
    void anOpenDecisionIsNotInherited_data()
    {
        QTest::addColumn<QString>("what");
        QTest::addColumn<bool>("grant");
        QTest::addColumn<bool>("silent");
        for (const char *w : {"exception", "new-commit", "commit-back"}) {
            for (const bool silent : {false, true}) {
                QTest::addRow("%s-ja%s", w, silent ? "-stumm" : "") << w << true << silent;
                QTest::addRow("%s-ablehnen%s", w, silent ? "-stumm" : "") << w << false << silent;
            }
        }
    }
    void anOpenDecisionIsNotInherited()
    {
        using namespace qtmux::hierarchy;
        using qtmux::taskbook::Op;
        QFETCH(QString, what);
        QFETCH(bool, grant);
        QFETCH(bool, silent);
        setDark(false);
        DialogRig rig(3, false);
        qtmux::TaskBookStore book(rig.dir.filePath(qtmux::TaskBookStore::fileName()));
        buildRelease(rig, book, ReleaseRule::HumanOnly);
        const auto w = qtmux::roleaccess::Caller::session(uid(2));
        qtmux::taskbook::OpArgs a;
        qtmux::taskbook::TaskRef ref = book.book().tasks().first().ref;
        const bool exc = what == QLatin1String("exception");
        if (exc) {
            Project e = *rig.store.hierarchy().project("e1");
            e.gates = {{GateKind::Test, {}}};
            QVERIFY(rig.store.upsertProject(gatehelp::old(e)));
            const auto r = book.assign(rig.store.hierarchy(), qtmux::roleaccess::Caller::session(uid(1)), uid(2), "Zweiter", {});
            QVERIFY(r.ok);
            ref = r.task.ref;
            a.gate = "test";
            a.commit = QString::fromLatin1(kCommit);
            QVERIFY(book.apply(rig.store.hierarchy(), w, ref, Op::Start, {}).ok);
            QVERIFY(book.apply(rig.store.hierarchy(), w, ref, Op::Submit, a).ok);
            QVERIFY(book.apply(rig.store.hierarchy(), w, ref, Op::RequestException, a).ok);
        }
        auto keyOf = [&] {
            for (const QVariant &v : rig.board.waiting())
                if (v.toMap().value("kind").toString() == (exc ? QLatin1String("exception") : QLatin1String("release")))
                    return v.toMap().value("key").toString();
            return QString();
        };
        const QString key = keyOf();
        QVERIFY(!key.isEmpty());
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        QTRY_VERIFY(rig.item("waiting-" + key));
        review(rig, key);
        rig.click(grant ? "decisionAgree" : "decisionDecline");
        const char *go = grant ? "decisionGrant" : "decisionSend";
        QTRY_VERIFY(shown(rig, go) && rig.item(go)->isEnabled());
        const QString seen = textOf(rig, "factStateValue");
        const auto human = qtmux::roleaccess::Caller::human();
        QTest::qSleep(3);   // die Bitte trägt ihren Zeitpunkt in Millisekunden
        // Beides im selben Zug, ohne dass die Oberfläche dazwischen zeichnet.
        const bool was = rig.board.blockSignals(silent);
        if (exc) {
            QVERIFY(book.apply(rig.store.hierarchy(), human, ref, Op::DeclineException, a).ok);
            QVERIFY(book.apply(rig.store.hierarchy(), w, ref, Op::RequestException, a).ok);
        } else {
            QVERIFY(book.apply(rig.store.hierarchy(), human, ref, Op::SendBack, {}).ok);
            a.commit = QStringLiteral("fedcba9876543210");
            QVERIFY(book.apply(rig.store.hierarchy(), w, ref, Op::Submit, a).ok);
            a.commit = QString::fromLatin1(kCommit);
            if (what == QLatin1String("commit-back")) QVERIFY(book.apply(rig.store.hierarchy(), w, ref, Op::Submit, a).ok);
        }
        rig.board.blockSignals(was);
        const QString next = keyOf();
        QVERIFY(!next.isEmpty());
        QVERIFY2(next != key, "der neue Eintrag trägt den alten Schlüssel");
        if (silent) {
            QVERIFY(shown(rig, go) && rig.item(go)->isEnabled());
            rig.click(go);
        }
        QTRY_COMPARE(textOf(rig, "decisionMessage"), QStringLiteral("Dieser Eintrag wartet nicht mehr auf Sie."));
        QCOMPARE(keyOf(), next);
        QCOMPARE(textOf(rig, "factStateValue"), seen);   // nicht still der neue Stand
        for (const char *n : {"decisionGrant", "decisionDecline", "decisionSend", "decisionAgree"}) QVERIFY2(!shown(rig, n), n);
        QVERIFY(sceneStill(rig.win));
        if (what == QLatin1String("new-commit") && grant) shoot(rig.win, QStringLiteral("entscheidung-ueberholt"));
        rig.click("decisionLater");
        QTRY_VERIFY(!decision(rig)->property("visible").toBool());
        if (silent) emit rig.board.waitingChanged();
        QTRY_VERIFY(rig.item("waiting-" + next));
        QVERIFY(!rig.item("waiting-" + key));
        // Auch ein „Ja“ auf den alten Eintrag ändert nichts und sagt es.
        QVERIFY(!(grant ? rig.board.grant(key) : rig.board.decline(key)).isEmpty());
        QCOMPARE(keyOf(), next);
    }

    // Freigabe durch eine andere Stelle: Der Text nennt, wen der Kern nennt (`releaseApprovers`).
    void pendingOthersNamesTheApproverFromTheCore()
    {
        using namespace qtmux::hierarchy;
        setDark(false);
        DialogRig rig(3, false);
        QVERIFY(rig.store.upsertFamily({"fam", "Werkstatt"}));
        qtmux::TaskBookStore book(rig.dir.filePath(qtmux::TaskBookStore::fileName()));
        buildRelease(rig, book, ReleaseRule::NextHigher);
        // Projekt in die Familie mit Meta-Coordinator #3 (läuft): Er gibt frei, nicht der Mensch.
        Project p = *rig.store.hierarchy().project("e1");
        p.familyId = "fam";
        QVERIFY(rig.store.upsertProject(gatehelp::old(p)));
        QVERIFY(rig.store.setMembership({uid(3), {NodeKind::Family, "fam"}, Role::MetaCoordinator, {}}));
        QVERIFY(releaseKey(rig).isEmpty());
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        const int id3 = rig.view.session(uid(3)).value("id").toInt();
        QTRY_COMPARE(ov(rig)->property("pendingOthers").toList().size(), 1);
        const QString text = ov(rig)->property("pendingOthers").toList().first().toMap().value("text").toString();
        QVERIFY2(text.endsWith(QStringLiteral("Freigabe durch #%1").arg(id3)), qPrintable(text));
    }

    // Schmale Fläche (Terminalbereich neben der Seitenleiste): nichts läuft unter das Seitenfeld.
    void overviewNarrowStaysInside()
    {
        setDark(false);
        DialogRig rig(9, false);
        buildFull(rig);
        QVERIFY2(openOverview(rig, 860, 700), qPrintable(m_why));
        QQuickItem *canvas = rig.item("canvas");
        QQuickItem *panel = rig.item("waitingPanel");
        QVERIFY(canvas && panel);
        QTRY_VERIFY(rig.item("family-fam") && rig.item("family-fam")->width() > 0);
        const qreal limit = panel->mapToScene(QPointF(0, 0)).x();
        for (const QString &n : {QStringLiteral("family-fam"), QStringLiteral("project-alpha"),
                                 QStringLiteral("project-gamma"), QStringLiteral("roleChip-tester"),
                                 QStringLiteral("trayUnassigned")}) {
            QQuickItem *it = rig.item(n);
            QVERIFY2(it, qPrintable(n));
            const qreal right = it->mapToScene(QPointF(it->width(), 0)).x();
            QVERIFY2(right <= limit, qPrintable(QStringLiteral("%1 endet bei %2, Seitenfeld beginnt bei %3")
                                                    .arg(n).arg(right).arg(limit)));
        }
        QVERIFY(sceneStill(rig.win));
        shoot(rig.win, QStringLiteral("uebersicht-schmal"));
        // Zoom 150 %: die Fläche ist dann noch schmaler gerechnet.
        for (int i = 0; i < 5; ++i) rig.click("zoomIn");
        QTRY_COMPARE(rig.item("zoomLabel")->property("text").toString(), QStringLiteral("150 %"));
        QVERIFY(sceneStill(rig.win));
        for (const QString &n : {QStringLiteral("family-fam"), QStringLiteral("project-alpha"),
                                 QStringLiteral("roleChip-tester"), QStringLiteral("trayUnassigned")}) {
            QQuickItem *it = rig.item(n);
            const qreal right = it->mapToScene(QPointF(it->width(), 0)).x();
            QVERIFY2(right <= limit + 0.5, qPrintable(QStringLiteral("150 %: %1 endet bei %2, Seitenfeld beginnt bei %3")
                                                          .arg(n).arg(right).arg(limit)));
        }
        shoot(rig.win, QStringLiteral("uebersicht-schmal-150"));
    }

    // Breite Schrift (Windows-Runner ohne Schriften, große Systemschrift): Jedes Bedienelement
    // bleibt waagerecht in seiner Fläche, sonst ist es mit der Maus nicht erreichbar.
    void overviewWideFontStaysInside_data()
    {
        QTest::addColumn<int>("width");
        QTest::addColumn<int>("spacing");
        QTest::newRow("1280") << 1280 << 165;
        QTest::newRow("860") << 860 << 165;
        // Ohne Schriften rechnet Qt jedes Zeichen als Kasten von Schrifthöhe (Windows-Runner);
        // die Laufweite 330 % kommt auf den anderen Plattformen dorthin.
        QTest::newRow("1280-kasten") << 1280 << 330;
        QTest::newRow("860-kasten") << 860 << 330;
        // R9: schmale Fläche, Seitenfeld ausklappbar.
        for (int w : {719, 480, 320}) {
            QTest::addRow("%d", w) << w << 100;
            QTest::addRow("%d-kasten", w) << w << 330;
        }
    }
    void overviewWideFontStaysInside()
    {
        QFETCH(int, width);
        QFETCH(int, spacing);
        setDark(false);
        const QFontMetricsF fm(QGuiApplication::font());
        qInfo("Schriftmaße: Familien %d, Ziffer %.1f breit, Zeile %.1f hoch",
              int(QFontDatabase::families().size()), fm.horizontalAdvance(QLatin1Char('1')), fm.height());
        const QFont before = QGuiApplication::font();
        const auto restore = qScopeGuard([&] { QGuiApplication::setFont(before); });
        QFont wide = before;
        wide.setLetterSpacing(QFont::PercentageSpacing, spacing);
        QGuiApplication::setFont(wide);
        DialogRig rig(9, false);
        buildFull(rig);
        QVERIFY2(openOverview(rig, width, 820), qPrintable(m_why));
        QTRY_VERIFY(rig.item(QStringLiteral("waiting-vacancy|project:gamma|coordinator")));
        QVERIFY(sceneStill(rig.win));
        shoot(rig.win, QStringLiteral("uebersicht-breite-schrift-%1-%2").arg(width).arg(spacing));
        QQuickItem *panel = rig.item("waitingPanel");
        QQuickItem *canvas = rig.item("canvas");
        QVERIFY(panel && canvas);
        int seen = 0;
        QStringList outside;
        const std::function<void(QQuickItem *, qreal)> walk = [&](QQuickItem *i, qreal limit) {
            if (!i->isVisible()) return;
            if (i == canvas) limit = canvas->mapToScene(QPointF(canvas->width(), 0)).x();
            // Karten und Kästen begrenzen ihren Inhalt: Was darin steht, ragt nicht hinaus.
            const QString name = i->objectName();
            if (name.startsWith(QLatin1String("family-")) || name.startsWith(QLatin1String("project-"))
                || name.startsWith(QLatin1String("waiting-")) || name == QLatin1String("familyMembers")) {
                const qreal right = i->mapToScene(QPointF(i->width(), 0)).x();
                if (right > limit + 0.5) outside << QStringLiteral("%1 endet bei %2, Grenze %3").arg(name).arg(right).arg(limit);
                limit = qMin(limit, right);
            }
            if (i->inherits("QQuickText")) {
                // Gekürzter Text endet mit „…“ in seiner Breite; Qt zählt dahinter noch eine Laufweite.
                qreal w = i->property("contentWidth").toReal();
                if (i->property("truncated").toBool()) w = qMin(w, i->width());
                if (i->mapToScene(QPointF(w, 0)).x() > limit + 0.5 || (name == QLatin1String("zoomLabel") && w > i->width() + 0.5))
                    outside << QStringLiteral("Text „%1“ endet bei %2, Grenze %3 (Text %4, Element %5 breit, gekürzt %6)")
                                   .arg(i->property("text").toString()).arg(i->mapToScene(QPointF(w, 0)).x()).arg(limit)
                                   .arg(w).arg(i->width()).arg(int(i->property("truncated").toBool()));
            }
            const bool operable = i->inherits("QQuickAbstractButton") || i->inherits("QQuickTextInput")
                || (i->inherits("QQuickMouseArea") && i->isEnabled());
            if (operable && i->width() > 0) {
                ++seen;
                const qreal l = i->mapToScene(QPointF(0, 0)).x();
                const qreal r = i->mapToScene(QPointF(i->width(), 0)).x();
                if (l < -0.5 || r > limit + 0.5)
                    outside << QStringLiteral("%1 „%2“ reicht von %3 bis %4, Grenze %5")
                                   .arg(QString::fromLatin1(i->metaObject()->className()),
                                        i->objectName().isEmpty() ? i->parentItem()->objectName() : i->objectName())
                                   .arg(l).arg(r).arg(limit);
            }
            for (QQuickItem *c : i->childItems()) walk(c, limit);
        };
        walk(rig.win->contentItem(), rig.win->width());
        const bool narrow = width < 720;
        QCOMPARE(panel->isVisible(), !narrow);
        if (narrow) {
            // Ausgeklappt liegt das Feld über der Fläche; auch darin ragt nichts hinaus.
            QCOMPARE(canvas->width(), qreal(width));
            rig.click("panelToggle");
            QTRY_VERIFY(panel->isVisible());
            QVERIFY(sceneStill(rig.win));
            shoot(rig.win, QStringLiteral("uebersicht-breite-schrift-%1-%2-feld").arg(width).arg(spacing));
            walk(panel, rig.win->width());
        } else {
            QCOMPARE(canvas->mapToScene(QPointF(canvas->width(), 0)).x(), panel->mapToScene(QPointF(0, 0)).x());
        }
        QVERIFY2(seen > 15, qPrintable(QString::number(seen)));   // die Suche findet etwas
        QVERIFY2(outside.isEmpty(), qPrintable(outside.join(QStringLiteral("; "))));
    }

    // R9: Schmale Fläche bedienen: Knopf mit Zahl, Esc schließt erst das Feld, „Rolle zuweisen …“
    // gibt die Fläche frei, der Dialog passt ins Fenster, breiter gezogen ist alles wie zuvor.
    void overviewNarrowPanelFoldsOut()
    {
        setDark(false);
        DialogRig rig(9, false);
        buildFull(rig);
        QVERIFY2(openOverview(rig, 400, 700), qPrintable(m_why));
        QQuickItem *panel = rig.item("waitingPanel");
        QTRY_VERIFY(rig.item("panelToggle")->property("text").toString().contains(QStringLiteral("(1)")));
        QVERIFY(!panel->isVisible());
        rig.click("panelToggle");
        QTRY_VERIFY(panel->isVisible());
        ov(rig)->forceActiveFocus();
        QTest::keyClick(rig.win, Qt::Key_Escape);
        QTRY_VERIFY(!panel->isVisible());
        QVERIFY(!rig.root->property("closed").toBool());
        rig.click("panelToggle");
        rig.click("assign-vacancy|project:gamma|coordinator");
        QTRY_VERIFY(!panel->isVisible());
        QCOMPARE(ov(rig)->property("filterText").toString(), QStringLiteral("Gamma"));
        QTRY_VERIFY(rig.item("card-" + uid(9)));
        rig.win->resize(1000, 700);
        QTRY_VERIFY(panel->isVisible() && !rig.item("panelToggle")->isVisible());
    }
    // R11: Der Dialog nennt die Folgen für offene Aufträge, bevor sie eintreten. Kommt ein Auftrag
    // dazu, während der Dialog offen ist, zeigt der erste Klick die neue Folge und ändert nichts.
    void dialogNamesConsequencesBeforeApplying()
    {
        using qtmux::roleaccess::Caller;
        setDark(false);
        DialogRig rig;
        qtmux::TaskBookStore book(rig.dir.filePath(qtmux::TaskBookStore::fileName()));
        book.setSaveDelayMs(0);
        book.load();
        rig.view.setBookForTest(&book);
        const auto &h = rig.store.hierarchy();
        QVERIFY(book.assign(h, Caller::session(uid(1)), uid(2), "Bauen", {}).ok);
        QVERIFY2(openDialog(rig, uid(2) + "|||"), qPrintable(m_why));
        QQuickItem *label = rig.item("consequencesLabel");
        QVERIFY(label);
        QVERIFY(!label->isVisible());   // so, wie es ist, bleibt nichts zurück
        rig.click("role-none");
        QTRY_VERIFY(label->isVisible());
        QVERIFY2(label->property("text").toString().contains(QStringLiteral("verwaist gelten: 1.")), qPrintable(label->property("text").toString()));
        shoot(rig.win, QStringLiteral("dialog-folgen"));
        QVERIFY(book.assign(h, Caller::session(uid(1)), uid(2), "Noch einer", {}).ok);
        rig.click("applyButton");
        QTRY_VERIFY(label->property("text").toString().contains(QStringLiteral("verwaist gelten: 2.")));
        QVERIFY(rig.dlg->property("visible").toBool());
        QCOMPARE(int(h.membershipOf(uid(2))->role), int(qtmux::hierarchy::Role::Worker));
        rig.click("applyButton");
        QTRY_VERIFY(!rig.dlg->property("visible").toBool());
        QCOMPARE(int(h.membershipOf(uid(2))->role), int(qtmux::hierarchy::Role::None));
    }
    // Verliert ein Prüfschritt seinen letzten Prüfer, geht das auch ohne offene Aufträge nicht still: ein Satz und ein
    // Häkchen, das nur für genau diese Wahl gilt.
    void takingTheLastCheckerNeedsATick()
    {
        using namespace qtmux::hierarchy;
        setDark(false);
        DialogRig rig;
        const auto &h = rig.store.hierarchy();
        Project a = *h.project("alpha");
        a.gates = {Gate{GateKind::Test, {}, "g1", "Gerät %2", {}}};
        QVERIFY(rig.store.upsertProject(a));
        for (const Membership &m : h.memberships())
            if (m.role == Role::Tester) rig.store.clearMembership(m.sessionUid);
        const Membership was{uid(2), {NodeKind::Project, "alpha"}, Role::Tester, {}};
        QVERIFY(rig.store.setMembership(was));
        QVERIFY2(openDialog(rig, uid(2) + "|||"), qPrintable(m_why));
        QVERIFY(!rig.item("blockedLabel")->isVisible());
        QQuickItem *tick = rig.item("blockedCheck"), *apply = rig.item("applyButton");
        const auto role = [&] { const auto m = h.membershipOf(uid(2)); return m ? m->role : Role::None; };
        rig.click("role-worker");
        QTRY_VERIFY(rig.item("blockedLabel")->isVisible() && tick->isVisible());
        QCOMPARE(rig.item("blockedLabel")->property("text").toString(),
                 QStringLiteral("Der Prüfschritt „Gerät %2“ in „%1“ hat danach keinen Prüfer mehr. Jeder Auftrag bleibt daran stehen.").replace(QStringLiteral("%1"), a.name));
        QVERIFY(dialogsSettled(rig.dlg) && !apply->isEnabled());
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "apply"));       // auch nicht über Enter
        QCOMPARE(int(role()), int(Role::Tester));
        tick->setProperty("checked", true);
        QTRY_VERIFY(apply->isEnabled());
        shoot(rig.win, QStringLiteral("dialog-letzter-pruefer"));
        // Andere Wahl, gleicher Satz: Das Häkchen beginnt neu.
        rig.click("role-none");
        QTRY_VERIFY(!tick->property("checked").toBool() && !apply->isEnabled());
        // Gibt es einen zweiten Tester, fällt die Frage weg.
        QVERIFY(rig.store.setMembership({uid(3), {NodeKind::Project, "alpha"}, Role::Tester, {}}));
        QTRY_VERIFY(!tick->isVisible());
        rig.store.clearMembership(uid(3));
        QTRY_VERIFY(tick->isVisible() && !tick->property("checked").toBool());
        tick->setProperty("checked", true);
        QVERIFY(dialogsSettled(rig.dlg));
        rig.click("applyButton");
        QTRY_VERIFY(!rig.dlg->property("visible").toBool());
        QCOMPARE(int(role()), int(Role::None));
    }
    // Sperrt ein fehlendes Häkchen den Hauptknopf, ist es ohne Rollen zu sehen: kleinstes Fenster, auch mit breiten Zeichen.
    void theTickIsNeverOutOfSight_data()
    {
        QTest::addColumn<int>("extra");
        QTest::newRow("normal") << 0;
        QTest::newRow("breit") << 6;
    }
    void theTickIsNeverOutOfSight()
    {
        using namespace qtmux::hierarchy;
        QFETCH(int, extra);
        setDark(false);
        const QFont before = QGuiApplication::font();
        const auto restore = qScopeGuard([&] { QGuiApplication::setFont(before); qtmux::HierarchyStore::setInstance(nullptr); qtmux::TaskBookStore::setInstance(nullptr); });
        QFont wide = before;
        if (extra > 0) wide.setLetterSpacing(QFont::AbsoluteSpacing, extra);
        QGuiApplication::setFont(wide);
        DialogRig rig(9, false);
        buildFull(rig);
        qtmux::HierarchyStore::setInstance(&rig.store);
        qtmux::TaskBookStore book(rig.dir.filePath(qtmux::TaskBookStore::fileName()));
        book.setSaveDelayMs(0);
        book.load();
        qtmux::TaskBookStore::setInstance(&book);
        for (int i = 0; i < 6; ++i) QVERIFY(book.assign(rig.store.hierarchy(), qtmux::roleaccess::Caller::session(uid(4)), uid(1), QStringLiteral("Auftrag %1 mit einem längeren Titel").arg(i), {}).ok);
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        rig.win->resize(720, 620);
        const auto shown = [&](const char *dialog, const char *tick, const char *apply) {
            rig.dlg = rig.root->property(dialog).value<QObject *>();
            if (!QTest::qWaitFor([&] { return rig.dlg->property("opened").toBool(); }) || !sceneStill(rig.win)) return QStringLiteral("nicht offen");
            shoot(rig.win, QStringLiteral("haekchen-%1-%2").arg(QString::fromLatin1(dialog), QString::fromLatin1(QTest::currentDataTag())));
            QQuickItem *t = rig.item(tick), *a = rig.item(apply);
            if (!t || !t->isVisible() || a->isEnabled()) return QStringLiteral("Häkchen fehlt");
            const QRectF r = t->mapRectToScene(QRectF(0, 0, t->width(), t->height())), k = a->mapRectToScene(QRectF(0, 0, a->width(), a->height()));
            if (r.height() < 14 || !QRectF(0, 0, 720, 620).contains(r) || !QRectF(0, 0, 720, 620).contains(k) || r.bottom() > k.top())
                return QStringLiteral("Häkchen %1..%2, Knopf %3..%4").arg(r.top()).arg(r.bottom()).arg(k.top()).arg(k.bottom());
            for (QQuickItem *p = t->parentItem(); p; p = p->parentItem())
                if (p->clip() && !p->mapRectToScene(QRectF(0, 0, p->width(), p->height())).adjusted(-1, -1, 1, 1).contains(r)) return QStringLiteral("abgeschnitten");
            QMetaObject::invokeMethod(rig.dlg, "close");
            return QTest::qWaitFor([&] { return !rig.dlg->property("visible").toBool(); }) ? QString() : QStringLiteral("schließt nicht");
        };
        QObject *d = rig.root->property("dlg").value<QObject *>();
        QVERIFY(QMetaObject::invokeMethod(d, "openFor", Q_ARG(QVariant, uid(8)), Q_ARG(QVariant, "none"), Q_ARG(QVariant, ""), Q_ARG(QVariant, "none")));
        QCOMPARE(shown("dlg", "blockedCheck", "applyButton"), QString());
        d = rig.root->property("fam").value<QObject *>();
        QVERIFY(QMetaObject::invokeMethod(d, "openMoveTo", Q_ARG(QVariant, "alpha"), Q_ARG(QVariant, "fam"), Q_ARG(QVariant, "Alpha"), Q_ARG(QVariant, "")));
        QCOMPARE(shown("fam", "familyBlockedCheck", "familyApply"), QString());
        d = rig.root->property("deleting").value<QObject *>();
        QVERIFY(QMetaObject::invokeMethod(d, "openForFamily", Q_ARG(QVariant, "fam"), Q_ARG(QVariant, QVariantMap())));
        QCOMPARE(shown("deleting", "dissolveBlockedCheck", "projectDeleteConfirm"), QString());
    }
    void dialogFitsANarrowWindow_data()
    {
        QTest::addColumn<int>("spacing");
        QTest::newRow("normal") << 100;
        QTest::newRow("kasten") << 330;   // so breit zeichnet ein System ohne Schriften
    }
    void dialogFitsANarrowWindow()
    {
        QFETCH(int, spacing);
        setDark(false);
        const QFont before = QGuiApplication::font();
        const auto restore = qScopeGuard([&] { QGuiApplication::setFont(before); });
        QFont wide = before;
        wide.setLetterSpacing(QFont::PercentageSpacing, spacing);
        QGuiApplication::setFont(wide);
        DialogRig rig;
        QVERIFY2(openDialog(rig, uid(2) + "|||"), qPrintable(m_why));
        rig.win->resize(320, 700);
        QTRY_COMPARE(rig.dlg->property("width").toReal(), 304.0);
        QVERIFY(sceneStill(rig.win));
        shoot(rig.win, QStringLiteral("dialog-schmal"));
        for (const char *n : {"nodeBox", "role-worker", "applyButton", "cancelButton", "capabilities"}) {
            QQuickItem *it = rig.item(n);
            QVERIFY2(it, n);
            const qreal l = it->mapToScene(QPointF(0, 0)).x(), r = it->mapToScene(QPointF(it->width(), 0)).x();
            QVERIFY2(l >= 8 && r <= 312, qPrintable(QStringLiteral("%1: %2 bis %3").arg(QString::fromLatin1(n)).arg(l).arg(r)));
        }
    }

    // In einem niedrigen Fenster rollt der obere Teil; Knöpfe und Meldungen bleiben im Fenster und
    // bedienbar, und die Tastatur rollt das Feld mit Fokus in die Sicht.
    void dialogFitsALowWindow()
    {
        setDark(false);
        DialogRig rig;
        QVERIFY2(openDialog(rig, uid(2) + "|||"), qPrintable(m_why));
        QQuickItem *scroll = rig.item("body");
        QVERIFY(scroll);
        QVERIFY(sceneStill(rig.win));
        QVERIFY(!scroll->property("interactive").toBool());   // passt er, ist alles wie immer
        const auto bar = [&] { return scroll->findChild<QQuickItem *>(QStringLiteral("bodyScrollBar")); };
        QVERIFY(bar() && !bar()->isVisible());
        rig.win->resize(560, 360);
        QTRY_COMPARE(rig.dlg->property("height").toReal(), 344.0);
        QVERIFY(sceneStill(rig.win));
        shoot(rig.win, QStringLiteral("dialog-niedrig"));
        QVERIFY(scroll->property("interactive").toBool() && bar()->isVisible());
        for (const char *n : {"applyButton", "cancelButton"}) {
            const QPointF end = rig.item(n)->mapToScene(QPointF(0, rig.item(n)->height()));
            QVERIFY2(end.y() <= 352, qPrintable(QStringLiteral("%1 endet bei %2").arg(QString::fromLatin1(n)).arg(end.y())));
        }
        QQuickItem *last = rig.item("role-tester");
        rig.win->resize(560, 280);
        QTRY_COMPARE(rig.dlg->property("height").toReal(), 264.0);
        QVERIFY(sceneStill(rig.win));
        const auto seen = [&] {
            const qreal y = last->mapToItem(scroll, QPointF(0, 0)).y();
            return y >= -0.5 && y + last->height() <= scroll->height() + 0.5;
        };
        QVERIFY2(!seen(), "Positivkontrolle: Die Zeile muss erst außer Sicht sein");
        last->forceActiveFocus(Qt::TabFocusReason);
        if (rig.win->isActive()) QTRY_VERIFY(seen());
        else qInfo("Das Fenster ist nicht aktiv; dass der Fokus hinrollt, ist hier nicht geprüft.");
        rig.click("role-tester");
        rig.click("applyButton");
        QTRY_COMPARE(rig.roleOf(2), qtmux::hierarchy::Role::Tester);
    }

    // Lange Meldungen im sehr niedrigen Fenster: Die Knöpfe bleiben im Bild, und von den Folgen sieht
    // man immer etwas, bevor man übernimmt.
    void buttonsStayWithLongMessages_data()
    {
        QTest::addColumn<QString>("dialog");
        QTest::addColumn<QSize>("size");
        QTest::addColumn<int>("bigger");
        for (const char *d : {"role", "family", "move"}) {
            QTest::addRow("%s-560x220", d) << QString::fromLatin1(d) << QSize(560, 220) << 0;
            QTest::addRow("%s-560x200", d) << QString::fromLatin1(d) << QSize(560, 200) << 0;
            QTest::addRow("%s-560x220-schrift", d) << QString::fromLatin1(d) << QSize(560, 220) << 4;   // zwei Stufen
            QTest::addRow("%s-umbruch", d) << QString::fromLatin1(d) << QSize(240, 260) << 0;
            QTest::addRow("%s-560x220-kaesten", d) << QString::fromLatin1(d) << QSize(560, 220) << -11;   // Pixel je Zeichen dazu
            QTest::addRow("%s-560x220-schrift-kaesten", d) << QString::fromLatin1(d) << QSize(560, 220) << -111;   // beides
            // So breit wie auf einem Rechner ohne Schriften (12 px je Zeichen plus 11): Die Knöpfe stehen untereinander.
            QTest::addRow("%s-560x220-leere-kaesten", d) << QString::fromLatin1(d) << QSize(560, 220) << -18;
            QTest::addRow("%s-560x220-schrift-leere-kaesten", d) << QString::fromLatin1(d) << QSize(560, 220) << -118;
        }
    }
    void buttonsStayWithLongMessages()
    {
        QFETCH(QString, dialog);
        QFETCH(QSize, size);
        QFETCH(int, bigger);
        const QFont before = QGuiApplication::font();
        // Ohne Schriften (Windows-Runner) meldet Qt -1; daraus würde eine Schrift von 3 px.
        const int base = QFontInfo(before).pixelSize() > 0 ? QFontInfo(before).pixelSize() : 13;
        const auto restore = qScopeGuard([&] { QGuiApplication::setFont(before); });
        if (bigger < 0) {
            QFont f = before;
            f.setLetterSpacing(QFont::AbsoluteSpacing, -bigger % 100);
            if (bigger < -100) f.setPixelSize(base + 4);
            QGuiApplication::setFont(f);
        }
        if (bigger > 0) {
            QFont f = before;
            f.setPixelSize(base + bigger);
            QGuiApplication::setFont(f);
        }
        setDark(false);
        DialogRig rig(9, false);
        buildFull(rig);
        QVERIFY2(openOverview(rig, 560, 700), qPrintable(m_why));
        const bool role = dialog == QLatin1String("role");
        QObject *dlg = role ? rig.dlg : rig.root->property("fam").value<QObject *>();
        if (role) QVERIFY(QMetaObject::invokeMethod(dlg, "openFor", Q_ARG(QVariant, uid(2)), Q_ARG(QVariant, QString()),
                                                    Q_ARG(QVariant, QString()), Q_ARG(QVariant, QString())));
        else if (dialog == QLatin1String("family")) QVERIFY(QMetaObject::invokeMethod(dlg, "openCreate"));
        else QVERIFY(QMetaObject::invokeMethod(dlg, "openMove", Q_ARG(QVariant, QStringLiteral("alpha")),
                                               Q_ARG(QVariant, QStringLiteral("fam")), Q_ARG(QVariant, QStringLiteral("Alpha"))));
        QTRY_VERIFY(dlg->property("opened").toBool());
        QStringList five;
        for (int i = 1; i <= 5; ++i) five << QStringLiteral("Folge %1: Ein offener Auftrag verliert mit dieser Änderung seinen Prüfer und wartet.").arg(i);
        const QString text = five.join(QLatin1Char('\n'));
        dlg->setProperty("error", text);
        if (role) dlg->setProperty("consequences", text);
        else if (dialog == QLatin1String("move")) dlg->setProperty("plan", QVariantMap{{"ok", true}, {"text", text}});
        rig.win->resize(size);
        QTRY_COMPARE(rig.win->height(), size.height());
        QVERIFY(sceneStill(rig.win));
        shoot(rig.win, QStringLiteral("niedrig-meldungen-") + QString::fromLatin1(QTest::currentDataTag()));
        const QStringList buttons = role ? QStringList{"applyButton", "cancelButton"} : QStringList{"familyApply", "familyCancel"};
        for (const QString &n : buttons) {
            QQuickItem *b = rig.item(n);
            const QRectF r = b->mapRectToScene(QRectF(0, 0, b->width(), b->height()));
            qInfo().noquote() << n << "von" << r.top() << "bis" << r.bottom();
            QVERIFY2(r.top() >= 0 && r.bottom() <= size.height() - 8, qPrintable(QStringLiteral("%1: %2 bis %3").arg(n).arg(r.top()).arg(r.bottom())));
        }
        // Von Eingabe und Meldung ist je ein Stück zu sehen, beide rollen.
        auto *holder = dlg->property("contentItem").value<QQuickItem *>();
        for (const char *n : {"body", "messages"}) {
            auto *part = findItem(holder, QString::fromLatin1(n));
            QVERIFY(part);
            QVERIFY2(part->isVisible() && part->height() >= 16, qPrintable(QStringLiteral("%1: %2 px").arg(QString::fromLatin1(n)).arg(part->height())));
        }
        QVERIFY(findItem(holder, QStringLiteral("messages"))->property("interactive").toBool());
        // Bei genug Platz ist nichts gekürzt. Mit den breiten Kästen nur eine Folge: Fünf sind damit höher
        // als jedes Fenster, das ein Bildschirm zulässt.
        if (bigger < 0) {
            dlg->setProperty("error", five.first());
            if (role) dlg->setProperty("consequences", five.first());
            else if (dialog == QLatin1String("move")) dlg->setProperty("plan", QVariantMap{{"ok", true}, {"text", five.first()}});
        }
        rig.win->resize(560, 2000);
        QTRY_COMPARE(rig.win->height(), 2000);
        QTRY_VERIFY(!findItem(holder, QStringLiteral("messages"))->property("interactive").toBool());
        QVERIFY(!findItem(holder, QStringLiteral("body"))->property("interactive").toBool());
    }

    // Filter nach Text und nach Rolle, „Alles einklappen“, Zoom 50–150 %.
    void overviewFilterCollapseZoom()
    {
        setDark(false);
        DialogRig rig(9, false);
        buildFull(rig);
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        auto visibleCard = [&](int n) { QQuickItem *c = rig.item("card-" + uid(n)); return c && c->isVisible(); };
        QTRY_VERIFY(visibleCard(2) && visibleCard(7));
        QQuickItem *filter = rig.item("filterField");
        QVERIFY(filter);
        filter->forceActiveFocus();
        typeText(rig.win, "Tester");   // Rolle
        QTRY_VERIFY(!visibleCard(2));
        QVERIFY(visibleCard(8));
        QVERIFY(!rig.item("project-gamma"));                     // kein Treffer, Karte weg
        shoot(rig.win, QStringLiteral("uebersicht-gefiltert"));
        QTest::keyClick(rig.win, Qt::Key_Escape);               // leert erst das Feld
        QTRY_VERIFY(visibleCard(2));
        QVERIFY(!rig.root->property("closed").toBool());
        typeText(rig.win, "Sitzung 7");  // Text
        QTRY_VERIFY(!visibleCard(2));
        QVERIFY(visibleCard(7));
        QTest::keyClick(rig.win, Qt::Key_Escape);
        QTRY_VERIFY(visibleCard(2));

        rig.click("collapseAll");
        QTRY_VERIFY(ov(rig)->property("allCollapsed").toBool());
        QTRY_VERIFY(!rig.item("taskCount-gamma")->property("truncated").toBool());
        QTRY_COMPARE(rig.item("taskCount-alpha")->property("text").toString(),
                     QStringLiteral("0 Aufträge · 0 zur Prüfung · 0 freigegeben"));
        QTRY_VERIFY(!visibleCard(2));
        shoot(rig.win, QStringLiteral("uebersicht-eingeklappt"));
        rig.click("collapseAll");
        QTRY_VERIFY(!ov(rig)->property("allCollapsed").toBool());
        QTRY_VERIFY(visibleCard(2));

        QQuickItem *label = rig.item("zoomLabel");
        for (int i = 0; i < 8; ++i) rig.click("zoomIn");
        QTRY_COMPARE(label->property("text").toString(), QStringLiteral("150 %"));
        QVERIFY(!rig.item("zoomIn")->isEnabled());
        QVERIFY(sceneStill(rig.win));
        shoot(rig.win, QStringLiteral("uebersicht-zoom-150"));
        for (int i = 0; i < 12; ++i) rig.click("zoomOut");
        QTRY_COMPARE(label->property("text").toString(), QStringLiteral("50 %"));
        QVERIFY(!rig.item("zoomOut")->isEnabled());
        // Linie „steuert“ bleibt nach der Skalierung mindestens einen Bildpunkt stark.
        QQuickItem *stem = rig.item("steuertStem");
        QVERIFY(stem);
        QCOMPARE(stem->width() * ov(rig)->property("zoom").toReal(), 1.0);
        QVERIFY(sceneStill(rig.win));
        shoot(rig.win, QStringLiteral("uebersicht-zoom-50"));
    }

    // --- QTMUX-220: Die Übersicht bleibt, wo der Mensch hingerollt hat ----------------------------------------------
private:
    /// Zwei Familien mit je drei Projekten und sechs lose Projekte, je ein Coordinator und zwei Worker; Sitzung 37 und 38
    /// ohne Projekt. Wer oben und wer unten steht, folgt der Nummer.
    static void buildMany(DialogRig &rig, qtmux::TaskBookStore &book)
    {
        using namespace qtmux::hierarchy;
        for (const char *f : {"f1", "f2"}) QVERIFY(rig.store.upsertFamily({f, QStringLiteral("Familie ") + f}));
        for (int i = 0; i < 12; ++i) {
            Project p;
            p.id = QStringLiteral("p%1").arg(i, 2, 10, QLatin1Char('0'));
            p.name = QStringLiteral("Projekt ") + p.id;
            p.familyId = i < 3 ? "f1" : i < 6 ? "f2" : "";
            p.gates = {{GateKind::Test, {}}};
            QVERIFY(rig.store.upsertProject(gatehelp::old(p)));
            for (int k = 0; k < 3; ++k)
                QVERIFY(rig.store.setMembership({uid(3 * i + k + 1), {NodeKind::Project, p.id}, k ? Role::Worker : Role::Coordinator, {}}));
        }
        book.setSaveDelayMs(0);
        book.load();
        rig.board.setStoresForTest(&rig.store, &book);
    }
    static qtmux::Session *session(DialogRig &rig, int n) { return qobject_cast<qtmux::Session *>(rig.sessions.sessionAt(n - 1)); }
    static QQuickItem *panelArea(DialogRig &rig)
    {
        for (QQuickItem *c : rig.item("waitingPanel")->childItems())
            if (c->inherits("QQuickFlickable")) return c;
        return nullptr;
    }
    static qreal yOf(QQuickItem *area) { return area->property("contentY").toReal(); }
    static qreal mostOf(QQuickItem *area) { return area->property("contentHeight").toReal() - area->height(); }
    /// Alles mit einem Namen, der so anfängt, und seine Lage im Fenster.
    static void collect(QQuickItem *root, const QString &prefix, QList<QPointer<QQuickItem>> *out)
    {
        if (root->isVisible() && root->objectName().startsWith(prefix)) out->append(root);
        for (QQuickItem *c : root->childItems()) collect(c, prefix, out);
    }
    static QList<QPointer<QQuickItem>> all(QQuickItem *root, const char *prefix)
    {
        QList<QPointer<QQuickItem>> l;
        collect(root, QString::fromLatin1(prefix), &l);
        return l;
    }
    static QQuickItem *firstSeen(QQuickItem *area, const char *prefix)
    {
        QQuickItem *best = nullptr;
        qreal at = area->height();
        for (const auto &i : all(area, prefix)) {
            const qreal y = i->mapToItem(area, QPointF()).y();
            if (y >= 0 && y < at) { at = y; best = i; }
        }
        return best;
    }
    static qtmux::taskbook::TaskRef give(DialogRig &rig, qtmux::TaskBookStore &book, int from, int to, const QString &title)
    {
        return book.assign(rig.store.hierarchy(), qtmux::roleaccess::Caller::session(uid(from)), uid(to), title, {}).task.ref;
    }
    static bool startTask(DialogRig &rig, qtmux::TaskBookStore &book, int n, const qtmux::taskbook::TaskRef &ref, bool submit)
    {
        const auto w = qtmux::roleaccess::Caller::session(uid(n));
        qtmux::taskbook::OpArgs a;
        a.commit = QString::fromLatin1(kCommit);
        return book.apply(rig.store.hierarchy(), w, ref, qtmux::taskbook::Op::Start, {}).ok
               && (!submit || book.apply(rig.store.hierarchy(), w, ref, qtmux::taskbook::Op::Submit, a).ok);
    }

private slots:
    void overviewStaysWhereItIsScrolled_data()
    {
        QTest::addColumn<QString>("change");
        QTest::addColumn<int>("h");
        QTest::addColumn<bool>("moving");
        for (const char *c : {"title", "sign", "gone", "task", "taskDone", "stage"})
            for (int h : {360, 820})
                for (bool moving : {false, true})
                    QTest::newRow(qPrintable(QStringLiteral("%1, %2 hoch%3").arg(QLatin1String(c)).arg(h).arg(moving ? ", im Schwung" : "")))
                        << QString::fromLatin1(c) << h << moving;
    }
    void overviewStaysWhereItIsScrolled()
    {
        QFETCH(QString, change);
        QFETCH(int, h);
        QFETCH(bool, moving);
        setDark(false);
        DialogRig rig(38, false);
        qtmux::TaskBookStore book(rig.dir.filePath(qtmux::TaskBookStore::fileName()));
        buildMany(rig, book);
        const auto ref = give(rig, book, 1, 2, "Erster");
        QVERIFY(startTask(rig, book, 2, ref, false));
        QVERIFY2(openOverview(rig, h == 360 ? 700 : 1280, h), qPrintable(m_why));
        QQuickItem *area = rig.item("canvas");
        QVERIFY(sceneStill(rig.win));
        QVERIFY2(mostOf(area) > 600, qPrintable(QStringLiteral("Positivkontrolle, genug zu rollen: %1 (Inhalt %2, Fläche %3)").arg(mostOf(area)).arg(area->property("contentHeight").toReal()).arg(area->height())));
        area->setProperty("contentY", mostOf(area) - 120);
        QVERIFY(sceneStill(rig.win));
        const auto cards = all(area, "card-");
        QVERIFY(cards.size() >= 38);
        if (moving) {
            area->setProperty("contentY", mostOf(area) / 2);
            QVERIFY(QMetaObject::invokeMethod(area, "flick", Q_ARG(qreal, 0), Q_ARG(qreal, -900)));
            QTRY_VERIFY(area->property("moving").toBool() && yOf(area) > mostOf(area) / 2 + 5);
        }
        const qreal y = yOf(area);
        QPointer<QQuickItem> seen = firstSeen(area, "card-");
        QVERIFY(seen);
        const qreal at = seen->mapToScene(QPointF()).y();
        const int rebuilds = ov(rig)->property("rebuilds").toInt();
        const int rev = ov(rig)->property("boardRev").toInt();

        if (change == "title") session(rig, 2)->setTitle("Ein ganz anderer Name");
        else if (change == "sign") session(rig, 1)->setTitle(QStringLiteral("⠂ Sitzung 1"));
        else if (change == "gone") rig.sessions.closeSession(1);
        else if (change == "task") QVERIFY(give(rig, book, 1, 3, "Zweiter").number > 0);
        else if (change == "taskDone") QVERIFY(book.apply(rig.store.hierarchy(), qtmux::roleaccess::Caller::session(uid(1)), ref, qtmux::taskbook::Op::Withdraw, {}).ok);
        else { qtmux::taskbook::OpArgs a; a.commit = QString::fromLatin1(kCommit);
               QVERIFY(book.apply(rig.store.hierarchy(), qtmux::roleaccess::Caller::session(uid(2)), ref, qtmux::taskbook::Op::Submit, a).ok); }

        QTRY_VERIFY(ov(rig)->property("rebuilds").toInt() > rebuilds || ov(rig)->property("boardRev").toInt() > rev);
        QTRY_VERIFY(!area->property("moving").toBool());
        QVERIFY(sceneStill(rig.win));
        if (moving) QVERIFY2(yOf(area) >= y - 1, qPrintable(QStringLiteral("von %1 auf %2").arg(y).arg(yOf(area))));
        else if (!change.startsWith("task")) QCOMPARE(yOf(area), y);
        for (const auto &c : cards) QVERIFY2(c, "eine Karte wurde neu gebaut");
        QCOMPARE(all(area, "card-").size(), cards.size());
        if (moving) return;
        if (change.startsWith("task")) {
            QCOMPARE(seen->mapToScene(QPointF()).y(), at);         // oben wird es höher oder niedriger, hier bleibt es stehen
            QVERIFY(qAbs(yOf(area) - y) > 5);
        } else {
            QCOMPARE(seen->mapToScene(QPointF()).y(), at);
        }
    }

    // Eine Karte oder ein ganzes Projekt kommt oben dazu oder geht: Was man sieht, bleibt an seiner Stelle.
    void whatIsSeenStaysWhenACardComesOrGoes_data()
    {
        QTest::addColumn<int>("h");
        QTest::addColumn<qreal>("zoom");
        QTest::newRow("klein") << 360 << 1.0;
        QTest::newRow("normal") << 820 << 1.0;
        QTest::newRow("klein, 150 %") << 360 << 1.5;
        QTest::newRow("normal, 50 %") << 500 << 0.5;
    }
    void whatIsSeenStaysWhenACardComesOrGoes()
    {
        using namespace qtmux::hierarchy;
        QFETCH(int, h);
        QFETCH(qreal, zoom);
        setDark(false);
        DialogRig rig(38, false);
        qtmux::TaskBookStore book(rig.dir.filePath(qtmux::TaskBookStore::fileName()));
        buildMany(rig, book);
        QVERIFY2(openOverview(rig, 700, h), qPrintable(m_why));
        ov(rig)->setProperty("zoom", zoom);
        QQuickItem *area = rig.item("canvas");
        QVERIFY(sceneStill(rig.win));
        // Mit Absicht krumm, wie nach dem Trackpad: Ändert sich die Höhe, rundet Flickable die Stelle selbst.
        area->setProperty("contentY", std::floor(mostOf(area) * 0.6) + 0.2);
        QVERIFY(sceneStill(rig.win));
        QPointer<QQuickItem> seen = firstSeen(area, "card-");
        QVERIFY(seen);
        const qreal at = seen->mapToScene(QPointF()).y();
        const auto stays = [&](const char *what, qreal before) {
            QVERIFY(sceneStill(rig.win));
            QVERIFY2(seen, what);
            QVERIFY2(qAbs(seen->mapToScene(QPointF()).y() - at) < 1, qPrintable(QStringLiteral("%1: von %2 nach %3")
                     .arg(QString::fromUtf8(what)).arg(at).arg(seen->mapToScene(QPointF()).y())));
            QVERIFY2(qAbs(yOf(area) - before) > 5, what);      // Positivkontrolle: Darüber hat sich die Höhe geändert
        };
        qreal y = yOf(area);
        QVERIFY(rig.store.setMembership({uid(37), {NodeKind::Project, "p01"}, Role::Worker, {}}));
        QTRY_VERIFY(findItem(rig.item("project-p01"), "card-" + uid(37)));
        stays("Karte dazu", y);
        y = yOf(area);
        QVERIFY(rig.view.assign(uid(37), "none", {}, {}).isEmpty());
        QTRY_VERIFY(!findItem(rig.item("project-p01"), "card-" + uid(37)));
        stays("Karte weg", y);
        y = yOf(area);
        Project p = *rig.store.hierarchy().project("p02");
        p.familyId.clear();
        QVERIFY(rig.store.upsertProject(p));        // aus der Familie oben hinaus
        QTRY_VERIFY(!findItem(rig.item("family-f1"), "project-p02"));
        QVERIFY(sceneStill(rig.win));
        QVERIFY(seen);
        // Zwei Änderungen kurz hintereinander, bevor das Bild die erste gezeichnet hat.
        const qreal at2 = seen->mapToScene(QPointF()).y();
        const auto ref = give(rig, book, 1, 2, "Zugleich");
        QVERIFY(ref.number > 0);
        QVERIFY(rig.store.setMembership({uid(38), {NodeKind::Project, "p00"}, Role::Worker, {}}));
        QTRY_VERIFY(findItem(rig.item("project-p00"), "card-" + uid(38)));
        QVERIFY(sceneStill(rig.win));
        QVERIFY2(qAbs(seen->mapToScene(QPointF()).y() - at2) < 1, qPrintable(QStringLiteral("zugleich: von %1 nach %2").arg(at2).arg(seen->mapToScene(QPointF()).y())));

        // Rollt gleich nach einer Änderung etwas anderes, etwa das Programm selbst, gilt dessen Stelle.
        QVERIFY(rig.view.assign(uid(38), "none", {}, {}).isEmpty());
        QTRY_VERIFY(!findItem(rig.item("project-p00"), "card-" + uid(38)));
        area->setProperty("contentY", std::round(mostOf(area) / 3));
        QPointer<QQuickItem> there = firstSeen(area, "card-");
        QVERIFY(there);
        const qreal at3 = there->mapToScene(QPointF()).y();
        QVERIFY(rig.store.setMembership({uid(38), {NodeKind::Project, "p00"}, Role::Worker, {}}));
        QTRY_VERIFY(findItem(rig.item("project-p00"), "card-" + uid(38)));
        QVERIFY(sceneStill(rig.win));
        QVERIFY2(qAbs(there->mapToScene(QPointF()).y() - at3) < 1, qPrintable(QStringLiteral("nach fremdem Rollen: von %1 nach %2").arg(at3).arg(there->mapToScene(QPointF()).y())));

        // Auch wenn danach nur noch das Layout nachrechnet, hier wegen einer anderen Vergrößerung.
        QVERIFY(rig.view.assign(uid(38), "none", {}, {}).isEmpty());
        QTRY_VERIFY(!findItem(rig.item("project-p00"), "card-" + uid(38)));
        const qreal own = std::round(mostOf(area) / 4);
        area->setProperty("contentY", own);
        ov(rig)->setProperty("zoom", zoom + 0.1);
        QVERIFY(sceneStill(rig.win));
        QCOMPARE(yOf(area), own);
        ov(rig)->setProperty("zoom", zoom);
        QVERIFY(rig.store.setMembership({uid(38), {NodeKind::Project, "p00"}, Role::Worker, {}}));
        QTRY_VERIFY(findItem(rig.item("project-p00"), "card-" + uid(38)));
        QVERIFY(sceneStill(rig.win));

        // Fast ganz unten: Die Fläche wird niedriger, das Ende rückt am Bild vorbei. Hier meldet nur der Aufbau die Änderung.
        area->setProperty("contentY", mostOf(area) - 8);
        QVERIFY(sceneStill(rig.win));
        QPointer<QQuickItem> low = firstSeen(area, "card-");
        QVERIFY(low);
        const qreal at4 = low->mapToScene(QPointF()).y();
        {
            QSignalBlocker quiet(&rig.board);
            QVERIFY(rig.view.assign(uid(38), "none", {}, {}).isEmpty());
            QTRY_VERIFY(!findItem(rig.item("project-p00"), "card-" + uid(38)));
            QVERIFY(sceneStill(rig.win));
        }
        QVERIFY2(qAbs(low->mapToScene(QPointF()).y() - at4) < 1, qPrintable(QStringLiteral("unten: von %1 nach %2").arg(at4).arg(low->mapToScene(QPointF()).y())));

        // Ganz oben bleibt es ganz oben, auch wenn darüber etwas dazukommt: So viele Sitzungen ohne Projekt brechen um.
        for (int n : {37, 38}) QVERIFY(rig.store.setMembership({uid(n), {NodeKind::Project, "p11"}, Role::Worker, {}}));
        area->setProperty("contentY", 0);
        QVERIFY(sceneStill(rig.win));
        const qreal family = rig.item("family-f1")->mapToScene(QPointF()).y();
        QVERIFY(!firstSeen(area, "card-") || rig.item("family-f1")->isAncestorOf(firstSeen(area, "card-")));   // noch keine ohne Projekt
        for (int n = 23; n <= 38; ++n) QVERIFY(rig.view.assign(uid(n), "none", {}, {}).isEmpty());
        QTRY_VERIFY(!findItem(rig.item("project-p11"), "card-" + uid(38)));
        QVERIFY(sceneStill(rig.win));
        QVERIFY2(rig.item("family-f1")->mapToScene(QPointF()).y() > family + 5, "Positivkontrolle: darüber kam etwas dazu");
        QCOMPARE(yOf(area), 0.0);
        QVERIFY(sceneStill(rig.win));
        QVERIFY(rig.store.setMembership({uid(37), {NodeKind::Project, "p00"}, Role::Worker, {}}));
        QTRY_VERIFY(findItem(rig.item("project-p00"), "card-" + uid(37)));
        QVERIFY(sceneStill(rig.win));
        QCOMPARE(yOf(area), 0.0);
    }

    // Zwei Schritte vor dem nächsten Bild: Der zweite sucht seinen Halt nicht an einer Karte, die noch keinen Platz hat.
    // Ob sie dort im Bild läge, hängt an der Rollstelle; darum mehrere, gemessen ab der Oberkante des Projekts. Von 0 bis
    // 260 in Schritten zu 20 traf es ohne die Regel 80 und 100, nach dem Schwung auch 60.
    void twoStepsAtOnceKeepThePlace_data()
    {
        QTest::addColumn<QString>("way");
        for (const char *w : {"Dialog zu", "Meldung danach", "nach dem Schwung"}) QTest::newRow(w) << QString::fromUtf8(w);
    }
    void twoStepsAtOnceKeepThePlace()
    {
        using namespace qtmux::hierarchy;
        QFETCH(QString, way);
        setDark(false);
        DialogRig rig(38, false);
        qtmux::TaskBookStore book(rig.dir.filePath(qtmux::TaskBookStore::fileName()));
        buildMany(rig, book);
        QVERIFY2(openOverview(rig, 700, 500), qPrintable(m_why));
        QQuickItem *area = rig.item("canvas");
        QVERIFY(sceneStill(rig.win));
        const bool swing = way == "nach dem Schwung", dialog = way == "Dialog zu";
        int inserted = 0, late = 0;
        for (int from : {0, 60, 80, 100, 120}) {
            area->setProperty("contentY", std::round(yOf(area) + rig.item("project-p04")->mapToItem(area, QPointF()).y()) + from);
            QVERIFY(sceneStill(rig.win));
            const QString fresh = "card-" + uid(37);
            QPointer<QQuickItem> seen = firstSeen(area, "card-");
            QVERIFY(seen);
            qreal at = seen->mapToScene(QPointF()).y();
            // Beim Anhalten holt die Übersicht nach; gleich danach, noch vor dem Layout, liegt alles Alte an seiner Stelle.
            Caller stop([&] {
                if (area->property("moving").toBool()) return;
                late += findItem(rig.item("project-p04"), fresh) != nullptr;
                qreal best = area->height();
                for (const auto &c : all(area, "card-")) {
                    const qreal y = c->mapToItem(area, QPointF()).y();
                    if (c->objectName() != fresh && y >= 0 && y < best) { best = y; seen = c; at = c->mapToScene(QPointF()).y(); }
                }
            });
            // Erst ein langer, sehr langsamer Schwung, der von selbst nicht endet, bevor die Änderung da ist; dann einer von
            // wenigen Punkten, der gleich ausläuft. So trifft jeder Durchgang das Anhalten, wie schnell der Rechner auch ist.
            const auto flick = [&](qreal speed, qreal deceleration) {
                area->setProperty("flickDeceleration", deceleration);
                return QMetaObject::invokeMethod(area, "flick", Q_ARG(qreal, 0), Q_ARG(qreal, speed));
            };
            if (swing) {
                QVERIFY(flick(-20, 1));
                QVERIFY(area->property("moving").toBool());
                connect(area, SIGNAL(movingChanged()), &stop, SLOT(call()));
            }
            if (dialog) ov(rig)->setProperty("dialogOpen", true);
            QVERIFY(rig.store.setMembership({uid(37), {NodeKind::Project, "p04"}, Role::Worker, {}}));
            if (dialog || swing) QTRY_VERIFY(ov(rig)->property("stStale").toBool() && ov(rig)->property("boardStale").toBool());
            if (dialog) ov(rig)->setProperty("dialogOpen", false);
            if (swing) QVERIFY(area->property("moving").toBool() && flick(-100, 2000));
            QTRY_VERIFY(findItem(rig.item("project-p04"), fresh));
            if (swing) QTRY_VERIFY(!area->property("moving").toBool());
            if (way == "Meldung danach") QVERIFY(QMetaObject::invokeMethod(ov(rig), "boardTick"));
            QVERIFY(sceneStill(rig.win));
            QVERIFY(seen);
            QVERIFY2(qAbs(seen->mapToScene(QPointF()).y() - at) < 1,
                     qPrintable(QStringLiteral("ab %1: von %2 nach %3").arg(from).arg(at).arg(seen->mapToScene(QPointF()).y())));
            ++inserted;
            QVERIFY(rig.view.assign(uid(37), "none", {}, {}).isEmpty());
            QTRY_VERIFY(!findItem(rig.item("project-p04"), fresh));
        }
        QCOMPARE(inserted, 5);
        if (swing) QCOMPARE(late, 5);           // jedes Mal beim Anhalten nachgeholt
    }

    // Der Halter allein. Eine Überschrift, darunter Zeilen zu 50 Punkten; eine neue Zeile liegt bis zum nächsten Bild auf
    // der Überschrift, also über allen anderen.
    void theKeeperBeforeTheNextFrame_data()
    {
        QTest::addColumn<QString>("then");
        for (const char *t : {"nichts", "der Halt fällt weg", "zwei fallen weg", "der Mensch rollt", "ein Bild dazwischen", "krumme Stelle"})
            QTest::newRow(t) << QString::fromUtf8(t);
    }
    void theKeeperBeforeTheNextFrame()
    {
        QFETCH(QString, then);
        DialogRig rig(1, false);
        QString err;
        rig.root.reset(create(rig.engine, R"(import QtQuick
import QtQuick.Layouts
import QTmux
Window { id: w; width: 200; height: 200; visible: true
  property alias keeper: k
  property int tall: 50
  property int above: 300
  function keepNothing() { k.keep(() => {}) }
  function keepInsert() { k.keep(() => { rows.append({ n: 20 }) }) }
  function keepRemove(count) { k.keep(() => { rows.remove(0, count) }) }
  ListModel { id: rows; Component.onCompleted: { for (let i = 0; i < 12; ++i) append({ n: i }) } }
  Flickable { id: area_; objectName: "area"; anchors.fill: parent; contentHeight: col.height
    ColumnLayout { id: col; width: 200; spacing: 0
      Item { implicitHeight: w.above }
      ColumnLayout { spacing: 0
        Text { text: "x"; Layout.preferredHeight: 20 }
        Repeater { model: rows
          Rectangle { required property int n; readonly property bool keepsPlace: true; objectName: "row-" + n
                      implicitWidth: 100; implicitHeight: n === 0 ? w.tall : 50 } } } } }
  ScrollKeeper { id: k; area: area_ } })", &err));
        QVERIFY2(rig.root, qPrintable(err));
        rig.win = qobject_cast<QQuickWindow *>(rig.root.data());
        QVERIFY(sceneStill(rig.win));
        auto *area = rig.win->findChild<QQuickItem *>("area");
        QVERIFY(area);
        area->setProperty("contentY", 295);       // Überschrift bei 5, die erste Zeile bei 25
        const auto y = [&] { return area->property("contentY").toReal(); };
        QVERIFY(sceneStill(rig.win));
        const auto at = [&](int n) { QQuickItem *i = findItem(area, QStringLiteral("row-%1").arg(n)); return i ? i->mapToItem(area, QPointF()).y() : -1; };
        QCOMPARE(at(0), 25.0);
        const auto call = [&](const char *f) { QVERIFY2(QMetaObject::invokeMethod(rig.win, f), f); };
        const auto drop = [&](int n) { QVERIFY(QMetaObject::invokeMethod(rig.win, "keepRemove", Q_ARG(QVariant, n))); };
        if (then == "krumme Stelle") {
            area->setProperty("contentY", 295.2);
            call("keepInsert");
            QTRY_COMPARE(y(), 295.0);            // Positivkontrolle: Flickable hat selbst gerundet, das ist kein Rollen
            QVERIFY(rig.win->property("keeper").value<QObject *>()->property("anchor").value<QObject *>());
            rig.win->setProperty("above", 340);
            QTRY_COMPARE(y(), 335.0);
            QCOMPARE(at(0), 25.0);
            return;
        }
        call("keepInsert");
        QCOMPARE(at(20), 5.0);                   // Positivkontrolle: noch ohne Platz, und über allen
        if (then == "nichts") {
            call("keepNothing");
            QVERIFY(sceneStill(rig.win));
            QCOMPARE(at(0), 25.0);
        } else if (then == "der Halt fällt weg") {
            drop(1);
            QVERIFY(sceneStill(rig.win));
            QCOMPARE(at(1), 75.0);
        } else if (then == "zwei fallen weg") {
            drop(1);
            drop(1);
            QVERIFY(sceneStill(rig.win));
            QCOMPARE(at(2), 125.0);
        } else if (then == "der Mensch rollt") {
            area->setProperty("contentY", 288);
            QCOMPARE(at(0), 32.0);
            drop(1);
            QVERIFY(sceneStill(rig.win));
            QCOMPARE(at(1), 82.0);
        } else {                                 // danach zählt, was jetzt zu sehen ist, nicht die Lage von vorhin
            QVERIFY(sceneStill(rig.win));
            rig.win->setProperty("tall", 60);
            QTRY_COMPARE(at(1), 85.0);
            QVERIFY(rig.win->property("keeper").value<QObject *>()->property("anchor").value<QObject *>());   // hält noch
            drop(1);
            QVERIFY(sceneStill(rig.win));
            QCOMPARE(at(1), 85.0);
        }
    }

    void waitingPanelStaysWhereItIsScrolled_data()
    {
        QTest::addColumn<int>("h");
        QTest::addColumn<bool>("moving");
        QTest::newRow("klein") << 300 << false;
        QTest::newRow("normal") << 760 << false;
        QTest::newRow("klein, im Schwung") << 300 << true;
    }
    void waitingPanelStaysWhereItIsScrolled()
    {
        using namespace qtmux::hierarchy;
        QFETCH(int, h);
        QFETCH(bool, moving);
        setDark(false);
        DialogRig rig(38, false);
        qtmux::TaskBookStore book(rig.dir.filePath(qtmux::TaskBookStore::fileName()));
        buildMany(rig, book);
        qtmux::taskbook::TaskRef last;
        // Zwei Prüfungen je Projekt: Mit jeder Schrift bleibt unter dem Bild genug zu rollen.
        for (int i = 6; i < 12; ++i) {
            for (int to : {2, 3}) {
                last = give(rig, book, 3 * i + 1, 3 * i + to, QStringLiteral("Auftrag %1").arg(i));
                QVERIFY(startTask(rig, book, 3 * i + to, last, true));
            }
        }
        for (int i = 0; i < 6; ++i) QVERIFY(rig.view.assign(uid(3 * i + 1), "none", {}, {}).isEmpty());   // unbesetzte Stellen
        QVERIFY2(openOverview(rig, 1280, h), qPrintable(m_why));
        QQuickItem *area = panelArea(rig);
        QVERIFY(area);
        QVERIFY(sceneStill(rig.win));
        QVERIFY2(mostOf(area) > 300, qPrintable(QStringLiteral("Positivkontrolle, genug zu rollen: %1 (Inhalt %2, Fläche %3)").arg(mostOf(area)).arg(area->property("contentHeight").toReal()).arg(area->height())));
        area->setProperty("contentY", mostOf(area) - 40);
        QVERIFY(sceneStill(rig.win));
        const auto entries = all(area, "waiting-");
        const auto reviews = all(area, "pendingReview-");
        QCOMPARE(reviews.size(), 12);
        QVERIFY(entries.size() >= 6);
        if (moving) {
            area->setProperty("contentY", mostOf(area) / 2);
            area->setProperty("flickDeceleration", 200);     // rollt lange genug, auch auf einem trägen Rechner
            QVERIFY(QMetaObject::invokeMethod(area, "flick", Q_ARG(qreal, 0), Q_ARG(qreal, -300)));
            QTRY_VERIFY(area->property("moving").toBool() && yOf(area) > mostOf(area) / 2 + 5);
        }
        const qreal y = yOf(area);
        QPointer<QQuickItem> seen = firstSeen(area, "pendingReview-");
        if (!seen) seen = firstSeen(area, "waiting-");
        QVERIFY(seen);
        const qreal at = seen->mapToScene(QPointF()).y();
        // Ein Name ändert sich in einem Eintrag oben.
        Project p = *rig.store.hierarchy().project("p00");
        p.name = QStringLiteral("Projekt P0");
        QVERIFY(rig.store.upsertProject(p));
        if (moving) {
            QTRY_VERIFY(rig.item("waitingPanel")->property("stale").toBool() || !area->property("moving").toBool());
            QVERIFY2(rig.item("waitingPanel")->property("stale").toBool(), "die Liste wurde mitten im Schwung ausgetauscht");
        }
        const QString first = entries.first()->objectName();
        QTRY_VERIFY(!all(area, "waiting-").isEmpty() && rig.board.waiting().first().toMap().value("projectName").toString() == p.name);
        QTRY_VERIFY(!area->property("moving").toBool());
        QVERIFY(sceneStill(rig.win));
        // Auch das Feld zeigt jetzt den neuen Namen: Was im Schwung auflief, ist nachgeholt.
        QVariant shown = rig.item("waitingPanel")->property("entries");
        if (shown.metaType() == QMetaType::fromType<QJSValue>()) shown = shown.value<QJSValue>().toVariant();
        QCOMPARE(shown.toList().value(0).toMap().value("projectName").toString(), p.name);
        if (moving) QVERIFY2(yOf(area) >= y - 1, qPrintable(QStringLiteral("von %1 auf %2").arg(y).arg(yOf(area))));
        else QCOMPARE(yOf(area), y);
        for (const auto &e : entries) QVERIFY2(e, "ein Eintrag wurde neu gebaut");
        for (const auto &e : reviews) QVERIFY2(e, "eine Prüfung wurde neu gebaut");
        QCOMPARE(rig.item(first), entries.first().data());
        if (moving) return;
        QCOMPARE(seen->mapToScene(QPointF()).y(), at);
        // Der oberste fällt weg, dann kommt oben einer dazu. Dafür ist unter dem Bild genug Platz: Fast ganz unten müsste
        // die Fläche nachrutschen.
        area->setProperty("contentY", std::round(mostOf(area) / 2));
        QVERIFY(sceneStill(rig.win));
        const auto top = [&] {      // der oberste Eintrag im Bild
            QQuickItem *a = firstSeen(area, "waiting-"), *b = firstSeen(area, "pendingReview-");
            return a && (!b || a->mapToScene(QPointF()).y() < b->mapToScene(QPointF()).y()) ? a : b;
        };
        seen = top();
        QVERIFY(seen);
        qreal at1 = seen->mapToScene(QPointF()).y();
        const QString key = rig.board.waiting().first().toMap().value("key").toString();
        rig.board.later(key);
        QTRY_VERIFY(!rig.item("waiting-" + key));
        QVERIFY(sceneStill(rig.win));
        QVERIFY2(seen, "der sichtbare Eintrag wurde neu gebaut");
        QVERIFY2(qAbs(seen->mapToScene(QPointF()).y() - at1) < 1, qPrintable(QStringLiteral("von %1 nach %2").arg(at1).arg(seen->mapToScene(QPointF()).y())));
        // Der neue steht hinter den vorhandenen Einträgen. Im niedrigen Fenster liegt das über dem Bild, im hohen darin.
        const bool above = h == 300;
        if (above) {
            area->setProperty("contentY", yOf(area) + reviews.at(1)->mapToItem(area, QPointF()).y());
            QVERIFY(sceneStill(rig.win));
        }
        seen = top();
        at1 = seen->mapToScene(QPointF()).y();
        const qreal y2 = yOf(area);
        QVERIFY(rig.view.assign(uid(19), "none", {}, {}).isEmpty());
        QTRY_VERIFY(all(area, "waiting-").size() >= entries.size());
        QVERIFY(sceneStill(rig.win));
        QVERIFY(seen);
        QVERIFY2(qAbs(seen->mapToScene(QPointF()).y() - at1) < 1, qPrintable(QStringLiteral("dazu: von %1 nach %2").arg(at1).arg(seen->mapToScene(QPointF()).y())));
        QCOMPARE(yOf(area) > y2 + 5, above);
        // Ein Auftrag fällt weg: Die übrigen Prüfungen bleiben dieselben Objekte.
        QVERIFY(book.apply(rig.store.hierarchy(), qtmux::roleaccess::Caller::session(uid(34)), last, qtmux::taskbook::Op::Withdraw, {}).ok);
        QTRY_COMPARE(all(area, "pendingReview-").size(), 11);
        QTRY_COMPARE(std::count(reviews.cbegin(), reviews.cend(), nullptr), 1);
        QVERIFY2(sceneStill(rig.win) && std::count(reviews.cbegin(), reviews.cend(), nullptr) == 1, "auch eine andere Prüfung wurde neu gebaut");
        // Ein offener Dialog hält die Übersicht an, das Seitenfeld nicht: Es hält seine Stelle selbst.
        ov(rig)->setProperty("dialogOpen", true);
        area->setProperty("contentY", std::round(mostOf(area) / 2));
        QVERIFY(sceneStill(rig.win));
        seen = top();
        at1 = seen->mapToScene(QPointF()).y();
        const QString key2 = rig.board.waiting().first().toMap().value("key").toString();
        rig.board.later(key2);
        QTRY_VERIFY(!rig.item("waiting-" + key2));
        QVERIFY(sceneStill(rig.win));
        QVERIFY(seen);
        QVERIFY2(qAbs(seen->mapToScene(QPointF()).y() - at1) < 1, qPrintable(QStringLiteral("Dialog offen: von %1 nach %2").arg(at1).arg(seen->mapToScene(QPointF()).y())));
    }

    // Nach Änderungen im laufenden Betrieb sehen Leinwand und Seitenfeld genauso aus wie frisch geöffnet, Bildpunkt für
    // Bildpunkt. Die Werkzeugleiste zählt nicht: Ihr Titel wird mal so, mal so geglättet, auch ohne jede Änderung.
    // `QTMUX_ROLEUI_SHOT_DIR` legt die Bilder ab, je einmal vor den Änderungen, oben und gerollt.
    void updatedLooksLikeFreshlyOpened_data()
    {
        QTest::addColumn<bool>("dark");
        QTest::addColumn<bool>("english");
        QTest::addColumn<int>("h");
        for (bool dark : {false, true})
            for (bool en : {false, true})
                for (int h : {360, 820})
                    QTest::newRow(qPrintable(QStringLiteral("%1-%2-%3").arg(dark ? "dunkel" : "hell", en ? "en" : "de").arg(h))) << dark << en << h;
    }
    void updatedLooksLikeFreshlyOpened()
    {
        using namespace qtmux::hierarchy;
        QFETCH(bool, dark);
        QFETCH(bool, english);
        QFETCH(int, h);
        QTranslator en;
        if (english) QVERIFY(en.load(QStringLiteral(QTMUX_EN_QM)) && qApp->installTranslator(&en));
        setDark(dark);
        DialogRig rig(38, false);
        qtmux::TaskBookStore book(rig.dir.filePath(qtmux::TaskBookStore::fileName()));
        buildMany(rig, book);
        QVERIFY(rig.view.assign(uid(4), "none", {}, {}).isEmpty());
        const auto ref = give(rig, book, 1, 2, "Erster");
        QVERIFY(startTask(rig, book, 2, ref, true));
        const auto open = [&] {
            QVERIFY2(openOverview(rig, 1100, h), qPrintable(m_why));
            QVERIFY(sceneStill(rig.win));
        };
        const auto picture = [&](qreal part) {
            for (QQuickItem *a : {rig.item("canvas"), panelArea(rig)}) {
                for (QQuickItem *c : a->childItems())
                    if (c->inherits("QQuickScrollBar")) c->setProperty("policy", 1);   // AlwaysOff; sonst blenden sie eine Sekunde lang aus
                a->setProperty("contentY", qMax(0.0, std::round(mostOf(a) * part)));
            }
            if (!sceneStill(rig.win)) return QImage();
            const QImage all = rig.win->grabWindow();
            const int from = qRound(rig.item("canvas")->mapToScene(QPointF()).y() * all.height() / rig.win->height());
            return all.copy(0, from, all.width(), all.height() - from);
        };
        open();
        const QString name = QStringLiteral("uebersicht-stelle-") + QString::fromUtf8(QTest::currentDataTag());
        picture(0);
        shoot(rig.win, name + QStringLiteral("-oben"));
        picture(0.6);
        shoot(rig.win, name + QStringLiteral("-gerollt"));

        const int rebuilds = ov(rig)->property("rebuilds").toInt();
        session(rig, 2)->setTitle("Ganz anders");
        session(rig, 38)->setTitle("Ohne Projekt und mit langem Namen");
        QVERIFY(rig.store.setMembership({uid(37), {NodeKind::Project, "p01"}, Role::Tester, {}}));
        QVERIFY(rig.store.setMembership({uid(30), {NodeKind::Project, "p11"}, Role::Worker, {}}));
        Project p = *rig.store.hierarchy().project("p01");
        p.name = "Umbenannt";
        p.gates.append({GateKind::Review, {}});
        p.maxSessions = 5;
        QVERIFY(rig.store.upsertProject(gatehelp::old(p)));
        rig.sessions.closeSession(8);
        QVERIFY(give(rig, book, 1, 3, "Zweiter").number > 0);
        QVERIFY(book.apply(rig.store.hierarchy(), qtmux::roleaccess::Caller::session(uid(1)), ref, qtmux::taskbook::Op::Withdraw, {}).ok);
        QTRY_VERIFY(ov(rig)->property("rebuilds").toInt() > rebuilds);
        QVERIFY(sceneStill(rig.win));
        const QImage top = picture(0), low = picture(0.6);
        open();
        QVERIFY(!top.isNull() && !low.isNull());
        const QImage freshTop = picture(0), freshLow = picture(0.6);
        const auto differ = [&](const QImage &x, const QImage &y, const char *what) {
            if (x == y) return QString();
            QRect r;
            for (int j = 0; j < x.height(); ++j)
                for (int i = 0; i < x.width(); ++i)
                    if (x.pixel(i, j) != y.pixel(i, j)) r |= QRect(i, j, 1, 1);
            const QString dir = qEnvironmentVariable("QTMUX_ROLEUI_SHOT_DIR");
            if (!dir.isEmpty()) { x.save(dir + "/anders-geaendert.png"); y.save(dir + "/anders-frisch.png"); }
            return QStringLiteral("%1: verschieden in %2,%3 %4 × %5").arg(QString::fromUtf8(what)).arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height());
        };
        QCOMPARE(differ(top, freshTop, "oben"), QString());
        QCOMPARE(differ(low, freshLow, "gerollt"), QString());
    }

    // Fokus auf einer Karte und in „Wartet auf Sie“, Text und Schreibmarke im Filter: alles übersteht eine Änderung daneben.
    void focusAndInputSurviveAnUpdate()
    {
        using namespace qtmux::hierarchy;
        setDark(false);
        DialogRig rig(38, false);
        qtmux::TaskBookStore book(rig.dir.filePath(qtmux::TaskBookStore::fileName()));
        buildMany(rig, book);
        QVERIFY(rig.view.assign(uid(4), "none", {}, {}).isEmpty());
        QVERIFY(rig.view.assign(uid(7), "none", {}, {}).isEmpty());
        QVERIFY2(openOverview(rig), qPrintable(m_why));
        QVERIFY(sceneStill(rig.win));
        const auto changeAll = [&](const QString &title) {
            const int n = ov(rig)->property("rebuilds").toInt();
            const int r = ov(rig)->property("boardRev").toInt();
            session(rig, 2)->setTitle(title);
            Project p = *rig.store.hierarchy().project("p01");
            p.name = title;
            QVERIFY(rig.store.upsertProject(p));
            QTRY_VERIFY(ov(rig)->property("rebuilds").toInt() > n && ov(rig)->property("boardRev").toInt() > r);
            QVERIFY(sceneStill(rig.win));
        };
        const QList<QString> names{"card-" + uid(2), "card-" + uid(30), "projectSettings-p01", "caret-project-p01"};
        for (const QString &name : names) {
            QPointer<QQuickItem> it = rig.item(name);
            if (!it || !it->isVisible()) { QVERIFY2(name.startsWith("projectSettings"), qPrintable(name)); continue; }
            it->forceActiveFocus(Qt::TabFocusReason);
            changeAll("Neu bei " + name);
            QVERIFY2(it && it == rig.item(name), qPrintable(name));
            QVERIFY2(it->hasFocus(), qPrintable(name));
        }
        QPointer<QQuickItem> later;
        for (const auto &e : all(panelArea(rig), "waiting-")) later = findItem(e, "later");
        QVERIFY(later);
        later->forceActiveFocus(Qt::TabFocusReason);
        changeAll("Neu für das Seitenfeld");
        QVERIFY2(later, "der Knopf mit dem Fokus wurde neu gebaut");
        QVERIFY(later->hasFocus());
        QQuickItem *filter = rig.item("filterField");
        filter->forceActiveFocus();
        typeText(rig.win, "sitzung");
        filter->setProperty("cursorPosition", 3);
        const auto cards = all(rig.item("canvas"), "card-");
        changeAll("Sitzung neu");
        QCOMPARE(filter->property("text").toString(), QStringLiteral("sitzung"));
        QCOMPARE(filter->property("cursorPosition").toInt(), 3);
        QVERIFY(filter->hasFocus());
        for (const auto &c : cards) QVERIFY(c);
    }
};

int main(int argc, char **argv)
{
    if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM")) qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("QTmuxTest"));
    QCoreApplication::setApplicationName(QStringLiteral("tst_roleui"));
    tst_roleui t;
    // In ctest vier Teile, damit keiner auf einem langsamen Rechner in den Zeitablauf läuft: hin und zurück verteilt
    // (1 2 3 4 4 3 2 1 …), gemessen gleichmäßiger als reihum. Ein neuer Fall landet so immer in genau einem; ohne die
    // Variable läuft alles.
    const int part = qEnvironmentVariableIntValue("QTMUX_TEST_PART");
    QStringList args = app.arguments();
    if (part >= 1 && part <= 4) {
        const QByteArrayList frame{"initTestCase", "cleanupTestCase", "init", "cleanup"};
        const QMetaObject *mo = t.metaObject();
        for (int i = mo->methodOffset(), n = 0; i < mo->methodCount(); ++i) {
            const QMetaMethod m = mo->method(i);
            if (m.methodType() != QMetaMethod::Slot || m.parameterCount() > 0 || m.name().endsWith("_data") || frame.contains(m.name())) continue;
            const int turn = n++ % 8;
            if ((turn < 4 ? turn : 7 - turn) == part - 1) args << QString::fromLatin1(m.name());
        }
    }
    return QTest::qExec(&t, args);
}

#include "tst_roleui.moc"
