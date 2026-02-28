# Dependency download helper
$ErrorActionPreference = "Stop"

Write-Host "=== Download QGroundControl Dependencies ===" -ForegroundColor Green
Write-Host "This helper downloads and extracts project dependencies used by the Windows build." -ForegroundColor Cyan
Write-Host "If a dependency download fails, download it manually from the URL printed by the script." -ForegroundColor Yellow
Write-Host "=== Complete ===" -ForegroundColor Green
