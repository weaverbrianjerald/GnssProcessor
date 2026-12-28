# TEP: a link that enters the chain's tree one epoch after its decision takes the decided pair

**STATUS**

- **id:** TEP
- **topic:** network-vehicle
- **status:** closed
- **summary:** Found 2026-12-28 while looking for the receiver error of card HFT (day 145, GPS alone). A tree edge's target was each band's carried float rounded by itself. For a link that was decided one epoch earlier and is not pulled yet, that can miss the decided pair, and the side of the tree behind the edge is renumbered by whole cycles. Mended without a setting.
- **dates:** 2026-12-28.
- **code:** `src/core/network/solve/ChainDatum.cpp` (`draftPinTarget`, `chainHeldLink`), counter `eq34_pin_decided`, unit case `NetworkArcGraphOracle.ALinkThatEntersTheTreeAsItWasDecidedTakesTheDecidedPair`; db3b8e7 and 2ca0add, merged with round 55 (10941e0).
- **run dirs:** `D:/GnssProcessorSupport/gates/full_network_1227/beidou/tree_entry/` (frozen forecast, build), `.../beidou/hightree/maju/` (page of the defect, `fresh.py`, `fresh24.py`, `pbmark.py`).
- **source:** the managing session's order of 2026-12-28.

**Outcome.** Closed: merged in round 55 (int and main 10941e0, 2026-12-28), without a setting. Over eight whole days of two systems 13 of 48 just-decided links entered the tree on another pair than the decided one, and 349 links were renumbered by a cycle; no integer became wrong by it. With the mend all 13 enter on the decided pair and none is renumbered. Receivers are neither better nor worse (1,781 hourly starts). Two forecast lines were missed: 16 of 18 networks equal for 17, and on day 153 a station returns 5.5 minutes later, with 0.019 % more held link-epochs. The product's marks at such an epoch come from the release of the branch and stay.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The defect

When a vertex of the tree loses its edge, another arc takes its place and is pinned to an integer. The integer was `lambda * round(carried float / lambda)`, band by band. A held link's float stands on its integer, so the rounding gives it back. A link decided at the last epoch is not pulled yet. Its two floats still carry the link's ionosphere, which the decision removes and the rounding does not.

| 2026 | link | decided | floats | entered on | renumbered |
|---|---|---|---|---|---|
| day 143, 03:47:30 | HOLB00CAN G06 | -198, -206 | -198.39, -206.50 | -198, -207 | 25 links |
| day 144, 17:45:00 | GCGO00USA G09 | -77, -208 | -76.35, -207.18 | -76, -207 | 66 links |
| day 153, 08:40:30 | MRO100AUS E05 | 436, 583 | 435.60, 582.46 | 436, 582 | 60 links |

By day (143 to 147 and 153 to 155, whole days, two systems): 3, 4, 0, 0, 0, 2, 2, 2 cases. In the first six hours of these days there is one, on day 143.

## 2. The mend

The pin takes the integer of the arc's link when all of these hold; otherwise the float is rounded as before.

- The ring fix holds the link, its monitor has not tripped, neither signal is freed this epoch, and the evidence of a gap or of a near-null signature does not refuse it. These are the conditions under which a re-host already kept a held link's carries (`network.ring_fix.rehost_keep_carry`); both now read one function.
- **The float was last solved at the epoch of the decision or before,** so the hold has not pulled it yet. (Added on the second reading, session cards-census.) Without it the pin could take an integer that the data have just refused: the second solve of an epoch sets a held link free, and the ring fix, which is not told, holds it again on the same integer (`docs/faults_left.json`). On the eight whole days a second solve comes on seven (one to four stations built again a day) and frees no carried link on any of them, so no run here reaches that case; the unit case does.

**What stays:** the side behind a just-decided link is released for that epoch, because its carried value is not on the integer yet and a fraction of a cycle must not be carried into the chords behind it. So the satellites of that side are marked in the product, as they are when such a link enters on the right pair (day 144, 03:41:00, SYOG00ATA to E10: four satellites, steps of 0.01 to 0.14 cycle).

**A third signal decided by a cascade (L5, E5b) needs nothing.** It is decided on a pair that was held in the same solve, so its float no longer carries the ionosphere. Counted by the second reader on networks with L5, days 143 to 146: 26 entries just decided, all on their number.

## 3. What it is not

The page that found the defect gave it 392 mm at KOKB00USA (day 145, GPS alone, highest-link tree; card HFT). That error came from 27 satellites marked at one epoch. The marks come from the release and stay, so the mend will most likely not cure it.

## 4. Forecast

Frozen 2026-12-28, 08:26, sha256 b3b41efa2d17bae1 (`FORECAST_entry.md`): the record's 18 networks of six hours equal to the byte but for day 143 with two systems from 03:47:30 on; whole days 145, 146 and 147 equal; no link really on another integer; the same stations out; receivers unchanged.

## Results, 2026-12-28: the record's 18 networks, six hours

Engine of int 95f6162 against the mended one (2ca0add), on the cluster (`D:/GnssProcessorSupport/gates/hpc_1227/tree_entry/`; page `RESULT_A.md` in the gate folder).

| | forecast | found |
|---|---|---|
| networks equal to the byte | 17 | **16: missed** |
| day 143, two systems | different from 03:47:30, no renumbering | met: 25 renumbering events to 0 |
| simulator, two systems | equal | **different from 00:41:30** |
| simulator, wrong integers | 0 | 0 of 417,738 and of 231,542 |

- **The simulator has a case of its own.** S11000SIM G32 was decided on (-47, 12), its floats at -47.61 and 11.24. It entered the tree on (-48, 11) and four links were renumbered; with the mend it enters on (-47, 12) and none is.
- **The miss is the census's.** It had read the 16 observed networks and no simulator.
- **Nothing else moves** in the two networks: the same link-epochs held, no integer unlike free of frames, the same stations out, the built-in receiver equal to 0.1 mm in every hour.
- **Unit cases** on Linux: 7,604 of 7,662 passed, 57 skipped, 1 failed (it wants a file that only the PC has).

**How often, on both kinds of data** (`census_sim.py`, `fresh.py`, `fresh24.py`; today's engine):

| networks | entries of held links | of just-decided links | of these on another pair |
|---|---|---|---|
| observed, six hours: 8 with two systems, 8 with GPS alone | 3,790, all on their pair | 15 | 1 |
| simulator, six hours: 1 with two systems, 1 with GPS alone | 458, all on their pair | 7 | 1 |
| observed, whole days, two systems: 8 | 10,918, all on their pair | 48 | 13 |
| simulator, whole day, two systems: 1 | 1,299, all on their pair | 8 | 1 |

On observed days that is one case in 15 network hours, on the simulator one in 24. The simulator's stop run of the record holds the same case at the same epoch (00:41:30), so three rows of the record move: day 143 and the simulator with two systems, and the stop run.

Offered for round 55 on the managing session's ruling of 2026-12-28, with the missed line named.

**The equality set of round 55 and the record, read before the round** (`census2.py`, on integ-r50's request). The census above looked exactly one epoch back; this form takes the link's last row before the entry, so it also sees a link decided just before a stop of the network or a missing row. It finds the same cases in the record and two more in the equality set.

| row | first case | link | decided | entered on, without the mend |
|---|---|---|---|---|
| record, day 143, two systems | 03:47:30 | HOLB00CAN G06 | -198, -206 | -198, -207 |
| record, simulator, two systems | 00:41:30 | S11000SIM G32 | -47, 12 | -48, 11 |
| record, simulator's stop run | 00:41:30 | S11000SIM G32 | -47, 12 | -48, 11 |
| equality set, `_rap_a_BA8N_n146_6` | 03:35:30 | HOLB00CAN G06 | -201, -147 | -201, -148 |
| equality set, `_rap_ESoff_GE9_n153_0612` | 08:06:30 | DJIG00DJI G32 | 93, 123 | 93, 124 |

No case in the other 16 rows of the record nor in the other six networks of the equality set. Held links that enter on (0, 0) after one missing epoch of their station (WIND00NAM, ULAB00MNG; days 147, 153, 154, 155) are another matter: they have no carried value to round, and those networks are equal to the byte with the mend.

## Results, 2026-12-28: eight whole days, two systems

Same two engines, on the cluster (`.../hpc_1227/tree_entry/partB/`; page `RESULT_B.md` in the gate folder).

- **All 13 cases enter on the decided pair,** none is left; the run end names 5, 8, 3, 2 and 3 pins on days 143, 144, 153, 154 and 155, as forecast. Days 145, 146 and 147 are equal to the byte.
- **No integer really unlike** on any day, the same 19 stations out, the built-in receiver within 0.2 mm in every hour, no mark or counter of the product's phase lines different. The 349 links renumbered at the 13 cases before are 0 now.
- **Not foreseen: a station's return moves.** On day 153 KIT300UZB is out when MRO100AUS E05 enters the tree (08:40:30). The receiver that proves the station runs on the network's product, whose L5 phase biases of four satellites now step by a whole cycle less. Its proof is complete at 09:08:30 for 09:03:00, 4.8 mm from the held place for 7.7. From there on other links are held on the two sides: 320 link-epochs more, 0.019 % (**missed:** 0.01 % on every day), and satellite clocks move by up to 1.9 mm, against 4 micrometers or less on the other four days that differ. On the other seven days the held link-epochs are the same.
- Read twice (sessions regional-loss and HPC, programs of their own).
- So the mend does reach receivers, a little. Whether for better or worse, one return cannot say.

## Results, 2026-12-28: receivers

Two-system hourly starts of three hours on the five days that differ, one receiver engine, 1,781 starts (`starts.py`, counted by two sessions): the middle of the last hour 14.00 mm on both sides, 0 starts over 5 mm worse and 1 better, 9 and 10 over 1 mm, 6 over 100 mm on both, 1,757 and 1,758 fixed within an hour. The forecast is met (within 0.1 mm, at most 3 over 5 mm worse and as many better). The 357 starts that end before their day's first case are equal. Receivers are neither better nor worse for the mend.

## Results, 2026-12-28: round 55

Merged as e5bbc14. The round compared 71 runs (its equality set and the record). The five rows named above move, each from its first case on, and no other row moves by this mend; no integer is wrong on the simulator. 780 receiver starts on the products that move: none over 5 mm, no lasting fix lost or gained (`D:/GnssProcessorSupport/gates/merge_r55/README.md`, read by integ-r50). The card is closed.
