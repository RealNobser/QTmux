# MacPCAN-Plugin (QTMUX-9) — erstes echtes QTmux-Plugin: CAN-Bus als Terminal-Backend.
#
# Nur macOS. Die proprietäre (aber redistributierbare) PCBUSB-Bibliothek (UV Software)
# wird NICHT ins Repo gelegt — sie wird zur Build-Zeit gesucht (analog Clink-Erkennung).
# Fehlt sie, wird das Plugin übersprungen (kein Build-Fehler). Suchreihenfolge für das
# PCBUSB-Verzeichnis (muss include/PCBUSB.h + lib/libPCBUSB.dylib enthalten):
#   1. -DQTMUX_PCBUSB_DIR=… (bzw. Umgebungsvariable QTMUX_PCBUSB_DIR)
#   2. repo-lokal third_party/PCBUSB (git-ignoriert)
#   3. Nachbar-Checkout ../MacPCAN/third_party/PCBUSB
#
# Die Bibliothek darf nur vollständig und mit ihren Texten weitergegeben werden: EULA, Copyright
# und README kommen aus demselben Ordner wie sie ins Bündel. Fehlt dort etwas oder passt die
# Version nicht zu cmake/Pcbusb.cmake, endet das Konfigurieren (QTMUX-260).

if(NOT APPLE)
    return()
endif()

# Für installer/build-dmg.sh; ohne PCBUSB gibt es die Datei nicht, auch keine von früher.
set(_pcbusb_info "${CMAKE_BINARY_DIR}/qtmux-pcbusb.txt")
file(REMOVE "${_pcbusb_info}")

set(_pcbusb_candidates
    "${QTMUX_PCBUSB_DIR}"
    "$ENV{QTMUX_PCBUSB_DIR}"
    "${CMAKE_SOURCE_DIR}/third_party/PCBUSB"
    "${CMAKE_SOURCE_DIR}/../MacPCAN/third_party/PCBUSB"
)
set(_pcbusb_dir "")
foreach(_cand IN LISTS _pcbusb_candidates)
    if(_cand AND EXISTS "${_cand}/include/PCBUSB.h" AND EXISTS "${_cand}/lib/libPCBUSB.dylib")
        set(_pcbusb_dir "${_cand}")
        break()
    endif()
endforeach()

if(NOT _pcbusb_dir)
    message(STATUS "MacPCAN-Plugin: PCBUSB nicht gefunden — übersprungen "
                   "(setze -DQTMUX_PCBUSB_DIR=<Pfad zu .../PCBUSB>, um es zu bauen).")
    return()
endif()
message(STATUS "MacPCAN-Plugin: PCBUSB gefunden in ${_pcbusb_dir}")

set(_pcbusb_name "libPCBUSB.${QTMUX_PCBUSB_VERSION}.dylib")
set(_pcbusb_dylib "${_pcbusb_dir}/lib/${_pcbusb_name}")
set(_pcbusb_texts "")
foreach(_text IN ITEMS LICENSE COPYRIGHT README)
    set(_file "${_pcbusb_dir}/${_text}")
    set(_size 0)
    if(EXISTS "${_file}" AND NOT IS_DIRECTORY "${_file}")
        file(SIZE "${_file}" _size)
    endif()
    if(_size EQUAL 0)
        message(FATAL_ERROR "PCBUSB in ${_pcbusb_dir}: ${_text} fehlt oder ist leer. Die Bibliothek darf nur "
                            "vollständig weitergegeben werden (LICENSE, COPYRIGHT, README).")
    endif()
    list(APPEND _pcbusb_texts "${_file}")
endforeach()
file(REAL_PATH "${_pcbusb_dir}/lib/libPCBUSB.dylib" _pcbusb_linked)
get_filename_component(_pcbusb_linked "${_pcbusb_linked}" NAME)
if(NOT EXISTS "${_pcbusb_dylib}" OR NOT _pcbusb_linked STREQUAL _pcbusb_name)
    message(FATAL_ERROR "PCBUSB in ${_pcbusb_dir}: libPCBUSB.dylib ist ${_pcbusb_linked}, erwartet ${_pcbusb_name} "
                        "(QTMUX_PCBUSB_VERSION in cmake/Pcbusb.cmake).")
endif()
file(WRITE "${_pcbusb_info}" "dir=${_pcbusb_dir}\nversion=${QTMUX_PCBUSB_VERSION}\nurl=${QTMUX_PCBUSB_URL}\n")

qt_add_plugin(qtmux_macpcan_plugin
    MacPcanPlugin.cpp
    vendor/core/CanService.cpp
    vendor/drivers/PcanDevice.cpp
    vendor/drivers/MockDevice.cpp
)
target_compile_features(qtmux_macpcan_plugin PRIVATE cxx_std_20)
target_include_directories(qtmux_macpcan_plugin PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"          # CanText.h + QTmuxPlugin.h (via qtmux_core)
    "${CMAKE_CURRENT_SOURCE_DIR}/vendor"   # core/… und drivers/… Includes
    "${_pcbusb_dir}/include"               # PCBUSB.h
)
# qtmux_core liefert die SDK-Header (src/plugins) und das Meta-Objekt von
# ITerminalBackend (statisch dazugelinkt); PCBUSB die CAN-Hardware-Anbindung.
target_link_libraries(qtmux_macpcan_plugin PRIVATE
    qtmux_core Qt6::Core "${_pcbusb_dylib}")
# Die Kopierschritte unten laufen nur nach dem Linken: Ein geänderter Text muss es auslösen.
set_property(TARGET qtmux_macpcan_plugin APPEND PROPERTY LINK_DEPENDS ${_pcbusb_texts})

# @rpath-Auflösung der PCBUSB-dylib (install_name = @rpath/…): sowohl neben
# dem Plugin (Build-Baum, <build>/plugins) als auch im App-Bundle (Contents/PlugIns →
# ../Frameworks). Nur diese beiden, auch im Bauordner: CMake trüge sonst den PCBUSB-Ordner als
# festen Suchpfad ein, und macdeployqt kürzte darüber die Bibliothek (QTMUX-260). Qt bringt das
# ladende Programm mit.
set_target_properties(qtmux_macpcan_plugin PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins"
    BUILD_WITH_INSTALL_RPATH ON
    INSTALL_RPATH "@loader_path;@loader_path/../Frameworks"
)

# Für den Build-Baum: dylib neben das Plugin legen (@loader_path).
add_custom_command(TARGET qtmux_macpcan_plugin POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${_pcbusb_dylib}" "${CMAKE_BINARY_DIR}/plugins/"
    COMMENT "PCBUSB-dylib neben das MacPCAN-Plugin kopieren (Build-Baum)"
    VERBATIM)

# Fürs App-Bundle: Plugin nach Contents/PlugIns, dylib nach Contents/Frameworks.
add_custom_command(TARGET qtmux_macpcan_plugin POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory
            "$<TARGET_BUNDLE_CONTENT_DIR:qtmux>/PlugIns"
            "$<TARGET_BUNDLE_CONTENT_DIR:qtmux>/Frameworks"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<TARGET_FILE:qtmux_macpcan_plugin>"
            "$<TARGET_BUNDLE_CONTENT_DIR:qtmux>/PlugIns/$<TARGET_FILE_NAME:qtmux_macpcan_plugin>"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${_pcbusb_dylib}"
            "$<TARGET_BUNDLE_CONTENT_DIR:qtmux>/Frameworks/${_pcbusb_name}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${_pcbusb_dir}/LICENSE"
            "$<TARGET_BUNDLE_CONTENT_DIR:qtmux>/Resources/PCBUSB-LICENSE.txt"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${_pcbusb_dir}/COPYRIGHT"
            "$<TARGET_BUNDLE_CONTENT_DIR:qtmux>/Resources/PCBUSB-COPYRIGHT.txt"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${_pcbusb_dir}/README"
            "$<TARGET_BUNDLE_CONTENT_DIR:qtmux>/Resources/PCBUSB-README.txt"
    COMMENT "MacPCAN-Plugin + PCBUSB-dylib + EULA, Copyright, README ins qtmux.app-Bundle kopieren"
    VERBATIM)
