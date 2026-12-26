#include "BarPlan.h"

#include <QtMath>

namespace qtmux::barplan {

int chooseStep(const QList<qreal> &needs, qreal width, int previous, qreal slack)
{
    if (needs.isEmpty()) return 0;
    const int last = int(needs.size()) - 1;
    int fit = 0;
    while (fit < last && needs.at(fit) > width) ++fit;
    int step = fit;
    if (previous > fit) {
        // Von der bisherigen Stufe aus zurück, solange je Stufe der Spielraum da ist.
        step = qMin(previous, last);
        while (step > fit && needs.at(step - 1) + slack <= width) --step;
        if (needs.at(step) > width) step = fit;
    }
    // Eine Stufe, die nichts gespart hat, ist keine: Sie sieht aus wie ihre Vorgängerin.
    while (step > 0 && needs.at(step - 1) == needs.at(step)) --step;
    return step;
}

qreal fieldWidth(qreal textWidth, bool icon)
{
    // Eine kaputte Messung (NaN, unendlich, negativ) darf nicht in die Umwandlung nach int.
    textWidth = textWidth > 0 ? qMin(textWidth, qreal(100000)) : 0;
    const qreal w = 2 * kFieldPadding + (icon ? kFieldIcon : 0)
                    + (icon && textWidth > 0 ? kFieldIconGap : 0) + textWidth;
    return qMax(kFieldMinWidth, qreal(qCeil(w)));
}

bool hasIcon(Field f, const StatusState &s)
{
    switch (f) {
    case Field::OwnerWaits: case Field::Waiting: case Field::Errors: case Field::Stalled:
    case Field::Inexact: case Field::Summary: return true;
    case Field::Mcp: return s.mcp == McpState::Lan;
    case Field::Vault: return s.vaultOpen;
    case Field::Broadcast: return s.broadcast;
    case Field::Sessions: case Field::Grid: case Field::Design: break;
    }
    return false;
}

namespace {

Form statusForm(Field f, int step, const StatusState &s)
{
    const auto quiet = [step](int gone) { return step >= gone ? Form::Menu : Form::Full; };
    const auto active = [step](int icon) { return step >= icon ? Form::Icon : Form::Full; };
    const int counters[] = {s.ownerWaits, s.waiting, s.errors, s.stalled, s.inexact};
    int kinds = 0;
    for (int n : counters) kinds += n > 0;
    const bool summed = step >= OneNumber && kinds > 1;
    const auto counter = [&](int n, int icon) {
        return n <= 0 ? Form::Absent : summed ? Form::Summed : active(icon);
    };
    switch (f) {
    case Field::Sessions:   return quiet(SessionsGone);
    case Field::OwnerWaits: return counter(s.ownerWaits, OwnerWaitsIcon);
    case Field::Waiting:    return counter(s.waiting, WaitingIcon);
    case Field::Errors:     return counter(s.errors, ErrorsIcon);
    case Field::Stalled:    return counter(s.stalled, StalledIcon);
    case Field::Inexact:    return counter(s.inexact, InexactIcon);
    case Field::Summary:    return summed ? Form::Icon : Form::Absent;
    case Field::Grid:       return s.grid ? quiet(GridGone) : Form::Absent;
    case Field::Mcp:
        return s.mcp != McpState::Lan ? quiet(McpLocalGone)
             : step >= McpLanShort ? Form::Short : Form::Full;
    case Field::Vault:      return s.vaultOpen ? active(VaultOpenIcon) : quiet(VaultLockedGone);
    case Field::Broadcast:  return s.broadcast ? active(BroadcastOnIcon) : quiet(BroadcastOffGone);
    case Field::Design:
        return step >= DesignGone ? Form::Menu : step >= SchemeGone ? Form::Short : Form::Full;
    }
    return Form::Absent;
}

} // namespace

StatusPlan statusAt(int step, const StatusState &s, const TextWidth &text)
{
    StatusPlan p;
    p.step = step;
    qreal rest = 2 * kStatusMargin + kStatusMore + kFieldSpacing;
    for (int i = 0; i < kFieldCount; ++i) {
        FieldPlan f{Field(i), statusForm(Field(i), step, s), 0};
        if (f.inBar()) {
            const bool bare = f.form == Form::Icon
                              && (f.field == Field::Vault || f.field == Field::Broadcast);
            f.width = fieldWidth(bare ? 0 : text(f.field, f.form), hasIcon(f.field, s));
            rest += f.width + kFieldSpacing;
        }
        p.fields.append(f);
    }
    p.sessionWidth = step >= TitleShrinks ? kSessionReserveShrunk : kSessionReserve;
    p.need = rest + p.sessionWidth;
    return p;
}

StatusPlan statusPlan(const StatusState &s, const TextWidth &text, qreal width, int previousStep)
{
    QList<StatusPlan> all;
    QList<qreal> needs;
    for (int k = 0; k < kStatusSteps; ++k) {
        all.append(statusAt(k, s, text));
        needs.append(all.constLast().need);
    }
    StatusPlan p = all.at(chooseStep(needs, width, previousStep));
    p.sessionWidth = qMax(qreal(0), p.sessionWidth + width - p.need);
    return p;
}

HeaderPlan headerAt(int step, const HeaderState &s, const HeaderMetrics &m)
{
    HeaderPlan p;
    p.step = step;
    p.inBar = QList<bool>(kButtonCount, true);
    const auto set = [&p](Button b, bool in) { p.inBar[int(b)] = in; };
    const bool lan = s.mcp == McpState::Lan;
    const bool connections = step < ConnectionsGone;
    const bool split = step < SplitGone;
    const bool close = step < CloseGone;
    const bool info = step < InfoGone;
    const bool vault = step < (s.vaultOpen ? ActiveGone : QuietGone);
    const bool broadcast = step < (s.broadcast ? ActiveGone : QuietGone);
    const bool overview = step < (s.overviewOpen ? ActiveGone : QuietGone);
    const bool mcp = step < (lan ? ActiveGone : QuietGone);
    for (Button b : {Button::Ssh, Button::Serial, Button::Connections}) set(b, connections);
    set(Button::Vault, vault);
    set(Button::CloseSession, close);
    set(Button::SplitH, split);
    set(Button::SplitV, split);
    set(Button::Broadcast, broadcast);
    set(Button::Overview, overview);
    set(Button::Design, info);
    set(Button::About, info);
    set(Button::Mcp, mcp);
    p.more = p.inBar.contains(false);
    p.dot = lan && !mcp ? MoreDot::Warn
          : (s.vaultOpen && !vault) || (s.broadcast && !broadcast) || (s.overviewOpen && !overview)
                ? MoreDot::Accent : MoreDot::None;
    p.mcpLabel = mcp && lan && s.statusBarHidden;

    // Neue Sitzung, Pfeil, Einstellungen, Suche; jede Gruppe bringt ihre Trennlinie mit.
    qreal sum = m.button + m.caret + m.button;
    int items = 4;
    const auto add = [&](int n, qreal each) { sum += n * each; items += n; };
    add((connections || vault) + close + split + broadcast, m.separator);
    add(int(p.inBar.count(true)) - (mcp ? 1 : 0), m.button);
    if (mcp) add(1, p.mcpLabel ? m.mcpLan : m.button);
    if (p.more) add(1, m.button);

    if (s.hint) {
        p.hint = step >= HintIcon ? HintForm::Icon : step >= HintShort ? HintForm::Short
                                                                       : HintForm::Full;
        p.hintWidth = p.hint == HintForm::Icon
            ? m.hintIcon
            : m.hintLead + (p.hint == HintForm::Short ? m.hintTextShort : m.hintTextFull)
                  + (s.hintClosable ? m.hintClose : m.hintTail);
        sum += p.hintWidth + m.hintGap;
    }
    sum += items * m.spacing + 2 * m.margin;
    p.searchAsButton = step >= SearchButton;
    p.searchWidth = p.searchAsButton ? m.button : step >= SearchShort ? m.searchMinShort
                                                                      : m.searchMin;
    p.searchShortText = p.searchWidth < m.searchMin;
    p.need = sum + p.searchWidth;
    return p;
}

HeaderPlan headerPlan(const HeaderState &s, const HeaderMetrics &m, qreal width, int previousStep)
{
    QList<HeaderPlan> all;
    QList<qreal> needs;
    for (int k = 0; k < kHeaderSteps; ++k) {
        all.append(headerAt(k, s, m));
        needs.append(all.constLast().need);
    }
    HeaderPlan p = all.at(chooseStep(needs, width, previousStep));
    if (!p.searchAsButton) {
        p.searchWidth = qBound(p.searchWidth, p.searchWidth + width - p.need,
                               qMax(p.searchWidth, m.searchMax));
        p.searchShortText = p.searchWidth < m.searchMin;
    }
    return p;
}

} // namespace qtmux::barplan
