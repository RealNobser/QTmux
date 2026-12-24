#pragma once
// Attrappen-Modul „QTmux“ für die Leisten in qml/bars/ (QTMUX-204): die echten Dateien, byte-gleich
// kopiert, dazu Theme, App und ein Update-Hinweis ohne Ablauf dahinter.
#include <QAccessible>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMetaMethod>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTranslator>
#include <QtTest>

#include <memory>
#include <utility>
#include <vector>

#include "SmallWindow.h"
#include "TestSpeaks.h"

class BarTestEnv {
    QTemporaryDir m_dir;
    QByteArray m_qmldir = "module QTmux\nsingleton Theme 1.0 Theme.qml\nsingleton App 1.0 App.qml\n";

    bool write(const QString &name, const QByteArray &text)
    {
        QFile f(m_dir.filePath(QStringLiteral("QTmux/") + name));
        return f.open(QIODevice::WriteOnly) && f.write(text) == text.size();
    }
    bool type(const QString &name, const QByteArray &text)
    {
        m_qmldir += name.toUtf8() + " 1.0 " + name.toUtf8() + ".qml\n";
        return write(name + QStringLiteral(".qml"), text);
    }

public:
    // `ui`: Bausteine aus qml/Ui, die die Leiste benutzt. Aus qml/bars kommt alles, was da ist.
    bool prepare(const QStringList &ui)
    {
        // Die echten Regeln, wie in der App (src/viewmodels/SmallWindow.h).
        qmlRegisterType<qtmux::StatusBarPlan>("QTmux", 1, 0, "StatusBarPlan");
        qmlRegisterType<qtmux::HeaderBarPlan>("QTmux", 1, 0, "HeaderBarPlan");
        qmlRegisterType<qtmux::RiseAnnouncer>("QTmux", 1, 0, "RiseAnnouncer");
        if (!m_dir.isValid() || !QDir(m_dir.path()).mkpath(QStringLiteral("QTmux"))) return false;
        QStringList files;
        for (const QString &u : ui) files << QStringLiteral(QTMUX_SOURCE_DIR "/qml/Ui/") + u + QStringLiteral(".qml");
        const QDir bars(QStringLiteral(QTMUX_SOURCE_DIR "/qml/bars"));
        for (const QString &b : bars.entryList({QStringLiteral("*.qml")}, QDir::Files)) files << bars.filePath(b);
        for (const QString &path : std::as_const(files)) {
            QFile f(path);
            if (!f.open(QIODevice::ReadOnly) || !type(QFileInfo(path).completeBaseName(), f.readAll())) {
                qWarning() << "fehlt:" << path;
                return false;
            }
        }
        QByteArray theme = "pragma Singleton\nimport QtQuick\nQtObject { property bool dark: false\n";
        for (const char *c : {"accent", "accentText", "bgElevated", "bgSidebar", "bgMain", "border", "danger", "menuIcon", "muted", "ok",
                              "sidebarHover", "sidebarSelected", "textBright", "textDim", "warn"})
            theme += QByteArray("  property color ") + c + ": \"#" + (QByteArray(c).toHex() + "00").left(6) + "\"\n";
        return (ui.contains(QStringLiteral("UpdateHint"))
                || type(QStringLiteral("UpdateHint"), "import QtQuick\nItem { visible: false; implicitWidth: 180; implicitHeight: 28 }\n"))
            && type(QStringLiteral("UpdateIcon"), "import QtQuick\nItem { property string name; property color color; property int size: 14; implicitWidth: size; implicitHeight: size }\n")
            && write(QStringLiteral("Theme.qml"), theme + "}\n")
            && write(QStringLiteral("App.qml"), "pragma Singleton\nimport QtQuick\nQtObject { property bool reduceMotion: true; property string language: \"de\"\n"
                                                "  function shortcutText(s) { return String(s) } }\n")
            && write(QStringLiteral("qmldir"), m_qmldir);
    }

    struct Bar {
        std::unique_ptr<QQmlEngine> engine;
        std::unique_ptr<QObject> updates;   // Attrappe für `Updates`: Angaben setzen, Klicks zählen
        std::unique_ptr<QObject> root;
        QQuickWindow *win = nullptr;
        QQuickItem *bar = nullptr;

        QList<QQuickItem *> all() const
        {
            QList<QQuickItem *> out{bar};
            for (qsizetype i = 0; i < out.size(); ++i) out << out.at(i)->childItems();
            return out;
        }
        // Sichtbares Element, dessen Eigenschaft `key` mit `start` beginnt.
        QQuickItem *with(const char *key, const QString &start) const
        {
            for (QQuickItem *i : all())
                if (i->isVisible() && i->property(key).toString().startsWith(start)) return i;
            return nullptr;
        }
        void click(QQuickItem *it, Qt::MouseButton b = Qt::LeftButton) const
        {
            QTest::mouseClick(win, b, {}, it->mapToScene(QPointF(it->width() / 2, it->height() / 2)).toPoint());
        }
    };
    Bar load(const QByteArray &body, int width = 1400)
    {
        Bar b;
        b.engine = std::make_unique<QQmlEngine>();
        b.engine->addImportPath(m_dir.path());
        QQmlComponent u(b.engine.get());
        u.setData("import QtQml\nQtObject { property var flow: ({ hint: {}, view: {} }); property string told\n"
                  "  function openFromHint() { told += \"auf \" }\n  function dismissHint() { told += \"weg \" } }\n", QUrl());
        b.updates.reset(u.create());
        b.engine->rootContext()->setContextProperty(QStringLiteral("Updates"), b.updates.get());
        QQmlComponent c(b.engine.get());
        c.setData("import QtQuick\nimport QtQuick.Controls.Basic\nimport QTmux\nApplicationWindow { id: win; visible: true; height: 500; width: "
                  + QByteArray::number(width) + "\n  property alias bar: bar\n" + body + "\n}\n", QUrl::fromLocalFile(m_dir.filePath(QStringLiteral("probe.qml"))));
        b.root.reset(c.create());
        if (!b.root) { qWarning().noquote() << c.errorString(); return b; }
        b.win = qobject_cast<QQuickWindow *>(b.root.get());
        b.bar = b.root->property("bar").value<QQuickItem *>();
        if (!QTest::qWaitForWindowExposed(b.win)) qWarning() << "Fenster nicht belichtet";
        return b;
    }

    // Notiert jedes eigene Signal „…Requested“ der Leiste in der Reihenfolge, in der es kommt; `take()` nennt, was seit
    // dem letzten Mal kam. (Ein QSignalSpy je Signal verlöre die Reihenfolge.)
    class Told : public QObject {
        QStringList m_log;
        QList<QMetaMethod> m_signals;
    public:
        explicit Told(QObject *bar)
        {
            const QMetaObject *mo = bar->metaObject();
            for (int i = 0; i < mo->methodCount(); ++i)
                if (const QMetaMethod m = mo->method(i); m.methodType() == QMetaMethod::Signal && m.name().endsWith("Requested")) {
                    QMetaObject::connect(bar, i, this, QObject::staticMetaObject.methodCount() + int(m_signals.size()));
                    m_signals << m;
                }
        }
        int qt_metacall(QMetaObject::Call call, int id, void **args) override
        {
            id = QObject::qt_metacall(call, id, args);
            if (id < 0 || call != QMetaObject::InvokeMetaMethod || id >= m_signals.size()) return id;
            const QMetaMethod &m = m_signals.at(id);
            QString t = QString::fromLatin1(m.name().chopped(9));   // ohne „Requested“
            if (m.parameterCount() > 0 && m.parameterMetaType(0).id() == QMetaType::Int) t += u' ' + QString::number(*static_cast<int *>(args[1]));
            if (m.parameterCount() > 0 && m.parameterMetaType(0).id() == QMetaType::Bool) t += *static_cast<bool *>(args[1]) ? u" vor" : u" zurück";
            m_log << t;
            return -1;
        }
        QStringList take() { return std::exchange(m_log, {}); }
        QStringList log() const { return m_log; }          // für QTRY_COMPARE, das zweimal fragt
        int count() const { return int(m_signals.size()); }
    };

    // Was die Tastatur gerade erreicht, in der Reihenfolge der Leiste.
    static QList<QQuickItem *> stops(const Bar &b)
    {
        QList<QQuickItem *> out;
        for (QQuickItem *i : b.all()) {
            if (!i->property("acting").isValid()) continue;     // BarStation
            QVariant r;
            QMetaObject::invokeMethod(i, "reachable", Q_RETURN_ARG(QVariant, r));
            for (const QVariant &v : r.toList()) out << v.value<QQuickItem *>();
        }
        return out;
    }
    // Kein Halt ohne Namen und Rolle, gefragt an der Schnittstelle des Vorleseprogramms. Leer = in Ordnung.
    static QString silentStops(const Bar &b)
    {
        QStringList out;
        for (QQuickItem *i : stops(b)) {
            QAccessibleInterface *a = QAccessible::queryAccessibleInterface(i);
            const QString name = a ? a->text(QAccessible::Name).trimmed() : QString();
            const QAccessible::Role role = a ? a->role() : QAccessible::NoRole;
            if (name.isEmpty() || role == QAccessible::NoRole || role == QAccessible::Client)
                out << QStringLiteral("%1: „%2“ Rolle %3").arg(i->objectName(), name).arg(int(role));
        }
        return out.join(u'|');
    }
    // Drücken, Ereignisschleife, Loslassen: Wandert der Fokus dazwischen, bekommt das Loslassen ein anderer.
    static void press(QQuickWindow *w, Qt::Key k, Qt::KeyboardModifiers m = {}) { QTest::keyPress(w, k, m); spin(); }
    static void release(QQuickWindow *w, Qt::Key k, Qt::KeyboardModifiers m = {}) { QTest::keyRelease(w, k, m); spin(); }
    static void spin() { for (int i = 0; i < 5; ++i) QCoreApplication::processEvents(); }
    // Das Fenster verliert die Tastatur an ein anderes, solange das Ergebnis lebt. Ob es gelang, sagt danach
    // `isActive()`; wo ein Rechner Fenster nicht verlässlich aktiviert, wird übersprungen (kStays, kNotBack).
    static constexpr const char *kStays = "Das Fenster gibt die Tastatur hier nicht an ein anderes ab.";
    static constexpr const char *kNotBack = "Das Fenster bekommt die Tastatur hier nicht zurück.";
    static std::unique_ptr<QWindow> takeFocusFrom(QQuickWindow *w)
    {
        auto other = std::make_unique<QWindow>();
        other->resize(50, 50);
        other->show();
        other->requestActivate();
        (void)QTest::qWaitFor([&] { return !w->isActive(); }, 3000);
        return other;
    }

    static QString english(const char *context, const char *source)
    {
        QTranslator en;
        return en.load(QStringLiteral(QTMUX_EN_QM)) ? en.translate(context, source) : QStringLiteral("Katalog fehlt");
    }
};
