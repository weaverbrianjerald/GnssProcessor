# ESU: the network's epoch schedule: the union of the producer stations' epochs, not the clock datum station's

**STATUS**

- **id:** ESU
- **topic:** network-vehicle
- **status:** open
- **summary:** The file source schedules the network's epochs from the clock datum station's file alone: an epoch
  that station lacks is never processed, whatever the other stations hold. On 2026 day 153 (`_rap_E24_k2_n153_24`)
  that removed 370 of 2,880 epochs in five network-wide gaps, while 70 of the day's 72 station files had data.
  The key `network.epoch_schedule` (`datum_station`, the default and today's schedule; `union`) schedules the grid
  epochs the producer stations hold. Built default off (round 47, in int at 28a1a7f). Proofs on m1218r47: identical where
  the datum station has every epoch; through its gaps the network keeps its integers. The epochs it withheld on day 153 come
  from a station's rank test, not from the schedule; the floor of that test (`network.station_pd_rank_floor` 10) removes them, every
  forecast met. The answer to a stop of the whole network (`network.ring_fix.network_stop_s` 300) does its part and leaves the network worse
  after the stop: off, no candidate. Both built default off in round 50. Its second form (the wind-up walked through the stop,
  the held integers kept and tested together; two keys, default off, round 50c) keeps 245 and 472 integers through the simulator's stop, all right, finds
  every planted slip and gains for 14 and 16 of 16 users in the first hour; on four observed days the walk alone is clean, and the test keeps a wrong integer
  at one station (last heading).
- **dates:** 2026-12-18 (the desk page, the build, the plain suite, this card, the pre-check); 2026-12-21 (the proofs, the
  withheld epochs, the stop of the whole network, the floor of the rank test, the proofs of the floor and of the stop on m1221r50).
- **knobs / posture:** new, default off: `network.epoch_schedule` (ledger UNVALIDATED),
  `network.epoch_schedule_min_stations` (default 2, ledger PARAM), `network.station_pd_rank_floor` and
  `network.ring_fix.network_stop_s` (both 0). The pair `network.epoch_schedule` union with `network.station_pd_rank_floor` 10 is armed since
  2026-12-21 in the 14 reference files (heading of that evening); `network.ring_fix.network_stop_s` in none until 2026-12-28.
  The second form of the stop: `network.stop_windup_walk` true in the 14 files since 2026-12-22 (card ESU2); `network_stop_s` 300 with `network_stop_test_level` 0.001 in the seven two-system files since 2026-12-28 (ESU2).
- **code:** branch `net/epoch-schedule-2026-12-18` at 00c11dc (from int 38b8336), merged into the integration round
  `round/r47-2026-12-18` (31a55b9), in `int/2026-12-01` at 28a1a7f. `rinex/MultiRinexSync` (the union path, `SyncSchedule`, `SyncScheduleReport`),
  `network/driver/EpochSchedule` (the run-start line, the observer, the counters, the run-end report), the loader in
  `config/GnssConfigLoadNetwork.cpp`, the wiring in `network/driver/ApplicationNetworkSetup.cpp` and
  `network/diag/RunTraces.cpp`.
- **run dirs (read only):** `D:/GnssProcessorSupport/runs_r44/_rap_E24_k2_n153_24` (the defect);
  `D:/GnssProcessorSupport/runs_dso` (the pre-check on m1218r44c); `D:/GnssProcessorSupport/runs_es` (the proofs and the
  withheld epochs).
- **source:** the managing session's order after `D:/GnssProcessorSupport/gates/station_verdict_r44/RULE_V_DESK.md`
  section 7.1; the desk page `D:/GnssProcessorSupport/gates/epoch_schedule_2026-12-18/EPOCH_SCHEDULE.md` (sections
  1 to 7) and its folder (scripts, tables, the build record `build/README.md`); the managing session's rulings of
  2026-12-18 (the build, the three deviations accepted, this card).

**Outcome.** Open; the union with the floor at 10 armed 2026-12-21 in the 14 reference files; the stop: card ESU2. The epochs come from the clock datum station's file, so its gaps stop the whole network;
with `union` three gaps of day 153 no longer cost the integers (held rows 122,386 to 344,019). The 20 to 22 epochs still withheld came from a rank
test that admitted VOIM00MDG on rounding; with the floor every epoch is emitted, as if the station were absent. Held integers pass a stop of the whole network
over 900 s. The key that releases them was run and is worse: 1,534 wrong held link-epochs against 13 on the GPS-only simulator, because a
station's zenith delay after a start from code is worse than its stated sigma. A second form, which keeps the integers and tests them
together, keeps none wrong on the simulator; on four observed days its walk alone is clean and its test has a gap (several slips at one station).

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The defect

- **Where.** `ApplicationNetworkSetup.cpp` makes `network.clock_datum_station` the sync reference;
  `MultiRinexSync::synchronize` builds the schedule from that station's epochs only and takes each other station's
  epoch within `epoch_sync_tolerance_s` of it. The stream front end has the same tie by its default
  (`network.streaming.require_datum_station` true drops every grid epoch without the datum station).
- **What it did** (`runs_r44/_rap_E24_k2_n153_24`, field day 153, 24 hours, engine m1218r44c): 2,510 epochs of
  2,880, none from 06:14 to 07:16 (61.5 min), 08:59 to 09:16, 09:59 to 10:46, 11:59 to 12:31 and 12:44 to 13:16
  (3.1 h in all), epoch for epoch the gaps of MBAR00UGA's file. The clock product is complete; 70 of the day's 72
  station files have data inside each gap. At each gap's end every station resumes every arc at once (wind-up
  restarts, arc resumptions, the wet delay's slip latch at 33 to 40 stations); the largest phase ratios of the
  station verdict's rule V and 8 of its measure-only events come at or within three hours of a gap's end.
- **Reach** (the desk census of 628 kept network runs): three runs crossed a gap of their datum station (the 24-hour
  day 153 and the afternoons of days 153 and 154), none a baseline row. MBAR00UGA's files have gaps on days 153
  (five), 154 (four) and 155 (three), none on days 143 to 147; the simulator's S30000SIM and Oregon's MTCL00USA have
  none. No kept replay user reads any of the three runs.
- **The network without its datum station** (a reading of the code, not yet a measurement): every reference file
  arms the chain or the prioritized datum, under which the clock datum station is an ordinary station (the clock
  gauge pins satellite clocks; the phase datum is elected among the stations present). The one per-epoch effect is a
  chain root handover where that station is the root (the GPS-only rows): armed, unit-tested and seen pinned in
  recorded runs.

## 2. The design as built

- **The key.** `network.epoch_schedule`: `datum_station` (default) is today's `synchronize()` untouched; `union`
  keeps every epoch of the datum station in file order and adds each grid epoch `k * step` it lacks that at least
  `network.epoch_schedule_min_stations` key stations hold. Key stations are every station but the held-out consumer,
  which is still matched and never makes an epoch.
- **The step** is the modal epoch spacing voted across the key stations (a tie goes to the smaller); the schedule is
  refused unless the step exceeds twice the matching tolerance. A station epoch off the grid makes no epoch and is
  counted.
- **Matching.** An added epoch is merged before the next datum-station epoch; every epoch matches each station by
  the same forward cursor as today's loop, so an epoch the datum station has is built exactly as today.
- **Loader.** An unknown value, a floor below 1, and `union` with neither `network.phase_datum_eq34` nor
  `network.phase_datum_prioritized` are refused (the legacy single-pivot datum skips every epoch without the datum
  station). `union` under `network.streaming` is warned inert.
- **Telemetry** (standing invariants 4 and 7): the union writes the reference schedule's own log lines first, then
  its own line (epochs, added, without the datum station, spans, under the floor, off the grid); the observer
  `networkEpochScheduleEdges` (one row of `kNetworkEpochObservers`, slot Admitted) writes the events
  `SCHEDULE datum_absent` and `datum_returned` at the two edges of each span (an epoch without records of the datum
  station: no entry or an empty one); the counters `EpochScheduleCounters` and the run-end report
  `networkEpochScheduleRunEnd` (one row of `kNetworkRunEndReports`); manifest fields `epoch_schedule` and
  `epoch_schedule_min_stations`.
- **Three deviations from the desk design, accepted by the managing session:**
  1. An added epoch takes the first holder's tag (the first key station by name holding it), not `k * step`:
     deterministic, and it keeps the contract that an epoch's time is a real station's tag.
  2. The floor applies to added epochs only; the datum station's epochs are kept whatever the count, so the union is
     today's schedule plus added epochs (the identity by construction).
  3. Test (a), the whole-epoch test with station 0 absent, is built as the knob guard and the observer seam test;
     the whole epoch without the datum station is measured by the proofs instead.
- **Tests:** `tests/network/test_network_epoch_schedule.cpp`, suites `NetworkEpochScheduleSync` (6 cases, among them
  the identity on a complete roster, the filled gap, the floor, the held-out consumer, the first holder's tag),
  `NetworkEpochScheduleKeys` (3) and `NetworkEpochScheduleEdges` (3, among them
  `AnEntryOfTheDatumStationWithNoRecordsIsAnAbsence`); `NetworkStreamAligner` case
  `WithoutTheDatumGateAnEpochWithoutTheDatumDispatches`; the epoch contract's and the observer table's rows.
- **Checks on 00c11dc:** Debug `gnss_tests` 6,856 cases in 1,020 suites, 6,749 passed, 107 skipped, 0 failed;
  `gnss_simulator_selftest` 99 of 99; `nom_epoch_lint`, `gen_config_dump --check`, `config_posture_check
  --verify-loader`, `docs_record verify` pass.
- **Not in the build:** the streaming gate's default and the S line's `pdr=`, which goes stale after any root
  handover unless `contract_rebroadcast_s` > 0 (already today); each is a separate question.

## 3. Proofs (on the integration engine m1218r47)

1. **The all-keys-off equality:** the 44 runs against `runs_r45eq`, 0 different.
2. **Key on against the kept key-off twin, products and traces equal to the byte** (the schedule's own log lines
   aside), four networks: `_rap_a_BA8N_n146_6` (the one of the 44 that reaches the schedule), the two-system network
   of day 146 (`runs_rr17` GE9), the two-system network of day 153 from 00:00 to 06:00 (its datum file has gaps
   later in the day: the union builds a different schedule for the file and the same one for the window, the case
   that could differ and must not), the simulator's two-system network. The whole set of networks of record runs key
   on at the author's one rerun after the arming.
3. **The behaviour at an absence:** (i) day 153 from 06:00 to 12:00, key off against on, the two-system reference
   file with users and a GPS-only pair (MBAR is the GPS-only root): off 474 of 720 epochs, on 720; through the three
   gaps the held share by 10 minutes, the marks, the events, the chain's root rows, six users; expected off every
   station's arcs resume at each gap's end, on only MBAR's. (ii) The simulator with a copy of S30000SIM's file cut
   from 02:00:00 to 02:59:30 (the fixture untouched), key off (600 of 720) against on (720): the truth audit, held
   share, the built-in user.
4. **The pre-check** on m1218r44c (today's engine, no build): the datum station out for an hour against a generic
   station out for the same hour, 7 networks and 12 users; a stop if the datum station's absence shows anything a
   generic station's does not.

## 4. Triage (standing invariant 3)

- **Field-inert** for the six-hour beds of record: every one runs where its datum station is complete (2026 days 143
  to 147 whole, days 153 to 155 from 00:00 to 06:00, the simulator from 00:31, Oregon days 316 and 318), so the
  union adds no epoch there (the desk census: 0 grid epochs without the datum station, 0 off the grid); proof 2
  checks it by equality.
- **Field-blocking** for any run past a gap of its datum station (day 153 after 06:14, day 154 after 07:59, day 155
  after 06:14, any day-long run on those days) until the key is armed, and for a streamed producer with
  `network.streaming.require_datum_station` on (its default): a silent datum station stops it for as long as it is
  silent. The streaming gate is not in this card's build.

## 2026-12-18: the pre-check (section 3, proof 4)

Engine m1218r44c, one hour from 02:00:00, the clock datum station out against a generic station out, against the networks and
users of record (`runs_rr17`); 7 networks, 12 users; grade `D:/GnssProcessorSupport/gates/epoch_schedule_2026-12-18/precheck/out/GRADE_precheck.txt`.

- No epoch lost in any arm; the root handovers pinned; the rest of the network within 0.07 point of the generic station's held share;
  truth audit 0 wrong in all four simulator arms; the day 146 users within 0.7 mm.
- One difference, at the GPS-only simulator's built-in user: its hour-3 median is 108.0 mm with S30000SIM out, 32.2 mm with S59000SIM
  out and 31.9 mm in the control. It is a flip of an hourly median: the user is over 10 cm at 63, 58 and 59 of that hour's 120 epochs, first
  fixes at 03:31:30 (ratio 4.18) against 03:29:30 (ratio 4.21), and the three agree within 1 to 2 mm afterwards.
- Ruling of the managing session: the schedule is kept; in its proofs this user is read by the time of its first fix, not by the
  hourly median.

## 2026-12-21: the proofs on m1218r47 (section 3, proofs 1 to 3)

Engine `gnss_processor_m1218r47.exe`, sha256[:16] b8ceba27e615d0b5 (4a46963; round 47 in int at 28a1a7f, whose later commits change tests only).
Forecasts, graders and grades: `D:/GnssProcessorSupport/gates/epoch_schedule_2026-12-18/proofs/`; runs in `D:/GnssProcessorSupport/runs_es`.

**Proof 1, every key off: accepted.** 44 runs against `runs_r45eq`: products, traces and log lines equal; one file differs, the run
manifest of the one network among them, which now names the two keys with their defaults (`gates/merge_1218r47/r47_check_a.log`; the
forecast of 0 had overlooked that the manifest names every key the loader reads).

**Proof 2, key on where the datum station has every epoch: 4 pairs, 0 different.** BA8N day 146, GE9 day 146, GE9 day 153 from 00:00 to
06:00, GE9 on the simulator; products and all 40 or 41 traces equal to the byte but for the timing columns of three files; 720 epochs
emitted in each, 0 without the datum station.

**Proof 3 (i), day 153 from 06:00 to 12:00**, 720 epochs, three gaps of MBAR00UGA (06:15 to 07:16, 09:00 to 09:16, 10:00 to 10:46):

| | off | on |
|---|---|---|
| epochs processed, emitted (two systems) | 474, 474 | 720, 700 (20 withheld from 06:33:00 to 06:44:30) |
| epochs processed, emitted (GPS-only) | 474, 474 | 720, 698 (22 withheld, the same span) |
| held rows (two systems; GPS-only) | 122,386; 53,213 | 344,019; 165,191 |
| largest fall of the other stations' held share between two 10-minute bins, points (two systems; GPS-only) | 64; 76 | 1.8; 4.3 |
| links released in the 10 minutes after each gap (two systems) | 202, 70, 35 | 4, 4, 4 |
| stations whose arcs resume at each gap's end (two systems) | 0, 1, 8 inside the gap limit, every other arc born again | MBAR00UGA alone |
| built-in user, 3D median of hours 07 to 11, mm (two systems) | 606, 26, 461, 678, 163 | 24, 16, 21, 14, 10 |
| the same, GPS-only | 1392, 630, 1523, 715, 359 | 830, 27, 30, 16, 23 |

As forecast but for two lines. 720 of 720 epochs emitted was forecast with the key on: the withheld epochs have the next section. A
handover of the GPS-only chain's root at 06:15:00 was forecast: a chain started at 06:00 never has MBAR00UGA as its root (0 handovers); the
24 h run makes that handover, pinned.

Six replay users (CEDU, HARB, KOKB, QUIN, STPM, WTZZ) from 07:00 on each network, 600 epochs; the key-off users run through the gaps on the
filter's prediction:

| 3D median of the hour, range over the six (mm) | 08 | 09 | 10 | 11 |
|---|---|---|---|---|
| two systems, off | 14 to 32 | 70 to 464 | 6 to 35 | 15 to 311 |
| two systems, on | 8 to 18 | 7 to 21 | 5 to 15 | 7 to 20 |
| GPS-only, off | 29 to 803 | 322 to 691 | 131 to 401 | 228 to 536 |
| GPS-only, on | 10 to 68 | 8 to 28 | 9 to 19 | 8 to 23 |

With the key on all 12 are fixed at the first epoch after the second and the third gap (09:16:00, 10:46:00; 0.3 to 2.6 cm). With it off
the two-system users need 30 to 53 minutes (WTZZ after the third gap: not again before 12:00), and of the GPS-only users one is fixed
again before 12:00 (HARB, 11:43:30). The key-on median is the smaller at all 12 in hour 09; at three two-system users it is 0.3 to 5.7 mm the
larger in hour 10. A first set of these users is void: a replay counts `network.start_offset_hours` from the wire's first epoch, and it
had been written from midnight, so they started an hour after the wire's end (`withheld/check_replay_window.py` now checks this).

**Proof 3 (ii), the simulator with an hour cut from S30000SIM's file** (02:00:00 to 02:59:30; the fixture untouched):

| | off | on | the injector's outage of the same hour |
|---|---|---|---|
| epochs emitted | 600 | 720 | 720 |
| held rows, of them wrong (two systems) | 290,547, 2,791 | 404,003, 0 | 404,003, 0 |
| held rows, of them wrong (GPS-only) | 152,849, 13 | 214,434, 0 | 214,434, 0 |
| built-in user, first fix after 03:00:00 (two systems; GPS-only) | 03:43:00; 04:30:30 | 03:00:00; 03:31:30 | 03:00:00; 03:31:30 |

On, as forecast: the two ways to take the station out agree in the number of held rows, in the held share by 10 minutes and in the built-in
user's hourly medians. Off, the forecast of 0 wrong rows is not met; the last section below has the cause.

## 2026-12-21: the epochs withheld on day 153 from 06:33:00 to 06:44:30 are a station's rank test, not the schedule

ring-fix-tree's 24 h run of day 153 under `union` (`runs_r47p/_rap_E24u_n153_24`, m1218r47) processed 2,880 of 2,880 epochs and withheld
22. The 6 h proof arms reproduce it from a start at 06:00 without the station-work keys: 20 withheld on two systems
(`runs_es/_rap_ESon_GE9_n153_0612`), 22 on GPS alone (`_rap_ESon_BA9_n153_0612`).

**Cause.** VOIM00MDG returns at 06:30:00 after 13,770 s with five or six GPS satellites on L1 alone and no Galileo, until its file ends
at 06:44:30. With a free slant ionosphere and one band, its receiver clock is a free direction: a clock shift is taken up by the
ionospheres and the ambiguities (null direction CLK -0.73, ZWD +0.63, AMB, IONO). `network.station_single_band_park` (card SEN, armed) takes
the receiver phase bias out of the block, which leaves this one direction, and the station meets the rank test of the local block
(smallest pivot at least 1e-12 of the median pivot). The pivot it is judged on is rounding error beside a weight of 1e10: -4.7e-9, -1.7e-9,
-1.2e-8, +2.4e-9, -1.7e-9 at 06:30:00 to 06:32:00 (refused, five epochs). At 06:32:30 the rounding falls above the bar and the station is
admitted, with a clock sigma of 56 km (105 km in the 24 h run). From 06:33:00 the block carried from that epoch puts information on the
common GPS clock level (`ddi_breach` CLK|G, 1.0e-3 against a cutoff of 1.2e-5): the gate finds one free direction where two are declared
and withholds. Not traced: through which carried row the rounding reaches the clock level.

**Tests** (06:00 to 07:15, forecasts written first, all three as forecast; `gates/epoch_schedule_2026-12-18/withheld/GRADE_nets.txt`):

| arm | change | emitted | VOIM00MDG |
|---|---|---|---|
| `ESon_GE9_n153_0612` | none | 130 of 150 | in at 06:32:30 |
| `WH_out` | VOIM out, 06:30:00 to 06:44:30 (injector) | 150 of 150, no breach | out |
| `WH_anchor` | clock datum station WTZR00DEU, present at every epoch; schedule key off | 130 of 150, the same 20 epochs | the same pivots to the last printed digit, in at 06:32:30 |
| `WH_nopark` | `station_single_band_park` off | 150 of 150, no breach | refused at all 30 epochs |

The absence of MBAR00UGA has no part: the same epochs are withheld with a datum station that is there. Nor has the handover of the
chain's root. The 24 h run hands its GPS root over at 06:15:00 (2 handovers, one a signal, pinned at the new root's carried receiver
phase bias, 64 satellite edges kept in the old root's frame; the time read from the rings in `network_ring_fix.csv`, the Galileo root
stays). `WH_day` (the same 24 h network with VOIM out, to 07:30) makes the same handover and emits 900 of 900 epochs, with the built-in
user fixed throughout; the 6 h arms make no handover (roots CAS100ATA for GPS and CUSV00THA for Galileo before and after) and withhold 20.
`union` only made the network process the epochs in which VOIM is back; on `datum_station` they are skipped with MBAR00UGA's gap.

**Cost at the users** (six receivers, two systems, moving users, started at 05:00 on the settled 24 h network and followed to 07:30;
`GRADE_users_abc.txt`):

| wire | integers from 06:33:00 | largest 3D error, by receiver | epochs over 10 cm |
|---|---|---|---|
| (a) the 24 h run, 22 withheld | lost at the first missing epoch in all six; fixed again 06:53:00 to 07:10:00 | 0.46 to 1.71 m | 16 to 33 |
| (b) the same network with VOIM out, 0 withheld | kept (first fix by 06:33:30) | 0.026 to 0.070 m | 0 |
| (c) wire (b) with the same 22 epochs cut out | as (a) | 0.46 to 1.70 m | 16 to 33 |

(a) and (c) agree to about a centimetre in the largest error and at the same epoch of the first fix: the cost is the missing epochs, not the
epochs emitted with VOIM in the solve. At the first epoch without corrections (`ssr_max_age_s` 20) the user drops every satellite, and the
position's stated sigma goes from under 5 cm to 95 m (its process noise over 30 s). The epochs were recoverable without loss: the
network's built-in user keeps its integers at all 121 epochs from 06:29:30 to 07:29:30 with VOIM out, largest error 2.8 cm. By the response
doctrine the withhold is an adaptation failure.

**One missing epoch costs as much as 22** (`GRADE_lengths.txt`, `GRADE_queue.txt`; the wire of `WH_day` with epochs cut from 06:33:00
on; the forecast that one or two would be survived was wrong):

| hole | user as in the reference files | with `network.closed_loop.epoch_wait_s` 90 |
|---|---|---|
| 1 epoch | all six lose every integer; fixed again after 8.0 to 28.0 min, first epoch back 0.21 to 1.93 m | five fixed at the first epoch back (06:33:30), STPM at 06:34:00 (06:33:30 without a hole); within 5 mm of the unbroken run |
| 2, 4, 10 epochs | the same: 9 to 34, 9.5 to 32.5, 10 to 26 min | not run |
| the 22 withheld | 8 to 25 min after 06:45:00 | the same as for one epoch; within 8 mm of the unbroken run, 1.2 mm in the last ten minutes |

The step is the user's own rule. With `processing.ssr_max_age_s` 20 (armed 2026-12-17) no record is young enough 30 s after the last one, so
`network.closed_loop.drop_unrecorded` leaves every satellite out and prunes every ambiguity, ionosphere and held pair. The ledger row of
`ssr_max_age_s` names this cost as not measured. At the earlier limit of 30 the one missing epoch is run on records 30 s old, 1 mm from the
unbroken run (`WHu_o01`); that is no way back, since 20 took the excursions at a datum change from 40 to 1. The waiting queue (card U1S2: a
missing network epoch is skipped, the first complete one runs over the gap) keeps both. The network's built-in user loses its integers
by another step: it is not called at a withheld epoch, its wind-up accumulator restarts past 300 s and
`windup_restart_refloat` re-floats both systems (06:40:30, after 480 s).

The queue does not replace the schedule. The proofs' 24 users of day 153 with the queue on (`ESoffu3_*`, `ESonu3_*`,
`proofs/GRADE_users_queue.txt`): on `datum_station` no user keeps its integers through a gap of MBAR00UGA (16, 46 and 61 minutes, longer than
the network's own `phase_leveling_max_gap_s` 900), and the first fix after each comes within 2 minutes of the time without the queue (QUIN after
the second gap excepted: 11:31:00 against 09:57:00); on `union` nothing changes.

**How rare.** 568 kept network runs, 59.5 million rows of receiver states: outside VOIM00MDG in these runs the largest stated sigma of any
clock, inter-system bias or code bias is 17.2 m; none is above 100 m (`scan_all_kinds.txt`). The withhold occurs in no other kept run.

**Proposed fix, for the managing session's word (nothing written).** The pin-aware median scale lowered the bar below the rounding of the
factorization it judges. The test gains a second bound, in the block's own scale: a pivot under n x eps x (largest pivot) is rounding
and the station is refused, as it is today when the draw falls the other way. Here the floor is 14 x 2.2e-16 x 1e10 = 3.1e-5, a sigma of
about 180 m: 76 times the largest rounding pivot seen in these arms (4.1e-7), and 109 times below the weakest state of the 568 runs
(17.2 m, 3.4e-3). A block without a 1e10 weight keeps today's bar. The refusal and the later return are the events that exist
(`sta_refused`, `sta_returned`). One key, default off, with a count of the stations the floor would refuse while it is off, so an equality set shows
its reach.

**A smaller finding.** The run-end count of the single-band park goes on after the station has left (660 parked
station-epochs in a run where VOIM has 30): the held keys are not cleared when the station has no epoch.

## 2026-12-21: held integers pass a stop of the whole network (found in the key-off arms)

Scripts and grades: `proofs/es_wrong_branch.py`, `es_wrong_tree.py`, `es_wrong_cycle.py`, `GRADE_sim_wrong_*.txt`. Today's posture, not the key.

1. **Shown.** The ring fix releases a held link absent for more than 900 s, but counts the absence from the first processed epoch at which
   the link is missing (`RingFix.cpp`, `ringFixReleaseStep`, `absent_since_s`). When the whole network stops there is no such epoch: at the
   return the link is present, is held in that epoch's solve, and is released (refloat) one epoch later. Held at the first epoch back and
   one epoch later:

   | stop | two systems | GPS-only |
   |---|---|---|
   | simulator, 3,630 s, back at 03:00:00 | 338, 0 | 169, 0 |
   | day 153, 990 s, back at 09:16:00 | 336, 0 | 233, 0 |
   | day 153, 2,790 s, back at 10:46:00 | 285, 1 | 132, 0 |

2. **Shown.** Some of these integers are wrong at that epoch: 54 of the 338, 13 of the 169. The wind-up accumulator restarts after 300 s,
   which moves an arc's integer by a whole turn where its wind-up has passed a half cycle meanwhile (161 of 871 arcs of the simulator). Around
   the link's cycle these steps add to zero for 283 of the 284 two-system links the truth audit marks right at 03:00:00, and to one turn
   for all 54 it marks wrong. That 103 of the 124 links marked wrong over the run carry the key-on run's integers does not make them right:
   the key-on run's accumulators never restarted. The 13 GPS-only rows are all at 03:00:00.
3. **Not shown, likely: the stale epoch pulls later decisions.** The float of three links of S14000SIM comes back within 0.01 to 0.23 cycle of the
   stale integer (stated sigma 0.21 to 0.22 one minute after the release) and stays there; E11 is decided at it at 03:15:00, E18 and E36
   at 03:20:00. The tree then takes the E11 link as an edge; at 03:20:30, 03:35:00 and 03:46:30 every Galileo link marked wrong crosses the
   edge S14000SIM to E10 and no right one does, and from 03:47:00, with that edge replaced, none is wrong. A run that releases the stale
   holds before the solve would show it; none has been made.

**Reach.** `union` removes the stop where only the datum station's file has a gap. Any other stop of the whole network over 900 s without a
restart meets the defect; the live rehearsals stalled the producer for 3 and 10 minutes only (`gates/live_rehearsal/EVENTS10_RESULTS.md`).

**Proposed, for the managing session's word (nothing written).** The release reads the link's last processed epoch: a held link not seen for more
than the horizon is released before the solve, cause gap, whether or not epochs were processed meanwhile. One key, default off; the
simulator's cut arm with the key off and on is the test of point 3.

## 2026-12-21: the week roll, on the same engine (section 4 of the proofs' forecast)

Recorded here because it was forecast and run with these proofs and has no card of its own. A two-system network of 2026 days 143 to
144, 480 epochs, two hours on each side of the end of GPS week 2419; test folder `D:/GnssProcessorSupport/gates/week_roll_2026-12-18`, runs in
`D:/GnssProcessorSupport/runs_wroll2`; six users (CEDU, HARB, KOKB, QUIN, STPM, WTZZ), 420 epochs each. As forecast:

- **The engine.** Users of the control network on m1218r47 against m1218r44c: every row of the user trace equal
  (`proofs/GRADE_roll_C47.txt`).
- **The station work armed** (the verdict with its return, rule K at two windows, the pull, the position prior; `GRADE_roll_K_net.txt`)
  against the control network without it: 480 of 480 epochs emitted in both; no station out, returned, adopted or planted; held share of
  the hour after the roll 89.46 against 89.32 %; events at the roll epoch 393 against 388, sigma0 0.333 against 0.331. That burst is the
  product's day boundary, not the roll: a midnight without a week roll has 535 events and 0.37.
- **Its users** against the control network's (`GRADE_roll_K47.txt`): from the roll on the 3D median changes by -0.70 to +0.48 mm
  (limit 3), the positions differ by at most 3.2 mm, and the number of fixed epochs is the same at all six.

## 2026-12-21: the mechanism of the stop, read before any code (the managing session's ruling)

Read at 28a1a7f and in the event files of the four key-off arms of section "held integers pass a stop of the whole network".

1. The response to a tracking break (`network.ring_fix.resume_response`, armed as release) acts on the slip layer's resumption records. A
   record needs at least one missed PROCESSED epoch (`RawObservables.cpp`, step 5: `epoch_idx - prev.epoch_idx - 1`). A stop of the whole
   network processes no epoch, the index goes on by one, and no record is written: the response has nothing to read.
2. The wind-up restart is measured in seconds and is seen: 720 restarts of 3,630 s at 03:00:00 on the simulator. Its response (refloat and
   latch, which would release the hold as a slip) stands down past 900 s, "beyond_carry", because the carried ambiguity ends with the gap
   (`SlipQc.cpp`, `networkSlipDrainWindupRestart`).
3. The carried ambiguity does end, but in PASS B, after the release step. The hold is not part of the carry, so the integers enter that
   epoch's solve; one epoch later the release step misses the carry and releases them (cause refloat: 338, 169, 336, 232, 284 and 132
   links in the arms).
4. The ring fix's own gap limit (900 s) counts from the first processed epoch without the link, so it never starts.
5. Hence the length: a stop of 300 to 900 s is answered in its own epoch by the wind-up response, one over 900 s by nothing. A stop of
   that middle length has not been run; this line is read from the code.

**The live rehearsals did not stop the network.** The two stalls held back the producer's output; its product has all 444 epochs and
equals the unpaced control's (`gates/live_rehearsal/EVENTS10_RESULTS.md`, sections 1 and 2). They passed because no data were missing, not
because they were short. The sentence under "Reach" above that names them as shorter stops is wrong in that point: no run of record but the
key-off arms of this card and the day-long runs of days 153 and 154 has a stop of the whole network.

**The form, confirmed.** The missing piece is the record, not the response. A stop of the whole network longer than a length in seconds (one key,
default off) is a tracking gap for every held link: each gets the reading "not measured" and goes through `resume_response`, in the first
epoch back, before the solve. Not measured, whatever the level comparison says: a wind-up restart moves both bands alike, which neither the
geometry-free nor the wide-lane level sees.

## 2026-12-21: the floor of the rank test, from a desk table made before any build (the managing session's order)

The form proposed above (a pivot under n x eps x the largest pivot) is wrong, and so is its margin. The "109 times below the weakest
state of the 568 runs" counted receiver clocks, inter-system and code biases only. An ambiguity or slant ionosphere stated at 64 to
116 m (the gross line-of-sight deweight with its carry erased) has a pivot of 7.5e-5 to 1.2e-4, under that floor (1.6e-4 to 2.2e-4):
CEBR00ESP day 143, CUSV00THA days 145 to 147 and 154, PARK00AUS day 146, KIT300UZB day 153, LCS200USA Oregon day 316, ratio down to
0.42. The pivot's share of its own diagonal fails too, once the pivot order is Eigen's (the next pivot is the largest original diagonal
of the columns left): VOIM00MDG's admitted block at 06:32:30 has share 1.18e-10.

**The form written: each pivot against the rounding the factorization can carry into it**, d_k / (n eps (sum_i |v_i| sqrt(N_ii))^2),
v = L^-T e_k, the smallest over the block's pivots. Singular blocks lie below 1, blocks with information far above:

| side | blocks | statistic |
|---|---|---|
| singular, synthetic | 18,000 shaped like a station; 2,000 dense random, weights over eight decades | at most 0.043; at most 0.163 |
| VOIM00MDG admitted at 06:32:30 (exported block) | 1 | 0.033 |
| VOIM00MDG refused, 06:30:00 to 06:32:00 (pivots of the events) | 5 | 2.4e-4 to 1.7e-3 in size |
| admitted blocks, exported (cold and settled epochs, KIT300UZB's deweighted E21, POVE00BRA) | 318 | at least 5.18e4 |
| model of the data rows, every admitted station-epoch: the eight field days (6 h), the simulator, day 153 (24 h), Oregon days 316 and 318 (24 h), two systems and GPS-only | about 1.1 million | at least 4.06e4 |

The model lies within a factor 0.059 to 9.3e4 of the exported blocks' statistic, so the weakest admitted station-epoch stands at
about 2.4e3 or more. Suggested value 10: 60 times the largest singular block, 300 times VOIM00MDG's admitted block, 240 times below the
model's weakest admitted block after its factor. The 284 blocks refused on record (7 stations, |pivot| at most 4.1e-7) stay refused.
Table, forecasts (five of six held; the model does not reproduce the cold epoch's matrix to 1e-3) and scripts:
`D:/GnssProcessorSupport/gates/rank_floor_2026-12-21/README.md`.

**Code, not built.** Branch `net/rank-floor-2026-12-21` at 2544293 (from 28a1a7f): `network.station_pd_rank_floor` (0 off; (0, 1000]),
ledger UNVALIDATED. A block that passes the pivot test and lies below the floor is refused like any rejected block: the same drop,
`sta_refused` and `sta_returned`; `sta_pd_dropped` adds `floor_ratio` and `floor_col`; while armed, a count of the floor's refusals and
the smallest ratio of an admitted block at the run end. It joins card PCE's code in the round after rounds 46b and 48. Proof when built
(forecast): the day 153 arm from 06:12 with the key 10 refuses VOIM00MDG at every epoch from 06:30:00 and emits every epoch; every
other station-epoch is admitted as without the key; the 44-run equality with the key off: 0 different.

**Not traced: how the rounding of VOIM00MDG's admitted block reaches the common GPS clock level.** With the floor the trigger is gone;
the trace is worth one traced arm only if the floor's proof shows the hold-back survives.

## 2026-12-21: the proofs of the rank test's floor (round 50, engine m1221r50)

Code merged as built on its branch (2544293) into `round/r50-2026-12-21`. Value 10. Forecast before any run:
`D:/GnssProcessorSupport/gates/merge_r50/FORECAST_r50.md`, section 1; grades `grade_F0.txt` to `grade_F3.txt`, `grade_F3u.txt` in the same folder.

| arm (2026 day 153) | forecast | result |
|---|---|---|
| F0: two systems, 06:00 to 12:00, schedule from the datum station (never sees VOIM00MDG) | the floor silent, products identical | met: 0 refusals, 0 of 474 epochs differ, smallest admitted ratio 4.26e4 (CPVG00CPV) |
| F1: two systems, 06:00 to 12:00, `union` | VOIM00MDG refused at its 30 epochs, withheld epochs 20 to 0 | met: 30 of 30 (5 without the floor), 720 of 720 epochs emitted, products equal before 06:32:30, smallest admitted ratio 4.26e4; built-in user first fixed 07:08:00 against 07:19:30 |
| F2: GPS-only, the same | withheld 22 to 0 | met: 30 of 30, 720 of 720, smallest admitted ratio 8.08e4 |
| F3: two systems, 00:00 to 07:30, `union` | withheld 22 to 0, 900 of 900 emitted, smallest admitted ratio above 1,000 | met: 30 of 30, 900 of 900, 6.69e4 (NYA200NOR) |
| F3's six users, 05:00 to 07:30 | as on the wire with the station taken out by hand: largest 3D from 06:33 0.026 to 0.070 m, 0 epochs over 10 cm | met: every user trace byte-identical to that wire's; on the wire with the 22 epochs withheld 0.46 to 1.71 m and 16 to 33 epochs over 10 cm |

- **With the floor the network behaves as if the station were absent.** F3's products are identical in every epoch to those of the run
  in which VOIM00MDG was taken out by an injected outage (`runs_es/_rap_WH_day_GE9_n153`).
- The floor itself refused 4, 4 and 2 station-epochs (F1, F2, F3), all of VOIM00MDG; the pivot test refused the others. No other station
  was refused in any arm. The weakest admitted block stands at 4.26e4, 4,000 times above the floor.
- **The hold-back is gone with its trigger,** so the trace named at the end of the section above is not needed for the floor.
- Every key off: the round's equality (47 runs) is clean, `gates/merge_r50/check.log`.
- **Not run with the key on:** the eight field days (the desk table covers their station-epochs, no engine run does) and a regional network.

## 2026-12-21: the proofs of the network stop (round 50, engine m1221r50): the key does its part and the result is worse

`network.ring_fix.network_stop_s` 300, merged from its branch (9d4f106). Forecast: `FORECAST_r50.md`, sections 2 and 2a. Grades `grade_S1.txt` to
`grade_S5.txt`, `grade_S5u.txt`; the desk reading `READ_network_stop.md` and its tables `ns/`, all in `D:/GnssProcessorSupport/gates/merge_r50/`.

| arm | quantity | key off | key on |
|---|---|---|---|
| S2: simulator, GPS-only, one stop of 3,630 s | held at the first epoch back, of them wrong | 169, 13 | 0, 0 |
| | wrong held link-epochs, wrong decisions | 13, 0 | 1,534, 24 |
| | share held from 03:00:00 | 78.52 % | 63.86 % |
| | built-in user, 3D median of hours 3 and 4 | 1,044, 230 mm | 1,395, 576 mm |
| S1: simulator, two systems, the same stop | held at the first epoch back, of them wrong | 338, 54 | 0, 0 |
| | wrong held link-epochs, wrong decisions | 2,791, 50 | 17,457, 85 |
| | share held from 03:00:00 | 78.05 % | 64.78 % |
| | built-in user, hours 3 and 4 | 618, 41 mm | 910, 272 mm |
| S5: 2026 day 153, two systems, stops of 3,690, 990 and 2,790 s | links answered | none | 0, 467, 204 |
| | share held from 09:16:00 | 43.20 % | 21.09 % |
| | built-in user, hours 4, 5 and 6 | 461, 678, 163 mm | 677, 514, 449 mm |
| S3, S4: no stop (2026 day 146; simulator) | products and traces | | identical but for the key's two log lines |

**The forecast failed.** It expected 0 wrong held link-epochs in S1 and S2 (named uncertain for S1, called firm for S2) and S5's share within
10 points. What held: every stop answered once, 0 links held at each first epoch back, no difference before a stop, S3 and S4 silent.
S5's six users: after the stop that ends at 09:16:00 all fix again between 09:49 and 09:57 with the key off, and none before the next stop at
09:59:30 with it on.

**The reading.**

1. The counts overstate how many integers are wrong. The audit reads each link, and each decision, along the chain, so one wrong integer
   counts at every link behind it. By closed cycles S2's 24 wrong decisions are one error of one cycle below one station, S05000SIM; S1's 85 are
   11 displaced parts at three stations; the 50 of S1 with the key off are two errors, 49 of them one cycle at S14000SIM. The key is worse
   by this count too: after 03:00:00 at most 3 wrong links at one epoch in S2 against 0, and 6 Galileo and 8 GPS in S1 against 1 and 1.
2. The release leaves no hold, pin or flag that stands behind a first wrong decision. The loops of the first wrong decisions carry the same pins in
   the key-off run, which holds those links right.
3. It makes a start from code. There the zenith delay of the station at the root of each displaced part stood 5 to 14 of its stated sigmas
   off (S05000SIM; S30000SIM and S31000SIM in S1, and S14000SIM with the key off), and the decision trusted the sigma. That is a coincidence seen four times,
   not a proof: S26000SIM stood at 6.3 sigma and displaced nothing, and no run was made with the delay corrected.
4. One state is still carried with the key on: the satellite phase-bias priors of the 7 (S2) and 11 (S1) satellites on kept tree edges, beside
   satellite clocks that start again from code. Two of the seven are on S05000SIM's tree edges. Whether they or the start from code make
   the sigmas too small is not settled; the same simulator day started cold at 03:00:00 would separate the two.
5. The 13 wrong integers of S2 with the key off are whole cycles of wind-up that changed over the stop, each on its own link or on one tree edge of
   its path.

**Limit of the audit.** It starts an arc's whole cycles of wind-up again after 300 s without data, the engine after 900 s. For this stop both did, and
the truth rebuilt from the simulator's files agrees on every held link after it. For a stop of 300 to 900 s the audit is not proven.

**Status (the managing session's ruling, 2026-12-21).** The key stays in the engine, off, and is no candidate for arming.

**Open rows, not built.**

- The wind-up carried through the stop from the geometry, which would remove the cause of the wrong integers held over it.
- The held integers suspended at the stop and tested against the float before they are used again.
- The stated sigma of a station's zenith delay after a start from code: a card of its own (user side), with the causal run.

## 2026-12-21: the stop's second form, written and not run (branch `net/network-stop-keep-2026-12-21`)

The design, its forecast and the scripts behind every number are in `D:/GnssProcessorSupport/gates/netstop_next_1221/` (`DESIGN.md`). All numbers of
this section are desk work on the kept runs of the two sections above; no engine was run on this code.

**Correction to the limit of the audit stated above.** The engine restarts an accumulator after 300 s (`estimation.phase_windup_max_gap_s`, default 300,
set by no arm), as the audit does, not after 900 s. The 900 s is the horizon of the carried ambiguities (`network.phase_leveling_max_gap_s`): beyond it the
response to a restart stands down, so above 900 s a restart passes in silence with the integers still held.

**What goes wrong at the first epoch back with the key off** (S2: simulator, GPS only; S1: two systems).

| what | S2 | S1 | cause |
|---|---|---|---|
| held links that are wrong | 13 of 169 | 54 of 338 | whole cycles of wind-up lost over the stop |
| right links released as slips | 65 of 343 | 115 of 639 | the ionosphere-free slip detector differences the phase over the whole hour; the fixture has no slip on them |

Every link held before the stop was right in both runs. Counted as distinct integers (the smallest set whose removal closes every cycle) the wrong ones are 10 in S2 and 34 in S1.

**With the key off the held integers live for one epoch after a stop.** At 03:00:30 every link held at 03:00:00 is released with the cause `refloat` (169 of 169, 338 of 338; on day 153
336 and 284), because the first solve makes its carried entries anew. So the integers are lost one epoch late, after one solve on them has been carried on (`after_return.txt`).

**The two keys.**

- `network.stop_windup_walk` (`network/slip/StopReturn`): at the first epoch after a time without any epoch of at least 300 s, and before any station model
  is evaluated, every live accumulator is walked through the stop from the orbits in 30 s steps. An arc whose satellite was at the horizon ends. The
  simulator's truth goes on for the same time. On paper the wrong links at the first epoch back become 0 in both beds.
- `network.ring_fix.network_stop_test_level` (`network/ar/RingFixStopTest`): the second answer to a stop longer than `network_stop_s`. The held integers of
  the arcs walked through are kept, the epoch is solved without their rows, each arc in their loops is tested for whole cycles on the joint covariance of the
  floats, a named link is released, a named tree edge is unseated while its links stay, and the epoch is solved again with the rest. In that epoch no
  carried satellite phase bias is folded. After a stop above 900 s no carried ambiguity from before it is folded (the float vehicle otherwise folds it at its birth variance
  about its old value) and the slip detectors start anew. The accepted links keep their integers past the first epoch.

**What the test can see** (a linear model of the runs' own networks at the level 0.001; `joint_test_desk.txt`). One cycle on one band is found in 292 of 300 draws
(S2) and 291 of 300 (S1); one on both bands in 221 and 255. With nothing wrong 0.05 and 0.03 links are released per stop. The model is sharper than the engine by 1.26.
An arc on which one cycle on both bands would be missed more than one time in five is counted as unproven, held, and left to the residual monitors.

**What it would throw away, and the remedy for a tree edge** (`false_release.txt`, eight observed days, 112 stops made to end at ordinary epochs, about 606 links held). When a named tree
edge released every link whose loop runs through it, 2.13 links were lost per stop, up to 37 at one, seven eighths of them through 11 edges named just above the bound. The links through an edge
still hold each other and its pin is a choice of frame, so the edge now leaves alone: 0.29 per stop, 3 at most, with the planted one-cycle slips found alike (531 of 560 on both bands of a link, 533
against 534 of an edge). At the test its pins are loosened to 10 m; the next election unseats it through the slip row's de-seat path; it returns as an ordinary link through the ring fix's gate. Where it
cannot be unseated the links through it are released, at the test for an edge of one band alone, at the election when no other route reaches its child.

**The test does not replace the walk.** On restarted accumulators it would remove 2.3 wrong and 2.9 right arcs in S2, 10.0 and 8.9 in S1. The loader refuses the
level without the walk.

**The warm-up is not repeated.** A cold start folds no carry in its first seven epochs; after a stop everything is carried from the second. The flag that would repeat it also folds the hold
rows, so it would take every kept integer out. With the kept integers no station is loose at the first epoch back (stated zenith sigma 0.051 m at most in S2, 0.024 in S1, linear model;
0.70 and 0.57 m in the median without them). A stop after which few integers are accepted is not covered by this.

**Events at both edges** (standing invariant 7): WINDUP `stop_walk` and `stop_arc_ended`; RINGFIX `network_stop` (verdict `test`), `stop_test`, `stop_test_released`, `stop_edge_named`,
`stop_edge_unseated`, `stop_edge_returned` and `stop_edge_decided`;
two run-end lines.

**State.** Written with a unit suite of its own (`tests/network/test_network_stop_return.cpp`, `tests/network/test_ring_fix_stop_test.cpp`), compiled for errors only. Not
built, no unit test run, no proof made. The arms are in section 7 of `DESIGN.md`; the forecast for the two simulator beds, with the cold start at 03:00:00 as the comparison run, is in its section 9.5.

## 2026-12-21, evening: the union and the floor armed as one pair in the reference files

**Armed.** `network.epoch_schedule` = `union` and `network.station_pd_rank_floor` = 10 in the 14 reference files of the integer-fixing posture (GPS and
Galileo, and GPS-only); not in the frozen and BeiDou lineages. By the author's words, "Yes, arm list A" (2026-12-21, 19:17, relayed by the managing
session), in answer to `D:/GnssProcessorSupport/gates/arming_A_1221/FOR_THE_AUTHOR_ARMING_A.md`, where the pair stood on one condition: nine runs
without a hole with products identical to the runs of record. The managing session asked for the same nine with GPS alone before the GPS-only files took the
pair. Forecasts before the runs: `PAIR_FORECAST.md` and `PAIR_GPS_FORECAST.md` in that folder; read: `pair_read.txt` and `pair_gps_read.txt`.

| proof | result |
|---|---|
| eight 2026 days (143 to 147, 153 to 155), 00:00 to 06:00, and the simulator, two systems, m1221r50 | products identical in 9 of 9; 0 added epochs; 0 stations refused; smallest admitted ratio 5.02e+04 |
| the same nine with GPS alone | products identical in 9 of 9; 0 added epochs; 0 stations refused; smallest admitted ratio 8.92e+04 |
| the traces of the eighteen | identical but for measured times |
| day 153 from 06:00, three holes (above) | 720 of 720 epochs sent against 474; six users within 7 cm from 06:33 |

**Left open.** CEDU 9.3 to 15.0 mm in one hour of day 153; the pair was not run on a regional network; the rows of record move at the rerun only if a day has a hole.

The proof that nothing else moved: `D:/GnssProcessorSupport/gates/arming_A_1221/commit/scope_pair.txt`. No code changes, no loader default moves.

## 2026-12-21, night: each file is read from its own first epoch (open row, not built)

Found by reading the code after the union's start line gave 723 grid epochs under the floor on day 147. That count is right: the epochs
(08:39:30 to 14:40:30) are VOIM00MDG's alone, whose file of that day begins at 08:39:30, and all lie after the run's end. Record:
`D:/GnssProcessorSupport/gates/rerun_A_1221/PARAGRAPH_under_floor.md`; the count made again from the observation files of eight days: `out/under_floor.csv` there.

**What the code does.** With `processing.max_duration_s` set, each station's file is read from the file's own first epoch for the start offset, the run's
length and 60 s more (`network/driver/ApplicationNetworkSetup.cpp`, the parse window; the cut is in `rinex/RinexParser.cpp`). The run itself counts from the
schedule's first epoch.

**Open row.** A file that begins more than 60 s before the schedule's first epoch ends too early: the station is absent for the last part of the run,
by its lead less 60 s, although its file has the data.

- With `union` this needs one producer station other than the datum station, or the held-out consumer, whose file begins alone before all others: the first
  epoch that the datum station or two producer stations hold starts the schedule.
- With `datum_station` (the loader default, and the frozen and BeiDou lineages) a late start of the datum station's file is enough: every
  station whose file begins at the usual time is then cut short by that delay less 60 s.
- The station's epochs are missing, not wrong. A run without a length limit reads whole files and is not concerned.
- Neither case occurred on days 143 to 147 and 153 to 155 of 2026: no network file begins before 00:00:00, and the datum station's begins there.

**With a start offset the window is right.** The offset is part of the length read from each file, and the run skips the same offset from the schedule's first
epoch, so the files are read to 60 s past the run's end, under the same condition on a file's first epoch as without an offset.

**What would close it.** The window counted from one time for all files. It is not built; no order is given.

## 2026-12-22: the first runs of the stop's second form, and a rule for the clocks

Engine m1221r50c (`gnss_processor_m1221r50c_eq.exe`, 5d2307984133e08d). Forecasts frozen before each set of runs; everything is in `D:/GnssProcessorSupport/gates/netstop_next_1221/` (`FORECAST_first_runs.md`, `FORECAST_users_S2.md`,
`FORECAST_users_S1.md`, `read/`, `truth/`), the runs in `D:/GnssProcessorSupport/runs_ns/`. Beds S2 (simulator, GPS) and S1 (two systems), source stopped from 01:59:30 to 03:00:00.

| after the stop | S2: key off / walk alone / both keys | S1: the same |
|---|---|---|
| held links at 03:00:00 (wrong) | 169 (13) / 177 (0) / 245 (0) | 338 (54) / 356 (0) / 472 (0) |
| wrong held link-epochs to 06:30:30 | 13 / 0 / 0 of 147,000 | 2,791 / 0 / 0 of 265,312 |
| share held, 03:00 to 06:30 | 78.5 / 81.2 / 87.8 % | 78.0 / 82.8 / 88.5 % |
| station-epochs of the zenith delay above 4 sigmas | 11 / 0 / 0 | 251 / 0 / 0 |

- **Planted slips** (S2, one cycle inside the stop): a held link and a tree edge, each on L1 and on both bands, are named with statistics 677, 35.7, 712 and 31.8 against 13.8. The link alone is released; the edge is unseated at the next epoch with none of its 54 links lost;
  both are held again 15 minutes later one cycle off. No right link was released in any run.
- **Users.** 16 stations as replay users on each product, paired, by a rule written before the runs (12 of 16 on one side). Both keys against the key off, first hour: 14 of 16 better on S2 (median -188 mm; 197 against 383), 16 of 16 on S1 (-159 mm; 43 against 212). Second
  hour: 14 of 16 on S2 (-4 mm); 9 of 16 on S1, not shown. The built-in user alone read 639 against 423 mm in S2's first hour and 37 against 26 mm in S1's second: after a stop one user is one draw.
- **Not shown:** observed data; a stop after which few integers survive; one cycle on both bands on the 70 (S2) and 105 (S1) links counted as unproven.

**The remedy of card ZSS beside it** (the clocks held again at once, as three keys). With both keys or the walk alone nothing changes but the clocks. With the stop's keys off it does harm on S2 (3,106 wrong held link-epochs against 13) and is mixed on S1 (1,755 against 2,791, but
416 station-epochs above 4 sigmas against 251): the clocks are tied at once to a first solve that holds wrong integers.

**The rule** (`ringFixStopReleasedClock`, no key of its own). With the joint test armed, a satellite clock the stop alone made too old for the clock anchor is held again after its first in-band epoch, not after four, once the held integers of the stop were tested. A clock let go by its own
step, one of a satellite that was away longer than the anchor's bound besides the stop, and one that fails its first test wait as configured. Written and compiled for errors only; not built. What it should change, and the proposed runs on four observed days with the stop cut in, are in
`FORECAST_rule.md` of the same folder.

### Open rows from these runs

| row | what | where | state |
|---|---|---|---|
| S1 | **A satellite clock's age is stamped when the clock is folded, not when the epoch is kept.** When the first epoch back is folded and then skipped (the solve fails, so the guard that lets the old clocks go never runs), the next epoch takes the hour-old clock as 30 s old and folds it at the anchored variance | `src/core/network/solve/ClockAnchor.cpp:426` (the stamp), `:367` (the age read from it) | read in the code, seen in no run. A unit case shows it: `ClockAnchorStop.DISABLED_AClockFoldedInASkippedEpochKeepsItsAge` |
| S2 | **A satellite new to the network after the stop is marked as interrupted at every epoch until its first settled integer.** On S2 G12 for 39 epochs (03:00:00 to 03:19:00) and G25 for 68 (03:15:00 to 03:48:30), with every key alike | `src/core/products/NetworkProductEmitter.cpp:1187`; the armed rule `network.ring_fix.unsettled_steps` | **not a defect but the price of an armed rule:** the phase bias still moves, and the mark says so. A user re-floats the satellite's two phases at each mark, so for those 20 and 34 minutes it gives the user code only: one or two of 8 to 9 satellites on S2 |

## 2026-12-22, night: four observed days with the stop cut in; the test has a gap

2026 days 146, 147, 154, 155, GPS, 02:00:00 to 02:59:30 taken out of the file that sets the epochs (the user-side session's bed, card ZSS), engine m1221r50c, read against the same day uncut. No truth: a difference means that one of the two runs is wrong, and agreement does not prove an integer right.
Forecast `FORECAST_cut_days.md`, figures `cut/TABLE.txt`, runs `runs_ns/_rap_NSd<day>_{0,w,t}`.

| link-epochs at another integer than the uncut day, 03:00 to 06:00 | 146 | 147 | 154 | 155 | all |
|---|---|---|---|---|---|
| the stop's keys off | 65 | 917 | 767 | 5 | 1,754 |
| the walk alone | 0 | 264 | 0 | 0 | 264 |
| walk and test | 1 | 78 | 337 | 0 | 416 |
| the old key (every link released); with card ZSS's three keys | 1; 1 | 461; 147 | 581; 0 | 56; 56 | 1,099; 204 |

- Links kept at 03:00:00 unlike the uncut day: 20 of 492 with the keys off, 0 of 519 with the walk alone, 1 of 835 with both. Day 147's differences of both forms are one station, MAJU.
- The test named 12 links and 4 tree edges with statistics from 20.8 to 3.6 million. All had slipped, lost lock or hung on an arc that had, but SGOC G11 (day 154, 22.5), held again at the same integer by 03:15.
- **The forecast is broken** (bar 204 in all). At URUM on day 154 the tree edge G06 slipped by one L1 cycle, G11 and G13 slipped too. The test names one arc at a time and took the innocent G12 first, then G13 and G11; G19 and the edge were left, one L1 cycle apart, and the zenith delay, loose after
  the stop, took it up (1.82 m off at a stated 0.062 m). The wrong integer was held to 03:33:00, wrong decisions at URUM followed to 05:14:30.
- **Proposed:** at a station where the test names an arc, the accepted links counted as unproven are released with it. Written 2026-12-22 on `net/stop-test-station-2026-12-22`, not built. URUM's pattern rebuilt at the desk (`urum_pattern.py`) gives the wrong naming (G11, G12, G13; G19 left at a
  statistic of 7.9) and a power of 0.003 for G19, so the rule takes it. The run now writes each unproven arc with its power (RINGFIX `stop_unproven`).

The user side's reader started accumulators at the ring fix's first row, three minutes late, and named 205 right link-epochs on the simulator; `read_integers_exact.py` corrects it (its count for day 154 with the three keys falls from 70 to 0). The page for the author is `STOP_FORM_FOR_THE_AUTHOR.md` in the same folder.

## 2026-12-22: correction

The table of the four cut days above is read again on card [ESU2](ESU2-NETWORK-STOP-SECOND-FORM.md): 1,698 link-epochs with the stop's keys off, not 1,754; the bar is 203. No verdict changes.
