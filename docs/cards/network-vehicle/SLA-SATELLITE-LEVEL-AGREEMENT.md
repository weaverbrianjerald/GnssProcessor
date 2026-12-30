# SLA: a satellite's level follows its free links when they agree

**STATUS**

- **id:** SLA
- **topic:** network-vehicle
- **status:** open
- **summary:** Pre-registered 2026-12-29. A satellite that one station ties to the network takes that station's error as its phase level and keeps it through a change of the tie: every other link stands off the integers by the same part of a cycle and is refused, for one to three hours. The rule (`network.ring_fix.level_agreement`, armed since 2026-12-30 in the seven two-system reference files) moves the tie onto a free link by a known step when five or more free links agree for ten minutes.
- **dates:** 2026-12-29, 2026-12-30
- **knobs / posture:** `network.ring_fix.level_agreement`, loader default off; ARMED since 2026-12-30 in the seven GPS + Galileo reference files, with `network.station_verdict_question` "quiet". Read beside it: `network.ring_fix.reattach` (parked, unchanged, refused together), `network.phase_datum_eq34_event_rows`, `network.disc_step_class_pairs`.
- **code:** branch `net/sat-level-one-link-2026-12-29` from `int/2026-12-01` (`b1bae24`): `network/ar/RingFixLevelAgreement`, the level row in `network/solve/ChainDatum.cpp`, a hold stage in `network/ar/RingFixSeams.cpp`; `tests/network/test_ring_fix_level_agreement.cpp`.
- **run dirs:** `D:/GnssProcessorSupport/runs_sl`; tools, forecasts and outputs `D:/GnssProcessorSupport/gates/week_1228/sat_level/`.
- **source:** row 69 of the open defects (satellite E30 with station S05 planted 10 cm off); the managing session's order and ruling of 2026-12-29 (`gates/week_1228/orders/sat_level.md`, `sat_level_ruling_01.md`).

**Outcome.** Built and run on 2026-12-29, default off. On 24 newly planted simulator networks all ten moves are right, long level errors fall from 750 to 89 satellite-minutes, no integer differs free of frames and the held links rise by 0.5 %. On the record only 2026 day 146 moves: G04 is held from 01:01 and 01:11 where it was from 03:01 and 03:19. **One frozen bar is missed:** of 146 receiver readings three are over 5 mm worse (30 over 5 mm better), all at receivers not yet settled. By its own words that refuted arming the rule as it stood. Armed on 2026-12-30 beside the station question (card SVD6), on the sums of a joint draw and the author's words; six settled receivers of 684 stand over 5 mm worse there.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The defect

The chain pins the first link of a satellite at the integer 0 (`draftPinTarget`), so the satellite's phase bias takes the
whole error of that link's station. The bias is carried at 1e-12 m²/s, and its stated error falls as if the station's error
averaged out: with S05's coordinate 10 cm off, 0.05 cycle and falling for an error of 0.27. All other links then stand off the
integers together and are refused beyond 0.20 cycle (`kRingFixMaxFracCyc`). When the station leaves, the new tie joins with a
known step of 0 (the kept row, or a held link of the rehost row) and the level stays. Where the step is unknown the satellite is
estimated afresh and comes right within ten minutes.

On the simulator 5 of 11 planted stations left a satellite 0.2 to 0.5 cycle off for 45 to 171 minutes. No fault-free network
showed it. On the observed days G04 on day 146 is the one long case.

## 2. The rule

`include/network/ar/RingFixLevelAgreement.hpp` states it with its constants. In short: five or more free links, three times the
held ones or more, agree within 0.10 cycle on a common fraction over 0.15 cycle and three stated sigmas for ten minutes; the next
election hangs the satellite on the link nearest that fraction, at that link's integers, with the known step that takes its
carried float there. The shift walk moves every carried value of the satellite and of what hangs below it. A branch below it that
a held link ties to the rest of the network is unseated first and stays where it is.

The edges: held links the step took off their integer are released and decided again; the old tie keeps no integer; the moved
satellites' phase biases carry the discontinuity mark. The clocks and a pending request are in the snapshot's chain section.

The parked re-attachment (`network.ring_fix.reattach`) has its own state and code, none of it changed; the loader refuses the two
keys together. It counts one held link as a tie and never asks for E30, and its step is unknown, so its satellite starts again.

## 3. The structural alternative: a floor on the stated error (desk, 2026-12-29)

Question: would a floor on the level's stated error, for as long as one station ties the satellite, let later links pull it in?
`floor_desk.py`, `floor_desk.txt`; the gate is a fraction of at most 0.20 cycle and log odds (1 - 2f) / (2 sigma^2) of 13.8 or more.

- **It does not touch the refusal.** In the eight long errors of eleven that began without a held link, 0 to 12 % of the free
  link-epochs were within 0.20 cycle, and 93 to 100 % of the refusals past the window were for the fraction. With no second tie
  the only data on the level are the tie's own, which say that nothing is wrong. Four of the eight never got one.
- **It stops the ordinary start.** Of 513 first holds of satellites on one station (eight observed days with two systems, and the
  simulator), 408 pass at the same epoch with a floor of 0.10 cycle, 65 with 0.15 and none with 0.19 or more. A floor that covers
  the error seen (0.27) lets no satellite be decided at all.
- **Where a second tie does exist** (three of the eleven from the start), a floor of 0.10 would let it pull harder, at the price of one ordinary
  first hold in five. It would also hide the agreement from the rule of section 2, which asks for three stated sigmas.

Not proposed.

## 4. Forecasts (frozen before any run of the rule)

`FORECAST_mend.md` (9bf75ecd05cb7c4e), `FORECAST_mend_2.md` (c8b2c530ec0321de) and `FORECAST_mend_rx.md` (acd817de114a0532, the
receivers' bar), with `frozen.txt` beside them.

## 5. 2026-12-29: built and run

Engines `gnss_processor_sla1229a.exe` (commit `be39714`) and `gnss_processor_sla1229b.exe` (c14438370176bc1d, `fb6b385`, the final form). Tables and readers in
`gates/week_1228/sat_level/`.

**What changed after the first runs.** The first build held the rule back when the common wide lane was over 0.15 cycle, a bound the frozen forecast does not have. G04 on day 146 stands at
-0.17, so its move came at 02:01 for a forecast of 00:50 to 01:15. The bound is now 0.25, the one within which the reference files let a wide lane be decided. N1 to N4 had run before
the change, so a new draw of 24 networks decides (`FORECAST_draw3.md`, 346826417c2a28f0).

| draw of 24 planted networks (`draw3_grade.txt`) | bar | came | |
|---|---|---|---|
| A, long errors without the key | 5 networks or more | 7 | met; six are one natural case, below |
| B, moves right 5 to 30 minutes after | 9 of 10 | 10 of 10, largest error 0.078 cycle | met |
| C, satellite-minutes in long errors | a quarter or less | 750 to 89 (12 %) | met |
| D, held link-epochs; integers unlike free of frames | more; none | +0.49 %, no network fewer; 0 | met |
| E, removal of the planted station | within 10 minutes | the same epoch in all 24 | met |
| F, networks without a move | the same bytes | 15 of 15 | met |
| R1, no receiver worse by over 5 mm | | S27 in D14, 6.3 mm; DARW and SOLO on day 146 with GPS alone, 28.5 and 9.1 | **missed** |
| R2, the middle not worse by over 1 mm | | worst of 14 moves +0.5 mm | met |

**The fault needs no planted station.** E21 stands 0.27 to 0.50 cycle off for 90 minutes in all six networks started at 09:00, whichever station was planted, and is moved in all six.

**The record** (18 networks and the stop, `sl_record2`): 17 of 19 products are the same bytes; day 146 differs in both rows by one move of G04, at 00:56:30 with two systems and 01:06:30 with GPS
alone. Five links are held from 01:01 and 01:11 (03:01 and 03:19 without the key), at the integers that the record decides two hours later. With two systems the held link-epochs of the six
hours fall by 0.12 %, for a forecast of more: G04's link at its old host GUAM00GUM is now refused for its fraction, GUAM's share of refused links reaches 0.353, and rule K takes the station
out from 01:50 to 03:10. With GPS alone they rise by 0.86 %. One link looks different after GUAM's return (E26, one cycle on both bands): its wind-up is counted a whole turn
apart, and the phases agree to a millimetre.

**The receivers that missed R1** were still converging at the move. With the satellite usable they fix 5 to 40 minutes sooner, and the height takes 15 to 45 minutes more to settle. Of the 23 readings at
receivers that held integers at the move none is worse by over 5 mm. SOLO and DARW end where they end without the key (`longer_read.py`). This was read after the bar was missed and does not mend it.

**The edges.** Held links on a moved satellite are released and decided again, the old tie keeps no integer, the mark goes out (unit cases). The clocks are in the saved state: a network started four and a half
minutes after an agreement began moves E30 at the same epoch, onto the same station, as the one that ran on, and 0 of 45,443 held integers differ in 40 minutes.

**Known cases** (`sl_known1`): eight of eight moves right. E02 with S02 planted, the one wrong step of the desk's reading (0.19 cycle), does not come up: E08's move at 12:51 changes the network before it.

**What the truth reader cannot see:** a GPS reading is ambiguous by 0.53 cycle, one wide-lane cycle, and is settled by the free links where five agree. A GPS error of 0.38 to 0.5 cycle without
five agreeing links would read as small. Galileo has no such band.

## 6. 2026-12-29: a correction and the host test, with round 59

**Correction to the table of section 5, row E.** "The same epoch in all 24" is wrong for one simulation. In D14 the planted
station is taken out ten minutes sooner with the key (time of week 315,630 s against 316,230 s). The bar was 10 minutes, so it
is met at its edge. Found by the second reading, which names no other simulation
(`D:/GnssProcessorSupport/gates/week_1228/sat_level/SECOND_READING_reader-59.md`).

**The host test asks the election's rule.** Beside the station question (`network.station_verdict_question`, card SVD6) the
rule and the election did not ask the same of a host. The rule passed over a station barred for one constellation when it was
asked as host of another's satellite. It asked for a station whose links came back after a bar, which the election refuses:
the move was missed and the satellite left alone for 90 minutes. Both now ask `StationVerdictRecord::rolesBarredFor`. With
either key off nothing changes. Seen in no run; found by reading
(`D:/GnssProcessorSupport/gates/week_1228/pair/JOIN_HOST_TEST.md`). A bar that begins at the epoch of the request itself is
still met by the election alone, since the station verdict runs after the rule: that move is missed with the cause
`station_barred`.

## 2026-12-29: a request that moved nothing gives the 90 minutes back

The time in which a satellite is not moved again began at the request. A request that the election turned down (no arc, a slipped one, a barred station, no carry, a freed link), or whose family was not elected, moved
nothing and still cost the satellite 90 minutes. Named by two readings (`gates/week_1228/sat_level/SECOND_READING_reader-59.md`, `reports/reader-b_03.md`).

Such a request now gives the time back. A lasting cause does not bring a request at every epoch: the request ends the agreement, so the next one comes after ten more minutes of it, eight in 90 minutes (unit case). A move
that another row of the election took over keeps its 90 minutes, since the satellite's tie may have changed there. The run-end line counts the times given back.

**Seen in no run:** 32 band-moves in the three runs of the trial with a move (S03, S10, S13), none missed. The mend is held by its unit cases alone. With the key off nothing changes: 19 of 19 networks the
same in every table (`gates/cluster_drop/done/rd59_pairmend_off/page.md`).

## 2026-12-29: the guard against a datum receiver in question

**Why.** A vote says that a satellite and the integers of the voting stations disagree, not which of them is wrong. In the joint draw with the station question, S33 (Galileo's datum receiver, planted 13.9 cm off) had displaced
the satellites it ties itself. Ten stations that held only such satellites voted E24 away from its right level, at the epoch at which S33 was asked and left (`gates/week_1228/reports/pair-judge_04.md`).

**The form** (`network/ar/RingFixLevelGuard.hpp`; inside `network.ring_fix.level_agreement`, no new key). Every satellite of the tree hangs through its datum receiver, E24 too, so "tied through it" separates nothing. The tree
is cut at the receiver. The satellites of the largest branch are firm, all others open. A vote counts only when its station holds a firm satellite besides the one voted on. A request without five such votes that agree is refused and
gives its hold-off back. An open satellite becomes firm when it is moved, or when five stations hold it beside a firm one. The guard ends with the last open satellite. It has no time and no share as a constant.

The first form (`603c282`) took every branch with half the largest one's satellites for firm. The second reading showed a displaced branch of four beside three of five at S03 (`level_guard/SECOND_READING_5_reader-c.md`); on paper
such votes moved E12 and E36, which stood right. The form above (`eb576d6`) replaced it.

**Results** (task `lg_arms_b`, both keys on, beside the finished runs with the pair and no guard):

| case | without the guard | with it |
|---|---|---|
| S12 with a led receiver; observed day 146 (one move each, no question to a datum receiver) | | the same bytes in every table |
| S03, 5 moves after the question | all right | the same bytes, the events differ by the guard's rows alone; it stands 87 min |
| S33 11:00, E24's wrong move | made at 12:21 | refused, no vote of ten counts |
| S33 11:00, E21's move | 12:31 | **14:40** |
| S33 11:00, long level errors (3,055 satellite-minutes without either key) | 1,004 | **2,659** |
| S33 11:00, held link-epochs (471,915 without either key) | 508,429 | **481,982** |
| S33 11:00, wrong held link-epochs | 392 | 392 |
| S33 11:00, moves right by the draw's reading (under 0.10 cycle after) | 1 of 2 | **2 of 4** (E36 0.10, E02 0.11 at 15:46 and 15:50) |

**The guard as built stops the wrong move and loses most of the gain in that network.** It stands 211 minutes and refuses 15 requests. The five satellites that stand 0.24 to 0.41 cycle off after S33 left (E05, E19, E21, E25,
E33) do not ask at all: their free links are fewer than three times the links that hold them, and those holders hold displaced satellites alone. A vote that rests on the receiver no longer counts for a move and still counts
against one.

**On paper** (`guard5.py`, `g5_new.txt`, `g5_ask.txt`; not built) the rule is read on the counting votes alone, free and held, while a guard stands. At S33 all five then ask at 12:30:30, ten minutes after the question, all of them 0.24 to 0.41
cycle off. E24, E31 and E36 do not ask. The paper cannot show what follows a move. Requests of satellites within 0.10 cycle of their true level come only later, in readings where the earlier moves were not made: one at
14:26 (E21, -0.09), and several from 14:57 on in the run without the level rule.

**Key off:** 19 of 19 networks the same in every table, 7,944 unit cases, none failed (`lg_off_a`, on `603c282`; what followed touches the guard's own two files and its unit cases).

**The length of the guard** in the known cases, minutes (paper, largest branch alone; in brackets the first form): S10 26 (0), S25 40 (0), S33 17:30 43 (28), S13, S22 and S28 0 (0), S03 87 (87), S33 11:00 211 in the run.

**Known gaps, not built:**

- The guard begins with the question. Of 21 moves in the constellation of an asked datum receiver 14 came before it, all right. A satellite moved wrongly before the question keeps its hold-off against firm votes. An idea of the
  second reader: satellites moved within the hold-off are opened again when the guard begins. It would shorten such an error, not prevent it.
- The end "proven" cannot occur in the offered posture, where a datum receiver that is asked leaves at once.
- A datum receiver taken out by rule K has no guard. In 40 finished runs with both keys it did not happen.
- The satellite level without the station question is no posture to arm: in the S33 network 5 of its 10 moves were right.

**A restart.** The guard and the last guarded question are lines of the snapshot's chain memory section (`RAG`, `RAS`, `RAQ`), written with `network.state_snapshot_chain_capture` and read with `network.resume_chain_restore`. Without
these two the whole ring fix starts empty and no guard stands, nor does one begin, since the station is already out. The lines are held by a unit case; no run has been restarted while a guard stood.

**The count `n_held=1` of E24's move and "no held link" in the draw's report are both right.** S17's link on E24 was held in memory; its last row is at tow 302700, fifteen minutes before. The rule counts a held link that has no
data at the epoch.

## 2026-12-29: the guard's third form, votes that rest on the receiver count in neither direction

**The form** (`8e2b3ff`). While a guard stands the rule reads the links of witnesses alone, free and held: five free links that agree, three for each held one. A station that holds only satellites in doubt is no witness. Before, its
held links still spoke against a move, and the displaced satellites at S33 never asked (section above).

**Results** (task `lg_arms_c`, both keys on):

| | neither key | the pair, no guard | second form | this form |
|---|---|---|---|---|
| S33 11:00, long level errors, satellite-minutes | 3,055 | 1,004 | 2,659 | **957** |
| S33 11:00, held link-epochs | 471,915 | 508,429 | 481,982 | 495,107 |
| S33 11:00, wrong held link-epochs | 938 | 392 | 392 | 392 |
| S33 11:00, moves right by the draw's reading | | 1 of 2 | 2 of 4 | **7 of 8** |
| S33 11:00, the planted station adopted | 17:41 | not in the run | not in the run | 15:16 |
| S03, long level errors | 712 | 327 | 327 | **97** |
| S03, moves right | | 6 of 6 | 6 of 6 | 6 of 6 |
| S03, held link-epochs | | 514,341 | 514,341 | 513,798 |
| S03, a station at rest taken out | none | none | none | **S22, 02:20 to 04:26** |

- S33: E05, E19, E21 and E25 are moved at 12:31:30, E33 at 12:39, E18 at 13:37, E12 at 13:47, E04 at 14:23. E24, E31 and E36 are not moved. The one move that misses the reading's bar of 0.10 cycle is E19, from -0.246 to 0.104.
- S03: E04 and E31 are moved at 01:31:30 (01:45 and 02:02 before), E09 at 01:35 (02:02), E18 at 01:39 (02:47).
- S12 with a led receiver and observed day 146: the same bytes in every table.

**The harm: S22 at S03.** The station had hung on E10, one of the displaced satellites, and its own phase level kept that error when E10 was moved away from it. From 01:39 on all its Galileo links stand 0.2 to 0.4 cycle off and are refused, in
this form and in the second one alike. It is Galileo's datum receiver since S03 left. In the second form it still held E31 and E09 for a while and was not asked. In this form its satellites are moved sooner, seven of seven links are
refused, and the station question asks it at 02:20:30 and takes it out for 126 minutes. It returns at its held place. S43 is asked at 02:00:30 for the same kind of cause and stays in. **The level rule mends the satellites and leaves a
station that shared their error where it is.** Nothing here moves a station's level; that is not built.

**Not seen in any run:** a restart while a guard stands.

## 2026-12-29: a satellite that rises or comes back during a guard

Such a satellite was neither firm nor open, and no step made it firm: a station that held only such satellites was no witness for as long as the guard stood (named by the second reader). Since `13f0c96` the step "held by five stations
beside a firm one" runs over every satellite of the tree that is not firm (event cause `risen`). The guard still ends with its last open satellite and does not wait for the others.

**Result** (task `lg_arms_d`, the four arms of the section above): products, links and tree edges are the same bytes in all four. At S33 11:00 two event rows are new, E31 firm at 14:28 and E24 at 15:10. No move changes, so the table
above, S22 at S03 included, holds for this form as well. What the change does in a longer guard has not been seen in a run.

## 2026-12-30: armed in the seven two-system reference files, with the station question

`network.ring_fix.level_agreement` true, with `network.station_verdict_question` "quiet" (card [SVD6](../raim-qc/SVD6-STATION-QUESTION-INSIDE.md), section 12, which holds the table and the author's words). The two were judged as a pair (`gates/week_1228/reports/pair-judge_08.md`); this rule alone changed no byte in the four networks without a fault. In the draw 33 of 36 moves of a satellite's level were right and long level errors fell from 12,008 to 1,451 satellite-minutes. The draw's frozen bars refuse the arming; the managing session decided on the sums.

**Known losses, accepted with the arming**

- Six of 684 settled receivers of the second draw stand over 5 mm worse, the worst 22.4 mm, and WUH2 on 2026 day 145 stands 25.0 mm worse. The cause is found, the cure is not built.
- 2026 day 143 holds 1.31 % fewer links.
- A station with faulty data whose place is right is kept in, with more wrong links than before in those cases: 4,238 for 1,602 in seven cases, by the truth audit of the whole network.
- A station that truly moved stays out 4.2 hours for 2.1, the price of the second proof.

**Open here:** while only part of a constellation's levels are moved, settled receivers can stand up to 22 mm low (S18 and S58 at S01 02:00), and receivers are not told of a level that is open or slides. Telling them is measured (`gates/week_1228/reports/open-level_01.md`) and not built. Not in the GPS-only files: the pair was not judged there.
