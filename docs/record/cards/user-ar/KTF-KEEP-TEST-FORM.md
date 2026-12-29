# KTF: what the user's two keep tests read (the keep-test form)

**STATUS**

- **id:** KTF
- **topic:** user-ar
- **status:** closed
- **summary:** Pre-registered 2026-12-16 on the managing session's order. The user's datum test (card DHH) and mark test (card SMK) were built on clock plus phase bias; the phase row applies the bias less the clock. One setting, `network.closed_loop.keep_test_form`, names what both read: `clock_plus_bias` (default, as built), `applied`, `applied_iono_free`. The last tests a marked satellite's pair on the ionosphere-free step of the applied correction, with a floor from the user's own stochastic model, and on its wide-lane step. Built default off. Run 2026-12-16 on 105 starts (round 33 part C, `applied_iono_free`): E1 refused as forecast, the 12 controls equal to the byte, 170 of 170 verdicts as forecast, 0 of 846,625 held link-epochs at another integer; misses at 143_pohn (a kept low hold carries a 4.84 mm step under its floor: +0.95 cm settled), 153_utqi (2.0 and 5.5 min later), E2 (the step returns through the refix) and E3 (the planted offset stays in the product). Armed 2026-12-17 in the 14 reference files that arm the keep tests, by the author's words "Yes, all four" (last heading).
- **dates:** 2026-12-16 (pre-registered and built; the design and its floor table in `KEEP_TEST_IF_SPEC.md`, written before any run of the form); 2026-12-16 evening (round 33 part C, the 105 runs; results below); 2026-12-17 (armed in the reference files).
- **knobs / posture:** `network.closed_loop.keep_test_form` (default `clock_plus_bias`, byte-identical; any other value is refused at load); replaces the boolean `network.closed_loop.keep_tests_applied_correction` (2026-12-07, armed nowhere). Armed since 2026-12-17 at `applied_iono_free` in the 14 reference files that arm the two keep tests (not in the frozen and BeiDou lineages). Read by the consumer engine only, and only where `datum_change_keep_holds` or `mark_keep_unstepped` is armed.
- **code:** `include/realtime/AppliedCorrection.hpp` (the form, its names, the correction each form reads), `include/realtime/MarkKeep.hpp` and `src/core/realtime/MarkKeep.cpp` (`decideMarkKeepIonoFree`, the refusal `wide_lane`), `src/core/realtime/RealTimeEngineSsrBreaks.cpp` (both seams), `include/config/NetworkConfigTypes.hpp` and the loader; branch `user/keep-test-form-2026-12-16`.
- **run dirs:** `D:/GnssProcessorSupport/runs_ktf` (105 runs, engine `gnss_processor_m1216r33.exe`, sha256[:16] 2b1777d92b3f5f59, int fa9d826), against round 31 part C's `D:/GnssProcessorSupport/runs_r31/_rap_c_*`. The plan: `D:\GnssProcessorSupport\gates\ge_port_2026-12-06\KEEP_TEST_IF_SPEC.md` section 7.5, the list `b8_out\kif_plan.csv`; the results: `KEEP_TEST_IF_RESULTS.md` in the same folder.
- **source:** the managing session's orders of 2026-12-16 (the specification, then "Three changes, then the code"); `KEEP_TEST_IF_SPEC.md` sections 1 to 7; the 53 users of card [SMK](../../../cards/user-ar/SMK-SINGLE-SATELLITE-MARK-KEEP.md) section 9; cards [DHH](../../../cards/user-ar/DHH-DATUM-HANDOVER-HOLDS.md) and [SMK](../../../cards/user-ar/SMK-SINGLE-SATELLITE-MARK-KEEP.md).

**Outcome.** Run on 105 starts (2026-12-16, round 33 part C). The form `applied_iono_free` keeps 112 verdicts that the as-built test refuses although the user's own states take them, and moves no held integer (0 of 846,625 link-epochs): at the 90 starts where a verdict changes, 9 hold sooner, 78 the same, 2 later. It refuses the opposite clock and bias step E1, which the as-built test keeps (3.2 cm). Its price: at POHN day 143 a kept low hold carries a 4.84 mm step under its floor (+0.95 cm settled). No form protects against a one-band step under a tenth of a cycle; the next fix takes it back (E2). Armed in the reference files on 2026-12-17. Closed 2026-12-28; the delays at 143_pohn and 153_utqi and the one-band step (E2) stand as limits, and two control runs were not made.

> Results are appended TO THIS FILE, below the text.

---

## 1. The question

The two keep tests of the differenced user decide whether a satellite's products stepped: the datum test at a clock counter step of the network (card DHH), the mark test at a single-satellite mark whose products did not step (card SMK). Both were built on the sum clock c0 plus phase bias b. The phase row applies b - c0 (card SMK section 9, 2026-12-07 and 2026-12-16): as built, a harmless common move of clock and bias is refused and a move in which the two go oppositely can hide.

Read on the applied correction per signal, the mark test asks too much: its bound is a few robust sigmas of the unmarked satellites' steps, and with quiet neighbours (1.1 to 2 mm) it refuses steps that are significant and of no consequence to a user whose ionosphere-free phase row is noisier at every epoch. And a per-signal test tests each band against its own neighbours, while the position sees the two bands through the ionosphere-free combination, and a step of the geometry-free part alone goes into the user's ionosphere state.

## 2. The form `applied_iono_free`

For a marked satellite with two or more phase signals (its two highest-frequency signals are its pair, signal 1 the higher):

| quantity | reference group | refused when |
|---|---|---|
| ionosphere-free step a1 s1 + a2 s2 of the applied correction, drift-corrected | the unmarked satellites of the same constellation with the same pair, at least 4 | over k robust sigmas of the group (k as in `mark_keep_unstepped`, split over the satellite's tested quantities) **and** over the floor |
| each further signal j: s_j - s1 + kj (s1 - s2), kj = (1 - mu_j) / (1 - mu2) (nil for a pure ionosphere step) | the same, per pair and signal | the same, with its own floor |
| wide-lane step (s1 - m1) / lambda1 - (s2 - m2) / lambda2, m the per-signal medians of the unmarked satellites | | over 0.25 cycle |

- **The floor** is half the sigma of the satellite's row at that epoch in the user's own stochastic model (the modelled variance of each phase signal, elevation included): 0.5 sqrt(a1^2 sigma1^2 + a2^2 sigma2^2). With the reference files' 2 mm and elevation power 1 it is 2.98 mm / sin(el) for GPS L1/L2. Without a row sigma there is no floor. A step over the bound and under the floor is kept and counted (`kept_under_floor`).
- **No power** at a bound of half a narrow-lane cycle (half the further signal's wavelength for a further signal); **no scale** with fewer than 4 references or a zero spread; the refusals the per-signal test has (datum wide, unsettled, no history) stand.
- **A satellite with one phase signal** is tested per signal on the applied correction.
- **The datum test** reads the applied correction per signal under both `applied` and `applied_iono_free`.
- **The wide-lane line** is a constant 0.25 cycle (the hold release's quarter cycle), not `hold_release_cyc`, whose default is 0.
- The run-end line gains one line (`wide_lane`, `kept_under_floor`) under this form only, so `clock_plus_bias` stays byte-identical.

## 3. The floor, chosen at the desk (KEEP_TEST_IF_SPEC.md section 7)

Four candidates, on the 101 refusals over the bound in the 53 users of card SMK section 9:

| candidate | at 90, 30, 20, 10 deg (mm) | of the 101, kept | largest step then kept | worst effect permitted (small filter) | E1 (40 mm) and E2 (25.5 mm) at 29.4 deg |
|---|---|---|---|---|---|
| (a) one sigma | 6.0, 11.9, 17.4, 34.3 | 57 | 4.91 mm | 49.7 mm | refused |
| **(b) half a sigma** | 3.0, 6.0, 8.7, 17.2 | 57 | 4.91 mm | **24.9 mm** | refused |
| (c) one sigma at zenith | 6.0 flat | 57 | 4.91 mm | 41.6 mm | refused |
| (c2) half a sigma at zenith | 3.0 flat | 35 | 2.97 mm | 20.8 mm | refused |

The data do not separate (a), (b) and (c): no step lies between 4.91 and 104.9 mm. (b) keeps the 57 with the smallest worst case of the three. A reset does not protect against small ionosphere-free steps either: the baseline refixed the same integers after 40 of its 44 resets.

## 4. The unit cases

`tests/test_mark_keep_iono_free.cpp` (suite MarkKeepIonoFree): the bound for one tested quantity; kept; the opposite clock and bias step refused; over the bound and under the floor kept and flagged; no floor without a row sigma; no power; no scale (too few, zero spread, another signal pair); a pure ionosphere step kept within the line and refused past it; a one-band step at its ionosphere-free size; one phase signal; a third signal; the shared refusals. `tests/test_applied_correction.cpp`: the forms' names, the loader (three names, refusals), and at the engine's seams the datum test and the mark test under each form, a pure ionosphere step refused per signal and kept on the ionosphere-free step.

## 5. The runs (to do)

`KEEP_TEST_IF_SPEC.md` section 7.5: 105 runs on round 33's Release engine, all `applied_iono_free`: E1 (the opposite clock and bias step of 40 mm), E2 (+10 mm on G06 L1C at 04:41:00), E3 (BL8r4 146_harb G20 +356 L1C and +587 L2W), the 90 starts where the form changes a verdict, 12 controls; the forecast there. First, identity with the default on that engine.

## 2026-12-16, 19:22: the 105 runs (round 33 part C)

*Measure only; `keep_test_form` stays `clock_plus_bias` in every file. Engine `gnss_processor_m1216r33.exe` (sha256[:16] 2b1777d92b3f5f59, int fa9d826), checked before the first run; 105 of 105 exit 0, in `D:/GnssProcessorSupport/runs_ktf`. Each arm is its start's arm file of round 31 part C (`runs_r31/_rap_c_*`, the reference files of b68534f) with only `keep_test_form` `applied_iono_free` and the product path added; E1, E2 and E3 also replay their planted products. The full table, the arming question and the readers: `D:\GnssProcessorSupport\gates\ge_port_2026-12-06\KEEP_TEST_IF_RESULTS.md`.*

| class (section 7.5) | forecast | result | |
|---|---|---|---|
| a hold kept that as built resets (53 starts, 62 verdicts) | no hold lost at the mark; same integers; within 3 mm of the baseline after its refix | no hold lost at a kept verdict; 0 other integers; middle 0.0 cm after the refix; **143_pohn +0.95 and +0.37 cm settled** (G01 never held again in the base) | miss at 143_pohn |
| floats only (37 starts, 50 verdicts) | not restarted; within 3 mm | settled middle +0.00 cm; **153_utqi BL8hr4 +1.04, BS8hr4 +0.33 cm**; 143_utqi BS8r4 and 153_pohn BS8hr4 -0.69 cm | miss at 153_utqi |
| first lasting hold (90 starts) | the same or sooner | 78 the same, 9 sooner (143_utqi BS8r4 by 86 min), **2 later (153_utqi BS8hr4 +5.5, GS8hq0l4 +2.0 min)**, 1 never in either | miss |
| minutes over three sigmas (lost holds kept) | the same or fewer | **15.0 more, 13.5 of them at 143_pohn**; 13.5 fewer at the float-only starts | miss at 143_pohn |
| integers (all 90) | 0 other | 0 of 846,625 held link-epochs (frame-free) | met |
| controls (12) | both traces equal to the byte | 12 of 12 | met |
| E1 (clock +20, biases -20 mm) | refused, 40.0 against 3.1 and a floor of 6.1; traces equal `_rap_ACI1_154_badg` | refused, 40.00 against 3.14 and 6.08; equal to the byte | met |
| E2 (G06 L1C +10 mm) | refused; within 1 cm | refused, 25.46 against 3.14 and 6.08; **G06 held again 5.5 min later at the same integers, so the step returns: 2.1 cm off for 10 min** | miss on the position |
| E3 (G20 L1C +356, L2W +587 mm) | refused by the line; within 1 cm of `_rap_ac_BL8r4_146_harb` | refused by the line (-0.594 cycle); **first lasting hold 11.5 min later; the planted 0.6 cycle stays in the product, so G20 is never held** | miss on the position |

**What the misses say.**
- **143_pohn.** G01 at 03:47:30 (20 deg): an ionosphere-free step of 4.84 mm, over its bound of 1.99 mm and under the floor of 8.67 mm; wide lane 0.12 cycle. The hold keeps the step, which the baseline's reset removed for good. This is the one start of the 53 where the floor's latitude shows as harm (2 rows).
- **153_utqi.** Keeping the float G03 (1.33 mm) lets its ionosphere state take the step; there that path converges more slowly than a restart.
- **E2.** A one-band step under a tenth of a cycle comes back with the next fix. Refusing buys only the float window. No form of the keep test protects against it, and the hold release and post-fit phase test stay silent there too.
- **E3.** The yardstick was wrong: the plant is a lasting product offset, not one step. The run comes within 1.2 cm of the reference from minute 48 and settles equal.

**The arming question for the author** (KEEP_TEST_IF_RESULTS.md section 1):
- **What the form gives:** the as-built test's cost goes (112 refusals that the user's states take, 0 integers moved, 9 starts sooner), and E1 is caught.
- **What it costs:** one start pays up to 1 cm at a low held satellite whose step the floor permits, and one site holds a few minutes later.
- **Not run:** E2 under `clock_plus_bias`, and E3 without the line.

## 2026-12-17, about 14:00: armed in the reference files

**Armed.** `network.closed_loop.keep_test_form` = `applied_iono_free` in the 14 reference files that arm the two keep
tests (`mark_keep_unstepped` and `datum_change_keep_holds`): golden_field_refound, golden_sim_refound, golden_field_gps_refound, golden_sim_gps_refound and the day files
golden_field_n143..n147_refound and golden_field_gps_n143..n147_refound,
through the manifest and the generator (branch `arm/four-2026-12-17`). The frozen and BeiDou lineages, which arm neither test, and the loader default
(`clock_plus_bias`) are unchanged. No code changes. The ledger row goes from UNVALIDATED to ARMED.

By the author's words, "Yes, all four" (2026-12-17, 12:51, relayed by the managing session), in answer to
`D:/GnssProcessorSupport/gates/FOR_THE_AUTHOR_1217.md`, decision 1. The same answer armed, on the same branch, station BOR100POL out of the networks (card
[RPF](../../../cards/raim-qc/RPF-RECEIVER-PHASE-FAULTS.md)), and `processing.ssr_max_age_s` 20 and
`estimation.cycle_slip.windup_restart_refloat` for the built-in user (card [U1S2](../../../cards/user-ar/U1S2-OUTAGE-IS-A-LONG-SKIP.md)).

**Verified by** the 105 runs of the heading of 2026-12-16, 19:22 (round 33 part C, m1216r33, sha256[:16]
2b1777d92b3f5f59; `D:/GnssProcessorSupport/runs_ktf`; `KEEP_TEST_IF_RESULTS.md`):

| | result |
|---|---|
| the 90 baseline starts where the form changes a verdict | 9 hold sooner (143_utqi BS8r4 by 86 min), 78 the same, 2 later (153_utqi by 2.0 and 5.5 min), 1 never in either |
| held link-epochs at another integer | 0 of 846,625 |
| the 170 verdicts at those starts | all as forecast |
| the 12 controls | equal to the byte |
| E1, the opposite clock and bias step | refused, 40.00 mm against a bound of 3.14 and a floor of 6.08 |

**Left to do.** 143_pohn: a kept low hold carries a 4.84 mm step under its floor (+0.95 and +0.37 cm settled). 153_utqi:
2.0 and 5.5 min later, BL8hr4 1.04 cm worse. E2: a one-band step under a tenth of a cycle returns through the refix,
which no form of the test sees. Not run: E2 under `clock_plus_bias`, E3 without the wide-lane line. The rows of record
move at the rerun of 2026-12-17 (`gates/ge_port_2026-12-06/RERUN_PLAN_1216.md`), at the 90 starts where a verdict
changes.

The proof that nothing else moved: every file of `config/golden` compared before and after
(`D:/GnssProcessorSupport/gates/arm_four_2026-12-17/diff20.txt`): the 14 files differ by the three keys and, in
the 12 field files, by BOR100POL alone (every other station equal); the frozen lineages, the BeiDou lineage and the
retired files are byte-equal. Verifies: `scripts/docs_record.py verify`, `scripts/make_golden_config.py --verify`,
`scripts/config_posture_check.py --verify-loader` and `tests/support/gen_config_dump.py --check`.
