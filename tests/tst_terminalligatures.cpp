#include <QFontDatabase>
#include <QGlyphRun>
#include <QGuiApplication>
#include <QQuickWindow>
#include <QRawFont>
#include <QSignalSpy>
#include <QTextLayout>
#include <QtTest>

#include "GlyphAtlas.h"
#include "ITerminalBackend.h"
#include "Session.h"
#include "TerminalItem.h"
#include "TestSpeaks.h"
#include "VtScreen.h"

using namespace qtmux;

namespace {
class FakeBackend final : public ITerminalBackend {
public:
    bool start(int, int) override { return true; }
    void write(const QByteArray &) override {}
    void resize(int, int) override {}
    void terminate() override {}
};
} // namespace

/// Ligaturen zeichnen über QRawFont. Ohne passende Schrift im System (CI-Windows, schlankes Linux)
/// ist das Qts Kästchen-Ersatz ohne Familie; daran stürzte das Zeichnen ab. Als
/// test_terminalligatures_nofonts läuft dasselbe unter macOS mit leerem Schriftordner. Eigenes
/// Programm, weil es die Software-Grafik braucht; test_terminalitem läuft ohne diese Vorgabe.
class TestTerminalLigatures : public QObject {
    Q_OBJECT
    static QRawFont rawFont(int pixelSize)
    {
        QFont f(QStringLiteral("Menlo"));
        f.setPixelSize(pixelSize);
        QTextLayout layout(QStringLiteral("a->b"), f);
        layout.beginLayout();
        layout.createLine();
        layout.endLayout();
        const QList<QGlyphRun> runs = layout.glyphRuns();
        return runs.isEmpty() ? QRawFont() : runs.first().rawFont();
    }

private slots:
    // Zwei verschiedene Fonts bekommen nie denselben Schlüssel, derselbe immer denselben.
    void everyFontHasItsOwnKey()
    {
        const bool noFonts = QFontDatabase::families().isEmpty();
        qInfo() << "Schriftfamilien im System:" << QFontDatabase::families().size();
        if (qEnvironmentVariableIsSet("QTMUX_TEST_NO_FONTS")) QVERIFY2(noFonts, "Der Lauf ohne Schriften hat welche gefunden");
        const QRawFont small = rawFont(12), large = rawFont(24);
        QVERIFY(small.isValid() && large.isValid() && small != large);
        QCOMPARE(GlyphAtlas::familyIsReadable(small), !noFonts);
        QVERIFY(!GlyphAtlas::familyIsReadable(QRawFont()));
        GlyphAtlas atlas;
        const QString key = atlas.fontKey(small);
        QVERIFY(!key.isEmpty());
        QVERIFY(atlas.fontKey(large) != key);
        QCOMPARE(atlas.fontKey(small), key);
        QCOMPARE(atlas.fontKey(QRawFont(small)), key);
        QVERIFY(atlas.fontKey(QRawFont()).isEmpty());
    }

    void ligaturesDraw()
    {
        QQuickWindow win;
        Session session;
        TerminalItem item;
        session.attachBackend(new FakeBackend, Session::Type::Shell, 80, 24);
        item.setSession(&session);
        item.setSize(QSizeF(item.cellWidth() * 60 + 1, item.cellHeight() * 10 + 1));
        item.setLigatures(true);
        item.setParentItem(win.contentItem());
        win.resize(700, 300);
        win.show();
        QVERIFY(QTest::qWaitForWindowExposed(&win));
        QTRY_VERIFY(session.screen() && session.screen()->cols() == 60);
        QSignalSpy drawn(&win, &QQuickWindow::frameSwapped);
        session.screen()->inputWrite("a -> b != c\r\n");
        QTRY_VERIFY(drawn.count() > 0);   // gezeichnet, ohne Absturz
        item.setParentItem(nullptr);
    }
};

int main(int argc, char **argv)
{
    if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM")) qputenv("QT_QPA_PLATFORM", "offscreen");
    QQuickWindow::setGraphicsApi(QSGRendererInterface::Software);   // braucht keine Grafik im System
    QGuiApplication app(argc, argv);
    TestTerminalLigatures t;
    return QTest::qExec(&t, argc, argv);
}

#include "tst_terminalligatures.moc"
