# Five GStreamer Plugins on Windows

Some GPU-specific GStreamer plugins can fail to load on Windows when the matching driver or vendor runtime is missing. In affected environments this can produce startup failures or SEH crashes.

## Affected Plugins

| Plugin DLL | Purpose | Dependency |
| --- | --- | --- |
| `libgstamfcodec.dll` | AMD hardware codec support | AMD driver / AMF runtime |
| `libgstd3d11.dll` | Direct3D 11 video rendering | System D3D11/DXGI runtime |
| `libgstnvcodec.dll` | NVIDIA hardware codec support | NVIDIA driver libraries |
| `libgstqsv.dll` | Intel Quick Sync support | Intel graphics driver / Media SDK |
| `libgstwin32ipc.dll` | Windows IPC support | Compatible MinGW/runtime libraries |

## Default Handling

The deployment scripts skip these plugins by default so the release package can start reliably. Existing release directories can be cleaned with `tools\fix-gstreamer-5-plugins.ps1`.

Video playback and recording continue to work with the remaining GStreamer plugins, but these specific GPU acceleration paths are not enabled.

## Enabling a Plugin Manually

Only copy one of these plugins back when the matching driver or SDK is installed and its dependencies have been verified. If loading still fails, inspect the DLL with Dependencies or `dumpbin /dependents` and install the missing runtime.
