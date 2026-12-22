#pragma once

#include "ImageStore.h"

#include <QByteArray>
#include <QByteArrayView>
#include <QSize>

#include <optional>

/// Kittys Grafik-Protokoll empfangen (QTMUX-171): `ESC _ G <Schlüssel=Wert,…> ; <Base64> ESC \\`. Rein und ohne Bildschirm:
/// Bytes hinein, geprüfte Übertragungen heraus. Noch ruft es niemand.
///
/// 🔑 Alles hier stammt aus der Ausgabe eines Programms, womöglich auf einem anderen Rechner. Darum:
///  - Nur direkte Daten (`t=d`). Dateien, temporäre Dateien und gemeinsamer Speicher lehnt es ab, auch lokal: Sonst bestimmte
///    das Programm, welche Datei QTmux liest oder löscht.
///  - Jede Menge hat eine Grenze, geprüft vor dem Speichern. Darüber wird verworfen, nicht gesammelt.
///  - Eine Antwort trägt nur Zahlen, die QTmux gelesen hat, und feste Wörter, nie Text des Programms.
namespace qtmux::kitty {

/// Auflagen für den, der es an ein Terminal hängt:
///  - `expire` per Zeitgeber rufen, solange `isOpen()`; von selbst verfällt nichts.
///  - Vor jeder Antwort `mayReply` fragen: Liest das Programm seine Eingabe nicht, stauen sie sich sonst ohne Ende.
///  - `prepare` nur im eigenen Vorrat (`ImageWork::Lane::Output`, ein Faden): So ist in der ganzen App höchstens ein Bild zugleich in
///    Arbeit, mit höchstens 16 MiB Eingabe und 64 MiB Punkten.

/// Eine Übertragung über alle Stücke, gemessen nach Base64, vor dem Entpacken.
inline constexpr qsizetype kMaxTransferBytes = 16 * 1024 * 1024;
/// So viel sammeln alle Sitzungen zusammen höchstens; darüber scheitert die, die mehr will.
inline constexpr qint64 kMaxHeldInApp = 64 * 1024 * 1024;
/// Ausstehende Bytes an ein Programm, ab denen QTmux ihm nicht mehr antwortet.
inline constexpr qint64 kMaxPendingReplies = 4096;
inline constexpr qsizetype kMaxControlBytes = 1024;
inline constexpr int kMaxSide = 8192;
/// Was der Bildspeicher einer Sitzung nicht nähme, wird gar nicht erst entpackt.
inline constexpr qint64 kMaxPixels = ImageStore::kMaxBytes / 4;
/// So lange dürfen Nutzdaten ausbleiben, und so lange darf eine Übertragung im Ganzen dauern; dann verfällt sie.
inline constexpr qint64 kMaxPauseMs = 10000;
inline constexpr qint64 kMaxTransferMs = 10 * 60 * 1000;

enum class Action { Transmit, TransmitAndShow, Show, Delete, Query };
enum class Error { None, Invalid, NotSupported, TooBig, Incomplete };

/// Ein Befehl; unbekannte Schlüssel sind übergangen.
struct Command {
    Action action = Action::Transmit;
    int format = 32;          ///< f: 24 (RGB), 32 (RGBA), 100 (PNG)
    bool packed = false;      ///< o=z
    bool more = false;        ///< m=1: es folgen Stücke
    int quiet = 0;            ///< q: 1 = keine Erfolgsmeldung, 2 = gar keine
    quint32 width = 0, height = 0;             ///< s, v (nur Rohdaten)
    quint32 id = 0, number = 0, placement = 0; ///< i, I, p
    quint32 cols = 0, rows = 0;                ///< c, r
    quint32 cropX = 0, cropY = 0, cropWidth = 0, cropHeight = 0;   ///< x, y, w, h
    bool keepCursor = false;  ///< C=1
    bool placeholders = false;///< U=1: das Programm schreibt die Platzhalter selbst
    qint32 z = 0;
    char deleteWhat = 'a';    ///< d
    bool continuation = false;///< nur m und q: ein weiteres Stück
};

struct Parsed { Command command; Error error = Error::None; };
/// Der Teil zwischen `G` und `;`. Auch bei einem Fehler stehen `id`, `number` und `quiet` drin, soweit lesbar: Für die Antwort.
Parsed parseControl(QByteArrayView control);

/// Eine vollständige Übertragung oder ein Befehl ohne Daten.
struct Transfer { Command command; QByteArray data; Error error = Error::None; };

/// Setzt Stücke zusammen, wie libvterm sie meldet (`initial`, `final`), und mehrere Folgen mit `m=1` zu einer Übertragung.
///
/// Bricht ein Programm eine Folge ab (CAN, ESC), meldet libvterm kein Ende; man sieht es erst am Anfang der nächsten. Die
/// Übertragung, zu der sie gehörte, ist damit verloren.
class Receiver {
public:
    Receiver() = default;
    ~Receiver() { reset(); }
    Receiver(const Receiver &) = delete;
    Receiver &operator=(const Receiver &) = delete;
    /// `nowMs` ist eine laufende Uhr. Liefert etwas, wenn damit ein Befehl fertig ist. Folgen, die nicht mit `G` beginnen, übergeht es.
    std::optional<Transfer> feed(QByteArrayView piece, bool initial, bool final, qint64 nowMs);
    /// Verwirft eine Übertragung, auf deren nächstes Stück niemand mehr wartet.
    void expire(qint64 nowMs);
    void reset();
    bool isOpen() const { return m_open; }
    qint64 heldBytes() const { return m_held; }
    static qint64 heldInApp();

private:
    void take(QByteArrayView payload);
    bool room(qsizetype bytes);
    void dropData();
    void advance(qint64 nowMs);
    std::optional<Transfer> finishSequence();

    // laufende Folge
    enum class Part { None, Control, Payload, Ignored } m_part = Part::None;
    QByteArray m_control;
    // laufende Übertragung
    bool m_open = false;
    Command m_command;
    Error m_error = Error::None;
    QByteArray m_data;
    quint32 m_bits = 0;      // angefangene Base64-Gruppe
    int m_sextets = 0;
    bool m_padded = false;
    qint64 m_held = 0;       // vorgehaltener Platz, zählt in der ganzen App
    // Vergangene Zeit statt Zeitpunkten: Geht die Uhr zurück, zählt das als null.
    qint64 m_now = 0, m_pauseMs = 0, m_totalMs = 0;
};

/// Ein geprüftes Bild, bereit zum Dekodieren: PNG-Bytes oder Punkte in genau der richtigen Menge.
struct Image { Error error = Error::None; bool png = false; int bytesPerPixel = 0; QSize size; QByteArray data; };
/// Prüft Maße, Länge und Speicherbedarf und entpackt, alles vor dem Dekodieren.
Image prepare(const Transfer &t);

/// Antwort an das Programm, leer, wenn keine gewünscht ist oder es keine Kennung nannte.
QByteArray reply(const Command &c, Error e);
/// Darf sie hinaus, wenn dort schon `pending` Bytes warten? Sonst entfällt sie, sie wird nicht aufgehoben.
inline bool mayReply(const QByteArray &r, qint64 pending) { return !r.isEmpty() && pending + r.size() <= kMaxPendingReplies; }

}  // namespace qtmux::kitty
