// Mindestgröße des Hauptfensters: Kein Dialog mit fester Breite darf breiter sein als das kleinste Fenster,
// sonst sind seine Knöpfe abgeschnitten und nicht zu erreichen. Liest den Quelltext; die Maße kommen damit
// aus derselben Datei, die ausgeliefert wird.
#include <QFile>
#include <QRegularExpression>
#include <QtTest>

class TestWindowMinimum : public QObject
{
    Q_OBJECT
    static QString read(const QString &rel)
    {
        QFile f(QStringLiteral(QTMUX_SOURCE_DIR "/") + rel);
        return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
    }
    static int number(const QString &text, const QString &pattern)
    {
        const auto m = QRegularExpression(pattern, QRegularExpression::MultilineOption).match(text);
        return m.hasMatch() ? m.captured(1).toInt() : -1;
    }

private slots:
    void everyFixedDialogFits()
    {
        const QString main = read(QStringLiteral("qml/Main.qml"));
        const int minimum = number(main, QStringLiteral("^    minimumWidth: (\\d+)$"));
        QVERIFY2(minimum > 0, "Das Hauptfenster hat keine Mindestbreite");
        QVERIFY(number(main, QStringLiteral("^    minimumHeight: (\\d+)$")) > 0);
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
                const int w = number(m.captured(2), QStringLiteral("^") + m.captured(1) + QStringLiteral("    width: (\\d+)$"));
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
