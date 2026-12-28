# GJW: the geometry-free test asks the other phases first

**STATUS**

- **id:** GJW
- **topic:** slip
- **status:** open
- **summary:** The user's geometry-free jump test takes a rough ionosphere for a slip. Before it resets a GPS satellite, the
  satellite's other phases (L2C, L5, and L1W where the receiver gives it) are asked whether anything broke, in the flagged
  step or in the one the test compares it with. If nothing did, the reset is withheld. Key
  `estimation.cycle_slip.gf_jump_witness`, default off; refuted in GPS-only in both its forms.
- **source:** the managing session's order of 2026-12-07; the specification
  `D:/GnssProcessorSupport/gates/ge_port_2026-12-06/GF_L5_SPEC.md`, with its amendments, and the evidence
  `PAIR_STEP_GPS_ONLY.md` beside it.

**Outcome.** Default off and armed nowhere; in the integration line since 2026-12-07. Both forms are refuted in GPS-only. The first,
which reads the flagged step alone, took 145_bake from 120 to 24 cm but 146_ascg from 20 to 77; two systems gained nothing. The
second reads the compared step too: 145_bake goes from 120 to 27 cm and 153_utqi holds, but at 146_ascg and 145_bake it states too
small an error. On the reference files of 2026-12-27 it is refuted by 145_bake alone (last section). The ionosphere states are not why: at 145_bake it is the receiver's L2W tracking, and at 146_ascg the base has the
same error, from a network not yet settled and a rough ionosphere. No third form is proposed; the full arm and two systems are not
run.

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

## 2026-12-07, evening: the first form's run, and the second form

**The first form is not armed** (fad1b48, engine e02f59dc331c5dd7, 272 starts of 5 h; `GF_L5_RESULTS.md` beside the
specification). GPS-only was refuted by readings 6 and 7, at 146_ascg and 145_utqi. Two systems came out in between, with no
gain.

**What it missed.** The test flags a step that differs from the satellite's last unflagged one. If that one was the break, the
flag is its echo: nothing moves any more, the other phases say so, and the reset that would have cured the break is withheld
(153_wuh2, G09 at 01:48:30).

**The second form: the reset is withheld only if the other phases are quiet over both steps.** If either moved or cannot be
read, the satellite is reset, as without the key.

| the compared step | |
|---|---|
| which one | the satellite's last unflagged step; the first of an arc, which the test takes untested, is one |
| how far back | it ends one epoch before the flagged one, or two at the second flag in a row (then the test drops it) |
| after a gap | none, so a reset |

The second look is as before. The test's flags do not change; it only notes how far back that step lies
(`GfJumpUserLinkEpoch::clean_back`). The withheld line ends with the compared step's reading, and so does the reset line where
that step decided. The run-end line has two more ends of a flag: `reset, the compared step moved` and `reset, the compared step
not read`.

**The count from the logs,** 136 starts of 5 h, the same in both lineages: 66 of the first form's 1,073 withheld resets are taken
back, none of a held satellite. At 31 of them the compared step was a real break.

**Unit cases.** Five in `GfJumpWitnessTest` and three in `GfJumpWitnessEngineTest` are new; those with a withheld reset start one
epoch sooner. Written, not yet run.

**Reading rule.** Amendment A4 of the specification, written before this code: arm B, with the named reset alone (arm A) as its
base.

## 2026-12-07, evening: merged, default off

The first form is refuted in GPS-only, and the second is unrun, so the key stays off everywhere and UNVALIDATED. It comes into the
integration line with the named reset (card [NSR](../user-ar/NSR-NAMED-SATELLITE-RESET.md)), which is cut from it.

- **Unit cases:** they pass (Debug, commit c2660f0).
- **Key off:** 6 of 6 starts are the baseline's to the byte (`D:/GnssProcessorSupport/gates/ge_port_2026-12-06/gjw_build/nsr2_off.txt`).

**Open:** arm B of amendment A4.

- **GPS-only:** its base has the named reset, which is now in the reference files. With it 146_ascg stands at 65 cm after minute 60,
  not at 20, so the first form's "20 to 77" is not what arm B is read against.
- **Two systems:** the named reset is off there, so arm B would be the witness alone against the baseline.

## 2026-12-07, night: the second form, run in GPS-only and refuted

Report: `D:/GnssProcessorSupport/gates/ge_port_2026-12-06/GF_L5_ARM_B_STAGE1.md`. The rule is amendment A6 of the specification, written
before the runs: nine starts that test the likely refuters first. Engine `gnss_processor_m1207r30.exe` (sha256[:16]
543da1e28c7057d3), runs `C:/GnssProcessorSupport/runs_gjwb`.

**A** is the GPS-only baseline with the named reset. **B** is the generated GPS-only files of 564d0ac, which have that reset, with the
witness.

**Refuted by three lines at two starts:**

| start | line | allowed | found |
|---|---|---|---|
| 146_ascg | more minutes over three stated sigmas | 15 | **53.0** |
| 145_bake, 5 h | the same | 15 | **17.5** |
| 145_bake, 5 h | minutes over 10 cm and four stated errors, from 03:37 on | 2 | **3.0** |

**Both fail in the same way: B's error is larger than A's, and B states a smaller one.**

- **146_ascg:** over those minutes the error is 10.8 cm larger and the stated error 0.75 of A's. The first lasting hold comes at 85.5
  min, for 72.0, and the largest error after minute 60 is 83.9 cm, for 64.6.
- **145_bake, 5 h:** 2.9 cm larger, and 0.26 of A's. From 03:35:00 to 04:03:30 B is at 16.5 cm (median) and states 5.2; A is at 6.5
  and states 15.0. It comes in at 03:32:30, just after B withheld two resets of the held G28. The other phases were quiet over both
  steps.
- **The second form hardly reaches either.** At 146_ascg it takes back 9 of the 62 resets that the first form withheld; at 145_bake
  it takes back its first one when the error has already jumped.

**What it gains:**

| | A | B |
|---|---|---|
| 145_bake, 3 h: largest error from 03:37 on, cm | 133.1 | 19.4 |
| 145_bake, 5 h: the same | 119.8 | 26.9 |
| 153_utqi: first lasting hold, min; settled error, cm | none; 9.18 | 41.5; 2.56 |
| 154_utqi | holds a wrong set | without it |

Against that, 145_utqi loses its hold (A from 111.5 min), which trips no line. The other three are as A.

**The code does what amendment A4 asks** at all nine starts, and no first set, lane or integer of B's is wrong.

**Decided by the managing session:** the key stays off everywhere, and the full arm and two systems are not run.

**Open:** why B states a smaller error than it has. That is being read at the desk (`GF_L5_WHY_OVERCONFIDENT.md` beside the report, not
yet written). A third form would be the author's to order.

### 2026-12-07, 22:39: why B states too small an error

Report: `GF_L5_WHY_OVERCONFIDENT.md` beside the other, a desk reading. Its test (`GF_L5_WHY_SPEC.md`) was written first.

**The hypothesis is not supported, so no third form is proposed.** It was that a withheld reset leaves an ionospheric jump which the
ionosphere state cannot follow, and the rest goes into the position. At 145_bake the states do follow: of the 97.5 cm asked of them at
03:32:00 they take 96.7, and they stand within 0.8 cm of A's. Freeing them would change neither start.

**The witness judged those steps rightly:** they are ionospheric, with L2W less L2C at 0.03 and 0.01 cycle.

"Both fail in the same way", above, holds for what is seen. **There are two causes:**

- **145_bake: the receiver's L2W tracking.** L2W steps on satellite after satellite while L1C and L2C stay whole. At 03:32:30 G31's moves
  by 0.19 cycle, under the pair step's limit of 0.35, and lifts B by 15 cm. With L2C the same steps would move the height by 0.1 cm.
- **146_ascg: A has the same error.** Its height is off by 2.6 stated sigmas and B's by 3.5, and the limit of three lies between. What
  the witness keeps there is sound. What makes the error that both have is not shown.

**L2W steps alone nearly only at BAKE.** Of the steps of 8 cm or more in all 136 starts:

| | steps | L2W's alone |
|---|---|---|
| BAKE | 97 | 93 |
| the other receivers | 1,458 | 111 (8 %) |

**Open:**

- **BAKE's L2W:** evidence for carrying on with L2C, which is the author's to order.
- **The first hour at 146_ascg,** whose error both runs share: being read at the desk. *(Read since: the next section.)*

### 2026-12-07, 22:59: the first hour at 146_ascg

Report: `ASCG_FIRST_HOUR.md` beside the others, a desk study without runs. Its test (`ASCG_FIRST_HOUR_SPEC.md`) was written first. The run
it reads is the GPS-only baseline's without the named reset, `C:/GnssProcessorSupport/runs_b8/_rap_BL8_146_ascg`.

**Two causes at once: the network had not settled when this user started, and the ionosphere broke up the northern sky.**

- **The network's marks are the larger cause.** The stream marks a satellite at every epoch until its integers are settled, and the user
  restarts its phase each time. At 01:00 on day 146, 17 of 32 satellites were settled; on the other seven days 28 to 32. Five of ASCG's
  eleven restart every 30 s until 01:06:30, one of them until 01:11:30.
- **What they cost:** in a desk copy of the float the height error of minutes 5 to 60 falls from 210 to 62 cm (rms) without those
  restarts. *That is the desk copy's figure, and the managing session has not recomputed it.*
- **The ionosphere:** G12, G13, G24 and G25, all to the north, lose lock or break again and again until about 02:00, so the phases do
  not recover when the marks stop.
- **Breaks left in are a smaller part (24 %):** twelve, of 14 to 38 cm.

**Counted in the logs of `runs_b8`,** starts of 5 h, the first 15 minutes: at 146_ascg the marks reset L1C 76 times, and L2W as often. 15
of the 17 starts of day 146 have such resets. So have 14 on day 153 and 7 on day 147, all but one of those 21 at one or two
satellites; the other five days have none. *(Corrected at the end of this section: day 144 has four.)*

**The verdict stands:** the witness is refuted by the lines written before the runs.

**Decided by the managing session in the author's absence (S78):** nothing is built, run or armed from the study.

**Open:**

- **The author's:** whether day 146 at 5 h belongs in the GPS-only rows. By the author's standard users start after the network has
  converged, and 12 of the 17 starts there have three or more marked satellites.
- **Ordered at the desk, without runs:** what the user does at an unsettled mark (`UNSETTLED_MARK_SPEC.md`), and the wet delay's start
  (`ZWD_START.md`).
- **Not known:** why the network settled late that day; when the user would have held without the marks; the marks in the two-system
  rows. *(The first is answered at the end of this section.)*
- **BAKE's L2W,** as above.

**Added 2026-12-07, 23:53:**

- **Corrected, the count:** day 144 has such resets too, at 4 of its 17 starts (ARHT, CHTI, DAV1 and SCRZ; seven epochs each, G26 alone).
  Days 143, 145, 154 and 155 have none. The merge message of 46ef35a carries the same wrong line: it is the managing session's count,
  whose script did not read that day's padded time.
- **Why the network settled late that day:** one link of its tree, BOR1 to G10, was a third of a cycle off, with nearly half the network
  below it (card [TET](../network-vehicle/TET-TREE-EDGE-TEST.md), its last section).
- **Without day 146's starts at 5 h** the witness's second form would still be refuted, by 145_bake alone (`E26_DAY146_ROWS.md`: a
  what-if, no new verdict).

## 2026-12-27: the second form on today's reference files, eighteen starts

Networks and controls of rerun F (int 5479a8b, engine m1227r51), the key the one difference. The starts, the forecast and the readers are in `D:/GnssProcessorSupport/gates/userside_1221/adopt/`
(`FORECAST_adopt.md`, sections GW; `read_short.py`, `ints2.py`, `honest.py`). Six were chosen where the test acts, twelve to find harm. The simulator's
two were run on rerun E's network, because rerun F's product file was damaged while they ran.

**Positions, holds and integers: better, and no harm.**

- **BAKE, day 145, GPS alone, 5 h:** the largest error after its first lasting hold goes from 120 to 27 cm, and the hold comes 5 minutes sooner. The 3 h start holds 19.5 minutes sooner and the one with
  two systems 4, both with a largest error after it that is larger (4.8 to 8.7 cm, 3.4 to 4.8).
- **UTQI:** a first lasting hold where there was none, with GPS alone on day 145 (3 h: last hour 28.0 to 21.2 mm) and on day 153 (5 h: 94.2 to 20.9 mm).
- **ASCG, day 146,** which refuted the key in December, is no longer worse (0.1 to 0.3 mm). The network it reads has changed since.
- **The most a start loses:** 5.7 mm from minute 60 on (UTQI, day 145, two systems), 0.1 mm better in its last hour. The simulator: the same bytes. No held integer differs.

**The stated error: refuted at one start,** by reading 7 with amendment A5 of the specification:

| start | minutes over three stated sigmas, without and with the key | error there | stated error there |
|---|---|---|---|
| BAKE, day 145, GPS alone, 5 h | 1.0 and **19.0** | 13.4 and 18.0 cm | 18.3 and 5.0 cm |
| each of the other seventeen | at most 2.5 more | | |

It also spends 3.5 minutes over 10 cm and four stated errors, where 2 are allowed. The cause is the one found on 2026-12-07: the receiver's L2W steps while L1C and L2C stay
whole. The key keeps those satellites, and the receiver then trusts them.

**Verdict.** The key helps where the ionosphere is rough, and it harms at a receiver whose L2W tracking is bad. It is not ready to be armed. What is missing is a response to L2W's own steps.
The forecast of that day did not name the stated error; it was read after the positions.
