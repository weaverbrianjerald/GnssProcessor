# LLT: the user's loss-of-lock reset counts only the signals the user takes

**STATUS**

- **id:** LLT
- **topic:** slip
- **status:** closed
- **summary:** A loss-of-lock bit on a signal the user does not take (Galileo E6 under an E1 / E5a user, for example) resets every phase ambiguity of that satellite in the user's filter. The key `estimation.cycle_slip.lli_taken_signals_only` (default off) makes only the bits on signals taken count. Built and armed 2026-12-06 in the GPS + Galileo reference files, 2026-12-07 in the GPS-only ones; the results are in the key's ledger row.
- **dates in the text:** 2026-12-06
- **knobs / posture:** `estimation.cycle_slip.lli_taken_signals_only`, default false; true in the 14 reference files (GPS + Galileo since 2026-12-06, GPS-only since 2026-12-07, there with the wide-lane settle test).
- **code:** `src/core/slip/MwSlipDetectorPairs.cpp` (`phaseLockLossCounts_`), `src/core/slip/MwSlipDetectorEpoch.cpp` (`noteTakenPhases_`, `noteLockLossScope_`, the two band memories), `include/slip/MwSlipDetector.hpp` (`applyUserLockLossScope`), the owners `src/core/realtime/RealTimeEngineInit.cpp` and `src/core/slip/CycleSlipManager.cpp`; `tests/test_mw_taken_lock_loss.cpp`. Branch `slip/untaken-lock-loss-2026-12-06`.
- **run dirs:** none of this card. The evidence: `D:/GnssProcessorSupport/gates/ge_port_2026-12-06/ROW.md` section 19, `grade_lli.txt`, `grade_dav1gf.txt`.
- **source:** found by the wet-delay rows of the GPS and Galileo port (order P); the managing session's order U of 2026-12-06.

**Outcome.** Closed 2026-12-28. Over the 85 long two-system starts, 576 satellite-epochs carry a loss-of-lock bit only on signals the user does not take, and 151 of them end a hold; at DAV1 on day 146 of 2026 the position is 3.2 m off for one epoch. With the key on, such a bit resets nothing; a bit on a signal taken resets the satellite as before. The network's detectors never read the key. Run 2026-12-06 on 85 field starts of 5 h and 85 of 3 h: holds ended by a bit on a signal not taken go from 154 to 0, DAV1's epoch from 3.24 m to 0.45 cm, medians unmoved. Armed 2026-12-06 and 12-07; the one-band case is card LLO.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The defect

The observation carries the loss-of-lock indicator of every signal in the file. `MwSlipDetector::hasAnyPhaseLockLoss` counted a
bit on any of them, and the detector then scheduled a reset of every phase of the satellite. A break on a signal the filter does
not use says nothing about the ambiguities it does use: each tracking loop loses lock on its own.

Measured on the 85 long two-system user starts of 2026 days 143 to 147 (row GL4w):

| loss-of-lock bit | satellite-epochs | end a hold |
|---|---|---|
| on a signal taken | 2,665 | not counted |
| only on signals not taken | 576 | 151 |

By signal: E6 (L6X 187, L6B 114), E5a+b (L8Q 40, L8X 36), E5b (L7X 17, with L8X 19), GPS L2C (L2L 40, L2X 35, with L5X 19, L2S 14),
L5 (L5Q 26, L5X 6). The holds ended: DAV1 87, KOKB 23, HARB 22, POHN 16, three other receivers one each.

At DAV1 on day 146, 03:27:00, the receiver loses all GPS phase. Galileo E1 and E5a run on smoothly, but E6 is flagged, so Galileo is
reset with GPS and the position rests on code for that epoch.

## 2. The key

`estimation.cycle_slip.lli_taken_signals_only` (bool, default false). With it, an indicator counts only when its phase is one the
user takes on that satellite. One test serves the reset decision, the combined (ionosphere-free) path and both band memories.

**Taken** means: the filter has observed the phase on the satellite at some epoch so far (both members of an ionosphere-free label),
or a wide-lane pair of the epoch uses it. The list is never shortened. A phase left out for some epochs (its phase bias missing from
the stream, for example) keeps its ambiguity, and a break during that time must still reset it: a decoupled quantity is re-validated
when it is reconnected (standing invariants 1 and 7).

**What stays.** A bit on a taken signal resets every phase of the satellite, as before. `lli_slip_mask` still decides which bits count.

**Who reads it.** The owners that serve a user ask for it once, at construction: the real-time engine (with it the closed-loop
consumer) and `CycleSlipManager`. The network's station detectors do not, so the key cannot reach the network.

**The event.** One log line for each satellite passed over ("Loss of lock on a signal not taken: E07 L6X, no reset"), and a run-end
line with the satellite-epochs reset and passed over, the latter by signal. Both appear only with the key on.

## 3. Pre-registered reading of the rows

1. The run-end counts of the long field starts agree with the 576 and 2,665 of section 1. They are read from the observation files
   there and by the engine here; a difference is explained first.
2. 146_dav1 at 03:27:00: no metre-level epoch.
3. Field: no start worse in settled position, first lasting hold or hold share because of a satellite passed over. Every such
   satellite is looked at for a slip the detector missed: the wide lane and the geometry-free phase across the epoch.
4. Simulator against truth: no wrong hold more than the base row. If its files carry no bit on a signal not taken, the rows are
   identical and that is the reading.

## 4. The network side: not hit (read 2026-12-06, no code)

**In the reference files a bit on a signal the network does not model cannot drop or refloat a modelled arc.** Five 6 h field runs
(`runs_ge/_rap_GEB_n143_6` to `n147_6`): 2,520 loss-of-lock verdicts, 885 of them only on signals not modelled, and none of the 885
led to a refloat for loss of lock. The simulator's files carry no bit.

| reader of the bits | what a bit on a signal not modelled does |
|---|---|
| the refloat (`SlipQc.cpp:887`) | nothing: it refloats the ambiguity of the flagged signal alone, and there is none |
| the common-band scope (`CommonBandScope.cpp:262`) | nothing: signals are compared by full name (L2X is not L2W), so no live band is flagged and the verdict restricts nothing; it adds an event row and a count of `n_cb_lli_verdicts` |
| the detector's reset list (`PassASlipScan.cpp:246`) | nothing: a loss-of-lock result names no signal pair and is skipped |
| the station's credibility (`RawObservables.cpp:456`) | counts as one of the station's bits; a station with too many needs a second witness before a bit on a modelled signal acts. No bit was refused in the five runs |
| the wide-lane detector | leaves the satellite's wide lanes untested at that epoch; they are tested at the next. 885 satellite-epochs, about 0.03 % |

The exception is not in any reference file: with `network.cycle_slip.datum_station_detect` on the legacy pivot datum, a bit on any phase
at the datum station re-references the satellite in the whole network (`SlipQc.cpp:878`).
