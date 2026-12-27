# SSP: the serial part of the network epoch split station by station, identical output

**STATUS**

- **id:** SSP
- **topic:** perf
- **status:** open
- **summary:** Pre-registered 2026-12-18 on the author's decision for the computing load, relayed by the managing session: the serial split first ("Split serial seems helpful regardless so perhaps we start there then try cheaper channels after"), the cheaper extra channels after it. The per-station kernels that still run in one thread outside the parallel sections of card PES are split the PES way, one stage at a time, each behind its own key, default off, output identical to the byte. Measure first: one sampled profile per bracket on an empty machine before any code.
- **dates:** 2026-12-18 (pre-registered; the candidates and the forecast at the desk); 2026-12-18 (the profile of section 4 measured: S2 then S4 recommended, the other six not); 2026-12-18 (ruled: S2 the first stage, S4 decided after S2's measured gain, S1, S3, S5, S6, S7 and S8 closed; S2 written at the desk, its build after integration round 45); 2026-12-18 (stage S2 built on int `9af42de` as m1218s2: the Debug cases, the 44-run equality key off and key on identical to m1218r45, the timing in three pairs, the third of record); 2026-12-18 (S2 accepted, its merge through the next integration round; S2 against the earthquake response's route A read at the desk; S4 sequenced, not built; the followers page of section 7); 2026-12-21 (S2 beside the earthquake response and the station verdict: identical; the followers' deciding read); 2026-12-21 (the count of the shared block: a station's rows are full over it; three desk figures corrected)
- **knobs / posture:** stage S2: `network.parallel_ring_fix_readings` (loader default false; armed since 2026-12-21 in the 14 reference files, last heading). Each stage adds one key `network.parallel_<stage>` (default false, a ledger row in the stage's commit); with the key on, products and every trace equal the key off to the byte, on the same build.
- **code:** the desk and the profile on branch `perf/serial-split-2026-12-18` from `int/2026-12-01` at `f82b3b2`, worktree `D:/GnssProcessorSupport/worktrees/serial_split` (no build tree); stage S2 on branch `perf/serial-split-s2-2026-12-18` from `int/2026-12-01` at `9af42de` (integration round 45), worktree `D:/GnssProcessorSupport/worktrees/ssp_s2`, its commit `feac7ee`, engine m1218s2.
- **run dirs:** scripts, tables and outputs in `D:/GnssProcessorSupport/gates/serial_split_2026-12-18/` (stage S2's in its folder `s2/`; runs `D:/GnssProcessorSupport/runs_s2eq_off`, `runs_s2eq_on`, `runs_s2t`, `runs_s2t2`, `runs_s2t3`; the earthquake pair `s2/interplay/`, runs `D:/GnssProcessorSupport/runs_s2ip`); the followers' read in `D:/GnssProcessorSupport/gates/followers_2026-12-21/`; the count of the shared block in `D:/GnssProcessorSupport/gates/userside_1221/`; the desk sources in `D:/GnssProcessorSupport/gates/compute_load_2026-12-17/tsweep/` (`SERIAL_MAP.md`, `TSWEEP_LAW.md`, `TSWEEP_READ.md`).
- **source:** the author's words of 2026-12-18 as relayed; `SERIAL_MAP.md` (the serial part of the epoch by sub-block, from the sweep's section timers, engine m1217sv1c); the sampled profile of card [OPS](OPS-OPTIMIZATION-STAGE.md) (engine m1206r21, `gates/optimization/r21_e_top.txt`); card [PES](../../record/refound/PES_parallel_epoch_stages_2026-10-29.md), the model.

**Outcome.** Stage S2 armed 2026-12-21 in the 14 reference files. Profile measured 2026-12-18 (engine m1218gle, equal to the engine of record; production posture, 55 stations). At 4 threads the main thread holds 224 of 413 ms per epoch serially (sampled; the unsampled epoch is 386 ms), at 20 threads 253 of 314. Two candidates can be split at scale: S2, the ring-fix readings (34 ms done per station of 40.5 held), then S4, the raw observables (13 of 18.7). The other six hold work that is serial by nature or under 3 ms each. The card as measured: 386 to about 355 to 362 ms at 4 threads (6 to 8 %), 314 to about 271 to 279 ms at 20 (11 to 14 %), below the desk forecast of 10 and 18 %. Ruled the same day: S2 is the first stage, S4 is decided after S2's measured gain, the other six are closed. About 70 ms more is serial outside the eight; a different algorithm, not a split, would have to take it. Stage S2 built on int `9af42de` (m1218s2, key `network.parallel_ring_fix_readings`, default off): output identical with the key off and on (the 44-run equality against m1218r45), and in the clean timing pair the epoch 6.6 % shorter at 4 threads (424 to 397 ms) and 9.9 % at 20 (340 to 306 ms); at the profile's machine state about 24 and 28 ms, against the forecast 19 to 23 and 26 to 31. Accepted the same day; it merges through the next integration round with its key off (arming: the author's one question, as an identical-output stage), and it reads the epoch's final solve, after the earthquake response's re-solve. S4 (6 to 8 ms at 4 threads) and the 25 to 30 ms that only a different algorithm reaches are sequenced, not built. The followers (section 7): eliminating a followed signal's station-local columns exactly keeps every correlation at the joint solve's cost, less a scalar pivot of its ambiguities (about a third of a third band's station columns); a sequential follower gives up what the joint GPS L5 measured on day 146, about 3 points of held share in hour 2 and nothing after hour 3. Read 2026-12-21: that gain comes back at every new arc of a converged network (+4.4 points of the first 30 minutes on satellites that send L5, none on the others), so what a separated solution loses is real and local to the station's block. The key of S2 on and off is identical beside the earthquake response and the station verdict.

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

## 2026-12-18: the profile, measured (the run of section 4)

**Runs.** Engine m1218gle: branch `qc/gross-los-tested-edges-2026-12-18` at `534ce21` (int `f82b3b2` and the gross-row key, off), sha256[:16] `49d5abbf4644f67d`, equal to the engine of record m1218spr (`6ae0fa8016f68568`) on round22-prep's 44 runs (0 differ, 4,533,791 log lines compared). Its program database is saved apart (`sym_m1218gle`). The arm is `runs_tsweep/_ts_GEp_t4` with only the product path changed, and `network.parallel_max_threads` 20 in the 20-thread run: `D:/GnssProcessorSupport/runs_ssp/_prof_GEp_{t4_s1,t4_s2,t4_twin,t20_s1}`. One ticket of six slots, 10:53:30 to 11:03:36, nothing else on the machine; every run exit 0. Walls: sampled 164.3 and 161.8 s, the twin 150.8 s (the sweep's 151.0 s), 20 threads sampled 124.7 s. Reader `gates/serial_split_2026-12-18/ssp_read.py`; outputs `prof_read.txt` (whole loop), `prof_read_0203.txt` (02:00 to 03:00), `prof_read_drill.txt` (callers and callees of each stage) and their `.json`.

**The sampling cost is 7 %, not 0.2 to 0.6 %.** The sampled epochs average 412.5 and 414.0 ms against the twin's 386.3 ms (x 1.068 and 1.072): the sampler stops every thread at each sample, workers included. The times below are in the sampled run's own milliseconds; the twin's are 0.935 of them at 4 threads. No 20-thread twin was run.

**Reading.** A main-thread sample is serial (running, no OpenMP frame in its stack), parallel (an OpenMP frame in its stack: the main thread's share of a region or its wait at the join) or waiting. 4 threads, whole loop (360 epochs, 5,238 samples): serial 224.4 ms and parallel 188.9 ms of a 413.3 ms epoch. 20 threads (1,808 samples): serial 252.5 ms and parallel 61.7 ms of 314.1 ms. The bracket sums agree with the engine's own timers (slip-scans 46.6 against 44.6 ms, pre-asm 31.2 against 31.4, raim 7.7 against 8.0); sol-prep reads 57.0 against its timer's 26.5 because the D0 line books the covariance consumers (28.8 ms) apart. The window 02:00 to 03:00 (120 epochs) gives the same order within the errors (S2 41.7, S5 29.2, S4 18.8 ms).

The table of section 3 with measured values (serial ms per epoch in the sampled runs, plus or minus one standard error; the split part and its gain are read from the callers and callees of each stage):

| stage | held, 4 thr | held, 20 thr | of it done per station (4 thr) | serial by nature, stays (4 thr) | gain 4 thr: bound / expected [E] | gain 20 thr: bound / expected [E] |
|---|---:|---:|---|---|---:|---:|
| S2 ring-fix readings | 40.5 +- 1.7 | 41.2 +- 2.5 | 34.2: `chainChordFloats` 31.6 (of it `blockConditionalCovariances` 30.5: one small product per station, Eigen pinned to one thread inside the loop), the station's chord rows 1.0, its column map 0.3, the residual product 1.3 | 6.3: the decisions in station order, the link maps | 25.7 / 19 to 23 | 33.5 / 26 to 31 |
| S4 slip-scan tails | 18.7 +- 1.2 | 19.5 +- 1.8 | 12.7: the raw observables, computed 6.2 and qualified 6.5 (rows per station; the wavelength helper and the counters are shared) | 6.0: the drains (the GF arc jump 1.8, IF-TD, the band jumps 0.8) | 9.5 / 6 to 8 | 13.2 / 9 to 12 |
| S5 pre-assembly | 28.3 +- 1.4 | 31.6 +- 2.2 | under 3 | the chain datum election 13.4 (its family election 8.8), the coupling factor 2.2, the hold releases 1.8 | under 2 | under 3 |
| S7 roster | 12.5 +- 1.0 | 12.9 +- 1.5 | about 1 (the roster cells) | the arc ledger's observe and advance; the admitted-side audit `networkSignalRosterAudit` 6.9 | under 1 | about 1 |
| S6 RAIM | 7.7 +- 0.8 | 10.8 +- 1.3 | about 3 (the residual products 2.3, the row admission) | the prior channel 2.2, the pooled sigma0 | about 2 | about 3 |
| S8 gross line of sight | 4.4 +- 0.6 | 7.1 +- 1.1 | 2.6 (the station code rows) | the declarations | about 2 | about 4 |
| S1 station solutions | 1.1 +- 0.3 | 3.0 +- 0.7 | 1.1 | | under 1 | about 3 |
| S3 harvest station block | 0.3 +- 0.2 | 0.0 | 0.3 | | 0 | 0 |

Bound = the part done per station x (1 - 1/threads). Expected [E] = 75 to 90 % of the bound (the fork and join of one more region per epoch, stations of uneven size).

**Order by measured time held:** S2, S5, S4, S7, S6, S8, S1, S3. **By what a split can take:** S2 (34 ms), S4 (13 ms), then the other six under 3 ms each.

**Recommendation.** Two stages are worth a round each: S2 first (19 to 23 ms at 4 threads, 26 to 31 ms at 20), then S4 (6 to 8 ms and 9 to 12 ms). The other six are not: the time of S5 is the chain datum election (serial by nature), that of S7 the ledger's walk and its audit, and S6, S8, S1 and S3 gain about 2 ms or less each at 4 threads; none is nearly free. Before S2 is coded, the estimator's two calls (`reconstructStation`, and `blockConditionalCovariances` through `datumFrame_` with its scratch matrix) are read for writes, so that the station loop may call them from several threads; the record of the chord floats (`ringFixChordFloatsRecord`) and every decision stay in station order after the loop.

**The card as one number, measured.** At 55 stations and 4 threads: 386 ms (the twin) to about 355 to 362 ms, 6 to 8 %. At 20 threads: 314 ms (sampled) to about 271 to 279 ms, 11 to 14 %. The pre-registered forecast (about 10 % and 18 %) is not reached by the split alone: the desk took S5 and S7 for work done per station, and it is not.

**Measured in passing (serial, outside the eight candidates; not proposed here):** the solve glue's dense work on the shared normals, 36.8 ms at 4 threads (the dense prior fold 10.3, the S-basis completion 9.6, solves with the shared factor 9.8), one dense problem each, with Eigen pinned to one thread inside the loop; pass B's consume in station order, 12.6 ms (the commit 6.2, the station prior's rank update 5.4); the epoch's end freeing the observation vectors and the station assemblies, about 6 ms; the harvest's copies of the carried blocks (`LocalCarry`, the vectors of coupled shared terms), about 3 ms; the built-in user, 6.9 ms.

## 2026-12-18: the ruling on the stages, and the serial time outside the eight

**The ruling (the managing session, the same day, on the measured section above).** S2 is the first stage: the ring fix's chord floats and their block conditional covariances, 34 ms of work done per station, 19 to 23 ms expected at 4 threads and 26 to 31 ms at 20. S4 is the second, decided after S2's measured gain is in. The author hears the card as measured (6 to 8 % at 4 threads, 11 to 14 % at 20). S2 is written at the desk now; its build waits for integration round 45, and its branch is cut from the int tip after that merge, so that its one engine is built on what is in int. Its bar: round22-prep's 44-run equality with the key off and with the key on (identical to the byte both ways), and the timing pair on an empty machine (the profile's arm, unsampled, key off and on, at 4 and 20 threads: four runs, one six-slot ticket).

**Closed, not worth a round (measured at 4 threads, sampled ms per epoch; at 20 threads in brackets):**

- S1 station solutions: 1.1 held (3.0); all of it per station, gain under 1 ms (about 3).
- S3 harvest station block: 0.3 held (0.0); gain 0.
- S5 pre-assembly: 28.3 held (31.6); the chain datum election 13.4 (17.5 at 20), serial by nature, the per-station part under 3 ms.
- S6 RAIM: 7.7 held (10.8); per station about 3 ms (the residual products 2.3, the row admission), gain about 2 ms (about 3).
- S7 roster: 12.5 held (12.9); the arc ledger's observe and advance and the admitted-side audit (6.9), per station about 1 ms.
- S8 gross line of sight: 4.4 held (7.1); per station 2.6 ms (4.3 at 20), the station code rows; gain about 2 ms (about 4).

**The serial time outside the eight (sampled ms per epoch at 4 threads; read from `prof_read_outside.txt`, the callers and callees of each piece).** About 70 ms is held there. A split does not take it; whether a different algorithm could is said piece by piece. The savings are desk estimates [E], each a card of its own if pursued, and none keeps the output byte for byte unless said.

| piece | held | what it is | a different algorithm |
|---|---:|---|---|
| the dense prior fold (`networkInjectD2CarryPrior`, `d2FoldDense`) | 10.3 | each epoch turns the carried covariance of the shared block back into information: an LDLT of the correlation matrix and a solve against the identity (5.5 of it in the triangular solves), after the previous epoch's solve turned information into that covariance (the covariance inverse, 5.0 ms in the D0 line) | carry the information form (or its factor) and add the process noise by a low-rank update: the round trip goes, about 8 to 10 ms [E]; the numbers change (not byte identical) |
| the S-basis completion (`networkSbasisCompletion`) | 9.6 | the eigenvalues of the reduced shared normals every epoch (7.3; the vectors only on an epoch with a row to form) and the reduction (2.2) | the gauge count and the cluster test read only the smallest eigenvalues: an inertia count (one LDLT of N - tau I per threshold the test uses) or last epoch's null space kept and re-decided only when the column set changes, about 5 to 7 ms [E]; the decision must stay the same, so it is checked against the eigen solver on every epoch of a run before it replaces it |
| pass B's commit (`commitStation`) | 6.2 | on the AVX2 build every station adds its whole shared block (`N_ss_ += f.N_ss`, about 342 x 342), most of it exact zeros; the SSE2 build's sparse formation already adds only the touched square | add only the station's touched square on every build: under 1 ms; the same sums but for the sign of a zero, so byte identity is to be checked, not assumed |
| pass B's station prior (`addStationPrior`) | 5.4 | rank-one updates of the station's own local factor (5.0), done inside the serial consume | not an algorithm but a split outside the eight: the update touches only the station's own block and can move into the parallel produce, about 4 ms at 4 threads and 5 at 20 [E] |
| the epoch's frees (the spine) | about 6 | the observation vectors (4.3) and the station assemblies (1.6) freed on the main thread at the end of the epoch | keep the buffers from epoch to epoch (clear, do not free) or free them on a worker: about 5 ms [E]; no number changes |
| the primary solve (`solveSharedConstrained`) | 5.9 | the one factorization of the shared system the epoch needs | none beyond a faster factorization |
| the within-epoch assessment (`networkWithinEpochAdapt`, `weAssess`) | 6.7 | each station's residuals, then the pooled robust sigma0 and median-polish effects | the per-station residuals are work done per station (a later split candidate, about 3 to 4 ms [E]); the pooled medians stay |
| the code-bias datum, the column registration | 3.2, 3.3 | ordered registration of this epoch's columns and the bias datum | none found (the column order is the registration order) |
| the harvest's copies (`LocalCarry::operator=`, the coupled shared vectors) | about 3 | carried blocks copied where they could be moved | move instead of copy: about 2 to 3 ms [E]; no number changes |
| the roster audit (`networkSignalRosterAudit`) | 6.9 | the arc ledger's admitted-side rows and lifecycle each epoch | whether every epoch needs it is a question of the audit's purpose, not of its algorithm; not examined |
| the built-in user (`RealTimeEngine::processEpoch` in emit-store) | 6.9 | the held-out consumer's epoch, run in the producer's thread | not examined (it could overlap the next epoch's reading) |

Taken together [E]: about 25 to 30 ms by different algorithms (the fold, the S-basis count, the commit, the frees, the copies), about 7 % of the 386 ms epoch at 4 threads, and about 4 ms more by moving the station prior into the produce. That is where a further 10 % would have to come from after S2 and S4.

## 2026-12-18: stage S2 built and measured (m1218s2)

**Branch and engine.** On the managing session's word after integration round 45, the stage branches from `int/2026-12-01` at `9af42de` (round 45: card SRA's absent update and the gross line of sight's tested edges, both keys off): branch `perf/serial-split-s2-2026-12-18`, worktree `D:/GnssProcessorSupport/worktrees/ssp_s2`. This card's three commits are moved onto it, then the stage's commit `ad95cf8` as `feac7ee`. The move had three conflicts, each in a list or a generated file: `docs/refound/CARDS.md` (card SRA's entry and this card's, both kept), `tests/support/ConfigDumpGenerated.inc` and `docs/CONFIG_promotion_ledger.md` (both regenerated by their generators). Checks on the moved branch: the config dump current, `nom_epoch_lint` PASS, `nom_n4_verify --whole` PASS, `docs_record.py verify` PASS (golden verify included). The Release m1218s2, sha256[:16] `3b56d620b9804197`, was built 13:49:32 to 13:59:33 in one ticket of two slots (`gates/serial_split_2026-12-18/s2/`, markers `markers.log`).

**Debug cases.** The Debug build (a fresh tree, 14:24 to 14:43) and `gnss_tests` filtered to `RingFix*:*Chord*:ConfigDump*:*ConfigLoad*:*NetworkConfig*`: 232 of 232 passed in 58 suites (`s2/s2_cases.out`), among them the stage's three cases of `RingFixReadingsAheadTest` (every slot equal to the serial loop bit for bit at 1, 2, 4 and 7 threads; the edge stations read as the serial loop reads them; the reading on a frame equal to the estimator's call for the solve datum and another). The whole suite was not run: round 45's suite covers the tree the stage branches from.

**Equality, key off.** Round 45's 44-run kit (round22-prep's scripts; only the folder, the run root, the engine, the reference and the gate's name changed, by `s2/make_s2_eq.py`), runs `D:/GnssProcessorSupport/runs_s2eq_off` against m1218r45 (`runs_r45eq`): **44 runs, 0 differ**; 235 files that are not logs, 3 of them differing in timing columns only; 4,533,793 log lines compared (`s2/eq_off/s2_check_a.log`).

**Equality, key on.** The same kit with `network.parallel_ring_fix_readings` true in all 44 arms (`runs_s2eq_on`): products and every trace equal to m1218r45 (the 235 files, 3 differing in timing columns only); the logs differ by the two forecast lines and by nothing else (`s2/eq_on_read.py`, `s2/eq_on_read.txt`): the loader's ARMED line in all 44 runs, and in the network `_rap_a_BA8N_n146_6` the run-end line "39599 station-epoch(s) of chord readings computed ahead in parallel" (the parallel path taken on every station-epoch the ring fix read); 4,533,883 log lines compared.

**Timing: three pairs, the third of record.** The profile's arm (`runs_tsweep/_ts_GEp_t4`: day 146, 55 stations, GPS + Galileo, 3 h from 00:00), unsampled (`dbh_sampler2 --no-sample`, as the profile's twin), key off and key on, at 4 threads and at 20 (`network.parallel_max_threads` 20), each batch one six-slot ticket at priority 4; readers `s2/s2_timing.py` and `s2/s2t_norm.py`, outputs `s2/s2t_read*.txt`, `s2/s2t_norm.txt`, `s2/s2t_overlap_2.txt`. The products are equal in all twelve runs (sha256[:16] `6744018ce703337d`, key off and on, 4 and 20 threads). S2's part of an epoch is read as the engine's sol-prep timer (D0b, net of the cov-consumer time) plus D0's cov-consumers: the ring fix's decision runs inside sol-prep; with the key off its kernel calls are counted in cov-consumers, with it on they run ahead in a parallel region inside sol-prep and are not. The rest of the epoch is the control, which the key does not touch.

| batch | order | threads | epoch off -> on (ms) | control, on - off | S2's part off -> on | S2's part at the key-off run's machine state |
|---|---|---:|---|---:|---|---:|
| first, 14:53 to 15:02 (set aside) | key off first | 4 | 473.6 -> 395.7 | -41.2 | 80.6 -> 43.8 | -31.6 |
| | | 20 | 329.4 -> 251.8 | -37.7 | 75.2 -> 35.3 | -33.6 |
| repeat, 15:25 to 15:34 | key on first | 4 | 349.9 -> 373.3 | +38.5 | 54.8 -> 39.7 | -20.2 |
| | | 20 | 309.1 -> 285.5 | +5.2 | 69.1 -> 40.4 | -29.5 |
| third, 16:13 to 16:26 (of record) | a warm-up run not read, then key off first | 4 | 424.3 -> 396.5 | -0.8 | 70.1 -> 43.1 | -26.6 |
| | | 20 | 339.9 -> 306.2 | -1.1 | 75.3 -> 42.7 | -32.2 |

- **The first batch is set aside.** Its 4-thread key-off run (14:53:01 to 14:56:07) ran inside the clean-up of D: (32,073 run folders deleted from 14:51:35 to 14:57:01, as the managing session reported), and so did the first 96 epochs of the key-on run; the key-off run's epochs are 123.7 ms longer than the same epochs of the repeat's key-off run. Its 20-thread pair, after the delete, still shows the control 37.7 ms apart.
- **The repeat** ran the key-on run first. The first run of the ticket, which began at 15:25:12 as the slots came free from another session's Debug build, was the slow one: its control 38.5 ms longer than the key-off run's, in every part the key does not touch. The last column carries S2's part to the key-off run's machine state: the ratio of S2's part to the control, epoch by epoch, times the key-off run's control. Its standard error over the 360 paired epochs is 0.4 to 1.0 ms; the repeat and the third differ by more, 6.4 ms at 4 threads and 2.7 ms at 20.
- **The third** ran a warm-up run of the 4-thread key-off arm first, not read; its controls move under 1.1 ms, so its totals are read as measured: **4 threads 424.3 -> 396.5 ms (-27.8 ms, 6.6 %), 20 threads 339.9 -> 306.2 ms (-33.7 ms, 9.9 %)**; wall 166.8 -> 155.9 s and 135.0 -> 123.1 s. S2's part falls 38 % at 4 threads and 43 % at 20 (37 % and 43 % in the repeat).
- **Against the forecast** (19 to 23 ms at 4 threads, 26 to 31 at 20, made at the profile twin's machine state, a 386.3 ms epoch at 4 threads): the third pair's machine was 10 % slower than the twin's (424.3 ms with the key off). Carried to the twin's state, S2 takes about 24 ms at 4 threads (27.0 x 386.3 / 424.3 = 24.6; the repeat's 20.2 x 386.3 / 349.9 = 22.3) and about 28 ms at 20 (32.7 x 294 / 339.9 = 28.3; the repeat's 29.5 x 294 / 309.1 = 28.1; 294 ms is the profile's sampled 20-thread epoch, 314.1 ms, at the 4-thread sampling factor 0.935, since no 20-thread twin was run). At 4 threads the gain is at the top of the forecast or 1 to 2 ms above it; at 20 threads it is inside it.

**State.** The key stays default off and its ledger row UNVALIDATED; nothing is armed. The equality stands against m1218r45, which equals the engine of record m1218r44c on the 44 runs (the managing session's note). S4, the second stage, is decided by the managing session on this gain, as ruled.

## 2026-12-18: stage S2 accepted; its merge, the earthquake response's route A, S4 sequenced

**Accepted** by the managing session on the third pair's figures (27.8 ms at 4 threads, 33.7 at 20), the first pair set aside with its reason. The key-on equality stands as run: against m1218r45, on `9af42de`. The branch merges through the next integration round (round 46's tip, round 47, the epoch schedule and this branch in one build; the whole Debug suite and the equality with every key off run there), not alone. Merge checks at the desk, no checkout touched (`git merge-tree`): onto int `38b8336` (round 44c) clean, the ledger JSON merged by git and parsing; onto ge-port-rows's `a51387b` (round 46, which contains `38b8336`) two conflicts, both in generated files (`docs/CONFIG_promotion_ledger.md`, `tests/support/ConfigDumpGenerated.inc`). In a throwaway worktree, regenerated by their generators, they pass both generators' checks, `docs_record.py verify` and `nom_epoch_lint` (`s2/merge_test.sh`, `s2/merge_test.log`).

**Against route A of the earthquake response** (round 46, `network.station_open_response`: a group of held stations at RAIM's station prominence is opened and the epoch solved again, the opened stations' position rows at the opening's variances). Read on the merged tree (`a51387b` with this branch):
- Route A re-solves inside the solve glue's stage 13, `networkWithinEpochAdapt` (`src/core/network/solve/SolveGlue.cpp:300`): `src/core/network/qc/RaimWithinEpoch.cpp:1692` to `1745`, the re-solve at `1724`, its landing at `1739`. The tier's other re-solves are in the same stage. The spine calls the solve glue at `src/core/network/driver/ApplicationNetworkEpoch.cpp:501`.
- S2's readings are computed in the ring fix's decision, after it: the spine's `networkRingFixDecide` at line 540 (539 on `1d40960`), through `src/core/network/ar/RingFixSeams.cpp:707` to `networkRingFixDecideReadings` (`src/core/network/ar/RingFixDecide.cpp:483`). That function builds the slots (`ahead`, line 519; the datum frame on the calling thread, line 522; the parallel loop, `src/core/network/solve/ChainChordTable.cpp:195`) and reads them in the same call (line 540). It is the only caller chain of the parallel loop.
- Nothing after line 540 solves again: the post-fit RAIM reads the solve's factored normals (`reconstructStation`, `rowRedundancy`), and routes B and C (`networkStationOpenAfterSolve`, line 642) open their stations from the next epoch.
- The slots live only inside that call; the two kernel functions the loop calls, `NetworkNormalEquations::reconstructStation` (`src/core/network/solve/NormalEquations.cpp:2178`) and `blockConditionalCovariances` (line 2571), are const and write no member.

So with both keys on S2 reads the epoch's final solution, as the serial loop does: no defect. The integration round carries one proof for it: an earthquake run in which route A fires, S2's key on against off, products equal.

**S4 sequenced, not built now** (the managing session's ruling): 6 to 8 ms at 4 threads (2 %) does not pay for a round with its build, two equalities and a timing. S4 and the 25 to 30 ms that only a different algorithm reaches stay on this card as sequenced, with these sizes; the card stays open. The key `network.parallel_ring_fix_readings` stays off; its arming goes into the author's one arming question as an identical-output stage of card PES's kind. The S2 worktree's Debug tree was deleted on the same ruling (19.7 GB); the equality and timing folders are kept.

## 2026-12-18: the followers, exact where possible (section 7)

The author's concern comes first (2026-12-18, relayed): cheaper channels move the limit away from the square of the columns, but "I don't like that it segments the solution. It seems like we might miss some interesting correlations or something if the solution is separated." Desk page, no build and no run; the counts below are from the sweep's GPS pair and GPS L1/L2/L5 runs (`runs_tsweep/_ts_G_t4`, `_ts_GL5_t4`: day 146, 55 stations, 4 threads, the run-start table "parameters as armed", first epoch) and `gates/compute_load_2026-12-17/second_channel/FOLLOWER_MEASURE_FIRST.md`.

**Which parameters, by reach.**

| signal added | station-local: eliminable exactly inside the station's block | network-wide: one per satellite signal, shared by every station that sees the satellite |
|---|---|---|
| a third band (GPS L5Q) | an ambiguity per line of sight (5.3 per station); a receiver phase bias and a receiver code bias (IFB) per station | a satellite phase bias and a satellite code bias per satellite: 42 shared columns for the 21 satellites with L5, 10.7 border columns in each station's block |
| a second channel on a band of the pair (L2C beside L2W) | phase: one integer offset per arc against the core's channel, no state (day 146: 6,218 of 6,222 arcs within 0.05 cycle of an integer, satellite means within 0.006 cycle); code: a receiver inter-signal bias | code only: a satellite inter-signal bias per satellite, whose value depends on the receiver make (C2X less C2W: JAVAD against Trimble 11.7 cm rms) |

Everything else a followed signal's rows touch (geometry, clocks, wet delay, slant ionosphere, phase colour) is the core's own state.

**What an exact elimination keeps, and what it costs.** The station's border reduction already eliminates every station-local column exactly, so eliminating a followed signal's local columns inside the station's block keeps every correlation: it is the joint solve's own arithmetic, in another order. The network-wide biases cannot be eliminated at a station, because they are what ties the stations together; an exact form keeps them in the shared solve and in the border of each station that sees the satellite.
- **Columns:** at the first epoch L5 adds 18.0 columns per station block (5.3 ambiguities, 2 receiver biases, 10.7 satellite biases; the window median is +17.0, from 90.3 to 107.3) and 42 shared columns (192 to 234).
- **Time, measured** (G against GL5, 4 threads, 3 h, `TSWEEP_LAW.md`): the epoch from 155.3 to 221.7 ms (+66.4, +43 %). The station block (assembly, reduce, covariance consumers) takes +27.8 ms of it, the per-row work outside the solve (slip scans, admission, solution preparation, traces) +37.9 ms, and the shared solve and inverse of the 42 bias columns +0.7 ms.
- **Fill:** none that the core lacks. Inside a station's block the receiver clock already couples every line of sight, and the reduction already makes the station's border dense; the shared normals gain the 42 columns, coupled to the satellite clocks and biases seen at common stations, for 0.7 ms.
- **What structure gives back:** an ambiguity whose only rows in the epoch are its phase row and its carried prior (in the reference posture a conditional variance with a regression on the border, `carry_conditional_coupling`, and no block among the station's ambiguities) can be eliminated as a scalar before the station's dense block is formed. Its two rows become one over the same columns, with no new fill. That takes the 5.3 ambiguities out of L5's 18.0 new columns per station; on the pair's measured station-block exponent (2.82 on the window's columns, 107.3 to about 102.3) it saves about 9 of the 28 ms. Held chords tie a station's ambiguities together, so those pivot as a block. The same pivot would apply to the core's own ambiguities (17.8 of the pair's 90.9 columns per station at the first epoch). That is a desk inference, to be checked in the code before any build, and its output would not equal the present one to the byte (another elimination order rounds differently).

So an exact form costs the joint's arithmetic less the pivot, and stays on the station law (columns to the power 2.2 to 2.8); the per-row work is linear in any form.

**What a sequential follower drops, measured.** A follower solves the core first and the followed signal against the held core: the followed signal's information never reaches the core's clocks, ionosphere, wet delay and pair integers, and its biases' stated sigma must add the core's. The two networks of day 146 that differ by GPS L5 alone (`runs_gps/_rap_sfc_n146_6` against `runs_gps/_rap_e26l5_n146_6`, `FOLLOWER_MEASURE_FIRST.md` section 2) measure those cross terms:
- The joint holds the pair's integers earlier: +1.35 and +3.33 points of held share in hours 1 and 2, +5.6 at its peak (minutes 60 to 70), and 27 links held that the two-band network never held.
- In hours 3 to 6: -0.17 points (+0.04 to +1.01 on four other days), hour 6 lower on every day.
- The dual user on the joint products held 1.6 points less (85 starts), with one wrong hold of 130 minutes at up to 1 m (day 146, WUH2).

So the correlations the author asks about are real and measured: about 3 points of held share in hour 2, nothing measurable after hour 3, and a cost to the dual user. For a second channel's phase a follower drops nothing, since it has no state of its own.

**The measure-first step that decides.** The step: whether the hour-2 gain belongs to a cold start alone, or comes again at every new arc in a converged network.
- **The read:** on the same two runs, both on disk with `network_ring_fix.csv`, the time from an arc's first epoch to its first lasting hold, for arcs born after hour 2 (rising satellites and returning stations), joint against two-band, paired by link.
- **If the joint holds those arcs no sooner:** the cross terms matter only while a network converges from cold. A follower is then harmless in a running network, and the exact form is owed only at a cold start.
- **If it holds them sooner:** the next measure is the scalar pivot's cost (one build, default off, timed on the G and GL5 arms, its output equal to the joint within rounding).

Desk read, no run; not started.

## 2026-12-21: does a separated solution lose correlations? (the followers' deciding read)

The author's concern (2026-12-18, relayed): computing extra frequencies and channels after the main solution "segments the solution", and "we might miss some interesting correlations". The read named at the end of the section above answers it.

**Answer: yes, something real is lost, and it is local.** The two networks of 2026 day 146 that differ by GPS L5 (`runs_gps/_rap_sfc_n146_6`, `_rap_e26l5_n146_6`, 6 h) compared on when the L1/L2 integers of an arc are first held for 10 minutes, for arcs born after hour 2, when the network had converged (`gates/followers_2026-12-21/`: `new_arcs_split.txt`, `lasting_counts.txt`):

| arcs born after hour 2 | arcs | with L5 in the joint solution: sooner / later | share of the first 30 minutes held |
|---|---|---|---|
| the satellite sends L5 | 215 | 118 / 26 | +4.4 points (95 %: +2.5 to +6.3) |
| the satellite does not | 118 | 25 / 26 | -0.8 points (-2.1 to +0.3) |

- L5 helps the integers of its own receiver-satellite line, at every new arc and not only at a cold start. No gain shows on the other satellites, so nothing measurable travels through the shared clocks and biases.
- The gain is modest. Where both networks reach a lasting hold (321 arcs) the median time falls from 16.5 to 14.5 minutes. The mean time saved over all 333 arcs, 0.5 minutes, is not distinguishable from zero (95 %: 1.5 saved to 0.5 lost): on 8 arcs the joint solution never reached a lasting hold that the two-band one did, on 2 the other way.

**For the design.** The correlations that matter sit inside one station's block, where the followed signal's ambiguities and receiver biases can be eliminated exactly as part of the one solution. Only the biases each satellite shares with every station would be computed separately.

| form, GPS L5, 55 stations | added time per epoch (155 ms without L5) | what is lost |
|---|---|---|
| all joint | +66 ms, measured | nothing |
| local part joint, satellite biases separate | about +50 ms, a desk estimate | not measured; expected small |
| all separate | not measured | the gain above |

A second channel on a band already used (L2C beside L2W) loses nothing in phase: it differs by a whole number per arc.

**Limits.** One day, one network. The split by L5 was made after the first result was seen. The forecast (within 1 point) was wrong. Whether the earlier holds are right was not checked.

**Correction to the section above and its source.** The two runs list as many link-epochs, but not the same ones: 4,544 of 263,973 (1.7 %) differ, because the reference satellite of a few stations differs. This read uses only the links whose epochs are the same in both runs.

**Next, if wanted:** the middle form on the same day against the two networks above, before any larger build. Not started.

## 2026-12-21: S2 beside the earthquake response and the station verdict: identical

The proof asked for in "stage S2 accepted" above. The simulator's earthquake at 02:00 with the earthquake response and the station verdict on (`runs_rq/_rap_RQ_R46v_sim_6`), run twice on round 47's engine `gnss_processor_m1218r47_eq.exe` (4a46963, sha256[:16] b8ceba27e615d0b5), only `network.parallel_ring_fix_readings` and the product path differing (`gates/serial_split_2026-12-18/s2/interplay/`, forecast written before the runs). Both runs exit 0.

- Products equal to the byte (sha256[:16] 92b69868e56be62d), and 50 of the 58 files. The other 8 differ in measured times, the run's own name and path, and the two forecast lines (the loader's ARMED line, the run-end counter).
- In both runs route A opened 7 stations and route B 12, and all 19 rejoined. The counter reads 43,200 station-epochs: 60 stations at each of 720 epochs, the earthquake's included.
- Not covered: route C (no opening in this run). A count that changed inside a log line that also names a time would be missed in the log; the traces that carry the counts are equal, apart from their timing columns.

The key stays off; its arming belongs to the author's one arming question.

## 2026-12-21: a station's rows are full over the shared block (a count; two statements above and three desk figures corrected)

A count on runs already on disk. No run, no build.

**Counted from:** the run-end counters of the sweep's runs `D:/GnssProcessorSupport/runs_tsweep/_ts_{G,GL5,GE,FGE,FGEC}_t4` (engine m1217sv1c, 2026 day 146, 55 stations, 3 h, 360 epochs, 4 threads; `logs/main_log.log`): the carried coupling rows and the coefficients written in them ("rows ... exact", "coefficient(s) written"), the data rows per station, and the blocks formed sparse or dense. The shared columns are those of `tsweep_points.csv`. Script and output: `D:/GnssProcessorSupport/gates/userside_1221/row_density.py`, `row_density.txt`.

| signals | shared columns | coupling rows per station | coefficients per coupling row | of the shared columns | data rows per station | blocks formed sparse / dense |
|---|---:|---:|---:|---:|---:|---:|
| GPS L1/L2 | 192 | 24.8 | 191.5 | 99.7 % | 38.8 | 0 / 19,799 |
| GPS L1/L2/L5 | 234 | 30.4 | 233.3 | 99.7 % | 49.2 | 0 / 19,799 |
| GPS + Galileo, two bands | 342 | 46.5 | 340.9 | 99.7 % | 69.8 | 0 / 19,799 |
| three systems, two bands | 471 | 47.0 | 471.2 | 100.0 % | 69.6 | 0 / 19,799 |
| three systems, every channel | 621 | 66.8 | 618.9 | 99.7 % | 97.9 | 0 / 19,799 |

A station carries its own unknowns from epoch to epoch by one coupling row each. Under the exact coupling update that row ties the unknown to every shared column of the network, not only to those of the satellites the station sees. A data row touches about three shared columns; the coupling rows fill the block.

**What does not hold above:**

1. **"most of it exact zeros"** (the row on pass B's commit, section "the ruling on the stages, and the serial time outside the eight"). The block that a station adds is full, so its touched square is the whole square. The saving of about 5 ms ("under 1 ms" in place of 6.2) is not there, and the sum "about 25 to 30 ms by different algorithms" becomes about 20 to 25 [E].
2. **"10.7 satellite biases" of L5 per station block, "18.0 columns"** (section "the followers, exact where possible"). That counts the satellites a station sees. The station's block carries all 42 shared columns of L5.

**What the count changes in the desk figures.** The station work goes with (rows of the station) x (shared columns)^2 for the forming and (local columns) x (shared columns)^2 for the reduction. On the three smaller signal sets one million multiplications then takes 0.084, 0.075 and 0.074 ms in the forming and 0.075, 0.071 and 0.065 ms in the reduction at 4 threads (`designs_cost.txt`), so the count follows the clock.

| figure | above | on the count [E] |
|---|---|---|
| each ambiguity removed as a scalar before the block is formed, L5's share | about 9 ms | at most 4.4 ms |
| the same for all ambiguities of GPS + Galileo, two bands (488 ms epoch) | not given | at most 29 ms |
| L5 with only the satellite biases outside the shared block | about +50 ms | about +28 ms |

**Limits.** One day, one network, one engine. The three figures scale measured parts by counted work and are not timings. The scalar removal is an upper bound: ambiguities tied by held chords go as a block, and their number was not counted. The designs that follow from the count are in `D:/GnssProcessorSupport/gates/userside_1221/CHEAPER_CHANNELS_DESIGN.md`; none is proposed here.

## 2026-12-21, 19:30: stage S2 armed in the reference files

**Armed.** `network.parallel_ring_fix_readings` = true in the 14 reference files of the integer-fixing posture (GPS and Galileo, and GPS-only); not
in the frozen and BeiDou lineages. By the author's words, "Yes, arm list A" (2026-12-21, 19:17, relayed by the managing session), in answer to
`D:/GnssProcessorSupport/gates/arming_A_1221/FOR_THE_AUTHOR_ARMING_A.md`.

**Verified by** `D:/GnssProcessorSupport/gates/arming_A_1221/A_speed.md`: products and every trace identical but for columns of measured times on
2026 day 146 with two systems (3 h, at 4 and 20 threads) and with GPS alone (6 h), and on the simulator with an earthquake, the position prior,
the verdict and the earthquake response on; the 44-run equality; the epoch 6.6 % shorter at 4 threads (424 to 397 ms) and 9.9 % at 20 (340 to
306 ms). One observed day only, on the engines of rounds 45 and 47. **To do:** the two runs with this key alone in the rerun of the record.

The proof that nothing else moved: `D:/GnssProcessorSupport/gates/arming_A_1221/commit/scope_A.txt` (14 reference files changed by
list A's keys alone; the frozen, BeiDou and retired files byte-equal). Branch `arm/list-A-2026-12-21`. No code changes, no loader default moves.
