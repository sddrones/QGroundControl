# Run QGroundControl (Debug build) from command line so stderr/stdout are visible.
# Fixes: no window and no error when double-clicking (errors only show in console).
# If you see "32 bit pseudo relocation" / Mingw-w64 runtime failure: your exe is MinGW
# but GStreamer DLLs in the folder are MSVC - rebuild with -DQGC_ENABLE_GST_VIDEOSTREAMING=OFF
# and do not copy MSVC GStreamer DLLs, or use MinGW-built GStreamer.
# Usage: .\tools\run-qgc-debug.ps1

$ErrorActionPreference = "Continue"
$ExeDir = $PSScriptRoot + "\..\output\QGC-Debug\Debug"
$Exe = Join-Path $ExeDir "QGroundControl.exe"

if (-not (Test-Path $Exe)) {
    Write-Host "Not found: $Exe"
    exit 1
}

# GStreamer expects plugins in ../lib/gstreamer-1.0; we deployed to ./gstreamer-1.0
$PluginDir = Join-Path $ExeDir "gstreamer-1.0"
if (Test-Path $PluginDir) {
    $PluginPath = $PluginDir -replace '\\', '/'
    $env:GST_PLUGIN_PATH = $PluginPath
    $env:GST_PLUGIN_PATH_1_0 = $PluginPath
    $env:GST_PLUGIN_SYSTEM_PATH = $PluginPath
    $env:GST_PLUGIN_SYSTEM_PATH_1_0 = $PluginPath
}

Push-Location $ExeDir
try {
    Write-Host "Starting QGroundControl (output below)..."
    & $Exe
    $exitCode = $LASTEXITCODE
    Write-Host "Process exited with code: $exitCode"
} finally {
    Pop-Location
}
Write-Host "Press any key to close..."
$null = $Host.UI.RawUI.ReadKey("NoEcho,IncludeKeyDown")
