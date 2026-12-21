// QTMUX-168: Rollenfarben als Theme-Rollen (Entwurf „Rollen-Hierarchie“, Entscheid 21).
//
// Teil 1 (existingValuesUnchanged): Die neuen Rollen ändern KEINE vorhandene Farbe. Alle
// QColor-Eigenschaften von `Theme` außer den Rollenfarben werden je mitgeliefertem Farbschema
// gegen eine Liste verglichen, die VOR der Einführung der Rollenfarben aus dem damaligen Stand
// geschrieben wurde (`tests/data/theme-values.txt`). `menuIcon` folgt dem Betriebssystem und
// ist ausgenommen. Neu schreiben: QTMUX_WRITE_THEME_VALUES=<pfad> setzen und den Test laufen
// lassen (dann misst er nichts, sondern schreibt).
// Weitere Teile (Kontrast, Abstand zu den Zustandsfarben) folgen mit den Rollenfarben.

#include <QtTest>
#include <QColor>
#include <QFile>
#include <QMetaProperty>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>

#include "ColorScheme.h"
#include "Theme.h"

using qtmux::ColorSchemeRegistry;
using qtmux::Theme;

namespace {

// Wählt das Schema als aktives (für dunkle Schemata als Dunkel-, sonst als Hell-Auswahl).
void activate(Theme &t, const QString &name)
{
    ColorSchemeRegistry *reg = ColorSchemeRegistry::instance();
    const bool dark = reg->scheme(name).dark;
    if (dark) reg->setDarkScheme(name);
    else reg->setLightScheme(name);
    t.setMode(dark ? Theme::Dark : Theme::Light);
}

QStringList builtinSchemes()
{
    QStringList out;
    for (const QString &n : ColorSchemeRegistry::instance()->names())
        if (ColorSchemeRegistry::instance()->scheme(n).builtin) out << n;
    return out;
}

// Alle QColor-Eigenschaften außer Rollenfarben und menuIcon, je Schema eine Zeile je Wert.
QStringList dumpExisting(Theme &t)
{
    QStringList lines;
    const QMetaObject *mo = t.metaObject();
    for (const QString &scheme : builtinSchemes()) {
        activate(t, scheme);
        for (int i = mo->propertyOffset(); i < mo->propertyCount(); ++i) {
            const QMetaProperty p = mo->property(i);
            const QString name = QString::fromLatin1(p.name());
            if (p.metaType().id() != QMetaType::QColor) continue;
            if (name.startsWith(QLatin1String("role")) || name == QLatin1String("menuIcon")) continue;
            lines << QStringLiteral("%1\t%2\t%3")
                         .arg(scheme, name, p.read(&t).value<QColor>().name(QColor::HexArgb));
        }
    }
    return lines;
}

} // namespace

class tst_themeroles : public QObject {
    Q_OBJECT
private slots:
    void initTestCase();
    void existingValuesUnchanged();

private:
    QTemporaryDir m_dir;
};

void tst_themeroles::initTestCase()
{
    QVERIFY(m_dir.isValid());
    QStandardPaths::setTestModeEnabled(true);
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_dir.path());
    QCoreApplication::setOrganizationName(QStringLiteral("QTmuxTest"));
    QCoreApplication::setApplicationName(QStringLiteral("tst_themeroles"));
    // Positivkontrolle: Es gibt die eingebauten Schemata wirklich (sonst prüfte alles ins Leere).
    QVERIFY2(builtinSchemes().size() >= 8, qPrintable(builtinSchemes().join(", ")));
    QVERIFY(builtinSchemes().contains(QStringLiteral("QTmux Hell")));
    QVERIFY(builtinSchemes().contains(QStringLiteral("Nord")));
}

void tst_themeroles::existingValuesUnchanged()
{
    Theme t;
    const QStringList now = dumpExisting(t);
    const QByteArray out = qgetenv("QTMUX_WRITE_THEME_VALUES");
    if (!out.isEmpty()) {
        QFile f(QString::fromLocal8Bit(out));
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write((now.join(QLatin1Char('\n')) + QLatin1Char('\n')).toUtf8());
        QSKIP("Werte geschrieben, nicht verglichen");
    }
    QFile f(QStringLiteral(QTMUX_SOURCE_DIR "/tests/data/theme-values.txt"));
    QVERIFY2(f.open(QIODevice::ReadOnly), qPrintable(f.fileName()));
    const QStringList before = QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    // Positivkontrolle: Die Liste trägt alle Schemata und mindestens die Statusrollen.
    QVERIFY2(before.size() >= 8 * 17, qPrintable(QString::number(before.size())));
    QVERIFY(before.contains(QStringLiteral("QTmux Hell\twarn\t#ff765b0d")));
    QStringList diff;
    for (const QString &l : before)
        if (!now.contains(l)) diff << QStringLiteral("fehlt/anders: ") + l;
    for (const QString &l : now)
        if (!before.contains(l)) diff << QStringLiteral("neu: ") + l;
    if (!diff.isEmpty()) QFAIL(qPrintable(diff.join(QLatin1Char('\n'))));
}

QTEST_MAIN(tst_themeroles)
#include "tst_themeroles.moc"
