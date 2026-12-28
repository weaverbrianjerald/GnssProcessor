#!/usr/bin/env python3
"""The simulator fixture with BeiDou of card GCB stage 2 (docs/cards/network-vehicle/GCB-GPS-BEIDOU-REFERENCE.md).

The fixture is the current one, runs/simnet60_quiet_col_24h, with BeiDou B1I (C2I/L2I) and B3I (C6I/L6I) added by the
simulator's signals.beidou switch.  Each station is re-synthesised from that fixture's own child configuration
(_child_<station>.json: the station, its seed salt and its biases as generated) with the BeiDou keys added, so every
GPS and Galileo draw is the current fixture's (the BeiDou rows draw from streams of their own).

    py -3.14 scripts/gcb_bds_fixture.py recipe
        writes config/sim/simnet60_quiet_col_24h_bds.json (the current recipe plus the BeiDou keys; a record of what
        the fixture is, readable by synth-network)
    py -3.14 scripts/gcb_bds_fixture.py children <out_dir> [--src <fixture>] [--seed-xor <int>]
        writes <out_dir>/_child_<station>.json for every station of <fixture> with the BeiDou keys added, and
        <out_dir>/network_fixture.json with its paths moved to <out_dir>; --seed-xor (default 0, no change) XORs
        every station's station.seed_salt for a second realization of the per-station streams (white noise,
        multipath and slips, integer draws), the satellites, the atmosphere and the biases unchanged
    py -3.14 scripts/gcb_bds_fixture.py gen <out_dir> --sim-exe <gnss_simulator.exe> [--jobs 8] [--stations a,b]
        runs `synth-static <out_dir>/<station> --sim-config <out_dir>/_child_<station>.json` per station
    py -3.14 scripts/gcb_bds_fixture.py off <out_dir> --sim-exe <exe> --stations a,b,c [--src <fixture>]
        R2.2: re-synthesises the named stations from <fixture>'s children unchanged (BeiDou off) into <out_dir>
    py -3.14 scripts/gcb_bds_fixture.py same <dir_a> <dir_b> --stations a,b,c
        R2.2: every file of each named station byte for byte (the simulator's own log folder aside)
    py -3.14 scripts/gcb_bds_fixture.py ge <old_fixture> <new_fixture>
        R2.3: per station, every GPS and Galileo observation record equal, the header differing only in the BeiDou
        type line; the GPS and Galileo rows of truth_ambiguities.csv and truth_bias.csv equal
    py -3.14 scripts/gcb_bds_fixture.py vis <new_fixture>
        R2.5: per station, the fewest BeiDou satellites at any epoch (truth_visibility.csv, column n_bds), and the
        BeiDou satellites seen

The BeiDou keys: signals.beidou true; biases.isb_gps_bds_m 12.0; multipath.code_amp_bds_b1i_m 0.020 and
code_amp_bds_b3i_m 0.015 (the GPS L1 and Galileo values); synthetic satellite phase biases on L2I (0.02 m) and L6I
(-0.015 m), since the 2024 OSB product has BeiDou code biases (C2I, C6I) and no BeiDou phase bias; receiver code
biases on C2I and C6I per station, deterministic in the station's roster index with periods incommensurate with the
GPS and Galileo ones (the rule of scripts/simnet_make_roster.py), and fixed values for the held-out SZZ000SIM.
"""
import concurrent.futures as cf
import filecmp
import glob
import json
import math
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__))).replace("\\", "/")
SRC = "C:/GnssProcessor/runs/simnet60_quiet_col_24h"
RECIPE = ROOT + "/config/sim/simnet60_quiet_col_24h.json"
RECIPE_BDS = ROOT + "/config/sim/simnet60_quiet_col_24h_bds.json"
ISB_BDS_M = 12.0
SYNTH_OSB = {"L2I": 0.02, "L6I": -0.015}
CONSUMER_BIAS = {"C2I": -0.29, "C6I": 0.33}


def rx_bias_bds(i):
    """Receiver code biases (m) of roster index i on C2I and C6I: periods 37 and 41, incommensurate with the 23, 29
    and 31 of C1C, C2W and C5Q in scripts/simnet_make_roster.py."""
    c2 = 0.50 * math.sin(2.0 * math.pi * (i * 17 % 37) / 37.0)
    c6 = 0.46 * math.cos(2.0 * math.pi * (i * 19 % 41) / 41.0)
    return {"C2I": round(c2, 4), "C6I": round(c6, 4)}


def station_index():
    r = json.load(open(RECIPE, encoding="utf-8"))
    return {s["name"]: i for i, s in enumerate(r["network_stations"])}


def add_bds(cfg, name, idx):
    """The BeiDou keys added to one configuration (a child or the recipe's top level)."""
    cfg.setdefault("signals", {})["beidou"] = True
    cfg["signals"].setdefault("synth_osb_amp_m", {}).update(SYNTH_OSB)
    cfg.setdefault("biases", {})["isb_gps_bds_m"] = ISB_BDS_M
    mp = cfg.setdefault("multipath", {})
    mp["code_amp_bds_b1i_m"] = 0.020
    mp["code_amp_bds_b3i_m"] = 0.015
    if name is not None:
        b = CONSUMER_BIAS if name == "SZZ000SIM" else rx_bias_bds(idx)
        lst = cfg["biases"].setdefault("rx_code_bias", [])
        lst += [{"code": k, "value_m": v} for k, v in b.items()]
    return cfg


def cmd_recipe():
    r = json.load(open(RECIPE, encoding="utf-8"))
    r["_comment"] = ["Card GCB stage 2 (docs/cards/network-vehicle/GCB-GPS-BEIDOU-REFERENCE.md): the recipe of "
                     "runs/simnet60_quiet_col_24h (config/sim/simnet60_quiet_col_24h.json) plus BeiDou B1I/B3I, written "
                     "by scripts/gcb_bds_fixture.py recipe.  The fixture itself is made by re-synthesising each station "
                     "from that fixture's own child configuration with the same keys added (gcb_bds_fixture.py "
                     "children / gen), so its GPS and Galileo records are the current fixture's."] + r.get("_comment", [])
    add_bds(r, None, None)
    for i, s in enumerate(r["network_stations"]):
        b = CONSUMER_BIAS if s["name"] == "SZZ000SIM" else rx_bias_bds(i)
        s["rx_code_bias"] = s.get("rx_code_bias", []) + [{"code": k, "value_m": v} for k, v in b.items()]
    with open(RECIPE_BDS, "w", encoding="utf-8", newline="\n") as fh:
        json.dump(r, fh, indent=2)
        fh.write("\n")
    print(f"recipe: {RECIPE_BDS}")


def cmd_children(out, src, seed_xor=0):
    os.makedirs(out, exist_ok=True)
    idx = station_index()
    n = 0
    for p in sorted(glob.glob(src + "/_child_*.json")):
        c = json.load(open(p, encoding="utf-8"))
        name = c["station"]["name"]
        c["_comment"] = [f"Card GCB stage 2: {p} plus the BeiDou keys (scripts/gcb_bds_fixture.py children)."] \
            + (c.get("_comment") if isinstance(c.get("_comment"), list) else [])
        add_bds(c, name, idx[name])
        if seed_xor:
            # A second realization: every per-station random stream (white noise, multipath and slips, the
            # integer draws) re-drawn; the satellites, the atmosphere and every bias stay as they are.
            old = int(c["station"]["seed_salt"])
            c["station"]["seed_salt"] = old ^ seed_xor
            if c["station"]["seed_salt"] == 0:
                raise SystemExit(f"{name}: seed_salt ^ {seed_xor:#x} is 0, the legacy unsalted value")
            c["_comment"].insert(1, f"Second realization: station.seed_salt {old} ^ {seed_xor:#x}.")
        with open(f"{out}/_child_{name}.json", "w", encoding="utf-8", newline="\n") as fh:
            json.dump(c, fh, indent=2)
        n += 1
    man = open(src + "/network_fixture.json", encoding="utf-8").read()
    old_rel = "runs/" + os.path.basename(src.rstrip("/"))
    new_rel = "runs/" + os.path.basename(out.rstrip("/"))
    open(out + "/network_fixture.json", "w", encoding="utf-8", newline="\n").write(man.replace(old_rel + "/", new_rel + "/"))
    print(f"children: {n} written to {out}; network_fixture.json paths {old_rel} -> {new_rel}")


def run_static(exe, out, children, stations, jobs):
    def one(sta):
        os.makedirs(f"{out}/{sta}", exist_ok=True)
        with open(f"{out}/{sta}.gen.log", "w") as log:
            rc = subprocess.run([exe, "synth-static", f"{out}/{sta}", "--sim-config", f"{children}/_child_{sta}.json"],
                                stdout=log, stderr=subprocess.STDOUT).returncode
        return sta, rc
    with cf.ThreadPoolExecutor(max_workers=jobs) as ex:
        rcs = list(ex.map(one, stations))
    bad = [s for s, rc in rcs if rc != 0]
    print(f"{len(rcs)} stations synthesised, {len(bad)} failed {bad}")
    return 1 if bad else 0


def stations_of(d):
    return sorted(os.path.basename(p)[len("_child_"):-len(".json")] for p in glob.glob(d + "/_child_*.json"))


def cmd_same(a, b, stations):
    bad = 0
    for sta in stations:
        fa = sorted(f for f in os.listdir(f"{a}/{sta}") if os.path.isfile(f"{a}/{sta}/{f}"))
        fb = sorted(f for f in os.listdir(f"{b}/{sta}") if os.path.isfile(f"{b}/{sta}/{f}"))
        diff = [f for f in fa if f not in fb or not filecmp.cmp(f"{a}/{sta}/{f}", f"{b}/{sta}/{f}", shallow=False)]
        extra = [f for f in fb if f not in fa]
        print(f"{sta}: {len(fa)} files compared, {len(diff)} differ {diff}, {len(extra)} only in {b} {extra}")
        bad += len(diff) + len(extra)
    print("same: " + ("IDENTICAL" if bad == 0 else f"{bad} file(s) differ"))
    return 0 if bad == 0 else 1


def rinex_split(path):
    """(header lines, {(epoch line, sat): record line}) of a RINEX 3 observation file."""
    hdr, recs, ep = [], {}, None
    with open(path, encoding="latin-1") as fh:
        for line in fh:
            hdr.append(line)
            if line[60:].strip() == "END OF HEADER":
                break
        for line in fh:
            if line.startswith(">"):
                ep = line[:29]           # the epoch time, without the flag and satellite count
                continue
            recs[(ep, line[:3])] = line
    return hdr, recs


def cmd_ge(old, new):
    worst = 0
    for sta in stations_of(old):
        po = glob.glob(f"{old}/{sta}/*.rnx")[0]
        pn = glob.glob(f"{new}/{sta}/*.rnx")[0]
        ho, ro = rinex_split(po)
        hn, rn = rinex_split(pn)
        hdr_extra = [l for l in hn if l not in ho]
        hdr_missing = [l for l in ho if l not in hn]
        hdr_ok = not hdr_missing and all(l.startswith("C ") or (l[0] == " " and "SYS / # / OBS TYPES" in l)
                                         for l in hdr_extra)
        ge_old = {k: v for k, v in ro.items() if k[1][0] in "GE"}
        ge_new = {k: v for k, v in rn.items() if k[1][0] in "GE"}
        rec_diff = sum(1 for k in ge_old.keys() | ge_new.keys() if ge_old.get(k) != ge_new.get(k))
        n_c = sum(1 for k in rn if k[1][0] == "C")
        tdiff = []
        for tf in ("truth_ambiguities.csv", "truth_bias.csv"):
            to = [l for l in open(f"{old}/{sta}/{tf}", encoding="utf-8") if l[:1] in "GE"]
            tn = [l for l in open(f"{new}/{sta}/{tf}", encoding="utf-8") if l[:1] in "GE"]
            if to != tn:
                tdiff.append(tf)
        ok = hdr_ok and rec_diff == 0 and not tdiff
        worst += 0 if ok else 1
        print(f"{sta}: G/E records {len(ge_old)} old, {len(ge_new)} new, {rec_diff} differ; BeiDou records {n_c}; "
              f"header lines added {len(hdr_extra)}, removed {len(hdr_missing)} ({'BeiDou type lines only' if hdr_ok else 'OTHER'}); "
              f"G/E truth rows differ in {tdiff or 'none'}: {'PASS' if ok else 'FAIL'}")
    print("ge: " + ("PASS on every station" if worst == 0 else f"FAIL on {worst} station(s)"))
    return 0 if worst == 0 else 1


def cmd_vis(new):
    lows = []
    for sta in stations_of(new):
        rows = list(open(f"{new}/{sta}/truth_visibility.csv", encoding="utf-8"))
        hdr = rows[0].strip().split(",")
        i = hdr.index("n_bds")
        isl = hdr.index("sat_list")
        vals = [int(r.split(",")[i]) for r in rows[1:] if r.strip()]
        sats = sorted({s for r in rows[1:] if r.strip() for s in r.strip().split(",")[isl].split() if s.startswith("C")})
        lows.append((min(vals), sta))
        print(f"{sta}: BeiDou per epoch min {min(vals)}, mean {sum(vals) / len(vals):.1f}, max {max(vals)}; "
              f"satellites {len(sats)} ({' '.join(sats)})")
    lows.sort()
    print(f"vis: fewest BeiDou at any epoch {lows[0][0]} ({lows[0][1]}); stations under 5: "
          + (", ".join(f"{s} ({m})" for m, s in lows if m < 5) or "none"))
    return 0 if lows[0][0] >= 5 else 1


def main():
    a = sys.argv[1:]
    if not a:
        print(__doc__)
        return 2

    def opt(k, d=None):
        return a[a.index(k) + 1] if k in a else d
    src = opt("--src", SRC)
    if a[0] == "recipe":
        return cmd_recipe() or 0
    if a[0] == "children":
        return cmd_children(a[1], src, int(opt("--seed-xor", "0"), 0)) or 0
    if a[0] == "gen":
        st = opt("--stations")
        stations = st.split(",") if st else stations_of(a[1])
        return run_static(opt("--sim-exe"), a[1], a[1], stations, int(opt("--jobs", "8")))
    if a[0] == "off":
        os.makedirs(a[1], exist_ok=True)
        return run_static(opt("--sim-exe"), a[1], src, opt("--stations").split(","), int(opt("--jobs", "3")))
    if a[0] == "same":
        return cmd_same(a[1], a[2], opt("--stations").split(","))
    if a[0] == "ge":
        return cmd_ge(a[1], a[2])
    if a[0] == "vis":
        return cmd_vis(a[1])
    print(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main())
