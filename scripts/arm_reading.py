#!/usr/bin/env python3
"""The standard reading of a network arm against its control, from the two runs' traces (no run, no build).

    py -3.14 -B scripts/arm_reading.py <arm> <control> [runs root] [--hour-origin run|ringfix] [--group-b SATS]
                                       [--cross-window M0 M1] [--no-write]
    py -3.14 -B scripts/arm_reading.py --selftest

<arm> and <control> are run folders, absolute or relative to [runs root] (default D:/GnssProcessorSupport/runs_gps).
The reading is printed and written to <arm>/reading.txt and <arm>/reading.json (not with --no-write).  Every table
names under it the file and columns it comes from.

Sections:
  1. By hour, each run: the pair's held share (G L1C/L2W), the third band's held share when present (L2W/L5x rows),
     the built-in user's 3D median, the ring fix's refusals by reason and its releases by reason.
  2. Held integers differing free of frames, arm against control, for the pair and for the third band.  In each epoch
     the links held in both runs form a graph of stations and satellites; d = n(arm) - n(control) per link (n1 and n2
     together).  A frame is a potential per node with d = a(station) + b(satellite); one frame per connected component.
     Whether a component closes does not depend on any choice ("open components" is exact).  The links named as
     witnesses do depend on the spanning tree: the count printed is the smallest found over several trees (sorted and
     seeded orders), each followed by a coordinate descent on the potentials that never adds a disagreement, so it is
     reproducible and an upper bound on the fewest links that explain the difference.  A zero is exact.
  3. The cross-group table of card HLA3: links not held between two satellite groups (group B given, group A the other
     GPS satellites), their median distance from the nearest integer by 5 minutes; and the held graph's satellite
     components.
  4. The simulator's truth audit, when the run has one: held link-epochs right and wrong by hour, and the run-end lines.
     The hours count the held links alone; the tree's links are judged in a run-end line of their own, and no integer is
     wrong only where both WRONG are 0 ("tree not judged": the run's engine, from before 2026-12-29, has no such line).

Hours count from the run's first network epoch (network_epoch_status.csv, first tow) unless --hour-origin ringfix,
which counts from the first row of network_ring_fix.csv (the origin of gates/manager_tools/frame_free_pair.py).
"""
import argparse
import collections
import json
import os
import random
import sys
import tempfile

import numpy as np
import pandas as pd

DEFAULT_ROOT = "D:/GnssProcessorSupport/runs_gps"
GROUP_B = "G01 G02 G04 G08 G10 G18 G23 G25 G26 G27 G28 G31 G32"
LAM = {"L1C": 0.190293672798, "L2W": 0.244210213425}
PAIR = ("L1C", "L2W")
N_TREES = 6
RF = "logs/network_ring_fix.csv"
EV = "logs/network_events.csv"
CL = "logs/closed_loop_trace.csv"
ES = "logs/network_epoch_status.csv"
SOL = "logs/network_solution.csv"


# ----------------------------------------------------------------------------- loading

def load_ring_fix(run):
    p = os.path.join(run, RF)
    t = pd.read_csv(p, usecols=["tow", "station", "sat", "sig1", "sig2", "ring", "state", "refused", "n_if", "n1",
                                "n2", "audit"], low_memory=False, dtype={"audit": "string", "refused": "string"})
    t["family"] = np.where((t.sig1 == PAIR[0]) & (t.sig2 == PAIR[1]), "pair",
                           np.where((t.sig1 == "L2W") & t.sig2.astype(str).str.startswith("L5"), "third", "other"))
    return t


def run_start(run, rf):
    for f in (ES, CL):
        p = os.path.join(run, f)
        if os.path.exists(p):
            v = pd.read_csv(p, usecols=["tow"], nrows=1)
            if len(v):
                return float(v.tow.iloc[0]), f + " (first tow)"
    return float(rf.tow.min()), RF + " (first tow)"


# ----------------------------------------------------------------------------- section 1: by hour

def by_hour(run, rf, t0):
    out = collections.defaultdict(dict)
    rf = rf.assign(h=((rf.tow - t0) // 3600).astype(int))
    for fam in ("pair", "third"):
        s = rf[rf.family == fam]
        if s.empty:
            continue
        g = s.groupby("h")
        share = g.state.apply(lambda x: float((x == "held").mean()))
        for h, v in share.items():
            out[h][f"{fam}_held_share"] = round(100.0 * v, 2)
            out[h][f"{fam}_rows"] = int(g.size()[h])
        ref = s[s.state == "refused"].groupby(["h", "refused"]).size()
        for (h, why), n in ref.items():
            out[h].setdefault(f"{fam}_refused", {})[str(why)] = int(n)
    p = os.path.join(run, CL)
    if os.path.exists(p):
        u = pd.read_csv(p, usecols=["tow", "pos_err_3d_m"])
        u = u[pd.to_numeric(u.pos_err_3d_m, errors="coerce").notna()]
        u["h"] = ((u.tow - t0) // 3600).astype(int)
        for h, v in u.groupby("h").pos_err_3d_m.median().items():
            out[h]["user_p50_3d_m"] = round(float(v), 4)
    p = os.path.join(run, EV)
    if os.path.exists(p):
        e = pd.read_csv(p, usecols=["tow", "tier", "event", "action"], low_memory=False)
        e = e[(e.tier == "RINGFIX") & e.event.isin(["release", "cascade_release", "sign_open"])]
        e = e.assign(h=((e.tow - t0) // 3600).astype(int),
                     why=np.where(e.event == "release", e.action.astype(str),
                                  np.where(e.event == "cascade_release", "cascade_" + e.action.astype(str), "sign")))
        for (h, why), n in e.groupby(["h", "why"]).size().items():
            out[h].setdefault("releases", {})[why] = int(n)
    return {int(h): out[h] for h in sorted(out) if h >= 0}


# ----------------------------------------------------------------------------- section 2: frame-free integers

def _components(adj):
    seen, comps = set(), []
    for start in sorted(adj):
        if start in seen:
            continue
        comp, stack = [], [start]
        seen.add(start)
        while stack:
            n = stack.pop()
            comp.append(n)
            for m, _ in adj[n]:
                if m not in seen:
                    seen.add(m)
                    stack.append(m)
        comps.append(comp)
    return comps


def _sub(x, y):
    return tuple(a - b for a, b in zip(x, y))


def _add(x, y):
    return tuple(a + b for a, b in zip(x, y))


def _frame_fit(nodes, adj, order_seed):
    """Potentials by breadth-first search from a root chosen by order_seed, then coordinate descent (mode of the
    implied values per node; a node moves only when the mode agrees with strictly more of its links)."""
    order = sorted(nodes)
    if order_seed:
        random.Random(order_seed).shuffle(order)
    root = order[0]
    pot = {root: tuple(0 for _ in adj[root][0][1])}
    q = collections.deque([root])
    while q:
        n = q.popleft()
        nb = adj[n] if not order_seed else random.Random(order_seed + hash_key(n)).sample(adj[n], len(adj[n]))
        for m, x in nb:
            if m not in pot:
                pot[m] = _sub(x, pot[n])
                q.append(m)
    for _ in range(20):
        moved = False
        for n in order:
            c = collections.Counter(_sub(x, pot[m]) for m, x in adj[n])
            best, nb = c.most_common(1)[0]
            if best != pot[n] and nb > c.get(pot[n], 0):
                pot[n] = best
                moved = True
        if not moved:
            break
    return pot


def hash_key(n):
    """A stable integer of a node (Python's str hash changes per process)."""
    return sum((i + 1) * ord(ch) for i, ch in enumerate(n[0] + n[1])) % 100003


def frame_free(d):
    """d: {(station, sat): tuple of int differences}.  Returns (open components, link-epochs in open components,
    witnesses as (link, residual after the frame)): exact for the first two, the smallest witness set found over
    N_TREES trees for the third."""
    adj = collections.defaultdict(list)
    for (st, sv), x in sorted(d.items()):
        adj[("s", st)].append((("v", sv), x))
        adj[("v", sv)].append((("s", st), x))
    n_open, in_open, witnesses = 0, 0, []
    for comp in _components(adj):
        links = [(n[1], m[1]) for n in comp if n[0] == "s" for m, _ in adj[n]]
        best = None
        for k in range(N_TREES):
            pot = _frame_fit(comp, adj, k)
            w = [(lk, _sub(d[lk], _add(pot[("s", lk[0])], pot[("v", lk[1])]))) for lk in links]
            w = [x for x in w if any(x[1])]
            if best is None or len(w) < len(best):
                best = w
            if not best:
                break
        if best:
            n_open += 1
            in_open += len(links)
            witnesses += best
    return n_open, in_open, witnesses


def held_map(rf, fam):
    s = rf[(rf.family == fam) & (rf.state == "held")]
    s = s[pd.to_numeric(s.n1, errors="coerce").notna() & pd.to_numeric(s.n2, errors="coerce").notna()]
    key_sat = s.sat if fam == "pair" else s.sat + ":" + s.sig2.astype(str)
    out = collections.defaultdict(dict)
    for tow, st, sv, n1, n2 in zip(s.tow, s.station, key_sat, s.n1.astype(float), s.n2.astype(float)):
        out[float(tow)][(st, sv)] = (int(n1), int(n2))
    return out


def compare_integers(ha, hb, t0):
    hours = collections.defaultdict(lambda: collections.Counter())
    wit = collections.defaultdict(list)
    for tow in sorted(set(ha) & set(hb)):
        common = set(ha[tow]) & set(hb[tow])
        if not common:
            continue
        h = int((tow - t0) // 3600)
        d = {k: _sub(ha[tow][k], hb[tow][k]) for k in common}
        n_open, in_open, w = frame_free(d)
        c = hours[h]
        c["common"] += len(common)
        c["raw_differ"] += sum(1 for x in d.values() if any(x))
        c["open_components"] += n_open
        c["in_open_components"] += in_open
        c["witnesses"] += len(w)
        c["epochs_open"] += bool(n_open)
        for k, resid in w:
            wit[k].append((tow, resid))
    return {int(h): dict(hours[h]) for h in sorted(hours)}, wit


def episodes(wit, t0, step):
    eps = []
    for k, v in wit.items():
        v.sort()
        cur = [v[0]]
        for e in v[1:]:
            if e[0] - cur[-1][0] > 1.5 * step:
                eps.append((k, cur))
                cur = []
            cur.append(e)
        eps.append((k, cur))
    eps.sort(key=lambda kv: (kv[1][0][0], kv[0]))
    return [{"station": k[0], "sat": k[1], "from_min": round((v[0][0] - t0) / 60.0, 1),
             "to_min": round((v[-1][0] - t0) / 60.0, 1), "epochs": len(v),
             "residual_mode": list(collections.Counter(x[1] for x in v).most_common(1)[0][0])} for k, v in eps]


# ----------------------------------------------------------------------------- section 3: cross-group table

def cross_group(run, rf, t0, group_b, m0, m1):
    s = rf[(rf.family == "pair") & rf.sat.str.startswith("G") & rf.tow.between(t0 + m0 * 60, t0 + m1 * 60 - 1e-6)]
    s = s.assign(inB=s.sat.isin(group_b))
    held = s[s.state == "held"]
    grp = held.groupby(["tow", "station"]).inB.agg(["all", "any"])
    grp["g"] = np.where(grp["all"], "B", np.where(~grp["any"], "A", "both"))
    s = s.join(grp["g"], on=["tow", "station"])
    nh = s[(s.state != "held") & s.g.isin(["A", "B"])].copy()
    nh["cross"] = (nh.g == "B") != nh.inB
    nh["d"] = nh.n_if - np.round(nh.n_if)
    nh["bin"] = ((nh.tow - t0) // 300 * 5).astype(int)
    n_ep = s.groupby(((s.tow - t0) // 300 * 5).astype(int)).tow.nunique()
    pbrel = None
    p = os.path.join(run, SOL)
    if os.path.exists(p):
        pb = pd.read_csv(p, usecols=["tow", "sat", "kind", "signal", "value_m"], low_memory=False)
        pb = pb[(pb.kind == "PB") & pb.signal.isin(list(LAM)) & pb.sat.astype(str).str.startswith("G")
                & pb.tow.between(t0 + m0 * 60, t0 + m1 * 60)].copy()
        if not pb.empty:
            pb["cyc"] = pb.value_m / pb.signal.map(LAM)
            pb["inB"] = pb.sat.isin(group_b)
            rel = pb.groupby(["tow", "signal", "inB"]).cyc.mean().unstack("inB")
            if True in rel.columns and False in rel.columns:
                rel = (rel[True] - rel[False]).unstack("signal")
                pbrel = rel - rel.iloc[0]
    comps = held_components(held, t0)
    rows = []
    for b in range(m0, m1, 5):
        c = nh[(nh.bin == b) & nh.cross]
        w = nh[(nh.bin == b) & ~nh.cross]
        ne = int(n_ep.get(b, 0)) or 1
        r = {"minute": b, "cross_per_epoch": round(len(c) / ne, 1),
             "cross_median_d": round(float(c.d.median()), 3) if len(c) else None,
             "cross_median_abs_d": round(float(c.d.abs().median()), 3) if len(c) else None,
             "within_median_abs_d": round(float(w.d.abs().median()), 3) if len(w) else None,
             "held_components": comps.get(b)}
        tw = t0 + b * 60
        if pbrel is not None and tw in pbrel.index:
            r["pb_BminusA_change_L1C"] = round(float(pbrel.loc[tw].get("L1C", np.nan)), 3)
            r["pb_BminusA_change_L2W"] = round(float(pbrel.loc[tw].get("L2W", np.nan)), 3)
        rows.append(r)
    return rows


def held_components(held, t0):
    out = {}
    for tow, h in held.groupby("tow"):
        m = (tow - t0) / 60.0
        if abs(m - round(m / 5) * 5) > 1e-6:
            continue
        par = {}

        def f(x):
            while par.setdefault(x, x) != x:
                par[x] = par[par[x]]
                x = par[x]
            return x
        for st, sv in zip(h.station, h.sat):
            par[f("S" + st)] = f(sv)
        out[int(round(m))] = len(set(f(v) for v in set(h.sat)))
    return out


# ----------------------------------------------------------------------------- section 4: truth audit

def truth(run, rf, t0):
    a = rf[rf.state == "held"].audit.astype("string").str.lower()
    right = a == "right"
    wrong = a.str.startswith("wrong").fillna(False)
    if not (right.any() or wrong.any()):
        return None
    held = rf[rf.state == "held"].assign(h=lambda x: ((x.tow - t0) // 3600).astype(int), right=right.values,
                                         wrong=wrong.values)
    hours = {}
    for (h, fam), g in held.groupby(["h", "family"]):
        hours.setdefault(int(h), {})[fam] = {"right": int(g.right.sum()), "wrong": int(g.wrong.sum()),
                                             "no_truth": int((~g.right & ~g.wrong).sum())}
    lines = []
    p = os.path.join(run, "stdout.txt")
    if os.path.exists(p):
        with open(p, encoding="utf-8", errors="replace") as fh:
            for ln in fh:
                if "Network (ring fix" in ln and ("Truth:" in ln or "truth audit" in ln):
                    lines.append(ln.split("] ", 3)[-1].strip())
    return {"hours": hours, "run_end": lines}


# ----------------------------------------------------------------------------- the reading

def read_run(run, origin, group_b, m0, m1):
    rf = load_ring_fix(run)
    t0, t0_src = run_start(run, rf)
    if origin == "ringfix":
        t0, t0_src = float(rf.tow.min()), RF + " (first tow)"
    return rf, t0, {"path": run, "t0": t0, "t0_source": t0_src,
                    "hours": by_hour(run, rf, t0),
                    "cross_group": cross_group(run, rf, t0, group_b, m0, m1),
                    "truth": truth(run, rf, t0)}


def reading(arm, control, origin="run", group_b=GROUP_B, m0=30, m1=120):
    gb = set(group_b.split())
    rfa, t0, ra = read_run(arm, origin, gb, m0, m1)
    rfc, _, rc = read_run(control, origin, gb, m0, m1)
    step = float(np.median(np.diff(np.unique(rfa.tow)))) if rfa.tow.nunique() > 1 else 30.0
    ints = {}
    for fam in ("pair", "third"):
        ha, hc = held_map(rfa, fam), held_map(rfc, fam)
        if not ha or not hc:
            continue
        hours, wit = compare_integers(ha, hc, t0)
        ints[fam] = {"hours": hours, "episodes": episodes(wit, t0, step), "distinct_links": len(wit)}
    return {"arm": ra, "control": rc, "integers": ints, "hour_origin": origin, "group_b": sorted(gb),
            "cross_window_min": [m0, m1], "witness_trees": N_TREES}


# ----------------------------------------------------------------------------- text

def fmt(v, nd=2):
    if v is None or (isinstance(v, float) and np.isnan(v)):
        return "-"
    return f"{v:.{nd}f}" if isinstance(v, float) else str(v)


def text(R):
    L = []
    a, c = R["arm"], R["control"]
    L.append(f"arm     {a['path']}")
    L.append(f"control {c['path']}")
    L.append(f"hours from t0 = {a['t0']:.1f} (arm), {c['t0']:.1f} (control); origin: {a['t0_source']}")
    hs = sorted(set(a["hours"]) | set(c["hours"]))
    L.append("\n1. By hour (hour 1 = the first hour from t0)")
    L.append("hour            " + "".join(f"{h + 1:>10d}" for h in hs))

    def row(label, key, nd=2, src=None):
        for nm, r in (("arm", a), ("ctl", c)):
            L.append(f"{label + ' ' + nm:<16s}" + "".join(f"{fmt(r['hours'].get(h, {}).get(key), nd):>10s}" for h in hs))
        dv = [(a["hours"].get(h, {}).get(key), c["hours"].get(h, {}).get(key)) for h in hs]
        L.append(f"{label + ' d':<16s}" + "".join(f"{fmt(x - y if x is not None and y is not None else None, nd):>10s}"
                                                 for x, y in dv))
        if src:
            L.append(f"   source: {src}")
    row("pair held %", "pair_held_share", 2,
        f"{RF}: rows sig1=L1C sig2=L2W, share with state=held, by hour of tow")
    if any("third_held_share" in v for r in (a, c) for v in r["hours"].values()):
        row("3rd held %", "third_held_share", 2,
            f"{RF}: rows sig1=L2W sig2=L5*, share with state=held, by hour of tow")
    row("user 3D p50 m", "user_p50_3d_m", 4, f"{CL}: median of pos_err_3d_m by hour of tow")
    for fam, nm in (("pair", "pair"), ("third", "3rd")):
        key = f"{fam}_refused"
        whys = sorted({w for r in (a, c) for v in r["hours"].values() for w in v.get(key, {})})
        if not whys:
            continue
        L.append(f"refusals, {nm} (link-epochs)   source: {RF}: column refused where state=refused, "
                 f"{'sig1=L1C sig2=L2W' if fam == 'pair' else 'sig1=L2W sig2=L5*'}")
        for w in whys:
            for tag, r in (("arm", a), ("ctl", c)):
                L.append(f"  {w[:9] + ' ' + tag:<14s}" + "".join(f"{r['hours'].get(h, {}).get(key, {}).get(w, 0):>10d}"
                                                               for h in hs))
    whys = sorted({w for r in (a, c) for v in r["hours"].values() for w in v.get("releases", {})})
    L.append(f"releases (events)   source: {EV}: tier=RINGFIX, event release (by action), cascade_release "
             f"(cascade_<action>), sign_open (sign)")
    for w in whys:
        for tag, r in (("arm", a), ("ctl", c)):
            L.append(f"  {w[:12] + ' ' + tag:<14s}" + "".join(f"{r['hours'].get(h, {}).get('releases', {}).get(w, 0):>10d}"
                                                           for h in hs))
    if not whys:
        L.append("  none in either run")

    L.append("\n2. Held integers differing free of frames, arm against control")
    if not R["integers"]:
        L.append("  no family held in both runs")
    for fam, I in R["integers"].items():
        nm = "pair G L1C/L2W (n1, n2)" if fam == "pair" else "third band L2W/L5x (n_L2W, n_L5), satellite node sat:L5x"
        L.append(f"{nm}")
        L.append(f"  {'hour':>4s} {'common held':>12s} {'differ raw':>11s} {'open comps':>11s} {'in open':>9s} "
                 f"{'witnesses':>10s} {'epochs open':>12s}")
        for h, v in sorted(I["hours"].items()):
            L.append(f"  {h + 1:4d} {v.get('common', 0):12d} {v.get('raw_differ', 0):11d} {v.get('open_components', 0):11d} "
                     f"{v.get('in_open_components', 0):9d} {v.get('witnesses', 0):10d} {v.get('epochs_open', 0):12d}")
        L.append(f"  source: {RF} of both runs: station, sat, n1, n2 where state=held and "
                 f"{'sig1=L1C sig2=L2W' if fam == 'pair' else 'sig1=L2W sig2=L5*'}, per tow held in both")
        L.append("  open comps and in open: exact.  witnesses: one link per open cycle, the fewest found over "
                 f"{R['witness_trees']} trees with descent (an upper bound; zero exact).")
        if I["episodes"]:
            L.append(f"  {I['distinct_links']} witness links; episodes (minute from t0, epochs, mode of (dn1, dn2) after the frame):")
            for e in I["episodes"][:60]:
                L.append(f"    {e['station']} {e['sat']}  {e['from_min']:7.1f} to {e['to_min']:7.1f} min  "
                         f"{e['epochs']:4d}  {tuple(e['residual_mode'])}")
            if len(I["episodes"]) > 60:
                L.append(f"    ... {len(I['episodes']) - 60} more in reading.json")

    m0, m1 = R["cross_window_min"]
    L.append(f"\n3. Cross-group table (card HLA3), minutes {m0} to {m1} from t0")
    L.append(f"  group B: {' '.join(R['group_b'])}; group A: the other GPS satellites.  A station is in a group in an "
             "epoch when every satellite it holds is in it; a cross-group link is a link not held from a station of one "
             "group to a satellite of the other.  |d| = |n_if - round(n_if)|.")
    for nm, r in (("arm", a), ("control", c)):
        L.append(f"  {nm}: minute: cross links/epoch, median d, median |d| ; within median |d| ; held components ; "
                 "PB B-A change L1C/L2W cycles")
        for x in r["cross_group"]:
            pb = (f" ; PB {x['pb_BminusA_change_L1C']:+.3f}/{x['pb_BminusA_change_L2W']:+.3f}"
                  if "pb_BminusA_change_L1C" in x else "")
            md = f"{x['cross_median_d']:+.2f}" if x["cross_median_d"] is not None else "-"
            L.append(f"    {x['minute']:4d}: {x['cross_per_epoch']:6.1f} {md:>6s} {fmt(x['cross_median_abs_d']):>5s} ; "
                     f"{fmt(x['within_median_abs_d'])} ; {fmt(x['held_components'])}{pb}")
    L.append(f"  source: {RF}: tow, station, sat, state, n_if (sig1=L1C sig2=L2W, GPS); held components: the held links "
             f"as a station-satellite graph at each 5-minute mark; PB: {SOL}: kind=PB, signal L1C/L2W, value_m / "
             "wavelength, group B mean minus group A mean, change from the window's first epoch")

    L.append("\n4. Truth audit")
    for nm, r in (("arm", a), ("control", c)):
        T = r["truth"]
        if T is None:
            L.append(f"  {nm}: no truth in this run (no held row audited right or wrong)")
            continue
        L.append(f"  {nm}: hour: family right/wrong/no truth, the held links alone"
                 + ("" if any("the tree's links" in ln for ln in T["run_end"]) else "; tree not judged"))
        for h, v in sorted(T["hours"].items()):
            L.append(f"    {h + 1:3d}: " + "; ".join(f"{fam} {x['right']}/{x['wrong']}/{x['no_truth']}"
                                                 for fam, x in sorted(v.items())))
        for ln in T["run_end"]:
            L.append(f"    | {ln[:400]}")
    L.append(f"  source: {RF}: column audit where state=held (right; wrong, WRONG or 'wrong (..)'; anything else = no "
             "truth); stdout.txt: the ring fix's run-end truth lines")
    return "\n".join(L) + "\n"


# ----------------------------------------------------------------------------- self test

def selftest():
    """Two synthetic runs: the control's held integers, and the arm = control + a station and satellite frame per
    epoch + one planted +1 cycle on one link at epochs 3 to 7.  Expected: 0 witnesses outside those epochs and exactly
    one, the planted link, inside them."""
    rng = random.Random(7)
    stations = [f"ST{i:02d}00XXX" for i in range(8)]
    sats = [f"G{i:02d}" for i in range(1, 11)]
    n = {(s, v): (rng.randint(-200, 200), rng.randint(-200, 200)) for s in stations for v in sats}
    planted = (stations[3], sats[4])
    with tempfile.TemporaryDirectory() as tmp:
        for name in ("arm", "control"):
            os.makedirs(os.path.join(tmp, name, "logs"))
        rows = {"arm": [], "control": []}
        for e in range(10):
            tow = 172800.0 + 30 * e
            fa = {s: (rng.randint(-5, 5), rng.randint(-5, 5)) for s in stations}
            fb = {v: (rng.randint(-5, 5), rng.randint(-5, 5)) for v in sats}
            for s in stations:
                for v in sats:
                    if rng.random() < 0.25 and (s, v) != planted:
                        continue
                    n1, n2 = n[(s, v)]
                    rows["control"].append((tow, s, v, n1, n2))
                    m1, m2 = n1 + fa[s][0] + fb[v][0], n2 + fa[s][1] + fb[v][1]
                    if (s, v) == planted and 3 <= e <= 7:
                        m1 += 1
                    rows["arm"].append((tow, s, v, m1, m2))
        for name, rr in rows.items():
            with open(os.path.join(tmp, name, RF), "w") as fh:
                fh.write("week,tow,station,sat,sig1,sig2,ring,candidate,state,refused,f1,f2,n_if,sigma_if,frac_if,wl,"
                         "frac_wl,n1,n2,lat1,lat2,resid_if_m,streak,audit\n")
                for tow, s, v, n1, n2 in rr:
                    fh.write(f"2420,{tow:.3f},{s},{v},L1C,L2W,1,1,held,,0,0,{n1}.0,0.01,0.0,0,0,{n1},{n2},,,,0,\n")
        R = reading(os.path.join(tmp, "arm"), os.path.join(tmp, "control"))
        I = R["integers"]["pair"]
        ok = (I["hours"][0]["witnesses"] == 5 and I["hours"][0]["epochs_open"] == 5 and I["distinct_links"] == 1
              and I["episodes"][0]["station"] == planted[0] and I["episodes"][0]["sat"] == planted[1]
              and I["episodes"][0]["epochs"] == 5 and tuple(I["episodes"][0]["residual_mode"]) in ((1, 0), (-1, 0)))
        print(text(R))
        print("selftest", "PASSED" if ok else "FAILED", f"(witnesses {I['hours'][0]['witnesses']}, "
              f"links {I['distinct_links']}, episodes {I['episodes']})")
        return 0 if ok else 1


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("arm", nargs="?")
    ap.add_argument("control", nargs="?")
    ap.add_argument("root", nargs="?", default=DEFAULT_ROOT)
    ap.add_argument("--hour-origin", choices=("run", "ringfix"), default="run")
    ap.add_argument("--group-b", default=GROUP_B)
    ap.add_argument("--cross-window", nargs=2, type=int, default=(30, 120), metavar=("M0", "M1"))
    ap.add_argument("--no-write", action="store_true")
    ap.add_argument("--selftest", action="store_true")
    a = ap.parse_args()
    if a.selftest:
        return selftest()
    if not a.arm or not a.control:
        ap.error("arm and control are required")
    arm = a.arm if os.path.isabs(a.arm) else os.path.join(a.root, a.arm)
    ctl = a.control if os.path.isabs(a.control) else os.path.join(a.root, a.control)
    R = reading(arm, ctl, a.hour_origin, a.group_b, *a.cross_window)
    txt = text(R)
    sys.stdout.write(txt)
    if not a.no_write:
        with open(os.path.join(arm, "reading.txt"), "w", encoding="utf-8") as fh:
            fh.write(txt)
        with open(os.path.join(arm, "reading.json"), "w", encoding="utf-8") as fh:
            json.dump(R, fh, indent=1, default=str)
        print(f"written: {os.path.join(arm, 'reading.txt')}, reading.json")
    return 0


if __name__ == "__main__":
    sys.exit(main())
