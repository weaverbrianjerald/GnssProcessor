# KTF: what the user's two keep tests read (the keep-test form)

**STATUS**

- **id:** KTF
- **topic:** user-ar
- **status:** open
- **summary:** Pre-registered 2026-12-16 on the managing session's order. The user's datum test (card DHH) and mark test (card SMK) were built on clock plus phase bias; the phase row applies the bias less the clock. One setting, `network.closed_loop.keep_test_form`, names what both read: `clock_plus_bias` (default, as built), `applied`, `applied_iono_free`. The last tests a marked satellite's pair on the ionosphere-free step of the applied correction, with a floor from the user's own stochastic model, and on its wide-lane step. Built default off; no run yet.
- **dates:** 2026-12-16 (pre-registered and built; the design and its floor table in `KEEP_TEST_IF_SPEC.md`, written before any run of the form).
- **knobs / posture:** `network.closed_loop.keep_test_form` (default `clock_plus_bias`, byte-identical; any other value is refused at load); replaces the boolean `network.closed_loop.keep_tests_applied_correction` (2026-12-07, armed nowhere). Armed in no file. Read by the consumer engine only, and only where `datum_change_keep_holds` or `mark_keep_unstepped` is armed.
- **code:** `include/realtime/AppliedCorrection.hpp` (the form, its names, the correction each form reads), `include/realtime/MarkKeep.hpp` and `src/core/realtime/MarkKeep.cpp` (`decideMarkKeepIonoFree`, the refusal `wide_lane`), `src/core/realtime/RealTimeEngineSsrBreaks.cpp` (both seams), `include/config/NetworkConfigTypes.hpp` and the loader; branch `user/keep-test-form-2026-12-16`.
- **run dirs:** none yet. The plan: `D:\GnssProcessorSupport\gates\ge_port_2026-12-06\KEEP_TEST_IF_SPEC.md` section 7.5, the list `b8_out\kif_plan.csv`.
- **source:** the managing session's orders of 2026-12-16 (the specification, then "Three changes, then the code"); `KEEP_TEST_IF_SPEC.md` sections 1 to 7; the 53 users of card [SMK](SMK-SINGLE-SATELLITE-MARK-KEEP.md) section 9; cards [DHH](DHH-DATUM-HANDOVER-HOLDS.md) and [SMK](SMK-SINGLE-SATELLITE-MARK-KEEP.md).

**Outcome.** Built, unit-tested, not yet run. Per signal on the applied correction, the mark test refuses steps of a millimetre or two that the user's phase noise covers (the 47 verdicts turned from kept to refused at the desk have ionosphere-free steps of 1.8 mm at most), and it asks of each band separately what the position sees only through the ionosphere-free combination. The `applied_iono_free` form tests that combination, refuses a step only over both its null's bound and half the row's sigma, and keeps the wide lane honest with a line at 0.25 cycle. Section 7.5's 105 runs decide; arming is the author's.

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
