#pragma once

#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <qqmlintegration.h>

namespace qtmux {

class HierarchyStore;

/// Schalter „Rechte durchsetzen“ für die Einstellungsseite (QTMUX-169), mit der Auskunft, was
/// abgelehnt worden wäre. Alles wirkt sofort; der MCP-Server fragt den Modus bei jedem Aufruf.
/// Kein MCP-Werkzeug: Sonst könnte ein Agent die Regeln abschalten, die für ihn gelten.
class RoleRights : public QObject {
    Q_OBJECT
    QML_ELEMENT
    /// Werden Rechte durchgesetzt? Aus heißt: nur protokolliert.
    Q_PROPERTY(bool enforcing READ enforcing NOTIFY changed)
    /// Lässt es sich hier einschalten? Sonst nennt `unavailableText` den Grund. Ausschalten geht immer.
    Q_PROPERTY(bool switchable READ switchable CONSTANT)
    Q_PROPERTY(QString unavailableText READ unavailableText CONSTANT)
    /// Stufe für nicht erkannte Aufrufer: „allow“ (Vorgabe, wie heute), „read“ oder „deny“. Gilt nur,
    /// solange durchgesetzt wird.
    Q_PROPERTY(QString unknownCaller READ unknownCaller NOTIFY changed)
    /// Schaltet der nächste angelegte Aufbau das Durchsetzen ein (`HierarchyStore::enforcesFirstSetup`)?
    Q_PROPERTY(bool firstSetupEnforces READ firstSetupEnforces NOTIFY firstSetupChanged)

public:
    explicit RoleRights(QObject *parent = nullptr);

    bool enforcing() const;
    bool switchable() const;
    QString unavailableText() const;
    QString unknownCaller() const;
    bool firstSetupEnforces() const;

    /// Leerer Rückgabewert = gilt und ist gespeichert, sonst der Grund; dann ist nichts geändert.
    Q_INVOKABLE QString setEnforcing(bool on);
    Q_INVOKABLE QString setUnknownCaller(const QString &key);
    /// Die drei Stufen: [{key, label, text}], `text` sagt in einem Satz, was sie bedeutet.
    Q_INVOKABLE QVariantList unknownCallerLevels() const;

    /// Aus dem Protokoll der letzten `days` Tage (1 bis 90): {rows: [{role, roleName, tool, wouldRefuse,
    /// refused, last: Date}], more (Zahl der nicht genannten Zeilen), hasSetup, days, since: Date,
    /// complete, error}. `wouldRefuse`: Aufrufe, die durchgesetzt abgelehnt worden wären; `refused`:
    /// wirklich abgelehnte. Höchstens 50 Zeilen, die häufigsten zuerst. `since` ist der ältere Rand
    /// dessen, was das Protokoll belegt: `days` zurück, oder sein ältester Eintrag, wenn der jünger ist;
    /// ungültig, solange es leer ist. `complete` nur, wenn es den ganzen Zeitraum abdeckt; die Oberfläche
    /// nennt sonst `since` und nicht die Tage. Näherung: Gleiche Aufrufe binnen zehn Sekunden stehen als
    /// ein Eintrag im Protokoll und zählen ganz, wenn der letzte davon im Zeitraum liegt.
    /// Nennt keine Sitzung. Nicht erkannte Aufrufer stehen nicht darin, sie werden nur gezählt.
    Q_INVOKABLE QVariantMap refusals(int days = 7) const;

signals:
    void changed();
    void firstSetupChanged();

private:
    friend class TestRoleRights;
    HierarchyStore *store() const;
    void follow();
    HierarchyStore *m_storeForTest = nullptr;
    bool m_windowsForTest = false;
};

}  // namespace qtmux
