# OpenIPC (aviateur) and QGC Video Implementation Comparison

## 1. OpenIPC (aviateur) Implementation

### 1.1 GStreamer Pipeline

**Location**: `tools/aviateur/src/player/gst/gst_decoder.cpp` - `create_pipeline()`

```text
udpsrc
  -> rtpjitterbuffer latency=10
  -> rtph264depay / rtph265depay
  -> tee
  -> decodebin3 or forced avdec_h264/avdec_h265
  -> videoconvert
  -> video/x-raw,format=NV12
  -> appsink name=mysink max-buffers=1 drop=true
```

Key points:

- The downstream side is fixed to system-memory NV12. Regardless of whether the decoder is hardware or software, the end of the pipeline is always `videoconvert` + `video/x-raw,format=NV12` + `appsink`. The decoded result is converted inside GStreamer to system memory before it is handed to the application.
- `decodebin3` automatically selects the decoder when hardware is not forced. If it selects a decoder such as `d3d11h264dec`, GStreamer inserts conversion such as `d3d11download` as needed when connecting to `videoconvert`, and the data delivered to `appsink` remains system-memory NV12.
- When `force_sw_decoding=true`, the pipeline uses `avdec_h264 name=dec max-threads=1 ...`. The whole path is CPU decode -> one `videoconvert` -> NV12 -> `appsink`, without GPU-to-CPU-to-GPU pixel bouncing.

### 1.2 Frame Fetch and Upload

**Location**: `tools/aviateur/src/player/gst/video_player.cpp` - `VideoPlayerGst::update()`

- The `new_sample` callback pulls a sample from `appsink` and stores it in `GstDecoder::sample_` behind a mutex.
- The main loop or render thread calls `try_pull_sample()` from `update()` to take the current frame.
- `gst_video_frame_map(&vframe, &info, buffer, GST_MAP_READ)` maps the buffer as a `GstVideoFrame` with system-memory Y/UV pointers.
- `yuvRenderer_->updateTextureDataGst(vframe)` then:
  - reads Y and UV pointers from `GST_VIDEO_FRAME_PLANE_DATA`;
  - uses the Pathfinder command encoder through calls such as `encoder->write_texture(mTexY, {}, plane_y_data);` and `encoder->write_texture(mTexU, {}, plane_uv_data);`;
  - calls `mQueue->submit(encoder, mFence)` for asynchronous submission without blocking the main thread.
- `render(target)` then draws a full-screen YUV-to-RGB quad using the Y/UV textures.

Data flow summary:

- Inside GStreamer: decode, possibly hardware, then convert to system memory if needed, then `videoconvert` -> NV12 -> `appsink`.
- Inside the application: `appsink` delivers system-memory NV12, the application performs one CPU-to-GPU upload through Pathfinder, then renders with its own pipeline.

### 1.3 Rendering and Graphics Stack

- Pathfinder is a GPU abstraction used to create textures, command encoders, and queue submissions.
- `YuvRenderer` creates its own Y/UV textures (`R8` and `Rg8` for NV12), uploads through `write_texture`, and renders into the target texture with a custom YUV fragment shader.
- There is no Qt Quick or QML path. It avoids the scene graph and a second upload through `qml6glsink`, so the path is shorter and easier to control.

### 1.4 Why It Performs Better

1. Only one CPU-to-GPU upload occurs. The decoded result is normalized to system-memory NV12 inside GStreamer, then the application uploads it once through Pathfinder and renders it. It avoids decoding on the GPU, downloading to CPU, and then handing the frame to another graphics stack for another upload.
2. There is no D3D11-to-OpenGL cross-API fallback. It avoids the common Windows QGC path of `d3d11h264dec -> d3d11download -> qml6glsink(OpenGL)`, so the GPU-to-CPU-to-GPU copy chain does not appear.
3. `appsink` uses `max-buffers=1 drop=true`, which limits latency and backlog by keeping only the newest frame.
4. Upload is asynchronous through `mQueue->submit(encoder, mFence)`, so decode, upload, and rendering can overlap better.
5. The rendering stack is lighter: Pathfinder plus a full-screen YUV quad is shorter than Qt Quick + QML + OpenGL/ANGLE composition.
6. The software decode path is clean: CPU decode -> `videoconvert` -> NV12 -> `appsink` -> one upload. At resolutions such as 720p, this often feels better than hardware decode plus download plus upload.

## 2. QGC Implementation

### 2.1 Current Hardware Decode Path

- `d3d11h264dec` outputs `video/x-raw(memory:D3D11Memory)`.
- `d3d11download` copies from GPU to CPU.
- `capsfilter(NV12)` normalizes the format.
- `qml6glsink` uploads again for Qt Quick/OpenGL display.

In short: GPU decode -> GPU-to-CPU copy -> CPU-to-GPU upload, with two large transfers.

### 2.2 Software Decode Path

- `avdec_h264` -> `videoconvert` -> `capsfilter(I420)` or similar -> `qml6glsink`.
- This has only one CPU-to-GPU upload, similar to OpenIPC's decode-to-system-memory and upload-once model. That is why software decode can also feel better in QGC.

### 2.3 Difference from OpenIPC

| Item | OpenIPC (aviateur) | Current QGC |
|------|--------------------|-------------|
| Decode output to application | Unified system-memory NV12 through `videoconvert + appsink` | Hardware decode uses D3D11 memory, `d3d11download`, then sink input |
| Upload to GPU | Application performs one Pathfinder `write_texture` | `qml6glsink` uploads again through Qt/GL |
| Graphics/UI stack | Pathfinder, no Qt Quick | Qt Quick + QML + OpenGL/ANGLE |
| Frame buffering | `appsink max-buffers=1 drop=true` | Managed inside GStreamer and `qml6glsink` |
| Upload method | Asynchronous `submit(encoder, mFence)` | Decided by the Qt/GL pipeline |

## 3. Ideas QGC Can Reuse Without Replacing the Qt Stack

1. Normalize the pipeline to system memory plus one upload in the short term:
   - For UDP H.264, use decode, optional hardware first, then `videoconvert` -> `video/x-raw,format=NV12` -> `appsink`.
   - In QGC, use an existing or new Qt/OpenGL texture upload interface to fetch NV12 from `appsink`, upload once, and pass it to Qt for display.
   - Even if `d3d11h264dec` is selected, GStreamer can convert internally to system memory through `d3d11download` or an equivalent element, avoiding another explicit download-before-`qml6glsink` path in QGC.
   - The cost is giving up possible zero-copy D3D11 rendering, but it immediately removes the second GPU upload from the current hardware decode path and matches OpenIPC's single-upload model.
2. Use the `appsink` strategy:
   - Use `max-buffers=1 drop=true`, or a small buffer count, to reduce latency and backlog.
3. Long-term D3D11 zero-copy path:
   - If hardware decode must stay fully off CPU, decode and render must be unified on D3D11. A custom D3D11 sink would hand texture handles to Qt's D3D11 RHI and avoid pulling system memory through `appsink`. This is heavier and differs from OpenIPC's current implementation.

## 4. Summary

- OpenIPC performs better mainly because the pipeline ends in system-memory NV12 plus `appsink`, performs only one CPU-to-GPU upload, and uses its own lightweight renderer without the D3D11-to-OpenGL second upload path.
- Current QGC hardware decode is slower mainly because the path contains `d3d11download` and a later `qml6glsink` upload.
- Without replacing the Qt graphics stack, the most direct reusable idea is to collect the pipeline at system-memory NV12 plus `appsink` and upload once from the application side to the active graphics API.
