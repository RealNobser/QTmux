#include "DropText.h"

#include "ShellQuote.h"

#include <QCoreApplication>
#include <QDir>
#include <QRegularExpression>
#include <QStringList>

namespace qtmux::droptext {

namespace {

QString tr(const char *text) { return QCoreApplication::translate("qtmux::droptext", text); }

Result refuse(const QString &why) { return {{}, why}; }

/// Für die Meldung: ohne die Zeichen, derentwegen abgelehnt wird, und kurz.
QString shown(QString n)
{
    QString out;
    for (const char32_t c : n.toUcs4())
        out += shellquote::hasForbidden(QString::fromUcs4(&c, 1)) ? QString(QChar(0xFFFD)) : QString::fromUcs4(&c, 1);
    return out.size() > 60 ? out.left(59) + QChar(0x2026) : out;
}

/// Das Stück des Pfads (Ordner oder Name), das den Ausschlag gab.
QString culprit(const QString &path)
{
    static const QRegularExpression separators(QStringLiteral("[/\\\\]"));
    const QStringList parts = path.split(separators, Qt::SkipEmptyParts);
    for (qsizetype i = 0; i < parts.size(); ++i) {
        const bool drive = i == 0 && parts.at(i).size() == 2 && parts.at(i).endsWith(QLatin1Char(':'));
        if (!drive && !shellquote::quote(QLatin1Char('/') + parts.at(i)).ok()) return shown(parts.at(i));
    }
    return shown(parts.isEmpty() ? path : parts.last());
}

}  // namespace

bool isAbsolute(const QString &path, Os os)
{
    if (os == Os::Unix) return path.startsWith(QLatin1Char('/'));
    const auto letter = [](QChar c) { return (c >= QLatin1Char('a') && c <= QLatin1Char('z')) || (c >= QLatin1Char('A') && c <= QLatin1Char('Z')); };
    const auto separator = [](QChar c) { return c == QLatin1Char('/') || c == QLatin1Char('\\'); };
    if (path.size() >= 3 && letter(path.at(0)) && path.at(1) == QLatin1Char(':') && separator(path.at(2))) return true;
    return path.size() >= 3 && separator(path.at(0)) && separator(path.at(1)) && !separator(path.at(2));
}

bool onlyNames(const QString &text, const QList<QUrl> &urls)
{
    const auto plain = [](const QString &s) { return s.normalized(QString::NormalizationForm_C); };   // macOS zerlegt „ä“
    QStringList names;
    const QString home = QDir::homePath();
    for (const QUrl &u : urls) {
        const QString path = u.toLocalFile();
        QUrl local = u;
        local.setHost(QStringLiteral("localhost"));
        names << path << QString(path).replace(QLatin1Char('/'), QLatin1Char('\\')) << u.fileName();
        if (path.startsWith(home + QLatin1Char('/'))) names << QLatin1Char('~') + path.mid(home.size());
        for (const QUrl &a : {u, local}) names << a.toString() << a.toString(QUrl::FullyEncoded);
    }
    for (QString &n : names) n = plain(n);
    static const QRegularExpression ends(QStringLiteral("[\\r\\n]+"));   // der Finder trennt mit Wagenrücklauf
    bool any = false;
    for (const QString &part : text.split(ends, Qt::SkipEmptyParts)) {
        QString line = plain(part.trimmed());
        if (line.size() >= 2 && line.front() == line.back() && (line.front() == QLatin1Char('"') || line.front() == QLatin1Char('\''))) line = line.sliced(1, line.size() - 2);
        if (line.isEmpty()) continue;
        if (!names.contains(line)) return false;
        any = true;
    }
    return any;
}

Result fromUrls(const QList<QUrl> &urls, const pathreader::Target &target)
{
    QStringList paths;
    for (const QUrl &u : urls) {
        if (!u.isValid() || u.scheme().compare(QLatin1String("file"), Qt::CaseInsensitive) != 0)
            return refuse(tr("Hier lassen sich nur Dateien und Ordner ablegen."));
        // `file:///a#b` meint nicht die Datei „a#b“; `toLocalFile` ließe das Stück still weg.
        if (u.hasFragment() || u.hasQuery()) return refuse(tr("Diese Adresse nennt keine einzelne Datei und wird nicht eingefügt."));
        QUrl local = u;
        if (local.host().compare(QLatin1String("localhost"), Qt::CaseInsensitive) == 0) local.setHost(QString());
        if (hostOs() == Os::Unix && !local.host().isEmpty())
            return refuse(tr("Die Datei liegt auf einem anderen Rechner („%1“); dafür gibt es hier keinen Pfad.").arg(shown(local.host())));
        paths << QDir::toNativeSeparators(local.toLocalFile());
    }
    return fromPaths(paths, target, hostOs());
}

Result fromPaths(const QStringList &paths, const pathreader::Target &target, Os os)
{
    using pathreader::Why;
    switch (target.accepts ? Why::Accepted : target.why) {
    case Why::Accepted:
        break;
    case Why::NoShellMarks:
        return refuse(tr("Diese Shell meldet nicht, dass sie auf Eingabe wartet. Dafür braucht QTmux die Shell-Integration."));
    case Why::NotAsked:
        return refuse(tr("Hier wartet ein Programm, das keine Einfügung erwartet; es wurde nichts eingefügt."));
    case Why::InputHidden:
        return refuse(tr("Hier wird gerade verdeckt etwas abgefragt, etwa ein Passwort; es wurde nichts eingefügt."));
    case Why::ReaderHidden:
        return refuse(tr("QTmux sieht hier nicht, wer liest. Es geht nur, wenn das Programm Einfügungen anfordert oder die Shell-Integration läuft."));
    }
    if (paths.isEmpty()) return refuse(tr("Hier lassen sich nur Dateien und Ordner ablegen."));
    if (paths.size() > kMaxFiles)
        return refuse(tr("Zu viele Dateien auf einmal: %1, höchstens %2.").arg(paths.size()).arg(kMaxFiles));
    QStringList words;
    for (const QString &path : paths) {
        if (!isAbsolute(path, os)) return refuse(tr("Diese Adresse nennt keine einzelne Datei und wird nicht eingefügt."));
        QString written = path;
        if (os == Os::Windows) written.replace(QLatin1Char('\\'), QLatin1Char('/'));
        const shellquote::Result q = shellquote::quote(written);
        const QString rename = QLatin1Char(' ') + tr("Bitte umbenennen oder den Pfad selbst tippen.");
        switch (q.refusal) {
        case shellquote::Refusal::None:
            break;
        case shellquote::Refusal::Empty:
            return refuse(tr("Hier lassen sich nur Dateien und Ordner ablegen."));
        case shellquote::Refusal::ControlCharacter:
            return refuse(tr("„%1“ enthält einen Zeilenumbruch oder ein unsichtbares oder unlesbares Zeichen und wird nicht eingefügt.").arg(culprit(written)));
        case shellquote::Refusal::NotPlainPath:
            return refuse(tr("Dieser Pfad führt über „.“ oder „..“ und wird nicht eingefügt."));
        case shellquote::Refusal::Character:
            return refuse(tr("„%1“ enthält das Zeichen %2 und lässt sich darum nicht sicher einfügen.").arg(culprit(written), q.what) + rename);
        case shellquote::Refusal::Spacing:
            return refuse(tr("In „%1“ steht ein Leerzeichen am Ende oder vor einem Strich oder Punkt; das lässt sich nicht sicher einfügen.").arg(culprit(written)) + rename);
        }
        words << q.text;
    }
    const QString text = words.join(QLatin1Char(' ')) + QLatin1Char(' ');
    const qsizetype bytes = text.toUtf8().size();
    if (bytes > kMaxTextBytes || (target.maxBytes != 0 && bytes > target.maxBytes))
        return refuse(tr("Die Pfade sind zusammen zu lang für eine Eingabezeile."));
    return {text, {}};
}

}  // namespace qtmux::droptext
