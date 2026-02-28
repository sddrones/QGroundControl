@echo off
REM Run QGC Release with VIDEO-ONLY logging (no --logging:full flood).
REM Use this to debug "waiting for video" / GStreamer without full console spam.
set "EXEDIR=%~dp0"
if not exist "%EXEDIR%QGroundControl.exe" set "EXEDIR=%~dp0..\output\Windows-Release\Release\"
cd /d "%EXEDIR%"
if exist "gstreamer-1.0" (
    set "GST_PLUGIN_PATH=%EXEDIR%gstreamer-1.0"
    set "GST_PLUGIN_PATH_1_0=%EXEDIR%gstreamer-1.0"
    set "GST_PLUGIN_SYSTEM_PATH=%EXEDIR%gstreamer-1.0"
    set "GST_PLUGIN_SYSTEM_PATH_1_0=%EXEDIR%gstreamer-1.0"
)
echo Starting QGroundControl with Video/GStreamer logging only...
echo.
QGroundControl.exe --logging:Video.VideoManager,Video.GStreamer,Video.GstVideoReceiver
set EXIT_CODE=%ERRORLEVEL%
echo.
echo Process exited with code %EXIT_CODE%
pause
