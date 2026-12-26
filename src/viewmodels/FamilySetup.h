#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <qqmlintegration.h>

#include "FamilyRules.h"
#include "Hierarchy.h"

namespace qtmux {

class HierarchyStore;
class TaskBookStore;

/// Handgriffe des Menschen an der Familien-Ebene (QTMUX-170): Familie anlegen, umbenennen und
/// auflösen, Projekte zuordnen oder herausnehmen. Die Regeln liegen im Kern
/// (`core/FamilyRules`), hier kommen Ablage und Auftragsbuch dazu.
///
/// 🔑 Der Wechsel eines Projekts geht in zwei Schritten: `planMove` sagt vorher, was er für offene
/// Aufträge bedeutet; `moveProject` verlangt dessen `confirm` und lehnt ab, wenn sich seither
/// etwas geändert hat. So bestätigt der Mensch immer, was er gelesen hat.
/// 🔑 Kein MCP-Werkzeug (F10): den Aufbau ändert nur der Mensch.
class FamilySetup : public QObject {
    Q_OBJECT
    QML_ELEMENT
public:
    explicit FamilySetup(QObject *parent = nullptr);
    /// Was sich für offene Aufträge ändert, in Zahlen, je Satz eine Zeile; auch für die gespeicherte Sicht.
    static QStringList impactLines(const familyrules::Impact &i);

    // 🔑 Jeder Plan (`planMove`, `planFamily`, `planDissolve`) trägt `blocked`: der Satz über Prüfschritte, die danach
    // keinen Prüfer mehr haben, sonst leer. Die Oberfläche verlangt dafür ein Häkchen; `confirm` deckt ihn mit ab.

    /// [{id, name, projects: Zahl, sessions: Zahl an der Familie selbst}], nach Namen.
    Q_INVOKABLE QVariantList families() const;
    /// [{id, name, familyId, familyName}], nach Namen; `label` nennt dazu die Familie, wenn es eine hat.
    Q_INVOKABLE QVariantList projects() const;
    /// {ok, error, familyId}. Namen sind eindeutig (ohne Groß- und Kleinschreibung).
    Q_INVOKABLE QVariantMap createFamily(const QString &name);
    /// {ok, error}
    Q_INVOKABLE QVariantMap renameFamily(const QString &familyId, const QString &name);

    /// Name und Projekte einer Familie in EINEM Schritt. `projectIds` sind alle, die danach zu ihr
    /// gehören; `familyId` leer = neue Familie. `planFamily` ändert nichts: {ok, error, text, confirm},
    /// `text` nennt nur, was man den Häkchen nicht ansieht (ein Projekt verlässt eine andere Familie,
    /// steht danach ohne da, offene Aufträge), und ist sonst leer. Scheitert ein Projekt, nennt
    /// `projectId` es.
    Q_INVOKABLE QVariantMap planFamily(const QString &familyId, const QStringList &projectIds) const;
    /// Alles oder nichts, wenn `confirm` noch stimmt. {ok, error, familyId, projectId}
    Q_INVOKABLE QVariantMap applyFamily(const QString &familyId, const QString &name, const QStringList &projectIds,
                                        const QString &confirm);

    /// Familie auflösen: Projekte bleiben ohne Familie, Sitzungen an ihr verlieren Rolle und Platz,
    /// ihre offenen Aufträge werden zurückgezogen (wie bei „Projekt löschen“, P5). {ok, error, text,
    /// confirm}. `sessionNames`: Kennung → Anzeigename; er steht im Text, nicht im Abdruck (Titel
    /// laufender Programme wechseln ständig).
    Q_INVOKABLE QVariantMap planDissolve(const QString &familyId, const QVariantMap &sessionNames = {}) const;
    /// {ok, error}
    Q_INVOKABLE QVariantMap dissolveFamily(const QString &familyId, const QString &confirm);

    /// Was der Wechsel bedeutet; ändert nichts. `familyId` leer = aus der Familie nehmen.
    /// {ok, error, project, from, to (Namen, leer = ohne Familie), detached, releaseChanged,
    /// gatesUnstaffed (Zahlen offener Aufträge), affected (ändert sich für sie etwas?), summary (erste Zeile),
    /// text (fertiger Text für die Rückfrage), confirm}.
    Q_INVOKABLE QVariantMap planMove(const QString &projectId, const QString &familyId) const;
    /// Führt den Wechsel aus, wenn `confirm` aus `planMove` noch stimmt. {ok, error}
    Q_INVOKABLE QVariantMap moveProject(const QString &projectId, const QString &familyId, const QString &confirm);

private:
    friend class TestFamilySetup;
    HierarchyStore *store() const;
    TaskBookStore *book() const;
    HierarchyStore *m_storeForTest = nullptr;
    TaskBookStore *m_bookForTest = nullptr;
};

}  // namespace qtmux
