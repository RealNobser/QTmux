#include "DropText.h"

#include <QCoreApplication>
#include <QDir>
#include <QStringList>

namespace qtmux::droptext {

namespace {

QString tr(const char *text) { return QCoreApplication::translate("qtmux::droptext", text); }

Result refuse(const QString &why) { return {{}, why}; }

/// Name für die Meldung: ohne die Zeichen, derentwegen abgelehnt wird, und kurz.
QString shown(const QString &path)
{
    QString n = path.mid(path.lastIndexOf(QLatin1Char('/')) + 1);
    for (QChar &c : n) {
        const char16_t u = c.unicode();
        if (!c.isPrint() || (u >= 0x202A && u <= 0x202E) || (u >= 0x2066 && u <= 0x2069)) c = QChar(0xFFFD);
    }
    return n.size() > 60 ? n.left(59) + QChar(0x2026) : n;
}

}  // namespace

Result fromUrls(const QList<QUrl> &urls, shellquote::Style style)
{
    if (urls.isEmpty()) return refuse(tr("Hier lassen sich nur Dateien und Ordner ablegen."));
    if (urls.size() > kMaxFiles)
        return refuse(tr("Zu viele Dateien auf einmal: %1, höchstens %2.").arg(urls.size()).arg(kMaxFiles));
    QStringList words;
    qsizetype percent = 0;
    for (const QUrl &u : urls) {
        if (!u.isValid() || u.scheme().compare(QLatin1String("file"), Qt::CaseInsensitive) != 0)
            return refuse(tr("Hier lassen sich nur Dateien und Ordner ablegen."));
        QUrl local = u;
        if (local.host().compare(QLatin1String("localhost"), Qt::CaseInsensitive) == 0) local.setHost(QString());
        // Ein fremder Rechner bleibt als Netzpfad im Text (`//server/…`), ungeprüft.
        const QString path = local.toLocalFile();
        percent += path.count(QLatin1Char('%'));
        const shellquote::Result q = shellquote::quote(QDir::toNativeSeparators(path), style);
        switch (q.refusal) {
        case shellquote::Refusal::None:
            break;
        case shellquote::Refusal::Empty:
            return refuse(tr("Hier lassen sich nur Dateien und Ordner ablegen."));
        case shellquote::Refusal::ControlCharacter:
            return refuse(tr("Der Name „%1“ enthält einen Zeilenumbruch oder ein Steuerzeichen und wird nicht eingefügt.")
                              .arg(shown(path)));
        case shellquote::Refusal::NotInThisShell:
            return refuse(tr("Der Name „%1“ lässt sich in dieser Shell nicht sicher schreiben und wird nicht eingefügt.")
                              .arg(shown(path)));
        }
        words << q.text;
    }
    // Ein `%` je Name ist harmlos, zwei in EINER Zeile kann cmd zu einem Variablennamen verbinden.
    const bool cmd = style == shellquote::Style::Cmd || style == shellquote::Style::WindowsShell;
    if (cmd && percent > 1)
        return refuse(tr("Mehrere Namen mit „%“ lassen sich in dieser Shell nicht zusammen einfügen."));
    const QString text = words.join(QLatin1Char(' ')) + QLatin1Char(' ');
    if (text.toUtf8().size() > kMaxTextBytes || (cmd && text.size() > kMaxTextCmd))
        return refuse(tr("Die Pfade sind zusammen zu lang für eine Eingabezeile."));
    return {text, {}};
}

}  // namespace qtmux::droptext
