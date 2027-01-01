# Owner-Abnahmen — offene Punkte mit Abnahme-Rezept

> Ausgelagert aus `CLAUDE.md` am 2026-08-03 (Pflegeregel „context-schonend"): Diese Liste ist
> **Arbeitsvorrat**, kein dauerhaftes Wissen — sie gehört nicht in jede Session. Die
> **Mechanik** jedes Tickets steht in der [Feature-Referenz](feature-referenz.md), hier steht nur,
> **wie man es abnimmt**.
>
> **Statuskonvention:** Alle Punkte hier sind umgesetzt und **selbst verifiziert** (Tests,
> E2E, in `main`) — der offene Rest ist die **Owner-Abnahme**. Die wird bewusst **nicht**
> über den Jira-Status geführt; ein Befund bei der Abnahme öffnet das Ticket wieder oder
> erzeugt ein Folgeticket.

## Vorbedingungen für jede Abnahme

⚠️ Abnahmen brauchen eine **frisch gebaute** Instanz. Solange die Produktivinstanz aus einem
Build-Verzeichnis läuft, ist „steht im Repo" **nie** gleich „ist in der App".

🔑 **Rezept für eine Abnahme am laufenden Programm** (seit QTMUX-96 erprobt): isolierte
Instanz starten (`QTMUX_PROFILE=<name> QTMUX_MCP_PORT=<frei>`, Binary aus
`build/macos-release`), per MCP **auf diesem Port** ein vorbereitetes Verzeichnis als Session
anlegen und fokussieren, dann den Owner schauen lassen. Das ersetzt, was hier prinzipiell
fehlt (kein Bedienungshilfen-Recht → keine synthetische Bedienung). Danach aufräumen:
Prozess beenden, `defaults delete com.qtmux.QTmux-<name>`, Testdaten löschen.

QTMUX-86 heilt bereits beschädigte Sessions **nicht** (Inhalt liegt im Scrollback) —
betroffene Sessions neu starten.

## Die Punkte

| Ticket | Was | Abnahme |
|---|---|---|
| **236** | Hinweis, wenn Aufbau oder Auftragsbuch beim Start gesperrt sind | Nur unter Windows, Testinstanz mit einem Projekt; beenden. In PowerShell die Datei sperren: `$f = [IO.File]::Open("<Datenordner des Profils>\hierarchy.json", "Open", "Read", "None")`, dann die Testinstanz starten. Über dem Terminal steht, dass Familien, Projekte und Rollen nicht geladen sind. Beenden, `$f.Close()`, neu starten: Das Projekt ist wieder da, der Hinweis fort. |
| **237** | Aufbau nicht lesbar: Agenten lesen nur | Testinstanz mit einem Projekt, „Rechte durchsetzen“ ein; beenden. `hierarchy.json` im Datenordner des Profils kopieren, dann ihren Inhalt durch `{` ersetzen und starten. Der rote Hinweis nennt „beschädigt“ und dass Agenten nur lesen; die Übersicht sagt „nicht geladen“. In einem Terminal `send_message` oder `send_text` über MCP: abgelehnt; `list_sessions`: geht. Ein neues Projekt anlegen: Hinweis fort, daneben liegt eine Sicherung `hierarchy.json.bak-…`. Selbst verifiziert: `test_mcpenforce`, `test_startlock`. |
| **238** | Nicht lesbarer Verlauf bleibt erhalten | Testinstanz, im Terminal etwas ausgeben, beenden. Im Ordner der Verläufe einer Datei das Leserecht nehmen (`chmod 000`), starten: leeres Terminal, Hinweis mit „Welche?“. Beenden, `chmod 600`, starten: Der alte Verlauf ist wieder da. Selbst verifiziert: `test_historykept`. **Nicht belegt:** eine echte Sperre unter Windows. |
| **239** | Start „Ohne Verlauf“ lässt den gespeicherten Verlauf liegen | Testinstanz mit „Alles“, im Terminal etwas ausgeben, beenden. Auf „Ohne Verlauf“ stellen, zweimal starten, jeweils etwas anderes ausgeben und beenden. Auf „Alles“ stellen, starten: Die erste Ausgabe ist wieder da. Selbst verifiziert: `test_historykept`, auch ein misslungenes Schreiben (Unix). **Nicht belegt:** eine volle Platte unter Windows. |
| **221** | Rückfrage vor dem Schließen von Fenster, Pane und Session | Testinstanz mit zwei Fenstern, eines geteilt, in einem ein Agent. **(1)** × an der Kachel, × am Pane, Kachelmenü, Kopfleiste, ⌘W/⇧⌘W (Strg+W/Strg+Umschalt+W) und Palette: Jedes Mal nennt die Rückfrage die richtigen Sessions; Enter und Esc brechen ab. **(2)** Einstellungen › Allgemein: „Nur wenn etwas läuft“ — eine Shell am Prompt schließt sofort (macOS, Linux), mit laufendem `sleep 60` kommt die Frage; „Nie“ schließt sofort. **(3)** Letztes Fenster schließen: genau eine Rückfrage. Selbst verifiziert: `test_closerule`, `test_closeask`. **Nicht belegt:** Windows und Linux am echten Fenster, echter Agent. |
| **167** | Seitenleiste in eigenen Dateien (Stufe 2, Tranche 4; mit 1.13.0) — **für den Anwender soll sich nichts ändern** | Frisch gebaute Testinstanz (`QTMUX_PROFILE=<name> QTMUX_MCP_PORT=<frei>`), drei bis fünf Fenster, zwei davon in einer Gruppe, eines mit Split. Je in Hell und Dunkel, einmal auf Englisch: **(1)** Klick auf eine Kachel wechselt das Fenster; Hover zeigt den ToolTip mit Titel, `#Nummer`, Pfad, Branch; × schließt (mit der gewohnten Rückfrage beim letzten Fenster). **(2)** Rechtsklick auf eine Kachel: alle Einträge wie bisher; „Gruppe → Alpha/Beta“, „Aus Gruppe entfernen“, „Neue Gruppe …“, „Umbenennen …“, „Automatischer Name“, „Pfad kopieren“ (Toast „Pfad kopiert: …“), „Arbeitsverzeichnis öffnen“. **(3)** Kachel ziehen, auch die letzte ganz nach oben und die erste ganz nach unten: sie bleibt im Bild (Klemme) und landet an der Stelle des Loslassens. **(4)** Gruppenkopf: Klick klappt ein und aus, Rechtsklick zeigt „nach oben/unten, umbenennen, auflösen“, Ziehen verschiebt die ganze Gruppe. **(5)** Chevron oben rechts klappt die Leiste ein und aus (ToolTip mit Kürzel), ebenso Kürzel, Menü „Ansicht“ und Splitter; während in den Einstellungen ein Kürzel aufgenommen wird, reagiert der Chevron nicht. **(6)** Eingeklappt: Icon, Nummer, Statuspunkt; Hover zeigt nach etwa ⅓ s das Flyout rechts neben der Kachel mit Zustand „seit N s“ (zählt weiter), Gruppe und Wiederherstellungs-Zeile; Aufmerksamkeit pulsiert (Rahmen und Punkt). **(7)** „+ Typ“ öffnet eine neue Session, der Pfeil daneben die Typauswahl. **(8)** Ein Fenster mit wartender Nachricht: ⏱-Abzeichen, Klick zeigt die Warteschlange. Maßstab ist jeweils das Verhalten der installierten App (1.12.0). Selbst verifiziert: Bildvergleich 0 Pixel in 8 Zuständen, 16 Gesten und 10 Menüeinträge per Sonde gleich zur Referenz, `test_sidebarqml`. |
| **168** | Übersicht und Dialog „Rolle und Zugehörigkeit“ (Stufe 3, Teil A; mit 1.13.0) | **Einstieg samt fertigem Beispiel: Abschnitt „Rollen und Projekteinstellungen in fünfzehn Minuten“ unten.** Einzelheiten: Eigene Testinstanz (`QTMUX_PROFILE=<name>`) mit zwei, drei Shell-Sitzungen und einem Aufbau mit Familie und zwei Projekten. **(a) Öffnen und zurück:** In einem Terminal etwas ausgeben und zurückscrollen, dann ⌘⇧H (Windows/Linux Strg+Umschalt+H), Ansicht ▸ Übersicht oder Befehlspalette „Übersicht“. Esc bzw. „Terminals“: Das Terminal steht wie vorher (Scrollposition, Fokus, Cursor), Tippen geht sofort hinein. **(b) Ziehen:** eine Karte aus „Ohne Projekt“ auf ein Projekt; unter dem Mauszeiger steht „Loslassen: in „…“ aufnehmen, Rolle wählen …“, Loslassen öffnet den Dialog vorbelegt, erst „Übernehmen“ schreibt. Ein Rollenzeichen auf eine Karte ohne Projekt: roter Satz „Nicht möglich: …“, Loslassen ändert nichts. Esc während des Ziehens bricht ab. **(c) Ohne Maus:** Tab auf eine Karte, Menütaste oder Umschalt+F10 öffnet den Dialog, Enter öffnet das Terminal. **(d) Ansehen:** Filter (Name, Rolle, #Nummer), „Alles einklappen“, Zoom 50 % und 150 %, beide Designs, Deutsch und Englisch, ein schmales Fenster (unter 720 px Fläche wird das Seitenfeld zum Knopf „Wartet auf Sie“; nichts darf abgeschnitten sein). **Selbst belegt:** E2E mit echten Ereignissen in einer Testinstanz (hell/dunkel × DE/EN; Fokus, Bildschirmtext und Terminalbild vor und nach gleich; `whoami` zeigt die Rolle), ohne geöffnete Übersicht pixelgleich zum Stand davor. **Nicht belegt:** Windows und Linux am echten Fenster, echte Agenten statt Shells, Trackpad-Gesten beim Ziehen. |
| **168** | Seitenleiste mit Aufbau (Stufe 3, Teil B; mit 1.13.0) | **Einstieg samt fertigem Beispiel: Abschnitt „Rollen und Projekteinstellungen in fünfzehn Minuten“ unten.** Einzelheiten: Dieselbe Testinstanz mit einer Familie, zwei Projekten und einem Fenster ohne Projekt. **(a) Ordnung:** ohne Projekt oben, darunter Familie und Projekte mit Zähler; der Coordinator steht oben, die übrigen eingerückt, jede Kachel mit Zeichen und Farbe der Rolle. **(b) Einklappen:** Klick auf einen Kopf; ein Fenster darin über Strg+Ziffer oder die Übersicht öffnen: Nur dieses Projekt klappt auf. Nach einem Neustart ist der Zustand noch da. **(c) Ziehen:** eine Kachel auf ein anderes Projekt: Der Satz steht fest am unteren Rand, Loslassen öffnet den Dialog vorbelegt; auf ein volles Projekt: roter Satz, nichts ändert sich. Innerhalb eines Projekts umsortieren wie gewohnt. **(d) Danach tippen:** Nach jedem Handgriff geht die Tastatur sofort wieder ins Terminal. **(e) Ohne Maus:** Befehlspalette „Seitenleiste mit der Tastatur bedienen“, Pfeile, ←/→ an einem Kopf, Menütaste, Esc zurück ins Terminal; Kontextmenü ▸ „Verschieben nach“ öffnet denselben Dialog wie das Ziehen; ein Projekt ohne Fenster hat einen Kopf und nimmt eine Kachel an. **(f) Ohne Aufbau** (frisches Profil) sieht die Leiste aus wie immer. **Selbst belegt:** ohne Aufbau 0 abweichende Pixel in acht Zuständen, Handgriffe mit Mausereignissen am echten Hauptfenster (`test_overviewmain`). **Nicht belegt:** Windows und Linux am echten Fenster, Trackpad. |
| **167** | „Projekt anlegen“ (Stufe 2, Tranche 6; mit 1.13.0) | Abschnitt „Rollen-Dialoge“ unten, Teil A (etwa 5 min) |
| **172** | „Rollensatz anlegen“ (wie oben) | derselbe Abschnitt, Teil B (etwa 5 min) |
| **157** | Vorrang der Eingabe des Menschen · Nachrichten ohne Eingabezeile (ab 1.9.14) | **(a) Vorrang:** In einer Agenten-Session einen halben Satz tippen, NICHT abschicken. Ein Worker schickt dieser Session `queue_text` (oder `send_message`, solange kein Eingang gemeldet ist). Erwartet: Ihr Entwurf bleibt unverändert, an der Kachel steht „✉ Von #… — Nachricht wartet“, Klick auf ⏱ zeigt den Text. Enter drücken → Ihr Satz geht allein hinaus, die Nachricht folgt danach. Gegenprobe: derselbe Worker mit `send_text` bekommt eine Ablehnung. **(b) Ohne Eingabezeile:** In `~/.claude/settings.json` den SessionStart-Hook `qtmux-inbox.sh` eintragen (docs/MCP.md), eine Claude-Sitzung neu starten; `list_sessions` zeigt bei ihr `agentInbox: claude-code`. Wieder einen halben Satz tippen, ein Worker schickt `send_message`. Erwartet: Im Verlauf erscheint „› Message from @QTmux-…“, der Entwurf steht, die Antwort des Worker-Aufrufs nennt `via: inbox`. **(c) Probe nach jedem Claude-Code-Update:** Schritt (b) wiederholen — kommt die Zeile nicht mehr, hat sich das Format des Sockets geändert (Antwort trägt dann meist ein `note` zur Fassung). **(d) Dauer-Merker:** In einem Auswahldialog eine Ziffer drücken; steht danach an der Kachel eine wartende Nachricht, Rechtsklick → „Eingabe freigeben (Zeile ist leer)“. Version: Fenstertitel bzw. `get_server_info`, Build-ID siehe Bericht |
| **166** | Wiederherstellungsbericht nach dem Start (ausgeliefert mit 1.12.0) | **Am echten Fenster abgenommen (macOS, 2026-12-20, Bau `1.11.1+ee2d6ab` des Arbeitszweigs, Messprofil mit Agenten-Attrappen):** Liste hinter „Welche?“ und Klick auf einen Eintrag · × schließt, der Zähler „n nicht exakt“ bleibt und holt die Zeile zurück · die Zeile verschwindet 15 s nach der nächsten Eingabe, auch die zurückgeholte · Tastaturweg über die Befehlspalette („Wiederherstellungsbericht zeigen“, dann Pfeiltasten, Enter, Esc) · Zeile im Flyout · Meldung nach hartem Ende · Aktivitätszeichen vor dem eigenen Namen (QTMUX-116). Zwei Befunde der Abnahme sind behoben: Tab erreichte die Zeile nie (das Terminal braucht es selbst), und die zurückgeholte Zeile blieb stehen. Die Texte sind am 2026-12-20 als Liste abgenommen (eine Angleichung: „Der Agent meldet seine Kennung nicht …“ mit Artikel, wie im Flyout). **Offen:** dasselbe mit echtem Claude Code statt Attrappen · Windows und Linux am echten Fenster. |
| **86** | leeres Pane beim Window-Wechsel | mehrfach zwischen Splitscreen und Einzel-Window wechseln, Prompt bleibt stehen |
| **85** | Agenten beim Start wiederherstellen (Vorgabe AUS) | Schalter an, mit echtem `claude` arbeiten, beenden, neu starten |
| **98** | Unterhaltung fortsetzen, 4 Modi (Vorgabe: gar nicht) | vier Modi durchspielen; Modus 3 braucht vorher `set_agent_session` |
| **99** | Umfang der Wiederherstellung, 3 Modi (Vorgabe: alles) | Modus 0 setzen, beenden, neu starten — gespeicherter Stand **unberührt** |
| **100** | Sidebar-Drag ließ die Kacheln weglaufen | Kachel ziehen (auch die letzte), Reihenfolge muss stimmen |
| **101/102/103** | ToolTip · geklemmter Drag · „Arbeitsverzeichnis öffnen"/„Pfad kopieren" | ToolTip in beiden Designs; Kachel bleibt im Bild; Menüpunkte an serieller Session ausgegraut |
| **61** | Bildschirm leeren, Verlauf behalten (`Ctrl/Cmd+Shift+K`) | in einem laufenden Agenten leeren — Prompt oben, Verlauf im Scrollback |
| **89** | Ruhezustand verhindern, solange Agenten arbeiten | Schalter an, Agent arbeiten lassen (macOS `pmset -g assertions`, Windows `powercfg /requests`) |
| **106/109/110/111** | Verzeichnis als zweite Kachelzeile, Seitenleiste + Flyout, Statusleiste (Design 1a/2a, Stufen 1–3) | durchklicken |
| **112** | **sechs Menüs** (Stufe 4) | jedes Menü öffnen; kein Eintrag schaltet mehr eine Einstellung außer Seitenleiste/Statusleiste/Broadcast; alles Verschobene über Einstellungen UND Palette erreichbar |
| **113** | **Einstellungsfenster** (Stufe 5) | Rail-Gruppen, Zeilen mit Beschreibung, Segment-Umschalter, Schalter in Akzentfarbe — in **beiden** Designs |
| **119** | **Fenster neben dem Bildschirm** (`1bb0ba1`) | QTmux auf einem zweiten Monitor platzieren, beenden, Monitor abziehen, starten → Fenster muss zentriert auf dem verbleibenden Bildschirm erscheinen; danach eine normale Position **nicht** verschoben finden |
| **118** | **Chevron klappt auch wieder aus** | Seitenleiste einklappen — oben muss ein `›` stehen, das sie wieder aufklappt; ToolTip und Richtung prüfen, in **beiden** Designs |
| **114** | **Zurücksetzen / Import / Export** (Stufe 6) | „Diese Seite zurücksetzen" auf einer geänderten Seite (Werte springen sofort auf Standard, danach ist der Punkt ausgegraut) · „Alle Einstellungen zurücksetzen …" **abbrechen** und bestätigen · **Export in eine Datei und Import daraus** — das ist der Teil, den hier **kein Automat** prüfen konnte (native Dateidialoge, s. E2E-Fallen): danach muss der geänderte Wert live stehen, und die offenen Fenster/Sessions müssen unberührt sein |
| **117** | **Standardknöpfe auf Deutsch** (`qtbase`-Translator) | einen beliebigen Dialog mit Standardknöpfen öffnen (z. B. „Alle Einstellungen zurücksetzen …" oder die Beenden-Rückfrage): der Knopf muss **„Abbrechen"** heißen, nicht „Cancel" — und in englischer Oberfläche weiterhin „Cancel". 🔑 Der letzte Millimeter ist hier **nicht** automatisierbar: Test und A/B belegen Einbettung, Laden und Kontext, aber kein Automat kann ohne Bedienungshilfen-Recht einen Dialog öffnen und ablesen |
| **108** | **Arbeitsverzeichnis via OSC 7** | Shell-Integration sourcen (`qtmux --install-shell-integration`), dann in **PowerShell** `Set-Location` — die Verzeichniszeile der Kachel muss folgen (ohne Integration bleibt sie stehen, das ist kein Fehler). Bei `ssh` zeigt sie den Pfad der **Gegenstelle** |
| **120** | **Rastergröße in der Statusleiste** | Fenster größer ziehen, Panes teilen, zwischen Windows wechseln: die Anzeige folgt und zeigt **nie** einen Zwischenwert wie 80×2 |
| **121** | **Statusleiste läuft nicht mehr über** | Session in ein tief verschachteltes Verzeichnis legen — der Pfad wird mit „…" gekürzt, die Felder rechts davon bleiben lesbar |
| **58** | **Git-Branch auf der Kachel** | zwei Sessions im **selben** Repo auf **verschiedenen** Branches öffnen — genau der Fall, für den das Ticket existiert. `git checkout` in einer davon: die Kachel folgt binnen ~1,5 s, ohne dass sich das Verzeichnis ändert |
| **90** | **Prompt-Warteschlange** | in einer Session mit **echtem** Agenten einreihen (Palette → „In die Warteschlange einreihen …"), während er arbeitet: Abzeichen zeigt die Anzahl, der Text geht erst nach seiner Fertigmeldung raus. ⚠️ Bei einer gewöhnlichen Shell mit **stillem** Langläufer (`sleep 6`) geht er zu früh raus — bekannte Grenze, Begründung in der Feature-Referenz |
| **125** | **Online-Update** (Hilfe-Menü, Dialog, Einstellung) | Hilfe → „Nach Updates suchen …" auf einem **1.8.0**-Build muss **„QTmux 1.8.0 ist aktuell"** melden — kein Fehler, kein Hänger. Dann Einstellungen → Allgemein → Aktualisierung: Schalter aus, QTmux neu starten → beim Start passiert nichts. Der Server ist scharf, die Meldung „aktuell" ist also der ECHTE Fall. Der **vollständige** Durchlauf ist auf **macOS** am lebenden Objekt belegt (1.7.1-Instanz findet 1.8.0, lädt, mountet das DMG); ⚠️ **Windows und Linux fehlen dort noch** (nur Start-Plan geprüft) |
| **127** | **MCP im Netzwerk erreichbar** (Bind-Adresse, Token, pf) | Einstellungen → Agenten & MCP: „Im Netzwerk erreichbar" **an** — es muss sofort ein Token erscheinen (Anzeigen/Kopieren/Neu erzeugen), die Statusleiste unten rechts muss auf **„MCP LAN :7345" in Amber** wechseln, und ein `curl` von einem anderen Rechner muss **ohne** Kopfzeile 401 und **mit** `Authorization: Bearer <token>` eine Antwort liefern. Danach wieder **aus** → Statusfeld zurück auf „MCP :7345", `curl` von außen läuft ins Leere. Beides in **beiden Designs** ansehen (die Sichtprüfung der Seite ist auf macOS nicht automatisierbar — eigenes `Window`). ⚠️ Getrennt davon die **pf-Regel**: `sudo tools/pf/install-pf-anchor.sh --net 192.168.0.0/24` (braucht ein Passwort, deshalb hier nicht ausgeführt), dann `sudo pfctl -s rules \| grep com.qtmux` — und der einzige echte Beleg ist die Gegenprobe von **außerhalb** des Netzes: **Timeout**, nicht „connection refused" |
| **131** | **„Link kopieren" im Rechtsklick-Menü** | in einer Session z. B. `echo https://example.org/pfad` und `ls` ausführen, dann **Rechtsklick auf die URL**: oben im Kontextmenü muss „Link kopieren" mit Trennlinie stehen, danach liegt die URL in der Zwischenablage (Cmd+V in die Shell). Rechtsklick auf einen **Dateinamen** aus dem `ls`: kopiert wird der **absolute** Pfad. Rechtsklick auf leeren Text: Menü wie bisher, ohne den Eintrag. Gegenprobe: „Rechtsklick fügt ein" in den Einstellungen aktivieren → Rechtsklick fügt weiter ein, kein Menü |
| **138** | **Link im Finder/Explorer zeigen** | `cd` in einen Ordner mit einer Datei, `ls -d "$PWD"/*` ausgeben. Maus über einen Pfad: die Pille nennt „⌘⌥-Klick im Finder zeigen" (Windows: „Strg+Umschalt-Klick im Explorer anzeigen"). **⌘⌥-Klick** (Windows/Linux **Strg+Umschalt-Klick**) → Dateimanager geht auf, die Datei ist **markiert**; auf einem Ordner-Pfad ist der Ordner im Elternordner markiert. Rechtsklick auf den Pfad → Eintrag „Im Finder zeigen" unter „Link kopieren", gleiche Wirkung. Gegenprobe: `echo https://example.org` → ⌘⌥-Klick tut **nichts** (kein Browser), Rechtsklick zeigt nur „Link kopieren". Windows: Pfad **mit Leerzeichen** prüfen (Explorer-Quoting) |
| **139** | **Stillstand erkennen** | Einstellungen → Agenten & MCP → Überwachung: „Stillstand melden" auf **„nach 1 min"**. In einer Session eine Attrappe namens `claude` starten (per Pfad tippen, z. B. `~/tmp/frozen/claude` — der Name macht sie zum erkannten Agenten), die einen Claude-Bildschirm mit `esc to interrupt` in der letzten Zeile ausgibt und dann `sleep 300` (Vorlage: Feature-Referenz „Stillstand erkennen"). Nach gut 1 min: Pane-Rand pulsiert, Dock hüpft (QTmux im Hintergrund), Statusleiste „· 1 steht still", Flyout-Zustandstext „Agent steht seit 1 min still — evtl. verdeckter Systemdialog?". Eine Taste/Ausgabe, die den Bildschirm ändert → alles weg. Gegenprobe: echter `claude`, der einen langen `sleep 120` ausführt → **keine** Meldung (seine Uhr tickt). Am lebenden Objekt per MCP belegt (2026-10-07), **im Bild nicht gesehen**: Prefs-Zeile (eigenes `Window`, auf macOS nicht screenshotbar), Statusleiste, Flyout — in **beiden** Designs ansehen |
| **150** | **Auswahl markiert nie fremden Text** (ab 1.9.11) | Text markieren, dann in derselben Session lange Ausgabe erzeugen: Die Markierung rollt mit genau diesem Text nach oben. In Claude Code (Vollbild mit Umschalt+Ziehen, klassisch normal) markieren und eine Antwort laufen lassen: Sie steht weiter auf demselben Text oder ist weg, nie auf anderem Text. Fenster mit Markierung schmaler ziehen: derselbe Text oder keine Markierung |
| **151** | **Link-Gesten und Pille** (ab 1.9.11; offen: echter Windows-Klick) | `echo https://example.com`, Strg-Klick: Pille „Wird geöffnet: …“, Browser kommt. Dasselbe hinter einem Emoji auf das `h`, Unterstreichung sitzt genau unter dem Link. Fenster schmal, lange URL, Strg-Klick auf die zweite Zeile: alle Zeilen unterstrichen, die volle URL öffnet. Strg+Umschalt-Klick auf eine URL: „Anzeigen geht nur bei lokalen Dateien“, auf einen Dateipfad: Explorer zeigt die Datei. Dort, wo es bisher nicht ging: Pille lesen. „Kein Link an dieser Stelle“ bei sichtbar unterstrichenem Text heißt, die Unterstreichung kommt vom Programm (QTMUX-40). „Das System konnte das Ziel nicht öffnen“ heißt, Windows lehnt ab. **Rückfrage bei ausführbaren Dateien (ab 1.9.13):** unter Windows den Pfad einer vorhandenen `.bat` ausgeben (`echo C:\Pfad\probe.bat`), Strg-Klick: Dialog „Ausführbare Datei öffnen?“ mit dem vollständigen Pfad. Enter oder „Abbrechen“ öffnet nichts (Pille „Nicht geöffnet: …“), „Öffnen“ startet sie. Eine `.txt` daneben öffnet ohne Frage, Strg+Umschalt-Klick auf die `.bat` zeigt sie im Explorer ohne Frage. macOS: dasselbe mit einer `.command` oder mit `/Applications/Rechner.app` |
| **40 / 154** | **Links über mehrere Zeilen** (ab 1.9.12, Owner-Befund 2026-11-13; erkennbar an der Zeile „Links“ unter Einstellungen › Terminal) | **Shell:** Fenster schmal ziehen, `echo` mit einer langen Adresse: alle Zeilen unterstrichen, Strg-Klick (macOS ⌘-Klick) auf jede Zeile öffnet die ganze Adresse. **Claude Code ohne Schalter:** eine Antwort mit einer Adresse erzeugen, die länger als die Fensterbreite ist. Strg-Klick darauf: Es öffnet sich **nichts**, die Pille sagt „Nicht geöffnet: Der Link ist am Zeilenrand umbrochen …“, auf jeder Zeile der Adresse. Vorher ging auf der ersten Zeile eine abgeschnittene Adresse auf. **Mit Schalter:** Einstellungen › Terminal › Links › „Programmen melden, dass QTmux Hyperlinks versteht“ einschalten, eine **neue** Sitzung öffnen (`echo $FORCE_HYPERLINK` bzw. `echo %FORCE_HYPERLINK%` zeigt `1`), Claude Code dort starten, dieselbe Antwort erzeugen: Jede Zeile der Adresse ist unterstrichen, die Pille nennt die ganze Adresse, der Klick öffnet sie. In beiden Darstellungen von Claude Code prüfen (`/tui fullscreen` und klassisch). Erwartete Grenze: Eine Adresse in einem **Codeblock** bleibt bei „Nicht geöffnet“. Gegenprobe: kurze Adresse mitten in der Zeile öffnet wie bisher. **Datei als Ziel:** in bash oder zsh `printf '\033]8;;file:///etc/hosts\033\\https://example.com/harmlos\033]8;;\033\\\n'`, Strg-Klick auf die angezeigte Adresse: Es öffnet sich **nichts**; was seit 1.14.3 stattdessen geschieht, steht bei 263. Gegenprobe: `echo /etc/hosts`, Strg-Klick öffnet die Datei wie bisher |
| **263** | **Dateilinks eines Programms** (ab 1.14.3) | Schalter wie bei 40 / 154 an, neue Sitzung. **Gleicher Text:** in bash oder zsh `printf '\033]8;;file:///etc/hosts\033\\/etc/hosts\033]8;;\033\\\n'`, Überfahren: unterstrichen, Pille wie bei einem Pfad; ⌘-/Strg-Klick öffnet, die Zeigen-Geste zeigt. **Anderer Text:** `printf '\033]8;;file:///etc/hosts\033\\https://example.com/harmlos\033]8;;\033\\\n'`: Die Pille nennt `/etc/hosts` und „Linktext weicht ab · nur zeigen mit …“, ⌘-/Strg-Klick öffnet nichts und nennt die Geste, die Zeigen-Geste zeigt die Datei, Rechtsklick bietet „Link kopieren“ und Zeigen. **Claude Code:** eine Datei schreiben lassen, Klick auf den Pfad im Kopf und in der Meldung darunter. ⚠️ **Noch nicht belegt und nur hier zu sehen:** die Zeile `[image] <Pfad> (<Größe>)` in der Ausgabe von Claude Code. Erwartet, falls der Link genau den Pfad umfasst: öffnet; sonst wird nur gezeigt. Bitte notieren, was davon eintritt |
| **153** | **Doppelter Inhalt nach Größenänderung** (Ticket offen) | Neue Session, `claude --version` notieren, Claude Code starten, `/tui fullscreen` (kennt die Version das nicht: beenden, `set CLAUDE_CODE_NO_FLICKER=1`, neu starten). Längere Antwort erzeugen, Breite stark ändern, in beide Richtungen: Das Gespräch steht einmal da, in der aktuellen Breite. Der alte Verlauf trägt die Dopplung als Inhalt, deshalb nur in einer NEU angelegten Session prüfen. Gegenprobe Shell: 200 Zeilen ausgeben, Größe mehrfach ändern, Zeile 1 bis 200 je einmal |
| **155** | **Kopieren aus Claude Code unter Windows** (ab 1.9.12) | **Claude Code, klassische Darstellung:** eine Eingabe tippen, die über zwei oder mehr Zeilen geht, absenden. Die Eingabe (mit grauem Hintergrund) samt der Zeile darunter mit der Maus markieren, kopieren, in einen Editor einfügen. **Erfolg:** je Bildschirmzeile eine Zeile, keine Leerzeichen-Läufe mittendrin. Vorher stand alles in einer Zeile. **Gegenprobe Shell:** in cmd `echo` gefolgt von einer Zeichenkette, die länger ist als das Fenster; Befehlszeile und Ausgabe markieren und einfügen: je EINE Zeile, wie bisher. **Erwartete Grenze:** Die Trennlinie über der Eingabe und das `❯` darunter kleben beim Kopieren weiter aneinander, ebenso in PowerShell `Write-Host ('-' * $Host.UI.RawUI.WindowSize.Width)` und der Prompt danach. Das ist am Bildschirm nicht von einer überlangen Zeile zu unterscheiden |
| **128** | **Mausrad in Agenten-Oberflächen** | Der eigentliche Anwenderfall: einen **erkannten** Agenten (`codex` als **erster** Befehl der Zeile — `cd x; codex` wird nicht erkannt, dann bleibt das Rad zu Recht tot) arbeiten lassen, bis der Bildschirm voll ist, und **auf ruhigem Bild** eine Rastung vor und wieder zurück drehen: es muss scrollen und **exakt** zum Ausgangsbild zurückkehren. Dann Einstellungen → Eingabe & Zwischenablage → Maus auf **„Immer"** und in `less`/`man` gegenprüfen (in `vim` bewegt es dort den Cursor — bekannt und so dokumentiert). ✅ Die **Optik** der Prefs-Zeile ist in beiden Designs bereits bildlich abgenommen (2026-08-05); offen ist allein das Verhalten am lebenden Agenten |

## Erster Einsatz an einem echten Projekt (QTMUX-167…172)

1. **Projekt anlegen:** Ansicht › „Projekt anlegen …“, den Vorschlag für das Git-Verzeichnis übernehmen. Laufende Sitzungen
   bleiben, wie sie sind.
2. **Rollen:** je Sitzung Rechtsklick auf die Kachel › „Rolle und Zugehörigkeit …“. Oder Agent › „Rollensatz anlegen …“, das
   startet neue Sitzungen für Coordinator, Reviewer und Tester.
3. **Mitschreiben:** Beim ersten Aufbau schaltet QTmux „Rechte durchsetzen“ ein (der Dialog sagt es; nicht unter Windows).
   Für diesen Probelauf unter Einstellungen › „Rechte der Rollen“ ausschalten: Dann vermerkt QTmux Aufrufe, die gegen die
   Rollen verstoßen, und lässt sie durch.
4. **Nach einem Arbeitstag lesen:** Einstellungen › „Rechte der Rollen“ › „Abgelehnte Aufrufe“, oder `role-audit.jsonl` im
   Profilordner (unter macOS `~/Library/Application Support/QTmux/QTmux/`). Ein Eintrag steht spätestens nach zehn Sekunden dort.
5. **Durchsetzen** erst, wenn in der Liste nichts mehr steht, was gewollt war.
6. **Zurück:** den Schalter ausschalten; dann am Projektkopf „Projekt löschen …“. Sitzungen laufen ohne Rolle weiter, offene
   Aufträge nennt die Rückfrage vorher.
7. **Einen gelungenen Rollensatz** nimmt kein Knopf zurück (von selbst geschieht das nur, wenn das Anlegen scheitert): seine
   Sitzungen schließen (oder ihnen die Rolle nehmen), dann das Projekt löschen.

## Rollen-Dialoge (QTMUX-167, QTMUX-172): Durchklick unter macOS

**Vorbereitung.** In einem Terminal einfügen, `APP` auf den Bau setzen. Alles spielt in einem
Wegwerf-Ordner und in einem eigenen Profil. ⚠️ `claude` ist darin eine **Attrappe**: Ohne sie
startete Teil B echte Agenten auf dem eigenen Konto.

```bash
APP=<Pfad zum Bau>/qtmux.app
T=$(mktemp -d "$HOME/qtmux-abnahme.XXXX"); mkdir -p "$T/bin" "$T/zdot" "$T/leer" "$T/notizen"
printf '#!/bin/sh\necho "Attrappe, kein echter Agent"\nexec sleep 3600\n' > "$T/bin/claude"; chmod +x "$T/bin/claude"
printf 'export PATH="%s/bin:$PATH"\n' "$T" > "$T/zdot/.zshrc"
git init -q -b main "$T/muster"
git -C "$T/muster" -c user.name=Test -c user.email=test@example.org commit -q --allow-empty -m start
git -C "$T/muster" worktree add -q "$T/muster-zweig" -b zweig
echo "Testordner: $T"
starten() { PATH="$T/bin:$PATH" ZDOTDIR="$T/zdot" QTMUX_PROFILE=abnahme QTMUX_MCP_PORT=7399 "$APP/Contents/MacOS/qtmux"; }
starten
```

Im QTmux-Fenster zuerst `cd <Testordner>/muster` und dann `command -v claude`: Es muss der Pfad im
Testordner erscheinen. Tut es das nicht, Teil B **nicht** ausführen.

**Teil A: Projekt anlegen**

1. Datei › Neue Session. Nach etwa zwei Sekunden steht über der Liste „Projekt erkannt: muster“, und
   es öffnet sich **kein** Dialog. Seitenleiste ein- und ausklappen: eingeklappt fehlt der Hinweis.
2. „Ansehen …“: Name „muster“, ein Kürzel, zwei Verzeichnisse (Git-Wurzel, Worktree), zwei Sitzungen
   mit denselben Namen wie in der Leiste. Tab wandert durch die Felder, Esc schließt ohne Änderung.
3. „Ansehen …“ › „Später“: Der Dialog schließt (es gibt nur diesen Vorschlag), der Hinweis ist weg. Ansicht › „Projekt anlegen …“ zeigt den Vorschlag trotzdem
   (Esc). QTmux beenden, `starten`: Der Hinweis ist wieder da.
4. „Ansehen …“ › „Nicht mehr vorschlagen“: weg. Ansicht › „Projekt anlegen …“ zeigt den Vorschlag
   unter „Nicht mehr vorgeschlagen“; „Wieder vorschlagen“ holt ihn zurück. Dialog schließen.
5. „Ansehen …“ und bei **offenem** Dialog in der Menüleiste Datei › Neue Session. Dann „Projekt
   anlegen“: Der Dialog hält an, nennt die neue Sitzung und zeigt sie ohne Häkchen.
6. Noch einmal „Projekt anlegen“: Meldung „Projekt „muster“ angelegt.“, der Hinweis ist weg, und was
   man jetzt tippt, steht im Terminal.
7. Maus auf die Kacheln: „Projekt: muster“ steht im Tooltip der übernommenen Sitzungen, bei der
   zuletzt geöffneten nicht.
8. Ansicht › „Projekt anlegen …“ › „Anderes Verzeichnis …“: `notizen` wählen, der Dialog sagt, dass es
   zu keinem Git-Projekt gehört. Danach `muster` wählen: „… gehört schon zum Projekt „muster“.“

**Teil B: Rollensatz anlegen**

1. Agent › „Rollensatz anlegen …“ › „Auswählen …“: `leer` wählen. Der Plan zeigt Coordinator, Reviewer
   und Tester mit Agent und Modell; angelegt ist noch nichts.
2. In das Verzeichnisfeld klicken, Enter: Der Plan wird nur neu gezeigt.
3. In das Feld `//server/freigabe` tippen: Darunter steht „Netzpfad, wird erst beim Anlegen
   geprüft.“, nichts hängt. **Nicht** anlegen; Esc schließt.
4. Rechtsklick auf eine Kachel und die Befehlspalette (⌘K) führen zum selben Dialog.
5. Wieder `leer` wählen, „Rollensatz anlegen“: drei neue Fenster unter dem Projekt „leer“, Meldung „Rollensatz
   angelegt: 3 Sitzungen im Projekt „leer“.“, in jedem Fenster die Zeile „Attrappe, kein echter Agent“.
6. Denselben Dialog noch einmal für `leer`: Er nennt das vorhandene Projekt, die Zeile Coordinator ist
   blass und mit Grund übersprungen. Abbrechen.
   **Namen:** Die drei Kacheln heißen „… Coordinator“, „… Reviewer“, „… Tester“ und bleiben so, auch in der Übersicht (⌘⇧H).
   **Gruppe:** Rechtsklick auf eine davon: Unter „Gruppe“ steht, warum es nicht geht; „Neue Gruppe …“ ist grau.
7. QTmux-Fenster sehr niedrig und schmal ziehen, Dialog öffnen: Der Inhalt rollt, die Knöpfe bleiben
   sichtbar.

Zum Schluss einmal das dunkle Design und Englisch einstellen und beide Dialoge ansehen.

**Aufräumen** (QTmux vorher beenden):

```bash
defaults delete com.qtmux.QTmux-abnahme
rm -rf "$HOME/Library/Application Support/QTmux/QTmux-abnahme" "$T"
```

**Nicht automatisch geprüft, hier zählt der Blick des Menschen:**

- der **echte Ordnerdialog** (A8, B1): In den Tests kommt der Pfad direkt an;
- die **Menüleiste mit der Maus** (A5, B1): gemessen ist sie nur durch Auslösen des Eintrags;
- **Tastatur und Maus am echten Fenster**: Die Tests schicken künstliche Ereignisse, das Verhalten bei
  einem schnellen Doppelklick oder einer anderen Tastatureinstellung sehen sie nicht;
- **Windows und Linux** am echten Fenster: Dort liefen nur die Tests ohne Bildschirm;
- der Rollensatz mit **echtem Claude Code** (Rollenbrief, Kosten) und das **ausgelieferte Paket**;
- ein **scheiternder Rollensatz**: nur mit der Testhilfe belegt. Wer ihn sehen will, startet mit
  `QTMUX_ROLESET_FAIL_AT=2 starten` und legt einen Satz für `notizen` an.

## Rollen und Projekteinstellungen in fünfzehn Minuten (QTMUX-168, QTMUX-187), macOS

Ein durchgehendes Beispiel: zwei Projekte „geraet“ und „auswertung“, sechs Fenster, eine Familie, eine Prüfkette
und ein Auftrag, der sie durchläuft. Vorwissen ist nicht nötig. Rolle heißt: Was darf und soll eine Sitzung im
Projekt? Einzelheiten stehen in den beiden Zeilen **168** der Tabelle oben. Die Schritte bauen aufeinander auf.

**Vorbereitung (1 min).** In einem Terminal einfügen, `APP` auf den Bau setzen. Alles spielt in einem
Wegwerf-Ordner und einem eigenen Profil; die installierte App bleibt unberührt. `claude` ist darin eine
**Attrappe**, damit kein echter Agent startet. Der Block öffnet QTmux und legt fünf Fenster dazu an.

```bash
APP=<Pfad zum Bau>/qtmux.app
T=$(mktemp -d "$HOME/qtmux-rollen.XXXX"); mkdir -p "$T/bin" "$T/zdot"
printf '#!/bin/sh\necho "Attrappe, kein echter Agent"\nexec sleep 3600\n' > "$T/bin/claude"; chmod +x "$T/bin/claude"
printf 'export PATH="%s/bin:$PATH"\n' "$T" > "$T/zdot/.zshrc"
cat >> "$T/zdot/.zshrc" <<'ENDE'
ruf() { curl -s -m 10 -H 'Content-Type: application/json' -H 'Accept: application/json, text/event-stream' \
  -d "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"tools/call\",\"params\":{\"name\":\"$1\",\"arguments\":$2}}" \
  http://127.0.0.1:7352/mcp | cut -c1-300; echo; }
ENDE
for P in geraet auswertung; do
  git init -q -b main "$T/$P"
  git -C "$T/$P" -c user.name=Test -c user.email=test@example.org commit -q --allow-empty -m start
done
starten() { PATH="$T/bin:$PATH" ZDOTDIR="$T/zdot" QTMUX_PROFILE=owner-int QTMUX_MCP_PORT=7352 "$APP/Contents/MacOS/qtmux" & }
fenster() { curl -s -m 10 -o /dev/null -H 'Content-Type: application/json' -H 'Accept: application/json, text/event-stream' \
  -d "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"tools/call\",\"params\":{\"name\":\"create_session\",\"arguments\":{\"cwd\":\"$T/$1\"}}}" \
  http://127.0.0.1:7352/mcp || echo "Fenster fehlt: $1"; }
starten; sleep 6; for P in geraet geraet geraet auswertung auswertung; do fenster $P; done
```

Links stehen jetzt sechs Fenster: `#1` ohne Projekt, `#2` bis `#4` in „geraet“, `#5` und `#6` in
„auswertung“. Wer später nur noch `starten` eingibt, bekommt denselben Stand wieder. Gab es das Profil schon,
vorher den Block „Aufräumen“ am Ende ausführen.

**Projekte (3 min)**

1. **Durch alle Vorschläge:** Über der Liste „Ansehen …“. *Erwartet:* „geraet“, „Vorschlag 1 von 2 · noch 2 offen“.
   „Später“. *Erwartet:* Der Dialog bleibt offen, oben steht „„geraet“ ist zurückgestellt. Hier steht der nächste
   Vorschlag.“, darunter „auswertung“, „Vorschlag 2 von 2 · noch 1 offen“. Noch einmal „Später“ (die Knöpfe sind nach
   jedem Wechsel eine halbe Sekunde gesperrt). *Erwartet:* Der Dialog schließt, der Hinweis ist fort. Dann Ansicht ›
   „Projekt anlegen …“: Mit „‹“ und „›“ erreichen Sie wieder beide. „×“ oben rechts schließt, ohne etwas zu entscheiden.
2. **Erstes Projekt aus dem Rollen-Dialog:** Rechtsklick auf `#2` › „Rolle und Zugehörigkeit …“. *Erwartet:* „Noch gibt
   es kein Projekt. …“. „Projekt aus „geraet“ anlegen …“. *Erwartet:* Der Dialog gilt nur diesem Verzeichnis, ohne
   Blättern, mit „Abbrechen“ statt „Später“. „Projekt anlegen“. *Erwartet:* Der Rollen-Dialog ist zurück, „geraet“ ist
   gewählt. „Abbrechen“. Links steht der Kopf „geraet“ mit `#2` bis `#4`.
3. **Projekt im Rollen-Dialog wählen:** Rechtsklick auf `#1` › „Rolle und Zugehörigkeit …“ › „Gehört zu“ von „Kein
   Projekt“ auf „geraet“. *Erwartet:* Dort steht „geraet“, „Übernehmen“ ist frei. „Abbrechen“.
4. **Gruppe gegen Projekt:** Rechtsklick auf `#1` › „Neue Gruppe …“, Name „geraet“, Enter. *Erwartet:* Es öffnet sich
   **kein** Dialog. Links stehen zwei Köpfe „geraet“: einer mit dem Wort „Gruppe“, einer mit dem Kürzel im Kästchen.
   Kurz darauf steht oben „Passt zu Projekt: geraet“. „Ansehen …“. *Erwartet:* Das Häkchen „Zum vorhandenen Projekt
   „geraet“ hinzufügen, statt ein neues anzulegen“ ist **nicht** gesetzt, darunter steht „Nur der Name passt; …“.
   Häkchen setzen, „Hinzufügen“. *Erwartet:* `#1` steht im Projekt „geraet“, ein zweites „geraet“ gibt es nicht.

**Rollen und Familie (4 min)**

5. **Prüfprofil über den Wegweiser:** Rechtsklick auf `#2` › „Rolle und Zugehörigkeit …“ › „Reviewer“. *Erwartet:* Unter
   „Prüfprofil“ steht „Prüfprofile legen Sie in den Projekteinstellungen an.“ „Projekteinstellungen …“. *Erwartet:*
   Statt des Rollen-Dialogs stehen die „Projekteinstellungen · geraet“ da, rechts die Prüfprofile. „Prüfprofil
   hinzufügen“, „Sicherheit“ eintippen, „Speichern“. *Erwartet:* Der Rollen-Dialog ist zurück, „geraet“ und „Reviewer“
   sind noch gewählt. Bei „Prüfprofil“ „Sicherheit“ wählen, „Übernehmen“.
6. **Familie anlegen, füllen, auflösen:** Rechtsklick auf `#1` › „Rolle und Zugehörigkeit …“. *Erwartet:*
   „Meta-Coordinator“ ist gesperrt, darunter steht, dass es dafür eine Familie braucht. „Abbrechen“. Rechtsklick auf den
   Kopf „geraet“ › „Zu neuer Familie hinzufügen …“. *Erwartet:* „geraet“ ist schon angehakt. Name „Messplatz“,
   „Anlegen“. Ansicht › „Projekt anlegen …“, für „auswertung“ „Projekt anlegen“. ⌘⇧H öffnet die Übersicht: bis zur Karte
   „auswertung“ hinunterrollen, sie am oberen Rand anfassen und in den Rahmen „Messplatz“ ziehen, **noch nicht
   loslassen**. *Erwartet:* Der Rahmen ist gestrichelt, am Zeiger steht, was das Loslassen bewirkt. Loslassen: Die Karte
   steht im Rahmen. Esc. Rechtsklick auf `#1` › „Rolle und Zugehörigkeit …“, bei „Gehört zu“ „Familie Messplatz“, dann
   „Meta-Coordinator“, „Übernehmen“. *Erwartet:* `#1` steht unter dem Kopf „Messplatz“. Rechtsklick auf diesen Kopf ›
   „Familie auflösen …“. *Erwartet:* Die Rückfrage nennt beide Projekte und `#1` mit der Rolle. „Abbrechen“: nichts hat
   sich geändert. Noch einmal, „Familie auflösen“. *Erwartet:* Der Kopf „Messplatz“ ist fort, beide Projekte sind noch
   da, `#1` läuft weiter, ohne Projekt und Rolle.
7. **Rollen für den Auftrag:** `#1` › „Rolle und Zugehörigkeit …“ › „geraet“, „Coordinator“, „Übernehmen“. Ebenso `#3`
   als „Worker“. *Erwartet:* `#1` steht in „geraet“ oben, `#2` und `#3` eingerückt darunter, jeder mit eigenem Zeichen
   und eigener Farbe. `#4` bleibt noch ohne Rolle.

**Projekteinstellungen und Prüfkette (6 min)**

8. **Vom leeren Projekt zur Kette:** Rechtsklick auf den Kopf „geraet“ › „Projekteinstellungen …“. *Erwartet:* links der
   Weg eines Auftrags, rechts „Noch wird nichts geprüft“. „Test und Review anlegen“. *Erwartet:* Schritt 1 „Test“ warnt
   „kein Prüfer, hält alles an“, Schritt 2 „Review“ nennt „Reviewer #2“. Rechts bei „Test“ „Vorlage einsetzen“.
9. **Prüfer besorgen:** Rechts „Sitzung zum Tester machen …“ › `#4`. *Erwartet:* Der Rollen-Dialog mit „geraet“ und
   „Tester“ vorbelegt. „Übernehmen“. *Erwartet:* Die Projekteinstellungen sind zurück, die Vorlage steht noch da, und die
   Warnung ist fort. „Speichern“.
10. **Ein Auftrag durchläuft die Kette:** Diese Zeilen je in das genannte Fenster:

    | Fenster | Zeile |
    |---|---|
    | `#1` | `ruf task_assign '{"to":3,"title":"Messwerte"}'` |
    | `#3` | `ruf task_report '{"task":"A-1","state":"in-progress"}'` |
    | `#3` | `ruf task_report '{"task":"A-1","state":"in-review","commit":"abcdef0123456789"}'` |
    | `#4` | `ruf task_verdict '{"task":"A-1","gate":"Test","commit":"abcdef0123456789","verdict":"passed","finding":"12 Tests"}'` |

    ⌘⇧H, rechts unter „Wartende Prüfungen“ den Pfeil vor `A-1` anklicken. *Erwartet:* „Test“ bestanden mit `#4`, Uhrzeit
    und „12 Tests“, „Review“ offen; „Prüfanweisung“ bei „Test“ zeigt die Vorlage. Esc. In den Projekteinstellungen die
    Prüfanweisung von „Test“ ändern, mit Enter eine zweite Zeile (Enter macht hier nur eine neue Zeile), „Speichern“.
    In der Übersicht `A-1` wieder aufklappen.
    *Erwartet:* Bei „Test“ heißt es nun „Prüfanweisung, nach der geurteilt wurde“, und darunter steht die alte.
11. **Folgen vor dem Speichern:** Projekteinstellungen, links „Review“, rechts „Entfernen“. *Erwartet:* Die Zeile bleibt
    durchgestrichen mit „Rückgängig“, unten steht „Schwere Folge: Aufträge gelten sofort als freigegeben.“ „Folgen
    ansehen …“ **doppelklicken**. *Erwartet:* Die Folgenseite nennt `A-1`; gespeichert ist nichts, „Trotzdem speichern“
    ist gesperrt, bis das Häkchen sitzt. „Zurück“, „Rückgängig“. *Erwartet:* „Keine Änderungen.“ Dann „Prüfschritt
    hinzufügen“ › „Review“, rechts bei „Wer das Review machen darf“ „Neues Prüfprofil …“. „Abbrechen“ im Kasten nimmt ihn
    fort. Noch einmal „Neues Prüfprofil …“, „Funk“ eintippen und links „Test“ anklicken. *Erwartet:* Am neuen Schritt steht
    „neues Prüfprofil angefangen“, „Speichern“ ist gesperrt. Links Schritt 2 „Review“, rechts dort „Neues Prüfprofil …“.
    *Erwartet:* Der Dialog springt zum neuen Schritt zurück, „Funk“ steht noch da, und was Sie jetzt tippen, landet im
    Namen. „Anlegen und verlangen“. *Erwartet:* „Schwere Folge: Mindestens ein Prüfschritt hat danach keinen Prüfer.“
    „Abbrechen“, „Verwerfen“.
12. **Nichts geht still verloren:** Projekteinstellungen, bei „Test“ den Namen ändern, dann neben den Dialog klicken.
    *Erwartet:* Unten „Änderungen verwerfen?“, der Dialog bleibt. Esc bearbeitet weiter. ⌘Q: *Erwartet:* dieselbe
    Rückfrage, QTmux läuft weiter. „Verwerfen“ schließt den Dialog. Ein zweites ⌘Q fragt wie immer nach dem Beenden:
    „Abbrechen“.
13. **Nur mit Tasten:** Projekteinstellungen. ↓ und ↑ wählen links, Alt+↓ und Alt+↑ verschieben, Entf entfernt, Enter auf
    der durchgestrichenen Zeile holt sie zurück. Tab geht nach rechts. Mit der Maus „Test“ nach unten ziehen: Esc beim Ziehen bricht nur das
    Ziehen ab, Loslassen verschiebt. „Abbrechen“, „Verwerfen“.

**Kleines Fenster (1 min)**

14. Das Fenster so klein ziehen, wie es geht. *Erwartet:* Bei etwa 720 × 620 ist Schluss (auf einem kleineren Bildschirm
    früher). Projekteinstellungen: beide Spalten, die Knöpfe unten ganz im Bild, rechts lässt sich rollen. Ebenso `#3` › „Rolle und Zugehörigkeit …“ und
    Datei › Neu › die SSH-Verbindung. **Darauf achten:** Erscheinen beim Rollen lose Rollenzeichen (Raute, Quadrat,
    Dreieck) neben den Knöpfen oder über dem Titel? Erwartet ist nein. Ohne Grafikbeschleunigung treten sie auf; mit
    Beschleunigung, also hier, ist es **ungemessen**. Bitte das Ergebnis notieren, so oder so.

**Kleines Fenster: Leisten und Seitenleiste (5 min, QTMUX-204)**

Einmal im hellen, einmal im dunklen Design (Klick auf „Hell“ bzw. „Dunkel“ unten rechts).

a. Das Fenster von breit (etwa 1400) nach schmal ziehen und zurück. *Erwartet:* Unten und oben weichen Anzeigen und Knöpfe
   nacheinander, ohne Sprung hin und her, nichts ragt hinaus. Zuerst schrumpft das Suchfeld, dann wird es zum Knopf. Beim
   Verbreitern kommt alles wieder. Unter 720 Punkte kommt man nur auf einem kleinen Bildschirm.
b. Beide Mehr-Knöpfe (⋯) anklicken. *Erwartet:* Unten stehen ALLE Anzeigen, oben nur die gewichenen Knöpfe. Nach Esc landet
   Tippen wieder im Terminal. Das Zahnrad an „MCP-Server“ öffnet die Einstellungen und schaltet nichts um.
c. In zwei Terminals `(sleep 2; printf '\033]133;D;1\007') &` eingeben und zwei Sekunden warten. *Erwartet:* Unten steht
   „2 Fehler“; jeder Klick darauf wechselt zum nächsten, Tippen landet im gezeigten Terminal. („wartet“ meldet nur ein Agent.)
d. In einem Terminal ein Programm laufen lassen (`top`), dann das Fenster schmal ziehen. *Erwartet:* Die Seitenleiste klappt von
   selbst ein, das Programm läuft weiter und zeichnet sich richtig; breit klappt sie wieder auf.
e. ⌘K, „Statusleiste mit der Tastatur bedienen“. *Erwartet:* ein Rahmen um die erste Meldung; ← und → wandern, Enter wirkt wie
   ein Klick, Tab geht ins Terminal, Esc ebenso. ⌘K, „Kopfleiste mit der Tastatur bedienen“, dann Tab: Seitenleiste, noch
   einmal Tab: Statusleiste.
f. Im Terminal `ls ` tippen und Tab drücken. *Erwartet:* Die Shell ergänzt; der Fokus bleibt im Terminal.

**Nur am echten Fenster zu sehen:** ob das Ziehen flüssig bleibt, ob VoiceOver (⌘F5) die Namen und die Ansage „1 Sitzung wartet auf
Eingabe“ wirklich spricht, und unter Windows und Linux die Menütaste. Alles andere fahren `test_overviewmain` (Fälle
`bothBarsGiveWayAndComeBack`, `clicksGoToTheNextSuchSession`, `theBarsByKeyboard`, `heldKeysAndTheBars`), `test_sidebarmain`, `test_statusbarqml` und
`test_headerbarqml` ohne Bildschirm nach.

**Was der Test davon abdeckt:** `test_overviewmain_recipe` geht die Schritte 1 bis 14 in dieser Reihenfolge durch, mit
Klicks, Rad und Tasten im Fenster ohne Bildschirm. An diesen Stellen tut er etwas anderes als Sie:

- **Vorbereitung:** Fenster, Ordner und Fenstergröße entstehen im Code, die Suche nach Vorschlägen stößt er selbst an.
- **Menüs:** „Projekt anlegen …“ in der Menüleiste und ⌘Q löst er direkt aus, ebenso öffnet und schließt er die Übersicht
  ohne ⌘⇧H und Esc. Das Menü eines Kopfes schiebt er in die Mitte.
- **Schritt 10:** Er meldet direkt ans Auftragsbuch. Die `ruf`-Zeilen und der Vorbereitungsblock sind einzeln in einer
  eigenen Instanz gefahren.
- **Schritt 14:** Die Größe setzt er im Code. Die SSH-Verbindung misst `everyDialogFitsTheSmallestWindow`; nach losen
  Rollenzeichen sieht niemand.
- **Ohne aktives Fenster** (kommt auf dem Windows-Runner vor) fehlen Tippen und Tasten. Der Test endet dann als „SKIP“ und
  zählt auf, was fehlt; unter macOS und Linux ist das ein Fehler.

**Wer noch Zeit hat**

- **Ziehen in der Seitenleiste:** `#5` auf „geraet“ ziehen, **noch nicht loslassen**: Unten in der Leiste steht, was
  geschieht. Esc bricht ab. Noch einmal ziehen und loslassen: Der Dialog geht mit „geraet“ vorbelegt auf. „Abbrechen“.
- **Übersicht:** Aus „Rolle zuweisen“ das Zeichen „Coordinator“ auf die Karte von `#3` ziehen: „Nicht möglich: …“,
  Loslassen ändert nichts. Filter „Tester“, „Alles einklappen“, Zoom kleiner und größer.
- **Tasten hinter dem Dialog:** Rechtsklick auf `#3` › „Rolle und Zugehörigkeit …“. Bei **offenem** Dialog in der
  Menüleiste Datei › Neue Session, dann `abc` tippen. Esc: In keinem Terminal steht `abc`.
- **Vorleseprogramm:** VoiceOver mit ⌘F5. In den Projekteinstellungen liest es links „Prüfschritt 1 von 2: Test, Test,
  Prüfer: …“. Nur am Code geprüft, noch nie gehört.
- Dunkles Design und Englisch einstellen und Übersicht samt Dialogen noch einmal ansehen. QTmux beenden, `starten`:
  Projekte, Rollen und eingeklappte Köpfe sind wieder da.

**Aufräumen** (QTmux vorher beenden):

```bash
defaults delete com.qtmux.QTmux-owner-int
rm -rf "$HOME/Library/Application Support/QTmux/QTmux-owner-int" "$T"
```

## Design 1a/2a — was der Durchklick zusätzlich abdecken muss

Über die Zeilen 106–121 hinaus, weil es **keine** eigene Ticketzeile hat:

- die macOS-**nativen Menüs**: Fenster-Menü Minimieren/Zoomen **ohne** Cocoa-Dublette; sechs
  Menüs mit „Einstellungen …" im **Datei**-Menü (macOS-Rollen kennt QtQuick.Controls nicht);
  Kürzel **Cmd+B** Seitenleiste und **Cmd+A** „Alles auswählen" — Letzteres darf das Terminal
  **nicht kapern** und muss `tst_hotkeys::defaultsAreConflictFree` grün halten.
- **Flyout, Statusleiste, Einstellungsfenster und `App.reduceMotion`** in **beiden** Designs.
- Menü-Icons fehlen nativ = QTMUX-13 (deferred) — **kein neuer Fehler**.
- **Export/Import durch die echten Dateidialoge** ist auf keiner Maschine automatisierbar
  (Logik im Unit-Test bewiesen, Dialog-Öffnen per Screenshot) → gehört zwingend hierher.

## Sicht speichern und wiederherstellen (QTMUX-210), macOS

Isolierte Instanz (`QTMUX_PROFILE=sicht QTMUX_MCP_PORT=7346`), zwei Fenster, eines geteilt, mit Namen und Gruppe.

1. Ansicht › Sicht speichern …: Name eintragen, Enter. Es kommt keine weitere Frage.
2. Dasselbe noch einmal mit demselben Namen: Der Dialog fragt; Enter bricht ab, nur „Ersetzen“ ersetzt.
3. Das geteilte Fenster schließen, Schriftgröße ändern, in den Einstellungen „Vor mehrzeiligem Einfügen warnen“ umschalten.
4. Ansicht › Sichten … › Wiederherstellen …: Die Vorschau nennt, was läuft und was angelegt wird. Das Warnen beim Einfügen steht
   einzeln da, ohne Häkchen.
5. „Wiederherstellen“: Das Fenster ist mit Teilung, Namen und Gruppe zurück, die Schriftgröße auch, das Warnen beim Einfügen nicht.
   Die übrigen Sitzungen liefen durch.
6. Noch einmal wiederherstellen: „wird angelegt: 0“.

Mitnehmen auf einen anderen Rechner; ein zweites Profil (`QTMUX_PROFILE=sicht2`) genügt dafür:

7. Mit einem Projekt und einem Agenten eine Sicht speichern, dann Ansicht › Sichten … › Als Datei sichern …: Der Dialog sagt, was in der Datei steht.
8. Im zweiten Profil Aus Datei einlesen …: Die Sicht steht in der Liste, geschehen ist sonst nichts.
9. Wiederherstellen …: Programme, Startzeilen und SSH-Ziele stehen im Wortlaut da. „Wiederherstellen“ geht erst nach dem Häkchen ganz unten.
10. Fehlt ein Ordner: „Ordner wählen …“, „Ersetzen“. Die Zahlen oben ändern sich, das Häkchen unten ist wieder weg.
11. Das Projekt ankreuzen: Prüfschritte und Verzeichnisse stehen da. Nach dem Wiederherstellen ist es in der Übersicht, mit Rollen.

Die Dateidialoge selbst sind nur hier zu sehen; die Tests rufen dahinter auf.

## Offen je Ticket (aus der `CLAUDE.md`, 2026-12-25)

**Offen je Ticket.** Alle sind umgesetzt und selbst verifiziert; die Mechanik steht in der
Feature-Referenz, die Rezepte in den Tabellen dieser Datei.
- **QTMUX-160** (Vertrag V2, 1.10.0): Selbst-Ersetzen wirkt erst ab dem Update danach, am echten
  Rechner nicht gesehen. **QTMUX-161**: Szene-15-Skips mit Hub 0.8.1 zurückgenommen.
- **QTMUX-40, 154, 155** (OSC 8, umbrochene Links, Kopieren unter ConPTY; 1.9.12): Owner-Abnahme.
  Weiter offen: Die Kopier-Regel ist einzeln nicht entschieden (ausgeliefert ist „so lassen“);
  ein neueres ConPTY mitliefern, das die Ausgabe durchreicht (nicht gemessen). Am echten Fenster
  ist nichts davon gesehen.
- **QTMUX-157** (Vorrang der Eingabe, `send_message`; 1.9.14): Owner-Abnahme am echten Fenster
  (QTmux kann keine Tasten des Menschen nachstellen). Der SessionStart-Hook
  `qtmux-inbox.sh` ist beim Owner eingetragen (nachgesehen 2026-12-25). Das Rahmenformat des
  Sitzungs-Sockets ist undokumentiert und an Claude Code 2.1.323 belegt; an 2.1.358 kam eine
  Nachricht an (am Bildschirm gelesen, 2026-12-25). Nach einem
  Claude-Code-Update die Probe (c) aus der Abnahme fahren. Folgeticket **QTMUX-158** (Windows über
  Named Pipe, Zustellbeleg, Empfänger mit freien Rechten).
- **QTMUX-151 §8.4** (Rückfrage vor ausführbaren Dateien; 1.9.13): Der Dialog ist am echten
  Fenster nie gesehen. Die Umkehrung (Erlaubnisliste) ist **QTMUX-156**, nicht umgesetzt.
- **QTMUX-150…152** (Auswahl, Links, Netzpfade; 1.9.11): Das zeitweise Versagen von Strg-Klick
  ist unter Windows nicht am echten Desktop reproduziert. Nebenbefund: Die Scrollback-Suche
  (`absLineText`) setzt Treffer hinter Emoji daneben, `m_matches` rutschen an der
  Scrollback-Grenze.
- **QTMUX-153** (Artefakte bei Windows + Clink + Resize): Ursache ist Claude Codes klassischer
  Renderer. Empfehlung: `/tui fullscreen` beim Owner messen, mit neuem Verlauf.
- **QTMUX-149** (ConPTY-Reflow; 1.9.10): Owner-Test unter Windows. Symptom „Auto-Copy“: Einzeltest
  beim Owner mit `set CLAUDE_CODE_NO_FLICKER=1`, dann `claude`.
- **QTMUX-147**: Ob Windows eine offen gehaltene Datei ersetzt oder ablehnt, steht nicht im
  CI-Log; gemessen ist nur „keine Hänger, kein Rest“.
- **Kandidaten, nicht beauftragt:** `AppComboBox` ohne eigenen Disabled-Zustand (QTMUX-145) ·
  harter CRT-Riegel in `installer/build-msi.ps1` nach RAFTNG-Vorlage RAF-181.

Offen aus 1.9.7: ob die TCC-Ordnerdialoge nach dem Owner-Update wirklich nur noch EINMAL
kamen, ist erst am Owner-Update 1.9.7 → 1.9.8 am lebenden Objekt belegbar (die DR ist in
beiden Releases identisch gemessen; kommen die Dialoge doch, ist das ein Befund).
Offen aus 1.9.6: QTMUX-138 unter Windows/Linux — der echte Explorer-/D-Bus-Aufruf ist nur per
Befehlstest + CI belegt, nicht am lebenden Objekt (Rezept `docs/owner-abnahmen.md`); das
Windows-Icon im Startmenü/Explorer nach echter MSI-Installation ist nur am Paketinhalt
gemessen, nicht angesehen.

## Zwei Punkte, die keine Ticket-Zeile sind

- **QTMUX-127, Restarbeit:** die Sichtprüfung der Einstellungsseite in beiden Designs (das
  Prefs-Fenster ist auf macOS mit `--screenshot` prinzipiell nicht greifbar — eigenes
  `Window`) und die **pf-Installation auf dem Zielrechner**: `sudo` verlangt hier ein
  Passwort, das Skript ist fertig und trocken geprüft (`pfctl -n -f` sauber), aber nicht
  geladen. Die Application Firewall ist auf dieser Maschine aus (`State = 0`).
- **Aus der Architektur-Vollanalyse:** `Theme.accentText` statt hartem Weiß (6 Stellen) —
  die Sichtprüfung in beiden Designs steht aus (sichtbar wird der Unterschied erst bei
  Schemata mit hellem ANSI-Blau).

Zum ungeprüften Nebenbefund an QTMUX-100 (Drag auf Zeile 0 bei gescrollter Liste) siehe
den Abschnitt „Arbeitsstand" in der `CLAUDE.md` — dort werden die offenen Fäden geführt.
