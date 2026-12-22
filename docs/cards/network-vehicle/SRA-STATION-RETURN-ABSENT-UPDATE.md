# SRA: the carried rows of an absent station kept on the stash in force

**STATUS**

- **id:** SRA
- **topic:** network-vehicle
- **status:** open
- **summary:** Pre-registered 2026-12-18 on the managing session's order after the desk reading of station returns
  (`D:/GnssProcessorSupport/gates/station_return_2026-12-18/STATION_RETURN_DESK.md`). A station absent for an epoch
  misses every harvest, so its carried coupling rows reach its return on an older stash, take the scalar route and
  marginalize each departed term alone. All 36 returns in the 32 field networks of `runs_rr17` come back wider (ZWD
  sigma x1.1 to x23, median x2.7), against a control of the present stations at the same epochs (at most x1.94). Two
  keys, both default off: `network.coupling_absent_update` (the fix) and `network.trace_station_return` (its
  measure-only counter, readable with the fix off). The update is armed since 2026-12-21 in the 14 reference files (last
  heading); the counter is not.
- **dates:** 2026-12-18 (pre-registration: spec, forecast, unit cases, gate; the build on
  `net/station-return-absent-2026-12-18` from `int/2026-12-01` at `05a0c23`, after round 43; the equality, the
  simulator fixtures, the 40 field networks and their 680 users on m1218sra, with the addendum to section 4; in the
  afternoon the correction to the gate section and the spec addendum on the returning station's ambiguity rows).
- **code:** `network/carry/CouplingAbsent.{hpp,cpp}` (the absent update, its fallback, the horizon test, the return's
  tally) and `CouplingAbsentCounters.hpp`; the station field `coupling_absent` (`network/state/Entities.hpp`); the
  return's event in `network/solve/SolveStations.cpp`; the run-end lines in the exact update's report
  (`network/carry/CouplingExact.cpp`); `couplingRowBuilderArm` (`network/carry/Coupling.cpp`, the rows' epoch inputs,
  shared with PASS B); tests `tests/network/test_network_coupling_absent.cpp`. Section "2026-12-18: the build".
- **run dirs (read only):** `D:/GnssProcessorSupport/runs_rr17` (engine m1217r36, `0e49614`): the field networks
  `_rap_{BA9,BA9w,GE9,GE9w}_n{146,147,153,154,155}_6` hold the 36 returns. Tools and tables:
  `D:/GnssProcessorSupport/gates/station_return_2026-12-18/` (`srr_count.py`, `srr_held.py`, `srr_bridge.py`,
  `srr_forecast.py`, `out/`). The gate's runs (engine m1218sra): `D:/GnssProcessorSupport/runs_sra`, the equality's
  `D:/GnssProcessorSupport/runs_sraeq`; its tools and tables in the same folder's `sra/`, `eq/` and `gate/`.
- **source:** the managing session's order of 2026-12-18 ("(a) `network.coupling_absent_update` and (c) the counter:
  BUILD, default off, on a branch from the int tip AFTER round 43 is merged"); the station-return desk page of the same
  day; standing invariant 7 (a returning station is a re-coupling edge).

**Outcome.** Built and gated; the update armed 2026-12-21 in the 14 reference files of the integer-fixing posture (GPS and Galileo, and GPS-only).
With the fix a returning station's wet delay comes back at the forecast
width: the 36 field returns at a median x1.10 (x2.66 without), 0.998 to 1.042 of the forecast once it counts the
wet-delay slip latch (addendum, 2026-12-18), and the simulator's at x1.09 (x3.11 without). Held integers are
frame-free equal in every network and user; the simulator's truth audit finds 0 wrong. Clock, inter-system bias and
held share are not helped: the chain's returning row erases the returning station's ambiguity and receiver
phase-bias carries at the return (corrected in the afternoon addendum, which also specifies what would bring them
back on the exact route: the author's returning bridge and this update extended). One cost, in the BOR1 lineage
only: GE9w day 146 loses about 3,000 held link-epochs near WIND00NAM (cause open).

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The case (shown, desk page of 2026-12-18)

- A row harvested at the stash in force takes the exact route (`carry/Coupling.cpp:249-250`, at `int/2026-12-01`
  `c8b8034`). `couplingExactRow` conditions the departed and re-realized columns on the present ones with the dense stash
  covariance (`carry/CouplingExact.cpp:337-355`).
- An absent station is skipped by every harvest (`if (est_index_of[i] < 0) continue;`, `carry/ZwdCarry.cpp:411` and the
  other families). At its return its rows carry `last_seen_s` of the last epoch it was present, which is not the stash
  in force, so they are counted stale (`Coupling.cpp:251-252`) and take the scalar route.
- The scalar route adds `coeff^2 * p_prev` for each departed, re-admitted and re-initialized term on its own (lines 276,
  286 and 297) and marginalizes the shared-history terms (line 333). The sum leaves out the correlations among the
  datum-sharing columns and the conditioning, so it exceeds the marginal variance. On day 146 the GPS-only ZWD of
  WIND00NAM goes from 28.7 to 665.5 mm.
- At the absent epoch itself the rows were still on the stash in force and could have taken the exact route. By the
  return that stash is overwritten (`state/BorderStash.cpp:303-321`) and no step record survives, so the fix acts at
  every absent epoch, not at the return.

## 2. The fix: `network.coupling_absent_update` (bool, default false)

1. **At each epoch, for each station with carried rows that is absent from the solve** (`est_index_of[i] < 0`) and whose
   rows are on the stash in force (`|lc.last_seen_s - cxu->stash_s| <= 1e-6`), its rows go through the exact route as if
   the station were present with no observation: the same `exactRowIngredients` call, the network's update applied
   through the coupling, with no local data row. The result is written back as a harvest at this epoch (value,
   variance, coupling vector, `last_seen_s` = this epoch). The per-epoch random walk q is added as for a present station.
   A run of k absent epochs repeats this k times.
2. **The oracle:** the absent update of a row equals the present-station exact route of the same row with every one of
   the station's observation rows at zero weight (unit case U1). This defines the update; any other form is wrong.
3. **The fallback**, for a row that cannot take the exact route at the absent epoch (the factor not formed:
   `rows_unfactored`; a warm resume; a row already stale when the absence began): the row's own carried variance at its
   last harvest plus q times the gap. It is never the term-by-term sum.
4. **Unchanged:** the horizon (`carryPastHorizon`: a row past the family's max gap is refused, as now); the families
   (every family that harvests through the coupling: leveling, phase colour, slant ionosphere, receiver clock, receiver
   code bias, ZWD); the chain's returning-row rule and the births it causes.
5. **Where:** one step `networkCouplingAbsentUpdate` in `carry/Coupling.cpp`, called from `networkHarvestLocalCarries`
   after the present stations' harvest on the same stash, in station-index order (deterministic with
   `parallel_carry_harvest`). One declared station field `coupling_absent_epochs` (int, consecutive absent updates), with
   its `FieldDecl` row. The key's ledger row lands in the same commit (default off, not armed).

## 3. The counter: `network.trace_station_return` (bool, default false, measure-only)

- An event `TOPOLOGY sta_return_rows` at each return epoch of a station, with detail
  `epochs_absent=k;rows=n;exact=a;scalar=b;fallback=c;absent_updates=u`, where `a + b + c = n`. With the fix off,
  `exact = 0` and `scalar = n` at every return; with it on, `scalar = 0` except where a row took the fallback.
- One run-end row in the coupling's own report: returns, rows at return by route, absent updates, fallbacks by cause.
- Both appear only with the trace key on. It reads the key-off path too, so the gate's off arm carries the same
  instrument.

## 4. Forecast for the 36 returns (`srr_forecast.py`, `out/srr_forecast.csv`)

With the fix, the returning station's ZWD prior at its return is a present station's prior plus the random walk of the
epochs it missed and of the return epoch, whose phase is born again: q (gap + 1) dt, with q = `network.zwd_carry_q`
= 5e-8 m^2/s and dt = 30 s. Central forecast: the control's median ratio at that epoch times
sqrt(1 + q (g + 1) dt / sd_before^2). Bound: the control's maximum ratio times the same factor.

| return (lineage pair) | gap | observed ZWD ratio, GE9 / BA9 | forecast central, GE9 / BA9 | bound, GE9 / BA9 |
|---|---|---|---|---|
| WIND day 146 00:20 (8 uncertified rehosts, Galileo root handover) | 1 | 22.4 / 23.2 | 0.99 / 0.96 | 1.08 / 1.05 |
| WIND day 147 00:46 | 1 | 4.76 / 1.40 | 1.07 / 0.99 | 1.87 / 1.04 |
| WIND day 153 03:27 | 1 | 2.88 / 2.94 | 1.12 / 1.08 | 1.77 / 1.64 |
| WIND day 154 03:51 | 1 | 2.81 / 2.46 | 1.09 / 1.06 | 1.13 / 1.08 |
| WIND day 155 04:16 | 1 | 2.59 / 2.52 | 1.07 / 1.05 | 1.71 / 1.69 |
| ULAB day 155 03:04 | 1 | 2.47 / 2.58 | 1.11 / 1.08 | 1.32 / 1.22 |
| URUM day 155 03:16 | 2 | 3.20 / 1.72 | 1.03 / 1.00 | 1.49 / 1.94 |
| URUM day 155 05:53 | 2 | 2.95 / 1.10 | 1.03 / 1.00 | 1.76 / 1.82 |
| HKSL day 154 02:39 | 13 | 2.64 / 2.69 | 1.42 / 1.21 | 1.95 / 2.26 |

The `w` lineages (with BOR100POL) give the same rows within 0.2 (`out/srr_forecast.csv`). Over all 36: observed median
x2.66 (largest x23.2), forecast central median x1.06 (largest x1.43), bound largest x2.26.

**Not forecast:**
- **Clock and Galileo inter-system bias:** x7.4 to x8.5 at most one-epoch returns, against a control median of x1.00,
  whatever the ZWD ratio (x2.45 to x4.85). Two readings stand. If they follow the 586 births (the returning station's phase is
  gone), they stay near x8 with this fix. If they follow the ZWD and code-bias priors through the solve, they fall toward
  the control. The simulator gate tells which; the result decides whether the companion item matters for them.
- **Held share:** back after a median 16 min (up to 51.5), driven by the births. Forecast: not worse; a faster recovery
  is not claimed.
- **GPS code bias:** x0.98 to x1.00 now; it stays.

## 5. Unit cases (`tests/network/test_network_coupling_absent.cpp`, one new suite)

- **U1, the oracle:** a station absent for one epoch with the key on gives the same row (value, variance, coupling
  vector, to 1e-12 relative) as the same station present with every observation row at zero weight, on a stash with a
  departed column and a re-admitted one.
- **U2, key off:** the same scene gives the stale count and today's scalar variance (the sum of `coeff^2 * p_prev`),
  pinned.
- **U3, re-realization in the absence:** a column re-realized by an unknown step at the absent epoch. Key on, the
  returning row's variance equals the conditional variance on that stash and is at most the scalar sum.
- **U4, fallback:** the factor not formed at the absent epoch. The row's variance is its last carried variance plus q
  times the gap, and differs from the term-by-term sum whenever the row has departed terms.
- **U5, horizon:** a station absent past the family's max gap is refused with the key on and off alike.
- **U6, a run of 13 absent epochs:** 13 updates, q added 13 times, `coupling_absent_epochs` = 13 at the return and 0
  after it.
- **U7, counter:** with the trace key on, `exact + scalar + fallback = rows` at each return; with it off, no event and
  no run-end row.
- **U8, determinism:** the same rows with `parallel_carry_harvest` on and off.

## 6. Equality

Both keys off, on the 44-run set of the round equalities (`r34b_run.py`, stage a) against the engine of the
`int/2026-12-01` tip it was branched from. Accepted in advance: the entity census line grows by one declared field.
Nothing else differs.

## 7. The gate

1. **Simulator** (`golden_sim_refound`, its start offset, 6 h; 2 h for development checks). Two fixtures, each with the
   fix off and on, on one engine, plus the control without the outage. The trace key is on in all five runs. The outage
   is the existing whole-station kind, with `network.inject.enable` true and the events trace on:
   `{"kind": "outage", "station": S, "sat": "all", "tow": 268200, "duration_s": 30}` (02:30:00, one epoch).
   - **(i) an ordinary station:** the station with the most held links at 02:00 in the control, not SZZ000SIM.
   - **(ii) the chain's root:** S30000SIM, the root of both GPS and Galileo for the whole 6 h of `_rap_GE9_sim_6`. Its
     absence forces the root handover inside the absence.
   - **Read:** the returning station's ZWD, clock, ISB and code-bias sigma ratios (ZWD bar: at most 1.5 at (i), against a
     forecast near 1.1). The counter: all rows exact with the fix on, all scalar with it off. The truth audit: 0 wrong
     held link-epochs. SZZ000SIM by hour against the control. The clock-and-ISB question of section 4.
2. **Field:** the 20 networks with returns (days 146, 147, 153, 154, 155, four lineages), 6 h, fix on against fix off on
   one engine. **Read:** each return's ZWD ratio against its forecast bound, with no return above it by more than 10 %;
   the held-share recovery (not worse); the 16 users' hours 2 to 6 within the neutral spread (0.19 mm); held integers
   frame-free equal apart from the returning station.
3. A field-blocking failure (a wrong held integer in the simulator, a return above its bound) stops the card. A miss of
   the ZWD bar alone is reported with its numbers.

## 8. Honest loss (stays with the fix)

- The returning station's ambiguities are born again (the chain's returning-row rule, `ChainDatum.cpp:1731-1756`;
  `releaseCutCarries`, 2869-2884). Keeping arcs across a short gap is a question for the author
  (`FOR_THE_AUTHOR_RETURN_BRIDGE.md` in the gate folder), not part of this card.
- The conditional loss that the present stations take at a re-realization (the control's x1.94 at most).
- q over the missed epochs.
- Integers on a (satellite, band) re-realized by an unknown step, at every station. That includes day 146's eight
  uncertified rehosts, which moved pins by up to 9.4 cm, a step not known exactly.

## 2026-12-18: the build

Branch `net/station-return-absent-2026-12-18` from `int/2026-12-01` at `05a0c23` (round 43 merged). Both keys default off,
with their ledger rows (`network.coupling_absent_update` UNVALIDATED, `network.trace_station_return` TRACE). Not armed.

**As built, and where it departs from section 2.**

1. **File.** The step is `networkCouplingAbsentUpdate` in its own file `network/carry/CouplingAbsent.cpp`, not in
   `Coupling.cpp`, which is already the largest file of the folder. It is called from `networkHarvestLocalCarries` after
   `networkHarvestZwd` and before `networkHarvestBorderEnd`, on the harvest border of the epoch, serially in station
   index order. The parallel harvest kernels compute present stations only, so the walk is the same with
   `network.parallel_carry_harvest` on or off.
2. **The row.** For each carried row of an absent station harvested at the stash in force, the same
   `CouplingRowBuilder::exactRowIngredients` as PASS B, with the builder armed by the same function
   (`couplingRowBuilderArm`, moved out of `networkStationCarriedPriors` so that the two cannot diverge) and the carried
   value as the linearization point. With only its prior row the station's block gives the regression M (the row's own
   coefficients) and the conditional variance sigma^2, so the row is written back as value + y - M x_s, sigma^2, the
   coupling row of M on this epoch's border (the harvest's own sparsification and identities), and this epoch's time.
   The pairing with the station's other rows in its local block (harvest block and index) is kept: with no observation
   their conditional covariance given the border does not change.
3. **Families.** The station-wide carries that a return keeps and the reference files arm: the wet delay
   (`network.carry_zwd`) and the receiver code bias in the block (`network.carry_rx_code_bias` with
   `carry_rx_code_bias_in_block`). Not wired: the ambiguities, phase colour and receiver phase bias (released at the
   return by the chain's returning-row rule, section 8), the slant ionosphere and the receiver clock (not armed in the
   reference files). Section 2.4's list is therefore narrower in the build; the counter reads every row at the return
   whatever its family.
4. **The fallback** is taken only by a row on the stash in force whose exact route is not available: the epoch's factor
   not formed (`FallbackUnfactored`) or the row refused by the route (`FallbackRefused`). Its variance is the marginal on
   the stash: the carried conditional variance plus q times the gap, the dense terms through the stash covariance with
   their correlations, the terms with no dense row on their own; its coupling is cleared and its value kept. A row
   already stale when the absence began, or one with no stash covariance, is left as it is (the path without the key):
   the covariance of the stash it was harvested on no longer exists, and the term-by-term sum is excluded by section 2.3.
5. **The horizon.** A row is written while the next regular epoch is within the family's horizon from the last epoch
   the station was present (`couplingAbsentPastHorizon`); past it the row is handed back with that present time, so the
   return refuses it and the code-bias prune erases it at the same epochs as without the key (unit case U5). An
   irregular next epoch can move that boundary by one epoch.
6. **The field** is a record `coupling_absent` (`StationAbsentCarry`: `epochs`, the card's `coupling_absent_epochs`; the
   present time; the updates written; the rows written by the fallback; ColdStart), opened at the first absent epoch,
   read at the return by the event and by the wet delay's re-coupling edge, and dropped at the first harvest after the
   return.
7. **The wet delay's re-coupling edge** (`ZWD recouple`, armed with the float vehicle) reads the gap from the present
   time when the absence was updated, so a return stays a return with the key on (standing invariant 7); the fold's
   variance in that event reads the entry's own gap.
8. **The event** `TOPOLOGY sta_return_rows` is written in the in-solve track (`networkSolveStationsTrack`) beside
   `sta_readmitted`, from PASS B's route counts of the returning station at that epoch (`rows_exact`, `rows_stale`,
   `rows_unfactored`) and the absence record. A row written by the fallback has no coupling term and is on the stash, so
   it takes the exact route at the return; it is counted as `fallback`, not `exact`. The run-end lines are in the exact
   update's report, gated on each key.
9. **Stands aside** (counted) when the clock clones or the shared history are armed: their terms are not carried by this
   update. Neither is armed in the reference files.

**Unit cases** (`CouplingAbsentUpdate`, 9 cases). U1 solves the normal equations both ways (the returning station
present with its prior row as its only row, and absent) and compares value, variance and coupling row with the update.
U3 is stated on a scene with no border noise and the two decoupled terms of opposite coefficients and a non-negative
covariance, where the inequality holds in general; in general the exact variance is the conditional one, not a bound.
U5 tests the horizon rule over 300 absence lengths and three horizons. U6 runs the row through 13 absent epochs. U7 tests
the tally and the event text. U8 tests the determinism of the row's update; the seam's walk order and the record's
opening and closing (U6's second half, U7's off arm) run only inside a network run and are read on the simulator gate
through the event. A loader case: both keys default off, the update refused without the exact update, the trace alone
accepted.

## 2026-12-18: the gate

**Engine and suite.** m1218sra, the Release of a632173 on `net/station-return-absent-2026-12-18`.
- sha256 effc9a31889d7cd8cde4e39856c3607f5c42ddde84902129a47d8345fa3b2e5f, built 08:13 to 08:24. The runs use the
  named copy `gnss_processor_m1218sra_eq.exe`.
- Debug suite of the branch: 6,782 cases in 998 suites, 6,675 passed, 107 skipped, 0 failed (two shards, 972 s).
  `gnss_simulator_selftest` 99 of 99.
- Records are in `D:/GnssProcessorSupport/gates/station_return_2026-12-18/`: `sra/` (build and suite), `eq/`
  (equality), `gate/` (scripts, tables in `gate/out/`, `SIM_RESULTS.md`). Runs are in `D:/GnssProcessorSupport/runs_sra`.

**Equality (section 6).** Stage a of the round equalities, 44 runs, both keys off, against m1218r43 (`runs_r43eq`):
- Every file that is not a log is equal in all 44 runs (3 differ in timing columns only).
- 43 runs are equal in every log line.
- The network run adds the entity census line of the new station field `coupling_absent`, accepted in advance.
- Record: `eq/EQUALITY_sra_vs_r43.md`.

**Lean arms.** Every gate arm takes the lean gate cut (`D:/GnssProcessorSupport/gates/LEAN_GATE_ARMS.md`), the same in
both arms, and has the trace key on.
- A user arm keeps `closed_loop_sat_trace.csv`, which the integer comparison reads; it changes only the search's log
  level.
- The cut is inert. The simulator control's products and the products of the 20 fix-off field networks equal round
  17's full-trace runs (`runs_rr17`, m1217r36, shown equal to m1218r43 on the 44 runs) byte for byte. Two control
  users on the fix-off networks of day 146 equal round 17's users in their three traces.
- A lean network is 104 to 113 MB, against 773 to 828 MB with every trace.

**Simulator (section 7.1).** Five runs: the control and the two fixtures with the fix off and on, 6 h from 00:31:00
(`runs_sra/_rap_SRAL{c,i0,i1,r0,r1}_sim_6`, 317 to 468 s each).
- (i) is S59000SIM: the most held links at 02:00 in the control (15, tied with S60000SIM; the tie is broken on held
  link-epochs from 01:30 to 02:30, 1,686 against 1,669).
- (ii) is the root S30000SIM. The datum graph shows the root of both systems on S01000SIM at the absent epoch and back
  on S30000SIM at the return.

| fixture | fix | ZWD sigma before | ZWD ratio at the return | forecast central / bound | rows exact / scalar | clock ratio | ISB ratio |
|---|---|---|---|---|---|---|---|
| (i) S59000SIM | off | 3.89 mm | 3.11 | 1.094 / 1.139 | 0 / 18 | 7.31 | 7.68 |
| (i) S59000SIM | on | 3.89 mm | 1.091 | 1.094 / 1.139 | 1 / 17 | 7.31 | 7.68 |
| (ii) S30000SIM | off | 3.76 mm | 2.62 | 1.101 / 1.145 | 0 / 20 | 7.64 | 7.57 |
| (ii) S30000SIM | on | 3.76 mm | 1.098 | 1.101 / 1.145 | 1 / 19 | 7.63 | 7.57 |

- **ZWD bar met** (at most 1.5 at (i)). The fix-on value is within 0.3 % of the central forecast.
- **The counter.** Only the wet-delay row is exact: 1 of 18 rows at (i), 1 of 20 at the root.
  - The other rows are the returning station's ambiguity rows: 17 `SIGNAL reentry`, 34 `T0_gap arc_resume` and 16
    `RINGFIX reexpress` at (i).
  - **Correction to item 3 of the build section:** after a one-epoch absence these rows are not released at the
    return. They are carried across and folded on the scalar route, in both arms.
  - The simulator has no receiver code-bias rows.
- **Clock and ISB:** x7.3 to x7.7 in both arms. They follow the carried ambiguity rows, which the fix does not reach.
  This is the first of the two readings in section 4.
- **Integers and the user.** The truth audit finds 0 wrong held link-epochs in all five runs (406,572 to 406,770 held).
  The two arms of each fixture hold the same rows. SZZ000SIM moves by at most 0.05 mm in any hour between the arms.

**Field (section 7.2).** 40 networks, `runs_sra/_rap_SRAL{0,1}{BA9,BA9w,GE9,GE9w}_n{146,147,153,154,155}_6`; every
one exited 0 (124 to 592 s). The fix changes the products in all 20 pairs.
- **ZWD at the return, 36 returns.** Fix on: median ratio x1.097 (largest x2.89), against x2.66 (largest x23.2) with
  the fix off.
  - The 24 returns without a ZWD slip latch at the absent or return epoch are all within section 4's bound. Observed
    over central forecast: median 1.001, range 0.998 to 1.021.
  - The counter, fix on: 68 rows exact, 352 scalar, 0 by the fallback (420 rows; 132 absent updates). Fix off: 0
    exact.
- **Addendum to section 4: the ZWD slip latch.**
  - **The latch.** When a station's phases are cut, the ZWD slip latch (`ZWD slip_latch`, `kept;sigma_added_m=0.020`)
    adds 20 mm in quadrature to the wet delay. It acts in both arms and existed before the fix. Section 4's forecast
    left it out.
  - **The amended forecast** adds the variance of each latch the arm logs at the returning station, from the epoch
    after its last present one up to the return: sqrt(1 + (q (g + 1) dt + sum s_latch^2) / sd^2), times the control's
    median (central) or largest (bound) ratio.
  - **Eight returns** were above section 4's bound, all by more than 10 %:
    - WIND00NAM day 146 00:20 in all four lineages (GE9 x2.799, GE9w x2.800, BA9 x1.219, BA9w x1.219).
    - URUM00CHN day 155 at 03:16 (GE9 x2.891, GE9w x2.892) and at 05:53 (GE9 x2.421, GE9w x2.422).
    - The latch fires at all twelve of these returns (WIND day 146 and URUM's two in every lineage). URUM's GPS-only
      returns stay under section 4's bound with it.
  - **With the amended forecast, fix on:** observed over amended central forecast median 1.001, range 0.998 to 1.042,
    and no return above the amended bound. Without the fix, 28 of the 36 returns are above the amended bound.
  - **Ruling.** The managing session's ruling of 2026-12-18: the latch's omission is an omission of the forecast, not
    a failure of the fix, and the card is not stopped.
  - Table: `gate/out/sra_field_fc_latch.csv` (`gate/sra_fc_latch.py`).
- **Held integers: frame-free equal in all 20 networks**, at the returning stations and at every other station
  (`gate/sra_heldcls.py`).
  - Rows held in both arms are compared by their change n(on) - n(off), fitted per epoch, signal pair and
    constellation by a satellite term plus a station term.
  - No residual remains in any network: no double difference changed.
  - Where the arms differ, a satellite's level moved. On GE9w day 146, G21 moved by (+1, +1) at 26 stations from 03:36.
  - The other differences are hold timing.
- **Held share after the return:** equal or better at 29 of 32 returns with a window. Worse by more than 0.02 at three:
  - HKSL00HKG day 154, 30 to 60 min: -0.04 (BA9 and BA9w).
  - WIND00NAM GE9w day 146, 60 to 120 min: -0.12.
- **Clock and ISB:** the returning station's clock ratio at the return is a median x7.50 with the fix against x7.88
  without; the Galileo ISB is x7.71 in both; the GPS code bias is x1.00 in both.
- **Built-in user WTZZ00DEU, hours 2 to 6:** within 0.19 mm in 18 of the 20 networks.
  - GE9w day 146: -1.0 mm in hour 3 (a smaller error with the fix) and +0.5 mm in hour 4.
  - BA9w day 146: +0.20 mm in hour 2.

**The one cost: GE9w day 146, in the lineage with BOR100POL** (`gate/sra_loss146.py`). The `w` lineages carry
BOR100POL, which the reference files no longer carry (BOR1 out of the networks since 2026-12-17). The cost stands as
found there. It does not appear in the reference lineage (GE9, below), and it does not stop the card (the managing
session, 2026-12-18).
- **The count.** The fix-on network holds 2,997 fewer link-epochs at the stations that did not return than the fix-off
  network (390,177 against 393,292 in all).
- **Tree swaps, not losses.** Of the 5,946 held only with the fix off, 2,830 are tree edges in the fix-on network: its
  chain re-attached those satellites to another station (`eq34_reattach`, for example E31 from MBAR00UGA to SGOC00LKA at
  00:36), and a tree edge carries its integer in the datum and is not logged as a hold. The fix-off network has 2,841
  such rows the other way.
- **The loss.** The fix-on network refuses 3,116 link-epochs that the fix-off network held (fraction 2,279, persist
  541, barred 105, window 74, wide-lane fraction 13, decided and not yet held 104), against 108 the other way.
  - The satellites are those WIND00NAM tracks then: G20, G11, G15, G24, G21, G06, G13, G29, G12.
  - The stations are its neighbours: DJIG00DJI 1,050, VOIM00MDG 441, SEYG00SYC 300, STHL00GBR 233, SYOG00ATA 172,
    URUM00CHN 163, MBAR00UGA 158, KRGG00ATF 154, YKRO00CIV 147. Mostly 01:30 to 03:00.
  - WIND00NAM refuses 239 more by fraction from 01:20 to 02:20 (its share 0.12 lower).
- **Mechanism.** The fix-on float of these links sits a median 0.23 cycle (90 %: 0.30) from the integer the fix-off
  network held, with a sigma of 0.049 cycle, so the fraction test refuses it.
  - WIND00NAM's wet delay differs between the arms by 2.6 to 4.0 mm from 01:00 to 02:30 at the same sigma (4.6 against
    4.8 mm at 01:00), and the two agree again at 03:00. The arms sit on two float solutions around WIND00NAM for two
    hours.
  - Where both arms hold a link, the integers are equal frame-free.
  - **Open:** why the fix-on float drifts there. It is not traced beyond the two float solutions around WIND00NAM.
- **Not the honest refusal of a bad hold.** The refused holds are not ones the post-fit phase contradicted in the
  fix-off network: their absolute ionosphere-free post-fit residual there is 1.7 / 5.6 / 13.5 mm (median, 90 %, 99 %),
  against 1.6 / 5.2 / 11.8 mm for every held row at those stations. Without truth on the field, neither float can be
  called nearer.
- **GE9 day 146 (without BOR100POL) does not show it.**
  - WIND00NAM's wet delay differs between the arms by 1.5 mm at 00:30 and is equal from 01:00.
  - WIND00NAM's rows from 01:20 to 02:20 are identical in the two arms.
  - 45 rows are lost and 15 gained at other stations (decided 33, persist 12; no fraction refusal).
  - The network holds 163 more link-epochs with the fix.

**Users** (`gate/sra_users.py`, `gate/sra_users_summary.py`, table `gate/out/sra_users.csv`).
- **The arms.** Round 17's user arms of each network run on the fix-on products: 17 receivers, each with the 5 h start
  from 01:00 and the 3 h start from 03:00, so 34 a network and 680 in all. Every one exited 0.
  - The fix-off side is round 17's user of the same row, whose products equal the fix-off network's byte for byte.
  - Two control users on the fix-off networks of day 146 equal round 17's in their three traces.
- **Integers.** 2,792,282 between-satellite comparisons; 1,944 differ.
  - All 1,944 are in 11 users of GE9w day 146, and all are G21 against another satellite by (+1, +1): the network's
    level shift of G21.
  - Frame-free, 0 differ.
- **Hour by hour from the user's start** (hour 1 is ignition), for the 16 receivers (640 users). The median change is
  0.000 mm in every hour. Users over 0.19 mm:

  | hour | over 0.19 mm | worse | better |
  |---|---|---|---|
  | 2 | 21 of 640 | 11 | 10 |
  | 3 | 20 of 640 | 12 | 8 |
  | 4 | 4 of 320 | 2 | 2 |
  | 5 | 3 of 320 | 3 | 0 |

- **WTZZ00DEU (40 users):** one user over 0.19 mm in hour 2 (0.95 mm better) and one in hour 3 (0.40 mm worse).
- **By lineage**, users over 0.19 mm in any hour from 2 on:

  | lineage | users over 0.19 mm | largest |
  |---|---|---|
  | GE9, the reference lineage | 4 of 170 | 0.85 mm |
  | BA9 | 4 of 170 | 2.50 mm |
  | BA9w | 4 of 170 | 1.90 mm |
  | GE9w | 22 of 170 | 13.25 mm |

- **GE9w day 146** holds 16 of those users and the two largest changes:
  - HARB: +13.25 mm in hour 2; first lasting hold 14.5 to 17.0 min.
  - ASCG: +7.9 mm in hour 3; first lasting hold 41.5 to 76.0 min; settled 1.37 to 1.75 cm.
- **First lasting hold:** changed in 7 of the 680 users (6 later, 1 earlier; -8.0 to +34.5 min).
- **Held minutes:** -33.0 of 128,835 in all.

## 2026-12-18 (afternoon): correction to the gate section, and spec addendum on the returning station's ambiguity rows

Written on the managing session's order of 2026-12-18, after round 45 was merged. Desk only: the gate's own runs
(`runs_sra`, engine m1218sra), no build. Tool: `gate/sra_ambrows.py` (table `gate/out/sra_ambrows.csv`).

### A. Correction: at a return the ambiguity rows are erased, not carried on the scalar route

The gate section's "Correction to item 3 of the build section" is wrong, and item 3 was right. After a one-epoch
absence, the chain's returning row erases the returning station's ambiguity carries and drops its receiver phase-bias
carries at the return. The 17 and 19 rows that took the scalar route at the simulator's returns are the phase-colour
rows, one per line of sight. The measurements:

- **No ambiguity carry crosses a return.**
  - At every return of the gate, no arc of the returning station has a carry at the gap census (`T0_gap arc_resume`,
    `pl=0`). This holds although the gap is far inside `network.phase_leveling_max_gap_s` (900 s).
  - Simulator: 72 arcs at the two returns of the fix-on fixtures (34 at S59000SIM, 38 at the root).
  - Field: 686 arcs at the 36 returns.
- **The chain's returning row erases them.**
  - The chain's election (`networkPhaseAnchorEpoch`) runs before the gap census and before PASS B in the epoch
    (`ApplicationNetworkEpoch.cpp`). Its release rows (`releaseCutCarries`, `ChainDatum.cpp`) erase the leveling carries
    of the returning station.
  - The run-end tally of the returning row:

    | simulator run | returning edges released | leveling carries erased | receiver phase-bias carries dropped |
    |---|---|---|---|
    | control | 16 | 20 | 0 |
    | outage at S59000SIM | 20 | 52 | 4 |
    | outage at the root | 20 | 48 | 4 |

  - The outage adds 4 returning edges, 32 erased carries (S59000SIM: 34 arcs less G30's two, freed by their shifted
    resumption) or 28 (the root), and 4 receiver phase-bias carries.
  - In the field the re-host row takes part as well: WIND00NAM's return on day 146 comes with eight re-hosts.
- **The scalar rows are one per line of sight.**
  - At the simulator's returns, the 17 and 19 scalar rows equal the satellites in view (`SIGNAL reentry`).
  - In the field the same holds at 32 of the 36 returns. The four HKSL returns after 13 epochs have no `SIGNAL reentry`
    event to count against.
  - The family carried per line of sight in these files is the phase colour (`LosState::pc`,
    `network.phase_colour_state`). The absent update does not wire it, so it reaches the return on a stale stash.
- **What follows for the clock and the inter-system bias.**
  - Their x7.3 to x8.5 at a return follows the births. The returning station's phase level (its leveling carries and
    its receiver phase-bias carries) is gone at the return, and the clock and the inter-system bias are left to the
    code for that epoch.
  - This is section 4's first reading. The scalar route is not the cause.
  - The Outcome is revised accordingly.

### B. What it would take to bring the ambiguity rows back on the exact route

Two parts, both needed. Neither is built.

1. **Keep the carries across the return (the returning bridge).**
   - **Status.** This is the author's question, on his desk (`FOR_THE_AUTHOR_RETURN_BRIDGE.md`, proposed key
     `network.ring_fix.returning_bridge_max_ep`, default 0).
   - **The rule.**
     - At a return within the bridge, the returning row keeps each arc whose gap resumption is clean and measured.
     - It keeps the station's receiver phase-bias carries with them.
     - It shifts each kept value by the step it measures at that edge, the step the ring fix re-expresses its held
       integers with.
     - It erases, as now, an arc whose resumption is shifted or unmeasured, and every arc of a (satellite, band) that
       was re-realized by an unknown step while the station was away.
   - **The steps are already known at the gate's returns.** The chain's tally of what the as-built rule would have
     done: in each outage fixture a known zero step on 16 released edges and a whole-cycle step on 4, an unknown step
     on none.
   - **Precedent.** The re-host has its own keep rule (`network.ring_fix.rehost_keep_carry`: a re-host onto a held
     link keeps the moved side's arc carries and phase biases at a step of 0).
   - **Without this part, the second part has nothing to act on:** the carries are gone before PASS B.
2. **Write the kept rows on the stash in force during the absence (this card's update, extended).**
   - **Why it is needed.** The harvest skips an absent station. A kept arc would reach the return harvested before the
     stash in force and take the scalar route. That route widened the wet delay by a median x2.66 at the 36 returns.
   - **New row kinds in `networkCouplingAbsentUpdate`:**

     | carry | entity | process noise | horizon |
     |---|---|---|---|
     | leveling | `ArcState::amb` | 0 | `network.phase_leveling_max_gap_s` |
     | receiver phase bias in the block | `StationSignalState::rpb` | its own | its own |
     | phase colour | `LosState::pc` | its decay over the gap, as PASS B propagates it | `network.phase_colour_max_gap_s` |

   - **Unchanged:** the route itself (`couplingAbsentRow`), the oracle (U1: the update equals the present-station
     exact route with every observation row at zero weight), the fallback and the horizon rule.
   - **The frame.** The values are written in the frame of the absent epoch, and part 1 applies the step at the return,
     before PASS B. The return epoch's PASS B then finds every kept row on the stash in force: the exact route.
   - **Unit cases:** U1 for an arc row with q 0, a receiver phase-bias row in the block, and a phase-colour row with
     its decay.
3. **The phase-colour rows alone** survive the return today. Wiring them into the absent update needs no author
   decision. It touches only their width at the return; the clock and the inter-system bias are not forecast to move
   with it.

### C. Does the ring fix's release at a return make it moot?

No.

- **The release acts on holds, not on carries.**
  - `network.ring_fix.resume_response` = release releases a held link whose own resumption is shifted or not
    measured, before PASS B. A clean, measured resumption keeps the hold.
  - The chain's returning row erases the carries whatever the ring fix decides.
- **At the gate's returns the ring fix keeps most holds:**

  | returns | arcs | clean | shifted | unmeasured | holds released | re-expressed | re-attached |
  |---|---|---|---|---|---|---|---|
  | 2 in the simulator | 72 | 70 | 2 | 0 | 1 | 29 | 4 |
  | 36 in the field | 686 | 544 | 140 | 2 | 44 | 161 | 27 |

  - A held link that is kept keeps its integer, while the float carry behind it and the station's receiver phase bias
    are born again. That is the state that leaves the clock to the code.
- **The resumption verdict is the gate part 1 would use.**
  - The arcs whose holds the ring fix keeps are the arcs whose carries the bridge would keep.
  - The release is moot for an arc only where its resumption is shifted or unmeasured: 142 of the 686 field arcs, 130
    of them at URUM (2 epochs) and HKSL (13 epochs), where every arc jumped. There the bridge would erase as now, and
    nothing remains for the exact route.

### D. Forecast and test, for pre-registration if the author accepts the bridge

- **The arms.** Bridge plus extended absent update, on the two simulator outage fixtures and the field returns of one
  and two epochs.
- **Forecast at the return:**
  - Clock and inter-system bias near the control (median x1.00), against x7.3 to x8.5 now.
  - The kept arcs' variances within 10 % of their present-station width.
  - The wet delay unchanged (already exact).
  - The held share after the return not worse.
  - The simulator's truth audit 0 wrong.
- **Which carry ties the clock** (the receiver phase bias, the leveling carries, or only the pair) is not known from
  these runs. A bridge arm that keeps the leveling carries but drops the receiver phase-bias carries measures it, and
  says whether the second row kind is needed.
- **Field-blocking risk (standing invariant 1).**
  - A kept zero-q carry across a slip that the gap test cannot see warps the solution: one cycle on both bands of an
    arc, 5.4 cm in GF on GPS L1/L2 and 6.4 cm on Galileo E1/E5a; or a whole-cycle step common to every arc.
  - The simulator's truth audit reads the first. In the field the only witnesses are the ring fix's sign release on the
    held links and the post-fit phase.

## 2026-12-21, 19:30: the absent update armed in the reference files

**Armed.** `network.coupling_absent_update` = true in the 14 reference files of the integer-fixing posture (GPS and Galileo, and GPS-only); not in
the frozen and BeiDou lineages. By the author's words, "Yes, arm list A" (2026-12-21, 19:17, relayed by the managing session), in answer to
`D:/GnssProcessorSupport/gates/arming_A_1221/FOR_THE_AUTHOR_ARMING_A.md`.

**Verified by** `D:/GnssProcessorSupport/gates/arming_A_1221/A_network.md` (runs `D:/GnssProcessorSupport/runs_sra`), in the networks without
BOR100POL, as today's reference files:

| proof | result |
|---|---|
| 18 returns on five 2026 days | the returning wet delay's stated error 1.10 times wider at the median, against 2.7 without it |
| the simulator, two fixtures | 1.09 and 1.10 against 3.11 and 2.62 |
| held integers | none differs |
| 340 receiver starts | median change 0, the worst 2.5 mm in one hour |

**Left open.** With BOR100POL still in the network, day 146 held 0.8 % fewer integers and one receiver fixed 34.5 min later; the cause was not
found. No GPS-only simulator run exists. **To do:** the one rerun of the record (`A_rerun.md` in the same folder), where the update runs beside the
station verdict for the first time.

The proof that nothing else moved: `D:/GnssProcessorSupport/gates/arming_A_1221/commit/scope_A.txt` (14 reference files changed by
list A's keys alone; the frozen, BeiDou and retired files byte-equal). Branch `arm/list-A-2026-12-21`. No code changes, no loader default moves.
