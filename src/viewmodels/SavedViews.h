#pragma once

#include "SavedViewPlan.h"
#include "SavedViewSettings.h"
#include "SavedViewStore.h"
#include "SessionModel.h"   // vollständige Typen für Q_PROPERTY
#include "SettingsIo.h"
#include "WindowModel.h"

#include <QJSValue>
#include <QObject>
#include <QPointer>
#include <QVariantMap>
#include <qqmlintegration.h>

namespace qtmux {

/// Gespeicherte Sichten für den Menschen (QTMUX-210): speichern, auflisten, umbenennen, löschen, ansehen, was eine
/// Wiederherstellung täte, und sie ausführen. Kein MCP-Werkzeug führt hierher.
///
/// Wiederherstellen ergänzt nur: Laufende Sitzungen und ihre Fenster bleiben, wie sie sind, geschlossen wird nichts.
/// Eine Sicht von einer anderen Installation steht in der Liste, lässt sich hier aber nicht wiederherstellen; für sie
/// wird auch nichts verglichen (`preview` fragt dann weder Verzeichnisse noch Einstellungen ab).
class SavedViews : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(qtmux::SessionModel *sessions MEMBER m_sessions NOTIFY changed)
    Q_PROPERTY(qtmux::WindowModel *windows MEMBER m_windows NOTIFY changed)
    Q_PROPERTY(qtmux::SettingsIo *settings MEMBER m_settings NOTIFY changed)
    /// `function(cfg, startAgent)`: legt eine Sitzung an und liefert ihre Zeile, unter 0 bei Misserfolg.
    Q_PROPERTY(QJSValue createSession MEMBER m_create NOTIFY changed)
    /// `function()`: der Zustand des Fensters, siehe `save`.
    Q_PROPERTY(QJSValue windowState MEMBER m_state NOTIFY changed)
    /// `function(id)`: der Name einer Aktion mit Tastenkürzel.
    Q_PROPERTY(QJSValue actionLabel MEMBER m_actionLabel NOTIFY changed)
public:
    explicit SavedViews(QObject *parent = nullptr);
    /// Test-Naht: Ordner für die Sichten und die Kennung der Installation. Vor dem Laden des QML setzen.
    static void setFolderForTest(const QString &dir);

    /// {entries: [{file, id, name, when, windows, sessions, history, foreign, readable, problem}], skipped}. Neueste
    /// zuerst, nicht lesbare am Ende mit ihrem Grund.
    Q_INVOKABLE QVariantMap list() const;
    /// Was am Namen nicht geht; leer = in Ordnung.
    Q_INVOKABLE QString nameProblem(const QString &name) const { return savedview::nameProblem(name.trimmed()); }

    /// Speichert, was offen ist. `windowState` liefert {windows: [{name, group, activePaneId, layoutJson}],
    /// activeWindow, nextPaneId, sidebarWidth, sidebarCollapsed, statusBarVisible, collapsedGroups, x, y, width, height}.
    ///
    /// Heißt schon eine Sicht so, geschieht nichts, und die Antwort nennt sie: {ok: false, exists: id, existsForeign,
    /// existsWhen}. Dann entscheidet der Mensch: `replaceId` ersetzt genau diese, `asNew` legt eine zweite an.
    /// Sonst {ok, message, omitted: [Satz]}.
    Q_INVOKABLE QVariantMap save(const QString &name, bool withHistory, const QString &replaceId = {}, bool asNew = false);
    /// Leer = geschehen, sonst der Grund.
    Q_INVOKABLE QString rename(const QString &id, const QString &name) const;
    Q_INVOKABLE QString remove(const QString &file) const;

    /// Was geschähe. {ok, message, stamp, id, name, when, foreign, running, create, impossible, notes: [{where, text,
    /// prevents}], moreNotes, look: [{label, here, there}], protection: [{key, label, here, there, weaker}],
    /// unusable: [Satz], structure: Satz oder leer}.
    Q_INVOKABLE QVariantMap preview(const QString &id, bool startAgents) const;
    /// Führt aus, was `preview` mit diesem `stamp` gezeigt hat. Hat sich seither etwas geändert, geschieht nichts:
    /// {changed: true, preview}. Sonst der Bericht: {done: true, windows, sessions, sessionIds, notes, failed: [Satz],
    /// settings: Zahl, look: angewandte Ansicht oder leer, focusSession, nextPaneId}.
    /// `protection`: Schlüssel der Schutzeinstellungen, die der Mensch einzeln gewählt hat.
    Q_INVOKABLE QVariantMap restore(const QString &id, const QString &stamp, bool startAgents, bool look, const QStringList &protection);

signals:
    void changed();

private:
    struct Prepared;
    Prepared prepare(const QString &id, bool startAgents) const;
    QVariantMap described(const Prepared &p) const;
    QVariantList noteRows(const Prepared &p, int most) const;
    QString sessionPlace(const Prepared &p, const QString &uid, int window) const;
    QVariantMap state() const;
    QVariant settingHere(const QString &key) const { return m_settings ? m_settings->valueFor(key) : QVariant(); }

    QPointer<SessionModel> m_sessions;
    QPointer<WindowModel> m_windows;
    QPointer<SettingsIo> m_settings;
    mutable QJSValue m_create;
    mutable QJSValue m_state;
    mutable QJSValue m_actionLabel;
    savedview::SavedViewStore m_store;
};

}  // namespace qtmux
