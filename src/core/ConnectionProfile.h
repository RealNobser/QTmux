#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QStringList>

#include <functional>
#include <QList>

namespace qtmux {

/// Eine gespeicherte Verbindungs-/Session-Vorlage (Connection-Manager, QTMUX-7).
/// `type` folgt den qtmux::Session::Type-Ordinalwerten: 0=Shell, 1=Ssh, 2=Serial.
struct ConnectionProfile {
    QString name;
    int type = 0;
    // SSH
    QString host;
    int port = 22;
    QString user;
    QString identity;
    // Name eines Vault-Geheimnisses, dessen Wert bei der SSH-Passwortabfrage
    // automatisch gesendet wird (QTMUX-22-Integration). Leer = kein Auto-Fill.
    // Das Passwort selbst wird NIE im Profil gespeichert, nur der Geheimnis-Name.
    QString passwordSecret;
    // Shell
    QString program;      // leer = Standard-Shell
    QString workingDir;
    // Seriell
    QString serialPort;
    int baud = 115200;
    // Auto-Befehle nach Verbindungsaufbau (QTMUX-23), eine Zeile = ein Befehl.
    QString loginScript;
};

/// Prozessweite Verwaltung gespeicherter Verbindungsprofile (Gui-frei, nur Qt Core).
/// Von QML über den in main.cpp registrierten Context-Property `Profiles` genutzt;
/// via QSettings persistiert. Das eigentliche Starten übernimmt SessionModel (QML
/// liest das Profil und ruft create{Shell,Ssh,Serial}Session) — die Registry kennt
/// keine Sessions und bleibt dadurch testbar und entkoppelt.
class ConnectionProfileRegistry : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList profiles READ profilesVariant NOTIFY changed)
public:
    /// Prozessweite Instanz (geteilt zwischen Core und QML).
    static ConnectionProfileRegistry *instance();

    /// Namen der Profile in einer Ablage, `value` liest dort einen Schlüssel (`profiles/size`, `profiles/1/name` …). Fehlt die Zahl
    /// oder ist sie unlesbar, gilt, was lückenlos dasteht. Ein Block ohne Namen ergibt einen leeren Eintrag.
    static QStringList storedNames(const std::function<QVariant(const QString &)> &value);

    QVariantList profilesVariant() const;
    const QList<ConnectionProfile> &profiles() const { return m_profiles; }

    /// Profil nach Name als Map (leer, wenn unbekannt).
    Q_INVOKABLE QVariantMap profile(const QString &name) const;
    /// Legt ein Profil an oder aktualisiert das gleichnamige (Upsert über `name`).
    Q_INVOKABLE void saveProfile(const QVariantMap &data);
    /// Aus dem Editor: legt an (`original` leer) oder ersetzt das Profil `original` an seiner Stelle, auch unter neuem Namen. Gehört
    /// der Name schon einem anderen, geschieht nichts: false.
    Q_INVOKABLE bool storeProfile(const QString &original, const QVariantMap &data);
    /// Entfernt das Profil mit diesem Namen.
    Q_INVOKABLE void removeProfile(const QString &name);

    /// Liest die Profile erneut aus QSettings (nach Reset/Import, Stufe 6) — siehe
    /// HotkeyRegistry::reload().
    Q_INVOKABLE void reload();

signals:
    void changed();

private:
    explicit ConnectionProfileRegistry(QObject *parent = nullptr);
    void load();
    void persist() const;
    int indexOf(const QString &name) const;

    static ConnectionProfile fromMap(const QVariantMap &m);
    static QVariantMap toMap(const ConnectionProfile &p);

    QList<ConnectionProfile> m_profiles;
};

} // namespace qtmux
