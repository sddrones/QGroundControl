# Phase 0 Standalone Target Simulator

File: `tools/target-simulator/udp_target_simulator.py`

## Scope

- Fixed send rate (`--hz`)
- Single target
- Straight-line constant-speed motion from start to goal
- Real-time UDP output for latitude, longitude, and altitude

## Message Format

Operational radar sources usually provide only `position` (latitude, longitude, altitude) and `timestampUnixMs`. QGC estimates target ground speed and heading from the delta between consecutive positions and timestamps, without relying on `speedMps`. The `speedMps` and related fields below are optional simulator fields.

Each packet sends one JSON object:

```json
{
  "type": "strikeTarget",
  "targetId": "T1",
  "timestampUnixMs": 1710000000000,
  "position": {
    "latitudeDeg": 45.464211,
    "longitudeDeg": 9.191383,
    "altitudeM": 120.0
  },
  "progress01": 0.42,
  "speedMps": 35.0,
  "start": {
    "latitudeDeg": 45.464211,
    "longitudeDeg": 9.191383,
    "altitudeM": 100.0
  },
  "goal": {
    "latitudeDeg": 45.070339,
    "longitudeDeg": 7.686864,
    "altitudeM": 200.0
  }
}
```

## Quick Run

```bash
# Milan Parco Sempione to Turin Piazza Castello, speed 35 m/s, 10 Hz

python .\udp_target_simulator.py `
  --host 127.0.0.1 `
  --port 5901 `
  --target-id T1 `
  --hz 10 `
  --speed-mps 35 `
  --start-lat 45.464211 `
  --start-lon 9.191383 `
  --start-alt 200 `
  --goal-lat 45.070339 `
  --goal-lon 7.686864 `
  --goal-alt 200 `
  --loop
```

## Common Options

- `--loop / --no-loop`: whether to loop sending; loop mode is the default.
- `--pretty-log`: print the complete JSON once per second.
- `--host --port`: UDP destination address.

## Stopping

- Press `Ctrl+C` when running in the foreground.
