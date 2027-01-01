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
2. Prüfen Sie Name, Kürzel, Verzeichnisse und Sitzungen. Was nicht dazugehört, haken Sie ab. Beim ersten Projekt steht
   darüber, dass damit [Rechte durchgesetzt werden](#mitschreiben-oder-durchsetzen).
3. Klicken Sie auf **„Projekt anlegen“**.

<img src="../images/roles/project-create-de.png" width="468" alt="Dialog „Projekt anlegen“ mit dem Hinweis „Rechte werden durchgesetzt“, Name, Kürzel, Verzeichnis und vier angekreuzten Sitzungen">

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

Ein Fenster, das zu einem Projekt oder einer Familie gehört, kann nicht zusätzlich in eine Gruppe. Die Einträge im Menü
sind dann gesperrt, der Grund steht dabei. War es vorher schon in einer Gruppe, merkt QTmux sich das: Nehmen Sie es aus
dem Projekt, steht es wieder dort.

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

Ein Prüfprofil ist ein Etikett, etwa „Sicherheit“. Es gehört zum Projekt und sagt, was ein Reviewer kann oder darf. Ein
Review kann es verlangen; dann urteilt nur, wer es trägt. Der Reviewer erfährt Namen und Beschreibung über seinen
Rollenbrief. Was er bei einem Review zu tun hat, steht dagegen in der [Prüfanweisung](#die-prüfanweisung) des
Prüfschritts. Fehlt das Profil noch, führt der Dialog hin:

<img src="../images/roles/review-profile-de.png" width="468" alt="Rollen-Dialog mit gewählter Rolle Reviewer und dem Knopf „Projekteinstellungen …“ neben dem Prüfprofil">

1. Wählen Sie „Reviewer“ und klicken Sie auf **„Projekteinstellungen …“**.
2. Klicken Sie dort auf **„Prüfprofil hinzufügen“**, tragen Sie Namen und Beschreibung ein und klicken Sie auf
   **„Speichern“**.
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
- **Die Sitzung, aus der heraus Sie den Rollensatz anlegen,** kommt mit in das Projekt, ohne Rolle und sonst unverändert. Das
  gilt, wenn sie in einem Verzeichnis des Projekts arbeitet und noch zu keinem Projekt und keiner Familie gehört. Der Dialog
  sagt vorher, ob sie mitkommt, und wenn nicht, warum. Der Coordinator des Projekts darf sie danach lesen, bedienen und
  schließen, wie jede Sitzung ohne Rolle in seinem Projekt. Möchten Sie das nicht, nehmen Sie sie im Rollen-Dialog wieder heraus.
- **„QTmux findet „claude“ nicht selbst“** ist nur ein Hinweis. Er kommt unter macOS oft, wenn QTmux aus dem Dock
  gestartet ist: QTmux kennt dann nicht alle Verzeichnisse, die Ihre Shell kennt. Die Sitzung startet trotzdem. Findet auch
  die Shell den Agenten nicht, steht das im Terminal; Sitzung und Rolle bleiben.
- **Geht etwas schief,** nimmt QTmux alles zurück, was dieser Rollensatz schon angelegt hat, und nennt den Grund. Ein halber
  Rollensatz bleibt nicht unbemerkt stehen: Ließ sich etwas nicht zurücknehmen, steht es in der Meldung.
- **Die Namen:** Jedes Fenster heißt nach Projektkürzel und Rolle, im Bild „KI Coordinator“. Ohne Kürzel steht dort nur
  die Rolle, beim Meta-Coordinator der Name der Familie davor. Gibt es den Namen schon, zählt QTmux weiter: „KI Reviewer 2“.
  Der Name bleibt, bis Sie ihn über „Umbenennen …“ ändern, auch wenn die Sitzung das Projekt verlässt. Seitenleiste,
  Übersicht und die Dialoge zu Rollen, Projekten und Aufträgen zeigen denselben.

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
Rollen ändern nur Sie; ein MCP-Werkzeug dafür gibt es nicht. Eine Rolle vergibt QTmux von selbst: Eine Sitzung, die
der Coordinator eines Projekts anlegt, wird sofort Worker in seinem Projekt.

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

**Durchsetzen** heißt: QTmux lehnt ab, was die Rolle einer Sitzung nicht erlaubt. **Mitschreiben** heißt: Es hält
niemanden auf und vermerkt nur, was abgelehnt worden wäre. So können Sie prüfen, ob Ihr Aufbau zur Arbeitsweise Ihrer
Agenten passt, bevor er Folgen hat.

**Mit Ihrem ersten Aufbau schaltet QTmux das Durchsetzen ein.** Der Dialog, in dem Sie das erste Projekt, die erste
Familie oder den ersten Rollensatz anlegen, sagt es Ihnen vorher. Das gilt nicht, wenn Sie den Schalter schon einmal selbst
umgelegt haben, und nicht unter Windows. Einen Aufbau, den es schon gab, stellt QTmux nie um; dort bleibt es beim Mitschreiben,
bis Sie den Schalter umlegen.

<img src="../images/roles/rights-de.png" width="822" alt="Einstellungsseite „Rechte der Rollen“ mit dem eingeschalteten Schalter „Rechte durchsetzen“">

Unter **Einstellungen › „Rechte der Rollen“** stellen Sie ein:

- **„Rechte durchsetzen“:** Aus heißt mitschreiben. Ein heißt, ein unerlaubter Aufruf wird abgelehnt, und der Agent
  erfährt den Grund. Unter Windows lässt sich der Schalter noch nicht einschalten.
- **„Nicht erkannte Programme“:** Das sind Aufrufer, die QTmux keiner Sitzung zuordnen kann, etwa aus dem Netz. „Wie
  heute“ (Vorgabe) lässt sie alles tun, „Nur lesen“ erlaubt nur Lesendes, „Ablehnen“ nichts. Die Wahl gilt nur, solange
  Rechte durchgesetzt werden. Kann QTmux das Programm selbst nicht feststellen, etwa weil es unter einem anderen Benutzer
  läuft, lehnt es den Aufruf dann in jeder Stufe ab.
- **„Abgelehnte Aufrufe“:** die Liste dazu. Sie enthält nie Texte oder Bildschirminhalte.

Eine Sitzung, die der Coordinator eines Projekts anlegt, wird in beiden Fällen von selbst Worker in seinem Projekt. Beim
Mitschreiben kann er darauf verzichten, etwa für eine reine Shell, in der etwas gebaut wird; werden Rechte durchgesetzt,
nicht.

Welche Stufe gilt, steht auch im Rollenbrief jeder Sitzung. Ändern Sie sie, nennt die nächste Auskunft den neuen Stand.

**Wenn QTmux Ihren Aufbau nicht laden kann.** Ist die Datei mit Familien, Projekten und Rollen beim Start gesperrt,
beschädigt oder aus einer neueren Fassung, steht über dem Terminal ein roter Hinweis mit dem Grund und dem, was Sie tun
können. Werden Rechte durchgesetzt, dürfen Agenten so lange über MCP nur lesen, denn QTmux weiß nicht, wer was darf. Sie
können einander dann auch keine Nachrichten schicken und keine Aufträge melden. Beim Lesen gelten so lange keine
Sichtgrenzen: Ein Agent kann auch Bildschirme lesen, die ihm seine Rolle sonst verbirgt. Sie selbst bedienen alles wie gewohnt. Fehlt die Datei ganz, beginnt QTmux ohne Aufbau, und
nichts wird wegen einer Rolle abgelehnt.

**Was die Rechte nicht leisten.** Sie wirken allein an der MCP-Schnittstelle von QTmux. Was ein Agent in seinem eigenen
Terminal tut, prüfen sie nicht: QTmux verhindert zum Beispiel kein `git push`. Auch die Dateien, in denen QTmux
Aufbau und Aufträge ablegt, schützt es nicht vor anderen Programmen Ihres Benutzerkontos. Und solange „Nicht erkannte
Programme“ auf „Wie heute“ steht, gelten für solche Aufrufer keine Grenzen, sofern QTmux das Programm feststellen kann. Rollen ordnen die Zusammenarbeit, sie sind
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
    C -->|"ein Prüfschritt beanstandet"| D["Nachbesserung"]
    D -->|"neue Meldung"| C
    C -->|"alle Prüfschritte erledigt"| E["freigegeben"]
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
- **Ausnahme:** Nehmen Sie den beanstandeten Prüfschritt aus, wird aus „Nachbesserung“ „freigegeben“, wenn alle übrigen
  erledigt sind, sonst wieder „zur Prüfung“. Wurde der Auftrag zurückgewiesen, braucht es zuerst eine neue Meldung.
- **Geänderte Prüfkette:** Kommt ein Prüfschritt dazu, steht ein Auftrag, der freigegeben ist oder ausliefern darf, wieder
  „zur Prüfung“. Entfällt der beanstandete Prüfschritt, gilt dasselbe wie bei einer Ausnahme.
- **Beginn der Nachbesserung:** Meldet der Worker ihn, steht der Auftrag wieder „in Arbeit“.
- **Zurückziehen** lässt sich ein Auftrag aus jedem offenen Zustand.

**Wann die Freigabe der Auslieferung verfällt:** wenn ein neuer Commit gemeldet wird, wenn sich ändert, was ausgeliefert
wird, wenn nach einer geänderten Prüfkette ein Prüfschritt nicht erledigt ist und wenn der Auftrag zurückgewiesen wird.
Auch beim Start von QTmux verfällt sie, falls sie nicht zum gespeicherten Commit passt. Danach muss die Auslieferung neu freigegeben werden.

### Wer meldet was?

| Schritt | wer |
|---|---|
| Auftrag vergeben | Coordinator im Projekt, Meta-Coordinator an die Coordinators seiner Familie |
| Beginn und Fertigmeldung | nur der Empfänger. Die Fertigmeldung nennt den Commit. |
| Urteil | ein Tester oder Reviewer, dessen Rolle und Prüfprofil zum Prüfschritt passen, sobald der Schritt an der Reihe ist, und nie jemand, der an dem Auftrag beteiligt war |
| Ausnahme erbitten | Empfänger oder Auftraggeber |
| Ausnahme erteilen | nur Sie |
| Auslieferung freigeben | Sie, oder die nächsthöhere Stelle, wenn das Projekt so eingestellt ist |
| als ausgeliefert melden, zurückziehen | der Auftraggeber oder Sie |

### Die Prüfkette

Ein **Prüfschritt** ist eine Prüfung, die ein Auftrag bestehen muss. Es gibt zwei Arten:

- **Test:** prüft, ob es läuft. Das Urteil fällt ein Tester.
- **Review:** liest die Änderung und beanstandet. Das Urteil fällt ein Reviewer, auf Wunsch nur einer mit einem bestimmten
  Prüfprofil.

Alle Prüfschritte zusammen sind die **Prüfkette** des Projekts. Sie legen sie in den
[Projekteinstellungen](#10-projekteinstellungen) fest. **In der Vorgabe ist sie leer:** Dann ist ein Auftrag mit der
Fertigmeldung sofort freigegeben.

**Die Reihenfolge gilt.** Der zweite Schritt beginnt erst, wenn der erste bestanden oder ausgenommen ist. Vorher nimmt QTmux
kein Urteil dazu an, und seine Prüfer hören noch nichts von dem Auftrag.

```mermaid
sequenceDiagram
    participant C as Coordinator
    participant W as Worker
    participant T as Tester
    participant R as Reviewer
    participant S as Sie
    C->>W: Auftrag A-1
    W->>W: arbeitet, erstellt einen Commit
    W->>T: zur Prüfung, Schritt 1 „Test“
    T-->>W: beanstandet
    W->>W: bessert nach, neuer Commit
    W->>T: wieder zur Prüfung
    T->>R: Test bestanden, Schritt 2 „Review“ ist dran
    R->>C: Review bestanden
    Note over S: steht unter „Wartet auf Sie“
    S->>C: Auslieferung freigegeben
    C->>C: liefert aus und meldet es
```

**Was der Prüfer bekommt.** Ist ein Schritt an der Reihe, bittet QTmux jeden, der darüber urteilen darf, um sein Urteil. Die
Nachricht nennt den Auftrag, den Prüfschritt und den Commit, und darunter steht Ihre
[Prüfanweisung](#die-prüfanweisung) im Wortlaut. Haben Sie keine geschrieben, prüft der Agent nach eigenem Ermessen, und
auch das sagt ihm die Nachricht. Ein Urteil genügt; urteilen mehrere, zählt das jüngste.

Ein Urteil gilt genau für den Commit, der zur Prüfung gemeldet wurde. Kommt ein neuer Commit, verfallen frühere Urteile
und eine schon erteilte Freigabe, und die Prüfung beginnt wieder beim ersten Schritt. Eine Ausnahme, die Sie erteilt haben,
bleibt: Dieser Prüfschritt entfällt für den ganzen Auftrag, auch nach einem neuen Commit.

### Die Prüfschritte am Auftrag

Wie weit ein Auftrag ist, sehen Sie in der [Übersicht](#11-die-übersicht) unter **„Wartende Prüfungen“**. Der Pfeil vor dem
Auftrag klappt seine Prüfschritte auf:

<img src="../images/roles/task-checks-de.png" width="291" alt="Auftrag A-1 mit aufgeklappten Prüfschritten: Test bestanden mit Prüfer, Uhrzeit und Prüfanweisung, Review offen">

- **Der Stand:** „offen“, „bestanden“, „beanstandet“, „ausgenommen“ oder „wartet auf Schritt …“.
- **Darunter** steht bei einem Urteil, wer es wann gefällt hat und was er dazu schrieb. Bei einem offenen Schritt steht, wer
  urteilen darf.
- **„Prüfanweisung“** klappt den Text auf, nach dem geprüft wird. Haben Sie ihn nach dem Urteil geändert, heißt die Zeile
  **„Prüfanweisung, nach der geurteilt wurde“** und zeigt den Text von damals. So sehen Sie immer, wogegen geprüft wurde.

Dieselbe Liste steht in den Dialogen, in denen Sie eine Auslieferung freigeben oder über eine Ausnahme entscheiden, und bei
eingeklappter Seitenleiste neben der Kachel, solange die Maus darauf steht.

### Ein Beispiel

Das Projekt „Wetterstation“ hat zwei Prüfschritte: einen Test und danach ein Review.

1. Sie bitten die Sitzung „Leitung“ (Coordinator), den Windmesser anzubinden. Sie vergibt `A-1` an „Sensoren“ (Worker).
2. „Sensoren“ meldet den Beginn und später den fertigen Commit. An der Kachel stehen jetzt Kennung, Stand und je
   Prüfschritt ein Kästchen:

   <img src="../images/roles/tile-task-de.png" width="268" alt="Kachel der Sitzung Sensoren: A-1, zur Prüfung, zwei offene Prüfschritte">

3. „Messlauf“ (Tester) beanstandet etwas. Der Auftrag geht auf „Nachbesserung“, „Sensoren“ behebt es und meldet einen
   neuen Commit.
4. „Messlauf“ urteilt „bestanden“, danach „Durchsicht“ (Reviewer) ebenso. Der Auftrag ist freigegeben und wartet auf Sie.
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
und die laufen durch dessen Prüfkette. Der Familien-Auftrag selbst hat keine Prüfschritte. Er lässt sich erst fertig melden, wenn
alle seine Teile ausgeliefert oder zurückgezogen sind.

## 10 Projekteinstellungen

Rechtsklick auf den Kopf des Projekts › **„Projekteinstellungen …“**, oder „Einstellungen …“ an der Karte in der
Übersicht.

<img src="../images/roles/project-settings-de.png" width="788" alt="Dialog „Projekteinstellungen“: links der Weg eines Auftrags, rechts der Prüfschritt „Test“ mit seiner Prüfanweisung">

**Links steht der Weg eines Auftrags,** von oben nach unten: zur Prüfung gemeldet, die Prüfschritte, freigegeben,
Auslieferung. Darunter steht, was für das ganze Projekt gilt. **Rechts** bearbeiten Sie, was links gewählt ist. **Unten** steht
immer, ob Ihre Änderung offene Aufträge betrifft. Es gilt erst, wenn Sie speichern.

### Prüfschritte anlegen

Ein neues Projekt prüft nichts. **„Test und Review anlegen“** legt die beiden üblichen Schritte an. Einzelne fügen Sie links
mit **„Prüfschritt hinzufügen“** dazu, auch mehrere derselben Art.

- **Name:** So heißt der Schritt am Auftrag und in den Nachrichten an die Agenten. Jeder Name kommt in der Kette nur einmal
  vor.
- **Art:** Test oder Review.
- **Wer das Review machen darf** (nur beim Review): jeder Reviewer, oder nur Reviewer mit einem bestimmten Prüfprofil. „Neues
  Prüfprofil …“ in dieser Auswahl legt gleich eines an.
- **„Nach vorn“ und „Nach hinten“** ändern die Reihenfolge; Sie können einen Schritt links auch ziehen.
- **„Entfernen“** streicht die Zeile nur durch. Bis Sie speichern, holt „Rückgängig“ den Schritt mit allen Angaben zurück.

<img src="../images/roles/check-review-de.png" width="788" alt="Prüfschritt „Review“, der einen Reviewer mit dem Prüfprofil „Sicherheit“ verlangt">

### Die Prüfanweisung

Hier schreiben Sie, was der Prüfer tun soll und wann der Schritt bestanden ist. **Der Text geht wörtlich an den Agenten, der
prüft.** Je genauer das Kriterium, desto brauchbarer das Urteil: „Bestanden nur, wenn kein Test fehlschlägt“ sagt mehr als
„gründlich testen“. „Vorlage einsetzen“ füllt ein leeres Feld mit einem Anfang, den Sie anpassen. Platz ist für 2000 Zeichen.

Nur Sie setzen Prüfanweisungen; kein Agent kann sie über QTmux ändern. Eine geänderte Anweisung gilt ab dem nächsten Urteil.
Schon gefällte Urteile bleiben gültig, ebenso, wenn Sie einen Schritt umbenennen oder verschieben. Ändern Sie dagegen, wer
urteilen darf, also die Art oder das verlangte Prüfprofil, zählt der Schritt als neu und wird bei offenen Aufträgen
noch einmal geprüft.

### Wer heute prüfen kann

An jedem Prüfschritt stehen die Sitzungen, die darüber urteilen dürfen: die Tester oder Reviewer des Projekts und seiner
Familie. **Es zählen nur laufende Sitzungen.** Ist keine da, warnt der Dialog, denn dann bleibt jeder Auftrag an diesem Schritt
stehen.

- **Trägt niemand die Rolle,** hilft „Sitzung zum Tester machen …“ oder „Sitzung zum Reviewer machen …“. Sie wählen eine
  Sitzung ohne Rolle, der Rollen-Dialog öffnet sich, und danach sind Sie zurück. Ihr Entwurf bleibt erhalten; die Rolle gilt
  sofort.
- **Läuft der Prüfer nicht,** starten Sie ihn wieder, oder geben Sie einer laufenden Sitzung die Rolle.
- **Nehmen Sie im Rollen-Dialog dem letzten Prüfer eines Schritts die Rolle,** sagt er das und verlangt ein Häkchen.
- **Prüfer an der Familie** prüfen nur, solange das Projekt dazugehört. Wechselt es die Familie oder lösen Sie sie auf und fehlt
  einem Schritt danach der letzte Prüfer, verlangt auch dieser Dialog ein Häkchen.

Wer an einem Auftrag selbst beteiligt ist, prüft ihn nicht. Bei einem einzelnen Auftrag können es deshalb weniger sein.

### Prüfprofile

<img src="../images/roles/check-profiles-de.png" width="788" alt="Seite „Prüfprofile“ mit dem Prüfprofil „Sicherheit“ und seiner Beschreibung">

Ein Prüfprofil hat einen Namen und eine Beschreibung. Die Beschreibung steht im Rollenbrief jedes Reviewers, der es trägt.
Darunter sehen Sie, welcher Prüfschritt es verlangt und wer es trägt. Wer es trägt, legen Sie im
[Rollen-Dialog](#ein-prüfprofil-für-den-reviewer) fest. Wird es noch gebraucht, fragt QTmux vor dem Entfernen nach.

Der Unterschied in einem Satz: Das Prüfprofil sagt, **wer** prüfen darf, die Prüfanweisung, **was** zu prüfen ist.

### Höchstzahl und Auslieferung

- **Höchstzahl:** So viele Sitzungen darf der Coordinator in diesem Projekt höchstens laufen lassen. Leer oder 0 heißt ohne
  Grenze.
- **Auslieferung:** In der Vorgabe geben nur Sie sie frei. Sie können das der nächsthöheren Stelle überlassen: dem
  Coordinator für seine Worker, dem Meta-Coordinator für den Coordinator. **Dann geht Arbeit hinaus, ohne dass Sie gefragt
  werden.**

### Folgen vor dem Speichern

Betrifft eine Änderung offene Aufträge, heißt der Knopf **„Folgen ansehen …“**. Er speichert nichts, sondern zeigt, welcher
Auftrag sich wie ändert:

<img src="../images/roles/project-consequences-de.png" width="788" alt="Seite „Folgen vor dem Speichern“: A-1 wäre sofort freigegeben, darunter das Häkchen „Ich habe die Folgen gelesen“">

„Zurück“ führt zum Entwurf. Bei einer schweren Folge ist „Trotzdem speichern“ gesperrt, bis Sie „Ich habe die Folgen gelesen“
anhaken. Schwer ist, wenn etwas ungeprüft als freigegeben gilt, eine Beanstandung ohne Nachbesserung wegfällt, ein Agent die
Auslieferung freigibt oder ein Prüfschritt danach keinen Prüfer hat.

**Schließen ohne Speichern:** Haben Sie etwas geändert, fragt QTmux „Änderungen verwerfen?“, auch wenn Sie neben den Dialog
klicken oder QTmux beenden. Ein angefangenes „Neues Prüfprofil“ wartet am Schritt, bis Sie es anlegen oder abbrechen;
solange ist „Speichern“ gesperrt. Beginnen Sie eines an einem anderen Schritt, führt der Dialog zuerst dorthin zurück.
Entfernen Sie den Schritt oder machen ihn zum Test, ist das Angefangene verworfen.

**Von anderer Stelle geändert:** Ändern sich die Einstellungen, während Sie daran arbeiten, sagt es die Zeile unten. Beim
Speichern wird dann zuerst nichts gespeichert. Der Dialog zeigt den neuen Stand mit Ihren übrigen Änderungen und nennt, was er aus
Ihrem Entwurf nehmen musste. Einen Text von Ihnen, der dabei wegfiel, können Sie von dort kopieren. Sehen Sie nach, und
speichern Sie noch einmal. Danach bleibt der Dialog offen, bis Sie den Text kopiert oder verworfen haben.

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
- **„Wartende Prüfungen“:** Aufträge, bei denen ein Urteil fehlt. Der Pfeil davor zeigt ihre
  [Prüfschritte](#die-prüfschritte-am-auftrag).
- **„Wartende Freigaben anderer“:** Auslieferungen, die ein Meta-Coordinator freigeben darf.

In einem schmalen Fenster steht dafür oben ein Knopf „Wartet auf Sie“ mit der Anzahl.

**Oben** filtern Sie nach Name, Rolle oder Kennung, ändern die Größe und klappen alles ein. Solange die Übersicht offen
ist, laufen Ihre Terminals weiter, ihre Tastenkürzel sind aber gesperrt.

Eine Sitzung heißt in der Übersicht wie in der Seitenleiste, nach ihrem Fenster. Laufen in einem Fenster mehrere
Sitzungen, steht der Titel der einzelnen dahinter, zum Beispiel „Leitung · zsh“. Die Nummer ist überall gleich.

Im dunklen Design:

<img src="../images/roles/overview-dark-de.png" width="1360" alt="Dieselbe Übersicht im dunklen Design">

## 12 Nach einem Neustart

- Familien, Projekte, Rollen und das Auftragsbuch bleiben erhalten, ebenso, welche Köpfe eingeklappt sind.
- Sitzungen, die QTmux wiederherstellt, haben wieder ihren Platz und ihre Rolle. Ihre Nummern können andere sein.
- Meldungen des Auftragsbuchs, die noch niemand abgeholt hat, werden später zugestellt.
- Kommt eine Sitzung nicht zurück, steht sie in der Übersicht mit „läuft nicht“ und behält ihren Platz. Sie zählt weiter
  mit, auch bei der Höchstzahl.
- Schließen Sie eine Sitzung selbst, fällt ihre Zugehörigkeit weg.

Projekte und Rollen nehmen Sie mit einer [gespeicherten Sicht](restore.md#auf-einen-anderen-rechner-mitnehmen) auf einen
anderen Rechner mit, die Aufträge nicht.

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

**Warum kann ich ein Fenster in keine Gruppe legen?**
Weil es zu einem Projekt oder einer Familie gehört. Der Grund steht im Menü unter „Gruppe“.
[Gruppen und Projekte](#gruppen-und-projekte-mit-gleichem-namen)

**Warum darf ein Agent trotz seiner Rolle alles?**
Dann schreibt QTmux nur mit, etwa weil es den Aufbau schon länger gibt. Schalten Sie „Rechte durchsetzen“ ein. [Abschnitt 8](#mitschreiben-oder-durchsetzen)

**Mein Auftrag war sofort freigegeben, ohne Prüfung. Warum?**
Die Prüfkette des Projekts ist leer. Legen Sie sie in den Projekteinstellungen fest.

**Warum kann mein Tester nicht urteilen?**
Drei Gründe kommen in Frage. Ein früherer Prüfschritt ist noch nicht erledigt; dann ist der Tester später an der Reihe.
Oder der Schritt ist ein Review, das nur ein Reviewer beurteilt. Oder die Sitzung war selbst an dem Auftrag beteiligt; dann
braucht es eine andere Sitzung oder eine Ausnahme von Ihnen.

**Ein Auftrag bleibt „zur Prüfung“ stehen. Woran liegt das?**
Klappen Sie ihn in der Übersicht unter „Wartende Prüfungen“ auf. Der erste Prüfschritt mit „offen“ ist an der Reihe;
darunter steht, wer ihn beurteilen darf, oder „kein Prüfer im Projekt“. [Abschnitt 10](#wer-heute-prüfen-kann)

**Geht das mit jedem Agenten?**
Rollen und Projekte können Sie jeder Sitzung geben. Aufträge und Meldungen setzen voraus, dass der Agent mit dem
MCP-Server von QTmux verbunden ist. Wie das geht, steht unter
[Fernsteuerung für Agenten (MCP)](mcp.md#einen-agenten-anschließen).

**Wie werde ich alles wieder los?**
Lösen Sie die Familie auf und löschen Sie die Projekte über das Menü am Projektkopf („Projekt löschen …“). Ihre Sitzungen laufen
weiter, ohne Rolle.

---

[Inhalt](README.md) · zurück: [Aktuell bleiben](updates.md) · weiter: [Wenn etwas nicht geht](troubleshooting.md)
