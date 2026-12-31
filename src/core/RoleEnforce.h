#pragma once

#include "RoleAudit.h"

#include <QJsonObject>
#include <QString>

/// Rechte-Regel durchsetzen (QTMUX-169, Stufe 4, Teil 5). Gui-frei. Entscheidet aus dem Modus,
/// der Einstellung für nicht erkannte Aufrufer, dem Bestand und dem Urteil von
/// `roleaudit::evaluate`, ob ein MCP-Aufruf abgelehnt wird. Kürzen von Auflistungen und Filtern
/// von Ereignissen macht die Anbindung (sie kennt die Antwortformen).
///
/// 🔑 Bestandsschutz: Ohne Modus `enforce`, ohne Bestand und für den Menschen lehnt `judge` nie
/// ab. Für Sitzungen ohne Rolle sorgt der AUFRUFER dafür (D10): Die Anbindung fragt `judge` für
/// sie gar nicht, weil `roleaccess::restricted` falsch ist; `judge` selbst lehnt auch für sie ab,
/// sobald `ev` Ablehnungen trägt (Tabelle `judgeTable`, Zeilen „ohne Rolle“). Die Oberfläche geht
/// nicht über MCP und ist nie betroffen.
/// 🔑 Kein MCP-Werkzeug schaltet den Modus oder die Einstellung um (Schutz vor dem Aussperren):
/// Beides steht nur in den Einstellungen des Menschen.
namespace qtmux::roleenforce {

using hierarchy::Hierarchy;

/// Was ein nicht erkannter Aufrufer unter `enforce` darf (E18): wie heute, nur lesen, nichts.
/// Eine Sitzung, die nur behauptet ist (`Caller::Source::Claimed`), gilt unter „nur lesen“ und
/// „ablehnen“ als nicht erkannt (F20).
enum class UnknownCaller { Allow, Read, Deny };
inline constexpr const char *kUnknownCallerKey = "roles/unknownCaller";
QString unknownCallerKey(UnknownCaller u);
/// Unbekannt oder leer → `Allow` (Vorgabe „wie heute“).
UnknownCaller unknownCallerFromKey(const QString &key);

/// Lässt sich „durchsetzen“ auf dieser Plattform einschalten? Unter Windows noch nicht (R2-7): erst,
/// wenn die Zuordnung Verbindung zu Sitzung dort in der CI belegt ist. `windows` nur für Tests.
bool switchable(bool windows =
#if defined(Q_OS_WIN)
                    true
#else
                    false
#endif
);

/// Der Modus, der wirklich gilt: Ein gespeichertes `enforce` wirkt nicht, wo es sich nicht einschalten
/// lässt (etwa aus einer von Hand geänderten Einstellung); dann wird nur protokolliert.
roleaudit::Mode effectiveMode(roleaudit::Mode stored, bool switchableHere = switchable());

/// Ändert das Werkzeug nichts? Wahr, wenn jede Prüfung seiner Zeile Sehen oder Bildschirm-Lesen
/// ist, dazu `whoami` und `message_status` (reine Auskunft über den Aufrufer). Grundlage der
/// Stufe „nur lesen“ (A18). Unbekannte Werkzeuge: falsch.
bool changesNothing(const QString &tool);

/// Text zu einem Grund der Rechte-Regel in der Sprache der App.
QString reasonText(roleaccess::Reason r);

/// Ergebnis: abgelehnt oder nicht. `reason` ist sprachfrei (`roleaccess::reasonKey` bzw.
/// `unknown-caller`, `unknown-caller-read-only`), `message` übersetzt.
struct Verdict {
    bool refused = false;
    QString reason;
    QString message;
    /// `{"error":"role-denied","reason":…,"message":…}`
    QJsonObject toJson() const;
};

/// Hat der Bestand überhaupt etwas? Ohne Zugehörigkeit, Projekt und Familie ändert die Regel nichts.
bool hasSetup(const Hierarchy &h);

/// Gilt der Aufrufer im Sinn von E18 als nicht erkannt? (nicht erkannt oder nur behauptet bei
/// „nur lesen“/„ablehnen“)
bool treatAsUnknown(const roleaccess::Caller &c, UnknownCaller u);

/// Urteil. `ev` ist das Ergebnis von `roleaudit::evaluate` für einen Aufrufer mit Rolle (sonst
/// leer). Ablehnungen von Auflistungen (`AllSessions`, `Senders`) führen nicht zur Ablehnung:
/// Diese Antworten kürzt die Anbindung. Ein Fehler der Beurteilung (`ev.errors`) lehnt ab.
Verdict judge(roleaudit::Mode mode, UnknownCaller uc, const Hierarchy &h, const roleaccess::Caller &c,
              const QString &tool, const roleaudit::Evaluation &ev);

/// Urteil unter `enforce`, solange es einen Aufbau gibt, den QTmux nicht kennt (`HierarchyStore::structureUnknown`):
/// Nur, was `changesNothing`, geht durch (`structure-not-loaded`). `Deny` für nicht erkannte Aufrufer bleibt strenger.
Verdict judgeWithoutStructure(UnknownCaller uc, const roleaccess::Caller &c, const QString &tool);

/// Die Prüfung selbst ist gescheitert (Ausnahme): unter `enforce` abgelehnt (`role-check-failed`).
Verdict checkFailed();

/// Ein Aufrufer, der sich nicht mehr feststellen lässt, wird nicht bedient. Gilt in jedem Modus, mit
/// und ohne Aufbau und unabhängig von `UnknownCaller`.
inline constexpr const char *kUntraceableCaller = "caller-not-traceable";
Verdict untraceableCaller();

/// Die Verbindung steht, aber QTmux findet das Programm dahinter nicht. Nur unter `enforce` mit Aufbau,
/// dort unabhängig von `UnknownCaller`.
inline constexpr const char *kUnidentifiedProgram = "caller-not-identified";
Verdict unidentifiedProgram();

/// `withoutRole` unter `enforce`: abgelehnt, bevor etwas entsteht (`without-role-not-allowed`). Eine Sitzung
/// ohne Rolle wäre dort von jeder Einschränkung frei.
Verdict withoutRoleRefused();

}  // namespace qtmux::roleenforce
