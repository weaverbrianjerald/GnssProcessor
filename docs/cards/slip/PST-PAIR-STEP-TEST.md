# PST: a slip test on L2W against L2C

**STATUS**

- **id:** PST
- **topic:** slip
- **status:** open
- **summary:** GPS L2W and L2C are phases of one carrier, so their difference does not move while both are tracked. When it
  steps by the bound or more from one epoch to the next, the user resets the satellite's L1C and L2W. Key
  `estimation.cycle_slip.pair_step_cyc` (cycles, default 0: off).
- **source:** the managing session's order of 2026-12-07; the specification
  `D:/GnssProcessorSupport/gates/ge_port_2026-12-06/PAIR_SLIP_SPEC.md`, the study `PAIR_SLIP.md` beside it.

**Outcome.** Code and unit cases 2026-12-07, no run yet. The compiled test gives the specification's epochs on the raw data of
three starts: 44 resets at 145_bake, 9 at 146_wuh2, none at 145_harb. It is written for one event, 145_bake at 03:37:00, where
four satellites, the held pivot among them, break by 0.4 to 1.0 cycle unseen by the slip tests, and the error reaches 27 cm; elsewhere no gain is expected, so any harm there
refutes it. Armed nowhere. The confirming run at 0.35 cycle decides, by the specification's section 5.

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
