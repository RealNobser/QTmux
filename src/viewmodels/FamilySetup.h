#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <qqmlintegration.h>

#include "Hierarchy.h"

namespace qtmux {

class HierarchyStore;
class TaskBookStore;

/// Handgriffe des Menschen an der Familien-Ebene (QTMUX-170): Familie anlegen und umbenennen,
/// ein Projekt einer Familie zuordnen oder herausnehmen. Die Regeln liegen im Kern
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

    /// [{id, name, projects: Zahl, sessions: Zahl an der Familie selbst}], nach Namen.
    Q_INVOKABLE QVariantList families() const;
    /// {ok, error, familyId}. Namen sind eindeutig (ohne Groß- und Kleinschreibung).
    Q_INVOKABLE QVariantMap createFamily(const QString &name);
    /// {ok, error}
    Q_INVOKABLE QVariantMap renameFamily(const QString &familyId, const QString &name);

    /// Was der Wechsel bedeutet; ändert nichts. `familyId` leer = aus der Familie nehmen.
    /// {ok, error, project, from, to (Namen, leer = ohne Familie), detached, releaseChanged,
    /// gatesUnstaffed (Zahlen offener Aufträge), text (fertiger Text für die Rückfrage), confirm}.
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
