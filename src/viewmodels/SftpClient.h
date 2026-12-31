#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>
#include <qqmlintegration.h>

#include <functional>
#include <optional>

#include "Pty.h"
#include "SshQuestion.h"

namespace qtmux {

/// SFTP-Client für den Remote-Datei-Browser (QTMUX-7-Rest). Treibt den **System-
/// `sftp`-Client** interaktiv über den bestehenden PTY-Layer — kein libssh2/keine
/// Krypto-Abhängigkeit, konsistent mit dem System-`ssh`-Ansatz von SshBackend.
/// Auth (Key/Agent/known_hosts) „funktioniert einfach"; ein Passwort kann (z. B. aus
/// dem Vault) mitgegeben und automatisch an die Abfrage gesendet werden.
///
/// Steuerung: jeder Befehl wird ans PTY geschrieben, die Antwort bis zum nächsten
/// `sftp> `-Prompt gesammelt und ausgewertet. Verzeichnislisten werden aus `ls -la`
/// geparst (siehe parseListing — Gui-frei testbar).
class SftpClient : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool connected READ isConnected NOTIFY connectedChanged)
    Q_PROPERTY(bool busy READ isBusy NOTIFY busyChanged)
    Q_PROPERTY(QString currentPath READ currentPath NOTIFY currentPathChanged)
    Q_PROPERTY(QVariantList entries READ entries NOTIFY entriesChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    /// Die letzte Meldung ist die Warnung vor einem geänderten Hostschlüssel; die Oberfläche hebt sie hervor.
    Q_PROPERTY(bool keyAlarm READ keyAlarm NOTIFY keyAlarmChanged)
public:
    explicit SftpClient(QObject *parent = nullptr);
    ~SftpClient() override;

    bool isConnected() const { return m_connected; }
    bool isBusy() const { return m_busy; }
    QString currentPath() const { return m_currentPath; }
    QVariantList entries() const { return m_entries; }
    QString status() const { return m_status; }
    bool keyAlarm() const { return m_keyAlarm; }

    /// Baut die SFTP-Verbindung auf. `password` (optional) wird automatisch an die
    /// Passwortfrage des Ziels gesendet (leer = Key/Agent), nach denselben Regeln wie in einer SSH-Sitzung (`SshQuestion`): genau einmal, nur
    /// während der Anmeldung, nie über einen Zwischenrechner, nie unter Windows. Eintippen kann es hier niemand, darum endet jeder andere Fall mit einem Satz. Bei Erfolg folgt eine Auflistung
    /// des Heimatverzeichnisses.
    Q_INVOKABLE void connectTo(const QString &host, int port, const QString &user,
                               const QString &identity, const QString &password);
    /// Aktuelles Verzeichnis erneut auflisten.
    Q_INVOKABLE void refresh();
    /// In ein Unterverzeichnis wechseln (relativ zum aktuellen Pfad).
    Q_INVOKABLE void cd(const QString &name);
    /// Eine Ebene nach oben.
    Q_INVOKABLE void cdUp();
    /// Datei `name` (im aktuellen Verzeichnis) nach `localDir` herunterladen.
    Q_INVOKABLE void download(const QString &name, const QString &localDir);
    /// Lokale Datei `localPath` ins aktuelle Verzeichnis hochladen.
    Q_INVOKABLE void upload(const QString &localPath);
    /// Verbindung schließen/abbrechen.
    Q_INVOKABLE void close();

    /// Parst eine `ls -la`-Ausgabe (inkl. evtl. Echo-/Prompt-/Fehlerzeilen, die
    /// übersprungen werden) in eine Liste von {name, size, isDir, isLink}-Maps.
    /// Gui-frei und statisch → in tst_sftp ohne Server testbar.
    static QVariantList parseListing(const QString &output);
    /// Text aus fremder Ausgabe für eine Meldung: eine Zeile ohne Steuerzeichen, höchstens `most` Zeichen.
    static QString foreign(const QString &text, int most);

    bool passwordPending() const { return m_passwordPending; }
    bool holdsPassword() const { return !m_password.isEmpty(); }   // noch im Speicher?
    void setOptionsForTest(const QStringList &o) { m_options = o; }
    void setTerminalModeForTest(Pty::Mode m) { m_modeForTest = m; }
    /// Kein Programm starten: Was hinausginge, bekommt `out`; was ankommt, gibt der Test mit `receiveForTest` vor.
    void setWireForTest(std::function<void(const QByteArray &)> out) { m_wire = std::move(out); }
    void receiveForTest(const QByteArray &data) { onData(data); }

signals:
    void connectedChanged();
    void busyChanged();
    void currentPathChanged();
    void entriesChanged();
    void statusChanged();
    void keyAlarmChanged();
    /// Verbindungs-/Befehlsfehler (Text für die UI).
    void error(const QString &message);
    /// Ergebnis eines Down-/Uploads.
    void transferFinished(bool ok, const QString &message);

private:
    enum class Cmd { None, Connect, Pwd, List, Cd, Download, Upload };

    void onData(const QByteArray &data);
    void send(const QByteArray &data);
    void onFinished(int exitCode);
    void onLoginQuestion();                             // fragt ssh nach einem Passwort?
    Pty::Mode terminalMode() const;
    QString keyHost() const;
    QString unknownKeyText() const;
    QString changedKeyText() const;
    void setKeyAlarm(bool on);
    void watchForOtherQuestion();
    void dropPassword();
    void fail(const QString &message);                  // Verbindung aufgeben und sagen, warum
    void startCommand(Cmd c, const QByteArray &line);   // Befehl senden (leer = nur warten)
    void handlePrompt();                                // sftp>-Prompt erreicht → auswerten
    void setBusy(bool b);
    void setStatus(const QString &s);
    static QString remoteJoin(const QString &base, const QString &name);

    Pty m_pty;
    QByteArray m_buf;          // Ausgabe seit Befehlsbeginn, gekappt
    qint64 m_received = 0;     // alles, was je ankam, in Bytes
    Cmd m_cmd = Cmd::None;
    QString m_currentPath;
    QString m_pendingPath;     // Ziel-/Hilfspfad des laufenden Befehls
    QVariantList m_entries;
    QString m_status;
    QString m_password;
    bool m_passwordPending = false;
    bool m_passwordSent = false;
    enum class TargetState { NotAsked, Asking, Known, Unknown };
    TargetState m_targetState = TargetState::NotAsked;
    sshquestion::Target m_target;
    QStringList m_targetArgs;  // für `ssh -G`
    QStringList m_options;
    std::optional<Pty::Mode> m_modeForTest;
    std::function<void(const QByteArray &)> m_wire;   // nur im Test gesetzt
    sshquestion::HostKeys m_hostKeys;
    QString m_host;
    int m_attempt = 0;         // Antworten und Fristen eines früheren Versuchs zählen nicht
    bool m_closing = false;
    bool m_keyAlarm = false;
    bool m_connected = false;
    bool m_busy = false;
};

} // namespace qtmux
