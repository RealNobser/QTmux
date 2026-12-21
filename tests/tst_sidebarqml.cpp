// QTMUX-167, Stufe 2, Tranche 4: Die Seitenleiste steht in eigenen Dateien unter qml/sidebar/.
//
// Der Test lädt die ECHTEN Dateien (byte-gleich kopiert) in ein Attrappen-Modul „QTmux“ mit
// Theme- und App-Stub, wie test_execopendialog und test_combowidth. Er wird rot, wenn
//   1. eine Datei fehlt oder nicht lädt (Tippfehler in einer Eigenschaft, falscher Typ,
//      fehlender Import): QQmlComponent meldet einen Fehler, oder eine Warnung mit
//      ReferenceError/TypeError/„Unable to assign“ fällt (failOnWarning);
//   2. die Schnittstelle sich ändert (Eigenschaften, Signale und ihre Argumente);
//   3. ein gewanderter Text seine englische Fassung verliert: Die Texte tragen den Dateinamen
//      als Kontext, und der Test fragt sie mit der GEBAUTEN qtmux_en.qm ab.
// Ob die Datei auch in QML_FILES steht, prüft er nicht (das Modul hier ist ein eigenes); das
// tut test_updatequit, der die echte App mit dem echten Main.qml startet.
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQmlProperty>
#include <QQuickItem>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTranslator>
#include <QtTest>

class tst_sidebarqml : public QObject {
    Q_OBJECT

private:
    QTemporaryDir m_dir;
    QStringList m_types;

    bool writeFile(const QString &rel, const QByteArray &content) {
        QFile f(m_dir.filePath(rel));
        if (!f.open(QIODevice::WriteOnly))
            return false;
        return f.write(content) == content.size();
    }
    bool copyReal(const QString &source) {
        QFile real(QStringLiteral(QTMUX_SOURCE_DIR "/") + source);
        if (!real.open(QIODevice::ReadOnly))
            return false;
        const QString base = QFileInfo(source).fileName();
        m_types << QFileInfo(source).completeBaseName();
        return writeFile(QStringLiteral("QTmux/") + base, real.readAll());
    }

    // Erzeugt ein Objekt aus QML-Text im Attrappen-Modul; nullptr mit Meldung bei Fehlern.
    QObject *create(QQmlEngine &engine, const QByteArray &qml) {
        QQmlComponent comp(&engine);
        comp.setData("import QtQuick\nimport QtQuick.Controls.Basic\nimport QTmux\n" + qml,
                     QUrl::fromLocalFile(m_dir.filePath(QStringLiteral("probe.qml"))));
        QObject *o = comp.create();
        if (!o)
            qWarning().noquote() << "Laden scheiterte:" << comp.errorString();
        return o;
    }

    static QObject *menuItem(QObject *menu, int i) {
        QQuickItem *it = nullptr;
        QMetaObject::invokeMethod(menu, "itemAt", Q_RETURN_ARG(QQuickItem *, it), Q_ARG(int, i));
        return it;
    }
    // Texte eines Menüs der Reihe nach (Trenner als „—“).
    static QStringList menuTexts(QObject *menu) {
        QStringList out;
        const int n = menu->property("count").toInt();
        for (int i = 0; i < n; ++i) {
            QObject *it = menuItem(menu, i);
            if (!it) { out << QStringLiteral("?"); continue; }
            const QString cls = QString::fromLatin1(it->metaObject()->className());
            out << (cls.contains(QLatin1String("MenuSeparator")) ? QStringLiteral("—")
                                                                   : it->property("text").toString());
        }
        return out;
    }

private slots:
    void initTestCase() {
        QVERIFY(m_dir.isValid());
        QVERIFY(QDir(m_dir.path()).mkpath(QStringLiteral("QTmux")));
        // Echte Bausteine, die die Leiste benutzt.
        for (const char *f : {"qml/Ui/ThemedMenu.qml", "qml/Ui/AppMenuItem.qml",
                              "qml/Ui/ShortcutMenuItem.qml", "qml/Ui/AppPopupBg.qml",
                              "qml/Ui/AppToolTip.qml"})
            QVERIFY2(copyReal(QString::fromLatin1(f)), f);
        // Alle Dateien der Leiste. Die erwarteten müssen da sein (eine gelöschte Datei wird
        // rot), weitere werden mitgeladen.
        const QStringList expected = {QStringLiteral("GroupContextMenu.qml")};
        QStringList found;
        for (QDirIterator it(QStringLiteral(QTMUX_SOURCE_DIR "/qml/sidebar"), {QStringLiteral("*.qml")},
                             QDir::Files); it.hasNext();) {
            it.next();
            found << it.fileName();
            QVERIFY2(copyReal(QStringLiteral("qml/sidebar/") + it.fileName()), qPrintable(it.fileName()));
        }
        for (const QString &e : expected)
            QVERIFY2(found.contains(e), qPrintable(QStringLiteral("fehlt: qml/sidebar/") + e));

        QByteArray qmldir = "module QTmux\nsingleton Theme 1.0 Theme.qml\nsingleton App 1.0 App.qml\n";
        for (const QString &t : std::as_const(m_types))
            qmldir += t.toUtf8() + " 1.0 " + t.toUtf8() + ".qml\n";
        QVERIFY(writeFile(QStringLiteral("QTmux/qmldir"), qmldir));
        QVERIFY(writeFile(QStringLiteral("QTmux/Theme.qml"),
                          "pragma Singleton\nimport QtQuick\nQtObject {\n"
                          "  property bool dark: false\n"
                          "  property color accent: \"#2266dd\"\n"
                          "  property color accentText: \"#ffffff\"\n"
                          "  property color bgElevated: \"#ffffff\"\n"
                          "  property color bgSidebar: \"#f0f0f0\"\n"
                          "  property color border: \"#d0d0d0\"\n"
                          "  property color danger: \"#cc2222\"\n"
                          "  property color menuIcon: \"#333333\"\n"
                          "  property color muted: \"#888888\"\n"
                          "  property color ok: \"#22aa44\"\n"
                          "  property color sidebarHover: \"#e0e0e0\"\n"
                          "  property color sidebarSelected: \"#c8d8f8\"\n"
                          "  property color textBright: \"#111111\"\n"
                          "  property color textDim: \"#666666\"\n"
                          "  property color warn: \"#cc8800\"\n"
                          "}\n"));
        QVERIFY(writeFile(QStringLiteral("QTmux/App.qml"),
                          "pragma Singleton\nimport QtQuick\nQtObject {\n"
                          "  property bool reduceMotion: true\n"
                          "  function shortcutText(s) { return String(s) }\n"
                          "  function copyToClipboard(t) {}\n"
                          "}\n"));
    }

    void init() {
        // Ein stiller Bindungsfehler zeigt sich nur als Warnung; hier wird er rot.
        QTest::failOnWarning(QRegularExpression(QStringLiteral("ReferenceError|TypeError|Unable to assign|"
                                                               "is not defined|Cannot read property")));
    }

    // Gruppenmenü: vier Einträge und ein Trenner in fester Reihenfolge, jeder Eintrag meldet
    // genau sein Signal mit dem Gruppennamen.
    void groupContextMenu() {
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> menu(create(engine, "GroupContextMenu { groupName: \"Alpha\" }\n"));
        QVERIFY(menu);
        QCOMPARE(menuTexts(menu.data()),
                 (QStringList{QStringLiteral("Gruppe nach oben"), QStringLiteral("Gruppe nach unten"),
                              QStringLiteral("—"), QStringLiteral("Gruppe umbenennen …"),
                              QStringLiteral("Gruppe auflösen")}));

        QSignalSpy move(menu.data(), SIGNAL(moveRequested(QString,int)));
        QSignalSpy rename(menu.data(), SIGNAL(renameRequested(QString)));
        QSignalSpy dissolve(menu.data(), SIGNAL(dissolveRequested(QString)));
        QVERIFY(move.isValid() && rename.isValid() && dissolve.isValid());
        for (int i : {0, 1, 3, 4})
            QVERIFY(QMetaObject::invokeMethod(menuItem(menu.data(), i), "triggered"));
        QCOMPARE(move.count(), 2);
        QCOMPARE(move.at(0), (QVariantList{QStringLiteral("Alpha"), -1}));
        QCOMPARE(move.at(1), (QVariantList{QStringLiteral("Alpha"), 1}));
        QCOMPARE(rename.count(), 1);
        QCOMPARE(rename.at(0).at(0).toString(), QStringLiteral("Alpha"));
        QCOMPARE(dissolve.count(), 1);
        QCOMPARE(dissolve.at(0).at(0).toString(), QStringLiteral("Alpha"));

        QObject *x = menuItem(menu.data(), 4);
        QVERIFY(x);
        QCOMPARE(QQmlProperty::read(x, QStringLiteral("icon.source")).toUrl(),
                 QUrl(QStringLiteral("qrc:/icons/x.svg")));
    }

    // Die gewanderten Texte kommen mit der gebauten englischen Übersetzung englisch heraus.
    // Kontext = Dateiname; ein neuer Kontext ohne Übersetzung bliebe sonst still deutsch.
    void englishTexts_data() {
        QTest::addColumn<QString>("context");
        QTest::addColumn<QString>("source");
        QTest::addColumn<QString>("english");
        auto row = [](const char *ctx, const char *src, const char *en) {
            QTest::newRow((QByteArray(ctx) + ": " + src).constData())
                << QString::fromUtf8(ctx) << QString::fromUtf8(src) << QString::fromUtf8(en);
        };
        row("GroupContextMenu", "Gruppe nach oben", "Move Group Up");
        row("GroupContextMenu", "Gruppe nach unten", "Move Group Down");
        row("GroupContextMenu", "Gruppe umbenennen …", "Rename group …");
        row("GroupContextMenu", "Gruppe auflösen", "Dissolve group");
    }
    void englishTexts() {
        QFETCH(QString, context);
        QFETCH(QString, source);
        QFETCH(QString, english);
        QTranslator en;
        QVERIFY2(en.load(QStringLiteral(QTMUX_EN_QM)), QTMUX_EN_QM);
        QCOMPARE(en.translate(context.toUtf8().constData(), source.toUtf8().constData()), english);
    }

    // Und im geladenen Objekt: Mit dem Übersetzer installiert zeigt das Menü Englisch.
    void englishAtRuntime() {
        QTranslator en;
        QVERIFY(en.load(QStringLiteral(QTMUX_EN_QM)));
        QVERIFY(QCoreApplication::installTranslator(&en));
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> menu(create(engine, "GroupContextMenu {}\n"));
        QCoreApplication::removeTranslator(&en);
        QVERIFY(menu);
        QCOMPARE(menuTexts(menu.data()).first(), QStringLiteral("Move Group Up"));
    }
};

int main(int argc, char **argv) {
    // Ohne Display lauffähig (CI, SSH): offscreen, sofern nichts anderes verlangt ist.
    if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    tst_sidebarqml t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_sidebarqml.moc"
