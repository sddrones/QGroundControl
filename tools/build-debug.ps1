# QGroundControl debug build helper
param(
    [switch]$Clean,
    [switch]$ConfigureOnly
)

$ErrorActionPreference = "Stop"
$outputDir = "output\Windows-Debug"

Write-Host "=== QGroundControl Debug Build ===" -ForegroundColor Green

if ($Clean -and (Test-Path $outputDir)) {
    Write-Host "Cleaning build directory: $outputDir" -ForegroundColor Yellow
    Remove-Item -Recurse -Force $outputDir
}

Write-Host "Configuring CMake (preset: windows-debug)..." -ForegroundColor Cyan
cmake --preset windows-debug
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

if ($ConfigureOnly) {
    Write-Host "Configure-only mode; skipping build." -ForegroundColor Yellow
    exit 0
}

Write-Host "Building project..." -ForegroundColor Cyan
cmake --build --preset windows-debug
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "=== Debug build complete ===" -ForegroundColor Green
Write-Host "Executable: $outputDir\staging\QGroundControl.exe" -ForegroundColor Gray
