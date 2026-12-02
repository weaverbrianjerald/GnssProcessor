# L5T: GPS L1/L2/L5 single channel measured from the RINEX files (coverage, the L5 satellite phase bias, a slip test free of the ionosphere)

**STATUS**

- **id:** L5T
- **topic:** slip
- **status:** open
- **summary:** A measurement for the next roadmap step, GPS L1/L2/L5 single channel, from the RINEX files only (no engine). A: three-band coverage of the 55 network stations and the 17 held-out receivers on 2026 days 143 to 147. B: the phase combination free of geometry and of first-order ionosphere, IF(L1,L2) minus IF(L1,L5): the L5 satellite phase bias variation by block, and its epoch difference as a slip test in the author's form. 2026-12-02: L5 is in every file (21 satellites, 63.8 % of the network's GPS link-epochs three-band, every receiver; days flat). Block IIF's L5 phase bias varies 30 to 228 mm over a day and up to about 100 mm in an hour, fastest with the shadow; Block IIIA is flat within the estimator's floor. The cross-section form fits Student t with 1.3 degrees of freedom and catches (1,0,0) at 0.10: it does not carry the test. The hybrid of card GFI2 with m = 4 (derived) catches (0,1,0), (0,0,1) and (4,5,0) at 0.99 to 1.00 and (1,0,0) at 0.86 to 0.88, holds alpha on spikes, and keeps its rate through the day-146 burst (1.78 against the jump trigger's 43 per 1,000 at the five high-latitude stations); (1,1,1) is invisible to D.
- **dates in the text:** 2026-12-02 (pre-registration and results)
- **knobs / posture:** none. No engine code, no run of the engine.
- **code:** none in the engine. Branch `qc/l5-three-carrier-2026-12-02` (from `int/2026-12-01` at `9b33eac`), worktree `D:/GnssProcessorSupport/worktrees/l5_three`. Scripts: `D:/GnssProcessorSupport/gates/l5_three/`.
- **run dirs:** none. Read: the RINEX files `C:/GnssProcessor/data/2026-14{3..7}/obs/`, the CODE SP3 of each day, `data/static/atx/igs20.atx`; station lists of `D:/GnssProcessorSupport/runs_gps/_rap_usd_n14{3..7}_6/arm.json` and the held-out receivers of `_rap_agu3_pppGps0_*`.
- **source:** the managing session's order of 2026-12-02 07:40 (`local_b007c645`): the author chose L1/L2/L5 single channel before all channels on L1/L2. The network side is card GL5. The author's words on the slip test: "We never found a better phase-only combination as replacement. The main problem is ionospheric contamination."

**Outcome.** L5 is recorded by every network and held-out receiver on 21 satellites (63.8 % of GPS link-epochs three-band; the JAVAD receivers lack G13's L5). The combination IF(L1,L2) - IF(L1,L5) shows Block IIF's L5 phase bias moving up to about 100 mm in an hour, fastest with the shadow, and Block IIIA flat. As a slip test its epoch difference is free of the ionosphere: in the author's cross-section form its tails are too heavy to catch small slips; with each link's own variance over 4 values (m derived) it catches every single-carrier slip, holds alpha on spikes and does not react to the day-146 burst. Equal slips on the three carriers stay invisible to it; the L1/L2 jump trigger covers them.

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
