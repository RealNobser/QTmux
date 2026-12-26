#pragma once

#include "Hierarchy.h"
#include "RoleAudit.h"
#include "RoleBrief.h"
#include "RoleEnforce.h"
#include "SafeFileRead.h"

#include <QJsonObject>
#include <QObject>
#include <QSet>
#include <QString>

#include <functional>
#include <memory>
#include <utility>

class QTimer;

namespace qtmux {

/// Die EINE Stelle, die zur Laufzeit den Bestand (`hierarchy::Hierarchy`) hält, ihn in einer
/// eigenen Datei des Profils ablegt und das Protokoll der Rechte-Regel führt (QTMUX-167,
/// Stufe 2). Server und (später) Oberfläche lesen hier; geändert wird der Aufbau nur über die
/// Funktionen dieser Klasse, also durch die Anwendung, nie über MCP.
///
/// Gui-frei (QtCore). Eine Instanz je Prozess, angelegt in `main.cpp` (`setInstance`); Tests
/// legen eigene an und reichen sie durch.
///
/// 🔑 Eigene Datei statt Einstellungen: Der Bestand hat seine eigene Größengrenze
/// (`hierarchy::limits::kMaxJsonBytes`) und seine eigene Sicherung; in den Einstellungen
/// gälten deren Regeln (Import, Export, Zurücksetzen), und ein Zurücksetzen der Einstellungen
/// soll den Aufbau nicht wegwerfen.
///
/// Laden (`load`): über `safefile::read` mit der Grenze des Bestands, Urteil
/// `LoadResult::overwrite()`:
/// - `Allowed`: gelesen (oder keine Datei) — normales Schreiben.
/// - `AfterBackup` (kaputt, fremd, ungültig): mit leerem Bestand weiterarbeiten; vor dem
///   ersten Schreiben eine Sicherung `<datei>.bak-<zeitmarke>` anlegen, die nie überschrieben
///   wird. Scheitert die Sicherung, wird nicht geschrieben.
/// - `Never` (neuere Fassung, zu groß, keine reguläre Datei, nicht lesbar): mit leerem
///   Bestand arbeiten und diese Datei in dieser Laufzeit NIE schreiben.
/// In beiden Fällen ein Eintrag im Log und in `status()`.
///
/// Schreiben: atomar (`QSaveFile`), verzögert nach Änderungen (`saveDelayMs`) und beim
/// Beenden (`saveNow`). Ein gescheitertes Schreiben lässt die alte Datei stehen.
class HierarchyStore : public QObject {
    Q_OBJECT
public:
    enum class LoadState {
        NotLoaded,    ///< `load()` lief noch nicht
        Missing,      ///< keine Datei: leerer Bestand
        Loaded,       ///< gelesen
        Unreadable,   ///< kaputt oder fremd: leerer Bestand, Sicherung vor dem ersten Schreiben
        Refused       ///< neuer, zu groß oder keine Datei: leerer Bestand, nie schreiben
    };
    Q_ENUM(LoadState)

    /// `filePath`: Datei des Bestands; `auditPath`: Protokolldatei (leer = nur im Speicher).
    explicit HierarchyStore(const QString &filePath, const QString &auditPath = {},
                            roleaudit::AuditLog::Limits auditLimits = {},
                            QObject *parent = nullptr);
    ~HierarchyStore() override;

    /// Dateinamen im Datenordner des Profils.
    static QString fileName() { return QStringLiteral("hierarchy.json"); }
    static QString auditFileName() { return QStringLiteral("role-audit.jsonl"); }
    /// Pfad einer Datei im Datenordner des laufenden Profils (`AppDataLocation`; der Name der
    /// Anwendung trägt den Profil-Suffix, `QTMUX_PROFILE`). So berührt eine Testinstanz nie die
    /// Datei eines anderen Profils.
    static QString profileFilePath(const QString &fileName);

    /// Prozessweite Instanz (nullptr, solange keine gesetzt ist).
    static HierarchyStore *instance();
    static void setInstance(HierarchyStore *store);

    void load();
    LoadState loadState() const { return m_state; }
    /// Nahm das Lesen verbotene Zeichen aus der Datei, der Satz dazu für den Menschen; leer = nein oder
    /// abgehakt. Vor dem nächsten Schreiben entsteht eine Sicherung.
    QString cleanedNotice() const { return m_cleanedNotice; }
    void dismissCleanedNotice();
    /// Darf diese Datei in dieser Laufzeit geschrieben werden?
    /// Zählt jede Änderung in diesem Lauf. Eine Bestätigung des Menschen hängt daran: Sie gilt nur
    /// für den Stand, den er gesehen hat, auch wenn später derselbe Aufbau wiederkehrt.
    quint64 revision() const { return m_revision; }
    bool writable() const { return m_state != LoadState::Refused; }
    /// Nicht geladen (`Refused`), weil ein anderer Prozess die Datei beim Laden gesperrt hielt.
    bool lockedAtLoad() const { return m_locked; }
    /// Warum der gespeicherte Aufbau fehlt: `locked`, `damaged`, `empty` (Datei ohne Inhalt), `newer`, `too-large`,
    /// `no-access`, `not-a-file`. Leer: gelesen, es gibt keinen, oder ein neuer ersetzt ihn (`structureUnknown`).
    QString problemKey() const { return structureUnknown() ? m_problemKey : QString(); }
    /// Es gibt einen Aufbau, den QTmux nicht kennt (QTMUX-237). Endet mit dem nächsten Laden oder sobald ein neuer in
    /// der Datei steht; eine verweigerte (`Refused`) schreibt QTmux nie. Ist der neue wieder leer, gilt es erneut.
    bool structureUnknown() const;
    QString filePath() const { return m_path; }
    /// Angelegte Sicherung (leer = keine).
    QString backupPath() const { return m_backupPath; }

    /// Zustand für den Menschen und die spätere Oberfläche: {state, message, path, writable,
    /// backup, lastWriteError, dirty, checkMode}.
    Q_INVOKABLE QJsonObject status() const;

    const hierarchy::Hierarchy &hierarchy() const { return m_h; }

    // --- Ändern (nur die Anwendung; kein MCP-Werkzeug) ---
    bool upsertFamily(const hierarchy::Family &f, QString *why = nullptr);
    bool upsertProject(const hierarchy::Project &p, QString *why = nullptr);
    bool removeProject(const QString &id);
    bool removeFamily(const QString &id);
    bool setMembership(const hierarchy::Membership &m, QString *why = nullptr);
    bool clearMembership(const QString &sessionUid);
    /// Ersetzt den ganzen Bestand (Tests, spätere Oberfläche).
    void replace(const hierarchy::Hierarchy &h);

    /// Eine Sitzung wurde ENDGÜLTIG geschlossen (nicht beim Beenden von QTmux): Ihre
    /// Zugehörigkeit fällt weg. Eine Sitzung, die nach einem Neustart nicht zurückkommt, behält
    /// sie (ENTSCHIEDEN, Owner 2026-12-21, F18; die vier Wege, auf denen das geschieht, stehen
    /// im Zielbild, Abschnitt „F18“). Gekennzeichnet wird das in `list_team`/`whoami` (`running`).
    void sessionClosed(const QString &sessionUid);

    // --- Rollenbrief (Tranche 5): Zustellstand je Sitzung, nur zur Laufzeit ---
    /// Welcher Brief über welchen Weg ging (`rolebrief::Ledger`). Server und Oberfläche lesen
    /// hier; `noteBrief` meldet jede Änderung mit `briefStateChanged`.
    /// 🔑 Vermerkt und verglichen wird nicht der Text, sondern seine Grundlage im jetzigen
    /// Bestand (`rolebrief::basisFor`, N9): ohne Sitzungsnummern und ohne die übrigen
    /// Beteiligten. `text` sagt nur, ob es einen Brief gab (leer = nichts vermerken).
    const rolebrief::Ledger &briefLedger() const { return m_ledger; }
    void noteBrief(const QString &sessionUid, rolebrief::Way way, bool ok, const QString &text,
                   const QString &via = {}, const QString &detail = {});
    /// Zustellstand gegen den jetzigen Bestand.
    rolebrief::State briefState(const QString &sessionUid) const;
    QJsonObject briefStateJson(const QString &sessionUid) const;
    /// Sitzungen, die gerade erst mit Rolle angelegt wurden (Rollensatz): Sie bekommen ihren
    /// Brief beim Verbinden und beim Gesprächsbeginn, nicht als Nachricht (ihr Agent hat noch
    /// keinen Eingang). `takeExpectsStartBrief` liefert und vergisst den Vermerk.
    void expectStartBrief(const QString &sessionUid) { m_expectStart.insert(sessionUid); }
    bool takeExpectsStartBrief(const QString &sessionUid) { return m_expectStart.remove(sessionUid); }
    bool expectsStartBrief(const QString &sessionUid) const { return m_expectStart.contains(sessionUid); }
    /// Wie viele Sitzungen gerade einen Brief beim Start erwarten (Tests, Aufräumen).
    int expectedStartBriefs() const { return int(m_expectStart.size()); }

    // --- Schreiben ---
    void setSaveDelayMs(int ms) { m_saveDelayMs = ms; }
    int saveDelayMs() const { return m_saveDelayMs; }
    /// Ungeschriebene Änderungen?
    bool dirty() const { return m_dirty; }
    /// Schreibt sofort, falls nötig. true = die Datei entspricht danach dem Bestand (oder es
    /// gab nichts zu schreiben); false = nicht geschrieben (`Refused`, Sicherung oder
    /// Schreiben gescheitert; die alte Datei steht unverändert).
    bool saveNow();
    /// Schreibt `h` sofort und übernimmt es erst danach (J4). Bei `false` ist nichts geändert, auch
    /// kein Signal ging hinaus; `why` sagt den Grund. Für Handgriffe des Menschen, deren „gelungen“
    /// den nächsten Start überstehen muss.
    bool commit(const hierarchy::Hierarchy &h, QString *why = nullptr);
    /// Wie `commit`, für die Handgriffe, die einen Aufbau ANLEGEN (Projekt, Familie, Rollensatz). Ist es
    /// der erste, gilt damit „durchsetzen“, ausdrücklich gespeichert (Owner 2026-12-25, QTMUX-213; Bedingung:
    /// `enforcesFirstSetup`). Bei `false` steht auch die Stufe wie vorher.
    bool commitSetup(const hierarchy::Hierarchy &h, QString *why = nullptr);
    /// Schaltet der nächste angelegte Aufbau „durchsetzen“ ein? Nur, wo es sich einschalten lässt, solange
    /// es keinen Aufbau gibt, die Datei nicht unlesbar oder leer vorlag und der Mensch die Stufe nie
    /// gewählt hat. Die Dialoge sagen es dem Menschen vorher (`qml/Ui/FirstSetupNote.qml`).
    bool enforcesFirstSetup() const;
    /// Der Aufbau, den das letzte `commitSetup` angelegt hat, ist zurückgenommen: Die Stufe steht wieder wie
    /// vorher. Tut nichts, wenn es keine gesetzt hat, der Mensch sie seither gewählt hat oder noch etwas da ist.
    void revertFirstSetup();
    QString lastWriteError() const { return m_lastWriteError; }

    // --- Rechte-Regel ---
    roleaudit::AuditLog &audit() { return *m_audit; }
    const roleaudit::AuditLog &audit() const { return *m_audit; }
    roleaudit::Mode checkMode() const { return m_mode; }
    /// Was ein nicht erkannter Aufrufer unter `enforce` darf (E18, `roles/unknownCaller`).
    roleenforce::UnknownCaller unknownCaller() const { return m_unknownCaller; }
    /// Liest den Modus aus der Einstellung `roleaudit::kSettingKey` neu.
    void reloadSettings();
    /// Handgriff des Menschen: gilt sofort und übersteht den Neustart. Bei `false` ist nichts
    /// geändert, `why` sagt den Grund. Eine nie gewählte Stufe, die gleich bleibt, wird dabei nicht zur
    /// gewählten (nur `u` geändert).
    bool saveRights(roleaudit::Mode m, roleenforce::UnknownCaller u, QString *why = nullptr);
    /// Für Tests; persistiert nicht.
    void setCheckMode(roleaudit::Mode m) { m_mode = m; }
    void setUnknownCaller(roleenforce::UnknownCaller u) { m_unknownCaller = u; }
    void setSwitchableForTest(bool on) { m_switchable = on; }
    /// Nimmt die Einträge eines Urteils ins Protokoll und stellt das Schreiben der Datei ein.
    void recordAudit(const QList<roleaudit::Entry> &entries);

    /// Test-Naht: ersetzt das Lesen der Datei. Nur für Tests.
    void setReaderForTest(const safefile::Reader &r) { m_reader = r; }
    /// Test-Naht: ersetzt das Schreiben der Datei (true = geschrieben). Nur für Tests.
    void setWriterForTest(std::function<bool(const QString &, const QByteArray &, QString *)> w)
    {
        m_writerForTest = std::move(w);
    }

signals:
    void changed();
    void saveFailed(const QString &reason);
    /// Modus oder Stufe für nicht erkannte Aufrufer haben sich geändert.
    void rightsChanged();
    /// Der Zustellstand des Rollenbriefs einer Sitzung hat sich geändert.
    void briefStateChanged(const QString &sessionUid);

private:
    void touch();
    bool makeBackup();
    void scheduleAuditFlush();

    QString m_path;
    hierarchy::Hierarchy m_h;
    LoadState m_state = LoadState::NotLoaded;
    bool writeOut(const QByteArray &data);
    bool m_locked = false;
    bool m_replaced = false;   ///< seit dem Laden geschrieben
    QString m_problemKey;
    safefile::Reader m_reader = safefile::read;
    QString m_message;
    QString m_backupPath;
    QString m_lastWriteError;
    bool m_dirty = false;
    /// Gelesen aus einer älteren Fassung oder beim Lesen bereinigt: Vor dem ersten Schreiben kommt eine Sicherung.
    bool m_backupFirst = false;
    QString m_cleanedNotice;
    int m_saveDelayMs = 2000;
    QTimer *m_saveTimer = nullptr;
    QTimer *m_auditTimer = nullptr;
    std::unique_ptr<roleaudit::AuditLog> m_audit;
    roleaudit::Mode m_mode = roleaudit::Mode::Log;
    roleenforce::UnknownCaller m_unknownCaller = roleenforce::UnknownCaller::Allow;
    bool m_switchable = roleenforce::switchable();
    /// Keine Datei oder eine gelesene: Ein leerer Bestand heißt dann wirklich „kein Aufbau“.
    bool m_emptyIsTrue = false;
    bool m_firstSetup = false;   ///< das letzte `commitSetup` hat die Stufe gesetzt
    quint64 m_revision = 0;
    std::function<bool(const QString &, const QByteArray &, QString *)> m_writerForTest;
    rolebrief::Ledger m_ledger;
    QSet<QString> m_expectStart;
};

}  // namespace qtmux
