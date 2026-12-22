// Mindestgröße des Hauptfensters: Kein Dialog mit fester Breite darf breiter sein als das kleinste Fenster,
// sonst sind seine Knöpfe abgeschnitten und nicht zu erreichen. Liest den Quelltext; die Maße kommen damit
// aus derselben Datei, die ausgeliefert wird.
#include <QFile>
#include <QRegularExpression>
#include <QtTest>
#include "WindowFit.h"

class TestWindowMinimum : public QObject
{
    Q_OBJECT
    // Als Text: Unter Windows checkt Git mit CRLF aus, und „$“ passte dann auf keine Zeile.
    static QString read(const QString &rel)
    {
        QFile f(QStringLiteral(QTMUX_SOURCE_DIR "/") + rel);
        return f.open(QIODevice::ReadOnly | QIODevice::Text) ? QString::fromUtf8(f.readAll()) : QString();
    }
    static int number(const QString &text, const QString &pattern)
    {
        const auto m = QRegularExpression(pattern, QRegularExpression::MultilineOption).match(text);
        return m.hasMatch() ? m.captured(1).toInt() : -1;
    }

private slots:
    // Ein kleiner Bildschirm: Das Minimum passt hinein, und die Titelleiste bleibt im Bild.
    void smallScreens()
    {
        using namespace qtmux::windowfit;
        const QMargins frame(0, 32, 0, 0);
        const QSize wanted(720, 620);
        const QRect small = usable({0, 0, 640, 440}, frame), big = usable({0, 25, 1920, 1000}, frame);
        QCOMPARE(small, QRect(0, 32, 640, 408));
        QCOMPARE(minimum(wanted, small), QSize(640, 408));
        QCOMPARE(minimum(wanted, big), wanted);
        QCOMPARE(minimum(wanted, usable({0, 0, 1280, 600}, frame)), QSize(720, 568));   // nur zu niedrig

        // Weit außerhalb, größer als der Bildschirm: ganz hinein, nie ins Negative.
        QCOMPARE(placed({5000, 5000, 1100, 720}, minimum(wanted, small), {small}, small), small);
        QCOMPARE(placed({5000, 5000, 1100, 720}, wanted, {small}, small), small);   // auch mit veraltetem Minimum
        const QRect back = placed({5000, 5000, 1100, 720}, wanted, {big}, big);
        QCOMPARE(back.size(), QSize(1100, 720));
        QVERIFY(big.contains(back));
        // Titelleiste über dem Rand: herunter, sonst bleibt alles.
        QCOMPARE(placed({50, 0, 1100, 720}, wanted, {big}, big), QRect(50, 57, 1100, 720));
        QCOMPARE(placed({50, 60, 1100, 720}, wanted, {big}, big), QRect(50, 60, 1100, 720));
        // Ein Bildschirm darüber trägt die Titelleiste.
        const QRect upper = usable({0, -1080, 1920, 1080}, frame);
        QCOMPARE(placed({50, -200, 1100, 720}, wanted, {big, upper}, big), QRect(50, -200, 1100, 720));
        // Fünf Pixel am Rand sind nicht sichtbar.
        QVERIFY(big.contains(placed({1915, 100, 1100, 720}, wanted, {big}, big)));
    }
    void everyFixedDialogFits()
    {
        const QString main = read(QStringLiteral("qml/Main.qml"));
        const int minimum = number(main, QStringLiteral("^    readonly property int wantedMinimumWidth: (\\d+)$"));
        QVERIFY2(minimum > 0, "Das Hauptfenster hat keine Mindestbreite");
        QVERIFY(number(main, QStringLiteral("^    readonly property int wantedMinimumHeight: (\\d+)$")) > 0);
        // Die Vorgabe eines neuen Fensters liegt nicht darunter.
        QVERIFY(number(main, QStringLiteral("^    width: (\\d+)$")) >= minimum);

        QStringList texts{main};
        for (const char *f : {"ExecOpenDialog.qml", "ProxyAuthDialog.qml"})
            texts << read(QStringLiteral("qml/dialogs/") + QLatin1String(f));
        const QRegularExpression dialog(QStringLiteral("^( *)AppDialog \\{\\n((?:\\1 .*\\n|\\n)*)"), QRegularExpression::MultilineOption);
        int seen = 0, widest = 0;
        for (const QString &text : std::as_const(texts)) {
            QVERIFY(!text.isEmpty());
            for (auto it = dialog.globalMatch(text); it.hasNext();) {
                const auto m = it.next();
                const int w = number(m.captured(2), QStringLiteral("^") + m.captured(1) + QStringLiteral("    width: (?:Math\\.min\\()?(\\d+)(?:, window\\.width\\))?$"));
                if (w < 0) continue;   // richtet sich nach dem Fenster
                ++seen;
                widest = qMax(widest, w);
                QVERIFY2(w + 2 * 16 <= minimum, qPrintable(QStringLiteral("Dialog mit Breite %1 in Mindestbreite %2").arg(w).arg(minimum)));
            }
        }
        QVERIFY2(seen >= 10 && widest >= 600, qPrintable(QStringLiteral("Nur %1 Dialoge gefunden, breitester %2").arg(seen).arg(widest)));
    }
};

QTEST_GUILESS_MAIN(TestWindowMinimum)
#include "tst_windowminimum.moc"
