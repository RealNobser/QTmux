#include "PathShorten.h"

#include <QList>
#include <QTextBoundaryFinder>

namespace qtmux {

QString shortenPathFront(const QString &path, int maxChars)
{
    // Anfang jedes sichtbaren Zeichens: weder ein Emoji noch ein zerlegter Umlaut (macOS liefert
    // Verzeichnisnamen zerlegt) darf beim Schneiden zerfallen.
    QList<qsizetype> starts;
    QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, path);
    for (qsizetype pos = 0; pos >= 0 && pos < path.size(); pos = finder.toNextBoundary())
        starts.append(pos);
    if (starts.size() <= maxChars) return path;
    if (maxChars < kMinShortPath) return {};

    const qsizetype hard = starts.at(starts.size() - (maxChars - 1));   // ein Platz für „…“
    qsizetype cut = hard;
    while (cut < path.size() && path.at(cut) != QLatin1Char('/') && path.at(cut) != QLatin1Char('\\'))
        ++cut;
    if (cut >= path.size() - 1) cut = hard;     // kein Trenner, oder nur der am Ende
    return QChar(0x2026) + path.sliced(cut);
}

} // namespace qtmux
