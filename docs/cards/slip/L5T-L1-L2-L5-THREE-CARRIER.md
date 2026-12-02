# L5T: GPS L1/L2/L5 single channel measured from the RINEX files (coverage, the L5 satellite phase bias, a slip test free of the ionosphere)

**STATUS**

- **id:** L5T
- **topic:** slip
- **status:** open
- **summary:** A measurement for the next roadmap step, GPS L1/L2/L5 single channel, from the RINEX files only (no engine). A: three-band coverage of the 55 network stations and the 17 held-out receivers on 2026 days 143 to 147. B: the phase combination free of geometry and of first-order ionosphere, IF(L1,L2) minus IF(L1,L5): the L5 satellite phase bias variation by block, and its epoch difference as a slip test in the author's form. 2026-12-02: L5 is in every file (21 satellites, 63.8 % of the network's GPS link-epochs three-band, every receiver; days flat). Block IIF's L5 phase bias varies 30 to 228 mm over a day and up to about 100 mm in an hour, fastest with the shadow; Block IIIA is flat within the estimator's floor. The unstandardized cross-section fits Student t with 1.3 degrees of freedom and catches (1,0,0) at 0.10; standardized by 1/sin(el), by the epoch's own elevation fit or by the thermal noise from the signal strengths it reaches 1.37 to 1.53 and d80 300 to 800 mm, with spikes 2.2 to 2.5 per 1,000 (correction and addendum 1, 2026-12-02 later). The hybrid of card GFI2 with m = 4 (derived) catches (0,1,0), (0,0,1) and (4,5,0) at 0.99 to 1.00 and (1,0,0) at 0.86 to 0.88, holds alpha on spikes, and keeps its rate through the day-146 burst (1.78 against the jump trigger's 43 per 1,000 at the five high-latitude stations); (1,1,1) is invisible to D. 2026-12-02 evening: the identification table with its code side (a code outlier is never read as a phase slip; a slip is read as a code outlier only for (3,4,4), 1.9 to 7.1 %) and the engine code behind `network.cycle_slip.three_carrier_m` (default off; compile checks only): a code-outlier verdict in the common-band scope, a hold then spike-or-step decision for a D flag, the support rule for the rest; on card GL5's 65 field band-5 wide-lane events it clears 61 from refloating L1/L2. 2026-12-02 afternoon, the first run on card GL5's float arm with the window fix: on the simulator every false common-band refloat becomes a code outlier (163 of 163), 0 wrong, held share unchanged; on field day 146 the held share falls 4.4 points in hour 2 with 454 common held link-epochs on other integers, from 255 L5 refloats after the GF trigger and a code-row exclusion that drops 17 station blocks at ignition on the simulator; not adopted, a one-change bisection proposed. Evening, arms A, B, C: the code row left alone ends the ignition failure (0 PD drops, 0 wrong); the L5 follow-up after IF-TD and loss of lock only takes the field's differing held integers from 454 to 0, but two sign releases of the ring fix on correct holds (scale from 5 values) and their bars take the field's second hour to 57.9 %; clean timing +8.8 %, the test's own share about 5 ms per epoch; a three-carrier veto of the GF trigger would remove 80 to 92 % of its flags on three-band links and let through about a fifth of (1,1,1) slips. Its cold part (1.2 % of steps) keeps a gross-error test: (4,5,0) at 0.99 to 1.00, single L2 or L5 cycles at 0.54 to 0.86, (1,0,0) not. Addendum 2: the IIF bias change grows as a rate (variance slope about 2 to 1 h), bends over by 3 h, and is 2 to 5 times larger in the shadow hour; equivalent random-walk q 1e-8 (5 min) to 6e-7 m^2/s (1 h, shadow) as L5 phase.
- **dates in the text:** 2026-12-02 (pre-registration, results, correction, addenda 1 and 2, the identification table and the engine code)
- **knobs / posture:** none armed. New key `network.cycle_slip.three_carrier_m` (default 0, ledger UNVALIDATED); no run of the engine.
- **code:** 2026-12-02 evening: `include/network/slip/ThreeCarrier.hpp`, `src/core/network/slip/ThreeCarrier.cpp`, the code-outlier outcome in the common-band scope, the hold in the station split; branch `qc/l5-three-carrier-2026-12-02` (from `int/2026-12-01` at `9b33eac`), worktree `D:/GnssProcessorSupport/worktrees/l5_three`. Scripts: `D:/GnssProcessorSupport/gates/l5_three/`.
- **run dirs:** none. Read: the RINEX files `C:/GnssProcessor/data/2026-14{3..7}/obs/`, the CODE SP3 of each day, `data/static/atx/igs20.atx`; station lists of `D:/GnssProcessorSupport/runs_gps/_rap_usd_n14{3..7}_6/arm.json` and the held-out receivers of `_rap_agu3_pppGps0_*`.
- **source:** the managing session's order of 2026-12-02 07:40 (`local_b007c645`): the author chose L1/L2/L5 single channel before all channels on L1/L2. The network side is card GL5. The author's words on the slip test: "We never found a better phase-only combination as replacement. The main problem is ionospheric contamination."

**Outcome.** L5 is recorded by every network and held-out receiver on 21 satellites (63.8 % of GPS link-epochs three-band; the JAVAD receivers lack G13's L5). The combination IF(L1,L2) - IF(L1,L5) shows Block IIF's L5 phase bias moving up to about 100 mm in an hour, fastest with the shadow, and Block IIIA flat; the IIF change grows as a rate to an hour, not as a random walk. As a slip test its epoch difference is free of the ionosphere: in the author's cross-section form, unstandardized or standardized by elevation or signal strength, its tails stay too heavy to catch small slips; with each link's own variance over 4 values (m derived) it catches every single-carrier slip, holds alpha on spikes and does not react to the day-146 burst. Equal slips on the three carriers stay invisible to it; the L1/L2 jump trigger covers them. The engine form (default off, not yet run) reads an MW flag no phase-only test confirms as a code outlier, holds a lone D flag one epoch and refloats only a step, and refloats L5 alone where no L1/L2 phase detector fired.

> Results are appended TO THIS FILE, below the text, under dated headings.

## 1. Questions and method, fixed before the data

**A. Coverage.** Per station: receiver type, the L5 channel recorded (5Q, 5X, 5I), the share of GPS link-epochs above
the 15 degree mask of the network runs (`processing.elevation_mask_deg`) with code and phase on three bands. Per
satellite: block, the same share, and per epoch the number of network stations with it on three bands (minimum and
median over the 6 h network window, 00:00 to 06:00, and over the day, at epochs where at least one network station
tracks it). Stations with no L5; days ranked by three-band link-epochs; the share of the network's link-epochs on the
satellites with L5. One channel per band, in the network's order: L1C; L2W, L2L, L2X, L2S; L5Q, L5X, L5I.

**B. The combination** D = IF(L1,L2) - IF(L1,L5) in metres per link. Geometry, the clocks, the troposphere and the
first-order ionosphere cancel; what remains is a constant per arc (ambiguities, receiver and satellite phase biases),
the time-varying satellite and receiver L5 phase biases, multipath and noise.

1. *The satellite's L5 phase bias variation.* Arcs de-meaned; per satellite the network median against time, by block,
   with the Earth-shadow flag and the Sun's angle to the orbit plane. Numbers, no fitted model: peak to peak over the
   6 h window and the day, the largest change in 30 s, 5 min and 1 h.
2. *As a slip test.* The epoch difference dD of each link. The test: the same epoch's cross-section of the station's
   other links, robust location and scale, Student t with degrees of freedom estimated by the shared routine
   (`network/qc/CrossSectionTest`, here its Python replay), alpha 1e-3 (the stated false-trip level of card GFI, stage 2).
   Reported: the measured false-alarm rate against alpha with its binomial interval (quiet and disturbed stretches, the
   high-latitude links of card GFI included); detection by planted slip class, among them (1,0,0), (0,1,0), (0,0,1),
   (1,1,1) and (4,5,0); the smallest detectable step at power 0.8; the blind set (integer triples under it), alone and
   jointly with the wide-lane and IF-TD tests.
3. *One comparison.* The adopted jump trigger and this test on the same links of a disturbed stretch: flags per day,
   planted slips caught.

## 2026-12-02: results (A, B1, B2, B3), from the RINEX files only

Scripts and outputs: `D:/GnssProcessorSupport/gates/l5_three/` (`l5_lib.py` reader, SP3, blocks, Sun; `a_coverage.py`,
`a_summary.py`, `out_a/`; `b_lib.py` the combination and the test; `b1_bias.py`, `out_b1/`, `out_b1_hyb4/`;
`b2_test.py`, `b2h_hybrid.py`, `b2_blind.py`, `out_b2/`). No engine run, no ticket (single Python processes).

### A. Coverage (`out_a/stations.csv`, `satellites.csv`, `days.csv`, `summary.txt`)

- 21 satellites carry L5: Block IIF G03 G06 G08 G09 G10 G24 G25 G26 G27 G30 G32 and Block IIIA G01 G04 G11 G13 G14
  G18 G20 G21 G23 G28; none of the IIR. They carry 65.2 % of the network's GPS link-epochs above the mask, and 97.9 %
  of those are three-band: 63.8 % of all GPS link-epochs.
- Every one of the 55 network stations and the 17 held-out receivers records L5 on every day. Channel 5Q: 27 network
  stations and 6 held-out receivers (Septentrio, Leica); 5X: 28 and 11 (JAVAD, Trimble); 5I: none.
- Three-band share on the L5 satellites 0.95 to 1.00 for every station except PALM00ATA (POLARX5, 0.52: L5 on about
  half of its epochs) and HKSL00HKG (GR50, 0.90).
- The 15 JAVAD stations record no L5 on G13: its share is 0.75 (others 0.96 to 0.99). Network stations with a
  satellite on three bands at an epoch it is tracked: G13 at least 2 (median 7); the others at least 4 over the day
  (medians 11 to 13) and at least 4 over the 6 h window (medians 7 to 25).
- Days by network three-band link-epochs: 144 832,049; 143 831,804; 145 831,775; 146 830,509; 147 825,396 (within
  0.8 %): coverage does not choose the field day.

### B. The combination D = IF(L1,L2) - IF(L1,L5)

Coefficients on the phases in metres: 0.2851, -1.5457, 1.2606. Steps of single slips: (1,0,0) 54.3 mm, (0,1,0)
-377.5 mm, (0,0,1) 321.2 mm, (4,5,0) -1,670 mm; **(1,1,1) moves D by -2.0 mm** and (2,2,2) by -4.0 mm, so equal
slips on the three carriers are invisible to D by construction.

### B1. The L5 satellite phase bias (`out_b1_hyb4/b1_table.csv`; steps cut by the B2 hybrid's flags)

Three estimators per satellite and day: `cmed` the network median of the unflagged steps, cumulated (robust to one
station's break; walks a little); `cum` the network mean, cumulated (telescopes, but one unflagged station break moves
it: up to 4 m on one IIIA satellite-day); `arc` the literal form (arcs of at least 20 epochs de-meaned, network
median). Median over satellite-days, with the range:

| | p2p 6 h (cmed) | p2p day (cmed) | p2p day (arc) | largest 30 s (cmed; p99) | largest 5 min (cmed; p99) | largest 1 h (cmed; p99) |
|---|---|---|---|---|---|---|
| Block IIF | 80 mm (19 to 197) | 124 mm (30 to 228) | 72 mm (21 to 141) | 6.3 mm; 3.4 | 14.2 mm; 8.3 | 50 mm (19 to 106); 45 |
| Block IIIA | 27 mm (15 to 52) | 59 mm (35 to 113) | 16 mm (12 to 27) | 7.7 mm; 3.9 | 13.8 mm; 8.1 | 27 mm (19 to 50); 21 |

- At 30 s and 5 min both blocks sit at the same level: the estimator's noise (the network median of about 12
  stations), not the satellite. The IIF signal appears at the hour scale.
- Block IIIA is flat within that floor: its day-long p2p of 59 mm (cmed) is the median's walk; the arc form gives 16 mm.
- Block IIF by satellite (cmed, largest 1 h change, median over days): G08 102 mm, G03 83, G27 82, G10 76; G09 54, G26
  50, G06 49, G25 43, G32 40, G24 31, G30 29.
- Earth shadow (cylindrical, Sun from the almanac formula): IIF G03, G08 (|beta| down to 4.6 deg), G10, G27 and IIIA
  G21, G23. For the eclipsing IIF, the largest 1 h change in the shadow or the 30 minutes after it is 66 to 99 mm, the
  satellite's largest of the day: the fastest IIF variation comes with the shadow. IIIA in the shadow: 6 to 14 mm in
  1 h. One IIIA value (G21, day 147, 77 mm in 30 s) is an unflagged station break in the mean estimator, not the
  satellite.
- The first B1 pass cut the steps with the cross-section form's flags (`out_b1/`): slips of -1.55 m (KIT300UZB G27),
  -0.36 m (SOLO00SLB G20, a (0,1,0)) and a station-wide break at WIND00NAM passed it unflagged and moved the series;
  that pass is kept only as the record of why the cut was changed.

### B2. D's epoch difference as a slip test

**The author's form (the epoch's cross-section).** Station leave-one-out median and MAD, Student t fitted on the
network's pool at the epoch (the shared routine's replay), alpha 1e-3. The fitted degrees of freedom are 1.33 to 1.35
on every day: links of one station at one epoch differ in noise (the flag rate falls from 3.9 per 1,000 at 15 to 20 deg
to 1.8 above 45 deg), so the pool is a scale mixture, as card GFI2 found for the geometry-free step. A step must be 335
mm to be caught at power 0.8 (scale 2.5 mm); (1,0,0) is caught at 0.10, (0,0,1) at 0.78. Flags 2.46 to 2.62 per 1,000
per day (3.06 in the day-146 burst), 94 % of them one-epoch spikes. Slips of 0.36 to 1.55 m on noisy stations stay
above alpha under these tails. This form does not carry the test.

**The hybrid of card GFI2** (the link's own variance over its last m unflagged values, Student t with m degrees of
freedom; the cross-section before m values). m derived on day 144 (`out_b2/b2h_derive_144.csv`): the smallest m that
detects (1,0,0), the smallest single-carrier step, at power 0.8 and keeps the spike rate's interval reaching 1 per
1,000. m 3 detects (1,0,0) at 0.70; **m 4** at 0.87 (high-latitude 0.80), spikes 0.95 [0.89, 1.02]; the spike rate
grows with m (1.85 at m 20). The same m as card GFI2, found independently.

Results at m = 4 (`out_b2/b2h_m4.csv`); a flag is a STEP when the two-epoch change is also flagged (the level moved),
else a SPIKE:

| stretch | flags per 1,000 [95 %] | spikes per 1,000 [95 %] | (1,0,0) | (0,1,0) | (0,0,1) | (1,1,1) | (4,5,0) | d80 |
|---|---|---|---|---|---|---|---|---|
| quiet day 144, all | 1.74 [1.65, 1.83] | 0.95 [0.89, 1.02] | 0.88 | 1.00 | 1.00 | 0.00 | 1.00 | 45 mm |
| quiet day 144, five high-latitude stations | 1.82 [1.54, 2.14] | 1.06 [0.85, 1.31] | 0.80 | 1.00 | 1.00 | 0.00 | 1.00 | 56 mm |
| day 146 burst 00:00 to 02:00, all | 1.60 [1.30, 1.94] | 0.82 [0.62, 1.08] | 0.85 | 1.00 | 0.99 | 0.00 | 1.00 | 50 mm |
| day 146 burst, five high-latitude stations | 1.78 [0.89, 3.18] | 0.97 [0.36, 2.11] | 0.69 | 0.99 | 0.99 | 0.00 | 1.00 | 71 mm |
| days 143 to 147, all (range) | 1.74 to 1.78 | 0.95 to 1.02 | 0.86 to 0.88 | 1.00 | 1.00 | 0.00 | 1.00 | 45 to 47 mm |

- The measured false-alarm rate lies between the spike rate (at alpha on every stretch: its interval reaches 1 per
  1,000) and all flags (1.6 to 1.8 per 1,000). The remainder are level changes of one link in a combination free of
  geometry, clocks, troposphere and first-order ionosphere, with the receiver's common term taken out by the centre:
  slips or phase-bias jumps, which cannot be told apart without truth.
- The ionosphere does not reach it: at the five high-latitude stations the rate in the day-146 burst (1.78) equals the
  quiet days' (1.62 to 1.82), where the armed jump trigger goes from 4.8 to 43 per 1,000 (B3).

**Blind set** (`out_b2/blind_summary.txt`; triples |n_k| <= 10 under d80; the MW threshold measured from the engine's
traces is 1.05 to 1.17 m, so MW misses one wide-lane cycle; IF-TD sits at its floor of 0.107 m, which is one (1,1)
slip):
- hybrid, quiet day, all links (d80 45 mm): 52 of 4,630 triples blind alone, lowest order (1,1,1) 2 mm, (2,2,2),
  (6,0,-1), (7,1,0), (3,3,3); **jointly with MW and IF-TD: (1,1,1) only.**
- hybrid, burst at the high-latitude stations (d80 71 mm): 84 alone (adding (1,0,0) 54 mm and (0,1,1) 56 mm); jointly
  (1,1,1), (3,4,4) 62 mm and (4,5,5) 64 mm.
- the cross-section form (d80 335 to 531 mm): 391 to 616 alone; jointly 8 to 10, among them (0,0,1) and (1,1,0).

### B3. The armed jump trigger and the hybrid D test on the same links (three-band, above the mask)

| stretch | jump trigger flags (per 1,000) | D test flags (per 1,000) |
|---|---|---|
| days 143 to 147, all 55 stations, per day | 1,069 to 1,957 (1.29 to 2.39) | 1,392 to 1,435 (1.74 to 1.78) |
| days 143 to 147, five high-latitude stations, per day | 393 to 1,172 (4.8 to 14.4) | 131 to 148 (1.62 to 1.82) |
| day 146 burst, five high-latitude stations | 266 (43.0) | 11 (1.78) |

Planted triples, caught by the trigger / by the D test: (1,0,0) 0.97 to 0.99 / 0.86 to 0.88 (burst high latitude 0.77 /
0.69); (0,1,0) 0.98 to 0.99 / 1.00; (0,0,1) 0.00 / 1.00; (1,1,1) 0.84 to 0.88 / 0.00 (burst high latitude 0.19 / 0.00);
(4,5,0) 1.00 / 1.00. The two are complementary: D catches what touches L2 or L5 alone and is free of the ionosphere;
the geometry-free L1/L2 step carries (1,1,1), which D cannot see, and loses it where the ionosphere is active.

### Fixed by hand, each with its reason

- alpha 1e-3: the stated false-trip level of card GFI, stage 2.
- the 15 degree mask: the network runs' `processing.elevation_mask_deg`.
- at least 3 other links for a cross-section scale: card GFI2's smallest set whose MAD tolerates one other slipped link.
- the tail fit's 95 % point: the shared routine's fit point.
- the arc form's shortest arc, 20 epochs: an arc mean from fewer values is left out of the literal estimator (the
  cumulated estimators do not use it).
- the plant count (20,000 per stretch), the step grid (121 steps, 1 mm to 1 m) and the lattice |n_k| <= 10 are the
  measurement's resolution, not a decision.
- m = 4 is derived (above); the spike and step split uses the same test on the two-epoch change, with no threshold of
  its own.

## 2026-12-02 (later): correction, the standardized cross-section, the cold part, and the bias change against lag

### Correction to B2

The text above says the author's form "does not carry the test". That was not shown. The form includes a
standardization that carries the known variance differences between links; the run above pooled the raw steps of links
at different elevations, and its 1.33 degrees of freedom are that mixture. What was shown is that the UNSTANDARDIZED
cross-section does not carry the test (the managing session's objection, 08:30). The standardized forms follow.

### Addendum 1. The standardized cross-section (`a1_std.py`, `out_a1/a1_all.csv`, `a1_<doy>_notes.txt`)

Each link's step y is divided by g before the station's leave-one-out median and MAD; the rest of the test is
unchanged (Student t fitted on the network's pool at the epoch, alpha 1e-3). Standardizations:
- `el`: g = 1 / sin(el), the armed phase model (`StochasticModel`: variance proportional to sin(el)^(-2 power),
  `filter.phase_elevation_power` 1).
- `elfit`: g = (1 / sin(el))^b, b the epoch's own least-squares slope of log|v| on log(1 / sin el) over the network's
  pool (v the step minus its station's raw leave-one-out median); no past-day fit. b has a median of 0.92 to 0.94 per
  day, with 5 to 95 % from 0.64 to 1.25.
- `snr`: g = sqrt(sigma_D(t)^2 + sigma_D(t-1)^2), with sigma_D^2 = sum of a_k^2 lambda_k^2 / 10^(S_k / 10) over the three
  carriers' RINEX signal strengths: the thermal carrier noise up to the receiver class's loop constant, which the
  cross-section's robust scale carries. Every tested step has the three signal strengths.

The same 0.80 million steps per day are tested by every form. Ranges over days 143 to 147:

| form | nu | flags per 1,000 | spikes per 1,000 | d80 | (1,0,0) | (0,1,0) | (0,0,1) | (1,1,1) | (4,5,0) |
|---|---|---|---|---|---|---|---|---|---|
| raw, all | 1.33 to 1.35 | 2.46 to 2.62 | 2.31 to 2.43 | 335 to 355 mm | 0.10 to 0.11 | 0.84 to 0.86 | 0.78 to 0.80 | 0.00 | 1.00 |
| el, all | 1.51 to 1.53 | 2.46 to 2.57 | 2.31 to 2.45 | 316 to 335 mm | 0.16 to 0.17 | 0.85 to 0.87 | 0.80 to 0.82 | 0.00 | 1.00 |
| elfit, all | 1.51 to 1.53 | 2.46 to 2.55 | 2.32 to 2.43 | 299 to 316 mm | 0.16 to 0.17 | 0.86 to 0.88 | 0.81 to 0.83 | 0.00 | 1.00 |
| snr, all | 1.35 to 1.37 | 2.32 to 2.48 | 2.22 to 2.37 | 473 to 501 mm | 0.19 | 0.73 to 0.75 | 0.69 to 0.71 | 0.00 | 0.97 |
| raw, high latitude | 1.33 to 1.35 | 1.78 to 2.19 | 1.72 to 2.16 | 376 to 473 mm | 0.05 to 0.07 | 0.72 to 0.81 | 0.63 to 0.73 | 0.00 | 1.00 |
| el, high latitude | 1.51 to 1.53 | 1.81 to 2.08 | 1.76 to 1.99 | 376 to 447 mm | 0.09 to 0.12 | 0.74 to 0.81 | 0.67 to 0.75 | 0.00 | 0.99 to 1.00 |
| elfit, high latitude | 1.51 to 1.53 | 1.65 to 2.11 | 1.59 to 2.08 | 376 to 447 mm | 0.09 to 0.12 | 0.75 to 0.82 | 0.68 to 0.76 | 0.00 | 0.99 to 1.00 |
| snr, high latitude | 1.35 to 1.37 | 1.77 to 2.39 | 1.74 to 2.32 | 562 to 668 mm | 0.11 to 0.14 | 0.64 to 0.69 | 0.59 to 0.64 | 0.00 | 0.95 to 0.97 |

Day-146 burst, 00:00 to 02:00, all links / five high-latitude stations: raw 3.06 / 2.75 per 1,000 (d80 355 / 531 mm);
el 2.33 / 2.75 (335 / 501 mm); elfit 2.50 / 1.94 (316 / 501 mm); snr 2.37 / 3.72 (531 / 794 mm).

- Standardizing by elevation lifts the fitted degrees of freedom from 1.33 to 1.52 and shortens d80 by 5 to 11 %;
  (1,0,0) goes from 0.10 to 0.16. Standardizing by the signal strengths does less (1.37) and lengthens d80, because
  the signal strength of the semi-codeless L2W enters with D's largest coefficient (-1.55).
- No standardized form brings the spikes to alpha: 2.2 to 2.5 per 1,000 over the network against 0.95 to 1.02 for the
  hybrid. The variance a link carries beyond its elevation and its signal strengths (multipath, the link's own
  tracking) differs between the links of one station at one epoch. A known function of elevation or of signal
  strength does not carry it; the link's own recent values do (B2, the hybrid).

**The hybrid's cold part** (m = 4). 1.2 % of the tested steps fall before the link holds 4 values (2.9 to 3.0 % in the
day-146 burst window); they are arcs' first steps, mostly rising satellites at low elevation. Detection on those steps
by the fallback, days 143 to 147, all links / five high-latitude stations:

| fallback | (1,0,0) | (0,1,0) | (0,0,1) | (4,5,0) |
|---|---|---|---|---|
| raw cross-section | 0.10 to 0.11 / 0.05 to 0.07 | 0.85 to 0.86 / 0.73 to 0.83 | 0.79 to 0.80 / 0.66 to 0.76 | 1.00 / 1.00 |
| el | 0.07 to 0.09 / 0.02 to 0.05 | 0.64 to 0.67 / 0.47 to 0.53 | 0.57 to 0.61 / 0.39 to 0.46 | 0.99 / 0.97 to 0.99 |
| elfit | 0.07 to 0.09 / 0.02 to 0.04 | 0.66 to 0.69 / 0.48 to 0.55 | 0.58 to 0.62 / 0.40 to 0.45 | 0.99 / 0.97 to 0.99 |
| snr | 0.06 to 0.08 / 0.02 to 0.03 | 0.41 to 0.45 / 0.33 to 0.41 | 0.37 to 0.40 / 0.27 to 0.34 | 0.83 to 0.86 / 0.84 to 0.86 |

In the day-146 burst: raw 0.09, 0.82, 0.76, 1.00 (all links) and 0.01, 0.61, 0.54, 0.99 (high latitude). A cold start
keeps a gross-error test for D: a slip of a metre or more ((4,5,0)) is caught at 0.99 to 1.00 by the raw fallback, and a
single L2 or L5 cycle at 0.54 to 0.86. A single L1 cycle (54 mm) is not caught before the link has 4 values. The
standardized fallbacks catch less on these steps: they rightly scale down a low-elevation step against higher links,
and the fixed step then stands out less.

### Addendum 2. The L5 satellite phase bias change against lag (`a2_lag.py`, `out_a2/a2_table.csv`, `a2_summary.txt`)

Series: B1's `cmed` (the network median of the hybrid-unflagged steps, cumulated), days 143 to 147 pooled. Statistic:
the mean square of b(t + lag) - b(t) (a random walk gives q times lag). Shadow: pairs starting in the Earth's shadow or
the 30 minutes after its exit; out: neither end in that window. The floor is Block IIIA (all its satellites and epochs,
flat in B1), subtracted as a variance; it includes G13's thinner network and any real IIIA motion, so the IIF excess
is a lower bound.

RMS change in D (mm):

| | 30 s | 5 min | 15 min | 30 min | 1 h | 3 h |
|---|---|---|---|---|---|---|
| floor, Block IIIA | 1.30 | 2.72 | 4.17 | 5.63 | 7.76 | 13.39 |
| G08 out / shadow | 1.04 / 1.50 | 3.81 / 7.60 | 10.10 / 20.70 | 19.52 / 38.34 | 37.36 / 58.84 | 92.12 / 75.15 |
| G03 out / shadow | 1.12 / 1.63 | 3.50 / 6.63 | 8.60 / 17.48 | 16.28 / 31.32 | 30.95 / 43.48 | 74.29 / 58.15 |
| G27 out / shadow | 1.05 / 1.45 | 3.41 / 6.42 | 8.29 / 17.33 | 15.57 / 32.44 | 29.33 / 50.88 | 77.84 / 51.03 |
| G10 out / shadow | 0.97 / 1.40 | 3.26 / 6.08 | 8.16 / 16.20 | 15.36 / 29.98 | 29.18 / 43.88 | 66.78 / 55.89 |
| G06, G09 | 1.04, 1.06 | 3.00, 3.02 | 6.67, 6.93 | 12.07, 12.71 | 22.10, 23.58 | 47.17, 47.85 |
| G25, G26, G32 | 1.19, 1.08, 1.06 | 3.05, 2.80, 2.80 | 6.35, 6.00, 5.83 | 11.13, 10.71, 10.37 | 20.04, 19.85, 18.96 | 40.21, 45.03, 41.40 |
| G24, G30 | 1.18, 1.01 | 2.59, 2.22 | 4.20, 3.49 | 6.39, 5.00 | 10.37, 7.63 | 22.83, 14.64 |

Equivalent random-walk q, (IIF - floor) / lag, as L5 phase (m^2/s; in D units multiply by 1.2606^2 = 1.589):

| | 5 min | 15 min | 30 min | 1 h | 3 h |
|---|---|---|---|---|---|
| G08 out / shadow | 1.5e-8 / 1.1e-7 | 5.9e-8 / 2.9e-7 | 1.2e-7 / 5.0e-7 | 2.3e-7 / 6.0e-7 | 4.8e-7 / 3.2e-7 |
| G03 out / shadow | 1.0e-8 / 7.7e-8 | 4.0e-8 / 2.0e-7 | 8.2e-8 / 3.3e-7 | 1.6e-7 / 3.2e-7 | 3.1e-7 / 1.9e-7 |
| G27 out / shadow | 9.0e-9 / 7.1e-8 | 3.6e-8 / 2.0e-7 | 7.4e-8 / 3.6e-7 | 1.4e-7 / 4.4e-7 | 3.4e-7 / 1.4e-7 |
| G10 out / shadow | 6.8e-9 / 6.2e-8 | 3.4e-8 / 1.7e-7 | 7.1e-8 / 3.0e-7 | 1.4e-7 / 3.3e-7 | 2.5e-7 / 1.7e-7 |
| G06, G09 | 3.3e-9, 3.6e-9 | 1.9e-8, 2.1e-8 | 4.0e-8, 4.5e-8 | 7.5e-8, 8.7e-8 | 1.2e-7, 1.2e-7 |
| G25, G26, G32 | 4.1e-9, 8.9e-10, 9.4e-10 | 1.6e-8, 1.3e-8, 1.2e-8 | 3.2e-8, 2.9e-8, 2.7e-8 | 6.0e-8, 5.8e-8, 5.2e-8 | 8.4e-8, 1.1e-7, 8.9e-8 |
| G24, G30 | 0, 0 | 1.9e-10, 0 | 3.2e-9, 0 | 8.3e-9, 0 | 2.0e-8, 2.0e-9 |

At 30 s no IIF satellite rises above the floor, except in the shadow (q 6e-9 to 2.1e-8 as L5 phase).

- **Out of the shadow the change grows faster than a random walk.** The local log-log slope of the excess variance is
  2.1 to 3.4 from 5 to 15 min (the 5 min excess is small), 2.0 to 2.2 to 30 min and 1.9 to 2.0 to 1 h on every IIF
  satellite: a rate, a smooth variation, so the equivalent q grows with the lag (15 to 65 times from 5 min to 1 h). By
  3 h the slope falls to 1.3 to 1.8: the variation bends over on the scale of the orbit (periodic).
- **In the shadow window** the slope is 1.6 to 2.0 to 30 min, then 1.0 to 1.3 to 1 h and 0.5 to -0.04 to 3 h: a
  bounded excursion over the shadow hour. Its equivalent q peaks at 30 min to 1 h (3.0e-7 to 6.0e-7 as L5 phase), 2 to
  5 times the same satellite's out-of-shadow value.
- G24 and G30 (beta 72 to 74 deg) stay near the floor to 30 min.
- A single random-walk q therefore cannot follow the IIF L5 bias at every lag: a q matched at 1 h is 15 to 65 times the q
  matched at 5 min, and the shadow hour needs 2 to 5 times more than the same satellite out of it. The choice of process is card
  GL5's.

## 2026-12-02 (evening): the identification table with its code side, the engine code (hold, then spike or step), the user side

### Item 1. Which detectors fire together, and the refloat rule (`id_table.py`, `jt_probs.py`, `id_rule.py`, `out_id/`)

The three-carrier test says that a link moved, not which carrier. On 20,000 tested link-epochs per sample (day 144
all links, two independent samples; day 146 00:00 to 02:00 at the five high-latitude stations), each planted class
was tested by every detector on the same link-epoch:
- D: card L5T's hybrid, m 4.
- MW12, MW15, MW25: the wide-lane combinations of each pair from the RINEX phases and codes. Each fires when the
  deviation from the median of the arc's previous 20 values passes 8 robust sigmas of those values
  (`estimation.cycle_slip.mw_sigma_multiplier` 8).
- IF12, IF15: IF-TD on the L1/L2 and L1/L5 pairs, at the pair's floor (the IF step of one (1,1) slip of that pair, the
  median threshold of the engine's trace), with the trace's noise.
- JT: the L1/L2 jump trigger in its hybrid form (card GFI2, m 4, T > 0), drawn at its detection of (n1, n2) replayed
  by card GFI2's own code on the engine's traces (`out_id/jt_probs.csv`; (1,1) 0.96 quiet and 0.73 in the burst;
  (4,5) 0.99 and 0.91).

The detector patterns per class are in `out_id/patterns.csv`. In short, D fires on every class but the equal slips,
and the two classes it splits are told apart by the L1/L2 detectors:
- (0,0,1) gives D+MW25+IF15 (0.65) or D+MW15+MW25+IF15 (0.34), with no L1/L2 detector.
- (1,0,0) and (0,1,0) always carry IF12 and JT. (1,1,1), (2,2,2) and (3,3,3) never carry D; they carry JT, IF12 or
  IF15.
- (1,1,0) and (4,5,0) give the L5-only pattern exactly when JT and IF12 miss: (1,1,0) = (0,0,-1) + (1,1,1), and only
  the L1/L2 detectors see the (1,1,1).

**The union rule** (each pattern refloats every carrier slipped in any class that produced it on sample A) collapses:
almost every pattern maps to all three carriers, so it releases the clean L1/L2 pair for most L5-only slips. Detector
noise makes the patterns overlap.

**The support rule** (from the detectors' carriers and D's blindness to equal slips; no threshold):

| detectors that fired | refloat |
|---|---|
| any of MW12, IF12, JT (an L1/L2 detector) | L1, L2 and L5 |
| else any of D, MW15, MW25, IF15 | L5 only |
| none | nothing |

Misidentification by class (`out_id/misid_rules.txt`; day 144 sample B / day 146 burst at the high-latitude stations):

| class | slipped carrier left in | clean L1/L2 released for an L5-only slip |
|---|---|---|
| (1,0,0), (0,1,0), (1,0,1), (0,1,1), (2,0,0), (2,1,1), (1,2,2), (5,0,-1), (6,0,-1), (7,1,0), (2,2,2), (3,3,3) | 0 / 0 | |
| (0,0,1), (0,0,2) | 0 / 0 | 0.0006 / 0.0022 |
| (1,1,0) | 0.022 / 0.130 | |
| (1,1,1) | 0.020 / 0.143 (of which nothing fired: 0.011 / 0.068) | |
| (4,5,0), (4,5,5), (3,4,4) | 0.004 to 0.005 / 0.052 to 0.059 | |
| (7,9,0), (7,9,7), (7,9,9) | 0.0003 to 0.0004 / 0.0045 to 0.0055 | |
| no slip | any refloat 0.0012 / 0.0041 | |

Every L1/L2 slip also refloats a clean L5 (reset, not repair): the L5 of a link whose L1/L2 moved cannot be cleared,
because an equal slip is invisible to D. The left-in rate of (1,1,0) and (1,1,1) is the probability that the jump
trigger and IF-TD on L1/L2 both miss (1,1). It is a limit of the detectors, not of the rule.

### Requirement A. The code side of the identification (`id_code.py`, `out_id/code_table.csv`, `code_summary.txt`)

MW carries code; D and IF-TD are phase only. Each pattern is classified by the engine's rule:
- **phase slip:** any of D, IF12, IF15 fired. The carriers follow the support rule.
- **code outlier:** no phase-only test fired and an MW pair did. The code signal is the one common to the two flagged
  pairs (MW12 and MW15: C1; MW12 and MW25: C2; MW15 and MW25: C5); one pair or all three: undecided.
- **JT alone:** a phase slip on L1, L2 and L5 (the equal-slip family).
- **nothing.**

The jump trigger does not confirm a phase slip where MW fired: its statistic carries the MW step, and in the engine
it decides after the common-band verdict. Planted code outliers of 2, 5 and 10 m on C1, C2 or C5 move the MW pairs
by -f_a / (f_a + f_b) times the error, and move neither D nor IF-TD.

| plant | read as phase slip | read as code outlier, right signal | code outlier, undecided | nothing |
|---|---|---|---|---|
| every slip class except (3,4,4), (1,1,1) | 1.00 (day 144) / 1.00 (burst) | 0 | 0 to 0.0003 | 0 |
| (3,4,4) | 0.98 / 0.92 | (read as C1) 0.007 / 0.032 | 0.012 / 0.038 | 0.0006 / 0.013 |
| (1,1,1) | 0.989 / 0.932 | 0.0001 / 0.0005 | 0.0001 / 0.0005 | 0.011 / 0.066 |
| code +2 m (C1, C2, C5) | 0 | 0.34 to 0.49 | 0.18 to 0.35 | 0.31 to 0.36 |
| code +5 m | 0 | 0.86 to 0.93 | 0.04 to 0.11 | 0.02 to 0.03 |
| code +10 m | 0 | 0.97 to 1.00 | 0.004 to 0.027 | 0.001 to 0.009 |
| unplanted (no slip, D quiet) | 0 / 0 | 0.0001 / 0.0011 | 0.0006 / 0.0019 | 0.9991 / 0.9964 |

- A code outlier is never read as a phase slip.
- A slip is read as a code outlier only in (3,4,4): D just misses its 62 mm step, IF-TD is blind to it, and only MW
  shows it. That is 1.9 % on the quiet day and 7.1 % in the burst, a slipped carrier left in.
- On unplanted data the code-outlier pattern appears on 0.07 % of quiet link-epochs and 0.30 % in the burst,
  mostly undecided.

### Requirement B and item 2. Engine code (branch `qc/l5-three-carrier-2026-12-02`; compile checks only, no arm, no run)

Compile checks: Debug `gnss_tests` built clean (tickets `l5t-build1` to `-build3` at priority 3, two slots); unit suites ThreeCarrier, GfArcJump*, CrossSectionTail, StudentT, ConfigMemberDump*, ConfigAskedVsInEffect*, CommonBand*: 140 passed, 0 failed. `nom_epoch_lint.py` and `nom_n4_verify.py --whole` PASS. No Release build, no run.

Key `network.cycle_slip.three_carrier_m` (int, default 0: off and identical; ledger UNVALIDATED). m = 4, derived as
in B2 (the smallest m detecting (1,0,0) at power 0.8 with the spike rate's interval reaching alpha).

**Code.** `include/network/slip/ThreeCarrier.hpp` (banner: the combination, the test, the satellite-wide move, the
response, scope, state) and `src/core/network/slip/ThreeCarrier.cpp`, in two PASS A stages:
- **The test** (`passAThreeCarrierTestStage`, before the common-band verdict):
  - D and its step for every three-band arc, with the station's leave-one-out centre.
  - The cold Student t fitted on the network's pool (`network/qc/CrossSectionTest`).
  - The resolution of the previous epoch's holds; the tests; the holds opened.
  - The per-link results in `RawSlipEpoch::three_carrier` and the hold sigmas in `NetStation::tc_hold_phase_sigma_m`.
  - It reuses the jump trigger's `gfArcJumpLooCentreScale`, `gfArcJumpMedian` and `math/StudentT`: one owner, no
    copy.
- **The code-outlier rule**, in the common-band scope (`CommonBandScope.cpp`, outcome `CodeOutlier`). On a tested
  three-band arc, an MW flag with no D flag or held step, no IF-TD flag and no loss of lock is narrowed to no phase
  band, so no drain refloats the arc. It writes a `T0_band_scope` row with action `code_outlier`, the code signal,
  the MW pairs and D's p, and is counted by signal. It acts with the scope armed (the GPS-only reference files arm
  it) and is unreachable with the key off.
- **The response** (`passAThreeCarrierStage`, after the GF jump trigger):

  | detectors this epoch | response |
  |---|---|
  | an L1/L2 phase detector (IF-TD on L1/L2, the GF trigger, loss of lock) and D (flag, held step or unresolved) | L1, L2 and L5 now; a hold just opened is closed (`D+L12`) |
  | an L1/L2 phase detector, no D | L5 now (`L12`) |
  | D alone | HOLD: nothing freed; the L5 row folds this epoch at a sigma of at least the L5 phase step D implies, \|v\| / 1.2606; the ambiguity is kept |
  | a hold from the previous epoch | the two-epoch change D(t+1) - D(t-1), centred by the two steps' station centres and scaled with the flagged step's law, at alpha: SPIKE (nothing freed, the hold ends) or STEP (L5 freed, `D`) |
  | a hold with no step at t+1 (gap, loss of lock, signal change, satellite absent, fewer than 3 others) | UNRESOLVED: L5 freed |

  - The split applies the hold as `w = min(w, 1 / sigma_hold^2)` on that phase row, so the column and the carried
    ambiguity stay.
  - A spike's return step is not tested, and neither half of a spike nor a step's level change enters the own
    history.
  - Each edge is a `T1_three_carrier` event row (hold, spike, step, unresolved, refloat) with the station,
    satellite, pattern, signals asked and freed, step, centred step, scale, warm or cold, the L1/L2 flag and the
    p-value. Counters: holds, spikes, steps, unresolved, holds overtaken, responses by pattern, freed, coincident,
    common-band-kept, no-arc, cold, pinned; held rows per station.
- **Latency and the missing next epoch.**
  - A step is refloated one epoch (30 s) after it happened. In that epoch its L5 row is deweighted to the step's
    size, so the slipped value cannot pull the held ambiguity.
  - A spike costs one epoch of one L5 row and refloats nothing. On the replay 0.95 to 1.02 flags per 1,000 are
    spikes against 1.74 to 1.78 flags in all (about 1,400 flags a day over the 55 stations), so roughly half of the
    D flags no longer release a link.
  - A link with no next epoch is refloated on L5 at the epoch the hold expires (unresolved). Its return is then the
    gap re-entry tier's.
- **Wiring:**
  - `SlipQcParams::three_carrier`, `RawSlipHistory::tc_arcs` (the hold state included), `SlipQcCounters::three_carrier`.
  - The per-signal list is filled under this key too.
  - The split's hold block (`StationSplit.cpp`).
  - One run-end row of `kNetworkRunEndReports`: tests, flags, holds by edge, responses by pattern, code outliers by
    signal, the stations with the most flags.
- **Satellite-wide move:** as before (`sat_wide.py`): it stays under the test, at 2.06 per 1,000 on the eclipsing IIF
  links in the shadow window against 1.72 outside.
- **Unit suite `ThreeCarrier`**, from the planted classes:
  - the combination's cancellations, the planted steps, the rule table, the code-outlier signal, off a no-op;
  - an L5 slip held and then freed on L5 alone, with the hold sigma at the implied L5 step;
  - a spike held and released with nothing freed (and its return not a second flag);
  - an unresolved hold freeing L5; an L1 slip with the GF trigger freeing three at once (the hold overtaken);
  - an equal slip invisible to D and freeing L5 after the GF trigger;
  - a two-band arc left alone; cold before m; the own history unchanged across a hold and its step; a steady
    5.5 mm per epoch drift not flagged.
- **Not done:**
  - LLI on the band-5 signal alone restarts the arc but does not refloat L5. The existing LLI drain counts such an
    assertion as off-pair.
  - The band-5 signal is the first of the raw observables' own list, not a roster site.
  - A satellite-wide step event (a real L5 bias jump at one satellite) would flag every station of it.
  - A code outlier is not deweighted on its code row; it only keeps the phase from being refloated.
  - Freed signals carry `kCauseGfJump`, since the cause byte has no free bit.

### Card GL5's band-5 wide-lane events under the rule (`gl5_events.py`, `out_id/gl5_events_band5.txt`)

Card GL5's float third-band arm refloats good L1/L2 links when a band-5 MW pair flags alone: the common-band scope
then implicates L1C, L2W and L5Q. On field day 146 (2 h, `_rap_gl5r_n146_2`, `gates/gl5/flags5_n146_2.csv`) there are
65 such events, with IF-TD silent on every one. With the D test replayed from the RINEX files at the same link-epoch:
- 60 are code outliers (D tested and quiet): no phase band refloated.
- 1 is D-flagged (KIT300UZB G30, arc age 5): held; its next epoch is quiet, so it resolves as a spike and nothing is
  refloated.
- 4 have no D test at that epoch and keep today's response: PALM00ATA G25 at ignition; WROC00POL G24 and FFMJ00DEU
  G24; BOGT00COL G18, whose 114 m L1/L2 break in the RINEX file restarts the arc.

On the quiet simulator's 90 band-5-only events (all in the first 5 minutes, median arc age 1 epoch, L1/L2 MW
immature, IF-TD silent) the D test is cold at age 1 (the station's cross-section). The rule reads them as code
outliers wherever D is tested and quiet; this is not replayed here, because the simulator's RINEX files are not in
this card's cache. The first run on the float arm is the check.

### Item 3. The user side (no code)

At a single receiver the same test takes its cross-section from the receiver's own three-band satellites at the
epoch: the centre removes the receiver's clock and L5 phase bias, and each link is scaled by its own last m values.
What differs from the network:
- **Satellites:** 4 to 9 satellites with L5 are in view, so the leave-one-out centre and MAD rest on 3 to 8 others and
  a receiver with fewer than 4 three-band satellites tests nothing.
- **Cold part:** there is no network pool to fit the cold Student t. A pool of 4 to 9 values fixes nu cold, so a new
  link relies on the raw cross-section's gross-error reach (addendum 1: (4,5,0) at 0.99 or more, single L2 or L5
  cycles at 0.54 to 0.86, (1,0,0) not) until it holds m values.
- **Kinematic receiver:** D is free of geometry, so motion cancels exactly. Multipath decorrelates faster when the
  antenna moves, which makes the own variance over 4 values closer to white than on a static site.
- **The satellite's L5 bias:** it reaches the user's D in full unless the network's products carry it. At up to 7 mm
  per 30 s it stays under a d80 of about 45 mm.
- **Identification:** the rule takes the user's own L1/L2 detectors in place of MW12, IF12 and JT.

The user missing injected slips on the simulator is an open finding. This test is the candidate for the 21 L5
satellites; the 11 IIR satellites have no L5 and stay with today's detectors. A simulator check needs the fixture to
carry L5.

## 2026-12-02 (afternoon): the first run on card GL5's float third-band arm (key `three_carrier_m` 4)

**Tree and identity.**
- Run branch `run/l5t-gl5-2026-12-02` (worktree `D:/GnssProcessorSupport/worktrees/l5t_run`): this card's branch at
  `f1fe437` (with the two closures: LLI on L5 alone refloats L5 alone; a code outlier's code row left out) plus
  `net/gps-l5-2026-12-02` at `9282173` (the receiver band-5 repair, the float arm's keys, the ring fix's event-window
  fix). Engine `gnss_processor_l5t1202b.exe` (sha256[:16] 04217b0079b06f3c).
- Identity, key off, on `_rap_gl5w_s_6`'s file at 2 h (`_rap_tc5w0_s_2`) against the controls' engine
  `gnss_processor_gl5c.exe` (`_rap_tc5wc_s_2`): products identical; 34 of 37 traces identical, the other 3 identical
  without their wall-time columns. The earlier tree at `ec98d87` was identical in the same way to `_rap_gl5r_s_2`.
- Controls: `_rap_gl5w_s_6` and `_rap_gl5w_n146_2` (the float arm with the window fix). Arms `_rap_tc5a_s_6` and
  `_rap_tc5a_n146_2` differ from them by the key alone. Scripts and outputs: `D:/GnssProcessorSupport/gates/l5_three/run/`
  (`grade_*`, `events_*`, `identity_*`).

**Held L1/L2 share by hour (%), truth and integers.**

| | simulator, hours 1 to 6 | field day 146, hours 1 and 2 |
|---|---|---|
| reference `_rap_gl5c_*` | 15.3 80.7 90.6 91.5 90.7 89.7 | 12.1 / 79.4 |
| float arm with the window fix `_rap_gl5w_*` | 18.5 85.9 91.6 92.5 91.9 90.4 | 14.0 / 78.9 |
| this arm `_rap_tc5a_*` | 18.1 85.7 91.3 92.2 91.8 90.5 | 13.3 / 74.5 |

- Simulator: 221,314 held link-epochs right, 0 wrong (control 221,778, 0 wrong); common held integers identical
  (217,980 link-epochs).
- Field: 454 of 33,381 common held link-epochs differ beyond a frame (GUAM00GUM G08, SGOC00LKA G19, G22, G06, G11,
  MRO100AUS G21, WIND00NAM G21, MAC100AUS G21 the most). Without truth it is not known which run holds the right
  integer there.
- The hypothesis (the held share at the control's or above, 0 wrong, no common integer different) is NOT met on the
  field; on the simulator the share is unchanged within 0.4 point with 0 wrong.

**Event table** (`events_s6.txt`, `events_n146.txt`).

| | simulator 6 h | field day 146, 2 h |
|---|---|---|
| common-band verdicts, control: all / keep | 163 / 0 | 93 / 87 |
| ... arm: all / keep / code outlier | 0 / 0 / 163 | 27 / 76 / 77 |
| code outliers by signal | undecided 122, C1C 23, C5Q 11, C2W 7 | undecided 69, C2W 4, C1C 2, C5Q 2 |
| D flags (per test) | 436 (1.25e-3) | 148 (2.35e-3) |
| holds: spike / step / unresolved / overtaken | 318 / 115 / 0 / 0 (of 436) | 61 / 72 / 3 / 12 (of 136, plus lli5 8) |
| L5 refloats: after a held step / unresolved / after an L1/L2 phase detector (L12) | 115 / 0 / 14 | 56 / 2 / 255 |
| L1, L2 and L5 now (D+L12) | 0 | 13 |
| refloats by the other tiers (GF jump, MW, IF-TD, LLI, gap) | unchanged | unchanged (GF jump 440 against 439; MW 10 against 17) |
| stations dropped by the PD guard | 17, all at TOW 261090 (the run's second epoch) | 0 |
| ms per epoch, arm / control | 1,410 / 797 | 1,939 / 608 |

**Readings.**
1. On the simulator, which has no slips, every one of the 163 common-band events became a code outlier, so the false
   all-band refloat of L1/L2 is gone. The held share does not move, because after the window fix those refloats
   were not what cost it.
2. The code-row exclusion is harmful at ignition. 155 of the 163 simulator code outliers fall in the first minute,
   and 122 are undecided, so two or three code rows of the line of sight are left out. At the second epoch the
   ambiguities carry no information yet, and 17 station blocks were rejected (`TOPOLOGY/sta_pd_dropped`; null
   eigenvectors 87 % ambiguity columns), re-admitted the next epoch.
3. On the field, the held share falls 4.4 points in hour 2. The other tiers' refloats are unchanged; what the arm
   adds is 326 L5 refloats. 255 of them follow an L1/L2 detector, mostly the armed fixed-floor GF trigger (440 flags
   in 2 h). The arm's between-satellite L5 phase-bias steps rise from a median 42 to 120 mm. The L5 phase rows share
   the slant ionosphere and the clocks with L1/L2, so refloating L5 at every GF flag moves the L1/L2 floats.
4. D's flag rate is 1.25e-3 per test on the slip-free simulator (alpha 1e-3); 115 of its 436 flags resolve as steps
   there, which are false L5 refloats (0.33 per 1,000 tests).
5. Run time rose 1.8 to 3.2 times. The arms ran beside other tickets, so the ratio is not a clean measure; the PD drop
   at ignition and the L5 refloats are candidates.

**What this run supports, and the open items it names.**
- Supported: the code-outlier classification itself (it removes every false refloat on the simulator).
- Not supported as built:
  - the code-row exclusion, at least at ignition and in the undecided form;
  - the L5 follow-up after every L1/L2 detector on the field.
- Proposed next, each a one-change arm on the field and the simulator at 2 h:
  - (a) leave a code row out only for a named signal on an arc whose ambiguities already carry information, or not
    at all;
  - (b) the L5 follow-up after IF-TD and loss of lock only, not after the GF trigger;
  - (c) a timing run of arm and control alone on the machine.

## 2026-12-02 (evening): arms A, B and C, and the question of a three-carrier veto on the geometry-free trigger

The managing session's order after the first run: one change per arm, each a commit on this card's branch, no new
switch. A (`a92eeba`): a code-outlier verdict means no phase refloat and nothing else; the code row keeps its weight.
B (`d54f32e`, on top of A): the L5 follow-up only after an L1/L2 detector free of the ionosphere (IF-TD, loss of lock),
not after the geometry-free trigger; a GF flag with a D flag is held like D alone. Engines `gnss_processor_l5t1202c.exe`
(A, sha256[:16] a060b5f1fdbb291b) and `gnss_processor_l5t1202d.exe` (B, e02b8c92b9622b2c), run branch merges of each
commit onto `9282173`. Debug unit check of the B tree: 329 passed, 0 failed. Controls: `_rap_tc5wc_s_2` (the float arm
with the window fix at 2 h, the controls' engine) and `_rap_gl5w_n146_2`.

### Arm A (simulator 2 h, `_rap_tc5A_s_2`)

| | held share hours 1, 2 (%) | wrong | stations dropped by the PD guard |
|---|---|---|---|
| control `_rap_tc5wc_s_2` | 18.49, 85.52 | 0 | 0 |
| first run's form (code rows left out; `_rap_tc5a_s_6`, first 2 h) | 18.1, 85.7 | 0 | 17 at the second epoch |
| arm A | 18.40, 85.43 | 0 (47,114 right) | 0 |

The ignition failure is gone. The held share is 0.09 point below the same-length control in both hours (0.4 below the
6 h control's second hour, 85.85). Common held integers identical (47,020 link-epochs).

### Arm B (simulator 2 h `_rap_tc5B_s_2`, field day 146 at 2 h `_rap_tc5B_n146_2`)

| | simulator hours 1, 2 (%) | field hours 1, 2 (%) | common held integers different |
|---|---|---|---|
| control | 18.49, 85.52 | 14.0, 78.9 | |
| first run | (18.1, 85.7 at 6 h) | 13.3, 74.5 | 454 (field) |
| arm B | 18.40, 85.43 (equal to arm A: no L5 follow-up fired) | 13.8, 57.9 | 0 (simulator and field) |

Event table, field (`events_B_n146.txt`, against the first run):
- common-band verdicts all 27, keep 76, code outlier 77 (unchanged);
- D flags 146; holds 141: 63 spikes, 75 steps, 3 unresolved, 5 overtaken;
- L5 refloats: after a held step or unresolved 66, after IF-TD or loss of lock (L12) 42, with L1 and L2 (D+L12) 6;
- bands freed 68 against 326;
- the other tiers' refloats unchanged.

On the simulator: holds 144 (100 spikes, 43 steps, the 43 false L5 refloats of a slip-free fixture), 163 code
outliers, no L12 follow-up.

- **The hypothesis is met on the integers and not on the field's held share.** The 454 differing common held
  link-epochs go to zero. The field's second hour falls to 57.9 %. The 10-minute held share follows the control to
  minute 60, then stays at 58 to 60 % to the end.
- **The cause is two sign releases of the ring fix, then their bars.** HOLB00CAN G32 opened at 175,860 s (held mean
  -0.50 mm against a scale of 0.061 mm from 5 values) and URUM00CHN G19 at 176,880 s (0.83 mm against 0.120 mm).
  Each was released by the monitor and then barred. Barred link-epochs: 328 against the control's 153, with rings up
  to 8 against 6. Decisions per 10 minutes from minute 60: 21, 17, 20, 15, 15 against 69, 47, 22, 21, 20.
- **The post-fit phase does not support those releases.** Both runs hold the same integers on the two links,
  (-1, -33) and (293, 68), and the IF post-fit residual in the 30 minutes before each release is 2.0 and 3.1 mm in
  the arm against 1.9 and 3.0 mm in the control.
- No three-carrier edge touches either link before its release (HOLB00CAN has a code outlier on G32 at 175,380 s, a
  hold and a spike on G03). The arm moves the floats slightly, and a sign test whose scale rests on 5 values of a few
  hundredths of a millimetre crosses its bar on a correct hold.
- On a 2 h field run, one such crossing and its bar move the second hour's held share by about 20 points. The first
  run (74.5 %) did not cross on these links.
- The field's held share at 2 h therefore does not grade the slip response. The integers, the false refloats on the
  simulator and the PD guard do. The sign release's small-scale case is a finding for card HLA3's owner.

### Arm C, clean timing (simulator 2 h, engine B, each run alone on the machine: 6 slots; `trace_section_timers`)

| | ms per epoch | assembly | slip scans (PASS A, the test's stage) | other sections |
|---|---|---|---|---|
| control `_rap_tc5Cc_s_2` | 321.1 | 18.7 s | 13.3 s | |
| arm `_rap_tc5Ca_s_2` | 349.2 (+8.8 %) | 20.1 s (+7 %) | 15.4 s (+16 %) | each +6 to 10 % |

- Every section rose 6 to 10 %, the sections the test does not touch included, so most of the difference is
  run-to-run variation.
- The slip scans rose about 1.2 s more than that common rise over 240 epochs: the test's own cost is about 5 ms per
  epoch, 1.5 %.
- What it recomputes each epoch:
  - each station's leave-one-out medians and MADs (one sort per link over 3 to 12 others);
  - the network pool's tail fit (one sort of about 600 values);
  - a parse of each signal name;
  - per response, a scan of the station's ambiguities.
- None needs carrying at this size; the signal parse could be cached per arc.
- The first run's 1,410 against 797 ms was machine load (two runs and a Debug build at once).

### The question for the card: a three-carrier veto of the geometry-free trigger (replay, `veto.py`, `out_id/veto.txt`)

Armed fixed-floor trigger on the L1/L2 geometry-free phase of three-band links, D (the m 4 hybrid) and the engine's own
IF-TD flag (the GPS-only reference runs, 00:00 to 06:00):

| stretch | trigger flags (per 1,000) | with D quiet | with D quiet and IF-TD sampled and quiet | IF-TD flagged | no IF-TD sample |
|---|---|---|---|---|---|
| day 144 00:00 to 06:00, all | 199 (0.98) | 177 | 168 (84 %) | 15 | 9 |
| day 144, five high-latitude stations | 143 (7.0) | 140 | 132 (92 %) | 0 | 8 |
| day 146 00:00 to 06:00, all | 467 (2.31) | 428 | 374 (80 %) | 32 | 52 |
| day 146 burst, five high-latitude stations | 266 (43.0) | 255 | 215 (81 %) | 6 | 39 |

Planted slips a veto ("a trigger flag with D and IF-TD quiet is the ionosphere") would let through (share of plants;
"missed" = no MW pair flags either):

| class | day 144: vetoed / missed | day-146 burst, high latitude: vetoed / missed |
|---|---|---|
| (1,1,1) | 0.219 / 0.219 | 0.036 / 0.036 |
| (3,4,4) | 0.083 / 0.065 | 0.198 / 0.134 |
| (4,5,5) | 0.001 / 0.001 | 0.003 / 0.002 |
| every other class, the single-carrier ones included | 0 | 0 |

- 80 to 92 % of the armed trigger's flags on three-band links have D and IF-TD both quiet.
- A veto would let through about a fifth of (1,1,1) slips on a quiet day (IF-TD sits at its floor for (1,1); its two
  pairs catch the rest at 0.75). In the burst that share is smaller (0.04), because the trigger itself catches (1,1,1)
  at only 0.14 there.
- It would also let through (3,4,4) at 0.07 to 0.13, which D just misses and IF-TD cannot see.
- That is the measured trade. A veto removes four fifths of the trigger's flags on three-band links, against missing
  some equal and near-equal slips on the three carriers. It is the author's kind of decision; no engine change is
  made for it.
