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
- **dates in the text:** 2026-12-04 (items A, A2, A3), 2026-12-05 (A3b, A3c, rows section R)
- **knobs / posture:** no new key. Rows change only `filter.process_noise.troposphere_q` on copies of `agu3_r9`.
- **code:** none.
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_agu3_r9_*`, `_rap_a3{i,t,e}_*`, `_rap_a3c3_*`,
  `_rap_a3s_*`, `_rap_a3g_*`, `_rap_r9t6_*`, `_rap_r9t10_*`; readers in `D:/GnssProcessorSupport/runs_gps/_user/dfg/`
  (`wuh2_*.py`, `a3b_*.py`, `a3c_*.py`, `zwdq_read.py`, each with its `_out.txt`); makers in
  `D:/GnssProcessorSupport/gates/ups/`.
- **source:** the managing session (`local_b007c645`), item A of 2026-12-04 22:39 and its follow-ups A2, A3, A3b,
  A3c; rows ordered 2026-12-05 00:52. Side cards from the same reading: [USL](USL-USER-SINGLE-BAND-L1-SLIP.md),
  [UTQ](UTQ-UTQI-NARROW-LANE-REFUSALS.md).

**Outcome.** The reference user's low height at WUH2 (3 to 11 cm, every day) is its zenith wet delay state: the grading coordinate
and the model chain are sound (a static 24 h run within 4 mm Up), and minus 3.9 times the state's error against that
run reproduces the Up by half hour. The state is 15 to 40 mm wrong at a stated 3 mm, from a wrong first-hour
convergence (day 144) and a random walk too stiff to follow a 30 mm fall (days 146, 147). Rows at 6 and 10 mm per root
hour improve WUH2 on 5 of 5 days but fail the bar (CEDU +0.87 cm, SCRZ +1.91 cm); not brought to the author. Open.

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
