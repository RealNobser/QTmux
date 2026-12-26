#include "KeyedListModel.h"

#include <QSet>

namespace qtmux {

QStringList KeyedListModel::idsOf(const QVariantList &items) const {
    QStringList ids;
    QHash<QString, int> seen;
    for (const QVariant &v : items) {
        const QVariantMap m = v.toMap();
        QString id;
        for (const QString &k : m_keys) {
            const QString part = m.value(k).toString();
            id += QString::number(part.size()) + QLatin1Char(':') + part;   // eindeutig, gleich was in den Feldern steht
        }
        const int n = seen[id]++;
        ids << id + QLatin1Char('#') + QString::number(n);
    }
    return ids;
}

void KeyedListModel::setKeys(const QStringList &keys) {
    if (m_keys == keys) return;
    m_keys = keys;
    m_ids = idsOf(m_items);
    emit keysChanged();
}

void KeyedListModel::setItems(const QVariantList &items) {
    if (m_items == items) return;
    const QStringList ids = idsOf(items);

    const QSet<QString> wanted(ids.cbegin(), ids.cend());
    for (qsizetype i = m_ids.size() - 1; i >= 0; --i) {
        if (wanted.contains(m_ids.at(i))) continue;
        beginRemoveRows({}, int(i), int(i));
        m_ids.removeAt(i);
        m_items.removeAt(i);
        endRemoveRows();
    }
    for (qsizetype i = 0; i < ids.size(); ++i) {
        const qsizetype at = m_ids.indexOf(ids.at(i), i);
        if (at < 0) {
            beginInsertRows({}, int(i), int(i));
            m_ids.insert(i, ids.at(i));
            m_items.insert(i, items.at(i));
            endInsertRows();
            continue;
        }
        if (at != i) {
            beginMoveRows({}, int(at), int(at), {}, int(i));
            m_ids.move(at, i);
            m_items.move(at, i);
            endMoveRows();
        }
        if (m_items.at(i) != items.at(i)) {
            m_items[i] = items.at(i);
            emit dataChanged(index(int(i)), index(int(i)));
        }
    }
    emit itemsChanged();
}

QVariant KeyedListModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() >= m_items.size() || role != Qt::UserRole) return {};
    return m_items.at(index.row());
}

QHash<int, QByteArray> KeyedListModel::roleNames() const { return {{Qt::UserRole, "modelData"}}; }

}  // namespace qtmux
