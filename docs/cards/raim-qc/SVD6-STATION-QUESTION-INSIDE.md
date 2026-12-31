# SVD6: the question to a station that stays in, answered by the return's own proof (continuation of card SVD4)

**STATUS**

- **id:** SVD6
- **topic:** raim-qc
- **status:** open
- **summary:** Rule K of the station verdict took 19 stations out in eight whole days, none of which had moved. Behind a key, armed
  since 2026-12-30 in the seven two-system reference files: the count of refused links asks, by constellation, and the return's proof runs beside the network while the station
  stays in. Nobody goes out for want of an answer. While the question stands the constellations that asked get no new integer. Judged
  with card SLA's rule on planted stations of the simulator and on observed days.
- **dates in the text:** 2026-12-28, 2026-12-29, 2026-12-30, 2026-12-31
- **knobs / posture:** `network.station_verdict_question` ("off", "proof", "closing", "quiet"), default "off", and
  `network.station_verdict_question_roles`, default true, read with a bar only. Loader defaults unchanged; ARMED since
  2026-12-30 at "quiet" and true in the seven GPS + Galileo reference files, with `network.ring_fix.level_agreement` (section 12).
- **code:** `network/qc/StationQuestion`, `network/qc/StationBar`, `network/qc/StationSecondProof` (sections 10 and 11); the count in `network/qc/StationAsk`; the adoption in `network/qc/StationReturn`
  (`stationReturnAdopt`); the line SQ in `network/state/StationMemory`.
- **run dirs:** `D:/GnssProcessorSupport/gates/cluster_drop/done/sq_planted1` and `sq_check1` (Linux), `D:/GnssProcessorSupport/runs_sq2` (Windows).
- **source:** the managing session's order of 2026-12-28, its rulings 01 to 04, and ruling 01 to the second reader (2026-12-29). Gate folder `D:/GnssProcessorSupport/gates/station_question_1228/`
  (`DESIGN.md`; desk counts `desk/RESULT_desk.md`, `desk/RESULT_variants.md`, each with its forecast frozen before the count).

**Outcome.** A station whose links are refused is asked and stays in while its own receiver proves its place; one that is a constellation's datum receiver, or that its receiver finds more
than 4 cm off, goes out at once. On 26 planted stations of the simulator (section 8) all are proven within 6.3 mm, 47 questions at stations at rest take nobody out where rule K took out seven, and wrong integers fall from
13,339 to 7,608 link-epochs. **One frozen bar is missed, at one datum receiver (S03):** satellites it had shifted stayed off, receivers there did not fix. A trial with the level agreement of card SLA cures most of that. An
adoption needs two proofs (section 10): no adoption 12 cm off at S38, time out doubled at stations that moved. Two misses on observed days are mended (section 11). Armed on 2026-12-30 with card SLA's rule, its
losses named (section 12). A station 2 to 4 cm off is adopted by two receivers while it stays in, and every question ends within four hours (sections 17 to 20). BeiDou, GPS L5 and GPS alone are not run.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. Why

Card [SVD4](SVD4-STATION-VERDICT-DAY-147-AND-FIRST-LINK.md), sections 7.4 and 7.5: the question answered by a receiver with a new position
at every epoch called two stations at rest "moved" and took six out for want of an answer. The still receiver of the return was right in 23 of
23 proofs there, but it ran only after the station was out. Card [SVD5](SVD5-RETURN-PROOF-PLACE-TEST.md) added the place test for a proof that
settles 2 to 4 cm off.

## 2. The form

| part | rule |
|---|---|
| the count | network/qc/StationAsk: ten-minute windows, by constellation, 1e-3, from a station's seventh window in a row. Pairs only. A satellite that more than half of at least three links at other stations refuse does not count at the station |
| at the question | the station gives back the integers it decided since its last ordinary window and stays in |
| the proof | the return's still receiver and settle test, with the place test when armed, beside the network |
| settled at the held place | the question is closed; for two hours a new one needs a less probable count, and the search for a wrong first link runs |
| settled elsewhere, taken | the return's adoption, its integers given back, a cold entry at the next epoch |
| settled elsewhere, not taken | it stays in, an event says so, the proof goes on |
| not settled in three hours, or a stop of the whole network | the question stands, a new proof begins |
| a restart from a saved state | the question and its bar stand (line SQ), a new proof begins |

**The bar** (`network/qc/StationBar`), with the values "closing", "quiet" and "near":

| part | rule |
|---|---|
| whom | the constellations whose own count is not ordinary; the whole station when another one asks, or when the proof settles elsewhere and is not taken |
| what | no new integer (refused after the fraction test), no integer for a link that leaves the tree, and with `network.station_verdict_question_roles` no datum role |
| at its begin | what these constellations decided since the last ordinary window is given back |
| ends, "closing" | the question's closing |
| ends, "quiet" | also a window without a refused link of theirs, with evidence: at least half of the links it holds back came as far as the fraction test |
| ends, "near" | also the station's receiver excluding a place 20 cm off at three stated sigmas |
| while the question stands | the next window that would ask bars again; with "near" not while the receiver excludes a far place |
| after it | the links come back one an epoch, the most certain first; the datum roles with the first ordinary window with evidence |
| a returned station | back under a bar on the whole station to its first ordinary window with evidence, two hours at the latest |

**What a wrong place costs before any question** (desk, four networks of the simulator with a coordinate wrong from the first epoch): with 5 cm next to nothing,
with 50 cm thousands of wrong link-epochs, most of those at other stations decided before the question.

## 3. Which moves reach this test

An antenna that jumps in a running network is opened by route D of the earthquake response at the epoch of the jump (card
[SPC2](../network-vehicle/SPC2-EARTHQUAKE-RESPONSE-46B.md), section 9: 77 % at 5 cm, 99 % at 11 cm, all from 24 cm on, for one station with two systems), and an opened station is not
asked. Left for this test: a coordinate wrong from the start, a jump of about 5 cm or less that route D misses, a jump in a station's first ten minutes.

## 4. Planted stations, two sets (2026-12-28 and 2026-12-29)

A held coordinate wrong from the first epoch, five and a half hours of the record's simulator file, each forecast frozen before its runs
(`sq_planted1`: S05 and S48 at 5, 10, 20, 50 cm; `sq_check1`: S29, S36, S42, S27 at 6.2, 7.0, 8.4, 15.2 cm, held back as the check). Wrong: held
link-epochs the simulator's truth calls wrong.

| between question and answer | "quiet" | "near" |
|---|---|---|
| decided wrong at the station, 5, 20 and 50 cm | 0 | 0 |
| decided wrong at the station, the six cases of 6 to 15 cm | 0 | 3,683 |
| decided wrong at another station | 0 | 0 |

**"near" is taken out** (the row of section 2 and what it says of a far place no longer hold). It ended the bar when the station's receiver
excluded a place 20 cm off, 18 to 38 minutes after the question: a station 6 to 15 cm off was let go and decided wrong integers. A limit of 5 cm would
not have come before the answer at any station 6 cm off or more, and saves next to nothing where a station stands at its place, since "quiet" ends such a bar
within about half an hour.

**A proof at its limit.** Two of the twelve places were not answered by "quiet": S36 at 7.0 cm held right integers from the eighteenth minute on
and stood at 1.01 cm of stated height sigma for a bar of 1.0 when three hours were over; S05 at 10 cm got its integers after two and a half hours, because
a satellite that hung on the network through its own link stood a quarter cycle off for every station (a defect of the datum's handover on `main`, under
rule K as well; not this card's). New: at the limit a proof whose receiver holds its integers (the settle test's bar "hold") goes on once, for three
hours at most, with the event `sta_question_extended`; one without integers begins again as before. Card
[SVD3](SVD3-STATION-VERDICT-UP-AT-RETURN.md) tried the like for the return, with the height sigma alone open: nine proofs went on, all came back at the
right place.

**The datum roles.** Kept, they changed no wrong integer, but the level of that satellite stayed off for 89 minutes at 20 cm where it was right
after 20 with the roles given up.

## 5. A new draw with the proof that goes on (2026-12-29)

Seven unseen stations (S15 7.7 cm, S32 24.0, S26 48.2 from 00:00:30; S44 16.7, S30 5.7, S31 20.4, S02 14.5 from 12:00:30), the two proofs that had been cut off, and no
fault at both hours; "quiet" beside rule K, both on one Windows engine. Forecast `FORECAST_draw2.md` in the gate folder, frozen before the runs.

| bar | came |
|---|---|
| every asked station adopted by the end | seven of seven; S02 after the pull had taken it out, by the return |
| adopted within 2 cm of the truth | largest 10.4 mm |
| nothing decided wrong at another station between question and answer | **missed: 15,957 link-epochs at S02** (see below) |
| nothing decided wrong at the station under its bar; no quiet end before the answer | 0; none |
| no fault: nothing wrong, nobody out | 0 wrong of 538,249 and 538,446; three questions and none |
| no adoption over 2 cm off by a proof that went on; S15, S36 and S05 answered | 4.4, 1.3 and 6.0 mm, after 204, 180 and 180 minutes |

**The missed bar is a matter of the audit's frame** (found after the fact). S02 was the datum receiver of Galileo. The engine's truth audit reads every held integer in the frame of
the present chain, and after a change of root whole satellites count as wrong at every station. Counted without a frame (against the network without a fault, a
whole-cycle shift a station and a satellite taken out; `read/recount.py` in the gate folder) one link was decided wrong elsewhere, S07 on E02, held for 3.5 minutes. The
built-in user has the same error in both forms and without the fault. The counts of section 4 were made with the engine's audit; counted without a frame their zeros
stay zeros, and the wrong links they name at other stations before a question are none.

**Beside rule K,** the seventeen planted cases run in both forms, counted without a frame: 2,640 wrong link-epochs for 7,300, fewer in sixteen and as many in one; at other
stations 10 for 1,020. Rule K's stand at stations at rest that it had taken out.

**What else was seen.** A question bars one constellation, and a station that is another one's datum receiver keeps that role until its count asks too (S02: 40 minutes). S26,
adopted 10.4 mm from the truth, was taken out by the pull ten minutes later: under a return's bar it has no integers, and its carried position went 20.1 mm off for a floor
of 20 (one of 47 adoptions and returns). One in a hundred station-hours at rest has a proof that needs over three hours.

## 6. Corrections to section 5 from a second reading (2026-12-29)

Section 5 stays as written; these statements of it do not hold. The reading is `SECOND_READING_station-reader.md` in the gate folder. It sets every integer the network
imposes, held links and the links of the datum's tree, beside the simulator's truth (`reader2/closure.py`).

| section 5 says | corrected |
|---|---|
| the missed bar at S02 is a matter of the audit's frame; one link was decided wrong elsewhere | **a real miss.** After the question G06 was decided wrong at S19 and S37 and E02 at S07. The two on G06 became links of the tree and stayed wrong until 15:58 and 16:30. Of the marks between question and answer 97 % are GPS links, whose datum receiver (S13) never changed: right integers that hang on the two wrong links |
| the built-in user has the same error in both forms | its median, yes. Twelve receivers at rest on the products from 13:51 to 16:30: 14.4 mm in the middle for 4.2 under rule K and 4.5 without a fault; eight are worse than under rule K by over 5 mm |
| 2,640 wrong link-epochs for 7,300 | **2,510 for 4,620.** A station that goes out and returns starts its links anew, and its integers change by the whole cycle of the wind-up; the recount took that for a wrong integer, 2,680 times under rule K |
| at other stations 10 for 1,020 | **10 for 0** (held links) |
| seventeen planted cases run in both forms | seven ran the code with the proof that goes on (1fba0ac). Ten ran 3a4612f, and four of those (S05 and S48 at 20 and 50 cm) ran the form "near" |
| held links 1.0 % more at the most (Outcome before this date; the ledger) | +1.04 % is a run of "near" (S05, 20 cm). "quiet" itself reached +0.42 % (S15) |
| S26 went out by the pull because it has no integers under a return's bar | **no.** At its new place it stood within 0.1 mm of its held coordinate. The 20.1 mm were read in the epoch of the adoption, before the move, against the old coordinate |

**The truth audit** (`network/ar/RingFixDecide.cpp`) closes each held link through the tree and judges held links only: one wrong link of the tree marks every link behind it
and is never named. Counts of wrong integers for this card are made with `closure.py` from here on.

## 7. Two mends and the ends of a question (2026-12-29)

**A datum receiver that asks goes out, role and data in the same epoch.** What happened at S02: at 13:51 the bar took Galileo's datum role from it while its data stayed. A
barred station keeps no integer for a link that leaves the tree, so every Galileo link of S02 was opened at once and nothing tied its carried values to the new frame: its code
stood up to 41 m off for four and a half minutes, 81 carried values were begun again, and G06 shifted for the whole network. Two forms were possible: the role and the data leave together, or the
question waits until the role is handed over. The first is taken, for three reasons. The verdict's out edge is that handover already, on `main` and without a gross line in the
same case (rule K, 14:00:30). The station is the one whose wrong coordinate the whole constellation is read against, so it should leave first and not last: S02 kept the role for 40
minutes after its question. And waiting would need a new re-coupling path of its own. **The price:** a datum receiver at rest that is asked goes out until the return has proven it, as under rule K; there is
one a constellation among all stations. The edge is `sta_ask_ended` (cause `datum_receiver`) and `sta_out` with the station and the constellations, counted at the run's end. A station under a
question is elected nobody's datum receiver, of the other constellations either. With `network.station_verdict_question_roles` false, and with "proof", no role leaves and nothing changes.

**An adoption drops what the pull had read of the old place.** S26 did not go out for want of integers. The pull reads a station's carried offset in ten-minute windows and leaves a station's first
hour after a re-birth out. S26 was adopted in the epoch that opened a window: that one epoch, read before the move, gave 20.1 mm against the old coordinate, the window before it had counted as
well, and the close named it as two in a row. A station that goes out has its windows cleared; an adoption by a question's proof has no out edge. Now it clears them, with the event `sta_pull_restarted`.

**The ends.**

| what has no end, or forgets | mend, or why it is right |
|---|---|
| the proof begins again after six hours, and again | **right.** Each beginning is an event with its cause and is counted. An end without an answer would either take the station out, which is what the question is there to avoid, or let it fix integers at a place nobody has proven |
| a bar set by a question has no time limit | **right.** It does not stand on its age: every ten minutes it is read again, and it ends at the first window in which none of the links it holds back is refused. A limit in hours would end it while they are still refused |
| a restart forgets that a proof had gone on | **right.** Both limits count the time of a receiver, and after a restart that receiver begins cold. Remembering the extension would give a cold receiver less time than any other |
| "holds its integers" was read from the last epoch with a solution, however old | **mended:** that epoch may be ten minutes old at most (one window of the count), or the proof begins again |

**What a wrong station costs while it stays in.** S32, 24 cm off, stayed in for 174 minutes with its links open. Its data drew the satellites' levels along (0.08 cycle root mean square in the narrow lane for 0.04
under rule K, which had taken it out), and the built-in user stood 3 to 8 mm from the run without a fault; after the adoption that faded to 2 mm. It is the price of staying in and not a fault of an edge.

**A third mend: a station far from its place goes out at its receiver's word.** The ruling's bar on receivers (the middle within 2 mm of rule K's, none worse by over 5 mm), read on the known cases
before the new draw was frozen, was missed by the form with the first two mends alone: S32 (24 cm) 8.6 mm in the middle for 6.1 and one receiver 17.0 for 3.9, S26 (48 cm) 8.2 for 6.8 and one 16.2 for
7.4. The price named above is too high for a station that far off. Its own receiver knows it long before it has settled. In all runs with a question read so far:

| the receiver holds its integers and stands more than 4 cm across, by five of its stated sigmas | planted stations | stations at rest |
|---|---|---|
| ever, at a ten-minute reading | 33 of 33 questions | 0 of 33 (the farthest 1.1 cm) |
| how long after the question | 30 within 55 minutes, 26 of them within 35; three after 160 to 210 (S05 and its late integers) | |

So with a bar that word ends the question: the station goes out by the verdict's out edge (`sta_out`, `sta_ask_ended` with cause `far`, counted), and its receiver goes along, so that the proof loses no time
and keeps its one extension past three hours. Four centimetres is the distance from which the return adopts a settled place without the place test: the word anticipates that proof and overrules nothing.
What the form is for stays: a station at rest is not taken out on a count of refused links. Rule K did that four times in the 23 planted runs read.

## 8. The proof of the three mends, on one code (2026-12-29)

Code 999d85103, Linux, "quiet" beside rule K, 58 runs. Forecast `draw4/FORECAST_draw4.md` in the gate folder (ffc5a0e1563e8526), frozen before the nine new cases were run. New: datum receivers S03 and S10
(Galileo), S07, S13 and S01 (GPS), 7.3 to 9.9 cm, from 00:00:30, 12:00:30 and 16:00:30; S16 6.0 cm, S34 33.5, S12 6.5, S14 27.3. The seventeen known cases ran again. Wrong integers by `closure4.py`: held links and the
tree's links beside the simulator's truth, every epoch.

| bar | nine new cases | all 26 |
|---|---|---|
| three datum receivers asked, both systems, two hours or more | five, three hours | six |
| every asked station proven by the end | 9 of 9 | 26 of 26 (rule K: S15 and S36 not) |
| adopted within 2 cm of the truth | largest 6.3 mm | 6.3 mm |
| 0 wrong at stations at rest from question to answer | **missed by the letter:** 2 link-epochs at S03, in the question's own epoch, in both forms alike; "quiet" ends them there | the same two |
| no gross line at a datum receiver that asked | 0 | 0 |
| nobody out for good after its return | nobody | nobody |
| receivers: the middle within 2 mm of rule K's, none worse by over 5 | **missed at S03:** one 17.5 mm worse, two never fix. Met at eight | met at S02, S32 and S26 |
| no fault, three hours: 0 wrong, nobody adopted or out | 0; nobody | |

| beside rule K | nine new cases | all 26 |
|---|---|---|
| held links | -0.56 %; **S03 -7.9 %**, the others -0.3 to +1.9 | -0.14 %; without S03 +0.15 % (-0.5 to +1.9) |
| wrong link-epochs at the planted station, held and tree | 3,256 for 5,202 | 7,608 for 13,339 |
| at stations at rest | 218 for 229 | 218 for 229 |
| stations at rest taken out | 0 for 3 | **0 for 7** (47 were asked) |

**S03.** Its 9.9 cm had put five Galileo satellites 0.24 to 0.41 cycle off for the whole network before it was asked, in both forms. After it left at 01:20 E09 and E18 stayed off and E25 came to 0.49; three satellites
stood locked for three hours. Under rule K, where S03 stayed until 03:20, all were right from 03:00. It is the level of a satellite that hung on one station (card SLA, `network.ring_fix.level_agreement`), which acts under
either form; here the early handover met it at its worst. The other four datum receivers were free of it within the hour.

**With the level agreement, a trial** (development, no proof: S03 is known; both branches merged in a scratch tree, `network.ring_fix.level_agreement` true on both sides; forecast 33e794ed8bdbb7a8).

| | without the key | with it |
|---|---|---|
| S03, held links beside rule K | -7.9 % | **+2.9 %** |
| S03, the lock alarm after the handover | three hours | 90 minutes |
| S03, receivers: middle beside rule K; worst | 8.9 for 7.2 mm; 17.5 mm worse, two never fix | 7.1 for 6.4 mm; **12.2 mm worse at S30, which fixes 20 minutes later** |
| S02, S05 at 10 cm, S30 at 5.7 cm: held links with the key beside without | | +1.7, +0.8, +1.5 % |
| no fault from 00:00:30 | | the same product, no move |

By its own refutation line the trial is missed as well: one receiver is over 5 mm worse. The two branches merge without a conflict in the code and do not compile together: `ChainElection::barred` asks for the constellation here
(one call in the level agreement's host test, `solve/ChainDatum.cpp`).

## 9. The proof after "far" begins with a new receiver (2026-12-29)

Section 7 sent the receiver that said "far" out with its station. That receiver was begun at the question, so inside whatever had made the station's links refused. `pair-judge` built the case in which that
is wrong (`gates/week_1228/pair/WRONG_RECEIVER.md`): for two hours the codes of a sound station point 1.2 or 2.4 m away. Its receiver takes wrong integers and keeps them after the fault.

**The mend:** the question's receiver ends with the question, and the proof begins at the out edge with a new one, as after every other out edge. It keeps the one extension of a question's proof. Event
`sta_user_started` with `cause=far`. Not taken: a second receiver that has to agree before the station goes out. It would keep a station that did move in for half an hour or more longer, which is the harm "far" was
made to end.

Simulator, 00:00:30 to 08:00, both keys of the pair on, code 8815038 beside bae7b91. Known cases, a trial; forecast `gates/week_1228/pair_mends/FORECAST_six.md` (2bed7c3bec129c27), every line met.

| station | before | now |
|---|---|---|
| S05, codes led by 1.2 m | out 02:15, **adopted 8.0 cm off** 04:20 | out 02:15, back at its held place 04:13 |
| S05, 2.4 m | out 02:20, **adopted 8.3 cm off** 04:15 | out 02:20, back at its held place 04:22 |
| S40, 1.2 m | out 02:10, **unsettled** 07:10 | out 02:10, back at its held place 04:26 |
| S40, 2.4 m | out 02:40, **unsettled** 07:10 | out 02:40, back at its held place 04:45 |
| S20, 1.2 and 2.4 m | never out | the same bytes |
| S16, moved 6.0 cm | out 01:45, adopted 03:43 | out 01:45, adopted 04:14 at its true place |
| S03, S10, S13, datum receivers that moved | | the same bytes: they go out at the question, before it has a receiver |

The wrong links of the network at S05 and S40 are the same ones as before; none is new.

**The price:** a station that moved gives up what its proof had done since the question. At 19 of the 20 known stations that went out by "far" that is 30 to 55 minutes (middle 35), at one 160.

**Not mended here:** the return's proof itself accepts a receiver with wrong integers when it begins inside the fault, under rule K as well (S05 with 2.4 m, adopted 8.5 cm off).

## 10. An adoption needs two proofs (2026-12-30)

The second joint draw (`gates/week_1228/reports/pair-judge_08.md`, bar 25) refused the pair, among others, on this case: the codes of S38, a station at rest, point 2.4 m away for four hours. It is asked at 08:10
and goes out "far" at 08:50. Its new receiver (section 9) begins inside the fault, settles after the fault has ended, and the station is adopted 12.4 cm off at 12:16. Section 9 did not take a second receiver that has to agree
**before the station goes out**. This one comes after that edge: a station that moved is out as early as before and comes back later.

**The rule** (`network/qc/StationSecondProof`, inside `network.station_verdict_question`, no new key). A proof that settles away from the held place is written down and moves nobody. A new receiver begins at the next epoch. Where it settles decides:

| the new receiver settles | the station |
|---|---|
| at the place written down | is adopted there |
| at a third place | stays out; that proof is written down instead, one more receiver begins |
| at the held place | returns there at once |

- "Away" is the return's own test (2 cm and three stated sigmas; under 4 cm the place test, at each of the two). "Agree" is five times the root sum of squares of the two proofs' stated sigmas, across and up apart; it came to 14 to 20 mm across.
- It holds for every station out while the key is on, whatever took it out. A question whose own proof settles at a new place takes its station out by the same way; before, such a station was adopted while it stayed in.
- What is written down belongs to one out edge, crosses a restart (station memory, line SF) and is dropped at an operator's coordinate. The receiver under way is not saved and begins again.
- Edges: event `sta_second_proof` (prove, agrees, differs, held), a line at the run's end.

**Why not the cheaper form.** The first receiver's own codes could say whether it lived through a fault, and only then ask for a second. On the simulator that parts the cases: the worst five minutes of codes stand at most 4.7 of their own
sigmas above their stated variance at 27 stations that moved, and 48 at S38. On observed days it says nothing: ten settled proofs read 0.10 to 0.41 of the stated variance, so codes with half as much noise again would still pass everywhere. The number stands in the events (`code_worst`) and decides nothing.

**Runs.** Simulator, both keys of the pair on, code 70b53d2 beside 6a6e1f4, Linux; tasks `sp_arms_a`, `sp_arms_b`, `sp_hard_a`, `sp_long_a`, `sp_off_a`. Known cases, a trial. Forecasts frozen before the runs: `gates/week_1228/second_proof/FORECAST.md` (59c63ddd99908368) and `FORECAST_hard.md`.

- **S38, four hours of wrong codes:** the first proof settles 12.4 cm off at 12:16 and moves nobody. The run ends at 14:30 before the second does. In the same case with a longer run the second settles at 14:35, 0.8 mm from the held place, and the station returns there. Before: adopted 12.4 cm off.
- **S38, two hours:** the same products, links and events; the led S49 and S50 with four hours have the same products and events too.
- **29 planted stations of the two draws that moved:** every first proof settles at the epoch at which one proof adopted. The second agrees at all 28 whose run lasts long enough, 0.2 to 9.2 mm apart. No third was needed.

| 27 stations back within their own run | one proof | two proofs |
|---|---|---|
| hours out, middle | 2.1 | 4.2 |
| hours out, sum | 57.4 | 114.9 |
| from the true place, middle and largest | 2.1, 5.4 mm | 2.6, 6.9 mm |

**The price:** the time out doubles, 1.5 to 3.2 hours more a station. Two of the 29 (S31 07:00 and 18:30) are not back when their run ends. The second proof makes no place better: all 29 first proofs were within 6.0 mm. Held links of the network fall by 0.3 to 1.4 % at the stations that moved,
wrong ones are unchanged in every network compared (22, among them four led ones). In one network (S32) a station at rest, S33, is asked at 21:40 as a datum receiver and is out for 1.9 hours, which did not happen with one proof.

**Harder cases of the builder's own** (codes 2.4 m off for four hours at S05, S12, S23, S40, S43, for six at S05, S38, S40): nobody is adopted, but no first proof settles away from its place either, so they do not try the rule. Six of the eight end one proof or more unsettled and three are not back after ten or
twelve hours. **The rule rests on one case, S38, and its unit cases.**

**Key off:** 19 of 19 networks the same bytes in the products and every table; 7,966 unit cases, 7,909 passed, 57 skipped, 0 failed. Four undoings (agreement, settle limit, operator's coordinate, saved line) are each caught by a case.

**Not shown:** two receivers that both begin inside one fault; a network that is itself wrong at the station (both would agree); observed days, where a still receiver's place errs by 8.4 mm and its stated sigma may be too small for "agree", so that a third proof is asked more often; a restart between the two proofs in a run; receivers.

## 11. A receiver that moves is no witness, and a station asked again begins afresh (2026-12-30)

Two misses of the second draw on observed days (`gates/week_1228/reports/pair-judge_09.md`, points 3 and 4). `main` b0cb278 is taken in. No new key, no new constant.

**A word counts only while the estimate stands.** On day 153 the receiver of KIT3, a station at rest, drifted from 9 to 41 mm in an hour while it stated 1.7 mm, and its word "far" took the station out. "Far" and a new place are now read against the closes of the last half hour with
integers held: the estimate may have changed across by five of the sigma stated at each. In runs already there KIT3's word stands at 8.0, every other "far" at most at 2.4, stations that moved at most at 1.3.

- *First form: the word withheld, the receiver left to run.* It stood still 54.5 mm off half an hour later, and "far" took KIT3 out at 11:40. The next receiver found the held place to 0.4 mm.
- *The form kept: the receiver is dropped at the withheld word* (event `sta_word_withheld`, `sta_question_again` with `cause=moved`) and a new one begins, for a question as for a station out.

**Asked again within two hours of a closing at the held place, a station begins afresh when that question closes there too:** its integers given back, a cold entry, the bar of a return, no datum role for an hour (event `sta_fresh_start`). It has not been out, so a later naming is a first one.

- *First form, as ordered: at every closing at the held place.* It cured MBAR and cost more than it gave: held links of the seven observed networks 0.82 % fewer together, 1.56 % in the worst; of the simulator's networks without a fault up to 0.63 %. Most stations go on well after a first closing.
- It also halved the wrong links of S38 with 1.2 m for two hours (743 for 1,563). The form kept does not, since S38 is asked once there.

| known case, both keys | section 10's code or the draw's | now |
|---|---|---|
| KIT3, day 153 | out 10:50, not back when the run ends at 12:00 | never out; closed at its held place at 11:59 (run to 15:00) |
| MBAR, day 143 | asked three times, 2,810 held link-epochs | asked twice, afresh at 21:15, 4,464; 13 links and more from 22:00 |
| held links, seven observed networks | 2,668,280 | 2,669,292 (+0.04 %), the worst -0.06 %; four of the seven the same bytes |
| 15 simulator cases, among them S38, S49, S50, four without a fault | | the same products as before the two changes wherever there is a run to compare (14) |

Tasks `sp_obs_c`, `sp_sim_c` (every closing), `sp_kit_a` (the first form of the drift rule alone), `sp_obs_d`, `sp_sim_d` (the second form of the fresh start), `sp_fin_e` (both as kept: nine cases, eight the same products as `_d`, KIT3 the ninth). Forecasts `FORECAST_2.md` to `FORECAST_4.md`, each frozen before its runs; missed: the
cost of the wide fresh start (I had 0.3 %).

**Not shown:** each rule acts at one station of one day. Why KIT3's receiver drifts and what in MBAR's state makes its links refused is not known. YKRO on day 143 stays as it was: its question is not closed before midnight. No run restarts inside a question that was asked again; a unit case carries the saved line.

## 12. Armed in the seven two-system reference files, with the satellite level (2026-12-30)

`network.station_verdict_question` "quiet", `network.station_verdict_question_roles` true and `network.ring_fix.level_agreement` true (card [SLA](../network-vehicle/SLA-SATELLITE-LEVEL-AGREEMENT.md)) in golden_field_refound and golden_sim_refound and through them in golden_field_n143..n147_refound, by the managing session on the author's words of that day: "We should activate any fixes that are overall helpful. I don't care about a loss of a few mm when the fix solves a problem that causes tens, or more, mm error."

**The frozen bars of both joint draws refuse the arming** (`gates/week_1228/reports/pair-judge_04.md`, `pair-judge_08.md`; the second by bars 9a, 10, 11, 14 and 25). The managing session decided on the sums:

| the second joint draw, both rules against neither (6a6e1f4) | with | without |
|---|---|---|
| wrong links at the eighteen moved stations | 3,397 | 17,085 |
| wrong links at rest | 0 | 137 |
| stations at rest taken out, hours, observed days included | 2, 3.7 h | 27, 51.2 h |
| long level errors, satellite-minutes | 1,451 | 12,008 |
| settled receivers better, worse by over 5 mm | 26, 6 | |
| held wrong, tree wrong, 28 pairs of simulator runs (truth audit) | 7,143, 5,871 | 12,211, 15,405 |
| held right, the same runs | 14,400,970 | 13,994,556 |

The draw ran before the second proof of section 10. That one was tried at 183659c on known cases (`pair-judge_10.md`): eleven of twelve conditions met, no adoption 12 cm off, KIT3 never out; the held links of day 143 missed.

**Known losses, accepted with the arming**

- Six of 684 settled receivers of the second draw stand over 5 mm worse, the worst 22.4 mm, and WUH2 on 2026 day 145 stands 25.0 mm worse. The cause is found, the cure is not built.
- 2026 day 143 holds 1.31 % fewer links.
- A station with faulty data whose place is right is kept in, with more wrong links than before in those cases: 4,238 for 1,602 in seven cases, by the truth audit of the whole network.
- A station that truly moved stays out 4.2 hours for 2.1, the price of the second proof.

**Not in the GPS-only files:** they run no station verdict for the question to act on, and the pair was not judged there. The frozen and BeiDou lineages are unchanged. A saved state written without the key is not taken for the station memory (fingerprint token `station_verdict_question=1`), so the library of saved states is written anew.

## 13. Five mends after the trial (2026-12-30)

The trial on 183659c met eleven of twelve conditions; day 143 held 1.31 % fewer links than without the key (1.0 % allowed), at MBAR and YKRO (`gates/week_1228/reports/pair-judge_10.md`). Order: `gates/week_1228/orders/second_proof_mends.md`. No new key.

**1. A station refused again after a closing at its held place begins afresh at once, where it has nothing to lose.** When: its links still come back from the bar that stood at that closing (its easing), so no ordinary window came since its place was proved, and none of its links holds once the question has taken back the integers decided since the last ordinary window; else the question opens as before. No number of minutes: of the 15 askings within two hours of a closing on file, the nine of up to ten minutes stand under the easing. Of the six later ones four, after 20 to 26 minutes, followed a fresh start, one came after an ordinary window (32 minutes) and one after 100 minutes. (The message of 12ce6d0 counts these six wrongly.) At a second closing only while the bar stands. Once in a row of questions, each asked within the wait after the one before.

- *First form (12ce6d0): at once whatever the station held.* On the record's own hours it lost links: day 146, SGOC 1,086, and day 153, COCO 573; both held on through a question and gave 11 and 8 links up for a fresh start. Of the ten askings under the easing on file four hold nothing after the question's own taking back (MBAR, SOLO, two in lasting faults), the others 2 to 8 links. In lasting faults the first form left fewer wrong links (6,036).

**2. A question's receiver is read for drift at every window's close,** its integers held for the half hour that is read, and "far" counts only while its phase ratio is within the settle test's 0.38.

**3. The second receiver dropped within one question takes the station out.** No case on file reaches it; a unit case does.

**4. "Agrees" may be said before the second receiver's stated sigma suffices,** its other four bars standing, at a window's close: the held place is more than five of its own sigmas away, the first proof's place is not, and across the two differ by at most three of the root sum of squares of two proofs like the first (9 to 13 mm by what each states). The first proof's place is adopted then. A second proof that settles is adopted at its own place, as before.

- *First form, as ordered (2498edc): the first proof's place always, the second's own sigma in the bar.* Three of the four creeping antennas that agreed were adopted 12 to 15 mm behind; one of them had been adopted 4 mm off before. No cap in millimeters is built: across, the second states at most 4.0 mm when it agrees, but the bar with that sigma in it is 16 to 25 mm wide, and that, not the sigma, let the antennas through.

**5. The saved line SQ is read in its older forms** (13 and 15 fields). A damaged line SQ or SF costs its own station's state and is said, and no longer brings back the signal check's warm-up. A damaged line of any other kind still does; that rule is the section's (`StationMemory.cpp`, the condition on malformed lines) and is not touched.

| case | 183659c | now |
|---|---|---|
| day 143, held links beside today's 384,388 | -1.31 % | -0.89 % |
| MBAR from 20:30, today 5,517 | 3,825 | 4,981 |
| YKRO from 18:30, today 3,854 | 429, question open at midnight | 884, closed at the held place 23:36 |
| KIT3, day 153, to 15:00 | asked, a word withheld, afresh 11:59 | asked, its receiver replaced 10:15, closed 11:50 with its links kept; +679 |
| days 146 and 153 from midnight, held links | 401,544 and 399,410 | 402,748 and 399,410 |
| eight observed days together | -0.42 % | -0.39 %, the worst -0.93 % (day 154, untouched) |
| nine faults of ten hours, wrong links | 7,423 | 7,151; held links +0.02 % |
| S38, 1.2 m for two hours, wrong links | 1,563 | 1,563: it is never asked again |
| 18 planted stations, hours out in the middle | 4.3 (one not back) | 3.1 (all back), at most 6.0 mm off |
| S26, S32, held links beside today | -1.10 %, -1.62 % | -0.49 %, -1.35 % |
| S38, four hours | back at its held place 14:35 | the same bytes |

**What each gives up.** YKRO's new receiver finds no integers for two hours and twenty minutes and holds a quarter of today's links. S32 stays over 1.0 %: two thirds of it is S33, at rest, asked on small counts while it is the datum receiver and out for 1.9 hours. Under a fault that lasts, S43 holds 1,372 links fewer and half as many wrong ones; S12 990 more, 147 of them wrong.

**Not used before the last form was fixed:** six planted stations, back after 3.2 hours in the middle, five by the early word, none over 5.2 mm off. At S33 the first proof stood 12.2 mm off: the early word was refused, and the station was adopted at the second's place, 2.4 mm off. Six creeping antennas at 10 and 15 mm an hour: four the same products as on 183659c. The other two were adopted by the early word while they still moved. S51 at 10 mm an hour: 18.5 mm behind, 11.1 mm on 183659c, asked again an hour later, 2,139 link-epochs fewer (0.29 % of the network's). S39 at 15 mm an hour: 17.2 mm behind, where 183659c did not adopt it. Both stay under the 2 cm the return calls a move, no wrong link in either form. The second receiver's own place stood 8.1 and 9.7 mm behind there; at the planted stations it is the worse one at its largest (7.9 mm for 6.0).

**Keys forced off,** `main` 203d5cf taken in: 19 of 19 networks the same bytes in the products and every table; 7,997 unit cases, 7,942 passed, 55 skipped, 0 failed. **As armed, beside 203d5cf:** 18 of 19 networks the same bytes; day 146 holds 402,748 links for 401,544; no wrong link on the simulator in either. Seven undoings are caught by seven cases (before the second form of point 1, whose own case has both edges).

**Not shown:** receivers; a restart in a run; the bound in a run; the early word on an observed day, for no station was adopted on the eight.

Not reached either: S38, S49 and S50 of the draw, faulty data at a right place, give the same products as 183659c (`sp_m7`).

Tasks `sp_m1` to `sp_m8`, `sp_m6c`, `sp_rec_new`, `sp_rec_old`, `sp_off_m` to `sp_off_o`, `sp_arm_n`, `sp_arm_o`; forecasts `FORECAST_m1.md` to `FORECAST_m7.md`, `FORECAST_m1c.md`, `FORECAST_mg.md` to `FORECAST_mg3.md`, frozen before their runs.

## 14. A question reads an opened station from where the network carries it (2026-12-30)

Found in the frame's draw (`gates/week_1228/reports/frame-proof_02.md`, bar H10): with the field of moved stations and their places on, the question took JUNT and P375 out, 1 and 3 mm from their true places. Order: `gates/week_1228/orders/question_place.md`. No new key; with `network.station_open_move_field` off nothing changes.

**Traced before any change** (`gates/week_1228/question_place/TRACE.md`). An opening lets a station's coordinate go: the move is carried as an offset, the held coordinate stays, and the question read its receiver from there. When JUNT and P375 went out the network carried them 1.6 and 3.4 mm from their own receivers' places. Two more, KFRC and PSPT on observed days, had been opened without having been read over the stop: the network carried them 51 and 121 mm from their receivers and said that it knew the place to 17 to 28 mm.

**The rule.** A station whose opening has ended is read from the carried place, at every epoch the present one, all offsets of its proof moved along, so that the settle test and the drift see the receiver alone. "Far" and "settled away" are said in the root sum of squares of the receiver's sigma and the network's. Such a station does not begin afresh, since that puts a station back to its held coordinate. A station out is read from its held coordinate as before: two receivers have to agree there, whatever the network carried, and an adoption moves the coordinate.

| case, frame keys on both sides | mend tip 39fd8aa | now |
|---|---|---|
| JUNT, P375 | out as "far" | in; right links +0.24 % and +0.18 % |
| KFRC (qore_2), PSPT (qore_5) | out as "far" | in |
| KFRC (qore_4) | out as "far" | the same: never opened, held 49 mm from its receiver |
| the other 31 of 36 cases | | the same products |
| 23 simulator cases: wrong links, held and tree | 9 and 0 | 9 and 0 |

**With 2.5 hours more:** the cases' data end 15 to 35 minutes after the old removal, so no question closes in them. At their last windows JUNT and P375 stand 2.0 and 1.3 mm from the carried place, their stated sigma the only bar left (P375 steadiness too); right links +0.44 % and +0.35 %. The network's place of KFRC has come from 121 mm to 42 mm from its receiver's, with 19 mm stated.

**The bytes with the frame keys off,** beside the mend tip: 19 of 19 networks as armed, six cases of the trial, all products and tables the same; 8,001 unit cases, 7,946 passed, 55 skipped, 0 failed.

**Not mended here.** KFRC at qore_4 stays in on today's rule, whose route B opened it. With the field on 17 stations were over its limit where 18 are needed, and KFRC was not opened: that is the field's reading. And today's rule has the same fault at stations opened without the field: PSPT in rsim_3 went out while the network carried it with 40 mm stated. It is left, for the bytes of the armed posture have to stay.

Tasks `qp_r1`, `qp_q1`, `qp_o1`, `qp_same1`, `qp_long1`; forecasts `FORECAST_a.md`, `FORECAST_a2.md` in `gates/week_1228/question_place/`.

## 15. What a question lets go: links decided shortly before it, and while it stood (2026-12-30)

A station with faulty data whose place is right is kept in by the question and held more wrong links than where it had been taken out: 4,238 for 1,602 in seven cases of the second draw, whole network, held links and the tree's (`gates/week_1228/reports/second-proof_03.md`). `pair-judge` found two holes (`gates/week_1228/reports/open-level_02.md`). Order: `gates/week_1228/orders/question_place.md`, piece B. No new key.

**a. At a question** the integers decided in the hour before it go, in every constellation, beside those since the last ordinary window in the constellations that asked. The hour is the judge's count: half an hour leaves half of the wrong links, an hour and a half takes no more.

**b. At its closing at the held place** the integers decided while it stood go and are decided again, in the constellations the bar never held back.

- *First form (94ca866): in every constellation.* Of 130 links let go at 21 led stations 106 were of constellations the bar had held back, which got new integers only after a window without a refused link: none wrong. All 8 wrong ones were among the other 24. On the observed days it cost 0.30 % of the held links.

| wrong link-epochs, held + tree | without the question | 39fd8aa | a | a and b, first form | as kept |
|---|---|---|---|---|---|
| the seven cases | 1,602 | 4,238 | 2,529 | 1,633 | 1,633 |
| the other 14 led cases | 13,338 | 5,367 | | 3,027 | 3,027 |

Right links at the 21 led cases: 10,942,441 for 10,937,634. **Eight observed days:** held links -0.16 % beside 39fd8aa (a alone -0.12 %). Beside today day 143 comes from -0.89 to -0.69 %, days 144 and 154 from -0.92 and -0.93 to -1.06 and -1.07 %, all eight together from -0.37 to -0.51 %.

**Eighteen planted stations** go out and come back at the same minutes but one (five minutes sooner out), the places at most 6.0 mm off as before, wrong held links 2,541 for 2,602.

**Receivers.** 702 receivers of the observed days and the planted cases with 1,837 settled hours on both products: none moves by over 3 mm, 2.4 mm at most (WUH2, closer to its place), no first lasting fix more than ten minutes later or sooner.

**The record,** as armed beside 39fd8aa: ten of 19 networks the same bytes, the nine others 0.07 to 0.49 % fewer held links, no wrong link on the simulator; 8,003 unit cases, 0 failed. **With the three keys forced off:** 19 of 19 networks the same bytes as `main` 203d5cf.

**A warm start inside a question** (3e92749: line SQ carries the constellations held back; older lines are read, and let every one go). S23 with 1.2 m, state of 11:50:30, its bar just ended: up to the epoch before the closing the start holds the same links and integers as the run that goes on, products within 2e-7, events the same but for the question's receiver, whose proof begins again at a restart, and the simulator's own audit of the tree. So the closing comes later, 14:07 for 11:57. There the start lets go Galileo links only, as the run did; without the field four GPS links go too. While the bar stands the field changes nothing: the next refused window names the constellation again.

**Not shown:** a fault that outlives its question; which integers are wrong on observed days.

Tasks `qh_a1`, `qh_ab1`, `qh_ab2`, `qh_c1` to `qh_c3`, `qh_rx1`, `qh_rx2`, `qh_off1`, `qh_same1`; forecasts `FORECAST_b.md`, `FORECAST_b2.md`, `FORECAST_rx.md` in `gates/week_1228/question_holes/`.

## 16. 2026-12-30: the carried place after a return, and two limits of section 14

From the second reading of section 14 (`gates/week_1228/question_place/SECOND_READING_reader-c.md`, points 1 to 3).

**A station born again since its opening** is read from its held coordinate, which is then the proven one, and may begin afresh there. The opening's record outlives a removal and a return, and section 14's rule did not ask for this. No run on file has the case: it is shown by a unit case only. Inside `network.station_open_move_field`, no new key.

**Limit 1: after one large move no opened station of the network begins afresh.** With the place key every station that was read over the stop is opened (44 or 45 of 45 in each simulated case with a move). An opening that has ended never lapses, and the saved state carries it on. The fresh start of a station refused again at a place found right is therefore off in that network from then on, except at a station born again since or gone back at a give-back. Not beginning afresh at the old coordinate is right. A fresh start at the carried or the settled place is missing, and is not built.

**Limit 2: KFRC (qore_2) and PSPT (qore_5) are no gain, only no loss.** The table of section 14 shows them as "in" beside JUNT and P375. Against the planted moves their own receivers were right (11 and 22 mm off) and the network was wrong (113 and 73 mm off, with 27 and 22 mm stated) when they went out on 39fd8aa. Staying in, both have every link refused to the end of the data. The other way to the right place is the way out and two proofs. Which of the two gives them integers first is not shown.

## 17. A station that moved 2 to 4 cm gets an end (2026-12-31)

Found in the end-to-end run of the armed files (`gates/week_1228/reports/pair-judge_14.md`, bar 3): S18, moved 3.0 cm at 05:45, was asked at 07:21 and its question never ended; no link held from 14:00 to midnight. Order: `gates/week_1228/orders/question_band.md`. No new key.

**The trace.** From 07:46 its receiver stood 25 to 27 mm off with its integers held. From 08:16 the settle test lacked the stated sigma alone, and it took to 09:49 to settle, "elsewhere". The place test read it 16 times in the day and named no move: one epoch's phases knew the place to 3 to 74 mm, 17 mm in the middle. Nothing followed from "elsewhere" but a bar on every link; the proof went on to its limit at 13:21 and began again there and at each of the two stops.

**The rule.** A question's receiver stands 2 to 4 cm off when the settle test lacks at most the height's sigma, its east and north sigmas are within theirs, and the offset is a move by the return's own floors. After half an hour without a break that is a first proof: it is written down for the question (line SF of a saved state) and a second receiver begins, the station staying in. The second one agrees at a window's close within what two proofs like the first may differ by (section 13, point 4), or after its own half hour within the bar of section 10. The station is adopted at the weighted mean of the two, stays in and enters cold under the bar of a return. After half an hour at a third place the question closes at the held place. **Any question without an answer after four hours closes at the held place** (event `sta_question_limit`): section 7 had called the missing limit right. From 4 cm on, under 2 cm and at the place test's word nothing is changed.

- *First form (a683b84): both receivers had to settle first.* The second proof would have come some six hours after the question. The record's networks are the same bytes in it as well.
- **Why not one receiver:** of 1,085 questions on file, stations at rest stood there 14 times, eleven of them for at most 25 minutes, the others 35, 40 and 85 (the last under faulty codes).

| the simulator day, 23.5 hours | c8f415d | now |
|---|---|---|
| S18: end of its question | none | first proof 08:46, adopted 10:27, 186 minutes after the asking |
| S18, level distance 09:45, 12:00, 23:30 | 24.1, 21.9, 20.5 mm | 24.1, 2.4, 0.4 mm |
| S18, held link-epochs before and from 14:00 | 10,692 and 0 | 12,587 and 9,725 |
| wrong held link-epochs, tree | 236, 0 | 236, 0 |
| held links of the network | 1,526,126 | 1,538,492 |
| longest question; longest a station in the network held no link | open at midnight; 421 min | 186 min; 58 min |

**The other cases.** The record's 19 networks: the same bytes in the products and every table. The 21 led cases: 4,660 wrong link-epochs, held and tree, for 4,660; 19 of 21 the same products, in S49 and S50 with four hours of faulty codes the question ends at the limit, 51 and 54 minutes sooner than it had closed. Eighteen planted stations: none comes to the new rule, all come back.

**The price.** A station at rest that stands there for half an hour loses its receiver and closes later. A question about a fault that outlives four hours ends while the fault goes on.

**Not shown:** two receivers that disagree, in a run; an adoption of this kind on an observed day; a small move other than S18; receivers beside the station; a restart between the two proofs in a run. Not touched: moves of 2 to 3 cm that are never asked about.

Tasks `qb_net1` (first form), `qb_net2`, `qb_led2`, `qb_pl2`, `qb_S1`; forecasts `FORECAST.md`, `FORECAST_2.md` in `gates/week_1228/question_band/`, frozen before their runs.

## 18. The second reading of section 17: ends without a proof, the second receiver's half hour, and the limit (2026-12-31)

From `gates/week_1228/question_band/SECOND_READING_agent.md` and one case of the judge's. Where section 17 differs, this section holds.

**The four-hour limit applies at every offset,** not only 2 to 4 cm off. Section 17's "from 4 cm on, under 2 cm nothing is changed" is said of the band's rule alone.

1. **A closing without a proof is not taken for one.** After the limit, two places, or a mean within 2 cm nothing has shown that the held place is right. A station refused again within two hours was begun afresh at once with 3 mm stated for its place. Now it is asked in full, and a fresh start after a second such closing states the floors of "moved" (20, 20, 40 mm). The mark is the last field of the saved line SQ, written only where it is set.
2. **The second receiver stands for half an hour without a break too.** The mean of the two is read once more as a move (2 cm and three sigmas). The two together state the height within 10 mm, as one full proof does; until then the second one goes on.
3. **The second receiver may state up to 4 mm east and north.** The first one gives the place; the second one says which of two places it is, so it has to exclude the held one by five of its sigmas from the smallest move on: 2 cm over 5. What agrees is not widened by it.
4. **At the limit a second receiver that stands with the first is the answer,** the height as well known as it is. Without one the question closes at the held place, without a proof. A station moved 3.5 cm had been closed at its old place there, its second receiver stating 3.6 mm.
5. **An adoption in place begins the verdict's windows anew,** as they are for a station that was out. S18 had been asked again 24 minutes after its cold entry.

| the simulator day | c8f415d | section 17 | now |
|---|---|---|---|
| S18 adopted, after its asking | never | 186 min | 216 min |
| S18, level and 3D at 23:30 | 20.5, 20.7 mm | 0.4, 1.7 mm | 0.5, 3.9 mm |
| S18, held link-epochs before and from 14:00 | 10,692, 0 | 12,587, 9,725 | 10,449, 9,696 |
| S18, longest without a held link | 421 min | 54 min | **154 min** |
| wrong held, tree | 236, 0 | 236, 0 | 236, 0 |

**The 154 minutes miss the managing session's bar of two hours.** They are two bars on new integers in a row: the question's own, set again at 10:01, to the adoption at 10:57, and that of a return, to its first ordinary window at 12:31. From 11:50 on most of its links are refused by that bar alone.

**A station at rest in the band** (ENTR00USA, 2026 day 312; four arms of eight hours): in two its first receiver stood 21 mm off for half an hour and was written down at 03:00; the second one never came into the band, settled 14.8 mm off, and the question closed at the held place at 04:05, 51 minutes later than on c8f415d. No adoption in any arm. In the other two a stop fell into the question, and the limit ended it at 05:40, 45 minutes sooner.

**The record's 19 networks:** the same bytes as c8f415d in the products and every table. **The 21 led cases:** 4,660 wrong link-epochs, held and tree, for 4,660; S49 and S50 with four hours of faulty codes end at the limit as in section 17.

**Not shown in a run:** points 1, 3 and 4 (unit cases only), a mean within 2 cm, two places. A unit case reaches the band's rule through the question's epoch and fails without it.

Tasks `qb_S3`, `qb_entr3`, `qb_net3` (c2d078d), `qb_S5`, `qb_entr5`, `qb_net5`, `qb_led5` (5c96a83); forecasts `FORECAST_3.md`, `FORECAST_5.md`.

## 19. No new bar while a first proof stands (2026-12-31)

The managing session's word on section 18's miss. While a first proof 2 to 4 cm off stands, the question sets no new bar on integers and widens none, neither by a later window ("again") nor by a proof that settles elsewhere, and gives nothing back (event `sta_bar_spared`, counted). The bar that is there keeps its own ends. A return's bar is as before.

| S18 on the simulator day | section 18 | now |
|---|---|---|
| the bar of 10:01 | set, 8 integers given back, 56 min | not set (nor at 10:11) |
| adopted; the return's bar | 10:57; 94 min | the same |
| longest without a held link | 154 min | 98.5 min |
| integers decided while the first proof stood | 8, none wrong | 12, none wrong |
| level and 3D at 23:30 | 0.5, 3.9 mm | 0.6, 3.1 mm |

Wrong held 236 and tree 0 as before, held links 1,537,339. **The record's 19 networks:** the same bytes as c8f415d. **The 21 led cases:** 4,660 for 4,660. **The risk,** an integer decided at a station known to be 2 to 4 cm off, is read at one station; ENTR00USA had been barred before its first proof and decided none. Tasks `qb_S6`, `qb_entr6`, `qb_net6`, `qb_led6` (296334b); forecast `FORECAST_6.md`.

## 20. What a closing without a proof gives back, and the limit's adoption (2026-12-31)

1. **A closing without a proof** (limit, two places, a mean within 2 cm) under a first proof gives back every integer decided since it, in every constellation: with no new bar (section 19) they were decided at a place in doubt. The second such closing in a row begins the station afresh with or without a bar.
2. **At the limit a second receiver that agrees needs 20 epochs, two windows, in place of 60.** Section 18's point 4 never acted: S51 (3.5 cm) had stood there 58 epochs, its half hour begun anew when the height became steady (it had gone from +13 to +41 mm and back), S02 between 36 and 45.

| | TIP3 (edf85bb) | now |
|---|---|---|
| S02, 390 min after its move | closed at the old place, 21.0 mm level | adopted at the limit, 1.4 mm level, 8.1 in all |
| S51 | closed at the old place, 21.9 mm | adopted at the limit, 3.4, 6.5 mm |
| longest without a held link, S02, S51 | 102.5, 44.5 min | **122.5**, 66.5 min (two hours allowed) |
| S18 moved again under its second receiver, planted: two places at 10:57 | 11 integers decided, 9 held on | the 9 given back, nine links again after 14 minutes |

The simulator day is as in section 19, to the byte; the 19 networks are the same bytes as c8f415d; the 21 led cases 4,660 for 4,660. S02 and S51 are the cases point 2 is built on.

**The limit of the method:** at ENTR00USA (section 18) both receivers lay on one side of a right place, 21 and 14.8 mm off. The 2 cm floor stopped that adoption by about 5 mm, not a disagreement: an error of 2 cm or more that both share would still be adopted.

Tasks `qb_S8`, `qb_open8`, `qb_two8`, `qb_net8`, `qb_led8` (6d8a141); forecasts `FORECAST_7.md`, `FORECAST_8.md`.

## 21. What "in a row" means in sections 18 and 20 (2026-12-31)

A question follows another in a row when the station is asked again within the wait: two hours from the closing before. One asked later begins a new row, and the closing before it no longer counts. Either way it is a whole question with four hours of its own, so the four hours can repeat: the limit bounds one question, not the time that a station spends under questions.
