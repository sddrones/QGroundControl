@echo off
REM Run QGC Release with VIDEO-ONLY logging, writing output to a log file (no console flood).
REM Log file: <exe-dir>\qgc-video-YYYYMMDD-HHMMSS.log
setlocal
set "EXEDIR=%~dp0"
if not exist "%EXEDIR%QGroundControl.exe" set "EXEDIR=%~dp0..\output\Windows-Release\Release\"
cd /d "%EXEDIR%"

if exist "gstreamer-1.0" (
    set "GST_PLUGIN_PATH=%EXEDIR%gstreamer-1.0"
    set "GST_PLUGIN_PATH_1_0=%EXEDIR%gstreamer-1.0"
    set "GST_PLUGIN_SYSTEM_PATH=%EXEDIR%gstreamer-1.0"
    set "GST_PLUGIN_SYSTEM_PATH_1_0=%EXEDIR%gstreamer-1.0"
)

for /f "usebackq delims=" %%t in (`powershell -NoProfile -Command "Get-Date -Format 'yyyyMMdd-HHmmss'"`) do set TIMESTAMP=%%t
set "LOGFILE=%EXEDIR%qgc-video-%TIMESTAMP%.log"

echo Video log will be written to:
echo   %LOGFILE%
echo.
echo Starting QGroundControl (video logging to file)...
echo.

QGroundControl.exe --logging:Video.VideoManager,Video.GStreamer,Video.GstVideoReceiver 1>"%LOGFILE%" 2>&1

set EXIT_CODE=%ERRORLEVEL%
echo.
echo Process exited with code %EXIT_CODE%
echo Log saved to: %LOGFILE%
pause
