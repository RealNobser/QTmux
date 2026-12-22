#include "LocalVolume.h"

#include <QFile>
#include <QStorageInfo>

#if defined(Q_OS_MACOS)
#include <sys/mount.h>
#include <sys/param.h>
#elif defined(Q_OS_WIN)
#include <windows.h>
#endif

namespace qtmux::localvolume {

bool isLocalLinuxType(const QString &type)
{
    for (const char *t : {"ext2", "ext3", "ext4", "xfs", "btrfs", "bcachefs", "zfs", "f2fs", "jfs", "reiserfs", "tmpfs", "ramfs", "overlay",
                          "vfat", "msdos", "exfat", "ntfs", "ntfs3", "fuseblk", "iso9660", "udf", "squashfs", "erofs", "ecryptfs", "hfsplus", "apfs"})
        if (type == QLatin1String(t)) return true;
    return false;
}

bool isLocalDriveType(unsigned type)
{
    return type == 2 || type == 3 || type == 5 || type == 6;   // Wechselträger, fest, CD, RAM; 4 ist das Netz
}

bool holds(const QString &path)
{
    if (path.isEmpty()) return false;
#if defined(Q_OS_MACOS)
    struct statfs s {};
    return ::statfs(QFile::encodeName(path).constData(), &s) == 0 && (s.f_flags & MNT_LOCAL);
#elif defined(Q_OS_LINUX)
    return isLocalLinuxType(QString::fromLatin1(QStorageInfo(path).fileSystemType()));
#elif defined(Q_OS_WIN)
    const bool drive = path.size() >= 3 && path.at(1) == QLatin1Char(':');
    return drive && isLocalDriveType(::GetDriveTypeW(reinterpret_cast<const wchar_t *>((path.left(2) + QLatin1Char('\\')).utf16())));
#else
    return false;
#endif
}

}  // namespace qtmux::localvolume
