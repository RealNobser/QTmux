#include "LocalVolume.h"

#include <QFile>

#if defined(Q_OS_MACOS)
#include <sys/mount.h>
#include <sys/param.h>
#include <sys/stat.h>
#elif defined(Q_OS_LINUX)
#include <sys/vfs.h>
#elif defined(Q_OS_WIN)
#include <windows.h>
#endif

namespace qtmux::localvolume {

bool isLocalLinuxType(quint32 magic)
{
    switch (magic) {
    case 0xEF53:        // ext2 bis ext4
    case 0x58465342:    // XFS
    case 0x9123683E:    // Btrfs
    case 0xCA451A4E:    // bcachefs
    case 0x2FC12FC1:    // ZFS
    case 0xF2F52010:    // F2FS
    case 0x3153464A:    // JFS
    case 0x52654973:    // ReiserFS
    case 0x01021994:    // tmpfs
    case 0x858458F6:    // ramfs
    case 0x794C7630:    // overlayfs
    case 0x4D44:        // FAT
    case 0x2011BAB0:    // exFAT
    case 0x5346544E:    // NTFS
    case 0x7366746E:    // NTFS (ntfs3)
    case 0x9660:        // CD
    case 0x15013346:    // UDF
    case 0x73717368:    // SquashFS
    case 0xE0F5E1E2:    // EROFS
    case 0xF15F:        // eCryptfs
    case 0x482B:        // HFS+
        return true;
    default:
        return false;
    }
}

bool isDatalessFlag(quint32 stFlags) { return stFlags & 0x40000000; }

bool isRecallAttribute(quint32 a)
{
    return a != 0xFFFFFFFF && (a & (0x00400000 | 0x00040000 | 0x00001000));   // RECALL_ON_DATA_ACCESS, RECALL_ON_OPEN, OFFLINE
}

bool needsDownload(const QString &path)
{
#if defined(Q_OS_MACOS)
    struct stat s {};
    return ::stat(QFile::encodeName(path).constData(), &s) == 0 && isDatalessFlag(s.st_flags);
#elif defined(Q_OS_WIN)
    return isRecallAttribute(::GetFileAttributesW(reinterpret_cast<const wchar_t *>(path.utf16())));
#else
    Q_UNUSED(path)
    return false;
#endif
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
    struct statfs s {};
    return ::statfs(QFile::encodeName(path).constData(), &s) == 0 && isLocalLinuxType(quint32(s.f_type));
#elif defined(Q_OS_WIN)
    const bool drive = path.size() >= 3 && path.at(1) == QLatin1Char(':');
    return drive && isLocalDriveType(::GetDriveTypeW(reinterpret_cast<const wchar_t *>((path.left(2) + QLatin1Char('\\')).utf16())));
#else
    return false;
#endif
}

}  // namespace qtmux::localvolume
