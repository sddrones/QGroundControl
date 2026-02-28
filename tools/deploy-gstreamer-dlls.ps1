# Copy GStreamer runtime DLLs to QGroundControl.exe directory so it can run without PATH.
# IMPORTANT: Only use with an exe built with the SAME toolchain as GStreamer:
#   - MSVC exe  -> use GStreamer from msvc_x86_64 (this script default).
#   - MinGW exe -> use GStreamer from mingw_x86_64 (set GSTREAMER_1_0_ROOT_MINGW_X86_64).
# Mixing MinGW exe + MSVC GStreamer DLLs causes "32 bit pseudo relocation" and no window.
# Usage: .\tools\deploy-gstreamer-dlls.ps1

$ErrorActionPreference = "Stop"

# Exe directory: Debug or Release; use env to override (e.g. for Release: $env:QGC_EXE_DIR = "output\Windows-MinGW\Release")
$ExeDir = $env:QGC_EXE_DIR
if (-not $ExeDir) { $ExeDir = $PSScriptRoot + "\..\output\Windows-Debug\Debug" }
$ExeDir = $ExeDir -replace '/', '\'
if (-not [System.IO.Path]::IsPathRooted($ExeDir)) { $ExeDir = Join-Path $PSScriptRoot ".." $ExeDir }

# MinGW build must use MinGW GStreamer (64-bit). mingw_x86 = 32-bit -> causes 0xc000007b with 64-bit exe.
# Prefer paths that contain x86_64 (64-bit); avoid mingw_x86 without _64 (32-bit).
$MingwCandidates = @()
if ($env:GSTREAMER_1_0_ROOT_MINGW_X86_64) { $MingwCandidates += $env:GSTREAMER_1_0_ROOT_MINGW_X86_64 }
$MingwCandidates += "D:\Dev\gstreamer\1.0\mingw_x86_64\1.0\mingw_x86_64", "D:\Dev\gstreamer\1.0\mingw_x86_64"
$MingwCandidates += "C:\gstreamer\1.0\mingw_x86_64\1.0\mingw_x86_64", "C:\gstreamer\1.0\mingw_x86_64"
$MingwCandidates += "D:\Dev\gstreamer\1.0\mingw_x86_64\1.0\mingw_x86", "C:\gstreamer\1.0\mingw_x86_64\1.0\mingw_x86"
$MsvcCandidates = @()
if ($env:GSTREAMER_1_0_ROOT_MSVC_X86_64) { $MsvcCandidates += $env:GSTREAMER_1_0_ROOT_MSVC_X86_64 }
$MsvcCandidates += "D:\Dev\gstreamer\1.0\msvc_x86_64", "C:\gstreamer\1.0\msvc_x86_64"

$GStreamerRoot = $null
foreach ($r in $MingwCandidates) {
    $r = $r -replace '/', '\'
    if ($r -and (Test-Path (Join-Path $r "bin"))) { $GStreamerRoot = $r; break }
}
if (-not $GStreamerRoot) {
    foreach ($r in $MsvcCandidates) {
        $r = $r -replace '/', '\'
        if ($r -and (Test-Path (Join-Path $r "bin"))) { $GStreamerRoot = $r; break }
    }
}
if (-not $GStreamerRoot) { $GStreamerRoot = "D:\Dev\gstreamer\1.0\msvc_x86_64" }

$GStreamerBin = Join-Path $GStreamerRoot "bin"
if (-not (Test-Path $GStreamerBin)) {
    Write-Host "GStreamer bin not found: $GStreamerBin"
    Write-Host "Install GStreamer: MinGW build needs mingw_x86_64 (see tools\GSTREAMER_MINGW_WINDOWS.md); MSVC build needs msvc_x86_64."
    Write-Host "Or set GSTREAMER_1_0_ROOT_MINGW_X86_64 / GSTREAMER_1_0_ROOT_MSVC_X86_64 to your install path."
    exit 1
}
$isMingw = $GStreamerRoot -match "mingw"
$likely32bit = $GStreamerRoot -match "mingw_x86\\" -and $GStreamerRoot -notmatch "mingw_x86_64"
Write-Host "Using GStreamer: $GStreamerRoot" + $(if ($isMingw) { " (MinGW)" } else { " (MSVC)" })
if ($likely32bit) {
    Write-Host "WARNING: Path contains mingw_x86 (often 32-bit). QGroundControl is 64-bit; using 32-bit DLLs causes error 0xc000007b."
    Write-Host "         Install 64-bit MinGW GStreamer (mingw_x86_64) or set GSTREAMER_1_0_ROOT_MINGW_X86_64 to a path with bin/lib containing 64-bit DLLs."
}

if (-not (Test-Path $ExeDir)) {
    Write-Host "Exe directory not found: $ExeDir"
    exit 1
}

# Copy all DLLs from bin/ and lib/ (recursive – MinGW may put glib/gst in lib or subdirs)
$dlls = @()
foreach ($dir in @($GStreamerBin, (Join-Path $GStreamerRoot "lib"))) {
    if (Test-Path $dir) {
        $dlls += Get-ChildItem -Path $dir -Filter "*.dll" -Recurse -File -ErrorAction SilentlyContinue
    }
}
if (-not $dlls) {
    Write-Host "No DLLs under $GStreamerBin or lib"
    exit 1
}
$copied = @{}
foreach ($dll in $dlls) {
    $dest = Join-Path $ExeDir $dll.Name
    Copy-Item -Path $dll.FullName -Destination $dest -Force
    if (-not $copied[$dll.Name]) { Write-Host "Copied $($dll.Name)"; $copied[$dll.Name] = $true }
    # MinGW uses lib*.dll but the loader often expects name without "lib" (e.g. glib-2.0-0.dll)
    if ($dll.Name -match '^lib(.+\.dll)$') {
        $altName = $Matches[1]
        $altDest = Join-Path $ExeDir $altName
        Copy-Item -Path $dll.FullName -Destination $altDest -Force
        if (-not $copied[$altName]) { Write-Host "Copied $altName (from $($dll.Name))"; $copied[$altName] = $true }
    }
}

# Copy gstreamer-1.0 plugins folder (full set; same as Debug).
# Release build now disables IPO/LTO on Windows so plugin load no longer triggers SEH.
$PluginSrc = Join-Path $GStreamerRoot "lib\gstreamer-1.0"
$PluginDst = Join-Path $ExeDir "gstreamer-1.0"
if (Test-Path $PluginSrc) {
    if (-not (Test-Path $PluginDst)) { New-Item -ItemType Directory -Path $PluginDst -Force | Out-Null }
    Copy-Item -Path (Join-Path $PluginSrc "*") -Destination $PluginDst -Recurse -Force
    $plugCount = (Get-ChildItem -Path $PluginDst -Filter "*.dll" -File -ErrorAction SilentlyContinue).Count
    Write-Host "Copied gstreamer-1.0 plugins ($plugCount DLLs)."
}

Write-Host "Done. Run: $ExeDir\QGroundControl.exe"
