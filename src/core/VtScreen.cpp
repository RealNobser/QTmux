#include "VtScreen.h"
#include "ColorScheme.h"
#include "LinkDetector.h"
#include "TerminalGrid.h"

#include <vterm.h>
#include <QChar>
#include <algorithm>
#include <limits>
#include <utility>
#include <QSysInfo>
#include <QUrl>

namespace qtmux {

namespace {

// VTermColor -> Cell-Farbe. Wandelt indexierte Farben in RGB und erkennt Defaults.
void applyColor(VTermScreen *screen, const VTermColor &in, quint32 &out, bool &isDefault) {
    if (VTERM_COLOR_IS_DEFAULT_FG(&in) || VTERM_COLOR_IS_DEFAULT_BG(&in)) {
        isDefault = true;
        return;
    }
    VTermColor c = in;
    if (!VTERM_COLOR_IS_RGB(&c)) {
        if (!screen) {           // z. B. Scrollback ohne Screen-Kontext
            isDefault = true;
            return;
        }
        vterm_screen_convert_color_to_rgb(screen, &c);
    }
    isDefault = false;
    out = (quint32(c.rgb.red) << 16) | (quint32(c.rgb.green) << 8) | quint32(c.rgb.blue);
}

Cell toCell(VTermScreen *screen, const VTermScreenCell &vc) {
    Cell cell;
    if (vc.chars[0] != 0 && vc.chars[0] != 0xffffffff) {
        // Mit Länge: Ist die Zelle voll belegt, folgt keine Null.
        qsizetype n = 0;
        while (n < VTERM_MAX_CHARS_PER_CELL && vc.chars[n] != 0) ++n;
        cell.text = QString::fromUcs4(reinterpret_cast<const char32_t *>(vc.chars), n);
    }
    cell.width = static_cast<quint8>(vc.width > 0 ? vc.width : 1);
    cell.bold = vc.attrs.bold;
    cell.faint = vc.attrs.faint;
    cell.italic = vc.attrs.italic;
    cell.underline = vc.attrs.underline != 0;
    cell.reverse = vc.attrs.reverse;
    // Die Spacer-Zelle hinter einem breiten Zeichen behält in libvterm ihren ALTEN Stift,
    // ihre Kennung gehörte also zu einem früheren Inhalt.
    if (vc.uri > 0 && vc.chars[0] != 0xffffffff) {
        if (vc.uri == std::numeric_limits<int>::max()) cell.restored = true;   // VtScreen::kRestoredMark
        else cell.link = static_cast<quint32>(vc.uri);
    }
    applyColor(screen, vc.fg, cell.fg, cell.fgDefault);
    applyColor(screen, vc.bg, cell.bg, cell.bgDefault);
    if (cell.reverse) {
        std::swap(cell.fg, cell.bg);
        std::swap(cell.fgDefault, cell.bgDefault);
    }
    return cell;
}

// OSC 7 (`file://<host>/<pfad>`) in Host und Pfad zerlegen; beide werden dabei
// prozent-dekodiert (Leerzeichen, Umlaute, …). Rückgabe false = nichts Verwertbares;
// dann bleibt der zuletzt bekannte Stand stehen, statt ihn mit Müll zu überschreiben.
bool parseOsc7(const QByteArray &raw, QString &path, QString &host) {
    const QByteArray s = raw.trimmed();
    if (s.isEmpty()) return false;

    QByteArray hostEnc, pathEnc;
    if (s.startsWith("file://")) {
        const QByteArray rest = s.mid(7);
        const int slash = rest.indexOf('/');
        if (slash < 0) return false;      // "file://host" ohne Pfad — kein Verzeichnis
        hostEnc = rest.left(slash);
        pathEnc = rest.mid(slash);        // führender '/' gehört zum Pfad
    } else if (s.startsWith("/")) {
        pathEnc = s;                      // schemalos — kommt in freier Wildbahn vor
    } else {
        return false;                     // fremdes Schema (http://…) ist nicht unsere Sache
    }

    host = QUrl::fromPercentEncoding(hostEnc);
    path = QUrl::fromPercentEncoding(pathEnc);
    if (path.isEmpty()) return false;
    // Windows: `file:///C:/Users/…` ergibt „/C:/Users/…" — der führende Trenner gehört
    // zur URL, nicht zum Pfad. (Die Shell kodiert den Doppelpunkt oft als %3A, er ist
    // hier also schon zurückgewandelt.)
    if (path.size() >= 3 && path.at(0) == QLatin1Char('/') && path.at(2) == QLatin1Char(':')
        && path.at(1).isLetter())
        path.remove(0, 1);
    return true;
}

// Zählt der gemeldete Host als „diese Maschine"? Leer und `localhost` immer, sonst der
// eigene Rechnername. FQDN und Kurzform gelten als gleich — welche Form die Shell meldet,
// hängt an ihrer Konfiguration (bash nimmt $HOSTNAME, das mal so, mal so gefüllt ist).
bool hostIsLocal(const QString &host) {
    if (host.isEmpty()) return true;
    const QString h = host.toLower();
    if (h == QLatin1String("localhost") || h == QLatin1String("127.0.0.1")) return true;
    const QString own = QSysInfo::machineHostName().toLower();
    if (own.isEmpty()) return false;      // Rechnername unbekannt → lieber „fremd" annehmen
    if (h == own) return true;
    return h.section(QLatin1Char('.'), 0, 0) == own.section(QLatin1Char('.'), 0, 0);
}

// --- C-Callbacks (libvterm ruft mit user = VtScreen*) -----------------------
int cbDamage(VTermRect r, void *user) {
    static_cast<VtScreen *>(user)->cbDamage(r.start_row, r.start_col, r.end_row, r.end_col);
    return 1;
}
int cbMoveCursor(VTermPos pos, VTermPos, int visible, void *user) {
    static_cast<VtScreen *>(user)->cbMoveCursor(pos.row, pos.col, visible != 0);
    return 1;
}
int cbSetTermProp(VTermProp prop, VTermValue *val, void *user) {
    auto *self = static_cast<VtScreen *>(user);
    if (prop == VTERM_PROP_TITLE) {
        self->cbTitlePart(val->string.str, static_cast<int>(val->string.len), val->string.initial, val->string.final);
    } else if (prop == VTERM_PROP_CURSORVISIBLE) {
        self->cbMoveCursor(self->cursor().y(), self->cursor().x(), val->boolean != 0);
    } else if (prop == VTERM_PROP_MOUSE) {
        // Maus-Tracking-Modus der App (0=aus, 1=Klick, 2=Drag, 3=Move). Die App
        // setzt ihn per DECSET 1000/1002/1003. Ist er aktiv, leitet TerminalItem
        // Maus-/Scrollrad-Events an die App weiter, statt lokal zu scrollen.
        self->cbSetMouse(val->number);
    } else if (prop == VTERM_PROP_ALTSCROLL) {
        // Alternate Scroll (DECSET 1007, libvterm-Patch 3): die App will das Rad als
        // Cursor-Tasten, ohne Maus-Tracking. TerminalItem entscheidet daraus.
        self->cbSetAltScroll(val->boolean != 0);
    } else if (prop == VTERM_PROP_ALTSCREEN) {
        // Alternate Screen (DECSET 1049): Vollbild-TUI aktiv. Das Maus-Reporting wird
        // nur hier weitergeleitet — s. VtScreen::altScreen().
        self->cbSetAltScreen(val->boolean != 0);
    }
    return 1;
}
int cbBell(void *user) {
    static_cast<VtScreen *>(user)->cbBell();
    return 1;
}
int cbResize(int rows, int cols, void *user) {
    return static_cast<VtScreen *>(user)->cbResize(rows, cols) ? 1 : 0;
}
// sb_pushline4 (statt sb_pushline) — liefert zusätzlich `continuation`: ist die
// abgeschobene Zeile ein weicher Umbruch (Autowrap-Fortsetzung) der vorigen?
// Wird nur genutzt, wenn vterm_screen_callbacks_has_pushline4() aktiviert ist.
int cbSbPushline4(int cols, const VTermScreenCell *cells, bool continuation, void *user) {
    auto *self = static_cast<VtScreen *>(user);
    std::vector<Cell> line;
    line.reserve(cols);
    // Scrollback-Zellen haben keinen Screen-Kontext für Farbkonvertierung mehr;
    // wir nutzen denselben Screen (Palette bleibt gültig).
    for (int c = 0; c < cols; ++c) line.push_back(toCell(nullptr, cells[c]));
    self->cbPushScrollback(std::move(line), continuation);
    return 1;
}
int cbSbPopline(int, VTermScreenCell *, void *) {
    return 0; // (noch) kein Zurückschieben in den Screen
}

void cbOutput(const char *s, size_t len, void *user) {
    static_cast<VtScreen *>(user)->cbOutput(QByteArray(s, static_cast<int>(len)));
}

// Unbekannte OSC-Sequenzen (9 = Notification, 777 = notify, 133 = Prompt-Marker).
int cbOscFallback(int command, VTermStringFragment frag, void *user) {
    static_cast<VtScreen *>(user)->cbOsc(command, frag.str, static_cast<int>(frag.len),
                                         frag.initial, frag.final);
    return 1;
}

// OSC 52 (Zwischenablage setzen). libvterm dekodiert das Base64 selbst in den Puffer,
// den wir bereitstellen, und ruft `set` ggf. mehrfach mit Teilstücken.
int cbSelectionSet(VTermSelectionMask mask, VTermStringFragment frag, void *user) {
    static_cast<VtScreen *>(user)->cbSelectionSet(unsigned(mask), frag.str,
                                                  static_cast<int>(frag.len),
                                                  frag.initial, frag.final);
    return 1;
}

// 🔑 `query` bleibt bewusst NICHT gesetzt: Mit OSC 52 kann man den Inhalt der
// Zwischenablage auch ABFRAGEN. Das würde jedem Programm im Terminal — auch einem auf
// einem fremden Rechner oder einem KI-Agenten — erlauben mitzulesen, was der Anwender
// zuletzt kopiert hat (Passwörter, Token). QTmux beantwortet solche Anfragen nicht;
// ohne Callback verwirft libvterm sie. Dieselbe Linie wie beim Vault (nie über MCP):
// Schreiben ja, Lesen nie.
const VTermSelectionCallbacks kSelectionCallbacks = {
    /* set   */ cbSelectionSet,
    /* query */ nullptr,
};

const VTermStateFallbacks kStateFallbacks = {
    /* control */ nullptr,
    /* csi     */ nullptr,
    /* osc     */ cbOscFallback,
    /* dcs     */ nullptr,
    /* apc     */ nullptr,
    /* pm      */ nullptr,
    /* sos     */ nullptr,
};

const VTermScreenCallbacks kScreenCallbacks = {
    /* damage      */ cbDamage,
    /* moverect    */ nullptr,
    /* movecursor  */ cbMoveCursor,
    /* settermprop */ cbSetTermProp,
    /* bell        */ cbBell,
    /* resize      */ cbResize,
    /* sb_pushline */ nullptr,   // durch sb_pushline4 ersetzt (s. has_pushline4)
    /* sb_popline  */ cbSbPopline,
    /* sb_clear    */ nullptr,
    /* sb_pushline4*/ cbSbPushline4,
};

} // namespace

VtScreen::VtScreen(int rows, int cols, QObject *parent)
    : QObject(parent), m_rows(boundedRows(rows)), m_cols(boundedCols(cols)) {
    m_vt = vterm_new(m_rows, m_cols);
    vterm_set_utf8(m_vt, 1);
    vterm_output_set_callback(m_vt, &qtmux::cbOutput, this);

    m_screen = vterm_obtain_screen(m_vt);
    m_state = vterm_obtain_state(m_vt);   // für Flow-Continuation-Abfragen
    vterm_screen_set_callbacks(m_screen, &kScreenCallbacks, this);
    // sb_pushline4 (mit continuation-Flag) statt des 3-arg sb_pushline aktivieren.
    vterm_screen_callbacks_has_pushline4(m_screen);
    vterm_screen_set_unrecognised_fallbacks(m_screen, &kStateFallbacks, this);
    // Alternate Screen (DECSET 1049) wirklich führen — sonst ignoriert libvterm die
    // Sequenz und meldet nie VTERM_PROP_ALTSCREEN. Zwei Gründe (QTMUX-104): (1) das
    // Maus-Reporting wird nur im Alt-Screen weitergeleitet; (2) nach einem TUI kehrt
    // der vorherige Shell-Inhalt zurück (korrektes Terminal-Verhalten).
    vterm_screen_enable_altscreen(m_screen, 1);
    // OSC 52: Ohne gesetzte Callbacks verwirft libvterm die Sequenz ersatzlos — genau
    // daran scheiterte bisher jedes Kopieren aus einem Programm, das seine eigene
    // Auswahl führt (Claude Code im Alt-Screen) oder auf einem entfernten Rechner läuft.
    vterm_state_set_selection_callbacks(m_state, &kSelectionCallbacks, this,
                                        m_selectionBuf, sizeof(m_selectionBuf));
    vterm_screen_reset(m_screen, 1);
}

VtScreen::~VtScreen() {
    if (m_vt) vterm_free(m_vt);
}

void VtScreen::inputWrite(const QByteArray &data) {
    vterm_input_write(m_vt, data.constData(), static_cast<size_t>(data.size()));
    vterm_screen_flush_damage(m_screen);
}

bool VtScreen::clearViewportKeepScrollback() {
    const int lines = m_cursor.y();          // Zeilen oberhalb des Cursors
    if (lines <= 0) return false;            // Prompt steht schon oben — nichts zu tun
    // CSI <n> S rollt den Bildschirm um n Zeilen nach oben; die oben hinausgeschobenen
    // Zeilen meldet libvterm über sb_pushline an cbPushScrollback. Danach den Cursor in
    // Zeile 1 setzen (CSI 1;<col> H, 1-basiert) — CSI S bewegt ihn nicht mit.
    const QByteArray seq = "\033[" + QByteArray::number(lines) + "S"
                         + "\033[1;" + QByteArray::number(m_cursor.x() + 1) + "H";
    inputWrite(seq);
    return true;
}

void VtScreen::setReflow(bool on) {
    if (on == m_reflow) return;
    m_reflow = on;
    vterm_screen_enable_reflow(m_screen, on);
}

void VtScreen::setSize(int rows, int cols) {
    // libvterm lehnt weniger als eine Zeile oder Spalte still ab und prüft nach oben nichts; die gemerkte Größe liefe ihr
    // sonst davon.
    rows = boundedRows(rows);
    cols = boundedCols(cols);
    if (rows == m_rows && cols == m_cols) return;
    m_rows = rows;
    m_cols = cols;
    vterm_set_size(m_vt, rows, cols);
}

QString VtScreen::screenText() const {
    QStringList lines;
    lines.reserve(m_rows);
    for (int row = 0; row < m_rows; ++row) {
        QString line;
        for (int col = 0; col < m_cols; ++col) {
            const QString t = cell(row, col).text;
            line += t.isEmpty() ? QStringLiteral(" ") : t;
        }
        while (line.endsWith(QChar(' '))) line.chop(1);  // rechte Leerzeichen entfernen
        lines << line;
    }
    while (!lines.isEmpty() && lines.last().isEmpty()) lines.removeLast();
    return lines.join(QChar('\n'));
}

QString VtScreen::scrollbackText() const {
    QStringList lines;
    lines.reserve(static_cast<int>(m_scrollback.size()));
    for (const SbLine &row : m_scrollback) {
        QString line;
        for (const Cell &c : row.cells)
            line += c.text.isEmpty() ? QStringLiteral(" ") : c.text;
        while (line.endsWith(QChar(' '))) line.chop(1);  // rechte Leerzeichen entfernen
        lines << line;
    }
    return lines.join(QChar('\n'));
}

QByteArray VtScreen::serializeAnsi() const {
    QByteArray out;
    // Vergleicht die attributrelevanten Felder zweier Zellen (Text zählt hier nicht).
    auto sameStyle = [](const Cell &a, const Cell &b) {
        return a.bold == b.bold && a.faint == b.faint && a.italic == b.italic
            && a.underline == b.underline && a.reverse == b.reverse
            && a.fgDefault == b.fgDefault && a.bgDefault == b.bgDefault
            && (a.fgDefault || a.fg == b.fg) && (a.bgDefault || a.bg == b.bg);
    };
    // Vollständige SGR-Sequenz für eine Zelle: erst 0 (Reset), dann die aktiven
    // Attribute. Truecolor per 38;2/48;2, Default per Weglassen (Reset deckt es ab).
    auto sgrFor = [](const Cell &c) {
        QByteArray s = "\x1b[0";
        if (c.bold)      s += ";1";
        if (c.faint)     s += ";2";
        if (c.italic)    s += ";3";
        if (c.underline) s += ";4";
        if (c.reverse)   s += ";7";
        if (!c.fgDefault)
            s += ";38;2;" + QByteArray::number(int((c.fg >> 16) & 0xff))
               + ";" + QByteArray::number(int((c.fg >> 8) & 0xff))
               + ";" + QByteArray::number(int(c.fg & 0xff));
        if (!c.bgDefault)
            s += ";48;2;" + QByteArray::number(int((c.bg >> 16) & 0xff))
               + ";" + QByteArray::number(int((c.bg >> 8) & 0xff))
               + ";" + QByteArray::number(int(c.bg & 0xff));
        s += "m";
        return s;
    };
    // Alle Zeilen als (Zellen, continuation) sammeln: Scrollback zuerst, dann der
    // sichtbare Bildschirm bis zur letzten nicht-leeren Zeile (spart die ~20 Leerzeilen
    // unter der Prompt). continuation = weicher Umbruch der Vorzeile, so wie ihn auch das
    // Kopieren liest (`joinsPreviousLine`): Was hier ohne CRLF steht, verklebt das Terminal
    // beim Einspielen in einer anderen Breite zu einer Zeile, und zwar für immer.
    const int sbCount = int(m_scrollback.size());
    std::vector<std::pair<std::vector<Cell>, bool>> lines;
    for (int i = 0; i < sbCount; ++i)
        lines.emplace_back(m_scrollback[i].cells, joinsPreviousLine(i));
    int lastRow = -1;
    for (int r = 0; r < m_rows; ++r)
        for (int col = 0; col < m_cols; ++col) {
            const Cell c = cell(r, col);
            if (!(c.text.isEmpty() || c.text == QStringLiteral(" ")) || !c.bgDefault || c.reverse) {
                lastRow = r; break;
            }
        }
    for (int r = 0; r <= lastRow; ++r) {
        std::vector<Cell> row;
        row.reserve(m_cols);
        for (int col = 0; col < m_cols; ++col) row.push_back(cell(r, col));
        lines.emplace_back(std::move(row), joinsPreviousLine(sbCount + r));
    }

    // Stil über den GESAMTEN Strom tracken (SGR persistiert über \r\n, wie im echten
    // Terminal). An weichen Umbrüchen KEIN \r\n → das Terminal wrappt beim Restore selbst
    // auf die aktuelle Breite (kein harter Umbruch mitten im Wort).
    // Hyperlinks (OSC 8) reisen mit, sonst wären sie nach einem Neustart nur noch Text. Die
    // eigene Kennung dient als id-Parameter, damit die Zeilen eines umbrochenen Links wieder
    // zusammenfinden. Am Ende wird geschlossen: Der Stift gilt über \r\n hinweg, und was
    // nach dem Wiederherstellen ausgegeben wird, darf kein altes Ziel erben.
    quint32 openLink = 0;
    auto linkSeq = [this](quint32 id) {
        const QString uri = id ? hyperlink(id) : QString();
        if (uri.isEmpty()) return QByteArray("\x1b]8;;\x1b\\");
        return QByteArray("\x1b]8;id=q") + QByteArray::number(id) + ';' + uri.toUtf8()
             + QByteArray("\x1b\\");
    };
    Cell prev; bool havePrev = false;
    for (size_t k = 0; k < lines.size(); ++k) {
        const std::vector<Cell> &cells = lines[k].first;
        const bool nextIsCont = (k + 1 < lines.size()) && lines[k + 1].second;
        // Rechte Leerzellen nur trimmen, wenn KEINE Fortsetzung folgt (eine weich
        // umbrochene Zeile ist voll breit — dort würde Trimmen den Umbruch verfälschen).
        int last = int(cells.size()) - 1;
        if (!nextIsCont)
            for (last = int(cells.size()) - 1; last >= 0; --last) {
                const Cell &c = cells[last];
                const bool blank = (c.text.isEmpty() || c.text == QStringLiteral(" "))
                                   && c.bgDefault && !c.reverse;
                if (!blank) break;
            }
        for (int i = 0; i <= last; ) {
            const Cell &c = cells[i];
            if (!havePrev || !sameStyle(prev, c)) { out += sgrFor(c); prev = c; havePrev = true; }
            const quint32 link = hyperlink(c.link).isEmpty() ? 0 : c.link;
            if (link != openLink) { out += linkSeq(link); openLink = link; }
            out += c.text.isEmpty() ? QByteArray(" ") : c.text.toUtf8();
            i += (c.width == 2 ? 2 : 1);   // Spacer-Zelle hinter Doppelbreite überspringen
        }
        if (!nextIsCont) out += "\r\n";
    }
    if (openLink) out += linkSeq(0);
    if (havePrev) out += "\x1b[0m";
    return out;
}

quint32 VtScreen::internHyperlink(const QByteArray &idParam, const QByteArray &uri) {
    if (uri.isEmpty() || uri.size() > kMaxHyperlinkBytes) return 0;
    // Steuerzeichen gehören in kein Ziel; libvterm reicht sie in einem OSC nicht durch, die
    // Prüfung hängt aber nicht daran.
    for (const char ch : uri)
        if (static_cast<unsigned char>(ch) < 0x20 || ch == 0x7f) return 0;
    // Der id-Parameter verbindet nur Zeilen. Gekürzt verschmelzen höchstens zwei Kennungen
    // mit GLEICHEM Ziel, denn das Ziel steht ungekürzt im Schlüssel.
    const QByteArray key = idParam.left(256) + ';' + uri;
    const auto it = m_linkIds.constFind(key);
    if (it != m_linkIds.constEnd()) return it.value();
    const quint64 next = quint64(m_linkBase) + m_linkKeys.size();
    if (next >= quint64(std::numeric_limits<int>::max())) return 0;   // libvterm trägt ein int
    while (static_cast<int>(m_linkKeys.size()) >= kMaxHyperlinks) {
        m_linkIds.remove(m_linkKeys.front());
        m_linkKeys.pop_front();
        ++m_linkBase;
    }
    m_linkKeys.push_back(key);
    m_linkIds.insert(key, static_cast<quint32>(next));
    return static_cast<quint32>(next);
}

void VtScreen::inputRestored(const QByteArray &data) {
    m_restoring = true;
    setPenHyperlink(0);
    inputWrite(data);
    m_restoring = false;
    setPenHyperlink(0);
}

void VtScreen::setPenHyperlink(quint32 id) {
    vterm_state_set_pen_uri(m_state, id == 0 && m_restoring ? kRestoredMark : static_cast<int>(id));
}

QString VtScreen::hyperlink(quint32 id) const {
    if (id < m_linkBase || id - m_linkBase >= m_linkKeys.size()) return {};
    const QByteArray &key = m_linkKeys[id - m_linkBase];
    return QString::fromUtf8(key.mid(key.indexOf(';') + 1));
}

Cell VtScreen::cell(int row, int col) const {
    VTermScreenCell vc;
    VTermPos pos{row, col};
    if (vterm_screen_get_cell(m_screen, pos, &vc)) {
        return toCell(m_screen, vc);
    }
    return Cell{};
}

// --- Handler ----------------------------------------------------------------
void VtScreen::cbDamage(int startRow, int startCol, int endRow, int endCol) {
    emit damaged(QRect(QPoint(startCol, startRow),
                       QPoint(endCol - 1, endRow - 1)));
}

void VtScreen::cbMoveCursor(int row, int col, bool visible) {
    m_cursor = QPoint(col, row);
    m_cursorVisible = visible;
    emit cursorMoved();
}

void VtScreen::cbBell() { emit bell(); }

bool VtScreen::cbResize(int rows, int cols) {
    m_rows = rows;
    m_cols = cols;
    return true;
}

void VtScreen::cbTitlePart(const char *str, int len, bool initial, bool final) {
    constexpr qsizetype kMaxTitleBytes = 4096;
    if (initial) m_titlePart.clear();
    if (str && len > 0) m_titlePart.append(str, std::min<qsizetype>(len, kMaxTitleBytes - m_titlePart.size()));
    if (final) cbSetTitle(QString::fromUtf8(std::exchange(m_titlePart, {})));
}

void VtScreen::cbSetTitle(const QString &title) {
    m_title = title;
    emit titleChanged(title);
}

void VtScreen::cbPushScrollback(std::vector<Cell> &&line, bool continuation) {
    m_scrollbackCells += qint64(line.size());
    m_scrollback.push_back(SbLine{std::move(line), continuation});
    while (static_cast<int>(m_scrollback.size()) > kMaxScrollback || m_scrollbackCells > kMaxScrollbackCells) {
        m_scrollbackCells -= qint64(m_scrollback.front().cells.size());
        m_scrollback.pop_front();
        ++m_scrollbackDropped;
    }
}

bool VtScreen::lineContinuation(int row) const {
    if (!m_state || row < 0 || row >= m_rows) return false;
    const VTermLineInfo *info = vterm_state_get_lineinfo(m_state, row);
    return info && info->continuation;
}

bool VtScreen::joinsPreviousLine(int absRow) const {
    const int sb = scrollbackCount();
    if (absRow < 0 || absRow >= sb + m_rows) return false;
    const bool marked = absRow < sb ? m_scrollback[absRow].continuation
                                    : lineContinuation(absRow - sb);
    if (!marked || !conPtyHost() || absRow == 0) return marked;

    // Zellen der vorigen Zeile, gleich ob sie im Scrollback liegt oder sichtbar ist.
    const int prev = absRow - 1;
    const int width = prev < sb ? static_cast<int>(m_scrollback[prev].cells.size()) : m_cols;
    const auto prevText = [&](int col) {
        return prev < sb ? m_scrollback[prev].cells[col].text : cell(prev - sb, col).text;
    };
    const auto blank = [&](int col) {
        const QString t = prevText(col);
        return t.isEmpty() || t == QLatin1String(" ");
    };
    int last = width - 1;
    // Passt ein breites Zeichen nicht mehr in die letzte Spalte, bleibt sie unbeschrieben und
    // das Zeichen steht am Anfang dieser Zeile. Die Lücke ist dann kein Leerraum des Textes.
    if (last >= 0 && prevText(last).isEmpty()) {
        const quint8 firstWidth = absRow < sb ? (m_scrollback[absRow].cells.empty()
                                                     ? quint8(1) : m_scrollback[absRow].cells[0].width)
                                              : cell(absRow - sb, 0).width;
        if (firstWidth == 2) --last;
    }
    if (last < 1) return marked;                  // zu schmal für eine Aussage
    return !(blank(last) && blank(last - 1));
}

void VtScreen::cbOutput(const QByteArray &data) { emit outputToPty(data); }

void VtScreen::cbSetMouse(int mode) { m_mouseTracking = mode; }

void VtScreen::cbSetAltScreen(bool on) { m_altScreen = on; }

void VtScreen::cbSetAltScroll(bool on) { m_altScroll = on; }

void VtScreen::cbSelectionSet(unsigned mask, const char *str, int len,
                              bool initial, bool final) {
    if (initial) {
        m_selectionText.clear();
        m_selectionOverflow = false;
    }
    if (str && len > 0) {
        // Deckeln, aber weiterlaufen lassen: libvterm ruft uns bis `final` ohnehin
        // weiter auf, und ein halber Text wäre schlimmer als gar keiner.
        if (m_selectionText.size() + len > kMaxClipboardBytes) m_selectionOverflow = true;
        else m_selectionText.append(str, len);
    }
    if (!final) return;

    const QByteArray text = m_selectionText;
    const bool overflow = m_selectionOverflow;
    m_selectionText.clear();
    m_selectionOverflow = false;
    if (overflow || text.isEmpty()) return;

    // PRIMARY ist die X11-Maus-Auswahl (Einfügen per Mittelklick) — dafür gibt es auf
    // macOS/Windows keine Entsprechung. Nur wer ausdrücklich die Zwischenablage meint,
    // darf sie überschreiben; sonst kapert eine bewegte Maus in einem TUI die Ablage.
    // (Ohne Selektor setzt libvterm SELECT|CUT0 — das ist der xterm-Standardfall.)
    const unsigned erlaubt = unsigned(VTERM_SELECTION_CLIPBOARD)
                           | unsigned(VTERM_SELECTION_SELECT)
                           | unsigned(VTERM_SELECTION_CUT0);
    if (!(mask & erlaubt)) return;

    emit clipboardWriteRequested(QString::fromUtf8(text));
}

void VtScreen::resetInputModes() {
    // Hängende Reporting-Modi lösen, ohne Bildschirm/Alt-Screen anzutasten. In den
    // EIGENEN Parser gespeist: libvterm setzt m_mouseTracking dabei über cbSetMouse
    // selbst zurück (konsistent mit dem regulären Weg). Enthalten:
    //   1000/1002/1003  Maus-Klick/Drag/Move aus
    //   1006            SGR-Maus-Erweiterung aus
    //   2004            Bracketed Paste aus
    //   \033[m          Attribute (SGR) zurücksetzen ; \033[?25h  Cursor sichtbar
    // Bewusst NICHT 1049 (Alt-Screen) — der Reset soll den Inhalt nicht wegschalten.
    // Bewusst auch NICHT 1007 (Alternate Scroll): Ein hängen gebliebenes 1007 richtet
    // keinen Schaden an, weil das Rad ohnehin nur IM Alt-Screen als Cursor-Taste geht
    // (s. TerminalItem::wheelEvent) — im zurückgekehrten Prompt ist es also wirkungslos.
    // Es hier zu löschen hätte nur einen Effekt: einem *laufenden* Codex würde das Rad
    // abgeschaltet, und er sendet 1007h nie erneut. Anders als beim Maus-Tracking, das
    // SGR-Codes in die Shell schreibt, gibt es hier also nichts zu retten.
    inputWrite("\033[?1000l\033[?1002l\033[?1003l\033[?1006l\033[?2004l\033[m\033[?25h");
    // Auch ein offen gebliebener Hyperlink (OSC 8) hängt nach einem Abbruch: Alles, was
    // danach ausgegeben wird, trüge sein Ziel.
    setPenHyperlink(0);
}

// Qt-Tastaturmodifier → VTermModifier (nur die, die libvterm für die Maus kennt).
static VTermModifier vtModifiers(Qt::KeyboardModifiers mods) {
    int m = VTERM_MOD_NONE;
    if (mods & Qt::ShiftModifier)   m |= VTERM_MOD_SHIFT;
    if (mods & Qt::AltModifier)     m |= VTERM_MOD_ALT;
    // Auf macOS ist physisches Ctrl = MetaModifier (Cmd = ControlModifier); beide auf
    // VTERM_MOD_CTRL abbilden, damit Ctrl-Maus in TUIs wie erwartet funktioniert.
    if (mods & (Qt::ControlModifier | Qt::MetaModifier)) m |= VTERM_MOD_CTRL;
    return static_cast<VTermModifier>(m);
}

void VtScreen::mouseMove(int row, int col, Qt::KeyboardModifiers mods) {
    if (!m_vt || m_mouseTracking == 0) return;
    // libvterm gibt nur dann eine Sequenz aus, wenn der aktive Modus die Bewegung
    // verlangt (Drag mit gedrücktem Button bzw. Move); ansonsten ist es ein No-op.
    vterm_mouse_move(m_vt, row, col, vtModifiers(mods));
}

void VtScreen::mouseButton(int button, bool pressed, int row, int col,
                           Qt::KeyboardModifiers mods) {
    if (!m_vt || m_mouseTracking == 0) return;
    // Position vor dem Button-Event setzen, damit der Report die richtige Zelle nennt.
    vterm_mouse_move(m_vt, row, col, vtModifiers(mods));
    vterm_mouse_button(m_vt, button, pressed, vtModifiers(mods));
}

void VtScreen::startPaste() { if (m_vt) vterm_keyboard_start_paste(m_vt); }
void VtScreen::endPaste()   { if (m_vt) vterm_keyboard_end_paste(m_vt); }

void VtScreen::applyColorScheme(const ColorScheme &scheme) {
    if (!m_vt) return;
    VTermState *state = vterm_obtain_state(m_vt);
    if (!state) return;
    auto toVt = [](quint32 rgb) {
        VTermColor c;
        vterm_color_rgb(&c, (rgb >> 16) & 0xff, (rgb >> 8) & 0xff, rgb & 0xff);
        return c;
    };
    for (int i = 0; i < 16; ++i) {
        VTermColor c = toVt(scheme.ansi[i]);
        vterm_state_set_palette_color(state, i, &c);
    }
    VTermColor fg = toVt(scheme.fg), bg = toVt(scheme.bg);
    vterm_state_set_default_colors(state, &fg, &bg);
    // Palette-Wechsel erzeugt keine Damage -> vollständige Neuzeichnung anstoßen.
    emit damaged(QRect(0, 0, m_cols, m_rows));
}

void VtScreen::cbOsc(int command, const char *str, int len, bool initial, bool final) {
    if (initial) {
        m_oscBuffer.clear();
        m_oscCommand = command;
        m_oscOverflow = false;
    }
    // Eine OSC-Sequenz ist Eingabe von außen und hat kein natürliches Ende. Über der Grenze wird
    // sie verworfen statt gesammelt; ein halbes Ziel oder ein halber Pfad wäre ein anderer.
    if (str && len > 0 && !m_oscOverflow) {
        if (m_oscBuffer.size() + len > kMaxOscBytes) {
            m_oscOverflow = true;
            m_oscBuffer.clear();
        } else {
            m_oscBuffer.append(str, len);
        }
    }
    if (!final) return;
    if (m_oscOverflow) {
        // Ein übergroßes OSC 8 darf den vorigen Link nicht offen lassen: Der Text danach
        // gehörte sonst zum falschen Ziel.
        if (m_oscCommand == 8) setPenHyperlink(0);
        m_oscOverflow = false;
        m_oscBuffer.clear();
        m_oscCommand = -1;
        return;
    }

    const QByteArray data = m_oscBuffer;
    const int cmd = m_oscCommand;
    m_oscBuffer.clear();
    m_oscCommand = -1;

    switch (cmd) {
    case 9: {  // OSC 9 ; …
        // OSC 9 ; 4 ; <state> ; <progress>  (ConEmu/Windows-Terminal-Fortschritt).
        const QList<QByteArray> p = data.split(';');
        if (p.size() >= 2 && p.first() == "4") {
            const int state = p.at(1).toInt();
            const int value = p.size() > 2 ? p.at(2).toInt() : 0;
            emit progress(state, value);
        } else {
            emit notify(QString::fromUtf8(data));  // OSC 9 ; <text> (Notification)
        }
        break;
    }
    case 777: {  // OSC 777 ; notify ; <title> ; <body>
                 //   bzw.  OSC 777 ; qtmux-event ; <kind> ; <text>
        const QList<QByteArray> parts = data.split(';');
        if (!parts.isEmpty() && parts.first() == "notify") {
            QString text;
            for (int i = 1; i < parts.size(); ++i) {
                if (!text.isEmpty()) text += QStringLiteral(": ");
                text += QString::fromUtf8(parts.at(i));
            }
            emit notify(text);
        } else if (!parts.isEmpty() && parts.first() == "qtmux-event" && parts.size() >= 2) {
            // Strukturiertes Agenten-Ereignis (Inter-Agenten-Benachrichtigung).
            const QString kind = QString::fromUtf8(parts.at(1));
            // Text-Token ab Index 2 wieder mit ';' joinen → tolerant gegen ';' im Text.
            QString text;
            for (int i = 2; i < parts.size(); ++i) {
                if (i > 2) text += QLatin1Char(';');
                text += QString::fromUtf8(parts.at(i));
            }
            emit agentEvent(kind, text);
        }
        break;
    }
    case 7: {  // OSC 7 ; file://<host>/<pfad>  — die Shell meldet ihr Arbeitsverzeichnis
        // Der einzige Weg, der auch dort trägt, wo das Prozess-Arbeitsverzeichnis nicht
        // die Wahrheit sagt: PowerShell (`Set-Location` ist ein Provider-Begriff und ruft
        // kein SetCurrentDirectory), `ssh` und Container (das Verzeichnis liegt auf einer
        // anderen Maschine). QTmux leitet nichts ab — die Shell meldet, wir übernehmen.
        QString path, host;
        if (!parseOsc7(data, path, host)) break;
        // 🔴 Eine Meldung mit Netzpfad wird verworfen, nicht nur als entfernt vermerkt. Sie kann von
        // jedem Programm kommen, und der gemeldete Wert läuft als Arbeitsverzeichnis weiter: Git-Zweig
        // der Kachel, Befehls-Scan der Palette, „Arbeitsverzeichnis öffnen“. Unter Windows hieße jeder
        // dieser Zugriffe: SMB-Verbindung samt Anmeldung zu einem fremden Server.
        if (LinkDetector::isNetworkPath(path)) break;
        const bool local = hostIsLocal(host);
        // OSC 7 kommt an JEDER Prompt; nur echte Änderungen weitermelden.
        if (path == m_reportedDir && host == m_reportedHost && local == m_reportedLocal)
            break;
        m_reportedDir = path;
        m_reportedHost = host;
        m_reportedLocal = local;
        emit workingDirectoryReported(path, host, local);
        break;
    }
    case 8: {  // OSC 8 ; <parameter> ; <ziel>  — Hyperlink des Programms, leeres Ziel = Ende
        // Das Programm nennt das Ziel selbst. Nur so ist ein Link sicher, den es über mehrere
        // Zeilen SELBST umbricht: Am Bildschirm sieht eine hart umbrochene Adresse genauso aus
        // wie eine Adresse am Zeilenende mit einem neuen Wort darunter.
        const int semi = data.indexOf(';');
        if (semi < 0) { setPenHyperlink(0); break; }
        QByteArray idParam;
        for (const QByteArray &p : data.left(semi).split(':'))
            if (p.startsWith("id=")) idParam = p.mid(3);
        setPenHyperlink(internHyperlink(idParam, data.mid(semi + 1)));
        break;
    }
    case 133: {  // OSC 133 ; A|B|C|D[;exit]   (Shell-Integration / FinalTerm)
        if (data.isEmpty()) break;
        const char kind = data.at(0);
        // Ein neuer Prompt beendet einen Hyperlink, den ein abgebrochenes Programm offen ließ.
        // Sonst trüge alles, was die Shell danach ausgibt, dessen Ziel.
        if (kind == 'A') setPenHyperlink(0);
        int exitCode = -1;
        if (kind == 'D') {
            const int semi = data.indexOf(';');
            if (semi >= 0) exitCode = data.mid(semi + 1).toInt();
        }
        emit promptMarker(kind, exitCode);
        break;
    }
    default:
        break;
    }
}

} // namespace qtmux
