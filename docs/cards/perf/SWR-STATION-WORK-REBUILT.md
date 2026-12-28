# SWR: the station work of the network epoch rebuilt where its structure is slow

**STATUS**

- **id:** SWR
- **topic:** perf
- **status:** open
- **summary:** Pre-registered 2026-12-27 on the managing session's order (section 4 of `orders/rapid_1227.md`, the author's aim: the full network at speed). Step 1, first built: a station's carried rows updated together and kept as one matrix, equal to the bit. Step 2: the census reads a station's solution kept from the reduction, equal to the bit, and its epochs take half the time. One leverage matrix per station is not built (ruled 2026-12-27). Step 3: the stations' shared blocks are formed without their zero terms, by columns, and never stored whole, equal to the bit. A further rebuild, the station's unknowns relative to the shared ones, is judged on its own gain and not started
- **dates:** 2026-12-27 (pre-registered; step 1 written, measured and in round 53, `b370dc0`; step 2 written and measured); 2026-12-28 (step 2 in round 54, `95f6162`; step 3 written)
- **knobs / posture:** none. Steps 1 to 3 move no output, so they have no key.
- **code:** step 1 on branch `perf/carried-rows-matrix-2026-12-27`, from round 52 (`fd9a955`): `couplingExactRows` (`network/carry/CouplingExact`), `blockRows` and `PendCplBlock` (`network/carry/Coupling`), `PlBlockRaw::shared` (`network/driver/RunTypes.hpp`); unit file `tests/network/test_coupling_exact_rows_together.cpp`. Step 2 on branch `perf/census-one-matrix-2026-12-27`: `NormalEquations::stationLocalSolutionKept` and `solveStationLocals_` (`network/solve/NormalEquations`); unit file `tests/network/test_station_solution_kept.cpp`. Step 3 on branch `perf/shared-block-by-columns-2026-12-28`, from `95f6162`: `OrderedProduct` (`network/solve`), `NormalEquations::addDueBorders`; unit file `tests/network/test_ordered_product.cpp`
- **run dirs:** design, forecasts, commands and readings in `D:/GnssProcessorSupport/gates/refactor_monoliths_2026-12-21/rows/`; timing programs in `speed/` beside it; runs `D:/GnssProcessorSupport/runs_rows`
- **source:** `D:/GnssProcessorSupport/gates/full_network_1227/STRUCTURES.md` (the proposal and its corrections); the sampled profile of card [SSP](SSP-SERIAL-SPLIT.md); card [PES](../../record/refound/PES_parallel_epoch_stages_2026-10-29.md), for the rule of identical output

**Outcome.** Open. Step 1, the carried rows as one matrix, is in round 53 without a key: no output moves (three record rows of 6 h, a simulator run with events, an earthquake run and six short starts, all equal to the byte). On a quiet machine at 4 threads the median epoch falls from 447 to 421 ms with two systems and from 847 to 743 ms with three. Step 2, a station's solution kept from the reduction for the census, moves no output either: in every tenth epoch 134 ms less with two systems and 401 ms less with three. Step 3, the stations' shared blocks formed by columns without their zero terms, moves no output: four pairs of short starts equal to the byte. With the run gate held for it, the station build falls by 36 ms an epoch with two systems and by 96 with three.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. Question

Which parts of the station work are slow by their structure and not by their arithmetic, and what does a rebuild of each save?

## 2. Step 1: the carried rows

A station carries about 49 local values into the next epoch, each with its regression on all shared columns (339 in the two-system network). At every epoch the exact time update moves each of these rows by the walk of the shared
columns. The profile of 2026-12-18 (GPS and Galileo, 4 threads, 413 ms an epoch) gives the coupling rows 228 thread milliseconds, 57 ms of wall time:

| part | thread ms | why |
|---|---:|---|
| the sums of `couplingExactRow` | 124 | each row subtracts one column of the border's inverse after the other and is stored every time |
| gathering and sorting | 74 | a row passes through four lists of (column, coefficient) pairs |
| matrix algebra | 17 | the whitening |
| memory requests | 10 | the lists |
| searches by key | 2.5 | |

What changes:

1. All rows of a station are updated in one call. The sums run over tiles of the inverse, which all stations share, four rows at a time. Every value takes the same subtractions in the same order.
2. A row's coefficients are added onto their columns, in the order of the additions before. Nothing is sorted.
3. The block's coefficients are one matrix from the update to the station's rows.

The carried terms themselves remain lists between two epochs: the snapshot, the event responses and the absent update edit them term by term.

## 3. How step 1 is judged

1. Unit cases, to the bit: the sums against the column-by-column form; rows alone against rows together; a block's rows against those of the scalar path.
2. Starts from saved states (simulator, 2026 day 146, 30 minutes), engine before against after. A byte of a product, or of a trace outside its columns of wall time, that differs stops the step.
3. The stage timers and the processor time of the same starts, then of a pair on a quiet machine. A gain under 18 ms an epoch at 4 threads takes the step back (forecast: about 35).
4. The record once, before the step is offered.

## 2026-12-27: step 1 built, first starts read

Engine `gnss_processor_mnr1227u.exe` (da78734, sha256[:16] 734c143676fba8e0) against `gnss_processor_m1227r52_eq.exe` (fd9a955, dc3ab86ded78670a). Tables: `rows/twins.txt`, `speed/tiles.txt`.

- **Unit cases:** 425 passed, 2 skipped (documented defects of another card), 0 failed.
- **Starts of 30 minutes from the states of 03:00:** simulator, and day 146 twice. Products equal to the byte. Every table is equal but for columns of wall time, every log line but for times, the saved state but for the date it was written.
- **Processor time, day 146:** 124.4 and 121.8 s before, 105.5 and 109.0 s after. The forecast was 4 to 10 s less, the reading is 15.8 s less; the difference is not explained. Simulator: 86.7 and 75.7 s.
- **The sums alone,** in the timing program, 54 stations of 49 rows:

| | before | over tiles | Eigen's matrix product |
|---|---:|---:|---:|
| 4 threads, 339 shared columns | 39.8 ms | 10.8 ms | 13.3 ms |
| 4 threads, 944 shared columns | 242 ms | 68 ms | 100 ms |

  The tiles give every one of 897,000 values equal to the bit. The matrix product, which rounds once where the update rounds twice, changes 92 % of them and is slower.
- **Not judged:** wall time. Two runs of one engine read 320 and 215 ms for the same stage on the shared machine.

## 2026-12-27: step 1 on a quiet machine, and its last check

**Time.** Six starts of 30 minutes from saved states of 03:00, one at a time, all six slots of the run gate held; other processes used 0.8 to 1.5 of the 20 threads (`rows/quiet.txt`, `rows/cmds_quiet.txt.load.txt`). Engine of da78734 against fd9a955, 4 threads, 58 epochs a start.

| ms an epoch | before | after | less |
|---|---:|---:|---:|
| two systems (342 shared columns), station build (`assembly-wall`), mean of two starts | 104.7 | 75.3 | 29.4 |
| two systems, whole epoch, median (mean) | 447 (473.5) | 421 (453) | 26 (20.5) |
| three systems (420), station build, one start | 282.0 | 197.4 | 84.6 |
| three systems, whole epoch, median (mean) | 847 (934) | 743 (831) | 104 (103) |

- The bar was 18 ms an epoch. The forecasts were 25 to 45 ms and 60 to 120 ms: met by the stage and the median epoch, missed by the mean epoch of two systems (one of its two starts ran beside more other work).
- Processor time of a start: 71.3 to 65.1 s, and 152.7 to 130.7 s. The 13 % read before on the shared machine is 9 % here for two systems.

**The last check** (engine of ce1cffd, sha256[:16] 7437a1dcd54a33b4, against round 52's engine; `rows/last.txt`). Products equal to the byte in all five; every table equal but for columns of wall time; every log line but for times; every count equal.

| run | what it holds | processor time |
|---|---|---:|
| two systems, simulator, 6 h | 43 departed columns | -11 % |
| two systems, 2026 day 155, 6 h | 36 absent station epochs, 356 rows harvested earlier | -9 % |
| GPS alone, 2026 day 153, 6 h | 32 absent station epochs, 269 rows harvested earlier | -9 % |
| simulator with events, 6.5 h | 48 departed columns, 30 absent station epochs | -13 % |
| Oregon, a planted earthquake | 5 station blocks whitened again after an opening; no record row does this | -6 % |

**Second reader** (from the code alone, asked to refute "no bit on any configuration"): agree with remarks. Mended in ce1cffd: a unit case with sums written out in the test; the growth of the per-thread lists; one block per builder stated and asserted; comments.
Left as it is: `network.trace_covariance_identity` summed two terms of a time-update row on one column where the matrix keeps the last. The harvest writes one term per column, so no run meets it.

**Not shown:** no run takes the re-whitening with columns left out, after an outlier within the epoch (0 in every run of the record and of the last check). A unit case compares it with the form before, to the bit. Three systems were timed with one pair of starts. A tree without AVX2 was not built.

## 2026-12-27: step 2, the station's solution kept for the census

**What was slow.** The redundancy census runs in every tenth epoch. Each of its readers (a row's redundancy, a satellite's block, the congruence check) solved the station's local block against its coupling with the shared columns again, about 20 times a station. The reduction had computed the same solution with the same expression and thrown it away.

**What changes.** The reduction keeps the solution per station, and the readers take it. It holds until the station's factor or coupling changes: a reset clears all, a prior folded into a station clears that station's. A reader without a kept solution solves as before. The values are equal to the bit, so there is no key.

**Bytes** (`census/twins.txt` in the card's design folder; engine of da25298, sha256[:16] d3a3cb6f9c88788b, against that of 7094afb, 7437a1dcd54a33b4). Four pairs of 30 minutes from saved states: products equal to the byte, every table but for columns of wall time, every log line but for times.

**Time,** in the same starts, one at a time with all six slots of the run gate held; other processes used 0.8 to 1.1 of the 20 threads (`census/quiet.txt`). 4 threads, 58 epochs a start, 6 of them with a census.

| ms | before | after | less |
|---|---:|---:|---:|
| two systems, stage with the census (`frame-diag`), census epochs, two starts each | 269.4, 270.2 | 135.2, 134.9 | 135 |
| two systems, whole census epoch | 663, 670 | 529, 536 | 134 |
| two systems, mean of all epochs | 440.3, 436.6 | 419.6, 421.1 | 18 |
| three systems, stage with the census, one start each | 811.5 | 410.4 | 401 |
| three systems, whole census epoch | 1,541 | 1,138 | 403 |
| three systems, mean of all epochs | 834.6 | 782.4 | 52 |
| simulator, stage with the census, one start each | 166.4 | 77.7 | 89 |

- The bar was 40 ms in the census epochs, the forecast 85 to 135 ms with two systems and at least as many with three: met.
- In the other epochs the stage is unchanged (15.7 against 15.6 ms). The whole epoch reads 3 to 11 ms less there; the change does nothing in those epochs, so that is the spread between starts, and it is part of the means above.

**Second reader** (from the code alone): agree with remarks. Mended in da25298: the kept flags grow after the slots; needless clearing removed; more reset cases in the unit file.

**Cost.** The runs that reduce the stations in parallel already held these matrices. A run without the parallel reduction now holds them too: 240 to 600 MB at 300 stations and 1,000 shared columns (the reader's estimate, not measured).

**Not built, ruled by the managing session on 2026-12-27: one leverage matrix per station.** What is left of the census is 120 ms with two systems and 385 ms with three in every tenth epoch, so at most 12 and 38 ms an epoch can still be gained. It would shift every stated accuracy by rounding, because Eigen rounds a row differently with its place in a block. A live network runs without most of the checks that ask for it.

**Not shown.** `reconstructStationCovariance` has no caller in the program, so its use of the kept solution is shown by a unit case only.

## 2026-12-28: step 3, the stations' shared blocks by columns

**Why this one.** Of the time that BeiDou adds to an epoch, the station build is the largest part after the measuring code (`D:/GnssProcessorSupport/gates/full_network_1227/BEIDOU_COST.md`). Inside it, forming the stations' blocks took 110 of 198 ms with three systems and 41 of 75 with two (quiet starts of step 2, 4 threads).

**What was slow.** A station has about 180 rows. A hundred are data rows, which touch about four of the shared columns; the others are carried rows, which touch all of them. Eigen's product spends the same work on both. Each station then kept a full block of shared by shared values, 1.9 MB with three systems and about 100 MB for all.
Every block was compared with its own mirror and added on one thread.

**What changes.**

1. The product leaves out its zero terms (`orderedProductAdd`). On a build with fused multiply-add each element of Eigen's product is one chain of additions over the rows. A term with a zero factor does not change the chain, so the data rows give it their few terms, and the dense rows go on with it. The last rows, fewer than Eigen's tile of 12, are left to Eigen.
2. The shared blocks are formed by blocks of columns in parallel: each thread forms every station's part of its columns in its own cache and adds it, in the order of the stations. No block is stored whole, and nothing is left for one thread to add.
3. The comparison with the mirror is not made where it cannot fail (finite rows, weights that are not negative).

A station whose rows are not finite, whose weights are negative or whose shape Eigen cuts otherwise takes the dense product as before. A build without fused multiply-add takes it always.

**In a timing program** with random rows of the engine's sizes, 4 threads, beside other runs (`speed/border/` in the card's folder), forming and adding, bits compared:

| shared columns | before | after |
|---|---:|---:|
| 339 (two systems) | 76 ms | 24 ms |
| 489 (three systems) | 209 ms | 54 ms |
| 944 (every band) | 711 ms | 217 ms |

**Unit cases:** 347 of 350 passed, 3 skipped as on every build with fused multiply-add. The product is compared with Eigen's own at every remainder of its tiles and on both sides of the depth at which Eigen cuts it.

**Second reader** (from the code alone, asked to refute "no bit changes in any configuration"): holds on all points. Mended: a network without shared columns, which the program cannot reach; time counted twice inside a commit; cases for a rejected station between others, deep stations, and values that are not finite, too large or too small.

**Bytes** (`border/twins.txt`; engine of 15c5280, sha256[:16] 3b2f49199d35f883, against round 54's m1228r54, f4c0b2411e826792). Four pairs of 30 minutes from saved states: two systems on 2026 day 146, the simulator, GPS alone on day 143, three systems on day 146. Products and saved states equal to the byte but for the date a state was written; every table equal but for columns of wall time, every log line but for times and one line of the run's end, which now says how many shared blocks were added by columns: every committed station in all four (3,233 to 3,660).

**Time, beside other runs** (the same pairs, 58 epochs each, 4 threads):

| | epoch, median ms | epoch, least ms | station build, median ms | processor time of the start, s |
|---|---:|---:|---:|---:|
| three systems | 1,295 to 1,016 | 1,104 to 938 | 334 to 170 | 197 to 161 |
| two systems, day 146 | 707 to 586 | 617 to 541 | 124 to 73 | 108 to 83 |
| GPS alone, day 143 | 297 to 209 | 243 to 191 | 35 to 19 | 48 to 37 |
| simulator, two systems | 615 to 499 | 517 to 454 | 95 to 58 | 85 to 71 |

The machine was shared, so these do not count for the bar (`border/FORECAST.md`: at least 12 ms an epoch with two systems and 35 with three on a quiet machine). The pairs with the run gate held follow below.

**Not shown.** No run holds a station that takes the dense product; the unit cases do. The six-hour rows of the record are the round's own bar. Two later commits are not in the engine of these runs: one changes the text of one log line, the other takes a part out (below).

## 2026-12-28: step 3 timed with the run gate held, and a part taken out

Six starts of 30 minutes from the states of 03:00, one at a time, all six slots of the run gate held (`border/quiet.txt`, `border/cmds_quiet.txt.load.txt`). **The machine was not as quiet as on 2026-12-27:** programs outside the gate used 2.5 to 4.3 of the 20 threads in the median, against 0.8 to 1.5. Engine of 15c5280 against round 54's, 4 threads, 58 epochs a start. Products equal to the byte.

| ms an epoch | before | after | less |
|---|---:|---:|---:|
| two systems, forming the station blocks, mean, two starts each | 56.6, 58.1 | 21.8, 22.0 | 35, 36 |
| two systems, station build, mean | 103.5, 105.6 | 67.7, 68.4 | 36, 37 |
| two systems, whole epoch, median | 585, 588 | 523, 548 | 63, 40 |
| three systems, forming the station blocks, mean, one start each | 149.9 | 53.9 | 96 |
| three systems, station build, mean | 268.4 | 172.9 | 96 |
| three systems, whole epoch, median | 1,007 | 940 | 67 |

- **The bar is met** (12 ms an epoch with two systems, 35 with three). The forecast was 20 to 30 and 60 to 85 ms: the stage gains more in both, on a machine that was slower than the one the forecast assumed.
- With three systems the epoch gains less than the stage, because most other stages read 1 to 6 ms more each in the start after. Up to 6 threads were in use beside it.
- Processor time of a start: 87 and 89 to 78 and 80 s with two systems, 168 to 150 s with three.

**Taken out: a product in the conditional variances of the carried columns** (53a2948, reverted). It was put in on a reading of the code that said some 3,700 calls an epoch. The timing showed no gain, and the run's end says why: "0 station(s) of the handover ledger". The harvest calls the function only under `network.phase_datum_handover_continuous`, which is off in the main reference files, so no run of the proof reached it. The function is as on main again.
