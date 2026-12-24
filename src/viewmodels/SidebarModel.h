#pragma once

#include <QAbstractListModel>
#include <QList>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <qqmlintegration.h>

#include "SessionModel.h"   // vollständiger Typ für Q_PROPERTY(SessionModel*)
#include "TaskBoard.h"      // vollständiger Typ für Q_PROPERTY(TaskBoard*)
#include "WindowModel.h"    // vollständiger Typ für Q_PROPERTY(WindowModel*)

namespace qtmux {

class HierarchyStore;
class Window;

/// Reihenfolge und Abschnitte der Seitenleiste (QTMUX-168, Stufe 3, Teil B): ein Anzeige-Modell
/// über `WindowModel`, das die Fenster nach Familie und Projekt ordnet.
///
/// 🔑 Es ändert an `WindowModel` nichts: weder die gespeicherte Reihenfolge noch `list_windows`.
/// **Ohne Aufbau ist es die Identität** (gleiche Reihenfolge, Abschnitt = Gruppe), und die
/// Seitenleiste bleibt pixelgleich.
///
/// Abbildung:
/// - Ein Fenster steht bei dem Knoten der ERSTEN Sitzung (Reihenfolge der Panes), die eine
///   Zugehörigkeit hat; die aktive Sitzung zählt nicht, sonst spränge die Kachel beim
///   Pane-Wechsel. 🔑 Für diese EINE Sitzung spricht die ganze Kachel (`speakerSid`, `details`):
///   Rolle, Titel, Auftrag, Fortschritt, Ziehen. Weitere Panes mit eigener Zugehörigkeit oder
///   eigenem Auftrag nennt `details().others`.
/// - Reihenfolge: Fenster ohne Projekt wie in `WindowModel` (mit Gruppen) · je Familie die
///   Fenster an der Familie, dann ihre Projekte · Projekte ohne Familie. Im Projekt stehen die
///   Coordinators oben (ohne Einzug), die übrigen eingerückt; sonst gilt die Reihenfolge von
///   `WindowModel`.
/// - Die Gruppe eines Fensters im Projekt bleibt gespeichert, wirkt aber nicht (`group` ist
///   dann leer); fällt es aus dem Projekt, steht es wieder in seiner Gruppe.
/// - Abschnitt (`section`): ohne Projekt der Gruppenname, sonst
///   `\x1F<Familie>\x1F<Projekt>` (Projekt leer = Fenster an der Familie). Das Steuerzeichen
///   kommt in keinem Gruppennamen vor.
///
/// Änderungen gehen als Einfüge-, Entfern- und Verschiebe-Signale hinaus (die kleinste Zahl
/// Verschiebungen), nie als Zurücksetzen: Kacheln behalten Hover, Ziehen und Umbenennen.
class SidebarModel : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(qtmux::WindowModel *windows READ windows WRITE setWindows NOTIFY windowsChanged)
    Q_PROPERTY(qtmux::SessionModel *sessions READ sessions WRITE setSessions NOTIFY sessionsChanged)
    /// Auftragsbuch für `details`; wird ohne Aufbau nie gefragt.
    Q_PROPERTY(qtmux::TaskBoard *board READ board WRITE setBoard NOTIFY boardChanged)
    /// Zählt jede Änderung an Reihenfolge, Abschnitten oder Einklappen; QML bindet daran neu.
    Q_PROPERTY(int revision READ revision NOTIFY changed)
    /// Steht mindestens ein Fenster im Aufbau? Der eine Schalter, an dem alles Zusätzliche der
    /// Leiste hängt; er meldet sich nur, wenn der Aufbau entsteht oder verschwindet.
    Q_PROPERTY(bool hasStructure READ hasStructure NOTIFY structureChanged)
    /// Gibt es Familien oder Projekte, auch ohne Fenster darin? Dann hat die Leiste Köpfe und Ziele.
    Q_PROPERTY(bool hasNodes READ hasNodes NOTIFY changed)

public:
    enum Roles {
        SectionRole = Qt::UserRole + 100,
        SourceRowRole,
        InHierarchyRole,   ///< steht unter einer Familie oder einem Projekt
        NestedRole,        ///< eingerückt an der Führungslinie (im Projekt, kein Coordinator)
        MemberRoleRole,    ///< Rolle der Sitzung, die den Platz bestimmt („none“ = ohne)
        NodeKindRole,      ///< none | family | project
        NodeIdRole,
        FamilyIdRole,
        ProjectIdRole,
        MemberUidRole,     ///< Kennung der Sitzung, die den Platz bestimmt
        MemberSidRole,     ///< ihre Nummer (-1 = keine)
        NodeCollapsedRole, ///< Familie oder Projekt eingeklappt: Kachel verborgen
    };
    Q_ENUM(Roles)

    explicit SidebarModel(QObject *parent = nullptr);

    WindowModel *windows() const { return m_windows; }
    void setWindows(WindowModel *m);
    SessionModel *sessions() const { return m_sessions; }
    void setSessions(SessionModel *m);
    TaskBoard *board() const { return m_board; }
    void setBoard(TaskBoard *b);
    int revision() const { return m_revision; }
    bool hasStructure() const { return m_structured; }
    bool hasNodes() const { return m_hasNodes; }

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    /// Zeile in `WindowModel` zur Zeile der Leiste und zurück (-1 = keine).
    Q_INVOKABLE int sourceRow(int row) const;
    Q_INVOKABLE int rowForSource(int sourceRow) const;
    /// Nummer der nächsten Sitzung mit diesem Zustand (`SessionModel::Alert`) hinter `fromSid`, für
    /// den Klick auf „wartet“, „Fehler“, „steht still“ (QTMUX-204): Fenster in der Reihenfolge der
    /// Leiste, darin die Teilfenster der Reihe nach, mit Umlauf; -1 = es gibt keine. Sitzungen in
    /// eingeklappten Abschnitten zählen mit, denn auch die Zahl zählt sie.
    Q_INVOKABLE int nextSessionWith(int alert, int fromSid) const;
    /// Platz einer Zeile für die Kachel: {inHierarchy, nested, collapsed, role, nodeKind, nodeId,
    /// uid, sid}. Leer bei ungültiger Zeile. QML bindet mit `revision`.
    Q_INVOKABLE QVariantMap place(int row) const;

    /// Nummer der Sitzung, für die die Kachel dieses Fensters spricht (die seinen Platz bestimmt);
    /// -1 = Fenster ohne Platz im Aufbau, dann gilt wie bisher das aktive Pane.
    Q_INVOKABLE int speakerSid(QObject *window) const;
    /// Was die Kachel im Aufbau über ihre Sitzung und die übrigen Panes sagt: {sid, task (wie
    /// `TaskBoard::tileFor`, fehlt ohne Auftrag),
    /// wait {count, sid, taskId, text} (was im ganzen Fenster auf den Menschen wartet; fehlt ohne),
    /// others: [{sid, title, role, roleName, place, task}]}. `others` sind die Panes mit anderer
    /// Zugehörigkeit (Knoten oder Rolle) oder eigenem Auftrag. Leer ohne Platz im Aufbau, und
    /// dann ohne Frage an das Auftragsbuch.
    Q_INVOKABLE QVariantMap details(QObject *window) const;
    /// Satz für den Dialog nach dem Ziehen: umgehängt wird nur `sid`, die übrigen Panes des
    /// Fensters bleiben. Leer, wenn es keine übrigen gibt.
    Q_INVOKABLE QString moveNote(QObject *window, int sid) const;

    /// Warum dieses Fenster in keine Gruppe kann (es gehört zu einem Projekt oder einer Familie),
    /// als Satz; leer = es kann. Dieselbe Regel gilt in `WindowModel::setWindowGroup`, also auch für
    /// MCP. QML bindet mit `revision`.
    Q_INVOKABLE QString groupLock(QObject *window) const;

    /// Kopf eines Abschnitts. Gruppe: {hierarchy: false}. Sonst {hierarchy: true, familyId,
    /// familyName, familyShort, familyCount, familyCollapsed, firstOfFamily, projectId,
    /// projectName, projectShort, projectCount, projectCollapsed}. `firstOfFamily`: dieser
    /// Abschnitt ist der erste sichtbare seiner Familie (dort steht der Familienkopf).
    Q_INVOKABLE QVariantMap header(const QString &section) const;
    /// Köpfe über einem Abschnitt der Hierarchie, je Eintrag wie `header`: zuerst die Knoten OHNE
    /// Fenster, die in der Ordnung davor stehen, zuletzt der eigene. Eine Familie, deren eigener
    /// Abschnitt leer ist, bekommt ihre Zeile vor dem ersten ihrer Projekte. Leer bei Gruppen.
    Q_INVOKABLE QVariantList heads(const QString &section) const;
    /// Knoten ohne Fenster hinter dem letzten Abschnitt; ohne Fenster im Aufbau alle.
    Q_INVOKABLE QVariantList trailingHeads() const { return m_trailingHeads; }
    /// Haltepunkte für die Tastatur in sichtbarer Reihenfolge: {kind: group | family | project |
    /// window, id (Name, Knoten, Fenster-Kennung), row (-1 = hinter der letzten Kachel), collapsed,
    /// familyId, group}. Was ein eingeklappter Knoten verbirgt, fehlt; ob eine Gruppe eingeklappt
    /// ist, weiß nur die Leiste.
    Q_INVOKABLE QVariantList stops() const;
    /// Erstes Verzeichnis des Projekts (leer = keines), für „Rollensatz anlegen …“.
    Q_INVOKABLE QString projectDir(const QString &projectId) const;
    /// Fenster, die unter dieser Gruppe stehen (ohne die in einem Projekt).
    Q_INVOKABLE int groupSize(const QString &name) const;
    /// Was unter diesem Knoten auf den Menschen wartet: {count, loose, attention, text}. `count`
    /// zählt die Einträge von „Wartet auf Sie“ (`TaskBoard::waitingAll`), die zum Knoten gehören
    /// oder an einer Sitzung in einem seiner Fenster hängen, jeden einmal; dieselben Einträge
    /// nennen die Kacheln (`details().wait`). `loose`: davon an keiner Kachel (unbesetzte Stelle,
    /// Sitzung läuft nicht), sie zeigt allein der Kopf. `attention`: Sitzungen, die sich melden,
    /// über alle Panes. `text`: je Eintrag eine Zeile. `kind` family zählt ihre Projekte mit.
    Q_INVOKABLE QVariantMap waiting(const QString &kind, const QString &id) const;

    /// Einklappen je Familie und Projekt; gemerkt in der Einstellung `sidebar/collapsedNodes`.
    Q_INVOKABLE bool isCollapsed(const QString &kind, const QString &id) const;
    Q_INVOKABLE void setCollapsed(const QString &kind, const QString &id, bool collapsed);
    Q_INVOKABLE void toggleCollapsed(const QString &kind, const QString &id);
    /// Liegt das Fenster in einem eingeklappten Projekt oder einer eingeklappten Familie,
    /// klappt genau dessen Weg auf (Entwurf: „nur dieses Projekt klappt auf“). Wahr, wenn
    /// sich etwas änderte.
    Q_INVOKABLE bool reveal(int sourceRow);

    /// Umsortieren innerhalb eines Abschnitts der Hierarchie (Familie bzw. Projekt): Kachel der
    /// Zeile `from` an den Platz der Zeile `to`. Die Reihenfolge merkt sich die Leiste je Knoten
    /// (Einstellung `sidebar/nodeOrder`, Fenster-Kennungen); `WindowModel` bleibt unberührt,
    /// sonst übernähme das Fenster dort still die Gruppe seiner neuen Nachbarschaft. Coordinators
    /// bleiben oben. Falsch, wenn die Zeilen nicht im selben Abschnitt der Hierarchie liegen.
    Q_INVOKABLE bool moveInNode(int from, int to);

    /// Test-Nähte: eigene Ablage statt der Prozess-Instanz; Einstellungen nicht anfassen.
    void setStoreForTest(HierarchyStore *s);
    void setPersistForTest(bool persist) { m_persist = persist; if (!persist) { m_collapsed.clear(); m_nodeOrder.clear(); } }

signals:
    void windowsChanged();
    void sessionsChanged();
    void boardChanged();
    void changed();
    void structureChanged();

private:
    struct Row {
        Window *window = nullptr;
        QString section;
        QString group;          // wirksame Gruppe (leer im Projekt)
        bool inHierarchy = false;
        bool nested = false;
        bool top = false;       // Coordinator oben im Projekt
        QString role = QStringLiteral("none");
        QString nodeKind = QStringLiteral("none");
        QString nodeId;
        QString familyId;
        QString projectId;
        QString memberUid;
        int memberSid = -1;
        bool collapsed = false;
        bool sameDisplay(const Row &o) const;
    };

    struct Wait {
        int sid = -1;
        QString node;       // „project:<id>“ | „family:<id>“; leer = gehört zu keinem Knoten
        QString familyId;   // Familie des Knotens
        QString taskId;
        QString text;
    };
    const QList<Wait> &waits() const;   // gemerkt je Stand von `m_board`
    int rowOfSession(int sid) const;    // Zeile des Fensters im Aufbau, das die Sitzung zeigt

    HierarchyStore *store() const;
    void connectStore();
    void connectSource();
    void rebuildAll();                  // Zurücksetzen (nur bei Zurücksetzen der Quelle)
    void sync();                        // Wunschstand herstellen, mit kleinsten Änderungen
    QList<Row> desired() const;
    Row describe(Window *w) const;
    int indexOfWindow(const Window *w) const;
    static QString nodeKey(const QString &kind, const QString &id);
    void loadCollapsed();
    void saveCollapsed() const;
    void saveNodeOrder() const;
    /// Ordnet die Zeilen eines Abschnitts: Coordinators oben, dann die gemerkte Reihenfolge,
    /// dann die übrigen in der Reihenfolge von `WindowModel`.
    void orderSection(QList<Row> &rows, const QString &section) const;
    void bump();
    /// Die Namensregel für `SessionModel::displayName`.
    QString nameOf(const Session *s) const;
    /// Rechnet die Köpfe neu; wahr, wenn sich etwas änderte (auch nur ein Name).
    bool refreshHeads();
    QVariantMap nodeHead(const QString &familyId, const QString &projectId, bool first) const;

    QPointer<WindowModel> m_windows;
    QPointer<SessionModel> m_sessions;
    QPointer<TaskBoard> m_board;
    mutable QList<Wait> m_waits;
    mutable int m_waitsRevision = -1;
    HierarchyStore *m_storeForTest = nullptr;
    QPointer<HierarchyStore> m_connectedStore;
    QList<Row> m_rows;
    QSet<QString> m_collapsed;
    QHash<QString, QList<int>> m_nodeOrder;   // Abschnitt → Fenster-Kennungen
    int m_revision = 0;
    bool m_structured = false;
    bool m_hasNodes = false;
    QHash<QString, QVariantList> m_heads;     // Abschnitt → Köpfe darüber
    QVariantList m_trailingHeads;
    bool m_persist = true;
    bool m_syncing = false;
};

} // namespace qtmux
