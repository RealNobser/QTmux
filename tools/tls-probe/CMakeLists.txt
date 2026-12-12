# tls-probe — measures the TLS backend, the loaded TLS library and the TLS 1.3
# handshake of a Qt application package (see main.cpp for the contract).
#
# Two ways in:
#  * inside a larger tree (add_subdirectory): Qt6::Network must already be
#    found by the parent;
#  * on its own, against the Qt of the package under test:
#      cmake -S tools/tls-probe -B <dir> -G Ninja -DCMAKE_PREFIX_PATH=<qt>
#    This is the form a release check uses: the probe must be built against
#    the SAME Qt as the application it is dropped into.
cmake_minimum_required(VERSION 3.21)

if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
    # Same floor as the applications: the probe runs inside their bundles,
    # and a newer minos than the package would be a finding of its own.
    if(CMAKE_HOST_APPLE AND NOT CMAKE_OSX_DEPLOYMENT_TARGET)
        set(CMAKE_OSX_DEPLOYMENT_TARGET "13.0" CACHE STRING "Lowest macOS" FORCE)
    endif()
    project(tls_probe LANGUAGES CXX)
    set(CMAKE_CXX_STANDARD 20)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    if(MSVC)
        add_compile_options(/EHsc)
    endif()
    find_package(Qt6 6.5 REQUIRED COMPONENTS Core Network)
endif()

add_executable(tls-probe main.cpp)
target_link_libraries(tls-probe PRIVATE Qt6::Core Qt6::Network)
set_target_properties(tls-probe PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
if(WIN32)
    target_link_libraries(tls-probe PRIVATE psapi)
elseif(UNIX AND NOT APPLE)
    target_link_libraries(tls-probe PRIVATE ${CMAKE_DL_LIBS})
endif()
if(APPLE)
    # Dropped into <App>.app/Contents/MacOS/ the probe must find the bundle's
    # Qt frameworks, exactly like the application next to it.
    set_target_properties(tls-probe PROPERTIES
        BUILD_RPATH_USE_ORIGIN ON
        INSTALL_RPATH "@executable_path/../Frameworks")
    set_property(TARGET tls-probe APPEND PROPERTY BUILD_RPATH "@executable_path/../Frameworks")
elseif(UNIX)
    # Dropped into an AppImage's usr/bin/ the probe must find the package's
    # Qt in usr/lib, like the application (linuxdeploy gives it the same
    # runpath). The Qt it was built against stays behind it for runs from
    # the build tree.
    set_target_properties(tls-probe PROPERTIES BUILD_RPATH_USE_ORIGIN ON)
    set_property(TARGET tls-probe APPEND PROPERTY BUILD_RPATH "$ORIGIN/../lib")
endif()
