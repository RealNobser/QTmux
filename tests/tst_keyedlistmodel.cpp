#include <QtTest>

#include <QAbstractItemModelTester>
#include <QRandomGenerator>

#include "KeyedListModel.h"
#include "TestSpeaks.h"

/// Das Modell hinter den Listen der Übersicht (QTMUX-220): Ein Eintrag, den es schon gab, behält seine Zeile.

using qtmux::KeyedListModel;

class TestKeyedListModel : public QObject {
    Q_OBJECT

    static QVariantMap entry(const QString &id, int value) { return {{"id", id}, {"value", value}}; }
    static QVariantList shown(const KeyedListModel &m)
    {
        QVariantList l;
        for (int i = 0; i < m.rowCount(); ++i) l << m.data(m.index(i), Qt::UserRole);
        return l;
    }

private slots:
    void role()
    {
        KeyedListModel m;
        QCOMPARE(m.roleNames().value(Qt::UserRole), QByteArray("modelData"));
        QVERIFY(!m.data({}, Qt::UserRole).isValid());
    }

    void onlyWhatChangedIsReported()
    {
        KeyedListModel m;
        m.setKeys({"id"});
        m.setItems({entry("a", 1), entry("b", 1), entry("c", 1)});
        QSignalSpy data(&m, &QAbstractItemModel::dataChanged), in(&m, &QAbstractItemModel::rowsInserted),
            out(&m, &QAbstractItemModel::rowsRemoved), moved(&m, &QAbstractItemModel::rowsMoved), reset(&m, &QAbstractItemModel::modelReset);
        const auto counts = [&] {
            const QList<qsizetype> l{data.size(), in.size(), out.size(), moved.size(), reset.size()};
            for (QSignalSpy *s : {&data, &in, &out, &moved, &reset}) s->clear();
            return l;
        };
        QSignalSpy items(&m, &KeyedListModel::itemsChanged);
        m.setItems({entry("a", 1), entry("b", 1), entry("c", 1)});
        QCOMPARE(items.size(), 0);
        QCOMPARE(counts(), (QList<qsizetype>{0, 0, 0, 0, 0}));
        m.setItems({entry("a", 1), entry("b", 2), entry("c", 1)});
        QCOMPARE(data.first().first().toModelIndex().row(), 1);
        QCOMPARE(counts(), (QList<qsizetype>{1, 0, 0, 0, 0}));
        m.setItems({entry("x", 1), entry("a", 1), entry("b", 2), entry("c", 1)});
        QCOMPARE(counts(), (QList<qsizetype>{0, 1, 0, 0, 0}));
        m.setItems({entry("x", 1), entry("b", 2), entry("c", 1)});
        QCOMPARE(counts(), (QList<qsizetype>{0, 0, 1, 0, 0}));
        m.setItems({entry("c", 1), entry("x", 1), entry("b", 2)});
        QCOMPARE(counts(), (QList<qsizetype>{0, 0, 0, 1, 0}));
    }

    // Zwei Felder machen die Kennung aus, und was darin steht, läuft nicht ineinander.
    void severalKeys()
    {
        KeyedListModel m;
        m.setKeys({"node", "number"});
        const auto e = [](const char *node, const char *number) { return QVariantMap{{"node", node}, {"number", number}}; };
        m.setItems({e("a", "12")});
        QSignalSpy in(&m, &QAbstractItemModel::rowsInserted);
        m.setItems({e("a1", "2")});
        QCOMPARE(in.size(), 1);
    }

    // Beliebige Folgen, auch mit doppelten Kennungen: Was die Signale melden, ergibt dieselbe Liste.
    void anySequence()
    {
        KeyedListModel m;
        m.setKeys({"id"});
        QAbstractItemModelTester check(&m, QAbstractItemModelTester::FailureReportingMode::QtTest);
        QVariantList mirror;
        connect(&m, &QAbstractItemModel::rowsInserted, this, [&](const QModelIndex &, int a, int b) { for (int i = a; i <= b; ++i) mirror.insert(i, m.data(m.index(i), Qt::UserRole)); });
        connect(&m, &QAbstractItemModel::rowsRemoved, this, [&](const QModelIndex &, int a, int b) { for (int i = b; i >= a; --i) mirror.removeAt(i); });
        connect(&m, &QAbstractItemModel::rowsMoved, this, [&](const QModelIndex &, int a, int, const QModelIndex &, int to) { mirror.move(a, to > a ? to - 1 : to); });
        connect(&m, &QAbstractItemModel::dataChanged, this, [&](const QModelIndex &a, const QModelIndex &) { mirror[a.row()] = m.data(a, Qt::UserRole); });
        QRandomGenerator rnd(7);
        for (int round = 0; round < 2000; ++round) {
            QVariantList next;
            for (int i = rnd.bounded(9); i > 0; --i) next << entry(QString(QChar('a' + rnd.bounded(7))), rnd.bounded(3));
            m.setItems(next);
            QCOMPARE(shown(m), next);
            QCOMPARE(mirror, next);
        }
    }
};

QTEST_GUILESS_MAIN(TestKeyedListModel)
#include "tst_keyedlistmodel.moc"
