# LAP: the live a priori (broadcast clocks, the path, the common wet delay, the riser's level, the predicted orbit)

**STATUS**

- **id:** LAP
- **topic:** realtime
- **status:** open
- **summary:** Pre-registered 2026-12-17 at the managing session's order ("one card for the live a priori ... status
  open, with what is proven, what is armed nowhere, and the list that waits"). A live network has no day-later precise
  clock and no final orbit: it has the broadcast records, a predicted orbit and, later, a real-time correction stream.
  This card holds what that costs the dense Oregon network (45 stations, GPS plus Galileo, days 316 and 318 of 2026)
  and which mechanisms carry the cost: the broadcast clock's own values, the a priori path (innocent), the region's
  common wet delay at the start, the locked phase level of a rising satellite, the slip test's reference-satellite
  resets on a real clock jump, and the predicted orbit (desk). Every key it names is default off and set in no
  reference file, but `network.ring_fix.lock_alarm`, armed there 2026-12-27 as a report. Rows LE (the early tie with the birth row) failed on both days (2026-12-17 15:44). Rows LN (no tie,
  the birth row) hold the wet delay on both days and are the candidate at the pause, rows LP put the GFZ predicted
  orbit on them (2026-12-17 16:3x).
- **source:** the managing session's orders of 2026-12-17 (03:40 to 15:4x); gate folder
  `D:/GnssProcessorSupport/gates/live_apriori_2026-12-17`, pages `LIVE_APRIORI_SPEC.md` (sections 1 to 11) and
  `LIVE_APRIORI_SPEC_2.md` (sections 12.1 to 12.32), `PAGE_zwd_birth_prior_2026-12-17.md`; runs in
  `D:/GnssProcessorSupport/runs_lap` and `runs_oge`.

**Outcome.** Open. On broadcast clocks without a tie, the birth row holds the region's common wet delay on both days
(rows LN, the candidate at the pause): day 316 equals the run without it from hour 3 with a sooner GPS start, day 318
is 1.75 GPS points under it. Two faults stay open: a tie on broadcast clocks fixes a wrong common wet delay in a young
network, and a rising satellite's phase level locks 0.2 to 0.5 cycle off for hours with any tie or none. The slip test
resets reference satellites at real clock jumps. The GFZ predicted orbit costs 1 to 1.2 points, mixed with the
broadcast orbit where GFZ has none.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The question

The reference rows of the Oregon network (`runs_oge/_rap_OGE_n316_24`, `_rap_OGE_n318_24`) read CODE's rapid
clocks and orbit, products of the day after. A live network reads what exists at the second: the broadcast records
(by transmission time), a predicted (ultra-rapid) orbit, and a real-time stream when one is attached. The bar of every
row (from section 9 of `LIVE_APRIORI_SPEC.md`): the network's held share of ring-fix rows over hours 3 to 24 within
5 points of OGE in each system (OGE day 316: GPS 88.12 %, Galileo 87.94 %; day 318: 87.89 %, 88.74 %, the
`og_health` form); then the 49 user starts (7 sites, 7 start hours) with the regional pair, paired with OGE's users.

## 2. What is shown

1. **The broadcast clock's values on the precise path** (`LIVE_APRIORI_SPEC_2.md` 12.19 and 12.21). The broadcast clock
   made continuous and written as a CLK file (row E, `_rap_CKE_n316_6`) costs, against OGa6, 6.7 GPS points and 0.3
   Galileo points in hours 3 to 5. The GPS IIR satellites carry it (IIR held 68.3 % against 84.6 %, the other GPS
   satellites 88.1 % against 89.2 %). Their broadcast clocks walk 19 to 40 mm in 30 s against 1.5 to 2.5 mm for most
   others. The parts add: the noisy clocks alone (CKB) cost 6.6 and 0.2 points, the quiet ones alone (CKC) nothing.
2. **The path is innocent** (12.22). Row E2 (`_rap_CKE2_n316_6`, E's clock file with the broadcast path's coverage at
   the start) and R1b6 (`_rap_LAq6_n316_6`, the broadcast path, `network.apriori_source` `sp3_brdc_clock`) differ by
   0 holds over six hours (181,453 link-epochs in hours 3 to 5). The one difference that matters between the two paths
   is the a priori's coverage at the start: the broadcast records have no healthy record for four Galileo satellites
   in the first 8 to 10.5 minutes. With a tie of 7.6e-6 m^2/s (15 mm in 30 s) that costs 22 GPS and 20 Galileo
   points for six hours (E2 against E).
3. **The region's common wet delay at the start** (12.23, 12.24, 12.26). In a regional network (45 stations within
   about 300 km) the stations' common wet delay trades against the satellite clocks. Median over the stations at
   minute 18 of day 316: OGE 0.049 m, R1a (no tie) 0.270 m, R1c (early tie) 0.453 m, E2 (early tie) 0.521 m. Without
   a tie it comes back within 30 to 45 minutes (R1a: 0.068 m at minute 45); with an early tie it keeps walking (R1c
   0.771 m at minute 45) and the first holds lock it for the day. Built (branch `net/zwd-birth-prior-2026-12-17`,
   2a20686): a birth row holding the region's common wet delay at the GPT3 climatology
   (`network.zwd_birth_prior_sigma_m`, `network.zwd_birth_prior_mean_m`) and an alarm on the common departure
   (`network.zwd_climatology_alarm_m`). The square root of N makes the common error 5 cm and leaves a single station
   nearly free.
4. **The locked level of a rising satellite** (12.16, 12.23, 12.25). A satellite that rises into a settled network
   with no tie takes a common fractional level at all its float links and stays unheld for hours: LAPa6 (day 316, no
   tie) G12 +0.41, G13 +0.36, E31 -0.48 cycle from minutes 63 to 94 to the end of the run; R1a day 318 G13 +0.38 from
   01:26 to 06:16 and E30 +0.48 from 03:08 to 07:08. Over hours 1 to 9 of day 318 the locked G13 lacks 25,170 of
   R1a's 45,277 missing GPS held rows (held 0.2 % against 91.0 %), E30 19,928 of 21,189 in Galileo. With an early tie
   in a settled network none locks (OGa6). A tie that starts 30 minutes after a satellite's birth (recouple 60, rows
   LV6, LV8) leaves the network equal to R1a from hour 3 (within 0.21 point) and the risers locked. The rule that reads
   a lock (a satellite with at least 8 float links, the circular mean of the signed fraction n_if - n1 at least
   0.2 cycle, 80 % of the fractions within 0.1 cycle of it and 80 % beyond 3 sigma) is in the engine as
   `network.ring_fix.lock_alarm` (e80d155): measure only, events at both edges, a run-end line and a field of the live
   record. The fraction is signed on purpose: unsigned, a spread to both sides of an integer reads as one fraction
   (E2: 434 epochs flagged unsigned, 1 signed).
5. **The slip test's reference-satellite resets on broadcast clocks** (12.25, 2026-12-17 14:5x; scripts
   `refsat_link.py`, `refsat_jump_side.py`). Every broadcast run of day 316 has 1,492 `T1_if_slip refsat_reset`
   events (R1a, R1c and LV6 alike: the tie does not touch them), day 318 1,291; OGa6 0 and OGE day 318 14. The 1,492
   fall at 109 satellite-epochs (one event per station using the satellite as reference). At those epochs the 30 s
   increment of the broadcast clock's error (broadcast less CODE's 30 s clock, the constellation median removed) is
   53.6 mm (median) against 3.9 mm at all epochs of the same satellites; 86 % of the reset epochs exceed 30 mm against
   7.9 % of all epochs (day 318: 51.0 against 6.2 mm, 86 % against 10 %; OGE day 318's 14 resets 1.5 against 1.7 mm,
   no link). At all 109, the clock that jumped is the satellite's real clock: CODE's 30 s increment departs 56.6 mm
   (median) from its neighbours' while the broadcast polynomial departs 0.0 mm. The cause: the IF-TD detector
   subtracts the modelled satellite clock (`IfPhaseSlipDetector.hpp`, the model subtraction); a precise clock carries
   the jump, a broadcast polynomial cannot, so the jump stays in the reference satellite's phase and appears as a
   common step in every between-satellite difference at every station that uses it as reference, which the reference
   gate reads as a reference slip and refloats (`SlipQc.cpp`, the reference-satellite loop). The clock-event keep
   (`network.cycle_slip.if_phase_td_sat_clock_event`, on) kept one of them (G12, 0.111 m at 02:26). The satellites are
   GPS IIR (G12, G17, G29, G19, G07, G22, G31 most often). On day 316 these resets carry the GPS gap of hours 1 to 9:
   8.04 points against OGE, G12 55 %, G29 26 %, G19 19 % of it; a reset is followed by the ring fix's window refusal
   and the holds cycle (G12: 261 holds and 257 releases against 45 and 33).
6. **The predicted orbit at the desk** (12.24; `gfz_desk.py`). Ten GFZ ultra-rapid files (GPS week 2444, fetched on
   the author's word, `D:/GnssProcessorSupport/products_ult/gfz_w2444`); a live network with a 3 h delay holds an orbit
   3 to 9 h old, handed over at 03:00, 09:00, 15:00 and 21:00. The part of the orbit error that differs between
   stations (what a satellite clock cannot take): median 0.03 cm, p95 0.08 cm on day 316's GPS satellite-hours,
   against 0.61 and 1.49 cm for the broadcast orbit. Handover steps: 3D median 3.3 to 6.7 cm by handover, largest
   66.9 cm (E36, day 318, along track); their between-station part at most 0.10 cm. G01, E28, E32 have no orbit in
   any of the ten files (G12 in one issue). The data roots `data_gfz316`, `data_gfz318` (`make_gfz.py`) carry one
   30 s orbit a day from the file in use.
7. **The broadcast orbit** (`brdc_rts`, sections 6 to 8 and 12.14). R2b (the full broadcast a priori) held 72.31 %
   GPS and 70.97 % Galileo (hours 3 to 24, day 316), R2' (the broadcast orbit written as SP3 on R1a's path) 73.66 % and
   84.30 %: the GPS loss is the broadcast orbit, most of the Galileo loss the `brdc_rts` path. Under `brdc_rts` the
   engine adds igs20's satellite antenna offset to a broadcast position that already is the phase centre (GPS) or
   lies 0.79 m below the centre of mass (Galileo): the offset is counted twice, 0.8 to 2 m along the line of sight.
   The broadcast orbit is closed for the live posture (the managing session, 12-17).
8. **The late tie and the classes** (12.25). Rows LV6, LV8 (tie 7.6e-6, `network.clock_anchor_q_classes` with GPS
   IIR-A, IIR-B, IIR-M at 6e-5 and G27, E19, E09 at 2e-5, recouple 60) equal R1a from hour 3 within 0.21 point. LV6
   passes the day bar (GPS 3.46, Galileo 0.59 points under OGE); its 49 users equal R1a's (first lasting hold equal at
   41 starts, median change 0.00 min, 0 integers held differently) and OGE's within 0.5 min (median). LV8 misses
   (as R1a day 318).

## 3. Set in no reference file

Every key below is default off (or empty) and is in no generated reference file (`config/golden/`); each has its
ledger row.

| key | commit | what it does |
|---|---|---|
| `network.clock_anchor_q_classes` | 76760b1 | the clock tie's rate by block or by satellite |
| `network.sat_gf_latch` | 14563a7 | the broadcast group delays latched at the network's start |
| `network.zwd_birth_prior_sigma_m`, `network.zwd_birth_prior_mean_m` | 2a20686 | the region's common wet delay held at the climatology at birth |
| `network.zwd_climatology_alarm_m` | 2a20686 | alarm on the common wet delay's departure from the climatology |
| `network.ring_fix.lock_alarm` | e80d155 | the lock count (section 2.4) |

Measured and closed: the broadcast orbit for the live posture (section 2.7). The posture the card points to: a
predicted orbit, broadcast clocks on the `sp3_brdc_clock` path, the record mend of round 36, the birth row, and a tie
whose timing is under test (rows LE).

## 4. The list that waits

1. **Design A: the lock test and its release.** A locked satellite (section 2.4) is released and re-levelled when the
   lock alarm reads it. On the page `PAGE_satellite_phase_level_2026-12-17.md` (gate folder) until a trace shows
   one lock being born. The
   tree grown from the highest links (card HFT, `network.phase_datum_eq34_highest_first`) is measured and off.
2. **The start hold-off** (`LIVE_APRIORI_SPEC_2.md` 12.26, sketch): no tie and no first hold until the common wet delay
   stands (its median stated sigma under a bound and its median steady over 5 minutes). Only if the birth row is not
   enough.
3. **The slip test on a real clock jump** (section 2.5). The two-way centring
   (`network.cycle_slip.if_phase_td_sat_centre`, off in every Oregon run) is built for this case (a reference whose
   step lies within the gate's physical floor after the clock part is taken out is kept); not measured on broadcast
   clocks.
4. **The double antenna offset and the other faults of `brdc_rts`** (section 2.7, and the refusals listed in
   `LIVE_APRIORI_SPEC.md` section 2).
5. **A network that writes its own records and orbit on the wire**: a live network whose product carries the orbit
   and clock records it used, so that a user needs no broadcast store of its own.

## 2026-12-17 15:44: rows LE8 and LE6, the early tie with the birth row (failed on both days)

Ordered by the managing session (14:2x): R1a with the tie at 7.6e-6 from recouple 4, the classes,
`network.zwd_birth_prior_sigma_m` 0.05, the wet-delay alarm at 0.15 m and the lock alarm; day 318 first. Engine
m1217r38 (sha256[:16] 87564a655352a89a, round 38 at 4f2a8c1). Both runs exit 0, every epoch emitted. Page:
`LIVE_APRIORI_SPEC_2.md` section 12.27 (forecast in 12.26, written before the runs).

| row | GPS hours 3 to 24 | Galileo hours 3 to 24 | under OGE (GPS / Galileo) | bar |
|---|---|---|---|---|
| LE8 (day 318) | 83.83 % | 81.05 % | 4.06 / 7.69 | missed (Galileo) |
| R1a day 318 | 81.15 % | 81.89 % | 6.74 / 6.85 | missed |
| LE6 (day 316) | 55.03 % | 62.08 % | 33.09 / 25.86 | missed |
| R1a day 316 | 84.43 % | 87.39 % | 3.69 / 0.55 | met |

(og_health form; OGE day 318 87.89 / 88.74 %, day 316 88.12 / 87.94 %.)

- Day 318: the birth row holds the region's common wet delay (0.070 m at minute 18 against OGE's 0.047) and leaves
  it at the GPT3 climatology for the day (0.073 m against 0.048). G13 no longer locks (GPS hours 3 to 6: 84.02 %
  against R1a's 69.53 %). E30 still locks (minutes 184 to 428, +0.35 cycle), though the tie re-engages four epochs
  after its rise in LE8 and in OGE alike; E08 locks (minutes 588 to 806, +0.20) and G12 newly locks (minutes 60 to
  170, +0.49). E30 and E08 carry 86 % of the Galileo held rows LE8 lacks against OGE over hours 3 to 24.
- Day 316: the birth row does not hold. The common wet delay walks from minute 4 to 5 (0.298 m at minute 18) and
  stays at 0.31 to 0.34 m; the wet-delay alarm fires at 00:12:30 and stands 1,427.5 min. Up to five satellites lock
  at once (997 epochs). The four Galileo satellites the broadcast records give late are tied at minutes 10 to 12.5,
  after the walk began.
- The engine's lock alarm equals the desk rule on both days (1,142 and 997 epochs). The slip test's resets are
  unchanged (1,291 and 1,492).
- Reading: on broadcast clocks no tie timing keeps every rising satellite at its level; an early tie also lets the
  common wet delay walk on day 316 despite a 5 cm birth row. The list of section 4 (design A, the start hold-off)
  stands; nothing is built before the pause.

## 2026-12-17 16:29: rows LN and LP, the candidate for the pause, and the two open faults

Ordered by the managing session (15:4x): R1a's posture (broadcast clock a priori, the record mend, no clock tie) with
the birth row (`network.zwd_birth_prior_sigma_m` 0.05), the wet-delay alarm (0.15 m) and the lock alarm, as the
candidate to stand on at the pause (rows LN8, LN6), then the GFZ predicted orbit on the same posture (rows LP8, LP6).
Engine m1217r38 for the networks, brdctgd1217 (R1a's users' own) for the users. Every run exit 0, every epoch
emitted. Page: `LIVE_APRIORI_SPEC_2.md` sections 12.28 to 12.32 (forecasts written before the runs).

| row | GPS hours 3 to 24 | Galileo hours 3 to 24 | wet delay at minute 18 | GPS share hour 1 |
|---|---|---|---|---|
| OGE day 316 | 88.12 % | 87.94 % | 0.042 m | 88.3 % |
| R1a day 316 | 84.43 % | 87.39 % | 0.270 m | 72.1 % |
| LN6 | 84.88 % | 87.34 % | 0.043 m | 82.6 % |
| LP6 | 83.66 % | 87.16 % | 0.037 m | 82.1 % |
| OGE day 318 | 87.89 % | 88.74 % | 0.047 m | 80.3 % |
| R1a day 318 | 81.15 % | 81.89 % | 0.162 m | 72.8 % |
| LN8 | 79.40 % | 82.08 % | 0.051 m | 69.3 % |
| LP8 | 80.49 % | 80.95 % | 0.045 m | 61.0 % |

(og_health form.)

- Day 316: without the tie the birth row removes the walk (0.043 m at minute 18), and the GPS start comes sooner (the
  10-minute share at 80 % from minute 60, R1a 100, OGE 60). Hours 3 to 24 equal R1a. The 49 users with the pair equal
  R1a's (first lasting hold median 8.50 min against 8.50, settled 3D 0.94 cm against 0.94, 0 integers different): they
  start at 03:00 and later, past the network's first hours.
- Day 318: the birth row holds the wet delay from minute 1, but GPS is 1.75 points under R1a (hours 3 to 6: 7.57),
  carried by two rising satellites that now lock (G25 +0.21 from 02:58, G29 +0.43 from 03:50). G13's lock is gone, G12
  locks instead. By the order its users do not run.
- The predicted orbit: a satellite GFZ gives no orbit for stays in the network on the broadcast orbit (the geometry's
  fallback for a satellite with no SP3 entry, filled every epoch on the broadcast a priori path), so LP is a mixed
  network. LP8 is within 1.1 points of LN8 in each system, no step at the four handovers, contradicted GPS holds
  doubled (66 against 33, G06 and G25 first). LP6 is 1.22 (GPS) and 0.18 (Galileo) points under LN6, the GPS loss
  spread over the day, Galileo hour 1 lower (E26 locked at the edge from minute 42 to 126). Its 49 users: first
  lasting hold median 10.0 min against LN6's 8.5 (paired median 0.00, 14 starts later, 4 sooner), settled 3D 1.00 cm
  against 0.94, no wrong-looking hold, 0 minutes over three stated sigmas, no held epoch over 10 cm: the three user
  bars of the gate's section 9 met.

**The two open faults** (both verdicts on a whole satellite or station, the kind of work the next stage builds):

1. **A tie on broadcast clocks fixes a wrong common wet delay in a young network.** Without the birth row, every row
   of day 316 except those tied to CODE's clocks walks the region's common wet delay 0.15 to 0.40 m in the first 10
   to 15 minutes, with a broadcast tie or none, and on CODE's clocks without a tie (S2). The rows without a tie, and
   the broadcast tie row with every satellite present from the start (E), turn back by minute 20 to 60. The broadcast
   tie rows with four Galileo satellites entering at 8 to 10.5 minutes do not: E2 climbs to 0.69 m, R1c to 0.45 m at
   minute 18, LE6 to 0.34 m despite a 5 cm birth row, and the first integers lock it (integer differences correlate
   0.78 to 0.90 with the wet delay difference at the first holds). The entering satellites' clocks are ordinary at
   entry (the broadcast clock within 0.29 m of the constellation median, the network's clock within 0.15 m, drift 1
   to 3 cm in 10 minutes). How the tie holds the delay there is not known: (a) sooner holds lock it, or (b) the tie
   on GPS clocks whose broadcast values drift 0.1 to 0.2 m in 10 minutes pulls it (the GPS clock spread grows to 0.60
   m in LE6). Evidence: sections 12.22, 12.23, 12.24, 12.27, 12.29. Proposed: the start hold-off (12.26), waiting.
   Without a tie (rows LN) the birth row is enough on both days, and on day 318 it is enough with the early tie too
   (LE8).
2. **A rising satellite's phase level locks 0.2 to 0.5 cycle off for hours.** Seen on broadcast clocks with no tie, a
   late tie and an early one: day 318 G13 (+0.38, 01:26 to 06:16), E30 (+0.35 to +0.48, from about 03:00 to 07:00 or
   later), G12 (-0.44 to +0.49, 00:50 to 02:50), G25 and G29 (LN8, LP8); day 316 E31 (-0.36, LE6), G12 (+0.20, R1a).
   CODE's clocks with the narrow tie: one edge lock in two days (G12 +0.20, 23 minutes). Which riser locks moves with
   small changes (the birth row alone swaps G13 for G12, G25 and G29). The engine's lock alarm counts them as the
   desk rule does. Proposed cure: design A, a lock test and release (`PAGE_satellite_phase_level_2026-12-17.md`),
   waiting. Not built before the pause.

## 2026-12-22: the trace that design A waits for exists

Item 1 of section 4 waits for a trace that shows one lock being born. `D:/GnssProcessorSupport/runs_rl/_rap_LCK_n317_24` is one: the Oregon network with GPS and Galileo on 2026 day 317, on CODE's clocks, with the edges, ambiguities and phase colour of every epoch. E33 stands about 0.3 cycle off from 07:16 to 14:30 by this card's rule, on the edge at ASHL00USA, whose own data are sound. The cause found at the desk is a counting error in the carry: every station's carried values lean on one doubt of the satellite's clock, and the network counts it once per station (`D:/GnssProcessorSupport/gates/regional_loss_1221/FROZEN_LEVEL.md`). If the shared history of card [SCL2B](../../record/refound/SCL2B_shared_history_with_the_hold_2026-10-07.md) cures it in the engine, a release after the alarm is a second line and not the cure.

## 2026-12-27: what the lock alarm names on the record: G04 on day 146 and nothing else

Desk count before an arming, by the second reader of the key `network.ring_fix.lock_alarm`. The engine's rule (`src/core/network/ar/RingFixLock.cpp`) applied to `network_ring_fix.csv` of the 18 networks of rerun F (`D:/GnssProcessorSupport/runs_rF`, rows GE15 and BA15, 6 h, engine `m1227r51`), at every epoch, on the links that are not held.

| network | satellite | epochs named | when | mean fraction |
|---|---|---|---|---|
| 2026 day 146, GPS and Galileo | G04 | 143 | 00:55 to 02:02, 02:05 to 02:08 | -0.43 cycle |
| 2026 day 146, GPS alone | G04 | 134 | 00:59 to 02:02, 02:05 to 02:08 | -0.44 cycle |
| the other 16, both simulators among them | none | 0 | | |

- **No false name** in 1,835 to 4,499 satellite-epochs read a network. No station holds G04 at any named epoch.
- **It goes silent before the fault ends.** At 02:03:00 seven float links are left where eight are needed. At 02:08:30 nine are left, but two of them have just risen and state wide sigmas (0.23 to 0.29 cycle), so seven of nine lie beyond three sigmas: 78 % where the rule asks 80. The seven older links stand as before. The first link of G04 is held at 02:34, with GPS alone at 02:36.
- **Forecast, written before the count:** both simulators silent and G04 named were met; G04 for over two hours was missed (72 and 67 minutes).
- **Still to show:** the products equal with the key on, on day 146 with two systems and with GPS alone. The event trace, the live record (its field `lock` stands at every epoch), the logs and the configuration in the run manifest differ by design.
- Its limits are fixed sizes. That suits a report; a release built on it needs a test at a stated level.

Forecast, script and output: `D:/GnssProcessorSupport/gates/card_census_1222/lock_alarm/`.

## 2026-12-27: the lock alarm armed as a report

`network.ring_fix.lock_alarm` is true in the 14 reference files, by the author's words of 2026-12-27, 'I think it is also time to adopt everything that is helpful. If an implementation addresses a problem and doesn't overall harm the network at a few millimeters, then we adopt', relayed by the managing session (gates/week_1221/orders/adopt_1227.md). Page `gates/regional_loss_1221/lock_alarm/ARM_READY.md`, second reader cards-census (`gates/card_census_1222/lock_alarm/SECOND_READING_lock_alarm.md`).

- **No product changes.** Day 146, two systems and GPS alone, with this key alone on: products and every trace equal to the byte to rerun F's rows but for computing times, the alarm's own events and its field in the live record.
- **What it names on the record's 18 networks** (rule counted on rerun F's traces by the second reader): G04 on day 146, 72 minutes with two systems and 67 with GPS alone, and nothing else.
- **What it named on five Oregon days** (desk scan of 2026-12-22, before the slip mend of card RSW): E33 on day 317 for 430 minutes at 30 stations, G12 on day 318 for 22 minutes, G06 on day 315 for 8 to 10 minutes.
- **What it does not see:** a satellite stuck by its wide lane alone (E05, day 319, in the run that refuses wide lanes) and one held on wrong integers (G08, day 317). Its end says nothing about the satellite: on day 146 it ended once because 7 float links were left and once because two newly risen links with wide sigmas joined, while the seven old ones stood as before. The first integer came 25 minutes later.

Its limits are fixed sizes. The release of design A (section 4, item 2) must not take them over without a test at a stated level.

## 2026-12-28: `network.sat_gf_latch` at "start" in the reference files

Armed in the 14 GPS + Galileo and GPS-only reference files by the managing session, on the author's rule of 2026-12-27
("adopt everything that is helpful"). The frozen and BeiDou lineages and the loader default (`window`) are unchanged.

Under `window` the pinned group delays are those of the run's own window, so runs of unlike length give other values, and a
network without end has no window. `start` pins the value in force at the start and keeps it across a restart.

| | |
|---|---|
| cost on the record | none: at the record's start and length both rules give every GPS, Galileo and BeiDou satellite the same bits (eight days, the simulator and its stop run) |
| outside the record | a six-hour run from 00:00 on days 307 to 320 of 2026 takes other values for 20 to 29 Galileo satellites |
| limit, to be mended before any live network | a producer that starts before a satellite's record has been sent pins that satellite at zero for good |
| limit, the same | a refused restore of the held values, or a state without the section, is only a warning |
| limit, under either rule | a satellite that enters on one band is pinned at about two thirds of the broadcast level (E18 of day 145 at about half) |
| seen at such an entry | code and clock of a `start` run and a `window` run differ by 25 to 38 mm for 6 to 12 minutes; what one rule alone does to a user is not measured |

The saved state: the key is in no fingerprint, and the values travel in the chain memory. At the windows of the saved states
`start` and `window` take the same values, so the library of saved states need not be written anew.

Proof: `gates/week_1228/SAT_GROUP_DELAY.md`, `SAT_GROUP_DELAY_RUNS.md` (runs A, B, C),
`SECOND_READING_state-reader_group_delay.md`, `group_delay/bits.txt`. The unit suite and the arming's own set of the 18
networks, the simulator's stop and the receiver starts are read on the cluster.
