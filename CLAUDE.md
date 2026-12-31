# GnssProcessor

C++17 GNSS post-processor and real-time engine. Supports PPP and PPP-RTK (uncombined), optional IMU integration, integer ambiguity resolution (MLAMBDA), and a backward RTS smoother. Scenario configs: `config/*.json` (one file = one run; `config/ppp_internal.json` is the PPP starting point). New-contributor onboarding: `docs/onboarding/README.md` + `CONTRIBUTING.md`; worked example on the unmerged reference branch `example/stochastic-model`.

## Build

**Visual Studio 2026 Community (v18) + CMake + Ninja, compiler pinned to MSVC 14.51 (2026-11-12). VS 2022 is RETIRED —
standing user directive, 2026-08-12. Do not invoke the 2022 toolchain even
though it is still installed on disk.**

Use the wrapper; it encodes the toolchain traps (vcvars64 path, two CMakes, `%PATH%` trap, logger defect), recorded in `docs/onboarding/build_toolchain.md`. A bare `cmake --build` fails; `vswhere.exe not recognized` is benign noise.

```powershell
C:\GnssProcessor\scripts\vs2026_build.ps1 -Config x64-Debug -Target gnss_core   # fast compile check
C:\GnssProcessor\scripts\vs2026_build.ps1 -Config x64-Debug                     # full Debug + tests
C:\GnssProcessor\scripts\vs2026_build.ps1 -Config x64-Release                   # every data run
C:\GnssProcessor\scripts\vs2026_build.ps1 -Config x64-Debug -Reconfigure        # after a toolchain change
```

Targets: `gnss_core` (static lib), `gnss_processor` (exe), `gnss_tests` (exe),
`gnss_processor_module` (pybind11 `.pyd`), plus `gnss_simulator_selftest`.

Build tree: `build/x64-Debug` and `build/x64-Release` — both are **git-ignored
and disposable**; regenerating from scratch is one wrapper call (~180 s Debug).

**Instruction set: AVX2 by default since 2026-11-07** (CMake cache `GNSS_ARCH`, card AV2): every machine that runs the binaries needs AVX2; outputs differ from the SSE2 build by a neutral spread, so compare runs of one build only. `GNSS_ARCH=SSE2` (worktrees: `wt_build.ps1 -Arch SSE2`, tree `build/<Config>-sse2`) rebuilds the earlier instruction set.

**Disk placement (owner request, 2026-10-13: keep C: free, target D: for builds and runs).** D: is USB-attached and unavailable while disconnected.
- **Worktrees and their builds go on D:**, as
  `git worktree add D:\GnssProcessorSupport\worktrees\<name>`, built with
  `scripts\wt_build.ps1` from inside that worktree (it roots the build tree at
  its own checkout). `scripts\vs2026_build.ps1` hard-codes `C:\GnssProcessor`
  and rebuilds the MAIN tree from anywhere. A worktree of this repo still loads
  the `C--GnssProcessor` auto-memory (memory keys on the git root).
- **Rapid-arm runs go on D:** with `RAPID_RUNS_ROOT` set, e.g.
  `D:/GnssProcessorSupport/runs_nom` (`scripts/rapid_arm.py`, and
  `scripts/nom_td_gate.py` resolves bare run names there too). Inputs still
  come from C: (`data/`, the sim fixture `runs/simnet60_quiet_col_24h`).
- **Finished runs move to `D:\GnssProcessorSupport\runs\<same name>`**
  (MANIFEST addenda). Folders that configs read stay on C:, or move with a
  junction left at the old path. Never `robocopy /MOVE` without `/XJ`, and
  never `scripts/run_decomp_arm.py --force` on a junctioned run dir (its
  `resolve()` + `rmtree` deletes the D: target).
- Claude session scratchpads (`%TEMP%\claude\...`) move to D: only if the owner sets the documented `CLAUDE_CODE_TMPDIR` variable (new sessions only).

**NEVER run `gnss_processor` on data from the Debug tree** (standing user
directive). Debug's unoptimized Eigen is 50–100× slower — a Release run of
minutes becomes hours. Debug is for compile checks and `gnss_tests` only;
every data run (smoke, field grade, A/B, timing) uses
`build/x64-Release/gnss_processor.exe`. When another session may rebuild
concurrently, run a renamed copy (e.g. `gnss_processor_fable_run.exe`) so the
linker never hits a locked exe.

## Layout

```
include/        All public headers, organized into subdirs mirroring src/core/ — heavy Doxygen is the norm.  Always
                include with the subdir prefix: `#include "filter/KalmanFilter.hpp"` not `#include "KalmanFilter.hpp"`.
                CMake adds `include/` to the include path; the subdir is part of the include string.
  app/          Application.hpp (post-processing + real-time entry points; impls split across Application.cpp /
                ApplicationBaseline.cpp / ApplicationRealtime.cpp)
  atmosphere/   Ionosphere, Troposphere
  common/       Truly cross-cutting types and identifiers only: Constants, Namespaces, GnssTypes, PppTypes, PppState,
                PppObservation, EpochMeasurement, PppUtils, SignalBand
  config/       GnssConfig + GnssConfigTypes (the config enums + POD sub-structs, relocated out of the GnssConfig.hpp
                header; GnssConfig.hpp includes it) + GnssConfigJsonHelpers (loader split into per-section helpers in
                src/core/config/GnssConfigLoad.cpp)
  corrections/  GnssCorrections, OceanTideModel
  filter/       KalmanFilter, StateManager, StateKeySchema, Smoother, AmbiguityResolver, ImuIntegrator, PivotManager
                (PPP-RTK SD), DdPivotManager (baseline DD)
  logging/      LogManager, TraceLogger, KalmanFilterLogger, WlsLogger
  math/         Coordinates, TimeUtils, Interpolate, WlsEstimator
  measurement/  MeasurementModel, StateInitializer, BssdTransform, BrsdTransform (BSSD: PPP-RTK SD via
                BssdTransform::apply, baseline DD via BssdTransform::differenceBrsd composed on BrsdTransform output)
  model/        PppModel (also hosts uncombined PPP-RTK, composed with measurement/BssdTransform), StochasticModel,
                Antenna, Planetary, ModelGeometry
  products/     ProductManager, ProductCache, ProductParser, PathResolver, ProductResolver, ProductTypes, DataDownloader
  realtime/     NtripClient, RtcmStreamReader, RealTimeEngine
  rinex/        RinexParser, MultiRinexSync
  rtcm/         RtcmParser
  slip/         CycleSlipManager + detectors: MwSlipDetector, GraphicSlipDetector (active); IfPhaseSlipDetector (active
                on the NETWORK path — network.cycle_slip.if_phase_td; STAGED for user/kinematic); GfSlipDetector (STAGED
                — uncompiled, not wired in; see its header banner); IonoVariabilityMonitor
  network/      The network producer, one folder per concern, mirrored under src/core/network/ (tests: tests/network/).
                File basenames drop the Network prefix (class NetworkEstimator is in network/solve/Estimator.hpp);
                include with the full prefix: `#include "network/qc/Raim.hpp"`.  The wire I/O, emitter and state
                snapshot (products/NetworkProductIO, NetworkProductEmitter, NetworkStateSnapshot) stay in products/:
                consumers and the real-time engine include them.
    driver/     ApplicationNetwork*, Run, Epoch (+ admission, observers), Knobs, run-type headers, stream front end
    state/      RunContext, Entities, RunFields, snapshot write, warm resume, border stash and prior, carry sites and
                disposition, ArcLedger
    assembly/   station build, split, anchors and carry; contributions; parameter inventory and registry; responses;
                admissions; band scopes; SignalRoster
    carry/      the carried families (leveling, phase colour, slant iono, rx clock, rx code bias, ZWD), harvest,
                install, invariant-carry driver, DD prior, injector, coupling, shared history, carry VCE
    solve/      solve glue and stations, estimator, normal equations, rank gate, datum (clock, code bias, phase, chain,
                S-basis, anchors)
    qc/         RAIM (+ within-epoch), clock QC, gross-LOS, prefit and redundancy census, Baarda, congruence, MDB,
                relevel
    slip/       slip QC and funnel, oracle and pin, gap-resume census, raw observables, common-band scope, the PASS A
                scan and drain stages
    ar/         arc graph and life, cycle basis, lattice, suspect, fixed cycles, producer AR, SD-EWL (rows and row
                stages), float vehicle, z-store
    emit/       solution prep, emit and store, ledger emit, broadcast wire, PB hold, emit rebase
    diag/       trace sweeps and diagnostics, run traces, station block
    runend/     the run-end report table, its walker and the driver-level reports

src/core/       Implementation files mirror the include/ subdir layout one-to-one (app/, common/, config/, logging/,
                math/, products/, slip/, network/, etc.).  User-edited scenario configs live in the top-level config/
                dir, not here.

tests/          GoogleTest unit suite in `gnss_tests.exe` (network tests in tests/network/, shared harness in
                tests/support/); tests/sim/ is a SEPARATE target, `gnss_simulator_selftest`. docs/test_suite.md
                documents the real-data truth-graded harness, NOT this unit suite.
logs/           Runtime CSV traces + spdlog files.  Hard-coded `./logs` relative to the process CWD
                (`Application::log_dir_`); git-ignored, recreated by the next run.
runs/           Campaign run outputs (the git-ignored default output dir). Finished runs live on
                D:\GnssProcessorSupport\runs\ under the same names, so a cited `runs/<name>` resolves there
                (D:\GnssProcessorSupport\MANIFEST.md maps every move). Runs whose newest file predates 2026-09-02
                were deleted on 2026-11-02, with the old archive D:\GnssProcessor_archive\: a run cited from
                before September is regenerated, not looked up (history: docs/onboarding/build_toolchain.md).

scripts/        One-off Python utilities (bootstrap_internal_data.py populates data/ for internal-mode runs).
data/           Local cache for internal-mode test fixtures. Empty in git (.gitignored except for README.md shells);
                populated by the bootstrap script in the date-first layout: data/<YYYY-DOY>/{products,obs/<station>}/,
                data/static/{atx,nc}/, data/cache/<YYYY-DOY>/ (see "File management" below).
```

Anything that genuinely belongs to *every* TU lives in `common/`; everything else
got pulled into a category dir.  When adding a new file, prefer the most
specific subdir that fits — resist the urge to drop new headers into `common/`.

## Documentation: the working set and the record (standing user directives, 2026-09-14 and 2026-11-09)

**`docs/INDEX.md` is the single entry point.** The working set of `docs/` holds only what is
active: the current program (`docs/refound/NETWORK_REFOUNDING_2026-09-14.md`, its open and parked
cards, and their list `docs/refound/CARDS.md`), the known-issue registers (`docs/status/`), the
config ledger, the onboarding pages, the mathematical reference (`docs/report/`) and a keep-list
of references an active file cites. Everything closed is in **`docs/record/`**, which mirrors the
old layout (`docs/refound/X.md` became `docs/record/refound/X.md`);
`python scripts/docs_record.py resolve <old path>` finds a moved file. The author's directives:
*"We need a method to organize our whole project, rather than simply appending to these massive
files"* (2026-09-14) and *"we should eliminate clutter in this project and only keep the active
or known-issue parts"* (2026-11-09).

The rules, all enforced or checked:

1. **One card = one file**: a program card in `docs/refound/`, any other in
   `docs/cards/<topic>/`. Pre-register it as a file, with its entry in `docs/refound/CARDS.md`.
2. **Results are appended to the card's file only**, below its text under a dated heading;
   never to a register, a list or the archive. A closed card in the record still takes results.
3. **The entry is written twice:** at pre-registration and at close. **A card closes in one
   commit:** its STATUS becomes `closed` or `superseded`, and
   `python scripts/docs_record.py close <card>` moves the file and its entry into the record and
   re-points every link to it.
4. **No file over ~60 KB** outside `docs/record/archive/`; split by topic as one approaches it.
   The one exemption is the generated ledger view `CONFIG_promotion_ledger.md` (`SIZE_EXEMPT` in
   `scripts/docs_index_check.py`).
5. **Every card file starts with the STATUS block** (`id`, `topic`, `status`, `summary`,
   `source`) and an **Outcome** paragraph (about 90 words); `status` ∈ {`open`, `closed`,
   `parked`, `superseded`, `reference`}. The header is revised as results land; the body never
   is (field details: `docs/INDEX.md`, rule 5).
6. **The record is not rewritten.** It changes by moves into it, results appended to its cards
   and link targets the tool re-points. The frozen monoliths (`docs/record/archive/`) are kept
   byte for byte.
7. **`python scripts/docs_record.py verify` must pass before a docs commit.** It runs
   `scripts/docs_index_check.py` (reachability from the index, dangling links, STATUS blocks, the
   60 KB bar, the frozen banners, the generated ledger view, no closed card outside the record),
   `scripts/docs_split.py --verify`, `scripts/ledger_render.py --check` and
   `scripts/make_golden_config.py --verify`.

**Never rewrite, shorten or reflow existing section text.** The docs are the scientific record; a
superseded result is annotated, not deleted, and a move changes where the record lives, not what
it says. A card's history from the 2026-09-14 split sits below its `<!-- BEGIN VERBATIM: … -->`
marker: new results go under a dated heading below it, and the links inside it are left as
written (they name the old locations and are deliberately not checked).
`python scripts/docs_split.py --verify` proves the split byte for byte (results appended below a
body are reported, not failed); `--build` renders a missing card from `scripts/docs_map/*.json`
and never re-renders an existing card or stub.

⚠ **The config ledger is `docs/CONFIG_promotion_ledger.json`** (one verdict per config key; `docs/topics/config-ledger.md`). A ledger change is a JSON edit, a re-render and the two verifies; a new knob gets its row in the same commit.

## Conventions

**Config toggles.** New feature flags follow:
```cpp
bool enable_X_{false};                                         // in GnssConfig private members
bool enableX() const { return enable_X_; }                     // getter (doxygen expected)
enable_X_ = jval<bool>(json, "section.enable_x", "enable_x", false);  // JSON parse
```
JSON section is `processing` (loop-level toggles) or `estimation` (state-vector toggles). Also add to `isLoggerEnabled` and the summary toggle-log line if it's user-visible. `run_smoother` and `gnss_rate_s` are recent examples.

**CMake.** Explicit source list in `CMakeLists.txt` — no globbing. New `.cpp` files must be added manually or the linker will surface mysterious undefined-reference errors.

**Doxygen.** Public API in headers gets full Doxygen (`@brief`, `@param`, `@return`). The existing style is unusually thorough — match it, don't dilute it.

**State-vector discipline.** `StateManager` is the single source of truth for state layout and dynamic key→index maps (ambiguities, per-sat iono, code biases, sat biases, system time offsets). `KalmanFilter` operates on state owned by `StateManager`. Don't add sibling classes that own parallel state; extend `StateManager`.

**Organization (standing user directive, 2026-10-08).** "The codebase should be so
incredibly organized that I can read it and follow easily, and anyone new can immediately
begin contributing." Every change is judged also on whether a reader can follow it: one
owner per concept, typed identities, declared properties, run-start tables a human reads,
short functions with a linear story. On refactors, a clear structure outranks byte identity:
the same-build golden comparison still runs, and any output move is explained before it
lands. The network producer is being reorganized under card NOM
(`docs/record/refound/NOM_network_object_model_2026-10-08.md`): new network code takes its
identities from `common/GnssIdentity.hpp` (constellation traits, `SatId`, `SignalId`,
`LosId`, `ArcId`; no new `sat[0]` / `sig[1]` parsing), and every station state column has a
declared disposition in `network/assembly/ParamInventory.hpp` (the "parameters as armed" table
at run start). Plain value types and tables; no behaviour classes, no virtual dispatch.

**Documentation prose style (standing user directive, 2026-09-19).** New or edited
Markdown (README, CONTRIBUTING, `docs/onboarding/`, new cards, summaries) uses an
impersonal, concise, technical register. No second-person address ("changes to X are
made in Y", not "you change X"); imperatives only inside numbered procedures. No em
dashes: use a period, colon, comma or parentheses. No personal names as points of
contact ("a maintainer"). Claims are verified against the code or a run before they
are written. This does NOT license rewording the existing scientific record
(`docs/record/`, the cards in `docs/refound/` and `docs/cards/`, this file's older sections). AI
assistants are permitted on this project under the rules in `CONTRIBUTING.md`
(section "AI coding assistants"); licensing and credit are in `LICENSE` and
`CITATION.cff` (interim OSU notice, credit to Brian Weaver, to be replaced by a
journal citation).

**Git commits — NO Claude attribution (standing user directive).** Commit messages
carry subject + body only. Do **not** append `Co-Authored-By: Claude <model>
<noreply@anthropic.com>` in any model/version variant, and no "Generated with
Claude Code" line. This overrides any harness default that says to add one.
Co-author trailers for human collaborators are fine.

This is enforced mechanically by `.githooks/commit-msg`, which strips the trailer
rather than rejecting the commit (a rejection just gets retried by an agent that
does not know the rule). **The hook needs one command per clone** — git cannot
auto-install hooks, by design:

```bash
git config core.hooksPath .githooks
```

Without that, the hook is inert and the trailer lands silently. It did: 44 of the
63 commits in the 2026-07-29 `master`→`main` merge carry it, from sessions that
never saw the directive when it lived only in an agent memory file. Those are
published and merged — do not rewrite them; stripping would mean force-pushing
over merged history. Note `core.hooksPath` *replaces* `.git/hooks` wholesale, so
any future hook belongs in `.githooks/` or it will not run.

When auditing for the trailer, grep for `co-authored-by` — a `grep -i claude`
over commit messages false-positives on the literal filename `CLAUDE.md`.

**Commit convention.** Concurrent sessions are normal here, so a tree often holds
several independent workstreams. The established pattern is one commit with a
compound subject (`<areas>: land concurrent workstreams (<item>, <item>, …)`) and
a body sectioned per workstream — see `9a2f289`, `dee2824`, `18b4502`. Read the
other sessions' diffs before describing them, and confirm the tree builds first.

## Standing invariants: pre-flight every new estimation card against these

Mechanism-independent lessons paid for in field time. Check them at SPEC time and again at the
validation gate; "my mechanism is different" is not an exemption.

1. **Every zero-q or stiff time-linked quantity has a wired, tested slip/jump/event response**
   (drop, refloat or re-seed) before an ON field run. A stiff prior carried past a jump warps the
   whole solution (ionosphere and clock absorb the tension). The response has its own re-coupling
   edge: re-seeding from one epoch of code creates a fresh stiff value carrying that epoch's error,
   and at a realistic slip rate the levels random-walk metres with every instrument silent
   (`docs/SPEC_slip_relevel_walk.md`; the float vehicle of card RF-1 drops the prior instead).
2. **Data runs are Release only** (see Build). Debug timings and grades are artifacts.
3. **Every deferral is triaged field-blocking or field-inert, with data for "inert".** A
   field-blocking deferral makes the toggle not field-runnable, and the card says so.
4. **Run-end counters are the ON-path telemetry.** "0 driven / 0 folded" means inert wiring,
   however clean the log.
5. **Grade only datum-invariant or SD quantities** (single-realization mandate); raw wire steps mix
   benign frame drift with defects.
6. **New work is default-OFF and byte-identical when off**; a shared-path edit gets a same-build
   golden comparison (never Debug against Release: verification integers move at the ppm level).
   A refactor may move output when the move is explained before it lands (Conventions).
7. **A mechanism that changes which information reaches which states (gates, deweights,
   admissions, coverage or rank drops, datum handovers, holds, withholds) is an EVENT at both
   edges, with counters and identities.** The decoupling edge bounds what the decoupled states can
   accumulate; the re-coupling edge re-validates or re-seeds what it reconnects. A smooth weight
   ramp is no exemption. Instrument: `network.trace_topology` (a returning station is a
   re-coupling, never a first sighting); the valve inventory is
   `docs/SPEC_prefit_census_observability.md` §13.

## Network runs: start from a golden

The goldens ARE the posture of the re-founding (`docs/refound/NETWORK_REFOUNDING_2026-09-14.md`;
card list `docs/refound/CARDS.md`). Every network arm is a copy of one:

```
config/golden/golden_field_refound.json   # field DOY-129, 58 sta, WTZZ00DEU held-out consumer
config/golden/golden_sim_refound.json     # sim truth bed, 60 sta (runs/simnet60_quiet_col_24h), SZZ000SIM
config/golden/golden_field_n{143..147}_refound.json # the field file on 2026 days 143 to 147 (standard E26): 55 sta, 17 test receivers held out
config/golden/golden_{field,sim}_gps_refound.json # GPS-only lineage (card GOR): the generated files above with active_systems [GPS]
config/golden/golden_field_gps_n{143..147}_refound.json # the GPS-only field file on the same five days
config/golden/golden_field_bds_refound.json # third lineage: the frozen field file + BeiDou B1I/B3I (card BDG)
config/golden/golden_{field,sim}_rf0hv18.json # FROZEN lineages: the float-vehicle posture before 2026-11-19
python scripts/make_golden_config.py --verify   # at session start and after ANY ledger change
```

Posture, one on two beds: the integer-fixing configuration, the main reference since 2026-11-19 (card
IRM), as armed on 2026-12-07. The manifest entries `golden_{field,sim}_refound` list every step with
its date, its card and the author's words; the paragraph as it stood from 2026-11-23 to 2026-12-07 is
in `docs/onboarding/claude_md_history.md`.

- **Network.** GPS L1/L2 + Galileo E1/E5a, dual frequency; self-contained (satellite GF code bias
  pinned at broadcast T_GD, each satellite's value held from the producer's start
  (`network.sat_gf_latch` start, card LAP, since 2026-12-28), no GIM, no Kaula prior, no CODE bias
  file: `files.use_bias_file` false,
  card NBF); free per-LOS slant ionosphere (no SH); float vehicle (`ambiguity_vehicle: float_kf`) on
  the phase-leveling carry with gauge projection and the exact coupling update, with the eq34 chain
  as the phase datum (pair family, event rows, carry shift, receiver phase bias in the block) and
  network integer fixing ring by ring (`network.ring_fix.*`, card NRF: odds gate, certain order,
  held-first, pairs E:L1C/L5Q and G:L1C/L2W, settled flags, entry re-validation, near-null monitor,
  the tracking-break response `resume_response` release, the sign release on every hold, no cap on
  the decisions of an epoch); the single Galileo network (`network.phase_families`); the bad-epoch
  response (card BER); exact epoch time; GPS band 1 on L1C first; Q3 clock anchor and clock step
  test, with the clock scope of a pure datum change (`network.datum_change_mark_scope` clock);
  gross-LOS screen with its 12 m cold bound and the emit-mark fix (`network.gross_los_emit_edges`,
  card GLM); accumulated wind-up with restart refloat; the single-station code pin
  (`network.code_pin_single_leg_hold`, card CPW); station-entry switch A
  (`network.station_single_band_park`, card SEN; switch B `network.station_entry_cold` off); the 300 m
  admission bound (`network.adm_bound_m`, card SCE); the slip detectors at every station whose arcs
  are not pinned (`network.cycle_slip.unpinned_station_detectors`); the parsed-product cache
  (`files.enable_product_parse_cache`). Since 2026-12-07 the check of a station's band identity
  (`network.band_identity`, card SBI: response park, the Doppler and the third-band trigger, trace
  on): the failing constellation of a station (GPS: the whole station) leaves the network until it
  reads sound again, and nothing changes at a station that does not fail. Since 2026-12-30 a station
  whose links are refused is asked and stays in (`network.station_verdict_question` quiet, with
  `network.station_verdict_question_roles`, card SVD6): the constellations that ask get no new
  integer while a receiver of the station's own proves its place beside the network. A
  constellation's datum receiver that asks, and a station whose receiver finds it more than 4 cm
  off, go out at once; a new place is adopted only when a second receiver settles there too. With
  it a satellite's phase level follows its free links when they agree
  (`network.ring_fix.level_agreement`, card SLA). A satellite whose level is in doubt after such a
  move is not flagged settled, so receivers hold no integer on it
  (`network.ring_fix.open_level_unsettled`, card OLT, since 2026-12-30). On the ten reference
  networks it speaks in one, 2024 day 129: eleven GPS satellites are told open from 01:02 on, and
  the built-in user's hour 2 goes from 83.9 to 17.9 mm (hours 3 to 6: 9.1, 8.8, 5.7, 7.2 for 8.1,
  8.9, 5.8, 7.3); it fixes 9.5 minutes sooner and stands 20 to 30 mm farther off (five-minute means)
  for the 25 minutes before; held links there 99.32 %. Known losses: receivers that estimate a new
  position every epoch have no such loss to cure, and no gain is proven for them; one network with a
  led station pays (S02 14:30, first fixes 5.6 minutes later in the mean, 12.1 with free positions);
  one receiver (S44 at S30 10:00) loses its integers for over 30 minutes, and the one that never
  fixes with the key is the same; a station taken out comes back up to 12 minutes later; two
  reported numbers miss their bars (readings over 5 mm farther 28 for 42, 0.67 for at most 0.6; 0.48
  of the minutes off are told, for at least half); four of the readings that improve also improve
  when the receiver starts a minute later. The author's words: "We should activate any fixes
  that are overall helpful. I don't care about a loss of a few mm when the fix solves a problem that
  causes tens, or more, mm error." Known losses: six of 684 settled receivers up to 22 mm worse and
  WUH2 on 2026 day 145 25 mm; the eight observed days hold 0.5 % fewer links than without the
  question, days 144 and 154 1.1 %; a station with faulty data whose place is right stays in, and
  since round 66 the integers decided in the hour before a question and, at its closing, those
  decided while it stood in the constellations its bar never held back are decided again (21 such
  stations: 4,660 wrong link-epochs for 14,940 without the question); a station that moved stays
  out 3.1 hours in the middle for 2.1. Since round 67 a station that moved 2 to 4 cm is adopted in
  place when two receivers agree there, and every question ends within four hours: on nineteen
  simulated networks all eight such stations that are asked end at their true place, 16 to 29 mm off
  before. Its losses: up to 2.6 hours without a held link while a station proves its place; five of
  fifteen small moves are never asked about, two of them 12 and 14 mm off after 6.5 hours, and moves
  in height stay 17 and 18 mm off; an error of 2 cm or more that both receivers share would be
  adopted. Off with the chain: the
  held basis, the prioritized datum and the phase-bias hold (card IRDU stage B: the hold freezes the
  cold estimate). No lanes, F3, SH constraint or seams. Off: the reading of a dense network's stop
  as one smooth field (`network.station_open_move_field`, `network.station_open_field_place`, cards
  NFR and SNP): proven on three draws of unseen cases, not armed in round 66, because receivers
  started at the network's return stand 3 to 149 mm from today's in the first half hour after a
  give-back.
- **Built-in user.** The fixing, differenced user (card IRM: the author's "Yes, fixing user"), which
  counts the network's phase biases as coverage (`model_corrections.bias_coverage_requires_apply`,
  card NBF), with the code-bias gap response (`network.closed_loop.code_bias_gap_response` full, card
  CBG) and the out-of-date corrections rule (`network.closed_loop.drop_unrecorded` and
  `drop_unrecorded_phase_bias`, card USC). Since 2026-12-06 it carries the user keys of the GPS-only
  lineage (the GPS + Galileo port; record `D:/GnssProcessorSupport/gates/ge_port_2026-12-06/ROW.md`):
  its holds kept through a pure datum change and at a mark whose products did not step
  (`network.closed_loop.datum_change_keep_holds`, `mark_keep_unstepped`); the gross-row test acting;
  the receiver-satellite code bias (prior 0.05 m, GPS satellites only); the innovation
  identification; the geometry-free jump test (`estimation.cycle_slip.gf_jump_m` 8, GPS satellites
  only); the data-driven fixing gates of `estimation.ambiguity_resolution` (`no_ratio_upper_bound`,
  `success_rate_replaces_sigma_gate`, `search_includes_pivot`, the `nl_pair` tests with the
  small-call scope `conditional`, `min_success_rate` 0.99); the code choice of the first epoch by
  bias coverage (`network.closed_loop.code_latch_bias_coverage`); the phase colour as a decaying
  state (`estimation.phase_colour_state`, each bed with its own values); two troposphere gradients
  (`estimation.estimate_tropo_gradients`); a loss-of-lock reset only for a bit on a signal the user
  takes (`estimation.cycle_slip.lli_taken_signals_only`, with `lli_slip_mask` 3). Since 2026-12-07
  the floor of the pair test (`nl_pair_test_floor_cyc` 0.04 for arcs that have stood 600 s; the
  author's "Yes, arm it").
- **Field files only:** ocean tide loading from the SIF registry, the GPS IIF / IIR noon-turn attitude
  and the GPS yaw laws with the corrected Sun (`processing.enable_eclipse_attitude`,
  `estimation.enable_sun_frame_correction`); the sim fixture carries none of them. **Sim files
  only:** the ring fix's truth audit (`network.ring_fix.truth_root`).
- **The 2026 day files** `golden_field_n143..n147_refound`: the field file with only the day's keys
  pinned (the poster's day network of 55 stations, its 17 test receivers held out, built-in user
  WTZZ00DEU, kept by the author's "Keep WTZZ" of 2026-12-07). They are the field beds of the
  evaluation standard E26 (card GOR, the author's ruling of 2026-11-30: 2026 days only, the user
  validation begins after the network has converged). A user key is judged on the rows of the 17
  receivers and the simulator, not on the built-in user's late hours.
- **The GPS-only lineage** `golden_{field,sim}_gps_refound` and its day files (card GOR, step 1 of the
  author's depth-first roadmap of 2026-11-30): the generated two-system file with
  `processing.active_systems` [GPS]. It leaves out the band-identity check, the small-call scope,
  the floor of the pair test, the gradients, the station verdict with its question, the
  satellite level's agreement and the word on an open level (documented exceptions: the pair was
  not judged with GPS alone), and
  carries instead the wide-lane rounding test with
  its settle test (`wl_admit_rounding_test`, `wl_rounding_settle_test`; the author's "Yes, with lock
  key" of 2026-12-07) and a receiver-satellite code-bias prior of 0.12 m. The GPS + Galileo files
  stay the primary posture.
- **The frozen lineages** `golden_{field,sim}_rf0hv18` keep the float-vehicle posture before
  2026-11-19 (held basis, prioritized datum, phase-bias hold; the paragraph:
  `docs/onboarding/claude_md_history.md`), generated and verified; the tools whose arms are defined
  on it read those (`scenario_matrix.py`, `prm_ab.py`, `clock_level/scb_arms.py`,
  `clock_level/sfr_calib.py`). There and in the BeiDou lineage the built-in user stays float and
  undifferenced.

- **The BeiDou golden is a separate lineage** (card BDG, 2026-11-02: the author's course B of card BDSB): generated
  from the field golden's output plus `processing.active_systems` with BeiDou, its B1I / B3I priorities,
  `network.second_band_admission` and `network.n3c_wire_per_signal`. The GPS + Galileo goldens stay the primary posture
  and the base of every arm; the sim bed has no BeiDou. Its baseline is card BDSB's arm `runs_nom/_rap_bdsc_c6`.
  Since 2026-11-19 (card IRM) its base is the frozen field file `golden_field_rf0hv18`, so it keeps the float-vehicle
  posture, unchanged, until the author rules on BeiDou under the chain (BeiDou has no ring-fix pair).
- **Generated, never hand-edited.** `make_golden_config.py` builds them from
  `config/golden/golden_manifest.json` and `docs/CONFIG_promotion_ledger.json`, and FAILS when an
  in-regime RECOMMEND_ON/SCOPED knob is unarmed without a documented exception. A knob is armed only
  by the author's decision, through a ledger row and the generator. Loader defaults stay off
  (flipping one invalidates snapshot fingerprints: a migration card).
- **An arm** = a golden copy with ONLY the knob under test and the run paths changed
  (`scripts/rapid_arm.py`). A problem the ledger already resolved means the golden was not the base:
  `git diff` the arm against it. `golden_sim_tri_w6.json` and `golden_field_gps_dual.json` are
  RETIRED (frozen for archived configs and old scripts), never a base.
- **Grading.** A delta against the baseline pair and a same-exe control: the held-out consumer by
  hour plus the 16-site census; never adopt on one instrument. Development checks on 2 h arms; 6 h
  for adoption, census and baselines. Hour 1 is ignition: settled claims come from hours 2 to 6.
- **Fresh convergence only.** Fingerprinted knobs (EXL, GFC and others) never resume from a
  snapshot written without them (`network.ctu_switch_on_resume` stays off; that seam failed CTU G5).
- **Sim start.** The sim reference file carries `network.start_offset_hours` 0.504167 since 2026-11-23 (the
  author's "Yes, do it"): a copy starts at 00:31:00 (second of week 261060), past the fixture's start
  artifact (card CTU2 section 1). `rapid_arm.py make` refuses a sim network arm starting inside the first
  30 minutes (`--allow-early-sim-start` to mean it) and gives a replay arm made from a network run offset 0
  (the replay applies the offset from the products' first epoch). Every `start_offset_hours` keeps the
  half-epoch back-off (bare hours sit on a double-residue boundary).
- **Conventions shared end to end.** Never compare numbers across sim fixtures (the pre-SFR
  `simnet60_quiet_wu93_24h` numbers are superseded). Producer, consumers and sim fixture share one
  wind-up convention (accumulated, `nominal-wu93` frame): a mismatch is ambiguity-absorbed and
  invisible to σ̂₀.
- **Interim hold.** `emit_pb_hold_phase_clock` is valid only with a precise a priori clock product
  (card LAH) until the self-contained clock level lands (cards SCL, NBP). Since 2026-11-19 the
  phase-bias hold and this transfer are off in the reference files (the chain runs them off) and on
  in the frozen lineages and the BeiDou lineage.
- **Armed QC and observability** (in both goldens; verdicts in the ledger): RAIM with attribution,
  within-epoch tier and `raim_withhold_sigma0` 6.0, clock runaway check, prefit census, topology,
  RHS attribution on trip, run manifest and epoch status, postfit traces, `emit_ura`,
  `emit_clock_disc`, the CB jump test with `mw_detect`, `cold_clock_seed`, the estimable block-Baarda
  census (`block_baarda_estimable`, the one check that reports code multipath), the readmit-seed
  mirrors and the live monitor's record (`trace_live_record`: `logs/network_live.jsonl`, one line per
  epoch, which `scripts/netview/netview.py live` follows); `parallel_carry` true, with the seven identical-output stages of card PES
  (`parallel_station_normals`, `parallel_schur_columns`, `parallel_redundancy_census`, `parallel_carry_harvest`,
  `parallel_iono_traces`, `parallel_coupling_prepare`, `sbasis_values_first`).
  Response doctrine: adapt and EMIT within the detected epoch; a
  withhold is the backstop, graded as an adaptation failure unless the epoch is provably
  unrecoverable. Not armed: `prefit_fuse_sigma`. Deleted from the code on 2026-10-14 (card RKD,
  `docs/record/refound/RKD_retired_key_deletion_2026-10-14.md`): `sh_health_gate`, the old lane layer
  (`mw_wl.*`, `lane_carry.*`; lanes return only as card AB3's new build) and `emit_pb_filter*`.

**Record of the reference files as armed on 2026-12-30 (round 67):** `D:/GnssProcessorSupport/runs_r67rec`, 18 networks of six hours on 2026 days 143 to 147 and 153 to 155 and the simulator; rows `_rap_GE23_*_6` (GPS and Galileo) and `_rap_BA20_*_6` (GPS alone); products equal to `runs_r66rec`; engine `gnss_processor_m1231r67.exe` (sha256[:16] ea1d6a37c7ff61f0); numbers in its `README.md`; saved states `D:/GnssProcessorSupport/warm/d12f4f1`.

**Baseline of the reference files as armed on 2026-12-07: owed.** Its rows are run on the engine of merge round 27 (`gnss_processor_m1207r27.exe`, sha256[:16] 02326f7568382ffd) and are recorded in `D:/GnssProcessorSupport/gates/ge_port_2026-12-06/ROW.md`. Until its paragraph is written here: the two-system files before the floor of the pair test have their rows in ROW.md section 29 (standard E26, the 17 receivers started at 03:00: field first lasting hold 18.0 min and 1.52 cm settled, simulator 25.5 min and 1.90 cm with 0 wrong holds; network truth audit on the simulator 406,770 held link-epochs right, 0 wrong); the GPS-only files as armed have theirs in sections 30, 36 and 37; an arm is compared against a same-exe control of the same file. The `_arm_h` paragraph below describes the files of 2026-11-23 on the 2024 days.

**Baseline of the reference files: `_arm_h` (2026-11-23, orders 2 and 3 of that day).** Runs `D:/GnssProcessorSupport/runs_irm/_rap_arm_h_{s,f129,f130,f132,n145}_6` (6 h, 4 threads, the reference files without the CODE bias file and with the four switches of the author's "Yes, arm all four"; exe `gnss_processor_int1123k.exe`, sha256[:16] a638ca112925ed1e, the sources of `int/2026-11-23` at 4b4275d) against `_rap_nbf_h_*_6` (the same files before the four switches, exe `gnss_processor_nbf1123.exe`, sha256[:16] 4799852583448865, itself read against `_rap_a22h_*_6`); census users `_rap_arm_<doy>_<site>` (16 sites, DOY 129, 130, 132); records `D:/GnssProcessorSupport/gates/adopt_2026-11-23/ADOPTED.md`, `REPORT_nbf_step4.md`, `REPORT_nbf_day130.md`. Every run exit 0, every epoch emitted. Built-in user 3D median by hour 1 to 6: field DOY 129 WTZZ00DEU 2.28 0.09 0.03 0.01 0.01 0.01 m, DOY 130 2.04 0.11 0.02 0.04 0.04 0.04 m, DOY 132 0.60 0.05 0.03 0.03 0.02 0.01 m; sim SZZ000SIM 0.69 0.10 0.03 0.03 0.02 0.02 m (from 00:31:00). Sim truth audit: 406,385 held link-epochs right, 0 wrong; the sim identical in products and traces to `_rap_nbf_h_s_6`. Dropping the bias file (`_nbf_h` against `_a22h`): held integers equal in the cycle form on DOY 129, 132, 2026 day 145 and the sim; on DOY 130 the reference holds two wrong network integers (KOKV00USA G31 from 04:02, GAMB00PYF G08 from 03:03, one narrow-lane cycle each, to the end of the run: 587 of 289,065 held link-epochs), decided at a fraction of 0.19 and 0.20 cycle with a stated sigma of 0.110 and 0.120 where the reference with the bias file refused them for 45 to 100 minutes (open; no receiver of the 16 worse by 1 cm). Without the bias file the marks on DOY 129 fall from 1,053 to 298. The post-fit phase contradicts six more holds of these runs, which the reference with the bias file held too: DOY 129 GCGO00USA G32 (01:47 to 05:34); DOY 130 SGOC00LKA G13 (01:52 to 04:20), PARK00AUS G26 (00:26 to 03:02) and KOKV00USA G32 (01:02 to 04:06, with G21 of the same station, counted once); DOY 132 SOLO00SLB G27 (01:22 to 04:23) and SOLO00SLB E19 (03:13 to 05:59); none on the sim. They stand in `_rap_nbf_h` with the same spans and signs (card HLA addendum 3, `gates/held_link_audit/out/build_six_in_nbf.txt`), and the four switches leave the integers unchanged; open, card HLA on the unmerged branch `qc/held-link-audit-2026-11-23`, where a release on the phase's sign is being built default off. The four switches (`_arm_h` against `_nbf_h`): integers free of frames 0 different on every day, held share within 0.43 point, DOY 129's user -2.3 to -3.6 mm in hours 4 to 6 and its marks 88 against 298, the 16 receivers within 0.3 mm (median of the hours 2 to 6 change) on each day. The `_rap_n20` paragraph it replaces: `docs/onboarding/claude_md_history.md`.

**Baseline of the frozen lineages `golden_{field,sim}_rf0hv18` and of the BeiDou lineage: `_rf0hv18` (2026-11-07), the first on the AVX2 build, after the 2026-11-07 arming rule and the review builds (card RF0HV18B, sections "Arming under the 2026-11-07 rule" and 6; card AV2 section 7).** Runs `D:/GnssProcessorSupport/runs_avx2def/_rap_srn_{f6,s6,b6}` (exe `gnss_processor_srnint.exe`, sha256[:16] 64543d2d89994cae, branch `int/srn-builds`): field WTZZ00DEU 0.058 0.013 0.021 0.012 0.017 0.013 m by hour; sim SZZ000SIM 0.197 0.109 0.028 0.019 0.029 0.018 m; BeiDou lineage 0.033 0.015 0.020 0.019 0.020 0.015 m; census keys `c18a` (field, 16 sites) and `s18a` (sim). The same build on the goldens before the review keys: `_rap_rf0hv18_{field6,sim6,bds6}` (census `c18f`, `s18`), every user within 0.10 mm of the SSE2 build of those keys. An SSE2 build (`wt_build.ps1 -Arch SSE2`) reproduces the earlier pairs; the earlier pairs (`_rf0hv17`, `_rf0hv16`) and their paragraphs: `docs/onboarding/claude_md_history.md`. ⚠ Every golden arm is GPS + Galileo and 2 to 6 times slower. Constellation-blind graders pool the systems: `rapid_arm.py score` counts E5a as band 5, `ftc_step_attrib.py` R3 needs `--systems G,E`, and `census6h.py` / `simcensus6h.py` default to GPS-only bases (use `gcensus.py`, or `SIMCENSUS_BASE` = the wire's arm).

### Grading traps that still apply

- **The DD trace has one reference satellite in every chord.** `network_dd_fractional.csv`
  differences against the lexically lowest satellite seen at two or more stations; its error and
  its returns enter every chord. Grade ref-free (`scripts/simnet_dd_reref.py`,
  `simnet_amb_integer.py --ref-free`; the field, without truth, `scripts/dd_frac_reref.py` against
  its null). A grade built on one reference element reports that element's share or differences it
  away. The goldens stay on `trace_dd_fractional_ref: lowest` (manifest exception, continuity).
- **Wrapped-fraction nulls.** Subtracting a group's own circular median shrinks |residual| about
  42 % on uniform noise: quote the gap to a size-matched null. A triangle-closure null carries the
  DD structure. A truth-free wrapped grade means something only for sub-cycle errors
  (`docs/record/cards/sim-bed/DD-TRACE-REF-SAT.md`).
- **`network_ionosphere.csv`:** grade `iono_total_m` (= `x_lin + x_r`, absolute slant); `iono_m`
  is the correction `x_r` to the allocation seed.
- **An `x_lin` shift on a carried column is an exact solve no-op** (the carried RHS absorbs it): a
  mechanism whose only write is `x_lin` cannot actuate (`docs/record/cards/slip/LANE-SNAP-RUNG3.md`).
- **Seams (an add-back):** grade with a cold-consumer replay (`scripts/splice_wire.py`), never the
  seam-epoch diff alone; it cannot see an integrated, unsignalled drift.

Retired network rules (Card-4 `carry_invariant`, lanes, SH and GIM ionosphere level, pre-golden armed set, clock-datum candidates, wind-up accumulation, re-admission edge): records in `docs/onboarding/claude_md_history.md`; pre-2026-10-13 text: `git show 8326da3:CLAUDE.md`.

## File management (RINEX, products, downloads)

Input-file location goes through one class, `PathResolver` (`include/products/PathResolver.hpp`; new file types plug in there, not into the call sites), driven by the top-level config field `data_source`: `"internal"` globs the bundled `data/` tree with no network access, `"production"` delegates to `ProductResolver`, which downloads missing products from CDDIS. Both modes share one date-first layout (`<root>/<YYYY-DOY>/{products,obs/<station>}`, `static/{atx,nc}`, `cache/<YYYY-DOY>/`).

**Date selection (internal mode)**, in order: (1) the YYYYDOY embedded in `files.observation_path` / `baseline.{reference,rovers}.rinex_path` if pinned, (2) `data_download.{year, doy}`, (3) the earliest `<YYYY-DOY>/` subdir under `<root>`. **Path precedence:** explicit JSON paths always win; an empty string in `files.observation_path`, `files.navigation_path`, `baseline.reference.rinex_path` or any rover's `rinex_path` is the signal that PathResolver fills it in. Layout tree, CDDIS authentication, crx2rnx, baseline fixture presets and `.gz` cleanup: `docs/onboarding/data_files.md`.

## Known state

- **Test suite.** Debug `gnss_tests.exe`: 8,037 cases in 1,252 suites, 7,944 passed, 93 skipped, 0 failed (measured 2026-12-31 on c338d9b of `round/r67-2026-12-31`, in six shards with `scripts/unit_shards.py`; `D:/GnssProcessorSupport/gates/merge_r67/suite/summary.txt`); `gnss_simulator_selftest` 112 of 112 (the same tree); re-measure with the Debug build (`python scripts/unit_shards.py run`, six shards by default; `--shards 1` is the unsharded run). It guards structure and non-regression (new work is developed default-OFF / byte-identical), NOT end-to-end estimation accuracy: confidence for numerical changes comes from a clean build + field runs graded on datum-invariant quantities + trace inspection. Every suite name is owned by exactly one file; prefer a new file over widening one.

## Entry points worth knowing

`Application::run()` (`src/core/app/Application.cpp`) is the post-processing pipeline and its per-epoch loop is where new predict/update logic is wired; `runRealTime()` is the streaming path (`RealTimeEngine`). Post-processing-only features (e.g. smoother, `gnss_rate_s`) live in `run()` and should guard against `AppMode::RealTime`. New toggles slot into the matching `loadXxxSection_` helper of `src/core/config/GnssConfigLoad.cpp`. Dynamic state-vector keys are built and parsed only through the `make*` / `parse*` helpers of `include/filter/StateKeySchema.hpp`. The RTS smoother's position is degenerate (constant across epochs) in static PPP by construction.

### Network producer — where new code goes (anti-regrowth decision-tree)

`runNetwork` holds setup and the epoch source; one epoch is `Application::networkProcessEpoch_`, a spine of seam calls (`network/driver/ApplicationNetworkEpoch.cpp`); `NetworkRun` (`driver/Run.hpp`) owns the engines and groups, `NetworkEpoch` (`driver/Epoch.hpp`) the per-epoch values grouped by the writing stage. **Keep it thin**: new network-producer code goes in the seam matching its concern, NOT inline in the driver. Paths below are under `network/`; the full rows are in `docs/onboarding/where_new_code_goes.md` (read it before adding network code).

- **Per-epoch estimation/QC step** → the matching seam (or a new one) in its concern folder (Layout), called from the loop; graph components, spanning forests, cycle bases and integer maps → `ar/ArcGraph` only (no new union-find or tree walk elsewhere).
- **Slip-funnel producer or reader** → `slip/SlipFunnel`.
- **Inside the solve** (`networkSolveGlue`, 14 stages; order constraints in the banner of `solve/SolveGlue.hpp`) → `networkPreGatePriors` / `networkPostGatePriors`, `qc/RaimWithinEpoch`; a new way to end the epoch is a `SolveSkip` row of `kSolveSkips`, never an inline return; a stage reaches `ws`, `est_index_of` and `dd_build` only through its parameters, never through `ep`.
- **Which signal stands for a band, which arcs a (station, satellite) has** → the roster (`signalRosterModelledOr`) and `state/ArcLedger`, never a new rule; a new band-role or signal-choice site gets a `RosterN3bSite` counter first.
- **Emit/store** → `emit/SolPrep` or `EmitStore`. **Diagnostic/trace sweep** → `diag/`; trace streams and manifest writers: `diag/RunTraces`, not the driver.
- **Measure-only instrument** (an observer `void networkX(NetworkRun&, const NetworkEpoch&)` writing only its own counters, trace rows, events and manifest records) → one row of `kNetworkEpochObservers` (`driver/EpochObservers.hpp`); never a direct spine call.
- **Run-end telemetry** → the subsystem's own `networkXxxRunEnd`, one row of `kNetworkRunEndReports` (`runend/RunEnd.hpp`); a new line goes in its subsystem's report, never in `runend/Teardown.cpp`.
- **Cross-epoch state** → an entity field with a `FieldDecl` row (`state/Entities.hpp`: station, constellation, line of sight, satellite signal, satellite, arc), else a `NetworkCarryState` member with a `net::kRunFields` row; never an undeclared member, a bare function-local or an entity-keyed `NetworkCarryState` member (`python scripts/nom_n4_verify.py`). Counters and latches nothing in the solve reads → a base of `NetworkServiceCounters`; a warm-resume hand-off → `NetworkCarryState::resume`; config snapshots → `NetworkKnobs`.
- **Station parameter** (a column of every station's local block) → its identity in `common/ParamRef.hpp`, its slot in `state/StationParams`, its term in `measurement/ObservationEquation.cpp` (one equation for the producer, the consumer and the seeds), then the declared treatment and a network key with its ledger row; the recipe is `docs/onboarding/08_adding_a_network_parameter.md`. A station's rows are sparse (`StationDataRows`): never a dense matrix of rows by slots on the network.
- **Per-epoch value a later stage reads** → `NetworkEpoch`, in the writing stage's group; a per-epoch event → `EpochEvents` (`ep.events`); what survives the epoch is run state.
- **Entity-table access** → bind the table in the seam's opening block; each non-const binding has its `net::kEntityWriters` row (`python scripts/nom_epoch_lint.py`, check V12).
- **Setup step** → a builder `networkX(NetworkRun&[, kept...])` in the consuming subsystem's file, called once from `runNetwork`, never inline there (validation, sinks, consumer: `driver/ApplicationNetworkSetup`; assembly: `driver/ApplicationNetworkAssembly`; helper types a seam must name: `driver/RunTypes`, `WlRunTypes`).
- **PASS A scan step** → `passA*` in `slip/PassASlipScan`, a serial drain → `passA*Stage` in `slip/PassASlipDrains`, never in the orchestrator. **Station row or carried-prior family** (PASS B) → one row of `kStationBuildSteps` / `kStationCarrySteps` (`assembly/StationBuild.hpp`); a step never takes a writable `NetworkRun&` inside the parallel produce.
- **Harvest of a carried kind** → `networkHarvestX` in the kind's family file, called from `networkHarvestLocalCarries` (`carry/LocalCarryHarvest.hpp`).

Seam contract: a per-epoch seam is a free function `R networkX(NetworkRun& run, const NetworkEpoch& ep[, kept...][, outputs...])` that owns no state, opens with one binding per name it uses (reads through `ep`, writes through output parameters marked `// written`), never spells `ep.` below the bindings, and keeps its arming gate as its own first statement. A new or changed epoch writer is a row of `tests/network/test_network_epoch_contract.cpp`; run `python scripts/nom_epoch_lint.py` before committing a change to a seam signature or to `ApplicationNetworkEpoch.cpp`.

### Real-time engine — where new code goes (anti-regrowth decision-tree)

`src/core/realtime/RealTimeEngine.cpp` is thin ordered orchestration. **Keep it thin**: new code goes in the seam matching its concern (full text: `docs/onboarding/where_new_code_goes.md`):

- **Per-epoch admission / deferral rule** → `RealTimeEngineAdmit.cpp`: the ONLY seams that may end an epoch (`bool`, false ⇒ `processEpoch` returns false); everything downstream is unconditionally straight-line.
- **Consumer-side observability** → `RealTimeEngineSsrDiag.cpp`. **Slip detection / repair** → `RealTimeEngineSlipQc.cpp`. **Construction step** → `RealTimeEngineInit.cpp` (`seedInitialState` must follow `initProcessingComponents`). **RTCM ingest step** → `RealTimeEngineIngest.cpp` (the obs-buffering loop and ephemeris push stay in the driver on purpose).
- **Measurement-set conditioning** (drop/seed/re-gauge, pre-predict) → `RealTimeEnginePrepare.cpp`; `seedClockFromWls` and `regaugeBssd` are mutually exclusive, so a matrix that arms only one leaves the other uncertified.
- **"The producer moved its datum" reaction** → `RealTimeEngineSsrBreaks.cpp`; order is load-bearing: `reactToGenerationChange` applies the union globally and must precede the per-signal handlers.
- **Update / constraint / AR / trace step** → `RealTimeEngineEstimate.cpp`; pseudo-observation constraints belong after the update and before AR.
- **Pre-update row screen or exclusion** → `RealTimeEngineScreen.cpp` (arithmetic and counters in `realtime/InnovationScreen`); an exclusion is an event at both edges (standing invariant 7): the held-out key is re-tested every epoch, and a persistent phase row that cannot heal is re-floated.

Seam contract: a **private member function** opening with an alias preamble reconstructing the driver's local names; cross-seam per-epoch values travel in `RtEpochContext`, which owns nothing that outlives the epoch: **a value that must survive to the next epoch is a member, and putting it in the context silently cold-starts it every epoch.** Gate: `scripts/rt_seam_gate.ps1` + `scripts/rt_seam_compare.py` (4-arm same-build byte-identity A/B) and a test of its own for a reaction the arms do not drive (`docs/rt_seam_decomposition.md`).
