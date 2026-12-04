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
  - Result (2026-12-03): yes. The 16 stations with a contradicted hold have a median phase Lambda of 4.8 against
    2.8 (p 0.0001). The rank correlation is positive on all five days (+0.40 to +0.47), and it holds without the
    contradicted links themselves. Code persistence, latitude, neighbour distance and link counts do not separate the
    stations. Their decisions sit at |frac_if| / sigma_if 0.66 against 0.48. Proposal: the ring fix's stated sigma
    scaled by the station's measured persistence, one helper with the user's.
- **dates:** 2026-12-03 (pre-registration; the reading, evening).
- **knobs / posture:** none (reading only).
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_sfc_n{143,144,145,146,147}_6` (the GPS-only two-band reference
  network, 55 stations, 6 h each; `network.trace_postfit_rows` armed: `logs/network_pf_rows.csv`).
- **source:** the managing session's order of 2026-12-03 18:08 (`local_b007c645`): "IS THE NETWORK'S OWN FLOAT
  OVER-CONFIDENT THE WAY THE USER'S IS? ... do the stations with long residual persistence carry the contradicted
  holds, as the receivers do at the user?"

**Outcome.** Yes: the network's float is over-confident the way the user's is, at the same stations that carry its
contradicted holds. Post-fit phase residuals persist at every station (median Lambda 3.3 to 3.9 a day, rho 0.4 at one
epoch); at the 16 stations with a contradicted hold the median is 4.8 against 2.8 (p 0.0001), positive on all five
days, with or without the contradicted links. Code persistence and geometry do not separate the stations. Proposal,
not built: the ring fix's stated sigma scaled by the station's measured persistence, as at the user.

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

## 2026-12-03 (evening): the reading

**Answer: yes.** The stations with long post-fit phase persistence carry the holds the post-fit phase contradicts, as
the receivers do at the user.
- **Primary test.** Over the five days, the 16 stations with a contradicted hold have a median Lambda of b of 4.78,
  against 2.84 for the 39 without (Mann-Whitney effect +0.39, permutation p 0.0001).
- **Per-day check.** The rank correlation is positive on all five days: +0.40 to +0.47, p 0.0001 to 0.0013.
- **Which residuals.** As at the user, it is the phase persistence that ranks, not the code: code C1C 7.7 against
  4.5, p 0.28.
- **Not circular.** It holds without the contradicted links themselves (check (d) below).
- **What it means.** The network's odds are formed on a variance too small in the same way as the user's, and the
  remedy is shared (proposal below).
- **What does not separate the stations.** None of the alternatives the card named: latitude (p 0.44), the mean
  distance to the three nearest stations (p 0.58), held links per epoch (p 0.82) or candidate links per epoch
  (p 0.83).

**Code and data.** Scripts `D:/GnssProcessorSupport/gates/nfp/nfp_read.py` (the pre-registered reading, one day at a
time; `--pool` for the tests) and `nfp_excl.py` (the circularity check, added after the reading); outputs `out/nfp_<doy>.json`,
`out/nfp_pool.txt`, `out/nfp_excl.txt`. The contradicted holds are integration's `gates/sign_release/sr_replay.py`
replay of the armed statistic S0. On every day they equal the run's own `sign_open` events in number (12, 8, 9, 9,
13).

**(a) Persistence at the network** (all 55 stations a day, white-row interval of Lambda about 0.12):

| day | Lambda of b, median [10 %, 90 %] | centred per arc | station-epoch mean removed | code C1C | code C2W | rho of b at lags 1, 2, 5, 10, 20 (median) |
|---|---|---|---|---|---|---|
| 143 | 3.28 [1.80, 5.55] | 2.59 | 3.36 | 4.56 | 5.47 | 0.37, 0.20, 0.03, 0.02, 0.04 |
| 144 | 3.30 [1.47, 6.29] | 2.77 | 3.34 | 4.72 | 5.86 | 0.41, 0.22, 0.04, 0.02, 0.04 |
| 145 | 3.72 [1.65, 6.10] | 2.74 | 3.79 | 4.61 | 5.92 | 0.41, 0.20, 0.04, 0.02, 0.04 |
| 146 | 3.69 [1.92, 5.90] | 2.55 | 3.41 | 4.44 | 5.53 | 0.39, 0.20, 0.04, 0.03, 0.04 |
| 147 | 3.85 [2.01, 7.83] | 3.06 | 3.86 | 4.64 | 6.08 | 0.38, 0.21, 0.07, 0.03, 0.05 |

- **Above white everywhere, shorter than at the user.** The network's phase persistence is above white at nearly
  every station, but shorter than the user's: rho of b at one epoch is about 0.4 (the user's 0.75), and rho falls
  below 1/e at 1.5 to 2 epochs (45 to 60 s; the user's 4 to 5 minutes). Its median Lambda of 3.3 to 3.9 still means
  that a white-row variance over a long window is too small by about 1.8 to 2.0 in sd at the median station, and by
  about 2.2 at the stations with contradicted holds (Lambda 4.8).
- **L1C, L2W and b agree to 0.1**, so the persistence is in the shared phase misfit, not in one band.
- **Taking each epoch's station mean off changes little.** It is per satellite: not a receiver clock or a common
  troposphere misfit.
- **By elevation band**, Lambda of b rises from about 2.6 below 20 degrees to 4.0 to 4.6 at 35 to 50 degrees and 3.6
  to 4.3 above 50. It is not a low-elevation multipath effect alone.
- **The extremes.**
  - Longest: BOR100POL (15.1; the chain's datum receiver, with 1.2 held links an epoch), URUM00CHN (13.0), COCO00AUS
    (7.9), GUAM00GUM (5.8).
  - Shortest: WIND00NAM (0.4), MRO100AUS (0.9), SYOG00ATA (1.2), CHUR00CAN (1.2).

**(b) The contradicted holds** (S0 trips): 12, 8, 9, 9 and 13 a day at 16 stations in all, each 33 to 258 minutes into
its hold.
- **Repeat stations.** URUM00CHN (15, on every day, on G19, G11, G12, G13 and G24), MAJU00MHL (9; 7 of them on day
  147), SVTL00RUS (5, G25 on four days), COCO00AUS (4), LCK400IND (4), GUAM00GUM (3).
- **The case the order cites.** GUAM00GUM G09 on day 146 is a trip at 33 minutes.

**(c) The ring fix at those stations** (the 16 against the 39, median over days):
- **Decided at larger fractions for their stated sigma.** The decisions' |frac_if| / sigma_if: median 0.66 against
  0.48 (p 0.0001), 90th percentile 1.49 against 1.05 (p 0.0001). Over all stations the daily median is 0.51 to 0.55.
  A stated sigma that ignores the persistence makes a fraction look smaller in sigma than it is, and these stations'
  decisions sit further out on that scale.
- **Refusals.** More for fraction (43.5 against 31.2 per 1,000 candidates, p 0.023), fewer for odds (33.3 against
  44.4, p 0.016); window and persist do not differ (p 0.54, 0.24).
- **Volume.** The number of decisions a day does not differ at the level (15 against 17, p 0.09).

**(d) The circularity check** (not pre-registered; added because a contradicted hold leaves a persistent residual on
its own link, and S0 is a trailing mean of that residual).
- **Method.** Each station's Lambda of b recomputed per day without the satellites that tripped at that station
  that day: 12, 8, 9, 8 and 12 series left out.
- **Result.**
  - The stations with trips: 4.64 against 2.84, p 0.0001.
  - Per day: +0.34 to +0.40, p 0.0022 to 0.0095, positive on all five.
  - URUM00CHN 11.6, COCO00AUS 7.4, MAJU00MHL 4.75 without their tripped satellites.
- **Reading.** The persistence is the station's, not the trips'.

**Proposal (not built; for the managing session).**
- **What.** One remedy for the network and the user: the stated variance a decision is made on carries the measured
  persistence.
- **At the network.** The ring fix's odds and fraction gates read sigma_if from the solve's covariance, which counts
  30 s epochs as independent. The proposal scales it by sqrt(Lambda_hat) for the station and elevation band.
  Lambda_hat is estimated in the run from the station's own post-fit b over the trailing hour, by the definition
  above: the same estimator as card UFC's at the user, on the network's rows.
- **Seams.**
  - An estimator of rho_k and Lambda per station and band: a measure-only observer on the post-fit rows the run
    already forms.
  - Its value read by the ring fix's gate stage in `network/ar/RingFix`.
  - A key, default off and byte-identical off, with its ledger row.
- **Its test, on these five days.**
  - Contradicted holds against the same-engine key-off control.
  - Held link-epochs lost.
  - Time to the first hold per ring.
  - On the simulator truth bed: no wrong hold and no loss over 1 % of held link-epochs.
- **Then.** The user's form (card UFC's Lambda-scaled variance, card GL5U3's phase-colour state) and this one should
  be one helper, not two.

**Not determined here.**
- Why BOR100POL and URUM00CHN persist three to four times the median: BOR100POL is the chain's datum receiver; for
  URUM00CHN the station's site, antenna or multipath environment was not read.
- Whether the persistence is the same quantity the user sees: the network's is shorter (1/e at under a minute against
  4 to 5 minutes), so it may be a different mix of multipath and model misfit.
- Whether Lambda_hat over a trailing hour is stable enough to gate on. Over the five 6 h days, a station's Lambda of
  b varies with a coefficient of variation of 0.21 at the median station (0.10 to 0.44, 10th to 90th percentile, 54
  stations with all five days); its spread over one hour was not measured.
