#include "PastedImages.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimeZone>

#include <algorithm>
#ifdef Q_OS_UNIX
#include <unistd.h>
#endif

namespace qtmux::pastedimages {

namespace {

QString tr(const char *text) { return QCoreApplication::translate("qtmux::pastedimages", text); }

const QString kPart = QStringLiteral(".part");
const QString kStamp = QStringLiteral("yyyyMMdd-HHmmss");

/// Ein echter eigener Ordner, kein Link und kein Abzweig (Junction): Sonst schriebe und löschte QTmux woanders.
bool isRealFolder(const QString &dir)
{
    const QFileInfo fi(dir);
#ifdef Q_OS_UNIX
    if (fi.ownerId() != ::geteuid()) return false;
#endif
    return fi.isDir() && !fi.isSymLink() && !fi.isJunction();
}

}  // namespace

QString folder()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/pasted-images");
}

QString fileName(const QDateTime &when, quint32 random)
{
    return QStringLiteral("qtmux-%1-%2.png").arg(when.toUTC().toString(kStamp)).arg(random & 0xFFFFFF, 6, 16, QLatin1Char('0'));
}

QDateTime timeOf(const QString &name)
{
    static const QRegularExpression own(QStringLiteral("\\Aqtmux-([0-9]{8}-[0-9]{6})-[0-9a-f]{6}\\.png\\z"));
    const QRegularExpressionMatch m = own.match(name);
    if (!m.hasMatch()) return {};
    QDateTime t = QDateTime::fromString(m.captured(1), kStamp);
    t.setTimeZone(QTimeZone::UTC);
    return t;
}

Result store(const QString &dir, const QByteArray &png, const QDateTime &now)
{
    if (png.isEmpty()) return {{}, tr("Das Bild aus der Zwischenablage ließ sich nicht lesen.")};
    if (png.size() > kMaxImageBytes)
        return {{}, tr("Das Bild ist zu groß (%1 MB, erlaubt sind %2 MB).").arg(png.size() / 1048576.0, 0, 'f', 1).arg(kMaxImageBytes / 1048576)};
    const auto failed = [](const QString &why) { return Result{{}, tr("Das Bild ließ sich nicht ablegen: %1").arg(why)}; };
    constexpr QFile::Permissions kPrivateDir = QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner;
    // Gleich mit engen Rechten angelegt. Zwischen der Prüfung und dem Schreiben könnte nur tauschen, wer im
    // Ordner darüber schreiben darf, also der Benutzer selbst; Qt kann nicht „in genau diesem Ordner“ öffnen.
    if (!QFileInfo::exists(dir) && !QFileInfo(dir).isSymLink()) {
        QDir().mkpath(QFileInfo(dir).path());
        QDir().mkdir(dir, kPrivateDir);
    }
    if (!isRealFolder(dir)) return failed(tr("„%1“ ist kein gewöhnlicher Ordner.").arg(QDir::toNativeSeparators(dir)));
    QFile::setPermissions(dir, kPrivateDir);   // unter Windows ohne Wirkung; dort schützt der Benutzerordner
    // `NewOnly`: überschreibt nie, auch nichts, was jemand unter dem Namen hingelegt hat.
    // Erst unter vorläufigem Namen: Endet QTmux mittendrin, liegt nie ein halbes Bild unter dem fertigen.
    QFile f;
    QString path;
    for (int attempt = 0; attempt < 5; ++attempt) {
        path = dir + QLatin1Char('/') + fileName(now, QRandomGenerator::system()->generate());
        if (QFileInfo::exists(path)) continue;
        f.setFileName(path + kPart);
        if (f.open(QIODevice::WriteOnly | QIODevice::NewOnly, QFile::ReadOwner | QFile::WriteOwner)) break;
    }
    if (!f.isOpen()) return failed(f.errorString());
    const bool written = f.write(png) == png.size() && f.flush();
    const QString why = f.errorString();
    f.close();
    if (!written || !f.rename(path)) {
        const QString reason = written ? f.errorString() : why;
        f.remove();
        return failed(reason);
    }
    cleanUp(dir, now, path);
    return {path, {}};
}

int cleanUp(const QString &dir, const QDateTime &now, const QString &keep)
{
    if (!isRealFolder(dir)) return 0;
    struct Own { QFileInfo file; QDateTime when; };
    QList<Own> own;
    qint64 bytes = 0;
    for (const QFileInfo &fi : QDir(dir).entryInfoList(QDir::Files | QDir::Hidden | QDir::NoSymLinks)) {
        if (!fi.isFile() || fi.isSymLink()) continue;
        QString name = fi.fileName();
        // Der Rest eines abgebrochenen Ablegens; nach einem Tag gehört er zu keinem laufenden mehr.
        const bool part = name.endsWith(kPart);
        if (part) name.chop(kPart.size());
        QDateTime when = timeOf(name);
        if (!when.isValid() || (part && qAbs(when.secsTo(now)) <= 86400)) continue;
        if (part) when = QDateTime::fromSecsSinceEpoch(0);
        // Weit in der Zukunft (die Uhr ging falsch, als es entstand): Wie alt es ist, weiß niemand, auch die Änderungszeit
        // stammt von derselben Uhr. Es zählt als überaltert, sonst bliebe es für immer.
        if (when > now.addDays(1)) when = QDateTime::fromSecsSinceEpoch(0);
        own << Own{fi, when};
        bytes += fi.size();
    }
    std::sort(own.begin(), own.end(), [](const Own &a, const Own &b) {
        return a.when != b.when ? a.when < b.when : a.file.fileName() < b.file.fileName();
    });
    qsizetype count = own.size();
    int removed = 0;
    for (const Own &o : std::as_const(own)) {
        const bool old = o.when.secsTo(now) > qint64(kKeepDays) * 86400;
        if (!old && count <= kMaxFiles && bytes <= kMaxTotalBytes) continue;
        if (!keep.isEmpty() && o.file.fileName() == QFileInfo(keep).fileName()) continue;
        if (!QFile::remove(o.file.filePath())) continue;
        --count;
        bytes -= o.file.size();
        ++removed;
    }
    return removed;
}

}  // namespace qtmux::pastedimages
