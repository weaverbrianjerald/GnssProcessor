# STS: the sign of one term of the solid Earth tide

**STATUS**

- **id:** STS
- **topic:** network-vehicle
- **status:** open
- **summary:** The solid Earth tide's second step, diurnal band, adds the out-of-phase part of the east component where
  the IERS routine subtracts it since its correction of 20 June 2007. At most 0.16 mm of east. It moves every run, so the
  new sign sits behind `model_corrections.solid_tide_iers_2007_sign`, default off. A network, its users and a simulator
  fixture must share it; the simulator's fixtures were made with the old sign.
- **dates:** 2026-12-22 (finding, mend, unit cases).
- **knobs / posture:** `model_corrections.solid_tide_iers_2007_sign` (ledger row UNVALIDATED), off in every reference file.
- **code:** `st2Diurnal` and `GnssCorrections::setSolidEarthTideIers2007Sign` (`src/core/corrections/GnssCorrections.cpp`),
  set in `Geometry::loadData` (`src/core/model/ModelGeometry.cpp`); tests `tests/test_site_displacement.cpp` (suite
  SolidEarthTideTest); the reference script `scripts/solid_tide_reference.py`; branch
  `fix/baseline-wet-delay-and-tide-sign-2026-12-22`.
- **run dirs:** `D:/GnssProcessorSupport/runs_sts/` (the proof, forecast `D:/GnssProcessorSupport/gates/sts_proof_1222/FORECAST.md`);
  `D:/GnssProcessorSupport/gates/baseline_dzwd_1222/signsize.py` computes the size.
- **source:** finding F7 of `D:/GnssProcessorSupport/gates/latex_docs_1222/CODE_FINDINGS.md`; the managing session's order
  of 2026-12-22 09:42.

**Outcome.** Built, default off; nothing armed. Its proof on three networks and 102 receivers is forecast and not read yet; on it
the key is armed in the field reference files, not in the simulator's. With the sign on, the published test vector is met to 0.0002 mm in every
axis; with it off the east component misses by 0.062 mm. The comments that explained that misfit as rounding are put right
in the unit case and in the reference script, which carried the same sign and so could not show it.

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
