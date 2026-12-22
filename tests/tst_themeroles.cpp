// QTMUX-168: Rollenfarben als Theme-Rollen (Entwurf „Rollen-Hierarchie“, Entscheid 21).
//
// Teil 1 (existingValuesUnchanged): Die neuen Rollen ändern KEINE vorhandene Farbe. Alle
// QColor-Eigenschaften von `Theme` außer den Rollenfarben werden je mitgeliefertem Farbschema
// gegen eine Liste verglichen, die VOR der Einführung der Rollenfarben aus dem damaligen Stand
// geschrieben wurde (`tests/data/theme-values.txt`). `menuIcon` folgt dem Betriebssystem und
// ist ausgenommen. Neu schreiben: QTMUX_WRITE_THEME_VALUES=<pfad> setzen und den Test laufen
// lassen (dann misst er nichts, sondern schreibt).
// Teil 2 (contrast): Jede Rollenfarbe hält als Zeichen/Streifen 3:1 gegen die Flächen, auf
// denen sie steht (bgSidebar, bgElevated, sidebarSelected, sidebarHover), und zwar in ALLEN
// mitgelieferten Schemata. Die Grenze wird nicht gesenkt: Wo ein Schema sie mit den Werten des
// Entwurfs verfehlt, steht der Befund mit Zahl in `kKnownShortfalls` (Owner-Frage im Bericht).
// Der Test wird rot bei jeder NEUEN Verletzung und bei jedem Eintrag, der nicht mehr verletzt
// ist (sonst bliebe die Liste stehen, wenn sich die Werte ändern).
// Teil 3 (distinctFromStatus): Rollenfarben sind nicht mit Zustandsfarben (ok, warn, danger,
// muted) und nicht untereinander verwechselbar: CIEDE2000 >= 15 in beiden Paaren.
// Teil 4 (roleColorByKey): Die Abfrage über den Schlüssel der Ablage liefert dieselbe Farbe
// wie die Eigenschaft; „none“ und Unbekanntes liefern „transparent“.

#include <QtTest>
#include "TestSpeaks.h"
#include <QColor>
#include <QFile>
#include <QMetaProperty>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <algorithm>
#include <cmath>

#include "ColorScheme.h"
#include "Theme.h"

using qtmux::ColorSchemeRegistry;
using qtmux::Theme;

namespace {

double channel(double c) { return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); }
double luminance(const QColor &c)
{
    return 0.2126 * channel(c.redF()) + 0.7152 * channel(c.greenF()) + 0.0722 * channel(c.blueF());
}
double contrast(const QColor &a, const QColor &b)
{
    const double la = luminance(a), lb = luminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

struct Lab { double L, a, b; };
Lab toLab(const QColor &c)
{
    const double r = channel(c.redF()), g = channel(c.greenF()), b = channel(c.blueF());
    const double X = (r * 0.4124 + g * 0.3576 + b * 0.1805) / 0.95047;
    const double Y = r * 0.2126 + g * 0.7152 + b * 0.0722;
    const double Z = (r * 0.0193 + g * 0.1192 + b * 0.9505) / 1.08883;
    auto f = [](double t) { return t > 0.008856 ? std::cbrt(t) : 7.787 * t + 16.0 / 116.0; };
    return {116 * f(Y) - 16, 500 * (f(X) - f(Y)), 200 * (f(Y) - f(Z))};
}
double rad(double d) { return d * M_PI / 180.0; }
// CIEDE2000 (Sharma, Wu, Dalal 2005).
double deltaE2000(const QColor &c1, const QColor &c2)
{
    const Lab x = toLab(c1), y = toLab(c2);
    const double C1 = std::hypot(x.a, x.b), C2 = std::hypot(y.a, y.b), Cb = (C1 + C2) / 2;
    const double G = 0.5 * (1 - std::sqrt(std::pow(Cb, 7) / (std::pow(Cb, 7) + std::pow(25.0, 7))));
    const double a1 = (1 + G) * x.a, a2 = (1 + G) * y.a;
    const double C1p = std::hypot(a1, x.b), C2p = std::hypot(a2, y.b);
    auto hue = [](double b, double a) {
        double h = std::atan2(b, a) * 180.0 / M_PI;
        return h < 0 ? h + 360 : h;
    };
    const double h1 = hue(x.b, a1), h2 = hue(y.b, a2);
    const double dL = y.L - x.L, dC = C2p - C1p;
    double dh = 0;
    if (C1p * C2p != 0) {
        dh = h2 - h1;
        if (dh > 180) dh -= 360;
        else if (dh < -180) dh += 360;
    }
    const double dH = 2 * std::sqrt(C1p * C2p) * std::sin(rad(dh / 2));
    const double Lb = (x.L + y.L) / 2, Cbp = (C1p + C2p) / 2;
    double hb = h1 + h2;
    if (C1p * C2p != 0) {
        if (std::abs(h1 - h2) <= 180) hb = (h1 + h2) / 2;
        else hb = (h1 + h2 < 360) ? (h1 + h2 + 360) / 2 : (h1 + h2 - 360) / 2;
    }
    const double T = 1 - 0.17 * std::cos(rad(hb - 30)) + 0.24 * std::cos(rad(2 * hb))
                     + 0.32 * std::cos(rad(3 * hb + 6)) - 0.20 * std::cos(rad(4 * hb - 63));
    const double dTheta = 30 * std::exp(-std::pow((hb - 275) / 25, 2));
    const double RC = 2 * std::sqrt(std::pow(Cbp, 7) / (std::pow(Cbp, 7) + std::pow(25.0, 7)));
    const double SL = 1 + 0.015 * std::pow(Lb - 50, 2) / std::sqrt(20 + std::pow(Lb - 50, 2));
    const double SC = 1 + 0.045 * Cbp, SH = 1 + 0.015 * Cbp * T;
    const double RT = -std::sin(rad(2 * dTheta)) * RC;
    return std::sqrt(std::pow(dL / SL, 2) + std::pow(dC / SC, 2) + std::pow(dH / SH, 2)
                     + RT * (dC / SC) * (dH / SH));
}

struct RoleColor { const char *name; QColor c; };
QList<RoleColor> roleColors(const Theme &t)
{
    return {{"roleMeta", t.roleMeta()}, {"roleCoordinator", t.roleCoordinator()},
            {"roleWorker", t.roleWorker()}, {"roleReviewer", t.roleReviewer()},
            {"roleTester", t.roleTester()}};
}

// Mit den Werten des Entwurfs gemessene Unterschreitungen (Schema, Rolle, Fläche, Wert auf
// zwei Stellen). Nicht die Grenze senken, nicht still hinnehmen: jede Zeile ist eine
// Owner-Frage im Bericht zu QTMUX-168. Fällt eine weg oder kommt eine dazu, wird der Test rot.
const QStringList kKnownShortfalls = {
    QStringLiteral("Nord roleCoordinator sidebarSelected 2.97"),
    QStringLiteral("Nord roleWorker sidebarSelected 2.83"),
    QStringLiteral("One Dark roleWorker sidebarSelected 2.96"),
};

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
    void contrast();
    void distinctFromStatus();
    void roleColorByKey();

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
    // Zeilenenden: Unter Windows macht `core.autocrlf` aus der Datei CRLF (seit QTMUX-168 hält
    // `.gitattributes` sie auf LF); ein „\r“ am Zeilenende ließe sonst jede Zeile verschieden
    // erscheinen. Darum auch hier ohne CR einlesen.
    const QByteArray raw = f.readAll();
    QStringList before = QString::fromUtf8(raw).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (QString &l : before)
        if (l.endsWith(QLatin1Char('\r'))) l.chop(1);
    // Positivkontrolle: Die Liste trägt alle Schemata und mindestens die Statusrollen. Jede
    // Prüfung nennt, was sie sah, damit ein Fehlschlag unter Windows nicht stumm bleibt.
    QVERIFY2(before.size() >= 8 * 17,
             qPrintable(QStringLiteral("%1 Zeilen in %2 (%3 Bytes, CR: %4)")
                            .arg(before.size()).arg(f.fileName()).arg(raw.size()).arg(raw.count('\r'))));
    QVERIFY2(before.contains(QStringLiteral("QTmux Hell\twarn\t#ff765b0d")),
             qPrintable(QStringLiteral("Zeile „QTmux Hell warn“ fehlt; erste Zeile: %1").arg(before.value(0))));
    QStringList diff;
    for (const QString &l : before)
        if (!now.contains(l)) diff << QStringLiteral("fehlt/anders: ") + l;
    for (const QString &l : now)
        if (!before.contains(l)) diff << QStringLiteral("neu: ") + l;
    if (!diff.isEmpty()) QFAIL(qPrintable(diff.join(QLatin1Char('\n'))));
}

void tst_themeroles::contrast()
{
    Theme t;
    QStringList found;
    int checked = 0;
    for (const QString &scheme : builtinSchemes()) {
        activate(t, scheme);
        QCOMPARE(ColorSchemeRegistry::instance()->current(), scheme);
        const struct { const char *name; QColor c; } surfaces[] = {
            {"bgSidebar", t.bgSidebar()}, {"bgElevated", t.bgElevated()},
            {"sidebarSelected", t.sidebarSelected()}, {"sidebarHover", t.sidebarHover()}};
        for (const RoleColor &r : roleColors(t)) {
            QVERIFY2(r.c.isValid() && r.c.alpha() == 255, r.name);
            for (const auto &s : surfaces) {
                ++checked;
                const double c = ::contrast(r.c, s.c);
                if (c < 3.0)
                    found << QStringLiteral("%1 %2 %3 %4")
                                 .arg(scheme, QLatin1String(r.name), QLatin1String(s.name))
                                 .arg(c, 0, 'f', 2);
            }
        }
    }
    QCOMPARE(checked, int(builtinSchemes().size()) * 5 * 4);
    // Die beiden Standardschemata halten ohne Ausnahme.
    for (const QString &l : found)
        QVERIFY2(!l.startsWith(QLatin1String("QTmux ")), qPrintable(l));
    QStringList unexpected, gone;
    for (const QString &l : found)
        if (!kKnownShortfalls.contains(l)) unexpected << l;
    for (const QString &l : kKnownShortfalls)
        if (!found.contains(l)) gone << l;
    if (!unexpected.isEmpty() || !gone.isEmpty())
        QFAIL(qPrintable(QStringLiteral("Neue Unterschreitung (< 3:1):\n%1\nNicht mehr unterschritten "
                                        "(Liste nachführen):\n%2")
                             .arg(unexpected.join(QLatin1Char('\n')), gone.join(QLatin1Char('\n')))));
}

void tst_themeroles::distinctFromStatus()
{
    // 15 CIEDE2000: Gut zwei Drittel des Abstands, den die Statusfarben untereinander haben
    // (kleinster Wert dort: warn gegen danger, über 30), und weit über der Schwelle, ab der zwei
    // Farben nebeneinander als verschieden gelten (um 2). Gewählt für kleine Zeichen (10 px),
    // die einzeln und nicht nebeneinander gesehen werden.
    const double kMin = 15.0;
    for (int mode : {int(Theme::Light), int(Theme::Dark)}) {
        Theme t;
        activate(t, mode == Theme::Dark ? QStringLiteral("QTmux Dunkel") : QStringLiteral("QTmux Hell"));
        QCOMPARE(t.statusDark(), mode == Theme::Dark);
        const struct { const char *name; QColor c; } status[] = {
            {"ok", t.ok()}, {"warn", t.warn()}, {"danger", t.danger()}, {"muted", t.muted()}};
        const QList<RoleColor> roles = roleColors(t);
        for (int i = 0; i < roles.size(); ++i) {
            for (const auto &s : status) {
                const double d = deltaE2000(roles[i].c, s.c);
                QVERIFY2(d >= kMin, qPrintable(QStringLiteral("%1 gegen %2: %3")
                                                   .arg(QLatin1String(roles[i].name), QLatin1String(s.name))
                                                   .arg(d, 0, 'f', 1)));
            }
            for (int j = i + 1; j < roles.size(); ++j) {
                const double d = deltaE2000(roles[i].c, roles[j].c);
                QVERIFY2(d >= kMin, qPrintable(QStringLiteral("%1 gegen %2: %3")
                                                   .arg(QLatin1String(roles[i].name), QLatin1String(roles[j].name))
                                                   .arg(d, 0, 'f', 1)));
            }
        }
    }
    // Positivkontrolle der Formel: Werte aus Sharma et al., Tabelle 1, Paar 1 (2,0425).
    // Über sRGB lässt sich das Paar nicht eingeben; geprüft wird darum die Gegenrichtung:
    // gleiche Farben 0, Schwarz gegen Weiß 100.
    QCOMPARE(qRound(deltaE2000(QColor(0x2A62D8), QColor(0x2A62D8)) * 100), 0);
    QCOMPARE(qRound(deltaE2000(Qt::black, Qt::white)), 100);
}

void tst_themeroles::roleColorByKey()
{
    Theme t;
    for (const QString &scheme : {QStringLiteral("QTmux Hell"), QStringLiteral("QTmux Dunkel")}) {
        activate(t, scheme);
        QCOMPARE(t.roleColor(QStringLiteral("meta-coordinator")), t.roleMeta());
        QCOMPARE(t.roleColor(QStringLiteral("coordinator")), t.roleCoordinator());
        QCOMPARE(t.roleColor(QStringLiteral("worker")), t.roleWorker());
        QCOMPARE(t.roleColor(QStringLiteral("reviewer")), t.roleReviewer());
        QCOMPARE(t.roleColor(QStringLiteral("tester")), t.roleTester());
        QCOMPARE(t.roleColor(QStringLiteral("none")), QColor(Qt::transparent));
        QCOMPARE(t.roleColor(QStringLiteral("gibt-es-nicht")), QColor(Qt::transparent));
    }
    // Die Werte des Entwurfs, hell und dunkel.
    activate(t, QStringLiteral("QTmux Hell"));
    QCOMPARE(t.roleWorker(), QColor(0x2A62D8));
    QCOMPARE(t.roleMeta(), QColor(0xB5267A));
    activate(t, QStringLiteral("QTmux Dunkel"));
    QCOMPARE(t.roleWorker(), QColor(0x6E9BFF));
    QCOMPARE(t.roleTester(), QColor(0x3CCBE6));
}

QTEST_MAIN(tst_themeroles)
#include "tst_themeroles.moc"
