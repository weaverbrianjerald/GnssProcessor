# ORG4: Oregon with Galileo, the two-system users and the regional pair (2026-12-16)

**STATUS**

- **id:** ORG4
- **topic:** user-ar
- **status:** open
- **summary:** Opened 2026-12-16 at the managing session's order, the record of the stage after card
  [ORG3](ORG3_oregon_regional_pair_2026-12-05.md): the dense Oregon network with Galileo (45 stations, 7 held-out
  users, 2026 days 316 and 318, CODE rapid products, no download), run from the reference files of int `b68534f`
  with one loading source. Four 24 h networks (GPS only and two systems), five user cases of 98 starts each ((a) GPS
  only, (c-a) with the regional pair, (b) two systems, (c-bi) with the ionosphere plane only, (c-b) with the full
  pair), four rows on the user's phase-colour dose, the count of Galileo in the files, the stop lines and forecasts
  written before the runs, the integers between rows read in the products' frame, the code-bias gaps of this network
  and the one start the plane makes later.
- **dates in the text:** 2026-12-16, 2026-12-17
- **knobs / posture:** none changed in any reference file; no key added; nothing armed. Keys set in the cases (case
  files only): the network and user forms of section 3, `files.otl_blq_path` (the loading file of section 2), and
  for the pair `network.closed_loop.iono_file*` and `network.closed_loop.zwd_prior*` (the form of ORG3's row RQc99).
  The dose rows set `network.closed_loop.user_colour_sigma_zen_m` and `user_colour_tau_s`.
- **code:** none. Engines (named copies in `D:/GnssProcessorSupport/gates/exe/x64-Release/`):
  `gnss_processor_m1208r31.exe` (sha256[:16] d0062dbe12cf9616), `gnss_processor_m1216r32.exe` (8ccab0c34110c018),
  `gnss_processor_m1216r32b.exe` (8013e0eab1284e9d, the RINEX 2 phase-family intake), `gnss_processor_m1216r33.exe`
  (2b1777d92b3f5f59).
- **run dirs:** `D:/GnssProcessorSupport/runs_oge/` (section 12).
- **source:** the pages and readers of `D:/GnssProcessorSupport/gates/oregon_ge_2026-12-16/`: `OREGON_GE_SPEC.md`
  (the spec before any run), `OREGON_LOADING.md`, `OTL_FILE_CHECKS.md`, `STEP0_RESULTS.md`, `STEP0B_RESULTS.md`,
  `STEP1_RESULTS.md`, `STEP1GE_RESULTS.md`, `BISECT_SPEC.md`, `DOSE_SPEC.md`, `USERS_GE_RESULTS.md`; the managing
  session's orders and re-counts of 2026-12-16; `MOVING_USER_1216.md` and `STILL_USER_SPEC.md` (2026-12-17).

**Outcome.** Nothing is armed. On 98 paired starts the second system takes the first lasting hold from 52.75 min (GPS
only) to 14.0 min, the regional pair takes GPS only from 52.75 to 37.75 min and two systems from 14.0 to 8.5 min (83
sooner, 1 later; settled 3D 0.96 cm, no minute over three stated sigmas). No row holds an integer different from the
row it is paired with, but Oregon has no integer truth: agreement between rows is not proof. The pair reads the network's log folder, so a live
user cannot have it until it is on the wire (card [RGW](../cards/user-ar/RGW-REGIONAL-PAIR-ON-THE-WIRE.md)).
Every user here is processed as a moving receiver (2026-12-17). Kept still until its first hold, the GPS-only user
holds at 22.0 min instead of 37.75, and the two-system user at 8.0 instead of 8.5, settled at 0.57 cm.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The bed and the count of Galileo in the files (shown)

Source: `runs_orgn/obs/<day>/*.26o`, header and body read in full (`og_census.py`, `og_days.py`, `out/census_*.csv`).

| group | count | stations |
|---|---|---|
| network, Galileo E1 + E5a | 41 of 45 | all but the four below |
| network, Galileo E1 only | 2 | JIME, RSBG (RINEX 2.11) |
| network, no Galileo | 2 | BASQ, ONTO |
| users, Galileo E1 + E5a | 7 of 7 | MCSO, TDLS, COND, UKIA, CABL, OAKR, P381 |

- The same on both days. No other day of 277 to 326 has more Galileo stations or users.
- Galileo satellite-epochs with both bands: 0.82 to 0.998 at every station but PTSG (0.234, both bands on about 2
  satellites an epoch), KFRC 0.83, MDMT 0.87.
- Products: the CODE rapid orbit and clock files on disk carry the same 30 Galileo satellites on both days, the
  satellite antenna file covers all 30 on E1 and E5a. Nothing was downloaded. No attitude file (the engine's attitude
  laws, as in every run of the program).
- Signal names: C1C/L1C and C5Q/L5Q at the Septentrio RINEX 3.05 files; C1X/L1X and C5X/L5X at every Trimble file and
  every RINEX 2.11 file. Before engine m1216r32b, 17 network stations with RINEX 2.11 files never entered the Galileo
  integer fixing (their L1X/L5X were not taken into the pair E:L1C/L5Q). After it each holds 87.5 to 94.0 % of its
  Galileo rows in hours 3 to 6 (`STEP0B_RESULTS.md`).
- Receiver antennas without Galileo values in igs20.atx: BURN, GOBS, P446, REDM and the user CABL (the GPS values
  stand in; the error at CABL is likely about 0.01 narrow-lane cycle, spec section 5b).

## 2. The loading choice (shown)

One source for every position, the registry's (`OREGON_LOADING.md`, `OTL_FILE_CHECKS.md`):

- The registry's own records at 19 network stations and the users MCSO, CABL, P381.
- For the other 26 network stations and the users TDLS, COND, UKIA, OAKR: the loading file
  `otl/oregon_otl_step1.blq` of the stage folder, per constituent and component the complex mean of the registry
  records at the three nearest distinct sites, weights 1/distance, the daily shift removed. Three checks met before use
  (leave one out at the 73 records of the region, the file branch against the registry branch at one record station,
  the run-start source line of every station).
- Every network and user case carries `files.otl_blq_path` = that file. Nothing else of the loading keys changes.

Why: today's reference files would give the 26 stations and 4 users the EOT20 grid, which inland carries the daily
constituents 1.25 to 1.30 times the registry's (8 to 18 mm peak to peak in height beside a registry station), so a
mixture of the two sources steps between neighbours. Which source is right inland is shown (2026-12-16): the registry.
Twelve single-receiver runs at five inland sites follow it with a fitted factor of 0.98 +- 0.08 on its loading against
0.69 +- 0.06 on the grid's (card OTLG, section 8, "The witness, read").
The reference files are unchanged. The grid's error inland in the western US is recorded in card
[OTLG](../cards/network-vehicle/OTLG-OCEAN-LOADING-GRID-FALLBACK.md).

## 3. The cases

Base of every case: today's per-day file of 2026 at int `b68534f` (`config/golden/golden_field_gps_n146_refound.json`
for GPS only, `golden_field_n146_refound.json` for two systems), which differ from the plain reference files in the 7
day keys only. Each case is that file plus a form, and its writer asserts that nothing else differs.

- **Network form:** the day, MTCL's observation copy, the 45 stations with GipsyX positions and RINEX copies,
  `network.clock_datum_station` MTCL00USA, `network.closed_loop.enable` false (no built-in user), 24 h, 4 threads, the
  product path, the loading file. Two systems also: `estimation.estimate_tropo_gradients` false (a user-only flag
  the loader refuses on a network without its user).
- **User form:** the network case's base file plus `network.closed_loop.enable` true, the receiver (name, GipsyX
  position, RINEX copy), `replay_products_path`, `network.start_offset_hours` 2.995833 + 3k (starts at 03, 06, 09,
  12, 15, 18 and 21 UTC, 3 h each), `processing.elevation_mask_deg` 10, 4 threads, the loading file. 7 users x 7 starts
  x 2 days = 98 starts a row.
- **The pair** (ORG3's row RQc99): `iono_file` true, `iono_file_combine` plane, `iono_file_error_state` true,
  `iono_file_pivot_anchor` true, `iono_file_sigma_form` epoch, `iono_file_stations` the 45, `iono_file_logs` the case's
  network logs (cut 30 degrees, the loader's default); `zwd_prior` seed, `zwd_prior_logs`, `zwd_prior_sigma_m` per
  start as in RQc99 (MCSO about 0.0070 m, the other sites 0.0090 to 0.0126 m). The seed's 75 km bound refuses CABL
  (107.5 km to RSBG) and P381 (91.7 km to P392). The plane is fitted per constellation, so Galileo has its own.

| case | network | user | engine |
|---|---|---|---|
| (a) | GPS only, days 316, 318 | no pair | m1216r32 |
| (c-a) | the networks of (a) | the pair | m1216r32 |
| (b) | two systems, days 316, 318 | no pair | m1216r32b |
| (c-bi) | the networks of (b) | the plane only | m1216r32b |
| (c-b) | the networks of (b) | the pair | m1216r33 |

- **(a) to (b) is the lineage, not Galileo alone** (shown): the two-system file differs from the GPS-only file in 19
  keys (`processing.active_systems`, the wet-delay walk 3e-9 against 1e-9, rounding rule 3, the four pair-test keys,
  the three band-identity keys, the named reset absent, `filter.initial_std.rx_sat_code_bias` 0.05 against 0.12, and
  the user's tropospheric gradients).
- **Same-engine control of (c-b):** five starts of (b) (316, 03 h, MCSO, TDLS, COND, UKIA, CABL) rerun on m1216r33
  (row OGb33): both traces equal to (b)'s on m1216r32b, byte for byte.
- **(a) is slower than the old GPS-only rows** (49.5 and 55.5 min against 43.0 and 41.5 of ORG3's base pcCo99 on the
  same starts). One key back at a time on day 316 (`BISECT_SPEC.md`): the user's phase-colour dose of today's files
  (0.0041 m / 171 s) is the one that moves it (-11.0 min with the old 0.0022 m / 129 s, settled 1.25 to 1.19 cm).

## 4. The networks (shown)

| | GPS only, 316 | GPS only, 318 | two systems, 316 | two systems, 318 |
|---|---|---|---|---|
| run | `_rap_OGP_n316_24` | `_rap_OGP_n318_24` | `_rap_OGE_n316_24` | `_rap_OGE_n318_24` |
| exit, epochs emitted, withheld | 0, 2,880, 0 | 0, 2,880, 0 | 0, 2,880, 0 | 0, 2,880, 0 |
| wall | 260 s | 299 s | 666 s | 659 s |
| GPS held, hours 3 to 24 | 88.06 % | 87.45 % | 88.12 % | 87.89 % |
| Galileo held, hours 3 to 24 | | | 87.94 % | 88.74 % |
| GPS link-epochs held in both networks, at another integer free of frames | | | 0 of 694,313 | 0 of 693,859 |
| root changes, hours 2 to 24 | GPS 11 | GPS 11 | Galileo 12, GPS 11 | Galileo 8, GPS 11 |
| holds the post-fit phase contradicts, per 100 held link-hours | G 0.47 | | G 0.48, E 0.72 | G 0.40, E 0.42 |
| the same without WDBN | | | G 0.19, E 0.29 | G 0.15, E 0.13 |

- The 6 h two-system network of day 316 (step 0, `_rap_OGE_n316_6b` on m1216r32b): Galileo held 61.7, 94.0, 97.7,
  78.7, 90.4, 91.2 % by hour, 90.11 % in hours 3 to 6.
- WDBN holds most of the contradicted holds of both systems on both days (day 316: 21 of 35 Galileo, 18 of 30 GPS). The
  old GPS-only network has the same pattern, so it is a property of WDBN (a RINEX 2.11 file converted from Septentrio
  data), not of the loading file or the new settings. Its cause is not known (`STEP1_RESULTS.md`).
- JIME and RSBG (E1 only) stay in the solve on GPS, with no Galileo row. The GPS roots are identical in the two
  networks of a day.

## 5. The users, every row in one table (shown)

98 starts a row (49 a day), paired by start. Settled 3D: median from minute 60. Minutes over three stated sigmas:
epochs with the 3D error over three times the stated 3D sigma, 0.5 min each, summed over the starts (`og_over3.py`).
Integers: held at another integer than the row compared, free of frames (section 7 for rows on different networks).
Wrong-looking holds: 0 in every row.

| row | engine, colour dose | first lasting hold, median (min) | paired change (min), sooner / later / equal | settled 3D (cm) | time to 10 cm (min) | minutes over 3 sigmas | integers different |
|---|---|---|---|---|---|---|---|
| **(a)** OGa | m1216r32, 4.1 mm / 171 s | 52.75 | | 1.34 | 41.0 | 0.5 | |
| **(c-a)** OGca | m1216r32, 4.1 / 171 | 37.75 | -14.5 against (a), 83 / 1 / 14 | 1.27 | 19.8 | 14.5 (13.5 at OAKR, float) | 0 against (a) |
| **(b)** OGb | m1216r32b, 4.1 / 171 | 14.00 | -38.25 against (a), 98 / 0 / 0 | 0.96 | 11.5 | 0.5 | GPS 0 of 142,816 against (a) |
| **(c-bi)** OGcbi | m1216r32b, 4.1 / 171 | 10.25 | -3.0 against (b), 78 / 3 / 17 | 0.98 | 8.0 | 0.0 | GPS 0 of 389,051, Galileo 0 of 329,256 against (b) |
| **(c-b)** OGcb | m1216r33, 4.1 / 171 | 8.50 | -4.50 against (b), 83 / 1 / 14 | 0.96 | 7.0 | 0.0 | GPS 0 of 389,203, Galileo 0 of 329,352 against (b) |
| (a-d) OGad | m1216r32, 1.3 mm / 43 s | 36.25 | -15.0 against (a), 82 / 15 / 1 | 1.34 | | 349.0 (344.0 float) | 0 of 275,332 against (a) |
| (c-a-d) OGcad | m1216r32, 1.3 / 43 | 24.5 | -11.5 against (c-a), 87 / 9 / 2 | 1.30 | | 180.0 | 0 of 319,861 against (c-a) |
| (a-P) OGaP | m1216r32, 2.31 mm / 865 s (pooled) | 44.75 | -6.50 against (a), 93 / 2 / 3 | 1.31 | | 12.0 | 0 of 290,600 against (a) |
| (a-R) OGaR | m1216r32, each receiver its own | 44.75 | -7.50 against (a), 84 / 8 / 6 | 1.33 | | 1.5 | 0 of 290,386 against (a) |

- By site, (c-b) against (b), first lasting hold: MCSO -5.25, TDLS -5.50, COND -5.25, UKIA -5.25, OAKR -5.00, P381
  -3.75 (the plane only), CABL 0.00 at all 14 starts (CABL receives neither the plane nor the seed: outside the
  network's hull and the seed's bound). The seed's own share, (c-b) against (c-bi): 1.00 to 1.50 min at the five
  receivers inside its bound.
- (b) against (a): every site better in settled 3D (median 0.22 to 0.52 cm), no start worse by 0.5 cm.
- (c-a) against (a): P381 gains 12 to 17 min from the plane alone. CABL unchanged on all 14 starts.
- The dose rows: one pooled 1.3 mm / 43 s serves five receivers and costs TDLS and OAKR (their float states a sigma too
  small, 314 of the 349 minutes over three sigmas, 2 starts lose their hold). The pooled power-matched dose (a-P)
  misses the bar of 10.5 minutes by 1.5 (one start, 318_18_tdls, float from minute 73.5). Each receiver's own
  matched dose (a-R) passes (1.5 minutes, no start loses a hold). Where a live user's dose comes from is open
  (`DOSE_SPEC.md` sections 8 to 10, card [PCD](../cards/user-ar/PCD-USER-PHASE-COLOUR-DOSE.md)).

## 6. The stop lines and forecasts beside the results

Written in `OREGON_GE_SPEC.md` section 5 (before any run) and `DOSE_SPEC.md` sections 5 and 9 (before those rows).

| written before the run | result | |
|---|---|---|
| Step 0 (6 h, two systems): exit 0, every epoch out; Galileo held in hours 3 to 6 within 10 points of GPS; GPS within 1 point of the GPS-only run; 4 to 12 min wall | exit 0, 720 of 720, 0 withheld, 207 s; Galileo 90.11 % against GPS 89.42 %; GPS -0.95 point | met |
| Step 0 line 5: Galileo root changes in hours 2 to 6 at most 5 | 6 (five of them 02:21 to 03:23, with 4 to 8 Galileo satellites in the graph), the same in both engines | missed by one, reported |
| Steps 0 and 1 lines 1 to 4 and 6 (no run fault, no Galileo station refused over 10 %, GPS within 3 points and 0 links different, Galileo held at least 70 %, contradicted Galileo holds at most twice GPS) | section 4 | met on both days |
| (a): first lasting hold 30 to 42 min, settled 1.5 to 2.5 cm | 52.75 min, 1.34 cm | hold outside (slower: the user's colour dose, section 3) |
| (b): 12 to 20 min, settled 1.2 to 2.0 cm | 14.00 min, 0.96 cm | hold inside, settled better |
| (b) a gain over (a): 5 min or more sooner, more starts sooner than later, no site worse by 0.5 cm, wrong-looking holds no more than (a), 0 GPS integers different | -38.25 min, 98 / 0, every site better, 0 wrong-looking, 0 of 142,816 | met |
| (c-a): 6 to 10 min sooner than (a) | -14.5 | larger than forecast |
| (c-b): 0 to 4 min sooner than (b); risk: the seed's sigma not known on (b) networks | -4.50; the seed's own share 1.0 to 1.5 min | just past the forecast |
| The pair a gain (c-a over a, c-b over b): 2 min or more sooner, more sooner than later, 0 integers different, no site worse by 0.5 cm | (c-a) -14.5, 83 / 1; (c-b) -4.50, 83 / 1; integers 0; no site worse | met for both |
| Stop at once on any user integer different, or a wrong-looking hold (a) does not have | none | not met by any row |
| (a-d): -11 to -16 min; 1 to 4 starts later by more than 10 min | -15.0; 8 starts (2 without a hold) | the risk larger than forecast |
| (a-P), (a-R): minutes over three sigmas not above 10.5, no start without a hold that (a) holds | (a-P) 12.0, 0 lost; (a-R) 1.5, 0 lost | (a-P) misses by 1.5, (a-R) passes |

## 7. Integers between rows on different networks: the products' frame (shown)

- Two rows that replay different network products ((b) against (a)) cannot be compared per signal as they are. The
  two networks' phase corrections (clock less phase bias) differ by whole cycles on some satellites (G20 from 21:50
  on day 318: one cycle on L1C and on L2W, every other satellite within 0.06 cycle), and each user holds the integer
  its own product implies. They also differ by an ionosphere-like term per satellite (G06 at start 316_03: -0.43
  cycle on L1C, -0.55 on L2W, ratio 1.28 = f1/f2), which a user with a free slant ionosphere takes into its
  ionosphere state. Per signal, that term rounds to a false cycle.
- The reader `og_int_pairs.py` (stage folder) takes each network's products out in the ionosphere-free form per epoch
  and system, in narrow-lane cycles. Every integer pair other than (0, 0) gives a value other than 0. (b) against (a):
  **0 of 142,816 GPS satellite-epochs** at another integer (23,437 epoch-systems compared, 160 not compared, largest
  departure 0.135 narrow-lane cycle).
- Without the products' frame the same rows give 85,956 of 287,826 GPS satellite-epoch-signals "different" in 957
  spans. An earlier summary that printed only the last 8 lines of that output read as "one difference" (G20 at 4 users);
  it is corrected in `USERS_GE_RESULTS.md` (2026-12-16, 19:55).
- Rows on the same products (every other comparison of section 5) are unaffected: the products cancel there.
- The network comparison of section 4 (link integers between stations) is unaffected: the satellite phase bias
  cancels in a link.

## 8. Code-bias gaps on this network (shown)

The rows carry the reference files' gap response (`network.closed_loop.code_bias_gap_response`, card CBG) without
`network.closed_loop.code_bias_gap_antenna` (armed later on 2026-12-16). In (b) and (c-bi), 82 of 98 starts open a gap:
139 gaps, 355 signal-epochs without a code bias, 2,082 satellite-epochs barred from a new fix, 81 re-validations
passed. In the user logs every verdict is Galileo (13 satellites) and every one validated, no GPS hold was tested
(the managing session's reading).

- Every gap is a Galileo E5a code signal (C5Q, C5X for the RINEX 2 users), at a satellite's rise into or set from the
  network: day 316 16 runs (9 at a rise, 7 at a set, 35 product epochs), day 318 12 runs (7, 5, 28 epochs), 1 to 3
  epochs each.
- At every gap epoch the satellite is above the network's 15 degree mask at exactly two stations on E1 code and one on
  E5a code, at 15.0 to 16.0 degrees: the south-west corner, PTSG00USA at 62 of the 63 gap epochs with P15400USA (55) or
  ONAB00USA (7). PTSG00USA gives E1 code at those epochs and E5a code at none of them: over day 316 it has 17,935 Galileo E1 code rows
  and 6,351 E5a code rows (P15400USA 17,938 and 17,951). The network then carries the clock and the E1 code bias but
  no E5a code bias for those epochs.
- The users' mask is 10 degrees: they see the satellite at 10.2 to 15.7 degrees at the gap epochs and already track
  it. Each gap run reaches six or seven of the seven users (139 openings in all).
- Likely, why so many here against the 2026 reference days (12 of 788): a regional network whose rising and setting
  satellites are seen first and last by one or two edge stations, with one corner station tracking E5a on about a
  third of the Galileo satellites. Not known: whether PTSG00USA's receiver or its file lacks the E5a signal.

## 9. Start 318_12_p381, the one start the plane makes later (shown unless marked)

- 13.0 min in (b), 20.5 in (c-bi) and (c-b) (identical there for the first 25 min: no seed at P381). With the plane
  the float ambiguities sit 0.1 to 0.6 cycle off the integers held later on every satellite, all with one sign
  against the near-zenith pivots E13 and G32, largest at low elevation, and the two frequencies split like a range
  term, not like ionosphere. The pair test (`pair_frac`) refuses from minute 10.0 to 19.5. The float 3D error is 0.16
  to 0.31 m at minutes 6 to 16 (stated 0.12 to 0.21 m), against 0.06 to 0.10 m without the plane.
- The plane's largest error at P381 in this start is E15 at minutes 13 to 18.5 (-2.57 cm against the held ionosphere
  of (b), rms z 2.22, its support falling from 30 to 14 stations), but E15's float converges from minute 14. Likely
  an error common to the satellites relative to the reference satellite, pushed into height, clock and wet delay.
- Over all 14 starts (minutes 13 to 180, epochs where (b) holds): the plane's error at P381 is the largest of the six
  users given the plane (rms 3.25 cm against 2.41 to 2.84, rms z 1.06 against 0.74 to 0.89, z beyond 3 at 0.53 %
  against 0.02 to 0.22 %), with no thinner support (given at 96 % of its satellite-epochs above the cut, median 41
  sites). So the correction at the eastern edge is less honest than at the others. Likely it is also why P381's
  settled 3D rises 0.07 to 0.09 cm with the plane in both systems' rows (not shown).
- Readers `og_float_frac.py`, `og_plane_err.py`, `og_plane_pool.py`; `USERS_GE_RESULTS.md` (19:55), `out/plane_pool_cb.txt`.

## 10. What (c-b) still waits for, by gate

Median minutes per start before the first lasting hold in (c-b) (`og_gate.py`, `out/cb_gate.log`): the first ten
epochs (`min_epochs`) 5.0, `success_rate` 2.5, a fix not yet lasting 0.5, `ratio_low` 0, `no_nl_candidate` 0,
`pair_frac` 0 (12 starts wait longer there than in (b), +19.5 min summed). The 5.0 minutes of the first ten epochs are
the rule's name for the epochs in which no search runs, not a wait it adds: at the first epoch the rule lets through,
every one of the 98 starts is refused by the success rate, the ratio or a missing wide lane (72, 23 and 3), and a count
of 1 leaves the middle first lasting hold of (c-b) at 8.50 minutes (13 starts sooner, 18.0 min in all, none later, 0
integers different). The count binds at none of 984 starts read and stays at 10
(`D:/GnssProcessorSupport/gates/ge_port_2026-12-06/FIRST_EPOCHS_SPEC.md`, sections 2 and 6).

## 11. What is not shown

- 30 s data only, no 1 s data.
- Two days of one season (2026 days 316 and 318, November).
- One region (Oregon, 41.8 to 46.1 N, 116.1 to 124.3 W), one network density.
- Rapid products (CODE rapid operational), not final.
- The networks' built-in users: off in every network case (`network.closed_loop.enable` false).
- A live user: every user replays a product file, and the pair reads the network's log folder, not the wire.
- Integer truth: none on observed data. 0 integers different between rows is agreement, not proof. The second sign
  is the held arcs at the known position (`OREGON_GE_SPEC.md` section 5b).
- Galileo's share alone: (a) to (b) is the whole lineage of 19 keys (section 3). A two-system file with GPS only was
  not run.

## 12. The figures of ORG3 and of the list state stand as written

- Card [ORG3](ORG3_oregon_regional_pair_2026-12-05.md) (RQc99: 41.5 to 31.75 min) was read on engine m1205r16 with
  other settings and no loading at 26 stations. Its figures stand as written. They are not comparable with (a) and
  (c-a) here.
- `D:/GnssProcessorSupport/gates/ge_port_2026-12-06/GE_LIST_STATE.md`, rank 2, gives "29 of 58 stations, 4 of 7 users"
  with Galileo. It stands as written there. The count of the files is section 1 (41 of 45 and 7 of 7 in the bed, 51 of
  57 overall).

## 13. Files of the runs to keep

`D:/GnssProcessorSupport/runs_oge/`:

- **The networks** (every user row reads their products and logs): `_rap_OGP_n316_24`, `_rap_OGP_n318_24`,
  `_rap_OGE_n316_24`, `_rap_OGE_n318_24`; step 0: `_rap_OGP_n316_6`, `_rap_OGE_n316_6`, `_rap_OGE_n316_6b`.
- **The user rows of section 5** (98 starts each): `_rap_OGa_*`, `_rap_OGca_*`, `_rap_OGb_*`, `_rap_OGcbi_*`,
  `_rap_OGcb_*`, `_rap_OGad_*`, `_rap_OGcad_*`, `_rap_OGaP_*`, `_rap_OGaR_*`; the control `_rap_OGb33_316_03_*` (5).
- **Rows read but not graded as users:** the bisection `_rap_OGb0_*` to `_rap_OGb9_*` (day 316, 49 each); the dose
  measurement `_rap_OGam_*`, `_rap_OGcam_*`; the measuring rows with an empty colour column `_rap_OGaz_*`,
  `_rap_OGbz_*`, `_rap_agz_*` (the simulator bed's users, for the calibration); the RINEX 2 user check
  `_rap_OGv2_316_03_*` (4); the loading checks `_rap_OGC_*`, `_rap_OGB_file_316_p392`, `_rap_OGB_reg_316_p392`; the
  loading witness `_rap_OGW_*` (12).
- **The stage folder** `D:/GnssProcessorSupport/gates/oregon_ge_2026-12-16/` (pages, readers, `out/`, the loading file
  `otl/oregon_otl_step1.blq`) and the four engines named in the STATUS block.

## 2026-12-17: the user moving, and the user keeping still (shown unless marked)

Sources: `D:/GnssProcessorSupport/gates/oregon_ge_2026-12-16/MOVING_USER_1216.md` (2026-12-16 23:50) and
`STILL_USER_SPEC.md` (forecast written 2026-12-17 00:02, before the runs; results in its section 7, 00:28). Runs of the
still user: `D:/GnssProcessorSupport/runs_oge/_rap_OGcaS_*` and `_rap_OGcbS_*` (98 starts each).

**Every Oregon user is already processed as a moving receiver.** Each start has `filter.process_noise.position_q` 100
m^2/s, `estimation.estimate_velocity` false and `filter.initial_std.position` 100 m. With no velocity state the user adds
3,000 m^2 an axis at each 30 s prediction (`StateManager::addMotionQ_`), so nothing of the position carries from one
epoch to the next. The rows of section 5 are therefore moving-user rows, and a lower bound for a real walker (the
antennas stand still: no loss of sky, no extra multipath, no slips from blockage).

| row | systems | regional pair | first lasting hold, min | horizontal median / 95th, cm | up median / 95th, cm | over three sigmas, min | falls back to float |
|---|---|---|---|---|---|---|---|
| OGa | GPS | no | 52.75 | 0.49 / 1.28 | 1.05 / 3.62 | 0.5 | 0 |
| OGca | GPS | yes | 37.75 | 0.50 / 1.26 | 1.01 / 3.20 | 14.5 | 0 |
| OGb | GPS + Galileo | no | 14.00 | 0.40 / 1.03 | 0.81 / 2.75 | 0.5 | 0 |
| OGcb | GPS + Galileo | yes | 8.50 | 0.42 / 1.04 | 0.80 / 2.49 | 0.0 | 0 |

Errors are every epoch from the first lasting hold to the end of each start. After the hold none of the 392 starts has an
epoch with no pair held. The fewest pairs held at any epoch is 2 GPS only and 3 with two systems. When a held pair
leaves, the position moves no more than at other epochs (horizontal step medians 1.7 to 2.6 mm in both groups).

**The user keeping still:** the same starts with `position_q` 0 and nothing else changed (an existing setting, no new
code), engine m1216r33, 196 starts, every exit 0.

| | OGcaK (moving) | OGcaS (still) | OGcb (moving) | OGcbS (still) |
|---|---|---|---|---|
| first lasting hold, median of 98, min | 37.75 | **22.00** (paired -12.75, 98 sooner, 0 later) | 8.50 | **8.00** (paired -1.00, 51 sooner, 4 later) |
| the 18:00 starts, days 316 and 318 | 85.0, 78.0 | 48.0, 44.0 | 8.5, 12.5 | 9.5, 11.0 |
| settled 3D median (from minute 60) | 1.27 cm | **0.67 cm** | 0.96 cm | **0.57 cm** |
| time to 10 cm, median | 19.8 min | 9.2 min | 7.0 min | 6.0 min |
| integers different, free of frames | | 0 of 326,199 | | 0 of 399,679 GPS and 337,930 Galileo |
| holds lost | | 0 | | 0 |
| minutes over three sigmas | 14.5 | 77.0, all at CABL (316_03 and 318_09, at most 3.5 sigmas) | 0.0 | 0.0 |
| error over stated after the hold, median / 95th | 0.45 / 1.20 | 0.75 / 2.11 | 0.48 / 1.25 | 0.71 / 1.96 |
| horizontal epochs over three stated sigmas after the hold | 0.0 % | **1.5 %** | 0.0 % | **1.7 %** |

Keeping still until the first hold pays with GPS only (12.75 minutes at the paired median, 98 of 98 sooner) and hardly
with two systems: the two-system gain (1.00 minute at the paired median) sits on the 1-minute line set before the runs,
not under it, and buys accuracy instead (settled 0.57 against 0.96 cm). No start of either row holds before minute 6.0.
The still position states 2.3 to 2.5 mm in the horizontal and passes three stated sigmas there at 1.5 to 1.7 % of the
epochs after the hold. Its stated 3D sigma falls from 14 to 16 mm in the first half hour after the hold to 6 to 7 mm after
two hours, with height and troposphere still loose. Not run: a switch from still to moving at the hold within one start
(no setting does it).

**Advice (the managing session, 2026-12-17):** for a receiver on a point, keeping it still is the setting to use with GPS
alone. With Galileo it buys accuracy, not time. No design follows.

**For the later list (likely, not shown):** what the still user gains is knowledge of the displacement that the phase does
not hold, so an IMU would give a moving GPS-only user some of these 12 minutes.

## 2026-12-17, 02:50: two systems with the pair, every fixing test opened (shown)

Source: `D:/GnssProcessorSupport/gates/oregon_ge_2026-12-16/CALIB_WRONG_SPEC.md` (sections 2, 5, 7 and 8, forecast
written before the runs). Engine m1216r33 (sha256[:16] 2b1777d92b3f5f59). Runs `D:/GnssProcessorSupport/runs_oge/_rap_OGcbx_*`,
98 starts, every exit 0, "ratio>=1.2" in every log.

**The row OGcbx** is the 98 starts of (c-b) OGcb with these settings changed, in the case files only:

| setting (`estimation.ambiguity_resolution.`) | OGcb | OGcbx |
|---|---|---|
| `ratio_threshold` | 4.0 | 1.2 |
| `min_success_rate` | 0.99 | 0.5 |
| `nl_pair_sigma_test`, `nl_pair_settle_test`, `nl_pair_common_test`, `nl_pair_small_call_odds` | true | false |
| `nl_max_per_pair_frac` (applies once `nl_pair_sigma_test` is off) | absent (loader 0.15) | 0.5 |
| `wl_admit_rounding_test` (off: the wide lane is admitted by `wl_max_frac`, loader 0.40) | true | false |
| `max_position_sigma_m` | 0.05 | 0.15 |

Also set: `logging.enable_state_trace` true. Unchanged: `min_epochs` 10, `elevation_mask` 20, `hold_release_cyc` 0.25,
`hold_variance` 1e-7, `wl_branch_check`, `wl_from_float`. No reference file changed, nothing armed.

**Result.** 0 wrong holds at 98 starts. Graded against OGcb with the frame from the pivot (the user's ambiguities are
differenced against a pivot satellite): 680,991 held satellite-signal-epochs, 679,869 graded (99.8 %). First lasting hold
median 8.5 min against 8.5 (sooner at 57 starts, later at 40). How the fixing call ended, over all epochs, OGcbx against
OGcb: fixed 32,089 against 33,248, `pair_frac` 2,093 against 125, `min_epochs` 980 against 980, `success_rate` 100
against 705, `ratio_low` 11 against 215, `no_nl_candidate` 7 against 7. The 2,093 `pair_frac` endings are calls whose
chosen integer lies more than 0.5 cycle from the float in some pair: that bound and `wl_max_frac` stayed in force.

The same opening elsewhere, same engine:

| case | wrong holds (starts) | over 10 cm | released by the user's tests |
|---|---|---|---|
| Oregon GPS only with the pair (OGcaKx against OGcaK) | 12 of 98 | 12 (0.27 to 1.90 m) | 0 |
| Oregon two systems with the pair (OGcbx against OGcb) | 0 of 98 | | |
| global GPS only (kBLhy against kBLh, wide-lane rounding test kept at 0.5) | 10 of 49 | 9 | 0 |
| global two systems (pGLhx against pGLh) | 14 of 50 | 14 | 0 |

An earlier opened row, OGcbw, left `nl_max_per_pair_frac` at its loader value 0.15 and so did not open the pair test:
0 wrong holds as well, but its first lasting hold comes later (median 58.5 min against 9.0 at the 78 starts where both
hold) and 20 of its starts never hold.

**What it says.** With every fixing test it was given opened (two bounds stayed), the two-system user with the regional
pair holds no wrong integer at 98 starts and holds as soon as before. On this network its integers are right because
of the geometry and the corrections, not because the tests are strict. GPS only, under the same opening, holds 12 wrong
sets.

**The integer counts of this record in the pivot frame.** The counts "integers different" of section 5 and of the
section of 2026-12-17 (the user keeping still) were read with a frame taken as the median over satellites, which can
hide a wrong integer shared by every compared satellite. Read again with the frame from the pivot
(`og_int_pairs_pivot.py`, and `og_int_pairs_pivot_if.py` for (b) against (a), whose products differ): every count stays
0, and both rows used the same pivot at every compared epoch-signal (`CALIB_WRONG_SPEC.md` section 9.3).
