# tests/ — Tests

> Schicht-Datei: Claude Code lädt sie, wenn in `tests/` gearbeitet wird. Die Tabellenzeile stammt
> wörtlich aus „Wichtige Dateien“ der Wurzel-`CLAUDE.md` (ausgelagert 2026-11-19). Die Teststände
> und Zählregeln stehen dort im Abschnitt „Arbeitsstand“, CI-Flakes und blinde Negativprüfungen
> in [.github/CLAUDE.md](../.github/CLAUDE.md), PTY-Tests unter Windows in
> [src/core/CLAUDE.md](../src/core/CLAUDE.md).

| Datei | Rolle |
|---|---|
| `tests/` | **101** ctest-Tests auf macOS im Arbeitsstand QTMUX-168, Stufe 3, Teil A (gemessen 2026-12-22 per `ctest -N`, Debug und Release; dazu **themeroles** — bestehende Theme-Werte eingefroren, Kontrast der Rollenfarben in beiden Designs —, **roleoverview** — Aufbau, Vorabprüfung und Änderungen des Viewmodels als Tabellen — und **roleui** — Rollenzeichen, Dialog und Übersicht als echte QML-Dateien in einem Attrappen-Modul, mit echten Maus- und Tastenereignissen; Bilder per `QTMUX_ROLEUI_SHOT_DIR`; roleui und roleoverview unter Windows als Konsolenprogramm; Linux und Windows mit diesem Stand nicht gemessen). Davor **98** ctest-Tests auf macOS im Arbeitsstand QTMUX-169, Stufe 4, Teil 4 (gemessen 2026-12-22 per `ctest -N`, Debug und Release; dazu **taskbook** — Regeln als Tabelle über Rollen, Zustände und behauptete Aufrufer —, **taskbookstore** — Ablage beschädigt, neuer, zu groß —, **mcptaskbook** — die Werkzeuge des Auftragsbuchs am echten Server im eigenen Prozess, eine Benachrichtigung über HTTP bis in den Posteingang — und **taskboard** — „Wartet auf Sie“ und Kacheldaten ohne QML; die beiden letzten unter Windows als Konsolenprogramm; in der CI mit 97 Tests auf 910df3a gemessen: Windows 92, Linux 91). Davor **94** ctest-Tests auf macOS im Arbeitsstand QTMUX-169, Stufe 4, Teil 1, mit der Nachbesserung der Tranche 5 (gemessen 2026-12-21 per `ctest -N`, Debug und Release; dazu **projectsettings** — Prüfkette, Torschlüssel, Vorgabe der Auslieferungsregel; in einem Bauordner mit Homebrew-Qt ist `test_tls_package_build_tree` rot, wie unten beschrieben). Davor **93** ctest-Tests auf macOS im Arbeitsstand QTMUX-167/172, Stufe 2, Tranche 5 (gemessen 2026-12-21 per `ctest -N`, Debug und Release; dazu **rolebrief** — Brief, Grenze, Änderungen, Bündelung, Zustellstand —, **roleset** — Vorlage und Plan des Rollensatzes —, **rolebriefserver** — die drei Wege am echten Server über HTTP auf Port 0 im eigenen Prozess — und **rolesetup** — Anbindung mit Attrappen für Git und das Anlegen der Sitzungen, ohne Prozess; die beiden letzten unter Windows als Konsolenprogramm; Linux und Windows mit diesem Stand nicht gemessen). Davor **89** ctest-Tests auf macOS im Arbeitsstand QTMUX-167, Stufe 2, Tranche 3 mit Nachbesserung (gemessen 2026-12-21 per `ctest -N`, Debug und Release; 88 vor der Nachbesserung, dazu **coretranslations** — englische Texte der Kern-Einheiten gegen die gebaute `qtmux_en.qm`; 80 mit 1.12.0, dazu acht Rollen-Tests: **gitworktrees**, **hierarchy**, **projectproposal**, **roleaccess** — die Rechte-Tabelle je Rolle —, **mcptoolroles** — Zuordnung je MCP-Werkzeug gegen die echte Werkzeugliste —, **hierarchystore** — Ablage je Profil, Sicherung, kein Schreiben bei „nie“ —, **roleaudit** — Beurteilung und Protokoll gegen eine Attrappe der Laufzeit — und **mcproleaudit** — der Protokollmodus am echten Server; startet sich selbst viermal als Kindprozess und vergleicht die Antworten aller Werkzeuge aus `tools/list` beider Fassungen byteweise, aus drei Aufrufern und über HTTP, wird rot, wenn ein Werkzeug in der Folge fehlt; ⚠️ unter Windows schreibt ein Kindprozess auf stdout im Textmodus `\r\n`, darum stellt das Kind stdout auf binär und der Elternprozess entfernt ein CR je Zeile, und ein Fehlschlag des Kindes nennt Exit-Code, Dauer und das Ende von stderr und stdout; die beiden mit Server-Quellen laufen unter Windows als Konsolenprogramm). Stand QTMUX-166: **80** ctest-Tests auf macOS (gemessen 2026-12-20 per `ctest -N`; 78 mit 1.11.1, dazu **agentstartline** und **agentpresence** — Startzeile bereinigen und Agent läuft / läuft nicht mehr, Letzterer an einer echten `/bin/sh` und unter Windows wie `test_session` losgelöst; Linux und Windows mit diesem Stand nicht gemessen). ⚠️ Die folgende Aufzählung ist der Stand 1.11.0 und nennt die fünf mit 1.11.1 hinzugekommenen Tests nicht (darunter `test_abouttls` und `test_tls_package_build_tree`; Letzterer ist in einem Bauordner mit Homebrew-Qt rot, weil dessen Plugin das OpenSSL aus Homebrew lädt — gemessen 2026-12-20 mit Qt 6.11.2, kein Befund am Produkt). **73** ctest-Tests auf macOS (Stand QTMUX-162, vorher 70 mit 1.10.1): 54 QtTest-Binaries (**taskstore**, **mcphttp** — der MCP-Server über die HTTP-Leitung, beide Fassungen, **procowner** — Besitzprüfung an einem Kindprozess, QTMUX-162, **ownerdraft**, **inputpriority**, **agentinbox**, **mcpmessage** — QTMUX-157, pty, vtscreen, linkdetector, **screenlinks**, **terminalselection**, **terminalitem** — das echte Item mit Maus-Ereignissen, ohne Fenster, **filemanagerreveal**, **executabletarget**, **execopendialog** — der echte Dialog in einem Attrappen-Modul, session, sessiongroups, windowmodel, agent, profiles, hotkeys, vault, sftp, plugins, agenteventhub, macpcan, keyencoding, terminalsearch, terminalgrid, settingsio, i18n, shellintegration, gitinfo, projectcommands, promptqueue, updater, **updatercatalogs**, **updatebridge**, **updatequit**, **updatequitreset**, **updatesettingspage**, **updatepictures**, **updatedialogkeys** — Vertrag V2, QTMUX-160, mcpaccess, safefileread, restorehistory, pastewrite, mcpfocus, stalldetector, icons, statuscolors, combowidth, **conptyreplay** — echte ConPTY-Bytes, s. Feature-Referenz) + **5 × `I18n.*`** (Anrede-Wächter [tools/i18n/check_address.py](tools/i18n/check_address.py) + vier Positivproben, QTMUX-145 — brauchen Python 3, ohne Python entsteht ein roter ERROR-Test statt eines stillen Fehlens) + 14 Prüfskripte: `test_doc_duplicates` (reines CMake-Skript), `test_check_updater_sync` (bash-Skripttest des Vendoring-Wächters, QTMUX-144 — **nicht auf Windows**), `test_macos_min_version_{selftest,app,swap_tool}` (Python, **nur macOS**), `test_update_helper_build_id` (**macOS und Windows**), `test_update_helper_embedded` (**nicht auf Linux**), dazu `test_update_consumer_guard`, `test_installer_self_update_contract`, `test_release_has_no_showcase`; die vier mit Gegenprobe `…_bites`. Daraus: Linux 67, Windows 69 (CI ohne `test_pty`: 68); in der CI gemessen mit 1.11.0: Linux 67, Windows 68. `test_i18n` entsteht nur, wenn `qtbase_*.qm` in der Qt-Installation liegt. Zahl per `ctest -N` gegenprüfen, nicht schätzen |

## Grenzen der CI als Beleg

Aus den Teststand-Regeln der Wurzel-`CLAUDE.md`:

🔑 **„CI grün auf allen drei Plattformen" ist KEIN Vollständigkeitsbeleg** (Lektion aus
QTMUX-124): Die CI baut **Release**, ebenso Homebrew-Qt und der Linux-Container —
**Debug-only-Asserts in Qts vorgebauter Bibliothek sieht sie prinzipiell nicht**; der
Windows-**Debug**-Build ist dafür das einzige taugliche Messmittel (`-DQT_FORCE_ASSERTS`
trägt nicht, es wirkt nur in den *Headern*).

## Windows: stumme Fehlschläge (QTMUX-168)

🔑 **„Konsolenprogramm“ allein reicht nicht.** Im CI-Lauf zu QTMUX-168 endete `test_roleui` unter
Windows nach 39 s mit „Failed“ und ohne eine Zeile im Log, obwohl `WIN32_EXECUTABLE FALSE` gesetzt
war. stdout in eine Pipe ist voll gepuffert; ein Ende über `abort()`, `terminate` oder einen Absturz
nimmt den Puffer mit. Und Qt schreibt Meldungen ohne Konsolenfenster an `OutputDebugString`. Jedes
neue Testprogramm bindet darum [TestSpeaks.h](TestSpeaks.h) ein. Der Baustein schaltet die Ausgabe
ungepuffert, setzt `QT_FORCE_STDERR_LOGGING` und `QTEST_FUNCTION_TIMEOUT=60000`, nennt bei Abbruch,
Absturz oder Hänger die Testfunktion (roh geschrieben, ohne Dialog) und sagt im Kopf, was er nicht
fängt. Er ändert nichts daran, was ein Test tut. Wer unter Windows
ein Fenster braucht, baut zusätzlich als Konsolenprogramm (`WIN32_EXECUTABLE FALSE`). Wartet ein
Test auf eine Vorbedingung (belichtet, Fokus, Dialog offen), scheitert er mit einem Satz zum Zustand,
nicht mit einem stummen `false`.

🔑 **Klicken nur über `CLICK` (`tst_roleui`):** Auf dem Windows-Runner fehlen Schriften, Texte laufen
breiter, und ein Klick auf x = 1296 in einem 1280 breiten Fenster traf nichts. Der Helfer rollt hin
oder nennt die Lage. Dahinter steckte ein Produktfehler; `overviewWideFontStaysInside` stellt breite
Schrift auf jeder Plattform nach.

⚠️ **Ursache des Hängers unbewiesen:** Mit dem ersten Stand von `TestSpeaks.h` (86d13f3) hing der
Windows-Testschritt über 15 Minuten, mit dem nächsten (4ebcf61) nicht mehr. Dazwischen fielen das
Setzen von `QT_QPA_FONTDIR` und `printf` in den Abbruch-Handlern weg. Welches davon es war, ist nicht
gemessen; beides nicht wieder einbauen.
