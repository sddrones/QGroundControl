@echo off
REM Double-click launcher: opens console, sets working dir and GStreamer env, runs QGC.
REM Works when run from tools\ or from output\QGC-Debug\Debug (after deploy copies it).
set "EXEDIR=%~dp0"
if not exist "%EXEDIR%QGroundControl.exe" set "EXEDIR=%~dp0..\output\QGC-Debug\Debug\"
cd /d "%EXEDIR%"
if exist "gstreamer-1.0" (
    set "GST_PLUGIN_PATH=%EXEDIR%gstreamer-1.0"
    set "GST_PLUGIN_PATH_1_0=%EXEDIR%gstreamer-1.0"
    set "GST_PLUGIN_SYSTEM_PATH=%EXEDIR%gstreamer-1.0"
    set "GST_PLUGIN_SYSTEM_PATH_1_0=%EXEDIR%gstreamer-1.0"
)
echo Starting QGroundControl...
QGroundControl.exe
echo.
echo Process exited with code %ERRORLEVEL%
pause
