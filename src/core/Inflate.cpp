// GEÄNDERTE FASSUNG, nicht das Original: Der Entpacker folgt im Aufbau `puff.c` von Mark Adler (zlib, contrib/puff, 2.3).
// Geändert: C++ und Qt, eigener Bitleser, feste Obergrenze der Ausgabe vor jedem Schreiben, zlib-Hülle mit Prüfsumme und
// ohne Bytes dahinter, Obergrenze für die Zahl der Tabellen, feste Tabellen nur einmal gebaut, kein setjmp. Fehler darin sind unsere. Der Vermerk des Originals, wörtlich aus dessen puff.h:
//
// ALTERED VERSION, not the original software. Notice of the original:
/* puff.h
  Copyright (C) 2002-2013 Mark Adler, all rights reserved
  version 2.3, 21 Jan 2013

  This software is provided 'as-is', without any express or implied
  warranty.  In no event will the author be held liable for any damages
  arising from the use of this software.

  Permission is granted to anyone to use this software for any purpose,
  including commercial applications, and to alter it and redistribute it
  freely, subject to the following restrictions:

  1. The origin of this software must not be misrepresented; you must not
     claim that you wrote the original software. If you use this software
     in a product, an acknowledgment in the product documentation would be
     appreciated but is not required.
  2. Altered source versions must be plainly marked as such, and must not be
     misrepresented as being the original software.
  3. This notice may not be removed or altered from any source distribution.

  Mark Adler    madler@alumni.caltech.edu
 */

#include "Inflate.h"

#include <algorithm>
#include <array>

namespace qtmux {

namespace {

constexpr int kMaxBits = 15;
constexpr qsizetype kFreeTables = 1024, kBytesPerTable = 256;

struct Reader {
    const uchar *at;
    const uchar *end;
    quint32 buffer = 0;
    int have = 0;
    bool failed = false;

    int bits(int n)
    {
        while (have < n) {
            if (at == end) { failed = true; return 0; }
            buffer |= quint32(*at++) << have;
            have += 8;
        }
        const int v = int(buffer & ((1u << n) - 1));
        buffer >>= n;
        have -= n;
        return v;
    }
};

/// Kanonischer Huffman-Code: wie viele Codes je Länge, und die Zeichen dazu in der Reihenfolge.
struct Huffman {
    std::array<quint16, kMaxBits + 1> count{};
    std::array<quint16, 288> symbol{};

    /// Falsch bei mehr Codes, als in die Längen passen, und bei einer Lücke (außer ein einzelner Code, den es für Abstände gibt).
    bool build(const quint8 *lengths, int n)
    {
        count.fill(0);
        for (int i = 0; i < n; ++i) ++count[lengths[i]];
        if (count[0] == n) return true;   // keine Codes; wer dann einen liest, scheitert
        int left = 1;
        for (int len = 1; len <= kMaxBits; ++len) {
            left = left * 2 - count[len];
            if (left < 0) return false;
        }
        std::array<quint16, kMaxBits + 1> offset{};
        for (int len = 1; len < kMaxBits; ++len) offset[len + 1] = quint16(offset[len] + count[len]);
        for (int i = 0; i < n; ++i)
            if (lengths[i]) symbol[offset[lengths[i]]++] = quint16(i);
        return left == 0 || n - count[0] == 1;
    }
    int decode(Reader &r) const
    {
        int code = 0, first = 0, index = 0;
        for (int len = 1; len <= kMaxBits; ++len) {
            code |= r.bits(1);
            if (r.failed) return -1;
            const int n = count[len];
            if (code - n < first) return symbol[index + (code - first)];
            index += n;
            first = (first + n) << 1;
            code <<= 1;
        }
        return -1;
    }
};

struct Output {
    QByteArray data;
    qsizetype limit;
    bool room(qsizetype n) const { return n <= limit - data.size(); }
};

bool codes(Reader &r, Output &out, const Huffman &lengths, const Huffman &distances)
{
    static constexpr quint16 kLength[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static constexpr quint8 kLengthExtra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static constexpr quint16 kDistance[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    static constexpr quint8 kDistanceExtra[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
    for (;;) {
        const int s = lengths.decode(r);
        if (s < 0) return false;
        if (s < 256) {
            if (!out.room(1)) return false;
            out.data.append(char(s));
            continue;
        }
        if (s == 256) return true;
        if (s - 257 >= 29) return false;
        const int length = kLength[s - 257] + r.bits(kLengthExtra[s - 257]);
        const int d = distances.decode(r);
        if (d < 0 || d >= 30) return false;
        const qsizetype distance = kDistance[d] + r.bits(kDistanceExtra[d]);
        if (r.failed || distance > out.data.size() || !out.room(length)) return false;
        const qsizetype at = out.data.size();
        out.data.resize(at + length);
        char *to = out.data.data() + at;
        for (int i = 0; i < length; ++i) to[i] = to[i - distance];   // darf sich überlappen
    }
}

bool dynamicTables(Reader &r, Huffman &lengths, Huffman &distances)
{
    static constexpr quint8 kOrder[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    const int nLengths = r.bits(5) + 257, nDistances = r.bits(5) + 1, nCodes = r.bits(4) + 4;
    if (r.failed || nLengths > 286 || nDistances > 30) return false;
    std::array<quint8, 286 + 30> of{};
    for (int i = 0; i < nCodes; ++i) of[kOrder[i]] = quint8(r.bits(3));
    if (r.failed || !lengths.build(of.data(), 19)) return false;
    of.fill(0);
    for (int i = 0; i < nLengths + nDistances;) {
        const int s = lengths.decode(r);
        if (s < 0) return false;
        if (s < 16) { of[i++] = quint8(s); continue; }
        if (s == 16 && i == 0) return false;
        const quint8 value = s == 16 ? of[i - 1] : 0;
        const int times = s == 16 ? 3 + r.bits(2) : s == 17 ? 3 + r.bits(3) : 11 + r.bits(7);
        if (r.failed || i + times > nLengths + nDistances) return false;
        for (int k = 0; k < times; ++k) of[i++] = value;
    }
    if (of[256] == 0) return false;   // ohne Endezeichen kein Ende; sonst scheiterte es erst am Ende der Eingabe
    const auto all = of;
    return lengths.build(all.data(), nLengths) && distances.build(all.data() + nLengths, nDistances);
}

/// Die festen Tabellen des Formats, einmal gebaut.
struct Fixed {
    Huffman lengths, distances;
    Fixed()
    {
        std::array<quint8, 288> of{};
        for (int i = 0; i < 288; ++i) of[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
        lengths.build(of.data(), 288);
        of.fill(5);
        distances.build(of.data(), 30);   // bewusst unvollständig, so schreibt es das Format vor
    }
};
const Fixed &fixedTables()
{
    static const Fixed f;
    return f;
}

quint32 adler32(const QByteArray &d)
{
    quint32 a = 1, b = 0;
    for (const char c : d) {
        a = (a + uchar(c)) % 65521;
        b = (b + a) % 65521;
    }
    return b << 16 | a;
}

}  // namespace

Inflated inflateZlib(const QByteArray &packed, qsizetype limit)
{
    const auto *p = reinterpret_cast<const uchar *>(packed.constData());
    if (packed.size() < 6 || limit < 0 || (p[0] & 0x0F) != 8 || (p[0] >> 4) > 7 || (p[0] * 256 + p[1]) % 31 != 0 || (p[1] & 0x20)) return {};
    Reader r{p + 2, p + packed.size()};
    Output out{{}, limit};
    // Gleich im Ganzen, statt beim Wachsen bis zum Doppelten: Mehr als 1032 Bytes je Byte Eingabe gibt das Format nicht her.
    out.data.reserve(std::min(limit, packed.size() * 1032));
    qsizetype tables = 0;
    for (bool last = false; !last;) {
        last = r.bits(1);
        const int type = r.bits(2);
        if (r.failed) return {};
        if (type == 0) {
            r.buffer = 0;
            r.have = 0;
            if (r.end - r.at < 4) return {};
            const int n = r.at[0] | r.at[1] << 8, check = r.at[2] | r.at[3] << 8;
            r.at += 4;
            if (n != (~check & 0xFFFF) || r.end - r.at < n || !out.room(n)) return {};
            out.data.append(reinterpret_cast<const char *>(r.at), n);
            r.at += n;
        } else if (type == 1 || type == 2) {
            // Tabellen zu bauen kostet weit mehr als die paar Bytes Eingabe, die es verlangen: Wer es oft tut, muss auch etwas liefern.
            // Packer beginnen einen Block mit eigenen Tabellen erst nach Tausenden Bytes, oder wenn das Programm nach jeder Zeile spült.
            if (type == 2 && ++tables > kFreeTables + out.data.size() / kBytesPerTable) return {};
            Huffman lengths, distances;
            if (type == 2 && !dynamicTables(r, lengths, distances)) return {};
            if (!(type == 1 ? codes(r, out, fixedTables().lengths, fixedTables().distances) : codes(r, out, lengths, distances))) return {};
        } else {
            return {};
        }
    }
    // Der Leser holt nie mehr als das angefangene Byte: Dahinter steht die Prüfsumme, und danach nichts mehr.
    if (r.end - r.at != 4) return {};
    const quint32 sum = quint32(r.at[0]) << 24 | quint32(r.at[1]) << 16 | quint32(r.at[2]) << 8 | r.at[3];
    if (sum != adler32(out.data)) return {};
    if (out.data.capacity() / 2 > out.data.size()) out.data.squeeze();
    return {true, out.data};
}

}  // namespace qtmux
