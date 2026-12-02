# IOS: how well the network's slant ionosphere predicts a user's, and a same-epoch sigma for it

**STATUS**

- **id:** IOS
- **topic:** user-ar
- **status:** open
- **summary:** Pre-registered 2026-12-02 at the managing session's order (the author's "Yes, ionosphere next"):
  replay of the GPS-only lineage's reference networks, no engine change. It replaces card IOF's weights (tables from
  other days, ruled out since 2026-12-01) with a statistic, a null distribution and a level. Results 2026-12-02
  (section 6):
  - the site pair's own noise is 2 to 6 mm;
  - a plane over the regional sites predicts a receiver inside the network at 3.8 cm robust sd (WTZZ00DEU's case 3.0
    to 5.6 cm by day), and one outside the hull at 5 to 7.6 cm;
  - a sigma formed from the same epoch (pooled robust scale of the plane residuals, Student's t with the held-link
    monitor's degrees of freedom) meets the calibration bar on all five days at both cuts: conservative inside the
    hull, too small 275 to 300 km outside it;
  - the form for the user side is in section 6.9.
- **dates:** 2026-12-02 (pre-registration; results, section 6).
- **knobs / posture:** none. The networks are the lineage's reference posture (card GOR3).
- **code:** none in the engine. Readers in `D:\GnssProcessorSupport\gates\iono_sigma\`.
- **run dirs:** read only: `D:\GnssProcessorSupport\runs_gps\_rap_wd_n<doy>_24` (days 143 to 147, 24 h) and
  `_rap_sfc_n<doy>_6` (the 6 h reference networks of card GOR3).
- **source:** the managing session's order of 2026-12-02 12:55; card [IOF](IOF-USER-IONOSPHERE-FROM-NETWORK.md)
  (the user with the network's ionosphere, stage 1); the author's ruling of 2026-12-01 (tests work for a new station
  and in real time, nothing learned from past runs, a robust statistical method with a fallback for gross errors at a
  cold start).

**Outcome.** Open. Inside the WTZZ00DEU cluster the network's slant ionosphere predicts a user 120 to 200 km from
the nearest site at about 4 cm robust sd (95 % within 10 to 15 cm). That sits between the 5 and 10 cm points of the
user-side scale; a user at a network site is at 0.2 to 0.3 cm. The sigma formed from the same epoch (S2) meets the
pre-registered bar on each day at 30 and 15 degrees, with no number from another day. It is too small for a user 275
to 300 km outside the network. A float network widens it rather than breaking it.

> Results are appended TO THIS FILE, below the text.

---

## 1. Question

The user's first fix waits for the float solution's own evidence. A known ionosphere shortens that wait by an amount
that depends on how well it is known: the gps-user worker measures on the simulator what a known ionosphere at 2, 5,
10 and 30 cm buys the first fix. This card measures where on that scale the network's slant ionosphere sits for a user
inside the network, and gives the user side a sigma formed from the same epoch, without tables measured on other days.

## 2. Data

- **Networks.** The 24 h runs `_rap_wd_n<doy>_24`, 2026 days 143 to 147 (card GOR3, section of the whole-day check: the
  GPS-only files with the held-link monitor off). Their `network_ionosphere.csv` is identical to the 6 h reference
  networks `_rap_sfc_n<doy>_6` over the first 200,000 lines on days 143 and 145; the readers check the whole first 6 h
  on every day before using the 24 h runs, and fall back to the 6 h runs where they differ.
- **Quantity.** `iono_total_m`: the absolute slant delay on GPS L1 per link (station, satellite) and epoch.
- **Stations.** The cluster of card IOF: WTZR00DEU and WTZS00DEU at the site (68 m apart, separate antennas), and
  GOPE00CZE, GOP600CZE, GRAZ00AUT, LEIJ00DEU, FFMJ00DEU, POTS00DEU, PTBB00DEU, WROC00POL and BOR100POL at 162 to 457 km.
  WTZZ00DEU is a held-out user and has no trace.
- **Integer links.** As card IOF section 3: a link is integer at an epoch when the ring fix holds or decides it for
  the pair G L1C/L2W (`network_ring_fix.csv`), or the chain pins it on both bands of the pair
  (`network_chain_edges.csv`, a pin target).
- **Cut.** Both links of a between-satellite difference at 30 degrees or more at the network receiver (card IOF
  section 10, the author's ruling); every table is repeated at 15 degrees.

## 3. Measures

Everything is a between-satellite difference within GPS, so receiver terms cancel.

1. **Site pair.** d_s = (I_WTZR,s - I_WTZS,s) minus the epoch's median over the common satellites (3 or more): the
   network ionosphere's own noise at one site, with no interpolation. Tables by elevation, by integer state (both
   links integer, one, none), per day.
2. **Leave-one-out plane.** For a target station k (each of the eleven in turn) and an epoch: the reference satellite
   r is the one integer at k with the most integer stations among the others (ties to the higher elevation). For every
   other satellite s integer at k, the stations J (the cluster less k and less any station within 1 km of k, so WTZR is
   predicted without WTZS) with s and r both integer and above the cut give y_j = I_j,s - I_j,r. A plane
   y = a + b e + c n in east and north (km, local frame at k) is fitted by least squares when J has 4 or more
   stations; the prediction is y_hat_k = x_k^T beta, the error e = y_hat_k - (I_k,s - I_k,r). Tables against the
   distance from k to the nearest station of J and to J's centroid, inside or outside J's hull, elevation, number of
   stations, per day and per hour, quiet against disturbed.
3. **Same-epoch sigma.** Two forms, both from the epoch alone (the degrees of freedom may pool the trailing 10
   epochs of the same run, as the held-link monitor does; nothing from another day or another run):
   - **S1, per-satellite prediction interval.** s_s^2 = RSS / (n_J - 3) of satellite s's own plane;
     z = e / (s_s sqrt(1 + h_k)), h_k = x_k^T (A^T A)^-1 x_k; null t(n_J - 3), exact for independent equal-variance
     normal errors on a true plane.
   - **S2, pooled robust scale.** The standardized residuals u_j = r_j / sqrt(1 - h_jj) of every plane of that
     target at that epoch; scale s_hat = 1.4826 median |u - median u|, per elevation band of the satellite when the
     band has 20 or more residuals, else all bands; z = e / (s_hat sqrt(1 + h_k)); null t(nu) with nu fitted from the
     cross-section's 95 % to 50 % quantile ratio over the trailing 10 epochs (the held-link monitor's routine), floor 3.
   - **Site-pair form.** For a user at the site the scale is the site pair's own cross-section at the epoch (S2 on
     the d_s of the epoch, leave-one-satellite-out for the calibration).
   - **The sigma handed to the user** is the prediction's standard deviation, s_hat sqrt(1 + h_k) sqrt(nu / (nu - 2)),
     with the row's release test at |z| > t(nu; 1 - alpha/2).
4. **Where it fails.** Rows with |z| above the critical value at alpha = 1e-3, grouped into episodes (target,
   satellite, consecutive epochs), with the network's flags at that time: the integer state of the link and the
   reference at k and in J, and the events of `network_events.csv` within two epochs (release, rehost, hold, slip
   latch, geometry-free jump, re-entry, arc resume).
5. **Cold start.** The first epoch of a satellite at the target (no history needed by S1 or S2), planes over 4 and 5
   stations, and a network with no integer link yet: the first hour of each 24 h run with the integer filter off.

**Quiet and disturbed.** A descriptive index per epoch, never a weight: the median over the cluster's integer links
above the cut of |I(t) - I(t - 30 s)|. Hours whose median index lies above the 90th percentile of the five days are
called disturbed.

## 4. Bar for calibration (fixed before the readers ran)

A form is called calibrated when, on each of the five days, at the 30 degree cut:
- the exceedance rate of |z| over the null's critical value is within a factor of 2 of the nominal rate at
  p = 0.01, and within a factor of 3 at p = 0.001;
- the median |z| over the null's 75 % point lies within 0.8 to 1.25.

A form that fails is reported as measured, with the factor by which its sigma would need to grow; no factor measured on
these days becomes a constant of the form.

## 5. Out

The tables with their file paths, the form ready for the user side (statistic, null distribution, level), and the
failure list.

---

## 6. Results (2026-12-02)

Readers and outputs in `D:\GnssProcessorSupport\gates\iono_sigma\`:
- `ios_load.py`: the cluster's links with their integer state, one cache per day (`cache/n<doy>.pkl`, check in
  `load_check.txt`);
- `ios_rows.py <cut> <int|all>`: one row per site-pair value and per plane prediction (`rows_<cut>_<filter>.pkl`);
- `ios_tables.py <cut> <int|all>`: measures 1, 2, 3 and 5 (`tables_<cut>_<filter>.txt`; the per-row statistics of
  every form in `calib_<cut>_<filter>.csv`);
- `ios_fail.py 30`: the quiet and disturbed hours and the failure list (`fail_30.txt`, `episodes_30.csv`,
  `hours_30.csv`).

Every headline number below is a line of those files. Python 3.14 with numpy and pandas; the Student t quantiles are
the held-link monitor's own routine (`gates/gf_burst/e12/e1d147_level.py`).

### 6.1 Data check

Over the first 6 h, the 24 h runs' slant ionosphere of the cluster is identical to the 6 h reference networks
`_rap_sfc_n<doy>_6` on all five days, row for row (63,150 to 64,278 rows a day; `load_check.txt`). About 87 % of the
cluster's link-epochs are integer: held 168,000 to 171,000 a day, chain pins 43,000 to 45,000, decided about 600,
float 31,000 to 34,000.

### 6.2 Change after the first numbers, before the final tables

The pre-registration counted stations. In the first pass, co-located stations (GOPE00CZE with GOP600CZE, WTZR00DEU with
WTZS00DEU) entered a plane as separate points. A plane over five stations at three sites, extrapolated 300 km to
GRAZ00AUT, gave errors of 2.4 to 2.7 m against values that agree to 0.4 m across the cluster (day 144, G27 at 11:45 and
G24 at 02:52). The final tables use one point per site: stations within 1 km are averaged, and a plane needs 4 or more
sites. The degrees of freedom of S1 become n_sites - 3. The first pass is kept in `v1/`; its S2 failed the bar
(3.6 times nominal at p = 0.001). A third form was added after the first numbers: S3, S2 with the scale of the edge
sites for a target outside the hull. S3 calibrates worse than S2 (outside the hull 1.63 times nominal at p = 0.01
against 1.35) and is not used.

### 6.3 Measure 1: the site pair (no interpolation)

WTZR00DEU less WTZS00DEU, between-satellite, both links integer (`tables_30_int.txt`, `tables_15_int.txt`), in cm:

| Elevation (deg) | 15-20 | 20-25 | 25-30 | 30-40 | 40-50 | 50-60 | 60-90 |
|---|---|---|---|---|---|---|---|
| Robust sd | 0.59 | 0.60 | 0.45 | 0.28 | 0.24 | 0.16 | 0.16 |
| 95 % of the absolute value | 1.26 | 1.32 | 0.88 | 0.74 | 0.56 | 0.43 | 0.45 |

Per day at the 30 degree cut: robust sd 0.20 to 0.21 cm, 99 % below 0.80 to 0.83 cm. The noise of the network's own
values at one site is therefore 2 to 6 mm. When neither link is integer (`tables_30_all.txt`), the pair disagrees by a
robust sd of 1.3 to 4.6 cm, RMS 3 to 9 cm. No satellite carries a site term: the largest mean over a day is
-0.22 cm (G19, days 143 and 144; `fail_30.txt`). Card IOF's 1.07 cm on G25 was measured in the user's own slant states
on the GPS + Galileo lineage. It does not appear in this network's site pair.

### 6.4 Measure 2: the leave-one-out plane

Prediction less the target's own between-satellite value, 30 degree cut, integer links (`tables_30_int.txt`):

| Target class | Rows | Robust sd (cm) | 68 % / 95 % of the absolute error (cm) |
|---|---|---|---|
| Inside the hull of its sites | 252,630 | 3.77 | 3.92 / 9.92 |
| Outside the hull | 326,792 | 4.98 | 5.27 / 13.85 |
| Nearest site 124 to 200 km | 459,191 | 3.88 to 3.96 | 4.04 to 4.12 / 9.63 to 10.43 |
| Nearest site 275 to 302 km (FFMJ00DEU, GRAZ00AUT) | 105,905 | 6.54, 7.55 | 6.85, 7.79 / 16.67, 19.47 |

- **The user's case**, WTZR00DEU predicted from the nine regional receivers (the plane of card IOF's weighted
  variant; WTZZ00DEU is 1.6 m from WTZR00DEU). Robust sd by day (143 to 147): 5.62, 4.96, 4.24, 3.02, 3.62 cm. 95 % of
  the absolute error: 15.2, 12.2, 10.5, 6.7, 9.0 cm.
- **Elevation.** Robust sd 3.41 cm at 60 to 90 degrees, 4.97 cm at 30 to 40 degrees, and 6.28 to 6.83 cm at 15 to
  25 degrees at the 15 degree cut.
- **Quiet and disturbed hours** (`fail_30.txt`). Robust sd 4.26 cm in quiet hours and 5.53 cm in disturbed hours.
  The days are geomagnetically quiet; the disturbed hours (index above 13.5 mm per 30 s) are the daytime peaks around
  08 and 11 UT. Day 146 is the quietest (3.16 cm), day 144 the most disturbed (5.45 cm).
- **A lower cut.** At 15 degrees there are 50 % more rows (872,194 against 579,422). The error of the WTZR case grows
  by 0.1 to 0.6 cm a day, because links below 30 degrees enter both the planes and the target.

### 6.5 Measure 3: the same-epoch sigma

Exceedance rates over nominal at p = 0.01 and p = 0.001, and the median |z| over the null's 75 % point
(`tables_30_int.txt`, `tables_15_int.txt`):

| Form, cut | Median ratio, per day | p = 0.01, per day | p = 0.001, per day |
|---|---|---|---|
| S1 (per-satellite prediction interval, t(n_sites - 3)), 30 deg | 1.01 to 1.05 | 1.18 to 1.53 | 1.21 to 2.16 |
| S2 (pooled robust scale, t(nu)), 30 deg | 0.98 to 1.04 | 0.77 to 1.08 | 1.34 to 2.42 |
| S1, 15 deg | 1.02 to 1.05 | 1.23 to 1.54 | 1.15 to 2.42 |
| S2, 15 deg | 0.98 to 1.03 | 0.98 to 1.43 | 1.51 to 2.95 |

**Both forms meet the bar of section 4 on each of the five days at both cuts.** Where the bar holds and where it
strains, S2 at 30 degrees:
- **Inside the hull:** 0.48 times nominal at p = 0.01, 0.63 times at p = 0.001 (conservative). Outside the hull: 1.35
  and 2.77 times. FFMJ00DEU and GRAZ00AUT alone: 2.65 to 2.77 and 5.50 to 7.30 times. The plane's residuals do not
  carry the error of an extrapolation 275 to 300 km beyond the last site.
- **The user's case** (WTZR00DEU): median ratio 1.00, 0.77 times at p = 0.01, 1.19 times at p = 0.001.
- **Elevation:** 1.40 times at p = 0.01 at 30 to 40 degrees, 0.38 times at 60 to 90 degrees. At the 15 degree cut,
  2.14 to 2.92 times below 25 degrees. The elevation band of the scale does not take up the whole dependence.
- **Disturbed hours:** 0.87 times at p = 0.01, 1.58 at p = 0.001; the sigma grows with the disturbance (median 7.45 cm
  against 5.73 cm in quiet hours).
- **Few sites:** 4 sites 1.60 and 1.59 times, 5 sites 2.00 and 4.95 times.

**The sigma** (S2, `tables_30_int.txt`). Inside the hull: median 5.39 cm, 10 to 90 % from 2.95 to 9.98 cm, RMS of
error over sigma 0.84. For the user's case: median 5.65 cm, 10 to 90 % from 3.04 to 10.27 cm; by day 6.15, 6.83, 5.62,
4.12, 5.71 cm. nu stays at its floor of 3 in most epochs (heavy tails across the cross-section), which makes the
standard deviation sqrt(3) times the t scale: conservative as a Gaussian weight in the core of the distribution.

**S1 against S2.** S1 has an exact null and needs no history, but with 4 or 5 sites its degrees of freedom are 1 or 2.
t(1) and t(2) have no finite variance, so S1 gives a test and no weight. S2 pools the epoch's satellites and keeps
nu at 3 or more, so it gives both.

**The site-pair form.** The pair's MAD over the other satellites of one epoch (6 to 8 values) is too small a sample: 7.2
times nominal at p = 0.01. Pooled over the trailing 10 epochs (5 minutes, the current epoch less the satellite) it is
calibrated in the core (median ratio 1.01 to 1.03) and conservative in the tail at 30 degrees (0.56 and 0.17 times). At
15 degrees it gives 1.12 and 1.93 times.

### 6.6 Measure 5: cold start

- **First epoch of a satellite at the target** (`tables_30_int.txt`): S2 median ratio 1.18, 1.60 times nominal at
  p = 0.01 and 2.96 at p = 0.001. First 10 minutes: 1.19 and 1.92 times.

The rest from `tables_30_all.txt`, every link whether integer or not:
- **The network's first hour** (few integer links). The plane's error is 8.9 to 13.6 cm robust sd. S2 stays calibrated
  (median ratio 1.01 to 1.08, tails at or below nominal), because the scale is formed from the same float
  cross-section.
- **Float links in J** (after the first hour, the target's links integer, some of J's float): S2 0.69 times at
  p = 0.01. A float link widens the epoch's scale rather than breaking the calibration.
- **A float link at the target** (rows with the target's own value float) is not a prediction error: the reference
  value is wrong there (9 to 79 times nominal). The integer filter keeps such rows out of every table above.

### 6.7 Measure 4: where it fails

`fail_30.txt`, `episodes_30.csv`. Rows over the S2 critical value at alpha = 1e-3: 1,061 of 578,729 (1.83 per mille,
nominal 1). They group into 398 episodes.
- **Where:** FFMJ00DEU (384 epochs) and GRAZ00AUT (293), the two targets 275 to 302 km outside the hull, hold 64 % of
  the epochs. WTZR00DEU and WTZS00DEU have 65 and 63 epochs of about 55,000 each (1.2 per mille). The median elevation
  of a failing episode is 42 degrees; 42 % are below 40 degrees.
- **Size:** the largest errors are 28 to 64 cm on single satellites against sigmas of 4 to 12 cm, almost all at
  GRAZ00AUT and FFMJ00DEU. Examples: day 143 GRAZ00AUT G23 at 08:00 to 08:06, up to 58.9 cm; day 144 FFMJ00DEU G05 at
  19:26 to 19:31, up to 48.7 cm. The worst at WTZR00DEU: day 143 G09 at 19:32:30 to 19:35, up to 26.6 cm against a
  sigma of 6.6 cm, at 34 degrees.
- **Network flags:** 37 of the 398 episodes have an event at the target's link or its reference satellite within 60 s,
  and the most frequent is the block-Baarda outlier, e.g. GRAZ00AUT G16 and G23 at 08:05 on day 143, and WTZR00DEU's
  reference G30 at 19:35 on day 143. No episode coincides with a rehost or a release at the target. Day 144 FFMJ00DEU
  G11 (18:56 to 19:02) has 25 events in J and a rehost of its reference G07 at 19:04.
- **Reference satellite:** 32 episodes carry its signature (half or more of the target's other satellites fail in the
  same epochs).
- **Card IOF's single-satellite steps** of 11 to 18 cm in the user's own slant states have no counterpart in the
  network's values at WTZR00DEU beyond the 65 epochs listed.

### 6.8 Where the network's ionosphere sits on the user-side scale

On the scale of 2, 5, 10 and 30 cm that the gps-user worker measures on the simulator:
- **At the site** (a network receiver within 100 m, both links integer): 0.2 to 0.3 cm at 30 degrees or more, and 0.6
  cm at 15 to 25 degrees. Below the 2 cm point.
- **Inside the network, 120 to 200 km from the nearest site** (the WTZZ00DEU case): robust sd 3.0 to 5.6 cm by day,
  95 % within 6.7 to 15.2 cm, same-epoch sigma median 5.7 cm. Between the 5 and 10 cm points.
- **Outside the network by 275 to 300 km:** robust sd 6.5 to 7.6 cm, 95 % within 17 to 19 cm. Toward the 10 cm point,
  with a sigma that is too small there (section 6.5).
- **A network without integers yet** (its first hour): 9 to 14 cm. Between the 10 and 30 cm points.

### 6.9 The form handed to the user side

At epoch t, for the user at position x_u:
1. **Network values.** Links with both of their integers held, decided or pinned, at or above the cut at the network
   receiver. Per satellite s and reference r: y_j = I_j,s - I_j,r, averaged over the stations of one site (within
   1 km). A satellite needs 4 or more sites.
2. **Plane and prediction.** Per satellite, the least-squares plane in east and north. The prediction y_hat_u, the
   user's leverage h_u = x_u^T (A^T A)^-1 x_u (x_u = (1, e_u, n_u)), the residuals r_j and the leverages h_jj.
3. **Scale.** u_j = r_j / sqrt(1 - h_jj) over every satellite's plane of the epoch. MAD = median |u - median u|, per
   elevation band of the satellite when the band has 20 or more values, else over all.
4. **Degrees of freedom.** nu from the pooled v = |u - median| / MAD of the trailing 10 epochs: the 95 % to 50 %
   quantile ratio, the fit point at 200 values, nu = 3 below 100 values, floor 3. This is the held-link monitor's
   routine; nothing is taken from another day.
5. **Weight.** sigma_u = MAD sqrt(1 + h_u) / t(nu; 0.75) * sqrt(nu / (nu - 2)).
6. **Test.** Statistic v = |y_user - y_hat_u| / (MAD sqrt(1 + h_u)) on the user's between-satellite state; null: |t(nu)|
   in units of its own 75 % point; level alpha = 1e-3; release at v > t(nu; 1 - alpha/2) / t(nu; 0.75). At the user
   the state's own variance adds to the denominator: replace MAD^2 (1 + h_u) by MAD^2 (1 + h_u) + t(nu; 0.75)^2 H P H^T.
   This addition is not measured here.

Scope:
- **Measured:** inside the hull of the sites. Outside it the sigma is too small (section 6.5). A user outside the hull
  needs either a measured extrapolation form or no ionosphere rows. No factor from these days is proposed.
- **Cold start:** the scale comes from the same epoch, so a float network or a satellite's first epoch gives a wider
  sigma rather than a wrong one (section 6.6). A satellite with fewer than 4 sites, or a reference without integers,
  gives no row.
- **Site pair:** for a user at a network site, the weight is the pair's MAD pooled over 5 minutes, with nu from the
  same pool (section 6.5).

Nothing in the engine changed, nothing was armed, merged or pushed.
