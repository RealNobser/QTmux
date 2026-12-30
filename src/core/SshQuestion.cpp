#include "SshQuestion.h"

#include <QRegularExpression>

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

std::optional<Password> openQuestion(const QByteArray &raw)
{
    const QByteArray tail = plain(raw);
    const QByteArray line = tail.mid(qMax(tail.lastIndexOf('\n'), tail.lastIndexOf('\r')) + 1);
    // OpenSSH: „user@host's password: “ und, wenn der Server die Frage stellt, „(user@host) Password: “ (ältere ohne die Klammer).
    static const QRegularExpression own(QStringLiteral("^(.+)@([^@]+)'s password: ?$"));
    static const QRegularExpression asked(QStringLiteral("^(?:\\((.+)@([^@()]+)\\) )?password: ?$"), QRegularExpression::CaseInsensitiveOption);
    const QString text = QString::fromUtf8(line);
    for (const QRegularExpression &re : {own, asked})
        if (const auto m = re.match(text); m.hasMatch()) return Password{m.captured(1), m.captured(2)};
    return std::nullopt;
}

std::optional<Target> parseConfig(const QByteArray &sshG)
{
    Target t;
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
        else if (key == "proxycommand" && value != u"none") t.proxied = true;
    }
    if (t.user.isEmpty() || t.hostName.isEmpty()) return std::nullopt;
    return t;
}

bool meansTarget(const Password &q, const Target &t)
{
    if (t.proxied) return false;
    return q.host.isEmpty() || (q.user == t.user && q.host.compare(t.keyAlias.isEmpty() ? t.hostName : t.keyAlias, Qt::CaseInsensitive) == 0);
}

}  // namespace qtmux::sshquestion
