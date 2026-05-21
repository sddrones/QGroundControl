# ============================================================================
# GPS Module
# GPS/GNSS positioning and RTK support
# ============================================================================

# GPS requires serial link support
if(QGC_NO_SERIAL_LINK)
    return()
endif()

target_sources(${CMAKE_PROJECT_NAME}
    PRIVATE
        GPSManager.cc
        GPSManager.h
        GPSProvider.cc
        GPSProvider.h
        GPSRtk.cc
        GPSRtk.h
        GPSRTKFactGroup.cc
        GPSRTKFactGroup.h
        NTRIP.cc
        NTRIP.h
        RTCMMavlink.cc
        RTCMMavlink.h
        satellite_info.h
        sensor_gnss_relative.h
        sensor_gps.h
)

target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE Qt6::Core)

target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

# ============================================================================
# PX4 GPS Drivers Integration
# ============================================================================

# Try to use local px4-gpsdrivers first, fallback to GitHub download
set(px4_gpsdrivers_local_path "${CMAKE_SOURCE_DIR}/external/PX4-GPSDrivers")
if(EXISTS "${px4_gpsdrivers_local_path}/src")
    message(STATUS "Using local px4-gpsdrivers from ${px4_gpsdrivers_local_path}")
    CPMAddPackage(
        NAME px4-gpsdrivers
        SOURCE_DIR ${px4_gpsdrivers_local_path}
        SOURCE_SUBDIR src
    )
else()
    message(STATUS "Downloading px4-gpsdrivers from GitHub...")
    CPMAddPackage(
        NAME px4-gpsdrivers
        GITHUB_REPOSITORY PX4/PX4-GPSDrivers
        GIT_TAG caf5158061bd10e79c9f042abb62c86bc6f3e7a7
        SOURCE_SUBDIR src
    )
endif()

# Pinned px4-gpsdrivers sources (fixed CPM tag). Avoid file(GLOB CONFIGURE_DEPENDS):
# Ninja runs "Re-checking globbed directories..." before every build, which is slow on
# Windows and can freeze Qt Creator while cmake verifies globs.
set(GPS_DRIVERS_SOURCES
    ${px4-gpsdrivers_SOURCE_DIR}/src/ashtech.cpp
    ${px4-gpsdrivers_SOURCE_DIR}/src/crc.cpp
    ${px4-gpsdrivers_SOURCE_DIR}/src/emlid_reach.cpp
    ${px4-gpsdrivers_SOURCE_DIR}/src/femtomes.cpp
    ${px4-gpsdrivers_SOURCE_DIR}/src/gps_helper.cpp
    ${px4-gpsdrivers_SOURCE_DIR}/src/mtk.cpp
    ${px4-gpsdrivers_SOURCE_DIR}/src/nmea.cpp
    ${px4-gpsdrivers_SOURCE_DIR}/src/rtcm.cpp
    ${px4-gpsdrivers_SOURCE_DIR}/src/sbf.cpp
    ${px4-gpsdrivers_SOURCE_DIR}/src/ubx.cpp
    ${px4-gpsdrivers_SOURCE_DIR}/src/unicore.cpp
)
target_sources(${CMAKE_PROJECT_NAME}
    PRIVATE
        definitions.h
        ${GPS_DRIVERS_SOURCES}
)

# ----------------------------------------------------------------------------
# GPS/RTK Configuration Resources
# ----------------------------------------------------------------------------
qt_add_resources(${CMAKE_PROJECT_NAME} json_gps_drivers
    PREFIX "/json/Vehicle"
    FILES GPSRTKFact.json
)

target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE GPS_DEFINITIONS_HEADER=<${CMAKE_CURRENT_SOURCE_DIR}/definitions.h>)

target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE ${px4-gpsdrivers_SOURCE_DIR}/src)
