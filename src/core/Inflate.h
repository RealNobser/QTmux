#pragma once

#include <QByteArray>

namespace qtmux {

/// zlib-Daten entpacken (RFC 1950/1951), höchstens `limit` Bytes (QTMUX-171). Leer mit `ok == false`, wenn die Daten
/// kaputt sind, die Prüfsumme nicht stimmt oder mehr herauskäme.
///
/// Geänderte Fassung von Mark Adlers `puff.c` (zlib-Lizenz, Vermerk in Inflate.cpp).
///
/// 🔑 Nicht aus Qt, weil `qUncompress` keine Obergrenze kennt: Die Länge, die man ihm nennt, ist nur ein Vorschlag, es
/// vergrößert den Puffer von selbst. Aus wenigen Kilobytes würden so Gigabytes. Hier ist vor jedem Byte geprüft, ob Platz ist.
struct Inflated { bool ok = false; QByteArray data; };
Inflated inflateZlib(const QByteArray &packed, qsizetype limit);

}  // namespace qtmux
