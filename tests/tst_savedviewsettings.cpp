#include <QtTest>
#include <QKeySequence>
#include "OwnSettings.h"
#include "TestSpeaks.h"

#include "ColorScheme.h"
#include "HotkeyRegistry.h"
#include "PlainText.h"
#include "SavedViewSettings.h"
#include "SettingsIo.h"

/// Einstellungen einer gespeicherten Sicht gegen die hiesigen (QTMUX-210).
namespace qtmux {

using namespace savedview;

class TestSavedViewSettings : public QObject {
    Q_OBJECT

    SettingRules m_rules;
    static inline const QString kScheme = QStringLiteral("Meins|ff|0|abcdef|1|0,1,2,3,4,5,6,7,8,9,a,b,c,d,e,f");

    static SavedView viewOf(const QJsonObject &settings)
    {
        SavedView v;
        v.settings = settings;
        return v;
    }

private slots:
    // Gespeichert wird, was gilt, dazu jede feste Vorgabe: Eine Einstellung, die später jemand ändert, geht so zurück.
    void savingTakesWhatApplies()
    {
        const auto current = [](const QString &k) {
            if (k == QLatin1String("window/terminalFontSize")) return QVariant(QStringLiteral("17"));
            if (k == QLatin1String("mcp/token")) return QVariant(QStringLiteral("geheim"));
            return QVariant();
        };
        const QJsonObject out = settingsToSave({QStringLiteral("window/terminalFontSize"), QStringLiteral("window/pasteWarnMultiline"), QStringLiteral("mcp/token")}, current);
        QCOMPARE(out.value("window/terminalFontSize").toInt(), 17);
        QCOMPARE(out.value("window/pasteWarnMultiline"), QJsonValue(true));
        QVERIFY(!out.contains("mcp/token"));
        for (const QString &k : out.keys()) QVERIFY2(isSettingKey(k), qPrintable(k));
    }

    void initTestCase()
    {
        QVERIFY(qtmux_test::useOwnSettings("savedviewsettings"));
        m_rules = {HotkeyRegistry::instance()->actionIds(), ColorSchemeRegistry::instance()->names(), {}};
        QVERIFY(!m_rules.actions.isEmpty() && !m_rules.schemes.isEmpty());
    }

    void values_data()
    {
        QTest::addColumn<QString>("key");
        QTest::addColumn<QJsonArray>("good");
        QTest::addColumn<QJsonArray>("bad");
        const QJsonArray notTruth{0, 1, "true", QJsonValue::Null, QJsonArray{true}};
        const auto row = [](const char *key, const QJsonArray &good, const QJsonArray &bad) { QTest::newRow(key) << QString::fromLatin1(key) << good << bad; };
        row("ui/language", {"de", "en"}, {"fr", "", "DE", 1});
        row("ui/themeMode", {0, 1, 2}, {-1, 3, 1.5, "1", true});
        row("window/terminalFontFamily", {"", "Menlo"}, {1, "a\nb", QString(5000, 'x')});
        row("window/terminalFontSize", {6, 13, 40}, {5, 41, 13.5, 1e300, "13"});
        for (const char *key : {"window/terminalLigatures", "window/terminalGpuRendering", "window/announceHyperlinks", "window/copyOnSelect",
                                "window/rightClickPaste", "window/pasteWarnMultiline", "window/appClipboardWrite"})
            row(key, {true, false}, notTruth);
        row("window/altScrollMode", {0, 1}, {2, -1, true});
        row("window/confirmClose", {0, 1, 2}, {3, -1, true, "0"});
        row("colorSchemes/dark", {"QTmux Dunkel"}, {"gibt es nicht", "", 1});
        row("colorSchemes/light", {"QTmux Hell"}, {"gibt es nicht", "", 1});
        row("colorSchemes/imported", {QJsonArray{}, QJsonArray{kScheme}},
            {kScheme, QJsonArray{"x"}, QJsonArray{kScheme, 1}, QJsonArray{kScheme + ",0"}, QJsonArray{"|0|0|0|1|0,1,2,3,4,5,6,7,8,9,a,b,c,d,e,f"},
             QJsonArray{"M|fffffff|0|0|1|0,1,2,3,4,5,6,7,8,9,a,b,c,d,e,f"}, QJsonArray{"M|0|0|0|2|0,1,2,3,4,5,6,7,8,9,a,b,c,d,e,f"}});
        row("hotkeys/actFind", {"Ctrl+F", "Ctrl+K, Ctrl+S", "Ctrl+,", "Ctrl++", "F5"}, {"", "Ctrl+", "a\nb", "Ctrl+K,Ctrl+S", 1, "A, B, C, D, E", QString(300, 'x')});
        row("hotkeys/actGibtEsNicht", {}, {"Ctrl+F"});
        row("colorSchemes/anderes", {}, {"x"});
        row("mcp/token", {}, {"x"});
    }
    void values()
    {
        QFETCH(QString, key);
        QFETCH(QJsonArray, good);
        QFETCH(QJsonArray, bad);
        for (const QJsonValue &v : std::as_const(good)) QCOMPARE(settingProblem(key, v, m_rules), QString());
        for (const QJsonValue &v : std::as_const(bad)) {
            QVERIFY2(!settingProblem(key, v, m_rules).isEmpty(), qPrintable(v.toVariant().toString()));
            const SettingsComparison c = compareSettings(viewOf({{key, v}, {"window/terminalFontSize", 20}}), {}, m_rules, true);
            if (key != QLatin1String("window/terminalFontSize")) {
                QCOMPARE(c.differences.size(), 1);     // der Rest gilt weiter
                QCOMPARE(c.unusable.size(), 1);
                QCOMPARE(c.unusable[0].key, key);
                QVERIFY(!c.unusable[0].message.isEmpty());
            }
        }
    }

    /// Jeder Schlüssel der Erlaubnisliste steht in der Tabelle oben, und zwar mit einem gültigen und einem ungültigen Wert.
    void theTableIsComplete()
    {
        QFile self(QStringLiteral(QTMUX_SOURCE_DIR) + "/tests/tst_savedviewsettings.cpp");
        QVERIFY(self.open(QIODevice::ReadOnly));
        const QString source = QString::fromUtf8(self.readAll());
        const QString table = source.mid(source.indexOf("void values_data()"), source.indexOf("void values()") - source.indexOf("void values_data()"));
        for (const QString &p : settingPatterns()) QVERIFY2(table.contains('"' + p), qPrintable(p));
    }

    /// Sicht und Export: Ein neuer Schlüssel gehört bewusst eingeordnet, hier oder in die Erlaubnisliste.
    void bothListsBelongTogether()
    {
        const QStringList exportedOnly{"window/confirmQuit", "window/restoreSessionMode", "window/quakeMode", "window/preventSleep",
                                       "window/defaultShellProgram", "window/restoreAgents", "window/resumeAgentMode", "window/stallMinutes",
                                       "mcp/port", "mcp/bindAddress", "roles/roleSetTemplate", "roles/suggestMode", "profiles/"};
        QStringList exported;
        for (const QString &c : SettingsIo::categories())
            if (c != QLatin1String("updates")) exported << SettingsIo::patternsFor(c);      // Update-Schlüssel gehören dem Hub
        QStringList sorted = settingPatterns() + exportedOnly;
        sorted.sort();
        exported.sort();
        QCOMPARE(sorted, exported);
        for (const QString &p : SettingsIo::patternsFor("updates")) QVERIFY2(!isSettingKey(p), qPrintable(p));
        for (const QString &p : exportedOnly) QVERIFY2(!isSettingKey(p) && !isSettingKey(p + "x"), qPrintable(p));
    }

    /// Was `QKeySequence` schreibt, gilt als Tastenkürzel.
    void everyKeyOfQtIsAccepted()
    {
        const QMetaEnum keys = QMetaEnum::fromType<Qt::Key>();
        int checked = 0;
        for (int i = 0; i < keys.keyCount(); ++i) {
            const int k = keys.value(i);
            if (k == Qt::Key_unknown) continue;
            for (const int with : {0, int(Qt::ControlModifier), int(Qt::ShiftModifier | Qt::AltModifier | Qt::MetaModifier)}) {
                const QString text = QKeySequence(QKeyCombination::fromCombined(k | with)).toString(QKeySequence::PortableText);
                if (text.isEmpty() || text.endsWith('+') != (k == Qt::Key_Plus) || QKeySequence(text, QKeySequence::PortableText).isEmpty()) continue;
                if (text.trimmed() != text || plaintext::hasForbidden(text, false)) continue;     // geschütztes Leerzeichen, weiches Trennzeichen
                ++checked;
                QVERIFY2(settingProblem("hotkeys/actFind", text, m_rules).isEmpty(), qPrintable(QLatin1String(keys.key(i)) + QStringLiteral(": ") + text));
            }
        }
        QVERIFY2(checked > 500, qPrintable(QString::number(checked)));
        for (const QString &id : std::as_const(m_rules.actions))
            if (const QString s = HotkeyRegistry::instance()->defaultSequence(id); !s.isEmpty())
                QCOMPARE(settingProblem("hotkeys/" + id, s, m_rules), QString());
    }

    void storedValuesComeBackTyped()
    {
        const auto undefined = QJsonValue(QJsonValue::Undefined);
        QCOMPARE(storedSetting("window/copyOnSelect", true), QJsonValue(true));
        QCOMPARE(storedSetting("window/copyOnSelect", "true"), QJsonValue(true));
        QCOMPARE(storedSetting("window/copyOnSelect", "1"), QJsonValue(true));
        QCOMPARE(storedSetting("window/copyOnSelect", "false"), QJsonValue(false));
        QCOMPARE(storedSetting("window/terminalFontSize", "15"), QJsonValue(15));
        QCOMPARE(storedSetting("window/terminalFontSize", "groß"), undefined);
        QCOMPARE(storedSetting("window/terminalFontSize", {}), undefined);
        QCOMPARE(storedSetting("colorSchemes/imported", kScheme), QJsonValue(QJsonArray{kScheme}));     // eine Zeile kommt aus einer Datei als Text
        QCOMPARE(storedSetting("mcp/token", "x"), undefined);
    }

    void onlyWhatDiffersIsListed()
    {
        QStringList asked;
        const auto current = [&](const QString &key) -> QVariant {
            asked << key;
            return key == QLatin1String("window/terminalFontSize") ? QVariant("15") : QVariant();
        };
        // Nicht gespeichert heißt Vorgabe: Die Warnung ist an, eine Sicht mit „an“ ändert nichts.
        const SettingsComparison c = compareSettings(viewOf({{"window/terminalFontSize", 15}, {"window/pasteWarnMultiline", true}, {"window/copyOnSelect", true},
                                                             {"ui/language", "de"}, {"mcp/token", "geheim"}}), current, m_rules, true);
        QCOMPARE(c.differences, (QList<SettingDifference>{{"ui/language", QJsonValue::Undefined, "de", false, {}}, {"window/copyOnSelect", false, true, false, {}}}));
        QCOMPARE(c.unusable.size(), 1);
        QVERIFY(!asked.contains("mcp/token"));
        // Ein Schema, das die Sicht mitbringt, darf sie auch wählen.
        QVERIFY(compareSettings(viewOf({{"colorSchemes/dark", "Meins"}, {"colorSchemes/imported", QJsonArray{kScheme}}}), {}, m_rules, true).unusable.isEmpty());
    }

    // Eigene Farbschemata: Nichts Heutiges geht verloren, nichts wird überschrieben, zweimal legt nichts doppelt an.
    void ownSchemesAreAddedNeverReplaced()
    {
        const auto line = [](const QString &name, const QString &fg) { return name + '|' + fg + kScheme.mid(kScheme.indexOf(u'|', 6)); };
        const QString key = QStringLiteral("colorSchemes/imported");
        QStringList here{line("A", "1"), line("B", "2")};
        QVariant dark = QStringLiteral("A");
        const auto rules = [&] {
            SettingRules r = m_rules;
            for (const QString &l : std::as_const(here)) r.schemes << l.section(u'|', 0, 0);
            return r;
        };
        const auto compare = [&](const QJsonObject &o) {
            return compareSettings(viewOf(o), [&](const QString &k) { return k == key ? QVariant(here) : k == QLatin1String("colorSchemes/dark") ? dark : QVariant(); },
                                   rules(), false);
        };
        const auto find = [](const SettingsComparison &c, const QString &k) {
            for (const SettingDifference &d : c.differences) if (d.key == k) return d;
            return SettingDifference{};
        };
        QVERIFY(compare({{key, QJsonArray{}}}).differences.isEmpty());                                 // die Sicht kennt keines
        QVERIFY(compare({{key, QJsonArray{line("A", "1")}}}).differences.isEmpty());                    // B fehlt ihr: kein Unterschied

        const QJsonObject view{{key, QJsonArray{line("A", "f"), line("C", "3"), line("Dracula", "4")}}, {"colorSchemes/dark", "A"}, {"colorSchemes/light", "C"}};
        const SettingsComparison c = compare(view);
        QVERIFY(c.unusable.isEmpty());
        QCOMPARE(find(c, key).added, (QStringList{"A (2)", "C", "Dracula (2)"}));
        const QStringList all = find(c, key).there.toVariant().toStringList();
        QCOMPARE(all, (QStringList{line("A", "1"), line("B", "2"), line("A (2)", "f"), line("C", "3"), line("Dracula (2)", "4")}));
        QCOMPARE(find(c, "colorSchemes/dark").there, QJsonValue("A (2)"));                             // gewählt war das der Sicht
        QCOMPARE(find(c, "colorSchemes/light").there, QJsonValue("C"));

        here = all;                                                                                    // übernommen, dann noch einmal
        dark = QStringLiteral("A (2)");
        const SettingsComparison again = compare(view);
        QCOMPARE(find(again, key).key, QString());
        QCOMPARE(find(again, "colorSchemes/dark").key, QString());
        // Eine dritte Fassung von A bekommt die nächste Nummer.
        QCOMPARE(find(compare({{key, QJsonArray{line("A", "9")}}}), key).added, QStringList{"A (3)"});
    }

    // Ein Kürzel der Sicht, das hier schon einer anderen Aktion gehört: Das heutige bleibt.
    void takenKeysStay()
    {
        SettingRules rules = m_rules;
        rules.keys = {{"actFind", "Ctrl+J"}, {"actSplitH", "Ctrl+E"}, {"actSplitV", "Ctrl+O"}, {"actVault", ""}, {"actAbout", ""}};
        const auto compare = [&](const QJsonObject &o) {
            return compareSettings(viewOf(o), [&](const QString &k) { return QVariant(rules.keys.value(k.mid(8))); }, rules, false);
        };
        SettingsComparison c = compare({{"hotkeys/actSplitH", "ctrl+j"}, {"hotkeys/actSplitV", "Ctrl+P"}});
        QCOMPARE(c.keysTaken, (QList<KeysTaken>{{"hotkeys/actSplitH", "actFind"}}));
        QCOMPARE(c.differences.size(), 1);
        QCOMPARE(c.differences.first().key, QStringLiteral("hotkeys/actSplitV"));
        c = compare({{"hotkeys/actFind", "Ctrl+E"}, {"hotkeys/actSplitH", "Ctrl+J"}});                 // getauscht: beide gehen
        QVERIFY(c.keysTaken.isEmpty() && c.differences.size() == 2);
        // Fällt eines weg, gehört sein heutiges wieder ihm: Dann bleibt auch das zweite.
        c = compare({{"hotkeys/actFind", "Ctrl+O"}, {"hotkeys/actSplitH", "Ctrl+J"}});
        QCOMPARE(c.keysTaken, (QList<KeysTaken>{{"hotkeys/actFind", "actSplitV"}, {"hotkeys/actSplitH", "actFind"}}));
        QVERIFY(c.differences.isEmpty());
    }

    void protectionIsPointedOut_data()
    {
        QTest::addColumn<QString>("key");
        QTest::addColumn<bool>("safe");
        QTest::newRow("paste") << "window/pasteWarnMultiline" << true;
        QTest::newRow("clipboard") << "window/appClipboardWrite" << false;
    }
    void protectionIsPointedOut()
    {
        QFETCH(QString, key);
        QFETCH(bool, safe);
        const auto warn = [&](bool there, bool foreign) {
            const SettingsComparison c = compareSettings(viewOf({{key, there}, {"window/copyOnSelect", true}}), [&](const QString &k) { return k == key ? QVariant(!there) : QVariant(); },
                                                         m_rules, foreign);
            if (c.differences.size() != 2) qFatal("rows");
            for (const auto &d : c.differences)
                if (d.key != key && d.warn) qFatal("warned about an ordinary setting");
            for (const auto &d : c.differences)
                if (d.key == key) return d.warn;
            return false;
        };
        QVERIFY(isProtection(key));
        QVERIFY(warn(!safe, false));       // senkt den Schutz
        QVERIFY(!warn(safe, false));       // eigene Sicht, hebt ihn
        QVERIFY(warn(!safe, true));
        QVERIFY(warn(safe, true));
    }

    /// „Vor dem Schließen nachfragen“ hat drei Stufen: 0 immer, 1 nur wenn etwas läuft, 2 nie.
    void askingBeforeClosingIsAProtection()
    {
        const QString key = QStringLiteral("window/confirmClose");
        QVERIFY(isProtection(key) && isSettingKey(key));
        const auto diff = [&](const QVariant &here, int there, bool foreign) {
            return compareSettings(viewOf({{key, there}}), [&](const QString &) { return here; }, m_rules, foreign).differences;
        };
        QVERIFY(diff({}, 0, false).isEmpty());                                     // nicht gespeichert heißt immer
        for (int here : {0, 1, 2})
            for (int there : {0, 1, 2}) {
                const auto d = diff(QString::number(here), there, false);
                QCOMPARE(d.size(), here == there ? 0 : 1);
                if (here == there) continue;
                QCOMPARE(d.first().warn, there > here);
                QVERIFY(diff(here, there, true).first().warn);
            }
        QVERIFY(!settingProblem(key, 3, m_rules).isEmpty());
    }

    /// Die Vorgaben stehen in Main.qml; weichen sie ab, meldete der Vergleich Falsches.
    void presetsMatchTheApp()
    {
        QFile f(QStringLiteral(QTMUX_SOURCE_DIR) + "/qml/Main.qml");
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QString qml = QString::fromUtf8(f.readAll());
        int found = 0;
        for (const QString &key : settingPatterns()) {
            if (!key.startsWith("window/") || key == QLatin1String("window/terminalFontFamily")) continue;
            const QRegularExpression re("property (?:bool|int) " + key.mid(7) + ": (\\w+)");
            const auto m = re.match(qml);
            QVERIFY2(m.hasMatch(), qPrintable(key));
            const QJsonValue preset = storedSetting(key, m.captured(1));
            QVERIFY(compareSettings(viewOf({{key, preset}}), {}, m_rules, true).differences.isEmpty());
            ++found;
        }
        QCOMPARE(found, 10);

        // Das Design steht nicht in Main.qml: Vorgabe ist der erste Wert der Aufzählung.
        const auto textOf = [](const char *file) {
            QFile h(QStringLiteral(QTMUX_SOURCE_DIR) + QLatin1String(file));
            return h.open(QIODevice::ReadOnly) ? QString::fromUtf8(h.readAll()) : QString();
        };
        QVERIFY(textOf("/src/viewmodels/Theme.cpp").contains("\"ui/themeMode\"), static_cast<int>(System)"));
        QVERIFY(QRegularExpression("enum (?:class )?Mode \\{\\s*System\\b(?!\\s*=\\s*[1-9])").match(textOf("/src/viewmodels/Theme.h")).hasMatch());
        QVERIFY(compareSettings(viewOf({{"ui/themeMode", 0}}), {}, m_rules, true).differences.isEmpty());
    }
};

}  // namespace qtmux

QTEST_GUILESS_MAIN(qtmux::TestSavedViewSettings)
#include "tst_savedviewsettings.moc"
