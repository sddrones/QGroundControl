# ============================================================================
# LibEvents - MAVLink Event Handling
# Event logging, health reporting, and arming checks
# ============================================================================

target_sources(${CMAKE_PROJECT_NAME}
    PRIVATE
        EventHandler.cc
        EventHandler.h
        HealthAndArmingCheckReport.cc
        HealthAndArmingCheckReport.h
        logging.cpp
)

target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

# ============================================================================
# LibEvents Library Integration
# ============================================================================

# Try to use local libevents first, fallback to GitHub download
set(libevents_local_path "${CMAKE_SOURCE_DIR}/external/libevents")
if(EXISTS "${libevents_local_path}/libs/cpp")
    message(STATUS "Using local libevents from ${libevents_local_path}")
    CPMAddPackage(
        NAME libevents
        SOURCE_DIR ${libevents_local_path}
        SOURCE_SUBDIR libs/cpp
        OPTIONS "ENABLE_TESTING OFF"
    )
else()
    message(STATUS "Downloading libevents from GitHub...")
    CPMAddPackage(
        NAME libevents
        GITHUB_REPOSITORY mavlink/libevents
        GIT_TAG main
        SOURCE_SUBDIR libs/cpp
        OPTIONS "ENABLE_TESTING OFF"
    )
endif()

target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE libevents)
target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE ${libevents_SOURCE_DIR}/libs/cpp)
