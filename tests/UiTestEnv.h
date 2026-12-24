#pragma once

#include "TestSpeaks.h"

#include <QFont>
#include <QFontDatabase>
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
    // Kästen ohne Sperrung: jedes Zeichen etwa so breit wie die Schrift hoch ist, wie im gewöhnlichen Lauf des Runners.
    if (qEnvironmentVariableIsSet("QTMUX_TEST_BOX_FONT")) {
        QFont f = QGuiApplication::font();
        f.setFamily(QFontDatabase::systemFont(QFontDatabase::FixedFont).family());
        f.setStretch(166);
        QGuiApplication::setFont(f);
    }
    if (!qEnvironmentVariableIsSet("QTMUX_TEST_WIDE_FONT")) return;
    QFont f = QGuiApplication::font();
    const int px = qEnvironmentVariableIntValue("QTMUX_TEST_WIDE_FONT");
    f.setLetterSpacing(QFont::AbsoluteSpacing, px > 1 ? px : 6);
    QGuiApplication::setFont(f);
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
