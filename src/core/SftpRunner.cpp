#include "SftpRunner.h"

#include <QRegularExpression>

#include <utility>

namespace qtmux {

namespace {
constexpr qsizetype kMaxReply = 1024 * 1024;
constexpr int kConnectMs = 25000;
}

SftpRunner::SftpRunner(QObject *parent) : QObject(parent)
{
    connect(&m_pty, &Pty::readyRead, this, &SftpRunner::onData);
    connect(&m_pty, &Pty::finished, this, [this] {
        // Der Grund steht in der letzten Zeile, die ssh noch geschrieben hat.
        const QString text = QString::fromUtf8(m_buffer).trimmed();
        m_open = false;
        finish({false, text.mid(text.lastIndexOf(QLatin1Char('\n')) + 1).trimmed()});
    });
    m_idle.setSingleShot(true);
    connect(&m_idle, &QTimer::timeout, this, &SftpRunner::kill);
}

SftpRunner::~SftpRunner()
{
    m_done = nullptr;
    m_pty.terminate();
}

QStringList SftpRunner::arguments(const Options &o)
{
    QStringList a{QStringLiteral("-o"), QStringLiteral("StrictHostKeyChecking=yes"),
                  QStringLiteral("-o"), QStringLiteral("NumberOfPasswordPrompts=1"),
                  QStringLiteral("-o"), QStringLiteral("ConnectTimeout=15")};
    if (o.password.isEmpty()) {
        a << QStringLiteral("-o") << QStringLiteral("BatchMode=yes");
    } else {
        // Mit Passwort nur geradewegs zum Ziel: Über einen Zwischenrechner fragte womöglich der zuerst, und das
        // Passwort ginge an den falschen. Am Text der Abfrage ist das nicht sicher zu erkennen.
        a << QStringLiteral("-o") << QStringLiteral("ProxyJump=none") << QStringLiteral("-o") << QStringLiteral("ProxyCommand=none");
    }
    if (o.port > 0 && o.port != 22) a << QStringLiteral("-P") << QString::number(o.port);
    if (!o.identity.isEmpty()) a << QStringLiteral("-i") << o.identity;
    if (!o.testServer.isEmpty()) return a + o.testServer;
    // `sftp` trennt am Doppelpunkt den Pfad ab; eine IPv6-Adresse braucht darum Klammern.
    const QString host = o.host.contains(QLatin1Char(':')) && !o.host.startsWith(QLatin1Char('['))
                             ? QLatin1Char('[') + o.host + QLatin1Char(']') : o.host;
    // `--`: Ein Rechnername, der mit `-` beginnt, ist keine Option.
    return a << QStringLiteral("--") << (o.user.isEmpty() ? host : o.user + QLatin1Char('@') + host);
}

void SftpRunner::open(const Options &o, Callback done)
{
    if (isBusy() || m_open || m_pty.isRunning()) { done({}); return; }
    m_buffer.clear();
    m_password = o.password;
    m_done = std::move(done);
#ifdef Q_OS_MACOS
    const QString utf8 = QStringLiteral("LC_CTYPE=UTF-8");
#else
    const QString utf8 = QStringLiteral("LC_CTYPE=C.UTF-8");
#endif
    // Breit, damit `sftp` lange Zeilen nicht umbricht; `dumb`, damit sein Zeileneditor nichts zeichnet.
    if (!m_pty.start(o.program, arguments(o), 1000, 24, {QStringLiteral("TERM=dumb"), utf8}, o.localDir)) {
        finish({false, m_pty.lastError()});
        return;
    }
    m_idle.start(kConnectMs);
}

void SftpRunner::run(const QString &line, Callback done, int idleMs)
{
    if (!m_open || isBusy() || line.contains(QLatin1Char('\n')) || line.contains(QLatin1Char('\r'))) { done({}); return; }
    m_buffer.clear();
    m_done = std::move(done);
    m_verb = line.left(line.indexOf(QLatin1Char(' ')) + 1).toLatin1();
    if (m_verb.isEmpty()) m_verb = line.toLatin1();
    m_idle.setInterval(idleMs);
    m_idle.start();
    m_pty.write(line.toUtf8() + '\n');
}

void SftpRunner::interrupt()
{
    // Nur eine Übertragung lohnt den Abbruch. Trifft Strg+C auf das Ende eines kurzen Befehls, schreibt `sftp` einen
    // zweiten Prompt; siehe `onData`.
    if (!m_open || !isBusy() || (m_verb != "get " && m_verb != "put ")) return;
    m_pty.write(QByteArray(1, '\x03'));
    m_idle.start(5000);
}

void SftpRunner::kill()
{
    m_open = false;
    m_password.clear();
    m_pty.terminate();
    finish({});
}

void SftpRunner::onData(const QByteArray &data)
{
    if (!isBusy()) return;
    m_buffer += data;
    if (m_buffer.size() > kMaxReply) { kill(); return; }
    if (!m_open) {
        const QByteArray tail = m_buffer.mid(m_buffer.lastIndexOf('\n') + 1).trimmed().toLower();
        if (tail.endsWith("password:")) {
            if (m_password.isEmpty()) { kill(); return; }
            m_pty.write(std::exchange(m_password, {}).toUtf8() + '\n');
            m_buffer += '\n';   // die Frage ist beantwortet, sie zählt nicht noch einmal
            return;
        }
        // Jede andere Frage bliebe unbeantwortet stehen.
        if (tail.startsWith("enter passphrase") || tail.endsWith("(yes/no/[fingerprint])?")) { kill(); return; }
    } else {
        m_idle.start();
        static const QRegularExpression percent(QStringLiteral("([0-9]{1,3})%[^%]*$"));
        if (const auto m = percent.match(QString::fromLatin1(m_buffer.right(2000))); m.hasMatch()) emit progress(qMin(100, m.captured(1).toInt()));
        if (!isBusy()) return;   // der Empfänger hat abgebrochen
    }
    if (!m_buffer.endsWith("\nsftp> ")) return;
    // Ein Prompt, bevor der Befehl selbst dasteht, gehört noch zum vorigen: Sonst gälte ab hier jede Antwort als die
    // auf den nächsten Befehl.
    if (m_open && !m_buffer.contains(m_verb)) return;
    m_password.clear();
    m_open = true;
    QString text = QString::fromUtf8(m_buffer.chopped(6));
    text.remove(0, text.indexOf(QLatin1Char('\n')) + 1);   // die erste Zeile ist der Befehl selbst
    finish({true, text});
}

void SftpRunner::finish(const Reply &r)
{
    m_idle.stop();
    m_buffer.clear();
    if (const Callback done = std::exchange(m_done, nullptr)) done(r);
}

}  // namespace qtmux
