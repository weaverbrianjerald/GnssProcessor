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
- **dates:** 2026-12-03 (pre-registration; the reading, evening; the oracle arm's decision rule and results, night);
  2026-12-04 (the relative arm's decision rule and results).
- **knobs / posture:** none for the reading; the oracle arm's instrument `network.ring_fix.sigma_scale_table` (default
  off, UNVALIDATED).
- **run dirs:** the oracle and relative arms: `D:/GnssProcessorSupport/runs_gps/_rap_nfq{0,u,o,r}_{n143..n147,s}_6`; the reading: `D:/GnssProcessorSupport/runs_gps/_rap_sfc_n{143,144,145,146,147}_6` (the GPS-only two-band reference
  network, 55 stations, 6 h each; `network.trace_postfit_rows` armed: `logs/network_pf_rows.csv`).
- **source:** the managing session's order of 2026-12-03 18:08 (`local_b007c645`): "IS THE NETWORK'S OWN FLOAT
  OVER-CONFIDENT THE WAY THE USER'S IS? ... do the stations with long residual persistence carry the contradicted
  holds, as the receivers do at the user?"

**Outcome.** Yes: the network's float is over-confident the way the user's is, at the same stations that carry its
contradicted holds. Post-fit phase residuals persist at every station (median Lambda 3.3 to 3.9 a day, rho 0.4 at one
epoch); at the 16 stations with a contradicted hold the median is 4.8 against 2.8 (p 0.0001), positive on all five
days, with or without the contradicted links. Code persistence and geometry do not separate the stations. Proposal,
not built: the ring fix's stated sigma scaled by the station's measured persistence, as at the user.
Oracle arm (2026-12-03, night): the stated sigma_if scaled by the station's and band's sqrt(Lambda), read offline,
halves the contradicted holds (25 against 51 over five days, no held integer moved) and beats one factor for every
station, but costs 24 to 32 % of the held link-epochs and fails the simulator's 1 % bar (0 wrong, 50 % lost).
Relative arm (2026-12-04): only the part above the network's median (max(1, sqrt(Lambda / median))) costs 3 % and
passes the simulator, but leaves 47 of the 51; the remedy by widening the decision is closed.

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

## 2026-12-03 (night): the oracle arm, the decision rule (written before any run)

The managing session's order of 2026-12-03 (night, part D): the proposal above tested first as an ORACLE. The ring
fix's stated sigma_if is scaled by sqrt(Lambda of b) of the link's station and elevation band, read offline from this
card's own reading of the same day; a second arm scales it by ONE factor at every station. No estimator is built
unless the oracle earns it. No user rows until the network reading is in.

**Instrument.** `network.ring_fix.sigma_scale_table` (commit 19ccc2f on branch `net/nfp-oracle-2026-12-03`, from
`int/2026-12-01` at 9580e4b; default off and byte-identical off; ledger row UNVALIDATED; unit suite
RingFixSigmaTable).
- A CSV of rows `station,band,factor`, with band `all` or an elevation band 0 to 3 ([0, 20), [20, 35), [35, 50),
  [50, 90] degrees, the sign monitor's bands). A band row wins over the station's `all` row; a station without a row
  keeps factor 1.
- The factor multiplies sigma_if in N1's log-odds, (1 - 2 frac_if) / (2 (sigma_if s f)^2) with s =
  `network.ring_fix.sigma_scale`, where a link is decided (the decision and the ordering reading of the same gate).
- Unchanged: the wide lane's odds, the stated sigma_if and frac_if in the trace, the fraction bound (the odds rule has
  no sigma in it), the resume crossing and its test.
- The uniform arm uses the same key with one `all` row per station, not `network.ring_fix.sigma_scale`. That key
  scales the wide lane's odds too, so it would change a second quantity the oracle leaves alone.

**Tables** (`D:/GnssProcessorSupport/gates/nfpo/make_tables.py`, outputs `tables/oracle_<k>.csv`,
`tables/uniform_<k>.csv`, `tables/SUMMARY.txt`).
- **Statistic:** Lambda of b, raw form, as in section 2 (lags 1 to 20, arcs of 40 epochs or more).
- **Field day d:** from `gates/nfp/out/nfp_<d>.json`, this card's reading of `_rap_sfc_n<d>_6`.
- **Simulator:** from the same reading of `_rap_nfpc_s6`, the GPS-only simulator reference file with no other change,
  run by an earlier engine with the key absent (`gates/nfp/oracle/lam_s.csv.persistence.json`).

| | 143 | 144 | 145 | 146 | 147 | sim |
|---|---|---|---|---|---|---|
| stations with a row | 55 | 55 | 55 | 55 | 54 | 60 |
| median Lambda (all elevations) | 3.276 | 3.299 | 3.721 | 3.687 | 3.846 | 4.777 |
| uniform factor, sqrt of the median | 1.810 | 1.816 | 1.929 | 1.920 | 1.961 | 2.186 |
| oracle rows (all, band) | 55, 214 | 55, 214 | 55, 213 | 55, 211 | 54, 208 | 60, 238 |
| oracle factor range | 0.28 to 4.49 | 0.33 to 5.57 | 0.20 to 4.43 | 0.45 to 4.94 | 0.38 to 5.49 | 0.16 to 3.37 |
| oracle rows below 1 | 14 | 14 | 15 | 12 | 14 | 3 |

- Factors below 1 (Lambda below 1, a negative sum of correlations) are kept as read. They loosen the gate at those
  stations and bands (WIND00NAM and MRO100AUS among them). The oracle is the reading, not a bounded rule.

**Arms.** All arms are 6 h networks, 4 threads, priority 06, after the jump test's gfu8 tickets, on one engine built
from 19ccc2f.
- Control: the reference file with the key absent.
- `uniform`: the uniform table of the day.
- `oracle`: the oracle table of the day.
- Files: days 143 to 147 from `golden_field_gps_n<d>_refound.json` and the simulator from `golden_sim_gps_refound.json`
  (int/2026-12-01 at 9580e4b). Each arm differs from its control only in the key and the run paths.
- Before the arms: the control on the new engine against round 3's engine on the same file (key absent: products
  identical expected).

**Decision rule.** Rules 1 to 3 compare each arm with the same-engine control; rule 4 compares the oracle with the
uniform arm; rule 5 is the simulator.
1. **Primary: contradicted holds.** The run's own `sign_open` events, summed over the five days, as a count AND per
   1,000 held link-hours (held link-epochs times 30 s). The reference control on the earlier engine had 12, 8, 9, 9,
   13 = 51. An arm reduces them when both of these hold:
   - its five-day count is below the control's by more than two Poisson standard deviations of the difference,
     2 sqrt(n_arm + n_control) (about 20 events at 51 against 51);
   - its rate per 1,000 held link-hours is lower too.
   A count that falls only as fast as the held share falls is not a reduction.
2. **Cost.**
   - Held link-epochs lost, in per cent of the control's, by hour 1 to 6, pooled and per day.
   - The time to the first hold per ring: the median over rings and days, arm against control.
3. **Integers free of frames against the control.**
   - What differs: components and link-epochs, by hour.
   - Which of the control's `sign_open` events the arm removes, and which it adds. Two events are matched by station,
     satellite and an overlapping hold span.
4. **Oracle against uniform (whether a per-station estimator is worth building).**
   - **The comparison line.** Each arm is a point (held share pooled over hours 1 to 6, `sign_open` per 1,000 held
     link-hours). The straight line from the control (factor 1) to the uniform arm stands for what one factor buys.
   - **Oracle beats uniform** when, at its own held share, its rate lies below that line by more than the Poisson
     two-sigma of its own count.
   - **Oracle loses** when its held share is below the uniform's and its rate is not below the uniform's.
   - **Outside the interval.** If the oracle's held share lies outside the control-to-uniform interval, the line is
     extended, and the reading says so.
   - **Readings.**
     - Oracle beats uniform: the persistence ranks the stations, and the in-run estimator is the next step.
     - Oracle level with uniform: any wider sigma removes trips, and no per-station estimator is built.
     - Neither arm removes trips (rule 1): the over-confidence of the gate is not what lets the contradicted holds in.
5. **Simulator.** In each arm, the truth audit has 0 wrong held link-epochs and 0 wrong decisions, and no more than
   1 % of the simulator control's held link-epochs are lost (the bar named in the proposal).

**Expectation, written before the run** (`gates/nfpo/predict.py`, output `predict.txt`).
- **The simulator is not near white.** Its median Lambda of b is 4.78 (2.95 to 6.80 over 60 stations), above every
  field day. The premise that the simulator arm should come out near identical does not hold.
- **The model.** For each decision of a control, it computes N1's log-odds at the formal sigma, L. A factor f defers
  the decision when L / f^2 falls below ln 1e6. The delay comes from L growing in proportion to the time since the
  link's rows began.
- **The model's inputs and limits.**
  - The controls are `_rap_sfc_n<d>_6` and `_rap_nfpc_s6`.
  - The oracle is modelled with the station's `all` row only (the trace has no elevation).
  - Neither the persist streak nor the cascade is modelled. A hold tightens its ring's other floats, so the real
    delays are shorter. The model reads the loss from above.

| | 143 | 144 | 145 | 146 | 147 | sim |
|---|---|---|---|---|---|---|
| decisions in the control | 973 | 967 | 964 | 897 | 989 | 916 |
| uniform: deferred (%), median delay (min) | 78, 13 | 79, 14 | 81, 18 | 81, 18 | 80, 20 | 97, 34 |
| oracle: deferred (%), median delay (min) | 68, 19 | 68, 22 | 68, 21 | 72, 21 | 70, 25 | 98, 33 |
| held link-epochs lost, model (uniform, oracle; %) | 15, 19 | 15, 22 | 20, 21 | 19, 23 | 22, 31 | 38, 38 |

- **Most decisions are deferred.** The control decides most links at the epoch their odds first pass, so most
  decisions sit just above the bar, and any factor above 1 defers them.
- **Expected outcome.**
  - Both arms cost held share in hours 1 and 2 and after every re-entry. The oracle costs more than the uniform arm on
    each field day: it defers fewer decisions, but by longer, at the high-Lambda stations.
  - On the simulator: 0 wrong in every arm, and a loss well over the 1 % bar in both arms, so rule 5 is expected to
    FAIL for both.
  - On rule 1: no expectation is stated. Whether the deferred decisions are the ones that later turn contradicted is
    what the arms measure.

## 2026-12-03 (night): the oracle arm, results

**Answer.**
- **Rule 1 (contradicted holds).** The oracle passes: 25 `sign_open` events over the five days against the control's
  51, at 4.17 against 6.14 per 1,000 held link-hours. The uniform arm fails: 41 events, but 7.83 per 1,000 held
  link-hours, a higher rate.
- **Rule 4 (oracle against uniform).** The oracle beats the uniform arm. It holds more (72.2 % of the control's held
  link-epochs against 63.0 %) and is tripped less, well below the control-to-uniform line. The persistence ranks the
  stations, so the per-station estimator is the next step, as the rule reads.
- **The cost is large.**
  - The oracle loses 24 to 32 % of the control's held link-epochs on every field day: 84 to 97 % in hour 1, 54 to 71 %
    in hour 2 and still 12 to 15 % in hour 6.
  - The median time to the first hold per ring rises from 37 to 52 minutes to 51 to 109 minutes.
- **Rule 5 (simulator) fails for both arms, as written beforehand.** No integer is wrong (0 wrong held link-epochs,
  0 wrong decisions), but the arms lose 50 % (oracle) and 63 % (uniform) of the held link-epochs against the 1 % bar.
  The loss is larger than the model's 38 %.
- **Integers free of frames:** 0 differ from the control in every arm, on every day and the simulator.
- The author's posture is unchanged: nothing is armed, merged or pushed. The decision on user rows rests with the
  managing session.

**Runs** (6 h, 4 threads, one-slot tickets at priority 06, every run exit 0, 226 to 246 s each).
- Engine `gnss_processor_nfpo2.exe` (sha256[:16] 07f3ea06d787573a), unity Release of 19ccc2f.
- Run folders `D:/GnssProcessorSupport/runs_gps/_rap_nfq{0,u,o}_{n143..n147,s}_6`, made by
  `gates/nfpo/make_arms.py`. Each arm differs from its control only in the key and the run paths.
- **Key-off identity.** The simulator control is byte-identical to round 3's engine (m1203r3) on the same file
  (`_rap_sb1203_m1203r3_s_6`) in `products.txt`, `network_ring_fix.csv` and `network_events.csv`.
- The field controls reproduce the reference control's `sign_open` counts exactly: 12, 8, 9, 9, 13.
- Grader `gates/nfpo/grade_nfq.py`, output `grade_nfq.txt`, `arm_reading_nfq{u,o}_<k>.txt`, `held_by_class.txt`.

**The table** (`sign_open` count; rate per 1,000 held link-hours; held link-epochs as a share of the control's; median
first hold per ring in minutes):

| | 143 | 144 | 145 | 146 | 147 | five days |
|---|---|---|---|---|---|---|
| control | 12; 7.13; 1.00; 51 | 8; 4.70; 1.00; 52 | 9; 5.41; 1.00; 37 | 9; 5.58; 1.00; 44 | 13; 7.88; 1.00; 40 | 51; 6.14; 1.00 |
| uniform | 11; 9.26; 0.71; 106 | 7; 6.03; 0.68; 123 | 6; 6.26; 0.58; 83 | 6; 6.79; 0.55; 286 | 11; 10.54; 0.63; 130 | 41; 7.83; 0.63 |
| oracle | 5; 3.89; 0.76; 66 | 2; 1.68; 0.70; 64 | 9; 7.13; 0.76; 51 | 7; 6.09; 0.71; 91 | 2; 1.79; 0.68; 109 | 25; 4.17; 0.72 |

**Rule 1 in detail.**
- **Oracle.** Its count falls by 26, against the two-sigma bar of 2 sqrt(25 + 51) = 17.4, and its rate falls too.
  - It removes 40 of the control's 51 events and adds 14.
  - The removals include 12 of URUM00CHN's, the MAJU00MHL cluster of day 147 (7 events) and GUAM00GUM G09 on day 146,
    the case the order cites.
  - The additions: 6 on day 145 (HKSL00HKG, LCK400IND twice, GUAM00GUM, URUM00CHN, SGOC00LKA); 1 each on days 143 and
    144, 4 on day 146 and 2 on day 147.
  - Day 145 has no gain (9 against 9; rate 7.13 against 5.41), and day 146 a small one (7 against 9).
- **Uniform.** It removes 27 and adds 17. Its count falls by 10, inside the bar of 19.2, and its rate rises.

**Rule 2 (cost), held link-epochs lost, per cent of the control's by hour 1 to 6:**

| day | uniform | oracle |
|---|---|---|
| 143 | 94 68 29 9 8 13 | 84 54 15 10 9 12 |
| 144 | 96 72 29 16 10 12 | 97 70 23 14 11 12 |
| 145 | 97 81 58 28 15 15 | 91 59 16 8 9 12 |
| 146 | 97 82 66 40 18 17 | 90 71 30 14 11 14 |
| 147 | 94 76 45 21 12 15 | 90 69 33 16 14 15 |
| sim | 94 90 82 63 45 31 | 94 89 71 44 23 18 |

- The loss does not end with ignition. Hour 6 still holds 12 to 17 % (uniform) and 12 to 15 % (oracle) fewer
  link-epochs on every field day. A deferral recurs after every re-entry and every release.
- The expectation written before the run (the model's 15 to 31 % on the field, 38 % on the simulator) read the field
  about right and the simulator low. The cascade did not shorten the deferrals as assumed; presumably a deferred hold
  also leaves the rest of its ring's floats loose for longer (not traced).

**Rule 3.**
- Held integers differing free of frames: 0 components and 0 link-epochs in every hour, for both arms, on all five
  days and the simulator.
- Where an arm holds a link that the control also holds, it holds the same integer. A removed event is a hold the arm
  made later or not at all, without a contradiction; which of the two was not traced event by event.

**Rule 4: does the oracle win only by holding less where the trips are?** No (`held_by_class.txt`).
- At the 16 stations with a control `sign_open`, the oracle keeps 67.5 % of the control's held link-epochs; the
  uniform arm keeps 63.6 %.
- At the other 39 stations, the oracle keeps 74.1 % and the uniform arm 62.7 %.
- So the oracle holds more than the uniform arm at the trip stations, yet is tripped 25 times against 41. Its factors
  separate, within a station and band, the floats that later turn contradicted. A uniform widening cannot.

**Rule 5 (simulator).** 0 wrong in every arm: 216,000, 79,671 and 108,253 held link-epochs right (control, uniform,
oracle), and no `sign_open` in any arm. The loss is 63.1 % (uniform) and 49.9 % (oracle) against the bar of 1 %: FAIL
for both, as expected. The simulator's own Lambda (median 4.78) is above every field day's, so its oracle widens the
odds as much as the field's does.

**Reading.**
- The persistence does rank the stations. A sigma_if scaled by the station's and band's own sqrt(Lambda) removes about
  half of the contradicted holds without moving one held integer, and one factor for every station does not.
- Applied as a straight factor on the odds, it costs a quarter to a third of the holds and roughly doubles the time to
  the first hold. In both arms the cost falls mostly on links that were never contradicted (the simulator has none).
- So a per-station estimator that only widens sigma_if would trade a large held share for the removed trips.
- **Not measured here: three forms that might keep the ranking at a lower cost.**
  - The factor applied only past a hold's first minutes, as a re-test of a held integer rather than a bar on deciding.
  - The factor normalized to a median of 1 over the stations, so that it ranks without widening on average. On the
    field the oracle's median factor is 1.81 to 1.96.
  - A bound on the rate of decisions per ring.
- **Not determined.** Whether an in-run estimate of Lambda is stable enough to reproduce the oracle's ranking. The
  trailing hour is not, as measured (coefficient of variation 0.42 at the median station-day, `gates/nfp/oracle/card_disk.md`).

## 2026-12-04: the relative arm, the decision rule (written before any run)

The managing session's reading of the oracle arm: the oracle proves the ranking, but as a remedy it fails. The part of
the factor every station shares (about 1.9, the uniform arm) pays everywhere and helps nowhere. The candidate is the
part ABOVE the network's own level. One more arm with the same key and engine (no build).

**Table** (`gates/nfpo/make_rel_tables.py`, outputs `tables/relative_<k>.csv`, `tables/SUMMARY_relative.txt`).
- **Factor:** max(1, sqrt(Lambda of b / median Lambda)) per station and band, from the same reading as the oracle.
- **The median** is the network's own level: over the stations of the day (or the simulator), taken separately for
  the all-elevation row and for each elevation band. A station at or under a band's median keeps factor 1 in that band
  and is decided as today.
- A band row of 1 overrides a station's `all` row above 1, as the key's lookup does.

| | 143 | 144 | 145 | 146 | 147 | sim |
|---|---|---|---|---|---|---|
| medians, all / bands 0 to 3 | 3.28 / 2.74 3.45 3.96 3.63 | 3.30 / 2.65 3.53 4.07 4.08 | 3.72 / 3.03 3.40 4.09 3.55 | 3.69 / 2.81 3.26 4.49 3.69 | 3.85 / 3.32 3.90 4.61 4.28 | 4.78 / 4.79 4.78 4.45 4.66 |
| rows above 1 (of which `all`) | 132 of 269 (27) | 132 of 269 (27) | 132 of 268 (27) | 131 of 266 (27) | 131 of 262 (27) | 149 of 298 (30) |
| largest factor | 2.36 | 2.76 | 2.35 | 2.57 | 2.65 | 1.54 |
| median of the factors above 1 | 1.21 | 1.26 | 1.21 | 1.21 | 1.21 | 1.07 |

**Arm.**
- Runs: `_rap_nfqr_<k>_6`, days 143 to 147 and the simulator. 6 h, 4 threads, priority 06, engine
  `gnss_processor_nfpo2.exe`.
- Each run differs from its control `_rap_nfq0_<k>_6` only in the key and the run paths.
- It is read beside the three existing arms.

**Decision rule.** Rules 1 to 5 of the oracle arm apply unchanged; also reported: the built-in user's 3D median by
hour. The relative arm is a candidate for an in-run estimator only if all three of these hold:
1. **It removes a material share of the 51.** Its five-day `sign_open` count falls below the control's by more than
   2 sqrt(n_arm + n_control), and its rate per 1,000 held link-hours falls too (rule 1).
2. **At a few per cent of the holds.** At most 5 % of the control's held link-epochs are lost, pooled over the five
   days and hours 1 to 6. The bar is the managing session's "a few per cent", fixed here before the run.
3. **It passes the simulator.** 0 wrong held link-epochs and 0 wrong decisions, and no more than 1 % of the held
   link-epochs lost (rule 5).

**What follows.**
- **If all three hold,** the in-run form to estimate is a RELATIVE persistence: a station against the network's
  median of the same hour. That is a ranking, which is easier to estimate than a level.
- **If not,** the remedy by widening the decision is closed, and this card says so.

**Expectation, written before the run** (`gates/nfpo/predict.py relative`, output `predict_relative.txt`).
- **The model** is the deferral model of the oracle arm, with the station's `all` row only.

| | 143 | 144 | 145 | 146 | 147 | sim |
|---|---|---|---|---|---|---|
| decisions deferred (%) | 8.0 | 13.0 | 5.7 | 7.7 | 10.0 | 0.7 |
| median delay (min) | 6.6 | 5.2 | 5.8 | 8.2 | 10.2 | 1.7 |
| held link-epochs lost, model (%) | 0.9 | 1.2 | 0.6 | 0.8 | 2.1 | 0.0 |

- **The model reads low.** It under-read the first two arms by a factor of 1.05 to 2.3, and the relative table acts
  mostly through band rows (above 1 at about half the band rows, including at stations whose `all` row is 1), which it
  does not see.
- **Field:** a loss of about 1 to 5 % a day. Clause 2 is expected to hold, narrowly.
- **Simulator:** the factors are small (median 1.07 where above 1, largest 1.54), and 0 wrong is expected. The loss is
  expected near the 1 % bar; which side of it is not predicted.
- **Clause 1:** the arm keeps the oracle's ranking at URUM00CHN (factor about 1.9), MAJU00MHL and COCO00AUS, where most
  of the oracle's removals were. It drops the common part, which by the uniform arm removed nothing net of the held
  share. A reduction of a size between the uniform arm's and the oracle's is expected; whether it clears the bar is
  what the arm measures.

## 2026-12-04: the relative arm, results

**Answer: clause 1 fails, so the remedy by widening the decision is closed.**
- **Clause 1 fails.** The relative arm has 47 `sign_open` events over the five days against the control's 51: a drop
  of 4 against the bar of 2 sqrt(47 + 51) = 19.8. Its rate is 5.83 against 6.14 per 1,000 held link-hours.
- **Clauses 2 and 3 hold.** It loses 3.0 % of the held link-epochs, against the bar of 5 %. On the simulator it has
  0 wrong and loses 0.9 %, against the bar of 1 %.
- **Reading.** The part of the oracle's factor above the network's median does not remove the contradicted holds. The
  oracle's removals came with the common part of its factor, at stations whose factor also carries the network level.
  A widening that leaves the median station alone leaves nearly all the trips.
- **No in-run estimator is built** from this card's proposal, neither of the level nor of the relative persistence.
  The ranking found by the reading and the oracle stands as a finding: the persistence marks the stations that carry
  the contradicted holds. It is not a remedy through the decision's odds.

**Runs.**
- `D:/GnssProcessorSupport/runs_gps/_rap_nfqr_{n143..n147,s}_6`: 6 h, 4 threads, priority 06, engine
  `gnss_processor_nfpo2.exe` (19ccc2f). Every run exit 0, 210 to 276 s.
- Grader `gates/nfpo/grade_nfq.py` (now with the relative arm and the built-in user), output `grade_nfq2.txt`.

| | 143 | 144 | 145 | 146 | 147 | five days |
|---|---|---|---|---|---|---|
| `sign_open`, control / relative | 12 / 11 | 8 / 8 | 9 / 9 | 9 / 10 | 13 / 9 | 51 / 47 |
| rate per 1,000 held link-hours, relative | 6.74 | 4.88 | 5.60 | 6.39 | 5.58 | 5.83 (control 6.14) |
| held link-epochs lost, relative (%) | 2.9 | 3.7 | 3.4 | 3.0 | 2.2 | 3.0 |
| first hold per ring, control / relative (min) | 51 / 54 | 52 / 47 | 37 / 39 | 44 / 44 | 40 / 40 | |

- **Rule 1 in detail.** The arm removes 15 of the control's events and adds 11.
  - The removals: 4 at MAJU00MHL on day 147, COCO00AUS twice on day 143, KRGG00ATF twice on day 144, GUAM00GUM G09 on
    day 146, and others.
  - Most of URUM00CHN's events stay: one of them is removed on days 145, 146 and 147 each, against the oracle's 12 in
    all.
- **Rule 2: held link-epochs lost, by hour 1 to 6 (%).**
  - Day 143: 21 5 1 1 0 2.
  - Day 144: 31 4 2 1 0 2.
  - Day 145: 34 4 1 1 1 2.
  - Day 146: 30 6 1 2 1 2.
  - Day 147: 13 3 1 1 1 1.
  - Simulator: 9 3 0 0 0 0.
  - The cost is ignition: hour 1 loses 13 to 34 %, and from hour 3 the loss is 2 % or less.
- **Rule 3.** Held integers differing free of frames: 0 on every day and the simulator.
- **Rule 5 (simulator).** 214,077 held link-epochs right, 0 wrong, 0 wrong decisions, no `sign_open`; 0.9 % lost.
- **Built-in user, 3D median by hour, relative against control (m)** (`arm_reading.py --hour-origin ringfix`):

| | hour 1 | 2 | 3 | 4 | 5 | 6 |
|---|---|---|---|---|---|---|
| 143 | 1.35 / 1.37 | 0.070 / 0.100 | 0.031 / 0.033 | 0.023 / 0.022 | 0.012 / 0.011 | 0.015 / 0.014 |
| 144 | 1.30 / 1.12 | 0.051 / 0.054 | 0.021 / 0.014 | 0.014 / 0.012 | 0.011 / 0.011 | 0.043 / 0.043 |
| 145 | 1.42 / 1.32 | 0.316 / 0.249 | 0.076 / 0.035 | 0.049 / 0.037 | 0.045 / 0.037 | 0.014 / 0.015 |
| 146 | 2.27 / 2.17 | 0.579 / 0.637 | 0.024 / 0.027 | 0.026 / 0.025 | 0.017 / 0.017 | 0.012 / 0.013 |
| 147 | 1.24 / 1.22 | 0.310 / 0.311 | 0.012 / 0.014 | 0.017 / 0.017 | 0.015 / 0.016 | 0.023 / 0.023 |
| sim | 0.84 / 0.84 | 0.447 / 0.132 | 0.134 / 0.132 | 0.028 / 0.029 | 0.027 / 0.028 | 0.024 / 0.025 |

- The user is level from hour 3 on four field days and on the simulator. Day 145 is worse in hours 3 to 5 (0.076,
  0.049, 0.045 against 0.035, 0.037, 0.037 m). The simulator's hour 2 is 0.447 against 0.132 m.
- For the uniform and oracle arms the same instrument gives (hour 2): simulator 1.149 and 1.149 m against 0.132; day
  146 1.695 and 1.070 m against 0.637.

**The expectation against the result.**
- **Field cost** (expected about 1 to 5 % a day): 2.2 to 3.7 %, as expected.
- **Simulator** (expected near the 1 % bar, side not predicted): 0.9 %.
- **Clause 1** (expected between the uniform arm's and the oracle's, size not predicted): 47, nearer the control than
  the uniform arm's 41.
