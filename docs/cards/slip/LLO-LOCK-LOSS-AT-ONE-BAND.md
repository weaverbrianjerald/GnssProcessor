# LLO: the user's loss-of-lock reset at an epoch with one band

**STATUS**

- **id:** LLO
- **topic:** slip
- **status:** open
- **summary:** The user's slip detector reads a satellite's loss-of-lock bits only at an epoch where it can form a wide-lane pair. At a one-band epoch the ambiguity goes on across a reported break. The key `estimation.cycle_slip.lli_one_band_reset` (default off) makes such a bit reset the ambiguity. Written 2026-12-06, armed nowhere; not built, not run.
- **dates in the text:** 2026-12-06
- **knobs / posture:** `estimation.cycle_slip.lli_one_band_reset`, default false, in no reference file.
- **code:** `src/core/slip/MwSlipDetectorEpoch.cpp` (`collectLaneSamples_`, `resetOnOneBandLockLoss_`), `include/slip/MwSlipDetector.hpp` (`applyUserLockLossScope`, `drainOneBandLockLosses`), the owners `src/core/realtime/RealTimeEngineSlipQc.cpp` and `src/core/slip/CycleSlipDetection.cpp`; `tests/test_mw_one_band_lock_loss.cpp`. Branch `slip/one-band-lock-loss-2026-12-06`.
- **run dirs:** none of this card. The evidence: `D:/GnssProcessorSupport/gates/ge_port_2026-12-06/ROW.md` section 24 ("Beside the order"), `grade_oneband.txt`; the network counts: `D:/GnssProcessorSupport/gates/merge_1207r25/tools/net_oneband.py` and `net_oneband_rev.py`.
- **source:** found beside the rows of card [LLT](LLT-LOCK-LOSS-ON-TAKEN-SIGNALS.md); the managing session's order AC of 2026-12-06.

**Outcome.** Open. Over the 85 long two-system starts, 209 satellite-epochs carry a loss-of-lock bit on a taken signal where the satellite has one band. In 70 of them the ambiguity goes on from the epoch before, 10 times as a fixed integer; at BADG on day 143 a real slip of G14 goes into the slant ionosphere. With the key on, the bit resets the ambiguity. The network does not have the defect. Code and unit cases are written; nothing is built or run.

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

Card [USL](../user-ar/USL-USER-SINGLE-BAND-L1-SLIP.md) is the same carriage without a bit (a slip on one band that the receiver does not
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
