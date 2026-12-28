#!/usr/bin/env python3
"""Rapid one-change arms for the two-bed (sim / field) bisection loop.

A fault that shows on one bed and not on the other is isolated by a series of short
arms that each change one thing: on the field bed an ingredient is subtracted
(observation types stripped for a station or satellite subset, a station dropped, a
knob flipped), on the sim bed an ingredient is added (a bias, a relabel, a slip
process, a drift).  This tool turns a one-line spec into a runnable arm, runs a batch
in parallel, and prints one scorecard.

  make   --base <arm.json> --tag <name> [--hours H] [--set key.path=value ...]
         [--drop-station NAME ...] [--add-station NAME RINEX X Y Z ...]
         [--rinex "OP;key=val;..." ...] [--allow-unread KEY ...] [--roster <roster.json>]
         [--threads N] [--allow-early-sim-start] [--allow-base-departure] [--overlay <overlay.json> ...]
  run   --tags a b c [--jobs 4] [--exe <gnss_processor exe>]      (Release exe only)
  score  <tag or run_dir> ... [--pf]
  draws  --op "OP;..." [--op ...] --ids G01,G02,...                (the constants a bias op draws)
  selftest

`make` and the run window (2026-11-23, the author's "Yes, do it" on the simulator's start): both
thread keys (processing.eigen_threads, network.parallel_max_threads) take 4 unless --set names them
or --threads states another count, so a run copy shares the gate and the reference files keep the
engine's own count (the outputs do not depend on it).  A simulator network arm (every station named
...SIM) whose network.start_offset_hours is below 0.5 starts inside the fixture's first 30 minutes.
On a set made before 2026-12-27 the satellite positions there are extrapolated off the orbit table,
and the arm is refused unless --allow-early-sim-start says it is meant.  A set whose own recipe reads
the days before and after and dates the files exactly (simnet60_field_24h, card SFB) starts clean.  A replay arm (network.closed_loop.replay_products_path set) made
from a network run's arm or a reference file takes network.start_offset_hours 0 unless --set names
it: the run's products begin at its own start and the replay driver applies the offset again from
the products' first epoch, so an inherited offset would skip it twice; a replay made from a replay
keeps its offset (the user's own join).  rapid.json records each (threads_default,
start_offset_cleared_for_replay, allow_early_sim_start).

`make` and the replay base (2026-12-03, the managing session's order after 24 simulator user arms replayed a network
made before card DHH's fix was armed): a replay arm's base network run (the folder of
network.closed_loop.replay_products_path) is compared, through its recorded arm.json, with the current reference file
of its lineage (bed and active systems, GOLDEN_OF_LINEAGE) on the ledger-armed keys of the network and processing
sections (verdict RECOMMEND_ON, RECOMMEND_SCOPED or ARMED, a reference value other than the ledger default; the
built-in user's closed-loop keys, the keys of identical output (threads, network.parallel_*), the duration and the
start are not compared).  A base that lacks such a key or holds another value is refused with the keys printed, and so
is a base without a recorded config or of no known lineage, unless --allow-base-departure says it is meant.  rapid.json
records `replay_base` (the run, the reference file, the departures, whether allowed).

`make --roster` replaces `network.stations[].position_ecef` by the `positions` map of a roster
file (scripts/roster_from_sinex.py writes one): a name to [x, y, z] marker coordinate, one entry
per station to replace.  Every name must be a station of the arm (or one named by --drop-station),
and a coordinate more than 1 km from the arm's own is refused.  Stations the file does not name,
the closed-loop consumer and everything else stay as the base has them; rapid.json records the
file, its sha256, the stations replaced and the largest shift.

`make --add-station NAME RINEX X Y Z` appends a station to the roster with the three keys a roster
entry holds (name, rinex_path, position_ecef: the marker coordinate in metres).  It runs after
--drop-station and before --roster and the RINEX ops, so a roster file or an op can name the
station.  The name must not already be a station of the arm (--drop-station it first to replace
it), the RINEX file must exist and the coordinate must lie near the Earth's surface; rapid.json
records the stations added.

`make --overlay FILE.json` applies the `keys` map of an overlay file (a dotted key to its value) as
--set entries placed before the caller's own --set, so a --set naming the same key wins.  The keys go
through the same loader check.  rapid.json records each overlay file with its sha256.  The one overlay
so far is config/overlays/lean_dev.json, the lean development profile (diagnosis-only observers and
traces off, products identical): for short development checks, never for a row.

`make` refuses a --set key that the config loader does not read (scripts/loader_keys.py):
the loader ignores an unknown key without a word, so such an arm would run as its base and
the comparison would measure nothing.  The check finds a key the loader spells whole, in
pieces, through a prefix constant, as a class of the process-noise table or as a logger name.
A key the loader reads by a route it cannot see is let through by naming it with
--allow-unread KEY; the arm record (rapid.json) then lists the key under `allow_unread`.

RINEX ops (GPS by default, `sys=` to change).  Common selectors:
  stations = all | A,B,C | family:Q | family:X | every:N | first:N     (default all)
  sats     = all | G03,G06 | IIF | III | L5 | NOL5                      (default all)
  consumer = 1 to apply the op to the closed-loop consumer's file too   (default 0)
  types    = comma list of 3-char patterns, `?` is a wildcard (C5? L5? ?5?)
Ops:
  strip;types=?5?                     remove the types (header too when sats=all)
  strip;types=???;sats=G30;tow_from=277200[;tow_to=278700]
                                      a strip restricted to a time window (GPS seconds of week,
                                      inclusive; either bound may be omitted).  The epoch's TOW is
                                      read from the `> yyyy mm dd hh mm ss` header (the files are in
                                      GPS time; the day of week comes from the date, with no
                                      leap-second arithmetic).  A windowed strip does not edit the
                                      header type list, even with sats=all, because the types exist
                                      outside the window; it blanks the selected fields of the
                                      records whose epoch falls inside it.  A subtraction in a time
                                      window is the field bed's equivalent of an injected event
                                      (card EV7).
  relabel;from=?5Q;to=?5X             rename observation types in the header
  bias;types=C5?;per=station|sat;sigma=3.0;seed=1      constant, metres (N(0, sigma))
  slip;types=L5?;rate=1.0;max=5;seed=1                 integer-cycle steps, rate per arc-hour
  drift;types=L5?;amp_m=0.03;period_s=5400;per=station|sat|los;seed=1   sinusoid, metres
  dropslip;types=L1?,L2?,C2?;rate=0.15;len=3;max=300;seed=1
                                      a loss of lock: the listed types are blanked for `len` epochs
                                      (rate per arc-hour) and every listed phase type returns with
                                      its own integer-cycle step, while the other types track through
  primaryonly;bands=12                remove every observation type of `bands` whose tracking
                                      attribute is not the station's primary one (first phase
                                      type of the band in the priority list that the file has),
                                      so that no fallback signal exists; epochs are kept
  holes;bands=12;window=20;where=all  delete a satellite's whole record at an epoch where the
                                      primary phase of one of `bands` is missing inside an arc
                                      (a good epoch within `window` epochs), so that a
                                      phase-only dropout becomes a full tracking gap;
                                      where=mid keeps only epochs with a good epoch on both
                                      sides, where=edge only those with one on a single side;
                                      where=causal;keep=N deletes a partial epoch that comes
                                      before the satellite's first good epoch or more than N
                                      epochs after its last good one (a rule a filter can run)
  ecc;stations=A,B;h=2.0[;e=0.0][;n=0.0]
                                      give the selected stations an antenna eccentricity (card
                                      UPO).  The vector is written into the `ANTENNA: DELTA
                                      H/E/N` record of each station's RINEX copy (the record is
                                      inserted before END OF HEADER when the file has none), and
                                      the station's `position_ecef` in the arm's config is moved
                                      by minus the same vector along the local up / east / north
                                      at the configured coordinate.  The true antenna therefore
                                      stays where the simulator put it and the configured
                                      coordinate becomes a monument coordinate, which the sim bed
                                      otherwise lacks (every sim station has a 0/0/0 eccentricity).
                                      `network.station_marker_to_arp` reduces it back: with the
                                      knob on, the arm is expected to reproduce the baseline
                                      without eccentricity, and with it off, to show the offset.
                                      Repeatable: one op per (h, e, n) group of stations.
  clone;from=C1C;to=C1W;noise=0.3;seed=7
                                      add an observation type `to` as a copy of `from` plus
                                      white noise N(0, noise) metres drawn per (seed, station,
                                      satellite, epoch).  The type is appended to the header
                                      (count and continuation lines rebuilt), a blank source
                                      field stays blank, and the LLI / signal-strength digits
                                      are copied.  The new column is visible to every later op,
                                      so `clone` followed by `bias;types=<to>` gives the second
                                      signal known receiver and satellite inter-signal biases.
                                      This gives a sim bed whose files carry one band-1 code a
                                      second one (card SCC, R9).  Put the clone first.
  clone;from=L1C;to=L1W;noise=0.002;seed=7[;rx_sigma=0.03][;sat_sigma=0.05]
                                      a phase clone (card SID phase 6a).  The field of an L type
                                      is in cycles and every magnitude here is in metres, so the
                                      draws are converted with the band frequency.  A phase clone
                                      also adds a per-station constant (the receiver inter-channel
                                      phase bias, N(0, rx_sigma) metres, default 0.03) and a
                                      per-satellite constant (N(0, sat_sigma) metres, default
                                      0.05), so the second family carries a known inter-signal
                                      truth without a following `bias` op.  Both sigmas default to
                                      0 for a code clone, which therefore behaves as described
                                      above.  The consumer is excluded unless `consumer=1`.
An op on a phase type is given in metres and applied in cycles.  Every draw is keyed
on (seed, station, satellite), so the same spec gives the same file in every arm.
`draws` prints those constants without writing a file, so an injected truth can be
compared against what a wire carries.

Ops act in spec order on the names the file has at that point (card GAL): a record
op (bias, slip, drift, strip, dropslip) that follows a `relabel` finds the column
under its new name, in the same way that one following a `clone` finds the cloned
column.  So `relabel;sys=E;from=C1C;to=C1X` then `bias;sys=E;types=C1X;per=sat`
injects the constant on the relabelled column.  Every op of one file must name the
same `sys=` (the file is rewritten against that system's type block); mixing G and E
ops on one station in one arm is refused rather than applied to the wrong block.
Galileo (`sys=E`): FREQ carries E1, E5a, E5b, E6 and E5 (AltBOC), so a phase op on
an E type is converted to cycles with the Galileo carrier.  The `family:` selector
reads the GPS header block; select Galileo stations with `every:N`, `first:N` or a
name list.
"""
import argparse
import concurrent.futures as cf
import contextlib
import copy
import csv
import datetime
import fnmatch
import hashlib
import io
import json
import math
import os
import random
import statistics as st
import subprocess
import sys
import tempfile
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))     # also under python -I
import loader_keys  # noqa: E402
from rinex_ids import norm_sat  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__))).replace("\\", "/")
# The arm directories live under RUNS.  RAPID_RUNS_ROOT moves them (for example to a data
# drive with more room); unset, they are the repository's runs/ as before.
RUNS = (os.environ.get("RAPID_RUNS_ROOT") or (ROOT + "/runs")).replace("\\", "/").rstrip("/")
LABEL = "SYS / # / OBS TYPES"
C = 299792458.0
FREQ = {"G": {"1": 1575.42e6, "2": 1227.60e6, "5": 1176.45e6},
        # Galileo E1, E5a, E5b, E6 and the E5 (AltBOC) centre, in Hz (card GAL).
        "E": {"1": 1575.42e6, "5": 1176.45e6, "7": 1207.14e6, "6": 1278.75e6,
              "8": 1191.795e6}}
IIF = "G03 G06 G08 G09 G10 G24 G25 G26 G27 G30 G32".split()
III = "G04 G11 G14 G18 G23 G28".split()
SATSETS = {"IIF": set(IIF), "III": set(III), "L5": set(IIF + III)}


# ----------------------------------------------------------------------------- specs
def parse_op(text):
    parts = [p for p in text.split(";") if p.strip()]
    op = {"op": parts[0].strip(), "sys": "G", "stations": "all", "sats": "all", "consumer": "0"}
    for kv in parts[1:]:
        k, v = kv.split("=", 1)
        op[k.strip()] = v.strip()
    assert op["op"] in ("strip", "relabel", "bias", "slip", "drift", "holes", "dropslip",
                        "primaryonly", "clone", "ecc"), op
    assert op["op"] == "strip" or not (set(op) & {"tow_from", "tow_to"}), \
        "tow_from / tow_to are selectors of the strip op only: " + text
    if op["op"] == "ecc":
        assert "h" in op or "e" in op or "n" in op, "ecc needs at least one of h= e= n=: " + text
        assert op["stations"] != "all", \
            "ecc must name its stations (an eccentricity on every station is not an arm): " + text
    return op


# ----------------------------------------------------------------------------- geodesy
# WGS84, matching include/common/Constants.hpp and src/core/math/Coordinates.cpp
# (ecefToLlh's Bowring start + fixed-point refinement, enuToEcefMatrix's E/N/U
# columns).  Used only by the `ecc` op, to move a configured coordinate by minus
# the eccentricity it writes into the header, so that the estimator's own
# markerToArp puts the station back where it was.
WGS84_A, WGS84_F = 6378137.0, 1.0 / 298.257223563


def ecef_to_llh(x, y, z):
    e2 = WGS84_F * (2.0 - WGS84_F)
    p = math.hypot(x, y)
    lon = math.atan2(y, x)
    if p < 1e-12:
        lat = math.copysign(math.pi / 2.0, z)
        nrad = WGS84_A / math.sqrt(1.0 - e2 * math.sin(lat) ** 2)
        return lat, lon, abs(z) - nrad * (1.0 - e2)
    lat, h = math.atan2(z, p * (1.0 - e2)), 0.0
    for _ in range(10):
        nrad = WGS84_A / math.sqrt(1.0 - e2 * math.sin(lat) ** 2)
        h = p / math.cos(lat) - nrad
        denom = p * (1.0 - e2 * (nrad / (nrad + h)))
        if abs(denom) < 1e-15:
            break
        nxt = math.atan2(z, denom)
        if abs(nxt - lat) < 1e-13:
            lat = nxt
            break
        lat = nxt
    return lat, lon, h


def enu_to_ecef(enu, lat, lon):
    """ENU offset -> ECEF offset, with the local frame at (lat, lon)."""
    se, ce, sl, cl = math.sin(lon), math.cos(lon), math.sin(lat), math.cos(lat)
    e, n, u = enu
    return (-se * e - sl * ce * n + cl * ce * u,
            ce * e - sl * se * n + cl * se * u,
            cl * n + sl * u)


def ecc_hen(op):
    """(H, E, N) of an `ecc` op, in RINEX header order."""
    return (float(op.get("h", 0.0)), float(op.get("e", 0.0)), float(op.get("n", 0.0)))


def lower_to_marker(pos, hen):
    """Move an ARP coordinate down by `hen` in the local frame, to the monument below it.

    The single-shot inverse of Coordinates::markerToArp, evaluated at the ARP rather
    than at the marker, which closes to O(|ecc|^2 / R): 6e-7 m for a 2 m tower, four
    orders below anything graded here.  It implements the card's definition literally:
    minus the same vector, at the configured coordinate.
    """
    lat, lon, _ = ecef_to_llh(*pos)
    d = enu_to_ecef((hen[1], hen[2], hen[0]), lat, lon)
    return [pos[0] - d[0], pos[1] - d[1], pos[2] - d[2]]


def apply_ecc_header(lines, hen):
    """Write `hen` into the ANTENNA: DELTA H/E/N record, inserting one when absent."""
    rec = ("%14.4f%14.4f%14.4f" % hen).ljust(60) + "ANTENNA: DELTA H/E/N"
    for k, ln in enumerate(lines):
        if ln[60:].strip() == "ANTENNA: DELTA H/E/N":
            return lines[:k] + [rec] + lines[k + 1:]
        if ln[60:].strip() == "END OF HEADER":
            return lines[:k] + [rec] + lines[k:]
    raise AssertionError("no END OF HEADER in the RINEX file")


def op_window(op):
    """(tow_from, tow_to) of a windowed op, or None when it has no window.

    Bounds are GPS seconds of week and inclusive; either may be omitted.  `None`
    (no window at all) is kept distinct from an open-ended window so that the
    un-windowed code path is left unchanged by window support.
    """
    if "tow_from" not in op and "tow_to" not in op:
        return None
    return (float(op.get("tow_from", "-inf")), float(op.get("tow_to", "inf")))


def epoch_tow(fields):
    """GPS seconds of week of a RINEX 3 epoch header, from its `yyyy mm dd hh mm ss` fields.

    The observation files are in GPS time, so the seconds of week are just the day of
    week (Sunday = 0) times 86400 plus the seconds of day: no leap-second arithmetic.
    """
    d = datetime.date(int(fields[0]), int(fields[1]), int(fields[2]))
    sod = int(fields[3]) * 3600 + int(fields[4]) * 60 + float(fields[5])
    return ((d.weekday() + 1) % 7) * 86400.0 + sod


def match_types(codes, patterns):
    pats = [p.strip() for p in patterns.split(",")]
    return [k for k, c in enumerate(codes) if any(fnmatch.fnmatchcase(c, p) for p in pats)]


# norm_sat (scripts/rinex_ids.py) gives the canonical satellite id of a RINEX record.  A RINEX 3
# record may write its number blank-padded ("G 7" for "G07"), and 16 of the 310 observation
# files of 2024-129 do.  Every id this tool compares against (the `sats=` selectors, IIF / III,
# the draw keys) is zero-padded, so a raw slice would skip those records: an op asked for on G03
# would not reach a station that writes "G 3".  Only comparisons and dictionary keys are
# normalized; the record's own three bytes are written back untouched, because re-padding the
# file would make the arm a second change.


def sat_selected(sat, sel):
    sat = norm_sat(sat)
    if sel == "all":
        return True
    if sel == "NOL5":
        return sat not in SATSETS["L5"]
    if sel in SATSETS:
        return sat in SATSETS[sel]
    return sat in sel.split(",")


def station_selected(name, idx, codes, sel):
    if sel == "all":
        return True
    if sel.startswith("family:"):
        return ("L5" + sel[7:]) in codes
    if sel.startswith("every:"):
        return idx % int(sel[6:]) == 0
    if sel.startswith("first:"):
        return idx < int(sel[6:])
    return name in sel.split(",")


def file_selected(op, idx, name, codes):
    """Does `op` apply to the file of station `name` (index `idx`, -1 = the consumer)?

    The consumer is reached only with `consumer=1`, and then by `all`, by a
    `family:` selector it satisfies, or by its name in a station list (card GAL's
    `stations=SZZ000SIM;consumer=1`).  A roster station is reached by
    `station_selected`, never through the consumer flag.
    """
    if idx == -1:
        return op["consumer"] == "1" and (op["stations"] == "all" or op["stations"].startswith(("family:",))
                                          and station_selected(name, 0, codes, op["stations"])
                                          or name in op["stations"].split(","))
    return station_selected(name, idx, codes, op["stations"])


def draw(seed, *key):
    return random.Random("|".join([str(seed)] + [str(k) for k in key]))


# ----------------------------------------------------------------------------- RINEX
def read_header(lines, system):
    """-> (index of first record line, codes of `system`, (first, last+1) of its type block)."""
    i, codes, blk = 0, None, None
    while i < len(lines):
        ln = lines[i]
        if ln[60:].strip() == LABEL and ln[:1] == system:
            n, a, codes = int(ln[3:6]), i, []
            while len(codes) < n:
                codes += lines[i][7:60].split()
                i += 1
            blk = (a, i)
            continue
        i += 1
        if ln[60:].strip() == "END OF HEADER":
            break
    return i, codes, blk


def type_block(system, codes):
    out = []
    for a in range(0, len(codes), 13):
        head = f"{system}  {len(codes):3d}" if a == 0 else "      "
        out.append((head + "".join(f" {c}" for c in codes[a:a + 13])).ljust(60) + LABEL)
    return out


def apply_holes(lines, i0, codes, system, op):
    """Delete satellite records where a primary phase is missing inside an arc; fix the epoch counts."""
    prio, prim = op.get("_prio") or [], []
    for b in op.get("bands", "12"):
        cand = [t for t in prio if t[0] == "L" and t[1] == b and t in codes] or \
            sorted(t for t in codes if t[0] == "L" and t[1] == b)
        if not cand:
            return lines, 0
        prim.append(codes.index(cand[0]))
    win, width = int(op.get("window", "20")), 3 + 16 * len(codes)
    pres, owner, ep, j, head = {}, {}, -1, i0, None
    while j < len(lines):
        ln = lines[j]
        if ln.startswith(">"):
            ep, head = ep + 1, j
            flag = int(ln[31]) if len(ln) > 31 and ln[31].isdigit() else 0
            j += 1 + (int(ln[32:35]) if flag > 1 else 0)
            continue
        if ln[:1] == system and len(ln) > 3:
            q = ln.ljust(width)
            pres.setdefault(norm_sat(ln[:3]), []).append(
                (ep, all(q[3 + 16 * k: 17 + 16 * k].strip() for k in prim), j))
            owner[j] = head
        j += 1
    kill, where = set(), op.get("where", "all")
    for v in pres.values():
        if where == "causal":
            last, keep_n = None, int(op.get("keep", "3"))
            for e, ok, j in v:
                if ok:
                    last = e
                elif last is None or e - last > keep_n:
                    kill.add(j)
            continue
        good = [e for e, ok, _ in v if ok]
        for e, ok, j in v:
            if ok or not good:
                continue
            before = any(0 < e - g <= win for g in good)
            after = any(0 < g - e <= win for g in good)
            if (where == "all" and (before or after)) or (where == "mid" and before and after) \
                    or (where == "edge" and (before != after)):
                kill.add(j)
    nk = {}
    for j in kill:
        nk[owner[j]] = nk.get(owner[j], 0) + 1
    out = []
    for j, ln in enumerate(lines):
        if j in kill:
            continue
        if j in nk:
            ln = ln[:32] + f"{int(ln[32:35]) - nk[j]:3d}" + ln[35:]
        out.append(ln)
    return out, len(kill)


def rewrite_rinex(src, dst, ops, station, hours=None):
    """Apply `ops` (already selected for this station) to one RINEX 3 file; returns the records deleted by `holes`."""
    lines = open(src, "r", encoding="ascii", errors="replace").read().split("\n")
    # `ecc` is a header op: it rewrites (or inserts) the ANTENNA: DELTA H/E/N
    # record and touches no observation.  Applied before read_header so the line
    # indices below are those of the final header.
    for op in ops:
        if op["op"] == "ecc":
            lines = apply_ecc_header(lines, ecc_hen(op))
    system = ops[0]["sys"]
    # One file is rewritten against one system's type block, so every op that
    # reaches it must name that system; an `ecc` op is header-only and is exempt
    # (card GAL).
    mixed = sorted({op["sys"] for op in ops if op["op"] != "ecc"} - {system})
    assert not mixed, (src, "every op of one file must name the same sys= (the file is "
                       "rewritten against the first op's type block)", system, mixed)
    i, codes, blk = read_header(lines, system)
    assert codes, (src, "no type block for", system)
    n_holes = 0
    for op in ops:
        if op["op"] == "holes":
            lines, n = apply_holes(lines, i, codes, system, op)
            n_holes += n
    # A clone appends a new observation type, so every later step works against the
    # widened type list: a `bias;types=C1W` that follows a `clone;to=C1W` has to find
    # the column the clone created, which is why the clone is parsed first and why
    # match_types reads `work` below.  With no clone op `work` equals `codes`, so every
    # index, the header block and every record line are byte-identical to a clone-free
    # rewrite.
    clones = []
    for op in ops:
        if op["op"] != "clone":
            continue
        src_code, dst_code = op["from"], op["to"]
        assert src_code in codes, (src, "clone source type not in the file", src_code)
        assert dst_code not in codes, (src, "clone target type already exists", dst_code)
        assert dst_code not in [c["to"] for c in clones], (src, "cloned twice", dst_code)
        # Phase clone (card SID phase 6a).  The RINEX field of an L type is in cycles
        # while `noise` (like every other op's magnitude) is given in metres, so the
        # per-record draw is converted here in the same way delta_m's callers convert
        # theirs.  A phase clone also carries two inter-signal constants, so that a bed
        # whose files hold one band-1 phase gets a second one with a known receiver
        # inter-channel bias and a known satellite inter-signal bias.  Drawing them
        # inside the clone, rather than in a following `bias` op, keeps the two
        # constants attached to the signal they define.  A code clone keeps sigma 0 for
        # both, so card SCC's spec produces an identical file.
        phase = dst_code[0] == "L"
        cyc = 1.0
        if phase:
            assert system in FREQ and dst_code[1] in FREQ[system], \
                (src, "no frequency for a phase clone", system, dst_code)
            cyc = FREQ[system][dst_code[1]] / C
        clones.append({"to": dst_code, "src": codes.index(src_code),
                       "noise": float(op.get("noise", 0.0)), "seed": op.get("seed", "1"),
                       "cyc": cyc,
                       "rx_sigma": float(op.get("rx_sigma", 0.03 if phase else 0.0)),
                       "sat_sigma": float(op.get("sat_sigma", 0.05 if phase else 0.0))})
    work = codes + [c["to"] for c in clones]
    new_codes, drop = list(work), set()
    # The names each op sees, in spec order (card GAL).  A relabel renames the column
    # for every later op (header and record ops alike), the way a clone adds one; an
    # op before it still sees the old name.  With no relabel `names` equals `work`, so
    # a spec without a relabel is unaffected by this ordering.
    names = list(work)
    for op in ops:
        # A windowed strip does not touch the header: the types exist outside the window.
        if op["op"] == "strip" and op["sats"] == "all" and op_window(op) is None:
            drop |= set(match_types(names, op["types"]))
        if op["op"] == "primaryonly":
            prio = op.get("_prio") or []
            for b in op.get("bands", "12"):
                cand = [t for t in prio if t[0] == "L" and t[1] == b and t in work] or \
                    sorted(t for t in work if t[0] == "L" and t[1] == b)
                if cand:
                    drop |= {k for k, c in enumerate(work) if c[1] == b and c[2] != cand[0][2]}
        if op["op"] == "relabel":
            for k in match_types(names, op["from"]):
                names[k] = "".join(t if t != "?" else c for t, c in zip(op["to"], names[k]))
                new_codes[k] = names[k]
        if op["op"] not in ("relabel", "holes", "primaryonly", "clone", "ecc") \
                and not (op["op"] == "strip" and op["sats"] == "all" and op_window(op) is None):
            op["_idx"] = match_types(names, op["types"])
            op["_win"] = op_window(op)
    keep = [k for k in range(len(work)) if k not in drop]
    out = lines[:blk[0]] + type_block(system, [new_codes[k] for k in keep]) + lines[blk[1]:i]
    width = 3 + 16 * len(codes)
    rec_ops = [op for op in ops if op["op"] not in ("relabel", "holes", "primaryonly", "clone", "ecc")
               and not (op["op"] == "strip" and op["sats"] == "all" and op_window(op) is None)]
    state, sod, tow = {}, 0.0, None
    while i < len(lines):
        ln = lines[i]
        if ln.startswith(">"):
            f = ln[1:].split()
            sod = int(f[3]) * 3600 + int(f[4]) * 60 + float(f[5])
            tow = epoch_tow(f)
            if hours is not None and sod > hours * 3600.0 + 1.0:
                break
            out.append(ln)
            flag = int(ln[31]) if len(ln) > 31 and ln[31].isdigit() else 0
            i += 1
            if flag > 1:
                n = int(ln[32:35])
                out += lines[i:i + n]
                i += n
            continue
        if ln[:1] == system and len(ln) > 3:
            # Compare and key on the canonical id; write back ln[:3] (card RXP).
            sat = norm_sat(ln[:3])
            p = ln.ljust(width)
            fld = [p[3 + 16 * k: 19 + 16 * k] for k in range(len(codes))]
            # The cloned columns, formed from the raw source field before any record
            # op touches it, so `clone` then `bias;types=<to>` injects the bias once
            # and the source column keeps its own value.  A blank source stays blank
            # (the clone inherits the tracking gaps of the signal it copies), and the
            # LLI / signal-strength digits are carried over verbatim.
            for c in clones:
                f = fld[c["src"]]
                if not f[:14].strip():
                    fld.append(" " * 16)
                    continue
                d = 0.0
                if c["noise"] > 0.0:
                    d = draw(c["seed"], "clone", c["to"], station, sat,
                             "%.3f" % sod).gauss(0.0, c["noise"])
                # The two inter-signal constants (metres, drawn once per station and
                # once per satellite).  Both sigmas are 0 for a code clone, so its draw
                # sequence and its output are unchanged.
                if c["rx_sigma"] > 0.0:
                    d += draw(c["seed"], "clone_rx", c["to"], station).gauss(0.0, c["rx_sigma"])
                if c["sat_sigma"] > 0.0:
                    d += draw(c["seed"], "clone_sat", c["to"], sat).gauss(0.0, c["sat_sigma"])
                fld.append(f"{float(f[:14]) + d * c['cyc']:14.3f}" + f[14:16])
            for n_op, op in enumerate(rec_ops):
                if not sat_selected(sat, op["sats"]):
                    continue
                w = op["_win"]
                if w is not None and not (w[0] <= tow <= w[1]):
                    continue
                if op["op"] == "dropslip":
                    dropslip(op, n_op, station, sat, work, fld, sod, state, system)
                    continue
                for k in op["_idx"]:
                    if not fld[k][:14].strip():
                        continue
                    if op["op"] == "strip":
                        fld[k] = " " * 16
                        continue
                    d = delta_m(op, n_op, station, sat, work[k], sod, state)
                    if work[k][0] == "L":
                        d *= FREQ[system][work[k][1]] / C
                    fld[k] = f"{float(fld[k][:14]) + d:14.3f}" + fld[k][14:16]
            ln = (p[:3] + "".join(fld[k] for k in keep)).rstrip()
        out.append(ln)
        i += 1
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    open(dst, "w", encoding="ascii", newline="\n").write("\n".join(out) + ("\n" if out[-1] else ""))
    return n_holes


def dropslip(op, n_op, station, sat, codes, fld, sod, state, system):
    """A loss of lock on the listed types with a slip on each listed phase at the return."""
    st = state.setdefault(("ds", n_op, sat), {"left": 0, "cyc": {}, "last": None, "n": 0,
                                              "rng": draw(op.get("seed", "1"), n_op, "ds", station, sat)})
    rng = st["rng"]
    if st["left"] == 0 and st["last"] is not None and sod - st["last"] < 61.0:
        if rng.random() < 1.0 - math.exp(-float(op.get("rate", 0.15)) * (sod - st["last"]) / 3600.0):
            st["left"] = int(op.get("len", 3))
    st["last"] = sod
    if st["left"] > 0:
        for k in op["_idx"]:
            fld[k] = " " * 16
        st["left"] -= 1
        if st["left"] == 0:
            st["n"] += 1
            for k in op["_idx"]:
                if codes[k][0] == "L":
                    step = rng.randint(1, int(op.get("max", 300)))
                    st["cyc"][k] = st["cyc"].get(k, 0) + (step if rng.random() < 0.5 else -step)
        return
    for k, cyc in st["cyc"].items():
        if fld[k][:14].strip():
            fld[k] = f"{float(fld[k][:14]) + cyc:14.3f}" + fld[k][14:16]


def delta_m(op, n_op, station, sat, code, sod, state):
    seed, kind = op.get("seed", "1"), op["op"]
    if kind == "bias":
        key = station if op.get("per", "station") == "station" else sat
        return draw(seed, n_op, "bias", key).gauss(0.0, float(op.get("sigma", 1.0)))
    if kind == "drift":
        per = op.get("per", "los")
        key = {"station": (station,), "sat": (sat,), "los": (station, sat)}[per]
        ph = draw(seed, n_op, "drift", *key).uniform(0.0, 2.0 * math.pi)
        return float(op.get("amp_m", 0.03)) * math.sin(2.0 * math.pi * sod / float(op.get("period_s", 5400.0)) + ph)
    if kind == "slip":                     # cumulative integer cycles per (station, sat, type), Poisson in time
        key = (n_op, station, sat, code)
        last, cyc, rng = state.get(key, (None, 0, None))
        if rng is None:
            rng = draw(seed, n_op, "slip", station, sat, code)
        if last is not None:
            dt_h = max(0.0, sod - last) / 3600.0
            if rng.random() < 1.0 - math.exp(-float(op.get("rate", 1.0)) * dt_h):
                step = rng.randint(1, int(op.get("max", 5)))
                cyc += step if rng.random() < 0.5 else -step
        state[key] = (sod, cyc, rng)
        return cyc * C / FREQ[op["sys"]][code[1]]      # metres; converted back to cycles by the caller
    raise ValueError(kind)


# ----------------------------------------------------------------------------- make
def set_key(cfg, dotted, value):
    node, keys = cfg, dotted.split(".")
    for k in keys[:-1]:
        node = node.setdefault(k, {})
    try:
        node[keys[-1]] = json.loads(value)
    except ValueError:
        node[keys[-1]] = value


EARTH_RADIUS_RANGE_M = (6.2e6, 6.5e6)     # a station coordinate is a point near the surface, in metres


def add_station(net, name, rinex_path, x, y, z):
    """Append a roster station (name, rinex_path, position_ecef: the keys of a roster entry) to `net`
    (the arm's network section) and return the record for rapid.json.  Refuses a name the roster
    already has, a RINEX file that does not exist and a coordinate that is not near the Earth's surface."""
    assert all(s["name"] != name for s in net["stations"]), f"station {name} is already in the roster"
    assert os.path.isfile(rinex_path), f"RINEX file of {name} does not exist: {rinex_path}"
    pos = [float(v) for v in (x, y, z)]
    radius = math.sqrt(sum(v * v for v in pos))
    assert math.isfinite(radius) and EARTH_RADIUS_RANGE_M[0] <= radius <= EARTH_RADIUS_RANGE_M[1], \
        f"position of {name} is {radius:.0f} m from the Earth's centre: metres in ECEF are expected"
    entry = {"name": name, "rinex_path": rinex_path.replace("\\", "/"), "position_ecef": pos}
    net["stations"].append(entry)
    return dict(entry)


ROSTER_REUSE_LIMIT_M = 1000.0


def apply_roster(net, path, dropped):
    """Replace the roster coordinates of `net` (the arm's network section) from a roster file and
    return the record for rapid.json.  Refuses a name the arm does not have, and a coordinate more
    than ROSTER_REUSE_LIMIT_M from the arm's own."""
    raw = open(path, "rb").read()
    pos = json.loads(raw)["positions"]
    by = {s["name"]: s for s in net["stations"]}
    replaced, shifts = [], []
    for name, ecef in pos.items():
        if name not in by:
            assert name in dropped, f"roster names {name}, which is not a station of the arm"
            continue
        assert len(ecef) == 3, f"roster position of {name} is not [x, y, z]"
        old = by[name]["position_ecef"]
        shift = math.sqrt(sum((p - q) ** 2 for p, q in zip(ecef, old)))
        assert shift <= ROSTER_REUSE_LIMIT_M, f"roster position of {name} is {shift:.1f} m from the arm's"
        by[name]["position_ecef"] = [float(v) for v in ecef]
        replaced.append(name)
        shifts.append(shift)
    return {"file": path.replace("\\", "/"), "sha256": hashlib.sha256(raw).hexdigest(), "replaced": replaced,
            "max_shift_mm": 1000.0 * max(shifts) if shifts else 0.0}


THREAD_KEYS = ("processing.eigen_threads", "network.parallel_max_threads")
DEFAULT_THREADS = 4          # a run beside others on the gate; the outputs do not depend on the count
SIM_EARLY_START_H = 0.5      # the first 30 minutes of a simulator set made from one day's orbit file: positions extrapolated off its table


def default_threads(arm, set_keys, threads):
    """Both thread keys take `threads` (default 4) unless the caller sets the key with --set; the reference files
    keep the engine's own count.  Returns {key: count} for the keys this function set."""
    n = int(threads) if threads else DEFAULT_THREADS
    rec = {}
    for key in THREAD_KEYS:
        if key not in set_keys:
            set_key(arm, key, str(n))
            rec[key] = n
    return rec


def is_replay(cfg):
    return bool(((cfg.get("network") or {}).get("closed_loop") or {}).get("replay_products_path"))


def clear_replay_offset(base, arm, set_keys):
    """A replay arm made from a network run's arm (or a reference file) takes network.start_offset_hours 0 unless the
    caller sets it: that run's products begin at its own start, and the replay applies the offset again from the
    products' first epoch (ApplicationConsumerReplay), so an inherited offset would skip it twice (a simulator replay
    started at 01:01:30 instead of 00:31:00).  A base that is itself a replay keeps its offset: there it is the user's
    own join (an hour-3 start).  Returns the offset cleared, or None."""
    net = arm.get("network") or {}
    off = float(net.get("start_offset_hours") or 0.0)
    if is_replay(arm) and not is_replay(base) and "network.start_offset_hours" not in set_keys and off > 0.0:
        net["start_offset_hours"] = 0.0
        return off
    return None


PARSE_CACHE_KEY = "files.enable_product_parse_cache"


def replay_parse_cache(arm, set_keys):
    """A user start (a replay arm) reads its precise orbit, clock and antenna files through the parsed-product cache
    (files.enable_product_parse_cache), armed in the GPS-only reference files since 2026-12-01.  A replay arm whose
    base lacks the key (an arm copied from a run made before that arming) takes it, unless the caller sets it or the
    base carries it either way.  The records read back are bit for bit the parsed ones, so no output changes; a user
    start's engine construction takes about 6 s less (card EPC).  Returns True when the key was set here."""
    if not is_replay(arm) or PARSE_CACHE_KEY in set_keys:
        return False
    files = arm.setdefault("files", {})
    if "enable_product_parse_cache" in files:
        return False
    files["enable_product_parse_cache"] = True
    return True


def is_simulator(cfg):
    st = (cfg.get("network") or {}).get("stations") or []
    return bool(st) and all(str(s.get("name", "")).endswith("SIM") for s in st)


def simulator_set_starts_clean(cfg):
    """True when the simulator set was made with its orbit and clock files dated exactly and read with the days before
    and after, as the configuration the simulator leaves beside each station's folder says.  A set without that
    file, or without the two settings, does not start clean."""
    net = cfg["network"]
    st = net["stations"][0]
    root = (net.get("ring_fix") or {}).get("truth_root") or os.path.dirname(os.path.dirname(st.get("rinex_path", "")))
    try:
        with open(f"{root}/_child_{st['name']}.json", encoding="utf-8") as f:
            products = json.load(f).get("products") or {}
    except (OSError, ValueError):
        return False
    return bool(products.get("exact_epoch_time") and products.get("adjacent_days"))


def early_start_guard(arm, allowed):
    """Refuse a simulator network arm whose start lies inside the first 30 minutes (network.start_offset_hours below
    0.5) of a set that does not start clean: those epochs carry extrapolated satellite positions, and a run that starts
    there holds wrong integers.  A replay arm starts with its products and is not refused.  --allow-early-sim-start
    says the early start is meant."""
    if allowed or is_replay(arm) or not is_simulator(arm) or simulator_set_starts_clean(arm):
        return
    off = float((arm.get("network") or {}).get("start_offset_hours") or 0.0)
    if off < SIM_EARLY_START_H:
        raise SystemExit(f"rapid_arm make: a simulator arm starting {off:g} h into the fixture lies inside its first "
                         f"30 minutes, which this set extrapolates off its orbit file: set "
                         f"network.start_offset_hours 0.504167 or pass --allow-early-sim-start if the early start is meant")


# The reference file of each lineage, by bed and active systems (config/golden/).
GOLDEN_OF_LINEAGE = {
    ("sim", ("GPS",)): "golden_sim_gps_refound.json",
    ("sim", ("GPS", "Galileo")): "golden_sim_refound.json",
    ("field", ("GPS",)): "golden_field_gps_refound.json",
    ("field", ("GPS", "Galileo")): "golden_field_refound.json",
    ("field", ("GPS", "Galileo", "BeiDou")): "golden_field_bds_refound.json",
}
# The ledger verdicts of an armed key (the tiers of scripts/ledger_render.py).  The selftest checks that the ledger
# carries each of them: a name it does not carry would match no row.
BASE_GUARD_VERDICTS = ("RECOMMEND_ON", "RECOMMEND_SCOPED", "ARMED")
# Keys of the base network run the replay-base guard compares: the network's own (not the built-in user's
# closed-loop keys, which the products do not depend on) and the processing section.  Left out: the keys of identical
# output (the thread counts, the parallel stages and sbasis_values_first) and the run's shape (duration and start).
BASE_GUARD_PREFIXES = ("network.", "processing.")
BASE_GUARD_SKIP_PREFIXES = ("network.closed_loop.", "network.parallel_")
BASE_GUARD_SKIP_KEYS = {"processing.eigen_threads", "network.sbasis_values_first", "processing.max_duration_s",
                        "network.max_duration_s", "network.start_offset_hours"}
_MISSING = object()


def _cfg_get(cfg, key):
    node = cfg
    for part in key.split("."):
        if not isinstance(node, dict) or part not in node:
            return _MISSING
        node = node[part]
    return node


def _ledger_default(text):
    try:
        return json.loads(text)
    except (TypeError, ValueError):
        return text


def lineage_golden(cfg):
    """The reference file name of a network run's lineage (bed and active systems), or None."""
    bed = "sim" if is_simulator(cfg) else "field"
    systems = tuple((cfg.get("processing") or {}).get("active_systems") or ())
    return GOLDEN_OF_LINEAGE.get((bed, systems))


def replay_base_departures(base_cfg, golden_cfg, knobs):
    """The ledger-armed keys on which a base network run departs from its lineage's reference file.

    A key is armed in the lineage when its ledger verdict is one of BASE_GUARD_VERDICTS and the reference file gives it a
    value other than the ledger's default.  The base departs when it lacks the key (it then runs the default) or holds
    another value.  Returns (key, base value or None when missing, reference value) in ledger order."""
    out = []
    for row in knobs:
        key = row.get("knob", "")
        if not key.startswith(BASE_GUARD_PREFIXES) or key.startswith(BASE_GUARD_SKIP_PREFIXES):
            continue
        if key in BASE_GUARD_SKIP_KEYS or row.get("verdict") not in BASE_GUARD_VERDICTS:
            continue
        ref = _cfg_get(golden_cfg, key)
        default = _ledger_default(row.get("default", ""))
        if ref is _MISSING or ref == default:
            continue
        have = _cfg_get(base_cfg, key)
        if (default if have is _MISSING else have) != ref:
            out.append((key, None if have is _MISSING else have, ref))
    return out


def replay_base_guard(arm, allowed, root=None):
    """Refuse a replay arm whose base network run departs from the current reference file of its lineage on a
    ledger-armed key (a stale base: 2026-12-03, 24 simulator user arms replayed a network made before card DHH's fix
    was armed and lost every hold at 04:42:30).  The base is the run folder of network.closed_loop.replay_products_path,
    its recorded config that folder's arm.json.  A base without a recorded config or of no known lineage is refused
    too.  --allow-base-departure says the departure is meant.  Returns the record for rapid.json, or None (not a
    replay)."""
    if not is_replay(arm):
        return None
    root = root or ROOT
    path = arm["network"]["closed_loop"]["replay_products_path"]
    base_dir = os.path.dirname(path.replace("\\", "/"))
    rec = {"run": base_dir, "allowed": bool(allowed)}
    base_arm = os.path.join(base_dir, "arm.json")
    if not os.path.exists(base_arm):
        rec["refused"] = "no recorded config"
        why = f"the replay base {base_dir} has no arm.json to compare"
    else:
        base_cfg = json.load(open(base_arm))
        gname = lineage_golden(base_cfg)
        rec["golden"] = gname
        if not gname:
            rec["refused"] = "no lineage"
            why = (f"the replay base {base_dir} matches no lineage (bed and active systems "
                   f"{(base_cfg.get('processing') or {}).get('active_systems')})")
        else:
            golden = json.load(open(os.path.join(root, "config", "golden", gname)))
            knobs = json.load(open(os.path.join(root, "docs", "CONFIG_promotion_ledger.json")))["knobs"]
            dep = replay_base_departures(base_cfg, golden, knobs)
            rec["departures"] = [{"key": k, "base": b, "golden": g} for k, b, g in dep]
            if not dep:
                return rec
            why = (f"the replay base {base_dir} departs from {gname} on {len(dep)} ledger-armed key(s): "
                   + "; ".join(f"{k} = {'missing' if b is None else json.dumps(b)} (reference "
                               f"{json.dumps(g)})" for k, b, g in dep))
    if allowed:
        return rec
    raise SystemExit(f"rapid_arm make: {why}. Replay a network made from the current reference file, or pass "
                     f"--allow-base-departure if the departure is meant")


def overlay_sets(path):
    """The --set entries of an overlay file: its `keys` map, one `key=value` per entry, the value as JSON."""
    keys = json.load(open(path))["keys"]
    return [f"{k}={json.dumps(v)}" for k, v in keys.items()]


def cmd_make(a):
    overlays = getattr(a, "overlay", None) or []
    a.set = [kv for path in overlays for kv in overlay_sets(path)] + (a.set or [])
    allow = getattr(a, "allow_unread", None) or []
    loader_keys.refuse_unread([kv.split("=", 1)[0] for kv in a.set or []], allow=allow)
    base = json.load(open(a.base))
    arm, rd = copy.deepcopy(base), f"{RUNS}/_rap_{a.tag}"
    net = arm["network"]
    for name in a.drop_station or []:
        n0 = len(net["stations"])
        net["stations"] = [s for s in net["stations"] if s["name"] != name]
        assert len(net["stations"]) == n0 - 1, f"station {name} not in the roster"
    added = [add_station(net, *spec) for spec in getattr(a, "add_station", None) or []]
    roster_rec = apply_roster(net, a.roster, a.drop_station or []) if getattr(a, "roster", None) else None
    ops = [parse_op(t) for t in (a.rinex or [])]
    for op in ops:
        op["_prio"] = base.get("processing", {}).get("signal_priorities", {}).get("GPS", [])
    # The rewritten RINEX ends at the arm's last epoch, which is the start offset plus the
    # duration (the offset as the arm will carry it, after any --set).  Truncating at the
    # duration alone cut every arm with a start offset short: the sim arms at 00:30:15
    # ran 1.53 h of a 2 h arm (card FWS section 6).
    start_h = float(base.get("network", {}).get("start_offset_hours") or 0.0)
    for kv in a.set or []:
        k, v = kv.split("=", 1)
        if k == "network.start_offset_hours":
            start_h = float(v)
    touched, n_holes, moved = [], 0, []
    if ops:
        files = [(k, s["name"], s["rinex_path"], s) for k, s in enumerate(net["stations"])]
        cons = net.get("closed_loop", {}).get("station")
        if cons:
            files.append((-1, cons["name"], cons["rinex_path"], cons))
        for idx, name, path, node in files:
            _, codes, _ = read_header(open(path, "r", encoding="ascii", errors="replace").read().split("\n"), "G")
            mine = [dict(op) for op in ops if file_selected(op, idx, name, codes)]
            if mine:
                dst = f"{rd}/rinex/{os.path.basename(path)}"
                n_holes += rewrite_rinex(path, dst, mine, name,
                                         hours=(start_h + a.hours + 0.05) if a.hours else None)
                node["rinex_path"] = dst
                touched.append(name)
                # `ecc` also lowers the configured coordinate by the vector it wrote
                # into the header, so the true antenna stays where it was and the
                # config value becomes a monument coordinate (card UPO, U5).  This is
                # done here rather than in rewrite_rinex because it edits the arm, not
                # the RINEX.  A station may carry at most one ecc op: two would
                # compose two offsets and the header record can hold only one.
                eccs = [op for op in mine if op["op"] == "ecc"]
                assert len(eccs) < 2, (name, "more than one ecc op selects this station")
                for op in eccs:
                    hen = ecc_hen(op)
                    assert "position_ecef" in node, (name, "no position_ecef to lower")
                    node["position_ecef"] = lower_to_marker(node["position_ecef"], hen)
                    moved.append((name, hen))
    for kv in a.set or []:
        k, v = kv.split("=", 1)
        set_key(arm, k, v)
    set_keys = {kv.split("=", 1)[0] for kv in a.set or []}
    threads_rec = default_threads(arm, set_keys, getattr(a, "threads", None))
    cleared = clear_replay_offset(base, arm, set_keys)
    cache_set = replay_parse_cache(arm, set_keys)
    early_start_guard(arm, getattr(a, "allow_early_sim_start", False))
    base_rec = replay_base_guard(arm, getattr(a, "allow_base_departure", False))
    if a.hours:
        for sec in ("processing", "network"):
            if "max_duration_s" in arm.get(sec, {}):
                arm[sec]["max_duration_s"] = a.hours * 3600.0
    net["product_output_path"] = rd + "/products.txt"
    os.makedirs(rd, exist_ok=True)
    json.dump(arm, open(rd + "/arm.json", "w"), indent=2)
    prov = {"base": a.base, "base_sha256": hashlib.sha256(open(a.base, "rb").read()).hexdigest(), "tag": a.tag,
            "hours": a.hours, "set": a.set or [], "drop_station": a.drop_station or [], "rinex": a.rinex or [],
            "rinex_touched": touched, "holes_records_deleted": n_holes,
            "ecc_moved": [{"station": s, "hen": list(h)} for s, h in moved]}
    if added:
        prov["add_station"] = added
    if roster_rec:
        prov["roster"] = roster_rec
    if allow:
        prov["allow_unread"] = list(allow)
    if threads_rec:
        prov["threads_default"] = threads_rec
    if cleared is not None:
        prov["start_offset_cleared_for_replay"] = cleared
    if cache_set:
        prov["product_parse_cache_set_for_replay"] = True
    if getattr(a, "allow_early_sim_start", False):
        prov["allow_early_sim_start"] = True
    if base_rec is not None:
        prov["replay_base"] = base_rec
    if overlays:
        prov["overlay"] = [{"file": p, "sha256": hashlib.sha256(open(p, "rb").read()).hexdigest()} for p in overlays]
    json.dump(prov, open(rd + "/rapid.json", "w"), indent=2)
    if cache_set:
        print(f"{a.tag}: the base lacks {PARSE_CACHE_KEY}; set true for this user start (identical output, "
              f"a shorter start)")
    print(f"{a.tag}: {len(net['stations'])} stations, {len(touched)} RINEX file(s) rewritten"
          + (f", {n_holes} record(s) deleted by holes" if n_holes else "")
          + (", added " + " ".join(e["name"] for e in added) if added else "")
          + (", ecc " + " ".join("%s H%.3f/E%.3f/N%.3f" % (s, *h) for s, h in moved) if moved else "")
          + (f", roster {len(roster_rec['replaced'])} coordinate(s) replaced, largest shift "
             f"{roster_rec['max_shift_mm']:.1f} mm" if roster_rec else "")
          + f", -> {rd}")


# ----------------------------------------------------------------------------- run
def resolve(tag):
    return tag if os.path.isdir(tag) else f"{RUNS}/_rap_{tag}"


def cmd_run(a):
    exe = a.exe.replace("\\", "/")
    assert "x64-Release" in exe and os.path.exists(exe), "a Release exe is required: " + exe

    def one(tag):
        rd = resolve(tag)
        t0 = time.time()
        subprocess.run(["pwsh", "-NoProfile", "-File", ROOT + "/scripts/ev_launch.ps1", "-Exe", exe,
                        "-Config", rd + "/arm.json", "-RunDir", rd], check=False,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        ex = open(rd + "/exitcode.txt").read().split() if os.path.exists(rd + "/exitcode.txt") else ["?"]
        return tag, ex[0], time.time() - t0

    with cf.ThreadPoolExecutor(max_workers=a.jobs) as pool:
        for tag, ex, dt in pool.map(one, a.tags):
            print(f"{tag}: exit {ex}, {dt:.0f} s")


# ----------------------------------------------------------------------------- score
EVENTS = ("T4_attrib", "T1_if_slip", "T0_band_scope", "CLK_ANCHOR", "STRANSFORM", "T0_mw_detect")


def score_one(rd, pf=False):
    out = {"tag": os.path.basename(rd).replace("_rap_", "")}
    ex = open(rd + "/exitcode.txt").read().split() if os.path.exists(rd + "/exitcode.txt") else ["?", "?"]
    out["exit"], out["wall_s"] = ex[0], ex[1] if len(ex) > 1 else "?"
    p = rd + "/logs/closed_loop_trace.csv"
    hrs = {}
    if os.path.exists(p):
        rows = [r for r in csv.DictReader(open(p)) if r.get("tow") and r.get("pos_err_3d_m") is not None]
        t0 = min(float(r["tow"]) for r in rows) if rows else 0.0
        for r in rows:                      # a run still in flight has a partial last row
            try:
                hrs.setdefault(int((float(r["tow"]) - t0) // 3600), []).append(float(r["pos_err_3d_m"]))
            except (ValueError, TypeError):
                pass
    out["p50"] = " ".join(f"{st.median(v):.2f}" for _, v in sorted(hrs.items()))
    out["subdm"] = sum(1 for v in hrs.values() for e in v if e < 0.10)
    cnt = {k: 0 for k in EVENTS}
    cnt["if_slip"] = cnt["if_slip_b5"] = 0
    p = rd + "/logs/network_events.csv"
    if os.path.exists(p):
        for r in csv.reader(open(p)):
            if len(r) < 4:
                continue
            if r[2] in cnt:
                cnt[r[2]] += 1
            if r[2] == "T1_if_slip" and r[3] == "if_slip":
                cnt["if_slip"] += 1
                cnt["if_slip_b5"] += ("L5" in r[-1])
    out.update(cnt)
    if pf and os.path.exists(rd + "/logs/network_pf_rows.csv"):
        import numpy as np
        import pandas as pd
        df = pd.read_csv(rd + "/logs/network_pf_rows.csv", usecols=["tow", "station", "sat", "signal", "kind", "resid_m"],
                         dtype={"station": "category", "sat": "category", "signal": "category", "kind": "category"})
        df = df[(df["kind"] == "phase") & (df["tow"] >= df["tow"].min() + 3600.0)]
        df["band"] = df["signal"].astype(str).str[1]
        r = df["resid_m"] - df.groupby(["station", "sat", "signal"], observed=True)["resid_m"].transform("mean")
        rms = (r * r).groupby([df["band"], df["station"]], observed=True).mean().pow(0.5)
        out["pf_med_mm"] = " ".join(f"L{b}:{1000.0 * float(np.median(rms[b].dropna())):.1f}" for b in sorted(rms.index.levels[0]))
    return out


def cmd_score(a):
    rows = [score_one(resolve(t), a.pf) for t in a.tags]
    cols = ["tag", "exit", "wall_s", "p50", "subdm", "T4_attrib", "if_slip", "if_slip_b5", "T0_band_scope",
            "CLK_ANCHOR", "STRANSFORM", "T0_mw_detect"] + (["pf_med_mm"] if a.pf else [])
    w = {c: max(len(c), *(len(str(r.get(c, ""))) for r in rows)) for c in cols}
    print("  ".join(c.ljust(w[c]) for c in cols))
    for r in rows:
        print("  ".join(str(r.get(c, "")).ljust(w[c]) for c in cols))


# ----------------------------------------------------------------------------- draws
def cmd_draws(a):
    """Print the constants the `bias` ops of a spec list draw, without writing a file.

    The draw key of a bias includes the op's index in the per-file record-op list, so
    a spec cannot be graded in isolation: the same `bias;per=sat;seed=12` draws
    different numbers depending on what precedes it.  The whole list is therefore
    given here as `make --rinex` takes it, in the same order, and the indices
    are rebuilt the way rewrite_rinex builds them (a clone, a relabel, a holes, an
    ecc, a primaryonly and a whole-file strip are structural and take no index).
    """
    ops = [parse_op(t) for t in a.op]
    rec_ops = [op for op in ops if op["op"] not in ("relabel", "holes", "primaryonly", "clone", "ecc")
               and not (op["op"] == "strip" and op["sats"] == "all" and op_window(op) is None)]
    ids = [x.strip() for x in a.ids.split(",") if x.strip()]
    n_printed = 0
    for n_op, op in enumerate(rec_ops):
        if op["op"] != "bias":
            continue
        per, seed = op.get("per", "station"), op.get("seed", "1")
        sigma = float(op.get("sigma", 1.0))
        print(f"# op[{n_op}] bias;types={op.get('types', '')};per={per};sigma={sigma};seed={seed}"
              f"  (metres, key = {per})")
        for x in ids:
            key = x if per == "station" else norm_sat(x)
            print(f"{x} {draw(seed, n_op, 'bias', key).gauss(0.0, sigma):+.6f}")
        n_printed += 1
    if not n_printed:
        print("# no bias op in the spec list: nothing is drawn")


# ----------------------------------------------------------------------------- selftest
def cmd_selftest(_):
    hdr = ["     3.04           OBSERVATION DATA    M (MIXED)           RINEX VERSION / TYPE",
           "G    6 C1C C2W C5Q L1C L2W L5Q                              SYS / # / OBS TYPES",
           "E    2 C1C L1C                                              SYS / # / OBS TYPES",
           "                                                            END OF HEADER"]

    def rec(sat, vals):
        return sat + "".join(f"{v:14.3f} 7" for v in vals)

    body = []
    for e in range(4):
        body.append(f"> 2024 05 08 00 {e:02d} 00.0000000  0  3")
        body += [rec("G03", [2.0e7 + e, 2.0e7 + e, 2.0e7 + e, 1.0e8, 0.8e8, 0.7e8]),
                 rec("G05", [2.1e7, 2.1e7, 2.1e7, 1.1e8, 0.9e8, 0.8e8]), rec("E01", [2.2e7, 1.2e8])]
    d = tempfile.mkdtemp()
    src = d + "/a.rnx"
    open(src, "w", newline="\n").write("\n".join(hdr + body) + "\n")
    n = 0

    def chk(cond, what):
        nonlocal n
        n += 1
        assert cond, what

    # 1: strip band 5 everywhere removes the types from the header and the records
    rewrite_rinex(src, d + "/b.rnx", [parse_op("strip;types=?5?")], "AAAA")
    b = open(d + "/b.rnx").read().split("\n")
    chk(b[1].startswith("G    4 C1C C2W L1C L2W"), "header strip")
    chk(b[5] == rec("G03", [2.0e7, 2.0e7, 1.0e8, 0.8e8]).rstrip(), "record strip")
    chk(b[7] == body[3], "other system untouched")
    # 2: strip for a satellite subset blanks the fields and keeps the header
    rewrite_rinex(src, d + "/c.rnx", [parse_op("strip;types=?5?;sats=G03")], "AAAA")
    c = open(d + "/c.rnx").read().split("\n")
    chk(c[1] == hdr[1], "header kept")
    chk(c[5][3 + 32:3 + 48].strip() == "" and c[6] == body[2], "G03 blanked, G05 kept")
    # 3: a code bias is constant per station, identical across calls, and leaves the flags
    rewrite_rinex(src, d + "/e.rnx", [parse_op("bias;types=C5?;per=station;sigma=3;seed=7")], "AAAA")
    rewrite_rinex(src, d + "/f.rnx", [parse_op("bias;types=C5?;per=station;sigma=3;seed=7")], "AAAA")
    e = open(d + "/e.rnx").read().split("\n")
    chk(open(d + "/e.rnx").read() == open(d + "/f.rnx").read(), "deterministic")
    b3 = float(e[5][3 + 32:3 + 46]) - 2.0e7
    b5 = float(e[6][3 + 32:3 + 46]) - 2.1e7
    chk(abs(b3 - b5) < 1e-3 and abs(b3) > 1e-3 and e[5][3 + 46:3 + 48] == " 7", "per-station constant")
    chk(e[5][3:3 + 32] == body[1][3:3 + 32], "other types untouched")
    # 4: relabel renames the types only
    rewrite_rinex(src, d + "/g.rnx", [parse_op("relabel;from=?5Q;to=?5X")], "AAAA")
    g = open(d + "/g.rnx").read().split("\n")
    chk("C5X" in g[1] and "L5X" in g[1] and "C5Q" not in g[1] and g[5:] == (hdr + body)[5:] + [""], "relabel")
    # 5: a slip process adds whole cycles to the phase, cumulatively
    rewrite_rinex(src, d + "/h.rnx", [parse_op("slip;types=L5?;rate=3600;max=1;seed=2")], "AAAA")
    h = open(d + "/h.rnx").read().split("\n")
    steps = [float(h[5 + 4 * k][3 + 80:3 + 94]) - 0.7e8 for k in range(4)]
    chk(all(abs(s - round(s)) < 1e-3 for s in steps) and steps[0] == 0.0 and any(abs(s) >= 1 for s in steps[1:]),
        f"integer slips {steps}")
    # 6: truncation
    rewrite_rinex(src, d + "/i.rnx", [parse_op("strip;types=?5?")], "AAAA", hours=1.5 / 60.0)
    chk(sum(1 for x in open(d + "/i.rnx").read().split("\n") if x.startswith(">")) == 2, "truncate at the hour mark")
    # 7: holes: a phase-only dropout inside an arc deletes the satellite's record and fixes the count
    hb = list(hdr + body)
    full = rec("G03", [2.0e7 + 1, 2.0e7 + 1, 2.0e7 + 1, 1.0e8, 0.8e8, 0.7e8])
    hb[4 + 5] = full[:3 + 48] + " " * 16 + full[3 + 64:]          # epoch 2: G03 without its L1C
    open(d + "/j.rnx", "w", newline="\n").write("\n".join(hb) + "\n")
    nh = rewrite_rinex(d + "/j.rnx", d + "/k.rnx",
                       [dict(parse_op("holes;bands=12;window=3"), _prio=["L1C", "L2W"])], "AAAA")
    k = open(d + "/k.rnx").read().split("\n")
    chk(nh == 1 and k[8].startswith("> 2024 05 08 00 01") and k[8][32:35] == "  2" and not k[9].startswith("G03"),
        f"holes {nh} {k[8]!r}")
    chk(sum(1 for x in k if x.startswith("G03")) == 3 and sum(1 for x in k if x.startswith("G05")) == 4, "holes scope")
    n_mid = rewrite_rinex(d + "/j.rnx", d + "/k2.rnx",
                          [dict(parse_op("holes;bands=12;window=3;where=mid"), _prio=["L1C", "L2W"])], "AAAA")
    n_edge = rewrite_rinex(d + "/j.rnx", d + "/k3.rnx",
                           [dict(parse_op("holes;bands=12;window=3;where=edge"), _prio=["L1C", "L2W"])], "AAAA")
    chk(n_mid == 1 and n_edge == 0, f"holes where: mid {n_mid} edge {n_edge}")
    n_c0 = rewrite_rinex(d + "/j.rnx", d + "/k4.rnx",
                         [dict(parse_op("holes;bands=12;where=causal;keep=0"), _prio=["L1C", "L2W"])], "AAAA")
    n_c3 = rewrite_rinex(d + "/j.rnx", d + "/k5.rnx",
                         [dict(parse_op("holes;bands=12;where=causal;keep=3"), _prio=["L1C", "L2W"])], "AAAA")
    chk(n_c0 == 1 and n_c3 == 0, f"holes causal: keep=0 {n_c0} keep=3 {n_c3}")
    # 9: primaryonly keeps one tracking attribute per band
    hp = list(hdr)
    hp[1] = "G    8 C1C C1W C2W C2L L1C L1W L2W L2L                      SYS / # / OBS TYPES"
    open(d + "/q.rnx", "w", newline="\n").write("\n".join(hp + ["> 2024 05 08 00 00 00.0000000  0  1",
                                                 rec("G03", [1, 2, 3, 4, 5, 6, 7, 8])]) + "\n")
    rewrite_rinex(d + "/q.rnx", d + "/r.rnx", [dict(parse_op("primaryonly;bands=12"), _prio=["L1W", "L1C", "L2W", "L2L"])], "AAAA")
    r = open(d + "/r.rnx").read().split("\n")
    chk(r[1].startswith("G    4 C1W C2W L1W L2W") and r[5] == rec("G03", [2, 3, 6, 7]).rstrip(), f"primaryonly {r[1]!r}")
    # 8: dropslip: the listed types vanish for `len` epochs and the phases return stepped by whole cycles
    long_body = []
    for e in range(12):
        long_body.append(f"> 2024 05 08 00 {e:02d} 00.0000000  0  1")
        long_body.append(rec("G03", [2.0e7, 2.0e7, 2.0e7, 1.0e8, 0.8e8, 0.7e8]))
    open(d + "/m.rnx", "w", newline="\n").write("\n".join(hdr + long_body) + "\n")
    rewrite_rinex(d + "/m.rnx", d + "/n.rnx", [parse_op("dropslip;types=L1?,L2?,C2?;rate=40;len=2;max=9;seed=5")], "AAAA")
    g = [x for x in open(d + "/n.rnx").read().split("\n") if x.startswith("G03")]
    blank = [k for k, x in enumerate(g) if not x.ljust(99)[3 + 48:3 + 62].strip()]
    chk(len(blank) >= 2 and all(x.ljust(99)[3:3 + 14].strip() and x.ljust(99)[3 + 80:3 + 94].strip() for x in g),
        f"dropslip keeps C1C and L5Q, blanks L1C at {blank}")
    first = next(k for k in range(blank[0] + 1, len(g)) if g[k].ljust(99)[3 + 48:3 + 62].strip())
    after = [float(g[first][3 + 48:3 + 62]) - 1.0e8]
    chk(after and abs(after[0]) >= 1 and abs(after[0] - round(after[0])) < 1e-3, f"dropslip integer step {after}")
    # 10: card RXP.  A blank-padded number ("G 3") is selected as G03 and keyed as
    #     G03, while the record's own three bytes are written back untouched.
    pad_b, bln_b = [], []
    for e in range(4):
        ep = f"> 2024 05 08 00 {e:02d} 00.0000000  0  2"
        vals3 = [2.0e7 + e, 2.0e7 + e, 2.0e7 + e, 1.0e8, 0.8e8, 0.7e8]
        vals17 = [2.1e7, 2.1e7, 2.1e7, 1.1e8, 0.9e8, 0.8e8]
        pad_b += [ep, rec("G03", vals3), rec("G17", vals17)]
        bln_b += [ep, rec("G 3", vals3), rec("G17", vals17)]
    open(d + "/s_pad.rnx", "w", newline="\n").write("\n".join(hdr + pad_b) + "\n")
    open(d + "/s_bln.rnx", "w", newline="\n").write("\n".join(hdr + bln_b) + "\n")
    rewrite_rinex(d + "/s_bln.rnx", d + "/t_bln.rnx", [parse_op("strip;types=?5?;sats=G03")], "AAAA")
    t = open(d + "/t_bln.rnx").read().split("\n")
    chk(t[5][:3] == "G 3", f"blank id written back verbatim {t[5][:3]!r}")
    chk(t[5][3 + 32:3 + 46].strip() == "" and t[5][3 + 80:3 + 94].strip() == "",
        "blank-padded G 3 selected by sats=G03")
    chk(t[6] == bln_b[2].rstrip(), "G17 untouched")
    # The draw key is the canonical id, so the same satellite gets the same slips
    # whichever way its file writes the number.
    rewrite_rinex(d + "/s_pad.rnx", d + "/u_pad.rnx", [parse_op("slip;types=L5?;sats=G03;rate=3600;max=3;seed=4")], "AAAA")
    rewrite_rinex(d + "/s_bln.rnx", d + "/u_bln.rnx", [parse_op("slip;types=L5?;sats=G03;rate=3600;max=3;seed=4")], "AAAA")
    up = [x[3:] for x in open(d + "/u_pad.rnx").read().split("\n")]
    ub = [x[3:] for x in open(d + "/u_bln.rnx").read().split("\n")]
    steps = [float(ub[5 + 3 * k][80:94]) - 0.7e8 for k in range(4)]
    chk(up == ub and any(abs(s) >= 1 for s in steps), f"blank-padded draw matches the padded twin {steps}")
    # 11: card EV7.  A windowed strip acts inside the window, inclusive at both edges,
    #     and nowhere else; it keeps the header even with sats=all, and leaves the
    #     un-windowed path unchanged.  The bed epochs are 2024-05-08 00:00 .. 00:03, a
    #     Wednesday, so TOW 259200 + 60*e.
    chk(abs(epoch_tow(["2024", "05", "08", "05", "22", "00.0000000"]) - 278520.0) < 1e-6,
        "epoch_tow of 2024-129 05:22:00 is TOW 278520")
    rewrite_rinex(src, d + "/w.rnx", [parse_op("strip;types=?5?;tow_from=259260;tow_to=259320")], "AAAA")
    w = open(d + "/w.rnx").read().split("\n")
    chk(w[1] == hdr[1], "windowed strip keeps the header even with sats=all")
    g5 = [k for k, x in enumerate(w) if x.startswith("G03")]
    blanked = [w[k].ljust(99)[3 + 32:3 + 46].strip() == "" for k in g5]
    chk(blanked == [False, True, True, False], f"window honoured at both edges {blanked}")
    chk(w[g5[0]] == body[1].rstrip() and w[g5[3]] == body[13].rstrip(), "outside the window untouched")
    chk(all(w[k].ljust(99)[3 + 80:3 + 94].strip() == "" for k in g5[1:3])
        and all(x.ljust(99)[3:3 + 14].strip() for x in w if x.startswith("G03")), "windowed strip hits every ?5? type")
    chk([w[k] for k, x in enumerate(w) if x.startswith("E01")] == [body[3 + 4 * j].rstrip() for j in range(4)],
        "other system untouched by a windowed strip")
    # an open-ended window, a satellite subset, and the no-window twin byte-identical to test 1
    rewrite_rinex(src, d + "/w2.rnx", [parse_op("strip;types=?5?;sats=G03;tow_from=259320")], "AAAA")
    w2 = open(d + "/w2.rnx").read().split("\n")
    g5b = [k for k, x in enumerate(w2) if x.startswith("G03")]
    chk([w2[k].ljust(99)[3 + 32:3 + 46].strip() == "" for k in g5b] == [False, False, True, True],
        "tow_from alone is open-ended to the right")
    chk([w2[k] for k, x in enumerate(w2) if x.startswith("G05")] == [body[2 + 4 * j].rstrip() for j in range(4)],
        "another satellite untouched inside the window")
    rewrite_rinex(src, d + "/w3.rnx", [parse_op("strip;types=?5?")], "AAAA")
    chk(open(d + "/w3.rnx").read() == open(d + "/b.rnx").read(), "no window: byte-for-byte the old path")
    # 12: card SCC.  `clone` adds an observation type as a noisy copy, the header count
    #     and its continuation lines are rebuilt, a blank source stays blank, the
    #     LLI / signal-strength digits are copied, and a later op sees the new column.
    rewrite_rinex(src, d + "/x.rnx", [parse_op("clone;from=C1C;to=C1W;noise=0.3;seed=7")], "AAAA")
    x = open(d + "/x.rnx").read().split("\n")
    chk(x[1].startswith("G    7 C1C C2W C5Q L1C L2W L5Q C1W"), f"clone header {x[1]!r}")
    chk(x[2] == hdr[2], "the cloned system's block did not displace another system's")
    g3 = x[5].ljust(3 + 16 * 7)
    chk(len(x[5].rstrip()) == 3 + 16 * 7, f"clone appends one 16-char field {len(x[5].rstrip())}")
    off, dv = 3 + 16 * 6, float(g3[3 + 16 * 6:3 + 16 * 6 + 14]) - 2.0e7
    chk(abs(dv) > 1e-4 and abs(dv) < 3.0, f"clone value is the source plus noise {dv}")
    chk(g3[off + 14:off + 16] == " 7", "clone copies the LLI / signal-strength digits")
    chk(x[5][3:3 + 16] == body[1][3:3 + 16], "the clone SOURCE column is untouched")
    # deterministic, and keyed on the epoch (so the noise is white, not a constant)
    rewrite_rinex(src, d + "/x2.rnx", [parse_op("clone;from=C1C;to=C1W;noise=0.3;seed=7")], "AAAA")
    chk(open(d + "/x2.rnx").read() == open(d + "/x.rnx").read(), "clone deterministic")
    per_ep = [float(x[5 + 4 * k].ljust(3 + 16 * 7)[3 + 16 * 6:3 + 16 * 6 + 14]) - (2.0e7 + k)
              for k in range(4)]
    chk(len(set(round(v, 6) for v in per_ep)) == 4, f"clone noise is per epoch {per_ep}")
    rewrite_rinex(src, d + "/x3.rnx", [parse_op("clone;from=C1C;to=C1W;noise=0.3;seed=8")], "AAAA")
    chk(open(d + "/x3.rnx").read() != open(d + "/x.rnx").read(), "clone seed changes the draw")
    # a blank source stays blank
    src_gap = [ln for ln in hdr + body]
    src_gap[5] = body[1][:3] + " " * 16 + body[1][3 + 16:]
    open(d + "/y.rnx", "w", newline="\n").write("\n".join(src_gap) + "\n")
    rewrite_rinex(d + "/y.rnx", d + "/y2.rnx", [parse_op("clone;from=C1C;to=C1W;noise=0.3;seed=7")], "AAAA")
    y = open(d + "/y2.rnx").read().split("\n")
    chk(y[5].ljust(3 + 16 * 7)[3 + 16 * 6:3 + 16 * 6 + 14].strip() == "", "blank source stays blank")
    chk(y[6].ljust(3 + 16 * 7)[3 + 16 * 6:3 + 16 * 6 + 14].strip() != "", "the next record still clones")
    # a later op acts on the cloned column, and only on it
    two = [parse_op("clone;from=C1C;to=C1W;noise=0;seed=7"),
           parse_op("bias;types=C1W;per=sat;sigma=0.5;seed=12")]
    rewrite_rinex(src, d + "/z.rnx", two, "AAAA")
    z = open(d + "/z.rnx").read().split("\n")
    inj = [float(z[5 + 4 * k].ljust(3 + 16 * 7)[3 + 16 * 6:3 + 16 * 6 + 14]) - (2.0e7 + k)
           for k in range(4)]
    chk(len(set(round(v, 6) for v in inj)) == 1 and abs(inj[0]) > 1e-4,
        f"a bias on the clone is one constant per satellite {inj}")
    chk(z[5][3:3 + 16] == body[1][3:3 + 16], "the bias did not reach the source column")
    # `draws` reproduces that constant from the spec alone, op index included.
    # The tolerance is the file's: RINEX writes F14.3, so an injected truth read back
    # out of the file is quantized to the millimetre.
    got = draw("12", 0, "bias", "G03").gauss(0.0, 0.5)
    chk(abs(got - inj[0]) < 1e-3, f"draws key matches the injected constant {got} vs {inj[0]}")
    # the clone is not a record op, so it does not shift a following op's index
    chk([op["op"] for op in two if op["op"] not in ("relabel", "holes", "primaryonly", "clone")]
        == ["bias"], "clone takes no record-op index")
    # header continuation: 13 types per line, so a 14th opens a second line
    hc = list(hdr)
    hc[1] = ("G   13 C1C C2W C5Q L1C L2W L5Q C1X C1L C2L C5X L1X L1L L2L").ljust(60) + LABEL
    open(d + "/c13.rnx", "w", newline="\n").write("\n".join(
        hc + ["> 2024 05 08 00 00 00.0000000  0  1", rec("G03", list(range(1, 14)))]) + "\n")
    rewrite_rinex(d + "/c13.rnx", d + "/c14.rnx", [parse_op("clone;from=C1C;to=C1W;noise=0;seed=7")], "AAAA")
    c14 = open(d + "/c14.rnx").read().split("\n")
    chk(c14[1].startswith("G   14 C1C") and c14[2].startswith("       C1W")
        and c14[2][60:].strip() == LABEL, f"continuation line {c14[1]!r} / {c14[2]!r}")
    # 13: card UPO.  `ecc` writes the eccentricity into ANTENNA: DELTA H/E/N (inserting
    #     the record when the file has none), leaves every observation untouched, and
    #     lowers the configured coordinate by the same vector, so that the estimator's
    #     own marker -> ARP reduction returns it to where it started.
    he = list(hdr)
    he.insert(1, "        0.0000        0.0000        0.0000                  ANTENNA: DELTA H/E/N")
    open(d + "/ec0.rnx", "w", newline="\n").write("\n".join(he + body) + "\n")
    rewrite_rinex(d + "/ec0.rnx", d + "/ec1.rnx", [parse_op("ecc;stations=AAAA;h=2.0;e=0.25;n=-0.5")], "AAAA")
    e1 = open(d + "/ec1.rnx").read().split("\n")
    dl = [x for x in e1 if x[60:].strip() == "ANTENNA: DELTA H/E/N"]
    chk(len(dl) == 1 and dl[0][:42] == "%14.4f%14.4f%14.4f" % (2.0, 0.25, -0.5), f"ecc header {dl!r}")
    chk([x for x in e1 if x.startswith(("G03", "G05", "E01"))] == [b for b in body if b[:1] != ">"],
        "ecc leaves every observation record untouched")
    chk([x for x in e1 if x.startswith(">")] == [b for b in body if b[:1] == ">"],
        "ecc leaves every epoch header untouched")
    # the record is inserted in the header when the file carries none
    rewrite_rinex(src, d + "/ec2.rnx", [parse_op("ecc;stations=AAAA;h=1.5")], "AAAA")
    e2 = open(d + "/ec2.rnx").read().split("\n")
    k_rec = [k for k, x in enumerate(e2) if x[60:].strip() == "ANTENNA: DELTA H/E/N"]
    k_end = [k for k, x in enumerate(e2) if x[60:].strip() == "END OF HEADER"]
    chk(len(k_rec) == 1 and k_rec[0] < k_end[0], f"ecc inserts the record in the header {k_rec}")
    chk(e2[k_rec[0]][:42] == "%14.4f%14.4f%14.4f" % (1.5, 0.0, 0.0), f"ecc default e/n zero {e2[k_rec[0]]!r}")
    chk(len(e2) == len(hdr + body) + 2, f"ecc adds exactly one line {len(e2)}")
    # the configured coordinate goes down by h, and the estimator's markerToArp
    # (the same rotation, opposite sign, at the lowered point) returns it to within
    # the O(|ecc|^2/R) closure of a single-shot inverse
    pos = [4194423.4920, 1162703.0403, 4647245.6154]          # GRAZ00AUT
    hen = (1.9640, 0.0, 0.0)
    mk = lower_to_marker(pos, hen)
    lat, lon, h0 = ecef_to_llh(*pos)
    _, _, h1 = ecef_to_llh(*mk)
    chk(abs((h0 - h1) - hen[0]) < 1e-6, f"ecc lowers the coordinate by h {h0 - h1}")
    la, lo, _ = ecef_to_llh(*mk)
    dd = enu_to_ecef((hen[1], hen[2], hen[0]), la, lo)         # markerToArp, at the marker
    back = [mk[k] + dd[k] for k in range(3)]
    chk(max(abs(back[k] - pos[k]) for k in range(3)) < 1e-5,
        f"markerToArp of the lowered coordinate returns the original {back} vs {pos}")
    # a three-component vector lands on up / east / north, in that header order
    mk3 = lower_to_marker(pos, (2.0, 0.25, -0.5))
    la3, lo3, _ = ecef_to_llh(*pos)
    se, ce, sl, cl = math.sin(lo3), math.cos(lo3), math.sin(la3), math.cos(la3)
    dv = (pos[0] - mk3[0], pos[1] - mk3[1], pos[2] - mk3[2])
    enu = (-se * dv[0] + ce * dv[1],
           -sl * ce * dv[0] - sl * se * dv[1] + cl * dv[2],
           cl * ce * dv[0] + cl * se * dv[1] + sl * dv[2])
    chk(abs(enu[2] - 2.0) < 1e-6 and abs(enu[0] - 0.25) < 1e-6 and abs(enu[1] + 0.5) < 1e-6,
        f"ecc uses RINEX (H, E, N) order {enu}")
    # an ecc op is structural: it takes no record-op index and does not shift a bias
    chk([op["op"] for op in [parse_op("ecc;stations=AAAA;h=1"), parse_op("bias;types=C1C;sigma=1;seed=3")]
         if op["op"] not in ("relabel", "holes", "primaryonly", "clone", "ecc")] == ["bias"],
        "ecc takes no record-op index")
    try:
        parse_op("ecc;h=1.0")
        chk(False, "ecc with stations=all must be refused")
    except AssertionError as ex:
        chk("ecc must name its stations" in str(ex), f"ecc stations=all refused {ex}")
    # 14: card SID phase 6a, a phase clone.  The field is in cycles while every
    #     magnitude is in metres, so the injected constants must come back divided by
    #     the wavelength; the per-station and per-satellite constants are constant over
    #     epochs and differ between satellites; and a code clone carries no constants,
    #     so card SCC's spec still gives an exact copy plus its noise.
    L1 = FREQ["G"]["1"] / C                                   # cycles per metre at L1
    rewrite_rinex(src, d + "/p.rnx", [parse_op("clone;from=L1C;to=L1W;noise=0;seed=5")], "AAAA")
    p = open(d + "/p.rnx").read().split("\n")
    chk(p[1].startswith("G    7 C1C C2W C5Q L1C L2W L5Q L1W"), f"phase clone header {p[1]!r}")

    def col7(line):
        return float(line.ljust(3 + 16 * 7)[3 + 16 * 6:3 + 16 * 6 + 14])

    g3 = [col7(p[5 + 4 * k]) - 1.0e8 for k in range(4)]        # G03, four epochs
    g5 = [col7(p[6 + 4 * k]) - 1.1e8 for k in range(4)]        # G05, four epochs
    chk(max(g3) - min(g3) < 1e-3 and max(g5) - min(g5) < 1e-3,
        f"a noiseless phase clone is constant over epochs {g3} {g5}")
    chk(abs(g3[0] - g5[0]) > 1e-3, f"the per-satellite constant differs by satellite {g3[0]} {g5[0]}")
    rx = draw("5", "clone_rx", "L1W", "AAAA").gauss(0.0, 0.03)
    s3 = draw("5", "clone_sat", "L1W", "G03").gauss(0.0, 0.05)
    chk(abs(g3[0] - (rx + s3) * L1) < 1e-2,
        f"the phase clone is the two constants in cycles {g3[0]} vs {(rx + s3) * L1}")
    chk(abs(g3[0] - (rx + s3)) > 1e-3,
        f"the phase clone converts metres to cycles {g3[0]} vs the raw metre value {rx + s3}")
    # a different station draws a different receiver constant, the same satellite one
    rewrite_rinex(src, d + "/p2.rnx", [parse_op("clone;from=L1C;to=L1W;noise=0;seed=5")], "BBBB")
    p2 = open(d + "/p2.rnx").read().split("\n")
    rx2 = draw("5", "clone_rx", "L1W", "BBBB").gauss(0.0, 0.03)
    chk(abs((col7(p2[5]) - 1.0e8) - (rx2 + s3) * L1) < 1e-2, "the receiver constant is per station")
    chk(abs(col7(p2[5]) - col7(p[5])) > 1e-3, "two stations get different receiver constants")
    # the sigmas are steerable, and zero sigmas give a pure copy
    rewrite_rinex(src, d + "/p3.rnx",
                  [parse_op("clone;from=L1C;to=L1W;noise=0;seed=5;rx_sigma=0;sat_sigma=0")], "AAAA")
    chk(abs(col7(open(d + "/p3.rnx").read().split("\n")[5]) - 1.0e8) < 1e-6,
        "zero sigmas make a phase clone an exact copy")
    # noise is in metres too, and is per epoch
    rewrite_rinex(src, d + "/p4.rnx",
                  [parse_op("clone;from=L1C;to=L1W;noise=0.002;seed=5;rx_sigma=0;sat_sigma=0")], "AAAA")
    p4 = open(d + "/p4.rnx").read().split("\n")
    nz = [col7(p4[5 + 4 * k]) - 1.0e8 for k in range(4)]
    chk(len(set(round(v, 6) for v in nz)) == 4, f"phase clone noise is per epoch {nz}")
    chk(max(abs(v) for v in nz) < 0.02 * L1 + 1e-6, f"phase clone noise is metres, not cycles {nz}")
    # a code clone is untouched by all of this (card SCC's own spec)
    rewrite_rinex(src, d + "/p5.rnx", [parse_op("clone;from=C1C;to=C1W;noise=0;seed=7")], "AAAA")
    chk(abs(col7(open(d + "/p5.rnx").read().split("\n")[5]) - 2.0e7) < 1e-6,
        "a noiseless code clone stays an exact copy (no constants)")
    # 15: card GAL, Galileo ops.  A relabel on the E block renames only the E types;
    #     a later per-satellite bias on the relabelled name lands on that column with
    #     one constant per satellite, identical at every station and equal to what
    #     `draws` prints; an op before the relabel still sees the old name; a phase op
    #     on an E type converts with the Galileo carrier; ops naming two systems for
    #     one file are refused; and the consumer is reached by name with consumer=1.
    he = [hdr[0], hdr[1], "E    4 C1C L1C C5Q L5Q".ljust(60) + LABEL, hdr[3]]
    ebody = []
    for e in range(3):
        ebody.append(f"> 2024 05 08 00 {e:02d} 00.0000000  0  3")
        ebody += [rec("G03", [2.0e7, 2.0e7, 2.0e7, 1.0e8, 0.8e8, 0.7e8]),
                  rec("E02", [2.3e7, 1.2e8, 2.3e7, 0.9e8]),
                  rec("E07", [2.4e7, 1.3e8, 2.4e7, 0.95e8])]
    open(d + "/ge.rnx", "w", newline="\n").write("\n".join(he + ebody) + "\n")
    gal_ops = [parse_op("relabel;sys=E;from=C1C;to=C1X"), parse_op("relabel;sys=E;from=L1C;to=L1X"),
               parse_op("relabel;sys=E;from=C5Q;to=C5X"), parse_op("relabel;sys=E;from=L5Q;to=L5X"),
               parse_op("bias;sys=E;types=C1X;per=sat;sigma=0.05;seed=71"),
               parse_op("bias;sys=E;types=C5X;per=sat;sigma=0.05;seed=72")]
    rewrite_rinex(d + "/ge.rnx", d + "/ge_a.rnx", [dict(o) for o in gal_ops], "AAAA")
    rewrite_rinex(d + "/ge.rnx", d + "/ge_b.rnx", [dict(o) for o in gal_ops], "BBBB")
    ga = open(d + "/ge_a.rnx").read().split("\n")
    chk(ga[1] == he[1], "an E op leaves the G type block untouched")
    chk(ga[2].startswith("E    4 C1X L1X C5X L5X") and ga[2][60:].strip() == LABEL,
        f"E relabel header {ga[2]!r}")
    chk([x for x in ga if x.startswith("G03")] == [b for b in ebody if b.startswith("G03")],
        "an E op leaves the G records untouched")

    def ecol(line, k):
        return float(line.ljust(3 + 16 * 4)[3 + 16 * k:3 + 16 * k + 14])

    e02 = [x for x in ga if x.startswith("E02")]
    e07 = [x for x in ga if x.startswith("E07")]
    b1_02 = [ecol(x, 0) - 2.3e7 for x in e02]
    b5_02 = [ecol(x, 2) - 2.3e7 for x in e02]
    b1_07 = [ecol(x, 0) - 2.4e7 for x in e07]
    chk(len(b1_02) == 3 and max(b1_02) - min(b1_02) < 1e-6 and abs(b1_02[0]) > 1e-4,
        f"a per-satellite C1X constant, the same every epoch {b1_02}")
    chk(abs(b1_02[0] - b1_07[0]) > 1e-4, f"the C1X constant differs by satellite {b1_02[0]} {b1_07[0]}")
    chk(abs(b5_02[0] - b1_02[0]) > 1e-4, f"C1X and C5X draw independent constants {b1_02[0]} {b5_02[0]}")
    chk([ecol(x, 1) for x in e02] == [1.2e8] * 3 and [ecol(x, 3) for x in e02] == [0.9e8] * 3,
        "the phase columns carry no code bias")
    chk(abs(b1_02[0] - draw("71", 0, "bias", "E02").gauss(0.0, 0.05)) < 1e-3,
        "the C1X constant is the draws key (op index 0)")
    chk(abs(b5_02[0] - draw("72", 1, "bias", "E02").gauss(0.0, 0.05)) < 1e-3,
        "the C5X constant is the draws key (op index 1)")
    gb = open(d + "/ge_b.rnx").read().split("\n")
    chk([x for x in gb if x.startswith("E")] == [x for x in ga if x.startswith("E")],
        "a per-satellite constant is the same at every station")
    rewrite_rinex(d + "/ge.rnx", d + "/ge_c.rnx",
                  [parse_op("bias;sys=E;types=C1C;per=sat;sigma=0.05;seed=71"),
                   parse_op("relabel;sys=E;from=C1C;to=C1X")], "AAAA")
    gc = open(d + "/ge_c.rnx").read().split("\n")
    chk(gc[2].startswith("E    4 C1X L1C C5Q L5Q")
        and abs(ecol([x for x in gc if x.startswith("E02")][0], 0) - 2.3e7 - b1_02[0]) < 1e-3,
        "an op before the relabel sees the old name")
    rewrite_rinex(d + "/ge.rnx", d + "/ge_d.rnx",
                  [parse_op("bias;sys=E;types=L5Q;per=sat;sigma=0.05;seed=9")], "AAAA")
    gd = [x for x in open(d + "/ge_d.rnx").read().split("\n") if x.startswith("E02")]
    m5 = draw("9", 0, "bias", "E02").gauss(0.0, 0.05)
    chk(abs((ecol(gd[0], 3) - 0.9e8) - m5 * FREQ["E"]["5"] / C) < 2e-3,
        f"an E phase op converts metres with the E5a carrier {ecol(gd[0], 3) - 0.9e8} vs {m5}")
    try:
        rewrite_rinex(d + "/ge.rnx", d + "/ge_e.rnx",
                      [parse_op("relabel;sys=E;from=C1C;to=C1X"), parse_op("strip;types=?5?")], "AAAA")
        chk(False, "ops naming two systems for one file must be refused")
    except AssertionError as ex:
        chk("same sys=" in str(ex), f"mixed systems refused {ex}")
    cons_op = parse_op("relabel;sys=E;from=C1C;to=C1X;stations=SZZ000SIM;consumer=1")
    every2 = parse_op("relabel;sys=E;from=C1C;to=C1X;stations=every:2")
    chk(file_selected(cons_op, -1, "SZZ000SIM", []), "the consumer is reached by name with consumer=1")
    chk(not file_selected(every2, -1, "SZZ000SIM", []), "every:N does not reach the consumer")
    chk(not file_selected(cons_op, 2, "S03000SIM", []), "a consumer op does not reach a roster station")
    chk(file_selected(every2, 2, "S03000SIM", []) and not file_selected(every2, 29, "S30000SIM", []),
        "every:2 selects the even roster indices")
    # `make` refuses a --set key the config loader does not read, before it writes any file
    # (a key it ignores would make the arm its base), and applies the keys it reads, among them
    # the closed-loop consumer station that the census scripts set.
    global RUNS
    runs0, RUNS = RUNS, d + "/runs"
    try:
        base = d + "/base.json"
        json.dump({"network": {"stations": [], "start_offset_hours": 0.0}}, open(base, "w"))

        def make(tag, sets, allow=None):
            a = argparse.Namespace(base=base, tag=tag, hours=None, set=sets, drop_station=None, rinex=None,
                                   allow_unread=allow)
            with contextlib.redirect_stdout(io.StringIO()):
                cmd_make(a)
        try:
            make("bad", ["network.start_offset_hours=1", "network.no_such_knob_xyz=true"])
            chk(False, "make must refuse a key the loader does not read")
        except SystemExit as ex:
            chk("network.no_such_knob_xyz" in str(ex) and "start_offset_hours" not in str(ex),
                f"the refusal names only the unread key: {ex}")
            chk("--allow-unread" in str(ex), "the refusal says how to let a key through")
        chk(not os.path.exists(RUNS + "/_rap_bad"), "a refused arm writes no directory")
        # The closed-loop ionosphere keys are read by a loader helper below the section object: a real one
        # passes without --allow-unread, a mistyped one is refused.
        try:
            make("badiono", ["network.closed_loop.iono_file_test_k=3", "network.closed_loop.iono_file_tset_k=3"])
            chk(False, "make must refuse a mistyped closed-loop iono key")
        except SystemExit as ex:
            chk("network.closed_loop.iono_file_tset_k" in str(ex) and "iono_file_test_k" not in str(ex),
                f"the refusal names only the mistyped iono key: {ex}")
        make("goodiono", ["network.closed_loop.iono_file=true", "network.closed_loop.iono_file_test_k=3"])
        chk(json.load(open(RUNS + "/_rap_goodiono/arm.json"))["network"]["closed_loop"]["iono_file_test_k"] == 3,
            "make applies a closed-loop iono key without --allow-unread")
        make("good", ["network.start_offset_hours=1", "network.closed_loop.station.name=ABCD00XYZ"])
        arm = json.load(open(RUNS + "/_rap_good/arm.json"))
        chk(arm["network"]["start_offset_hours"] == 1 and arm["network"]["closed_loop"]["station"]["name"]
            == "ABCD00XYZ", "make applies the keys the loader reads")
        chk("allow_unread" not in json.load(open(RUNS + "/_rap_good/rapid.json")),
            "an arm made without the flag has the record it always had")
        # A user start (a replay arm) takes the parsed-product cache when its base lacks the key; a base that
        # carries the key either way, a caller's --set and a network arm keep what they have.
        chk("files" not in json.load(open(RUNS + "/_rap_good/arm.json")), "a network arm takes no cache key")
        replay = {"network": {"stations": [], "start_offset_hours": 0.0,
                              "closed_loop": {"replay_products_path": d + "/net/products.txt"}}}
        for name, extra in (("rp_none", {}), ("rp_false", {"files": {"enable_product_parse_cache": False}})):
            json.dump({**replay, **extra}, open(d + f"/{name}.json", "w"))
        for tag, b, sets in (("rp_a", "rp_none", []), ("rp_b", "rp_false", []),
                             ("rp_c", "rp_none", ["files.enable_product_parse_cache=false"])):
            with contextlib.redirect_stdout(io.StringIO()) as out:
                cmd_make(argparse.Namespace(base=d + f"/{b}.json", tag=tag, hours=None, set=sets, drop_station=None,
                                            rinex=None, allow_base_departure=True))   # made-up base d/net
            arm = json.load(open(RUNS + f"/_rap_{tag}/arm.json"))
            prov = json.load(open(RUNS + f"/_rap_{tag}/rapid.json"))
            cache = (arm.get("files") or {}).get("enable_product_parse_cache")
            if tag == "rp_a":
                chk(cache is True and prov.get("product_parse_cache_set_for_replay") is True
                    and PARSE_CACHE_KEY in out.getvalue(), "a replay arm whose base lacks the key takes it, said once")
            else:
                chk(cache is False and "product_parse_cache_set_for_replay" not in prov,
                    f"{tag}: a base's or a caller's value of the key is kept")
        # The keys the loader reads without a whole literal: the fixed-cycle block (a prefix
        # constant, the live case of the network gate set), a process-noise class (a class
        # table) and a logger name (a free-form table).
        make("tables", ["network.ambiguity_resolution.fixed_cycles.fold=emit",
                        "network.ambiguity_resolution.fixed_cycles.source=epoch",
                        "network.process_noise.sat_clock=0.02", "logging.levels.kalman_filter=debug"])
        arm = json.load(open(RUNS + "/_rap_tables/arm.json"))
        chk(arm["network"]["ambiguity_resolution"]["fixed_cycles"]["fold"] == "emit"
            and arm["network"]["process_noise"]["sat_clock"] == 0.02
            and arm["logging"]["levels"]["kalman_filter"] == "debug",
            "make applies the fixed-cycle, process-noise and logger-level keys")
        # A key the check cannot see is let through by name, and only that key; the record lists it.
        try:
            make("two", ["network.no_such_knob_xyz=true", "network.no_such_knob_abc=true"],
                 allow=["network.no_such_knob_xyz"])
            chk(False, "a key that is not allowed must still be refused")
        except SystemExit as ex:
            chk("network.no_such_knob_abc" in str(ex) and "network.no_such_knob_xyz" not in str(ex),
                f"--allow-unread lets through only the key it names: {ex}")
        make("allowed", ["network.no_such_knob_xyz=true"], allow=["network.no_such_knob_xyz"])
        rec = json.load(open(RUNS + "/_rap_allowed/rapid.json"))
        chk(rec["allow_unread"] == ["network.no_such_knob_xyz"], "the record lists the key that was allowed")
        # Thread count: both keys default to 4, --threads states another count, a key set with --set wins.
        arm = json.load(open(RUNS + "/_rap_good/arm.json"))
        chk(arm["processing"]["eigen_threads"] == 4 and arm["network"]["parallel_max_threads"] == 4,
            "both thread keys default to 4")
        a = argparse.Namespace(base=base, tag="thr", hours=None, set=["processing.eigen_threads=2"], drop_station=None,
                               rinex=None, allow_unread=None, threads=8)
        with contextlib.redirect_stdout(io.StringIO()):
            cmd_make(a)
        arm = json.load(open(RUNS + "/_rap_thr/arm.json"))
        chk(arm["processing"]["eigen_threads"] == 2 and arm["network"]["parallel_max_threads"] == 8,
            "--threads states the count of a key --set does not name; a key set with --set wins")
        # The simulator's early start: a simulator network arm starting inside the first 30 minutes is refused
        # unless --allow-early-sim-start says it is meant or the set itself starts clean; 0.504167 passes; a replay arm made
        # from a network arm takes offset 0 (its products start at the run's start) and is not refused; a replay
        # made from a replay keeps its offset (the user's own join).
        sbase = d + "/sbase.json"
        json.dump({"network": {"stations": [{"name": "S01000SIM"}, {"name": "S02000SIM"}],
                               "start_offset_hours": 0.504167, "closed_loop": {}}}, open(sbase, "w"))
        s0 = d + "/s0.json"
        json.dump({"network": {"stations": [{"name": "S01000SIM"}], "closed_loop": {}}}, open(s0, "w"))

        def smake(tag, b, sets=None, early=False, allow_base=False):
            a = argparse.Namespace(base=b, tag=tag, hours=None, set=sets, drop_station=None, rinex=None,
                                   allow_unread=None, allow_early_sim_start=early, allow_base_departure=allow_base)
            with contextlib.redirect_stdout(io.StringIO()):
                cmd_make(a)
        try:
            smake("early", s0)
            chk(False, "a simulator arm starting inside the first 30 minutes must be refused")
        except SystemExit as ex:
            chk("first 30 minutes" in str(ex) and "--allow-early-sim-start" in str(ex), f"the refusal says why: {ex}")
        chk(not os.path.exists(RUNS + "/_rap_early"), "a refused simulator arm writes no directory")
        for tag, products, passes in (("whole", {"exact_epoch_time": True, "adjacent_days": True}, True),
                                      ("half", {"exact_epoch_time": True}, False)):
            os.makedirs(f"{d}/{tag}/S01000SIM")
            json.dump({"products": products}, open(f"{d}/{tag}/_child_S01000SIM.json", "w"))
            st = {"name": "S01000SIM", "rinex_path": f"{d}/{tag}/S01000SIM/o.rnx"}
            json.dump({"network": {"stations": [st], "closed_loop": {}}}, open(f"{d}/{tag}.json", "w"))
            try:
                smake(f"early_{tag}", f"{d}/{tag}.json")
                made = True
            except SystemExit:
                made = False
            chk(made is passes, f"an early start on a set whose recipe says {products}: {'made' if passes else 'refused'}")
        smake("early_ok", s0, early=True)
        chk(json.load(open(RUNS + "/_rap_early_ok/rapid.json")).get("allow_early_sim_start") is True,
            "--allow-early-sim-start makes the arm and records it")
        smake("late", sbase)
        chk(json.load(open(RUNS + "/_rap_late/arm.json"))["network"]["start_offset_hours"] == 0.504167,
            "a start past the first 30 minutes passes and is kept")
        # (the made-up base C:/x has no recorded config: the replay-base guard is passed with its flag here and
        # tested on its own below)
        smake("rep", sbase, ["network.closed_loop.replay_products_path=C:/x/products.txt"], allow_base=True)
        rep, rrec = json.load(open(RUNS + "/_rap_rep/arm.json")), json.load(open(RUNS + "/_rap_rep/rapid.json"))
        chk(rep["network"]["start_offset_hours"] == 0.0 and rrec.get("start_offset_cleared_for_replay") == 0.504167,
            "a replay made from a network arm takes offset 0, recorded")
        smake("rep_join", sbase, ["network.closed_loop.replay_products_path=C:/x/products.txt",
                                  "network.start_offset_hours=3"], allow_base=True)
        chk(json.load(open(RUNS + "/_rap_rep_join/arm.json"))["network"]["start_offset_hours"] == 3,
            "a replay whose offset the caller sets keeps it")
        smake("rep2", RUNS + "/_rap_rep_join/arm.json", allow_base=True)
        chk(json.load(open(RUNS + "/_rap_rep2/arm.json"))["network"]["start_offset_hours"] == 3,
            "a replay made from a replay keeps its offset (the user's own join)")
        # The replay base: a base network run is compared with its lineage's current reference file on the
        # ledger-armed keys (the real ledger and reference files of this checkout).  The base made as the GPS-only
        # simulator reference file is accepted; the same base without network.datum_change_mark_scope (the stale
        # _rap_gps0_s_6 of 2026-11-30, made before card DHH's fix was armed) is refused with the key printed, and
        # --allow-base-departure makes it and records the departure; a base without arm.json is refused.
        gsim = json.load(open(ROOT + "/config/golden/golden_sim_gps_refound.json"))
        chk(lineage_golden(gsim) == "golden_sim_gps_refound.json", "the GPS-only simulator file names its lineage")
        good_net, stale_net = d + "/net_good", d + "/net_stale"
        for nd, cfg in ((good_net, gsim), (stale_net, copy.deepcopy(gsim))):
            os.makedirs(nd, exist_ok=True)
            if nd == stale_net:
                del cfg["network"]["datum_change_mark_scope"]
            json.dump(cfg, open(nd + "/arm.json", "w"))
        knobs = json.load(open(ROOT + "/docs/CONFIG_promotion_ledger.json"))["knobs"]
        chk(set(BASE_GUARD_VERDICTS) <= {r["verdict"] for r in knobs}, "the ledger carries every verdict the guard reads")
        chk(replay_base_departures(gsim, gsim, knobs) == [], "the reference file departs from itself on nothing")
        for key, seen in (("network.raim_withhold_sigma0", True),        # RECOMMEND_SCOPED
                          ("network.ring_fix.enable", True),             # ARMED
                          ("network.parallel_station_normals", False)):  # ARMED, identical output
            cfg, leaf = copy.deepcopy(gsim), key.split(".")[-1]
            del _cfg_get(cfg, key[:-len(leaf) - 1])[leaf]
            dep = [k for k, _, _ in replay_base_departures(cfg, gsim, knobs)]
            chk(dep == ([key] if seen else []), f"a base without {key} departs on {'it alone' if seen else 'nothing'}: {dep}")
        dep = replay_base_departures(json.load(open(stale_net + "/arm.json")), gsim, knobs)
        chk([k for k, _, _ in dep] == ["network.datum_change_mark_scope"] and dep[0][1] is None
            and dep[0][2] == "clock", f"the stale base departs on the scope key alone, missing: {dep}")
        smake("rb_good", sbase, [f"network.closed_loop.replay_products_path={good_net}/products.txt"])
        rb = json.load(open(RUNS + "/_rap_rb_good/rapid.json"))["replay_base"]
        chk(rb["golden"] == "golden_sim_gps_refound.json" and rb["departures"] == [],
            "a replay of a current base is made, its check recorded")
        try:
            smake("rb_stale", sbase, [f"network.closed_loop.replay_products_path={stale_net}/products.txt"])
            chk(False, "a replay of a stale base must be refused")
        except SystemExit as ex:
            chk("network.datum_change_mark_scope = missing" in str(ex) and "--allow-base-departure" in str(ex),
                f"the refusal names the key and the flag: {ex}")
        chk(not os.path.exists(RUNS + "/_rap_rb_stale"), "a refused replay arm writes no directory")
        smake("rb_stale_ok", sbase, [f"network.closed_loop.replay_products_path={stale_net}/products.txt"],
              allow_base=True)
        rb = json.load(open(RUNS + "/_rap_rb_stale_ok/rapid.json"))["replay_base"]
        chk(rb["allowed"] is True and [x["key"] for x in rb["departures"]] == ["network.datum_change_mark_scope"],
            "--allow-base-departure makes the arm and records the departure")
        try:
            smake("rb_none", sbase, ["network.closed_loop.replay_products_path=C:/x/products.txt"])
            chk(False, "a replay of a base without arm.json must be refused")
        except SystemExit as ex:
            chk("no arm.json" in str(ex), f"the refusal says the base has no recorded config: {ex}")
        # A roster file replaces the coordinates it names and nothing else.
        rbase = d + "/rbase.json"
        json.dump({"network": {"stations": [{"name": "AAAA00XXX", "position_ecef": [1.0e6, 2.0e6, 3.0e6]},
                                            {"name": "BBBB00XXX", "position_ecef": [4.0e6, 5.0e6, 6.0e6]}],
                               "closed_loop": {"station": {"name": "CCCC00XXX", "position_ecef": [7.0e6, 8.0e6, 9.0e6]}}}},
                  open(rbase, "w"))

        def rmake(tag, positions):
            rfile = d + f"/roster_{tag}.json"
            json.dump({"positions": positions}, open(rfile, "w"))
            a = argparse.Namespace(base=rbase, tag=tag, hours=None, set=None, drop_station=None, rinex=None,
                                   allow_unread=None, roster=rfile)
            with contextlib.redirect_stdout(io.StringIO()):
                cmd_make(a)
        rmake("ros", {"BBBB00XXX": [4.0e6 + 0.05, 5.0e6, 6.0e6 - 0.02]})
        arm = json.load(open(RUNS + "/_rap_ros/arm.json"))["network"]
        chk(arm["stations"][0]["position_ecef"] == [1.0e6, 2.0e6, 3.0e6]
            and arm["stations"][1]["position_ecef"] == [4.0e6 + 0.05, 5.0e6, 6.0e6 - 0.02]
            and arm["closed_loop"]["station"]["position_ecef"] == [7.0e6, 8.0e6, 9.0e6],
            "a roster replaces the stations it names and leaves the rest and the consumer")
        rec = json.load(open(RUNS + "/_rap_ros/rapid.json"))["roster"]
        chk(rec["replaced"] == ["BBBB00XXX"] and abs(rec["max_shift_mm"] - 1000.0 * math.hypot(0.05, 0.02)) < 1e-6
            and len(rec["sha256"]) == 64, "the record lists the stations replaced, the shift and the hash")
        for bad, why in (({"ZZZZ00XXX": [1.0, 2.0, 3.0]}, "a name the arm does not have"),
                         ({"AAAA00XXX": [1.0e6 + 2000.0, 2.0e6, 3.0e6]}, "a coordinate 2 km away")):
            try:
                rmake("rbad", bad)
                chk(False, why + " must be refused")
            except AssertionError as ex:
                chk("roster" in str(ex), f"refused: {why}: {ex}")
        # --add-station appends a station with the keys of a roster entry, after the drops and
        # before the roster file, so the file can name it.  It refuses a name the roster has, a
        # RINEX file that does not exist and a point that is not near the Earth's surface, and a
        # refused arm writes no directory.
        arinex = (d + "/DDDD00XXX_R.rnx").replace("\\", "/")      # the form the arm stores
        open(arinex, "w").write("rinex\n")
        pos_d = [3.0e6, 4.0e6, 3.9e6]

        def amake(tag, adds, drops=None, positions=None):
            rfile = None
            if positions is not None:
                rfile = d + f"/roster_{tag}.json"
                json.dump({"positions": positions}, open(rfile, "w"))
            a = argparse.Namespace(base=rbase, tag=tag, hours=None, set=None, drop_station=drops, rinex=None,
                                   allow_unread=None, roster=rfile, add_station=adds)
            with contextlib.redirect_stdout(io.StringIO()):
                cmd_make(a)

        def refused(tag, adds, fragment, why):
            try:
                amake(tag, adds)
            except AssertionError as ex:
                chk(fragment in str(ex) and not os.path.exists(RUNS + f"/_rap_{tag}"), f"refused: {why}: {ex}")
            else:
                chk(False, why + " must be refused")
        spec_d = ["DDDD00XXX", arinex, "3000000.0", "4000000.0", "3900000.0"]
        amake("add", [spec_d])
        arm = json.load(open(RUNS + "/_rap_add/arm.json"))["network"]
        chk([s["name"] for s in arm["stations"]] == ["AAAA00XXX", "BBBB00XXX", "DDDD00XXX"]
            and arm["stations"][2] == {"name": "DDDD00XXX", "rinex_path": arinex, "position_ecef": pos_d}
            and arm["stations"][0]["position_ecef"] == [1.0e6, 2.0e6, 3.0e6]
            and arm["closed_loop"]["station"]["position_ecef"] == [7.0e6, 8.0e6, 9.0e6],
            "an added station is appended with the keys of a roster entry and nothing else moves")
        chk(json.load(open(RUNS + "/_rap_add/rapid.json"))["add_station"]
            == [{"name": "DDDD00XXX", "rinex_path": arinex, "position_ecef": pos_d}],
            "the record lists the station added")
        amake("addros", [spec_d], positions={"DDDD00XXX": [pos_d[0] + 0.05, pos_d[1], pos_d[2]]})
        arm = json.load(open(RUNS + "/_rap_addros/arm.json"))["network"]
        chk(arm["stations"][2]["position_ecef"] == [pos_d[0] + 0.05, pos_d[1], pos_d[2]]
            and json.load(open(RUNS + "/_rap_addros/rapid.json"))["roster"]["replaced"] == ["DDDD00XXX"],
            "a roster file can name a station added in the same arm")
        amake("repl", [["BBBB00XXX"] + spec_d[1:]], drops=["BBBB00XXX"])
        arm = json.load(open(RUNS + "/_rap_repl/arm.json"))["network"]
        chk([s["name"] for s in arm["stations"]] == ["AAAA00XXX", "BBBB00XXX"]
            and arm["stations"][1]["position_ecef"] == pos_d and arm["stations"][1]["rinex_path"] == arinex,
            "a dropped station is replaced by adding it again")
        refused("adup", [["AAAA00XXX"] + spec_d[1:]], "already in the roster", "a name the roster already has")
        refused("anofile", [["EEEE00XXX", d + "/none.rnx"] + spec_d[2:]], "does not exist", "a RINEX file that is missing")
        refused("akm", [["FFFF00XXX", arinex, "3000.0", "4000.0", "3900.0"]], "metres in ECEF",
                "a coordinate in kilometres")
    finally:
        RUNS = runs0
    # The lean development overlay: every entry is a key the loader reads, set to false.
    lean = os.path.join(ROOT, "config", "overlays", "lean_dev.json")
    if os.path.exists(lean):
        sets = overlay_sets(lean)
        chk(sets and all(kv.endswith("=false") for kv in sets), "the lean overlay switches parts off")
        loader_keys.refuse_unread([kv.split("=", 1)[0] for kv in sets], allow=[])
        chk(True, "the lean overlay's keys are read by the loader")
    print(f"rapid_arm selftest: {n}/{n} PASS")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    m = sub.add_parser("make")
    m.add_argument("--base", required=True)
    m.add_argument("--tag", required=True)
    m.add_argument("--hours", type=float)
    m.add_argument("--set", action="append")
    m.add_argument("--drop-station", action="append")
    m.add_argument("--add-station", action="append", nargs=5, metavar=("NAME", "RINEX", "X", "Y", "Z"),
                   help="append a roster station: its name, its RINEX file and its marker ECEF coordinate "
                        "in metres (repeatable)")
    m.add_argument("--rinex", action="append")
    m.add_argument("--roster", metavar="ROSTER.json",
                   help="replace roster coordinates from the `positions` map of a roster file")
    m.add_argument("--allow-unread", action="append", metavar="KEY",
                   help="let a --set key through that the loader check cannot find (repeatable); "
                        "the key must still be one the loader reads")
    m.add_argument("--threads", type=int, metavar="N",
                   help=f"the count both thread keys take when --set does not name them (default {DEFAULT_THREADS})")
    m.add_argument("--overlay", action="append", metavar="OVERLAY.json",
                   help="apply the keys map of an overlay file as --set entries before the caller's own (repeatable)")
    m.add_argument("--allow-early-sim-start", action="store_true",
                   help="make a simulator network arm that starts inside the fixture's first 30 minutes")
    m.add_argument("--allow-base-departure", action="store_true",
                   help="make a replay arm whose base network run departs from its lineage's reference file "
                        "on a ledger-armed key (or has no recorded config)")
    m.set_defaults(fn=cmd_make)
    r = sub.add_parser("run")
    r.add_argument("--tags", nargs="+", required=True)
    r.add_argument("--jobs", type=int, default=4)
    r.add_argument("--exe", default=ROOT + "/build/x64-Release/gnss_processor.exe")
    r.set_defaults(fn=cmd_run)
    s = sub.add_parser("score")
    s.add_argument("tags", nargs="+")
    s.add_argument("--pf", action="store_true", help="add the median-station post-fit phase RMS per band (slow)")
    s.set_defaults(fn=cmd_score)
    dw = sub.add_parser("draws")
    dw.add_argument("--op", action="append", required=True,
                    help="an op spec, repeatable, in the SAME order make --rinex takes them")
    dw.add_argument("--ids", required=True,
                    help="comma list of the draw keys to print (satellites for per=sat, stations for per=station)")
    dw.set_defaults(fn=cmd_draws)
    t = sub.add_parser("selftest")
    t.set_defaults(fn=cmd_selftest)
    a = ap.parse_args()
    a.fn(a)


if __name__ == "__main__":
    main()
