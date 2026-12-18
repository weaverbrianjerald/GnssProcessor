# SSP: the serial part of the network epoch split station by station, identical output

**STATUS**

- **id:** SSP
- **topic:** perf
- **status:** open
- **summary:** Pre-registered 2026-12-18 on the author's decision for the computing load, relayed by the managing session: the serial split first ("Split serial seems helpful regardless so perhaps we start there then try cheaper channels after"), the cheaper extra channels after it. The per-station kernels that still run in one thread outside the parallel sections of card PES are split the PES way, one stage at a time, each behind its own key, default off, output identical to the byte. Measure first: one sampled profile per bracket on an empty machine before any code.
- **dates:** 2026-12-18 (pre-registered; the candidates and the forecast at the desk; nothing measured, built or run for this card yet)
- **knobs / posture:** none yet. Each stage adds one key `network.parallel_<stage>` (default false, a ledger row in the stage's commit); with the key on, products and every trace equal the key off to the byte, on the same build.
- **code:** branch `perf/serial-split-2026-12-18` from `int/2026-12-01` at `f82b3b2`, worktree `D:/GnssProcessorSupport/worktrees/serial_split` (no build tree yet).
- **run dirs:** scripts, tables and outputs in `D:/GnssProcessorSupport/gates/serial_split_2026-12-18/`; the desk sources in `D:/GnssProcessorSupport/gates/compute_load_2026-12-17/tsweep/` (`SERIAL_MAP.md`, `TSWEEP_LAW.md`, `TSWEEP_READ.md`).
- **source:** the author's words of 2026-12-18 as relayed; `SERIAL_MAP.md` (the serial part of the epoch by sub-block, from the sweep's section timers, engine m1217sv1c); the sampled profile of card [OPS](OPS-OPTIMIZATION-STAGE.md) (engine m1206r21, `gates/optimization/r21_e_top.txt`); card [PES](../../record/refound/PES_parallel_epoch_stages_2026-10-29.md), the model.

**Outcome.** Pre-registered; no result yet. In the production posture (GPS + Galileo, two bands, 55 stations, 4 threads, measure-only keys off) the epoch is 410 ms, 215 of them outside the timed parallel sections. Eight per-station kernels there are candidates, 50 to 95 ms held by the desk estimate; the rest is serial by nature (elections, ordered decisions, pooled statistics, the eigen decompositions of the shared normals, the emit). Forecast at 60 stations: 447 to about 400 ms at 4 threads, about 360 to 295 ms at 20, estimates until the profile.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. Question

Which per-station work of the network epoch still runs in one thread outside the parallel sections, how much of the epoch it holds in the production posture, and how much of it can run in parallel with every output identical to the byte?

The author's reason for this order, as relayed: the split keeps one joint solution (against the followers of an extra channel, "I don't like that it segments the solution"), so it is taken first; the cheaper channels follow.

## 2. What is not retried, and the model

- Card PES (closed) split seven stages the same way and armed them: `parallel_station_normals`, `parallel_schur_columns`, `parallel_redundancy_census`, `parallel_carry_harvest`, `parallel_iono_traces`, `parallel_coupling_prepare`, `sbasis_values_first`. Its pattern is this card's: produce per station into the station's own slot in parallel, consume in station order in one thread, byte identity on the same build.
- Card EPC cut the plain costs (wait policy, caches, readers); card OPS profiled five runs and built its class 1 package P1 (the attribution frame refilled in place, the chord floats reused by the chain-frame observer). Their profiles are on older engines and with every trace on, so they guide this card's estimates and do not replace its profile.
- The station solutions are already held once per epoch (`NetworkNormalEquations::holdStationSolutions`, `src/core/network/solve/NormalEquations.cpp`): the harvest, RAIM and the gross line-of-sight decision read the held vector. Splitting that one loop splits the reconstruction for all of its readers.

## 3. The candidates, by time held (desk estimates)

The epoch in the production posture (case GEp of the sweep, 2026 day 146, 55 stations, 02:00 to 03:00, 4 threads, engine m1217sv1c): 410.2 ms; assembly 124.7, reduce 29.4, solve 1.8, covariance inverse 6.2, covariance consumers 32.9, other 215.1. The candidates sit in "other". A time held marked [E] is a desk estimate from the bracket's timer, the 1-thread against 4-thread ratio of that bracket and the share of the kernel in card OPS's profile; the profile of section 4 replaces each. The gain assumes the PES efficiency: the split part runs 2.5 to 3 times faster at 4 threads and 5 to 8 times at 20.

| stage | the kernel (where) | bracket, ms at 4 thr (1 thr) | held [E], ms | gain at 4 thr [E] | gain at 20 thr [E] | serial by nature in the bracket, stays |
|---|---|---:|---:|---:|---:|---|
| S2 ring-fix readings | `networkRingFixDecideReadings`: per station `chainChordFloats` with the block conditional covariances (`src/core/network/ar/RingFixDecide.cpp`, the station loops near lines 505 and 952) | sol-prep 36.3 (42.1) | 15 to 25 | 9 to 17 | 12 to 22 | the ring fix's decisions in their order (odds gate, held first), the constellation median test, the copy of the shared covariance |
| S4 slip-scan tails | the raw observables of every station and each drain's per-station test (T0, MW refloat, IF-TD, wind-up, gap re-entry), after the parallel scan (`slip/PassASlipScan`, `slip/PassASlipDrains`) | slip-scans 46.7 (120.5) | 10 to 20 | 6 to 13 | 8 to 18 | the inserts into the shared slipped sets, the events in station order, the IF-TD pool and its cross-station median, the datum-slip re-reference |
| S5 pre-assembly loops | the prefilter's per-station row loop, the per-station candidate building, the admission screen's per-station median | pre-asm 37.6 (44.7) | 8 to 15 | 5 to 10 | 6 to 13 | the phase-datum election, the column registration (its order is the column order), the ring fix's hold stages |
| S3 harvest station block | `networkHarvestStationBlock`: per station the local solution and `conditionalLocalVarianceDiag` (`carry/LocalCarryHarvest`) | leveling 18.4 (20.7) | 5 to 10 | 3 to 7 | 4 to 9 | the walk that writes the arcs and the border, the block harvests, the border's network-wide compression |
| S7 roster fill | the signal roster's per-station fill of `by_station[i]` | roster 12.3 (13.4) | 4 to 8 | 2 to 5 | 3 to 7 | the arc ledger's advance and its events (a produce-then-consume split as in PES) |
| S6 RAIM station loop | per station the residuals and `rowRedundancy` (`qc/` RAIM) | raim 9.5 (9.7) | 4 to 7 | 2 to 5 | 3 to 6 | the pooled sigma0 and the attribution |
| S1 station solutions | `holdStationSolutions`: per station `N_sr^T x_s`, a solve with the factor already held, the sum-zero and DD-prior corrections (`solve/NormalEquations.cpp:2206`) | solve-glue 31.7 (29.5) | 2 to 6 | 1 to 4 | 2 to 5 | the rank gate's eigen decomposition and heal, the S-basis completion's spectrum (one dense problem each, growing as the cube of the shared columns) |
| S8 gross line-of-sight loop | the decision's per-station residual test, reading the held solution | sol-prep, inside S2's bracket | 1 to 3 | 1 to 2 | 1 to 3 | the declarations in station order |
| **all eight** | | | **49 to 94** | **29 to 63** | **39 to 83** | |

Reading. S1 is the loop named first in `SERIAL_MAP.md`; by the desk estimate it is small, because the factor of each station's block is computed in the parallel reduce and the loop only applies it. Card OPS's round 21 profile, taken after the hold was built (commit `e138291`), has the hold below 1.2 % of the main thread (it is not among the functions at or above that share) and the reconstruction over all its callers at 2.0 %. The larger part of solve-glue is the two eigen decompositions, serial by nature. The ring fix's per-station chord floats (S2) are by the same profile the largest per-station kernel outside the parallel sections (5.9 % of the main thread, 3.4 points of it the block conditional covariances). The order of the stages follows the profile, not this table.

Outside the candidates: emit and store 9.9 ms (serial by nature: re-base, connected components, the file write), the frame diagnostics and the stash in the production posture 12.5 ms (the census walk and the variance-factor flush), the rest 0.2 ms.

## 4. Measure first (before any code)

One sampled profile of the Release engine in the production posture, read by bracket and by function on the main thread, with the stack sampler of card OPS (`gates/optimization/dbh_sampler2.py`, 50 ms, about 0.12 ms held per sample, 0.2 to 0.6 % of the wall) and its fold (`prof18/cdb_fold18.py` with a symbol folder):

1. The engine: the Release of this card's base with its program database saved apart before any later link of that tree (the `sym_save.py` step of OPS). Candidate: m1218gle (`qc/gross-los-tested-edges-2026-12-18`, int `f82b3b2` merged, its new key off), equal to the engine of record m1218spr on round22-prep's 44 runs once its equality passes; no build for the profile.
2. The arm: the sweep's `runs_tsweep/_ts_GEp_t4` (3 h from 00:00, 55 stations, GPS + Galileo, the production posture), copied with only the run paths changed; and the same arm at 20 threads (case GEp was not run at 20 in the sweep).
3. The runs, one at a time on one ticket that holds all six slots: two sampled runs at 4 threads, one unsampled twin at 4 threads (the sampling cost, and the timing before), one sampled run at 20 threads. About 151 s a run (the sweep's wall of that arm), about 11 minutes in all.
4. The reading (no window): each bracket of section 3 by function, inclusive; each candidate's share of the main thread, its seconds by the twin's section timers; the table of section 3 rewritten with measured values and the stage order fixed.

## 5. A stage (one per round)

1. Code: the kernel's loop produces per station into the station's own slot inside an OpenMP region (static schedule), the shared writes after it in station order in one thread; one key `network.parallel_<stage>` read through `NetworkKnobs`, default false, its ledger row in the same commit; unit cases that compare the slot contents and the shared writes with the key on and off.
2. The bar, to the byte: round22-prep's 44-run equality with the key off against the engine of record; the same 44 runs with the key on against the key off on the same build.
3. Timing: the twin pair of section 4 (4 threads, and 20 threads for the 20-thread column) before and after on an empty machine, section timers and run wall.
4. Arming is the author's, through the ledger and the generator, as for every key.

## 6. Forecast for the whole card

At 60 stations today, production posture: 447 ms at 4 threads [E: GEp's 410.2 ms at 55 scaled by GE's 55 to 60 ratio of the law, 532 / 488.4]; about 360 ms at 20 threads [E: GE's 399.2 ms less the measure-only part, then the same scaling; GEp was not run at 20 threads]. After the eight stages: about 400 ms at 4 threads (380 to 415) and about 295 ms at 20 threads (270 to 318). What stays serial by nature in "other" is about 120 to 165 ms at 55 stations, and the two eigen decompositions in it grow as the cube of the shared columns (55 times at the forecast's T2).

## 7. Later (not before the first stage)

The followers of an extra channel: a half page on which follower parameters are station-local (eliminable exactly inside each station's block, as the border reduction does for the station-local states) and which are network-wide (a bias per satellite signal), so that the design can be put as "exact where possible, followed only where measured harmless".
