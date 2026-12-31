#include <QtTest>
#include "TestSpeaks.h"
#include <QElapsedTimer>
#include <QHash>
#include <QProcess>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QThread>

#if defined(Q_OS_UNIX)
#  include <dirent.h>
#  include <unistd.h>
#endif
#if defined(Q_OS_LINUX)
#  include <fstream>
#  include <string>
#endif

#if defined(Q_OS_WIN)
#  include <windows.h>
#endif
#include <algorithm>
#include <cstdio>

#include "ProcessInfo.h"

// procinfo::tcpClientBelongsTo (QTMUX-162): Gehört der TCP-Client am Port X zum
// Prozessbaum unter einer gegebenen Wurzel? Gemessen an einem echten Kindprozess (dieses
// Programm selbst in einer Hilfsrolle), der sich mit einem Server im Test verbindet.
//
// Hilfsrollen (Umgebung): QTMUX_PROCOWNER_CONNECT=<port> verbindet und wartet;
// QTMUX_PROCOWNER_IDLE=1 wartet nur (unbeteiligter Prozess);
// QTMUX_PROCOWNER_ORPHAN=1 startet einen Wartenden, nennt dessen PID und endet.
namespace {

int helperMain() {
    const QByteArray port = qgetenv("QTMUX_PROCOWNER_CONNECT");
    QTcpSocket s;
    if (!port.isEmpty()) {
        s.connectToHost(QHostAddress::LocalHost, static_cast<quint16>(port.toUInt()));
        if (!s.waitForConnected(5000)) return 2;
        s.write("x");
        s.waitForBytesWritten(2000);
    }
    // Warten, bis der Test uns beendet (höchstens 30 s).
    for (int i = 0; i < 300; ++i) QThread::msleep(100);
    return 0;
}

// Ein Kindprozess wird auch dann beendet und abgewartet, wenn ein Vergleich vorher scheitert
// (sonst „QProcess: Destroyed while process … is still running“).
struct KillAndWait {
    static void cleanup(QProcess *p) {
        if (!p) return;
        if (p->state() != QProcess::NotRunning) {
            p->kill();
            p->waitForFinished(5000);
        }
        delete p;
    }
};
using ChildProcess = QScopedPointer<QProcess, KillAndWait>;

#if defined(Q_OS_LINUX)
// Diagnose für den CI-Lauf, unabhängig vom Produktcode: die Zeilen der Kernel-Tabellen mit
// dem Client-Port und die Socket-Einträge des Clients. Keine Pfade, keine Rechnernamen.
void printLinuxDiagnosis(qint64 clientPid, quint16 clientPort, quint16 serverPort) {
    const QByteArray portHex = ":" + QByteArray::number(clientPort, 16).toUpper().rightJustified(4, '0');
    qInfo("Diagnose: Client-Port %u (%s), Server-Port %u", clientPort, portHex.constData() + 1, serverPort);
    for (const char *table : {"/proc/net/tcp", "/proc/net/tcp6"}) {
        std::ifstream in(table);
        std::string line;
        while (std::getline(in, line)) {
            if (line.find(portHex.constData()) != std::string::npos)
                qInfo("Diagnose %s: %s", table + 10, QByteArray(line.c_str()).simplified().constData());
        }
    }
    const QByteArray dir = "/proc/" + QByteArray::number(clientPid) + "/fd";
    if (DIR *d = ::opendir(dir.constData())) {
        while (dirent *e = ::readdir(d)) {
            char buf[128];
            const ssize_t n = ::readlink((dir + '/' + e->d_name).constData(), buf, sizeof(buf) - 1);
            if (n > 0 && QByteArray(buf, n).startsWith("socket:"))
                qInfo("Diagnose fd %s -> %s", e->d_name, QByteArray(buf, n).constData());
        }
        ::closedir(d);
    } else {
        qInfo("Diagnose: fd-Verzeichnis des Clients nicht lesbar");
    }
}
#endif

} // namespace

class TestProcOwner : public QObject {
    Q_OBJECT

    static QProcess *spawn(const QByteArray &var, const QByteArray &value) {
        auto *p = new QProcess;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QString::fromLatin1(var), QString::fromLatin1(value));
        // Sonst nähme das Ende dieses Helfers unter Windows den Verwaisten mit (WinTestChildren.cpp).
        if (var == "QTMUX_PROCOWNER_ORPHAN") env.insert(QStringLiteral("QTMUX_TEST_NO_JOB"), QStringLiteral("1"));
        p->setProcessEnvironment(env);
        p->start(QCoreApplication::applicationFilePath(), {});
        return p;
    }

private slots:
    void belongsToItsTreeOnly() {
#if !defined(Q_OS_MACOS) && !defined(Q_OS_LINUX) && !defined(Q_OS_WIN)
        QSKIP("Prozessliste auf dieser Plattform nicht lesbar");
#endif
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        const quint16 serverPort = server.serverPort();

        ChildProcess client(spawn("QTMUX_PROCOWNER_CONNECT", QByteArray::number(serverPort)));
        ChildProcess idle(spawn("QTMUX_PROCOWNER_IDLE", "1"));
        QVERIFY(client->waitForStarted(5000));
        QVERIFY(idle->waitForStarted(5000));
        QVERIFY(server.waitForNewConnection(10000));
        QTcpSocket *peer = server.nextPendingConnection();
        QVERIFY(peer);
        const quint16 clientPort = peer->peerPort();
        const qint64 clientPid = client->processId();

        // Gegenprobe mit der alten Suche: dieselbe Verbindung, derselbe Prozess. Unabhängig
        // ist dabei der Vergleich mit der PID, die QProcess meldet. ⚠️ Unter Windows ist
        // tcpClientBelongsTo selbst aus pidOfTcpClient + ancestorPids gebaut; die Prüfungen
        // im Baum sind dort also keine unabhängige Gegenprobe, sondern nur die
        // Ja-/Nein-Fälle derselben Mechanik.
#if defined(Q_OS_LINUX)
        printLinuxDiagnosis(clientPid, clientPort, serverPort);
#endif
        QElapsedTimer t;
        t.start();
        QCOMPARE(qtmux::procinfo::pidOfTcpClient(clientPort, serverPort), clientPid);
        const qint64 searchNs = t.nsecsElapsed();

        t.restart();
        QVERIFY(qtmux::procinfo::tcpClientBelongsTo(clientPid, clientPort, serverPort));
        const qint64 checkNs = t.nsecsElapsed();
        // Der Test ist Vorfahr des Clients: auch das ist „im Baum“. Das ist der Fall im
        // Betrieb (Wurzel = Shell der Session, Client = ihr Nachfahre).
        t.restart();
        QVERIFY(qtmux::procinfo::tcpClientBelongsTo(QCoreApplication::applicationPid(), clientPort, serverPort));
        const qint64 treeNs = t.nsecsElapsed();
        // Ein unbeteiligter Prozess, ein falscher Port, eine ungültige Wurzel: nein.
        QVERIFY(!qtmux::procinfo::tcpClientBelongsTo(idle->processId(), clientPort, serverPort));
        QVERIFY(!qtmux::procinfo::tcpClientBelongsTo(clientPid, static_cast<quint16>(clientPort + 1), serverPort));
        QVERIFY(!qtmux::procinfo::tcpClientBelongsTo(clientPid, clientPort, static_cast<quint16>(serverPort + 1)));
        QVERIFY(!qtmux::procinfo::tcpClientBelongsTo(0, clientPort, serverPort));
        // Ungünstigster Fall der alten Suche: niemand hält den Port, alle Prozesse samt
        // Deskriptoren werden angesehen (so läuft sie bei jedem Fehlgriff).
        t.restart();
        QCOMPARE(qtmux::procinfo::pidOfTcpClient(static_cast<quint16>(clientPort + 1), serverPort), qint64(-1));
        const qint64 fullSearchNs = t.nsecsElapsed();
        qInfo("Suche über alle Prozesse: %lld µs (Treffer), %lld µs (voll); Prüfung im Baum: "
              "%lld µs (Wurzel hält den Socket), %lld µs (Nachfahre hält ihn)",
              searchNs / 1000, fullSearchNs / 1000, checkNs / 1000, treeNs / 1000);

    }

    // Windows vergibt Prozessnummern neu, und ein Kind nennt seine Eltern über deren Ende hinaus.
    // Ein Elternprozess zählt darum nur, wenn er nachweislich nicht nach dem Kind gestartet ist.
    void parentMustNotBeYoungerThanItsChild() {
        using qtmux::procinfo::detail::ProcessNode;
        QHash<qint64, ProcessNode> all{{10, {1, 100}}, {20, {10, 200}}, {30, {20, 300}}, {40, {30, 300}}};
        const auto chain = [&all](qint64 pid) {
            return qtmux::procinfo::detail::ancestorsByStart(pid, [&all](qint64 p) -> std::optional<ProcessNode> {
                if (!all.contains(p)) return std::nullopt;
                return all.value(p);
            });
        };
        QCOMPARE(chain(40), (QList<qint64>{40, 30, 20, 10}));   // auch bei gleicher Startzeit
        // Nummer 20 ist neu vergeben: jünger als das Kind 30. Die Kette endet davor, die Shell 10
        // (und jede Sitzung über dem neuen Prozess) gehört nicht dazu.
        all[20] = {10, 301};
        QCOMPARE(chain(40), (QList<qint64>{40, 30}));
        QCOMPARE(chain(20), (QList<qint64>{20, 10}));
        // Startzeit nicht lesbar, am Elternprozess oder am Kind: nicht zugeordnet.
        all[20] = {10, 0};
        QCOMPARE(chain(40), (QList<qint64>{40, 30}));
        QCOMPARE(chain(20), QList<qint64>{20});
        // Elternprozess beendet, Nummer frei.
        all.remove(20);
        QCOMPARE(chain(40), (QList<qint64>{40, 30}));
        // Ein Kreis endet, ungültige Nummern ergeben nichts.
        all = {{1, {2, 5}}, {2, {1, 5}}};
        QCOMPARE(chain(1), (QList<qint64>{1, 2}));
        QCOMPARE(chain(99), QList<qint64>{99});
        QVERIFY(chain(0).isEmpty() && chain(-1).isEmpty());
    }

    // Am echten System: Der Test ist Vorfahr seines Kindes, das Kind nicht seiner. Unter Windows
    // läuft das über die gelesenen Startzeiten; wären sie nicht lesbar, fehlte der Test in der Kette.
    void realChildFindsItsParent() {
        ChildProcess child(spawn("QTMUX_PROCOWNER_IDLE", "1"));
        QVERIFY(child->waitForStarted(5000));
        const qint64 me = QCoreApplication::applicationPid(), it = child->processId();
        const QList<qint64> chain = qtmux::procinfo::ancestorPids(it);
        QCOMPARE(chain.value(0), it);
        QCOMPARE(chain.value(1), me);
        QVERIFY(!qtmux::procinfo::ancestorPids(me).contains(it));
    }

    // Die andere Richtung: Was beim Schließen eines Terminals mit beendet wird. Unter Windows darf ein
    // Prozess nicht dazugehören, nur weil die Shell die Nummer seines beendeten Elternprozesses bekam.
    void descendantsMustNotBeOlderThanTheirParent() {
        using qtmux::procinfo::detail::ProcessNode;
        QHash<qint64, ProcessNode> all;
        const auto sorted = [](QList<qint64> l) { std::sort(l.begin(), l.end()); return l; };
        const auto proven = [&] { return sorted(qtmux::procinfo::detail::descendantsByStart(10, all).proven); };
        const auto unclear = [&] { return sorted(qtmux::procinfo::detail::descendantsByStart(10, all).unclear); };
        // Shell 10; Kind 20 mit Enkel 30 und Urenkel 40; Kind 21 mit derselben Startzeit wie die Shell.
        const QHash<qint64, ProcessNode> own{{10, {1, 1000}}, {20, {10, 1100}}, {21, {10, 1000}}, {30, {20, 1200}}, {40, {30, 1200}}, {99, {1, 1500}}};
        all = own;
        QCOMPARE(proven(), (QList<qint64>{20, 21, 30, 40}));
        QCOMPARE(unclear(), QList<qint64>());
        // Die Anmeldesitzung: Ihr Elternprozess 10 ist lange tot, die Shell bekam seine Nummer. Auch was
        // unter ihr NACH der Shell gestartet ist, gehört nicht dazu.
        all.insert(50, {10, 5});
        all.insert(51, {50, 1300});
        all.insert(52, {51, 1400});
        QCOMPARE(proven(), (QList<qint64>{20, 21, 30, 40}));
        QCOMPARE(unclear(), QList<qint64>());
        // Dasselbe eine Ebene tiefer: Die neu vergebene Nummer ist die eines Kindes.
        all = own;
        all.insert(60, {30, 1199});
        all.insert(61, {60, 1300});
        QCOMPARE(proven(), (QList<qint64>{20, 21, 30, 40}));
        // Startzeit eines Kindes nicht lesbar: nicht belegt, auch nichts darunter, aber gemeldet.
        all = own;
        all[20].started = 0;
        QCOMPARE(proven(), QList<qint64>{21});
        QCOMPARE(unclear(), QList<qint64>{20});
        // Die der Shell nicht lesbar: nichts ist belegt.
        all = own;
        all[10].started = 0;
        QCOMPARE(proven(), QList<qint64>());
        QCOMPARE(unclear(), (QList<qint64>{20, 21}));
        // Ein Kreis endet, eine unbekannte Wurzel hat nichts Belegtes.
        all = {{10, {20, 5}}, {20, {10, 5}}};
        QCOMPARE(proven(), QList<qint64>{20});
        all = {{20, {10, 5}}};
        QCOMPARE(proven(), QList<qint64>());
    }

    // Nur eine Verbindung, die nachweislich von beiden Seiten steht, zählt als bestehend.
    void onlyAProvenConnectionCounts() {
        using qtmux::procinfo::peerProvenConnected;
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        QTcpSocket client;
        client.connectToHost(QHostAddress::LocalHost, server.serverPort());
        QVERIFY(client.waitForConnected(5000));
        QVERIFY(server.waitForNewConnection(5000));
        const QScopedPointer<QTcpSocket> peer(server.nextPendingConnection());
        QVERIFY(peer);
        QVERIFY(peerProvenConnected(peer->socketDescriptor()));
        QVERIFY(peerProvenConnected(peer->socketDescriptor()));   // liest nichts weg
        QVERIFY(!peerProvenConnected(-1));
        // Ungelesenes verdeckt, was danach kommt: nicht festzustellen, also nein.
        client.write("x");
        QVERIFY(client.waitForBytesWritten(5000));
        // Ohne Ereignisschleife warten: Sie läse es weg.
        for (int i = 0; i < 100 && peerProvenConnected(peer->socketDescriptor()); ++i) QThread::msleep(20);
        QVERIFY(!peerProvenConnected(peer->socketDescriptor()));
        QTRY_COMPARE(peer->bytesAvailable(), 1);
        QVERIFY(peerProvenConnected(peer->socketDescriptor()));
        const qintptr fd = peer->socketDescriptor();
        client.disconnectFromHost();
        if (client.state() != QAbstractSocket::UnconnectedState) QVERIFY(client.waitForDisconnected(5000));
        // Ohne Ereignisschleife warten: Sie schlösse den Deskriptor.
        for (int i = 0; i < 100 && peerProvenConnected(fd); ++i) QThread::msleep(20);
        QVERIFY(!peerProvenConnected(fd));
    }

    void existsFollowsTheProcess() {
        QVERIFY(qtmux::procinfo::exists(QCoreApplication::applicationPid()));
        QVERIFY(!qtmux::procinfo::exists(-1));
        ChildProcess child(spawn("QTMUX_PROCOWNER_IDLE", "1"));
        QVERIFY(child->waitForStarted(5000));
        const qint64 pid = child->processId();
        QVERIFY(qtmux::procinfo::exists(pid));
        child->kill();
        QVERIFY(child->waitForFinished(5000));
        QTRY_VERIFY(!qtmux::procinfo::exists(pid));
    }

    void realChildIsADescendant() {
        ChildProcess child(spawn("QTMUX_PROCOWNER_IDLE", "1"));
        QVERIFY(child->waitForStarted(5000));
        const qint64 me = QCoreApplication::applicationPid(), it = child->processId();
        QVERIFY(qtmux::procinfo::descendantPids(me).contains(it));
        QCOMPARE(qtmux::procinfo::below(me), qtmux::procinfo::Below::Proven);
        QVERIFY(!qtmux::procinfo::descendantPids(it).contains(me));
#if !defined(Q_OS_WIN)   // dort kann eine Konsole als Kind dazukommen
        QCOMPARE(qtmux::procinfo::below(it), qtmux::procinfo::Below::Nothing);
#endif
    }

    // Windows, an echten Prozessen: Ein Prozess, dessen Elternprozess beendet ist. Dass ausgerechnet eine
    // Shell dessen Nummer bekommt, lässt sich nicht herbeiführen; der Test setzt darum Nummer und Startzeit
    // der „Shell“ selbst ein. Beendet wird hier nur, was der Test gestartet hat.
    void orphanBelongsToNobodyWhoStartedLater() {
#if !defined(Q_OS_WIN)
        QSKIP("nur Windows: anderswo hängt das System Waisen selbst um");
#else
        ChildProcess parent(spawn("QTMUX_PROCOWNER_ORPHAN", "1"));
        QVERIFY(parent->waitForStarted(5000));
        const qint64 number = parent->processId();
        QVERIFY(parent->waitForFinished(10000));
        const qint64 orphan = parent->readAllStandardOutput().trimmed().toLongLong();
        QVERIFY(orphan > 0);
        const qtmux::procinfo::ProcessHandle h(OpenProcess(PROCESS_TERMINATE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, DWORD(orphan)));
        QVERIFY2(h, qPrintable(QStringLiteral("Der verwaiste Prozess ist schon fort (Fehler %1)").arg(GetLastError())));
        const auto endIt = qScopeGuard([&] { TerminateProcess(h.get(), 0); });
        FILETIME created {}, exited {}, kernel {}, user {};
        QVERIFY(GetProcessTimes(h.get(), &created, &exited, &kernel, &user));
        const quint64 started = (quint64(created.dwHighDateTime) << 32) | created.dwLowDateTime;
        const auto has = [&](quint64 shellStarted, bool *unclear = nullptr) {
            const auto tree = qtmux::procinfo::detail::holdDescendantsOf(number, shellStarted);
            if (unclear) *unclear = tree.unclear;
            return std::any_of(tree.proven.begin(), tree.proven.end(), [&](const auto &p) { return p.first == orphan; });
        };
        QVERIFY(has(started - 1));    // der echte Elternprozess: Die Angabe wird wirklich gelesen
        QVERIFY(!has(started + 1));   // eine Shell mit seiner Nummer, die später startete
        bool unclear = false;
        QVERIFY(!has(0, &unclear) && unclear);
#endif
    }

    // Unter Linux sucht QTmux den Socket über die Einträge in /proc/<pid>/fd. Deren Ziel
    // („socket:[4711]“) ist kein Pfad: Es zählt das wörtliche Linkziel, und ein Eintrag ohne
    // existierendes Ziel muss mitgezählt werden. Prüfbar auf jedem Unix an einem
    // nachgebauten Verzeichnis.
    void fdDirectoryMatchesSocketLinkLiterally() {
#if !defined(Q_OS_UNIX)
        QSKIP("Symlinks im fd-Verzeichnis gibt es nur unter Unix");
#else
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QByteArray dir = QFile::encodeName(tmp.path());
        QCOMPARE(::symlink("socket:[47110]", (dir + "/3").constData()), 0);
        QCOMPARE(::symlink("pipe:[4711]", (dir + "/4").constData()), 0);
        QFile plain(tmp.filePath(QStringLiteral("5")));
        QVERIFY(plain.open(QIODevice::WriteOnly));
        plain.close();
        QVERIFY(!qtmux::procinfo::detail::dirHasLinkTo(dir, "socket:[4711]"));
        QCOMPARE(::symlink("socket:[4711]", (dir + "/6").constData()), 0);
        QVERIFY(qtmux::procinfo::detail::dirHasLinkTo(dir, "socket:[4711]"));
        QVERIFY(qtmux::procinfo::detail::dirHasLinkTo(dir, "socket:[47110]"));
        QVERIFY(!qtmux::procinfo::detail::dirHasLinkTo(dir + "/fehlt", "socket:[4711]"));
#endif
    }

    // Die Kernel-Tabelle führt eine Verbindung zweimal: Client-Seite (lokal = Client-Port)
    // und Server-Seite (lokal = Server-Port). Gesucht ist die Client-Seite, auch wenn sie
    // weit hinten steht (hier hinter 300 fremden Zeilen, also jenseits eines Lesepuffers).
    void kernelTableFindsClientSide() {
        QByteArray table = "  sl  local_address rem_address   st tx_queue rx_queue tr tm->when retrnsmt   uid  timeout inode\n";
        auto row = [](int sl, quint16 lport, quint16 rport, qint64 inode) {
            return QByteArray::number(sl).rightJustified(4, ' ') + ": 0100007F:"
                   + QByteArray::number(lport, 16).toUpper().rightJustified(4, '0') + " 0100007F:"
                   + QByteArray::number(rport, 16).toUpper().rightJustified(4, '0')
                   + " 01 00000000:00000000 00:00000000 00000000  1001        0 "
                   + QByteArray::number(inode) + " 1 0000000000000000 20 4 30 10 -1\n";
        };
        for (int i = 0; i < 300; ++i) table += row(i, static_cast<quint16>(20000 + i), 443, 100000 + i);
        table += row(300, 7346, 51234, 222);   // Server-Seite
        table += row(301, 51234, 7346, 333);   // Client-Seite
        QCOMPARE(qtmux::procinfo::detail::tcpTableInode(table, 51234, 7346), qint64(333));
        QCOMPARE(qtmux::procinfo::detail::tcpTableInode(table, 7346, 51234), qint64(222));
        QCOMPARE(qtmux::procinfo::detail::tcpTableInode(table, 51235, 7346), qint64(-1));
        QCOMPARE(qtmux::procinfo::detail::tcpTableInode(QByteArray(), 51234, 7346), qint64(-1));
    }
};

int main(int argc, char **argv) {
    if (qEnvironmentVariableIsSet("QTMUX_PROCOWNER_CONNECT") || qEnvironmentVariableIsSet("QTMUX_PROCOWNER_IDLE")) {
        QCoreApplication app(argc, argv);
        return helperMain();
    }
    if (qEnvironmentVariableIsSet("QTMUX_PROCOWNER_ORPHAN")) {
        QCoreApplication app(argc, argv);
        QProcess idle;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.remove(QStringLiteral("QTMUX_PROCOWNER_ORPHAN"));
        env.remove(QStringLiteral("QTMUX_TEST_NO_JOB"));
        env.insert(QStringLiteral("QTMUX_PROCOWNER_IDLE"), QStringLiteral("1"));
        idle.setProcessEnvironment(env);
        idle.setProgram(QCoreApplication::applicationFilePath());
        // Nicht unsere Ausgabe vererben, sonst wartet der Test auf ihr Ende.
        idle.setStandardOutputFile(QProcess::nullDevice());
        idle.setStandardErrorFile(QProcess::nullDevice());
        qint64 pid = 0;
        if (!idle.startDetached(&pid)) return 2;
        std::printf("%lld\n", static_cast<long long>(pid));
        std::fflush(stdout);
        return 0;
    }
    QCoreApplication app(argc, argv);
    TestProcOwner t;
    return QTest::qExec(&t, argc, argv);
}

#include "tst_procowner.moc"
