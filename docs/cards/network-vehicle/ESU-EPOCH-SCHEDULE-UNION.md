# ESU: the network's epoch schedule: the union of the producer stations' epochs, not the clock datum station's

**STATUS**

- **id:** ESU
- **topic:** network-vehicle
- **status:** open
- **summary:** The file source schedules the network's epochs from the clock datum station's file alone: an epoch
  that station lacks is never processed, whatever the other stations hold. On 2026 day 153 (`_rap_E24_k2_n153_24`)
  that removed 370 of 2,880 epochs in five network-wide gaps, while 70 of the day's 72 station files had data.
  The key `network.epoch_schedule` (`datum_station`, the default and today's schedule; `union`) schedules the grid
  epochs the producer stations hold. Built default off (round 47); the proofs follow the integration build.
- **dates:** 2026-12-18 (the desk page, the build, the plain suite, this card).
- **knobs / posture:** new, default off: `network.epoch_schedule` (ledger UNVALIDATED),
  `network.epoch_schedule_min_stations` (default 2, ledger PARAM). Armed in no reference file.
- **code:** branch `net/epoch-schedule-2026-12-18` at 00c11dc (from int 38b8336), merged into the integration round
  `round/r47-2026-12-18` (31a55b9). `rinex/MultiRinexSync` (the union path, `SyncSchedule`, `SyncScheduleReport`),
  `network/driver/EpochSchedule` (the run-start line, the observer, the counters, the run-end report), the loader in
  `config/GnssConfigLoadNetwork.cpp`, the wiring in `network/driver/ApplicationNetworkSetup.cpp` and
  `network/diag/RunTraces.cpp`.
- **run dirs (read only):** `D:/GnssProcessorSupport/runs_r44/_rap_E24_k2_n153_24` (the defect);
  `D:/GnssProcessorSupport/runs_dso` (the pre-check on m1218r44c); the proofs' folders are named in their results.
- **source:** the managing session's order after `D:/GnssProcessorSupport/gates/station_verdict_r44/RULE_V_DESK.md`
  section 7.1; the desk page `D:/GnssProcessorSupport/gates/epoch_schedule_2026-12-18/EPOCH_SCHEDULE.md` (sections
  1 to 7) and its folder (scripts, tables, the build record `build/README.md`); the managing session's rulings of
  2026-12-18 (the build, the three deviations accepted, this card).

**Outcome.** Open, built default off, not yet proven. The network's epochs come from the clock datum station's file,
so a gap in that file is a gap of the whole network: on 2026 day 153 five gaps of MBAR00UGA removed 3.1 hours, and
at each end every station resumed every arc at once. The union schedule adds the grid epochs the producer stations
hold and builds every epoch the datum station has exactly as today. No six-hour bed of record reaches a gap.
Proofs: four networks key on against off, two absences.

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
