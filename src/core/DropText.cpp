#include "DropText.h"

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
QString culprit(const QString &path, bool (*bad)(const QString &))
{
    static const QRegularExpression separators(QStringLiteral("[/\\\\]"));
    const QStringList parts = path.split(separators, Qt::SkipEmptyParts);
    for (const QString &p : parts)
        if (bad(p)) return shown(p);
    return shown(parts.isEmpty() ? path : parts.last());
}

/// Wie es geht. `named` = es ging um einen Namen, der eine Maskierung bräuchte; sonst wird hier gar nichts
/// angenommen. Nur Wege, die wirklich zum Ziel führen.
QString howTo(const pathreader::Target &target, bool named)
{
    using pathreader::Why;
    switch (target.why) {
    case Why::LineNotEmpty:
        return target.lineEditor
                   ? tr("Bitte die Zeile mit Strg+C leeren, die Datei auf die leere Zeile ziehen und den Befehl danach davor tippen.")
                   : tr("Es geht nur auf einer leeren Zeile (Strg+C leert sie); hinter einem Befehl bitte den Pfad selbst tippen.");
    case Why::NoShellMarks:
        return tr("Dafür braucht QTmux die Shell-Integration.");
    case Why::ReaderHidden:
        return named ? tr("QTmux sieht hier nicht, wer liest, und fügt nur Namen aus Buchstaben, Ziffern und . _ - ein. Bitte die Datei umbenennen oder den Pfad selbst tippen.")
                     : tr("QTmux sieht hier nicht, wer liest. Es geht nur, wenn das Programm am anderen Ende Einfügungen anfordert, und das tut es gerade nicht.");
    case Why::OtherProgram:
        return tr("Bitte die Datei umbenennen oder den Pfad selbst tippen.");
    case Why::ShellUnknown:
        return tr("Die Schreibweise dieser Shell kennt QTmux nicht. Bitte die Datei umbenennen oder den Pfad selbst tippen.");
    case Why::Free:
        break;
    }
    return {};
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
    if (!target.accepts)
        return refuse(target.why == pathreader::Why::OtherProgram
                          ? tr("Hier wartet ein Programm, das keine Einfügung erwartet; es wurde nichts eingefügt.")
                          : tr("Hier lassen sich gerade keine Dateien einfügen.") + QLatin1Char(' ') + howTo(target, false));
    if (paths.isEmpty()) return refuse(tr("Hier lassen sich nur Dateien und Ordner ablegen."));
    if (paths.size() > kMaxFiles)
        return refuse(tr("Zu viele Dateien auf einmal: %1, höchstens %2.").arg(paths.size()).arg(kMaxFiles));
    QStringList words;
    for (const QString &path : paths) {
        if (!isAbsolute(path, os)) return refuse(tr("Diese Adresse nennt keine einzelne Datei und wird nicht eingefügt."));
        const bool strict = target.style == shellquote::Style::Strict;
        QString written = path;
        if (strict && os == Os::Windows) written.replace(QLatin1Char('\\'), QLatin1Char('/'));
        const shellquote::Result q = shellquote::quote(written, target.style);
        switch (q.refusal) {
        case shellquote::Refusal::None:
            break;
        case shellquote::Refusal::Empty:
            return refuse(tr("Hier lassen sich nur Dateien und Ordner ablegen."));
        case shellquote::Refusal::ControlCharacter:
            return refuse(tr("„%1“ enthält einen Zeilenumbruch oder ein unsichtbares oder unlesbares Zeichen und wird nicht eingefügt.")
                              .arg(culprit(path, [](const QString &p) { return shellquote::hasForbidden(p); })));
        case shellquote::Refusal::NeedsQuoting:
            return refuse(tr("„%1“ enthält Zeichen, die hier nicht sicher einzufügen sind.")
                              .arg(culprit(path, [](const QString &p) {
                                  return !shellquote::quote(QLatin1Char('/') + p, shellquote::Style::Strict).ok();
                              }))
                          + QLatin1Char(' ') + howTo(target, true));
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
