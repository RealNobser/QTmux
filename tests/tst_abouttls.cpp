// QTMUX-163: Die TLS-Zeilen des Über-Dialogs, gerendert mit der ECHTEN UpdateBridge.
//
// Geprüft wird, dass der Satz des Hub-Katalogs („Secure connections: …“ bzw. „Sichere
// Verbindungen: …“) im Dialog ankommt, in beiden Sprachen und nach einem Sprachwechsel,
// und dass die Warnung genau dann sichtbar ist, wenn der Hub sagt, es sei nicht die eigene
// OpenSSL 3 mit TLS 1.3. tst_updatebridge belegt die Properties; dieser Test belegt den
// Weg bis in die QML-Zeilen, die qml/Main.qml im aboutDialog einbindet.
//
// Der Test lädt die ECHTE qml/Ui/AboutTlsLines.qml (byte-gleich kopiert) in ein
// Attrappen-Modul „QTmux“ mit einem Theme-Stub, wie test_execopendialog. Ist
// QTMUX_ABOUT_SHOT_DIR gesetzt, legt er je Sprache ein Bild ab (Beleg für Berichte).
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

#include "UpdateBridge.h"
#include "update/TlsStatus.hpp"

class tst_abouttls : public QObject {
    Q_OBJECT

private:
    QTemporaryDir m_dir;
    QTemporaryDir m_settingsDir;

    bool writeFile(const QString &rel, const QByteArray &content) {
        QFile f(m_dir.filePath(rel));
        if (!f.open(QIODevice::WriteOnly))
            return false;
        return f.write(content) == content.size();
    }
    bool copyReal(const QString &source, const QString &rel) {
        QFile real(QStringLiteral(QTMUX_SOURCE_DIR "/") + source);
        return real.open(QIODevice::ReadOnly) && writeFile(rel, real.readAll());
    }
    static QString labelText(QObject *root, const char *name) {
        auto *label = root->findChild<QQuickItem *>(QLatin1String(name));
        return label ? label->property("text").toString() : QStringLiteral("<fehlt: %1>").arg(QLatin1String(name));
    }
    static bool labelVisible(QObject *root, const char *name) {
        auto *label = root->findChild<QQuickItem *>(QLatin1String(name));
        return label && label->isVisible();
    }
    static void shot(QQuickWindow *win, const QString &lang) {
        const QString dir = qEnvironmentVariable("QTMUX_ABOUT_SHOT_DIR");
        if (dir.isEmpty())
            return;
        const QImage img = win->grabWindow();
        QVERIFY(!img.isNull());
        QVERIFY(img.save(QDir(dir).filePath(QStringLiteral("about-tls-%1.png").arg(lang)), "PNG"));
    }

private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        QVERIFY(m_settingsDir.isValid());
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_settingsDir.path());
        QCoreApplication::setOrganizationName(QStringLiteral("QTmuxTest"));
        QCoreApplication::setApplicationName(QStringLiteral("QTmux-abouttls-test"));

        QVERIFY(m_dir.isValid());
        QVERIFY(QDir(m_dir.path()).mkpath(QStringLiteral("QTmux")));
        QVERIFY(copyReal(QStringLiteral("qml/Ui/AboutTlsLines.qml"),
                         QStringLiteral("QTmux/AboutTlsLines.qml")));
        QVERIFY(writeFile(QStringLiteral("QTmux/qmldir"),
                          "module QTmux\n"
                          "singleton Theme 1.0 Theme.qml\n"
                          "AboutTlsLines 1.0 AboutTlsLines.qml\n"));
        QVERIFY(writeFile(QStringLiteral("QTmux/Theme.qml"),
                          "pragma Singleton\nimport QtQuick\nQtObject {\n"
                          "  property color textBright: \"#111111\"\n"
                          "  property color warn: \"#a15c00\"\n"
                          "}\n"));
    }

    void catalogSentenceReachesTheLinesInBothLanguages() {
        qtmux::UpdateBridge::Wiring w;
        w.language = QStringLiteral("en");
        w.requestQuit = [] { return false; };
        qtmux::UpdateBridge bridge(w);
        bridge.start({QStringLiteral("qtmux"), QStringLiteral("--no-update-check")});

        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        engine.rootContext()->setContextProperty(QStringLiteral("Updates"), &bridge);
        QQmlComponent comp(&engine);
        comp.setData("import QtQuick\n"
                     "import QTmux\n"
                     "Window {\n"
                     "  width: 420; height: 200; visible: true; color: \"white\"\n"
                     "  AboutTlsLines { x: 20; y: 20; width: 380 }\n"
                     "}\n",
                     QUrl::fromLocalFile(m_dir.filePath(QStringLiteral("probe.qml"))));
        QScopedPointer<QObject> root(comp.create());
        QVERIFY2(root, qPrintable(comp.errorString()));
        auto *win = qobject_cast<QQuickWindow *>(root.data());
        QVERIFY(win);

        const appupdate::TlsStatus tls = appupdate::currentTlsStatus();
        const QString shortForm = appupdate::tlsStatusShort(tls);
        QVERIFY(!shortForm.isEmpty());

        QCOMPARE(labelText(root.data(), "tlsLine"), QStringLiteral("Secure connections: ") + shortForm);
        QCOMPARE(labelVisible(root.data(), "tlsWarning"), !tls.expected());
        if (!tls.expected())
            QVERIFY(labelText(root.data(), "tlsWarning").contains(QStringLiteral("TLS 1.3")));
        QVERIFY(QTest::qWaitForWindowExposed(win));
        shot(win, QStringLiteral("en"));

        // Sprachwechsel über die Bridge: Die Bindung muss dem Signal folgen.
        bridge.setLanguage(QStringLiteral("de"));
        QCOMPARE(labelText(root.data(), "tlsLine"), QStringLiteral("Sichere Verbindungen: ") + shortForm);
        QCOMPARE(labelVisible(root.data(), "tlsWarning"), !tls.expected());
        if (!tls.expected())
            QVERIFY(labelText(root.data(), "tlsWarning").contains(QStringLiteral("OpenSSL-Bibliotheken")));
        shot(win, QStringLiteral("de"));
    }
};

QTEST_MAIN(tst_abouttls)
#include "tst_abouttls.moc"
