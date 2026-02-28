# Remove the 5 GStreamer plugins that cause "The specified program could not be found" / SEH crash on Windows.
# Run once after deploy if you already have gstreamer-1.0 with these plugins.
# Usage: .\tools\fix-gstreamer-5-plugins.ps1
#        Or: $env:QGC_EXE_DIR = "D:\Work\QGroundControl\output\Windows-Release\Release"; .\tools\fix-gstreamer-5-plugins.ps1

$ErrorActionPreference = "Stop"

$ExeDir = $env:QGC_EXE_DIR
if (-not $ExeDir) {
    $ReleaseDir = Join-Path $PSScriptRoot "..\output\Windows-Release\Release"
    $DebugDir = Join-Path $PSScriptRoot "..\output\Windows-Debug\Debug"
    if (Test-Path (Join-Path $ReleaseDir "QGroundControl.exe")) { $ExeDir = $ReleaseDir }
    else { $ExeDir = $DebugDir }
}
$ExeDir = $ExeDir -replace '/', '\'
if (-not [System.IO.Path]::IsPathRooted($ExeDir)) { $ExeDir = Join-Path $PSScriptRoot ".." $ExeDir }

$PluginDir = Join-Path $ExeDir "gstreamer-1.0"
$RemoveList = @(
    "libgstamfcodec.dll",
    "libgstd3d11.dll",
    "libgstnvcodec.dll",
    "libgstqsv.dll",
    "libgstwin32ipc.dll"
)

if (-not (Test-Path $PluginDir)) {
    Write-Host "No gstreamer-1.0 folder at $PluginDir. Nothing to fix."
    exit 0
}

$removed = 0
foreach ($name in $RemoveList) {
    $path = Join-Path $PluginDir $name
    if (Test-Path $path) {
        Remove-Item -Path $path -Force
        Write-Host "Removed: $name"
        $removed++
    }
}

if ($removed -eq 0) {
    Write-Host "None of the 5 problematic plugins were present. Already fixed."
} else {
    Write-Host "Done. Removed $removed plugin(s). Run QGroundControl.exe again."
}
