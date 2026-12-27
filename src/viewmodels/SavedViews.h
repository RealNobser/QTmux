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
#include <QUrl>
#include <QVariantMap>
#include <qqmlintegration.h>

namespace qtmux {

/// Gespeicherte Sichten für den Menschen (QTMUX-210): speichern, auflisten, umbenennen, löschen, ansehen, was eine
/// Wiederherstellung täte, und sie ausführen. Kein MCP-Werkzeug führt hierher.
///
/// Wiederherstellen ergänzt nur: Laufende Sitzungen und ihre Fenster bleiben, wie sie sind, geschlossen wird nichts.
/// Den Aufbau (Familien, Projekte) und die Stufe der Rechte ändert es nur, soweit `choice` es nennt.
///
/// 🔑 Eine Sicht aus einer Datei ist eine Eingabe von außen, auch wenn sie die Kennung dieser Installation trägt: Die
/// steht in jeder weitergegebenen Datei. `restore` verlangt für sie eine Bestätigung, die genau für diesen `stamp` gilt.
/// Vorher startet und verbindet sich nichts, und nach einem Netzpfad wird nie gefragt.
class SavedViews : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(qtmux::SessionModel *sessions MEMBER m_sessions NOTIFY changed)
    Q_PROPERTY(qtmux::WindowModel *windows MEMBER m_windows NOTIFY changed)
    Q_PROPERTY(qtmux::SettingsIo *settings MEMBER m_settings NOTIFY changed)
    /// `function(cfg, startAgent)`: legt eine Sitzung an und liefert ihre Zeile, unter 0 bei Misserfolg.
    Q_PROPERTY(QJSValue createSession READ createSession WRITE setCreateSession NOTIFY changed)
    /// `function()`: der Zustand des Fensters, siehe `save`.
    Q_PROPERTY(QJSValue windowState READ windowState WRITE setWindowState NOTIFY changed)
    /// `function(id)`: der Name einer Aktion mit Tastenkürzel.
    Q_PROPERTY(QJSValue actionLabel READ actionLabel WRITE setActionLabel NOTIFY changed)
public:
    explicit SavedViews(QObject *parent = nullptr);
    /// Test-Naht: Ordner für die Sichten und die Kennung der Installation. Vor dem Laden des QML setzen.
    static void setFolderForTest(const QString &dir);

    QJSValue createSession() const { return m_create; }
    void setCreateSession(const QJSValue &f) { m_create = f; emit changed(); }
    QJSValue windowState() const { return m_state; }
    void setWindowState(const QJSValue &f) { m_state = f; emit changed(); }
    QJSValue actionLabel() const { return m_actionLabel; }
    void setActionLabel(const QJSValue &f) { m_actionLabel = f; emit changed(); }

    /// {entries: [{file, id, name, when, windows, sessions, history, foreign, fromFile, readable, problem}], skipped}. Neueste
    /// zuerst, nicht lesbare am Ende mit ihrem Grund.
    Q_INVOKABLE QVariantMap list() const;
    /// Was am Namen nicht geht; leer = in Ordnung.
    Q_INVOKABLE QString nameProblem(const QString &name) const { return savedview::nameProblem(name.trimmed()); }

    /// Speichert, was offen ist. `windowState` liefert {windows: [{name, group, activePaneId, layoutJson}],
    /// activeWindow, settings: {Schlüssel: Wert, wo er noch nicht gespeichert sein kann}, nextPaneId, sidebarWidth, sidebarCollapsed, statusBarVisible, collapsedGroups, x, y, width, height}.
    ///
    /// Heißt schon eine Sicht so, geschieht nichts, und die Antwort nennt sie: {ok: false, exists: id, existsForeign,
    /// existsWhen, existsStamp}. Dann entscheidet der Mensch: `replaceId` mit `stamp` ersetzt genau diese in genau diesem
    /// Stand, `asNew` legt eine zweite an. Ist sie inzwischen anders, wird nichts überschrieben: Es kommt dieselbe Frage
    /// zum neuen Stand, dazu `message`; heißt keine mehr so, nur `message`.
    /// Sonst {ok, message, omitted: [Satz]}.
    Q_INVOKABLE QVariantMap save(const QString &name, bool withHistory, const QString &replaceId = {}, bool asNew = false,
                                 const QString &stamp = {});
    /// Leer = geschehen, sonst der Grund.
    Q_INVOKABLE QString rename(const QString &id, const QString &name) const;
    Q_INVOKABLE QString remove(const QString &file) const;

    /// Pfad eines Ordners aus dem Auswahldialog.
    Q_INVOKABLE QString localPath(const QUrl &url) const { return url.toLocalFile(); }
    /// Schreibt die Sicht in eine Datei, die nur dieser Benutzer lesen darf. Leer = geschehen, sonst der Grund.
    Q_INVOKABLE QString exportTo(const QString &id, const QUrl &file) const;
    /// Nimmt eine Datei in die Liste auf; ausgeführt wird nichts. Gibt es die Sicht oder ihren Namen schon, geschieht
    /// nichts, und die Antwort nennt sie: {ok: false, exists: id, name, existsWhen, sameView}. Dann entscheidet der
    /// Mensch wie bei `save`. Sonst {ok, message, already, file, omitted: [Satz]}.
    Q_INVOKABLE QVariantMap importFrom(const QUrl &file, const QString &replaceId = {}, bool asNew = false, const QString &stamp = {});

    /// Was geschähe. {ok, message, stamp, id, name, when, foreign, running, create, impossible, notes: [{where, text,
    /// prevents}], moreNotes, look: [{label, here, there}], protection: [{key, label, here, there, weaker}],
    /// unusable: [Satz], structure: Satz oder leer} und:
    ///  - outside: von außen (fremd oder aus einer Datei); mustConfirm: `restore` verlangt `choice.confirmed`
    ///  - effects: [{kind, text, count}], nur von außen: alles, was gestartet, verbunden oder besetzt würde, im Wortlaut
    ///  - talk: Satz zu den Gesprächen der Agenten oder leer
    ///  - missing: [{beginning, folders, more}], moreMissing, rules: [{from, to}], ruleProblem, untouched: [Text]
    ///  - items: [{id, family, name, match: "missing" | "differs" | "conflict", weaker, chosen, needsFamily, lines:
    ///    [{label, text, here, there, strong}], consequences (wie `ProjectSettingsDraft::plan`), impact: [Satz], conflicts: [Satz]}]
    ///  - problem: warum es so nicht geht, oder leer; firstSetup: Der Aufbau wäre der erste und schaltet „durchsetzen“ ein
    ///  - rights: {here, there, weaker, possible, why} oder leer.
    ///
    /// `choice`: {rules: [{from, to}], families: [id], projects: [id], rights: bool, confirmed: stamp}.
    Q_INVOKABLE QVariantMap preview(const QString &id, bool startAgents, const QVariantMap &choice = {}) const;
    /// Führt aus, was `preview` mit diesem `stamp` gezeigt hat. Hat sich seither etwas geändert, geschieht nichts:
    /// {changed: true, preview}. Sonst der Bericht: {done: true, windows, sessions, sessionIds, notes, failed: [Satz],
    /// adopted: Zahl der Familien und Projekte, rights: übernommen?, talk, settings: Zahl, look: angewandte Ansicht oder leer, focusSession, nextPaneId}.
    /// Fehlt eine verlangte Bestätigung: {unconfirmed: true, preview}. Ließ sich der Aufbau nicht speichern:
    /// {failed: Satz, preview}; dann ist nichts geschehen.
    /// `protection`: Schlüssel der Schutzeinstellungen, die der Mensch einzeln gewählt hat.
    Q_INVOKABLE QVariantMap restore(const QString &id, const QString &stamp, bool startAgents, bool look, const QStringList &protection,
                                    const QVariantMap &choice = {});

    /// Was eine Vorschau weiß; nur für die Umsetzung (`SavedViewsPrepared.h`).
    struct Prepared;

signals:
    void changed();

private:
    Prepared prepare(const QString &id, bool startAgents, const QVariantMap &choice) const;
    void compareSetup(Prepared &p, const QVariantMap &choice) const;
    QVariantList effectRows(const Prepared &p) const;
    QVariantList setupRows(const Prepared &p) const;
    QVariantMap rightsRow(const Prepared &p) const;
    void describeTravel(const Prepared &p, QVariantMap *out) const;
    QVariantMap described(const Prepared &p) const;
    QVariantList noteRows(const Prepared &p, int most) const;
    QString sessionPlace(const Prepared &p, const QString &uid, int window) const;
    QVariantMap state() const;
    /// Wert, der jetzt gilt: aus `state`, sonst der gespeicherte.
    QVariant settingHere(const QVariantMap &state, const QString &key) const;

    QPointer<SessionModel> m_sessions;
    QPointer<WindowModel> m_windows;
    QPointer<SettingsIo> m_settings;
    mutable QJSValue m_create;
    mutable QJSValue m_state;
    mutable QJSValue m_actionLabel;
    savedview::SavedViewStore m_store;
};

}  // namespace qtmux
