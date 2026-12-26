#include "SshBackend.h"

namespace qtmux {

SshBackend::SshBackend(QObject *parent) : PtyBackend(parent) {}

bool SshBackend::start(int cols, int rows) {
    QStringList args;
    if (m_port != 22 && m_port > 0) args << QStringLiteral("-p") << QString::number(m_port);
    if (!m_identity.isEmpty()) args << QStringLiteral("-i") << m_identity;
    // Pseudo-Terminal erzwingen (wir laufen ohnehin in einem PTY) für interaktive Shells.
    // `--`: Rechner und Benutzer können aus einer fremden Datei stammen (gespeicherte Sicht, QTMUX-210). Beginnt der Text
    // mit `-`, läse ssh ihn sonst als Option, und manche davon starten ein Programm.
    args << QStringLiteral("-t") << QStringLiteral("--") << target();

    setProgram(QStringLiteral("ssh"));
    setArguments(args);
    return PtyBackend::start(cols, rows);
}

} // namespace qtmux
