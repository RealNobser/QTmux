#include "SftpClient.h"
#include "SshBackend.h"

#include <QFileInfo>
#include <QUrl>
#include <QTimer>

namespace qtmux {

SftpClient::SftpClient(QObject *parent) : QObject(parent) {
    connect(&m_pty, &Pty::readyRead, this, &SftpClient::onData);
    connect(&m_pty, &Pty::finished, this, &SftpClient::onFinished);
}

SftpClient::~SftpClient() { m_pty.terminate(); }

void SftpClient::setBusy(bool b) {
    if (b == m_busy) return;
    m_busy = b;
    emit busyChanged();
}

void SftpClient::setStatus(const QString &s) {
    if (s == m_status) return;
    m_status = s;
    emit statusChanged();
}

void SftpClient::setKeyAlarm(bool on) {
    if (on == m_keyAlarm) return;
    m_keyAlarm = on;
    emit keyAlarmChanged();
}

QString SftpClient::foreign(const QString &text, int most) {
    QString s;
    for (const QChar c : text.left(most + 1)) {
        const auto k = c.category();   // Format: auch die Zeichen, die die Schreibrichtung umkehren
        s += k == QChar::Other_Control || k == QChar::Other_Format || k == QChar::Separator_Line || k == QChar::Separator_Paragraph ? QChar(u' ') : c;
    }
    if (s.size() <= most) return s;
    s.truncate(most - 1);
    if (s.back().isHighSurrogate()) s.chop(1);
    return s + QChar(0x2026);
}

QString SftpClient::remoteJoin(const QString &base, const QString &name) {
    if (name.startsWith(QLatin1Char('/'))) return name;
    QString b = base.isEmpty() ? QStringLiteral(".") : base;
    if (!b.endsWith(QLatin1Char('/'))) b += QLatin1Char('/');
    return b + name;
}

void SftpClient::connectTo(const QString &host, int port, const QString &user,
                           const QString &identity, const QString &password) {
    setKeyAlarm(false);
    if (host.isEmpty()) { emit error(tr("Kein Host angegeben.")); return; }
    if (m_pty.isRunning()) close();
    m_host = host;

    dropPassword();
    m_passwordPending = !password.isEmpty();
    if (m_passwordPending) m_password = password;
    m_passwordSent = false;
    m_closing = false;
    const QString target = user.isEmpty() ? host : user + QLatin1Char('@') + host;
    // sftp trennt am ersten Doppelpunkt Rechner und Pfad (nicht, wenn er vorn steht) und nimmt eckige Klammern ab, `ssh -G` tut beides nicht:
    // Dann spräche die Antwort über einen anderen Rechner, und das Passwort geht nicht von selbst hinaus.
    m_targetState = target.indexOf(QLatin1Char(':')) > 0 || target.contains(QLatin1Char('[')) ? TargetState::Unknown : TargetState::NotAsked;
    m_hostKeys = {};
    const int attempt = ++m_attempt;
    SshBackend ssh;
    ssh.setHost(host);
    ssh.setPort(port);
    ssh.setUser(user);
    ssh.setIdentityFile(identity);
    ssh.setOptionsForTest(m_options);
    // Mit denselben Angaben, mit denen sftp ssh ruft: Die Konfiguration kann nach der Art der Sitzung unterscheiden (`Match sessiontype`).
    m_targetArgs = QStringList{QStringLiteral("-oPermitLocalCommand=no"), QStringLiteral("-oClearAllForwardings=yes"), QStringLiteral("-oLogLevel=INFO"), QStringLiteral("-s")}
                   + ssh.targetArguments() + QStringList{QStringLiteral("sftp")};
    m_connected = false;
    m_entries.clear();
    emit entriesChanged();

    QStringList args = m_options;
#ifndef Q_OS_WIN
    args << QStringLiteral("-S") << QStringLiteral("ssh");   // dasselbe ssh, das nach dem Ziel gefragt wird
#endif
    if (port > 0 && port != 22) args << QStringLiteral("-P") << QString::number(port);
    if (!identity.isEmpty()) args << QStringLiteral("-i") << identity;
    // Ob ssh einen unbekannten Hostschlüssel annimmt, entscheidet die Konfiguration des Menschen, wie in einer SSH-Sitzung. Was ssh dazu
    // meldet, braucht QTmux in jedem Fall: Das Passwort geht nur an einen Schlüssel, der schon vorher bekannt war.
    args << QStringLiteral("-o") << QStringLiteral("LogLevel=INFO");
    // `--`: Ein Rechnername wird nie als Option gelesen (wie in SshBackend::targetArguments).
    args << QStringLiteral("--") << target;

    m_cmd = Cmd::Connect;
    m_buf.clear();
    setBusy(true);
    setStatus(tr("Verbinde mit %1 …").arg(host));
    if (!m_wire && !m_pty.start(QStringLiteral("sftp"), args, 80, 24)) {
        setBusy(false);
        emit error(tr("sftp konnte nicht gestartet werden."));
        return;
    }
    // Sicherheitsnetz gegen hängende Verbindungen.
    QTimer::singleShot(25000, this, [this, attempt]() {
        if (attempt == m_attempt && !m_connected && m_pty.isRunning()) {
            fail(tr("Zeitüberschreitung beim Verbindungsaufbau."));
        }
    });
}

void SftpClient::startCommand(Cmd c, const QByteArray &line) {
    m_cmd = c;
    m_buf.clear();
    setBusy(true);
    if (!line.isEmpty()) send(line + '\n');
}

void SftpClient::onData(const QByteArray &data) {
    m_buf.append(data);
    m_received += data.size();
    if (m_cmd == Cmd::Connect) {   // vor dem Kappen, und einmal gemeldet bleibt gemeldet
        const auto k = sshquestion::hostKeys(m_buf);
        m_hostKeys.unknown |= k.unknown;
        m_hostKeys.changed |= k.changed;
        if (!k.host.isEmpty()) m_hostKeys.host = k.host;
    }
    if (m_buf.size() > 1 << 20) m_buf = m_buf.right(1 << 20);   // Wildwuchs kappen

    if (m_cmd == Cmd::Connect) {
        if (terminalMode() == Pty::Mode::Unknown) { m_password.fill(QChar(0)); m_password.clear(); }   // wird dort nie gesendet
        onLoginQuestion();
    }
    // Vor der Anmeldung zählt nur die offene Zeile: Im Banner des Rechners kann dasselbe stehen.
    if (m_cmd == Cmd::Connect) {
        if (sshquestion::openLine(m_buf.right(512)) == QLatin1String("sftp> ")) handlePrompt();
        return;
    }
    // Ein Befehl gilt als fertig, sobald der nächste sftp>-Prompt erscheint.
    if (m_buf.contains("sftp> ")) handlePrompt();
}

void SftpClient::onLoginQuestion() {
    const auto question = sshquestion::openQuestion(m_buf.right(512));
    if (!question) {
        // Eintippen kann hier niemand: sagen, was hilft, statt bis zur Frist zu warten.
        const auto other = sshquestion::openOther(m_buf.right(512));
        if (other == sshquestion::Other::HostKey)
            fail(unknownKeyText());
        else if (other == sshquestion::Other::Passphrase)
            fail(tr("Ihr Schlüssel ist mit einer Passphrase geschützt. Laden Sie ihn zuerst in den ssh-agent."));
        else
            watchForOtherQuestion();
        return;
    }
    // ssh verbirgt die Eingabe, wenn es nach einem Passwort fragt.
    const Pty::Mode mode = terminalMode();
    if (mode == Pty::Mode::Raw || (mode == Pty::Mode::Line && !m_pty.hidesInput())) return;
    if (mode == Pty::Mode::Unknown) {
        fail(tr("Der Rechner fragt nach einem Passwort. Unter Windows trägt QTmux es nicht ein. Melden Sie sich mit einem Schlüssel an."));
        return;
    }
    if (m_passwordSent) { fail(tr("Der Rechner hat das Passwort abgelehnt.")); return; }
    if (!m_passwordPending) {
        fail(tr("Der Rechner fragt nach einem Passwort. Im Profil steht keins, oder der Vault ist gesperrt."));
        return;
    }
    if (m_hostKeys.changed) { fail(changedKeyText()); return; }
    if (m_hostKeys.unknown) { fail(unknownKeyText()); return; }
    if (m_targetState == TargetState::Known && !m_target.proxied && m_target.silentKeys) {
        fail(tr("Ihre ssh-Konfiguration nimmt neue Schlüssel an, ohne es zu melden. QTmux sendet das Passwort dann nicht. Melden Sie sich mit einem Schlüssel an."));
        return;
    }
    switch (m_targetState) {
    case TargetState::NotAsked:
        m_targetState = TargetState::Asking;
        sshquestion::resolve(this, m_targetArgs, [this, attempt = m_attempt](std::optional<sshquestion::Target> t) {
            if (attempt != m_attempt || m_cmd != Cmd::Connect) return;
            m_targetState = t ? TargetState::Known : TargetState::Unknown;
            if (t) m_target = *t;
            onLoginQuestion();   // steht die Frage noch da?
        });
        return;
    case TargetState::Asking:
        return;
    case TargetState::Known:
        if (m_target.proxied) {
            fail(tr("Die Verbindung läuft über einen Zwischenrechner, dort trägt QTmux kein Passwort ein. Melden Sie sich mit einem Schlüssel an."));
            return;
        }
        if (sshquestion::meansTarget(*question, m_target)) break;
        [[fallthrough]];
    case TargetState::Unknown:
        fail(tr("QTmux konnte nicht feststellen, ob die Frage vom richtigen Rechner kommt. Das Passwort wurde nicht gesendet."));
        return;
    }
    // Genau einmal (kein zweiter Versuch von selbst, kein Lockout).
    QByteArray pw = m_password.toUtf8() + '\n';
    dropPassword();
    m_passwordSent = true;
    m_buf.clear();
    send(pw);
    pw.fill(0);
}

void SftpClient::send(const QByteArray &data) {
    if (m_wire) m_wire(data);
    else m_pty.write(data);
}

Pty::Mode SftpClient::terminalMode() const { return m_modeForTest ? *m_modeForTest : m_pty.mode(); }

// Eine offene Zeile, die niemand beantwortet (Code, PIN, anderer Wortlaut). Kurz gewartet, denn auch eine bekannte Frage kommt in Stücken an.
// Ob seither etwas kam, sagt nur die Summe: Der gekappte Puffer bleibt gleich lang.
void SftpClient::watchForOtherQuestion() {
    const QString line = sshquestion::openLine(m_buf.right(512)).trimmed();
    if (line.isEmpty()) return;
    QTimer::singleShot(1000, this, [this, attempt = m_attempt, received = m_received, line]() {
        if (attempt != m_attempt || m_cmd != Cmd::Connect || received != m_received) return;
        if (m_pty.hidesInput() || line.endsWith(QLatin1Char(':')) || line.endsWith(QLatin1Char('?')))
            fail(tr("Der Rechner stellt eine Frage, die der SFTP-Browser nicht beantworten kann. Melden Sie sich mit einem Schlüssel an."));
    });
}

QString SftpClient::keyHost() const { return foreign(m_hostKeys.host.isEmpty() ? m_host : m_hostKeys.host, 100); }

QString SftpClient::unknownKeyText() const {
    return tr("Der Schlüssel von „%1“ ist noch nicht bestätigt. Verbinden Sie sich zuerst einmal per SSH und vergleichen Sie ihn dort.").arg(keyHost());
}

QString SftpClient::changedKeyText() const {
    return tr("Warnung: „%1“ meldet sich mit einem anderen Schlüssel als bisher. Vielleicht wurde der Rechner neu eingerichtet, vielleicht lenkt jemand die Verbindung um. Fragen Sie nach, wer ihn betreut, bevor Sie etwas ändern.").arg(keyHost());
}

void SftpClient::dropPassword() {
    m_passwordPending = false;
    m_password.fill(QChar(0));
    m_password.clear();
}

void SftpClient::fail(const QString &message) {
    // Hat sich der Hostschlüssel geändert, ist das der Satz, den der Mensch braucht, woran auch immer die Anmeldung hängt.
    const bool alarm = m_cmd == Cmd::Connect && m_hostKeys.changed;
    close();
    if (alarm) setKeyAlarm(true);
    emit error(alarm ? changedKeyText() : message);
}

void SftpClient::handlePrompt() {
    const QString out = QString::fromUtf8(m_buf);
    const QString low = out.toLower();
    auto hasError = [&]() {
        return low.contains(QStringLiteral("no such file"))
            || low.contains(QStringLiteral("not found"))
            || low.contains(QStringLiteral("permission denied"))
            || low.contains(QStringLiteral("couldn't"))
            || low.contains(QStringLiteral("can't"));
    };

    switch (m_cmd) {
    case Cmd::Connect:
        dropPassword();   // angemeldet, gebraucht oder nicht
        m_connected = true;
        emit connectedChanged();
        setStatus(tr("Verbunden."));
        startCommand(Cmd::Pwd, "pwd");
        return;
    case Cmd::Pwd: {
        // "Remote working directory: /home/user"
        const int i = out.indexOf(QStringLiteral("working directory:"));
        if (i >= 0) {
            QString path = out.mid(i + 18).trimmed();
            const int nl = path.indexOf(QLatin1Char('\n'));
            if (nl >= 0) path = path.left(nl);
            m_currentPath = path.trimmed();
        }
        if (m_currentPath.isEmpty()) m_currentPath = QStringLiteral("/");
        emit currentPathChanged();
        startCommand(Cmd::List, "ls -la");
        return;
    }
    case Cmd::List:
        m_entries = parseListing(out);
        emit entriesChanged();
        setStatus(tr("%n Einträge", "", int(m_entries.size())));
        break;
    case Cmd::Cd:
        if (hasError()) {
            emit error(tr("Verzeichniswechsel fehlgeschlagen: %1").arg(foreign(m_pendingPath, 200)));
        } else {
            m_currentPath = m_pendingPath;
            emit currentPathChanged();
            startCommand(Cmd::List, "ls -la");
            return;
        }
        break;
    case Cmd::Download:
        if (hasError()) emit transferFinished(false, tr("Download fehlgeschlagen."));
        else { emit transferFinished(true, tr("Heruntergeladen: %1").arg(m_pendingPath));
               setStatus(tr("Heruntergeladen: %1").arg(m_pendingPath)); }
        break;
    case Cmd::Upload:
        if (hasError()) emit transferFinished(false, tr("Upload fehlgeschlagen."));
        else { emit transferFinished(true, tr("Hochgeladen: %1").arg(m_pendingPath));
               startCommand(Cmd::List, "ls -la"); return; }   // Liste auffrischen
        break;
    case Cmd::None:
        break;
    }
    m_cmd = Cmd::None;
    setBusy(false);
}

void SftpClient::onFinished(int) {
    const bool wasConnected = m_connected;
    m_connected = false;
    dropPassword();
    m_cmd = Cmd::None;
    setBusy(false);
    emit connectedChanged();
    if (m_closing) { m_closing = false; return; }   // selbst beendet, der Grund steht schon da
    if (!wasConnected) {
        // Vor dem ersten Prompt beendet → Authentifizierung/Verbindung scheiterte.
        if (m_hostKeys.changed) { setKeyAlarm(true); emit error(changedKeyText()); return; }
        if (m_hostKeys.unknown) { emit error(unknownKeyText()); return; }
        QString detail = QString::fromUtf8(m_buf).trimmed();
        const int nl = detail.lastIndexOf(QLatin1Char('\n'));
        if (nl >= 0) detail = detail.mid(nl + 1).trimmed();
        emit error(detail.isEmpty() ? tr("Verbindung fehlgeschlagen.") : foreign(detail, 300));
    } else {
        setStatus(tr("Verbindung geschlossen."));
        emit error(tr("Verbindung geschlossen."));   // löst eine ältere Meldung ab
    }
}

void SftpClient::refresh() {
    if (m_connected && !m_busy) startCommand(Cmd::List, "ls -la");
}

void SftpClient::cd(const QString &name) {
    if (!m_connected || m_busy || name.isEmpty()) return;
    m_pendingPath = remoteJoin(m_currentPath, name);
    startCommand(Cmd::Cd, "cd \"" + m_pendingPath.toUtf8() + "\"");
}

void SftpClient::cdUp() {
    if (!m_connected || m_busy) return;
    QString p = m_currentPath;
    while (p.endsWith(QLatin1Char('/')) && p.size() > 1) p.chop(1);
    const int slash = p.lastIndexOf(QLatin1Char('/'));
    QString parent = slash <= 0 ? QStringLiteral("/") : p.left(slash);
    if (parent == m_currentPath) return;
    m_pendingPath = parent;
    startCommand(Cmd::Cd, "cd \"" + parent.toUtf8() + "\"");
}

void SftpClient::download(const QString &name, const QString &localDir) {
    if (!m_connected || m_busy || name.isEmpty()) return;
    QString dir = localDir;
    if (dir.startsWith(QStringLiteral("file://"))) dir = QUrl(dir).toLocalFile();
    const QString remote = remoteJoin(m_currentPath, name);
    QString local = dir;
    if (!local.endsWith(QLatin1Char('/'))) local += QLatin1Char('/');
    local += name;
    m_pendingPath = local;
    setStatus(tr("Lade herunter: %1 …").arg(name));
    startCommand(Cmd::Download,
                 "get \"" + remote.toUtf8() + "\" \"" + local.toUtf8() + "\"");
}

void SftpClient::upload(const QString &localPath) {
    if (!m_connected || m_busy || localPath.isEmpty()) return;
    QString local = localPath;
    if (local.startsWith(QStringLiteral("file://"))) local = QUrl(local).toLocalFile();
    const QString base = QFileInfo(local).fileName();
    const QString remote = remoteJoin(m_currentPath, base);
    m_pendingPath = remote;
    setStatus(tr("Lade hoch: %1 …").arg(base));
    startCommand(Cmd::Upload,
                 "put \"" + local.toUtf8() + "\" \"" + remote.toUtf8() + "\"");
}

void SftpClient::close() {
    if (m_pty.isRunning()) {
        if (m_connected) m_pty.write("bye\n");   // höflich beenden, aber nie als Antwort auf eine Frage …
        m_closing = true;
        m_pty.terminate();      // … und sicher aufräumen
    }
    m_cmd = Cmd::None;
    dropPassword();
    if (m_connected) { m_connected = false; emit connectedChanged(); }
    setBusy(false);
}

// --- ls -la-Parsing (statisch, Gui-frei, in tst_sftp testbar) ----------------
QVariantList SftpClient::parseListing(const QString &output) {
    QVariantList out;
    const QStringList lines = output.split(QLatin1Char('\n'));
    for (const QString &raw : lines) {
        const QString line = raw.trimmed();
        if (line.isEmpty()) continue;
        // Erstes Zeichen muss ein gültiger Dateityp sein (Perms-Block), sonst keine
        // Listenzeile (Echo „ls -la", „sftp> ", Fehlertexte werden so übersprungen).
        const QChar t = line.at(0);
        if (t != QLatin1Char('d') && t != QLatin1Char('-') && t != QLatin1Char('l')
            && t != QLatin1Char('b') && t != QLatin1Char('c') && t != QLatin1Char('p')
            && t != QLatin1Char('s'))
            continue;
        const QStringList tok = line.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        if (tok.size() < 9) continue;
        if (tok.first().size() < 10) continue;       // Perms-Block "drwxr-xr-x"
        bool ok = false;
        const qlonglong size = tok.at(4).toLongLong(&ok);
        if (!ok) continue;                            // Feld 4 ist die Größe
        QString name = QStringList(tok.mid(8)).join(QLatin1Char(' '));
        const bool isLink = (t == QLatin1Char('l'));
        if (isLink) {                                 // "name -> target" → nur Name
            const int arrow = name.indexOf(QStringLiteral(" -> "));
            if (arrow >= 0) name = name.left(arrow);
        }
        if (name == QStringLiteral(".") || name == QStringLiteral("..")) continue;
        QVariantMap e;
        e[QStringLiteral("name")] = name;
        e[QStringLiteral("size")] = size;
        e[QStringLiteral("isDir")] = (t == QLatin1Char('d'));
        e[QStringLiteral("isLink")] = isLink;
        out.append(e);
    }
    return out;
}

} // namespace qtmux
