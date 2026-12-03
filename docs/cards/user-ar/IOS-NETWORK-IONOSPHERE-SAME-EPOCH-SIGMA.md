# IOS: how well the network's slant ionosphere predicts a user's, and a same-epoch sigma for it

**STATUS**

- **id:** IOS
- **topic:** user-ar
- **status:** open
- **summary:** Pre-registered 2026-12-02 at the managing session's order (the author's "Yes, ionosphere next"); it
  replaces card IOF's weights (tables from other days, ruled out since 2026-12-01) with a statistic, a null
  distribution and a level. Results 2026-12-02 (sections 6 and 7):
  - the site pair's own noise is 2 to 6 mm;
  - a plane over the regional sites predicts a receiver inside the network at 3.8 cm robust sd (WTZZ00DEU's case 3.0
    to 5.6 cm by day), and one outside the hull at 5 to 7.6 cm;
  - the sigma is each satellite's own prediction interval from the same epoch (S1: residual scale of its plane,
    Student's t with n_sites - 3), within the calibration bar on all five days at both cuts. Section 6's pooled form
    passed only through a defect in the offline degrees of freedom (section 7.1) and is not used;
  - built default off as `network.closed_loop.iono_file_sigma_form` = epoch (section 7.2). The engine equals the
    offline reader on a unit case and on measure-only runs at WTZZ00DEU, and is identical when off (section 7.3).
  - the plane's tail in the applied runs (section 8): per row within its own t null; the blocks on G12, G28 and G29
    are a persistent plane error at dawn (structure between the sites), and the null fails across epochs because the
    row is re-applied every 30 s (level error autocorrelation 0.99 at one epoch). The run-end count against its
    expected value is accepted, not built.
  - four noise forms compared offline over passes (section 9): rows every epoch fail (RMS z 6.5 at 30 minutes); the
    level once is calibrated at 5.2 cm; the error as a Gauss-Markov state with its correlation time from the sites'
    residuals in the run is calibrated (RMS z 0.95) at 3.8 cm. Chosen 21:05; built under card
    [IOG](IOG-IONO-ROW-GAUSS-MARKOV-ERROR.md).
- **dates:** 2026-12-02 (pre-registration; results, section 6; correction and the engine form, section 7; the plane's tail, section 8; four noise forms offline, section 9).
- **knobs / posture:** `network.closed_loop.iono_file_sigma_form` (default table, ledger UNVALIDATED, section 7.2). The networks are the lineage's reference posture (card GOR3).
- **code:** branch `user/iono-sigma-2026-12-02` (from 9b33eac): `realtime/NetworkIonoSameEpoch`, `NetworkIonoConstraint::corrections`, suite `NetworkIonoSameEpoch`. Readers in `D:\GnssProcessorSupport\gates\iono_sigma\`.
- **run dirs:** read only: `D:\GnssProcessorSupport\runs_gps\_rap_wd_n<doy>_24` (days 143 to 147, 24 h) and
  `_rap_sfc_n<doy>_6` (the 6 h reference networks of card GOR3).
- **source:** the managing session's order of 2026-12-02 12:55; card [IOF](IOF-USER-IONOSPHERE-FROM-NETWORK.md)
  (the user with the network's ionosphere, stage 1); the author's ruling of 2026-12-01 (tests work for a new station
  and in real time, nothing learned from past runs, a robust statistical method with a fallback for gross errors at a
  cold start).

**Outcome.** Open. Inside the WTZZ00DEU cluster the network's slant ionosphere predicts a user 120 to 200 km from
the nearest site at about 4 cm robust sd (95 % within 10 to 15 cm). That lies between the 5 and 10 cm points of the
user-side scale; a user at a network site is at 0.2 to 0.3 cm. Each satellite's own prediction interval from the
same epoch meets the pre-registered bar on every day at 30 and 15 degrees, with no number from another day. It is built
default off, the engine equals the offline reader. At WTZZ00DEU it cuts the time to 10 cm from 30.5 to 22.0 min
(card GL5U2). Its plane rows fail only across epochs: a persistent dawn error re-applied every 30 s (section 8).
Carried as a Gauss-Markov state, with its correlation time measured in the run, the same rows are calibrated
over passes and keep 3.8 cm at 30 minutes (section 9; chosen, built under card IOG).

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

---

## 7. Correction, and the form in the engine (2026-12-02, afternoon)

The managing session accepted section 6 at 13:25 and ordered the form of section 6.9 built in the engine, default off
(`realtime/NetworkIonoConstraint`), with a bar that needs no tuned number: the engine must equal the offline reader.
The comparison found a defect in the offline reader. This section corrects sections 6.5 to 6.9 and records the
form as built. The text of section 6 stands as written; where it is superseded, this section says so.

### 7.1 The defect: the degrees of freedom of the offline reader

`ios_tables.py` turned the cross-section's quantile ratio into nu through a grid of nu from 1 to 1e4. A ratio
lighter than t(1e4) fell outside the grid and was given nu = 1, and so the floor 3. The held-link monitor's routine
(`StudentT::nuFromQuantileRatio`, `e1d147_level.nu_from_ratio`) gives the normal (nu = 1e6) for a ratio at or below
the normal's (2.906). On 52 % of the epochs of the WTZZ case the pooled residuals are that light. The engine and an
independent mirror of it (section 7.3) agree on the pool and the ratio at every epoch; the offline nu differed only
by the grid. The grid now runs to 1e6 with the normal at its end (2,000 points). The first outputs are kept in
`v2_nu3/` of the readers' folder.

Recomputed (`tables_30_int.txt`, `tables_15_int.txt`, `nu3_variant_30_15.txt`), exceedance over nominal at
p = 0.01 and 0.001, per day:

| Form, cut | p = 0.01 | p = 0.001 | Bar |
|---|---|---|---|
| S2 with nu from the routine (section 6.9), 30 deg | 1.72 to 2.20 | 3.93 to 7.01 | not met |
| S2 with nu from the routine, 15 deg | 1.64 to 2.08 | 4.39 to 6.16 | not met |
| S2 with nu fixed at 3, 30 deg | 0.22 to 0.44 | 0.00 to 0.22 | not met (too wide) |
| S1, the per-satellite prediction interval, 30 deg | 1.18 to 1.53 | 1.21 to 2.16 | met |
| S1, 15 deg | 1.23 to 1.54 | 1.15 to 2.42 | met |

S1 has no estimated degrees of freedom and is unchanged from section 6.5. The pooled residuals' tail is lighter
than the tail of the prediction errors, so a nu estimated from the residuals is too high for the predictions; a fixed
nu of 3 is too low. **S1 is the form that meets the bar, and it replaces S2.** Its details at 30 degrees:
- **Inside the hull:** 0.70 times nominal at p = 0.01, 0.82 at 0.001 (at 15 degrees 0.72 and 0.94).
- **The user's case** (WTZR00DEU): 0.97 and 1.34 (at 15 degrees 1.01 and 1.52).
- **Outside the hull:** 1.85 and 2.22.
- **Four and five sites:** 1.11 and 0.97, 1.19 and 0.85. The test holds there, but t(1) and t(2) have no finite
  variance, so they give no weight.
- **The first epoch of a satellite at the target:** 2.66 and 4.05 (1,728 rows), the one place S1 strains.
- **The weight** sigma = s sqrt(1 + h_u) sqrt(nu / (nu - 2)), finite from 6 sites (96.7 % of the rows; 96.3 % at
  WTZR00DEU; `s1_weight_30.txt`): inside the hull median 4.82 cm (10 to 90 % 2.37 to 10.02 cm), RMS of error over
  sigma 0.93; WTZR00DEU median 4.91 cm, RMS 1.01; outside the hull 5.73 cm, RMS 1.15.

What stands of section 6:
- **Sections 6.3 and 6.4** stand (no degrees of freedom in them).
- **Section 6.5:** the S1 rows and the site-pair numbers stand; the S2 rows, the S2 bar verdict and the S2 sigma are
  superseded by the table above.
- **Section 6.6:** the cold-start statements about S2 are superseded.
- **Section 6.7:** the failure list is replaced by S1's in section 7.4.
- **Section 6.8:** the position on the user-side scale stands; the sigma of the WTZZ case is 4.9 cm (S1), not 5.7 cm.
- **Section 6.9:** replaced by section 7.2.

**The site pair as the engine defines it** (`ios_pair_engine_calib.py`, `pair_engine_calib.txt`; the pool of the
previous epochs within 5 minutes and this epoch's other satellites, nu from the whole pool). The pool holds about 70
values, under the routine's 100, so nu is always 3. Median ratio 1.03 to 1.05; p = 0.01 0.59 to 0.79 times nominal;
p = 0.001 0.00 to 0.36. The pair is calibrated in the core and too wide in the tail: the bar is not met on the
conservative side at p = 0.001. Its sigma is wider than its scatter by about 1.5. For a quantity of 2 to 6 mm this
costs the user little, and no factor from these days is applied.

### 7.2 The form as built

`network.closed_loop.iono_file_sigma_form` = `table` (default: card IOF's tables, unchanged) or `epoch`
(`realtime/NetworkIonoSameEpoch.{hpp,cpp}`, called from `NetworkIonoConstraint::corrections`). Ledger row
UNVALIDATED. Plain functions and constants; the pair's pool is the constraint owner's run state.

**Plane** (a user inside a network of receivers), at each epoch, per satellite s against the plane reference r:
1. Links whose integers the network holds, at or above the cut at the network receiver. Stations within 1 km are one
   site (y = I_s - I_r averaged over its stations).
2. The least-squares plane over the satellite's n sites (n at least 6); the correction is the prediction at the
   user, with leverage h_u.
3. **Statistic:** the prediction error over s sqrt(1 + h_u), s^2 = RSS / (n - 3) of that satellite's own plane.
   **Null distribution:** Student's t with n - 3 degrees of freedom. **Level:** alpha = 1e-3.
4. **Weight:** sigma = s sqrt(1 + h_u) sqrt(nu / (nu - 2)).
5. **No row** for a user outside the hull of the satellite's sites, for a satellite with fewer than 6 sites, or where
   its sites suffice only without the reference's integers. Each is counted per satellite-epoch at run end.

**Pair** (a user at a network site): the two receivers' difference pooled over 5 minutes, 20 values or more; MAD,
nu from the pool (3), the satellite left out where the receivers disagree beyond t(nu; 1 - alpha / 2) / t(nu; 0.75)
MADs; sigma MAD / t(nu; 0.75) sqrt(nu / (nu - 2)).

**The test at the user.** The user's between-satellite slant states carry the constant of the pivot's stint, which
the existing test of card IOF removes by centring u_s = c_s - x_s on the median over the held satellites. The
same-epoch form keeps that centring and replaces the bound by t(nu_s; 1 - alpha / 2) sqrt(scale_s^2 + P_ss + V_m),
scale_s the correction's t scale, P_ss the user's own slant variance and V_m the centre's own variance from
scale^2 + P. **The user's own variance in this denominator is implemented as written in section 6.9 and not
measured.**

**The test as an event at both edges** (standing invariant 7):
- **Decoupling edge.** A satellite whose row fails the test is released. The event line `IONOF ... release G.. innovation
  +x m (bound y m), refloat` gives the satellite and the statistic (innovation and bound). The run end counts releases
  by cause and refloats. Its slant variance is reset to the initial value (refloat), because its state and the
  correction conflict.
- **While released.** No network ionosphere reaches that satellite. Its slant state moves with the user's own
  observations and its process noise only. After the refloat the state starts from its initial variance, so the
  conflicting correction leaves no residue in it, and nothing stale is carried.
- **Re-coupling edge.** The satellite returns only after `iono_file_return_ep` (4) consecutive epochs that pass every
  test, the innovation test against its current state included. A failing epoch during the return interrupts it,
  and the interruption is counted. A satellite that leaves the scope (outside the hull, too few sites, the
  reference's integers) is released with that cause and returns the same way.

**Readings for the user side, per epoch:** the trace columns `scale_m`, `nu`, `t_crit`, `spread_m` (s or the pair's
MAD), `leverage_u`, `n_sites`, `inside` and `plane_ref`, beside the existing correction, sigma, innovation and bound.

### 7.3 The engine equals the offline reader

- **Commits:**
  - bde47f9 built section 6.9's pooled form (S2). It was sent to the gps-user worker and recalled before any arm
    ran.
  - The commit that closes this section replaces it with S1. The unit and run checks below are of S1.
- **Unit case** (`tests/test_network_iono_same_epoch.cpp`, suite `NetworkIonoSameEpoch`, six cases): a fixed epoch
  of eight receivers, two of them one site. The prediction, leverage, scale, sigma, sites, nu and critical value equal
  `gates/iono_sigma/unit_case.py` (the offline formulas) to 1e-9 m. The other cases cover:
  - the three scope causes and their run-end counts;
  - the pair's 20-value pool, its 5-minute span and the disagreement case;
  - the user test's t bound with the state variance;
  - the table form unchanged through the owner.
  The Debug filter run passes 27 of 27 (`build/unit2.txt`).
- **Measure-only runs** (Release engine `gnss_processor_ios2.exe`, sha256[:16] 0850bc44b5c9784f): WTZZ00DEU, day
  145, 03:00 to 06:00, the reference products of `_rap_sfc_n145_6`, corrections from its own logs. Runs
  `runs_gps/_rap_ios2_mo_plane_145_wtzz` (the nine regional receivers, WTZR00DEU and WTZS00DEU left out, as in card
  IOF's weighted variant) and `_rap_ios2_mo_pair_145_wtzz` (WTZR00DEU and WTZS00DEU as the site pair).
  `ios_engine_check.py` recomputes every trace row offline from the network's links with the engine's own offered
  satellites (`engine_check_plane_145.txt`, `engine_check_pair_145.txt`):
  - **plane:** valid flag, cause and plane reference equal on 3,116 of 3,116 rows. Prediction, sigma, scale, nu and
    sites equal to the trace's precision (largest differences 5e-6 m, 5e-5 m, 5e-7 m, 0, 0) on 1,313 rows;
  - **pair:** valid flag and cause equal on 3,116 of 3,116 rows; correction, sigma, scale, nu and pool size equal to
    the trace's precision on 1,825 rows;
  - **against `calib_30_int.csv`:** the 1,313 rows of target WTZR00DEU with the same epoch, satellite and plane
    reference agree in prediction (largest difference 7.5e-6 m; the user is 1.6 m from WTZR00DEU), sigma (5.0e-5 m)
    and statistic (2.5e-3) on all 1,313.
- **Identity:** the key off (`_rap_ios2_off_145_wtzz`) and both measure-only runs equal the lineage's user reference
  start `_rap_agu3_rpbx_145_wtzz` (engine u):
  - the three user traces (`closed_loop_sat_trace.csv`, `closed_loop_trace.csv`, `consumer_replay_hourly.csv`) are
    identical;
  - `rt_engine.log` has no other line, apart from the wall-clock backlog lines and the iono-file lines.
- **Run-end lines** (day 145, 3 h, the would-be rows):
  - **plane:** 1,673 satellite-epochs with a correction; without one, 1,394 with too few sites (low satellites at
    WTZZ00DEU), 48 outside the hull, 1 where the reference was not integer. Three releases outside the hull, one for
    too few sites, no innovation release.
  - **pair:** 1,825 with a correction.
  - **Steady terms:** in both forms the rows of G29 (and of G25 in the plane form) run beyond 3 sigma of the test for
    most epochs (plane: G29 42 of 42, G25 28 of 67). That is the user's own slant states against the network,
    measured before any row is applied. This is card IOF's closure observation (a steady term at the user), not a
    defect of the form; it is open for the user side.

### 7.4 Where it fails, with S1

`ios_fail_s1.py`, `fail_s1_30.txt`, `episodes_s1_30.csv` (rows with 6 or more sites). Rows over the S1 critical value
at alpha = 1e-3: 916 of 560,544 (1.63 per mille, nominal 1), in 203 episodes.
- **Where:** GRAZ00AUT (276 epochs) and FFMJ00DEU (252) hold 58 % of them. WTZR00DEU has 71 of 52,590 (1.35 per
  mille), the largest 14.1 cm against a sigma of 1.8 cm (G14, day 146, 22:56:30 to 23:02:30, 41 degrees, no network
  event).
- **Network flags:** 33 of the 203 episodes have an event at the target's link or its reference within 60 s, most
  often a block-Baarda outlier; one coincides with a rehost of the reference (day 145 FFMJ00DEU G10, G08 rehosted at
  10:29:30).
- **Reference satellite:** 2 episodes carry its signature.
- **Quiet and disturbed hours:** S1 at 1.33 and 1.66 times nominal (quiet) and 1.58 and 1.43 (disturbed), p = 0.01
  and 0.001.

### 7.5 Rows of 9 to 14 cm at the user's own cold start

The managing session's question, from section 6.6: in the network's first hour the plane errs by 9 to 14 cm and its
same-epoch scale grows with it. What should the user do with rows of that width at its own cold start?

- **In the engine such rows mostly do not exist.** The form uses only links whose integers the network holds, and a
  satellite needs 6 sites. In the network's first hour few links are integer, so the user gets few rows or none
  (counted as too few sites), not wide ones. The 9 to 14 cm figure is the plane over float links (section 6.6, the
  integer filter off); the engine has no float-link mode, and adding one would need its own calibration.
- **Where a wide row does exist, apply it at its stated sigma; do not drop it and do not scale it.** A calibrated
  sigma is the right weight at any width. A 10 cm row adds information in proportion to how loose the user's own
  slant state is: at a cold start that state rests on code and is looser than 10 cm, so the row shortens the float
  solution's convergence even if it does not make the first fix immediate. How much that buys is the gps-user worker's
  truth-bed table at 10 and 30 cm, not a number this card can give.
- **The test keeps its role.** A wide row has a wide bound, so the innovation test catches only gross conflicts
  there. The refloat on a release and the validated return of section 7.2 stay as they are.
- **What the user should not do is wait for the network.** The user starts its own float solution at once and takes
  rows as the network's links become integer. The rows widen and narrow with the network epoch, and the user's state
  takes each at its own weight.

---

## 8. The plane form's tail at WTZZ00DEU in the applied runs (2026-12-02, evening)

The managing session's order of 16:49: the same-epoch sigma (be33831) is the form from here on, and the pair form is
sound. At WTZZ00DEU, days 143 to 147, on one engine (card GL5U2 section 6): time to 10 cm, five-day median, is 22.0 min
with the plane and the same-epoch sigma against 30.5 with the table, 21.0 for the pair either way, and 46.0 for the
control. No held integer differs from the control. The open item is the plane's run-end tail: corrections applied
beyond 2 and 3 sigma of about 950 to 1,100 rows a run are 75/42, 31/14, 63/25, 29/11 and 0/0, on G26, G28 and G29
(and G12 on day 143). The question: why is the plane's prediction interval too narrow for those satellites? Code and
finished runs only. Readers `ios_tail.py` (`tail.txt`, `tail_rows.csv`, `tail_episodes.txt`) and
`ios_change_rows.py` (`change_rows.txt`), in the readers' folder.

### 8.1 The counter is measured in the test's t scale

The run-end count "applied beyond 2 / 3 sigma" counts z_test = innovation / sqrt(scale^2 + P + V_m). In the
same-epoch form the scale is the t scale of the row, so its null is the row's own t(nu), nu = n_sites - 3, 4 or 5 at
WTZZ00DEU. Under t(4) a value beyond 2 has probability 11.6 % and beyond 3 4.0 %; under t(5) 10.2 % and 3.0 %. The
normal's 4.6 % and 0.27 % do not apply. Over the five runs (5,524 applied rows; `tail.txt`, part 1):
- **Beyond 2:** 119 rows, against 604 expected under each row's own null.
- **Beyond 3:** 70, against 195 expected.

The tail is therefore not heavier than the form states; overall it is lighter. The plane's 1 to 4 % beyond 3 is what
t(4) and t(5) give. What is not nominal is where the 70 fall: in a few blocks on single satellites (day 143 G12 29 of
49 rows; day 145 G29 20 of 245; day 146 G28 11 of 328).

### 8.2 The blocks are the plane's own error, persistent in time

The innovation is split with WTZR00DEU's own network value as the truth at the user (1.6 m away; the site pair's
noise is 2 to 6 mm, section 6.3):
- **Prediction error** p = correction - y (y = WTZR00DEU's between-satellite value against the plane reference).
- **User part** q = (y - x) less the epoch's centre.

Results (`tail.txt`, part 2):
- **All 5,524 rows:** the plane's own statistic p / scale exceeds its t(nu) critical points at 714 rows beyond 2 (604
  expected) and 219 beyond 3 (195 expected), 1.18 and 1.12 times nominal. Per row, the plane's interval holds at the
  user.
- **The 70 flagged rows:** median |p| 4.5 cm, median |q| 1.0 cm, median scale 1.6 cm, median user sd 0.7 cm. The
  plane's error drives them, not the user's state; 38 of the 70 have the plane's own statistic beyond 3.

The blocks (`tail_episodes.txt`), with the plane refitted at the same epochs from the network's links:

| Day, satellite | UT | Elevation | Plane error at WTZZ | Plane residual scale s | Sites' leave-one-out errors |
|---|---|---|---|---|---|
| 143 G12 | 04:11 to 04:39 | 42 to 31 deg | -7.9 to -11.0 cm, every epoch | 3.6 falling to 1.3 cm | 1 to 8 cm; the largest moves from BOR100POL to WROC00POL |
| 145 G28 | 04:21 to 04:35 | 54 to 56 deg | -4.2 growing to -9.6 cm | 1.3 to 2.0 cm | 1 to 7 cm; GRAZ00AUT +4 to +7, FFMJ00DEU -2 to -4 |
| 145 G29 | 04:20 to 04:36 | 70 to 78 deg | -2.0 to -3.5 cm | 0.4 to 1.6 cm | 0 to 4 cm |
| 146 G28 | 05:35 to 05:59 | 45 to 36 deg | +2.1 to +4.3 cm | 1.0 to 2.3 cm | 0 to 7 cm |

What the plane fit leaves out:
- **Not low elevation:** 31 to 78 degrees.
- **Not the sites' geometry:** WTZZ00DEU is inside the hull of 7 or 8 sites, leverage 0.28.
- **Not one site with its own error:** the largest leave-one-out error moves between sites within each block, and no
  site's error approaches the error at WTZZ00DEU.
- **What it is:** structure between the sites. The nearest sites are 162 km away and the plane is evaluated
  between sites 160 to 450 km apart. The error at the user is several times the residuals at the sites and lasts tens of minutes. Three of
  the four blocks, and day 144's five rows of G28 (04:30 to 04:32), fall at 04:10 to 04:40 UT on days 143 to 145, about
  an hour after ground sunrise at Wettzell, when
  the slant values change by 4 cm a minute. That is the dawn gradient, which the plane does not follow between its
  sites. The residuals at the sites cannot see it, because it lies at a scale the sites do not sample.
- **The user's own phase holds:** in these runs the user agrees with WTZR00DEU to about 1 cm through every block. Its
  own carrier phase outweighs the rows, so the blocks show in the counter and not in the position.

### 8.3 The statistic, its null distribution and where the null fails

- **Statistic:** for each row, p / (s sqrt(1 + h_u)) with s from that satellite's plane at that epoch.
- **Null distribution:** Student's t with n_sites - 3 degrees of freedom, for one row.
- **Level:** alpha = 1e-3 for the release.
- **Where the null holds:** per row, at the user (1.12 times nominal beyond 3 in these runs; 0.96 and 0.75 times
  nominal at p = 0.01 and 0.001 over the five whole days at WTZR00DEU with 6 or more sites, `change_rows.txt`).
- **Where it fails:** across epochs. The filter re-applies the row at every epoch as a new observation with an
  independent error. The level error's autocorrelation within a satellite's run is 0.99 at 30 s, 0.83 at 5 minutes,
  0.41 at 15 minutes and 0.13 at 30 minutes (`change_rows.txt`). Twenty rows in 10 minutes carry about one row's
  independent information, and the filter counts twenty. The interval is right for one row and about 4.5 times too
  narrow (in sd) for the sequence. That is why an error that sits at 1.5 to 3 scales for 30 minutes builds a block.

### 8.4 Proposal (the build waits for the managing session's word)

1. **The counter in its own units (reporting only).** The run-end line prints, beside "beyond 2 / 3", the number
   expected under each row's own t(nu), so a reader compares like with like. No behaviour changes.
2. **The level once, then its change (behaviour, for decision).** A satellite's level row is applied once: at its
   first use and after each validated return, with S1's sigma. At every later epoch only the change since the
   previous epoch is applied, as a row on the change of the user's between-satellite state, with S1 fitted to the
   sites' 30-s changes. Measured at WTZR00DEU over the five whole days (`change_rows.txt`):
   - **The change rows are calibrated per row:** error median 0.22 cm, scale median 0.29 cm; 1.06 to 1.68 times
     nominal at p = 0.01 and 1.14 to 2.23 at 0.001, per day.
   - **The persistent offset enters once,** with its own sigma, instead of every 30 s.
   - **The remaining limit:** the change errors are themselves correlated, 0.58 at one epoch and 0.11 at ten, so a
     long run of change rows carries about twice the scatter (in sd) that their sigmas state. That is against about
     4.5 times for the level re-applied every epoch.
   - **A variant without that limit** applies the level once and no change rows. Its information is honest, but the
     user loses the network's tracking of the change, which is accurate to 0.2 cm per epoch.
   - **The release test and the validated return stay as they are.** A return re-applies the level row once.
   - **Checks owed:** a unit case, a measure-only run reproduced offline, and the gps-user worker's arms against
     be33831 on the same engine. Bar, as there: time to 10 cm and the held integers at WTZZ00DEU on the five days,
     and the run-end count against its expected value.

No build, no run, nothing merged or pushed; the past-day tables are not used as evidence.

## 9. Four noise forms for the plane's rows, offline (2026-12-02, night)

The managing session's order of 19:05 accepts section 8 as the reading: the interval is right per row, and the
failure is one error applied every 30 s as if independent. Before any build, four forms are compared offline,
finished runs only, as a scalar filter per satellite pass with WTZR00DEU's own network value as the truth:
1. rows every epoch, as now;
2. the level once per pass (and after a validated return), nothing after;
3. the level once, then the 30-s changes with their own intervals;
4. rows every epoch with the error carried as a first-order Gauss-Markov state, its correlation time estimated
   causally in the run.

The manager chooses the form from the table. Readers `ios_forms.py` (`forms.txt`, `forms_rows.pkl`; the first numbers
of form 4 in `forms_v1_ratio.log`) and `ios_forms_tau.py` (`forms_tau.txt`), in the readers' folder.

### 9.1 Method

- **Rows.** The S1 plane as built at be33831 (6 or more sites, inside the hull, the engine's reference rule), mirrored
  over every epoch of days 143 to 147 from the 24-h network runs `_rap_wd_n<doy>_24`. The user's offered satellites
  are WTZR00DEU's (its elevations equal the user's to 0.01 degree). The mirror equals the engine's trace of
  `_rap_iowe_<doy>_wtzz` on every valid row of 03:00 to 06:00: 6,655 rows, none on one side only, corrections within
  5e-6 m, sigmas within 5e-5 m (the trace's precision), the reference identical. In all: 49,936 rows, 49,819 with a
  truth. The level error is e = correction - truth, with the row's sigma s = scale sqrt(nu / (nu - 2)).
- **Passes.** Consecutive 30-s epochs of one satellite against one plane reference, with a row and a truth. A gap or
  a change of reference starts a new pass. 689 passes, median 51 epochs; 507 reach 10 minutes, 374 reach 20 and 302
  reach 30.
- **Regime A, the user's carrier phase continuous.** The change of the slant over a pass is known, so every row
  measures the pass's one level, with error e_k. This is the regime of the applied runs (section 8.2).
  - Form 1: the white weighted mean.
  - Form 2: e_0 with s_0.
  - Form 3 equals form 2 here: a change row measures a change the phase already holds, and carries no information on
    the level.
  - Form 4: a two-state filter (level c, error e) with e_k = phi e_(k-1) + w, phi = exp(-30 s / tau). The variance
    of w is sbar^2 (1 - phi^2), with sbar the RMS of the pass's sigmas so far. Until the run has an estimate of tau,
    no row after the first is applied, so form 4 then equals form 2.
- **Regime B, nothing links the user's epochs but the network.**
  - Forms 1 and 4 are each row alone; form 2 has no information after its first epoch.
  - Form 3: the level at the pass start plus the sum of the change rows since. A change row is S1 on the plane over
    the 30-s changes at the same sites. Its stated variance is s_0^2 plus the sum of s_d^2, and a missing change row
    re-applies the level.
- **Causal tau, pre-registered in the script.** At each epoch the sites' residuals against their planes over the
  preceding 60 minutes (one series per site, satellite and reference) give rho at a lag of 10 minutes, pooled over
  sites and satellites. tau = -10 min / ln rho, with rho clipped to [0.01, 0.999] and 200 pairs or more. Variant: the
  sites' leave-one-out errors r / (1 - h_ii). As a reference, not a candidate: the oracle tau of the truth's own error
  by day and UT hour, after the fact. The first hour of each run has no estimate. Nothing comes from another day.
- **Evaluation over passes.** One value per pass at 0, 10, 20 and 30 minutes into it, z = estimate error / stated sd.
  Nulls: the normal's 4.55 % beyond 2 and 0.27 % beyond 3, and a unit-variance t with the pass's first nu (4.7 % and
  1.2 %). The information kept is the median stated sd.

### 9.2 The autocorrelation table

From `forms.txt`, produced by `D:\GnssProcessorSupport\gates\iono_sigma\ios_forms.py`. Values are uncentred, with
pairs within one pass (one series per site, satellite and reference for the sites):

| Series | Segment | 1 epoch (30 s) | 5 min | 10 min | 15 min | 30 min |
|---|---|---|---|---|---|---|
| Level error at the user (truth) | all | 1.00 | 0.87 | 0.67 | 0.52 | 0.24 |
| Sites' residuals | all | 0.99 | 0.86 | 0.64 | 0.47 | 0.19 |
| Sites' leave-one-out errors | all | 1.00 | 0.88 | 0.68 | 0.52 | 0.22 |
| Level error at the user | dawn 03 to 06 UT | 1.00 | 0.90 | 0.73 | 0.57 | 0.27 |
| Sites' residuals | dawn | 0.99 | 0.89 | 0.72 | 0.58 | 0.36 |
| Level error at the user | midday 09 to 13 UT | 1.00 | 0.84 | 0.55 | 0.33 | 0.08 |
| Sites' residuals | midday | 0.99 | 0.86 | 0.63 | 0.43 | 0.19 |

The change-row error has autocorrelation 0.57 at one epoch, 0.49 at two and 0.14 at ten. The sites' residuals follow
the user's error at every lag to within 0.05 over the whole day, and to within 0.11 by segment. That is what lets
the run estimate the user's correlation time from data it holds. Section 8's 0.99, 0.83 and 0.41 came from
`change_rows.txt`, which normalizes by the first point's sum of squares and takes the reference as the most-shared
satellite; this table normalizes symmetrically and uses the engine's reference rule.

### 9.3 The forms

Regime A (the user's phase continuous):

| Form | Minutes into the pass | Passes | RMS z | Beyond 2 | Beyond 3 | Median stated sd |
|---|---|---|---|---|---|---|
| 1 rows every epoch | 10 / 20 / 30 | 507 / 374 / 302 | 4.53 / 5.94 / 6.47 | 63 / 66 / 69 % | 44 / 55 / 57 % | 1.06 / 0.71 / 0.54 cm |
| 2 level once (3 equals 2) | 10 / 20 / 30 | 507 / 374 / 302 | 0.99 / 0.92 / 0.91 | 4.7 / 4.0 / 3.6 % | 1.4 / 0.8 / 0.7 % | 5.45 / 5.24 / 5.19 cm |
| 4 Gauss-Markov, causal tau | 10 / 20 / 30 | 507 / 374 / 302 | 1.00 / 0.96 / 0.95 | 4.9 / 5.1 / 5.3 % | 1.2 / 1.1 / 0.7 % | 4.86 / 4.16 / 3.81 cm |
| 4, leave-one-out tau | 10 / 20 / 30 | 507 / 374 / 302 | 0.99 / 0.94 / 0.93 | 4.9 / 4.8 / 5.0 % | 1.2 / 0.8 / 1.3 % | 4.90 / 4.23 / 3.93 cm |
| 4, oracle tau (reference) | 10 / 20 / 30 | 507 / 374 / 302 | 1.02 / 0.97 / 0.96 | 4.7 / 5.3 / 5.0 % | 1.6 / 1.1 / 1.0 % | 4.80 / 4.02 / 3.59 cm |

All forms start equal at the pass's first row: RMS z 0.99, 4.5 % beyond 2, 1.5 % beyond 3, sd 5.88 cm.

- **Form 1 fails** on every day and in every segment. At 30 minutes its RMS z is 5.2 to 8.1 by day, and its stated
  sd of 0.54 cm against a true error near 4 cm is the section 8 failure, now measured over passes.
- **Form 2 is calibrated but keeps no information.** RMS z 0.74 to 1.14 by day at 30 minutes. Beyond 3 it sits at
  or below the t null; its sd stays at the first row's 5.2 to 5.9 cm.
- **Form 4 is calibrated and keeps information.**
  - By day at 30 minutes: RMS z 0.78 to 1.19.
  - By segment at 20 and 30 minutes: 0.98 to 1.00 at dawn, 0.94 to 0.99 at midday, 0.94 to 0.96 otherwise.
  - Beyond 3: 0 to 2.3 % per segment, against the t null's 1.2 %.
  - Its sd falls to 4.86, 4.16 and 3.81 cm at 10, 20 and 30 minutes. At 30 minutes that is 27 % below form 2's.
  - The causal tau calibrates as well as the oracle. It keeps 0.2 cm less information at 30 minutes.
- **Regime B, form 3 is conservative and useless.** RMS z 0.80, 0.73 and 0.76 at 10, 20 and 30 minutes, with sd
  rising from 5.9 to 6.7 cm. Over the same sites the change rows telescope: the level plus the summed changes is
  close to the current level row, while the stated variance keeps adding. Each row alone, forms 1 and 4, is
  calibrated in regime B (RMS z 0.90 to 1.07) at about 4.6 to 5.0 cm.
- **First numbers of form 4, rejected after they came in.** The first transition was
  e_k = phi (s_k / s_(k-1)) e_(k-1) + w with var w = s_k^2 (1 - phi^2), which tracks the row's own sigma. It failed
  even with the oracle tau: RMS z 3.76 and 24 % beyond 3 at 30 minutes (`forms_v1_ratio.log`). The per-epoch scale
  of a plane with nu = 4 or 5 is noisy. A model in which the error scales with it, and the level does not, lets the
  filter separate the two from that noise alone, which is spurious information. The error state's variance must come
  from a sigma smoothed over the pass, not from each epoch's.

### 9.4 The correlation time, and whether the causal estimate is stable enough to use

tau in minutes, median over the epochs of the segment (`forms.txt`; by day and hour in the same file):

| Segment | Causal (residuals) | Causal, 10 to 90 % | Leave-one-out | Oracle |
|---|---|---|---|---|
| Dawn 03 to 06 UT | 26.8 | 15.1 to 60.6 | 31.0 | 26.0 |
| Midday 09 to 13 UT | 18.9 | 12.2 to 52.9 | 22.5 | 15.5 |
| All | 23.0 | 11.8 to 47.0 | 26.5 | 20.8 |

The dawn error lives longer than the midday error, by 8 to 11 minutes in the median. That is the persistence that
built section 8's blocks. By hour, the causal tau runs from 6 to 131 minutes (leave-one-out 8 to 151), and the oracle from 2 to 150.

- **The estimate's error.** Causal over oracle per row: median 1.09, 10 to 90 % 0.36 to 2.79. Per day-hour, 62 % of
  115 hours lie within a factor of 2.
- **The form's tolerance** (`forms_tau.txt`). Scaling the causal tau and reading form 4 at 30 minutes:

  | tau scaled by | RMS z | Beyond 3 | Median stated sd |
  |---|---|---|---|
  | 0.25 | 1.42 | 5.3 % | 2.52 cm |
  | 0.5 | 1.13 | 2.0 % | 3.14 cm |
  | 1 | 0.95 | 0.7 % | 3.81 cm |
  | 2 | 0.87 | 0.3 % | 4.33 cm |
  | 4 | 0.83 | 0.3 % | 4.73 cm |

  Too long a tau costs information and stays safe. Too short a tau overstates information gently: at half the
  estimate, RMS z is 1.13.
- **Stable enough to use: yes.** Calibration with the causal tau equals calibration with the oracle tau on every
  day and segment, although the two differ hour by hour by up to a factor of 3. The form is insensitive in the
  direction the estimate errs.
- **The change test, as pre-registered, does not stand.**
  - Statistic: the sum of 10 squared normalized innovations of form 4 within a pass.
  - Null: chi-square with 10 degrees of freedom.
  - Level: 1e-3.
  - Result: the mean statistic is 1.4 to 2.3, against 10. It trips 8 times in 4,549 blocks (2 at dawn, 0 at
    midday, 6 otherwise; 0 to 3 per day), at 1.8 per 1,000 against the nominal 1.0.
  - Why: the innovations are about five times under-dispersed in variance. The error is smoother at 30 s than a
    first-order process (lag-1 autocorrelation 1.00 against exp(-30 s / 23 min) = 0.98). The exponential model holds
    from 5 to 30 minutes, where the information comes from, and not at one epoch, where the innovations live.
  - Consequence: a chi-square test on these innovations has the wrong null and detects nothing. It is not proposed.
    Change in the error process is instead carried by the causal tau itself, re-estimated every epoch over the
    preceding hour, and the tolerance above bounds what a lagging estimate costs.

### 9.5 Recommendation (the choice is the managing session's)

**Form 4: rows every epoch, with the plane's error at the user carried as a first-order Gauss-Markov state.**
- **Its parameters:**
  - sigma from the row's own S1 interval, smoothed over the pass (RMS so far);
  - tau from the sites' residuals over the preceding hour at a lag of 10 minutes;
  - no row after a pass's first until the run has a tau.
- **It is the only form calibrated over passes that also keeps information:** 3.8 cm at 30 minutes against form 2's
  5.2 cm. It needs no number from another day.
- **The margin is the manager's choice.** Half the estimate stays near nominal. A tau doubled for margin gives RMS z
  0.87 and 4.3 cm at 30 minutes, still better than form 2.

Notes for a build:
- **Per-epoch sigma.** The error state's variance must not follow each epoch's S1 sigma (9.3, first numbers).
- **Where the state lives.** Carrying e per satellite is a new state family in `StateManager`. The equivalent
  without new states is measurement differencing: apply z_k - phi z_(k-1) with the matching covariance, which whitens
  the rows. It must restart at a change of reference and after a return, as a pass does here.
- **The release test.** It keeps testing each row against its own interval, which section 8.3 shows holds per row.
- **The run-end count.** It gains the expected count under each row's t (section 8.4, item 1, accepted). That waits
  for `NetworkIonoConstraint.cpp` to be free.
- **Caveats:**
  - The truth is a receiver 1.6 km from the user, at 2 to 6 mm.
  - Regime A takes the change as exact. The user's phase holds it to millimetres within a pass, and not across a
    slip, where a pass ends.
  - Passes of different satellites at one epoch share the plane's structure, so the 302 passes at 30 minutes are
    not independent draws.
  - The bed is one cluster, on five days in May.
- **Checks owed for a build:** a unit case that reproduces this filter, a measure-only run equal to the offline
  reader, and the gps-user worker's arms against be33831 (time to 10 cm, the held integers, and the run-end count
  against its expected value).

Form 3 is withdrawn: in regime A it equals form 2, and in regime B it only inflates the sigma. No build, no run,
nothing merged or pushed.
