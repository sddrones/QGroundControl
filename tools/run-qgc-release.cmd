@echo off
REM Run QGC Release with console so you can see exit code and any Qt/debug output.
REM Use this when the app exits silently when double-clicking QGroundControl.exe.
set "EXEDIR=%~dp0"
if not exist "%EXEDIR%QGroundControl.exe" set "EXEDIR=%~dp0..\output\Windows-Release\Release\"
cd /d "%EXEDIR%"
if exist "gstreamer-1.0" (
    set "GST_PLUGIN_PATH=%EXEDIR%gstreamer-1.0"
    set "GST_PLUGIN_PATH_1_0=%EXEDIR%gstreamer-1.0"
    set "GST_PLUGIN_SYSTEM_PATH=%EXEDIR%gstreamer-1.0"
    set "GST_PLUGIN_SYSTEM_PATH_1_0=%EXEDIR%gstreamer-1.0"
)
REM Show Qt plugin load and QML errors in console
set "QT_DEBUG_PLUGINS=1"
echo Starting QGroundControl (working dir: %CD%)...
echo.
QGroundControl.exe
set EXIT_CODE=%ERRORLEVEL%
echo.
echo Process exited with code %EXIT_CODE%
if %EXIT_CODE% neq 0 echo Check messages above for errors.
pause
