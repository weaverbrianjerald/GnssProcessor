# BLD: the build time, cut at identical output

**STATUS**

- **id:** BLD
- **topic:** perf
- **status:** open
- **summary:** Pre-registered 2026-12-02 on the author's words of that day ("I don't mind taking some time to optimize our processing and analysis when possible."), relayed by the managing session with its reading of the run gate: on 2026-12-02 up to 16:30, 66 builds held 42 of the 74 slot-hours used and 631 data runs held 26; a median build takes 17 to 23 min of wall time against 52 s for a median run. Step 0 measures where a compile spends its time and how far the configuration and network driver headers fan out; step 1 builds a precompiled header of third-party and standard headers behind a CMake option; step 2 measures the debug-information format, the link and a test target of named files; steps 3 and 4 are proposals.
- **dates:** 2026-12-02 (pre-registered)
- **knobs / posture:** none. No configuration key, no generated golden file and no output changes; the precompiled header is a CMake option (`GNSS_PCH`), default off until its proof passes.
- **code:** branch `build/compile-time-2026-12-02` from `int/2026-12-01` at `abd4b5a`, worktree `D:/GnssProcessorSupport/worktrees/bld`.
- **run dirs:** scripts, logs and readings in `D:/GnssProcessorSupport/gates/bld_2026-12-02/`.
- **source:** the managing session's order of 2026-12-02 16:36; its tools `D:/GnssProcessorSupport/gates/manager_tools/{gate_kinds,ninja_sessions,gate_day}.py`; the Ninja log of worktree `gl5u`; card [EPC](EPC-ENGINE-EPOCH-COST.md) (the engine's run time).

**Outcome.** Pre-registered; no result yet.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. Question

Where does a build of this project spend its time, and which changes to the build alone (no change to what the sources compute) cut it, with every output of the engine identical?

## 2. Starting figures (the managing session's reading, 2026-12-02)

- The run gate's log, 2026-12-02 up to 16:30: 66 builds held 42 of 74 slot-hours; 631 data runs held 26. Median build 17 to 23 min of wall time; median run 52 s; a 6 h network run 10 to 17 min.
- Ninja log of worktree `gl5u`, `build/x64-Release`: the last two Release builds of `gnss_processor` compiled 281 and 285 objects each (one key added to the configuration header recompiles nearly everything): 8,280 s of compile work and 440 s of wall time on a quiet machine (29 s an object, parallelism 18.8); 15,062 s and 803 s with runs beside it (54 s an object). Debug with the tests: 461 objects, 10,881 s (24 s an object). An object costs nearly as much in Debug as in Release, so the time is in the compiler's front end (headers, templates), not in the optimizer.
- `CMakeLists.txt`: `/O2 /Zi`, `/DEBUG` at the link, no precompiled header. The link of `gnss_processor.exe` takes 39 to 112 s, of `gnss_tests.exe` 46 to 131 s.

## 3. Steps

0. **Measure** (one slot): on `src/core/network/solve/Estimator.cpp`, `src/core/network/slip/ThreeCarrier.cpp` and one test file, the front-end and back-end times (`/Bt+`, `/d1reportTime`) and the headers that carry the front end; from the Ninja dependency record, how many of the engine's objects depend on `config/GnssConfig.hpp`, `config/GnssConfigTypes.hpp`, `network/driver/Knobs.hpp`, `network/driver/Run.hpp` and `network/driver/Epoch.hpp`.
1. **A precompiled header** holding third-party and standard headers only (Eigen, spdlog and fmt, the JSON library, the standard library; no project header, so a new configuration key does not rebuild it), on `gnss_core` and reused by the other targets, behind the CMake option `GNSS_PCH`. Proof before it becomes the default:
   - (a) time: a full rebuild of `gnss_processor` in Release and of `gnss_tests` in Debug with the option off and on (wall time and summed compile time), then an incremental build after touching `config/GnssConfig.hpp` and after touching one source file; each timing on a machine with nothing else running (one ticket holding all six slots);
   - (b) identical outputs: the engine with the option against the engine without, same commit, on the simulator reference 2 h and field day 146 2 h (`products.txt` and `logs/network_ring_fix.csv` by hash) and one user start;
   - (c) the Debug suite in shards and the simulator self-test.
   If the precompiled header changes any output, the step stops and the first differing line is reported.
2. **Each measured alone and kept only if it gains:** `/Z7` in place of `/Zi`; the link (`/DEBUG:FASTLINK` for run engines, incremental link in Debug); a test target that builds only named test files.
3. **Proposal only:** what would narrow the fan-out of the configuration header, with the counts of step 0.
4. **Proposal only:** a compiler cache shared by the worktrees, as an option for the author, with what it would need (no download).

## 4. Rules

Every build and run through the run gate (`D:/GnssProcessorSupport/gates/run_queue/slots.py`); the main checkout is not touched; nothing merged, nothing pushed.
