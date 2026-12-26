#pragma once

#include <QObject>
#include <QString>

class QQmlEngine;
class QTranslator;

namespace qtmux {

class MenuRoleTranslator;

/// Die Übersetzer des Programms und ihr Wechsel zur Laufzeit.
///
/// 🔑 Zwei Kataloge (QTMUX-117): `qtmux_<lang>` trägt unsere eigenen Texte, `qtbase_<lang>` die
/// von Qt selbst gestellten — vor allem die Beschriftungen der Standardknöpfe (Kontext
/// QPlatformTheme: "OK", "Cancel", "Save"…). Ohne den zweiten heißt der Abbrechen-Knopf jedes
/// AppDialog auch auf Deutsch "Cancel", egal wie vollständig unsere .ts sind. Beide liegen
/// eingebettet vor (s. CMakeLists), damit sie in der gepackten App genauso da sind wie im
/// Entwickler-Build.
///
/// 🔑 Darüber ein dritter Übersetzer für ein einziges Wort (QTMUX-225): Unter macOS legt Qt jeden Menüeintrag, dessen Text
/// mit der Übersetzung von „About“ beginnt oder endet, als Info-Eintrag ins Programm-Menü (qcocoamenuitem.mm,
/// `detectMenuRole`). qtbase_de sagt dafür „Über“, und so verschwand „Übersicht“ aus dem Menü „Ansicht“. Hier heißt das Wort
/// wie unser Info-Eintrag selbst, „Über QTmux“.
class AppLanguage : public QObject {
public:
    explicit AppLanguage(QQmlEngine *engine);

    /// Setzt die Sprache und stößt die Neuübersetzung aller QML-Bindings an.
    void apply(const QString &lang);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void raiseMenuRoles();

    // Die Übersetzer gehören der Anwendung.
    QQmlEngine *m_engine;
    QTranslator *m_own = nullptr;   // eigene Texte (qtmux_<lang>)
    QTranslator *m_qt = nullptr;    // Qt-Standardtexte (qtbase_<lang>)
    MenuRoleTranslator *m_roles = nullptr;
    bool m_raising = false;
};

} // namespace qtmux
