# UFC2: which state class of the user's float leaves its stated sd first, over every receiver of the truth bed (continuation of card UFC)

**STATUS**

- **id:** UFC2
- **topic:** user-ar
- **status:** open
- **summary:** Continuation of card [UFC](UFC-USER-FLOAT-CALIBRATION.md) at the 60 KB bar. Pre-registered 2026-12-04 at
  the managing session's order approving card UFC's parts (i) and (ii). (ii): the truth-wire bed user of card UFC 3.4
  (`_rap_tbl_*`) replayed at every receiver of the bed (SZZ000SIM and S01000SIM to S60000SIM, 61 starts), with and
  without the user's phase-colour state, engine `gnss_processor_une2.exe`, no build. (i): per state class (east, north,
  up, ZWD, the slant ionosphere and the float ambiguities between satellites) the error over the stated sd in 10-minute
  bins before the first hold. The user-facing count: wrong first holds against `truth_ambiguities.csv`, the float's 3D
  error over its stated sd at the first hold, and whether the wrong ones are the starts of largest ratio, with and
  without the colour state. Results (section 3): without the colour state east and ZWD leave 1 together at 40 to 50
  minutes (up at 50 to 60, the ambiguities at 70 to 80, north and the slant ionosphere never), so (i) does not
  separate and lead (b) is proposed as a trace column; with it no class leaves 1. One wrong first hold of 61 without
  the colour state (S28000SIM, G03 one narrow-lane cycle off), the start whose float is the most over-confident at the
  hold (3.10, rank 1; rank 52 by card UFC's 10-to-50-minute ratio); none with it, first holds a median 10.5 minutes
  later. The acceptance side (a scale on the search covariance measured by the run itself; three candidates, 79 + 80
  + 61 first fixes): no candidate ranks by the pre-registered rule, so it is closed at its step 2. The covariance factor F² = s²Λ per class (code, phase), read from disk at the
  first fix: no candidate ranks and no scaled ratio sits at 1, because the disk carries only post-fit phase residuals; the
  decisive every-epoch reading needs `estimation.log_innovation_test` on the float-only rows `agu3_r5f`, `agu3_r5fj`
  and the bed's search-off rows. Continued in card [UFC3](UFC3-USER-FLOAT-FACTOR-FROM-INNOVATIONS.md).
- **dates:** 2026-12-04 (pre-registration; results, section 3; the bed against the field's chain; the field's 17-site table beside the bed; the field rows P and W, pre-registered and read; the acceptance side, a scale on the search covariance measured by the run, pre-registered and read: closed at its step 2; one factor on the float's covariance for the entry and the release, pre-registered and read from disk at the first fix, its every-epoch reading waiting for the float-only rows).
- **knobs / posture:** none armed. The bed user of card UFC 3.4 (`estimation.user_noise_estimator` absent, so off);
  the colour row adds `estimation.phase_colour_state` true with the earlier arms' law (section 1).
- **code:** none new. Engine `D:\GnssProcessorSupport\gates\exe\x64-Release\gnss_processor_une2.exe` (branch
  `user/noise-estimator-2026-12-03`). Arm maker and readers in `D:\GnssProcessorSupport\gates\user_float_cal\ufc2\`.
- **run dirs:** `D:\GnssProcessorSupport\runs_gps\_rap_ufb_<rx>` and `_rap_ufbp_<rx>` (`<rx>` = `szz`, `s01` to
  `s60`). Field rows: `_rap_agu3_r4p_<doy>_<site>`, `_rap_agu3_r4pl_*`, `_rap_agu3_r4ph_*`, `_rap_agu3_r4w_*` against the control `_rap_agu3_r4c_*` (engine `gnss_processor_m1204r4.exe`).
- **source:** the managing session's order of 2026-12-04 (parts (i) and (ii) of card UFC approved, (i) over all bed
  receivers); card UFC sections 3.4 and 4.4.

**Outcome.** Open, read on the bed and the field. On the 61 truth-bed receivers the float leaves its stated sd first in east and ZWD together; the phase-colour state takes every class under 1.3 and the wrong first holds from 1 to 0. The bed's code is white and cannot test the field's code candidate. On the 85 field starts neither diagnostic is a lever: the colour state at the network's law (three doses) lowers the ratio at quick and slow sites alike by inflating the stated sd while the error grows, not in order with the dose, and costs at every dose; the code row set to its residual's size raises the ratio. The colour state is closed as this lineage's field remedy. A scale on the search covariance measured by the run (phase or code persistence, code innovations) is closed too: none ranks the starts on the field and the bed alike, and none places the three known wrong first fixes among its larger values.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The arms (pre-registered 2026-12-04)

**Base.** `_rap_tbl_szz/arm.json`, the arm of card UFC 3.4 (its own base `_rap_tb6d_szz`, card GL5U's truth test bed).
`make_arms_ufc2.py` changes only the user station: `network.closed_loop.station.name`, `.position_ecef` (the first row of
the receiver's `truth_position.csv`) and `.rinex_path` (the receiver's file in the fixture). Checked against the arms on
disk: `ufb_szz`, `ufb_s05` and `ufbp_s05` differ from `tbl_szz`, `tbl_s05` and `tbp_s05` only in the output path and
`files.enable_product_parse_cache` (which `rapid_arm.py` adds to every replay; the closed loop is identical with it).

| Row | Keys over the base |
|---|---|
| `ufb_<rx>` | the user station only |
| `ufbp_<rx>` | plus `estimation.phase_colour_state` true, `network.phase_colour_sigma_zen_m` 0.0049, `network.phase_colour_tau_s` 300, `network.phase_colour_elev_floor_deg` 20 (the keys of `_rap_tbp_*`) |

**Receivers.** The fixture `runs/simnet60_quiet_col_24h` has 60 network receivers and the held-out SZZ000SIM. All 61
run: 58 new and the three on disk (SZZ, S05, S10) again on this engine, so every start shares one engine. The truth
wire is the simulator's own corrections, built from no receiver's data, so a network receiver is as independent a user
as SZZ. No receiver of the fixture has a slip (`truth_slips.csv` empty at all 61).

**The estimator key is off.** `estimation.user_noise_estimator` is absent from every arm (the loader's default, off).

**Differences from the reference user** (`_rap_agu3_rpbx_<doy>_<site>`, GPS-only lineage, field days 143 to 147), the
keys that act on the user:

- the corrections: the truth wire `runs_gps/_user/dfg/truthprod/products_truth_s6.txt` instead of the network run's
  products;
- `filter.measurement_noise.phase_std_m` 0.003 (reference 0.002);
- `estimation.receiver_code_bias_stand_in` true (reference absent);
- `estimation.ambiguity_resolution.log_search_candidates` true (log lines only);
- the models the fixture does not simulate are off: ocean tide loading, eclipse and noon-turn attitude, the sun-frame
  correction; the troposphere a priori is the standard atmosphere (reference GPT3);
- the length: 6 h from 00:31:30 (reference 3 h from 03:00);
- the GPS priority list adds L5 entries (the run is dual-frequency, L1C and L2W).

**Engine.** `gnss_processor_une2.exe` reads `estimation.phase_colour_state` (its run-end line "User phase-colour state"
is in the binary), so the colour row needs no build. The arms on disk ran on an earlier engine; the three repeated
receivers are compared with them (position trace) as a check, not as a reading.

**Queue.** One slot each at priority 06 through `gates/run_queue/slots.py`, about 25 s each.

## 2. The readings (pre-registered 2026-12-04, before any of these runs is read)

Every reading uses epochs before the start's first hold (the first epoch of `closed_loop_trace.csv` with `n_held` > 0;
a start that never holds contributes all its epochs). Bins: 10 minutes since the start's first epoch, to the earlier of
the first hold and 180 minutes. Per bin and class: the median over the starts of the start's RMS z in the bin (primary),
the pooled RMS z over all epochs, and the number of starts contributing.

### 2.1 Reading (i): the state classes

| Class | Error | Stated sd |
|---|---|---|
| east, north, up | `east_m`, `north_m`, `up_m` of `closed_loop_trace.csv` (against the truth position) | `sig_e_m`, `sig_n_m`, `sig_u_m` |
| ZWD | the engine log's `zwd` minus `truth_tropo.csv` `zwd_m` at the epoch | the log's `zwd_sd` |
| slant ionosphere, between satellites | L1C rows of `closed_loop_sat_trace.csv`: u = `iono_m` - (I_s - I_p), I = `truth_atmo.csv` `I_L1_m`, p the pivot (`iono_var` 0) | `sqrt(iono_var)` |
| float ambiguity, between satellites, L1C and L2W | R = `amb_m` - lambda (N_s - N_p) - lambda (k_s - k_p), N from `truth_ambiguities.csv`, k the wind-up re-base of `tb_grade.py` (round of the truth wind-up at each arc's first epoch); samples with `amb_var` above 1e-6 | `sqrt(amb_var)` |

- The slant and ambiguity classes are read **against the pivot** (as defined above) and **centred** (u or R less the
  epoch's median over the satellites, the form of card UFC 2.2, which removes a level common to every non-pivot
  satellite; the position does not feel such a level). The centred form is the class reading; the against-pivot form
  and the common level (the median over epochs of the epoch's median, per start) are reported beside it.
- **The receiver clock is not read.** No stated clock sd is on disk (the engine log has `clk=` only), and the user's
  clock carries the receiver code bias against the truth clock.
- **"Leaves 1":** the first bin in which the class's primary statistic exceeds 1.3, with at least 20 starts
  contributing. The order of the classes by that bin is the result.
- **Separation:** (i) separates when one class leaves 1 at least one bin before every other class. If it does not,
  lead (b) of card UFC (each class's innovations against the filter's own HP⁻Hᵀ + R) is proposed as a trace column,
  and nothing is built.

### 2.2 The user-facing count (both rows)

- **Wrong first hold:** at the first held epoch, every held sample (`amb_var` at most 1e-6, or tying the epoch's
  smallest non-zero variance with another satellite: `tb_grade.py`'s rule) of L1C and L2W, R / lambda against the
  truth as above. The first hold is wrong when any held sample has |R / lambda| of 0.5 cycle or more. Count over the
  61 starts per row, with the receivers named. Information: held samples off anywhere in the run.
- **The float at the first hold:** `pos_err_3d_m / sig_3d_m` at the last epoch before the first held epoch (the trace
  of the held epoch already carries the fix), and card UFC's float ratio (RMS of the same quotient over minutes 10 to
  50 before the first hold) per start.
- **Wrong against ratio:** the rank of each wrong start among the 61 by both quotients (1 = largest), and the
  one-sided Mann-Whitney p of the wrong starts' quotients against the right ones' (stated with the counts; with fewer
  than three wrong starts, the ranks only).
- **The colour state:** the same count and quotients on `ufbp_<rx>`, paired by receiver, with the first-hold minute
  of both rows.

### 2.3 What the report contains

The class that leaves 1 first (or that none separates), and what the colour state does to the wrong-first-hold
count. No remedy beyond those two statements.

## 2026-12-04: results

Reader `ufc2_read.py` (`read.txt`, `per_start.csv`, in `D:\GnssProcessorSupport\gates\user_float_cal\ufc2\`). All 122
runs exit 0. Check: the three repeated receivers equal the arms on disk on both rows (720 epochs, 3D error identical at
every epoch), so the earlier engine and une2 agree on these arms.

### 3.1 Reading (i): the classes, without the colour state (`ufb`)

Median over starts of the start's RMS z (pooled RMS z in parentheses); starts contributing in the last column.

| Bin (min) | east | north | up | ZWD | slant, centred | ambiguity, centred | starts |
|---|---|---|---|---|---|---|---|
| 0 to 10 | 0.83 (0.92) | 0.79 (0.89) | 0.76 (0.90) | 0.50 (0.62) | 0.79 (0.84) | 0.78 (0.85) | 61 |
| 10 to 20 | 0.84 (1.22) | 1.13 (1.41) | 1.10 (1.37) | 0.85 (1.13) | 1.01 (1.11) | 1.05 (1.27) | 61 |
| 20 to 30 | 1.04 (1.55) | 1.14 (1.44) | 1.08 (1.35) | 0.99 (1.29) | 1.01 (1.11) | 1.13 (1.35) | 61 |
| 30 to 40 | 1.16 (1.81) | 1.20 (1.75) | 1.02 (1.48) | 1.12 (1.73) | 1.08 (1.18) | 1.25 (1.49) | 61 |
| 40 to 50 | **1.61** (2.06) | 1.13 (1.66) | 1.20 (1.61) | **1.54** (2.28) | 1.02 (1.16) | 1.29 (1.52) | 60 to 61 |
| 50 to 60 | 1.88 (2.21) | 1.13 (1.69) | **1.41** (1.88) | 2.08 (2.76) | 1.00 (1.19) | 1.29 (1.66) | 50 to 55 |
| 60 to 70 | 1.72 (2.20) | 1.12 (1.63) | 1.37 (1.66) | 1.95 (2.92) | 0.98 (1.12) | 1.18 (1.57) | 44 to 46 |
| 70 to 80 | 2.07 (2.25) | 1.05 (1.56) | 0.90 (1.48) | 1.63 (3.08) | 1.10 (1.10) | **1.33** (1.52) | 32 to 35 |
| 80 to 90 | 1.85 (2.51) | 1.25 (1.60) | 0.98 (1.30) | 1.96 (2.98) | 1.04 (1.06) | 1.28 (1.48) | 23 to 25 |

- **Leaves 1** (median above 1.3, at least 20 starts): east and ZWD at 40 to 50 minutes, up at 50 to 60, the
  ambiguities at 70 to 80; north and the slant ionosphere never.
- **By the pre-registered rule, (i) does not separate:** east and ZWD leave 1 in the same bin. In the bins of 20 or more
  starts after it, neither median stays ahead (east 1.61 to 2.07, ZWD 1.54 to 2.08, alternating); ZWD's pooled RMS z
  is the larger in every one of them (2.28 to 3.08 against 2.06 to 2.51).
- From 10 minutes the slant ionosphere stays at 1.00 to 1.10 centred (1.08 to 1.20 against the pivot) before every
  hold. The ambiguities sit between: 1.18 to 1.33 centred from 30 minutes (1.23 to 1.45 against the pivot).
- The common level against the pivot is small in the median and wide across receivers: slant +0.06 cm (5th to 95th
  percentile -5.4 to +4.9 cm), L1C ambiguity +0.007 cycle (-0.61 to +0.42), L2W +0.011 (-0.66 to +0.47).

### 3.2 Reading (i): with the colour state (`ufbp`)

No class leaves 1. Every class stays at 0.45 to 0.96 (median) through 50 minutes. The largest after that is ZWD: 1.13
at 50 to 60 minutes, 1.23 at 60 to 70 (54 starts), 1.25 at 90 to 100 (21 starts) and 1.64 at 100 to 110 (17 starts,
below the 20-start bar); pooled 1.4 to 1.9 from 50 minutes. In the bins of 20 or more starts: east 0.61 to 0.96, the
slant ionosphere 0.76 to 0.87 centred, the ambiguities 0.75 to 0.90 centred.

### 3.3 The user-facing count

| | without the colour state (`ufb`) | with it (`ufbp`) |
|---|---|---|
| starts holding | 61 of 61 | 61 of 61 |
| first hold wrong | **1**: S28000SIM | **0** |
| held samples off anywhere | 502 of 451,510 (all S28000SIM) | 0 of 444,108 |
| first-hold minute, median | 74.0 | 86.5 |
| float at the hold (3D error over sd), median | 0.60 | 0.61 |
| card UFC's ratio (minutes 10 to 50), median; starts above 1.2 | 1.32; 39 | 0.85; 14 |

- **The wrong first hold.** S28000SIM at 126.5 minutes holds G03, G06, G09 and G30. G03 is one cycle off the other
  three on L1C and on L2W alike (R/lambda -0.74 against +0.26): a narrow-lane cycle with the wide lane right. None of
  the four has a gap and each starts with a truth wind-up inside (-0.26, -0.13) cycle, so the wind-up re-base plays no
  part. Held to about 200 minutes, the 3D error rises from 9 to 19 cm; after the release (no further hold) it falls to
  1 to 2 cm by 330 minutes.
- **The wrong start against the ratio.** At the hold, S28000SIM's float is the most over-confident of the 61 (3D error
  3.10 times its sd, rank 1; next S29000SIM 2.52, S37000SIM 2.20, S17000SIM 2.18, S31000SIM 2.03, all of which hold
  right). By card UFC's ratio over minutes 10 to 50 it is ordinary (0.85, rank 52). With one wrong start no p value is
  stated (section 2.2).
- **The colour state:** the wrong-first-hold count goes from 1 to 0 (S28000SIM holds right at 63.5 minutes). The first
  hold comes later at 45 starts and earlier at 14 (2 equal): paired median +10.5 minutes (bootstrap 95 % interval +8.0
  to +16.0).

### 3.4 Lead (b), proposed as a trace column (nothing built)

(i) does not separate, so by section 2.1 lead (b) is proposed. For every row of `closed_loop_sat_trace.csv` beside
`sd_innov_code_m` and `sd_innov_phase_m`: the innovation's predicted variance H P⁻ Hᵀ + R, and its split by state
block (position, receiver clock, ZWD, slant ionosphere, ambiguity: H_b P⁻_bb H_bᵀ of each block, the cross terms as one
remainder). Reporting only, default off. Read per class as the innovation's z against the predicted sd, weighted by the
block's share, in the same 10-minute bins. It would tell east from ZWD where the state errors cannot: the two are
coupled through the low-elevation rows that carry both.

## 2026-12-04: does the bed show the field's chain? (the managing session's question)

The managing session's question, after the gps-reference worker's reading of the reference row: on the field the slow
sites are over-confident in minutes 40 to 70 (3D error over sd 1.7 to 3.2 against 0.55 to 1.1 at the quick ones), the
near-zenith code multipath at WTZZ00DEU is raised, and a slant ionosphere from the site's own station removes the
float's offset; the candidate is time-correlated code error that the free slant ionosphere turns into a float bias.
Does the bed show the same chain? The definitions below were fixed in the reader before it was run; they were not
committed beforehand.

**Reader** `ufc2_persist.py` (`persist.txt`, `persist.csv`). Per receiver of `ufb_<rx>`: card UFC 3.2's persistence
(centred differenced residuals before the first hold, Lambda = 1 + 2 sum of rho over lags 1 to 20) of code and of
phase, and their centred RMS; over-confidence in the unheld epochs of minutes 40 to 70 (the field reading's window):
3D error over sd, east RMS z, ZWD RMS z. Spearman over the 58 receivers with at least 10 such epochs (three hold before
minute 45), one-sided permutation p (10,000).

| | over 61 receivers: median (5th, 95th percentile) |
|---|---|
| code Lambda | 1.09 (0.80, 1.67) |
| phase Lambda | 11.70 (6.48, 16.49) |
| 3D error over sd, minutes 40 to 70 | 1.71 (0.76, 3.18) |
| east RMS z / ZWD RMS z | 1.78 (0.48, 3.80) / 1.93 (0.62, 4.76) |

| Spearman rho (p) | 3D error over sd | east z | ZWD z |
|---|---|---|---|
| code Lambda | -0.12 (0.82) | -0.14 (0.85) | -0.22 (0.96) |
| code RMS | +0.05 (0.35) | +0.09 (0.26) | -0.06 (0.68) |
| phase Lambda | +0.18 (0.079) | +0.18 (0.088) | +0.25 (0.033) |
| phase RMS | **+0.42 (0.001)** | +0.26 (0.025) | +0.20 (0.062) |

- **The bed does not show the field's chain.** Its code residuals are close to white (Lambda 1.09): the fixture's code
  multipath (2 and 3 cm, 300 s, card UFC 3.3) is small beside its 0.30 m white code, and neither the code's
  persistence nor its size ranks with any over-confidence. The phase residuals are strongly persistent (Lambda 11.7),
  and their size ranks with the 3D over-confidence (+0.42, p 0.001).
- **The slant ionosphere is not where the bed's float goes wrong** (3.1: 1.00 to 1.10 centred before every hold), and
  the phase-colour state alone takes every class under 1.3 (3.2). On the bed the over-confidence is the phase's
  colour, carried by east and ZWD together.
- **Side by side, the two differ in their code:** the field's near-zenith MP1 is 11 to 21 cm, the bed's code colour
  2 to 3 cm. The bed as built cannot test the field's candidate. A bed with code multipath of the field's size and
  persistence would be needed to put the two side by side (a fixture change, not made here).

## 2026-12-04: the field side (the 17-site table) beside the bed

The managing session passed the gps-reference worker's 17-site table as the field side (shared note GL5C 20; script
and output `D:\GnssProcessorSupport\gates\iono_ceiling\slow_signature.py` / `.txt`; control `_rap_agu3_rpbr_<doy>_<site>`,
days 143 to 147). Its column "err/sigma" is the median of the float's 3D error over sd in the unheld epochs of minutes 40
to 70; the bed's column of the section above is the RMS over the same epochs.

**The bed in the field table's columns.** Reader `ufc2_mp.py` (`mp.txt`, `mp_bed.csv`, `mp_field.csv`) computes MP1 and
MP2 with the field script's own functions (`mp_sites.py`, imported) over a 3-hour window from each user's start, and adds
their persistence (pooled autocorrelation of the arc-demeaned MP1 and MP2, Lambda over lags 1 to 20) on both sides. The
field per-site MP1 at 50 to 90 degrees reproduces the worker's table (WTZZ00DEU 21.3 cm, ARHT 11.2 cm).

| Median (5th, 95th percentile) | bed, 61 receivers | field, 17 sites |
|---|---|---|
| MP1, 10 degrees and up (cm) | 72.3 (65.2, 81.4) | 30.5 (19.8, 65.3) |
| MP1, 50 to 90 degrees (cm) | 34.4 (32.5, 35.9) | 17.0 (11.0, 53.0) |
| MP1 rho at 1 / 10 / 20 epochs | 0.01 / 0.00 / 0.00 | 0.17 / 0.02 / 0.01 |
| MP1 Lambda | 0.78 (0.53, 1.13) | 2.17 (1.43, 12.35) |
| MP2 Lambda | 0.87 (0.67, 1.24) | 3.65 (1.31, 13.86) |

| Spearman against the float's error over sd, minutes 40 to 70 | bed (58 receivers) | field (17 sites; 75 site-days) |
|---|---|---|
| MP1 at 50 to 90 degrees | +0.10 (p 0.22) | +0.76; +0.64 |
| code persistence | MP1 Lambda -0.11, code residual Lambda -0.12 | not in the table (card UFC 3.5: code residual Lambda -0.07 against the position ratio) |
| phase | phase residual RMS +0.42 (p 0.001), Lambda +0.18 | not in the table (card UFC 3.5: phase residual Lambda +0.52, p 0.018) |
| first lasting hold | not read | +0.57; +0.63 |

- **The bed's code is twice the field's in size and white;** the field's is smaller and mildly persistent. Near zenith
  the bed carries 34 cm of MP1 at every receiver (the fixture's 0.30 m white code), the field 11 to 53 cm. The bed's
  MP1 decorrelates within one epoch (Lambda 0.78; its 2 to 3 cm of 300-s multipath is invisible under the white
  part). The field's has Lambda 1.0 to 3.6 at 14 sites, and three persistent sites: BAKE 34.3, CIBG 6.9, ASCG 5.8.
- **At WTZZ00DEU the code is larger, not more persistent:** MP1 near zenith 21.3 cm against ARHT's 11.2, but Lambda
  2.04 against 2.01 and rho at 10 epochs +0.01 against +0.02. In the RINEX MP combination, WTZZ00DEU's extra code error
  decorrelates within about a minute, like ARHT's. (Arc means are removed, so multipath slower than an arc is not
  measured here; card UFC 3.5's differenced post-fit code residuals, Lambda 4.5 to 5.9, carry more persistence than the
  MP combination does.)
- **Neither the bed's code level nor its persistence ranks with the bed's over-confidence;** on the field the code level
  ranks (+0.76) and, in card UFC 3.5, the code persistence does not (-0.07). On both sides the phase persistence
  ranks (+0.52 field, +0.18 bed; on the bed the phase residual size, +0.42).
- **What the bed decides and what it cannot.** The bed's class reading does not show code colour through the free
  ionosphere: the slant class stays at 1.0 to 1.1 and the phase colour alone takes every class under 1.3. The bed
  cannot decide whether the field's chain is that one, because its code is white. The field's own MP combination puts
  WTZZ00DEU's larger code error at the same short persistence as ARHT's. A code level that ranks while its persistence
  does not is also what a larger white code with an under-weighted code row would give. That is a reading of the two
  tables, not a test.

## 2026-12-04: the field side, rows P and W (pre-registered before any run is read)

Order of the managing session after UFC2 was accepted (ae92009): two diagnostic field rows on the 85 starts, no build.
Lead (b) is not built. The bed fixture stays as it is.

**Engine and control.** `D:\GnssProcessorSupport\gates\exe\x64-Release\gnss_processor_m1204r4.exe` (sha256[:16]
dcc0d5b24c7382ea, checked). Control: the gps-reference worker's row `agu3_r4c` on the same engine (the reference user
`agu3_rpbx` unchanged; its arm files differ from `agu3_rpbx` only in the output path and the parse cache). Every row
below is made from the control's own arm file of the same start (`make_arms_field.py`, in
`D:\GnssProcessorSupport\gates\user_float_cal\ufc2\field\`) and differs from it only in the keys named; checked on
`146_wuh2` and `143_arht` for every row.

**Row P, the phase-colour state, in three doses.** The constants' source, by the managing session's ruling: the GPS-only
network file arms `network.phase_colour_state` and writes none of the law's constants, so the network that made these
products runs the loader defaults (0.005 m, 300 s, 20 degrees; the ledger gives the tau as the simulator fixture's).
The user runs that same law. A fit on other days (2026 days 153 to 155) was not ordered. In the words of the ledger row
of `estimation.phase_colour_state`, a field arm with configured values is no evidence: these rows are a diagnostic of
direction, not a case for arming.

| Row | Keys over the control |
|---|---|
| `agu3_r4pl` | `estimation.phase_colour_state` true, `network.phase_colour_sigma_zen_m` 0.0025, `network.phase_colour_tau_s` 300, `network.phase_colour_elev_floor_deg` 20 |
| `agu3_r4p` | the same with sigma 0.005 |
| `agu3_r4ph` | the same with sigma 0.010 |

**Row W, the code row's weight** (`agu3_r4w`). The candidate of the section above: a larger white code under a code row
weighted as if it were smaller. Per site, `filter.measurement_noise.code_std_m` = 0.3 x f, f = the RMS of the post-fit
between-satellite code residual over its stated sd (`sd_res_code_m / sd_sigma_code_m`) at 30 degrees and up, all epochs,
pooled over the site's five control starts (`w_factors.py`). One factor per site (17), applied to its five starts, as
computed (below 1 where the row is weighted too lightly). A post-fit residual is smaller than the row's error by its
redundancy; for code rows under phase that shrinkage is small, so f near 1 means an honest row. The 17 factors are
appended here, committed, before row W runs. The per-site factor is expressible: each start is its own arm file.

**Readings, each row paired against `agu3_r4c`** (`field_read.py`; the slow sites WUH2, CIBG, UTQI, CHTI, WTZZ, QUIN,
BADG, KOKB, the quick ones the other nine):

1. q, the float's 3D error over its stated sd in the unheld epochs of minutes 40 to 70; per site the median over those
   epochs pooled over five days (the 17-site table's "err/sigma"). **Toward 1:** |ln q| smaller than the control's. A
   row moves the slow sites toward 1 when the median over the slow sites of the change in |ln q| is negative and at
   least 6 of 8 move toward 1.
2. The first lasting hold (10 held epochs in a row; none counts 180 minutes), per group, paired.
3. The cost, `utr_grade.py`'s paired rule on the 85 starts: settled 3D (median from minute 60, floor +1 mm), minutes to
   10 and to 5 cm (floor +2 min), hold share from minute 60 (floor -1 point), wrong-looking holds (held, 3D above 20 cm
   for more than 5 minutes; any new one is a cost), the pooled 50th, 90th and 99th percentiles from minute 60 (+0.5,
   +1, +5 mm), epochs above 20 and 50 cm (over max(2 %, 10)).
4. **The dose (row P):** a monotone move at the slow sites is the median slow-site q ordered r4pl > r4p > r4ph and q at
   r4ph below q at r4pl at 6 or more of the 8; at each step the first lasting hold, the wrong-looking holds and the
   tails are stated.

**What each candidate predicts.**

| | slow sites | quick sites |
|---|---|---|
| P, a real lever | q falls toward 1 in order with sigma (r4pl > r4p > r4ph), more in ln q than at the quick sites | q falls less in ln q (their q in the 17-site table: 0.45 to 2.28, BAKE 9.86); those under 1 go further under |
| P, no lever | q unchanged within the neutral spread, or moves not ordered with sigma; or the same fall in ln q as at the quick sites (the stated sd inflated everywhere: not a lever) | the same fall as the slow sites |
| W, the candidate right | f above 1, ranking with q; q falls toward 1 | f near 1, q unchanged |
| W, the candidate wrong | f near 1 (no lever by construction), or f above 1 with q not falling | f near 1 |

Expected cost of either lever: a later first lasting hold (on the bed the colour state cost a median 10.5 minutes),
no new wrong-looking hold, settled 3D and tails within the floors.

**What follows (the managing session's words, recorded before the runs).** If row P moves the slow sites toward 1
without harm, the next question is a fit within the run (card UNE's stopped line reopened with that evidence), and
it goes back to the managing session before anything is built. If row P shows nothing or harm, the phase-colour state
is closed as the field's remedy for this lineage and row W carries the question.

**Queue.** One slot per start at priority 06 through `gates/run_queue/slots.py`.

### Row W's 17 factors (from the control `agu3_r4c`, appended before row W runs)

`w_factors.py` (`w_factors.txt`, `w_factors.csv`). f = RMS of `sd_res_code_m / sd_sigma_code_m` at 30 degrees and up, all
epochs, pooled over the site's five starts; row W's `code_std_m` = 0.3 x f. The spread over a site's five days is
small (largest: ASCG 0.44 to 0.52, BAKE 0.26 to 0.42).

| Site | slow | f | code_std_m | Site | slow | f | code_std_m |
|---|---|---|---|---|---|---|---|
| ARHT | | 0.307 | 0.0922 | KOKB | yes | 0.495 | 0.1485 |
| ASCG | | 0.469 | 0.1407 | POHN | | 0.637 | 0.1911 |
| BADG | yes | 0.468 | 0.1403 | QUIN | yes | 0.443 | 0.1330 |
| BAKE | | 0.319 | 0.0957 | SCRZ | | 0.991 | 0.2973 |
| CEDU | | 0.404 | 0.1211 | STPM | | 0.718 | 0.2153 |
| CHTI | yes | 0.448 | 0.1344 | UTQI | yes | 1.409 | 0.4226 |
| CIBG | yes | 0.645 | 0.1934 | WTZZ | yes | 0.561 | 0.1683 |
| DAV1 | | 0.419 | 0.1258 | WUH2 | yes | 0.856 | 0.2569 |
| HARB | | 0.366 | 0.1099 | | | | |

- **The code row is stated looser than its residual at 16 of 17 sites** (f 0.31 to 0.99); only UTQI's is tighter
  (1.41). At 7 of the 8 slow sites the candidate's premise (a code row weighted as if its error were smaller than it
  is) does not hold by the post-fit residual. Per the prediction table, row W then tests the other direction: the
  code row set to its residual's size, tighter at 16 sites.
- f ranks loosely with the 17-site table's err/sigma (Spearman +0.39, one-sided permutation p 0.06): sites whose code
  is a larger share of its stated sd are the more over-confident, at a code sd still above the residual.
- Row W runs as pre-registered (f as computed, both directions).

### Results of the field rows (2026-12-04)

Readers `field_read.py` (`read_<row>.txt`) and `dose_read.py` (`dose.txt`), in
`D:\GnssProcessorSupport\gates\user_float_cal\ufc2\field\`. All 340 runs exit 0. The control on m1204r4 reproduces the
17-site table's err/sigma at every site (WUH2 3.24, BAKE 9.86). Correction to the factor note above: the second-largest
spread over a site's five days is WUH2's (0.83 to 0.91), not ASCG's.

**q per site** (median over the unheld epochs of minutes 40 to 70, five days) and the dose:

| Site | control | P 0.0025 | P 0.005 | P 0.010 | W |
|---|---|---|---|---|---|
| BADG (slow) | 1.73 | 1.56 | 1.44 | 1.35 | 3.11 |
| CHTI (slow) | 1.96 | 2.61 | 2.50 | 2.45 | 5.11 |
| CIBG (slow) | 2.46 | 2.32 | 1.36 | 1.51 | 2.55 |
| KOKB (slow) | 1.70 | 0.67 | 0.94 | 1.06 | 1.74 |
| QUIN (slow) | 1.82 | 0.90 | 1.27 | 1.52 | 2.36 |
| UTQI (slow) | 2.27 | 1.28 | 0.97 | 1.39 | 2.53 |
| WTZZ (slow) | 1.94 | 1.34 | 0.95 | 0.66 | 2.19 |
| WUH2 (slow) | 3.24 | 3.63 | 4.03 | 4.03 | 3.44 |
| slow, median | 1.95 | 1.45 | 1.31 | 1.45 | 2.54 |
| quick, median | 1.11 | 0.90 | 0.94 | 0.87 | 2.08 |

| Change from the control, median over the group | P 0.0025 | P 0.005 | P 0.010 | W |
|---|---|---|---|---|
| \|ln q\|, slow / quick | -0.115 / -0.220 | -0.415 / -0.367 | -0.248 / -0.286 | +0.113 / +0.105 |
| slow sites toward 1 | 6 of 8 | 6 of 8 | 6 of 8 | 0 of 8 |
| ln 3D error, slow / quick | +0.10 / +0.06 | +0.21 / +0.22 | +0.71 / +1.13 | |
| ln stated sd, slow / quick | +0.39 / +0.34 | +0.68 / +0.57 | +1.08 / +0.87 | |
| first lasting hold, paired median (all) | +1.0 min | +22.5 min | +98.5 min | +0.0 min |
| hold share from minute 60, paired median | 0.0 points | -11.7 | -75.8 | 0.0 |
| settled 3D, paired median | -2.45 mm | +0.40 | +52.65 | +1.50 |
| minutes to 10 / 5 cm, paired median | +1.5 / +0.0 | +14.0 / +15.5 | +50.5 / +81.5 | +4.0 / +2.0 |
| pooled p90 / p99 from minute 60 (control 85.9 / 220.3 mm) | 87.2 / 444.6 | 108.0 / 274.1 | 207.8 / 508.5 | 95.6 / 322.4 |
| epochs above 20 / 50 cm (control 253 / 39) | 891 / 113 | 492 / 15 | 2,197 / 217 | 467 / 140 |
| new wrong-looking holds (all at WUH2) | 3 | 2 | 1 | 1 |
| costs past the rule's floors | tails, counts, 3 new holds | t10, t5, hold share, tails, count above 20 cm, 2 new holds | every row of the rule | settled, t10, tails, counts, 1 new hold |

- **Row P is no lever by the pre-registered table.** Each dose passes the per-row count (6 of 8 slow sites toward 1),
  but the quick sites fall by as much or more in ln q (-0.220, -0.367, -0.286 against -0.115, -0.415, -0.248), and the
  dose is not monotone (slow median 1.45, 1.31, 1.45; q at 0.010 below q at 0.0025 at 4 of 8). The fall is the stated
  sd inflating at every site (ln +0.39 to +1.08 at the slow sites) while the error grows (ln +0.10 to +0.71): "the
  stated sd inflated everywhere", the no-lever row of the prediction table. WUH2, the slowest, rises at every dose
  (3.24 to 4.03).
- **Every dose costs.** At 0.0025 the tails and the counts above 20 and 50 cm grow (p99 +224 mm) and three wrong-looking
  holds are new at WUH2. At the network's 0.005 the first lasting hold comes 22.5 minutes later and the hold share
  falls 11.7 points. At 0.010 the holds are lost (hold share from minute 60, 78 % to 11 %) and the settled 3D grows
  by 53 mm.
- **Row W moves away from 1.** With the code row set to its residual's size (tighter at 16 sites) q rises at slow and
  quick sites alike (+0.113, +0.105 in |ln q|; slow median 1.95 to 2.54), with costs (settled +1.5 mm, t10 +4 min,
  tails, one new wrong-looking hold at 146_wuh2). At UTQI, the one site whose code row was loosened (f 1.41), q rises too (2.27 to 2.53). The candidate's premise did not hold at 7 of 8 slow sites (the
  factors above), and the opposite move makes the float more over-confident, not less.
- **Caveat on q.** Its epochs are the unheld ones of minutes 40 to 70; a row that holds later contributes more of them
  (CEDU 40 epochs in the control, 223 at 0.005). The paired error and stated-sd medians above carry the same window.
- **What follows, by the rule recorded before the runs:** row P shows harm, so the phase-colour state is closed as the
  field's remedy for this lineage. Row W carries the question and does not move the slow sites toward 1 either.

## 2026-12-04: the acceptance side: a scale on the search covariance measured by the run itself (pre-registered before any reading)

The managing session's order of 2026-12-04 (acceptance side), from disk: no run, no build. Written before any factor
or ratio of this section is read.

**Was it tested before?** No. Cards UNE (sections 3 and 4) and UFC (sections 3 and 4) tested laws fitted to the
measurement noise R (the code factor, the phase-colour law), never a scalar on the covariance entering the search
measured by the run on itself. The one scalar on the search covariance is card GL5U3 section 4: one start
(`_rap_agu3_e26d_146_wuh2`), its success rate bracketed offline at the constant factors 1.5, 2 (the pooled factor at
hold time) and 2.87 (WUH2's ratio measured against the reference coordinate), not a factor measured causally by the run.

**What a scalar does to each test of the reference user** (code read: `src/core/filter/FixingGateForms.cpp`,
`src/core/filter/AmbiguityResolver.cpp`), every stated sigma multiplied by F > 1 (the search covariance by F²):

| test | statistic | effect of F > 1 |
|---|---|---|
| ratio | s2 / s1 | none: both norms scale by 1/F² |
| success rate (`min_success_rate` 0.999; replaces the position-sigma gate) | Π (2Φ(1/(2√d_i)) - 1) | falls: refuses more |
| pair sigma (`nl_pair_sigma_test`) | max \|f_k\| / σ_k against z(α/(2n)) | falls by 1/F: admits more |
| settle (`nl_pair_settle_test`) | max \|y_k - y0_k\| / √(q0_k - q_k) | falls by 1/F: admits more |
| common fraction (`nl_pair_common_test`) | t of the mean fraction, from the fractions alone | none (σ only selects arcs above 0.01 cycle) |
| small-call odds (`nl_pair_small_call_odds`; calls of 1 or 2 new arcs only) | min (1 - 2\|f\|) / (2σ²) against ln 1e6 | falls by 1/F²: refuses more |
| wide-lane code admission (`wlCodeAdmitsBySigma`) | reach z(α/2)·σ_w against the fraction d and 1 - d | the reach grows: a pair whose other integer falls inside it is dropped |

The order's premise holds for the success rate and the small-call odds. It is reversed for the pair-fraction test: its
sigma form divides the fraction by the stated sd, so a wider sd admits a larger fraction. At a first fix of three pairs
or more, the success rate is the only test a scale can make refuse.

**Starts.** The 85 of `agu3_r4c` (engine m1204r4), the 85 of `spp1` (the same arms plus `search_includes_pivot` true),
the bed's 61 of `ufb` (with truth); `agu3_r4j_144_wuh2` for the count only.

**Definitions (fixed now).**
- **First-fix epoch t_f:** the first epoch with a `WL-constrained AR succeeded` line in the start's resolver log (both
  rotations). A start with none is listed and left out.
- **The float at the decision:** the `closed_loop_trace.csv` row with the largest tow below t_f and `n_held` 0. The
  measured ratio q_f = `pos_err_3d_m / sig_3d_m` there. The bed's error is against truth. The field's is against the
  trace's reference coordinate; a second value against the settled position (median east, north and up of the held
  epochs from minute 60) is given as a check and not used by the rule.
- **Candidate factors**, from the `closed_loop_sat_trace.csv` rows with tow below t_f, elevation 20 degrees and up (the
  user's mask) and `sd_pivot` set, with z = `sd_res_*_m / sd_sigma_*_m` (exact zeros dropped), z centred per epoch and
  signal (card UFC 3.2), arcs = runs of 30 s steps of one (satellite, signal, pivot), ρ_k pooled over the arcs for
  k = 1 to 20 and Λ = 1 + 2 Σ ρ_k (card UFC 3.2's form):
  - F_P = √max(Λ_phase, 1), the phase persistence (the bed's diagnosis);
  - F_C = √max(Λ_code, 1), the code persistence (cards UFC 3.2 and UNE);
  - F_I = the RMS of `sd_innov_code_m / sd_sigma_code_m` over the same rows from minute 5: the code innovations against
    the row's stated sd. `sd_sigma_code_m` is the row's R only; the innovation's predicted part H P Hᵀ is not on disk,
    so F_I is biased high by √(1 + HPHᵀ/R), small for code rows past ignition. The phase innovations are not used:
    their predicted part is dominated by the float ambiguity's variance, not on disk per row.
  - **Estimable** when the window holds 40 epochs (20 minutes) or more and at least 200 lag-1 pairs (F_P, F_C) or 200
    rows (F_I). Otherwise F = 1 (a key would not act yet) and the start is listed.

**Step 2, the rule** (per candidate; three candidates, so each test at 0.05 / 3). A candidate ranks when both hold:
1. Spearman ρ(F, q_f) > 0 with a one-sided permutation p under 0.0167 on each of the three sets (r4c, spp1, bed);
2. on both field sets, the starts of the 8 slow sites (WUH2, CIBG, UTQI, CHTI, WTZZ, QUIN, BADG, KOKB) carry a larger
   F than those of the 9 quick ones, one-sided Mann-Whitney permutation p under 0.0167.

Also given: each known wrong start's rank by F in its set. A candidate that fails is closed in this step.

**Step 3** (only for a candidate that ranks): offline at t_f, every stated sigma times the start's F.
- **Success rate.** The conditional variances d_i are not on disk (`log_search_spectrum` off in every run), so the scaled
  value is bracketed from the logged P_s (`p_succ`, six decimals) and the search's n: n equal d_i, or one d_i carrying
  all of it. The bracket was checked on 2,480 random sets of 2 to 7 conditional variances (P_s 0.99 to 0.999999, F 1.05
  to 3): the scaled value fell inside it every time. Refused when the bracket's upper end is under 0.999, admitted
  when its lower end is at least 0.999, undetermined otherwise (counted apart).
- **Small-call odds:** recomputed exactly from the PAIRODDS lines (f, σ) for calls of 1 or 2 new arcs.
- **Not recomputable from disk:** the exact success rate; the search on a reduced set when the wide-lane admission
  drops a pair under F (counted per start from WLBRANCH's w and σ_w; the search is not rebuilt); the run after a
  refusal (the logged later epochs are conditioned on the fix taken).
- **Counts:** wrong first fixes refused (bed: `first_hold_wrong` of `per_start.csv`, the truth rule of section 2; field:
  144_wuh2 in r4c and r4j, 146_wuh2 in spp1, and any start whose held epochs from t_f exceed 20 cm in 3D for more than
  5 minutes in an episode beginning within 5 minutes of t_f); right first fixes refused.
- **Minutes later** for each right first fix refused: not readable from the logs, so modelled. The static float's
  information grows with elapsed time, d_i(t) = d_i(t_f)·(t_f - t_0)/(t - t_0) (t_0 the start's first epoch), the other
  tests taken as passing; the first 30 s epoch at which the scaled bracket admits (both ends given). A model, labelled
  as one.
- **The statistic, its null and its level:** the bootstrap success rate P_s(F) = Π_i (2Φ(1/(2F√d_i)) - 1) of the
  decorrelated float; null hypothesis: the float ambiguities are Gaussian about the true integers with covariance F²Q (Q
  the filter's stated covariance, F the start's own factor measured up to t_f); level: P_s(F) at least 0.999
  (`min_success_rate`, the reference user's own: a wrong fix at most once in a thousand decisions). Nothing is fitted to
  these starts: F comes from each start's own residuals, and K = 20, the 20-degree mask and the window floor are fixed
  here before reading.

**Decision.** No candidate ranks: the acceptance-side scale is closed. One ranks and refuses the known wrong first fixes
at a price (right first fixes refused, modelled minutes) the managing session can weigh: proposed as a key, default
off. Otherwise closed.

Reader: `D:\GnssProcessorSupport\gates\user_float_cal\ufc2\accept\accept_read.py` (written after this text).

## 2026-12-04: the acceptance side: results (step 2 closes every candidate)

Reader `D:\GnssProcessorSupport\gates\user_float_cal\ufc2\accept\accept_read.py` (`accept.txt`, `accept_starts.csv`);
the descriptive count below: `descr_fp.py` (`descr_fp.txt`). One correction made before the first reading was kept: the
bed's `first_hold_wrong` is a count of wrong held samples, not a flag; the reader takes "more than 0" as wrong.

**Starts with a first fix:** r4c 79 of 85, spp1 80 of 85, the bed 61 of 61. Without one: r4c 145_bake, 144_cibg and
144 to 147 utqi; spp1 145_bake, 144_cibg, 146_pohn, 143_utqi and 147_utqi. Every factor estimable at every first fix
(windows of 40 epochs or more). The bed's first fixes fall on card UFC2's first holds at every receiver.

| candidate | set | median (5 to 95 %) | Spearman with q_f (one-sided p) | slow against quick (one-sided p) | known wrong start: rank by F (by q_f) |
|---|---|---|---|---|---|
| F_P (phase persistence) | r4c | 3.10 (1.52 to 4.18) | +0.32 (0.0023) | 3.57 against 2.61 (0.0000) | 144_wuh2: 40 of 79 (4) |
| | spp1 | 2.89 (1.31 to 3.95) | +0.36 (0.0006) | 3.25 against 2.38 (0.0000) | 146_wuh2: 28 of 80 (1) |
| | bed | 3.24 (2.12 to 3.86) | **-0.12 (0.82)** | | S28000SIM: 44 of 61 (5) |
| F_C (code persistence) | r4c | 2.20 (1.34 to 3.98) | -0.18 (0.94) | 2.09 against 2.45 (0.98) | 45 |
| | spp1 | 2.20 (1.24 to 3.97) | +0.05 (0.33) | 2.06 against 2.51 (0.98) | 54 |
| | bed | 1.07 (1.00 to 1.32) | +0.00 (0.49) | | 24 |
| F_I (code innovation over its R) | r4c | 0.47 (0.32 to 0.98) | +0.33 (0.0015) | 0.48 against 0.45 (**0.061**) | 8 |
| | spp1 | 0.47 (0.32 to 1.01) | +0.30 (0.0042) | 0.48 against 0.45 (**0.051**) | 13 |
| | bed | 1.01 (0.99 to 1.05) | -0.01 (0.54) | | 21 |

The level of each test is 0.0167 (0.05 / 3).

- **By the rule, no candidate ranks, so step 3 is not run and the scale is closed:**
  - F_P passes both field tests and fails the bed;
  - F_C fails everywhere;
  - F_I passes the field correlations, fails the slow-against-quick test on both field sets and fails the bed.
- **The closure does not rest on the bed alone.** F_P separates the slow sites from the quick ones on the field, but it
  does not single out the wrong first fixes. They sit mid-set by F_P (ranks 40 of 79, 28 of 80, 44 of 61), while the
  measured ratio puts them at the top (ranks 4, 1, 5). On the bed F_P is near-uniform (2.1 to 3.9: the bed's phase
  colour is one law at every receiver), and q_f at one epoch is one draw. A factor of that spread cannot order the
  bed's starts, and its wrong start is not among the larger factors either.
- **Field check against the settled position** (not in the rule): F_P +0.11 (p 0.16) on r4c and +0.22 (p 0.026) on
  spp1; F_I +0.30 and +0.24. The settled position is itself biased at the starts that hold wrong integers (WUH2 144:
  q 1.33 against 2.71), so this check is weak at exactly the starts in question.
- **Field rule for wrong-looking first fixes:** it adds no start beyond the named ones. It flags spp1 146_wuh2 and not
  144_wuh2 in r4c or r4j, whose error passes 20 cm later than 5 minutes after the fix (card UFC 4.3's wrong hold from
  73.0 minutes). The named three are counted wrong as pre-registered.

**Descriptive only, outside the rule** (the success-rate bracket at each first fix with the stated sigmas times the
start's own F_P):

| set | first fixes | refused | admitted | wrong refused | logged P_s at the first fix, median |
|---|---|---|---|---|---|
| r4c | 79 | 67 | 12 | 1 of 1 | 0.999424 |
| spp1 | 80 | 71 | 9 | 1 of 1 | 0.999250 |
| bed | 61 | 58 | 3 | 1 of 1 | 0.999519 |

The success rate at a first fix sits at the gate's margin: 78 to 86 % of the logged values are under 0.99999. The three
wrong first fixes (0.999656, 0.999378, 0.999022) sit in the same band as the right ones. A constant factor of 1.1
refuses all three, and at that epoch it also refuses 48 of 78, 49 of 79 and 32 of 60 right first fixes (r4c, spp1, bed;
1.5 refuses 67, 72 and 57). The success rate can therefore separate wrong from right first
fixes only through the factor, and no factor measured here does. The minutes such refusals would cost were not
modelled: step 3 was not reached.

**What cannot be read from these runs:** the exact scaled success rate (the conditional variances are not logged:
`log_search_spectrum` off); the search on a reduced set; the run after a refusal.

**Recommendation: closed.** A covariance scale measured by the run, as specified here, does not refuse the known wrong
first fixes without refusing nearly every right one. What separates the wrong first fixes is the float's actual error
over its stated sd, which needs an independent reference. From disk, the largest fraction at the three wrong first fixes
is 0.410, 0.344 and 0.145 cycle (PAIRSIGMA `cap_frac` and the success lines). A fraction-based bound (card GL5U3
sections 6 and 7, the old cap and the per-pair odds gate) meets two of the three; it is a separate line, not this card's.

## 2026-12-04: one factor on the float's covariance for the entry and the release (pre-registered before any reading)

The managing session's addition to the acceptance-side order: the factor serves two tests, so it is defined on the
float's covariance. The release test is card HRT's (branch `docs/hold-release-test-2026-12-04` at 68798aa): a twin
float that no hold touches, T = (â_tw - N_H)ᵀ Q_tw⁻¹ (â_tw - N_H) with chi-square |H| and q = dᵀ (P_tw - P_main)⁻¹ d
with chi-square 3, at the stated α. The managing session ruled that the level stays at α and the correction goes into
the covariance. Written before any value of this section is read; the section above closed the three single
components (F_P, F_C, F_I) as candidates, and this one defines their product as the covariance factor.

**The definition.** The float's covariance P is replaced in every test by D P D, D = diag(F_class) over the state
classes. D P D is positive definite whenever P is, cross-covariances keep their correlations, and every quadratic form
of the tests scales by 1/F² within a class. Two classes, because the residuals' persistence differs between code and
phase (section above: F_C median 2.2, F_P 3.1 on the field, 1.07 and 3.24 on the bed):
- **the code class:** F_c² = s_c²·Λ_c;
- **the phase class:** F_p² = s_p²·Λ_p.

Here s² is the variance of unit weight of the class's between-satellite rows and Λ = 1 + 2 Σ_{k=1..20} ρ_k their
integrated autocorrelation over 20 epochs (card UFC 3.2's form). The argument: a filter that takes its rows as white
with variance σ² gives a state averaged over many epochs a variance too small by s²Λ when the rows' true variance is
s²σ² and their correlation sums to Λ. The scalar form is F = max(F_c, F_p), used when one number has to serve, such as
the narrow-lane block of the search, whose float error mixes the code's averaging and the position's projection.
Which class governs that block is a measurement that waits for the float-only bed rows (below).

**The estimator in the engine** (what a key would compute). Over the start's own rows up to the epoch of use, each
class's rows (elevation at or above the user's mask, between satellites), with the normalized innovation of each row,
e = v / √((H P Hᵀ + R)_ii):
- s² is the mean of e², centred per epoch and signal, times m / (m - 1) for the m rows of the group;
- the ρ_k are pooled over the arcs of 30 s steps of one (satellite, signal, pivot), as card UFC 3.2.

**Its uncertainty at the epoch of use:** the delete-one-satellite jackknife of ln F² (each satellite's rows on both
signals left out in turn), standard error se(ln F). Reported with F̂. The tests use F̂. The integrity variant
exp(ln F̂ + 1.645 se), its one-sided 95 % upper bound, is named and is not used by the rule below.

**Usable from** epoch 2K + 1 = 41 of a start (20.5 minutes at 30 s: the first epoch at which a lag-20 sum has an
arc that long) and with at least 4 satellites carrying such an arc. Before that F = 1 (no inflation), and the decisions
taken in that window are counted.

**On disk** the innovation's predicted part H P Hᵀ is not written. So:
- **code:** s_c is taken from `sd_innov_code_m / sd_sigma_code_m` (R only: an upper bound, by √(1 + HPHᵀ/R), small
  past ignition);
- **phase:** s_p is taken from the post-fit `sd_res_phase_m / sd_sigma_phase_m`. A post-fit residual is shrunk by its
  redundancy, so this is a lower bound. The phase innovation is not usable: its predicted part holds the float
  ambiguity's variance.
- **Λ:** from the post-fit series for both classes (the section above's F_P² and F_C²).

The from-disk F_c leans high and F_p leans low. The rule below reads them as they are, and the bias is stated with the
result.

**Reading now, from disk, at the first-fix epoch** (the section above's starts, t_f and q_f), three candidates at
0.05 / 3: F_c, F_p and F = max(F_c, F_p), each with se.
1. **Ranking.** The section above's rule: Spearman with q_f on r4c, spp1 and the bed; slow against quick on both field
   sets.
2. **The factor's null.** The scaled float's error over its sd, q_f / F, against the 3D sd. A calibrated float has
   E[q²] = 1 (`sig_3d_m` is the root of the trace of the position covariance), so the statistic is the RMS of q_f / F
   per set, with a 95 % bootstrap interval over the starts. The null holds when the interval contains 1. The median is
   given beside it; the RMS of the unscaled q_f is the control.
3. **The usable epoch:** how many first fixes fall before epoch 41, and the median se(ln F) at the first fix.

**What waits for rows `agu3_r5f`, `agu3_r5fj` and the bed's search-off rows** (the reference user with the integer
search off; ordered from the gps-reference worker, run by it). Re-read there, every epoch from 41 on:
1. **The ranking:** the Spearman of F(t) with q(t) pooled per 10-minute bin, and per site of the median F against the
   median q from minute 40.
2. **The null:** the RMS of q(t) / F(t) per 10-minute bin and per site class (slow, quick, bed), each to sit at 1, with
   the unscaled RMS as the control.
3. **The ambiguity class on the bed**, which has truth: the float between-satellite ambiguity's error over its stated
   sd, with the scaled sd F_c, F_p and max. This shows which class governs the narrow-lane block, and so which F
   enters the search and the twin's T.
4. **HRT's T and q:** their null at the stated α with the scaled covariance, once the twin is built (card HRT,
   order 1).

## 2026-12-04: one factor on the float's covariance: the from-disk reading at the first fix

Reader `D:\GnssProcessorSupport\gates\user_float_cal\ufc2\accept\cov_read.py` (`cov.txt`, `cov_starts.csv`). Every
first fix is usable (at or after epoch 41, with 4 or more satellites carrying a 41-epoch arc).

| set | factor | median (5 to 95 %) | median se(ln F) | Spearman with q_f (p) | slow against quick (p) | RMS of q_f / F [95 %] | wrong start: rank, q_f / F |
|---|---|---|---|---|---|---|---|
| r4c | F_c | 0.80 (0.53 to 2.21) | 0.13 | +0.15 (0.092) | 0.78 / 0.80 (0.48) | 2.15 [1.51, 2.89] | 12 of 79 |
| | F_p | 0.75 (0.34 to 1.61) | 0.17 | +0.51 (0.0000) | 0.95 / 0.59 (0.0002) | 1.96 [1.68, 2.25] | 15 |
| | F = max | 0.97 (0.59 to 2.25) | 0.14 | +0.41 (0.0002) | 1.03 / 0.89 (0.13) | 1.37 [1.22, 1.53] | 13, 1.42 |
| | unscaled | | | | | 1.75 [1.30, 2.33] | |
| spp1 | F_c | 0.78 (0.49 to 2.27) | 0.13 | +0.18 (0.052) | 0.79 / 0.77 (0.46) | 1.97 [1.61, 2.37] | 21 of 80 |
| | F_p | 0.68 (0.29 to 1.46) | 0.19 | +0.50 (0.0000) | 0.80 / 0.57 (0.0005) | 2.35 [2.03, 2.68] | 19 |
| | F = max | 0.94 (0.51 to 2.27) | 0.14 | +0.32 (0.0024) | 1.00 / 0.90 (0.23) | 1.69 [1.41, 2.02] | 22, 3.10 |
| | unscaled | | | | | 1.61 [1.41, 1.82] | |
| bed | F_c | 0.89 (0.82 to 1.11) | 0.08 | +0.06 (0.33) | | 1.55 [1.38, 1.72] | 21 of 61 |
| | F_p | 0.85 (0.54 to 1.24) | 0.16 | +0.02 (0.42) | | 1.82 [1.56, 2.07] | 31 |
| | F = max | 0.97 (0.84 to 1.26) | 0.10 | +0.04 (0.37) | | 1.47 [1.29, 1.64] | 34, 2.39 |
| | unscaled | | | | | 1.42 [1.26, 1.58] | |

Components (medians):

| set | s_c | Λ_c | s_p | Λ_p |
|---|---|---|---|---|
| field | 0.39 | 4.8 | 0.24 to 0.26 | 8.3 to 9.6 |
| bed | 0.85 | 1.14 | 0.26 | 10.5 |

- **By the rule, no candidate ranks:**
  - F_p ranks both field sets, more strongly than F_P alone (Spearman +0.51 and +0.50, slow against quick p 0.0002 and
    0.0005), and fails the bed (+0.02);
  - F_c fails everywhere;
  - F fails the slow-against-quick test and the bed.
- **The null fails for every factor:** no RMS interval contains 1. The scaled float's error over its sd stays at 1.4
  to 2.4. With F = max it is below the unscaled control on r4c only (1.37 against 1.75), and above it on spp1 and the
  bed.
- **The wrong starts rise in rank** against the section above (F: 13 of 79, 22 of 80, 34 of 61, where F_P put them at
  40, 28 and 44). They are still not at the top, and the scaled ratio leaves 146_wuh2 at 3.1 and S28000SIM at 2.4.
- **The cause is the from-disk proxy, not shown to be the definition.** The phase scale comes from post-fit residuals
  (s_p 0.24 to 0.26 on both beds). Before a fix the float ambiguities absorb most of a phase row, so these residuals
  are shrunk well below the innovation's scale, and F_p sits under 1 at most starts. On the bed, whose float is
  over-confident by truth (unscaled RMS 1.42), the same proxy puts F_p at 0.85: it does not measure the noise's
  scale. The code scale (an upper bound)
  is 0.39 on the field: the stated code sd is about 2.5 times the code innovation, consistent with row W's factors.
  The definition needs the normalized innovation e = v / √S_ii, with S = H P Hᵀ + R.
- **The innovations are not on disk, but the engine can write them.** The log-only key `estimation.log_innovation_test`
  writes, per update, each row's innovation, its √S_ii and the overall T = vᵀ S⁻¹ v with its m rows (KalmanFilter.cpp,
  "nothing reads it"). It is off in every run read here (`agu3_r4c`, `spp1`, `ufb`: 0 INNOV lines).

**What waits.** The every-epoch reading on `agu3_r5f`, `agu3_r5fj` and the bed's search-off rows is the one that can
decide the definition, only if those rows carry `estimation.log_innovation_test` true; without it they give the same
proxy as here. With it, it gives:
- s² and Λ from e for each class;
- se from the jackknife;
- the ranking of F(t) against q(t);
- the null (the RMS of q(t) / F(t) at 1, per bin and site class);
- on the bed, the ambiguity class's error over its scaled sd.

That reading goes to a continuation card: this file is at the 60 KB bar.

## 2026-12-05 addendum: the field question of row P is open again at fitted values

The managing session's ruling (2026-12-05), recorded here; nothing above is changed. Row P's doses (2.5, 5 and 10 mm,
each at 300 s, floor 20 degrees) were not the field's values. Card ORG2's reading of the field's colour on today's
posture, with card SFR's instrument (`scripts/clock_level/phase_acf.py`, the network's post-fit ionosphere-free phase
residual) against the simulator network on the same engine family, gives about 2.9 mm (2026 day 146) and 3.1 mm
(Oregon, 2026 day 316) at zenith, a post-fit correlation time of 47 s and 24 s against the simulator's 112 s (so an
injected-equivalent 126 s and 64 s by card SFR's ratio rule), and the 1/sin(e) law with no floor at 20 degrees.
Files: `D:/GnssProcessorSupport/gates/orgn_step1/DESIGN_user_phase_colour_2026-12-05.md`, section 3, and
`gates/orgn_step1/pcol/`. So "closed as the field's remedy for this lineage" stands for the doses read, not for the
state: the field rows at the fitted values (`pcPCf`, 85 starts; `pcPCfo`, 98 Oregon starts) and the bed rows at the
fixture's exact law (`pcPC`, `pcPCw` with the white part at 1 mm) are ordered on `gnss_processor_m1205r12.exe`; their
results go to card ORG2. The managing session's own reading of `ufb` against `ufbp` (3D error over stated 3D sigma, by
10 minutes, float epochs): 0.88, 1.28, 1.41, 1.65, 1.81, 2.05 without the state; 0.83, 0.97, 0.93, 0.95, 1.04, 1.12
with it, time to 10 cm 56.5 to 48.0 minutes, first hold 74.0 to 86.5 minutes: the float is honest, the gates fire
later.
