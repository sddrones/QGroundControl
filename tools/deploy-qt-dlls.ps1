# Deploy Qt6 runtime DLLs and plugins next to QGroundControl.exe.
# 1) Copy all Qt6*.dll and runtime DLLs from Qt bin to exe dir.
# 2) Run windeployqt6 for QML/plugins.
# Run from repo root. Usage: .\tools\deploy-qt-dlls.ps1
# For Release build: $env:QGC_EXE_DIR = "D:\Work\QGroundControl\output\Windows-Release\Release"; .\tools\deploy-qt-dlls.ps1

$ErrorActionPreference = "Stop"

# Exe directory: use env to override (e.g. Release: $env:QGC_EXE_DIR = "output\Windows-Release\Release")
$ExeDir = $env:QGC_EXE_DIR
if (-not $ExeDir) {
    # Prefer Release if it exists, else Debug
    $ReleaseDir = Join-Path $PSScriptRoot "..\output\Windows-Release\Release"
    $DebugDir = Join-Path $PSScriptRoot "..\output\Windows-Debug\Debug"
    if (Test-Path (Join-Path $ReleaseDir "QGroundControl.exe")) { $ExeDir = $ReleaseDir }
    else { $ExeDir = $DebugDir }
}
$ExeDir = $ExeDir -replace '/', '\'
if (-not [System.IO.Path]::IsPathRooted($ExeDir)) { $ExeDir = Join-Path $PSScriptRoot ".." $ExeDir }
$ExePath = Join-Path $ExeDir "QGroundControl.exe"

$QtRoot = "D:\Qt\6.10.1\mingw_64"
if ($env:CMAKE_PREFIX_PATH) {
    $prefix = ($env:CMAKE_PREFIX_PATH -split ';')[0]
    if ($prefix -and (Test-Path (Join-Path $prefix "bin"))) {
        $QtRoot = $prefix.TrimEnd("\")
    }
}
$QtBin = Join-Path $QtRoot "bin"
$Windeployqt = Join-Path $QtBin "windeployqt6.exe"

if (-not (Test-Path $ExePath)) {
    Write-Host "QGroundControl.exe not found: $ExePath"
    exit 1
}

# Copy Qt6 DLLs from Qt bin first (includes Qt-built libstdc++ etc. that match Qt modules)
if (-not (Test-Path $QtBin)) {
    Write-Host "Qt bin not found: $QtBin"
    exit 1
}
Write-Host "Copying Qt DLLs from $QtBin..."
$dlls = Get-ChildItem -Path $QtBin -Filter "*.dll" -File -ErrorAction SilentlyContinue
foreach ($dll in $dlls) {
    $dest = Join-Path $ExeDir $dll.Name
    Copy-Item -Path $dll.FullName -Destination $dest -Force
}
Write-Host "Copied Qt DLLs from $QtBin to $ExeDir"

# C++ runtime MUST match the MinGW that built Qt (same libstdc++ ABI). Prefer Qt's bin;
# only if missing there, try Qt\Tools\mingw*_64\bin. Do NOT use a different MinGW version.
$runtimeDlls = @("libstdc++-6.dll", "libgcc_s_seh-1.dll", "libwinpthread-1.dll")
$RuntimeSource = $null
foreach ($name in $runtimeDlls) {
    if (Test-Path (Join-Path $QtBin $name)) { $RuntimeSource = $QtBin; break }
}
if (-not $RuntimeSource) {
    $QtTools = Join-Path (Split-Path -Parent (Split-Path -Parent $QtRoot)) "Tools"
    if (Test-Path $QtTools) {
        Get-ChildItem -Path $QtTools -Directory -Filter "mingw*_64" -ErrorAction SilentlyContinue | ForEach-Object {
            $mb = Join-Path $_.FullName "bin"
            $all = $true
            foreach ($name in $runtimeDlls) { if (-not (Test-Path (Join-Path $mb $name))) { $all = $false; break } }
            if ($all -and (-not $RuntimeSource)) { $RuntimeSource = $mb }
        }
    }
}
if (-not $RuntimeSource -and $env:CMAKE_CXX_COMPILER) {
    $RuntimeSource = Split-Path -Parent $env:CMAKE_CXX_COMPILER
}
if ($RuntimeSource) {
    Write-Host "Using C++ runtime from: $RuntimeSource (must match Qt build to avoid _glibcxx_assert_fail errors)"
    foreach ($name in $runtimeDlls) {
        $src = Join-Path $RuntimeSource $name
        if (Test-Path $src) {
            Copy-Item -Path $src -Destination (Join-Path $ExeDir $name) -Force
            Write-Host "  $name"
        } else {
            Write-Host "  WARNING: $name not found in $RuntimeSource" -ForegroundColor Yellow
        }
    }
} else {
    Write-Host "WARNING: Could not find MinGW runtime (libstdc++-6.dll etc.). Qt bin or Qt\Tools\mingw*_64\bin expected." -ForegroundColor Yellow
}

# Deploy QML and plugins with windeployqt6
if (Test-Path $Windeployqt) {
    Write-Host "Running windeployqt6 for QML and plugins..."
    & $Windeployqt --qmldir (Join-Path $PSScriptRoot "..\src") --no-translations $ExePath
    if ($LASTEXITCODE -ne 0) {
        Write-Host "windeployqt6 warning (exit $LASTEXITCODE); Qt DLLs were already copied."
    }
} else {
    Write-Host "windeployqt6 not found; only Qt bin DLLs were copied."
}

# Qt Quick 3D QML module (fixes "qquick3dplugin not found" when FlyView/Viewer3D is enabled)
$DestQml = Join-Path $ExeDir "qml"
if (-not (Test-Path $DestQml)) { New-Item -ItemType Directory -Path $DestQml -Force | Out-Null }
$QtQmlBases = @(
    (Join-Path $QtRoot "lib\qml"),
    (Join-Path $QtRoot "qml"),
    (Join-Path $QtRoot "lib\qml")
)
$QtQmlBase = $null
foreach ($b in $QtQmlBases) {
    if ((Test-Path $b) -and (Test-Path (Join-Path $b "QtQuick3D"))) {
        $QtQmlBase = $b
        break
    }
}
if ($QtQmlBase) {
    Get-ChildItem -Path $QtQmlBase -Directory -Filter "QtQuick3D*" -ErrorAction SilentlyContinue | ForEach-Object {
        $destDir = Join-Path $DestQml $_.Name
        Copy-Item -Path $_.FullName -Destination $destDir -Recurse -Force
        Write-Host "Copied Qt Quick 3D: qml/$($_.Name)"
    }
} else {
    Write-Host "WARNING: Qt Quick 3D not found under $QtRoot (tried lib\qml, qml). Check that Qt Quick 3D is installed for this kit."
}

# Copy double-click launchers so errors show in console when run from Explorer
$LauncherDebug = Join-Path $PSScriptRoot "run-qgc-debug.cmd"
$LauncherRelease = Join-Path $PSScriptRoot "run-qgc-release.cmd"
$LauncherVideoLog = Join-Path $PSScriptRoot "run-qgc-release-video-log.cmd"
$LauncherVideoLogToFile = Join-Path $PSScriptRoot "run-qgc-release-video-log-to-file.cmd"
if (Test-Path $LauncherDebug) {
    Copy-Item -Path $LauncherDebug -Destination (Join-Path $ExeDir "run-qgc-debug.cmd") -Force
    Write-Host "Launcher copied: run-qgc-debug.cmd"
}
if (Test-Path $LauncherRelease) {
    Copy-Item -Path $LauncherRelease -Destination (Join-Path $ExeDir "run-qgc-release.cmd") -Force
    Write-Host "Launcher copied: run-qgc-release.cmd (recommended if exe starts then exits silently)"
}
if (Test-Path $LauncherVideoLog) {
    Copy-Item -Path $LauncherVideoLog -Destination (Join-Path $ExeDir "run-qgc-release-video-log.cmd") -Force
    Write-Host "Launcher copied: run-qgc-release-video-log.cmd (video-only logging, no flood)"
}
if (Test-Path $LauncherVideoLogToFile) {
    Copy-Item -Path $LauncherVideoLogToFile -Destination (Join-Path $ExeDir "run-qgc-release-video-log-to-file.cmd") -Force
    Write-Host "Launcher copied: run-qgc-release-video-log-to-file.cmd (video log to file)"
}

Write-Host "Done. Run: $ExePath"
