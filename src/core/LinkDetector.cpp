#include "LinkDetector.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>

#include <algorithm>

namespace LinkDetector {

bool isAllowedScheme(const QString &scheme) {
    // Eng gehalten: genau die Schemata, deren OS-Handler harmlos-erwartbar sind. Alles
    // andere (javascript:, data:, vscode:, …) bleibt draußen — ein Agent soll über einen
    // Klick keinen beliebigen Protokoll-Handler auslösen können.
    static const QStringList allowed{
        QStringLiteral("http"), QStringLiteral("https"),
        QStringLiteral("ftp"),  QStringLiteral("mailto"),
        QStringLiteral("file"),
    };
    return allowed.contains(scheme.toLower());
}

namespace {

// Am Ende eines Treffers stehen oft Satzzeichen, die nicht mehr zum Ziel gehören
// („(siehe http://x)", „Pfad: /a/b."). Die schneiden wir ab — schließende Klammern
// aber nur, wenn im Treffer keine passende öffnende steht (Wikipedia-URLs …).
QString trimTrailing(const QString &s) {
    QString r = s;
    static const QString punct = QStringLiteral(".,;:!?'\"");
    auto unbalanced = [&r](QChar open, QChar close) {
        return r.count(close) > r.count(open);   // mehr schließende als öffnende
    };
    while (!r.isEmpty()) {
        const QChar c = r.back();
        if (punct.contains(c)) { r.chop(1); continue; }
        // Schließende Klammern nur so weit abschneiden, bis sie ausgeglichen sind —
        // "C_(Sprache)" behält seine Klammer, die umschließende "(…)" fällt weg.
        if (c == ')' && unbalanced('(', ')')) { r.chop(1); continue; }
        if (c == ']' && unbalanced('[', ']')) { r.chop(1); continue; }
        if (c == '}' && unbalanced('{', '}')) { r.chop(1); continue; }
        break;
    }
    return r;
}

// Kandidat wie ein Dateipfad? (enthält Trenner oder Home-Tilde — ein nacktes Wort ohne
// Trenner lassen wir bewusst durch die Existenzprüfung später fallen, wenn es doch eine
// Datei im cwd ist.) Diese Vorprüfung spart nur die QFileInfo-Syscalls für Nicht-Pfade.
bool looksPathish(const QString &tok) {
    return tok.contains('/') || tok.contains('\\')
        || tok.startsWith(QLatin1Char('~'));
}

} // namespace

bool isRemoteFileUrl(const QUrl &url) {
    // Geprüft wird, was beim Öffnen ankommt: `toLocalFile` ist dekodiert und macht aus jedem Host
    // `//host/…`, auch aus `localhost`. Ungültige URLs zählen mit: Bei ihnen verliert `toLocalFile` den
    // Host und nennt einen lokalen Pfad, den niemand gemeint hat (`file://a%2Fb/x` → `/x`).
    return !url.isValid() || isNetworkPath(url.toLocalFile());
}

bool hasHiddenCharacter(const QString &uri) {
    // Leerraum, Steuer- und Formatzeichen gehören in kein Ziel. Sie kämen beim Öffnen als etwas
    // anderes an als das, was die Pille zeigt: Eine Richtungsumkehr (U+202E) dreht die Anzeige,
    // ein Zeichen ohne Breite versteckt sich in ihr. Geprüft wird je Codepunkt, nicht je
    // UTF-16-Einheit, sonst entgingen die Formatzeichen jenseits von U+FFFF (Tag-Zeichen), und
    // eine halbe Ersatzzeichen-Folge ist ohnehin kein Zeichen.
    for (qsizetype i = 0; i < uri.size(); ++i) {
        char32_t cp = uri.at(i).unicode();
        if (uri.at(i).isHighSurrogate() && i + 1 < uri.size() && uri.at(i + 1).isLowSurrogate()) {
            cp = QChar::surrogateToUcs4(uri.at(i), uri.at(i + 1));
            ++i;
        }
        if (QChar::isSpace(cp)) return true;
        switch (QChar::category(cp)) {
        case QChar::Other_Control:      // U+0000–001F, U+007F–009F
        case QChar::Other_Format:       // U+00AD, U+200B–200F, U+202A–202E, U+2066–2069, U+FEFF, …
        case QChar::Other_Surrogate:    // einzelne Hälfte, kein gültiges Zeichen
            return true;
        default:
            break;
        }
    }
    return false;
}

bool isPathChar(QChar c) {
    static const QString stops = QStringLiteral("\"'<>`|");
    return !c.isSpace() && !stops.contains(c) && !(c.unicode() >= 0x2500 && c.unicode() <= 0x257F);
}

QString withoutTrailingPunctuation(const QString &word) { return trimTrailing(word); }

namespace {

bool isSeparator(QChar c) { return c == QLatin1Char('/') || c == QLatin1Char('\\'); }

// `C:\` oder `C:/`: Nur so hängt ein Windows-Pfad an nichts als sich selbst.
bool startsWithDriveRoot(const QString &path) {
    if (path.size() < 3 || path.at(1) != QLatin1Char(':') || !isSeparator(path.at(2))) return false;
    const char16_t c = path.at(0).unicode();
    return (c >= u'A' && c <= u'Z') || (c >= u'a' && c <= u'z');
}

} // namespace

bool isAbsolutePath(const QString &path, FileManagerReveal::Platform platform) {
    if (platform == FileManagerReveal::Platform::Windows) return startsWithDriveRoot(path);
    // Ein führender Doppelpunkt ist für Qt überall eine eingebaute Ressource, also absolut.
    return path.startsWith(QLatin1Char('/')) || path.startsWith(QLatin1Char(':'));
}

QString localPathOfUrl(const QUrl &url, FileManagerReveal::Platform platform) {
    if (!url.isValid() || !url.isLocalFile()) return {};   // ungültig: siehe isRemoteFileUrl
    QString path = url.toLocalFile();
    // `/C:/x` → `C:/x`: Das macht Qt nur AUF Windows; die Regel gilt überall gleich.
    if (platform == FileManagerReveal::Platform::Windows && path.size() > 2
        && path.at(0) == QLatin1Char('/') && path.at(2) == QLatin1Char(':'))
        path.remove(0, 1);
    return isAbsolutePath(path, platform) && !isNetworkPath(path) ? path : QString();
}

QUrl urlToOpen(const QString &target, Span::Kind kind, FileManagerReveal::Platform platform) {
    // Wörtlich gelesen, nicht mit `fromUserInput`: Das rät, und aus `mailto:80` oder einer ungültigen
    // `https:`-Adresse wird dann `http://mailto:80` bzw. `http://https//…`, also ein anderer Rechner, als
    // der Hinweis nennt.
    if (kind == Span::Session) return {};
    const QUrl url = kind == Span::FilePath ? QUrl::fromLocalFile(target) : QUrl(target);
    if (!url.isValid() || url.scheme().isEmpty() || !isAllowedScheme(url.scheme())) return {};
    if (!url.isLocalFile()) return url;
    // Geöffnet wird der lokale Pfad, nie der fremde URL-Text samt Anfrage und Fragment: Den reichte
    // Qt unter Windows als Text an die Shell weiter, und deren URL-Normalisierung macht aus
    // `file:///x/..//server/y` einen Netzpfad, den die Prüfung am lokalen Pfad nicht sieht.
    const QString path = localPathOfUrl(url, platform);
    return path.isEmpty() ? QUrl() : QUrl::fromLocalFile(path);
}

QString candidatePath(const QString &word, const QString &cwd, bool *network,
                      FileManagerReveal::Platform platform) {
    if (network) *network = false;
    if (!looksPathish(word)) return {};
    QString p = word;
    if (p.startsWith(QLatin1String("~/")) || p == QLatin1String("~"))
        p = QDir::homePath() + p.mid(1);
    const bool windows = platform == FileManagerReveal::Platform::Windows;
    const bool absolute = isAbsolutePath(p, platform);
    // VOR jedem Dateizugriff. Auch das Arbeitsverzeichnis kann ein Netzpfad sein: Der gepollte Wert
    // folgt der Shell, eine OSC-7-Meldung mit Netzpfad verwirft VtScreen dagegen schon vorher. Es steht
    // eigens in der Prüfung: Vor `/ordner` lässt QDir::filePath es weg, und der Kandidat verriete es nicht.
    const QString candidate = absolute || cwd.isEmpty() ? p : QDir(cwd).filePath(p);
    if (isNetworkPath(p) || isNetworkPath(candidate) || (!absolute && isNetworkPath(cwd))) {
        if (network) *network = true;
        return {};
    }
    if (windows && !absolute) {
        // `C:ordner`, dazu alles andere mit Doppelpunkt an dieser Stelle: Qt gäbe es ungeprüft an
        // Windows weiter, und dort gilt das Verzeichnis des Prozesses.
        if (p.startsWith(QLatin1Char(':')) || (p.size() > 1 && p.at(1) == QLatin1Char(':'))) return {};
        // Das Arbeitsverzeichnis selbst kann aus einer Meldung ohne Laufwerk stammen (OSC 7).
        if (!isAbsolutePath(cwd, platform)) return {};
        if (isSeparator(p.at(0))) return cwd.left(2) + p;
    }
    // Ohne bekanntes Arbeitsverzeichnis zählen nur absolute Pfade. Ein relativer hinge sonst
    // am Arbeitsverzeichnis von QTmux selbst und träfe eine fremde Datei.
    return absolute || !cwd.isEmpty() ? candidate : QString();
}

QString existingPath(const QString &candidate) {
    const QFileInfo fi(candidate);
    return !candidate.isEmpty() && fi.exists() ? fi.absoluteFilePath() : QString();
}

QString declaredTarget(const QString &uri) {
    if (hasHiddenCharacter(uri)) return {};
    // Nie eine Datei: Dafür zählt auch der sichtbare Text (declaredFilePath, textNamesFile).
    if (isDeclaredFileTarget(uri)) return {};
    const QUrl url(uri);
    if (!url.isValid() || url.scheme().isEmpty() || !isAllowedScheme(url.scheme())) return {};
    return uri;
}

bool isDeclaredFileTarget(const QString &uri) {
    // Am Anfang der Zeichenkette gelesen, nicht über QUrl: Auch eine ungültige `file:`-Angabe
    // ist eine, und die Schreibweise des Schemas ist beliebig.
    return uri.startsWith(QLatin1String("file:"), Qt::CaseInsensitive);
}

namespace {

// Aufgeräumt, auf jedem Host gleich: QDir kennt `\\` nur unter Windows als Trenner.
QString tidyPath(QString path, FileManagerReveal::Platform platform) {
    if (platform == FileManagerReveal::Platform::Windows) path.replace(QLatin1Char('\\'), QLatin1Char('/'));
    return QDir::cleanPath(path);
}

// Wie hasHiddenCharacter, aber einfache Leerzeichen im Inneren sind erlaubt: Sie stehen in Dateinamen,
// und die Pille zeigt sie. Am Rand wären sie unsichtbar.
bool hidesSomethingInPath(const QString &path) {
    if (path.startsWith(QLatin1Char(' ')) || path.endsWith(QLatin1Char(' '))) return true;
    QString rest = path;
    rest.remove(QLatin1Char(' '));
    // U+FFFD: Die Adresse war kein gültiges UTF-8, der Name ist also nicht der gemeinte.
    return hasHiddenCharacter(rest) || rest.contains(QChar(QChar::ReplacementCharacter));
}

} // namespace

QString declaredFilePath(const QString &uri, FileManagerReveal::Platform platform) {
    if (!isDeclaredFileTarget(uri) || hasHiddenCharacter(uri)) return {};
    const QUrl url(uri);
    // Der Rechner eigens: Er soll auch dann sperren, wenn aus ihm einmal kein Netzpfad würde.
    if (!url.isValid() || !url.host().isEmpty()) return {};
    const QString path = localPathOfUrl(url, platform);
    if (path.isEmpty() || path.startsWith(QLatin1Char(':')) || hidesSomethingInPath(path)) return {};
    const QString tidy = tidyPath(path, platform);
    return isAbsolutePath(tidy, platform) && !isNetworkPath(tidy) ? tidy : QString();
}

bool textNamesFile(const QString &text, const QString &path, const QString &cwd,
                   FileManagerReveal::Platform platform) {
    if (path.isEmpty() || hidesSomethingInPath(text)) return false;
    const auto names = [&](const QString &word) {
        if (isDeclaredFileTarget(word)) return declaredFilePath(word, platform) == path;
        if (word.isEmpty() || word == QLatin1String(".") || word == QLatin1String("..")) return false;
        // Ein Name ohne Trenner ist im Text kein Pfad. Hier nennt das Programm das Ziel, und `./` davor
        // ändert nichts an dem, was er meint.
        // `~` allein meint auch hier das Home-Verzeichnis.
        const bool bare = word != QLatin1String("~") && std::none_of(word.cbegin(), word.cend(), isSeparator);
        // Windows: `C:name` ist laufwerk-relativ, `name:strom` ein Datenstrom. Beides ist kein bloßer Name.
        if (bare && platform == FileManagerReveal::Platform::Windows && word.contains(QLatin1Char(':')))
            return false;
        const QString candidate =
            candidatePath(bare ? QStringLiteral("./") + word : word, cwd, nullptr, platform);
        return !candidate.isEmpty() && tidyPath(candidate, platform) == path;
    };
    return names(text) || names(withoutTrailingPunctuation(text));
}

bool isNetworkPath(const QString &path) {
    if (path.isEmpty() || !isSeparator(path.at(0))) return false;
    // Von der Wurzel aus laufen und Punkt-Segmente auflösen: `QDir::cleanPath` macht aus `/.//server`
    // und `/x/..//server` ein `//server`. Maßgeblich ist also, was an der Wurzel ankommt: ein weiterer
    // Trenner, oder das NT-Präfix `\??\` (führt unter Windows ebenfalls zu einem anderen Rechner).
    int depth = 0;
    const QStringView view(path);
    for (qsizetype i = 1; i < view.size();) {
        qsizetype end = i;
        while (end < view.size() && !isSeparator(view.at(end))) ++end;
        const QStringView segment = view.sliced(i, end - i);
        if (depth == 0 && end < view.size() && (segment.isEmpty() || segment == u"??")) return true;
        if (segment == u"..") {
            if (depth > 0) --depth;
        } else if (!segment.isEmpty() && segment != u".") {
            ++depth;
        }
        i = end + 1;
    }
    return false;
}

int sessionNumber(const QString &target) {
    // Höchstens fünf Ziffern ohne führende Null: Sechs und acht sind Farbwerte, mehr Sitzungen hat kein Lauf.
    if (target.size() < 2 || target.size() > 6 || target.at(0) != QLatin1Char('#') || target.at(1) == QLatin1Char('0')) return 0;
    int n = 0;
    for (qsizetype i = 1; i < target.size(); ++i) {
        const char16_t c = target.at(i).unicode();
        if (c < u'0' || c > u'9') return 0;
        n = n * 10 + (c - u'0');
    }
    return n;
}

bool claimsNumber(const QString &textBefore) {
    static const QSet<QString> words = [] {
        const char *const all =
            "pr prs mr mrs pull merge request requests issue issues ticket tickets bug bugs gh fix fixes fixed close closes closed "
            "resolve resolves resolved commit commits build builds run runs lauf job jobs task tasks aufgabe aufgaben auftrag "
            "auftr\xC3\xA4ge vorgang vorg\xC3\xA4nge punkt punkte frage fragen question questions fehler error problem version "
            "nr no zeile zeilen line lines seite seiten page pages schritt schritte step steps kapitel chapter beispiel example "
            "test tests regel rule option port kommentar comment discussion diskussion milestone meilenstein versuch attempt "
            "fall case abbildung abb figure fig tabelle table folie slide item todo anfrage anfragen bestellung order platz rank "
            "top farbe color colour";
        QSet<QString> out;
        for (const QString &w : QString::fromUtf8(all).split(QLatin1Char(' '))) out.insert(w);
        return out;
    }();
    // Von hinten gelesen, von Hand: Der Text ist fremd und kann dafür gemacht sein, einen regulären Ausdruck mit
    // verschachtelten Wiederholungen festzufahren. Hier rückt jeder Schritt vor, und nur das Ende zählt.
    const QStringView t = QStringView(textBefore).last(std::min<qsizetype>(textBefore.size(), 200));
    const auto at = [&](qsizetype i) { return i > 0 ? t.at(i - 1) : QChar(); };      // Zeichen vor `i`
    const auto digit = [](QChar c) { return c >= QLatin1Char('0') && c <= QLatin1Char('9'); };
    const auto wordStart = [&](qsizetype end) {
        while (end > 0 && at(end).isLetter()) --end;
        return end;
    };
    // Auszeichnung und Klammern um eine Nummer: PR `#12`, PR „#12“, **PR** #12.
    static const QString marks = QStringLiteral("*`\"'()[]\u201E\u201C\u201D\u201A\u2018\u2019\u00AB\u00BB\u2039\u203A");
    static const QString joints = QStringLiteral(",;/&+-\u2013") + marks;
    static const QSet<QString> joiners{QStringLiteral("und"), QStringLiteral("and"), QStringLiteral("oder"),
                                       QStringLiteral("or"), QStringLiteral("bis"), QStringLiteral("to")};
    // Zwischen dem Wort und der Nummer dürfen weitere Nummern einer Aufzählung stehen.
    qsizetype pos = t.size();
    for (;;) {
        qsizetype p = pos;
        while (p > 0) {
            if (at(p).isSpace() || joints.contains(at(p))) { --p; continue; }
            const qsizetype w = wordStart(p);
            if (w == p || p - w > 4 || !joiners.contains(t.sliced(w, p - w).toString().toLower())) break;
            p = w;
        }
        const qsizetype end = p;
        while (digit(at(p))) --p;
        if (p == end || at(p) != QLatin1Char('#')) break;
        pos = p - 1;
    }
    bool dot = false;
    for (; pos > 0; --pos) {
        const QChar c = at(pos);
        if (c == QLatin1Char('.')) dot = true;
        else if (c != QLatin1Char(':') && !c.isSpace() && !marks.contains(c)) break;
    }
    const qsizetype w = wordStart(pos);
    if (w == pos) return false;
    const QString word = t.sliced(w, pos - w).toString().toLower();
    // Ein Punkt beendet den Satz, außer nach einer Abkürzung: „Nr. #12“, aber „Kein Fehler. #19 prüft weiter“.
    static const QSet<QString> shortened{QStringLiteral("nr"), QStringLiteral("no"), QStringLiteral("abb"), QStringLiteral("fig")};
    return dot ? shortened.contains(word) : words.contains(word);
}

QList<Span> sessionRefs(const QString &line, qsizetype at) {
    QList<Span> out;
    // Was vor und hinter dem Verweis stehen darf. Im Zweifel keiner: Ein Zeichen, das hier fehlt, kostet einen Link,
    // eines zu viel führt zur falschen Sitzung.
    const auto before = [&](qsizetype i) {
        if (i == 0) return true;
        const QChar c = line.at(i - 1);
        if (c.isSpace()) return true;
        if (c.isLowSurrogate()) {       // Emoji ja, Schriftzeichen jenseits von U+FFFF nein
            return i > 1 && line.at(i - 2).isHighSurrogate()
                && !QChar::isLetterOrNumber(QChar::surrogateToUcs4(line.at(i - 2), c));
        }
        if (c == QLatin1Char('(')) return i < 2 || line.at(i - 2) != QLatin1Char(']');      // `[Text](#12)`: Sprungziel
        static const QString plain = QStringLiteral("[{<\"'`*,;|!?\u00B7\u2022\u2026\u2013\u2014\u2190\u2192");
        return plain.contains(c) || c.category() == QChar::Punctuation_InitialQuote || c.category() == QChar::Punctuation_FinalQuote
            || c.category() == QChar::Punctuation_Open || c.category() == QChar::Symbol_Other;
    };
    const auto after = [&](qsizetype i) {
        if (i >= line.size()) return true;
        const QChar c = line.at(i);
        static const QString never = QStringLiteral("_#%=/\\@&+~$");
        if (c.isLetterOrNumber() || never.contains(c)) return false;
        if (c.isHighSurrogate())
            return i + 1 < line.size() && !QChar::isLetterOrNumber(QChar::surrogateToUcs4(c, line.at(i + 1)));
        // „#19.“ und „#19-“ am Satzende ja, „#19.5“ und „#19-fix“ nein.
        static const QString joins = QStringLiteral(".-:,'\u2019");
        return !joins.contains(c) || i + 1 >= line.size() || !line.at(i + 1).isLetterOrNumber();
    };
    for (qsizetype i = line.indexOf(QLatin1Char('#')); i >= 0; i = line.indexOf(QLatin1Char('#'), i + 1)) {
        qsizetype end = i + 1;
        while (end < line.size() && line.at(end) >= QLatin1Char('0') && line.at(end) <= QLatin1Char('9')) ++end;
        const QString target = line.mid(i, std::min<qsizetype>(end - i, 8));
        if (at >= 0 && (at < i || at >= end)) continue;
        if (sessionNumber(target) == 0 || !before(i) || !after(end)) continue;
        qsizetype from = i, to = end;
        while (from > 0 && !line.at(from - 1).isSpace()) --from;
        while (to < line.size() && !line.at(to).isSpace()) ++to;
        if (QStringView(line).sliced(from, to - from).contains(QLatin1String("://"))) continue;
        if (claimsNumber(line.left(i))) continue;
        out.append({static_cast<int>(i), static_cast<int>(end - i), target, Span::Session});
    }
    return out;
}

QList<Span> detect(const QString &line, const QString &cwd) {
    QList<Span> spans;

    // 1) URLs mit Schema. Nur freigegebene Schemata; der Rest wird ignoriert. Rahmenzeichen
    //    (U+2500–257F) beenden einen Treffer: Agenten-Oberflächen zeichnen Kästen, und ein
    //    `https://x│` gehört nicht zum Ziel.
    static const QRegularExpression urlRe(
        QStringLiteral(R"((\w[\w+.-]*)://[^\s"'<>`\x{2500}-\x{257F}]+|mailto:[^\s"'<>`\x{2500}-\x{257F}]+)"));
    QList<QPair<int,int>> taken;  // belegte Bereiche, um Pfad-Doppel zu vermeiden
    auto it = urlRe.globalMatch(line);
    while (it.hasNext()) {
        const auto m = it.next();
        QString hit = trimTrailing(m.captured(0));
        if (hit.isEmpty()) continue;
        const QString scheme = hit.startsWith(QLatin1String("mailto:"))
            ? QStringLiteral("mailto")
            : hit.left(hit.indexOf(QLatin1String("://")));
        if (!isAllowedScheme(scheme)) continue;
        if (scheme.compare(QLatin1String("file"), Qt::CaseInsensitive) == 0
            && isRemoteFileUrl(QUrl(hit)))
            continue;
        const int hs = static_cast<int>(m.capturedStart(0));
        const int hl = static_cast<int>(hit.length());
        spans.append({hs, hl, hit, Span::Url});
        taken.append({hs, hl});
    }

    // 2) Dateipfade: die Zeile in „whitespace-getrennte Token" zerlegen und jedes auf
    //    Existenz prüfen. Die Existenzprüfung ist der Fehlalarm-Filter — nur was wirklich
    //    auf der Platte liegt, wird klickbar.
    static const QRegularExpression tokRe(QStringLiteral(R"([^\s"'<>`|\x{2500}-\x{257F}]+)"));
    auto jt = tokRe.globalMatch(line);
    while (jt.hasNext()) {
        const auto m = jt.next();
        const int start = m.capturedStart(0);
        const int len = m.capturedLength(0);
        bool overlaps = false;
        for (const auto &t : taken)
            if (start < t.first + t.second && start + len > t.first) { overlaps = true; break; }
        if (overlaps) continue;

        QString tok = trimTrailing(m.captured(0));
        const QString abs = existingPath(candidatePath(tok, cwd));
        if (abs.isEmpty()) continue;
        spans.append({start, static_cast<int>(tok.length()), abs, Span::FilePath});
    }

    std::sort(spans.begin(), spans.end(),
              [](const Span &a, const Span &b) { return a.start < b.start; });
    return spans;
}

} // namespace LinkDetector
