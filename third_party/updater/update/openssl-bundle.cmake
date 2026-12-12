# openssl-bundle.cmake — the OpenSSL 3 libraries an app carries, so that Qt
# speaks TLS 1.3 on every system, and the one call that puts them into it.
#
#   include(<this update folder>/openssl-bundle.cmake)
#   appupdate_bundle_openssl(<app target> [CHECK_TEST <test name>])
#
# Why: Qt 6 picks its TLS backend at run time. On macOS, without OpenSSL
# libraries it can load, that is Secure Transport, which ends at TLS 1.2; a
# server that accepts TLS 1.3 only is then out of reach (handshake error
# -9836), the update check included. With libssl/libcrypto 3 that Qt can load
# it takes its "openssl" backend instead (measured on every system: macOS,
# Windows 11, Linux).
#
# CANONICAL: consumers that vendor this folder include this file themselves;
# the hub includes it whenever it defines MacPCANUpdater, so a consumer that
# adds the hub with add_subdirectory only calls the function (from any
# directory: the pins live inside the functions).
#
# What the call does:
#   - at configure time it fetches the package for this system from the
#     mirror below and checks its sha256 against the pin in this file. A
#     cached copy is checked the same way before it is used; a wrong one is
#     fetched again and checked again. There is no other source and no
#     fallback: no match, no configure.
#   - it unpacks the package into the build tree and, after every build of
#     the app, copies the two libraries to where the app's Qt looks for them
#     and the OpenSSL license text (Apache License 2.0) next to the app:
#       macOS    Contents/Resources/OpenSSL-LICENSE.txt
#       Windows  OpenSSL-LICENSE.txt next to the exe
#       Linux    <exe dir>/openssl/LICENSE.txt (AppImage: usr/share/doc/openssl/)
#     The libraries:
#       macOS    <app>.app/Contents/Frameworks/libssl.3.dylib, libcrypto.3.dylib
#       Windows  libssl-3-x64.dll, libcrypto-3-x64.dll next to the app's exe
#       Linux    libssl.so.3, libcrypto.so.3 into <exe dir>/openssl/ — the
#                AppImage step copies them to usr/lib (a build run from the
#                build tree keeps using the system's OpenSSL 3);
#   - it sets the target properties APPUPDATE_OPENSSL_DIR (the unpacked
#     package: the libraries, LICENSE.txt and BUILDINFO.txt) and
#     APPUPDATE_OPENSSL_VERSION (for the package check), and writes
#     <binary dir>/<app>-openssl.txt with that folder and the file names, for
#     the packaging scripts;
#   - CHECK_TEST <name> adds a test that compares the copies with the package
#     byte for byte (it fails when a copy is missing). Testing must be enabled
#     for the calling directory, as for appupdate_embed_install_helpers().
#
# Packaging, per system (the call cannot do it; see the consumer checklist):
#   macOS    nothing extra: macdeployqt keeps the two files and adds the
#            Qt plugin tls/libqopensslbackend.dylib; the signing step signs
#            them with the rest of Contents/Frameworks.
#   Windows  copy the two DLLs and OpenSSL-LICENSE.txt into the staging
#            folder and run windeployqt
#            with --force-openssl: without it windeployqt leaves
#            plugins/tls/qopensslbackend.dll out, and the DLLs are dead weight.
#   Linux    copy the two files into AppDir/usr/lib before linuxdeploy and
#            LICENSE.txt to AppDir/usr/share/doc/openssl/.
# Then check the finished package with the package check of the hub, never
# with a build tree.
#
# The libraries look for nothing on the machine: no engine and no module can
# be loaded (no dso; the engines that exist are built in), and the built-in folders point to places a normal user
# cannot create (macOS and Linux: a folder below /nonexistent; Windows: only
# from a registry key under HKLM that only administrators can write, and
# nothing when it is missing), so there is no configuration file in them.
# One way in stays: Qt asks OpenSSL to load its configuration, and OpenSSL
# then honours OPENSSL_CONF from the user's own environment (measured: a
# CipherSuites line there breaks the handshake; MaxProtocol is overridden by
# Qt; a broken file is ignored). That is the user's own setting, not a place
# another user can write. Without dso and modules it cannot load code.
# Certificates come from the system (Qt hands the system roots to OpenSSL).

include_guard(GLOBAL)

# The pinned packages. <version>-<build> names the mirror folder; a rebuild
# of the same version gets a new folder, and old folders stay, so older
# releases keep building.
# A macro, called inside every function below: the pins must not depend on
# the directory that included this file. With include_guard(GLOBAL) a second
# include() elsewhere is skipped, and plain variables set here would be
# invisible to a call from any other directory.
macro(_appupdate_openssl_pins)
    set(APPUPDATE_OPENSSL_VERSION "3.5.10")
    set(APPUPDATE_OPENSSL_PIN "3.5.10-48877195062")
    set(APPUPDATE_OPENSSL_MIRROR "https://nobser.de/updates/tools/openssl")
    set(APPUPDATE_OPENSSL_SHA256_macos-universal "cbaf4f973e6769fa35f002cb4d1b54b4fc2efe4c654940c28664cb461e8d5104")
    set(APPUPDATE_OPENSSL_SHA256_linux-x86_64 "9b378c4a3934dc3a33dfc4d72e644b18f53b051d0b029064feb1c7a5dd28c9c1")
    set(APPUPDATE_OPENSSL_SHA256_windows-x64 "e9e53684b05f816e116ff0df4558ae227b48ca7d517219977a27fe9a8faa4a2f")
endmacro()

function(_appupdate_openssl_platform out_tag out_files)
    if(APPLE)
        set(${out_tag} "macos-universal" PARENT_SCOPE)
        set(${out_files} "libssl.3.dylib;libcrypto.3.dylib" PARENT_SCOPE)
    elseif(WIN32)
        if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8 OR CMAKE_SYSTEM_PROCESSOR MATCHES "^(ARM|arm|aarch)")
            message(FATAL_ERROR "appupdate_bundle_openssl: only Windows x64 has a package")
        endif()
        set(${out_tag} "windows-x64" PARENT_SCOPE)
        set(${out_files} "libssl-3-x64.dll;libcrypto-3-x64.dll" PARENT_SCOPE)
    elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        if(NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$")
            message(FATAL_ERROR "appupdate_bundle_openssl: only Linux x86_64 has a package "
                                "(this is ${CMAKE_SYSTEM_PROCESSOR})")
        endif()
        set(${out_tag} "linux-x86_64" PARENT_SCOPE)
        set(${out_files} "libssl.so.3;libcrypto.so.3" PARENT_SCOPE)
    else()
        message(FATAL_ERROR "appupdate_bundle_openssl: no package for ${CMAKE_SYSTEM_NAME}")
    endif()
endfunction()

# Fetches and unpacks the package once per build tree; returns the folder.
function(_appupdate_openssl_fetch tag out_dir)
    _appupdate_openssl_pins()
    get_property(_done GLOBAL PROPERTY APPUPDATE_OPENSSL_DIR_${tag})
    if(_done)
        set(${out_dir} "${_done}" PARENT_SCOPE)
        return()
    endif()
    set(_sha "${APPUPDATE_OPENSSL_SHA256_${tag}}")
    if(NOT _sha MATCHES "^[0-9a-f]+$" OR NOT APPUPDATE_OPENSSL_PIN MATCHES "^[0-9.]+-[0-9]+$")
        message(FATAL_ERROR "appupdate_bundle_openssl: no pinned package for ${tag} yet")
    endif()
    string(LENGTH "${_sha}" _len)
    if(NOT _len EQUAL 64)
        message(FATAL_ERROR "appupdate_bundle_openssl: the pin for ${tag} is no sha256")
    endif()
    set(_name "openssl-${APPUPDATE_OPENSSL_VERSION}-${tag}")
    set(_url "${APPUPDATE_OPENSSL_MIRROR}/${APPUPDATE_OPENSSL_PIN}/${_name}.tar.gz")
    set(_root "${CMAKE_BINARY_DIR}/_appupdate_openssl/${APPUPDATE_OPENSSL_PIN}")
    set(_archive "${_root}/${_name}.tar.gz")

    set(_have FALSE)
    if(EXISTS "${_archive}")
        file(SHA256 "${_archive}" _got)
        if(_got STREQUAL _sha)
            set(_have TRUE)
        else()
            message(STATUS "appupdate_bundle_openssl: cached ${_name}.tar.gz does not match its pin, fetching again")
            file(REMOVE "${_archive}")
        endif()
    endif()
    if(NOT _have)
        message(STATUS "appupdate_bundle_openssl: fetching ${_url}")
        # Bounded: a mirror that stops answering must not hold the configure
        # step (or a CI job) until its own time limit.
        file(DOWNLOAD "${_url}" "${_archive}.part" TLS_VERIFY ON STATUS _st
             TIMEOUT 600 INACTIVITY_TIMEOUT 60)
        list(GET _st 0 _rc)
        if(NOT _rc EQUAL 0)
            file(REMOVE "${_archive}.part")
            message(FATAL_ERROR "appupdate_bundle_openssl: download of ${_url} failed: ${_st}")
        endif()
        file(SHA256 "${_archive}.part" _got)
        if(NOT _got STREQUAL _sha)
            file(REMOVE "${_archive}.part")
            message(FATAL_ERROR "appupdate_bundle_openssl: ${_name}.tar.gz has sha256 ${_got}, pinned ${_sha}")
        endif()
        file(RENAME "${_archive}.part" "${_archive}")
    endif()

    # Unpack afresh on every configure: what lies in the build tree is always
    # what the checked archive holds.
    set(_dir "${_root}/${_name}")
    file(REMOVE_RECURSE "${_dir}")
    file(ARCHIVE_EXTRACT INPUT "${_archive}" DESTINATION "${_root}")
    if(NOT EXISTS "${_dir}/BUILDINFO.txt" OR NOT EXISTS "${_dir}/LICENSE.txt")
        message(FATAL_ERROR "appupdate_bundle_openssl: ${_name}.tar.gz has no ${_name}/ with BUILDINFO.txt and LICENSE.txt")
    endif()
    set_property(GLOBAL PROPERTY APPUPDATE_OPENSSL_DIR_${tag} "${_dir}")
    set(${out_dir} "${_dir}" PARENT_SCOPE)
endfunction()

function(_appupdate_openssl_require_testing app test)
    if(NOT CMAKE_TESTING_ENABLED)
        message(FATAL_ERROR
            "appupdate_bundle_openssl(${app} CHECK_TEST ${test}): testing is not enabled for "
            "${CMAKE_CURRENT_SOURCE_DIR}, so CMake would drop the test silently. Call enable_testing() "
            "in this directory (or in a parent before add_subdirectory), or leave CHECK_TEST out.")
    endif()
endfunction()

function(appupdate_bundle_openssl app)
    cmake_parse_arguments(PARSE_ARGV 1 _ao "" "CHECK_TEST" "")
    if(_ao_UNPARSED_ARGUMENTS)
        message(FATAL_ERROR "appupdate_bundle_openssl(${app}): unknown arguments '${_ao_UNPARSED_ARGUMENTS}'")
    endif()
    if(NOT TARGET ${app})
        message(FATAL_ERROR "appupdate_bundle_openssl: '${app}' is not a target (call it after the app is defined)")
    endif()

    _appupdate_openssl_pins()
    _appupdate_openssl_platform(_tag _files)
    _appupdate_openssl_fetch(${_tag} _dir)
    foreach(_f IN LISTS _files)
        if(NOT EXISTS "${_dir}/${_f}")
            message(FATAL_ERROR "appupdate_bundle_openssl(${app}): the package lacks ${_f}")
        endif()
    endforeach()

    if(APPLE)
        get_target_property(_bundle ${app} MACOSX_BUNDLE)
        if(NOT _bundle)
            message(FATAL_ERROR "appupdate_bundle_openssl(${app}): the app is no bundle (MACOSX_BUNDLE); "
                                "the libraries belong to Contents/Frameworks/")
        endif()
        set(_dest "$<TARGET_BUNDLE_CONTENT_DIR:${app}>/Frameworks")
        # Not next to the libraries: a file that is no code in
        # Contents/Frameworks breaks the signature check of the bundle.
        set(_license_dir "$<TARGET_BUNDLE_CONTENT_DIR:${app}>/Resources")
        set(_license_name "OpenSSL-LICENSE.txt")
    elseif(WIN32)
        set(_dest "$<TARGET_FILE_DIR:${app}>")
        set(_license_dir "${_dest}")
        set(_license_name "OpenSSL-LICENSE.txt")
    else()
        set(_dest "$<TARGET_FILE_DIR:${app}>/openssl")
        set(_license_dir "${_dest}")
        set(_license_name "LICENSE.txt")
    endif()

    set(_copy COMMAND ${CMAKE_COMMAND} -E make_directory "${_dest}")
    set(_srcs "")
    foreach(_f IN LISTS _files)
        list(APPEND _copy COMMAND ${CMAKE_COMMAND} -E copy_if_different "${_dir}/${_f}" "${_dest}/${_f}")
        list(APPEND _srcs "${_dir}/${_f}")
    endforeach()
    # OpenSSL is under the Apache License 2.0: its text travels with the app.
    list(APPEND _copy
        COMMAND ${CMAKE_COMMAND} -E make_directory "${_license_dir}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${_dir}/LICENSE.txt" "${_license_dir}/${_license_name}")
    # A new package (new pin) relinks the app, so the copy below runs again.
    set_property(TARGET ${app} APPEND PROPERTY LINK_DEPENDS ${_srcs})
    add_custom_command(TARGET ${app} POST_BUILD ${_copy}
        COMMENT "Placing OpenSSL ${APPUPDATE_OPENSSL_VERSION} (${_tag}) for ${app}"
        VERBATIM)

    set_target_properties(${app} PROPERTIES APPUPDATE_OPENSSL_DIR "${_dir}"
                                            APPUPDATE_OPENSSL_VERSION "${APPUPDATE_OPENSSL_VERSION}")
    string(JOIN "\n" _info
        "version=${APPUPDATE_OPENSSL_VERSION}"
        "pin=${APPUPDATE_OPENSSL_PIN}"
        "platform=${_tag}"
        "dir=${_dir}"
        "files=${_files}"
        "license=${_license_name}"
        "")
    file(WRITE "${CMAKE_BINARY_DIR}/${app}-openssl.txt" "${_info}")

    if(_ao_CHECK_TEST)
        # Baked in now: a deferred call evaluates its arguments only when it
        # runs, where these variables do not exist.
        cmake_language(EVAL CODE
            "cmake_language(DEFER CALL _appupdate_openssl_require_testing [==[${app}]==] [==[${_ao_CHECK_TEST}]==])")
        foreach(_f IN LISTS _files)
            add_test(NAME "${_ao_CHECK_TEST}.${_f}"
                     COMMAND ${CMAKE_COMMAND} -E compare_files "${_dir}/${_f}" "${_dest}/${_f}")
            set_tests_properties("${_ao_CHECK_TEST}.${_f}" PROPERTIES TIMEOUT 30)
        endforeach()
        add_test(NAME "${_ao_CHECK_TEST}.${_license_name}"
                 COMMAND ${CMAKE_COMMAND} -E compare_files "${_dir}/LICENSE.txt" "${_license_dir}/${_license_name}")
        set_tests_properties("${_ao_CHECK_TEST}.${_license_name}" PROPERTIES TIMEOUT 30)
    endif()
endfunction()
