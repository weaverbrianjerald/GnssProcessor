# NFP: is the network's own float over-confident the way the user's is?

**STATUS**

- **id:** NFP
- **topic:** network-vehicle
- **status:** open
- **summary:** Pre-registered 2026-12-03 at the managing session's order of 18:08, before any number is computed.
  - At the user, today's finding (card UFC and card GL5U3 sections 3 and 4, both on unmerged branches):
    - post-fit phase residuals persist for minutes (rho 0.75 at one epoch, 1/e at 4 to 5 minutes), while the filter
      counts each epoch as independent;
    - its stated sd is 2 to 3 times too small by the time it fixes, and the receivers with the longest persistence
      are the most over-confident (rank +0.52);
    - at the worst of them a wrong fix passed a success rate of 0.99911.
  - At the network, a long-open item of the same shape: holds the post-fit phase contradicts at edge stations on every
    observed day (card [HLA](HLA-HELD-LINK-AUDIT.md) and its successors [HLA2](HLA2-SIGN-RELEASE-GPS-ONLY.md),
    [HLA3](HLA3-SIGN-RELEASE-LIMIT.md); GUAM00GUM on day 146 held G09 one cycle off for 33 minutes), and a stated sigma
    that fails its factor.
  - This card reads, on the two-band GPS-only reference networks of days 143 to 147, whether the stations with long
    residual persistence are the stations that carry the contradicted holds. From disk only: no build, no run; a
    proposal only.
- **dates:** 2026-12-03 (pre-registration).
- **knobs / posture:** none (reading only).
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_sfc_n{143,144,145,146,147}_6` (the GPS-only two-band reference
  network, 55 stations, 6 h each; `network.trace_postfit_rows` armed: `logs/network_pf_rows.csv`).
- **source:** the managing session's order of 2026-12-03 18:08 (`local_b007c645`): "IS THE NETWORK'S OWN FLOAT
  OVER-CONFIDENT THE WAY THE USER'S IS? ... do the stations with long residual persistence carry the contradicted
  holds, as the receivers do at the user?"

**Outcome.** Pre-registered; not yet computed. The plan reads, per station and day: the persistence of the post-fit
phase and code residuals (rho_k at lags of 1 to 20 epochs and Lambda = 1 + 2 sum rho_k, against white rows); the
holds the post-fit phase contradicts (card HLA's armed sign statistic, replayed by integration's
`gates/sign_release/sr_replay.py`); the ring fix's refusals by reason; and the fractions and stated sigmas at its
decisions. The question is answered by a rank test over the stations, each day on its own, with the level and the
bar fixed below.

> Results are appended TO THIS FILE, below the text, under dated headings.

## 1. Data

- **Runs.** The five reference networks `_rap_sfc_n<doy>_6`, doy 143 to 147 (GPS L1C/L2W, 55 stations, 30 s, 6 h).
  The days are read one at a time: no threshold, band edge or selection is taken from one day to read another, and
  the pooled figures are sums or medians of the days' own figures.
- **Residuals.** `logs/network_pf_rows.csv`: one row per (epoch, station, satellite, signal, kind) with the post-fit
  residual `resid_m`, its weight `w` and the elevation. Phase signals L1C and L2W, code signals C1C and C2W (C1W is
  read as well and reported apart). Also the narrow-lane form of card HLA's statistic,
  b = (r_L1C - g r_L2W) / (1 + g^2) with g = (lambda1 / lambda2)^2, the quantity the sign statistic averages.
- **Ring fix.** `logs/network_ring_fix.csv` (state per link and epoch: held, decided, refused with its cause, would
  hold; the float fractions `f1`, `f2`, `frac_if`, `frac_wl` and the stated `sigma_if`) and `logs/network_events.csv`
  (`sign_open` events).
- **Stations.** `logs/network_stations.csv` (ECEF positions).

## 2. Statistic 1: residual persistence

- **Arcs.** A series is one (station, satellite, signal, kind) over consecutive 30 s epochs with no missing epoch;
  a gap of one epoch or more starts a new arc. Arcs shorter than 40 epochs (20 minutes) are not used.
- **rho_k**, k = 1 to 20 epochs (30 s to 10 minutes), pooled over the arcs of a group: rho_k = sum r_t r_(t+k) /
  sum r_t^2 over the pairs inside arcs, uncentred (a post-fit residual has mean near zero). Also reported, as a
  sensitivity: centred within each arc, and with each epoch's station mean taken off (the part shared by a station's
  satellites, a receiver clock or troposphere misfit).
- **Lambda** = 1 + 2 sum_(k=1..20) rho_k: the factor by which N epochs count for fewer than N (the variance inflation a
  white-row model needs over a long window). Also the lag at which rho falls below 1/e.
- **Null.** White rows: rho_k = 0, sampling interval 1 / sqrt(N_k) with N_k the pairs at lag k; Lambda = 1 with
  sampling interval 2 sqrt(sum_k 1 / N_k). rho_k counts as present beyond 3 / sqrt(N_k); Lambda above 1 when its
  3-sigma interval excludes 1. The interval is the white-noise interval and understates the spread of a correlated
  series; it is a floor, not a test of one station against another.
- **Groups.** Per station and day, and per station, day and elevation band (below 20, 20 to 35, 35 to 50, 50 degrees
  and above: the bands of the sign statistic), for each of phase L1C, phase L2W, b, code C1C and code C2W. The station's
  figure for the comparison is Lambda of b over all bands (the quantity the sign statistic reads), with phase L1C and
  code C1C beside it.

## 3. Statistic 2: what the ring fix did at each station

- **Contradicted holds.** The holds card HLA's armed statistic S0 trips on (the trailing 30-minute mean of b within
  the hold, standardized by the other held links of its elevation band, |z| > 5 for 20 consecutive held epochs, one
  trip per hold), from `sr_replay.py`'s `load` and `replay` on each run. The run's own `sign_open` events are counted
  beside them. Per station and day: the count, and the count per 1,000 held link-epochs.
- **Refusals by reason.** Per station and day: refused link-epochs by cause (window, fraction, odds, persist,
  no_float and the others the trace writes), per 1,000 candidate link-epochs.
- **Decisions.** Per station and day, at each decided link (state `decided`): the narrow-lane fraction `frac_if`, the
  stated `sigma_if` and their ratio |frac_if| / sigma_if, and `frac_wl`. Reported as the median and the 90th
  percentile.

## 4. The test, the level and the bar

- **Question (the first line of the results).** Do the stations with long residual persistence carry the contradicted
  holds?
- **Rank test.** Per day, over the 55 stations: Spearman's rank correlation between the station's Lambda of b and its
  contradicted holds per 1,000 held link-epochs. Null: no association; p from 10,000 permutations of the stations
  within the day. Pooled: the median of the five days' rank correlations, and the stations with a contradicted hold
  on any day against those with none, compared on their Lambda of b by a Mann-Whitney rank test (permutation p over
  station labels, each station's Lambda the median over its days).
- **Level.** Two-sided 0.05.
- **Bar for "yes".** The pooled Mann-Whitney test at the level, with the contradicted-hold stations on the long side,
  and the day correlations positive on at least four of the five days. Then the network's odds are formed on a
  variance too small in the same way as the user's, and the remedy is shared.
- **Otherwise "no".** Then the same comparison is made, with the same test, on what else could separate the stations:
  - geometry: latitude and the station's mean distance to its three nearest network stations;
  - the number of links (the station's mean held and candidate links per epoch);
  - the decisions' |frac_if| / sigma_if;
  - the refusal profile.
  The first line says which separates and which does not.
- **Sampling caveat stated in advance.** Contradicted holds are few (card HLA counted 7 on three days of 2024); a
  station with none on a day is not shown clean, and a rank test on a mostly-zero variable has little power. The
  Mann-Whitney comparison over the days is the primary test for that reason; the per-day rank correlations are its
  check.

## 5. What this card does not do

No build, no run, no change to any key. A remedy, if the answer is yes, is a proposal for the managing session: the
user's own (card UFC's Lambda-scaled variance, card GL5U3's phase-colour state) carried to the ring fix's stated sigma,
written as a design with its seams and its test, not built here.
