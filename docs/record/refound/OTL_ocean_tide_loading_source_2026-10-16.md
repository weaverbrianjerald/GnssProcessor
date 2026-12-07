# OTL: ocean tide loading from the SIF registry, and the nodal corrections

**STATUS**

- **id:** OTL
- **topic:** network-vehicle
- **status:** closed
- **summary:** CLOSED 2026-10-31. ARMED 2026-10-28 at the author's decision (section 11, card BOF; landed as `2b9af4a`): the four keys are pinned in the field golden (three `otl_*` rows RECOMMEND_SCOPED); the sim golden leaves loading off (the fixture has none). BUILT 2026-10-16: `model_corrections.otl_from_sif` serves ocean tide loading from the SIF registry alone and `model_corrections.otl_nodal_corrections` adds the nodal factors and a UTC Greenwich argument. The gate against IERS HARDISP (NGS M-PAGES v1.2) found the SIF horizontal columns read reversed by `processing.enable_station_info` and closes the radial gap from 4.9 to 2.5 mm at the worst of three stations. CHECKED 2026-10-17 (section 8): knob off identical to a main `4318fe3` control; keys on, the held-out consumer WTZZ00DEU is 6.5 mm worse over hours 2 to 6 and the 16-site census median is -2.0 mm. DIAGNOSED 2026-10-17 (section 9): no sign or convention defect; the net translation of the diurnal field is absent from the consumer's data and `model_corrections.otl_remove_diurnal_translation` cuts the WTZZ00DEU cost to +2.0 mm. Over a whole tidal day (section 10) the census gains 1.0 mm (none worse) and WTZZ00DEU 0.8 mm. The four tail items are triaged in section 12.
- **source:** `docs/status/OPEN_ITEMS.md` queued build 2; `docs/cards/queues/CAF-COMMENT-AUDIT-FINDINGS.md` section 4 (no nodal corrections, GMST from GPS time); NGS M-PAGES v1.2 `Lib/IersHardisp`, `Lib/Station/OceanTideLoad.cpp`, `Lib/Station/StationInfoFile.cpp`, `Lib/OtlGrid/get_otl_grid.f`; IERS Conventions (2010) section 7.1.2
- **knobs / posture:** `model_corrections.otl_from_sif`, `model_corrections.otl_nodal_corrections` and `model_corrections.otl_remove_diurnal_translation` (ledger rows RECOMMEND_SCOPED, in regime where `enable_ocean_tide_loading` is on; loader default false); the field golden pins all three and `enable_ocean_tide_loading` true since 2026-10-28 (section 11); the sim golden keeps `enable_ocean_tide_loading` false (the fixture has no loading); the loader default of `enable_ocean_tide_loading` stays true
- **dates in the text:** 2026-10-16, 2026-10-17, 2026-10-28, 2026-10-31
- **hashes / run dirs:** branch `mpg/otl`; gate and probe output `D:/GnssProcessorSupport/gates/otl/` (`gate_result.txt`, `gate_result.json`, `residual_attribution.txt`, `station_handling.txt`); check output `D:/GnssProcessorSupport/gates/otl/chk/`, arms `D:/GnssProcessorSupport/runs_nom/_rap_otlchk_*` and `_rap_otlc_*`, control worktree `otl_ctl` at main `4318fe3`; harness `scripts/otl_compare/`; tool `gnss_otl_diag` (`src/tools/otl_diag.cpp`); branch `fix/otl-convention` (section 9): scripts and outputs `D:/GnssProcessorSupport/gates/otl2/` (`results/`), arms `_rap_otl2*`, `_rap_rc_*`, `_rap_cf_*`, exe `gnss_processor_otl2.exe`, `scripts/otl_compare/net_translation.py`, `tests/test_otl_translation.cpp`

**Outcome.** Question: can ocean tide loading be taken from the SIF registry alone, and does it help the field golden? Result: the SIF columns are the BLQ rows (the `enable_station_info` reading is reversed by up to 32 mm), the new reading agrees with HARDISP to 0.4 to 1.5 mm horizontal and 2.5 mm radial, and removing the diurnal net translation cuts the 6 h consumer cost from +6.5 to +2.0 mm. Verdict: over a whole tidal day the census gains 1.0 mm with none worse and WTZZ00DEU gains 0.8 mm; both gates pass. Standing: closed; armed on the field golden (section 11); four tail items, none blocking, are triaged in section 12.

## 1. What was built

All of it is default off and leaves the original evaluation untouched when off.

- `model_corrections.otl_from_sif` (`GnssConfigTypes.hpp`, loader in `GnssConfigLoad.cpp`). With
  `enable_ocean_tide_loading` on, the loader reads the SIF registry (`files.station_info_path(s)`, else
  `<data>/static/sif/*.json`) even when `processing.enable_station_info` is off. `Geometry::loadData`
  (`ModelGeometry.cpp`) then takes the 11 constituents of the station's SIF record, ahead of BLQ and EOT20.
  `enable_station_info` keeps its other effects (a-priori position, ocean pole tide) and is not armed by this
  key.
- `model_corrections.otl_nodal_corrections` (`OceanTideModel`, `GnssCorrections::setOceanTideNodalCorrections`).
  Each constituent is scaled by the nodal factor f and its argument advanced by the correction u at the
  epoch's lunar node longitude; the Greenwich sidereal angle comes from the UTC Julian date instead of GPS
  time (GPS is 18 s ahead, 0.15 degrees of semidiurnal argument). UT1 - UTC (below 0.9 s) is neglected, as in
  HARDISP, whose day fraction is UTC.
- `otlCoefficientsFromSif(station, SifOtlHorizontal)` is the one conversion from a SIF record to model
  coefficients. `BlqRows` copies the east and north columns into the west and south rows; `LegacyShifted` is
  the reading `enable_station_info` has always used (section 3). `ModelGeometry.cpp` picks `BlqRows` under
  `otl_from_sif` and `LegacyShifted` otherwise, so every run that arms `enable_station_info` alone stays
  byte-identical.
- `OceanTideModel::nodalFactor(constituent, node longitude)`: f exp(i u) = 1 + sum r_k exp(-i n_k Omega) over
  the node side lines of the constituent in the HARDISP development (`ADMINT.F` tables; 24 rows regenerated by
  `scripts/otl_compare/nodal_audit.py`). It reproduces the closed forms usually quoted (M2: f = 1 - 0.0373 cos
  Omega, u = -2.14 degrees sin Omega) to 0.0005 in f and 0.1 degree in u for M2, N2, K1, O1, Q1, Mf, and
  the audit prints the S2, P1 and Ssa side lines that the closed forms drop (up to 0.012 in f for P1 and 0.03 for Ssa).
- `gnss_otl_diag` (`src/tools/otl_diag.cpp`): SIF lookup with the production prefix guard, coefficient table,
  and an ENU displacement series from the production `OceanTideModel`; it is the C++ half of the gate.
- Unit gate `tests/test_otl_sif_source.cpp` (suite `OtlSifSourceTest`, 14 cases): loader defaults and the
  registry gating, both mappings, the nodal series against the closed forms, the off path against an
  independent re-implementation of the original model (1e-9 m), the Mf amplitude ratio and the S2 leap-second
  shift, and a regression of the KOKB00USA day against the HARDISP reference values.

## 2. The gate against HARDISP

**Reference.** `scripts/otl_compare/hardisp_port.py` ports HARDISP as NGS M-PAGES v1.2 ships it (`HARDISP.F`,
`ADMINT.F`, `TDFRPH.F`, `SHELLS.F`, `SPLINE.F`, `EVAL.F`, `ETUTC.F`, `TOYMD.F`, `JULDAT.F`, `LEAP.F`) because
the machine has no Fortran compiler. The 342-line tables are parsed from `ADMINT.F`, not retyped. The port
reproduces the two test cases printed in the `HARDISP.F` header (Onsala and Reykjavik, 24 hourly epochs) to
5e-7 m, half a unit of the printed sixth decimal (`--selftest`). It is fed the SIF columns exactly as
`StationInfoFile::parseOtlBlock` and `OceanTideLoad::computeOtlDisplacement` feed the Fortran routine: UP,
EAST, NORTH to the up, west and south rows, ENU = (-west, -south, up), epoch seconds truncated to whole
seconds. Arithmetic is double precision where HARDISP keeps single precision in a few routines, a 1e-9 m
effect.

**Harness.** `scripts/otl_compare/otl_gate.py` runs `gnss_otl_diag series` (production code) and the port over
2024-129 UTC at 120 s (721 epochs) for three stations: KOKB00USA (Pacific island, diurnal-dominated, 45 mm
radial peak), BRST00FRA (macro-tidal, 64 mm radial peak) and WTZZ00DEU (the held-out consumer, 13 mm). Output
`D:/GnssProcessorSupport/gates/otl/gate_result.txt`.

**Result.** Maximum (rms) difference to HARDISP in mm, over the day; East, North, Up:

| station | production variant | East | North | Up |
| --- | --- | --- | --- | --- |
| KOKB00USA | `enable_station_info` reading, nodal off (M-PAGES reading of the reference) | 8.69 (4.15) | 25.89 (13.45) | 4.92 (3.05) |
| KOKB00USA | `BlqRows`, nodal off | 0.44 (0.25) | 1.12 (0.66) | 4.92 (3.05) |
| KOKB00USA | `BlqRows`, nodal on | 0.27 (0.14) | 0.69 (0.39) | 2.47 (1.62) |
| BRST00FRA | `enable_station_info` reading, nodal off | 30.63 (17.55) | 31.96 (18.15) | 2.15 (1.15) |
| BRST00FRA | `BlqRows`, nodal off | 0.76 (0.42) | 1.47 (0.84) | 2.15 (1.15) |
| BRST00FRA | `BlqRows`, nodal on | 0.56 (0.33) | 0.87 (0.47) | 1.86 (0.94) |
| WTZZ00DEU | `enable_station_info` reading, nodal off | 11.50 (5.66) | 17.55 (10.49) | 0.82 (0.48) |
| WTZZ00DEU | `BlqRows`, nodal off | 0.42 (0.27) | 1.30 (0.85) | 0.82 (0.48) |
| WTZZ00DEU | `BlqRows`, nodal on | 0.31 (0.19) | 0.82 (0.47) | 0.46 (0.27) |

Reading: the horizontal convention is the whole of the horizontal gap (the `enable_station_info` reading
differs from the M-PAGES reading by up to twice the horizontal signal, and agrees with a HARDISP run fed the
same shifted columns to the same 0.4 to 1.5 mm as `BlqRows` does with the unshifted ones, so the
Doodson arguments, the phase bias table and the rotation are right). The radial gap with the nodal
corrections off is 4.9, 2.1 and 0.8 mm; with them on it is 2.5, 1.9 and 0.5 mm.

**What remains.** `scripts/otl_compare/residual_attribution.py` splits the HARDISP radial series of each
station into the 11 main lines, their node side lines and everything else (peak over the day, mm):

| station | main | node side lines | other long-period | other diurnal | other semidiurnal |
| --- | --- | --- | --- | --- | --- |
| KOKB00USA | 41.93 | 2.49 | 0.58 | 2.37 | 0.28 |
| BRST00FRA | 64.34 | 1.89 | 0.39 | 0.22 | 1.61 |
| WTZZ00DEU | 12.49 | 0.53 | 0.17 | 0.31 | 0.20 |

The node class equals the improvement the nodal key makes (KOKB 2.49 mm); the floor under the difference is
the "other" classes, the minor constituents HARDISP interpolates from the admittance of the 11 (2.4 mm
diurnal at KOKB, 1.6 mm semidiurnal at Brest). Carrying them would need the admittance interpolation of
HARDISP (342 lines, a spline per band and component, evaluated per station and epoch); not built, see
section 7.

## 3. The SIF horizontal convention

The SIF block is generated from BLQ files (its comment lines read "FES2014b", "Computed using CARGA at
SEGAL" and "RADI TANG"), whose rows are radial, west positive and south positive. The SIF names the columns
UP, EAST and NORTH. `processing.enable_station_info` has always converted them as true east and north
(`west = east`, phase + 180 degrees, same for south), which reverses the horizontal vector if the columns
hold the BLQ rows. The evidence, in order of strength:

1. **NGS reads them as BLQ rows.** `StationInfo::parseOtlBlock` puts UP, EAST, NORTH into columns 0, 1, 2 of
   the amplitude and phase arrays, and `OceanTideLoad::computeOtlDisplacement` hands those to `hardisp_` as
   its up, west and south rows and returns ENU = (-west, -south, up). M-PAGES' own grid reader
   (`Lib/OtlGrid/get_otl_grid.f`) derives the horizontals from radial gradients and labels them west and
   south. (M-PAGES' `OceanTideLoad::getJsonBlock` labels the three array columns north, east, up, the reverse
   of the SIF order; that writer feeds no processing path and is noted for NGS only.)
2. **The depression gradient.** Loading draws the crust toward the load, so a station's horizontal vector
   at the instant of maximum radial depression points toward increasing depression. The radial gradient is
   measured from neighbouring stations of the same SIF (plane fit within 60 km, at least 6 neighbours,
   `scripts/otl_compare/sif_horizontal_convention.py --gradient`). With the east and north columns read as
   BLQ rows the vector points up the gradient for 554 of 568 stations (98 %) for M2 within 60 km and 1254 of
   1318 (95 %) within 120 km; S2 189 of 189 and 337 of 343, N2 28 of 28 and 124 of 125, O1 328 of 343 (96 %)
   and 844 of 971 (87 %), K1 396 of 456 (87 %) and 937 of 1278 (73 %). The true-east-and-north reading is the
   complement. A coarser test (direction to the nearest point of the 110 m coastline, same script, default
   mode) gave 61 % for M2 within 100 km and is superseded: the coastline is too coarse for stations tens of
   kilometres from it.
3. **Onsala against the HARDISP.F header.** The header prints CSR4.0 BLQ rows for Onsala; the SIF holds
   FES2014b for ONSA00SWE (`scripts/otl_compare/sif_vs_blq_rows.py`). For the semidiurnal south row the
   phase differences are -9, 8 and -18 degrees (M2, S2, N2) under the BLQ-row reading against 171, -172 and
   162 under the shifted one; for the west row 47, 98 and 38 against -133, -82 and -142. Amplitude-weighted
   over the eight largest constituents, 44 against 136 degrees. Reykjavik is inconclusive (96 against 84
   degrees): the two ocean models disagree by up to 82 degrees on the radial row there.

**Consequence.** The `enable_station_info` conversion reverses the horizontal loading displacement. Left in
place, because changing it would move the output of every run that arms the subsystem (the one config that does
is `config/ppp_rtk_internal_AR.json`) and the standing rule is default-off and byte-identical; recorded in
`docs/status/OPEN_ITEMS.md`. The fix is `SifOtlHorizontal::BlqRows` at one call site in `Geometry::loadData`;
the unit suite pins both mappings.

## 4. Stations that the SIF does not serve

`scripts/otl_compare/station_handling.py` hands the RINEX MARKER NAME and APPROX POSITION of each station to
the production lookup (4-character prefix candidates are confirmed by position) and prints the record found.
Output `D:/GnssProcessorSupport/gates/otl/station_handling.txt`. 64 of the 75 stations (58 roster, the
WTZZ00DEU consumer, 16 census) resolve to a SIF record with an OTL block, and 11 do not.

- **Without a SIF OTL block (no record in the IGS20 or NCN20 SIF):** GAMB00PYF (the 4-character prefix
  candidate GAMB00USA is 7,688 km away and rejected), NYA200NOR, WARK00NZL, WTZS00DEU, GOP600CZE, LEIJ00DEU,
  FFMJ00DEU; census ANMG00MYS, UTQI00USA, ARHT00ATA, WUH200CHN.
- **STHL00GBR resolves:** the marker STHL matches STHL00SHN (the renamed monument) by prefix and position and
  carries a block, contrary to the premise of the item; so it is served with 19.6 mm M2 radial.
- **What the 11 get.** The chain after the SIF is BLQ (no file is configured on the goldens), then the EOT20
  grid (radial only; the goldens set no `data_download.nc_path`, so it is not read), then zero. They therefore
  carry no ocean tide loading under `otl_from_sif`, while the other 64 do. The EOT20 grid would give them
  these M2 radial amplitudes (mm): GAMB 19.2, NYA2 9.7, WARK 28.5, WTZS 4.7, GOP6 4.5, LEIJ 4.5, FFMJ 5.0,
  ANMG 11.9, UTQI 5.0, ARHT 1.9, WUH2 4.2. On stations that have both, EOT20 agrees with the SIF to a few mm
  at open-ocean sites and can differ by 10 mm near land (CEBR 24.4 against 15.2, HARB 26.0 against 15.6,
  MBAR 19.1 against 9.0), so it is offered as a second arm, not as the default.
- **The sim fixture has no OTL.** `runs/simnet60_quiet_col_24h` was generated without `corrections.ocean_tide`
  (its `corrections` block lists only phase wind-up, pole tide, relativity, satellite antenna, Shapiro, signal
  bias and solid Earth tide), and its markers (`S01000SIM`, ...) are not in any SIF. The sim golden is
  therefore unchanged by the keys, switched on or off.
- **Goldens.** Both goldens set `enable_ocean_tide_loading` false, so neither key does anything on them; the
  loader default of that switch is true, which is why the keys are inert-until-armed in every config that sets
  it false and active in the default PPP configs only through BLQ or EOT20.

## 5. The check (owed; written before any arm ran)

Separate stage, exe built from branch `mpg/otl`, copied to
`D:/GnssProcessorSupport/gates/exe/x64-Release/gnss_processor_otl.exe`, `RAPID_RUNS_ROOT=D:/GnssProcessorSupport/runs_nom`.
The arm is the field golden with only the three keys changed (the census replays take their consumer
knobs from the base run's `arm.json`, so the knob-on census carries the keys without further `--set`):

```
python scripts/rapid_arm.py make --base config/golden/golden_field_refound.json --tag otl_ctl_f --hours 6
python scripts/rapid_arm.py make --base config/golden/golden_field_refound.json --tag otl_on_f --hours 6 ^
    --set model_corrections.enable_ocean_tide_loading=true --set model_corrections.otl_from_sif=true ^
    --set model_corrections.otl_nodal_corrections=true
python scripts/rapid_arm.py run --tags otl_ctl_f otl_on_f --jobs 2 --exe <exe>
python scripts/clock_level/gcensus.py make otlc_ctl _rap_otl_ctl_f _rap_otl_ctl_f <exe>
python scripts/clock_level/gcensus.py make otlc_on  _rap_otl_on_f  _rap_otl_on_f  <exe>
python scripts/clock_level/gcensus.py grade otlc_ctl otlc_on
```

- **G0, off path.** The keys unset (the golden as it stands) against a control built at the branch base:
  field and sim golden 2 h arms byte-identical in products, `closed_loop_trace.csv` and
  `network_epoch_status.csv`. By construction (the original sum is evaluated with f = 1 and u = 0 exactly) and
  by the unit suite, the 10-epoch smoke below shows the same.
- **G1, field 6 h.** WTZZ00DEU by hour, hour 1 as ignition, hours 2 to 6 as the settled claim, against the
  same-exe control. The consumer's own loading is 13 mm radial peak, so a change of a few mm is expected and
  a worsening beyond 1 cm in the hour 2 to 6 mean fails.
- **G2, census.** The 16-site census against its own control: median paired change over hours 2 to 6 not
  positive, no site worse by more than 1 cm; the ocean sites (KOKB 13.8 mm, POHN 21.5 mm, ASCG 21.9 mm, STPM
  19.8 mm, CHTI 21.9 mm, HARB 15.6 mm M2 radial) expected to gain 0.5 to 1.5 cm at the p50. ANMG, UTQI, ARHT
  and WUH2 carry no loading in either arm (section 4); their change measures the producer's wire alone.
- **Second arm (EOT20 for the 11).** The same arm plus `data_download.nc_path` set to
  `C:/GnssProcessor/data/static/nc/EOT20_load.nc`; reported beside the first, not instead of it.
- The sim bed has no loading to recover (section 4), so no sim arm is run for G1 or G2.
- Never resume a knob-on arm from a snapshot written with the keys off (a loading change is a model change
  at every epoch); the arms are fresh.

## 6. Smoke

Release exe `gnss_processor_otl.exe` from branch `mpg/otl`, field golden, 10 epochs (`--hours 0.0834`, 11 epoch rows), 58
stations plus the WTZZ00DEU consumer, arms `_rap_otlsm_*` under `D:/GnssProcessorSupport/runs_nom`; every run
exit 0 in 150 to 170 s.

- **Keys off against a control exe.** The golden with the keys unset on this exe against the same golden on
  `gnss_processor_attitude_ref.exe` (a control another session built at main `4318fe3`; its provenance was not
  re-verified here): `products.txt` and 31 of the 34 CSVs byte-identical. The other three
  (`network_run_summary.csv`, `network_service_health.csv`, `network_datum_graph.csv`) differ only in
  wall-clock columns (elapsed milliseconds). This is a smoke, not G0: the 2 h field and sim arms against a
  control built at the branch base are the check stage's.
- **Master on, no source.** `enable_ocean_tide_loading` true with neither key set: byte-identical to the
  keys-off arm on `products.txt`, `closed_loop_trace.csv`, `network_epoch_status.csv` and
  `network_ionosphere.csv` (no BLQ file and no EOT20 path on the golden, so the displacement is zero).
- **Keys on.** The three keys set: `gnss_config.log` reads "Ocean tide loading options: otl_from_sif=on,
  otl_nodal_corrections=on" and "Station info: loaded 3237 stations from 2 SIF file(s)", and the products,
  consumer trace and epoch status differ from the keys-off arm (over the 11 ignition epochs the consumer's 3D
  error moves by 0.2 to 1.7 mm and its Up by up to 3.8 mm, which says only that the keys act). `main_log.log` carries 52 "Ocean tide
  loading source: SIF 3-component FES2014b, BLQ rows" lines: 51 roster stations plus the consumer, which is the
  64 of 75 of section 4 restricted to the roster and consumer (58 - 7 + 1).
- **Run-start table.** Under `otl_from_sif` the main log names the source of every station. On the final exe
  (`_rap_otlsm_on2`, same products as the first knob-on arm, md5 `7029552db2a5`) the 7 roster stations the SIF
  does not serve print "Ocean tide loading source: none, zero displacement" (GAMB, NYA200NOR, WARK00NZL,
  WTZS, GOP6, LEIJ00DEU, FFMJ00DEU), as section 4 predicts.

## 7. Open decisions

- Arming is the author's decision after the check. Nothing in the goldens or the manifest changes here.
- The `enable_station_info` conversion (section 3) is a defect left in place for byte-identity; one call site
  fixes it.
- The admittance-interpolated minor constituents (section 2) are the remaining 2 mm radial. The 342-line
  evaluation is a bounded build (tables from `ADMINT.F`, a spline per band and component per station, cached per
  epoch); it is worth building only if the check shows the radial residual matters at the consumer.
- The 11 stations without a SIF block (section 4) are served by nothing under `otl_from_sif`; the EOT20 arm
  shows whether a radial-only fallback helps or hurts them.

## 8. Check results, 2026-10-17

Separate stage from the build. Nothing in the source, the goldens or the manifest changed; nothing is armed.

**Executables.** Candidate: `gnss_processor_otl.exe` from `mpg/otl` at `565eb1c` (md5 `308ad036fc32`; the incremental
build of the clean worktree reported no work to do). Control: `gnss_processor_otl_ctl.exe` from a detached worktree
`otl_ctl` at main `4318fe3`, Release, built with `scripts/wt_build.ps1` (md5 `d7126aba788f`). Both under
`D:/GnssProcessorSupport/gates/exe/x64-Release/`. Arms under `D:/GnssProcessorSupport/runs_nom/_rap_otlchk_*` and
`_rap_otlc_*`; scripts and outputs under `D:/GnssProcessorSupport/gates/otl/chk/` (`gate_g0_field.txt`,
`gate_g0_sim.txt`, `gate_negctl_off_on.txt`, `grade_consumer.txt`, `census_grade.txt`, `census_grade_hybrid.txt`,
`census_table.txt`, `census_signal.txt`). All seven 6 h and 2 h producer runs and all 85 census replays exited 0.

### 8.1 G0, off path: identical

Field golden and sim golden (`network.start_offset_hours` 0.504167), 2 h arms, the golden as it stands (no key set),
control exe against candidate exe, `python scripts/nom_td_gate.py --whole` with `NOM_GATE_DROP_POSTURE=1`:

| bed | arm.json | products and 34 traces, row order | manifest, 12 records | stdout.txt | main_log (rotation set) | rt_engine.log | result |
| --- | --- | --- | --- | --- | --- | --- | --- |
| field | 928 / 928 lines | identical (products.txt 113,888 lines) | identical | 3,185 / 3,185 | 2,422 / 2,422 | 620 / 620 | IDENTICAL |
| sim | 946 / 946 lines | identical (products.txt 80,690 lines) | identical | 2,923 / 2,923 | 2,159 / 2,159 | 621 / 621 | IDENTICAL |

The products hash of the field arm (`0f9f2e42c5346186`) equals the one the seasonal-term control produced from the same
main commit. Negative control: the 6 h knob-off arm against the 6 h knob-on arm (below) with `--no-arm-check` reads
DIFFERENT (32 items, among them products, `closed_loop_trace.csv`, `network_epoch_status.csv`, `network_solution.csv`
and the config summary line `otl=off` against `otl=on`), so the gate sees the keys. There is no declared intent to
name: the off path moves nothing.

### 8.2 G1, field 6 h, held-out consumer WTZZ00DEU

Arms: `otlchk_off_f` (golden as it stands) and `otlchk_on_f` (the golden plus `enable_ocean_tide_loading`,
`otl_from_sif`, `otl_nodal_corrections` true), both on the candidate exe, fresh start. Run-start source table of the
knob-on arm: 52 stations served by the SIF (51 roster stations and the consumer), 7 "none, zero displacement" (GAMB,
NYA200NOR, WARK00NZL, WTZS, GOP6, LEIJ00DEU, FFMJ00DEU), as in section 4. All 720 epochs emitted in both arms.

Median 3D error by hour (mm; hours from 00:00, hour 1 is ignition) and the mean change of the signed error of the
consumer (arm minus control; East, North, Up), beside the mean of the loading displacement that the keys apply at
WTZZ00DEU in the same hour (production model, `gnss_otl_diag`, blq mapping with nodal factors):

| hour | p50 3D off | p50 3D on | change | mean change E / N / U | applied loading E / N / U |
| --- | --- | --- | --- | --- | --- |
| 1 | 58.1 | 58.1 | 0.0 | -1.9 / +3.9 / -0.3 | +2.2 / -4.2 / +0.6 |
| 2 | 11.3 | 14.0 | +2.7 | -1.6 / +6.3 / +4.1 | +1.3 / -6.4 / -3.8 |
| 3 | 18.3 | 26.8 | +8.5 | -0.6 / +8.0 / +7.3 | +0.4 / -8.0 / -6.8 |
| 4 | 10.3 | 18.3 | +8.0 | +0.1 / +8.7 / +8.2 | -0.2 / -8.8 / -7.9 |
| 5 | 15.5 | 22.7 | +7.2 | +0.4 / +8.6 / +7.2 | -0.4 / -8.7 / -6.9 |
| 6 | 10.5 | 16.6 | +6.1 | +0.1 / +7.7 / +4.6 | 0.0 / -7.8 / -4.3 |

Hours 2 to 6, mean of the hourly p50: 3D 13.2 mm off, 19.7 mm on (+6.5 mm); horizontal +6.4 mm; |Up| +2.3 mm. Every
settled hour is worse. The bar (a worsening beyond 1 cm in the hour 2 to 6 mean fails) is not crossed; the sign is
against the keys. The EOT20 arm gives the same consumer numbers to the millimetre (WTZZ00DEU is served by the SIF).

Reading. The change of the consumer's mean error equals minus the applied loading within 0.5 mm in every component and
hour, including its hour-to-hour variation, and the consumer-only replay of section 8.3 reproduces the full arm (the
wire alone moves WTZZ00DEU by less than 1 mm per hour). The keys therefore act on the consumer exactly as designed:
the loading is removed from its observations and its estimate shifts by the opposite of the displacement. The error
falls only where the estimate without loading was displaced along the loading. Here the north error of the
consumer with loading modelled is +15 to +19 mm in hours 3 to 6 (+7 to +11 mm without it), and the omitted
loading (-8 mm north, -6 mm up on average over hours 2 to 6) had partly cancelled it. This is a reading of the
numbers under the assumption that the reference coordinate is the unloaded position; the check does not measure that
cancellation. A window that spans whole tidal days would measure it, since the daily mean of the loading is near zero.

Postfit sigma0 of the network (a datum-invariant fit measure), mean over the day, off to on: phase 0.3080 to 0.3072,
code 0.2690 to 0.2689, all rows 0.2631 to 0.2628 (hours 2 to 6: phase 0.3281 to 0.3271). The direction is the expected
one for a better model; the size, 0.3 %, is small.

### 8.3 G2, the 16-site census

`gcensus.py make otlc_ctl _rap_otlchk_off_f _rap_otlchk_off_f <exe>` (control), the same with `otlc_on` /
`_rap_otlchk_on_f`, then `grade otlc_ctl otlc_on`. Two attribution keys split the census: `otlc_conly` (consumer
knobs of the knob-on arm replaying the knob-off wire) and `otlc_wonly` (knob-off consumer replaying the knob-on wire).
Median site p50 by hour (mm), hours 1 to 6: control 136 54 41 36 40 37; knob on 141 51 39 30 33 34; consumer only
142 50 39 30 33 33; wire only 135 54 40 35 40 37.

Paired change of each site's mean hourly p50 over hours 2 to 6 (mm; negative is better), with the mean loading
displacement at the site over the same hours (mm; East / North / Up):

| site | SIF block | mean loading E / N / U | full arm | consumer only | wire only | EOT20 arm |
| --- | --- | --- | --- | --- | --- | --- |
| CHTI | yes | -3.8 / -12.0 / -1.4 | -7.8 | -7.9 | +0.1 | -7.8 |
| SCRZ | yes | +5.7 / -6.5 / +10.1 | +7.5 | +7.6 | -0.1 | +7.5 |
| ANMG | no | none | 0.0 | 0.0 | 0.0 | +9.0 |
| QUIN | yes | +0.7 / -7.1 / -19.6 | -8.9 | -9.1 | 0.0 | -8.9 |
| HARB | yes | -0.4 / -5.2 / -5.9 | +2.4 | +3.6 | -1.3 | +2.3 |
| POHN | yes | +1.1 / -5.4 / -9.1 | -4.4 | -4.5 | +0.1 | -4.4 |
| DAV1 | yes | -2.9 / +2.9 / -7.2 | -6.3 | -2.8 | -3.3 | -6.2 |
| BADG | yes | -6.4 / -6.0 / +0.7 | +5.0 | +5.1 | 0.0 | +5.0 |
| STPM | yes | +5.3 / -4.5 / +2.6 | -4.0 | -3.8 | -0.1 | -4.0 |
| ASCG | yes | +6.7 / -7.1 / -4.2 | -4.4 | -4.5 | 0.0 | -4.4 |
| CEDU | yes | -9.4 / -9.9 / -7.5 | -5.2 | -5.6 | +0.5 | -5.2 |
| KOKB | yes | -0.4 / -7.2 / -35.2 | -17.6 | -17.6 | 0.0 | -17.6 |
| UTQI | no | none | 0.0 | 0.0 | 0.0 | -2.0 |
| ARHT | no | none | +8.7 | 0.0 | +8.7 | +5.2 |
| WUH2 | no | none | 0.0 | 0.0 | 0.0 | 0.0 |
| BAKE | yes | +4.0 / +0.3 / -2.8 | +0.9 | +1.1 | -0.2 | +0.9 |
| median | | | -2.0 | -1.4 | 0.0 | -3.0 |

Against the bars of section 5:

- **Median paired change not positive:** met, -2.0 mm (-1.4 mm consumer only; hour 1 paired median +1.8 mm, 4 sites
  worse at 1 cm, ignition not claimed).
- **No site worse by more than 1 cm:** met. The worst is ARHT00ATA at +8.7 mm; it is a wire effect at a site that
  carries no loading in either arm (consumer only 0.0) and whose own p50 is 0.13 to 0.37 m. Next are SCRZ +7.5, BADG
  +5.0, HARB +2.4 and BAKE +0.9 mm, all consumer effects.
- **Ocean sites gain 0.5 to 1.5 cm at the p50 (an expectation, not a fail bar):** the direction holds at five of six and
  fails at HARB (+2.4 mm). KOKB -17.6 mm exceeds the stated range and CHTI -7.8 mm is inside it; ASCG -4.4, POHN -4.4
  and STPM -4.0 mm are just under 0.5 cm.
- At the 12 sites with a SIF block, 8 are better and 3 worse (SCRZ, BADG, HARB) at 1 mm, BAKE unchanged within 1 mm;
  the three sites without a block and without a wire effect (ANMG, UTQI, WUH2) do not move.

Attribution. The consumer-only replay reproduces the full arm within 1.3 mm at every site except DAV1 and ARHT (where
the wire adds -3.5 and +8.7 mm), and the wire-only replay moves the census median by 0.0 mm with no site beyond 1.3 mm
other than DAV1 (-3.3) and ARHT (+8.7). The census result is the consumer's own loading; the loading in the network
products does not reach users at the millimetre level. The change is zero where no loading is applied and 1 to 18 mm where the mean displacement is 7 to 36 mm. The
direction of each change depends on the unloaded error of the site, the same limit as at WTZZ00DEU (section 8.2): one
5 h window of one day.

### 8.4 Second arm, EOT20 for the stations the SIF does not serve

`otlchk_eot_f`: the knob-on arm plus `data_download.nc_path` set to `C:/GnssProcessor/data/static/nc/EOT20_load.nc`.
The run-start table shows the 7 roster stations served by "EOT20 grid (radial only)" in place of none, the other 52
unchanged. The consumer WTZZ00DEU is identical to the first arm. In the census the arm differs from the first by 0.1 mm
or less at the twelve sites with a block and otherwise only at the four sites the SIF does not serve: ANMG +9.0 mm (worse; M2 radial 11.9 mm applied as radial only), UTQI -2.0 mm,
ARHT +5.2 mm (3.5 mm less than in the first arm), WUH2 0.0 mm; census median -3.0 mm. No site crosses
1 cm. The radial-only fallback is neutral to harmful for the one site where it matters (ANMG) and is not recommended
as a default on this evidence.

### 8.5 Standing

- **Verdict against the bars:** the off path is identical; G1 does not fail (+6.5 mm, bar 1 cm) but the sign is
  worse; G2 meets both fail bars, and the ocean-site expectation holds in direction at five of six sites and in size at two.
  The keys act as designed.
- **What the check cannot show:** whether the worse sign at WTZZ00DEU and at SCRZ, BADG, HARB is loading removing a
  cancellation (section 8.2) or an error in the loading coefficients at those sites. The HARDISP gate bounds the error of
  the evaluation (2.5 mm radial and 0.9 mm horizontal at three stations), which is far below the 6 to 8 mm shifts, but
  it takes the SIF coefficients as given; how well FES2014b describes the true loading at these sites is not tested
  here. A window of whole tidal days at the consumer would separate the two readings; it was not run.
- **Open for the author:** arming (nothing is armed, no ledger verdict beyond UNVALIDATED is set); a whole-day arm
  before any adoption claim; the 11 stations without a SIF block; the legacy `enable_station_info` mapping.

## 9. Diagnosis of the consumer cost, and the diurnal translation option, 2026-10-17

Separate stage (branch `fix/otl-convention`, from main `08c1343`). Question: is the loading that worsens the
held-out consumer WTZZ00DEU in section 8.2 a sign or convention defect, or a correct model with a real cost? Nothing is
armed; the goldens and the manifest are unchanged. Scripts and outputs: `D:/GnssProcessorSupport/gates/otl2/`
(`results/`), arms `D:/GnssProcessorSupport/runs_nom/_rap_otl2*`.

**Diagnosis.** The evaluation, the sign of every component and the reading of the SIF columns are right. What does not
suit this consumer is one component of the field: the net translation of the diurnal loading (a uniform ECEF
displacement of K1, O1, P1 and Q1). It is 5.7 of the 8.0 mm mean north loading at Wettzell over the settled window, and
it is absent from the consumer's data (north scale -0.11, 95 % interval -0.75 to +0.27), whereas the rest of the model is
present at scale 1.19 (+0.90 to +1.92). Removing it (new default-off key `model_corrections.otl_remove_diurnal_translation`)
cuts the WTZZ00DEU cost over hours 2 to 6 from +6.5 to +2.0 mm and leaves the census where it was.

### 9.1 Is the applied displacement right? Yes, against HARDISP, in all three components

The gate of section 2 re-run over hours 0 to 6 UTC of 2024-129 (721 epochs at 30 s; `gate06.py`): production
`gnss_otl_diag series` against the HARDISP port fed the SIF columns as M-PAGES feeds them (up, west and south rows,
ENU = (-west, -south, up)). Maximum difference in mm, east / north / up:

| station | HARDISP peak E / N / U | `otl_from_sif` + nodal | `otl_from_sif` | `enable_station_info` reading |
| --- | --- | --- | --- | --- |
| WTZZ00DEU | 2.5 / 9.3 / 8.2 | 0.30 / 0.40 / 0.21 | 0.42 / 1.06 / 0.30 | 5.1 / 17.5 / 0.30 |
| KOKB00USA | 3.7 / 9.0 / 45.1 | 0.17 / 0.37 / 1.91 | 0.26 / 0.38 / 3.67 | 7.1 / 18.2 / 3.67 |
| BRST00FRA | 7.9 / 15.9 / 62.1 | 0.49 / 0.19 / 1.86 | 0.76 / 0.87 / 2.15 | 16.3 / 31.3 / 2.15 |
| CHTI00NZL | 7.2 / 16.2 / 22.2 | 0.24 / 0.52 / 1.78 | 0.52 / 1.04 / 1.17 | 14.1 / 31.5 / 1.17 |

The remaining differences are the minor constituents that HARDISP interpolates (section 2). The port cannot say by itself
that the SIF columns are the BLQ rows; four further pieces of evidence do:

- **Data lineage.** `Scripts/stationInfo/convert_sif.py` of M-PAGES v1.2 maps the legacy binary record
  `oceanloading3D` (`amp_rad`, `amp_tew`, `amp_tns`, "same order as the BLQ format" in `siteinfo.hpp`) one to one onto
  UP, EAST, NORTH, and the legacy BLQ reader stores BLQ row 2 (west positive) as "East-West" and row 3 (south positive)
  as "North-South". `StationInfo::parseOtlBlock` and `OceanTideLoad::computeOtlDisplacement` hand the columns to HARDISP
  as its up, west and south rows.
- **Two coefficient sets agree.** The v1.1 SIF block of WTZR is Scherneck's FES2004 (OLCMC) and the v1.2 block is FES2014b
  through CARGA; the north column reads 3.69 and 4.28 mm for K1 and 2.44 and 2.80 mm for O1, and at Onsala 3.32 and
  3.99 mm for K1. The large diurnal horizontals are in both sets and are not a conversion artefact.
- **Why they exceed the HARDISP header example.** The v1.1 comment line reads "OLCMC", the centre-of-mass corrected
  set, and `siteinfo.hpp` gives the BLQ frame as the centre of the solid Earth plus oceans. The CSR4.0 rows printed in the
  `HARDISP.F` header appear to carry no such term: Onsala K1 south 0.29 mm against 3.99 mm in the SIF, P1 0.10 against
  1.25 mm, Q1 0.07 against 0.46 mm, a difference in the ratio of the equilibrium tide amplitudes.
- **The data (section 9.3):** the scale of the semidiurnal and local north component is +1.1, not -1.

### 9.2 Truth, producer and consumer

- **Truth.** `network.closed_loop.station.position_ecef` of WTZZ00DEU is the ITRF2020 coordinate of the SIF propagated
  linearly to the date: it differs from the SIF record (epoch 2020.0, velocity -15.94, 17.20, 10.06 mm/yr) by 0.0, 0.0 and
  0.1 mm in east, north and up, and the periodic terms of the record add at most 0.4 mm. ITRF coordinates carry no ocean
  loading, so a consumer that models the loading correctly converges to this point. The daily mean of the loading is near
  zero, the mean over a 5 h window is not (-8.0 mm north, -6.0 mm up at Wettzell over hours 2 to 6).
- **Same model on both sides.** The producer and the closed-loop consumer read the same `model_corrections`; the
  consumer is served by its own SIF record (`Ocean tide loading source: SIF 3-component FES2014b, BLQ rows (marker
  'WTZZ' -> WTZZ00DEU)`), the producer by 51 roster stations, and 7 roster stations print "none, zero displacement"
  (section 4).
- **No double count or cancellation through the wire.** The knob-on wire moves a knob-off consumer by less than 1 mm per
  hour at WTZZ00DEU and by a median 0.0 mm over the census (section 8.3). The consumer's response to its own model is
  exactly the opposite of the applied displacement: on minus off equals minus the loading to 0.01, 0.01 and 0.04 mm
  (east, north, up; mean absolute deviation over 13 sites, replays of 00 to 06 UT of DOY 131). The products do not depend
  on the producer's loading at the millimetre level, so the cost is the consumer's own.

### 9.3 Why WTZZ00DEU moves by minus the loading, and what the data say about the loading

The shift is the design: the consumer's position follows the model one for one, so whether it worsens depends on whether
the loading is in its data. One 5 h window of one day cannot tell (the unloaded error of the consumer is +7 mm north and
the loading is -8 mm), so the loading was regressed out of knob-off consumer replays on many windows.

Data. Knob-off consumer replays of 11 six-hour windows of wires of the earlier GPS-only golden (card MDR): 00 to 06 UT of
DOY 128, 129, 130, 131 and 132, and 06 to 12, 12 to 18 and 18 to 24 UT of DOY 129 and 130 (six wires produced here,
`_rap_otl2w_<doy>_<hh>`; the 18 to 24 UT window of DOY 131 is the geomagnetic storm, with errors up to 0.29 m, and is not
used); 13 sites with a SIF block; each window contributes the mean signed error over its hours 2 to 6, 143 site-windows.
Model: site fixed effects, the error regressed on the loading of the production model over the same window, split by part
(`win_an3.py`, Huber). The scale is 1 where the data contain the loading as modelled, 0 where they do not and -1 where the
horizontal vector is reversed. The window bootstrap resamples the 11 windows, since the translation varies mainly from
window to window.

| part of the model | E scale | N scale | U scale |
| --- | --- | --- | --- |
| everything except the diurnal translation | +1.06 (0.57) | +1.19 (0.23) | +1.39 (0.23) |
| window bootstrap 95 % | -0.65 to +3.29 | +0.90 to +1.92 | +0.89 to +1.82 |
| diurnal translation (area-weighted fit, 9.4) | +0.19 (0.52) | -0.11 (0.18) | +1.13 (0.65) |
| window bootstrap 95 % | -1.15 to +0.78 | -0.75 to +0.27 | +0.14 to +2.13 |

Reading.

- **No sign defect.** The semidiurnal north component enters at +1.08 (0.26) (`win_an2.py`) and the whole north component of
  the rest of the model at +1.19, so a reversed vector (-1) is excluded at about 9 sigma. The `enable_station_info` reading
  is exactly that reversal (section 3), so it is the wrong one. The vertical is present at +1.4 (0.23): at KOKB00USA and
  QUIN00USA the knob-off error of the field arms equals the loading (-28 and -16 mm against -35 and -20 mm), and at
  STPM00SPM and ASCG00SHN the within-window slope of the error on the loading is +1.14 and +1.35 with the spread of the
  error falling from 23.2 to 11.8 mm and from 32.9 to 20.6 mm.
- **The diurnal translation is not in the data, in the north component.** At the 12 sites the knob-off north error of the
  five 00 to 06 UT windows averages +1.2 (2.8) mm, while the model's mean north loading there is -5.5 mm and is southward at
  11 of the 12 (a coherent component, which is what a translation looks like in local coordinates).
- **East and up are not conclusive for the translation.** East has little variance. The up component of the vector is 0.5
  to 0.9 mm over these windows, and its scale (+1.13, interval +0.14 to +2.13) does not exclude 1.

The mechanism is not established by this stage. The SIF loading is relative to the centre of mass, and a consumer whose
orbit and clock products come from a network solution that absorbs a common translation of its stations would not see that
part. That fits the north result and the products named in the wire (COD0MGXFIN), but the loading settings of those products
were not verified; a web search made for this section did not find them. The area-weighted translation vector fitted to the
597 stations of `igs20_SIF.json` carries 45, 40 and 45 % of the east, north and up variance of K1, O1 and P1 against 6 % for
the semidiurnal species, which is the diurnal degree-1 signature (a species-2 tide has no degree-1 forcing); the semidiurnal
and long-period vectors were left in.

### 9.4 The option

`model_corrections.otl_remove_diurnal_translation` (default false, ledger row UNVALIDATED; needs `otl_from_sif` and
`enable_ocean_tide_loading`): after `otlCoefficientsFromSif`, `removeOtlDiurnalTranslation` (`OceanTideModel.cpp`)
subtracts the table vector of K1, O1, P1 and Q1 from each station's east, north and up phasors (added to the west and
south rows). The table is generated by `scripts/otl_compare/net_translation.py` (`--emit-cpp`; `--check` compares the
source with a fresh fit; 10 degree cell area weights; K1 5.87, O1 3.78, P1 1.83 and Q1 0.66 mm) and holds for the IGS20 SIF
registry only. The run-start line of each station reads "... BLQ rows, diurnal translation removed ...".
`gnss_otl_diag series` takes `--drop-translation`.

- **Gate.** Production with the option against the HARDISP port fed the same coefficients (numpy removal, same table):
  maximum difference 0.17 / 0.23 / 0.44 mm at WTZZ00DEU, 0.34 / 0.61 / 1.37 mm at KOKB00USA and 0.17 / 0.33 / 1.89 mm at
  CHTI00NZL (`gate_free.py`); the removal itself changes the series by up to 2.9 / 6.4 / 4.5 mm at WTZZ00DEU.
- **Wettzell window mean** (hours 1 to 6 UTC of 2024-129, nodal on), east / north / up: full loading +0.23 / -7.95 /
  -5.96 mm, translation removed -2.44 / -2.30 / -4.28 mm.
- **Unit suite** `OtlTranslationTest` (8 cases, `tests/test_otl_translation.cpp`): the key; the SIF columns as BLQ rows
  against HARDISP at twelve epochs of 2024-129 at Wettzell, east, north and up; the `enable_station_info` reading
  returning the north component with the opposite sign; the removal changes the four diurnal rows only, subtracts one
  uniform ECEF displacement at two stations in different places (1e-9 m), reproduces the numpy table values at Wettzell,
  leaves invalid input alone, and gives the window means above. Full suite on this branch: 3338 cases, 3308 passed, 30
  skipped (fixture-gated; the worktree holds no `data/`), none failed.

### 9.5 Grade, field golden 6 h

Arms `otl2_off_f` (golden as it stands) and `otl2_free_f` (golden plus `enable_ocean_tide_loading`, `otl_from_sif`,
`otl_nodal_corrections` and `otl_remove_diurnal_translation`), exe `gnss_processor_otl2.exe` from this branch (md5
`08055317de6c`; the later comment edit of `GnssConfigTypes.hpp` is not in the binary), `files.internal_data_root`
`C:/GnssProcessor/data`, fresh start, both exit 0 (2,040 and 2,017 s). The off arm reproduces the control of section 8
to every digit of the hourly table. Median 3D error of WTZZ00DEU by hour (mm; hour 1 is ignition) and the mean over hours 2
to 6 (`grade_consumer.py`):

| arm | h1 | h2 | h3 | h4 | h5 | h6 | mean h2 to 6 | horizontal | \|Up\| |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| off (same exe) | 58.1 | 11.3 | 18.3 | 10.3 | 15.5 | 10.5 | 13.2 | 10.7 | 5.0 |
| keys on (section 8 arm) | 58.1 | 14.0 | 26.8 | 18.3 | 22.7 | 16.6 | 19.7 | 17.1 | 7.3 |
| keys on, translation removed | 59.7 | 12.3 | 23.1 | 12.2 | 16.5 | 12.0 | 15.2 | 11.8 | 7.1 |

The mean signed change against the off arm is again minus the applied loading: north +2.0, +2.7, +2.7, +2.2 and +1.4 mm in
hours 2 to 6 (+6.3 to +8.7 mm without the removal). The cost falls from +6.5 to +2.0 mm (3D), from +6.4 to +1.1 mm
(horizontal) and stays +2.1 mm in up. It does not reach the off arm: what remains is the consumer's own baseline (north
+6.8 mm, up +0.1 mm in the off arm over hours 2 to 6) meeting a remaining loading of -2.3 mm north and -4.3 mm up.

**Census, 16 sites** (consumer replays of the final wires, `gcensus.py`, keys `cf_*`; paired change of each site's mean
hourly p50 over hours 2 to 6 in mm, negative is better). Median over the 16: keys on -2.0 (this exe; section 8.3 has the
same), translation removed -1.3. Per site, keys on then translation removed: CHTI -7.8, -7.7; SCRZ +7.5, +6.0; QUIN -8.9,
-7.4; HARB +2.4, +5.7; POHN -4.4, -5.1; DAV1 -6.3, -2.6; BADG +5.0, +3.2; STPM -4.0, -3.4; ASCG -4.4, -7.9; CEDU -5.2,
-9.1; KOKB -17.6, -18.9; BAKE +0.9, +0.5; ARHT +8.7, +5.1 (no SIF block, a wire effect); ANMG, UTQI and WUH2 0.0. At the 12
sites with a block the mean is -3.6 and -3.9 mm. Against the keys-on arm the removal helps at ASCG, CEDU, BADG, SCRZ and
KOKB (1.3 to 3.9 mm) and hurts at HARB (+3.3 mm), DAV1 (+3.7 mm), QUIN (+1.5 mm) and STPM (+0.6 mm). The option is neutral
at the census and removes most of the held-out consumer's cost.

### 9.6 Off path: identical

Control: `gnss_processor_otl2_ctl.exe`, Release, built with `scripts/wt_build.ps1` from a detached worktree at main
`08c1343` (md5 `b0c7b4a02946`); candidate: `gnss_processor_otl2.exe` of this branch. The golden as it stands (no key set), field
and sim, 2 h arms, `python scripts/nom_td_gate.py --whole` with `NOM_GATE_DROP_POSTURE=1`:

| bed | arm.json | products and traces | manifest | stdout.txt | main_log (rotation set) | rt_engine.log | exit | result |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| field | equal | every CSV, products.txt 113,902 lines | 12 records | 2,947 / 2,947 | 2,422 / 2,422 | 382 / 382 | 0 / 0 | IDENTICAL |
| sim | equal | every CSV, products.txt 80,780 lines | 12 records | 2,757 / 2,757 | 2,202 / 2,202 | 412 / 412 | 0 / 0 | IDENTICAL |

Negative control: the 6 h off arm against the 6 h translation-removed arm (`--no-arm-check`) reads DIFFERENT, so the gate sees
the key. The sim fixture has no loading (section 4); its arm shows only that the new code is not on the off path.

### 9.7 Standing

- **Verdict.** No sign or convention defect in the evaluation or in the reading of the SIF columns (sections 9.1 and 9.3).
  The cost at the held-out consumer is real for the full model on this wire and is mostly one component, the diurnal net
  translation; the option removes it, the consumer cost falls to +2.0 mm, the census is neutral.
- **Not established.** The mechanism (a product frame that absorbs a common translation) is an inference; the loading
  settings of COD0MGXFIN were not verified. The table is a fit to the IGS20 SIF registry (station weights are an
  estimate: unweighted, density and cell weights give K1 6.8, 5.6 and 5.9 mm). The evidence is the north component; east and
  up do not decide. The 11 windows come from wires of the earlier GPS-only golden, not from the GPS and Galileo golden of
  the 6 h arms. The semidiurnal translation (M2 4.0 mm in the fit) and the long-period ones were not removed, since the data
  do not separate them (scale +0.56, 0.52 in the north).
- **Open for the author.** Arming (nothing is armed, ledger verdicts stay UNVALIDATED); a whole-tidal-day arm on the
  current golden; the loading settings of the product series (a CE-frame set from the loading provider would replace the
  fitted table); the legacy `enable_station_info` mapping (OPEN_ITEMS; the north scale +1.19 excludes the reversed reading
  it uses); the 11 stations without a SIF block.

## 10. A whole tidal day on the current golden, 2026-10-28

Exe `build/x64-Release/gnss_processor_bof.exe` (the Release build of main `ef9f75d`, sha256[:16] 2d84a326fd00fd04), run root `D:/GnssProcessorSupport/runs_nom`, field golden DOY 129, 24 h from 00:00 (2880 epochs), one change per arm against `_rap_bof_ctl_f24`. Gates written before the runs: `D:/GnssProcessorSupport/runs_nom/bof_reports/preregistration.md`; grade `.../bof_reports/grade_24h_piv_otl_nta.md` (16-site census of 24 h consumer-only replays, `gcensus.py --hours 24`; worse = a site worse by more than 1 cm). Arm `_rap_bof_otl_f24`: `enable_ocean_tide_loading`, `otl_from_sif`, `otl_nodal_corrections`,
`otl_remove_diurnal_translation`, all true; the consumer and the census replays apply the loading.

| gate | result |
|---|---|
| O1 WTZZ00DEU, mean hourly p50 change, hours 2 to 24 (bar +1 mm) | -0.84 mm (control 15.9 mm); 4 to 9 mm better between 07:00 and 17:00, 5 to 6 mm worse between 20:00 and 24:00 (worst hour +6.1 mm, hour 23) |
| O2 census paired median, hours 2 to 24 (bar 0 mm, no site worse) | -0.98 mm; 1 better (POHN00FSM -11.4 mm), 0 worse (largest ARHT00ATA +2.6 mm) |
| census per site | DAV100ATA -8.3, STPM00SPM -6.5, ASCG00SHN -5.5, HARB00ZAF -4.8, KOKB00USA -4.5, CHTI00NZL -3.5, CEDU00AUS -1.9; QUIN00USA +1.2, SCRZ00BOL +1.1, BAKE00CAN +0.6 mm |
| hour 1 (ignition) | census +1.1 mm |

Both gates pass. The +2.0 mm of the 6 h arm (section 9.5) was a window effect: over a whole tidal day the held-out
consumer gains 0.8 mm, with a diurnal pattern in the hourly change. Seven roster stations (GAMB, NYA200NOR, WARK00NZL,
WTZS, GOP6, LEIJ00DEU, FFMJ00DEU) and four census sites (ANMG, ARHT, UTQI, WUH2) resolve no SIF block and run with
zero loading. On this evidence arming the four keys is supported; the decision is the author's. Unchanged and open:
the `enable_station_info` horizontal mapping (section 3), the stations without a block, the minor constituents.

## 11. Armed, 2026-10-28

Armed at the author's decision with card [BOF](BOF_built_off_follow_through_2026-10-28.md) (section 6, the gates and the baseline pair `runs/_rf0hv17_{field,sim}6`): ocean tide loading from the SIF registry (the four keys) is pinned in the field golden; the three `otl_*` ledger rows are RECOMMEND_SCOPED with regime ocean tide loading on. The sim golden leaves loading off (the sim fixture has none).

## 12. 2026-10-31: closed; the tail triaged

The arming, the whole-tidal-day arm on the current golden and the off-path identity that sections 7, 8.5 and 9.7 left open are done (sections 9.6, 10 and 11). Four items remain; none is a deferral of the armed keys. Each is triaged under standing invariant 3. Figures marked (24 h) are read from `D:/GnssProcessorSupport/runs_nom/bof_reports/grade_24h_piv_otl_nta.md` (arm `_rap_bof_otl_f24`, hours 2 to 24, census paired change in mm); statements about the tree were read on 2026-10-31.

| tail item | triage, with data | home |
| --- | --- | --- |
| The 11 stations without a SIF block (7 roster stations: GAMB00PYF, NYA200NOR, WARK00NZL, WTZS00DEU, GOP600CZE, LEIJ00DEU, FFMJ00DEU; 4 census sites: ANMG, ARHT, UTQI, WUH2) run at zero loading (section 4) | Field-inert at the census. The four census sites carry no loading in either arm and move by the producer's wire alone: ARHT00ATA +2.59, UTQI00USA +0.03, ANMG00MYS -0.03, WUH200CHN -0.06 mm (24 h); the largest worsening of the census is ARHT00ATA, 0.26 of the 10 mm bar. The seven roster stations feed the wire with zero loading; their M2 radial amplitudes by EOT20 run 4.5 to 28.5 mm (section 4) and are not separated at the wire. The card reopens if a census site that has a block, or a consumer near one of the seven, moves beyond the bar | register: new line |
| The EOT20 radial-only fallback for those stations is not adopted | Closed on the evidence of section 8.4: the second arm (EOT20 for the stations the SIF does not serve) is neutral to harmful where it matters (ANMG +9.0 mm worse, M2 radial 11.9 mm applied as radial only; census median -3.0 mm; no site beyond 1 cm), so it is not offered as a default. The goldens set no `data_download.nc_path`, so the chain after the SIF ends at zero | none (decided) |
| The minor constituents (HARDISP's admittance interpolation, 342 lines of tables, a spline per band and component) are not built | Field-inert by bound. The floor under the HARDISP agreement is the minor lines: peak 2.37 mm diurnal at KOKB00USA, 1.61 mm semidiurnal at BRST00FRA, 0.17 to 0.31 mm at WTZZ00DEU (section 2), with the radial gap at 2.47, 1.86 and 0.46 mm. Section 7 asked for the build only if the radial residual matters at the consumer; the 24 h census gain is 0.98 mm, no site is worse than 2.59 mm against a 10 mm bar, and the residual is not shown to matter. The card reopens if a macro-tidal consumer shows a radial excess after the four keys | register: new line |
| The legacy `enable_station_info` mapping reverses the horizontal vector (section 3); the fix is `SifOtlHorizontal::BlqRows` in place of `LegacyShifted` at one call site | Field-inert. The call site still reads `otl_from_sif ? BlqRows : LegacyShifted` (`src/core/model/ModelGeometry.cpp`, line 192). The only config that arms `processing.enable_station_info` with ocean tide loading on and without `otl_from_sif` is `config/ppp_rtk_internal_AR.json` (lines 39 and 150); neither golden carries the first key. Left byte-identical on purpose, to be taken with the first run that arms it | register: the existing line (unchanged) |

The register lines for the first and third items and the removal of the "Build 2" line (the "SIF ocean tide loading under `processing.enable_station_info`" line stays) are returned with the close.

## 13. 2026-12-07: section 8.4 was read with the grid's phases reversed

The EOT20 reader returned every phase with the opposite sign until 2026-11-13 (`4d4dd3a`). Section 8.4's reading of the grid as a fallback, and the second line of section 12's table that rests on it, were made with that reader and no longer count. The grid is taken up again in card [OTLG](../../cards/network-vehicle/OTLG-OCEAN-LOADING-GRID-FALLBACK.md).
