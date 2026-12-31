#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

#include <functional>
#include <optional>

class QObject;

/// Fragt ssh gerade nach dem Passwort des Rechners aus dem Profil? Reine Regeln für das Passwort aus dem Tresor (QTMUX-254).
namespace qtmux::sshquestion {

/// Die letzte, noch offene Zeile der Ausgabe, ohne Steuerfolgen.
QString openLine(const QByteArray &tail);

struct Password {
    QString user, host;   // wie ssh sie nennt; leer, wenn die Frage niemanden nennt
};
/// Die Passwortfrage am Ende der Ausgabe (Steuerfolgen darum herum, wie ConPTY sie schickt, zählen nicht). Nur die letzte, offene Zeile zählt: Was im Banner steht, ist keine Frage.
std::optional<Password> openQuestion(const QByteArray &tail);

/// Andere Fragen vor der Anmeldung, auf die im SFTP-Browser niemand antworten kann.
enum class Other { None, HostKey, Passphrase };
Other openOther(const QByteArray &tail);

/// Was ssh über die Hostschlüssel gemeldet hat (braucht mindestens `LogLevel=INFO`).
struct HostKeys {
    bool unknown = false;   // war vor der Verbindung nicht bekannt, gleich ob ssh ihn angenommen hat
    bool asked = false;     // da stand eine Frage danach; als bestätigt gilt er nur, wenn ssh laut Konfiguration fragt (Target::asks)
    bool changed = false;   // anderer Schlüssel als der gespeicherte
    QString host;           // wessen Schlüssel, wie ssh den Rechner nennt; leer, wenn noch nicht gemeldet
};
HostKeys hostKeys(const QByteArray &output);

/// Was `ssh -G` über das Ziel sagt.
struct Target {
    QString user, hostName, keyAlias;
    bool proxied = false;   // Sprungrechner oder ProxyCommand
    bool asks = false;      // ssh fragt den Menschen, bevor es einen neuen Hostschlüssel annimmt
    bool chatty = false;    // zwischen den Meldungen von ssh kann schon vor der Anmeldung Text des anderen Rechners stehen
    bool silentKeys = true;   // nimmt womöglich ungeprüfte Hostschlüssel an, ohne es zu melden; auch, wenn die Angaben unklar sind
};
std::optional<Target> parseConfig(const QByteArray &sshG);

/// Fragt ssh (`ssh -G …`), wer mit diesen Argumenten gemeint ist, ohne eine Verbindung. `done` kommt genau einmal, solange `owner` lebt.
void resolve(QObject *owner, const QStringList &arguments, std::function<void(std::optional<Target>)> done);

/// Kommt die Frage sicher vom Ziel? Über einen Sprungrechner oder ein ProxyCommand nie: Der Text allein belegt nicht, wer fragt.
/// Ebenso, wenn sich die Meldungen von ssh nicht von fremdem Text trennen lassen (`chatty`).
bool meansTarget(const Password &question, const Target &target);

}  // namespace qtmux::sshquestion
