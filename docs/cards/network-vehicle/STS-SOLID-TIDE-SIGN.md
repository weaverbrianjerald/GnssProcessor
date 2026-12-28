# STS: the sign of one term of the solid Earth tide

**STATUS**

- **id:** STS
- **topic:** network-vehicle
- **status:** open
- **summary:** The solid Earth tide's second step, diurnal band, adds the out-of-phase part of the east component where
  the IERS routine subtracts it since its correction of 20 June 2007. At most 0.16 mm of east. It moves every run, so the
  new sign sits behind `model_corrections.solid_tide_iers_2007_sign`, default off, armed 2026-12-23 in the field reference files. A network, its users and a simulator
  fixture must share it; the simulator's fixtures were made with the old sign.
- **dates:** 2026-12-22 (finding, mend, unit cases; the other terms' sources), 2026-12-23 (armed), 2026-12-26 (the rerun read), 2026-12-27 (the simulator's switch, a candidate data set).
- **knobs / posture:** `model_corrections.solid_tide_iers_2007_sign` (ledger row ARMED since 2026-12-23), on in the 12 field reference files, off in the two simulator files.
- **code:** `st2Diurnal` and `GnssCorrections::setSolidEarthTideIers2007Sign` (`src/core/corrections/GnssCorrections.cpp`),
  set in `Geometry::loadData` (`src/core/model/ModelGeometry.cpp`); tests `tests/test_site_displacement.cpp` (suite
  SolidEarthTideTest); the reference script `scripts/solid_tide_reference.py`; branch
  `fix/baseline-wet-delay-and-tide-sign-2026-12-22`.
- **run dirs:** `D:/GnssProcessorSupport/runs_sts/` (the proof, forecast `D:/GnssProcessorSupport/gates/sts_proof_1222/FORECAST.md`);
  `D:/GnssProcessorSupport/gates/baseline_dzwd_1222/signsize.py` computes the size.
- **source:** finding F7 of `D:/GnssProcessorSupport/gates/latex_docs_1222/CODE_FINDINGS.md`; the managing session's order
  of 2026-12-22 09:42.

**Outcome.** Armed 2026-12-23 in the field reference files, not in the simulator's (section 4). Its proof on three networks and 102 receivers
is read: as forecast. With the sign on, the published test vector is met to 0.0002 mm in every
axis; with it off the east component misses by 0.062 mm. The comments that explained that misfit as rounding are put right
in the unit case and in the reference script, which carried the same sign and so could not show it. All three
published vectors are met; two of the other correction terms are left without a second source. The record's rerun on the armed files shows no harm. The simulator has
the switch since 2026-12-27, and a candidate data set made with it carries the new sign (last section).

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The finding

`STEP2DIU` of the IERS routine `dehanttideinel` sums the frequency-dependent corrections of the diurnal band. Its east
component was `in-phase x cos + out-of-phase x sin` until the correction "Modified 20 June 2007", which turned the plus
into a minus. The copy of the IERS source in M-PAGES (`Lib/IersDehant/STEP2DIU.F`, lines 196 to 200) keeps the old line as
a comment above the new one. The program's routine was ported from the C translation in POINT (`SolidEarth.cpp`, line 513),
which has the old line.

Misfit against the test vector in the routine's header (2009-04-13, 0 h; `scripts/solid_tide_reference.py`), in mm:

| | x | y | z |
|---|---|---|---|
| the sign before 2007 | 0.0138 | 0.0607 | 0.0002 |
| the sign of 2007 | 0.0001 | 0.0000 | 0.0002 |

## 2. Its size

Twice the sum of the column's magnitudes is 0.160 mm, reached at the pole during 2026. It goes with the sine of the latitude
and with the K1 and O1 beat of two weeks; largest value within a day, in mm (`gates/baseline_dzwd_1222/signsize.py`):

| 2026 day | latitude 30 | 45 | 60 | 90 |
|---|---|---|---|---|
| 145 | 0.017 | 0.024 | 0.029 | 0.034 |
| 153 | 0.059 | 0.083 | 0.102 | 0.117 |
| 316 | 0.054 | 0.077 | 0.094 | 0.108 |

## 3. Who must share it

The tide enters the modelled range at the receiver. A network with one sign and a user with the other differ by up to
0.16 mm at the user; within a network the term is common to neighbours and goes with latitude. The simulator adds the tide
to its observations through the program's own routine, and its fixtures were made with the old sign, so a run on them stays
with the key off. The simulator has no switch for the sign yet; one is needed before a fixture is made with it.

## 4. Armed 2026-12-23

`model_corrections.solid_tide_iers_2007_sign` is true in golden_field_refound and through it in the two-system day files golden_field_n143..n147_refound and in the GPS-only field files golden_field_gps_refound and golden_field_gps_n143..n147_refound (12 files), by the author's word of 2026-12-23, "Activate the new options, commit and merge to remote", relayed by the managing session at 12:20. The two simulator files keep it off, a documented exception: their fixture carries the old convention.

- **Verified by:** card STS and gates/sts_proof_1222: the published IERS test vector is met to 0.0002 mm; three networks as forecast, no held integer different, the built-in receiver within 0.3 mm; all 102 receivers within 0.5 mm, none lost a fix, none moved by over 5 minutes.
- A network, its users and a fixture must share the sign: a receiver with the old one on these products sees the difference, at most 0.16 mm of east.
- No saved state is refused: the key is in no fingerprint.
- **Still to do:** the record's rerun on the armed files; the simulator's switch and its fixture made anew.

## 2026-12-22, 15:50: all three test vectors, and the other terms against a second source

Asked by the managing session (from the card census): this is not the first sign of its kind, so which other correction terms come from the same source, and was each checked against a second one? No run and no build; tools in `D:/GnssProcessorSupport/gates/sts_proof_1222/`.

**The tide itself.** The header of the IERS routine holds three test vectors; the unit case and the reference script use the first. Misfit in mm over x, y, z (`three_vectors.py`):

| test vector | sign before 2007 | sign of 2007 |
|---|---|---|
| 2009-04-13, latitude 49 | +0.0139, -0.0607, 0.0000 | under 0.0001 |
| 2012-07-13, latitude 39 | -0.0386, -0.0089, 0.0000 | under 0.0001 |
| 2015-07-15, latitude 39 | -0.0237, -0.0055, 0.0000 | under 0.0001 |

The new sign holds at three epochs, and with it no other term of the routine is left with a misfit.

**The other terms.** The tide came from the program POINT, as did the second-order ionosphere, whose sign was wrong too (card I2S).

| term | first source | second source | state |
|---|---|---|---|
| second-order ionosphere | POINT | the wave equation, literature, two other programs (card I2S) | sign mended 2026-10-01 |
| third-order ionosphere | POINT | the same derivation (card I2S, section 2) | right |
| Niell mapping function | POINT | cssrlib, a port of RTKLIB (`scripts/nmf_reference.py`) | two errors mended in May 2026 |
| pole tide | POINT, RTKLIB's form | its own potential, derived today (`pole_tide_check.py`) | right, within 0.05 mm at six stations |
| ocean pole tide | M-PAGES; the reference script is a port of the same | the load itself, today: where the water rises the crust sinks (`ocean_pole_sign.py`) | height right at 12 of 12 points; **the horizontal parts rest on one source** |
| ocean tide loading | the registry, the EOT20 grid | HARDISP with its two test cases, and data (cards OTL, ARUB) | east and north columns mended 2026-10-16, the grid's phases 2026-11-13 |
| atmospheric tidal loading | an assumed file layout, as the code says | none | **not checked**; off everywhere, no file on disk |
| satellite clock relativity, Shapiro delay, Earth rotation during the flight | standard formulas | cssrlib, read today | right |
| phase wind-up | Wu and others, 1993 | derivation and a ladder on observed data (cards wind-up sign, wind-up field) | sign mended 2026-08-21 |
| satellite attitude, Sun and Moon | RTKLIB's form | the Astronomical Almanac, cssrlib, published eclipse laws (cards NTA, ECA) | the sign agrees with three references |
| satellite antenna, azimuth | its own reading of the format | M-PAGES, and eight observed mornings (session `orbit-design`) | wrong, found 2026-12-22, behind its own key |
| receiver antenna, azimuth | clockwise from north | M-PAGES and cssrlib, read today | the same |

**What the list says.**

- Six faults of a sign, an axis or a column since August. In four the program's own check shared the error: the simulator (wind-up, satellite antenna) and the reference scripts (second-order ionosphere, this tide). A reference that is a port of the same source is no second source.
- M-PAGES is no safe second source for the pole tide: its east and north parts have the two wobble factors exchanged (`Lib/Station/PoleTide.cpp`, lines 282 and 283), up to 2.3 mm. The program does not have that error.
- Two terms are not to be armed in a reference file before a second source is read: the horizontal part of the ocean pole tide (on in `config/ppp_rtk_internal_AR.json` alone) and atmospheric tidal loading.

## 2026-12-26: the record's rerun on the armed files (rerun E)

`D:/GnssProcessorSupport/runs_rE` (GE14, BA14; reference files a3a25e4, engine m1223r50h), against reruns D and C; forecast and readings in `gates/rerun_E_1223/`. Both keys of 2026-12-23 are armed there, this one and the satellite antennas' azimuth.
With GPS alone only the tide's sign acts: 0 of 1,544,063 held link-epochs with another integer, the built-in receiver within 0.3 mm in every hour, 296 receiver starts from -0.3 to +0.6 mm, no fix lost. The two simulator networks and their 244 receivers are equal to the byte. **No harm; the to-do of section 4 is done but for the simulator's own switch.**

## 2026-12-27: the simulator's switch, and a data set made with it

The recipe takes `corrections.solid_tide_iers_2007_sign` (default false, the sign of the fixtures made before; refused without `corrections.solid_earth_tide`). Unit case in `tests/sim/test_sim_selfconsistency.cpp`, self-test 100 of 100. The candidate set carries this sign and the antennas' azimuth of card SPA; its runs and what they say about replacing the present set stand in card SPA, section 8.

**The new sign is in the raw files.** With GPS nothing else differs between the two sets. The difference of their GPS phases was fitted, hour by hour at five stations, for a shift of the station (`gates/orbit_design_1221/simset/tide_in_raw.py`) and compared with the two signs of the IERS formula (`gates/baseline_dzwd_1222/signsize.py`):

| 120 station hours, latitudes -69 to +69 | mm |
|---|---|
| expected east, rms and largest | 0.057, 0.121 |
| fitted less expected east, rms and largest | 0.007, 0.021 |
| fitted north and up, expected zero, rms | 0.006, 0.006 |

The slope of the fitted on the expected east is 1.00. In a network's counts and at its users the sign alone is not seen, as forecast: with GPS alone the candidate holds 216,005 link-epochs with the key and 215,995 without, none wrong.

**Next step:** the managing session's word on a new simulator set (card SPA, section 8).
