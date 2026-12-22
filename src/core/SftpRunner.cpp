#include "SftpRunner.h"

#include "ProcessInfo.h"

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
    m_answer.setSingleShot(true);
    connect(&m_answer, &QTimer::timeout, this, &SftpRunner::answer);
}

SftpRunner::~SftpRunner()
{
    m_done = nullptr;
    m_config.disconnect(this);
    m_config.kill();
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
    set("CheckHostIP=no");   // trüge zu einem bekannten Namen eine neue Adresse nach
    // Und keinen auf anderem Weg für bekannt halten.
    set("VerifyHostKeyDNS=no");
    set("NoHostAuthenticationForLocalhost=no");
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
    // Den Namen gibt es seit OpenSSH 8.5. Ältere Fassungen lehnen ihn ab; dann gibt es keine Verbindung statt einer ohne Filter.
    set("PubkeyAcceptedAlgorithms=-sk-*,webauthn-sk-*");
    set("PKCS11Provider=none");   // eine Karte fragt nach ihrer PIN
    // Nichts drüben lassen, was über die Verbindung hinausgeht.
    set("ForwardAgent=no");
    set("GSSAPIDelegateCredentials=no");
    // Kein Begrüßungstext: Er könnte wie eine Frage aussehen. Weniger dürfte es nicht sein, sonst fehlte „Permission denied“.
    set("LogLevel=ERROR");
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
    m_question.clear();
    m_denied = m_noSftp = false;
    m_helperSeen = 0;
    m_done = std::move(done);
    if (o.ssh.isEmpty()) { launch(o); return; }
    // Steht in der Konfiguration ein Zwischenrechner, wäre der gerade Weg vergeblich. `ssh -G` verbindet nicht. Ohne Terminal,
    // damit auch ein Programm aus der Konfiguration niemanden fragt; sagt es nichts, geht es weiter wie ohne.
    QStringList a{QStringLiteral("-G"), QStringLiteral("-o"), QStringLiteral("BatchMode=yes")};
    if (o.port > 0 && o.port != 22) a << QStringLiteral("-p") << QString::number(o.port);
    if (!o.user.isEmpty()) a << QStringLiteral("-o") << QStringLiteral("User=") + o.user;
    a << QStringLiteral("--") << o.host;
    m_config.disconnect(this);
    const auto next = [this, o, opening = ++m_opening](const QByteArray &said) {
        if (opening != m_opening || !isBusy()) return;
        ++m_opening;
        static const QRegularExpression via(QStringLiteral("^proxy(?:jump|command) (?!none\\s*$)\\S"), QRegularExpression::MultilineOption);
        if (via.match(QString::fromUtf8(said.left(kMaxReply))).hasMatch()) { giveUp(Why::OtherHost); return; }
        launch(o);
    };
    connect(&m_config, &QProcess::finished, this, [this, next] { next(m_config.readAllStandardOutput()); });
    connect(&m_config, &QProcess::errorOccurred, this, [next](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) next({}); });
#ifndef Q_OS_WIN
    m_config.setUnixProcessParameters(QProcess::UnixProcessFlag::CreateNewSession);
#endif
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("SSH_ASKPASS_REQUIRE"), QStringLiteral("never"));
    m_config.setProcessEnvironment(env);
    m_config.setStandardInputFile(QProcess::nullDevice());
    m_config.setStandardErrorFile(QProcess::nullDevice());
    m_config.start(o.ssh, a);
    QTimer::singleShot(5000, this, [this, next, opening = m_opening] {
        if (opening != m_opening) return;
        m_config.disconnect(this);
        m_config.kill();
        next({});
    });
}

QStringList SftpRunner::environment()
{
#ifdef Q_OS_MACOS
    const QString utf8 = QStringLiteral("LC_CTYPE=UTF-8");
#else
    const QString utf8 = QStringLiteral("LC_CTYPE=C.UTF-8");
#endif
    return {QStringLiteral("TERM=dumb"), utf8, QStringLiteral("SSH_ASKPASS_REQUIRE=never")};
}

void SftpRunner::launch(const Options &o)
{
    // Breit, damit `sftp` lange Zeilen nicht umbricht; `dumb`, damit sein Zeileneditor nichts zeichnet.
    if (!m_pty.start(o.program, arguments(o), 1000, 24, environment())) {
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
    m_interrupted = false;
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
    if (!m_open || !isBusy() || m_interrupted || (m_verb != "get " && m_verb != "put ")) return;
    m_pty.write(QByteArray(1, '\x03'));
    m_interrupted = true;   // ab jetzt verlängert Fortschritt nichts mehr
    m_idle.start(5000);
}

void SftpRunner::kill() { giveUp(Why::Broken); }

void SftpRunner::giveUp(Why why)
{
    // Erst alles ablegen, dann beenden: `terminate` meldet das Ende sofort, und der Aufrufer fängt darauf womöglich neu an.
    const Callback done = std::exchange(m_done, nullptr);
    const bool sent = m_passwordSent;
    ++m_opening;
    m_open = false;
    m_password.clear();
    m_idle.stop();
    m_answer.stop();
    m_buffer.clear();
    if (m_config.state() != QProcess::NotRunning) {
        m_config.disconnect(this);
        m_config.kill();
    }
    m_pty.terminate();
    if (done) done({false, {}, sent, why});
}

/// 🔑 Das Passwort bekommt nur ssh. Woran man es erkennt: Die Frage steht als letzte Zeile da, das Terminal verbirgt die
/// Eingabe, und unter `sftp` läuft genau ein Prozess, eben ssh. Ein Hilfsprogramm aus der Konfiguration, das am selben
/// Terminal fragt, wäre ein weiterer; ist die Liste leer, weiß QTmux es nicht und antwortet nicht. Eine Lücke bleibt:
/// eines, das sich von ssh gelöst hat. Die Vordergrundgruppe hülfe nicht weiter: Alle drei liegen in derselben.
void SftpRunner::answer()
{
    if (m_open || !isBusy() || m_passwordSent || !lastLine().endsWith("password:") || !m_pty.hidesInput()) return;
    if (procinfo::descendantPids(m_pty.pid()).size() != 1) {
        if (++m_helperSeen > 20) giveUp(Why::NeedsMore);
        else m_answer.start(100);   // vielleicht endet es gleich
        return;
    }
    m_question = lastLine();
    m_passwordSent = true;
    m_buffer += '\n';   // die Frage ist beantwortet, sie zählt nicht noch einmal
    m_after = m_buffer.size();
    QByteArray secret = m_password.toUtf8() + '\n';
    m_pty.write(secret);
    secret.fill('\0');
    m_password.fill(QLatin1Char('\0'));
    m_password.clear();
}

void SftpRunner::onData(const QByteArray &data)
{
    if (!isBusy()) return;
    m_buffer += data;
    if (m_buffer.size() > kMaxReply) { kill(); return; }
    if (!m_open) {
        const QByteArray tail = lastLine();
        // Geantwortet wird nur, wenn das Terminal die Eingabe gerade verbirgt, wie ssh es beim Fragen einrichtet. Der Text
        // allein beweist nichts: Den kann auch ein Begrüßungstext tragen.
        if (!m_passwordSent && tail.endsWith("password:") && m_pty.hidesInput()) {
            if (m_password.isEmpty()) giveUp(Why::NeedsMore);
            else m_answer.start(100);   // steht die Frage dann noch da?
            return;
        }
        if (m_passwordSent) {
            // Dieselbe Frage noch einmal, oder die nach dem Passwort des Kontos, nachdem der Server vorher anders gefragt hat.
            if (!tail.isEmpty() && m_pty.hidesInput()) {
                giveUp(tail == m_question || (!tail.startsWith('(') && tail.endsWith("'s password:")) ? Why::Rejected : Why::NeedsMore);
                return;
            }
            static const QRegularExpression denied(QStringLiteral("^[^\\n]*: Permission denied \\("), QRegularExpression::MultilineOption);
            m_denied = m_denied || denied.match(QString::fromUtf8(m_buffer.mid(m_after))).hasMatch();
        }
        m_noSftp = m_noSftp || m_buffer.contains("subsystem request failed on channel");
        // Jede andere Frage bliebe unbeantwortet stehen.
        if (tail.startsWith("enter passphrase") || tail.endsWith("(yes/no/[fingerprint])?")) { giveUp(Why::NeedsMore); return; }
    } else {
        static const QRegularExpression meter(QStringLiteral("([0-9]{1,3})%\\s+([0-9.]+\\s*[KMGT]?B?)[^%]*$"));
        const auto m = meter.match(QString::fromLatin1(m_buffer.right(2000)));
        const bool transfer = m_verb == "get " || m_verb == "put ";
        if (!m_interrupted && (!transfer || (m.hasMatch() && m.captured(1) + m.captured(2) != m_seen))) {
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
    m_answer.stop();
    m_buffer.clear();
    Reply reply = r;
    reply.passwordSent = m_passwordSent;
    if (!r.ok) reply.why = m_denied ? Why::Rejected : m_noSftp ? Why::NoSftp : Why::Broken;
    if (const Callback done = std::exchange(m_done, nullptr)) done(reply);
}

}  // namespace qtmux
