# PCD: the user's phase-colour dose, one per network or one per receiver (continuation of card ORG2)

**STATUS**

- **id:** PCD
- **topic:** user-ar
- **status:** open
- **summary:** Opened 2026-12-05 (night) at the managing session's order, continuation of card
  [ORG2](../../refound/ORG2_oregon_bed_24h_first_hold_2026-12-05.md) at the 60 KB bar. How the user's phase-colour
  doses were measured, whether a receiver's own dose is real, and row cmbD (each E26 receiver at its own dose measured
  with the day left out, against cmbC15 at the network's 0.0041 m / 171 s, engine m1205r15, 85 starts): bar iii failed
  (holds lost at bake, 15 starts worse after the hold), integers unchanged. Reopened 2026-12-16: the rule of 12-05
  (1/e lag) is superseded by the variance and low-frequency power read at the known position on rows without a
  column, calibrated on the simulator bed. Oregon (98 starts): 7 minutes sooner in and out of sample, own doses
  honest. The 17 global receivers on held-out days: neither dose passes its bars; neither goes into the reference
  files. With the regional pair on Oregon (392 starts) the dose gains 1.5 minutes on two systems and 5 on GPS only, and
  fails the bar of honesty in every row. Open: where a live user's dose comes from.
- **dates in the text:** 2026-12-05, 2026-12-06, 2026-12-16, 2026-12-17
- **knobs / posture:** none changed; no key added; nothing armed; no build. The keys read are
  `network.phase_colour_sigma_zen_m` and `network.phase_colour_tau_s` (2026-12-05), the user keys
  `network.closed_loop.user_colour_sigma_zen_m`, `user_colour_tau_s` and `user_colour_elev_floor_deg` (2026-12-06 on).
- **code:** none. Engines `D:/GnssProcessorSupport/gates/exe/x64-Release/gnss_processor_m1205r15.exe` (2026-12-05),
  m1216r32 and m1216r33 (2026-12-16).
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_cmbD_<doy>_<rx>` (85); read only: `_rap_cmbC15_*`,
  `_rap_agu3_r13_*`, `_rap_ufcr_*` in the same folder. 2026-12-16: `D:/GnssProcessorSupport/runs_oge` (Oregon rows),
  `D:/GnssProcessorSupport/runs_dose` (global rows without a column and the held-out rows).
- **source:** the files of `D:/GnssProcessorSupport/gates/orgn_step1/pcol/`: the dose note
  `NOTE_colour_dose_2026-12-05.txt`, the own-dose check `e26_own_dose.py` (`e26_own_dose.txt`), the doses with each
  day left out `e26_dose_loo.py` (`e26_dose_loo.txt`, `.csv`), the row's arms `make_cmbD.py`
  (`arm_cmbD_keydiff.txt`) and its reader `cmbd_grade.py` (`cmbd_grade.txt`); the managing session's order and
  ruling of 2026-12-05 (night). 2026-12-16: `D:/GnssProcessorSupport/gates/oregon_ge_2026-12-16/DOSE_SPEC.md` and
  `DOSE_GLOBAL_SPEC.md` with their readers, and the managing session's orders and ruling of that day.

**Outcome.** The 1/e rule of 2026-12-05 read only the fast part of the user's error and is superseded: the variance
and the low-frequency power read at the known position on rows without a column, calibrated on the simulator bed
(whose own 4.9 mm / 300 s it gives back). On Oregon the matched dose (2.31 mm / 865 s) holds 7 minutes sooner
than 4.1 mm / 171 s, in and out of sample, with 0 integers different. On the 17 global receivers today's dose already
has about the right variance; on held-out days neither the pooled nor the own dose passes its bars, and neither goes
into the reference files. Open: a live user's source of its dose.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 2026-12-05 night: the colour dose per receiver, closed (dose note, own-dose check, row cmbD, ruling)

Marks: C computed, R read. Files in `D:/GnssProcessorSupport/gates/orgn_step1/pcol/` unless named. Nothing built, no
key added, nothing armed.

**The doses and how they were measured** (R, `NOTE_colour_dose_2026-12-05.txt`). The bed's 0.0049 m / 300 s / floor
20 is the sim fixture's own truth (median of its receivers), not a measurement. E26's 0.0041 m / 171 s / floor 0 and
Oregon's 0.0022 m / 129 s / floor 0 come from the residual-scale rule: sigma = 4.9 mm x (the user's centred
between-satellite post-fit phase rms before the first hold) / 2.110 mm (the bed's), tau = 300 s x (the 1/e lag in
30 s epochs) / 7 (the bed's). E26: 17 receivers, 85 starts, about 3.5 h of pre-hold data a receiver. Oregon: 7
receivers, 98 starts, about 11 h a receiver. Per receiver the E26 value spans 1.62 to 7.04 mm and 129 to 900 s, within
each receiver make (type medians 3.81, 4.06, 4.01 mm); the same make reads 1.74 to 2.44 mm in Oregon. The rule reads
the user's residual, which carries the network correction's error at the user, so each number is the dose of the
network that serves the user, not of the receiver. A window shorter than the whole pre-hold span reads low (30 min:
about 0.7 of the site median; `dose_minutes.txt`), so a rover's first session cannot measure its own dose.

**The own-dose check** (C, `e26_own_dose.py`, no run). Per E26 receiver, its own dose (five days) against row cmbC15
(the column at 0.0041 m / 171 s) and the control agu3_r13 (no column). The float ratio (rms of 3D error over stated 3D
sigma, float epochs) rises with own sigma: Spearman rho +0.64 (p 0.006) at minutes 10 to 40 and +0.67 (p 0.005) at
40 to 70. The change of first lasting hold falls with it, not significantly: rho -0.40 (p 0.11). The control's own
ratio also rises with own sigma (rho +0.55, p 0.025), so part of the relation is the receiver, not the column. With
each day left out, 13 of 17 doses move under 5 % (`e26_dose_loo.txt`); bake, cibg, pohn and wtzz move on one day.

**Row cmbD** (pre-registered by the managing session before the run). cmbC15's 85 arms with
`network.phase_colour_sigma_zen_m` and `network.phase_colour_tau_s` set per start to the receiver's own dose measured
on its other four days (sigma to 0.01 mm, tau to whole seconds; `make_cmbD.py`, key differences
`arm_cmbD_keydiff.txt`), engine `gnss_processor_m1205r15.exe`, runs `D:/GnssProcessorSupport/runs_gps/_rap_cmbD_*`, 85
of 85 exit 0. Reader `cmbd_grade.py` (`cmbd_grade.txt`), against cmbC15.

| bar (written before the run) | result (C) | verdict |
|---|---|---|
| 0. the two identity starts first (144_scrz, 147_scrz: own dose rounds to cmbC15's) | closed-loop and satellite traces byte-equal at both | pass |
| i. per receiver, the float ratio moves toward 1; the spread across receivers narrows | 10 to 40 min: sd of ln ratio 0.434 to 0.398, median abs ln ratio 0.363 to 0.375, closer to 1 at 9 of 17. 40 to 70 min (15 receivers; harb and arht hold before minute 40): 0.502 to 0.411, 0.336 to 0.329, closer at 8 of 15. High-dose receivers fall toward or below 1 (pohn 1.31 to 0.62, bake 0.94 to 0.57); low-dose ones rise (cedu 0.66 to 1.04) | no clear narrowing |
| ii. first lasting hold by own dose: under 3.3 mm sooner, over 4.9 mm later or equal | under 3.3 mm: median -5.5 min (21 sooner, 2 later, 2 equal); 3.3 to 4.9: -0.5 (18, 10, 7); over 4.9: +37.0 (5, 19, 1), bake's four starts with no hold counted at the run's end; all 85: -0.5 (44 sooner, 31 later) | direction as written |
| iii. settled: none worse by more than 0.5 cm, no lasting hold lost | 15 starts worse by more than 0.5 cm (largest 143_bake 1.39 to 4.00 cm, 145_cibg 2.19 to 4.69, 146_wtzz 3.15 to 5.59, 146_pohn 10.16 to 12.39); 4 lasting holds lost, all bake (days 143, 144, 146, 147: no hold at all in 180 min, held share 0.0 against 0.54 to 0.71); median change +0.10 mm | FAIL |
| iv. held integers free of frames (`manager_tools/user_int_pairs.py`); starts above 5 cm by name | 0 different in 220,092 satellite-epoch-signals, largest departure 0.0017 cycle; 13 starts above 5 cm in either row, new: 146_wtzz, 143_pohn | pass |

The managing session's own count (2026-12-05 night) agrees: four lasting holds lost (bake), two gained (144_utqi,
146_pohn); first lasting hold paired -0.5 min over the finite pairs (42 sooner, 27 later), cibg, pohn and quin later
by 22 to 64 min; hold share from minute 60 lower at 24 starts.

**Likely cause, untested** (R, `e26_dose_loo.txt`). Of the receivers above 4.9 mm, all but quin have a lag
correlation that stays above 1/e through the 20 lags searched on most days; the rule maps that to the search's cap,
21 lags, tau 900 s (bake on 4 of 5 days, 129 s on day 145; cibg on 4 of 5). The high group so gets the largest sigma
and a tau five times cmbC15's 171 s. bake's four starts without a hold are its four 900 s days; its 129 s day holds.
The cap of the lag search, more than the sigma, is the likely stop of the holds.

**Ruling** (the managing session, 2026-12-05 night). Measured harm (holds lost, settled worse at 15 starts): no
posture with a receiver's own dose goes to the author; the colour state stays at one dose per network in the package.
The likely cause is recorded as untested. Two rows go to the later list, neither prepared nor run: the separating row
(own sigma with tau at 171 s) and a one-sided rule (own dose only where lower than the network's; the under-3.3 mm
group gained 5.5 min at 21 of 25 starts). The close-out opens no new thread.

## 2026-12-06: Oregon's own dose in the armed form, decision D1 as the author ruled it

Decision D1 of `D:/GnssProcessorSupport/gates/baseline_armed_2026-12-06/ROW.md` asked which phase-colour dose the
Oregon bed's users take in the GPS-only reference as armed (int 91ec203: the field files arm 0.0041 m / 171 s / floor 0
in `network.closed_loop.user_colour_*`). The author's words, about 09:44 on 2026-12-06, relayed by the managing session:
"Yes, Oregon's own". The Oregon bed's user arms carry Oregon's own dose, 0.0022 m / 129 s / floor 0 (from pcCo, the
residual-scale rule of the 2026-12-05 section above), in the user keys; every other key is the field file's as armed.
The generated reference files and `config/` are unchanged.

Four rows of the same 98 starts (7 receivers, 24 h networks `runs_orgn/_rap_b17n_n<day>_24` replayed, m1205r17
products), each with the latch key `network.closed_loop.code_latch_bias_coverage`; B17Pko, BC20_orgo and BA20_org
also carry the rest of the float package, B17Rko does not:

| row | dose and key family | engine | first lasting hold, median (min) | against B17Rko, paired | settled (cm) |
|---|---|---|---|---|---|
| B17Rko | the reference as it stood plus the latch key (no colour state) | m1205r17 | 66.25 | | 1.72 |
| B17Pko | 0.0022 / 129 / 0 in `network.phase_colour_*` | m1205r17 | 41.50 | -24.00 (97 sooner, 0 later; 1 hold lost, 318_18_mcso) | 1.51 |
| BC20_orgo | 0.0022 / 129 / 0 in `network.closed_loop.user_colour_*` (as decided) | m1206r20 | 41.50 | -24.00 (97 sooner, 0 later; 1 hold lost, 318_18_mcso) | 1.51 |
| BA20_org | 0.0041 / 171 / 0, the field file's, in the user keys | m1206r20 | 55.00 | -9.00 (78 sooner) | 1.51 |

Paired, BC20_orgo against B17Pko: 0.00 min, 97 equal, the one start without a lasting hold the same in both; the
closed-loop traces (`logs/closed_loop_trace.csv`, `logs/closed_loop_sat_trace.csv`) byte-equal at 98 of 98 starts; held
integers free of frames 0 different in 304,975 satellite-epoch-signals. BC20_orgo against BA20_org: -12.00 min (85
sooner, 10 later, 2 equal; 1 hold lost), settled -0.30 mm paired, hold share 92.1 to 92.9 %. Per receiver against
B17Rko: cabl -27.25, cond -19.25, mcso -20.50, oakr -30.00, p381 -24.75, tdls -20.25, ukia -28.25 min, every
paired start sooner (mcso 13 paired: the start 318_18_mcso has no lasting hold). The move of the dose from the network
keys to the user keys and the engine change (m1205r17 to m1206r20) change nothing on the Oregon users; both rows carry
the latch key; the field file's dose costs them 12 minutes to the first lasting hold.

Source: `D:/GnssProcessorSupport/gates/baseline_armed_2026-12-06/`: arms `make_armed.py` (families `orgo_` and `org_`,
`verify_armed.txt`), list `armed_batchC_arms.txt`, `bytecmp_orgo.txt`, `grade_armed_orgo.txt`, `grade_armed_org.txt`,
ROW.md sections 9 and 10; the managing session's re-count `gates/handover_2026-12-06/oregon_recount.py`.

## 2026-12-16: the dose read from variance and low-frequency power at the known position; Oregon in and out of sample, the global users

Source: `D:/GnssProcessorSupport/gates/oregon_ge_2026-12-16/`: `DOSE_SPEC.md` (sections 1 to 11.1) and
`DOSE_GLOBAL_SPEC.md` (sections 1 to 6), each with its forecasts written before the runs. Marks: shown, likely. No key
added, no build, nothing armed. Every row changes only `network.closed_loop.user_colour_sigma_zen_m`,
`network.closed_loop.user_colour_tau_s` (and in the measuring rows the floor) and the product path of its source case
(asserted by its writer).

### The rule of 2026-12-05 is superseded (shown)

The rule of the section above (sigma from the centred between-satellite post-fit phase rms before the first hold, tau
from the 1/e lag, both scaled to the simulator bed) reads the fast part of the error. On the Oregon users of today's
posture it gives 1.3 mm / 43 s (tau at the rule's floor of one lag). Run on those users (row (a-d), 98 starts, engine
m1216r32), that dose holds 15.0 minutes sooner than today's 4.1 mm / 171 s but puts 349 minutes over three stated
sigmas against 0.5 (172 at TDLS, 141.5 at OAKR) and loses 2 holds.

**The reading that replaces it** (`og_power.py`, `og_power_cal.py`, `og_power_match.py`):
- Rows whose colour column holds nothing (sigma 1e-5 m; `make_zero.py`, `make_gz.py`), since a column takes the slow
  part before the residual is written.
- On held arcs (four satellites or more held, both bands): the ionosphere-free between-satellite post-fit phase
  residual, moved to the known position along the line of sight from the final orbits, less the epoch's common part
  and one wet delay per 300 s, scaled to the zenith with no elevation floor.
- The coloured variance from an exponential fitted to lags 1 to 10 of the pooled autocovariance; the low-frequency
  power with a Bartlett taper at 40 and 80 lags of 30 s; both calibrated on the simulator bed of truth products
  (kv 0.998, kp 1.730 at 40 lags and 1.629 at 80); the slow time corrected for the taper of one exponential (tau*,
  at 80 lags).
- Starts with a wrong-looking hold are left out (their residual carries the wrong integers).
- **Check where the answer is known:** from the simulator's users on its own network's products the reading gives
  5.11 mm / 298 s (GPS only, 59 starts) and 5.00 mm / 345 s (two systems, 60), against the simulator's 4.9 mm / 300 s.

### Oregon (GPS only, the stage's case (a) users, 98 starts, 2026 days 316 and 318; shown)

Pooled 2.31 mm / 865 s: a third of today's variance (2.31^2 against 4.1^2) and 1.6 times its slow power (9,231 against
5,749 mm^2 s). Per receiver 1.42 to 3.22 mm and 455 to 1,670 s. Two systems (rows OGbz): GPS 2.37 mm / 932 s, Galileo
2.03 mm / 1,063 s.

| row, against (a) (4.1 mm / 171 s, first lasting hold 52.75 min) | paired median; sooner / later | minutes over three sigmas ((a): 0.5) | holds lost | integers different |
|---|---|---|---|---|
| (a-d), the 1/e rule, 1.3 mm / 43 s | -15.0; 82 / 15 | 349.0 | 2 | 0 of 275,332 |
| (a-P), pooled, measured on both days | -6.50; 93 / 2 | 12.0 (11.0 at TDLS) | 0 | 0 of 290,600 |
| (a-R), each receiver's own, both days | -7.50; 84 / 8 | 1.5 | 0 | 0 of 290,386 |
| (a-Px), pooled, measured on the other day | -7.0; 93 / 3 | 14.5 (13.0 at 318_18_tdls) | 0 | 0 of 290,530 |
| (a-Rx), each receiver's own, the other day | -7.0; 85 / 7 | 2.5 | 0 | 0 of 289,776 |

- **The gain is not an in-sample effect:** doses measured on one day buy 7.0 minutes on the other. The receivers' own
  doses stay honest; the pooled dose understates TDLS, in sample and out.
- One start of (a-Rx) is 18.5 minutes later (316_15_mcso): it runs with the other day's larger MCSO dose (3.62 mm /
  1,280 s), `success_rate` refuses it from minute 38 to 54.5, and it then holds the same five integers.

### The global users (17 receivers, two lineages; shown)

Measured on days 143 to 147 (462 column-free starts, engine m1216r33), 5 h rows, WTZZ00DEU apart:

| | GPS only | two systems (GPS and Galileo pooled) | today's dose |
|---|---|---|---|
| sigma (mm) / tau* (s) | 3.31 / 1,940 | 3.46 / 1,685 | 4.1 / 171 |
| 2 sigma^2 tau* (mm^2 s) | 42,556 | 40,417 | 5,749 |

Two thirds of today's variance and 7 times its slow power: on these users today's dose has about the right variance
and a seventh of the power, where in Oregon it had about the right power and three times the variance. Per receiver
1.91 to 6.31 mm and 560 to 15,700 s. Without a column, 3 of 462 starts held wrong sets that the base rows avoid, and
GPS-only users held 12 to 13.5 minutes sooner.

**Rows on the held-out days 153 to 155** (doses from 143 to 147 only; 51 starts a row; base: round 31's armed cases,
`estimation.between_satellite_sd.pivot_needs_state` on; the control on m1216r33 equals them to the byte at 204 of 204
starts). Bars written before the runs: no wrong hold; minutes over three sigmas at most 1.01 times the control's; no
hold lost; none later by over 10 minutes without a reason read; the gain is the first lasting hold.

| row | paired median (min) | minutes over three sigmas, ratio to the control | holds lost | later by over 10 min | wrong hold |
|---|---|---|---|---|---|
| pooled, two systems, 3 h | +0.00 | 1.07 | 0 | 0 | none |
| pooled, two systems, 5 h | +0.00 | 2.51 | 0 | 0 | **154_wuh2**, 10.6 cm while held, one cycle on E13 and G11 |
| pooled, GPS only, 3 h | +3.50 | 1.16 | 1 | 6 | none |
| pooled, GPS only, 5 h | +2.00 | 0.76 | 1 (a wrong hold of the control's avoided) | 6 | none |
| own, two systems, 3 h | +0.00 | 0.72 | 0 | 5 | none |
| own, two systems, 5 h | +0.00 | 0.95 | 0 | 4 | none |
| own, GPS only, 3 h | +0.00 | 0.58 | 3 (UTQI) | 13 | none |
| own, GPS only, 5 h | +1.00 | 0.30 | 0 | 7 | none |

- **Neither dose passes, so the full set (272 + 122 a lineage) was not run.** The pooled dose gains no time, is less
  honest in three rows of four and holds one wrong set that the 0.20 m rule of the wrong-looking holds does not catch
  (the integers against the control and the minutes over three sigmas do). The receivers' own doses are more honest
  in every row and avoid the control's two wrong-looking holds, but cost time where the dose is large (UTQI, POHN,
  CIBG, ASCG). The later starts wait at `ratio_low` and `success_rate`.
- **The managing session's ruling (2026-12-16):** neither dose goes into the reference files. From now on every user
  row is judged by its integers against its control and by the minutes over three sigmas, the 0.20 m rule only beside
  them.

### Open: where a live user's dose could come from (likely; not tested)

Three sources, in the order a user has them (`DOSE_GLOBAL_SPEC.md` section 6):
- **Its class of antenna and receiver**, known at switch-on. On the 17 receivers the class says something about the
  slow time (nine choke rings and two LEIAR25 domes with a reading: median 2,525 s; four plain antennas: 565 to
  3,190 s) and little about the size (the same JAVRINGANT_DM reads 1.92 mm at ARHT and 6.09 mm at POHN).
- **Its own held arcs after the first hold**, when it knows its position to a centimetre. Its own column's estimate
  must be added back, a wrong hold must not feed the reading (the user would begin only from holds the network's
  products confirm), and the slow power at 40 minutes takes hours of held data.
- **The stations near it.** Each network station knows its position and forms the same residual every epoch, so the
  network could read every station's dose all day and send a regional value with its corrections, as the regional
  ionosphere plane is sent. The part of the error that comes from the corrections grows with the distance to the
  stations: about 9,000 mm^2 s on Oregon's dense network, about 40,000 on the global one.

Two rows with the regional pair on Oregon decide whether a dose belongs in the stream (the managing session's order
of 2026-12-16); their results go below.

## 2026-12-16 (late): the regional pair and the matched dose together, Oregon

Source: `D:/GnssProcessorSupport/gates/oregon_ge_2026-12-16/DOSE_SPEC.md` section 12 (forecast written 21:12 before the
runs) and 12.1 (results). 392 starts, every exit 0; doses measured on the other day; each row on its base's engine
(m1216r32 for the GPS-only rows, m1216r33 for the two-system rows). The two-system dose is one value for both systems
(the user has one key): GPS and Galileo arcs in one autocovariance, each system weighted by its held arc-epochs
(2.35 mm / 995 s from day 318, 2.08 mm / 960 s from day 316). Marks: shown.

| row, against its base with the full pair | paired median (min); sooner / later | minutes over three sigmas: row / base | holds lost | integers different |
|---|---|---|---|---|
| GPS only, pooled dose | -5.00; 91 / 5 | 28.5 / 14.5 | 0 | 0 of 324,993 |
| GPS only, each receiver's own | -4.75; 87 / 9 | 21.5 / 14.5 | 0 | 0 of 324,945 |
| two systems, pooled dose | -1.50; 69 / 4 | 4.0 / 0.0 | 0 | 0 of 736,651 |
| two systems, each receiver's own | -1.50; 70 / 4 | 5.5 / 0.0 | 0 | 0 of 737,055 |

- The two-system minutes over three sigmas are all held, at 4.4 to 6.4 cm with right integers: the dose states a 3D
  sigma 15 to 25 % smaller after the hold for about the same error. The GPS-only ones are mostly the float of the
  slow 18:00 hour of day 318 (TDLS and OAKR).
- Every row fails the bar of honesty (minutes over three sigmas at most the base's plus 1 %). The managing session's
  rule of the order (rest the subject if (c-b) gains under a minute and stays at 0.0; a record of 10 bytes a station if
  GPS-only with the pair gains 7 minutes again) meets neither branch: (c-b) gains 1.5 minutes but loses honesty, and
  GPS-only with the pair gains 5, not 7. Nothing is armed; the decision is the managing session's.

## 2026-12-17: why an honest float holds sooner (from card USF)

Card [USF](USF-USER-UNSETTLED-FLOAT.md)'s Oregon runs of 2026-12-17 measured the user's float against the integer it is
later held at: in the reference case the float states 1.45 to 1.6 times its error in its first minutes (z 0.62 to 0.69,
GPS only and two systems with the regional pair), and the fixing tests (ratio 4, success rate 0.99, pair test) were set
on floats of that kind. A float whose stated sigma is honest passes those tests sooner and nearer their margin. Likely,
the minutes the dose gains come from the same source, and so does the honesty bar the two-system dose rows fail (a
stated 3D sigma 15 to 25 % smaller after the hold for about the same error, section 2026-12-16 late). Not measured: the
dosed float's offset against its later integer before the hold.
