#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

#include <functional>
#include <optional>

class QObject;

/// Fragt ssh gerade nach dem Passwort des Rechners aus dem Profil? Reine Regeln für das Passwort aus dem Tresor (QTMUX-254).
namespace qtmux::sshquestion {

struct Password {
    QString user, host;   // wie ssh sie nennt; leer, wenn die Frage niemanden nennt
};
/// Die Passwortfrage am Ende der Ausgabe (Steuerfolgen darum herum, wie ConPTY sie schickt, zählen nicht). Nur die letzte, offene Zeile zählt: Was im Banner steht, ist keine Frage.
std::optional<Password> openQuestion(const QByteArray &tail);

/// Was `ssh -G` über das Ziel sagt.
struct Target {
    QString user, hostName, keyAlias;
    bool proxied = false;   // Sprungrechner oder ProxyCommand
};
std::optional<Target> parseConfig(const QByteArray &sshG);

/// Fragt ssh (`ssh -G …`), wer mit diesen Argumenten gemeint ist, ohne eine Verbindung. `done` kommt genau einmal, solange `owner` lebt.
void resolve(QObject *owner, const QStringList &arguments, std::function<void(std::optional<Target>)> done);

/// Kommt die Frage sicher vom Ziel? Über einen Sprungrechner oder ein ProxyCommand nie: Der Text allein belegt nicht, wer fragt.
bool meansTarget(const Password &question, const Target &target);

}  // namespace qtmux::sshquestion
