# HARNESS: the event harness reference (events, files, leg recipe, grader, gaps)

**STATUS**

- **id:** HARNESS
- **topic:** harness
- **status:** reference
- **summary:** Reference for the event harness: one injected fault on a warm resume, graded event minus null; BUILT and VALIDATED on the quiet sim bed, default OFF and byte-identical.
- **dates in the text:** 2026-09-10
- **knobs / posture:** `network.inject`, `network.inject.events`, `network.start_offset_hours`, `processing.max_duration_s`; seed posture `golden_sim_tri_w6` on `simnet60_quiet_wu93_24h`
- **hashes named in the text** (commit / exe / byte-cert): golden smoke `products.txt` `3BF7831B…` from the new exe and from `gnss_processor_oracle2.exe` (`98B2CB21…`)
- **run dirs named in the text:** `runs/evseed_quiet6h`, `runs/evleg_slip10`, `runs/evleg_null`, `runs/simnet60_quiet_wu93_24h`, `runs/evleg_<name>`, `runs/evleg_seam`
- **source:** `docs/record/archive/SPEC_event_harness.md` preamble and sections 1 to 8 (with 2.1, 2.2, 6b)

**Outcome.** A standing reference: the harness, its event kinds (six on 2026-09-10; `oracle_pin` added 2026-09-11, [ORACLE PIN](../../record/cards/harness/ORACLE-PIN-stub.md)), files, recipe, grader and gaps. The 2026-09-10 validation set the method: a null leg's seam transient reaches 20.5 m on the phase-bias wire, so every leg is graded against a null from the same snapshot. On that footing a detected 10-cycle slip leaves about 0.04 cyc, an unnecessary `arc_erase` a persistent 0.45-cycle floor, and a cold anchor handover 50× the continuous one on the wire. Section 6b's `require` defect was fixed in [Cards A+B](../../record/cards/harness/CARD-AB-require-and-rx-clock-step.md); seed rules are in [harness seeds](../harness/HARNESS-SEEDS.md).

> Results are appended TO THIS FILE, below the verbatim text. The archived monolith is frozen; never append there.

---
<!-- BEGIN VERBATIM: SPEC_event_harness.md -->
# SPEC — the EVENT HARNESS (producer-side fault injection on a warm resume)

**Status: BUILT and VALIDATED on the sim quiet bed, 2026-09-10.** Default OFF and
structurally byte-identical (§7). Directive that motivated it: *"run the network to
convergence once, then inject one simulated event and continue a few epochs to study
the effects — minutes, not day-long runs."*

---

## 1. What it is

Grading a mechanism on this project has meant running the network for hours and
waiting for nature to supply an event. The turnaround for one question is a day, and
the answer is a mixture of the event, its neighbours, and the run's own ignition.

The harness inverts that:

1. **Converge ONCE** into a state snapshot (`scripts/event_leg.py write-seed`). One
   6 h run on the sim bed; snapshots every 60 emitted epochs.
2. **Resume for a few tens of epochs** with exactly ONE scripted fault armed
   (`network.inject`), and again with none (the NULL leg).
3. **Difference the two** (`scripts/event_grade.py`). Both legs resume from the same
   snapshot with the same config except `network.inject`, so the warm-resume seam
   transient, the bed and the posture are common and cancel.

Cost: **~2 min per leg** (61 epochs at 60 stations), against a 6 h seed you pay once.

It is **not** a solution producer. An armed leg's products are a harness fixture; the
loader and the run-start banner both say so in as many words.

## 2. The six injectable events

`network.inject.events` is a JSON array; `enable` defaults to true when the array is
non-empty. `tow` is GPS seconds-of-week at which the event starts (the run's week is
implied; a leg never spans a rollover), matched with a ±0.25 s half-epoch guard.

| kind | fields | what it does |
|---|---|---|
| `slip` | `station, sat, signal, tow, delta_cycles, flag_lli` | adds `delta_cycles` to that station's phase observable of (sat, signal), **from `tow` onward** — a STEP, not a ramp. `flag_lli` raises LLI bit 0x1 on the onset epoch only. |
| `outage` | `station, sat, tow, duration_s` | drops every observation of (station, sat) for `[tow, tow+duration_s)`. The return is a natural re-admission. |
| `anchor_handover` | `sat, signal ("all"\|code), tow, mode ("cold"\|"continuous")` | excludes the incumbent phase-anchor station from candidacy for that family for ONE epoch, forcing a successor. `cold` additionally refuses the continuous-handover branch, so the family takes the re-realize + re-reference path. |
| `arc_erase` | `station, sat, tow` [, `mode`, `signal`] | runs the T4 attribution refloat for that (station, sat) — appended to `bad_arcs` so it executes **the same code** a real attribution does (carry erase, iono-carry erase, pending-reseed, C3c queue).  The optional DIAGNOSTIC `mode` (§9.3) subtracts ONE of those actions, or (`free_epoch`) routes the event to a detector refloat instead; the optional `signal` is a `;`-separated BAND SCOPE.  Defaults (`"erase"`, every signal) are the production path. |
| `sat_clock_step` | `sat, tow, step_m` | adds `step_m` to the a-priori satellite clock used by every station, from `tow` on. |
| `rx_clock_step` | `station, tow, step_m` | adds `step_m` to the receiver clock of ONE station — i.e. to **every** code and phase observable of **every** satellite there, from `tow` on.  The exact dual of `sat_clock_step`; a `sat` or `signal` field is REFUSED by the loader because neither scopes it. |

### 2.1 Where the injection acts, and why it is one site

Four of the six kinds are corruptions of the producer's INPUT. They are applied to a per-epoch
mutable copy of the `SyncedEpoch` at the very top of the epoch body
(`ApplicationNetwork.cpp`, immediately after the `start_offset_hours` gate) — before
`networkFastClockTick`, before `computeModels`, before every T0 detector, before
`networkComputeRawObservables`, before assembly.

That one site is sufficient because **both downstream representations are derived
from it**. `PppModel::computeModels` builds

* `PppObservation::observed` — phase in **metres** (`observed_value *= wavelength`),
  what `MeasurementModel` turns into design rows; and
* `PppObservation::raw_observed` — phase in **cycles**, what MW / GF / IF-TD read

from the same `RinexObservation::measurements` entry, which is in **cycles**. So a
single scalar write on the `RinexObservation` moves the slip detectors and the design
matrix together and consistently. Injecting into `modeled` instead would need a dual
write with a wavelength lookup, at a site inside an OpenMP region, plus a second site
for the legacy pivot — and would still miss the fast-clock tier, which reads
`se.by_station` directly.

`sat_clock_step` and `rx_clock_step` are applied at the same site and this is
**exact, not an approximation**. The uncombined residual is
`y = L̃ − (ρ + c·δt_r − c·δtˢ + …)`, so adding `step_m` metres to every code
observable and `step_m/λ` cycles to every phase observable

* **of one satellite at every station is** `+step_m` on the a-priori satellite
  clock `c·δtˢ` (`sat_clock_step`), and
* **of every satellite at one station is** `+step_m` on that station's receiver
  clock `c·δt_r` (`rx_clock_step`) —

the same scalar write swept over the other index of the same residual, which is
the whole duality between the two (they share one helper, `addRangeStep`, so they
cannot drift apart). Doing it here keeps the injector out of `ModelGeometry`,
which has no access to the run context.

The two decision-side kinds are staged as one-epoch directives in
`NetworkRunContext::inject` and consumed by the seam that owns the decision:
`anchor_handover` → `networkElectPhaseAnchors` (a candidacy **ban**, so the successor
is still chosen by the production rules — the harness forces the EVENT, never the
outcome); `arc_erase` → the T4 block in `networkPostFitRaim`.

### 2.2 Never-fired is a HARD error

Verbatim the simulator's scripted-slip rule (`ScriptedSlips::unfinished`,
`src/sim/main.cpp`): an armed event that never fired fails the run at run-end, by
name, with the three things to check (roster, obs code, epoch window). A harness whose
fixture silently did not exist is worse than one that refuses to finish — the leg
would otherwise be graded as a null and reported as "the event had no effect".

## 3. Files

| file | role |
|---|---|
| `include/filter/NetworkInject.hpp`, `src/core/filter/NetworkInject.cpp` | the seam: schedule, per-epoch application, staged directives, run-end clause |
| `include/config/GnssConfigTypes.hpp` | `NetworkInjectEvent`, `NetworkInjectConfig` |
| `src/core/config/GnssConfigLoadNetwork.cpp` | `loadNetworkInject_` (strict: per-index errors, 4096-event paste-accident cap — raised from 64 for the §12 dose schedules, per-kind required fields) |
| `include/app/NetworkRunContext.hpp` | `NetworkInjectState inject` |
| `src/core/app/ApplicationNetwork.cpp` | arm + the per-epoch seam + the anchor-handover readback |
| `src/core/filter/NetworkPhaseDatum.{hpp,cpp}` | the anchor candidacy ban + forced-cold branch |
| `src/core/filter/NetworkRaim.cpp` | the injected T4 erase |
| `src/core/filter/NetworkTeardown.cpp` | run-end clause + the never-fired exit code |
| `src/core/logging/NetworkRunTraces.cpp` | manifest keys (armed-only) |
| `scripts/event_leg.py` | `write-seed` / `make-leg` / `null` / `rerun` |
| `scripts/event_grade.py` | the event-minus-null grader |
| `include/slip/NetworkSlipQc.hpp`, `src/core/slip/NetworkSlipQc.cpp` | §9: `networkSlipDrainInjectedFree` — the injected `free_epoch` response (a PASS-A drain, beside the real detectors) |
| `src/core/app/ApplicationNetworkAssembly.cpp` | §9: the drain's call site (after the slip drains, before the PASS-B leveling inject) |
| `scripts/ev_study1_legs.py`, `scripts/ev_study1_table.py` | §9: the Study-1 leg matrix + summary table |
| `scripts/ev_launch.ps1` | detached launcher (per-run cwd, always writes `exitcode.txt`) |
| `tests/test_network_inject.cpp` | 28 cases: parse contract + epoch semantics (5 of them `rx_clock_step`) |
| `tests/test_warm_resume_require.cpp` | 6 cases: the HB-1 `state_snapshot_require` policy (§11.1) |
| `scripts/event_frame_grade.py` | the station-FRAME grader; `--step-m` adds the absorption / residual channel |
| `scripts/ev_dose_legs.py` | §12: slip-DOSE schedules (campaign statistics, Poisson or fixed count; `--from-leg` + `--stations` / `--thin` carve identical-event subsets; `--extra` attribution twins) |
| `scripts/event_dose_grade.py` | §12: the multi-event grader — folds EVERY injected slip into the event leg's truth, station-frame trajectories for dosed stations and the bystander pool, per-slip residual table, coverage block, (tier, event, action) census |
| `scripts/ev_slip_census.py` | §13.1: detector-coverage census over a dose leg's injected slips — what caught each one (tier / pair / lag), by band, flag and elevation; the inert-injection filter (no raw row ⇒ outside the solved set) |
| `scripts/ev_mw_detect_census.py` | §13.4: census of the MW detector's own decision lines (`logging.enable_mw_slip_detector`; reads the rotated `mw_slip_detector.N.log` too) — lane, arc age, evidence ratio, integer known / rounding residual; prices candidate refloat gates against the false-alarm population |

## 4. The leg recipe

```powershell
# ONE seed (6 h, ~40 min at 60 stations; snapshots at emitted epochs 1, 61, 121, ...)
python scripts\event_leg.py write-seed --name quiet6h --hours 6
pwsh scripts\ev_launch.ps1 -Exe <release exe> -Config runs\evseed_quiet6h\seed.json `
                           -RunDir runs\evseed_quiet6h        # detached; poll exitcode.txt

# the NULL control (every event leg is graded against this)
python scripts\event_leg.py null --seed-run runs/evseed_quiet6h --snapshot-ep 721 `
       --epochs 60 --name null --run

# one event, at +10 epochs (past the ~5-epoch resume transient)
python scripts\event_leg.py make-leg --seed-run runs/evseed_quiet6h --snapshot-ep 721 `
       --epochs 60 --name slip10 --at-ep 10 --run `
       --event '{"kind":"slip","station":"S12000SIM","sat":"G05","signal":"L1C","delta_cycles":10}'

python scripts\event_grade.py runs/evleg_slip10 --null runs/evleg_null `
       --fixture C:/GnssProcessor/runs/simnet60_quiet_wu93_24h
```

`make-leg` copies the chosen `.epNNNN` snapshot to `runs/evleg_<name>/seed.txt` (never
the seed's live file — a killed leg must not be able to destroy the state it resumed
from), derives `network.start_offset_hours` from the snapshot's `M` line with the
half-epoch back-off `(week·604800 + tow − 1399161600 + 15)/3600`, sets
`processing.max_duration_s = 30·(epochs+1)` (anchored on the first PROCESSED epoch —
the offset gate returns before the duration gate is reached), and arms the leg-E
warm-restart posture: `state_snapshot_require`, `resume_frame_restore`,
`resume_coupling_restore` on a writer that captured frame + coupling (QK/QP).

⚠ **A leg is not re-runnable in place** — it overwrites its own `seed.txt` at its
first emitted epoch (§6b). Use `python scripts/event_leg.py rerun <legdir>`, which
re-seeds from the pristine `.epNNNN` first.

`--at-ep` counts from the leg's FIRST processed epoch, so the default 10 puts the
event past the ~5-epoch resume transient that `SPEC_synthetic_minimum_network` §18.14
tells you to discard.

## 5. Reading the grader

Rows are epochs relative to t0. Columns: `lvl` (the injected arc's chord-median DD
level error in cycles, with the injected delta folded into the truth so a perfect
response reads ~0), `zwd` (station ZWD error vs `truth_tropo.csv`), `clk_d`/`pb_d`
(the emitted satellite clock and phase bias **minus the null leg's** — the wire
signature), `cons` (consumer 3D error and `ar_gate`), and `qc` (tier/event rows from
`network_events.csv` on that (station, sat)). `_d` columns are event − null.

⚠ **`lvl` inherits the DD trace's single reference satellite** (`SPEC_amb_iono` §6.12):
its own between-station error is in every chord. Read the DIFF column, which cancels
it wherever the two legs share the reference — they do, except where the event itself
moves the reference.

## 6. Validation, 2026-09-10

Seed `runs/evseed_quiet6h`: `golden_sim_tri_w6` on `simnet60_quiet_wu93_24h`, 60
stations + 1 held-out consumer (SZZ000SIM), GPS+Galileo triple, 6 h = 721 epochs,
**1540 s wall**, exit 0. Snapshots at emitted epochs 1, 61, …, 665.

Every leg below: 61 epochs from `state_snapshot.txt.ep0665` (tow 279150), event at
+10, graded against `runs/evleg_null`. **Wall time 148–151 s per leg** (four legs
concurrently; 105 s alone). Target arc `S21000SIM / G10 / L1C` — a mature arc, not
the clock-datum station (S30000SIM), not the consumer, and G10 is not the DD trace's
reference satellite (G01 / E02).

### (1) The seam transient — and why grading is event-minus-null

`runs/evleg_seam` (a NULL leg from ep0061) against the continuous seed run over the
same 60 epochs, `event_grade.py --seam-ref`:

| leg epoch | max abs dC (m) | rms dC | max abs dP (m) | rms dP |
|---|---|---|---|---|
| +0 | 0.1323 | 0.0224 | 0.1231 | 0.0329 |
| +9 | 0.1420 | 0.0255 | 0.3303 | 0.1330 |
| +18 | 0.1437 | 0.0263 | 0.4727 | 0.1864 |
| +19 | 0.1435 | 0.0263 | **10.587** | 0.869 |
| +59 | 0.1440 | 0.0298 | **20.521** | 2.361 |

**The raw wire NEVER settles below 1 cm on either channel.** The clock channel is
flat (max 0.13 -> 0.14 m, rms 0.022 -> 0.030 m over 60 epochs — it does not decay,
it does not grow); the phase-bias channel drifts to ~0.5 m and then takes two
discrete re-realization steps (+19 and later) to 20.5 m max / 2.4 m rms.

Those P steps are a **frame** difference, not an error — standing invariant #5's
exact warning about grading raw wire steps. The consequence for the harness is the
design decision it validates: **every event leg is graded against a NULL leg resumed
from the same snapshot, never against the continuous run.** Both legs carry this
transient identically and the `_d` columns cancel it. The measured event signatures
below are 0.0001–0.5 m on channels whose seam transient is 0.14–20 m; without the
null they would be unreadable.

### (2) `slip`, 10 cycles on S21000SIM/G10/L1C

* **Detected at +0** — the same epoch, zero latency — by `T1_if_slip/if_slip`,
  statistic **4.876 against gate 0.612 (8.0x)**, action `refloat` on `L1C;L2W`. The
  NULL leg has no event on that station in the window, so the row is entirely the
  injected slip's.
* Arc level error (event - null), mean abs by band:
  **+1..+5 0.029 cyc, +6..+10 0.043, +11..+20 0.048, +21..+30 0.048, +31..+45 0.040.**
  A 10-cycle step leaves a **~0.04 cycle** residual from the first epoch after the
  response, flat thereafter. The response is correct.
* Station ZWD error (event - null) peaks **+1.4 mm** at +38; wire C step **+0.4 mm**,
  P(L1C) **+0.1 mm**; consumer 3D (event - null) **-0.001 m**.

### (3) `arc_erase` on the SAME arc — the re-level treadmill, priced

A T4 erase injected on a **healthy** arc, executing the production attribution path
(`refloated 3 carried chord(s)`, sigma0 = 1.000, event row `T4_attrib/attrib_arc`):

| band | mean abs level error, event - null (cyc) | slip leg, same bands |
|---|---|---|
| +1..+5 | **1.194** | 0.029 |
| +6..+10 | **1.314** | 0.043 |
| +11..+20 | **0.508** | 0.048 |
| +21..+30 | **0.452** | 0.048 |
| +31..+45 | **0.454** | 0.040 |

Peak **-1.905 cyc at +2**; it decays to a **persistent ~0.45 cycle floor by +14 and
stays there for the remaining 31 epochs**. Station ZWD error peaks **+3.8 mm** at +31
(2.7x the slip leg's). Wire C **+0.7 mm**, P(L1C) **+0.2 mm**; consumer -0.001 m.

**One unnecessary erase costs ~11x the residual level error of a correctly handled
real 10-cycle slip, and it does not go away.** That is the re-level treadmill
(standing invariant #1's re-coupling edge, `SPEC_slip_relevel_walk`) isolated to a
single event and measured in 148 s, on a bed with no slip at all.

### (4) `anchor_handover` on G10 — cold vs continuous, 50x

Both modes retired the same incumbent and elected the same successor, so the only
variable is the branch:

```
INJECT,anchor_handover,G10,,3.000000,,injected,mode=cold;families=3;forced_cold=3;
       retired=S29000SIM|S29000SIM|S29000SIM;elected=S06000SIM|S06000SIM|S06000SIM
INJECT,anchor_handover,G10,,3.000000,,injected,mode=continuous;families=3;forced_cold=0;
       retired=S29000SIM|S29000SIM|S29000SIM;elected=S06000SIM|S06000SIM|S06000SIM
```

| | wire P(L1C) step (event - null) | consumer 3D (event - null) |
|---|---|---|
| **cold** | **+20.079 m at +0** | **-0.546 m at +45** (still growing) |
| **continuous** | **+0.403 m at +45** (0.001 m at +0) | +0.084 m at +1, ~0 after |

**50x on the wire, and the consumer difference is the point**: the cold re-realization
is a metre-class consumer error that has not recovered 45 epochs later, while the
continuous handover is a centimetre-class one-epoch blip. This reproduces the
single-pivot PB gauge defect and the value of the two-edge continuous handover as a
controlled A/B, in 300 s of wall clock.

### (5) `outage`, 20 epochs on S21000SIM/G10

Ledger exact: `outage_begin;dropped=1` at t0, `released;epochs_dropped=20` at +20 —
the window is exactly the 600 s asked for. Effects:

* **The leveling-carry retirement census moves by exactly +3** (264 -> 267 permanent
  amb-carry prunings) — the three signals L1C/L2W/L5Q of that arc, pruned on the
  120 s gap rule.
* **`READMIT continuity` reports 0 re-admissions**, correctly: `readmit_seed_horizon_s`
  tracks satellites departing the NETWORK, and G10 stayed visible at 59 other stations.
* **`network_events.csv` carries NOTHING for that arc at either edge** — no detector
  row at the drop, no row at the return. The decoupling edge is counted only in a
  run-end census and the re-coupling edge is a fresh birth with no re-validation.
  That is standing invariant #7's named failure mode, on a per-station arc gap.
* Station ZWD error peaks **+4.4 mm** at +31; wire C **+1.1 mm**, P(L1C) **+0.5 mm**;
  consumer 3D **+0.005 m** at +37; arc level error back under 0.5 cyc from +27.

### (6) `sat_clock_step`, +0.5 m on G10

The emitted clock absorbs the step **within one epoch and essentially in full**:

```
ep      -1      +0      +1      +2      +5     +10     +15
dC(m) 0.0000 -0.5006 -0.5009 -0.4993 -0.5009 -0.5021 -0.5022
```

i.e. **100.4 %** of the injected 0.5 m, settling at -0.5022 m; P(L1C) moves **-0.6 mm**
— the step lands where it physically belongs and nowhere else. The clock temporal
anchor both detected and signalled it:

```
CLK_ANCHOR,cta_decouple,G10,,11.080647,6.000000,refloat,reason=nis;e=-0.2188;...
CLK_ANCHOR,cta_disc_landed,G10,,,,disc_bump,clock_anchor_decoupled
CLK_ANCHOR,cta_recouple,G10,,0.004518,6.000000,reengage,in_band=4;reseed_var=1.511e-05
```

NIS **11.08 against gate 6.0** at +0, a discontinuity bump raised for the consumer,
and re-coupling at **+4 epochs** after 4 in-band epochs — both edges instrumented.
Consumer 3D (event - null) -0.029 m at +0.

### Byte-identity and the suite

* **Golden 61-epoch smoke, same build config, products.txt SHA256**
  `3BF7831B29916C7A1E20434AC91F2ADFEB74EB06974560DF6E050FC43AC3F357` from BOTH the
  new exe and the main-HEAD `gnss_processor_oracle2.exe`
  (`98B2CB21D1BB7EF76652D3D2AC099D5EAB6F1AECEDB43D6104358887CCC500CA`). Identical.
* **Debug suite: 1713 cases / 241 suites, 1696 passed, 0 failed, 17 skipped**
  (16 of those are fixture-gated — `data/` is not bootstrapped in this worktree).
  23 of the cases are this card's.

## 6b. A defect the harness found on its first day — FIXED, §11.1

**As reported (2026-09-10):** *"`state_snapshot_require: true` does NOT hard-fail on
the non-positive-age refusal ... it warns, falls through to a COLD START, and the run
then died `0xC0000409` 25.8 s later."*

**As diagnosed in source (§11.1): half right, and the half that was wrong changed the
fix.** The branch *was* wired to `hb1` and the run *was* refused. What was broken is
that the refusal was **unreadable and uncontrolled**: the `COLD START` warning fired
first and unconditionally, so the log's last word claimed a cold start; then `hb1`
threw a `std::runtime_error` that **nothing catches** — `main()` has no handler and
`Application::run()` did not wrap `runNetwork()` — so MSVC's `std::terminate` →
`abort()` fast-failed with `0xC0000409` **and the exception text, which held the
reason, was printed nowhere.** The 25.8 s is the 60-station RINEX load; the refusal
fired exactly where it should, before the first epoch.

Fixed on branch `worktree-rxstep`: one refusal policy
(`NetworkStateSnapshotIO::warmResumeRefusalMessage`) for all six branches, the
COLD-START warnings suppressed under `require`, and the throw caught at the
`runNetwork()` call site so the run ends with **one clear error line naming the
reason and the remedy, and exit code 1**. Reproduced end to end and verified (§11.6).

**The cause of the trap is unchanged and still worth knowing:** a leg writes its own
snapshot at its first emitted epoch — `state_snapshot_interval_s` does not suppress
that write — so after one run `seed.txt` holds the leg's own second epoch and the
relaunch resumes to an epoch the snapshot already contains. **`python
scripts/event_leg.py rerun <legdir>`** restores the pristine snapshot from
`leg_meta.json` first; never invoke the exe on an existing `leg.json` directly. The
refusal is now a clean, self-describing exit rather than a crash, but it is still a
refusal.

## 7. Byte-identity

`network.inject` absent (or `enable` false, or an empty `events` array) leaves
`NetworkInjectState::armed` false. `networkInjectEpoch` then returns a reference to
the caller's own `SyncedEpoch` — **no copy is taken at all** — the anchor election and
the RAIM seam see a null/empty directive, and the manifest keys are emitted only when
armed (the `mdb` / `adm_screen` precedent, because the decomposition golden hashes
that file).

## 8. Known gaps — what is NOT injectable

* **Only the six kinds above.** Notably absent: multipath, a station-wide outage, an
  ephemeris/orbit error, a troposphere step, an antenna change, and a *partial*
  signal degradation (the harness drops or shifts, it does not deweight).  (A
  receiver clock jump was on this list until §11.2 added `rx_clock_step`.)
* **`arc_erase` mode / band scope are HARNESS-ONLY.**  They gate what the
  INJECTED erase does; a real attribution takes the production path on every
  mode, and an unarmed run reaches none of it (§9.3).  Two of the four modes
  (`erase_keep_iono`, `erase_no_funnel`) are structurally inert on the sim
  golden's posture and byte-identical to `erase` there — see §9.4.
* **`arc_erase` rides the RAIM seam and its attribution pass.** Three conditions
  must hold: the seam runs (`raim_on && (carry_warm || raim_ci_on)`), the attribution
  cell pass runs (`need_attrib = raim_attribution || trace_flag_rates`), and the cell
  pool is non-empty. The goldens satisfy all three. Where one is closed the event
  cannot fire — and, correctly, the run then fails at run-end rather than reporting a
  null. Both decision-side kinds RE-STAGE their directive every epoch until the owning
  seam actually acts, so the event fires at the first epoch at or after `tow` where
  that seam runs; the event row records the epoch it really landed on.
* **`anchor_handover` is a one-epoch ban.** The retired incumbent is eligible again
  the next epoch; whether it is re-elected is the sticky rule's business, not the
  harness's. There is no "retire for N epochs" form.
* **`sat_clock_step` is a step, not a drift.** A rate would need a second field and a
  per-epoch accumulation; the algebra is the same.
* **The injector is outside the warm-resume fingerprint and the snapshot** — by
  design (two legs off one snapshot must differ ONLY in their schedule). The
  consequence is that a leg that itself writes a snapshot passes NO record of its
  corruption downstream. Do not chain legs.
* **Slip repair is not modelled.** A `slip` shifts the observable forever; the
  producer's response is what is being measured. There is no "the receiver
  re-acquires cleanly at +N" form.


---

## 2026-10-24: the scenario kinds and the standing matrix (card SMX)

Card [SMX](../../refound/SMX_scenario_matrix_2026-10-24.md) added three shapes to the injector, default off and byte-identical when `network.inject` is absent (the 2 h sim and field goldens hash-equal against main `7bdcebc`):

| kind | fields | acts on |
|---|---|---|
| `outage` (new scopes) | `signal` ";"-list of phase codes; `sat` "all"; optional `delta_cycles` and `flag_lli` at the return | the listed signals with the code, Doppler and strength of their band and attribute (the satellite's other signals track); every satellite of the station; the returned phase from the end of the window |
| `sat_health` | `sat`, `duration_s` (0: to the run end) | the run's broadcast health series (read by `network.sat_health` "pivot" and `network.pivot_election`); under "exclude" the satellite's observations at every station; unread (and said so) on a posture with no reader |
| `station_step` | `station`, `east_m`, `north_m`, `up_m`, `duration_s` (0: permanent) | the station's held coordinate (the observations unchanged, so +d is the antenna moving by -d), restored to the bit at the closing edge |

Each is an event at both edges: an `INJECT` row with action `injected` at onset and `released` at the closing edge, and a run-end clause (`scenario edges: ...`). Two items of section 8 are closed by it: a station-wide outage is now injectable, and a re-acquisition after an outage can carry its new integer and LLI.

`scripts/event_leg.py` now defaults to `config/golden/golden_sim_refound.json` (sim seeds add `--extra '{"network":{"start_offset_hours":0.504167}}'`, or keep a base that sets it), writes under `--runs-root` or `RAPID_RUNS_ROOT`, takes a list of events or `@file` for `--event`, and arms `resume_rxcb_lin_restore` only where `rx_code_bias_datum` is off.

**The standing matrix.** `scripts/scenario_matrix.py seed|make|run|grade|report` runs the frozen rows of `scripts/smx/matrix.json` (one event per row on a converged seed, event minus a matched null, bars frozen before the run) on each clock-level posture, for any Release exe, and writes one table per exe to `D:/GnssProcessorSupport/gates/smx/<label>/report.md`; `report --control <label2>` compares two labels made with the same exe and must read IDENTICAL. The recipe and the bars are in the card, sections 5 and 6.

---

## 2026-12-17: whole-station shapes (a code step at every satellite, the noise kind)

Two shapes for the station-fault desk study (`D:/GnssProcessorSupport/gates/station_faults_2026-12-17/STATION_FAULT_SPEC.md`, section 3.3), default off and byte-identical when `network.inject` is absent. A schedule that loaded before loads to the same events and acts the same: `code_step` with one satellite and a positive duration is unchanged, and its onset row keeps its text.

| kind | fields | acts on |
|---|---|---|
| `code_step` (wider scope) | `sat` "all" or a constellation's letter ("G") besides one satellite; optional `signal`, one code observable ("C1C"); `duration_s` 0 holds the step to the run end (a negative one is refused) | `step_m` metres on the code observables in scope at the station, the phase, Doppler and strength untouched: a receiver code bias step on one signal at every satellite, or, on every code signal, a receiver clock step seen by the code alone |
| `noise` | `station`; `sat` as above (empty is "all"); optional `signal`, one code or phase observable; `code_sigma_m`, `phase_sigma_m` (metres, at least one positive); `duration_s` (0: to the run end) | white Gaussian noise drawn afresh at every epoch on each code and phase observable in scope (the phase as cycles of its wavelength), the same sigma at every elevation; the producer's weights do not know of it |

The noise draw (`networkInjectNoiseDraw`, `include/network/carry/Inject.hpp`) is a function of the event's index, the station, the satellite, the observable and the epoch to the millisecond: FNV-1a and splitmix64 on the key, Box-Muller on two 53-bit uniforms, written out so that it does not depend on the standard library's normal distribution. A rerun draws the same values; two observables, two epochs or two events draw independently. The run end adds one line when a noise event is scheduled (`noise: N observable(s) moved by a draw over the run`); a noise event with a positive duration has a `released` row like the other windowed kinds.

Unit cases: `tests/network/test_network_inject_station_faults.cpp` (suites `NetworkInjectStationFaultsConfig`, `NetworkInjectStationFaultsRejects`, `NetworkInjectStationFaults`); the line-of-sight case of `GrossLosEmitEdgesInject` now reads a duration of 0 as the run end and refuses a negative one. Ledger rows: `network.inject.events[].code_sigma_m` and `phase_sigma_m`.

---

## 2026-12-18: an antenna that moves (the antenna_move kind)

Ordered by the managing session on 2026-12-18 for the station verdict's return (card [SVD](../raim-qc/SVD-STATION-VERDICT.md)) and for the station position prior; plan and forecast `D:/GnssProcessorSupport/gates/station_verdict_build2/ANTENNA_MOVE_PLAN.md`. Default off and byte-identical when `network.inject` is absent.

| kind | fields | acts on |
|---|---|---|
| `antenna_move` | `station`; `mode` `step` (the default: `east_m`, `north_m`, `up_m` from `tow`), `ramp` (that vector reached linearly at `tow` + `ramp_s`, held after) or `table` (rows [seconds after `tow`, east_m, north_m, up_m]: nothing before the first row, linear between rows, two rows at one second a jump, the last row held); `duration_s` (0: to the run end; positive: the antenna put back) | every code observable of the station by the range change dr to its satellite and every phase observable by dr cycles of its wavelength, dr = \|p - (r + d)\| - \|p - r\| exactly: p the satellite at the transmission time in the Earth-fixed frame of the reception, from the station's own model geometry (the producer's orbit source); r the station's coordinate as found at arm time; d the displacement in its local East, North, Up. The Doppler is untouched |

**What a test measures with each kind.**

| | `station_step` | `antenna_move` |
|---|---|---|
| what moves | the held coordinate (the model) | the observations (the antenna) |
| the network's mismatch for a step d | the antenna at -d from the held coordinate | the antenna at +d from the held coordinate: for a step, the mismatch of a `station_step` of -d, to the first order exactly |
| readers of the data alone (the time-differenced slip detectors, a station-user of the verdict's return, the position prior) | a still antenna: nothing happens | the antenna moving: a step is a jump of the geometry in the time-differenced phase, a ramp a drift |
| a station-user of the verdict's return | learns truth minus the held coordinate; an adoption returns the station to truth | learns the moved antenna; an adoption moves the held coordinate to it |
| truth for grading | the configured coordinate | the configured coordinate plus d(t) |
| a motion during a proof, a drift the prior must follow | cannot be made (the data never move) | made |

So `station_step` tests the response to a wrong model with the data still (a wrong coordinate, a planted offset); `antenna_move` tests the response to a station that moves (an earthquake as the station's own data record it, a drift), and it is the only kind with which a reader of one station's data can see the move.

Edges and counters: an `INJECT` row `antenna_move_onset` at the first epoch that moves an observable (the mode, the displacement then, the observables moved), a `released` row `antenna_return` at a positive duration's end, the run-end line (observables moved over the run, the largest range change, records of a moved station without a satellite position, antennas put back) and the never-fired error (a station off the roster, or without a model, cannot fire). Two events at one station add. A satellite without a position at the epoch is left unshifted and counted; the geometry stage has no position for it either.

Unit cases: `tests/network/test_network_inject_antenna_move.cpp` (suites `NetworkInjectAntennaMoveConfig`, `NetworkInjectAntennaMoveRejects`, `NetworkInjectAntennaMoveDisplacement`, `NetworkInjectAntennaMoveRange`, `NetworkInjectAntennaMove`). Ledger rows: `network.inject.events[].ramp_s` and `network.inject.events[].table`; the row of `mode` names the kind's three modes. The proofs (the earthquake in the data, a drift during the return's proof) are on card SVD.

### 2026-12-18 02:15: the kind's first proofs (card SVD, section 10)

On engine m1218amv (commit 71375e3): an earthquake written as an `antenna_move` table at S48 (the negative of the held-coordinate earthquake e7) gives the station verdict the same out edge (02:06:00) and an adoption within 0.2 cm of e7's, one minute later; the 22 user rows equal e7's within 0.01 cm. What only the data-side kind shows: the time-differenced phase test at S48 reads deviations of 4.7 to 33.4 cm at the seven shaking epochs (one line of sight flagged at the 23 cm step; e7 under 1.6 cm, none) and its own scale widens with them (the median bar 10.7 cm before, 39.3 cm just after). A ramp and a continuing drift (`mode` ramp) make the return land 1.6 to 1.9 cm short of the antenna, and a station still drifting after its return holds wrong integers from a 6 cm gap on without being named. With no `antenna_move` scheduled, six runs equal the engine before the kind (m1217sv2) in every file but three timing files and every log line, `station_step` among them.

## 2026-12-22: an epoch without a stored solution (the withhold kind)

Built for card [WEP](../network-vehicle/WEP-WITHHELD-EPOCHS.md). No run of the record holds an epoch that ends between the election and the stash, so nothing could show what such an epoch loses. Default off and byte-identical when `network.inject` is absent.

| kind | fields | acts on |
|---|---|---|
| `withhold` | `tow`; `duration_s` (every epoch of the window; 0: the one epoch at `tow`); `mode`, the exit by its disposition in `network_epoch_status.csv`: `datum_failed`, `gate_withheld`, `solve_failed`, `we_restore_failed` or `sigma0_withheld` | the solve (`networkSolveGlue`): behind the stage that owns the exit, the epoch ends through that exit's row of `kSolveSkips` |

The stages before the exit have run and written what they write; the harvest, the stash, the emission and the roster's audit do not run. The exits differ in what has run: at `gate_withheld` the anchored clocks are not folded yet, at `sigma0_withheld` the solve and the within-epoch adaptation have run. The counters of the stage itself (the rank gate's withholds) do not move: the stage passed.

Edges and counters: an `INJECT` row `withhold` at the first epoch, a `released` row `withhold_end` at a positive duration's end, the disposition in `network_epoch_status.csv` at every epoch, a run-end line with the count. An event that never comes to its exit fails the run end like every other.

Unit cases: `tests/network/test_network_inject_scenarios.cpp`.

## Dated note, 2026-12-27: counts of wrong integers made with the simulator's graders

`simnet_amb_integer.py`, `simnet_dd_reref.py`, `simnet_drift_age.py`, `simnet_t4_census.py`, `event_grade.py`, `event_frame_grade.py` and `event_dose_grade.py` left out the whole turns of wind-up at an arc's start until this day. On simulator runs that accumulate the wind-up (the golden files since 2026-10-01, card WUP) they called right integers wrong: on the record's row of 2026-12-23, 27.9 % of the double differences between fixed links on Galileo and 13.6 % on GPS, where none is wrong. Absolute shares of wrong or off integers from such runs before this date are too high. Comparisons of two runs with the same arcs carry the same error on both sides. The engine's own truth audit was not affected. Mended in `scripts/simnet_windup_turns.py`.

## 2026-12-29: a wrong reading of the field over a stop (the field_misread kind)

For the judge of card [SNP](../network-vehicle/SNP-STATIONS-NEW-PLACES.md). `field_misread` falsifies what the smooth field read over a stop (`network.station_open_move_field`, required) says of one `station`,
at the first stop read from `tow` on: (`east_m`, `north_m`, `up_m`) is added to its estimate. A station that was not read, as where nothing moved, is taken as read and moved by that vector, with `sigma_m` (required, 0.001 or
more) as its stated sigma, and the stop as one with a field. The data are not touched. One `INJECT` row a station; a station without values over the stop never fires, which the run's end reports as an error. Unit cases:
`tests/network/test_station_move_place.cpp`.
