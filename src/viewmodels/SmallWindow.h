#pragma once

#include <QElapsedTimer>
#include <QList>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVariantMap>
#include <qqmlintegration.h>

#include <optional>

#include "AnnounceThrottle.h"
#include "SidebarAuto.h"

namespace qtmux {

/// Brücke von QML zu den Regeln des kleinen Fensters (QTMUX-204). Sie rechnet nichts selbst: Die
/// Regeln stehen Gui-frei in core/BarPlan.h, SidebarAuto.h, PathShorten.h und AnnounceThrottle.h.
///
/// Gemeinsam an beiden Leisten: `input` ist EINE Angabe mit Zustand und gemessenen Breiten,
/// `available` die Breite der Leiste, `plan` das Ergebnis. Die bisherige Stufe (für die 24 Punkte
/// Spielraum) merkt sich das Objekt; in einer QML-Bindung wäre sie eine Schleife.
/// 🔑 Zustand und Breiten gehören darum in EINE Bindung: Kämen sie nacheinander, rechnete der Plan
/// dazwischen mit fremden Breiten, und der Spielraum hielte die falsche Stufe fest.
/// Solange `available` <= 0 ist (Leiste noch nicht gelegt), bleibt `plan` leer. Ein unbekannter oder
/// fehlender Schlüssel in `input` steht als Warnung im Log, statt still als 0 zu gelten.
class BarPlanBase : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(QVariantMap input READ input WRITE setInput NOTIFY inputChanged)
    Q_PROPERTY(qreal available READ available WRITE setAvailable NOTIFY availableChanged)
    Q_PROPERTY(QVariantMap plan READ plan NOTIFY planChanged)
    Q_PROPERTY(int step READ step NOTIFY planChanged)

public:
    using QObject::QObject;
    QVariantMap input() const { return m_input; }
    void setInput(const QVariantMap &in);
    qreal available() const { return m_available; }
    void setAvailable(qreal width);
    QVariantMap plan() const { return m_plan; }
    int step() const { return m_step; }          ///< -1 = noch kein Plan

signals:
    void inputChanged();
    void availableChanged();
    void planChanged();                          ///< nur, wenn sich das Ergebnis ändert

protected:
    virtual QVariantMap compute(int previousStep) const = 0;

private:
    void recompute();
    QVariantMap m_input, m_plan;
    qreal m_available = 0;
    int m_step = -1;
};

/// Statusleiste. `input`:
/// - Zustand: sessions, ownerWaits, waiting, errors, stalled, inexact (Zahlen), grid, vaultOpen,
///   broadcast (bool), mcp („off“ | „local“ | „lan“)
/// - widths: {Feld: {Form: Breite des TEXTES}}, ohne Zeichen und Ränder. Gebraucht werden
///   sessions, grid, vault, broadcast: full · ownerWaits, waiting, errors, stalled, inexact:
///   full, icon (die Zahl) · summary: icon · mcp: full, short · design: full, short.
///   Felder, die es gerade nicht gibt, dürfen fehlen.
/// `plan`: step, need, sessionWidth, fields {Feld: {form, width, inBar}}. `form` ist „full“,
/// „short“, „icon“, „menu“, „summed“ oder „absent“, `width` die ganze Breite des Felds.
class StatusBarPlan : public BarPlanBase {
    Q_OBJECT
    QML_ELEMENT
public:
    using BarPlanBase::BarPlanBase;
    /// Verzeichnis von vorn gekürzt (core/PathShorten.h).
    Q_INVOKABLE static QString shortenPath(const QString &path, int maxChars);
protected:
    QVariantMap compute(int previousStep) const override;
};

/// Kopfleiste. `input`: mcp („off“ | „local“ | „lan“), vaultOpen, broadcast, overviewOpen, statusBarHidden, hint
/// (Update-Hinweis da), hintClosable, hintTextFull, hintTextShort (gemessen); dazu freiwillig jedes
/// Maß aus `barplan::HeaderMetrics` unter seinem Namen.
/// `plan`: step, need, shows {ssh, serial, connections, vault, closeSession, splitH, splitV,
/// broadcast, overview, design, mcp, about: bool}, more, dot („none“ | „accent“ | „warn“), mcpLabel,
/// searchAsButton, searchWidth, searchShortText, hint („none“ | „full“ | „short“ | „icon“), hintWidth.
class HeaderBarPlan : public BarPlanBase {
    Q_OBJECT
    QML_ELEMENT
public:
    using BarPlanBase::BarPlanBase;
    /// Hat das Suchfeld den Platz, den der Plan ihm gab? Wenn nicht, stimmt ein Maß nicht; im Debug-Bau
    /// steht das als Warnung im Log.
    Q_INVOKABLE void checkRoom(qreal room) const;
protected:
    QVariantMap compute(int previousStep) const override;
};

/// Seitenleiste (core/SidebarAuto.h). Gespeichert werden nur `width` und `userCollapsed`; mit ihnen
/// beginnt `start`, danach melden die drei übrigen Aufrufe, was geschehen ist.
class SidebarAutoState : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool collapsed READ collapsed NOTIFY changed)            ///< was zu zeigen ist
    Q_PROPERTY(int width READ width NOTIFY changed)                     ///< Breite der offenen Leiste
    Q_PROPERTY(bool userCollapsed READ userCollapsed NOTIFY changed)    ///< Wahl des Menschen
    Q_PROPERTY(bool autoCollapsed READ autoCollapsed NOTIFY changed)    ///< von selbst eingeklappt
public:
    using QObject::QObject;
    bool collapsed() const { return m_state.collapsed(); }
    int width() const { return m_state.width; }
    bool userCollapsed() const { return m_state.userCollapsed; }
    bool autoCollapsed() const { return m_state.autoCollapsed; }
    Q_INVOKABLE void start(int windowWidth, int savedWidth, bool savedCollapsed);
    Q_INVOKABLE void resized(int windowWidth);
    Q_INVOKABLE void toggle(int windowWidth);
    /// Ein Zug am Rand: `dragStarted`, je Bewegung `dragged`, `dragEnded`. Gerechnet wird vom Stand beim Beginn.
    Q_INVOKABLE void dragStarted() { m_dragFrom = m_state; }
    Q_INVOKABLE void dragged(int windowWidth, int newWidth);
    Q_INVOKABLE void dragEnded() { m_dragFrom.reset(); }
signals:
    void changed();
private:
    void set(const SidebarAuto &s);
    SidebarAuto m_state;
    std::optional<SidebarAuto> m_dragFrom;
};

/// Ansagen für das Vorleseprogramm (core/AnnounceThrottle.h), mit Uhr und Nachholen. `values` sind
/// die Zähler, der dringlichste zuerst; `announce(index)` sagt, welcher gestiegen ist.
class RiseAnnouncer : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QList<int> values READ values WRITE setValues NOTIFY valuesChanged)
public:
    explicit RiseAnnouncer(QObject *parent = nullptr);
    QList<int> values() const { return m_values; }
    void setValues(const QList<int> &v);
signals:
    void valuesChanged();
    void announce(int index);
private:
    void feed();
    AnnounceThrottle m_throttle;
    QList<int> m_values;
    QElapsedTimer m_clock;
    QTimer m_retry;
};

} // namespace qtmux
