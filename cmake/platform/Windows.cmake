# ----------------------------------------------------------------------------
# QGroundControl Windows Platform Configuration
# ----------------------------------------------------------------------------

if(NOT WIN32)
    message(FATAL_ERROR "QGC: Invalid Platform: Windows.cmake included but platform is not Windows")
endif()

# ----------------------------------------------------------------------------
# Cap parallel compile jobs (Qt Creator + MSVC can starve the UI thread when -j = all cores)
# ----------------------------------------------------------------------------
# VSLANG=1033 is set before project() in the root CMakeLists.txt so rules.ninja gets an
# English msvc_deps_prefix at configure time.
if(QGC_WINDOWS_BUILD_PARALLEL AND CMAKE_GENERATOR MATCHES "Ninja")
    if(NOT CMAKE_BUILD_PARALLEL_LEVEL)
        include(ProcessorCount)
        cmake_host_system_information(RESULT _qgc_ncores QUERY NUMBER_OF_LOGICAL_CORES)
        if(_qgc_ncores GREATER 6)
            math(EXPR _qgc_jobs "${_qgc_ncores} - 2")
        elseif(_qgc_ncores GREATER 2)
            math(EXPR _qgc_jobs "${_qgc_ncores} - 1")
        else()
            set(_qgc_jobs 1)
        endif()
        if(_qgc_jobs LESS 1)
            set(_qgc_jobs 1)
        endif()
        set(CMAKE_BUILD_PARALLEL_LEVEL "${_qgc_jobs}" CACHE STRING "Ninja -j on Windows (lower if Qt Creator stutters)")
        message(STATUS "QGC: Windows Ninja parallel jobs = ${_qgc_jobs} (override with CMAKE_BUILD_PARALLEL_LEVEL)")
    endif()
endif()

# ----------------------------------------------------------------------------
# Windows-Specific Definitions
# ----------------------------------------------------------------------------
target_compile_definitions(${CMAKE_PROJECT_NAME}
    PRIVATE
        _USE_MATH_DEFINES    # Enable M_PI and other math constants
        NOMINMAX             # Prevent min/max macro conflicts
        WIN32_LEAN_AND_MEAN  # Reduce Windows.h bloat
)

# ----------------------------------------------------------------------------
# Windows Executable Configuration
# ----------------------------------------------------------------------------
set_target_properties(${CMAKE_PROJECT_NAME} PROPERTIES WIN32_EXECUTABLE TRUE)

# MinGW windres has a short command-line limit; the main target has many -I/-D and
# hits the Windows command-line length limit. Compile the RC in a separate static lib with minimal flags.
if(COMMAND _qt_internal_generate_win32_rc_file AND MSVC)
    set_target_properties(${CMAKE_PROJECT_NAME}
        PROPERTIES
            QT_TARGET_COMPANY_NAME "${QGC_ORG_NAME}"
            QT_TARGET_DESCRIPTION "${CMAKE_PROJECT_DESCRIPTION}"
            QT_TARGET_VERSION "${CMAKE_PROJECT_VERSION}"
            QT_TARGET_COPYRIGHT "${QGC_APP_COPYRIGHT}"
            QT_TARGET_PRODUCT_NAME "${CMAKE_PROJECT_NAME}"
            QT_TARGET_RC_ICONS "${QGC_WINDOWS_ICON_PATH}"
    )
    _qt_internal_generate_win32_rc_file(${CMAKE_PROJECT_NAME})
elseif(EXISTS "${CMAKE_SOURCE_DIR}/deploy/windows/QGroundControl.rc.in")
    # Windres-friendly: single .rc in a minimal target (no project-wide -I/-D).
    if(NOT DEFINED CMAKE_PROJECT_VERSION_TWEAK OR "${CMAKE_PROJECT_VERSION_TWEAK}" STREQUAL "")
        set(CMAKE_PROJECT_VERSION_TWEAK 0)
    endif()
    configure_file(
        "${CMAKE_SOURCE_DIR}/deploy/windows/QGroundControl.rc.in"
        "${CMAKE_BINARY_DIR}/QGroundControl.rc"
        @ONLY
    )
    add_library(QGroundControl_rc STATIC "${CMAKE_BINARY_DIR}/QGroundControl.rc")
    # MinGW windres needs winver.h; use compiler's implicit include dirs
    if(MINGW AND CMAKE_CXX_IMPLICIT_INCLUDE_DIRECTORIES)
        target_include_directories(QGroundControl_rc PRIVATE ${CMAKE_CXX_IMPLICIT_INCLUDE_DIRECTORIES})
    endif()
    target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE QGroundControl_rc)
elseif(EXISTS "${QGC_WINDOWS_RESOURCE_FILE_PATH}")
    target_sources(${CMAKE_PROJECT_NAME} PRIVATE "${QGC_WINDOWS_RESOURCE_FILE_PATH}")
    set_target_properties(${CMAKE_PROJECT_NAME} PROPERTIES QT_TARGET_WINDOWS_RC_FILE "${QGC_WINDOWS_RESOURCE_FILE_PATH}")
else()
    message(WARNING "QGC: No Windows resource file found")
endif()

if(MSVC)
    # qt_add_win_app_sdk(${CMAKE_PROJECT_NAME} PRIVATE)
endif()

# MinGW: link math library to satisfy fminf/fmaxf/remquo etc. from static libs (SDL3, GeographicLib, std::fmin/fmax)
if(MINGW)
    target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE m)

    # Prefer Qt MinGW runtime over GStreamer's bundled MinGW to avoid multiple definition of
    # _assert/_wassert and undefined refs (__mingw_app_type, etc.)
    get_filename_component(_gcc_bin "${CMAKE_CXX_COMPILER}" DIRECTORY)
    set(_mingw_lib "${_gcc_bin}/../x86_64-w64-mingw32/lib")
    # GCC versioned lib (libstdc++.a, libgcc.a) must be searched first so -lstdc++/-lgcc resolve
    # to static libs; otherwise linker may use .dll.a from x86_64-w64-mingw32/lib and miss symbols.
    set(_mingw_gcc_lib "${_gcc_bin}/../lib/gcc/x86_64-w64-mingw32/${CMAKE_CXX_COMPILER_VERSION}")
    if(EXISTS "${_mingw_gcc_lib}")
        target_link_options(${CMAKE_PROJECT_NAME} PRIVATE "-L${_mingw_gcc_lib}")
    endif()
    if(EXISTS "${_mingw_lib}")
        target_link_options(${CMAKE_PROJECT_NAME} PRIVATE "-L${_mingw_lib}")
    endif()

    # Link static libstdc++/libgcc first (before @rsp) so std::*, __emutls_*, etc. are resolved;
    # then allow duplicate definitions so the driver's later -lstdc++ (dll) is ignored (first def wins).
    set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -Wl,-Bstatic -lstdc++ -lgcc -Wl,-Bdynamic -Wl,--allow-multiple-definition")
    # Wrap in --start-group/--end-group so the linker rescans; --end-group as link "library" so it follows @rsp.
    target_link_options(${CMAKE_PROJECT_NAME} PRIVATE "LINKER:--start-group")
    target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE mingwex mingw32 "-Wl,--end-group")
endif()

message(STATUS "QGC: Windows platform configuration applied")
