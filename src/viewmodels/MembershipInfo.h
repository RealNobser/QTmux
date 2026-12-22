#pragma once

#include "HierarchyStore.h"

#include <QCoreApplication>
#include <QString>
#include <QVariantMap>

namespace qtmux::membershipinfo {

/// Die EINE Lesart der Zugehörigkeit EINER Sitzung für die Oberfläche (QTMUX-168): Karten der
/// Übersicht und Dialog (`RoleOverview::sessionEntry`), Flyout (`SessionModel::membershipFor`) und
/// Seitenleiste (`SidebarModel`) lesen hier. Als Header, damit Programme, die nur `SessionModel.cpp` bauen, keine weitere
/// Quelle brauchen.

/// Anzeigename einer Rolle, Fassung des Entwurfs; ohne Rolle leer.
inline QString roleName(hierarchy::Role r)
{
    using hierarchy::Role;
    switch (r) {
    case Role::MetaCoordinator: return QCoreApplication::translate("qtmux::RoleOverview", "Meta-Coordinator");
    case Role::Coordinator: return QCoreApplication::translate("qtmux::RoleOverview", "Coordinator");
    case Role::Worker: return QCoreApplication::translate("qtmux::RoleOverview", "Worker");
    case Role::Reviewer: return QCoreApplication::translate("qtmux::RoleOverview", "Reviewer");
    case Role::Tester: return QCoreApplication::translate("qtmux::RoleOverview", "Tester");
    case Role::None: break;
    }
    return {};
}

/// {role, roleName, nodeKind, nodeId, familyId, familyName} und nur am Projekt {projectId,
/// projectName}. Leer ohne Zugehörigkeit. Gibt es den Knoten nicht mehr, fehlen die Namen.
inline QVariantMap entry(const hierarchy::Hierarchy &h, const QString &uid)
{
    const auto m = h.membershipOf(uid);
    if (!m) return {};
    const bool project = m->node.kind == hierarchy::NodeKind::Project;
    QVariantMap out{{QStringLiteral("role"), hierarchy::roleKey(m->role)},
                    {QStringLiteral("roleName"), roleName(m->role)},
                    {QStringLiteral("nodeKind"), project ? QStringLiteral("project") : QStringLiteral("family")},
                    {QStringLiteral("nodeId"), m->node.id}};
    QString familyId = project ? QString() : m->node.id;
    if (project) {
        if (const hierarchy::Project *p = h.project(m->node.id)) {
            out.insert(QStringLiteral("projectId"), p->id);
            out.insert(QStringLiteral("projectName"), p->name);
            familyId = p->familyId;
        }
    }
    if (const hierarchy::Family *f = h.family(familyId)) {
        out.insert(QStringLiteral("familyId"), f->id);
        out.insert(QStringLiteral("familyName"), f->name);
    }
    return out;
}

} // namespace qtmux::membershipinfo
