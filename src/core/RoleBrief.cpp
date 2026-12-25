#include "RoleBrief.h"

#include "PlainText.h"

#include "RoleAccess.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QJsonArray>
#include <QTimeZone>

#include <algorithm>

// Übersetzung: Jeder Text nennt seinen Kontext ausdrücklich („qtmux::rolebrief“), damit der
// Aufruf zur Laufzeit denselben Kontext fragt, unter dem lupdate den Text ablegt (Lehre aus
// QTMUX-167, Nachbesserung N1; Wächter `test_coretranslations`).

namespace qtmux::rolebrief {

using hierarchy::Membership;
using hierarchy::NodeKind;
using hierarchy::Superior;
using roleaccess::Caller;

namespace {

QString tr(const char *text)
{
    return QCoreApplication::translate("qtmux::rolebrief", text);
}

/// Rangfolge für die Aufzählung: wer führt, zuerst.
int roleRank(Role r)
{
    switch (r) {
    case Role::MetaCoordinator: return 0;
    case Role::Coordinator: return 1;
    case Role::Reviewer: return 2;
    case Role::Tester: return 3;
    case Role::Worker: return 4;
    case Role::None: return 5;
    }
    return 6;
}

void sortParties(QList<Party> &list)
{
    std::sort(list.begin(), list.end(), [](const Party &a, const Party &b) {
        if (roleRank(a.role) != roleRank(b.role)) return roleRank(a.role) < roleRank(b.role);
        // Laufende vor nicht laufenden, dann nach Nummer, dann nach Kennung (fest).
        const bool ra = a.number > 0, rb = b.number > 0;
        if (ra != rb) return ra;
        if (a.number != b.number) return a.number < b.number;
        return a.uid < b.uid;
    });
}

NodeRef nodeFromJson(const QJsonObject &o)
{
    NodeRef n;
    n.kind = o.value(QStringLiteral("kind")).toString() == QLatin1String("family") ? NodeKind::Family
                                                                                   : NodeKind::Project;
    n.id = o.value(QStringLiteral("id")).toString();
    return n;
}

/// „Coordinator #12“ bzw. „Coordinator (läuft gerade nicht)“, bei fremdem Knoten mit Kürzel.
QString partyText(const Party &p)
{
    QString s = roleName(p.role);
    if (p.number > 0)
        s += QStringLiteral(" #%1").arg(p.number);
    else
        s += QLatin1Char(' ') + tr("(läuft gerade nicht)");
    if (!p.nodeShortName.isEmpty())
        s += QStringLiteral(" [%1]").arg(p.nodeShortName);
    return s;
}

QString joinParties(const QList<Party> &list)
{
    QStringList parts;
    for (const Party &p : list) parts << partyText(p);
    return parts.join(QStringLiteral(", "));
}

/// Was die Rolle tut, in einem Satz. Nur, was die Regel trägt (RoleAccess): keine Aufträge,
/// keine Freigaben, die es noch nicht gibt.
QString dutyOf(Role r)
{
    switch (r) {
    case Role::MetaCoordinator:
        return tr("Sie halten die Projekte der Familie auf gleichem Stand und weisen nur deren "
                  "Coordinators an.");
    case Role::Coordinator:
        return tr("Sie führen das Projekt und verteilen die Arbeit an seine Worker; mit Reviewern "
                  "und Testern sprechen Sie über das Auftragsbuch und Nachrichten.");
    case Role::Worker:
        return tr("Sie setzen um, was Ihnen aufgetragen wird, und melden Ergebnis und Fragen "
                  "nach oben.");
    case Role::Reviewer:
        return tr("Sie prüfen und melden Befunde nach oben; ändern muss der Worker.");
    case Role::Tester:
        return tr("Sie prüfen, ob es läuft, und melden Befunde nach oben.");
    case Role::None:
        break;
    }
    return {};
}

/// Was der Brief über den Aufbau sagt, ohne Laufzeit (für `changesBetween`).
struct Shape {
    Role role = Role::None;
    QString reviewProfile;
    QStringList profileDescriptions;
    NodeRef node;
    QString nodeName, shortName, familyName;
    Facts::Up up = Facts::Up::Human;
    QStringList superiors;     // "uid:role", sortiert
    QStringList others;        // "uid:role", sortiert, ohne Kappung
    bool present = false;
};

Shape shapeOf(const Hierarchy &h, const QString &uid)
{
    Shape s;
    const Facts f = factsFor(h, uid, {});
    if (!f.present) return s;
    s.present = true;
    s.role = f.role;
    s.reviewProfile = f.reviewProfile;
    s.profileDescriptions = f.profileDescriptions;
    s.node = f.node;
    s.nodeName = f.nodeName;
    s.shortName = f.shortName;
    s.familyName = f.familyName;
    s.up = f.up;
    for (const Party &p : f.superiors) s.superiors << p.uid + QLatin1Char(':') + hierarchy::roleKey(p.role);
    s.superiors.sort();
    // Die übrigen ohne Kappung: Eine Änderung jenseits der zwölften Stelle ändert die Zahl
    // „und n weitere“ und damit den Brief.
    const QJsonArray team = roleaccess::teamOf(h, Caller::session(uid));
    const QStringList up = [&f] {
        QStringList u;
        for (const Party &p : f.superiors) u << p.uid;
        return u;
    }();
    for (const QJsonValue &v : team) {
        const QJsonObject o = v.toObject();
        const QString other = o.value(QStringLiteral("uid")).toString();
        if (other == uid || up.contains(other)) continue;
        s.others << other + QLatin1Char(':') + o.value(QStringLiteral("role")).toString()
                        + QLatin1Char('@') + o.value(QStringLiteral("node")).toObject().value(QStringLiteral("id")).toString();
    }
    s.others.sort();
    return s;
}

}  // namespace

QString roleName(Role r)
{
    switch (r) {
    case Role::MetaCoordinator: return tr("Meta-Coordinator");
    case Role::Coordinator: return tr("Coordinator");
    case Role::Worker: return tr("Worker");
    case Role::Reviewer: return tr("Reviewer");
    case Role::Tester: return tr("Tester");
    case Role::None: return tr("ohne Rolle");
    }
    return {};
}

QString cleanName(const QString &name)
{
    QString out;
    out.reserve(name.size());
    for (const QChar c : name) {
        const ushort u = c.unicode();
        const bool bidi = (u >= 0x202A && u <= 0x202E) || (u >= 0x2066 && u <= 0x2069)
                          || u == 0x200E || u == 0x200F || u == 0x061C;
        if (c.category() == QChar::Other_Control || c.category() == QChar::Separator_Line
            || c.category() == QChar::Separator_Paragraph || bidi)
            out += QLatin1Char(' ');
        else
            out += c;
    }
    return out.simplified();
}

namespace {
Facts factsImpl(const Hierarchy &h, const QString &sessionUid, const SessionNumber &number, bool cap);
}

Facts factsFor(const Hierarchy &h, const QString &sessionUid, const SessionNumber &number,
               std::optional<roleaudit::Mode> mode)
{
    Facts f = factsImpl(h, sessionUid, number, true);
    if (f.present) f.mode = mode;
    return f;
}

namespace {
Facts factsImpl(const Hierarchy &h, const QString &sessionUid, const SessionNumber &number, bool cap)
{
    Facts f;
    const std::optional<Membership> m = h.membershipOf(sessionUid);
    if (!m || m->role == Role::None) return f;   // kein Brief: wie heute
    auto num = [&number](const QString &uid) { return number ? number(uid) : -1; };

    f.present = true;
    f.sessionUid = sessionUid;
    f.role = m->role;
    f.node = m->node;
    f.reviewProfile = hierarchy::traits(m->role).usesReviewProfile ? m->reviewProfile : QString();
    if (!f.reviewProfile.isEmpty())
        for (const hierarchy::Project &p : h.projects()) {
            const bool mine = m->node.kind == NodeKind::Project ? p.id == m->node.id : p.familyId == m->node.id;
            const QString text = mine ? p.profileDetails.value(f.reviewProfile).description : QString();
            if (!text.isEmpty() && !f.profileDescriptions.contains(text)) f.profileDescriptions << text;
        }
    f.ownNumber = num(sessionUid);
    if (m->node.kind == NodeKind::Project) {
        if (const hierarchy::Project *p = h.project(m->node.id)) {
            f.nodeExists = true;
            f.nodeName = cleanName(p->name);
            f.shortName = cleanName(p->shortName);
            if (const hierarchy::Family *fam = h.family(p->familyId)) f.familyName = cleanName(fam->name);
        }
    } else if (const hierarchy::Family *fam = h.family(m->node.id)) {
        f.nodeExists = true;
        f.nodeName = cleanName(fam->name);
    }

    // Wohin gemeldet wird: dieselbe Stelle wie `reportTargets` (F8: bei mehrfach besetzter
    // Stelle jeder Inhaber).
    const Superior sup = h.superiorOf(sessionUid);
    const QStringList targets = roleaccess::reportTargets(h, sessionUid);
    auto partyFor = [&](const QString &uid) {
        Party p;
        p.uid = uid;
        if (const auto om = h.membershipOf(uid)) {
            p.role = om->role;
            p.node = om->node;
            if (om->node != m->node && om->node.kind == NodeKind::Project)
                if (const hierarchy::Project *op = h.project(om->node.id)) p.nodeShortName = cleanName(op->shortName);
        }
        p.number = num(uid);
        return p;
    };
    for (const QString &t : targets) f.superiors << partyFor(t);
    sortParties(f.superiors);
    f.severalSuperiors = f.superiors.size() > 1;
    if (!f.superiors.isEmpty()) {
        f.up = Facts::Up::Sessions;
    } else {
        switch (sup.irregularity) {
        case Superior::Irregularity::None:
            f.up = Facts::Up::Human;
            break;
        case Superior::Irregularity::Vacant:
            f.up = Facts::Up::Vacant;
            break;
        default:
            // Ambiguous ohne Inhaber kommt nicht vor (dann stünden sie in `targets`); die
            // übrigen sind eine unvollständige Zugehörigkeit.
            f.up = Facts::Up::Unclear;
            break;
        }
    }

    // Die übrigen Beteiligten: wen die Sitzung kennt (`teamOf`, F15), ohne sich selbst und
    // ohne die Stellen darüber.
    QList<Party> others;
    for (const QJsonValue &v : roleaccess::teamOf(h, Caller::session(sessionUid))) {
        const QJsonObject o = v.toObject();
        const QString uid = o.value(QStringLiteral("uid")).toString();
        if (uid == sessionUid || targets.contains(uid)) continue;
        Party p = partyFor(uid);
        p.node = nodeFromJson(o.value(QStringLiteral("node")).toObject());
        others << p;
    }
    sortParties(others);
    if (cap && others.size() > kMaxOthers) {
        f.othersOmitted = int(others.size()) - kMaxOthers;
        others = others.mid(0, kMaxOthers);
    }
    f.others = others;
    return f;
}
}  // namespace

namespace {
QString renderUncapped(const Facts &f)
{
    QStringList lines;

    // Platz.
    if (!f.nodeExists) {
        lines << tr("QTmux-Rollenbrief: Sie sind %1. Den Knoten Ihrer Zugehörigkeit kennt QTmux "
                    "nicht; bis der Mensch das klärt, entscheidet er.")
                     .arg(roleName(f.role));
    } else if (f.node.kind == NodeKind::Family) {
        lines << tr("QTmux-Rollenbrief: Sie sind %1 der Familie „%2“.").arg(roleName(f.role), f.nodeName);
    } else {
        QString place = f.shortName.isEmpty()
                            ? tr("im Projekt „%1“").arg(f.nodeName)
                            : tr("im Projekt „%1“ (%2)").arg(f.nodeName, f.shortName);
        if (!f.familyName.isEmpty()) place += tr(", Familie „%1“").arg(f.familyName);
        lines << tr("QTmux-Rollenbrief: Sie sind %1 %2.").arg(roleName(f.role), place);
    }
    if (f.ownNumber > 0) lines << tr("Ihre Sitzungsnummer: #%1.").arg(f.ownNumber);
    const QString duty = dutyOf(f.role);
    if (!duty.isEmpty()) lines << duty;
    if (!f.reviewProfile.isEmpty()) lines << tr("Prüfprofil: %1.").arg(f.reviewProfile);

    // Nach oben.
    switch (f.up) {
    case Facts::Up::Sessions:
        lines << (f.severalSuperiors
                      ? tr("Sie melden an: %1 (die Stelle ist mehrfach besetzt; melden Sie an jede).")
                      : tr("Sie melden an: %1."))
                     .arg(joinParties(f.superiors));
        break;
    case Facts::Up::Human:
        lines << tr("Über Ihnen steht kein Agent: Sie melden an den Menschen.");
        break;
    case Facts::Up::Vacant:
        lines << tr("Die Stelle über Ihnen ist unbesetzt; bis sie besetzt ist, entscheidet der Mensch.");
        break;
    case Facts::Up::Unclear:
        if (f.nodeExists)
            lines << tr("Ihre Zugehörigkeit ist unvollständig; bis der Mensch sie klärt, entscheidet er.");
        break;
    }

    // Die übrigen.
    if (f.others.isEmpty()) {
        lines << tr("Weitere Beteiligte: keine.");
    } else if (f.othersOmitted > 0) {
        lines << tr("Weitere Beteiligte: %1 und %2 weitere.").arg(joinParties(f.others)).arg(f.othersOmitted);
    } else {
        lines << tr("Weitere Beteiligte: %1.").arg(joinParties(f.others));
    }

    // Wie.
    if (f.role == Role::Worker || f.role == Role::Coordinator)
        lines << tr("Melden Sie einen Auftrag mit task_report zur Prüfung, nennen Sie mit shipment auch, was ausgeliefert "
                    "werden soll (Art und Ziel).");
    if (f.role == Role::MetaCoordinator)
        lines << tr("Geben Sie eine Auslieferung mit task_release frei, nennen Sie commit und shipment genau so, wie der "
                    "Auftrag sie trägt.");
    lines << tr("Melden Sie mit dem QTmux-MCP-Werkzeug send_message (id = Sitzungsnummer), nicht "
                "über die Eingabezeile einer anderen Sitzung. Den aktuellen Stand nennen whoami "
                "und list_team.");
    lines << tr("Dieser Brief ist Kontext; was erlaubt ist, entscheidet QTmux an seiner Schnittstelle.");
    if (f.mode) {
        switch (*f.mode) {
        case roleaudit::Mode::Enforce:
            lines << tr("Rechte werden durchgesetzt: QTmux lehnt ab, was Ihre Rolle nicht erlaubt.");
            break;
        case roleaudit::Mode::Log:
            lines << tr("Rechte werden nur mitgeschrieben: QTmux vermerkt, was Ihre Rolle nicht erlaubt, und lässt es zu.");
            break;
        case roleaudit::Mode::Off:
            lines << tr("Rechte werden derzeit nicht geprüft.");
            break;
        }
    }
    return lines.join(QLatin1Char('\n'));
}
}  // namespace

namespace {
/// Die Beschreibung des Prüfprofils, abgesetzt und mit Herkunft: Text des Menschen, der keine Zeile
/// anfangen kann, die wie eine Meldung von QTmux aussieht.
QString profileBlock(const Facts &f)
{
    if (f.profileDescriptions.isEmpty()) return {};
    QString out = QLatin1Char('\n')
                  + tr("Beschreibung Ihres Prüfprofils, vom Menschen in den Projekteinstellungen gesetzt (ändert keine Rechte):");
    for (const QString &d : f.profileDescriptions) out += QLatin1Char('\n') + plaintext::quoted(d);
    return out.size() > kMaxProfileChars ? out.left(kMaxProfileChars - 1) + QChar(0x2026) : out;
}
}  // namespace

QString render(const Facts &fIn)
{
    if (!fIn.present) return {};
    // Höchstens kMaxBriefChars: erst Beteiligte von hinten weglassen (sie zählen dann bei
    // „und N weitere“), dann die Vorgesetzten bis auf einen, zuletzt hart kürzen.
    Facts f = fIn;
    QString text = renderUncapped(f);
    while (text.size() > kMaxBriefChars && !f.others.isEmpty()) {
        f.others.removeLast();
        ++f.othersOmitted;
        text = renderUncapped(f);
    }
    while (text.size() > kMaxBriefChars && f.superiors.size() > 1) {
        f.superiors.removeLast();
        text = renderUncapped(f);
    }
    if (text.size() > kMaxBriefChars) text = text.left(kMaxBriefChars - 1) + QChar(0x2026);
    return text + profileBlock(f);
}

QString briefFor(const Hierarchy &h, const QString &sessionUid, const SessionNumber &number,
                 std::optional<roleaudit::Mode> mode)
{
    return render(factsFor(h, sessionUid, number, mode));
}

QString basisFor(const Hierarchy &h, const QString &sessionUid)
{
    Facts f = factsFor(h, sessionUid, {});
    if (!f.present) return {};
    f.others.clear();
    f.othersOmitted = 0;
    f.familyName.clear();   // nur bei einem Projekt gesetzt; an der Familie ist sie `nodeName`
    return render(f);
}

// --- Änderungen ----------------------------------------------------------------

bool needsFullBrief(ChangeKinds kinds)
{
    return bool(kinds & ~(ChangeKinds(ChangeKind::PeersChanged) | ChangeKind::FamilyChanged));
}

QString teamNotice(const Hierarchy &before, const Hierarchy &after, const QString &sessionUid,
                   const SessionNumber &number)
{
    const Facts a = factsImpl(before, sessionUid, number, false);
    const Facts b = factsImpl(after, sessionUid, number, false);
    if (!b.present) return {};
    auto find = [](const QList<Party> &list, const QString &uid) -> const Party * {
        for (const Party &p : list)
            if (p.uid == uid) return &p;
        return nullptr;
    };
    QList<Party> added, gone, changed;
    for (const Party &p : b.others) {
        const Party *old = find(a.others, p.uid);
        if (!old) added << p;
        else if (old->role != p.role || old->node != p.node) changed << p;
    }
    for (const Party &p : a.others)
        if (!find(b.others, p.uid)) gone << p;
    QString family;
    if (a.present && a.familyName != b.familyName)
        family = b.familyName.isEmpty()
                     ? tr("QTmux: Ihr Projekt gehört zu keiner Familie mehr.")
                     : tr("QTmux: Die Familie Ihres Projekts ist jetzt „%1“.").arg(b.familyName);
    if (added.isEmpty() && gone.isEmpty() && changed.isEmpty()) return family;

    int named = 0, omitted = 0;
    auto list = [&](const QList<Party> &ps) {
        QStringList out;
        for (const Party &p : ps) {
            if (named >= kMaxTeamNames) { ++omitted; continue; }
            out << partyText(p);
            ++named;
        }
        return out.join(QStringLiteral(", "));
    };
    QStringList parts;
    const QString na = list(added), ng = list(gone), nc = list(changed);
    if (!na.isEmpty()) parts << tr("neu: %1").arg(na);
    if (!ng.isEmpty()) parts << tr("nicht mehr dabei: %1").arg(ng);
    if (!nc.isEmpty()) parts << tr("andere Rolle: %1").arg(nc);
    if (omitted > 0) parts << tr("und %1 weitere").arg(omitted);
    const QString team = tr("QTmux: Ihr Team hat sich geändert (%1). Einzelheiten nennt list_team.")
                             .arg(parts.join(QStringLiteral("; ")));
    return family.isEmpty() ? team : family + QLatin1Char(' ') + team;
}

QList<Change> changesBetween(const Hierarchy &before, const Hierarchy &after)
{
    QStringList uids;
    for (const Membership &m : before.memberships()) uids << m.sessionUid;
    for (const Membership &m : after.memberships())
        if (!uids.contains(m.sessionUid)) uids << m.sessionUid;
    uids.sort();

    QList<Change> out;
    for (const QString &uid : uids) {
        const Shape a = shapeOf(before, uid);
        const Shape b = shapeOf(after, uid);
        ChangeKinds k;
        if (!a.present && !b.present) continue;
        if (!a.present) {
            k |= ChangeKind::Added;
        } else if (!b.present) {
            k |= ChangeKind::Removed;
        } else {
            if (a.role != b.role || a.reviewProfile != b.reviewProfile
                || a.profileDescriptions != b.profileDescriptions) k |= ChangeKind::RoleChanged;
            if (a.node != b.node || a.nodeName != b.nodeName || a.shortName != b.shortName)
                k |= ChangeKind::PlaceChanged;
            if (a.familyName != b.familyName) k |= ChangeKind::FamilyChanged;
            if (a.superiors != b.superiors || a.up != b.up) k |= ChangeKind::SuperiorChanged;
            if (a.others != b.others) k |= ChangeKind::PeersChanged;
        }
        if (k) out << Change{uid, k};
    }
    return out;
}

QString changeNotice(ChangeKinds kinds, const Facts &before, const Facts &after)
{
    if (kinds.testFlag(ChangeKind::Removed) || (!after.present && before.present)) {
        if (!before.present) return {};
        if (before.nodeExists && !before.nodeName.isEmpty())
            return tr("QTmux: Sie haben keine Rolle mehr (vorher %1, „%2“). Sie arbeiten wieder wie "
                      "eine Sitzung ohne Rolle.")
                .arg(roleName(before.role), before.nodeName);
        return tr("QTmux: Sie haben keine Rolle mehr (vorher %1). Sie arbeiten wieder wie eine "
                  "Sitzung ohne Rolle.")
            .arg(roleName(before.role));
    }
    const QString brief = render(after);
    if (brief.isEmpty()) return {};
    QString head;
    if (kinds.testFlag(ChangeKind::Added))
        head = tr("QTmux: Sie haben eine Rolle bekommen.");
    else if (kinds.testFlag(ChangeKind::RoleChanged) || kinds.testFlag(ChangeKind::PlaceChanged))
        head = tr("QTmux: Ihre Rolle hat sich geändert.");
    else if (kinds.testFlag(ChangeKind::SuperiorChanged))
        head = tr("QTmux: Die Stelle, an die Sie melden, hat sich geändert.");
    else
        head = tr("QTmux: Ihr Team hat sich geändert.");
    return head + QStringLiteral("\n\n") + brief;
}

qint64 Throttle::fireAt(qint64 firstChangeMs, qint64 lastChangeMs) const
{
    return std::min(lastChangeMs + quietMs, firstChangeMs + maxWaitMs);
}

// --- Zustellstand ----------------------------------------------------------------

QString wayKey(Way w)
{
    switch (w) {
    case Way::Connect: return QStringLiteral("connect");
    case Way::SessionStart: return QStringLiteral("sessionStart");
    case Way::Message: return QStringLiteral("message");
    }
    return {};
}

QString stateKey(State s)
{
    switch (s) {
    case State::None: return QStringLiteral("none");
    case State::Pending: return QStringLiteral("pending");
    case State::Reached: return QStringLiteral("reached");
    case State::Stale: return QStringLiteral("stale");
    case State::Unreached: return QStringLiteral("unreached");
    }
    return {};
}

QByteArray fingerprint(const QString &text)
{
    return QCryptographicHash::hash(text.toUtf8(), QCryptographicHash::Sha256).toHex().left(16);
}

void Ledger::note(const QString &sessionUid, Way way, bool ok, qint64 atMs, const QString &text,
                  const QString &via, const QString &detail)
{
    if (sessionUid.isEmpty() || text.isEmpty()) return;
    Attempt a;
    a.ok = ok;
    a.atMs = atMs;
    a.print = fingerprint(text);
    a.via = via;
    a.detail = detail;
    m_entries[sessionUid].ways[int(way)] = a;
}

void Ledger::forget(const QString &sessionUid) { m_entries.remove(sessionUid); }

std::optional<Ledger::Attempt> Ledger::last(const QString &sessionUid, Way way) const
{
    const auto it = m_entries.constFind(sessionUid);
    if (it == m_entries.constEnd()) return std::nullopt;
    return it->ways[int(way)];
}

State Ledger::state(const QString &sessionUid, const QString &currentText) const
{
    if (currentText.isEmpty()) return State::None;
    const auto it = m_entries.constFind(sessionUid);
    if (it == m_entries.constEnd()) return State::Pending;
    const QByteArray now = fingerprint(currentText);
    bool anyOk = false;
    qint64 lastOk = -1, lastFail = -1;
    for (const auto &w : it->ways) {
        if (!w) continue;
        if (w->ok && w->print == now) return State::Reached;
        if (w->ok) {
            anyOk = true;
            lastOk = std::max(lastOk, w->atMs);
        } else {
            lastFail = std::max(lastFail, w->atMs);
        }
    }
    // Ein Fehlschlag NACH der letzten Übergabe heißt: Der neue Stand kam nicht an. Ohne jede
    // Übergabe ist jeder Fehlschlag ein „nicht erreicht“.
    if (lastFail >= 0 && lastFail >= lastOk) return State::Unreached;
    return anyOk ? State::Stale : State::Pending;
}

QJsonObject Ledger::toJson(const QString &sessionUid, const QString &currentText) const
{
    const State s = state(sessionUid, currentText);
    QJsonObject o{{"state", stateKey(s)}};
    if (s == State::None) return o;
    o.insert("current", s == State::Reached);
    QJsonObject ways;
    const auto it = m_entries.constFind(sessionUid);
    if (it != m_entries.constEnd()) {
        for (Way w : {Way::Connect, Way::SessionStart, Way::Message}) {
            const auto &a = it->ways[int(w)];
            if (!a) continue;
            QJsonObject e{{"ok", a->ok},
                          {"at", QDateTime::fromMSecsSinceEpoch(a->atMs, QTimeZone::UTC).toString(Qt::ISODate)},
                          {"current", a->ok && a->print == fingerprint(currentText)}};
            if (!a->via.isEmpty()) e.insert("via", a->via);
            if (!a->detail.isEmpty()) e.insert("detail", a->detail);
            ways.insert(wayKey(w), e);
        }
    }
    o.insert("ways", ways);
    return o;
}

}  // namespace qtmux::rolebrief
