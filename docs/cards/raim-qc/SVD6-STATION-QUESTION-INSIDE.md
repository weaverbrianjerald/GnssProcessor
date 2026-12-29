# SVD6: the question to a station that stays in, answered by the return's own proof (continuation of card SVD4)

**STATUS**

- **id:** SVD6
- **topic:** raim-qc
- **status:** open
- **summary:** Rule K of the station verdict took 19 stations out in eight whole days, none of which had moved. New behind a key,
  default off: the count of refused links asks, by constellation, and the return's proof runs beside the network while the station
  stays in. Nobody goes out for want of an answer. While the question stands the constellations that asked get no new integer. Tried on
  planted stations of the simulator; observed days not run.
- **dates in the text:** 2026-12-28, 2026-12-29
- **knobs / posture:** `network.station_verdict_question` ("off", "proof", "closing", "quiet"), default "off", and
  `network.station_verdict_question_roles`, default true, read with a bar only. Not armed.
- **code:** `network/qc/StationQuestion`, `network/qc/StationBar`; the count in `network/qc/StationAsk`; the adoption in `network/qc/StationReturn`
  (`stationReturnAdopt`); the line SQ in `network/state/StationMemory`.
- **run dirs:** `D:/GnssProcessorSupport/gates/cluster_drop/done/sq_planted1` and `sq_check1` (Linux).
- **source:** the managing session's order of 2026-12-28 and its rulings 01 to 04. Gate folder `D:/GnssProcessorSupport/gates/station_question_1228/`
  (`DESIGN.md`; desk counts `desk/RESULT_desk.md`, `desk/RESULT_variants.md`, each with its forecast frozen before the count).

**Outcome.** Tried on twelve planted wrong coordinates of the simulator (5 to 50 cm, six stations). With "quiet" nothing was decided wrong between
the question and its answer, at the station or elsewhere, and every place adopted lies within 1 cm of the true one. It costs 0 to 0.6 % of the
held links beside rule K, and gains 1 % where rule K takes a station at rest out with the wrong one. Two proofs were cut off at three hours, one of
them three minutes early; since then a proof that holds its integers goes on once. The end "near" was taken out. Observed days, BeiDou and GPS L5 are not run.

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
