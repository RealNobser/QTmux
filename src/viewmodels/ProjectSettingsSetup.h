#pragma once

#include <QObject>
#include <QString>
#include <QVariantMap>
#include <qqmlintegration.h>

namespace qtmux {

class HierarchyStore;
class TaskBookStore;

/// Projekt löschen, nur durch den Menschen (kein MCP-Werkzeug, F10). `planRemove` sagt vorher, was es für
/// offene Aufträge heißt; `removeProject` verlangt dessen `confirm` und lehnt ab, wenn sich seither etwas
/// geändert hat. Die Einstellungen eines Projekts ändert `ProjectSettingsDraft`.
class ProjectSettingsSetup : public QObject {
    Q_OBJECT
    QML_ELEMENT
public:
    explicit ProjectSettingsSetup(QObject *parent = nullptr);

    /// Projekt löschen: was das bedeutet; ändert nichts. {ok, error, project, openTasks (offene Aufträge
    /// des Projekts, auch Teile eines Familien-Auftrags), familyTasks (offene Familien-Aufträge an
    /// seinen Coordinator), sessions, text (fertige Rückfrage, nennt die Aufträge), confirm}. Gefragt
    /// wird immer.
    Q_INVOKABLE QVariantMap planRemove(const QString &projectId) const;
    /// Löscht das Projekt, wenn `confirm` noch stimmt, und zieht dabei alle diese Aufträge zurück; die
    /// Beteiligten bekommen Bescheid. Sitzungen laufen ohne Rolle weiter, Dateien bleiben. {ok, error}
    Q_INVOKABLE QVariantMap removeProject(const QString &projectId, const QString &confirm);

private:
    friend class TestProjectSettingsSetup;
    HierarchyStore *store() const;
    TaskBookStore *book() const;
    HierarchyStore *m_storeForTest = nullptr;
    TaskBookStore *m_bookForTest = nullptr;
};

}  // namespace qtmux
