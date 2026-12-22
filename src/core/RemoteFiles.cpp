#include "RemoteFiles.h"

#include "ImageProbe.h"
#include "PastedImages.h"
#include "SafeFileRead.h"
#include "ShellQuote.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QRandomGenerator>
#include <QRegularExpression>

namespace qtmux {

namespace {

constexpr int kCloseMs = 5 * 60 * 1000;
constexpr int kTransferIdleMs = 60000;
constexpr qint64 kRetryMs = 10 * 60 * 1000;
constexpr int kKeptImages = 8;
const QString kPart = QStringLiteral(".part");

QString tr(const char *text) { return QCoreApplication::translate("qtmux::RemoteFiles", text); }

RemoteFiles::PasswordSource &passwordSource()
{
    static RemoteFiles::PasswordSource source;
    return source;
}

/// Nur erlaubte Zeichen, dann genügen Anführungszeichen: Darin deutet `sftp` nichts davon.
bool speakable(const QString &path) { return shellquote::quote(path).ok(); }
QString quoted(const QString &path) { return QLatin1Char('"') + path + QLatin1Char('"'); }

QString workingDirectory(const QString &reply)
{
    static const QRegularExpression line(QStringLiteral("^Remote working directory: (/[^\\r\\n]*)\\r*$"), QRegularExpression::MultilineOption);
    return line.match(reply).captured(1);
}

}  // namespace

bool RemoteFiles::supported()
{
#ifdef Q_OS_WIN
    return false;
#else
    return true;
#endif
}

void RemoteFiles::setPasswordSource(PasswordSource source) { passwordSource() = std::move(source); }

QList<RemoteFiles::Row> RemoteFiles::parseRows(const QString &listing)
{
    // Besitzer und Gruppe können Leerzeichen enthalten; fest sind Rechte, Größe und Datum.
    static const QRegularExpression row(
        QStringLiteral("^([-dlbcps][-rwxsStT]{9})[.+@]?\\s+.+?\\s+([0-9]{1,18})\\s+\\S+\\s+[0-9]{1,2}\\s+[0-9:]{4,5}\\s(.+)$"));
    QList<Row> rows;
    for (QString line : listing.split(QLatin1Char('\n'))) {
        // Nur das Zeilenende: Ein Leerzeichen gehört zum Namen, „. “ ist nicht „.“.
        while (line.endsWith(QLatin1Char('\r'))) line.chop(1);
        if (const auto m = row.match(line); m.hasMatch()) rows << Row{m.captured(1), m.captured(2).toLongLong(), m.captured(3), line};
    }
    return rows;
}

bool RemoteFiles::isPrivateFolder(const QList<Row> &rows, const QString &folder)
{
    QStringList modes;
    for (const Row &r : rows)
        if (r.name == QLatin1String(".") || r.name == folder + QLatin1String("/.")) modes << r.mode;
    return modes == QStringList{QStringLiteral("drwx------")};
}

QStringList RemoteFiles::expired(const QList<Row> &rows, const QDateTime &now, const QString &keep)
{
    QList<pastedimages::Entry> files;
    for (const Row &r : rows)
        if (r.mode.startsWith(QLatin1Char('-'))) files << pastedimages::Entry{r.name.section(QLatin1Char('/'), -1), r.size};
    return pastedimages::expired(files, now, keep);
}

QString RemoteFiles::imageAt(const QString &line, qsizetype index, const QString &dir)
{
    static const QRegularExpression word(QStringLiteral(R"([^\s"'<>`|()\[\]{},;=\x{2500}-\x{257F}]+)"));
    for (auto it = word.globalMatch(line); it.hasNext();) {
        const auto m = it.next();
        if (index < m.capturedStart() || index >= m.capturedEnd()) continue;
        QString path = m.captured();
        while (path.endsWith(QLatin1Char('.')) || path.endsWith(QLatin1Char(':'))) path.chop(1);
        if (!imageprobe::looksLikeImage(path) || path.contains(QLatin1String("//"))) return {};
        const bool home = path.startsWith(QLatin1String("~/"));
        if (!home && !path.startsWith(QLatin1Char('/'))) {
            while (path.startsWith(QLatin1String("./"))) path.remove(0, 2);
            if (!dir.startsWith(QLatin1Char('/'))) return {};
            path = dir + (dir.endsWith(QLatin1Char('/')) ? QString() : QStringLiteral("/")) + path;
        }
        return speakable(home ? path.mid(1) : path) ? path : QString();
    }
    return {};
}

RemoteFiles::RemoteFiles(const SftpRunner::Options &options, QObject *parent) : QObject(parent), m_options(options)
{
    m_close.setSingleShot(true);
    m_close.setInterval(kCloseMs);
    connect(&m_close, &QTimer::timeout, &m_runner, &SftpRunner::kill);
    connect(&m_runner, &SftpRunner::progress, this, [this](int percent) { if (isBusy()) emit progress(percent); });
    // Dritter Riegel: Der Server kann über die Größe lügen, an der eigenen Datei kommt er nicht vorbei.
    m_watch.setInterval(50);
    connect(&m_watch, &QTimer::timeout, this, [this] {
        if (QFileInfo(localFile(m_name)).size() <= kMaxBytes) return;
        m_watch.stop();
        m_runner.kill();
    });
}

RemoteFiles::~RemoteFiles() { ++m_serial; }

void RemoteFiles::paste(const QByteArray &png, const QDateTime &now)
{
    cancel();
    m_job = Job::Paste;
    if (png.isEmpty() || png.size() > kMaxBytes) {
        fail(tr("Das Bild ist zu groß für die Übertragung (%1 MB, erlaubt sind %2 MB).").arg(png.size() / 1048576.0, 0, 'f', 1).arg(kMaxBytes / 1048576));
        return;
    }
    m_png = png;
    m_now = now;
    connectThen([this] {
        step(QStringLiteral("mkdir ") + quoted(m_home + QStringLiteral("/.cache")), [this](const QString &) {
            // `.cache` selbst darf ein Link sein (große Ablage auf anderer Platte), was darunter liegt, nicht.
            step(QStringLiteral("cd ") + quoted(m_home + QStringLiteral("/.cache")), [this](const QString &) {
                step(QStringLiteral("pwd"), [this](const QString &text) {
                    const QString cache = workingDirectory(text);
                    if (cache.isEmpty() || cache == m_home || !speakable(cache)) {
                        fail(tr("Auf %1 ließ sich kein Ordner für eingefügte Bilder anlegen.").arg(host()));
                        return;
                    }
                    enterFolder({QStringLiteral("qtmux"), QStringLiteral("paste")}, cache, [this](const QString &folder) { upload(folder); });
                });
            });
        });
    });
}

/// Ordner für Ordner anlegen, hineingehen und nachsehen, wo man steht: `sftp` nennt den aufgelösten Pfad, ein
/// Link fiele auf. `chmod` gelingt nur dem Eigentümer; ob es wirkte, zeigt danach die Liste.
void RemoteFiles::enterFolder(const QStringList &parts, const QString &at, std::function<void(const QString &)> next)
{
    if (parts.isEmpty()) { next(at); return; }
    const QString folder = at + QLatin1Char('/') + parts.first();
    step(QStringLiteral("mkdir ") + quoted(folder), [this, parts, folder, next](const QString &) {
        step(QStringLiteral("cd ") + quoted(folder), [this, parts, folder, next](const QString &) {
            step(QStringLiteral("pwd"), [this, parts, folder, next](const QString &text) {
                const QString refused = tr("Der Ordner „%1“ auf %2 ist kein eigener, gewöhnlicher Ordner. Es wurde nichts übertragen.").arg(folder, host());
                if (workingDirectory(text) != folder) { fail(refused); return; }
                step(QStringLiteral("chmod 0700 ") + quoted(folder), [this, parts, folder, next, refused](const QString &) {
                    step(QStringLiteral("ls -la ") + quoted(folder), [this, parts, folder, next, refused](const QString &listing) {
                        if (!isPrivateFolder(parseRows(listing), folder)) { fail(refused); return; }
                        enterFolder(parts.mid(1), folder, next);
                    });
                });
            });
        });
    });
}

void RemoteFiles::upload(const QString &folder)
{
    m_name = pastedimages::fileName(m_now, QRandomGenerator::system()->generate());
    const QString target = folder + QLatin1Char('/') + m_name, part = target + kPart;
    QFile f(localFile(m_name));
    if (!f.open(QIODevice::WriteOnly | QIODevice::NewOnly, QFile::ReadOwner | QFile::WriteOwner) || f.write(m_png) != m_png.size() || !f.flush()) {
        fail(tr("Das Bild ließ sich nicht zwischenspeichern: %1").arg(f.errorString()));
        return;
    }
    f.close();
    const qint64 size = m_png.size();
    const auto arrived = [size](const QString &listing) {
        const QList<Row> rows = parseRows(listing);
        return rows.size() == 1 && rows.first().mode == QLatin1String("-rw-------") && rows.first().size == size;
    };
    step(QStringLiteral("put %1 %2").arg(m_name, quoted(part)), [this, folder, target, part, arrived](const QString &) {
        QFile::remove(localFile(m_name));
        step(QStringLiteral("chmod 0600 ") + quoted(part), [this, folder, target, part, arrived](const QString &) {
            step(QStringLiteral("rename %1 %2").arg(quoted(part), quoted(target)), [this, folder, target, arrived](const QString &) {
                step(QStringLiteral("ls -l ") + quoted(target), [this, folder, target, arrived](const QString &listing) {
                    if (!arrived(listing)) { fail(tr("Das Bild kam auf %1 nicht vollständig an.").arg(host())); return; }
                    const QString name = m_name;
                    done();
                    emit pasted(target);
                    tidy(folder, name);
                });
            });
        });
    }, kTransferIdleMs);
}

/// Aufräumen nach dem Einfügen, ohne dass jemand darauf wartet. Kommt ein neuer Auftrag, bleibt der Rest liegen.
void RemoteFiles::tidy(const QString &folder, const QString &keep)
{
    if (isBusy() || m_runner.isBusy()) return;
    const quint64 serial = m_serial;
    m_runner.run(QStringLiteral("ls -la ") + quoted(folder), [this, folder, keep, serial](const SftpRunner::Reply &r) {
        if (!r.ok) return;
        auto names = std::make_shared<QStringList>(expired(parseRows(r.text), m_now, keep));
        auto next = std::make_shared<std::function<void()>>();
        *next = [this, folder, names, serial, weak = std::weak_ptr(next)] {
            const auto self = weak.lock();
            if (!self || names->isEmpty() || serial != m_serial || m_runner.isBusy()) return;
            // `rm` entfernt einen Link selbst, nie sein Ziel, und keinen Ordner.
            m_runner.run(QStringLiteral("rm ") + quoted(folder + QLatin1Char('/') + names->takeFirst()), [self](const SftpRunner::Reply &r) { if (r.ok) (*self)(); });
        };
        (*next)();
    });
}

bool RemoteFiles::fetch(const QString &path)
{
    if (isPasting()) return false;
    cancel();
    m_job = Job::Fetch;
    const bool home = path.startsWith(QLatin1String("~/"));
    if (!speakable(home ? path.mid(1) : path) || !(home || path.startsWith(QLatin1Char('/')))) {
        fail(tr("Dieser Pfad lässt sich nicht sicher übertragen."));
        return true;
    }
    if (!m_runner.isOpen() && m_refused.isValid() && m_refused.elapsed() < kRetryMs) {
        fail(tr("Kein SFTP-Zugang zu %1 ohne Rückfrage.").arg(host()));
        return true;
    }
    connectThen([this, path, home] {
        const QString full = home ? m_home + path.mid(1) : path;
        step(QStringLiteral("ls -l ") + quoted(full), [this, path, full](const QString &listing) {
            const QList<Row> rows = parseRows(listing);
            if (rows.size() != 1 || !rows.first().mode.startsWith(QLatin1Char('-'))) {
                fail(tr("Auf %1 gibt es dort keine lesbare Datei.").arg(host()));
                return;
            }
            if (rows.first().size > kMaxBytes) {
                fail(tr("Die Datei ist zu groß für die Vorschau (%1 MB, erlaubt sind %2 MB).").arg(rows.first().size / 1048576.0, 0, 'f', 1).arg(kMaxBytes / 1048576));
                return;
            }
            const QString row = rows.first().raw;
            for (const Kept &k : std::as_const(m_kept))
                if (k.path == full && k.row == row) {
                    const QByteArray data = k.data;
                    done();
                    emit fetched(path, data);
                    return;
                }
            m_name = QStringLiteral("holen-%1").arg(m_serial);
            m_watch.start();
            step(QStringLiteral("get %1 %2").arg(quoted(full), m_name), [this, path, full, row](const QString &) {
                m_watch.stop();
                const safefile::Result file = safefile::read(localFile(m_name), kMaxBytes);
                QFile::remove(localFile(m_name));
                if (!file.ok) { fail(tr("Auf %1 gibt es dort keine lesbare Datei.").arg(host())); return; }
                m_kept.prepend({full, row, file.data});
                qint64 bytes = 0;
                for (qsizetype i = 0; i < m_kept.size(); ++i) {
                    bytes += m_kept.at(i).data.size();
                    if (i > 0 && (i >= kKeptImages || bytes > 3 * kMaxBytes)) { m_kept.resize(i); break; }
                }
                done();
                emit fetched(path, file.data);
            }, kTransferIdleMs);
        });
    });
    return true;
}

void RemoteFiles::cancel()
{
    if (!isBusy()) return;
    ++m_serial;
    if (!m_name.isEmpty()) QFile::remove(localFile(m_name));
    done();
    m_runner.interrupt();
}

void RemoteFiles::connectThen(std::function<void()> next)
{
    if (m_runner.isBusy()) {   // eine abgebrochene Übertragung oder das Aufräumen muss erst zurück sein
        m_waiting = [this, next = std::move(next)]() mutable { connectThen(std::move(next)); };
        QTimer::singleShot(30, this, [this, serial = m_serial] {
            if (serial == m_serial && isBusy() && m_waiting) std::exchange(m_waiting, nullptr)();
        });
        return;
    }
    if (m_runner.isOpen()) {
        if (m_home.isEmpty()) homeThen(std::move(next));
        else next();
        return;
    }
    m_home.clear();
    if (!m_local.isValid()) { fail(tr("Das Bild ließ sich nicht zwischenspeichern: %1").arg(m_local.errorString())); return; }
    SftpRunner::Options o = m_options;
    o.localDir = m_local.path();
    if (passwordSource()) o.password = passwordSource()(o.host, o.port, o.user);
    m_runner.open(o, [this, next = std::move(next), serial = m_serial](const SftpRunner::Reply &r) {
        if (!r.ok) m_refused.start();
        else m_refused.invalidate();
        if (serial != m_serial) return;
        if (!r.ok) {
            fail(tr("Kein SFTP-Zugang zu %1 ohne Rückfrage. Bitte über das SFTP-Fenster übertragen.").arg(host())
                 + (r.text.isEmpty() ? QString() : QStringLiteral(" (%1)").arg(r.text.left(200))));
            return;
        }
        homeThen(next);
    });
}

/// Der eigene Ordner drüben, einmal je Verbindung. Eigener Schritt, weil ein Auftrag abbestellt sein kann, während
/// die Verbindung noch entsteht: Sie steht dann, aber niemand hat gefragt, wo.
void RemoteFiles::homeThen(std::function<void()> next)
{
    step(QStringLiteral("pwd"), [this, next](const QString &text) {
        m_home = workingDirectory(text);
        if (m_home.isEmpty() || m_home == QLatin1String("/") || !speakable(m_home)) {
            m_home.clear();
            m_runner.kill();
            fail(tr("Der eigene Ordner auf %1 lässt sich nicht sicher ansprechen.").arg(host()));
            return;
        }
        next();
    });
}

void RemoteFiles::step(const QString &command, Next next, int idleMs)
{
    m_runner.run(command, [this, next = std::move(next), serial = m_serial](const SftpRunner::Reply &r) {
        if (serial != m_serial) return;
        if (!r.ok) { fail(tr("Die Verbindung zu %1 ist abgerissen.").arg(host())); return; }
        next(r.text);
    }, idleMs);
}

void RemoteFiles::done()
{
    m_job = Job::None;
    m_watch.stop();
    m_png.clear();
    m_waiting = nullptr;
    m_close.start();
}

void RemoteFiles::fail(const QString &error)
{
    if (!m_name.isEmpty()) QFile::remove(localFile(m_name));
    const bool pasting = isPasting();
    done();
    if (pasting) emit pasteFailed(error);
    else emit fetchFailed(error);
}

}  // namespace qtmux
