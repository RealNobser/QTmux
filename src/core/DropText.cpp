#include "DropText.h"

#include <QCoreApplication>
#include <QDir>
#include <QStringList>

#include <algorithm>

namespace qtmux::droptext {

namespace {

QString tr(const char *text) { return QCoreApplication::translate("qtmux::droptext", text); }

Result refuse(const QString &why) { return {{}, why}; }

/// Name für die Meldung: ohne die Zeichen, derentwegen abgelehnt wird, und kurz.
QString shown(const QString &path)
{
    QString n = path.mid(std::max(path.lastIndexOf(QLatin1Char('/')), path.lastIndexOf(QLatin1Char('\\'))) + 1);
    for (QChar &c : n) {
        if (!c.isSurrogate() && (!c.isPrint() || shellquote::hasForbidden(QString(c)))) c = QChar(0xFFFD);
    }
    return n.size() > 60 ? n.left(59) + QChar(0x2026) : n;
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
        return refuse(tr("Hier wartet ein Programm, das keine Einfügung erwartet; es wurde nichts eingefügt."));
    if (paths.isEmpty()) return refuse(tr("Hier lassen sich nur Dateien und Ordner ablegen."));
    if (paths.size() > kMaxFiles)
        return refuse(tr("Zu viele Dateien auf einmal: %1, höchstens %2.").arg(paths.size()).arg(kMaxFiles));
    QStringList words;
    for (const QString &path : paths) {
        if (!isAbsolute(path, os)) return refuse(tr("Diese Adresse nennt keine einzelne Datei und wird nicht eingefügt."));
        const shellquote::Result q = shellquote::quote(path, target.style, target.lineClean);
        switch (q.refusal) {
        case shellquote::Refusal::None:
            break;
        case shellquote::Refusal::Empty:
            return refuse(tr("Hier lassen sich nur Dateien und Ordner ablegen."));
        case shellquote::Refusal::ControlCharacter:
            return refuse(tr("Der Name „%1“ enthält einen Zeilenumbruch, ein Steuerzeichen oder ein unlesbares Zeichen und wird nicht eingefügt.")
                              .arg(shown(path)));
        case shellquote::Refusal::ReaderUnknown:
            return refuse(tr("Hier ist nicht bekannt, welche Shell liest, und „%1“ enthält Zeichen, die nicht jede gleich liest. Es wurde nichts eingefügt.")
                              .arg(shown(path)));
        case shellquote::Refusal::QuoteMayBeOpen:
            return refuse(tr("In dieser Zeile kann ein Anführungszeichen offen sein. Bitte die Zeile mit Strg+C leeren und „%1“ noch einmal ziehen.")
                              .arg(shown(path)));
        }
        words << q.text;
    }
    const QString text = words.join(QLatin1Char(' ')) + QLatin1Char(' ');
    const qsizetype bytes = text.toUtf8().size();
    if (bytes > kMaxTextBytes || (os == Os::Windows && text.size() > kMaxTextWindows)
        || (target.maxBytes != 0 && bytes > target.maxBytes))
        return refuse(tr("Die Pfade sind zusammen zu lang für eine Eingabezeile."));
    return {text, {}};
}

}  // namespace qtmux::droptext
