#include "SshBackend.h"

namespace qtmux {

SshBackend::SshBackend(QObject *parent) : PtyBackend(parent) {}

QStringList SshBackend::targetArguments() const {
    QStringList args = m_options;
    if (m_port != 22 && m_port > 0) args << QStringLiteral("-p") << QString::number(m_port);
    if (!m_identity.isEmpty()) args << QStringLiteral("-i") << m_identity;
    // `--`: Rechner und Benutzer können aus einer fremden Datei stammen (gespeicherte Sicht, QTMUX-210). Beginnt der Text
    // mit `-`, läse ssh ihn sonst als Option, und manche davon starten ein Programm.
    return args << QStringLiteral("--") << target();
}

bool SshBackend::start(int cols, int rows) {
    setProgram(QStringLiteral("ssh"));
    // Pseudo-Terminal erzwingen (wir laufen ohnehin in einem PTY) für interaktive Shells.
    setArguments(QStringList{QStringLiteral("-t")} + targetArguments());
    return PtyBackend::start(cols, rows);
}

} // namespace qtmux
