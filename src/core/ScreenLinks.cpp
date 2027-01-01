#include "ScreenLinks.h"
#include "VtScreen.h"

#include <QDir>
#include <QRegularExpression>

#include <algorithm>
#include <optional>

namespace ScreenLinks {

using qtmux::Cell;
using qtmux::VtScreen;

Gesture gestureFor(Qt::KeyboardModifiers mods, FileManagerReveal::Platform platform) {
    const bool ctrl = mods & Qt::ControlModifier;
    const bool alt = mods & Qt::AltModifier;
    const bool shift = mods & Qt::ShiftModifier;
    if (platform == FileManagerReveal::Platform::MacOS) {
        // Cmd = ControlModifier. Physisches Ctrl = MetaModifier; Ctrl+Klick ist auf dem Mac
        // der Rechtsklick und darf keinen Link öffnen.
        if (!ctrl || (mods & Qt::MetaModifier)) return Gesture::None;
        return alt ? Gesture::Reveal : Gesture::Open;
    }
    if (!ctrl || alt) return Gesture::None;
    return shift ? Gesture::Reveal : Gesture::Open;
}

namespace {

bool rowContinues(const VtScreen &sc, int absRow) {
    const int sb = sc.scrollbackCount();
    if (absRow < 0) return false;
    if (absRow < sb) return sc.scrollbackContinuation(absRow);
    const int live = absRow - sb;
    return live < sc.rows() && sc.lineContinuation(live);
}

// Rahmenzeichen (U+2500–257F). Sie beenden schon im Detektor einen Treffer; hier begrenzen
// sie zusätzlich eine Tabellenzelle.
bool isBox(QChar c) { return c.unicode() >= 0x2500 && c.unicode() <= 0x257F; }

// Kann mit diesem Zeichen ein Link weitergehen? Maßstab ist der Detektor: Leerraum,
// Rahmenzeichen und die Zeichen, an denen seine Muster enden, können es nicht.
bool canContinueALink(QChar c) {
    static const QString stops = QStringLiteral("\"'<>`");
    return !c.isSpace() && !isBox(c) && !stops.contains(c);
}

// Eine Bildschirmzeile, gleich ob im Scrollback oder sichtbar.
struct Row {
    const VtScreen &sc;
    const std::vector<Cell> *sbLine = nullptr;
    int live = 0;
    int cols = 0;

    Row(const VtScreen &screen, int absRow) : sc(screen) {
        const int sb = sc.scrollbackCount();
        if (absRow < sb) {
            sbLine = &sc.scrollbackLine(absRow);
            cols = static_cast<int>(sbLine->size());
        } else {
            live = absRow - sb;
            cols = sc.cols();
        }
    }
    Cell at(int col) const { return sbLine ? (*sbLine)[col] : sc.cell(live, col); }
    // Erstes Zeichen der Zelle; eine leere Zelle und die Spacer-Zelle zählen als Leerzeichen.
    QChar ch(int col) const {
        const Cell c = at(col);
        return c.text.isEmpty() ? QLatin1Char(' ') : c.text.at(0);
    }
    bool blank(int col) const { return ch(col).isSpace(); }
    // Zelle, deren Zeichen die Spalte belegt: Die rechte Hälfte eines breiten Zeichens gehört
    // zur Zelle davor.
    int lead(int col) const {
        return col > 0 && at(col).text.isEmpty() && at(col - 1).width == 2 ? col - 1 : col;
    }
    // Erste beschriebene Spalte in [from, to), sonst -1.
    int firstInk(int from, int to) const {
        for (int col = std::max(0, from); col < std::min(to, cols); ++col)
            if (!blank(col)) return col;
        return -1;
    }
    int lastInk() const {
        for (int col = cols - 1; col >= 0; --col)
            if (!blank(col)) return col;
        return -1;
    }
};

void appendRow(const VtScreen &sc, int absRow, bool wideCharFollows, Line &out) {
    const Row row(sc, absRow);
    int prevWidth = 1;
    for (int col = 0; col < row.cols; ++col) {
        const Cell c = row.at(col);
        if (c.text.isEmpty()) {
            if (prevWidth == 2) { prevWidth = 1; continue; }   // Spacer hinter breitem Zeichen
            // Passt ein breites Zeichen nicht mehr in die letzte Spalte, bricht das Terminal
            // davor um und lässt die Spalte leer. Diese Lücke stand nie in der Ausgabe; als
            // Leerzeichen gelesen zerschnitte sie einen Link an dieser Stelle.
            if (wideCharFollows && col == row.cols - 1) continue;
            out.text += QLatin1Char(' ');
            out.map.push_back({absRow, col});
        } else {
            out.text += c.text;
            for (int i = 0; i < c.text.size(); ++i) out.map.push_back({absRow, col});
        }
        prevWidth = c.width;
    }
}

// So viele Spalten am rechten Rand gelten als „bis an den Rand geschrieben“.
constexpr int kEdgeColumns = 2;

// Reicht das Wort bis an den Rand? Mit Fortsetzungs-Marke zählt nur die letzte Spalte.
bool atEdge(const Row &row, int endCol, bool marked) {
    return endCol >= row.cols - (marked ? 1 : kEdgeColumns);
}

// Ein Spaltenbereich einer Zeile.
struct Columns {
    int from = 0;
    int to = 0;   // ausschließlich
};

// Letzte Spalte, die das Zeichen an `ref` belegt (ein breites Zeichen belegt zwei).
int endColumn(const Row &row, const CellRef &ref) {
    return ref.col + (row.at(ref.col).width == 2 ? 1 : 0);
}

// Beginnt der Text an Spalte `col` mit einem Schema (`wort://` oder `mailto:`)? Dann steht
// dort ein eigener Link und keine Fortsetzung.
bool startsWithScheme(const Row &row, int col) {
    QString head;
    for (int c = col; c < row.cols && head.size() < 24 && !row.blank(c); ++c) head += row.at(c).text;
    static const QRegularExpression scheme(QStringLiteral(R"(^(\w[\w+.-]*://|mailto:))"));
    return scheme.match(head).hasMatch();
}

// Könnte das Wort, das an `endIdx` der logischen Zeile endet, in der nächsten Bildschirmzeile
// weitergehen, obwohl es dort nicht nahtlos weiterläuft? So sieht ein Link aus, den das
// PROGRAMM umbrochen hat (eigener Zeilenumbruch oder Cursor-Positionierung statt Autowrap).
//
// 🔑 Ob er wirklich weitergeht, ist am Bildschirm nicht zu entscheiden (für Dateipfade an der
// Platte, s. pathAcrossRows). An Claude Code
// gemessen (beide Renderer): Eine hart umbrochene Adresse und eine Adresse, die genau am Rand
// endet und der ein neues Wort folgt, ergeben dasselbe Bild. Darum wird hier nicht
// zusammengesetzt, sondern nur festgestellt, dass das Ziel unvollständig sein kann.
//
// Drei Formen:
//   Rand:    Das Wort endet in der letzten oder vorletzten Spalte, die nächste Zeile enthält
//            Text. Die vorletzte zählt mit: Claude Code bricht die eigene Eingabe des
//            Anwenders eine Spalte vor dem Rand um (gemessen), und ein breites Zeichen, das
//            nicht mehr passt, lässt die letzte Spalte ebenfalls leer.
//   Zelle:   Das Wort füllt eine Tabellenzelle bis an deren Rahmen, dieselbe Zelle der
//            nächsten Zeile enthält Text.
//   Block:   Das Wort endet am Zeilenende, und die nächste Zeile ist ein einziges Wort, das
//            in derselben Spalte endet (ein Programm, das schmaler als das Fenster umbricht).
//            Nur für Adressen, und nicht, wenn darunter erkennbar ein eigener Link beginnt:
//            Gleich lange Pfade und Adressen untereinander sind der Alltag.
//
// 🔑 Eine Fortsetzungs-Marke auf der nächsten Zeile entlastet nur, wo Marken etwas belegen.
// Läuft das Wort dort nahtlos weiter (Spalte 0), endet es gar nicht hier, und diese Frage
// stellt sich nicht. Steht dort erst Leerraum, sagt die Marke: Das Terminal hat umbrochen,
// die Zeile geht weiter, das Wort ist zu Ende. Unter ConPTY gilt das nicht: Dort trägt auch
// eine Zeile die Marke, die mit der vorigen nichts zu tun hat, sobald ein Programm die vorige
// bis in die letzte Spalte beschrieben und ohne Zeilenvorschub verlassen hat
// (`VtScreen::conPtyHost`; am Windows-Mitschnitt trägt fast jede Zeile von Claude Code eine).
// Dort zählt mit Marke noch die letzte Spalte: „Adresse, ein Leerzeichen, Umbruch“ bleibt
// Fließtext.
//
// `where` nennt die Spalten der nächsten Zeile, in denen die Fortsetzung stünde.
bool mayContinueBelow(const VtScreen &sc, const CellRef &end, LinkDetector::Span::Kind kind,
                      Columns *where = nullptr) {
    const int next = end.row + 1;
    if (next >= sc.scrollbackCount() + sc.rows()) return false;
    const bool marked = rowContinues(sc, next);
    if (marked && !sc.conPtyHost()) return false;
    const Row cur(sc, end.row), below(sc, next);
    const int endCol = endColumn(cur, end);

    int after = endCol + 1;
    while (after < cur.cols && cur.blank(after)) ++after;
    const int gap = after - endCol - 1;
    const int belowFirst = below.firstInk(0, below.cols);
    if (belowFirst < 0) return false;                 // nächste Zeile leer: Der Link ist zu Ende
    if (where) *where = {0, below.cols};

    // Rand.
    if (after >= cur.cols && atEdge(cur, endCol, marked))
        return canContinueALink(below.ch(belowFirst));

    // Zelle: höchstens ein Leerzeichen bis zum Rahmen rechts.
    if (after < cur.cols && isBox(cur.ch(after)) && gap <= 1) {
        int left = end.col;
        while (left >= 0 && !isBox(cur.ch(left))) --left;      // -1: kein Rahmen links
        if (after >= below.cols || !isBox(below.ch(after))) return false;
        if (left >= 0 && !isBox(below.ch(left))) return false;
        const int first = below.firstInk(left + 1, after);
        if (where) *where = {left + 1, after};
        return first >= 0 && canContinueALink(below.ch(first));
    }

    // Block.
    if (after >= cur.cols && kind == LinkDetector::Span::Url) {
        if (below.lastInk() < 0 || endColumn(below, {next, below.lastInk()}) != endCol) return false;
        for (int col = belowFirst; col <= below.lastInk(); ++col) {
            const Cell c = below.at(col);
            const bool spacer = c.text.isEmpty() && col > 0 && below.at(col - 1).width == 2;
            if (!spacer && (c.text.isEmpty() || c.text.at(0).isSpace())) return false;
        }
        return canContinueALink(below.ch(belowFirst)) && !startsWithScheme(below, belowFirst);
    }
    return false;
}

bool mayContinueBelow(const VtScreen &sc, const Line &line, qsizetype endIdx,
                      LinkDetector::Span::Kind kind, Columns *where = nullptr) {
    if (endIdx < 0 || endIdx >= static_cast<qsizetype>(line.map.size())) return false;
    return mayContinueBelow(sc, line.map[endIdx], kind, where);
}

// --- Vom Programm umbrochene Pfade -----------------------------------------------------------

// Ein Wort auf EINER Bildschirmzeile, Zeichen für Zeichen mit seiner Spalte.
struct Piece {
    int row = 0;
    int first = 0;            // Spalte des ersten Zeichens
    int last = 0;             // Spalte des letzten Zeichens (dessen linke Hälfte)
    QString text;
    std::vector<int> cols;    // je QChar
    bool declared = false;    // trägt einen Hyperlink des Programms: Der Text ist nicht das Ziel
    bool hard = false;        // hängt über einen Umbruch des PROGRAMMS am Stück davor

    // Eine Adresse, auch eine, die mitten im Wort beginnt (`x=https://…`). Bleibt unverändert.
    bool isAddress() const {
        return text.contains(QLatin1String("://")) || text.startsWith(QLatin1String("mailto:"));
    }
};

std::optional<Piece> pieceAt(const VtScreen &sc, int absRow, int col) {
    if (absRow < 0 || absRow >= sc.scrollbackCount() + sc.rows()) return {};
    const Row row(sc, absRow);
    if (col < 0 || col >= row.cols) return {};
    const auto inWord = [&row](int c) { return LinkDetector::isPathChar(row.ch(row.lead(c))); };
    if (!inWord(col)) return {};
    int c0 = col, c1 = col;
    while (c0 > 0 && inWord(c0 - 1)) --c0;
    while (c1 + 1 < row.cols && inWord(c1 + 1)) ++c1;
    Piece p;
    p.row = absRow;
    p.first = c0;
    p.last = row.lead(c1);
    for (int c = c0; c <= p.last; ++c) {
        const Cell cell = row.at(c);
        p.declared = p.declared || (cell.link && !sc.hyperlink(cell.link).isEmpty());
        p.text += cell.text;                              // rechte Hälften sind leer
        p.cols.insert(p.cols.end(), static_cast<std::size_t>(cell.text.size()), c);
    }
    return p;
}

// Senkrechter Balken, mit dem Programme ein Zitat an jeder Zeile markieren.
bool isBar(QChar c) {
    const ushort u = c.unicode();
    return u == 0x2502 || u == 0x2503 || (u >= 0x258C && u <= 0x258F);
}

struct Next {
    CellRef start;
    bool hard = false;
    bool doubtful = false;    // vielleicht ein neues Wort hinter einem vollständigen Ordner
};

// Wo stünde die Fortsetzung des Wortes, das an `end` endet? Nahtlos nach einem Umbruch des
// Terminals, sonst an den Stellen, die `mayContinueBelow` für Pfade kennt.
std::optional<Next> continuation(const VtScreen &sc, const CellRef &end) {
    const int next = end.row + 1;
    if (next >= sc.scrollbackCount() + sc.rows()) return {};
    const Row cur(sc, end.row), below(sc, next);
    if (below.cols <= 0) return {};
    const int endCol = endColumn(cur, end);
    const bool marked = rowContinues(sc, next);
    if (marked && LinkDetector::isPathChar(below.ch(0)) && !isBar(below.ch(0))) {
        const bool gap = below.at(0).width == 2 && endCol == cur.cols - 2 && cur.blank(cur.cols - 1);
        if (gap || endCol == cur.cols - 1) return Next{{next, 0}, false};
    }
    // Zitat-Balken in derselben Spalte beider Zeilen: Die Fortsetzung steht dahinter.
    const auto behindBar = [&](int first, int to) {
        if (first < 0 || first >= end.col || !isBar(below.ch(first)) || cur.ch(first) != below.ch(first))
            return first;
        return below.firstInk(first + 1, to);
    };
    int start = -1;
    Columns where;
    if (mayContinueBelow(sc, end, LinkDetector::Span::FilePath, &where)) {
        start = behindBar(below.firstInk(where.from, where.to), where.to);
    } else if ((!marked || sc.conPtyHost()) && atEdge(cur, endCol, marked) && cur.lastInk() == end.col) {
        // `│` beendet einen Link und zählt oben darum nicht als Fortsetzung.
        const int first = below.firstInk(0, below.cols);
        const int behind = behindBar(first, below.cols);
        if (behind != first) start = behind;
    }
    if (start < 0 || !LinkDetector::isPathChar(below.ch(start))) return {};
    // „… im Ordner a/b/“ und darunter ein neues Wort, das es in dem Ordner zufällig gibt: Bleibt
    // hinter dem Trenner noch Platz, hat das Programm womöglich gar nicht im Wort umbrochen.
    const QChar tail = cur.ch(end.col);
    const bool separator = tail == QLatin1Char('/') || tail == QLatin1Char('\\');
    const bool full = endCol == cur.cols - 1
        || (endCol == cur.cols - 2 && below.at(start).width == 2);      // passte nicht mehr
    return Next{{next, start}, true, separator && !full};
}

// Das Stück, dessen Fortsetzung an `piece` beginnt. `seam` bekommt die Art des Übergangs.
std::optional<Piece> pieceBefore(const VtScreen &sc, const Piece &piece, Next *seam) {
    if (piece.row <= 0) return {};
    const Row row(sc, piece.row), above(sc, piece.row - 1);
    // In einer Tabelle endet das Stück darüber am Rahmen derselben Zelle, sonst am Zeilenende.
    int to = piece.last;
    while (to < row.cols && !isBox(row.ch(to))) ++to;
    int end = (to < row.cols ? std::min(to, above.cols) : above.cols) - 1;
    while (end >= 0 && above.blank(end)) --end;
    if (end < 0) return {};
    const auto next = continuation(sc, {piece.row - 1, end});
    if (!next || next->start.row != piece.row || next->start.col != piece.first) return {};
    *seam = *next;
    return pieceAt(sc, piece.row - 1, end);
}

QString joined(const std::vector<Piece> &chain, std::size_t from, std::size_t to) {
    QString out;
    for (std::size_t i = from; i < to; ++i) out += chain[i].text;
    return LinkDetector::withoutTrailingPunctuation(out);
}

bool startsAbsolute(const QString &path) {
    return path.startsWith(QLatin1String("~/")) || path.startsWith(QLatin1Char('/'))
        || path.startsWith(QLatin1Char('\\')) || QDir::isAbsolutePath(path);
}

// Ein Wort ohne Trenner gilt auch der Texterkennung nicht als Pfad.
bool looksLikePath(const QString &text) {
    return text.contains(QLatin1Char('/')) || text.contains(QLatin1Char('\\'))
        || text.startsWith(QLatin1Char('~'));
}

// Beginnt darin irgendwo ein Netzpfad, auch erst nach dem Auflösen? Vor jeder Prüfung zu fragen.
bool holdsNetworkPath(const std::vector<Piece> &chain, const QString &cwd) {
    for (std::size_t i = 0; i < chain.size(); ++i) {
        bool network = false;
        LinkDetector::candidatePath(joined(chain, i, chain.size()), cwd, &network);
        if (network) return true;
    }
    return false;
}

// Beginnt in der Kette nach einem Umbruch des Programms ein EIGENER Pfad? Dann gehören die Zeilen
// nicht zusammen, auch wenn es das Zusammengesetzte zufällig gibt (Regeln s. Header).
bool holdsAnotherPath(const std::vector<Piece> &chain, std::size_t head, const QString &target,
                      PathProbe &probe) {
    for (std::size_t i = head + 1; i < chain.size(); ++i) {
        if (!chain[i].hard) continue;
        const QString tail = joined(chain, i, chain.size());
        const bool onlySeparators = std::all_of(tail.cbegin(), tail.cend(), [](QChar c) {
            return c == QLatin1Char('/') || c == QLatin1Char('\\');
        });
        if (onlySeparators || !looksLikePath(tail)) continue;                     // `…/ordner` und darunter `/`
        const QString own = probe.resolve(tail);
        if (own.isEmpty()) continue;
        if (startsAbsolute(tail)) return true;
        if (QDir::cleanPath(own) != QDir::cleanPath(target)
            && !probe.resolve(joined(chain, head, i)).isEmpty())
            return true;
    }
    return false;
}

// Index des letzten Zeichens des Wortes, das an `idx` endet oder dort weitergeht. Der
// Detektor kürzt Satzzeichen am Ende weg; maßgeblich ist, wo das Wort am Bildschirm endet.
qsizetype wordEnd(const QString &text, qsizetype idx) {
    qsizetype end = idx;
    while (end + 1 < text.size() && !text.at(end + 1).isSpace() && !isBox(text.at(end + 1))) ++end;
    return end;
}

} // namespace

Line logicalLine(const VtScreen &sc, int absRow) {
    Line line;
    const int total = sc.scrollbackCount() + sc.rows();
    if (absRow < 0 || absRow >= total) return line;
    int first = absRow;
    // Zeile 0 kann selbst eine Fortsetzung sein: An der Scrollback-Grenze fällt der Anfang einer
    // langen Zeile heraus, ihr Rest bleibt. Dort endet die Kette (nie Zeile -1) und gilt als
    // abgeschnitten, denn ihr Anfang fehlt.
    for (int n = 0; n < kMaxChainRows && first > 0 && rowContinues(sc, first); ++n) --first;
    line.cutTop = rowContinues(sc, first);
    int last = absRow;
    for (int n = 0; n < kMaxChainRows && last + 1 < total && rowContinues(sc, last + 1); ++n) ++last;
    line.cutBottom = last + 1 < total && rowContinues(sc, last + 1);
    line.firstRow = first;
    line.lastRow = last;
    for (int r = first; r <= last; ++r) {
        const bool wideCharFollows = r < last && Row(sc, r + 1).cols > 0
            && Row(sc, r + 1).at(0).width == 2;
        appendRow(sc, r, wideCharFollows, line);
    }
    return line;
}

namespace {

// Trägt die Spalte die Kennung? Die rechte Hälfte eines breiten Zeichens gehört zu dessen Zelle.
bool carries(const Row &row, int col, quint32 id) {
    return row.at(row.lead(col)).link == id;
}

// Zusammenhängendes Stück der Kennung um `col` auf EINER Bildschirmzeile.
Segment partAround(const Row &row, int absRow, int col, quint32 id) {
    int c0 = col, c1 = col;
    while (c0 > 0 && carries(row, c0 - 1, id)) --c0;
    while (c1 + 1 < row.cols && carries(row, c1 + 1, id)) ++c1;
    return {absRow, c0, c1};
}

// Sichtbarer Text des Stücks. Eine leere Zelle ist ein Leerzeichen, die rechte Hälfte nichts.
QString partText(const Row &row, const Segment &seg) {
    QString out;
    for (int c = seg.c0; c <= seg.c1; ++c) {
        if (row.lead(c) != c) continue;
        const Cell cell = row.at(c);
        out += cell.text.isEmpty() ? QStringLiteral(" ") : cell.text;
    }
    return out;
}

// Geht der Link am Ende von `above` in `below` weiter, wie bei einem Umbruch? Dann steht hinter dem
// oberen und vor dem unteren Stück nichts, bis zum Zeilenrand oder zum Rahmen einer Tabellenzelle. Ein
// Zitat darf vor dem unteren Stück seine Marke tragen (`>` oder ein Balken). Im Zweifel: ja.
bool runsOn(const VtScreen &sc, const Segment &above, const Segment &below) {
    const Row up(sc, above.row), down(sc, below.row);
    const auto frame = [](QChar c) { return isBox(c) || isBar(c) || c == QLatin1Char('|'); };
    int c = above.c1 + 1;
    while (c < up.cols && up.blank(c)) ++c;
    if (c < up.cols && !frame(up.ch(c))) return false;
    c = below.c0 - 1;
    while (c >= 0 && (down.blank(c) || down.ch(c) == QLatin1Char('>'))) --c;
    return c < 0 || frame(down.ch(c));
}

// Das Stück der Kennung in der Nachbarzeile, das an `next` anschließt. Trägt die Zeile mehrere (eine Tabelle, in
// der auch eine andere Zelle denselben Link hat), zählt das anschließende, sonst das äußere. c0 = -1: keines.
Segment partBeside(const VtScreen &sc, int absRow, quint32 id, const Segment &next) {
    const Row row(sc, absRow);
    const bool above = absRow < next.row;
    Segment outer{absRow, -1, -1};
    for (int c = above ? row.cols - 1 : 0; c >= 0 && c < row.cols;) {
        if (!carries(row, c, id)) { c += above ? -1 : 1; continue; }
        const Segment part = partAround(row, absRow, c, id);
        if (above ? runsOn(sc, part, next) : runsOn(sc, next, part)) return part;
        if (outer.c0 < 0) outer = part;
        c = above ? part.c0 - 1 : part.c1 + 1;
    }
    return outer;
}

// Zeichen, das im Fließtext zu einem Pfad-Wort gehörte? Auch wenn es selbst einen Hyperlink trägt.
bool wordCell(const Row &row, int col) {
    return LinkDetector::isPathChar(row.ch(row.lead(col))) && !isBar(row.ch(row.lead(col)));
}

// Letzte beschriebene Spalte von `absRow`, wenn das Terminal hinter ihr umbrochen hat. Passt ein breites
// Zeichen nicht mehr in die letzte Spalte, bleibt diese leer und gehört nicht zum Text.
int lastBeforeWrap(const Row &row, const Row &below) {
    const bool gap = row.cols > 1 && below.cols > 0 && below.at(0).width == 2 && row.blank(row.cols - 1);
    return row.cols - (gap ? 2 : 1);
}

// Steht unmittelbar vor dem Stück Text, der im Fließtext zum selben Wort gehörte? Eine öffnende
// Klammer trennt (`Write(/a/b)`), alles andere nicht: `.` vor `/a/b` meinte eine andere Datei.
// `across`: auch über einen Umbruch des Terminals hinweg (nur am Anfang des Links, innen steht dort
// der Link selbst). Ist die Zeile davor aus dem Verlauf gefallen, fehlt der Anfang: ja.
bool wordBefore(const VtScreen &sc, const Segment &seg, bool across) {
    const auto joins = [](const Row &row, int col) {
        const QChar c = row.ch(row.lead(col));
        return wordCell(row, col) && c != QLatin1Char('(') && c != QLatin1Char('[') && c != QLatin1Char('{');
    };
    const Row row(sc, seg.row);
    if (seg.c0 > 0) return joins(row, seg.c0 - 1);
    if (!across || !rowContinues(sc, seg.row)) return false;
    if (seg.row <= 0) return true;
    const Row up(sc, seg.row - 1);
    return up.cols > 0 && joins(up, lastBeforeWrap(up, row));
}

// Was unmittelbar hinter dem Stück zum selben Wort gehörte, bis zu dessen Ende. `across` wie oben.
QString wordAfter(const VtScreen &sc, const Segment &seg, bool across) {
    QString out;
    const Row row(sc, seg.row);
    int c = seg.c1 + 1;
    for (; c < row.cols && wordCell(row, c); ++c) out += row.at(c).text;
    const int next = seg.row + 1;
    if (!across || next >= sc.scrollbackCount() + sc.rows() || !rowContinues(sc, next)) return out;
    const Row down(sc, next);
    if (c <= lastBeforeWrap(row, down)) return out;
    for (int d = 0; d < down.cols && wordCell(down, d); ++d) out += down.at(d).text;
    return out;
}

// Hyperlink des Programms auf eine Datei, die es gibt: öffnen oder nur zeigen?
// `parts` sind die Zeilen derselben Kennung um `hovered`, `openTop`/`openBottom`: dort geht es weiter.
Hit fileHit(const VtScreen &sc, const QList<Segment> &parts, qsizetype hovered,
            bool openTop, bool openBottom, const QString &path, const QString &cwd) {
    // Der ganze Link: alle Zeilen, die aneinander anschließen. Nie weniger, auch wenn ein Teil davon
    // allein das Ziel nennt.
    qsizetype from = hovered, to = hovered;
    while (from > 0 && runsOn(sc, parts[from - 1], parts[from])) --from;
    while (to + 1 < parts.size() && runsOn(sc, parts[to], parts[to + 1])) ++to;

    Hit hit;
    hit.declared = true;
    hit.kind = LinkDetector::Span::FilePath;
    hit.target = path;
    hit.segments = parts.mid(from, to - from + 1);
    QString text;
    for (const Segment &seg : std::as_const(hit.segments)) text += partText(Row(sc, seg.row), seg);
    bool same = !(openTop && from == 0) && !(openBottom && to == parts.size() - 1)
        && LinkDetector::textNamesFile(text, path, cwd);
    // Das Wort muss auch am Bildschirm dort beginnen und enden, an jeder Zeile.
    for (qsizetype i = from; i <= to && same; ++i) {
        const QString after = wordAfter(sc, parts[i], i == to);
        same = !wordBefore(sc, parts[i], i == from)
            && (after.isEmpty()
                || (i == to && LinkDetector::withoutTrailingPunctuation(text + after)
                                   == LinkDetector::withoutTrailingPunctuation(text)));
    }
    hit.revealOnly = !same;
    return hit;
}

// Spalte, an der die Zelle beginnt, und die Kennung dort; 0, wenn die Stelle keinen Hyperlink trägt.
quint32 linkIdAt(const VtScreen &sc, int absRow, int &col) {
    if (absRow < 0 || absRow >= sc.scrollbackCount() + sc.rows()) return 0;
    const Row row(sc, absRow);
    if (col < 0 || col >= row.cols) return 0;
    col = row.lead(col);
    return row.at(col).link;
}

} // namespace

QString hyperlinkUriAt(const VtScreen &sc, int absRow, int col) {
    const quint32 id = linkIdAt(sc, absRow, col);
    return id ? sc.hyperlink(id) : QString();
}

Hit hyperlinkAt(const VtScreen &sc, int absRow, int col) {
    PathProbe probe;
    return hyperlinkAt(sc, absRow, col, probe);
}

Hit hyperlinkAt(const VtScreen &sc, int absRow, int col, PathProbe &probe) {
    const quint32 id = linkIdAt(sc, absRow, col);
    if (!id) return {};
    const QString uri = sc.hyperlink(id);
    if (uri.isEmpty()) return {};          // Eintrag verdrängt: wie Text ohne Hyperlink

    Hit hit;
    hit.declared = true;
    const bool file = LinkDetector::isDeclaredFileTarget(uri);
    // 🔴 Erst die Sperren, dann die Platte: Schon die Frage nach einem Netzpfad baute eine Verbindung auf.
    const QString path = file ? LinkDetector::declaredFilePath(uri) : QString();
    if (file ? path.isEmpty() || !probe.exists(path) : LinkDetector::declaredTarget(uri).isEmpty()) {
        hit.blocked = file ? Hit::Blocked::RefusedFile : Hit::Blocked::Refused;
        hit.refused = uri;
        return hit;
    }
    // Zellen derselben Kennung, auch in den Nachbarzeilen: So schreibt ein Programm einen Link,
    // den es selbst umbricht (je Zeile dieselbe Kennung).
    QList<Segment> parts{partAround(Row(sc, absRow), absRow, col, id)};
    const int total = sc.scrollbackCount() + sc.rows();
    bool openTop = false, openBottom = false;
    for (int r = absRow - 1, n = 0; r >= 0; --r, ++n) {
        const Segment part = partBeside(sc, r, id, parts.first());
        if (part.c0 < 0) break;
        if (n >= kMaxChainRows) { openTop = true; break; }
        parts.prepend(part);
    }
    const qsizetype hovered = parts.size() - 1;
    for (int r = absRow + 1, n = 0; r < total; ++r, ++n) {
        const Segment part = partBeside(sc, r, id, parts.last());
        if (part.c0 < 0) break;
        if (n >= kMaxChainRows) { openBottom = true; break; }
        parts.append(part);
    }
    if (file) return fileHit(sc, parts, hovered, openTop, openBottom, path, probe.cwd);
    hit.target = uri;
    hit.segments = parts;
    return hit;
}

Hit hitAt(const VtScreen &sc, const Line &line, const QList<LinkDetector::Span> &spans,
          int absRow, int col) {
    const auto atOrAfter = [](const CellRef &a, int row, int c) {
        return row > a.row || (row == a.row && c >= a.col);
    };
    const int mapSize = static_cast<int>(line.map.size());
    // Ein abgeschnittenes Ziel wäre ein anderes Ziel: lieber kein Link als der falsche. Maßgeblich
    // ist das ganze Wort am Schnitt, nicht das Textende. Der Detektor kürzt Satzzeichen am Ende
    // weg, und ohne den Anfang fände er in `https://a/?u=https://b` nur noch das innere Ziel.
    const auto isSpace = [](QChar c) { return c.isSpace(); };
    const qsizetype firstBlank =
        std::find_if(line.text.cbegin(), line.text.cend(), isSpace) - line.text.cbegin();
    const qsizetype lastBlank =
        line.text.crend() - std::find_if(line.text.crbegin(), line.text.crend(), isSpace) - 1;
    for (const auto &s : spans) {
        if (s.length <= 0 || s.start < 0 || s.start + s.length > mapSize) continue;
        if (line.cutTop && s.start < firstBlank) continue;
        if (line.cutBottom && s.start + s.length > lastBlank) continue;
        const CellRef &first = line.map[s.start];
        const CellRef &last = line.map[s.start + s.length - 1];
        if (!atOrAfter(first, absRow, col) || !atOrAfter({absRow, col}, last.row, last.col)) continue;

        Hit hit;
        // Vom Programm umbrochen? Dann ist unklar, ob das Ziel hier endet.
        if (mayContinueBelow(sc, line, wordEnd(line.text, s.start + s.length - 1), s.kind)) {
            hit.blocked = Hit::Blocked::MaybeCut;
            return hit;
        }
        hit.target = s.target;
        hit.kind = s.kind;
        for (int i = s.start; i < s.start + s.length; ++i) {
            const CellRef &ref = line.map[i];
            if (hit.segments.isEmpty() || hit.segments.last().row != ref.row)
                hit.segments.append(Segment{ref.row, ref.col, ref.col});
            else
                hit.segments.last().c1 = ref.col;
        }
        return hit;
    }
    return {};
}

QString PathProbe::resolve(const QString &word) {
    const auto it = known.constFind(word);
    if (it != known.constEnd()) return *it;
    const QString candidate = LinkDetector::candidatePath(word, cwd);
    if (!candidate.isEmpty()) ++checks;
    const QString path = LinkDetector::existingPath(candidate);
    known.insert(word, path);
    return path;
}

bool PathProbe::exists(const QString &path) {
    // Mit NUL davor, damit der Eintrag keinem Wort aus `resolve` gleicht.
    const QString key = QChar(QChar::Null) + path;
    const auto it = known.constFind(key);
    if (it != known.constEnd()) return !it->isEmpty();
    ++checks;
    const QString found = LinkDetector::existingPath(path);
    known.insert(key, found);
    return !found.isEmpty();
}

Hit pathAcrossRows(const VtScreen &sc, int absRow, int col, PathProbe &probe) {
    const auto usable = [](const std::optional<Piece> &p) { return p && !p->declared && !p->isAddress(); };
    const auto under = pieceAt(sc, absRow, col);
    if (!usable(under)) return {};

    // Die ganze Kette um die Stelle, aufwärts und abwärts. 🔑 Scheitert sie an einer Grenze (Zeilen,
    // Länge, versteckte Zeichen, Netzpfad), ist KEINE ihrer Zeilen ein zusammengesetzter Link: Ein
    // Anfang weiter unten ergäbe ein anderes Ziel als das, was dasteht.
    std::vector<Piece> chain{*under};
    const auto full = [&chain] { return static_cast<int>(chain.size()) >= kMaxPathRows; };
    Next seam;
    while (const auto above = pieceBefore(sc, chain.front(), &seam)) {
        if (above->isAddress()) return {};                // vielleicht der Rest dieser Adresse
        if (above->declared) {
            if (!seam.hard) return {};                    // das Wort beginnt im Hyperlink
            break;
        }
        if (full() || seam.doubtful) return {};
        chain.front().hard = seam.hard;
        chain.insert(chain.begin(), *above);
    }
    const std::size_t hovered = chain.size() - 1;
    while (const auto next = continuation(sc, {chain.back().row, chain.back().last})) {
        auto piece = pieceAt(sc, next->start.row, next->start.col);
        if (!usable(piece)) {
            // Nach einem Umbruch des Programms beginnt darunter ein eigener Link. Brach nur das
            // Terminal um, geht dasselbe Wort dort weiter, und die Kette nennt bloß seinen Anfang.
            if (!next->hard) return {};
            break;
        }
        if (full() || next->doubtful) return {};
        piece->hard = next->hard;
        chain.push_back(*piece);
    }
    // Umbrüche nur des Terminals sind Sache von `logicalLine`.
    if (std::none_of(chain.begin() + 1, chain.end(), [](const Piece &p) { return p.hard; })) return {};
    const QString whole = joined(chain, 0, chain.size());
    if (whole.size() > kMaxPathLength || LinkDetector::hasHiddenCharacter(whole)
        || whole.contains(QLatin1String("://")))
        return {};
    // 🔴 Vor jeder Prüfung auf der Platte.
    if (holdsNetworkPath(chain, probe.cwd)) return {};

    // Von oben nach unten, damit jede Zeile derselben Kette dasselbe Ziel nennt. Ein Anfang weiter
    // unten kommt nur in Frage, wenn es das Ziel ab weiter oben nicht gibt: Dann standen dort
    // eigene Wörter, die bis an den Rand reichten.
    for (std::size_t head = 0; head <= hovered; ++head) {
        if (head > 0 && !chain[head].hard) continue;                    // Wort beginnt weiter oben
        if (!looksLikePath(chain[head].text)) continue;
        if (std::none_of(chain.begin() + static_cast<std::ptrdiff_t>(head) + 1, chain.end(),
                         [](const Piece &p) { return p.hard; }))
            continue;
        const QString path = joined(chain, head, chain.size());
        const QString target = probe.resolve(path);
        if (target.isEmpty() || holdsAnotherPath(chain, head, target, probe)) continue;

        Hit hit;
        hit.target = target;
        hit.kind = LinkDetector::Span::FilePath;
        qsizetype left = path.size();                     // ohne die Satzzeichen am Ende
        bool contains = false;
        for (std::size_t i = head; i < chain.size() && left > 0; ++i) {
            const Piece &p = chain[i];
            const qsizetype used = std::min(left, p.text.size());
            left -= used;
            const int last = p.cols[static_cast<std::size_t>(used - 1)];
            const Segment seg{p.row, p.first, endColumn(Row(sc, p.row), {p.row, last})};
            contains = contains || (seg.row == absRow && col >= seg.c0 && col <= seg.c1);
            hit.segments.append(seg);
        }
        return contains ? hit : Hit{};
    }
    return {};
}

Hit sessionAt(const VtScreen &sc, const Line &line, const QList<int> &open, int absRow, int col) {
    if (!line.text.contains(QLatin1Char('#'))) return {};
    const auto cell = std::find_if(line.map.cbegin(), line.map.cend(), [&](const CellRef &r) { return r.row == absRow && r.col == col; });
    if (cell == line.map.cend()) return {};
    const QList<LinkDetector::Span> refs = LinkDetector::sessionRefs(line.text, cell - line.map.cbegin());
    for (const auto &s : refs) {
        const qsizetype end = s.start + s.length;
        if (end > qsizetype(line.map.size())) continue;
        Hit hit;
        for (qsizetype i = s.start; i < end; ++i) {
            const CellRef &ref = line.map[i];
            if (hit.segments.isEmpty() || hit.segments.last().row != ref.row) hit.segments.append(Segment{ref.row, ref.col, ref.col});
            else hit.segments.last().c1 = ref.col;
        }
        if (std::none_of(hit.segments.cbegin(), hit.segments.cend(),
                         [&](const Segment &g) { return g.row == absRow && col >= g.c0 && col <= g.c1; }))
            continue;
        const CellRef first = line.map[s.start], last = line.map[end - 1];
        if (Row(sc, first.row).at(first.col).restored) return {};
        // Der Anfang oder das Ende der Zeile fehlt: Was danebenstand, ist unbekannt.
        if ((line.cutTop && s.start == 0) || (line.cutBottom && end == line.text.size())) return {};

        const QString lead = line.text.left(s.start);
        const bool opensLine = std::all_of(lead.cbegin(), lead.cend(), [](QChar c) { return c.isSpace() || isBox(c); });
        if (opensLine && line.firstRow > 0) {
            const Row above(sc, line.firstRow - 1);
            QString text;
            for (int c = 0; c <= above.lastInk(); ++c) text += above.at(c).text.isEmpty() ? QStringLiteral(" ") : above.at(c).text;
            while (!text.isEmpty() && (isBox(text.back()) || text.back().isSpace())) text.chop(1);
            if (LinkDetector::claimsNumber(text) || continuesCutLink(sc, first.row, first.col)) return {};
        }
        if (Columns where; mayContinueBelow(sc, last, LinkDetector::Span::Session, &where)) {
            const Row below(sc, last.row + 1);
            const int at = below.firstInk(where.from, where.to);
            if (at >= 0 && below.ch(at).isDigit()) {
                hit = {};
                hit.blocked = Hit::Blocked::MaybeCut;
                return hit;
            }
        }
        hit.session = LinkDetector::sessionNumber(s.target);
        hit.kind = LinkDetector::Span::Session;
        if (open.contains(hit.session)) {
            hit.target = s.target;
        } else {
            hit.blocked = Hit::Blocked::SessionClosed;
            hit.segments.clear();
        }
        return hit;
    }
    return {};
}

bool continuesCutLink(const VtScreen &sc, int absRow, int col) {
    if (absRow < 0 || absRow >= sc.scrollbackCount() + sc.rows()) return false;
    // Nur das erste Wort der Zeile (oder ihrer Tabellenzelle) kann die Fortsetzung sein.
    const Row row(sc, absRow);
    if (col < 0 || col >= row.cols || row.blank(col) || isBox(row.ch(col))) return false;
    int start = col;
    while (start > 0 && !row.blank(start - 1) && !isBox(row.ch(start - 1))) --start;
    for (int c = start - 1; c >= 0 && !isBox(row.ch(c)); --c)
        if (!row.blank(c)) return false;

    // Aufwärts, Bildschirmzeile für Bildschirmzeile: Marken sind hier kein Maßstab (s.
    // mayContinueBelow), und die mittlere Zeile eines langen Links ist selbst nur ein Wort
    // bis an den Rand.
    for (int r = absRow, n = 0; r > 0 && n < kMaxChainRows; --r, ++n) {
        const Line above = logicalLine(sc, r - 1);
        if (above.firstRow < 0) return false;
        const auto endsInRowAbove = [&](qsizetype idx) {
            return idx >= 0 && idx < static_cast<qsizetype>(above.map.size())
                && above.map[idx].row == r - 1;
        };
        // Ohne Arbeitsverzeichnis: Adressen und absolute Pfade genügen für diese Frage.
        // Die Stelle muss dort stehen, wo die Fortsetzung stünde: bei einer Tabelle in derselben
        // Zelle, sonst irgendwo in der Zeile (dass es ihr erstes Wort ist, steht oben schon fest).
        Columns where;
        for (const auto &s : LinkDetector::detect(above.text)) {
            const qsizetype e = wordEnd(above.text, s.start + s.length - 1);
            if (endsInRowAbove(e) && mayContinueBelow(sc, above, e, s.kind, &where)
                && col >= where.from && col < where.to)
                return true;
        }
        const Row prev(sc, r - 1);
        const int first = prev.firstInk(0, prev.cols), last = prev.lastInk();
        if (first < 0) return false;
        for (int c = first; c <= last; ++c)
            if (prev.blank(c) && !(c > 0 && prev.at(c - 1).width == 2)) return false;
        qsizetype idx = -1;
        for (qsizetype i = static_cast<qsizetype>(above.map.size()) - 1; i >= 0; --i)
            if (above.map[i].row == r - 1 && above.map[i].col == last) { idx = i; break; }
        if (!endsInRowAbove(idx) || !mayContinueBelow(sc, above, idx, LinkDetector::Span::Url))
            return false;
    }
    return false;
}

Hit linkAt(const VtScreen &screen, int absRow, int col, const QString &cwd) {
    // Nennt das Programm das Ziel selbst, gilt das, auch wenn es abgelehnt wird: Der Text an
    // der Stelle ist dann nicht das Ziel.
    PathProbe probe;
    probe.cwd = cwd;
    const Hit declared = hyperlinkAt(screen, absRow, col, probe);
    if (declared.declared) return declared;
    if (const Hit path = pathAcrossRows(screen, absRow, col, probe); path.valid()) return path;
    const Line line = logicalLine(screen, absRow);
    return hitAt(screen, line, LinkDetector::detect(line.text, cwd), absRow, col);
}

} // namespace ScreenLinks
