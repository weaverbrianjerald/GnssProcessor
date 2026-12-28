# DZW: the differential wet delay of a baseline never left the innovation

**STATUS**

- **id:** DZW
- **topic:** filter
- **status:** open
- **summary:** With `baseline.estimate_differential_tropo` a double-differenced baseline carries the rover's zenith wet
  delay less the reference's as one state. The phase rows held its partial in the design matrix, and the innovation did
  not subtract it: each update added the whole correction to the state again. The state ran away from the observations
  and took the position with it. Found by an audit of the mathematical reference against the code; the register held
  the symptom (`UA12` ends at -0.643865 m) since October. Mended without a key: a baseline run with the state moves,
  one without it does not, and no network or PPP run has the state. None of the 18 networks of the record and none of
  the 87 runs of round 50f's equality sets is a baseline.
- **dates:** 2026-12-22 (finding, mend, unit cases, runs), 2026-12-26 (the runs read), 2026-12-27 (the start sigma, the arms of the user gate, the stated phase noise).
- **knobs / posture:** none of its own. `baseline.estimate_differential_tropo` is on in `config/baseline_single.json`
  and `config/baseline_multi.json` and off in the loader.
- **code:** `src/core/measurement/MeasurementModelDd.cpp` (`ddInnovations`, `ddEnsureAmbiguities`, `ddWetDelayColumn`,
  `DdRow::wetDelayPartial`); tests `tests/test_dd_wet_delay_state.cpp` (suites DdWetDelayState, DdWetDelayFilter);
  branch `fix/baseline-wet-delay-2026-12-26`.
- **run dirs:** `D:/GnssProcessorSupport/runs_dzw/`; tools, forecast and outputs `D:/GnssProcessorSupport/gates/baseline_dzwd_1222/`.
- **source:** finding F1 of `D:/GnssProcessorSupport/gates/latex_docs_1222/CODE_FINDINGS.md`; the managing session's order
  of 2026-12-22 09:42.

**Outcome.** Mended and proven. On five IGS pairs of 2026 day 145 the state agrees with the difference of two PPP wet delays within 10 mm in 10 of 10
runs, where it ran up to 11.6 m away before, and the rover ends the day within 32 mm of its published place. Two lines of the
forecast were missed (section 5): in the first hours two pairs and `UA12` are worse than before the mend. The east error of CEBR-MADR has no
known cause (section 6). In round 51 nothing else moves a baseline run (section 7). The two
baseline files state 2 mm of phase noise in place of 1 (section 8).

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The defect

Both model runs of a baseline take a zenith wet delay of zero (`ApplicationBaseline.cpp`, the rover's and the
reference's), so a double difference holds the rover's surplus wet delay times (wet mapping of the satellite) - (wet
mapping of the pivot). The filter carries the surplus as the state `DZWD`. Three places of the build must use it alike:

| place | before | now |
|---|---|---|
| design matrix, phase rows (`ddAssemble`) | the partial | the partial |
| innovation, phase rows (`ddInnovations`) | the row less its ambiguity | the row less its ambiguity and the partial times the state |
| start value of a new ambiguity (`ddEnsureAmbiguities`) | the row | the row less the partial times the state |

With the state left in the innovation the filter sees the same misfit at every epoch and corrects for it every time.
The outlier response needs no change: it starts an ambiguity again at its value plus the innovation, which now leaves
the row at zero. Code rows carry neither the partial nor the state, as before: at the lengths of these baselines what
they keep of the wet delay is far below their noise.

## 2. What it does, computed before any run

A simulated baseline without noise, eight GPS satellites on moving lines of sight, a planted wet delay of 40 mm and the
filter's own equations (`gates/baseline_dzwd_1222/emul.py`):

| after | wet delay, state left in | position off | wet delay, state taken out | position off |
|---|---|---|---|---|
| 0.5 h | +0.807 m (sigma 6.1 mm) | 540 mm | +0.036 m | 27 mm |
| 1 h | +3.180 m (sigma 2.5 mm) | 752 mm | +0.039 m | 9 mm |
| 2 h | +6.740 m (sigma 1.6 mm) | 112 mm | +0.040 m | 1 mm |

The unit cases plant the same world and drive the engine's own filter over it.

## 3. What stayed out, and what else moves

**The register's row**, open from October to this card, read: "Differential ZWD of a baseline. `UA12` (8.7 km) ends at -0.643865 m, sigma 1.9 mm. Not investigated."

**Three small baseline faults (UB13) and the complete reset (UB4)** waited "for the next baseline change", which this is. They are left out: the runs of this card are forecast for one cause, and a complete reset that can fire would be a second one in the
same comparison. They belong together, because a complete reset that fires today would leave this very state at zero variance (`resetFilterCovariance`, the branch for a baseline, sets the ambiguities alone). They get a commit of their own with their own cases and the
same five pairs, by 2026-12-31.

**Declared moves.** Four arms of the user gate (`scripts/uom_gate.py`) are baselines with the state and move with this change: `u_baseline`, `u_baseline_if`, `UA12`, `UA13`. No other arm has the state.

## 4. 2026-12-26: the runs before and after

Engines m1222r50f (before) and the same sources with the mend; forecast frozen before the first run; tools `bl_read.py`, `net_pair.py`, `worst.py`, `worst_n.py` in `gates/baseline_dzwd_1222/`. S is the shipped form, I the ionosphere-free one.

| line of the forecast | result |
|---|---|
| 1. after: wet delay within 10 mm of the PPP difference, mean of hours 6 to 24 | 10 of 10 runs, five pairs in two forms (largest 8.5 mm); before, the state ended 0.5 to 11.6 m away |
| 2. after: rover within 40 mm of its published place at 24 h, median within 20 | 10 of 10 runs (largest 31.5 mm); median 11.6 mm |
| 3. before: the state ends over 0.3 m away in at least four of five pairs (S) | 5 of 5 |
| 4. before: the largest error of hours 2 to 24 is larger than after in at least four of five pairs (S) | **missed: 3 of 5** |
| 5. without the state the two engines write the same bytes | 5 of 5 |
| the register row's own case (`UA12`): its position closer to the published one after than before | **missed**: 111 mm from the antenna reference point at 2 h, 87 before |

The reference network of record is untouched: ten epochs of day 153 on both engines, products and 66 trace files equal to the byte.
**The register row's own case, not an evaluation** (`UA12`, 2 h of 2024 day 129): the state ends at -20 mm instead of -636. The shipped file over its whole day: +8.6 mm, the rover 25 mm from the antenna reference point.

## 5. The three misses

1. SEYG-SEY2: the largest error of hours 2 to 24 is 109 mm, before 93.
2. CEBR-MADR: 132 mm, before 61.
3. `UA12` at 2 h: 111 mm from the antenna reference point, before 87.

The first two stand at 2.0 hours.

| pair, 3D error at 2 h (mm) | wet delay not estimated | before the mend | after |
|---|---|---|---|
| SEYG, SEY2 | 113 | 89 | 104 |
| CEBR, MADR | 115 | 40 | 132 |
| WAB2, ZIM3 | 60 | 98 | 32 |
| OUS2, DUND | 86 | 16 | 8 |
| STR1, TID1 | 31 | 488 | 46 |

- **SEYG-SEY2: the state still has to find its value.** Without the state this pair is about 110 mm off all day (3D rms 111, 107 and 117 mm over hours 2 to 6, 6 to 12 and 12 to 24), because some 50 mm of wet delay are missing and stand in the height. With the state the error at 2 hours is the same (104 mm; east, north, up +5, +17, -103). The state stands at -15 mm there, two PPP runs say -58, and the error falls to 31 mm as it gets there. The run-away state happened to take part of the height error at that hour; at STR1 the same chance cost 488 mm.
- **CEBR-MADR: part of the error belongs to the state** (east, north, up -83, +18, -101 mm with it, +23, +13, -112 without). The height error is there either way, the east error only with the state. It builds up in the first hour, while rows are left out and ambiguities start again at many epochs, and the two runs leave out and restart different ones. A second reader's own filter on the same rows gives east errors 50 mm apart for the two choices, and leaving out its first 20 minutes moves it by over 100 mm: at two hours this float solution is not settled at that level. That is an inference from those replays; they do not reproduce the height error.
- **Over hours 2 to 24 the mend is better in four of five pairs** (rms 37, 14, 9, 19 mm for 46, 15, 18, 80). CEBR-MADR is worse up to hour 12: 3D rms 96, 45 and 32 mm over hours 2 to 6, 6 to 12 and 12 to 24, for 46, 26 and 30 before and 89, 25 and 29 without the state. Its stations differ by 54 m in height, so the wet delay to be found is 4 mm, and the state starts at a sigma of 100 mm
  (`baseline.differential_tropo_init_std_m`). That setting is the next thing to look at. It is not part of the mend.
- The stated sigmas of the position at 2 hours are 1 to 7 mm where the errors are up to 132: the float baseline states far too much, with the state or without it.

## 6. 2026-12-27: the start sigma is not the cause of CEBR-MADR's error

Section 5 named `baseline.differential_tropo_init_std_m` as the next thing to look at. **It is not.** The five pairs again with the state started at 20 mm for 100 mm, nothing else changed (runs `runs_dzw/_rap_<PAIR>_S_q20`, forecast `FORECAST_sigma20.md`, reader `q20_read.py`):

| CEBR-MADR | east, north, up at 2 h (mm) | 3D rms, hours 2 to 6, 6 to 12, 12 to 24 (mm) |
|---|---|---|
| started at 100 mm | -83, +18, -101 | 96, 45, 32 |
| started at 20 mm | -83, +18, -102 | 96, 45, 32 |
| without the state | +23, +13, -112 | 89, 25, 29 |

The forecast had the east error within 40 mm of the run without the state. The other four pairs do not move either (STR1-TID1 by up to 4 mm at 2 hours). By then the phases alone decide the state, whatever it starts from.

**So the cause of the east error is open.** Two known faults act in that first hour, on the engines before and after this mend: a phase row weakened once stays weak to the end of the run (register row UB5), and a slip of any satellite makes every constellation choose its reference again (UB13). Both are mended on branches for a later round. This pair is run again on them.

## 7. 2026-12-27: the four baseline arms of the user gate, on round 51's engine

Section 3 declares that four arms of `scripts/uom_gate.py` move. All four are run now, on m1223r50h (before), on b306dd8 with this mend alone, and on round 51's engine m1227r51. Forecast `gates/baseline_dzwd_1222/FORECAST_uom4.md`, frozen before the runs; readers `read_uom4.py`, `uom4_dist.py`; read once. All are the shipped file on 2024 day 129: what moves, not an evaluation.

| arm | length | wet delay at the end, before, after (mm) | rover from the antenna reference point, before, after (3D, mm) |
|---|---|---|---|
| `u_baseline` | 10 min | -534, -41 | 1793, 381 |
| `u_baseline_if` | 10 min | +7, +80 | 549, 269 |
| `UA12` | 2 h | -636, -20 | 87, 111 |
| `UA13` | 2 h | -636, -20 | 87, 111 |

- **Declared as moving, and moving:** all four, in the ambiguity, baseline, residual and state traces; the other seven of eleven are equal.
- **No other piece of round 51 moves a baseline run:** the engine with this mend alone and the round's engine give the same 44 of 44 traces, and the gate's own comparison says identical.
- **Missed:** the wet delay of `u_baseline_if` was forecast to be larger before the mend than after. It is +7 mm before and +80 after, with sigmas of 42 and 26 mm: after ten minutes of ionosphere-free rows it is not settled in either run.
- **`UA13` is `UA12` to the byte,** before the mend and after it. It switches the integer search on (`ambiguity_resolution.mode` 1), and in two hours no fix is accepted. So the gate has no arm in which a baseline's integers are fixed. Why none is accepted is not looked into.

## 8. 2026-12-27: the two baseline files state 2 mm of phase noise

`config/baseline_single.json` and `config/baseline_multi.json` stated `filter.measurement_noise.phase_std_m` 0.001 m. The reference files, `ppp_internal.json` and `ppp_rtk_internal.json` state 0.002. On the five pairs of this card the phase residuals are 1.5 to 2.7 times as large as 1 mm would give, on both bands and at every stated size. The two files now state 0.002; nothing else changes. Seven more files in `config/` state 0.001 and are not judged here: `ppp_prod`, `ppp_rtk_prod`, `ppp_rtk_kinematic_multi`, `realtime_igs_ntrip`, `realtime_ppp_rtk`, `realtime_ppp_rtk_AR` and `sbf_replay_covl145`.

**Five pairs, 2026 day 145, 24 h, shipped form** (engine of round 51's base; forecasts `gates/softened_1227/FORECAST_day2mm.md` and `FORECAST_starts.md`, frozen before the runs; read once). Errors in mm.

| pair | 3D rms of hours 2 to 24, 1 mm, 2 mm | at 24 h | phase rows left out | ambiguity resets |
|---|---|---|---|---|
| SEYG-SEY2 | 37.0, 41.3 | 31.5, 27.2 | 233, 56 | 170, 139 |
| WAB2-ZIM3 | 14.1, 14.0 | 10.2, 8.6 | 174, 7 | 18, 13 |
| OUS2-DUND | 9.2, 9.2 | 6.1, 6.9 | 201, 23 | 20, 4 |
| STR1-TID1 | 19.5, 21.4 | 14.7, 17.6 | 263, 75 | 96, 49 |
| CEBR-MADR | 52.8, 37.4 | 28.8, 23.7 | 274, 60 | 105, 79 |

- **Twenty starts** of six hours (the five pairs from 00, 06, 12 and 18 h): the error of hours 2 to 6 is better by over 5 mm in five and worse in two; the median change is -0.6 mm.
- **Against it:** SEYG-SEY2 and STR1-TID1 are 4.3 and 1.9 mm worse over the day, and the two-hour arm below is 36 mm worse.
- **Not cured:** the east error of CEBR-MADR two hours after the start is -75 mm (-83 with 1 mm; section 6). The stated position sigma stays too small: 3 to 11 mm at two hours, where the errors are 8 to 81.

**Runs that move, all on the shipped fixture** (2024 day 129; what moves, not an evaluation; engine m1227r51; `uom2mm.py`): the rover from its antenna reference point, 3D, with 1 mm and 2 mm.

| run | length | 1 mm | 2 mm |
|---|---|---|---|
| `u_baseline` | 10 min | 381 | 368 |
| `u_baseline_if` | 10 min | 269 | 219 |
| `UA12`, `UA13` | 2 h | 111 | 147 |
| the shipped file, whole day | 24 h | 25 | 27 |

No network, PPP or PPP-RTK run reads the two files.
