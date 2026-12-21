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
        QVERIFY(writeFile(QStringLiteral("QTmux/Theme.qml"), kThemeShim));
        QVERIFY(writeFile(QStringLiteral("QTmux/qmldir"),
                          "module QTmux\n"
                          "singleton Theme 1.0 Theme.qml\n"
                          "RoleGlyph 1.0 RoleGlyph.qml\n"));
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
