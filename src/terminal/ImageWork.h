#pragma once

#include <QObject>
#include <QTimer>

#include <functional>
#include <memory>

namespace qtmux {

/// Bildarbeit neben dem Oberflächen-Thread (QTMUX-171), ein Auftrag zur Zeit je `ImageWork`.
///
/// 🔑 Getrennte Vorräte für die ganze App, alle nicht der gemeinsame von Qt (auf den wartet die
/// Anwendung beim Beenden ohne Grenze): zwei Fäden für die Vorschau, einer fürs Ablegen, einer für Bilder aus der Ausgabe eines Programms. Eine Vorschau, die an
/// einem toten Netzlaufwerk hängt, hält so kein Einfügen auf.
///
/// Ein hängender Auftrag lässt sich nicht beenden. Nach seiner Frist gilt er als überfällig: Der Auftraggeber
/// ist wieder frei, der Faden bleibt belegt. Sind alle Fäden so belegt, lehnt `start` sofort ab, statt
/// einzureihen.
class ImageWork : public QObject {
    Q_OBJECT
public:
    enum class Lane { Preview, Store, Output };
    static constexpr Lane kLanes[] = {Lane::Preview, Lane::Store, Lane::Output};
    static constexpr int threads(Lane lane) { return lane == Lane::Preview ? 2 : 1; }
    /// Beim Beenden wartet die App höchstens so lange auf laufende Aufträge. Eine Vorschau oder ein Bild aus der Ausgabe braucht dann niemand mehr. Auf
    /// das Ablegen wartet sie bis zu dessen Frist: Der Mensch hat es eben ausgelöst, und nach dem Ende könnte ihm
    /// niemand mehr sagen, dass nichts daraus wurde. Gewöhnlich ist das eine viertel Sekunde.
    static constexpr int quitWaitMs(Lane lane) { return lane == Lane::Store ? 20000 : 300; }

    using Report = std::function<void()>;    ///< läuft danach im Oberflächen-Thread
    using Job = std::function<Report()>;     ///< läuft im Hintergrund

    explicit ImageWork(Lane lane, QObject *parent = nullptr);
    ~ImageWork() override;

    /// Falsch: Es läuft schon einer, oder alle Fäden hängen. Sonst folgt genau eines: der Bericht des Auftrags oder
    /// `timedOut`. Die Frist zählt ab Beginn der Arbeit; wartet er so lange auf einen Faden, ist das auch eine, und er
    /// beginnt dann nicht mehr.
    /// `keep` falsch: Beim Beenden wartet niemand darauf, das Ergebnis wäre dann nutzlos.
    bool start(Job job, int limitMs, bool keep = true);
    bool isBusy() const { return m_current != nullptr; }
    static bool allStuck(Lane lane);
    /// Als Letztes in `main`, wenn alles gesichert und abgebaut ist: Arbeitet noch ein Faden, endet der Prozess hier
    /// sofort, ohne die statischen Objekte abzubauen. 🔑 Sonst greift der Faden auf Teile von Qt zu, die gerade
    /// verschwinden (gemessen: 7 Abstürze bei 200 Mal Beenden mit rechnendem Faden).
    static void leaveIfRunning(int exitCode);

signals:
    void timedOut();

private:
    struct Ticket;
    void finish(const std::shared_ptr<Ticket> &t, const Report &report);

    Lane m_lane;
    QTimer m_timer;
    std::shared_ptr<Ticket> m_current;
};

}  // namespace qtmux
