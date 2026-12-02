# L5T: GPS L1/L2/L5 single channel measured from the RINEX files (coverage, the L5 satellite phase bias, a slip test free of the ionosphere)

**STATUS**

- **id:** L5T
- **topic:** slip
- **status:** open
- **summary:** A measurement for the next roadmap step, GPS L1/L2/L5 single channel, from the RINEX files only (no engine). A: three-band coverage of the 55 network stations and the 17 held-out receivers on 2026 days 143 to 147. B: the phase combination free of geometry and of first-order ionosphere, IF(L1,L2) minus IF(L1,L5): the L5 satellite phase bias variation by block, and its epoch difference as a slip test in the author's form. Pre-registered; no result yet.
- **dates in the text:** 2026-12-02
- **knobs / posture:** none. No engine code, no run of the engine.
- **code:** none in the engine. Branch `qc/l5-three-carrier-2026-12-02` (from `int/2026-12-01` at `9b33eac`), worktree `D:/GnssProcessorSupport/worktrees/l5_three`. Scripts: `D:/GnssProcessorSupport/gates/l5_three/`.
- **run dirs:** none. Read: the RINEX files `C:/GnssProcessor/data/2026-14{3..7}/obs/`, the CODE SP3 of each day, `data/static/atx/igs20.atx`; station lists of `D:/GnssProcessorSupport/runs_gps/_rap_usd_n14{3..7}_6/arm.json` and the held-out receivers of `_rap_agu3_pppGps0_*`.
- **source:** the managing session's order of 2026-12-02 07:40 (`local_b007c645`): the author chose L1/L2/L5 single channel before all channels on L1/L2. The network side is card GL5. The author's words on the slip test: "We never found a better phase-only combination as replacement. The main problem is ionospheric contamination."

**Outcome.** Pre-registered 2026-12-02; no result yet.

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
