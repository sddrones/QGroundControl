@echo off
REM =============================================================================
REM ArduCopter SITL quadrotor for QGC guided takeoff and strike mission workflows that require a multiRotor vehicle.
REM ArduPlane/QuadPlane heartbeats use a fixed-wing vehicle type, so QGC reports that guided takeoff is not supported.
REM
REM Copy ArduCopter.exe from Mission Planner or ArduPilot Windows SITL into this directory.
REM Place it next to ArduPlane.exe. This repository does not include binaries.
REM -w wipes eeprom.bin so WP_SPD and other values from default_params\copter_quad_sitl.parm take effect.
REM =============================================================================

set "SITL_DIR=%~dp0"
set "DEFAULTS=%SITL_DIR%default_params\copter_quad_sitl.parm"

"%SITL_DIR%ArduCopter.exe" ^
  -w ^
  -Mquad ^
  -O45.46421100,9.19138300,40.00000000,90 ^
  -s1 ^
  --uartA tcp:0 ^
  --defaults "%DEFAULTS%"

pause
