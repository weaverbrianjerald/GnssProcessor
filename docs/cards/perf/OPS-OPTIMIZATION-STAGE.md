# OPS: the optimization stage, measured targets cut at identical output

**STATUS**

- **id:** OPS
- **topic:** perf
- **status:** open
- **summary:** Pre-registered 2026-12-06 on the author's order of 2026-12-05 22:27 ("Yes, that order": the GPS-only close-out, then optimization of processing time, measured first, then GPS plus Galileo), relayed by the managing session. The stage measures where the time of the runs this project repeats goes (a timing inventory from files on disk and five sampled profiles on engine m1205r17), ranks the targets in a list with shares, classes and sizes, and cuts them in build rounds, class 1 (byte-identical by construction) first. Package P1 of round 18 (items A1, A2) is the first cut.
- **dates:** 2026-12-05 (timing inventory); 2026-12-06 (five profiles, the target list, three readings, package P1 written)
- **knobs / posture:** none. No key is added or changes meaning; no golden file changes what it arms; no diagnostic is removed. A class 2 or 3 item is not built under this card without its own evidence and the managing session's word.
- **code:** package P1 on branch `perf/net-epoch-reuse-2026-12-06` from `int/2026-12-01` at `42e7742`, worktree `D:/GnssProcessorSupport/worktrees/perf-net-epoch-reuse`.
- **run dirs:** tables, profiles and readings in `D:/GnssProcessorSupport/gates/optimization/` (`inventory_2026-12-05.txt`, `targets_2026-12-06.txt`, `prof/READ_a_e26.txt` to `prof/READ_e_ges1.txt`); profile runs under `D:/GnssProcessorSupport/runs_gps/_rap_prof_*` and `D:/GnssProcessorSupport/runs_orgn/_rap_prof_*`.
- **source:** the managing session's orders of 2026-12-05 and 2026-12-06; the earlier performance record: card [EPC](EPC-ENGINE-EPOCH-COST.md), card [BLD](BLD-BUILD-TIME.md), card [PSM](PSM_perf_scaling_300_2026-11-19.md).

**Outcome.** Pre-registered; no result graded yet. The inventory and the five profiles (an E26 user start, a bed user start, two Oregon user starts, the 2 h GPS-only field network, the 1 h GPS plus Galileo sim network) cost under 5 % each and left every output identical. The target list holds 27 items in four groups (the network epoch's QC and trace block, the coupling and covariance block, user starts and inputs, the test and build loop). Package P1 cuts two duplicated per-epoch computations in the network epoch: the retained attribution frame refilled in place (A2) and the chord floats taken from the ring fix's readings of the same epoch (A1).

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. Question

Which parts of the runs repeated most (user starts, the GPS-only and the GPS plus Galileo network, the unit suite, the build) take the most time, and which of them can be cut without moving any output?

## 2. Inventory (2026-12-05, from files on disk)

`D:/GnssProcessorSupport/gates/optimization/inventory_2026-12-05.txt`, tools `net_timing.py`, `day_table.py`, `find_ref_runs.py`. The GPS-only field network (55 stations, 30 s, 4 threads) runs 260 to 300 ms per epoch and does not grow with the hour; GPS plus Galileo costs 2.66 (field) to 2.75 (sim) times as much per epoch on one build. Wall times on the shared machine move by a factor of three with the load, so only runs of one build and one hour are compared.

## 3. The five profiles (2026-12-06, engine m1205r17, quiet machine)

A stack sampler that suspends each thread briefly (`gates/optimization/dbh_sampler.py`, `dbh_sampler2.py`), checked against the engine's own run-end timers (`prof/bracket_agree.txt`: every bracket within 2.0 points). Each reading has an unsampled twin; the twin pairs show what an unchanged engine leaves different between two runs (the wall-clock files and the network's timing fields).

| reading | run | sampling cost | file |
|---|---|---|---|
| a | E26 user start, 2026 day 145, WUH2 | under 5 % | `prof/READ_a_e26.txt` |
| b | bed user start, s14 | +2.0 % | `prof/READ_b_bed.txt` |
| c | Oregon starts pcCo99 and RQ99 at 316_18_cabl | +1.3 %, not separable | `prof/READ_c_iono.txt` |
| d | 2 h GPS-only field network, day 146 | +1.3 % | `prof/READ_d_gf146.txt` |
| e | 1 h GPS plus Galileo sim network | +2.3 % | `prof/READ_e_ges1.txt` |

## 4. The target list in short (`targets_2026-12-06.txt`)

Shares are of the network's epoch loop (GPS: reading d; G+E: reading e) or of a user start's wall. Class 1: output byte-identical by construction; class 2: identical up to floating-point order; class 3: changes results.

- **A, the network epoch's QC, emit and trace block.** A1 chord covariances computed twice per epoch (GPS 2.7 %, G+E 4.5 %); A2 the attribution frame's deep copy of every assembly per epoch (2.6 %, 3.2 %); A3 the redundancy census; A4 the post-fit sigma0 observer's pools; A5 the chain-frame trace text (GPS 2.0 %); A6 the per-epoch tracers (5.1 % together); A7 RAIM, emit-store and the DD fraction trace.
- **B, the coupling and covariance block.** B1 string-keyed lookups in the coupling rows (std::_Tree 3.5 %, 4.1 %); B2 coupled-shared copies with string members (3.0 %, 3.1 %); B3 small ordered maps per coupling row; B4 OpenMP workers waiting; B5 the covariance consumers (class 2); B6 PASS A's models; B7 the chain datum election and the epoch source.
- **C, user starts and inputs.** C1 the ionosphere file read (61.7 % of an RQ99 start); C2 the station-information registry (10 to 15 % of a field user start); C3 and C4 the product cache's hash and read; C5 the truth audit parse at the sim network's start; C6 the RINEX parse; C7 the geometry-free exact p-value (the geometry-free phase is 18.1 % of a bed start); C8 the network product parse at a replay; C9 the user's AR debug log (class config).
- **D, the test and build loop.** D1 shards balanced by measured case time (-17 % of the suite's wall); D2 the configuration dump cases split per file; D3 a per-process registry cache in the test binary; D4 the header fan-out rule: no edit to `GnssConfig.hpp` or `GnssConfigTypes.hpp` in a class 1 package.

**Identity bar for every class 1 item:** the identity batch shows nothing different but the wall-clock files and the timing fields of the twin pairs, on the E26 start, the bed start, the two Oregon starts, the 2 h GPS-only field network and the 1 h GPS plus Galileo sim network.

## 5. Readings without code (2026-12-06, at `42e7742`)

- **A3:** no duplicate. The census pre-pass computes each station's block cofactors once (`src/core/network/qc/RedundancyCensus.cpp`, `censusStationPre`) and the block-Baarda sweep reuses them (`qc/BlockBaarda.cpp`); the emit only reads the census hits. A3 leaves the list.
- **A4:** no stage publishes a station's local estimate. About 25 sites recompute it after the final solve, each 0.3 % of the loop or less; a shared per-epoch table is class 1 but touches about 15 files of several owners (estimate 1 to 2 % summed). Later round.
- **B6:** assembly reads PASS A's models (`slip/PassASlipScan.cpp`); the only other network model call is the legacy pivot path, inert on the goldens. B6 leaves the list as stated.

## 6. Package P1 (build round 18)

On branch `perf/net-epoch-reuse-2026-12-06`, one commit per item, class 1, no new key, no edit of a configuration or driver header:

1. **A2.** `networkAttribCaptureFrame` (`src/core/network/qc/RhsAttrib.cpp`) refills the retained frame in place: the previous frame's assemblies, kernel blocks, captures and reduced system keep their storage and are assigned over. Unit suite `NetworkRhsAttribRefillTest`.
2. **A1.** The ring fix records each station's chord floats of the epoch (`RingFixChordFloats` in `include/network/ar/RingFix.hpp`, filled in `src/core/network/ar/RingFixDecide.cpp`); the chain frame's chord table (`src/core/network/solve/ChainFrame.cpp`) takes a station's rows from the record when the epoch, station, kernel slot and request list are equal, and computes the rest. A run-end line counts station-epochs reused and computed again. Unit suite `NetworkChordFloatReuseTest`.

Expected: products and every trace byte-identical to the round's control apart from the timing fields, plus the one new run-end line on runs with the ring fix and the chain trace.
