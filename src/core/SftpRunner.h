#pragma once

#include "Pty.h"

#include <QObject>
#include <QStringList>
#include <QTimer>

#include <functional>

namespace qtmux {

/// Eine `sftp`-Verbindung im Hintergrund (QTMUX-171): ein Befehl nach dem anderen, je Befehl eine Antwort.
///
/// 🔑 **Sie fragt nie nach.** Angemeldet wird mit Schlüssel, Agent oder dem mitgegebenen Passwort, und das
/// genau einmal. Alles andere (unbekannter Rechnerschlüssel, Passphrase, Einmalkennwort) ist ein
/// Fehlschlag: Hier sitzt niemand, der die Frage sähe.
///
/// Das SFTP-Fenster (`SftpClient`) bleibt eigenständig: Dort sitzt jemand, und es nimmt einen neuen
/// Rechnerschlüssel beim ersten Mal an.
class SftpRunner : public QObject {
    Q_OBJECT
public:
    struct Options {
        QString host;
        int port = 22;
        QString user;
        QString identity;
        QString password;
        QString localDir;                        ///< hier liegen die lokalen Dateien; Befehle nennen nur Namen darin
        QString program = QStringLiteral("sftp");
        QStringList testServer;                  ///< nur für Tests: ersetzt das Ziel (`-D`, lokaler `sftp-server`)
    };
    /// `ok` heißt nur: Der Befehl lief zu Ende. Ob er gelang, sagt `sftp` nicht verlässlich; das prüft der Aufrufer
    /// am Ergebnis (nachsehen statt Fehlertexte deuten).
    struct Reply { bool ok = false; QString text; };
    using Callback = std::function<void(const Reply &)>;

    explicit SftpRunner(QObject *parent = nullptr);
    ~SftpRunner() override;

    static QStringList arguments(const Options &o);

    /// Verbinden; `done` kommt genau einmal, auch wenn es nicht geht. `text` nennt dann den Grund, wie ssh ihn schreibt.
    void open(const Options &o, Callback done);
    bool isOpen() const { return m_open; }
    bool isBusy() const { return static_cast<bool>(m_done); }
    /// `line` ohne Zeilenende. `idleMs`: so lange darf nichts kommen, dann gilt die Verbindung als tot.
    void run(const QString &line, Callback done, int idleMs = 20000);
    /// Bricht eine laufende Übertragung ab (Strg+C); die Verbindung bleibt.
    void interrupt();
    /// Beendet alles sofort. Ein wartender Aufrufer erfährt es.
    void kill();

signals:
    void progress(int percent);

private:
    void onData(const QByteArray &data);
    void finish(const Reply &r);

    Pty m_pty;
    QTimer m_idle;
    QByteArray m_buffer;
    QByteArray m_verb;     // erstes Wort des laufenden Befehls
    QString m_password;
    Callback m_done;
    bool m_open = false;
};

}  // namespace qtmux
