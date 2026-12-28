# BLD2: the build time from round 51's merged tip on (continuation of card BLD)

**STATUS**

- **id:** BLD2
- **topic:** perf
- **status:** closed
- **summary:** Continuation of card [BLD](../../../cards/perf/BLD-BUILD-TIME.md) at the 60 KB bar, from 2026-12-27. A Debug build
  with the test files in batches (`GNSS_UNITY_TESTS`) gave the same suite as the plain build and landed with round 51,
  whose own Debug build stayed plain. The check build of round 51's merged tip is done: no batch failed, all 7,351
  cases have the plain suite's results, 16.3 min on two slots against 22.4 min on three. Round 52 used batches for
  its own build: 11.5 min, no batch failed. The kept compiler environment no longer deletes a file that a build may be reading.
- **dates in the text:** 2026-12-27 (opened; the check build registered, run and read; the kept environment's rule; round 52's own build)
- **knobs / posture:** no configuration key, no generated golden file and no output changes. CMake option:
  `GNSS_UNITY_TESTS` (on in a Debug tree with `GNSS_UNITY`, off in every other tree).
- **code:** `CMakeLists.txt`, `scripts/unity_tests.py`, `scripts/unity_scan.py`, `scripts/vc_environment.ps1`,
  `scripts/wt_build.ps1`; `af67915` in `int/2026-12-01` since round 51 (278a76e); the environment's rule on branch
  `build/kept-environment-rule-2026-12-27`, worktree `D:/GnssProcessorSupport/worktrees/buildtime`.
- **run dirs:** `D:/GnssProcessorSupport/gates/buildtime_1221/`.
- **source:** the managing session's order for the night of 2026-12-26 and its answer to report 16 on 2026-12-27; card
  [BLD](../../../cards/perf/BLD-BUILD-TIME.md) for everything before.

**Outcome.** A merge round can use the batched Debug build in place of the plain one. On round 51's merged tip no batch
failed to compile, and 37 of the round's 41 new or changed test files were compiled together with others at the first try.
All 7,351 cases have the results of the plain suite. The build took 16.3 min with seven jobs on two slots, against
22.4 min with ten jobs on three slots: 33 slot-minutes in place of 67. Round 52 was the first to use batches for its own build:
11.5 min on three slots, no batch failed, 7,404 cases and 0 failed. Closed.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. Question

Can a merge round use the batched Debug build in place of the plain one without a stop for a batch that does not compile,
and with the same result for every case?

## 2. The check build of round 51's merged tip

- **What is built:** the merged tip of round 51 from nothing, every target, the library and the test files in batches, then
  the whole suite and the simulator's self-test (`tests_batch/r51.cmd`; seven jobs on two slots, run gate priority 06).
- **What it is compared with:** round 51's own plain build and suite (`gates/merge_r51/suite`), with
  `scripts/unit_shards.py compare`.
- **When:** after the merge, and after the round's own Debug tree is deleted. Each tree takes about 20 GB, and the script
  does not start while the other one stands. The batched tree is deleted as soon as the result is read.

**Forecast, written 2026-12-27 before round 51 was assembled** (`tests_batch/FORECAST.md`):

| | forecast | wrong if |
|---|---|---|
| batches that do not compile | 0 (0 to 2) | 3 or more |
| build, start to end | 13 min (10 to 17) | above 20 min |
| cases | those of the plain suite, each with the same result, 0 failed | one case differs |

**What follows from it.** With no failing batch, round 52 uses the batched build. A failing batch is named with its cause and
its test file goes into `ALONE` in `scripts/unity_tests.py`. A case that differs stops the use of batches until the cause is
known.

## 3. Open points taken over

- **A missing include** does not show in a batch. A batched round therefore compiles its changed files alone, without the
  precompiled header (`round_scripts/plain_changed.py`).
- **The kept compiler environment:** a call that makes a new environment file deletes those older than a day. A build that has
  just chosen one of them could stop with an error. The remedy is a longer limit in `scripts/vc_environment.ps1`.

## 4. 2026-12-27: result of the check build

Built: `e4b29e3`, which is round 51's merged tip `278a76e` plus three documents. Started 08:47:02 on two slots, ended 09:09:37,
every step with exit code 0. The Debug tree is deleted. Files: `tests_batch/round_r51/`, `r51_read.txt`, `r51_files.txt`.

| | forecast | result |
|---|---|---|
| batches that do not compile | 0 (0 to 2) | 0 of 104 |
| build, start to end | 13 min (10 to 17) | 16 min 15 s |
| cases | those of the plain suite, same results, 0 failed | 7,351 cases, 7,244 passed, 107 skipped, 0 failed; `unit_shards.py compare`: IDENTICAL |
| self-test (no forecast) | | 99 of 99 |

**The round's own files.** Since `af67915` round 51 added 8 test files and changed 33. All 8 and 29 of the 33 were compiled in a
batch with other files; the scan leaves the other 4 on their own.

**Against the round's plain build** (`gates/merge_r51`, the same sources and tests):

| | plain, 04:18 | batched, 08:47 |
|---|---|---|
| jobs, slots | 10, 3 | 7, 2 |
| build | 22 min 26 s | 16 min 15 s |
| slot-minutes of the build | 67 | 33 |

The two ran at different hours beside different work, so the ratio of the times is a guide, not a measurement at equal load.

**Why 16 minutes and not 13.** The machine was busier than at the proof build of 01:32. The build used 3 percent more
processor time (4,828 s against 4,679 s) but got 5.0 processor-seconds a second in place of 6.0, while other work took 11.5 in
place of 10.1. The work itself did not grow.

**Before the run.** The build's first turn at 07:32 ended without a start: 311 GB were free on the drive and the script asks for
320, since the tree takes about 20 and the floor is 300.

## 5. 2026-12-27: the kept compiler environment, the rule for old files

The open point of section 3 was nearer than it reads there. The file that every build used on this day was five days old. Any
call that made a new file (`-Reconfigure`, or a build that asks for another compiler version) would have deleted it at once.

- **New rule:** an older file goes when the file made after it has stood for a day. Files made for another compiler version stay.
  Unfinished files (`.part`) go after a day, as before.
- **Test** (`env_cache/rule/rule_test.py`, a stand-in for Visual Studio in a scratch folder): the new script passes 8 of 8
  checks, the old one fails 4. In one of them a build is reading a five-day-old file when a new one is made. With the old rule
  it stops with "The batch file cannot be found"; with the new rule it reads to the end.
- No build is known to have stopped this way. The way a file is made and chosen is unchanged.

## 6. 2026-12-27: round 52's own Debug build in batches

Tip fd9a955, ten jobs on three slots (`gates/merge_r52`, session `integ-r50`); forecast of 09:16 in `tests_batch/FORECAST.md`.

| | forecast | read |
|---|---|---|
| batches that do not compile | 0 (0 to 2) | 0 |
| build, start to end | 12 min (9 to 16) | 11 min 32 s |
| suite | 0 failed | 7,404 cases, 7,299 passed, 105 skipped, 0 failed; 372 s on ten shards |
| cases of round 51 that are still there | the same result | 7,350 of 7,352 the same; **2 passed that were skipped** (missed) |

The two are `ConfigAskedVsInEffectNetwork.TripTriggerWithoutTheTripGeneration` and `.KaulaSigmaWithThePriorOff`. They skip as long as the
loader names no setting that has no effect, and round 52 added that line (e299e18). It is a change of the program, not of the build.

Round 51's plain build had taken 22 min 26 s on the same three slots, at another hour beside other work.

**The check of changed files alone** (`round_scripts/plain_changed.py`) refused a header under `tests/` that includes "support/...": such a
header is found from the folder `tests/`, and the script's one-line source lies elsewhere. Found and mended by `integ-r50`, now in the script.
