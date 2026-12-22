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
        m_open = false;
        finish({});
    });
    m_idle.setSingleShot(true);
    connect(&m_idle, &QTimer::timeout, this, &SftpRunner::kill);
}

SftpRunner::~SftpRunner()
{
    m_done = nullptr;
    m_pty.terminate();
}

bool SftpRunner::isPlainTarget(const Options &o)
{
    // `sftp` trennt am `:` den Pfad ab und am `@` den Benutzer, und `sftp://` ist eine Adresse. Den Benutzer bekommt es
    // als Option, darin stören nur Leerraum, Anführungszeichen und Rückstrich.
    static const QRegularExpression host(QStringLiteral("\\A[\\p{L}\\p{N}_][\\p{L}\\p{N}._-]*\\z")), address(QStringLiteral("\\A\\[?[0-9A-Fa-f]*:[0-9A-Fa-f]*:[0-9A-Fa-f:.]*(%[A-Za-z0-9]+)?\\]?\\z")),
        user(QStringLiteral("\\A[^\\s\"'\\\\#\\p{C}-][^\\s\"'\\\\#\\p{C}]*\\z"));
    return (host.match(o.host).hasMatch() || (o.host.contains(QLatin1Char(':')) && address.match(o.host).hasMatch()))
        && (o.user.isEmpty() || user.match(o.user).hasMatch());
}

QStringList SftpRunner::arguments(const Options &o)
{
    QStringList a;
    const auto set = [&a](const char *option) { a << QStringLiteral("-o") << QString::fromLatin1(option); };
    // Nie einen neuen Rechnerschlüssel annehmen und nie in `known_hosts` schreiben (sonst trägt ssh weitere Schlüssel nach).
    set("StrictHostKeyChecking=yes");
    set("UpdateHostKeys=no");
    // Eigene Verbindung: keinen bestehenden Master mitbenutzen, keinen hinterlassen. Sonst endete sie nicht mit QTmux.
    set("ControlMaster=no");
    set("ControlPath=none");
    set("ControlPersist=no");
    // Nur geradewegs zum Ziel. Für die Verbindung zu einem Zwischenrechner gälten diese Optionen nicht: Ließe die
    // Konfiguration es dort zu, nähme ssh dessen neuen Schlüssel still an (gemessen), und ein Passwort bekäme er zuerst.
    set("ProxyJump=none");
    set("ProxyCommand=none");
    // Nichts, was jemanden um etwas bittet: keine Aufnahme in den Agenten, kein Schlüssel auf einem Sicherheitsstick (er
    // wartet auf eine Berührung). Ob ein Agent selbst nachfragt, ist von hier nicht zu sehen.
    set("AddKeysToAgent=no");
    set("IgnoreUnknown=PubkeyAcceptedAlgorithms");
    set("PubkeyAcceptedAlgorithms=-sk-*,webauthn-sk-*");
    set("NumberOfPasswordPrompts=1");
    if (o.password.isEmpty()) set("BatchMode=yes");
    // Ein Befehl oder Terminal aus der Konfiguration verhinderte `sftp`.
    set("RemoteCommand=none");
    set("RequestTTY=no");
    set("ConnectTimeout=15");
    set("ServerAliveInterval=15");
    set("ServerAliveCountMax=3");
    if (o.port > 0 && o.port != 22) a << QStringLiteral("-P") << QString::number(o.port);
    if (!o.identity.isEmpty()) a << QStringLiteral("-i") << o.identity;
    if (!o.user.isEmpty()) a << QStringLiteral("-o") << QStringLiteral("User=") + o.user;
    if (!o.testServer.isEmpty()) return a + o.testServer;
    // Eine IPv6-Adresse braucht Klammern, sonst begänne am ersten Doppelpunkt der Pfad.
    const QString host = o.host.contains(QLatin1Char(':')) && !o.host.startsWith(QLatin1Char('['))
                             ? QLatin1Char('[') + o.host + QLatin1Char(']') : o.host;
    return a << QStringLiteral("--") << host;
}

void SftpRunner::open(const Options &o, Callback done)
{
    if (isBusy() || m_open || m_pty.isRunning()) { done({}); return; }
    if (!isPlainTarget(o)) { done({}); return; }
    m_buffer.clear();
    m_password = o.password;
    m_passwordSent = false;
    m_done = std::move(done);
#ifdef Q_OS_MACOS
    const QString utf8 = QStringLiteral("LC_CTYPE=UTF-8");
#else
    const QString utf8 = QStringLiteral("LC_CTYPE=C.UTF-8");
#endif
    // Breit, damit `sftp` lange Zeilen nicht umbricht; `dumb`, damit sein Zeileneditor nichts zeichnet.
    if (!m_pty.start(o.program, arguments(o), 1000, 24, {QStringLiteral("TERM=dumb"), utf8, QStringLiteral("SSH_ASKPASS_REQUIRE=never")})) {
        finish({});
        return;
    }
    m_idle.start(kConnectMs);
}

void SftpRunner::run(const QString &line, Callback done, int idleMs)
{
    if (!m_open || isBusy() || line.contains(QLatin1Char('\n')) || line.contains(QLatin1Char('\r'))) { done({}); return; }
    m_buffer.clear();
    m_seen.clear();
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
        // Geantwortet wird nur, wenn das Terminal die Eingabe gerade verbirgt, wie ssh es beim Fragen einrichtet. Der Text
        // allein beweist nichts: Den kann auch ein Begrüßungstext tragen.
        if (tail.endsWith("password:") && m_pty.hidesInput()) {
            if (m_password.isEmpty()) { kill(); return; }
            m_pty.write(std::exchange(m_password, {}).toUtf8() + '\n');
            m_passwordSent = true;
            m_buffer += '\n';   // die Frage ist beantwortet, sie zählt nicht noch einmal
            return;
        }
        // Jede andere Frage bliebe unbeantwortet stehen.
        if (tail.startsWith("enter passphrase") || tail.endsWith("(yes/no/[fingerprint])?")) { kill(); return; }
    } else {
        static const QRegularExpression meter(QStringLiteral("([0-9]{1,3})%\\s+([0-9.]+\\s*[KMGT]?B?)[^%]*$"));
        const auto m = meter.match(QString::fromLatin1(m_buffer.right(2000)));
        const bool transfer = m_verb == "get " || m_verb == "put ";
        if (!transfer || (m.hasMatch() && m.captured(1) + m.captured(2) != m_seen)) {
            m_idle.start();
            m_seen = m.captured(1) + m.captured(2);
        }
        if (m.hasMatch()) emit progress(qMin(100, m.captured(1).toInt()));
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
    Reply reply = r;
    reply.passwordSent = m_passwordSent;
    if (const Callback done = std::exchange(m_done, nullptr)) done(reply);
}

}  // namespace qtmux
