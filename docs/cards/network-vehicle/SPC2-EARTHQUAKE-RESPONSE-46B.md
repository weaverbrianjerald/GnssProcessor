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
  (`antenna_move`), as an earthquake does. Loader default off; armed since 2026-12-22 in the GPS and Galileo reference
  files (section 15). Continued in card [SPC3](SPC3-MISFIT-TEST-2026-12-22.md).
- **dates in the text:** 2026-12-21 (the build, its checks and the proofs with the data moved; the desk reading of the
  slip test's step; round 49's twelve-hour run with the station verdict and its two controls, section 7; the fourth route's
  code, section 8; its decision by one rate, section 9; the reference of a chain the gate moved,
  section 10; the proofs of the fourth route, first on the earlier cases, then on the armed files, section 11);
  2026-12-22 (the observed days and the shaking station NYA2, section 11; the history form, a desk reading, section 12;
  round 50c's two proofs with the satellites' steps taken out, and the history form on unread afternoons, section 13;
  the quiet simulator, twelve hours and users at the moved stations, section 14; the arming, section 15)
- **knobs / posture:** new, default off: `network.station_open_route_c_form` (`restart` default, or `since_event`). The
  keys of round 46 (card SPC section 17) unchanged, `network.station_open_response` default off. Section 8, new, default off:
  `network.station_open_move`. Section 9: `network.station_open_move_false_per_day` (0.0288), read only with it until card
  SPC3, in every run since. All
  eleven keys armed since 2026-12-22 in the seven GPS and Galileo reference files, by the author's words (section 15).
- **code:** branch `net/earthquake-response-46b-2026-12-18`, worktree `D:/GnssProcessorSupport/worktrees/eq_46b`:
  e9bdd74 (the code), fd26df2 (round 47's tip 2e652f1 merged), e4e123a (one test bench corrected), d571785
  (`int/2026-12-01` at 28a1a7f merged, no file changes). Engine `gnss_processor_m1221r46b.exe` (e4e123a, sha256[:16]
  03cb207d0c4adc02). Sections 8 and 9: branch `net/slip-reads-move-2026-12-21` (f2ffbb9), merged in round 50b
  (engine `gnss_processor_m1221r50b.exe`, sha256[:16] c6816564b4b96742, section 11); section 10 on the same branch
  (7fa5c9e), in round 50c's engine (`gnss_processor_m1221r50c_eq.exe`, sha256[:16] 5d2307984133e08d, section 13).
- **run dirs:** `D:/GnssProcessorSupport/runs_rq/` (`_rap_RQ_{Ma,M35r,M35s,M25r,M25s,MLr,MLs,Ba,Bcf,Bdv,Be7on,Be8on,
  Bcon,Bdron,TMa}_*_6` and the users `_rap_RQG{S,L}_Ma_*`), the null of the desk reading read on
  `D:/GnssProcessorSupport/runs_rr17/_rap_{GE9,BA9}_*_6`; section 7: `D:/GnssProcessorSupport/runs_r49i/`
  (`_rap_I1_quake_wayback`, `_rap_I2_c2_quake`, `_rap_X1_ma_12h`, `_rap_X2_c2_12h`; engine m1221r49, sha256[:16]
  c916f7da4d8d11e0); section 11: `D:/GnssProcessorSupport/runs_r50bm/` and `D:/GnssProcessorSupport/runs_listB/`;
  section 13: `D:/GnssProcessorSupport/runs_r50cm/`; section 14: `D:/GnssProcessorSupport/runs_listB3/`.
- **source:** the design `D:/GnssProcessorSupport/gates/earthquake_r46/DESIGN_r46b.md` (sections 1 to 6.5, forecasts
  before any run); the readers `r46b_make.py`, `r46b_read.py`, `r46b_pairs.py` beside it; the desk reading
  `.../earthquake_r46/desk_move/` (`FORECAST.md`, `DESK_READING.md`, `td_fit.py`).

**Outcome.** Open; armed 2026-12-22 in the GPS and Galileo reference files (section 15). Round 46b is built and proven default off (section 3). With the data moved, the full earthquake opens
18 of 19 stations, 16 inside the bar, but the largest mover (S48, 50 cm) is never opened and the network holds 4,500
wrong link-epochs: the IF-TD slip test restarts its arcs at the move before any route reads it. Route C's form chosen:
`since_event`. Day 146's LEIJ, missed in round 46, is inside the bar with 0 integers different. A desk fit of the slip
test's steps reads every move at its epoch (section 4). The fourth route reads the move from those steps (section 8) and decides by one accepted
rate of false openings, no bar learned from days (section 9). On the armed simulator file it holds 0 wrong integers where
the station verdict alone holds 30 and the response without it 4, and observed days without an event stay unchanged
(section 11). After a stop of the network route A opened stations where nothing had moved: the mend is card [SPC3](SPC3-MISFIT-TEST-2026-12-22.md).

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

## 7. 2026-12-21: the full earthquake with the verdict over twelve hours, and its two controls

Section 6's open item was run in round 49 on engine m1221r49, twelve hours each, forecasts written before the runs. I1 is
Ma with the station verdict, its way back and route C's `since_event` form added. I2 is round 48's C2 (one station's codes
stepped, the verdict on) with the earthquake response and the way back added. Both differ from their six-hour sources from the
first epoch (at the tenth decimal of a clock), so each has a control of its own length: X1 is Ma and X2 is C2, both run for
twelve hours with no key changed. All four exit 0. Record: `D:/GnssProcessorSupport/gates/merge_1221r49/` (README, sections
"Results of the chain" and "The controls X1 and X2"; `grade_r49i.txt`, `grade_r49x.txt`, `FORECAST_r49i.md`,
`FORECAST_r49x.md`).

**1. The run length alone gives the difference at the first epoch.** X2's products equal I2's to the byte over the whole
twelve hours. X1's equal I1's through 02:31:00, the epoch of S48's out. Both controls differ from their six-hour sources at
the same line as I1 and I2 do. The response, the way back and route C's form change nothing before an event of their own. A run is
compared only with a run of the same length.

**2. Ma without the verdict, over twelve hours (X1).** Wrong held link-epochs by hour of the day:

| hour | 02 | 03 | 04 | 05 | 06 | 07 | 08 | 09 | 10 | 11 | 12 | sum |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| S48 | 314 | 617 | 470 | 500 | 389 | 726 | 605 | 640 | 421 | 511 | 355 | 5,548 |
| the other stations | 0 | 0 | 0 | 995 | 2,458 | 324 | 0 | 0 | 0 | 0 | 0 | 3,777 |

9,325 in all, 108 wrong decisions. To 06:31 X1 equals Ma by hour and by station (4,500: S48 2,132, the others 2,368). S48
does not recover within the run; the other stations' wrong integers end before 08:00.

**3. What the verdict takes off (I1 against X1).** I1 holds 111 wrong link-epochs, all at S48 in the 31 minutes before its out
at 02:31:00, none at another station, and 4 wrong decisions against 108. The verdict's part is 9,214 of the 9,325: all 3,777 at
the other stations and 5,437 of S48's 5,548 (to 06:31: 4,389 of 4,500). S48's moved position is adopted at 04:31:30, so the
way back is not reached. The earthquake response opens the same 18 stations in both.

**4. What stays.** The 31 minutes of S48 before its out. The fourth route (section 5) is aimed at them, since it opens the
station at the move's epoch.

**Not examined.** With the way back armed the verdict closes a proof one epoch later than without it: S48's `sta_unsettled`
stands at 05:31:30 with 360 epochs in I2 and at 05:31:00 with 359 epochs in X2 and C2. Products and traces are unaffected (paragraph
1). The cause has not been read.

## 8. 2026-12-21: the fourth route built, the slip test reads a station's move (default off)

The route ruled in section 5. Desk pages: `.../earthquake_r46/desk_move/` (`DESK_EVERY_EPOCH.md`, `RULE_SLIP_MOVE.md` with a
dated addendum, `DESK_BAR_FORM.md`); forecasts of the proofs: `.../earthquake_r46/FORECAST_r50b.md`. No engine has run it.

**1. What it does.** Key `network.station_open_move`, default off, with `network.station_open_response`. At every epoch and
station the IF-TD test's values are fitted by one displacement of the antenna and one offset a chain. A station whose values
the displacement explains is opened at that epoch as route D, with every arc and every integer kept, and its arcs are tested on
what the displacement leaves. An arc that slipped as well is still a slip. One station is enough. A position still held is
never left with its arcs kept: when the opening is refused (the first 600 s, the frame floor, the verdict's out), today's
response stands, counted by cause. A second move opens the station again. Three or more route D stations at one epoch open
route B's window for the smaller movers. Events `station_move`, `station_move_refused`, `arcs_unexplained` and `pos_open` with
`route=D`; the trace token `on_move`; a run-end line.

**2. Every epoch read, not only those with three flagged arcs.** At 1.05 million quiet station-epochs the statistic's largest
value is 41 on eight observed days and 52 on broadcast clocks. The nine moved stations that fire the test read 678 to 10,371. The
rule of its first form calls none of the quiet networks and 22 of the 28 recorded moves, all that fire the test among them.

**3. Before the satellites' own steps.** Card PCE's correction of the same test (its section 12) takes a move that neighbours
share for satellite steps. The moves are therefore read first, on the values as they are; the stations that show one are left
out of the satellites' reading; the other stations are read again with the satellites' steps out. In the planted regional cases
this order calls 495 of 539 moved station-epochs at 50 cm. Card PCE's two keys are not put to the author for arming before
this piece is in an engine and proven (the managing session's order, 2026-12-21).

**4. The decision's bars are a first form.** They stand in one function and in no key, and are to be replaced by a level (a
probability) in the residuals' own scale. The desk page recommends one level, 1e-5 an epoch over all stations.

**5. Known limits.** (a) A move under about 4 cm is not opened at one station alone. (b) When every satellite steps by several
centimetres at the move's epoch, 8 of the 14 larger moves of Ma are missed and keep today's response. (c) In a regional
network where many stations move and some stay under the bar, the satellites' parts are read partly from moved stations, and
stations that stood still can be opened. An opened position has no process noise, so a slow slip after the event is not
followed.

**6. The 482 wrong link-epochs at Ma's seven still stations are not wrong integers of those stations.** All are satellite G12.
At 05:37:00 the phase chain hangs G12 on S48 in place of S43, through S48's link to G28, which is itself wrong. The G12
integers of the seven stations do not change at that epoch. In every closed cycle of held links that leaves S48 out (75,943
read from 05:37:00) the integers close; of the cycles through S48 1,634 of 1,724 do not. The truth audit reads each link along
the chain, so one wrong integer in the chain counts at every link behind it. Of the 2,368 wrong link-epochs at stations other
than S48, 2,362 are explained this way; the other six (S35, G23, 06:12:30 to 06:15:00) are in no closed cycle. This agrees with
section 7, where S48's out removes all of them. Files: `.../earthquake_r46/slip_move_r50b/out_still_*.txt`.

**7. State.** Branch `net/slip-reads-move-2026-12-21`: 1d3695f (the code, its key and its unit suite
`tests/network/test_station_move.cpp`), 5777419 (round 50's tip b465d60 merged). Compiled for errors only, 20 files, none; not
linked, and the suite has not run. Both are integration round 50b's.

## 9. 2026-12-21, evening: the fourth route decides by one rate (default off)

The first form's bars of section 8 (item 4) are replaced, on the managing session's ruling. Desk page with every number:
`.../earthquake_r46/desk_move/DESK_BAR_FORM.md` and its addendum. No engine has run it.

**1. The rule.** At a station the displacement's sum of squares over 3, divided by the variance of what the same fit leaves
at that epoch, is read against F with 3 and the fit's degrees of freedom. It is read with no, one and two rows left out, and
each reading pays for its choice of rows. Over the epoch's stations the probabilities go through the step-up of Benjamini and
Hochberg. No bar in centimetres, no quantile of past days and no least number of rows remains; the fit must be solvable and
leave one row.

**2. The one number is a rate.** `network.station_open_move_false_per_day`, default 0.0288: the false openings a day accepted
over the whole network, one in 35 days. The epoch's level is its share by time, 1e-5 at 30 s and 3.3e-7 at 1 s. Successive
epochs of 1 s are not independent, so the rate at 1 s is nominal until it is measured. With
`network.cycle_slip.if_phase_td_sat_centre` "satellite" the stations are read twice and the two readings share the level. The
run-end line prints the false openings allowed for beside the openings made.

**3. On the recorded epochs.** 0 openings in 20,377 quiet epochs (1.05 million station-epochs, 0.2 expected); 24 of the 28
recorded moves (Ma 16 of 20, day 146 8 of 8), no still station.

**4. What it can open.** One station moved, all its network's stations with four arcs or more counted:

| moved across | GPS and Galileo | Oregon, broadcast clocks | GPS only |
|---|---|---|---|
| 5 cm | 77 % | 21 to 23 % | 1 % |
| 11 cm | 99 % | 68 % | 11 % |
| 24 cm | 100 % | 86 to 87 % | 35 to 39 % |
| 50 cm | 100 % | 91 to 92 % | 63 to 64 % |

A move that is not opened keeps today's response: its arcs over their bars (10.7 cm and more) are restarted as slips. The
reference posture has two systems on precise clocks and is served. The figures of 13.5 cm (Oregon) and 23.8 cm (GPS only) for
80 % in the first version of the desk page count only stations with five degrees of freedom and more, 93 and 42 % of them.

**5. The second reading changes the Oregon figure.** With the satellites' parts out as well, 80 % of the stations with five
arcs and more are opened from about 10 cm in place of 18, under the slip test's own bar; no still station is opened. It takes
`if_phase_td_sat_centre` "satellite" (card PCE's key). It changes nothing on GPS only or on two systems with precise clocks.

**6. The next step, not built.** A second scale: the epoch's common one, from the variances every station's fit leaves, beside
the station's own at a looser level. It lends its degrees of freedom to stations with few arcs. Over all stations it opens 87
to 88 % at 24 cm on GPS only (a2: 35 to 39) and 84 to 85 % at 11 cm on Oregon (68). It needs a second level, and its rate runs
above nominal: 2 openings on the quiet sets where 0.2 are expected.

**7. Kept on record, not built.** The shared displacement of the satellites' parts as a test of its own tells a move that a
region shares from clock steps, from about 10 cm, but adds little once the raw values are read first. The change of the wet
delay as a further unknown does not remove the quiet tail and costs power. The residuals' own global test is printed in the
event (`global_p`) and refuses nothing. **Limit:** when a third or more of a region moves in the epoch in which every satellite
steps by about 5 cm, no form read here answers right (4,121 of 4,474 moved station-epochs opened, and 1,908 of 9,000 still ones).

**8. State.** f2ffbb9, on the branch of section 8. Compiled for errors only, 14 files, none; not linked, and the suite has not
run. The proofs' forecasts with the clean single step and the shaking station read apart: `.../FORECAST_r50b.md`, section 8.

## 10. 2026-12-21, night: the reference of a chain the gate has moved is tested with the satellites' steps out (default off)

**1. What the unit suite found.** Its first run failed one case, a station's move together with a satellite's clock step.
The case built its detectors with the old reference gate; the network's set-up arms the hardened one, with which the case
comes out right when recomputed. Behind it was a gap. Where the hardened gate reads a move as one common step it takes the
step out of the chain. With the satellites' steps out of the values as well, the fit left that chain's offset free, did
not test its reference, and the reference kept the gate's reset although it had not slipped.

**2. When.** Only with `network.station_open_move` on and `network.cycle_slip.if_phase_td_sat_centre` "satellite", which
no reference file sets. On the suite's sky the hardened gate moves a chain at 3 % of the directions of a move of 11 cm and
at 10 to 11 % of those of 20 cm and more. The cost was one satellite's integers at the station that moved; no slip was
missed.

**3. The rule.** What the gate took out goes back into the move's reading less the satellites' steps in it. That is known
where the reference's own step was read, and its reference is then tested like any other: kept when the move explains the
gate's step, restarted when it slipped as well. Where it was not read the offset stays free and the reference keeps its
reset.

**4. The five stations are a count, and not this rule's.** The rule asks whether the satellites' reading holds the
reference; that reading takes a satellite from five stations on. A median's precision sets no such number: with it the
offset's scale is 1.21 times the reference's own at five stations, 1.26 at four, 1.31 at three. Its protection against a
station's own slip does: five is the fewest at which slips of the same satellite at two stations, of either sign, do not
move the part; at four they move it by the slip.

**5. Recomputed outside the engine**, the suite's network, a move of a metre toward the GPS reference while that
satellite's clock steps by 20 cm (`.../earthquake_r46/slip_move_r50b/suite_case/`): as built the reference restarts; with
the rule nothing restarts, and with a slip of the reference of one to three cycles of either sign on top it alone
restarts. Without the clock's step, and with four other stations that track the satellite, it keeps its reset; with five
it is tested and kept.

**6. State.** Compiled for errors only; the cases have not been run. The reading of Oregon with the satellites' steps out
is judged only on an engine that holds this change.

## 11. 2026-12-21 and 12-22: the proofs of the fourth route

Engine m1221r50b. Every forecast was written and frozen before its first run; every pair has the same length and start.
Distinct wrong integers are counted as in the frozen definition (`.../earthquake_r46/FORECAST_r50b.md` section 9): links
off the frame of their station and satellite, consecutive epochs with one departure counted once.

**1. On the earlier cases** (`runs_r50bm/`, records `.../earthquake_r46/proofs_r50b/`).

| | without `station_open_move` | with it |
|---|---|---|
| Ma, 20 stations moved, verdict off: distinct wrong integers | 42, all at S48, never opened | 0; 16 opened by the fourth route, 3 by route B |
| Ma: arcs restarted at the move; opened stations in the bar | 44; 16 of 18 | 0; 19 of 19 |
| S48 alone by 50 cm, verdict and way back on | 4 distinct; out 02:31:00 to 04:32:00 | 0; never out |
| day 146, eight stations planted | 24 arcs restarted | 0; 8 of 8 opened in the epoch, 0 of 397,044 held link-epochs different |

The engine without the key gives the recorded Ma line for line.

**2. On the reference files of int 4e04914**, which arm the position prior, the verdict, its fraction rule, the pull, the
return and the union schedule (`runs_listB/`, records `.../earthquake_r46/listB/`). `since_event` in every case.

| Ma's 20 stations | verdict alone (E0) | response without the fourth route (E1) | with it (E2) |
|---|---|---|---|
| wrong link-epochs; distinct | 1,534; 30 at 8 stations | 111; 4 at S48 | 0; 0 |
| moved stations taken out | 11, S48 not back at the end | 1 | 0 |
| in the bar at the end, of 20 | 0 | 18 | 19 (S24, moved 2.0 cm, is 1.12 cm off) |
| user, 3D median by hour from 02:00, cm | 11.8 11.7 6.5 6.4 6.1 | 1.9 1.7 2.7 1.6 1.2 | 2.0 1.8 3.4 1.8 1.1 |

The station that shakes for three minutes before its jump of 23 cm (e7): with the fourth route opened once at 02:03:00,
0 of 22 arcs restarted, settled 02:48:00, never out; without it out from 02:06:00 to 04:06:00. No wrong integer in either.

This earthquake moves the antennas. The rerun of the record has the other form (`station_step`: the listed coordinate
jumps, the data stay still), in which the slip test sees nothing. The two forms are not compared.

**3. The observed mornings.** Days 143 to 147 and 153 to 155, 00:00 to 06:00, the field reference file with the response: no
opening by any route, and all 3,011,038 product lines equal to those without it (days 146 and 153 against a control on the
same engine, the others against the rerun of the record). The verdict's one out is the record's (MAJU, day 147, 04:20:00
to 05:51:00). 18 station-epochs with three or more arcs over their bar that no move explains, 13 of them on day 155 (12 at
URUM), where at most 6 a day were forecast: slips on many arcs at once, once a slipped reference (REYK). These days were
read at the desk before the rule was fixed; they show that nothing changes without an event, not the rate.

**4. The rate of false openings, on eight quarter-days not read before** (desk, `out_unread.txt`): at 1e-5 an epoch 2
openings where 0.055 are expected, at 1e-4 4 for 0.55, at 1e-3 13 for 5.5, at 1e-2 58 for 55. By the criterion written
before the reading the stated rate fails. All openings at 1e-5 and 1e-4 are at NYA2; at the other 53 stations the rate holds.

**5. NYA2** moves by 2 to 5 cm out and back within minutes on the afternoons of 2026 days 153 to 155. GPS alone and Galileo
alone read the same motion (0.96, 0.90, 0.87); one displacement explains 78 to 95 % of the steps, a receiver time error at
most 22 %. Most likely the antenna or its mast; not confirmed, no other receiver on Svalbard is on disk. The rate does not
describe a station that moves in its data. On day 153 the response opens it once (14:57:00, statistic 6.86 over 6.72), for
35 minutes:

- 0 of 374,389 integers held in both runs differ; 25 link-epochs held only with the response, 65 only without; NYA2 holds
  the same number (5,002). No other station opened or taken out.
- NYA2's coordinate ends less well: 16 mm low at first, 9 mm after 45 minutes, 4 mm in height and 5 mm across after 2.5
  hours; without the response within 1.5 mm. The verdict leaves the station alone on both days.
- Satellite clocks between satellites: median change under 0.1 mm, largest 2.0 mm (G30; 3 of 62 satellites over 1 mm after
  the station rejoined, where under 1 mm was forecast). WTZZ, UTQI and BAKE: no hour's median by more than 0.7 mm.

So the response helps neither the network nor this station there. Day 154's afternoon, through three network stops, is
identical with and without it.

**6. The five-minute check after a stop** (route C). With the union schedule at most one station counts in any check of
days 153 and 154; on the common schedule 21 and 22 did. The response is not to be armed without the union schedule.

**7. Not run:** the twelve-hour earthquake of section 7 with the fourth route, users at the moved stations, the quiet
simulator and GPS-only networks with it, a network such as Oregon.

## 12. 2026-12-22: a station's own last hours as a second reading (desk only)

`.../earthquake_r46/desk_move/DESK_HISTORY_FORM.md`. A station is opened where either the fourth route's test or a second
one speaks, each at half the level; the second one takes the station's variance and its tail from its own last three
hours. Read on the eight days of the record: 80 % of moves opened from 3.0 cm on two systems (5.3 without), 9.4 on
Oregon's broadcast clocks (15.6), 10.7 on GPS only (over 100); quiet epochs opened at 1e-3 / 1e-4 / 1e-5 17 / 2 / 1 of
22,475. A station's usual variance persists from day to day (0.05 in its logarithm on two systems); an earlier version of
the page said otherwise, from a search range that was too narrow, and is corrected there. Not built. The form was chosen
on these days, so an unread day has to come first, and NYA2's motion is of the size it would open.

## 13. 2026-12-22: round 50c, the move read with the satellites' steps taken out

Engine m1221r50c_eq, which holds section 10's change; both proofs with `network.cycle_slip.if_phase_td_sat_centre` "satellite". Forecast frozen before the first run (`.../earthquake_r46/proofs_r50c/FORECAST_r50c.md`), runs `runs_r50cm/`.

**1. The case of section 10's gap.** The planted earthquake does not reach it: the gate resets four references there and moves none of their chains to a new base. Twelve stations of the armed simulator file are therefore moved by 25 cm toward or away
from a reference that 13 to 17 other stations see, one station every 15 minutes; at the last four that satellite's clock steps by 20 cm as well.

| | engine without the change (m1221r50b) | with it | with it, four of the references slip by two cycles |
|---|---|---|---|
| opened at their epoch | 12 of 12 | 12 of 12 | 12 of 12 |
| references restarted | 12, none of them slipped | **0** | **4, those that slipped** |
| other arcs restarted; still stations opened | 0; 0 | 0; 0 | 0; 0 |
| back in the bar at the end | 12 of 12 | 12 of 12 | 12 of 12 |
| wrong link-epochs of the audit | 0 | 0 | 9,395, the planted cycles alone |

Without the change a restarted reference is held again after 14.5 minutes, and four of them leave the chain's tree. Held integers free of frames: 0 of 404,658 differ between the two engines, and 0 of 406,054 between the slip run and its twin once the
planted two cycles are taken out. The move's statistic gains 0.9 to 2.6 from the tested reference.

**2. Oregon on broadcast clocks.** The runs of days 316 and 318 (24 hours, 45 stations) with the position prior and the response's keys; each station moved by 10 cm and put back 11 h 37 min 30 s later, 90 moves a day, one an epoch. The desk's reading of every move was frozen first.

| day 316 / 318 | raw values | with the satellites' steps out |
|---|---|---|
| opened at their epoch, of 90 (desk) | 59 / 58 (58 / 57) | **74 / 72** (74 / 74) |
| as the desk names them, of 90 | 89 / 87 | 90 / 88 |
| opened by the fourth route anywhere else | 0 / 0 | 0 / 0 |
| opened later by routes A, B and C | 8 / 3 | 0 / 0 |
| an hour later from the planted place, median across, up | 0.4, 0.5 / 0.8, 0.7 cm | 0.4, 0.4 / 0.5, 0.5 cm |

- 15 moves a day are gained; one is lost over the two days (P154, day 318 15:19:00). Both its readings stand just under the bar: 6.74 and 6.81 where 6.95 is needed. In this form the slip test learns a station's noise from values without the satellites'
  steps. The raw reading beside it uses the same noise, which is 1.7 times too small for its GPS L1/L2 values (1.1 for Galileo L1/L5, medians over stations). With the raw run's noise both readings would have opened it (7.55 and 7.96). One move of 180; nothing is changed for it.
- In the raw runs routes A, B and C open eleven stations, in three groups. Ten of them stood 8 to 10 cm from their antenna in the network, because an earlier move had not been read: the older routes find part of the backlog, 30 seconds to 10.6 hours
  late. With the satellites' steps out no such group forms.
- The other miss against the desk is at the bar (ONTO, day 318 08:05:00, 7.06 on the desk).
- 16 and 18 moves of 10 cm stay unread. The verdict is not armed in these files, so such a station stays 10 cm off.
- Not shown: a region that moves together, GPS only, and what users gain.

**3. The history form of section 12 on the eight unread afternoons** (`DESK_HISTORY_FORM.md` section 8, forecast first): it opens 80 % of moves from 3.2 cm (the fourth route's test 5.6). At 1e-5 it opens 6 epochs, 4 at NYA2 and 2 at YKRO, where
0.055 are expected. YKRO's is a disturbance of one minute that GPS alone and Galileo alone both read. Its level is not shown to hold, and it is not proposed for building.

## 14. 2026-12-22: section 11's open items on the armed simulator file

Engine m1221r50c, reference file of int 2ff0ff3 with the response's eleven keys as in section 11. Forecast frozen first (`.../earthquake_r46/listB3/FORECAST_listB3.md`), runs `runs_listB3/`.

**1. Quiet, six hours:** products equal byte for byte to the run without the response (311,546 lines), no opening, no event count different, 0 wrong of 406,710.

**2. The earthquake over twelve hours, with the fourth route:** 16 opened by it and 3 by route B at 02:00:00, nobody later; 0 wrong of 882,733 held link-epochs, 0 distinct (section 7's run without the route: 111, all at S48); no station out; settled between 02:35 and 03:50. In the bar 19 of 20 at 06:25 (S24, moved
2.0 cm and never opened, 1.1 cm off) and 20 of 20 at 08:55 and 12:25.

**3. Users at the 20 moved stations.** A replay applies no planted event, so each receiver's file was moved with the engine's arithmetic from 02:00:00 on. The same user on three products:

| | verdict alone (E0) | the response with the fourth route (E2) | nothing moved |
|---|---|---|---|
| running since 01:31: 3D error from the new place, 02:00 to 03:00, median of the 20 | 4.9 cm | 2.3 cm | 2.3 cm |
| worse than on the still network by over 1 cm in that hour | 17, up to 8.3 cm | 0, up to 0.5 cm | |
| started at 03:00: first held link, median and largest | 46.5, 126.5 min | 22.8, 30.5 min | 22.8, 30.5 min |

With the response a user steps with the station in the same epoch and is within 1 cm of its twin on the still network at all but 4 of 10,840 epochs (four single epochs, up to 12 cm, before those users held an integer). The forecast's start times (01:00 and 02:29) were wrong: the rows start at 01:31 and 03:00. So at 02:00 many users were
still converging, and 13 of 20 were within 10 cm at that epoch on the still network too, where 18 or more were forecast.

**4. A station that moves and returns** (NYA2, section 11): desk page `.../earthquake_r46/desk_move/DESK_MOVE_THAT_RETURNS.md`. It cannot be told from a lasting move before the opening; after it, mostly at the first epoch at rest. An early closing is described there and not proposed for building.

## 15. 2026-12-22: the earthquake response armed in the GPS and Galileo reference files

**Armed** in golden_field_refound, golden_sim_refound and golden_field_n143..n147_refound, as one group (list B of the arming of 2026-12-21):

| key | value | against the loader default |
|---|---|---|
| `network.station_open_response` | true | changed |
| `network.station_open_move` | true | changed |
| `network.station_open_route_c_form` | `since_event` | changed (`restart`) |
| `network.station_open_group_min`, `network.station_open_route_b_epochs` | 3, 3 | the same |
| `network.station_open_prominence_bar`, `network.station_open_screen_bar` | 10, 10 | the same |
| `network.station_open_sigma_h_m`, `network.station_open_sigma_u_m` | 0.20, 0.20 | the same |
| `network.station_open_frame_floor` | 0.5 | the same |
| `network.station_open_move_false_per_day` | 0.0288 | the same |

The eight at their defaults are written so that the armed files equal the proof runs key for key. Unset in the GPS-only files: the program refuses the response where a station's coordinate is held fixed. Not in the frozen and BeiDou lineages. No code and no
loader default changes.

By the author's words, "Yes, let's activate everything" (2026-12-22, about 07:52, relayed by the managing session), in answer to "Arm list B, the earthquake response, in the seven two-system reference files?", read back to him as list B, the wind-up carried
through a network stop and the second try of a station's test. The page he had: `D:/GnssProcessorSupport/gates/arming_B_1221/FOR_THE_AUTHOR_ARMING_B.md`.

**What it does after a stop of the whole network, and the author's second word.** The response has no guard at the first epoch after a stop. In the first runs of such a stop on files with the three armings of that day (every station's file cut from 01:59:30 to 03:00:00,
nothing moved) it opened stations at 03:00:00:

| day | opened | by route A | by route B | taken out later by the verdict |
|---|---|---|---|---|
| 154 | 13 | 12 (RAIM's prominence 11 to 187, the bar 10) | 1 | HKSL at 04:20 |
| 146 | 18 | 17 (12 to 2,260) | 1 | none |
| 147 | 16 | 14 (83 to 868) | 2 | none |

- Without the response the same twelve stations of day 154 and seventeen of day 146 stand over route A's bar at that epoch, and none at any later one. What the carried values and the integers miss of the hour stands out at many stations together, as a group that moved does.
- The cost on day 154, against the same stop without the response: the opened stations' own coordinates 1.0 cm across and 3.4 cm up off in the first ten minutes (median; 0.05 and 0.03 cm without), the largest 17 and 26 cm in the first half hour, 0.2 and 0.8 cm after two hours; about 40 held links
  fewer for an hour; no further link at another integer; the satellites' clocks within 0.6 mm and the built-in user within 0.5 cm.
- Files: `D:/GnssProcessorSupport/gates/earthquake_r46/stop_d/out_cost154.txt` and `out_prom.txt`; runs `D:/GnssProcessorSupport/runs_ns/_rap_NSm_AB154_armed`, `_AB146_armed`, `_AB147_armed`.

Told of day 154, and asked "Hold list B until its guard is built and proven, and merge the other two armings now?" with the recommendation to hold, the author answered "Arm as is" (2026-12-22, about 10:00, relayed by the managing session). Days 146 and 147 and the cost were read after his word.

**Verified by** `B_response.md` in the same folder: sections 11 and 14 of this card, and the desk reading of eight unread afternoons.

**Not shown, and to do.**
- A guard: the response stands down at a station's first epoch after 300 s without one, behind a key of its own, default off. It comes to the author as an arming question when it is proven.
- The rerun of the record on the armed files.
- The benefit is shown on planted moves only: no observed day has an earthquake.
- A station that shakes in its data is opened too (NYA2, section 11): a centimetre or two of its own coordinate for an hour or two, no integer of the network. An early closing is described (section 14, point 4) and not built.
- The response belongs with `network.epoch_schedule` union: the old schedule waits for one station, and after two such waits (days 153 and 154) the screen's first five-minute check named 21 and 22 stations. On the union schedule those waits do not happen. The two are not to be armed one without the other.
- Not run: a GPS-only network with the fourth route; a regional network with the response and the station verdict together. The settings are not to be carried to such a network without a proof of its own.
- The users' own integers at the moved stations were not checked against the truth.
- An opening is in no snapshot: a warm restart drops it.
- Whether route C's form `restart` is deleted.
- The date of route C's event: after a sweep only a station whose reading lies between 4 and the bar gets the time noted, not one that read clean. The event is then dated the full 300 s back also where a nearer sweep had read the station clean: more arcs start again than the rule intends, never fewer.
- The fourth route has no limit on the time between the two epochs it compares. At the first epoch after a stop of the whole network its values span the stop, and only its level takes the gap's share. On the recorded values of two observed days with an hour cut out of every file (`D:/GnssProcessorSupport/gates/earthquake_r46/stop_d/out_stop.txt`), and in the three runs above, this route opens no station there. The guard limits that time as well.

The proof that nothing else moved: `D:/GnssProcessorSupport/gates/arming_B_1221/commit/scope_B.py`, its output beside it. Branch `arm/list-B-walk-retry-2026-12-22`.

## 16. 2026-12-22: continued in card SPC3

What route A does after a stop of the network, and the test that mends it, continue in card [SPC3](SPC3-MISFIT-TEST-2026-12-22.md), as this file approaches the 60 KB bar. The guard by time that section 15 names as to do is not built: the test takes its place.
