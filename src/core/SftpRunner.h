#pragma once

#include "Pty.h"

#include <QObject>
#include <QProcess>
#include <QStringList>
#include <QTimer>

#include <functional>

namespace qtmux {

/// Eine `sftp`-Verbindung im Hintergrund (QTMUX-171): ein Befehl nach dem anderen, je Befehl eine Antwort.
///
/// 🔑 **Sie fragt nie nach.** Angemeldet wird mit Schlüssel, Agent oder dem mitgegebenen Passwort, und das
/// genau einmal. Alles andere (unbekannter Rechnerschlüssel, Passphrase, Einmalkennwort) ist ein
/// Fehlschlag: Hier sitzt niemand, der die Frage sähe. Sie nimmt auch sonst nichts aus der Konfiguration des
/// Benutzers mit, was fragt, etwas hinterlässt oder ändert (`arguments`).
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
        QString program = QStringLiteral("sftp");
        QString ssh;                             ///< fragt damit nach, ob ein Zwischenrechner eingestellt ist (`ssh -G`); leer = nicht
        QStringList testServer;                  ///< nur für Tests: ersetzt das Ziel (`-D`, lokaler `sftp-server`)
    };
    /// `ok` heißt nur: Der Befehl lief zu Ende. Ob er gelang, sagt `sftp` nicht verlässlich; das prüft der Aufrufer
    /// am Ergebnis (nachsehen statt Fehlertexte deuten). Bei einem Fehlschlag bleibt `text` leer: Was vor der
    /// Anmeldung auf dem Terminal stand, ist fremd und gehört in keine Meldung.
    /// Warum es nicht ging, soweit es feststeht. `Rejected` nur, wenn ssh es sagt oder dieselbe Frage noch einmal kommt.
    enum class Why { None, Rejected, NeedsMore, OtherHost, NoSftp, Broken };
    struct Reply { bool ok = false; QString text; bool passwordSent = false; Why why = Why::None; };
    using Callback = std::function<void(const Reply &)>;

    explicit SftpRunner(QObject *parent = nullptr);
    ~SftpRunner() override;

    static QStringList arguments(const Options &o);
    static QStringList environment();
    /// Lassen sich Rechner und Benutzer übergeben, ohne dass `sftp` sie anders zerlegt?
    static bool isPlainTarget(const Options &o);

    /// Verbinden; `done` kommt genau einmal, auch wenn es nicht geht.
    void open(const Options &o, Callback done);
    bool isOpen() const { return m_open; }
    bool isBusy() const { return static_cast<bool>(m_done); }
    /// `line` ohne Zeilenende. `idleMs`: so lange darf nichts vorangehen, dann gilt die Verbindung als tot. Bei
    /// einer Übertragung zählt nur der Fortschritt selbst: `sftp` schreibt seine Zeile auch im Stillstand jede Sekunde neu.
    void run(const QString &line, Callback done, int idleMs = 20000);
    /// Bricht eine laufende Übertragung ab (Strg+C); die Verbindung bleibt.
    void interrupt();
    /// Beendet alles sofort. Ein wartender Aufrufer erfährt es.
    void kill();
    bool holdsPasswordForTest() const { return !m_password.isEmpty(); }

signals:
    void progress(int percent);

private:
    void onData(const QByteArray &data);
    void finish(const Reply &r);
    void giveUp(Why why);
    void answer();
    void launch(const Options &o);
    QByteArray lastLine() const { return m_buffer.mid(m_buffer.lastIndexOf('\n') + 1).trimmed().toLower(); }

    Pty m_pty;
    QTimer m_idle;
    QByteArray m_buffer;
    QByteArray m_verb;     // erstes Wort des laufenden Befehls
    QString m_password;
    Callback m_done;
    bool m_open = false;
    bool m_passwordSent = false;
    QByteArray m_question;  // die beantwortete Frage
    bool m_denied = false, m_noSftp = false;
    bool m_interrupted = false;
    int m_helperSeen = 0;
    qsizetype m_after = 0;  // ab hier steht im Puffer, was nach der Antwort kam
    QTimer m_answer;
    QProcess m_config;
    quint64 m_opening = 0;
    QString m_seen;        // zuletzt gemeldeter Stand der Übertragung
};

}  // namespace qtmux
