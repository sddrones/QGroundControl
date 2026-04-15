---
name: Ground station heartbeat and OSD UDP
overview: HeartbeatService parses only heartbeat packets and triggers OnIpChange when the peer IP changes. Turing registers that delegate as an isolation layer and updates both H264RtpUdpSender destinations and the OSD UDP target. RTP and OSD both start from AppOptions [video] IP. FrameFunc sends OSD non-blockingly and does not use PeriodicTask.
date: 20260415
isProject: false
status: Pending review before implementation according to section 11.
---

# Ground Station Heartbeat Detection and RTP/OSD Target Planning

## 1. Requirement Summary

1. **Ground station to local UDP heartbeat**: payload contains a **ground station ID `UINT16`** and a **monotonic sequence number**.
2. **Local record**: read peer **IPv4** from `recvfrom`; support only one logical ground station session, while its IP may change.
3. **RTP / OSD target IP** is maintained uniformly by Turing's `OnIpChange` delegate:
   - During **`H264RtpUdpSender` initialization**, always use [`AppOptions`](../src/AppOptions.hpp) `[video]` `GetVideoUdpIp()` as the target IP. Keep existing port logic: main `GetVideoUdpPort()` and tele `+100`, as in [`AxH264RtspServer.cpp`](../src/JpegStream/AxH264RtspServer.cpp).
   - **`GroundStationHeartbeatService` does not directly modify RTP or OSD**. It calls **`OnIpChange(newIp)`** only when the valid heartbeat source IP differs from the last notified IP. The delegate registered by [`Turing`](../src/Turing.hpp) handles both `SetDestination` for main/tele and the OSD send-IP cache. Do not call the delegate for every valid heartbeat when the IP is unchanged.
4. **No heartbeat or no IP change from heartbeat**: RTP remains on the configured `[video]` IP. No extra fallback branch is required unless timeout recovery is implemented later.
5. **OSD to ground station**: UDP port comes from **`AppOptions::Instance().GetOsdUdpPort()`**, configuration key `osdUdpPort`, default `5601`. Payload follows [`20260330_OnlyDigital_JSON_Telemetry_Spec.plan.md`](20260330_OnlyDigital_JSON_Telemetry_Spec.plan.md): single-line JSON, at most 1400 characters.
6. **OSD send timing**: call non-blocking send directly from [`Turing::FrameFunc`](../src/Turing.cpp), using `sendto` and a prebuilt small buffer. Do not use `PeriodicTask` or `periodicTaskIntervalMs`. If rate reduction is needed, use a frame counter in the same loop.
7. **FireControl**: provide a dedicated center-cross screen-coordinate interface such as `GetCenterCrossScreenXY` for the OSD JSON `cc` field. Primary and secondary target rectangles continue using `GetCurrentTarget`, `GetSecondTarget`, or equivalent interfaces.
8. **Tests**: unit tests are not required for this task.

## 2. HeartbeatService

### 2.1 Responsibilities

- Bind a local UDP port, preferably configurable through `AppOptions` such as `[network] gsHeartbeatUdpPort`.
- In an independent thread, block on `recvfrom`, or use `poll` plus blocking read, and parse the fixed-size heartbeat described in section 3.
- Maintain:
  - `lastPeerIp`: source IP string from the latest valid packet, for logs and diagnostics.
  - `lastNotifiedIp_`: IP passed to the last `OnIpChange` call. Initialize it in `Start` to `GetVideoUdpIp()` so the first heartbeat from the video IP does not trigger the delegate.
- IP change detection:
  1. For each valid heartbeat, read `peerIp`.
  2. If `peerIp != lastNotifiedIp_`, assign `lastNotifiedIp_ = peerIp`.
  3. Call `OnIpChange(newIp)`, preferably with signature `void(const std::string& newIp)`.
- If `peerIp == lastNotifiedIp_`, do not call `OnIpChange` and do not touch RTP/OSD destinations.

### 2.2 OnIpChange Delegate

- Purpose: keep `GroundStationHeartbeatService` independent from `H264RtpUdpSender` and OSD modules. Turing centrally handles where data is sent.
- Type: `std::function<void(const std::string& newIp)>`, or the project's normal callback type.
- Registration: call `SetOnIpChange(...)` from [`Turing::Start`](../src/Turing.cpp), or an equivalent lifecycle point, and capture `this`.
- Delegate body must update both:
  1. **RTP**: call an `AxH264RtspServer` side helper such as `H264RtpUdpApplyGroundStationIp(const char* ip)` and apply `SetDestination(ip, basePort)` and `SetDestination(ip, basePort + 100)` to `g_mainRtpSender` and `g_teleRtpSender`.
  2. **OSD**: update a Turing member such as `std::string groundUdpDestIp_`, guarded by a mutex or double-buffer string, for `FrameFunc` to read before calling `sendto(..., AppOptions::Instance().GetOsdUdpPort())`.
- Initial state: `lastNotifiedIp_` is already the video IP. A first heartbeat from the same IP does not enter the delegate; a first heartbeat from a different IP triggers exactly one delegate call.

### 2.3 Relationship to OSD Sending

- The OSD target IP is the Turing cache updated by `OnIpChange`, using the same `newIp` as RTP. The port is `AppOptions::Instance().GetOsdUdpPort()`, default `5601`.
- `FrameFunc` reads this cache. It does not read a send address directly from `HeartbeatService`, which avoids two competing sources of truth.
- If the product requires OSD only after at least one successful heartbeat, Turing can maintain a `hasSeenHeartbeat_` flag and set it on the first delegate call. This is left as a review choice.

## 3. Heartbeat Protocol

| Field | Type | Description |
|------|------|-------------|
| `stationId` | `uint16_t` | Ground station identifier |
| `sequence` | `uint32_t` | Recommended increasing sequence number; monotonic validation is optional |

- Packet length and byte order must be locked with the ground station before implementation. Recommended options are a fixed 6-byte packet plus either little-endian or big-endian parsing, written explicitly in code comments.
- Invalid packets, such as wrong length, are discarded without updating IP or triggering `OnIpChange`.

## 4. H264RtpUdpSender Changes

- Add **`SetDestination(std::string ip, uint16_t port)`**, or a `const char*` equivalent:
  - Use the same `mutex_` as `SendAnnexB` through `std::lock_guard`.
  - If `ip` and `port` match current `destIp_` and `destPort_`, return immediately.
  - Otherwise close `sock_`, update `destIp_` and `destPort_`, set `socketValid_=false`, and let the next `SendAnnexB` rebuild through `EnsureSocket()`.
- Initialization remains unchanged: `InitH264RtspServer` constructs `H264RtpUdpSender(AppOptions::GetVideoUdpIp(), basePort, ...)`, so the default IP comes from the video section.

## 5. Non-Blocking OSD Send in FrameFunc

- In the `FrameFunc` `while (running)` loop, near the end of single-frame processing, call a helper such as **`OsdTelemetryUdp::TrySendOneFrameNonBlocking(...)`**.
- The helper uses the current OSD destination IP provided by Turing. Before any IP change, that is the startup video-section IP, matching RTP initialization.
- Use a pre-serialized `std::string` or fixed `char[]` and one `sendto` call. Do not perform blocking DNS or large allocations in this thread.
- Optional rate reduction: use a member `uint32_t frameCounter_` and send only when `frameCounter_ % N == 0`. `N` can be configured in `AppOptions`, default `1`.
- Do not send OSD from `PeriodicTask()`.

## 6. Optional Heartbeat Timeout Recovery to Video IP

- If needed later, after `T` milliseconds without a valid packet, reset `lastNotifiedIp_` to `GetVideoUdpIp()` and trigger `OnIpChange(videoIp)` if the internal target needs to be restored. Turing still changes both RTP and OSD cache through the delegate.
- This behavior is not required for the current task. Without it, RTP and OSD remain at the destination selected by the last `OnIpChange`.

## 7. AppOptions

| Key | Description |
|-----|-------------|
| **`osdUdpPort`** | Confirmed addition: OSD UDP destination port, default `5601`. Add `GetOsdUdpPort()` in `AppOptions` using the same style as `GetVideoUdpPort()`, and write default `5601` to [`turing.ini`](../src/turing.ini). |
| `gsHeartbeatUdpPort` | Suggested local bind port. |
| `osdUdpSendEveryNFrames` | Suggested default `1`; values above 1 send OSD every N frames. |

## 8. Risks and Review Points

- Changing RTP only when the IP changes significantly reduces decoder and network-path churn. If the ground station NAT egress changes, the update still occurs and is expected.
- For multi-NIC systems, the ground station must send heartbeat packets from the correct interface so RTP/OSD stays on the same path.
- `FrameFunc` JSON generation must keep CPU cost controlled. Use `N` for rate reduction if needed.

## 9. Removed from the Plan

- Updating RTP on every heartbeat.
- Sending OSD through `PeriodicTask`.
- Unit test work.

## 10. Protocol Items for Review

1. Heartbeat byte order and sequence width.
2. Whether OSD must wait until at least one heartbeat is received.
3. Whether heartbeat timeout should restore the video IP.

## 11. Implementation Checklist After Review

1. **[`H264RtpUdpSender.hpp/cpp`](../src/JpegStream/H264RtpUdpSender.hpp)**: implement `SetDestination`, return early for the same IP and port, close the socket, then update destination state.
2. **[`AxH264RtspServer.cpp`](../src/JpegStream/AxH264RtspServer.cpp)** and header if needed: add `H264RtpUdpApplyGroundStationIp(const char* ip)` and apply destinations to `g_mainRtpSender` and `g_teleRtpSender`; keep `InitH264RtspServer` initialized from `GetVideoUdpIp()`.
3. **Create** `GroundStationHeartbeatService.hpp/cpp`, preferably under `production/src/Network/` or the project convention: implement thread, `recvfrom`, parsing, `lastNotifiedIp_` initialization to `GetVideoUdpIp()`, `Start`/`Stop`, and `SetOnIpChange`. Do not implement RTP/OSD inside the service.
4. **[`AppOptions`](../src/AppOptions.hpp) + [`turing.ini`](../src/turing.ini)**: add `osdUdpPort` default `5601`, and optionally add `gsHeartbeatUdpPort` and `osdUdpSendEveryNFrames`.
5. **[`FireControlBase`](../src/FireControl/FireControlBase.hpp)**: add `GetCenterCrossScreenXY`, or an equivalent interface, aligned with CenterCross semantics.
6. **Create** `OsdTelemetryUdp.hpp/cpp`: pull the fields needed by section 1 from `FireControlBase`, generate one-line JSON matching the 20260330 plan, and send through non-blocking `sendto`.
7. **[`Turing.hpp/cpp`](../src/Turing.hpp)**:
   - Add `groundUdpDestIp_`, with mutex or double-buffering, and initialize it to `GetVideoUdpIp()` before HeartbeatService starts.
   - In `Start`, construct and start `GroundStationHeartbeatService`, then register `SetOnIpChange` to call `H264RtpUdpApplyGroundStationIp(newIp.c_str())` and update `groundUdpDestIp_`.
   - Stop the service from `Stop`.
8. **[`Turing::FrameFunc`](../src/Turing.cpp)**: call `OsdTelemetryUdp::TrySendOneFrameNonBlocking(..., groundUdpDestIp_)` inside the loop. Do not change `PeriodicTask` semantics.
9. **`CMakeLists.txt`**: add the new `.cpp` files.
10. **Integration**: change the ground-station heartbeat IP and verify RTP switches only on IP changes; verify OSD arrives at `AppOptions::Instance().GetOsdUdpPort()`, default `5601`.

Completing these steps implements the plan. Unit tests are not part of this task.
