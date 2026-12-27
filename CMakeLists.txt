cmake_minimum_required(VERSION 3.20)
project(Vibestreamer VERSION 1.3.5 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Network Xml OpenGL OpenGLWidgets Concurrent Svg)
find_package(ZLIB REQUIRED)

# Qt DBus is used on Linux to inhibit sleep / screen-lock during playback
if(UNIX AND NOT APPLE)
    find_package(Qt6 REQUIRED COMPONENTS DBus)
endif()

# libmpv detection — pkg-config first, then manual find, then MPV_DIR override
set(MPV_DIR "" CACHE PATH "Manual path to libmpv (contains include/ and lib/). Set on Windows or when pkg-config fails.")

if(NOT MPV_DIR STREQUAL "")
    # Manual override (Windows or custom installs)
    set(MPV_INCLUDE_DIRS "${MPV_DIR}/include")
    find_library(MPV_LIB
        NAMES mpv libmpv libmpv.dll.a
        PATHS "${MPV_DIR}/lib" "${MPV_DIR}"
        REQUIRED
    )
    set(MPV_LIBRARIES "${MPV_LIB}")
    message(STATUS "libmpv: using MPV_DIR=${MPV_DIR}")
else()
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(MPV QUIET mpv)
    endif()

    if(NOT MPV_FOUND OR NOT MPV_INCLUDE_DIRS OR NOT MPV_LIBRARIES)
        # pkg-config failed or returned empty flags (e.g. keg-only Requires.private
        # like libarchive on macOS Homebrew) — find headers + library directly
        find_path(MPV_INCLUDE_DIR mpv/client.h
            PATHS /usr/include /usr/local/include /opt/homebrew/include /opt/homebrew/opt/mpv/include)
        find_library(MPV_LIB mpv
            PATHS /usr/lib /usr/local/lib /opt/homebrew/lib /opt/homebrew/opt/mpv/lib
                  /usr/lib/x86_64-linux-gnu /usr/lib64)
        if(MPV_INCLUDE_DIR AND MPV_LIB)
            set(MPV_FOUND TRUE)
            set(MPV_INCLUDE_DIRS "${MPV_INCLUDE_DIR}")
            set(MPV_LIBRARIES    "${MPV_LIB}")
            message(STATUS "libmpv: found via filesystem search")
            message(STATUS "  headers : ${MPV_INCLUDE_DIR}")
            message(STATUS "  library : ${MPV_LIB}")
        else()
            message(FATAL_ERROR
                "libmpv not found.\n"
                "Linux  : sudo pacman -S mpv   (or apt install libmpv-dev)\n"
                "macOS  : brew install mpv\n"
                "Windows: set -DMPV_DIR=<path-to-mpv-dev>")
        endif()
    else()
        message(STATUS "libmpv: found via pkg-config (${MPV_VERSION})")
    endif()
endif()

# ── Developer diagnostics (off by default, zero cost in Release) ──────────────
option(DEV_MODE "Enable developer diagnostics: structured log file + live stats JSON" OFF)
if(DEV_MODE)
    message(STATUS "DEV_MODE enabled — log + stats output active")
    add_compile_definitions(DEV_MODE)
endif()

set(SOURCES
    src/main.cpp
    # core
    src/core/config.cpp
    src/core/sleepinhibitor.cpp
    $<$<BOOL:${DEV_MODE}>:src/core/devstats.cpp>
    # network
    src/network/xtreamclient.cpp
    src/network/imagecache.cpp
    # parser
    src/parser/m3uparser.cpp
    src/parser/epgmanager.cpp
    # media
    src/media/mpvwidget.cpp
    # ui / dialogs
    src/ui/dialogs/sourcedialog.cpp
    src/ui/dialogs/settingsdialog.cpp
    src/ui/dialogs/seriesdialog.cpp
    # ui / models (header-only Q_OBJECT — listed explicitly for AUTOMOC)
    src/ui/models/channellistmodel.h
    # ui / widgets
    src/ui/widgets/multiviewwidget.cpp
    # ui / mainwindow (split)
    src/ui/mainwindow.cpp
    src/ui/mainwindow_setup.cpp
    src/ui/mainwindow_theme.cpp
    src/ui/mainwindow_navigation.cpp
    src/ui/mainwindow_controls.cpp
    src/ui/mainwindow_epg.cpp
    src/ui/mainwindow_recording.cpp
    src/ui/mainwindow_multiview.cpp
    src/ui/mainwindow_pip.cpp
    resources.qrc
)

qt_add_executable(Vibestreamer ${SOURCES})

target_include_directories(Vibestreamer PRIVATE
    src
    src/core
    src/network
    src/parser
    src/media
    src/i18n
    src/ui
    src/ui/styles
    src/ui/dialogs
    src/ui/widgets
    src/ui/models
    ${MPV_INCLUDE_DIRS}
)

if(MPV_LIBRARY_DIRS)
    target_link_directories(Vibestreamer PRIVATE ${MPV_LIBRARY_DIRS})
endif()

target_link_libraries(Vibestreamer PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Network
    Qt6::Xml
    Qt6::OpenGL
    Qt6::OpenGLWidgets
    Qt6::Concurrent
    Qt6::Svg
    ${MPV_LIBRARIES}
    ZLIB::ZLIB
)

# Linux: Qt DBus for sleep/screen-lock inhibition
if(UNIX AND NOT APPLE)
    target_link_libraries(Vibestreamer PRIVATE Qt6::DBus)
endif()

# macOS: link OpenGL + IOKit frameworks
if(APPLE)
    target_link_libraries(Vibestreamer PRIVATE
        "-framework OpenGL"
        "-framework IOKit"
        "-framework CoreFoundation"
    )
endif()

# Windows: hide console window in Release builds
if(WIN32)
    set_target_properties(Vibestreamer PROPERTIES
        WIN32_EXECUTABLE $<CONFIG:Release>
    )
endif()

install(TARGETS Vibestreamer DESTINATION bin)

# ── Unit Tests (optional; enabled automatically when Qt6::Test is available) ──
option(BUILD_TESTING "Build unit tests" ON)
if(BUILD_TESTING)
    find_package(Qt6 QUIET COMPONENTS Test)
    if(Qt6Test_FOUND)
        enable_testing()
        qt_add_executable(vibestreamer_tests
            tests/test_core.cpp
            src/core/config.cpp
            src/parser/m3uparser.cpp
            src/parser/epgmanager.cpp
        )
        target_include_directories(vibestreamer_tests PRIVATE
            src
            src/core
            src/parser
            src/ui
            src/ui/models
        )
        target_link_libraries(vibestreamer_tests PRIVATE
            Qt6::Core
            Qt6::Gui
            Qt6::Network
            Qt6::Xml
            Qt6::Concurrent
            Qt6::Test
            ZLIB::ZLIB
        )
        add_test(NAME vibestreamer_core_tests COMMAND vibestreamer_tests)
    endif()
endif()
