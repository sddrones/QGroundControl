# Locate a GStreamer installation, including MinGW x86_64 layouts.
$candidates = @(
    $env:GSTREAMER_1_0_ROOT_MINGW_X86_64,
    "D:\Dev\gstreamer\1.0\mingw_x86_64",
    "C:\gstreamer\1.0\mingw_x86_64"
) | Where-Object { $_ }

foreach ($path in $candidates) {
    if (Test-Path (Join-Path $path "bin")) {
        Write-Host $path
        exit 0
    }
}

Write-Error "GStreamer MinGW x86_64 installation was not found."
