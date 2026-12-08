# GJW: the geometry-free test asks the other phases first

**STATUS**

- **id:** GJW
- **topic:** slip
- **status:** open
- **summary:** The user's geometry-free jump test takes a rough ionosphere for a slip. Before it resets a GPS satellite, the
  satellite's other phases (L2C, L5, and L1W where the receiver gives it) are asked whether anything broke. If nothing did,
  the reset is withheld. Key `estimation.cycle_slip.gf_jump_witness`, default off.
- **source:** the managing session's order of 2026-12-07; the specification
  `D:/GnssProcessorSupport/gates/ge_port_2026-12-06/GF_L5_SPEC.md`, with its amendments, and the evidence
  `PAIR_STEP_GPS_ONLY.md` beside it.

**Outcome.** Written 2026-12-07, default off, armed nowhere; neither built nor run. The forecast from the files, 136 starts of
5 h: of 1,963 resets by the test 1,081 are withheld, and at 1,064 of those nothing broke. The largest break left in is 12 cm.
The gain is expected for GPS alone, at 145_bake above all: there a wrong reset of G28 leaves the user three satellites and an
error of 120 cm.

## 2026-12-07: the key, the code and the unit cases

**Why.** The test reads L1C against L2W, which the ionosphere moves as a slip does. In a storm most of its flags are wrong: at
145_bake, 23 of 30 from 03:17 to 04:30. Each costs the satellite its integers.

**The rule.** Three readings that hold no range, clock or first-order ionosphere, from the epoch before to this one:

| reading | quiet under | one cycle moves it by |
|---|---|---|
| a = L2W less L2C | 0.35 cycle | 1 cycle |
| b = IF(L1C, L2C) less IF(L1C, L5) | 27 mm | L1C 54, L2C 377, L5 321 mm |
| c = L1C less L1W, where the receiver gives L1W | 0.35 cycle | 1 cycle |

All quiet: the reset is withheld. One not quiet, or a or b not readable (no L2C or L5, another signal, a loss-of-lock bit): reset,
as today.

**Both edges.** A withheld reset is one log line and the trace event `gf_jump_withheld`. At the next epoch the readings are taken
again, from the epoch before the flag:

| one epoch later | what happens | in the log |
|---|---|---|
| all quiet | over | |
| one not quiet | L1C and L2W are reset then | `GF jump late`; trace event `gf_jump_late` |
| not readable | over, nothing is reset | a line: why, and whether the test flags the satellite again |

The run-end line gives every flag one of three ends (a phase stepped, nothing could tell, withheld) and every withheld reset one
of four.

**Where.** The readings are `slip/GfJumpWitness`. The response is `gfJumpRespond_` and `gfJumpLateResets_` in
`src/core/realtime/RealTimeEngineSlipQc.cpp`. The test itself is unchanged: the same flags, arcs and scales. One engine serves
the built-in user, the replay and the real-time user. The network and post-processing PPP do not read the key.

**What it does not see.** An equal slip on every carrier (b moves by 2 mm a cycle); 7 cycles on L1C with 1 on L2 (the wide-lane
test does); without L1W, half a cycle on L1C (27.1 mm, so the noise decides). Those the geometry-free test alone would have
reset.

**Unit cases.** `tests/test_gf_jump_witness.cpp` (`GfJumpWitnessTest`, `GfJumpWitnessConfigTest`) and
`tests/test_gf_jump_witness_engine.cpp` (`GfJumpWitnessEngineTest`). Written, not yet run.

**Reading rule.** Section 7 of the specification as amended, written before the code: GPS alone and the two systems are judged
apart, on the 272 starts of 5 h, 145_bake first.

## 2026-12-07, 16:47: one count more, and two questions of the review answered

**The count.** The satellite of a withheld reset may be reset by another test at the same epoch (a wide-lane slip or a lock bit).
The run-end line now says how many: `withheld (held h, pivot p, reset by another test at the epoch w)`. What is reset is the
same as before. In the logs of the base's 136 starts of 5 h, w is 1 of 1,081.

**Where L2C, L5 and L1W come from.** No signal priority and no frequency mode can leave them out.

- The reader (`RinexParser`) keeps every signal of the receiver's file; its filter, `processing.rinex_types`, goes by the type
  (code, phase), not by the signal.
- `PppModel::computeModels` copies all of them into `raw_observed`, and only then strips what the user does not take from
  `observed`.
- Counted in the files of the 17 receivers on the 8 days: none of 2.7 million L5 and 1.7 million L1W phases is lost in reading.
  L5 is on 56 to 67 % of the GPS lines, so "no L5" on every flag would be a fault.

**The interval is the measured one:** this epoch's time less that of the receiver's epoch before
(`RealTimeEngine::stepTimeAndDetectGap`). A missing epoch therefore shows in the gap flag alone, which is set over 1.5 times the
usual interval, 45 s here. The witness's own test that this epoch follows the one before is not idle: it fails after an epoch
that the engine ended before the slip tests (no models, or corrections not ready).
