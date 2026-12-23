#pragma once

#include <QString>

/// Legt vor dem ersten Schreiben eine Kopie einer Datei daneben: `<datei>.bak-<Zeit>`. Eine vorhandene
/// Sicherung wird nie überschrieben. Gemeinsam für Aufbau und Auftragsbuch.
namespace qtmux::filebackup {

/// Pfad der neuen Sicherung; leer = gescheitert, `*wanted` nennt dann das Ziel. Gibt es `path` nicht,
/// ist nichts zu sichern: leer, und `*wanted` bleibt leer.
QString makeCopy(const QString &path, QString *wanted);

}  // namespace qtmux::filebackup
