#pragma once

#include <QFont>
#include <QHash>
#include <QImage>
#include <QPointF>
#include <QRawFont>
#include <QRect>
#include <QSizeF>
#include <QString>

namespace qtmux {

/// Dynamischer Glyph-Atlas für den GPU-Renderer (QTMUX-6).
///
/// Rastert jede genutzte Glyphe (Zeichen × bold/italic) genau einmal per QPainter
/// als Alpha-Maske in eine gemeinsame Textur und merkt sich ihr Pixel-Rechteck.
/// Der Renderer baut daraus texturierte Quads; die Vordergrundfarbe kommt per
/// Vertex-Farbe aus dem Shader (ein Atlas → beliebige Farben).
///
/// Bewusst **zellweise** (nicht run-/ligaturbasiert): das ist der übliche, maximal
/// cachebare Ansatz für GPU-Terminals. Programmier-Ligaturen brauchen Run-Shaping
/// und bleiben daher dem QPainter-Fallback-Pfad vorbehalten.
class GlyphAtlas {
public:
    /// Pixel-Rechteck einer Glyphe in der Atlas-Textur (Geräte-Pixel).
    struct Entry {
        QRect rect;        ///< Kachel in der Atlas-Textur
        bool valid = false;
        bool color = false;///< Farb-Glyphe (Emoji): Kachel enthält echte RGB-Pixel,
                           ///< der Shader nutzt sie direkt statt sie per fg zu tönen.
    };

    GlyphAtlas() = default;

    /// Setzt Font + Zellmetrik (logisch) + Device-Pixel-Ratio. Leert den Cache,
    /// wenn sich etwas geändert hat (neue Generation). Muss vor glyph() stehen.
    void configure(const QFont &font, qreal cellW, qreal cellH, qreal baseline, qreal dpr);

    /// Liefert (und rastert bei Bedarf) die Kachel für ein Zeichen mit gegebenem Stil.
    /// `cellWidthUnits` = 1 (normal) oder 2 (Doppelbreite/CJK). Leere Rückgabe-Kachel
    /// (valid=false) bedeutet „nichts zu zeichnen" (Leerzeichen).
    const Entry &glyph(const QString &text, bool bold, bool italic, int cellWidthUnits);

    /// Kachel für eine **einzelne, bereits geformte Glyphe** (per Glyph-Index aus einer
    /// QRawFont) — der Ligatur-/Shaping-Pfad (QTMUX-6-Folgeoptimierung). Anders als
    /// glyph() ist die Kachel NICHT zellgerastert, sondern exakt das Glyph-Ink-Rechteck;
    /// `offset`/`sizeLogical` geben die Platzierung relativ zum Pen (Baseline-Ursprung)
    /// in LOGISCHEN Einheiten. So bleibt der Atlas durch die Glyph-Zahl des Fonts
    /// begrenzt (nicht durch die Textvielfalt wie ein Run-Cache).
    struct IndexedEntry {
        QRect rect;            ///< Kachel in der Atlas-Textur (Geräte-Pixel)
        QPointF offset;        ///< Pen → Kachel-Ecke oben-links (logisch)
        QSizeF sizeLogical;    ///< Kachelgröße in logischen Einheiten
        bool valid = false;    ///< gültiger Eintrag (auch leer kann gültig sein)
        bool empty = false;    ///< keine Tinte (z. B. Leerzeichen) → nichts zeichnen
        bool color = false;    ///< Farb-Glyphe (Emoji): RGB direkt nutzen, nicht tönen
    };
    const IndexedEntry &glyphByIndex(const QRawFont &rawFont, const QString &fontKey, quint32 glyphIndex, qreal dpr);
    /// Schlüssel eines Fonts für glyphByIndex, einmal je Glyph-Run; leer = Font ungültig. Zwei
    /// verschiedene Fonts bekommen nie denselben.
    QString fontKey(const QRawFont &rawFont);
    /// Darf man den Font nach seiner Familie fragen? Findet Qt keine Schrift, zeichnet es Kästchen;
    /// dieser Ersatz gilt als gültig, hat aber keine Familie, und QRawFont::familyName() stürzt dann
    /// ab (gemessen mit Qt 6.10.3). Eine öffentliche Frage danach gibt es nicht. Erkennbar ist er
    /// daran, dass ihm jede Font-Tabelle fehlt; das gilt auch für reine Bitmap-Schriften.
    static bool familyIsReadable(const QRawFont &rawFont);

    const QImage &image() const { return m_image; }
    int width() const { return m_image.width(); }
    int height() const { return m_image.height(); }

    /// Generation der Textur — erhöht sich bei (Neu-)Allokation des Bildpuffers.
    /// Der Renderer erkennt daran, dass die QSGTexture neu erzeugt werden muss.
    quint64 generation() const { return m_generation; }
    /// Wurde seit dem letzten clearContentDirty() in das Bild geschrieben?
    bool contentDirty() const { return m_contentDirty; }
    void clearContentDirty() { m_contentDirty = false; }

private:
    QString keyFor(const QString &text, bool bold, bool italic) const;
    bool ensureRow(int tileW, int tileH);     ///< Platz für eine Kachel schaffen (ggf. wachsen)
    void resetImage(int w, int h);
    /// True, wenn die Kachel echte Farbe enthält (R≠G≠B in irgendeinem Pixel) — dann
    /// ist es eine Farb-Glyphe (Emoji), deren Pixel der Shader unverändert nutzt.
    bool tileHasColor(const QRect &rect) const;

    QFont m_font;
    qreal m_cellW = 8, m_cellH = 16, m_baseline = 12, m_dpr = 1;
    int m_tileW = 8, m_tileH = 16;             ///< Kachelgröße in Geräte-Pixeln (1 Zelle)

    QImage m_image;
    QHash<QString, Entry> m_cache;
    QHash<QString, IndexedEntry> m_indexCache;   ///< Glyph-Index-Pfad (Ligaturen/Shaping)
    QList<QRawFont> m_unnamedFonts;            ///< Fonts ohne lesbare Familie; ihr Platz ist der Schlüssel
    int m_penX = 0, m_penY = 0, m_rowH = 0;    ///< Shelf-Packer-Zustand
    quint64 m_generation = 0;
    bool m_contentDirty = false;

    static const Entry kInvalid;
};

} // namespace qtmux
