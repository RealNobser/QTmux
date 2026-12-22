// Keine zyklische Typabhängigkeit zwischen den QML-Dateien des Moduls (QTMUX-168, P0).
//
// Qt 6.10 lehnt einen Zyklus ab („Cyclic dependency detected between …/OverviewView.qml and
// …/OverviewCard.qml“), das Hauptfenster entsteht nicht, und die App startet nicht. Qt 6.11
// lässt ihn durch: Ein Bau mit dem neueren Homebrew-Qt war grün, die CI mit 6.10.3 rot. Dieser
// Test sieht den Zyklus unabhängig von der Qt-Version, am Quelltext.
//
// Eine Kante X → Y entsteht, wenn die Datei X den Typ Y benennt: als Objekt (`Y {`), als
// Eigenschaftstyp (`property Y name`, auch `required`/`readonly`) oder als Liste
// (`list<Y>`). Typen sind die Dateinamen unter qml/ (ohne Endung). Kommentare und Zeichenketten
// werden vorher entfernt, damit ein erwähnter Typname keine Kante ergibt.

#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <QTemporaryDir>
#include <QtTest>
#include "TestSpeaks.h"

#include <functional>

class TestQmlTypeCycles : public QObject {
    Q_OBJECT

    static QString stripped(QString s)
    {
        // Zeichenketten zuerst (ein „//“ in einer URL ist kein Kommentar), dann Kommentare.
        static const QRegularExpression str(QStringLiteral("\"(?:[^\"\\\\\\n]|\\\\.)*\"|'(?:[^'\\\\\\n]|\\\\.)*'"));
        static const QRegularExpression block(QStringLiteral("/\\*.*?\\*/"),
                                              QRegularExpression::DotMatchesEverythingOption);
        static const QRegularExpression line(QStringLiteral("//[^\\n]*"));
        s.replace(str, QStringLiteral("\"\""));
        s.replace(block, QString());
        s.replace(line, QString());
        return s;
    }

    static QHash<QString, QSet<QString>> graph(const QString &root, QHash<QString, QString> *files)
    {
        QHash<QString, QString> path;   // Typ → Datei
        QDirIterator it(root, {QStringLiteral("*.qml")}, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString f = it.next();
            path.insert(QFileInfo(f).completeBaseName(), f);
        }
        static const QRegularExpression use(QStringLiteral(
            "(?:\\bproperty\\s+(?:list\\s*<\\s*)?([A-Z]\\w*))|(?:\\blist\\s*<\\s*([A-Z]\\w*))|(?:\\b([A-Z]\\w*)\\s*\\{)"));
        QHash<QString, QSet<QString>> g;
        for (auto i = path.cbegin(); i != path.cend(); ++i) {
            QFile f(i.value());
            if (!f.open(QIODevice::ReadOnly)) continue;
            const QString text = stripped(QString::fromUtf8(f.readAll()));
            auto m = use.globalMatch(text);
            while (m.hasNext()) {
                const auto hit = m.next();
                QString t = hit.captured(1);
                if (t.isEmpty()) t = hit.captured(2);
                if (t.isEmpty()) t = hit.captured(3);
                if (t != i.key() && path.contains(t)) g[i.key()].insert(t);
            }
        }
        if (files) *files = path;
        return g;
    }

    // Erster gefundener Zyklus als Kette „A → B → A“, leer = keiner.
    static QString cycle(const QHash<QString, QSet<QString>> &g)
    {
        QHash<QString, int> state;   // 0 neu, 1 im Pfad, 2 fertig
        QStringList stack;
        QString found;
        std::function<bool(const QString &)> dfs = [&](const QString &n) {
            state[n] = 1;
            stack << n;
            QStringList next(g.value(n).cbegin(), g.value(n).cend());
            next.sort();
            for (const QString &m : next) {
                if (state.value(m) == 1) {
                    found = (stack.mid(stack.indexOf(m)) << m).join(QStringLiteral(" → "));
                    return true;
                }
                if (state.value(m) == 0 && dfs(m)) return true;
            }
            stack.removeLast();
            state[n] = 2;
            return false;
        };
        QStringList nodes = g.keys();
        nodes.sort();
        for (const QString &n : nodes)
            if (state.value(n) == 0 && dfs(n)) return found;
        return {};
    }

private slots:
    // Gegenprobe: Der Prüfer erkennt den Zyklus aus dem CI-Lauf auf 3ac37ef.
    void detectsTheCycleFromTheCiRun()
    {
        QTemporaryDir d;
        QVERIFY(d.isValid());
        QDir().mkpath(d.filePath(QStringLiteral("overview")));
        auto write = [&](const QString &rel, const QByteArray &text) {
            QFile f(d.filePath(rel));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(text);
        };
        write(QStringLiteral("overview/OverviewView.qml"),
              "import QtQuick\nItem {\n  // ProjectCard { } nur erwähnt\n  Repeater { delegate: OverviewCard { view: root } }\n}\n");
        write(QStringLiteral("overview/OverviewCard.qml"),
              "import QtQuick\nItem {\n  required property OverviewView view\n  property string s: \"ProjectCard {\"\n}\n");
        write(QStringLiteral("overview/ProjectCard.qml"), "import QtQuick\nItem { }\n");
        const auto g = graph(d.path(), nullptr);
        QCOMPARE(cycle(g), QStringLiteral("OverviewCard → OverviewView → OverviewCard"));
        // Erwähnungen in Kommentar und Zeichenkette sind keine Kanten.
        QVERIFY(!g.value(QStringLiteral("OverviewView")).contains(QStringLiteral("ProjectCard")));
        QVERIFY(!g.value(QStringLiteral("OverviewCard")).contains(QStringLiteral("ProjectCard")));
        // Mit `var` statt des Typs ist der Zyklus weg.
        write(QStringLiteral("overview/OverviewCard.qml"), "import QtQuick\nItem { required property var view }\n");
        QCOMPARE(cycle(graph(d.path(), nullptr)), QString());
    }

    void moduleHasNoTypeCycle()
    {
        QHash<QString, QString> files;
        const auto g = graph(QStringLiteral(QTMUX_SOURCE_DIR "/qml"), &files);
        QVERIFY2(files.size() > 30 && files.contains(QStringLiteral("Main")), "qml/ nicht gefunden oder fast leer");
        QVERIFY2(g.value(QStringLiteral("OverviewView")).contains(QStringLiteral("OverviewCard")),
                 "Positivprobe: OverviewView bindet OverviewCard ein");
        const QString c = cycle(g);
        QVERIFY2(c.isEmpty(), qPrintable(QStringLiteral("Zyklus zwischen QML-Typen (Qt 6.10 lädt das Modul "
                                                        "dann nicht): %1").arg(c)));
    }
};

QTEST_GUILESS_MAIN(TestQmlTypeCycles)
#include "tst_qmltypecycles.moc"
