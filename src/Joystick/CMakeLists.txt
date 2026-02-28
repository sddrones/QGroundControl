# ============================================================================
# Joystick Module
# Game controller and joystick input support
# ============================================================================

target_sources(${CMAKE_PROJECT_NAME}
    PRIVATE
        Joystick.cc
        Joystick.h
        JoystickManager.cc
        JoystickManager.h
)

target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

    # ----------------------------------------------------------------------------
# Android Joystick Implementation
# ----------------------------------------------------------------------------
if(ANDROID)
    target_sources(${CMAKE_PROJECT_NAME}
        PRIVATE
            JoystickAndroid.cc
            JoystickAndroid.h
    )
    return()
endif()

# ----------------------------------------------------------------------------
# SDL Joystick Implementation (Desktop)
# ----------------------------------------------------------------------------
target_sources(${CMAKE_PROJECT_NAME}
    PRIVATE
        JoystickSDL.cc
        JoystickSDL.h
)

target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE QGC_SDL_JOYSTICK)

if(SDL_GAMECONTROLLERCONFIG)
    target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE SDL_GAMECONTROLLERCONFIG=\"${SDL_GAMECONTROLLERCONFIG}\")
endif()

# ============================================================================
# SDL Game Controller Database
# ============================================================================

# Try to use local sdl_gamecontrollerdb first, fallback to GitHub download
set(sdl_gamecontrollerdb_local_path "${CMAKE_SOURCE_DIR}/external/SDL_GameControllerDB")
if(EXISTS "${sdl_gamecontrollerdb_local_path}/gamecontrollerdb.txt")
    message(STATUS "Using local sdl_gamecontrollerdb from ${sdl_gamecontrollerdb_local_path}")
    # Directly use local path without CPM to avoid subbuild overhead
    set(sdl_gamecontrollerdb_SOURCE_DIR "${sdl_gamecontrollerdb_local_path}" CACHE INTERNAL "")
else()
    message(STATUS "Downloading sdl_gamecontrollerdb from GitHub...")
    CPMAddPackage(
        NAME sdl_gamecontrollerdb
        GITHUB_REPOSITORY mdqinc/SDL_GameControllerDB
        GIT_TAG master
        DOWNLOAD_ONLY
    )
endif()

set(SDL_GAMECONTROLLERDB_PATH "${sdl_gamecontrollerdb_SOURCE_DIR}/gamecontrollerdb.txt")

qgc_set_qt_resource_alias("${SDL_GAMECONTROLLERDB_PATH}")

qt_add_resources(${CMAKE_PROJECT_NAME} "qgcresources_sdl"
    PREFIX "/"
    FILES
        "${SDL_GAMECONTROLLERDB_PATH}"
)

# ============================================================================
# SDL3 Library Integration
# ============================================================================

# Platform-specific SDL options
set(SDL_EXTRA_OPTIONS "")
if(WIN32)
    set(SDL_EXTRA_OPTIONS
        ${SDL_EXTRA_OPTIONS}
        "SDL_DIRECTX OFF"
        "SDL_XINPUT ON"
    )
endif()
if(UNIX)
    set(SDL_EXTRA_OPTIONS
        ${SDL_EXTRA_OPTIONS}
        "SDL_UNIX_CONSOLE_BUILD ON"
    )
endif()

# Video only needed on macOS
if(MACOS)
    set(SDL_VIDEO_FLAG "ON")
else()
    set(SDL_VIDEO_FLAG "OFF")
endif()

# Try to use local SDL3 first, fallback to GitHub download
set(sdl3_local_path "${CMAKE_SOURCE_DIR}/external/SDL3")
if(EXISTS "${sdl3_local_path}/CMakeLists.txt")
    message(STATUS "Using local SDL3 from ${sdl3_local_path}")
    CPMAddPackage(
        NAME SDL3
        SOURCE_DIR ${sdl3_local_path}
        OPTIONS
            "SDL_INSTALL OFF"
            "SDL_UNINSTALL OFF"

            "SDL_SHARED OFF"
            "SDL_STATIC ON"
            "SDL_TEST_LIBRARY OFF"
            "SDL_EXAMPLES OFF"

            "SDL_AUDIO OFF"
            "SDL_VIDEO ${SDL_VIDEO_FLAG}"
            "SDL_GPU OFF"
            "SDL_RENDER OFF"
            "SDL_CAMERA OFF"
            "SDL_JOYSTICK ON"
            "SDL_HAPTIC ON"
            "SDL_HIDAPI ON"
            "SDL_POWER ON"
            "SDL_SENSOR OFF"
            "SDL_DIALOG OFF"

            "SDL_CCACHE ON"
            "SDL_DBUS OFF"
            "SDL_IBUS OFF"
            "SDL_MMX OFF"
            "SDL_VIRTUAL_JOYSTICK ON"

            "${SDL_EXTRA_OPTIONS}"
    )
else()
    message(STATUS "Downloading SDL3 from GitHub...")
    CPMAddPackage(
        NAME SDL3
        VERSION 3.2.20
        GITHUB_REPOSITORY libsdl-org/SDL
        GIT_TAG release-3.2.20
        OPTIONS
            "SDL_INSTALL OFF"
            "SDL_UNINSTALL OFF"

            "SDL_SHARED OFF"
            "SDL_STATIC ON"
            "SDL_TEST_LIBRARY OFF"
            "SDL_EXAMPLES OFF"

            "SDL_AUDIO OFF"
            "SDL_VIDEO ${SDL_VIDEO_FLAG}"
            "SDL_GPU OFF"
            "SDL_RENDER OFF"
            "SDL_CAMERA OFF"
            "SDL_JOYSTICK ON"
            "SDL_HAPTIC ON"
            "SDL_HIDAPI ON"
            "SDL_POWER ON"
            "SDL_SENSOR OFF"
            "SDL_DIALOG OFF"

            "SDL_CCACHE ON"
            "SDL_DBUS OFF"
            "SDL_IBUS OFF"
            "SDL_MMX OFF"
            "SDL_VIRTUAL_JOYSTICK ON"

            "${SDL_EXTRA_OPTIONS}"
    )
endif()

# SDL3 is not a Qt library; disable Qt AUTOMOC/AUTORCC/AUTOUIC on SDL3-static
# when built as a subproject, so the parent's CMAKE_AUTOMOC does not generate
# mocs_compilation.cpp and conflict with SDL3's target_precompile_headers (PCH).
# Disable PCH on SDL3-static when built as subproject to avoid missing cmake_pch.hxx.gch.
if(TARGET SDL3-static)
    set_target_properties(SDL3-static PROPERTIES AUTOMOC OFF AUTORCC OFF AUTOUIC OFF)
    get_target_property(_pch SDL3-static PRECOMPILE_HEADERS)
    if(_pch)
        set_target_properties(SDL3-static PROPERTIES PRECOMPILE_HEADERS "")
    endif()
    unset(_pch)
endif()

# Set SDL_MAIN_HANDLED on our target (not on SDL3 target to avoid errors)
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE SDL_MAIN_HANDLED)

# Link SDL3 library - try common target names
if(TARGET SDL3::SDL3-static)
    target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE SDL3::SDL3-static)
elseif(TARGET SDL3-static)
    target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE SDL3-static)
elseif(TARGET SDL3::SDL3)
    target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE SDL3::SDL3)
elseif(TARGET SDL3)
    target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE SDL3)
else()
    message(WARNING "SDL3 target not found, joystick support may not work")
endif()
