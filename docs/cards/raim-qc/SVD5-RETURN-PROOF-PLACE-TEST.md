# SVD5: a station is moved only when one epoch's own phases say that it has moved (continuation of card SVD4)

**STATUS**

- **id:** SVD5
- **topic:** raim-qc
- **status:** open
- **summary:** The proof of a station's return moved two stations by 22 mm although their coordinates were right: its receiver states
  2 mm from an hour of epochs taken as independent, so every offset over 2 cm counts as a move. New behind a key, default off: such
  an offset is taken only when one epoch's own held phases say "moved" in an F test at 0.1 %, with the receiver clocks, the
  wet delay, its two gradients and the height free and the size of the error taken from the same epoch.
- **dates in the text:** 2026-12-28
- **knobs / posture:** `network.station_verdict_place_test`, default off, not armed. It belongs to `network.station_verdict_return`, armed.
- **code:** `network/qc/StationPlaceTest` (the test), `stationPlaceProven` in `network/qc/StationReturnChecks` (its place in the return),
  `ConsumerSatRow::PhaseMisfit` (the receiver's phases against its model).
- **run dirs:** `D:/GnssProcessorSupport/runs_ruleK/still/` (the desk's receivers), `D:/GnssProcessorSupport/runs_ruleK/place/` (the planted moves).
- **source:** the managing session's order of 2026-12-28, on two finds of that night: SOLO00SLB by regional-loss and cards-census (GPS L5 networks),
  DJIG00DJI by the count over all whole-day runs (`gates/ruleK_1227/adoptions.py`). Gate folder `D:/GnssProcessorSupport/gates/ruleK_1227/proof_place/`,
  its forecast frozen before the first run (`FORECAST_2.md`, sha256[:16] dc2428638dda1ebf, in place of `FORECAST.md`, 249290d48af7795d).

**Outcome.** Open: built, its deciding runs not made yet. The desk says what the test costs. A station that really moved by 5 cm is found within
one proof in two cases of three, by 10 cm in five of six, by 3 cm in half of them; until then it stays out.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The defect

A station the verdict took out is processed by its own still receiver (card SVD, build 2). Once that has settled, an offset of more than
20 mm across and three stated sigmas replaces the held coordinate. The receiver states 2 mm. Over 41 settled proofs of whole days the offset
is 6.3 mm in the middle and 14.1 mm at 90 %, 3.5 stated sigmas in the middle where 1.2 are due. So the sigmas never decide, and
the 20 mm stand about three of the true ones from zero.

In 80 whole-day runs of ten network forms the return moved a station three times, two different cases, and each time the held
coordinate was right to a few millimeters on other days:

| station | network | moved | what the data were |
|---|---|---|---|
| SOLO00SLB, day 145, 16:26 | GPS L5, two forms | 21.9 mm south | six held satellites; two systems' clocks, the wet delay and the height leave one or no degree of freedom |
| DJIG00DJI, day 154, 10:50 | with BeiDou | 22.1 mm north-east | 20 held satellites that do show 20 mm north, and an hour later 4 to 8 mm: air that was slanted for a while |

Today's reference files carry the same rule. None of their eight whole days had such a case.

## 2. The test

One epoch, the satellites whose integers are held on two bands, their phases without the ionosphere. Let SSE_0 be the weighted sum of squares at
the held coordinate, SSE_1 the one with the east and north of the place free. Free in both: a receiver clock for each constellation, the wet delay, its two
gradients and the height, because each of them can look like a move. The chance of so large a gain at the held coordinate is
(SSE_1 / SSE_0)^(dof / 2), the tail of F(2, dof). The size of the errors is not stated: it is the epoch's own. Level 0.1 %.

A settled proof past the floors is taken only on that word. Without it the proof goes on (event `sta_place_test`, action `prove`) and is read again after 60
epochs, so that each reading has data of its own; at most five fit before the settle limit. An offset that falls back under the floors returns
the station at its held coordinate, as before. With too few satellites the test says nothing and is asked again at the next epoch. At a proof that settles
under the floors the test is read too and its chance written into the return's event, without a part in the decision.

**The price at a small real move** (second reading, cards-census, `gates/full_network_1227/signals/place_reading/READING_place_test.md`): while the proof waits, its
offset can fall under the floor, and a station that has moved comes back at its old place. At the desk 15 % at 25 mm, 6 % at 30 mm, 2 % at 35 mm, none from
40 mm on. Without the key it is moved at once.

**The level** is one reading's. Over the eleven station days 1.1 % of the proofs would hold a reading under it within five; a retry starts five new ones. Only four
or five of those days were disturbed.

**Why the still receiver is fooled:** it has gradient states, but stiff ones (1 mm at the start, 0.13 mm in an hour), and what they cannot take goes into its place.
That is the likely cause at DJIG00DJI; not shown.

**How the form was chosen** (eleven station days at rest on the networks' products, days 145 and 154, engine m1227r53, receivers with their phase-colour state off;
`null1.csv`, `tab.py`):

| form | under the 0.1 % level at rest | a planted 5 cm found at one reading |
|---|---|---|
| one epoch, no gradients | 1.8 % | 77 % |
| **one epoch, gradients free** | **0.28 %** (7 of 2,484) | 40 % |
| half an hour, spread from the satellites' sums | 4.3 % | 73 % |
| half an hour, spread by leaving out one satellite at a time | 1.2 % | 54 % |

The chosen form's true level is about three times the stated one. A planted move is found at the first reading / within five: 2 cm 7 / 25 %, 3 cm 18 / 48 %,
5 cm 39 / 67 %, 10 cm 63 / 84 %, 50 cm 83 / 95 % (`five.py`). Stations with few satellites take longest.

Both wrong cases were known when the form was chosen, so their desk values prove nothing: SOLO00SLB 10 to 50 %, DJIG00DJI 0.5 % at 11:40 and 2 to 47 % after it.
The planted moves and the two cases against their controls are the proof (`FORECAST_2.md`).
