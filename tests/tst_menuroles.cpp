// Wächter zu QTMUX-225, auf jeder Plattform: Welche Einträge der Menüleiste hielte Qt unter macOS am Text für einen Eintrag des
// Programm-Menüs? Geprüft am ECHTEN Main.qml mit den Übersetzern der App. Das wirkliche Menü liest tst_nativemenu.mm.

#include "UnseenMain.h"

#include <QMap>
#include <QQmlExpression>
#include <QtQml/QQmlExtensionPlugin>

Q_IMPORT_QML_PLUGIN(QTmuxPlugin)

namespace {

/// Abschrift der Regel aus Qt 6.10.3 (qcocoamenuitem.mm, detectMenuRole): erst das englische Wort, dann seine Übersetzung.
QString roleOf(QString text)
{
    text.remove(QLatin1Char('&'));
    enum How { Starts, StartsOrEnds, Exactly };
    static const struct { const char *role; How how; const char *word; } rules[] = {
        {"Info", StartsOrEnds, "About"}, {"Einstellungen", Starts, "Config"}, {"Einstellungen", Starts, "Preference"},
        {"Einstellungen", Starts, "Options"}, {"Einstellungen", Starts, "Setting"}, {"Einstellungen", Starts, "Setup"},
        {"Beenden", Starts, "Quit"}, {"Beenden", Starts, "Exit"}, {"Ausschneiden", Exactly, "Cut"}, {"Kopieren", Exactly, "Copy"},
        {"Einfügen", Exactly, "Paste"}, {"Alles auswählen", Exactly, "Select All"},
    };
    for (const auto &r : rules)
        for (const QString &word : {QString::fromLatin1(r.word), QCoreApplication::translate("QCocoaMenuItem", r.word)}) {
            const bool hit = r.how == Exactly ? text.compare(word, Qt::CaseInsensitive) == 0
                                              : text.startsWith(word, Qt::CaseInsensitive)
                                                    || (r.how == StartsOrEnds && text.endsWith(word, Qt::CaseInsensitive));
            if (hit) return QString::fromUtf8(r.role);
        }
    return {};
}

} // namespace

class TestMenuRoles : public QObject {
    Q_OBJECT
    UnseenMain m_main;

    /// Die Texte erster Ebene; nur dort sucht Qt. Untermenüs zählen mit ihrem Titel.
    QStringList texts() const
    {
        QStringList out;
        auto *bar = m_main.win->property("menuBar").value<QObject *>();
        for (int m = 0; bar && m < bar->property("count").toInt(); ++m) {
            // Die Klasse des Menüs ist privat, darum über den Kontext der Oberfläche
            QQmlExpression find(qmlContext(m_main.win), bar, QStringLiteral("menuAt(%1)").arg(m));
            auto *menu = find.evaluate().value<QObject *>();
            for (int i = 0; menu && i < menu->property("count").toInt(); ++i) {
                QQuickItem *item = nullptr;
                QMetaObject::invokeMethod(menu, "itemAt", qReturnArg(item), i);
                const QString text = item ? item->property("text").toString() : QString();
                if (!text.isEmpty()) out << text;
            }
        }
        return out;
    }

private slots:
    void initTestCase() { m_main.prepare(QStringLiteral("QTmux-menuroles")); }
    void cleanup() { m_main.stop(); }

    void onlyWhatBelongsThere_data()
    {
        QTest::addColumn<QString>("first");
        QTest::addColumn<QString>("then");
        QTest::newRow("de") << "de" << "de";
        QTest::newRow("en") << "en" << "en";
        QTest::newRow("en, dann de") << "en" << "de";
        QTest::newRow("de, dann en") << "de" << "en";
    }
    void onlyWhatBelongsThere()
    {
        QFETCH(QString, first);
        QFETCH(QString, then);
        m_main.start(first);
        if (then != first) m_main.app->setLanguage(then);
        const bool de = then == QLatin1String("de");
        const QMap<QString, QString> wanted = de
            ? QMap<QString, QString>{{"Über QTmux", "Info"}, {"Einstellungen …", "Einstellungen"}, {"Beenden", "Beenden"},
                                     {"Kopieren", "Kopieren"}, {"Einfügen", "Einfügen"}, {"Alles auswählen", "Alles auswählen"}}
            : QMap<QString, QString>{{"About QTmux", "Info"}, {"Settings …", "Einstellungen"}, {"Quit", "Beenden"},
                                     {"Copy", "Kopieren"}, {"Paste", "Einfügen"}, {"Select all", "Alles auswählen"}};
        // Manche Texte folgen dem Zustand: Statusleiste, Übersicht, MCP-Server.
        QSet<QString> seen;
        const auto check = [&] {
            const QStringList now = texts();
            QVERIFY2(now.size() >= 35, qPrintable(now.join(QStringLiteral(" | "))));
            QMap<QString, QString> found;
            for (const QString &t : now) {
                seen << t;
                if (const QString r = roleOf(t); !r.isEmpty()) found.insert(t, r);
            }
            QCOMPARE(found, wanted);
        };
        check();
        for (const char *action : {"actToggleStatusBar", "actOverview", "actMcpToggle"}) {
            QVERIFY2(m_main.named(action), action);
            QVERIFY(QMetaObject::invokeMethod(m_main.named(action), "trigger"));
            check();
            if (QTest::currentTestFailed()) return;
        }
        QVERIFY(seen.contains(de ? QStringLiteral("Übersicht") : QStringLiteral("Overview")));
        QVERIFY(seen.contains(de ? QStringLiteral("MCP-Server starten") : QStringLiteral("Start MCP server")));
    }

    // Der engere Name gilt nur für dieses eine Wort. Alles andere kommt weiter aus dem Katalog von Qt.
    void theRestStaysWithQt()
    {
        m_main.start(QStringLiteral("de"));
        const auto qt = [](const char *context, const char *word) { return QCoreApplication::translate(context, word); };
        QCOMPARE(qt("QCocoaMenuItem", "About"), QStringLiteral("Über QTmux"));
        QCOMPARE(qt("QCocoaMenuItem", "About Qt"), QStringLiteral("Über Qt"));
        QCOMPARE(qt("QCocoaMenuItem", "Quit"), QStringLiteral("Beenden"));
        QCOMPARE(qt("QPlatformTheme", "Cancel"), QStringLiteral("Abbrechen"));
        m_main.app->setLanguage(QStringLiteral("en"));
        QCOMPARE(qt("QCocoaMenuItem", "About"), QStringLiteral("About QTmux"));
    }
};

int main(int argc, char **argv)
{
    if (argc > 1 && qstrcmp(argv[1], "--test-shell") == 0) return testShell();
#ifdef Q_OS_WIN
    endChildrenWithThisProcess();
#endif
    QTEST_SET_MAIN_SOURCE_PATH
    QGuiApplication app(argc, argv);
    TestMenuRoles t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_menuroles.moc"
