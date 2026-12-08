# PST: a slip test on L2W against L2C

**STATUS**

- **id:** PST
- **topic:** slip
- **status:** open
- **summary:** GPS L2W and L2C are phases of one carrier, so their difference does not move while both are tracked. When it
  steps by the bound or more from one epoch to the next, the user resets the satellite's L1C and L2W. Key
  `estimation.cycle_slip.pair_step_cyc` (cycles; 0.35 in the field reference files, loader default 0: off).
- **source:** the managing session's order of 2026-12-07; the specification
  `D:/GnssProcessorSupport/gates/ge_port_2026-12-06/PAIR_SLIP_SPEC.md`, the study `PAIR_SLIP.md` beside it.

**Outcome.** Run at 0.35 cycle and armed in the field reference files of both lineages, 2026-12-07. It closes the one event it is
written for, 145_bake at 03:37:00, where four satellites break by 0.4 to 1.0 cycle unseen by the slip tests: the largest error
goes from 27 to 3 cm. Elsewhere it does no harm. A GPS-only user converges anew there, with a larger error that is stated.
The simulator has no L2C. Open: 1 s data, where the noise of the difference was not read.

## 2026-12-07: the key, the code and the unit cases

**Why.** The wide-lane test needs the code and the geometry-free test a quiet ionosphere. A break of one cycle, or half of
one, in a rough ionosphere passes both. Range, clocks, ionosphere and wind-up are the same in L2W and L2C, so there it shows.

**The test.** For every GPS satellite whose L1C and L2W the user takes, at every epoch:

    step = (L2W - L2C) now - (L2W - L2C) at the epoch before        (cycles; L2C is L2S, L2L or L2X)

| case | what happens |
|---|---|
| no epoch before, a gap, a phase missing in between, another L2C signal | an opening: not tested, tested from the next epoch |
| a loss-of-lock bit (`lli_slip_mask`) on L1C, L2W or L2C | not tested; the next epoch is tested against this one |
| after a reset | tested as usual: a break that comes back resets again |

**The response.** The geometry-free test's: L1C and L2W are reset, every satellite having been tested first. The arcs of the
other tests stay.

**Where.** The test is `slip/PairStepDetector`; a pair of phases is one row of its table `kPairSteps`, and another pair (L1C
against L1W, section 7 of the specification) would be one more row and its key. The response is `testPairSteps_` in
`src/core/realtime/RealTimeEngineSlipQc.cpp`. What a test's resets met, and the held set after them, is
`slip/SlipResetWatch`, which the geometry-free test now uses too, with its log lines unchanged.

**What the engine cannot tell as the specification has it.**

- The gap flag does not mark an epoch that ended before the slip tests (no models, the corrections gate). The detector
  compares times itself and opens anew there.
- An epoch at which the user leaves the satellite out (no stream record, the gross-error test) counts as a missing phase,
  though the file has it.
- A loss-of-lock bit on L1C or L2W is answered by the lock-loss reset only where the satellite has its two codes, or with
  `lli_one_band_reset`.

**Real time.** Served: the engine fills every signal's raw phase the same way from RINEX, RTCM and SBF. Unvalidated at 1 s,
where the noise of the difference was not read. An RTCM stream carries the loss-of-lock bit only with
`realtime.msm_lli_from_locktime`. Post-processing PPP does not read the key, as it does not read `gf_jump_m`.

**Unit cases.** `tests/test_pair_step_detector.cpp`, `tests/test_pair_step_engine.cpp`, `tests/test_slip_reset_watch.cpp`.

**Reading rule.** Section 5 of the specification, written before any run. Section 4 has the three starts to check the engine
against before anything is read.

## 2026-12-07: the runs

The key at 0.35 alone against the reference files as armed (worker engine at d11226f), read by sections 5 and 8 of the
specification. Full result: `D:/GnssProcessorSupport/gates/ge_port_2026-12-06/ROUND28_RESULTS.md`, sections "c", "c, GPS-only" and "a and c together".

| | GPS + Galileo, 312 starts | GPS-only, 105 starts |
|---|---|---|
| resets at the predicted epoch | 404 of 404 in the four rows; 20 receivers never used: as predicted | 114 of 114 |
| wrong integers | none in 2,255 arcs | none in 220 arcs |
| first lasting hold | none later by over 5 min | one 1 min later |
| settled error | worst +0.21 cm, best -0.61 (145_bake apart) | worst +0.21, best -0.37 |
| starts under 4 held at the end | as the base | as the base |

**145_bake**, base to key:

| | largest error, cm | epochs over 3 stated sigmas, 03:37 to 04:37 |
|---|---|---|
| GPS + Galileo, 3 h | 26.7 to 3.1 | 58.3 to 0 % |
| GPS + Galileo, 5 h | 27.1 to 3.6 | 60.8 to 0 % |
| GPS-only, 3 h | 79 to 124 | 5.0 to 0 % |
| GPS-only, 5 h | 108 to 120 | 52.5 to 1.7 % |

With GPS alone most satellites start anew, so the error grows for some minutes, but it is stated: 67 cm at the peak, where the
base states 12 (5 h).

**Together with the other key of round 28** (the newcomer settle test of card WLN and the pair step of card PST; engine m1207r28,
394 starts): no wrong integer, no first hold later than the base's, settled error worse by at most 0.18 cm. At the 17 starts
where both act, all 560 arcs are on the integers each key holds alone. No satellite the pair step resets is refused by the
newcomer test: the one reads GPS, the other Galileo.

## 2026-12-07, after the arming: the GPS-only cost at 145_bake, corrected

**The 79 cm in the table above is not the base's worst.** It is the largest from 03:37:00 on, the window section 5a of the
specification set for the storm. The GPS-only 3 h start reads 93 cm without the key at 03:33:30, stated as 19:

| GPS-only | largest error, cm: without the key, with it | stated there |
|---|---|---|
| 3 h | **93** to 124 | **19** to 69 |
| 5 h | 108 to 120 | 12 to 67 |

- **The pair step was right at all 44 resets.** At each L2W broke, and L1C, L2C and L5 did not.
- **The jump at 03:37:00 is that large because of the geometry-free test** (`gf_jump_m`). It wrongly resets a fifth satellite,
  G28, at the same epoch. Three are left, too few for a position. This is read from the files, not yet tested by a run.

Full reading: `D:/GnssProcessorSupport/gates/ge_port_2026-12-06/PAIR_STEP_GPS_ONLY.md`.
