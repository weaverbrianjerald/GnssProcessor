# U1S: the user at one second (the network's cadence and a 1 s carry)

**STATUS**

- **id:** U1S
- **topic:** user-ar
- **status:** open
- **summary:** Pre-registered 2026-12-16 at the managing session's GO on the desk study `USER_CARRY_SPEC.md`. A user
  fed observations every second while the network's corrections come every 30 s runs its filter at every second today,
  and its stated accuracy is not valid there (COVL at 1 s: the float's NEES 14 times that of the 30 s user, 238
  minutes beyond three sigmas in 14 h). Form (i): the filter and every gate run at the network's epochs only, on the
  epoch with the flags of the seconds in between; a carry gives the seconds between from the ionosphere-free phase
  differenced against the last update. Key `network.closed_loop.cadence`, default `every_epoch` (byte-identical).
- **source:** the managing session's GO of 2026-12-16 ("`USER_CARRY_SPEC.md` is accepted. GO for the code, on a
  branch from the int tip, default "every_epoch" byte-identical"), on the gate folder
  `D:/GnssProcessorSupport/gates/one_second_2026-12-16` (`USER_AT_ONE_SECOND_SPEC.md` section 6, `USER_CARRY_SPEC.md`).

**Outcome.** Built on branch `user/carry-1s-2026-12-16` (from the int tip 7188a95; merged with int bfa9aef, then
da8eebc), default `every_epoch` byte-identical. Run 1 passed: 20 of 20 starts equal to the byte at the network's
epochs, on six engines. Section 5 (u1s6): the late update; a bridge over gaps up to 6 s; the row variance measured
on COVL (stated sigma 4 to 8 mm, r 0.78 to 0.96 by span); a whole-solve test that refuses all 203 seconds of a
fault; the filter equal at a latency of 30 and 60 s. Section 6 (u1s8): the waiting user's queue with the carry's
outage bound, the mark `no_network` (seen in an outage of 270 s), the output's step at a change of anchor (held
median 2.0 to 2.7 mm on COVL), the carry's SSR window unbounded. Found: an outage run without the pair costs the
user its fix (card RGW's rule). All for the post-processed a priori. Open: a variance set for a live a priori; the
live path. Arming is the author's. Continued in card U1S2 (2026-12-17: an outage is a long skip; the carry to 10
minutes; the excursion key). Section 7: on the broadcast-clock a priori the wander term takes the carry's share beyond three
stated sigmas at 30 s from 5.4 to 0.2 % with a smaller own error at every span, and adds nothing on precise clocks;
the stamped-record leave-out and the broadcast records on the wire pass their cases.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. What is built

- `network.closed_loop.cadence`: `every_epoch` (default) or `network_epochs`. Under the default the entry
  `RealTimeEngine::submitObservationEpoch` is `processEpoch`, after a guard that warns once when the observations come
  faster than `network_interval_s` (30 s). Under `network_epochs`:
  - every epoch enters `realtime/ObsEpochBuffer`; at a network epoch (t mod 30 s = 0) the epoch is taken with the
    loss-of-lock flags of the earlier seconds OR-ed in per (satellite, code) where the code holds a value, else kept
    pending to the code's next handed observation (the rule of `os_decimate.py`, which equals the receiver
    converter's own 30 s file at 14 of 14 COVL starts); the filter runs on it, and a successful update is the anchor;
  - at any other second the carry gives the position; the filter does not run; the filter's own traces
    (`closed_loop_trace.csv` and the others) hold the network epochs only, the carry writes `closed_loop_carry.csv`.
- The carry (`realtime/PhaseCarry`, `RealTimeEngineCarry.cpp`): per satellite continuous since the anchor, the row
  `y = [Phi_IF(t) - M(t, x0)] - [Phi_IF(t_a) - M(t_a, x_a)] = -los . (x - x0) + c dT_sys + v`, with M the filter's
  model without the receiver clock and the ambiguity (geometry, satellite clock from the store as it stands, relativity,
  dry delay, the anchor's wet delay, tides and loading, antenna offsets and variations through each phase signal's
  code twin, wind-up as the difference of two raw angles). Both ends are evaluated at every second with the store as
  it stands, so a correction that changes between them cancels. Nothing of the filter is written (the wind-up
  accumulator included). Pair: GPS L1C with L2W, else L2L, else L5Q; Galileo L1C with L5Q, else L7Q.
- Weights: the stochastic model's phase variance at both ends; the colour state's difference
  2 sigma^2 (1 - exp(-dt / tau)) when armed; the satellite clock (rms over 30 s, linear in the span); the wet delay's
  walk. Stated covariance: the anchor's plus the carry's; the trace names the larger (`dominant`).
- Exits from the continuous set: a loss-of-lock bit (mask `lli_slip_mask`), a missing second, the 1 s geometry-free
  step beyond its bound by elevation, the residual test (largest normalized residual over 4). Fewer than 5 satellites
  and a PDOP over 6 are counted marks, not refusals.
- Outage: past `outage_after_s` (90 s) since the anchor the carry gives no position, one event at each edge.
- The replay pushes the epochs its window leaves out into the buffer, so their flags reach the first network epoch
  as in the decimated file. Refused with `processing.enable_obs_ssr_sync`.

## 2. Runs ordered (the GO's points 4 and 5)

1. Equality to the byte at the network's epochs, 18 starts (4 simulator users, 1 h; 14 COVL starts, 3 h) against the
   30 s users of `runs_os` (engine m1216r33), with two controls under the default. Stops everything if it fails.
2. The carry's error by span on COVL (`carry.trace_spans`: anchors 1 to 4 back).
3. The outage constant measured (the carry's error at 30, 60, 90 and 120 s) with the live tail's keys.
4. `synth-kinematic` at 1 s in a folder of its own.

## 3. The geometry-free bound by elevation (measured 2026-12-16)

Script `os_gf.py` of the gate folder, output `out/os_gf.txt`. COVL, 2026 days 316 and 318, hours 3 to 24 (the
elevations of the 30 s user's satellite trace, interpolated to the second), the carry's pair, the seconds the test
reads (seen one second before, no loss-of-lock bit of mask 3). |change of GF over 1 s| in mm:

| system | elevation | seconds | sigma | p99 | p99.9 | p99.99 | largest |
|---|---|---:|---:|---:|---:|---:|---:|
| GPS | 0 to 15 | 80,914 | 0.85 | 4.61 | 7.33 | 11.94 | 17.6 |
| GPS | 15 to 30 | 418,310 | 0.54 | 2.90 | 4.39 | 6.05 | 12.5 |
| GPS | 30 to 45 | 309,730 | 0.29 | 1.38 | 1.93 | 2.72 | 7.5 |
| GPS | 45 to 60 | 219,394 | 0.21 | 0.94 | 1.26 | 1.82 | 2.8 |
| GPS | 60 and up | 252,414 | 0.17 | 0.76 | 0.99 | 1.58 | 2.7 |
| Galileo | 0 to 15 | 71,601 | 2.08 | 10.30 | 16.33 | 23.37 | 38.7 |
| Galileo | 15 to 30 | 330,961 | 1.48 | 7.52 | 10.75 | 14.33 | 21.0 |
| Galileo | 30 to 45 | 258,030 | 0.83 | 4.04 | 5.81 | 7.79 | 11.0 |
| Galileo | 45 to 60 | 219,987 | 0.55 | 2.57 | 3.50 | 4.53 | 6.1 |
| Galileo | 60 and up | 259,385 | 0.45 | 2.10 | 2.91 | 3.71 | 4.6 |

No second reached the smallest slip pair's step (one cycle on each carrier: 54.4 mm GPS L1/L2, 64.7 mm Galileo L1/L5).
Default `carry.gf_max_m`: 1.5 times Galileo's p99.99, rounded up to the mm: 36, 22, 12, 7, 6 mm from the edges 0, 15,
30, 45, 60 degrees; one table for both systems (GPS's own would be about half). The residual test on the
ionosphere-free rows catches what the geometry-free test cannot see.

---

## 4. Results of 2026-12-16 (runs 1 to 4; a fault past 30 s and its fix; the outage constant)

Gate folder `D:/GnssProcessorSupport/gates/one_second_2026-12-16`: `u1s_arms.py` (runs 1 and 2), `u1s_ev.py` (run 3),
`u1s_kin.py` (run 4), `u1s_read.py` (the carry's tables); outputs in `out/`; the engine by `U1S_ENGINE`, one run
folder per engine. Engines (`exe/ENGINE.txt`), all Release, built from branch `user/carry-1s-2026-12-16`:

| engine | sha256[:16] | commit | what it adds |
|---|---|---|---|
| u1s1 | 971daac065fa08d1 | 8910a6c | the cadence and the carry |
| u1s2 | 24b6d8103a4816af | 62923a7 | the merge of int bfa9aef (the handover of network epochs, card RGW version 2) |
| u1s3 | 7fd19ac819721970 | e1ecd27 | one SSR record at both ends of the carry (section 4.3) |
| u1s4 | 2d984fc0e4125137 | f79540c | the outage constant 120 s (section 4.6) |

### 4.1 Run 1: equality to the byte at the network's epochs (passed)

On u1s1 (13.9 min): 20 of 20 starts equal to the byte in `closed_loop_trace.csv` and `closed_loop_sat_trace.csv`:
the 4 simulator users (1 h) and the 14 COVL starts (days 316 and 318, 3 h each) under `network_epochs` with the 1 s
file, against the 30 s users of `runs_os` (engine m1216r33); the two controls under the default (COVL 316 03h at
30 s; SU0000SIM at 1 s, 3,600 epochs) against m1216r33. Repeated on u1s3 (5.3 min) and u1s4: 20 of 20 each
(`out/u1s_run1.txt`, `out/u1s_run1_u1s3.txt`, `out/u1s_run1_u1s4.txt`).

### 4.2 The carry within a span (run 1 on u1s1, 14 COVL starts, 146,160 carried seconds)

COVL is static, so the carried displacement (the carry's position less its anchor's) is the carry's own error.

| span | rows | 3D rms (mm) | 3D p95 (mm) | stated sigma (mm) | rms / sigma | horizontal rms (mm) | up rms (mm) |
|---|---:|---:|---:|---:|---:|---:|---:|
| 1 to 5 s | 25,200 | 4.31 | 7.69 | 19.88 | 0.21 | 2.40 | 3.58 |
| 6 to 10 s | 25,200 | 5.72 | 10.47 | 20.97 | 0.27 | 3.26 | 4.70 |
| 11 to 15 s | 25,200 | 6.51 | 11.97 | 21.98 | 0.29 | 3.73 | 5.34 |
| 16 to 20 s | 25,200 | 6.59 | 12.14 | 22.93 | 0.29 | 3.79 | 5.39 |
| 21 to 25 s | 25,200 | 6.00 | 10.80 | 23.82 | 0.25 | 3.42 | 4.93 |
| 26 to 29 s | 20,160 | 5.08 | 8.93 | 24.58 | 0.20 | 2.83 | 4.21 |

Within the forecast of `USER_CARRY_SPEC.md` (5 mm horizontal, 10 mm up). 17 satellites in the solve (median; 5th
percentile 14); exits by the residual test about 0; the model's failures grow from 0.001 to 0.024 a second. The stated
sigma is conservative by 4 to 5: the solve's own sigma0 has median 0.219 (5th percentile 0.129, 95th 0.422). The
whole position at the carry seconds: rms 84.9 mm (the float anchor's error), its rms over the stated sigma 0.71, no
second beyond three sigmas. The trace's `dominant` splits 73,240 anchor against 72,920 carry; with the carry's
variance over-stated about twentyfold the split is not yet a reliable reading (section 4.8).

### 4.3 A fault past 30 s of span, found by runs 2 and 3, and its fix

Run 2 on u1s1 (`carry.trace_spans`) gave, at the update seconds, a carry from the anchors 1 to 4 back of 740 mm rms
(none under 2 cm; 6 to 12 satellites kept, median 9, of 17). Run 3 on u1s2, one network epoch missed at 03h: the carry
was 2.8 cm at a span of 30 s (16 satellites) and 0.36 m from 31 s until the next update (8 satellites thrown out by the
residual test, sigma0 2.7).

Cause: `processing.ssr_max_age_s` is 30 s, and the store holds one record per satellite. The carry evaluates both
ends at every second with the store as it stands. Past 30 s of age the end at the current second lost the satellite
clock overlay (broadcast clock alone) while the anchor end kept it; at an update second the anchor end, 30 to 120 s
earlier, read the new record as too far in its future and dropped it. Either way the time difference held the
correction itself, decimetres.

Fix (commit e1ecd27, engine u1s3): `GnssCorrections::ScopedSsrAgeWindowFloor` widens, inside the carry's model
evaluations only (`carryFrom_`, `carryAnchor_`), the age window of the clock overlay and of the geometry's two SSR orbit
lookups to the longest span the carry reads plus one interval (150 s). Both ends then use the one record: its offset
cancels and its rate terms give the change over the span. The filter never runs inside the scope; outside it the
window is as configured. Unit test `CarrySsrWindow` (commit 6494f8b): a record 90 s old is refused outside the scope,
applied inside it at either sign of its age, refused again after it. Named unit tests on u1s3: 68 of 68.

### 4.4 Run 3 on u1s3: one and four missed network epochs (COVL day 316, 7 starts)

Products `D:/GnssProcessorSupport/runs_u1s_ev/EV_{U,R1,R4}_316.txt`: copies of
`runs_oge/_rap_OGE_n316_24/products.txt` with the event 01:30 after each start (03h to 21h): U unchanged (equal to the
source to the byte), R1 one network epoch removed, R4 four in a row removed. `epoch_wait_s` 90 s,
`replay_latency_s` 0. Runs `D:/GnssProcessorSupport/runs_u1s_ev3`, output `out/u1s_run3_u1s3.txt`.

- U (wait 90) against run 1's start (wait 0) on the same engine: the filter's two traces and the carry's equal to
  the byte at 7 of 7 starts, on u1s3 and on u1s4.
- R1: the largest |R - U| over the 4 minutes from the event is 0.6 to 7.8 mm (on u1s2: 0.19 to 1.37 m); at the last
  second at most 0.4 mm. Longest span 59 s, no outage.
- R4 (with the constant at 90 s): the largest |R - U| 1.9 to 14.4 mm; 59 outage seconds at each start, one entry and
  one exit; the handover counts 4 epochs skipped as missed, the buffer 4 skipped.

The carried displacement by span, R1 and R4 at the 7 starts, from the event to the next update:

| span | rows | 3D rms (mm) | 3D p95 (mm) | largest (mm) | stated sigma, median (mm) | satellites, median |
|---|---:|---:|---:|---:|---:|---:|
| 1 to 29 s | 2,233 | 5.43 | 9.87 | 16.28 | 22.47 | 17 |
| 30 to 44 s | 210 | 6.21 | 10.79 | 12.74 | 25.84 | 17 |
| 45 to 59 s | 210 | 6.90 | 11.55 | 12.90 | 27.88 | 17 |
| 60 to 74 s | 105 | 5.64 | 9.40 | 12.34 | 29.67 | 17 |
| 75 to 90 s | 112 | 5.67 | 10.15 | 12.44 | 31.30 | 17 |

### 4.5 Run 2 on u1s3: the carry from 1 to 4 anchors back at every update (14 COVL starts)

Output `out/u1s_spans_u1s3.txt`. At every update second the carry from the anchors 30, 60, 90 and 120 s back, against
zero:

| span | rows | 3D rms (mm) | 3D p95 (mm) | stated sigma (mm) | rms / sigma | horizontal rms (mm) | up rms (mm) | satellites, median | carry less update, rms (mm) |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 30 s | 5,026 | 4.70 | 8.21 | 25.01 | 0.19 | 2.62 | 3.90 | 17 | 34.23 |
| 60 s | 5,012 | 5.76 | 10.17 | 29.19 | 0.19 | 3.14 | 4.83 | 17 | 46.27 |
| 90 s | 4,998 | 6.76 | 11.93 | 32.49 | 0.20 | 3.64 | 5.70 | 17 | 54.87 |
| 120 s | 4,984 | 7.65 | 13.55 | 35.22 | 0.21 | 4.04 | 6.50 | 17 | 59.86 |

The last column is the filter's own move: the update at that second less the carry to it. On COVL's float the
filter moves 34 mm rms between two updates, seven times the carry's error over the same 30 s.

### 4.6 The outage constant: 120 s

The GO's point 1 asks for the line between a skipped network epoch and an outage measured before it is fixed. Measured
(sections 4.4 and 4.5): the carry's error grows by about 1 mm rms for each 30 s of span, from 4.7 mm at 30 s to 7.7 mm
at 120 s (95th percentile 13.6 mm), with as many satellites in the solve at every span and a stated sigma that still
covers it (rms over sigma 0.21). At every span it is a fraction of what the float filter moves between two updates
(34 mm). Nothing measured argues for 60 or 90 s; 120 s is the longest span measured, so the constant is fixed there
(`network.closed_loop.outage_after_s` default 120; owner `UserCarryConfig::outage_after_s`, read by the live tail as
`cl.carry->outage_after_s`). The carry's SSR window is unchanged by it (150 s: the larger of the constant and four
intervals, plus one interval). Engine u1s4: run 1 again, 20 of 20 equal to the byte; run 3 again (`runs_u1s_ev4`,
`out/u1s_run3_u1s4.txt`): R1 as on u1s3; the U starts equal to run 1 on u1s4 in all three traces; R4 is now
carried to a span of 120 s and gives 29 outage seconds from 121 s, one entry and one exit at each start (the
handover and the buffer count 4 skipped), with the largest |R - U| 2.1 to 21.7 mm. The carried displacement of R4
past 90 s:

| span | rows | 3D rms (mm) | 3D p95 (mm) | largest (mm) | stated sigma, median (mm) | satellites, median |
|---|---:|---:|---:|---:|---:|---:|
| 91 to 105 s | 105 | 5.03 | 8.34 | 10.06 | 32.76 | 17 |
| 106 to 120 s | 105 | 6.27 | 10.17 | 11.11 | 34.09 | 17 |.

### 4.7 Run 4: the simulator's moving user at 1 s

User SUK000SIM: the simulator fixture's child of SZZ000SIM (`runs/simnet60_quiet_col_24h`, read only) made moving
by `gnss_simulator_sfr2.exe synth-kinematic` (cruising at 4.5 m/s on a weaving heading, 11.5 km from its start after
the hour, a 1 m heave every 8 s), one hour at 1 s from 2024 day 129 03:00, and the same file decimated to 30 s;
the simulator's own check passed (the synthesis inverts to truth). Engine u1s3, runs
`D:/GnssProcessorSupport/runs_u1s_kin`, output `out/u1s_run4_u1s3.txt`.
Arms: `_ne` (1 s, `network_epochs`), `_30s` (30 s file), `_1s` (1 s, the default).

- Equality: `_ne`'s `closed_loop_trace.csv` and `closed_loop_sat_trace.csv` equal `_30s`'s to the byte; 120 updates,
  3,480 carried seconds, none unsolved, no second without a position. Under the default the guard warned once.
- The carry alone (the carried displacement less the true one, the whole hour):

| span | seconds | horizontal rms (mm) | up rms (mm) | 3D rms (mm) | 3D p95 (mm) | stated sigma, median (mm) |
|---|---:|---:|---:|---:|---:|---:|
| 1 to 5 s | 600 | 2.91 | 4.37 | 5.25 | 9.17 | 30.34 |
| 6 to 15 s | 1,200 | 3.32 | 5.31 | 6.26 | 11.21 | 31.28 |
| 16 to 29 s | 1,680 | 3.98 | 6.54 | 7.66 | 13.95 | 32.64 |

- Positions against the truth trajectory, 00:15 to 01:00:

| arm | epochs | horizontal rms (m) | up rms (m) | 3D p95 (m) | rms of 3D error over sigma |
|---|---:|---:|---:|---:|---:|
| `_ne`, the carried seconds | 2,610 | 0.0444 | 0.0354 | 0.1464 | 0.52 |
| `_ne`, the updates (= `_30s`) | 90 | 0.0443 | 0.0356 | 0.1473 | 0.69 |
| `_1s`, the filter at every second | 2,700 | 0.0105 | 0.0185 | 0.0341 | 0.74 |

On a moving receiver the carry is as good as on static COVL, and the 1 s output carries the float's error unchanged.
The simulator's 1 s filter is four times better horizontally than the 30 s one and honest there (0.74): the
simulator's code is nearly white (`USER_AT_ONE_SECOND_SPEC.md`, "What the simulator cannot show"), whereas on COVL
the same filter's NEES is 14 times the 30 s user's. Form (i) gives up the simulator's gain for a stated accuracy that
holds in the field; (i-b) on the later list is the way to take part of it back.

### 4.8 Notes and proposals (not built)

- The stated sigma of the carry: the solve's sigma0 (median 0.22) says the carry's variance is over-stated about
  twentyfold. Two sources: the phase variance of both ends comes from the filter's stochastic model, which carries
  model errors that cancel over a span; the colour weight takes the two bands as independent, `(a1^2 + a2^2)` times the
  band's variance, where a band-common colour passes the ionosphere-free combination at factor 1. Proposal: scale the
  carry's covariance by sigma0 squared with a floor, or give the carry its own phase sigma, measured on COVL. Until
  then the total sigma a user reads is conservative where the float has converged, and `dominant` leans to `carry`.
- Form (i)'s step at an update: the 1 s output moves at each update by the filter's own change (34 mm rms on COVL's
  float, section 4.5); a fixed user moves less. (i-b), the code values of the seconds between averaged on the phase, is
  on the later list.
- The guard under the default is in the engine, not the loader: the loader cannot see the observation rate. The first
  two epochs closer than `network_interval_s` give one warning, which names the COVL measurement (NEES 14 times).
- The network's built-in user does not go through the cadence: the network calls its `processEpoch` at each of its own
  epochs (`network/emit/EmitStore.cpp`).
- `network_interval_s` (30 s) is configured; the handover's `onGrid` measures the network's spacing. The two agree on
  every run here; a network at another interval needs both set alike.
- One geometry-free table for both systems (Galileo's bounds; GPS's own would be about half, section 3).

---

## 5. Results of 2026-12-17 (the mends before the merge; the variance calibrated; the whole-solve test)

Ordered by the managing session on 2026-12-16 after section 4: before the merge, (a) the late update, (b) one lost
second, (c) the variance calibration, (d) the whole-solve test, (e) run 1 once more on the final engine, (f) the
latency runs at 30 and 60 s. Engines (gate folder `exe/ENGINE.txt`): u1s5 (ad5c58ca75a25efc, commit e3b5393), its
fault variant u1s5f (8594e9df04b96564: e3b5393 with the carry's two SSR window scopes at a floor of 0,
`u1s_variant.py`), u1s6 (f810b9ffdcca7fd8, commit b8fc072: u1s5 with the sigma0 bound 3.5). Every number of sections 4 and 5
is for the a priori of these runs: the post-processed COD0OPSRAP `05M_ORB.SP3` and `30S_CLK.CLK` (the clock
interpolated linearly), with the network's SSR corrections. A live a priori (broadcast, or a real-time stream) needs
its own variance set, above all of the clock term (5.4).

### 5.1 Annotations to section 4

- Section 4.3, "broadcast clock alone": a correction. Past 30 s of age the end at the current second fell back to the
  30 s precise CLK without the network's correction, not to the broadcast clock; the a priori of these runs is the
  post-processed product.
- Sections 4.2 to 4.7: the a priori of every table is the post-processed one named above.
- Section 4.6, the outage constant of 120 s: accepted for COVL by the managing session; it rests on one static receiver
  with 17 satellites in the solve (median; 5th percentile 14).
- Form (i-c) of the later list (the carry's displacement fed to the filter as the position's process) comes off the
  list, on the managing session's reasoning: the displacement between two updates is the phase of t_n and t_(n+1)
  differenced; the filter already has both phases, joined by the ambiguity it holds constant, so it already knows that
  displacement to the same millimetres, and feeding it back would count the same phase twice. A static receiver gains
  from a fact the phase does not hold (it did not move); a moving one gains only from something independent: an IMU,
  or the averaged code of (i-b).

### 5.2 Mend (a): the late update

On the live path the network epoch t_n completes 5 to 45 s after its own time, while the newest second is already
later. The anchor of section 1 marked every satellite of t_n alive, which holds only while t_n is also the newest
second: a loss of lock between t_n and the update's arrival was carried through.

- `realtime/PhaseCarry`: `CarryContinuity` keeps, per satellite, the geometry-free phase and time of its last second,
  and the time of its last break (`last_break_s`: a loss-of-lock flag, a gap past the bridge, a geometry-free step).
  An anchor at t_n starts alive only the satellites with no break after t_n (`carryStartsAlive`); the others are
  counted (`anchor_broken_after`) and wait for the next update.
- `RealTimeEngine::updateNetworkEpoch(t_n)` takes t_n out of the buffer by its own time (`ObsEpochBuffer::take` of
  that time), runs the filter on it and builds the anchor from the taken epoch, not from the newest observations; the
  later seconds stay in the buffer with their flags for the next network epoch.
  `carryObservationEpoch` carries a second at its arrival. `submitObservationEpoch` builds the spans and the anchor
  from the taken epoch too. The buffer keeps the longer of the outage constant and `epoch_wait_s`, plus one interval.
- The replay (`ApplicationConsumerReplay.cpp`): with the cadence on and a wait above 0, a network epoch whose products
  have not come is carried at its arrival and updated when they come (a late update, marked `late:<s>` on its row,
  counted on the run-end line "user late updates"). At latency 0 an epoch decided at its arrival takes the earlier
  path.
- The live engine: the cadence refuses `processing.enable_obs_ssr_sync` (the keep-latest hold), so the live path never
  holds a network epoch (`held_obs_`), and the hold's drain and flush cannot reach the filter under the cadence. Read
  in the code: the filter runs from `submitObservationEpoch` only at a network epoch, from `updateNetworkEpoch` only
  for the replay's complete epochs (grid epochs); the network's built-in user (`network/emit/EmitStore.cpp`) calls
  `processEpoch` at the network's own 30 s epochs. An epoch off the network's grid never reaches the filter, before the
  first network epoch as after it. The late path of a live tail calls `updateNetworkEpoch` and
  `carryObservationEpoch`; it is not built (card RGW, `LIVE_TAIL_SPEC.md`).
- Unit cases: `CarryLateUpdate.ALossOfLockAfterTheNetworkEpochLeavesTheSatelliteOut` (a flag 10 s after t_n, the
  update handed over at t_n + 20 s: that satellite is out of the anchor);
  `CarryLateUpdate.ASlipAtOrBeforeTheNetworkEpochIsBehindTheLateAnchor` (the same slip 1 s before t_n: it is in);
  `ObsEpochBuffer.ALateTakeLeavesTheLaterSecondsAndTheirFlagsForTheNextNetworkEpoch`;
  `UserCadence.FiveMinutesOfOutageAtOneSecondReachTheFilterTenTimes` (300 seconds at 1 s from an off-grid start: 10
  takes, the first at the first network epoch, a flag of a skipped second carried to the next take).

### 5.3 Mend (b): one lost second, and a bridge over a short gap

Before the mend a satellite whose pair was missing for one second left the carry until the next update. Counted on
COVL first (`u1s_gaps.py`, `out/u1s_gaps.txt`; the 1 s files of days 316 and 318):

- Whole seconds missing: none on day 318 (86,400 epochs); one hole of 1,334 s on day 316 (85,066 epochs). No single
  lost whole second on either day.
- Gaps of one satellite (its pair absent between two seconds), by missing seconds k:

| kind | flag at the return | k = 1 | 2 | 3 | 4 | 5 | 6 to 30 | over 30 |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| one satellite | clear | 1,192 | 130 | 23 | 9 | 5 | 1 | 0 |
| one satellite | loss of lock | 1 | 0 | 3 | 1 | 4 | 3 | 133 |
| every satellite | loss of lock | 0 | 0 | 0 | 0 | 0 | 0 | 16 |
| some satellites | loss of lock | 0 | 0 | 0 | 0 | 0 | 0 | 10 |

Most single gaps are Galileo (534 of 650 on day 316, 419 of 542 on 318) and most lie on satellites below the 10 degree
mask of the solve; 14 of the candidates have an elevation in the solve, all within the bound below (largest 0.45 of
it).

The geometry-free step over a gap of dt seconds on continuous data (1.5 times the 99.99th percentile, mm), against the
1 s bound of section 3, the largest ratio over the elevation bins and the two systems: 1.02 at 2 s, 1.18 at 3 s, 1.11
at 4 s, 1.17 at 5 s, 1.30 at 6 s (Galileo above 45 degrees: 9.10 mm against 7). Built (keys with their ledger rows):

- `carry.gap_bridge_max_s` (default 6): a satellite missing for up to 6 s stays in the carry when its next loss-of-lock
  flag is clear and its geometry-free step passes the 1 s bound times `carry.gf_bridge_factor` (default 1.3, the
  largest ratio above). The residual test stands behind it. Counted on the exits line as "kept over a short gap"
  (`gap_bridged`). 0 turns the bridge off (a gap of more than 1.5 intervals is then a break, as before).
- Unit cases: `CarryContinuity.AShortGapIsBridgedWhenItsFlagIsClearAndItsStepPasses` (kept over 6 s, out at 7 s; a
  flag or a step over the bound takes it out); `CarryContinuity.OneLostWholeSecondKeepsEverySatelliteUnderTheBridge`.
- Run 2 on u1s5 (5.5): 1,037 satellites kept over a short gap in the 14 starts; the exits for a missing second fall
  from 34 (u1s3) to 0.

### 5.4 The variance calibration (c)

The row of the carry is the ionosphere-free phase differenced between the anchor and the second t. Its variance from
what is measured on COVL (`u1s_varfit.py`; keys `carry.white_*_m`, `carry.growth_*`, `carry.clock_interp_*`):

    var = 2 w(sys, el)^2 + (v0 + g span) / sin(el)^2 + c(sys)^2 (b(u_a)^2 + b(u_t)^2),   b(u) = 4 u (T - u) / T^2

- w, the white noise of the ionosphere-free phase at one end: sqrt(a1^2 + a2^2) times the carrier noise, half the robust
  sigma of the 1 s change of the geometry-free phase (`out/u1s_white.txt`, mm):

| system | 0 to 15 deg | 15 to 30 | 30 to 45 | 45 to 60 | 60 and up |
|---|---:|---:|---:|---:|---:|
| GPS L1C/L2W | 2.06 | 1.30 | 0.71 | 0.52 | 0.43 |
| Galileo L1C/L5Q | 4.48 | 3.17 | 1.78 | 1.20 | 0.97 |

- The clock term: the a priori satellite clock's interpolation error between the 30 s knots of the CLK
  (`u1s_clkinterp.py`): rms in the middle of 30 s 7.39 mm GPS, 1.91 mm Galileo; T 30 s, u the seconds into the knot
  interval at each end. Its profile was chosen on the data (`out/u1s_varfit_shape.txt`): of b^1 (a Brownian bridge),
  b^1.5 and b^2, b^2 fits the spans near the knots best (r in the 1 to 5 s bin 0.84 with b, 0.99 with b^2). This term
  is the bump of the carry's error in the middle of each interval between two network epochs; it belongs to the
  post-processed a priori. A live a priori needs its own set.
- The growth v0 + g span (multipath, the wet delay and the network's correction held, at the zenith): fitted so that
  r = rms(|d| / sigma) is 0.9 in each span bin, on each day, and judged on the other (`out/u1s_varfit.txt`): day 316
  gives v0 5.0e-7 m^2, g 7.8e-8 m^2/s; day 318 v0 5.0e-7, g 1.0e-7. The default is day 316's, the smaller:

| span (s) | 1-5 | 6-10 | 11-15 | 16-20 | 21-25 | 26-29 | 30 | 60 | 90 | 120 | all |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| day 318 with day 316's fit: r | 0.96 | 0.90 | 0.90 | 0.90 | 0.89 | 0.93 | 0.97 | 0.94 | 0.95 | 0.95 | 0.93 |
| day 316 with day 318's fit: r | 0.94 | 0.85 | 0.83 | 0.82 | 0.79 | 0.81 | 0.84 | 0.77 | 0.75 | 0.75 | 0.82 |
| day 316 with its own fit: r | 0.95 | 0.86 | 0.85 | 0.84 | 0.82 | 0.86 | 0.91 | 0.85 | 0.83 | 0.83 | 0.86 |

  (Offline prediction from the SP3 geometry over the carried seconds of run 1 on u1s4, every third, and run 2 on u1s3;
  34,370 seconds a day.) Over three sigmas: 0.00 to 0.28 % by bin.
- The old keys `carry.clock_rms_30s_gps_m`, `carry.clock_rms_30s_gal_m` and `carry.zwd_walk_m2_per_s` are gone (they
  were never on an integration branch, so no tombstone).

Judged on the engine (run 2 on u1s5, 7 starts a day, `out/u1s_spans_u1s5_{316,318}.txt`,
`out/u1s_carry_sp_u1s5_{316,318}.txt`): the carried displacement of the static receiver against zero,

| span | day 316: rms (mm) | stated (mm) | r | over 3 sigma | day 318: rms (mm) | stated (mm) | r | over 3 sigma |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| 1 to 5 s | 4.03 | 4.42 | 0.91 | 0.04 % | 4.09 | 4.46 | 0.91 | 0.07 % |
| 6 to 10 s | 5.52 | 6.17 | 0.89 | 0.03 % | 5.63 | 6.29 | 0.89 | 0.08 % |
| 11 to 15 s | 6.09 | 7.00 | 0.86 | 0.05 % | 6.32 | 7.20 | 0.88 | 0.12 % |
| 16 to 20 s | 6.12 | 7.16 | 0.84 | 0.03 % | 6.40 | 7.37 | 0.87 | 0.05 % |
| 21 to 25 s | 5.69 | 6.65 | 0.85 | 0.02 % | 6.07 | 6.79 | 0.89 | 0.02 % |
| 26 to 29 s | 4.76 | 5.46 | 0.86 | 0.02 % | 5.14 | 5.55 | 0.92 | 0.03 % |
| 30 s | 4.16 | 4.84 | 0.85 | 0.00 % | 4.62 | 4.87 | 0.94 | 0.04 % |
| 60 s | 5.04 | 6.18 | 0.81 | 0.00 % | 5.88 | 6.22 | 0.93 | 0.08 % |
| 90 s | 5.81 | 7.26 | 0.79 | 0.00 % | 6.99 | 7.31 | 0.95 | 0.08 % |
| 120 s | 6.44 | 8.20 | 0.78 | 0.00 % | 8.01 | 8.24 | 0.96 | 0.20 % |

(rows 12,600 a bin from 1 to 25 s, 10,080 at 26 to 29 s, about 2,500 at 30 to 120 s.) The stated sigma of the carry is
now 4.4 to 8.2 mm where it was 22 to 35 mm (section 4.5: r 0.19 to 0.21). Day 318, judged from day 316's fit, is within
0.87 to 0.96 in every bin. Day 316, fitted on itself, is within 0.84 to 0.91 from 1 to 30 s and 0.78 to 0.81 at 60 to
120 s: the engine's carry there is 0.4 to 0.7 mm better than the offline prediction (the residual test takes out more
rows with the tighter variance, below), so its stated sigma is conservative by up to 22 % at the longest spans.

The whole position at the carried seconds (the carried displacement plus the anchor's error against COVL's
coordinates, against sig_3d of the anchor and the carry; `out/u1s_over3_u1s5.txt`):

| day | carried seconds | rms (mm) | r | over 3 sigma | the update seconds (the filter alone) over 3 sigma |
|---|---:|---:|---:|---:|---:|
| 316 | 73,080 | 66.7 | 0.89 | 11 seconds (0.015 %) | 0 of 2,520 |
| 318 | 73,080 | 99.8 | 0.98 | 2 seconds (0.003 %) | 0 of 2,520 |

0.0 % at one decimal, not zero seconds as with the over-stated variance of section 4.2. The 13 seconds lie at 3.00 to
3.14 sigma; at each the float anchor is already at 2.42 to 2.88 of its own sigma (11 of them in the first hour of the
03h start, the filter converging), and the carry adds 9 to 17 mm at 1.3 to 3.3 of its own sigma. The stated
accuracy of the 1 s output is led by the anchor at every carried second (`dominant`: anchor 146,160, carry 0).

With the tighter variance the residual test (k 4) takes out 1,008 satellites in the 14 starts where u1s3 took out 79
(one satellite in 0.7 % of the carried seconds, two in 6 seconds); the satellites in the solve stay at 17 (median).

### 5.5 The whole-solve test (d)

Built: a second whose sigma0 exceeds `carry.sigma0_max`, or whose residual test removed more than a third of its rows,
gives no position (source `refused`, marks `refuse_entry:sigma0` or `refuse_entry:rows`); the carry stays refused
until the next update re-anchors (mark `refuse_exit`); counted on the run-end line "user carry whole-solve test".
Unit case `PhaseCarry.TheWholeSolveTestRefusesBySigma0OrByTheRowsRemoved`.

The bound from the healthy seconds (run 2 on u1s5, `u1s_sigma0.py`, `out/u1s_sigma0_u1s5.txt`): sigma0 of the 146,160
carried seconds, median 0.771, 99th percentile 1.376, 99.99th 1.776, largest 2.266 (rms 0.821; by span bin the medians
0.72 to 0.86 and the largest 1.78 to 2.27); the residual test removed one row in 996 seconds and two in 6, never more
than 12 % of a second's rows. Rule written before the data: 1.5 times the largest, rounded up to 0.5, so
`carry.sigma0_max` = 3.5 (u1s6). No healthy second of run 2 was refused (u1s5, bound 3.0: 0 of 146,160).

The proof on the fault itself (`u1s_ev.py fault`, `out/u1s_fault_u1s5f.txt`): engine u1s5f, the carry without its
one-record SSR window (the fault of section 4.3) and with the test, at the seven R1 starts of section 4.4 (one network
epoch removed 01:30 after each start, `epoch_wait_s` 90 s). The faulty seconds are those of u1s2 with |R - U| over
10 cm: 29 at each start (spans 31 to 59 s), 203 in all.

- On u1s2, all 203 lay over three stated sigmas: the error against COVL's coordinates over 3 sig_3d at 203 (100 %),
  |R - U| over 3 sig_3d and over 3 sig_carry_3d at 203 (100 %).
- On u1s5f, at each of the seven starts: 29 of the 29 faulty seconds refused, no second over 10 cm with a position,
  29 seconds refused in all, one refusal by the rows removed and none by sigma0, ended by the next update. At the
  refusal's entry (span 31 s) the residual test removed 7 to 11 of 14 to 17 rows; the rows left gave sigma0 1.6 to 2.9,
  under either bound, so the rows test, not the sigma0 bound, refuses this fault; the outcome is the same at 3.0 and
  3.5.

### 5.6 The slip pairs under the geometry-free bound

The comment of `carry.gf_max_m` (and its ledger row) said every bound is below the smallest slip pair's step of
54 mm; that is the (1,1) pair only:

| pair (L1, L2 or E5a cycles) | GPS: geometry-free (mm) | GPS: ionosphere-free (m) | Galileo: geometry-free (mm) | Galileo: ionosphere-free (m) |
|---|---:|---:|---:|---:|
| (1,1) | -53.9 | 0.107 | -64.5 | 0.109 |
| (4,3) | 28.5 | 0.805 | -3.3 | 0.757 |
| (5,4) | -25.4 | 0.912 | -67.8 | 0.866 |
| (9,7) | 3.2 | 1.718 | -71.2 | 1.623 |

GPS (4,3) and (5,4) pass the 36 mm bound below 15 degrees, (9,7) every bound; Galileo (4,3) too. They move the
ionosphere-free phase by 0.76 to 1.72 m: the carry's residual test catches them, not the bound. Comment and ledger row
rewritten; unit cases `PhaseCarry.SomeSlipPairsPassTheGeometryFreeBound` and
`PhaseCarry.TheResidualTestTakesOutANineSevenSlipAtSevenSatellites` (a (9,7) slip on each of 7 satellites in turn:
taken out every time, the displacement within 2 cm).

### 5.7 Run 1 on the final engine (e)

Engine u1s6, the 20 starts of section 4.1 (`out/u1s_run1_u1s6.txt`): 20 of 20 equal to the byte at the network's
epochs (`closed_loop_trace.csv` and `closed_loop_sat_trace.csv` against the 30 s runs). The carried seconds of its 14
COVL starts (`out/u1s_carry_ne_u1s6.txt`): 146,160, r 0.85 to 0.91 by span bin from 1 to 29 s, 0.02 to 0.08 % over
three sigmas, as run 2 on u1s5 (5.4); no second refused by the whole-solve test at any of the 18 starts with the
cadence.

### 5.8 The latency runs at 30 and 60 s (f)

Engine u1s6, the seven starts of COVL day 316 (3 h each, products `EV_U_316.txt` of section 4.4), `epoch_wait_s`
90 s; arms U (`replay_latency_s` 0), L30 and L60 (the products of every network epoch handed over 30 and 60 s after
its time); runs `D:/GnssProcessorSupport/runs_u1s_ev6`, output `out/u1s_latency_u1s6.txt` (`u1s_ev.py latency`).
u1s5 gave the same carry to the byte at all 21 runs.

- The filter: `closed_loop_trace.csv` and `closed_loop_sat_trace.csv` of L30 and L60 equal U's to the byte at 7 of 7
  starts each. Every one of the 360 network epochs of a start is a late update (marked `late`, median 29 and 59 s
  after the newest second).
- The rows: each network epoch is carried at its arrival and its update row follows when its products come (a start of
  10,800 seconds writes 10,770 carried rows, 360 update rows and 30 rows without a position at L30; 10,740, 360 and 60
  at L60). The first 30 or 60 seconds have no position (no anchor yet).
- The carry goes on from the older anchor:

| arm | span | carried seconds | 3D rms (mm) | 3D p95 (mm) | stated sigma, median (mm) | r |
|---|---|---:|---:|---:|---:|---:|
| L30 | 30 to 59 s | 75,390 | 6.27 | 11.34 | 7.64 | 0.83 |
| L60 | 60 to 89 s | 75,180 | 7.06 | 12.71 | 8.72 | 0.80 |

- Satellites left out of a late anchor for a break after its time (mend a): 17 to 243 a start at L30, 81 to 407 at L60.
- The whole position at the carried seconds: rms 66.8 and 66.9 mm, 0.00 % over three sigmas (no second). The late
  output against U at the same second: rms 35.1 and 47.9 mm over the whole runs, 4.9 and 5.6 mm after the first hour
  (largest 70 and 69 mm); the largest, 0.65 and 0.91 m, lie in the first 1.3 minutes, while the filter converges and
  moves decimetres at each update. The late output lags the filter's own move by 30 or 60 s.
- No second refused by the whole-solve test in the 21 runs.
- The handover's run-end line gives "largest inf s" for the wait at L30 and L60: the network epochs of a run's last 30
  or 60 s are handed over at the replay's end. Reporting only (every epoch is updated); the handover belongs to card
  RGW.

### 5.9 Unit tests

Named unit tests on commit b8fc072 (Release, `gnss_tests_named.exe` of `test_user_carry.cpp`,
`test_network_epoch_handover.cpp`, `test_network_zwd_prior.cpp`, `test_config_member_dump.cpp`): 78 of 78. On u1s5's
sources one failed, the loader case that set two elevation bins without their white terms (the loader refuses that, as
it should); the case now sets them. The full unit suite is not run (to do).

## 6. Results of 2026-12-17 (the merge with int; the queue's outage bound; the mark no_network; the step at a change of anchor)

Ordered by the managing session on 2026-12-17: int merged in (the waiting user's queue of card RGW, 116526a, and the
tip after it), the queue's outage bound and network interval wired from the carry's settings, the mark `no_network`
on every row carried from an anchor made without the network's rows, the output's step at each change of anchor on
the run-end line, run 1 once more, the plain Debug suite. Engine u1s7 (`exe/ENGINE.txt`: 698431290b04ae57, commit
44b2364 on the merge 0e45af4). Gate folder files: `u1s7_chain.sh`, `u1s_step.py`, `u1s_step_where.py`,
`u1s_suite7.cmd`; results `out/u1s_run1_u1s7.txt`, `out/u1s_step_runs_u1s7.txt`, `out/u1s_step_where_runs_u1s7.txt`,
`out/suite7/`.

### 6.1 The merge

`int/2026-12-01` at da8eebc (which holds 116526a and c9b59cf) merged into `user/carry-1s-2026-12-16`. Two files
conflicted: the replay driver (`ApplicationConsumerReplay.cpp`, the drain of the waiting epochs) and the ledger (rows
of both branches kept). The drain now takes the queue's decision (`NetworkEpochQueue::decide`, counted by the queue at
both edges) and gives each decided epoch to the user:

- `Skip` (an epoch between network epochs at any time; a missed or withheld network epoch within the outage bound or
  before the first complete epoch): under the cadence `network_epochs` the epoch still reaches the user. A second
  between network epochs is carried; a skipped network epoch folds its flags into the buffer for the next update while
  the carry goes on. An epoch the carry already gave at its arrival is not carried twice.
- `Run`: the filter, with the network's rows (a late update when the carry gave the epoch at its arrival).
- `RunWithoutPair` (past the outage bound): the filter, with what the store holds, and the mark of 6.3.

### 6.2 The queue's outage bound and network interval

Until the carry's keys were merged the replay built the queue with an outage bound of infinity and no told interval.
It now reads `network.closed_loop.outage_after_s` (120 s) and `network.closed_loop.network_interval_s` (30 s) from
the carry's settings (`config/UserCarryConfig.hpp`, their one owner; the defaults when the closed_loop object holds
none). The queue acts only with `network.closed_loop.epoch_wait_s` above 0 (default 0: every epoch handed over at
once, byte-identical), under either cadence. Read in the queue (`NetworkEpochQueue::decide`): the bound is strict, so
a network epoch exactly 120 s after the last complete one is still skipped; four missed epochs in a row (the R4
event of section 4.4) stay within it, and an outage needs five.

### 6.3 The mark `no_network`

Past the bound the queue runs t_n without the pair, and that update makes a new anchor: the carry comes back during an
outage with a position from a user without the network. The rule stands; the output says so. The replay tells the
engine before each epoch it runs (`RealTimeEngine::setNetworkEpochWithoutPair`); the anchor of such an update keeps
the flag (`CarryAnchor::without_pair`), and its update row and every second carried from it carry the mark
`no_network` in `closed_loop_carry.csv`. Counted on the run-end line "user anchors without the network's rows
(updates run in an outage): N; seconds carried from them (marked no_network): M". The next anchor from a complete
network epoch carries no mark. Run 1 has no outage (0 and 0 at all 20 starts); no run of this section reaches the
bound.

### 6.4 The output's step at a change of anchor

At a change of anchor the output steps by the filter's own move between its updates. The step is measured, not
smoothed: the first position from the new anchor less the old anchor's carry of the same second (3D). On time (the
update at its own second, no wait) the first position is the update row itself; late (a waiting user), it is the
first carried second after the update. A copy of the old anchor is kept until then, with the continuity breaks of
the seconds between; its carry has no lasting effect on the live carry (the elevations it writes are put back), and
run 1's carry files are equal to the byte to u1s6's at the 14 COVL starts. A change of anchor after a row without a
position (an outage, a refusal) has no step. Split by the new anchor's update: held (its integer fix succeeded) or
float. Run-end line: "user output step at a change of anchor (3D, ...): float N steps, median, largest; held N steps,
median, largest; K not measured" (K: the old anchor's carry of that second did not solve or was refused).

Run 1 on u1s7 (the run-end lines, `out/u1s_step_runs_u1s7.txt`; no change of anchor left unmeasured):

| starts | float steps a start | float median (mm) | float largest (mm) | held steps a start | held median (mm) | held largest (mm) |
|---|---|---|---|---|---|---|
| COVL, 14 starts of 3 h (days 316, 318) | 20 to 36 | 17.2 to 50.2 | 162 to 653 | 323 to 339 | 2.0 to 2.7 | 48 to 252 |
| simulator, 4 moving users of 1 h | 30 to 66 | 17.6 to 60.5 | 798 to 1,389 | 53 to 89 | 3.3 to 3.9 | 78 to 138 |

On COVL the float steps lie before the start's first fix (10.0 to 17.5 min after the start), apart from 5 float
updates after it in 42 h (1 or 2 at 4 starts). Where the held steps over 20 mm fall (`u1s_step_where.py`: the update row less the
carried second before it, a static receiver; median 3.5 mm on this approximation against 2.0 to 2.7 mm exact):

- The largest held step of each COVL start is its first fix (48 to 252 mm): the carry from the last float anchor
  against the first held update (at 316 21h the update's error falls from 204 to 53 mm).
- The other 13 in 42 h: five pairs 30 s apart, where one held update of the 30 s filter is off by 3.6 to 8.5 cm and
  the next is back (316 12h at 102.0 min: the update's error 6.6, 74.8 and 5.4 mm at three updates; stated sigma
  28 mm), and three single steps of 21 to 27 mm. The excursion is the filter's own (run 1: equal to the byte to the
  30 s user); the 1 s output carries it for 30 s and shows it as two steps.
- All held steps on this approximation: 4,669, median 3.5 mm, 95th percentile 8.5 mm, 99th 13.0 mm.

### 6.5 Run 1 on u1s7

20 of 20 starts equal to the byte at the network's epochs (`closed_loop_trace.csv` and `closed_loop_sat_trace.csv`
against the 30 s references of m1216r33, `runs_os`), the two controls included (the 30 s arm and the simulator's 1 s
arm at every epoch with the new engine): the merged int changes nothing at these starts, whose waits are 0. Every run
exit 0; no refusal, no outage, no late update.

### 6.6 Unit tests

Named tests (Release; the files of the carry, the queue, the regional wire, the wet-delay prior and the config dump):
98 of 98 on 44b2364. The plain Debug suite on 1e3c59e (`scripts/unit_shards.py run --shards 3`, `out/suite7b/`):
6,503 cases in 926 suites, 6,396 passed, 106 skipped, 1 failed; `gnss_simulator_selftest` 99 of 99.

- The first run (`out/suite7/`, on 44b2364) ended one shard in `PhaseCarry.RecoversTheDisplacementAndOneClockPerSystem`:
  the test's synthetic rows built `std::normal_distribution` with a standard deviation of 0, which a Debug build
  refuses with an assertion (the Release build drew exactly 0). Mended in the test (1e3c59e: no draw at 0); the rows
  are unchanged.
- The one failure, `ChainHighestKey.TheElectionGrowsFromTheHighestLinks` (an access violation in the test body;
  int's test of the chain's tree key, card HFT, unchanged on this branch), depends on the order of the tests. It passes
  alone and passed in the suites of rounds 32 and 33; on this build it fails whenever
  `LogManagerInit.ReinitializeDoesNotThrow` runs before it in the same process
  (`--gtest_filter=LogManagerInit.ReinitializeDoesNotThrow:ChainHighestKey.TheElectionGrowsFromTheHighestLinks`),
  which the round-robin split of three shards does. The test hands `spdlog::default_logger()` to the election; the
  mechanism is not read further here. A follow-up for the test's owner, outside this card.

### 6.7 The R4 and R8 events on the merged engine (ordered 2026-12-17 after 6.1 to 6.6)

The managing session ordered the R4 event of section 4.4 once more at one COVL start, to see the outage of the queue:
day 316 03h, `epoch_wait_s` 90, latency 0, network epochs removed from 16200 s of the day (the last complete one
before at 16170). R4 cannot reach the bound (6.2: its fourth missed epoch is 120 s after the last complete one, not
past it), so the R8 event (eight epochs removed, `u1s_ev.py`, the same product with eight blocks taken out at each
start) runs beside it: with the wait of 90 s it is the shortest gap whose outage leaves seconds carried from an anchor
made without the pair. This also annotates 6.3, whose last sentence (no run reaches the bound) is past. Readers:
`u1s_outage.py`, `out/u1s_outage_u1s7.txt`, `out/u1s_outage_u1s8.txt`.

- R4 (16200 to 16290 removed), engines u1s7 and u1s8 alike: the queue skips the four missed epochs within the bound
  ("4 missed, 1 resume"), no outage of the queue. The carry from the anchor at 16170 gives positions to a span of
  120 s, then 29 outage rows (spans 121 to 149 s, one entry, one exit); the complete epoch at 16320 updates on time.
  The filter keeps its fix through the event. No `no_network`.
- R8 (16200 to 16410 removed): the queue skips 16200 to 16290 within the bound, then enters an outage: 16320, 16350,
  16380 and 16410 run without the pair ("1 outages, run without the pair: 0 withheld, 4 missed, 1 ended by a complete
  epoch (longest 270 s)"). Each is decided after the wait, so each is a late update: the rows of 16320 to 16410 carry
  `late:90|no_network`, `late:89|no_network`, `late:59|no_network` and `late:29|no_network`. The complete epoch at 16440
  updates on time and its anchor has no mark.
  - On u1s7 the 29 seconds 16411 to 16439, carried from the anchor at 16320, were refused by the whole-solve test (the
    rows removed: one refusal, 29 seconds): a fault of the carry, 6.8.
  - On u1s8 the same 29 seconds are carried from 16320 (spans 91 to 119 s) and marked `no_network`; no refusal. The
    run-end line: "user anchors without the network's rows (updates run in an outage): 4; seconds carried from them
    (marked no_network): 29".
  - Their error against COVL's coordinates is 37 to 45 mm (R4 at the same seconds 32 to 42 mm); their stated sigma is
    212 m, the anchor's.
- The filter in R8's outage (`closed_loop_trace.csv`): the four updates without the pair have no corrected solution
  (`no_corrected_solution`: every record is older than the store's age rule), so the filter only predicts. The
  position stays where it was; its stated sigma is 212, 232, 251 and 268 m (the moving user's process noise over the
  gap). The fix is lost: the complete epoch at 16440 is 290 mm off with a stated 1.89 m; 22 updates after the outage
  are float, and the fix returns at 17100 s (11 min after 16440). In R4 the four skipped epochs cost the fix nothing.
  This is a finding on the queue's rule for a fixing user (card RGW: past the bound, run without the pair), not on the
  carry: reported to the managing session, not changed here.

### 6.8 The carry's SSR window unbounded (commit 15e6808, engine u1s8)

The fault R8 found on u1s7: the carry widened the store's age window to the outage bound plus one interval (150 s,
`carrySsrWindow`, the mend of section 4.3). Both ends of a carried second are modelled with the store as it stands
now, so they read the same newest record, and the difference cancels its error at any age. In an outage the newest
record (16170) is 150 s old at the anchor's time (16320) and 241 s at the second carried (16411): the anchor end kept
it and the current end lost it, the ends differed by the network's correction, more than a third of the rows failed
the residual test, and the whole-solve test refused. The test did its work (no position, never a wrong one); the
carry did not.

The mend: the window inside the carry's scope is unbounded (`carrySsrWindow()` returns infinity; the scope is the
carry's alone and the filter never runs inside it). The span stays bounded by `outage_after_s`. Engine u1s8
(`exe/ENGINE.txt`: ebd0e6063cd88486, commit 15e6808); named tests 98 of 98.

- R8 on u1s8: 6.7.
- Run 1 on u1s8: 20 of 20 starts equal to the byte at the network's epochs (the filter is outside the scope).
- The carry files of run 1, u1s8 against u1s7 (`u1s_carrydiff.py`, `out/u1s_carrydiff_u1s7_u1s8.txt`): the 4 simulator
  starts equal; at the 14 COVL starts 3,553 of 151,200 rows differ (118 to 362 a start, no change of source, the
  largest position change 3 to 18 mm a start). So in ordinary operation too some satellite's newest record passes
  150 s at the current end within a span. At those seconds the solve keeps more satellites (17.40 against 16.71 on
  average), the residual test takes out 23 satellites against 113, and the carried displacement of the static
  receiver (against zero) is 5.54 mm rms against 5.77 mm (smaller at 1,537 seconds, larger at 1,261).
- The step at a change of anchor on u1s8 (`out/u1s_step_runs_u1s8.txt`): as on u1s7 (COVL held median 2.0 to 2.7 mm a
  start, largest 48 to 252 mm).
- The Debug suite of 6.6 ran on 1e3c59e; 15e6808 changes one function of `RealTimeEngineCarry.cpp`, covered by the
  named tests. The four checks pass on 15e6808 plus this card: `docs_record.py verify` (which runs
  `make_golden_config.py --verify`), `tests/support/gen_config_dump.py --check` and
  `config_posture_check.py --verify-loader` (0 coverage gaps).

## 7. Results of 2026-12-17 (the wander term on COVL; the stamped-record leave-out and the broadcast records by their cases)

Engines: m1217r36 (sha256[:16] 3cbd66868a142dd7, round 36 at 0e49614) for the runs; m1217r38 (87564a655352a89a,
round 38 at 4f2a8c1) for the cases. Tools in `D:/GnssProcessorSupport/gates/one_second_2026-12-16`: `qs_wnd_arms.py`
(`out/qs_wnd_grade.txt`), `ENGINE_m1217r38.json`.

### 7.1 The wander term (`network.emit_wander_term`, `network.closed_loop.carry.wander_term`)

Networks of day 316, 24 h, each a copy of its product's arm with the product path and the key changed (asserted):
LAm_on and LAm_off (broadcast clocks, precise orbit; `runs_lap/_rap_LAm_n316_24`), OGE_on (the precise a priori;
`runs_oge/_rap_OGE_n316_24`); runs `D:/GnssProcessorSupport/runs_wnd`, all exit 0. Users: the seven COVL starts of day
316 (hours 3 to 21, 3 h each), copies of `runs_qs10/_rap_qs_sp_316_<hh>`: R1w and R1o on LAm_on (the user's key on
and off), Pw and Po on OGE_on; all 28 exit 0.

- Keys off: LAm_on equals LAm_off on all 400,259 lines of `products.txt` once the `wnd=` tokens are taken out; R1o
  equals R1 (the order's reference) in every number of the grade.
- The tokens: 40,400 of LAm's 47,416 C records carry one. Satellites' median token on the broadcast clocks: GPS 1.61
  to 15.27 mm (median 2.32; 22 of 32 above the 2 mm floor), Galileo 1.20 to 12.89 mm (median 1.60; 7 of 28 above). On
  the precise a priori: GPS 0.16 to 0.44 mm, Galileo 0.15 to 0.71 mm, none above.
- Carry spans from minute 60 (`closed_loop_carry_spans.csv`, 1,680 positions a span): own error (carried less the
  anchor's update) rms / stated sigma (median) / share beyond 3 stated, mm:

| set | 30 s | 60 s | 120 s | 300 s | 600 s |
|---|---|---|---|---|---|
| R1o (equal to R1) | 8.69 / 5.18 / 5.4 % | 10.74 / 6.81 / 3.5 % | 13.88 / 9.09 / 2.9 % | 22.02 / 13.68 / 4.0 % | 34.49 / 19.06 / 6.7 % |
| R1w | 6.48 / 5.96 / 0.2 % | 8.25 / 7.62 / 0.4 % | 10.94 / 10.07 / 0.2 % | 17.29 / 15.17 / 0.2 % | 28.58 / 21.23 / 1.1 % |
| P10, Pw and Po (equal) | 4.10 / 4.83 / 0.0 % | 5.00 / 6.17 / 0.0 % | 6.33 / 8.18 / 0.0 % | 7.39 / 12.40 / 0.0 % | 9.38 / 17.31 / 0.0 % |

The bars of the order, each met:
- R1w beyond 3 stated sigmas at 30 s at or under 1 %: 0.2 % (R1 5.4 %).
- The own error not larger than R1o's at any span: smaller at every span. The term widens the carry rows of the
  wandering satellites, so the carry solve weights them less; the filter does not read it.
- Pw within 0.1 mm of P10 and its stated sigma at 30 s at most 15 % wider: equal to the digit. On the precise a priori
  no token is above the floor (0 of 1,361,784 rows widened over the seven starts), so the term adds nothing.
- Integers and updates byte-equal between w and o: `closed_loop_trace.csv` and `closed_loop_sat_trace.csv` equal at 7
  of 7 starts for both pairs.
- Keys off: above.

The 1 s output (`closed_loop_carry.csv`, from minute 60): R1w 18.7 to 19.6 mm rms against the site by seconds since
the update, R1o 18.7 to 20.4 mm; no second beyond 3 stated and none refused in either. Run end of R1w: 75,660 to
136,332 carry rows widened a start (of 176,863 to 220,619 that took a token); the satellites' last bare token, median
2.23 to 3.39 mm.

### 7.2 The stamped-record leave-out and the broadcast records on the wire (by their cases)

Branch `user/brdc-records-wire-2026-12-17`: 11867fc (step 1: the stamped-record leave-out on every broadcast-referenced
wire, "brdc:" and "sp3+brdc:", and the replay's check of the navigation file the S line names), 3e3b153 (step 2:
`network.emit_brdc_records`, default off), 33d47b0 (a test read the S line with "\n" while the writer's text-mode
stream ends lines with "\r\n" on Windows; the test now reads line by line, the writer is unchanged). Merged in round
38.

The Debug suite of round 38 (two shards, the binary of 4f2a8c1): 6,665 cases, 6,556 passed, 107 skipped, 2 failed
(NetworkRunTracesOpenSet: the trace record's counts after 644cd67, fixed in 170d89e and 11 of 11 there);
`gnss_simulator_selftest` 99 of 99. Every case of the two steps passed: BrdcRecordsWire 8 (among them
TheStampedClockWireCoversBothBroadcastWires and TheNavigationFileANativeBroadcastClockNames), BrdcNoHoldWire 5,
BrdcNoHoldConfig 5, BrdcWireStampedRecord 3 (behind: left out once, then back with the gap; ahead or without a stamp:
nothing; out of view while left out: stays open), BrdcWireOrbitPin 3, BrdcWireCutOver 1; and of the wander term
WanderTerm 6, WanderTermCarry, WanderTermConfig, WanderTermEmitter, WanderTermStore and WanderTermWire 1 each. The
runs of the records on the wire (arms R and W of `LIVE_BRDC_CLOCK_USER.md` section 4) are in card
[LVU](../realtime/LVU-LIVE-USER.md).
