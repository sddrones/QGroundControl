#!/usr/bin/env python3
"""
Phase 0 - standalone third-party target simulator.

Features:
- fixed send frequency
- single target
- straight-line constant-speed motion from start to goal
- UDP JSON output with realtime latitude/longitude/altitude
"""

import argparse
import json
import math
import signal
import socket
import sys
import time


EARTH_RADIUS_M = 6371000.0


class GeoPoint:
    def __init__(self, lat_deg, lon_deg, alt_m):
        self.lat_deg = lat_deg
        self.lon_deg = lon_deg
        self.alt_m = alt_m


def _haversine_distance_m(a, b):
    lat1 = math.radians(a.lat_deg)
    lon1 = math.radians(a.lon_deg)
    lat2 = math.radians(b.lat_deg)
    lon2 = math.radians(b.lon_deg)

    dlat = lat2 - lat1
    dlon = lon2 - lon1
    h = math.sin(dlat / 2.0) ** 2 + math.cos(lat1) * math.cos(lat2) * math.sin(dlon / 2.0) ** 2
    return 2.0 * EARTH_RADIUS_M * math.asin(math.sqrt(h))


def _lerp(a, b, t):
    return a + (b - a) * t


def _interpolate(a, b, t):
    return GeoPoint(
        lat_deg=_lerp(a.lat_deg, b.lat_deg, t),
        lon_deg=_lerp(a.lon_deg, b.lon_deg, t),
        alt_m=_lerp(a.alt_m, b.alt_m, t),
    )


def _build_payload(
    *,
    target_id: str,
    now_ms: int,
    position: GeoPoint,
    progress_01: float,
    speed_mps: float,
    start: GeoPoint,
    goal: GeoPoint,
):
    return {
        "type": "strikeTarget",
        "targetId": target_id,
        "timestampUnixMs": now_ms,
        "position": {
            "latitudeDeg": position.lat_deg,
            "longitudeDeg": position.lon_deg,
            "altitudeM": position.alt_m,
        },
        "progress01": progress_01,
        "speedMps": speed_mps,
        "start": {
            "latitudeDeg": start.lat_deg,
            "longitudeDeg": start.lon_deg,
            "altitudeM": start.alt_m,
        },
        "goal": {
            "latitudeDeg": goal.lat_deg,
            "longitudeDeg": goal.lon_deg,
            "altitudeM": goal.alt_m,
        },
    }


def _parse_args():
    parser = argparse.ArgumentParser(description="UDP single-target straight-line simulator")

    parser.add_argument("--host", default="127.0.0.1", help="UDP destination host")
    parser.add_argument("--port", type=int, default=5601, help="UDP destination port")
    parser.add_argument("--target-id", default="T1", help="target identifier")
    parser.add_argument("--hz", type=float, default=10.0, help="send frequency")
    parser.add_argument("--speed-mps", type=float, required=True, help="constant speed in m/s")

    parser.add_argument("--start-lat", type=float, required=True)
    parser.add_argument("--start-lon", type=float, required=True)
    parser.add_argument("--start-alt", type=float, required=True)
    parser.add_argument("--goal-lat", type=float, required=True)
    parser.add_argument("--goal-lon", type=float, required=True)
    parser.add_argument("--goal-alt", type=float, required=True)

    parser.add_argument("--loop", dest="loop", action="store_true", default=True,
                        help="loop movement from start to goal (default: true)")
    parser.add_argument("--no-loop", dest="loop", action="store_false",
                        help="disable loop; stop at goal")
    parser.add_argument("--pretty-log", dest="pretty_log", action="store_true", default=False,
                        help="print full JSON once per second")
    parser.add_argument("--no-pretty-log", dest="pretty_log", action="store_false",
                        help="disable full JSON logging")
    return parser.parse_args()


def _validate_args(args):
    if not (1 <= args.port <= 65535):
        raise ValueError("--port must be in [1, 65535]")
    if args.hz <= 0.0:
        raise ValueError("--hz must be > 0")
    if args.speed_mps <= 0.0:
        raise ValueError("--speed-mps must be > 0")


def main():
    args = _parse_args()

    try:
        _validate_args(args)
    except ValueError as e:
        print(f"ERROR: {e}", file=sys.stderr)
        return 2

    start = GeoPoint(args.start_lat, args.start_lon, args.start_alt)
    goal = GeoPoint(args.goal_lat, args.goal_lon, args.goal_alt)

    distance_m = _haversine_distance_m(start, goal)
    if distance_m < 0.01:
        print("ERROR: start and goal are too close", file=sys.stderr)
        return 2

    duration_s = distance_m / args.speed_mps
    interval_s = 1.0 / args.hz
    send_addr = (args.host, args.port)
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)

    running = True

    def _stop(_sig, _frame):
        nonlocal running
        running = False

    signal.signal(signal.SIGINT, _stop)
    signal.signal(signal.SIGTERM, _stop)

    print(
        "sim started",
        f"target={args.target_id}",
        f"dest={args.host}:{args.port}",
        f"hz={args.hz}",
        f"speed={args.speed_mps}mps",
        f"distance={distance_m:.2f}m",
        f"duration={duration_s:.2f}s",
        f"loop={args.loop}",
    )

    start_monotonic = time.monotonic()
    next_tick = start_monotonic
    last_log_sec = -1

    while running:
        now = time.monotonic()
        if now < next_tick:
            time.sleep(min(0.01, next_tick - now))
            continue

        elapsed_s = now - start_monotonic
        progress_01 = elapsed_s / duration_s

        if progress_01 >= 1.0:
            if args.loop:
                start_monotonic = now
                progress_01 = 0.0
            else:
                progress_01 = 1.0
                running = False

        progress_01 = max(0.0, min(progress_01, 1.0))
        pos = _interpolate(start, goal, progress_01)
        now_ms = int(time.time() * 1000.0)
        payload = _build_payload(
            target_id=args.target_id,
            now_ms=now_ms,
            position=pos,
            progress_01=progress_01,
            speed_mps=args.speed_mps,
            start=start,
            goal=goal,
        )

        sock.sendto(json.dumps(payload, separators=(",", ":"), ensure_ascii=False).encode("utf-8"), send_addr)

        now_sec = int(time.time())
        if now_sec != last_log_sec:
            last_log_sec = now_sec
            if args.pretty_log:
                print(json.dumps(payload, ensure_ascii=False))
            else:
                print(
                    f"tx ts={now_ms} lat={pos.lat_deg:.7f} lon={pos.lon_deg:.7f} "
                    f"alt={pos.alt_m:.1f} progress={progress_01:.3f}"
                )

        next_tick += interval_s
        if next_tick < now:
            next_tick = now + interval_s

    # Send a final goal packet for one-shot mode.
    if not args.loop:
        final_payload = _build_payload(
            target_id=args.target_id,
            now_ms=int(time.time() * 1000.0),
            position=goal,
            progress_01=1.0,
            speed_mps=args.speed_mps,
            start=start,
            goal=goal,
        )
        sock.sendto(
            json.dumps(final_payload, separators=(",", ":"), ensure_ascii=False).encode("utf-8"),
            send_addr,
        )

    print("sim stopped")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
