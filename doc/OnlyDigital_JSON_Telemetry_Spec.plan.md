---
name: OnlyDigital JSON telemetry spec
overview: Define a versioned JSON exchange format based on the current OnlyDigital OSD modules and FireControl data sources. The onboard side emits it periodically, and the host parses it to reproduce the same flight-data semantics without requiring pixel-perfect layout reproduction.
date: 20260330
isProject: false
sourcePlan: onlydigital_json_telemetry_spec_ad66944b.plan.md
---

# OnlyDigital Flight Data JSON Exchange Specification

## 1. Scope and Basis

- **OnlyDigital**, `OsdType::OnlyDigital` in [`FireControlBase.hpp`](../src/FireControl/FireControlBase.hpp), draws only the digital channel in [`TrackDisplayState.cpp`](../src/Display/TrackDisplayState.cpp): it skips `AnalogBitmap` and `AnalogRGB`, keeps Region 0 of `BaseOSD`, `BaseOSD2`, `DigitalBitmap`, `DigitalRGB`, and Region 3 of `CommonRGB`, and does not draw Region 6.
- **Default OSD content** comes from fixed modules in [`Turing::InitializeUIDisplay`](../src/Turing.cpp), including `CenterCross`, primary and secondary target rectangles, `TeleCamRect`, `PipRect`, `TimeErrorCross`, the `DigitalRGB` image, and `IndicatorUIFactory` left/right scales, plus the `[osdSetup] setup` string in [`turing.ini`](../src/turing.ini), such as `BatteryInfo`, `GpsInfo`, `TimeMission`, `RemoteSignal`, `SBTriple`, `SCTriple`, `HitState`, `AiState`, `Compass`, `GroundSpeedData`, and `AltData`.

## 2. Design Principles

- **Semantic alignment with onboard data**: field names and units should align with [`turing_base_types.h`](../src/turing_base_types.h) and `GetXxx()` functions so the host does not have to infer data from on-screen strings.
- **Explicit altitude separation**: [`AltDataModule`](../src/Display/AltDataModule.cpp) uses `VFR_HUD_T.alt` in meters, while [`AltIndex`](../src/Display/AltIndex.cpp) uses `GLOBAL_POSITION.rel_alt` converted from millimeters to meters. The JSON keeps these as separate fields.
- **Versioning**: the payload must include `schemaVersion` so new fields can be added compatibly.
- **Time**: use `timestampUnixMs` in UTC or an RFC3339 string. If the onboard side uses `steady_clock`, convert it or align it with GPS/system time before output.

## 3. Top-Level Structure

| Key | Type | Description |
|----|------|-------------|
| `schemaVersion` | string | Example: `"1.0.0"` |
| `timestampUnixMs` | integer | Sampling or packet timestamp in UTC milliseconds |
| `osdContext` | object | Fixed or optional context such as `{ "osdType": "OnlyDigital" }` |
| `vfrHud` | object | Maps to `VFR_HUD_T` |
| `globalPosition` | object | Maps to `GLOBAL_POSITION` |
| `battery` | object | Maps to `BATTERY_STATUS_T` |
| `gps` | object | Maps to `GPS_STATUS_T` |
| `heartbeat` | object | Maps to `HEART_BEAT_T`, including `flightMode` and `armed` |
| `mission` | object | `currentWaypoint` and `waypointDistance`; [`MissionCurrentDisplayModule`](../src/Display/MissionCurrentDisplayModule.cpp) treats distance as decimeters and displays `distanceKm = waypointDistance * 0.1 / 1000` |
| `arm` | object | `totalArmTimeMs`, `timeSinceArmInAirMs` |
| `radio` | object | `rssi` from `RADIO_STATUS_T` |
| `rssiByPlane` | object | Optional; keys are vehicle index strings and values come from `GetRssi(idx)` |
| `switches` | object | `sbValue`, `scValue`, range 1 to 3 |
| `hitState` | integer | Range 0 to 2 |
| `aiStatus` | integer | Range 0 to 2 |
| `attitude` | object | From `GetLatestAttitude()`: `pitch`, `roll`, `yaw`, and angular rates |
| `objectIndex` | string | From `GetObjectIndex()` |
| `timeSync` | object | Optional time error fields |
| `estimatorStatus` | object | Optional [`ESTIMATOR_STATUS_T`](../src/turing_base_types.h) |

The payload does not contain video frames, Region pixel coordinates, or ARGB bitmaps. If the host needs an OSD-like layout, it can bind these fields to a local fixed layout template.

## 4. Substructure Fields and Units

### 4.1 `vfrHud`

Maps to `VFR_HUD_T`:

- `airSpeed` (float, m/s)
- `groundSpeed` (float, m/s), source for [`GroundSpeedDataModule`](../src/Display/GroundSpeedDataModule.cpp)
- `heading` (integer), `int16_t`
- `throttle` (integer, 0-65535)
- `alt` (float, m), the barometric/fused altitude text used by `AltDataModule`
- `climb` (float, m/s)

### 4.2 `globalPosition`

Maps to `GLOBAL_POSITION`:

- `lat` / `lon` (integer, 1e7 degrees, common MAVLink convention)
- `alt` (integer, mm)
- `rel_alt` (integer, mm), relative altitude; [`AltIndex`](../src/Display/AltIndex.cpp) displays `rel_alt / 1000` meters
- `vx`, `vy`, `vz` (integer, cm/s)
- `heading` (integer, cdeg)

### 4.3 `battery`

Maps to `BATTERY_STATUS_T`:

- `voltageBattery` (integer, mV); `65535` or `UINT16_MAX` means invalid
- `currentBattery` (integer, cA, or 0.01 A); `-1` means invalid
- `batteryRemaining` (integer, percent); `-1` means invalid

### 4.4 `gps`

Maps to `GPS_STATUS_T`:

- `satellitesVisible` (integer)
- `positionAccuracy` (float, m), displayed as `X.Xm`
- `groundSpeed` (float, m/s)

### 4.5 `heartbeat`

- `armed` (boolean)
- `flightMode` (string)
- `baseMode`, `customMode`, `systemStatus` (integer)
- `systemId`, `compId` (integer)

### 4.6 `mission`

- `currentWaypoint` (integer, `0` means invalid)
- `waypointDistance` (integer, decimeters)

### 4.7 `attitude`

- `pitch`, `roll`, `yaw` (float, rad)
- `pitchSpeed`, `rollSpeed`, `yawSpeed` (float, rad/s)
- Optional `yawDeg` (integer) for direct compass-strip alignment.

## 5. Mapping to On-Screen Strings

| On-screen module | Data source |
|----------|-------------|
| `gs XX m/s` | `vfrHud.groundSpeed` |
| `Alt XX m` | `vfrHud.alt` |
| Left scale value | `round(vfrHud.groundSpeed)` plus AppOptions scale range |
| Right scale value | `round(globalPosition.rel_alt/1000)` plus AppOptions scale range |
| Battery `XX%` | `battery.batteryRemaining` |
| `X.XV X.XA` | Converted from `voltageBattery` and `currentBattery` |
| Satellite count | `gps.satellitesVisible` |
| Accuracy `X.Xm` | `gps.positionAccuracy` |
| Time/waypoint | `arm.totalArmTimeMs` plus `mission.*`; JSON provides raw values and the format is decided by [`AppOptions::GetTimeDisplayFormat`](../src/Display/TotalArmTimeDisplayModule.cpp) |
| `NN%` RSSI | `rssiByPlane` or current vehicle `GetRssi` |
| SB/SC three-position switches | `switches.sbValue` / `switches.scValue` |
| Seek/AI icon state | `hitState` / `aiStatus` |

## 6. JSON Schema Recommendation

- Use **JSON Schema draft 2020-12**, or the project's standard version. The root `required` list should at least include `["schemaVersion","timestampUnixMs"]`; other fields can become required gradually.
- Use `minimum` and `maximum` constraints for fields such as `hitState`, `aiStatus`, and `switches.sbValue`.
- Extension fields must not change existing field semantics. Increment the minor version when adding compatible fields.

## 7. Minimum Example

```json
{
  "schemaVersion": "1.0.0",
  "timestampUnixMs": 1711800000123,
  "osdContext": { "osdType": "OnlyDigital" },
  "vfrHud": {
    "airSpeed": 12.3,
    "groundSpeed": 11.8,
    "heading": 270,
    "throttle": 450,
    "alt": 120.5,
    "climb": 0.2
  },
  "globalPosition": {
    "lat": 454642110,
    "lon": 91913830,
    "alt": 125000,
    "rel_alt": 118500,
    "vx": 0, "vy": 0, "vz": 0,
    "heading": 2700
  },
  "battery": {
    "voltageBattery": 16800,
    "currentBattery": 1250,
    "batteryRemaining": 78
  },
  "gps": {
    "satellitesVisible": 18,
    "positionAccuracy": 1.2,
    "groundSpeed": 11.8
  },
  "heartbeat": { "armed": true, "flightMode": "AUTO", "baseMode": 0, "customMode": 0, "systemStatus": 3 },
  "mission": { "currentWaypoint": 5, "waypointDistance": 200 },
  "arm": { "totalArmTimeMs": 113000, "timeSinceArmInAirMs": 45000 },
  "radio": { "rssi": 200 },
  "switches": { "sbValue": 2, "scValue": 1 },
  "hitState": 1,
  "aiStatus": 2,
  "attitude": { "pitch": 0.05, "roll": -0.02, "yaw": 1.23 },
  "objectIndex": "01"
}
```

## 8. Implementation Notes

- The onboard side can serialize these fields at an existing `FireControlBase` snapshot point. Pay attention to threading because `GetVfrHud`, `GetLatestAttitude`, and related calls already use locks or dedicated mutexes.
- The transport layer, such as file output, TCP, or MQTT, and output frequency are task decisions. JSON can be emitted as one line per record for stream parsing.

```mermaid
flowchart LR
  subgraph onboard [Onboard Turing]
    FC[FireControlBase]
    SER[JSON serializer]
    FC --> SER
  end
  subgraph host [Host]
    PARSE[JSON parse]
    UI[UI reproduction as needed]
    PARSE --> UI
  end
  SER -->|"Periodic file or stream"| PARSE
```

## 9. To-Do

- Confirm the initial `schemaVersion`, for example `1.0.0`, and whether `timestamp` uses UTC milliseconds or RFC3339.
- Optionally add a formal JSON Schema file and sample `*.json` files for CI validation.
- Optionally aggregate fields from FireControl and write NDJSON or file output on the onboard side.
