#include "SmallWindow.h"

#include "BarPlan.h"
#include "PathShorten.h"

#include <QDebug>

namespace qtmux {

using namespace barplan;

namespace {

// Reihenfolge wie `barplan::Field`, `Form` und `Button`.
const char *const kFields[] = {"sessions", "ownerWaits", "waiting", "errors", "stalled", "inexact",
                               "summary", "grid", "mcp", "vault", "broadcast", "design"};
const char *const kForms[] = {"absent", "full", "short", "icon", "menu", "summed"};
const char *const kButtons[] = {"ssh", "serial", "connections", "vault", "closeSession", "splitH",
                                "splitV", "broadcast", "overview", "design", "mcp", "about"};
const char *const kHintForms[] = {"none", "full", "short", "icon"};
const char *const kDots[] = {"none", "accent", "warn"};
static_assert(std::size(kFields) == size_t(kFieldCount));
static_assert(std::size(kForms) == size_t(Form::Summed) + 1);
static_assert(std::size(kButtons) == size_t(kButtonCount));
static_assert(std::size(kHintForms) == size_t(HintForm::Icon) + 1);
static_assert(std::size(kDots) == size_t(MoreDot::Warn) + 1);

QString key(const char *s) { return QString::fromLatin1(s); }

// Liest eine Angabe und merkt sich, was nie gefragt wurde: ein Schreibfehler im QML fällt so auf.
class Reader {
    const QVariantMap &m_in;
    QStringList m_asked;
public:
    explicit Reader(const QVariantMap &in) : m_in(in) {}
    QVariant get(const char *name, bool required = true)
    {
        m_asked << key(name);
        const auto it = m_in.constFind(key(name));
        if (it != m_in.cend()) return *it;
        if (required) qWarning("SmallWindow: Eingang \"%s\" fehlt", name);
        return {};
    }
    static bool isNumber(const QVariant &v)
    {
        const int t = v.typeId();
        return t == QMetaType::Int || t == QMetaType::Double || t == QMetaType::UInt || t == QMetaType::LongLong;
    }
    // Ein falscher Typ gälte sonst still als 0 oder falsch. Fehlt der Schlüssel ganz, hat `get` das schon gesagt.
    QVariant typed(const char *n, bool ok(const QVariant &), const char *what, bool required = true)
    {
        const QVariant v = get(n, required);
        if (m_in.contains(key(n)) && !ok(v)) qWarning("SmallWindow: Eingang \"%s\" ist %s", n, what);
        return v;
    }
    int number(const char *n) { return typed(n, isNumber, "keine Zahl").toInt(); }
    qreal width(const char *n, bool required) { return typed(n, isNumber, "keine Zahl", required).toReal(); }
    bool flag(const char *n)
    {
        return typed(n, [](const QVariant &v) { return v.typeId() == QMetaType::Bool; }, "kein Ja/Nein-Wert").toBool();
    }
    void metric(const char *n, qreal &value)
    {
        if (m_in.contains(key(n))) value = width(n, false);
        else get(n, false);
    }
    McpState mcp()
    {
        const QString s = get("mcp").toString();
        if (s == QLatin1String("lan")) return McpState::Lan;
        if (s == QLatin1String("local")) return McpState::Local;
        if (s != QLatin1String("off")) qWarning("SmallWindow: mcp \"%s\" unbekannt", qPrintable(s));
        return McpState::Off;
    }
    void done() const
    {
        for (auto it = m_in.cbegin(); it != m_in.cend(); ++it)
            if (!m_asked.contains(it.key()))
                qWarning("SmallWindow: Eingang \"%s\" unbekannt", qPrintable(it.key()));
    }
};

} // namespace

void BarPlanBase::setInput(const QVariantMap &in)
{
    if (in == m_input) return;
    m_input = in;
    recompute();
    emit inputChanged();
}

void BarPlanBase::setAvailable(qreal width)
{
    if (width == m_available) return;
    m_available = width;
    recompute();
    emit availableChanged();
}

void BarPlanBase::recompute()
{
    QVariantMap next;
    if (m_available > 0 && !m_input.isEmpty()) next = compute(m_step);
    m_step = next.value(QStringLiteral("step"), -1).toInt();
    if (next == m_plan) return;
    m_plan = next;
    emit planChanged();
}

QString StatusBarPlan::shortenPath(const QString &path, int maxChars)
{
    return shortenPathFront(path, maxChars);
}

QVariantMap StatusBarPlan::compute(int previousStep) const
{
    const QVariantMap in = input();
    Reader r(in);
    StatusState s;
    s.sessions = r.number("sessions");
    s.ownerWaits = r.number("ownerWaits");
    s.waiting = r.number("waiting");
    s.errors = r.number("errors");
    s.stalled = r.number("stalled");
    s.inexact = r.number("inexact");
    s.grid = r.flag("grid");
    s.mcp = r.mcp();
    s.vaultOpen = r.flag("vaultOpen");
    s.broadcast = r.flag("broadcast");
    const QVariantMap widths = r.get("widths").toMap();
    r.done();
    QStringList missing;      // der Plan fragt je Stufe erneut; gemeldet wird einmal
    const TextWidth text = [&](Field f, Form form) {
        const QVariant v = widths.value(key(kFields[int(f)])).toMap().value(key(kForms[int(form)]));
        const QString name = key(kFields[int(f)]) + QLatin1Char('.') + key(kForms[int(form)]);
        if (!Reader::isNumber(v) && !missing.contains(name)) {
            missing << name;
            qWarning("SmallWindow: Breite \"%s\" %s", qPrintable(name), v.isValid() ? "ist keine Zahl" : "fehlt");
        }
        return v.toReal();
    };
    const StatusPlan p = statusPlan(s, text, available(), previousStep);
    QVariantMap fields;
    for (const FieldPlan &f : p.fields)
        fields.insert(key(kFields[int(f.field)]),
                      QVariantMap{{QStringLiteral("form"), key(kForms[int(f.form)])},
                                  {QStringLiteral("width"), f.width},
                                  {QStringLiteral("inBar"), f.inBar()}});
    return {{QStringLiteral("step"), p.step}, {QStringLiteral("need"), p.need},
            {QStringLiteral("sessionWidth"), p.sessionWidth}, {QStringLiteral("fields"), fields}};
}

QVariantMap HeaderBarPlan::compute(int previousStep) const
{
    const QVariantMap in = input();
    Reader r(in);
    HeaderState s;
    s.mcp = r.mcp();
    s.vaultOpen = r.flag("vaultOpen");
    s.overviewOpen = r.flag("overviewOpen");
    s.broadcast = r.flag("broadcast");
    s.statusBarHidden = r.flag("statusBarHidden");
    s.hint = r.flag("hint");
    s.hintClosable = r.flag("hintClosable");
    HeaderMetrics m;
    m.hintTextFull = r.width("hintTextFull", s.hint);
    m.hintTextShort = r.width("hintTextShort", s.hint);
    r.metric("button", m.button);
    r.metric("caret", m.caret);
    r.metric("separator", m.separator);
    r.metric("spacing", m.spacing);
    r.metric("margin", m.margin);
    r.metric("mcpLan", m.mcpLan);
    r.metric("searchMin", m.searchMin);
    r.metric("searchMinShort", m.searchMinShort);
    r.metric("searchMax", m.searchMax);
    r.metric("hintGap", m.hintGap);
    r.metric("hintIcon", m.hintIcon);
    r.metric("hintLead", m.hintLead);
    r.metric("hintClose", m.hintClose);
    r.metric("hintTail", m.hintTail);
    r.done();
    const HeaderPlan p = headerPlan(s, m, available(), previousStep);
    QVariantMap shows;
    for (int i = 0; i < kButtonCount; ++i) shows.insert(key(kButtons[i]), p.shows(Button(i)));
    return {{QStringLiteral("step"), p.step}, {QStringLiteral("need"), p.need},
            {QStringLiteral("shows"), shows}, {QStringLiteral("more"), p.more},
            {QStringLiteral("dot"), key(kDots[int(p.dot)])},
            {QStringLiteral("mcpLabel"), p.mcpLabel},
            {QStringLiteral("searchAsButton"), p.searchAsButton},
            {QStringLiteral("searchWidth"), p.searchWidth},
            {QStringLiteral("searchShortText"), p.searchShortText},
            {QStringLiteral("hint"), key(kHintForms[int(p.hint)])},
            {QStringLiteral("hintWidth"), p.hintWidth}};
}

void HeaderBarPlan::checkRoom(qreal room) const
{
#ifdef QT_DEBUG
    const qreal planned = plan().value(QStringLiteral("searchWidth")).toReal();
    if (planned - room > 1) qWarning("HeaderBar: Suchfeld %.0f geplant, Platz %.0f", planned, room);
#else
    Q_UNUSED(room)
#endif
}

void SidebarAutoState::set(const SidebarAuto &s)
{
    if (s == m_state) return;
    m_state = s;
    emit changed();
}
void SidebarAutoState::start(int windowWidth, int savedWidth, bool savedCollapsed)
{
    set(SidebarAuto::started(windowWidth, savedWidth, savedCollapsed));
}
void SidebarAutoState::resized(int windowWidth) { set(m_state.resized(windowWidth)); }
void SidebarAutoState::toggle(int windowWidth) { set(m_state.toggled(windowWidth)); }
void SidebarAutoState::dragged(int windowWidth, int newWidth)
{
    set(m_dragFrom.value_or(m_state).dragged(windowWidth, newWidth));
}

RiseAnnouncer::RiseAnnouncer(QObject *parent) : QObject(parent)
{
    m_clock.start();
    m_retry.setSingleShot(true);
    connect(&m_retry, &QTimer::timeout, this, &RiseAnnouncer::feed);
}

void RiseAnnouncer::setValues(const QList<int> &v)
{
    if (v == m_values) return;
    m_values = v;
    emit valuesChanged();
    feed();
}

void RiseAnnouncer::feed()
{
    const AnnounceThrottle::Result r = m_throttle.update(m_clock.elapsed(), m_values);
    if (r.retryInMs >= 0) m_retry.start(int(r.retryInMs));
    else m_retry.stop();
    if (r.index >= 0) emit announce(r.index);
}

} // namespace qtmux
