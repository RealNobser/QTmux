#pragma once

#include "SavedView.h"

#include <functional>

/// Was beim Wiederherstellen einer Sicht geschieht (QTMUX-210), als reine Rechnung ohne Seiteneffekte: Sie startet,
/// schließt und schreibt nichts. Eine Sicht ERGÄNZT, was fehlt; darum hat der Ausgang kein Feld für ein Schließen
/// oder Ändern.
namespace qtmux::savedview {

struct RunningSession {
    QString uid;
    QString agentId;                ///< leer = kein Agent
    QString agentSessionRef;        ///< Kennung des Gesprächs; leer = nicht bekannt
};

struct PlanInput {
    QList<RunningSession> running;
    int nextWindowId = 1;           ///< diese und alle höheren sind frei
    int nextPaneId = 1;
    /// Projekte, Familien und wer welche Rolle hat. Auch eine Sitzung, die gerade nicht läuft, besetzt ihre
    /// Rolle, solange sie im Aufbau steht.
    hierarchy::Hierarchy structure;
    /// Gibt es dieses Verzeichnis? Nie für einen Netzpfad gefragt (`LinkDetector::isNetworkPath`): Schon die Frage
    /// spräche mit dem Server. Ohne Funktion wird nichts geprüft.
    std::function<bool(const QString &)> directoryExists;
    bool startAgents = true;        ///< Häkchen „Agenten starten“
};

/// Warum etwas nicht so kommt, wie es in der Sicht steht.
enum class Reason {
    // Die Sitzung wird nicht angelegt:
    DirectoryMissing,               ///< `detail`: Verzeichnis
    DuplicateSession,               ///< dieselbe Kennung steht schon weiter vorn in der Sicht
    // Die Sitzung wird angelegt, aber ohne ihren Agenten:
    ConversationRunning,            ///< `detail`: Sitzung, in der das Gespräch läuft
    ConversationTwice,              ///< `detail`: Sitzung der Sicht, die es bekommt
    StartLineUnknown,               ///< er hat seine Kennung gemeldet, aber niemand weiß, womit er gestartet wurde
    // Die Sitzung wird angelegt, aber ohne die Rolle aus der Sicht:
    NodeMissing,                    ///< Projekt oder Familie gibt es hier nicht; `detail`: Kennung
    RoleMisplaced,                  ///< diese Rolle gibt es an einem solchen Knoten nicht
    RoleTaken,                      ///< es gibt sie je Knoten einmal (`RoleTraits::uniquePerNode`); `detail`: Sitzung, die sie hat
    RoleDiffersHere,                ///< die Sitzung hat im Aufbau schon eine andere Zugehörigkeit; die bleibt
    // Die Sitzung wird angelegt, der Mensch soll es wissen:
    NetworkPath                     ///< Verzeichnis, Programm, SSH-Schlüssel oder Port auf einem anderen Rechner, nicht geprüft;
                                    ///< schon das Anlegen spricht ihn an. `detail`: Pfad
};
/// Bleibt die Sitzung aus diesem Grund ganz weg?
bool preventsSession(Reason r);

struct Note {
    QString sessionUid;
    int window = 0;                 ///< Stelle in `SavedView::windows`
    Reason reason = Reason::DirectoryMissing;
    QString detail;
    bool operator==(const Note &) const = default;
};

struct PlannedPane {
    int paneId = 0;
    /// So wird die Sitzung angelegt: Kennung aus der Sicht, Agent und Rolle nach den Regeln. Die Startzeile ist
    /// frei von einer Auswahl des Gesprächs, die steht allein in `agentSessionRef`. Ausnahme: Eine Auswahl in
    /// Anführungszeichen lässt `AgentRegistry::cleanStartLine` stehen; gegen Doppelstarts ist sie berücksichtigt.
    SessionEntry session;
    /// Den Agenten jetzt starten? Sonst nur vormerken, was in `session` steht.
    bool startAgent = false;
    bool operator==(const PlannedPane &) const = default;
};

struct PlannedWindow {
    int windowId = 0;
    int source = 0;                 ///< Stelle in `SavedView::windows`
    bool partial = false;           ///< nur ein Teil des gespeicherten Fensters
    QString name;
    QString group;
    QList<PlannedPane> panes;
    int activePane = 0;             ///< Stelle in `panes`
    Layout layout;                  ///< Blätter zeigen auf `panes`
    bool operator==(const PlannedWindow &) const = default;
};

struct Plan {
    QStringList kept;               ///< laufende Sitzungen der Sicht; unberührt
    QList<PlannedWindow> windows;   ///< neu anzulegen, in der Reihenfolge der Sicht
    QList<Note> notes;
    /// Sitzung, die in der Sicht vorn war, falls sie läuft oder angelegt wird; sonst leer.
    QString focusSession;
    int nextWindowId = 1;           ///< danach frei
    int nextPaneId = 1;
};

Plan planRestore(const SavedView &view, const PlanInput &input);

}  // namespace qtmux::savedview
