#include "SavedViews.h"

#include "AgentRegistry.h"
#include "ColorScheme.h"
#include "HierarchyStore.h"
#include "HotkeyRegistry.h"
#include "InstallationId.h"
#include "PlainText.h"
#include "RoleBrief.h"
#include "SavedViewStructure.h"
#include "Session.h"
#include "VtScreen.h"
#include "Window.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJSEngine>
#include <QLocale>
#include <QScopeGuard>

namespace qtmux {

using namespace savedview;

namespace {

constexpr int kMaxSchemes = 8;     // Farbschemata, die eine Zeile beim Namen nennt
constexpr int kMaxNotes = 200;     // Zeilen in Vorschau und Bericht; der Rest steht als Zahl darunter
constexpr int kShown = 160;        // Zeichen je Pfad, Wert oder Name in einer Zeile

QString shown(const QString &text) { return plaintext::oneLine(text, kShown); }

/// Der Baum aus Main.qml (Blätter {paneId, sessionId}) als Baum der Sicht. `take` liefert die Stelle der Sitzung.
Layout layoutFrom(const QJsonObject &n, const std::function<int(const QJsonObject &)> &take)
{
    if (!n.contains(QLatin1String("children"))) return Layout::pane(take(n));
    Layout l;
    l.orientation = n.value(QLatin1String("orientation")).toInt() == Qt::Vertical ? Qt::Vertical : Qt::Horizontal;
    for (const QJsonValue &c : n.value(QLatin1String("children")).toArray()) l.children << layoutFrom(c.toObject(), take);
    for (const QJsonValue &s : n.value(QLatin1String("sizes")).toArray()) l.sizes << s.toDouble();
    if (!sizesFit(l.sizes, l.children.size())) l.sizes.clear();
    return l;
}

QJsonObject layoutJson(const Layout &l, const std::function<QJsonObject(int)> &leaf)
{
    if (l.isLeaf()) return leaf(l.leaf);
    QJsonArray kids, sizes;
    for (const Layout &c : l.children) kids << layoutJson(c, leaf);
    for (double s : l.sizes) sizes << s;
    QJsonObject o{{QStringLiteral("orientation"), int(l.orientation)}, {QStringLiteral("children"), kids}};
    if (!sizes.isEmpty()) o.insert(QStringLiteral("sizes"), sizes);
    return o;
}

/// Mit dem, was wirklich angelegt wurde: `made[i]` die Kennung im Programm, unter 0 = nicht.
QList<int> positionsOf(const QList<int> &made)
{
    QList<int> out;
    int next = 0;
    for (int id : made) out << (id < 0 ? -1 : next++);
    return out;
}

}  // namespace

struct SavedViews::Prepared {
    bool ok = false;
    QString message;
    SavedView view;
    Plan plan;
    SettingsComparison settings;
    QVariantList look;          ///< Ansicht des Fensters, die anders ist: {label, here, there}
    QList<QPair<QString, int>> sameTalk;   ///< Sitzung und Fenster: könnte dasselbe Gespräch bekommen wie eine andere
    QString structure;
    QString stamp;
};

namespace {
QString &testFolder()
{
    static QString dir;
    return dir;
}
QString installationFile() { return testFolder().isEmpty() ? installationIdFile() : testFolder() + QStringLiteral("/installation-id"); }
}  // namespace

void SavedViews::setFolderForTest(const QString &dir) { testFolder() = dir; }

SavedViews::SavedViews(QObject *parent)
    : QObject(parent), m_store(testFolder().isEmpty() ? SavedViewStore::profileFolder() : testFolder() + QStringLiteral("/views"))
{
}

QVariantMap SavedViews::state() const
{
    return m_state.isCallable() ? m_state.call().toVariant().toMap() : QVariantMap();
}

QVariant SavedViews::settingHere(const QVariantMap &state, const QString &key) const
{
    const QVariantMap now = state.value("settings").toMap();
    if (now.contains(key)) return now.value(key);
    return m_settings ? m_settings->valueFor(key) : QVariant();
}

QVariantMap SavedViews::list() const
{
    const QString installation = installationId(installationFile()).id;
    const ViewList all = m_store.list();
    QVariantList entries;
    for (const ViewInfo &v : all.views)
        entries << QVariantMap{{"file", v.fileName}, {"id", v.id}, {"name", v.status.ok() ? v.name : shown(v.fileName)},
                               {"when", QDateTime::fromMSecsSinceEpoch(v.createdMs)}, {"windows", v.windows}, {"sessions", v.sessions},
                               {"history", v.hasHistory}, {"foreign", v.status.ok() && (installation.isEmpty() || v.installation != installation)},
                               {"readable", v.status.ok()}, {"problem", v.status.message}};
    return {{"entries", entries}, {"skipped", all.skipped}};
}

QString SavedViews::rename(const QString &id, const QString &name) const { return m_store.rename(id, name.trimmed()).message; }
QString SavedViews::remove(const QString &file) const { return m_store.remove(file).message; }

// --- Speichern ----------------------------------------------------------------------------------------------

QVariantMap SavedViews::save(const QString &nameIn, bool withHistory, const QString &replaceId, bool asNew, const QString &stamp)
{
    const auto failed = [](const QString &why) { return QVariantMap{{"ok", false}, {"message", why}}; };
    const QString name = nameIn.trimmed();
    if (const QString why = savedview::nameProblem(name); !why.isEmpty()) return failed(why);
    if (!m_sessions) return failed(tr("Es ist nichts offen, was sich speichern ließe."));
    const InstallationId here = installationId(installationFile());
    if (!here.ok()) return failed(here.message);

    // Ein vorhandener Name: Nur der Mensch entscheidet. Gefragt wird nach dem Stand auf der Platte, auch beim Ersetzen.
    const bool replaces = !asNew && !replaceId.isEmpty();
    const auto question = [&](const ViewList &all) -> QVariantMap {
        const ViewInfo *same = nullptr;
        for (const ViewInfo &v : all.views) {
            if (!v.status.ok() || v.name.compare(name, Qt::CaseInsensitive) != 0) continue;
            if (!same || v.id == replaceId) same = &v;       // gibt es zwei, geht es weiter um die, nach der gefragt war
        }
        if (same)
            return {{"ok", false}, {"exists", same->id}, {"existsForeign", same->installation != here.id}, {"existsStamp", same->stamp},
                    {"existsWhen", QDateTime::fromMSecsSinceEpoch(same->createdMs)},
                    {"message", replaces ? tr("Inzwischen hat sich etwas geändert. Es ist nichts überschrieben.") : QString()}};
        if (replaces) return failed(tr("Die Sicht, die Sie ersetzen wollten, wurde inzwischen umbenannt oder gelöscht, oder sie ist nicht lesbar. Es ist nichts überschrieben."));
        return {};
    };
    if (!asNew) {
        const ViewList all = m_store.list();
        const bool asked = replaces && std::any_of(all.views.cbegin(), all.views.cend(), [&](const ViewInfo &v) {
            return v.status.ok() && v.id == replaceId && v.installation == here.id && v.stamp == stamp && v.name.compare(name, Qt::CaseInsensitive) == 0;
        });
        if (const QVariantMap q = question(all); !asked && !q.isEmpty()) return q;
    }

    const QVariantMap st = state();
    SavedView v;
    v.id = replaces ? replaceId : newId();
    v.name = name;
    v.createdMs = QDateTime::currentMSecsSinceEpoch();
    v.installation = here.id;
    v.appearance.sidebarWidth = st.value("sidebarWidth").toInt();
    v.appearance.sidebarCollapsed = st.value("sidebarCollapsed").toBool();
    v.appearance.statusBarVisible = st.value("statusBarVisible").toBool();
    v.appearance.collapsedGroups = st.value("collapsedGroups").toStringList();
    v.appearance.geometry = QRect(st.value("x").toInt(), st.value("y").toInt(), st.value("width").toInt(), st.value("height").toInt());

    QStringList omitted;
    const HierarchyStore *hs = HierarchyStore::instance();
    const bool unknown = hs && hs->structureUnknown();
    if (hs && !unknown) v.structure = hs->hierarchy();
    if (hs) v.rights = Rights{hs->checkMode(), hs->unknownCaller()};
    if (unknown) omitted << tr("Familien, Projekte und Rollen sind nicht geladen. Die Sicht enthält sie nicht.");

    const QVariantList windows = st.value("windows").toList();
    for (int i = 0; i < windows.size(); ++i) {
        const QVariantMap in = windows.at(i).toMap();
        SavedWindow w;
        w.name = in.value("name").toString();
        w.group = in.value("group").toString();
        const int activePane = in.value("activePaneId").toInt();
        QList<int> newIndex;
        const Layout whole = layoutFrom(QJsonDocument::fromJson(in.value("layoutJson").toString().toUtf8()).object(), [&](const QJsonObject &leaf) {
            const int at = int(newIndex.size());
            const int row = m_sessions->rowForId(leaf.value(QLatin1String("sessionId")).toInt(-1));
            const Session *s = row >= 0 ? qobject_cast<Session *>(m_sessions->sessionAt(row)) : nullptr;
            auto entry = s ? sessionFromConfig(m_sessions->sessionConfig(row)) : std::nullopt;
            if (!entry) {
                if (s) omitted << tr("Fenster „%1“: Diese Art von Sitzung lässt sich nicht speichern.").arg(shown(w.name));
                newIndex << -1;
                return at;
            }
            if (hs && !unknown)
                if (const auto m = hs->hierarchy().membershipOf(entry->uid)) {
                    entry->node = m->node;
                    entry->role = m->role;
                    entry->reviewProfile = m->reviewProfile;
                }
            if (withHistory) entry->history = m_sessions->historyOf(row, limits::kMaxHistoryBytes);
            if (leaf.value(QLatin1String("paneId")).toInt() == activePane) w.activeSession = int(w.sessions.size());
            newIndex << int(w.sessions.size());
            w.sessions << *entry;
            return at;
        });
        const auto layout = reducedLayout(whole, newIndex);
        if (!layout) continue;
        w.layout = *layout;
        if (i == st.value("activeWindow").toInt()) v.activeWindow = int(v.windows.size());
        v.windows << w;
    }
    if (v.windows.isEmpty()) return failed(tr("Es ist nichts offen, was sich speichern ließe."));
    if (m_settings) v.settings = settingsToSave(m_settings->exportableKeys() + st.value("settings").toMap().keys(), [&](const QString &k) { return settingHere(st, k); });

    const StoreResult r = m_store.save(v, replaces ? stamp : QString());
    if (r.error == StoreResult::Error::Changed) return question(m_store.list());
    if (!r.ok()) return failed(r.message);
    for (const Omission &o : r.view.omitted) {
        const QString what = o.what == Omission::What::Setting ? tr("Die Einstellung „%1“ fehlt.").arg(shown(o.key))
                           : o.what == Omission::What::History ? tr("Fenster „%1“: Der Verlauf eines Bereichs fehlt.").arg(shown(o.window))
                                                               : tr("Fenster „%1“: Eine Sitzung fehlt.").arg(shown(o.window));
        omitted << what + QLatin1Char(' ') + o.message;
    }
    return {{"ok", true}, {"id", v.id}, {"omitted", omitted}};
}

// --- Vorschau -----------------------------------------------------------------------------------------------

namespace {

QString onOff(bool on) { return on ? SavedViews::tr("an") : SavedViews::tr("aus"); }

QString actionName(const QString &action, QJSValue &actionLabel)
{
    const QString label = actionLabel.isCallable() ? actionLabel.call({action}).toString() : QString();
    return label.isEmpty() ? shown(action) : label;
}

QString settingLabel(const QString &key, QJSValue &actionLabel)
{
    static const QHash<QString, const char *> names{
        {QStringLiteral("ui/language"), QT_TRANSLATE_NOOP("qtmux::SavedViews", "Sprache")},
        {QStringLiteral("ui/themeMode"), QT_TRANSLATE_NOOP("qtmux::SavedViews", "Design")},
        {QStringLiteral("window/terminalFontFamily"), QT_TRANSLATE_NOOP("qtmux::SavedViews", "Schriftart")},
        {QStringLiteral("window/terminalFontSize"), QT_TRANSLATE_NOOP("qtmux::SavedViews", "Schriftgröße")},
        {QStringLiteral("window/terminalLigatures"), QT_TRANSLATE_NOOP("qtmux::SavedViews", "Programmier-Ligaturen")},
        {QStringLiteral("window/terminalGpuRendering"), QT_TRANSLATE_NOOP("qtmux::SavedViews", "GPU-Glyph-Atlas")},
        {QStringLiteral("window/announceHyperlinks"), QT_TRANSLATE_NOOP("qtmux::SavedViews", "Programmen melden, dass QTmux Hyperlinks versteht")},
        {QStringLiteral("window/copyOnSelect"), QT_TRANSLATE_NOOP("qtmux::SavedViews", "Auswahl automatisch kopieren")},
        {QStringLiteral("window/rightClickPaste"), QT_TRANSLATE_NOOP("qtmux::SavedViews", "Rechtsklick fügt ein")},
        {QStringLiteral("window/pasteWarnMultiline"), QT_TRANSLATE_NOOP("qtmux::SavedViews", "Vor mehrzeiligem Einfügen warnen")},
        {QStringLiteral("window/confirmClose"), QT_TRANSLATE_NOOP("qtmux::SavedViews", "Vor dem Schließen nachfragen")},
        {QStringLiteral("window/altScrollMode"), QT_TRANSLATE_NOOP("qtmux::SavedViews", "Mausrad in Vollbild-Anwendungen")},
        {QStringLiteral("window/appClipboardWrite"), QT_TRANSLATE_NOOP("qtmux::SavedViews", "Programme dürfen die Zwischenablage füllen")},
        {QStringLiteral("colorSchemes/dark"), QT_TRANSLATE_NOOP("qtmux::SavedViews", "Farbschema (Dunkel)")},
        {QStringLiteral("colorSchemes/light"), QT_TRANSLATE_NOOP("qtmux::SavedViews", "Farbschema (Hell)")},
        {QStringLiteral("colorSchemes/imported"), QT_TRANSLATE_NOOP("qtmux::SavedViews", "Eigene Farbschemata")}};
    if (const char *n = names.value(key, nullptr)) return SavedViews::tr(n);
    if (key.startsWith(QLatin1String("hotkeys/"))) {
        return SavedViews::tr("Tastenkürzel „%1“").arg(actionName(key.mid(8), actionLabel));
    }
    return shown(key);
}

QString settingText(const QString &key, const QJsonValue &v)
{
    if (v.isUndefined() || (v.isString() && v.toString().isEmpty())) return SavedViews::tr("Vorgabe des Systems");
    if (v.isBool()) return onOff(v.toBool());
    if (key == QLatin1String("window/confirmClose"))
        return v.toInt() == 0 ? SavedViews::tr("immer") : v.toInt() == 1 ? SavedViews::tr("nur wenn etwas läuft") : SavedViews::tr("nie");
    if (key == QLatin1String("ui/themeMode"))
        return v.toInt() == 1 ? SavedViews::tr("hell") : v.toInt() == 2 ? SavedViews::tr("dunkel") : SavedViews::tr("wie das System");
    if (key == QLatin1String("window/altScrollMode")) return v.toInt() == 0 ? SavedViews::tr("Nur auf Anforderung") : SavedViews::tr("Immer");
    if (key == QLatin1String("ui/language")) return v.toString() == QLatin1String("de") ? QStringLiteral("Deutsch") : QStringLiteral("English");
    if (v.isDouble()) return QString::number(v.toInt());
    return shown(v.toString());
}

}  // namespace

SavedViews::Prepared SavedViews::prepare(const QString &id, bool startAgents) const
{
    Prepared p;
    const InstallationId here = installationId(installationFile());
    if (const StoreResult r = m_store.load(id, &p.view); !r.ok()) {
        p.message = r.message;
        return p;
    }
    if (!here.ok()) {
        p.message = here.message;
        return p;
    }
    if (isForeign(p.view, here.id)) {
        p.plan.foreign = true;
        p.message = tr("Diese Sicht stammt von einer anderen Installation von QTmux. Hier lässt sie sich noch nicht wiederherstellen.");
        return p;
    }
    if (!m_sessions || !m_windows) return p;

    const HierarchyStore *hs = HierarchyStore::instance();
    PlanInput in;
    for (const Session *s : m_sessions->sessions()) in.running << RunningSession{s->uid(), s->agentId(), s->agentSessionRef()};
    if (hs) in.structure = hs->hierarchy();
    QHash<QString, bool> asked;   // je Ordner eine Frage: Ein Netzlaufwerk oder ein fehlendes Laufwerk antwortet langsam
    in.directoryExists = [&asked](const QString &dir) {
        const auto it = asked.constFind(dir);
        return it != asked.cend() ? *it : *asked.insert(dir, QFileInfo(dir).isDir());
    };
    in.startAgents = startAgents;
    in.installation = here.id;
    p.plan = planRestore(p.view, in);

    // `codex resume --last` und Ähnliches: Welches Gespräch das ist, entscheidet erst der Agent. Zwei im selben Ordner,
    // auch eine laufende, können dasselbe bekommen; QTmux kann das nur sagen.
    const auto spot = [](const QString &agent, const QString &host, const QString &dir) { return agent + u'\n' + host + u'\n' + dir; };
    QHash<QString, int> agentsAt;
    QList<QPair<QString, QPair<QString, int>>> choosing;
    for (const Session *s : m_sessions->sessions()) {
        if (s->agentId().isEmpty()) continue;
        const QVariantMap c = m_sessions->sessionConfig(m_sessions->rowForId(s->id()));
        ++agentsAt[spot(s->agentId(), c.value("host").toString(), c.value("workingDir").toString())];
    }
    for (const PlannedWindow &w : p.plan.windows)
        for (const PlannedPane &pane : w.panes) {
            const SessionEntry &s = pane.session;
            const QString line = s.agentCommand.isEmpty() ? s.program : s.agentCommand;
            const AgentInfo *agent = pane.startAgent ? AgentRegistry::detect(line) : nullptr;
            if (!agent) continue;
            const QString at = spot(agent->id, s.host, s.workingDir);
            ++agentsAt[at];
            if (s.agentSessionRef.isEmpty() && AgentRegistry::conversationInLine(line).kind == LineConversation::Kind::Chosen)
                choosing << qMakePair(at, qMakePair(s.uid, w.source));
        }
    for (const auto &[at, who] : std::as_const(choosing))
        if (agentsAt.value(at) > 1) p.sameTalk << who;

    SettingRules rules{HotkeyRegistry::instance()->actionIds(), ColorSchemeRegistry::instance()->names(), {}};
    for (const QString &action : std::as_const(rules.actions)) rules.keys.insert(action, HotkeyRegistry::instance()->sequence(action));
    const QVariantMap st = state();
    p.settings = compareSettings(p.view, [&](const QString &k) { return settingHere(st, k); }, rules, false);

    const Appearance &a = p.view.appearance;
    const auto differs = [&p](const QString &label, const QString &now, const QString &then) {
        if (now != then) p.look << QVariantMap{{"label", label}, {"here", now}, {"there", then}};
    };
    const auto size = [](const QSize &s) { return tr("%1 × %2").arg(s.width()).arg(s.height()); };
    if (a.sidebarWidth > 0) differs(tr("Breite der Seitenleiste"), QString::number(st.value("sidebarWidth").toInt()), QString::number(a.sidebarWidth));
    differs(tr("Seitenleiste eingeklappt"), onOff(st.value("sidebarCollapsed").toBool()), onOff(a.sidebarCollapsed));
    differs(tr("Statusleiste"), onOff(st.value("statusBarVisible").toBool()), onOff(a.statusBarVisible));
    if (!a.geometry.isEmpty()) differs(tr("Größe des Fensters"), size(QSize(st.value("width").toInt(), st.value("height").toInt())), size(a.geometry.size()));
    QStringList foldedHere = st.value("collapsedGroups").toStringList(), foldedThere = a.collapsedGroups;
    foldedHere.sort();
    foldedThere.sort();
    if (foldedHere != foldedThere)
        p.look << QVariantMap{{"label", tr("Eingeklappte Gruppen")}, {"here", QString::number(foldedHere.size())}, {"there", QString::number(foldedThere.size())}};

    if (hs && hs->structureUnknown()) {
        p.structure = tr("Familien, Projekte und Rollen sind nicht geladen. Neue Sitzungen kommen deshalb ohne Rolle.");
    } else if (hs) {
        StructureInput si;
        si.here = hs->hierarchy();
        si.rights = Rights{hs->checkMode(), hs->unknownCaller()};
        const StructureComparison c = compareStructure(p.view, si);
        const auto other = [](const auto &x) { return x.match != Match::Equal; };
        if (std::any_of(c.families.begin(), c.families.end(), other) || std::any_of(c.projects.begin(), c.projects.end(), other))
            p.structure = tr("Familien oder Projekte waren beim Speichern anders. Daran ändert das Wiederherstellen nichts.");
        if (c.rights.relation != RightsComparison::Relation::Same && c.rights.relation != RightsComparison::Relation::NotSaved)
            p.structure += (p.structure.isEmpty() ? QString() : QStringLiteral(" ")) + tr("Die Rechte waren beim Speichern anders eingestellt. Auch sie bleiben, wie sie sind.");
    }

    // Der Stempel deckt alles, was die Vorschau zeigt und was danach geschieht; die Nummern neuer Fenster zählen nicht.
    QCryptographicHash hash(QCryptographicHash::Sha256);
    const auto add = [&hash](const QByteArray &part) { hash.addData(QByteArray::number(part.size()) + ':' + part); };
    add(p.view.id.toUtf8() + QByteArray::number(p.view.createdMs) + p.view.name.toUtf8());
    add(p.plan.kept.join(u',').toUtf8());
    for (const PlannedWindow &w : p.plan.windows) {
        add(QByteArray::number(w.source) + w.name.toUtf8() + '/' + w.group.toUtf8());
        for (const PlannedPane &pane : w.panes) {
            QJsonObject o = QJsonObject::fromVariantMap(sessionToConfig(pane.session));
            o.insert(QStringLiteral("start"), pane.startAgent);
            o.insert(QStringLiteral("post"), pane.session.node ? pane.session.node->id + u'/' + hierarchy::roleKey(pane.session.role) : QString());
            add(QJsonDocument(o).toJson(QJsonDocument::Compact) + QByteArray::number(pane.session.history.size()));
        }
    }
    for (const auto &[uid, window] : std::as_const(p.sameTalk)) add("=" + uid.toUtf8());
    for (const Note &n : p.plan.notes) add(n.sessionUid.toUtf8() + QByteArray::number(int(n.reason)) + n.detail.toUtf8());
    for (const SettingDifference &d : p.settings.differences) add(QJsonDocument(QJsonArray{d.key, d.here, d.there}).toJson(QJsonDocument::Compact));
    for (const KeysTaken &t : p.settings.keysTaken) add(t.key.toUtf8() + '=' + t.action.toUtf8());
    add(QJsonDocument(QJsonArray::fromVariantList(p.look)).toJson(QJsonDocument::Compact));
    add(p.structure.toUtf8());
    p.stamp = QString::fromLatin1(hash.result().toHex());
    p.ok = true;
    return p;
}

QString SavedViews::sessionPlace(const Prepared &p, const QString &uid, int window) const
{
    const SavedWindow *w = window >= 0 && window < p.view.windows.size() ? &p.view.windows.at(window) : nullptr;
    QStringList parts;
    if (w) parts << (w->name.isEmpty() ? tr("Fenster ohne Namen") : tr("Fenster „%1“").arg(shown(w->name)));
    if (w)
        for (const SessionEntry &s : w->sessions) {
            if (s.uid != uid) continue;
            if (!s.agentId.isEmpty()) parts << shown(s.agentId);
            if (!s.host.isEmpty()) parts << shown(s.host);
            else if (!s.serialPort.isEmpty()) parts << shown(s.serialPort);
            else if (!s.workingDir.isEmpty()) parts << shown(s.workingDir);
            break;
        }
    return parts.join(QStringLiteral(" · "));
}

QVariantList SavedViews::noteRows(const Prepared &p, int most) const
{
    // Womit eine andere Sitzung gemeint ist: die Nummer, wenn sie läuft, sonst nichts Erfundenes.
    const auto number = [this](const QString &uid) {
        for (const Session *s : m_sessions->sessions())
            if (s->uid() == uid) return tr("Sitzung #%1").arg(s->id());
        return tr("eine andere Sitzung dieser Sicht");
    };
    QVariantList rows;
    for (const Note &n : p.plan.notes) {
        if (rows.size() >= most) break;
        QString t;
        switch (n.reason) {
        case Reason::DirectoryMissing: t = tr("Wird nicht angelegt: Das Verzeichnis gibt es nicht."); break;
        case Reason::DuplicateSession: t = tr("Wird nicht angelegt: Diese Sitzung steht schon weiter vorn in der Sicht."); break;
        case Reason::ConversationRunning: t = tr("Kommt ohne Agent: Sein Gespräch läuft schon (%1).").arg(number(n.detail)); break;
        case Reason::ConversationTwice: t = tr("Kommt ohne Agent: Sein Gespräch bekommt eine andere Sitzung dieser Sicht."); break;
        case Reason::StartLineUnknown: t = tr("Kommt ohne Agent: QTmux weiß nicht, womit er gestartet wurde."); break;
        case Reason::ConversationElsewhere:
        case Reason::ConversationInLine:
        case Reason::ConversationUnknown: t = tr("Der Agent beginnt ein neues Gespräch."); break;
        case Reason::NodeMissing: t = tr("Kommt ohne Rolle: Das Projekt oder die Familie gibt es hier nicht."); break;
        case Reason::RoleMisplaced: t = tr("Kommt ohne Rolle: An dieser Stelle gibt es die Rolle nicht."); break;
        case Reason::RoleTaken: t = tr("Kommt ohne Rolle: Sie ist schon vergeben (%1).").arg(number(n.detail)); break;
        case Reason::RoleDiffersHere: t = tr("Behält die Rolle, die sie im Aufbau hier hat; in der Sicht steht eine andere."); break;
        case Reason::NetworkPath: t = tr("Liegt auf einem anderen Rechner; geprüft hat QTmux das nicht."); break;
        }
        rows << QVariantMap{{"where", sessionPlace(p, n.sessionUid, n.window)}, {"text", t}, {"prevents", preventsSession(n.reason)}};
    }
    for (const auto &[uid, window] : p.sameTalk) {
        if (rows.size() >= most) break;
        rows << QVariantMap{{"where", sessionPlace(p, uid, window)}, {"prevents", false},
                            {"text", tr("Die Startzeile wählt ihr Gespräch selbst. Eine andere Sitzung mit diesem Agenten im selben Ordner kann dasselbe bekommen.")}};
    }
    return rows;
}

QVariantMap SavedViews::described(const Prepared &p) const
{
    QVariantMap out{{"ok", p.ok}, {"message", p.message}, {"stamp", p.stamp}, {"id", p.view.id}, {"name", p.view.name},
                    {"when", QDateTime::fromMSecsSinceEpoch(p.view.createdMs)}, {"foreign", p.plan.foreign}};
    if (!p.ok) return out;
    int create = 0;
    for (const PlannedWindow &w : p.plan.windows) create += int(w.panes.size());
    const int impossible = int(std::count_if(p.plan.notes.begin(), p.plan.notes.end(), [](const Note &n) { return preventsSession(n.reason); }));
    QVariantList look = p.look, protection, unusable;
    for (const SettingDifference &d : p.settings.differences) {
        QVariantMap row{{"key", d.key}, {"label", settingLabel(d.key, m_actionLabel)}, {"here", settingText(d.key, d.here)}, {"there", settingText(d.key, d.there)}};
        if (!d.added.isEmpty()) {
            QStringList names;
            for (const QString &n : d.added.first(std::min<qsizetype>(d.added.size(), kMaxSchemes))) names << tr("„%1“").arg(shown(n));
            if (d.added.size() > kMaxSchemes) names << tr("%1 weitere").arg(d.added.size() - kMaxSchemes);
            look << QVariantMap{{"key", d.key}, {"text", tr("Eigene Farbschemata kommen dazu: %1").arg(names.join(QStringLiteral(", ")))}};
            continue;
        }
        if (isProtection(d.key)) {
            row.insert("weaker", d.warn);
            protection << row;
        } else {
            look << row;
        }
    }
    for (const Omission &o : p.settings.unusable) unusable << settingLabel(o.key, m_actionLabel) + QStringLiteral(": ") + o.message;
    for (const KeysTaken &t : p.settings.keysTaken)
        unusable << tr("%1 bleibt, wie es ist: Das Kürzel der Sicht gehört hier zu „%2“.")
                        .arg(settingLabel(t.key, m_actionLabel), actionName(t.action, m_actionLabel));
    out.insert({{"running", p.plan.kept.size()}, {"create", create}, {"impossible", impossible}, {"notes", noteRows(p, kMaxNotes)},
                {"moreNotes", std::max<qsizetype>(0, p.plan.notes.size() + p.sameTalk.size() - kMaxNotes)}, {"look", look}, {"protection", protection},
                {"unusable", unusable}, {"structure", p.structure}});
    return out;
}

QVariantMap SavedViews::preview(const QString &id, bool startAgents) const { return described(prepare(id, startAgents)); }

// --- Wiederherstellen ---------------------------------------------------------------------------------------

QVariantMap SavedViews::restore(const QString &id, const QString &stamp, bool startAgents, bool look, const QStringList &protection)
{
    const Prepared p = prepare(id, startAgents);
    if (!p.ok || p.stamp != stamp || !m_create.isCallable()) return {{"changed", true}, {"preview", described(p)}};

    const QVariantList notes = noteRows(p, kMaxNotes);   // vor dem Anlegen: Die Nummern nennen, was jetzt läuft
    HierarchyStore *hs = HierarchyStore::instance();
    int paneId = state().value("nextPaneId").toInt();
    QStringList failed;
    QVariantList ids;
    QVariantList ownTalk;   // Sitzungen, deren Startzeile ihr Gespräch selbst wählt: Ein neues beginnt dort nicht
    int windows = 0;
    {
        m_sessions->setRestoring(true);
        const auto done = qScopeGuard([this] { m_sessions->setRestoring(false); });
        for (const PlannedWindow &w : p.plan.windows) {
            QList<int> made, panes;
            for (const PlannedPane &pane : w.panes) {
                const SessionEntry &s = pane.session;
                const auto place = [&] { return sessionPlace(p, s.uid, w.source); };
                // Zugehörigkeit VOR dem Start, wie beim Rollensatz: Der Agent verbindet sich gleich.
                bool joined = false;
                if (hs && s.node && !hs->hierarchy().membershipOf(s.uid)) {
                    QString why;
                    joined = hs->setMembership({s.uid, *s.node, s.role, s.reviewProfile}, &why);
                    if (!joined) failed << place() + QStringLiteral(": ") + tr("Die Rolle fehlt.") + QLatin1Char(' ') + why;
                    else if (pane.startAgent) hs->expectStartBrief(s.uid);
                }
                QJSEngine *engine = qjsEngine(this);
                const int row = m_create.call({engine->toScriptValue(sessionToConfig(s)), pane.startAgent}).toInt();
                Session *created = row >= 0 ? qobject_cast<Session *>(m_sessions->sessionAt(row)) : nullptr;
                if (!created || created->uid() != s.uid) {
                    if (joined) hs->clearMembership(s.uid);
                    failed << place() + QStringLiteral(": ") + tr("Die Sitzung ließ sich nicht anlegen.");
                    made << -1;
                    continue;
                }
                // Vor der ersten Ausgabe, darum gleich hier.
                m_sessions->giveHistory(row, s.history, QDateTime::fromMSecsSinceEpoch(p.view.createdMs));
                const QString line = s.agentCommand.isEmpty() ? s.program : s.agentCommand;
                if (pane.startAgent && s.agentSessionRef.isEmpty() && AgentRegistry::conversationInLine(line).kind == LineConversation::Kind::Chosen)
                    ownTalk << created->id();
                made << created->id();
                panes << paneId++;
                ids << created->id();
            }
            const auto layout = reducedLayout(w.layout, positionsOf(made));
            if (!layout) continue;
            QList<int> real = made;
            real.removeAll(-1);
            const int row = m_windows->createWindow(w.name);
            auto *win = qobject_cast<Window *>(m_windows->windowAt(row));
            win->setGroup(w.group);
            win->setLayoutJson(QString::fromUtf8(QJsonDocument(layoutJson(*layout, [&](int i) {
                return QJsonObject{{QStringLiteral("paneId"), panes.at(i)}, {QStringLiteral("sessionId"), real.at(i)}};
            })).toJson(QJsonDocument::Compact)));
            const int active = positionsOf(made).value(w.activePane, -1);
            win->setActivePaneId(panes.at(std::max(0, active)));
            for (int sid : real) m_sessions->sessionById(sid)->setWindowId(win->id());
            ++windows;
        }
    }
    m_windows->normalizeGroups();

    QVariantMap values;
    for (const SettingDifference &d : p.settings.differences)
        if (isProtection(d.key) ? protection.contains(d.key) : look)
            values.insert(d.key, d.there.isArray() ? QVariant(d.there.toVariant().toStringList()) : d.there.toVariant());
    const qsizetype written = m_settings && !values.isEmpty() ? m_settings->writeValues(values).size() : 0;
    if (written != values.size()) failed << tr("Ein Teil der Einstellungen ließ sich nicht übernehmen.");

    int focus = -1;
    for (const Session *s : m_sessions->sessions())
        if (s->uid() == p.plan.focusSession) focus = s->id();
    const Appearance &a = p.view.appearance;
    return {{"done", true}, {"name", p.view.name}, {"windows", windows}, {"sessions", ids.size()}, {"sessionIds", ids}, {"ownTalk", ownTalk}, {"running", p.plan.kept.size()},
            {"notes", notes}, {"moreNotes", std::max<qsizetype>(0, p.plan.notes.size() + p.sameTalk.size() - kMaxNotes)}, {"failed", failed}, {"settings", written},
            {"focusSession", focus}, {"nextPaneId", paneId},
            {"look", !look ? QVariantMap()
                           : QVariantMap{{"sidebarWidth", a.sidebarWidth}, {"sidebarCollapsed", a.sidebarCollapsed}, {"statusBarVisible", a.statusBarVisible},
                                         {"collapsedGroups", a.collapsedGroups}, {"width", a.geometry.width()}, {"height", a.geometry.height()}}}};
}

}  // namespace qtmux
