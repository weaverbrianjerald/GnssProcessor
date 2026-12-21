# SPC2: the earthquake response, round 46b: arcs born since the event, route C's form, the shield's hour, the data moved (continuation of card SPC)

**STATUS**

- **id:** SPC2
- **topic:** network-vehicle
- **status:** open
- **summary:** Continuation of card [SPC](SPC-STATION-POSITION-CONSTRAINT.md) at the 60 KB bar, from round 46b. At an
  opening by route B, or by route C in the `since_event` form, a station's arcs born since the event's epoch are born
  again and its holds decided since then released (cause `opening`), older arcs keeping their integers. Route C's form
  is a key (`restart`, the round 46 behaviour, or `since_event`). The shield lasts one hour from the opening's start,
  and an out edge on an opened station closes the opening (cause `verdict`). The proofs move the data
  (`antenna_move`), as an earthquake does. Default off, no reference file armed.
- **dates in the text:** 2026-12-21 (the build, its checks and the proofs with the data moved; the desk reading of the
  slip test's step)
- **knobs / posture:** new, default off: `network.station_open_route_c_form` (`restart` default, or `since_event`). The
  keys of round 46 (card SPC section 17) unchanged, `network.station_open_response` default off. No reference file armed
  (arming is the author's).
- **code:** branch `net/earthquake-response-46b-2026-12-18`, worktree `D:/GnssProcessorSupport/worktrees/eq_46b`:
  e9bdd74 (the code), fd26df2 (round 47's tip 2e652f1 merged), e4e123a (one test bench corrected), d571785
  (`int/2026-12-01` at 28a1a7f merged, no file changes). Engine `gnss_processor_m1221r46b.exe` (e4e123a, sha256[:16]
  03cb207d0c4adc02).
- **run dirs:** `D:/GnssProcessorSupport/runs_rq/` (`_rap_RQ_{Ma,M35r,M35s,M25r,M25s,MLr,MLs,Ba,Bcf,Bdv,Be7on,Be8on,
  Bcon,Bdron,TMa}_*_6` and the users `_rap_RQG{S,L}_Ma_*`), the null of the desk reading read on
  `D:/GnssProcessorSupport/runs_rr17/_rap_{GE9,BA9}_*_6`.
- **source:** the design `D:/GnssProcessorSupport/gates/earthquake_r46/DESIGN_r46b.md` (sections 1 to 6.5, forecasts
  before any run); the readers `r46b_make.py`, `r46b_read.py`, `r46b_pairs.py` beside it; the desk reading
  `.../earthquake_r46/desk_move/` (`FORECAST.md`, `DESK_READING.md`, `td_fit.py`).

**Outcome.** Open. Round 46b is built and proven default off (section 3). With the data moved, the full earthquake opens
18 of 19 stations, 16 inside the bar, but the largest mover (S48, 50 cm) is never opened and the network holds 4,500
wrong link-epochs: the IF-TD slip test restarts its arcs at the move before any route reads it. Route C's form chosen:
`since_event`. Day 146's LEIJ, missed in round 46, is inside the bar with 0 integers different. A desk fit of the slip
test's steps reads every move at its epoch (section 4). The ruled fourth route is next week's.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. What round 46b builds

- **Born since the event.** An arc whose carried entry has `max(birth_s, relevel_s)` at or after the event's epoch. At
  an opening by route B, or by route C in the `since_event` form, those arcs are born again at the opening's first
  epoch through PASS A's free-epoch latch (cause `station_open`), and every hold at the station with `decided_s` at or
  after the event's epoch is released by the ring fix with the new cause `opening` (its float reopened by the ring
  fix's own path, its value kept). Arcs and holds older than the event keep their integers. Route A acts inside its
  own epoch and changes nothing here.
- **The event's epoch.** Route A: its epoch. Route B: route A's epoch. Route C: the epoch after the last regular sweep
  that read the station under the bar, at most 300 s back (`screen_under_s` on the position record).
- **Route C's form.** `network.station_open_route_c_form`: `restart` restarts every arc of the group's members past
  the horizontal floor (round 46), `since_event` takes the rule above. A station opened under the floor always takes
  the rule above.
- **The shield** withholds the verdict's out edges from one second before the opening's start to 3,600 s after it,
  whatever the opening's state. An out edge on a station whose opening stands closes the opening about the offsets
  carried then (cause `verdict`, or `plant`).
- **Unchanged:** route A, the guards, the two-hour limit, the rejoin test, every output with the response off.

## 2. The engine and its checks

The response's cases (filter of 17 suite families, 793 cases) on e4e123a: 791 passed, 2 skipped, 0 failed. One case
first failed because its bench gave the third station no carried position, so the frame floor let one station open
where the case expected two. The bench was corrected (e4e123a), not the code. `nom_epoch_lint.py` PASS,
`nom_n4_verify.py --whole` PASS, `gen_config_dump.py --check` current, `docs_record.py verify` PASS. The whole Debug
suite is round 49's (46b with round 48, one suite). With every key off, m1221r46b equals m1218r47 on the 44 runs of
`runs_r47eq` and on 3 networks compared strictly: 0 differ (the integration session's
`D:/GnssProcessorSupport/gates/merge_1221r46b/check.log`).

## 3. Results, 2026-12-21: the proofs with the data moved (the lean set)

By the managing session's ruling of 2026-12-21 every simulator proof moves the data (`antenna_move`, a `station_step` of
d being an `antenna_move` of -d), and round 46's "0 wrong, 19 of 19" (card SPC section 17) is the data-still case. The
set was cut to 59 runs by its order of that day (design section 6.5), and TMa (section 4) makes 60: 16 networks and 44
users, every one exit 0, on
m1221r46b. Record: `D:/GnssProcessorSupport/gates/earthquake_r46/GRADE_r46b.md`. Bar: 1 cm across and 2 cm up at the
end of the run. Integers by the simulator's truth audit (held link-epochs) and, on day 146, free of frames against the
day without the move (D146r).

**The full earthquake, data moved (Ma, verdict off).** Opened 18: route A 3 (S56, S43, S27), route B 15, no still
station. Not opened: S48 (50 cm) and S24 (2.0 cm). Within the bar 16 of 18 (S40 +2.74 and S53 -2.71 cm up). Wrong held
link-epochs 4,500 (41 decisions): S48 2,132, opened stations 1,886, seven still stations 482. Users inside the moved region
2.99 cm settled (median of 11, round 46 data still 2.22), outside 1.67, users' integers 0 wrong of 88,473. The cause, at
the move's epoch: the IF-TD slip test flags 27 pairs, all at the 7 largest movers, and restarts 31 arcs with their
reference resets (S48 9 of 9, S40 6 of 11, S53 7 of 12, S35 4, S56 2, S27 2, S43 1) and the ring fix releases their holds
(S48 10). The routes read a station after that. Stations with a restart end with an up error of median 1.91 cm (7),
without one 0.57 cm (13). S48's congruence statistic at the move is 4.05, then under 2 for an hour.

**Route C's form, chosen `since_event`** by the rule fixed before the runs (fewer wrong integers, then more opened within
the bar, then fewer closed by the limit), on M35 and M25 (0.35 and 0.25 of the size) and ML (full size, routes A and B
held off by a bar of 1e6), the verdict on:

| | restart | since_event |
|---|---|---|
| wrong held link-epochs (M35, M25, ML) | 0, 0, 143 | 0, 0, 135 |
| the wrong ones' stations | S48 and S53 in ML, never opened by route C | the same |
| opened within the bar, of 6, 6, 12 | 0, 2, 0 | 0, 4, 0 |
| closed by the 2-hour limit | 0, 2, 1 | 2, 1, 3 |
| opened stations taken out by the verdict after the shield and adopted | 6, 4, 11 | 0, 0, 0 |

In `restart` rule K names nearly every opened station (its restarted arcs refuse to fix) and its proof adopts a
coordinate 0.7 to 1.7 cm across off. In `since_event` rule K names none. Neither form brings ML's opened stations inside
the bar (0.96 to 1.77 cm across): route C opens a minute after the move, after the floats took part of it.

**The shield's hour.** `restart`: 43 outs withheld at 23 stations (rule K, from 02:31:00), 0 right, 21 only delayed
(taken out at 03:11:00 to 03:41:00), 2 not right. `since_event`: none withheld. Day 146: one out withheld at LEIJ, right
(LEIJ ends inside the bar).

**Day 146 with the planted move (Bdv).** All eight opened (round 46 missed LEIJ: 15.7 cm, 774 wrong), all eight within
the bar, LEIJ 0.26 cm across and 0.77 cm up. Held integers against D146r: 0 differ at every hour, GPS and Galileo. LEIJ:
9 pairs flagged at the move, route B, 20 arcs born since the event born again, 16 older kept, 0 holds released.

**The comparison row and the users.** B35s (the 0.35 earthquake with the held coordinate moved and the data still,
`since_event`): 0 wrong, 0 of 6 within the bar, 3 closed by the limit, as M35s with the data moved (at 0.35 the slip
test flags 3 pairs, all at S48). Users on M35s (`since_event`): inside 3.08 cm settled (round 46's `restart` with the
data still 3.21, nothing opened 5.40), outside 1.64, integers 0 wrong of 93,109.

**Silence.** Be7on, Be8on, Bcon and Bdron (one station jumping at a station and at the chain's root, the quiet control,
day 146 without the move) against round 46's runs of the same cases with the response off, and Bcf (the planted false
three) against round 46's R46cf: products equal, every trace equal but for timing columns, 0 events of the response
(Bcf: the planted three only). Ba (the data still) against round 46's R46a: products equal, only the event log differs
(46b's new fields): 19 of 19 within the bar, 0 wrong.

**Forecasts** (design section 6.3, before any run): Ma met in the openings by route B, the opened within the bar and the
limit, not met in route A (3 against 4 to 7) and the wrong integers (4,500 against 0 to 500) and the users inside (2.99
against 2.0 to 2.6). Route C: the openings and the integers met, the opened within the bar not met in M35s (0 against 4
to 6), ML (0 against 3 to 8 and 8 to 14) and B35s (0 against 5 to 6), the users on M35s not met (3.08 against 1.6 to
2.4). Bdv, Ba and the silent cases met.

## 4. The desk reading, 2026-12-21: the slip test reads a station's move

Ordered by the managing session after Ma, no engine change. Record:
`D:/GnssProcessorSupport/gates/earthquake_r46/desk_move/DESK_READING.md` (forecasts in `FORECAST.md` beside it, with
two dated corrections of the reader before the readings they affect). The IF-TD test's per-arc values are in an
existing default-off trace, `network.trace_slip_events` (`network_if_slip.csv`: the between-satellite, between-epoch
IF step `dd_m`, the network's pair median `med_m`, `thr_m`, the flag, the reference mark). The fit
(`desk_move/td_fit.py`): for one station at one epoch, dd_i minus med = -(e_i minus e_ref) * d, three unknowns, the
test's own weights, the lines of sight from the run's orbit file. It explains the epoch when at most one arc stays over
the test's bar after the fit, d is significant (chi-square of 3 at 0.999) and six arcs or more are read. Trigger: three
or more flagged arcs.

- **(a) Ma at the move** (TMa = Ma with the trace on, products equal to Ma's): the 4 stations at the trigger (S48, S40,
  S53, S35) explained, no arc left over the bar. S48: +44.4 -23.7 -14.1 cm fitted against +44.1 -23.5 -15.0 moved
  (0.37 cm across, 0.90 up). All 20 moved stations recovered within 1.10 cm across and 2.0 cm up, the differences
  equal to what the same fit reads at that epoch with the data still.
- **(b) Day 146** (round 46's traced R46dvZ): LEIJ (9 flagged) explained, 0.24 cm across and 0.93 up. The other seven
  under the trigger, each recovered within 0.40 cm across.
- **(c) The null**: 36 trigger epochs in 20 quiet networks (the 18 networks of `runs_rr17`: days 143 to 147 and 153 to
  155 in both postures and the simulator twice, and R46p35Z, R46dvZ outside its move). Explained: 1, URUM on day 155 GPS
  only at 05:27:00 (6 arcs, 52 cm), inside a 27-minute burst of slips at URUM. A step of a chain's reference (REYK, day
  155, -2.20 m on all GPS arcs) is not explained.
- **(d) Half the arcs lost at once, any cause**: 103 station-epochs on the 16 observed networks, at 10 stations, mostly
  ionosphere jumps at high latitude in the first 20 minutes, loss of lock and URUM's bursts. 24 of them at the trigger.
  A rule on lost arcs without the slip test's flags would fire about 6 times a day per network where nothing moved.

## 5. The managing session's ruling of 2026-12-21 (after Ma)

"Ma's finding accepted, and it is the main result of 46b: with the data moved, the largest mover is the one the response
cannot see." A fourth route, the slip test reading a station's move, is ruled in principle: at a station with three or
more arcs flagged at one epoch, fit the steps of all its arcs to a displacement; if the fit explains the flags the event
is a move, the explained arcs are not restarted and their holds not released, and the position is opened at that epoch
as a route of its own, with counters and identities; an arc still over the bar is a slip. Default off, its own key,
built next week on top of branch `clock/satellite-step-2026-12-21`. Not in 46b, not in round 49. The response is not put
to the author for switching on before that route is built and Ma passes with it.

## 6. Notes for the next round

- Round 48 (branch `qc/verdict-way-back-2026-12-21`) merges with this branch in the sources: the rendered key list
  and the generated config dump conflict and are rendered again. Case RQ6b (card SPC section 15) cannot run as
  designed after round 48: the plant `STATION@out@back` waits for its back time.
- Not run: the full earthquake with routes A, B and C and the verdict on together, with the data moved. In ML (routes A
  and B held off) rule K takes S48 and S53 out at 02:31:00 and their proof brings them to 0.7 to 1.4 cm across.
