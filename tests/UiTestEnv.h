#pragma once

#include "TestSpeaks.h"

#include <QFont>
#include <QFontDatabase>
#include <QFontInfo>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QQuickWindow>

/// Umgebung der Oberflächentests (QTMUX-167, S7).
///
/// Der Windows-Runner der CI hat keine Schriftfamilie (jedes Zeichen ein Kasten von 12 × 12), und
/// ein Fenster kann dort inaktiv bleiben. Fälle, die echte Schriftmaße oder ein aktives Fenster
/// brauchen, überspringen dort mit Satz, statt falsch rot zu werden oder still zu bestehen.
/// `QTMUX_TEST_WIDE_FONT=1` stellt die breiten Zeichen auf jeder Plattform nach. Auf dem Rechner ohne Schriften kommt die
/// Sperrung zu den Kästen dazu; das stellt eine größere Zahl nach: Sie ist die Sperrung in Pixeln, `=12` trifft es etwa.
namespace qtmux_test {

inline void applyWideFontIfAsked()
{
    // `QTMUX_TEST_FONT=Menlo` nimmt eine andere Schrift dieses Rechners: schmaler, breiter, höher, niedriger. Menlo kommt
    // den Zeilenhöhen von DejaVu Sans nahe, der Schrift des Linux-Runners. Von Hand, kein Lauf setzt sie.
    if (const QString family = qEnvironmentVariable("QTMUX_TEST_FONT"); !family.isEmpty()) {
        if (!QFontDatabase::hasFamily(family)) qFatal("QTMUX_TEST_FONT: Diese Schrift gibt es hier nicht.");
        QGuiApplication::setFont(QFont(family));
    }
    // Kästen ohne Sperrung: jedes Zeichen etwa so breit wie die Schrift hoch ist, wie im gewöhnlichen Lauf des Runners.
    if (qEnvironmentVariableIsSet("QTMUX_TEST_BOX_FONT")) {
        QFont f = QGuiApplication::font();
        // Gemessen statt gerechnet: „monospace“ gibt es auf macOS offscreen nicht, und die Dehnung wirkt dort doppelt.
        // Mit festen 166 % waren die Kästen 17 statt 12 px breit und stellten den Runner nicht nach.
        for (const char *name : {"Menlo", "DejaVu Sans Mono", "Liberation Mono", "Courier New"})
            if (QFontDatabase::hasFamily(QLatin1String(name))) { f.setFamily(QLatin1String(name)); break; }
        const auto perEm = [&f] { QFont p = f; p.setPixelSize(12); return QFontMetricsF(p).horizontalAdvance(QStringLiteral("iiiiiiiiii")) / 120.0; };
        for (int stretch = 100; stretch <= 200 && perEm() < 0.99; ++stretch) f.setStretch(stretch);
        QGuiApplication::setFont(f);
    }
    if (qEnvironmentVariableIsSet("QTMUX_TEST_WIDE_FONT")) {
        QFont f = QGuiApplication::font();
        const int px = qEnvironmentVariableIntValue("QTMUX_TEST_WIDE_FONT");
        f.setLetterSpacing(QFont::AbsoluteSpacing, px > 1 ? px : 6);
        QGuiApplication::setFont(f);
    }
    // Mit welcher Schrift lief der Test? Ob eine Zeile passt, hing schon an 7 px (Linux-Lauf 51874222332).
    QFont twelve = QGuiApplication::font();
    twelve.setPixelSize(12);
    qInfo().noquote() << "Schrift:" << QFontInfo(twelve).family() << "Familien:" << QFontDatabase::families().size()
                      << "Breite von „Sitzungen, die dazugehören würden“ bei 12 px:"
                      << QFontMetricsF(twelve).horizontalAdvance(QStringLiteral("Sitzungen, die dazugehören würden"));
}

/// Gibt es Schriften mit unterschiedlich breiten Zeichen? Ohne sie sagen Breiten nichts.
inline bool realFonts()
{
    if (QFontDatabase::families().isEmpty() || qEnvironmentVariableIsSet("QTMUX_TEST_WIDE_FONT") || qEnvironmentVariableIsSet("QTMUX_TEST_BOX_FONT")) return false;
    const QFontMetricsF fm(QGuiApplication::font());
    return fm.horizontalAdvance(QStringLiteral("iiiiiiii")) < fm.horizontalAdvance(QStringLiteral("WWWWWWWW")) * 0.8;
}

/// Kommen Tasten und Fokus im Fenster an? Wenn nicht, sagt die Ausgabe, dass die Prüfung dahinter entfällt.
inline bool keysArrive(QWindow *w)
{
    if (w->isActive()) return true;
    qInfo().noquote() << "Ungeprüft in" << QTest::currentTestFunction() << "– das Fenster ist hier nicht aktiv: Fokus und Tasten.";
    return false;
}

}  // namespace qtmux_test

/// Überspringen nur, wo es erwartet ist: unter Windows (und bei nachgestellten breiten Zeichen).
/// Auf macOS und Linux ist eine fehlende Voraussetzung ein Fehler, sonst verschwände die Prüfung still.
#if defined(Q_OS_WIN)
#define QTMUX_MISSING(why) QSKIP(why)
#else
#define QTMUX_MISSING(why) \
    do { if (qEnvironmentVariableIsSet("QTMUX_TEST_WIDE_FONT")) QSKIP(why); QFAIL(why); } while (false)
#endif

#define NEEDS_REAL_FONTS() \
    do { if (!qtmux_test::realFonts()) QTMUX_MISSING("Hier gibt es keine echten Schriftmaße; geprüft werden Breiten und Lagen."); } while (false)
#define NEEDS_ACTIVE_WINDOW(w) \
    do { (w)->requestActivate(); \
         if (!QTest::qWaitForWindowActive(w, 3000)) QTMUX_MISSING("Das Fenster wird hier nicht aktiv; geprüft werden Fokus und Tasten."); } while (false)
