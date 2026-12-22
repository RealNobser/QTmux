#pragma once

#include <QByteArray>
#include <QList>
#include <QtGlobal>

#include <functional>
#include <optional>

namespace qtmux::procinfo {

/// PID des lokalen TCP-Clients, der den ephemeren Port `clientPort` belegt und
/// mit unserem Server-Port `serverPort` (auf 127.0.0.1) verbunden ist; -1 wenn
/// nicht gefunden. Dient dazu, den per MCP verbundenen Agentenprozess zu finden.
qint64 pidOfTcpClient(quint16 clientPort, quint16 serverPort);

/// Gehört der lokale TCP-Client am Port `clientPort` (verbunden mit `serverPort`) zum
/// Prozessbaum unter `rootPid` (die Wurzel eingeschlossen)? Dieselbe Frage wie
/// `pidOfTcpClient` + `ancestorPids`, aber als PRÜFUNG gegen einen bekannten Besitzer:
/// Unter macOS und Linux werden nur die Sockets der Nachfahren angesehen statt die aller
/// Prozesse. Gedacht für Anfragen, die oft kommen (Abfragen eines MCP-Tasks alle paar
/// Sekunden), und die im GUI-Thread laufen.
bool tcpClientBelongsTo(qint64 rootPid, quint16 clientPort, quint16 serverPort);

/// Vorfahrenkette von `pid` (inkl. `pid` selbst), aufsteigend bis zur Wurzel.
/// Damit lässt sich ein verbundener Client-Prozess seiner QTmux-Session zuordnen
/// (Client → … → Shell-PID der Session). Nötig, weil aktuelle macOS-Versionen das
/// Lesen fremder Umgebungen (KERN_PROCARGS2) sperren.
///
/// Unter Windows zählt ein Elternprozess nur mit passender Startzeit (`detail::ancestorsByStart`):
/// Dort nennt ein Prozess seine Eltern auch dann noch, wenn es sie nicht mehr gibt, und Windows
/// vergibt deren Nummer neu. macOS und Linux hängen Kinder eines beendeten Prozesses selbst um.
QList<qint64> ancestorPids(qint64 pid);

/// Alle Nachfahren-PIDs von `root` (Kinder, Enkel … — ohne `root` selbst).
/// Muss aufgerufen werden, solange der Baum noch intakt ist (vor dem Beenden des
/// Wurzelprozesses, da Nachfahren danach zu init/launchd reparenten).
QList<qint64> descendantPids(qint64 root);

/// Bausteine des Linux-Wegs, die sich ohne /proc prüfen lassen (Tests auf jedem Unix).
namespace detail {

/// Inode der Verbindung `clientPort` → `serverPort` in einer Kernel-Tabelle im Format von
/// /proc/net/tcp bzw. /proc/net/tcp6 (Kopfzeile, dann je Verbindung eine Zeile); -1 = keine.
qint64 tcpTableInode(const QByteArray &table, quint16 clientPort, quint16 serverPort);

/// Enthält das Verzeichnis `dir` einen Symlink, dessen Ziel WÖRTLICH `target` ist (etwa
/// „socket:[4711]“ in /proc/<pid>/fd)? Unter Windows immer false.
bool dirHasLinkTo(const QByteArray &dir, const QByteArray &target);

/// Ein Prozess, wie ihn das System jetzt nennt. `started` ist seine Startzeit in einer Einheit,
/// die nur untereinander verglichen wird; 0 = nicht lesbar.
struct ProcessNode {
    qint64 parent = -1;
    quint64 started = 0;
};

/// Vorfahrenkette von `pid` (inkl. `pid`), bei der jeder Schritt belegt ist: Ein Elternprozess
/// startet nie nach seinem Kind. Passt das nicht, oder ist eine der beiden Startzeiten unbekannt,
/// endet die Kette davor. Lieber nicht zugeordnet als der falschen Sitzung.
/// `look` liefert `std::nullopt` für einen Prozess, den es nicht (mehr) gibt. Rein, für Tests auf
/// jeder Plattform.
QList<qint64> ancestorsByStart(qint64 pid, const std::function<std::optional<ProcessNode>(qint64)> &look);

} // namespace detail

} // namespace qtmux::procinfo
