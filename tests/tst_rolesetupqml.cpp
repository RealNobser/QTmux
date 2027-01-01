// Die Dialoge „Projekt anlegen“ und „Rollensatz anlegen“ am ECHTEN RoleSetup, über QML verbunden
// (QTMUX-167/172, Nachbesserung der Tranche 6). `test_roledialogsqml` prüft die Dialoge gegen eine
// JS-Attrappe; ob eine QML-Liste im Kern als Liste ankommt und ob ein Ergebnis des Kerns im Dialog
// steht, sieht nur dieser Test. Attrappe sind allein Git und das Anlegen der Sitzungen.
#include "DialogSettled.h"
#include "UiTestEnv.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlExpression>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTranslator>
#include <QtTest>

#include <memory>

#include "GitWorktrees.h"
#include "HierarchyStore.h"
#include "ITerminalBackend.h"
#include "LocalPaths.h"
#include "RoleRights.h"
#include "RoleSetup.h"
#include "Session.h"
#include "SessionModel.h"
#include "Window.h"
#include "WindowModel.h"

namespace qtmux {

namespace {

class CaptureBackend final : public ITerminalBackend {
public:
    bool start(int, int) override { setState(BackendState::Running); return true; }
    void write(const QByteArray &) override {}
    void resize(int, int) override {}
    void terminate() override { setState(BackendState::Closed); }
    qint64 processId() const override { return -1; }
};

roleset::Environment fakeEnv()
{
    roleset::Environment e;
    e.isDirectory = [](const QString &d) { return d.startsWith(QLatin1String("/w/")); };
    e.isInstalled = [](const QString &) { return true; };
    auto n = std::make_shared<int>(0);
    e.newRef = [n] { return QStringLiteral("bbbbbbbb-0000-4000-8000-%1").arg(++*n, 12, 10, QLatin1Char('0')); };
    e.git.normalize = hierarchy::lexicalNormalizer;
    e.git.homeDir = QStringLiteral("/home/u");
    e.git.locate = [](const QString &dir) {
        gitrepo::Location l;
        if (!hierarchy::pathIsInside(hierarchy::lexicalNormalizer(dir), QStringLiteral("/w/alpha"))) return l;
        l.valid = true;
        l.workTreeRoot = l.mainRoot = QStringLiteral("/w/alpha");
        l.commonDir = l.gitDir = QStringLiteral("/w/alpha/.git");
        return l;
    };
    e.git.workTrees = [](const gitrepo::Location &) {
        gitrepo::WorkTreeList out;
        out.trees.append({QStringLiteral("/w/alpha"), gitrepo::TreeKind::Main, true});
        out.trees.append({QStringLiteral("/w/alpha-b"), gitrepo::TreeKind::Linked, true});
        return out;
    };
    return e;
}

QString uidOf(int n) { return QStringLiteral("a0000000-0000-4000-8000-%1").arg(n, 12, 10, QLatin1Char('0')); }

}  // namespace

/// Fenstername zur Sitzung, wie ihn die App über `windowTitle` bildet (hier: der gesetzte Name).
class SidebarNames : public QObject {
    Q_OBJECT
public:
    SidebarNames(SessionModel &s, WindowModel &w) : m_s(s), m_w(w) {}
    Q_INVOKABLE QString nameFor(int id) const
    {
        const Session *s = m_s.sessionById(id);
        const Window *w = s ? m_w.windowById(s->windowId()) : nullptr;
        return w && !w->name().isEmpty() ? w->name() : s ? s->title() : QString();
    }
private:
    SessionModel &m_s;
    WindowModel &m_w;
};

// Name wie in tst_rolesetup.cpp: RoleSetup nennt diese Klasse als Freund (Test-Nähte).
class TestRoleSetup : public QObject {
    Q_OBJECT

    QTemporaryDir m_dir;

    struct Rig {
        QTemporaryDir dir;
        SessionModel sessions;
        WindowModel windows;
        HierarchyStore store;
        RoleSetup setup;
        QQmlEngine engine;
        std::unique_ptr<QObject> obj;
        QQuickWindow *win = nullptr;
        QObject *dlg = nullptr;

        explicit Rig(const QString &importPath)
            : store(dir.filePath(QStringLiteral("h.json")), dir.filePath(QStringLiteral("a.jsonl")))
        {
            store.setSaveDelayMs(0);
            store.load();
            setup.m_storeForTest = &store;
            setup.setWindows(&windows);
            setup.m_envForTest = fakeEnv;
            setup.m_createForTest = [this](const QString &, const QString &) { return serial(); };
            setup.m_refreshDelayMs = 0;
            setup.m_infosForTest = [this] {
                QList<proposal::SessionInfo> out;
                for (Session *s : sessions.sessions()) {
                    const Window *w = windows.windowById(s->windowId());
                    out << proposal::SessionInfo{s->uid(), dirs.value(s->uid()), w ? w->group() : QString()};
                }
                return out;
            };
            setup.setSessions(&sessions);
            engine.addImportPath(importPath);
            engine.rootContext()->setContextProperty(QStringLiteral("realSetup"), &setup);
        }
        QHash<QString, QString> dirs;
        int serial()
        {
            const int row = sessions.createSerialSession(QStringLiteral("qtmux-test-kein-port"), 9600);
            auto *s = static_cast<Session *>(sessions.sessionAt(row));
            s->attachBackend(new CaptureBackend, Session::Type::Shell, 80, 24);
            s->start(80, 24);
            return row;
        }
        void addWindowFor(Session *s, const QString &group = {})
        {
            const int wrow = windows.createWindow();
            if (!group.isEmpty()) windows.setWindowGroup(wrow, group);
            s->setWindowId(static_cast<Window *>(windows.windowAt(wrow))->id());
        }
        QString add(int n, const QString &dir, const QString &group = {})
        {
            sessions.setNextSessionUid(uidOf(n));
            auto *s = static_cast<Session *>(sessions.sessionAt(serial()));
            dirs.insert(uidOf(n), dir);
            addWindowFor(s, group);
            return uidOf(n);
        }
        void close(const QString &uid)
        {
            for (int r = 0; r < sessions.count(); ++r)
                if (static_cast<Session *>(sessions.sessionAt(r))->uid() == uid) { sessions.closeSession(r); return; }
        }
        bool open(const QByteArray &type)
        {
            QQmlComponent comp(&engine);
            comp.setData("import QtQuick\nimport QtQuick.Controls.Basic\nimport QTmux\n"
                         "Window { width: 800; height: 700; visible: true\n  property alias dlg: d\n  "
                         + type + " { id: d; setup: realSetup }\n}\n",
                         QUrl::fromLocalFile(QDir(engine.importPathList().first()).filePath(QStringLiteral("probe.qml"))));
            obj.reset(comp.create());
            if (!obj) { qWarning().noquote() << comp.errorString(); return false; }
            win = qobject_cast<QQuickWindow *>(obj.get());
            dlg = obj->property("dlg").value<QObject *>();
            return QTest::qWaitForWindowExposed(win);
        }
    };

    static void collect(QQuickItem *it, const QString &name, QList<QQuickItem *> &out)
    {
        if (!it) return;
        if (it->objectName() == name) out << it;
        for (QQuickItem *c : it->childItems()) collect(c, name, out);
    }
    static QList<QQuickItem *> all(QObject *dlg, const char *name)
    {
        QList<QQuickItem *> out;
        collect(dlg->property("contentItem").value<QQuickItem *>(), QString::fromLatin1(name), out);
        return out;
    }
    static QString textOf(QObject *dlg, const char *name)
    {
        const auto l = all(dlg, name);
        return l.isEmpty() ? QString() : l.first()->property("text").toString();
    }
    /// Klick mit Treffertest: Die Maus drückt an der Stelle des Items, nicht das Signal. Erst wenn
    /// die Lage ruht (vor dem ersten Layout-Lauf liegen alle Knöpfe übereinander, und der Klick
    /// träfe den obersten) und an der Stelle wirklich dieses Item liegt.
    static bool press(QQuickWindow *w, QQuickItem *it)
    {
        if (!it || !dialogsSettled(w) || !it->isVisible() || !it->isEnabled()) return false;
        const auto at = [it] { return it->mapRectToScene(QRectF(0, 0, it->width(), it->height())); };
        QRectF last;
        int calm = 0;
        for (int i = 0; i < 100 && calm < 3; ++i) {
            const QRectF now = at();
            calm = now == last && !now.isEmpty() ? calm + 1 : 0;
            last = now;
            QTest::qWait(20);
        }
        if (calm < 3) return false;
        const QPointF p = last.center();
        for (QQuickItem *s : it->parentItem()->childItems())
            if (s != it && s->inherits("QQuickAbstractButton") && s->isVisible() && s->contains(s->mapFromScene(p))) return false;
        QTest::mouseClick(w, Qt::LeftButton, {}, p.toPoint());
        return true;
    }

    /// Zeile einer Liste, deren Text `part` enthält.
    static QQuickItem *check(QObject *dlg, const char *list, const QString &part)
    {
        for (QQuickItem *c : all(dlg, list))
            if (c->property("text").toString().contains(part)) return c;
        return nullptr;
    }

private slots:
    void initTestCase()
    {
        qtmux_test::applyWideFontIfAsked();
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_dir.path());
        QCoreApplication::setOrganizationName(QStringLiteral("qtmux-test"));
        QCoreApplication::setApplicationName(QStringLiteral("rolesetupqml"));
        QVERIFY(QDir(m_dir.path()).mkpath(QStringLiteral("QTmux")));
        QByteArray qmldir = "module QTmux\nsingleton Theme 1.0 Theme.qml\nUpdateIcon 1.0 UpdateIcon.qml\n";
        for (const char *f : {"qml/Ui/AppDialog.qml", "qml/Ui/UpdateButton.qml", "qml/Ui/DialogField.qml",
                              "qml/Ui/DialogCheck.qml", "qml/Ui/DialogFocusGuard.qml", "qml/Ui/DialogBody.qml",
                              "qml/Ui/AppComboBox.qml", "qml/Ui/AppPopupBg.qml", "qml/Ui/NoticeBox.qml", "qml/Ui/FirstSetupNote.qml",
                              "qml/dialogs/ProjectCreateDialog.qml", "qml/dialogs/RoleSetDialog.qml"}) {
            const QFileInfo fi(QStringLiteral(QTMUX_SOURCE_DIR "/") + QLatin1String(f));
            QVERIFY2(QFile::copy(fi.filePath(), m_dir.filePath(QStringLiteral("QTmux/") + fi.fileName())), f);
            qmldir += fi.completeBaseName().toUtf8() + " 1.0 " + fi.fileName().toUtf8() + "\n";
        }
        const auto write = [this](const char *name, const QByteArray &b) {
            QFile f(m_dir.filePath(QStringLiteral("QTmux/") + QLatin1String(name)));
            return f.open(QIODevice::WriteOnly) && f.write(b) == b.size();
        };
        QVERIFY(write("qmldir", qmldir));
        QVERIFY(write("UpdateIcon.qml", "import QtQuick\nItem { property string name; property color color; property int size: 20 }\n"));
        QByteArray theme = "pragma Singleton\nimport QtQuick\nQtObject {\n";
        theme += "  property bool dark: false\n";
        for (const char *c : {"accent", "accentText", "bgElevated", "bgMain", "border", "danger", "muted",
                              "sidebarHover", "sidebarSelected", "textBright", "textDim", "warn"})
            theme += QByteArray("  property color ") + c + ": \"#336699\"\n";
        QVERIFY(write("Theme.qml", theme + "}\n"));
        qmlRegisterType<RoleRights>("QTmux", 1, 0, "RoleRights");
    }
    void init()
    {
        QSettings().clear();
        QTest::failOnWarning(QRegularExpression(QStringLiteral("ReferenceError|TypeError|Unable to assign|"
                                                               "is not defined|Cannot read property")));
    }

    /// QTMUX-213: Projekt und Rollensatz sagen vor dem Anlegen, dass mit dem ersten Aufbau „durchsetzen“
    /// gilt und wo man es ändert, oben und ohne Rollen zu sehen. Sonst steht nichts da. Beim Rollensatz
    /// bleibt der Hinweis stehen, bis das Ergebnis da ist, obwohl es den Aufbau dann schon gibt.
    void theFirstSetupSaysThatRightsAreEnforced()
    {
        HierarchyStore *const before = HierarchyStore::instance();
        const auto cleanup = qScopeGuard([before] { HierarchyStore::setInstance(before); });
        for (const QByteArray type : {"ProjectCreateDialog", "RoleSetDialog"}) {
            for (const bool chosen : {false, true}) {
                QSettings().clear();
                if (chosen) QSettings().setValue(QLatin1String(roleaudit::kSettingKey), QStringLiteral("log"));
                Rig rig(m_dir.path());
                rig.store.setSwitchableForTest(true);
                rig.store.reloadSettings();
                HierarchyStore::setInstance(&rig.store);
                rig.add(1, QStringLiteral("/w/alpha"));
                QVERIFY(rig.open(type));
                rig.setup.refreshProposals();
                const bool set = type == "RoleSetDialog";
                if (set) QVERIFY(QMetaObject::invokeMethod(rig.dlg, "start", Q_ARG(QVariant, QStringLiteral("/w/alpha"))));
                else QVERIFY(QMetaObject::invokeMethod(rig.dlg, "start", Q_ARG(QVariant, false)));
                QTRY_VERIFY(rig.dlg->property("opened").toBool());
                QVERIFY(dialogsSettled(rig.win));
                const auto notes = all(rig.dlg, "firstSetupNote");
                QCOMPARE(notes.size(), 1);
                QQuickItem *note = notes.first();
                QCOMPARE(note->isVisible(), !chosen);
                if (!chosen) {
                    const QString text = note->property("title").toString() + note->property("text").toString();
                    QVERIFY2(text.contains(QStringLiteral("durchgesetzt")) && text.contains(QStringLiteral("„Rechte der Rollen“")), qPrintable(text));
                    // Ganz im Bild, ohne zu rollen.
                    const QRectF box = note->mapRectToScene(QRectF(0, 0, note->width(), note->height()));
                    for (QQuickItem *p = note->parentItem(); p; p = p->parentItem())
                        if (p->clip()) QVERIFY(p->mapRectToScene(QRectF(0, 0, p->width(), p->height())).contains(box));
                }
                if (!set) {
                    QVERIFY(QMetaObject::invokeMethod(rig.dlg, "createProject"));
                    QCOMPARE(rig.store.hierarchy().projects().size(), 1);
                } else {
                    QVERIFY(QMetaObject::invokeMethod(rig.dlg, "execute"));
                    QVERIFY(rig.dlg->property("busy").toBool());
                    QCOMPARE(rig.store.hierarchy().projects().size(), 1);
                    QVERIFY(!rig.store.enforcesFirstSetup());
                    QCOMPARE(note->isVisible(), !chosen);
                }
                QCOMPARE(rig.store.checkMode(), chosen ? roleaudit::Mode::Log : roleaudit::Mode::Enforce);
            }
        }
    }

    /// Q2/S2: Eine Sitzung, die nach dem Öffnen dazukommt, übernimmt der Dialog nicht ungefragt.
    /// Das erste Enter hält an, nennt sie und zeigt sie ohne Häkchen; das zweite legt an, ohne sie.
    void whatWasAddedIsNamedAndNotTaken()
    {
        for (const bool tick : {false, true}) {
            Rig rig(m_dir.path());
            const QString a = rig.add(1, QStringLiteral("/w/alpha"));
            QVERIFY(rig.open("ProjectCreateDialog"));
            NEEDS_ACTIVE_WINDOW(rig.win);
            rig.setup.refreshProposals();
            QVERIFY(QMetaObject::invokeMethod(rig.dlg, "start", Q_ARG(QVariant, false)));
            QTRY_VERIFY(rig.dlg->property("opened").toBool());
            QTRY_COMPARE(all(rig.dlg, "sessionCheck").size(), 1);
            const QString late = rig.add(2, QStringLiteral("/w/alpha"));
            static_cast<Session *>(rig.sessions.sessionAt(1))->setTitle(QStringLiteral("Spätere"));
            QVERIFY(dialogsSettled(rig.win));
            // Gehalten: Die Wiederholungen legen das Projekt nicht mit dem neuen, ungelesenen Stand an, auch
            // nicht nach der Sperrzeit.
            const auto hold = [&](bool repeat) { qt_handleKeyEvent(rig.win, QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier, QStringLiteral("\r"), repeat); };
            hold(false);
            for (int i = 0; i < 5; ++i) hold(true);
            QVERIFY(dialogsSettled(rig.win));
            for (int i = 0; i < 5; ++i) hold(true);
            QTest::keyRelease(rig.win, Qt::Key_Return);
            QTRY_VERIFY(!textOf(rig.dlg, "errorText").isEmpty());
            const QString said = textOf(rig.dlg, "errorText");
            QVERIFY2(said.contains(QStringLiteral("1 Sitzung")) && said.contains(QStringLiteral("Spätere")), qPrintable(said));
            QVERIFY2(!said.contains(QStringLiteral("Nicht mehr dabei")) && !said.contains(late), qPrintable(said));
            QVERIFY(rig.store.hierarchy().projects().isEmpty());
            QTRY_COMPARE(all(rig.dlg, "sessionCheck").size(), 2);
            QQuickItem *row = check(rig.dlg, "sessionCheck", QStringLiteral("Spätere"));
            QVERIFY(row && !row->property("checked").toBool());
            if (tick) QVERIFY(press(rig.win, row));        // jetzt gesehen und bewusst dazugenommen
            QVERIFY(press(rig.win, all(rig.dlg, "createButton").value(0)));
            QTRY_VERIFY(!rig.dlg->property("visible").toBool());
            const auto &h = rig.store.hierarchy();
            QCOMPARE(h.projects().size(), 1);
            QCOMPARE(h.projects().first().dirs.size(), 2);
            QVERIFY(h.membershipOf(a));
            QCOMPARE(h.membershipOf(late).has_value(), tick);
        }
    }

    /// S2: Dasselbe für ein Verzeichnis (ein neuer Worktree).
    void anAddedDirectoryIsNamedAndNotTaken()
    {
        Rig rig(m_dir.path());
        bool more = false;
        rig.setup.m_envForTest = [&more] {
            roleset::Environment e = fakeEnv();
            const auto base = e.git.workTrees;
            e.git.workTrees = [base, &more](const gitrepo::Location &l) {
                auto out = base(l);
                if (more) out.trees.append({QStringLiteral("/w/alpha-neu"), gitrepo::TreeKind::Linked, true});
                return out;
            };
            return e;
        };
        rig.add(1, QStringLiteral("/w/alpha"));
        QVERIFY(rig.open("ProjectCreateDialog"));
        rig.setup.refreshProposals();
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "start", Q_ARG(QVariant, false)));
        QTRY_COMPARE(all(rig.dlg, "dirCheck").size(), 2);
        more = true;
        QVERIFY(press(rig.win, all(rig.dlg, "createButton").value(0)));
        QTRY_VERIFY(textOf(rig.dlg, "errorText").contains(QStringLiteral("1 Verzeichnis (/w/alpha-neu)")));
        QVERIFY(rig.store.hierarchy().projects().isEmpty());
        QTRY_COMPARE(all(rig.dlg, "dirCheck").size(), 3);
        QVERIFY(!check(rig.dlg, "dirCheck", QStringLiteral("alpha-neu"))->property("checked").toBool());
        QVERIFY(press(rig.win, all(rig.dlg, "createButton").value(0)));
        QTRY_VERIFY(!rig.dlg->property("visible").toBool());
        QCOMPARE(rig.store.hierarchy().projects().first().dirs.size(), 2);
    }

    /// Eine leere Liste heißt „nichts“, nie „alles“.
    void emptyListMeansNothing()
    {
        Rig rig(m_dir.path());
        const QString a = rig.add(1, QStringLiteral("/w/alpha"));
        QVERIFY(rig.open("ProjectCreateDialog"));
        rig.setup.refreshProposals();
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "start", Q_ARG(QVariant, false)));
        QTRY_VERIFY(rig.dlg->property("opened").toBool());
        QTRY_COMPARE(all(rig.dlg, "dirCheck").size(), 2);
        QTRY_COMPARE(all(rig.dlg, "sessionCheck").size(), 1);
        for (QQuickItem *c : all(rig.dlg, "dirCheck")) QVERIFY(press(rig.win, c));
        QVERIFY(press(rig.win, all(rig.dlg, "sessionCheck").value(0)));
        QVERIFY(press(rig.win, all(rig.dlg, "createButton").value(0)));
        QTRY_VERIFY(!rig.dlg->property("visible").toBool());
        QCOMPARE(rig.store.hierarchy().projects().size(), 1);
        QVERIFY(rig.store.hierarchy().projects().first().dirs.isEmpty());
        QVERIFY(!rig.store.hierarchy().membershipOf(a));
    }

    /// Q2/Q9: Eine angehakte Sitzung endete inzwischen. Nichts wird angelegt; der Dialog nennt sie
    /// mit Titel, nie mit ihrer Kennung, und zeigt den neuen Stand. Danach geht es.
    void goneSessionIsNamedAndNothingIsCreated()
    {
        Rig rig(m_dir.path());
        const QString a = rig.add(1, QStringLiteral("/w/alpha"));
        const QString b = rig.add(2, QStringLiteral("/w/alpha"));
        static_cast<Session *>(rig.sessions.sessionAt(1))->setTitle(QStringLiteral("Zweite"));
        QVERIFY(rig.open("ProjectCreateDialog"));
        rig.setup.refreshProposals();
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "start", Q_ARG(QVariant, false)));
        QTRY_COMPARE(all(rig.dlg, "sessionCheck").size(), 2);
        rig.close(b);
        QVERIFY(press(rig.win, all(rig.dlg, "createButton").value(0)));
        QTRY_VERIFY(!textOf(rig.dlg, "errorText").isEmpty());
        QVERIFY2(textOf(rig.dlg, "errorText").contains(QStringLiteral("Zweite")), qPrintable(textOf(rig.dlg, "errorText")));
        QVERIFY(!textOf(rig.dlg, "errorText").contains(b));
        QVERIFY(rig.store.hierarchy().projects().isEmpty());
        QTRY_COMPARE(all(rig.dlg, "sessionCheck").size(), 1);
        QVERIFY(press(rig.win, all(rig.dlg, "createButton").value(0)));
        QTRY_VERIFY(!rig.dlg->property("visible").toBool());
        QVERIFY(rig.store.hierarchy().membershipOf(a));
    }

    /// Q9: Die Gruppe heißt inzwischen anders. „Nicht mehr vorschlagen“ und „Später“ merken sich
    /// keinen toten Schlüssel; der Dialog lädt neu und sagt es.
    void renamedGroupLeavesNoDeadKey()
    {
        Rig rig(m_dir.path());
        rig.add(1, QStringLiteral("/w/alpha"), QStringLiteral("Alt"));
        QVERIFY(rig.open("ProjectCreateDialog"));
        NEEDS_ACTIVE_WINDOW(rig.win);
        for (const char *button : {"neverButton", "laterButton", "createButton"}) {
            rig.windows.renameGroup(rig.windows.groups().first(), QStringLiteral("Alt"));
            rig.setup.refreshProposals();
            QVERIFY(QMetaObject::invokeMethod(rig.dlg, "start", Q_ARG(QVariant, false)));
            QTRY_VERIFY(rig.dlg->property("opened").toBool());
            QVERIFY(textOf(rig.dlg, "sourceText").contains(QStringLiteral("Alt")));
            rig.windows.renameGroup(QStringLiteral("Alt"), QStringLiteral("Neu"));
            QVERIFY2(press(rig.win, all(rig.dlg, button).value(0)), button);
            QTRY_VERIFY2(textOf(rig.dlg, "sourceText").contains(QStringLiteral("Neu")), button);
            QVERIFY(!textOf(rig.dlg, "errorText").isEmpty());
            QVERIFY(rig.dlg->property("visible").toBool());
            QVERIFY(rig.setup.rejectedProposals().isEmpty());
            QVERIFY(rig.store.hierarchy().projects().isEmpty());
            QTest::keyClick(rig.win, Qt::Key_Escape);
            QTRY_VERIFY(!rig.dlg->property("visible").toBool());
        }
        // „Später“ hat nichts Totes gemerkt: Der umbenannte Vorschlag ist noch da.
        rig.setup.refreshProposals();
        QVERIFY(rig.setup.hasProposals());
    }

    /// S6: „Anderes Verzeichnis …“ für eine Wurzel, die der Kern schon vorschlägt (gleicher
    /// Schlüssel), mit einer Sitzung, die er seit dem letzten Zählen nicht kennt.
    void otherDirectoryWithTheKeyOfAKnownProposal()
    {
        Rig rig(m_dir.path());
        const QString a = rig.add(1, QStringLiteral("/w/alpha"));
        rig.setup.refreshProposals();
        QCOMPARE(rig.setup.proposals().size(), 1);
        rig.setup.m_refreshDelayMs = 600000;          // ab jetzt zählt er nicht von selbst
        QCoreApplication::processEvents();
        const QString b = rig.add(2, QStringLiteral("/w/alpha"));
        QVERIFY(rig.open("ProjectCreateDialog"));
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "start", Q_ARG(QVariant, true)));
        QTRY_VERIFY(rig.dlg->property("opened").toBool());
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "useDirectory", Q_ARG(QVariant, QStringLiteral("/w/alpha"))));
        QTRY_COMPARE(all(rig.dlg, "sessionCheck").size(), 2);
        QVERIFY(press(rig.win, all(rig.dlg, "createButton").value(0)));
        QTRY_VERIFY2(!rig.dlg->property("visible").toBool(), qPrintable(textOf(rig.dlg, "errorText")));
        QVERIFY(rig.store.hierarchy().membershipOf(a) && rig.store.hierarchy().membershipOf(b));
    }

    /// Q10: Ein Verzeichnis ohne Git-Projekt, auf Anfrage: lesbar, ohne „Nicht mehr vorschlagen“.
    void directoryWithoutGit()
    {
        Rig rig(m_dir.path());
        QVERIFY(rig.open("ProjectCreateDialog"));
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "start", Q_ARG(QVariant, true)));
        QTRY_VERIFY(rig.dlg->property("opened").toBool());
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "useDirectory", Q_ARG(QVariant, QStringLiteral("/w/notizen"))));
        QTRY_VERIFY(textOf(rig.dlg, "sourceText").contains(QStringLiteral("/w/notizen")));
        QVERIFY(!textOf(rig.dlg, "sourceText").contains(QStringLiteral("erkannt")));
        QVERIFY(!all(rig.dlg, "neverButton").value(0)->isVisible());
        QCOMPARE(textOf(rig.dlg, "laterButton"), QStringLiteral("Abbrechen"));
        QTRY_VERIFY(textOf(rig.dlg, "dirCheck").endsWith(QStringLiteral("Verzeichnis")));
        QVERIFY(press(rig.win, all(rig.dlg, "createButton").value(0)));
        QTRY_VERIFY(!rig.dlg->property("visible").toBool());
        QCOMPARE(rig.store.hierarchy().projects().first().name, QStringLiteral("notizen"));
    }

    /// Rollensatz bis zum Ergebnis des Kerns: Fenster entstehen nach der Rückkehr, der Dialog
    /// schließt erst danach. Ein zweiter Start beim Warten ändert nichts (Q4).
    void roleSetWaitsForTheRealResult()
    {
        Rig rig(m_dir.path());
        QVERIFY(rig.open("RoleSetDialog"));
        QSignalSpy created(rig.dlg, SIGNAL(roleSetCreated(QString,int)));
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "start", Q_ARG(QVariant, QStringLiteral("/w/alpha"))));
        QTRY_VERIFY(rig.dlg->property("opened").toBool());
        QVERIFY(press(rig.win, all(rig.dlg, "runButton").value(0)));
        QTRY_VERIFY(rig.dlg->property("busy").toBool());
        QCOMPARE(rig.sessions.count(), 3);
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "start", Q_ARG(QVariant, QStringLiteral("/w/anders"))));
        QVERIFY(rig.dlg->property("busy").toBool());
        QCOMPARE(rig.dlg->property("dir").toString(), QStringLiteral("/w/alpha"));
        for (Session *s : rig.sessions.sessions()) rig.addWindowFor(s);
        QTRY_COMPARE(created.count(), 1);
        QCOMPARE(created.first(), (QVariantList{QStringLiteral("alpha"), 3}));
        QTRY_VERIFY(!rig.dlg->property("visible").toBool());
    }

    /// QTMUX-209: Der Plan nennt die Ausgangssitzung, ein anderes Verzeichnis entscheidet neu, ihr Titel sperrt
    /// nichts, und angelegt wird mit der beim Öffnen gemerkten.
    void roleSetNamesTheSessionItStartsFrom()
    {
        Rig rig(m_dir.path());
        const QString uid = rig.add(1, QStringLiteral("/w/alpha/src"));
        rig.add(2, QStringLiteral("/w/alpha"));
        Session *self = rig.sessions.sessions().first();
        self->setTitle(QStringLiteral("Werkbank"));
        QVERIFY(rig.open("RoleSetDialog"));
        QSignalSpy created(rig.dlg, SIGNAL(roleSetCreated(QString,int)));
        const auto seen = [&] { const auto l = all(rig.dlg, "originText"); return !l.isEmpty() && l.first()->isVisible() ? l.first()->property("text").toString() : QString(); };
        const auto start = [&](const QVariant &from) {
            QVERIFY(QMetaObject::invokeMethod(rig.dlg, "startFrom", Q_ARG(QVariant, QStringLiteral("/w/alpha")), Q_ARG(QVariant, from)));
            QTRY_VERIFY(rig.dlg->property("opened").toBool());
        };
        start(QString());                       // vom Projektkopf: keine
        QCOMPARE(seen(), QString());
        QMetaObject::invokeMethod(rig.dlg, "close");
        QTRY_VERIFY(!rig.dlg->property("visible").toBool());
        start(uid);
        const QString label = QStringLiteral("„Werkbank“ (#%1) ").arg(self->id());
        QCOMPARE(seen(), label + QStringLiteral("kommt ohne Rolle in das Projekt. Der Coordinator darf die Sitzung dann lesen, bedienen und schließen."));
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "setDirectory", Q_ARG(QVariant, QStringLiteral("/w/beta"))));
        QCOMPARE(seen(), label + QStringLiteral("kommt nicht mit: Die Sitzung arbeitet in keinem Verzeichnis dieses Projekts."));
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "setDirectory", Q_ARG(QVariant, QStringLiteral("/w/alpha"))));
        QVERIFY(seen().contains(QStringLiteral("kommt ohne Rolle")));
        QVERIFY(dialogsSettled(rig.win));
        self->setTitle(QStringLiteral("⠂ Werkbank"));
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "replan", Q_ARG(QVariant, false)));
        QVERIFY(!rig.dlg->property("settling").toBool());
        QVERIFY(press(rig.win, all(rig.dlg, "runButton").value(0)));
        QTRY_COMPARE(rig.sessions.count(), 5);
        for (Session *s : rig.sessions.sessions()) if (s->windowId() < 0) rig.addWindowFor(s);
        QTRY_COMPARE(created.count(), 1);
        QCOMPARE(created.first(), (QVariantList{QStringLiteral("alpha"), 3}));      // sie zählt nicht als angelegt
        QCOMPARE(rig.store.hierarchy().membershipOf(uid)->role, hierarchy::Role::None);
        QVERIFY(!rig.store.hierarchy().membershipOf(uidOf(2)));
    }

    /// Dasselbe auf Englisch, vor dem Anlegen: Der Satz nennt, was der Coordinator danach darf.
    void roleSetNamesTheSessionItStartsFromInEnglish()
    {
        QTranslator en;
        QVERIFY(en.load(QStringLiteral(QTMUX_EN_QM)) && QCoreApplication::installTranslator(&en));
        const auto back = qScopeGuard([&] { QCoreApplication::removeTranslator(&en); });
        Rig rig(m_dir.path());
        const QString uid = rig.add(1, QStringLiteral("/w/alpha"));
        QVERIFY(rig.open("RoleSetDialog"));
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "startFrom", Q_ARG(QVariant, QStringLiteral("/w/alpha")), Q_ARG(QVariant, uid)));
        QTRY_VERIFY(rig.dlg->property("opened").toBool());
        QQuickItem *line = all(rig.dlg, "originText").value(0);
        QVERIFY(line && line->isVisible());
        const QString text = line->property("text").toString();
        QVERIFY2(text.endsWith(QStringLiteral(" joins the project without a role. The coordinator may then read, operate and close the session.")), qPrintable(text));
        QCOMPARE(rig.sessions.count(), 1);
    }

    /// Start aus dem Dock: QTmux findet den Agenten im eigenen PATH nicht, die Shell der Sitzung vielleicht schon.
    /// Der Dialog weist darauf hin und legt an. Mehr als „angelegt“ behauptet er nicht: Findet auch die Shell
    /// nichts, bleiben die Sitzungen mit ihrer Rolle stehen (dass dann kein Agent gilt: tst_agentpresence).
    void agentOutsideOwnPathIsOnlyAHint()
    {
        Rig rig(m_dir.path());
        rig.setup.m_envForTest = [] {
            roleset::Environment e = fakeEnv();
            e.isInstalled = [](const QString &) { return false; };
            return e;
        };
        QVERIFY(rig.open("RoleSetDialog"));
        QSignalSpy created(rig.dlg, SIGNAL(roleSetCreated(QString,int)));
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "start", Q_ARG(QVariant, QStringLiteral("/w/alpha"))));
        QTRY_VERIFY(rig.dlg->property("opened").toBool());
        QTRY_COMPARE(all(rig.dlg, "slotNote").size(), 3);   // die Liste baut ihre Zeilen nach und nach
        const auto notes = all(rig.dlg, "slotNote");
        for (QQuickItem *n : notes) {
            const QString text = n->property("text").toString();
            QVERIFY2(n->isVisible() && text.startsWith(QStringLiteral("QTmux findet „claude“ nicht selbst.")), qPrintable(text));
        }
        QVERIFY(press(rig.win, all(rig.dlg, "runButton").value(0)));
        QTRY_COMPARE(rig.sessions.count(), 3);
        for (Session *s : rig.sessions.sessions()) rig.addWindowFor(s);
        QTRY_COMPARE(created.count(), 1);
        QCOMPARE(created.first(), (QVariantList{QStringLiteral("alpha"), 3}));
        for (Session *s : rig.sessions.sessions()) {
            const auto m = rig.store.hierarchy().membershipOf(s->uid());
            QVERIFY(m && m->role != hierarchy::Role::None);
            QVERIFY(s->agentId().isEmpty());
        }
    }

    /// Q3/Q8: Kein Fenster kommt, der Kern nimmt zurück. Der Dialog zeigt den Satz des Kerns, bleibt
    /// offen, und getippter Name und Kürzel stehen noch da.
    void roleSetRollbackIsShown()
    {
        Rig rig(m_dir.path());
        rig.setup.m_placementTimeoutMs = 50;
        QVERIFY(rig.open("RoleSetDialog"));
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "start", Q_ARG(QVariant, QStringLiteral("/w/alpha"))));
        QTRY_VERIFY(rig.dlg->property("opened").toBool());
        all(rig.dlg, "nameField").value(0)->setProperty("text", QStringLiteral("Mein Name"));
        all(rig.dlg, "shortField").value(0)->setProperty("text", QStringLiteral("MN"));
        QSignalSpy placed(&rig.setup, &RoleSetup::roleSetPlaced);
        QVERIFY(press(rig.win, all(rig.dlg, "runButton").value(0)));
        QTRY_COMPARE(placed.count(), 1);
        const QVariantMap r = placed.first().first().toMap();
        QVERIFY(!r.value("ok").toBool());
        QTRY_VERIFY(!rig.dlg->property("busy").toBool());
        QVERIFY(rig.dlg->property("visible").toBool());
        QVERIFY(!r.value("error").toString().isEmpty());
        QCOMPARE(textOf(rig.dlg, "errorText"), r.value("error").toString());
        QCOMPARE(textOf(rig.dlg, "errorText").count(QStringLiteral("Der Rollensatz wurde zurückgenommen.")), 1);
        QCOMPARE(rig.sessions.count(), 0);
        QVERIFY(rig.store.hierarchy().projects().isEmpty());
        QCOMPARE(textOf(rig.dlg, "nameField"), QStringLiteral("Mein Name"));
        QCOMPARE(textOf(rig.dlg, "shortField"), QStringLiteral("MN"));
    }

    /// S4: Scheitert der Lauf MITTEN IM ANLEGEN, steht im Dialog dieselbe Auskunft wie nach dem
    /// Zeitablauf: was zurückgenommen wurde bzw. was bleibt, mit Namen, ohne Kennung und ohne
    /// Sitzungsnummer, in beiden Sprachen.
    void failureHalfWayTellsTheSame_data()
    {
        QTest::addColumn<bool>("english");
        QTest::addColumn<bool>("stuck");
        QTest::newRow("deutsch, alles zurück") << false << false;
        QTest::newRow("deutsch, eine bleibt") << false << true;
        QTest::newRow("englisch, alles zurück") << true << false;
        QTest::newRow("englisch, eine bleibt") << true << true;
    }
    void failureHalfWayTellsTheSame()
    {
        QFETCH(bool, english);
        QFETCH(bool, stuck);
        QTranslator en;
        if (english) {
            QVERIFY(en.load(QStringLiteral(QTMUX_EN_QM)));
            QCoreApplication::installTranslator(&en);
        }
        const auto done = qScopeGuard([&] { QCoreApplication::removeTranslator(&en); });
        while (Session().id() < 7000) {}     // Nummern, die in keinem Satz zufällig vorkommen
        Rig rig(m_dir.path());
        int creates = 0;
        QStringList secret;
        rig.setup.m_createForTest = [&](const QString &, const QString &) {
            if (++creates == 3) return -1;   // die dritte Sitzung lässt sich nicht anlegen
            const int row = rig.serial();
            auto *s = static_cast<Session *>(rig.sessions.sessionAt(row));
            secret << s->uid() << QString::number(s->id());
            return row;
        };
        // Die erste Sitzung lässt sich nie schließen, auch beim zweiten Anlauf nicht.
        if (stuck) rig.setup.m_closeForTest = [&](int row) {
            if (static_cast<Session *>(rig.sessions.sessionAt(row))->uid() != secret.value(0)) rig.sessions.closeSession(row);
        };
        QVERIFY(rig.open("RoleSetDialog"));
        QSignalSpy placed(&rig.setup, &RoleSetup::roleSetPlaced);
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "start", Q_ARG(QVariant, QStringLiteral("/w/alpha"))));
        QTRY_VERIFY(rig.dlg->property("opened").toBool());
        QVERIFY(press(rig.win, all(rig.dlg, "runButton").value(0)));
        QTRY_VERIFY(!textOf(rig.dlg, "errorText").isEmpty());
        QCOMPARE(placed.count(), 0);                       // nicht der Weg über das Warten
        QVERIFY(!rig.dlg->property("busy").toBool());
        QVERIFY(rig.dlg->property("visible").toBool());
        const QString said = textOf(rig.dlg, "errorText");
        const char *want = stuck ? (english ? "Coordinator" : "Es bleiben: Sitzung „AL Coordinator“")
                                 : (english ? "The role set was taken back." : "Der Rollensatz wurde zurückgenommen.");
        QVERIFY2(said.count(QString::fromUtf8(want)) == 1, qPrintable(said));   // gesagt, aber nicht doppelt
        if (english) QVERIFY2(!said.contains(QStringLiteral("Rollensatz")) && !said.contains(QStringLiteral("Sitzung")), qPrintable(said));
        secret << rig.dlg->property("plan").toMap().value("fingerprint").toString();
        for (const hierarchy::Project &p : rig.store.hierarchy().projects()) secret << p.id;
        QVERIFY(secret.size() >= 5);
        for (const QString &x : std::as_const(secret)) QVERIFY2(!said.contains(x), qPrintable(said + " / " + x));
        QCOMPARE(rig.sessions.count(), stuck ? 1 : 0);
    }

    /// Netzpfad: Beim Öffnen und beim Tippen fragt ihn niemand ab, der Dialog zeigt den Satz des
    /// Kerns; geprüft wird er erst beim Anlegen, und fehlt er, entsteht nichts. Beide
    /// Schreibweisen, auf jeder Plattform.
    void networkPathIsOnlyTouchedWhenCreating()
    {
        Rig rig(m_dir.path());
        auto asked = std::make_shared<QStringList>();     // jeder Zugriff, den der Kern verlangt
        rig.setup.m_envForTest = [asked] {
            roleset::Environment e = fakeEnv();
            e.isDirectory = [asked, f = e.isDirectory](const QString &d) { *asked << d; return f(d); };
            e.git.locate = [asked, f = e.git.locate](const QString &d) { *asked << d; return f(d); };
            e.git.normalize = [asked, f = e.git.normalize](const QString &d) { *asked << d; return f(d); };
            return e;
        };
        const auto touchedServer = [asked] { return std::any_of(asked->cbegin(), asked->cend(), [](const QString &d) { return d.contains(QStringLiteral("server")); }); };
        QVERIFY(rig.open("RoleSetDialog"));
        for (const QString &net : {QStringLiteral("//server/share/projekt"), QStringLiteral("\\\\server\\share\\projekt")}) {
            asked->clear();
            QVERIFY(QMetaObject::invokeMethod(rig.dlg, "start", Q_ARG(QVariant, net)));
            QTRY_VERIFY(rig.dlg->property("opened").toBool());
            const QVariantMap plan = rig.dlg->property("plan").toMap();
            QVERIFY(plan.value("dirUnchecked").toBool());
            QCOMPARE(textOf(rig.dlg, "dirNote"), plan.value("dirNote").toString());
            QCOMPARE(textOf(rig.dlg, "dirNote"), QStringLiteral("Netzpfad, wird erst beim Anlegen geprüft."));
            QVERIFY(all(rig.dlg, "dirNote").value(0)->isVisible());
            QVERIFY2(!touchedServer(), qPrintable(asked->join(' ')));
            // Ein gewöhnlicher Pfad wird beim Tippen geprüft (Positivkontrolle) und trägt keinen Vorbehalt.
            QQuickItem *field = all(rig.dlg, "dirField").value(0);
            const auto type = [field](const QString &t) { field->setProperty("text", t); return QMetaObject::invokeMethod(field, "textEdited"); };
            QVERIFY(type(QStringLiteral("/w/alpha")));
            QTRY_VERIFY(asked->contains(QStringLiteral("/w/alpha")));
            QTRY_VERIFY(!all(rig.dlg, "dirNote").value(0)->isVisible());
            QVERIFY(type(net));
            QTRY_VERIFY(all(rig.dlg, "dirNote").value(0)->isVisible());
            QVERIFY2(!touchedServer(), qPrintable(asked->join(' ')));
            // Anlegen: jetzt wird geprüft; den Server gibt es nicht.
            QVERIFY(press(rig.win, all(rig.dlg, "runButton").value(0)));
            QTRY_COMPARE(textOf(rig.dlg, "errorText"), QStringLiteral("Dieses Verzeichnis gibt es nicht."));
            QVERIFY(touchedServer());
            QCOMPARE(rig.sessions.count(), 0);
            QVERIFY(rig.store.hierarchy().projects().isEmpty());
            QVERIFY(QMetaObject::invokeMethod(rig.dlg, "close"));
            QTRY_VERIFY(!rig.dlg->property("visible").toBool());
        }
    }

    /// `onDisk`: Was auf der Platte gilt, wenn das Speichern scheitert, steht im Dialog, einmal und
    /// wörtlich der Satz des Kerns. "role-set": der ganze Satz liegt noch dort (Rücknahme nach dem
    /// Warten); "before": der Stand von vorher (gescheitert mitten im Anlegen, eine Sitzung bleibt).
    void failureTellsWhatIsOnDisk_data()
    {
        QTest::addColumn<QString>("onDisk");
        QTest::addColumn<QString>("sentence");
        QTest::newRow("gespeichert") << QStringLiteral("current") << QString();
        QTest::newRow("Satz noch da") << QStringLiteral("role-set") << QStringLiteral("nach einem Neustart kann der alte Stand wieder da sein");
        QTest::newRow("Stand von vorher") << QStringLiteral("before") << QStringLiteral("Gespeichert ist der Stand von vorher");
    }
    void failureTellsWhatIsOnDisk()
    {
        QFETCH(QString, onDisk);
        QFETCH(QString, sentence);
        Rig rig(m_dir.path());
        rig.setup.m_placementTimeoutMs = 50;
        const auto full = [](const QString &, const QByteArray &, QString *why) { if (why) *why = QStringLiteral("Platte voll"); return false; };
        int creates = 0;
        rig.setup.m_createForTest = [&](const QString &, const QString &) {
            if (onDisk == QLatin1String("before") && ++creates == 3) return -1;
            return rig.serial();
        };
        QString stuck;
        if (onDisk != QLatin1String("current"))
            rig.setup.m_closeForTest = [&](int row) {
                rig.store.setWriterForTest(full);           // ab der Rücknahme lässt sich nichts speichern
                const QString uid = static_cast<Session *>(rig.sessions.sessionAt(row))->uid();
                if (onDisk == QLatin1String("before") && stuck.isEmpty()) stuck = uid;
                if (uid != stuck) rig.sessions.closeSession(row);
            };
        QVERIFY(rig.open("RoleSetDialog"));
        // Das Ergebnis, das der Dialog bekommt: beim Warten als Signal, sonst als Antwort.
        QSignalSpy placed(&rig.setup, &RoleSetup::roleSetPlaced);
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "start", Q_ARG(QVariant, QStringLiteral("/w/alpha"))));
        QTRY_VERIFY(rig.dlg->property("opened").toBool());
        QVERIFY(press(rig.win, all(rig.dlg, "runButton").value(0)));
        QTRY_VERIFY(!textOf(rig.dlg, "errorText").isEmpty());
        const QString said = textOf(rig.dlg, "errorText");
        if (onDisk != QLatin1String("before")) {
            QCOMPARE(placed.count(), 1);
            const QVariantMap r = placed.first().first().toMap();
            QCOMPARE(r.value("onDisk").toString(), onDisk);     // der Fall ist wirklich der gemeinte
            QCOMPARE(said, r.value("error").toString());
        } else {
            QCOMPARE(placed.count(), 0);
            QCOMPARE(rig.sessions.count(), 1);
        }
        if (sentence.isEmpty()) QVERIFY2(!said.contains(QStringLiteral("speichern")), qPrintable(said));
        else QVERIFY2(said.count(sentence) == 1, qPrintable(said));
        rig.store.setWriterForTest({});
    }

    /// Q3: Lässt sich etwas nicht zurücknehmen, steht im Dialog, was bleibt, mit Namen und einmal.
    void incompleteRollbackNamesWhatRemains()
    {
        Rig rig(m_dir.path());
        rig.setup.m_placementTimeoutMs = 50;
        int closes = 0;
        rig.setup.m_closeForTest = [&](int row) { if (++closes > 1) rig.sessions.closeSession(row); };
        QVERIFY(rig.open("RoleSetDialog"));
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "start", Q_ARG(QVariant, QStringLiteral("/w/alpha"))));
        QTRY_VERIFY(rig.dlg->property("opened").toBool());
        QSignalSpy placed(&rig.setup, &RoleSetup::roleSetPlaced);
        QVERIFY(press(rig.win, all(rig.dlg, "runButton").value(0)));
        QTRY_COMPARE(placed.count(), 1);
        const QVariantMap r = placed.first().first().toMap();
        QVERIFY(!r.value("rolledBack").toBool());
        const QVariantList remaining = r.value("remaining").toList();
        QVERIFY(!remaining.isEmpty());
        QTRY_COMPARE(textOf(rig.dlg, "errorText"), r.value("error").toString());
        for (const QVariant &v : remaining) {
            const QString name = v.toMap().value("name").toString();
            QVERIFY(!name.isEmpty());
            QCOMPARE(textOf(rig.dlg, "errorText").count(name), 1);
        }
        QCOMPARE(rig.sessions.count(), 1);
    }

    /// Q3: Schließt der Mensch eine neue Sitzung, während der Dialog wartet, ist das kein
    /// Fehlschlag; gemeldet werden nur die, die es noch gibt.
    void closedByHandWhileWaiting()
    {
        Rig rig(m_dir.path());
        QVERIFY(rig.open("RoleSetDialog"));
        QSignalSpy created(rig.dlg, SIGNAL(roleSetCreated(QString,int)));
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "start", Q_ARG(QVariant, QStringLiteral("/w/alpha"))));
        QTRY_VERIFY(rig.dlg->property("opened").toBool());
        QVERIFY(press(rig.win, all(rig.dlg, "runButton").value(0)));
        QCOMPARE(rig.sessions.count(), 3);
        rig.sessions.closeSession(1);
        for (Session *s : rig.sessions.sessions()) rig.addWindowFor(s);
        QTRY_COMPARE(created.count(), 1);
        QCOMPARE(created.first(), (QVariantList{QStringLiteral("alpha"), 2}));
        QTRY_VERIFY(!rig.dlg->property("visible").toBool());
    }

    /// Familie im Rollensatz: Ohne Familien kein Feld. Mit welchen: Vorgabe „keine“, gewählt mit der
    /// Tastatur; Enter in der offenen Liste wählt nur und führt nicht aus. Namen wörtlich.
    void familyOfANewProject()
    {
        Rig rig(m_dir.path());
        QVERIFY(rig.open("RoleSetDialog"));
        NEEDS_ACTIVE_WINDOW(rig.win);
        const auto row = [&] { return all(rig.dlg, "familyRow").value(0); };
        const auto box = [&] { return all(rig.dlg, "familyBox").value(0); };
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "start", Q_ARG(QVariant, QStringLiteral("/w/alpha"))));
        QTRY_VERIFY(rig.dlg->property("opened").toBool());
        QVERIFY(!row()->isVisible());
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "close"));
        QVERIFY(rig.store.upsertFamily({QStringLiteral("F1"), QStringLiteral("<b>Mess</b>technik")}));
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "start", Q_ARG(QVariant, QStringLiteral("/w/alpha"))));
        QTRY_VERIFY(rig.dlg->property("opened").toBool());
        QVERIFY(row()->isVisible());
        QCOMPARE(box()->property("currentIndex").toInt(), 0);
        QCOMPARE(box()->property("currentText").toString(), QStringLiteral("keine"));
        QCOMPARE(box()->property("textFormat").toInt(), int(Qt::PlainText));
        QVERIFY(press(rig.win, box()));
        QObject *popup = box()->property("popup").value<QObject *>();
        QTRY_VERIFY(popup->property("opened").toBool());
        QTest::keyClick(rig.win, Qt::Key_Down);
        QTest::keyClick(rig.win, Qt::Key_Return);
        QTRY_VERIFY(!popup->property("visible").toBool());
        QCOMPARE(rig.sessions.count(), 0);                 // Enter hat nur gewählt
        QCOMPARE(rig.dlg->property("family").toString(), QStringLiteral("<b>Mess</b>technik"));
        QVERIFY(press(rig.win, all(rig.dlg, "runButton").value(0)));
        for (Session *s : rig.sessions.sessions()) rig.addWindowFor(s);
        QTRY_VERIFY(!rig.dlg->property("visible").toBool());
        QCOMPARE(rig.store.hierarchy().projects().size(), 1);
        QCOMPARE(rig.store.hierarchy().projects().first().familyId, QStringLiteral("F1"));

        // Dasselbe Verzeichnis noch einmal: Das Projekt ist da, die Familie steht nur noch da.
        rig.close(rig.sessions.sessions().last()->uid());
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "start", Q_ARG(QVariant, QStringLiteral("/w/alpha"))));
        QTRY_VERIFY(rig.dlg->property("opened").toBool());
        QVERIFY(!row()->isVisible());
        QVERIFY(all(rig.dlg, "existingFamily").value(0)->isVisible());
        QCOMPARE(textOf(rig.dlg, "existingFamily"), QStringLiteral("Familie: <b>Mess</b>technik"));
        const int before = rig.sessions.count();
        QVERIFY(press(rig.win, all(rig.dlg, "runButton").value(0)));
        QCOMPARE(rig.sessions.count(), before + 2);   // nur der Coordinator ist schon da
        QCOMPARE(rig.store.hierarchy().projects().first().familyId, QStringLiteral("F1"));
    }

    /// Offene Liste „Familie“: Enter gehört ihr, wie auch immer sie aufging. Es wählt und führt nichts aus;
    /// zugeklappt gilt es wieder dem Dialog. Qt sperrt das Kürzel des Dialogs, solange ein Popup darüber steht.
    void enterBelongsToTheOpenList_data()
    {
        QTest::addColumn<QString>("how");
        for (const char *h : {"maus", "leertaste", "ohne-fokus"}) QTest::newRow(h) << QString::fromLatin1(h);
    }
    void enterBelongsToTheOpenList()
    {
        QFETCH(QString, how);
        Rig rig(m_dir.path());
        QVERIFY(rig.store.upsertFamily({QStringLiteral("F1"), QStringLiteral("Werk")}));
        QVERIFY(rig.open("RoleSetDialog"));
        NEEDS_ACTIVE_WINDOW(rig.win);
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "start", Q_ARG(QVariant, QStringLiteral("/w/alpha"))));
        QTRY_VERIFY(rig.dlg->property("opened").toBool());
        QQuickItem *box = all(rig.dlg, "familyBox").value(0);
        QObject *popup = box->property("popup").value<QObject *>();
        QVERIFY(dialogsSettled(rig.win));
        if (how == QLatin1String("maus")) QVERIFY(press(rig.win, box));
        else if (how == QLatin1String("leertaste")) { box->forceActiveFocus(Qt::TabFocusReason); QTest::keyClick(rig.win, Qt::Key_Space); }
        else { all(rig.dlg, "nameField").value(0)->forceActiveFocus(Qt::TabFocusReason); QVERIFY(QMetaObject::invokeMethod(popup, "open")); }
        QTRY_VERIFY(popup->property("opened").toBool());
        QVERIFY(!rig.dlg->property("settling").toBool());   // sonst täte Enter schon darum nichts
        QTest::keyClick(rig.win, Qt::Key_Down);
        QTest::keyClick(rig.win, Qt::Key_Return);
        QCoreApplication::processEvents();
        QCOMPARE(rig.sessions.count(), 0);
        QVERIFY(!rig.dlg->property("busy").toBool());
        if (how != QLatin1String("ohne-fokus")) {
            QTRY_VERIFY(!popup->property("visible").toBool());
            QCOMPARE(rig.dlg->property("family").toString(), QStringLiteral("Werk"));
        } else QVERIFY(QMetaObject::invokeMethod(popup, "close"));
        QTRY_VERIFY(!popup->property("visible").toBool());
        QVERIFY(dialogsSettled(rig.win));
        QTest::keyClick(rig.win, Qt::Key_Return);   // Gegenprobe: Jetzt führt Enter aus.
        QTRY_VERIFY(rig.sessions.count() > 0);
    }

    /// Vorgabe „keine“: Das Projekt entsteht ohne Familie, auch wenn es Familien gibt und eine sogar
    /// „keine“ heißt; auch nach Wählen und Zurückwählen.
    void familyIsVoluntary()
    {
        Rig rig(m_dir.path());
        QVERIFY(rig.store.upsertFamily({QStringLiteral("F1"), QStringLiteral("keine")}));   // heißt wie die Vorgabe
        QVERIFY(rig.open("RoleSetDialog"));
        NEEDS_ACTIVE_WINDOW(rig.win);
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "start", Q_ARG(QVariant, QStringLiteral("/w/alpha"))));
        QTRY_VERIFY(rig.dlg->property("opened").toBool());
        QQuickItem *box = all(rig.dlg, "familyBox").value(0);
        QCOMPARE(box->property("currentIndex").toInt(), 0);
        QCOMPARE(rig.dlg->property("family").toString(), QString());
        QObject *popup = box->property("popup").value<QObject *>();
        for (const auto &[key, index, family] : {std::tuple(Qt::Key_Down, 1, "keine"), std::tuple(Qt::Key_Up, 0, "")}) {
            QVERIFY(press(rig.win, box));
            QTRY_VERIFY(popup->property("opened").toBool());
            QTest::keyClick(rig.win, key);
            QTest::keyClick(rig.win, Qt::Key_Return);
            QTRY_VERIFY(!popup->property("visible").toBool());
            QCOMPARE(box->property("currentIndex").toInt(), index);
            QCOMPARE(rig.dlg->property("family").toString(), QString::fromUtf8(family));
        }
        QVERIFY(press(rig.win, all(rig.dlg, "runButton").value(0)));
        QCOMPARE(rig.store.hierarchy().projects().size(), 1);
        QCOMPARE(rig.store.hierarchy().projects().first().familyId, QString());
    }

    /// Name einer Sitzung im Projektdialog: der, den die Seitenleiste zeigt. Endet die Sitzung,
    /// nennt die Meldung denselben Namen, obwohl es ihr Fenster nicht mehr gibt.
    void sessionNamesAreThoseOfTheSidebar()
    {
        Rig rig(m_dir.path());
        rig.add(1, QStringLiteral("/w/alpha"));
        const QString b = rig.add(2, QStringLiteral("/w/alpha"));
        QVERIFY(rig.open("ProjectCreateDialog"));
        QQmlExpression names(rig.engine.rootContext(), rig.dlg,
                             QStringLiteral("nameOf = function(id, title) { return realSessions.nameFor(id) }"));
        SidebarNames source{rig.sessions, rig.windows};
        rig.engine.rootContext()->setContextProperty(QStringLiteral("realSessions"), &source);
        names.evaluate();
        QVERIFY2(!names.hasError(), qPrintable(names.error().toString()));
        static_cast<Window *>(rig.windows.windowAt(1))->setName(QStringLiteral("Build"));
        rig.setup.refreshProposals();
        QVERIFY(QMetaObject::invokeMethod(rig.dlg, "start", Q_ARG(QVariant, false)));
        QTRY_COMPARE(all(rig.dlg, "sessionCheck").size(), 2);
        QVERIFY(check(rig.dlg, "sessionCheck", QStringLiteral("Build")));
        rig.close(b);
        QVERIFY(press(rig.win, all(rig.dlg, "createButton").value(0)));
        QTRY_VERIFY(textOf(rig.dlg, "errorText").contains(QStringLiteral("Build")));
    }

    /// Q13: URL eines Ordnerdialogs ↔ lokaler Pfad.
    void localPaths_data()
    {
        QTest::addColumn<QString>("path");
        QTest::newRow("schlicht") << QStringLiteral("/w/alpha");
        QTest::newRow("Leerzeichen") << QStringLiteral("/w/mein projekt");
        QTest::newRow("Raute") << QStringLiteral("/w/c#-code");
        QTest::newRow("Prozent") << QStringLiteral("/w/100%25 fertig%");
        QTest::newRow("Umlaut") << QStringLiteral("/w/Prüfung/ß");
        QTest::newRow("Fragezeichen") << QStringLiteral("/w/was?");
        QTest::newRow("UNC") << QStringLiteral("//server/freigabe/projekt #1");
#ifdef Q_OS_WIN
        QTest::newRow("Laufwerk") << QStringLiteral("C:/w/c# 100%");
#endif
    }
    void localPaths()
    {
        QFETCH(QString, path);
        const QUrl url = localpaths::toUrl(path);
        QVERIFY(url.isValid() && url.isLocalFile());
        QCOMPARE(localpaths::fromUrl(url), path);
        // Auch über die kodierte Fassung, wie sie ein Dialog liefert.
        QCOMPARE(localpaths::fromUrl(QUrl(QString::fromLatin1(url.toEncoded()))), path);
        QCOMPARE(localpaths::fromUrl(QUrl(QStringLiteral("https://example.org/x"))), QString());
        QVERIFY(localpaths::toUrl(QString()).isEmpty());
    }

    /// Verdrahtung in Main.qml (Text, weil Main.qml nur im ganzen Programm lädt; bedient wird sie
    /// in der E2E): Wege zum Dialog, Ordnerdialog → Verzeichnis, Schließen → Fokus, Hinweis.
    void wiringInMain()
    {
        QFile f(QStringLiteral(QTMUX_SOURCE_DIR "/qml/Main.qml"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QString s = QString::fromUtf8(f.readAll()).simplified();
        for (const char *must : {
                 "onTriggered: window.openProjectDialog(true)",
                 "enabled: !roleSetDialog.busy onTriggered: window.openRoleSetDialog()",
                 "run: function(){ window.openProjectDialog(true) }",
                 "run: function(){ window.openRoleSetDialog() }",
                 "onRoleSetRequested: (dir) => window.openRoleSetDialog(dir)",
                 "onRoleSetRequested: (dir, sid) => window.openRoleSetDialog(dir, sid)",
                 "onProposalViewRequested: window.openProjectDialog(false)",
                 "proposalName: window.firstProposalName",
                 // Ein Name, eine Quelle: `SessionModel::displayName`; dass die Kachel ihn zeigt, misst
                 // test_overviewmain (projectWindowHasNoGroupAndOneName).
                 "nameOf: function(id, title) { return window.sessionNameOf(id, title) }",
                 "return sessions.displayNameOf(sid) || title",
                 "onAccepted: projectDialog.useDirectory(App.localPathOf(selectedFolder))",
                 "onAccepted: roleSetDialog.setDirectory(App.localPathOf(selectedFolder))",
                 "roleSetFolderDialog.currentFolder = App.folderUrl(roleSetDialog.dir)"})
            QVERIFY2(s.contains(QLatin1String(must)), must);
        QCOMPARE(s.count(QStringLiteral("onChooseFolderRequested:")), 2);
        for (const char *id : {"id: projectDialog", "id: roleSetDialog"}) {
            const qsizetype at = s.indexOf(QLatin1String(id));
            QVERIFY(at > 0);
            QVERIFY2(s.mid(at, 1200).contains(QStringLiteral("window.focusActivePane()")), id);
        }
    }
};

}  // namespace qtmux

QTEST_MAIN(qtmux::TestRoleSetup)
#include "tst_rolesetupqml.moc"
