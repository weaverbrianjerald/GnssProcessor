# LLO: the user's loss-of-lock reset at an epoch with one band

**STATUS**

- **id:** LLO
- **topic:** slip
- **status:** closed
- **summary:** The user's slip detector reads a satellite's loss-of-lock bits only at an epoch where it can form a wide-lane pair. At a one-band epoch the ambiguity goes on across a reported break. The key `estimation.cycle_slip.lli_one_band_reset` (default off) makes such a bit reset the ambiguity. Written 2026-12-06, built in merge round 25 (engine m1207r25), run 2026-12-07 on five days and on three held-out ones: no integer changes, no harm, one pre-set bar missed on both. Armed 2026-12-22 in the 14 reference files (section 8).
- **dates in the text:** 2026-12-06, 2026-12-07
- **knobs / posture:** `estimation.cycle_slip.lli_one_band_reset`, default false; true in the 14 reference files since 2026-12-22.
- **code:** `src/core/slip/MwSlipDetectorEpoch.cpp` (`collectLaneSamples_`, `resetOnOneBandLockLoss_`), `include/slip/MwSlipDetector.hpp` (`applyUserLockLossScope`, `drainOneBandLockLosses`), the owners `src/core/realtime/RealTimeEngineSlipQc.cpp` and `src/core/slip/CycleSlipDetection.cpp`; `tests/test_mw_one_band_lock_loss.cpp`. Branch `slip/one-band-lock-loss-2026-12-06`.
- **run dirs:** `D:/GnssProcessorSupport/runs_ge/_rap_GL5wlto_*`, `_rap_GS5wlto_*`, `_rap_GL5wos_*` and `D:/GnssProcessorSupport/runs_gps/_rap_BA24slo_*`; the plan `D:/GnssProcessorSupport/gates/ge_port_2026-12-06/ROUND25_ARMS.md`, the reading `ROW.md` section 35 there. The held-out days: `D:/GnssProcessorSupport/runs_ge/_rap_HLo_*` and `_rap_HSo_*`; plan and reading in `HELD_OUT_DAYS.md` there. The evidence before them: `D:/GnssProcessorSupport/gates/ge_port_2026-12-06/ROW.md` section 24 ("Beside the order"), `grade_oneband.txt`; the network counts: `D:/GnssProcessorSupport/gates/merge_1207r25/tools/net_oneband.py` and `net_oneband_rev.py`.
- **source:** found beside the rows of card [LLT](LLT-LOCK-LOSS-ON-TAKEN-SIGNALS.md); the managing session's order AC of 2026-12-06.

**Outcome.** Closed 2026-12-28. At an epoch with one band the user ignores a satellite's loss-of-lock bit, and the ambiguity goes on across it: 70 times in the 85 long two-system starts, at least 28 of them real slips. With the key the bit resets the ambiguity. Six of seven readings pass, on five days and on three held-out ones: no integer changes, no start moves by more than 0.015 cm. One misses its bar: the slant ionosphere still steps, by what that epoch's code alone gives. Armed 2026-12-22 on the author's word on defect fixes; a false bit on a high held satellite is looked for in every rerun of the record. The network does not have the defect.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The defect

`MwSlipDetector::collectLaneSamples_` forms the satellite's wide-lane pairs and returns when there is none. The loss-of-lock bits were
acted on after that point. A pair needs code and phase on two bands, so a satellite whose second band is missing for an epoch had its
bit ignored at that epoch (standing invariant 1: a stiff quantity without its event response).

Measured on the 85 long two-system user starts of 2026 days 143 to 147:

| satellite-epochs with a bit on a taken signal and one band | 209 |
|---|---|
| the ambiguity starts new for another reason (the reader's rule) | 84 |
| it comes after a gap, so the filter had dropped the ambiguity and starts it new | 55 |
| **it goes on from the epoch before** | **70** |
| of those, fixed to an integer | 10 |

The reader first gave 125 for the last two classes together. The 70 lie at 24 of the 85 starts:

| day | starts |
|---|---|
| 143 | ascg, badg, chti, scrz |
| 144 | ascg, badg, chti, quin, scrz |
| 145 | arht, ascg, badg, chti, quin, scrz |
| 146 | ascg, badg, chti, quin, scrz |
| 147 | arht, ascg, chti, scrz |

The ten fixed: 143_ascg G20, 143_badg G14, 144_ascg G20, 145_arht G08, 145_ascg G20 (three), 146_ascg G20 (three).

**143_badg G14, 02:27:30.** L2W is missing for one epoch and L1C is flagged. L1C is fixed, so the slant ionosphere takes up the slip
(5.23 to 4.69 m). At 02:28:00 L2W is back, and the wide-lane test finds the step and resets both. The position error is 2.81 cm at that
epoch and 2.53 cm on either side: the slant ionosphere is loose enough to absorb most of it.

Card [USL](../../../cards/user-ar/USL-USER-SINGLE-BAND-L1-SLIP.md) is the same carriage without a bit (a slip on one band that the receiver does not
report). This key does not act there.

## 2. The key

`estimation.cycle_slip.lli_one_band_reset` (bool, default false). With it, at an epoch where the satellite has no wide-lane pair:

- **The trigger:** a bit of `lli_slip_mask` on a phase the filter observes at that epoch. A bit on a phase missing at that epoch does
  nothing: the filter drops the ambiguity of a phase at the first epoch it does not observe it, so there is none to reset.
- **The response:** every phase ambiguity the filter observes on the satellite is reset, never repaired. With one band that is one
  ambiguity; with two phases and one code missing it is both, as at an epoch with a pair.
- **The event:** one log line each ("Loss of lock at a one-band epoch: G14 L1C, ambiguity reset (sigma before 0.00005 m)", or "no
  ambiguity in the filter"), and a run-end line with the satellite-epochs, those with an ambiguity the filter carried, and the signals.
  Both appear only with the key on.

The key does not depend on `lli_taken_signals_only`, whose counters it leaves as they are. The network's detectors never read it.

**When the second band returns.** Its ambiguity starts new with the key and without it. The wide-lane arc is kept through the epoch (it
restarts after a gap of 120 s), so the first sample after the return is tested, and a step found there resets both ambiguities as before.

**The cost to look for.** At a bit that is no slip, the user loses a right integer on the remaining band. The second band is no help
before it returns, so the pair has to converge again.

## 3. Pre-registered reading of the rows

Base: the long two-system starts of the combined row (GL5w) and its simulator (GL5ws). The arm is the base plus the key.

1. The run-end counts over the 85 starts: 209 satellite-epochs, 70 with an ambiguity the filter carried. They are read from the
   observation files there and by the engine here; a difference is explained first.
2. **What must not move:** the other 61 starts and the simulator (its files carry no bit) have every CSV identical to the base, byte for
   byte. A difference there is a defect of the build.
3. At 143_badg G14, 02:27:30, the slant ionosphere no longer takes up the step.
4. The 24 starts: no start worse in settled position, first lasting hold or hold share because of such a reset. For each of the 70 the
   geometry-free phase across the epochs with both bands says whether the bit was a slip; a right integer lost to a false bit is counted.
5. No wrong hold more than the base. The expected gain in position is small (section 1).

## 4. The network side: not hit (read 2026-12-06, no code)

The network's refloat does not go through the detector: `SlipQc.cpp:887` refloats each flagged modelled signal at any number of bands,
and the detector's own loss-of-lock results are skipped (`PassASlipScan.cpp:246`). Counted on two 6 h field runs:

| run | one-band rows | with the bit | refloated | no event |
|---|---|---|---|---|
| `_rap_GEB_n143_6` | 685 | 42 | 25 | 17 |
| `_rap_GEB_n146_6` | 672 | 50 | 29 | 21 |

None of the 38 without an event had an ambiguity of that signal at the epoch before. One trace is left: the detector's one-epoch memory of
the flagged bands, which the common-band scope reads, is not set at a one-band epoch. No narrowed verdict followed within three epochs.

## 5. Result of 2026-12-07: what the 70 carried epochs are

Counted on the base runs, before any run of the key, by a second reader of the observation files and the users' traces
(`D:/GnssProcessorSupport/gates/ge_port_2026-12-06/next_tools/oneband.py`; `ROUND25_ARMS.md` section 1 there). The base is the long
two-system starts of the files armed at d12d4e3 (row GL5wlt: the combined row of section 3 plus `lli_taken_signals_only`).

The 209 satellite-epochs, the 70 carried ones and the 24 starts of section 1 are confirmed. Two of its figures are replaced.

**At least 28 of the 70 are real slips; section 1 knew of one.** The measure is the carried ambiguity's phase innovation at the epoch
(`next_tools/oneband_cases.py`):

| the 70 carried epochs | count |
|---|---|
| **a slip:** over half a cycle of L1 (9.5 cm) and at least three times the largest of the ten epochs before | **28** |
| of those, more than 1 m into the slant ionosphere at that epoch | 12 |
| no slip: under half a cycle of L1 | 31 |
| not to be told | 11 |

The 28 jump by 0.17 to 26.8 m; their median step in the slant ionosphere is 0.62 m. The largest are 147_arht G08 (26.8 m), 145_arht G08
and 146_quin G08 (8.8 m each).

**On this base 12 of the 70 carry a fixed integer, not ten.** 143_scrz G28 is added, at two epochs: with `lli_taken_signals_only` it stays
held until then. The 12 are seven episodes:

| start | satellite | epochs | a slip? |
|---|---|---|---|
| 143_ascg | G20 | 02:46:30 | no |
| 144_ascg | G20 | 02:42:30 | no |
| 145_ascg | G20 | 02:38:00, 02:38:30, 02:39:00 | no |
| 146_ascg | G20 | 02:33:30, 02:34:00, 02:34:30 | no |
| 143_badg | G14 | 02:27:30 | yes, 0.54 m |
| 143_scrz | G28 | 02:32:30, 02:33:00 | yes, 0.23 and 2.15 m |
| 145_arht | G08 | 05:37:30 | yes, 8.80 m |

The bit is right about as often as it is wrong, and the defect is larger than section 1 says. The position still hardly sees it: the slant
ionosphere takes the slip up, and 63 of the 70 are under 20 degrees. The search takes no satellite under 20 degrees, so none of the seven
can be fixed again, with the key or without it: the key can cost nine epochs of a right integer on one low L1 row (the eight above, and one
more at 144_ascg), and can spare four of a wrong one.

Section 3's readings stand, with 12 fixed epochs for ten. `ROUND25_ARMS.md` section 3 adds what each reading must give on this base.

## 6. Result of 2026-12-07: the key on

**No stop and no harm. Six of the seven readings pass, one misses its bar. Not armed (decision S24 of the managing session): the author's
question.** Prepared on the branch `arm/ge-user-oneband-2026-12-07`.

259 runs on engine m1207r25 (`D:/GnssProcessorSupport/gates/ge_port_2026-12-06/ROW.md` section 35): the key alone on the two-system base
(GL5wlto, GS5wlto: 85 field starts of 5 h and 85 of 3 h) and on the GPS-only row (BA24slo, 85 starts), with two simulator starts each. The
seven readings were written before the runs (`ROUND25_ARMS.md` section 3); the figures below are the two-system rows'.

| reading | verdict | read |
|---|---|---|
| 1. the key acts | passes | 5 h: 209 events, 70 carried; 3 h: 127 and 44; event by event those of the observation files |
| 2. nothing else moves | passes | 61, 68 and both simulator starts identical in every CSV; the others up to their first event |
| **3. the slip stays out of the ionosphere** | **misses** | below |
| 4. the fixed cases | passes | 12 of 12 reset; no other satellite leaves the held set |
| 5. integers | passes | 10,616 and 7,134 pairs held in common, all equal |
| 6. no harm | passes | no first lasting hold moves; settled 1.52 cm, unmoved; the largest change at any start 0.015 cm |
| 7. right holds | passes | the two satellites that are ever held again come back at the same epoch |

The GPS-only row passes the same six.

**Reading 3, the missed bar.** Asked: a step of the slant ionosphere under 0.2 m at three fixed slips, and at most two of the 28 slips over
1 m.

| | without the key | with it |
|---|---|---|
| the three fixed slips (143_badg G14, 143_scrz G28, 145_arht G08), m | 0.54, 2.14, 8.80 | 0.02, 0.74, 2.24 |
| of the 28 slips, over 1 m | 12 | 6 |
| the 28 slips: median, largest, m | 0.62, 26.8 | 0.49, 3.7 |
| **the 31 false bits: median, largest, m** | 0.05, 0.5 | **0.19, 0.8** |

- **The step that remains is the epoch's own code, not the slip** (correlation 0.97). The reset frees the one phase, so the one code row moves
  the ionosphere, by about a third of its innovation. These satellites stand at 10 to 29 degrees, where the code is off by 1 to 3 m; at the
  two largest it is off by over 9 m.
- **The price is at the false bits:** 0.19 m in place of 0.05, for that epoch.
- Three minutes after a slip the ionosphere is equally far off with the key and without it.

The variant that leaves the satellite's rows out at such an epoch is not built: by the traces it only moves the step to the next epoch
(`ONE_BAND_VARIANT.md` in the same folder, a desk opinion). The bar should have read 0.2 m after taking off what the epoch's code alone does,
which the key would pass at all but one of the 28 slips (0.22 m); that is written after the result, so the miss stands.

**To do.** A false bit on a high, held satellite would cost the most. None occurred in the five days: the highest carried event stands at 29
degrees, the highest fixed one at 16.

## 7. Result of 2026-12-07: three held-out days

**The same on days 153 to 155, which no choice of keys had used: no stop and no harm, six readings pass, reading 3 misses its bar. The to-do
of section 6 stays open.**

102 runs on engine m1207r25 (`D:/GnssProcessorSupport/gates/ge_port_2026-12-06/HELD_OUT_DAYS.md`: plan in section 7, written before these
runs; results, part 5): the key alone on the two-system base of those days, 51 starts of 5 h (HLo) and 51 of 3 h (HSo).

| | 5 h | 3 h |
|---|---|---|
| events; carried, as counted from the files before the runs | 136; 36 at 13 starts | 77; 11 at 6 starts |
| starts identical in every CSV | 38 | 45 |
| pairs held in common, all equal | 5,758 | 4,091 |
| first lasting holds that move | 0 | 0 |
| **true slips: over 1 m without the key, with it** | 2, **1** of 8 | 2, **1** of 3 |
| their step, median and largest, m | 0.86, 7.06 to 0.49, 1.02 | 3.42, 7.06 to 0.51, 1.02 |
| false bits: step, median and largest, m | 26: 0.08, 1.9 to 0.26, 2.1 | 7: 0.12, 1.8 to 0.29, 2.1 |

- No start's settled error, or error in hours 3 to 5, moves by over 0.005 cm.
- **Reading 3 misses its old bar** (over 1 m at two in 28 at most; here one in eight). As on the five days, the step that remains is the
  epoch's code: 0.33 of its innovation, correlation 0.99.
- **The price at the false bits is a little higher than on the five days:** 0.26 m in place of 0.08 (there 0.19 in place of 0.05).
- **The to-do is not answered.** The files hold no false bit on a held satellite above 20 degrees. The three on a held satellite are one setting
  satellite at 13 degrees (155_ascg G20); its reset moves no position.

## 8. Armed 2026-12-22, evening

`estimation.cycle_slip.lli_one_band_reset` is true in the 14 GPS and Galileo and GPS-only reference files since this date, by the author's standing word on defect fixes of 2026-12-22, about 11:55, relayed by the managing session: "In general, I think a defect fix needs to be activated when we confirm it is helpful, or addresses the case it meant to fix. I'm tired of spending so much time and effort to 'forget' our past fixes!". The proof is in sections 6 and 7. The key acts in the user's slip detector: the built-in user, the receivers, and the receiver that tests a station under proof (one proof on the record, MAJU on day 147, where nothing moves). With two systems no first lasting hold moves; with GPS alone one start comes 2.5 minutes sooner.

- **Known cost, at a bit that is no slip:** the slant ionosphere is off by 0.19 m in place of 0.05 at that epoch, 0.29 in place of 0.09 after 30 s and 0.34 in place of 0.15 after three minutes.
- **An earlier decision is lifted:** S30 of 2026-12-07 (the managing session of that week: no harm and no gain measured). The author's sentence lifts it, because the key addresses the case it was built for.
- **Expected in the rerun of the record:** the products of all 18 networks identical; 63 of the 312 two-system starts and 61 of the 312 with GPS alone carry such a bit, 16 of the latter at a held satellite; none on the simulator. The rerun must order the GPS-only receivers by name, because no network's product is new.
- **Bar missed as written:** reading 3. The step that remains at a true slip is the epoch's own code.
- **Still to do:** a false bit on a high, held satellite has not occurred in the eight days. It is looked for in every rerun of the record.
