// Attrappe mit der Kennung des CAN-Plugins, ohne PCBUSB (test_aboutpcbusb). Sie stellt keine Verbindung her.
#include "QTmuxPlugin.h"

#include <QtPlugin>

class CanStandInPlugin : public QObject, public qtmux::PluginInterface {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QTmuxPluginInterface_iid)
    Q_INTERFACES(qtmux::PluginInterface)
public:
    QString id() const override { return QStringLiteral("macpcan"); }
    QString name() const override { return QStringLiteral("CAN (Attrappe)"); }
    QList<qtmux::PluginBackendType> backendTypes() const override { return {}; }
    qtmux::ITerminalBackend *createBackend(const QString &, const QVariantMap &, QObject *) override { return nullptr; }
};

#include "CanStandInPlugin.moc"
