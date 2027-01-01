#pragma once

#include <QObject>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <qqmlintegration.h>

#include <functional>

#include "ProjectProposal.h"
#include "RoleSet.h"
#include "SessionModel.h"   // vollständiger Typ für Q_PROPERTY(SessionModel*)
#include "WindowModel.h"    // vollständiger Typ für Q_PROPERTY(WindowModel*)

class QTimer;

namespace qtmux {

class HierarchyStore;
class Session;

/// Anbindung für die Oberfläche zu Rollen und Hierarchie (QTMUX-167/172, Stufe 2, Tranche 5):
/// **Projekt anlegen** aus Vorschlägen (Umstieg der Gruppen) und **Rollensatz** für ein
/// Verzeichnis. Die Regeln liegen Gui-frei im Kern (`ProjectProposal`, `RoleSet`); hier
/// kommen Sitzungen, Einstellungen des Profils und die Ablage dazu.
///
/// 🔑 Öffnet nie etwas von selbst: Beim Start meldet sie nur `hasProposals`; ob und wann ein
/// Dialog kommt, entscheidet die Oberfläche anhand von `suggestMode`.
/// 🔑 Kein MCP-Werkzeug (F10): den Aufbau ändert nur der Mensch.
class RoleSetup : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(qtmux::SessionModel *sessions READ sessions WRITE setSessions NOTIFY sessionsChanged)
    /// Für die Gruppe der Windows, die der Rollensatz anlegt (optional; ohne bleibt die Gruppe
    /// an der Sitzung stehen und das Window ohne Gruppe).
    Q_PROPERTY(qtmux::WindowModel *windows READ windows WRITE setWindows NOTIFY windowsChanged)
    Q_PROPERTY(bool hasProposals READ hasProposals NOTIFY proposalsChanged)
    Q_PROPERTY(int proposalCount READ proposalCount NOTIFY proposalsChanged)
    Q_PROPERTY(QString suggestMode READ suggestMode WRITE setSuggestMode NOTIFY suggestModeChanged)
    Q_PROPERTY(QString roleSetTemplate READ roleSetTemplate NOTIFY roleSetTemplateChanged)

public:
    explicit RoleSetup(QObject *parent = nullptr);

    SessionModel *sessions() const { return m_sessions; }
    void setSessions(SessionModel *m);
    WindowModel *windows() const { return m_windows; }
    void setWindows(WindowModel *w);

    // --- Projekt anlegen (Vorschläge) -------------------------------------------
    /// Beide zählen für den HINWEIS: ohne die mit „Später“ zurückgestellten.
    bool hasProposals() const { return proposalCount() > 0; }
    int proposalCount() const;
    /// „start“ (Vorgabe: beim Start melden, dass es Vorschläge gibt), „never“ (nur auf
    /// Anfrage). Je Profil gespeichert.
    QString suggestMode() const;
    void setSuggestMode(const QString &mode);

    /// Vorschläge neu berechnen (aus den laufenden Sitzungen, ihren Gruppen und Git).
    Q_INVOKABLE void refreshProposals();
    /// Je Vorschlag {key, source: "group"|"root", name, shortName, family, groupName,
    /// dirs: [{path, worktree}], sessions: [{id, uid, title}], occasions: [Schlüssel], postponed,
    /// joinProjectId, joinProjectName}.
    /// `join…`: ein vorhandenes Projekt, zu dem der Vorschlag passt (eine seiner Sitzungen arbeitet in
    /// dessen Verzeichnis, sonst derselbe Name); leer = keines. Dann bietet der Dialog an, dorthin zu
    /// gehen, statt ein zweites gleichen Namens anzulegen.
    /// Zurückgestellte („Später“) stehen mit `postponed: true` dabei: Wer den Dialog selbst öffnet,
    /// findet sie wieder; nur der Hinweis lässt sie aus.
    Q_INVOKABLE QVariantList proposals() const;
    /// Übernimmt den Vorschlag: Projekt im Aufbau, die Sitzungen OHNE Rolle zugeordnet. Die
    /// Gruppen der Seitenleiste bleiben, wie sie sind. `family` leer = ohne Familie; ein
    /// unbekannter Name legt sie an. Leerer Rückgabewert = gelungen, sonst der Grund.
    /// `joinProjectId`: kein neues Projekt, sondern Verzeichnisse und Sitzungen zu diesem dazu; Name,
    /// Kürzel und Familie des Projekts bleiben.
    /// Z1: `dirs` (Pfade wie in `proposals()`) und `sessions` (`uid`) wählen aus, was übernommen
    /// wird; nicht angegeben (undefined) = alles, eine leere Liste = nichts davon. Was nicht zum
    /// Vorschlag gehört oder nicht mehr läuft, lehnt den ganzen Aufruf ab (nichts still
    /// übergangen). Ohne Auswahl gilt wie bisher: inzwischen geschlossene Sitzungen fallen weg.
    Q_INVOKABLE QString acceptProposal(const QString &key, const QString &name,
                                       const QString &shortName, const QString &family = {},
                                       const QVariant &dirs = {}, const QVariant &sessions = {},
                                       const QString &joinProjectId = {});
    /// Z2: Vorschlag für ein beliebiges Verzeichnis im Format eines Eintrags von `proposals()`,
    /// dazu `error` (leer = gelungen; sonst der Satz, bei „gehört schon zu“ mit `projectId` und
    /// `projectName`). Git-Wurzel mit Worktrees, sonst das Verzeichnis selbst (E9); auch ohne
    /// laufende Sitzung und auch, wenn der Vorschlag abgelehnt war. Angenommen wird über
    /// `acceptProposal` mit dem `key` (gilt bis zum nächsten Aufruf für dasselbe Verzeichnis).
    Q_INVOKABLE QVariantMap proposalForDirectory(const QString &dir);
    /// Kann aus dem Arbeitsverzeichnis der laufenden Sitzung `uid` ein Projekt werden: {name, dir},
    /// sonst leer (kein Verzeichnis, Heimatverzeichnis, gehört schon zu einem Projekt). Merkt nichts;
    /// den Vorschlag selbst holt `proposalForDirectory(dir)`.
    Q_INVOKABLE QVariantMap projectOfferFor(const QString &uid) const;
    /// Projekt, zu dem das Verzeichnis gehört; leer = zu keinem.
    Q_INVOKABLE QString projectIdOfDirectory(const QString &dir) const;
    /// „Später“: Der Hinweis nennt ihn bis zum nächsten Start von QTmux nicht mehr.
    Q_INVOKABLE void postponeProposal(const QString &key);
    /// × am Hinweis: Was es gerade gibt, meldet er bis zum nächsten Start nicht mehr; im Dialog steht es weiter.
    Q_INVOKABLE void dismissProposals();
    /// „Nicht mehr vorschlagen“: je Profil gespeichert, widerrufbar.
    Q_INVOKABLE void rejectProposal(const QString &key);
    Q_INVOKABLE void unrejectProposal(const QString &key);
    Q_INVOKABLE QStringList rejectedProposals() const;

    // --- Rollensatz ----------------------------------------------------------------
    /// Die Vorlage als JSON (je Profil gespeichert; ohne Eintrag die Auslieferungsvorgabe).
    QString roleSetTemplate() const;
    /// Setzt die Vorlage. Leerer Rückgabewert = gespeichert, sonst der Grund.
    Q_INVOKABLE QString setRoleSetTemplate(const QString &json);
    Q_INVOKABLE void resetRoleSetTemplate();
    /// Namen der vorhandenen Familien (Auswahl im Dialog; die Familie ist freiwillig).
    Q_INVOKABLE QStringList familyNames() const;
    /// Was der Rollensatz für `dir` anlegen würde: {dir, projectExists, name, shortName, family,
    /// executable, fingerprint, sessions: [{slot, role, roleName, agent, model, extraArgs, title, line,
    /// skipped}], issues: [{kind, slot, text, blocking}]}. Dazu `dirUnchecked` und `dirNote` (J8): Ein
    /// Netzpfad wird beim Planen nicht angefasst, erst beim Anlegen; `dirNote` ist der Satz dafür,
    /// sonst leer. `originUid` ist die Sitzung, aus der heraus der Mensch anlegt (QTMUX-209, leer = keine);
    /// `origin` nennt sie: {uid, joins, text}. Sie kommt ohne Rolle ins Projekt, wenn sie nirgends hingehört und
    /// in einem seiner Verzeichnisse arbeitet.
    Q_INVOKABLE QVariantMap planRoleSet(const QString &dir, const QString &originUid = {}) const;
    /// `family` (Stufe 5) nur für ein neues Projekt: leer = ohne Familie, ein unbekannter Name legt
    /// sie an. Für ein vorhandenes Projekt lehnt eine andere Familie den Lauf ab; wechseln lässt
    /// sie sich dort nur über den Aufbau.
    /// Führt den Plan aus, wenn er noch derselbe ist (`fingerprint` aus planRoleSet). Anlegen
    /// ist alles oder nichts: {ok, error, projectId, sessions: [{id, uid, title, role}],
    /// placement: "pending"}. Bei einem Fehler mitten im Anlegen nimmt der Lauf sich zurück und nennt
    /// das Ergebnis mit denselben Feldern wie `roleSetPlaced` (H7): rolledBack, undone, remaining,
    /// saved. Lässt sich eine Sitzung nicht schließen, behält sie Rolle und Projekt. Die Ausgangssitzung
    /// schließt kein Rückweg; sie gehört danach wieder nirgends hin.
    /// 🔑 Ein Window bekommt eine neue Sitzung erst NACH der Rückkehr (die Oberfläche legt es
    /// beim Einfügen der Zeile verzögert an). Darum hängt das Ergebnis nicht daran: Sobald jede
    /// angelegte Sitzung ein Window hat, setzt RoleSetup dessen Gruppe und meldet
    /// `roleSetPlaced` ({ok, projectId, sessions, unplaced: [id], closed: [id], rolledBack, error});
    /// `closed` sind Sitzungen des Satzes, die der Mensch inzwischen geschlossen hat: Das ist kein
    /// Fehlschlag, der Rest des Satzes bleibt stehen (Z6). Kommt ein Window
    /// nicht binnen `placementTimeoutMs`, meldet es ok=false mit den Sitzungen ohne Window und
    /// nimmt den Lauf zurück wie bei einem Fehlschlag in der Mitte (Z3, Annahme): Es schließt die
    /// Sitzungen DIESES Laufs und entfernt ihre Zugehörigkeiten und das Projekt, wenn der Lauf es
    /// angelegt hat und niemand sonst darin steht (sonst `projectKept`). Dann nennt das Signal, was
    /// WIRKLICH geschah (Z6): `rolledBack` nur, wenn nichts übrig und der Stand gespeichert ist;
    /// `undone` und `remaining` je [{kind: "session"|"project"|"family", id, name}], `name` fertig zum
    /// Anzeigen („Sitzung „AL Tester““, bei Sitzungen der Titel); `saved`; `onDisk` sagt, was
    /// gespeichert ist: "current" (wie im Speicher), "role-set" (noch der ganze Satz) oder "before" (der
    /// Stand vor dem Lauf, M2). `error` ist der fertige Satz dazu, nennt das Übrige und eine
    /// vollständige Rücknahme selbst (M3).
    /// Z4 (Testhilfe): Mit gesetztem `QTMUX_PROFILE` lässt `QTMUX_ROLESET_FAIL_AT=<n>` den Lauf
    /// nach dem Anlegen der Sitzung in Zeile n (ab 1, wie `slot`+1) scheitern; im
    /// Standardprofil wirkt die Variable nie.
    Q_INVOKABLE QVariantMap executeRoleSet(const QString &dir, const QString &fingerprint,
                                           const QString &name = {}, const QString &shortName = {},
                                           const QString &family = {}, const QString &originUid = {});

    /// Rollensatz für eine Familie (QTMUX-170): der Meta-Coordinator mit Agent und Modell aus der
    /// Vorlage. `dir` leer = der Vorschlag. Felder wie `planRoleSet` (`familyId`, `family` = Name der
    /// Familie, höchstens eine Zeile in `sessions`), dazu `suggestedDir`: das gemeinsame
    /// Elternverzeichnis der Projekte, leer = der Mensch wählt (`choose-directory`). Gibt es schon
    /// einen Meta-Coordinator, ist die Zeile übersprungen und genannt.
    Q_INVOKABLE QVariantMap planFamilySet(const QString &familyId, const QString &dir = {}) const;
    /// Führt ihn aus, mit denselben Regeln wie `executeRoleSet` (Abdruck, alles oder nichts,
    /// `roleSetPlaced`); statt `projectId` steht im Ergebnis und im Signal `familyId`. `dir` ist das
    /// Feld `dir` des Plans.
    Q_INVOKABLE QVariantMap executeFamilySet(const QString &familyId, const QString &dir, const QString &fingerprint);

    /// Zustellstand des Rollenbriefs der Sitzung in `row`: none | pending | reached | stale |
    /// unreached (Kern `rolebrief::State`).
    Q_INVOKABLE QString roleBriefState(int row) const;

signals:
    void sessionsChanged();
    void proposalsChanged();
    void suggestModeChanged();
    void roleSetTemplateChanged();
    void windowsChanged();
    /// Platzierung eines ausgeführten Rollensatzes (siehe `executeRoleSet`).
    void roleSetPlaced(const QVariantMap &result);
    /// Ein Zustellstand hat sich geändert (Zeile ist nicht fest: per Kennung neu lesen).
    void roleBriefStateChanged();

private:
    friend class TestRoleSetup;
    HierarchyStore *store() const;
    roleset::Template currentTemplate() const;
    roleset::Environment environment() const;
    QList<proposal::SessionInfo> sessionInfos() const;
    roleset::Origin originOf(const QString &uid) const;
    static QString keyOf(const proposal::Proposal &p);
    void scheduleRefresh();
    QVariantMap planMap(const roleset::Plan &p) const;
    /// Legt die Sitzungen des Plans am Knoten an. `h` ist der Aufbau mit allem, was der Lauf dafür
    /// schon angelegt hat (Projekt, Familie), noch nicht gespeichert.
    QVariantMap runPlan(const roleset::Plan &p, hierarchy::Hierarchy h, const hierarchy::NodeRef &node,
                        bool projectCreated, const QString &createdFamilyId);
    void watchPlacement(const QList<int> &ids, const QStringList &uids,
                        const hierarchy::NodeRef &node, bool projectCreated, const QString &createdFamilyId,
                        const QVariantList &sessions, const QString &joined);
    /// `joined`: die Ausgangssitzung, wenn dieser Lauf sie ins Projekt genommen hat.
    QVariantMap rollBackRoleSet(const QVariantList &sessions, const QStringList &uids, const hierarchy::NodeRef &node,
                                bool projectCreated, const QString &createdFamilyId, const QString &reason,
                                const QString &joined, bool wasSaved = true);
    QVariantMap proposalMap(const proposal::Proposal &p) const;
    proposal::DirectoryProposal forDirectory(const QString &dir) const;
    /// Zu welchem vorhandenen Projekt ein Vorschlag passt.
    struct JoinTarget {
        QString id;                  ///< leer = keines
        bool nameOnly = false;       ///< nur der Name passt, kein Verzeichnis gehört dorthin
        bool dirsElsewhere = false;  ///< ein Verzeichnis gehört schon zu einem ANDEREN Projekt
    };
    JoinTarget joinTarget(const proposal::Proposal &p) const;
    const proposal::Proposal *findProposal(const QString &key) const;
    static int failAtForTest();

    QPointer<SessionModel> m_sessions;
    QPointer<WindowModel> m_windows;
    /// Vorschläge erst nach einer Ruhezeit zählen: nicht auf dem Weg, der das Fenster beim
    /// Start aufhält, und erst, wenn die Wiederherstellung ihre Sitzungen eingefügt hat (N10).
    QTimer *m_refreshTimer = nullptr;
    int m_refreshDelayMs = 1500;
    int m_placementTimeoutMs = 10000;
    QList<proposal::Proposal> m_proposals;
    QList<proposal::Proposal> m_dirProposals;   ///< aus `proposalForDirectory`, je Schlüssel einer
    /// M3: je Schlüssel der zuletzt gelieferte Vorschlag; angenommen wird, was er zeigte.
    mutable QHash<QString, proposal::Proposal> m_shown;
    /// Vorschläge, zu denen bis zum nächsten Start kein Hinweis mehr kommt. Gemerkt sind auch ihre Verzeichnisse
    /// und Sitzungen: Kommt eine der Sitzungen in eine Gruppe, trägt derselbe Vorschlag einen anderen Schlüssel.
    /// Verzeichnisse allein genügen nur nach ×, das alles ausblendet: Zwei Gruppen können eine Wurzel teilen, und
    /// „Später“ bei der einen darf die andere nicht verschlucken.
    struct Quiet {
        bool dirsAlone = false;
        QSet<QString> keys, dirs, sessions;
        void add(const proposal::Proposal &p);
        bool contains(const proposal::Proposal &p) const;
    };
    Quiet m_postponed;   ///< „Später“ im Dialog
    Quiet m_dismissed{.dirsAlone = true, .keys = {}, .dirs = {}, .sessions = {}};   ///< × am Hinweis
    QHash<QString, JoinTarget> m_join;   ///< je Schlüssel das passende Projekt, beim Zählen bestimmt
    /// Titel der Sitzungen aus den Vorschlägen: Ist eine inzwischen geschlossen, nennt die Meldung
    /// trotzdem ihren Titel und nicht ihre Kennung.
    QHash<QString, QString> m_knownTitles;
    QString titleOf(const QString &uid) const;
    void rememberTitles(const proposal::Proposal &p);
    // Test-Nähte.
    HierarchyStore *m_storeForTest = nullptr;
    std::function<roleset::Environment()> m_envForTest;
    std::function<QList<proposal::SessionInfo>()> m_infosForTest;
    /// Legt die Sitzung an (Vorgabe: `createShellSession(dir, {}, line)`); Zeile oder -1.
    std::function<int(const QString &dir, const QString &line)> m_createForTest;
    /// Schließt beim Zurücknehmen die Sitzung in dieser Zeile (Vorgabe: `closeSession`).
    std::function<void(int row)> m_closeForTest;
    bool m_settingsFailForTest = false;   ///< die Einstellungen nehmen nichts an
};

}  // namespace qtmux
