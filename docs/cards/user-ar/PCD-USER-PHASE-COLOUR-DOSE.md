# PCD: the user's phase-colour dose, one per network or one per receiver (continuation of card ORG2)

**STATUS**

- **id:** PCD
- **topic:** user-ar
- **status:** parked
- **summary:** Opened 2026-12-05 (night) at the managing session's order, continuation of card
  [ORG2](../../refound/ORG2_oregon_bed_24h_first_hold_2026-12-05.md) at the 60 KB bar. How the user's phase-colour
  doses were measured, whether a receiver's own dose is real, and row cmbD (each E26 receiver at its own dose measured
  with the day left out, against cmbC15 at the network's 0.0041 m / 171 s, engine m1205r15, 85 starts): bar iii failed
  (holds lost at bake, 15 starts worse after the hold), integers unchanged. Parked: two follow-ups wait on the later
  list (own dose only where lower than the network's; own sigma with the network's time constant), neither prepared.
- **dates in the text:** 2026-12-05
- **knobs / posture:** none changed; no key added; nothing armed; no build. The keys read are
  `network.phase_colour_sigma_zen_m` and `network.phase_colour_tau_s` (round-16 user keys
  `network.closed_loop.user_colour_*` not used).
- **code:** none. Engine `D:/GnssProcessorSupport/gates/exe/x64-Release/gnss_processor_m1205r15.exe`.
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_cmbD_<doy>_<rx>` (85); read only: `_rap_cmbC15_*`,
  `_rap_agu3_r13_*`, `_rap_ufcr_*` in the same folder.
- **source:** the files of `D:/GnssProcessorSupport/gates/orgn_step1/pcol/`: the dose note
  `NOTE_colour_dose_2026-12-05.txt`, the own-dose check `e26_own_dose.py` (`e26_own_dose.txt`), the doses with each
  day left out `e26_dose_loo.py` (`e26_dose_loo.txt`, `.csv`), the row's arms `make_cmbD.py`
  (`arm_cmbD_keydiff.txt`) and its reader `cmbd_grade.py` (`cmbd_grade.txt`); the managing session's order and
  ruling of 2026-12-05 (night).

**Outcome.** One dose per network stays: the user's phase-colour state keeps the network's measured value (E26
0.0041 m / 171 s). A receiver's own dose was measured (17 E26 receivers, 1.62 to 7.04 mm and 129 to 900 s) and is
not pursued. Row cmbD lost every lasting hold at bake on four of five days and left 15 starts worse by more than
0.5 cm after the hold; held integers were unchanged. The likely cause, untested: the lag search's cap gives the
high-dose receivers a 900 s time constant, five times the network's, and the holds stop on those days.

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
