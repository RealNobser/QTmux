#include "ConnectionProfile.h"

#include <QSettings>

namespace qtmux {

ConnectionProfileRegistry *ConnectionProfileRegistry::instance() {
    static ConnectionProfileRegistry reg;
    return &reg;
}

ConnectionProfileRegistry::ConnectionProfileRegistry(QObject *parent) : QObject(parent) {
    load();
}

int ConnectionProfileRegistry::indexOf(const QString &name) const {
    for (int i = 0; i < m_profiles.size(); ++i)
        if (m_profiles.at(i).name == name) return i;
    return -1;
}

ConnectionProfile ConnectionProfileRegistry::fromMap(const QVariantMap &m) {
    ConnectionProfile p;
    p.name       = m.value(QStringLiteral("name")).toString().trimmed();
    p.type       = m.value(QStringLiteral("type")).toInt();
    p.host       = m.value(QStringLiteral("host")).toString();
    p.port       = m.value(QStringLiteral("port"), 22).toInt();
    p.user       = m.value(QStringLiteral("user")).toString();
    p.identity   = m.value(QStringLiteral("identity")).toString();
    p.passwordSecret = m.value(QStringLiteral("passwordSecret")).toString();
    p.program    = m.value(QStringLiteral("program")).toString();
    p.workingDir = m.value(QStringLiteral("workingDir")).toString();
    p.serialPort = m.value(QStringLiteral("serialPort")).toString();
    p.baud       = m.value(QStringLiteral("baud"), 115200).toInt();
    p.loginScript = m.value(QStringLiteral("loginScript")).toString();
    return p;
}

QVariantMap ConnectionProfileRegistry::toMap(const ConnectionProfile &p) {
    QVariantMap m;
    m[QStringLiteral("name")]       = p.name;
    m[QStringLiteral("type")]       = p.type;
    m[QStringLiteral("host")]       = p.host;
    m[QStringLiteral("port")]       = p.port;
    m[QStringLiteral("user")]       = p.user;
    m[QStringLiteral("identity")]   = p.identity;
    m[QStringLiteral("passwordSecret")] = p.passwordSecret;
    m[QStringLiteral("program")]    = p.program;
    m[QStringLiteral("workingDir")] = p.workingDir;
    m[QStringLiteral("serialPort")] = p.serialPort;
    m[QStringLiteral("baud")]       = p.baud;
    m[QStringLiteral("loginScript")] = p.loginScript;
    return m;
}

QVariantList ConnectionProfileRegistry::profilesVariant() const {
    QVariantList out;
    for (const ConnectionProfile &p : m_profiles) out.append(toMap(p));
    return out;
}

QVariantMap ConnectionProfileRegistry::profile(const QString &name) const {
    const int i = indexOf(name);
    return i >= 0 ? toMap(m_profiles.at(i)) : QVariantMap{};
}

void ConnectionProfileRegistry::saveProfile(const QVariantMap &data) {
    ConnectionProfile p = fromMap(data);
    if (p.name.isEmpty()) return;   // namenlose Profile werden ignoriert
    const int i = indexOf(p.name);
    if (i >= 0) m_profiles[i] = p;  // Upsert: gleichnamiges Profil ersetzen
    else m_profiles.append(p);
    persist();
    emit changed();
}

bool ConnectionProfileRegistry::storeProfile(const QString &original, const QVariantMap &data) {
    const ConnectionProfile p = fromMap(data);
    if (p.name.isEmpty()) return false;
    if (p.name != original && indexOf(p.name) >= 0) return false;
    const int at = original.isEmpty() ? -1 : indexOf(original);
    if (at >= 0) m_profiles[at] = p;
    else m_profiles.append(p);
    persist();
    emit changed();
    return true;
}

void ConnectionProfileRegistry::removeProfile(const QString &name) {
    const int i = indexOf(name);
    if (i < 0) return;
    m_profiles.removeAt(i);
    persist();
    emit changed();
}

void ConnectionProfileRegistry::reload() {
    load();
    emit changed();
}

QStringList ConnectionProfileRegistry::storedNames(const std::function<QVariant(const QString &)> &value) {
    constexpr int kMost = 10000;   // eine kaputte Zahl soll den Start nicht aufhalten
    bool ok = false;
    const int size = value(QStringLiteral("profiles/size")).toInt(&ok);
    const bool counted = ok && size >= 0;
    QStringList out;
    for (int i = 1; i <= (counted ? qMin(size, kMost) : kMost); ++i) {
        const QString name = value(QStringLiteral("profiles/%1/name").arg(i)).toString();
        if (!counted && name.isEmpty()) break;
        out << name;
    }
    return out;
}

void ConnectionProfileRegistry::load() {
    QSettings s;
    const int n = int(storedNames([&s](const QString &k) { return s.value(k); }).size());
    s.beginReadArray(QStringLiteral("profiles"));
    m_profiles.clear();
    for (int i = 0; i < n; ++i) {
        s.setArrayIndex(i);
        ConnectionProfile p;
        p.name       = s.value(QStringLiteral("name")).toString();
        p.type       = s.value(QStringLiteral("type")).toInt();
        p.host       = s.value(QStringLiteral("host")).toString();
        p.port       = s.value(QStringLiteral("port"), 22).toInt();
        p.user       = s.value(QStringLiteral("user")).toString();
        p.identity   = s.value(QStringLiteral("identity")).toString();
        p.passwordSecret = s.value(QStringLiteral("passwordSecret")).toString();
        p.program    = s.value(QStringLiteral("program")).toString();
        p.workingDir = s.value(QStringLiteral("workingDir")).toString();
        p.serialPort = s.value(QStringLiteral("serialPort")).toString();
        p.baud       = s.value(QStringLiteral("baud"), 115200).toInt();
        p.loginScript = s.value(QStringLiteral("loginScript")).toString();
        if (!p.name.isEmpty()) m_profiles.append(p);
    }
    s.endArray();
    // Frühere Fassungen ließen Blöcke gelöschter Profile hinter der gezählten Liste stehen; sie gingen mit in den Export.
    s.beginGroup(QStringLiteral("profiles"));
    for (const QString &g : s.childGroups()) {
        bool isIndex = false;
        const int i = g.toInt(&isIndex);
        if (isIndex && i > n) s.remove(g);
    }
    s.endGroup();
}

void ConnectionProfileRegistry::persist() const {
    QSettings s;
    s.remove(QStringLiteral("profiles"));   // sonst bliebe der letzte Block einer kürzer gewordenen Liste stehen
    s.beginWriteArray(QStringLiteral("profiles"), m_profiles.size());
    for (int i = 0; i < m_profiles.size(); ++i) {
        const ConnectionProfile &p = m_profiles.at(i);
        s.setArrayIndex(i);
        s.setValue(QStringLiteral("name"), p.name);
        s.setValue(QStringLiteral("type"), p.type);
        s.setValue(QStringLiteral("host"), p.host);
        s.setValue(QStringLiteral("port"), p.port);
        s.setValue(QStringLiteral("user"), p.user);
        s.setValue(QStringLiteral("identity"), p.identity);
        s.setValue(QStringLiteral("passwordSecret"), p.passwordSecret);
        s.setValue(QStringLiteral("program"), p.program);
        s.setValue(QStringLiteral("workingDir"), p.workingDir);
        s.setValue(QStringLiteral("serialPort"), p.serialPort);
        s.setValue(QStringLiteral("baud"), p.baud);
        s.setValue(QStringLiteral("loginScript"), p.loginScript);
    }
    s.endArray();
}

} // namespace qtmux
