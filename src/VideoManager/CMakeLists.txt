# ============================================================================
# Video Manager Module
# Handles video streaming and subtitle generation
# ============================================================================

target_sources(${CMAKE_PROJECT_NAME}
    PRIVATE
        SubtitleWriter.cc
        SubtitleWriter.h
        OnlyDigitalUdpBridge.cc
        OnlyDigitalUdpBridge.h
        StrikeTargetUdpBridge.cc
        StrikeTargetUdpBridge.h
        StrikeIntercept.h
        StrikeMissionController.cc
        StrikeMissionController.h
        VideoManager.cc
        VideoManager.h
)

target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

qt_add_resources(${CMAKE_PROJECT_NAME} video_telemetry_overlay
    PREFIX "/json"
    FILES VideoTelemetryOverlayLayout.json
)

# ----------------------------------------------------------------------------
# Video Receiver Subsystem
# ----------------------------------------------------------------------------
add_subdirectory(VideoReceiver)
