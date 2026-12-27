# SVD3: the up check at a station's return, and the proof that goes on once (continuation of card SVD2)

**STATUS**

- **id:** SVD3
- **topic:** raim-qc
- **status:** open
- **summary:** Continuation of card [SVD2](SVD2-STATION-VERDICT-RULES-K-AND-PULL.md) at the 60 KB bar, from round 50b.
  Two changes to the return of a station the verdict took out. The up check: a proof whose height differs from the held
  coordinate by more than 5 cm is reported with both heights, and an operator's coordinate it contradicts is refused
  until the operator confirms it. The extension: a proof that reaches its 180 minutes failing on the up sigma alone
  goes on once. Both are in `int/2026-12-01` since round 50b (4e04914), default off; the six proofs on that round's engine are
  read and nothing in them counts against the package. The ninth and tenth parts hold two readings beyond the package: the
  first run of card SVD2's retry on a 2026 day, and whether the proof's stated sigma is honest. The eleventh part adds a
  third key: a station whose three retries failed is tried again without end. The fourteenth and fifteenth parts state the
  levels of two bars: the up check's 5 cm, and rule V of card SVD2.
- **dates in the text:** 2026-12-21 (the two rulings, the desk table, the two forecasts; second part: the rulings on
  the desk table, the code, the two runs; third part: the orders on report 02; sixth part: the six proofs, and the
  simulated earthquake with all of list A)
- **knobs / posture:** new, default off: `network.station_verdict_up_check` (the up check),
  `network.station_verdict_up_bar_m` (its bar, 0.05), `network.station_verdict_extend_s` (the extension, seconds, 0;
  3,600 proposed) and `network.station_verdict_retry_every_s` (the tries without end, seconds, 0; 86,400 proposed). No reference file armed (arming is the author's).
- **code:** branch `qc/verdict-up-at-return-2026-12-21` from `int/2026-12-01` at c99405b, worktree
  `D:/GnssProcessorSupport/worktrees/verdict`. It rides in integration round 50b.
- **run dirs:** `D:/GnssProcessorSupport/runs_r50v/` and `runs_msk/` (engine of record
  `gnss_processor_m1221r49_eq.exe`, sha256[:16] c916f7da4d8d11e0); `runs_r50bp/` (the proofs, for round 50b's engine).
- **source:** the managing session's two rulings of 2026-12-21. Gate folder
  `D:/GnssProcessorSupport/gates/station_verdict_r44/`: `UP_AT_RETURN_DESK.md` (tools `up_at_return.py`,
  `up_bar_desk.py`), `R50V_FORECASTS.md`, maker `r50v_make.py`.

**Outcome.** Open: both changes are built, default off, and their six proofs came out as forecast but for one height by 0.3 mm
and one error of the forecast itself. Without the up check, a station returned at an operator's height 8
cm too high is named by the pull after 3 h 48 min and cycles (run `_rap_W5c24`). The bar is 5 cm: 0 of 30 proofs at
stations with a right coordinate lie above it (LCK4 apart), the one wrong height on record does. An operator's
coordinate past it is refused until the operator confirms it; a station's own is only reported. With 19 stations out at
once, five proofs missed the up sigma's bar at 180 minutes by 0.01 to 0.11 cm and needed 0.5 to 22 minutes more: 3,600 s
is proposed for the extension. A 10 degree mask for the station-user is not built: on 30 observed proofs it settles
sooner by 8 minutes in the median, no worse in place, and loses one healthy station at its limit. The retry with a
wait of two hours brought a station out by a false alarm back after 6.4 hours instead of 14.8 (day 153); its arming is
before the author. The tries without end are built, default off, and came out as forecast in three simulator days.
Written as a test, the up check's 5 cm is a level of 1 %, and none of the 30 observed proofs changes. Rule V names nobody in
626 station-days without a fault: under 0.48 % a station-day. Rule K's names do not come from the wet delay's rate, and
a station that returns leaves the frame set until a restart: the rejoin is ruled, its test is built, and nothing calls it (sixteenth part).

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The up check at the return (ruling 1)

**The problem.** Run W5c of round 48 (card SVD2, "round 48's proofs"): an operator returned S48 with a coordinate 8 cm
too high. The proof found the station 7.22 cm lower, with nothing across. An up-only offset is never adopted (round 44c),
so the station came back 8 cm high, and one measure-only event (`sta_antenna_like`) was the only word on it.

**The desk table.** 149 return and adoption events on disk, 77 separate proofs. The scatter is of the proof's height less
the true one:

| proofs with a right coordinate | n | RMS | largest |
| --- | --- | --- | --- |
| observed days, 22 stations, LCK4 apart | 30 | 1.77 cm | 3.80 cm |
| simulator, one fault in the network | 10 | 1.42 cm | 2.15 cm |
| simulator, an earthquake at 20 stations | 34 | 2.88 cm | 6.33 cm |
| LCK4 (days 146, 153, 155) | 3 | 6.83 cm | 8.97 cm |

The stated up sigma is 0.79 to 1.00 cm at every return, since the settle rule ends the proof at 1.0 cm; it understates
the scatter by a factor of 1.9 and cannot sharpen the bar.

**The bar: 5 cm** on the absolute up difference (`StationUserRule::kUpCheckM`), and three stated sigmas as for every
floor of the return. Level 0.46 % on a normal null of 1.77 cm, 3.4 % at that value's upper 95 % bound; 1.32 times the
largest healthy proof; W5c's difference is 1.44 times the bar. The power against an 8 cm error, 96 %, is computed: only
one wrong operator's height is on record.

**The rule** (`network.station_verdict_up_check`, needs the verdict and its return). At a settled proof with no
horizontal move and an up difference over the bar:

- **A coordinate the operator gave for this proof is refused.** The station stays out, final reason
  `operator_refused`, event `sta_operator_refused` with the held and the proven height. No retry is set: the question is
  the operator's. A `return` with another coordinate is proven against that one. A `return` without a coordinate is the
  operator's second word for the coordinate already given: the station is proven again, comes back at it, and the
  difference is reported.
- **Any other held coordinate: the station comes back as without the key**, with a report line and the event
  `sta_up_contradicted` (measure only) with both heights.

A horizontal move is adopted whole as before, and an up-only offset is never adopted.

**What the refusal costs.** At a station like LCK4, whose station-user settles 4 to 9 cm low, a right surveyed height is
refused at first. That is 1 of the 23 stations with a proof on the observed days. The report names both heights and says
that either can be the wrong one.

## 2. The proof that goes on once (ruling 2)

**The problem.** The up sigma's bar sets the proof's length (card SVD2, "the proof's length and its limit"). With 19
stations out at one epoch (run RQ7), 5 of the 6 that had not settled at 180 minutes failed on the up sigma alone.

**The rule** (`network.station_verdict_extend_s`, seconds, default 0, needs the return). At the settle limit, a proof
whose last epoch failed the stated sigma's bar only, with east and north inside their bars, goes on for this many seconds
more, once (event `sta_proof_extended` with the sigma). Any other bar failing ends the proof as before. The value is read
from the run below, not assumed.

**A correction to card SVD2.** That section and the state file say that `network.trace_station_return` carries a
station-user's sigma. It does not: it writes how a returning station's carried rows were routed (`epochs_absent`, `rows`,
`exact`, `scalar`, `fallback`, `absent_updates`). No output of the network carries that sigma before a proof settles. It
is read here from still users that replay the run's own products in the engine's form of a station-user.

## 3. The two runs before the code, and their forecasts

Forecasts in full: `gates/station_verdict_r44/R50V_FORECASTS.md`, written before either run. Bed:
`simnet60_quiet_col_24h` (synthetic, dated 2024 day 129).

1. **W5c for 24 hours** (`_rap_W5c24`). Forecast: the pull names S48 again at about 12:31 (range 11:11 to 17:11) with an
   up offset of 4.8 to 5.5 cm; the station waits 2 hours, returns at the same wrong height at about 16:30, and is named
   again near 20:30.
2. **RQ7 with 25 still users** (`_rap_RQ7t`, `_rap_RQ7u15_*`, `_rap_RQ7u10_*`). Forecast: the five stand at 1.01 to
   1.12 cm at 180 minutes and need 2 to 35 minutes more.

## 4. The proofs after the build (round 50b)

1. Keys off: the round's equality, products and events.
2. W5c with `network.station_verdict_up_check`: S48 refused at 08:32:30 with both heights, out to the end; W5a and W5b
   (a right coordinate, and one wrong across) as without the key.
3. A station's own coordinate: LCK4 on 2026 day 155 returns at the same epoch as without the key, with the report.
4. RQ7 with `network.station_verdict_extend_s` at the value read from run 2 above.

## 2026-12-21, second part: the rulings on the desk table, the code, and the two runs

### The rulings (`gates/week_1221/orders/verdict-up_01_reply.md`)

They replace two points of section 1 above.

1. **The bar is a key**, `network.station_verdict_up_bar_m` (m, default 0.05), beside the switch.
2. **A refusal is never a dead end, and only the operator's word ends it.** The command file had no confirmed form; it has
   one now: `<number>,return,<STATION>,<x>,<y>,<z>,confirmed[,at=...]`. The coordinate that was refused, given again (the
   same to 1 mm) with that word, is taken: event `sta_operator_confirmed`, the station is proven once more and returns at
   it, the difference reported. A confirmation of another coordinate, or with none refused, is refused itself. The
   `return` without a coordinate is no longer a second word: it leaves the coordinate under test.
3. The refusal's line names both heights, the bar and the number of stations out, and says that the station's own proof is
   one of the two that can be wrong. The event carries the same (`stations_out=`).

**Why the count of stations out is in the line.** With 20 stations out at once, 3 of 34 proofs had a height wrong by more
than 5 cm (section 1's third row). A coordinate given while many stations are out can be refused wrongly. No extra rule
was made for it: the count and the confirmed form are the answer.

**The limits of the desk table.** One wrong operator's height is on record. The healthy proofs are the stations that were
taken out, not a random draw. The truth on the observed days is the network's own coordinate.

**At LCK4** the report line will come at two of three returns with the coordinate right. It is information on that
station's height bias, not a fault.

### The code (commit 63552d4, not built)

Three keys, all off by default. The rules and counters are in `network/qc/StationReturnChecks`; each edge writes its line
into the verdict's own run-end report. A confirmed coordinate is proven again before the station returns, as every `return`
is: the proof then tests the station's data, not its height, and costs the operator one more proof (1.5 to 3 hours). The
refusal crosses a warm resume. Checked: `cl /Zs` on 15 sources, 11 of them in their final state (the commit's
message says 17, a miscount), the epoch lint, the entity verifier, the reference files' verify. Not checked: no unit case has run and nothing is built (integration round 50b).

### Run 1: W5c for 24 hours (`_rap_W5c24`)

The pull does name S48 again, and the station cycles.

| what | forecast | seen |
| --- | --- | --- |
| the edges to 09:30:30 | as in W5c | the same epochs (values differ in the sixth decimal: engines m1221r48 and m1221r49) |
| the pull names S48 again | about 12:31 (11:11 to 17:11) | 12:21:00, 3 h 48 min after its return, pull 5.04 |
| its up offset then | -4.8 to -5.5 cm | -4.89 cm |
| the edge | reason moving, retry after 7,200 s | the same; retry at 14:21:00 |
| its second return | about 16:30, up -6.6 to -9.4 cm | 16:22:30, up -7.65 cm, at the operator's height again |
| named a second time | near 20:30, then a wait of 14,400 s | 20:31:00, pull 5.29, up -5.26 cm; then a wait of 14,400 s, past the run's end |
| wrong held link-epochs | 0 | 0 of 1,757,149 (the run's own truth audit) |

So without the up check a wrong operator's height costs a cycle: about 3.8 and then 4.1 hours in the network 8 cm high, then out
for a wait and a proof. The pull is the only rule that names it, and the station comes back at the same wrong height each
time, since an up-only offset is never adopted. With the up check the first return is refused and there is no cycle.

### Run 2: RQ7 with 25 still users (`_rap_RQ7t`, `_rap_RQ7u15_*`, `_rap_RQ7u10_*`)

**The check first.** RQ7t repeats RQ7's station events line for line. Of the 13 stations that settled in the network, 12
replays settle 0 to 1.5 minutes early and S58 7.0 minutes early. The cause is the trace's resolution: it writes the sigma
to 0.01 cm, so a bar reads as met up to 0.005 cm early, and S58's north sigma lay at 0.30 cm, on its bar, for 15 minutes.
Read with each sigma bar 0.01 cm tighter as the late bound, the network's own minute lies between the two bounds at 13 of
13. The minutes below carry both bounds.

| station | fails at 180 min | up sigma at 180 min | minutes more, 15 degree mask | settles at a 10 degree mask |
| --- | --- | --- | --- | --- |
| S35 | up sigma | 1.01 cm | 0.5 to 1.0 | 115 min |
| S32 | up sigma | 1.05 cm | 5.5 | 116 to 118 min |
| S19 | up sigma | 1.06 cm | 16.5 to 20.0 | 108 to 111 min |
| S27 | up sigma | 1.06 cm | 17.0 to 20.5 | 130 to 132 min |
| S45 | up sigma | 1.11 cm | 22.0 | 116 to 118 min |
| S48 | steady (its sigma 0.99 cm) | 0.99 cm | 5.0 | 92 to 96 min |

Against the forecast: the sigmas (1.01 to 1.12 cm) and the range of minutes (2 to 35) hold but for S35's half minute; the
median was forecast at 10 minutes and is 16.5 to 20.

**The extension's value: 3,600 s** is proposed for `network.station_verdict_extend_s`; the default stays 0. It covers the
five 2.7 times over; 1,800 s would cover them with 8 minutes to spare. The proof ends as soon as it settles, so the longer
value costs nothing at a station that settles. S48 is not extended under the rule: its steady bar failed.

**The heights the five would return with**: +2.0 (S32), +3.7 (S35), -0.3 (S19), -2.9 (S27) and -2.1 cm (S45) from the truth.
Each is under the 5 cm bar. S48 settles 7.9 cm too high, at either mask.

**The mask (a finding, nothing changed).** The engine's station-user takes the network's 15 degree mask; the users run at
10. At 10 degrees the six settle 65 to 94 minutes sooner, all inside the 180. The forecast (60 to 110 minutes) was too
short at three of them. Their heights at the settle are no worse: RMS 3.8 cm against 3.9 at 15 degrees, the horizontal 1.0
cm at both. Six stations in one simulated event, without multipath, do not decide a mask: it needs its own key and an
observed day.

### The proofs after the build, added to section 4

5. W5c with the up check and a third command: refused at 08:32:30, the same coordinate confirmed at 09:00, back about 1
   h 50 min later at the operator's height with the difference reported.
6. RQ7 with the extension at 3,600 s: S19, S27, S32, S35 and S45 back 0.5 to 22 minutes past the limit, S48 unsettled as
   before.

## 2026-12-21, third part: the orders on report 02

### The rulings

- **A confirmed coordinate is proven again before the station returns: kept.** Its cost stays as stated above, 1.5 to 3
  hours between the confirmation and the return.
- **The station entry's event is renamed** (below), **the mask becomes an item of its own** (below), and the proofs of
  section 4 are made ready before round 50b's build (below).

### Open row, proposed and not built: the station-user kept running after a refusal

After a refusal the station-user is stopped, and a confirmation starts a new one from nothing. Kept running, it would
still carry its proof when the operator confirms, and the station could return at the next epoch at which that live proof
stands: every bar of the settle met at that epoch, on the same offset. The cost of 1.5 to 3 hours would fall to one epoch
in the usual case. What it needs: a station-user that outlives its own verdict (a new state beside proving and waiting),
its limit (how long it runs without a confirmation, since each one costs a user's epoch), and a rule for a proof that no
longer stands when the confirmation comes. Not built: no refusal has occurred outside the simulator.

### The station entry's event is `sta_entry_returned`

Two events shared the name `sta_returned`: the verdict's return after a proof and the station entry's return after a rank
refusal (`refused_at=` in its detail). The second is renamed, in commit 4e4af4a alone, so that it can be reverted alone.

- **Forecast for round 50b's equality: 0 changed lines in each of the 47 runs of `runs_r49eq`.** Four of them write
  `network_events.csv` (`_rap_C2`, `_rap_ESoff_GE9_n153_0612`, `_rap_ESoff_GE9_simcut_6`, `_rap_a_BA8N_n146_6`), none with
  a return after a rank refusal; the other 43 are replays without that file. The equality can therefore not show the new
  name. Proof `L155` below does: its kept run has one such line (URUM00CHN at 357,360).
- **Readers:** none by name in `scripts/`, `pyviz/`, netview or the tests. Graders under
  `D:/GnssProcessorSupport/gates/` that read the station entry's line by the old name, for a run of round 50b or later:
  `epoch_schedule_2026-12-18/withheld/scan_rank_returns.py` and `wh_grade.py`, `station_position_2026-12-17/spr/spr_read.py`,
  `merge_1221r49/station_events.py` and `r49i_grade.py`.

### The proofs of section 4, ready

Arms in `runs_r50bp/`, maker `r50b_proofs_make.py` (its `queue EXE` files them as three one-slot batches, priority 04), forecasts
`R50B_PROOFS_FORECAST.md`; both in the gate folder. Each arm is a copy of a kept run with only the listed keys changed,
checked key by key.

| arm | base | what it proves |
| --- | --- | --- |
| `W5cr` | W5c, 11 hours | refused at 08:32:30, the same coordinate confirmed at 09:00:00, back about 10:50 |
| `W5ar` | W5a | the right coordinate: unchanged |
| `W5br` | W5b | a coordinate wrong across: adopted, unchanged |
| `L155` | 2026 day 155, LCK400IND out by rule K | a station's own coordinate: reported, products unchanged |
| `L155c` | the same, without the key | the control: the kept run is older than the rule that an up-only offset is not adopted |
| `RQ7x` | RQ7 | the extension at 3,600 s: five stations back 0.5 to 22 minutes past the limit |

### The mask, 10 degrees against 15, on observed days

Ordered as an item of its own: the 33 observed proofs of the desk table (30 at 22 stations with a right coordinate, 3 at
LCK4; 2026 days 146, 147, 153, 154 and 155) replayed at both masks, 66 still users on the engine of record. Forecast and
decision rule, written before the runs: `MASK_FORECAST.md` in the gate folder. The simulator's replays did not read the
proof's variance ratios; these do.

**Read, 2026-12-21** (68 runs, exit 0; `mask_grade.py`, `mask_bars.py`, `mask_why.py`, `mask_proofs.csv`). The check
first: the network's own settle minute lies within the 15 degree replay's bounds at 33 of 33, the up offset within 0.14 cm.

| the 30 healthy proofs | 15 degrees | 10 degrees | forecast at 10 |
| --- | --- | --- | --- |
| minutes to settle, median (all 33) | 73.5 | 63.0 | 50 (42 to 60) |
| paired change, median | | -8.0 (95 %: -17.0 to -4.2) | -22 (-12 to -30) |
| paired change, mean | | -4.1 (95 %: -14.8 to +7.9) | |
| sooner, same, later | | 22, 5, 3 | 29 of 33 sooner; 25 of 33 found |
| up error, RMS and largest | 1.75 and 3.80 cm | 1.52 and 3.49 cm | 1.9 cm |
| RMS(10) - RMS(15), up | | 95 %: -0.57 to +0.10 cm | |
| horizontal error, RMS and largest | 0.79 and 1.99 cm | 0.75 and 1.46 cm | 0.9 cm |
| held back by the variance ratios alone | 0 | 0 | 1 |
| unsettled at the 180 minutes | 0 | 1 (HKSL) | 0 |

(The null of 1.77 cm in the desk table is the network's own events; 1.75 is their replays' with the same truth.)

**LCK400IND, apart**: 67.5 to 55.0, 100.0 to 77.5 and 65.0 to 60.0 minutes on days 146, 153 and 155; up -6.7 to -3.9, -3.8 to
-3.2 and -9.0 to -6.2 cm. It rises with the lower mask in all three, by 2.1 cm on average, where the healthy heights change
by 1.16 cm RMS with no common sign (mean -0.15, largest 3.07 cm). A bias that depends on the elevation (antenna or site)
does that and a wrong coordinate does not; three proofs are few, and at both masks the station stays 3 to 9 cm low.

**What the lower mask does.** The stated up sigma reaches its bar sooner at 29 of 30, by 17 minutes in the median. The
settle gains less because another bar is then the last one: the up sigma is the last bar (ties counted) at 15 of 30 proofs
at 15 degrees and at 9 of 30 at 10; the steady and integer bars take its place. Two proofs of day 153 lose about two hours:

- **HKSL** (start 225,990): the integers are held from minute 61 at 15 degrees and from minute 173 at 10. The search has
  the same candidates at both masks; at 10 degrees its pair-fraction gate refuses it for about 100 minutes. It settles at
  202.5 minutes, past the limit of 180: in the network it would be `sta_unsettled`.
- **MAJU** (start 206,190): two pairs held for 45 minutes, the rest at minute 140 with a step of 4 cm, then a
  network-wide gap. It settles at 274 minutes, of which 164.5 count, inside its limit.

**Decision: no key, nothing built.** Of the three conditions fixed before the runs, *sooner* holds in the median (sign test
p 8e-5; the mean does not exclude no change), *scatter not worse* holds for the height and the horizontal, *nothing lost*
fails at one of 30. The first two are the managing session's order; the third was added in the forecast. It stands: a
healthy station held out by its own proof is the cost this card's extension is meant to remove. For the crowded case, the
extension covers the five late proofs of RQ7 without touching any proof that settles today. What could reopen the row: a
lower mask for the stated sigma with the integer search left at 15 degrees, which needs its own run.

### Syntax check

The sources changed since the code commit, and those that include them, compile as Release: 7 of 7
(`out_r50v_syntax4.txt`, among them `StationEntry.cpp` with the new name). Not built, no unit case run.

## 2026-12-21, fourth part: the station-user's own zenith delay after its start from code

**The question** (the managing session, from `gates/merge_r50/READ_network_stop.md`): after a network stop on the simulator,
one station's zenith wet delay stood 5 to 14 stated sigmas wrong for an hour, 0.79 m at 5 minutes and 0.09 m at 60. A
station-user starts from code too. A desk reading, no run: the 25 still users of RQ7 (`runs_r50v/_rap_RQ7u*`, all started at
02:01:30) write their own wet delay and its sigma, and the simulator has the true one. Tools `zwd_read.py`, `zwd_first.py`,
`zwd_corr.py` in the gate folder, output `out_zwd_read.txt`. The replays of the observed days did not write it and have no
truth.

**The stop's defect does not show at these starts.** No station-user stands above 4 sigmas in its first 55 minutes; the
largest at the minutes read is 3.8 sigmas (3.8 cm, S22 at 45 minutes).

**A milder one shows later: the stated sigma is about two times too small.** For a right sigma the median of error over
sigma is 0.67.

| minutes after the start | 5 | 15 | 30 | 60 | 120 | 180 | 240 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| station-users at 15 degrees (19): error, RMS | 8.2 cm | 4.4 cm | 2.8 cm | 1.5 cm | 1.2 cm | 1.0 cm | 1.2 cm |
| stated sigma, median | 12.9 cm | 4.3 cm | 1.8 cm | 0.8 cm | 0.5 cm | 0.4 cm | 0.4 cm |
| error over sigma, median | 0.4 | 0.8 | 1.1 | 1.2 | 1.5 | 1.8 | 2.5 |
| above 4 sigmas | 0 | 0 | 0 | 1 | 3 | 1 | 5 |
| the network's own start (run `_rap_W5c24`, 59 stations): error over sigma, median | 0.7 | 0.5 | 0.5 | 0.8 | 0.6 | 0.6 | 0.6 |

- **During its proof** (from minute 5 to the settle) a station-user passes 4 sigmas at 8 of the 19, the largest S48 (7.0) and
  S27 (6.2). The errors there are 1.5 to 3 cm, not decimetres. At 10 degrees none of 6 does before its settle.
- **At the settle** (19 at 15 degrees): error 0.97 cm RMS at a stated 0.43 cm, median ratio 1.5, two above 4 (S30 4.2, S53
  4.4), none above 5.
- **It is most of the proof's height error.** At the settle the height error follows the wet delay's by -2.2 cm per cm
  (correlation -0.81, 18 users; S48, whose height is 7.9 cm off at either mask, left out): 2.41 cm RMS, 1.48 after that line. The
  stated up sigma of 1.0 cm is too small by about the same factor. The up check's bar rests on the scatter of settled
  proofs (1.77 cm on the observed days), not on that sigma, so it already holds this error.
- **The returned stations in the network itself** also start cold. In RQ7t, 13 of them: none above 4 sigmas in 2.5 hours,
  median ratio 0.4 to 1.2. In `_rap_W5c24`, S48 stands 4.2 to 4.6 sigmas off from minute 24 to 60 after its returns (2.0 to
  2.8 cm); it was held 8 cm too high there, which its wet delay takes up in part, so this says nothing about the start.

**Limits:** one simulated bed and one start epoch; the satellites' products came from a network that had run for 90 minutes,
where the stop restarts them from code as well. The reading does not say why the stop's error is several times larger. The
sigma's own card is `docs/zwd-start-sigma-2026-12-21` (another line's branch).

**Consequence for this card: none in the code.** The bars stay. If the sigma after a start from code is made larger
there, the up sigma's bar of 1.0 cm is met later: the settle minutes and the extension's 3,600 s are then read again.

### What this piece adds to round 50b's equality, keys off

Run manifest: 0 new keys (`network_run_manifest.json` lists none of the verdict's, armed or not; the three keys are rows of
the config ledger). Declared state fields: 0 (the operator's refusal is a new value of an existing field, the counters are a
base of the service counters). Run-end lines: 0 (the new report is silent unless a key is armed). The number of run-end
reports goes from 102 to 103: another piece that adds one meets it at the merge.

## 2026-12-21, fifth part: a wrong label in the eight-day table, and the station keys' reach

**Correction.** The eight-day table of 2026-12-18 (`gates/station_verdict_r44/E8_TABLE_FOR_THE_AUTHOR.md`) and card SVD2's
section on it (`docs/cards/raim-qc/SVD2-STATION-VERDICT-RULES-K-AND-PULL.md`, "POHN apart: its GPS-only start of day 146")
call half of the receiver starts "GPS-only". The label is wrong: the case files of all 476 receiver runs and all 24 networks
use GPS and Galileo (`out_aa_systems.txt`). The two halves are the 3-hour start from 03:00 and the 5-hour start from 01:00.
The numbers stand. The note is written here because card SVD2 is at the size bar.

**What follows.** No run on disk has a station key on with GPS alone: of 250 runs with the prior or the verdict on, 76
observed and 174 on the simulator, every one uses two systems (`out_aa_never.txt`). A desk reading of rule K at two windows
on the GPS-only networks of record, without the prior, names 9 station-days in 432 and one station on the simulator whose
coordinate is right; the same reading on the two-system networks names 3 and none (`out_aa_k_gps.txt`, `out_aa_k_ge.txt`). The
station keys are therefore proposed for the GPS and Galileo reference files only (`gates/arming_A_1221/A_station.md`).

**The eight days after rounds 44c and 48** (`out_aa_days.txt`, `out_aa_length.txt`, `out_aa_shift.txt`). Days 143, 144, 145, 146,
154 and 155 were run again and equal the table's networks to the byte. Days 147 and 153 were not run again at six hours; over
their first six hours the 24-hour runs with and without the later start of rule K are equal to the byte, with the table's events.

The outputs named here are in `gates/station_verdict_r44/` unless another folder is given.

## 2026-12-21, sixth part: the six proofs on round 50b's engine, and the earthquake with all of list A

Engine `gnss_processor_m1221r50b.exe`, sha256[:16] c6816564b4b96742. Forecast before the runs: `R50B_PROOFS_FORECAST.md`; reader written before the first
result: `r50b_proofs_read.py`; its output: `out_r50b_proofs.txt`. Runs: `D:/GnssProcessorSupport/runs_r50bp/`. 50 checks as forecast, 6 not; nothing
the forecast lists against the package.

| proof | forecast | result |
| --- | --- | --- |
| `W5cr`: an operator's coordinate 8 cm too high, then confirmed at 09:00:00 | refused at 08:32:30, up -7.22 cm; back 10:30 to 11:20, up -6.2 to -8.7 cm | refused at 08:32:30, -7.22 cm; back 11:03:00, **-8.73 cm**; 0 wrong of 789,058 held link-epochs |
| `W5ar`: the right coordinate | the kept run's edges; no event of the up check | the same; 0 wrong of 635,001 |
| `W5br`: 5 cm wrong across | the kept run's edges, adopted; the up check reads no proof | the same; 0 wrong of 634,994 |
| `L155`, `L155c`: LCK400IND on day 155, key on and off | products identical, one event more | identical (24cfb539a400b966); `sta_up_contradicted` at 03:06:30, up -8.97 cm |
| `RQ7x`: 19 stations out at once, the extension at 3,600 s | five proofs extended at 05:01:00, S48000SIM not; back 05:01:30 to 05:28 at their held coordinates | five extended, S48 not; back 05:02:30 to 05:23:30, **each at a new coordinate**; 0 wrong of 319,882 |

**The five misses of `RQ7x` are the forecast's error.** It gave the replays' offsets from the true positions (0.6 to 1.3 cm across) as moves from the held
coordinates. The held coordinates were wrong by 3.3 to 13.8 cm, so adopting was right; the adopted ones lie 0.6 to 1.3 cm across from the true ones.

**The simulated earthquake with all of list A armed.** Two forms exist, and their numbers are not compared with each other. `station_step`: the 20 held
coordinates step and the data stay still. `antenna_move`: the data move, as in an earthquake. The runs of this card and of card SPC section 13 (21,420 wrong held
link-epochs with the pin, 13,879 with build 1 of the verdict) are `station_step`, as is `RQ7`. Every later earthquake case of the verdict's proofs uses `antenna_move`
(the managing session's order).

| run | form | wrong held link-epochs | stations out by the verdict | adopted: distance across from the true coordinate, rms |
| --- | --- | --- | --- | --- |
| `runs_rA/_rap_RAQ_sim_6` (m1221r50) | `station_step` | 563 of 345,367 | 12 | 7 stations, 2.97 cm; heights up to +15.7 cm off |
| `runs_listB/_rap_LB_E0_sim_6` (m1221r50b, the slip-move session's run) | `antenna_move` | 1,534 (that session's count) | 11 | 10 stations, 3.01 cm; heights -4.3 to +8.8 cm off |

**The adopted coordinates share one error, in both forms** (`gates/rerun_A_1221/quake_forms.py`). One common shift of the network, three numbers, takes the 2.97 cm to 1.22
and the 3.01 cm to 1.27. The two shifts are 4.48 and 4.50 cm long and agree within 0.6 cm in each component. In `RQ7x`, where 18 of the 20 stations were out at once, the
error is 1.23 cm and the common shift 1.19 cm. Reading: the stations that stay in with a wrong coordinate shift the network in which the others are proven. The proof's
stated sigma (2 to 3 mm across, 10 mm up) knows nothing of it. The rest, 1.2 to 1.3 cm across and the heights, is not explained by the shift.

The files named without a folder are in `D:/GnssProcessorSupport/gates/station_verdict_r44/`.

## 2026-12-22, seventh part: 2026 day 153 for 24 hours on the armed reference file

Day 153 has five holes in the clock datum station's file. Run `D:/GnssProcessorSupport/runs_rA/_rap_P24_n153_24` (all of list A with the schedule pair, engine m1221r50b), forecast frozen before
it: `gates/rerun_A_1221/P24_FORECAST.md`. Every point came out as forecast. Beside it the two runs of round 48 with today's rule K (card SVD2):

| run | epochs sent | stations out by rule K | built-in receiver from hour 2: across, up (RMS) | epochs over 10 cm |
|---|---|---|---|---|
| `runs_r48p/_rap_W4`, no pair, m1221r48 | 2,510 | KIT300UZB 14:36, BOGT00COL 14:56, CAS100ATA 15:16, HKSL00HKG 21:56, GUAM00GUM 22:56 | 10.25, 7.91 cm | 166 |
| `runs_r48p/_rap_W4u`, union without the rank floor, m1221r48 | 2,858 | WARK00NZL 07:50, CUSV00THA 09:10, GUAM00GUM 23:10 | 2.12, 3.17 cm | 19 |
| `runs_rA/_rap_P24_n153_24`, all of list A, m1221r50b | 2,880 | the same three at the same times | 0.76, 2.76 cm | 0 |

WARK00NZL was back at its held coordinate at 08:40 (49.5 minutes), CUSV00THA unsettled at 12:10 (hold, sigma, steady, integers), GUAM00GUM out at the day's end. No coordinate changed.

**CUSV's naming was a false alarm as to a move.** The bars were fixed before the run: the station had not moved if a receiver started there at 12:00 and at 15:00 on the run's products settles within
1.5 cm across of the held coordinate.

| CUSV00THA as a receiver, start | median offset from the held coordinate, minutes 60 to 180 |
|---|---|
| 06:00 | 2.11 cm across, +3.4 up; within about 1 cm to 07:40, then away, 9.9 cm across from 08:40 to 09:00 |
| 12:00 | 0.21 cm across, -1.9 up |
| 15:00 | 0.29 cm across, +0.2 up |

At its naming the station's data were disturbed: the receiver started at 06:00 drifts
away from 07:40 on, with its integers held, and the station's phase residual variance reaches 21 times its own reference that day.

**What the day shows of the return.** A proof that begins in the disturbed hours does not settle in its three hours, and nothing armed starts another: CUSV is out for almost 15 hours, although a receiver started at 12:00 is within
about 1 cm across from 12:20 on. `network.station_verdict_retry` (card SVD2, "the way back", default off) starts a second proof after a first wait of a day by default
(`network.station_verdict_retry_s` 86,400). It would have helped here only with a wait of hours, as in its simulator proofs (7,200 s). It has no run on a 2026 day.

## 2026-12-22, eighth part: rule K's false names after holes, read at the desk

Page: `D:/GnssProcessorSupport/gates/station_verdict_r44/RULE_K_AFTER_STOPS.md`. Six namings on the armed posture (WARK, CUSV twice and GUAM on day 153, GAMB on day 154, MAJU on day 147), read with 20 runs on disk. No new run.

- **Not the noise of a small count.** At the naming 4 of 7 to 13 links were refused (MAJU 9 of 15), against 0.4 to 1.6 % of the other stations' links. Rows are not independent: a refused link gives up to 20 rows.
- **That the holes cause it is not shown.** Over all stations the share of refused links and the held links are the same in the holes and the hour after as in the other hours.
- **No form of the count separates a healthy station in a bad hour from a moved one.** Links at least 60 epochs old: two of the six stay in. The usual number of held links: all six stay in, and of 23 stations that really stood wrong 20 held fewer than usual
  when they were named, so the rule would be blind to them. Binomial and hypergeometric tests on links fail, since refusals within a healthy station are correlated on observed days (1.6 times the binomial's variance; 1.0 on the simulator). A
  beta-binomial fitted to that gives the trade that a higher bar on the share gives.
- **Proposed, not tested:** the bar stays; the price of a false name falls by a retry with a wait of hours, and by a test in the proof on the horizontal offset (chi-square, 2 degrees of freedom), once the stated sigma is checked.

## 2026-12-22, ninth part: the retry's first run on a 2026 day

The pair of the seventh part's run: `D:/GnssProcessorSupport/runs_rA/_rap_P24r_n153_24` is `_rap_P24_n153_24` with `network.station_verdict_retry` true and
`network.station_verdict_retry_s` 7,200, on engine m1222r50d (7d47f39e620c72e4). Forecast frozen before the run: `gates/retry_day153_1222/FORECAST.md`. Every point came out as forecast.

| | without the retry | with it | forecast |
|---|---|---|---|
| CUSV00THA | out 09:10:00, unsettled 12:10:00, out 14.82 h | out 09:10:00, unsettled 12:10:30, retry 14:10:30, back 15:31:00 at its held coordinate, out 6.35 h | back 14:55 to 16:15, 5.8 to 7.1 h |
| its second proof | | settled after 80.5 minutes, 5.6 mm east, 0.9 north, -4.7 up | at its held coordinate |
| named again | | no: refused share 0.12 at most to the day's end | no (80 %) |
| WARK00NZL, GUAM00GUM | 07:50:00 to 08:40:00; out 23:10:00 | the same | the same; 22:50 to 23:20 |
| products | | equal to the byte until 15:31:00, on two engines | equal until the return |
| held integers free of frames | | 0 of 1,604,309 link-epochs different (all systems, off the tree); 0 of 1,009,491 (Galileo, tree included) | 0 |
| held links an epoch after the return | 573 | 583, CUSV 9.7 of them | more by 8 to 13 |
| built-in receiver after the return, median 3D | 3.17 cm | 3.18 cm | within 2 mm |

Receivers nearest to the named stations, started at 16:00 and 20:00 for three hours on both runs' products, settled 3D error with the retry less without: WUH200CHN -3.1 and -0.9 mm, CIBG00IDN +0.5 and +0.5, CHTI00NZL 0.0 and -0.1,
POHN00FSM -0.4 and +0.1. The first lasting hold is the same at seven of the eight starts and half a minute sooner at one.

**What it does not show.** One station on one day says that the retry works, not how often it is needed. With a first wait of two hours three failed retries end 23 hours after the first final edge (2 + 3, 4 + 3, 8 + 3 hours); the station is then abandoned until an
operator acts. For a service of weeks that is early; going on once a day is not built. The page with the question: `gates/retry_day153_1222/FOR_THE_AUTHOR_RETRY.md`.

## 2026-12-22, tenth part: is the proof's stated sigma honest?

Page: `D:/GnssProcessorSupport/gates/station_verdict_r44/SIGMA_OF_THE_PROOF.md`. No new run. The horizontal error of the settled proofs on disk against their stated sigma, as a variance ratio (chi-square, 2 degrees of freedom a proof).

| settled proofs | independent | error across, median (largest) | variance ratio (95 %) |
|---|---|---|---|
| simulator, network undisturbed | 10 | 3.0 mm (3.6) | 0.89 (0.52 to 1.86) |
| 2026 days 146, 147, 153 to 155 | 31 | 5.9 mm (19.9) | 9.4 (6.8 to 13.8) |
| simulator, 20 stations moved at once | 67, from 10 runs | 14.6 mm (42.9) | 40 |

- **Honest on the simulator, three times too small on observed days.** What is missing there is a constant part of 5.5 mm an axis (95 %: 4.5 to 6.7), which explains the errors better than a factor does. After many stations have moved the network itself has shifted, and no sigma of the station can say so.
- **The rule of "moved" stays.** With the constant part the test at a level of 0.5 % has its bound at 2 cm across, the floor the code has.
- **More time does not improve the answer across.** In the 33 observed proofs run again as receivers (`runs_msk`) the constant part is 5.4 mm at minute 50 and 5.1 at minute 60, while the stated sigma goes on falling.
- **An earlier return is possible, not proven.** Asked once when the integers have been held for 30 minutes (minute 44 in the median), "would a move of 2 cm leave the station this close with 5 % or less" returns 22 of 26 healthy stations a median of 26 minutes sooner and none of the 7 with a planted wrong
  coordinate (offsets read 16.7 to 60.5 mm). The constant part comes from the same proofs, so it needs others. It would not have helped CUSV on day 153, whose receiver held no integers. Not built.

## 2026-12-22, eleventh part: a station whose three retries failed is tried again without end

**Why.** Card SVD2's retry gives a station up after three failed tries, until an operator acts. With a first wait of two hours that is 23 hours after the first final edge (ninth part): in a service of weeks one bad day would leave a station out for good.

**The key** `network.station_verdict_retry_every_s` (default 0: off; 86,400: once a day; under 600 refused; needs the retry). At its third failed retry the station is reported once (event `sta_retry_every`) in place of `sta_abandoned`, and is tried again this long after each failure, by the same proof under the same bars, until it is back and
in for a day. The wait counts from the failure, so with one day the tries come every 24 to 27 hours and wander through the day: a station disturbed at the same hours every day is not tried at those hours each time. An operator's command starts the count over, as before. The key has its own token in the station memory
(`station_verdict_retry_every=1`), so a state written without it is not read with it, nor the reverse. Branch `qc/verdict-daily-try-2026-12-22`, 737e500, from int 65fc056.

**Unit cases:** five new in `tests/network/test_network_station_way_back.cpp`. The whole Debug suite on 737e500: 7,168 cases, 7,061 passed, 107 skipped, 0 failed, 1 disabled by name; the simulator self-test 99 of 99.

**Three simulator runs of 23.4 hours** (`D:/GnssProcessorSupport/runs_dly/`, from `runs_r48p/_rap_W2`: ten times the noise at S48000SIM from second 266,400; first wait 600 s and 3,600 s between the later tries, so that one day holds them; engine `gnss_processor_vdaily.exe`, sha256[:16] 21e2aba5ef93738e, the
unity Release of 737e500). Forecast frozen before the runs, `gates/station_verdict_r44/daily/FORECAST.md`; reader `daily_read.py`. Nothing came out otherwise.

| | `_rap_DLc`, key off, noise to the end | `_rap_DLl`, key on, noise to the end | `_rap_DLp`, key on, noise ends at 320,000 |
|---|---|---|---|
| third failed retry, 319,290 | given up (`sta_abandoned`) | reported once, goes on | reported once, goes on |
| try 4, 322,890 | none | fails 333,690 | returns 331,080 at its held coordinate, 1.5 mm across |
| try 5, 337,290 | none | under way at the file's end | none |
| products against `_rap_DLc` | | equal to the byte over the whole day | equal to the byte until the return |
| held integers wrong by the truth | 0 of 1,742,701 | 0 of 1,742,701 | 0 of 1,747,008 |

Not run: a try after a day, and any observed day. The keys-off equality is its integration round's.

## 2026-12-22, twelfth part: what the constant part of 5.5 mm is made of, and a seventh naming of rule K

No new run. Pages `gates/station_verdict_r44/SIGMA_OF_THE_PROOF.md` (section 4) and `RULE_K_AFTER_STOPS.md` (section 4).

- **The constant part** (tenth part) is most likely the station's own hour: multipath and local air over too short a proof. It does not come back at the station's next proof (8 stations; the station's own part 0.0 mm east, 1.9 north), so it is neither the held coordinate nor the antenna. It is no larger at the stations without horizontal ocean loading
  (6.0 against 5.7 mm an axis). It is not the distance to the network: 23 European receivers at minute 60 are off by 3.2 mm an axis with European stations in the network and by 3.3 with none within 1,655 km, and the two errors differ by 0.8 mm. Multipath and air are not separated.
- **The seventh naming:** S18000SIM in `runs_uszs/_rap_LA_C1` (the user-side session's run: the clock reference changes 20 minutes after the start). Four wrong integers, taken 03:39 to 04:00 while the clocks were loose, are released by 04:57; the station's own values stay bent and 5 of 12 links are refused; rule K takes it out at 05:10:00,
  and in that epoch the last wrong integer of the network ends. It is back after 2 h 17 min. The retry would not have helped: its proof settled within the three hours. With the clocks kept tied through the change nobody is named.

## 2026-12-22, thirteenth part: what a running service does when a key of the way back is switched

**Correction to the eleventh part and to the message of 737e500,** after a second reader of round 50f's code. Both say that a state written without the key is "not read" with it. What is refused is the whole saved state, not the stations' part alone.

- **What happens.** `network.station_verdict_retry` and `network.station_verdict_retry_every_s` each put a mark into the fingerprint of the stations' memory when they are on. A run that resumes with `network.resume_station_memory_restore` under accumulated wind-up compares that fingerprint before it restores anything
  (`resumeCheckStationMemory`; unit cases `ResumeStationMemoryGate`). If it differs, nothing of the saved state is used and the run starts cold. With `network.state_snapshot_require` on it stops with an error. The reason is the wind-up: without the stations' accumulators the restored integers would sit whole turns off.
- **What a running service does.** It switches these keys at a planned cold start and not in passing. The network then converges again for about an hour (day 153, built-in receiver: 108 cm in the median of the first hour, 2.1 cm in the second). Its users get a new generation number and fix their integers again.
- **What to do before that start.** Two things are forgotten with the saved state. A station held out is in the network again and has to be named anew. A coordinate the return adopted is back at the configured value, so it has to be entered in the station list first: `station_adopted.csv` is written when the run ends, and the program does not read it.
- **What costs nothing.** Changing a length, `network.station_verdict_retry_s` or `network.station_verdict_retry_every_s` between two values above 0. Neither is part of the fingerprint, and a retry time already saved holds.
- **Not affected.** The reference files, which save and resume no state; and a run that resumes without the stations' memory, which never reads it.

The same holds for every key of the station verdict that puts a mark there: the verdict, its return, rule K, the pull and rule V.

## 2026-12-22, fourteenth part: the up check as a test

No run and no build. Tool `gates/station_verdict_r44/up_form.py`, page `UP_AT_RETURN_DESK.md`, section 5. The question: the bar is a fixed 5 cm (section 1); what is it as a test in the quantity's own stated noise, and does that change any proof?

**The form.** T = d² / (s² + u² + c²): d the proof's height less the coordinate's, s the proof's stated sigma, u the coordinate's own (0.2 cm for the network's held ones), c the constant part the stated sigma lacks. Estimated as in the tenth part, from the 30 observed proofs whose coordinate is right, c is **1.49 cm (95 %: 1.02 to 2.12)**; across it was 0.55 cm an axis. Since
c comes from 30 proofs, the root of T is Student's t with 30 degrees of freedom. The settle rule ends a proof at a stated 0.79 to 1.00 cm, so the bound is nearly one number.

| level | bound at a stated 1.00 cm | healthy observed over it | LCK4 | simulator, one fault | simulator, earthquake | finds a height wrong by 8 cm |
| --- | --- | --- | --- | --- | --- | --- |
| 1 % | 4.97 cm | 0 of 30 | 2 of 3 | 0 of 10 | 3 of 34 | 95 % |
| 0.5 % | 5.5 cm | 0 of 30 | 2 of 3 | 0 of 10 | 2 of 34 | 92 % |
| 0.1 % | 6.6 cm | 0 of 30 | 2 of 3 | 0 of 10 | 0 of 34 | 78 % |
| the fixed 5 cm | | 0 of 30 | 2 of 3 | 0 of 10 | 3 of 34 | |

- **The fixed 5 cm is the test at a level of 1 %.** No proof of the 77 on record changes sides at 1 %; at 0.5 % one does, from the simulated earthquake.
- **What the form adds** is the coordinate's own sigma. The fixed bar refuses a right operator's height good to 2 cm in 7 % of cases, one good to 3 cm in 16 %; the test's bound at 1 % is 7.4 and 9.6 cm there. The operator's command carries no sigma today.
- **What no level cures:** LCK4 is 6.5 cm low in the mean of three proofs, the station's own part; at the eight other stations proven twice none shows. After an earthquake of 20 stations the network has shifted (RMS 2.88 cm), which c does not hold.
- **How sure c is:** its limits put the 1 % bound at 4.0 and 6.5 cm, and it comes from the proofs it is applied to.

## 2026-12-22, fifteenth part: the level of rule V

No run and no build. Tool `gates/station_verdict_r44/v_level.py`, page `RULE_V_DESK.md`, section 8. The key's own card, SVD2, is full, so its results go here. The question: rule V (`network.station_verdict_variance`) compares a station's noise with its own first two hours and names it at 4 times the phase and 5 times the code, two half hours in a row. It states no level. How often does a quiet station pass?

Read: the eight mornings on the files armed on 2026-12-22 (`runs_rB/_rap_GE11_*`), hours 6 to 24 of 2026 days 147 and 153 (card SVD2, round 44), and as another network two Oregon days (`runs_lap`, 2026 days 316 and 318). No fault is planted in any.

| | mornings | long days | Oregon |
| --- | --- | --- | --- |
| station-windows, pairs in a row | 2,996, 2,567 | 3,280, 3,026 | 3,870, 3,780 |
| one window over both bars | 1 (CUSV00THA 145, 05:30) | 1 (YKRO00CIV 147, 22:00) | 0 |
| two in a row over both: named | 0 | 0 | 0 |

- **By count:** 0 of 9,373 pairs, under 0.032 % (95 %) if each counted for itself; by station-days, the safer unit, 0 of 626, under 0.48 %: less than one false naming in four days for a network of 54 stations. The closest is KIT300UZB on day 154 at 04:00, short of the bars by a factor of 2.18.
- **The likely value** is 0.001 to 0.003 % a pair, one or two false namings a month in 54 stations: one window passes both bars in 0.020 % of cases (2 of 10,146), and the next one then passes too in about one case of ten (6 of 43 at 0.40 of the bars, 1 of 21 at 0.45, 0 of 13 at half and above).
- **Not from the ratios' own scatter.** It is narrow (robust sigma 0.23 to 0.32 of ln phase, 0.14 to 0.17 of ln code) and would say "never"; the windows that pass are bursts.
- **Both bars are needed:** the phase bar alone, twice in a row, would have named 16 station-days, the code bar alone two.
- **What it finds:** the planted tenfold noise passes both bars by a factor of 2.10 in its weakest pair; a fivefold fault is not named.

## 2026-12-22, sixteenth part: seven points of the card census, read at the desk

Source: `D:/GnssProcessorSupport/gates/week_1221/reports/cards-census_11.md` and `cards-census_12.md`. No run and no build; nothing armed. The tools are in `gates/station_verdict_r44/`.

**1. Rule K's names do not come from a wet delay held too stiff.** The network's rate, `network.zwd_carry_q` 5e-8, is the walk of the simulator's own air (card ZTL, section 4.3), so the question was fair. Page `RULE_K_AFTER_STOPS.md`, section 4b.

- Of five named stations two had a quiet wet delay (WARK00NZL 11 mm in 30 minutes, HKSL00HKG 13 mm; one sigma of the walk is 9.5), three a fast one (CUSV00THA 47, GUAM00GUM 36, MAJU00MHL 33). At CUSV the refusals began 40 minutes before it moved.
- The refused links stand 23 to 54 mm from an integer at every elevation up to 75 degrees. A wet delay wrong by e leaves e / sin(elevation), so e would have to be more than 10 cm; the held links of the same stations show 0 to 5 mm in most windows, 10 mm in the worst (`zwd_cause.py`).
- Over 11 beginnings of refusals the wet delay does not lead (`zwd_lead.py`). The two go together all the same: refusals are 13 times as frequent where it moves by more than three sigmas.
- On observed days it moves by 0.50 to 0.71 sigma of the walk in 30 minutes, on the simulator by 0.92; it runs away (over 3.29 sigmas) once in 141 station-hours against once in 135 (`zwd_burst.py`). The rate is not too tight.

**2. A station that returns leaves the set that holds the coordinate frame, to the end of the run** (`frame=out`; card SPC, "not built: the rejoin rule"). On the eight mornings one of 54 (MAJU00MHL), in day 153's 24 hours two (WARK00NZL, CUSV00THA), four in the run with a fault laid over LEIJ00DEU. An estimate from these few days: about ten different stations in a week, most of them in the tropics.
What the frame condition removes is 0.001 mm an epoch in the median, so the loss is slow; a set that shrinks to the quiet mid latitudes is one-sided. **The rule that takes a station back is ruled** (the author, 2026-12-17: "Yes, the network should adopt a position it has learned itself") **and its test is built** for stations the earthquake response opens (`stationOpenRejoinStable`); a station back from its proof does not ask it.
Asked at the desk it would have passed after 33 to 84 minutes (`rejoin_desk.py`). It belongs before the tries without end and serves the second try as well.

**3. An adopted coordinate is held tighter than it is known.** It is born at the station-user's stated sigma (`StationReturn.cpp`, the adoption), 2 to 3 mm across, while the proof is off by 5.9 mm in the median (tenth part). The constant part belongs there too. Side effect to weigh: the pull's bar at that station rises from 2 to 3 cm.

**4. That constant part may not be a number from past days.** The author, on jump triggers (card GFI2): they have to suit new stations and real time, "so we don't get to learn from previous historical days". A source from the same run is on file and untested (card PCD, "the stations near it"): each network station knows its position and forms the same residual every epoch, so the network could state the part itself, all day.

**5. Part of rule K's evidence is made by the sign release** (`network.ring_fix.sign_release`). By the census's count, one reader: 124 links released in five days, 73 of 76 fixed again on the same integers. Without those links rule K would name nobody on the eight mornings, but it would also find 7 of 12 stations moved at once and not S18. A trade, not a gain.

**6. The proof's phase bound holds on more stations.** The to-do of card SVD, "read again before the return key is armed": 39 different observed proofs at 23 stations, largest phase ratio 0.282 (GAMB00PYF, day 146) for the bound of 0.38, largest code ratio 0.45 for 3.0. Closed.

**7. What proves the second try on the reference files.** Its two simulator proofs (card SVD2, runs W1 and W2) rest on rule V, which took the noisy station out there. That rule is off in the reference files, and no armed rule names such a station. What stands is one observed day and one station: 2026 day 153, CUSV00THA, taken out by rule K at 09:10:00, tried again at 14:10:30, back at 15:31:00. The same holds for the three simulator runs of the eleventh part.

**Added 2026-12-22, to point 4 of the sixteenth part.** The up check's level of 1 % (fourteenth part) uses such a constant as well: 1.49 cm in height, from 30 proofs of past days. Without it the bar stays a plain bound of 5 cm with no level attached. The author's page on the check says so and leaves it to the author.

## 2026-12-26, seventeenth part: four results of the nights of 12-22 and 12-23

**1. The extension on today's armed simulator file: one bar missed; it stays off** (`runs_ex/_rap_EX_sim_6`, `gates/extension_1222/FORECAST_ex.md`, `ex_read.py`). The old case with list B and the second try armed, in the form `station_step`. Four of 19 stations stood on the height sigma alone at the limit (S19, S27, S32, S45). With `network.station_verdict_extend_s` 3600 all four came back, after 17.0, 39.0, 17.0 and 19.0 minutes, within 1.03 cm across of their true place, 0 wrong of 322,947 held link-epochs, no second try.
The bar was 1.5 to 22.5 minutes: S27 missed it. **The row is closed as not needed.** The case is a large earthquake that takes many stations out at once. Since list B is armed they are opened and not taken out, and the second try gives a station that does not settle another three hours after two. The record's 18 networks hold no test that reaches the limit.

**2. The tries without end on day 153, the integers** (fourteenth part, the reading then open). 225 of 1,562,409 link-epochs differ from the run without the laid-over fault, all at LEIJ00DEU after its return: E13 (188) and G06 (37), one cycle on both bands. Both runs decided them at the same small fractions (0.007 and 0.007, 0.102 and 0.109 cycle), so neither is contradicted by its data. Likely the numbering of the returned station moved, which the comparison cannot follow over a few links. Not proven.

**3. Rule V and the noisy station on today's simulator file** (`runs_vn`, `gates/vnoise_1222/FORECAST.md`). Off: 511 wrong held link-epochs at S48 from 04:43:30, nobody named. On (`network.station_verdict_variance`): S48 out at 03:31:00 (phase 8.75, code 19.10 times its reference), 0 wrong of 401,856. As forecast; the earthquake response did nothing in either. The key is the author's.

**4. What the proof's sigma leaves out: 96 replays read together** (16 receivers on six days, `station_verdict_r44/sidereal/out_replays_96.txt`). After 90 minutes the replayed receivers are off by 3.5 mm across in the median and state 1.8. The missing part is 3.1 mm an axis (2.7 to 3.5). A share of 0 % of it repeats at the same sidereal time (95 %: 0 to 14 %) at 90 minutes, 22 % (2 to 45 %) at 60.
So it is mostly not the station's multipath and a sidereal table would not remove it; 1.0 mm is the station's own. Asked early (the user's own test, minute 42 in the median) 90 of 96 would return, two of them with an error over the bound for a moved station.

**Next:** the rejoin of a returned station to the frame set (sixteenth part, point 2) is ordered. Design and simulator case: `gates/rejoin_1226/DESIGN.md`.
