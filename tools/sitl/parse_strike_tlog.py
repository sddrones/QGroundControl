#!/usr/bin/env python3
"""Summarize QGC .tlog for strike / guided debugging (ArduPlane/QuadPlane)."""
from __future__ import annotations

import math
import sys
from collections import defaultdict

from pymavlink import mavutil


def haversine_m(lat1: float, lon1: float, lat2: float, lon2: float) -> float:
    r = 6371000.0
    p1, p2 = math.radians(lat1), math.radians(lat2)
    dphi = math.radians(lat2 - lat1)
    dlmb = math.radians(lon2 - lon1)
    a = math.sin(dphi / 2) ** 2 + math.cos(p1) * math.cos(p2) * math.sin(dlmb / 2) ** 2
    return 2 * r * math.asin(min(1.0, math.sqrt(a)))


def main() -> int:
    path = sys.argv[1] if len(sys.argv) > 1 else r"d:\Work\QGroundControl\tools\sitl\2026-05-08 18-01-38.tlog"
    mav = mavutil.mavlink_connection(path)

    last_mode: dict[int, int] = {}
    home: dict[int, tuple[float, float]] = {}
    last_gps: dict[int, tuple[float, float, float]] = {}
    last_vfr: dict[int, tuple[float, float, float]] = {}  # airspeed, groundspeed, throttle

    ack_counts: dict[tuple[int, int], int] = defaultdict(int)
    ack_fail_lines: list[str] = []

    stat_lines: list[str] = []

    wp_band: list[tuple[float, int, float, float, float, float, float]] = []
    # rel_t, sysid, wp_dist, aspd, gspd, thr, d_home_m

    t0_boot: int | None = None
    last_boot_ms = 0
    while True:
        m = mav.recv_match(blocking=False)
        if m is None:
            break
        tb = getattr(m, "time_boot_ms", None)
        if tb is not None:
            last_boot_ms = int(tb)
            if t0_boot is None:
                t0_boot = last_boot_ms
        rel_t = (last_boot_ms - t0_boot) / 1000.0 if t0_boot is not None else 0.0

        tname = m.get_type()
        sid = m.get_srcSystem()

        if tname == "HEARTBEAT" and getattr(m, "type", None) == 1 and getattr(m, "autopilot", None) == 3:
            cm = int(m.custom_mode)
            if last_mode.get(sid) != cm:
                mode_s = mavutil.mode_mapping_apm.get(cm, f"unknown({cm})")
                print(f"[{rel_t:8.1f}s] MODE sys={sid} {mode_s} (custom_mode={cm})")
                last_mode[sid] = cm

        if tname == "HOME_POSITION":
            nh = (m.latitude / 1e7, m.longitude / 1e7)
            if home.get(sid) != nh:
                home[sid] = nh
                print(f"[{rel_t:8.1f}s] HOME sys={sid} lat={home[sid][0]:.7f} lon={home[sid][1]:.7f}")

        if tname == "GLOBAL_POSITION_INT":
            lat = m.lat / 1e7
            lon = m.lon / 1e7
            rel_alt = m.relative_alt * 1e-3
            last_gps[sid] = (lat, lon, rel_alt)

        if tname == "VFR_HUD":
            last_vfr[sid] = (float(m.airspeed), float(m.groundspeed), float(m.throttle))

        if tname == "NAV_CONTROLLER_OUTPUT":
            wp = float(m.wp_dist)
            v = last_vfr.get(sid, (float("nan"), float("nan"), float("nan")))
            d_home = float("nan")
            if sid in home and sid in last_gps:
                d_home = haversine_m(last_gps[sid][0], last_gps[sid][1], home[sid][0], home[sid][1])
            if 800.0 <= wp <= 1100.0:
                wp_band.append((rel_t, sid, wp, v[0], v[1], v[2], d_home))

        if tname == "COMMAND_ACK":
            cmd = int(m.command)
            res = int(m.result)
            ack_counts[(cmd, res)] += 1
            if res != 0:
                ack_fail_lines.append(
                    f"[{rel_t:8.1f}s] COMMAND_ACK cmd={cmd} result={res} "
                    f"progress={getattr(m, 'progress', 'n/a')} result_ex={getattr(m, 'result_param2', 0)}"
                )

        if tname == "STATUSTEXT" and m.severity <= 5:
            txt = m.text.rstrip("\x00")
            if any(k in txt.lower() for k in ("fence", "rtl", "fail", "reject", "ekf", "guided", "mode")):
                stat_lines.append(f"[{rel_t:8.1f}s] SEV{m.severity} {txt}")

    print("\n=== COMMAND_ACK non-ACCEPT (sample up to 40) ===")
    for ln in ack_fail_lines[:40]:
        print(ln)

    print("\n=== COMMAND_ACK counts (cmd, result) result:0=ACCEPTED ===")
    for (cmd, res), c in sorted(ack_counts.items(), key=lambda x: -x[1])[:30]:
        print(f"  cmd={cmd} result={res}  n={c}")

    print("\n=== NAV wp_dist in [800,1100] m (first/last 25 rows) ===")
    for row in wp_band[:25]:
        rel_t, sid, wp, asp, gs, thr, dh = row
        print(
            f"  t={rel_t:8.1f}s sys={sid} wp_dist={wp:6.1f}m aspd={asp:4.1f} gspd={gs:4.1f} thr={thr:4.0f}% d_home={dh:7.1f}m"
        )
    if len(wp_band) > 50:
        print(f"  ... ({len(wp_band)} rows total, middle omitted) ...")
    for row in wp_band[-25:]:
        rel_t, sid, wp, asp, gs, thr, dh = row
        print(
            f"  t={rel_t:8.1f}s sys={sid} wp_dist={wp:6.1f}m aspd={asp:4.1f} gspd={gs:4.1f} thr={thr:4.0f}% d_home={dh:7.1f}m"
        )

    print("\n=== STATUSTEXT (filtered, up to 50) ===")
    for ln in stat_lines[:50]:
        print(ln)

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
