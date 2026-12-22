#include "RemoteFiles.h"

#include "ImageProbe.h"
#include "PastedImages.h"
#include "SafeFileRead.h"
#include "ShellQuote.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRandomGenerator>
#include <QRegularExpression>

namespace qtmux {

namespace {

constexpr qint64 kRetryMs = 10 * 60 * 1000;
constexpr int kKeptImages = 8;
const QString kPart = QStringLiteral(".part");

QString tr(const char *text) { return QCoreApplication::translate("qtmux::RemoteFiles", text); }

RemoteFiles::PasswordSource &passwordSource()
{
    static RemoteFiles::PasswordSource source;
    return source;
}

/// Prüfsummen abgelehnter Passwörter, je Ziel. Der Zusatz gilt nur für diesen Lauf von QTmux.
QByteArray fingerprint(const SftpRunner::Options &o)
{
    static const QByteArray salt = [] { QByteArray b(32, 0); QRandomGenerator::system()->generate(b.begin(), b.end()); return b; }();
    return QCryptographicHash::hash(salt + o.password.toUtf8(), QCryptographicHash::Sha256);
}
QHash<QString, QByteArray> &rejected()
{
    static QHash<QString, QByteArray> h;
    return h;
}
/// Gescheiterte Anmeldungen je Ziel: Mehrere Sitzungen zum selben Rechner vervielfachten sonst die Fehlversuche drüben.
QHash<QString, QElapsedTimer> &refusals()
{
    static QHash<QString, QElapsedTimer> h;
    return h;
}
QString targetKey(const SftpRunner::Options &o) { return QStringLiteral("%1\n%2\n%3").arg(o.user, o.host).arg(o.port); }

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

void RemoteFiles::forgetRefusal(const QString &host, int port, const QString &user)
{
    SftpRunner::Options o;
    o.host = host;
    o.port = port;
    o.user = user;
    rejected().remove(targetKey(o));
    refusals().remove(targetKey(o));
}

void RemoteFiles::forgetRefusalsForTest()
{
    rejected().clear();
    refusals().clear();
}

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
    // Der Rest einer Übertragung verfällt nach einem Tag. Früher ginge es nur nach der Uhr, und die eines anderen Rechners, der
    // gerade in denselben Ordner überträgt, kann anders gehen.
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
    connect(&m_close, &QTimer::timeout, &m_runner, &SftpRunner::kill);
    m_forget.setSingleShot(true);
    connect(&m_forget, &QTimer::timeout, this, &RemoteFiles::dropOldImages);
    m_hard.setSingleShot(true);
    connect(&m_hard, &QTimer::timeout, &m_runner, &SftpRunner::kill);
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

void RemoteFiles::dropOldImages()
{
    m_kept.removeIf([this](const Kept &k) { return k.age.elapsed() >= m_limits.keptMs; });
    if (!m_kept.isEmpty()) m_forget.start(int(qMax<qint64>(1, m_limits.keptMs - m_kept.last().age.elapsed())));
}

void RemoteFiles::begin(Job job)
{
    cancel();
    ++m_serial;   // auch das Aufräumen nach dem vorigen hört damit auf; den laufenden Befehl wartet der neue Auftrag ab
    m_job = job;
    m_close.stop();
    emit busyChanged();
    // Die Obergrenze des Auftrags beginnt mit seiner eigenen Arbeit (`connectThen`). Läuft noch das Aufräumen, gilt bis dahin dessen.
}

bool RemoteFiles::prepareLocalFolder()
{
    // Je Übertragung ein frischer: Ein Ordner, der lange im gemeinsamen Temp liegt, kann aufgeräumt und ersetzt worden sein.
    m_local.emplace();
    // Als ganzer Pfad im Befehl, damit nie das Arbeitsverzeichnis entscheidet, wohin geschrieben wird.
    if (m_local->isValid() && speakable(QDir(m_local->path()).absolutePath())) return true;
    m_local.reset();
    return false;
}

void RemoteFiles::paste(const QByteArray &png, const QDateTime &now)
{
    begin(Job::Paste);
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
    const QString noFolder = tr("Der Zwischenordner für die Übertragung fehlt oder lässt sich nicht sicher ansprechen.");
    if (!prepareLocalFolder()) { fail(noFolder); return; }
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
    step(QStringLiteral("put %1 %2").arg(quoted(localFile(m_name)), quoted(part)), [this, folder, target, part, arrived](const QString &) {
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
    }, m_limits.stallMs);
}

/// Aufräumen nach dem Einfügen, ohne dass jemand darauf wartet. Kommt ein neuer Auftrag, bleibt der Rest liegen.
void RemoteFiles::tidy(const QString &folder, const QString &keep)
{
    if (isBusy() || m_runner.isBusy()) return;
    const quint64 serial = m_serial;
    m_hard.start(m_limits.tidyMs);
    m_runner.run(QStringLiteral("ls -la ") + quoted(folder), [this, folder, keep, serial](const SftpRunner::Reply &r) {
        if (!r.ok) { endTidying(); return; }
        auto names = std::make_shared<QStringList>(expired(parseRows(r.text), m_now, keep));
        auto next = std::make_shared<std::function<void()>>();
        *next = [this, folder, names, serial, weak = std::weak_ptr(next)] {
            const auto self = weak.lock();
            if (!self || names->isEmpty() || serial != m_serial || m_runner.isBusy()) { endTidying(); return; }
            // `rm` entfernt einen Link selbst, nie sein Ziel, und keinen Ordner.
            m_runner.run(QStringLiteral("rm ") + quoted(folder + QLatin1Char('/') + names->takeFirst()), [this, self](const SftpRunner::Reply &r) { if (r.ok) (*self)(); else endTidying(); });
        };
        (*next)();
    });
}

void RemoteFiles::endTidying()
{
    if (!m_runner.isBusy()) m_hard.stop();
}

bool RemoteFiles::fetch(const QString &path)
{
    if (isPasting()) return false;
    begin(Job::Fetch);
    const bool home = path.startsWith(QLatin1String("~/"));
    if (!speakable(home ? path.mid(1) : path) || !(home || path.startsWith(QLatin1Char('/')))) {
        fail(tr("Dieser Pfad lässt sich nicht sicher übertragen."));
        return true;
    }
    if (const auto last = refusals().constFind(targetKey(m_options)); !m_runner.isOpen() && last != refusals().constEnd() && last->elapsed() < kRetryMs) {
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
                if (k.path == full && k.row == row && k.age.elapsed() < m_limits.keptMs) {
                    const QByteArray data = k.data;
                    done();
                    emit fetched(path, data);
                    return;
                }
            if (!prepareLocalFolder()) {
                fail(tr("Der Zwischenordner für die Übertragung fehlt oder lässt sich nicht sicher ansprechen."));
                return;
            }
            m_name = QStringLiteral("holen-%1").arg(m_serial);
            m_watch.start();
            step(QStringLiteral("get %1 %2").arg(quoted(full), quoted(localFile(m_name))), [this, path, full, row](const QString &) {
                m_watch.stop();
                const safefile::Result file = safefile::read(localFile(m_name), kMaxBytes);
                QFile::remove(localFile(m_name));
                if (!file.ok) { fail(tr("Auf %1 gibt es dort keine lesbare Datei.").arg(host())); return; }
                m_kept.removeIf([&full](const Kept &k) { return k.path == full; });
                m_kept.prepend({full, row, file.data, {}});
                m_kept.first().age.start();
                if (!m_forget.isActive()) m_forget.start(m_limits.keptMs);
                qint64 bytes = 0;
                for (qsizetype i = 0; i < m_kept.size(); ++i) {
                    bytes += m_kept.at(i).data.size();
                    if (i > 0 && (i >= kKeptImages || bytes > 3 * kMaxBytes)) { m_kept.resize(i); break; }
                }
                done();
                emit fetched(path, file.data);
            }, m_limits.stallMs);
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
    m_hard.start(m_limits.jobMs);
    if (m_runner.isOpen()) {
        if (m_home.isEmpty()) homeThen(std::move(next));
        else next();
        return;
    }
    m_home.clear();
    SftpRunner::Options o = m_options;
    if (isPasting() && passwordSource()) o.password = passwordSource()(o.host, o.port, o.user);
    const QString refused = tr("%1 hat das Passwort aus dem Vault abgelehnt. QTmux versucht es erst wieder, wenn der Eintrag dort neu gespeichert ist.").arg(host());
    const QByteArray print = o.password.isEmpty() ? QByteArray() : fingerprint(o);
    if (!print.isEmpty() && rejected().value(targetKey(o)) == print) { fail(refused); return; }
    m_runner.open(o, [this, next = std::move(next), serial = m_serial, print, refused, key = targetKey(o)](const SftpRunner::Reply &r) {
        using Why = SftpRunner::Why;
        if (r.ok) {
            rejected().remove(key);
            refusals().remove(key);
        } else {
            if (r.why == Why::Rejected && r.passwordSent) rejected().insert(key, print);
            refusals()[key].start();
        }
        if (serial != m_serial) return;
        if (r.ok) { homeThen(next); return; }
        if (r.why == Why::OtherHost)
            fail(tr("Laut SSH-Konfiguration führt der Weg zu %1 über einen Zwischenrechner oder ein Hilfsprogramm; das geht im Hintergrund nicht. Bitte über das SFTP-Fenster übertragen.").arg(host()));
        else if (r.passwordSent && r.why == Why::Rejected) fail(refused);
        else if (r.passwordSent && r.why == Why::NeedsMore) fail(tr("%1 fragt nach dem Passwort noch etwas; das geht im Hintergrund nicht. Bitte über das SFTP-Fenster übertragen.").arg(host()));
        else if (r.why == Why::NoSftp) fail(tr("%1 bietet kein SFTP an; das Bild lässt sich so nicht übertragen.").arg(host()));
        else if (r.passwordSent) fail(tr("Die Anmeldung an %1 brach ab.").arg(host()));
        else fail(tr("Kein SFTP-Zugang zu %1 ohne Rückfrage. Bitte über das SFTP-Fenster übertragen.").arg(host()));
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
    m_local.reset();
    // Was der Auftrag hinterlässt, eine abgebrochene Übertragung, hat noch so lange Zeit wie das Aufräumen.
    // Läuft die Uhr dafür schon, beginnt sie nicht neu, wie oft auch bestellt und abbestellt wird.
    if (!m_runner.isBusy()) m_hard.stop();
    else if (!m_hard.isActive() || m_hard.remainingTime() > m_limits.tidyMs) m_hard.start(m_limits.tidyMs);
    m_close.start(m_limits.closeMs);
    emit busyChanged();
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
