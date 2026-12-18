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
  measure-only counter, readable with the fix off).
- **dates:** 2026-12-18 (pre-registration: spec, forecast, unit cases, gate; the build on
  `net/station-return-absent-2026-12-18` from `int/2026-12-01` at `05a0c23`, after round 43).
- **code:** `network/carry/CouplingAbsent.{hpp,cpp}` (the absent update, its fallback, the horizon test, the return's
  tally) and `CouplingAbsentCounters.hpp`; the station field `coupling_absent` (`network/state/Entities.hpp`); the
  return's event in `network/solve/SolveStations.cpp`; the run-end lines in the exact update's report
  (`network/carry/CouplingExact.cpp`); `couplingRowBuilderArm` (`network/carry/Coupling.cpp`, the rows' epoch inputs,
  shared with PASS B); tests `tests/network/test_network_coupling_absent.cpp`. Section "2026-12-18: the build".
- **run dirs (read only):** `D:/GnssProcessorSupport/runs_rr17` (engine m1217r36, `0e49614`): the field networks
  `_rap_{BA9,BA9w,GE9,GE9w}_n{146,147,153,154,155}_6` hold the 36 returns. Tools and tables:
  `D:/GnssProcessorSupport/gates/station_return_2026-12-18/` (`srr_count.py`, `srr_held.py`, `srr_bridge.py`,
  `srr_forecast.py`, `out/`).
- **source:** the managing session's order of 2026-12-18 ("(a) `network.coupling_absent_update` and (c) the counter:
  BUILD, default off, on a branch from the int tip AFTER round 43 is merged"); the station-return desk page of the same
  day; standing invariant 7 (a returning station is a re-coupling edge).

**Outcome.** Pre-registered, not built. The fix keeps an absent station's carried rows on the stash in force, so its
return takes the exact route that the present stations take at every epoch. Forecast for the 36 returns: the ZWD sigma
ratio falls from a median x2.7 (largest x23) to a median x1.06 (largest x1.43, bound x2.26). The clock and inter-system
bias are not forecast, and nor is the held share: the returning station's ambiguities are still born again, because
the companion item (keeping arcs across a short gap) is the author's question and is not built.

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
