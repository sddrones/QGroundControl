# Using MinGW GStreamer on Windows

When QGroundControl is built with MinGW, use the MinGW build of GStreamer. Mixing MSVC and MinGW binaries can cause relocation errors, missing UI, or `0xc000007b`.

## Download

Install the 64-bit MinGW runtime and development MSI packages from the official GStreamer Windows downloads. The package names must contain `x86_64`; do not use the 32-bit `x86` packages.

## Install Path

The scripts look for `GSTREAMER_1_0_ROOT_MINGW_X86_64` first, then common installation directories such as `D:\Dev\gstreamer\1.0\mingw_x86_64` and `C:\gstreamer\1.0\mingw_x86_64`.

If the installer creates a nested layout, point the environment variable at the directory that contains both `bin` and `lib`.

## Configure and Build

Run the Windows debug preset, then build it:

```powershell
cmake --preset windows-debug
cmake --build --preset windows-debug
```

If CMake cannot find GStreamer, set `GSTREAMER_1_0_ROOT_MINGW_X86_64` before configuring.

## Deploy and Run

Deploy Qt and GStreamer DLLs with the project scripts, then run `output\QGC-Debug\Debug\QGroundControl.exe` or `tools\run-qgc-debug.ps1`.
