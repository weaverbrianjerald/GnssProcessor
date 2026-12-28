# UWD: WUH2's low height is its wet delay (the reference user's zenith wet delay state, 2026 days 143 to 147)

**STATUS**

- **id:** UWD
- **topic:** user-ar
- **status:** open
- **summary:** The reference user (E26, GPS-only, engine m1204r9) stands 3 to 11 cm low at WUH2 on every day while
  the grading coordinate is sound (all 17 receivers equal the IGS daily mean; a static 24 h PPP run of the same model
  chain is within 4 mm Up of it). Minus 3.9 times the user's wet delay error against the static run's reproduces the
  user's Up by half hour (HARB agrees). The state is 15 to 40 mm wrong at a stated sd of 3.1 to 3.3 mm: on day 144 it
  converges to a wrong value in the first hour; on days 146 and 147 the truth falls 30 mm and the state, at
  `troposphere_q` 1e-9 m^2/s (1.9 mm per root hour), cannot follow. Rows at two literature values of
  the process noise (6 and 10 mm per root hour): WUH2 better on 5 of 5 days, but neither passes the pre-registered bar (section R).
  Section V (2026-12-05): the user's own residuals are an unreliable detector of a wrong wet delay (one of three wrong
  WUH2 days seen, a false 3 se at HARB; no ranking over the 85 starts); no in-run test is ordered. Section W
  pre-registers the network's station wet delays as outside information on the Oregon network. Continued in card
  [UWD2](UWD2-OREGON-NETWORK-WET-DELAY.md) (2026-12-05): the truth of record, the record leave-one-out reading and the
  first user starts on the Oregon bed. 2026-12-07: the walk at 3e-9 m^2/s in the GPS + Galileo reference files.
- **dates in the text:** 2026-12-04 (items A, A2, A3), 2026-12-05 (A3b, A3c, rows section R; section V, the visibility reading; section W, pre-registration; continued in card UWD2), 2026-12-07 (the walk at 3e-9)
- **knobs / posture:** no new key. Rows change only `filter.process_noise.troposphere_q` on copies of `agu3_r9`. Since
  2026-12-07 that key is 3e-9 in the GPS + Galileo reference files and 1e-9 in the GPS-only ones.
- **code:** none.
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_agu3_r9_*`, `_rap_a3{i,t,e}_*`, `_rap_a3c3_*`,
  `_rap_a3s_*`, `_rap_a3g_*`, `_rap_r9t6_*`, `_rap_r9t10_*`; readers in `D:/GnssProcessorSupport/runs_gps/_user/dfg/`
  (`wuh2_*.py`, `a3b_*.py`, `a3c_*.py`, `zwdq_read.py`, each with its `_out.txt`); makers in
  `D:/GnssProcessorSupport/gates/ups/`.
- **source:** the managing session (`local_b007c645`), item A of 2026-12-04 22:39 and its follow-ups A2, A3, A3b,
  A3c; rows ordered 2026-12-05 00:52. Side cards from the same reading: [USL](USL-USER-SINGLE-BAND-L1-SLIP.md),
  [UTQ](UTQ-UTQI-NARROW-LANE-REFUSALS.md).

**Outcome.** The reference user's low height at WUH2 (3 to 11 cm, every day) is its zenith wet delay state, 15 to 40 mm
wrong at a stated 3 mm: a wrong first-hour convergence (day 144) and a random walk too stiff to follow a 30 mm fall (days 146,
147). The grading coordinate and the model chain are sound. GPS-only, freer walks (6 and 10 mm per root hour) help WUH2 and fail
the bar at CEDU and SCRZ; the user's own residuals cannot find the wrong state (section V). In the GPS + Galileo reference files
the walk is 3e-9 (3.3 mm per root hour) since 2026-12-07: starts whose wet delay moves gain, the others hardly change. Open; a
dense network's wet delay for the user is card UWD2.

## Withdrawn steps (kept as the record of the diagnosis)

- **The grading coordinate** (section A.3 below): the 34 mm Up difference against ITRF2020 propagated to 2026 was a
  propagation artifact. In follow-up A2 every one of the 17 grading coordinates equals the IGS daily mean, and the
  static 24 h run stands within 4 mm Up of it (A3c (a)). Withdrawn as a cause.
- **The antenna and code** (sections A.2, A.6 to A.6c, follow-up A3): the antenna calibration matches exactly and
  carries phase corrections only, and the field code shows elevation-dependent trends. Deweighting code tenfold
  (`code_std_m` 3.0, row a3c3) moves WUH2's Up by -3 to +3 cm in both directions and removes every hold, so the code
  does not carry the standing offset. Withdrawn as a cause.
- **The refloat lead** (A3b): the receiver drops L2W on low satellites and the partner refloat restarts them 12 to 26
  times a start; a 20 degree mask (row E) removes the refloats and leaves the offset (worse on days 145 and 146).
  Withdrawn as a cause.

## Additions of the managing session (2026-12-05 00:52, on A3c)

- Day 144: the static wet delay is flat (+3 mm over 03:00 to 06:00), while the user's state stands 4 cm high at
  minute 60 (0.442 against about 0.40) and then creeps down: a convergence to a wrong value in the first hour.
- Days 146 and 147: the truth falls 30 mm and the state cannot follow (on day 147 it moves +16 mm).
- The stated sd at the end is 3.1 to 3.3 mm against an error of 15 to 40 mm: over-confident by a factor of 5 to 10.

<!-- body: the side-session notes of items A to A3c, as written, follow -->

## R. Rows at two literature values of the wet delay's process noise (2026-12-05)

**Order.** The managing session, 2026-12-05 00:52: on all 85 E26 starts, engine m1204r9 (sha256[:16]
6dddb87753a947ab), each row a copy of `agu3_r9` with only `filter.process_noise.troposphere_q` changed (arm diff:
that key and the run's product output path), to literature values and not to values tuned here: `r9t6` at 1e-8
m^2/s (6 mm per root hour) and `r9t10` at 2.8e-8 m^2/s (10 mm per root hour); `agu3_r9` carries 1e-9 (1.9 mm per root
hour). Three batch tickets at priority 6 (`gates/ups/zwdq/`), 170 of 170 exit 0.

**Sources of the two values.** 6 mm per root hour is the order of the default random walk of the zenith wet delay
in RTKLIB (1e-4 m per root second, 6 mm per root hour), from memory: RTKLIB is not on disk, so the value is not
verified against its source here. No on-disk source gives 10 mm per root hour (the managing session's value). The
two on-disk references are looser: cssrlib `pppssr.py:111` (`sig_qztd = 0.05/sqrt(3600)`, 50 mm per root hour) and
gnss++ `ppp.hpp:40` (`process_noise_troposphere = 1e-6` m^2/s, 60 mm per root hour). The sources were stated with
the reading, not before the batch as ordered.

**Pre-registered bar (the managing session).** A value goes to the author only if WUH2's Up improves on at least
four of five days, no site's settled value worsens by more than 0.5 cm in the median of its days, and no
wrong-looking hold is added.

**Pooled row** (85 starts; minutes to 10 and 5 cm, settled = median 3D over minutes 60 to 180, hold share after
minute 60; wrong-looking holds = runs of more than 10 held epochs at 3D over 0.20 m; spikes = epochs after minute 60
at 3D over 0.20 m):

| row | t10 min | t5 min | settled cm | held after 60 % | wrong-looking holds | spike epochs |
|---|---|---|---|---|---|---|
| agu3_r9 | 41.5 | 57.2 | 2.48 | 97.5 | 1 | 157 |
| r9t6 | 41.5 | 60.0 | 2.70 | 97.5 | 1 | 115 |
| r9t10 | 41.5 | 59.0 | 2.82 | 97.5 | 1 | 112 |

**WUH2 Up, mean over minutes 120 to 180 (m), days 143 to 147:** agu3_r9 -0.041 -0.106 -0.026 -0.072 -0.094; r9t6
-0.033 -0.088 -0.010 -0.052 -0.094; r9t10 -0.033 -0.077 -0.006 -0.040 -0.094. Better on 5 of 5 days in both rows
(day 147 within 1 mm). WUH2's settled 3D moves little (day 144 11.95 to 10.60 and 9.98 cm, other days within 0.6 cm).

**Who pays (median over days of the settled change, cm).** r9t6: cedu +0.87, bake +0.38, wtzz +0.33, utqi +0.31,
scrz +0.26, dav1 +0.20, the rest within -0.18 to +0.11. r9t10: scrz +1.91, cedu +1.67, pohn +1.15, utqi +0.61, bake
+0.53, wtzz +0.44, dav1 +0.42, quin -0.45, ascg -0.32. CEDU per day (agu3_r9 / r9t6 / r9t10): 1.39/2.70/3.44,
1.86/1.48/1.80, 1.69/1.86/2.14, 2.61/4.13/4.76, 2.14/3.00/3.81 (`zwdq_cedu_out.txt`). A looser wet delay lets the
height and the wet delay trade in a kinematic user (position random walk 100 m^2/s); where the wet delay was already
right, the trade is a cost.

**State against the static truth** (user ZWD minus the static GPT3 run `_rap_a3g_`, mean over 05:00 to 06:00, mm;
stated sd at 06:00): 144 wuh2 +24.4 (3.1) / +16.3 (4.9) / +11.2 (6.4); 146 wuh2 +18.6 (3.1) / +10.9 (5.1) / +7.1
(6.7); 147 wuh2 +19.0 (3.0) / +18.4 (5.1) / +18.0 (7.0); 146 harb -3.6 (2.0) / -5.9 (3.9) / -7.1 (4.9). The error
falls by a third to a half on days 144 and 146 and not on day 147; the stated sd rises 1.6 to 2.3 times, so the
ratio of error to sd at WUH2 falls from 6 to 8 to 1.1 to 3.6. At HARB the error grows slightly with the looser state.

**Verdict under the bar.** Neither value passes: WUH2 improves on 5 of 5 days and no wrong-looking hold is added
(1 in every row), but CEDU worsens by 0.87 cm (r9t6) and SCRZ by 1.91 cm (r9t10) in the median of their days, and
the pooled settled value worsens by 0.22 and 0.34 cm. Not brought to the author. The process noise is a partial dose
for WUH2's wet delay (day 147 untouched, day 144's first-hour error only reduced) and a cost elsewhere; the wrong
convergence of the first hour (day 144) and the over-confident sd are not addressed by a global random walk.
Readers: `runs_gps/_user/dfg/zwdq_read.py`, `zwdq_cedu.py` (each with `_out.txt`).

## Item A: why WUH2 stands low (2026-12-04, late evening; from disk only, no run)

Tools and outputs: `D:/GnssProcessorSupport/runs_gps/_user/dfg/wuh2_*.py` and `wuh2_*_out.txt`.

## A.1 Standing E, N, U over minutes 120 to 180 (reference agu3_r5j; float agu3_re26c0f, 0 held in all 85; rsu_on, 0 held)

### agu3_r5j: by site (median over days; days with |U| > 3 sdU)

| site | days | E | N | U | sdU | days |U|>3sdU | U range |
|---|---|---|---|---|---|---|---|
| wuh2 | 5 | -0.002 | +0.020 | -0.088 | 0.030 | 1 | -0.104 to -0.034 |
| chti | 5 | +0.000 | -0.002 | -0.018 | 0.020 | 0 | -0.026 to +0.005 |
| utqi | 5 | +0.039 | -0.004 | -0.014 | 0.022 | 0 | -0.023 to -0.006 |
| bake | 5 | -0.004 | -0.001 | -0.011 | 0.022 | 0 | -0.026 to +0.015 |
| cedu | 5 | -0.001 | +0.002 | -0.008 | 0.025 | 0 | -0.022 to +0.015 |
| ascg | 5 | +0.001 | +0.008 | -0.008 | 0.024 | 0 | -0.027 to +0.054 |
| scrz | 5 | +0.011 | -0.003 | -0.007 | 0.020 | 0 | -0.051 to +0.001 |
| kokb | 5 | -0.001 | -0.001 | -0.006 | 0.020 | 2 | -0.073 to +0.038 |
| badg | 5 | +0.001 | -0.002 | -0.003 | 0.018 | 0 | -0.016 to +0.010 |
| arht | 5 | +0.001 | -0.002 | -0.000 | 0.021 | 0 | -0.011 to +0.011 |
| harb | 5 | -0.003 | +0.006 | +0.009 | 0.020 | 0 | -0.005 to +0.014 |
| stpm | 5 | +0.017 | -0.004 | +0.010 | 0.018 | 0 | -0.006 to +0.052 |
| dav1 | 5 | +0.000 | +0.005 | +0.014 | 0.027 | 0 | +0.003 to +0.033 |
| quin | 5 | -0.001 | -0.004 | +0.015 | 0.021 | 0 | +0.013 to +0.061 |
| cibg | 5 | +0.001 | +0.010 | +0.018 | 0.019 | 0 | -0.010 to +0.022 |
| wtzz | 5 | -0.001 | +0.002 | +0.018 | 0.021 | 0 | -0.019 to +0.034 |
| pohn | 5 | +0.002 | +0.001 | +0.019 | 0.018 | 2 | -0.053 to +0.081 |
--
### agu3_re26c0f: by site (median over days; days with |U| > 3 sdU)

| site | days | E | N | U | sdU | days |U|>3sdU | U range |
|---|---|---|---|---|---|---|---|
| wuh2 | 5 | +0.009 | +0.016 | -0.097 | 0.048 | 1 | -0.446 to +0.049 |
| chti | 5 | +0.011 | -0.001 | -0.028 | 0.020 | 0 | -0.040 to +0.001 |
| bake | 5 | +0.007 | +0.000 | -0.022 | 0.021 | 0 | -0.035 to +0.007 |
| kokb | 5 | +0.001 | +0.001 | -0.011 | 0.020 | 3 | -0.086 to +0.086 |
| stpm | 5 | +0.029 | -0.002 | -0.008 | 0.021 | 0 | -0.033 to +0.056 |
| badg | 5 | +0.011 | -0.001 | -0.004 | 0.019 | 0 | -0.044 to +0.010 |
| arht | 5 | +0.004 | -0.004 | -0.004 | 0.024 | 0 | -0.019 to +0.005 |
| scrz | 5 | -0.017 | +0.071 | +0.001 | 0.031 | 2 | -0.391 to +0.018 |
| wtzz | 5 | +0.001 | +0.001 | +0.005 | 0.023 | 0 | -0.041 to +0.030 |
| utqi | 5 | +0.037 | -0.013 | +0.006 | 0.027 | 1 | -0.010 to +0.086 |
| cedu | 5 | +0.005 | +0.002 | +0.006 | 0.025 | 0 | -0.016 to +0.029 |
| ascg | 5 | +0.008 | +0.005 | +0.010 | 0.034 | 0 | -0.011 to +0.051 |
| quin | 5 | -0.001 | -0.004 | +0.011 | 0.021 | 0 | -0.003 to +0.051 |
| harb | 5 | -0.004 | +0.007 | +0.014 | 0.020 | 0 | -0.014 to +0.018 |
| cibg | 5 | +0.001 | +0.011 | +0.014 | 0.019 | 0 | -0.015 to +0.021 |
| pohn | 5 | -0.006 | +0.000 | +0.018 | 0.019 | 2 | -0.074 to +0.079 |
| dav1 | 5 | +0.015 | +0.005 | +0.029 | 0.027 | 0 | +0.001 to +0.043 |
--
### rsu_on: by site (median over days; days with |U| > 3 sdU)

| site | days | E | N | U | sdU | days |U|>3sdU | U range |
|---|---|---|---|---|---|---|---|
| wuh2 | 5 | -0.005 | +0.021 | -0.104 | 0.032 | 1 | -0.126 to -0.033 |
| chti | 5 | +0.010 | -0.002 | -0.026 | 0.020 | 0 | -0.042 to +0.003 |
| scrz | 5 | +0.014 | -0.003 | -0.020 | 0.020 | 1 | -0.069 to +0.009 |
| utqi | 5 | +0.042 | -0.008 | -0.016 | 0.023 | 0 | -0.027 to -0.003 |
| kokb | 5 | +0.004 | +0.002 | -0.012 | 0.020 | 2 | -0.076 to +0.043 |
| bake | 5 | +0.003 | -0.009 | -0.006 | 0.023 | 0 | -0.019 to +0.013 |
| stpm | 5 | +0.029 | -0.002 | -0.004 | 0.019 | 0 | -0.032 to +0.045 |
| cedu | 5 | +0.007 | +0.003 | -0.002 | 0.025 | 0 | -0.021 to +0.028 |
| badg | 5 | +0.004 | -0.000 | -0.001 | 0.018 | 0 | -0.033 to +0.011 |
| arht | 5 | +0.005 | -0.002 | +0.000 | 0.023 | 0 | -0.014 to +0.005 |
| ascg | 5 | +0.017 | +0.009 | +0.004 | 0.026 | 0 | -0.027 to +0.052 |
| wtzz | 5 | +0.000 | +0.000 | +0.008 | 0.023 | 0 | -0.029 to +0.034 |
| harb | 5 | -0.002 | +0.007 | +0.013 | 0.020 | 0 | -0.001 to +0.016 |
| pohn | 5 | -0.005 | +0.001 | +0.017 | 0.019 | 1 | -0.044 to +0.081 |
| cibg | 5 | -0.000 | +0.012 | +0.019 | 0.019 | 0 | -0.013 to +0.024 |
| quin | 5 | -0.000 | -0.005 | +0.023 | 0.021 | 0 | +0.005 to +0.052 |
| dav1 | 5 | -0.002 | +0.004 | +0.026 | 0.028 | 0 | -0.009 to +0.034 |

## A.3 The grading coordinate against independent values (propagated with ITRF2020 soln 6 velocity to 2026.393)
```
run epoch 2026.393
truth minus [IGS weekly SINEX 2024 wk 2313 (site_list_sinex.json), at 2024.351] propagated: E -0.0022 N +0.0066 U +0.0341
truth minus [ITRF2020 SSC soln 6 (2013:311 to 2021:001), at 2015.0] propagated: E -0.0023 N +0.0067 U +0.0341
truth minus [site_list.json (2024, RINEX approx?), at 2024.351] propagated: E -0.0031 N +0.0081 U +0.0353
velocity E +33.2 N -11.6 U -0.7 mm/yr
```

## A.5 Wet delay against Up

| start (agu3_r5j) | ZWD m at 5 / 60 / 120 / 180 min | sd at 180 | Up med 120-180 | corr(Up, ZWD) 60-180 | dUp/dZWD |
|---|---|---|---|---|---|
| 143_wuh2 | 0.337 / 0.361 / 0.369 / 0.366 | 0.0033 | -0.046 | -0.20 | -1.54 |
| 144_wuh2 | 0.484 / 0.443 / 0.421 / 0.416 | 0.0031 | -0.104 | -0.72 | -3.65 |
| 145_wuh2 | 0.458 / 0.392 / 0.403 / 0.387 | 0.0029 | -0.034 | +0.14 | +0.99 |
| 146_wuh2 | 0.363 / 0.384 / 0.404 / 0.368 | 0.0031 | -0.088 | -0.40 | -2.21 |
| 147_wuh2 | 0.560 / 0.381 / 0.404 / 0.398 | 0.0030 | -0.088 | -0.61 | -5.24 |
| 143_harb | 0.160 / 0.094 / 0.095 / 0.090 | 0.0021 | -0.005 | -0.88 | -5.53 |
| 144_harb | 0.024 / 0.098 / 0.097 / 0.095 | 0.0021 | +0.003 | -0.53 | -3.51 |
| 145_harb | 0.088 / 0.072 / 0.072 / 0.073 | 0.0020 | +0.012 | -0.74 | -6.17 |
| 146_harb | 0.103 / 0.083 / 0.076 / 0.075 | 0.0020 | +0.014 | -0.83 | -5.06 |
| 147_harb | 0.022 / 0.074 / 0.070 / 0.072 | 0.0020 | +0.009 | -0.62 | -7.33 |
| 143_cibg | 0.425 / 0.385 / 0.380 / 0.380 | 0.0020 | -0.010 | -0.14 | -0.82 |
| 144_cibg | 0.363 / 0.360 / 0.350 / 0.373 | 0.0019 | -0.007 | +0.19 | +1.12 |
| 145_cibg | 0.349 / 0.333 / 0.349 / 0.350 | 0.0019 | +0.018 | -0.88 | -3.26 |
| 146_cibg | 0.233 / 0.296 / 0.284 / 0.293 | 0.0019 | +0.019 | -0.82 | -6.21 |
| 147_cibg | 0.040 / 0.210 / 0.209 / 0.224 | 0.0020 | +0.022 | -0.40 | -1.58 |
| 143_chti | 0.254 / 0.101 / 0.101 / 0.111 | 0.0017 | +0.005 | +0.04 | +0.22 |
| 144_chti | 0.180 / 0.100 / 0.100 / 0.098 | 0.0018 | -0.002 | +0.13 | +1.21 |
| 145_chti | -0.075 / 0.121 / 0.121 / 0.121 | 0.0019 | -0.025 | +0.36 | +5.85 |
| 146_chti | 0.031 / 0.086 / 0.078 / 0.076 | 0.0019 | -0.026 | -0.63 | -2.54 |
| 147_chti | 0.051 / 0.074 / 0.067 / 0.063 | 0.0019 | -0.018 | +0.48 | +1.31 |
| start (rsu_on) | ZWD m at 5 / 60 / 120 / 180 min | sd at 180 | Up med 120-180 | corr(Up, ZWD) 60-180 | dUp/dZWD |
|---|---|---|---|---|---|
| 143_wuh2 | 0.308 / 0.360 / 0.366 / 0.365 | 0.0034 | -0.033 | +0.02 | +0.18 |
| 144_wuh2 | 0.485 / 0.441 / 0.426 / 0.414 | 0.0032 | -0.126 | -0.52 | -2.84 |
| 145_wuh2 | 0.467 / 0.392 / 0.399 / 0.389 | 0.0031 | -0.045 | +0.21 | +2.21 |
| 146_wuh2 | 0.358 / 0.385 / 0.412 / 0.368 | 0.0032 | -0.104 | -0.50 | -2.41 |
| 147_wuh2 | 0.581 / 0.387 / 0.404 / 0.396 | 0.0033 | -0.105 | -0.51 | -3.86 |

## Plain PPP (agu3_pppGps0: GPS, IF C1W/C2W, precise products, no network product) against the grading ARP

| start | PPP minus truth ARP: E | N | U | PPP sdU | reference user U (agu3_r5j) |
|---|---|---|---|---|---|
| 143_wuh2 | +0.020 | +0.012 | +0.018 | 0.024 | -0.046 |
| 144_wuh2 | -0.018 | +0.022 | -0.019 | 0.030 | -0.104 |
| 145_wuh2 | -0.005 | +0.009 | -0.034 | 0.030 | -0.034 |
| 146_wuh2 | -0.004 | +0.042 | -0.130 | 0.031 | -0.088 |
| 147_wuh2 | -0.018 | +0.026 | -0.115 | 0.033 | -0.088 |
| 143_harb | -0.001 | -0.000 | +0.003 | 0.021 | -0.005 |
| 144_harb | +0.001 | -0.001 | +0.011 | 0.020 | +0.003 |
| 145_harb | -0.015 | -0.007 | +0.017 | 0.020 | +0.012 |
| 146_harb | -0.008 | -0.005 | +0.020 | 0.019 | +0.014 |
| 147_harb | -0.017 | -0.004 | +0.008 | 0.019 | +0.009 |
| 143_cibg | +0.000 | +0.016 | -0.005 | 0.020 | -0.010 |
| 144_cibg | +0.024 | -0.033 | -0.044 | 0.020 | -0.007 |
| 145_cibg | +0.018 | +0.012 | +0.020 | 0.019 | +0.018 |
| 146_cibg | -0.029 | +0.004 | +0.012 | 0.019 | +0.019 |
| 147_cibg | +0.008 | +0.023 | +0.026 | 0.018 | +0.022 |
| 143_chti | +0.010 | +0.001 | +0.001 | 0.020 | +0.005 |
| 144_chti | +0.012 | +0.004 | -0.009 | 0.020 | -0.002 |
| 145_chti | +0.007 | -0.003 | -0.033 | 0.020 | -0.025 |
| 146_chti | +0.019 | -0.002 | -0.038 | 0.020 | -0.026 |
| 147_chti | +0.013 | -0.004 | -0.037 | 0.020 | -0.018 |
| 143_kokb | -0.001 | +0.000 | -0.049 | 0.021 | -0.062 |
| 144_kokb | +0.003 | +0.007 | -0.011 | 0.021 | -0.006 |
| 145_kokb | -0.006 | +0.008 | +0.034 | 0.020 | +0.025 |
| 146_kokb | +0.003 | +0.006 | +0.044 | 0.021 | +0.038 |
| 147_kokb | -0.023 | -0.003 | -0.074 | 0.021 | -0.073 |

## A.6 Post-fit SD residuals by elevation (reference user, minutes 60 to 180; code columns in cm despite the header)

### phase (sd_res_phase_m), mean / RMS, mm (n)

| site | sig | 10-20 deg | 20-30 deg | 30-45 deg | 45-60 deg | 60-90 deg |
|---|---|---|---|---|---|---|
| wuh2 | L1C | -0.0 / 4.9 (1752) | -0.2 / 3.9 (2556) | +0.2 / 2.2 (3029) | +0.2 / 2.3 (2169) | -1.0 / 3.2 (341) |
| wuh2 | L2W | -0.1 / 4.1 (1378) | +0.1 / 2.2 (2094) | -0.1 / 1.4 (2858) | -0.1 / 1.4 (2169) | +0.3 / 1.3 (341) |
| harb | L1C | -0.1 / 2.2 (2795) | +0.0 / 1.1 (2625) | +0.1 / 0.9 (2798) | +0.2 / 0.9 (911) | -0.0 / 0.6 (880) |
| harb | L2W | +0.1 / 1.4 (2793) | -0.0 / 0.7 (2625) | -0.1 / 0.6 (2798) | -0.1 / 0.5 (911) | +0.0 / 0.4 (880) |
| cibg | L1C | -0.0 / 6.2 (4477) | +0.5 / 3.9 (2328) | -0.4 / 2.7 (4639) | -0.2 / 2.6 (1773) | -0.6 / 2.2 (199) |
| cibg | L2W | +0.0 / 3.8 (4477) | -0.3 / 2.4 (2328) | +0.3 / 1.6 (4639) | +0.1 / 1.6 (1773) | +0.4 / 1.3 (199) |
| chti | L1C | +0.2 / 3.6 (2039) | +0.3 / 1.9 (1214) | -0.0 / 1.4 (3091) | +0.1 / 1.4 (2157) | -0.0 / 1.1 (1489) |
| chti | L2W | -0.1 / 2.2 (2039) | -0.2 / 1.2 (1214) | +0.0 / 0.9 (3091) | -0.0 / 0.8 (2157) | +0.0 / 0.6 (1489) |

### code (sd_res_code_m), mean / RMS, mm (code in cm: n)

| site | sig | 10-20 deg | 20-30 deg | 30-45 deg | 45-60 deg | 60-90 deg |
|---|---|---|---|---|---|---|
| wuh2 | C1C | -30.4 / 94.7 (1754) | -9.8 / 71.4 (2543) | +0.6 / 62.7 (3029) | +13.9 / 48.9 (2169) | +34.4 / 52.1 (341) |
| wuh2 | C2W | +24.0 / 113.8 (1387) | +6.4 / 73.3 (2094) | -1.1 / 51.2 (2858) | -14.5 / 36.6 (2169) | -19.1 / 39.3 (341) |
| harb | C1C | +5.3 / 36.0 (2795) | +3.2 / 26.1 (2625) | +4.0 / 20.2 (2798) | -0.9 / 16.5 (911) | -8.5 / 16.1 (880) |
| harb | C2W | +2.6 / 37.8 (2793) | +0.2 / 35.4 (2625) | -2.1 / 24.8 (2798) | +12.6 / 24.9 (911) | +13.8 / 20.7 (880) |
| cibg | C1C | +8.0 / 40.4 (4477) | -9.8 / 39.7 (2328) | -15.1 / 37.3 (4639) | -15.1 / 37.2 (1773) | +29.7 / 45.4 (199) |
| cibg | C2W | -5.8 / 44.1 (4477) | -3.0 / 41.3 (2328) | +1.0 / 39.1 (4639) | +9.1 / 38.0 (1773) | +7.2 / 30.7 (199) |
| chti | C1C | +3.9 / 49.8 (2039) | -10.5 / 35.0 (1214) | -5.2 / 28.8 (3091) | -9.8 / 28.1 (2157) | -2.9 / 27.1 (1489) |
| chti | C2W | -8.0 / 32.8 (2039) | -7.2 / 22.0 (1214) | +7.9 / 25.7 (3091) | +9.5 / 21.3 (2157) | +7.4 / 17.3 (1489) |

## A.6b Raw RINEX: geometry-free code minus geometry-free phase (ionosphere-free), arc mean removed, cm

| site | 10-20 deg | 20-30 deg | 30-45 deg | 45-60 deg | 60-90 deg | arcs |
|---|---|---|---|---|---|---|
| wuh2 | +26.4 (385) | +9.1 (2277) | +0.1 (3985) | -1.9 (3961) | -14.0 (1705) | 46 |
| harb | -4.8 (2597) | -0.0 (3237) | +0.7 (4059) | +0.4 (2355) | +3.5 (2466) | 57 |
| cibg | -11.5 (2525) | -6.2 (3156) | +1.7 (6004) | +7.7 (3173) | +7.9 (1824) | 54 |
| chti | -11.4 (2048) | -5.2 (2438) | +2.8 (4183) | +5.6 (3452) | +1.7 (3131) | 54 |
| kokb | -2.4 (2065) | -4.1 (2837) | -0.5 (3325) | +1.8 (2879) | +8.2 (1606) | 49 |

## A.6c Raw RINEX: same-frequency code differences, arc mean removed, cm

| site | pair | 10-20 deg | 20-30 deg | 30-45 deg | 45-60 deg | 60-90 deg |
|---|---|---|---|---|---|---|
| wuh2 | C1W-C1C | +7.5 | +0.6 | +0.0 | -1.0 | -0.3 |
| wuh2 | C2X-C2W | +5.2 | +1.3 | -0.1 | -0.3 | -1.6 |
| wuh2 | C1X-C1C | -5.4 | -0.9 | +1.3 | -0.0 | +0.8 |
| harb | C1W-C1C | +0.1 | -0.3 | +0.0 | +0.1 | +0.1 |
| cibg | C2X-C2W | +1.0 | +2.2 | +0.6 | -2.9 | -3.2 |
| cibg | C1X-C1C | -9.6 | +1.4 | +4.4 | +1.8 | -2.1 |
| chti | C2X-C2W | +3.8 | +1.3 | -0.4 | -1.1 | -1.3 |
| kokb | C1W-C1C | -1.3 | +0.3 | +0.6 | -0.1 | +0.3 |

## Distance to the network and ionosphere row weights

| site | nearest network station km | iono row sd m (median) | share of L1C rows with an iono sd | Up med m |
|---|---|---|---|---|
| pohn | 1450 | 0.026 | 0.90 | +0.019 |
| dav1 | 1398 | 0.024 | 0.90 | +0.014 |
| cedu | 1362 | 0.014 | 0.89 | -0.008 |
| ascg | 1293 | 0.019 | 0.88 | -0.008 |
| cibg | 1265 | 0.016 | 0.92 | +0.018 |
| harb | 1137 | 0.007 | 0.89 | +0.009 |
| chti | 1098 | 0.008 | 0.89 | -0.018 |
| scrz | 1008 | 0.025 | 0.87 | -0.007 |
| wuh2 | 904 | 0.016 | 0.89 | -0.088 |
| utqi | 800 | 0.038 | 0.90 | -0.014 |
| quin | 686 | 0.016 | 0.88 | +0.015 |
| bake | 627 | 0.017 | 0.90 | -0.011 |
| badg | 555 | 0.010 | 0.89 | -0.003 |
| stpm | 280 | 0.016 | 0.88 | +0.010 |
| arht | 3 | 0.007 | 0.91 | -0.000 |
| wtzz | 0 | 0.016 | 0.89 | +0.018 |
| kokb | 0 | 0.007 | 0.88 | -0.006 |

## A.2 Metadata as the run used it
- RINEX 2026-144 header: receiver JAVAD TR_2S 4.6.01-251111; antenna JAVRINGANT_G5T, radome NONE, serial 3354C;
  ANTENNA: DELTA H/E/N 0.1206 / 0 / 0. In the 2024 SINEX (week 2313) and the 2024 RINEX the receiver is JAVAD TRE_3
  (since 24:107); antenna 3354C since 18:306; eccentricity 0.1206 UNE since 11:159. The receiver change after 2024 is
  in neither the 2024 SINEX nor ITRF2020 (soln 6 ends 21:001).
- Calibration: `igs20.atx` holds `JAVRINGANT_G5T  NONE` exactly (ROBOT, Geo++, 2019; G01 PCO up 48.07 mm, G02 55.34 mm,
  G05 61.57 mm; phase PCV only). Exact match by the matching code; the antenna log is off in the arms, so the
  applied entry cannot be confirmed from a log line.
- Eccentricity: the truth and the seed are both reduced marker to ARP along the local up (main_log and rt_engine
  lines); every census site carries its own H (HARB 3.052 m, STPM 3.043 m) without an offset, so the reduction path is
  sound.
- L2 code: the user uses C2W with L2W (the sat trace's code_sig); the receiver also tracks C2X and C1W.

## A.4 Tides and loading
- Solid tide and pole tide on. Ocean loading: "none, zero displacement" for WUH200CHN (no entry in `igs20_SIF.json`;
  ARHT, CIBG and UTQI also none, without offset). Inland site; ocean loading is periodic (semi-diurnal, cm level at
  most), so it cannot make a standing one-sided Up over an hour. Atmospheric loading off (mm).

## A.3 source of the grading coordinate
- `network.closed_loop.station.position_ecef` [-2267750.3372, 5009154.4863, 3221294.3487] (marker) is set by --set
  in the arm chain `_rap_agu3_ridx_144_wuh2` (rapid.json), the same value on all five days; the file it was taken
  from is not recorded in the chain and was not found on C: scripts/config or the gates folders. It stands
  E -0.002, N +0.007, U +0.034 m from both the IGS weekly SINEX of 2024 (week 2313) and ITRF2020 soln 6, each
  propagated to 2026 day 144 with the ITRF2020 velocity (the two agree to 1 mm). The RINEX APPROX POSITION equals the
  ITRF2020 soln 6 coordinate at 2015.0.

## Tool defect found on the way
- `ugr2_c2w_count.py` (UGR2 item 2 count, earlier tonight) formed d = (C2W - C1C) + (lambda1 L1C - lambda2 L2W), which
  doubles the ionosphere instead of cancelling it (both terms equal I2 - I1). Its window median over +-5 min removes
  most of the slow ionosphere; re-run with the sign corrected: `ugr2_c2w_count_fixsign_out.txt`.
- Re-run result: rows over 5 m 33 of 253,724 before, 31 after (WUH2 4 to 1, BADG 0 to 1, the rest equal); the
  excluded-row column (201) is unchanged (it does not use d). The S2W reading of the count stands.

## Follow-up A2 (23:3x): grading coordinates of the 17 receivers

| receiver | grading = test_coords_2026 (mm) | minus IGS daily mean E/N/U | daily Up spread (min..max) | minus weekly 2420 E/N/U | minus ITRF2020 propagated E/N/U |
|---|---|---|---|---|---|
| ARHT00ATA | 0.0 | +0.0 / -0.0 / +0.0 | -4.6 .. +3.1 | -0.5 / -0.0 / +1.2 | -1.8 / +1.7 / +0.8 |
| ASCG00SHN | 0.0 | +0.0 / +0.0 / -0.0 | -3.5 .. +2.7 | +0.3 / +1.0 / +1.0 | -19.5 / -6.8 / -5.5 |
| BADG00RUS | 0.0 | +0.0 / +0.0 / -0.0 | -1.2 .. +2.0 | -0.1 / +0.5 / -1.5 | -0.5 / +5.5 / -3.9 |
| BAKE00CAN | 0.0 | -0.0 / -0.0 / +0.0 | -2.3 .. +3.6 | +0.1 / +0.4 / +0.9 | +0.6 / +3.2 / -2.8 |
| CEDU00AUS | 0.0 | -0.0 / -0.0 / +0.0 | -6.7 .. +4.9 | +0.0 / +0.0 / -3.9 | -1.6 / +0.3 / -8.3 |
| CHTI00NZL | 0.0 | -0.0 / -0.0 / +0.1 | -3.1 .. +2.6 | +0.2 / -0.2 / +0.5 | -3.1 / +2.1 / +1.9 |
| CIBG00IDN | 0.0 | +0.0 / -0.0 / +0.0 | -6.3 .. +7.4 | +0.1 / +1.5 / -0.9 | +0.4 / -0.5 / -11.3 |
| DAV100ATA | 0.0 | +0.0 / -0.0 / +0.0 | -2.1 .. +1.7 | -0.1 / +0.3 / -1.3 | +0.2 / -0.8 / -1.9 |
| HARB00ZAF | 0.0 | +0.0 / +0.0 / -0.0 | -3.6 .. +2.1 | -0.1 / +0.2 / +0.3 | -2.7 / +2.1 / -13.7 |
| KOKB00USA | 0.0 | -0.0 / +0.0 / -0.0 | -1.9 .. +1.8 | +1.0 / +0.7 / -1.1 | +0.8 / +3.5 / -2.1 |
| POHN00FSM | 0.0 | +0.0 / +0.0 / +0.0 | -4.7 .. +3.2 | +0.3 / +0.1 / +1.8 | +5.0 / -1.3 / +2.0 |
| QUIN00USA | 0.0 | +0.0 / +0.1 / -0.0 | -2.7 .. +2.5 | +0.0 / -0.2 / +2.3 | -5.7 / -0.4 / -10.3 |
| SCRZ00BOL | 0.0 | -0.0 / -0.0 / -0.0 | -2.1 .. +2.5 | +0.2 / -0.0 / -0.8 | -1.3 / -0.7 / -0.6 |
| STPM00SPM | 0.0 | -0.0 / +0.0 / -0.0 | -2.8 .. +3.4 | +0.5 / +0.2 / -0.1 | -0.1 / +0.4 / +2.1 |
| UTQI00USA | 0.0 | +0.0 / -0.0 / -0.0 | -1.8 .. +0.7 | -0.0 / +0.8 / +2.2 | -15.1 / -2.6 / +8.6 |
| WTZZ00DEU | 0.0 | +0.0 / -0.0 / -0.0 | -3.9 .. +4.4 | +0.0 / +0.2 / -0.6 | -0.5 / +0.8 / +2.6 |
| WUH200CHN | 0.0 | -0.0 / -0.0 / -0.0 | -8.3 .. +7.8 | +0.1 / +0.1 / +4.3 | -2.3 / +6.6 / +34.1 |

## Follow-up A3: code_std_m 3.0 (a3c3, engine m1204r9) against agu3_r9, minutes 120 to 180, mean

| start | Up mean ref / a3c3 (m) | change | E change | N change | held ref / a3c3 | sdU ref / a3c3 | code sigma ratio |
|---|---|---|---|---|---|---|---|
| 143_wuh2 | -0.041 / -0.012 | +0.029 | -0.004 | -0.002 | 4 / 0 | 0.029 / 0.030 | 10.00 |
| 144_wuh2 | -0.106 / -0.122 | -0.016 | -0.021 | +0.015 | 4 / 0 | 0.030 / 0.032 | 10.00 |
| 145_wuh2 | -0.026 / -0.054 | -0.028 | -0.007 | +0.005 | 4 / 0 | 0.031 / 0.032 | 10.00 |
| 146_wuh2 | -0.072 / -0.073 | -0.001 | -0.005 | +0.003 | 4 / 0 | 0.033 / 0.035 | 10.00 |
| 147_wuh2 | -0.094 / -0.062 | +0.032 | -0.005 | -0.005 | 4 / 0 | 0.034 / 0.037 | 10.00 |
| 143_harb | -0.008 / -0.009 | -0.001 | +0.004 | -0.000 | 6 / 0 | 0.020 / 0.022 | 10.00 |
| 144_harb | +0.003 / +0.013 | +0.010 | +0.014 | +0.006 | 6 / 0 | 0.019 / 0.020 | 10.00 |
| 145_harb | +0.010 / +0.014 | +0.004 | -0.012 | -0.001 | 6 / 0 | 0.019 / 0.020 | 10.00 |
| 146_harb | +0.012 / +0.018 | +0.006 | -0.000 | +0.001 | 6 / 0 | 0.019 / 0.020 | 10.00 |
| 147_harb | +0.008 / +0.011 | +0.003 | -0.007 | -0.003 | 7 / 0 | 0.019 / 0.019 | 10.00 |
| 143_chti | +0.005 / +0.006 | +0.001 | +0.001 | +0.001 | 5 / 0 | 0.020 / 0.020 | 10.00 |
| 144_chti | -0.001 / -0.003 | -0.002 | +0.004 | -0.001 | 5 / 0 | 0.020 / 0.021 | 10.00 |
| 145_chti | -0.026 / -0.029 | -0.003 | +0.006 | +0.003 | 5 / 0 | 0.020 / 0.021 | 10.00 |
| 146_chti | -0.026 / -0.037 | -0.010 | +0.011 | -0.001 | 5 / 0 | 0.020 / 0.020 | 10.00 |
| 147_chti | -0.014 / -0.032 | -0.017 | +0.019 | +0.002 | 5 / 0 | 0.019 / 0.020 | 10.00 |

## A3 beside the run: WUH2 per day

| day | Up mean m | code trend 10-20 minus 60-90 deg, cm (arcs) | ZWD mean m | slant iono L1 mean m | iono x sin(e) mean m | iono state sd median m |
|---|---|---|---|---|---|---|
| 143 | -0.041 | +91.0 (9) | 0.366 | 4.978 | 1.967 | 0.0204 |
| 144 | -0.106 | +40.4 (9) | 0.423 | 4.629 | 1.877 | 0.0077 |
| 145 | -0.026 | +41.5 (10) | 0.394 | 4.758 | 1.906 | 0.0080 |
| 146 | -0.072 | +16.0 (9) | 0.391 | 6.047 | 2.411 | 0.0153 |
| 147 | -0.094 | +45.9 (9) | 0.404 | 9.423 | 3.654 | 0.0079 |

Across the five days, correlation of Up with: code trend +0.37, wet delay -0.75 (slope -1.2 m/m), slant ionosphere -0.43.

## A3b (2026-12-05, early morning): refloat anatomy, rates, rows I / T / E

Tools and outputs in `D:/GnssProcessorSupport/runs_gps/_user/dfg/`: `a3b_refloats.py` (+ `_out.txt`), `a3b_rates.py`
(+ `_out.txt`), `a3b_read.py` (+ `_out.txt`). Arms `runs_gps/_rap_a3{i,t,e}_<doy>_<site>` (copies of agu3_r9, one key
each), engine m1204r9 (6dddb87753a947ab), one batch ticket at priority 6, 45 of 45 exit 0.

**Facts with file and line.**
- Position: a random walk, `filter.process_noise.position_q` 100 m^2/s (`StateManagerProcessNoise.cpp:120-123`,
  `estimate_velocity` false): about 55 m per 30 s epoch, so the user is kinematic in effect; epoch-to-epoch Up
  scatter 2.4 cm at 144 wuh2 after minute 120 against a stated sig_u of 2.9 cm.
- Partner refloat: `AmbiguityResolver::refreshArcAges_` (`AmbiguityResolver.cpp:258-272`, key
  `refloat_partner_signal`): one signal's ambiguity begins (new state generation) while another signal of the same
  satellite has carried on for 3 epochs or more; all of the satellite's signals are refloated. No slip detector asks
  for it. At WUH2 and UTQI the trigger is the receiver dropping L2W (C2W, L2W and S2W empty in the RINEX) on
  satellites at 10 to 24 degrees with S2W of median 13 to 15.5 dB-Hz: L2W missing in at least one of the three epochs before in
  208 of 212 refloats (WUH2 86 of 90, UTQI 122 of 122). WUH2 G04 day 144: L2W absent at every second or third epoch, a refloat every 90 s.
- Real step or not: WUH2 |GF change across the gap| median 2.9 cm (29 of 72 testable over 5 cm): mostly no step,
  the refloat throws away a continuous phase. UTQI median 1.09 m (79 of 87 over 5 cm): the L2W phase returns with
  a different integer, a real discontinuity at re-lock.
- Held again: rarely (WUH2 9 of 90, median 38 to 62 min; UTQI 4 of 122): low setting satellites, mostly never held.

**Rates (minutes 30 to 180).** Ionosphere states: |d iono/dt| median 2.6 to 3.9 cm per 30 s at WUH2, 1.6 to 5.5 at
UTQI, 0.6 to 0.7 at HARB, 1.0 to 1.5 at CHTI; p95 at most 29 cm against an allowed one sigma of 27 to 34 cm per 30 s
(`ionosphere_q` 0.001 m^2/s over sin^2 el). Wet delay state: WUH2 drifts -15 to -48 mm over the window on every
day (largest half hour 12 to 44 mm) against `troposphere_q` 1e-9 m^2/s (1.3 mm per half hour, 3.0 mm over the
window) and a stated zwd_sd of 3 to 5 mm; HARB -5 to +13 mm. Post-fit phase RMS 2.2 to 3.6 mm WUH2, 2.9 to 3.0
UTQI, 1.1 HARB, 1.6 to 1.9 CHTI.

**Rows (mean over minutes 120 to 180; change against agu3_r9).**
- I (ionosphere_q x10): inert (WUH2 within 3 mm every day, HARB 0).
- T (troposphere_q x10): WUH2 +0.8, +1.8, +1.7, +2.0, 0.0 cm (Up -0.033, -0.088, -0.010, -0.052, -0.094); HARB at
  most 0.6 cm. A dose in the direction of the coordinate, about a fifth to a half of the offset; names nothing.
- E (mask 20 degrees): WUH2 refloats 12-26 -> 0-2, but Up -1.6, +2.2, -8.0, -5.7, -1.1 cm (worse on days 145 and
  146); HARB moves 1.5 cm. Removing the refloats does not remove the offset: the refloat lead is not the cause.
- UTQI East: the offset is the float's. With nothing held in the window (n_held 0 on days 143 to 146) East +3 to +5
  cm; where the start holds integers (reference day 147; T and E on day 145, n_held 4 to 5) East is 0.1 to 0.6 cm.

## A3c (2026-12-05, about 00:40): wet delay truth, seed table, G04 streak, UTQI gates

Tools in `runs_gps/_user/dfg/`: `a3c_truth.py` / `a3c_truth_gpt3.py`, `a3c_seed.py` (each with `_out.txt`). Static
truth arms `runs_gps/_rap_a3s_<start>` (standard atmosphere, as the plain PPP arm) and `_rap_a3g_<start>` (GPT3, as
the user): copies of `agu3_pppGps0_<start>` with the full-day RINEX, no 3 h cut and `position_q` 0 (static);
engine m1204r9; two batches of 4 at priority 6, all exit 0. Makers in `gates/ups/a3c/`.

- The earlier plain PPP numbers (-0.02, -0.13, -0.12 m at WUH2 days 144, 146, 147) were NOT static: post-processing
  PPP over 3 h from 03:00 (`max_duration_s` 10800), position random walk `position_q` 100 (kinematic), standard
  atmosphere a priori, median over minutes 120 to 180.
- (a) Static 24 h minus the IGS coordinate raised to the ARP, Up: WUH2 +4.1, +1.3, +1.4 mm (days 144, 146, 147),
  HARB day 146 -4.7 mm; East and North within 8 mm. The model chain at WUH2 is sound.
- (b) Same a priori (GPT3) as the user: -3.9 x (user ZWD - static ZWD) against the user's Up by half hour from 04:00:
  day 146 -0.013/-0.027, -0.094/-0.092, -0.101/-0.101, -0.044/-0.043; day 147 +0.001/-0.021, -0.026/-0.050,
  -0.065/-0.086, -0.083/-0.101; day 144 -0.168/-0.175, -0.121/-0.102, -0.109/-0.097, -0.081/-0.115 m. HARB: ZWD
  within 2 to 5 mm of the static, Up within 2 cm. The static ZWD falls 2.4 cm over 03:00 to 06:00 on days 146 and
  147; the user's stays near its early value (q 1e-9: 3 mm allowed over the window), so the difference grows and
  the height takes it. The standard-atmosphere static is offset by 1.5 cm (WUH2) to 3 cm (HARB) in ZWD from the
  GPT3 one (the hydrostatic a priori differs), which is why the first comparison did not close.
- Seed and sd: seed 0.1 m, sd 0.5 m (`PppModel.cpp:421-424` via `RealTimeEngine::seedInitialState`,
  `RealTimeEngineInit.cpp:454`; `filter.initial_std.troposphere` 0.5). Stated sd below 5 mm from minute 57 to 96 at
  WUH2, 42 to 60 at HARB, 33 to 44 at CIBG; at minute 180 3 mm at WUH2, 2 mm elsewhere. WUH2's value at minute 10 is
  0.39 to 0.52 m and ends 25 to 121 mm lower; CIBG (also humid, 0.2 to 0.4 m) moves -35 to +70 mm and its height is
  fine. A priori: `receiver.troposphere_apriori_source` gpt3 (`GnssConfigLoad.cpp:3074-3076`), mapping
  `receiver.troposphere_mapping_function` default nmf (`GnssConfigLoad.cpp:3086-3090`); GPT3 gives the hydrostatic
  delay, the wet delay is the state.
- (i) G04 C1C streak: G04 is single-band in those epochs (L2W absent in the RINEX). At 03:45:00 on day 144 (sod 13500)
  and 03:49:00 on day 143 (sod 13740) the L1C code-minus-carrier steps +18.4 m and +16.5 m (about 96 and 87 L1
  cycles) with no loss-of-lock flag: an undetected L1 slip. With one band the ionosphere and the L1 ambiguity trade
  freely, so the update put the step into the slant ionosphere state (5.0 m to 21.0 m on day 144); the code row then
  disagrees by -12 to -13 m and the post-fit screen excludes it as the worst row at every epoch, the one row that
  would pull the state back. The identification names G04 at that epoch (T 742.7 and 892.6, clear), but no reset
  follows: the post-fit test acts on the code row, not on a phase row. It ends 10 min later with a reseed. No seed
  error: the state was right (5.0 m) until the slip.
- (ii) UTQI after minute 60: the wide-lane passes (10 candidates, 5 pairs, as at HARB); the narrow-lane search's ratio
  refuses: `ratio_low` in 190, 237, 233, 238 of 240 epochs on days 143 to 146 (search ratio median 1.7 to 2.0 against
  `ratio_threshold` 5.0; HARB about 5e7); then pair_frac, success_rate, no_nl_candidate. The jump test fires 8 to 28
  times a start at UTQI against 0 to 6 at HARB.

## V. Is a wrong wet delay visible in the user's own data? (2026-12-05, from disk only)

**Order.** The managing session (`local_e7e6ffa0`), 2026-12-05 about 08:45: a reading from disk only (no build, no
engine run, no gate ticket) of whether the user's own residuals show a wrong wet delay state. Read and accepted by the
managing session about 08:50 (its re-read of table V.2 with the command below gave the same numbers), with two
corrections of wording, both applied here. Scripts and outputs: `D:/GnssProcessorSupport/gates/user_wet_delay/`
(`uwd_lib.py`, `m1_truth_days.py`, `m23_census_corr.py`, `near_net.py`, each with its `_out.txt`; `REPORT.md`,
`candidates.md`). Every number in this section is computed by those scripts unless marked read.

**Statistic.** At each epoch the user's ionosphere-free, pivot-differenced post-fit phase residuals
(`closed_loop_sat_trace.csv`, `sd_res_phase_m` on L1C and L2W) are regressed, weighted by the logged
`sd_sigma_phase_m`, on the wet mapping column after the east, north and up columns are projected out (the single
difference removes the receiver clock). The coefficient dT_hat is in metres of zenith wet delay: a state too high by d
leaves dT_hat near -d if the residuals carry the error. Azimuths from the day's CODE SP3 (the computed elevation equals
the logged `elev_deg` to 0.001 degree at all four truth starts). Wet mapping: Niell, the engine's default
(`receiver.troposphere_mapping_function` nmf, section A3c). Truth: the 24 h static runs `_rap_a3g_*` (`tropo_m`).

**V.1 Geometry and size of the signature** (row `agu3_r11`; mask 10 / 15 / 20 degrees):

| start | visible fraction (median) | corr(wet column, up column) | 3 cm signature rms mm | IF post-fit phase rms mm |
|---|---|---|---|---|
| 144_wuh2 | 0.231 / 0.220 / 0.169 | 0.961 / 0.964 / 0.983 | 7.7 / 7.4 / 3.4 | 7.6 / 7.3 / 6.9 |
| 146_wuh2 | 0.257 / 0.234 / 0.169 | 0.956 / 0.961 / 0.983 | 8.6 / 7.7 / 3.4 | 7.0 / 6.9 / 6.2 |
| 147_wuh2 | 0.236 / 0.221 / 0.164 | 0.961 / 0.964 / 0.983 | 8.0 / 7.5 / 3.5 | 7.4 / 7.3 / 6.9 |
| 146_harb | 0.272 / 0.210 / 0.171 | 0.947 / 0.966 / 0.978 | 12.6 / 5.9 / 3.7 | 3.7 / 3.1 / 3.0 |

About a quarter of a wet delay error lies outside what the kinematic height and the clock absorb, and that part is
carried by the satellites between 10 and 20 degrees (at a 20 degree mask the signature halves). A 3 cm error leaves 8 to
9 mm rms per epoch at WUH2, the size of the post-fit noise there. Per-epoch sd of dT_hat at mask 10: formal 17 to 23 mm,
empirical 19 to 27 mm at WUH2.

**V.2 State error, stated sd and dT_hat by half hour** (mask 10; se from the scatter in the window; mm):

| start | half hour 2 / 3 / 4 / 5: state error | stated sd | dT_hat | se |
|---|---|---|---|---|
| 144_wuh2 | +40 / +30 / +27 / +20 | 6.0 / 4.6 / 4.2 / 3.4 | -18.4 / -15.6 / -15.6 / +6.6 | 11.0 / 4.0 / 2.6 / 2.0 |
| 146_wuh2 | +5 / +24 / +24 / +10 | 6.0 / 4.5 / 4.0 / 3.5 | -2.3 / +2.7 / +1.5 / +13.4 | 7.4 / 5.6 / 1.7 / 6.0 |
| 147_wuh2 | -1 / +5 / +15 / +20 | 5.3 / 4.5 / 4.2 / 3.6 | -14.9 / -4.4 / -3.6 / +18.4 | 8.4 / 2.4 / 2.1 / 3.6 |
| 146_harb | +2 / -1 / -2 / -5 | 3.8 / 2.2 / 1.9 / 2.1 | +2.9 / -2.1 / -1.9 / -2.3 | 0.5 / 0.6 / 0.7 / 0.6 |

After minute 60 (whole start): 144_wuh2 error +29.0 mm, dT_hat -10.8 mm; 146_wuh2 +15.9, +3.8; 147_wuh2 +9.9, -1.2;
146_harb -1.5, -0.9. In rows `agu3_r9`, `r9t6`, `r9t10` dT_hat moves by at most 3.1 mm while the state error moves by up
to 12 mm. The pre-fit innovations (`sd_innov_phase_m`) give the same picture with slip outliers. Reading (the managing
session's wording): the statistic sees one of the three wrong days (144_wuh2, blocks 2 to 4: right sign, about half
the size, the last two at 4 and 6 times their stated se); day 146 at +24 mm shows nothing; at HARB, with no error, -2 mm
stands at about 3 se. It is UNRELIABLE as a detector: one of three wrong days, and a false 3 se at the clean site.

**V.3 The 85 starts** (row `agu3_r11`; z = mean dT_hat after minute 60 over the standard error of 10-minute block
means): median +0.02, 5 / 25 / 75 / 95 % -2.40 / -0.82 / +1.04 / +3.11; |z| over 3 at 6 starts, none at WUH2 (WTZZ 143,
KOKB 144 and 146, CEDU 147, QUIN 146, SCRZ 147). Spearman rank correlation with the start's Up (mean of minutes 120 to
180): z -0.010, |z| with |Up| -0.139. WUH2 day 144 (z -1.44) is not separable from HARB day 146 (z -1.08).

**V.4 First hour and time correlation.** Logged `zwd_sd` at minutes 5 / 15 / 30 / 45 / 59: 144_wuh2 105 / 29 / 12 /
9.2 / 6.6 mm; 146_wuh2 88 / 20 / 11 / 8.8 / 6.8; 147_wuh2 78 / 17 / 12 / 8.9 / 6.2; 146_harb 118 / 26 / 9.6 / 6.5 / 5.0.
The phase rows drive it down (white accumulation of the phase rows alone, ambiguities taken as known, gives 1.7 to
2.1 mm at minute 59); the code rows give the wet delay almost nothing in a kinematic user (250 to 310 mm after an
hour). Autocorrelation, median over the 85 starts (10 / 90 %): per-satellite IF phase post-fit residual lag 1 (30 s)
+0.68 (+0.49 / +0.78), lag 10 (5 min) +0.10 (-0.02 / +0.21); code +0.22 / +0.02. Variance inflation of a 30-minute mean
from the measured autocorrelation: 4.75 (1.4 / 13.4). The residuals' own correlation accounts for at least a factor of
2.2 on the sd (1.2 / 3.7). This is a lower bound, not an attribution: the post-fit residual has lost the slow part that
the float ambiguities and the states absorbed, and that part is what biases the state; it cannot be measured from
post-fit residuals. Error over sd at WUH2 at 06:00: 6 to 8 (read, section R).

**V.5 Candidates** (`candidates.md`, each as statistic, null and level): C1, a process noise set by the projected
innovation variance (its null must carry the measured autocorrelation); C2, a consistency test with a re-open of the
state's variance, CLOSED AS A DETECTOR by V.2 and V.3 (managing session, 2026-12-05); C3, the network's station wet
delays as outside information; C4, an honest variance only. Nearest E26 network station to each user (`near_net_out.txt`):
co-located only at WTZZ (WTZR), ARHT (SCTB, 3 km) and KOKB (KOKV); STPM 280 km; BADG, BAKE, QUIN, UTQI and WUH2 555 to
904 km (WUH2 to HKSL); the nine others over 1,000 km. The global E26 network cannot supply WUH2's wet delay; the dense
Oregon network (spacing median 50 km) can be tested.

**Ruling (the managing session, 2026-12-05).** Accepted: no in-run residual test is ordered; candidate C2 is closed as
a detector. Next: the outside information on the Oregon network (section W).

Re-read:

```
cd D:\GnssProcessorSupport\gates\user_wet_delay
py -3.14 -B m1_truth_days.py agu3_r11
py -3.14 -B m23_census_corr.py agu3_r11
py -3.14 -B near_net.py
```

## W. Pre-registration: the network's station wet delays for the user, on the Oregon network (2026-12-05)

**Order.** The managing session, 2026-12-05 about 08:50: prepare, run nothing; the network arm is named by the managing
session from gps-reference's arms A1 to A3 of day 316 (card ORG). Written before any reading of the named arm.

**W.a The trace and the heights (read and computed on arm A, `runs_orgn/_rap_orgA_n316_6`).** The station wet delay
and its sd per epoch are in `logs/network_zwd.csv` (columns `week, tow, station, zwd_m, std_m, carried`), written
under `network.trace_zwd` (armed in the reference file): the a priori state plus the reconstructed correction, i.e.
the full zenith wet delay above the GPT3 hydrostatic a priori (`receiver.troposphere_apriori_source` gpt3, mapping nmf),
and its datum-conditioned formal sd; `carried` is 1 once a carry prior was injected (1.00 of epochs after 01:00 at every
station). Arm A: 51 stations, 701 to 720 epochs each; values 0.028 to 0.151 m at 03:00, none negative; formal sd at
03:00 4.2 to 16.1 mm (median about 5.5). Station positions: `logs/network_stations.csv` (ECEF). Ellipsoidal heights
-16 to 1,711 m (median 677). At 03:00 the wet delay falls with height: corr(h, zwd) -0.88, a log-linear fit gives a
scale height of 1.33 km, which also carries the coast-to-inland moisture gradient (the coastal stations are the low
ones). Reader: `py -3.14 -B a_zwd_trace.py [run dir]` (`a_zwd_trace_out.txt`). LFLO00USA's value moves 0.147 / 0.090 /
0.119 m at 01:00 / 03:00 / 05:59 (the RTCM-derived file with 3.9 m code rms in card ORG).

**W.b The leave-one-out reading, run once the arm is named.**

- Input: `network_zwd.csv` and `network_stations.csv` of the named arm; every station present at the epoch; hours 2
  to 6 only (01:00 to 06:00). Values in the NETWORK'S OWN DATUM: each station's estimate is predicted from the others at
  the same epoch; no outside truth enters (a regional network cannot separate a common wet delay from the satellite
  clocks, and a user of its clocks needs its datum).
- Primary form, fixed now: per epoch, a weighted least-squares fit over the other stations of
  ln(zwd) = a + b E + c N + d h (E, N in km on the tangent plane at the network centroid, h ellipsoidal in km; weights
  zwd^2 / std^2, the first-order variance of ln zwd), evaluated at the left-out station. The height term is exponential
  because the wet refractivity falls close to exponentially with height (water vapour scale height of order 1.5 to
  2 km); its scale is estimated at every epoch from the network itself (d = -1 / H), never set by hand. The plane terms
  stand beside it so that the coast-to-inland gradient, which correlates with height on this bed, is not forced into
  the height term.
- Secondary form, also fixed now and reported beside the primary (no choice after the fact): the three nearest other
  stations, each reduced to the left-out station's height with that epoch's fitted d, weighted by inverse squared
  distance.
- Outputs: the residual r = zwd minus prediction; its robust sd (1.4826 times the median absolute deviation) and rms
  by hour (2 to 6); by distance to the nearest other station (bins 0 to 25, 25 to 50, 50 to 75, 75 to 110 km; the six
  held-out users sit at 19 to 108 km); by height difference to that station (0 to 200, 200 to 500, over 500 m); the
  ratio of r to the stated sd (sqrt(std^2 + prediction variance)) as a check of the network's formal sd; the share of
  |r| over 3.29 robust sd (two-sided 1e-3; the null expects 0.1 %); the five stations with the largest median |r|
  (LFLO00USA and LPSB00USA, the RTCM-derived files of card ORG, named in advance). No station is excluded by hand.
- The scatter in the users' distance and height bins, hours 2 to 6, is the stated sd a user prior would carry. In a
  live build the sd comes from the same epoch's leave-one-out over the network's stations, not from this table.
- Decision, fixed now (no hand-set bar): C3 goes forward to a build proposal if the leave-one-out robust sd in the
  bins of the six users (19 to 108 km) is smaller than the user's own wet delay error, i.e. the rms over hours 2 to 6 of
  the user state minus the user's static truth in the network's datum (W.c gives the datum offset), at those six users
  in arm B's rows without the network corrections. Otherwise C3 stops and the card says so.

**W.b2 Addition to W.b (the managing session, 2026-12-05 about 08:55; written before any data of the named arm are read).**

- Time correlation of the leave-one-out residual r, per station, over hours 2 to 6: its autocorrelation at lags of 5,
  30 and 60 minutes (10, 60 and 120 epochs at 30 s), and the share of r's variance that is a per-station constant
  (the variance of the station means of r over the total variance of r). Reported as the median and 10 / 90 % over the
  stations, beside the same for the secondary form.
- Reason: item W.d 3 applies a pseudo-observation every epoch. If the interpolation error is a slowly varying offset,
  repeated rows at the leave-one-out sd shrink the state's sd by the root of their number and rebuild the over-confident
  state this card is about. A build proposal therefore carries the error model the residuals show (one effective
  observation per correlation time, or a Gauss-Markov error state on the row with the measured time constant, as card
  IOG did for the ionosphere rows), never white rows.
- The fit's own misfit: the residual of the primary plane-plus-height fit at the stations it uses (the in-sample rms
  per epoch, by hour), beside the leave-one-out error. A large misfit with a leave-one-out error of the same size says
  the global form fails (the field is not a plane plus a height term over the bed); a small misfit with a large
  leave-one-out error says the stations are too far apart for the field's scale. The two are told apart before the
  idea is judged.

**W.c The size of the network's common part (truth runs, to be ordered by the managing session through the gate).**

- Statistic: per epoch of hours 2 to 6, d_i = network zwd_i minus the 24 h static PPP wet delay at station i (CODE
  clocks); the common part = mean of d_i over the stations, its change over hours 2 to 6; the spread = sd of d_i about
  that mean.
- Stations (all in arm A; replaced by the nearest in height and coast from the named arm if absent): P44600USA (-16 m,
  coast, RINEX 2.11), ONAB00USA (18 m, coast, 3.05), SPRA00USA (567 m, 3.05), P06300USA (965 m, 2.11), BASQ00USA (1,349
  m, 3.05, Leica), MDMT00USA (1,711 m, 2.11). The 3.05 and 2.11 readers both appear, and the heights span the bed.
- Configuration: the posture of `gates/orgn_step1/make_ppp.py` (`config/ppp_start_dual.json` at e7ccb60; GPS only;
  `filter.process_noise.position_q` 0, static; no download; the day's CODE products on disk) with the troposphere
  matched to the network arm: `receiver.troposphere_apriori_source` gpt3, `receiver.troposphere_mapping_function` nmf
  (the default of both), `estimation.estimate_tropo_gradients` false (the default of both), `processing.elevation_mask_deg`
  15 (the network arm's value; the frame-check runs used 10). The frame-check runs `_ppp316_spra` and `_ppp316_p063`
  cannot serve: their configuration leaves the a priori at its default, standard_atmosphere, which offsets the wet delay
  by 1.5 to 3 cm against GPT3 (section A3c).
- A large common part says the network's datum differs from an absolute wet delay; the user prior is then consistent
  only with the network's own clocks, which is the case it is built for. The spread is the part a user cannot inherit
  from the clocks.

**W.c2 The truth's own uncertainty (2026-12-05; truth runs made and read).** The twelve 24 h static runs
`runs_orgn/_zwdT316_<sta>` (P446, ONAB, SPRA, P063, BASQ, MDMT and the six held-out users MCSO, TDLS, COND, OAKR, P381,
CABL; engine m1205r10, sha256[:16] b825ff6b4028621e; troposphere as the network arm's log reads it: GPT3 a priori, nmf,
no gradients, mask 15) all exit 0 and are all used (the managing session's ruling). Position minus the GipsyX daily
solution, the engine's ARP reduced to the monument by the header `ANTENNA: DELTA H/E/N` (MDMT and CABL carry 79.5 and
81.3 mm): mean +2.6 / +2.1 / -3.1 mm E / N / U, sd 1.5 / 0.6 / 4.4 mm (computed, and re-computed by the managing
session). The engine logs no position-troposphere covariance, so the coupling is rebuilt from each run's own geometry
and arcs (`satellite_status_trace.csv`; static position, one wet delay, a clock per epoch, a float ambiguity per arc,
ionosphere-free rows with sd proportional to 1 / sin(elevation)): corr(U, ZWD) -0.92 to -0.94 and dZWD / dU -0.32 to
-0.35 at every station (-0.26 to -0.29 with uniform weights). An Up difference of 6 mm between two static solutions
therefore means about 2.0 mm of wet delay; the measured Up scatter against GipsyX (sd 4.4 mm) means about 1.5 mm sd of
the truth's wet delay, if the difference is the engine's. The leave-one-out scatter and the users' error are read
against a truth with that stated error. Readers: `gates/user_wet_delay/zwd_truth_read.py`, `static_up_zwd.py` (each with
its `_out.txt`); series `zwdT316_series.csv`. Observation for card ORG, not a result here: in the RINEX 2.11 files the
runs restart an ambiguity arc 2,913 to 5,859 times a day (P446, P063, MDMT, P381, CABL) against 41 to 90 in the 3.05
files; the positions are not affected beyond the scatter above.

**W.c3 Additions to W.c2 (2026-12-05, the managing session's ruling on W.c2).** (1) The truth used inside a window is
the static run's EPOCH state (`zwdT316_series.csv`), not a day mean; its within-day wander is limited by the run's
random walk (`filter.process_noise.troposphere_q` 1e-9 m^2/s, about 1.9 mm per root hour), so a faster true change of the
wet delay reaches the truth smoothed. (2) The RINEX 2.11 truth runs (P446, P063, MDMT, P381, CABL, P154) carry four
satellites as code-only: in these teqc files the L2 column carries LLI value 4 (the anti-spoofing bit) at every epoch of
the satellites without L2C, and the standalone path marks exactly those satellites "Slip" at every epoch (the managing
session's count on P063: G02, G16, G19, G22, with 743, 790, 673 and 750 status rows); the arc counts of W.c2 come from
this. Positions and wet delays stand (the position check holds); the defect is with the gps-user worker. (3) A thirteenth
truth run for the user added to the bed, P154 (`_zwdT316_p154`, RINEX 2.11): exit 0, position minus GipsyX +3.0 / +1.5 /
-4.8 mm E / N / U after the 8.3 mm antenna height, dZWD / dU -0.333.

**W.d What the user needs that is not built** (sized against the ionosphere path of cards IOF and NIW; nothing of it is
built before the managing session's go):

1. Trace path first (as card IOF did for the ionosphere): a reader of a network run's `network_zwd.csv` and
   `network_stations.csv` for the user, `include/realtime/NetworkZwdFile.hpp` and `src/core/realtime/NetworkZwdFile.cpp`
   (about 140 and 240 lines by analogy with `NetworkIonoFile`), key `network.closed_loop.zwd_source` (`off`, `file`,
   later `wire`; default off, byte-identical off) with its ledger row.
2. The interpolator of W.b's primary form with its per-epoch leave-one-out sd: one value type and a function,
   `include/realtime/ZwdInterpolate.hpp` and `.cpp` (about 150 lines), unit tests in a new suite file.
3. The prior on the user's wet delay state: a pseudo-observation with the leave-one-out sd, a member
   `applyNetworkZwd_` in `src/core/realtime/RealTimeEngineEstimate.cpp`, after the update and before AR (the real-time
   decision tree), counters in `RealTimeEngineSsrDiag.cpp` and the run-end report.
4. The event at both edges (standing invariant 7): when the prior appears (first epoch, or return after a gap or a
   change of the station set) its innovation against the state is tested at 1e-3 with the sum of both variances, the
   event logged with a counter, and a failed test re-opens the state's variance before the prior applies; when it
   disappears (stream gap, missing stations) the state keeps only its own random walk, no stale prior is carried, and
   the gap is logged; a return is tested like a first sighting.
5. The wire, after the trace path is proven: a station wet delay record in `products/NetworkProductIO` with a producer
   key `network.emit_station_zwd` (writer in `network/emit/`, about 100 and 120 lines by analogy with `LinkIono`), the
   same standing condition as `network.emit_link_iono` (every reader of the stream knows the record), a ledger row, and
   the CMake source list.

## 2026-12-07: the user's walk at 3e-9 in the GPS + Galileo reference files

`filter.process_noise.troposphere_q` goes from 1e-9 (1.9 mm per root hour) to 3e-9 (3.3). Decided by the managing session in
the author's absence, under the author's arm rule; the dose is the author's answer, "3e-9", to "Which dose goes to the
simulator?". The GPS-only files stay at 1e-9. Results: `TAIL_RUNS_RESULTS.md` and `ROW17_3E9_RESULTS.md` in
`D:/GnssProcessorSupport/gates/ge_port_2026-12-06/`; runs `C:/GnssProcessorSupport/runs_tail`, engine m1207r29.

**Why.** At about one 5 h start in seven the wet delay moves by 2 to 6 cm. The user's follows up to 3 cm late while it states
0.2 to 0.3, and the height takes the error. No run chose 1e-9; the GPS-only rows against 1e-8 and 2.8e-8 (section R) and 5e-8
(card [UTR](../../record/cards/user-ar/UTR-USER-TROPOSPHERE-RATE.md)) kept it.

**3e-9 against 1e-9,** settled error:

| starts | result |
|---|---|
| set A, blind: 19 receivers, day 145 | by the rule written before it confirmed, no harm: the 7 starts with moving air -0.36 cm in the middle, the 21 steady -0.02 in the mean; by over 0.3 cm 8 better, 0 worse; no integer differs, no first hold moves |
| the 17, 256 starts without WTZZ, read for harm (`t17_f.out`, `read_t8_held.out` in `b8_out`) | no harm: the 159 steady starts -0.007 cm in the mean, the 30 with moving air -0.26 in the middle; by over 0.3 cm 23 better, 3 worse; the middle first hold unchanged; all pairs held in common on the same integers |
| simulator, 61 starts each of 3 h and 5 h (`read_ts5_truth.out`, `t17_s.out`) | 0 wrong of 224,784 and 397,424 against the truth; -0.09 and -0.11 cm in the mean |
| 153_bake, 153_chti, the largest lags | -1.41 cm in the mean, all height; the lag falls 14 to 26 %, a third asked: neither confirmed nor refuted |
| older rows, 8 days, 16 receivers | moving air -0.37 cm (5 h) and -0.15 (3 h) in the middle, steady +0.01 and 0.00 |
| held-out days, by their own rule | **not confirmed:** the middle start +0.04 cm in hours 3 to 5, 20 better, 31 worse (+0.01 without the faulty station) |

**Not more:** 1e-8 gains more on set A (-0.53) and harms in steady air (153_stpm +0.51, where 0.3 is harm).

**One line tripped by the letter** (`read_t8_judge.out`): 144_cibg (5 h) takes new satellites in its last 90 seconds, G24 at
-0.48 cycle where 0.35 is the limit. Read by hand by the managing session and cleared: the baseline holds them on the same
integers 30 s later, its 3 h start two minutes before that (`tail_g24.out`; `TAIL_RUNS_RESULTS.md`, section 6b).

**Costs.** 144_cibg +0.34 and +0.40 cm; 143_utqi (5 h) +0.46; four steady starts of day 153 +0.10 in the mean; WTZZ, listed
apart, worse at 13 of 16 starts, +0.22 in the middle, its integers unchanged.

**The two-system baseline at 3e-9:** rows GS8q0, GL8q0, GS8hq0, GL8hq0, RS8q0, RL8q0, GS8sq0 and GL8sq0 in
`C:/GnssProcessorSupport/runs_tail`; figures in `TAIL_RUNS_RESULTS.md`, section 6c.

**Open.** IISC, whose lag grows with the dose. The GPS-only files at 3e-9 (read 2026-12-27, below). The networks' built-in users at 3e-9, not
rerun. The config log does not print the key.

## 2026-12-27: GPS alone at 3e-9, twelve starts: no

Against rerun F, the walk the one difference. The middle start moves by 0.0 mm from minute 60 on and -0.2 in its last hour; WUH2, the case, is 1.1 and 3.6 mm better where 10 to 20 were forecast; WTZZ on
day 153 (5 h) is 12.8 mm worse in its last hour (15.5 to 28.3). 0 of 64,727 held integers differ. The GPS-only files stay at 1e-9; no full set is run (`FORECAST_adopt.md`, WQ, in `D:/GnssProcessorSupport/gates/userside_1221/adopt/`).
