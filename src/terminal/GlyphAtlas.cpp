#include "GlyphAtlas.h"

#include <QFontMetricsF>
#include <QGlyphRun>
#include <QPainter>
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace qtmux {

const GlyphAtlas::Entry GlyphAtlas::kInvalid{};

namespace {
constexpr int kAtlasWidth = 1024;       // feste Breite; gewachsen wird in der Höhe
constexpr int kInitialHeight = 256;
constexpr int kMaxHeight = 8192;
constexpr int kPad = 1;                  // 1 px Rand gegen Sampling-Bluten
} // namespace

void GlyphAtlas::configure(const QFont &font, qreal cellW, qreal cellH,
                           qreal baseline, qreal dpr) {
    const int tw = std::max(1, int(std::ceil(cellW * dpr)));
    const int th = std::max(1, int(std::ceil(cellH * dpr)));
    // Unverändert? Dann Cache behalten.
    if (m_generation != 0 && font == m_font && tw == m_tileW && th == m_tileH
        && qFuzzyCompare(m_dpr, dpr))
        return;

    m_font = font;
    m_cellW = cellW; m_cellH = cellH; m_baseline = baseline; m_dpr = dpr;
    m_tileW = tw; m_tileH = th;
    resetImage(kAtlasWidth, kInitialHeight);
}

void GlyphAtlas::resetImage(int w, int h) {
    m_image = QImage(w, h, QImage::Format_ARGB32_Premultiplied);
    m_image.setDevicePixelRatio(1.0);
    m_image.fill(Qt::transparent);
    m_cache.clear();
    m_indexCache.clear();
    m_unnamedFonts.clear();
    m_penX = m_penY = m_rowH = 0;
    ++m_generation;
    m_contentDirty = true;
}

QString GlyphAtlas::keyFor(const QString &text, bool bold, bool italic) const {
    // Stil in zwei führende Steuerzeichen kodieren; danach der Text selbst.
    return QString(QChar(ushort((bold ? 2 : 0) | (italic ? 1 : 0)))) + text;
}

bool GlyphAtlas::tileHasColor(const QRect &rect) const {
    // Eine monochrome (weiß gezeichnete) Glyphe ist in ARGB32-Premultiplied grau:
    // R==G==B==Alpha. Eine Farb-Glyphe (Emoji, z. B. Apple Color Emoji) hat dagegen
    // Pixel mit unterschiedlichen Kanälen. Toleranz fängt Premultiply-Rundung ab.
    const int x0 = std::max(0, rect.x());
    const int y0 = std::max(0, rect.y());
    const int x1 = std::min(m_image.width(), rect.x() + rect.width());
    const int y1 = std::min(m_image.height(), rect.y() + rect.height());
    for (int y = y0; y < y1; ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(m_image.constScanLine(y));
        for (int x = x0; x < x1; ++x) {
            const QRgb px = line[x];
            if (qAlpha(px) == 0) continue;
            const int r = qRed(px), g = qGreen(px), b = qBlue(px);
            if (std::abs(r - g) > 2 || std::abs(g - b) > 2 || std::abs(r - b) > 2)
                return true;
        }
    }
    return false;
}

bool GlyphAtlas::ensureRow(int tileW, int tileH) {
    // Passt die Kachel in die aktuelle Zeile?
    if (m_penX + tileW + kPad <= m_image.width()) return true;
    // Neue Zeile beginnen.
    m_penX = 0;
    m_penY += m_rowH + kPad;
    m_rowH = 0;
    // Höhe reicht nicht → Bild verdoppeln und alten Inhalt erhalten (Pixel-Rechtecke
    // bleiben gültig, nur die Textur muss neu erzeugt werden → neue Generation).
    if (m_penY + tileH + kPad > m_image.height()) {
        const int newH = std::min(m_image.height() * 2, kMaxHeight);
        if (newH <= m_image.height()) return false;   // Maximalgröße erreicht
        QImage grown(m_image.width(), newH, QImage::Format_ARGB32_Premultiplied);
        grown.fill(Qt::transparent);
        {
            QPainter p(&grown);
            p.setCompositionMode(QPainter::CompositionMode_Source);
            p.drawImage(0, 0, m_image);
        }
        m_image = grown;
        ++m_generation;
        m_contentDirty = true;
    }
    return true;
}

const GlyphAtlas::Entry &GlyphAtlas::glyph(const QString &text, bool bold,
                                           bool italic, int cellWidthUnits) {
    if (text.isEmpty() || text == QStringLiteral(" ")) return kInvalid;

    const QString key = keyFor(text, bold, italic);
    auto it = m_cache.constFind(key);
    if (it != m_cache.constEnd()) return *it;

    const int tileW = m_tileW * std::max(1, cellWidthUnits);
    const int tileH = m_tileH;
    if (!ensureRow(tileW, tileH)) {
        // Atlas voll — als ungültig cachen, damit wir nicht in jedem Frame neu versuchen.
        return *m_cache.insert(key, kInvalid);
    }

    const QRect rect(m_penX, m_penY, tileW, tileH);

    // Glyphe weiß (volle Deckung) in die Kachel zeichnen; gefärbt wird im Shader.
    QFont f = m_font;
    if (bold) f.setBold(true);
    if (italic) f.setItalic(true);
    {
        QPainter p(&m_image);
        p.setRenderHint(QPainter::TextAntialiasing, true);
        // ⚠️ Harte Kachelgrenze: Farb-Emoji sind rund doppelt so breit wie eine Zelle.
        // Ohne Clip malt so eine Glyphe in die NACHBARKACHEL des Atlas — dort bleibt der
        // Überhang stehen (spätere Glyphen werden nur darübergemalt) und `tileHasColor()`
        // stempelt den Nachbarn als Farb-Glyphe ab, die der Shader dann nicht mehr einfärbt.
        // Symptom: ein fremdes Emoji-Bruchstück sitzt auf einem völlig anderen Zeichen.
        p.setClipRect(rect);
        p.setFont(f);
        p.setPen(Qt::white);
        // In Geräte-Pixeln zeichnen: Baseline relativ zur Kachel.
        p.translate(rect.topLeft());
        p.scale(m_dpr, m_dpr);
        // Passt die Tinte trotz korrekter Zellzahl nicht (exotischer Fallback-Font),
        // proportional einpassen statt abzuschneiden. Gemessen wird das Ink-Rechteck,
        // NICHT der Advance — Emoji-Bitmaps haben Seitenränder, ein Advance-Vergleich
        // würde sonst jedes Doppelzellen-Emoji grundlos verkleinern.
        const qreal avail = m_cellW * std::max(1, cellWidthUnits);
        const QRectF ink = QFontMetricsF(f).tightBoundingRect(text);
        const qreal need = std::max(ink.right(), ink.width());
        if (need > avail && need > 0) {
            const qreal s = avail / need;
            p.scale(s, s);
            p.drawText(QPointF(0, m_baseline / s), text);
        } else {
            p.drawText(QPointF(0, m_baseline), text);
        }
    }

    m_penX += tileW + kPad;
    m_rowH = std::max(m_rowH, tileH);
    m_contentDirty = true;

    Entry e;
    e.rect = rect;
    e.valid = true;
    e.color = tileHasColor(rect);   // Farb-Emoji erkennen (Shader nutzt RGB direkt)
    return *m_cache.insert(key, e);
}

bool GlyphAtlas::familyIsReadable(const QRawFont &rawFont) {
    return rawFont.isValid() && !rawFont.fontTable("maxp").isEmpty();
}

QString GlyphAtlas::fontKey(const QRawFont &rawFont) {
    if (!rawFont.isValid()) return {};
    if (!familyIsReadable(rawFont)) {
        // Ohne Namen zählt die Identität. Die Kopie hält den Font am Leben, sein Platz bleibt eindeutig.
        qsizetype i = m_unnamedFonts.indexOf(rawFont);
        if (i < 0) { i = m_unnamedFonts.size(); m_unnamedFonts << rawFont; }
        return QStringLiteral("?|%1").arg(i);
    }
    return QStringLiteral("%1|%2|%3|%4|%5")
        .arg(rawFont.familyName(), rawFont.styleName(), QString::number(int(rawFont.weight())),
             QString::number(int(rawFont.style())), QString::number(rawFont.pixelSize()));
}

const GlyphAtlas::IndexedEntry &
GlyphAtlas::glyphByIndex(const QRawFont &rawFont, const QString &fontKey, quint32 glyphIndex, qreal dpr) {
    static const IndexedEntry kInvalidIdx{};

    // Schlüssel: Font-Identität (Familie/Stil/Gewicht/Größe) + Glyph-Index. Der
    // Glyph-Index allein genügt nicht — Fallback-Fonts (z. B. CJK) teilen Indizes.
    if (fontKey.isEmpty()) return kInvalidIdx;
    const QString key = fontKey + QLatin1Char('|') + QString::number(glyphIndex);
    auto it = m_indexCache.constFind(key);
    if (it != m_indexCache.constEnd()) return *it;

    // In GERÄTE-Pixeln rastern: eine dpr-skalierte Kopie der RawFont liefert eine
    // scharfe Maske; das Ink-Rechteck (boundingRect) bestimmt Kachelgröße + Offset.
    QRawFont dev = rawFont;
    dev.setPixelSize(rawFont.pixelSize() * dpr);
    const QRectF bbox = dev.boundingRect(glyphIndex);   // relativ zum Pen, y nach oben negativ

    IndexedEntry e;
    e.valid = true;
    // Logische Platzierung relativ zum Pen (Baseline-Ursprung) — Geräte-Pixel / dpr.
    e.offset = QPointF(bbox.x() / dpr, bbox.y() / dpr);
    e.sizeLogical = QSizeF(bbox.width() / dpr, bbox.height() / dpr);

    const int tileW = int(std::ceil(bbox.width()));
    const int tileH = int(std::ceil(bbox.height()));
    if (tileW <= 0 || tileH <= 0) {            // Leerzeichen/tintenlose Glyphe
        e.empty = true;
        return *m_indexCache.insert(key, e);
    }
    if (!ensureRow(tileW, tileH))
        return *m_indexCache.insert(key, kInvalidIdx);

    const QRect rect(m_penX, m_penY, tileW, tileH);
    e.rect = rect;

    // Glyphe weiß in die Kachel zeichnen; der Pen wird so verschoben, dass die
    // linke obere Ink-Ecke auf die Kachel-Ecke (0,0) fällt: origin = -bbox.topLeft().
    {
        QGlyphRun gr;
        gr.setRawFont(dev);
        gr.setGlyphIndexes(QVector<quint32>{glyphIndex});
        gr.setPositions(QVector<QPointF>{QPointF(0, 0)});
        QPainter p(&m_image);
        p.setRenderHint(QPainter::TextAntialiasing, true);
        p.setPen(Qt::white);
        p.translate(rect.topLeft());
        p.drawGlyphRun(QPointF(-bbox.x(), -bbox.y()), gr);
    }

    m_penX += tileW + kPad;
    m_rowH = std::max(m_rowH, tileH);
    m_contentDirty = true;
    e.color = tileHasColor(rect);   // Farb-Emoji erkennen (Shader nutzt RGB direkt)
    return *m_indexCache.insert(key, e);
}

} // namespace qtmux
