# HLA4: the stations with the most contradicted holds, and one station's misfit at its neighbour (continuation of card HLA3)

**STATUS**

- **id:** HLA4
- **topic:** network-vehicle
- **status:** open
- **summary:** Continuation of card [HLA3](HLA3-SIGN-RELEASE-LIMIT.md) at the 60 KB bar. On the 16 networks of
  `runs_rr17` (2026 days 143 to 147 and 153 to 155, 00:00 to 06:00, BOR1 out) the held-link audit names five stations
  with most of the contradicted holds: URUM, MAJU, LCK4, SGOC and COCO. What they share: local daytime, high
  elevations, the same satellites at the same hours every day. LCK4 has a repeating station-wide phase pattern by
  elevation of about 1.5 mm, and URUM's G05 follows it with the opposite sign. The higher-order ionosphere was tried
  and refuted. Registered 2026-12-18, before the runs: LCK4 taken out of four networks, and the same eight days from
  12:00 to 18:00. Results (section 7): the contradictions are the stations' own (four of the five keep theirs at
  night); LCK4's share at its neighbours is small and broad (a few percent at every station that sees G05), not a
  local mirror. The open instrument for a misfit the network accepts (section 8): the post-fit contradiction itself,
  the held-link audit, offline today.
- **dates in the text:** 2026-12-18 (the five stations; the three steps; the forecasts of two run sets)
- **knobs / posture:** none. The networks of `runs_rr17` (the GE9 lineage, two systems, BOR100POL out of the station
  list; engine m1217r36) as run; the new runs on m1218r42 (equal to m1217r36 on 44 runs).
- **code:** none. Desk scripts in `D:/GnssProcessorSupport/gates/station_verdict_r43/hla5/`.
- **run dirs:** `D:/GnssProcessorSupport/runs_rr17/` (read), `D:/GnssProcessorSupport/runs_hla_pm/` (the two new sets).
- **source:** the managing session's orders of 2026-12-18 (the five stations, one page; the three separating steps;
  the source taken out and what would make LCK4 usable).

**Outcome.** Open. The five stations hold 97 of the 187 contradicted holds of the 16 networks. They are in local
daytime during the window, their holds sit at high elevations, and they repeat on the same satellites each day.
LCK4's phase has a station-wide elevation pattern of about 1.5 mm, repeated on eight days, of the size of an antenna
calibration's own variation (its type and radome are in the ATX). URUM's G05 mirrors it. The higher-order ionosphere
is not modelled and is not the cause. Two run sets are registered, with forecasts. Their results (section 7): from
12:00 to 18:00 URUM, SGOC, MAJU and COCO keep most of their contradicted holds at night (55 to 48) while the
daylight stations do not rise, so the cause is the stations, not the time of day; LCK4 falls to 2. With LCK4 out of
the network URUM's G05 is no longer contradicted and the count within 3,000 km falls from 41 to 20, as forecast, but
LCK4's G05 misfit reaches every station that sees G05 at a few percent (slope +0.02 to +0.05, HKSL included): the
mirror read at the desk was URUM's own signature, and LCK4 only tips URUM's G05 over the audit's bar.

## 1. The five stations (2026-12-18 03:10, desk)

The page: `gates/station_verdict_r43/hla5/HLA5_FIVE_STATIONS.md`. On the audit of the 16 networks
(`gates/station_position_2026-12-17/out/rr17_contradicted_holds.csv`: 187 holds at 54 stations; the rule of card
HLA's report 0, a 30-minute trailing mean of the post-fit narrow-lane statistic past five null scales of its elevation
band for 20 epochs):

| station | holds GE9 / BA9 | receiver | antenna, radome |
| --- | --- | --- | --- |
| URUM00CHN | 25 / 9 | JAVAD TRE_3 | JAVRINGANT_G5T NONE |
| MAJU00MHL | 9 / 9 | SEPT POLARX5 | JAVRINGANT_DM NONE |
| LCK400IND | 12 / 5 | TRIMBLE ALLOY | JAVGRANT_G5TLBI NONE |
| SGOC00LKA | 12 / 4 | SEPT POLARX5 | JAVRINGANT_G5T NONE |
| COCO00AUS | 9 / 3 | SEPT POLARX5 | LEIAR25.R4 NONE |

- Not shared: the receiver maker, the loading record (all five take the SIF rows, as 45 of the 54 do), the held
  coordinate (the IGS mean of days 143 to 147), the station spacing (weak, Spearman +0.14 and -0.15).
- Shared:
  1. Local daytime during the window: the 20 stations in daytime at 03:00 UTC hold 148 of the 187, the 34 at night
     39 (Spearman +0.49, the strongest single rank).
  2. A Javad antenna without a radome, in daytime (four of the five). With these runs the antenna is not separated
     from the Asia-Pacific sector.
  3. High elevations: median 51 degrees at the first contradicted epoch, against 30 for the other stations.
  4. The same satellites at the same hours, with the same signs, day after day: LCK4 G05 10 times, URUM G13 7 and
     G05 6, MAJU G03 4, SGOC G24 4. LCK4's and URUM's G05 are contradicted together on days 143, 144, 146 and 147
     (GE9), with opposite signs.

## 2. LCK4's G05 against elevation, and the antenna calibration (2026-12-18 03:25, desk)

The page: `hla5/HLA5_STEPS.md`, section 1 (`hla5_lck4.py`). LCK4's `JAVGRANT_G5TLBI NONE` has its own type-and-radome
calibration in `igs20.atx`, so no fallback was used. Its ionosphere-free variation is 0.00 to -0.57 mm within 15
degrees of the zenith and +2.15 mm at 30 degrees. The post-fit ionosphere-free phase at LCK4 has the same shape on every GPS satellite, every
day: -1.4 to -1.6 mm at 40 to 50 degrees, +1 to +2.3 mm above 70. G05 follows it, about twice as large near the
zenith. The pattern is neither a height error nor a wet-delay error, and its size is that of the calibration's own
variation over the same angles. At URUM only G05 is off (-2.9 to -3.0 mm at 60 to 70 degrees every day).

## 3. The higher-order ionosphere: tried and refuted (2026-12-18 03:25, desk)

The candidate (the managing session's): the second-order ionosphere term, unmodelled, of opposite sign at LCK4 and
URUM for one satellite.

- **Not modelled in the reference posture, network or user.** The engine has the term
  (`atmosphere/HigherOrderIonosphere`, second and third order, a tilted dipole field, the electron content from an
  IONEX map; `model_corrections.enable_higher_order_ionosphere`, default off, off in every network of record). The
  self-contained network loads no ionosphere map, and the user's real-time engine skips the term.
- **Its size on the contradicted holds** (`hla5_i2.py`, `out_i2.txt`): the slant electron content from the network's own
  slant ionosphere (which carries the geometry-free code-bias lump), a centred dipole field at a 450 km pierce point,
  the engine's formula; the ionosphere-free part of the phase term (what a free slant ionosphere per line of sight
  does not absorb). The five's 97 holds: median 0.99 mm, largest 7.16 mm; its between-satellite part median 0.76,
  largest 4.74 mm. The other stations' 90 holds: 0.95, 8.74, 0.61, 6.13 mm. LCK4's G05 is the largest of the five:
  STEC 102 to 110 TECU, the term +4.3 to +5.3 mm, between-satellite +2.1 to +3.5 mm. A narrow-lane cycle is about
  10.7 cm.
- **It does not explain the residuals** (`hla5_i2fit.py`, `out_i2fit.txt`): over each station's GPS link-epochs of
  four days (about 24,000 each), the correlation of the post-fit residual with the term's between-satellite part is
  +0.02 at LCK4, -0.03 at URUM, +0.06 at MAJU and -0.06 at HKSL, and the term's pattern by elevation at LCK4 (-0.2 mm
  near 45 degrees, +0.25 above 80) is not the residual's (-1.5, +1.5). Nor does it separate the five from the others:
  the same size on both groups' holds.

The term is of the audit's millimetre scale and is still a candidate for a model term in its own right. It is not
the cause of these contradicted holds.

## 4. The source: LCK4 or URUM (2026-12-18 03:25 and 03:35, desk)

`HLA5_STEPS.md`, section 2 and addendum 2a (`hla5_corr.py`, `urum_cells.py`, `nl_cells.py`, `g05_mirror.py`).

1. LCK4's misfit is in every satellite there (the station's elevation pattern). URUM's G05 residual has two parts:
   a rising part (+0.5 to +0.9 mm of the audit's narrow-lane statistic at 25 to 40 degrees) that is G05's alone, and
   a high part (-0.5 to -1.1 mm at 55 to 65 degrees) that is more than half URUM's own: other satellites crossing
   the same sky cells show -0.25 to -0.80 mm.
2. Over LCK4's G05 pass, URUM's G05 residual mirrors LCK4's on all five days (slope -0.14 to -0.37), and KIT3's
   on days 146 and 147. The other 25 to 28 stations that see G05 then do not. So the coupling is local, not through
   G05's satellite clock as a whole; the traces do not name its path.
3. LCK4's G05 hold is contradicted without URUM's on 6 network-days, URUM's without LCK4's on 2, both on 4.
4. URUM's G05 trips the audit by a hair: a trailing mean of -0.615 to -0.660 mm against a bar of 0.593 to 0.626 mm
   on all four days.

The reading: LCK4's millimetre misfit makes contradicted holds at its neighbour, where it adds to the neighbour's
own site signature. The test is section 5.

## 5. Registered before the runs (2026-12-18 03:35)

**A. The source taken out.** The GE9 networks of days 143, 144, 146 and 147 (00:00 to 06:00) with LCK400IND taken
out of the station list, as BOR100POL was (`hla5/lck4x_make.py`; `runs_hla_pm/_rap_GE9x_n<day>_6`; engine m1218r42),
graded by the same audit (`hla5/pm_audit.py`). The roster removal and not the injector's outage: the pair then differs
only by LCK4, and nothing of LCK4 reaches the run. On these four networks: 76 contradicted holds; LCK4 8; within
3,000 km of LCK4 33 with it (KIT3 4, URUM 17 of which G05 4, SGOC 4, CUSV 0); beyond 5,000 km 33. Forecast:

- URUM's G05 contradicted on 0 or 1 of the four days (from 4).
- The leak's own signature (a removal of any station could flip a trip so close to the bar):
  - URUM's G05 residual changes over the pass by the mirror of LCK4's old residual (slope -0.1 to -0.4 on it);
  - URUM's other satellites change by under 0.05 mm in the same cells, and URUM's own site part stays;
  - the stations that did not mirror LCK4 (SGOC, COCO, CUSV, HKSL) change with a slope near 0.
- Within 3,000 km: from 33 to 18 to 25, a fall that exceeds LCK4's own 8 by 4 to 7.
- Beyond 5,000 km (the control): 33, within plus or minus 5; more than that, and the signature decides, not the
  count.
- Refuted if URUM's G05 stays contradicted with its G05-only rising part unchanged.

**B. The afternoon.** The same eight days from 12:00 to 18:00 (GE9, only the start moved: `hla5/pm_make.py`,
`runs_hla_pm/_rap_GE9pm_n<day>_6`), the same audit. At 15:00 UTC the five are at local night. The forecast written
before the runs is in `HLA5_STEPS.md` section 3: if the time of day is the cause, the five fall to the night rate and
the stations in daylight then rise; if the stations are the cause, the five keep the most.

## 6. What would make LCK4 usable instead of out (2026-12-18, desk, no build)

`HLA5_STEPS.md` section 5 (`lck4_pattern.py`, `out_lck4_pattern.txt`).

- The pattern repeats on days 153 to 155. In the band at 40 to 50 degrees, which holds the station's largest bias,
  the table learned on days 143 to 147 leaves under 0.07 mm on each of the three days. On days 153 and 154 every band
  from 10 to 80 degrees is within 0.25 mm; the zenith grew by 0.5 to 0.8 mm, and day 155 leaves up to 1.1 mm at 20
  to 40 degrees. Galileo shows the same shape at a half to two thirds of the size. The pattern has no azimuth part.
- It is a small part of LCK4's scatter: the learned table removes 3 % of the mean square on the three days it was not
  learned on (4 % by elevation and azimuth); at HKSL 0 %.
- LCK4's stated phase sigma is already two to three times its root mean square at every elevation (1.2 to 1.8 times
  HKSL's scatter), so a sigma honest about the scatter would be smaller. A larger sigma is a choice of weight. It
  shrinks what LCK4 passes to its neighbours but does not remove a repeating mean.
- What the residuals support: the station's own pattern learned by elevation from stacked residuals and applied as a
  correction (the form of an individual antenna calibration). Cautions: it corrects what the height, the wet delay
  and the clock left; the zenith part moved in a week (a sliding window); it needs a learning period with the
  station's holds released. A per-station sigma row in the stochastic table by identity is the simpler first step
  but does not end the contradicted holds by itself.

## 7. 2026-12-18 07:05: results of the two run sets

Runs `D:/GnssProcessorSupport/runs_hla_pm/` (12 networks, engine m1218r42, every exit 0, every epoch emitted), the
audit of card HLA (`pm_audit.py`, the rule of `qs_rr17_contradicted.py`); scripts and outputs in
`D:/GnssProcessorSupport/gates/station_verdict_r43/hla5/` (`pm_compare.py`, `lck4x_grade.py`, `urum_trip.py`, their
`out_*.txt`), the page for the managing session `HLA5_THREE_STEPS.md`. Each against the forecast of section 5.

**The afternoon, 12:00 to 18:00 (eight networks: GE9 with the start moved).** Contradicted holds, morning against
afternoon (from the third hour in parentheses): all 136 (119) and 126 (99); URUM, SGOC, MAJU and COCO 55 (52) and 48
(40) (URUM 25 to 20, SGOC 12 to 13, MAJU 9 to 9, COCO 9 to 6), at night there in the afternoon; LCK4 12 (12) and 2 (1);
the nine daylight stations named in the forecast 6 and 19, of which YKRO00CIV 14, the other eight 0 to 2 each. The
time-of-day forecast (the five at 0 to 2 each, the daylight stations at 2 to 5 each) is missed; the station forecast
(the five stay the stations with the most) is met for four of them. LCK4 is the exception: in the audit's statistic its
morning misfit is G05's pass at 35 to 50 degrees (section 4), a satellite-station cell that the afternoon sky likely
does not repeat (not read). The two large risers are one-day episodes at equatorial stations: YKRO00CIV 9 of 14 on
day 143 (14:47 to 17:50 local), SOLO00SLB 14 of 15 on day 145 (after local midnight), with 30-minute means of several
mm. Not read further.

**LCK4 taken out (days 143, 144, 146 and 147, 00:00 to 06:00, LCK400IND removed from the station list).** URUM's G05
contradicted on 0 of 4 days (4 with LCK4; forecast 0 or 1, met). Within 3,000 km of LCK4, LCK4 apart, 33 to 20
(forecast 18 to 25, met); with LCK4's own 8, 41 to 20. Beyond 5,000 km, the control, 33 to 35 (forecast 33 within 5,
met). The signature is missed twice. The forecast's sign was wrong: undoing a mirror of slope s gives a change of slope
-s, so the desk's -0.14 to -0.37 predicts +0.14 to +0.37. Decisively, the change of G05's statistic regressed epoch by
epoch on LCK4's old G05 statistic has a slope of +0.02 to +0.05 at URUM and +0.01 to +0.04 at KIT3, SGOC, COCO, CUSV
and HKSL (correlation +0.13 to +0.66), where the forecast put the others near 0; the other satellites change by under
0.006 mm. LCK4's G05 misfit reaches every station that sees G05 at a few percent. The local mirror of section 4 is
URUM's own G05 signature regressed on LCK4's over the same pass, not the share LCK4 passes on.

Why URUM's G05 stops counting (`urum_trip.py`, 05:00 to 06:00): without LCK4 it still passes 5 null scales on all four
days (largest 5.6 to 6.1; with LCK4 6.1 to 6.6), for 15 to 19 epochs in a row, under the audit's 20 (with LCK4 20 to
22). Removing LCK4 takes 0.04 to 0.11 mm (5 to 14 %) off URUM's worst 30-minute mean, and the band's null scale falls
by 0.001 to 0.003 mm. That tips a hold that sat on the bar; most of URUM's excursion is its own (section 4's sky cells).

**Reading.** The contradicted holds of the morning are mostly the stations' own: four of the five keep them at night,
and the daylight stations do not take their place. LCK4's are a satellite-station cell of the morning sky, and its
share at its neighbours is small and broad. These are the stations the verdict's fraction signal (rule K, ordered
2026-12-18) names on the field, so with it armed they would go out to their station-users, where a site or antenna
cause can be read.

## 8. 2026-12-18 08:36: the open instrument for an accepted misfit (no build)

A station whose misfit is its own and that the network accepts (URUM's G05 pass, section 4; LCK4's 1.5 mm pattern by
elevation, section 2) raises no signal the station verdict reads. Its holds stand, so the ring fix refuses few of its
rows for fraction and rule K does not name it: the desk of round 44 (`gates/station_verdict_r44/R44_PLAN.md`, section
4a) names neither LCK4 nor URUM on days 143, 144, 146 and 147. RAIM and the congruence screen do not name it either: a
misfit of a few millimetres in one satellite's phase moves no coordinate. What names it is the post-fit contradiction
itself: a held link whose 30-minute trailing mean of post-fit phase on the narrow-lane signature is past 5 null
scales of its elevation band for 20 epochs in a row, the rule of card HLA's audit (`gates/held_link_audit`, `hl_core` over `network_ring_fix.csv` and `network_pf_rows.csv`). That
audit runs after a run, on the keyed post-fit trace (`network.trace_postfit_rows`), so today it names such a station
only offline. It is recorded here as the open instrument for an accepted misfit; no build is ordered.
