#!/usr/bin/env python3
"""The whole turns of wind-up between the simulator's integer and the producer's, for every grader of integers.

The simulator counts a link's phase with the wind-up accumulated since the satellite's rise at its own mask.  The producer
(estimation.accumulate_phase_windup) starts its count at the arc's first epoch with the wrapped value.  So the producer's
integer is the simulator's plus k, the whole turns the simulator had counted by then: the same k on both bands, another
for every arc.  A grader that takes truth_ambiguities.csv alone calls such a link wrong although it is right.

  turns = arc_turns(fixture, run)          a function (station, satellite, tow) -> k
  n_arc(n_int, slips, turns, sta, sat, sig, tow)      simnet_amb_integer.n_at plus k; None where n_at is None

k is added where a difference is formed, never inside simnet_amb_integer.n_at or load_truth: seven graders add it to what
those return, and it would count twice.  arc_turns gives 0 everywhere, and says so once, for a run that does not accumulate
the wind-up (arm.json), without the trace the arcs are read from, or on a fixture without truth_windup.csv.

Not for a producer whose ambiguities are pinned to the fixture's file (network.oracle_pin): the pin writes the file's
integer, without the turns (scripts/ev_oracle_pin_grade.py).

Self-test: python scripts/simnet_windup_turns.py
"""
import collections
import csv
import io
import json
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from simnet_amb_integer import n_at  # noqa: E402

ARC_TRACE_REL = os.path.join("logs", "network_slip_raw.csv")

# The producer's wind-up accumulator continuity horizon (GnssCorrections: a gap longer than this
# restarts the accumulator at the wrapped value, which is a new branch).
WINDUP_HORIZON_S = 300.0


def round_half_up(x):
    """Nearest integer, halves away from the producer's wrap: wrap(x) = x - k lies in [-0.5, 0.5)."""
    return int(math.floor(x + 0.5))


def load_windup_branches(fixture, run, stations, horizon_s=WINDUP_HORIZON_S):
    """Per (station, satellite): a sorted list of (arc_start_tow, arc_end_tow, k), where k is the
    integer the producer's integer differs from the simulator's by on that arc (both bands).

    Arc starts are the producer's: the first epoch each (station, satellite) has a modelled phase
    pair in network_slip_raw.csv, a new arc after a gap > horizon_s.  k = round(wu_sim(start)), the
    simulator's accumulated wind-up at that epoch.  Returns (branches, info)."""
    path = os.path.join(run, ARC_TRACE_REL)
    if not os.path.isfile(path):
        raise SystemExit("missing " + path + " (the producer's slip trace, or pass "
                         "--no-windup-branch)")
    seen = collections.defaultdict(set)          # (sta, sat) -> {tow}
    with io.open(path, newline="", encoding="utf-8", errors="replace") as f:
        rd = csv.reader(l for l in f if not l.startswith("#"))
        hdr = next(rd)
        i_tow, i_sta, i_sat = hdr.index("tow"), hdr.index("station"), hdr.index("sat")
        for row in rd:
            seen[(row[i_sta], row[i_sat])].add(float(row[i_tow]))

    wu = {}                                      # (sta, sat) -> {tow: windup_cycles}
    for sta in stations:
        p = os.path.join(fixture, sta, "truth_windup.csv")
        if not os.path.isfile(p):
            continue
        with open(p, newline="") as f:
            for row in csv.DictReader(f):
                wu.setdefault((sta, row["satellite"]), {})[float(row["tow_s"])] = \
                    float(row["windup_cycles"])

    branches = {}
    info = {"arcs": 0, "arcs_shifted": 0, "arcs_no_truth": 0, "shifted": []}
    for key, tows in seen.items():
        ts = sorted(tows)
        starts = [0] + [i for i in range(1, len(ts)) if ts[i] - ts[i - 1] > horizon_s]
        ends = [i - 1 for i in starts[1:]] + [len(ts) - 1]
        arcs = []
        for a, b in zip(starts, ends):
            info["arcs"] += 1
            w0 = wu.get(key, {}).get(ts[a])
            if w0 is None:
                info["arcs_no_truth"] += 1
                k = 0
            else:
                k = round_half_up(w0)
            if k != 0:
                info["arcs_shifted"] += 1
                info["shifted"].append({"sta": key[0], "sat": key[1], "start_tow": ts[a],
                                        "end_tow": ts[b], "wu_sim_start": w0, "k": k})
            arcs.append((ts[a], ts[b], k))
        branches[key] = arcs
    return branches, info


def branch_at(branches, sta, sat, tow):
    """k of the arc holding `tow` (the latest arc started at or before it); 0 if none."""
    k = 0
    for t0, _t1, kk in branches.get((sta, sat), ()):
        if t0 <= tow:
            k = kk
        else:
            break
    return k


def arc_turns(fixture, run, out=sys.stderr):
    """(station, satellite, tow) -> the whole turns k of the arc that holds tow (the head of this file)."""
    def none(why):
        print("whole turns of wind-up: none added (" + why + ")", file=out)
        return lambda sta, sat, tow: 0

    arm = os.path.join(run, "arm.json")
    if os.path.isfile(arm):
        with open(arm, encoding="utf-8") as f:
            if not (json.load(f).get("estimation") or {}).get("accumulate_phase_windup"):
                return none("the run does not accumulate it")
    stations = [d for d in os.listdir(fixture) if os.path.isfile(os.path.join(fixture, d, "truth_windup.csv"))]
    if not stations:
        return none("the fixture has no truth_windup.csv")
    if not os.path.isfile(os.path.join(run, ARC_TRACE_REL)):
        return none("the run has no " + os.path.basename(ARC_TRACE_REL) + ": RIGHT INTEGERS CAN BE CALLED WRONG")
    branches, info = load_windup_branches(fixture, run, stations)
    print("whole turns of wind-up: {arcs_shifted} of {arcs} arcs carry some, {arcs_no_truth} without a truth row".format(**info), file=out)
    return lambda sta, sat, tow: branch_at(branches, sta, sat, tow)


def n_arc(n_int, slips, turns, sta, sat, sig, tow):
    """The integer the producer's ambiguity of this link has to be at tow; None without a truth row."""
    n = n_at(n_int, slips, sta, sat, sig, tow)
    return None if n is None else n + turns(sta, sat, tow)


def selftest():
    """One link: up at 0 s with 1.7 turns counted by the simulator, away for 600 s, back with -0.6.  Its integer is the
    file's plus 2, then plus -1; a satellite whose wind-up stays under half a turn keeps the file's."""
    import tempfile
    td = tempfile.mkdtemp(prefix="turns_")
    fx, run = os.path.join(td, "fixture"), os.path.join(td, "run")
    os.makedirs(os.path.join(fx, "SAAA"))
    os.makedirs(os.path.join(run, "logs"))
    at = [30.0 * k for k in range(10)] + [900.0 + 30.0 * k for k in range(10)]
    with open(os.path.join(fx, "SAAA", "truth_windup.csv"), "w") as f:
        f.write("week,tow_s,satellite,windup_cycles\n")
        for x in at:
            f.write(f"2313,{x:.3f},G02,{1.7 if x < 600 else -0.6}\n2313,{x:.3f},G03,0.4\n")
    with open(os.path.join(run, ARC_TRACE_REL), "w") as f:
        f.write("week,tow,station,sat\n" + "".join(f"2313,{x:.3f},SAAA,{s}\n" for x in at for s in ("G02", "G03")))
    arm = lambda on: open(os.path.join(run, "arm.json"), "w").write(json.dumps({"estimation": {"accumulate_phase_windup": on}}))
    n_int = {("SAAA", "G02", "L1C"): 100, ("SAAA", "G03", "L1C"): 50}
    ok = True

    def check(what, got, want):
        nonlocal ok
        ok &= got == want
        print(f"  {'PASS' if got == want else 'FAIL'} {what}: {got}, expected {want}")

    arm(True)
    turns = arc_turns(fx, run)
    check("first arc", n_arc(n_int, {}, turns, "SAAA", "G02", "L1C", 150.0), 102)
    check("second arc", n_arc(n_int, {}, turns, "SAAA", "G02", "L1C", 930.0), 99)
    check("under half a turn", n_arc(n_int, {}, turns, "SAAA", "G03", "L1C", 930.0), 50)
    check("no truth row", n_arc(n_int, {}, turns, "SAAA", "G04", "L1C", 30.0), None)
    arm(False)
    check("a run that does not accumulate", n_arc(n_int, {}, arc_turns(fx, run), "SAAA", "G02", "L1C", 150.0), 100)
    print("selftest", "PASS" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(selftest())
