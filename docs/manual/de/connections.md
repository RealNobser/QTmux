# 6 · Verbindungen

Verbindungen laufen in denselben Fenstern und Panes wie eine lokale Shell.

## SSH

**Datei › Neu › Neue SSH-Verbindung …** (⇧⌘S / Strg+Umschalt+S)

![SSH-Verbindung](../images/connections/ssh-de.png)

QTmux benutzt das `ssh` Ihres Systems. Ihre `~/.ssh/config`, Ihre Schlüssel, der SSH-Agent und die Liste
bekannter Rechner gelten also wie gewohnt. Nach Passwort oder Passphrase fragt `ssh` im Terminal.

## Seriell

**Datei › Neu › Neue serielle Verbindung …** (⇧⌘R / Strg+Umschalt+R) verbindet mit einem seriellen
Anschluss, etwa einem Router oder einem Entwicklungsboard. Wählen Sie Port und Baudrate.

![Serielle Verbindung](../images/connections/serial-de.png)

## Profile

Verbindungen, die Sie öfter brauchen, speichern Sie als Profil: **Datei › Verbindungen verwalten …**
(⇧⌘M / Strg+Umschalt+M), dann **Neu …**. Ein Profil kann auch eine lokale Shell in einem bestimmten
Verzeichnis sein.

![Gespeicherte Profile](../images/connections/profiles-de.png)

![Ein Profil bearbeiten](../images/connections/profile-de.png)

- **Passwort (Vault)** trägt ein Passwort aus dem Secrets-Vault von selbst ein. Der Vault muss dafür
  entsperrt sein. QTmux sendet das Passwort je Verbindung genau einmal, damit ein falsches Ihr Konto
  nicht sperrt, und nur während der Anmeldung an dem Rechner aus dem Profil. Läuft die
  Verbindung über einen Zwischenrechner (Sprungrechner), geben Sie alle Passwörter selbst ein; ein
  Hinweis im Terminal sagt es Ihnen. Dasselbe gilt, wenn ssh einen neuen
  Rechner ohne Rückfrage annimmt. Unter Windows trägt QTmux das Passwort nicht ein, Sie geben es dort im Terminal ein.
- **Befehle nach Verbindung** schickt QTmux nach der Anmeldung ab, sobald die Shell bereit ist, eine
  Zeile nach der anderen. In eine Frage von ssh nach Hostschlüssel, Passwort oder Code gehen sie nie.
  Unter Windows kann QTmux die Anmeldung nur mit Shell-Integration auf dem anderen Rechner erkennen.
  Ohne sie klicken Sie nach der Anmeldung auf „Startzeilen jetzt senden“.

Verbinden können Sie auch über die Befehlspalette: Tippen Sie „Verbinden“ und den Namen.

Nach einem Neustart baut QTmux SSH-Verbindungen neu auf. Passwort und Startbefehle gibt es dabei nicht
von selbst ein.

Der Papierkorb löscht ein Profil, nachdem QTmux mit dessen Namen nachgefragt hat. Jeder Name gilt nur
einmal; ist er vergeben, lässt sich das Profil erst unter einem anderen speichern.

## Dateien übertragen (SFTP)

SSH-Profile haben zusätzlich den Knopf **SFTP**.

![Der SFTP-Browser](../images/connections/sftp-de.png)

Ein Doppelklick öffnet einen Ordner, ↑ führt eine Ebene höher. **Herunterladen** speichert die
ausgewählte Datei auf Ihrem Rechner, **Hochladen …** schickt eine Datei in den angezeigten Ordner. Es
geht immer um einzelne Dateien, nicht um ganze Ordner.

Für das Passwort gilt dasselbe wie oben. Eintippen lässt es sich im SFTP-Browser nicht: Unter Windows und
über einen Zwischenrechner brauchen Sie darum eine Anmeldung mit Schlüssel.

> Einen Rechner, den Sie noch nie besucht haben, bestätigen Sie zuerst: Verbinden Sie sich einmal per SSH und
> vergleichen Sie dort den Schlüssel. Danach öffnet ihn auch der SFTP-Browser. Meldet er einen anderen Schlüssel
> als bisher, fragen Sie nach, wer den Rechner betreut, bevor Sie etwas ändern.

## Der Secrets-Vault

Der Vault speichert Passwörter, Passphrasen und Tokens verschlüsselt: **Datei › Secrets-Vault …**

![Der Secrets-Vault](../images/connections/vault-de.png)

Beim ersten Mal legen Sie ein Master-Passwort fest.

> **Das Master-Passwort lässt sich nicht wiederherstellen.** Vergessen Sie es, sind die gespeicherten
> Geheimnisse verloren.

Der Papierkorb löscht ein Geheimnis, nachdem QTmux mit dessen Namen nachgefragt hat. Zurückholen lässt es
sich danach nicht. Lässt sich der Vault nicht speichern, etwa weil die Platte voll ist, sagt QTmux es, und
es gilt weiter der gespeicherte Stand.

Der Vault bleibt offen, bis Sie auf **Sperren** klicken oder QTmux beenden. Die Statusleiste zeigt
„Vault offen“ oder „Vault zu“. Agenten kommen über die [Fernsteuerung](mcp.md) nie an seinen Inhalt.

## Weitere Verbindungsarten

Erweiterungen können eigene Verbindungsarten mitbringen. Für macOS gibt es eine für CAN-Bus-Adapter
(PCAN-USB). Welche geladen sind, steht unter **Einstellungen › Erweiterungen**; sie erscheinen dann im
Menü **Datei › Neu**.

---

[Inhalt](README.md) · zurück: [Wiederherstellung](restore.md) · weiter: [Einstellungen](settings.md)
