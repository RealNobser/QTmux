#pragma once

#include <QAbstractListModel>
#include <QStringList>
#include <QVariantList>
#include <qqmlintegration.h>

namespace qtmux {

/// Liste aus fertigen Einträgen (QVariantMap) als Modell für einen `Repeater` (QTMUX-220).
///
/// Ein `Repeater` über einem Array baut ALLE Delegates neu, sobald sich ein Eintrag ändert; dabei gehen Fokus und
/// Rollposition verloren. Dieses Modell gleicht jede neue Liste mit der alten ab: Ein Eintrag, den es schon gab, behält
/// sein Delegate und bekommt nur neue Daten, und nur, wenn sie sich unterscheiden.
///
///     Repeater { model: KeyedListModel { keys: ["uid"]; items: liste }
///                delegate: … { required property var modelData } }
///
/// `keys` nennt die Felder, die einen Eintrag ausmachen. Haben zwei Einträge dieselben, zählt ihre Reihenfolge.
class KeyedListModel : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QStringList keys READ keys WRITE setKeys NOTIFY keysChanged)
    Q_PROPERTY(QVariantList items READ items WRITE setItems NOTIFY itemsChanged)

public:
    using QAbstractListModel::QAbstractListModel;

    QStringList keys() const { return m_keys; }
    void setKeys(const QStringList &keys);
    QVariantList items() const { return m_items; }
    void setItems(const QVariantList &items);

    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(m_items.size()); }
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

signals:
    void keysChanged();
    void itemsChanged();

private:
    QStringList idsOf(const QVariantList &items) const;

    QStringList m_keys;
    QVariantList m_items;
    QStringList m_ids;   // je Eintrag, eindeutig
};

}  // namespace qtmux
