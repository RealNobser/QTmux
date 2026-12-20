# Messrunde: Wiederherstellung nach dem Neustart (Stufe 0, QTMUX-165)

Gemessen am 2026-12-19 auf macOS an QTmux `1.11.1+3351809` (Debug-Bau in eigenem Verzeichnis)
und Claude Code 2.1.353. Zielbild und Einordnung: [Zielbild.md](Zielbild.md).

## Ergebnis in Kürze

- Die im Code gelesenen Ursachen sind alle bestätigt, eine Annahme der Doku ist widerlegt
  (Erkennung über `send_text`, siehe M3).
- Das vom Anwender beschriebene Bild ist mit echtem Claude Code nachgestellt: Von drei Sitzungen
  im selben Ordner bekamen nach dem Neustart zwei dasselbe Gespräch (samt Namen und Farbe der
  einen), die dritte startete gar nicht.
- Der Ausweg trägt: Setzt man ein Gespräch gezielt über seine Kennung fort, bringt Claude Code
  Gespräch, Namen, Farbe und Modell selbst zurück. QTmux muss dafür je Pane die richtige Kennung
  kennen und die Startzeile sauber halten. Die Kennung lässt sich beim Start vorgeben, und ein
  Hook bekommt sie bei jedem Wechsel geliefert.

## Aufbau

- Isolierte Instanz ohne Fenster (`QT_QPA_PLATFORM=offscreen`), eigenes Profil
  (`QTMUX_PROFILE`), eigener Port (`QTMUX_MCP_PORT`), gestartet mit leerer Umgebung (`env -i`),
  damit keine Variable einer umgebenden Agenten-Sitzung hineinreicht. Vor jedem Lauf geprüft,
  dass der Port der eigenen PID gehört. Eine produktive Instanz wurde nicht berührt.
- Einstellungen wie beim Anwender: Agenten wiederherstellen an, „jüngste im Verzeichnis“
  (`window/restoreAgents`, `window/resumeAgentMode = 1`), Layout wiederherstellen.
- Wegwerf-Git-Projekt; alle Agenten-Sitzungen im selben Verzeichnis.
- Zwei Messfühler:
  - **Stub-Agent:** eine ausführbare Datei mit dem Namen eines Agenten der Registry, über den
    absoluten Pfad aufgerufen. Sie meldet PID, Verzeichnis und Argumente und bleibt stehen. Eine
    neue PID nach dem Neustart belegt einen echten Neustart.
  - **Echtes Claude Code** ohne MCP-Anbindung (`--strict-mcp-config`), mit einem
    SessionStart-Hook im Projekt, der seine Standardeingabe und ausgewählte Umgebungsvariablen
    in eine Datei schreibt.
- Sauberes Ende per SIGTERM an die eigene PID, hartes Ende per SIGKILL. Der gespeicherte Stand
  wurde mit `defaults export` gelesen, nicht aus der Datei.

## Messungen an QTmux (Stub-Agent)

| Nr. | Was | Ergebnis |
|---|---|---|
| M1 | Start getippt (`send_keys`) | Als Agent erkannt, Startzeile gespeichert. |
| M2 | Start über `create_session` mit `program` | Nicht als Agent erkannt. Nach dem Neustart frischer Start ohne Fortsetzung. |
| M3 | Start über `send_text` | Als Agent erkannt. Die Notiz in der `CLAUDE.md`, `send_text` werde nicht erkannt, trifft auf diesen Stand nicht zu. |
| M4 | Start über `create_session` mit `loginScript` | Nicht erkannt, nichts gespeichert. Nach dem Neustart eine nackte Shell. |
| M5 | Im laufenden Agenten eine Promptzeile „claude soll …“ | Gespeicherte Startzeile überschrieben. Nach dem Neustart setzte QTmux `claude --continue soll …` ab: Statt des Stubs startete das **echte** Claude Code aus dem Suchpfad, mit dem Prompttext als Argument. |
| M6 | Im laufenden Agenten eine Promptzeile „agent hilf …“ | Sitzung wurde zu „Cursor“ (Alias `agent`). Nach dem Neustart `agent hilf …`, „command not found“. |
| M7 | Agent beendet (Eingabeende), dann QTmux beendet | Agent blieb gespeichert und wurde nach dem Neustart wieder gestartet. |
| M8 | Getippt mit eigenem `--resume` | Nach dem Neustart `--continue --resume`. |
| M9 | Mehrere Agenten im selben Ordner | Jeder bekam `--continue`. |
| M10 | Hartes Ende | Zurück kam der Stand des letzten sauberen Endes; spätere Änderungen (hier Gruppenzuordnungen) fehlten. |
| M11 | Sitzungsnummern | Nach dem Neustart neu vergeben (Window 4 trug vorher Sitzung 4, danach Sitzung 3). Window- und Pane-Kennung, Reihenfolge und Gruppen blieben stabil. |
| M12 | Gruppe mit Leerzeichen am Namensende (`set_window_group`, „Team “ neben „Team“) | Zweite Gruppe mit gleich aussehendem Namen. `WindowModel::setWindowGroup` vergleicht den gekürzten Namen, setzt aber den ungekürzten. |

Zu M12: Damit ist ein Weg zu zwei gleichnamigen Gruppen belegt. Ob es der Weg war, auf dem sie
beim Anwender entstanden sind, ist offen; die Gruppenordnung selbst überstand in dieser Messung
jeden Neustart unverändert.

## Messungen an Claude Code

| Nr. | Was | Ergebnis |
|---|---|---|
| C1 | `--session-id <uuid>` beim Start | Das Gespräch trägt genau diese Kennung (Hook und Dateiname). |
| C2 | SessionStart-Hook | Bekommt auf der Standardeingabe `session_id`, `transcript_path`, `cwd`, `source` und beim Start `model`; in der Umgebung `CLAUDE_CODE_SESSION_ID`, dazu die von QTmux gesetzten `QTMUX_SESSION_ID` und `QTMUX_MCP_PORT`. |
| C3 | `/clear` | Neue Kennung, Hook mit `source = clear`, ohne `model`. Die neue Gesprächsdatei trägt keinen Farbeintrag. |
| C4 | `/compact` | Kennung bleibt, Hook mit `source = compact`. |
| C5 | `/color`, `/rename` | Stehen als Einträge in der Gesprächsdatei (`agent-color`, `agent-name`, `custom-title`). |
| C6 | Neustart von QTmux mit drei Sitzungen im selben Ordner, Vorgabe „jüngste im Verzeichnis“ | Zwei Sitzungen öffneten dasselbe Gespräch, beide mit dessen Namen. Eine davon hatte vorher ein anderes Modell, eine andere Farbe und ein geleertes Gespräch. Claude Code meldete in der einen „another connection took over this session“. |
| C7 | Dieselbe Runde, Sitzung mit getipptem `--session-id` | `claude --continue --session-id …` endet mit „--session-id with --continue or --resume also needs --fork-session“. Die Sitzung blieb als Shell stehen. |
| C8 | `--resume <kennung>` ohne `--model`, je Gespräch einzeln | Jede Sitzung bekam ihr eigenes Gespräch mit Namen. Das Modell kam zurück (Haiku bzw. Sonnet in der Kopfzeile). Der Hook meldet beim Fortsetzen `source = resume` ohne `model`. |
| C9 | Farbe nach `--resume <kennung>` | Zurück: Die Linie der Eingabe trug je Gespräch eine eigene Farbe (Rohbytes mitgeschnitten: 256-Farben-Codes 110, 203 und 35 für Blau, Rot, Grün). |
| C10 | `--resume` mit einer Kennung, die es nicht gibt (2026-12-20) | Eine Zeile „No conversation found with session ID: …“, Ende mit Rückgabewert 1, kein Hook. Die Sitzung steht wieder an der Shell. |
| C11 | Start mit `--session-id <uuid>`, keine einzige Anfrage, `/exit`, dann `--resume <uuid>` (2026-12-20) | Es entsteht keine Gesprächsdatei; das Fortsetzen endet wie C10. Eine vorgegebene Kennung lässt sich also erst fortsetzen, wenn das Gespräch mindestens eine Anfrage trägt. |

## Nicht gemessen

- Effort und Rechte-Modus nach dem Fortsetzen.
- Der Dialog „Resume this conversation?“ (trat bei frischen, kurzen Gesprächen nicht auf).
- Andere Agenten: Codex und Gemini sind auf dem Messrechner nicht installiert.
- Windows und Linux.
- Ob die Farbe nach `/clear` in der laufenden Sitzung sichtbar bleibt (gemessen ist nur, dass
  die neue Gesprächsdatei keinen Farbeintrag hat).

## Folgen für Stufe 1

1. Die Kennung je Pane ist der Schlüssel. Zwei Wege, beide gemessen: QTmux gibt sie beim Start
   vor (C1), und ein Hook meldet sie bei Start, Fortsetzen, `/clear` und Verdichten (C2 bis C4).
   Der Hook kennt dabei auch die Sitzung und den Port von QTmux.
2. Mit der Kennung genügt `--resume <kennung>`: Gespräch, Name, Farbe und Modell kommen von
   Claude Code selbst zurück (C8, C9). QTmux muss Farbe und Namen dafür nicht nachsetzen. Führen
   muss es sie trotzdem, sobald die Rolle die Farbe vorgibt und nach `/clear` (C3).
3. Das Modell meldet der Hook nur beim Start, nicht beim Fortsetzen (C8). Der Steckbrief hält
   den zuletzt gemeldeten Wert.
4. Die Startzeile muss vor dem Speichern bereinigt werden: eigene Fortsetzungsargumente und eine
   vorgegebene Kennung dürfen nicht mit der Vorlage zusammentreffen (M8, C7).
5. Die Erkennung darf nur am Shell-Prompt laufen und muss das Ende des Agenten sehen (M5 bis
   M7). M5 ist mehr als ein Schönheitsfehler: Ein Neustart kann einen alten Prompttext als
   Argument an einen frisch gestarteten Agenten geben.
6. Starts über `program` und `loginScript` müssen als Agent erfasst werden (M2, M4); so würde
   ein Coordinator seine Worker starten.
7. Laufendes Speichern (M10) und eine dauerhafte Sitzungskennung (M11) bleiben nötig.
8. Gruppenname beim Setzen kürzen (M12); mit Projekten als eigenem Objekt entfällt die Klasse.

## Nachmessung nach der ersten Tranche von Stufe 1 (2026-12-20)

Stand: Arbeitsbaum auf `e19ee1d` mit den Änderungen der ersten Tranche (Build-ID der
Messinstanz `1.11.1+e19ee1d-dirty`), eigenes Profil, eigener Port, kein Fenster. Agent ist die
Attrappe unter absolutem Pfad; Modus „gemeldete Sitzung“, Wiederherstellung der Agenten ein.
Fünf Sitzungen im selben Ordner.

| Fall | Vorher | Jetzt gemessen |
|---|---|---|
| Start getippt (`send_text`), danach zwei Promptzeilen, die mit einem Agentennamen beginnen (M5, M6) | Startzeile überschrieben, Agent umbenannt | aufbewahrt bleibt `… --model eins` |
| Start über `program` (M2) | nicht erkannt | erkannt, Programmzeile aufbewahrt |
| Start über `loginScript` (M4) | nicht erkannt | erkannt, Zeile aufbewahrt |
| Agent beendet, dann QTmux neu gestartet (M7) | Agent wird wieder gestartet | Sitzung kommt als Shell zurück |
| Start mit `--continue` getippt (M8) | `--continue` bleibt in der Zeile | aufbewahrt ohne `--continue` |
| Erster Neustart | alle im Ordner bekommen dasselbe Gespräch (C6) oder starten ohne Kennung | jeder der vier Agenten startet mit eigener `--session-id` |
| Zweiter Neustart | – | jeder startet mit `--resume` und genau seiner Kennung; die aufbewahrten Zeilen sind unverändert |

Am echten Claude Code gemessen ist dabei nur eines, und zwar ungeplant: Nach dem Ende von
Claude Code (im Dialog zur Vertrauensfrage verlassen) fiel die Sitzung von selbst auf die Shell
zurück, Titel und Agent waren fort. Die Kette aus Vorgabe der Kennung und Fortsetzen ist mit
der Attrappe belegt; dass Claude Code beide Argumente so annimmt, steht oben unter C1, C8, C9.

**Mit dem Hook am echten Claude Code** (2.1.353, Modell Haiku, `--strict-mcp-config`, Hook
`qtmux-agent-session.sh` nur im Wegwerf-Projekt eingetragen):

| Schritt | Gemessen |
|---|---|
| Start in einer Shell-Sitzung | Sitzung trägt die Kennung und das Modell, deckungsgleich mit der Eingabe des Hooks (`source: startup`) |
| Anfrage „ALPHA“, dann `/clear` | Kennung wechselt (`source: clear`), das Modell bleibt stehen |
| Anfrage „BETA“, QTmux sauber beendet | gespeichert: Startzeile ohne Kennung, die zweite Kennung, das Modell |
| QTmux neu gestartet | Claude Code startet mit `--resume` und der zweiten Kennung; im Verlauf steht „BETA“, nicht „ALPHA“ (`source: resume`) |
| `/exit` | Sitzung fällt auf die Shell zurück, Agent und Kennung sind fort |

Gegenproben: 14 weitere Verschlechterungen an Meldung, Prüfung der Kennung und Skript, je rot;
die Ablehnung im Skript ist getrennt von der des Servers gemessen (Mitschnitt-Server, der
alles annähme).

Gegenproben: 19 gezielte Verschlechterungen an den neuen Stellen (Regeln, Vordergrund-Messung,
Startskript, Marken, Bereinigung, gespeicherter Stand, Programm-Agent, fremdes Programm im
Vordergrund), dazu drei an Gruppen und Startzeile; jede macht mindestens einen Test rot.

Nicht gemessen: Windows und Linux (auch nicht gebaut) · der Weg über die Marken der
Shell-Integration an einer echten ConPTY-Sitzung · Codex und andere Agenten · hartes Ende von
QTmux (gespeichert wird weiter nur beim sauberen Beenden, M10).

⚠️ Falle der Messung: In einer Shell-Sitzung findet die Shell des Benutzers den echten Agenten,
auch wenn die Attrappe im Suchpfad der Instanz vorn steht (die Startdateien der Shell ordnen
den Pfad neu). Die Attrappe deshalb mit absolutem Pfad aufrufen.

## Nachmessung: Umstellung der Einstellung und gescheitertes Fortsetzen (2026-12-20)

Stand: Zweig `rollen-stufe1`, Arbeitsbaum auf `00ac16a` mit den Änderungen dazu (Build-ID der
Messinstanz `1.11.1+00ac16a-dirty`), sonst wie oben. Die Attrappe endet auf Wunsch bei
`--resume` wie Claude Code in C10 (eine Zeile, Rückgabewert 1).

| Fall | Gemessen |
|---|---|
| Profil mit gespeichertem „jüngste im Verzeichnis“, erster Start | Einstellung steht danach auf „gemeldete Sitzung“, der Merker der Umstellung ist gesetzt |
| Derselbe Start, ein Agent ohne Kennung allein in seinem Verzeichnis | startet mit `--continue` |
| Derselbe Start, zwei Agenten ohne Kennung in einem Verzeichnis, in dem weitere stehen | jeder startet mit eigener `--session-id` |
| Derselbe Start, Agent mit bekannter Kennung | startet mit `--resume` und seiner Kennung |
| Nächster Start, der Agent von oben weiter ohne Kennung | Übergang verbraucht: startet mit `--session-id` |
| Profil, das schon „gemeldete Sitzung“ trug | bleibt, kein Übergang |
| Fortsetzen scheitert, Agent in der Shell gestartet (fünf Sitzungen) | je eine Zeile `--session-id` mit DERSELBEN Kennung, der Agent läuft, die Kennung steht weiter am Pane |
| Fortsetzen scheitert, Agent ist das Programm der Sitzung | vor der Änderung: der Pane verschwand. Danach: der Pane bleibt, das Programm startet einmal mit `--session-id` und derselben Kennung |
| Echtes Claude Code 2.1.353: Start getippt, Hook meldet die Kennung, keine Anfrage, QTmux neu gestartet | `--resume <kennung>` → „No conversation found with session ID“ → von QTmux abgesetzt `--session-id <kennung>`, Claude Code läuft; der Hook meldet dieselbe Kennung ein zweites Mal mit `source: startup` |
| Danach `/exit` | Sitzung fällt auf die Shell zurück, kein weiterer Versuch |

Gegenproben: 34 gezielte Verschlechterungen (Plan, Umstellung, Übergang, Versuch nach Eingabe
oder zu spät, zweiter Versuch, Ersatzprogramm nach gewolltem Ende und beim Abbau), jede macht
mindestens einen Test rot; drei davon erst, nachdem der fehlende Testfall ergänzt war.

**Aufrufer-Identität über MCP** (Arbeitsbaum auf `3bd2a52` mit der Änderung dazu): Aus einer
Shell-Sitzung der Messinstanz heraus, per `curl`, `set_agent_session` gerufen.

| Aufruf aus Sitzung 7 | Gemessen |
|---|---|
| mit `sessionId` 1 (fremd) | abgelehnt: „passt nicht zum Aufrufer: Diese Verbindung gehört zu Session 7“; Sitzung 1 unverändert |
| mit `sessionId` 7 (eigen) | angenommen |
| ohne `sessionId` | angenommen, für Sitzung 7 |
| von einem Prozess außerhalb jeder Sitzung der Instanz, mit `sessionId` 1 | angenommen, wie bisher |

Sieben Gegenproben dazu (Regel, Ablehnung im Server, je ein vergessenes Werkzeug, der
Long-Poll), jede rot.

**Dauerhafte Sitzungskennung** (Arbeitsbaum auf `6d065f2` mit der Änderung dazu): Profil mit
acht Sitzungen aus einem Stand ohne `sessionUid`. Erster Start: acht verschiedene Kennungen.
Zweiter und dritter Start: je Sitzung dieselbe Kennung wie im Lauf davor, keine doppelt. In
der Shell von Sitzung 7 steht in beiden Läufen dieselbe `QTMUX_SESSION_UID`, wie
`list_sessions` sie als `uid` nennt. Acht Gegenproben (Kennung ungeprüft übernommen, Prüfung
zu lasch, nicht verbraucht, doppelt vergeben, nicht gespeichert, nicht in der Umgebung, nie
übernommen, leer ab Werk), jede rot; „nicht verbraucht“ erst, nachdem der Testfall dazu
ergänzt war.

**Laufend speichern** (Arbeitsbaum auf `79fb7de` mit der Änderung dazu), Profil mit acht
Windows, dessen Stand noch ohne Versionsfeld gespeichert war:

| Schritt | Gemessen |
|---|---|
| 1 s nach dem Start | Stand unverändert, keine Sicherung |
| 7 s nach dem Start | `windows/schema` = 2; Sicherung `restore-backup-schema1.json` mit acht Windows und dem alten `nextPaneId` |
| neues Window, 4 s warten, hartes Ende (`SIGKILL`) | gespeichert sind neun Windows |
| Neustart | neun Windows, alle Agenten mit ihrer Kennung, alle Sitzungskennungen wie zuvor |
| Kennung einer Sitzung über MCP geändert, 34 s warten, hartes Ende, Neustart | der Agent startet mit der geänderten Kennung |
| Attrappen der hart beendeten Instanz | keine mehr am Leben |

Siebzehn Gegenproben (jede der vier Sperren der Regel, Zählung der Windows, Versionsfeld,
Sicherung fehlt, immer, überschreibt, nach dem Schreiben, „schreibt immer“, „schreibt beim
ersten Mal nicht“, drei Größen aus dem Abdruck entfernt, Merker beim Beenden, Vorgabe beim
Lesen), jede rot. Den Takt selbst (2 s, 30 s) und die Sperren im Hauptfenster deckt kein
Test, nur die Probe oben.

**Wiederherstellungsbericht, der Kern** (Arbeitsbaum auf `3db7feb` mit der Änderung dazu),
abgelesen an `restoreOutcome` in `list_sessions`, acht Sitzungen, davon sechs Agenten (einer
als Programm der Sitzung):

| Start | Gemessen |
|---|---|
| Stand ohne gespeicherte Vorhersage | sechsmal `exact`, zweimal `none`; nach dem ersten Takt steht `restorePredicted` in allen acht Pane-Einträgen (sechsmal 1, zweimal 0) |
| Stand mit Vorhersage | wie oben |
| Fortsetzen scheitert bei allen (Attrappe) | sechsmal `resume-failed`, auch beim Programm-Agenten |
| danach wieder normal | sechsmal `exact` |

26 Gegenproben (Regeln, Zählung, Überraschung, Ergebnis an der Sitzung, Bericht im Modell),
jede rot; eine erst, nachdem der Testfall für die Brücke zum Hauptfenster ergänzt war.

**Wiederherstellungsbericht, die Oberfläche**, per `--screenshot` aus dem Messprofil (Fallback
ohne GPU, 14 s Wartezeit):

| Bild | Zu sehen |
|---|---|
| Fortsetzen scheitert bei allen, hell | Hinweiszeile „0 von 6 Agenten sind exakt zurück. 6 nicht.“, „Welche?“, ×; im ersten Anlauf fehlte der Zähler der Statusleiste (Befund, behoben) |
| dasselbe mit offener Liste und Flyout, hell und dunkel | sechs Einträge mit Nummer und Grund, Fußzeile ohne den Satz über die übrigen (es gibt keine); Flyout „Exakt wiederherstellbar“; Statusleiste „6 nicht exakt“ |
| normaler Start | keine Zeile, kein Zähler |

| nach hartem Ende (`kill -9` der Messinstanz, 9 s nach ihrem Start) | im Stand `windows.clean = 0` mit Zeitpunkt; Zeile „Nicht sauber beendet. Stand von 20.12.26 16:47 wiederhergestellt; der Verlauf im Terminal kann älter sein.“, ohne „Welche?“ |
| nach hartem Ende, Fortsetzen scheitert bei allen | Zahl zuerst, dahinter der Satz zum Ende, „Welche?“ |
| nach sauberem Ende | `windows.clean = 1`, keine Zeile |

Im ersten Anlauf war der Satz zum harten Ende abgeschnitten (Befund, gekürzt; die Zeile hat
seither einen Tooltip mit dem vollen Text, am Bild nicht zu sehen). Sechs Gegenproben zum
Vermerk, jede rot.

Liste und Flyout waren für das Bild über einen vorübergehenden Haken geöffnet, der nicht im
Stand ist. Nicht gesehen: ×, die 15 s nach der ersten Eingabe, der Klick auf den Zähler und auf
einen Eintrag, die Bedienung per Tastatur, ein Eintrag mit Gruppenname, die übrigen sechs
Gründe und die Flyout-Zeile „Nicht exakt wiederherstellbar“ am Bild.

Nicht gemessen: ein Absturz genau während des Schreibens · zwei Instanzen auf demselben Profil ·
das laufende Speichern unter Windows und Linux am lebenden Objekt · die Sitzungskennung unter
Windows in einer echten Shell (der Test prüft dort nur die Regeln) · das Ersatzprogramm unter Windows am lebenden Objekt (der Test dazu läuft in der
CI) · der Fall, dass der Agent länger als 20 s braucht, bis er das gescheiterte Fortsetzen
meldet (dann bleibt es bei der Shell) · Codex und andere Agenten.

## Nebenwirkungen der Messung

- Echtes Claude Code legt je neuem Verzeichnis einen Projektordner mit Gesprächsdateien und
  einem `memory`-Ordner im Benutzerverzeichnis an und merkt sich die Vertrauensfrage.
- Bei eingeschalteter Fernsteuerung meldet sich jede Testsitzung dort an.
- Drei sehr kurze Anfragen an kleine Modelle und ein Verdichten wurden verbraucht.
