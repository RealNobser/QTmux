// QTMUX-246: Fehlt in den gespeicherten Einstellungen ein Schlüssel, geht kein anderer Wert verloren. Am ganzen Programm (das
// echte Main.qml), mit den Settings-Blöcken, wie sie dort stehen: Welche Schlüssel es gibt, sagt der Block selbst, darum
// erreicht jeder neue Schlüssel diesen Test von allein. Warum etwas verloren ginge: docs/feature-referenz.md, „QTMUX-246“.
#include "UiTestEnv.h"
#include "UnseenMain.h"

#include <QDirIterator>
#include <QRegularExpression>
#include <QtQml/QQmlExtensionPlugin>

Q_IMPORT_QML_PLUGIN(QTmuxPlugin)

namespace {
/// Ein `Settings { … }` im Quelltext.
struct Block {
    QString file, category;
    QStringList keys;
};
QList<Block> blocksInTheSource()
{
    static const QRegularExpression begin(QStringLiteral("^( *)Settings \\{\\s*$"));
    static const QRegularExpression category(QStringLiteral("^\\s*category:\\s*\"(\\w+)\""));
    static const QRegularExpression alias(QStringLiteral("^\\s*property alias (\\w+)\\s*:"));
    QList<Block> out;
    QDirIterator it(QStringLiteral(QTMUX_SOURCE_DIR "/qml"), {QStringLiteral("*.qml")}, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        QFile f(it.next());
        if (!f.open(QIODevice::ReadOnly)) qFatal("%s", qPrintable(f.fileName()));
        QString end;   // die schließende Klammer steht so weit eingerückt wie der Block
        for (const QString &line : QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'))) {
            if (end.isEmpty()) {
                const auto m = begin.match(line);
                if (!m.hasMatch()) continue;
                end = m.captured(1) + QLatin1Char('}');
                out.append({QFileInfo(f).fileName(), {}, {}});
            } else if (line.trimmed() == QLatin1String("}") && line.startsWith(end)) {
                end.clear();
            } else if (const auto c = category.match(line); c.hasMatch()) {
                out.last().category = c.captured(1);
            } else if (const auto a = alias.match(line); a.hasMatch()) {
                out.last().keys << a.captured(1);
            }
        }
    }
    return out;
}

/// Steht statt des globalen Tastenkürzels da: Ein eingeschalteter Quake-Modus meldete sonst eines beim System an.
class NoHotkey : public QObject {
    Q_OBJECT
public:
    Q_INVOKABLE bool setEnabled(bool) { return true; }
signals:
    void activated();
};
}  // namespace

class TestSettingsUpgrade : public QObject {
    Q_OBJECT
    UnseenMain m_main;
    NoHotkey m_hotkey;
    QVariantMap m_default;   // „gruppe/schlüssel“ → Vorgabe, am Programm ohne gespeicherte Einstellungen gelesen
    QVariantMap m_mine;      // dasselbe mit anderen Werten
    QString m_testShell;

    /// Die Settings-Objekte des laufenden Programms.
    QList<QObject *> blocks() const
    {
        QList<QObject *> out;
        for (QObject *o : m_main.win->findChildren<QObject *>())
            if (QByteArray(o->metaObject()->className()).startsWith("QQmlSettings")) out << o;
        return out;
    }
    static QStringList keysOf(const QObject *block)
    {
        const QMetaObject *base = block->metaObject();
        while (qstrcmp(base->className(), "QQmlSettings") != 0) base = base->superClass();
        QStringList out;
        for (int i = base->propertyCount(); i < block->metaObject()->propertyCount(); ++i) out << QString::fromLatin1(block->metaObject()->property(i).name());
        return out;
    }
    QVariantMap live() const
    {
        QVariantMap out;
        for (const QObject *b : blocks())
            for (const QString &k : keysOf(b)) out.insert(b->property("category").toString() + u'/' + k, b->property(k.toLatin1().constData()));
        return out;
    }
    /// Ein gültiger Wert, der nicht die Vorgabe ist. Ein neuer Schlüssel braucht hier nur dann eine Zeile, wenn das Programm den
    /// allgemeinen Wert nicht annimmt; dann ist der Test rot.
    QVariant other(const QString &key, const QVariant &def) const
    {
        const QVariantMap known{
            {"window/x", 40}, {"window/y", 50}, {"window/width", 1000}, {"window/height", 700},   // auf dem Bildschirm
            {"ui/prefsX", 60}, {"ui/prefsY", 70}, {"ui/prefsWidth", 900}, {"ui/prefsHeight", 650}, {"ui/sidebarWidth", 300},
            {"window/restoreSessionMode", 0}, {"window/resumeAgentMode", 1}, {"window/confirmClose", 2},
            {"window/defaultShellProgram", m_testShell}, {"window/collapsedGroups", "[\"Eins\"]"}, {"ui/prefsCategory", "terminal"}};
        if (known.contains(key)) return known.value(key);
        if (def.typeId() == QMetaType::Bool) return !def.toBool();
        if (def.typeId() == QMetaType::QString) return QVariant(def.toString() + u'x');
        return def.toInt() + 1;
    }
    void store(const QVariantMap &all)
    {
        QSettings s;
        s.clear();
        for (auto it = all.cbegin(); it != all.cend(); ++it) s.setValue(it.key(), it.value());
        s.sync();
    }
    /// Was von `want` abweicht. Als Text verglichen: Die Ablage gibt je Plattform andere Typen zurück.
    static QString changed(const QVariantMap &want, const QVariantMap &have)
    {
        QStringList out;
        for (auto it = want.cbegin(); it != want.cend(); ++it)
            if (have.value(it.key()).toString() != it.value().toString())
                out << QStringLiteral("%1: %2 statt %3").arg(it.key(), have.value(it.key()).toString(), it.value().toString());
        return out.join(QStringLiteral(" | "));
    }
    static QVariantMap stored()
    {
        QVariantMap out;
        const QSettings s;
        for (const QString &k : s.allKeys()) out.insert(k, s.value(k));
        return out;
    }
    void start()
    {
        m_main.start(QStringLiteral("de"));
    }

private slots:
    void initTestCase()
    {
#ifdef Q_OS_WIN
        // Unter Windows in der wirklichen Ablage, der Registry; der Name gehört nur diesem Lauf und ist danach fort.
        const QString name = QStringLiteral("QTmux-Test-settingsupgrade-%1").arg(QCoreApplication::applicationPid());
        m_main.prepare(name);
        if (QTest::currentTestFailed()) return;
        QSettings::setDefaultFormat(QSettings::NativeFormat);
        QCOMPARE(QSettings().format(), QSettings::NativeFormat);
#else
        // Auf die Vorgabe-Shell käme sonst die des Anwenders, samt ihrer Startdateien.
        qputenv("SHELL", "/bin/cat");
        m_main.prepare(QStringLiteral("settingsupgrade"));
        if (QTest::currentTestFailed()) return;
#endif
        m_main.quake = &m_hotkey;
        m_testShell = u'"' + QCoreApplication::applicationFilePath() + QStringLiteral("\" --test-shell");
        store({});
        start();
        if (QTest::currentTestFailed()) return;
        m_default = live();
        m_default.insert(QStringLiteral("window/resumeModeMigrated"), false);   // der erste Start hat ihn eben gesetzt
        for (auto it = m_default.cbegin(); it != m_default.cend(); ++it) m_mine.insert(it.key(), other(it.key(), it.value()));
    }
    void cleanupTestCase()
    {
        m_main.stop();
        QSettings().clear();
#ifdef Q_OS_WIN
        QSettings(QStringLiteral("HKEY_CURRENT_USER\\Software\\QTmux"), QSettings::NativeFormat).remove(QCoreApplication::applicationName());
#endif
    }

    /// Sieht dieser Test wirklich alles? Quelltext und laufendes Programm nennen dieselben Blöcke und Schlüssel.
    void everyBlockIsSeen()
    {
        QStringList source, running;
        for (const Block &b : blocksInTheSource()) source << b.category + u' ' + b.keys.join(u',');
        for (const QObject *b : blocks()) running << b->property("category").toString() + u' ' + keysOf(b).join(u',');
        source.sort();
        running.sort();
        QCOMPARE(running, source);
        QVERIFY2(source.size() >= 3 && m_mine.size() >= 35, qPrintable(source.join(u'\n')));   // Stand 1.14.0
        for (auto it = m_mine.cbegin(); it != m_mine.cend(); ++it)
            QVERIFY2(it.value().toString() != m_default.value(it.key()).toString(), qPrintable(it.key() + QStringLiteral(" steht auf der Vorgabe, der Test sähe seinen Verlust nicht")));
    }

    void oneKeyIsMissing_data()
    {
        QTest::addColumn<QString>("missing");
        for (const Block &b : blocksInTheSource())
            for (const QString &k : b.keys) QTest::newRow(qPrintable(b.file + u' ' + b.category + u'/' + k)) << b.category + u'/' + k;
    }
    void oneKeyIsMissing()
    {
        QFETCH(QString, missing);
        m_main.stop();
        QVariantMap rest = m_mine;
        QCOMPARE(rest.remove(missing), 1);
        store(rest);
        // Ohne diesen Merker stellt der erste Start die Art der Fortsetzung absichtlich um (QTMUX-166).
        if (missing == u"window/resumeModeMigrated") {
            rest.remove(QStringLiteral("window/resumeAgentMode"));
            rest.remove(QStringLiteral("window/resumeTransition"));
        }
        start();
        if (QTest::currentTestFailed()) return;
        QCOMPARE(changed(rest, live()), QString());
        // Das Programm schreibt den fehlenden Schlüssel nach, und im selben Zug alles, was es sich vorgemerkt hat.
        QTRY_VERIFY_WITH_TIMEOUT(QSettings().contains(missing), 15000);
        QCOMPARE(changed(rest, stored()), QString());
        QCOMPARE(changed(rest, live()), QString());
        m_main.stop();
        QCOMPARE(changed(rest, stored()), QString());
    }

    /// Der wirkliche Umstieg: alle Schlüssel, die 1.13.0 schrieb (aus dem Tag v1.13.0, darum hier fest). Neu in 1.14.0 ist
    /// `window/confirmClose`. Keine Ausnahme nötig: `resumeModeMigrated` stand in 1.13.0 schon auf true, und das Fenster liegt auf
    /// dem Bildschirm, es wird also nicht zurückgeholt.
    void from1130()
    {
        m_main.stop();
        const QStringList window{"x", "y", "width", "height", "newSessionType", "defaultShellProgram", "terminalFontSize", "terminalFontFamily",
            "terminalLigatures", "terminalGpuRendering", "announceHyperlinks", "quakeMode", "copyOnSelect", "rightClickPaste", "pasteWarnMultiline",
            "altScrollMode", "appClipboardWrite", "confirmQuit", "restoreSessionMode", "preventSleep", "stallMinutes", "restoreAgents",
            "resumeAgentMode", "resumeModeMigrated", "resumeTransition", "collapsedGroups"};
        const QStringList ui{"sidebarWidth", "sidebarCollapsed", "statusBarVisible", "prefsX", "prefsY", "prefsWidth", "prefsHeight", "prefsCategory"};
        QVariantMap old;
        for (const QString &k : window) old.insert(QStringLiteral("window/") + k, m_mine.value(QStringLiteral("window/") + k));
        for (const QString &k : ui) old.insert(QStringLiteral("ui/") + k, m_mine.value(QStringLiteral("ui/") + k));
        QCOMPARE(old.size(), 34);
        for (const QVariant &v : std::as_const(old)) QVERIFY(v.isValid());
        QVERIFY(!old.contains(QStringLiteral("window/confirmClose")));
        store(old);
        start();
        if (QTest::currentTestFailed()) return;
        QCOMPARE(changed(old, live()), QString());
        QTRY_VERIFY_WITH_TIMEOUT(QSettings().contains(QStringLiteral("window/confirmClose")), 15000);
        QCOMPARE(changed(old, stored()), QString());
        m_main.stop();
        QCOMPARE(changed(old, stored()), QString());
        start();
        if (QTest::currentTestFailed()) return;
        QCOMPARE(changed(old, live()), QString());
        m_main.stop();
        QCOMPARE(changed(old, stored()), QString());
        QCOMPARE(QSettings().value(QStringLiteral("window/confirmClose")).toInt(), m_default.value(QStringLiteral("window/confirmClose")).toInt());
    }
};

int main(int argc, char **argv)
{
    if (argc > 1 && qstrcmp(argv[1], "--test-shell") == 0) return testShell();
#ifdef Q_OS_WIN
    endChildrenWithThisProcess();
#endif
    QTEST_SET_MAIN_SOURCE_PATH
    qputenv("QTMUX_NO_GPU", "1");
    qputenv("QTMUX_REDUCE_MOTION", "1");
    QGuiApplication app(argc, argv);
    TestSettingsUpgrade t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_settingsupgrade.moc"
