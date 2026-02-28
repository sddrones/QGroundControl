# QGroundControl incremental build helper
param(
    [switch]$Configure
)

$ErrorActionPreference = "Stop"
$outputDir = "output\Windows-Debug"

Write-Host "=== QGroundControl Incremental Build ===" -ForegroundColor Green

if ($Configure -or !(Test-Path $outputDir)) {
    Write-Host "Configuring CMake (preset: windows-debug)..." -ForegroundColor Cyan
    cmake --preset windows-debug
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
} else {
    Write-Host "Using existing CMake configuration." -ForegroundColor Gray
}

Write-Host "Building incrementally..." -ForegroundColor Cyan
cmake --build --preset windows-debug
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "=== Incremental build complete ===" -ForegroundColor Green
Write-Host "Executable: $outputDir\staging\QGroundControl.exe" -ForegroundColor Gray
