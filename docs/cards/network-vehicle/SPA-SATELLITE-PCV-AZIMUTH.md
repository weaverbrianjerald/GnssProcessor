# SPA: the azimuth at which a satellite's phase-center table is read

**STATUS**

- **id:** SPA
- **topic:** network-vehicle
- **status:** open
- **summary:** Registered 2026-12-22. The ANTEX format counts a satellite antenna's azimuth from the body Y axis toward X. The engine counted it from X toward Y, the mirror image, in the network, at every user and in the simulator. Galileo's first satellites feel it (E11, E12, E19: up to 9.3 mm on E5a), GPS not at all. Eight finished networks follow the format's reading at 24 sigma. The mend is `model_corrections.satellite_pcv_azimuth_from_y`, default off, armed 2026-12-23 in the 12 field reference files (section 5).
- **dates in the text:** 2026-12-22
- **knobs / posture:** `model_corrections.satellite_pcv_azimuth_from_y` (default false; ARMED since 2026-12-23 in the 12 field reference files, and set in the four starting files since 2026-12-27, section 9) and the simulator recipe's `corrections.sat_pcv_azimuth_from_y` (default false).
- **code:** `Antenna::satellitePcvAzimuth` and its one use in `Antenna::getAntennaCorrection`, the snapshot fingerprint's row, `sim/EphemerisProvider`; the products' word in `products/NetworkProductIO` (`satellitePcvAzimuthFromY`, `checkContract`). Unit file `tests/test_satellite_pcv_azimuth.cpp`.
- **run dirs:** `D:/GnssProcessorSupport/runs_rA` (read), `D:/GnssProcessorSupport/runs_pcv` (the runs with the mend).
- **source:** finding F4 of `gates/latex_docs_1222/CODE_FINDINGS.md` and the managing session's order of 2026-12-22; desk scripts `pcv_*.py`, `FORECAST_satellite_azimuth.md` and report `orbit-design_12.md`.

**Outcome.** Open. The code and the format disagree, the observations side with the format, and the key is armed in the field reference files since 2026-12-23 (section 5). The three satellites hold integers on 83.6 % of their link-epochs against 89.3 % for the other Galileo satellites, and most of the Galileo holds the post-fit phase contradicts sit on them. The simulator's fixture was made with the mirrored reading and cancels it, so the simulator files keep the key off until a fixture is made anew. A candidate fixture with the format's reading exists since 2026-12-27, and on it the key does what it should (section 8). It has not taken the present one's place.

## 1. The fault

- **The format** (ANTEX 1.4, section 3): for a satellite antenna the azimuth counts clockwise from the Y axis toward the X axis, looking along the negative Z axis. That is `atan2(x, y)`: 0 along +Y, 90 degrees along +X.
- **The code** (`model/Antenna.cpp`): `atan2(y, x)` on the same axes (Z toward the Earth, X on the Sun's side, Y completing the set, `model/SatAttitude.cpp`). Its angle is 90 degrees less the format's: the table is read in mirror image. M-PAGES reads `atan2(x, y)` on the same axes (`Lib/Ephemeris/SatCoords.cpp`).
- **One function serves all:** the network producer, the user in post-processing and in real time, the baseline and the simulator. The receiver side is right.
- **Which tables:** in `igs20.atx` those of all 33 Galileo and 5 of the 6 QZSS satellites have azimuth sectors that matter. GPS, GLONASS, BeiDou and NavIC tables have none.

| Galileo, nadir 0 to 13 degrees | E1 | E5a | ionosphere-free |
|---|---|---|---|
| E11, E12, E19, E20 (the first generation) | 1.0 to 1.3 mm rms, 4.8 at most | 2.8 to 3.0, 9.3 at most | 5.7 to 6.4, 22 at most |
| the other 29 | 0.1 to 0.4, 1.4 at most | 0.0 to 0.6, 1.4 at most | 0.1 to 1.0, 3.6 at most |

## 2. What the observations say (finished networks, no new run)

The engine's reading is in the computed range. If another reading is the true one, the residual holds a share of the difference.

- **Eight reference mornings** (`runs_rA/_rap_GE10`, days 143 to 147 and 153 to 155 of 2026), 18,822 link-epochs of E11, E12 and E19: the post-fit ionosphere-free phase holds 16.1 +- 0.7 % of the format's reading less the engine's (24 sigma), 11 to 19 % on every single day.
- **All of it is there.** A sixth is left in the residual because each link's phase-noise state (4 mm, 171 s) follows the rest. With that state added back (day 143, a run that writes it) the share is 113 +- 9 %, or 83 +- 13 % without freeing a constant per link. The misfit of the three satellites falls from 5.8 to 5.0 mm with the pattern taken out; the other Galileo satellites stand at 5.3.
- **The control:** the simulator bed was made and is read with the mirrored azimuth. Its share is -3.0 +- 2.0 %: none.
- **Which reading.** Of the eight ways to lay an azimuth on the body (two directions, four starting points) two explain the residual equally well: the format's, and its mirror image about the X axis, 180 degrees less it. The first generation's table is symmetric about that axis to 0.3 to 0.8 mm, so the phase cannot tell them apart. The format's words can. The engine's reading and the other five fail.
- **The other 29 Galileo satellites:** 3.6 +- 2.7 % where 16 would be the full pattern. The azimuth part of their tables (0.3 mm) is not seen in the phase under either reading. The mend should neither help nor harm there.

## 3. The key

`model_corrections.satellite_pcv_azimuth_from_y`, default false, identical output with it off.

- **Who must agree.** A network, every user of its products and the simulator's fixture must be on one setting. Ambiguities, satellite phase biases and the phase-noise state absorb most of a mismatch. Stored network products made before the key need false at the user.
- **The products say it.** With the key on, a network writes `satpcvaz=y` on its contract line (the S line, beside the wind-up mode) and names it in the file's legend. With the key off not a byte of a product changes. A user, in replay or live, compares the word with its own setting. On a mismatch, whichever side has the key, it warns as for the other shared conventions ("S-basis contract MISMATCH") and goes on.
- **The simulator.** The fixture of the reference file (`simnet60_quiet_col_24h`) carries the mirrored reading, with E11, E12 and E19 in it. The simulator files keep the key off until a fixture is made anew with the recipe's `corrections.sat_pcv_azimuth_from_y`.
- **A state snapshot** is not resumed across the key: its fingerprint takes the key when it is on.
- **Unit cases:** E11's own E5a table read at +X, +Y, -X and -Y of the body under both settings, the direction where both agree, a table without azimuth sectors, the default, the fingerprint; the products' word written and read, a file without the key equal byte for byte, and the user's warning in both directions.

## 4. What is owed

1. The record's two-system mornings with and without the mend, networks and receivers on one setting. The forecast is frozen before the runs (`FORECAST_satellite_azimuth.md`). The runs do not wait for a build: an antenna file whose satellite tables are laid out in mirror image gives today's engine the format's reading, exactly.
2. When an engine with the key exists: one network with the key against the same network on that file, products equal but for the word on the contract line and in the legend.
3. The simulator's fixture made anew, if the key is armed.

## 5. Armed 2026-12-23

`model_corrections.satellite_pcv_azimuth_from_y` is true in golden_field_refound and through it in the two-system day files golden_field_n143..n147_refound and in the GPS-only field files golden_field_gps_refound and golden_field_gps_n143..n147_refound (12 files), by the author's word of 2026-12-23, "Activate the new options, commit and merge to remote", relayed by the managing session at 12:20. The two simulator files keep it off, a documented exception: their fixture carries the old convention.

- **Verified by:** card SPA and orbit-design's runs on int's files (gates/orbit_design_1221/out/pk_read.txt and pk_contra_signoff.txt, read by the managing session): 580 cases, every exit code 0; with GPS alone not one number changes in eight networks and 272 receivers; of 256 paired starts with two systems none is worse by over 1 cm; with the sign test off the contradicted holds on E11, E12 and E19 fall from 26 to 6.
- The built-in receiver's site WTZZ, listed apart: one of its 16 starts (short, day 145) is worse by 1.5 cm.
- With the sign test off and each run's own bar, the contradicted holds of the other Galileo satellites go from 65 to 77 and those of GPS from 112 to 123; on one common bar they are 65 and 65, 112 and 111.
- A network, its users and a fixture must share the reading. A network's products say satpcvaz=y and a user on the other reading is warned; stored products made before need false at the user.
- A saved state is not resumed across the key: the fingerprint of the field reference files changes with it.
- **Still to do:** its owner's second reading; the record's rerun on the armed files; the simulator's fixture made anew.

## 6. The record's rerun on the armed files (2026-12-26, session `verdict-up`)

Rerun E (`D:/GnssProcessorSupport/runs_rE`, GE14 and BA14, reference files a3a25e4, engine m1223r50h) against reruns D and C; forecast and readings `gates/rerun_E_1223/`, the author's page `RERUN_FOR_THE_AUTHOR.md` there. The solid tide's sign (card STS) is armed in the same files and is too small to see.

- **No harm.** Eight networks with two systems: no held integer different, the same station out, held link-epochs 3,115,225 to 3,116,368. On E11, E12 and E19 the held share rises from 77.7 to 79.9 %. 296 receiver starts: median change -0.10 mm, from -9.5 to +7.5; nine moved by over 5 mm, six better and three worse; no fix lost.
- **The change is this key's alone.** Over 256 starts it equals the change of the runs made with the azimuth alone (`runs_pcv` against `runs_rA`) to 0.05 mm rms.
- **One line of the forecast missed, no loss:** day 155 counts 0.14 % fewer held link-epochs (0.1 % allowed), because two links became tree links at 02:56, which keep their integer and are not counted as held.

## 7. The proof runs, read by the owner (2026-12-22 to 12-27)

**On the mirrored antenna file, engine of the record** (`runs_pcv`, forecast `gates/orbit_design_1221/FORECAST_satellite_azimuth.md`), eight mornings, without and with the mend:

| Reading | Without | With | Forecast |
|---|---|---|---|
| Contradicted holds on E11, E12, E19, one bar | 20 | 3 | 7 (4 to 13) |
| The pattern left in their phase | +16.1 % | +2.7 +- 0.6 % | -3 to +3 |
| Held share of the three | 83.6 % | 85.9 % | 84.5 to 89.5 |
| Fraction at their decisions, rms | 0.109 cycle | 0.078 | 0.080 to 0.105 |
| Releases by the sign test on the three | 27 | 10 | 5 to 17 |
| Held share, GPS and the other Galileo | 87.23, 89.30 % | 87.10, 89.26 | within 0.15, 0.4 |
| Integers that differ, free of frames | | 0 of 3,034,421 | at most 0.3 % on GPS |

Two counts left their forecast: contradicted holds at the common bar also fell on GPS (66 to 45) and on the other Galileo satellites (45 to 33), and the sign test released 123 GPS holds where at most 120 were expected.

**On int's files, with the key** (`runs_pk`, forecast `FORECAST_azimuth_int.md`): seven of eight networks give the mirrored file's data lines, day 147 differs by at most 5e-6 m, as int's own row did. The two counts are explained: with the sign test off GPS stands at 112 and 111 contradicted holds, the other Galileo satellites at 65 and 65, the three at 26 and 6. With the mend the scale of all links falls, and the network's own sign test opens holds before they reach the older bar.

**Not understood, and small:** the other Galileo satellites' own azimuth pattern (0.34 mm) stands at +3.6 +- 2.7 % without the mend and -12.2 +- 2.7 % with it. On them the data lean to the mirrored reading, at 0.04 mm.

The eight mornings are one sample of days.

## 8. A simulator data set with the format's reading (2026-12-27)

**The simulator files can take this key and the solid tide's (card STS) on a new data set.** The candidate is `D:/GnssProcessorSupport/sim_sets/simnet60_quiet_col_conv_24h`: the reference recipe with `corrections.sat_pcv_azimuth_from_y` and `corrections.solid_tide_iers_2007_sign` and nothing else changed (`config/sim/simnet60_quiet_col_conv_24h.json`, 61 stations). The present set is untouched and stays the reference. Forecast frozen before the simulator was built: `gates/orbit_design_1221/simset/FORECAST_sim_candidate.md`.

**The raw data**, candidate less present set, five stations from 00:30 on: E11, E12 and E19 differ by up to 8.2 mm on L5Q (rms 3.8) and 3.2 mm on L1C (1.3), the other Galileo satellites by up to 1.1 mm, GPS by at most one last digit of the file. True integers, slips, wind-up and clocks are the same rows.

**Six hours from 00:31**, engine m1223r50h, the simulator rows of record (`runs_rE`) against the candidate with both keys on ("new pair") and with both off ("crossed", one side wrong); runs in `D:/GnssProcessorSupport/runs_simconv`:

| Reading | Record | New pair | Crossed | Forecast, new pair and crossed |
|---|---|---|---|---|
| Two systems: held link-epochs, right | 406,710 | 406,671 | 405,480 | within 0.2 %; 0.2 to 1.5 % fewer |
| of them wrong | 0 | 0 | 0 | 0; 0 to 200 |
| Built-in user, median of hour 1 to 6, mm | 647.1 36.4 13.7 36.5 21.1 12.4 | 647.5 36.2 13.9 36.5 20.9 12.4 | 687.0 39.5 13.7 37.1 22.4 11.7 | within 0.5 mm; within 1 mm, **missed** |
| Pattern left in the phase of the three | -4.2 +- 2.2 % | -4.1 +- 2.2 % | +17.4 +- 2.2 % | within 3 %, **missed**; 10 to 20 % |
| GPS alone: held link-epochs, right | 216,000 | 216,005 | 215,995 | within 0.05 %; within 0.02 % of the new pair |
| Built-in user, largest change of an hour, mm | | 0.5 | 0.6 | within 0.5; within 1 |

- **Two forecast lines missed.** The pattern left with the new pair is 4.1 %, not within 3. The record on the present set has the same 4.2 %, so it does not come from the new data, and the line was drawn at 1.4 sigma of the measure. The crossed run costs the built-in user more than expected: 40 mm in the first hour, 3.2 in the second, 1.3 in the fifth.
- **What a mismatch does:** no integer goes wrong, 629 of the 1,191 link-epochs no longer held are on E11, E12 and E19 (2.4 % of theirs), and the user converges later. The truth audit of the integers alone would not show it, the pattern in the phase does.
- **The control was not the present set to the byte.** Three stations of the present recipe, made anew, differ from it before 00:30 by up to 18 m and in no value after. The present set's simulator read the orbits outside their window in the first minutes (card CTU2, section 1). The forecast asked for a whole control set in this case. The comparison runs from 00:30 on instead, where the control is the present set (`simset/NOTE_control.md`).
- **The late start stays.** Started at the first epoch of the files (00:00:30, two hours, both keys on; forecast 0 wrong, **missed**) the candidate no longer has the present set's fault of metres: its code residuals are 0.62 of their sigma in the first epoch, against 2.41. It still has wrong integers: 52 of 583 decisions, counted free of frames, against 97 of 554 on the present set and none from 00:31. In minutes 5 to 10 the post-fit ionosphere-free phase of GPS is 13.6 mm, where a start at 00:31 has 4.6. One part of the cause is known: the simulator reads the orbit file of day 129 alone and the engine those of days 128 to 130, a median of 9.5 mm apart at the first epoch, 0.63 m for G10 and 0.47 m for G03. With day 129 alone in the engine 21 of 771 decisions are wrong. The rest is not found. The last minutes of a whole-day run have the same one-sided orbits and were not looked at (`simset/FORECAST_start.md`, `FORECAST_start2.md`, `start.txt`, `start_phase.txt`, `orb_edge2.txt`).

**What still stands between the two beds.** With both keys taken over, the field and the simulator reference files still differ in other conventions of the fixture: the corrected Sun (`estimation.enable_sun_frame_correction`), the attitude laws (`processing.enable_eclipse_attitude`, `enable_noon_turn_attitude`), ocean tide loading and the a priori troposphere. The recipe has an option for the attitude laws (`corrections.eclipse_attitude`) and for the ocean tide, none for the corrected Sun.

**Next step.** If the bed is replaced, then once: a switch for the Sun in the simulator, the attitude laws on, the orbit files of the days before and after read as the engine reads them, one set, new simulator rows of record. That needs the managing session's word.

**Added 2026-12-27, 08:35: the rest of the cause of the midnight start is found.** The simulator dates the nodes of its orbit file through a Julian date, up to 18 microseconds off, where the engine dates them exactly. With the one day's file and the same dating on both sides 0 of 872 decisions are wrong. The error is in both sets, at every hour (2 to 7 mm), so it does not touch the comparison above. Numbers and the to-do: card [CTU2](../../record/refound/CTU2_level_recursion_followup_2026-09-29.md), section 13.

## 9. The four starting files (2026-12-27)

`ppp_internal.json`, `ppp_start_dual.json`, `ppp_rtk_internal.json` and `ppp_rtk_start.json` set `model_corrections.satellite_pcv_azimuth_from_y` true, by the managing session's order on the author's adoption rule of 2026-12-27. A single receiver on CODE's orbits and clocks has nobody to agree with but CODE, which publishes under the ANTEX format.

**Before and after,** 2026 day 145, two hours of data, engine m1227r51, everything else of a pair equal (`D:/GnssProcessorSupport/runs_startaz`; forecast `gates/orbit_design_1221/start/FORECAST_start_files.md`, reading `read.txt`):

| File, receiver | Median 3D error of the second hour, mm | Phase of rows with E11, E12 or E19, mm rms | Pattern left in it, % |
|---|---|---|---|
| ppp_internal, WTZR00DEU | 97.4 to 95.0 | 5.52 to 4.54 | 52 to 18 |
| ppp_start_dual, WTZR00DEU | 108.3 to 102.2 | 5.66 to 4.69 | 50 to 19 |
| ppp_start_dual, KIT300UZB | 196.9 to 187.7 | 18.96 to 15.45 | 69 to 48 |
| ppp_rtk_internal, WTZR00DEU | 107.8 to 109.3 | 8.31 to 7.99 | 93 to 66 |
| ppp_rtk_start, WTZR00DEU | 109.9 to 89.7 | 8.39 to 8.50 | 91 to 70 |
| ppp_rtk_start, KIT300UZB | 191.4 to 183.2 | 19.45 to 15.64 | 84 to 59 |

- **No harm:** no pair is worse by over 1.6 mm. The phase of the three fits better in five of six pairs, and less of the pattern is left in all six. The other satellites' phase moves by at most 3 %.
- **One forecast line missed, on the good side:** the second hour was to stay within 5 mm. Four pairs gain 6 to 20 mm. The receivers still converge in it, so this is no measure of what the key is worth. The settled hours were not run; in the network's receivers the change was 0.1 to 0.2 mm in the median (section 7).
- **Not changed:** the two production copies (`ppp_prod.json`, `ppp_rtk_prod.json`), which fetch their files, and the files that read a network's or a stream's products, where both sides must agree. A run of these four files on the simulator's reference set needs the key off.
