// Gespeicherte Sichten auf einem anderen Rechner (QTMUX-210): Datei sichern und einlesen, Ordner ersetzen, Aufbau und
// Rechte vergleichen, und im Wortlaut nennen, was eine fremde Sicht täte. Ausgeführt wird allein in `SavedViews::restore`.
#include "SavedViewsPrepared.h"

#include "AgentRegistry.h"
#include "FamilySetup.h"
#include "HierarchyStore.h"
#include "HistoryDump.h"
#include "InstallationId.h"
#include "PlainText.h"
#include "ProjectSettingsDraft.h"
#include "RoleBrief.h"
#include "RoleRights.h"
#include "TaskBookStore.h"
#include "VtScreen.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSettings>

namespace qtmux {

using namespace savedview;
using namespace viewtravel;

namespace viewtravel {

namespace {
constexpr int kShown = 160;             // Zeichen je Pfad, Wert oder Name in einer Zeile
constexpr int kMaxGroups = 100;         // Zeilen mit fehlenden Ordnern
constexpr int kMaxFolders = 20;         // Ordner je Zeile
const QString kFromFileKey = QStringLiteral("views/fromFile");
}  // namespace

QString shown(const QString &text) { return plaintext::oneLine(text, kShown); }

Folders::Spending::Spending(Folders *f) : folders(f->m_clock.isValid() ? nullptr : f)
{
    if (folders) folders->m_clock.start();
}

Folders::Spending::~Spending()
{
    if (!folders) return;
    folders->m_spentNs += folders->m_clock.nsecsElapsed();
    folders->m_clock.invalidate();
}

bool Folders::spent()
{
    if (limited && m_spentNs + (m_clock.isValid() ? m_clock.nsecsElapsed() : 0) > qint64(s_patienceMs) * 1000 * 1000) gaveUp = true;
    return gaveUp;
}

bool Folders::ask(const QString &path)
{
    if (spent()) return false;
    ++asked;
    return QFileInfo(path).isDir();
}

QString Folders::cleaned(const QString &path) { return QDir::cleanPath(QDir::fromNativeSeparators(path)); }
qsizetype Folders::rootOf(const QString &clean) { return std::min<qsizetype>(clean.size(), systemOf(clean) == PathSystem::Windows ? 3 : 1); }

/// Wohin eine Verknüpfung am Ende führt, auch über weitere; leer, wenn es keine ist.
static QString linkTarget(QString path)
{
    QString target;
    for (int i = 0; i < 40; ++i) {
        const QFileInfo fi(path);
        if (!fi.isSymLink()) break;
        path = target = QDir::cleanPath(fi.symLinkTarget());
        if (reachesOut(target, true)) break;
    }
    return target;
}

/// `..` als eigener Ordner, nicht als Teil eines Namens.
static bool wayBack(const QString &path)
{
    for (const QStringView name : QStringView(path).tokenize(u'/'))
        if (name == u"..") return true;
    return false;
}

qsizetype Folders::firstMissing(const QString &clean)
{
    int above = 0;
    /// Gibt es die Stufe `name`, deren Pfad bei `end` endet? Merkt sich die Antwort unter der Stufe darüber.
    const auto down = [&](const QString &name, qsizetype end) {
        const std::pair<int, QString> step{above, name};
        auto it = m_steps.constFind(step);
        if (it == m_steps.cend()) {
            // Von außen: Eine Verknüpfung kann nach `/net/` führen, unter Linux auch `/proc/self/root`. Ihr Ziel nennt
            // das System, ohne dort nachzusehen.
            const QString target = limited ? linkTarget(clean.first(end)) : QString();
            if (reachesOut(target, limited)) return false;
            const bool there = ask(clean.first(end));
            if (gaveUp) return false;
            it = m_steps.insert(step, there ? ++m_stepCount : -1);
            if (there && !target.isEmpty()) m_links.insert(m_stepCount, target);
        }
        above = *it;
        if (above <= 0 || !limited) return above > 0;
        const auto link = m_links.constFind(above);
        return link == m_links.cend() || !reachesOut(QDir::cleanPath(*link + clean.mid(end)), true);
    };
    const auto endOf = [&](qsizetype start) {
        const qsizetype at = clean.indexOf(u'/', start);
        return at < 0 ? clean.size() : at;
    };
    const qsizetype root = rootOf(clean);
    if (!down(clean.first(root), root)) return endOf(root);     // Laufwerk fehlt: genannt wird der erste Ordner darauf
    for (qsizetype start = root; start < clean.size();) {
        const qsizetype end = endOf(start);
        if (!down(clean.mid(start, end - start), end)) return end;
        start = end + 1;
    }
    return -1;
}

bool Folders::exists(const QString &path)
{
    if (path.isEmpty() || !mayAsk(path)) return false;
    const Spending spending(this);
    if (spent()) return false;
    const QString clean = cleaned(path);
    if (firstMissing(clean) >= 0) return false;
    if (!wayBack(QDir::fromNativeSeparators(path))) return true;
    if (limited) return false;      // von außen nicht: Wohin es unterwegs führt, sähe erst das System
    // Hinter einer Verknüpfung führt `..` woandershin, als der Text sagt: Das System fragen.
    if (const auto it = m_roundabout.constFind(path); it != m_roundabout.cend()) return *it;
    const bool there = ask(path);
    if (!gaveUp) m_roundabout.insert(path, there);
    return there;
}

QString Folders::normalized(const QString &path)
{
    if (const auto it = m_normalized.constFind(path); it != m_normalized.cend()) return *it;
    const Spending spending(this);
    const QString clean = cleaned(path);
    if (!mayAsk(path) || spent()) return clean;
    QString out;
    if (exists(path)) {
        out = hierarchy::diskNormalizer(path);
    } else {
        // Wie `gitrepo::normalizePath` bei einem Pfad, den es nicht gibt: den vorhandenen Teil auflösen, den Rest anhängen.
        const qsizetype end = firstMissing(clean);
        if (gaveUp) return clean;
        const qsizetype above = end < 0 ? clean.size() : clean.lastIndexOf(u'/', end - 1);
        out = above < rootOf(clean) ? clean : QDir::cleanPath(hierarchy::diskNormalizer(clean.first(above)) + clean.mid(above));
    }
    m_normalized.insert(path, out);
    return out;
}

MissingFolders Folders::missing(const SavedView &view)
{
    const Spending spending(this);
    FolderQuestions q;
    q.outside = limited;
    q.giveUp = [this] { return spent(); };
    q.topMissing = [this](const QString &path) {
        const QString clean = cleaned(path);
        const qsizetype end = firstMissing(clean);
        if (end >= 0) return clean.first(end);
        return exists(path) ? QString() : clean;
    };
    return missingFolders(view, q);
}

bool isFromFile(const QString &id) { return !id.isEmpty() && QSettings().value(kFromFileKey).toStringList().contains(id); }

bool markFromFile(const QString &id, bool on)
{
    QSettings s;
    QStringList all = s.value(kFromFileKey).toStringList();
    if (id.isEmpty() || all.contains(id) == on) return true;
    if (on) all << id;
    else all.removeAll(id);
    s.setValue(kFromFileKey, all);
    s.sync();
    return s.status() == QSettings::NoError;
}

QStringList omissionLines(const QList<Omission> &omitted)
{
    QStringList out;
    for (const Omission &o : omitted) {
        const QString what = o.what == Omission::What::Project ? SavedViews::tr("Das Projekt „%1“ fehlt.").arg(shown(o.key))
                           : o.what == Omission::What::Setting ? SavedViews::tr("Die Einstellung „%1“ fehlt.").arg(shown(o.key))
                           : o.what == Omission::What::History ? SavedViews::tr("Fenster „%1“: Der Verlauf eines Bereichs fehlt.").arg(shown(o.window))
                                                               : SavedViews::tr("Fenster „%1“: Eine Sitzung fehlt.").arg(shown(o.window));
        out << what + QLatin1Char(' ') + o.message;
    }
    return out;
}

QByteArray harmlessHistory(const QByteArray &history)
{
    if (history.isEmpty()) return {};
    QByteArray dump = history;
    const int cols = historydump::takeHeader(dump);
    VtScreen screen(24, cols > 0 ? cols : 80);   // ohne Anschluss: Was darin gefragt oder verlangt wird, hört niemand
    screen.inputWrite(dump);
    return historydump::header(cols) + screen.serializeAnsi();
}

QString talkText(const SavedViews::Prepared &p)
{
    if (!p.plan.foreign) return {};
    for (const PlannedWindow &w : p.plan.windows)
        for (const PlannedPane &pane : w.panes)
            if (!pane.session.agentId.isEmpty())
                return SavedViews::tr("Die Gespräche der Agenten liegen nicht in QTmux und nicht in dieser Sicht, sondern beim jeweiligen Agenten auf dem "
                                      "Rechner, auf dem sie geführt wurden.");
    return {};
}

void replaceMissing(SavedViews::Prepared &p, const QVariantMap &choice)
{
    for (const QVariant &v : choice.value("rules").toList()) {
        const QVariantMap m = v.toMap();
        p.rules << FolderRule{m.value("from").toString().trimmed(), m.value("to").toString().trimmed()};
    }
    const SavedView saved = p.view;
    if (!p.rules.isEmpty()) {
        const FolderReplacement r = replaceFolders(saved, p.rules);
        p.ruleProblem = r.problem;
        if (r.problem.isEmpty()) {
            p.view = r.view;
            for (const FolderReplacement::Untouched &u : r.untouched)
                if (!p.untouched.contains(u.text) && p.untouched.size() < kMaxFolders) p.untouched << u.text;
        }
    }
    // Genannt wird, was in der Datei steht: Danach richtet sich eine Regel.
    p.missing = p.folders.missing(saved);
    if (p.rules.isEmpty() || !p.ruleProblem.isEmpty()) return;
    const auto replaced = folderReplacer(p.rules);
    const auto found = [&](const QString &path) {
        const std::optional<QString> to = replaced(path);
        return to && (p.folders.exists(*to) || (*to != path && !p.folders.mayAsk(*to) && systemOf(*to) != PathSystem::Unknown));
    };
    for (MissingFolders::Group &g : p.missing.groups) g.folders.removeIf(found);
    p.missing.groups.removeIf([](const MissingFolders::Group &g) { return g.folders.isEmpty(); });
}

void addSetup(const SavedViews::Prepared &p, const QVariantMap &choice, const std::function<void(const QByteArray &)> &add)
{
    QJsonObject o = QJsonObject::fromVariantMap(choice);
    o.remove(QLatin1String("confirmed"));
    add(QJsonDocument(o).toJson(QJsonDocument::Compact));
    add(QByteArray::number(p.outside) + QByteArray::number(p.firstSetup) + QByteArray::number(int(p.comparison.rights.relation))
        + QByteArray::number(int(p.comparison.rights.here.mode)) + QByteArray::number(int(p.comparison.rights.here.unknownCaller)));
    // Die Folgen für offene Aufträge zählen nur, wenn etwas übernommen wird; sonst veraltete die Vorschau mit jedem Auftrag.
    if (!p.choice.families.isEmpty() || !p.choice.projects.isEmpty()) add(p.comparison.stamp);
    const auto rows = [&add](const auto &list) {
        for (const auto &c : list) {
            QByteArray line = c.id.toUtf8() + QByteArray::number(int(c.match));
            for (const Difference &d : c.differences)
                line += '\n' + QByteArray::number(int(d.what)) + d.id.toUtf8() + '\t' + d.here.toUtf8() + '\t' + d.there.toUtf8();
            add(line);
        }
    };
    rows(p.comparison.families);
    rows(p.comparison.projects);
    for (const MissingFolders::Group &g : p.missing.groups) add(g.folders.join(u'\n').toUtf8());
}

}  // namespace viewtravel

// --- Datei sichern und einlesen -------------------------------------------------------------------------------

QString SavedViews::exportTo(const QString &id, const QUrl &file) const
{
    const auto failed = [](const QString &why) { return tr("Die Datei ließ sich nicht schreiben: %1").arg(why); };
    SavedView v;
    if (const StoreResult r = m_store.load(id, &v); !r.ok()) return r.message;
    if (!file.isLocalFile()) return failed(shown(file.toString()));
    QByteArray json;
    const Result written = toJson(v, &json);
    if (!written.ok()) return written.message;
    if (!written.omitted.isEmpty()) return omissionLines(written.omitted).join(u'\n');
    QSaveFile f(file.toLocalFile());
    if (!f.open(QIODevice::WriteOnly)) return failed(f.errorString());
    // Vor dem ersten Byte, wie in der Ablage. Auch eine vorhandene Datei mit weiteren Rechten wird so ersetzt.
    if (!f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner) || f.write(json) != json.size()) {
        const QString why = f.errorString();
        f.cancelWriting();
        return failed(why);
    }
    return f.commit() ? QString() : failed(f.errorString());
}

QVariantMap SavedViews::importFrom(const QUrl &file, const QString &replaceId, bool asNew, const QString &stamp)
{
    const auto failed = [](const QString &why) { return QVariantMap{{"ok", false}, {"message", why}}; };
    if (!file.isLocalFile()) return failed(tr("Das ist keine Datei auf diesem Rechner."));
    const safefile::Result data = safefile::readWaiting(file.toLocalFile(), limits::kMaxFileBytes);
    if (!data.ok) return failed(tr("Die Datei ließ sich nicht lesen: %1").arg(data.error));
    SavedView v;
    const Result r = fromJson(data.data, &v);
    if (!r.ok()) return failed(r.message);

    // Dieselbe Kennung geht vor: Sie nennt dieselbe Sicht, vielleicht in einem anderen Stand.
    const ViewList all = m_store.list();
    const ViewInfo *sameId = nullptr, *sameName = nullptr;
    bool fileTaken = false;
    for (const ViewInfo &x : all.views) {
        if (x.fileName == SavedViewStore::fileNameFor(v.id)) fileTaken = true;
        if (!x.status.ok()) continue;
        if (x.id == v.id) sameId = &x;
        else if (!sameName && x.name.compare(v.name, Qt::CaseInsensitive) == 0) sameName = &x;
    }
    const ViewInfo *clash = sameId ? sameId : sameName;
    if (sameId) {
        SavedView here;
        if (m_store.load(v.id, &here).ok() && here == v)
            return {{"ok", true}, {"already", true}, {"id", v.id}, {"file", sameId->fileName}, {"omitted", omissionLines(r.omitted)}};
    }
    if (clash && !asNew && (replaceId != clash->id || stamp != clash->stamp))
        return {{"ok", false}, {"exists", clash->id}, {"name", clash->name}, {"sameView", clash == sameId}, {"existsStamp", clash->stamp},
                {"message", replaceId.isEmpty() ? QString() : tr("Inzwischen hat sich etwas geändert. Es ist nichts überschrieben.")},
                {"existsWhen", QDateTime::fromMSecsSinceEpoch(clash->createdMs)}};
    if (clash && !asNew) v.id = clash->id;      // ersetzt genau diese in genau diesem Stand, in einem Zug
    else if (fileTaken) v.id = newId();         // auch wenn sich die vorhandene Datei nicht lesen lässt

    // Erst merken, dann ablegen: Nie steht eine Datei von außen ohne diese Marke in der Liste.
    const bool was = isFromFile(v.id);
    if (!markFromFile(v.id, true)) return failed(tr("Die Einstellung ließ sich nicht speichern."));
    const StoreResult stored = m_store.save(v, clash && !asNew ? stamp : QString());
    if (!stored.ok()) {
        if (!was) markFromFile(v.id, false);
        return failed(stored.message);
    }
    return {{"ok", true}, {"id", v.id}, {"file", SavedViewStore::fileNameFor(v.id)}, {"omitted", omissionLines(r.omitted + stored.view.omitted)}};
}

// --- Aufbau und Rechte ----------------------------------------------------------------------------------------

namespace {

using hierarchy::ReleaseRule;

QString releaseText(ReleaseRule r) { return r == ReleaseRule::HumanOnly ? SavedViews::tr("nur Sie") : SavedViews::tr("ein Agent, die nächsthöhere Stelle"); }
QString kindText(hierarchy::GateKind k) { return k == hierarchy::GateKind::Test ? SavedViews::tr("Test") : SavedViews::tr("Review"); }
/// Ungekürzt, denn übernommen würde der ganze Pfad. Was in einer Sicht steht, ist geprüft; der Aufbau hier ist es nicht.
QString pathText(const QString &path) { return plaintext::oneLine(path, hierarchy::limits::kMaxPathLength); }
QString pathsText(const hierarchy::Project &p)
{
    QStringList out;
    for (const hierarchy::ProjectDir &d : p.dirs) out << pathText(d.path);
    return out.join(u'\n');
}
QString orNothing(const QString &t) { return t.isEmpty() ? SavedViews::tr("(leer)") : t; }

QString stepText(const hierarchy::Gate &g)
{
    const QString kind = g.kind == hierarchy::GateKind::Review && !g.profile.isEmpty() ? SavedViews::tr("%1, Prüfprofil „%2“").arg(kindText(g.kind), g.profile)
                                                                                      : kindText(g.kind);
    return SavedViews::tr("Prüfschritt „%1“ (%2)").arg(g.name, kind);
}

QVariantMap line(const QString &label, const QString &text, bool strong = false) { return {{"label", label}, {"text", orNothing(text)}, {"strong", strong}}; }

/// Ein Projekt, das es hier nicht gibt: alles, was mitkäme.
QVariantList wholeProject(const hierarchy::Project &p, const QString &family)
{
    QVariantList out;
    if (!p.shortName.isEmpty()) out << line(SavedViews::tr("Kürzel"), p.shortName);
    out << line(SavedViews::tr("Familie"), family.isEmpty() ? SavedViews::tr("keine") : family);
    const bool weaker = p.release == ReleaseRule::NextHigher;
    out << line(SavedViews::tr("Auslieferung gibt frei"), releaseText(p.release) + (weaker ? QStringLiteral(" (") + SavedViews::tr("weniger Schutz") + u')' : QString()), weaker);
    if (p.maxSessions > 0) out << line(SavedViews::tr("Höchstzahl der Sitzungen"), QString::number(p.maxSessions));
    for (const hierarchy::ProjectDir &d : p.dirs) out << line(SavedViews::tr("Verzeichnis"), pathText(d.path));
    if (p.gates.isEmpty()) out << line(SavedViews::tr("Prüfkette"), SavedViews::tr("keine, es wird nichts geprüft"));
    for (const hierarchy::Gate &g : p.gates) out << line(stepText(g), g.instructions.isEmpty() ? SavedViews::tr("ohne Prüfanweisung") : g.instructions);
    for (const QString &name : p.reviewProfiles)
        out << line(SavedViews::tr("Prüfprofil „%1“").arg(name), p.profileDetails.value(name).description);
    return out;
}

QVariantMap difference(const Difference &d, const hierarchy::Project *here, const hierarchy::Project *there)
{
    using What = Difference::What;
    const auto step = [&d](const hierarchy::Project *p) {
        if (p)
            for (const hierarchy::Gate &g : p->gates)
                if (g.id == d.id) return stepText(g);
        return SavedViews::tr("Prüfschritt „%1“").arg(d.subject);
    };
    QString label, a = d.here, b = d.there;
    bool strong = false;
    switch (d.what) {
    case What::Name: label = SavedViews::tr("Name"); break;
    case What::ShortName: label = SavedViews::tr("Kürzel"); break;
    case What::Family: label = SavedViews::tr("Familie"); break;
    case What::Release:
        label = SavedViews::tr("Auslieferung gibt frei");
        if (here && there) {
            a = releaseText(here->release);
            b = releaseText(there->release);
            strong = there->release == ReleaseRule::NextHigher;
            if (strong) b += QStringLiteral(" (") + SavedViews::tr("weniger Schutz") + u')';
        }
        break;
    case What::MaxSessions: label = SavedViews::tr("Höchstzahl der Sitzungen"); break;
    case What::DirectoryOnlyHere: label = SavedViews::tr("Verzeichnis nur hier; es fällt weg"); a = pathText(d.id); break;
    case What::DirectoryOnlyThere: label = SavedViews::tr("Verzeichnis nur in der Sicht"); b = pathText(d.id); break;
    case What::DirectoryKind: label = SavedViews::tr("Art des Verzeichnisses %1").arg(pathText(d.id)); break;
    case What::DirectoryOrder:
        label = SavedViews::tr("Reihenfolge der Verzeichnisse");
        if (here && there) {
            a = pathsText(*here);
            b = pathsText(*there);
        }
        break;
    case What::StepOnlyHere: label = SavedViews::tr("Nur hier; fällt weg: %1").arg(step(here)); break;
    case What::StepOnlyThere: label = SavedViews::tr("Nur in der Sicht: %1").arg(step(there)); break;
    case What::StepName: label = SavedViews::tr("Name des Prüfschritts"); break;
    case What::StepProfile: label = SavedViews::tr("Prüfprofil an „%1“").arg(d.subject); break;
    case What::StepInstructions: label = SavedViews::tr("Prüfanweisung von „%1“").arg(d.subject); break;
    case What::StepOrder: label = SavedViews::tr("Reihenfolge der Prüfschritte"); break;
    case What::ProfileOnlyHere: label = SavedViews::tr("Prüfprofil „%1“ nur hier; es fällt weg").arg(d.subject); break;
    case What::ProfileOnlyThere: label = SavedViews::tr("Prüfprofil „%1“ nur in der Sicht").arg(d.subject); break;
    case What::ProfileName: label = SavedViews::tr("Name des Prüfprofils"); break;
    case What::ProfileDescription: label = SavedViews::tr("Beschreibung des Prüfprofils „%1“").arg(d.subject); break;
    case What::ProfileOrder: label = SavedViews::tr("Reihenfolge der Prüfprofile"); break;
    case What::Other: label = SavedViews::tr("Ein weiterer Unterschied, den dieses Fenster nicht genauer nennen kann"); break;
    }
    const bool onlyHere = d.what == What::DirectoryOnlyHere || d.what == What::StepOnlyHere || d.what == What::ProfileOnlyHere;
    const bool onlyThere = d.what == What::DirectoryOnlyThere || d.what == What::StepOnlyThere || d.what == What::ProfileOnlyThere;
    if (onlyHere || onlyThere) return line(label, onlyHere ? a : b);
    if (d.what == What::Other && a.isEmpty() && b.isEmpty()) return line(label, d.subject);
    return {{"label", label}, {"here", orNothing(a)}, {"there", orNothing(b)}, {"strong", strong}};
}

QStringList conflictLines(const QList<Conflict> &conflicts)
{
    QStringList out;
    for (const Conflict &c : conflicts) {
        switch (c.kind) {
        case Conflict::Kind::Directory: out << SavedViews::tr("Das Projekt „%1“ hat hier dasselbe Verzeichnis: %2").arg(shown(c.name), shown(c.detail)); break;
        case Conflict::Kind::FamilyName: out << SavedViews::tr("Eine andere Familie heißt schon „%1“.").arg(shown(c.name)); break;
        case Conflict::Kind::BadName: out << SavedViews::tr("Der Name geht hier nicht: %1").arg(c.detail); break;
        case Conflict::Kind::FamilyUnavailable: out << SavedViews::tr("Seine Familie gibt es hier nicht, und sie lässt sich nicht übernehmen."); break;
        case Conflict::Kind::StepMeansOther:
            out << SavedViews::tr("Der Prüfschritt „%1“ verlangt hier andere Prüfer. Frühere Urteile gälten sonst für ihn.").arg(shown(c.name));
            break;
        }
    }
    return out;
}

bool weakerRelease(const ProjectComparison &c)
{
    return c.there.release == ReleaseRule::NextHigher && (c.match == Match::MissingHere || c.here.release == ReleaseRule::HumanOnly);
}

QString rightsText(const Rights &r)
{
    if (r.mode != roleaudit::Mode::Enforce) return r.mode == roleaudit::Mode::Off ? SavedViews::tr("aus") : SavedViews::tr("nur protokollieren");
    for (const QVariant &v : RoleRights().unknownCallerLevels())
        if (v.toMap().value("key").toString() == roleenforce::unknownCallerKey(r.unknownCaller))
            return SavedViews::tr("durchsetzen; nicht erkannte Aufrufer: %1").arg(v.toMap().value("label").toString());
    return SavedViews::tr("durchsetzen");
}

}  // namespace

void SavedViews::compareSetup(Prepared &p, const QVariantMap &choice) const
{
    const HierarchyStore *hs = HierarchyStore::instance();
    const TaskBookStore *ts = TaskBookStore::instance();
    p.mustConfirm = p.outside;
    if (!hs) return;
    p.adoption.structure = hs->hierarchy();
    if (hs->structureUnknown()) {
        p.structure = tr("Familien, Projekte und Rollen sind hier nicht geladen. Deshalb lässt sich keiner davon übernehmen, und neue Sitzungen kommen ohne Rolle.");
        return;
    }
    StructureInput in;
    in.here = hs->hierarchy();
    in.rights = Rights{hs->checkMode(), hs->unknownCaller()};
    in.book = ts ? &ts->book() : nullptr;
    in.nowMs = QDateTime::currentMSecsSinceEpoch();
    in.normalize = [&p](const QString &path) { return p.folders.normalized(path); };
    p.comparison = compareStructure(p.view, in);
    p.compared = true;
    p.firstSetup = hs->enforcesFirstSetup();

    p.choice = {choice.value("families").toStringList(), choice.value("projects").toStringList()};
    if (!p.choice.families.isEmpty() || !p.choice.projects.isEmpty()) {
        const StructureAdoption a = adoptStructure(p.view, in, p.comparison, p.choice);
        if (!a.ok()) p.problem = a.message;
        else p.adoption = a;
        for (const FamilyComparison &f : p.comparison.families)
            if (p.choice.families.contains(f.id) && (f.match == Match::MissingHere || f.match == Match::Differs)) ++p.adopted;
        for (const ProjectComparison &c : p.comparison.projects) {
            if (!p.choice.projects.contains(c.id) || c.match == Match::Equal || c.match == Match::Conflict) continue;
            ++p.adopted;
            if (weakerRelease(c) || c.consequences.weight() == projectdraft::Weight::Severe) p.mustConfirm = true;
            // Wie in den Projekteinstellungen: Ohne schreibbares Auftragsbuch keine Änderung, die Aufträge trifft.
            if (c.match == Match::Differs && ts && !ts->acceptsChanges() && p.problem.isEmpty()) p.problem = ts->problem();
        }
        if (!p.problem.isEmpty()) p.adopted = 0;
    }
    using Relation = RightsComparison::Relation;
    const Relation r = p.comparison.rights.relation;
    // Der erste Aufbau schaltet „durchsetzen“ ein, gleich was in der Sicht steht; daneben gibt es keine Wahl.
    if (choice.value("rights").toBool() && !p.firstSetup && r != Relation::NotSaved && r != Relation::Same
        && (p.view.rights->mode != roleaudit::Mode::Enforce || roleenforce::switchable())) {
        p.takeRights = true;
        if (r != Relation::Stricter) p.mustConfirm = true;
    }
}

QVariantMap SavedViews::rightsRow(const Prepared &p) const
{
    using Relation = RightsComparison::Relation;
    const Relation r = p.comparison.rights.relation;
    if (!p.compared || p.firstSetup || r == Relation::NotSaved || r == Relation::Same) return {};
    const bool possible = p.view.rights->mode != roleaudit::Mode::Enforce || roleenforce::switchable();
    return {{"here", rightsText(p.comparison.rights.here)}, {"there", rightsText(*p.view.rights)}, {"weaker", r != Relation::Stricter},
            {"possible", possible}, {"why", possible ? QString() : RoleRights().unavailableText()}};
}

QVariantList SavedViews::setupRows(const Prepared &p) const
{
    QVariantList rows;
    const auto row = [&rows](const auto &c, bool family, const QString &name, bool chosen, const QVariantList &lines) {
        rows << QVariantMap{{"id", c.id}, {"family", family}, {"name", shown(name)}, {"chosen", chosen}, {"lines", lines},
                            {"match", c.match == Match::MissingHere ? "missing" : c.match == Match::Differs ? "differs" : "conflict"},
                            {"conflicts", conflictLines(c.conflicts)}, {"weaker", false}};
    };
    for (const FamilyComparison &f : p.comparison.families) {
        if (f.match == Match::Equal) continue;
        QVariantList lines;
        for (const Difference &d : f.differences) lines << difference(d, nullptr, nullptr);
        row(f, true, f.there.name, p.choice.families.contains(f.id), lines);
    }
    for (const ProjectComparison &c : p.comparison.projects) {
        if (c.match == Match::Equal) continue;
        QVariantList lines;
        if (c.match == Match::MissingHere) {
            const hierarchy::Family *f = p.view.structure->family(c.there.familyId);
            lines = wholeProject(c.there, f ? f->name : QString());
        } else {
            for (const Difference &d : c.differences) lines << difference(d, &c.here, &c.there);
        }
        row(c, false, c.there.name, p.choice.projects.contains(c.id), lines);
        QVariantMap more = rows.takeLast().toMap();
        QStringList impact = FamilySetup::impactLines(c.familyImpact);
        for (const auto &[name, sessions] : c.keepOldProfile)
            impact << (sessions.size() == 1 ? tr("Ein Reviewer behält sein altes Prüfprofil; in der Sicht heißt es „%1“.").arg(shown(name))
                                            : tr("%1 Reviewer behalten ihr altes Prüfprofil; in der Sicht heißt es „%2“.").arg(QString::number(sessions.size()), shown(name)));
        more.insert({{"weaker", weakerRelease(c)}, {"needsFamily", c.needsFamily}, {"impact", impact},
                     {"consequences", ProjectSettingsDraft::consequenceRows(c.consequences)}});
        rows << more;
    }
    return rows;
}

// --- Was geschähe, im Wortlaut --------------------------------------------------------------------------------

QVariantList SavedViews::effectRows(const Prepared &p) const
{
    QList<QPair<QString, QString>> order;
    QHash<QPair<QString, QString>, int> count;
    const auto add = [&](const QString &kind, const QString &text) {
        const auto key = qMakePair(kind, text);
        if (++count[key] == 1) order << key;
    };
    QSet<QString> waits;                    // Sitzungen, deren Agent nur vorgemerkt wird
    for (const PlannedWindow &w : p.plan.windows)
        for (const PlannedPane &pane : w.panes)
            if (!pane.startAgent) waits.insert(pane.session.uid);
    for (const Effect &e : p.plan.effects)
        switch (e.kind) {
        case Effect::Kind::Program: add(tr("Startet ein Programm"), e.text); break;
        case Effect::Kind::StartLine: add(waits.contains(e.sessionUid) ? tr("Merkt eine Startzeile vor") : tr("Führt eine Startzeile aus"), e.text); break;
        case Effect::Kind::NetworkPath: add(tr("Spricht einen Netzpfad an"), e.text); break;
        }
    for (const PlannedWindow &w : p.plan.windows)
        for (const PlannedPane &pane : w.panes) {
            const SessionEntry &s = pane.session;
            if (s.kind == SessionKind::Ssh) {
                QString to = s.user.isEmpty() ? s.host : s.user + u'@' + s.host;
                if (s.sshPort != 22) to += tr(", Port %1").arg(s.sshPort);
                if (!s.identity.isEmpty()) to += tr(", Schlüssel %1").arg(s.identity);
                add(tr("Verbindet sich per SSH"), to);
            } else if (s.kind == SessionKind::Serial) {
                add(tr("Öffnet einen seriellen Anschluss"), tr("%1, %2 Baud").arg(s.serialPort, QString::number(s.baud)));
            } else if (s.kind == SessionKind::Plugin) {
                add(tr("Startet eine Sitzung mit einem Plugin"), s.pluginId + QStringLiteral(" · ") + s.pluginType);
            }
        }
    for (const PlannedWindow &w : p.plan.windows)
        for (const PlannedPane &pane : w.panes) {
            const SessionEntry &s = pane.session;
            if (!s.node || s.role == hierarchy::Role::None) continue;
            const hierarchy::Hierarchy &h = p.adoption.structure;
            QString at;
            if (s.node->kind == hierarchy::NodeKind::Project) {
                if (const auto *x = h.project(s.node->id)) at = tr("Projekt „%1“").arg(shown(x->name));
            } else if (const auto *x = h.family(s.node->id)) {
                at = tr("Familie „%1“").arg(shown(x->name));
            }
            add(tr("Gibt einer Sitzung eine Rolle"), rolebrief::roleName(s.role) + (at.isEmpty() ? QString() : QStringLiteral(" · ") + at));
        }
    QVariantList rows;
    for (const auto &key : std::as_const(order)) rows << QVariantMap{{"kind", key.first}, {"text", key.second}, {"count", count.value(key)}};
    return rows;
}

void SavedViews::describeTravel(const Prepared &p, QVariantMap *out) const
{
    QVariantList missing, rules;
    for (const MissingFolders::Group &g : p.missing.groups) {
        if (missing.size() >= kMaxGroups) break;
        QStringList some;
        for (const QString &f : g.folders.first(std::min<qsizetype>(kMaxFolders, g.folders.size()))) some << shown(f);
        missing << QVariantMap{{"beginning", g.beginning}, {"folders", some}, {"more", std::max<qsizetype>(0, g.folders.size() - kMaxFolders)}};
    }
    for (const FolderRule &r : p.rules) rules << QVariantMap{{"from", r.from}, {"to", r.to}};
    out->insert({{"mustConfirm", p.mustConfirm}, {"effects", p.outside ? effectRows(p) : QVariantList()}, {"talk", talkText(p)},
                 {"missing", missing}, {"moreMissing", std::max<qsizetype>(0, p.missing.groups.size() - kMaxGroups)}, {"rules", rules},
                 {"ruleProblem", p.ruleProblem}, {"untouched", p.untouched}, {"items", setupRows(p)}, {"adopt", p.adopted}, {"problem", p.problem},
                 {"firstSetup", p.firstSetup}, {"rights", rightsRow(p)}, {"takeRights", p.takeRights}});
}

}  // namespace qtmux
