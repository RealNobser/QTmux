// Bilder für das Handbuch-Kapitel „Rollen und Hierarchie“ (docs/manual/<sprache>/roles.md).
//
// Teil von tst_overviewmain.cpp, erst nach der Klasse eingebunden. Läuft nur über
// tools/manual-pictures.sh: Das Skript stellt ein leeres Heimatverzeichnis mit erfundenen
// Projekten bereit, damit kein Bild einen Namen oder Pfad dieses Rechners zeigt.
//
// 🔑 Der Fall ist zugleich der Beleg für das Kapitel: Jeder Handgriff, den der Text beschreibt,
// geschieht hier mit der Maus an dem Menüpunkt oder Knopf, den der Text nennt, in beiden
// Sprachen (die englischen Wörter kommen aus i18n/qtmux_en.ts). Was hier nicht geht, steht dort
// nicht. Nur was Agenten über MCP tun (Aufträge melden und beurteilen), geht hier direkt ans Buch.

#include <QXmlStreamReader>

namespace {

// Deutsch → alle englischen Fassungen derselben Quelle.
QMultiHash<QString, QString> englishWords()
{
    QMultiHash<QString, QString> out;
    QFile f(QStringLiteral(QTMUX_SOURCE_DIR "/i18n/qtmux_en.ts"));
    if (!f.open(QIODevice::ReadOnly)) return out;
    QXmlStreamReader x(&f);
    QString source;
    while (!x.atEnd()) {
        if (x.readNext() != QXmlStreamReader::StartElement) continue;
        if (x.name() == QLatin1String("source")) source = x.readElementText();
        else if (x.name() == QLatin1String("translation")) {
            const QString t = x.readElementText(QXmlStreamReader::IncludeChildElements);
            if (!t.isEmpty() && !out.contains(source, t)) out.insert(source, t);
        }
    }
    return out;
}

} // namespace

void TestOverviewMain::manualPictures()
{
    const QString dir = qEnvironmentVariable("QTMUX_MANUAL_SHOT_DIR");
    if (dir.isEmpty()) QSKIP("nur über tools/manual-pictures.sh");
    using namespace qtmux::hierarchy;
    using qtmux::roleaccess::Caller;
    using qtmux::taskbook::Op;
    const bool en = qEnvironmentVariable("QTMUX_MANUAL_LANG") == QLatin1String("en");
    const QString home = QDir::homePath();
    QVERIFY2(QFileInfo::exists(home + QStringLiteral("/.qtmux-manual")), "Kein erfundenes Heimatverzeichnis: tools/manual-pictures.sh benutzen");
    QVERIFY(QDir().mkpath(dir));

    // --- Sprache -----------------------------------------------------------------------------
    const auto words = englishWords();
    QVERIFY(!words.isEmpty());
    // Alle Fassungen, in denen ein Text des Programms hier stehen kann.
    const auto forms = [&](const char *de) {
        const QString s = QString::fromUtf8(de);
        return en ? words.values(s) : QStringList{s};
    };
    const auto say = [&](const char *de, const QStringList &args = {}) {
        QString s = forms(de).value(0);
        for (int i = 0; i < args.size(); ++i) s.replace(QStringLiteral("%%1").arg(i + 1), args.at(i));
        return s;
    };
    const auto own = [&](const char *de, const char *eng) { return QString::fromUtf8(en ? eng : de); };
    auto *app = m_engine->singletonInstance<qtmux::AppController *>("QTmux", "App");
    auto *theme = m_engine->singletonInstance<qtmux::Theme *>("QTmux", "Theme");
    QTranslator translator;
    app->setProperty("language", en ? QStringLiteral("en") : QStringLiteral("de"));
    if (en) {
        QVERIFY(translator.load(QStringLiteral(QTMUX_EN_QM)));
        QCoreApplication::installTranslator(&translator);
        m_engine->retranslate();
    }
    theme->setMode(qtmux::Theme::Light);

    // --- Hände -------------------------------------------------------------------------------
    const auto everything = [&] { QList<QQuickItem *> all; allItems(m_win->contentItem(), all); return all; };
    const auto button = [&](const QStringList &texts) -> QQuickItem * {
        const auto all = everything();
        for (QQuickItem *i : all)
            if (i->inherits("QQuickAbstractButton") && i->isVisible() && i->isEnabled() && i->height() > 4
                && (texts.contains(i->property("text").toString()) || texts.contains(i->property("label").toString()))) return i;
        for (QQuickItem *i : all)
            if (i->inherits("QQuickText") && i->isVisible() && isInside(i, child("projectHint"))
                && texts.contains(i->property("text").toString())) return i;
        return nullptr;
    };
    const auto says = [&](const QString &text) {
        for (QQuickItem *i : everything()) if (i->isVisible() && i->property("text").toString().contains(text)) return true;
        return false;
    };
    const auto pressText = [&](const QStringList &texts) {
        if (texts.isEmpty() || !QTest::qWaitFor([&] { return button(texts) != nullptr; }, 3000) || !sceneStill(m_win)) {
            qWarning().noquote() << "Kein freier Knopf" << texts;
            return false;
        }
        const QPoint p = sceneCenter(button(texts));
        if (!QRect({}, m_win->size()).contains(p)) { qWarning().noquote() << texts << "liegt außerhalb" << p; return false; }
        QTest::mouseClick(m_win, Qt::LeftButton, {}, p);
        return true;
    };
    const auto press = [&](const char *de) { return pressText(forms(de)); };
    const auto open = [](QObject *d) { return QTest::qWaitFor([d] { return d->property("opened").toBool(); }, 3000); };
    const auto gone = [](QObject *d) { return QTest::qWaitFor([d] { return !d->property("visible").toBool(); }, 3000); };
    const auto fromMenuBar = [&](const char *de) {
        const QStringList texts = forms(de);
        for (QObject *o : m_win->findChildren<QObject *>())
            if (o->inherits("QQuickMenuItem") && texts.contains(o->property("text").toString()))
                return QMetaObject::invokeMethod(o, "triggered");
        return false;
    };
    const auto clickOn = [&](QObject *d, const QString &name) {
        const auto find = [&] { return itemNamed(d ? d->property("contentItem").value<QQuickItem *>() : m_win->contentItem(), name); };
        if (!QTest::qWaitFor([&] { QQuickItem *i = find(); return i && i->isVisible() && i->isEnabled(); }, 3000) || !sceneStill(m_win)) {
            qWarning().noquote() << "Nicht zu sehen oder gesperrt:" << name;
            return false;
        }
        QTest::mouseClick(m_win, Qt::LeftButton, {}, sceneCenter(find()));
        return true;
    };
    const auto pick = [&](QObject *d, const QString &name, const QString &text) {
        if (!clickOn(d, name)) return false;
        QQuickItem *b = itemNamed(d->property("contentItem").value<QQuickItem *>(), name);
        auto *pop = b->property("popup").value<QObject *>();
        if (!open(pop)) return false;
        auto *view = pop->property("contentItem").value<QQuickItem *>();
        for (int i = 0; i < b->property("count").toInt(); ++i) {
            QString label;
            QMetaObject::invokeMethod(b, "textAt", Q_RETURN_ARG(QString, label), Q_ARG(int, i));
            if (label != text) continue;
            QQuickItem *row = nullptr;
            if (!QTest::qWaitFor([&] { return QMetaObject::invokeMethod(view, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, row), Q_ARG(int, i)) && row; }) || !sceneStill(m_win)) return false;
            QTest::mouseClick(m_win, Qt::LeftButton, {}, sceneCenter(row));
            return QTest::qWaitFor([&] { return b->property("displayText").toString() == text; });
        }
        qWarning().noquote() << name << "hat keinen Eintrag" << text;
        return false;
    };
    const auto enter = [&](QObject *d, const QString &name, const QString &text) {
        if (!clickOn(d, name)) return false;
        QQuickItem *f = itemNamed(d->property("contentItem").value<QQuickItem *>(), name);
        if (auto *inner = f->property("field").value<QQuickItem *>()) f = inner;   // DialogTextArea
        QMetaObject::invokeMethod(f, "selectAll");
        typeText(m_win, text);
        return QTest::qWaitFor([&] { return f->property("text").toString() == text; });
    };
    QObject *tileMenu = windowMenu(), *nodeMenu = byId(QStringLiteral("nodeMenu"));
    QObject *role = byId(QStringLiteral("roleDialog")), *project = byId(QStringLiteral("projectDialog")),
            *roleSet = byId(QStringLiteral("roleSetDialog")), *family = byId(QStringLiteral("familyDialog")),
            *settings = byId(QStringLiteral("projectSettingsDialog")), *removal = byId(QStringLiteral("projectDeleteDialog")),
            *decision = byId(QStringLiteral("decisionDialog"));
    QVERIFY(tileMenu && nodeMenu && role && project && roleSet && family && settings && removal && decision);
    // Das Menü öffnet am Mauszeiger des Systems, den offscreen niemand führt: neben die Zeile damit.
    const auto menuAt = [&](QObject *menu, QQuickItem *row) {
        const QPoint at = sceneCenter(row);
        QTest::mouseClick(m_win, Qt::RightButton, {}, at);
        if (!open(menu)) return false;
        menu->setProperty("x", at.x() + 10);
        menu->setProperty("y", qMin<qreal>(at.y() + 4, m_win->height() - menu->property("height").toReal() - 8));
        return sceneStill(m_win);
    };
    const auto onTile = [&](int row) {
        QQuickItem *t = tileOf(m_windows->windows().at(row)->id());
        return t && sceneStill(m_win) && menuAt(tileMenu, t);
    };
    const auto onHead = [&](const QString &name) {
        return QTest::qWaitFor([&] { return headOf(name) != nullptr; }) && sceneStill(m_win) && menuAt(nodeMenu, headOf(name));
    };

    // --- Bilder ------------------------------------------------------------------------------
    const auto save = [&](const QImage &img, const QString &name) {
        const QString path = dir + QLatin1Char('/') + name + (en ? QStringLiteral("-en.png") : QStringLiteral("-de.png"));
        QImageWriter w(path, "png");
        w.setCompression(100);
        // Höchstens 256 Farben: Bei Flächen und Schrift sieht man es nicht, und das Bild ist ein Drittel so
        // groß. Zuerst die häufigsten, die sich deutlich unterscheiden, sonst fiele die Farbe eines kleinen
        // Zeichens den vielen Graustufen der Schrift zum Opfer; dann die häufigsten der übrigen.
        const QImage flat = img.convertToFormat(QImage::Format_RGB32);
        QHash<QRgb, int> seen;
        for (int y = 0; y < flat.height(); ++y) {
            const auto *line = reinterpret_cast<const QRgb *>(flat.constScanLine(y));
            for (int x = 0; x < flat.width(); ++x) ++seen[line[x] | 0xff000000];
        }
        QList<QRgb> colors = seen.keys();
        std::sort(colors.begin(), colors.end(), [&](QRgb a, QRgb b) { return seen.value(a) != seen.value(b) ? seen.value(a) > seen.value(b) : a < b; });
        if (colors.size() > 256) {
            const auto apart = [](QRgb a, QRgb b) {
                return qAbs(qRed(a) - qRed(b)) + qAbs(qGreen(a) - qGreen(b)) + qAbs(qBlue(a) - qBlue(b)) > 48;
            };
            QList<QRgb> pick, rest;
            for (QRgb c : std::as_const(colors))
                (pick.size() < 256 && std::all_of(pick.cbegin(), pick.cend(), [&](QRgb p) { return apart(c, p); }) ? pick : rest) << c;
            colors = (pick + rest).first(256);
        }
        const bool ok = w.write(flat.convertToFormat(QImage::Format_Indexed8, colors, Qt::ThresholdDither | Qt::AvoidDither));
        qInfo().noquote() << "Bild" << QFileInfo(path).fileName() << img.width() << "x" << img.height() << QFileInfo(path).size() / 1024 << "KB";
        return ok;
    };
    const auto toastGone = [&] {   // die Meldung der letzten Handlung verdeckte sonst das Bild
        auto *toast = byId(QStringLiteral("toast"));
        QTest::qWait(100);   // sie kommt einen Atemzug nach der Handlung
        return QTest::qWaitFor([&] { return !toast->property("visible").toBool(); }, 15000);
    };
    const auto shot = [&](const QString &name, QRectF area = {}) {
        QTest::mouseMove(m_win, QPoint(m_win->width() - 2, m_win->height() - 2));   // kein Knopf unter dem Zeiger
        if (!toastGone() || !sceneStill(m_win)) return false;
        QTest::qWait(150);
        const QImage img = m_win->grabWindow();
        const qreal d = qreal(img.width()) / m_win->width();   // das Bild selbst nennt sein Verhältnis nicht
        if (area.isNull()) return save(img, name);
        area = area.intersected(QRectF({}, m_win->size()));
        return save(img.copy(QRectF(area.topLeft() * d, area.size() * d).toRect()), name);
    };
    const auto areaOf = [](QQuickItem *i, qreal margin) { return i->mapRectToScene(QRectF(0, 0, i->width(), i->height())).marginsAdded({margin, margin, margin, margin}); };
    const auto dialogShot = [&](const QString &name, QObject *d) {
        QTest::qWait(900);   // nach der Sperrzeit der Knöpfe (AppDialog.settling), sonst sehen sie gesperrt aus
        return sceneStill(m_win) && shot(name, areaOf(d->property("background").value<QQuickItem *>(), 14));
    };
    const auto sidebarShot = [&](const QString &name, qreal height) {
        return shot(name, QRectF(0, 0, prop("sidebarEffectiveWidth").toReal() + 1, height));
    };

    // --- Vorbereitung: erfundene Sitzungen in einem erfundenen Heimatverzeichnis --------------
    m_win->resize(1120, 760);
    m_win->setProperty("sidebarWidth", 280);
    m_win->setProperty("terminalGpuRendering", false);   // ohne Grafikkarte zeigt sonst kein Terminal Text
    m_win->setProperty("defaultShellProgram", QStringLiteral("/bin/zsh -f"));
    // Den Titel setzt sonst der Agent selbst (OSC 0); die Übersicht zeigt ihn.
    const auto titled = [](qtmux::Session *s, const QString &t) { s->screen()->inputWrite("\x1b]0;" + t.toUtf8() + "\x07"); };
    const auto named = [&](const QString &name, const QString &folder, bool agent) -> qtmux::Session * {
        qtmux::Session *s = addWindow();
        if (!s) return nullptr;
        m_windows->windows().last()->setName(name);
        if (!QTest::qWaitFor([&] { return s->screen()->screenText().contains(QLatin1Char('%')); }, 10000)) return nullptr;
        s->write("cd " + (home + folder).toLocal8Bit() + " && clear\r");
        if (!QTest::qWaitFor([&] { return folderOf(s) == home + folder; }, 15000)) return nullptr;
        if (agent) s->write("claude\r");
        titled(s, name);
        return s;
    };
    const QString weather = own("Wetterstation", "Weather"), kiosk = QStringLiteral("Kiosk"), manual = own("Handbuch", "Manual");
    const QString famName = own("Messnetz", "Fieldwork"), profile = own("Sicherheit", "Security");
    const QString root = own("/Projekte/", "/Projects/");
    qtmux::Session *notes = named(own("Notizen", "Notes"), QString(), false);
    qtmux::Session *lead = named(own("Leitung", "Lead"), root + weather, true);
    qtmux::Session *sensors = named(own("Sensoren", "Sensors"), root + weather, true);
    qtmux::Session *checks = named(own("Durchsicht", "Review"), root + weather, true);
    qtmux::Session *trials = named(own("Messlauf", "Test runs"), root + weather, true);
    QVERIFY(notes && lead && sensors && checks && trials);
    for (int i : {0, 0}) {   // die beiden Fenster des Gerüsts
        const int n = m_windows->count();
        QVERIFY(QMetaObject::invokeMethod(m_win, "closeWindowRow", Q_ARG(QVariant, i)));
        QTRY_COMPARE(m_windows->count(), n - 1);
        dropClosedTiles();
    }
    const auto rowOf = [&](const qtmux::Session *s) {
        for (int i = 0; i < m_windows->count(); ++i) if (m_windows->windows().at(i)->sessionIds().contains(s->id())) return i;
        return -1;
    };
    const auto memberOf = [&](const qtmux::Session *s) { return m_store->hierarchy().membershipOf(s->uid()); };
    showWindow(rowOf(lead));
    QTRY_VERIFY(lead->screen()->screenText().contains(QLatin1Char('>')));

    // --- 3 Ein Projekt entsteht --------------------------------------------------------------
    m_win->findChild<qtmux::RoleSetup *>()->refreshProposals();
    QTRY_VERIFY(child("projectHint") && child("projectHint")->isVisible());
    QVERIFY(says(say("Projekt erkannt: %1", {weather})));
    m_win->setProperty("sidebarWidth", 330);   // sonst kürzt die Leiste den Namen im Hinweis
    QVERIFY(sidebarShot(QStringLiteral("project-hint"), 420));
    m_win->setProperty("sidebarWidth", 280);
    QVERIFY(sceneStill(m_win));
    QVERIFY(press("Ansehen …") && open(project));
    QVERIFY(dialogShot(QStringLiteral("project-create"), project));
    QVERIFY(press("Später") && gone(project));
    QTRY_VERIFY(!child("projectHint")->isVisible());
    QVERIFY(fromMenuBar("Projekt anlegen …") && open(project));   // „Später“ räumt nur den Hinweis weg
    QVERIFY(press("Projekt anlegen") && gone(project));
    QTRY_COMPARE(m_store->hierarchy().projects().size(), 1);
    const QString w = m_store->hierarchy().projects().first().id;
    for (auto *s : {lead, sensors, checks, trials}) QVERIFY(memberOf(s) && memberOf(s)->role == Role::None);
    QVERIFY(!memberOf(notes));

    // --- 4 Rollen vergeben -------------------------------------------------------------------
    QVERIFY(onTile(rowOf(lead)));
    // Das Menü rückt am unteren Rand hoch und liegt dann unter dem Zeiger: Der Eintrag dort bliebe hervorgehoben.
    QTest::mouseMove(m_win, QPoint(m_win->width() - 2, m_win->height() - 2));
    tileMenu->setProperty("currentIndex", -1);
    QVERIFY(shot(QStringLiteral("tile-menu"), QRectF(0, 0, 560, m_win->height())));
    QVERIFY(press("Rolle und Zugehörigkeit …") && open(role));
    QVERIFY(clickOn(role, QStringLiteral("role-coordinator")));
    QVERIFY(dialogShot(QStringLiteral("role-dialog"), role));
    QVERIFY(press("Übernehmen") && gone(role));
    QCOMPARE(memberOf(lead)->role, Role::Coordinator);
    QVERIFY(onTile(rowOf(sensors)) && press("Rolle und Zugehörigkeit …") && open(role));
    QVERIFY(clickOn(role, QStringLiteral("role-worker")) && press("Übernehmen") && gone(role));
    // Prüfprofil: vom Rollen-Dialog in die Projekteinstellungen und zurück.
    QVERIFY(onTile(rowOf(checks)) && press("Rolle und Zugehörigkeit …") && open(role));
    QVERIFY(clickOn(role, QStringLiteral("role-reviewer")));
    QVERIFY(dialogShot(QStringLiteral("review-profile"), role));
    QVERIFY(press("Projekteinstellungen …") && open(settings) && gone(role));
    QVERIFY(press("Prüfprofil hinzufügen") && enter(settings, QStringLiteral("profileName"), profile));
    QVERIFY(enter(settings, QStringLiteral("profileAbout"), own("Sucht nach Eingaben, denen das Programm zu schnell traut.", "Looks for input the program trusts too readily.")));
    QVERIFY(dialogShot(QStringLiteral("check-profiles"), settings));
    QVERIFY(press("Speichern") && gone(settings) && open(role));
    QVERIFY(pick(role, QStringLiteral("profileBox"), profile));
    QVERIFY(press("Übernehmen") && gone(role));
    QCOMPARE(memberOf(checks)->reviewProfile, profile);
    QVERIFY(onTile(rowOf(trials)) && press("Rolle und Zugehörigkeit …") && open(role));
    QVERIFY(clickOn(role, QStringLiteral("role-tester")) && press("Übernehmen") && gone(role));
    // Prüfkette: Test mit Prüfanweisung, dann ein Review, das ein Prüfprofil verlangt.
    const auto stepRow = [&](int n) -> QQuickItem * {
        for (QQuickItem *i : everything())
            if (i->objectName() == QLatin1String("stepRow") && i->isVisible() && n-- == 0) return i;
        return nullptr;
    };
    const auto chooseStep = [&](int n) {
        if (!QTest::qWaitFor([&] { return stepRow(n) != nullptr; }) || !sceneStill(m_win)) return false;
        QTest::mouseClick(m_win, Qt::LeftButton, {}, sceneCenter(stepRow(n)));
        return QTest::qWaitFor([&] { return says(say("Prüfschritt %1 von %2", {QString::number(n + 1), QStringLiteral("2")})); });
    };
    QVERIFY(onHead(weather) && press("Projekteinstellungen …") && open(settings));
    QVERIFY(clickOn(settings, QStringLiteral("suggestChain")) && press("Vorlage einsetzen"));
    QVERIFY(chooseStep(1));
    QVERIFY(pick(settings, QStringLiteral("stepProfile"), say("Nur Reviewer mit Prüfprofil „%1“", {profile})));
    QVERIFY(press("Vorlage einsetzen"));
    QVERIFY(dialogShot(QStringLiteral("check-review"), settings));
    QVERIFY(chooseStep(0));
    QVERIFY(dialogShot(QStringLiteral("project-settings"), settings));
    QVERIFY(press("Speichern") && gone(settings));
    QCOMPARE(m_store->hierarchy().project(w)->gates.size(), 2);

    // --- 5 Rollensatz ------------------------------------------------------------------------
    qtmux::Session *shell = named(kiosk, root + kiosk, false);
    QVERIFY(shell);
    QVERIFY(onTile(rowOf(shell)) && press("Rollensatz anlegen …") && open(roleSet));
    QTRY_VERIFY(itemNamed(roleSet->property("contentItem").value<QQuickItem *>(), QStringLiteral("runButton"))->isEnabled());
    QVERIFY(dialogShot(QStringLiteral("role-set"), roleSet));
    const int before = m_windows->count();
    QVERIFY(clickOn(roleSet, QStringLiteral("runButton")));
    QTRY_COMPARE_WITH_TIMEOUT(m_windows->count(), before + 3, 20000);
    QVERIFY(gone(roleSet));
    QTRY_COMPARE(m_store->hierarchy().projects().size(), 2);
    QString k;
    for (const auto &p : m_store->hierarchy().projects()) if (p.id != w) k = p.id;
    QTRY_VERIFY(headOf(kiosk));
    m_win->resize(1120, 820);
    QVERIFY(shot(QStringLiteral("role-set-done")));
    m_win->resize(1120, 760);

    // --- 7 Familien --------------------------------------------------------------------------
    QVERIFY(onHead(weather));
    QVERIFY(shot(QStringLiteral("project-menu"), QRectF(0, 0, 560, 660)));
    QVERIFY(press("Zu neuer Familie hinzufügen …") && open(family));
    QVERIFY(enter(family, QStringLiteral("familyName"), famName));
    QVERIFY(clickOn(family, QStringLiteral("familyProject-") + k));
    QVERIFY(dialogShot(QStringLiteral("family-create"), family));
    QVERIFY(clickOn(family, QStringLiteral("familyApply")) && gone(family));
    QTRY_COMPARE(m_store->hierarchy().families().size(), 1);
    const QString f = m_store->hierarchy().families().first().id;
    QCOMPARE(m_store->hierarchy().project(w)->familyId, f);
    QCOMPARE(m_store->hierarchy().project(k)->familyId, f);
    // Ein drittes Projekt, in der Übersicht in den Rahmen gezogen.
    qtmux::Session *writer = named(own("Kapitel", "Chapters"), root + manual, true);
    QVERIFY(writer);
    m_win->findChild<qtmux::RoleSetup *>()->refreshProposals();
    QTRY_VERIFY(says(say("Projekt erkannt: %1", {manual})));
    QVERIFY(press("Ansehen …") && open(project) && press("Projekt anlegen") && gone(project));
    QTRY_COMPARE(m_store->hierarchy().projects().size(), 3);
    QString h;
    for (const auto &p : m_store->hierarchy().projects()) if (p.id != w && p.id != k) h = p.id;
    m_win->resize(1360, 1120);   // alles ohne Rollen
    openOverview();
    QTRY_VERIFY(itemNamed(overviewItem(), QStringLiteral("project-") + h));
    QVERIFY(toastGone() && sceneStill(m_win));
    {
        QQuickItem *card = itemNamed(overviewItem(), QStringLiteral("project-") + h), *frame = itemNamed(overviewItem(), QStringLiteral("family-") + f);
        const QPoint from = card->mapToScene(QPointF(card->width() / 2, 6)).toPoint(), to = frame->mapToScene(QPointF(frame->width() / 2, frame->height() - 60)).toPoint();
        QTest::mousePress(m_win, Qt::LeftButton, {}, from);
        for (int i = 1; i <= 12; ++i) { QTest::mouseMove(m_win, from + (to - from) * i / 12); QTest::qWait(10); }
        const QString text = say("Das Projekt „%1“ kommt in die Familie „%2“.", {manual, famName});
        QTRY_VERIFY(says(text));
        QVERIFY(sceneStill(m_win));
        QVERIFY(save(m_win->grabWindow(), QStringLiteral("overview-drag")));   // ohne `shot`: der Zeiger zieht gerade
        QTest::mouseRelease(m_win, Qt::LeftButton, {}, to);
        QTRY_COMPARE(m_store->hierarchy().project(h)->familyId, f);
    }
    closeOverview();
    m_win->resize(1120, 760);
    // Meta-Coordinator.
    QVERIFY(onTile(rowOf(notes)) && press("Rolle und Zugehörigkeit …") && open(role));
    QVERIFY(pick(role, QStringLiteral("nodeBox"), say("Familie %1", {famName})));
    QVERIFY(clickOn(role, QStringLiteral("role-meta-coordinator")));
    QVERIFY(dialogShot(QStringLiteral("meta-coordinator"), role));
    QVERIFY(press("Übernehmen") && gone(role));
    QCOMPARE(memberOf(notes)->role, Role::MetaCoordinator);

    // --- 9 Auftragsbuch: was die Agenten über MCP melden -------------------------------------
    const auto &tree = m_store->hierarchy();
    const auto by = [](const qtmux::Session *s) { return Caller::session(s->uid()); };
    const auto commit = [](const char *c) { qtmux::taskbook::OpArgs a; a.commit = QString::fromLatin1(c); return a; };
    const auto verdict = [&](const char *c, const char *gate, qtmux::taskbook::Verdict v, const QString &text = {}) {
        auto a = commit(c); a.gate = QString::fromLatin1(gate); a.verdict = v; a.text = text; return a;
    };
    const auto t1 = m_tasks->assign(tree, by(lead), sensors->uid(), own("Windmesser anbinden", "Connect the wind gauge"), {});
    QVERIFY(t1.ok);
    QVERIFY(m_tasks->apply(tree, by(sensors), t1.task.ref, Op::Start, {}).ok);
    auto first = commit("4e1f09c2b7");
    first.branch = QStringLiteral("wind");
    first.shipment = qtmux::taskbook::Shipment{qtmux::taskbook::Shipment::Kind::Merge, QStringLiteral("main")};
    QVERIFY(m_tasks->apply(tree, by(sensors), t1.task.ref, Op::Submit, first).ok);
    showWindow(rowOf(lead));
    QTRY_VERIFY(says(t1.task.label()));
    m_win->resize(1120, 900);
    QVERIFY(shot(QStringLiteral("sidebar-roles")));
    m_win->resize(1120, 760);
    QVERIFY(sceneStill(m_win));
    {
        QQuickItem *t = tileOf(m_windows->windows().at(rowOf(sensors))->id());
        QVERIFY(t);
        QVERIFY(shot(QStringLiteral("tile-task"), areaOf(t, 6)));
    }
    QVERIFY(m_tasks->apply(tree, by(trials), t1.task.ref, Op::Verdict, verdict("4e1f09c2b7", "test", qtmux::taskbook::Verdict::Flagged, own("Bei Windstille steht -1 statt 0.", "Calm wind shows -1 instead of 0."))).ok);
    QCOMPARE(m_tasks->book().find(t1.task.ref)->state, qtmux::taskbook::State::Rework);
    QVERIFY(m_tasks->apply(tree, by(sensors), t1.task.ref, Op::Submit, commit("9ab3d5107e")).ok);
    QVERIFY(m_tasks->apply(tree, by(trials), t1.task.ref, Op::Verdict, verdict("9ab3d5107e", "test", qtmux::taskbook::Verdict::Passed, own("Alle 48 Tests bestanden.", "All 48 tests passed."))).ok);
    // Der Mensch ändert die Prüfanweisung; das Urteil zeigt weiter die, nach der geurteilt wurde.
    QVERIFY(onHead(weather) && press("Projekteinstellungen …") && open(settings));
    QVERIFY(enter(settings, QStringLiteral("stepInstructions"), own("Alle Tests und eine Messung bei Windstille.", "All tests and one measurement in calm wind.")));
    QVERIFY(press("Speichern") && gone(settings));
    m_win->resize(1360, 900);
    openOverview();
    {
        const QString key = QStringLiteral("project:") + w + QLatin1Char('#') + QString::number(t1.task.ref.number);
        const auto row = [&] { return itemNamed(overviewItem(), QStringLiteral("pendingReview-") + key); };
        QTRY_VERIFY(row() && row()->isVisible());
        QVERIFY(sceneStill(m_win));
        QTest::mouseClick(m_win, Qt::LeftButton, {}, sceneCenter(itemNamed(row(), QStringLiteral("reviewCaret"))));
        QTRY_VERIFY(itemNamed(row(), QStringLiteral("checkToggle")));
        QVERIFY(sceneStill(m_win));
        QTest::mouseClick(m_win, Qt::LeftButton, {}, sceneCenter(itemNamed(row(), QStringLiteral("checkToggle"))));
        QTRY_VERIFY(says(say("Prüfanweisung, nach der geurteilt wurde")));
        QVERIFY(sceneStill(m_win));
        QVERIFY(shot(QStringLiteral("task-checks"), areaOf(row(), 12)));
    }
    closeOverview();
    // Folgen: Ohne das Review gälte A-1 sofort als freigegeben. Zurück, Rückgängig, nichts geändert.
    QVERIFY(onHead(weather) && press("Projekteinstellungen …") && open(settings) && chooseStep(1));
    QVERIFY(clickOn(settings, QStringLiteral("stepRemove")));
    QVERIFY(press("Folgen ansehen …"));
    QTRY_VERIFY(says(say("Folgen vor dem Speichern")));
    QVERIFY(!byId(QStringLiteral("projectSettingsDialog"))->property("canApply").toBool());
    QVERIFY(dialogShot(QStringLiteral("project-consequences"), settings));
    QVERIFY(press("Zurück") && press("Rückgängig"));
    QTRY_VERIFY(says(say("Keine Änderungen.")));
    QVERIFY(press("Abbrechen") && gone(settings));
    m_win->resize(1120, 760);
    QVERIFY(m_tasks->apply(tree, by(checks), t1.task.ref, Op::Verdict, verdict("9ab3d5107e", "review", qtmux::taskbook::Verdict::Passed)).ok);
    QCOMPARE(m_tasks->book().find(t1.task.ref)->state, qtmux::taskbook::State::Approved);
    const auto t2 = m_tasks->assign(tree, by(lead), sensors->uid(), own("Regenmenge je Stunde", "Rainfall per hour"), {});
    QVERIFY(t2.ok && m_tasks->apply(tree, by(sensors), t2.task.ref, Op::Start, {}).ok);
    QVERIFY(m_tasks->apply(tree, by(sensors), t2.task.ref, Op::Submit, commit("c07ab21f55")).ok);
    auto ask = verdict("c07ab21f55", "test", qtmux::taskbook::Verdict::Passed, own("Der Regensensor ist in Reparatur, messen geht erst nächste Woche.", "The rain sensor is being repaired; measuring is possible next week."));
    QVERIFY(m_tasks->apply(tree, by(sensors), t2.task.ref, Op::RequestException, ask).ok);
    m_win->resize(1360, 900);
    openOverview();
    QTRY_VERIFY(says(say("Wartet auf Sie")));
    QVERIFY(shot(QStringLiteral("overview")));
    theme->setMode(qtmux::Theme::Dark);
    QVERIFY(shot(QStringLiteral("overview-dark")));
    theme->setMode(qtmux::Theme::Light);
    // Freigabe der Auslieferung und Ausnahme.
    const auto decide = [&](const QString &kind) {
        auto *board = m_win->findChild<qtmux::TaskBoard *>();
        for (const QVariant &v : board->waiting())
            if (v.toMap().value(QStringLiteral("kind")) == kind)
                return QMetaObject::invokeMethod(decision, "openFor", Q_ARG(QVariant, v.toMap().value(QStringLiteral("key")))) && open(decision);
        return false;
    };
    QVERIFY(decide(QStringLiteral("exception")));
    QVERIFY(dialogShot(QStringLiteral("task-exception"), decision));
    QVERIFY(clickOn(decision, QStringLiteral("decisionLater")) && gone(decision));
    QVERIFY(decide(QStringLiteral("release")));
    QVERIFY(dialogShot(QStringLiteral("task-release"), decision));
    QVERIFY(clickOn(decision, QStringLiteral("decisionAgree")));
    QVERIFY(QTest::qWaitFor([&] { return itemNamed(decision->property("contentItem").value<QQuickItem *>(), QStringLiteral("decisionGrant"))->isEnabled(); }));
    QVERIFY(clickOn(decision, QStringLiteral("decisionGrant")) && gone(decision));
    QCOMPARE(m_tasks->book().find(t1.task.ref)->state, qtmux::taskbook::State::ReleaseApproved);
    // „Beenden …“ am Auftrag: als ausgeliefert melden.
    {
        QObject *closing = byId(QStringLiteral("taskCloseDialog"));
        QVERIFY(QMetaObject::invokeMethod(closing, "openFor", Q_ARG(QVariant, QStringLiteral("project:") + w), Q_ARG(QVariant, t1.task.ref.number)) && open(closing));
        QVERIFY(dialogShot(QStringLiteral("task-close"), closing));
        QVERIFY(press("Ausgeliefert melden") && gone(closing));
        QCOMPARE(m_tasks->book().find(t1.task.ref)->state, qtmux::taskbook::State::Released);
    }
    // „Einstellungen …“ und „Familie wechseln …“ an der Karte.
    QVERIFY(clickOn(nullptr, QStringLiteral("projectSettings-") + w) && open(settings) && press("Abbrechen") && gone(settings));
    QVERIFY(clickOn(nullptr, QStringLiteral("projectFamily-") + w) && open(family) && press("Abbrechen") && gone(family));
    closeOverview();
    m_win->resize(1120, 760);

    // Übrige Handgriffe des Kapitels, ohne Bild.
    {
        const auto familyOf = [&](const QString &id) { return m_store->hierarchy().project(id)->familyId; };
        m_win->resize(1120, 1100);
        // Kopf klicken: einklappen und wieder aus.
        QVERIFY(sceneStill(m_win) && headOf(kiosk));
        QTest::mouseClick(m_win, Qt::LeftButton, {}, sceneCenter(headOf(kiosk)));
        QTRY_VERIFY(sidebarModel()->isCollapsed(QStringLiteral("project"), k));
        QVERIFY(sceneStill(m_win));
        QTest::mouseClick(m_win, Qt::LeftButton, {}, sceneCenter(headOf(kiosk)));
        QTRY_VERIFY(!sidebarModel()->isCollapsed(QStringLiteral("project"), k));
        // Aus der Familie nehmen und über das Untermenü wieder hinein.
        QVERIFY(onHead(manual) && press("Aus der Familie nehmen"));
        QTRY_COMPARE(familyOf(h), QString());
        QVERIFY(onHead(famName) && press("Projekte zuordnen …") && open(family));
        QVERIFY(clickOn(family, QStringLiteral("familyProject-") + h) && clickOn(family, QStringLiteral("familyApply")) && gone(family));
        QCOMPARE(familyOf(h), f);
        // Umbenennen.
        QVERIFY(onHead(famName) && press("Umbenennen …") && open(family) && press("Abbrechen") && gone(family));
        // Rollensatz der Familie: nur der Meta-Coordinator, und den gibt es schon.
        QVERIFY(onHead(famName) && press("Rollensatz anlegen …") && open(roleSet));
        QVERIFY(says(famName) && press("Abbrechen") && gone(roleSet));
        // Der Rollensatz nahm die Sitzung mit in das Projekt. Erst heraus, sonst fragt das Ziehen nichts.
        QVERIFY(onTile(rowOf(shell)) && press("Rolle und Zugehörigkeit …") && open(role));
        QVERIFY(pick(role, QStringLiteral("nodeBox"), say("Kein Projekt")) && press("Übernehmen") && gone(role));
        QVERIFY(!memberOf(shell));
        // Kachel auf einen Projektkopf ziehen: Der Rollen-Dialog fragt nach.
        QVERIFY(sceneStill(m_win));
        {
            QQuickItem *t = tileOf(m_windows->windows().at(rowOf(shell))->id());
            QVERIFY(t && headOf(kiosk));
            drag(sceneCenter(t), sceneCenter(headOf(kiosk)));
            QVERIFY(open(role));
            QCOMPARE(role->property("nodeId").toString(), k);
            QVERIFY(clickOn(role, QStringLiteral("role-worker")) && press("Übernehmen") && gone(role));
            QCOMPARE(memberOf(shell)->role, Role::Worker);
        }
        // Rolle wieder nehmen: „Gehört zu“ auf „Kein Projekt“.
        QVERIFY(onTile(rowOf(shell)) && press("Rolle und Zugehörigkeit …") && open(role));
        QVERIFY(pick(role, QStringLiteral("nodeBox"), say("Kein Projekt")) && press("Übernehmen") && gone(role));
        QVERIFY(!memberOf(shell));
        // Übersicht über das Kürzel.
        QVERIFY(keysArrive());
        shortcut(binding(QStringLiteral("actOverview")));
        QTRY_VERIFY(overviewOpen());
        QVERIFY(sceneStill(m_win));
        shortcut(binding(QStringLiteral("actOverview")));
        QTRY_VERIFY(!overviewOpen());
        m_win->resize(1120, 760);
    }
    // --- 8 Einstellungen › Rechte der Rollen -------------------------------------------------
    {
        auto *prefs = qobject_cast<QQuickWindow *>(byId(QStringLiteral("prefs")));
        QVERIFY(prefs && QMetaObject::invokeMethod(prefs, "open", Q_ARG(QVariant, QStringLiteral("rechte")), Q_ARG(QVariant, QString())));
        QVERIFY(QTest::qWaitForWindowExposed(prefs) && sceneStill(prefs));
        // Nur die Seite selbst: Die Zeichen der Leiste daneben (MultiEffect) malt offscreen niemand.
        const auto page = [&](int height) {
            QTest::qWait(1500);
            const QImage img = prefs->grabWindow();
            const qreal d = qreal(img.width()) / prefs->width();
            return img.copy(QRectF(238 * d, 56 * d, (prefs->width() - 238) * d, height * d).toRect());
        };
        QVERIFY(save(page(290), QStringLiteral("rights")));
        QVERIFY(QMetaObject::invokeMethod(prefs, "open", Q_ARG(QVariant, QStringLiteral("rollensatz")), Q_ARG(QVariant, QString())));
        QVERIFY(sceneStill(prefs));
        QVERIFY(save(page(prefs->height() - 56), QStringLiteral("role-set-template")));
        prefs->close();
        focusMainWindow();
    }

    // --- 7 Familie auflösen: ansehen, abbrechen ----------------------------------------------
    QVERIFY(onHead(famName) || onHead(famName.toUpper()));
    QVERIFY(shot(QStringLiteral("family-menu"), QRectF(0, 0, 560, 540)));
    QVERIFY(press("Familie auflösen …") && open(removal));
    QVERIFY(dialogShot(QStringLiteral("family-dissolve"), removal));
    QVERIFY(press("Abbrechen") && gone(removal));
    QCOMPARE(tree.families().size(), 1);

    // Was den Aufbau der Bilder verändert, kommt zuletzt und ohne Bild.
    {
        // Rollensatz, der scheitert: alles zurück, der Grund steht im Dialog. Die Nahtstelle dafür wirkt nur
        // mit eigenem Profil. Das Projekt gibt es schon; der Satz ergänzt nur.
        qputenv("QTMUX_PROFILE", "manual");
        qputenv("QTMUX_ROLESET_FAIL_AT", "2");
        const auto plain = qScopeGuard([] { qunsetenv("QTMUX_PROFILE"); qunsetenv("QTMUX_ROLESET_FAIL_AT"); });
        m_win->resize(1120, 1100);   // alle Kacheln ohne Rollen
        const int count = m_windows->count(), sessions = m_sessions->count();
        const auto treeBefore = tree;
        QVERIFY(onTile(rowOf(writer)) && press("Rollensatz anlegen …") && open(roleSet));
        QTRY_VERIFY(itemNamed(roleSet->property("contentItem").value<QQuickItem *>(), QStringLiteral("runButton"))->isEnabled());
        QVERIFY(clickOn(roleSet, QStringLiteral("runButton")));
        QTRY_VERIFY(says(say("Der Rollensatz wurde zurückgenommen.")));
        QTRY_COMPARE(m_windows->count(), count);
        QCOMPARE(m_sessions->count(), sessions);
        QVERIFY(tree == treeBefore);
        QVERIFY(press("Abbrechen") && gone(roleSet));
        dropClosedTiles();
    }
    {
        // Rollenzeichen in der Übersicht auf eine Karte ziehen: erst eines, das nicht geht, dann eines, das geht.
        m_win->resize(1360, 1400);
        openOverview();
        const auto card = [&](const qtmux::Session *s) { return itemNamed(overviewItem(), QStringLiteral("card-") + s->uid()); };
        const auto carry = [&](const QString &symbol, const qtmux::Session *s, const QString &hint) {
            if (!QTest::qWaitFor([&] { return card(s) != nullptr; }) || !toastGone() || !sceneStill(m_win)) return false;
            const QPoint from = sceneCenter(itemNamed(overviewItem(), QStringLiteral("roleChip-") + symbol)), to = sceneCenter(card(s));
            if (!QRect({}, m_win->size()).contains(to)) { qWarning() << "Karte außerhalb" << to; return false; }
            QTest::mousePress(m_win, Qt::LeftButton, {}, from);
            for (int i = 1; i <= 12; ++i) { QTest::mouseMove(m_win, from + (to - from) * i / 12); QTest::qWait(10); }
            (void)QTest::qWaitFor([&] { return !overviewItem()->property("hoverText").toString().isEmpty(); });
            const QString text = overviewItem()->property("hoverText").toString();
            const bool told = text.startsWith(hint) && says(text);
            if (!told) qWarning().noquote() << "Am Zeiger steht" << text;
            QTest::mouseRelease(m_win, Qt::LeftButton, {}, to);
            return told;
        };
        QVERIFY(carry(QStringLiteral("coordinator"), sensors, say("Nicht möglich: %1", {QString()}).trimmed()));
        QVERIFY(sceneStill(m_win) && !role->property("visible").toBool());
        QCOMPARE(memberOf(sensors)->role, Role::Worker);
        QVERIFY(carry(QStringLiteral("worker"), writer, say("Loslassen: %1", {QString()}).trimmed()) && open(role));
        QCOMPARE(memberOf(writer)->role, Role::None);   // erst „Übernehmen“ ändert etwas
        QVERIFY(press("Übernehmen") && gone(role));
        QCOMPARE(memberOf(writer)->role, Role::Worker);
        closeOverview();
        m_win->resize(1120, 1100);
    }
    {
        // Befehlspalette: Projekt anlegen, Übersicht, Familie anlegen.
        QVERIFY(keysArrive());
        const auto palette = [&](const char *de) {
            QObject *pop = byId(QStringLiteral("cmdPopup"));
            if (!sceneStill(m_win)) return false;
            QTest::mouseClick(m_win, Qt::LeftButton, {}, sceneCenter(qobject_cast<QQuickItem *>(byId(QStringLiteral("cmdInput")))));
            if (!open(pop)) return false;
            const QString name = say(de).remove(QStringLiteral(" …"));
            for (const QChar c : name) {   // `typeText` kennt nur ASCII, hier steht auch „Ü“
                QTest::sendKeyEvent(QTest::Click, m_win, Qt::Key(c.toUpper().unicode()), QString(c), Qt::NoModifier);
            }
            // Den Treffer anklicken: Zu „Übersicht“ steht „Tastenkürzel-Übersicht“ darüber.
            QQuickItem *hit = nullptr;
            const auto look = [&] {
                QList<QQuickItem *> all;
                allItems(pop->property("contentItem").value<QQuickItem *>(), all);
                for (QQuickItem *i : all) if (i->isVisible() && i->property("text").toString() == say(de)) hit = i;
                return hit != nullptr;
            };
            if (!QTest::qWaitFor(look, 3000) || !sceneStill(m_win) || !look()) return false;
            QTest::mouseClick(m_win, Qt::LeftButton, {}, sceneCenter(hit));
            return gone(pop);
        };
        QVERIFY(palette("Projekt anlegen …") && open(project));
        QMetaObject::invokeMethod(project, "close");
        QVERIFY(gone(project));
        QVERIFY(palette("Übersicht"));
        QTRY_VERIFY(overviewOpen());
        closeOverview();
        QVERIFY(palette("Familie anlegen …") && open(family));
        const QString second = own("Archiv", "Archive");
        QVERIFY(enter(family, QStringLiteral("familyName"), second));
        QVERIFY(clickOn(family, QStringLiteral("familyApply")) && gone(family));
        QTRY_COMPARE(tree.families().size(), 2);
        // Untermenü „In andere Familie verschieben“.
        QVERIFY(onHead(manual) && press("In andere Familie verschieben") && pressText({second}));
        QTRY_VERIFY(tree.project(h)->familyId != f);
        QCOMPARE(tree.family(tree.project(h)->familyId)->name, second);
        QTRY_VERIFY(!nodeMenu->property("visible").toBool());
        // Projekt löschen: Die Sitzung läuft weiter, ohne Rolle.
        QVERIFY(onHead(manual) && press("Projekt löschen …") && open(removal));
        QVERIFY(clickOn(removal, QStringLiteral("projectDeleteConfirm")) && gone(removal));
        QTRY_VERIFY(!tree.project(h));
        QVERIFY(!memberOf(writer) && rowOf(writer) >= 0);
        // Familie auflösen, wirklich.
        QVERIFY(onHead(second) && press("Familie auflösen …") && open(removal));
        QVERIFY(clickOn(removal, QStringLiteral("projectDeleteConfirm")) && gone(removal));
        QTRY_COMPARE(tree.families().size(), 1);
    }
    {
        // „Rechte durchsetzen“ gilt seit dem ersten Projekt (QTMUX-213); mit der Maus aus und wieder ein.
        QCOMPARE(m_store->checkMode(), qtmux::roleaudit::Mode::Enforce);
        auto *prefs = qobject_cast<QQuickWindow *>(byId(QStringLiteral("prefs")));
        QVERIFY(QMetaObject::invokeMethod(prefs, "open", Q_ARG(QVariant, QStringLiteral("rechte")), Q_ARG(QVariant, QString())));
        QVERIFY(QTest::qWaitForWindowExposed(prefs) && sceneStill(prefs));
        QQuickItem *sw = nullptr;
        QTRY_VERIFY((sw = itemNamed(prefs->contentItem(), QStringLiteral("enforceSwitch"))) && sw->isEnabled());
        for (const auto mode : {qtmux::roleaudit::Mode::Log, qtmux::roleaudit::Mode::Enforce}) {
            QTest::mouseClick(prefs, Qt::LeftButton, {}, sceneCenter(sw));
            QTRY_COMPARE(m_store->checkMode(), mode);
            QCOMPARE(sw->property("checked").toBool(), mode == qtmux::roleaudit::Mode::Enforce);
        }
        prefs->close();
    }
    if (en) QCoreApplication::removeTranslator(&translator);
}
