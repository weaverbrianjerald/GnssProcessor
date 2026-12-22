# ESU2: the network stop's second form, the walk and the joint test (continuation of card ESU)

**STATUS**

- **id:** ESU2
- **topic:** network-vehicle
- **status:** open
- **summary:** Continuation of card [ESU](ESU-EPOCH-SCHEDULE-UNION.md) at the 60 KB bar, for the answer to a stop of the whole network. Two keys,
  default off. The walk (`network.stop_windup_walk`) carries the phase wind-up through the stop from the orbits: every proof asked for
  is read and passed, and the arming is put to the author. The joint test (`network.ring_fix.network_stop_test_level`) keeps the held
  integers and tests them at the first epoch back: it has a gap where several arcs of one station slipped, whose remedy is written.
- **dates in the text:** 2026-12-22 (the clock rule's proofs, the walk's last proofs, the remedy)
- **knobs / posture:** `network.stop_windup_walk` (false) and `network.ring_fix.network_stop_test_level` (0), both UNVALIDATED, armed in no
  reference file. The clock rule and the remedy have no key: both act only with the test's level above 0.
- **code:** the two keys in `int/2026-12-01` since round 50c (2ff0ff3), the clock rule since round 50d (64326ac), the remedy on
  `net/stop-test-station-2026-12-22` (f891e8c) for round 50e.
- **run dirs:** `D:/GnssProcessorSupport/runs_ns/` (`_rap_NSe_*` the walk's last proofs, `_rap_NSr_*` the clock rule's; the earlier ones are named on card
  ESU). Engines `gnss_processor_m1221r50c_eq.exe` (5d2307984133e08d) and `gnss_processor_m1222r50d_eq.exe` (7d47f39e620c72e4).
- **source:** the managing session's orders of 2026-12-22. Gate folder `D:/GnssProcessorSupport/gates/netstop_next_1221/`: `FORECAST_walk_proofs.md`,
  `FORECAST_rule.md` (both frozen before their runs), `read/walk_proofs.txt`, `read/rule.txt`, the page for the author `STOP_FORM_FOR_THE_AUTHOR.md`.

**Outcome.** Open. The walk is proven: no link kept through a stop was wrong on the simulator or unlike the uncut day on four observed days,
18 of 18 runs without a stop are identical to the runs of record, and a stop of every station under the armed schedule comes out as on the older one. The
joint test finds the receivers' real slips and gains for the users, and kept a wrong integer at URUM00CHN on 2026 day 154. The clock rule changes the clocks and
hardly anything else, and does no harm.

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
