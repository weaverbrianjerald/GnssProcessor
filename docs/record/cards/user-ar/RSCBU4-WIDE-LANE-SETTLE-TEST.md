# RSCBU4: a wide lane must have settled before the rounding test admits it

**STATUS**

- **id:** RSCBU4
- **topic:** user-ar
- **status:** closed
- **summary:** A settle test beside the odds of the wide-lane rounding test (card
  [RSCBU3](../../../cards/user-ar/RSCBU3-WIDE-LANE-ADMISSION-BY-ROUNDING-PROBABILITY.md)), key
  `estimation.ambiguity_resolution.wl_rounding_settle_test`, default off. Built because the GPS-only reference user holds
  two wrong wide lanes at SCRZ on 2026 day 144. The reading rule of its GPS-only row is below. Run and armed 2026-12-07
  in the GPS-only reference files; the results are in the key's ledger row.
- **source:** the managing session's order of 2026-12-06 20:45, from the study
  `D:/GnssProcessorSupport/gates/ge_port_2026-12-06/WL_ROUNDING_GUARD.md`.

**Outcome.** Closed 2026-12-28. Offline, the test stops 7 of the 8 wrong GPS wide lanes the rounding test admits. Run on
85 field and 61 simulator starts with the lock-loss key (engine m1206r24): the two wrong wide lanes held at SCRZ on day
144 are held right, 0 of 3,503 pairs contradicted against 11 of 3,533, medians unmoved, simulator 0 wrong. Armed
2026-12-07 in the GPS-only reference files. Limit: every wrong wide lane it stops is one receiver's and one cause's; the
ledger row still asks for receivers and days the form was not chosen on.

## 2026-12-06: the key, the code and the unit cases

**Why.** The GPS-only reference user, which has the rounding test armed, holds two wrong wide lanes at SCRZ on day 144 (row
`BA20_e26`): G08 at 16 against G27 from 04:09 to the end, where 17 is right, and G02 at -9 from 05:24:30 to 05:58, where
-8 is right. Both floats drift through the wrong integer over minutes while the stated sigma assumes the error averages
out. Card RSCBU3's records of `wlr05` and `wlr12` read "0 new wrong-looking holds"; both hold G08 wrong at this start. Study:
`gates/ge_port_2026-12-06/WL_ROUNDING_GUARD.md`.

**Form.** `estimation.ambiguity_resolution.wl_rounding_settle_test` (false by default, output unchanged; inert with a
warning without `wl_admit_rounding_test`). At each epoch the float is compared with each of its last 20 whose variance
was at least 1.25 times the present one: |w - w_then| / sqrt(var_then - var) must not exceed 2.58. Window and level are
those of `nl_pair_settle_test`. The stay of 120 s counts only epochs that pass both tests. The history starts anew at a
slip or reset of any of the four ambiguities, after a gap over 120 s and at a hold; a held pair is not tested, and a pair
with no earlier epoch to compare with passes.

**Where the phase stands.** A refused pair is one the code does not admit, so a phase decisive for the same integer over
the persistence time still admits it. A persisted contradiction by the phase stays an event, as without the key.

**What the replay can claim.** It stops 7 of the 8 wrong GPS lanes of the logged rows, both held ones among them, and
keeps 97 % of the admitted pair-epochs. The form was picked after seeing those 8 lanes, at two receivers, out of about 40
tried. At SCRZ right lanes read as high as wrong ones: there the test asks a drifting float to wait, no more. The replay
reads G08 at 5.1 against G10; the engine should read 4.4, because in the run G08's arc restarts after one epoch.

**Unit cases.** `tests/test_ar_wl_rounding_settle.cpp`, suites `ArWlSettle*`, the two SCRZ series among them.

## 2026-12-06: reading rule of the GPS-only row (written before any run)

**Runs.** Engine of round 24. Control: the 85 arms of `BA20_e26` with the key off. Arm: the same plus the key. Simulator:
the 61 arms of `BA20_bed`, with and without. The never-fixing twins `BA20_e26nf` stand: the key decides nothing in a
user that never fixes. The control must equal `BA20_e26` in its closed-loop traces; a difference is explained before
anything else is read.

| reading | today (`BA20_e26`, `BA20_bed`) | passes when |
|---|---|---|
| 1. the key acts | | the run-end line counts pair-epochs tested in every run, and refused though the odds passed at 144_scrz |
| 2. the two cases at 144_scrz | G08 wrong in 222 epochs, G02 in 68 | no held epoch with G08 at 16 or G02 at -9 against G27 |
| 3. wrong integers elsewhere | 11 of 3,533 held pairs contradicted by the twin, all G08 and G02 (`wl_guard/holdcheck.py`); simulator 0 wrong in 36,659 held epochs | 0 contradicted, simulator 0; every integer that differs from the control's is named and judged |
| 4. first lasting hold | field 45.50 min, 3 starts without; simulator 56.00 | paired median within 0.5 min of the control's on both; no more starts without one |
| 5. settled 3D error | 2.13 cm; simulator 2.43 | median within 0.05 cm on both; starts worse by over 0.5 cm at most 2 more than starts better by it |
| 6. hold share from minute 60 | 90.0 %; simulator 97.9 | within 0.5 point on both |

- **Stop:** a held integer that is wrong in the arm and not in the control, on either bed. Nothing else is then read.
- **Short of its purpose:** reading 2 fails. The key is not offered, whatever it gains elsewhere.
- **Candidate:** 1 to 6 pass. It goes to the author as an arming question for the GPS-only files.
- **Narrow miss:** 1 to 3 pass and one of 4 to 6 misses by less than its own bar again. Also an arming question, with the
  miss stated first. A larger miss, or two, is a cost to be explained by start before any question.
- SCRZ is also read alone on its five days (first lasting hold, 3D error by hour): a gain of the row that comes from one
  receiver is reported as that.

On the two-system rows, the rounding test plus the key is a diagnostic only (does the SCRZ hold go; first lasting hold
against 15.5 min). It makes no candidate there, whatever it reads: study, section 7.
