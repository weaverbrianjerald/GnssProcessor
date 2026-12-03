#!/usr/bin/env python3
"""rinex_multipath.py: code multipath per signal straight from a RINEX 3 observation file.

For every code observable C<b><a> of every satellite, the code-minus-carrier multipath
combination is formed with two carrier phases of the same satellite:

    MP_b = P_b - L_b - 2 / (g - 1) * (L_b - L_p),      g = (f_b / f_p)^2

P_b is the code (m), L_b the phase of the same band (m) and L_p the phase of a partner band.
The combination removes geometry, clocks, troposphere and first-order ionosphere; what is left
is the code multipath and noise of P_b plus a constant per phase arc (ambiguities and biases).
The constant is removed by subtracting the arc mean, so the values are relative to the arc's
own average: a multipath that stays the same over a whole arc is not seen.

An arc ends at a data gap, a loss-of-lock flag on either phase, or a jump of the
geometry-free phase L_b - L_p larger than --gf-jump-m between consecutive epochs. Arcs
shorter than --min-arc epochs are dropped. Within an arc, a value farther from the arc median
than --outlier-k robust sigmas (and at least --outlier-floor-m) is removed as an outlier
before the mean is taken; the count is printed.

With a RINEX 3 navigation file (--nav), elevation and azimuth come from the broadcast
ephemeris of GPS, Galileo, BeiDou (geostationary satellites included) and QZSS; GLONASS
satellites then have no elevation and appear in the tables under "all" only.

No processing run and no precise product is needed: the tables come from the observation file
alone, so they serve as a first look at a station before any PPP run.

Usage (from the repository root, Python with numpy and pandas)::

    python scripts/rinex_multipath.py NOME0940.24O --nav NOME0940.24P
    python scripts/rinex_multipath.py NOME0940.24O --nav NOME0940.24P --csv nome_mp.csv --plot nome_mp.png
    python scripts/rinex_multipath.py OBS.rnx --systems G,E --hours 0 6

Output:
  * a table of RMS multipath (m) by signal and 10-degree elevation bin, with the median C/N0;
  * a table of RMS multipath of the low satellites (default below 30 degrees) by 30-degree
    azimuth sector, which shows a direction-dependent reflector such as a sea surface;
  * --csv: one row per satellite, signal and epoch (time, elevation, azimuth, MP, C/N0, arc);
  * --plot: RMS multipath against elevation, one line per signal (needs matplotlib).

Limits: RINEX 3 observation files only (RINEX 2 is refused); the arc-mean removal hides a
constant multipath; signals of the same band share the partner phase, so MP_b holds the
partner's phase noise too (millimetres, negligible against code multipath).
"""

from __future__ import annotations

import argparse
import math
import sys
from collections import defaultdict
from datetime import datetime, timedelta

import numpy as np
import pandas as pd

C_LIGHT = 299792458.0
GPS_EPOCH = datetime(1980, 1, 6)

# Carrier frequencies (Hz) by system and RINEX band digit. GLONASS FDMA bands 1 and 2 are
# computed per satellite from the header's GLONASS SLOT / FRQ # record.
FREQ = {
    "G": {1: 1575.42e6, 2: 1227.60e6, 5: 1176.45e6},
    "E": {1: 1575.42e6, 5: 1176.45e6, 7: 1207.14e6, 8: 1191.795e6, 6: 1278.75e6},
    "C": {1: 1575.42e6, 2: 1561.098e6, 5: 1176.45e6, 7: 1207.14e6, 8: 1191.795e6, 6: 1268.52e6},
    "J": {1: 1575.42e6, 2: 1227.60e6, 5: 1176.45e6, 6: 1278.75e6},
    "R": {3: 1202.025e6, 4: 1600.995e6, 6: 1248.06e6},
    "S": {1: 1575.42e6, 5: 1176.45e6},
    "I": {5: 1176.45e6, 9: 2492.028e6},
}
# Partner band preference: the first band in the list other than the code's own band
# that has a phase on that satellite.
PARTNER_ORDER = {"G": [1, 2, 5], "E": [1, 5, 7, 6, 8], "C": [2, 6, 7, 5, 1, 8],
                 "J": [1, 2, 5, 6], "R": [1, 2, 3], "S": [1, 5], "I": [5, 9]}

# Broadcast-orbit constants: gravitational parameter (m^3/s^2) and Earth rotation rate (rad/s).
MU = {"G": 3.986005e14, "J": 3.986005e14, "E": 3.986004418e14, "C": 3.986004418e14}
OMEGA_E = {"G": 7.2921151467e-5, "J": 7.2921151467e-5, "E": 7.2921151467e-5, "C": 7.292115e-5}
BDS_GEO = {f"C{n:02d}" for n in (1, 2, 3, 4, 5, 59, 60, 61, 62, 63)}


# --------------------------------------------------------------------------- reading


def _num(s: str) -> float:
    s = s.strip().replace("D", "E").replace("d", "e")
    return float(s) if s else float("nan")


def read_obs(path: str, systems: set[str] | None):
    """Parse a RINEX 3 observation file.

    @return (obs_types, glo_k, interval, records): obs_types maps a system letter to its
            observable codes; glo_k maps a GLONASS satellite to its frequency number;
            records is a list of (epoch datetime, {sat: {code: (value, lli, ssi)}}).
    """
    obs_types: dict[str, list[str]] = {}
    glo_k: dict[str, int] = {}
    interval = float("nan")
    records = []
    with open(path, "r", errors="replace") as f:
        cur_sys = None
        glo_pending: list[str] = []
        for line in f:
            label = line[60:80].strip()
            if label == "RINEX VERSION / TYPE":
                if not line[:9].strip().startswith("3"):
                    sys.exit(f"{path}: RINEX version {line[:9].strip()} is not supported (RINEX 3 only).")
            elif label == "SYS / # / OBS TYPES":
                if line[0] != " ":
                    cur_sys = line[0]
                    obs_types[cur_sys] = []
                obs_types[cur_sys] += line[7:58].split()
            elif label == "INTERVAL":
                interval = float(line[:10])
            elif label == "GLONASS SLOT / FRQ #":
                glo_pending += line[4:60].split()
            elif label == "END OF HEADER":
                break
        for i in range(0, len(glo_pending) - 1, 2):
            glo_k[glo_pending[i]] = int(glo_pending[i + 1])

        epoch = None
        sats: dict[str, dict[str, tuple[float, int, int]]] = {}
        remaining = 0
        for line in f:
            if line.startswith(">"):
                if epoch is not None:
                    records.append((epoch, sats))
                flag = int(line[31:32] or 0)
                remaining = int(line[32:35])
                if flag > 1:  # event records: skip their lines
                    epoch, sats = None, {}
                    for _ in range(remaining):
                        next(f, None)
                    remaining = 0
                    continue
                sec = float(line[19:29])
                epoch = datetime(int(line[2:6]), int(line[7:9]), int(line[10:12]),
                                 int(line[13:15]), int(line[16:18])) + timedelta(seconds=sec)
                sats = {}
                continue
            if epoch is None or remaining <= 0:
                continue
            remaining -= 1
            sat = line[:3].replace(" ", "0")
            s = sat[0]
            if s not in obs_types or (systems and s not in systems):
                continue
            vals = {}
            for k, code in enumerate(obs_types[s]):
                field = line[3 + 16 * k: 3 + 16 * (k + 1)]
                if len(field) < 14 or not field[:14].strip():
                    continue
                lli = field[14:15].strip()
                ssi = field[15:16].strip()
                vals[code] = (float(field[:14]), int(lli) if lli.isdigit() else 0,
                              int(ssi) if ssi.isdigit() else 0)
            sats[sat] = vals
        if epoch is not None:
            records.append((epoch, sats))
    return obs_types, glo_k, interval, records


def read_nav(path: str) -> dict[str, list[dict]]:
    """Parse the Keplerian records (GPS, Galileo, BeiDou, QZSS) of a RINEX 3 navigation file."""
    eph: dict[str, list[dict]] = defaultdict(list)
    lines_per = {"G": 8, "E": 8, "C": 8, "J": 8, "I": 8, "R": 4, "S": 4}
    with open(path, "r", errors="replace") as f:
        for line in f:
            if line[60:80].strip() == "END OF HEADER":
                break
        lines = f.readlines()
    i = 0
    while i < len(lines):
        line = lines[i]
        s = line[:1]
        n = lines_per.get(s)
        if n is None or not line[1:3].strip().isdigit():
            i += 1
            continue
        block = lines[i:i + n]
        i += n
        if s not in MU or len(block) < 8:
            continue
        v = []
        for b in block[1:8]:
            v += [_num(b[4 + 19 * k: 4 + 19 * (k + 1)]) for k in range(4)]
        eph[line[:3].replace(" ", "0")].append({
            "crs": v[1], "dn": v[2], "m0": v[3], "cuc": v[4], "e": v[5], "cus": v[6],
            "sqrta": v[7], "toe": v[8], "cic": v[9], "omega0": v[10], "cis": v[11], "i0": v[12],
            "crc": v[13], "omega": v[14], "omegadot": v[15], "idot": v[16], "week": v[18]})
    return eph


# --------------------------------------------------------------------------- geometry


def sat_ecef(e: dict, sat: str, t_sys: float) -> np.ndarray:
    """ECEF position (m) from a broadcast Keplerian record; t_sys in seconds of the record's week."""
    s = sat[0]
    a = e["sqrta"] ** 2
    tk = t_sys - e["toe"]
    tk -= 604800.0 * round(tk / 604800.0)
    n = math.sqrt(MU[s] / a ** 3) + e["dn"]
    m = e["m0"] + n * tk
    ek = m
    for _ in range(12):
        ek = m + e["e"] * math.sin(ek)
    nu = math.atan2(math.sqrt(1 - e["e"] ** 2) * math.sin(ek), math.cos(ek) - e["e"])
    phi = nu + e["omega"]
    du = e["cus"] * math.sin(2 * phi) + e["cuc"] * math.cos(2 * phi)
    dr = e["crs"] * math.sin(2 * phi) + e["crc"] * math.cos(2 * phi)
    di = e["cis"] * math.sin(2 * phi) + e["cic"] * math.cos(2 * phi)
    u = phi + du
    r = a * (1 - e["e"] * math.cos(ek)) + dr
    inc = e["i0"] + di + e["idot"] * tk
    xp, yp = r * math.cos(u), r * math.sin(u)
    we = OMEGA_E[s]
    if sat in BDS_GEO:
        om = e["omega0"] + e["omegadot"] * tk - we * e["toe"]
        xg = xp * math.cos(om) - yp * math.cos(inc) * math.sin(om)
        yg = xp * math.sin(om) + yp * math.cos(inc) * math.cos(om)
        zg = yp * math.sin(inc)
        f5 = math.radians(-5.0)
        y5 = yg * math.cos(f5) + zg * math.sin(f5)
        z5 = -yg * math.sin(f5) + zg * math.cos(f5)
        c, sn = math.cos(we * tk), math.sin(we * tk)
        return np.array([xg * c + y5 * sn, -xg * sn + y5 * c, z5])
    om = e["omega0"] + (e["omegadot"] - we) * tk - we * e["toe"]
    return np.array([xp * math.cos(om) - yp * math.cos(inc) * math.sin(om),
                     xp * math.sin(om) + yp * math.cos(inc) * math.cos(om),
                     yp * math.sin(inc)])


def enu_basis(xyz: np.ndarray) -> np.ndarray:
    x, y, z = xyz
    lon = math.atan2(y, x)
    lat = math.atan2(z, math.hypot(x, y) * (1 - 6.69437999014e-3))  # good to a few arc-minutes
    sl, cl, sp, cp = math.sin(lon), math.cos(lon), math.sin(lat), math.cos(lat)
    return np.array([[-sl, cl, 0.0], [-sp * cl, -sp * sl, cp], [cp * cl, cp * sl, sp]])


def elev_azim(eph, sat, epoch: datetime, rx: np.ndarray, R: np.ndarray):
    recs = eph.get(sat)
    if not recs:
        return float("nan"), float("nan")
    gps_s = (epoch - GPS_EPOCH).total_seconds()
    if sat[0] == "C":
        gps_s -= 14.0 + 1356 * 604800.0  # BDT starts at GPS week 1356 and runs 14 s behind
    tow = gps_s % 604800.0
    week = int(gps_s // 604800.0)
    # RINEX 3 states the Galileo week on the GPS week count and the BeiDou week on the BDT count.
    best = min(recs, key=lambda e: abs((week - e["week"]) * 604800.0 + tow - e["toe"]))
    los = sat_ecef(best, sat, tow) - rx
    enu = R @ los
    el = math.degrees(math.asin(enu[2] / np.linalg.norm(enu)))
    az = math.degrees(math.atan2(enu[0], enu[1])) % 360.0
    return el, az


# --------------------------------------------------------------------------- multipath


def freq_of(sat: str, band: int, glo_k: dict[str, int]) -> float | None:
    s = sat[0]
    if s == "R" and band in (1, 2):
        k = glo_k.get(sat)
        if k is None:
            return None
        return (1602.0e6 + k * 0.5625e6) if band == 1 else (1246.0e6 + k * 0.4375e6)
    return FREQ.get(s, {}).get(band)


def approx_position(path: str) -> np.ndarray | None:
    with open(path, "r", errors="replace") as f:
        for line in f:
            if line[60:80].strip() == "APPROX POSITION XYZ":
                return np.array([float(line[0:14]), float(line[14:28]), float(line[28:42])])
            if line[60:80].strip() == "END OF HEADER":
                return None
    return None


def build_rows(obs_types, glo_k, records, eph, rx, interval, gf_jump_m):
    """One row per (satellite, code signal, epoch) with the raw MP value and the arc key."""
    R = enu_basis(rx) if rx is not None else None
    rows = []
    geo_cache: dict[tuple[str, datetime], tuple[float, float]] = {}
    last: dict[tuple[str, str], tuple[datetime, float, int]] = {}  # (sat, code) -> (epoch, gf, arc)
    arc_counter = 0
    for epoch, sats in records:
        for sat, vals in sats.items():
            s = sat[0]
            codes = [c for c in obs_types[s] if c[0] == "C" and c in vals]
            if not codes:
                continue
            phase_of_band: dict[int, str] = {}
            for c in obs_types[s]:
                if c[0] == "L" and c in vals and vals[c][0] != 0.0:
                    phase_of_band.setdefault(int(c[1]), c)
            for code in codes:
                b = int(code[1])
                lb = f"L{code[1:]}" if f"L{code[1:]}" in vals else phase_of_band.get(b)
                if lb is None:
                    continue
                partner = next((p for p in PARTNER_ORDER.get(s, []) if p != b and p in phase_of_band), None)
                if partner is None:
                    continue
                lp = phase_of_band[partner]
                fb, fp = freq_of(sat, b, glo_k), freq_of(sat, partner, glo_k)
                if not fb or not fp:
                    continue
                P = vals[code][0]
                Lb = vals[lb][0] * C_LIGHT / fb
                Lp = vals[lp][0] * C_LIGHT / fp
                g = (fb / fp) ** 2
                mp = P - Lb - 2.0 / (g - 1.0) * (Lb - Lp)
                gf = Lb - Lp
                key = (sat, code)
                prev = last.get(key)
                new_arc = (prev is None
                           or (epoch - prev[0]).total_seconds() > 1.5 * interval
                           or (vals[lb][1] & 1) or (vals[lp][1] & 1)
                           or abs(gf - prev[1]) > gf_jump_m)
                if new_arc:
                    arc_counter += 1
                    arc = arc_counter
                else:
                    arc = prev[2]
                last[key] = (epoch, gf, arc)
                if R is not None and s in MU:
                    ga = geo_cache.get((sat, epoch))
                    if ga is None:
                        ga = elev_azim(eph, sat, epoch, rx, R)
                        geo_cache[(sat, epoch)] = ga
                else:
                    ga = (float("nan"), float("nan"))
                snr_code = f"S{code[1:]}"
                snr = vals[snr_code][0] if snr_code in vals else float("nan")
                rows.append((epoch, sat, f"{s} {code}", f"{lb}/{lp}", arc, mp, ga[0], ga[1], snr))
    df = pd.DataFrame(rows, columns=["time", "sat", "signal", "phases", "arc", "mp_raw_m",
                                     "elevation_deg", "azimuth_deg", "cn0_dbhz"])
    return df


def remove_arc_means(df: pd.DataFrame, min_arc: int, outlier_k: float, outlier_floor_m: float):
    """Drop short arcs, screen single-epoch outliers within each arc, subtract the arc mean.

    A value is an outlier when it lies more than max(outlier_k x 1.4826 x MAD, outlier_floor_m)
    from its arc's median. The mean is taken over the values kept.
    @return (rows kept, number of outliers removed).
    """
    n = df.groupby("arc")["mp_raw_m"].transform("size")
    df = df[n >= min_arc].copy()
    med = df.groupby("arc")["mp_raw_m"].transform("median")
    dev = (df["mp_raw_m"] - med).abs()
    mad = dev.groupby(df["arc"]).transform("median")
    bound = np.maximum(outlier_k * 1.4826 * mad, outlier_floor_m)
    keep = dev <= bound
    n_out = int((~keep).sum())
    df = df[keep].copy()
    df["mp_m"] = df["mp_raw_m"] - df.groupby("arc")["mp_raw_m"].transform("mean")
    return df, n_out


def rms(x: pd.Series) -> float:
    x = x.dropna()
    return float(np.sqrt(np.mean(x ** 2))) if len(x) else float("nan")


def tables(df: pd.DataFrame, low_deg: float):
    out = df.copy()
    out["elev_bin"] = (out["elevation_deg"] // 10 * 10)
    by_sig = out.groupby("signal").agg(n=("mp_m", "size"), rms_all=("mp_m", rms),
                                      cn0_median=("cn0_dbhz", "median"))
    by_bin = out.dropna(subset=["elev_bin"]).pivot_table(index="signal", columns="elev_bin",
                                                         values="mp_m", aggfunc=rms)
    by_bin.columns = ["<0" if c < 0 else f"{int(c):d}-{int(c) + 10:d}" for c in by_bin.columns]
    t1 = by_sig.join(by_bin)
    low = out[out["elevation_deg"] < low_deg].copy()
    low["az_sector"] = (low["azimuth_deg"] // 30 * 30).astype(int)
    t2 = low.pivot_table(index="signal", columns="az_sector", values="mp_m", aggfunc=rms)
    t2.columns = [f"{c:03d}-{c + 30:03d}" for c in t2.columns]
    return t1, t2


def plot(df: pd.DataFrame, path: str) -> None:
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    d = df.dropna(subset=["elevation_deg"]).copy()
    d["elev_bin"] = d["elevation_deg"] // 5 * 5 + 2.5
    present = [s for s in ["G", "E", "C", "J"] if (d["signal"].str[0] == s).any()]
    if not present:
        print("no satellite with an elevation: no figure", file=sys.stderr)
        return
    fig, axes = plt.subplots(1, len(present), figsize=(4.6 * len(present), 4.5), sharey=True, squeeze=False)
    axes = axes[0]
    for ax, s in zip(axes, present):
        sub = d[d["signal"].str[0] == s]
        for sig, g in sub.groupby("signal"):
            curve = g.groupby("elev_bin")["mp_m"].apply(rms)
            ax.plot(curve.index, curve.values, marker=".", label=sig[2:])
        ax.set_title({"G": "GPS", "E": "Galileo", "C": "BeiDou", "J": "QZSS"}[s])
        ax.set_xlabel("elevation (deg)")
        ax.grid(alpha=0.3)
        ax.legend(fontsize=7)
    axes[0].set_ylabel("RMS code multipath (m)")
    fig.tight_layout()
    fig.savefig(path, dpi=110)


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("obs", help="RINEX 3 observation file")
    ap.add_argument("--nav", help="RINEX 3 navigation file (elevation and azimuth)")
    ap.add_argument("--systems", default=None, help="comma list of system letters, e.g. G,E (default: all)")
    ap.add_argument("--hours", nargs=2, type=float, default=None, metavar=("FROM", "TO"),
                    help="hours after the first epoch to keep")
    ap.add_argument("--gf-jump-m", type=float, default=0.15,
                    help="geometry-free phase jump between epochs that ends an arc (m, default 0.15)")
    ap.add_argument("--min-arc", type=int, default=20, help="shortest arc kept, in epochs (default 20)")
    ap.add_argument("--outlier-k", type=float, default=6.0,
                    help="outlier bound in robust sigmas (1.4826 x MAD) about the arc median (default 6)")
    ap.add_argument("--outlier-floor-m", type=float, default=1.0,
                    help="smallest outlier bound (m, default 1.0)")
    ap.add_argument("--low-deg", type=float, default=30.0,
                    help="elevation below which the azimuth-sector table is formed (default 30)")
    ap.add_argument("--csv", help="write the per-epoch rows to this CSV")
    ap.add_argument("--plot", help="write the RMS-against-elevation figure to this PNG")
    a = ap.parse_args(argv)

    systems = set(a.systems.split(",")) if a.systems else None
    obs_types, glo_k, interval, records = read_obs(a.obs, systems)
    if not records:
        sys.exit("no observation epochs read")
    if math.isnan(interval):
        interval = (records[1][0] - records[0][0]).total_seconds() if len(records) > 1 else 30.0
    if a.hours:
        t0 = records[0][0]
        records = [r for r in records if a.hours[0] <= (r[0] - t0).total_seconds() / 3600.0 < a.hours[1]]
    eph = read_nav(a.nav) if a.nav else {}
    rx = approx_position(a.obs) if a.nav else None
    if a.nav and (rx is None or not np.any(rx)):
        print("no APPROX POSITION XYZ in the header: no elevation or azimuth", file=sys.stderr)
        rx = None

    df = build_rows(obs_types, glo_k, records, eph, rx, interval, a.gf_jump_m)
    df, n_out = remove_arc_means(df, a.min_arc, a.outlier_k, a.outlier_floor_m)
    print(f"{a.obs}: {len(records)} epochs at {interval:g} s, {df['sat'].nunique()} satellites, "
          f"{df['arc'].nunique()} arcs, {len(df)} multipath values, {n_out} outliers removed")
    t1, t2 = tables(df, a.low_deg)
    pd.set_option("display.width", 250)
    pd.set_option("display.max_columns", 30)
    print("\nRMS code multipath (m) by signal and elevation bin (deg); n = values, cn0 = median C/N0 (dB-Hz)")
    print(t1.round(3).to_string())
    print(f"\nRMS code multipath (m) of satellites below {a.low_deg:g} deg, by azimuth sector (deg from north)")
    print(t2.round(3).to_string())
    if a.csv:
        df.to_csv(a.csv, index=False, float_format="%.4f")
        print(f"\nwrote {a.csv}")
    if a.plot:
        plot(df, a.plot)
        print(f"wrote {a.plot}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
