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

**Outcome.** Built on branch `user/carry-1s-2026-12-16` (from the int tip 7188a95, merged with int bfa9aef), default
`every_epoch` byte-identical. Run 1 passed: 20 of 20 starts equal to the byte at the network's epochs, on three
engines. Runs 2 and 3 found the carry wrong past 30 s of span (its two ends read different SSR records), fixed in
e1ecd27. After the fix the carry's error is 4.7 mm rms at a span of 30 s and 7.7 mm at 120 s on COVL, 5 to 8 mm on the
simulator's moving user; the outage constant is fixed at 120 s (section 4). Open: the carry's stated sigma,
conservative by 4 to 5; the full unit suite. Arming is the author's.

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
