# SVD3: the up check at a station's return, and the proof that goes on once (continuation of card SVD2)

**STATUS**

- **id:** SVD3
- **topic:** raim-qc
- **status:** open
- **summary:** Continuation of card [SVD2](SVD2-STATION-VERDICT-RULES-K-AND-PULL.md) at the 60 KB bar, from round 50b.
  Two changes to the return of a station the verdict took out. The up check: a proof whose height differs from the held
  coordinate by more than 5 cm is reported with both heights, and an operator's coordinate it contradicts is refused
  until the operator confirms it. The extension: a proof that reaches its 180 minutes failing on the up sigma alone
  goes on once. Code written, not built; both runs before it are read.
- **dates in the text:** 2026-12-21 (the two rulings, the desk table, the two forecasts; second part: the rulings on
  the desk table, the code, the two runs; third part: the orders on report 02)
- **knobs / posture:** new, default off: `network.station_verdict_up_check` (the up check),
  `network.station_verdict_up_bar_m` (its bar, 0.05) and `network.station_verdict_extend_s` (the extension, seconds, 0;
  3,600 proposed). No reference file armed (arming is the author's).
- **code:** branch `qc/verdict-up-at-return-2026-12-21` from `int/2026-12-01` at c99405b, worktree
  `D:/GnssProcessorSupport/worktrees/verdict`. It rides in integration round 50b.
- **run dirs:** `D:/GnssProcessorSupport/runs_r50v/` and `runs_msk/` (engine of record
  `gnss_processor_m1221r49_eq.exe`, sha256[:16] c916f7da4d8d11e0); `runs_r50bp/` (the proofs, for round 50b's engine).
- **source:** the managing session's two rulings of 2026-12-21. Gate folder
  `D:/GnssProcessorSupport/gates/station_verdict_r44/`: `UP_AT_RETURN_DESK.md` (tools `up_at_return.py`,
  `up_bar_desk.py`), `R50V_FORECASTS.md`, maker `r50v_make.py`.

**Outcome.** Open: the code is written and not built. Without the up check, a station returned at an operator's height 8
cm too high is named by the pull after 3 h 48 min and cycles (run `_rap_W5c24`). The bar is 5 cm: 0 of 30 proofs at
stations with a right coordinate lie above it (LCK4 apart), the one wrong height on record does. An operator's
coordinate past it is refused until the operator confirms it; a station's own is only reported. With 19 stations out at
once, five proofs missed the up sigma's bar at 180 minutes by 0.01 to 0.11 cm and needed 0.5 to 22 minutes more: 3,600 s
is proposed for the extension. A 10 degree mask for the station-user is not built: on 30 observed proofs it settles
sooner by 8 minutes in the median, no worse in place, and loses one healthy station at its limit.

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

Arms in `runs_r50bp/`, maker `r50b_proofs_make.py` (its `queue EXE` files them as one batch), forecasts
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
