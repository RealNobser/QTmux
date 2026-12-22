#pragma once

#include <QStringList>
#include <QtTest>

#include <cstdio>

/// Zählt gelaufene und übersprungene Fälle und nennt am Ende die Gründe. ctest zeigt die Ausgabe eines
/// bestandenen Tests nicht; der laute Schritt der CI zeigt diese eine Zeile (QTMUX-171).
/// Gebrauch: `init()` ruft `caseStarted()`, statt QSKIP steht `SKIP_WITH_REASON(…)`, `cleanupTestCase()`
/// ruft `print()`.
class SkipSummary {
public:
    void caseStarted() { ++m_cases; }
    void skipped(const QString &why)
    {
        const char *tag = QTest::currentDataTag();
        m_skipped << QString::fromLatin1(QTest::currentTestFunction()) + (tag ? QStringLiteral("(%1)").arg(QString::fromUtf8(tag)) : QString())
                         + QStringLiteral(": ") + why;
    }
    void print(const char *program) const
    {
        std::fprintf(stderr, "ZUSAMMENFASSUNG %s: %d gelaufen, %d uebersprungen\n", program, int(m_cases - m_skipped.size()),
                     int(m_skipped.size()));
        for (const QString &s : m_skipped) std::fprintf(stderr, "  uebersprungen: %s\n", s.toUtf8().constData());
        std::fflush(stderr);
    }

private:
    int m_cases = 0;
    QStringList m_skipped;
};

#define SKIP_WITH_REASON(why)                  \
    do {                                       \
        const QString reason = (why);          \
        m_summary.skipped(reason);             \
        QSKIP(qPrintable(reason));             \
    } while (false)
