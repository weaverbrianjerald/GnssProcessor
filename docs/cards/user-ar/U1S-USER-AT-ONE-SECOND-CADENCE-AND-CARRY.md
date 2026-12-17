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

**Outcome.** Coded on branch `user/carry-1s-2026-12-16` (from the int tip 7188a95): the cadence key and its twelve
settings, the user's buffer with the 30 s decimation's flag rule, the carry (rows from the filter's own model
functions at both ends, one clock per system, a residual test, the geometry-free test by elevation), its trace and
run-end lines, the guard warning under the default, the replay and live entries. The geometry-free bounds are
measured (section 3). Run 1 (equality to the byte at the network's epochs, 18 starts) has not run yet.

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
