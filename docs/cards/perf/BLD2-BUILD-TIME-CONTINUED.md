# BLD2: the build time from round 51's merged tip on (continuation of card BLD)

**STATUS**

- **id:** BLD2
- **topic:** perf
- **status:** open
- **summary:** Continuation of card [BLD](BLD-BUILD-TIME.md) at the 60 KB bar, from 2026-12-27. A Debug build
  with the test files in batches (`GNSS_UNITY_TESTS`) gave the same suite as the plain build and rides round 51,
  whose own Debug build stays plain. Registered here: one batched build of round 51's merged tip with the whole
  suite, which shows whether test files the batches have never met compile in them, before round 52 uses batches
  for its own build.
- **dates in the text:** 2026-12-27 (opened; the check build registered)
- **knobs / posture:** no configuration key, no generated golden file and no output changes. CMake option:
  `GNSS_UNITY_TESTS` (on in a Debug tree with `GNSS_UNITY`, off in every other tree).
- **code:** `CMakeLists.txt`, `scripts/unity_tests.py`, `scripts/unity_scan.py`, `scripts/vc_environment.ps1`,
  `scripts/wt_build.ps1`; branch `build/scan-cache-2026-12-26` at `af67915`, worktree
  `D:/GnssProcessorSupport/worktrees/buildtime`.
- **run dirs:** `D:/GnssProcessorSupport/gates/buildtime_1221/`.
- **source:** the managing session's order for the night of 2026-12-26 and its answer to report 16 on 2026-12-27; card
  [BLD](BLD-BUILD-TIME.md) for everything before.

**Outcome.** Open. The state taken over from card BLD: a batched Debug build takes 13.1 min with seven jobs on two slots,
against 21.3 min for round 50h's plain build with ten jobs on three slots, and the 7,257 cases of the suite have the
same results. Not yet known: whether the test files that a round adds or changes compile in their batches at the
first try. Of the two trials so far, the first had one batch that did not compile and the second, with that file left
out of the batches, had none.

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
