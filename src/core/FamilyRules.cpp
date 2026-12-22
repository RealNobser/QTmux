#include "FamilyRules.h"

#include <QCoreApplication>

namespace qtmux::familyrules {

namespace {

QString tr(const char *text) { return QCoreApplication::translate("qtmux::familyrules", text); }

bool refuse(QString *why, const QString &text)
{
    if (why) *why = text;
    return false;
}

/// Zeichen, die eine Zeile vortäuschen oder die Anzeige drehen (dieselben, die `cleanName` entfernt).
bool hasControl(const QString &s)
{
    for (const QChar c : s) {
        const char16_t u = c.unicode();
        if (c.category() == QChar::Other_Control || c.category() == QChar::Separator_Line
            || c.category() == QChar::Separator_Paragraph || (u >= 0x202A && u <= 0x202E) || (u >= 0x2066 && u <= 0x2069)
            || u == 0x200E || u == 0x200F || u == 0x061C)
            return true;
    }
    return false;
}

}  // namespace

QString familyByName(const Hierarchy &h, const QString &name)
{
    const QString n = name.trimmed();
    if (n.isEmpty()) return {};
    for (const hierarchy::Family &f : h.families())
        if (f.name.trimmed().compare(n, Qt::CaseInsensitive) == 0) return f.id;
    return {};
}

QString projectNameProblem(const QString &name, const QString &shortName)
{
    if (name.trimmed().isEmpty()) return tr("Der Name des Projekts darf nicht leer sein.");
    return hasControl(name.trimmed()) || hasControl(shortName.trimmed())
               ? tr("Ein Name darf keine Zeilenumbrüche und keine Steuerzeichen enthalten.") : QString();
}

QString nameProblem(const Hierarchy &h, const QString &name, const QString &exceptId)
{
    const QString n = name.trimmed();
    if (n.isEmpty()) return tr("Der Name der Familie darf nicht leer sein.");
    if (hasControl(n)) return tr("Ein Name darf keine Zeilenumbrüche und keine Steuerzeichen enthalten.");
    for (const hierarchy::Family &f : h.families())
        if (f.id != exceptId && f.name.trimmed().compare(n, Qt::CaseInsensitive) == 0)
            return tr("Eine Familie „%1“ gibt es schon.").arg(f.name);
    return {};
}

bool create(Hierarchy *h, const QString &id, const QString &name, QString *why)
{
    if (h->family(id)) return refuse(why, tr("Diese Familie gibt es schon."));
    if (const QString p = nameProblem(*h, name); !p.isEmpty()) return refuse(why, p);
    return h->upsertFamily({id, name.trimmed()}, why);
}

bool rename(Hierarchy *h, const QString &id, const QString &name, QString *why)
{
    if (!h->family(id)) return refuse(why, tr("Diese Familie gibt es nicht."));
    if (const QString p = nameProblem(*h, name, id); !p.isEmpty()) return refuse(why, p);
    return h->upsertFamily({id, name.trimmed()}, why);
}

bool moveProject(Hierarchy *h, const QString &projectId, const QString &familyId, QString *why)
{
    const hierarchy::Project *p = h->project(projectId);
    if (!p) return refuse(why, tr("Dieses Projekt gibt es nicht."));
    if (!familyId.isEmpty() && !h->family(familyId)) return refuse(why, tr("Diese Familie gibt es nicht."));
    hierarchy::Project moved = *p;
    moved.familyId = familyId;
    return h->upsertProject(moved, why);
}

Impact impactBetween(const Hierarchy &before, const Hierarchy &after, const taskbook::Book &book)
{
    Impact out;
    const auto unstaffed = [](const Hierarchy &h, const taskbook::Task &t) {
        for (const hierarchy::Gate &g : taskbook::gatesOf(h, t)) {
            const QString key = hierarchy::gateKey(g);
            const taskbook::GateState s = taskbook::gateState(t, key);
            if (s != taskbook::GateState::Passed && s != taskbook::GateState::Waived
                && taskbook::gateJudges(h, t, key).isEmpty())
                return true;
        }
        return false;
    };
    for (const taskbook::Task &t : book.tasks()) {
        if (taskbook::isClosed(t.state)) continue;
        const bool detached = !taskbook::orphansOf(before, t).any() && taskbook::orphansOf(after, t).any();
        const bool release = taskbook::releaseApprovers(before, t).sessions != taskbook::releaseApprovers(after, t).sessions;
        const bool gate = !unstaffed(before, t) && unstaffed(after, t);
        out.detached += detached;
        out.releaseChanged += release;
        out.gatesUnstaffed += gate;
        if (detached || release || gate)
            out.affected << taskbook::nodeKey(t.ref.node) + QLatin1Char('#') + QString::number(t.ref.number);
    }
    out.affected.sort();
    return out;
}

}  // namespace qtmux::familyrules
