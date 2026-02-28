# Diagnose MinGW link: capture full link command and errors for math symbol undefined refs.
# Run from repo root: .\tools\diagnose-link.ps1

$ErrorActionPreference = "Stop"
$buildDir = "D:\Work\QGroundControl\output\QGC-Debug"
$outFile = "D:\Work\QGroundControl\output\link-diagnose.txt"

$env:PATH = "D:\Qt\Tools\mingw1310_64\bin;D:\Qt\Tools\Ninja;$env:PATH"

Write-Host "Building with verbose to capture link command and errors..."
Write-Host "Output: $outFile"

# Ninja verbose: shows exact commands. We only need the failing link step.
Set-Location $buildDir
& ninja -v QGroundControl.exe 2>&1 | Tee-Object -FilePath $outFile -Variable out | Out-Null
$exitCode = $LASTEXITCODE

# If ninja rebuilt deps first, the file may be large. Extract last link command and errors.
$content = Get-Content $outFile -Raw
# Find last occurrence of "cmd.exe /c" or "g++.exe" that contains "QGroundControl.exe" (the final link)
$linkBlock = $content -split "\[\d+/\d+\]" | Where-Object { $_ -match "QGroundControl\.exe" -and $_ -match "g\+\+|ld\.exe" } | Select-Object -Last 1
$errBlock = $content -split "FAILED:|error:" | Select-Object -Last 1

Write-Host "`n--- Last link-related block (approx) ---"
if ($linkBlock) { $linkBlock.Trim().Substring(0, [Math]::Min(2000, $linkBlock.Trim().Length)) } else { "Not found; see full $outFile" }
Write-Host "`n--- Exit code: $exitCode ---"
