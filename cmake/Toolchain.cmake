# ----------------------------------------------------------------------------
# QGroundControl Toolchain Configuration
# Sets compiler, linker, and build tool settings
# ----------------------------------------------------------------------------

# ----------------------------------------------------------------------------
# Windows: RC (windres) command line length
# ----------------------------------------------------------------------------
# QGroundControl has many include dirs and defines; passing them to windres
# can exceed Windows command-line limit. Use a response file for RC.
if(WIN32)
    set(CMAKE_RC_USE_RESPONSE_FILE 1)
endif()

# ----------------------------------------------------------------------------
# C++ Standard Requirements
# ----------------------------------------------------------------------------
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ----------------------------------------------------------------------------
# Qt-specific Automation
# ----------------------------------------------------------------------------
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)
# MinGW COFF has a section limit (~32k); one mocs_compilation.cpp can exceed it.
# Prefer per-file moc compilation when supported (CMake 3.30+ / Qt integration).
if(WIN32)
    set(CMAKE_AUTOMOC_MERGED OFF)
endif()

# ----------------------------------------------------------------------------
# Build Configuration
# ----------------------------------------------------------------------------
set(CMAKE_COLOR_DIAGNOSTICS ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_INCLUDE_CURRENT_DIR ON)

# Unity builds can improve compile times but may cause issues
# Enable with caution - conflicts with CMAKE_EXPORT_COMPILE_COMMANDS
# set(CMAKE_EXPORT_BUILD_DATABASE ON)
# set(CMAKE_UNITY_BUILD ON)
# set(CMAKE_UNITY_BUILD_BATCH_SIZE 8)

# ----------------------------------------------------------------------------
# Security & Optimization Settings
# ----------------------------------------------------------------------------

qgc_enable_pie()

# On Windows, IPO/LTO can cause SEH when the Release exe loads GStreamer plugins (DLL ABI boundary).
# Debug builds work because they do not use LTO. Disable IPO on Windows so Release runs reliably.
if(NOT LINUX AND NOT WIN32)
    qgc_enable_ipo()
endif()
if(WIN32)
    message(STATUS "QGC: IPO/LTO disabled on Windows (avoids GStreamer plugin load crash in Release)")
endif()

# ----------------------------------------------------------------------------
# Suppress known dependency warnings (GCC/Clang)
# ----------------------------------------------------------------------------
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    # mavlink protocol.h triggers -Wstringop-overread false positive (reading 50 from 22)
    add_compile_options(-Wno-stringop-overread)
endif()

# ----------------------------------------------------------------------------
# Compiler & Linker Optimizations
# ----------------------------------------------------------------------------
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    # Use faster alternative linkers on non-Apple platforms
    if(NOT APPLE)
        qgc_set_linker()
    endif()

    # Link-Time Optimization (LTO) for Release builds
    # Thin LTO provides faster incremental builds (Clang-specific)
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        add_link_options("$<$<CONFIG:Release>:-flto=thin>")
    else()
        # GCC uses standard LTO (handled by qgc_enable_ipo above)
    endif()
elseif(MSVC)
    # MSVC-specific optimizations
    add_link_options("$<$<CONFIG:Release>:/LTCG:INCREMENTAL>")
    set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "$<$<CONFIG:Debug>:Embedded>")
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")

    # Qt 6.7+ requires C++17 and /Zc:__cplusplus for MSVC to correctly set __cplusplus macro
    add_compile_options(/Zc:__cplusplus)
    
    # Force UTF-8 encoding to fix Chinese garbled text in Qt Creator output
    add_compile_options(/utf-8)
endif()

# ----------------------------------------------------------------------------
# Install Configuration
# ----------------------------------------------------------------------------

if(CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)
    if(LINUX)
        # Linux uses AppDir structure for AppImage packaging
        set(CMAKE_INSTALL_PREFIX "${CMAKE_BINARY_DIR}/AppDir/usr" CACHE PATH "Install path prefix for AppImage" FORCE)
    else()
        # Other platforms use staging directory
        set(CMAKE_INSTALL_PREFIX "${CMAKE_BINARY_DIR}/staging" CACHE PATH "Install path prefix" FORCE)
    endif()
endif()

# ----------------------------------------------------------------------------
# Cross-Compilation Configuration
# ----------------------------------------------------------------------------
if(CMAKE_CROSSCOMPILING)
    if(NOT DEFINED QT_HOST_PATH OR QT_HOST_PATH STREQUAL "")
        message(FATAL_ERROR "Cross-compilation requires QT_HOST_PATH to be defined and set to a valid Qt host installation path")
    endif()

    if(NOT IS_DIRECTORY "${QT_HOST_PATH}")
        message(FATAL_ERROR "Cross-compilation QT_HOST_PATH is not a valid directory: ${QT_HOST_PATH}")
    endif()

    if(ANDROID)
        # Android cross-compilation: search both target and host paths
        set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY BOTH)
        set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE BOTH)
        set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE BOTH)
    endif()
endif()

# ----------------------------------------------------------------------------
# Platform Detection Helpers
# ----------------------------------------------------------------------------
if(APPLE AND NOT IOS)
    set(MACOS TRUE)
endif()
