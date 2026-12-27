# OTLG: ocean tide loading from the tide grid for stations without a registry record

**STATUS**

- **id:** OTLG
- **topic:** network-vehicle
- **status:** open
- **summary:** Seven of the 55 network stations and four of the 17 user receivers have no ocean loading record in the registry and run without loading, up to 61 mm of height. The EOT20 grid (`data_download.nc_path`) serves them; its runs of 2026-12-07 pass on integers and height. It keeps the daily shift that `otl_remove_diurnal_translation` takes out of the registry's loading, 10 to 18 mm on a day like 2026 day 153, so it is armed only together with the new key `model_corrections.otl_grid_remove_diurnal_translation`. The grid is false in parts of eastern North America and near the mouth of the Amazon, with S2 amplitudes of up to 1.25 m; `model_corrections.otl_grid_max_departure_mm` refuses it there. Both keys built 2026-12-07; armed with the grid in the field reference files. Run together the same day (section 7): every line passes but two, both CIBG00IDN on day 145. Inland in the western United States the grid's diurnal band is 25 to 30 % larger than the registry's, in phase, 8 to 18 mm of height in Oregon, and the check cannot see it. Single-receiver runs there follow the registry (factor 0.98 +- 0.08), and the grid leaves about half the loading (section 8, 2026-12-16). Three of the seven network stations have a registry record 4 to 162 m away under a sibling name, which the name match misses, and none of the seven gets horizontal loading, up to 21 mm of amplitude at WARK00NZL (section 9, 2026-12-17).
- **dates in the text:** 2026-12-07, 2026-12-16, 2026-12-17
- **knobs / posture:** `data_download.nc_path`, `model_corrections.otl_grid_remove_diurnal_translation` and `model_corrections.otl_grid_max_departure_mm` 2 (ledger rows ARMED): the field reference files of both lineages.
- **code:** `removeOtlDiurnalTranslation` with `OtlTranslationRows::UpOnly` (`src/core/corrections/OceanTideModel.cpp`), the source chain (`Geometry::loadData`, `src/core/model/ModelGeometry.cpp`), the check (`otlGridDeparture`, same file as the removal), its refusal and the line that counts the sources (`src/core/corrections/OceanTideSource.cpp`); tests `tests/test_otl_grid_translation.cpp`, `tests/test_otl_grid_check.cpp`. Branch `corr/otl-grid-shift-2026-12-07`.
- **source:** the managing session's order of 2026-12-07; the study `D:/GnssProcessorSupport/gates/ge_port_2026-12-06/OCEAN_LOADING.md`; card [OTL](../../record/refound/OTL_ocean_tide_loading_source_2026-10-16.md).

**Outcome.** Run, and armed in the field reference files. Without a registry record a station has no ocean loading; at two network stations that is about 5 cm of height, and the station's wet delay takes up a third of it. The grid with the daily shift out and the check at 2 mm moves no held integer on three networks or in 104 user starts; ARHT00ATA's height error goes from 20.7 to 6.4 mm rms over eight days. Two lines set before the runs are missed, both through CIBG00IDN on day 145 (section 7).

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The case

The engine takes a station's ocean loading from the registry of station records, else from a BLQ file, else from the EOT20
grid, else from nothing. The reference files name neither a BLQ file nor the grid. Without a record, and so without loading:

- network: FFMJ00DEU, GAMB00PYF, GOP600CZE, LEIJ00DEU, NYA200NOR, WARK00NZL, WTZS00DEU;
- users: ARHT00ATA, CIBG00IDN, UTQI00USA, WUH200CHN.

Height, peak to peak, in mm: what the station misses now, and the daily shift that the grid alone would leave in.

| | day 145: misses now | left by the grid alone | day 153: misses now | left by the grid alone |
|---|---|---|---|---|
| WARK00NZL | 56 | 4 | 61 | 13 |
| GAMB00PYF | 49 | 3 | 29 | 11 |
| NYA200NOR | 19 | 5 | 21 | 18 |
| the four German and Czech stations | 9 to 10 | 4 | 14 to 15 | 14 |
| ARHT00ATA | 8 | 5 | 49 | 19 |
| CIBG00IDN | 22 | 3 | 39 | 10 |
| UTQI00USA | 8 | 6 | 21 | 19 |
| WUH200CHN | 8 | 1 | 17 | 5 |

So on a day like 153 the grid alone gains nearly nothing at five of the seven network stations.

Card OTL rejected the grid in October (its section 8.4). The grid was then read with its phases reversed (fixed
2026-11-13, `4d4dd3a`), so that reading no longer counts.

## 2. What is built

Both default to today's behaviour; products are unchanged.

- **`model_corrections.otl_grid_remove_diurnal_translation`.** Where the grid serves a station, the daily shift (K1 O1 P1
  Q1) is taken out of its height. The table and the function are the registry's, with an argument for the rows to change:
  the grid has no east and north loading, and taking the shift out of those would apply it with the sign reversed. The
  registry's branch and its key are untouched.
- **The count of sources, no key.** One line when the stations are built and one at the run end, in network, user and PPP
  runs: how many stations take the registry, a BLQ file, the grid, nothing, with the names of the last two. A warning when
  a station has none.

The table was fitted to the registry. It holds for the grid: at the registry's 597 IGS stations the up values of the two
differ by 0.45 mm (K1) and 0.26 mm (O1) in the median.

## 3. The grid alone, run on 2026-12-07 (engine m1207r27)

Not to be armed in this form. Against the reference files as armed:

| | read |
|---|---|
| GPS + Galileo network, day 145 | all 386,554 link-epochs held in both runs on the same integers; held share 77.91 to 77.86 %; sign and residual releases 27 to 29 (bar 37) |
| its 17 users with the key | 3 h settled median 1.42 to 1.58 cm: **misses its bar of 0.05**, through CIBG00IDN alone |
| the four users without a record, eight days, 64 starts | all 8,300 pairs held in common on the same integers; no first hold moves; height error -0.72 mm (paired median) |
| GPS-only network, day 145 | all 199,668 on the same integers; 75.85 to 75.86 %; releases 13 to 12 (bar 17) |
| the four users, GPS-only, five days, 40 starts | all 2,343 pairs on the same integers; height error -0.53 mm |

The network's wet delay confirms the grid: at all seven stations it had taken up 0.30 to 0.35 mm per mm of missing height,
and the grid takes that out.

## 4. Where the grid is wrong

Against the registry at all 3,237 records with loading, the grid's height error over 24 h, peak to peak, is 6 mm in the
median and up to **559 mm** in eastern Canada and the north-east US, where it is worse than no loading at 263 of 316
records. Around the Salish Sea it reaches 76 mm. The eleven stations of section 1 are sound (the nearest registry record
agrees with the grid within 1.3 mm, WUH200CHN within 3.9; GAMB00PYF has no neighbour).

- Exposed once the grid is armed: a receiver without a record in those regions.
- Exposed today: every user of the starting configurations (`ppp_internal`, `ppp_rtk_internal`, `ppp_start_dual`,
  `ppp_rtk_start`), which take the grid for every receiver.

A check inside the file would find most of it: K2 should be about 0.27 of S2, and P1 about 0.33 of K1. Refusing the grid
where either is off by over 2 mm refuses 473 of the 491 clearly wrong records and 2 where the grid helps. Not built.

## 5. Owed

After the engine of the next merge round: the two-system network on days 145 and 153 with both keys, the 64 starts, the
GPS-only network of day 145 and its 40 starts; what counts as better at the five small stations on day 153 is fixed before
those runs. Then the arming of both keys in the field files. Horizontal loading for a station without a record is not
planned.

## 6. The check of section 4, built (2026-12-07)

**`model_corrections.otl_grid_max_departure_mm`**, in mm of height, default 0 = off. Where a station takes the grid, K2 is
compared with 0.272 of S2 and P1 with 0.331 of K1, as phasors, before the daily shift is taken out. If either is off by
more than the bound, the grid is refused: the station has no loading, as without a record. One warning names the station,
the two departures and the bound, and the count of sources has a number of its own for refused stations.

The bound to be armed is **2 mm**. What each bound would do at the 3,237 registry records, if all took the grid:

| bound, mm | refused | of the 491 clearly wrong | where the grid helps | largest error left, mm |
|---|---|---|---|---|
| 1.0 | 943 | 484 | 36 | 27 |
| 1.5 | 660 | 476 | 4 | 42 |
| **2.0** | **549** | **473** | **2** | **58** |
| 3.0 | 367 | 360 | 0 | 76 |
| 5.0 | 183 | 182 | 0 | 76 |

- Clearly wrong: the grid's error over 24 h is larger than the loading itself and than 15 mm. It helps: its error is under
  half the loading.
- The registry's own values reach 0.72 mm, the eleven stations of section 1 reach 0.38.
- It misses the Salish Sea (Seattle to Vancouver), where the tide itself is off, by up to 58 mm, in the right ratios.

Script: `otl_gridguard.py` in the study's folder (`D:/GnssProcessorSupport/gates/ge_port_2026-12-06`).

Owed on the round's engine, besides section 5: with the bound at 2, two user starts and one network start-up equal to the
runs without it to the byte, apart from the start-up lines; no reference station is refused.

### 2 mm or 5 (2026-12-07)

Over the same 3,237 records, with a refused station's error being the loading it goes without:

- **5 mm refuses** 183 records, and at every one no loading is better than the grid.
- **5 mm keeps** 366 records that 2 mm refuses, and at 334 of those the grid is worse than no loading.
- **The error left,** rms: 9.3 mm at 2, 11.2 at 5, 46.0 without a check. At 1.5 it is 9.3 too, at 1 and at 3 it is 9.9.
- **South America goes the other way:** of its 10 records between 2 and 5 mm the grid is better than no loading at 9, by up
  to 14 mm (BRAZ00BRA), six of them in the data tree's folders.

So the bound stays 2. Script: `otl_gridbound.py`, same folder.

## 7. The complete form, run (2026-12-07, engine m1207r28)

The grid, its daily shift out, the check at 2 mm, against the reference files as armed. The reading rule was written before
the runs; full result: `D:/GnssProcessorSupport/gates/ge_port_2026-12-06/OCEAN_LOADING.md`, "The complete form".

| | base to complete form | |
|---|---|---|
| networks: integers held in both runs | all the same: 386,540 link-epochs (two-system, day 145), 393,920 (day 153), 199,650 (GPS-only, day 145) | passes |
| held share, % | 77.91 to 77.86, 78.60 to 78.59, 75.85 to 75.85 | passes |
| sign and residual releases | 27 to 29 (bar 37), 16 to 17 (bar 22), 13 to 12 (bar 17) | passes |
| the 17 users on the day-145 network, integers and first holds | all 3,822 pairs the same; none later by over 0.5 min | passes |
| **their 3 h settled median** | **1.42 to 1.58 cm, where 1.47 is the most allowed** (5 h: 1.47 to 1.43, passes) | **missed** |
| **no start of them worse by over 0.5 cm** | **CIBG00IDN +0.60 (3 h) and +0.54 (5 h)** | **missed** |
| the four users without a record, eight days, 64 starts | all 8,290 pairs the same; no first hold moves; height error -0.37 mm (paired median), -2.7 (mean) | passes |
| the same four, GPS-only, five days, 40 starts | all 2,337 pairs the same; no first hold moves; -0.57 mm, -0.9 | passes |
| no receiver worse by over 3 mm on four of its five days | at most two (CIBG00IDN, GPS-only, 3 h) | passes |
| the check | refuses nobody; without it two starts and a network start-up are equal, apart from the options line and timing figures | passes |

Both misses are CIBG00IDN on one day. The rule made before the runs counts them as harm only if the line over five days is
missed too, and it is not.

**The shift is worth taking out.** At the five small network stations on day 153 the error left in the wet delay falls to 0.07
to 0.34 mm rms, from 0.66 to 1.32 with the grid alone and 0.70 to 2.14 with no loading. The rms over the eight 5 h starts of
each start's mean height error, mm:

| | no loading | grid alone | complete |
|---|---|---|---|
| ARHT00ATA | 20.7 | 9.3 | 6.4 |
| CIBG00IDN | 16.4 | 12.5 | 12.2 |
| UTQI00USA | 25.9 | 22.4 | 25.4 |
| WUH200CHN | 20.7 | 22.1 | 22.4 |

**Two more sign releases at WARK00NZL on day 153.** G22's is false: the base holds the same integer to the end. G20's is not
settled: only the complete form (and the grid alone) holds it.

Not run: the field files themselves (2024 day 129); a third network day.

## 8. Inland in the western United States the grid's diurnal band is 25 to 30 % too large (2026-12-16)

Found on the dense Oregon network (2026 days 316 and 318). Study: `OREGON_LOADING.md` in
`D:/GnssProcessorSupport/gates/oregon_ge_2026-12-16`, with its scripts (`og_load.py`, `og_load_d.py`, `og_load_inland.py`,
`og_witness.py`). The grid is compared with the FES2014b records of the registry (`ncn20_SIF.json`). `igs20_SIF.json` holds
the same values: 0.0 mm peak to peak apart at the 13 North American stations in both. Height as the engine applies it,
2026 day 316:

- **Equal on the open coast.** 0.5 to 2.8 mm peak to peak (TFNO, UCLU, HARV, VNDP, SNI1, CAT1), within 0.4 mm per
  constituent on the Oregon coast.
- **Larger inland.** K1, O1 and P1 are 25 to 30 % larger in the grid, with the same phase within 2 deg. Over the 73
  Oregon records the difference grows with the distance from the sea: 4.3 mm peak to peak within 15 km, 8.0 at 15 to
  50 km, 12.1 at 50 to 150, 14.9 beyond 150, against a loading of 55 to 93 mm. K1, grid over record, by region: Oregon
  inland 1.27, Idaho and Montana 1.25, Colorado and Kansas 1.07, Missouri and Illinois 0.98, Texas 0.97, Gulf coast 0.89.
- **Basins.** Los Angeles 5 to 12 mm, Mojave and Owens valley 12 to 18, Puget Sound and the Fraser valley 23 to 58 (the
  Salish Sea of sections 4 and 6).
- **The check of section 6 does not see it.** The diurnal band grows as a whole, so P1 stays near 0.331 of K1. The
  two-system network of day 316 on the reference file (`D:/GnssProcessorSupport/runs_oge/_rap_OGE_n316_6`, 6 h) took
  the grid at 26 of its 45 stations, "grid refused 0": the departures there are at most 0.32 mm (K2) and 0.43 mm (P1),
  against the bound of 2.
- **Not a sign or frame fault.** A reversed phase or a frame term would show at the coast as much as inland. Which
  source is right inland is not shown by these comparisons. Likely the registry: a convolution with the loading Green's
  function at each position, held identically by two files made for geodesy, where the grid is an altimetry product.
- **A first witness.** Old GPS-only user starts at MCSO (84 km from the coast) follow the record: a fitted factor on it
  of 0.98 +- 0.07, and on the grid's excess -0.07 +- 0.38 (0 when the registry is right, 1 when the grid is). The inland
  users of that network cannot be read: it ran 26 of its 45 stations without loading, and their unmodelled motion has
  the same shape as the users' own loading. Single-receiver runs without a network are ordered: P381, P392, P386, BURN,
  P739 inland and MCSO, days 316 and 318, forecast written first (`WITNESS_FORECAST.md` beside the study). Their result
  is added below when read.
- **Exposure.** Since 2026-12-07 every station or receiver without a registry record takes the grid; in the western
  interior that is an error of 8 to 18 mm peak to peak, in Oregon. For the Oregon network, the next runs of the regional
  study take the registry's values instead: the 22 own records, and a loading file for the other 30 positions with the
  mean of the three nearest records (weights 1/distance, diurnal translation removed).

### The witness, read (2026-12-16)

Twelve single-receiver kinematic PPP runs on the global CODE products, loading off, GPS and Galileo, float
(`D:/GnssProcessorSupport/runs_oge/_rap_OGW_<day>_<site>`, engine m1208r31, 10 s each). The up error is read against
the GipsyX position of the day from hour 2 and averaged in 30-minute blocks, with one intercept per site and day. It is
fitted on the registry's height loading R and the grid's G, both as the engine applies them. The rule was fixed in the
forecast before the runs. Result: `WITNESS_FORECAST.md` and `out/witness_ppp.txt` in the study's folder.

| | kR | kG | b (0: registry right, 1: grid right) |
|---|---|---|---|
| five inland sites pooled (errors from the block scatter) | 0.98 +- 0.05 | 0.68 +- 0.03 | -0.18 +- 0.11 |
| the same, errors from the scatter of the five sites | 0.98 +- 0.08 | 0.69 +- 0.06 | -0.17 +- 0.18 |
| P381 / P392 / P386 / BURN / P739 | 0.82 / 1.22 / 0.98 / 1.10 / 0.79 | 0.58 / 0.85 / 0.68 / 0.77 / 0.55 | -0.61 / +0.32 / -0.34 / +0.18 / -0.42 |
| MCSO (84 km from the coast) | 1.05 +- 0.07 | 0.87 +- 0.06 | +0.27 +- 0.33 |

- **The registry is right inland.** b is within 1 sigma of 0 and 6.5 sigma from 1. No single site is closer to the
  grid: the largest b, at P392, is 2.6 sigma from 1.
- **The grid is better than nothing at every inland site, but leaves about half the loading.** The residual rms of the
  30-minute means is 12.0 to 14.2 mm with the grid against 14.5 to 19.6 with nothing. With the noise floor (11.9 mm)
  taken out: 6.2 mm left by the grid, 12.1 by nothing, about 0 by the registry. The grid's height signal is 1.40 times
  the registry's here.
- So where a registry record lies within about 100 km, a record borrowed from the three nearest is the better fallback
  in this region: 0.3 to 0.5 mm rms of height when each record is left out in turn (73 records, Oregon).

## 9. Three grid stations have a record under a sibling name; no grid station gets horizontal loading (2026-12-17)

Found in passing while measuring the coordinate errors that a station position prior must state
(`D:/GnssProcessorSupport/gates/station_position_2026-12-17/COORDINATE_ERRORS.md`, section 3; script
`qs_grid_horizontal.py`, output `out/grid_stations_horizontal.txt`). Read from the registry files and the source; nothing
run, no code changed.

- **Three records missed by the name.** The registry (`igs20_SIF.json`, `ncn20_SIF.json`) holds a record with ocean
  loading at the place of three of the seven network stations of section 1, under a sibling name: NYAL00NOR 162 m from
  NYA200NOR, WTZA00DEU 66 m from WTZS00DEU, GOPE00CZE 4 m from GOP600CZE. `Geometry::loadData` finds a record by the
  marker's four-character name (`find(station_name, &station_ecef)`; the position only confirms a name match), so these
  three take the grid. Ocean loading changes over tens of kilometres: a record 4 to 162 m away is the station's own.
- **No grid station gets horizontal loading.** The grid holds height only (`OceanTideSource::Grid`), so all seven run
  without horizontal ocean loading. The sum of the 11 constituent amplitudes of the nearest record bounds what is left
  out, east / north: WARK00NZL 18.1 / 21.2 mm (AUCK00NZL, 24 km), GAMB00PYF 7.6 / 14.7 (TAH100PYF, 1,642 km: a rough
  bound only), the other five 7.0 to 7.9 / 8.7 to 12.6 (the three sibling records, POTS00DEU at 124 km for LEIJ00DEU,
  PTBB00DEU at 276 km for FFMJ00DEU). At the stations with a record of their own the larger of the two sums has a
  median of 13.7 mm. The engine's horizontal loading at a registry station is within 0.4 to 1.5 mm of IERS HARDISP (card
  OTL section 2).
- **Why it matters now.** A tight prior on station positions (the station verdict's next step) must either follow this
  daily motion or state a horizontal sigma loose enough for it at these seven stations. Two remedies, neither built nor
  measured: a record within a short distance when the name does not match (the three siblings at once; AUCK00NZL at
  24 km for WARK00NZL is a judgement), and a horizontal source for the rest (the borrowed records of section 8 do not
  suit GAMB00PYF, 1,642 km from the nearest). The four user receivers without a record (section 1) were not searched.
