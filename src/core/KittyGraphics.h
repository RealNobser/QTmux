#pragma once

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

/// Eine Übertragung, dekodiert, über alle Stücke.
inline constexpr qsizetype kMaxTransferBytes = 16 * 1024 * 1024;
inline constexpr qsizetype kMaxControlBytes = 1024;
inline constexpr int kMaxSide = 8192;
inline constexpr qint64 kMaxPixels = 32 * 1000 * 1000;
/// So lange darf zwischen zwei Stücken nichts kommen; dann verfällt, was gesammelt ist.
inline constexpr qint64 kMaxPauseMs = 10000;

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
class Receiver {
public:
    /// `nowMs` ist eine laufende Uhr. Liefert etwas, wenn damit ein Befehl fertig ist. Folgen, die nicht mit `G` beginnen, übergeht es.
    std::optional<Transfer> feed(QByteArrayView piece, bool initial, bool final, qint64 nowMs);
    /// Verwirft eine Übertragung, auf deren nächstes Stück niemand mehr wartet.
    void expire(qint64 nowMs);
    void reset();
    qsizetype heldBytes() const { return m_data.capacity(); }

private:
    void take(QByteArrayView payload);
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
    qint64 m_last = 0;
};

/// Ein geprüftes Bild, bereit zum Dekodieren: PNG-Bytes oder Punkte in genau der richtigen Menge.
struct Image { Error error = Error::None; bool png = false; int bytesPerPixel = 0; QSize size; QByteArray data; };
/// Prüft Maße, Länge und Speicherbedarf und entpackt, alles vor dem Dekodieren.
Image prepare(const Transfer &t);

/// Antwort an das Programm, leer, wenn keine gewünscht ist oder es keine Kennung nannte.
QByteArray reply(const Command &c, Error e);

}  // namespace qtmux::kitty
