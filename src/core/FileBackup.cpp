#include "FileBackup.h"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>

namespace qtmux::filebackup {

QString makeCopy(const QString &path, QString *wanted)
{
    if (!QFileInfo::exists(path)) return {};
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
    QString target = path + QStringLiteral(".bak-") + stamp;
    // QFile::copy lehnt ein vorhandenes Ziel ab; dann ein Zähler dazu.
    for (int n = 2; QFileInfo::exists(target) && n < 1000; ++n)
        target = path + QStringLiteral(".bak-") + stamp + QStringLiteral("-%1").arg(n);
    if (wanted) *wanted = target;
    return !QFileInfo::exists(target) && QFile::copy(path, target) ? target : QString();
}

}  // namespace qtmux::filebackup
