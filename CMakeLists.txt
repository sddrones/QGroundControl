# ============================================================================
# QGroundControl CMake Build Configuration
# ============================================================================

cmake_minimum_required(VERSION 3.25)

# ----------------------------------------------------------------------------
# CMake Module Paths
# ----------------------------------------------------------------------------
list(APPEND CMAKE_MODULE_PATH
    "${CMAKE_SOURCE_DIR}/cmake"
    "${CMAKE_SOURCE_DIR}/cmake/CPack"
    "${CMAKE_SOURCE_DIR}/cmake/find-modules"
    "${CMAKE_SOURCE_DIR}/cmake/install"
    "${CMAKE_SOURCE_DIR}/cmake/install/CPack"
    "${CMAKE_SOURCE_DIR}/cmake/modules"
    "${CMAKE_SOURCE_DIR}/cmake/platform"
)

# Include helper functions early
include(Helpers)

# ----------------------------------------------------------------------------
# Default Build Type
# ----------------------------------------------------------------------------
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE "Release" CACHE STRING "Build type (Debug or Release)" FORCE)
    set(CMAKE_CONFIGURATION_TYPES "Debug;Release" CACHE STRING "Available configuration types" FORCE)
    message(STATUS "No build type specified. Defaulting to Release.")
endif()

# ----------------------------------------------------------------------------
# CMake Policy Configuration
# ----------------------------------------------------------------------------
set(CMAKE_REQUIRED_QUIET ON)
set(CMAKE_POLICY_VERSION_MINIMUM ${CMAKE_MINIMUM_REQUIRED_VERSION})

# Disable Ninja recompaction after generation to avoid "Permission denied" in
# Qt Creator / Windows when build dir is locked (CMake 3.30+).
set(CMAKE_NINJA_RECOMPACT_AFTER_GENERATION OFF CACHE BOOL "Disable ninja recompact after generate" FORCE)

# Third-party sources use explicit lists (not file(GLOB CONFIGURE_DEPENDS)) so Ninja
# does not run "Re-checking globbed directories..." on every build — that step is
# slow on Windows NTFS and can make Qt Creator appear frozen at [0/2].

# ============================================================================
# Custom Build Configuration
# ============================================================================

# Load default options and allow custom builds to override
include(CustomOptions)

if(IS_DIRECTORY "${CMAKE_SOURCE_DIR}/custom")
    message(STATUS "QGC: Custom build directory detected")
    set(QGC_CUSTOM_BUILD ON)
    list(APPEND CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/custom/cmake")
    include(CustomOverrides)
endif()

# Disable testing if not explicitly enabled
if(NOT QGC_BUILD_TESTING)
    set(BUILD_TESTING OFF CACHE INTERNAL "Disable testing by default" FORCE)
endif()

# ============================================================================
# Project Configuration
# ============================================================================

# ----------------------------------------------------------------------------
# Apple-Specific Pre-Project Settings
# ----------------------------------------------------------------------------
if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0")
    # iOS builds: set(CMAKE_OSX_SYSROOT "iphoneos")
    if(QGC_MACOS_UNIVERSAL_BUILD)
        # Universal binary for both Intel and Apple Silicon
        set(CMAKE_OSX_ARCHITECTURES "x86_64h;arm64")
    endif()
endif()

# ----------------------------------------------------------------------------
# Git Integration & Version Extraction
# ----------------------------------------------------------------------------
include(Git)

# ----------------------------------------------------------------------------
# Compiler Caching Configuration
# ----------------------------------------------------------------------------
if(QGC_USE_CACHE)
    qgc_config_caching()
else()
    unset(CMAKE_C_COMPILER_LAUNCHER CACHE)
    unset(CMAKE_CXX_COMPILER_LAUNCHER CACHE)
endif()

# ----------------------------------------------------------------------------
# Qt Prefix Path Configuration (must be set before project() call)
# ----------------------------------------------------------------------------
# Ensure CMAKE_PREFIX_PATH is set before project() call so Qt toolchain can be found
# This allows Qt Creator and CMake presets to override, but provides a fallback

# Fix incorrect CMAKE_TOOLCHAIN_FILE if set to relative path
if(DEFINED CMAKE_TOOLCHAIN_FILE AND CMAKE_TOOLCHAIN_FILE MATCHES "^/lib/cmake")
    # Qt Creator sometimes sets this incorrectly - clear it and use CMAKE_PREFIX_PATH instead
    unset(CMAKE_TOOLCHAIN_FILE CACHE)
    message(STATUS "Cleared incorrect CMAKE_TOOLCHAIN_FILE, will use CMAKE_PREFIX_PATH instead")
endif()

# Ensure CMAKE_PREFIX_PATH is set (handle empty string case from Qt Creator)
if(NOT DEFINED CMAKE_PREFIX_PATH OR CMAKE_PREFIX_PATH STREQUAL "")
    # Try to find Qt from common installation paths
    if(WIN32)
        # Common Windows Qt installation paths
        set(_qt_candidate_paths
            "C:/Qt/6.10.2/msvc2022_64"
            "D:/Qt/6.10.2/msvc2022_64"
            "C:/Qt/6.10.1/mingw_64"
            "D:/Qt/6.10.1/mingw_64"
            "$ENV{QTDIR}"
        )
        foreach(_path IN LISTS _qt_candidate_paths)
            if(EXISTS "${_path}/lib/cmake/Qt6/qt.toolchain.cmake")
                set(CMAKE_PREFIX_PATH "${_path}" CACHE PATH "Qt installation prefix" FORCE)
                message(STATUS "Auto-detected Qt prefix: ${_path}")
                break()
            endif()
        endforeach()
    endif()
else()
    # CMAKE_PREFIX_PATH is set, but verify it's correct
    if(NOT EXISTS "${CMAKE_PREFIX_PATH}/lib/cmake/Qt6/qt.toolchain.cmake")
        message(WARNING "CMAKE_PREFIX_PATH is set to '${CMAKE_PREFIX_PATH}' but Qt toolchain not found. Attempting auto-detection...")
        # Try auto-detection as fallback
        if(WIN32)
            set(_qt_candidate_paths
                "C:/Qt/6.10.2/msvc2022_64"
                "D:/Qt/6.10.2/msvc2022_64"
                "C:/Qt/6.10.1/mingw_64"
                "D:/Qt/6.10.1/mingw_64"
                "$ENV{QTDIR}"
            )
            foreach(_path IN LISTS _qt_candidate_paths)
                if(EXISTS "${_path}/lib/cmake/Qt6/qt.toolchain.cmake")
                    set(CMAKE_PREFIX_PATH "${_path}" CACHE PATH "Qt installation prefix" FORCE)
                    message(STATUS "Auto-detected Qt prefix: ${_path}")
                    break()
                endif()
            endforeach()
        endif()
    endif()
endif()

# ----------------------------------------------------------------------------
# MSVC diagnostic language (must be before project() for Ninja msvc_deps_prefix)
# ----------------------------------------------------------------------------
# On Chinese Windows, CMake may write a localized MSVC include prefix into rules.ninja.
# Every /showIncludes line then floods Qt Creator's Compile Output and freezes the UI.
if(WIN32 AND NOT DEFINED ENV{VSLANG})
    set(ENV{VSLANG} 1033)
    message(STATUS "QGC: VSLANG=1033 for MSVC (English cl.exe /showIncludes output)")
endif()

# ----------------------------------------------------------------------------
# Project Declaration
# ----------------------------------------------------------------------------
project(${QGC_APP_NAME}
    VERSION ${QGC_APP_VERSION}
    DESCRIPTION ${QGC_APP_DESCRIPTION}
    HOMEPAGE_URL "https://${QGC_ORG_DOMAIN}"
    LANGUAGES C CXX
)

# ============================================================================
# CMake & Build System Configuration
# ============================================================================

# Standard CMake modules
include(GNUInstallDirs)
include(FetchContent)
include(CMakePrintHelpers)

# ----------------------------------------------------------------------------
# CPM (CMake Package Manager) Configuration
# ----------------------------------------------------------------------------
include(CPM)
if(NOT CPM_SOURCE_CACHE)
    set(CPM_SOURCE_CACHE "${CMAKE_BINARY_DIR}/cpm_modules")
endif()

# ----------------------------------------------------------------------------
# Toolchain Configuration (Compiler, Linker, Build Settings)
# ----------------------------------------------------------------------------
include(Toolchain)

# MinGW windres has a short command-line limit; use response file for RC compilation
if(MINGW)
    set(CMAKE_RC_USE_RESPONSE_FILE ON CACHE BOOL "Use response file for RC to avoid windres command line too long")
endif()

# ----------------------------------------------------------------------------
# Output Directories
# ----------------------------------------------------------------------------
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/$<CONFIG>/lib")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/$<CONFIG>")
if(ANDROID)
    set(CMAKE_PDB_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
else()
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/$<CONFIG>")
endif()

# ----------------------------------------------------------------------------
# CMake Policies
# ----------------------------------------------------------------------------
# CMP0168: Modern FetchContent integration
if(POLICY CMP0168)
    cmake_policy(SET CMP0168 NEW)
    set(CMAKE_POLICY_DEFAULT_CMP0168 NEW)
endif()

# CMP0141: MSVC debug information format
if(POLICY CMP0141)
    cmake_policy(SET CMP0141 NEW)
    set(CMAKE_POLICY_DEFAULT_CMP0141 NEW)
endif()

# CMP0075: Include files in CheckIncludeFile
if(POLICY CMP0075)
    cmake_policy(SET CMP0075 NEW)
    set(CMAKE_POLICY_DEFAULT_CMP0075 NEW)
endif()

# ============================================================================
# Qt6 Configuration
# ============================================================================

set(QT_NO_PRIVATE_MODULE_WARNING ON)

find_package(Qt6
    ${QGC_QT_MINIMUM_VERSION}...${QGC_QT_MAXIMUM_VERSION}
    REQUIRED
    COMPONENTS
        Charts
        Concurrent
        Core
        Core5Compat
        Gui
        HttpServer
        LinguistTools
        Location
        LocationPrivate
        Multimedia
        Network
        Positioning
        Qml
        QmlIntegration
        Quick
        QuickControls2
        QuickWidgets
        Sensors
        Sql
        Svg
        TextToSpeech
        Widgets
        Xml
        StateMachine
    OPTIONAL_COMPONENTS
        Bluetooth
        MultimediaQuickPrivate
        OpenGL
        Quick3D
        SerialPort
        Test
)

if(LINUX)
    find_package(Qt6 COMPONENTS WaylandClient)
endif()

qt_standard_project_setup(
    REQUIRES ${QGC_QT_MINIMUM_VERSION}
    SUPPORTS_UP_TO ${QGC_QT_MAXIMUM_VERSION}
    I18N_SOURCE_LANGUAGE en
)

# ----------------------------------------------------------------------------
# QML Linting Configuration
# ----------------------------------------------------------------------------
if(QGC_ENABLE_QMLLINT)
    set(QT_QML_GENERATE_QMLLINT ON CACHE BOOL "Enable automatic QML linting" FORCE)
else()
    set(QT_QML_GENERATE_QMLLINT OFF CACHE BOOL "Disable automatic QML linting" FORCE)
endif()

# ----------------------------------------------------------------------------
# Qt Policies (Enable modern Qt6 behaviors)
# ----------------------------------------------------------------------------
qt_policy(
    SET QTP0001 NEW  # Modern resource handling
    SET QTP0002 NEW  # New behavior for QML module URI
    SET QTP0003 NEW  # Better QML type registration
    SET QTP0004 NEW  # Improved translation handling
    SET QTP0005 NEW  # Enhanced deployment handling
)

# ============================================================================
# Custom Build Subdirectory
# ============================================================================

if(QGC_CUSTOM_BUILD)
    add_subdirectory(custom)
endif()

# ============================================================================
# QGroundControl Resources
# ============================================================================

# Note: Resources added to executable (not library) to avoid needing Q_INIT_RESOURCE()

list(APPEND QGC_RESOURCES
    "${CMAKE_SOURCE_DIR}/qgcimages.qrc"
    "${CMAKE_SOURCE_DIR}/qgcresources.qrc"
    "${CMAKE_SOURCE_DIR}/resources/InstrumentValueIcons/InstrumentValueIcons.qrc"
)

# ============================================================================
# QGroundControl Executable Target
# ============================================================================

# Create the main executable
qt_add_executable(${CMAKE_PROJECT_NAME}
    WIN32          # Windows GUI application
    MACOSX_BUNDLE  # macOS application bundle
    ${QGC_RESOURCES}
)

# MinGW COFF object section limit (~32k); single mocs_compilation.cpp can exceed it.
if(WIN32)
    set_target_properties(${CMAKE_PROJECT_NAME} PROPERTIES AUTOMOC_MERGED OFF)
endif()

# ----------------------------------------------------------------------------
# Platform-Specific Configuration
# ----------------------------------------------------------------------------
if(WIN32)
    include(Windows)
elseif(APPLE)
    include(Apple)
elseif(ANDROID)
    include(Android)
elseif(LINUX)
    include(Linux)
endif()

# ----------------------------------------------------------------------------
# QML Module Configuration
# ----------------------------------------------------------------------------
qt_add_qml_module(${CMAKE_PROJECT_NAME}
    URI QGC
    VERSION 1.0
    RESOURCE_PREFIX /qml
    IMPORTS
        QtQuick
        QtQuick.Controls
        QtQuick.Dialogs
        QtQuick.Layouts
)

# ----------------------------------------------------------------------------
# Source & Test Subdirectories
# ----------------------------------------------------------------------------
add_subdirectory(src)

if(QGC_BUILD_TESTING)
    add_subdirectory(test)
    # Exclude test directory from translation scanning
    set_property(DIRECTORY test PROPERTY QT_EXCLUDE_FROM_TRANSLATION ON)
endif()

# ----------------------------------------------------------------------------
# Translation/Localization Configuration
# ----------------------------------------------------------------------------
file(GLOB TS_SOURCES "${CMAKE_SOURCE_DIR}/translations/qgc_*.ts")
set_source_files_properties(${TS_SOURCES} PROPERTIES OUTPUT_LOCATION "${CMAKE_BINARY_DIR}/i18n")

qt_add_translations(${CMAKE_PROJECT_NAME}
    TS_FILES ${TS_SOURCES}
    RESOURCE_PREFIX "/"
    LUPDATE_OPTIONS -no-obsolete
    TS_FILE_DIR "${CMAKE_SOURCE_DIR}/translations"
    TS_FILE_BASE ${CMAKE_PROJECT_NAME}
    # TS_FILES_OUTPUT_VARIABLE _ts_files_generated
    # TS_OUTPUT_DIRECTORY "{CMAKE_SOURCE_DIR}/translations"
    # QM_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/i18n"
    # MERGE_QT_TRANSLATIONS
)

# ----------------------------------------------------------------------------
# Qt Quick Controls Configuration
# ----------------------------------------------------------------------------
qgc_set_qt_resource_alias("${CMAKE_SOURCE_DIR}/resources/qtquickcontrols2.conf")

qt_add_resources(${CMAKE_PROJECT_NAME} "qgcresources_cmake"
    PREFIX "/"
    FILES "${CMAKE_SOURCE_DIR}/resources/qtquickcontrols2.conf"
)

# ----------------------------------------------------------------------------
# Qt Plugin Configuration
# ----------------------------------------------------------------------------
qt_import_plugins(${CMAKE_PROJECT_NAME}
    INCLUDE Qt6::QSvgPlugin
    EXCLUDE_BY_TYPE geoservices  # Use built-in location plugins
    INCLUDE_BY_TYPE sqldrivers Qt6::QSQLiteDriverPlugin
)

# Linux-specific Qt platform plugins
if(LINUX)
    qt_import_plugins(${CMAKE_PROJECT_NAME}
        INCLUDE
            Qt6::QWaylandIntegrationPlugin      # Wayland support (libqwayland.so)
            Qt6::QXcbIntegrationPlugin          # X11 support
            Qt6::QEglFSIntegrationPlugin        # Embedded GL support
    )
endif()

# MinGW: link math/gcc so fmin/fmax/trunc/round/cbrt/asinh etc. from GeographicLib/SDL3 resolve (libm may be empty on MinGW)
if(MINGW)
    target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE m gcc)
endif()

# ============================================================================
# Installation & Packaging
# ============================================================================

include(Install)

# ============================================================================
# Build Summary
# ============================================================================

include(PrintSummary)
