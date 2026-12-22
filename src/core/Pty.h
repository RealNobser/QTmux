#pragma once

#include <QObject>
#include <QByteArray>
#include <QString>
#include <QStringList>

namespace qtmux {

/// Plattformneutrale Pseudo-Terminal-Abstraktion.
///
/// Implementierungen pro Plattform (per Praeprozessor ausgewaehlt):
///   - Unix (macOS/Linux): forkpty()  -> UnixPty.cpp
///   - Windows:            ConPTY      -> WindowsPty.cpp
///
/// Bewusst dependency-frei gehalten (kein ptyqt): ptyqt setzt auf das in Qt6
/// entfernte QProcess::setupChildProcess() und ist nicht Qt6-kompatibel.
class Pty : public QObject {
    Q_OBJECT
public:
    explicit Pty(QObject *parent = nullptr);
    ~Pty() override;

    /// Startet `program` mit `args` in einem PTY der Groesse cols x rows.
    /// `env` ergaenzt/ueberschreibt Umgebungsvariablen (Form: "KEY=VALUE").
    /// `workingDir` ist das Startverzeichnis (leer = vom Elternprozess erben).
    /// `argv0` ueberschreibt — wenn nicht leer — den an den Kindprozess
    /// uebergebenen Namen (argv[0]), waehrend `program` weiterhin der zu
    /// suchende/auszufuehrende Pfad bleibt. Genutzt fuer Login-Shells
    /// (argv[0] mit fuehrendem '-', wie login(1)/Terminal.app). Nur Unix;
    /// auf Windows ignoriert (ConPTY kennt kein argv[0]-Login-Konzept).
    bool start(const QString &program, const QStringList &args,
               int cols, int rows, const QStringList &env = {},
               const QString &workingDir = {}, const QString &argv0 = {});

    /// Schreibt `data` Richtung Kindprozess. Der PTY-Master ist nicht-blockierend und
    /// nimmt pro ::write() nur den Platz im Kernel-Puffer (~1 KB) auf — der Rest wird
    /// daher gepuffert und ueber einen Write-Notifier nachgeliefert (QTMUX-28; frueher
    /// ging alles ueber den Puffer hinaus still verloren). Rueckgabe: die uebernommenen
    /// Bytes (== data.size(), da vollstaendig gepuffert) bzw. -1, wenn kein PTY laeuft.
    qint64 write(const QByteArray &data);
    void resize(int cols, int rows);
    void terminate();

    bool isRunning() const { return m_running; }
    qint64 pid() const { return m_pid; }
    QString lastError() const { return m_lastError; }

    /// Aktuelles Arbeitsverzeichnis des Kindprozesses (leer, wenn nicht ermittelbar).
    QString currentWorkingDirectory() const;

    /// Vordergrund-Prozessgruppe des Terminals — wer haelt es gerade? Gleich `pid()`
    /// heisst: die Shell selbst wartet am Prompt; jede andere Gruppe ist ein von ihr
    /// gestartetes Programm (QTMUX-166). -1, wenn nicht ermittelbar. Unix: tcgetpgrp am
    /// Master. Windows: immer -1, ConPTY kennt keine Vordergrund-Gruppe.
    qint64 foregroundProcessGroup() const;
    /// Liest das Programm zeilenweise über den Kern (kein eigener Zeileneditor), wie viele Bytes nimmt der
    /// je Zeile an? Was darüber ist, verwirft er still. 0 = Programm liest selbst, oder nicht messbar.
    int lineLimit() const;
    /// Verbirgt das Terminal gerade, was getippt wird, wie bei einer Passwortabfrage? Unix: Das
    /// Terminal liest zeilenweise, aber ohne Echo (ICANON ohne ECHO; so arbeiten sudo, ssh, getpass
    /// und `read -s`). „Kein Echo“ allein genügt nicht: Eine Shell am Prompt schaltet es ebenfalls
    /// ab und zeichnet selbst, dann aber zeichenweise. Falsch, wenn nicht messbar: Windows (ConPTY
    /// gibt den Modus nicht heraus), eine Abfrage auf einem anderen Rechner (die lokale Seite von ssh
    /// steht dann zeichenweise) und Programme, die ihre Abfrage selbst zeichnen.
    bool hidesInput() const;
    /// Lebt die Prozessgruppe noch? Angehalten (Strg-Z) zaehlt als lebend.
    /// Windows: immer false.
    static bool processGroupAlive(qint64 pgid);
    /// Kurzname des Prozesses (`zsh`, `node`); leer, wenn nicht ermittelbar (Windows).
    static QString processName(qint64 pid);
    /// Läuft in der Prozessgruppe `pgid` außer ihrem Führer noch ein Nachfahre von ihm? Dann liest
    /// womöglich der: Ohne Auftragssteuerung (`set +m`) startet eine Shell Programme in ihrer eigenen
    /// Gruppe. Windows: immer false.
    static bool processGroupHasOthers(qint64 pgid);

    /// App-Quit-Modus: terminate() beendet dann synchron + nicht-blockierend
    /// (SIGKILL an den ganzen Baum, KEIN waitpid — der Prozess endet ohnehin und
    /// das OS reapt die Zombies). So sterben auch HUP-ignorierende Nachfahren
    /// garantiert VOR dem Prozess-Exit. Im Normalbetrieb (false) reapt terminate()
    /// asynchron, um den GUI-Thread nie zu blockieren. Vor shutdownAll() setzen.
    static void setQuitting(bool on) { s_quitting = on; }
    static bool quitting() { return s_quitting; }

signals:
    void readyRead(const QByteArray &data);
    /// Prozess wurde beendet (exitCode, ob normal beendet).
    void finished(int exitCode);

private:
    void onMasterReadable();
    /// Schreibt so viel wie moeglich aus dem Ausgangspuffer und (de)aktiviert den
    /// Write-Notifier entsprechend. Auf Windows ein No-Op (WriteFile schreibt voll).
    void flushPendingWrites();

    struct Private;            // plattformspezifische Felder
    Private *d = nullptr;

    bool m_running = false;
    qint64 m_pid = 0;
    QString m_lastError;

    static bool s_quitting;   // App-Quit: synchroner, nicht-blockierender terminate()
};

} // namespace qtmux
