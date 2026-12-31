# EINZIGE Stelle für die Version der Bibliothek PCBUSB, die das macOS-Paket mitbringt
# (QTMUX-260). Daraus folgen Dateiname (plugins/macpcan), Anzeige und Link in „Über QTmux“
# (cmake/Version.h.in) und die Erwartung des Paketwächters (tools/pcbusb/check_pcbusb.py).
set(QTMUX_PCBUSB_VERSION "0.13")
set(QTMUX_PCBUSB_URL "https://github.com/mac-can/PCBUSB-Library/releases/tag/v${QTMUX_PCBUSB_VERSION}")

# NOTICE und README sind reiner Text und nennen beides ausgeschrieben: Läuft es auseinander, endet das Konfigurieren.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_LIST_DIR}/../NOTICE" "${CMAKE_CURRENT_LIST_DIR}/../README.md")
file(READ "${CMAKE_CURRENT_LIST_DIR}/../README.md" _qtmux_readme)
# Je einmal im deutschen und im englischen Teil, Linktext und Adresse.
string(REGEX MATCHALL "PCBUSB [0-9][0-9.]*|PCBUSB-Library/releases/tag/v[0-9.]+" _qtmux_links "${_qtmux_readme}")
set(_qtmux_want "PCBUSB ${QTMUX_PCBUSB_VERSION}" "PCBUSB-Library/releases/tag/v${QTMUX_PCBUSB_VERSION}")
if(NOT _qtmux_links STREQUAL "${_qtmux_want};${_qtmux_want}")
    message(FATAL_ERROR "README.md nennt PCBUSB nicht zweimal mit Text und Link in der Version aus cmake/Pcbusb.cmake: ${_qtmux_links}")
endif()
file(READ "${CMAKE_CURRENT_LIST_DIR}/../NOTICE" _qtmux_notice)
string(REPLACE "\r\n" "\n" _qtmux_notice "${_qtmux_notice}")
foreach(_line IN ITEMS "    Version: ${QTMUX_PCBUSB_VERSION}" "    Source: MacCAN, ${QTMUX_PCBUSB_URL}")
    string(FIND "${_qtmux_notice}" "\n${_line}\n" _at)
    if(_at EQUAL -1)
        message(FATAL_ERROR "NOTICE nennt PCBUSB nicht mit der Version aus cmake/Pcbusb.cmake; erwartet die Zeile:\n${_line}")
    endif()
endforeach()
