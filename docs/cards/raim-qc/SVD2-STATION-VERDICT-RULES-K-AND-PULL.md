# SVD2: the station verdict's window rules, rule K and the pull, and the eight-day table (continuation of card SVD)

**STATUS**

- **id:** SVD2
- **topic:** raim-qc
- **status:** open
- **summary:** Continuation of card [SVD](SVD-STATION-VERDICT.md) at the 60 KB bar, from round 44. Two window rules
  name a station for the verdict's out edge: rule K (`network.station_verdict_fraction`, a station's share of ring-fix
  rows refused for fraction against the network's median) and the pull (`network.station_verdict_pull`, the position
  prior's carried offset over its birth sigma). Round 44 proved them on eleven networks and the users of two field
  days; round 44b adds the end of a moving station, rule K's counting windows as a key and the pull's floor of
  "moved". The eight-day table, the proof the arming question will be read on, is registered here.
- **dates in the text:** 2026-12-18 (rounds 44 and 44b, the eight-day table registered), 2026-12-21 (round 47's
  proofs; round 48 written, with rule K's start and the planted return)
- **knobs / posture:** new, default off: `network.station_verdict_fraction` (rule K), `network.station_verdict_pull`
  (the pull), `network.station_verdict_fraction_windows` (rule K's counting windows, default 1). Rule S (measure only,
  card SVD section 11.4) is deleted. No reference file armed (arming is the author's).
- **code:** branch `qc/station-verdict-k-2026-12-18` from `int/2026-12-01` at f82b3b2, worktree
  `D:/GnssProcessorSupport/worktrees/verdict`: a9fe465 (rule K, the pull's stand-in, rule S deleted), 48e04ec (int
  merged), acab121 (ge-port-rows's `net/station-position-2026-12-17` merged: the plant's return time, the pull's
  getter), 708f8bf (a pull naming after a return is final), f2423a7 (rule K's windows key), 569c3ea (the pull's
  floor), 5205884 (a test fix). Engines `gnss_processor_m1218r44.exe` (acab121, sha256[:16] 742d0037afbd1a52) and
  `gnss_processor_m1218r44b.exe` (5205884, sha256[:16] 4665df4285f86c9e).
- **run dirs:** `D:/GnssProcessorSupport/runs_r44/` (rounds 44 and 44b), `D:/GnssProcessorSupport/runs_e8/` (the
  eight-day table, not yet run), `D:/GnssProcessorSupport/runs_r47p/` (round 47's proofs).
- **source:** the managing session's orders of 2026-12-18 (round 44's design and proofs; the ruling on M3 of round 44;
  the counting windows after the users of 2026 day 146; the pull's floor after the eight-day desk; the control of the
  eight-day table). Gate folder `D:/GnssProcessorSupport/gates/station_verdict_r44/` (`R44_PLAN.md` holds every
  forecast with its time, written before the runs; graders `r44_grade.py`, `k_desk.py`, `e8_desk.py`; makers
  `r44_make.py`, `r44b_make.py`, `e8_make.py`).

**Outcome.** Open. Rule K names a station whose integers the ring fix refuses for fraction more than the network's:
on the simulator it took out stations planted 5 and 50 cm off 1.2 to 3 hours after the run's start, the
station-user adopted their offsets within 0.3 cm, and the wrong holds that followed without it did not occur. On the field it names healthy
stations (7 of 429 station-days at one window, 3 at two). The pull named M3's drifting station, but after an adoption
the still station-user lags a moving antenna; round 44b makes that naming final. The eight-day table is registered.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The window rules (round 44)

Both rules read in windows of 600 s counted from the verdict's first epoch; at the epoch that closes a window, a
station a rule names takes the verdict's own out edge (its observations withheld from the next epoch, its station-user
started, its return adopted or at its held coordinate, as card SVD sections 8 to 11). Rule K is read first at the same
close.

- **Rule K** (`network.station_verdict_fraction`, needs the verdict and its return): the station's share of its
  ring-fix rows refused for fraction (every system), less the median share over the stations with rows in the window,
  at 0.3 or more names it. A window is read only when the station had rows in each of the 6 windows before (its first
  hour, after an entry and after a return, is not read). The bar is the desk's (ge-port-rows,
  `gates/station_position_2026-12-17/DESK_B_TRIGGER.md`): no false name in 710 right simulator stations after their
  first hour; 7 of 429 field station-days named.
- **The pull** (`network.station_verdict_pull`, needs the verdict, its return and `network.station_position_prior`):
  each epoch, the station's carried position offset over its birth sigma, sqrt((e^2 + n^2) / sigma_h^2 + u^2 /
  sigma_u^2), as the prior gives it (`stationPositionPullOf`, read only when readable); the window's largest value at
  5 or more for 2 windows in a row names it. A station's first hour after its position's re-birth at a return is not
  read.
- **A station named again.** Round 44: named by either rule after a return at its held coordinate (the proof found no
  move), the station stays out to the end (`sta_named_again`). Round 44b changes the pull's case (section 6).

## 2. Round 44's proofs on the networks (engine m1218r44)

With every key off, m1218r44 equals m1218spr on the 44 runs of record (round22-prep: 0 runs differ, 4,533,791 log lines
equal; `gates/merge_1218r44_eq/EQUALITY_r44_vs_spr.md`). Eleven networks, every exit 0, each a copy of a run of record
with only the keys named and the products path changed, lean (`gates/lean_gate_net.json`, the post-fit rows kept on the
field days). Forecasts: `R44_PLAN.md` section 4; grades `out_r44_nets.txt`. "Wrong" is a held link-epoch whose integer
differs from the simulator's truth.

| run | forecast | result |
| --- | --- | --- |
| t2p48a (S48 5 cm east from the first epoch) | named 01:41; adopted 30 to 90 min later near 5 cm; 0 wrong at S48 after the out | named 01:41:00 (share 0.41); adopted 03:53:00 (131.5 min) at E -4.78 cm; wrong 0 (19 with K off) |
| t2p48b (S48 50 cm) | named 01:41; the 3,196 wrong elsewhere with K off fall to 0 | named 01:41:00 (0.53); adopted 03:53:00 at E -49.80 cm; wrong 131 at S48, 128 before the out and 3 at the out epoch (5,895 in all with K off); elsewhere 0 (3,196) |
| t2p05a (S05 5 cm) | named 01:51 | named 01:51:00 (0.31); adopted 03:52:30 (121 min) at E -4.70 cm; wrong 0 (68) |
| t2p05b (S05 50 cm) | named 03:31; the wrong before it as with K off, 0 after the return | named 03:31:00 (0.32); adopted 05:31:30 (120 min) at E -50.22 cm; before the out 1,386 at S05 and 3,771 elsewhere, as with K off; 6 at S05 and 13 elsewhere while out (1,342 and 1,572 with K off); 0 after the return |
| c2 (code clock step, no plant) | named 02:21; unsettled at 05:21; 0 wrong | named 02:21:00; `sta_unsettled` 05:21:00; wrong 16, 14 before the out and 2 at the out epoch (2,493 with K off) |
| simulator control | nobody named; products equal | nobody; products equal to the byte |
| days 143, 144 | nobody named; products equal | nobody; products equal to the byte |
| day 146 (the verdict on, `SPC_v`) | SOLO 01:10, GUAM 01:40, SGOC 05:10; SOLO and GUAM back at their held coordinates 30 to 90 min later, not named again; SGOC not settled by 06:00 | SOLO 01:10:00, back held 02:10:30 (60 min); GUAM 01:40:00, back held 03:00:00 (79.5 min); neither named again; SGOC 05:30:00, not settled by 06:00 |
| day 147 | MAJU 04:10; back at its held coordinate 35 to 70 min later | MAJU 04:10:00; not settled by 06:00 (the steady bar failing at the end; phase ratio median 0.11, largest 0.27) |
| M3 (S48 jumps 20 cm east at 02:03, then drifts 2 cm an hour to 10:23; the prior, the verdict, the return, K and the pull on) | 0 wrong at S48 | missed: out by rule F 02:06:00, adopted 04:01:30 (+22.36 cm east); out by the pull 05:21:00 (8.67 re-birth sigmas; offset E 1.89, U -1.83 cm); adopted again 07:41:30 (+6.58 cm east, 140 min); out by rule K 08:51:00 (share 0.37), the third out edge, `sta_unstable`; wrong 196 at S48 (209 with K and the pull off): 194 from 07:41:30 to 08:51:00 (E18, E25, E36 from 08:15), 2 at an out epoch |

Readings:

1. Every wrong held link-epoch counted while a station is out falls on its out epoch: the withhold acts from the
   next epoch (shown on every simulator run).
2. The adoptions recovered the planted offsets within 0.3 cm (shown).
3. M3: the second adoption lagged the moving antenna by 2.3 cm east and 2.2 cm up; after the second re-birth the
   carried east offset stayed within 0.04 cm of 0, so the pull did not rise again, and the network held wrong integers
   at the gap that grew. A still station-user cannot prove a moving antenna. The managing session's ruling is
   section 6.
4. The field: rule K names neither LCK4 nor URUM (forecast). The contradicted holds within 3,000 km of LCK4, LCK4
   apart: 32 with K (forecast 29 to 34) against 33 with LCK4 in and 20 with LCK4 out (card HLA4, section 7).

## 3. The users of days 146 and 147 (68 runs, m1218r44)

The 17 receivers' user rows of record (GS from 03:00, GL from 01:00), replayed on the K network of each day whose
products differ from the record's; every exit 0 (`out_r44_users.txt`).

| day | first lasting hold, median (GS / GL) | settled 3D, change per start, median (GS / GL) | largest worse |
| --- | --- | --- | --- |
| 147 | 13.0 / 13.5 min, as the record | +0.00 / +0.00 mm | +0.65 mm GS (POHN), +0.35 mm GL (CIBG) |
| 146 | 12.0 / 14.5 min, as the record | -0.05 / +0.05 mm | +28.2 mm GS and +18.0 mm GL (POHN) |

On day 146 SPC_v's products equal the record's (sha256[:16] 7452b93577d9f7b9), so the two pairings are one.

**POHN is a flip, not an effect.** POHN's GS start on day 146 settles at 3.33 cm in the record with 76 of its 240
epochs over three sigmas (ge-port-rows, `gates/station_position_2026-12-17/ROUND42_DAY146.md`), and at a value between
3.3 and 7.8 cm in every network setting that changes nothing near it: `SPC_v` 3.33 (first lasting hold 78.5 min),
`SPC_vp1` (the prior at 1 mm and 2 mm, nobody out) 7.83 (never holds), `SPC_vp3` 3.40, `SPC_ve8` 3.76, `SPC_ve8p1`
3.79, `SPC_ve8p1o` 3.36, round 44's K 6.14 (43.5 min); its GL start holds in none of them (6.3 to 8.3 cm). One
decision moves this one receiver by centimetres. The managing session's reading of 10:19, "rule K costs POHN 2.8 cm",
was a reading of that flip (its own word, 10:55). POHN is listed apart, with this range, and is not part of a judgment.

## 4. Which bar sets the proof's length

The proofs of round 44 took 120 to 132 minutes on the simulator against a forecast of 30 to 90. The station-user's
windows (`sta_user_window`, the bars failing in each) give the last minute each bar failed, from the station-user's
start (`e9_proof_bars.py`, `out_proof_bars.txt`):

| proof | length | hold bar, last failing | stated-sigma bar, last failing |
| --- | --- | --- | --- |
| t2p48a, t2p48b | 132 min | 25 | 130 |
| t2p05a | 121 min | 35 | 120 |
| t2p05b | 120 min | 40 | 115 |
| M3, first | 115 min | 30 | 110 |
| M3, second | 140 min | 25 | 125 (the steady bar to 135) |
| SOLO, day 146 | 60 min | 20 | 55 |
| GUAM, day 146 | 80 min | 25 | 75 |
| MAJU, day 147 (not settled by 06:00) | over 105 min | 20 | 90 (the steady bar to 105, the run's end) |

**The stated-sigma bar sets it**, as card SVD section 11.2 found for build 2: the station-user's up sigma reaches
`StationUserRule::kSigmaUM` (1.0 cm) 55 to 130 minutes after its start; the lasting hold is met 20 to 40 minutes in.
The forecast of 30 to 90 minutes was not read from section 11.2.

## 5. Round 44b's code (2026-12-18)

1. **A moving station** (708f8bf, the managing session's ruling on M3): what tells a station that keeps moving from one
   that jumped twice is which rule names it after a return. Named by the pull after any return (adopted or at its held
   coordinate): the out edge is final for the run, with no second proof (`sta_unstable`, detail
   `reason=moving;rule=pull;...`, counter `sv_p_moving`, also counted in `sv_unstable`). Rule F named again keeps the
   built path (out, proof, a second adoption, out for good the third time). Rule K after an adoption is proved again;
   rule K after a return at the held coordinate stays `sta_named_again`.
2. **Rule K's counting windows** (f2423a7, the order after section 3): `network.station_verdict_fraction_windows`
   (default 1, rule K as built; 1 to 6; other than 1 only with rule K): the signal at or over the bar in that many
   read windows in a row. A window under the bar, not read or passed whole, and an out edge start the count again.
   With 1 the reports are unchanged; the window state is not in the snapshot, so the count is not fingerprinted.
3. **The pull's floor of "moved"** (569c3ea, the ruling after the eight-day desk, section 7): a window counts only
   when its largest pull is at or over 5 birth sigmas AND the carried offset at that pull is beyond the return's floors
   of moved (`StationUserRule::kFloorHM` 2 cm horizontal or `kFloorUM` 4 cm up). One definition:
   `stationPastMovedFloors` (`network/qc/StationReturn`), read by the return's own `stationUserMoved` (unchanged in
   what it decides) and by the pull. A window at the bar within the floors is counted apart (`sv_p_under_floor`). A bar
   in sigmas alone names a healthy field station under a 1 mm prior: on 2026 day 146 with nothing wrong the pull in
   sigmas alone named SGOC00LKA (offset 1.10 cm, 11 sigmas) and SOLO00SLB (0.54 cm).
4. A unit case that read a station's verdict record before its first epoch (5205884, test only).

Every addition is behind the verdict's keys. Unit cases: 332 of 332 of the filtered Debug cases (`r44b_cases.out`);
the repository checks pass (`nom_n4_verify`, `nom_epoch_lint`, `config_posture_check`, `make_golden_config --verify`,
`gen_config_dump --check`, `docs_record verify`).

**Forecasts, written before the runs** (`R44_PLAN.md` sections 4d and 5a):

| run | forecast |
| --- | --- |
| M3 again (`K_m3b`) | products equal to round 44's up to 05:21:00; at 05:21:00 the offset (E 1.89 cm) is within the floor and S48 is not named; the offset passes 2 cm in the next window or the one after: named by the pull at 05:41:00 (05:51:00 possible), after its adoption, so final (`sta_unstable`, reason moving); wrong at S48 at most 2 on each out epoch, 0 otherwise; 0 elsewhere |
| two jumps (`K_e7x2b`: round 43's e7x2b with the prior, K and the pull) | out by rule F at about 02:06, adopted near +20 cm east; the second jump at 04:30 falls in the hour the pull does not read, rule F names S48 again at about 04:36 and it is adopted a second time near 06:30: two adoptions, no `sta_unstable` |
| days 146 and 147 again (`K_v_n146b`, `K_GE9_n147b`) | products equal to round 44's to the byte (the pull is off there, rule K's count at 1); the users of section 3 stand |

## 6. The end of a station out for good, in a service (open, not for this round)

"Out to the end of the run" is the right end in a six-hour test and the wrong one in a service that never ends. A
station out for good (unstable, named again, moving, or unsettled) needs a way back that is not a restart of the
network: either a retry after a fixed time (a day, say: a new station-user proof, with the out-edge count kept, so
that a station that fails again stays out a longer time), or the operator's plant-and-return (`network.station_verdict_plant`
"STATION@out@back", built by ge-port-rows in 943734e: the station back at its held coordinate, cold, without a
station-user), with the operator's new coordinate when the station has been surveyed again. Which of the two, and
whether a moving station gets a third way (a station-user that estimates a velocity), is a design question for a later
round.

The response to a regional earthquake (several stations moving at one epoch) is not part of these rules. Its design is
ge-port-rows's `gates/station_position_2026-12-17/EARTHQUAKE_RESPONSE_SPEC.md`, with the managing session's ruling of
2026-12-18: inside the detecting epoch, the stations RAIM names against an absolute bar are opened and the epoch is
solved again; the congruence screen's additions are opened one epoch later; anything later falls back to dropping and
opening arcs, or to the verdict's out edge. It will sit in the verdict's table in a later round.

## 7. The eight-day table, registered 2026-12-18 (the arming question's proof)

Ordered by the managing session, to run after the round is merged, lean, on m1218r44b, with the forecast first. The
eight 2026 days on disk (143 to 147, 153 to 155), each day's network of record (`runs_rr17/_rap_GE9_n<day>_6`, GPS and
Galileo, BOR1 out) with the position prior at 1 mm horizontal and 2 mm up (q 0, the rate frame, no per-station list:
ge-port-rows's `vp1` of day 146; the 2026 day files hold the mean of the IGS daily solutions of days 143 to 147, from
which a day departs by 0.75 / 0.63 / 2.26 mm at the median station), the verdict and the return, in three columns a
day (`e8_make.py`, 24 networks into `runs_e8`):

- `E8_c`: the control (the prior, the verdict, the return; rule K and the pull off);
- `E8_k2`: rule K at two windows and the pull;
- `E8_k1`: rule K at one window and the pull.

The 34 user rows of record of each day run on the control, then on K at two windows, then on K at one, each only when
its products differ from the record's and from every network of the day given users before it. Graded: who is named,
by which rule (K's and the pull's namings apart), when, out how long, returned or adopted, named again; the 17
receivers by their own rows against the users of record and against the control, POHN and the receivers in thin
sectors apart; the contradicted holds (the held-link audit's rule) against the record's. Day 146 adds one sensitivity
row from disk: `SPC_vp3` (the prior at 3 mm and 6 mm).

**The desk** (`e8_desk.py`: rule K as built on the networks of record and on `SPC_vp1`; the pull on `SPC_vp1` only, the
one prior-on network on disk). No coordinate of these days is off by more than 4.8 / 1.8 / 6.5 mm, so every naming
below is false for the coordinate.

| day | rule K, one window | rule K, two windows | the pull with its floor |
| --- | --- | --- | --- |
| 143, 144, 145 | nobody (largest 0.25 to 0.27) | nobody | not on disk |
| 146 | SOLO 01:10, GUAM 01:40, SGOC 05:10; with the prior SOLO, GUAM | SGOC 05:20; with the prior nobody | nobody (largest offset SGOC 1.10 cm horizontal, LCK4 0.47 cm up) |
| 147 | MAJU 04:10 | MAJU 04:20 | not on disk |
| 153 | COCO 03:40 | COCO 03:50 | not on disk |
| 154 | WARK 03:00 | nobody | not on disk |
| 155 | LCK4 02:00 | nobody | not on disk |

**Forecast** (`R44_PLAN.md` sections 5, 5a and 5b; likely unless marked): rule K names 5 to 7 station-days at one
window and 1 to 3 at two (MAJU on day 147, COCO on day 153); the pull names nobody (a guess on the seven days without
a prior-on network); every proof ends at the held coordinate or unsettled; where nobody is named the products equal
the control's to the byte; the control is within 1 mm of the record at every receiver but POHN; WARK out on day 154 at
one window may cost CHTI up to 1 cm (a guess); about 510 user runs.

## 2026-12-18 12:00: results of round 44b (engine m1218r44b)

The four runs of section 5's forecast table (`r44b_make.py`, `runs_r44`), every exit 0; grades `out_r44b_nets.txt`
(`r44_grade.py nets_b`).

| run | forecast | result |
| --- | --- | --- |
| M3 again (`K_m3b`) | products equal to round 44's up to 05:21:00; not named at 05:21:00; named by the pull at 05:41:00 (05:51:00 possible), final, reason moving; wrong at S48 at most 2 on each out epoch, 0 otherwise; 0 elsewhere | as forecast: the products equal round 44's through the epoch of 05:21:00 and differ from 05:21:30; out by rule F 02:06:00, adopted 04:01:30 (+22.36 cm east, as round 44); out by the pull at 05:41:00 (10.13 re-birth sigmas, its second window beyond the floor), `sta_unstable` with `reason=moving;rule=pull;returned_held=0;out_edge=2;adoptions=1`; wrong 0 at S48 and 0 elsewhere (round 44: 196; with K and the pull off: 209). The pull's run-end line: 2 windows at the bar within the floors (05:11 and 05:21, offsets 1.70 and 1.89 cm), 1 named |
| two jumps (`K_e7x2b`) | rule F out at about 02:06, adopted near +20 cm east; named again by rule F at about 04:36, adopted a second time near 06:30; no `sta_unstable` | as forecast: out 02:06:00, adopted 04:04:30 (E +20.08, U -4.14 cm); out again by rule F 04:36:00, adopted 06:30:30 (E +19.88, U -4.38 cm, count 2); no `sta_unstable`; the pull named nothing (0 windows at the bar within the floors); wrong 0 at S48 and elsewhere (round 43's run without the prior: 0) |
| days 146 and 147 again (`K_v_n146b`, `K_GE9_n147b`) | products equal to round 44's to the byte | equal (sha256[:16] 03c9256086899876 and d15d06d8961910a6): the users of section 3 stand, not rerun |

M3's naming came 20 minutes after round 44's, 2 hours 20 minutes before round 44's second adoption, and at a gap of
2 cm against the 6 cm at which round 44's wrong holds began.

## 2026-12-18 12:05: round 44b's equality and suite

- **Equality** (round22-prep, `gates/merge_1218r44b_eq/EQUALITY_r44b_vs_spr.md`): m1218r44b with every key off against
  m1218spr on the 44 runs of record (`runs_spreq`): 0 runs differ (forecast 0); of 235 files that are not logs, 3
  differ in timing columns only; 4,533,791 log lines compared, all equal; every run exit 0.
- **Suite** on d2d122a (the engine's sources at 5205884 and the card's text), Debug, `scripts/unit_shards.py`, 3 shards
  (`gates/station_verdict_r44/suite_r44`): 6,820 cases in 1,013 suites, 6,713 passed, 107 skipped, 0 failed (626 s
  wall); `gnss_simulator_selftest` 99 of 99.

## 2026-12-18 13:33: the eight-day table, results (engine m1218r44b)

The 24 networks of section 7 and 476 user runs, every exit 0 (`runs_e8`); the page for the author:
`gates/station_verdict_r44/E8_TABLE_FOR_THE_AUTHOR.md`; grades `out_e8_nets.txt`, `out_e8_users.txt`,
`out_e8_holds.txt`, `out_e8_tally.txt` (`e8_grade.py`). Thin sectors: the receivers with two or fewer network stations
within 3,000 km (BADG, CHTI, KOKB, SCRZ, UTQI).

- **Named.** Rule F and the pull: nobody, in any column, on any day (the pull's windows at its bar inside the floor of
  moved: 0 to 57 a run). Rule K at two windows: MAJU on day 147 at 04:20, back at its held coordinate at 05:51. Rule K
  at one window: SOLO and GUAM (146), MAJU (147, not settled by 06:00), COCO (153), WARK (154), each back at its held
  coordinate after 54 to 80 minutes with an up offset of 1.6 to 3.4 cm; and **LCK4 (155) at 02:00, adopted at 03:06:30
  8.97 cm lower in height (E +0.3, N -0.4 cm, stated sigma 1.0 cm), a wrong adoption**: the network with LCK4 in (two
  windows) carries it 0.5 cm low under the prior, and after the adoption pulls it back up by 2.0 cm by 06:00. No
  receiver lies within 3,000 km of LCK4.
- **The 17 receivers** (272 starts a column). Against the record, POHN apart (256 starts): median 0.0 mm in each
  column, 2 starts worse by more than 2 mm (largest +2.6 mm, SCRZ), none by more than 5 mm, every day's median first
  lasting hold unchanged. Rule K and the pull against the control: at two windows 248 of 272 starts identical to the
  byte, none moved by more than 1 mm; at one window 5 by more than 1 mm, 3 by more than 5 mm (KOKB -5.5 mm, POHN
  +16.9 and -11.7 mm). POHN apart: its GPS-only start of day 146 settles at 3.33 cm in the record and 7.83 cm, never
  holding, with the prior alone (at 3 mm / 6 mm: +0.8 mm, while its GPS plus Galileo start loses 1.98 cm), a flip.
- **Contradicted holds**, eight days: record 136, control 128, rule K at two windows 130, at one window 134.
- **Forecast against result**: K at one window 6 station-days (5 to 7, shown); at two windows 1 (1 to 3; COCO on day
  153 not named); the pull nobody (as forecast); products equal to the control's wherever nobody is named (12 of 12);
  missed: "every proof ends at the held coordinate or unsettled" (LCK4 adopted).
- **The managing session's rulings (13:15)**: rule K's arming candidate is two windows; an adoption needs a horizontal
  move beyond its floor; an up-only offset is never adopted (round 44c, section below when built). Open: a real move at
  a station whose station-user's height is biased (LCK4's twice: 6.7 cm on day 146 with eight stations planted out, as
  the managing session reads it, and 9.0 cm here) is adopted with that error in its up.

## 2026-12-18 14:06: the author's decision on the eight-day table

The author read the eight-day result (the page `gates/station_verdict_r44/E8_TABLE_FOR_THE_AUTHOR.md`) and decided,
as relayed by the managing session: **"Once, with earthquakes".** The station work is armed in the reference files
once, after the earthquake response (round 46, ge-port-rows) is proven, with one rerun of the record for all of it.
The content of that arming is the page's recommendation: the position prior at 1 mm horizontal and 2 mm up, the
verdict, its return, rule K at two windows and the pull, with round 44c (an adoption needs a horizontal move). The
author's answer is about the time. Until that one question, the ledger rows of these keys stay UNVALIDATED.

Correction to the section of 13:33: the 6.7 cm at LCK4 on day 146 is ge-port-rows's measurement, not the managing
session's: proof 3 of the re-birth round (day 146 with eight stations planted wrong and taken out, engine m1218spr;
`gates/station_position_2026-12-17/spr/SPR_PROOFS.md`): LCK400IND adopted with its held coordinate 6.68 cm low
against the truth (planted +4.38 cm up); round 42 saw its height 3.6 to 5.6 cm low once opened (`ROUND42_DAY146.md`).

## 2026-12-18 14:55: round 44c, an adoption needs a horizontal move (engine m1218r44c)

The managing session's ruling of 13:15 after the eight-day table: an offset with the horizontal inside its floor
(2 cm) is never adopted, whatever its up; the station returns at its held coordinate and the return is counted
antenna-like. Code 91e85ac (`stationUserMoveOf`, `StationUserMove{adopt, up_only}`: the one definition of the floors,
`stationPastMovedFloors`, read with the horizontal part required; the pull's reading unchanged; the antenna-like count
kept whenever the return is on, event `sta_antenna_like` with `at=held`, report line ANTENNA-LIKE; `kAntennaLikeUpM`
deleted; the ledger row of `network.station_verdict_return`), merged with int 9af42de (round 45) as 7988333. Engine
`gnss_processor_m1218r44c.exe` (7988333, sha256[:16] 6a5456bee9765da6). Forecasts: `R44_PLAN.md` section 6, written
before the runs.

| check | forecast | result |
| --- | --- | --- |
| unit cases | an up-only 9 cm (and LCK4's offset) returned, not adopted; 20 cm horizontal with 5 cm up adopted | 333 of 333 filtered Debug cases pass |
| `C_k1_n155_6` (day 155, rule K at one window) | products equal to `E8_k1_n155`'s up to 03:06:30; LCK4 returns at its held coordinate at 03:06:30 with `sta_antenna_like`; named again before 06:00: even odds | as forecast: the products equal through the epoch of 03:06:30 and differ from 03:07:00; LCK4 returned at its held coordinate at 03:06:30 (offset E +0.32, N -0.40, U -8.97 cm, sigma U 1.0 cm), `sta_antenna_like` at=held; not named again by 06:00 (no rule K naming after the return) |
| `C_e7_s48_sim_6`, `C_m1_s48_sim_6` (round 43's e7 and M1) | adopted as round 43; products equal to round 43's (likely) | adopted at 04:04:30 (E +20.10, U -4.15 cm) and 04:05:30 (E +20.15, U -3.99 cm); products equal to round 43's to the byte; 0 wrong held link-epochs |
| equality (round22-prep, every key off, against m1218r45) | 0 differ | 44 runs, 0 differ; 4,533,793 log lines equal (`gates/merge_1218r44c_eq/EQUALITY_r44c_vs_r45.md`) |
| suite on 5d95ceb (Debug, 3 shards) | 0 failed | 6,843 cases in 1,017 suites: 6,736 passed, 107 skipped, 0 failed (512 s); `gnss_simulator_selftest` 99 of 99 |

Open (text only): the RETURNED report line of an up-only return still ends "under the floors"; the ANTENNA-LIKE line
that follows it gives the reading. A later build corrects the RETURNED line. Open (as ruled): a real move at a station
whose station-user's height is biased (LCK4) is adopted with that error in its up once its horizontal qualifies.

## 2026-12-18: rule V, the rule of the station's own noise (round 47, built default off)

The managing session's ruling of 2026-12-18 (16:2x), after the desk page `gates/station_verdict_r44/RULE_V_DESK.md`
(sections 1 to 7.1) and the 24-hour field day (`runs_r44/_rap_E24_k2_n153_24`). Key `network.station_verdict_variance`,
default off, ledger row UNVALIDATED.

The rule reads the network variance ratio the verdict already measures (each station's mean w v^2 in the network's
post-fit rows over windows of 30 minutes, code and phase apart, against the median of the station's own first four
windows). A read window with the phase ratio at 4 or more and the code ratio at 5 or more counts; the second of two
such windows in a row takes the station out at the epoch that closes it, by the verdict's out edge, with the return's
proof after it. A station out has its open window dropped, so rows from before its out edge are never read; an
adoption starts the station's reference again. Named again by rule V after a return at its held coordinate, the
station stays out to the end (`sta_named_again`), as with rule K. Counters and events follow rule K's; the shield of
the earthquake response withholds its out edge as it does rule K's. The rule needs the return and a post-fit trace
(the rows are formed only with one); the loader refuses it without them.

The numbers behind the bars, from the desk: on the simulator's tenfold-noise case the smallest fault factor named at
(4, 5) over two windows is 6.4 against the engine's reference; the 2026 field days stay a factor 2.10 to 2.18 below
the bars over 2,569 pairs of windows (six hours each), and 2.96 over the 24-hour day 153 (no window and no pair at
both bars, five network-wide gaps included). Phase alone at 7.5 would have named CUSV00THA on day 153 (19.6). The
first-four reference held the day (phase medians by quarter 1.14 to 1.19); a trailing reference gave the smaller
margin (2.26).

Proofs after the build (the managing session's list): the simulator's case d with rule V on (forecast: named at the
close of its second noisy window, out, kept out by the return's variance test, 0 wrong held link-epochs at S48 from
the out edge) and c2 with rules V and K on (forecast: rule K names the station; rule V adds nothing).

## 2026-12-18: a network-wide gap is a start for the verdict (round 47, part of the verdict, no key)

The managing session's ruling of 2026-12-18, after the 24-hour field day (`runs_r44/_rap_E24_k2_n153_24`): the
network stopped five times (the clock datum station's file gaps, 17 to 62 minutes), and 14 of the day's 15 out edges
fell at a gap's end or within 94 minutes of one, none of them a moved station. When the network's epochs resume after
a gap longer than rule F's start guard (600 s, the time since the last epoch the verdict read), the verdict starts
again as at the run's first epoch:

- each station not out starts again: rule F's guard runs anew from its next sweep, a suspect station is cleared
  (`sta_cleared`, cause verdict_restart), and the counts of rule K, the pull and rule V start again;
- rule K's and the pull's windows start at the gap's end and count their first windows of rows anew;
- the network variance ratio drops every open window (rows from before the gap are not read with rows after it) and
  keeps every station's reference;
- a station out stays out and its station-user goes on; its settle limit does not count the gap (`gap_s`);
- one event (`verdict_restart`, with the gap's length), counters, and a run-end line in a run with such a gap.

The gap is measured from the verdict's own last epoch, so an epoch whose solve was skipped counts as part of the gap.
A warm resume is not such a gap: the verdict's first epoch after it has no previous one. Unit cases:
`tests/network/test_network_station_verdict_restart.cpp`. Proof after round 47's build: the 24-hour day again
(forecast in the managing session's request: 0 to 2 out edges).

## 2026-12-21: the way back of a station out for good (round 48, written, not built)

Design `gates/station_verdict_r44/WAY_BACK_DESIGN.md` (accepted by the managing session on 2026-12-18), build plan and
forecasts `gates/station_verdict_r44/R48_PLAN.md`. Branch `qc/verdict-way-back-2026-12-21` from round 47's tip
4a46963: b157344 (the retry) and f5b52ea (the operator's commands). Every key default off, ledger rows UNVALIDATED.

The verdict's return gives a station out one proof. A station that does not settle, that is named again after its
return, that goes out for the third time or that the pull names after a return is out to the end of the run, and a
service that does not end never reaches that end.

- **The retry** (`network.station_verdict_retry`, first wait `network.station_verdict_retry_s`, 86,400 s): a final edge
  sets a wait; after it, at the station's first epoch with data, the return's proof runs again under its own bars. A
  failed retry (not settled, or out again by any rule within a day of the return) doubles the wait. After the third in
  a row the station is reported once (`sta_abandoned`) and stays out. A station in for a day after a return starts over
  (`sta_proven`). The out edges that make a station unstable are those of the last 7 days, not of the run. The settle
  limit counts from the station-user's start, not from the out edge.
- **The operator's commands** (`network.station_verdict_commands`, a file read while the network runs):
  `number,out,STATION` takes a station out until the operator's return, with no proof and no retry;
  `number,return,STATION[,x,y,z]` starts a proof, never a return at once, after setting the held coordinate when one is
  given. A move the data contradict is adopted at the learned position and said (`operator=contradicted`). An optional
  `at=<GPS seconds>` applies a command at a set time, so a run on stored data repeats.
- **A warm resume**: the waits, the failed retries, the last out edges, the last command and a coordinate the operator
  gave cross it in the station memory. A proof under way starts again with its full limit. The windows of rule K, the
  pull and rule V start again at the resume; the run says so once (`verdict_windows_restarted`).

The step runs around the verdict's own: before the return's step (the retries due, the stations proven) and after the
verdict's (this epoch's final edges, whatever wrote them). The verdict and the return keep every edge they own.
Unit cases: `tests/network/test_network_station_way_back.cpp`, `tests/network/test_network_station_commands.cpp`.

## 2026-12-21: round 47's proofs (rule V, and the start at a network-wide gap)

Engine `gnss_processor_m1218r47.exe` (sha256[:16] b8ceba27e615d0b5, the sources at 4a46963). Runs
`D:/GnssProcessorSupport/runs_r47p/`, every run exit 0. The forecasts were written before the runs
(`gates/station_verdict_r44/R47_REBASE_NOTES.md`); graders `r47p_grade.py`, `e24_cost.py`, `e24_user.py`.

**The simulator (6 hours, S48 with ten times its noise in case d, a coordinate wrong by a decimetre in case c2).** All
three as forecast; no other station named, no wrong integer at another station.

| run | rules | S48 out | wrong held link-epochs at S48 | after |
| --- | --- | --- | --- | --- |
| `V_d` | V | 03:31:00, rule V (phase 8.75, code 19.10 times its reference, second window in a row) | 0 (511 without rule V) | out at the run's end; for 55 epochs the return's variance test was the only bar it failed |
| `V_c2` | V, K at one window | 02:21:00, rule K; rule V names nothing | 16, all before the out edge | unsettled at 05:21:00; products byte-equal to round 44's run |
| `V_c2p` | V, K at two windows, the pull, the position prior | 02:31:00, rule K; rule V names nothing | 76, all before the out edge | unsettled at 05:31:00 |

**2026 day 153, 24 hours, 54 stations.** One engine and one posture for the second and third columns; the first is round
44c's run, before the start was built. Held rows and the user's errors are over the epochs all three share (2,504 and
2,510); the user is the built-in WTZZ00DEU, from hour 2.

| | without the start | with the start | with the start, `network.epoch_schedule` union |
| --- | --- | --- | --- |
| epochs processed | 2,510 | 2,510 | 2,880 (2,858 emitted, 22 withheld) |
| out edges | 15 | **18** (forecast 5 to 10) | 3 (forecast 0 to 4) |
| within the 10-minute guard of a gap's end | 8 | 0 | no gap |
| station-hours out | 155.1 | 122.7 | 16.5 |
| ring-fix rows held | 1,131,291 | 1,141,835 | 1,426,955 |
| user, horizontal and up RMS | 10.0, 8.4 cm | 10.3, 9.0 cm | 0.8, 2.9 cm |

- **The start does what it was built for and is not enough.** The eight out edges at a gap's end are gone. All 18 that
  remain fall after the guard has run out, and 16 of them 80 to 150 minutes after a gap, as soon as rule K reads again
  (six windows with rows, two windows in a row). Nine of the 18 edges ended in a return at the held
  coordinate.
- **Why rule K names them.** Its six-window wait stands for a network that has converged. At the run's first epoch the
  median share of rows refused for fraction is 0 within 50 minutes. After the 62-minute gap it is still 0.13 to 0.17 at
  110 minutes, when the next gap comes; after the last gap it reaches 0 only at 150 minutes. While the median is above
  0 the shares spread, and healthy stations pass it by 0.3.
- **A cure read at the desk, not built.** After a gap, rule K's six windows are counted from the first window whose
  median share is 0. On this run's trace: 1 name (HKSL00HKG 21:56) against 20 for the rule as built (the engine named
  17, since a station out has no rows). The count stays 1 for a median bar from 0 to 0.05 and is 3 at 0.10. The price:
  rule K reads 77 of the 129 windows, not 98, and none from 07:16 to 16:46, through the five gaps (rule F, rule V and
  the pull read on). First order, and one day only.
- **With the union schedule the start never fires** and the day has 3 out edges, all rule K's: WARK00NZL 07:50 (4 of its
  11 satellites refused; back at its held coordinate at 08:40, most likely a false name), CUSV00THA 09:10 (its phase
  variance 21 times its own reference, unsettled at 12:10) and GUAM00GUM 23:10 (out at the run's end).
- **Not the verdict's, found in the union run:** VOIM00MDG was refused for rank at 06:30:00 and returned at 06:32:30
  with its receiver phase bias column parked; from 06:33:00 the observability gate withheld 22 epochs ("observed 1,
  declared 2"), and the user was 0.73 m off at 06:40:30 and under 0.10 m from 06:53:30. No station was out by the
  verdict. The shared epochs of the table do not contain this span (the other two runs were stopped at that hour); over all its
  epochs from hour 2 the union run's user has 2.1 cm horizontal and 3.2 cm up RMS, 19 epochs over 10 cm.
  Handed to card ESU's owner.
- **Two events share a name:** `sta_returned` is written by the verdict's return (`out_since=`) and by the station
  entry code's return from a rank refusal (`refused_at=`). `out_edges.py` and `e24_cost.py` now tell them apart; the
  fates given above and in the earlier tables checked (day 153, `runs_e8` days 154 and 155) do not change.

## 2026-12-21: rule K's start and the planted out-and-back station (round 48, written, not built)

Both ordered by the managing session after the section above. Branch `qc/verdict-way-back-2026-12-21`. No key is new:
the first is part of `network.station_verdict_fraction`, the second of `network.station_verdict_plant`.

**Rule K reads once the network is fit to be read.** One rule for every start, the run's first epoch and the end of a
network-wide gap alike. The ordered wording was: the six windows are counted from the first window whose median share is
0. Read literally it changes nothing: in a start's first window no link can be decided, every row waits, and the median
share is 0 there on every bed. **Definition (the managing session's ruling, 2026-12-21): the network is fit in a window
when the median share of ring-fix rows refused for fraction is 0 and the median station holds at least half of its
rows.** The bar of a half stands in a wide margin: the median share held is 0.00 to 0.29 in a start's first window and
0.70 to 0.89 in the first fit window, on every bed read. Two forms of the wait were read at the desk beside the rule as
built:

- **H:** a station's six windows with rows are counted from the first fit window.
- **M:** the six windows are counted as before, and a window is read only after a fit one.

Rule K at two windows in a row, from the ring-fix traces of finished runs. **This is a first-order desk reading until the
runs of round 48's build:** the rows of a station out are missing, and what a naming changes afterwards is not in it.

| bed | as built in round 47 | H | M |
| --- | --- | --- | --- |
| eight six-hour field days, no verdict | SGOC 146 05:20, MAJU 147 04:20, COCO 153 03:50 | the same | the same |
| days 146, 147, 153 with the verdict and the position prior | MAJU 147 04:20 | the same | the same |
| day 147, 24 h | MAJU 04:20, COCO 10:20 | the same | the same |
| day 153, 24 h, union schedule | WARK, CUSV, GUAM | the same | the same |
| day 153, 24 h, five gaps | 20 names | HKSL 21:56 | REYK 12:06, HKSL 21:56 |
| GPS-only days 146, 147 | LCK4 146 01:20, SGOC 146, GUAM 147 01:40, MAJU 147 | SGOC 146, MAJU 147 | SGOC 146, GUAM 147 01:40, MAJU 147 |
| simulator case c2 (a 1 ms step on S48's codes, a true fault) | S48 02:31 | S48 03:01 | S48 02:31 |

The first fit window closes 50 to 60 minutes after the start on the eight days, at 01:41 on the simulator (70 minutes
from its first epoch) and at 01:00 to 01:20 with GPS alone.

**The price is time in which rule K reads nothing.** On day 153 with its five gaps (129 windows; station-windows with
rows 5,916):

| | as built in round 47 | H | M |
| --- | --- | --- | --- |
| station-windows not read | 1,464 | 2,524 | 2,067 |
| first window read after each start (00:00, 07:16, 09:16, 10:46, 12:31, 13:16) | 01:00, 08:16, none, 11:46, none, 14:16 | 01:40, none, none, none, none, 16:36 | 01:00, none, none, 11:46, none, 15:46 |

Under H rule K reads nothing from 07:16 to 16:36, under M nothing from 07:16 to 11:46 and from 12:31 to 15:46. On a day
without a gap M costs nothing (355 station-windows not read, as before) and H 40 minutes at the start (571). Rules F
and V and the pull read on in every form. In case c2 the 30 minutes of H are 279 more wrong held link-epochs at S48
(71 before 02:31, 350 before 03:01, in the run where nothing takes the station out).

**M is ruled (the managing session, 2026-12-21) and is what is written.** A real fault named on time outweighs one false
name on a day whose five network stops the union schedule removes. H is one constant away
(`StationVerdictRule::kFitWindowsBefore`, 1 for M, 6 for H).

**The runs that settle it** (forecasts in `gates/station_verdict_r44/R48_PLAN.md` section 10): day 153 with its five gaps
again (REYK 12:06 and HKSL 21:56), case c2 in the armed posture (S48 02:31), and the eight days and day 147 for 24 hours
(unchanged).

**The blind time is telemetry.** Event `verdict_k_reads` once after each start, at the close of the first window rule K
reads: the start, the fit window, the window read, the stations read and the seconds between. The run-end report splits
the station-windows not read into a station's own first six and those past them with the network not fit, and gives the
windows and minutes in which no station was read, the times it began to read, and the starts that ended before it did.

**The planted out-and-back station** ("STATION@out@back"). Two failures of the plant as built in round 44: a station
planted out was under proof like any other, so its station-user could settle and return it before its planted time; and
when that proof had not settled after three hours the station was final, and the planted time was never read. Now a
station is out by the operator's word until its return time: no station-user, no settle limit. At that time its proof
starts (event `sta_back`, action `prove`), and it returns through it like any other, with its three hours counted from
there. The return at once, cold, at the station's own birth sigma is gone with it: every return goes through the proof.
Card [SPC](../network-vehicle/SPC-STATION-POSITION-CONSTRAINT.md) section 15 built that return for its case RQ6b, which
has not been run; under this rule RQ6b cannot be, as the station would be out for the length of a proof. A plant without
a return time is unchanged. A warm resume keeps the station out and reads its return time from the key again (it was
lost before). Not covered: without `network.station_verdict_retry` the settle limit of a proof already started counts
from the out edge after a warm resume, so a proof under way at the snapshot can end early.

**Unit cases, none run yet.** `test_network_station_verdict_fraction.cpp` (the fit of one window; nobody named while
the network is not fit, however far a station stands out; the counters and the report), `..._restart.cpp` (the same rule
after a gap; a start that ends unread), `..._back.cpp` (no station-user before the time though data arrive; the proof
starts at it with its full limit; the resume).

**Correction to the section above, 2026-12-21.** Case c2 is described there as a coordinate wrong by a decimetre. It is
a 1 ms step on every code of S48 from 02:00, the phase untouched (`network.inject`, kind `code_step`, 299,792.458 m), as
card SVD defines it. The numbers of that table are c2's and stand.
