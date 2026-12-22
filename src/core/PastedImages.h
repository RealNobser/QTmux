#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>

namespace qtmux::pastedimages {

// Bilder aus der Zwischenablage als Datei ablegen, damit ihr Pfad in die Eingabezeile kann
// (QTMUX-171). Gui-frei: Das Bild kommt schon als PNG an.
//
// Der Ordner gehört QTmux (`<Profildaten>/pasted-images`, nur für den Benutzer lesbar). Aufgeräumt wird
// nur darin und nur, was QTmux selbst so benannt hat. Den Zeitpunkt nimmt es aus dem Namen, nicht aus
// dem Dateisystem: Ein Backup oder Kopieren setzt die Zeiten neu.

inline constexpr int kKeepDays = 7;
inline constexpr int kMaxFiles = 100;
inline constexpr qint64 kMaxTotalBytes = 256 * 1024 * 1024;
inline constexpr qint64 kMaxImageBytes = 32 * 1024 * 1024;

/// Ordner des laufenden Profils (`AppDataLocation`).
QString folder();

/// „qtmux-20261222-134512-a1b2c3.png“: nichts Fremdes darin, ohne Anführungszeichen einfügbar.
QString fileName(const QDateTime &when, quint32 random);
/// Zeitpunkt aus einem solchen Namen; ungültig bei jedem anderen.
QDateTime timeOf(const QString &fileName);

struct Entry {
    QString name;
    qint64 size = 0;
};
/// Welche davon weg müssen: eigene Namen (auch mit `.part`, dem Rest eines Abbruchs), zu alt oder überzählig, die ältesten zuerst. `keep` nie.
QStringList expired(const QList<Entry> &files, const QDateTime &now, const QString &keep, int partSeconds = 86400);

struct Result {
    QString path;
    QString error;   ///< Satz für den Menschen; dann ist nichts abgelegt
    bool ok() const { return error.isEmpty(); }
};
/// Legt das Bild ab und räumt danach auf. Der Ordner muss ein echtes Verzeichnis sein, kein Link.
Result store(const QString &dir, const QByteArray &png, const QDateTime &now = QDateTime::currentDateTime());

/// Löscht eigene Bilder, die älter als `kKeepDays` sind, dann die ältesten, bis Zahl und Größe passen.
/// `keep` bleibt immer. Links, Ordner und fremde Namen fasst es nie an. Liefert, wie viele es waren.
int cleanUp(const QString &dir, const QDateTime &now = QDateTime::currentDateTime(), const QString &keep = {});

}  // namespace qtmux::pastedimages
