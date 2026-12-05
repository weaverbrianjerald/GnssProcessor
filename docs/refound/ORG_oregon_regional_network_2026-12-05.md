# ORG: the GPS-only network on the dense Oregon network (2026 days 316 and 318), arm A

**STATUS**

- **id:** ORG
- **topic:** network-vehicle
- **status:** open
- **summary:** The roadmap step "the network ionosphere for the user" moves from the reference network (160 to 450 km spacing, no gain measured) to the dense Oregon network on disk (`D:/GnssProcessorSupport/data_orgn`, 58 stations, nearest-neighbour median 50 km). This card holds the network side: the frame check of the GipsyX grading coordinates, then arm A, a 6 h GPS-only network of 51 stations on day 316 and then day 318, a copy of the GPS-only reference file at round 11's tip with only the station list, the day, the datum station, the priors and the paths changed (and the built-in user off), read by the health reading of section 7 before anything else runs. No user runs and no ionosphere products here: that is arm B, on the managing session's word after arm A is read.
- **dates in the text:** 2026-12-05
- **knobs / posture:** none changed; no key added; nothing armed. Arm A is the GPS-only reference file `config/golden/golden_field_gps_n146_refound.json` at e7ccb60 with eight keys changed (section 6).
- **code:** none. Engine `D:/GnssProcessorSupport/gates/exe/x64-Release/gnss_processor_m1205r10.exe`, sha256[:16] b825ff6b4028621e (round 10's engine of record; round 11 changed no source).
- **run dirs:** `D:/GnssProcessorSupport/runs_orgn/` (`_ppp316_spra`, `_ppp316_p063`, `_rap_orgA_n316_6`, `_rap_orgA1_n316_6`, `_rap_orgA2_n316_6`, `_rap_orgA3_n316_6`; prepared, not run: `_rap_orgN_n316_24`, `_rap_orgA_n318_6`, `_rap_orgA2_n318_6`, `_rap_orgB_n318_6`, `_rap_orgB2_n318_6`; decompressed RINEX copies in `runs_orgn/obs/<day>/`); scripts and tables in `D:/GnssProcessorSupport/gates/orgn_step0/` (step 0) and `D:/GnssProcessorSupport/gates/orgn_step1/` (this card).
- **source:** the managing session's order of 2026-12-05 08:07 (the author's "I agree with the plan." for the Oregon data: reading and runs on D:, no downloads) and its ruling of 08:18 (step 0 accepted; step 1 with the frame check first, this card, arm A, the health reading, then day 318).

**Outcome.** The frame check passed, so the GipsyX daily solutions serve as priors and as the grade. Arm A on day 316 ran clean but crossed three health bars. Arms A1 to A3 (stations left out by named file cause) hold satellites past their first hour 94 to 99 % (E26 networks 86 to 89 %). G12 starts with a common narrow-lane fraction near 0.3 in every arm and is held once a first link is fixed, except with LFLO00USA in the bed. Of the seven slip-heavy stations only NWBG00USA and PDTN00USA are flag-only; the held-out user OAKR00USA shows the LFLO/LPSB signature. The E26 networks never hand the pivot over in 6 h; Oregon does twice. Day 318, arm B and the 24 h network wait for the managing session. The root offset reading, the frame rule and the open list: [part 2](ORG_oregon_regional_network_2026-12-05_part2.md).

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. Question and scope

The ionosphere step measured no gain for the user on the reference network, whose stations are 160 to 450 km apart. A network's slant ionosphere can help a user only where it interpolates well, so the step continues on a dense regional network. The Oregon network on disk has 58 stations a day on 2026 days 307 to 320, 31 in RINEX 3.05 and 27 in RINEX 2.11, nearest-neighbour median 50.2 km, longest baseline 745 km (step 0 report: `D:/GnssProcessorSupport/gates/orgn_step0/STEP0_REPORT.md`). Products on disk for those days are the CODE rapid set (SP3, CLK, OSB, ERP) and the IGS broadcast file; there are no global station observations for them, so the network is regional.

This card covers the network side only: the frame check (section 2), the network and its held-out users (sections 3 and 4), the datum clock station (section 5), arm A (section 6), the health reading (section 7) and day 318 (section 8). Arm B (the users and the ionosphere products) is not part of this card's runs until the managing session orders it.

## 2. Frame check (before the network run)

Two 24 h static GPS-only PPP runs of the engine on day 316 with the CODE rapid products on disk: SPRA (RINEX 3.05, Septentrio PolaRx5) and P063 (RINEX 2.11, Septentrio PolaRx5), compared with the GipsyX daily solution of day 316 in local E, N, U.

- Configuration: `config/ppp_start_dual.json` of e7ccb60 with `processing.active_systems` [GPS], `filter.process_noise.position_q` 0 (static, as the file's banner says), the data root and observation path, `data_download.enabled` false (no download), year 2026, day 316 and the station name (script `gates/orgn_step1/make_ppp.py`).
- Bar (the ruling): agreement at the level of the day scatter (a few mm horizontal, 1 cm up). A common offset of centimetres means the frames differ: stop and report, no transformation by hand.

Result: section "2026-12-05: the frame check" below.

## 3. The network: 51 stations

The 58 stations of a day less the six held-out users (section 4) and ADEL (antenna declared `Unknown`; the reference posture's `network.exclude_unmodeled_antenna_stations` would leave it out). HALF stays in (short every day: 2,647 of 2,880 epochs on day 316, 2,489 on day 318) unless the health reading names it. 27 stations in RINEX 3.05, 24 in RINEX 2.11. Names are the four-character code with `00USA`. Positions (`position_ecef`) are the GipsyX daily solution of the run's day (all 51 flagged NORMAL by GipsyX on days 316 and 318). Table with the RINEX paths and positions: `gates/orgn_step1/arm_<day>_stations.csv`.

| station | RINEX | receiver | antenna, radome | ocean tide loading (predicted) |
|---|---|---|---|---|
| ARLN00USA | 3.05 | SEPT POLARX5 | SEPCHOKE_B3E6 SPKE | EOT20 (no record) |
| ASHL00USA | 3.05 | SEPT POLARX5 | LEIAR25.R4 LEIT | EOT20 (no record) |
| BASQ00USA | 3.05 | LEICA GRX1200GGPRO | LEIAT504GG LEIS | EOT20 (no record) |
| BRNT00USA | 3.05 | TRIMBLE ALLOY | LEIAR25.R4 LEIT | EOT20 (no record) |
| BURN00USA | 2.11 | TRIMBLE NETR9 | TRM159800.00 SCIS | SIF ncn20 BURN00USA |
| CHEM00USA | 3.05 | SEPT POLARX5 | SEPCHOKE_B3E6 SPKE | EOT20 (no record) |
| CHZZ00USA | 2.11 | TRIMBLE NETR9 | TRM59800.80 SCIT | SIF ncn20 CHZZ00USA |
| ELG200USA | 3.05 | SEPT POLARX5 | LEIAR20 LEIM | EOT20 (no record) |
| ENTR00USA | 3.05 | SEPT POLARX5 | SEPCHOKE_B3E6 SPKE | EOT20 (no record) |
| FWBD00USA | 3.05 | SEPT POLARX5 | SEPCHOKE_B3E6 SPKE | EOT20 (no record) |
| GOBS00USA | 2.11 | SEPT POLARX5 | TRM59800.99 NONE | SIF ncn20 GOBS00USA |
| GRAS00USA | 3.05 | SEPT POLARX5 | SEPCHOKE_B3E6 SPKE | EOT20 (Grasse rejected at 8,174 km) |
| GTPS00USA | 3.05 | TRIMBLE NETR9 | TRM115000.00+S SCIT | EOT20 (no record) |
| HALF00USA | 3.05 | TRIMBLE ALLOY | TRM115000.00 NONE | EOT20 (no record) |
| HRPR00USA | 3.05 | TRIMBLE ALLOY | LEIAR25.R4 LEIT | EOT20 (no record) |
| JIME00USA | 2.11 | LEICA GR10 | LEIAS10 NONE | SIF ncn20 JIME00USA |
| JUNT00USA | 3.05 | SEPT POLARX5 | LEIAR20 LEIM | EOT20 (no record) |
| KFRC00USA | 3.05 | TRIMBLE ALLOY | TRM115000.00 NONE | EOT20 (no record) |
| LAPN00USA | 3.05 | SEPT POLARX5 | LEIAR20 LEIM | EOT20 (no record) |
| LCS200USA | 3.05 | TRIMBLE NETR9 | TRM115000.00 NONE | EOT20 (no record) |
| LFLO00USA | 2.11 | TRIMBLE NETR9 | LEIAR20 LEIM | SIF ncn20 LFLO00USA |
| LKVW00USA | 3.05 | SEPT POLARX5 | SEPCHOKE_B3E6 SPKE | EOT20 (no record) |
| LPSB00USA | 2.11 | TRIMBLE NETR9 | TRM115000.00 NONE | SIF ncn20 LPSB00USA |
| MDMT00USA | 2.11 | SEPT POLARX5 | TRM59800.99 SCIS | SIF ncn20 MDMT00USA |
| MTCL00USA | 3.05 | SEPT POLARX5 | LEIAR20 LEIM | EOT20 (no record) |
| NWBG00USA | 2.11 | TRIMBLE ALLOY | TRM115000.00 NONE | SIF ncn20 NWBG00USA |
| ONAB00USA | 3.05 | TRIMBLE NETR9 | TRM115000.00+S SCIT | EOT20 (no record) |
| ONTO00USA | 3.05 | LEICA GR10 | LEIAR20 LEIM | EOT20 (no record) |
| P02300USA | 2.11 | TRIMBLE NETR9 | TRM59800.80 SCIT | SIF ncn20 P02300USA |
| P06300USA | 2.11 | SEPT POLARX5 | TRM59800.80 SCIT | SIF ncn20 P06300USA |
| P15400USA | 2.11 | SEPT POLARX5 | TRM59800.80 SCIT | SIF ncn20 P15400USA |
| P37500USA | 2.11 | SEPT POLARX5 | TRM59800.80 SCIT | SIF ncn20 P37500USA |
| P38600USA | 2.11 | SEPT POLARX5 | TRM59800.80 SCIT | SIF ncn20 P38600USA |
| P39200USA | 2.11 | TRIMBLE NETR9 | TRM59800.80 SCIT | SIF ncn20 P39200USA |
| P39400USA | 2.11 | TRIMBLE NETR9 | TRM59800.80 SCIT | SIF ncn20 P39400USA |
| P44600USA | 2.11 | SEPT POLARX5 | TRM59800.99 SCIT | SIF ncn20 P44600USA |
| P73900USA | 2.11 | SEPT POLARX5 | ASH701945B.99 SCIT | SIF ncn20 P73900USA |
| P78400USA | 2.11 | SEPT POLARX5 | TRM59800.00 SCIT | SIF ncn20 P78400USA |
| PDTN00USA | 2.11 | TRIMBLE ALLOY | TRM115000.00+S SCIT | SIF ncn20 PDTN00USA |
| PKDL00USA | 3.05 | TRIMBLE ALLOY | TRM115000.00 NONE | EOT20 (no record) |
| PSPT00USA | 3.05 | TRIMBLE ALLOY | TRM115000.00 NONE | EOT20 (no record) |
| PTSG00USA | 2.11 | SEPT POLARX5 | ASH701945B.99 SCIT | SIF ncn20 PTSG00USA |
| REDM00USA | 2.11 | TRIMBLE NETR9 | TRM159800.00 NONE | SIF ncn20 REDM00USA |
| RSBG00USA | 2.11 | TRIMBLE NETR9 | TRM115000.00+S SCIT | SIF ncn20 RSBG00USA |
| SEAS00USA | 3.05 | TRIMBLE NETR9 | TRM115000.00+S SCIT | EOT20 (no record) |
| SPRA00USA | 3.05 | SEPT POLARX5 | SEPCHOKE_B3E6 SPKE | EOT20 (no record) |
| STAY00USA | 2.11 | SEPT POLARX5 | SEPCHOKE_B3E6 SPKE | SIF ncn20 STAY00USA |
| UKIA00USA | 3.05 | SEPT POLARX5 | SEPCHOKE_B3E6 SPKE | EOT20 (no record) |
| WDBN00USA | 2.11 | SEPT POLARX5 | SEPCHOKE_B3E6 SPKE | SIF ncn20 WDBN00USA |
| WMSG00USA | 3.05 | SEPT POLARX5 | SEPCHOKE_B3E6 SPKE | EOT20 (no record) |
| YONC00USA | 3.05 | TRIMBLE NETR9 | TRM115000.00+S SCIT | EOT20 (no record) |

## 4. The held-out users (no runs in this card)

Distances to the three nearest stations of the 51-station network (chord, header positions; step 0, computed). None of the six is among another's three nearest.

| user | where | RINEX | receiver | three nearest (km) |
|---|---|---|---|---|
| MCSO | Willamette valley, interior | 2.11 | SEPT POLARX5 | 19.1, 22.9, 36.3 |
| TDLS | Columbia gorge, interior | 3.05 | SEPT POLARX5 | 35.3, 35.5, 38.0 |
| COND | north-central, interior | 3.05 | SEPT POLARX5 | 49.6, 52.3, 55.8 |
| OAKR | west Cascades, interior | 3.05 | TRIMBLE ALLOY | 62.4, 69.8, 76.1 |
| P381 | south-east desert, inside a gap | 2.11 | SEPT POLARX5 | 91.7, 97.7, 122.6 |
| CABL | south coast, outer edge | 2.11 | SEPT POLARX5 | 107.7, 113.0, 119.7 |

## 5. The datum clock station: MTCL00USA

The reference file names MBAR00UGA, which is not in this network. The choice is made on three properties: complete data on both days, a central position, and clean code on the signals the network reads. Candidates: the twelve stations nearest the centroid of the 51 GipsyX day-316 positions with full files (2,850 or more of 2,880 epochs) on days 316 and 318. Code noise: RMS of the code multipath combinations MP1 (C1C) and MP2 (C2W; RINEX 2.11: C1 and P2, which the reader maps to C1C and C2W), arc means removed, arcs of 20 epochs or more, metres (computed; `gates/orgn_step1/datum.py`, `datum.csv`).

| station | receiver | RINEX | km from centroid | MP1 316 | MP2 316 | MP1 318 | MP2 318 |
|---|---|---|---|---|---|---|---|
| REDM | TRIMBLE NETR9 | 2.11 | 27.9 | 0.289 | 0.139 | 0.289 | 0.141 |
| **MTCL** | SEPT POLARX5 | 3.05 | 70.0 | 0.200 | 0.230 | 0.196 | 0.226 |
| LAPN | SEPT POLARX5 | 3.05 | 78.4 | 0.207 | 0.243 | 0.205 | 0.245 |
| P063 | SEPT POLARX5 | 2.11 | 84.3 | 0.215 | 0.192 | 0.216 | 0.194 |
| SPRA | SEPT POLARX5 | 3.05 | 111.1 | 0.203 | 0.242 | 0.211 | 0.255 |
| WMSG | SEPT POLARX5 | 3.05 | 123.1 | 0.201 | 0.237 | 0.200 | 0.232 |
| CHEM | SEPT POLARX5 | 3.05 | 130.4 | 0.199 | 0.245 | 0.202 | 0.244 |
| GRAS | SEPT POLARX5 | 3.05 | 132.9 | 0.198 | 0.247 | 0.197 | 0.251 |
| P386 | SEPT POLARX5 | 2.11 | 150.7 | 0.176 | 0.142 | 0.173 | 0.141 |
| LCS2 | TRIMBLE NETR9 | 3.05 | 154.2 | 0.288 | 0.277 | 0.290 | 0.283 |
| PKDL | TRIMBLE ALLOY | 3.05 | 160.8 | 0.247 | 0.300 | 0.246 | 0.288 |
| P392 | TRIMBLE NETR9 | 2.11 | 167.5 | 0.297 | 0.160 | 0.295 | 0.158 |

MTCL is chosen: the second nearest the centroid, full files on both days, the C1C code of the network's band 1 among the cleanest (0.200 m against REDM's 0.289 m), and a RINEX 3.05 file, so the datum does not rest on the v2 reader that this run tests for the first time. REDM is nearer the centroid but its C1C code is the noisiest of the candidates and it is read through the v2 reader.

An observation recorded for the health reading (not acted on): the two Septentrio PolaRx5 stations in RINEX 2.11 among the candidates (P063, P386, antenna TRM59800.80 SCIT) show a lower MP2 (0.14 to 0.19 m) than the six in RINEX 3.05 (0.23 to 0.25 m; antennas SEPCHOKE_B3E6 SPKE and LEIAR20 LEIM), while MP1 agrees within 0.02 m. The groups differ in antenna as well as in file format, so the difference may come from the antenna or from the conversion's P2; item 8 of the health reading compares the two groups within the Septentrio receivers and names the antenna confound.

## 6. Arm A

- **Base:** `config/golden/golden_field_gps_n146_refound.json` at e7ccb60 (round 11's tip), the GPS-only reference file in its 2026-day form. It differs from `golden_field_gps_refound.json` only in the day keys and the product path (computed), all of which arm A replaces, so the choice of the two does not change the arm. The arming of round 11 (the search pair and the code-bias state at 0.05 m) is on the built-in user, which arm A turns off.
- **Keys changed (every differing key, computed by `gates/orgn_step1/make_arm.py`, listed in `arm_<day>_keydiff.txt`):**
  - `network.stations`: the 51 stations of section 3, decompressed RINEX copies under `runs_orgn/obs/<day>/`, positions from the GipsyX daily solution of the day;
  - `data_download.doy`: 146 to the run's day (the year stays 2026);
  - `files.observation_path`: the datum station's copy (the base points it at its datum station's file);
  - `network.clock_datum_station`: MBAR00UGA to MTCL00USA;
  - `network.product_output_path`: the run directory's `products.txt`;
  - `processing.eigen_threads` and `network.parallel_max_threads`: 20 to 4, the gate's thread count (the two keys `rapid_arm.py make` sets; identical output);
  - `network.closed_loop.enable`: true to false. There is no user in arm A (the ruling); the built-in user is a consumer of the network's output and its keys (`network.closed_loop.*`) stay as written and are not read. The run-start posture table's rows whose regime is the closed loop read out of regime. Arm B can show the network's products unchanged with the user back on.
- **Unchanged and named:** the 6 h window from 00:00:00 (`processing.max_duration_s` 21600, no start offset); `files.use_bias_file` false, so the OSB file on disk is not read; ocean tide loading from the SIF (`model_corrections.otl_from_sif` true).
- **Products, not a key:** the internal data tree resolves `C:/GnssProcessor/data/2026-<day>/products`, which holds the CODE rapid operational set (COD0OPSRAP); the E26 days used the CODE final MGEX set (COD0MGXFIN).
- **Ocean tide loading per station:** predicted in section 3 from the code path (`gates/orgn_step1/otl_predict.py`, `otl_predict_<day>.csv`). ModelGeometry (`src/core/model/ModelGeometry.cpp` 188 to 222) calls `StationInfoFile::find(RINEX marker, RINEX APPROX POSITION)` over every SIF file in `data/static/sif/`. An exact ID or DOMES match wins; otherwise the first record sharing the marker's first four characters is a candidate, accepted only within 10 km (`SIF_MAX_PREFIX_DISTANCE_M`) of the APPROX position. The markers are bare four-character codes. Prediction: 24 network stations match their own ncn20 record (1.5 to 1.6 m from the header position, which is about 1.6 m off the GipsyX position); 27 have no record and fall to EOT20 (no BLQ path in the arm). **GRAS:** its marker `GRAS` meets the igs20 record GRAS00FRA (Grasse, France) as a prefix candidate, 8,174 km from its APPROX position, so the candidate is rejected and GRAS falls to EOT20. GRAS stays in the network; no code change. The proof is the run's start lines (health item 9).
- **Gate:** `slots.py batch`, priority 05, `--n 1`, label `orgn`; one day per request; outputs under `D:/GnssProcessorSupport/runs_orgn`.

## 7. The health reading (read before anything else runs)

Read on arm A's day 316 run before day 318 is submitted. The comparison levels are the E26 network runs of the GPS-only reference, `D:/GnssProcessorSupport/runs_gps/_rap_sfc_n14{3..7}_6` (the runs the E26 user rows replay), over the same hours. "Unexpected" below names what is reported to the managing session before day 318.

1. **Exit code and emitted epochs:** `exitcode.txt`, `network_run_summary.csv` (emitted, skipped, gate and sigma0 withheld). Unexpected: exit not 0, or fewer than 720 emitted epochs.
2. **Ring-fix held share by hour:** share of the rows of `network_ring_fix.csv` (GPS, L1C/L2W) in state `held`, by hour 1 to 6, against the five E26 days. Unexpected: hours 3 to 6 below the lowest E26 day by more than 10 points, or nothing held.
3. **Marks:** `R` lines of `products.txt` by hour, against the E26 days. Unexpected: an hour above the highest E26 hour.
4. **RAIM trips and withholds:** rows of `network_raim.csv`, `raim_attribution` events, the withheld counts of item 1. Unexpected: any withhold.
5. **Clock runaway check:** `n_runaway_epochs` of `network_service_health.csv`. Unexpected: above 0.
6. **Satellites per epoch and per-pass edges:** `n_present` and `n_clock_sats` of `network_trace.csv`; per satellite pass, the epochs from the first post-fit row of any station (`network_pf_rows.csv`) to the first emitted clock and to the first emitted phase bias (`products.txt`), and at set the epochs between the last post-fit row and the last emitted clock, with the events at set (hold releases, marks). Unexpected: a satellite observed by four or more stations for more than 10 minutes with no clock emitted, or a clock emitted for a satellite no station observes.
7. **Post-fit phase and code residuals by station:** per station the median over hours 3 to 6 of `rms_code` and `rms_phase` (`network_pf_keyed.csv`, kind STA), against the distribution of the E26 stations. Unexpected: the median over stations above the highest E26 day's median by more than half, or a station above three times the E26 stations' 95th percentile (the station named).
8. **The RINEX 2.11 stations against the RINEX 3.05 stations:** the medians of item 7 and the slip counts per station-hour (`network_events.csv`: `lli_slip`, `gf_jump`, `mw_wl_slip`, `if_slip`, `slip_latch`) of the 24 stations read through the v2 reader against the 27 others, also within the Septentrio PolaRx5 receivers alone (both groups hold them), which separates a reader convention from a receiver type but not from the antenna (the Septentrio stations in RINEX 2.11 carry Trimble antennas, those in RINEX 3.05 Septentrio or Leica antennas). Unexpected: a group median differing by more than a factor 1.5 within the Septentrio receivers.
9. **Ocean tide loading:** the run-start lines `Ocean tide loading source` and the `OTL:` and `SIF:` warnings per station against the prediction of section 3. Unexpected: any station on another source than predicted; GRAS on any SIF record.
10. **Datum and HALF:** the clock-datum station's handovers (`pivot` of `network_service_health.csv`) and HALF's admitted rows and events. Read and reported; not a stop by itself.

Reader: `gates/orgn_step1/health.py` (written before the run is read; its one-line command is given with each number in the results).

## 8. Day 318

Arm A again on day 318 (the same eight keys, the day's GipsyX positions, the day's RINEX copies; `runs_orgn/_rap_orgA_n318_6`), submitted only after the day-316 health reading has been read and nothing unexpected stands, and read with the same reader.

## 9. What a regional network changes (step 0's list (d)) and what takes its place here

1. **Satellite visibility:** every satellite rises and sets over the whole network within minutes, about two passes a day. No key changes; health item 6 reads the per-pass edges.
2. **Satellite clock datum:** MBAR00UGA is replaced by MTCL00USA (section 5); handovers read in item 10.
3. **Common-mode errors (troposphere or orbit into the satellite clock):** not separable in arm A; the user-side cancellation is arm B's question. Arm A reads the residual levels (item 7).
4. **Ring fix on short baselines:** no key changes; held share by hour (item 2) and hold releases at set (item 6).
5. **Satellite code-bias pin at broadcast T_GD:** unchanged; the broadcast file on disk carries T_GD.
6. **Ocean tide loading:** 24 stations on their ncn20 SIF records, 27 on the EOT20 grid (radial only); GRAS's Grasse candidate rejected by position (section 6, item 9).
7. **Station priors:** the GipsyX daily solution of the run's day, after the frame check (section 2) passed.
8. **RINEX 2.11 path:** proven end to end on P063 by the frame check; read network-wide in item 8.

---

## 2026-12-05: the frame check

Runs `D:/GnssProcessorSupport/runs_orgn/_ppp316_spra` and `_ppp316_p063` (engine m1205r10 b825ff6b4028621e; gate batch `orgn-ppp316`, priority 05, `--n 1`; both exit 0, 2,880 epochs, 14 and 16 s). Engine minus GipsyX day 316, last epoch of the static filter, mm (computed; `py -3.14 -B D:/GnssProcessorSupport/gates/orgn_step1/frame_ppp.py 316 spra p063`):

| station | RINEX | dE | dN | dU | engine sigma X/Y/Z | GipsyX sigma X/Y/Z |
|---|---|---|---|---|---|---|
| SPRA | 3.05 | +2.8 | +1.2 | -5.3 | 0.5/0.6/0.6 | 2.1/2.3/2.3 |
| P063 | 2.11 | +2.9 | +2.2 | +3.6 | 0.6/0.6/0.7 | 2.1/2.4/2.3 |

Both inside the bar (the GipsyX day scatter median is 1.8 / 1.0 / 3.5 mm in E / N / U, step 0). The vertical differences have opposite signs, so there is no common vertical offset; a common horizontal offset, if any, is about 3 mm east and 2 mm north, at the scatter's level. The frames of the CODE rapid products and of the GipsyX solutions agree at the millimetre level, and the GipsyX daily solutions serve as priors and as the grade. P063 was read through the v2 reader as C1W (P1), L1C, C2W (P2), L2W (the run's canonical-signal line, read); SPRA as C1C, L1C, C2W, L2W.

A second reading from disk, which does not decide the check (computed; `py -3.14 -B D:/GnssProcessorSupport/gates/orgn_step1/frame_sif.py`): GipsyX day 316 minus the ITRF2020 coordinates of the 26 network and user stations in `ncn20_SIF.json`, propagated linearly from epoch 2020.0 to 2026 day 316: median E +6.0, N -5.9, U +10.2 mm, sd 3.2, 2.4, 6.3 mm. A linear propagation over 6.9 years carries the velocities' errors and any non-linear motion, so this offset of about 1.4 cm is not read as a frame difference; the engine's own PPP above is the check.

## 2026-12-05: a correction to health item 7 (before arm A's numbers were read)

- 2026-12-05 08:36: item 7 reads the post-fit residuals in metres from `network_pf_rows.csv` (`resid_m`, RMS per station of the code rows and of the phase rows over hours 3 to 6), not from `network_pf_keyed.csv`, whose `rms_code` and `rms_phase` are standardized residuals (|v| times the square root of the weight, unitless; `src/core/network/diag/RunTraces.cpp` 560 to 566). The bars of item 7 stand as written, on the metre values. Self-test on the E26 run `_rap_sfc_n146_6`: code median over stations 0.273 m, phase 0.0009 m (computed). At this time arm A's day-316 run had finished (exit 0, 97 s, read from the gate's output) and none of its traces had been read.

## 2026-12-05: arm A, day 316: the health reading

Run `D:/GnssProcessorSupport/runs_orgn/_rap_orgA_n316_6` (engine m1205r10 b825ff6b4028621e; gate batch `orgn-armA316`, priority 05, `--n 1`, 4 threads; 96 s). Every number computed by `py -3.14 -B D:/GnssProcessorSupport/gates/orgn_step1/health.py D:/GnssProcessorSupport/runs_orgn/_rap_orgA_n316_6` (output `gates/orgn_step1/health_316.txt`, tables `health_316_passes.csv`, `health_316_stations.csv`) unless marked; the attributions below the items by the scripts named with them. Comparison: the five E26 networks `runs_gps/_rap_sfc_n14{3..7}_6`.

1. **Exit and epochs:** exit 0; 720 of 720 epochs emitted, 0 skipped, 0 withheld; 51 stations, 50 to 51 in the solve. As expected.
2. **Held share by hour (GPS L1C/L2W):** 13.7, 71.1, 77.7, 71.1, 64.8, 76.1 %, against 10.7 to 25.0, 77.5 to 87.4, 86.5 to 87.5, 85.6 to 89.0, 85.6 to 88.1, 86.1 to 88.2 % on the E26 days. **Unexpected by the bar** (hours 4 and 5 more than 10 points below the lowest E26 day). Attribution (computed, ring-fix rows split by the time since the satellite's rise in this network): satellites risen within the last 60 minutes hold 6.9, 39.7, 37.1, 32.0, 41.0, 43.7 % by hour, the others 14.5, 85.0, 82.2, 79.2, 76.6, 80.4 %. On a regional network a satellite rises over all stations at once and its integers are built from nothing (first integer-flagged phase bias 49 to 107 epochs after the first phase row, median 59, item 6), which a global network never sees. The remaining gap is one satellite: **G12** (up from 00:32 to the end over all 51 stations) is never held: 32,048 ring-fix rows, all refused (30,551 on `fraction`), narrow-lane fraction 0.24 to 0.39 cycle at every station with a stated sigma near 0.027 cycle, the wide lane fine (fraction 0.01 to 0.03), and no integer-flagged phase bias for the whole pass. Its phase datum was re-realized at 00:33 (tow 347580, events `eq34_reref` and `declared_keys` with `cause=rehost root=LFLO00USA`): G12 is the one satellite of the run whose chain is rooted at a station link for its pass (G15 at CHZZ00USA for its last six minutes; G25, G29 and G31 at the satellite itself), and that station is one of the two named in item 7. G12's share in hour 5 is 0 % of 6,000 rows; without it the hour reads 74.3 % (computed). Not acted on; the cause is not established.
3. **Marks by hour (satellites in R lines):** 20, 5, 2, 3, 3, 13, against 0 or 1 an hour on the E26 days. **Unexpected by the bar.** Attribution (computed from `products.txt` and `network_events.csv`): 28 R lines. 18 of the 46 marks are two clock-pivot handovers, each marking the satellites then up on the clock channel only (`PIVOT handover` G01 to G06 at 00:56, when G01 set, 9 satellites with `DATUM_SCOPE clock_only`; G06 to G05 at 05:13, when G06 set, 9 satellites); the pivot of a global network never sets. Two lines of 2 satellites follow the first handover (G14 and G20 at 00:56:30 and 00:57:00). The other 24 lines are single satellites: 4 within 15 minutes of the satellite's set, 9 within 25 minutes of its rise (G13 at four consecutive epochs 2 to 3.5 minutes after rise), 11 elsewhere in the pass.
4. **RAIM:** 0 rows in `network_raim.csv`, 0 withholds; 49 `raim_attribution` events (all ZWD inflations, kept), against 10 on day 146. Read, not a stop.
5. **Clock runaway:** 0 epochs. As expected.
6. **Satellites and pass edges:** 7 to 11 satellites with an emitted clock per epoch (median 9; 32 at every epoch on the E26 days). 21 passes, 12 rising and 10 setting inside the window. Clock, code bias and phase bias are emitted from the satellite's first phase row (0 epochs after it) and up to its last (0 epochs before set); integer-flagged phase biases follow 49 to 107 epochs after the first row (median 59), and never for G12 (item 2), G01 (up at the start, set at 00:55) or G26 (risen in the last two minutes). No pass seen by four or more stations for over 10 minutes without a clock; no clock without an observing station. As expected apart from G12.
7. **Post-fit residuals (hours 3 to 6, m):** code median over stations 0.287 (E26 days 0.269 to 0.275), phase 0.0009 (E26 0.0009). **Unexpected by the bar:** LPSB00USA (code RMS 4.905 m) and LFLO00USA (3.905 m) above three times the E26 stations' 95th percentile (0.463 m); none on phase. Attribution: LPSB's RMS is 306 code rows of G25 at hours 3 to 5 that the gross line-of-sight screen already down-weights (weight about 0.0005 against a median of 3.5). LFLO's is single epochs of 100 to 240 m at the epoch of an L1 loss-of-lock flag (example: tow 348930, G20, `lli_slip` and `if_slip` refloat, `gross_los_cold_declare` at that epoch, released the next epoch at 0.07 m; the L1 phase stepped about 245 m in `network_slip_raw.csv`), the residual in the ionosphere's ratio (C2W about 1.65 times C1C): the slip epoch's row, handled within the epoch. LFLO, LPSB and RSBG are the three files of the network written from RTCM 3.0 by a network caster (header comment, read). Median absolute code residual over stations 0.150 m (max 0.321 m, CHZZ00USA): the RMS bar is driven by those rows.
8. **RINEX 2.11 against RINEX 3.05:** all stations, code 0.301 against 0.280 m, phase 0.0009 against 0.0007 m, slip events per station-hour 0.50 against 0.33; Septentrio PolaRx5 alone (12 and 14 stations), code 0.287 against 0.267 m, phase 0.0008 against 0.0006 m, slip events 0.00 against 0.08. Within the bar (no factor 1.5 within the Septentrio receivers). The station table names the Trimble NetR9 files in RINEX 2.11 as the slip-heavy ones: CHZZ00USA 99 slip events an hour (not converted from RTCM), LFLO00USA 16, LPSB00USA 14.
9. **Ocean tide loading:** a source line for all 51 markers, 0 mismatches against the prediction: 24 on their own ncn20 record, 27 on EOT20. GRAS: `SIF: 'GRAS' is not a station ID or DOMES; 4-char prefix candidate GRAS00FRA rejected: 8174188.6 m from the approximate position (limit 10000.0 m)` (read). As expected.
10. **Datum and HALF:** pivot G01, G06, G05 (two handovers, item 3); the clock datum station MTCL00USA stays. HALF00USA: post-fit rows 70 to 84 % of the station median by hour, code RMS 0.296 m, phase 0.0009 m, 701 events. HALF stays in.

Day 318 is not submitted: items 2, 3 and 7 are unexpected by the bars written before the run and are reported to the managing session first.

## 2026-12-05: arms A1 and A2 on day 316, pre-registered (the managing session's ruling of about 08:44)

The ruling accepts the day-316 report as a reading and holds day 318 until two one-change arms on day 316 settle G12 and the marks. No code change.

**The hypothesis (the managing session's, to be falsified; not a finding).** A narrow-lane fraction of 0.24 to 0.39 cycle at every station with a fine wide lane is a satellite-side datum offset. G12 is the one satellite whose chain is rooted at a station link, LFLO00USA, a station with 16 slip events an hour and L1 steps of about 245 m. If the root link's own ambiguity is re-seeded at a slip, every other station's G12 integer carries the root's error as a common fraction: a datum handover without its event (standing invariant 7), which would matter on the global network too.

**Arm A1** (`runs_orgn/_rap_orgA1_n316_6`): arm A of day 316 with LFLO00USA left out, and nothing else changed (50 stations; computed: the arm files differ only in `network.stations` and `network.product_output_path`; `gates/orgn_step1/arm_orgA1_316_keydiff.txt`).
- **The hypothesis holds if** G12 is rooted elsewhere and is held like the other satellites: its narrow-lane fraction near zero at the stations, and the held share of hour 5 at the level of the other hours.
- **The hypothesis is dead if** G12 stays at a fraction of 0.24 to 0.39 cycle without LFLO; the cause is then satellite-specific, and G12's block, its eclipse or noon/midnight turn state in the window and its fraction against time are reported before anything else.

**Arm A2** (`runs_orgn/_rap_orgA2_n316_6`, built, not submitted): arm A without LFLO00USA, LPSB00USA and CHZZ00USA, a selection of the test bed's stations by their data, declared before the run, not an engine threshold. Held back before submission because its stated rule ("the three stations above 10 slip events a station-hour; the next is BASQ at 3.3") does not match the day-316 station table (computed, `health_316_stations.csv`): seven stations are above 10 an hour: NWBG00USA 480, PDTN00USA 472, CHZZ00USA 99, KFRC00USA 23, P02300USA 20.5, LFLO00USA 16, LPSB00USA 14 (BASQ00USA 3.3 is twelfth). The rule goes back to the managing session before A2 runs. RSBG00USA (also written from RTCM 3.0): 0.7 slip events an hour.

**Found while checking that table (computed, `network_slip_raw.csv` of arm A and the RINEX files; a reading, not acted on):** NWBG00USA and PDTN00USA, the two Trimble Alloy receivers in RINEX 2.11 (teqc), carry the L1 loss-of-lock flag on every epoch of every GPS Block IIIA satellite in view (G01, G11, G13, G14, G18, G20, G21, G28; flag share 1.0 on each, 0.0 on every other satellite; blocks from `igs20.atx`), while their MW and GF combinations stay continuous to a few centimetres. The engine takes each flag as a slip (`lli_slip`, refloat at every epoch: 2,168 and 2,120 events in 6 h). This is the reader-convention signature that health item 8 looked for; item 8's Septentrio-only comparison did not contain these two stations.

**Reads from both arms** (`health.py` as it stands, plus):
- (a) G12: the root station and the cause of each re-root, the fraction and its sigma by hour, the held share;
- (b) marks: the same split as day 316 (pivot handovers, pairs after a handover, singles near rise, near set, elsewhere), and for every single mark elsewhere its logged cause and station; how many of day 316's 24 singles vanish without the stations left out;
- (c) the held share by hour of satellites more than 60 minutes after their rise only (the like-for-like figure against the E26 networks' 86 to 88 %).

From the code, without a run: (d) what a user does on a clock-only mark (which states are reset or re-seeded, with file and line), and how the clock pivot is chosen at a handover; (e) whether a chain root at a station link (`cause=rehost`) occurs on the E26 networks (`runs_gps/_rap_sfc_n14{3..7}_6`) and whether such a root slipped while it was the root.

## 2026-12-05: arm A1 on day 316 and reads (a) to (e) (results)

Written 2026-12-05 from 08:56 (clock read). C = computed by a script named here, R = read from a log, a file or the
code. Each number's re-read command is given once for its group.

**Run** (C). `runs_orgn/_rap_orgA1_n316_6`: exit 0 in 101 s, 720 of 720 epochs emitted, 50 stations (49 to 50 in the
solve), no withhold, clock runaway 0, ocean tide loading on its prediction for all 50 markers. Re-read:
`py -3.14 -B D:/GnssProcessorSupport/gates/orgn_step1/health.py D:/GnssProcessorSupport/runs_orgn/_rap_orgA1_n316_6` (written to `health_A1_316.txt`).

**Held share by hour, GPS L1C/L2W** (C, same command): A1 13.8 78.3 92.0 88.1 81.3 88.4 against arm A 13.7 71.1 77.7
71.1 64.8 76.1 %.

### The hypothesis and its outcome

The hypothesis (the managing session's, pre-registered above): G12's common narrow-lane fraction comes from its chain
being rooted at the station link LFLO00USA, a re-seed at a slip acting as a datum handover without its event.

**Outcome: the pre-registered prediction holds; the stated mechanism is not what the events show.**

- (a) G12 (C; re-read `py -3.14 -B D:/GnssProcessorSupport/gates/orgn_step1/read_abc.py D:/GnssProcessorSupport/runs_orgn/_rap_orgA_n316_6 D:/GnssProcessorSupport/runs_orgn/_rap_orgA1_n316_6`, written to
  `read_abc__rap_orgA_n316_6.txt` and `read_abc__rap_orgA1_n316_6.txt`):

  | arm | chain root (L1C), cause, tow | held share by hour, % | median abs. narrow-lane fraction by hour (cycle) | median sigma by hour (cycle) |
  |---|---|---|---|---|
  | A | LFLO00USA, rehost, 347580 (00:33) | 0 0 0 0 0 0 | 0.324 0.331 0.308 0.361 0.387 0.379 | 0.290 0.075 0.034 0.025 0.024 0.028 |
  | A1 | ONAB00USA, rehost, 347910 (00:38) | 0.0 51.9 100.0 100.0 100.0 99.5 | 0.277 0.000 0.000 0.000 0.000 0.000 | 0.314 0.002 0.000 0.000 0.000 0.000 |

  One declaration per arm, no re-root. In A every G12 row from hour 3 is refused on the fraction at a sigma of 0.024
  to 0.034 cycle: a confident, wrong fraction.
- The mechanism (C, `network_events.csv` and `network_ring_fix.csv` of arm A): no slip event (lli_slip, gf_jump,
  mw_wl_slip, if_slip, slip_latch) of LFLO00USA on G12 from the declaration to the run end. The LFLO00USA/G12 link
  logged 17 `block_outlier` events and 1 `mdb_exceedance`, all observe-only and all on code (largest t_B 53.9 at tow
  359100). The root link has no ring-fix row. G12's narrow-lane fraction in A, hours 3 to 6, is common to the network:
  median 0.372 cycle over the 50 other stations, standard deviation 0.009 across them, with a wide-lane fraction of
  0.027. G12 logged 3,171 `prior_residual` events in A and 485 in A1.
- Reading (not proven, not tested further: no code change in this step): the root's value, set at the rehost of 00:33
  from LFLO00USA's float, carries a narrow-lane offset of about 0.37 cycle that every other G12 link inherits. That is
  standing invariant 1's re-seed error, at a rehost rather than at a slip, with no event at either edge.

### (b) Marks, by logged cause

Method (C, `read_abc.py`; it replaces the position split of the day-316 report, whose counts 4 near set, 9 near rise,
11 elsewhere are not comparable with these): each marked satellite is classed by its events at the mark's epoch. A
handover mark has a `clock_only` (or, at the same epoch, `all_channels`) DATUM_SCOPE event. A gross line-of-sight mark
has a `gross_los_emit_disc` event, or a `gross_los_emit_owed` event (the owed second emission), with the station of its
gross line-of-sight declare or release events. Position: within 10 epochs of the satellite's first or last ring-fix row.

| arm | R lines | marks | handover (clock_only + all_channels) | gross LOS (direct + owed) | gross-LOS marks by station | other |
|---|---|---|---|---|---|---|
| A | 28 | 46 | 18 (16 + 2: G12, root LFLO; G18, near rise) | 27 (21 + 6) | LFLO00USA 15, CHZZ00USA 8, LPSB00USA 2, LCS200USA 2 | 1 |
| A1 | 15 | 31 | 18 (18 + 0) | 12 (10 + 2) | CHZZ00USA 8, LPSB00USA 2, LCS200USA 2 | 1 |

- Both handovers stay (tow 348960, G01 set; tow 364380, G06 set), 9 satellites each.
- Of arm A's 24 lines of one satellite, 13 are absent in A1, and all 13 are gross line-of-sight marks at LFLO00USA or
  their owed second emissions. The 11 that remain: gross line-of-sight marks at CHZZ00USA (6 lines with their owed
  ones), LPSB00USA (2), LCS200USA (2), and the one 'other' mark.
- The one 'other' mark (both arms): G31 at tow 364710, near rise, a satellite returning at SEAS00USA with `reentry`,
  `seed_clock`, `seed_code_bias` and `reseed_disc_landed`: a declared re-seed.
- RSBG00USA (also written from RTCM 3.0): 0.67 slip events an hour, no mark (C, `health_316_stations.csv`).

### (c) Held share of satellites past their first hour

Rows of satellites more than 60 min after their first ring-fix row, by hour (C; `read_abc.py` for the arms, the same
rule over `runs_gps/_rap_sfc_n14{3..7}_6` for E26):

| run | hour 2 | 3 | 4 | 5 | 6 |
|---|---|---|---|---|---|
| A | 85.3 | 82.2 | 79.2 | 76.6 | 80.4 |
| A without G12 | 94.2 | 97.3 | 96.8 | 94.8 | 94.3 |
| A1 | 95.3 | 98.1 | 97.7 | 95.9 | 94.4 |
| E26 days 143 to 147 | 79.7 to 87.7 | 86.5 to 87.5 | 85.6 to 89.0 | 85.6 to 88.1 | 86.1 to 88.2 |

The dip of A1's all-satellite share in hour 5 (81.3 %) is in satellites inside their first hour.

### (d) From the code: a user on a clock-only mark, and the pivot at a handover

R, at e7ccb60.
- **The wire at a clock-only mark** (R, `products.txt` of arm A): the marked satellites' clock counter steps
  (G06 0 to 1 at tow 348960) and their code-bias counter steps (2 to 3); the phase-bias counter does not (54 to 54).
  The emitter forces a bias channel on a scoped datum change only for a satellite the purity check refused
  (`NetworkProductEmitter.cpp` 582 to 586, used at 961 and 1041).
- **The user** (the built-in closed-loop user of the GPS-only reference file: `network.closed_loop.datum_change_keep_holds`
  true, `rx_sat_code_bias` true; `estimate_ifb` forced true by the W6 slice, `GnssConfigLoadNetwork.cpp:4232`):
  - `RealTimeEngine::reactToDatumChange_` (`src/core/realtime/RealTimeEngineSsrBreaks.cpp:236`): a satellite whose
    clock counter stepped while no phase counter did is a sample. Its drift-corrected step of clock plus phase bias is
    compared with the median of the stepped satellites (`decideDatumHold`, `realtime/DatumHold.cpp`; bound
    `kDatumHoldBoundM` 0.03 m, at least `kDatumHoldMinSats` 4 satellites). Kept: every state kept, the receiver clock
    takes the common step. Refused (no history, over the bound, too few): that satellite's ambiguities reset to the
    ambiguity prior (`resetAmbiguity`, line 342). Holds are re-validated for `kDatumHoldWindowEpochs` 20 epochs.
    Inert on an undifferenced user (line 249).
  - `reinflateOnClockDisc` (line 1233): notes the step; with `estimation.clock_disc_isb_reinflate_std` 10 it re-inflates
    the non-reference ISBs on a GPS step, none in a GPS-only user.
  - `reinflateOnCodeBiasDisc` (line 1091): on the code-bias counter step, the satellite's receiver-satellite code bias
    returns to its prior (`resetRxSatCodeBiasOnStep_`, line 1054; prior 0.05 m) and every GPS receiver code-bias state
    is re-inflated to `estimation.code_bias_reinflate_std` (default 0.5 m, not set in the file).
- **The pivot at a handover:** `network.pivot_election` is off (absent from the file; ledger KEEP_OFF, card PIV) and
  `network.sticky_pivot` is on. `NetworkSbasis::electClockPivot` (`src/core/network/solve/Sbasis.cpp:284`, rule
  487 to 520) keeps the incumbent while it is registered, else takes the lexically first registered satellite of the
  constellation (`sats.front()`), not the one with the longest remaining pass. Day 316 agrees (R, `products.txt`): G06
  and G05 were the lowest registered GPS clocks at the two handovers. The coverage election (most predicted stations
  over a 2 h horizon, out of the umbra) exists behind the key and is not armed.
- **The E26 networks never take this path** (C, `network_service_health.csv` and `network_events.csv` of
  `runs_gps/_rap_sfc_n14{3..7}_6`): the GPS pivot is G01 for the whole 6 h on all five days, 0 handovers, 0
  `clock_only` events. A satellite of a global network stays registered at some station; on the Oregon network the
  pivot sets every few hours.

### (e) Roots at station links on the E26 networks

C; re-read `py -3.14 -B D:/GnssProcessorSupport/gates/orgn_step1/read_e.py` (written to `read_e.txt`, `read_e_roots.csv`). Chain declarations on L1C rows, by root kind:

| run | declarations | rehost to a satellite | rehost to a station link | station roots that slipped while root |
|---|---|---|---|---|
| E26 day 143 | 12 | 6 | 6 | 1: G15 at MBAR00UGA, 4 lli_slip from 35 min after |
| E26 day 144 | 3 | 3 | 0 | 0 |
| E26 day 145 | 8 | 3 | 5 | 0 |
| E26 day 146 | 27 | 4 | 23 | 1: G14 at CUSV00THA, 1 lli_slip 183.5 min after |
| E26 day 147 | 10 | 4 | 6 | 0 |
| Oregon A | 5 | 2 (+1 returning) | 2: G12 at LFLO00USA, G15 at CHZZ00USA | 0 |
| Oregon A1 | 4 | 1 (+1 returning) | 2: G12 at ONAB00USA, G15 at CHZZ00USA | 0 |

The case is reachable: 40 station-link roots in five E26 days. Settled held share (from an hour after the
declaration) of the satellites rooted at a station link: 57.9 to 97.2 % against 86.3 to 88.5 % for all satellites
over the same spans; the two that slipped while root, 89.4 and 87.2 % (against 88.1 and 87.1). The lowest, G04 at
CUSV00THA on day 146 (57.9 %, no slip at the root), and G01 at HOLB00CAN on day 146 (72.9 %) are not explained here.

### Prepared, not run

- Day 318 in both station sets (C, `make_arm.py`; key lists `arm_318_keydiff.txt` and `arm_orgA2_318_keydiff.txt`):
  `_rap_orgA_n318_6` (51 stations) and `_rap_orgA2_n318_6` (48: without LFLO00USA, LPSB00USA, CHZZ00USA). Gate files
  `cmds_orgA_318_PREPARED.txt`, `cmds_orgA2_318_PREPARED.txt`. The 48-station set follows A2's selection and is
  rebuilt if the managing session changes it.
- The network side of arm B (C, `make_armB_net.py`; `armB_orgB_n318_keydiff.txt`, `armB_orgB2_n318_keydiff.txt`):
  `_rap_orgB_n318_6` and `_rap_orgB2_n318_6`, each its day-318 arm A file with one key changed,
  `network.emit_link_iono` (absent, default false) to true, plus its product path. The key adds card NIW's K and L
  records to `products.txt` for a user fed from the wire (`network.closed_loop.iono_source` wire). A user fed from the
  trace files needs no network key: arm A already writes the four files cards IOS, IOG and NIW read
  (`network_ionosphere.csv` by `network.trace_ionosphere` true, `network_ring_fix.csv`, `network_chain_edges.csv`,
  `network_stations.csv` by `network.trace_stations` true; R, the arm A logs folder). Open for the managing session:
  the user rows of cards IOS and IOG read 24 h network runs (`runs_gps/_rap_wd_n<doy>_24`), and card IOG primes its
  correlation time from the preceding hour, so arm B's window may need to be longer than 6 h.

### Arm A2

Built (`_rap_orgA2_n316_6`, 48 stations), not submitted: its station set waits for the managing session's answer on the
selection rule (section above). With A1 read, LFLO00USA alone accounts for G12 and for 13 of arm A's 24 lines of one
satellite; CHZZ00USA carries 8 of A1's 12 gross line-of-sight marks.

### Seen in passing (not acted on)

- `Network (RXCB-DATUM): receiver code-bias datum is ARMED but folded ZERO prior row(s) over the run` (R, run-end
  warning): in arm A and in the E26 runs of days 143 and 147 alike, so a property of the lineage, not of Oregon.

## 2026-12-05: arms A2 and A3 on day 316, pre-registered (the managing session's ruling of about 08:58)

Written 2026-12-05 at 08:59 (clock read), before either run.

**The selection rule.** The managing session withdraws the slip-rate bar of the earlier A2 ruling. In its words, the
"three stations above 10" was its error, read from a summary and not from the station table: seven stations are above
10 slip events an hour on day 316 and four more lie between 3.3 and 10, so the rate has no natural break. Stations are
now left out of the test bed only for a NAMED CAUSE in their file, never for a rate. The 48-station arm built for the
earlier A2 (without LFLO00USA, LPSB00USA, CHZZ00USA) is not run; `_rap_orgA2_n316_6` and `_rap_orgA2_n318_6` are
rebuilt on the new set.

**Arm A2** (`runs_orgn/_rap_orgA2_n316_6`, 47 stations): arm A without the four stations with a named file defect.
- LFLO00USA and LPSB00USA: written from an RTCM 3.0 stream by a network caster (header comment). Phase
  re-initialisations of hundreds of metres; code RMS 3.9 and 4.9 m (health item 7 of arm A).
- NWBG00USA and PDTN00USA (Trimble Alloy, RINEX 2.11 by teqc): the L1 loss-of-lock flag on every epoch of every GPS
  Block IIIA satellite while the MW and GF combinations stay continuous: a flag-only artifact (section above).

**Arm A3** (`runs_orgn/_rap_orgA3_n316_6`, 44 stations): arm A without all seven stations above 10 slip events an
hour (the four, plus CHZZ00USA, KFRC00USA and P02300USA). Its only purpose is the difference to A2: what the three
stations of unknown cause contribute to the marks, the held share and G12.

Both are a selection of the test bed's stations by their data, declared before the run, and no engine threshold. Key
lists (computed): `gates/orgn_step1/arm_orgA2_316_keydiff.txt` and `arm_orgA3_316_keydiff.txt`. Against the base,
both differ from arm A only in `network.stations` and `network.product_output_path`.

**Expected** (from A1, written before the runs):
- A2: G12 held as in A1, unless its root lands on another defective link. Marks: the 18 handover marks and the gross
  line-of-sight marks at CHZZ00USA, LPSB00USA and LCS200USA less LPSB's 2. Held share of satellites past their first
  hour at A1's level or above.
- A3 against A2: the 8 gross line-of-sight marks of CHZZ00USA absent. Any change in the held share is the three
  stations' contribution.

**Rule for the three** (from the cause table read alongside, from disk). A station whose events are flag-only joins
the named-defect list. A station with real, frequent slips stays in the bed unless A3 against A2 shows it harms: the
network must stand real slips.

**Reads**: as for A1. These are health.py, (a) G12's root and causes, fraction, sigma and held share; (b) marks by
logged cause; and (c) the held share of satellites past their first hour.

## 2026-12-05: arms A2 and A3 on day 316, the cause tables (results)

Written 2026-12-05 from 09:06 (clock read). C = computed by the script named, R = read. Engine and gate as for A1.

**Runs** (C; re-read `py -3.14 -B D:/GnssProcessorSupport/gates/orgn_step1/health.py D:/GnssProcessorSupport/runs_orgn/_rap_orgA2_n316_6`, the same for `_rap_orgA3_n316_6`; written to
`health_A2_316.txt`, `health_A3_316.txt`). Both exit 0 (121 and 123 s), 720 of 720 epochs emitted, 47 and 44
stations, no withhold, clock runaway 0, two clock-pivot handovers each.

### Held share and marks, arms A to A3

C; held share from `health.py`; columns (c) and marks from `py -3.14 -B D:/GnssProcessorSupport/gates/orgn_step1/read_abc.py <run>` (files `read_abc_<run>.txt`).

| arm | stations | held share by hour, all satellites, % | (c) past their first hour, hours 2 to 6, % | (c) without G12 | marks: all / handover / gross LOS by station / other |
|---|---|---|---|---|---|
| A | 51 | 13.7 71.1 77.7 71.1 64.8 76.1 | 85.3 82.2 79.2 76.6 80.4 | 94.2 97.3 96.8 94.8 94.3 | 46 / 18 / LFLO 15, CHZZ 8, LPSB 2, LCS2 2 / 1 |
| A1 | 50 | 13.8 78.3 92.0 88.1 81.3 88.4 | 95.3 98.1 97.7 95.9 94.4 | 94.9 97.8 97.2 94.9 93.6 | 31 / 18 / CHZZ 8, LPSB 2, LCS2 2 / 1 |
| A2 | 47 | 14.2 77.9 92.9 87.4 85.0 90.9 | 96.3 99.1 99.3 98.5 97.1 | 96.1 99.0 99.1 98.1 96.8 | 29 / 18 / CHZZ 8, LCS2 2 / 1 |
| A3 | 44 | 14.4 71.3 91.9 89.9 86.2 90.0 | 87.7 96.6 99.6 98.7 97.9 | 96.9 99.6 99.5 98.4 97.6 | 21 / 18 / LCS2 2 / 1 |

E26 networks, the same (c) rule: 79.7 to 89.0 % (section above).

- **A2 against expectation:** as pre-registered. G12 is rooted at ONAB00USA (tow 347910) and held 100 % from hour 3.
  LPSB00USA's 2 marks are gone, and CHZZ00USA's 8 and LCS200USA's 2 remain.
- **A3 against A2** (the three stations of unknown cause):
  - CHZZ00USA's 8 gross line-of-sight marks are gone.
  - Without G12, the held share past the first hour is 0.3 to 0.8 point higher in hours 2 to 6.
  - G12 is held about 40 minutes later (first hold event at tow 352740 against 350460). This lowers A3's all-satellite share in
    hour 2 (71.3 against 77.9 %).
  - Both handover epochs move earlier (tow 348930 and 364320 against 348960 and 364380): the pivot leaves when the
    last station loses it, so the epoch depends on the station set. At A3's first handover G12 carries
    `all_channels` (purity residual 0.0302 m against the 0.03 m bound; R, DATUM_SCOPE event).
  - A3's 'other' mark: G13 at tow 349050, near its rise, a `CLK_STEP` per-satellite clock re-realization (statistic
    -1.67 against 1.5).
  - No harm from keeping the three is shown, beyond CHZZ00USA's marks and G12's earlier hold.

### G12: correction to the A1 reading

Correction (2026-12-05 09:06) to the reading in the A1 section above ("the root's value, set at the rehost of 00:33 from
LFLO00USA's float, carries a narrow-lane offset ... that every other G12 link inherits"): the offset is not specific to
an LFLO00USA root. C, `network_ring_fix.csv` and `network_events.csv` of the four arms; median G12 fraction over
stations, by 10 minutes from 00:00:

| arm | root (tow) | median fraction by 10 min, 00:00 to 03:20 | first hold (station, fraction, sigma) |
|---|---|---|---|
| A | LFLO00USA (347580) | 0.26 0.33 0.33 0.38 0.39 0.34 0.32 0.30 0.29 0.29 0.30 0.30 0.31 0.31 0.32 0.34 0.35 0.36 0.37 0.37 | none in 6 h |
| A1 | ONAB00USA (347910) | 0.16 0.27 0.30 0.31 0.30 0.18 then 0.00 | WDBN00USA, tow 350130, 0.191, 0.090 |
| A2 | ONAB00USA (347910) | 0.15 0.27 0.31 0.33 0.32 0.22 then 0.00 | CHZZ00USA, tow 350460, 0.185, 0.100 |
| A3 | ONAB00USA (347910) | 0.15 0.27 0.37 0.43 0.42 0.36 0.31 0.29 0.28 0.23 then 0.00 | P15400USA, tow 352740, 0.198, 0.045 |

In every arm the satellite starts with a fraction common to the network, near 0.3 cycle, from its root declaration at
a just-risen satellite. A first hold at a fraction of 0.19 to 0.20 re-levels the satellite, and every link then reads
0.000 (a common shift of a satellite's integers is absorbed by its free phase bias). With LFLO00USA in the bed, no link
came under the fraction gate in 6 h. The hypothesis's prediction (G12 held without LFLO00USA) stands. Its mechanism
does not: no slip, and the root's offset is present with any root. Why the A bed never makes a first hold is not
settled here.

### Cause table: CHZZ00USA, KFRC00USA, P02300USA (and the four named)

C. Re-read `py -3.14 -B D:/GnssProcessorSupport/gates/orgn_step1/flags.py 316` (part 2, `flags_316_cause.csv`) and `py -3.14 -B D:/GnssProcessorSupport/gates/orgn_step1/flags_scale.py` (`flags_316_scale.csv`), both
from arm A's `network_slip_raw.csv` and `network_events.csv`; header lines R from the RINEX files. A flagged epoch
(L1 or L2 loss-of-lock bit) with the same satellite 30 s earlier is flag-only when |dGF| < 0.05 m and |dMW| < 4 robust
sd of the station's own unflagged dMW in the same elevation band.

| station | receiver, file | flagged epochs (6 h) | flag-only, own MW scale | flagged with a GF step > 1 m | flagged with an L1 minus C1 step > 10 m | where | detector events (lli / mw / gf / if / latch) |
|---|---|---|---|---|---|---|---|
| CHZZ00USA | Trimble NetR9, RINEX 2.11 by teqc from the native file | 248 | 48.8 % | 14.1 % | 0 % | 15 to 30 deg 10.9 % of epochs flagged, 30 to 60 deg 2.8 %, above 60 deg 0; Block IIIA 15.2 % and others 14.7 % flag-only (strict bar) | 245 / 4 / 72 / 47 / 226 |
| KFRC00USA | Trimble Alloy, RINEX 3.05 from RTCM 3.0 (Spider) | 49 | 0 % | 95.9 % | 0 % | 15 to 30 deg only; 45 of 49 on Block IIIA (G28 17) | 25 / 7 / 39 / 25 / 43 |
| P02300USA | Trimble NetR9, RINEX 2.11 by teqc from the native file | 53 | 69.8 % | 3.8 % | 0 % | 15 to 30 deg only (3.3 % flagged); G15, G28, G29 | 54 / 1 / 8 / 5 / 55 |
| LFLO00USA | Trimble NetR9, RINEX 2.11 by teqc from RTCM 3.0 | 21 | 0 % | 33.3 % | 90.5 % | 15 to 30 deg | 21 / 2 / 23 / 21 / 29 |
| LPSB00USA | Trimble NetR9, RINEX 2.11 by teqc from RTCM 3.0 | 28 | 0 % | 17.9 % | 96.4 % | 15 to 30 deg; G25, G28 | 28 / 0 / 10 / 18 / 30 |
| NWBG00USA | Trimble Alloy, RINEX 2.11 by teqc | 2,168 | 99.8 % | 0 % | 0 % | Block IIIA only, every elevation | 2,168 / 1 / 0 / 0 / 713 |
| PDTN00USA | Trimble Alloy, RINEX 2.11 by teqc | 2,121 | 99.7 % | 0 % | 0 % | Block IIIA only, every elevation | 2,120 / 0 / 2 / 0 / 713 |

- **CHZZ00USA:** about half its flags are flag-only and half are real phase steps. It also has the noisiest code of
  the network: the MW step bar is 3.34 m at 15 to 30 deg, against a median of 1.17 m over the other 50 stations
  (next highest MDMT00USA 2.56, REDM00USA 2.15 m). A coastal
  NetR9 file converted from the native format (`input file: chzz202611120000a.tgd`). Not purely flag-only: by the
  rule it stays unless A3 against A2 shows harm, and A3 shows none beyond its 8 marks.
- **KFRC00USA:** every flag is a real L2 re-initialisation (GF steps of tens of metres, L1 continuous), at low
  elevation and almost only on Block IIIA. The flags are honest: real slips, it stays.
- **P02300USA:** 70 % of its flags are flag-only, all at 15 to 30 deg, the rest real. Not purely flag-only: it stays
  by the rule.
- **The named cause of LFLO00USA and LPSB00USA, restated.** Being written from RTCM 3.0 is not the defect by itself:
  15 of the 58 files carry the header comment `THIS RINEX FILE IS CREATED FROM RTCM V3.0 DATA` (BRNT, GTPS, HALF,
  HRPR, KFRC, LCS2, LFLO, LPSB, OAKR, ONAB, PKDL, PSPT, RSBG, SEAS, YONC; C, headers of days 316 and 318). ONAB00USA,
  G12's root in A1 to A3, is one of them. Correction (2026-12-05 09:06) to health item 7 of arm A ("LFLO, LPSB and
  RSBG are the three files of the network written from RTCM 3.0"): 14 network files and one user file carry it.
  What LFLO00USA and LPSB00USA share, and the other RTCM files do not show at that rate, is that every flag is an L1
  re-initialisation (L1 minus C1 steps of tens of metres) with the large code residual at that epoch (health item 7).
  Their flags are honest. NWBG00USA and PDTN00USA are the flag-only artifact.

### (1) The GPS III flag pattern across the 58 stations

C, `py -3.14 -B D:/GnssProcessorSupport/gates/orgn_step1/flags.py 316` part 1 (`flags_316_stations.csv`, from the RINEX files; Block IIIA on day 316 by `igs20.atx`:
G01, G04, G11, G13, G14, G18, G20, G21, G23, G28). L1 phase flag share of GPS satellite-epochs:

- NWBG00USA 100.0 % on Block IIIA against 0.3 % on other blocks; PDTN00USA 99.98 against 0.68 %.
- No other station shows the pattern, at any share. The next highest Block IIIA shares are CHZZ00USA 8.1 against
  7.9, REDM00USA 5.8 against 5.7, BURN00USA 5.6 against 5.2 and P39200USA 4.4 against 4.8, all with Block IIIA equal
  to the other blocks.
- The seven other Trimble Alloy files are all RINEX 3.05: HALF, PSPT, HRPR, PKDL, BRNT, KFRC and the user OAKR. On
  L1 they show Block IIIA at or below the other blocks (0.0 to 0.84 against 0.14 to 1.99 %). KFRC00USA's L2 share is
  higher on Block IIIA (2.11 against 0.84 %), its real L2 re-initialisations above.
- The pattern is the Trimble Alloy in RINEX 2.11 by teqc (firmware NP 6.43 and 6.23).

### (2) The six held-out users

C, `py -3.14 -B D:/GnssProcessorSupport/gates/orgn_step1/users_check.py` (`users_check_316.csv`, RINEX files of day 316, 24 h) and part 1 above.

| user | receiver, file | L1 flag share, Block IIIA against others, % | flagged epochs an hour | flagged with an L1 minus C1 step > 10 m | RTCM comment |
|---|---|---|---|---|---|
| MCSO | Septentrio PolaRx5, 2.11 | 0.28 / 0.24 | 0.71 | 17.6 % | no |
| TDLS | Septentrio PolaRx5, 3.05 | 0.11 / 0.07 | 0.04 | 0 % | no |
| COND | Septentrio PolaRx5, 3.05 | 0.43 / 0.48 | 1.29 | 16.1 % | no |
| OAKR | Trimble Alloy, 3.05 | 0.51 / 0.97 | 6.75 | 90.7 % | yes |
| P381 | Septentrio PolaRx5, 2.11 | 0.56 / 0.55 | 11.38 | 3.7 % | no |
| CABL | Septentrio PolaRx5, 2.11 | 0.15 / 0.10 | 2.42 | 0 % | no |
| controls: LFLO, LPSB, KFRC | | | 33.46, 10.21, 7.21 | 94.1, 93.9, 13.3 % | yes |

- No user shows the GPS III flag-only pattern.
- OAKR00USA shows the LFLO/LPSB signature: 90.7 % of its flags are L1 re-initialisations, at a lower rate (6.75 an
  hour against 33.5 and 10.2 by the same count). By the named cause it is a candidate for replacement before arm B.
- P381 flags often (11.4 an hour over 24 h), mostly GF steps with L1 continuous, not either pattern.
- Replacement for OAKR00USA at a similar distance (C, GipsyX day-316 positions against A2's 47 stations). OAKR's
  three nearest network stations are 69.8, 76.1 and 76.7 km away (YONC, LAPN, LCS2). Network stations not written
  from RTCM, not the datum station, within 25 % on both the nearest and the three-nearest mean:
  - P15400USA (Septentrio PolaRx5, RINEX 2.11): nearest 69.9 km, three-nearest mean 71.7 km. The closest match in
    distance.
  - CHEM00USA (Septentrio PolaRx5, RINEX 3.05): 53.9 and 77.4 km, 78.1 km from OAKR in the same part of the network.
  - P386, P446, UKIA, REDM, P394 and CHZZ also pass the filter.
  - Moving one of them to the users takes it out of the network. Both P15400USA and CHEM00USA have full files on
    days 316 and 318 (2,880 epochs).

### (3) For the open list

The reader honours the RINEX 2.11 loss-of-lock flag as written, which is right. The Trimble Alloy plus teqc convention
on GPS III (a flag on every L1 epoch with continuous phase) is a data matter that a real service would have to meet.
No change now.

### Prepared, not run (revised)

The 48-station day-318 arm and arm B's network side of the earlier section follow the withdrawn selection. They are
rebuilt on A2's set (47 stations): `_rap_orgA2_n318_6` (`arm_orgA2_318_keydiff.txt`) and `_rap_orgB2_n318_6`
(`armB_orgB2_n318_keydiff.txt`; one key, `network.emit_link_iono` true, and the product path). A3's set is not prepared
for day 318.

## 2026-12-05 09:20: continued in part 2

This file reached the 60 KB bar. Results from here on: [ORG part 2](ORG_oregon_regional_network_2026-12-05_part2.md).

## 2026-12-05: closed for new results

The 24 h network and everything after it: card [ORG2](ORG2_oregon_bed_24h_first_hold_2026-12-05.md).
