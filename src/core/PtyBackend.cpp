#include "PtyBackend.h"
#include "AgentPresence.h"

#include <QProcessEnvironment>
#include <QProcess>
#include <QDir>
#include <QFileInfo>

#include <algorithm>

namespace qtmux {

// Plattformneutrale Definition des statischen Pty-Flags (UnixPty.cpp/WindowsPty.cpp
// werden je nur auf einer Plattform gebaut, PtyBackend.cpp überall).
bool Pty::s_quitting = false;

PtyBackend::PtyBackend(QObject *parent)
    : ITerminalBackend(parent), m_pty(std::make_unique<Pty>()) {
    adoptPty();
}

PtyBackend::~PtyBackend() {
    // Das Pty meldet beim Zerstören sein Ende. Dann darf kein Ersatzprogramm mehr
    // gefragt werden (die Sitzung dahinter wird gerade abgebaut), und das Pty muss
    // fort sein, bevor die übrigen Mitglieder es sind.
    m_terminating = true;
    m_respawn = nullptr;
    m_pty.reset();
}

void PtyBackend::adoptPty() {
    connect(m_pty.get(), &Pty::readyRead, this, &PtyBackend::dataReceived);
    connect(m_pty.get(), &Pty::finished, this, [this](int) { onPtyFinished(); });
}

void PtyBackend::onPtyFinished() {
    if (m_respawn && !m_terminating && !Pty::quitting()) {
        const QString next = m_respawn();
        if (!next.trimmed().isEmpty()) {
            // Das alte Pty meldet gerade sein Ende: nicht aus dem eigenen Signal heraus
            // zerstören, sondern abhängen und später löschen.
            Pty *old = m_pty.release();
            old->disconnect(this);
            old->deleteLater();
            m_pty = std::make_unique<Pty>();
            adoptPty();
            m_program = next.trimmed();
            m_args.clear();
            if (start(m_cols, m_rows)) return;
            // Der Start des Ersatzprogramms ist gescheitert: schließen wie sonst auch.
        }
    }
    setState(BackendState::Closed);
}

QString PtyBackend::defaultShell() {
    const QString shell = QProcessEnvironment::systemEnvironment().value(QStringLiteral("SHELL"));
    if (!shell.isEmpty()) return shell;
#if defined(Q_OS_WIN)
    return QStringLiteral("powershell.exe");
#elif defined(Q_OS_MACOS)
    return QStringLiteral("/bin/zsh");
#else
    return QStringLiteral("/bin/bash");
#endif
}

bool PtyBackend::start(int cols, int rows) {
    QString program = m_program.isEmpty() ? defaultShell() : m_program;
    QStringList args = m_args;

    // Wurden keine Argumente separat gesetzt, darf das Programm eine vollständige
    // Kommandozeile sein (z. B. die Clink-Shell `cmd.exe /k "<clink.bat>" inject
    // --quiet`, QTMUX-25). QProcess::splitCommand respektiert Anführungszeichen, so
    // bleiben Pfade mit Leerzeichen zusammen; ein einfacher Programmname/-pfad ergibt
    // genau ein Token und verhält sich unverändert. SshBackend setzt m_args explizit
    // und ist davon nicht betroffen.
    if (args.isEmpty()) {
        const QStringList parts = QProcess::splitCommand(program);
        if (parts.size() > 1) {
            program = parts.first();
            args = parts.mid(1);
        }
    }

    // Terminal-Typ setzen, damit Programme Farben/Capabilities erkennen.
    QStringList env = m_env;
    env << QStringLiteral("TERM=xterm-256color");

    // Leeres Startverzeichnis => Home-Verzeichnis des Nutzers.
    const QString workingDir = m_workingDir.isEmpty() ? QDir::homePath() : m_workingDir;

    // Login-Shell-Markierung: argv[0] mit fuehrendem '-' (wie login(1)/Terminal.app),
    // damit zsh/bash ihre Login-Startupdateien laden (~/.zprofile, /etc/zprofile →
    // path_helper/Homebrew-PATH, ~/.bash_profile …). Sonst startet die Shell als
    // Nicht-Login-Shell und erbt nur die magere GUI-Umgebung (PATH unvollstaendig).
    // Nur fuer eine echte Shell ohne eigene Argumente; eine zerlegte Kommandozeile
    // (z. B. Clink) oder explizite Args sollen unveraendert exec't werden.
    QString argv0;
    if (m_loginShell && args.isEmpty())
        argv0 = QStringLiteral("-") + QFileInfo(program).fileName();

    // Ein Wort ohne `-` ist ein Skript oder der Wert eines Schalters, ein kurzer Schalter mit `c` ein Kommando.
    // Ein langer mit `=` kann eines tragen (`fish --command=…`): im Zweifel keine reine Shell.
    m_plainShell = isShellProcessName(QFileInfo(program).fileName())
                   && std::none_of(args.cbegin(), args.cend(), [](const QString &a) {
                          return !a.startsWith(QLatin1Char('-')) || a.contains(a.startsWith(QLatin1String("--")) ? QLatin1Char('=') : QLatin1Char('c'));
                      });

    const QString name = QFileInfo(program).fileName();
    m_ssh = name == u"ssh" || name.compare(u"ssh.exe", Qt::CaseInsensitive) == 0;

    m_cols = cols;
    m_rows = rows;
    setState(BackendState::Starting);
    if (!m_pty->start(program, args, cols, rows, env, workingDir, argv0)) {
        setState(BackendState::Error);
        return false;
    }
    setState(BackendState::Running);
    return true;
}

void PtyBackend::write(const QByteArray &data) { m_pty->write(data); }
void PtyBackend::resize(int cols, int rows) {
    m_cols = cols;
    m_rows = rows;
    m_pty->resize(cols, rows);
}
void PtyBackend::terminate() {
    m_terminating = true;   // ein gewolltes Ende startet kein Ersatzprogramm
    m_pty->terminate();
}

} // namespace qtmux
