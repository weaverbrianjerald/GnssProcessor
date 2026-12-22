# ESU2: the network stop's second form, the walk and the joint test (continuation of card ESU)

**STATUS**

- **id:** ESU2
- **topic:** network-vehicle
- **status:** open
- **summary:** Continuation of card [ESU](ESU-EPOCH-SCHEDULE-UNION.md) at the 60 KB bar, for the answer to a stop of the whole network. Two keys,
  loader default off. The walk (`network.stop_windup_walk`) carries the phase wind-up through the stop from the orbits: every proof asked for
  is read and passed, and it is armed since 2026-12-22 in the 14 reference files (last heading). The joint test (`network.ring_fix.network_stop_test_level`) keeps the held
  integers and tests them at the first epoch back: it had a gap where several arcs of one station slipped, and the remedy (round 50e)
  closes it on the day that showed it, at four links released beyond need or not to be told on four days.
- **dates in the text:** 2026-12-22 (the clock rule's proofs, the walk's last proofs, the remedy and its proofs, the arming of the walk)
- **knobs / posture:** `network.stop_windup_walk` true in the 14 reference files since 2026-12-22 (loader default false);
  `network.ring_fix.network_stop_test_level` 0, UNVALIDATED, armed in no reference file. The clock rule and the remedy have no key: both act only with the test's level above 0.
- **code:** the two keys in `int/2026-12-01` since round 50c (2ff0ff3), the clock rule since round 50d (64326ac), the remedy
  since round 50e (65fc056).
- **run dirs:** `D:/GnssProcessorSupport/runs_ns/` (`_rap_NSe_*` the walk's last proofs, `_rap_NSr_*` the clock rule's, `_rap_NSm_*` the remedy's; the earlier
  ones are named on card ESU). Engines `gnss_processor_m1221r50c_eq.exe` (5d2307984133e08d), `gnss_processor_m1222r50d_eq.exe` (7d47f39e620c72e4) and
  `gnss_processor_m1222r50e.exe` (261610bdcc739fe0).
- **source:** the managing session's orders of 2026-12-22. Gate folder `D:/GnssProcessorSupport/gates/netstop_next_1221/`: `FORECAST_walk_proofs.md`,
  `FORECAST_rule.md`, `FORECAST_remedy.md` (all frozen before their runs), `read/walk_proofs.txt`, `read/rule.txt`, `read/remedy_beds.txt`,
  `cut/remedy_all.txt`, `cut/kept_truth_remedy.txt`, `cut/urum_zwd_remedy.txt`, the page for the author `STOP_FORM_FOR_THE_AUTHOR.md`.

**Outcome.** Open; the walk armed 2026-12-22 in the 14 reference files (last heading), the joint test not. The walk is proven: no link kept through a stop was wrong on the simulator or unlike the uncut day on four observed days,
18 of 18 runs without a stop are identical to the runs of record, and a stop of every station under the armed schedule comes out as on the older one. The
joint test finds the receivers' real slips and gains for the users. It kept a wrong integer at URUM00CHN on 2026 day 154; the remedy releases it, and the four
observed days stand at 80 link-epochs unlike the uncut days (415 before, bar 204). The clock rule changes the clocks and hardly anything else, and does no harm.

The first runs, the sixteen users and the four observed days are on card [ESU](ESU-EPOCH-SCHEDULE-UNION.md) (headings of 2026-12-22).

## 2026-12-22: the walk's last proofs

Copies of the runs of record (`runs_rA`, the reference files as armed on 2026-12-21) with `network.stop_windup_walk` true and nothing else, engine m1221r50c.

| proof | result |
|---|---|
| nine runs without a stop, two systems: 2026 days 143 to 147 and 153 to 155 and the simulator, six hours | products identical in 9 of 9 |
| the same nine with GPS alone | 9 of 9 |
| their traces | identical but for measured times and one event's name (`sta_returned`, `sta_entry_returned` since round 50b; the runs of record are from m1221r50) |
| every station stopped, the hour cut out of all 60 files of the simulator, two systems, union schedule, list A in force | 0 epochs in the stop; equal to the run of record before it; 356 links kept, 0 wrong; 0 of 248,204 wrong held link-epochs to 06:30:30; share held 82.8 %; 0 zenith delays above 4 sigmas in the first hour; the station verdict restarts its evidence and takes no station out |

The held counts of the last run are those of bed S1, where one station's file set the epochs (356 and 0 wrong): that way of making a stop was a fair one.

## 2026-12-22: the clock rule's proofs

Round 50c's configurations on m1222r50d, which holds the rule (`ringFixStopReleasedClock`): the two simulator beds with both keys, the four cut days with the walk alone and with both.

| read | result |
|---|---|
| clocks the stop let go, held again at 03:00:00 in place of 03:01:30 | 29 of 29 (S2), 52 of 52 (S1), 31 of 31 on each cut day |
| clocks held after one epoch for another reason | 0. Three satellites back at 03:00:30 had set 25 to 30 minutes before the stop and waited four epochs, as the rule says (the forecast had them wrong) |
| the walk alone, four days | products identical to the byte |
| the test's verdicts at 03:00:00 | the same to the digit on all six |
| simulator | 0 wrong links; the same 245 and 472 links accepted; share within 0.02 point |
| link-epochs at another integer than the uncut day (146, 147, 154, 155) | 1, 78, 336, 0; before 1, 78, 337, 0 |

## 2026-12-22: the remedy for the test's gap, written and not run

At the station of a named arc, the accepted links whose own arc is unproven (one cycle on both bands seen with a probability under 0.8) are released as well. A link the named arcs left without any information stays: it takes a named tree edge's place. Every unproven arc that stays is written with its power
(RINGFIX `stop_unproven`). URUM's pattern rebuilt at the desk (`urum_pattern.py`) gives the run's wrong naming and a power of 0.003 for the link that stayed.

To be read when an engine holds it: the four cut days and the two simulator beds again, with the number of links released beyond need.

## 2026-12-22: the remedy's proofs

Ten networks on m1222r50e (int 65fc056, which differs from round 50d in the network by the remedy and by comments alone), the configurations of round 50c, forecast frozen at 06:05:32.
All ten exit 0; the arcs named are the same with the same statistics in all ten.

| day | link-epochs at another integer than the uncut day, 03:00 to 06:00: without, with the remedy | released as unproven (power) | beyond need |
|---|---|---|---|
| 146 | 1, 1 | SGOC00LKA G19 (0.56) | 1 |
| 147 | 78, 77 (all MAJU00MHL G06, a decision of 05:21:30) | REYK00ISL G28 (0.003) | 1 |
| 154 | 336, **2** (HKSL00HKG, the epoch 03:00:00 alone) | URUM00CHN G19 (0.0013), YKRO00CIV G29 (0.59) | 1, and 1 not to be told |
| 155 | 0, 0 (products identical to the byte) | none | 0 |
| all | 415, **80** (bar 204) | 4 | 3 and 1 (bar 25) |

"Beyond need": at the uncut day's integer at 03:00:00 in the run without the remedy. URUM G19 has no integer in the uncut run at that epoch and counts as "not to be told"; that its release was needed is shown by what followed. Its own arc did not slip: G06,
the tree edge it was judged against, did, and nothing could tell the two apart. With G19 released URUM hangs on the edge alone, which at any integer only places the station's receiver bias.

| read | without | with the remedy |
|---|---|---|
| URUM's wet delay less the uncut day's at 03:00:00 (its stated sigma) | +1.82 m (0.06 m) | +0.16 m (1.46 m) |
| the same at 03:30:00 | +0.94 m (0.015 m) | +0.002 m (0.008 m) |
| station-epochs with a wet delay off by more than 4 sigmas and 5 cm, 03:00 to 04:00, four days | 120, all URUM | 0 |
| share held, first hour, days 146, 147, 154 | 78.99, 75.95, 74.55 % | 78.82, 75.79, 75.15 % |
| the two simulator beds | 245 and 472 links kept, 0 wrong | products identical to the byte |
| four planted slips: links released as unproven beside the planted arc | | 2, 2, 1, 1; the planted edge still unseated at 03:00:30, 0 wrong links but the planted arc's own |

The planted arc's own "wrong" epochs in the engine's audit are the plant: the arc is held again at its new integer, which the simulator's truth does not know.

**What the remedy does not cover.** It acts only at a station of a named arc. Elsewhere an unproven link stays: 174 on the four days, 168 of them at the uncut day's integer and 6 with no integer to compare; 70 and 105 on the simulator beds,
none wrong. A slip on such a link at a station where nothing is named would still be kept. Releasing every unproven link would have cost those 174 for none found wrong.

**The forecast** missed one point: the share held on day 154 rises by 0.6 point where a fall of up to 0.5 was written, since URUM fixes again sooner.

The bar of 0.8 is the conventional power of reliability testing. It entered the code on 2026-12-21, before the test ran on an observed day; the comment beside it says so on `net/stop-power-words-2026-12-22` (dace575, a comment alone).

## 2026-12-22: the walk armed

**Armed:** `network.stop_windup_walk` true in the 14 reference files of the integer-fixing posture: golden_field_refound, golden_sim_refound, golden_field_gps_refound, golden_sim_gps_refound, golden_field_n143..n147_refound and
golden_field_gps_n143..n147_refound. Not in the frozen and BeiDou lineages. No code and no loader default changes.

By the author's words, "Yes, let's activate everything" (2026-12-22, about 07:52, relayed by the managing session), read back to him as three armings: the earthquake response, the wind-up carried through a network stop, and the second try of a
station's test. The page he had: `D:/GnssProcessorSupport/gates/netstop_next_1221/STOP_FORM_FOR_THE_AUTHOR.md`, key 1.

**Not in it: the joint test.** `network.ring_fix.network_stop_test_level` and `network.ring_fix.network_stop_s` stay 0. So nearly every held link is still let go in the second epoch back, as before (on the four cut days with GPS alone
10 of 140, then 0 of 140, 125 and 125 were held after it). What the walk changes: the accumulators keep their whole cycles, so the integers held in the first epoch back and those decided later count from the same angle.

**Verified by** the two headings above on the walk and the runs named on card [ESU](ESU-EPOCH-SCHEDULE-UNION.md); the ledger's row has the numbers. A saved state written before the arming is resumed after it: neither the snapshot's fingerprint nor
those of the chain memory and the stations' memory hold the key.

**Not shown, and to do.**
- The rerun of the record on the armed files. Expected identical: no run of it has a stop.
- Two systems on observed days with a stop: the joint test's last proofs run the walk alone beside it on four days.
- Stops of other lengths than one hour, and a program that was down and resumes from its saved state.
- The two reference files of the 2024 day have no run with the key: runs are on 2026 days only.

The page for the commit: `D:/GnssProcessorSupport/gates/netstop_next_1221/ARM_READY.md`. Branch `arm/list-B-walk-retry-2026-12-22`.
