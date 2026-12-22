#include "KittyGraphics.h"

#include "ImageProbe.h"
#include "Inflate.h"

#include <algorithm>
#include <atomic>
#include <limits>
#include <utility>

namespace qtmux::kitty {

namespace {

/// Nur Ziffern, ohne Überlauf; höchstens `max`.
std::optional<quint32> number(QByteArrayView v, quint32 max = std::numeric_limits<quint32>::max())
{
    if (v.isEmpty() || v.size() > 10) return {};
    quint64 n = 0;
    for (const char c : v) {
        if (c < '0' || c > '9') return {};
        n = n * 10 + quint64(c - '0');
    }
    if (n > max) return {};
    return quint32(n);
}

std::optional<qint32> signedNumber(QByteArrayView v)
{
    const bool minus = v.startsWith('-');
    const auto n = number(minus ? v.sliced(1) : v, 0x7FFFFFFF);
    if (!n) return {};
    return minus ? -qint32(*n) : qint32(*n);
}

int sextet(char c)
{
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    return c == '+' ? 62 : c == '/' ? 63 : -1;
}

}  // namespace

Parsed parseControl(QByteArrayView control)
{
    Parsed p;
    Command &c = p.command;
    const auto fail = [&p](Error e) { if (p.error == Error::None) p.error = e; };
    bool onlyChunkKeys = true, any = false;
    while (!control.isEmpty()) {
        const qsizetype comma = control.indexOf(',');
        const QByteArrayView pair = comma < 0 ? control : control.first(comma);
        control = comma < 0 ? QByteArrayView() : control.sliced(comma + 1);
        if (pair.isEmpty()) continue;
        if (pair.size() < 3 || pair[1] != '=') { fail(Error::Invalid); continue; }
        any = true;
        const char key = pair[0];
        const QByteArrayView v = pair.sliced(2);
        if (key != 'm' && key != 'q') onlyChunkKeys = false;
        const auto to = [&](quint32 &field, quint32 max = std::numeric_limits<quint32>::max()) {
            if (const auto n = number(v, max)) field = *n;
            else fail(Error::Invalid);
        };
        const auto flag = [&](bool &field) {
            if (v == "0" || v == "1") field = v == "1";
            else fail(Error::Invalid);
        };
        switch (key) {
        case 'a':
            if (v == "t") c.action = Action::Transmit;
            else if (v == "T") c.action = Action::TransmitAndShow;
            else if (v == "p") c.action = Action::Show;
            else if (v == "d") c.action = Action::Delete;
            else if (v == "q") c.action = Action::Query;
            else fail(v == "f" || v == "a" || v == "c" ? Error::NotSupported : Error::Invalid);   // Animation
            break;
        case 'f':
            if (v == "24" || v == "32" || v == "100") c.format = int(*number(v));
            else fail(Error::NotSupported);
            break;
        case 't': if (v != "d") fail(v == "f" || v == "t" || v == "s" ? Error::NotSupported : Error::Invalid); break;
        case 'o': if (v == "z") c.packed = true; else fail(Error::NotSupported); break;
        case 'm': flag(c.more); break;
        case 'q': if (const auto n = number(v, 2)) c.quiet = int(*n); else fail(Error::Invalid); break;
        case 's': to(c.width); break;
        case 'v': to(c.height); break;
        case 'i': to(c.id); break;
        case 'I': to(c.number); break;
        case 'p': to(c.placement); break;
        case 'c': to(c.cols, 10000); break;
        case 'r': to(c.rows, 10000); break;
        case 'x': to(c.cropX, 1 << 20); break;
        case 'y': to(c.cropY, 1 << 20); break;
        case 'w': to(c.cropWidth, 1 << 20); break;
        case 'h': to(c.cropHeight, 1 << 20); break;
        case 'C': flag(c.keepCursor); break;
        case 'U': flag(c.placeholders); break;
        case 'z': if (const auto n = signedNumber(v)) c.z = *n; else fail(Error::Invalid); break;
        case 'd':
            if (v.size() == 1 && ((v[0] >= 'a' && v[0] <= 'z') || (v[0] >= 'A' && v[0] <= 'Z'))) c.deleteWhat = v[0];
            else fail(Error::Invalid);
            break;
        default: break;   // Unbekanntes übergehen: Neuere Fassungen des Protokolls ergänzen Schlüssel.
        }
    }
    if (c.id && c.number) fail(Error::Invalid);   // so verlangt es das Protokoll
    c.continuation = any && onlyChunkKeys;
    return p;
}

struct Held::State {
    explicit State(Budget b) : budget(b) {}
    ~State() { total(budget) -= bytes; }
    static std::atomic<qint64> &total(Budget b)
    {
        static std::atomic<qint64> collected = 0, unpacked = 0;
        return b == Budget::Collected ? collected : unpacked;
    }
    const Budget budget;
    qint64 bytes = 0;
};

Held::Held(Budget b) : m_state(std::make_shared<State>(b)) {}
qint64 Held::bytes() const { return m_state ? m_state->bytes : 0; }
qint64 Held::inApp(Budget b) { return State::total(b); }

bool Held::set(qint64 bytes)
{
    if (!m_state) return false;
    std::atomic<qint64> &total = State::total(m_state->budget);
    const qint64 more = bytes - m_state->bytes, limit = m_state->budget == Budget::Collected ? kMaxHeldInApp : kMaxUnpackedInApp;
    // Erst buchen, dann nachsehen: Bucht ein anderer Thread dazwischen, sehen beide die Summe.
    if (total.fetch_add(more) + more > limit && more > 0) {
        total -= more;
        return false;
    }
    m_state->bytes = bytes;
    return true;
}

void Receiver::dropData()
{
    m_data = {};
    m_held = Held(Budget::Collected);
}

/// Platz für `bytes` mehr. Wächst in eigenen Schritten: Der Vorrat von `QByteArray` ginge bis aufs Doppelte.
bool Receiver::room(qsizetype bytes)
{
    const qint64 need = m_data.size() + bytes, held = m_held.bytes();
    if (need <= held) return true;
    const qint64 next = std::min(kMaxTransferHeld, std::max(need, 2 * held));
    if (need > next || !m_held.set(next)) return false;
    m_data.reserve(next);
    return true;
}

void Receiver::reset()
{
    dropData();
    m_part = Part::None;
    m_control.clear();
    m_open = false;
    m_command = {};
    m_error = Error::None;
    m_bits = 0;
    m_sextets = 0;
    m_padded = false;
    m_pauseMs = m_totalMs = 0;
}

void Receiver::advance(qint64 nowMs)
{
    const qint64 step = std::max<qint64>(0, nowMs - std::exchange(m_now, nowMs));
    m_pauseMs += step;
    m_totalMs += step;
}

void Receiver::expire(qint64 nowMs)
{
    advance(nowMs);
    if (m_open && (m_pauseMs > kMaxPauseMs || m_totalMs > kMaxTransferMs)) reset();
}

std::optional<Transfer> Receiver::feed(QByteArrayView piece, bool initial, bool final, qint64 nowMs)
{
    expire(nowMs);
    if (initial) {
        // Die vorige Folge hatte kein Ende. War es eine von uns, fehlt der Übertragung etwas.
        if (m_part == Part::Payload || (m_part == Part::Control && m_control.startsWith('G'))) reset();
        m_part = Part::Control;
        m_control.clear();
    }
    if (m_part == Part::None) return {};   // Fortsetzung einer Folge, deren Anfang verfallen ist
    if (m_part == Part::Control) {
        const qsizetype semicolon = piece.indexOf(';');
        const QByteArrayView part = semicolon < 0 ? piece : piece.first(semicolon);
        if (m_control.isEmpty() && !part.isEmpty() && part[0] != 'G') m_part = Part::Ignored;
        else if (part.size() > kMaxControlBytes - m_control.size()) m_part = Part::Ignored;
        else m_control.append(part);
        if (m_part == Part::Control && (semicolon >= 0 || final)) {
            // Der Kopf ist da: neue Übertragung oder das nächste Stück der offenen.
            m_part = Part::Payload;
            if (!m_control.startsWith('G')) {
                m_part = Part::Ignored;
            } else {
                const Parsed p = parseControl(QByteArrayView(m_control).sliced(1));
                if (m_open && p.command.continuation) {
                    m_command.more = p.command.more;
                    m_command.quiet = std::max(m_command.quiet, p.command.quiet);
                    if (m_error == Error::None) m_error = p.error;
                } else if (p.command.continuation) {
                    m_part = Part::Ignored;   // ein Stück ohne Anfang: der Rest von etwas Verfallenem
                } else {
                    // Eine neue verdrängt eine unfertige: Kitty schreibt sie nacheinander.
                    m_open = true;
                    m_command = p.command;
                    m_error = p.error;
                    dropData();
                    m_bits = 0;
                    m_sextets = 0;
                    m_padded = false;
                    m_pauseMs = m_totalMs = 0;
                }
            }
            piece = semicolon < 0 ? QByteArrayView() : piece.sliced(semicolon + 1);
        }
    }
    if (m_part == Part::Payload) take(piece);
    if (!final) return {};
    const bool done = m_part == Part::Payload;
    m_part = Part::None;
    m_control.clear();
    return done ? finishSequence() : std::nullopt;
}

void Receiver::take(QByteArrayView payload)
{
    if (!payload.isEmpty()) m_pauseMs = 0;
    if (m_error != Error::None) return;
    // Vor dem ersten Byte: Passt das ganze Stück?
    if (payload.size() / 4 * 3 > kMaxTransferBytes - m_data.size() + 3 || !room(payload.size() / 4 * 3 + 6)) {
        m_error = Error::TooBig;
        dropData();
        return;
    }
    for (const char c : payload) {
        if (c == '=') {
            // Füllzeichen beenden eine Gruppe; ein Rest unter einem Byte wäre keiner.
            if (m_sextets == 1) { m_error = Error::Invalid; break; }
            if (m_sextets >= 2) m_data.append(char(m_bits >> (m_sextets == 2 ? 4 : 10)));
            if (m_sextets == 3) m_data.append(char(m_bits >> 2));
            if (m_sextets == 0 && !m_padded) { m_error = Error::Invalid; break; }
            m_padded = m_sextets != 0;
            m_bits = 0;
            m_sextets = 0;
            continue;
        }
        const int s = sextet(c);
        if (s < 0) { m_error = Error::Invalid; break; }
        m_padded = false;
        m_bits = m_bits << 6 | quint32(s);
        if (++m_sextets < 4) continue;
        const char three[3] = {char(m_bits >> 16), char(m_bits >> 8), char(m_bits)};
        m_data.append(three, 3);
        m_bits = 0;
        m_sextets = 0;
    }
    if (m_data.size() > kMaxTransferBytes) m_error = Error::TooBig;
    if (m_error != Error::None) dropData();
}

std::optional<Transfer> Receiver::finishSequence()
{
    if (m_command.more) return {};   // auch bei einem Fehler weiter schlucken, bis das letzte Stück da war
    // Ohne Füllzeichen am Ende ist ein Rest von zwei oder drei Zeichen ebenso vollständig.
    if (m_error == Error::None && m_sextets == 1) m_error = Error::Invalid;
    if (m_error == Error::None && m_sextets >= 2) {   // `take` hat dafür Platz gelassen
        m_data.append(char(m_bits >> (m_sextets == 2 ? 4 : 10)));
        if (m_sextets == 3) m_data.append(char(m_bits >> 2));
        if (m_data.size() > kMaxTransferBytes) m_error = Error::TooBig;
    }
    if (m_error != Error::None) dropData();
    Transfer t{m_command, m_held, std::move(m_data), m_error};   // der Platz geht mit
    m_open = false;
    dropData();
    m_bits = 0;
    m_sextets = 0;
    m_padded = false;
    m_error = Error::None;
    return t;
}

Image prepare(const Transfer &t)
{
    Image out;
    const auto fail = [&out](Error e) { out = {}; out.error = e; return out; };
    if (t.error != Error::None) return fail(t.error);
    if (t.data.isEmpty()) return fail(Error::Incomplete);
    const auto fits = [](qint64 w, qint64 h) { return w > 0 && h > 0 && w <= kMaxSide && h <= kMaxSide && w * h <= kMaxPixels; };
    if (t.command.format == 100) {
        QByteArray png = t.data;
        if (t.command.packed) {
            Held own(Budget::Unpacked);
            if (!own.set(kMaxTransferBytes)) return fail(Error::TooBig);
            Inflated i = inflateZlib(t.data, kMaxTransferBytes);
            if (!i.ok) return fail(Error::Invalid);
            png = std::move(i.data);
            own.set(png.capacity());
            out.held = own;
        } else {
            out.held = t.held;
        }
        const imageprobe::Info info = imageprobe::probe(png);
        if (info.format != imageprobe::Format::Png || !info.ok()) return fail(Error::Invalid);
        if (!fits(info.size.width(), info.size.height()) || !imageprobe::affordable(info)) return fail(Error::TooBig);
        out.png = true;
        out.size = info.size;
        out.data = std::move(png);
        return out;
    }
    // Erst die Maße, dann die Rechnung: Danach passt Breite × Höhe × 4 sicher.
    if (!t.command.width || !t.command.height) return fail(Error::Invalid);
    if (!fits(t.command.width, t.command.height)) return fail(Error::TooBig);
    out.bytesPerPixel = t.command.format / 8;
    out.size = QSize(int(t.command.width), int(t.command.height));
    const qsizetype expected = qsizetype(t.command.width) * qsizetype(t.command.height) * out.bytesPerPixel;
    if (t.command.packed) {
        Held own(Budget::Unpacked);
        if (!own.set(expected)) return fail(Error::TooBig);
        Inflated i = inflateZlib(t.data, expected);
        if (!i.ok) return fail(Error::Invalid);
        out.data = std::move(i.data);
        out.held = own;
    } else {
        out.held = t.held;
        out.data = t.data;
    }
    if (out.data.size() < expected) return fail(Error::Incomplete);
    if (out.data.size() > expected) return fail(Error::Invalid);
    return out;
}

QByteArray reply(const Command &c, Error e)
{
    if ((!c.id && !c.number) || c.quiet >= 2 || (c.quiet == 1 && e == Error::None)) return {};
    const char *word = "OK";
    switch (e) {
    case Error::None: break;
    case Error::Invalid: word = "EINVAL:invalid"; break;
    case Error::NotSupported: word = "ENOTSUP:not supported"; break;
    case Error::TooBig: word = "EFBIG:too large"; break;
    case Error::Incomplete: word = "ENODATA:incomplete"; break;
    }
    QByteArray r("\x1b_G");
    if (c.id) r += "i=" + QByteArray::number(c.id);
    if (c.number) r += (c.id ? ",I=" : "I=") + QByteArray::number(c.number);
    if (c.placement) r += ",p=" + QByteArray::number(c.placement);
    return r + ';' + word + "\x1b\\";
}

}  // namespace qtmux::kitty
