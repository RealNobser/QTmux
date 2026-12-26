#include "AppLanguage.h"

#include <QCoreApplication>
#include <QEvent>
#include <QQmlEngine>
#include <QScopedValueRollback>
#include <QTranslator>

namespace qtmux {

/// Antwortet nur auf das Erkennungswort für den Info-Eintrag; alles andere beantworten die Kataloge darunter.
class MenuRoleTranslator : public QTranslator {
public:
    using QTranslator::QTranslator;
    void setAbout(const QString &text) { m_about = text; }
    bool isEmpty() const override { return false; }
    QString translate(const char *context, const char *source, const char *, int) const override
    {
        if (qstrcmp(context, "QCocoaMenuItem") == 0 && qstrcmp(source, "About") == 0) return m_about;
        return {};
    }

private:
    QString m_about;
};

namespace {

// Tauscht EINEN installierten Translator gegen die .qm `<basis>_<lang>` aus :/i18n.
// Liegt keine vor (z. B. Quellsprache), wird der bisherige entfernt statt beibehalten —
// sonst bliebe beim Wechsel de->en die deutsche Übersetzung aktiv.
void swapTranslator(QTranslator *&active, const QString &base, const QString &lang)
{
    auto *next = new QTranslator(qApp);
    if (next->load(QStringLiteral("%1_%2").arg(base, lang), QStringLiteral(":/i18n"))) {
        if (active) { QCoreApplication::removeTranslator(active); active->deleteLater(); }
        QCoreApplication::installTranslator(next);
        active = next;
        return;
    }
    next->deleteLater();
    if (active) { QCoreApplication::removeTranslator(active); active->deleteLater(); active = nullptr; }
}

} // namespace

AppLanguage::AppLanguage(QQmlEngine *engine) : m_engine(engine) { qApp->installEventFilter(this); }

void AppLanguage::apply(const QString &lang)
{
    {
        const QScopedValueRollback raising(m_raising, true);
        swapTranslator(m_own, QStringLiteral("qtmux"), lang);
        swapTranslator(m_qt, QStringLiteral("qtbase"), lang);
        if (!m_roles) m_roles = new MenuRoleTranslator(qApp);
    }
    raiseMenuRoles();
    m_engine->retranslate();
}

// Qt fragt den zuletzt installierten Übersetzer zuerst: das eine Wort muss vor jedem Katalog von Qt liegen.
void AppLanguage::raiseMenuRoles()
{
    if (!m_roles) return;
    const QScopedValueRollback raising(m_raising, true);
    QCoreApplication::removeTranslator(m_roles);
    // Der Text von `actAbout` in Main.qml.
    m_roles->setAbout(QCoreApplication::translate("Main", "Über QTmux"));
    QCoreApplication::installTranslator(m_roles);
}

// QQmlApplicationEngine installiert beim ersten Laden selbst einen Übersetzer, `qt_<Sprache des Rechners>`, sofern Qt seine
// Kataloge findet. Darin steht dasselbe „Über“, und er läge obenauf.
bool AppLanguage::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == qApp && event->type() == QEvent::LanguageChange && !m_raising) raiseMenuRoles();
    return QObject::eventFilter(watched, event);
}

} // namespace qtmux
