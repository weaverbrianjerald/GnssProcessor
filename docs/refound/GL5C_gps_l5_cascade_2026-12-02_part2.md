# GL5C part 2: the in-run band-5 phase-bias drift estimate (card GL5C, from 2026-12-03)

**STATUS**

- **id:** GL5C-part2
- **topic:** network-vehicle
- **status:** open
- **summary:** The results of card GL5C from 2026-12-03 on, in a file of their own because the card's file reached the 60 KB bar. Hour 6 of the 6 h field pair read from disk, then the in-run estimate of each GPS satellite's band-5 phase-bias drift under its own key (`network.sat_phase_bias_drift`, default off, ledger UNVALIDATED): the statistic, its null and level, the measured rate, the events at both edges and the re-validation of held L5 integers at an entry. Then the E26 row of the complete L5 posture and, from disk, a proposal for the band-5 tree's uncertified re-hosts.
- **code:** branch `net/pb-drift-2026-12-03` (worktree `D:/GnssProcessorSupport/worktrees/pbd`) on the merged tip `int/2026-12-01` at 85488fe; engine `gnss_processor_gl5h.exe`.
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_pbd{0,1}_{s_6,n146_6,n147_2}`; tools and readings `D:/GnssProcessorSupport/gates/gl5/` (`pbd_*`, `guam_read_pbd*`, `hour6*`).
- **source:** [GL5C](GL5C_gps_l5_cascade_2026-12-02.md) (sections 1 to "night 2": the cascade, the one band-5 family, the Block IIF drift as the cost of hours 3 to 6); the managing session's order of 2026-12-03 12:45.

**Outcome.** The estimate selects the drifting satellites from each satellite's own data: on two field days only Block IIF satellites enter (10 of 11 on day 146, all 11 on day 147), with no block table. On the simulator no satellite enters and the arm is byte-identical to the family arm. On field day 146 the pair in hours 3 to 5 is within 1 point of two bands (+0.80, +0.55, -0.33) and the IIF monitor releases fall from 68 to 6, but hour 6 stays 1.74 points under, all of it at GUAM00GUM and SVTL00RUS, as with the diagnostic class. The E26 row of the complete L5 posture (`e26l5`, engine `gl5h`, against `agu3_rpbx`): the pair over hours 3 to 6 is at or above two bands on the simulator and four of five days, hour 6 under on every field day, 0 wrong and 0 differing integers; users level in the paired medians, hold share after 60 minutes 95 to 90 % pooled. A proposal for the uncertified band-5 re-hosts stands for decision. The WUH2 case (a two-band user on the three-band products, day 146) is a wrong user fix, not an unmarked step. The three-band network leaves the L1/L2 products a two-band user reads within millimetres of the two-band network's, against CODE and the truth (the 1 to 2 cm first reported was a sign error of the measurement, corrected). The cut certification (`network.ring_fix.cascade_cut_certify`) holds 214 of day 146's 234 cut releases again at once with no integer changed (L5 hour 6: 79.8 to 87.1 %); the three-band user's hold share is its own third band's.. The MW zero-estimate rule at the network (`network.cycle_slip.mw_zero_slip_is_outlier`) removes no refloat: the flags it dismisses (1,079 on day 146 in 6 h) were never refloated; it changes one common-band response and no held integer. Not armed. The closing E26 row (cut certification on round 3's engine, users with the zero-estimate rule) is in [part 3](GL5C_gps_l5_cascade_2026-12-02_part3.md).

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 2026-12-03: hour 6 from disk, and the in-run band-5 drift estimate

**The item** (managing session, 12-03 12:45): build the in-run estimate of the satellite band-5 phase-bias noise under
its own key, on the merged tip. Before or beside the build, read hour 6 from disk: the cuts on the IIIA satellites
and the pair's 1.7 points under the two bands.

### 1. Hour 6, from disk

Script `hour6.py`, output `hour6_n146.txt`; runs `gl5kf_n146_6`, `gl5kq_n146_6`, two bands `sfc_n146_6`.

- *The cuts come in bursts*, each in an epoch where the band-5 tree re-hosts an edge it cannot certify
  (`network_chain_edges.csv`, band L5Q, row `RehostUncertified`, cause `rehost_carry`).
  - In `gl5kf`, all 415 cascade cuts of the run fall in such epochs: 37 epochs, 5 to 61 cuts each. In hour 6 there
    are 144 cuts in 9 epochs, 61 of them at minute 317.5 (re-host VOIM00MDG/G18) and 36 at minute 348.5 (CHUR00CAN/G26).
  - In `gl5kq`, all 213 cuts fall in such epochs: 19 epochs, 26 at minute 356.5 (SOLO00SLB/G11).
- The moved side of an uncertified re-host carries an unknown band-5 step, so every held L5 link that crosses it is
  released, whatever its satellite's block. This is a **second cause, of the chain's band-5 frame events**, not of the
  drift. Nothing is built for it.
- *The pair's hour-6 loss is not on the cut links.*
  - In `gl5kf` 1,545 link-epochs are held with two bands and not in the run (505 the other way). 37 of them are on a
    (station, satellite) whose L5 link was cut in hour 6. By block: IIF 1,201, no L5 221, IIIA 123; most on G27, G26
    and G09; the run's state on them is refused (1,516; barred 543 on IIF).
  - In `gl5kq` 1,138 link-epochs are lost, 7 on cut links: GUAM00GUM 430 and SVTL00RUS 287 (the GUAM integers the IIF
    class moves, entry of the night).
- The hour-6 cost of the family base is the IIF drift (the same mechanism as hours 3 to 5); with the class, GUAM00GUM
  and SVTL00RUS.

### 2. The estimate as built

Key `network.sat_phase_bias_drift` (`enable` false, `window_s` 1800, `level` 1e-6), one ledger row (UNVALIDATED) and
every part in one commit: `include/network/carry/PhaseBiasDrift.hpp`, `src/core/network/carry/PhaseBiasDrift.cpp`,
the seam call before the ring fix's hold step, two entity fields (`satellite.pb_drift`, `los.pb_drift_arc`, cold
start), a run-end report, a fingerprint entry appended only when enabled, the counters, the epoch-contract row and
the unit suite `tests/network/test_phase_bias_drift.cpp`.

- *Statistic.* Per GPS satellite, the change over the window of the three-carrier combination free of geometry and
  ionosphere, D = (a1 P1 + a2 P2 + a5 P5) / a5 (L5 equivalent, a1 0.2851, a2 -1.5457, a5 1.2606 from the GPS
  frequencies), mean over the stations that track the satellite continuously for the whole window (at least 3). An
  arc restarts at a loss of lock, a gap or a change of signal; an arc step that departs from the satellite's median
  step by more than its screen (the stated step sigma or the pooled 1.4826 MAD, whichever is larger, inflated for the
  median's own noise) is cut.
- *Null and level.* White phase noise at the stated sigma (`filter.measurement_noise.phase_std_m`), carried through
  the combination (noise factor 1.5985) and the difference of two epochs. When the scatter of the station changes is
  larger than the null, the test uses the scatter with Student t on n - 1 degrees of freedom. Level 1e-6: about one
  false entry in ten days of 32 satellites at 30 s. The window is the drift's time scale from card L5T (addendum 2).
- *Rate.* A rejecting satellite's band-5 phase-bias column takes (|change| + se)^2 / window, the measured drift with
  its uncertainty, re-read every epoch while the satellite stays in the state; a satellite with no rejection keeps the
  stiff rate, so a satellite without drift (GPS III, the simulator) is unchanged by construction.
- *Events at both edges.* An entry (first rejection) and a leave (a full window after the last rejection) are each an
  event row (`network_events.csv`, tier PBDRIFT, `enter` / `leave`, satellite, z, level, the window's n, change, se
  and p) and counted at run end.
- *Re-validation.* At an entry, every held L5 cascade integer on that satellite is released with cause `drift` and
  goes back through the cascade's gate; nothing is carried blind across the change of model.

**Build and suite.** The managing session's 14:10 word: the unity build fails on 85488fe itself (two network
ionosphere files define the same names in an unnamed namespace), so the default build is used for Debug and Release
alike. Debug `gnss_tests`: 5,457 cases in 764 suites, 5,363 passed, 94 skipped, 0 failed (six shards, 488 s;
`gates/gl5/suite_pbd/summary.txt`). Lints: `nom_epoch_lint.py`, `nom_n4_verify.py --whole` (with the six cascade
members of the earlier work given their run-field rows), `ledger_render.py --check`, `make_golden_config.py --verify`.
One Release engine, `gnss_processor_gl5h.exe` (sha256[:16] 40e08f0256e7bb54); arm and control from it.

**Arms.** `pbd0` = the family arm `gl5kf` (one band-5 family, cascade with `cascade_rehost_keep`); `pbd1` = `pbd0`
plus `network.sat_phase_bias_drift.enable` true (the loader's window and level). Simulator and field day 146 at 6 h;
field day 147 at 2 h, made from the day-147 golden with the keys that make `gl5kf` from the day-146 golden.

### 3. Simulator, 6 h: byte-identical

- `products.txt` and every trace CSV of `pbd1_s_6` equal `pbd0_s_6` byte for byte, except three wall-clock columns
  (`network_datum_graph.csv` `ms`, `network_run_summary.csv` `loop_ms` and `ms_per_epoch`,
  `network_service_health.csv` `ms_per_epoch_window`); with those columns removed the three files are equal too.
- The stdout lines (epoch stamps, run path and timing lines removed) differ only by the three new run-end lines and
  the two entity fields' row counts (`pbd_sim_stdout_cmp.txt`).
- The control `pbd0_s_6` equals the family arm `gl5kf_s_6` of engine `gl5g` in the same sense.
- The estimate tested 20,331 satellite-epochs and rejected none: no entry, no leave, 0 released at an entry; 350,036
  arc steps screened, 0 cut.
- Truth: pair 221,905 held link-epochs right, 0 wrong; L5 210,801 right, 0 wrong; decisions 0 wrong.

The diagnostic class (`gl5kq`) moved the simulator's pair in hour 2 (84.90 against 85.85); the estimate does not.

### 4. Field day 146, 6 h

The drift state (`pbd_grade_n146.txt`): 13,860 satellite-epochs tested, 2,229 rejected, 5,242 in the state; 25
entries, 16 leaves; 203,019 arc steps screened, 1,210 cut (0.6 %), 245 arcs restarted. The satellites that entered:
G03, G06, G08, G09, G10, G24, G25, G26, G27 and G32, all Block IIF; G30 (IIF) did not, and no IIIA satellite did. The
first entries come at minute 27 from the first ring-fix row, the first full window of the run (G03: n 9, change
16.4 mm, se 1.5 mm, p 1e-27). The largest rate is 8.3e-7 m^2/s (G08), the smallest 6.4e-8 (G24).

| Field day 146, by hour 1 to 6 | Two bands | Control `pbd0` | Drift `pbd1` | Class `gl5kq` (earlier engine) |
|---|---|---|---|---|
| Pair held share (%) | 12.10 / 79.76 / 86.68 / 88.98 / 87.84 / 86.99 | 13.66 / 81.03 / 82.62 / 82.71 / 82.85 / 84.24 | 13.45 / 83.09 / **87.48 / 89.53 / 87.51 / 85.25** | 13.09 / 82.95 / 87.48 / 89.51 / 87.44 / 85.28 |
| L5 held share (%) | | 68.03 / 81.92 / 80.47 / 79.35 / 81.31 / 77.34 | 64.93 / 81.47 / 89.01 / 91.13 / 87.42 / 79.81 | 66.36 / 82.23 / 92.05 / 92.35 / 90.65 / 87.30 |
| Built-in user 3D median (cm) | 217 / 64.0 / 2.95 / 2.74 / 1.87 / 1.32 | 269 / 56.8 / 4.06 / 1.60 / 1.28 / 2.01 | 266 / 54.3 / 4.18 / 1.98 / 1.17 / 1.73 | 266 / 56.5 / 4.15 / 1.90 / 1.13 / 1.76 |
| Pair monitor releases on IIF | 0 / 1 / 0 / 2 / 0 / 2 | 0 / 8 / 22 / 23 / 7 / 16 | 0 / 2 / 2 / 0 / 4 / 0 | |
| Pair sign releases | 0 / 2 / 0 / 3 / 2 / 2 | 0 / 8 / 23 / 29 / 9 / 17 | 0 / 6 / 1 / 0 / 5 / 1 | |
| Pair barred refusals | 0 / 87 / 13 / 162 / 103 / 141 | 0 / 230 / 991 / 1,830 / 1,336 / 549 | 0 / 252 / 205 / 0 / 58 / 230 | 0 / 246 / 210 / 0 / 73 / 100 |
| L5 consistency refusals | | 97 / 1,665 / 2,453 / 2,952 / 1,589 / 2,197 | 149 / 1,285 / 1,136 / 961 / 1,401 / 1,785 | 123 / 1,221 / 810 / 794 / 922 / 1,341 |
| Cascade cut releases | | 5 / 42 / 81 / 61 / 82 / 144 | 6 / 47 / 25 / 34 / 25 / 116 | 6 / 73 / 21 / 33 / 16 / 64 |
| Cascade drift releases | | | 5 / 32 / 31 / 13 / 19 / 36 | |

Sources: `pbd_read_n146.txt` (`arm_reading.py --hour-origin ringfix`, `cascade_grade.py`, `block_grade.py`,
`hour6.py`), `pbd_monitor_block.txt`; the class column from the card's section "night 2".

- *The pair in hours 3 to 6 against two bands:* +0.80, +0.55, -0.33, -1.74. Hours 3 to 5 meet the 1-point bar, hour
  6 does not.
- *The IIF monitor releases* in hours 3 to 6: 6 (two bands 4, control 68). Held share over the run by block, control
  to drift: IIF 69.06 to 76.45 %, IIIA 72.93 to 75.22 %, no L5 70.51 to 70.38 %.
- *The third band's share* in hours 3 to 6 rises 2.5 to 11.8 points over the control (hour 6: 79.8 against 77.3).
- *Cuts* fall below the control in every hour from 3 on (hour 6: 116 against 144). All 116 cuts of hour 6 fall in 9
  epochs with an uncertified band-5 re-host (12 `RehostUncertified` rows): the second cause of section 1, unchanged.
- *Re-validation at an entry* (`pbd_revalidation.txt`): 136 held L5 links released with cause `drift` (G25 29, G32
  25, G26 22, G03 15, G06 15, G09 11, the rest 19). 130 were held again at the same (n_L2W, n_L5) after a median of
  4.5 minutes, 0 at another integer, 6 not again.
- *Held integers against the control, free of frames:* hours 1 to 4 equal (0 open components); hour 5: 77 epochs,
  hour 6: 103, with witnesses GUAM00GUM (G30 at minutes 250 to 277.5, G19 at 278 to 356.5 in three spans, G20 at 318
  to 322.5) and LMMF00MTQ (G04 at 346 to 356.5), the same links and spans as the class arm.

**Hour 6.** 1,211 link-epochs are held with two bands and not in the drift arm (485 the other way): net 726, which is
the 1.74 points. GUAM00GUM carries 434 and SVTL00RUS 287, together 721 of the 726. 15 of the 1,211 are on links whose L5
link was cut in hour 6. By block: IIF 613, IIIA 341, no L5 257.

**GUAM00GUM and LMMF00MTQ** (integration's `guam_read.py`, imported unchanged: `guam_read_pbd.py`,
`guam_read_pbd_GUAM00GUM.txt`, `guam_read_pbd_LMMF00MTQ.txt`; episodes in minutes from 00:00: P1 253 to 280.5, P2 281
to 325.5, P3 326 to 359.5):
- The control holds the two bands' integers at both stations in every episode.
- *GUAM00GUM, drift arm.* The station's held graph takes two chain entries the control does not (G22 and G17 to the
  tree at minutes 211 and 218 from t0). From minute 200 on G09 and G11 are refused on the fraction test (270 and 191
  epochs) where the control holds them. G21 is released by the monitor at 269.5. G30 is decided at 238.5 and held at
  (1, 1) against the two bands for 39 of 56 epochs in P1, contradicted by the phase (S0 above its level for 9 epochs,
  mean -2.25 mm), and released by the monitor at 288.5. G19 is held at (-1, -1) against the two bands for 50 of 90
  epochs (P2) and 60 of 68 (P3), not contradicted (max z 1.2 and 4.5). G21 (P1) and G20 (P3), at the two bands'
  integers, are contradicted (S0 20 epochs each, mean +2.42 and -2.32 mm). The station holds 1 to 3 links where the
  control and the two bands hold 5 to 7 (`pbd_guam_states.txt`).
- *LMMF00MTQ, drift arm, P3:* G04 held for 66 epochs where the two bands do not hold it, contradicted by the phase
  (mean -4.90 mm, max z 10.3, 19 epochs). The other links agree with the two bands.
- The same two stations and the same links move with the class value: what moves them is a free band-5 bias on the
  IIF satellites at GUAM00GUM's sky, whatever sets the rate.

### 5. Field day 147, 2 h

The state: 3,780 satellite-epochs tested, 602 rejected, 1,565 in the state; 14 entries, 5 leaves. All 11 Block IIF
satellites enter (G30 too, from minute 30.5 to 71); no other satellite does.

| Day 147, hours 1 and 2 | Two bands (`sfc_n147_6`) | Control `pbd0` | Drift `pbd1` |
|---|---|---|---|
| Pair held share (%) | 23.01 / 86.65 | 25.93 / 87.72 | 25.64 / 87.72 |
| L5 held share (%) | | 68.11 / 87.55 | 66.39 / 88.09 |
| Pair monitor releases on IIF | 0 / 0 | 0 / 18 | 0 / 3 |
| Pair sign releases | | 0 / 17 | 1 / 3 |
| Pair barred refusals | | 0 / 223 | 0 / 176 |
| Built-in user 3D median (cm) | 122 / 31.1 | 99.7 / 36.6 | 99.7 / 37.0 |

- Held integers equal the control's free of frames in both hours, on the pair and on L5.
- Re-validation: 34 drift releases, 33 held again at the same integers (median 4.5 minutes), 0 at another, 1 not.

### 6. Against the order's bars

| Bar | Reading |
|---|---|
| Simulator 6 h byte-identical to the family arm | met (section 3) |
| Day 146: pair hours 3 to 6 within 1 point of two bands | hours 3 to 5 met; hour 6 not met (-1.74) |
| Day 146: IIF monitor releases | 6 in hours 3 to 6 (control 68, two bands 4) |
| Day 146: the third band's share | +2.5 to +11.8 points over the control in hours 3 to 6 |
| Day 146: cuts | below the control from hour 3 on; hour 6 116, all in uncertified re-host epochs |
| GUAM00GUM and LMMF00MTQ | the drift arm leaves the two bands' integers at both, as the class arm did |
| Second field day (147, 2 h) | only IIF enters; pair level with the control, above two bands; IIF monitor releases 3 against 18 |
| Wrong held integer on the simulator | none |

**State.** The estimate does what the class value did on the field and leaves the simulator unchanged, with the
drifting satellites chosen per satellite from the run's own data. It does not meet the hour-6 bar: the shortfall sits
at GUAM00GUM and SVTL00RUS, where a free IIF band-5 bias changes the station's held graph. That is named here and
nothing is built for it; the cuts' cause (uncertified band-5 re-hosts) stays named, not built. The key is not armed.

## 2026-12-03 (evening): the E26 row "e26l5", the complete GPS L1/L2/L5 posture

**The item** (managing session, 12-03 15:56): the drift estimate accepted; one full E26 row for the complete L5 posture
on engine `gl5h`, no build. Before the row, an identity check so that the two-band reference row `agu3_rpbx` and its
networks serve as the control. After the row, from disk only, the second cause of the hour-6 cuts as a proposal.
Tools and readings: `D:/GnssProcessorSupport/gates/gl5/e26/`.

### 1. Identity: the reference row is the control as it stands

On `gl5h` with every new key off (`idn_cmp.py`, `idn_cmp.txt`):
- *Networks at 2 h* (`_rap_idn_n146_2` from `_rap_sfc_n146_6`, `_rap_idn_s_2` from `_rap_usd_s_6`, only the length
  changed): `products.txt` is a byte prefix of the stored 6 h products (1,763,342 and 1,489,463 bytes). Every
  per-epoch trace row inside the 2 h equals the stored one. The one line that differs is the run-end row of
  `network_estimability.csv`, which counts the run's epochs (240 against 720).
- *Five user starts* of `agu3_rpbx` (143 ARHT, 144 BAKE, 145 CEDU, 146 DAV1, 147 KOKB), re-run unchanged: every trace
  identical.
- The reference row's networks (field `_rap_sfc_n143..147_6`, engine `int1201h`; simulator `_rap_usd_s_6`) and its
  starts are therefore the control, with no re-run.

### 2. The row and its key set

**Networks** `_rap_e26l5_{s,n143,n144,n145,n146,n147}_6` (`make_e26l5_nets.py`): each is the reference row's network
(its own `arm.json`) plus only the third-band keys, so each pair differs in the band alone:
- `processing.frequency_mode` triple; `processing.signal_priorities.GPS` with L5;
- `estimation.receiver_code_bias_stand_in`; `network.estimate_rx_extra_band_code_delay`;
  `network.sat_gf_extra_band_free`;
- `network.phase_datum_eq34_family_pairs` ["G:L1C/L2W"];
- `network.phase_families` plus "G:L5X>L5Q" (one GPS L5 family);
- `network.ring_fix.cascade` (field: L5Q and L5X; simulator: L5Q) with `cascade_gate` odds,
  `cascade_consistency_alpha` 0.001, `cascade_postfit_monitor`, `cascade_settle_test`, `cascade_tree` and
  `cascade_rehost_keep`;
- `network.sat_phase_bias_drift.enable`.

The golden files regenerated on 12-02 also carry user-side keys the reference networks lack (the user pair tests and
others). They are left out, so the networks differ from the reference networks in the band only. The day-146 and
simulator products equal those of the drift arms `pbd1_n146_6` and `pbd1_s_6` byte for byte: those keys do not act
on the products.

**Users** `_rap_agu3_e26l5_<doy>_<site>` (85) and `_rap_agu3_e26l5s_s_x` (`make_e26l5_users.py`): each is the
reference start (cold at 03:00:00, 3 h, mask 10 degrees) with the replay pointed at the row's network, plus the third
signal as the gps-user session graded it in `_rap_kr_e` (its word of 12-03):
- `processing.frequency_mode` triple and the GPS priorities with L5;
- `estimation.receiver_code_bias_stand_in`, `estimation.estimate_ifb`, `processing.ssr_drop_unrecorded_third_signal`;
- in `estimation.ambiguity_resolution`: `extra_signals`, `ewl_decided_first`, `ewl_pivot_handover`,
  `third_signal_float`, `band5_unsettled_response` and `third_signal_restart_scope`;
- `files.enable_product_parse_cache`.

No ionosphere rows and no re-key. These keys were graded on the simulator only (the gps-user session's caveat); this
row is their first field reading. Every run exited 0. Wall time: networks 338 to 363 s, user starts about 20 s each.

### 3. Networks

Pair (G L1C/L2W) held share by hour 3 to 6 against the reference network, and over hours 3 to 6 (`nets_read.txt`,
`nets_h36.txt`, `arm_reading.py --hour-origin ringfix`):

| Bed | Reference, hours 3 / 4 / 5 / 6 | e26l5, hours 3 / 4 / 5 / 6 | Hours 3 to 6 | L5 held, hours 3 to 6 |
|---|---|---|---|---|
| Simulator | 90.61 / 91.54 / 90.68 / 89.66 | 91.57 / 92.58 / 91.92 / 90.44 | 90.64 to 91.65 | 96.35 % |
| Day 143 | 87.32 / 87.71 / 86.51 / 86.84 | 87.92 / 88.35 / 86.93 / 86.62 | 87.10 to 87.46 | 88.97 % |
| Day 144 | 87.31 / 87.79 / 88.12 / 88.30 | 87.50 / 88.42 / 88.66 / 87.08 | 87.87 to 87.91 | 89.30 % |
| Day 145 | 87.40 / 85.55 / 86.98 / 86.97 | 87.60 / 86.73 / 87.11 / 86.19 | 86.72 to 86.91 | 88.57 % |
| Day 146 | 86.68 / 88.98 / 87.84 / 86.99 | 87.48 / 89.53 / 87.51 / 85.25 | 87.62 to 87.45 | 87.07 % |
| Day 147 | 87.30 / 87.29 / 85.42 / 86.20 | 87.10 / 88.20 / 85.68 / 85.75 | 86.56 to 86.69 | 88.14 % |

- Over hours 3 to 6 the pair is at or above the two bands on the simulator and on four of the five days (+0.04 to
  +1.01 points); day 146 is 0.17 under.
- Hour 6 is under the two bands on every field day: -0.22, -1.22, -0.78, -1.74, -0.45. Hours 3 to 5 are within
  -0.33 to +1.18.
- Held integers against the reference networks, free of frames: no open component on the simulator or on days 143,
  144, 145 and 147. On day 146 there are 77 and 103 epochs in hours 5 and 6, at GUAM00GUM and LMMF00MTQ G04 (part 2,
  section 4).
- Simulator truth: pair 221,905 held link-epochs right, 0 wrong; L5 210,801 right, 0 wrong; decisions 0 wrong.
- Cascade cuts in hour 6 by day: 75, 76, 123, 116, 43 (simulator 0).

### 4. Users, 85 starts paired by receiver

`users_read.py`, `users_read.txt`, and the manager's `mgr_e26_check.py pair agu3_rpbx agu3_e26l5` (`users_pair.txt`).
Every receiver tracks GPS L5: 6 on L5Q (BAKE, DAV1, HARB, KOKB, POHN, SCRZ), 11 on L5X, none without.

| Group | n | Settled (cm) | To 10 cm (min, reached) | To 5 cm (min, reached) | Hold share after 60 min (%) | First hold (min) |
|---|---|---|---|---|---|---|
| L5Q | 30 | 2.47 to 2.38 (paired -0.07) | 33.8 to 27.0 (30 / 29) | 43.5 to 38.5 (25 / 23) | 99.2 to 96.9 | 53.5 to 40.0 |
| L5X | 55 | 2.40 to 2.51 (paired +0.04) | 45.5 to 43.3 (54 / 54) | 57.8 to 59.0 (46 / 45) | 88.8 to 89.2 | 62.8 to 59.0 |
| Pooled | 85 | 2.40 to 2.47 (paired +0.01) | 40.8 to 41.0 (84 / 83) | 55.0 to 55.5 (71 / 68) | 95.0 to 90.0 (paired 0.0) | 59.5 to 55.0 |

By day, reference to e26l5 (medians): settled 2.28 to 1.87, 2.34 to 2.21, 2.12 to 2.36, 3.43 to 2.97, 2.41 to 2.73 cm;
to 10 cm 41.5 to 27.0, 33.0 to 32.3, 47.5 to 48.0, 41.0 to 42.5, 40.5 to 41.5 min; hold share after 60 min 97.1 to
95.0, 97.1 to 97.1, 98.3 to 95.8, 93.8 to 80.0, 94.2 to 86.7 %.

- *Differing integers* (`user_int_pair.py`, `users_int.txt`): of the 50,183 pair-epochs held in both rows, 0 differ
  free of the frame by which the two networks' integers differ; none lacks a frame. With the frame's sign reversed,
  12,700 would differ, so the frame is real and the test can tell the two apart. Self-test on the identity starts:
  6,615 compared, 0 differ.
- *Simulator start* SZZ000SIM against `_rap_pbul_s_x`: first hold 74.5 to 72.0 min, to 10 cm 70.0 in both, to 5 cm
  74.0 to 71.5, settled 1.85 cm in both, hold share 87.9 to 90.0 %.
- *Starts worse* by more than 1 cm settled or 5 minutes to 10 or 5 cm: 30 of 85. By the same rule reversed, 33 are
  better; 8 are both. A hold only in the reference: 143 SCRZ, 143 UTQI, 143 WUH2, 146 POHN, 147 CHTI, 147 POHN; only
  in the three-band row: 144 CIBG, 145 BAKE. Every start, with the resolver's run-end endings and the band-5 resets,
  is in `users_read.txt` and `users_cause.txt`.
- *What the traces show for them* (`users_cause.py`, `users_cause2.txt`):
  - The resolver's endings move from fixes to refusals by the ratio test and the pair-fraction test. Over all 85
    starts: ratio_low 8,346 to 9,324, pair_frac 2,080 to 2,462, fixed 15,655 to 15,064.
  - The largest losses are 147 CHTI (fixed 172 to 0, pair_frac 3 to 84, ratio_low 157 to 251), 143 UTQI (fixed 142 to
    0, ratio_low 106 to 321) and 144 ASCG (fixed 204 to 29, pair_frac 5 to 120).
  - The user now resets band-5 ambiguities at the network's band-5 phase-bias steps: 484 resets over the 85 starts,
    0 in the reference. They do not explain the losses: Spearman rho +0.07 between a start's change of held
    pair-epochs and its count of band-5 resets. The starts that lose more than 30 points of hold share have a median
    of 3.5 resets, the rest 6.
  - The same receiver moves both ways across days: BAKE +72 points on day 145 and -78 on day 147, CIBG +100 on day
    144, ASCG -63, -75, +5, -5, -59. This is the threshold behaviour of a single accept or refuse decision, not a
    trace event common to the losing starts.
  - No cause in the traces beyond the refusal counts is named. No differing integer stands behind any of them.

### 5. Against the order's reading

| Reading | Result |
|---|---|
| Identity of the reference row on gl5h | holds (2 h networks, five starts) |
| Networks: pair held share hours 3 to 6 | at or above two bands on the simulator and 4 of 5 days; hour 6 under on every field day (-0.22 to -1.74) |
| Networks: third band held, hours 3 to 6 | 87.1 to 89.3 % field, 96.4 % simulator |
| Networks: open components against the reference | day 146 only (GUAM00GUM, LMMF00MTQ G04) |
| Simulator truth audit | 0 wrong (pair and L5) |
| Users pooled | settled +0.07 cm, to 10 cm +0.2 min, to 5 cm +0.5 min, hold share after 60 min 95.0 to 90.0 % (paired median 0) |
| Users by L5 tracking | L5Q better on every figure but the hold share (-2.3 points); L5X level |
| Differing integers | none (50,183 pair-epochs) |

### 6. The second cause in hour 6, from disk: a proposal

**What the disk shows** (`rehost5.py`, `rehost5.txt`, `rehost5b.py`, `rehost5b.txt`; the five field networks of the row):
- After hour 1 the band-5 tree makes 888 uncertified re-hosts (`network_chain_edges.csv`, row `RehostUncertified`,
  cause `rehost_carry` for 871). Re-hosts onto a link the cascade holds are already kept (`cascade_rehost_keep`: 144 kept
  and 0 released on day 146). The uncertified ones are re-hosts onto an arc the cascade does not hold: the cascade has
  no row for that arc at that epoch in all 888 cases, and the pair holds the arc in 420.
- 748 release nothing (no held L5 link crosses the moved side). 140 carry the cascade's cuts: 1,469 cuts in their
  epochs, 1,072 of them where the pair does not hold the new arc either. Their count rises in hour 6 on every day
  (8, 16, 9, 12, 13 re-hosts with cuts, against 1 to 9 in hours 2 to 5).
- *The integer across a cut does not move.* Of the 1,469 cut links, 1,124 (77 %) are held again at exactly the same
  (n_L2W, n_L5), 182 are not held again, and about 16 come back with an L5 shift of 150 to 270 cycles (a new arc). In 84
  of the 87 cut epochs with two or more links held again, every re-held link shares one shift. The release costs the
  hold minutes (median about 5) and churns the L5 graph without changing any integer it re-decides.

**Proposal** (not built; for the managing session's decision). Certify a band-5 re-host from the held cascade links that
cross its moved side, before releasing them:
- *Statistic:* at the re-host epoch, for each held L5 link crossing the moved side, its cascade float departure from
  its held integer, in band-5 cycles; their weighted mean is the moved side's step k, with its standard error from the
  links' stated sigmas.
- *Null and level:* k = 0 against the nearest non-zero integer, at the cascade's own odds level (the pair's level);
  the links' agreement tested at `cascade_consistency_alpha` (0.001). Accepted: the re-host is kept at a step of 0
  and no crossing link is released. Refused, or fewer than two crossing links: released as now.
- *Events at both edges:* certified and refused re-hosts counted at run end with their identities (station, satellite,
  band, crossing links, k, its standard error); a certified re-host followed by a crossing link's monitor release is
  counted as such.
- *Own key, default off, identical when off;* the sim truth audit as the first bar (the simulator has 194 cuts on the
  row's network; a certified re-host there is checked against truth), then the five field days on the hour-6 pair
  share and the cut count.
- *What it can reach:* at most the 1,124 cut links held again at the same integers, the hour-6 share they cost. The 182
  not held again and the large L5 shifts stay released: a new arc has no carried integer to keep.

**State.** The row is the complete L5 posture's first full reading. The simulator and four field days are at or above
the two bands over hours 3 to 6, with no wrong and no differing integer. Hour 6 stays under on every field day, and the
users' hold share after 60 minutes is 5 points under in the pooled median with the paired median at 0. Nothing is
armed.

## 2026-12-03 (evening, 2): the WUH2 case, a two-band user on the three-band products

**Verdict: not an unmarked step on the wire and no producer event.** The two-band user accepts a wrong narrow-lane set
at WUH2 on day 146 (search ratio 6.41 over its threshold 5, success rate 0.999, every float 0.27 to 0.45 cycle from its
integer) and never releases it in 130 minutes at 31 to 103 cm. On the two-band wire the same user's ratio at that epoch
is 4.65 and it waits. The three-band wire realizes the clock plus ionosphere-free L1C/L2W bias 1 to 2 cm differently
from the two-band wire on every satellite: smoothly, with no frame step and no mark. That difference moves the user's
float, and the wrong set crosses the threshold. The fault to fix is in the user's acceptance and in its missing release;
the size of the three-band wire's L1/L2 difference on the field is an open question for the producer.
*[Correction, 2026-12-03, section "evening, 3": the 1 to 2 cm and the values below were a sign error of the measurement (the product's phase bias enters against its clock correction). Measured correctly, the three-band wire differs from the two-band wire by 0.008 narrow-lane cycle in the median (0.9 mm) and these pairs sit on integers within 0.09 cycle.]*

**The case** (managing session, 12-03 evening; runs `_rap_agu3_e26l5d_146_wuh2`, byte-identical to the gps-user
session's `_rap_agu3_e26d_146_wuh2`: the `agu3_rpbx` start with the replay on `_rap_e26l5_n146_6` and the parse cache,
engine `gl5h`). Tools and readings: `D:/GnssProcessorSupport/gates/gl5/e26/` (`wire_cmp_wuh2.py`, `wire_frac.py`,
`wuh2_floats.txt`, `wuh2_scan.txt`, `dual_scan85.txt`).
- Held from its first fix at 03:50:00 (tow 186600) to the run's end at 05:59:30, every held epoch above 20 cm (median
  49.4 cm, largest 103.5 cm). The control (two-band user on `_rap_sfc_n146_6`) first holds at 04:43:00; the three-band
  user on the same products first holds at 04:31:30, at the reference's integers (section 4 above, 0 differing).
- The pairs held wrongly, against the three-band user on the same products (the same frame): N1 off by +2, +4, -1 and
  +4 cycles on G06, G09, G12 and G19 against G11, with the wide lane equal. L1 and L2 move by the same count, a
  narrow-lane error of about 11 cm per cycle, which fits the position error.

**1. The wire, epoch by epoch** (`wire_cmp_wuh2.txt`; 02:30 to 06:00, the window and the 30 minutes before it). For G05,
G06, G09, G12, G19 and G20 against G11: D(t) = [three-band(i) - three-band(G11)] - [two-band(i) - two-band(G11)] of
clock plus ionosphere-free L1C/L2W phase bias, in narrow-lane cycles.
- No step: the largest epoch-to-epoch change is 0.04 cycle, and no discontinuity counter moves on either wire for these
  satellites in the window. The wide-lane difference is 0 within 0.03 cycle throughout.
- D is not an integer. Relative to G11: G05 -0.87 to -0.97, G06 +0.03 to +0.16, G09 -1.86 to -2.00, G12 0.00 to +0.06,
  G19 +0.22 to +0.09, G20 +0.27 to +0.15 cycles, drifting slowly over the three hours.
  *[Correction, 2026-12-03, section "evening, 3": the 1 to 2 cm and the values below were a sign error of the measurement (the product's phase bias enters against its clock correction). Measured correctly, the three-band wire differs from the two-band wire by 0.008 narrow-lane cycle in the median (0.9 mm) and these pairs sit on integers within 0.09 cycle.]*
- Over all satellites (`wire_frac.txt`; each epoch's wide-lane frame removed with its ionosphere-free share, each
  satellite's narrow-lane frame by its median, 03:00 to 06:00):

| Wires compared | Median | 90 % | 99 % | Drift per satellite, median |
|---|---|---|---|---|
| Two-band against two-band (`usd_n146_6`, `sfc_n146_6`) | 0.001 | 0.004 | 0.008 | 0.006 |
| Three-band against two-band, day 146 | 0.104 | 0.224 | 0.472 | 0.193 |
| Three-band against two-band, day 143 | 0.081 | 0.182 | 0.277 | 0.120 |
| Three-band against two-band, simulator | 0.022 | 0.077 | 0.323 | 0.052 |

  *[Correction, 2026-12-03, section "evening, 3": the 1 to 2 cm and the values below were a sign error of the measurement (the product's phase bias enters against its clock correction). Measured correctly, the three-band wire differs from the two-band wire by 0.008 narrow-lane cycle in the median (0.9 mm) and the rows read 0.008, 0.003 and 0.001 in the median (wrapped method, `wire_frac_wrapped.txt`).]*

  Values are narrow-lane cycles (10.7 cm). The difference is the same size on satellites without L5 as on IIF and IIIA
  (day 146 medians 0.13, 0.09, 0.12), so it is not a band-5 term leaking into one satellite's bias. It is the network
  solution's L1/L2 realization moving when the third band joins the estimation.

**2. What in the network did it.** No event. In the window there is no discontinuity mark, no cascade or pair event
that steps the L1/L2 records of these satellites, and no drift entry or leave on them changes their L1/L2 records (the
drift acts on the band-5 column only). The wire difference is a smooth realization difference, not an event.

**3. Why the three-band user survives and the two-band user does not.** No reset is involved. At tow 186570 the three
users' search ratios are 6.41 (two-band on the three-band wire, accepted), 4.65 (two-band on the two-band wire, refused
at the threshold 5.0) and 1.17 (three-band on the three-band wire, refused). The three-band user's float, with the third
signal, is a different draw; it fixes later at the right integers. No record should have told the two-band user to reset:
the producer changed nothing. What failed is on the user's side:
- the acceptance passes a set whose every fraction is 0.27 to 0.45 cycle (pair condition passed: settle 2.750 against
  3.023, common t 0.245, small-call log-odds 0.83, cap fraction 0.448);
- nothing releases a hold carrying 31 to 103 cm for 130 minutes.
These are the gps-user session's (card GL5U3).

**4. Other days and receivers** (`dual_scan85.txt`; holds above 20 cm for more than 5 minutes, 85 starts each, the same
in the gps-user session's `_user/dfg/bad_holds.txt`):
- Reference `agu3_rpbx`: 3, all at WUH2 (day 144 twice, day 145 once; at most 7.5 minutes, up to 58 cm).
- Two-band on the three-band wire: 4, all at WUH2: the same three windows (one of them 17.5 minutes instead of 5) and
  day 146 from 03:50 to the end.
- The row's three-band user: 4, at most 8 minutes (WUH2 days 145 and 146, WTZZ day 147).
- Simulator, two-band user on the three-band simulator network (`_rap_agu3_e26l5ds_s_x` against `_rap_pbul_s_x`):
  first hold 74.0 against 74.5 min, settled 1.83 against 1.85 cm, no held epoch above 10 cm.

**What follows.**
- The user's acceptance and release (gps-user): a set with every fraction near 0.4 cycle passes, and a wrong hold is not
  released. WUH2 is a station where the reference also holds at 25 to 58 cm for minutes.
- The producer: the three-band network moves the L1/L2 quantities a two-band user applies by 1 to 2 cm against the
  two-band network, which itself agrees with another two-band network to 0.1 mm. Which realization is nearer the truth
  is not measured on the field. On the simulator the shift is a fifth of the field's and the two-band user there is
  unchanged. A service that serves two-band users from three-band products needs that difference bounded or explained:
  a proposal, not built.
  *[Correction, 2026-12-03, section "evening, 3": the 1 to 2 cm and the values below were a sign error of the measurement (the product's phase bias enters against its clock correction). Measured correctly, the three-band wire differs from the two-band wire by 0.008 narrow-lane cycle in the median (0.9 mm) and against CODE the two networks sit at 0.026 and 0.032: the producer question is answered (no difference to bound).]*
- The L5 posture is not called "sound" in this card until the producer question is answered.

## 2026-12-03 (evening, 3): the L1/L2 products a two-band user reads, against CODE and the truth; a correction

**Verdict: the third band does not change the L1/L2 products a two-band user reads beyond a few millimetres.** Between
satellites, at each epoch, the three-band wire differs from the two-band wire by a median of 0.008 narrow-lane cycle
(0.9 mm) on day 146 (90 %: 0.032), 0.003 on day 143 and 0.001 on the simulator. Against CODE's clock and phase biases
the two-band network sits at 0.026 and the three-band network at 0.032 on day 146 (90 %: 0.067 and 0.083), at 0.043 and
0.045 on day 143; on the simulator both sit at 0.019 against the truth. A slight degradation on day 146, at most 3 mm on
single satellites, a little larger on band-5 satellites; no tenth of a cycle anywhere.

**Correction of the section above ("evening, 2").** Its statement that the three-band wire realizes the two-band user's
L1/L2 quantity 1 to 2 cm differently on every satellite (median 0.10 and 90 % 0.22 narrow-lane cycle, the table there and
the per-pair values against G11) is wrong. It is an error of the measurement, not of the network:
- `wire_cmp_wuh2.py` and `wire_frac.py` added the product's phase bias to its clock correction. The product's phase bias
  enters with the opposite sign: of the four sign combinations against CODE and the truth, only the clock correction
  minus the phase bias brings the two-band networks to 0.019 (simulator) and 0.026 (day 146) cycle; the other three read
  as random fractions (0.20 to 0.21). With the wrong sign, a change shared by the clock and the bias does not cancel and
  reads as a fractional difference.
- `wire_frac.py` also removed one narrow-lane frame per satellite over three hours, which reads an integer frame step
  inside the window as a difference.
- Re-measured with the sign corrected (`wire_cmp_wuh2_fixed.txt`): the WUH2 pairs against G11 sit on integers within
  0.09 cycle over 02:30 to 06:00 (G05 +1.00, G09 +1.94 to +2.09, G06, G12, G19, G20 within 0.07 of 0).
- The rest of that section stands: no step, no mark, no producer event; the wrong fix is the two-band user's acceptance
  (search ratio 6.41 against 4.65 on the two-band wire) and its missing release. The wire differences behind the flip are
  at the millimetre level; the two users' floats diverge by far more than the wires do, so the flip lies in the user's own
  filter path, not in a measurable product defect.

**The check** (the author's rule allows CODE's products as the independent check; `code_check.py`, `code_check.txt`,
`wire_frac_wrapped.txt`, `wire_frac_persat146.txt`). The product's C record is the network's correction to the a priori
clock, CODE's 30 s clock (named in the S header), so that clock cancels. Per satellite and epoch: X = C - PB_IF(network)
+ OSB_IF(CODE, phase L1C and L2W, daily). The epoch's level common to all satellites is the circular mean (a user's
receiver clock takes it); the wide-lane frame is removed with its ionosphere-free share; each residual is wrapped to the
nearest integer, so integer frame steps are not read. Hours 2 to 6.

1. *What the 0.10 was:* between satellites, after the common level was removed, not a common level; and wrong (above).
2. *Which network sits nearer CODE*, median |f| in narrow-lane cycles:

| Bed | Two-band, all / IIF / GPS III / no L5 | Three-band, all / IIF / GPS III / no L5 |
|---|---|---|
| Day 146, against CODE | 0.026 / 0.018 / 0.047 / 0.024 | 0.032 / 0.024 / 0.048 / 0.030 |
| Day 143, against CODE | 0.043 / 0.033 / 0.442 / 0.025 | 0.045 / 0.034 / 0.437 / 0.027 |
| Simulator, against truth | 0.019 / 0.013 / 0.451 / 0.013 | 0.019 / 0.013 / 0.451 / 0.014 |

   - The largest per-satellite changes on day 146 (03:00 to 06:00), two-band to three-band against CODE: G04 (GPS III)
     0.044 to 0.074; the IIF satellites G09 0.020 to 0.049, G06 0.012 to 0.035, G24 0.023 to 0.044 (all three entered
     the drift state on this day); without L5, G17 0.024 to 0.042 and G19 0.017 to 0.029. The band-5 satellites move a
     little more than the others; every change is 2 to 3 mm.
   - GPS III sits about half a narrow-lane cycle from the reference on the simulator and on day 143, the same in both
     networks: a constant of convention between the network's GPS III L1C/L2W and the reference's, not a change by the
     third band. Named, not followed here.
     What would test it: the same check on L1C and on L2W separately (cycles of each band) instead of their ionosphere-free combination, which says which band carries the half; the simulator's generator against the network's model for GPS III (phase centre, attitude, a phase convention applied to one band); and a second independent product (another analysis centre's phase biases) on day 143. Not followed now.
3. *Simulator against the truth:* both networks at 0.019 (no difference at the third decimal).

**State.** The third band leaves the L1/L2 products a two-band user reads at the millimetre level (0.006 cycle worse in
the median on day 146, nothing on day 143 or the simulator). This does not stand between "level with two bands" and
"sound". The certification arms continue.

## 2026-12-03 (evening, 4): the cut certification, the day-146 users on its products, and the network's L2/L5 slip test

**Verdict.** The cut certification (`network.ring_fix.cascade_cut_certify`, default off) holds the released L5 links
again at their integers in 16 of the 19 tested cuts of day 146. The day's cut releases left released in hours 2 to 6 fall
from 47, 25, 34, 25, 116 to 3, 1, 3, 0, 13, and the L5 held share rises by 1.9 to 7.3 points by hour. No held integer
differs from the row's network, and the simulator's truth audit stays at 0 wrong. The three-band user's hold share does
not come back with it: its loss is the user's third band, not the network. The network's L2/L5 slip test has the
user's form: it flags deviations of a tenth of a lane cycle as slips with an estimate of zero cycles and refloats.

**Build** (branch `net/cut-certify-2026-12-03`, `c697480`, on `7220e8f`; the mechanism is in that commit's message):
default build without unity, named Debug tests 18 of 18, engine `gnss_processor_gl5i.exe` (sha256[:16]
bada7a09e1845493). Arms on that engine, each the row's network plus the one key: `_rap_cc1_s_6`, `_rap_cc1_n146_6`,
`_rap_cc1_n147_2`; the key off at 2 h, `_rap_cc0_s_2` and `_rap_cc0_n146_2`. Tools and readings in
`D:/GnssProcessorSupport/gates/gl5/e26/` (`cc_read.txt`, `cc_cuts.txt`, `cc_users146.txt`, `mw25_cost.txt`,
`mw25_dec.txt`).

### 1. The certification

- *Off:* the 2 h products are byte prefixes of the row's 6 h products, on the simulator and day 146.
- *Simulator, 6 h:* truth audit 0 wrong (pair 221,925 held link-epochs right; L5 212,550 right, against 210,801 in the
  row); 9 cuts tested, 8 certified, 171 links held again, none wrong against truth; one cut with fewer than two links read.
- *Day 146, 6 h, against the row's network:*

| Hour | 1 | 2 | 3 | 4 | 5 | 6 |
|---|---|---|---|---|---|---|
| L5 held share, row / certified (%) | 64.93 / 66.86 | 81.47 / 84.48 | 89.01 / 92.26 | 91.13 / 93.58 | 87.42 / 90.63 | 79.81 / 87.11 |
| Pair held share, row / certified (%) | 13.45 / 13.45 | 83.09 / 83.09 | 87.48 / 87.51 | 89.53 / 89.82 | 87.51 / 87.93 | 85.25 / 85.32 |
| Cut releases, row | 6 | 47 | 25 | 34 | 25 | 116 |
| Cut releases left released, certified | 0 | 3 | 1 | 3 | 0 | 13 |

  - 19 cuts tested, 16 certified, 214 links held again at once; the 3 not certified had fewer than two links read; none
    failed the odds or the agreement. The largest certified step: |k| = 0.046 cycle.
  - Held integers against the row's network, free of frames: 0 open components in every hour, pair and L5.
  - Against two bands the pair's hour 6 stays -1.67 (85.32 against 86.99), with the open components at GUAM00GUM as
    before: the edge-station matter, not a band-5 one.
- *Day 147, 2 h:* L5 +0.98 and +1.69 points, pair +0.03 and +0.20; 5 cuts tested, 2 certified (45 links), 3 with fewer
  than two links; cut releases left released 2 and 4 against 8 and 43; 0 open components.

### 2. The 17 users of day 146 on the certified products

Three-band starts `_rap_agu3_cc1_146_<site>` and, as the gps-user session proposed, two-band starts
`_rap_agu3_cc1d_146_<site>` (the reference start with only the replay changed) beside `_rap_agu3_e26l5d_146_<site>`
(two-band on the row's network); engine `gl5h`, every start exit 0.

| Day 146, 17 receivers | Settled (cm) | To 10 cm (min, reached) | Hold share after 60 min, median (mean) |
|---|---|---|---|
| Reference: two-band user, two-band network | 3.43 | 41.0 (17) | 93.8 (80.9) % |
| Two-band user, row network | 2.61 | 39.8 (16) | 97.5 (82.5) % |
| Two-band user, certified network | 2.67 | 39.8 (16) | 94.2 (82.1) % |
| Row: three-band user, row network | 2.97 | 42.5 (16) | 80.0 (70.9) % |
| Three-band user, certified network | 2.78 | 43.5 (16) | 81.7 (74.0) % |

- The network's share (two-band user, row network against two-band network): hold share paired mean +1.6 points.
- The user's third band (three-band against two-band user, the same row network): paired mean -11.6 points, 7
  receivers down, 2 up.
- The certification for the three-band user: paired mean +3.1 points (4 up, 2 down, median 0). Fewer L5 releases at the
  network do not give the user its hold share back; the loss sits in the user's third band (card GL5U3).
- WUH2: the two-band user on the certified products accepts the same wrong set at 03:49:30 (ratio 8.22) and holds it to
  the end, as expected: nothing in that case is the network's.

### 3. The network's L2/L5 slip test (the gps-user session's lead)

- *The form.* The network's stations run the user's detector (`slip/MwSlipDetector`): a lane flags when its deviation
  exceeds an adaptive threshold in metres (k times the larger of the MAD sigma and a 1 cm floor), whatever the lane's
  wavelength. On the 5.861 m L2W/L5Q lane a code-dominated deviation of a few decimetres flags.
- *How often with an estimate of zero* (a 2 h day-146 arm with the detector's decision lines on, `_rap_mwt_n146_2`, its
  products a byte prefix of the row's): 38,567 lane decisions. On L2W/L5Q 7 flags, 6 of them at 0.04 to 0.11 lane cycle
  (0.26 to 0.62 m: LEIJ00DEU G24, WROC00POL G06, REYK00ISL G25, WARK00NZL G08 and others), on arcs of 58 to 228 epochs,
  none with a loss-of-lock flag; the lane's threshold is 0.18 lane cycle in the median (1.06 m). On L1C/L2W 4 flags, 2
  at 0.10 cycle; on L1C/L5Q 2 flags, both at 0.11 cycle (both pairs at WROC00POL).
- *Frequency and cost over the five field days* (6 h, the row's networks): refloats on L2W/L5Q 15, 14, 11, 19, 8; the
  same (station, satellite) loses a held pair link in 2, 1, 1, 1, 0 of them and a held cascade link in 2, 1, 1, 1, 0. The
  L1C/L2W lane refloats 14 to 22 times a day at a similar cost; the two-band network 22 times on day 146.
  > *Correction, 2026-12-03 (evening, 5):* these refloats are not the flags of estimate zero counted in the bullet
  > above. The network admits a detector flag to a refloat only on a known non-zero lane integer with a clean fraction
  > (or on the evidence rule); a flag of estimate zero never refloated. With the zero-estimate rule armed, day 146
  > keeps all 18 L2W/L5Q refloats; the proposal's expected removal does not occur (section "evening, 5").
- *Proposal* (not built): a lane's flag is a slip of that lane only when the deviation is a whole-cycle step: the
  statistic dev / lambda against the nearest non-zero integer at the pair's odds level (ln 1e6), with the lane's own MAD
  sigma; a flag whose estimate is zero is an event (code outlier or multipath on that arc, counted with its identity)
  and refloats nothing. Own key, default off; on the simulator the band-5 lanes only emit diagnostics, so the field is
  the bed: the refloats removed, the pair and cascade releases they caused, and the truth audit unchanged on the
  simulator.

**State.** `net/cut-certify-2026-12-03` is finished (default off; ledger UNVALIDATED). The L1/L2 products a two-band
user reads are within millimetres of the two-band network's (section "evening, 3"). What remains for the network's side
of L5: the slip test's proposal and the edge-station matter at hour 6.

## 2026-12-03 (evening, 5): the MW zero-estimate rule at the network

**The item** (managing session, 19:52 and 20:40): the network's use of the zero-estimate rule of the gps-user session
(`estimation.cycle_slip.mw_zero_slip_is_outlier`, `d0a82d7`, card GL5U3 section 5), with one owner of the decision; a
flag whose estimate rounds to zero lane cycles becomes an event; the simulator 6 h first (0 wrong, the key off
identical), then day 146 at 2 h and 6 h against the certified arm, then days 143 and 147 only if the L2/L5 refloats
fall, no held link differs except links a refloat used to release, and the third band's held share is not lower in
any hour. Added at 20:40: the L1/L2-lane flags the rule dismisses, beside the L2/L5 ones.

### 1. The build

- *One owner.* The station detectors take the shared detector's decision through a setter
  (`MwSlipDetector::setZeroSlipIsOutlier`), set from the network's own key `network.cycle_slip.mw_zero_slip_is_outlier`
  (default off, ledger UNVALIDATED, needs `network.cycle_slip.mw_detect`). The estimation key would also reach the
  network's detectors (one configuration), but the built-in user reads it through the derived consumer configuration,
  so an arm on it would move producer and user together; the network's detectors follow the network key alone.
- *The event.* PASS A drains each station detector's flagged samples every epoch; the serial MW drain writes one
  `T0_mw_detect` / `mw_zero_outlier` row per dismissed flag (station, satellite, deviation and threshold in lane cycles,
  lane, `no_refloat`) and counts flags by lane; one run-end line when armed. The drain also bounds the detector's event
  store, which `d0a82d7` fills on every flag and which nothing on the network emptied.
- *The whole-cycle form* of section "evening, 4" (deviation over the lane against the nearest non-zero integer at the
  pair's odds level) is not added: the shared decision rounds to the nearest lane integer, and every flag it dismissed
  in these runs stood at or below 0.50 lane cycle.
- Commit `0a4fc2f` on `net/mw-zero-net-2026-12-03` (`d0a82d7` merged with `int/2026-12-01` at `d9bd141` and
  `net/cut-certify-2026-12-03` at `46e1208`); unity Release build, engine `gnss_processor_mwzn1.exe` (sha256[:16]
  da6e356b26568909). Named tests 17 of 17 (suites MwZeroSlipNetworkLoader, MwZeroSlipNetwork, MwZeroSlip,
  CascadeCutCertifyLoader, CascadeCutCertifyTest): flags of 0.04 and 0.11 lane cycle on L2W/L5Q are events only with
  the key and slips without it; a one-cycle slip is refloated either way; the estimation key alone leaves the station
  detector unchanged.

### 2. Runs and readings

Runs `D:/GnssProcessorSupport/runs_gps/_rap_mwz{0,1}_{s_6,n146_2}` and `_rap_mwz1_n146_6` (base: the certified arm
`cc1`); tools and readings `D:/GnssProcessorSupport/gates/gl5/mwz/` (`mwz_read.py`, `scope_diff.py`, `idn_mwz.py`,
`read_*.txt`, `scope_*.txt`, `idn_*.txt`, `arm_reading_n146_6.txt`).

- *The key off* (`mwz0`) against `cc1` (engine `gl5i`): products identical on the simulator (6 h) and on day 146 (2 h,
  a byte prefix); every trace identical apart from seven columns the merged tip adds to `closed_loop_sat_trace.csv`
  (the shared columns equal) and the run-end row of `network_estimability.csv` (its epoch count, 240 against 720).
- *Simulator, 6 h.* Truth audit with the key on and off: 221,925 held link-epochs right, 0 wrong, 0 wrong decisions.
  The rule dismisses 67 flags, all on L2W/L5Q (0.11 to 0.50 lane cycle, elevation 15 to 64 degrees, median 20); the
  fixture has no slips, so every one is a false flag. None had been refloated by the control (it refloats no L2W/L5Q
  flag on this bed); products byte-identical to the key off, event rows only.
- *Day 146, 6 h, against `cc1`.* 1,079 flags dismissed, 126 left as slips:

| lane | dismissed | lane cycles min / median / max | elevation min / median / max (deg) | stations (most) |
| --- | --- | --- | --- | --- |
| L2W/L5Q | 594 | 0.017 / 0.070 / 0.456 | 15 / 58 / 89 | 47 (WROC00POL 51, POVE00BRA 39, LMMF00MTQ 38) |
| L1C/L2W | 252 | 0.093 / 0.115 / 0.494 | 16 / 34 / 85 | 6 (WROC00POL 208, REYK00ISL 26, WTZR00DEU 14) |
| L1C/L5Q | 233 | 0.107 / 0.131 / 0.475 | 16 / 34 / 85 | 3 (WROC00POL 190, WTZR00DEU 26, REYK00ISL 17) |

  The refloats are the same events in both runs: L1C/L2W 19, L1C/L5Q 6, L2W/L5Q 18. No control refloat is missing from
  the arm and none is added. The day's L2/L5 refloats are flags with a known non-zero lane integer (one checked:
  ULAB00MNG G06 at 173970, where the L1C/L2W lane steps 8.6 m in the same epoch), which the rule does not touch.
- *What the rule changes.* A dismissed flag leaves no detector result, so in the common-band scope its pair is silent
  and exonerates its two bands. Of 426 verdicts formed in both runs, one changes: REYK00ISL G10 at 173790 (an
  L2W/L5Q flag of 0.135 lane cycle), where a coincident GF jump on L1C/L2W (step +0.236 m, 44.9 degrees) frees L1C
  alone with L2W and L5Q exonerated; the control freed all three bands, re-hosted the satellite's L5Q edge and released
  the chain there. The GF step lies between one L1 cycle (0.190 m) and one L2 cycle (0.244 m) and the L2/L5 lane moved
  0.135 cycle, which reads as an L1 slip; there is no truth on this bed. The control forms 271 further verdicts that
  the arm does not (213 at a flag the arm dismisses in the same epoch, 58 after the divergence below), and the arm 2
  the control does not; no slip response differs or is missing at any of them except the one above. The products of the 2 h pair are a byte prefix
  up to that epoch; every later difference follows from it. The rule changes nothing on the L1/L2 lane itself (no L1/L2
  refloat moves); its 252 dismissed L1C/L2W flags touch no link.
- *Downstream, hours 1 to 6* (`arm_reading.py --hour-origin ringfix`): pair held share +0.00, +0.09, +0.23, +0.00,
  +0.01, -0.01 points; third band -0.01, +0.41, +0.07, +0.00, +0.00, +0.02; held integers differing free of frames 0
  in every hour (pair and third band); releases within one of the control in every class (cascade cut releases in
  hour 2 52 against 47); built-in user 3D median -0.4, -0.3, -1.5, -0.5, -0.2, -0.1 mm.

### 3. Against the decision rule

- *L2/L5 refloats fall:* no (18 against 18, the same events). The flags of estimate zero were never refloated; the
  frequency and cost of section "evening, 4" belong to whole-cycle detections.
- *No held link differs except links a refloat used to release:* yes (0 differing free of frames).
- *Third band's held share not lower in any hour:* within 0.01 point (hour 1, -0.01; hours 2 to 6 at or above).

The first condition fails, so days 143 and 147 were not run. At the network the rule is an accounting of false flags
(1,079 a day-146 6 h, two thirds of them on the L2/L5 lane) and one exoneration channel of the common-band scope; it
is not a remedy for the L2/L5 refloats. Nothing armed.

**Ruling** (managing session, 2026-12-03 21:13): the network's zero-estimate rule is closed as measured and not
needed. Its key drives no refloat, so `net/mw-zero-net-2026-12-03` (`0a4fc2f`) stays unmerged as the record; this
section lands on `net/cut-certify-2026-12-03`. The drain of the detector's lane events goes to the owner of
`d0a82d7`, not to the network. With this the network side of the L5 step has nothing left to build.

## 2026-12-03 (night): continued in part 3

This file reached the 60 KB bar. The closing E26 row of the L5 step and the results after it are in
[GL5C part 3](GL5C_gps_l5_cascade_2026-12-02_part3.md).
