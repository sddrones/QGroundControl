---
name: OnlyDigital JSON telemetry spec
overview: Output only the data fields directly required by on-screen strings, define a compact-key JSON packet format, and keep each packet under 1400 characters.
date: 20260330
isProject: false
sourcePlan: onlydigital_json_telemetry_spec_ad66944b.plan.md
---

# OnlyDigital Minimum On-Screen Packet Plan (Under 1400 Characters)

## 1. Goal

- Output only the fields directly required by on-screen strings instead of the full telemetry structure.
- Keep each single-line JSON packet under **1400 characters**.
- Let the host render strings and perform basic unit conversion only. It should not rebuild complex business state.

## 2. Minimum Field List

| On-screen module | Output key | Value description |
|---|---|---|
| `gs XX m/s` | `gs` | Ground speed in m/s, float, preferably 1 decimal place |
| `Alt XX m` | `alt` | Altitude in meters, float, preferably 1 decimal place |
| Left scale value | `gsi` | Ground-speed scale value, `round(gs)` |
| Right scale value | `ali` | Altitude scale value, `round(relAltM)` |
| Battery `XX%` | `bat` | Battery percentage, int |
| `X.XV X.XA` | `bv` `ba` | Voltage in V and current in A, float, preferably 1 decimal place |
| Satellite count | `sat` | Satellite count, int |
| Accuracy `X.Xm` | `acc` | Position accuracy in meters, float, preferably 1 decimal place |
| Time display | `armMs` | Total armed duration in milliseconds, int |
| Waypoint display | `wp` `wpDm` | Current waypoint number and waypoint distance in decimeters |
| `NN%` RSSI | `rssi` | Signal strength percentage, int |
| SB/SC three-position switches | `sb` `sc` | Switch value from 1 to 3, int |
| Seek/AI icon state | `hit` `ai` | State value from 0 to 2, int |
| PrimaryTarget | `pt` | Primary target rectangle, `[x,y,w,h]`, int |
| SecondaryTarget | `st` | Secondary target rectangle, `[x,y,w,h]`, int |
| CenterCross coordinate | `cc` | Center cross coordinate, `[x,y]`, int, supplied by a dedicated FireControl function |

`relAltM` is an internal conversion value from `GLOBAL_POSITION.rel_alt / 1000`. It is not emitted directly and is used only to generate `ali`.

## 3. Packet Format

- Use a flat structure and short key names. Avoid nested objects.
- Do not output fields such as `schemaVersion`, `timestamp`, or `osdContext` unless they are required by the on-screen display.
- Keep only these JSON keys in a fixed order to make packet length easy to compare:

`gs, alt, gsi, ali, bat, bv, ba, sat, acc, armMs, wp, wpDm, rssi, sb, sc, hit, ai, pt, st, cc`

## 4. 1400 Character Budget

- Target upper bound: `len(JSON.stringify(packet)) <= 1400`.
- The current minimum field set, including `pt/st/cc`, is normally below 350 characters. It remains far below 1400 even with signs and negative values.
- Precision rule: `gs/alt/bv/ba/acc` use at most 1 decimal place and are rounded when needed.
- Coordinate rule: `pt/st/cc` are integer pixel coordinates and do not emit unit fields.
- Any new field must first pass a packet length budget check.

## 5. Minimum Example

```json
{"gs":11.8,"alt":120.5,"gsi":12,"ali":119,"bat":78,"bv":16.8,"ba":12.5,"sat":18,"acc":1.2,"armMs":113000,"wp":5,"wpDm":200,"rssi":87,"sb":2,"sc":1,"hit":1,"ai":2,"pt":[812,436,96,72],"st":[1020,458,88,66],"cc":[960,540]}
```

## 6. Implementation To-Do

- The onboard side outputs the minimum packet using the keys above and clamps floats to 1 decimal place.
- The onboard side reads `pt/st` from PrimaryTarget/SecondaryTarget module data and writes `cc` from the dedicated FireControl function.
- The host consumes the minimum packet directly and assembles strings using the existing text templates.
- Add a length guard: if serialized output exceeds 1400 characters, warn and discard extension fields.
