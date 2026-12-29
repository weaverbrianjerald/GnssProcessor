# SVD6: the question to a station that stays in, answered by the return's own proof (continuation of card SVD4)

**STATUS**

- **id:** SVD6
- **topic:** raim-qc
- **status:** open
- **summary:** Rule K of the station verdict took 19 stations out in eight whole days, none of which had moved. New behind a key,
  default off: the count of refused links asks, by constellation, and the return's proof runs beside the network while the station
  stays in. Nobody goes out for want of an answer. Built so far: the count, the proof with its four ends, the saved state's line. The bar
  on new integers is not built.
- **dates in the text:** 2026-12-28
- **knobs / posture:** `network.station_verdict_question` ("off", "proof"), default "off", not armed.
- **code:** `network/qc/StationQuestion`; the count in `network/qc/StationAsk`; the adoption in `network/qc/StationReturn`
  (`stationReturnAdopt`); the line SQ in `network/state/StationMemory`.
- **run dirs:** none yet.
- **source:** the managing session's order of 2026-12-28 and its ruling 01. Gate folder `D:/GnssProcessorSupport/gates/station_question_1228/`
  (`DESIGN.md`; desk counts `desk/RESULT_desk.md`, `desk/RESULT_variants.md`, each with its forecast frozen before the count).

**Outcome.** Not run. The parts every form of the bar shares are built and covered by unit cases. Two desk counts on finished networks chose
between forms of the bar: the bar by constellation costs 0.66 of what rule K's removals cost in today's network, 1.22 with GPS L5 and 0.79
with BeiDou, and it is the only form under rule K's ratios of one side alone for both signals. A bar that begins only at rule K's naming
is cheaper and begins 100 minutes late at a station 50 cm off. Which form is built is the managing session's ruling.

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
| a restart from a saved state | the question stands (line SQ), a new proof begins |

**What a wrong place costs before any question** (desk, four networks of the simulator with a coordinate wrong from the first epoch): with 5 cm next to nothing,
with 50 cm thousands of wrong link-epochs, most of those at other stations decided before the question.

## 3. Which moves reach this test

An antenna that jumps in a running network is opened by route D of the earthquake response at the epoch of the jump (card
[SPC2](../network-vehicle/SPC2-EARTHQUAKE-RESPONSE-46B.md), section 9: 77 % at 5 cm, 99 % at 11 cm, all from 24 cm on, for one station with two systems), and an opened station is not
asked. Left for this test: a coordinate wrong from the start, a jump of about 5 cm or less that route D misses, a jump in a station's first ten minutes.
