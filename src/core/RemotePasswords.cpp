#include "RemotePasswords.h"

#include "ConnectionProfile.h"
#include "RemoteFiles.h"
#include "SecretsVault.h"

namespace qtmux {

namespace {
constexpr int kSsh = 1;   // wie Session::Type
int portOf(const ConnectionProfile &p) { return p.port > 0 ? p.port : 22; }
}

void connectRemotePasswords()
{
    RemoteFiles::setPasswordSource([](const QString &host, int port, const QString &user) -> QString {
        const auto *vault = SecretsVault::instance();
        if (!vault->isUnlocked()) return {};
        for (const ConnectionProfile &p : ConnectionProfileRegistry::instance()->profiles())
            if (p.type == kSsh && !p.passwordSecret.isEmpty() && p.host == host && portOf(p) == port && p.user == user)
                return vault->secret(p.passwordSecret);
        return {};
    });
    static const QMetaObject::Connection once = QObject::connect(SecretsVault::instance(), &SecretsVault::secretSaved, SecretsVault::instance(), [](const QString &name) {
        for (const ConnectionProfile &p : ConnectionProfileRegistry::instance()->profiles())
            if (p.type == kSsh && p.passwordSecret == name) RemoteFiles::forgetRefusal(p.host, portOf(p), p.user);
    });
    Q_UNUSED(once)
}

}  // namespace qtmux
