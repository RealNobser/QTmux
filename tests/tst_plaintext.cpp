// Texte von außen erscheinen als reiner Text (QTMUX-167, S1). Der Wächter liest JEDE QML-Datei des
// Programms: Ein Element, dessen Text nicht nur aus festen Texten besteht, braucht
// `textFormat: Text.PlainText`, ein Menüeintrag oder Knopf (sein Label bietet das nicht) den
// Baustein NameMenuItem, oder die Stelle steht mit Grund in der Ausnahmeliste. Eine neue Stelle
// wird so rot, ohne dass jemand sie einträgt. Grund der Regel: `Text` liest sonst Auszeichnung,
// und ein Titel wie `<img src=…>` lädt eine Adresse.
#include <QDirIterator>
#include <QFile>
#include <QRegularExpression>
#include <QSet>
#include <QTest>

namespace {

struct Finding { int line; QString type; QString expression; };

// Kommentare durch Leerzeichen ersetzen (Zeilen und Stellen bleiben).
QString withoutComments(const QString &in)
{
    QString s = in;
    for (qsizetype i = 0; i < s.size();) {
        const QChar c = s.at(i);
        if (c == '"' || c == '\'' || c == '`') {
            for (++i; i < s.size() && s.at(i) != c; ++i) if (s.at(i) == '\\') ++i;
            ++i;
        } else if (c == '/' && i + 1 < s.size() && s.at(i + 1) == '/') {
            while (i < s.size() && s.at(i) != '\n') s[i++] = ' ';
        } else if (c == '/' && i + 1 < s.size() && s.at(i + 1) == '*') {
            while (i < s.size() && !(s.at(i) == '*' && i + 1 < s.size() && s.at(i + 1) == '/')) { if (s.at(i) != '\n') s[i] = ' '; ++i; }
            for (int k = 0; k < 2 && i < s.size(); ++k) s[i++] = ' ';
        } else {
            ++i;
        }
    }
    return s;
}

// Stelle hinter der Klammer, die zu der bei `open` gehört.
qsizetype skipBlock(const QString &s, qsizetype open)
{
    int depth = 0;
    for (qsizetype i = open; i < s.size(); ++i) {
        const QChar c = s.at(i);
        if (c == '"' || c == '\'' || c == '`') { for (++i; i < s.size() && s.at(i) != c; ++i) if (s.at(i) == '\\') ++i; continue; }
        if (c == '{' || c == '(' || c == '[') ++depth;
        if ((c == '}' || c == ')' || c == ']') && --depth == 0) return i + 1;
    }
    return s.size();
}

// Der Ausdruck ab `from`: bis zum Zeilenende bzw. `;`, über Folgezeilen, solange er offen ist.
QString expressionAt(const QString &s, qsizetype from)
{
    qsizetype i = from;
    while (i < s.size()) {
        const QChar c = s.at(i);
        if (c == '"' || c == '\'' || c == '`') { for (++i; i < s.size() && s.at(i) != c; ++i) if (s.at(i) == '\\') ++i; ++i; continue; }
        if (c == '{' || c == '(' || c == '[') { i = skipBlock(s, i); continue; }
        if (c == ';' || c == '}') break;
        if (c == '\n') {
            const QString so = s.mid(from, i - from).trimmed();
            static const QRegularExpression cont(QStringLiteral("^\\s*[+?:.|&]"));
            const bool openEnd = so.isEmpty() || QStringLiteral("+?:|&(,=").contains(so.back());
            if (!openEnd && !cont.matchView(QStringView(s).mid(i + 1, 200)).hasMatch()) break;
        }
        ++i;
    }
    return s.mid(from, i - from).simplified();
}

// Teilt auf oberster Ebene an `sep`.
QStringList splitTop(const QString &s, QChar sep)
{
    QStringList out;
    qsizetype start = 0;
    for (qsizetype i = 0; i < s.size(); ++i) {
        const QChar c = s.at(i);
        if (c == '"' || c == '\'' || c == '`') { for (++i; i < s.size() && s.at(i) != c; ++i) if (s.at(i) == '\\') ++i; continue; }
        if (c == '{' || c == '(' || c == '[') { i = skipBlock(s, i) - 1; continue; }
        if (c == sep) { out << s.mid(start, i - start); start = i + 1; }
    }
    return out << s.mid(start);
}

// Besteht das ERGEBNIS nur aus festen Texten (Literale, qsTr, verkettet oder per Bedingung gewählt)?
bool onlyFixedText(const QString &in)
{
    QString s = in.trimmed();
    if (s.startsWith('(') && skipBlock(s, 0) == s.size()) return onlyFixedText(s.mid(1, s.size() - 2));
    const QStringList q = splitTop(s, '?');
    if (q.size() > 1) {
        // Bedingung ? A : B (B darf wieder eine Bedingung sein). Die Bedingung selbst wird nie gezeigt.
        const QString rest = s.mid(q.first().size() + 1);
        int depth = 0;
        for (qsizetype i = 0; i < rest.size(); ++i) {
            const QChar c = rest.at(i);
            if (c == '"') { for (++i; i < rest.size() && rest.at(i) != c; ++i) if (rest.at(i) == '\\') ++i; continue; }
            if (c == '{' || c == '(' || c == '[') { i = skipBlock(rest, i) - 1; continue; }
            if (c == '?') ++depth;
            if (c == ':' && depth-- == 0) return onlyFixedText(rest.left(i)) && onlyFixedText(rest.mid(i + 1));
        }
        return false;
    }
    for (const QString &part : splitTop(s, '+')) {
        static const QRegularExpression lit(QStringLiteral(
            R"(^\s*(?:qsTr\(\s*"(?:[^"\\]|\\.)*"(?:\s*\+\s*"(?:[^"\\]|\\.)*")*\s*\)|"(?:[^"\\]|\\.)*")\s*$)"));
        if (!lit.match(part).hasMatch()) return false;
    }
    return true;
}

const QSet<QString> kTexts{"Text", "Label", "ToolTip"};
// Ihr Label ist ein Standard-Label von Qt (AutoText, „&“ als Marke) ohne Eigenschaft für das Format.
const QSet<QString> kControls{"Button", "ToolButton", "MenuItem", "AppMenuItem", "ShortcutMenuItem", "CheckBox",
                              "RadioButton", "Switch", "ItemDelegate", "TabButton", "Action", "IconToolButton", "BarButton"};

QList<Finding> findingsIn(const QString &source)
{
    const QString s = withoutComments(source);
    QList<Finding> out;
    static const QRegularExpression element(QStringLiteral(R"((?<![\w.])([A-Z]\w*)\s*\{)"));
    static const QRegularExpression textProp(QStringLiteral(R"((?<![\w.])text\s*:(?!:))"));
    static const QRegularExpression plain(QStringLiteral(R"((?<![\w.])textFormat\s*:\s*Text\.PlainText\b)"));
    for (auto it = element.globalMatch(s); it.hasNext();) {
        const auto m = it.next();
        const QString type = m.captured(1);
        const bool text = kTexts.contains(type);
        if (!text && !kControls.contains(type)) continue;
        const qsizetype open = m.capturedEnd() - 1;
        const QString body = s.mid(open + 1, skipBlock(s, open) - open - 2);
        // Nur die eigenen Eigenschaften: Inhalte von Klammern leeren, Stellen behalten.
        QString own = body;
        for (qsizetype i = 0; i < own.size(); ++i) {
            const QChar c = own.at(i);
            if (c == '"' || c == '\'' || c == '`') { for (++i; i < own.size() && own.at(i) != c; ++i) if (own.at(i) == '\\') ++i; continue; }
            if (c == '{') { const qsizetype e = skipBlock(own, i); for (qsizetype k = i + 1; k < e - 1; ++k) if (own.at(k) != '\n') own[k] = ' '; i = e - 1; }
        }
        // Der Hinweis der Werkzeugleiste ist ein angehängter ToolTip (IconToolButton.qml).
        static const QRegularExpression tipProp(QStringLiteral(R"((?<![\w.])tip\s*:(?!:))"));
        const auto t = (type == QLatin1String("IconToolButton") || type == QLatin1String("BarButton") ? tipProp : textProp).match(own);
        if (!t.hasMatch() || (text && plain.match(own).hasMatch())) continue;
        const QString expr = expressionAt(body, t.capturedEnd());
        if (onlyFixedText(expr)) continue;
        out << Finding{int(QStringView(s).left(open).count(QLatin1Char('\n'))) + 1, type, expr};
    }
    // Angehängte ToolTips (`ToolTip.text:`, `ToolTip.show(…)`) kennen kein Textformat: Fremder Text
    // gehört in AppToolTip.
    static const QRegularExpression attached(QStringLiteral(R"((?<![\w])ToolTip\s*\.\s*(?:text\s*:|show\s*\())"));
    for (auto it = attached.globalMatch(s); it.hasNext();) {
        const auto m = it.next();
        const bool call = m.captured().endsWith(QLatin1Char('('));
        const QString expr = call ? splitTop(s.mid(m.capturedEnd(), skipBlock(s, m.capturedEnd() - 1) - m.capturedEnd() - 1), ',').first().trimmed()
                                  : expressionAt(s, m.capturedEnd());
        if (!onlyFixedText(expr)) out << Finding{int(QStringView(s).left(m.capturedStart()).count(QLatin1Char('\n'))) + 1, QStringLiteral("ToolTip.text"), expr};
    }
    return out;
}

struct Exception { const char *file; const char *expression; const char *reason; };
// Kurz halten: nur Stellen, deren Text nachweislich allein aus dem Programm kommt.
const Exception kExceptions[] = {
    {"qml/Ui/NameMenuItem.qml", "item.label.replace(", "gezeichnet wird das eigene contentItem; `text` geht nur an die native Leiste"},
    {"qml/Main.qml", "mcp.listening ? qsTr(", "Adresse und Port aus QTmux' eigenem Server, geprüft in McpAccess"},
    {"qml/bars/HeaderBar.qml", "bar.mcpListening ? qsTr(", "Adresse und Port aus QTmux' eigenem Server, geprüft in McpAccess"},
    {"qml/prefs/CatHotkeys.qml", "Hotkeys.bindings[row.modelData]", "Kürzel aus QKeySequence, keine Auszeichnung möglich"},
    {"qml/prefs/CatUpdates.qml", "page.t(", "fester Text aus dem Katalog des Updaters"},
    {"qml/dialogs/ProxyAuthDialog.qml", "dlg.a.rememberLabel", "fester Text aus dem Katalog des Updaters"},
    {"qml/sidebar/Sidebar.qml", "sidebar.compact ? \"\" : sidebar.newTypeLabel", "Art der neuen Sitzung: feste Texte (Main.typeLabel)"},
    {"qml/Ui/IconToolButton.qml", "tip", "Beschriftung der Werkzeugleiste; jede Aufrufstelle (`tip:`) prüft dieser Wächter selbst"},
    {"qml/bars/HeaderBar.qml", "qsTr(\"Neue Session: %1\").arg(bar.newTypeLabel", "Art der neuen Sitzung: feste Texte (Main.typeLabel)"},
    {"qml/bars/HeaderBar.qml", "bar.buttonName(btn.key)", "feste Namen der Knöpfe (buttonName)"},
    {"qml/bars/HeaderBar.qml", "moreMenu.visible ? \"\" : fullName", "feste Namen der Knöpfe (buttonName)"},
    {"qml/bars/HeaderBar.qml", "bar.searchShortcutText.length > 0 ?", "Kürzel aus QKeySequence, keine Auszeichnung möglich"},
    {"qml/bars/HeaderBar.qml", "shortcut.length > 0 ? what +", "zwei feste Sätze und ein Kürzel aus QKeySequence"},
    {"qml/Ui/UpdateHint.qml", "tip", "Satz und Tooltip des Hinweises, beide aus dem Katalog des Updaters"},
    {"qml/Ui/UpdateHint.qml", "root.h.", "feste Texte aus dem Katalog des Updaters (n.dismiss, n.tip.avail)"},
    {"qml/dialogs/UpdateNotes.qml", "root.styled(", "Teilset aus <b>, <a>, <code>; der Hub maskiert alles Übrige (ReleaseNotes.cpp)"},
    {"qml/dialogs/UpdateNotes.qml", "blk.modelData.title", "wie oben: vom Hub maskiert"},
    {"qml/Ui/AppToolTip.qml", "control.text", "Format aus der Eigenschaft textFormat, siehe ownComponentsArePlain"},
    {"qml/Ui/AppComboBox.qml", "{ if (!cb.textRole)", "Format aus der Eigenschaft textFormat, siehe ownComponentsArePlain"},
};

}  // namespace

class tst_plaintext : public QObject {
    Q_OBJECT
private slots:
    void everyTextOfTheProgram()
    {
        const QString root = QStringLiteral(QTMUX_SOURCE_DIR "/");
        QStringList bad;
        QSet<int> used;
        int files = 0;
        for (QDirIterator it(root + "qml", {"*.qml"}, QDir::Files, QDirIterator::Subdirectories); it.hasNext();) {
            it.next();
            ++files;
            QFile f(it.filePath());
            QVERIFY(f.open(QIODevice::ReadOnly));
            const QString rel = it.filePath().mid(root.size());
            for (const Finding &x : findingsIn(QString::fromUtf8(f.readAll()))) {
                bool ok = false;
                for (int i = 0; i < int(std::size(kExceptions)); ++i)
                    if (rel == QLatin1String(kExceptions[i].file) && x.expression.startsWith(QString::fromUtf8(kExceptions[i].expression))) { ok = true; used << i; }
                if (!ok) bad << QStringLiteral("%1:%2 %3: %4").arg(rel).arg(x.line).arg(x.type, x.expression.left(90));
            }
        }
        QVERIFY2(files > 40, qPrintable(QString::number(files)));   // er hat die Dateien wirklich gefunden
        QVERIFY2(bad.isEmpty(), qPrintable(QStringLiteral("%1 Stellen ohne reines Textformat:\n").arg(bad.size()) + bad.join('\n')));
        // Eine Ausnahme ohne Stelle ist überholt und könnte später etwas Neues verdecken.
        for (int i = 0; i < int(std::size(kExceptions)); ++i) QVERIFY2(used.contains(i), kExceptions[i].expression);
    }

    void theGuardBites_data()
    {
        QTest::addColumn<QString>("qml");
        QTest::addColumn<int>("found");
        const auto row = [](const char *n, const char *q, int f) { QTest::newRow(n) << QString::fromUtf8(q) << f; };
        row("Bindung ohne Format", "Text { text: s.title }", 1);
        row("Bindung mit Format", "Text { textFormat: Text.PlainText; text: s.title }", 0);
        row("Format nur im Kind", "Text { text: s.title\n Text { textFormat: Text.PlainText; text: x } }", 1);
        row("Format nur im Kommentar", "Text { // textFormat: Text.PlainText\n text: s.title }", 1);
        row("fester Text", "Label { text: qsTr(\"Fest \" + \"er\") }", 0);
        row("fester Text je Bedingung", "Label { text: a ? qsTr(\"A\") : b ? \"B\" : qsTr(\"C\") }", 0);
        row("Bedingung mit fremdem Zweig", "Label { text: a ? qsTr(\"A\") : name }", 1);
        row("mehrzeilig", "Label { text: qsTr(\"A\")\n     + name }", 1);
        row("arg", "Label { text: qsTr(\"Von %1\").arg(f) }", 1);
        row("Block", "Label { text: { const f = x; return f } }", 1);
        row("Klammer im Text", "Label { text: \"}\" + name }", 1);
        row("ToolTip", "ToolTip { text: name }", 1);
        row("Menüeintrag", "AppMenuItem { text: modelData.name }", 1);
        row("angehängter ToolTip", "Item { ToolTip.visible: h; ToolTip.text: s.title }", 1);
        row("angehängter ToolTip, fest", "Item { ToolTip.text: qsTr(\"Fest\") }", 0);
        row("Hinweis der Werkzeugleiste", "IconToolButton { tip: s.title }", 1);
        row("Hinweis der Werkzeugleiste, fest", "IconToolButton { tip: qsTr(\"Fest\") }", 0);
        row("ToolTip.show", "Item { onX: ToolTip.show(s.title, 500) }", 1);
        row("Baustein für Namen", "NameMenuItem { label: modelData.name }", 0);
        row("StyledText genügt nicht", "Text { textFormat: Text.StyledText; text: html }", 1);
        row("Eigenschaft fremden Namens", "Text { property string subtext: x; text: \"fest\" }", 0);
    }
    void theGuardBites()
    {
        QFETCH(QString, qml);
        QFETCH(int, found);
        QCOMPARE(int(findingsIn(qml).size()), found);
    }

    /// Die Bausteine, auf die sich die Regel verlässt, tragen das Format selbst.
    void ownComponentsArePlain()
    {
        for (const char *n : {"AppToolTip", "AppComboBox"}) {
            QFile f(QStringLiteral(QTMUX_SOURCE_DIR "/qml/Ui/") + QLatin1String(n) + ".qml");
            QVERIFY(f.open(QIODevice::ReadOnly));
            QVERIFY2(QString::fromUtf8(f.readAll()).contains("property int textFormat: Text.PlainText"), n);
        }
        QFile section(QStringLiteral(QTMUX_SOURCE_DIR "/qml/Ui/SectionLabel.qml"));   // selbst ein Text
        QVERIFY(section.open(QIODevice::ReadOnly));
        QVERIFY(QString::fromUtf8(section.readAll()).contains("textFormat: Text.PlainText"));
        // Überschreiben darf es niemand.
        for (QDirIterator it(QStringLiteral(QTMUX_SOURCE_DIR "/qml"), {"*.qml"}, QDir::Files, QDirIterator::Subdirectories); it.hasNext();) {
            it.next();
            if (it.fileName() == QLatin1String("UpdateNotes.qml")) continue;   // eigene Auszeichnung des Updaters
            QFile f(it.filePath());
            QVERIFY(f.open(QIODevice::ReadOnly));
            static const QRegularExpression rich(QStringLiteral(R"(textFormat\s*:\s*(?:Text|TextEdit|Label)\.(?!PlainText))"));
            QVERIFY2(!rich.match(withoutComments(QString::fromUtf8(f.readAll()))).hasMatch(), qPrintable(it.fileName()));
        }
    }
};

QTEST_APPLESS_MAIN(tst_plaintext)
#include "tst_plaintext.moc"
