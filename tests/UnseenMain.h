#pragma once

// Das ECHTE Main.qml, unsichtbar geladen, in der Sprache und der Reihenfolge von main.cpp. Einstellungen und Daten liegen im
// Temp-Ordner, MCP hört auf einem freien Port, eine Prüfung auf Updates gibt es nicht.

#include "AgentEventHub.h"
#include "AppController.h"
#include "AppLanguage.h"
#include "ColorScheme.h"
#include "ConnectionProfile.h"
#include "HierarchyStore.h"
#include "HotkeyRegistry.h"
#include "PluginHost.h"
#include "SecretsVault.h"
#include "SessionModel.h"
#include "SettingsIo.h"
#include "SilentHotkey.h"
#include "TaskBookStore.h"
#include "TestShell.h"
#include "UpdateBridge.h"
#include "WindowModel.h"

#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSettings>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QTest>

#include <memory>

class UnseenMain {
public:
    qtmux::AppController *app = nullptr;
    QQuickWindow *win = nullptr;

    void prepare(const QString &name)
    {
        QVERIFY(m_dir.isValid());
        const QString d = m_dir.path();
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, d + QStringLiteral("/settings"));
        QGuiApplication::setOrganizationName(QStringLiteral("QTmux"));
        QGuiApplication::setApplicationName(name);
        QGuiApplication::setApplicationDisplayName(QStringLiteral("QTmux"));
        qtmux::SessionModel::setDataDirOverride(d + QStringLiteral("/data"));
        {
            QSettings s;
            s.setValue(QStringLiteral("window/confirmQuit"), false);
            s.setValue(QStringLiteral("window/restoreSessionMode"), 0);
            s.setValue(QStringLiteral("window/defaultShellProgram"),
                       QLatin1Char('"') + QCoreApplication::applicationFilePath() + QStringLiteral("\" --test-shell"));
        }
        QTcpServer probe;   // MCP nie auf dem Port der Instanz des Anwenders
        QVERIFY(probe.listen(QHostAddress::LocalHost, 0));
        qputenv("QTMUX_MCP_PORT", QByteArray::number(probe.serverPort()));
        probe.close();
        QQuickStyle::setStyle(QStringLiteral("Basic"));
        m_store = std::make_unique<qtmux::HierarchyStore>(d + QStringLiteral("/h.json"), d + QStringLiteral("/a.jsonl"));
        qtmux::HierarchyStore::setInstance(m_store.get());
        m_tasks = std::make_unique<qtmux::TaskBookStore>(d + QStringLiteral("/t.json"));
        qtmux::TaskBookStore::setInstance(m_tasks.get());
        m_store->load();
        m_tasks->load();
        m_settingsIo = std::make_unique<qtmux::SettingsIo>();
        m_quake = std::make_unique<SilentHotkey>();
        qtmux::UpdateBridge::Wiring w;
        w.language = QStringLiteral("de");
        w.requestQuit = [] { return false; };
        m_updates = std::make_unique<qtmux::UpdateBridge>(std::move(w));   // ohne start(): kein Netz
    }
    /// Ein Programmstart in dieser Sprache, in der Reihenfolge von main.cpp.
    void start(const QString &lang)
    {
        m_engine = std::make_unique<QQmlApplicationEngine>();
        m_language = std::make_unique<qtmux::AppLanguage>(m_engine.get());
        QQmlContext *ctx = m_engine->rootContext();
        ctx->setContextProperty(QStringLiteral("ColorSchemes"), qtmux::ColorSchemeRegistry::instance());
        ctx->setContextProperty(QStringLiteral("Profiles"), qtmux::ConnectionProfileRegistry::instance());
        ctx->setContextProperty(QStringLiteral("Hotkeys"), qtmux::HotkeyRegistry::instance());
        ctx->setContextProperty(QStringLiteral("Vault"), qtmux::SecretsVault::instance());
        ctx->setContextProperty(QStringLiteral("AgentEvents"), qtmux::AgentEventHub::instance());
        ctx->setContextProperty(QStringLiteral("SettingsIo"), m_settingsIo.get());
        ctx->setContextProperty(QStringLiteral("QuakeHotkey"), m_quake.get());
        ctx->setContextProperty(QStringLiteral("Plugins"), &qtmux::PluginHost::instance());
        ctx->setContextProperty(QStringLiteral("Updates"), m_updates.get());
        ctx->setContextProperty(QStringLiteral("qtmuxScreenshotMode"), true);
        app = m_engine->singletonInstance<qtmux::AppController *>("QTmux", "App");
        QVERIFY(app);
        app->setLanguage(lang);
        m_language->apply(lang);
        QObject::connect(app, &qtmux::AppController::languageChanged, m_engine.get(), [this](const QString &l) { m_language->apply(l); });
        m_engine->setInitialProperties({{QStringLiteral("visible"), false}});
        m_engine->loadFromModule("QTmux", "Main");
        QCOMPARE(m_engine->rootObjects().size(), 1);
        win = qobject_cast<QQuickWindow *>(m_engine->rootObjects().first());
        QVERIFY(win);
        QVERIFY(!win->isVisible());
    }
    void stop() { m_engine.reset(); m_language.reset(); win = nullptr; app = nullptr; }
    ~UnseenMain()
    {
        stop();
        qtmux::TaskBookStore::setInstance(nullptr);
        qtmux::HierarchyStore::setInstance(nullptr);
    }
    qtmux::SettingsIo *settingsIo() const { return m_settingsIo.get(); }
    SilentHotkey *quake() const { return m_quake.get(); }
    QObject *named(const char *id) const { return qmlContext(win)->objectForName(QString::fromLatin1(id)); }

private:
    QTemporaryDir m_dir;
    std::unique_ptr<qtmux::HierarchyStore> m_store;
    std::unique_ptr<qtmux::TaskBookStore> m_tasks;
    std::unique_ptr<qtmux::UpdateBridge> m_updates;
    std::unique_ptr<qtmux::SettingsIo> m_settingsIo;
    std::unique_ptr<SilentHotkey> m_quake;
    std::unique_ptr<QQmlApplicationEngine> m_engine;
    std::unique_ptr<qtmux::AppLanguage> m_language;
};
