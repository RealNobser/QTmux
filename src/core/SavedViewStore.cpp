#include "SavedViewStore.h"

#include "HierarchyStore.h"
#include "SafeFileRead.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

#include <algorithm>

// Übersetzung: Kontext ausdrücklich, Grund in Hierarchy.cpp.
namespace qtmux::savedview {
namespace {

using E = StoreResult::Error;

StoreResult failure(E e, const QString &message, const Result &view = {}) { return {e, message, view}; }

const QString kSuffix = QStringLiteral(".json");

/// Alles, was wie eine Sicht heißt, auch Verzeichnisse und FIFOs: Sie sollen in der Liste stehen, nicht fehlen.
QStringList candidates(const QString &folder)
{
    return QDir(folder).entryList({QLatin1Char('*') + kSuffix}, QDir::Files | QDir::Dirs | QDir::System | QDir::NoDotAndDotDot, QDir::Name);
}

}  // namespace

QString SavedViewStore::profileFolder() { return HierarchyStore::profileFilePath(QStringLiteral("views")); }

QString SavedViewStore::fileNameFor(const QString &id) { return isId(id) ? id + kSuffix : QString(); }

QString SavedViewStore::pathOf(const QString &fileName) const { return m_folder + QLatin1Char('/') + fileName; }

StoreResult SavedViewStore::read(const QString &fileName, SavedView *out, int *leftMs, QString *stamp) const
{
    const QString id = fileName.chopped(qMin(fileName.size(), kSuffix.size()));
    if (fileNameFor(id) != fileName)
        return failure(E::BadName, QCoreApplication::translate("qtmux::savedview", "Der Dateiname ist nicht der einer gespeicherten Sicht."));
    const QFileInfo fi(pathOf(fileName));
    if (!fi.exists() && !fi.isSymLink())
        return failure(E::NotFound, QCoreApplication::translate("qtmux::savedview", "Diese Sicht gibt es nicht mehr."));
    // Ein Verweis führte aus dem Ordner hinaus, beim Lesen wie beim Ersetzen.
    if (fi.isSymLink() || !fi.isFile())
        return failure(E::NotRegular, QCoreApplication::translate("qtmux::savedview", "An der Stelle der Sicht liegt keine gewöhnliche Datei."));
    const safefile::Result file = safefile::readWaiting(fi.filePath(), limits::kMaxFileBytes, m_read, leftMs);
    if (!file.ok) return failure(E::Unreadable, file.error);
    SavedView view;
    const Result r = fromJson(file.data, &view);
    if (!r.ok()) return failure(E::BadContent, r.message, r);
    if (view.id != id)
        return failure(E::WrongId, QCoreApplication::translate("qtmux::savedview", "In der Datei steht eine andere Kennung als in ihrem Namen."), r);
    if (stamp) *stamp = QString::fromLatin1(QCryptographicHash::hash(file.data, QCryptographicHash::Sha256).toHex());
    *out = view;
    return {E::None, {}, r};
}

ViewList SavedViewStore::list() const
{
    ViewList out;
    const QStringList files = candidates(m_folder);
    out.skipped = int(qMax(qsizetype(0), files.size() - kMaxViews));
    int leftMs = safefile::kBusyWaitMs;
    for (const QString &fileName : files.first(qMin(files.size(), qsizetype(kMaxViews)))) {
        SavedView v;
        ViewInfo info;
        info.fileName = fileName;
        info.status = read(fileName, &v, &leftMs, &info.stamp);
        if (info.status.ok()) {
            info.id = v.id;
            info.name = v.name;
            info.createdMs = v.createdMs;
            info.installation = v.installation;
            info.windows = int(v.windows.size());
            for (const SavedWindow &w : std::as_const(v.windows)) {
                info.sessions += int(w.sessions.size());
                for (const SessionEntry &s : w.sessions) info.hasHistory |= !s.history.isEmpty();
            }
        }
        out.views.append(info);
    }
    std::stable_sort(out.views.begin(), out.views.end(), [](const ViewInfo &a, const ViewInfo &b) {
        if (a.status.ok() != b.status.ok()) return a.status.ok();
        return a.createdMs > b.createdMs;
    });
    return out;
}

StoreResult SavedViewStore::load(const QString &id, SavedView *out, QString *stamp) const
{
    if (!isId(id)) return failure(E::BadName, QCoreApplication::translate("qtmux::savedview", "Die Kennung der Sicht ist ungültig."));
    return read(fileNameFor(id), out, nullptr, stamp);
}

StoreResult SavedViewStore::save(const SavedView &view, const QString &stamp) const
{
    if (!isId(view.id)) return failure(E::BadName, QCoreApplication::translate("qtmux::savedview", "Die Kennung der Sicht ist ungültig."));
    QByteArray json;
    const Result written = toJson(view, &json);
    if (!written.ok()) return failure(E::BadRequest, written.message, written);
    return write(view.id, json, written, stamp);
}

StoreResult SavedViewStore::write(const QString &id, const QByteArray &json, const Result &written, const QString &stamp) const
{
    // Ersetzt wird nur, was sich als genau diese Sicht lesen lässt.
    const QString fileName = fileNameFor(id);
    SavedView old;
    QString now;
    const StoreResult before = read(fileName, &old, nullptr, &now);
    if (!stamp.isEmpty() && (before.error == E::NotFound || (before.ok() && now != stamp)))
        return failure(E::Changed, QCoreApplication::translate("qtmux::savedview", "Diese Sicht hat sich inzwischen geändert, oder es gibt sie nicht "
                                                                                  "mehr. Es ist nichts überschrieben."));
    if (before.error == E::NotFound) {
        if (candidates(m_folder).size() >= kMaxViews)
            return failure(E::TooManyViews, QCoreApplication::translate("qtmux::savedview", "Es sind schon %1 Sichten gespeichert. Löschen Sie "
                                                                                          "zuerst eine.").arg(kMaxViews));
    } else if (!before.ok()) {
        return before;
    }

    const auto writeFailed = [](const QString &why) {
        return failure(E::WriteFailed, QCoreApplication::translate("qtmux::savedview", "Die Sicht ließ sich nicht speichern: %1").arg(why));
    };
    if (!QDir().mkpath(m_folder)) return writeFailed(QDir::toNativeSeparators(m_folder));
    QSaveFile f(pathOf(fileName));
    if (!f.open(QIODevice::WriteOnly)) return writeFailed(f.errorString());
    // Vor dem ersten Byte: Pfade, Startzeilen und vielleicht der Verlauf stehen darin.
    if (!f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner) || f.write(json) != json.size()) {
        const QString why = f.errorString();
        f.cancelWriting();
        return writeFailed(why);
    }
    if (!f.commit()) return writeFailed(f.errorString());
    return {E::None, {}, written};
}

StoreResult SavedViewStore::rename(const QString &id, const QString &name) const
{
    if (const QString why = nameProblem(name); !why.isEmpty()) return failure(E::BadRequest, why);
    SavedView v;
    const StoreResult r = load(id, &v);
    if (!r.ok()) return r;
    if (!r.view.omitted.isEmpty())
        return failure(E::PartlyReadable, QCoreApplication::translate("qtmux::savedview", "Ein Teil dieser Sicht lässt sich nicht lesen und ginge beim "
                                                                                        "Umbenennen verloren. Die Datei bleibt, wie sie ist."), r.view);
    v.name = name.trimmed();
    QByteArray json;
    const Result written = toJson(v, &json);
    if (!written.ok()) return failure(E::BadRequest, written.message, written);
    if (!written.omitted.isEmpty())
        return failure(E::PartlyReadable, QCoreApplication::translate("qtmux::savedview", "Mit diesem Namen wird die Sicht zu groß, und ein Verlauf ginge "
                                                                                        "verloren. Wählen Sie einen kürzeren Namen."), written);
    return write(id, json, written);
}

StoreResult SavedViewStore::remove(const QString &fileName) const
{
    // Nur ein Name, der so im Ordner steht: Damit kann er kein Pfad sein.
    if (!candidates(m_folder).contains(fileName))
        return failure(E::NotFound, QCoreApplication::translate("qtmux::savedview", "Diese Sicht gibt es nicht mehr."));
    const QFileInfo fi(pathOf(fileName));
    if (fi.isDir() && !fi.isSymLink())
        return failure(E::NotRegular, QCoreApplication::translate("qtmux::savedview", "An der Stelle der Sicht liegt keine gewöhnliche Datei."));
    QFile f(fi.filePath());
    if (!f.remove())
        return failure(E::WriteFailed, QCoreApplication::translate("qtmux::savedview", "Die Sicht ließ sich nicht löschen: %1").arg(f.errorString()));
    return {};
}

}  // namespace qtmux::savedview
