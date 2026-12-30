#include "SshQuestion.h"

#include <QObject>
#include <QProcess>
#include <QRegularExpression>
#include <QTimer>

namespace qtmux::sshquestion {

namespace {
// Entfernt Steuerfolgen; ein Sprung des Cursors trennt Zeilen, außer am Ende, wo ConPTY nur den Cursor nachstellt.
QByteArray plain(const QByteArray &raw)
{
    QByteArray out;
    qsizetype text = 0;   // so weit reicht echter Inhalt
    for (qsizetype i = 0; i < raw.size(); ++i) {
        if (raw.at(i) != '\x1b') { out += raw.at(i); text = out.size(); continue; }
        if (++i >= raw.size()) break;
        if (raw.at(i) == ']') {
            while (++i < raw.size() && raw.at(i) != '\a' && raw.at(i) != '\x1b') {}
            if (i < raw.size() && raw.at(i) == '\x1b') ++i;   // ESC \\ als Ende
        } else if (raw.at(i) == '[') {
            while (++i < raw.size() && (raw.at(i) < '@' || raw.at(i) > '~')) {}
            if (i < raw.size() && (raw.at(i) == 'H' || raw.at(i) == 'f')) out += '\n';
        }
    }
    return out.left(text);
}
}  // namespace

QString openLine(const QByteArray &raw)
{
    const QByteArray tail = plain(raw);
    return QString::fromUtf8(tail.mid(qMax(tail.lastIndexOf('\n'), tail.lastIndexOf('\r')) + 1));
}

HostKeys hostKeys(const QByteArray &output)
{
    HostKeys k;
    // „Permanently added the … host key for IP address“ meint einen bekannten Schlüssel, darum das Anführungszeichen.
    k.unknown = output.contains("Permanently added '") || output.contains("Failed to add the host to the list of known hosts")
                || output.contains(" host key is known for ");
    // Was nach der Meldung kommt, kann schon vom Server stammen (Banner) und zählt nicht als Frage.
    const qsizetype question = output.indexOf("The authenticity of host '");
    k.asked = question >= 0;
    for (const char *taken : {"Permanently added '", "Failed to add the host to the list of known hosts"})
        if (const qsizetype at = output.indexOf(taken); at >= 0 && at < question) k.asked = false;
    k.changed = output.contains("REMOTE HOST IDENTIFICATION HAS CHANGED");
    // Über einen Zwischenrechner kann es dessen Schlüssel sein, darum der Name aus der Meldung und nicht der aus dem Profil.
    static const QRegularExpression asked(QStringLiteral("The authenticity of host '([^' \\r\\n]{1,200})"));
    static const QRegularExpression said(QStringLiteral("Permanently added '([^'\\r\\n]{1,200})'|host key is known for (\\S{1,200}) and|Host key for (\\S{1,200}) has changed"));
    const QString text = QString::fromUtf8(output);
    // Die erste Meldung ist die von ssh, was folgt, kann vom Server sein; gefragt wird je Rechner auf dem Weg, dort zählt die letzte Frage.
    if (const auto m = said.match(text); m.hasMatch()) k.host = m.captured(m.lastCapturedIndex());
    for (auto it = asked.globalMatch(text); it.hasNext();) k.host = it.next().captured(1);
    return k;
}

Other openOther(const QByteArray &raw)
{
    static const QRegularExpression hostKey(QStringLiteral("\\(yes/no(?:/\\[fingerprint\\])?\\)\\? ?$"));
    static const QRegularExpression passphrase(QStringLiteral("^Enter passphrase for .+: ?$"));
    const QString line = openLine(raw);
    return hostKey.match(line).hasMatch() ? Other::HostKey : passphrase.match(line).hasMatch() ? Other::Passphrase : Other::None;
}

std::optional<Password> openQuestion(const QByteArray &raw)
{
    // OpenSSH: „user@host's password: “ und, wenn der Server die Frage stellt, „(user@host) Password: “ (ältere ohne die Klammer).
    static const QRegularExpression own(QStringLiteral("^(.+)@([^@]+)'s password: ?$"));
    static const QRegularExpression asked(QStringLiteral("^(?:\\((.+)@([^@()]+)\\) )?password: ?$"), QRegularExpression::CaseInsensitiveOption);
    const QString text = openLine(raw);
    for (const QRegularExpression &re : {own, asked})
        if (const auto m = re.match(text); m.hasMatch()) return Password{m.captured(1), m.captured(2)};
    return std::nullopt;
}

std::optional<Target> parseConfig(const QByteArray &sshG)
{
    Target t;
    bool accepts = false, quiet = false, dns = false;
    for (const QByteArray &raw : sshG.split('\n')) {
        const QByteArray line = raw.trimmed();
        const qsizetype gap = line.indexOf(' ');
        if (gap < 0) continue;
        const QByteArray key = line.left(gap);
        const QString value = QString::fromUtf8(line.mid(gap + 1));
        if (key == "user") t.user = value;
        else if (key == "hostname") t.hostName = value;
        else if (key == "hostkeyalias") t.keyAlias = value;
        else if (key == "proxyjump" && value != u"none") t.proxied = true;
        else if (key == "stricthostkeychecking") accepts = value != u"ask" && value != u"true" && value != u"yes";
        else if (key == "verifyhostkeydns") dns = value == u"true" || value == u"yes";
        else if (key == "loglevel") quiet = value == u"QUIET" || value == u"FATAL" || value == u"ERROR";
        else if (key == "proxycommand" && value != u"none") t.proxied = true;
    }
    t.silentKeys = (accepts && quiet) || dns;
    if (t.user.isEmpty() || t.hostName.isEmpty()) return std::nullopt;
    return t;
}

void resolve(QObject *owner, const QStringList &arguments, std::function<void(std::optional<Target>)> done)
{
    auto *p = new QProcess(owner);
    const auto end = [p, done](bool ok) {
        const auto t = ok ? parseConfig(p->readAllStandardOutput()) : std::nullopt;
        p->deleteLater();
        done(t);
    };
    QObject::connect(p, &QProcess::finished, owner, [end](int code, QProcess::ExitStatus st) { end(code == 0 && st == QProcess::NormalExit); });
    QObject::connect(p, &QProcess::errorOccurred, owner, [end](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) end(false); });
    p->setStandardInputFile(QProcess::nullDevice());
    QTimer::singleShot(5000, p, &QProcess::kill);   // die Konfiguration kann Programme ausführen (`Match exec`)
    p->start(QStringLiteral("ssh"), QStringList{QStringLiteral("-G")} + arguments);
}

bool meansTarget(const Password &q, const Target &t)
{
    if (t.proxied) return false;
    return q.host.isEmpty() || (q.user == t.user && q.host.compare(t.keyAlias.isEmpty() ? t.hostName : t.keyAlias, Qt::CaseInsensitive) == 0);
}

}  // namespace qtmux::sshquestion
