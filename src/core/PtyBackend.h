#pragma once

#include "ITerminalBackend.h"
#include "Pty.h"
#include <QString>
#include <QStringList>
#include <functional>
#include <memory>

namespace qtmux {

/// Backend für lokale Shells und CLI-Agenten (Claude Code, Codex, …) über ein PTY.
class PtyBackend : public ITerminalBackend {
    Q_OBJECT
public:
    explicit PtyBackend(QObject *parent = nullptr);
    ~PtyBackend() override;

    /// Standard-Login-Shell des Nutzers ($SHELL bzw. plattform-Fallback).
    static QString defaultShell();

    void setProgram(const QString &program) { m_program = program; }
    void setArguments(const QStringList &args) { m_args = args; }
    void setExtraEnv(const QStringList &env) { m_env = env; }
    /// Startverzeichnis (leer = Home-Verzeichnis des Nutzers).
    void setWorkingDirectory(const QString &dir) { m_workingDir = dir; }
    /// Als Login-Shell starten (Unix): argv[0] mit fuehrendem '-', damit zsh/bash
    /// ihre Login-Startupdateien laden (~/.zprofile, /etc/zprofile → path_helper/
    /// Homebrew-PATH, ~/.bash_profile …). Nur fuer interaktive Default-Shells ohne
    /// eigene Argumente sinnvoll; greift daher nur, wenn keine Args vorliegen.
    void setLoginShell(bool on) { m_loginShell = on; }

    bool start(int cols, int rows) override;
    void write(const QByteArray &data) override;
    void resize(int cols, int rows) override;
    void terminate() override;
    QString currentWorkingDirectory() const override { return m_pty->currentWorkingDirectory(); }
    qint64 processId() const override { return m_pty->pid(); }
    /// Vordergrund-Prozessgruppe des PTY (Pty::foregroundProcessGroup). Bewusst KEINE
    /// virtuelle Methode in ITerminalBackend: die gehoert zum Plugin-SDK.
    qint64 foregroundProcessGroup() const { return m_pty->foregroundProcessGroup(); }

    /// Wurde eine Shell ohne eigene Aufgabe gestartet (`zsh`, `bash -l`, nicht `bash bauen.sh` oder `sh -c …`)?
    bool startedPlainShell() const { return m_plainShell; }

    /// Ist das gestartete Programm ssh selbst? Dann gilt, was es vor der Anmeldung fragt, auch ohne `SshBackend`.
    bool startedSsh() const { return m_ssh; }

    bool hidesInput() const { return m_pty->hidesInput(); }
    Pty::Mode terminalMode() const { return m_pty->mode(); }

    /// Ersatzprogramm nach dem Ende (QTMUX-166): Endet das Programm von selbst, wird
    /// `next` gefragt. Liefert es eine Zeile, startet das Backend sie im selben
    /// Verzeichnis und mit derselben Umgebung und bleibt „Running“ — sonst schließt es
    /// wie immer. Nie nach `terminate()` und nie beim Beenden der Anwendung. Gebraucht
    /// für einen Agenten, der das PROGRAMM der Sitzung ist und dessen Fortsetzen
    /// scheitert: Ohne das endete das Programm und mit ihm der ganze Pane.
    void setRespawn(std::function<QString()> next) { m_respawn = std::move(next); }

private:
    void adoptPty();
    void onPtyFinished();

    // Als Zeiger, damit ein Ersatzprogramm ein FRISCHES Pty bekommt: Ein beendetes
    // Pty ein zweites Mal zu starten, ist auf keiner Plattform ein erprobter Weg.
    std::unique_ptr<Pty> m_pty;
    std::function<QString()> m_respawn;
    bool m_terminating = false;
    int m_cols = 80;
    int m_rows = 24;
    QString m_program;
    QStringList m_args;
    QStringList m_env;
    QString m_workingDir;   // leer => Home (siehe start())
    bool m_loginShell = false;
    bool m_plainShell = false;
    bool m_ssh = false;
};

} // namespace qtmux
