# IOS: how well the network's slant ionosphere predicts a user's, and a same-epoch sigma for it

**STATUS**

- **id:** IOS
- **topic:** user-ar
- **status:** open
- **summary:** Pre-registered 2026-12-02, before any number was computed, at the managing session's order (the
  author's "Yes, ionosphere next"). Replay of the GPS-only lineage's reference networks only, no engine change. Four
  measures in the WTZZ00DEU cluster: the site pair's own noise, the leave-one-out plane interpolation, a sigma formed
  from the same epoch with its calibration against Student's t, and the cases where the prediction exceeds its sigma.
  The weights of card IOF (tables measured on other days) are ruled out since 2026-12-01; this card replaces them
  with a statistic, a null distribution and a level.
- **dates:** 2026-12-02 (pre-registration).
- **knobs / posture:** none. The networks are the lineage's reference posture (card GOR3).
- **code:** none in the engine. Readers in `D:\GnssProcessorSupport\gates\iono_sigma\`.
- **run dirs:** read only: `D:\GnssProcessorSupport\runs_gps\_rap_wd_n<doy>_24` (days 143 to 147, 24 h) and
  `_rap_sfc_n<doy>_6` (the 6 h reference networks of card GOR3).
- **source:** the managing session's order of 2026-12-02 12:55; card [IOF](IOF-USER-IONOSPHERE-FROM-NETWORK.md)
  (the user with the network's ionosphere, stage 1); the author's ruling of 2026-12-01 (tests work for a new station
  and in real time, nothing learned from past runs, a robust statistical method with a fallback for gross errors at a
  cold start).

**Outcome.** Pre-registered; no result yet.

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
