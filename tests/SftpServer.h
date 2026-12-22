#pragma once

#include "SftpRunner.h"

#include <QFileInfo>

/// Der `sftp-server` dieses Systems, für Abläufe ohne Netz (QTMUX-171); leer, wenn es keinen gibt.
inline QString sftpServerPath()
{
    for (const char *p : {"/usr/libexec/sftp-server", "/usr/lib/openssh/sftp-server", "/usr/lib/ssh/sftp-server", "/usr/libexec/openssh/sftp-server"})
        if (QFileInfo(QString::fromLatin1(p)).isExecutable()) return QString::fromLatin1(p);
    return {};
}

/// „build01“ ist der Ordner `home` auf diesem Rechner.
inline qtmux::SftpRunner::Options sftpInto(const QString &home)
{
    qtmux::SftpRunner::Options o;
    o.host = QStringLiteral("build01");
    o.testServer = {QStringLiteral("-D"), sftpServerPath() + QStringLiteral(" -d ") + home};
    return o;
}

#ifdef Q_OS_WIN
#define NEEDS_SERVER() SKIP_WITH_REASON(QStringLiteral("Der Ablauf ist unter Windows aus (RemoteFiles::supported); hier laufen nur die Regeln."))
#else
#define NEEDS_SERVER() if (sftpServerPath().isEmpty()) SKIP_WITH_REASON(QStringLiteral("Auf diesem System fehlt der sftp-server; der Ablauf ist hier NICHT belegt."))
#endif
