# BLD: the build time, cut at identical output

**STATUS**

- **id:** BLD
- **topic:** perf
- **status:** open
- **summary:** Pre-registered 2026-12-02 on the author's words of that day ("I don't mind taking some time to optimize our processing and analysis when possible."), relayed by the managing session with its reading of the run gate: on 2026-12-02 up to 16:30, 66 builds held 42 of the 74 slot-hours used and 631 data runs held 26; a median build takes 17 to 23 min of wall time against 52 s for a median run. Step 0 measures where a compile spends its time and how far the configuration and network driver headers fan out; step 1 builds a precompiled header of third-party and standard headers behind a CMake option; step 2 measures the debug-information format, the link and a test target of named files; steps 3 and 4 are proposals.
- **dates:** 2026-12-02 (pre-registered; step 0; step 1, the precompiled header on by default)
- **knobs / posture:** no configuration key, no generated golden file and no output changes. CMake options: `GNSS_PCH` (on by default since `b72a1cb`), and for step 2 `GNSS_DEBUG_INFO` (Zi), `GNSS_FASTLINK` (off) and `GNSS_TEST_FILES` (empty).
- **code:** branch `build/compile-time-2026-12-02` from `int/2026-12-01` at `abd4b5a`, worktree `D:/GnssProcessorSupport/worktrees/bld`.
- **run dirs:** scripts, logs and readings in `D:/GnssProcessorSupport/gates/bld_2026-12-02/`.
- **source:** the managing session's order of 2026-12-02 16:36; its tools `D:/GnssProcessorSupport/gates/manager_tools/{gate_kinds,ninja_sessions,gate_day}.py`; the Ninja log of worktree `gl5u`; card [EPC](EPC-ENGINE-EPOCH-COST.md) (the engine's run time).

**Outcome.** Step 0: an object's time is in the compiler's front end (75 to 95 %), most of it Eigen template instantiation driven by the project's own headers; third-party header text is about 1.3 to 1.5 s an object; the configuration headers reach 280 to 282 of 365 engine objects and 365 to 379 of 474 test objects. Step 1: a precompiled header of third-party and standard headers (`GNSS_PCH`) shortens a full Release build by 10 % (464.8 to 418.1 s), a full Debug build with the tests by 20 % (650.4 to 517.4 s) and a configuration-header rebuild by 12 and 17 %; products, ring-fix file and traces byte-identical on the simulator and day 146; suite 0 failed. On by default.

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

## 2026-12-02: step 0, where a compile spends its time and how far five headers fan out

One slot, a machine with other runs beside it; scripts and raw outputs in `gates/bld_2026-12-02/step0/` (`step0_ticket.py`, `parse_report.py`, `fanout.py`). Each file was compiled alone with its build command plus `/Bt+ /d1reportTime` (and `/d2cgsummary` in Release), the objects written outside the build tree.

| File | Build | Front end (s) | Back end (s) | Header time (s) | of it, third-party header text (s) |
| --- | --- | --- | --- | --- | --- |
| `network/solve/Estimator.cpp` | Release | 25.0 | 8.1 | 7.1 | 1.3 |
| `network/slip/ThreeCarrier.cpp` | Release | 9.2 | 1.6 | 4.6 | 1.3 |
| `tests/network/test_network_arc_graph_oracles.cpp` | Release | 25.4 | 23.1 | 7.4 | 1.5 |
| `network/solve/Estimator.cpp` | Debug | 25.4 | 1.9 | 7.3 | 1.3 |
| `network/slip/ThreeCarrier.cpp` | Debug | 8.3 | 0.3 | 4.3 | 1.3 |
| `tests/network/test_network_arc_graph_oracles.cpp` | Debug | 21.9 | 3.9 | 6.6 | 1.5 |

- The front end carries 75 to 95 % of an object (all of it in Debug), as the managing session's Ninja reading said.
- Third-party header text (the standard library and SDK 0.65 to 0.75 s, Eigen 0.48 s, spdlog and fmt 0.13 to 0.15 s, GoogleTest 0.14 to 0.18 s) is about 1.3 to 1.5 s an object: the ceiling of what a precompiled header of those headers can save on the header text alone.
- Most of the front end is template instantiation driven by the project's own code: Eigen class definitions 1.3 to 10.4 s and Eigen function definitions 1.3 to 11.0 s an object (the two overlap). The project headers bring 3.1 to 6.0 s of header time: `network/state/RunContext.hpp` 5.5 s into `Estimator.cpp`, `network/driver/Epoch.hpp` 4.9 s into the test, `network/driver/SetupResult.hpp` 3.3 s into `ThreeCarrier.cpp`.
- Heavy inline functions in widely included network headers are compiled again in every object that includes them: `congruenceStatistic` (inline in `network/qc/Congruence.hpp`) 0.51 to 0.53 s, `ZComponent::update` (in the class body, `network/ar/ZStore.hpp`) 0.24 to 0.25 s, `whitenLocalBlock` (inline in `network/driver/RunTypes.hpp`) 0.22 to 0.24 s.
- The configuration header itself is cheap to read (`GnssConfig.hpp` and `GnssConfigTypes.hpp`, 1.35 MB together and mostly comments: about 0.1 s an object once spdlog is read). Its cost is its fan-out.

**Fan-out.** Engine objects from Ninja's dependency record (`ninja -t deps` on a copy of the logs of `worktrees/int1201/build/x64-Release`, built 2026-12-02 13:44 from `int/2026-12-01`); a scan of the include graph of `abd4b5a` (quoted includes) gives the same engine counts, and the test counts (that Release tree held an older test list):

| Header | Engine objects (of 365) | Test objects (of 474, scan) | Commits touching it since 2026-11-01 |
| --- | --- | --- | --- |
| `config/GnssConfig.hpp` | 280 | 365 | 93 |
| `config/GnssConfigTypes.hpp` | 282 | 379 | 97 |
| `network/state/RunContext.hpp` (holds `NetworkKnobs`) | 149 | 94 | 51 |
| `network/driver/Run.hpp` | 105 | 32 | 1 |
| `network/driver/Epoch.hpp` | 101 | 47 | 7 |

`network/driver/Knobs.hpp` does not exist at `abd4b5a`: `NetworkKnobs` is defined in `network/state/RunContext.hpp`, counted in its place. A new network key lands in a section struct of `GnssConfigTypes.hpp` (for example `network.ring_fix.settle_test`, `network.cycle_slip.gf_arc_jump_joint_bar`) and usually in `NetworkKnobs`: it recompiles 282 engine and 379 test objects.

## 2026-12-02: step 1, the precompiled header (`GNSS_PCH`)

Commit `3d880ed` (option off by default). `gnss_core` precompiles 30 standard library headers, `Eigen/Dense`, `fmt/format.h`, the three spdlog headers of `logging/LogManager.hpp` and `nlohmann/json_fwd.hpp`; no project header. The tools and the simulator reuse it (`REUSE_FROM`: their compile definitions equal `gnss_core`'s, checked in `build.ninja`); `gnss_tests` builds its own from the same list plus `gtest.h` (it adds `GNSS_TEST_DATA_DIR` and `GTEST_LINKED_AS_SHARED_LIBRARY`). A source search found no macro defined ahead of these headers that would change them (only `WIN32_LEAN_AND_MEAN` and `NOMINMAX` ahead of `windows.h`, which is not in the header).

**Trial** (one slot, one object at a time, other runs on the machine; `trial_ticket.py`): every risky file compiles with the header, without a warning: `KalmanFilter.cpp` and the test file with `/bigobj`, `ApplicationRealtime.cpp` and `TcpClient.cpp` (`windows.h`, winsock), `GnssConfigLoad.cpp` (the full JSON library after the forward header). A precompiled header compiles in 4 to 5 s. The saving is 1 to 2 s an object: 1 to 16 % on the heaviest network objects, 20 to 60 % on light ones.

**(a) Timing** (`timing_ticket.py`; one ticket holding all six slots for each set; each build alone, Ninja's default parallelism; engines from `3d880ed`, no tracked change):

| Build | Off: wall (s) | On: wall (s) | Off: compile time (s) | On: compile time (s) | Objects |
| --- | --- | --- | --- | --- | --- |
| Release `gnss_processor`, full | 464.8 | 418.1 (-10 %) | 9,138 | 7,731 (-15 %) | 605 |
| Release, after touching `config/GnssConfig.hpp` | 436.0 | 384.8 (-12 %) | 8,042 | 7,153 (-11 %) | 281 |
| Release, after touching one source | 45.8 | 59.5 | 9.6 | 8.1 | 1 |
| Debug `gnss_tests`, full | 650.4 | 517.4 (-20 %) | 13,077 | 10,149 (-22 %) | 1,076 |
| Debug, after touching `config/GnssConfig.hpp` | 582.3 | 481.7 (-17 %) | 11,495 | 9,363 (-19 %) | 645 |
| Debug, after touching one source | 31.6 | 28.4 | 8.8 | 7.2 | 1 |

- The machine is saturated in every full and header build (parallelism 18.8 to 20.4 on 20 hardware threads), so the wall time follows the compile time.
- A one-source rebuild is the archive and the link: the Release link of `gnss_processor.exe` took 22.2 to 38.3 s with either option (six links: off 22.2, 38.3, 22.5; on 27.1, 24.1, 38.3), a spread larger than any difference between the options; the Debug link of `gnss_tests.exe` is incremental and takes 6.6 s.
- The Release objects count `third_party/sofa` (240 small C files, no precompiled header). `REUSE_FROM` makes the three objects of `gnss_processor` wait for the whole of `gnss_core` (seconds in a full build).
- 17:27 to 17:29: a directory scan on D: (metadata reads) ran beside the Release off full build; it may have lengthened that one build slightly.

**(b) Identical outputs** (`identity_ticket.py`; the two engines of `3d880ed`, off `c60bee742a35ab59` and on `697f1ea49132766f` by sha256[:16], run at once on one two-slot ticket; the GPS-only reference files of `abd4b5a`, arms by `rapid_arm.py make`):

| Pair | `products.txt` | `logs/network_ring_fix.csv` | `logs/` through the comparator (CSV and JSON content with wall-clock fields masked; `.log` text not compared) |
| --- | --- | --- | --- |
| Simulator reference, 2 h from 00:31:00 (`golden_sim_gps_refound.json`) | identical, sha256[:16] `03dfb2ca7f689dab` | identical, `c2f11d46d9e32602` | 68 files byte-identical |
| Field 2026 day 146, 2 h (`golden_field_gps_n146_refound.json`, built-in user WTZZ00DEU) | identical, `0d94b67d1a70e6c9` | identical, `bf0bcc5f82e24384` | 70 files byte-identical |
| User start: WTZZ00DEU replaying the off engine's day 146 products from 00:30 for 1.5 h (180 epochs) | none written (a user) | none written | 31 files byte-identical |

The first attempt of these pairs failed to start (exit code 0xC0000135: the copied engines lacked the vcpkg DLLs that sit beside the build tree's executable); its empty comparison is kept apart (`identity/failed_dll/`), and the script now refuses a pair whose engines did not run to the end.

**(c) The Debug suite and the simulator self-test**, built with the header (`suite_ticket.py`, tree `build/x64-Debug-pch`, three shards): 5,417 cases in 750 suites, 5,323 passed, 94 skipped, 0 failed (934 s); `gnss_simulator_selftest` 99 of 99.

**Decision.** Every bar met: the option is on by default from commit `b72a1cb` (a tree configured before keeps its cached value; `-DGNSS_PCH=OFF` builds without it). A source that leaves out an include its own code needs now compiles in the default build and fails only with the option off: an occasional build with the option off (the integration session's suite build, for example) keeps the sources complete.
