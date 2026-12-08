# RFT: the ring fix's two time constants, measured against truth

**STATUS**

- **id:** RFT
- **topic:** network-vehicle
- **status:** open
- **summary:** Pre-registered 2026-12-01 on the GPS-only base of card GOR (E26 standard). The ring fix's event window (600 s) and persistence count (10 epochs) were constants; in hours 3 to 6 they refuse about ten times as many link-epochs as the gate's own tests (card GOR section 8a). Built as two keys with today's values as defaults (`ecb2ed2`, engine `gnss_processor_rft1201.exe`); bar (a) met. Read 2026-12-01: on the simulator every value tested is truth-clean (window 450, 300, 150 s; persistence 7, 5, 3: 0 wrong decisions, 0 wrong held link-epochs), so the candidates are window 150 s and persistence 3. On 2026 days 143 to 147 no arm meets every bar (c): window 150 misses (c2) and (c4) on day 146 and (c1) on day 147; persistence 3 and both together miss (c4) on four days and (c1), (c2) on day 147. No user starts. Nothing armed. Read 2026-12-08: when these runs flag their satellites as settled. With a count of 3, day 146 has 1 satellite unsettled at minute 60 where the control has 15.
- **dates in the text:** 2026-12-01; 2026-12-08
- **knobs / posture:** new keys `network.ring_fix.event_window_s` (default 600) and `network.ring_fix.persist_epochs` (default 10), ledger UNVALIDATED; nothing armed by this card.
- **code:** branch `chain/ringfix-time-keys-2026-12-01` from `int/2026-11-30` (`ec84d24`), worktree `D:/GnssProcessorSupport/worktrees/rft`; engine `gnss_processor_rft1201.exe`.
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_rft_*` and `_rap_agu3_rrft*`; tools and outputs `D:/GnssProcessorSupport/gates/rft/`.
- **source:** the managing session's order of 2026-12-01 (`local_b007c645`), from card GOR section 8a (branch `ref/gps-only-lineage-2026-11-30`) and the owner's request that every fixed constant be justified or removed.

**Outcome.** Nothing armed. The simulator's truth justifies neither constant: a window of 150 s or a count of 3 leaves its audit clean. The 2026 days do not confirm these values: both change integers on day 147, and the count costs the built-in user 12 to 21 mm in hour 3 of days 143 to 145, for 2.2 to 2.8 points of held share (the window 0.6 to 1.1). The count also settles satellites sooner: on day 146, 1 is unsettled at minute 60 instead of 15. Counts of 7 and 5 were never run on a day.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. Question

The ring fix decides a chord only when (i) its carried float has had no event for the event window (no re-level, latch,
release or tree-link spell, and a chord with a float throughout: NRF section 4.1, "the damage gate"), and (ii) the gate
has passed with the same integers at the last `persist` candidate epochs. Both numbers were frozen with the rule (600 s
and 10 epochs at 30 s). Card GOR section 8a counted what each refuses on the GPS-only reference: in hours 3 to 6 the
window and the persistence count refuse about ten times as many GPS link-epochs as the gate's own tests (fraction, odds,
lattice) on four of the five beds read.

Question: is each value justified by truth? For each constant, the shortest value at which the simulator's truth audit
stays clean (with every longer value tested also clean) is its candidate; if no shorter value is clean, the constant is
justified at today's value and the card names the value at which wrong decisions appear and the path that makes them.

**The path to look for when a value fails.** The parked two-rate work (stage 4) shortened counts and got wrong
decisions by this path: a re-expression at a chain re-host, the clock anchor trips, the residual monitor releases the
whole satellite, and the new decisions are two cycles off. Every wrong decision of a failing arm is read for it: the
satellite's chain re-host events and clock-anchor events in the 30 minutes before the decision, the releases of the
satellite's links by cause (monitor among them), and whether the wrong decisions of one satellite come in a burst after
such a release.

## 2. The build

1. Two keys under `network.ring_fix`, read only with `network.ring_fix.enable`:
   - `event_window_s` (s, in [0, 86400], default 600), the event window;
   - `persist_epochs` (in [1, 1000], default 10), the persistence count.
2. Each replaces its constant at every place the rule reads it, so a key changes one constant whole:
   - the window: the damage gate (`ringFixWindowOk`, also used by the re-attachment's candidates) and the time a
     crossing record waits for re-validation (`ringFixRevalidateCrossings`);
   - the persistence count: the decision's count (`ringFixDecideStep`), the agreements that re-validate a crossing
     record, and the epochs a cascade's third integer must stand.
   On the GPS-only reference the crossing record (`resume_response` revalidate) and the cascade are not armed, so there
   each key acts on the decision alone.
3. The constants become the loader defaults (`kRingFixWindowDefaultS`, `kRingFixPersistDefaultEpochs`); the run reads
   `NetworkRingFix::window_s` and `persist_epochs`. The two rows of the table of time windows become configuration rows,
   so the run-start table ("Network (time windows as armed)") prints the value in force and its default when they
   differ. A run-start line names both values when either differs from its default.
4. Ledger rows UNVALIDATED; RunFields rows; unit cases (`tests/network/test_ring_fix_time_keys.cpp`); the onboarding
   table of the ring fix's rules.

## 3. Bars and readings (fixed before any run)

Runs under `D:/GnssProcessorSupport/runs_gps`, through the run queue (`slots.py`) at priority 3, 4 threads, Release
only. Every arm is `rapid_arm.py make --base <E26 base> --hours <h>` with only the key under test (and the run paths)
changed.

**Bar (a), identity.** With the defaults, a 2 h simulator arm (`e26/base_gps_sim.json`) and a 2 h day-145 arm
(`e26/base_gps_n145.json`) on `gnss_processor_rft1201.exe` against `gnss_processor_int1130.exe`:
`scripts/nom_td_gate.py --whole` RESULT IDENTICAL on both (products and traces). A miss stops the card.

**The simulator curve.** `e26/base_gps_sim.json`, 6 h (from 00:31:00), on `rft1201`: a control (defaults) and six arms,
one key changed each: window 450, 300, 150 s; persistence 7, 5, 3 epochs. Readings per arm:

- the truth audit: wrong decisions and wrong held link-epochs (the run-end audit line);
- held share of G:L1C/L2W by hour and over hours 3 to 6 (`runs_gps/_tools/readings.py` rules);
- median minutes from an arc's first row to its hold (a link's rows in `network_ring_fix.csv`, split where the gap
  between rows exceeds 45 s; the time from a segment's first row to its first held row, over the segments that are
  held, with the count of segments never held);
- decisions per hour (RINGFIX hold events, action decide);
- releases by cause (RINGFIX release events, by action);
- the built-in user's 3D median by hour.

**Bar (b).** 0 wrong decisions and 0 wrong held link-epochs. The candidate of each key is its shortest value that
passes with every longer value of that key passing too. If no shorter value passes, the constant is justified at
today's value: the card states at which value wrong decisions appear and by which path (section 1), and that key
stops.

**The days.** The candidates on 2026 days 143 to 147, each from `e26/base_gps_n<doy>.json`, 6 h, on `rft1201`: a
control (defaults), each key alone at its candidate, then both together. Bars (c), each day against its control:

- (c1) GPS integers free of the frame: 0 DIFFERENT
  (`gates/adopt_2026-11-23/manager_check/manager_integer_frames2.py`, its `--self-test` PASS on the pair);
- (c2) minutes of holds the phase contradicts, card HLA's rule as card HLA2 applied it on these days
  (`runs_gps/_tools_gsr/contra.py`, each run against the day's third run `_rap_gsr_e_s15_n<doy>_6`), not above the
  control's;
- (c3) held share of G:L1C/L2W over hours 3 to 6 not lower than the control's by more than 0.2 point;
- (c4) the built-in user's 3D median in each of hours 3 to 6 not above the control's by more than 5 mm.

**The users.** On the arm that passes (c) on every day with the largest gain (held share over hours 3 to 6, then time
to hold), the 85 E26 starts (17 receivers, days 143 to 147, first epoch 03:00:00, 3 h; E26 README item 3 with
addendum 1), fixing and never fixing, paired against the baseline's starts `_rap_agu3_re26lx_*` and graded by
`runs_gps/_tools/grade_e26.py`:

- (c5) pooled 3D median over minutes 60 to 180 not above the baseline's by more than 0.1 cm, and hold-check flags not
  above the baseline's.

Nothing is armed by this card; a result is a recommendation to the managing session.

---

## 2026-12-01: build, bar (a), the simulator curve and the days; no arm meets bars (c), no user starts

### Build

Commit `ecb2ed2` on `chain/ringfix-time-keys-2026-12-01`. Debug build exit 0; full unit suite (`scripts/unit_shards.py run --shards 4`): 5,234 cases in 718 suites, 5,140 passed, 94 skipped, 0 failed (`gates/rft/build/suite/summary.txt`); the seven cases of `RingFixTimeKeys` pass. `nom_n4_verify.py --whole` and `nom_epoch_lint.py` PASS. Release engine `D:\GnssProcessorSupport\gates\exe\x64-Release\gnss_processor_rft1201.exe`, sha256 4dde352361e6f14a898b48a7b9f3fea433e230916d41ce53076ae87ccef51ffa (control engine `gnss_processor_int1130.exe`, sha256[:16] 75974136344ed64e). Every run of this section went through the run queue at priority 3, 4 threads; every run exit 0 with 720 of 720 epochs (6 h) or 240 of 240 (2 h).

### Bar (a): identity. MET

Arms `_rap_rft_id_s2_{k,r}` (simulator, 2 h) and `_rap_rft_id_n145_2_{k,r}` (2026 day 145, 2 h) from the E26 bases, on `int1130` (k) and `rft1201` (r). `scripts/nom_td_gate.py --whole` (`gates/rft/bar_a.txt`): `products.txt` and every CSV of `logs/` identical on both beds (88 entries IDENTICAL). The gate reports RESULT DIFFERENT only for two lines of `stdout.txt` and the main log, the run-start table's key column for the two rows this card turned into configuration rows ("constant" became `network.ring_fix.persist_epochs` and `network.ring_fix.event_window_s`), the change section 2 item 3 asked for.

### The simulator curve: bar (b) MET at every value

`e26/base_gps_sim.json`, 6 h from 00:31:00, `rft1201`, one key changed per arm (checked key by key: the key and the product path only). Grader `gates/rft/curve.py`, output `curve_sim.txt`.

| arm | decisions WRONG | held link-epochs WRONG | held share by hour (%) | hours 3 to 6 (%) | first row to hold, median (min) | never held | decisions by hour | releases | built-in user 3D by hour (m) |
|---|---|---|---|---|---|---|---|---|---|
| control (600 s, 10) | 0 | 0 | 13.6 78.5 90.6 91.5 90.6 89.8 | 90.64 | 22.0 | 177 | 200 257 115 110 109 125 | gap 364, slip 2 | 0.882 0.145 0.127 0.042 0.142 0.041 |
| window 450 | 0 | 0 | 14.0 79.0 90.9 91.5 90.6 90.1 | 90.79 | 22.0 | 174 | 201 257 116 109 109 127 | gap 367, slip 2 | 0.881 0.145 0.114 0.029 0.141 0.041 |
| window 300 | 0 | 0 | 14.0 79.2 91.1 91.5 90.6 90.2 | 90.87 | 22.0 | 174 | 203 255 117 108 109 127 | gap 367, slip 2 | 0.881 0.254 0.113 0.027 0.140 0.040 |
| window 150 | 0 | 0 | 14.1 79.5 91.1 91.5 90.6 90.2 | 90.88 | 22.0 | 173 | 203 255 117 108 109 127 | gap 364, slip 2 | 0.881 0.253 0.113 0.028 0.140 0.040 |
| persistence 7 | 0 | 0 | 18.2 83.2 91.4 92.3 91.6 90.7 | 91.53 | 20.0 | 163 | 253 217 116 107 108 128 | gap 364, slip 2 | 0.932 0.209 0.120 0.028 0.141 0.041 |
| persistence 5 | 0 | 0 | 21.4 85.1 92.0 92.9 92.3 91.3 | 92.14 | 18.0 | 158 | 274 205 117 105 108 128 | gap 375, slip 2 | 0.840 0.193 0.088 0.034 0.142 0.042 |
| persistence 3 | 0 | 0 | 25.0 87.6 92.6 93.4 92.9 92.0 | 92.73 | 16.5 | 139 | 299 192 120 103 109 129 | gap 390, slip 2 | 0.768 0.174 0.098 0.029 0.138 0.042 |

Every arm is truth-clean, so neither constant is justified by the simulator's truth at the values tested; the candidates are window 150 s and persistence 3 epochs. The window barely binds on this bed (median time to hold unchanged at 22 minutes, +0.24 point over hours 3 to 6); the persistence count binds (16.5 minutes and +2.09 points at 3 epochs). No residual-monitor release occurs in any simulator arm, so the two-rate path (section 1) is not exercised here.

### The days: bars (c1) to (c4) NOT MET by any arm

`e26/base_gps_n<doy>.json`, 6 h, `rft1201`: control `_rap_rft_ctl_n<doy>_6`, window 150 `_rap_rft_w150_n<doy>_6`, persistence 3 `_rap_rft_p3_n<doy>_6`, both `_rap_rft_wp_n<doy>_6` (the key and the product path only). Grader `gates/rft/days.py`, output `days.txt` (frame-tool and contradiction outputs `gates/rft/out/`); readings `curve_days.txt`. The frame tool's self-test passes on all 15 pairs. Changes are arm minus control.

| day | arm | (c1) DIFFERENT link-epochs (links) | (c2) minutes contradicted, arm / control | (c3) held share h3-6 (point) | (c4) built-in user h3 to h6 (mm) | verdict |
|---|---|---|---|---|---|---|
| 143 | w150 | 0 | 0 / 0 | +0.78 | +0.2 +0.0 -0.0 +0.2 | met |
| 143 | p3 | 0 | 0 / 0 | +2.81 | **+20.7** -1.9 -2.0 +0.1 | (c4) |
| 143 | both | 0 | 0 / 0 | +3.67 | **+13.9** -1.7 -2.3 +0.5 | (c4) |
| 144 | w150 | 0 | 0 / 140 | +0.76 | +0.1 +0.2 +0.0 -0.7 | met |
| 144 | p3 | 0 | 0 / 140 | +2.30 | **+11.7** +2.5 +0.2 +0.0 | (c4) |
| 144 | both | 0 | 0 / 140 | +3.09 | **+14.7** **+6.4** +2.9 -0.2 | (c4) |
| 145 | w150 | 0 | 0 / 0 | +0.78 | +1.8 -0.1 -0.1 -0.3 | met |
| 145 | p3 | 0 | 0 / 0 | +2.32 | **+14.1** -0.7 -9.4 -15.6 | (c4) |
| 145 | both | 0 | 0 / 0 | +3.22 | **+13.3** -0.5 -9.5 -15.3 | (c4) |
| 146 | w150 | 0 | **278** / 272 | +0.60 | -6.4 **+7.0** +1.7 +0.3 | (c2), (c4) |
| 146 | p3 | 0 | 175 / 272 | +2.70 | **+5.9** **+5.5** **+5.2** +1.8 | (c4) |
| 146 | both | 0 | 175 / 272 | +3.36 | +2.7 **+5.8** **+5.2** +2.0 | (c4) |
| 147 | w150 | **165 (2)** | 232 / 248 | +1.07 | +4.0 +1.3 -6.0 -8.9 | (c1) |
| 147 | p3 | **327 (5)**, not attributable 195 | **408** / 248 | +2.22 | -2.9 -0.5 +1.1 +0.5 | (c1), (c2) |
| 147 | both | **549 (6)**, not attributable 195 | **532** / 248 | +3.36 | +2.5 +0.1 +0.3 -1.0 | (c1), (c2) |

Readings over the five days (`curve_days.txt`): median minutes from an arc's first row to its hold 20.2 to 21.5 (control), 19.8 to 21.0 (window 150), 15.0 to 17.5 (persistence 3), 14.8 to 17.0 (both); decisions per run 907 to 991, 926 to 1,008, 995 to 1,041 and 1,020 to 1,067; releases by the residual monitor 0 to 4, 0 to 4, 0 to 5 and 0 to 5 a day; releases at a gap and a slip rise with the decisions (more links held to be released).

**What the day-147 differences are.**

- Window 150, MAJU00MHL G30: both runs decide (-39, -79) at 03:37 and the residual monitor releases it at 03:59. The control, after its 600 s window, decides (-39, -79) again at 04:50. The window-150 run decides (-38, -78) at 04:11, twelve minutes after the release, and holds it to the end (the frame tool: (1, 1) from 04:51). Which integer is true is not known on observed data; neither run's hold is on the contradiction list. This is the first half of the two-rate path (a monitor release, then a new decision a cycle off) without a re-host or a clock-anchor event before it.
- Window 150, MAJU00MHL G06: the control decides (-142, -190) at 03:56 at a fraction of 0.180, a hold on the control's contradiction list; the window-150 run decides (-141, -189) at 04:23. Here the arm differs from a contradicted hold.
- Persistence 3 and both together: the same two MAJU00MHL links, and GUAM00GUM G01, G06 and G08 by (1, 1) between 01:01 and 03:16 (GUAM00GUM is a station of two to four links, partly not attributable; the contradiction rule lists the arm's GUAM00GUM G01 and G06 holds), and both together add KIT300UZB G21, decided at 03:57 at a fraction of 0.198 (the bound is 0.20) after three epochs, where the control decides other integers at 04:08 at a fraction of 0.042; the frame tool puts them (3, 4) apart and the contradiction rule lists the arm's hold (122 minutes). No chain re-host, clock-anchor event or release of the satellite precedes it: a short persistence count admits a float at the fraction bound before it settles.

**Decision.** No arm meets every bar (c) on every day, so section 3's user starts (bar (c5)) are not run. The constants stay at today's values by default; the keys stay default and byte-identical. Nothing adopted or armed.

## 2026-12-08, 00:52: when these runs settle their satellites, and why a count of 3 mends 2026 day 146

A desk reading of the runs above, with no new run: `TREE_CHOICE.md`, part c, in `D:/GnssProcessorSupport/gates/ge_port_2026-12-06/`. The case is
2026 day 146: one tree link kept half the network apart, and its satellites were flagged as settled only at minute 66.5, after the 5 h users
had started (card [TET](TET-TREE-EDGE-TEST.md), section of 2026-12-07). A change of the tree costs 19.5 minutes until the next flag: 10 for the
window, 4.5 for the count and 5 for the wait before a flag.

### The flags

Satellites unsettled at minute 60; unsettled satellite-minutes in the first three hours:

| | 143 | 144 | 145 | **146** | 147 |
|---|---|---|---|---|---|
| control | 0; 1,254 | 1; 1,265 | 0; 1,314 | **15; 1,978** | 1; 1,446 |
| window 150 s | 0; 1,242 | 1; 1,261 | 0; 1,294 | **7; 1,863** | 1; 1,443 |
| count 3 | 0; 1,012 | 0; 959 | 0; 1,016 | **1; 1,312** | 2; 1,208 |
| both | 0; 979 | 0; 946 | 0; 1,022 | **1; 1,280** | 1; 1,150 |

- **The window matters only after a change of the tree.** On day 146 the late group is flagged at 59.0 instead of 66.5. The other days gain 3 to
  20 satellite-minutes.
- **The count matters every day:** 238 to 306 satellite-minutes on the other days and 666 on day 146, where the late group is flagged at 23.5 to
  36.5.

### Why the count mends day 146

1. **Links are held sooner elsewhere** (YKRO to G13 at minute 14.0 instead of 17.5, then POVE, MRC1, STHL and others), and that sharpens the
   other floats.
2. **At minute 18.5 one link across that tree link is held, MRC1 to G23,** at a fraction of 0.19 where 0.20 is allowed. When the tree link ended
   there were 94.
3. **In the control no link across is ever held.** MRC1 to G23 had passed once, at minute 19.0, when a change of the tree shut it out for
   the window.

**Whether that hold was right cannot be told.** Bar (c1) found no different integer on day 146, but it takes a whole-cycle shift between the two
halves for a change of frame.

### What is not known

- **The counts 7 and 5 and the windows 450 and 300 s ran only in the simulator.** The wait before a flag
  (`network.ring_fix.settled_wait_emissions`, 10) was never run on a day at 5. The 17 receivers never ran with any of them.
- **A desk copy of the ring fix cannot stand in for a run.** It gives the window's result on day 146 (7 unsettled), but for a count of 3 it has
  15 where the run has 1: it cannot tell what an earlier hold does to the other floats.

**Nothing is run or armed.** The next question, if the author wants one, is the count at 7 and 5 on days 143 to 147 and 153, and in the simulator
again on today's base.
