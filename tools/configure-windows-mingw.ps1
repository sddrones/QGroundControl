# Configure QGroundControl for Windows MinGW, avoiding "ninja: failed recompaction: Permission denied".
# Run from repo root: .\tools\configure-windows-mingw.ps1
# If you still get Permission denied: close QtCreator and all terminals in the build dir, then delete output\QGC-Debug and run again.

$buildDir = Join-Path $PSScriptRoot ".." "output" "QGC-Debug"
$buildDir = [System.IO.Path]::GetFullPath($buildDir)

# Remove Ninja lock/log so CMake's "ninja -t restat" can succeed (Windows file locking)
$toRemove = @(
    (Join-Path $buildDir ".ninja_log"),
    (Join-Path $buildDir ".ninja_lock")
)
foreach ($f in $toRemove) {
    if (Test-Path $f) {
        Remove-Item -Force $f -ErrorAction SilentlyContinue
        if (Test-Path $f) { Write-Warning "Could not remove $f - close programs using the build dir and try again." }
    }
}

$env:PATH = "D:\Qt\Tools\mingw1310_64\bin;D:\Qt\Tools\Ninja;$env:PATH"
Set-Location (Join-Path $PSScriptRoot "..")
cmake --preset windows-debug
exit $LASTEXITCODE
