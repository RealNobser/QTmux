# 10 · Rollen und Hierarchie

*[English version](../en/roles.md)*

Mehrere Agenten an einem Vorhaben brauchen eine Aufteilung: Einer führt, einer setzt um, einer prüft. QTmux
kennt dafür Projekte, Rollen und ein Auftragsbuch. Dieses Kapitel zeigt, wie Sie das aufbauen und wie es
zusammenspielt.

**Inhalt:** [1 Wozu Rollen?](#1-wozu-rollen) · [2 Die Begriffe](#2-die-begriffe-auf-einer-seite) ·
[3 Ein Projekt entsteht](#3-ein-projekt-entsteht) · [4 Rollen vergeben](#4-rollen-vergeben) ·
[5 Rollensatz](#5-ein-rollensatz-startet-alles-auf-einmal) · [6 Rollenbrief](#6-was-ein-agent-über-seine-rolle-erfährt) ·
[7 Familien](#7-familien-mehrere-projekte-zusammen) · [8 Wer darf was?](#8-wer-darf-was) ·
[9 Aufträge](#9-der-weg-eines-auftrags) · [10 Projekteinstellungen](#10-projekteinstellungen) ·
[11 Übersicht](#11-die-übersicht) · [12 Nach einem Neustart](#12-nach-einem-neustart) ·
[13 Fragen und Antworten](#13-fragen-und-antworten)

> **Zu den Bildern und Kürzeln.** Die Bilder zeigen eine erfundene Umgebung. Die Menüleiste steht darin im
> Fenster; unter macOS steht sie oben am Bildschirmrand. Kürzel nennt der Text als „macOS / Windows und Linux“. Die
> Bilder und die Klickwege stammen aus QTmux unter macOS.

## 1 Wozu Rollen?

**Ohne Rollen** ist jede Sitzung gleich. Welcher Agent führt und welcher prüft, wissen nur Sie, und Sie tragen jede
Nachricht zwischen ihnen selbst weiter.

**Mit Rollen** weiß jeder Agent, wozu er da ist, an wen er meldet und wer mit ihm arbeitet. Aufträge haben eine
Nummer, einen Stand und eine Prüfung, und QTmux zeigt Ihnen an einer Stelle, was auf Ihre Entscheidung wartet.

Rollen sind freiwillig. Wer kein Projekt anlegt, arbeitet weiter wie bisher.

## 2 Die Begriffe auf einer Seite

| Begriff | Bedeutung |
|---|---|
| **Sitzung** | Ein Terminal in QTmux, zu erkennen an seiner Nummer (`#5`). Darin läuft eine Shell oder ein Agent. |
| **Projekt** | Sitzungen, die am selben Vorhaben arbeiten, meist an einem Git-Verzeichnis. |
| **Familie** | Mehrere Projekte, die zusammengehören. Ein Projekt gehört zu höchstens einer Familie. |
| **Rolle** | Die Aufgabe einer Sitzung in ihrem Projekt oder ihrer Familie. |
| **Auftrag** | Ein Eintrag im Auftragsbuch, etwa `A-1`, mit Empfänger, Stand und Urteilen. |

Es gibt fünf Rollen. Jede hat ein eigenes Zeichen und eine eigene Farbe; beides sehen Sie in der Seitenleiste, im
Dialog und in der Übersicht.

| Rolle | Zeichen | Farbe | Aufgabe | Platz |
|---|---|---|---|---|
| **Meta-Coordinator** | Doppelwinkel nach oben | Pink | hält die Projekte einer Familie zusammen und weist deren Coordinators an | Familie |
| **Coordinator** | Raute | Violett | führt ein Projekt und vergibt Aufträge | Projekt |
| **Worker** | Quadrat | Blau | setzt einen Auftrag um | Projekt |
| **Reviewer** | Dreieck nach unten | Orange | prüft das Ergebnis, auf Wunsch nach einem Prüfprofil | Projekt oder Familie |
| **Tester** | Dreieck nach rechts | Türkis | prüft, ob es läuft | Projekt oder Familie |

Eine Sitzung **ohne Rolle** trägt kein Zeichen. Sie kann trotzdem zu einem Projekt gehören.

```mermaid
%%{init: {"flowchart": {"subGraphTitleMargin": {"top": 4, "bottom": 22}}}}%%
flowchart TD
    Sie(["Sie"])
    subgraph F["Familie Messnetz"]
        MC["Meta-Coordinator"]
        subgraph P1["Projekt Wetterstation"]
            C1["Coordinator"]
            W1["Worker"]
            R1["Reviewer"]
            T1["Tester"]
        end
        subgraph P2["Projekt Kiosk"]
            C2["Coordinator"]
            W2["Worker"]
        end
    end
    Sie --> MC
    MC --> C1
    MC --> C2
    C1 --> W1
    C1 --- R1
    C1 --- T1
    C2 --> W2
```

Ein Pfeil heißt „weist an“. Reviewer und Tester gehören zum Projekt, der Coordinator steuert sie aber nicht: Sie
sollen unabhängig urteilen.

So sieht das in der Seitenleiste aus: oben eine Sitzung ohne Projekt, darunter die Familie „Messnetz“ mit drei
Projekten. In jedem Projekt steht der Coordinator zuerst, die übrigen sind eingerückt.

<img src="../images/roles/sidebar-roles-de.png" width="1120" alt="Seitenleiste mit der Familie Messnetz, drei Projekten und Sitzungen in allen fünf Rollen">

Ein Klick auf den Kopf eines Projekts oder einer Familie klappt ihn ein und wieder aus. Die Zahl rechts im Kopf
nennt die Sitzungen darunter.

## 3 Ein Projekt entsteht

### Der Hinweis „Projekt erkannt“

Arbeitet eine Sitzung in einem Git-Verzeichnis, schlägt QTmux ein Projekt vor. Der Hinweis steht oben in der
Seitenleiste:

<img src="../images/roles/project-hint-de.png" width="331" alt="Hinweis „Projekt erkannt: Wetterstation“ über der Liste der Sitzungen">

1. Klicken Sie auf **„Ansehen …“**.
2. Prüfen Sie Name, Kürzel, Verzeichnisse und Sitzungen. Was nicht dazugehört, haken Sie ab.
3. Klicken Sie auf **„Projekt anlegen“**.

<img src="../images/roles/project-create-de.png" width="468" alt="Dialog „Projekt anlegen“ mit Name, Kürzel, Verzeichnis und vier angekreuzten Sitzungen">

Die Sitzungen stehen danach unter dem Kopf des Projekts. Eine Rolle haben sie noch nicht; die vergeben Sie im
nächsten Abschnitt.

Hat QTmux mehrere Projekte erkannt, nennt der Dialog die Zahl, etwa „Vorschlag 1 von 2 · noch 2 offen“, und Sie
blättern mit „‹“ und „›“.

### „Später“ und „Nicht mehr vorschlagen“

- **„Später“** räumt den Hinweis bis zum nächsten Start von QTmux weg. Der Vorschlag selbst bleibt: Sie finden ihn
  jederzeit unter **Ansicht › „Projekt anlegen …“** und in der Befehlspalette (⌘K / Strg+K).
- **„Nicht mehr vorschlagen“** gilt dauerhaft. In demselben Dialog holen Sie den Vorschlag mit „Wieder vorschlagen“
  zurück.
- Den Hinweis ganz abschalten können Sie unter **Einstellungen › „Rollensatz“** bei „Projekte erkennen“.

### Wenn kein Hinweis erscheint

QTmux sieht nach, wenn es startet und wenn eine Sitzung dazukommt. Ein `cd` in einer laufenden Shell löst keinen
Hinweis aus. Öffnen Sie dann **Ansicht › „Projekt anlegen …“**; ein Verzeichnis, das nicht vorgeschlagen wird, geben
Sie dort über „Anderes Verzeichnis …“ an. Ihr Heimatverzeichnis und die Wurzel des Dateisystems werden kein Projekt.

### Gruppen und Projekte mit gleichem Namen

Gruppen gibt es unabhängig von Projekten. Tragen beide denselben Namen, steht am Kopf der Gruppe das Wort „Gruppe“ und
am Kopf des Projekts sein Kürzel im Kästchen.

Heißt ein Vorschlag wie ein vorhandenes Projekt, bietet der Dialog das Häkchen „Zum vorhandenen Projekt … hinzufügen,
statt ein neues anzulegen“. Passt nur der Name, ist es nicht gesetzt: Entscheiden Sie, ob wirklich dasselbe Projekt
gemeint ist.

### Eine Sitzung nachträglich zuordnen

- Ziehen Sie die Kachel der Sitzung auf den Kopf des Projekts. Der Dialog „Rolle und Zugehörigkeit“ öffnet sich, das
  Projekt ist schon gewählt.
- Oder öffnen Sie den Dialog per Rechtsklick auf die Kachel und wählen das Projekt unter „Gehört zu“. Mit „Kein
  Projekt“ nehmen Sie eine Sitzung wieder heraus.

## 4 Rollen vergeben

Klicken Sie mit der rechten Maustaste auf die Kachel einer Sitzung und wählen Sie **„Rolle und Zugehörigkeit …“**.

<img src="../images/roles/tile-menu-de.png" width="560" alt="Kontextmenü einer Kachel mit dem Eintrag „Rolle und Zugehörigkeit …“">

Im Dialog wählen Sie erst den Platz, dann die Rolle, und klicken auf **„Übernehmen“**.

<img src="../images/roles/role-dialog-de.png" width="468" alt="Dialog „Rolle und Zugehörigkeit“: Projekt Wetterstation, Rolle Coordinator">

- Der Kasten „Was ein … darf“ beschreibt die gewählte Rolle, bevor Sie zusagen.
- Was an diesem Platz nicht geht, ist grau, und der Grund steht daneben.
- Gibt es noch kein Projekt, legen Sie es aus diesem Dialog an und kommen danach zurück.

In der Übersicht (⌘⇧H / Strg+Umschalt+H) geht es auch mit der Maus: Ziehen Sie ein Zeichen aus der Zeile „Rolle
zuweisen“ auf die Karte einer Sitzung. Bevor Sie loslassen, steht am Zeiger, was geschieht oder warum es nicht geht.
Nach dem Loslassen öffnet sich der Dialog, und erst „Übernehmen“ ändert etwas.

### Was wohin gehört

- **Coordinator und Worker** gehören an ein Projekt.
- **Der Meta-Coordinator** gehört an eine Familie, denn er führt mehrere Projekte zugleich. Ohne Familie ist die Rolle
  deshalb gesperrt. [Abschnitt 7](#7-familien-mehrere-projekte-zusammen) zeigt, wie Sie eine anlegen.
- **Reviewer und Tester** passen an beides. An einer Familie prüfen sie für alle Projekte darin.
- Ein Projekt hat höchstens einen Coordinator, eine Familie höchstens einen Meta-Coordinator.

### Ein Prüfprofil für den Reviewer

Ein Prüfprofil ist ein Name, etwa „Sicherheit“. Es gehört zum Projekt und verbindet einen Reviewer mit den Reviews, die
ihn verlangen. Der Agent erfährt nur diesen Namen, über seinen Rollenbrief; worauf er dabei achten soll, sagen Sie ihm
selbst. Fehlt das Profil noch, führt der Dialog hin:

<img src="../images/roles/review-profile-de.png" width="468" alt="Rollen-Dialog mit gewählter Rolle Reviewer und dem Knopf „Projekteinstellungen …“ neben dem Prüfprofil">

1. Wählen Sie „Reviewer“ und klicken Sie auf **„Projekteinstellungen …“**.
2. Klicken Sie dort auf **„Prüfprofil hinzufügen“**, tragen Sie den Namen ein und klicken Sie auf **„Speichern“**.
3. Sie sind zurück im Rollen-Dialog. Wählen Sie das Profil und klicken Sie auf **„Übernehmen“**.

## 5 Ein Rollensatz startet alles auf einmal

Ein Rollensatz legt für ein Verzeichnis das Projekt an und startet je Rolle eine Sitzung mit ihrem Agenten. In der
Vorlage stehen Coordinator, Reviewer und Tester, jeweils mit Claude Code und einem Modell. Worker sind nicht dabei:
Die legt der Coordinator an, wenn er sie braucht.

1. Wählen Sie **Agent › „Rollensatz anlegen …“**. Derselbe Eintrag steht im Kontextmenü einer Kachel und eines
   Projektkopfs.
2. Prüfen Sie Verzeichnis, Name und die Liste der Sitzungen.
3. Klicken Sie auf **„Rollensatz anlegen“**.

<img src="../images/roles/role-set-de.png" width="468" alt="Dialog „Rollensatz anlegen“ mit Verzeichnis, neuem Projekt Kiosk und drei Sitzungen">

Danach stehen die Sitzungen unter ihrem Projekt, jede mit ihrer Rolle:

<img src="../images/roles/role-set-done-de.png" width="1120" alt="Hauptfenster nach dem Anlegen: Projekt Kiosk mit Coordinator, Reviewer und Tester">

- **Gibt es das Projekt schon,** ergänzt der Rollensatz nur die fehlenden Rollen. Der Dialog nennt, was er überspringt.
- **Geht etwas schief,** nimmt QTmux alles zurück, was dieser Rollensatz schon angelegt hat, und nennt den Grund. Ein halber
  Rollensatz bleibt nicht unbemerkt stehen: Ließ sich etwas nicht zurücknehmen, steht es in der Meldung.
- **Die Namen:** Sobald QTmux den Agenten erkennt, heißt die Sitzung nach ihm. Drei Sitzungen mit demselben Agenten
  tragen dann denselben Namen, im Bild „Claude Code“. Unterscheiden können Sie sie am Rollenzeichen und an der Nummer,
  oder Sie geben ihren Fenstern über „Umbenennen …“ eigene Namen. Die gelten in der Seitenleiste; Übersicht und
  Rollen-Dialog zeigen weiter den Titel der Sitzung.

Die Vorlage ändern Sie unter **Einstellungen › „Rollensatz“**: Rolle, Agent, Modell und weitere Optionen je Zeile. Das
gilt für den nächsten Rollensatz; laufende Sitzungen bleiben, wie sie sind.

<img src="../images/roles/role-set-template-de.png" width="822" alt="Einstellungsseite „Rollensatz“ mit den Zeilen Coordinator, Reviewer, Tester und Meta-Coordinator">

## 6 Was ein Agent über seine Rolle erfährt

Ein Agent soll seine Rolle nicht erraten. QTmux gibt ihm einen **Rollenbrief**: seine Rolle, das Projekt und die
Familie, seine Pflicht, sein Prüfprofil, an wen er meldet und wer noch beteiligt ist.

Der Brief kommt auf bis zu drei Wegen:

1. **Beim Verbinden** mit dem MCP-Server von QTmux.
2. **Beim Beginn eines Gesprächs,** wenn der mitgelieferte Hook eingerichtet ist.
3. **Als Nachricht,** wenn Sie später etwas ändern, das den Agenten betrifft. QTmux fasst mehrere Änderungen zusammen
   und tippt nie etwas in die Eingabezeile.

Voraussetzung ist, dass der Agent mit QTmux verbunden ist. Für die Nachricht braucht er außerdem einen Eingang. Wie Sie
beides einrichten, steht in der [MCP-Dokumentation](../../MCP.md).

**Unter Windows** entfällt der zweite Weg: Der Hook ist ein Shell-Skript, und eine Fassung für Windows gibt es noch nicht.
Den Brief beim Verbinden schickt QTmux auch dort, sofern es den Agenten seiner Sitzung zuordnen kann; wie zuverlässig das
unter Windows gelingt, ist nicht gemessen. Eine spätere Nachricht erreicht ihn dort unter derselben Bedingung und nur, wenn
er mit dem Werkzeug `await_message` einen Posteingang offen hält. Der direkte Weg in eine laufende
Claude-Code-Sitzung geht nur unter macOS und Linux.

Ein Agent kann jederzeit selbst nachsehen: Das Werkzeug `whoami` nennt ihm seine Rolle samt Brief, `list_team` die
Beteiligten.

## 7 Familien: mehrere Projekte zusammen

Eine Familie lohnt sich, wenn Projekte voneinander abhängen und jemand den Überblick über alle halten soll.

### Anlegen

- Rechtsklick auf den Kopf eines Projekts › **„Zu neuer Familie hinzufügen …“**. Der Eintrag erscheint, solange es noch
  keine Familie gibt.
- Oder **Ansicht › „Familie anlegen …“**, auch in der Befehlspalette und in der Übersicht.

<img src="../images/roles/project-menu-de.png" width="560" alt="Kontextmenü eines Projekts mit „Zu neuer Familie hinzufügen …“">

Geben Sie einen Namen ein, haken Sie die Projekte an und klicken Sie auf **„Anlegen“**.

<img src="../images/roles/family-create-de.png" width="468" alt="Dialog „Familie anlegen“ mit dem Namen Messnetz und zwei angekreuzten Projekten">

### Projekte aufnehmen, umhängen, herausnehmen

**Mit der Maus:** Ziehen Sie in der Übersicht die Karte des Projekts an ihrem oberen Rand in den Rahmen der Familie. Am
Zeiger steht, was das Loslassen bewirkt.

<img src="../images/roles/overview-drag-de.png" width="1360" alt="Übersicht: Das Projekt Handbuch wird in den Rahmen der Familie Messnetz gezogen">

**Im Menü des Projekts:** „Zu Familie hinzufügen“ oder „In andere Familie verschieben“ und „Aus der Familie nehmen“.
**Im Menü der Familie:** „Projekte zuordnen …“ zeigt alle Projekte zum Ankreuzen.

Sind offene Aufträge betroffen, fragt QTmux vorher nach.

### Den Meta-Coordinator einsetzen

Öffnen Sie „Rolle und Zugehörigkeit …“ für die Sitzung, wählen Sie unter „Gehört zu“ die **Familie** und dann
„Meta-Coordinator“.

<img src="../images/roles/meta-coordinator-de.png" width="468" alt="Rollen-Dialog: Familie Messnetz, Rolle Meta-Coordinator">

Wollen Sie dafür eine neue Sitzung, wählen Sie im Menü der Familie „Rollensatz anlegen …“. Er startet nur den
Meta-Coordinator.

### Auflösen

Rechtsklick auf den Kopf der Familie › **„Familie auflösen …“**.

<img src="../images/roles/family-menu-de.png" width="560" alt="Kontextmenü einer Familie mit „Projekte zuordnen …“, „Umbenennen …“ und „Familie auflösen …“">

QTmux zeigt vorher, was geschieht:

<img src="../images/roles/family-dissolve-de.png" width="488" alt="Rückfrage „Familie auflösen“ mit den betroffenen Projekten und Sitzungen">

- Die Projekte bleiben, mit ihren Sitzungen und Rollen.
- Keine Sitzung endet. Wer direkt an der Familie saß, etwa der Meta-Coordinator, verliert Platz und Rolle.
- Offene Aufträge der Familie werden zurückgezogen. Gibt es welche, stehen sie in der Rückfrage.

## 8 Wer darf was?

Die Rechte gelten dafür, was ein **Agent über den MCP-Server von QTmux** mit anderen Sitzungen tun darf. Für Sie an der
Oberfläche ändert sich nichts.

| Rolle | sieht und liest | steuert | legt Sitzungen an |
|---|---|---|---|
| **Meta-Coordinator** | alles in der Familie | die Coordinators der Projekte darin | nein |
| **Coordinator** | sein Projekt | Worker und Sitzungen ohne Rolle in seinem Projekt | ja, in seinem Projekt |
| **Worker** | sich selbst | sich selbst | nein |
| **Reviewer, Tester** am Projekt | das Projekt | sich selbst | nein |
| **Reviewer, Tester** an der Familie | alles in der Familie | sich selbst | nein |
| **ohne Rolle** | wie bisher | wie bisher | wie bisher |

„Steuern“ heißt etwa: Text eingeben, Tasten senden, schließen. Sich selbst steuert jede Rolle. Projekte, Familien und
Rollen ändern nur Sie; ein MCP-Werkzeug dafür gibt es nicht. Eine Rolle vergibt QTmux von selbst: Setzen Sie Rechte
durch, wird eine Sitzung, die ein Coordinator anlegt, Worker in seinem Projekt.

### Die Befehlskette

Nachrichten gehen eine Stufe nach oben oder nach unten, nicht quer zwischen Gleichgestellten.

```mermaid
flowchart TD
    Sie(["Sie"])
    MC["Meta-Coordinator"]
    C["Coordinator"]
    W["Worker"]
    RT["Reviewer und Tester"]
    Sie <-->|"Entscheidungen, Rückfragen"| MC
    MC <-->|"Aufträge der Familie, Meldungen"| C
    C <-->|"Aufträge, Meldungen"| W
    C <-.->|"nur Nachrichten"| RT
```

Fehlt eine Stufe, rückt die nächste nach: Ein Coordinator ohne Familie meldet direkt an Sie. Hat ein
Projekt Sitzungen mit Rollen, aber keinen Coordinator, zeigt die Übersicht das unter „Wartet auf Sie“; ebenso bei einer
Familie ohne Meta-Coordinator.

### Mitschreiben oder durchsetzen

**In der Vorgabe hält QTmux niemanden auf.** Es schreibt nur mit, welche Aufrufe abgelehnt worden wären. So
können Sie prüfen, ob Ihr Aufbau zur Arbeitsweise Ihrer Agenten passt, bevor er Folgen hat.

<img src="../images/roles/rights-de.png" width="822" alt="Einstellungsseite „Rechte der Rollen“ mit dem ausgeschalteten Schalter „Rechte durchsetzen“">

Unter **Einstellungen › „Rechte der Rollen“** stellen Sie ein:

- **„Rechte durchsetzen“:** Aus heißt mitschreiben. Ein heißt, ein unerlaubter Aufruf wird abgelehnt, und der Agent
  erfährt den Grund. Unter Windows lässt sich der Schalter noch nicht einschalten.
- **„Nicht erkannte Programme“:** Das sind Aufrufer, die QTmux keiner Sitzung zuordnen kann, etwa aus dem Netz. „Wie
  heute“ (Vorgabe) lässt sie alles tun, „Nur lesen“ erlaubt nur Lesendes, „Ablehnen“ nichts. Die Wahl gilt nur, solange
  Rechte durchgesetzt werden.
- **„Abgelehnte Aufrufe“:** die Liste dazu. Sie enthält nie Texte oder Bildschirminhalte.

Setzen Sie Rechte durch, wird eine Sitzung, die ein Coordinator anlegt, von selbst Worker in seinem Projekt. Beim
bloßen Mitschreiben bekommt sie keine Rolle.

**Was die Rechte nicht leisten.** Sie wirken allein an der MCP-Schnittstelle von QTmux. Was ein Agent in seinem eigenen
Terminal tut, prüfen sie nicht: QTmux verhindert zum Beispiel kein `git push`. Auch die Dateien, in denen QTmux
Aufbau und Aufträge ablegt, schützt es nicht vor anderen Programmen Ihres Benutzerkontos. Und solange „Nicht erkannte
Programme“ auf „Wie heute“ steht, gelten für solche Aufrufer keine Grenzen. Rollen ordnen die Zusammenarbeit, sie sind
kein Schutz vor einem böswilligen Programm.

## 9 Der Weg eines Auftrags

Das Auftragsbuch hält fest, wer was tun soll, welcher Stand geprüft wurde und wer die Auslieferung freigegeben hat. Die
Agenten führen es mit Werkzeugen des MCP-Servers; Sie sehen es in der Seitenleiste und in der Übersicht. Die Regeln
dieses Abschnitts gelten immer, auch wenn die Rechte nur mitgeschrieben werden.

**Den Anfang machen Sie im Gespräch.** Sagen Sie dem Coordinator in seinem Terminal, was Sie wollen; er vergibt den
Auftrag. Einen Knopf dafür hat die Oberfläche nicht.

```mermaid
flowchart TD
    A["beauftragt"] --> B["in Arbeit"]
    B -->|"Meldung mit Commit"| C["zur Prüfung"]
    C -->|"ein Tor beanstandet"| D["Nachbesserung"]
    D -->|"neue Meldung"| C
    C -->|"alle Tore erledigt"| E["freigegeben"]
    E -->|"Auslieferung freigegeben"| F["darf ausliefern"]
    E -->|"zurückgewiesen"| D
    F -->|"zurückgewiesen"| D
    F -->|"als ausgeliefert gemeldet"| G(["ausgeliefert"])
```

Das Bild zeigt den üblichen Weg. Dazu kommt:

- **Neuer Commit:** Meldet ihn der Worker, während der Auftrag zur Prüfung steht, freigegeben ist oder ausliefern darf,
  steht der Auftrag wieder „zur Prüfung“.
- **Keine Prüfkette:** Die Fertigmeldung führt sofort zu „freigegeben“.
- **Andere Angabe, was ausgeliefert wird:** Ein Auftrag, der ausliefern darf, geht zurück auf „freigegeben“.
- **Ausnahme:** Nehmen Sie das beanstandete Tor aus und sind alle übrigen erledigt, wird aus „Nachbesserung“
  „freigegeben“. Wurde der Auftrag zurückgewiesen, braucht es zuerst eine neue Meldung.
- **Geänderte Prüfkette:** Kommt ein Tor dazu, das für diesen Commit nicht erledigt ist, steht ein Auftrag, der freigegeben
  ist oder ausliefern darf, wieder „zur Prüfung“. Hat das Tor den Commit früher schon beanstandet, geht er in die
  „Nachbesserung“. Entfällt das beanstandete Tor, gilt dasselbe wie bei einer Ausnahme.
- **Beginn der Nachbesserung:** Meldet der Worker ihn, steht der Auftrag wieder „in Arbeit“.
- **Zurückziehen** lässt sich ein Auftrag aus jedem offenen Zustand.

**Wann die Freigabe der Auslieferung verfällt:** wenn ein neuer Commit gemeldet wird, wenn sich ändert, was ausgeliefert
wird, wenn nach einer geänderten Prüfkette ein Tor nicht erledigt ist und wenn der Auftrag zurückgewiesen wird.
Auch beim Start von QTmux verfällt sie, falls sie nicht zum gespeicherten Commit passt. Danach muss die Auslieferung neu freigegeben werden.

### Wer meldet was?

| Schritt | wer |
|---|---|
| Auftrag vergeben | Coordinator im Projekt, Meta-Coordinator an die Coordinators seiner Familie |
| Beginn und Fertigmeldung | nur der Empfänger. Die Fertigmeldung nennt den Commit. |
| Urteil | ein Reviewer oder Tester, dessen Rolle und Prüfprofil zum Tor passen, und nie jemand, der an dem Auftrag beteiligt war |
| Ausnahme erbitten | Empfänger oder Auftraggeber |
| Ausnahme erteilen | nur Sie |
| Auslieferung freigeben | Sie, oder die nächsthöhere Stelle, wenn das Projekt so eingestellt ist |
| als ausgeliefert melden, zurückziehen | der Auftraggeber oder Sie |

### Die Prüfkette

Ein **Tor** ist eine Prüfung, die ein Auftrag bestehen muss, etwa „Test“ oder „Review“. Alle Tore zusammen sind die
**Prüfkette** des Projekts. Sie legen sie in den [Projekteinstellungen](#10-projekteinstellungen) fest. **In der Vorgabe
ist sie leer:** Dann ist ein Auftrag mit der Fertigmeldung sofort freigegeben.

```mermaid
sequenceDiagram
    participant C as Coordinator
    participant W as Worker
    participant T as Tester
    participant R as Reviewer
    participant S as Sie
    C->>W: Auftrag A-1
    W->>W: arbeitet, erstellt einen Commit
    W->>T: zur Prüfung
    W->>R: zur Prüfung
    T-->>W: beanstandet
    W->>W: bessert nach, neuer Commit
    W->>T: wieder zur Prüfung
    W->>R: wieder zur Prüfung
    T->>C: Test bestanden
    R->>C: Review bestanden
    Note over S: steht unter „Wartet auf Sie“
    S->>C: Auslieferung freigegeben
    C->>C: liefert aus und meldet es
```

Ein Urteil gilt genau für den Commit, der zur Prüfung gemeldet wurde. Kommt ein neuer Commit, verfallen frühere Urteile
und eine schon erteilte Freigabe, und die Prüfung beginnt neu. Eine Ausnahme, die Sie erteilt haben, bleibt: Dieses Tor
entfällt für den ganzen Auftrag, auch nach einem neuen Commit.

Die Reihenfolge der Tore ordnet nur die Anzeige. Alle Prüfer erfahren zugleich, dass etwas zur Prüfung steht, und keiner
muss auf das Urteil eines anderen warten.

### Ein Beispiel

Das Projekt „Wetterstation“ hat eine Prüfkette aus Test und Review.

1. Sie bitten die Sitzung „Leitung“ (Coordinator), den Windmesser anzubinden. Sie vergibt `A-1` an „Sensoren“ (Worker).
2. „Sensoren“ meldet den Beginn und später den fertigen Commit. An der Kachel stehen jetzt Kennung, Stand und je Tor
   ein Kästchen:

   <img src="../images/roles/tile-task-de.png" width="268" alt="Kachel der Sitzung Sensoren: A-1, zur Prüfung, zwei offene Tore">

3. „Messlauf“ (Tester) beanstandet etwas. Der Auftrag geht auf „Nachbesserung“, „Sensoren“ behebt es und meldet einen
   neuen Commit.
4. Beide Prüfer urteilen „bestanden“. Der Auftrag ist freigegeben und wartet auf Sie.
5. In der Übersicht klicken Sie unter „Wartet auf Sie“ auf **„Prüfen …“**. Der Dialog nennt den geprüften Commit, die
   Urteile und was ausgeliefert werden soll:

   <img src="../images/roles/task-release-de.png" width="468" alt="Dialog „Auslieferung freigeben“ mit geprüftem Commit und zwei bestandenen Urteilen">

   Setzen Sie das Häkchen und klicken Sie auf **„Auslieferung freigeben“**. „Zurückweisen …“ schickt den Auftrag in die
   Nachbesserung, „Später“ lässt ihn liegen.
6. „Leitung“ führt den Stand zusammen und meldet `A-1` als ausgeliefert. Damit ist er abgeschlossen.

„Was ausgeliefert wird“ ist die Angabe des Agenten. QTmux prüft nicht, ob er danach genau das tut.

### Eine Ausnahme von der Prüfkette

Geht eine Prüfung gerade nicht, etwa weil ein Gerät fehlt, kann der Agent um eine Ausnahme bitten. Sie entscheiden, für
genau diesen Auftrag; die Prüfkette des Projekts bleibt, wie sie ist.

<img src="../images/roles/task-exception-de.png" width="468" alt="Dialog „Ausnahme von der Prüfkette“ mit Begründung und den Knöpfen Später, Ablehnen und Ausnahme erteilen">

### Einen Auftrag selbst beenden

Neben jedem offenen Auftrag steht in der Übersicht **„Beenden …“**. „Ausgeliefert melden“ schließt ihn als erledigt ab;
das geht, sobald er ausliefern darf. „Zurückziehen“ beendet ihn ohne Ergebnis. Beides lässt sich nicht rückgängig
machen.

<img src="../images/roles/task-close-de.png" width="468" alt="Dialog „Auftrag beenden“ mit „Ausgeliefert melden“, „Abbrechen“ und „Zurückziehen“">

### Aufträge der Familie

Was ein Meta-Coordinator vergibt, gehört der Familie. Der Coordinator teilt es in seinem Projekt in eigene Aufträge auf,
und die laufen durch dessen Prüfkette. Der Familien-Auftrag selbst hat keine Tore. Er lässt sich erst fertig melden, wenn
alle seine Teile ausgeliefert oder zurückgezogen sind.

## 10 Projekteinstellungen

Rechtsklick auf den Kopf des Projekts › **„Projekteinstellungen …“**, oder „Einstellungen …“ an der Karte in der
Übersicht.

<img src="../images/roles/project-settings-de.png" width="508" alt="Dialog „Projekteinstellungen“ mit Prüfkette, Prüfprofilen, Höchstzahl und Auslieferungsregel">

- **Prüfkette:** Tore hinzufügen, entfernen und für die Anzeige ordnen. Ist sie leer, bietet QTmux „Test und Review“ an.
  Ein Review kann ein Prüfprofil verlangen. Jedes Tor gibt es nur einmal: höchstens einen Test, und mehrere Reviews nur
  mit verschiedenen Prüfprofilen. Sonst lässt sich die Änderung nicht speichern.
- **Prüfprofile:** die Namen, die Sie Reviewern und Reviews geben.
- **Höchstzahl der Sitzungen:** begrenzt, wie viele Sitzungen das Projekt haben darf. Leer heißt ohne Grenze.
- **Wer eine Auslieferung freigibt:** nur Sie, oder die nächsthöhere Stelle, also meist der Meta-Coordinator.

Über den Knöpfen steht, was die Änderung für offene Aufträge bedeutet. Bei schweren Folgen verlangt QTmux ein Häkchen.

## 11 Die Übersicht

**Ansicht › „Übersicht“** oder ⌘⇧H / Strg+Umschalt+H zeigt alle Familien, Projekte und Aufträge auf einer Fläche. Zurück
geht es mit „‹ Terminals“, demselben Kürzel oder Esc.

<img src="../images/roles/overview-de.png" width="1360" alt="Übersicht mit der Familie Messnetz, dem Projekt Wetterstation, offenen Aufträgen und dem Feld „Wartet auf Sie“">

**In der Mitte** steht der Aufbau:

- **„Ohne Projekt“:** Sitzungen, die Sie auf eine Projektkarte ziehen können.
- **„Rolle zuweisen“:** Zeichen, die Sie auf die Karte einer Sitzung ziehen.
- **Der Rahmen einer Familie,** oben mit dem Meta-Coordinator, darunter ihre Projekte.
- **Die Karte eines Projekts** mit Prüfkette, Auslieferungsregel, Sitzungen und offenen Aufträgen.

**Rechts** steht, was offen ist:

- **„Wartet auf Sie“:** Freigaben, Ausnahmen, unbesetzte Stellen und Störungen des Auftragsbuchs. Hier ist Ihre
  Entscheidung gefragt.
- **„Wartende Prüfungen“:** Aufträge, bei denen ein Urteil fehlt.
- **„Wartende Freigaben anderer“:** Auslieferungen, die ein Meta-Coordinator freigeben darf.

In einem schmalen Fenster steht dafür oben ein Knopf „Wartet auf Sie“ mit der Anzahl.

**Oben** filtern Sie nach Name, Rolle oder Kennung, ändern die Größe und klappen alles ein. Solange die Übersicht offen
ist, laufen Ihre Terminals weiter, ihre Tastenkürzel sind aber gesperrt.

Die Übersicht nennt den **Titel** einer Sitzung, die Seitenleiste den **Namen des Fensters**. Haben Sie ein Fenster
umbenannt, kann dieselbe Sitzung deshalb an beiden Stellen verschieden heißen. Die Nummer ist überall gleich.

Im dunklen Design:

<img src="../images/roles/overview-dark-de.png" width="1360" alt="Dieselbe Übersicht im dunklen Design">

## 12 Nach einem Neustart

- Familien, Projekte, Rollen und das Auftragsbuch bleiben erhalten, ebenso, welche Köpfe eingeklappt sind.
- Sitzungen, die QTmux wiederherstellt, haben wieder ihren Platz und ihre Rolle. Ihre Nummern können andere sein.
- Meldungen des Auftragsbuchs, die noch niemand abgeholt hat, werden später zugestellt.
- Kommt eine Sitzung nicht zurück, steht sie in der Übersicht mit „läuft nicht“ und behält ihren Platz. Sie zählt weiter
  mit, auch bei der Höchstzahl.
- Schließen Sie eine Sitzung selbst, fällt ihre Zugehörigkeit weg.

## 13 Fragen und Antworten

**Wie lege ich ein Prüfprofil an?**
In den Projekteinstellungen mit „Prüfprofil hinzufügen“. Der Rollen-Dialog führt dorthin, wenn Sie „Reviewer“ gewählt
haben. [Abschnitt 4](#ein-prüfprofil-für-den-reviewer)

**Warum kann ich keinen Meta-Coordinator zuweisen?**
Er gehört an eine Familie. Legen Sie eine an und wählen Sie sie im Rollen-Dialog unter „Gehört zu“.
[Abschnitt 7](#den-meta-coordinator-einsetzen)

**Ich habe „Später“ geklickt. Wie bekomme ich doch ein Projekt?**
Mit Ansicht › „Projekt anlegen …“. Dort steht der Vorschlag weiter.

**Wie kommt ein Projekt in eine Familie?**
Ziehen Sie seine Karte in der Übersicht in den Rahmen der Familie, oder nehmen Sie im Menü des Projekts „Zu Familie
hinzufügen“.

**Warum heißen nach einem Rollensatz alle Sitzungen gleich?**
QTmux benennt eine Sitzung nach dem erkannten Agenten. Mit „Umbenennen …“ geben Sie der Kachel in
der Seitenleiste einen eigenen Namen. Übersicht und Rollen-Dialog zeigen weiter den Titel der Sitzung; dort hilft die
Nummer.

**Warum darf ein Agent trotz seiner Rolle alles?**
In der Vorgabe schreibt QTmux nur mit. Schalten Sie „Rechte durchsetzen“ ein. [Abschnitt 8](#mitschreiben-oder-durchsetzen)

**Mein Auftrag war sofort freigegeben, ohne Prüfung. Warum?**
Die Prüfkette des Projekts ist leer. Legen Sie sie in den Projekteinstellungen fest.

**Warum kann mein Tester nicht urteilen?**
Entweder verlangt das Tor eine andere Rolle oder ein anderes Prüfprofil, oder die Sitzung war selbst an dem Auftrag
beteiligt. Dann braucht es eine andere Sitzung oder eine Ausnahme von Ihnen.

**Geht das mit jedem Agenten?**
Rollen und Projekte können Sie jeder Sitzung geben. Aufträge und Meldungen setzen voraus, dass der Agent mit dem
MCP-Server von QTmux verbunden ist. Wie das geht, steht unter
[Fernsteuerung für Agenten (MCP)](mcp.md#einen-agenten-anschließen).

**Wie werde ich alles wieder los?**
Lösen Sie die Familie auf und löschen Sie die Projekte über das Menü am Projektkopf („Projekt löschen …“). Ihre Sitzungen laufen
weiter, ohne Rolle.

---

[Inhalt](README.md) · zurück: [Aktuell bleiben](updates.md) · weiter: [Wenn etwas nicht geht](troubleshooting.md)
