# LVU: the live user (the shared clock, the epoch close, RTCM)

**STATUS**

- **id:** LVU
- **topic:** realtime
- **status:** open
- **summary:** Pre-registered 2026-12-17 at the managing session's order ("Card for the live user: RTCM, the
  rehearsal's table, the epoch close"). The live user of a network-mode file (`network.closed_loop.live`, default off;
  the key, the shared module `app/ClosedLoopUser` and proofs 1 and 2 are in card RGW, entry of 2026-12-17) carried on:
  the plain rehearsal at speed 10 against its forecast; the epoch closed on the receiver's last block (67e0f3c); the
  RTCM input with the station's header from keys (b22e977, d0ba252, 0d4e32c; int 957b193); speed 1 for one hour on
  the RTCM stream (section 6); the events at speed 10 (section 8); the broadcast records on the wire (section 9).
  Open: the field producer's list as round 37 (sections 6 to 8, with the position stream of section 7), the
  satellites that rise after a warm seam (section 8), the live start latch of the group delays, a live a priori.
- **source:** the managing session's orders of 2026-12-17: the rehearsal (`LIVE_REHEARSAL_SPEC.md`), the epoch-close
  mend, the RTCM desk (`RTCM_LIVE_DESK.md`) and this card; gate folder `D:/GnssProcessorSupport/gates/live_rehearsal`.

**Outcome.** The live user gives the replay's results from a receiver's own formats. On COVL day 316, 03:00 to 06:00,
an RTCM stream written by RTKLIB's encoder from the receiver's 1 s file gives the RINEX replay's holds at every epoch
and its integers at 346 of 346 epochs (arc constants and reference satellite taken out), positions within 0.42 mm on
MSM7. The plain rehearsal (two processes on one clock, speed 10, six hours) met its forecast: no epoch missed, the
product and the filter equal to their unpaced runs. Closing an epoch on the receiver's last block cut a 1 s row's age
from 1.1 to 0.11 s of data. At speed 1 for one hour no epoch was missed, carried rows stayed under 0.5 s of wall
except while the CPU was saturated, and the filter sat 0.1 mm (median) from the replay. At speed 10, stalls of
3 and 10 minutes, a warm restart and a user joining five hours late changed no integer; a cold restart released
every hold for 30 minutes and more (section 8). Open: the field producer's list (round 37, with an NMEA position
stream, section 7), a live a priori. With the network's broadcast records on the wire (section 9) the 904 records
equal the navigation file's, and the live user on COVL's SBF file holds the RINEX replay's integers at every
compared satellite-epoch (20,109).

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. Scope

The live user ([card RGW](../user-ar/RGW-REGIONAL-PAIR-ON-THE-WIRE.md), entry "2026-12-17: the live user is the
replay's user"): the held-out station's user of a network-mode file reads its observations from a receiver stream and
its network records from the product file as the producer writes it; every other part is the replay's user, through
one module both drivers call. Card RGW holds the key, the module, proof 1 (the resolved configuration of both paths
equal key by key but the input) and proof 2 (COVL's SBF file against the RINEX replay). This card holds what followed:
the rehearsal on one clock, the epoch close and the RTCM input; then speed 1, the events and a live a priori as they
land. The 1 s cadence and its carry are card [U1S](../user-ar/U1S-USER-AT-ONE-SECOND-CADENCE-AND-CARRY.md)'s.

Keys (all default off; ledger rows UNVALIDATED or PARAM): `network.closed_loop.live`; the shared clock
`network.pace.speed`, `anchor_wall_unix_s`, `anchor_data_gps_s`, `stall_at_gps_s`, `stall_s` (a test key for
rehearsals, never for a field arm); `realtime.input_format` "rtcm" on the live user, with the station's header from
`network.closed_loop.station.antenna`, `radome`, `antenna_delta_hen`, `approx_position_ecef` and `receiver_type` when
the receiver has no observation file. The epoch close has no key: it is the live user's rule.

## 2. 2026-12-17: the plain rehearsal, forecast and measurement

**In one line:** two processes on one clock at speed 10 for six hours missed no epoch; the network wrote the same
product as its engine unpaced, and the user's filter equalled its unpaced replay at every epoch.

Forecast written and accepted before the run (`FORECAST_plain10.md`), result `REHEARSAL_plain10.md`, launcher and
checker `rehearse.py`, all in `D:/GnssProcessorSupport/gates/live_rehearsal`; run folder
`D:/GnssProcessorSupport/runs_reh/reh_plain10` (`net`, `user`, `replay`, `net_unpaced`, `rinex`). Producer: the
two-system Oregon network of day 316 at 4 threads (the arm of round 34a's stage x2,
`runs_r34/_rap_x2t4_n316_24/arm.json`, 45 stations), its product flushed and ended by `Z` at each epoch, from 00:00
(the 360 epochs before the window unpaced). User: COVL's SBF file read as it is written, the regional pair from the
wire, the 1 s rows carried, wait 60 s. Engine m1217r34c (sha256[:16] b6326c77ebdcae9e). Window 2444:356400 (03:00)
plus 6 h. Started 05:53:51, ended 06:35:54; network exit 0 (2,522 s), user exit 0 (2,252 s). The stop rule (more than
10 epochs behind for a minute inside the window) never fired; the watch read 0.2 to 1.1 epochs from the clock.

| quantity | forecast | measured |
|---|---|---|
| producer's lateness (written after the epoch) | median 2.3 s, largest 4.2 s of data | median 2.19 s, largest 3.88 s of data (751 paced epochs, every one waited for the clock) |
| network epochs behind the clock | 0 | 0 (largest 0.00 s) |
| age of a carried 1 s row | 1.0 to 1.1 s of data, 0.10 to 0.11 s of wall; bar 0.5 s | median 1.107 s of data (0.111 s wall), 99th 0.121 s wall, largest 0.384 s wall; 0 of 21,588 over the bar |
| age of an update row | median about 3.5 s, largest about 7 s of data | median 2.74 s, largest 5.81 s of data (0.27 and 0.58 s wall) |
| user epochs missed, withheld, late, out of order, outages, decided at the end | 0 | 0 of each; 720 network epochs run complete, wait at the decision median 1.0 s, largest 3.0 s |
| measure 1: paced product against an unpaced product | equal to the byte (data lines, less `Z`, `zend`) | equal against the same arm unpaced on the same engine (`net_unpaced`): 949,694 of 949,694 data lines, 1,110 epochs. Against x2t4 (engine m1216r34a): different from line 4 at the 13th digit |
| measure 2: the user against its unpaced replay | trace equal at every epoch; update positions equal; carried rows of the same anchor equal at about 97 % | `closed_loop_trace.csv` 720 of 720 rows equal; update positions 720 of 720 equal; carried rows of the same anchor 19,856 of 20,193 equal (98.3 %), positions 19,871; the others up to 16.0 mm apart |
| the user against the RINEX replay of the same product | the same holds and integers at every epoch; positions after the first hold median 0.22 mm, largest 3.0 mm | first hold 356850 in both; ar_gate equal at 720 of 720; num_fixed and n_held differ at 5 epochs (G26 at 369180 to 369270 and G16 at 374190 held by the replay only); every integer held by both equal with the reference satellite taken out (707 epochs); positions after the first hold median 0.20 to 0.44 mm by hour, largest 9.43 mm |
| the user's accuracy | first hold about 7.5 min; 3D median about 26 mm after the first hour | first hold 6.5 min after the start; 3D median 16.8 mm after the first hour, 95th percentile 34.1 mm; 706 of 720 epochs with holds |

The departures:

1. **Measure 1 against x2t4.** The paced product equals its own engine's unpaced product line for line, so the pace
   changes nothing the network writes. x2t4 was made by m1216r34a; the two engines' products differ from the first
   epoch at the 13th digit (`B,E04,C1C,-1.535619161224148` against `...225522`). The forecast's premise that round 34c's
   networks equal 34a's holds to the digits that matter here, not to the byte (section 5, item 3).
2. **The RINEX row.** The live user hands its reference satellites over 14 times in the six hours, the RINEX replay 4
   times: the live user's ephemerides are the receiver's as they arrive, the replay's navigation file holds each record
   from the start (proof 2, card RGW). At 369150 the live user hands GPS over from G29 to G18 (the replay at 375810);
   G26's wide-lane rounding restarts against the new reference and G26 is held four epochs later than in the replay.
   All 62 epochs with positions more than 1 mm apart after the first hold fall within 30 minutes after a handover that
   only one of the two runs makes; the largest, 9.43 mm, is 30 s after the live user's Galileo handover E10 to E12.
3. The update row's age is better than forecast: the product tail is read every 200 ms, not up to every 2 s.

Not proved by this run: speed 1 (a carried row's age at speed 1 was 1 s of wall by construction before the epoch
close of section 3); a stall, a restart and a late user; the RTCM input (section 4); a live a priori (the producer
runs on CODE's final orbits and clocks); the producer's inputs (station files read whole, every station present);
the transport (the product is a file on one disk, the receiver a file).

## 3. 2026-12-17: the epoch close (67e0f3c, engine m1217ec1)

**The defect:** the live user joined a receiver's blocks of one time into one epoch and handed it on only when a
block of a later time arrived. COVL's SBF file has Meas3Ranges every second, MeasEpoch every fifth second and no
EndOfMeas, so every 1 s epoch reached the user at least one second late.

**The mend** (`realtime/ObsEpochAssembly`): an epoch closes on the receiver's last block, known in one of three ways:
the end-of-epoch block (SBF EndOfMeas, 5922) when the receiver sends one (from then on it alone closes an epoch); else
the block kind that ended three epochs and was never followed by a block of the same time (Meas3Ranges, 4109, on
COVL); else a block of a later time or a time-out of 0.3 s on the input's clock (the shared clock's data time when
paced, the wall on a live stream, none on an unpaced file). A lost block costs one late epoch, not a stuck one. A
block of an epoch already closed is dropped and counted, and its kind no longer closes an epoch. A run-end line counts
the epochs by the way they closed and asks for EndOfMeas when the receiver sent none. Tests: suite `ObsEpochClose`.

**Results** (`D:/GnssProcessorSupport/gates/live_rehearsal/epoch_close/READINGS.md`; plain Debug suite of 67e0f3c:
6,525 cases in 929 suites, 6,419 passed, 106 skipped, 0 failed):

- **Unpaced, unchanged.** The rehearsal's user on COVL's SBF file, 03:00 to 06:00, on m1217ec1 against m1217r34c:
  `closed_loop_trace.csv`, `closed_loop_carry.csv` and `closed_loop_sat_trace.csv` equal byte for byte. 20,264 epochs
  closed on Meas3Ranges, 3 by a block of a later time (before the kind is learnt), 0 by the time-out. The last epoch
  closes on its own last block, so the reader stops one block earlier (24,322 blocks against 24,323).
- **Paced at speed 10, one hour of data, old and new engines side by side on one clock** (120 update epochs, 356070 to
  359640, `start_offset_hours` 0):

| age of a row, data seconds | old: median | p95 | largest | new: median | p95 | largest |
|---|---|---|---|---|---|---|
| carried 1 s rows | 1.109 | 1.181 | 6.769 | 0.110 | 0.183 | 16.887 |
| update rows | 1.225 | 1.313 | 7.735 | 0.231 | 0.328 | 17.852 |

  After the first 30 s: old carried rows all over 0.5 s (3,441 of 3,441, largest 1.430 s), new 0 of 3,451 over 0.5 s
  (largest 0.431 s; update rows largest 0.461 s). The largest ages of both are the window's first epoch (the filter's
  start) and the carried rows queued behind it; on the new engine that first epoch took 1.79 s of wall against 0.77 s
  on the old one, in the same second on the same machine. A start transient, not repeated in the hour.

## 4. 2026-12-17: RTCM on the live path (b22e977, d0ba252, 0d4e32c; int 957b193; engine m1217rt2)

**What is built** (b22e977; the desk study `RTCM_LIVE_DESK.md`):

- `realtime.input_format` "rtcm" beside "sbf" on the live user, on the SBF user's epoch-close rule: the MSM with the
  multiple-message bit clear is the end-of-epoch mark, also when its system is not used. A block of an epoch the mark
  closed means the receiver marks something else: the marks are ignored from then on (counted) and epochs close on the
  learnt message type, else on the next time. MSM6 is refused aloud (one error line, a run-end count).
- **Loss of lock from the lock times** (`LockTimeTracker::updateTimed`): RTKLIB's two cases (the lock time decreased;
  zero twice) and one more, a lock time shorter than the time since the signal's previous epoch (lost and regained in
  a gap). Always on in the live user, counted by rule at the run end; the older paths are unchanged.
- The stream's week is taken from the network's first record (`seedTimeAnchor`), not from the host clock.
- RTCM 1045 (Galileo F/NAV) decoded; the Galileo data source marked as RINEX writes it (F/NAV 258, I/NAV 517).
- **The station's header without a RINEX file:** `network.closed_loop.station.antenna`, `radome`,
  `antenna_delta_hen`, `approx_position_ecef`, `receiver_type`, read only by the live user with `rinex_path` empty and
  refused beside a `rinex_path`. An antenna the ANTEX file does not hold stops the start; a wrong a priori does not.
  RTCM 1033 and 1005 / 1006 are compared with the header and a difference is logged at its first sight, never applied.
- The shared clock paces an RTCM file: an MSM at its epoch, a navigation message at the time of the message before it.
- d0ba252: a test asserted that 1045 has no decoder; it now decodes one. 0d4e32c: the loader kept a live user without
  `rinex_path` disabled ("consumer station is incomplete"); it now takes the header keys in its place on the live path
  only. Plain Debug suite of 0d4e32c: 6,536 cases in 930 suites, 6,430 passed, 106 skipped, 0 failed.

**The streams** (`D:/GnssProcessorSupport/gates/live_rehearsal/rtcm_live/conv`): RTKLIB 2.4.2 p13's encoder
(`rtcm3e.c`, a copy with `MAXPRNGAL` 36, else E31 and above are dropped) writes COVL's 1 s RINEX file of day 316
(sbf2rin 13.2.0, 00:00 to 06:05, 20,567 epochs) as MSM7 or MSM5 with 1006 and 1033 every 60 s. C0: the IGS
navigation file, every record at the start; C1: the receiver's own navigation, each record at its transmission time.
RTKLIB's own decoder reads every observable back (0 missing on either side); the differences are the MSM steps (code
0.161 mm rms on MSM7, 5.16 mm on MSM5; phase 0.040 and 0.161 mm). The encoder takes a whole number of cycles off each
arc's phase (230 arcs, listed), so an RTCM user's integers are compared with that number taken out.

**The user against the replay** (window 03:00 to 06:00, the product of `runs_r33/_rap_B47x_n316_24`; fc: the
rehearsal's user, p1: the 1 s user without the pair; r: the RINEX replay, l: the SBF live user; record
`rtcm_live/RTCM_RESULTS.md`):

| arm against | holds by epoch (num_fixed, n_held, ar_gate) | first hold | integers equal (arc constants out) | 3D after the first hold: median / largest / epochs over 1 mm |
|---|---|---|---|---|
| fc C0 MSM7 vs r | 0 / 0 / 0 differ of 360 | 356850 both | 346 of 346 | 0.10 / 0.42 mm / 0 |
| fc C0 MSM7 vs l | 0 / 0 / 0 | 356850 both | 346 of 346 | 0.25 / 2.86 mm / 3 |
| fc C0 MSM5 vs r | 0 / 0 / 0 | 356850 both | 346 of 346 | 0.41 / 1.40 mm / 18 |
| fc C1 MSM7 vs l | 0 / 0 / 0 | 356850 both | 346 of 346 | 0.22 / 0.74 mm / 0 |
| fc C1 MSM7 vs r | 0 / 0 / 0 | 356850 both | 346 of 346 | 0.14 / 2.65 mm / 3 |
| p1 C0 MSM7 vs r | 0 / 0 / 0 | 357090 both | 338 of 338 | 0.20 / 1.01 mm / 2 |
| reference: fc l vs r | 0 / 0 / 0 | 356850 both | 346 of 346 (raw) | 0.22 / 3.01 mm / 3 |

C0 sides with the RINEX replay (the same navigation file), C1 with the SBF live user (the receiver's navigation).
Without the arc constants taken out no epoch has equal integers (the sign check). The RINEX and SBF users are
unchanged by the branch (16 trace files equal to m1217r34c's runs byte for byte). CPU of one fc arm: RTCM 31.8 s user,
SBF 44.4 s, RINEX 42.2 s. Station messages: 339 RTCM 1033 and 339 RTCM 1006 read, none differing from the keys.

**Loss of lock.** On every C0 MSM7 arm: 1,379,116 lock times read, the bit set 476 times: 81 decreased, 164 zero twice
(together RTKLIB's own decoder count, 245), 231 shorter than the interval. The MSM lock indicator is the lower end of
a doubling range, so the third rule also fires on a signal locked longer than the interval; the managing session kept
the rule (it errs on the safe side) and asked how often it cuts an arc older than 10 s
(`rtcm_live/LOCK_C1.md`, `conv/lock_census.py`, whose totals equal the engine's line): on C1 MSM7, never (0 of 231
over six hours, 0 of 54 in the window); every flag falls on an arc's second second, one after each arc start. On MSM5,
5 in six hours (1 in the window), each after a gap of 19 to 26 minutes with the 4-bit indicator at its top value
(8.7 min). Per system in the window, the stream's arc starts are GPS 38 and Galileo 16 against the receiver's own
loss-of-lock bits (sbf2rin of the SBF file) GPS 40 and Galileo 16; Galileo equal signal by signal, GPS L1C 13 against
9 and L2W 12 against 18. The filter sees the same in every arm: 1 satellite-epoch reset on a taken signal, 0 carry
exits on loss of lock.

**Paced at speed 10, one hour** (`_rap_lv_rt3_pace_c0m7`, as the SBF reading of section 3): carried 1 s rows median
0.101 s of data, p95 0.173 s, after the first 30 s largest 0.296 s (0 of 3,447 over 0.5 s); update rows median
0.228 s; 3,601 of 3,601 epochs closed on their end mark, 0 by the time-out, 0 dropped.

## 5. Open

1. **Speed 1, one hour**, on an engine of int: the RTCM stream C1 MSM7 as the user's input, the two-system Oregon
   network beside it. Bars: carried rows under 0.5 s of wall, no missed epoch, the filter's trace equal to the replay.
2. **The events at speed 10**: the producer stalled 3 and 10 minutes, the producer restarted, a user started two hours
   late; after the queue's long skip (`user/queue-long-skip-2026-12-17`) is on int.
3. **The 13th digit** of measure 1: x2t4's product (m1216r34a) against the rehearsal's (m1217r34c). Ten epochs of each
   arm on both engines decide between an arm key (`emit_epoch_end`, `product_flush_per_epoch`, the duration), the
   engines and the threaded algebra (queued).
4. **Reference satellite handovers**: 14 in the live user against 4 in the replay over six hours (later list).
5. **A live a priori**: the producer here runs on CODE's final orbits and clocks; on broadcast clocks the same day's
   first hold moves from 8.5 to 46 min (`gates/live_apriori_2026-12-17`). Not tested by a rehearsal.
6. **The transport**: TCP and NTRIP inputs are coded but not run in a rehearsal; the product is a file on one disk.
7. **GPS loss-of-lock counts** on L1C and L2W differ from the receiver's (section 4); not traced.
8. **The start transient** of the epoch-close engine (1.79 s of wall for the window's first epoch against 0.77 s, one
   pair); not measured on an idle machine.

## 6. 2026-12-17: speed 1, the 13th digit, the warm restart, and the field producer's list

**Speed 1 for one hour, the RTCM user** (item 1 of section 5; `runs_reh/reh_speed1_rtcm`, engine m1217rt2, 08:55 to
10:03, queued with needs 2 beside other tickets; page `gates/live_rehearsal/REHEARSAL_speed1_rtcm.md`).

| bar | result |
|---|---|
| carried rows under 0.5 s of wall | 3,571 rows: median 0.011 s, 99th percentile 0.124 s, largest 1.056 s; 8 over 0.5 s, all between 09:13:34 and 09:19:34 at 100 % CPU (two other tickets ran: users and a Debug suite); at 50 to 90 % CPU the largest is 0.140 s, under 50 % 0.094 s |
| no missed epoch | 120 of 120 user epochs complete, 0 missed, 0 withheld; the producer waited for the clock at all 123 epochs (written after its epoch by median 0.22 s, largest 1.66 s) and its wire equals the unpaced control (413,167 data lines) |
| the filter's trace equal to the replay | not met: 3 of 120 rows equal; the same satellites and the same fixed count at every epoch, positions apart by median 0.10 mm, 90th percentile 0.22 mm, largest 2.49 mm |

The managing session's ruling: no run alone, since the bar holds under 90 % CPU and the misses are the saturated
minutes. The field rule that follows: **the field machine runs no other load, and the live user's line at its start
states the CPU share.** The trace: the RTCM user at speed 10 over the same hour separates the ephemeris from the speed
(queued after the events). If the difference is the ephemeris a receiver already holds when the live user decides,
the live user is right to use it, and this bar becomes **equal integers and 1 mm at the 90th percentile**.

**The 13th digit** (item 3 of section 5; desk `gates/live_rehearsal/DESK_first_epoch_future.md`). The one choice at
the first epoch that depends on how many hours follow is the group-delay latch (`sat_gf_datum` `broadcast_tgd`): each
satellite's value is the low median of its healthy broadcast records whose clock epoch lies in the run's window (the
start plus `max_duration`). At the first epoch, x2t4 with a 24 h window against the same arm with the rehearsal's 9.25 h
window (engine m1217r34c): four Galileo satellites differ (E06, E21, E23, E28), 16 of 63 code-bias keys and 16 of 54 phase-bias keys by more than
1 mm, largest 0.376 m, code and phase by the same constant; every other key agrees to the 13th to 16th digit (clocks
within 1 µm). Ordered, after the events: a latch from the records already transmitted when the producer starts, a
satellite seen later latched at its first sighting, held for the producer's life and carried in the snapshot, under a
key whose default stays the window. It belongs to the live posture, beside `network.clock_temporal_anchor` false.
Proof: the reference network on both latches, the products differing in code and phase bias by one constant per
satellite and in nothing else, and a user's positions and integers (the products' frame) equal.

**The warm restart** (forecast `gates/live_rehearsal/FORECAST_warm_restart.md`, smoke `runs_reh/smoke_warm1`). No key
of x2t4 refuses a resume. The product file is truncated at a restart, cold or warm, and the user's tail reopens it.
The smoke (m1217r34c: 10 epochs, then a resume from a snapshot 30 s old with `state_snapshot_require` true) was
admitted. The phase-bias seam mark is a test: a constellation is marked when more than 10 % of its phase biases jump
past the threshold at the first emit; it marked GPS (7 of 22). Against the uninterrupted run over the four resumed
epochs: clocks between satellites apart by median 0.3 to 9 mm, phase biases by median 9 to 26 mm (largest 0.43 m), in
a network ten epochs old. The 03:10 event of the rehearsal decides for a converged network. Ruling: the events run
with the seam mark, and with require true on the resume (a refused resume fails loudly).

**Open, the field producer**, in the managing session's order of need; no code for any of them before the
warm-restart event has been seen:

1. **A state snapshot at every epoch, as part of the live posture.** x2t4 writes none (`network.state_snapshot_path`
   unset). Needed: the path, `state_snapshot_interval_s` 30 with one file replaced by an atomic rename, and the
   capture keys of `scripts/event_leg.py write-seed`. The coupling capture, which the resume needs under
   `carry_conditional_coupling` and `carry_coupling_gauge_project`, makes the file about 37 times larger (about
   10 MB at 63 stations).
2. **A mark on the wire that a new producer run began, checked by the live user while it runs**, not only at its
   start: the generation id (`network.emit_generation_id`, off in x2t4), or the S line compared at every
   re-broadcast. Today the live user checks the contract once (`runClosedLoopLive`); a new S line after a restart is
   parsed and not checked.
3. **The receiver code-bias linearization restore** (`resume_rxcb_lin_restore`) is refused under
   `network.rx_code_bias_datum` (on): every station's point is seeded again at its first epoch after a resume (RS-9:
   withheld share 26 % at the seam against 10 % with the restore).
4. **What the snapshot does not carry** (`docs/onboarding/warm_start.md`): the wide-lane detector's arc statistics,
   the IF triple-difference chains, the per-station covariance block and its column order, the receiver phase-bias
   carry, the phase colour, the admission records, the arc ledger, the run counters and the near-null monitor.
5. **The group-delay latch crosses a restart only in the chain-memory section** (lines GW and GD, with
   `resume_chain_restore`); without it, a resumed or cold producer latches over its own window, and Galileo code and
   phase biases can step at the edge. The latch ordered above holds it for the producer's life and carries it in the
   snapshot; the cold-restart event shows which satellites step.

The forecast's four design points for a producer that restarts without a snapshot stay on the forecast page.

## 7. 2026-12-17: a position stream for the field (an item of the field producer's list)

The managing session's order of 2026-12-17, read from the stalls at speed 10 (`EVENTS10_RESULTS.md` of the gate
folder). The live user's only position output, second by second, is a log file, `logs/closed_loop_carry.csv`: one
row a second with the source (`update`, `carry` or `outage`), the update the position is carried from
(`anchor_tow`), its age (`span_s`), the position in ECEF and its 3D accuracies. A person in the field, a controller or
a comparison receiver needs a position stream. The list of section 6 takes it after its two items of the restart (1
and 2) and before its items 3 to 5:

**A position stream: NMEA GGA and GST once a second, on a TCP port or to a file.**

- GGA quality 4 for an update, or for a carried second whose update holds integers; 5 without held integers. No
  sentence when there is no position (an outage, or a second the carry refuses).
- The age of the differential data in GGA is `span_s`: the seconds since the update the position is carried from,
  which is the network's silence as the user sees it.
- GST from the stated accuracies. The update rows of the trace give them by axis (`sig_e_m`, `sig_n_m`, `sig_u_m` of
  `closed_loop_trace.csv`); the carried rows print 3D values only (`sig_anchor_3d_m`, `sig_carry_3d_m`, `sig_3d_m`),
  so GST needs the carried covariance by axis.
- In the code (int a4b3a41): `realtime.output_type` documents the values `console`, `file` and `nmea`
  (`include/config/GnssConfigTypes.hpp`); the loader reads it and the real-time configuration line prints it, and
  no code writes NMEA. The `nmea_gga` key of the NTRIP input is the sentence sent to a caster, not an output.

No code for it before it is ordered.

## 8. 2026-12-17: the events at speed 10, and the next reading

Engine m1217r35 (774e83fabf8716b5, Release of 55979b2). Each event its own run of 40 minutes of data (03:00 to
03:40 of day 316; the late join 05:00 to 05:40): the producer x2t4 from 00:00, paced at speed 10 from the window's
start, the user COVL from the roof's 1 s SBF file with a wait of 60 s. Each graded against its own replay and an
unpaced control. Forecast: `gates/live_rehearsal/FORECAST_events10.md`; results, with the second-by-second view of
the person in the field: `gates/live_rehearsal/EVENTS10_RESULTS.md`, sections 1 to 5.

| event | producer | user against its replay | what the person in the field sees |
|---|---|---|---|
| stall of 3 min at 03:12 | product equal to its unpaced control | 5 network epochs came after the wait and were skipped; integers 0 of 558 different; updates after the stall 0.32 mm median, 3.42 mm largest | the position carried for 120 s, then 101 s without one; the first position back is already fixed |
| stall of 10 min at 03:12 | product equal to its control | 19 network epochs skipped; integers 0 of 432 different, 9 held before and after; updates after 3.12 mm median, 5.80 mm largest | carried for 120 s (stated 2.49 to 2.76 cm, actual 2.00 to 4.13 cm), then 540 s without a position; the first position back is already fixed |
| cold restart at 03:10 | one reopen of the product; the start latch moves no GPS or Galileo satellite (QZSS J08 +0.14 m, not on the product) | every hold released, none again to 03:40:59; 0 wrong integers | float positions 11 to 85 cm by minute, stated 1.24 to 1.49 m: 30 minutes and more without a fix |
| warm restart at 03:10 | resumed from the 03:09:30 snapshot; the seam mark tested 22 keys and marked none | 9 held before, at and after the resume; integers 0 of 594 different; updates after 0.51 mm median, 15.6 mm largest | nothing: the fixed position every second, one carry of up to 79 s |
| a user joining at 05:00 | 600 records before the join | the same 80 update epochs; integers 0 of 714 different; positions 0.28 mm largest | the first hold at 05:06:00, as a user started with the network would have it from that moment |

The cold restart against the warm restart decides the field producer (the managing session, 2026-12-17): it writes a
snapshot at every epoch and resumes from it. The list of section 6 is ordered as round 37: (1) the live posture as
one file, (2) a supervisor that restarts the producer without a person, (3) the new-run mark on the wire, checked by
the live user while it runs (designs of 1 and 3: `gates/live_rehearsal/ROUND37_DESIGN.md`). Measured for item 1 on
the warm event's producer (45 stations): one snapshot is 3.5 MB and costs 111 ms of wall per epoch (median over 359
unpaced epochs); it is written after the epoch's product records and their flush, so it delays the next epoch, never
the one the user reads.

**The next reading (named, not solved).** After the warm seam, the satellites that rise later (E16 from 03:15; E12 and
G21 from 03:25; G29 from 03:37) start up to 25 cm apart from the uninterrupted product in phase bias and come within
6 cm in 15 minutes; G21's C1W code bias stays 63 mm apart to the end. The keys present at the seam drift apart only
slowly (phase biases between satellites 0.5 to 2.6 mm median over the half hour). The risers bring the user's
largest step (15.6 mm at 03:24 to 03:26). Candidates: what the snapshot does not carry (section 6, item 4), or the
fault of the risers of the GPS + Galileo port, a level given at birth by one or two low links (the managing
session's reading).

## 9. 2026-12-17: the broadcast records on the wire, arms R and W (engine m1217r38)

Arms R and W of `gates/one_second_2026-12-16/LIVE_BRDC_CLOCK_USER.md` section 4, on engine m1217r38 (sha256[:16]
87564a655352a89a, round 38 at 4f2a8c1). The network: a copy of `runs_lap/_rap_LAm_n316_24` (day 316, precise orbit,
broadcast clock a priori, 24 h) with only the product path and `network.emit_brdc_records` changed,
`runs_brw/_rap_brw_LAm_rec_n316_24`, exit 0 in 946 s. The users: the seven COVL starts of day 316 (03:00 to 21:00,
3 h each), copies of `runs_qs10/_rap_qs_sp_316_<hh>` on that product. R is the replay of the RINEX file with the
navigation file's records. W is the live user (`network.closed_loop.live`, unpaced) reading COVL's SBF file, with its
records from the wire. Every run exit 0. Grade: `qs_brw_grade2.py`, output `out/qs_brw_grade2.txt` (same folder).

| measure | result |
|---|---|
| the product, key on against key off (A lines, A legend and `brdcrec=1` taken out) | 400,259 lines, 0 differ |
| the A records against the navigation file, matched by satellite, toe, IODE and data source | 904 of 904 equal in all 21 orbit and clock values (733 Galileo, 171 GPS) |
| the replay's own check at its run end | 244 to 904 records by start, 0 differ, 0 missing at every start |
| the records W took | 244 to 903 from the wire by start; 1,349 to 4,085 of the receiver's own ignored |
| W against R: integers without the reference satellite | 0 of 20,109 satellite-epochs different |
| W against R: satellites in the solution | equal at all 2,519 common update epochs |
| W against R: holds | equal at the end of every start. At starts 12, 18 and 21 R holds one satellite up to about 5 minutes before W does: `num_fixed` differs at 27 epochs, `n_held` at 29 |
| W against R: positions at the updates | at the epochs both fixed, median 0.32 to 0.81 mm by start, largest 4.48 mm; 27 epochs over 1 cm, all float epochs of a start's first 4 minutes (stated 3D sigma 0.54 to 1.94 m), largest 42.3 mm |

The bar of the page (W byte-equal to R) was the wrong form: W differs from R in its observations (the SBF file
against the RINEX file) and in how it joins (live), not only in where its records come from. Its trace rows come in
the SBF file's satellite order, so no file is byte-equal. The table uses the measures of section 8 instead.

Reading: the wire carries the navigation file's records exactly, and a live user on them holds the replay's integers.
Not attributed: the hold timing at three of seven starts, either to the SBF input or to the records' arrival. Arm S
(the receiver's own records, after the pause) separates the two.
