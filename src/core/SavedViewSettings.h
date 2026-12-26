#pragma once

#include "SavedView.h"

#include <QVariant>

#include <functional>

/// Einstellungen einer gespeicherten Sicht gegen die hiesigen (QTMUX-210). Nur Vergleich, geschrieben wird nichts.
///
/// 🔑 Das Format lässt für eine Einstellung jeden Text und jede Zahl durch. Ob ein Wert zu SEINEM Schlüssel passt,
/// entscheidet erst diese Prüfung; der Import der Einstellungen (`SettingsIo`) kennt keine.
namespace qtmux::savedview {

/// Schützt diese Einstellung vor dem, was ein Programm oder eine Zwischenablage auslösen kann?
bool isProtection(const QString &key);

struct SettingRules {
    QStringList actions;            ///< `HotkeyRegistry::actionIds`
    QStringList schemes;            ///< `ColorSchemeRegistry::names`
};
/// Was am Wert für diesen Schlüssel nicht geht, ein Satz für den Menschen; leer = in Ordnung.
QString settingProblem(const QString &key, const QJsonValue &value, const SettingRules &rules);

/// Gespeicherter Wert in dem Typ, den die Sicht für diesen Schlüssel verlangt. `QSettings` gibt aus einer Textdatei
/// auch Zahlen und Wahrheitswerte als Text zurück. `Undefined`, wenn nichts da ist oder es sich nicht deuten lässt.
QJsonValue storedSetting(const QString &key, const QVariant &stored);

/// Die Einstellungen für eine neue Sicht: gespeicherte Werte (`keys` nennt sie, `current` liest sie) und dazu die festen
/// Vorgaben. Ohne die Vorgaben brächte die Sicht einen Wert nicht zurück, der beim Speichern noch nie geändert war.
QJsonObject settingsToSave(const QStringList &keys, const std::function<QVariant(const QString &)> &current);

struct SettingDifference {
    QString key;
    QJsonValue here;                ///< was gilt, auch als Vorgabe; `Undefined`, wenn nichts gespeichert ist und die Vorgabe vom Rechner abhängt
    QJsonValue there;
    /// Eigens zeigen: eine Schutzeinstellung aus einer fremden Sicht, oder sie würde den Schutz senken.
    bool warn = false;
    bool operator==(const SettingDifference &) const = default;
};
struct SettingsComparison {
    QList<SettingDifference> differences;   ///< nach Schlüssel; Gleiches steht nicht darin
    QList<Omission> unusable;               ///< Einstellungen der Sicht, die nicht gelten können
};
/// `current` liest den hiesigen Wert; ungültig = nicht gespeichert. Es wird nur nach Schlüsseln der Erlaubnisliste gefragt.
SettingsComparison compareSettings(const SavedView &view, const std::function<QVariant(const QString &)> &current, const SettingRules &rules,
                                   bool foreign);

}  // namespace qtmux::savedview
