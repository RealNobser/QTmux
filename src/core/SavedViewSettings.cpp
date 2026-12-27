#include "SavedViewSettings.h"

#include "PlainText.h"

#include <QCoreApplication>
#include <QHash>
#include <QJsonArray>
#include <QRegularExpression>

#include <cmath>

// Übersetzung: Kontext ausdrücklich, Grund in Hierarchy.cpp.
namespace qtmux::savedview {
namespace {

const QString kHotkeys = QStringLiteral("hotkeys/");
const QString kImported = QStringLiteral("colorSchemes/imported");

enum class Form { Truth, Number, Language, Family, Scheme, SchemeList, Hotkey };
struct Rule {
    Form form;
    int low = 0;
    int high = 0;
    QJsonValue preset = QJsonValue::Undefined;   ///< Vorgabe der App; `test_savedviewsettings` liest sie aus Main.qml nach
};

const QHash<QString, Rule> &fixedRules()
{
    static const QHash<QString, Rule> rules{
        {QStringLiteral("ui/language"), {Form::Language}},
        {QStringLiteral("ui/themeMode"), {Form::Number, 0, 2, 0}},
        {QStringLiteral("window/terminalFontFamily"), {Form::Family}},
        {QStringLiteral("window/terminalFontSize"), {Form::Number, 6, 40, 13}},
        {QStringLiteral("window/terminalLigatures"), {Form::Truth, 0, 0, false}},
        {QStringLiteral("window/terminalGpuRendering"), {Form::Truth, 0, 0, true}},
        {QStringLiteral("window/announceHyperlinks"), {Form::Truth, 0, 0, false}},
        {QStringLiteral("window/copyOnSelect"), {Form::Truth, 0, 0, false}},
        {QStringLiteral("window/rightClickPaste"), {Form::Truth, 0, 0, false}},
        {QStringLiteral("window/pasteWarnMultiline"), {Form::Truth, 0, 0, true}},
        {QStringLiteral("window/confirmClose"), {Form::Number, 0, 2, 0}},
        {QStringLiteral("window/altScrollMode"), {Form::Number, 0, 1, 0}},
        {QStringLiteral("window/appClipboardWrite"), {Form::Truth, 0, 0, true}},
        {QStringLiteral("colorSchemes/dark"), {Form::Scheme}},
        {QStringLiteral("colorSchemes/light"), {Form::Scheme}},
        {kImported, {Form::SchemeList}},
    };
    return rules;
}

std::optional<Rule> ruleOf(const QString &key)
{
    if (const auto it = fixedRules().constFind(key); it != fixedRules().cend()) return *it;
    if (key.startsWith(kHotkeys)) return Rule{Form::Hotkey};
    return std::nullopt;
}

bool plainLine(const QString &text, int most) { return text.size() <= most && !plaintext::hasForbidden(text, false); }

/// Schreibweise von `QKeySequence::PortableText`: bis zu vier Griffe, getrennt durch Komma und Leerzeichen. Der Kern
/// kennt QtGui nicht; geprüft wird die Form, nicht ob es die Taste gibt.
bool looksLikeKeys(const QString &text)
{
    static const QRegularExpression keys(QStringLiteral(
        R"(\A(?<one>(?:(?:Ctrl|Shift|Alt|Meta|Num)\+)*(?:[^\s\p{C}]|[A-Za-z][A-Za-z0-9 /()_-]{0,40}))(?:, (?&one)){0,3}\z)"),
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption);
    return plainLine(text, 200) && keys.match(text).hasMatch();
}

/// Eine Zeile aus `ColorSchemeRegistry`: `name|fg|bg|cursor|dark|a0,…,a15`, Farben hexadezimal ohne `#`.
bool looksLikeScheme(const QString &line)
{
    static const QRegularExpression scheme(QStringLiteral(
        R"(\A[^|]*[^|\s][^|]*\|(?:[0-9a-f]{1,6}\|){3}[01]\|[0-9a-f]{1,6}(?:,[0-9a-f]{1,6}){15}\z)"), QRegularExpression::CaseInsensitiveOption);
    return plainLine(line, limits::kMaxText) && scheme.match(line).hasMatch();
}

bool fits(const QString &key, const Rule &r, const QJsonValue &v, const SettingRules &rules)
{
    switch (r.form) {
    case Form::Truth: return v.isBool();
    case Form::Number: {
        const double d = v.toDouble(NAN);
        return d >= r.low && d <= r.high && d == std::floor(d);
    }
    case Form::Language: return v == QLatin1String("de") || v == QLatin1String("en");
    case Form::Family: return v.isString() && plainLine(v.toString(), limits::kMaxName);   // leer = Schrift des Systems
    case Form::Scheme: return v.isString() && rules.schemes.contains(v.toString());
    case Form::SchemeList: {
        if (!v.isArray() || v.toArray().size() > limits::kMaxSettingItems) return false;
        for (const QJsonValue &e : v.toArray())
            if (!e.isString() || !looksLikeScheme(e.toString())) return false;
        return true;
    }
    case Form::Hotkey: return v.isString() && rules.actions.contains(key.mid(kHotkeys.size())) && looksLikeKeys(v.toString());
    }
    return false;
}

}  // namespace

bool isProtection(const QString &key)
{
    return key == QLatin1String("window/pasteWarnMultiline") || key == QLatin1String("window/appClipboardWrite")
           || key == QLatin1String("window/confirmClose");
}

namespace {

struct MergedSchemes {
    QJsonArray lines;                  ///< die heutigen, dahinter die neuen
    QStringList added;
    QHash<QString, QString> renamed;   ///< Name in der Sicht → Name hier
};
/// `taken` nennt alle Schemata, auch die mitgelieferten. Zweimal dasselbe legt nichts doppelt an.
MergedSchemes mergeSchemes(const QJsonArray &here, const QJsonArray &there, const QStringList &taken)
{
    MergedSchemes out{here, {}, {}};
    QHash<QString, QString> colors;    // je vergebenem Namen die Farben; mitgelieferte ohne
    for (const QString &name : taken) colors.insert(name, {});
    const auto split = [](const QJsonValue &v) {
        const QString line = v.toString();
        const qsizetype bar = line.indexOf(u'|');
        return qMakePair(line.left(bar), line.mid(bar + 1));
    };
    for (const QJsonValue &v : here) colors.insert(split(v).first, split(v).second);
    for (const QJsonValue &v : there) {
        const auto [name, look] = split(v);
        if (out.renamed.contains(name)) continue;   // wie beim Laden: der erste gilt
        QString now = name;
        for (int n = 2; colors.contains(now) && colors.value(now).compare(look, Qt::CaseInsensitive) != 0; ++n)
            now = name + QStringLiteral(" (%1)").arg(n);
        out.renamed.insert(name, now);
        if (colors.contains(now)) continue;
        colors.insert(now, look);
        out.lines.append(QString(now + u'|' + look));
        out.added << now;
    }
    return out;
}

/// Kürzel, die nach dem Übernehmen zwei Aktionen hätten: Das der Sicht fällt weg, bis keines mehr doppelt ist.
void dropTakenKeys(SettingsComparison *c, const QHash<QString, QString> &now)
{
    QHash<QString, QString> after = now;
    for (const SettingDifference &d : c->differences)
        if (d.key.startsWith(kHotkeys)) after.insert(d.key.mid(kHotkeys.size()), d.there.toString());
    for (bool again = true; again;) {
        again = false;
        for (qsizetype i = 0; i < c->differences.size() && !again; ++i) {
            const QString key = c->differences.at(i).key;
            if (!key.startsWith(kHotkeys)) continue;
            const QString action = key.mid(kHotkeys.size());
            QStringList others;
            for (auto it = after.cbegin(); it != after.cend(); ++it)
                if (it.key() != action && it->compare(after.value(action), Qt::CaseInsensitive) == 0) others << it.key();
            if (others.isEmpty()) continue;
            others.sort();
            c->keysTaken.append({key, others.first()});
            after.insert(action, now.value(action));
            c->differences.removeAt(i);
            again = true;
        }
    }
}

}  // namespace

QString settingProblem(const QString &key, const QJsonValue &value, const SettingRules &rules)
{
    const auto rule = ruleOf(key);
    if (!isSettingKey(key) || !rule) return QCoreApplication::translate("qtmux::savedview", "Diese Einstellung gehört nicht zu einer Sicht.");
    if (rule->form == Form::Hotkey && !rules.actions.contains(key.mid(kHotkeys.size())))
        return QCoreApplication::translate("qtmux::savedview", "Diese Aktion gibt es in dieser Fassung von QTmux nicht.");
    if (rule->form == Form::Scheme && value.isString() && !rules.schemes.contains(value.toString()))
        return QCoreApplication::translate("qtmux::savedview", "Dieses Farbschema gibt es hier nicht.");
    if (!fits(key, *rule, value, rules)) return QCoreApplication::translate("qtmux::savedview", "Der Wert passt nicht zu dieser Einstellung.");
    return {};
}

QJsonValue storedSetting(const QString &key, const QVariant &stored)
{
    const auto rule = ruleOf(key);
    if (!rule || !stored.isValid()) return QJsonValue::Undefined;
    const QString text = stored.toString();
    switch (rule->form) {
    case Form::Truth:
        // Wie `applySettingValue` in Main.qml.
        return stored.typeId() == QMetaType::Bool ? stored.toBool() : text == QLatin1String("true") || text == QLatin1String("1");
    case Form::Number: {
        bool ok = false;
        const int n = stored.toInt(&ok);
        return ok ? QJsonValue(n) : QJsonValue(QJsonValue::Undefined);
    }
    case Form::SchemeList: return QJsonArray::fromStringList(stored.toStringList());
    case Form::Language:
    case Form::Family:
    case Form::Scheme:
    case Form::Hotkey: return text;
    }
    return QJsonValue::Undefined;
}

QJsonObject settingsToSave(const QStringList &keys, const std::function<QVariant(const QString &)> &current)
{
    QJsonObject out;
    for (auto it = fixedRules().cbegin(); it != fixedRules().cend(); ++it)
        if (!it->preset.isUndefined()) out.insert(it.key(), it->preset);
    for (const QString &key : keys) {
        if (!isSettingKey(key)) continue;
        if (const QJsonValue v = storedSetting(key, current(key)); !v.isUndefined()) out.insert(key, v);
    }
    return out;
}

SettingsComparison compareSettings(const SavedView &view, const std::function<QVariant(const QString &)> &current, const SettingRules &given,
                                   bool foreign)
{
    SettingsComparison out;
    SettingRules rules = given;
    // Ein Schema, das die Sicht selbst mitbringt, gibt es nach dem Übernehmen, vielleicht unter anderem Namen.
    MergedSchemes schemes;
    if (const QJsonValue own = view.settings.value(kImported); settingProblem(kImported, own, rules).isEmpty()) {
        schemes = mergeSchemes(storedSetting(kImported, current ? current(kImported) : QVariant()).toArray(), own.toArray(), given.schemes);
        rules.schemes << schemes.renamed.keys();
    }

    for (auto it = view.settings.constBegin(); it != view.settings.constEnd(); ++it) {
        const QString key = it.key();
        QJsonValue there = it.value();
        if (const QString why = settingProblem(key, there, rules); !why.isEmpty()) {
            out.unusable.append({Omission::What::Setting, plaintext::oneLine(key, limits::kMaxName), {}, why});
            continue;
        }
        const Rule rule = *ruleOf(key);
        if (rule.form == Form::SchemeList) {
            if (!schemes.added.isEmpty())
                out.differences.append({key, storedSetting(key, current ? current(key) : QVariant()), schemes.lines, false, schemes.added});
            continue;
        }
        if (rule.form == Form::Scheme) there = schemes.renamed.value(there.toString(), there.toString());
        QJsonValue here = storedSetting(key, current ? current(key) : QVariant());
        if (here.isUndefined()) here = rule.preset;
        if (here == there) continue;
        // Warnen schützt eingeschaltet, Schreiben in die Zwischenablage ausgeschaltet; „Vor dem Schließen nachfragen“
        // schützt am meisten mit 0 (immer).
        const bool lowers = key == QLatin1String("window/confirmClose") ? there.toInt() > here.toInt()
                                                                        : there.toBool() == (key == QLatin1String("window/appClipboardWrite"));
        out.differences.append({key, here, there, isProtection(key) && (foreign || lowers), {}});
    }
    dropTakenKeys(&out, rules.keys);
    return out;
}

}  // namespace qtmux::savedview
