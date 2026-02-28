# ============================================================================
# MAVLink Module
# MAVLink protocol implementation and communication handling
# ============================================================================

target_sources(${CMAKE_PROJECT_NAME}
    PRIVATE
        ImageProtocolManager.cc
        ImageProtocolManager.h
        MAVLinkFTP.cc
        MAVLinkFTP.h
        MAVLinkLib.h
        MAVLinkSigning.cc
        MAVLinkSigning.h
        MAVLinkStreamConfig.cc
        MAVLinkStreamConfig.h
        QGCMAVLink.cc
        QGCMAVLink.h
        StatusTextHandler.cc
        StatusTextHandler.h
        SysStatusSensorInfo.cc
        SysStatusSensorInfo.h
)

target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

# ============================================================================
# MAVLink Protocol Library Integration
# ============================================================================

message(STATUS "QGC: Building MAVLink")

# Try to use local mavlink first, fallback to GitHub download
set(mavlink_local_path "${CMAKE_SOURCE_DIR}/external/mavlink")
if(EXISTS "${mavlink_local_path}/CMakeLists.txt")
    message(STATUS "Using local mavlink from ${mavlink_local_path}")
    CPMAddPackage(
        NAME mavlink
        SOURCE_DIR ${mavlink_local_path}
        OPTIONS
            "MAVLINK_DIALECT ${QGC_MAVLINK_DIALECT}"
            "MAVLINK_VERSION ${QGC_MAVLINK_VERSION}"
    )
else()
    message(STATUS "Downloading mavlink from GitHub...")
    CPMAddPackage(
        NAME mavlink
        GIT_REPOSITORY ${QGC_MAVLINK_GIT_REPO}
        GIT_TAG ${QGC_MAVLINK_GIT_TAG}
        OPTIONS
            "MAVLINK_DIALECT ${QGC_MAVLINK_DIALECT}"
            "MAVLINK_VERSION ${QGC_MAVLINK_VERSION}"
    )
endif()

if(mavlink_ADDED)
    add_dependencies(${CMAKE_PROJECT_NAME} mavlink)
    target_include_directories(${CMAKE_PROJECT_NAME}
        PRIVATE
            ${mavlink_BINARY_DIR}/include/mavlink
            ${mavlink_BINARY_DIR}/include/mavlink/${QGC_MAVLINK_DIALECT}
    )
endif()

# ----------------------------------------------------------------------------
# LibEvents - MAVLink event handling
# ----------------------------------------------------------------------------
add_subdirectory(LibEvents)
