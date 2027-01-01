# --- Reine Logik-Tests (laufen direkt, keine echten Prozesse) ---------------
qt_add_executable(test_vtscreen tst_vtscreen.cpp)
target_link_libraries(test_vtscreen PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_vtscreen COMMAND test_vtscreen)

qt_add_executable(test_linkdetector tst_linkdetector.cpp)
target_link_libraries(test_linkdetector PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_linkdetector COMMAND test_linkdetector)

# Klickbare Links im Bildschirminhalt: Zellen <-> Zeichen, weiche Umbrueche, Gesten aller
# drei Plattformen auf jedem Host.
qt_add_executable(test_screenlinks tst_screenlinks.cpp link_wrap_captures.h file_link_capture.h)
target_link_libraries(test_screenlinks PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_screenlinks COMMAND test_screenlinks)

# Auswahl: markiert genau den ausgewaehlten Text oder verschwindet, an echten Bytes im VtScreen.
qt_add_executable(test_terminalselection tst_terminalselection.cpp)
target_link_libraries(test_terminalselection PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_terminalselection COMMAND test_terminalselection)

# Das echte TerminalItem mit Maus-Ereignissen, ohne Fenster: Verdrahtung von Link-Gesten und
# Auswahl-Regel. TerminalItem.cpp liegt im QML-Modul der App, darum direkt mitkompiliert.
# Kein Prozessstart, also kein WIN32_EXECUTABLE noetig (s. e2e-fallen).
qt_add_executable(test_terminalitem tst_terminalitem.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/terminal/TerminalItem.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/terminal/GlyphAtlas.cpp)
target_include_directories(test_terminalitem PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src/terminal)
target_link_libraries(test_terminalitem PRIVATE qtmux_core Qt6::Gui Qt6::Quick Qt6::Test)
set_target_properties(test_terminalitem PROPERTIES WIN32_EXECUTABLE FALSE)
add_test(NAME test_terminalitem COMMAND test_terminalitem)
# Zeichnen mit Ligaturen im Fenster (Software-Grafik), eigenes Programm, damit test_terminalitem ohne
# diese Vorgabe laeuft. Dasselbe Zeichnen dann ohne eine einzige Schrift. Nur unter macOS laesst sich das je Prozess einstellen
# (Plugin "minimal" mit FreeType und leerem Schriftordner). Das CI-Windows hat von sich aus keine; der gewoehnliche
# Lauf dort nennt die Zahl der Schriftfamilien im Log.
qt_add_executable(test_terminalligatures tst_terminalligatures.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/terminal/TerminalItem.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/terminal/GlyphAtlas.cpp)
target_include_directories(test_terminalligatures PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src/terminal)
target_link_libraries(test_terminalligatures PRIVATE qtmux_core Qt6::Gui Qt6::Quick Qt6::Test)
set_target_properties(test_terminalligatures PROPERTIES WIN32_EXECUTABLE FALSE)
add_test(NAME test_terminalligatures COMMAND test_terminalligatures)
if(APPLE)
    file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/keine-schriften)
    add_test(NAME test_terminalligatures_nofonts COMMAND test_terminalligatures)
    set_tests_properties(test_terminalligatures_nofonts PROPERTIES ENVIRONMENT
        "QT_QPA_PLATFORM=minimal:freetype;QTMUX_TEST_NO_FONTS=1;QT_QPA_FONTDIR=${CMAKE_CURRENT_BINARY_DIR}/keine-schriften")
endif()

# QTMUX-138: „Im Finder/Explorer/Dateimanager zeigen" — Befehlsermittlung aller drei
# Plattformen auf jedem Host + lokale Existenzprüfung.
qt_add_executable(test_filemanagerreveal tst_filemanagerreveal.cpp)
target_link_libraries(test_filemanagerreveal PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_filemanagerreveal COMMAND test_filemanagerreveal)

# QTMUX-151: Rückfrage vor dem Öffnen ausführbarer Dateien. Die Regel je Plattform auf jedem
# Host + die Angaben echter Dateien in einem Temp-Ordner.
qt_add_executable(test_executabletarget tst_executabletarget.cpp)
target_link_libraries(test_executabletarget PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_executabletarget COMMAND test_executabletarget)

# Mindestgröße des Hauptfensters gegen die festen Dialogbreiten, aus dem Quelltext gelesen.
qt_add_executable(test_windowminimum tst_windowminimum.cpp)
target_link_libraries(test_windowminimum PRIVATE Qt6::Core Qt6::Test)
target_include_directories(test_windowminimum PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels)
target_compile_definitions(test_windowminimum PRIVATE QTMUX_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/..")
add_test(NAME test_windowminimum COMMAND test_windowminimum)

# QTMUX-141: Jeder Icon-Verweis im QML/C++ (auch zusammengesetzte über icon(name))
# muss als Ressource existieren. Bettet dieselbe Liste ein wie die App
# (QTMUX_ICON_FILES im Haupt-CMakeLists) — eine eigene Liste hier verdeckte die Drift.
qt_add_executable(test_icons tst_icons.cpp)
target_link_libraries(test_icons PRIVATE Qt6::Core Qt6::Test)
target_compile_definitions(test_icons PRIVATE
    QTMUX_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/..")
qt_add_resources(test_icons "test_icons_res"
    PREFIX "/icons"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/../resources/icons"
    FILES ${QTMUX_ICON_FILES}
)
add_test(NAME test_icons COMMAND test_icons)

# QTMUX-142: Statusfarben als Theme-Rollen — Kontrastvertrag beider Designs gegen die
# echten Flächen (Theme.cpp mitkompiliert, liegt im QML-Modul) + Wächter gegen
# Farbliterale in qml/. Braucht Qt6::Gui (Theme fragt die StyleHints) und offscreen.
qt_add_executable(test_statuscolors tst_statuscolors.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/Theme.cpp)
target_include_directories(test_statuscolors PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels)
target_compile_definitions(test_statuscolors PRIVATE
    QTMUX_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/..")
target_link_libraries(test_statuscolors PRIVATE qtmux_core Qt6::Gui Qt6::Qml Qt6::Test)
add_test(NAME test_statuscolors COMMAND test_statuscolors)

# QTMUX-145: AppComboBox bringt ihre Breite selbst mit (längster Eintrag + Caret). Lädt
# die echte qml/Ui/AppComboBox.qml in ein Attrappen-Modul; das Caret-SVG liegt wie in
# der App unter :/icons. Braucht offscreen (setzt der Test selbst, falls nicht gesetzt).
qt_add_executable(test_combowidth tst_combowidth.cpp)
target_compile_definitions(test_combowidth PRIVATE
    QTMUX_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/..")
target_link_libraries(test_combowidth PRIVATE Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Svg Qt6::Test)
qt_add_resources(test_combowidth "test_combowidth_res"
    PREFIX "/icons"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/../resources/icons"
    FILES "${CMAKE_CURRENT_SOURCE_DIR}/../resources/icons/caret-down.svg"
)
add_test(NAME test_combowidth COMMAND test_combowidth)

# QTMUX-151: Rückfrage vor dem Öffnen einer ausführbaren Datei — der Dialog. Lädt die echten
# qml/Ui/AppDialog.qml und qml/dialogs/ExecOpenDialog.qml in ein Attrappen-Modul (wie
# test_combowidth) und prüft: Abbrechen ist die Vorgabe, zwei Knöpfe, voller Pfad.
qt_add_executable(test_execopendialog tst_execopendialog.cpp)
target_compile_definitions(test_execopendialog PRIVATE
    QTMUX_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/..")
target_link_libraries(test_execopendialog PRIVATE Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Test)
add_test(NAME test_execopendialog COMMAND test_execopendialog)

# QTMUX-167, Stufe 2, Tranche 4: die Seitenleiste in qml/sidebar/. Lädt die echten Dateien in ein
# Attrappen-Modul (wie test_execopendialog), prüft Schnittstelle, Signale und die englischen
# Texte der neuen Kontexte gegen die gebaute qtmux_en.qm (release_translations baut sie vorher).
qt_add_executable(test_sidebarqml tst_sidebarqml.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/KeyedListModel.cpp)
target_include_directories(test_sidebarqml PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels)
target_compile_definitions(test_sidebarqml PRIVATE
    QTMUX_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/.."
    QTMUX_EN_QM="${CMAKE_BINARY_DIR}/qtmux_en.qm")
add_dependencies(test_sidebarqml release_translations)
target_link_libraries(test_sidebarqml PRIVATE qtmux_core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::Test)
# Echte Symbole: Ohne sie misst kein Test, wie breit sie im Menü werden.
qt_add_resources(test_sidebarqml "test_sidebarqml_icons"
    PREFIX "/icons" BASE "${CMAKE_SOURCE_DIR}/resources/icons"
    FILES ${QTMUX_ICON_FILES})
add_test(NAME test_sidebarqml COMMAND test_sidebarqml)
add_test(NAME test_sidebarqml_wide COMMAND test_sidebarqml nothingLeavesTheSidebar widthDecidesWhatStands)
set_tests_properties(test_sidebarqml_wide PROPERTIES TIMEOUT 120 ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QTMUX_TEST_WIDE_FONT=12")
set_tests_properties(test_sidebarqml PROPERTIES TIMEOUT 120)
if(WIN32)
    # Ohne Konsole ginge jede Zeile verloren (QTMUX-167, S7: „Failed“ ohne ein Wort).
    set_target_properties(test_sidebarqml PROPERTIES WIN32_EXECUTABLE FALSE)
endif()

# QTMUX-204: Statusleiste und Kopfleiste (qml/bars/) im Attrappen-Modul: Schnittstelle, jeder Klick
# meldet genau sein Signal, englische Texte der neuen Kontexte.
foreach(bar statusbar headerbar)
    qt_add_executable(test_${bar}qml tst_${bar}qml.cpp BarTestEnv.h
        ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/SmallWindow.cpp)
    target_include_directories(test_${bar}qml PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels)
    target_compile_definitions(test_${bar}qml PRIVATE
        QTMUX_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/.."
        QTMUX_EN_QM="${CMAKE_BINARY_DIR}/qtmux_en.qm")
    add_dependencies(test_${bar}qml release_translations)
    target_link_libraries(test_${bar}qml PRIVATE qtmux_core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::Test)
    qt_add_resources(test_${bar}qml "test_${bar}qml_icons" PREFIX "/icons"
        BASE "${CMAKE_SOURCE_DIR}/resources/icons" FILES ${QTMUX_ICON_FILES})
    add_test(NAME test_${bar}qml COMMAND test_${bar}qml)
    set_tests_properties(test_${bar}qml PROPERTIES TIMEOUT 120 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    if(WIN32)
        # Ohne Konsole ginge jede Zeile verloren (QTMUX-167, S7: „Failed“ ohne ein Wort).
        set_target_properties(test_${bar}qml PROPERTIES WIN32_EXECUTABLE FALSE)
    endif()
endforeach()

# Dasselbe mit breiten Zeichen: Was gemessen wird, muss auch dann zu dem passen, was dasteht.
add_test(NAME test_statusbarqml_wide COMMAND test_statusbarqml)
set_tests_properties(test_statusbarqml_wide PROPERTIES TIMEOUT 120
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QTMUX_TEST_WIDE_FONT=12")

# Die Kopfleiste mit breiten Zeichen: Was gemessen wird, muss auch dann zu dem passen, was dasteht.
add_test(NAME test_headerbarqml_wide COMMAND test_headerbarqml)
set_tests_properties(test_headerbarqml_wide PROPERTIES TIMEOUT 120
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QTMUX_TEST_WIDE_FONT=12")

# QTMUX-167/172, Tranche 6: Dialoge „Projekt anlegen“ und „Rollensatz anlegen“ mit einer
# Attrappe für RoleSetup, Tasten und englische Texte gegen die gebaute qtmux_en.qm.
qt_add_executable(test_roledialogsqml tst_roledialogsqml.cpp)
target_compile_definitions(test_roledialogsqml PRIVATE
    QTMUX_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/.."
    QTMUX_EN_QM="${CMAKE_BINARY_DIR}/qtmux_en.qm")
add_dependencies(test_roledialogsqml release_translations)
target_link_libraries(test_roledialogsqml PRIVATE Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::Test)
add_test(NAME test_roledialogsqml COMMAND test_roledialogsqml)
set_tests_properties(test_roledialogsqml PROPERTIES TIMEOUT 120)
if(WIN32)
    # Ohne Konsole ginge jede Zeile verloren (QTMUX-167, S7: „Failed“ ohne ein Wort).
    set_target_properties(test_roledialogsqml PROPERTIES WIN32_EXECUTABLE FALSE)
endif()

# QTMUX-167 (S1): jede QML-Datei zeigt Texte von außen als reinen Text.
qt_add_executable(test_plaintext tst_plaintext.cpp)
target_compile_definitions(test_plaintext PRIVATE QTMUX_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/..")
target_link_libraries(test_plaintext PRIVATE Qt6::Core Qt6::Test)
add_test(NAME test_plaintext COMMAND test_plaintext)

# QTMUX-139: Stillstand-Erkennung fuer Agent-Sessions — Zeit injiziert, keine echten Minuten.
qt_add_executable(test_stalldetector tst_stalldetector.cpp)
target_link_libraries(test_stalldetector PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_stalldetector COMMAND test_stalldetector)

qt_add_executable(test_keyencoding tst_keyencoding.cpp)
target_link_libraries(test_keyencoding PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_keyencoding COMMAND test_keyencoding)

qt_add_executable(test_terminalgrid tst_terminalgrid.cpp)
target_link_libraries(test_terminalgrid PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_terminalgrid COMMAND test_terminalgrid)

qt_add_executable(test_gitinfo tst_gitinfo.cpp)
target_link_libraries(test_gitinfo PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_gitinfo COMMAND test_gitinfo)

# QTMUX-167 (Stufe 2): Git-Wurzel, Hauptwurzel und Worktrees ohne git-Prozess; dazu EIN Test
# gegen echtes git (übersprungen, wenn git fehlt), der die von Hand gebauten Strukturen belegt.
qt_add_executable(test_gitworktrees tst_gitworktrees.cpp)
target_link_libraries(test_gitworktrees PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_gitworktrees COMMAND test_gitworktrees)
# Ein FIFO an der Stelle einer Zeigerdatei blockierte bei einem Fehler für immer: Zeitgrenze.
set_tests_properties(test_gitworktrees PROPERTIES TIMEOUT 120)

# QTMUX-167: Familien, Projekte, Rollen, Zugehörigkeit, Befehlskette, Bestandsprüfung, Ablage.
qt_add_executable(test_hierarchy tst_hierarchy.cpp)
target_link_libraries(test_hierarchy PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_hierarchy COMMAND test_hierarchy)

# QTMUX-169 (Stufe 4, Teil 1): Projekteinstellungen — Vorgabe „nur der Mensch“, Schlüssel je
# Tor, wer über ein Tor urteilt, Befunde an der Prüfkette, älterer Bestand lädt unverändert.
qt_add_executable(test_projectsettings tst_projectsettings.cpp)
target_link_libraries(test_projectsettings PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_projectsettings COMMAND test_projectsettings)

# QTMUX-167: Projektvorschlag aus Git-Wurzeln und aus Gruppen, ohne Platte (GitSource-Attrappe).
qt_add_executable(test_projectproposal tst_projectproposal.cpp)
target_link_libraries(test_projectproposal PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_projectproposal COMMAND test_projectproposal)

# QTMUX-167: Rechte je Rolle als reine Regel, Auskunft „wer bin ich“ und Team-Liste.
qt_add_executable(test_roleaccess tst_roleaccess.cpp)
target_link_libraries(test_roleaccess PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_roleaccess COMMAND test_roleaccess)

# QTMUX-167 (Stufe 2, Tranche 3): Ablage des Bestands (Laden aller Fehlerklassen, Sicherung,
# kein Schreiben bei „nie“, verzögertes Schreiben, Trennung der Profile).
qt_add_executable(test_hierarchystore tst_hierarchystore.cpp)
target_link_libraries(test_hierarchystore PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_hierarchystore COMMAND test_hierarchystore)

# QTMUX-167, Nachbesserung N1: Die Texte von Hierarchie, Ablage und Git-Suche kommen mit der
# GEBAUTEN englischen Übersetzung englisch heraus (Kontext im Code = Kontext im Katalog).
# Liest die .qm aus dem Bauordner; release_translations baut sie vorher.
qt_add_executable(test_coretranslations tst_coretranslations.cpp)
target_link_libraries(test_coretranslations PRIVATE qtmux_core Qt6::Test)
target_compile_definitions(test_coretranslations PRIVATE
    QTMUX_EN_QM="${CMAKE_BINARY_DIR}/qtmux_en.qm")
add_dependencies(test_coretranslations release_translations)
add_test(NAME test_coretranslations COMMAND test_coretranslations)

# QTMUX-167: Rechte-Regel im Protokollmodus, Gui-frei: Auflösung der Ziele über eine
# Attrappe der Laufzeit, Protokoll (Ring, Datei mit Obergrenze, Zusammenfassen, Zähler).
qt_add_executable(test_roleaudit tst_roleaudit.cpp)
target_link_libraries(test_roleaudit PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_roleaudit COMMAND test_roleaudit)

# QTMUX-167: Wächter der Zuordnung MCP-Werkzeug → Handlungsart (src/core/McpToolRoles) gegen
# die tatsächliche Werkzeugliste des Servers. Der Server wird wie bei test_mcphttp mitkompiliert
# und über die HTTP-Leitung gefragt (tools/list auf beiden Wegen); im Server ändert sich nichts.
qt_add_executable(test_mcptoolroles tst_mcptoolroles.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/server/McpServer.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/server/McpAccess.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/server/McpHttp.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/server/AgentInboxClient.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/SessionModel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/Window.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/WindowModel.cpp)
target_include_directories(test_mcptoolroles PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/server
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/plugins
    ${CMAKE_BINARY_DIR}/generated)
add_dependencies(test_mcptoolroles qtmux_buildid)
target_link_libraries(test_mcptoolroles PRIVATE qtmux_core Qt6::Test Qt6::Qml Qt6::Network)
add_test(NAME test_mcptoolroles COMMAND test_mcptoolroles)

# QTMUX-167 (Stufe 2, Tranche 3): Rechte-Regel im Protokollmodus am echten Server. Der Test
# startet sich selbst zweimal als Kindprozess (Folge ohne und mit Bestand, byteweiser Vergleich).
qt_add_executable(test_mcproleaudit tst_mcproleaudit.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/server/McpServer.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/server/McpAccess.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/server/McpHttp.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/server/AgentInboxClient.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/SessionModel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/Window.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/WindowModel.cpp)
target_include_directories(test_mcproleaudit PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/server
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/plugins
    ${CMAKE_BINARY_DIR}/generated)
add_dependencies(test_mcproleaudit qtmux_buildid)
target_link_libraries(test_mcproleaudit PRIVATE qtmux_core Qt6::Test Qt6::Qml Qt6::Network)
add_test(NAME test_mcproleaudit COMMAND test_mcproleaudit)

qt_add_executable(test_terminalsearch tst_terminalsearch.cpp)
target_link_libraries(test_terminalsearch PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_terminalsearch COMMAND test_terminalsearch)

# QTMUX-126: Zugriffsregeln des MCP-Servers (Bind-Adresse, Token-Pflicht). Die Einheit
# liegt bei ihrem einzigen Nutzer in src/server (qtmux_core bleibt Qt6::Core-only, hier
# braucht es QHostAddress) -> die .cpp direkt mitkompilieren, wie bei test_settingsio.
qt_add_executable(test_mcpaccess tst_mcpaccess.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/server/McpAccess.cpp)
target_include_directories(test_mcpaccess PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/server)
target_link_libraries(test_mcpaccess PRIVATE Qt6::Test Qt6::Network)
add_test(NAME test_mcpaccess COMMAND test_mcpaccess)

# Owner-Vorgabe 2026-09-28: MCP-Anlage ohne Fokuswechsel. Prüft die Signale von
# McpServer::callTool (kein focusRequested, focus-Wert an sessionCreated/newWindow/
# splitPane) und das Schema. McpServer, SessionModel und WindowModel liegen im
# QML-Modul → .cpp direkt mitkompilieren; die generierten Versions-Header brauchen
# das qtmux_buildid-Target. Legt nur serielle Sessions auf einem nicht vorhandenen
# Port an — startet also keinen Prozess und braucht keinen run_detached-Umweg.
qt_add_executable(test_mcpfocus tst_mcpfocus.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/server/McpServer.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/server/McpAccess.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/server/McpHttp.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/server/AgentInboxClient.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/SessionModel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/Window.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/WindowModel.cpp)
target_include_directories(test_mcpfocus PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/server
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/plugins
    ${CMAKE_BINARY_DIR}/generated)
add_dependencies(test_mcpfocus qtmux_buildid)
target_link_libraries(test_mcpfocus PRIVATE qtmux_core Qt6::Test Qt6::Qml Qt6::Network)
add_test(NAME test_mcpfocus COMMAND test_mcpfocus)

# Vorrang der Eingabe des Menschen + Nachrichten zwischen Sessions (send_message,
# set_agent_inbox, Ablehnen von send_text/send_keys, Absender). Gleiche Bauart wie
# test_mcpfocus: McpServer & Co. direkt mitkompiliert, serielle Sessions ohne Prozess.
qt_add_executable(test_mcpmessage tst_mcpmessage.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/server/McpServer.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/server/McpAccess.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/server/McpHttp.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/server/AgentInboxClient.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/SessionModel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/Window.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/WindowModel.cpp)
target_include_directories(test_mcpmessage PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/server
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/plugins
    ${CMAKE_BINARY_DIR}/generated)
add_dependencies(test_mcpmessage qtmux_buildid)
target_link_libraries(test_mcpmessage PRIVATE qtmux_core Qt6::Test Qt6::Qml Qt6::Network)
add_test(NAME test_mcpmessage COMMAND test_mcpmessage)

# QTMUX-162: Speicher der MCP-Tasks (Kern, Gui-frei, gestellte Uhr).
qt_add_executable(test_taskstore tst_taskstore.cpp)
target_link_libraries(test_taskstore PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_taskstore COMMAND test_taskstore)

# QTMUX-162: Besitzprüfung im Prozessbaum (procinfo::tcpClientBelongsTo) an einem echten
# Kindprozess; das Testprogramm startet sich dafür selbst in einer Hilfsrolle.
qt_add_executable(test_procowner tst_procowner.cpp)
target_link_libraries(test_procowner PRIVATE qtmux_core Qt6::Test Qt6::Network)
add_test(NAME test_procowner COMMAND test_procowner)

# QTMUX-162: der MCP-Server über die HTTP-Leitung (alter Weg und Revision 2026-07-28,
# Tasks, Posteingang). Gleiche Bauart wie test_mcpmessage; der Client läuft im Test.
qt_add_executable(test_mcphttp tst_mcphttp.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/server/McpServer.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/server/McpAccess.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/server/McpHttp.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/server/AgentInboxClient.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/SessionModel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/Window.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/WindowModel.cpp)
target_include_directories(test_mcphttp PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/server
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/plugins
    ${CMAKE_BINARY_DIR}/generated)
add_dependencies(test_mcphttp qtmux_buildid)
target_link_libraries(test_mcphttp PRIVATE qtmux_core Qt6::Test Qt6::Qml Qt6::Network)
# Agenten-Attrappe für den Test des Umstiegs-Skripts (kein eigener Test). Auf allen drei
# Plattformen: unter Windows prüft derselbe Testfall qtmux-migrate-sessions.ps1.
add_executable(idle_agent_helper idle_agent_helper.cpp)
add_dependencies(test_mcphttp idle_agent_helper)
target_compile_definitions(test_mcphttp PRIVATE
    QTMUX_IDLE_AGENT_HELPER="$<TARGET_FILE:idle_agent_helper>")
add_test(NAME test_mcphttp COMMAND test_mcphttp)

# Nachrichten-Eingang eines Agenten: Rahmen (Kern) + Schreiben auf den Socket gegen einen
# Eingang, den der Test selbst aufmacht. Der Client liegt bei seinem Nutzer in src/server
# (qtmux_core bleibt Qt6::Core-only, hier braucht es QLocalSocket).
qt_add_executable(test_agentinbox tst_agentinbox.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/server/AgentInboxClient.cpp)
target_include_directories(test_agentinbox PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src/server)
target_link_libraries(test_agentinbox PRIVATE qtmux_core Qt6::Test Qt6::Network)
add_test(NAME test_agentinbox COMMAND test_agentinbox)

# Merker „der Mensch hat getippt und noch nicht abgeschickt“: die Regel als reine Funktion
# und ihre Verdrahtung in der Session (Warteschlange wartet, bis er abgeschickt hat).
qt_add_executable(test_ownerdraft tst_ownerdraft.cpp)
target_link_libraries(test_ownerdraft PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_ownerdraft COMMAND test_ownerdraft)
qt_add_executable(test_inputpriority tst_inputpriority.cpp)
target_link_libraries(test_inputpriority PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_inputpriority COMMAND test_inputpriority)

# QTMUX-96: Scanner fuer Projekt-Befehle/Skills — arbeitet auf echten QTemporaryDirs.
qt_add_executable(test_projectcommands tst_projectcommands.cpp)
target_link_libraries(test_projectcommands PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_projectcommands COMMAND test_projectcommands)

# QTMUX-90: Kern der Prompt-Warteschlange (FIFO + Abgabe-Regel), reine Logik.
qt_add_executable(test_promptqueue tst_promptqueue.cpp)
target_link_libraries(test_promptqueue PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_promptqueue COMMAND test_promptqueue)

# Sicherheitsbefund (Nachbarprojekt, 2026-08-06): readAll() auf einen fremden Pfad liess
# den Prozess auf 30,4 GB wachsen. Der Test legt eine echte Gerätedatei und ein
# echtes FIFO vor — die Regel ohne sie zu pruefen hiesse, genau den Fall
# auszulassen, um den es geht.
qt_add_executable(test_safefileread tst_safefileread.cpp)
target_link_libraries(test_safefileread PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_safefileread COMMAND test_safefileread)

# QTMUX-130: Wiederhergestellter Verlauf darf erst bei der ERSTEN echten Terminalgroesse
# eingespielt werden (sonst friert der Umbruch bei 80 Spalten ein). Laeuft gegen eine
# Backend-Attrappe — geprueft wird die Reihenfolge, die an einem echten PTY vom Zufall
# abhinge.
qt_add_executable(test_restorehistory tst_restorehistory.cpp)
target_link_libraries(test_restorehistory PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_restorehistory COMMAND test_restorehistory)

# Clink-Auftrag 2026-11-03: ConPTY-Verhalten mit ECHTEN Bytes (Mitschnitt einer Windows-11-
# Maschine, eingebettet in conpty_captures.h) — Reflow bei Größenänderung und Verlauf vor
# dem Start-ESC[2J. Plattformunabhängig: Die Bytes laufen auf jedem System durch VtScreen.
qt_add_executable(test_conptyreplay tst_conptyreplay.cpp conpty_captures.h link_wrap_captures.h)
target_link_libraries(test_conptyreplay PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_conptyreplay COMMAND test_conptyreplay)

qt_add_executable(test_agent tst_agent.cpp)
target_link_libraries(test_agent PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_agent COMMAND test_agent)

# QTMUX-166: bereinigte Startzeile, Kennung aus der Zeile, Start mit vorgegebener Kennung.
qt_add_executable(test_agentstartline tst_agentstartline.cpp)
target_link_libraries(test_agentstartline PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_agentstartline COMMAND test_agentstartline)

# QTMUX-117: Qt-eigene Uebersetzungen (Standardknoepfe). Der Test bekommt DIESELBE
# Dateiliste eingebettet wie die App (`_qtmux_qtbase_qm` aus der Haupt-CMakeLists,
# die hier im Subdirectory-Scope sichtbar ist) und prueft damit exakt die Kette aus
# main.cpp: aus :/i18n laden -> installieren -> QPlatformTheme-Text.
# Ohne gefundene .qm wird der Test gar nicht erst angelegt — dann meldet bereits die
# Warnung beim Konfigurieren den Grund, statt dass ein roter Test ein
# Umgebungsproblem als Regression ausgibt.
if(_qtmux_qtbase_qm)
    qt_add_executable(test_i18n tst_i18n.cpp)
    target_link_libraries(test_i18n PRIVATE Qt6::Test)
    target_compile_definitions(test_i18n PRIVATE QTMUX_EN_TS="${CMAKE_SOURCE_DIR}/i18n/qtmux_en.ts")
    qt_add_resources(test_i18n "test_qt_translations"
        PREFIX "/i18n"
        BASE "${QT_TRANSLATIONS_DIR}"
        FILES ${_qtmux_qtbase_qm}
    )
    add_test(NAME test_i18n COMMAND test_i18n)
endif()

# QTMUX-145: Die deutsche Oberfläche siezt. tools/i18n/check_address.py prüft
# jede Übersetzung von i18n/qtmux_de.ts UND — weil Deutsch die Quellsprache ist —
# jedes Prosa-Literal unter qml/, src/, plugins/ (auch die MCP-Beschreibungen,
# die nie durch lupdate laufen) auf du/dein/dich/dir, Du-Verbformen und
# Du-Imperative. Vertrag: „I18N-GUARD OK“ Exit 0 · „FAIL“ Exit 1 · „ERROR“
# Exit 3 (Werkzeugfehler, Selbstprüfung fällt, zu wenig gelesen). Je Klasse
# eine Positivprobe, die einen Du-Text einspeist und die FAIL-Zeile verlangen
# muss; ERROR passt auf keine Probe. Ohne Python wird der Test nicht still
# weggelassen, sondern als roter ERROR angelegt.
find_package(Python3 3.9 COMPONENTS Interpreter)
set(_qtmux_address "${CMAKE_SOURCE_DIR}/tools/i18n/check_address.py")
if(Python3_Interpreter_FOUND)
    add_test(NAME I18n.GermanAddressesWithSie
        COMMAND "${Python3_EXECUTABLE}" "${_qtmux_address}")
    set_tests_properties(I18n.GermanAddressesWithSie PROPERTIES
        PASS_REGULAR_EXPRESSION "I18N-GUARD OK: German address"
        FAIL_REGULAR_EXPRESSION "I18N-GUARD (FAIL|ERROR)")
    foreach(_class Pronoun Verb Imperative Source)
        string(TOLOWER "${_class}" _arg)
        if(_arg STREQUAL "source")
            set(_where "probe '[^\n]*\\(imperative ")
        else()
            set(_where "probe '[^\n]*\\(${_arg} ")
        endif()
        add_test(NAME I18n.ProbeDu${_class}TurnsRed
            COMMAND "${Python3_EXECUTABLE}" "${_qtmux_address}" --probe ${_arg})
        set_tests_properties(I18n.ProbeDu${_class}TurnsRed PROPERTIES
            PASS_REGULAR_EXPRESSION "I18N-GUARD FAIL: German address: ${_where}")
    endforeach()
else()
    add_test(NAME I18n.GermanAddressesWithSie COMMAND ${CMAKE_COMMAND} -E echo
        "I18N-GUARD ERROR: German address: no Python 3 interpreter found")
    set_tests_properties(I18n.GermanAddressesWithSie PROPERTIES
        FAIL_REGULAR_EXPRESSION "I18N-GUARD ERROR")
endif()

# QTMUX-38: Shell-Helfer aus der Ressource an einen stabilen Ort schreiben. Der Test
# prueft zugleich, dass die Ressource aus der STATISCHEN qtmux_core im Programm landet —
# ein Linker darf Objektdateien verwerfen, auf die niemand verweist.
qt_add_executable(test_shellintegration tst_shellintegration.cpp)
target_link_libraries(test_shellintegration PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_shellintegration COMMAND test_shellintegration)

# Die Meldungen der bash-Integration an einer echten bash (QTMUX-207). Ohne bash „Skipped“, nicht „Passed“.
qt_add_executable(test_bashintegration tst_bashintegration.cpp)
target_link_libraries(test_bashintegration PRIVATE qtmux_core Qt6::Test)
target_compile_definitions(test_bashintegration PRIVATE QTMUX_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/..")
add_test(NAME test_bashintegration COMMAND test_bashintegration)
set_tests_properties(test_bashintegration PROPERTIES TIMEOUT 120 SKIP_RETURN_CODE 77)
if(WIN32)
    set_target_properties(test_bashintegration PROPERTIES WIN32_EXECUTABLE FALSE)
endif()

qt_add_executable(test_profiles tst_profiles.cpp)
target_link_libraries(test_profiles PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_profiles COMMAND test_profiles)

qt_add_executable(test_hotkeys tst_hotkeys.cpp)
target_link_libraries(test_hotkeys PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_hotkeys COMMAND test_hotkeys)

qt_add_executable(test_agenteventhub tst_agenteventhub.cpp)
target_link_libraries(test_agenteventhub PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_agenteventhub COMMAND test_agenteventhub)

qt_add_executable(test_vault tst_vault.cpp)
target_link_libraries(test_vault PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_vault COMMAND test_vault)

# MacPCAN-Plugin (QTMUX-9): Frame-Format/Parser (CanText.h + vendorierter CanFrame).
# Bewusst PCBUSB- und hardwarefrei → läuft auf allen Plattformen, auch ohne das Plugin.
qt_add_executable(test_macpcan tst_macpcan.cpp)
target_include_directories(test_macpcan PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/macpcan
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/macpcan/vendor)
target_link_libraries(test_macpcan PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_macpcan COMMAND test_macpcan)

# SftpClient liegt im QML-Modul; fürs Parsing (statisch, serverlos) die .cpp direkt
# mitkompilieren (Qt6::Qml wegen qqmlintegration.h / QML_ELEMENT).
qt_add_executable(test_sftp tst_sftp.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/SftpClient.cpp)
target_include_directories(test_sftp PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels)
target_link_libraries(test_sftp PRIVATE qtmux_core Qt6::Test Qt6::Qml)
add_test(NAME test_sftp COMMAND test_sftp)

qt_add_executable(test_sftplogin tst_sftplogin.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/SftpClient.cpp)
target_include_directories(test_sftplogin PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels)
target_link_libraries(test_sftplogin PRIVATE qtmux_core Qt6::Test Qt6::Qml)
add_test(NAME test_sftplogin COMMAND test_sftplogin)

# QTMUX-254: dieselben Regeln, wo sich der Betrieb des Terminals nicht lesen lässt; ohne Programm, also auch unter Windows.
qt_add_executable(test_loginunreadable tst_loginunreadable.cpp WireBackend.h
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/SftpClient.cpp)
target_include_directories(test_loginunreadable PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels)
target_link_libraries(test_loginunreadable PRIVATE qtmux_core Qt6::Test Qt6::Qml)
add_test(NAME test_loginunreadable COMMAND test_loginunreadable)

# Plugin-System (QTMUX-8): lädt das echte Echo-Demo-Plugin aus <build>/plugins —
# der Pfad kommt per Test-Env QTMUX_PLUGIN_DIR, das Plugin muss vorher gebaut sein.
qt_add_executable(test_plugins tst_plugins.cpp)
target_link_libraries(test_plugins PRIVATE qtmux_core Qt6::Test)
add_dependencies(test_plugins qtmux_echo_plugin)
add_test(NAME test_plugins COMMAND test_plugins)
set_tests_properties(test_plugins PROPERTIES
    ENVIRONMENT "QTMUX_PLUGIN_DIR=${CMAKE_BINARY_DIR}/plugins")

# Per-Window-Layouts (QTMUX-83, Modul A): Window/WindowModel liegen wie SessionModel
# im QML-Modul → die .cpp direkt mitkompilieren (Qt6::Qml wegen QML_ELEMENT). Reine
# Datenschicht ohne Prozesse, deshalb in der Logik-Kategorie.
qt_add_executable(test_windowmodel tst_windowmodel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/Window.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/WindowModel.cpp)
target_include_directories(test_windowmodel PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels)
target_link_libraries(test_windowmodel PRIVATE qtmux_core Qt6::Test Qt6::Qml)
add_test(NAME test_windowmodel COMMAND test_windowmodel)

# Einstellungs-Export/Import/Reset (Design 1a, Stufe 6): SettingsIo liegt wie
# SftpClient im QML-Modul → .cpp direkt mitkompilieren. Reine QSettings-/JSON-Logik,
# läuft ohne GUI und ohne Prozesse.
qt_add_executable(test_settingsio tst_settingsio.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/SettingsIo.cpp)
target_include_directories(test_settingsio PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels)
target_link_libraries(test_settingsio PRIVATE qtmux_core qtmux_updater Qt6::Test)
add_test(NAME test_settingsio COMMAND test_settingsio)

# QTMUX-125: der vendierte Update-Kern (third_party/updater, Target qtmux_updater).
# Die Fixtures entstehen zur Laufzeit in einem QTemporaryDir und werden mit dem
# mitkompilierten Monocypher signiert — kein openssl, keine committeten Binaerdateien,
# laeuft damit auf allen drei Plattformen gleich. Gegenprobe gegen eine „nur zu sich
# selbst passende" Krypto ist der RFC-8032-Vektor im Test.
qt_add_executable(test_updater tst_updater.cpp)
target_link_libraries(test_updater PRIVATE qtmux_updater Qt6::Test)
add_test(NAME test_updater COMMAND test_updater)

# K2 (Vertrag V2 §4.5): Die Update-Texte kommen als Hub-Katalog in der Ressource von
# qtmux_updater. Ohne appupdate_add_catalogs() bliebe alles still englisch — kein
# Baufehler. Der Test belegt die Einbettung an der Vendoring-Bauart.
qt_add_executable(test_updatercatalogs tst_updatercatalogs.cpp)
target_link_libraries(test_updatercatalogs PRIVATE qtmux_updater Qt6::Test)
add_test(NAME test_updatercatalogs COMMAND test_updatercatalogs)

# K2 (Vertrag V2): QTmux' Verdrahtung des gemeinsamen Ablaufs (UpdateBridge) —
# Einstellungen der Seite „Updates“, die einmalige Übernahme der alten
# QTmux-Schlüssel, UpgradeCode gegen installer/QTmux.wxs, Aktionen als Zahl. Den
# Ablauf selbst belegt der Hub mit eigenen Suiten; hier steht nur, was QTmux gibt.
qt_add_executable(test_updatebridge tst_updatebridge.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/UpdateBridge.cpp)
target_include_directories(test_updatebridge PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/core
    ${CMAKE_BINARY_DIR}/generated)
target_compile_definitions(test_updatebridge PRIVATE
    QTMUX_WXS_FILE="${CMAKE_CURRENT_SOURCE_DIR}/../installer/QTmux.wxs"
    QTMUX_ICON_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../resources/icons"
    QTMUX_UPDATE_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures/update")
add_dependencies(test_updatebridge qtmux_buildid)
target_link_libraries(test_updatebridge PRIVATE qtmux_core qtmux_updater Qt6::Test)
add_test(NAME test_updatebridge COMMAND test_updatebridge)

# QTMUX-163: die TLS-Zeilen des Über-Dialogs (qml/Ui/AboutTlsLines.qml, echte Datei im
# Attrappen-Modul wie test_execopendialog) mit der echten UpdateBridge, Englisch und
# Deutsch. QTMUX_ABOUT_SHOT_DIR=<ordner> legt je Sprache ein Bild ab.
qt_add_executable(test_abouttls tst_abouttls.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/UpdateBridge.cpp)
target_include_directories(test_abouttls PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/core
    ${CMAKE_BINARY_DIR}/generated)
target_compile_definitions(test_abouttls PRIVATE
    QTMUX_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/..")
add_dependencies(test_abouttls qtmux_buildid)
target_link_libraries(test_abouttls PRIVATE qtmux_core qtmux_updater
    Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Test)
add_test(NAME test_abouttls COMMAND test_abouttls)

# K2 (Vertrag V2 §4.3, §8): „Beenden und aktualisieren“ am ECHTEN Programm. Der Test
# startet qtmux als Kindprozess im Selbsttest (`--selftest-update`, eigenes Profil,
# Quelle = committetes Fixture, jede Installation ein Trockenlauf) und prüft, dass
# es sich über Main.qml `onClosing` beendet — trotz eingeschalteter Beenden-Rückfrage
# und laufender Sitzung — und die Installation erst in aboutToQuit anstößt.
qt_add_executable(test_updatequit tst_updatequit.cpp)
add_dependencies(test_updatequit qtmux)
target_compile_definitions(test_updatequit PRIVATE
    QTMUX_APP_BINARY="$<TARGET_FILE:qtmux>"
    QTMUX_UPDATE_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures/update"
    QTMUX_VERSION_STRING="${PROJECT_VERSION}"
    QTMUX_UPDATER_SOURCE_DIR="${CMAKE_SOURCE_DIR}/third_party/updater/update")
# qtmux_updater nur für den Merker und das Format der Start-Bestätigung
# (theNewVersionConfirmsItsStartAfterTheMainWindow).
target_link_libraries(test_updatequit PRIVATE Qt6::Test Qt6::Network qtmux_updater)
add_test(NAME test_updatequit COMMAND test_updatequit)
# Ein Profil („update-selftest“) für alle Läufe: nie zwei gleichzeitig. Vier
# Kindprozesse, darum mehr Zeit als ein einzelner Lauf braucht.
set_tests_properties(test_updatequit PROPERTIES TIMEOUT 300 RESOURCE_LOCK qtmux_update_selftest)

# Seite „Updates“ am geladenen QML: ein Feld mit Fokus geht nicht still verloren.
qt_add_executable(test_updatesettingspage tst_updatesettingspage.cpp)
target_link_libraries(test_updatesettingspage PRIVATE qtmux_app qtmux_appplugin Qt6::Test Qt6::Quick)
add_test(NAME test_updatesettingspage COMMAND test_updatesettingspage)
set_tests_properties(test_updatesettingspage PROPERTIES TIMEOUT 120
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
if(WIN32)
    set_target_properties(test_updatesettingspage PROPERTIES WIN32_EXECUTABLE FALSE)
endif()

# QTMUX-172: Seite „Rollensatz“ der Einstellungen aus dem echten Modul am echten RoleSetup.
qt_add_executable(test_rolesettingspage tst_rolesettingspage.cpp)
target_link_libraries(test_rolesettingspage PRIVATE qtmux_app qtmux_appplugin Qt6::Test Qt6::Quick)
target_compile_definitions(test_rolesettingspage PRIVATE QTMUX_EN_QM="${CMAKE_BINARY_DIR}/qtmux_en.qm")
add_test(NAME test_rolesettingspage COMMAND test_rolesettingspage)
set_tests_properties(test_rolesettingspage PROPERTIES TIMEOUT 120
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
if(WIN32)
    set_target_properties(test_rolesettingspage PROPERTIES WIN32_EXECUTABLE FALSE)
endif()

# QTMUX-187: Dialog „Projekteinstellungen“ aus dem echten Modul am echten Kern (ProjectSettingsDraft).
qt_add_executable(test_projectsettingsdialog tst_projectsettingsdialog.cpp)
target_link_libraries(test_projectsettingsdialog PRIVATE qtmux_app qtmux_appplugin Qt6::Test Qt6::Quick)
target_compile_definitions(test_projectsettingsdialog PRIVATE QTMUX_EN_QM="${CMAKE_BINARY_DIR}/qtmux_en.qm")
add_test(NAME test_projectsettingsdialog COMMAND test_projectsettingsdialog)
set_tests_properties(test_projectsettingsdialog PROPERTIES TIMEOUT 120
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
# Dasselbe mit breiten Zeichen wie auf dem Windows-Runner ohne Schriften: Eine Knopfreihe, die nicht umbricht,
# schiebt dort die Seite hinaus.
add_test(NAME test_projectsettingsdialog_wide COMMAND test_projectsettingsdialog)
set_tests_properties(test_projectsettingsdialog_wide PROPERTIES TIMEOUT 120
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QTMUX_TEST_WIDE_FONT=1")
if(WIN32)
    set_target_properties(test_projectsettingsdialog PROPERTIES WIN32_EXECUTABLE FALSE)
endif()

# QTMUX-187: Bausteine der Dialoge (mehrzeiliges Feld, Auswahlen, Kasten) aus dem echten Modul.
qt_add_executable(test_dialogparts tst_dialogparts.cpp)
target_link_libraries(test_dialogparts PRIVATE qtmux_app qtmux_appplugin Qt6::Test Qt6::Quick)
add_test(NAME test_dialogparts COMMAND test_dialogparts)
set_tests_properties(test_dialogparts PROPERTIES TIMEOUT 120
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
if(WIN32)
    set_target_properties(test_dialogparts PROPERTIES WIN32_EXECUTABLE FALSE)
endif()

# QTMUX-187: Entwurf der „Projekteinstellungen“, ohne Fenster.
qt_add_executable(test_projectdraft tst_projectdraft.cpp)
target_link_libraries(test_projectdraft PRIVATE qtmux_app qtmux_appplugin Qt6::Test Qt6::Quick)
add_test(NAME test_projectdraft COMMAND test_projectdraft)
set_tests_properties(test_projectdraft PROPERTIES TIMEOUT 60
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
if(WIN32)
    set_target_properties(test_projectdraft PROPERTIES WIN32_EXECUTABLE FALSE)
endif()

# QTMUX-168, P0: keine zyklische Typabhängigkeit unter qml/ (Qt 6.10 lädt das Modul sonst nicht,
# Qt 6.11 lässt es durch). Reiner Quelltext-Prüfer, ohne Gui.
qt_add_executable(test_qmltypecycles tst_qmltypecycles.cpp)
target_compile_definitions(test_qmltypecycles PRIVATE QTMUX_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/..")
target_link_libraries(test_qmltypecycles PRIVATE Qt6::Core Qt6::Test)
add_test(NAME test_qmltypecycles COMMAND test_qmltypecycles)
set_tests_properties(test_qmltypecycles PROPERTIES TIMEOUT 120)
if(WIN32)
    set_target_properties(test_qmltypecycles PROPERTIES WIN32_EXECUTABLE FALSE)
endif()

# QTMUX-168, Nachbesserung Teil A (P1, P2): die Übersicht am ECHTEN Main.qml im eigenen Prozess,
# Einstellungen und Daten im Temp-Ordner, MCP auf einem freien Port, ohne Update-Prüfung.
qt_add_executable(test_overviewmain tst_overviewmain.cpp)
target_link_libraries(test_overviewmain PRIVATE qtmux_app qtmux_appplugin Qt6::Test Qt6::Quick)
target_compile_definitions(test_overviewmain PRIVATE QTMUX_EN_QM="${CMAKE_BINARY_DIR}/qtmux_en.qm"
    QTMUX_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/..")
# Zwei Teile (Trennstelle in tst_overviewmain.cpp, main): Am Stück brauchte er am Mac 72 bis 89 s.
add_test(NAME test_overviewmain COMMAND test_overviewmain)
add_test(NAME test_overviewmain_second COMMAND test_overviewmain)
set_tests_properties(test_overviewmain PROPERTIES TIMEOUT 120
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QTMUX_TEST_PART=1")
set_tests_properties(test_overviewmain_second PROPERTIES TIMEOUT 120
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QTMUX_TEST_PART=2")
if(WIN32)
    set_target_properties(test_overviewmain PROPERTIES WIN32_EXECUTABLE FALSE)
endif()
# Jeder Fall läuft in genau einem Teil, gemessen an der Liste, die QtTest selbst führt.
add_test(NAME test_overviewmain_parts COMMAND ${CMAKE_COMMAND} -DTEST_PROGRAM=$<TARGET_FILE:test_overviewmain>
    -P "${CMAKE_CURRENT_SOURCE_DIR}/CheckTestParts.cmake")
set_tests_properties(test_overviewmain_parts PROPERTIES TIMEOUT 60
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
# Die Regeln zu Fokus und Tasten auch ohne aktives Fenster, auf jeder Plattform. Der Windows-Runner hat
# das Fenster mal aktiv, mal nicht (Laeufe 50962039113 und 51003198542): Darauf ist kein Verlass.
add_test(NAME test_overviewmain_inactive COMMAND test_overviewmain
    overviewRulesHoldWithoutAnActiveWindow sidebarFollowsTheStructure profileFromTheRoleDialog
    theWorldChangesBehindTheSettings groupOfTheSameNameStaysAGroup familyWaysInTheProgram)
set_tests_properties(test_overviewmain_inactive PROPERTIES TIMEOUT 120
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QTMUX_TEST_INACTIVE=1")

# Derselbe Messtest auf einem Bildschirm, der kleiner ist als die Mindestgröße (640 × 480).
add_test(NAME test_overviewmain_smallscreen COMMAND test_overviewmain everyDialogFitsTheSmallestWindow)
set_tests_properties(test_overviewmain_smallscreen PROPERTIES TIMEOUT 120
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen:configfile=small-screen.json;QTMUX_TEST_SMALL_SCREEN=1")

# Das Rezept „Rollen und Projekteinstellungen“ aus docs/owner-abnahmen.md, mit der Maus nachgefahren, auf frischem Profil.
add_test(NAME test_overviewmain_recipe COMMAND test_overviewmain ownerRecipe)
set_tests_properties(test_overviewmain_recipe PROPERTIES TIMEOUT 120
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QTMUX_TEST_RECIPE=1")
# Und mit breiten Zeichen auf einem englischen Rechner: Der Windows-Runner hat keine Schriften (rot im Lauf
# 51284541737), und die Standardknöpfe hießen dort „Cancel“ (rot im Lauf 51469194660).
add_test(NAME test_overviewmain_recipe_wide COMMAND test_overviewmain ownerRecipe)
set_tests_properties(test_overviewmain_recipe_wide PROPERTIES TIMEOUT 120
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QTMUX_TEST_RECIPE=1;QTMUX_TEST_WIDE_FONT=1;QTMUX_TEST_SYSTEM_LOCALE=en_US")

# Die drei Dialoge mit breiten Zeichen: Keine Zeile schiebt den Inhalt über den Rand (rot im Lauf 51874222332).
# 17, weil erst damit jede geänderte Zeile für sich zu breit wäre. Unter Windows weniger: Dort sind die Zeichen ohne
# Schriften schon doppelt so breit.
set(qtmux_dialogs_wide 17)
if(WIN32)
    set(qtmux_dialogs_wide 10)
endif()
add_test(NAME test_overviewmain_dialogs_wide COMMAND test_overviewmain dialogLinesStayInside setupDialogsInALowWindow)
set_tests_properties(test_overviewmain_dialogs_wide PROPERTIES TIMEOUT 120
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QTMUX_TEST_WIDE_FONT=${qtmux_dialogs_wide}")

# Die Seitenleiste klappt von selbst ein (QTMUX-204), am echten Main.qml.
qt_add_executable(test_sidebarmain tst_sidebarmain.cpp)
target_link_libraries(test_sidebarmain PRIVATE qtmux_app qtmux_appplugin Qt6::Test Qt6::Quick)
add_test(NAME test_sidebarmain COMMAND test_sidebarmain)
set_tests_properties(test_sidebarmain PROPERTIES TIMEOUT 180
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
if(WIN32)
    set_target_properties(test_sidebarmain PROPERTIES WIN32_EXECUTABLE FALSE)
endif()

# Lehnt das Hauptfenster das Beenden für das Update ab, ist die Beenden-Rückfrage
# danach wieder scharf (Rücksetz-Zweig in src/app/UpdateQuit.cpp).
qt_add_executable(test_updatequitreset tst_updatequitreset.cpp)
target_link_libraries(test_updatequitreset PRIVATE qtmux_app Qt6::Test Qt6::Quick)
add_test(NAME test_updatequitreset COMMAND test_updatequitreset)
set_tests_properties(test_updatequitreset PROPERTIES TIMEOUT 60
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
if(WIN32)
    set_target_properties(test_updatequitreset PROPERTIES WIN32_EXECUTABLE FALSE)
endif()

# Die App enthält den Szenen-Baustein nicht (tests/CheckNoShowcase.cmake): 0 Treffer
# für „UpdateShowcase“ und „--update-picture“ im gebauten qtmux, Positivkontrolle
# „--selftest-update“ darin; Gegenprobe an einer festen Prüfdatei und, wenn gebaut,
# am Bildziel. Läuft auch mit QTMUX_UPDATE_PICTURES=OFF.
set(qtmux_noshowcase_args
    "-DAPP=$<TARGET_FILE:qtmux>"
    "-DPROBE=${CMAKE_CURRENT_SOURCE_DIR}/fixtures/showcase-probe/probe.bin")
if(TARGET qtmux-bilder)
    list(APPEND qtmux_noshowcase_args "-DPICTURES=$<TARGET_FILE:qtmux-bilder>")
endif()
add_test(NAME test_release_has_no_showcase
    COMMAND ${CMAKE_COMMAND} ${qtmux_noshowcase_args}
        -P "${CMAKE_CURRENT_SOURCE_DIR}/CheckNoShowcase.cmake")
# Gegenprobe des Wächters selbst: Die Prüfdatei als „App“ muss ihn rot machen.
add_test(NAME test_release_has_no_showcase_bites
    COMMAND ${CMAKE_COMMAND}
        "-DAPP=${CMAKE_CURRENT_SOURCE_DIR}/fixtures/showcase-probe/probe.bin"
        "-DPROBE=${CMAKE_CURRENT_SOURCE_DIR}/fixtures/showcase-probe/probe.bin"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/CheckNoShowcase.cmake")
set_tests_properties(test_release_has_no_showcase_bites PROPERTIES
    PASS_REGULAR_EXPRESSION "App: \"UpdateShowcase\" steht [0-9]+-mal.*App: \"--update-picture\" steht [0-9]+-mal")

# Das Bildziel (nur mit QTMUX_UPDATE_PICTURES): je Fläche eine Szene als Bild.
if(TARGET qtmux-bilder)
    qt_add_executable(test_updatepictures tst_updatepictures.cpp)
    add_dependencies(test_updatepictures qtmux-bilder qtmux)
    set(qtmux_picture_logs "${CMAKE_CURRENT_BINARY_DIR}/test_updatepictures_logs")
    target_compile_definitions(test_updatepictures PRIVATE
        QTMUX_PICTURE_BINARY="$<TARGET_FILE:qtmux-bilder>"
        QTMUX_PICTURE_LOG_DIR="${qtmux_picture_logs}")
    target_link_libraries(test_updatepictures PRIVATE Qt6::Test Qt6::Network Qt6::Gui)
    # Über RunAndReport.cmake: bei Rot Exit-Code bzw. Ausnahmekennung, die QTest-Datei
    # und die Logs der Kindprozesse (ein CI-Lauf endete unter Windows rot ohne Ausgabe).
    add_test(NAME test_updatepictures
        COMMAND ${CMAKE_COMMAND}
            "-DTEST=$<TARGET_FILE:test_updatepictures>"
            "-DQTEST_FILE=${CMAKE_CURRENT_BINARY_DIR}/test_updatepictures.qtest.txt"
            "-DLOGDIR=${qtmux_picture_logs}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/RunAndReport.cmake")
    set_tests_properties(test_updatepictures PROPERTIES TIMEOUT 300)

    # Tastatur im Update-Dialog am geladenen QML, über alle Dialog-Szenen des Hubs:
    # Enter löst nur den Knopf mit dem Fokus aus, nie die Hauptaktion eines anderen.
    qt_add_executable(test_updatedialogkeys tst_updatedialogkeys.cpp)
    target_link_libraries(test_updatedialogkeys PRIVATE
        qtmux_app qtmux_appplugin qtmux_updater_showcase Qt6::Test Qt6::Quick)
    add_test(NAME test_updatedialogkeys COMMAND test_updatedialogkeys)
    set_tests_properties(test_updatedialogkeys PROPERTIES TIMEOUT 300
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    if(WIN32)
        set_target_properties(test_updatedialogkeys PROPERTIES WIN32_EXECUTABLE FALSE)
    endif()
    if(WIN32)
        set_target_properties(test_updatepictures PROPERTIES WIN32_EXECUTABLE FALSE)
    endif()
endif()

# 🔑 Diese Tests auf Windows als KONSOLEN-Programme bauen.
# `qt_add_executable` macht dort standardmaessig GUI-Programme — die schreiben
# nichts auf die Konsole, und `ctest --output-on-failure` zeigt dann NUR
# „***Failed", nicht WELCHER Fall fiel. Genau das ist im CI-Windows-Job passiert:
# ein sporadischer Fehlschlag ohne jede Diagnose. Die ConPTY-Begruendung fuer
# WIN32_EXECUTABLE (Konsolen-Vererbung an Kindshells) gilt hier nicht — keiner
# dieser Tests startet eine Kindshell.
if(WIN32)
    set_target_properties(test_updater test_updatercatalogs test_updatebridge test_updatequit test_mcpaccess test_mcpfocus test_mcpmessage test_agentinbox test_taskstore test_mcphttp test_procowner test_mcptoolroles test_mcproleaudit
                          PROPERTIES WIN32_EXECUTABLE FALSE)
endif()

# --- PTY-/ConPTY-E2E-Tests (starten echte Shells) ---------------------------
qt_add_executable(test_pty tst_pty.cpp)
target_link_libraries(test_pty PRIVATE qtmux_core Qt6::Test)

# Sitzungsgruppen (QTMUX-42): prüft die Blockbildung im SessionModel. Das Model
# liegt im QML-Modul (nicht in qtmux_core) → .cpp direkt mitkompilieren, wie bei
# test_sftp. Legt echte Shell-Sessions an, deshalb in der E2E-Kategorie.
qt_add_executable(test_sessiongroups tst_sessiongroups.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/SessionModel.cpp)
target_include_directories(test_sessiongroups PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/plugins)
target_link_libraries(test_sessiongroups PRIVATE qtmux_core Qt6::Test Qt6::Qml)

# QTMUX-166: Agent laeuft / laeuft nicht mehr. Regeln Gui-frei im Kern, dazu die Sitzung
# an einer echten /bin/sh und das Modell (darum SessionModel.cpp direkt, wie oben).
qt_add_executable(test_agentpresence tst_agentpresence.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/SessionModel.cpp)
target_include_directories(test_agentpresence PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/plugins)
target_link_libraries(test_agentpresence PRIVATE qtmux_core Qt6::Test Qt6::Qml)

qt_add_executable(test_session tst_session.cpp)
target_link_libraries(test_session PRIVATE qtmux_core Qt6::Test)

qt_add_executable(test_loginscript tst_loginscript.cpp)
target_link_libraries(test_loginscript PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_loginscript COMMAND test_loginscript)

qt_add_executable(test_pastewrite tst_pastewrite.cpp)
target_link_libraries(test_pastewrite PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_pastewrite COMMAND test_pastewrite)

if(WIN32)
    # Zweiteilige Windows-Lösung gegen Konsolen-Vererbung (sonst hängen sich die
    # ConPTY-Kindshells an eine geerbte Konsole statt an die Pseudo-Konsole):
    #  1) GUI-Subsystem  -> keine automatisch allozierte Konsole.
    #  2) run_detached.ps1 -> Start losgelöst von ctest, damit auch dessen Konsole
    #     nicht geerbt wird. Exit-Code wird durchgereicht.
    # Schließt QTmux unter Windows jedes Terminal? (QTMUX-200) Je Funktion ein Test.
    qt_add_executable(test_ptyclose tst_ptyclose.cpp)
    target_link_libraries(test_ptyclose PRIVATE qtmux_core Qt6::Test)
    set_target_properties(test_pty test_session test_sessiongroups test_agentpresence test_ptyclose
                          PROPERTIES WIN32_EXECUTABLE TRUE)
    foreach(case rounds:openAndCloseAgainAndAgain late:theReaderStartsAfterTheCancel
            tree:whatTheShellStartedEndsToo)
        string(REPLACE ":" ";" case "${case}")
        list(GET case 0 _short)
        list(GET case 1 _function)
        add_test(NAME test_ptyclose_${_short} COMMAND powershell -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/run_detached.ps1" "$<TARGET_FILE:test_ptyclose>" ${_function})
        set_tests_properties(test_ptyclose_${_short} PROPERTIES TIMEOUT 120)
    endforeach()
    foreach(t test_pty test_session test_sessiongroups test_agentpresence)
        add_test(NAME ${t} COMMAND powershell -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/run_detached.ps1" "$<TARGET_FILE:${t}>")
    endforeach()
else()
    add_test(NAME test_pty COMMAND test_pty)
    add_test(NAME test_session COMMAND test_session)
    add_test(NAME test_sessiongroups COMMAND test_sessiongroups)
    add_test(NAME test_agentpresence COMMAND test_agentpresence)
endif()
set_tests_properties(test_sessiongroups PROPERTIES ENVIRONMENT "QTMUX_TEST_TOTAL_SECONDS=100")

# --- Selbsttest des Vendoring-Wächters (QTMUX-144) ---------------------------
# Prüft tools/check-updater-sync.sh an Attrappen-Bäumen — braucht keinen
# MacPCAN-Hub und läuft darum auch in der CI. Der Wächter selbst bleibt lokal
# (Begründung im Skriptkopf). Nur mit bash: Auf Windows gibt es im ctest-Weg
# keins (System32\bash.exe wäre der WSL-Starter), und der Wächter läuft dort
# ohnehin nie (kein Hub, das DMG entsteht nur auf dem Mac).
if(NOT WIN32)
    find_program(QTMUX_BASH bash)
    if(QTMUX_BASH)
        add_test(NAME test_check_updater_sync
            COMMAND ${QTMUX_BASH} "${CMAKE_CURRENT_SOURCE_DIR}/test_check_updater_sync.sh"
                    "${CMAKE_SOURCE_DIR}/tools/check-updater-sync.sh")
    endif()
endif()

# --- macOS-Untergrenze am Bau-Baum (Hub 0.8.1, MAC-131) ----------------------
# Das Ziel steht vor project() in der obersten CMakeLists.txt; ob es beim Compiler
# ankam, sagt nur die gebaute Datei: jede Scheibe von qtmux und des eingebetteten
# update-swap muss genau dieses minos tragen, und die Info.plist des Bundles muss
# dieselbe LSMinimumSystemVersion versprechen (1.10.0: minos 27.2, Eintrag leer).
# tools/ci/macos_min_version.py ist aus dem Hub vendiert (Kontrakt 6 im
# Sync-Wächter); --selftest baut Wegwerf-Binaries mit clang und prüft jedes Urteil.
if(APPLE AND Python3_Interpreter_FOUND)
    set(_qtmux_macos_min "${CMAKE_SOURCE_DIR}/tools/ci/macos_min_version.py")
    add_test(NAME test_macos_min_version_selftest
        COMMAND "${Python3_EXECUTABLE}" -I "${_qtmux_macos_min}" --selftest)
    set_tests_properties(test_macos_min_version_selftest PROPERTIES
        PASS_REGULAR_EXPRESSION "MACOS-MIN SELFTEST OK: 6/6 cases"
        FAIL_REGULAR_EXPRESSION "MACOS-MIN (ERROR: selftest|SELFTEST WRONG)"
        TIMEOUT 120)
    add_test(NAME test_macos_min_version_app
        COMMAND "${Python3_EXECUTABLE}" -I "${_qtmux_macos_min}" "$<TARGET_FILE:qtmux>"
                --expect "${CMAKE_OSX_DEPLOYMENT_TARGET}"
                --plist "$<TARGET_BUNDLE_CONTENT_DIR:qtmux>/Info.plist")
    set_tests_properties(test_macos_min_version_app PROPERTIES
        PASS_REGULAR_EXPRESSION "MACOS-MIN OK: " TIMEOUT 60)
    add_test(NAME test_macos_min_version_swap_tool
        COMMAND "${Python3_EXECUTABLE}" -I "${_qtmux_macos_min}"
                "$<TARGET_BUNDLE_CONTENT_DIR:qtmux>/Helpers/update-swap"
                --expect "${CMAKE_OSX_DEPLOYMENT_TARGET}")
    set_tests_properties(test_macos_min_version_swap_tool PROPERTIES
        PASS_REGULAR_EXPRESSION "MACOS-MIN OK: " TIMEOUT 60)
endif()

# QTMUX-260: der Paketwächter für PCBUSB mit seinen Gegenproben, an einer mit clang gebauten
# Wegwerf-Bibliothek, also auch ohne PCBUSB. Am fertigen DMG läuft er in installer/build-dmg.sh.
if(APPLE AND Python3_Interpreter_FOUND)
    add_test(NAME test_check_pcbusb
        COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/pcbusb/check_pcbusb.py" --selftest)
    set_tests_properties(test_check_pcbusb PROPERTIES
        PASS_REGULAR_EXPRESSION "PCBUSB SELFTEST OK: 12/12 cases"
        FAIL_REGULAR_EXPRESSION "PCBUSB (ERROR|SELFTEST WRONG)" TIMEOUT 120)
    add_test(NAME test_check_rpaths
        COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/rpaths/check_rpaths.py" --selftest)
    set_tests_properties(test_check_rpaths PROPERTIES
        PASS_REGULAR_EXPRESSION "RPATH SELFTEST OK: 5/5 cases"
        FAIL_REGULAR_EXPRESSION "RPATH (ERROR|SELFTEST WRONG)" TIMEOUT 120)
endif()

# --- TLS 1.3 mit der eigenen OpenSSL 3 im Bauordner (QTMUX-163) -------------
# Derselbe Paket-Nachweis wie in den drei Paketskripten (tools/tls-probe/
# check_package.py, aus dem Hub vendiert, Kontrakt 7), hier am Bauordner: Die
# Sonde neben qtmux spricht mit einem lokalen Server, der nur TLS 1.3 annimmt, und
# muss das Backend „openssl“ mit QTmux' eigenen Bibliotheken bekommen; die
# Negativkontrolle ohne sie muss ein anderes Backend zeigen (macOS: Secure
# Transport mit -9836) oder unter Linux die OpenSSL des Systems. Unter Linux hat
# der Bauordner keinen RUNPATH zu den Bibliotheken, der Positivlauf bekommt sie
# über LD_LIBRARY_PATH: Das belegt, dass Qt mit genau diesen Bibliotheken TLS 1.3
# spricht; wo das AppImage sie ablegt, belegt installer/build-appimage.sh.
# Ohne Python 3 mit TLS 1.3 im ssl-Modul (macOS /usr/bin/python3 hat LibreSSL
# 2.8) läuft der Nachweis nicht: Der Test existiert dann trotzdem und SCHEITERT
# mit Klartext, nie ein stilles „ein Test weniger“.
# ⚠️ Nicht in einem Windows-DEBUG-Bauordner: windeployqt legt dort das Debug-Plugin
# tls\qopensslbackendd.dll ab, die Sonde des Hubs sucht qopensslbackend.dll und meldete
# den Bauordner dauerhaft rot. Laut statt still: die STATUS-Zeile beim Konfigurieren.
if(QTMUX_BUNDLE_OPENSSL AND WIN32 AND CMAKE_BUILD_TYPE STREQUAL "Debug")
    message(STATUS "test_tls_package_build_tree entfaellt im Windows-Debug-Bau "
                   "(Debug-Plugin qopensslbackendd.dll); Nachweis im Release-Bau und in build-msi.ps1")
elseif(QTMUX_BUNDLE_OPENSSL)
    set(_qtmux_tls_python_ok FALSE)
    if(Python3_Interpreter_FOUND)
        execute_process(COMMAND "${Python3_EXECUTABLE}" -I -c
                            "import ssl,sys; sys.exit(0 if getattr(ssl,'HAS_TLSv1_3',False) else 1)"
                        RESULT_VARIABLE _qtmux_tls_py_rc)
        if(_qtmux_tls_py_rc EQUAL 0)
            set(_qtmux_tls_python_ok TRUE)
        endif()
    endif()
    if(NOT _qtmux_tls_python_ok)
        message(WARNING "Kein Python 3 mit TLS 1.3 im ssl-Modul (gefunden: '${Python3_EXECUTABLE}'): "
                        "test_tls_package_build_tree wird scheitern. Python3_EXECUTABLE auf ein "
                        "Python mit OpenSSL 1.1.1 oder neuer setzen.")
        add_test(NAME test_tls_package_build_tree
            COMMAND ${CMAKE_COMMAND} -E echo
                "Kein Python 3 mit TLS 1.3 beim Konfigurieren: der Paket-Nachweis TLS 1.3 lief nicht")
    else()
        get_target_property(_qtmux_ossl_dir qtmux APPUPDATE_OPENSSL_DIR)
        get_target_property(_qtmux_ossl_version qtmux APPUPDATE_OPENSSL_VERSION)
        if(APPLE)
            set(_qtmux_tls_app "$<TARGET_BUNDLE_DIR:qtmux>")
        else()
            set(_qtmux_tls_app "$<TARGET_FILE_DIR:qtmux>")
        endif()
        add_test(NAME test_tls_package_build_tree
            COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/tls-probe/check_package.py"
                    --app "${_qtmux_tls_app}" --probe "$<TARGET_FILE:tls-probe>"
                    --openssl "${_qtmux_ossl_dir}" --expect-version "${_qtmux_ossl_version}"
                    --build-tree)
    endif()
    set_tests_properties(test_tls_package_build_tree PROPERTIES
        PASS_REGULAR_EXPRESSION "PACKAGE-CHECK OK" TIMEOUT 300)
endif()

# --- Doku-Wächter (QTMUX-34) ------------------------------------------------
# Findet doppelte Überschriften, wie sie entstehen, wenn beim Kompaktieren einer
# langen Markdown-Datei ein Block eingefügt statt ersetzt wird. Reines CMake-Skript,
# damit der Test auf allen drei Plattformen ohne sh/grep läuft.
add_test(NAME test_doc_duplicates
    COMMAND ${CMAKE_COMMAND}
        "-DDOC_FILES=${CMAKE_SOURCE_DIR}/CLAUDE.md;${CMAKE_SOURCE_DIR}/README.md;${CMAKE_SOURCE_DIR}/docs/MCP.md;${CMAKE_SOURCE_DIR}/docs/feature-referenz.md;${CMAKE_SOURCE_DIR}/docs/e2e-fallen.md"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/CheckDocDuplicates.cmake")

# --- Konsumenten-Wächter des Update-Ablaufs (Vertrag V2 §8, K2) --------------
# Im App-Code (src/, qml/) steht kein Aufruf von UpdateChecker, kein eigener
# update/-Schlüssel, kein Versionsvergleich und kein QML, das am Zustand des
# Ablaufs entscheidet. Reines CMake-Skript, läuft auf allen drei Plattformen.
add_test(NAME test_update_consumer_guard
    COMMAND ${CMAKE_COMMAND}
        "-DSRC_DIRS=src;qml" "-DROOT=${CMAKE_SOURCE_DIR}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/CheckUpdateConsumer.cmake")
# Gegenprobe des Wächters: Über tests/fixtures/update-consumer-bad (nie gebaut) muss
# jede seiner Regeln anschlagen, sonst wird dieser Test rot.
add_test(NAME test_update_consumer_guard_bites
    COMMAND ${CMAKE_COMMAND}
        "-DSRC_DIRS=src;qml" "-DROOT=${CMAKE_CURRENT_SOURCE_DIR}/fixtures/update-consumer-bad"
        -DMIN_FILES=2 -DEXPECT_ALL_RULES=ON
        -P "${CMAKE_CURRENT_SOURCE_DIR}/CheckUpdateConsumer.cmake")

# K2 (Vertrag V2 §6): Bau fürs Selbst-Ersetzen — Installationsort im MSI, unter
# macOS beide Versionsfelder der GEBAUTEN Info.plist, Vorgabe-Version des DMG und
# der Helfer im MSI-Skript. Den eingebetteten Helfer selbst vergleicht
# test_update_helper_embedded (CMakeLists.txt oben, macOS und Windows).
set(qtmux_selfupdate_args
    "-DWXS=${CMAKE_SOURCE_DIR}/installer/QTmux.wxs"
    "-DDMG_SCRIPT=${CMAKE_SOURCE_DIR}/installer/build-dmg.sh"
    "-DMSI_SCRIPT=${CMAKE_SOURCE_DIR}/installer/build-msi.ps1"
    "-DVERSION=${PROJECT_VERSION}")
if(APPLE)
    list(APPEND qtmux_selfupdate_args "-DPLIST=$<TARGET_BUNDLE_CONTENT_DIR:qtmux>/Info.plist")
endif()
add_test(NAME test_installer_self_update_contract
    COMMAND ${CMAKE_COMMAND} ${qtmux_selfupdate_args}
        -P "${CMAKE_CURRENT_SOURCE_DIR}/CheckSelfUpdateBuild.cmake")
# Gegenprobe: Über tests/fixtures/self-update-bad (nie gebaut) muss der Wächter
# genau seine 11 Befunde liefern (darunter nur auskommentierte, richtige Zeilen).
set(qtmux_selfupdate_bad "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/self-update-bad")
add_test(NAME test_installer_self_update_contract_bites
    COMMAND ${CMAKE_COMMAND}
        "-DWXS=${qtmux_selfupdate_bad}/QTmux.wxs"
        "-DPLIST=${qtmux_selfupdate_bad}/Info.plist"
        "-DDMG_SCRIPT=${qtmux_selfupdate_bad}/build-dmg.sh"
        "-DMSI_SCRIPT=${qtmux_selfupdate_bad}/build-msi.ps1"
        "-DVERSION=${PROJECT_VERSION}" -DEXPECT_PROBLEMS=11
        -P "${CMAKE_CURRENT_SOURCE_DIR}/CheckSelfUpdateBuild.cmake")

# Build-ID im eingebetteten Helfer (Hub 0.8.1, MAC-132): update-swap bzw.
# update-helper.exe trägt "<Name> build <QTMUX_BUILD_ID>" aus dem Kopf, den
# qtmux_buildid bei jedem Bau nachführt — nicht „unknown“. Gegenprobe: derselbe
# Wächter gegen den Kopf selbst als „Helfer“ (dort fehlt das Präfix) muss rot sein.
if(APPLE)
    set(_qtmux_helper "$<TARGET_BUNDLE_CONTENT_DIR:qtmux>/Helpers/update-swap")
    set(_qtmux_helper_prefix "update-swap")
elseif(WIN32)
    set(_qtmux_helper "$<TARGET_FILE:update-helper>")
    set(_qtmux_helper_prefix "update-helper")
endif()
if(DEFINED _qtmux_helper)
    add_test(NAME test_update_helper_build_id
        COMMAND ${CMAKE_COMMAND} "-DHELPER=${_qtmux_helper}"
            "-DHEADER=${qtmux_buildid_header}" "-DPREFIX=${_qtmux_helper_prefix}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/CheckHelperBuildId.cmake")
    set_tests_properties(test_update_helper_build_id PROPERTIES
        PASS_REGULAR_EXPRESSION "HELPER-BUILD-ID OK:"
        FAIL_REGULAR_EXPRESSION "HELPER-BUILD-ID (FAIL|ERROR)")
    add_test(NAME test_update_helper_build_id_bites
        COMMAND ${CMAKE_COMMAND} "-DHELPER=${qtmux_buildid_header}"
            "-DHEADER=${qtmux_buildid_header}" "-DPREFIX=${_qtmux_helper_prefix}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/CheckHelperBuildId.cmake")
    set_tests_properties(test_update_helper_build_id_bites PROPERTIES
        PASS_REGULAR_EXPRESSION "HELPER-BUILD-ID FAIL:")
endif()

# QTMUX-167/172, Stufe 2, Tranche 5: Rollenbrief und Rollensatz (Kern, ohne Platte).
qt_add_executable(test_rolebrief tst_rolebrief.cpp)
target_link_libraries(test_rolebrief PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_rolebrief COMMAND test_rolebrief)

# Rollenbrief am echten MCP-Server (Wege 1 bis 3), HTTP auf Port 0 im eigenen Prozess.
qt_add_executable(test_rolebriefserver tst_rolebriefserver.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/server/McpServer.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/server/McpAccess.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/server/McpHttp.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/server/AgentInboxClient.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/SessionModel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/Window.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/WindowModel.cpp)
target_include_directories(test_rolebriefserver PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/server
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/plugins
    ${CMAKE_BINARY_DIR}/generated)
add_dependencies(test_rolebriefserver qtmux_buildid)
target_link_libraries(test_rolebriefserver PRIVATE qtmux_core Qt6::Test Qt6::Qml Qt6::Network)
add_test(NAME test_rolebriefserver COMMAND test_rolebriefserver)
if(WIN32)
    # Konsolenprogramm wie die übrigen Server-Tests (Begründung oben bei test_mcproleaudit).
    set_target_properties(test_rolebriefserver PROPERTIES WIN32_EXECUTABLE FALSE)
endif()

qt_add_executable(test_roleset tst_roleset.cpp)
target_link_libraries(test_roleset PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_roleset COMMAND test_roleset)

# Anbindung Projekt anlegen und Rollensatz (RoleSetup liegt im QML-Modul: .cpp direkt mit).
qt_add_executable(test_rolesetup tst_rolesetup.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/RoleSetup.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/SessionModel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/Window.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/WindowModel.cpp)
target_include_directories(test_rolesetup PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/plugins
    ${CMAKE_BINARY_DIR}/generated)
add_dependencies(test_rolesetup qtmux_buildid)
target_link_libraries(test_rolesetup PRIVATE qtmux_core Qt6::Test Qt6::Qml)
add_test(NAME test_rolesetup COMMAND test_rolesetup)
if(WIN32)
    set_target_properties(test_rolesetup PROPERTIES WIN32_EXECUTABLE FALSE)
endif()

# QTMUX-167/172, Tranche 6 (Nachbesserung): die Dialoge am echten RoleSetup, über QML verbunden.
qt_add_executable(test_rolesetupqml tst_rolesetupqml.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/RoleRights.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/RoleSetup.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/SessionModel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/Window.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/WindowModel.cpp)
target_include_directories(test_rolesetupqml PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/plugins
    ${CMAKE_BINARY_DIR}/generated)
target_compile_definitions(test_rolesetupqml PRIVATE QTMUX_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/.."
    QTMUX_EN_QM="${CMAKE_BINARY_DIR}/qtmux_en.qm")
add_dependencies(test_rolesetupqml qtmux_buildid release_translations)
target_link_libraries(test_rolesetupqml PRIVATE qtmux_core Qt6::Gui Qt6::Qml Qt6::Quick
    Qt6::QuickControls2 Qt6::Test)
add_test(NAME test_rolesetupqml COMMAND test_rolesetupqml)
if(WIN32)
    set_target_properties(test_rolesetupqml PROPERTIES WIN32_EXECUTABLE FALSE)
endif()

# QTMUX-167, Tranche 6: SessionModel::membershipFor (nur lesen, für Flyout und Toast).
qt_add_executable(test_sessionmembership tst_sessionmembership.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/SessionModel.cpp)
target_include_directories(test_sessionmembership PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/plugins
    ${CMAKE_BINARY_DIR}/generated)
add_dependencies(test_sessionmembership qtmux_buildid)
target_link_libraries(test_sessionmembership PRIVATE qtmux_core Qt6::Test Qt6::Qml)
add_test(NAME test_sessionmembership COMMAND test_sessionmembership)
if(WIN32)
    set_target_properties(test_sessionmembership PROPERTIES WIN32_EXECUTABLE FALSE)
endif()

# QTMUX-169, Stufe 4, Teil 2: Auftragsbuch (Regeln als Tabelle über Rollen und Zustände,
# Verläufe, Grenzen, Laden als Daten) und seine Ablage (beschädigt, neuer, zu groß).
qt_add_executable(test_taskbook tst_taskbook.cpp)
target_link_libraries(test_taskbook PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_taskbook COMMAND test_taskbook)
qt_add_executable(test_taskbookstore tst_taskbookstore.cpp)
target_link_libraries(test_taskbookstore PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_taskbookstore COMMAND test_taskbookstore)

# QTMUX-169, Stufe 4, Teil 3: Auftragsbuch über den MCP-Server (drei Abläufe, Ablehnungen,
# Benachrichtigungen bis in den Posteingang), HTTP auf Port 0 im eigenen Prozess.
qt_add_executable(test_mcptaskbook tst_mcptaskbook.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/server/McpServer.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/server/McpAccess.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/server/McpHttp.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/server/AgentInboxClient.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/SessionModel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/Window.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/WindowModel.cpp)
target_include_directories(test_mcptaskbook PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/server
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/plugins
    ${CMAKE_BINARY_DIR}/generated)
add_dependencies(test_mcptaskbook qtmux_buildid)
target_link_libraries(test_mcptaskbook PRIVATE qtmux_core Qt6::Test Qt6::Qml Qt6::Network)
add_test(NAME test_mcptaskbook COMMAND test_mcptaskbook)
if(WIN32)
    set_target_properties(test_mcptaskbook PROPERTIES WIN32_EXECUTABLE FALSE)
endif()

# QTMUX-168, Stufe 3: Rollenfarben in `Theme` — vorhandene Werte unverändert (eingefroren in
# tests/data/theme-values.txt), Kontrast in allen mitgelieferten Schemata, Abstand zu den
# Zustandsfarben.
qt_add_executable(test_themeroles tst_themeroles.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/Theme.cpp)
target_include_directories(test_themeroles PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels)
target_compile_definitions(test_themeroles PRIVATE
    QTMUX_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/..")
target_link_libraries(test_themeroles PRIVATE qtmux_core Qt6::Gui Qt6::Qml Qt6::Test)
add_test(NAME test_themeroles COMMAND test_themeroles)
set_tests_properties(test_themeroles PROPERTIES TIMEOUT 120)
# Konsolenprogramm, sonst zeigt ctest unter Windows nur „Failed“ ohne den Fall (Begründung bei
# test_mcproleaudit; so geschehen im CI-Messlauf zu QTMUX-168, 0,49 s ohne jede Ausgabe).
if(WIN32)
    set_target_properties(test_themeroles PROPERTIES WIN32_EXECUTABLE FALSE)
endif()

# QTMUX-168, Stufe 3: QML der Rollen (Rollenzeichen, Dialog, Übersicht) in einem
# Attrappen-Modul mit dem ECHTEN Theme. QTMUX_ROLEUI_SHOT_DIR=<ordner> legt Bilder ab.
qt_add_executable(test_roleui tst_roleui.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/KeyedListModel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/RoleRights.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/ProjectSettingsSetup.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/Theme.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/RoleOverview.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/FamilySetup.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/TaskBoard.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/SessionModel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/Window.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/WindowModel.cpp)
target_include_directories(test_roleui PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/plugins ${CMAKE_BINARY_DIR}/generated)
add_dependencies(test_roleui qtmux_buildid release_translations)
target_compile_definitions(test_roleui PRIVATE
    QTMUX_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/.."
    QTMUX_EN_QM="${CMAKE_BINARY_DIR}/qtmux_en.qm")
target_link_libraries(test_roleui PRIVATE qtmux_core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Svg Qt6::Test)
qt_add_resources(test_roleui "test_roleui_res"
    PREFIX "/icons"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/../resources/icons"
    FILES "${CMAKE_CURRENT_SOURCE_DIR}/../resources/icons/caret-down.svg"
)
add_test(NAME test_roleui COMMAND test_roleui)
add_test(NAME test_roleui_second COMMAND test_roleui)
add_test(NAME test_roleui_third COMMAND test_roleui)
add_test(NAME test_roleui_fourth COMMAND test_roleui)
# Die Prüfschritte eines Auftrags in Übersicht und Flyout mit breiten Zeichen (QTMUX-187).
add_test(NAME test_taskchecks_wide COMMAND test_roleui pendingReviewsShowTheirChecks)
add_test(NAME test_flyoutchecks_wide COMMAND test_sidebarqml tileRoleTaskProgress)
set_tests_properties(test_taskchecks_wide test_flyoutchecks_wide PROPERTIES TIMEOUT 120
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QTMUX_TEST_WIDE_FONT=1")
set_tests_properties(test_roleui PROPERTIES TIMEOUT 120 ENVIRONMENT "QTMUX_TEST_PART=1;QTMUX_TEST_TOTAL_SECONDS=105")
set_tests_properties(test_roleui_second PROPERTIES TIMEOUT 120 ENVIRONMENT "QTMUX_TEST_PART=2;QTMUX_TEST_TOTAL_SECONDS=105")
set_tests_properties(test_roleui_third PROPERTIES TIMEOUT 120 ENVIRONMENT "QTMUX_TEST_PART=3;QTMUX_TEST_TOTAL_SECONDS=105")
set_tests_properties(test_roleui_fourth PROPERTIES TIMEOUT 120 ENVIRONMENT "QTMUX_TEST_PART=4;QTMUX_TEST_TOTAL_SECONDS=105")
if(WIN32)
    set_target_properties(test_roleui PROPERTIES WIN32_EXECUTABLE FALSE)
endif()

# QTMUX-168, Stufe 3, Teil B: Reihenfolge und Abschnitte der Seitenleiste (Anzeige-Modell über
# WindowModel), echte Ablage im Temp-Ordner, ohne QML.
qt_add_executable(test_sidebarmodel tst_sidebarmodel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/SidebarModel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/TaskBoard.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/SessionModel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/Window.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/WindowModel.cpp)
target_include_directories(test_sidebarmodel PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/plugins
    ${CMAKE_BINARY_DIR}/generated)
add_dependencies(test_sidebarmodel qtmux_buildid)
target_link_libraries(test_sidebarmodel PRIVATE qtmux_core Qt6::Test Qt6::Qml)
add_test(NAME test_sidebarmodel COMMAND test_sidebarmodel)
set_tests_properties(test_sidebarmodel PROPERTIES TIMEOUT 120)
if(WIN32)
    set_target_properties(test_sidebarmodel PROPERTIES WIN32_EXECUTABLE FALSE)
endif()

# QTMUX-168, Stufe 3, Teil 2: Viewmodel der Übersicht als Tabelle (lesen, Vorab-Auskunft,
# Schutz gegen neue Befunde, Ändern), echte Ablage im Temp-Ordner, ohne QML.
qt_add_executable(test_roleoverview tst_roleoverview.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/RoleOverview.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/SessionModel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/Window.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/WindowModel.cpp)
target_include_directories(test_roleoverview PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/plugins
    ${CMAKE_BINARY_DIR}/generated)
add_dependencies(test_roleoverview qtmux_buildid)
target_link_libraries(test_roleoverview PRIVATE qtmux_core Qt6::Test Qt6::Qml)
add_test(NAME test_roleoverview COMMAND test_roleoverview)
set_tests_properties(test_roleoverview PROPERTIES TIMEOUT 120)
if(WIN32)
    set_target_properties(test_roleoverview PROPERTIES WIN32_EXECUTABLE FALSE)
endif()

# QTMUX-169, Stufe 4, Teil 4: „Wartet auf Sie“ und Kacheldaten, ohne QML (TaskBoard liegt im
# QML-Modul: .cpp direkt mit).
qt_add_executable(test_taskboard tst_taskboard.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/TaskBoard.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/SessionModel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/Window.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/WindowModel.cpp)
target_include_directories(test_taskboard PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/plugins
    ${CMAKE_BINARY_DIR}/generated)
add_dependencies(test_taskboard qtmux_buildid)
target_link_libraries(test_taskboard PRIVATE qtmux_core Qt6::Test Qt6::Qml)
add_test(NAME test_taskboard COMMAND test_taskboard)
if(WIN32)
    set_target_properties(test_taskboard PROPERTIES WIN32_EXECUTABLE FALSE)
endif()

# QTMUX-169, Stufe 4, Teil 5: Rechte-Regel durchsetzen, Kern (Urteil als Tabelle, Schalter für
# nicht erkannte Aufrufer, „ändert nichts“).
qt_add_executable(test_roleenforce tst_roleenforce.cpp)
target_link_libraries(test_roleenforce PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_roleenforce COMMAND test_roleenforce)

# QTMUX-169, Stufe 4, Teil 5: Rechte-Regel durchsetzen am echten Server (je Rolle über HTTP,
# Stufen für nicht erkannte Aufrufer, Kürzen, Filtern, neue Sitzungen, kein Aussperren).
qt_add_executable(test_mcpenforce tst_mcpenforce.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/server/McpServer.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/server/McpAccess.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/server/McpHttp.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/server/AgentInboxClient.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/SessionModel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/SidebarModel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/TaskBoard.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/Window.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/WindowModel.cpp)
target_include_directories(test_mcpenforce PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/server
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/plugins
    ${CMAKE_BINARY_DIR}/generated)
add_dependencies(test_mcpenforce qtmux_buildid)
target_link_libraries(test_mcpenforce PRIVATE qtmux_core Qt6::Test Qt6::Qml Qt6::Network)
add_test(NAME test_mcpenforce COMMAND test_mcpenforce)
if(WIN32)
    set_target_properties(test_mcpenforce PROPERTIES WIN32_EXECUTABLE FALSE)
endif()

# QTMUX-170, Stufe 5: Auftragsbuch an der Familie (Prüfer an der Familie, Familien-Aufträge,
# „gehört zu“, Familienwechsel), ohne Platte.
qt_add_executable(test_taskbookfamily tst_taskbookfamily.cpp)
target_link_libraries(test_taskbookfamily PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_taskbookfamily COMMAND test_taskbookfamily)

# QTMUX-170: Familien anlegen, umbenennen, Projekte zuordnen; Folgen für offene Aufträge.
qt_add_executable(test_familyrules tst_familyrules.cpp)
target_link_libraries(test_familyrules PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_familyrules COMMAND test_familyrules)

# Anbindung dazu (liegt im QML-Modul: .cpp direkt mit).
qt_add_executable(test_familysetup tst_familysetup.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/FamilySetup.cpp)
target_include_directories(test_familysetup PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels)
target_link_libraries(test_familysetup PRIVATE qtmux_core Qt6::Test Qt6::Qml)
add_test(NAME test_familysetup COMMAND test_familysetup)

# QTMUX-187: Prüfschritte mit Kennung, Name, Prüfanweisung und Reihenfolge; Übernahme alter Ablagen.
qt_add_executable(test_checks tst_checks.cpp gate_helpers.h)
target_link_libraries(test_checks PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_checks COMMAND test_checks)

# Entwurf der Projekteinstellungen: Fehler, Folgen, Abgleich mit einem geänderten Stand.
qt_add_executable(test_projectsettingsdraft tst_projectsettingsdraft.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/ProjectSettingsDraft.cpp)
target_include_directories(test_projectsettingsdraft PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels)
target_link_libraries(test_projectsettingsdraft PRIVATE qtmux_core Qt6::Test Qt6::Qml)
add_test(NAME test_projectsettingsdraft COMMAND test_projectsettingsdraft)

# QTMUX-170: Einstellungen eines Projekts ändern (Prüfkette, Profile, Höchstzahl, Auslieferung):
# Vorschau gleich Wirkung, Bestätigung am Stand, Aufruf aus QML.
qt_add_executable(test_projectsettingssetup tst_projectsettingssetup.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/ProjectSettingsSetup.cpp)
target_include_directories(test_projectsettingssetup PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels)
target_link_libraries(test_projectsettingssetup PRIVATE qtmux_core Qt6::Test Qt6::Qml)
add_test(NAME test_projectsettingssetup COMMAND test_projectsettingssetup)

# QTMUX-169: Schalter „Rechte durchsetzen“ und die Auskunft aus dem Protokoll.
qt_add_executable(test_rolerights tst_rolerights.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/RoleRights.cpp)
target_include_directories(test_rolerights PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels)
target_link_libraries(test_rolerights PRIVATE qtmux_core Qt6::Test Qt6::Qml)
add_test(NAME test_rolerights COMMAND test_rolerights)

# Konsolenprogramme, sonst zeigt ctest unter Windows nur „Failed“ ohne den Fall (so geschehen mit
# test_hierarchystore). test_procowner steht schon oben in einer solchen Liste.
if(WIN32)
    set_target_properties(test_hierarchystore test_checks test_projectsettingsdraft test_projectsettingssetup test_rolerights test_taskbookstore
                          PROPERTIES WIN32_EXECUTABLE FALSE)
endif()

# QTMUX-166: Die für die Agentenerkennung mitgeführte Eingabezeile ist begrenzt und führt bei
# verborgener Eingabe (Passwortabfrage) nichts mit.
qt_add_executable(test_typedline tst_typedline.cpp)
target_link_libraries(test_typedline PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_typedline COMMAND test_typedline)

# QTMUX-204: Kleines Fenster ohne Informationsverlust, der Kern: Umschaltregel der Leisten, Ein-
# und Ausklappen der Seitenleiste, Kürzung und Ansagen, Meldezustand je Sitzung und Fenster.
qt_add_executable(test_barplan tst_barplan.cpp)
qt_add_executable(test_sidebarauto tst_sidebarauto.cpp)
qt_add_executable(test_shorttexts tst_shorttexts.cpp)
qt_add_executable(test_sessionalert tst_sessionalert.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/SidebarModel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/TaskBoard.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/SessionModel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/Window.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/WindowModel.cpp)
target_include_directories(test_sessionalert PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/plugins
    ${CMAKE_BINARY_DIR}/generated)
add_dependencies(test_sessionalert qtmux_buildid)
target_link_libraries(test_sessionalert PRIVATE Qt6::Qml)
# Die Brücke dazu: QML ruft, das Ergebnis ist das des Kerns.
qt_add_executable(test_smallwindow tst_smallwindow.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/SmallWindow.cpp)
target_include_directories(test_smallwindow PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels)
target_link_libraries(test_smallwindow PRIVATE Qt6::Qml)
foreach(t test_barplan test_sidebarauto test_shorttexts test_sessionalert test_smallwindow)
    target_link_libraries(${t} PRIVATE qtmux_core Qt6::Test)
    add_test(NAME ${t} COMMAND ${t})
    if(WIN32)
        set_target_properties(${t} PROPERTIES WIN32_EXECUTABLE FALSE)
    endif()
endforeach()

# QTMUX-220: das Modell hinter den Listen der Übersicht (liegt im QML-Modul: .cpp direkt mit).
qt_add_executable(test_keyedlistmodel tst_keyedlistmodel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/KeyedListModel.cpp)
target_include_directories(test_keyedlistmodel PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels)
target_link_libraries(test_keyedlistmodel PRIVATE Qt6::Test Qt6::Qml)
add_test(NAME test_keyedlistmodel COMMAND test_keyedlistmodel)
if(WIN32)
    set_target_properties(test_keyedlistmodel PROPERTIES WIN32_EXECUTABLE FALSE)
endif()

# QTMUX-210: gespeicherte Sicht. Format (mit dem echten `sessionConfig`, darum SessionModel.cpp direkt), Rechnung
# beim Wiederherstellen, Ablage in einem eigenen Ordner.
qt_add_executable(test_savedview tst_savedview.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/SessionModel.cpp)
target_include_directories(test_savedview PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels
    ${CMAKE_CURRENT_SOURCE_DIR}/../src/plugins)
target_link_libraries(test_savedview PRIVATE qtmux_core Qt6::Test Qt6::Qml)
qt_add_executable(test_savedviewplan tst_savedviewplan.cpp)
qt_add_executable(test_savedviewstore tst_savedviewstore.cpp)
foreach(t test_savedview test_savedviewplan test_savedviewstore)
    if(NOT t STREQUAL "test_savedview")
        target_link_libraries(${t} PRIVATE qtmux_core Qt6::Test)
    endif()
    if(WIN32)
        set_target_properties(${t} PROPERTIES WIN32_EXECUTABLE FALSE)
    endif()
    add_test(NAME ${t} COMMAND ${t})
endforeach()

# QTMUX-210, Teil 2: Aufbau vergleichen und übernehmen, Ordner ersetzen, Herkunft, Einstellungen. Die beiden letzten
# mit dem echten `SettingsIo`, damit der Export und die Sicht zusammenpassen.
qt_add_executable(test_savedviewstructure tst_savedviewstructure.cpp)
qt_add_executable(test_savedviewpaths tst_savedviewpaths.cpp)
foreach(t origin settings)
    qt_add_executable(test_savedview${t} tst_savedview${t}.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels/SettingsIo.cpp)
    target_include_directories(test_savedview${t} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src/viewmodels)
    target_link_libraries(test_savedview${t} PRIVATE qtmux_updater)
endforeach()
target_link_libraries(test_savedviewsettings PRIVATE Qt6::Gui)
target_compile_definitions(test_savedviewsettings PRIVATE QTMUX_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/..")
foreach(t test_savedviewstructure test_savedviewpaths test_savedvieworigin test_savedviewsettings)
    target_link_libraries(${t} PRIVATE qtmux_core Qt6::Test)
    if(WIN32)
        set_target_properties(${t} PROPERTIES WIN32_EXECUTABLE FALSE)
    endif()
    add_test(NAME ${t} COMMAND ${t})
endforeach()

# Menüeinträge, die Qt unter macOS am Text erkennt und ins Programm-Menü legt (QTMUX-225): der Wächter über die Texte beider
# Sprachen, auf jeder Plattform.
qt_add_executable(test_menuroles tst_menuroles.cpp UnseenMain.h)
target_link_libraries(test_menuroles PRIVATE qtmux_app qtmux_appplugin Qt6::Test Qt6::Quick)
add_test(NAME test_menuroles COMMAND test_menuroles)
set_tests_properties(test_menuroles PROPERTIES TIMEOUT 120 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
if(WIN32)
    set_target_properties(test_menuroles PROPERTIES WIN32_EXECUTABLE FALSE)
endif()

# QTMUX-260: Quelle der Bibliothek PCBUSB in „Über QTmux“ am echten Main.qml. Das Plugin ist eine Attrappe mit der Kennung
# des CAN-Plugins, damit der Test auch ohne PCBUSB läuft. QTMUX_ABOUT_SHOT_DIR=<ordner> legt Bilder ab.
qt_add_plugin(qtmux_can_standin_plugin CanStandInPlugin.cpp)
target_link_libraries(qtmux_can_standin_plugin PRIVATE qtmux_core Qt6::Core)
set_target_properties(qtmux_can_standin_plugin PROPERTIES LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/standin")
qt_add_executable(test_aboutpcbusb tst_aboutpcbusb.cpp UnseenMain.h)
target_compile_definitions(test_aboutpcbusb PRIVATE QTMUX_STANDIN_PLUGIN="$<TARGET_FILE:qtmux_can_standin_plugin>")
target_link_libraries(test_aboutpcbusb PRIVATE qtmux_app qtmux_appplugin Qt6::Test Qt6::Quick)
add_dependencies(test_aboutpcbusb qtmux_can_standin_plugin)
add_test(NAME test_aboutpcbusb COMMAND test_aboutpcbusb)
set_tests_properties(test_aboutpcbusb PROPERTIES TIMEOUT 120 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
if(WIN32)
    set_target_properties(test_aboutpcbusb PROPERTIES WIN32_EXECUTABLE FALSE)
endif()

# QTMUX-221: Rückfrage vor dem Schließen. Regel, Messung an der Sitzung und Wächter über qml/ ohne Oberfläche; die Abläufe
# am echten Main.qml, je Fall ein eigener Programmstart.
qt_add_executable(test_closerule tst_closerule.cpp)
target_compile_definitions(test_closerule PRIVATE QTMUX_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/..")
target_link_libraries(test_closerule PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_closerule COMMAND test_closerule)
set_tests_properties(test_closerule PROPERTIES TIMEOUT 120)
qt_add_executable(test_closeask tst_closeask.cpp UnseenMain.h)
target_compile_definitions(test_closeask PRIVATE QTMUX_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/..")
target_link_libraries(test_closeask PRIVATE qtmux_app qtmux_appplugin Qt6::Test Qt6::Quick)
add_test(NAME test_closeask COMMAND test_closeask)
set_tests_properties(test_closeask PROPERTIES TIMEOUT 120 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
if(WIN32)
    set_target_properties(test_closerule test_closeask PROPERTIES WIN32_EXECUTABLE FALSE)
endif()

# QTMUX-236: Dateien, die beim Start gesperrt sind. Leser, beide Ablagen und der Hinweis am echten Main.qml.
qt_add_executable(test_startlock tst_startlock.cpp UnseenMain.h)
target_link_libraries(test_startlock PRIVATE qtmux_app qtmux_appplugin Qt6::Test Qt6::Quick)
add_test(NAME test_startlock COMMAND test_startlock)
set_tests_properties(test_startlock PROPERTIES TIMEOUT 120 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
# Mit breiten Zeichen reicht der rote Hinweis über seine Grenze (40 % der Fensterhöhe) und muss rollen; mit gewöhnlichen nie.
add_test(NAME test_startlock_wide COMMAND test_startlock theWindowSaysSo)
set_tests_properties(test_startlock_wide PROPERTIES TIMEOUT 120 ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QTMUX_TEST_WIDE_FONT=12")
if(WIN32)
    set_target_properties(test_startlock PROPERTIES WIN32_EXECUTABLE FALSE)
endif()

# QTMUX-238: Verlaufsdateien, die beim Start nicht zu lesen sind. Am Modell und am echten Main.qml.
qt_add_executable(test_historykept tst_historykept.cpp UnseenMain.h)
target_link_libraries(test_historykept PRIVATE qtmux_app qtmux_appplugin Qt6::Test Qt6::Quick)
add_test(NAME test_historykept COMMAND test_historykept)
set_tests_properties(test_historykept PROPERTIES TIMEOUT 120 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
if(WIN32)
    set_target_properties(test_historykept PROPERTIES WIN32_EXECUTABLE FALSE)
endif()

# QTMUX-210: gespeicherte Sichten am echten Main.qml, vom Speichern bis zum Bericht.
qt_add_executable(test_viewsmain tst_viewsmain.cpp UnseenMain.h)
target_link_libraries(test_viewsmain PRIVATE qtmux_app qtmux_appplugin Qt6::Test Qt6::Quick)
add_test(NAME test_viewsmain COMMAND test_viewsmain)
set_tests_properties(test_viewsmain PROPERTIES TIMEOUT 180 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
if(WIN32)
    set_target_properties(test_viewsmain PROPERTIES WIN32_EXECUTABLE FALSE)
endif()

# QTMUX-246: Fehlt ein gespeicherter Schlüssel, geht kein anderer Wert verloren.
qt_add_executable(test_settingsupgrade tst_settingsupgrade.cpp UnseenMain.h)
target_link_libraries(test_settingsupgrade PRIVATE qtmux_app qtmux_appplugin Qt6::Test Qt6::Quick)
target_compile_definitions(test_settingsupgrade PRIVATE QTMUX_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/..")
add_test(NAME test_settingsupgrade COMMAND test_settingsupgrade)
set_tests_properties(test_settingsupgrade PROPERTIES TIMEOUT 180 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
if(WIN32)
    set_target_properties(test_settingsupgrade PROPERTIES WIN32_EXECUTABLE FALSE)
endif()

# QTMUX-252: fünf Fehler der Einstellungen. Die Tastenwahl als Funktion, alles andere am echten Main.qml.
qt_add_executable(test_quakekey tst_quakekey.cpp SilentHotkey.h)
target_link_libraries(test_quakekey PRIVATE qtmux_core Qt6::Test)
add_test(NAME test_quakekey COMMAND test_quakekey)
qt_add_executable(test_settingsfixes tst_settingsfixes.cpp UnseenMain.h)
target_link_libraries(test_settingsfixes PRIVATE qtmux_app qtmux_appplugin Qt6::Test Qt6::Quick)
add_test(NAME test_settingsfixes COMMAND test_settingsfixes)
set_tests_properties(test_settingsfixes PROPERTIES TIMEOUT 120 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
if(WIN32)
    set_target_properties(test_quakekey test_settingsfixes PROPERTIES WIN32_EXECUTABLE FALSE)
endif()

# QTMUX-253: Verbindungen, Geheimnisse, Farbschemata, Kürzel und Vorlage gehen nie still verloren.
qt_add_executable(test_silentloss tst_silentloss.cpp UnseenMain.h)
target_link_libraries(test_silentloss PRIVATE qtmux_app qtmux_appplugin Qt6::Test Qt6::Quick)
add_test(NAME test_silentloss COMMAND test_silentloss)
set_tests_properties(test_silentloss PROPERTIES TIMEOUT 240 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
if(WIN32)
    set_target_properties(test_silentloss PROPERTIES WIN32_EXECUTABLE FALSE)
endif()

# QTMUX-254: Startzeilen, die auf den Menschen warten.
qt_add_executable(test_loginheld tst_loginheld.cpp UnseenMain.h WireBackend.h)
target_link_libraries(test_loginheld PRIVATE qtmux_app qtmux_appplugin Qt6::Test Qt6::Quick)
target_compile_definitions(test_loginheld PRIVATE QTMUX_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/..")
add_test(NAME test_loginheld COMMAND test_loginheld)
set_tests_properties(test_loginheld PROPERTIES TIMEOUT 120 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
if(WIN32)
    set_target_properties(test_loginheld PROPERTIES WIN32_EXECUTABLE FALSE)
endif()

# QTMUX-210: dieselben Dialoge mit einer Sicht von einem anderen Rechner, zwei getrennte Profile.
qt_add_executable(test_viewstravel tst_viewstravel.cpp UnseenMain.h)
target_link_libraries(test_viewstravel PRIVATE qtmux_app qtmux_appplugin Qt6::Test Qt6::Quick)
add_test(NAME test_viewstravel COMMAND test_viewstravel)
set_tests_properties(test_viewstravel PROPERTIES TIMEOUT 180 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
if(WIN32)
    set_target_properties(test_viewstravel PROPERTIES WIN32_EXECUTABLE FALSE)
endif()

# Das wirkliche native Menü (QTMUX-225), gelesen aus NSApp.mainMenu, am echten Main.qml. Braucht das Plugin cocoa; das
# Hauptfenster bleibt dabei unsichtbar, und der Prozess bekommt kein Dock-Symbol und nicht den Fokus.
if(APPLE)
    enable_language(OBJCXX)
    find_package(Qt6 REQUIRED COMPONENTS GuiPrivate)
    qt_add_executable(test_nativemenu tst_nativemenu.mm UnseenMain.h)
    target_link_libraries(test_nativemenu PRIVATE qtmux_app qtmux_appplugin Qt6::Test Qt6::Quick Qt6::GuiPrivate
        "-framework AppKit")
    add_test(NAME test_nativemenu COMMAND test_nativemenu)
    set_tests_properties(test_nativemenu PROPERTIES TIMEOUT 120
        ENVIRONMENT "QT_QPA_PLATFORM=cocoa;QT_MAC_DISABLE_FOREGROUND_APPLICATION_TRANSFORM=1")
endif()

# --- Windows: Kein Kindprozess überlebt seinen Test (QTMUX-171) --------------
# Für JEDES Testprogramm, auch künftige; darum als Letztes in dieser Datei: neue Testprogramme darüber. Was danach steht,
# bekommt den Baustein nicht, und der Riegel unten hält den Bau an.
if(WIN32)
    get_property(_qtmux_targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
    foreach(t IN LISTS _qtmux_targets)
        get_target_property(_qtmux_type ${t} TYPE)
        get_target_property(_qtmux_libs ${t} LINK_LIBRARIES)
        if(_qtmux_type STREQUAL "EXECUTABLE" AND "Qt6::Test" IN_LIST _qtmux_libs)
            target_sources(${t} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/WinTestChildren.cpp")
        endif()
    endforeach()
    # Funktionsnamen für die Stapel aus WinStacks.h, auch im Release-Bau. Nur der Linker, nur diese Testprogramme:
    # qtmux_core bleibt, wie es ausgeliefert wird.
    if(MSVC)
        foreach(t test_ptyclose test_sessiongroups test_roleui test_viewsmain test_viewstravel)
            target_link_options(${t} PRIVATE /DEBUG $<$<NOT:$<CONFIG:Debug>>:/OPT:REF> $<$<NOT:$<CONFIG:Debug>>:/OPT:ICF>)
        endforeach()
    endif()
endif()

# Der Riegel dazu, auf jeder Plattform: Ein Programm unter dem Block oben fiele sonst nur unter Windows auf, und dort erst, wenn
# es hängt (bis 2026-12-27 fehlte der Baustein so bei sieben Programmen).
file(STRINGS "${CMAKE_CURRENT_LIST_FILE}" _qtmux_lines REGEX "^(# --- Windows: Kein Kindprozess|qt_add_executable\\(|add_executable\\()")
list(POP_BACK _qtmux_lines _qtmux_last)
if(NOT _qtmux_last MATCHES "Kein Kindprozess")
    message(FATAL_ERROR "tests/CMakeLists.txt: „${_qtmux_last}“ steht unter dem Windows-Block; er muss der letzte sein.")
endif()
