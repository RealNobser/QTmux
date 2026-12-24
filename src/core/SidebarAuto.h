#pragma once

#include <QtGlobal>

namespace qtmux {

/// Seitenleiste klappt in schmalen Fenstern von selbst ein und wieder aus (QTMUX-204), als
/// Zustandsfunktion ohne Uhr: Die Regel wirkt SOFORT mit der Breite (Owner-Entscheid; der Entwurf
/// sah 250 ms Ruhe vor).
///
/// 🔑 Zwei Merker, die nie vermischt werden dürfen: `userCollapsed` ist die Wahl des Menschen und
/// das Einzige (neben `width`), was gespeichert wird; `autoCollapsed` ist „von selbst
/// eingeklappt“. Wer den zweiten speicherte, bekäme nach einem Neustart im breiten Fenster eine
/// Leiste, die niemand eingeklappt hat.
///
/// „Schmal“ heißt hier: Dem Terminal bliebe bei offener Leiste weniger als `kExpandRoom`. Der
/// Streifen zwischen beiden Schwellen gehört dazu, sonst klappte eine dort von Hand geöffnete
/// Leiste beim nächsten Punkt Verkleinerung wieder zu. Folge für diesen Streifen: Wer eine Leiste
/// zuklappt, die seit dem breiten Fenster offen ist, hat sie in jeder Breite zu (seine Wahl); wer sie
/// dort erst geöffnet hat und wieder zuklappt, bekommt sie im breiten Fenster zurück.
/// Zuziehen am Rand bedeutet dasselbe wie der Klick. Gerechnet wird ein Zug darum immer vom Stand bei seinem BEGINN aus:
/// Was er unterwegs streifte, zählt nicht, weder für die Merker noch für die gespeicherte Breite.
/// Fensterbreiten <= 0 (noch nicht gelegt) gelten nirgends als schmal.
struct SidebarAuto {
    static constexpr int kCollapseRoom = 600;   ///< darunter klappt sie ein
    static constexpr int kExpandRoom = 640;     ///< ab hier klappt sie wieder aus
    static constexpr int kSplitter = 5;
    static constexpr int kSnapWidth = 140;      ///< darunter gezogen: zu
    static constexpr int kMinWidth = 180;
    static constexpr int kMaxWidth = 420;
    static constexpr int kDefaultWidth = 240;

    int width = kDefaultWidth;      ///< Breite der offenen Leiste; gespeichert
    bool userCollapsed = false;     ///< Wahl des Menschen; gespeichert
    bool autoCollapsed = false;     ///< von selbst eingeklappt; nie gespeichert
    bool openedNarrow = false;      ///< vom Menschen im schmalen Fenster geöffnet; nie gespeichert

    bool collapsed() const { return userCollapsed || autoCollapsed; }
    /// Punkte fürs Terminal, wäre die Leiste offen.
    int roomIn(int windowWidth) const { return windowWidth - width - kSplitter; }
    bool isNarrow(int windowWidth) const { return windowWidth > 0 && roomIn(windowWidth) < kExpandRoom; }
    bool operator==(const SidebarAuto &) const = default;

    /// Programmstart mit der gespeicherten Wahl.
    static SidebarAuto started(int windowWidth, int savedWidth, bool savedCollapsed)
    {
        SidebarAuto s;
        s.width = qBound(kMinWidth, savedWidth, kMaxWidth);
        s.userCollapsed = savedCollapsed;
        return s.resized(windowWidth);
    }

    /// Das Fenster hat eine neue Breite. Werte <= 0 (Fenster noch nicht gelegt) zählen nicht.
    SidebarAuto resized(int windowWidth) const
    {
        SidebarAuto s = *this;
        if (windowWidth <= 0) return s;
        const int room = roomIn(windowWidth);
        if (room >= kExpandRoom) {
            s.autoCollapsed = false;
            s.openedNarrow = false;
        } else if (room < kCollapseRoom && !userCollapsed && !openedNarrow) {
            s.autoCollapsed = true;
        }
        return s;
    }

    /// Der Mensch klappt um (Pfeil, Kürzel, Befehl).
    SidebarAuto toggled(int windowWidth) const
    {
        SidebarAuto s = *this;
        if (collapsed()) {
            s.userCollapsed = false;
            s.autoCollapsed = false;
            s.openedNarrow = isNarrow(windowWidth);
        } else if (openedNarrow) {
            s.openedNarrow = false;
            s.autoCollapsed = true;     // zählt wie von selbst: im breiten Fenster kommt sie zurück
        } else {
            s.userCollapsed = true;
        }
        return s;
    }

    /// Der Mensch zieht am Rand; `*this` ist der Stand beim Beginn des Zugs, `newWidth` die Breite bis zum Zeiger. Unter
    /// `kSnapWidth` klappt sie zu wie beim Klick, sonst gilt der Zug wie ausklappen.
    SidebarAuto dragged(int windowWidth, int newWidth) const
    {
        if (newWidth < kSnapWidth) return collapsed() ? *this : toggled(windowWidth);
        SidebarAuto s = *this;
        s.width = qBound(kMinWidth, newWidth, kMaxWidth);
        s.userCollapsed = false;
        s.autoCollapsed = false;
        s.openedNarrow = s.isNarrow(windowWidth);
        return s;
    }
};

} // namespace qtmux
