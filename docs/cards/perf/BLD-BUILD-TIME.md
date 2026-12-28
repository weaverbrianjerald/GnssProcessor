# BLD: the build time, cut at identical output

**STATUS**

- **id:** BLD
- **topic:** perf
- **status:** open
- **summary:** Pre-registered 2026-12-02 on the author's words of that day ("I don't mind taking some time to optimize our processing and analysis when possible."), relayed by the managing session with its reading of the run gate: on 2026-12-02 up to 16:30, 66 builds held 42 of the 74 slot-hours used and 631 data runs held 26; a median build takes 17 to 23 min of wall time against 52 s for a median run. Step 0 measures where a compile spends its time and how far the configuration and network driver headers fan out; step 1 builds a precompiled header of third-party and standard headers behind a CMake option; step 2 measures the debug-information format, the link and a test target of named files; steps 3 and 4 are proposals.
- **dates:** 2026-12-02 (pre-registered; step 0; step 1, the precompiled header on by default; step 2 and the unity trial, unity batches on by default; step 3 prepared; step 4); 2026-12-04 (the unity batch spread dropped; the Release default of a clone proposed; run gate version 5 built beside the live gate, not switched); 2026-12-21 (where round 50's build time went; the unity configuration leaves the colliding sources out by itself); 2026-12-22 (the unity Debug build and the suite in ten processes timed; the section limit of the object files); 2026-12-26 (the start of a build: the kept compiler environment, one configuration a call); 2026-12-27 (the test files in batches)
- **knobs / posture:** no configuration key, no generated golden file and no output changes. CMake options: `GNSS_PCH` (on by default since `b72a1cb`), `GNSS_UNITY` with `GNSS_UNITY_BATCH_SIZE` 16 (off by default; `scripts/wt_build.ps1 -Unity`), `GNSS_TEST_FILES` (empty: no target); `GNSS_DEBUG_INFO` and `GNSS_FASTLINK` were measured and removed.
- **code:** branch `build/compile-time-2026-12-02` from `int/2026-12-01` at `abd4b5a`, worktree `D:/GnssProcessorSupport/worktrees/bld`; the unity trial on `build/unity-2026-12-02` (worktree `bld_unity`, cherry-picked); proposal 1 of step 3 applied for review on `build/netcfg-split-2026-12-02` (worktree `bld_netcfg`); the Release default of a clone proposed on `build/unity-batch-2026-12-04` (worktree `bld_batch`, `7880c6a`); the scan at configuration on `build/faster-rounds-2026-12-21` (worktree `buildtime`, `023edf6`); `/bigobj` for the test programs and the library's plain build on `build/tests-bigobj-2026-12-22` (`e9121ff`, `78d6e19`).
- **run dirs:** scripts, logs and readings in `D:/GnssProcessorSupport/gates/bld_2026-12-02/`; from 2026-12-21 in `D:/GnssProcessorSupport/gates/buildtime_1221/`.
- **source:** the managing session's order of 2026-12-02 16:36; its tools `D:/GnssProcessorSupport/gates/manager_tools/{gate_kinds,ninja_sessions,gate_day}.py`; the Ninja log of worktree `gl5u`; card [EPC](EPC-ENGINE-EPOCH-COST.md) (the engine's run time).

**Outcome.** An object's time is in the compiler's front end, mostly Eigen template work driven by the project's own headers. A precompiled header of third-party headers (`GNSS_PCH`) cuts a full or configuration-header build by 10 to 20 %; unity batches of `gnss_core` (`GNSS_UNITY`, 26 sources left out, off by default for now) cut the Release builds by a further 42 to 44 % (configuration-header rebuild 384.8 to 216.8 s) and Debug by 28 to 32 %, at about 25 s more for a one-source rebuild. Outputs byte-identical, suite 0 failed for both; the header is on by default. `/Z7` and fast link do not gain. The network section's own header is prepared as a script (36 % fewer objects per network key). Batches of 12 or 24, or the slowest batch spread, do not shorten the build (2026-12-04): on 10 cores it is bound by total work. Run gate version 5 (2026-12-04, built and tested beside the live gate, not switched) holds a line of 600 waiting requests at 6.6 CPU seconds a minute (measured with 600 real requests), against 820 for version 4, which filled all 20 logical processors.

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

## 2026-12-02: step 2, the build changes measured alone (base: `GNSS_PCH` on)

Commits `b98fa26` (`GNSS_DEBUG_INFO`), `0e104eb` (`GNSS_FASTLINK`), `b64d23c` (`GNSS_TEST_FILES`), each inert at its default; `step2_ticket.py`, one ticket holding all six slots.

**A. `/Z7` in place of `/Zi`: not viable as the library stands.** The Release tree with `GNSS_DEBUG_INFO=Z7` compiled every object (compile time 8,253 s against 8,215 s for `/Zi` in the same ticket: no gain) and then failed at the archive: `gnss_core.lib : fatal error LNK1248: image size (100AB1760) exceeds maximum allowable size (FFFFFFFF)`. With the debug information inside each object, the static library would be 4.3 GB, over the 4 GB limit of the library format. The Debug tree was not tried: its objects are larger than the Release ones (33.3 against 26.8 MB for `Estimator.cpp` with `/Zi`), so it would cross the same limit. `/Z7` would need `gnss_core` split into several libraries; it matters again for a compiler cache (step 4), which requires `/Z7`. The ticket stopped there; parts B and C ran in a ticket of their own.

Two disturbances in that ticket, recorded: from about 19:05 to 19:08 a worktree checkout (4,464 files written to D:) and two source scans ran beside the base full build (455.6 s, against 418.1 s for the same build in step 1); from 19:11 to 19:13 a source scan ran beside the `/Z7` build.

**B. The link.** `GNSS_FASTLINK=ON` put `/DEBUG:FASTLINK` on the Release link after `/DEBUG` (read from the link command); after a one-source rebuild the link of `gnss_processor.exe` took 22.5 s with it and 22.6 s without. No gain, and a fast-link PDB needs the build tree's objects in place, which a copied run engine does not have: removed (`09637fd`, with `GNSS_DEBUG_INFO` in `e8e9a6d`). The Debug link is already incremental (CMake's default `/INCREMENTAL`): 6.8 s after a one-source rebuild against 23.9 s with `/INCREMENTAL:NO`; nothing to change.

**C. A test target of named files.** `GNSS_TEST_FILES` names test sources; `gnss_tests_named` builds them with `gnss_core` and its own precompiled header. With two files (`test_math_core.cpp`, `tests/network/test_network_arc_graph_oracles.cpp`), after touching `network/state/RunContext.hpp`: `gnss_tests` 360.8 s (243 objects, link 23.3 s), `gnss_tests_named` 229.4 s (150 objects, link 14.6 s), 36 % shorter; its first build on a built core 43.4 s. Kept (`b64d23c`), off unless a list is given: `-DGNSS_TEST_FILES="tests/a.cpp;tests/b.cpp"` once, then `ninja gnss_tests_named`.

### The unity trial (`GNSS_UNITY`, the managing session's order of 19:05)

Commits `86c655d` and `060ca8e`: `GNSS_UNITY` (off by default) sets `UNITY_BUILD` on `gnss_core` with `GNSS_UNITY_BATCH_SIZE` (16) and `/bigobj`; sources left out with `SKIP_UNITY_BUILD_INCLUSION`, 26 in all:

- 5 that include `windows.h` (directly, or through `curl/curl.h` or `winsock2.h`), whose macros would reach the sources after them: `app/ApplicationRealtime.cpp`, `realtime/TcpClient.cpp`, `common/CurlGlobalGuard.cpp`, `products/DataDownloader.cpp`, `realtime/NtripClient.cpp`;
- 2 that the executables compile again (`math/Coordinates.cpp`, `math/Interpolate.cpp`): inside a batch object the library's copy came in with the batch and was defined twice at the link (LNK2005); as objects of their own the linker leaves them out, as before;
- 19 whose internal names (unnamed namespace, `static`, namespace-scope constants, aliases) another source of the same batch also declares, found by a scan of the sources before the first compile (`unity_scan.py`): for example `medianOf` (three pairs), `stationName`, `maxOf`, `splitCsv`, `jsonEscape`, `kTecuToElectrons`, `kPi`, the alias `R`.
- CMake leaves out on its own the 2 sources with a `COMPILE_FLAGS` property (`KalmanFilter.cpp`, `ApplicationNetworkAssembly.cpp`).

The first compile with those exclusions had no error; the link needed the 2 above. 21 batches. Time spent on exclusions: under 30 minutes of the two-hour cap.

**Release** (`unity_ticket.py`, one ticket holding all six slots; base: step 1 with the precompiled header):

| `gnss_processor`, Release | Precompiled header (step 1) | Header and unity | Change |
| --- | --- | --- | --- |
| full build | 418.1 s (compile 7,731 s) | 242.7 s (compile 3,336 s) | -42 % |
| after touching `config/GnssConfig.hpp` | 384.8 s | 216.8 s | -44 % (the bar: at most 269.4 s) |
| after touching one source | 59.5 s | 76.3 s | the source's batch (28.5 s) and the link |
| peak memory | | compilers 17.8 GB (22 at once), machine 49.4 of 137 GB | |

The slowest batch (160 to 190 s) bounds the wall time: parallelism 14 in place of 19. A smaller batch would spread it; not measured.

**Debug**, `gnss_tests` (unity on `gnss_core` only; the 474 test files compile one by one as before):

| `gnss_tests`, Debug | Precompiled header (step 1) | Header and unity | Change |
| --- | --- | --- | --- |
| full build | 517.4 s (compile 10,149 s) | 350.3 s (compile 6,601 s) | -32 % |
| after touching `config/GnssConfig.hpp` | 481.7 s | 348.0 s | -28 % |
| after touching one source | 28.4 s | 41.6 s | the batch (23.8 s) |
| peak memory | | compilers 21.2 GB, machine 53.1 GB | |

**Identity** (`identity_vs_on.py`): the unity engine (`gnss_processor_bld_unity.exe`, sha256[:16] `c31d20a2a8b3714a`, same sources as step 1's engine with the header) against step 1's runs: simulator 2 h and day 146 2 h products (`03dfb2ca7f689dab`, `0d94b67d1a70e6c9`), ring-fix files and all 68 and 70 trace files byte-identical; the user start's 31 files identical. The compiler's freedom to inline across the sources of a batch moved no output.

**The suite**, built with the header and unity (`suite_ticket.py`, tree `build/x64-Debug-unity`, three shards): 5,417 cases, 5,323 passed, 94 skipped, 0 failed; `gnss_simulator_selftest` 99 of 99.

**Decision.** Every bar met and the outputs byte-identical. On the managing session's terms for the 2026-12-02 merge round the option stays off by default (`2b89231` made it the default, `42033c4` reverts that); whether a unity engine serves as a round's engine is the managing session's decision. Costs when it is on: a one-source rebuild compiles its batch (about 25 s in place of 8 s); a new source whose internal name collides with another of its batch fails to compile (a redefinition error) and is renamed or added to `GNSS_UNITY_EXCLUDE`; adding a source shifts the later batches, so a collision can appear in a file nobody touched.

**What a worker types** (`scripts/wt_build.ps1`, from the worktree; switches from `2762030`):

| Purpose | Command | Tree |
| --- | --- | --- |
| a round engine (Release, every data run) | `scripts\wt_build.ps1 -Config x64-Release -Target gnss_processor`, with `-Unity` when the round's engine is a unity build | `build\x64-Release` (or `-unity`) |
| a compile check | `scripts\wt_build.ps1 -Config x64-Debug -Target gnss_core` (with `-Unity` after a header edit: the batches recompile faster) | `build\x64-Debug` (or `-unity`) |
| a few test files | `scripts\wt_build.ps1 -Config x64-Debug -TestFiles "tests/test_a.cpp;tests/network/test_b.cpp"`, then `build\x64-Debug\gnss_tests_named.exe` | `build\x64-Debug` |
| the Debug suite | `scripts\wt_build.ps1 -Config x64-Debug -Target gnss_tests`, then `python scripts\unit_shards.py run` | `build\x64-Debug` |
| the plain build | `scripts\wt_build.ps1 -Config x64-Debug -Plain -Target gnss_tests`, then `python scripts\unit_shards.py run --exe build\x64-Debug-plain\gnss_tests.exe` | `build\x64-Debug-plain` |

**When the plain build runs.** Once per merge round, for the round's Debug suite (the managing session's condition at integration); and by a worker before a change lands that adds, removes or moves a source or header file or removes an `#include`: those are the changes after which a source can lean on the precompiled header or on a batch neighbour for an include of its own, which the default build does not notice.

## 2026-12-02: steps 3 and 4

### Step 3: narrowing the configuration header's fan-out (proposal; no source changed)

Counts from `fanout.py`, `fanout_step3.py` and `step3/split_count.py` (`gates/bld_2026-12-02/`), over the source lists of `abd4b5a`:

- 49 headers include `config/GnssConfig.hpp`. In 44 of them no inline code calls a member of the configuration and no member holds it by value, so a declaration (`class GnssConfig;`) would do; five need the complete class: `app/Application.hpp`, `network/driver/SetupResult.hpp`, `realtime/RealTimeEngine.hpp`, `rinex/MultiRinexSync.hpp`, `sim/EphemerisProvider.hpp`. With the 44 declared, and each source file that names the configuration including it itself, `GnssConfig.hpp` would still reach 252 of 362 core objects (279 today) and 322 of 474 test objects (365): most sources read the configuration themselves, and `SetupResult.hpp` carries it into the network driver's objects. Declarations alone are a small gain.
- A new network key lands in a section struct of `config/GnssConfigTypes.hpp` and usually in `NetworkKnobs` (`network/state/RunContext.hpp`). Of the 281 core objects that reach `GnssConfigTypes.hpp`, 175 also reach a network header and 106 do not; of 379 test objects, 231 and 148.

Proposals, in order of gain for the common edit (a new network key):

1. **The network section in its own header.** The `network.*` structs move from `GnssConfigTypes.hpp` to a header of their own (for example `config/NetworkConfigTypes.hpp`) that `GnssConfig.hpp` does not include (the configuration holds the section behind a declared type, read through one accessor); the loader, the knob snapshot and the network code include it. A new network key then recompiles at most the 175 core and 231 test objects that reach a network header, and spares 106 core and 148 test objects (38 % of each).
2. **`NetworkKnobs` in its own header** (the `network/driver/Knobs.hpp` named in the layout of `CLAUDE.md`), included by the seams that read knobs and not through `RunContext.hpp` (149 core and 94 test objects today). The count of knob readers decides the gain (below).
3. **Heavy inline Eigen functions out of widely included headers** (`congruenceStatistic`, `ZComponent::update`, `whitenLocalBlock` and the like) into source files: 0.2 to 0.5 s of front end each, saved in every object that includes them today, and in Release their code generation too. This changes where the compiler can inline, so it needs the same-build identity pairs of step 1 (b). Not pursued: the unity batches compile such a function once a batch instead of once a source (the managing session's word, 19:05).

**Proposal 1 prepared (the managing session's word of 19:05: prepare, do not land).** `scripts/netcfg_split.py` (this branch) applies it to a worktree and refuses, saying why, when the layout it expects has changed; it re-applies on the merged tip at the merge round. What it does:

1. The top-level declarations of `config/GnssConfigTypes.hpp` from `ClosedLoopConfig` through `NetworkConfig` move verbatim, comments included, to a new header `config/NetworkConfigTypes.hpp`, which includes `GnssConfigTypes.hpp`; a type that `GnssConfig` itself names (six enums its own members hold, with initializers and inline uses) stays. On `f258cda`: 23 declarations, 4,064 lines; kept `NetworkAprioriSource`, `NetworkBrdcSelect`, `NetworkClockAnchorStat`, `NetworkIfPhaseTdPairs`, `NetworkMwDetectPairs`, `NetworkRxGfDatum`.
2. `GnssConfig` holds the section in a `NetworkConfigHolder` (declared in `GnssConfig.hpp`: a deep-copying holder of `std::unique_ptr<NetworkConfig>`; moves copy), so `GnssConfig.hpp` needs only `struct NetworkConfig;`. `getNetworkConfig()` keeps its signature. The 24 inline accessors that read the section keep their declarations and Doxygen in the header; their bodies move to `src/core/config/NetworkConfigTypes.cpp` with the holder's members.
3. The loader reads `network_config_->` in place of `network_config_.`, and `(*network_config_)` where it uses the whole section (857 places in `GnssConfigLoadNetwork.cpp` and `GnssConfigNetworkPosture.cpp`).
4. The 230 files that read the section (`getNetworkConfig()`, a moved type, or the holder) include `config/NetworkConfigTypes.hpp` beside their configuration include; the generated fragment `tests/support/ConfigDumpGenerated.inc` takes it through `ConfigDump.hpp`.
5. `CMakeLists.txt` lists the new source; `tests/support/gen_config_dump.py` and `scripts/loader_keys.py` read the new header too.

Applied on branch `build/netcfg-split-2026-12-02` (worktree `bld_netcfg`; `netcfg_ticket.py`): Release `gnss_processor` and Debug `gnss_tests` build without an error; the configuration dump generator writes the same fragment (content identical, line ends apart); the 596 Debug cases whose names hold Config, Dump, Loader or Knob: 570 passed, 26 skipped, 0 failed; the engine against step 1's engine with the precompiled header, same sources before the split: simulator 2 h and day 146 2 h products, ring-fix file and every trace byte-identical, the user start's 31 files identical.

Fan-out with the split applied (`fanout.py` on `bld_netcfg`): `config/NetworkConfigTypes.hpp` reaches 181 of 366 engine objects and 241 of 474 test objects. A new network key, which lands in that header, recompiles 181 and 241 objects instead of 282 and 379 today (36 % fewer of each); `GnssConfigTypes.hpp` falls from 523 to 172 KB.

**Proposal 2, the count.** `NetworkKnobs` is defined in `network/state/RunContext.hpp` (lines 172 to 1242, 1,071 of its 3,069 lines) and held there by value (`ctx.knobs`, 1,453 uses). It is read by 118 core sources (117 network sources and the network loader), 61 test files and named by 6 headers (5 of them declare it). Its own header, with `RunContext` holding a reference or a holder, would limit a knob change to those 118 and 61 files, against the 149 core and 94 test objects that reach `RunContext.hpp` today.

### Step 4: a compiler cache shared by the worktrees (option for the author; nothing installed, nothing downloaded)

A cache keyed on the compile's inputs would let a worktree built from the same sources as another (an integration build, then a card worktree cut from it) take every unchanged object from the cache. What it would need:

- **The tool**: ccache (MSVC support since 4.6) or sccache; neither is on the machine, and installing one is a download.
- **`/Z7` objects**: both tools refuse `/Zi` compiles (the shared PDB is written outside the object). Step 2 A found that `/Z7` does not fit `gnss_core` as one static library (4.3 GB, over the 4 GB limit of the format): a cache needs the library split first.
- **Command lines free of the worktree's path**: `GNSS_PROJECT_ROOT` is a public compile definition of `gnss_core` holding the worktree's path, so every object's command line differs between worktrees and no object would be shared. It is read by three source files and 30 test files; it would move into one source file. The include paths are rewritten by the tool's base directory setting (`D:/GnssProcessorSupport/worktrees`).
- **The precompiled header**: support for MSVC's `/Yu` in these tools is limited; to be checked in the tool's documentation before an install, and with `GNSS_PCH` on the cache may need the header off or its own handling.
- **With unity batches**: a batch's key changes when any of its 16 sources changes, so the cache would hit less often per edit; it still serves a worktree that builds sources another worktree already built.
- **Space and place**: a Release tree's objects take several GB with debug information; on D: (USB, absent when disconnected) or on C: within the 100 GB free policy.

## 2026-12-03: unity with the network section's own header against unity alone (dropped, result from the static count)

The managing session's word of 13:47: dropped, the decision it informs being taken (the unity engine serves every round from 2026-12-03; the network section's own header was merged by the integration session as `85488fe`). Result, from the static count (`unity_split_estimate.py`): under unity batches a new network key reaches 20 of 21 batches and 14 single sources with the split, against 21 batches and 18 single sources without; the test objects, which are not batched, fall from 379 to 241. The split helps the tests, hardly the core library; the knob header of proposal 2 is not worth a merge round (dropped by the managing session).

Partial timings of the stopped ticket (`unity_split_ticket.py`, one ticket of six slots, Release `gnss_processor`, each build alone): after touching the network types, 212.3 s for unity alone (40 compile units: 21 batches, 19 single sources) and 204.6 s with the split (34 units: 20 batches, 14 single sources), 4 % shorter. The split built under unity with the 26 exclusions as they stand (its new source shifts the batches; no new collision). The Debug pair was not reached.

## 2026-12-03: the unity scan as a tool

The managing session's order of 14:10: the unity build failed on the merged tip `85488fe`, because `NetworkIonoSameEpoch.cpp` (merged after the unity proof) and `NetworkIonoConstraint.cpp` both declare `kMinPairSatellites` and `linkOf` in an unnamed namespace and meet in batch 12. `scripts/unity_scan.py`, the trial's scan made a tool (it reads `CMakeLists.txt` and the sources, no build tree), finds exactly that pair on `85488fe` and suggests leaving out `NetworkIonoSameEpoch.cpp`; on this branch's sources it finds none. Usage: `python scripts/unity_scan.py [--suggest]` before a `-Unity` build after a `gnss_core` source is added or moved, and at each merge round (exit 1 on a collision). It does not see a collision through a macro defined in a header, an overload made ambiguous by a `using namespace` leak (nine Melbourne-Wubbena sources carry one; reported, not judged), or a source that leans on a batch neighbour for an include (the plain build's job).

## 2026-12-03: the batch 12 collision fixed on the integration branch; the unity build and the scan join the round's checks

The managing session's order of 14:10, carried out by the integration session on `int/2026-12-01`. The two definitions meant the same thing (the same lookup of a receiver and satellite in an epoch's links; the same minimum of three satellites for a receiver pair), so the fix gives each name one owner in place of an exclusion: `networkIonoLinkOf`, inline in `realtime/NetworkIonoFile.hpp` beside the types it reads, and `kIonoMinPairSatellites` in `realtime/NetworkIonoConstraint.hpp`, which both sources include (`b56b39d`). `GNSS_UNITY_EXCLUDE` is unchanged.

- Scan (`scripts/unity_scan.py`, and the gate's own check `gates/merge_1202/unity_check.py` with the tree's exclusion list): the two collisions on `85488fe`, none after the fix. Branch `user/iono-row-gm-2026-12-03` at `55b0a97` (its new `NetworkIonoRowError.cpp` and `StateManagerIonoRowError.cpp`, 366 sources, 22 batches) carries the same two from `85488fe` and nothing of its own; with the fix applied to it, none, and no use of the old names left.
- Build: Release `gnss_processor` with `wt_build.ps1 -Unity` through the gate, fresh tree, 298 steps, 253 s of wall time on six slots; engine `gates/merge_1202/exe/gnss_processor_m1202_unity.exe`, sha256[:16] `4b8ab0fb599067a6`.
- Output: byte-identical to the merged plain engine `gnss_processor_m1202_post.exe` (`ebefbff1410e0f50`, sources `85488fe`) on the simulator 2 h and day 146 2 h pairs (products, ring-fix file, every trace) and the WTZZ00DEU user start (every file); `gates/merge_1202/identity/unity.jsonl`.

From the 2026-12-03 rounds on, a merge round's checks are: `python scripts/unity_scan.py` on the merged tip (exit 0), one Release build with `wt_build.ps1 -Unity` whose engine gives output byte-identical to the round's plain engine on the simulator 2 h pair, the plain Debug suite (0 failed) and the same-build comparison against the engine from before the round. A worker uses `-Unity` only from a tip that carries `b56b39d`.

## 2026-12-04: the unity batch spread (dropped), the Release default of a clone (proposal) and the reader of compile work

The managing session's order after 00:30, items 2 to 4. Sources `int/2026-12-01` at `9580e4b`; worktrees `bld_base` (detached, unedited) and `bld_batch` (branch `build/unity-batch-2026-12-04`); scripts and records in `D:/GnssProcessorSupport/gates/perf_2026-12-01/bld_next/`.

**The batch spread (item 2): dropped under the order's stop rule.** The plan from per-source times (no machine) found the slowest batch of today's layout, batch 12, made of code-heavy sources (`Estimator.cpp` 75 s, `Sbasis.cpp` 67 s, `NormalEquations.cpp` 46 s in a build without unity batches; that batch keeps 63 % of its members' time where the header-dominated network batches keep 21 to 28 %). A model of batch cost from those times did not fit the measured batches (rms 41 s), so the layouts were ranked by builds. Each figure below is one fresh Release `gnss_processor` build of a new tree, alone on six slots of the gate at priority 07 (`build_ticket.py`, `builds.jsonl`); `unity_scan.py` exit 0 on every layout built.

| Layout | Batches | Wall (s) | Ninja (s) | Work (s) | Slowest unit (s) |
| --- | --- | --- | --- | --- | --- |
| batches of 16 (today) | 22 | 234.8 | 213.7 | 3,427 | 168.9 |
| batches of 16, the three heavy sources on their own | 22 | 235.1 | 217.1 | 3,549 | 158.8 |
| batches of 12 | 29 | 244.9 | 225.7 | 3,810 | 164.0 |
| batches of 24 | 15 | 240.3 | 221.9 | 2,855 | 189.5 (the three heavy sources among 24) |
| batches of 24, the three heavy sources on their own | 15 | 248.7 | 231.1 | 3,267 | 183.8 |

Batches of 32 were not built: the scan finds `splitCsv` in both `RtStateSnapshot.cpp` and `NetworkProductIO.cpp` in one batch. Work is the summed time of the build's steps, each timed while the others ran, so it overstates the processor time and moves with the contention.

No layout is faster than today's, so no candidate was timed against it in the interleaved pairs and no engine needed the output proof. The reason is the machine: 10 cores (20 logical processors) and Ninja's default of 22 steps at once. Every build ran 22 steps at once for its first 120 to 150 s (`concurrency.py`), then a tail of about 60 s that holds the last batches, the archive and the link (8 to 27 s). The build is bound by its total work, not by its slowest batch. Splitting a batch adds work; larger batches remove work but make one batch the critical path, and also lengthen a one-source rebuild by construction. The exclusion edit is kept as `x3_exclusions.patch`, not committed.

**The Release default of a clone (item 3): proposal, commit `7880c6a` on `build/unity-batch-2026-12-04`.** With the clone setting `git config gnss.releaseUnity true`, `scripts/wt_build.ps1 -Config x64-Release` builds `build\x64-Release` with unity batches, so every script that reads that exe runs the unity engine; `-NoUnity` builds `build\x64-Release-nounity` without them; a new clone has no such setting and builds without unity batches unless asked. Integration's round script then needs `-NoUnity` on its plain Release line and the copy from `build\x64-Release-nounity`. The wrapper was tested dry (its last step printing the command chain, the setting given through `GIT_CONFIG_PARAMETERS`) over the setting's values and every flag; the setting is set nowhere. Text: `PROPOSAL_release_default.md`.

**The reader (item 4).** `D:/GnssProcessorSupport/gates/manager_tools/ninja_day.py [YYYY-MM-DD]`: compile work by build kind and by worktree for one day from every worktree's Ninja log, and the share of Release work outside unity trees. A default tree that builds unity batches under the proposal's setting is listed as `x64-Release (unity)`. Readings: 2026-12-03, 70,202 of 94,926 s of Release work outside unity trees (74 %); 2026-12-04 to 02:00, 9,171 of 59,250 s (15 %; 22 % without this card's five screening builds), a part day. Ninja compacts its logs now and then, so a day is read on the next day.

## 2026-12-04: run gate version 5 (one pass for all, the batch form, a cap per session)

The managing session's order of 2026-12-04 (run gate version 5). That morning a screen of 595 runs was queued as 595 requests: 621 `python.exe` and 618 `py.exe` held the 20 logical processors at 100 %, and a replay of 19 s took 410 s. The order's reading of version 4: every waiting request repeats the whole pass of the line (`tickets()`: a process check and a read of every ticket, then the order) every 5 s, 2 s at the head, so the cost of a line grows with the square of its length. Version 5 is built and tested beside the live gate; nothing is switched. Files in `D:/GnssProcessorSupport/gates/run_queue/manager_check/gate_v5/`: `slots_v5.py` (sha256[:16] a80a4f4388aa17da), `switch_v5.py` (55a1bac94ebfcb84), `test/`, `measure_pass.py`, `load_test.py`, `dry_rollback_now.py`, `QUEUE_draft_v5.md`.

**The reading checked by measurement** (`measure_pass.py`: scratch queue folders of 10, 100 and 600 synthetic tickets, each owned by a live process). CPU of one pass and of the whole waiting line:

| Tickets waiting | Version 4: one pass (s) | Version 4: line (CPU s a minute) | Version 5: one rebuild (s) | Version 5: line (CPU s a minute) |
| ---: | ---: | ---: | ---: | ---: |
| 10 | 0.010 | 1.4 | 0.014 | 1.2 |
| 100 | 0.027 | 33.3 | 0.045 | 2.2 |
| 600 | 0.173 | 1,251.9 | 0.292 | 7.8 |

The version 4 line counts every waiter's passes at its own rate (5 s, the head 2 s). The version 5 line counts 12 rebuilds a minute, a file status per look for a deep place (0.0004 s when the snapshot changed), 0.006 s per look for a front place with no free slot, and the version check of the hand-over (9 µs per look, 0.11 CPU s a minute at 600). The reading holds: at 600 tickets version 4 asks for about 21 processors, more than the machine has.

**Load test with real requests** (`load_test.py`, one priority-09 ticket holding the six slots, 10:21 to 10:24, 201 s). Per version, the gate file copied to a scratch folder whose six slots are held by a dummy owner, 600 requests started as processes, and their CPU (psutil, user and system) measured over 60 s once all stood in line:

| Version | Requests in line | Waiters' CPU (CPU s a minute) | Machine CPU (20 logical processors) |
| --- | ---: | ---: | ---: |
| 4 | 600 (after 36.4 s) | 820.1 | 100 % |
| 5 | 600 (after 18.2 s) | 6.6 | 14.7 % |

The 820 CPU s a minute of version 4 is what the machine could give it (1,200 CPU s a minute in all, shared with everything else): its demand by the pass count, 1,252, is more than the machine has. The waiters of version 5 use 0.11 of a processor, 124 times less than version 4 measured; the rest of the 14.7 % is outside the line.

**Design.**

1. One waiter at a time (lock `slots/line.lock`, a folder made with `os.mkdir`; a lock older than 30 s is renamed aside) does the whole pass of version 4 (repairs, serving order, protected tickets, the one ticket that could start) and writes it to `slots/line.txt`: a header line, then the ticket names in serving order.
2. `slots/changed` is stamped at every arrival, take, release and departure.
3. The first eight places (slots + 2) look every 2 s. With no free slot they read nothing more; with a free slot and a stamp newer than the snapshot they rebuild it first, then apply the rule of version 4 against the slots as they are.
4. A deeper place reads the snapshot's file status every 3 s, the file only when it changed, and starts only when the snapshot names it as the ticket that could start (it passes a blocked head).
5. A snapshot older than 10 s is rebuilt by the first waiter that sees it, so repairs and a new protection are at most 10 s late.
6. Batch form: `slots.py batch --who L --file F [--n 1] [--priority P] [--slice-min 10] [--retry-failed]` runs the commands of F one after another as one request. Between two commands, after 10 minutes with another ticket waiting, it gives the slots back and takes a new place in the line. Each exit code goes to `F.done.jsonl`; started again, the batch skips the recorded commands. A batch holds no build.
7. Cap: at most three requests in the gate per session, waiting or running (the session is the label up to its first hyphen or underscore). Builds are not counted. A request over the cap is refused at once, exit 76, with the batch form's command line in the message.
8. The serving order, the build rules and the priorities are those of version 4: the snapshot's choice equals the rule of version 4 on 300 random lines (U5).
9. Version guard: a version 5 waiter with a ticket of an earlier version ahead of it does not decide until that ticket has gone. The switch from version 4 is made at an empty line (no slot held, no ticket) by one `os.replace`, so no version 4 waiter is alive after it.
10. Hand-over: every version 5 waiter checks the gate file's status at each look; with another version in place it withdraws its ticket and makes the same request again under that file (a batch runs its remaining commands as one request each). A rollback can therefore be made at once with requests waiting, and no version 5 waiter stays beside version 4 longer than one look.

**Worst-case delay added to a ticket that becomes able to start.** None in the first eight places: they look every 2 s (version 4: 2 s at the head, 5 s elsewhere), plus at most one rebuild (0.3 s at 600 tickets). A deeper ticket that may pass a blocked head: the head's look and its own, at most 2 + 3 = 5 s, as in version 4 (D1 measured 1.0 s, process start included). A ticket that reaches 20 minutes of waiting is protected at the next rebuild, at most 10 s later. After a rollback each request is a new arrival under version 4, in the order in which the waiters see the change.

**Tests** (scratch folders only; no engine run).

- `test/test_v5.py`, 28 checks, all pass: U5 (the snapshot's choice is that of version 4 on 300 random lines), U6 (the cap's session and count), D1 (a deep place passes a blocked head in 1.0 s), C1 (a third request of a session refused in 0.2 s with exit 76 and the batch form named; a build and another session not refused; a batch over the cap refused), H1 (the batch gives its slot back to a waiting priority-04 ticket after its slice and finishes in two turns), H2 (with nobody waiting, one take), R1 (exit codes per command; a second start runs nothing; `--retry-failed` runs the failed command only; a partial record resumes; a batch holding a build refused), V1 and V2 (the version guard in both directions), H3 and H4 (a rollback with a request and with a batch waiting: handed over in 1.2 s, run under version 4 with the command's exit code, records marked "via version 4 run").
- The earlier suites, unchanged, against version 5: `test_v4.py` 18 of 18, `test_v3_units.py` 12 of 12, `test_slots.py` 12 of 13. The one difference is the last check of case 3a, which expects a version 5 waiter to pass a stuck ticket of an earlier version; the guard (design item 9) forbids that by design, and the same case with that ticket marked version 5 passes 13 of 13.
- `switch_v5.py` dry runs in a scratch copy of the gate: version 4 to 5 at an empty line with three check requests (a run, a build, a batch), then version 5 to 4 at once with a request and a batch waiting (`dry_rollback_now.py`): both handed over within 1 s of the swap, both finished under version 4 with exit 0, no version 5 ticket in line 10 s after the swap.

**The switch** (on the managing session's word, at an empty line). `py -3.14 D:/GnssProcessorSupport/gates/run_queue/manager_check/gate_v5/switch_v5.py --live` copies the live file to `slots_v4_backup_2026-12-04.py`, waits for an empty line, puts `slots_v5.py` in place with one `os.replace`, checks the checksum and the compilation, lists any earlier-version ticket 5 s later and sends three check requests. Rollback: `--live --rollback` at an empty line, `--live --rollback --now` at once. Rules 12 and 13 of `QUEUE.md` are drafted in `QUEUE_draft_v5.md` and go in at the switch.

## 2026-12-21: where round 50's build time went, and the unity build made to configure itself

Order of 2026-12-21 (the author: "Why are builds so slow?? Do we need a Debug when we already have Release?"). Sources `int/2026-12-01` at `e19ef8f`. The full reading is `D:/GnssProcessorSupport/gates/buildtime_1221/WHERE_THE_TIME_GOES.md`; its scripts are in `tools/`, their outputs in `data/`. It was made from logs on disk, without a build.

**Round 50.** Release `gnss_processor` 963 s, Debug with every target 1,054 s, the suite in four shards 370 s, the self-test 6 s.

| Finding | Figure | Read from |
| --- | --- | --- |
| The Release ran 6.5 steps at once on 20 logical processors: its script caps the jobs at 7 while its ticket held three of six slots | 6,143 s of work in 938 s | `.ninja_log` of worktree `round50`; `merge_r50/r50_rel.cmd` |
| Unity batches are not in use: last built in round 10 (2026-12-05); on `e19ef8f` four pairs of sources collide | 4 pairs | `data/round_builds.txt`; `scripts/unity_scan.py` |
| A kept tree would have rebuilt most of it | 216 of 418 engine objects, 83 % of the work | `data/incremental.txt` |
| The same with `NetworkConfigTypes.hpp` untouched | 81 % of the work | `data/header_without.txt` |

**What of this card is in force on 2026-12-21.** In every round build: the precompiled header, the network section's own header, run gate version 5. Not in the rounds: unity batches, the kept integration tree (since round 39), and the `-Plain` Debug build that proves each source carries its own includes (last about round 33, 2026-12-16).

**The output of the unity engines on record.** The run folders of six integration builds of 2026-12-03 and 2026-12-04 hold the runs of the plain and of the unity engine. Compared again, file by file (`data/unity_pairs.txt`): 18 pairs; the six user starts are identical in every file; in the 12 network pairs 36 of 41 files are, all products among them. The other five are the same five in each pair, and field by field (`data/unity_pairs_fields.txt`) they differ only in times, dates, run and configuration paths with the configuration's hash, and the build's label.

**The change (`023edf6`).** The configuration of a unity tree runs `scripts/unity_scan.py --cmake` and compiles the sources it names on their own. Nobody edits `GNSS_UNITY_EXCLUDE` by hand after a merge. A scan that fails stops the configuration. `wt_build.ps1 -Unity` configures on every call.

**The check**, forecast first (`unity_syntax/FORECAST.md`), one gate slot, Release flags, syntax only (`/Zs`):

- The configuration left out `PairStepDetector.cpp`, `NetworkRegionalWire.cpp`, `PacedFrames.cpp` and `OutputAge.cpp`, as forecast.
- CMake's batches equal the scan's in content and order: 381 sources in 24 batches.
- All 24 batches compile, 0 errors (`unity_syntax/summary.txt`). A first attempt failed on 23 of 24 with C1041: the check's own command line kept `/Zi` without `/FS`, so that its three compilers wrote one program database. It says nothing about the sources (`unity_syntax/run_attempt1_pdb.log`).
- A second configuration leaves the batch files untouched and changes no compile command: `build.ninja` differs only in the list of CMake's own module files, and a third equals the second. It costs 13 s (`unity_syntax/markers.log`).

**Not shown:** the link, the build time, the output and the suite of a unity build on these sources. They need a full build. The forecast from this card's ratios (0.43 of the work in Release, 0.65 for the Debug test program), not timed: Release 963 s to about 420 s at 7 jobs and 330 s at 10; Debug 1,054 s to about 720 s.

**Debug or Release for the suite.** Debug stays for now. Two faults of December stopped a Debug suite on an assertion that a Release build does not have (`<vector>` line 1949 in round 21, `<random>` line 2548 on 2026-12-17), both in tests. By the compiler's own headers `_MSVC_STL_HARDENING=1` would show the first in an optimized build and not the second. Section 4 of the page lists what would have to be measured first.

## 2026-12-22: the unity Debug build, the suite in ten processes, and the section limit of the object files

Reports `gates/week_1221/reports/buildtime_06.md` and `buildtime_07.md`; folders `full_unity/` and `bigobj/` of `D:/GnssProcessorSupport/gates/buildtime_1221/`. Every time below was read on a machine that other work shared.

**In a round.** Rounds 50c and 50d built their Release engines with `-Unity`: 456 s and 394 s from marker to marker (`merge_r50c/markers.log`, `merge_r50d/markers.log`), against 963 s for round 50's plain build. Both ran the suite in ten processes.

**The unity Debug build** (sources of round 50 with this card's branch, the two test programs only):

| Step | Unity | Processors busy, of 20: the ticket, the rest | Round 50, plain |
| --- | --- | --- | --- |
| Build | 934 s | 8.3, 11.2 | 1,055 s |
| Suite in four processes | 576 s | 3.3, 14.5 | 391 s |
| Suite in ten processes | 260 s | 7.2, 11.1 | not run |

- The suite gives 6,991 cases in 1,063 suites, 6,884 passed, 107 skipped, 0 failed, in four and in ten processes; the case names are those of round 50.
- With load, sources and targets made equal (`data/dbg_sums.txt`) the unity build takes 0.21 of the plain build's work for the library and 0.60 for everything.
- The test sources are 80 % of what is left. A scan (`data/tests_scan.txt`) finds that 120 compilations could replace 634 without a shared name in a batch; the gain is not measured, and 392 of the files have a file-scope `using namespace`.
- Not built on a unity Debug tree: the diagnostic tools, the simulator, the Python module.

**The section limit.** An ordinary object file holds 65,279 sections. Rounds 50c and 50d each lost a Debug build to it (C1128), each at one more test file. Section counts of round 50d's Debug tree (`bigobj/r50d_debug.tsv`):

| Objects | Without `/bigobj`, at or above 0.95 of the limit | Highest of them |
| --- | --- | --- |
| Test sources | 6 | `test_network_chain_frame.cpp` 64,610 (0.99) |
| Library | 2 | `CovarianceIdentity.cpp` 63,588 and `NormalEquations.cpp` 63,250 (0.97) |

**The change (`e9121ff`).** `gnss_tests`, `gnss_simulator_selftest` and `gnss_tests_named` take `/bigobj` as a target option, and the 27 per-file entries for test files are gone. In the default, unity and `-Plain` Debug trees the flag is the only compile option that changes, and it changes in the test programs only (`bigobj/flags.txt`).

**Its cost.** 36 test sources and the self-test's four, compiled with and without it in turn (`bigobj/pairs.txt`):

- Processor time of the 36: 297.1 s with, 303.9 s without (-2.2 %, standard error 1.0 %). No cost is visible; a gain is not claimed.
- Object size: 1.1 % more, two bytes a symbol. Over all test objects of the tree this is 6,621 MB to 6,683 MB.
- The cost is the same in a plain and in a unity tree: the test sources are never in a batch, and their commands are equal in both.
- Not measured: the link.

**Open:** the same option for the library's plain build. The unity build has it. The four per-file entries of the library cannot simply grow, because a source with that property is left out of the unity batches.

### The library's plain build (`78d6e19`)

The open point above was decided the same night: `gnss_core` takes `/bigobj` in a plain build too. The target option moves out of the unity condition; the four per-file entries stay, so the batches of the engine do not change.

- **Compile commands** of `e9121ff` against `78d6e19` (`bigobj/lib/flags.txt`, `other_lines.txt`): in the default and `-Plain` Debug trees every object of `gnss_core` takes the flag and nothing else changes; the unity Debug tree has the commands it had; the unity Release's `build.ninja` is byte-identical, so the engine of a round is untouched.
- **Compiled:** 325 of the library's 450 sources in the default Debug tree, and its precompiled header, none failed (`bigobj/lib/compile.log`). The build was cut off there. Not among them: `CovarianceIdentity.cpp`. Not compiled: a tool that reuses the library's header.
- **Size:** the 325 objects on disk that had no flag before (the header's among them) grow from 1,719.2 to 1,735.4 MB (+0.95 %) with the same section counts as in round 50d's tree. All objects of the library: 2,814 to 2,837 MB (+0.8 %), computed from the symbol counts.
- **Not measured:** the compile time of the library's objects with and without the flag.
- **Compiled later the same morning** (`bigobj/lib/rest.log`): `CovarianceIdentity.cpp` with the flag (63,588 sections), and `rtcm_diag.cpp`, a tool that takes the library's precompiled header without having the flag itself. Both compile. The other 124 sources were not compiled with the flag here.
- **The library's compile time under the flag:** about 4,700 s of summed step time at three jobs, an estimate: 2,455 s for the 325 sources, which are 0.52 of the library's time in round 50e's Debug build (`bigobj/lib/library_time.txt`).
- **Counting a target's work before a build:** in these trees `ninja -n` stops after the check of the globbed sources and lists no compile. `ninja -t commands <target>` lists every command behind a target, finished ones included: 695 for the object of `rtcm_diag.cpp`, because it waits for the finished library, and 2 for that of `CovarianceIdentity.cpp`.

## 2026-12-26: the start of a build (`2aa846a`, `8335cac` on b306dd8)

**What it cost.** On the loaded machine of 2026-12-22 six build calls held the build turn for 81 min, 26 of them before the first compile step: `vcvars64.bat` 100 to 217 s a call (6 to 10 s at night), then one or two configurations of 40 to 160 s (`turn/startup.txt`; paths in `gates/buildtime_1221/`).

**The change.** `scripts/vc_environment.ps1` keeps what `vcvars64.bat` sets as a batch file in the temporary folder, tied to the compiler version, x64, the installation and the dates of its files; each build prints which one it took. `wt_build.ps1` puts everything a call sets into one configuration, so a list of test files from another commit no longer stops a reused tree.

**The engine is the same.** One folder, one commit, three unity Release builds: original script, kept environment, original script again. Ninja files and CMake caches are byte-identical. The kept environment's engine equals the third build's in every byte but the link's time and marks and the compile time (60 bytes in 7 places). The first build's engine differs from both in 4,493 bytes of one function.

**That function: the compiler is not repeatable.** In `Meas3Decoder::decode` one of 1,767 instructions differs, `mov rax,rcx` against `mov eax,ecx`; the next one, `and eax,8`, makes both the same. The other bytes are the padding and the jump distances behind it (`env_cache/engine/disasm.txt`). The rounds' engines from 2026-12-21 to 2026-12-23 all hold the second form. So two builds of one commit can differ in code bytes without any change of the sources or the environment, and equality of engines is judged by their output.

## 2026-12-27: the test files in batches (`0e057f4`, `b0c5862`, `6b18a69` on b306dd8)

**The change.** A unity Debug tree compiles the test files in batches too (`GNSS_UNITY_TESTS`): 651 files in 141 compilations, 105 batches and 36 files alone. `scripts/unity_tests.py` chooses them so that no file meets a name of its neighbours. The scans read again only the files that changed.

**The proof build** (`tests_batch/round/`, paths in `gates/buildtime_1221/`; seven jobs on two slots, beside other runs): every batch compiles; the suite's 7,257 cases each have the result of round 50h's plain build, 0 failed; the self-test passes 99 of 99; the 180 files changed since `1cec964` compile alone without the precompiled header. The first trial, on 2026-12-22, had one batch that did not compile: its file now stands in `ALONE`.

**The time.** Build 13.1 min (forecast 10 to 17), against 21.3 min for round 50h's plain Debug build with ten jobs on three slots. Build, suite, self-test and plain check together: 26 min on two slots against 29.5 min on three. At equal load the steps take 0.42 of round 50e's plain build, the library 0.23, the test program 0.49 (`tests_batch/proof_1227.txt`).

**What a batch hides** is a missing include, so a batched round also compiles its changed files alone (`round_scripts/plain_changed.py`).

## 2026-12-27: continued in card BLD2

Later results are in card [BLD2](../../record/cards/perf/BLD2-BUILD-TIME-CONTINUED.md), as this file approaches the 60 KB bar.
