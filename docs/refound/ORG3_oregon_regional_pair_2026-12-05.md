# ORG3: Oregon, the user's regional pair (ionosphere plane and wet-delay seed) at the success-rate bar 0.99

**STATUS**

- **id:** ORG3
- **topic:** user-ar
- **status:** open
- **summary:** Opened 2026-12-05 (night) at the managing session's order, continuation of card
  [ORG2](ORG2_oregon_bed_24h_first_hold_2026-12-05.md) at the 60 KB bar. The seven Oregon users' first lasting hold
  with two regional pieces read from the network's log folder: the same-epoch ionosphere plane (`iono_file`, fit
  `plane` or `nearest`, elevation cut 30 or 20 degrees) and the network's wet delay as a seed (`zwd_prior` `seed`).
  Rows RLn and RLn20 (the six-nearest fit), RQ99 and RQc99 (the pair at the bar `min_success_rate` 0.99 +
  `wl_rounding_alpha` 0.001), the gate census before the first hold, the float table, the reading of the prior's z
  before the first hold and the managing session's rulings.
- **dates in the text:** 2026-12-05
- **knobs / posture:** none changed; no key added; nothing armed; no build. Keys read (user side, all present in
  m1205r16): `network.closed_loop.iono_file*` (`_combine`, `_min_elev_deg`, `_nearest_sites`, `_error_state`,
  `_sigma_form`, `_pivot_anchor`, `_stations`, `_logs`), `network.closed_loop.zwd_prior`, `zwd_prior_logs`,
  `zwd_prior_sigma_m`, `estimation.ambiguity_resolution.min_success_rate`, `wl_rounding_alpha`.
- **code:** none. Engine `D:/GnssProcessorSupport/gates/exe/x64-Release/gnss_processor_m1205r16.exe`, sha256[:16]
  f356f32f1dee4fd9.
- **run dirs:** `D:/GnssProcessorSupport/runs_orgn/_rap_RLcN_316_18_<site>` (7), `_rap_RLn_*`, `_rap_RLn20_*`,
  `_rap_RQ99_*`, `_rap_RQc99_*` (98 each); read only: `_rap_pcCo_*`, `_rap_pcCo99_*`, `_rap_RLc_*`, `_rap_RL20_*`,
  `_rap_S1h_*` in the same folder; the network runs whose logs the users read: `_rap_orgG_n316_24`,
  `_rap_orgG_n318_24`.
- **source:** the files of `D:/GnssProcessorSupport/gates/orgn_step1/pcol/`: arm writers `make_rln.py`,
  `make_rq99.py`, `make_rqc99.py` (key differences `arm_RLcN_RLn_keydiff.txt`, `arm_RLn20_keydiff.txt`,
  `arm_RQ99_keydiff.txt`, `arm_RQc99_keydiff.txt`); readers `rln_grade.py` (`rln_grade.txt`, `rln20_grade.txt`,
  `rln20_extra.txt`), `rq99_grade.py` (`rq99_grade.txt`, `rqc99_grade.txt`) and `z_prehold.py`
  (`z_prehold_rq99.txt`, `z_prehold_rqc99.txt`); the managing session's re-counts
  (`D:/GnssProcessorSupport/gates/manager_tools/out/rq99_read_2026-12-05.txt`) and its two messages of 2026-12-05
  (night) after RLn and after RQ99.

**Outcome.** Nothing is armed. The pair cannot be armed in a reference file: both pieces read the network's log
folder, and a regional wire message is needed. The figure of record is RQc99's, the honest prior (plane at cut 30):
at the bar 0.99 the first lasting hold moves from 41.5 to 31.75 min (paired -8.5 min, 81 starts sooner, 2 later),
time to 10 cm -16.0 min; RQ99 (cut 20, a stated sigma that is optimistic) reads 29.0 min beside it. Oregon has no
integer truth: 0 integers different against the control is agreement, not proof. The six-nearest fit goes to the
later list.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 2026-12-05 night: the regional pair at the bar 0.99 (rows RLn, RLn20, RQ99, RQc99; gate census; float table; rulings)

Marks: C computed by the readers of this card, R read from files. **Re-count** marks a figure the managing session
counted again on the same runs (`manager_tools/out/rq99_read_2026-12-05.txt`). Every prior error, z, set-change step
and time constant below is this card's own and was not re-computed by the managing session. Files in
`D:/GnssProcessorSupport/gates/orgn_step1/pcol/` unless named. Nothing built, no key added, nothing armed.

**The bed and the measures.** Seven held-out users (CABL, COND, MCSO, OAKR, P381, TDLS, UKIA), days 2026-316 and
318, seven start hours a day (03 to 21 UTC every 3 h): 98 starts a row, each 180 min, every run exit 0, engine
m1205r16. The users read the logs of the 24 h GPS-only networks `_rap_orgG_n316_24` and `_rap_orgG_n318_24`
(card ORG2). First lasting hold: the first of 20 held epochs in a row. Settled: median 3D error from minute 60.
Hold share: epochs from minute 60 with a held satellite. Time to 10 or 5 cm: the first epoch from which the 3D error
stays under the bound for 30 epochs. Integers: `manager_tools/user_int_pairs.py`, held differences free of frames,
pair by pair.

**The rows** (C, key differences per start written and asserted by the arm writers).

| row | against its base | base |
|---|---|---|
| pcCo | the control: the Oregon users with the phase-colour state at 0.0022 m / 129 s | |
| pcCo99 | `min_success_rate` 0.99, `wl_rounding_alpha` 0.001 | pcCo |
| RLc | the ionosphere piece: `iono_file` on, fit `plane`, error state, epoch sigma, pivot anchor, the 45 stations | pcCo |
| RL20 | `iono_file_min_elev_deg` 20 | RLc |
| S1h | the seed: `zwd_prior` `seed` and its `zwd_prior_sigma_m` per start (refused at CABL, RSBG 107.5 km, and at P381, P392 91.7 km, by the 75 km bound) | pcCo |
| RLn | `iono_file_combine` `nearest`, `iono_file_nearest_sites` 6 | RLc |
| RLn20 | RLn's two keys + `iono_file_min_elev_deg` 20 | RLc |
| RQ99 | S1h's seed keys + pcCo99's two bar keys | RL20 |
| RQc99 | S1h's seed keys + pcCo99's two bar keys | RLc |

CABL lies outside the hull rule: no ionosphere row reaches it in any row, and its seed is refused, so CABL reads
the same in RQ99, RQc99 and pcCo99.

**Engine identity** (C, `rln_grade.txt` section 0). RLcN (RLc's arms on m1205r16, day 316 hour 18, the seven
users): `closed_loop_trace.csv` and `closed_loop_sat_trace.csv` byte-identical to RLc at all 14 files.

### RLn against RLc (the six-nearest fit at cut 30)

- First lasting hold 44.25 / 44.25 min, paired +0.0 (25 sooner, 14 later, 59 equal), none lost or gained; settled
  -0.25 mm, none worse by more than 0.5 cm; hold share 93.6 / 93.6 %; integers 0 different in 302,355
  satellite-epoch-signals, largest departure 0.0012 cycle (C). Re-count: "first lasting hold 44.2 / 44.2 min,
  paired +0.0 (25 sooner, 14 later, 58 equal); no lasting hold lost or gained; integers 0 different in 302,355
  satellite-epoch-signals; settled paired -0.03 cm (57 smaller, 26 larger)".
- The prior's error against pcCo's held slant ionosphere (C, this card's figures): RLc rms 26.7 mm, median 10.1,
  p95 57.0, rms z 0.95, |z| > 3 at 0.3 %; RLn rms 18.4 mm, median 5.8, p95 37.3, rms z 1.38, |z| > 3 at 1.6 %
  (76,440 common rows). The six-nearest set changes once every 40.3 satellite-minutes; the step of the correction at
  a set change has median 9.6 mm, p95 42.7, largest 101.1, against 6.3 and 24.9 mm otherwise. The error state's time
  constant falls from 1030 to 223 s (median over starts). At UKIA, rms z 1.03 to 2.03.

### RLn20 against RL20 (the six-nearest fit at cut 20)

- First lasting hold paired +0.0 min (31 sooner, 13 later, 54 equal), none lost or gained; settled -0.15 mm;
  integers 0 different in 309,621 (C). Re-count: "+0.0 min (31 sooner, 13 later), none lost or gained, 0 integers
  different in 309,621, settled -0.01 cm". RL20 against RLc (re-count, earlier): 44.2 to 42.2 min, paired -1.0
  (64 sooner, 7 later).
- Against RLc -1.0 min (68 sooner, 7 later); against RLn -1.0 (64 sooner, 6 later) with 2 starts worse by more than
  0.5 cm (318_09_tdls 1.09 to 1.85 cm, 318_18_tdls 16.82 to 17.40) (C, `rln20_extra.txt`).
- Prior error (C, this card's figures): RL20 rms 39.1 mm, median 12.0, rms z 1.45; RLn20 32.5 mm, 6.8, rms z 2.54.
  Set change once every 35.4 satellite-minutes, step median 19.7 mm against 7.6 otherwise (p95 74.1 against 40.3).
  Time constant 1163 to 249 s.

### RQ99 (the pair, plane at cut 20, bar 0.99)

| against | first lasting hold | paired (sooner / later / equal) | settled, worse > 0.5 cm | hold share | integers different |
|---|---|---|---|---|---|
| pcCo99 | 41.50 to 29.00 min | -11.0 (82 / 1 / 14), 1 gained (318_18_mcso), 0 lost | -0.08 mm, 1 (316_09_p381 1.57 to 2.21 cm) | 92.9 to 96.8 % | 0 in 304,795 |
| RL20 | 42.25 to 29.00 | -11.0 (94 / 1 / 3) | -0.20 mm, 0 | 93.6 to 96.8 % | 0 |
| S1h | 47.75 to 29.00 | -16.0 (95 / 1 / 2) | -0.05 mm, 1 | 93.8 to 96.8 % | 0 |

C, `rq99_grade.txt`; largest departure 0.0015 cycle. Re-count against pcCo99: "41.8 to 29.0 min, paired -11.0
(82 sooner, 1 later: 318_18_tdls +2.5), one gained, none lost, integers 0 different in 304,795; against pcCo 50.5 to
29.0, paired -19.5 (94 sooner, 1 later); time to 10 cm paired -19.0 min, to 5 cm -11.5; settled paired -0.01 cm".
By site against pcCo99 (C, paired first lasting hold): CABL 0.0, COND -11.25, MCSO -12.0, OAKR -13.5, P381 -9.75,
TDLS -11.25, UKIA -13.5 min.

### RQc99 (the pair, plane at cut 30, bar 0.99): the figure of record

| against | first lasting hold | paired (sooner / later / equal) | settled, worse > 0.5 cm | hold share | time to 10 / 5 cm, paired | integers different |
|---|---|---|---|---|---|---|
| pcCo99 | 41.50 to 31.75 min | -8.5 (81 / 2 / 14), 1 gained (318_18_mcso), 0 lost | 0.00 mm, 1 (316_09_p381 1.57 to 2.26 cm) | 92.9 to 95.7 % | -16.0 / -9.75 min | 0 in 304,521 |
| RQ99 | 29.00 to 31.75 | +1.25 (7 / 63 / 28) | +0.22 mm, 2 (318_18_oakr 2.97 to 14.21 cm, 316_21_tdls 1.00 to 1.68) | 96.8 to 95.7 % | 0.00 / +0.50 | 0 in 334,189 |
| RLc | 44.25 to 31.75 | -10.5 (91 / 3 / 4) | -0.05 mm, 1 (318_18_oakr 3.53 to 14.21) | 93.6 to 95.7 % | -5.0 / -10.0 | 0 |

C, `rqc99_grade.txt` (not re-counted at the time of writing); largest departure 0.0015 cycle against pcCo99, 0.0010
against RQ99. Against pcCo99 the two later starts include 318_18_oakr (131.5 to 138.5 min).

| site | paired first lasting hold against pcCo99 (min) | time to 10 cm (min) | against RQ99 (min) |
|---|---|---|---|
| CABL (outside the hull, seed refused) | 0.0 | 0.0 | 0.0 |
| COND | -9.5 | -23.0 | +2.0 |
| MCSO | -11.0 | -16.5 | +2.0 |
| OAKR | -9.25 | -15.0 | +1.25 |
| P381 (seed refused) | -6.25 | -18.25 | +2.25 |
| TDLS | -11.5 | -18.25 | +0.5 |
| UKIA | -10.0 | -17.0 | +2.75 |

318_18_oakr (C). First lasting hold and settled value by row: pcCo and pcCo99 131.5 min / 22.91 cm, RLc 92.0 /
3.53, RL20 85.0 / 3.36, S1h 138.5 / 16.84, RQ99 82.5 / 2.97, RQc99 138.5 / 14.21. No held epoch above 10 cm in any
row. RQc99 holds late there, as S1h does; the settled median from minute 60 is taken mostly before that hold. It is
not a wrong hold, and it stays below pcCo99's 22.91 cm.

### The gate census before the first hold

C, `manager_tools/orgn_gate_census.py`; refusing epochs from minute 5 to the first hold; 98 starts each, none
without a hold in 120 min.

| row | refusing epochs | share: ratio test / success rate | last ten minutes: success rate / ratio test | gate of the last refusing epoch |
|---|---|---|---|---|
| pcCo | 10,420 | 61.7 / 31.8 % | 68.0 / 22.3 % | fixed 93, ratio 5 |
| RLc | 9,184 | 53.4 / 39.3 % | 68.5 / 23.1 % | fixed 93, ratio 4, pair fraction 1 |
| RL20 | 8,821 | 50.2 / 42.1 % | 71.6 / 19.5 % | fixed 93, ratio 4, pair fraction 1 |
| pcCo99 | 9,014 | 71.1 / 21.5 % | 50.5 / 40.3 % | fixed 93, ratio 5 |
| RQ99 | 6,261 | 57.0 / 34.1 % | 55.0 / 36.3 % | fixed 96, ratio 2 |
| RQc99 | 6,772 | 58.3 / 32.4 % | 56.5 / 35.9 % | fixed 95, ratio 3 |

RLn (C, `rln_grade.txt`): last ten minutes success rate 70.1 %, ratio test 20.5 %. Where the success-rate gate
refuses, the success probability has median 0.0000 in every row; none at or above 0.99.

### The float offset before the first hold

C, `manager_tools/orgn_float_by_site.py`; minute 10 to the first hold, mean East / Up in cm (starts with Up above 0,
of n).

| site | pcCo | pcCo99 | RLc | RQ99 | RQc99 |
|---|---|---|---|---|---|
| CABL | -2.4 / +5.3 (7/14) | -2.8 / +5.4 (7/14) | -2.4 / +5.3 (7/14) | -2.8 / +5.4 (7/14) | -2.8 / +5.4 (7/14) |
| COND | -16.4 / +9.5 (14/14) | -19.1 / +11.0 (14/14) | -5.2 / +4.7 (14/14) | -2.9 / +1.0 (9/13) | -4.6 / +2.1 (10/14) |
| MCSO | -13.1 / +9.2 (13/14) | -13.9 / +10.4 (12/14) | -4.1 / +5.7 (11/14) | -4.2 / +2.6 (10/14) | -4.6 / +3.4 (10/14) |
| OAKR | -7.2 / +7.0 (8/14) | -7.0 / +8.7 (8/14) | -2.2 / +3.1 (8/14) | -2.7 / +2.3 (8/14) | -1.8 / +1.1 (7/14) |
| P381 | +1.7 / +1.2 (9/14) | +2.1 / +1.4 (9/14) | +1.3 / +0.8 (7/14) | +1.0 / +1.2 (9/14) | +1.3 / +1.6 (7/14) |
| TDLS | +0.9 / +8.2 (10/14) | +1.6 / +8.2 (10/14) | +2.9 / +6.5 (10/14) | +2.2 / +7.3 (12/13) | +4.4 / +5.0 (12/14) |
| UKIA | +5.2 / +3.6 (6/14) | +5.5 / +5.4 (7/14) | +3.8 / +4.3 (9/14) | +3.5 / +1.9 (9/14) | +3.6 / +2.1 (9/14) |
| all | -4.5 / +6.3 (67/98) | -4.8 / +7.2 (67/98) | -0.8 / +4.4 (66/98) | -0.8 / +3.1 (64/96) | -0.6 / +3.0 (62/98) |

RL20 all -0.8 / +4.1 (67/98), S1h -3.5 / +3.9 (63/98) (C, `rq99_grade.txt`).

### The prior's z before the first hold

C, `z_prehold.py`; ionosphere rows with `valid` 1, the plane's reference satellite left out. The z against a held
reference, (correction - reference) / stated sigma, takes the held slant ionosphere of a row without the ionosphere
file (pcCo, pcCo99, S1h) from that row's own first lasting hold on.

| row | rows | before the first hold | of these with a held reference | reference z above 3 before the first hold | innovations tested before the first hold | innovation z above 3 before the first hold (all epochs) |
|---|---|---|---|---|---|---|
| RQ99 | 167,329 | 30,911 | 28 (0.1 %) | 0 | 28,519 | 1 (21) |
| RQc99 | 120,594 | 23,023 | 90 (0.4 %) | 0 | 19,898 | 0 (45) |

The innovation z is the engine's own test, 4 x innovation / bound (bound = 4 sigma). The held-reference z cannot be
read before the first hold: the rows without the ionosphere file that give the reference hold later (RQ99 against
pcCo99 and S1h: paired -11.0 and -16.0 min; RQc99 against pcCo99: -8.5), so at most 0.4 % of the rows before the
first hold have one. The managing session accepted this
limit and ordered no further reader.

### The managing session's rulings (2026-12-05 night, in its words)

After RLn:

> "(a) The nearest fit is not the regional question's fit on RLn's evidence: equal outcomes and a stated sigma that
> is optimistic (your z 1.38). RLn20 runs on; read it against RL20. Unless it gains more than a minute over RL20 with
> no start worse by 0.5 cm, the plane at cut 20 stays the base and the nearest fit goes to the later list with the
> note 'its stated sigma needs a scale'."

> "(b) RPn / RPn20 (bar 0.999) are NOT run."

> "in the LAST TEN MINUTES before the first hold the success-rate gate refuses at 68.0 % of the epochs in pcCo,
> 68.5 % in RLc, 70.1 % in RLn (ratio test 22.3 / 23.1 / 20.5 %). At the bar 0.99 (pcCo99) the success-rate share
> falls to 50.5 % and the ratio test's rises to 40.3 %. So every regional row so far was read through a bar that is
> about to go to the author at 0.99."

After RQ99:

> "(a) The nearest fit goes to the later list on both cuts, with 'its stated sigma needs a scale' (your z 1.38 and
> 2.54)."

> "(b) The plane is the regional question's fit."

> "(c) Your note that the plane's sigma at cut 20 is itself optimistic (z 1.45 against 0.95 at cut 30) decides the
> next row: the figure that goes to the author must rest on a prior whose stated sigma is honest."

### State

Nothing armed. The row package RPn / RPn20 (`make_pkg.py`) was written and is not run (ruling b). Later list: the
six-nearest fit, with the note "its stated sigma needs a scale". Arming the pair needs a regional wire message that
carries the ionosphere plane and the wet delay; neither piece is on the wire today.

## 2026-12-16: continued in card ORG4

The regional pair on the Oregon network with Galileo, on the reference files of int `b68534f` with one loading source, is in card [ORG4](ORG4_oregon_two_systems_regional_pair_2026-12-16.md) (cases (a), (c-a), (b), (c-bi), (c-b), 98 starts each). The figures of this card stand as written: they were read on engine m1205r16 with other settings and no loading at 26 stations, and are not comparable with ORG4's rows.
