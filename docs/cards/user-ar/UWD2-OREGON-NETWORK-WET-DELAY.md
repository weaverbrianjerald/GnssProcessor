# UWD2: the network's station wet delays for the user, measured on the Oregon bed (continuation of card UWD)

**STATUS**

- **id:** UWD2
- **topic:** user-ar
- **status:** open
- **summary:** Continuation of card [UWD](UWD-USER-WET-DELAY-WUH2.md) at the 60 KB bar: its section W pre-registered the
  network's station wet delays as outside information for the user; this card holds the measurements on the Oregon bed
  of record (`_rap_orgF_n316_24`, 45 stations, P154 in the network, UKIA held out). The RINEX 2.11 static truth runs
  were made at the loader default `lli_slip_mask` 7, which used the satellites without L2C as code only; at 3 they
  move Up by 0.6 to 1.5 mm toward GipsyX and the wet delay by 0.5 to 2.5 mm in the mean, and become the truth of record.
  Record leave-one-out reading with the frozen reader: the height-reduced nearest three stations predict a station's wet
  delay to 7.4 mm robust, 8.9 rms (stated sds too small by 1.7), about half of it constant per station over the day,
  the rest decorrelating in 45 to 85 minutes. Mean and median of the three neighbours compared. First ten user starts:
  the user's own wet delay is 50 to 250 mm off in its first 45 minutes, the network 4 to 5 mm.
  The Oregon float offsets (minute 10 to the first hold) are per site, closed on 2026-12-05: East at COND, MCSO
  and OAKR is a directional effect of the ionosphere-free code, removed when the user applies the network's
  ionosphere; Up is shared between the free wet delay and the free ionosphere; no antenna-file gap; the pattern by
  start hour is noise.
  The seed's distance and height sigma rule (`network.closed_loop.zwd_prior_sigma_rule` "distance_height", default
  "fixed") drives end to end on m1205r17 (row S1r, 2026-12-06): it decides at 70 of 70 seeded starts and changes no
  hold and no integer against the keyed sigma of row S1h; accepted as built, not armed.
- **dates in the text:** 2026-12-05 (truth of record at mask 3; record reading on orgF; neighbour combination; first
  user starts; the float offsets by site, closed as per-site, night of 2026-12-05); 2026-12-06 (row S1r, the sigma rule)
- **knobs / posture:** one key family since 2026-12-06: `network.closed_loop.zwd_prior_sigma_rule` (default "fixed")
  with `zwd_prior_sigma_bins_km`, `zwd_prior_sigma_bins_m`, `zwd_prior_slope_sd_per_km`, read only under
  "distance_height"; not armed. Truth runs: card UWD W.c3's configuration plus `estimation.cycle_slip.lli_slip_mask`
  3 for the RINEX 2.11 stations. The user starts are gps-user's rows on card ORG's bed.
- **code:** the sigma rule, commits 47c8d99 and 773530f (test value), branch `feat/zwd-seed-sigma-rule-2026-12-05`,
  in round 17 (int 42e7742, engine m1205r17). Build design for vetting (text only): `D:/GnssProcessorSupport/gates/user_wet_delay/DESIGN_user_zwd_prior.md`.
- **run dirs:** `D:/GnssProcessorSupport/runs_orgn/_zwdL316_*`, `_zwdT316_*`, `_rap_orgF_n316_24`, `_rap_orgN_n316_24`,
  `_rap_oismk*_316_*`, `_rap_oihov_316_*`, `_rap_S1h_*`, `_rap_S1r_*`; readers and outputs in `D:/GnssProcessorSupport/gates/user_wet_delay/`.
- **source:** the managing session (`local_e7e6ffa0`), orders of 2026-12-05 on card UWD section W.

**Outcome.** On the Oregon bed the network's wet delay, height-reduced from the three nearest stations, is good to 7 to
9 mm at a point it did not see, with half of the error a per-station constant over the day and stated sds too small by a
factor of 1.7. That is too coarse to help a settled user (a few mm) and 10 to 50 times better than a new user's own wet
delay in its first 45 minutes, when the Up error follows it (slope -2.6). The static truth of the RINEX 2.11 stations
moves by 0.5 to 2.5 mm when their satellites without L2C are no longer reset every epoch. Nothing built; the design waits for
the R0 user row.

---

## 2026-12-05: truth of record at lli_slip_mask 3, the record leave-one-out reading on orgF, the first user starts

Order of the managing session (`local_e7e6ffa0`), 2026-12-05. Every number COMPUTED; readers and outputs in
`D:/GnssProcessorSupport/gates/user_wet_delay/`. The lines of card UWD (sections W to W.d) stand as written; this card adds to them. Section labels X.a to X.d
continue card UWD's lettering.

**X.a The RINEX 2.11 truth runs again at `estimation.cycle_slip.lli_slip_mask` 3.** The `_zwdT316_<sta>` runs are
copies of `config/ppp_start_dual.json`, which leaves the key out, so the loader default 7 applied, and bit 2 of the L2
loss-of-lock digit (the teqc 2.11 mark of the satellites without L2C) reset those satellites at every epoch. The
reference files pin 3 (the code reading is the managing session's: one function, `MwSlipDetector::hasAnyPhaseLockLoss`,
serves the standalone and the user paths). New runs `_zwdL316_<sta>` (maker `make_zwd_truth_lli3.py`; each arm is the
old arm plus that one key, `keydiff_zwdL316.txt`), one gate ticket at priority 06, `--n 1`, all exit 0; reader
`zwd_lli_compare.py`, output `zwd_lli_compare_out.txt`. Bit-2 satellites: set at 100 or more epochs in the file itself
(fewer: sporadic, counted with the others). Position: reduced by the header antenna height, against GipsyX.

| sta | bit-2 satellites | slip rows of those, 7 / 3 | arcs a day, 7 / 3 | dU mm, 7 / 3 | wet delay 3 minus 7, hours 2-24: mean / sd / largest mm |
|---|---|---|---|---|---|
| P446 | 4 | 2,935 / 3 | 2,980 / 50 | -7.6 / -6.8 | -1.1 / 1.6 / 6.7 |
| P063 | 4 | 2,956 / 0 | 3,000 / 45 | -6.1 / -4.8 | -1.7 / 1.6 / 6.5 |
| MDMT | 7 | 4,255 / 23 | 4,371 / 128 | -3.4 / -2.8 | -1.2 / 2.6 / 9.7 |
| P381 | 10 | 5,826 / 6 | 5,859 / 43 | +3.2 / +2.1 | -0.5 / 2.6 / 7.8 |
| CABL | 4 | 2,876 / 1 | 2,913 / 40 | -1.0 / +0.5 | -2.5 / 2.9 / 12.4 |
| P154 | 6 | 3,305 / 3 | 3,369 / 61 | -4.8 / -3.5 | -2.0 / 1.9 / 10.2 |
| MCSO (control) | none | 0 / 0 | 48 / 48 | -0.7 / -0.7 | 0.0 / 0.0 / 0.0 (state trace byte-identical) |

The other slip rows change little (17 to 16, 87 to 73, 34 to 26). East moves by up to 1.4 mm, North by 0.5 mm or less.
The formal sd at 06:00 falls by 0.1 to 0.3 mm. On a 24 h static GPS solution the defect costs 0.6 to 1.5 mm of Up (the
reduced Up moves toward GipsyX at all six stations) and a wet delay 0.5 to 2.5 mm high in the mean, up to 12 mm at
an epoch. The phase of the bit-2 satellites (4 to 10 of about 30) was used as code only all day. **The `_zwdL316`
runs are the truth of record for P446, P063, MDMT, P381, CABL, P154 and MCSO from this section on**; the RINEX 3.05
stations (ONAB, SPRA, BASQ, TDLS, COND, OAKR, UKIA) keep `_zwdT316` (GPS only: bit 2 marks Galileo BOC there).
UKIA, the new held-out user of the record bed: `_zwdT316_ukia`, RINEX 3.05, exit 0, position minus GipsyX +3.8 / +2.5 /
+0.6 mm E / N / U (antenna height 0 in the header).

**X.b Record reading on `_rap_orgF_n316_24`.** The bed of record holds 45 stations, with P154 back in the network and
UKIA held out; P154 is therefore a network station with truth here, no longer a user (W.c3 called it a user of the
dry-run bed). Reader: the frozen `loo_zwd.py`, sha256 5f99aebc69b1859a381e7aef0a0911827fbc5a8b2f642bb176ee472cfd96641c,
`uwd_lib.py` 91c4c4457ff27fb081874023ca71d00dbd7189300121421f07a214be89577639, both unchanged. Declared input
change: the truth file it reads (`zwdT316_series.csv` in its own folder) is the truth of record of X.a, so the reader
runs from a copy in `record316/` (same sha256) beside that file (sha256 54b6c73d...); the mask-7 series are kept as
`zwdT316_series_mask7.csv`. Output `record316/loo_zwd_record_orgF_out.txt`. Users MCSO, TDLS, COND, CABL, OAKR, P381,
UKIA.

| group | primary robust sd / rms mm | secondary robust sd / rms mm |
|---|---|---|
| all rows (123,941) | 9.4 / 10.6 | 7.4 / 8.9 |
| hours 2-6 / 7-12 / 13-18 / 19-24 | 10.4, 8.4, 10.3, 8.5 | 8.5, 7.1, 7.6, 6.6 |
| nearest 25-50 km (19 sta) | 8.6 / 9.7 | 6.8 / 7.1 |
| nearest 50-75 km (23 sta) | 10.2 / 10.4 | 7.9 / 9.1 |
| nearest 75-110 km (7 sta) | 8.2 / 14.6 | 7.9 / 13.9 (mean +5.8) |
| height difference 0-200 / 200-500 / over 500 m | 8.3, 11.1, 9.8 | 7.8, 7.0, 5.3 |

Actual over stated: robust sd 1.72, rms 1.92; 1.13 % beyond 3.29 sd. Time correlation (secondary): lag to 0.5 median
44.5 min (12.0 to 212.5), to 1/e 83.0 min (19.0 to 234.0); constant share 0.44. The network against the static truth
at seven truth stations: common part +6.6, +9.6, +4.6, +3.8 mm by block (ONAB +27.2 in hours 2-6). Users, secondary
form, raw rms against truth by block: MCSO 3.5 to 5.9, TDLS 4.9 to 9.5, COND 3.7 to 14.5, CABL 8.1 to 14.6, OAKR 5.2 to
17.3, P381 6.9 to 16.1, UKIA 2.4 to 7.7 mm. The dry-run bed (`_rap_orgN_n316_24`, the preliminary reading,
`REPORT_loo_prelim_orgN.md`) gave the same robust sd within 0.5 mm in every group; the rms of the 50-75 and 75-110 km bins moved
(+1.0 and -1.6 mm, secondary) as P154 and UKIA changed places; its truth sections used the mask-7 series. The managing session re-computed the secondary form with its own script (fixed scale height 1,570 m): 7.3 mm
robust, equal.

**X.c Mean or median of the three neighbours** (`loo_median_test.py`; the frozen secondary re-built, max difference
0.0000 mm). rms mm on orgN / orgF:

| rows | weighted mean | median of three | mean after dropping a neighbour whose own leave-one-out residual exceeds 20 mm |
|---|---|---|---|
| all | 8.9 / 8.9 | 9.4 / 9.4 | 8.8 / 8.8 |
| hour 22, HALF among the neighbours | 12.6 / 14.3 | 7.6 / 11.0 | 5.6 / 9.7 |
| hours 2-6, ONAB among the neighbours | 9.5 / 9.5 | 7.9 / 7.9 | 10.4 / 10.5 |
| hour 22, HALF left out | 58.8 / 58.3 | 61.0 / 59.9 | 60.4 / 60.0 |

The gap between rms 8.9 and robust 7.4 is mostly the left-out station's own error, which no neighbour combination
removes and which a user does not carry. The neighbour test is best over all rows on both beds; the median is best at
ONAB.

**X.d First user starts** (`user_start_zwd.py`, truth of record; ten 1 to 3 h starts of MCSO, TDLS and P381 replaying
`_rap_orgN_n316_24`; the R0 row not yet run). Declared before reading: the prior can gain only where the user's state
and the network's prediction differ by more than 8 mm.

| minute | 5 | 10 | 20 | 30 | 45 | 60 | 90 | 120 |
|---|---|---|---|---|---|---|---|---|
| user minus truth, rms mm | 105 | 80 | 98 | 52 | 20 | 9.4 | 9.0 | 9.7 |
| user stated sd, median mm | 184 | 112 | 60 | 33 | 12 | 4.8 | 4.1 | 2.9 |
| prediction minus truth, rms mm | 4.5 | 4.9 | 4.6 | 4.9 | 4.0 | 4.4 | 3.3 | 4.5 |
| starts past the 8 mm gate | 10 of 10 | 9 of 10 | 8 of 10 | 7 of 10 | 7 of 10 | 3 of 4 | 2 of 4 | 1 of 4 |
| network the closer to truth, gated | 10 | 9 | 8 | 7 | 6 | 2 | 2 | 1 |

Up follows the user's wet delay error in minutes 5 to 45 (correlation -0.70, slope -2.6). The room for a gain is the
first 45 minutes; the build design for vetting is `DESIGN_user_zwd_prior.md` (a seed row first, an error-state stream
only on data), nothing built.

## 2026-12-05 evening: the seed on the clean controls, its error by geometry, and the wire form

Readers and outputs in `D:/GnssProcessorSupport/gates/user_wet_delay/row_seed/`: `grade_seed_ctl.py`,
`grade_seed_sym.py` (the five bars), `seed_answer.py`, `fit_height.py`, `make_S1h.py`, each with its `_out.txt`. No new
run for this section beyond rows S1x and S1c.

**Rows S1x and S1c** (engine m1205r13, 98 starts each). Each start is its control plus `network.closed_loop.zwd_prior`
"seed" and `zwd_prior_logs` = the logs of the network the control replays (`_rap_orgG_n<day>_24`), sigma at the
loader's 0.009 m (`keydiff_S1xc.txt`). The controls: pcXk (AK0 with `network.phase_colour_state` false, Oregon's control
from 2026-12-05) and pcCo (the tuned colour state, 2.2 mm, 129 s, floor 0). The five bars pass on both. S1x against
pcXk: first lasting hold -0.5 min (48 sooner, 7 later), minutes to 10 cm -1.0 (59 and 5), to 5 cm -0.5, hold share
from minute 60 89.5 to 91.2 %, starts settling above 5 cm 10 to 8. S1c against pcCo: first lasting hold -1.5 min (58
and 1), to 5 cm -1.25, hold share 92.0 to 93.8 %, above 5 cm 5 to 3 (316_18_mcso 14.7 to 1.7 cm, 318_18_mcso 10.7 to
1.2 cm). No added wrong-looking hold; covariance scan 0 of 98 on every side; the users outside the bound (CABL, P381)
byte-identical. The float Up bias at minutes 10 to 60 falls from +42 to +45 mm to +21 to +38 mm. The wet delay's
median z moves positive by about 0.15 to 0.3 from minute 10 with its rms unchanged after minute 30.

**Hour 18: why MCSO and not TDLS or OAKR.** The seed is recomputed in the engine's form (the engine logs only a run-end
line). After the seed the user's wet delay stays within about 2 mm of the seed's error for the hour, so the seed's own
error decides the start.

| start | nearest network stations (distance, height above the user) | seed minus truth | user's wet-delay error at minute 60 without / with | settled without / with |
|---|---|---|---|---|
| 316_18_mcso | STAY 19 km +58 m, WDBN 23 km -13 m, P375 49 km +46 m | -1.5 mm | -16 / 0 mm | 14.7 / 1.7 cm |
| 318_18_mcso | the same | -3.7 mm | 0 / -9 mm | 10.7 / 1.2 cm |
| 316_18_tdls | PKDL 35 km +485 m, GOBS 36 km +595 m, GRAS 38 km +651 m | -8.0 mm | -51 / -15 mm | 11.0 / 9.9 cm |
| 318_18_tdls | the same | -13.3 mm | -56 / -26 mm | 17.0 / 13.7 cm |
| 316_18_oakr | YONC 70 km -289 m, LAPN 76 km +903 m, LCS2 77 km -231 m | -8.3 mm | -63 / -6 mm | 2.7 / 2.5 cm |
| 318_18_oakr | the same | -14.0 mm | -45 / -19 mm | 22.9 / 16.8 cm |

(The without / with columns are pcCo and S1c.) At TDLS and OAKR the seed starts 8 to 14 mm low, the 9 mm sigma holds
it, and the error grows to -15 to -26 mm by minute 60, worth +80 to +120 mm of Up at the measured slope of about -4.

**The seed's error by geometry** (the engine's form, leave-one-out at every network station with a sigma under 20 mm,
hourly from 01:00 to 23:00, days 316 and 318, 2,055 residuals). By the distance of the nearest neighbour:

| nearest neighbour | count | mean mm | rms mm | 95th percentile of the absolute value, mm |
|---|---|---|---|---|
| 25 to 50 km | 870 | -0.6 | 6.8 | 13.1 |
| 50 to 75 km | 1,002 | +1.1 | 8.5 | 15.1 |
| 75 to 110 km | 179 | +3.4 | 12.1 | 24.3 |

No network station has a neighbour inside 25 km. The seed against the truth of record at the 70 seeded user starts:
mean +0.8 mm, rms 7.8 mm, 95th percentile 14.6 mm (MCSO, 19 km: 5.5; UKIA, 74 km: 6.2; COND, 50 km: 8.2 with mean
+3.6; TDLS, 35 km with neighbours 485 to 651 m higher: 8.5; OAKR, 70 km: 10.0). An honest sigma by the nearest
distance is about 7 mm inside 50 km, 9 mm at 50 to 75 km and 12 to 13 mm beyond.

Open, the height term: the network's own leave-one-out shows no excess for reductions downward to the station (weighted
height difference of the neighbours over +300 m: 184 residuals, rms 8.6 mm; fitted coefficient 0.0 mm per km of height
for every downward reduction, 0.7 over 300 m), because its stations seldom sit far below their neighbours. The user
starts do show it (TDLS 8.5 mm rms where the distance gives 7; a coefficient of 6.8 mm per km fitted on the 70 starts),
but a coefficient fitted on the starts it is graded on is not a measurement. It stays a coefficient to be fitted on
independent data, not chosen.

**The starts that settle worse with the seed** (17 for S1c, 18 for S1x at the trace's 0.01 cm): none by more than
0.2 cm, medians +0.04 and +0.02 cm. The largest, 316_12_cond (+0.18 cm) and 318_21_tdls (+0.16 cm), had seeds off by
+14.0 and -10.1 mm (1.6 and 1.1 sigma): the sigma was too tight there, at a cost under 2 mm.

**Row S1h, prepared, not run** (`make_S1h.py`; arms `runs_orgn/_rap_S1h_*`, `keydiff_S1h.txt`). S1h = S1c with
`network.closed_loop.zwd_prior_sigma_m` set per start from the table by the nearest network station's distance: MCSO
(19.1 km), TDLS (35.3 km) and COND (49.6 km) at 0.007 m; OAKR (69.8 km) and UKIA (74.5 km) keep 0.009; CABL and P381
are outside the 75 km bound and keep no seed. No height term, by the fit above. The engine takes the sigma from the
key, one value per run, and every arm is one user at a fixed position, so the row needs no code. It runs on m1205r14
against a same-engine rerun of S1c (`_rap_S1c14_*`, the same arms). The bar, set before the run: the three hour-18
starts above 5 cm in S1c (318_18_oakr, 318_18_tdls, 316_18_tdls) settle lower, and no start of the 98 settles worse
by more than 0.5 cm or loses a lasting hold. Expected from the table: the bar fails at TDLS, whose sigma tightens from
9 to 7 mm on a seed that is low by 8 to 13 mm, and OAKR is unchanged; the table without the height term does not
reach those starts.

**The wire form (sketch for the regional message).** The seed is one part of a regional message whose other part is
the ionosphere (read by gps-user); the two share the station table, the epoch stamp and the issue number.

- Station table, sent once and on change, shared by both parts: issue number, station id, ECEF position (or latitude,
  longitude and ellipsoidal height), tracking flag.
- Per epoch (every 30 s, or every 300 s: the seed reads one epoch at the user's birth and the ten before it for the
  neighbour test): epoch stamp (GPS week and second), issue number of the station table, the troposphere posture
  (a priori model, mapping function, gradients on or off; the user refuses a mismatch), the epoch's fitted height
  slope d (per km, from ln zwd = a + bE + cN + dh over the stations present), and per station: station id, zenith wet
  delay, its sigma.
- The user computes itself: the tangent plane at the stations' centroid, the leave-one-out residual of each candidate
  neighbour at the epoch and the ten before (dropped over 20 mm), the three nearest that pass, each reduced to its own
  height with exp(d (h_user - h_k)), the inverse-squared-distance mean, and the seed's sigma from its nearest
  distance (the table above). No seed when the nearest station is beyond 75 km.
- A user outside the network (CABL, 107.5 km) receives the message and applies nothing, as the engine does today.

## 2026-12-05 evening, addendum: the seed's height term as error propagation, and row S1h redefined

Reader `row_seed/height_prop.py` (output `height_prop_out.txt`); no new run. The previous section's row S1h (sigma by the
nearest distance, no height term) is withdrawn before any run: its failure at TDLS was predicted from the table.

**The slope.** The seed reduces each neighbour with exp(d (h_user - h_k)), d from the epoch's weighted fit of
ln zwd = a + bE + cN + dh. On the hourly fits from 01:00 to 23:00, d is -0.655 per km on day 316 (hour-to-hour standard
deviation 0.084) and -0.552 on day 318 (0.164); between the days at the same hour one day's standard deviation is 0.157.
The fit's own standard error of d is 0.045 formal and 0.074 to 0.082 scaled by its residual scatter (chi-square per degree
of freedom 2 to 3). The slope moves about twice as much as one epoch's fit states.

**Propagation.** One d serves the three neighbours, so the height term is |sum_k w_k red_k (h_user - h_k)| sigma_d (w_k
the normalized inverse-squared-distance weights, red_k the reduced values, heights in km), combined with the distance
table as sqrt(s^2 + term^2). The seed's error over that sigma at the 70 seeded starts:

| set | starts | rms z, distance only | with the fit's standard error | with the spread of d (0.157) |
|---|---|---|---|---|
| all | 70 | 1.02 | 0.98 | 0.91 |
| MCSO | 14 | 0.78 | 0.78 | 0.78 |
| TDLS | 14 | 1.21 | 1.09 | 0.86 |
| COND | 14 | 1.17 | 1.14 | 1.07 |
| UKIA | 14 | 0.68 | 0.68 | 0.68 |
| OAKR | 14 | 1.12 | 1.11 | 1.11 |

At the named starts (z with distance only, the fit, the spread): 316_18_tdls -1.14, -1.00, -0.88; 318_18_tdls -1.90,
-1.79, -1.33; 318_21_tdls -1.44, -1.36, -0.95; 318_18_oakr -1.55 in all three; 316_12_cond +2.00, +1.97, +1.81. The
fit's standard error does not explain TDLS; the measured spread of d brings it to about one sigma and inflates no other
user. OAKR is a distance case, not a height case: its neighbours lie 289 m below, 903 m above and 231 m below it, the
reductions cancel in the weighted sum (term 0.1 to 0.4 mm), and its error belongs to its 70 to 77 km neighbours.
316_12_cond (+14.0 mm, two sigma) is explained by neither term and stays open.

**A limit on the neighbour's height difference instead** (neighbours within 75 km and within the limit, two at the
least): at 300 m, 42 of the 70 starts lose the seed (all of TDLS, OAKR and UKIA); there the unseeded control pcCo settles
at medians of 2.16, 1.73 and 1.33 cm with first holds of 52.5, 52.8 and 50.0 min against 2.01, 1.68 and 1.30 cm and 45.2,
47.8 and 48.0 min seeded. At 500 m, 28 lose it (OAKR, UKIA); TDLS keeps a seed from re-chosen neighbours, still -11.8 mm
at 318_18_tdls. A limit gives back 2 to 7 minutes of first hold where it removes the seed and does not mend 318_18_tdls.

**Row S1h, redefined (prepared, not run; `make_S1h.py`, `keydiff_S1h.txt`, tickets `rows_S1h.txt` and `rows_S1c15.txt`).**
Per seeded start, `network.closed_loop.zwd_prior_sigma_m` = sqrt(s(D)^2 + (lever 0.157)^2), both terms measured on the
network alone: s from the distance table at D, the inverse-squared-distance weighted mean distance of the seed's three
neighbours at the birth epoch; lever as above. Resulting sigmas: MCSO 7.0 mm (D 23.0 km), TDLS 9.1 to 11.1 mm (D 36.2 km,
height term 5.8 to 8.6 mm; 316_18 9.1, 318_18 10.0, 318_21 10.7), COND 9.2 to 9.8 mm (D 52.3 km), OAKR 9.0 to 11.1 mm
(D 73.9 to 74.3 km, so in the 50 to 75 km bin; 318_18_oakr 9.0), UKIA 12.5 to 12.6 mm (D 81.4 km). CABL and P381 stay
outside the 75 km bound with no key. Engine m1205r15, against S1c15 (S1c's arms on the same engine), submitted only after
m1205r15 is declared. The bar, set before the run: no start of the 98 settles worse than its S1c15 control by more than
0.5 cm or loses a lasting hold, and the medians of first lasting hold and settled are not worse than S1c15's; stated, not
required, how far 318_18_oakr and the three TDLS starts move. S1h measures whether the honest sigma costs anything; it
is the sigma the wire sketch carries, and it does not claim hour 18 at TDLS.

### Addendum 2026-12-05 (night): the unseeded user's wet-delay drift at hour 18, a candidate mechanism

Source: the traces of the control pcCo (no seed); scripts `row_seed/drift.py` and `row_seed/drift2.py`, output
`row_seed/drift_out.txt`. Errors are against the truth of record.

The drift. At 316_18_tdls the user's wet delay is +176 mm at 10 min, +229 mm at 20 min and -52 mm at 50 min; at
318_18_tdls it goes from +203 to -56 mm; at OAKR at hour 18 from +146 to -63 mm (316) and from +115 to -45 mm (318). The
float Up moves the other way (slope of the Up error on the wet-delay error -1.9 to -6.1, correlation -0.51 to -0.95), and
68 to 92 % of the wet-delay movement over minutes 10 to 60 falls within 10 minutes after a satellite rises or sets. The
error stays negative until the first lasting hold (130 to 150 min). Hour 15 differs (316_15 one excursion of -240 mm at
10 min, recovered by 25 min; 318_15 within 12 mm; holds at 46 to 48 min). Hour 21 has the same sign, smaller (318_21 -40
to -58 mm over minutes 10 to 35, held at 52 min; 316_21 +36 to -17 to -4 mm).

Two checks, from the same traces, at 316_18_tdls and 318_18_oakr:

1. Restarted or carried. Every satellite that rises in the window (G27, G30, G21, G08) has its L1C ambiguity at the user
   reset at every epoch (consumer event `reset_disc`, the phase-bias discontinuity counter one step per epoch) for 25 to
   33 minutes after it rises: 51 to 67 reset epochs per satellite, post-update ambiguity sd 0.4 to 0.9 m while resetting
   against 0.11 to 0.16 m once carried. The setting satellites (G06, G26, G03) and the high ones (G04, G07, G09, G16) are
   carried. From about minute 20 to minute 80 the low satellites give code only. This agrees with the reading of
   `gates/orgn_iono_user/READ_hour18.md`: under `network.ring_fix.unsettled_steps` the network steps a new riser's
   phase counter at every emission until it settles.
2. The size of the mapping. The mapping in use (NMF) against VMF3 with the GPT3 coefficients of the site and day (the same
   height term on both): slant difference +1.0 to +1.2 mm at 15 degrees, +2.1 to +2.4 mm at 11 degrees, +4.8 to +5.6 mm
   at 7 degrees; by weighted least squares on the user's elevations at minutes 30 and 60, 0.7 to 1.4 mm in Up and 0.5 to
   0.7 mm in the wet delay. The choice between these two mapping functions accounts for about 1 mm of the 11 to 16 cm Up
   and the 4 to 6 cm wet delay. This compares two climatological functions; the error of either against the actual
   atmosphere at these elevations is not bounded here.

Reading. The drift follows the low-elevation rise and set sequence, and with it the risers' restarted ambiguities; the
mapping function is not of the size. The mechanism (the risers' phase withheld at the user while the float height and wet
delay trade along the low-elevation direction) is a candidate, not shown. The test, ordered by the managing session on
2026-12-05: the orgG network re-run with `network.ring_fix.unsettled_steps` off and the hour-18 users replayed on it.
Row S1h's bar is read at the hour-18 starts after that test, and at the other hours as stated.

## 2026-12-05 (night): the Oregon float offsets by site, closed as per-site code effects

Source: the managing session's orders of 2026-12-05 night (test arm pcCw, the site table, the closure). Readers and
outputs in `D:/GnssProcessorSupport/gates/user_wet_delay/row_seed/`: `fork_pcCw.py`, `site_table.py`,
`code_implied.py`, `code_implied_if.py`, each with its `*_out.txt`, all appended to `drift_out.txt`. The managing
session's table by site: `D:/GnssProcessorSupport/gates/manager_tools/out/orgn_float_by_site_2026-12-05.txt`
(tool `orgn_float_by_site.py`). Test arms only, no adoption reading. The float window is minute 10 to the first lasting
hold (at most 120 minutes), epochs without a hold; Up and East are against the truth of record.

The hour-18 thread in short. The candidate mechanism of the addendum above (the risers' restarted ambiguities) was tested
with the network's restart rule off (row N18) and is not the cause of the hour-18 drift. Across the 98 pcCo starts the
mean float Up is +6.3 cm, at hours 06, 09 and 21 as well as at 18. The user's per-satellite code levels on held epochs are
real but do not predict the float Up, and the pooled code profile by elevation predicts the wrong sign; its lowest band
alone gives +0.2 cm (`drift_out.txt`, sections 3 to 4c, 1a and B).

**The fork, pcCw.** pcCw = pcCo with only `filter.measurement_noise.code_std_m` 1.0 (pcCo 0.3), the 98 starts, engine
m1205r15. Licence: 7 pcCo starts rerun on m1205r15 (pcCo15, hour 18 of day 316) are byte-identical to pcCo in both
closed-loop traces, 14 of 14. The criteria set before the run: carried by the code if the mean float Up falls below +3 cm
and the hour means flatten; not carried if it stays within 1 cm of +6.3 cm.

| start hour | pcCo float Up, cm | pcCw float Up, cm |
|---|---|---|
| all (98) | +6.3 | +4.0 |
| 03 | +2.2 | +1.6 |
| 06 | +8.3 | +3.0 |
| 09 | +11.0 | +7.8 |
| 12 | -0.3 | -3.6 |
| 15 | +2.1 | +1.9 |
| 18 | +9.2 | +8.4 |
| 21 | +11.6 | +9.0 |

Neither branch: the mean falls by 2.3 cm, the spread of the seven hour means stays 11.9 to 12.6 cm. On minutes 10 to 40
(every epoch) the mean goes from +6.1 to +3.3 cm. The first lasting hold comes later, median 58.5 against 50.5 minutes
(paired +7.0 minutes, later at 90 of 97 starts).

**Withdrawn.** The pattern by start hour is not a finding: a mean over the seven users of one hour and one day has a
standard error of 3 to 5 cm, and hours 03 and 09 do not repeat between days 316 and 318 (the managing session's count;
section 2 of the hour reading in `drift_out.txt` had said the pattern mostly repeats). The managing session also
withdrew its statement that the float Up has one sign at all seven sites: by site the float means differ in size and in
the share of starts with Up above zero (table below).

**By site** (the managing session's table, East / Up cm, float window, 14 starts per site):

| site | pcCo | pcCw | S1h | RLc | RL20 |
|---|---|---|---|---|---|
| COND | -16.4 / +9.5 | -8.2 / +4.6 | -12.6 / +5.1 | -5.2 / +4.7 | -3.5 / +3.0 |
| MCSO | -13.1 / +9.2 | -7.7 / +6.5 | -12.7 / +6.4 | -4.1 / +5.7 | -3.6 / +5.1 |
| OAKR | -7.2 / +7.0 | -6.8 / +2.7 | -7.8 / +4.4 | -2.2 / +3.1 | -2.7 / +3.2 |
| TDLS | +0.9 / +8.2 | +2.1 / +4.2 | +4.0 / +4.8 | +2.9 / +6.5 | +2.1 / +6.8 |
| UKIA | +5.2 / +3.6 | +1.2 / +4.1 | +4.9 / -0.3 | +3.8 / +4.3 | +3.5 / +4.8 |
| CABL | -2.4 / +5.3 | -1.5 / +4.4 | -2.4 / +5.3 | -2.4 / +5.3 | -2.4 / +5.3 |
| P381 | +1.7 / +1.2 | +1.0 / +1.7 | +1.7 / +1.2 | +1.3 / +0.8 | +1.2 / +0.8 |
| all 98 | -4.5 / +6.3 | -2.8 / +4.0 | -3.5 / +3.9 | -0.8 / +4.4 | -0.8 / +4.1 |

RLc and RL20 are the managing session's rows in which the user applies the network's ionosphere. CABL and P381 get no
seed (outside the 75 km bound), and CABL no network ionosphere. The same quantity elsewhere: the simulator bed +1.1 cm
(se 0.9), the field -1.1 cm (se 0.8, receiver means from -9.9 to +9.4 cm): the estimator has no upward pull of its own.

**The seven users** (RINEX headers, identical on days 316 and 318; antenna entries in `data/static/atx/igs20.atx`):

| user | receiver | antenna, radome | antenna file | nearest three network receivers, km |
|---|---|---|---|---|
| CABL | SEPT POLARX5 5.7.0 | TRM59800.99 SCIT | exact entry (ROBOT; GPS G01 G02) | 107.5, 113.0, 119.7 |
| COND | SEPT POLARX5 5.6.0 | SEPCHOKE_B3E6 SPKE | exact entry (ROBOT) | 49.6, 52.2, 55.8 |
| MCSO | SEPT POLARX5 5.6.0 | SEPCHOKE_B3E6 SPKE | exact entry (ROBOT) | 19.1, 22.9, 48.9 |
| OAKR | TRIMBLE ALLOY 5.44 | TRM115000.00 NONE | exact entry (ROBOT) | 69.8, 76.1, 76.7 |
| P381 | SEPT POLARX5 5.7.0 | TRM59800.80 SCIT | exact entry (COPIED) | 91.7, 97.7, 122.6 |
| TDLS | SEPT POLARX5 5.6.0 | LEIAR25.R4 LEIT | exact entry (ROBOT) | 35.3, 35.5, 38.0 |
| UKIA | SEPT POLARX5 5.6.0 | SEPCHOKE_B3E6 SPKE | exact entry (ROBOT) | 74.5, 81.2, 92.4 |

No fallback can apply. Neither the antenna type (UKIA carries the choke ring of COND and MCSO) nor the distance to the
network (MCSO has the closest neighbours) separates the two sites with the largest offsets.

**The code by sky sector and the shift it implies.** The user's between-satellite post-fit code residual
(`closed_loop_sat_trace.csv`), each epoch's mean removed, by azimuth sector and elevation band (azimuth from the nearest
network station's `network_ionosphere.csv`). In the float window the cells are within 4 cm except three low cells; the
instrument is weak there, since what the float position absorbs never shows in its residual. On held epochs from minute
60 (position within 1 cm) every cell is within 4 cm; at MCSO the east sector reads +1 to +3 cm and the west -2 cm, at COND
the same signs, weaker. Fitted to the range partials (one constant per epoch, weights sin^2 el), the held residuals give
the shift the code alone would pull the position to:

| user | per signal, E / N / U cm | ionosphere-free, E / N / U cm | float East, pcCo, cm |
|---|---|---|---|
| CABL | -0.1 / +0.5 / -4.7 | -2.1 / -0.1 / -0.4 | -2.4 |
| COND | -0.9 / +1.6 / -0.9 | -6.5 / +2.8 / -18.3 | -16.4 |
| MCSO | -1.7 / -1.0 / -1.6 | -8.7 / -3.2 / -22.0 | -13.1 |
| OAKR | -0.2 / +0.5 / -8.7 | -3.1 / -9.2 / -29.4 | -7.2 |
| P381 | +0.6 / +0.6 / -1.7 | -2.3 / -2.0 / +5.5 | +1.7 |
| TDLS | +0.0 / -0.4 / -1.8 | -7.0 / -6.5 / +8.1 | +0.9 |
| UKIA | -0.0 / +0.9 / +2.2 | +0.1 / +8.3 / -4.8 | +5.2 |

The ionosphere-free combination (2.546 C1 - 1.546 C2 of one satellite) is the one a float with free slant ionosphere
rests on; it amplifies the difference of the two codes about three times. Formal standard errors are 0.4 to 0.9 cm in
East and understate the real uncertainty (multipath is correlated over minutes). East does not change when a wet-delay
column is added; Up cannot be read (with that column the fit is ill-conditioned, -133 cm at OAKR).

**Reading and closure.** At COND, MCSO and OAKR the ionosphere-free code implies an East shift of the float's sign, about
half of it, matching pcCw's halving of the float East at COND and MCSO; the East offset leaves when the network's
ionosphere is applied (RLc), so it is the code's directional effect acting through the user's free slant ionosphere.
TDLS and P381 do not follow this pattern. Up falls by a third to a half with the seed (S1h) and by about as much with the
network's ionosphere: it is carried by the free wet delay and the free ionosphere resting on the same code. Closed by the
managing session as: Oregon's float offsets are per site; East at COND, MCSO and OAKR is a directional effect in the
ionosphere-free code, removed by the network's ionosphere; Up is shared between the free wet delay (the seed removes a
third to a half) and the free ionosphere; no antenna-file gap; the pattern by start hour is noise. No remedy is ordered
beyond the two regional pieces already going forward; a per-site code term belongs to the noise table by identity.

## 2026-12-06: row S1r, the seed's sigma rule on the engine

Row S1r = row S1h with the per-start keyed sigma (`zwd_prior_sigma_m`) replaced by the rule of the engine,
`network.closed_loop.zwd_prior_sigma_rule` "distance_height" with Oregon's table (edges 50 and 75 km, s(D) 0.007, 0.009
and 0.0125 m, slope spread 0.157 per km); every other key as S1h (`row_seed/make_S1r.py`, key differences
`keydiff_S1r.txt`: the keyed sigma out at the 70 seeded starts, the four rule keys in at all 98, nothing else). Engine
m1205r17 (round 17, int 42e7742), 98 starts on `runs_orgn/_rap_S1r_*`, exit 0 at 98. Readers `row_seed/grade_S1r_rule.py`,
`grade_S1r_pair.py`, `grade_seed_ctl.py S1h S1r` and `manager_tools/user_int_pairs.py S1r S1h`, each with its output.

**The rule's own record.** The run-start line names the rule and its table at 98 of 98 starts. At the 70 seeded starts
the rule decides at 70 (one rule line each, the run-end count by bin summing to it); at 68 the sigma equals S1h's key to
the 5 decimals the log carries (largest gap 0). The two remaining starts, 316_15_oakr and 318_06_oakr, keep two
neighbours (YONC00USA, LAPN00USA; the third fails the return test) and use 0.00918 and 0.00950 m, the two-neighbour
values computed beforehand (0.009175 and 0.009500 m), where S1h's key was the three-neighbour figure of its helper
(0.00998 and 0.01107 m). Bins at the seeded starts: below 50 km 28 (MCSO, TDLS), 50 to 75 km 28 (COND, OAKR), beyond
75 km 14 (UKIA, counted as extrapolation). Seed value and neighbours equal S1h's seed line at 70 of 70. The 28 starts
without a seed (CABL, P381, outside the bound) carry no seed line, no rule line and a count of 0 in every bin.

**S1r against S1h, paired.** At the 68 starts with equal sigma: first lasting hold, time to 10 cm and to 5 cm, settled
3D and hold share equal at 68; no lasting hold lost or gained; the largest change of `up_m` and `pos_err_3d_m` is 0.1 mm,
the last digit of the trace (58 starts, 409 epochs), from the 5-decimal rounding of S1h's key. The two oakr starts:

| start | first lasting hold, min | t10 / t5, min | settled 3D, cm | largest change of Up | from minute 60 |
|---|---|---|---|---|---|
| 316_15_oakr | 31.0 / 31.0 | 16.0 / 30.5 (equal) | 1.35 / 1.36 | 1.3 mm (minute 30) | 0.2 mm |
| 318_06_oakr | 48.0 / 48.0 | 47.5 / 54.5 (equal) | 1.37 / 1.37 | 6.4 mm (minute 47; 3D 9.4 mm) | 0.8 mm |

Held integers, free of frames: 0 different in 299,197 satellite-epoch-signals over 98 starts (largest departure from an
integer 0.0000 cycle); wrong integers 0 in both rows. The 28 starts without a seed have `closed_loop_trace.csv`
identical byte for byte to S1h and to S1c15 (engine m1205r15), so the engine change from m1205r15 to m1205r17 leaves
these arms unchanged. The first attempt of the second batch ticket shared a log file with the first and failed at the
shell's redirection (file lock) before any engine started; it was run again with a log of its own.

**The managing session's re-count, with its own tools.** First lasting hold equal at 98 of 98 (median 47.8 min in both
rows), none lost or gained; integers 0 different in 299,197 satellite-epoch-signals; every compared file identical byte
for byte at the 28 starts without a seed (`manager_tools/row_identity.py S1h S1r`), the 70 seeded starts differing in the
traces as stated; the engine's line at 316_15_oakr: sigma 0.00918 m = hypot(s(D) 0.00900 m at 72.65 km (bin 1), lever x
slope spread 0.00178 m).

**Reading.** The rule drives end to end and reproduces the keyed form wherever the helper and the engine kept the same
neighbours; where the engine keeps two, the rule follows the engine's own neighbours, as it should. Accepted as built by
the managing session (default off). It belongs to the regional pair (plane ionosphere and wet-delay seed), which is not
an arming question before a regional wire message exists. On the later list: the height slope is fitted with the
stations the neighbour test rejects; refitting without them would be the consistent choice for the value and the sigma
alike (the unit test's case: one 22.5 mm outlier moves the slope from -0.339 to -0.442 per km; without the outlier -0.346).
