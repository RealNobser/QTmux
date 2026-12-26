#pragma once

#include "SavedViewPaths.h"
#include "SavedViewStructure.h"
#include "SavedViews.h"

#include <QElapsedTimer>
#include <QHash>

/// Innenteil von `SavedViews`: was eine Vorschau weiß, und die Hälfte, die mit dem anderen Rechner zu tun hat
/// (`SavedViewsTravel.cpp`). Sonst bindet das niemand ein.
namespace qtmux {

namespace viewtravel {

/// Fragt nach Ordnern, jeden einmal, und nie unter einem Ordner, den es schon nicht gibt. Nach Netzpfaden und Pfaden vom
/// anderen System fragt es nie (`mayAskFor`).
class Folders {
public:
    bool exists(const QString &path);
    /// Für den Vergleich von Verzeichnissen (`StructureInput::normalize`).
    QString normalized(const QString &path);
    /// Von außen: Nach `kPatienceMs` fragt es nicht mehr, und `gaveUp` steht.
    bool limited = false;
    bool gaveUp = false;
    static constexpr int kPatienceMs = 2000;

private:
    bool ask(const QString &path);
    QHash<QString, bool> m_known;
    QHash<QString, QString> m_normalized;
    qint64 m_spentNs = 0;
};

QString shown(const QString &text);
bool isFromFile(const QString &id);
bool markFromFile(const QString &id, bool on);
QStringList omissionLines(const QList<savedview::Omission> &omitted);
/// Derselbe Verlauf, nur Text, Farben und Links: Eine Abfrage darin beantwortete das Terminal sonst in die neue Shell.
QByteArray harmlessHistory(const QByteArray &history);

}  // namespace viewtravel

struct SavedViews::Prepared {
    bool ok = false;
    QString message;
    savedview::SavedView view;             ///< Ordner schon ersetzt
    savedview::Plan plan;
    savedview::SettingsComparison settings;
    QVariantList look;                     ///< Ansicht des Fensters, die anders ist: {label, here, there}
    QList<QPair<QString, int>> sameTalk;   ///< Sitzung und Fenster: könnte dasselbe Gespräch bekommen wie eine andere
    QString structure;
    QString stamp;

    bool outside = false;                  ///< von einer anderen Installation oder aus einer Datei
    bool mustConfirm = false;
    viewtravel::Folders folders;
    QList<savedview::FolderRule> rules;
    QString ruleProblem;
    QStringList untouched;
    savedview::MissingFolders missing;     ///< Ordner wie in der Datei, für die auch die Regeln keinen vorhandenen ergeben
    bool compared = false;                 ///< der Aufbau ist lesbar und steht in der Sicht
    savedview::StructureComparison comparison;
    savedview::StructureChoice choice;
    savedview::StructureAdoption adoption; ///< `structure` ist auch ohne Wahl der Aufbau, mit dem gerechnet wird
    int adopted = 0;
    bool takeRights = false;
    bool firstSetup = false;
    QString problem;                       ///< warum es mit dieser Wahl nicht geht
};

namespace viewtravel {
/// Satz zu den Gesprächen der Agenten; leer, wenn keine Sitzung einen hat oder die Sicht von hier ist.
QString talkText(const SavedViews::Prepared &p);
/// Liest `choice.rules`, ersetzt die Ordner in `p.view` und nennt, was dann noch fehlt.
void replaceMissing(SavedViews::Prepared &p, const QVariantMap &choice);
/// Was die Vorschau vom Aufbau zeigt, für den Stempel.
void addSetup(const SavedViews::Prepared &p, const QVariantMap &choice, const std::function<void(const QByteArray &)> &add);
}

}  // namespace qtmux
