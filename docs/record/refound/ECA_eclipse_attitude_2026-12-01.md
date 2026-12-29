# ECA: GPS attitude through the Earth shadow and the midnight turn, per satellite block

**STATUS**

- **id:** ECA
- **topic:** network-vehicle
- **status:** closed
- **summary:** Pre-registered and read 2026-12-01. A shadow-crossing and midnight-turn yaw model for GPS Block IIR and IIF beside the noon-turn model of card NTA, behind one key `processing.enable_eclipse_attitude` (default off, identical when off). With the key on, the eclipse exclusion (`processing.exclude_eclipsing_satellites`) drops only the satellites of a block with no shadow model, read from one table printed at run start. Read on the GPS-only E26 days 143 to 147 against card GOR2 step 19's runs. Built default off and identical off (2 h simulator and day 145; full Debug suite 5,113 passed, 0 failed). On these days (|beta| 5 to 14 deg) the model departs from the nominal yaw for Block IIF only (up to 17.6 deg, 52 mm station-dependent range); with it on, integers equal the nominal-yaw run's, the IIF post-fit rise in the shadow falls by a quarter to two fifths, G27's clock drift across the shadow is unchanged (the clock itself), pooled user settled 3.51 cm (bar met), SCRZ 4 to 9 cm. Per block: IIR-M and IIF not needed on these days, IIIA excluded (no law). The bars that fail by the letter fail as with nominal yaw. Step 21: sources recorded (Kouba 2009; Montenbruck et al. 2026 for GPS III and the IIF profile); a GPS III smooth-turn law added (inert on the field days, |beta| above 9 deg); a bound per block (IIR kept with any law, IIF needs its law, GPS III within 43 mm even on nominal yaw); on a model-truth simulator fixture nominal yaw holds 436 wrong link-epochs at IIF beta -1 deg and the model 0; the E26 row with every block on its law: pooled settled 3.31 cm and epochs with a hold 39.7 % meet their bars, minutes to 10 cm 41.8 (bar 41.5) and the hold check (33 flags) and day 143's contradicted rate fail by the letter, each also failing with nominal yaw.
- **dates in the text:** 2026-12-01
- **knobs / posture:** new `processing.enable_eclipse_attitude` (ledger RECOMMEND_SCOPED); armed 2026-12-01 in the GPS-only field files, card ECA2. Now in the 14 reference files.
- **code:** branch `ref/eclipse-attitude-2026-12-01` (from `ref/gps-only-lineage-2026-11-30` at df00ef1), worktree `D:/GnssProcessorSupport/worktrees/gps_yaw`.
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/` (`_rap_eca1_n<doy>`, `_rap_agu3_reca1l{x,f}_<doy>_<site>`, `_rap_eca_id_*`, `_rap_eca_on_n145_2`; step 21: `_rap_eca2_n<doy>`, `_rap_agu3_reca2l{x,f}_<doy>_<site>`, `_rap_eca_t_{exc,nom,mod}`, `_rap_eca_tu_*`; fixture `D:/GnssProcessorSupport/fixtures/simnet60_eca_6h40`); tools and readings in `runs_gps/_tools/yaw/`.
- **source:** the managing session's order of 2026-12-01 04:55 (step 20), after card GOR2 step 19 left the IIF verdict undecided.

**Outcome.** Yaw laws for GPS Block IIR, IIF and GPS III through the shadow and the noon and midnight turns are built behind one key, default off and identical off. Block IIR needs no law (any yaw error stays below 14 mm between stations); IIF needs its law; GPS III stays below half a narrow-lane cycle even on nominal yaw. On a simulator whose truth flies the laws, nominal yaw holds a wrong IIF integer and the model none. On the 2026 days, where the sun angle stays above 5 degrees, the model matches nominal yaw on integers and users and leaves SCRZ at 4 to 9 cm. Armed (card ECA2); closed 2026-12-28.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. Why

Card GOR2 step 19 turned the eclipse exclusion off with nominal yaw. Integers stayed held through the shadow. SCRZ, which sees three Block IIF satellites near its zenith in the shadow, settled at 4 to 9 cm instead of 23 to 43 cm. Only the IIF satellites showed a signature in the shadow: post-fit phase 0.1 to 0.2 mm higher in every elevation band, and G27's clock drifting 16 to 19 mm beyond the other satellites on four of five days. A Block IIF satellite has a 394 mm horizontal antenna offset, and its yaw in the shadow is not the nominal one. The managing session kept the exclusion and ordered this model before any arming.

## 2. Design

### 2.1 Sources

- **Block IIR, IIR-A, IIR-B, IIR-M:** Kouba, J. (2009), "A simplified yaw-attitude model for eclipsing GPS satellites", GPS Solutions 13(1):1-12 (cited in `docs/report/references.bib`; card NTA built its noon turn from it). A Block IIR satellite keeps the nominal yaw in the shadow, limited by its maximum yaw rate of 0.20 deg/s, so its midnight turn mirrors its noon turn.
- **Block IIF:** Dilssner, F. (2010), "GPS IIF-1 satellite: antenna phase center and attitude modeling", Inside GNSS 5(6):59-64, the IIF behaviour adopted in Kouba's later model. In the shadow a Block IIF satellite yaws at a constant rate, from the nominal yaw at shadow entry to the nominal yaw at shadow exit. Its noon turn runs at 0.11 deg/s (card NTA).
- **Block IIIA and III-F:** no law on disk. These blocks keep the exclusion.
- **On disk:** no paper text. The reference programs (M-PAGES `Lib/Ephemeris/SatCoords.cpp`, POINT `gnss/GnssReceiver.cpp`, cssrlib `peph.py` and `ppp.py`) carry the nominal yaw only, and POINT excludes eclipsing satellites as this project does. The laws of section 2.2 are written from the published descriptions above. A reviewer checks them against the papers before any arming.

### 2.2 The laws

Notation: beta = sun angle above the orbit plane; mu = orbit angle from the orbit midnight (0 at midnight, pi at noon), advancing at the constant GPS mean rate of 0.00836 deg/s, as in card NTA. The nominal yaw is psi_n(beta, mu) = atan2(-tan beta, sin mu), the value `SatAttitude::noonTurnYaw` already computes.

**Shadow arc.** The geometry stage's shadow test (`Planetary::isSatelliteEclipsing`) is a cylinder of radius R = Earth radius x `processing.eclipse_shadow_scale` along the Earth-Sun axis. For a satellite at radius r the cylinder holds the arc |mu| < mu_e, with cos mu_e = sqrt(1 - (R/r)^2) / cos beta, and no arc when that ratio is 1 or more (|beta| above about 13.9 deg for GPS). The model takes entry and exit from this arc, stateless, so the yaw is continuous at both edges by construction.

**Block IIF, shadow crossing.** For |mu| < mu_e:

psi(mu) = psi_n(-mu_e) + [psi_n(mu_e) - psi_n(-mu_e)] (mu + mu_e) / (2 mu_e).

Both end values lie on the same side of the yaw circle (in (-180, 0) deg for beta > 0, in (0, 180) for beta < 0), so the difference is taken directly and the ramp passes the nominal midnight value of -90 sgn(beta) deg, as the nominal does. The constant rate this gives is at most 0.054 deg/s, at beta = 0 (180 deg in 55 min); it is 0.038 deg/s at 10 deg. It never exceeds the 0.11 deg/s limit, so no cap enters. Past the exit the nominal yaw holds; there is no post-shadow recovery, since the ramp ends on the nominal.

**Block IIR, midnight turn.** The midnight nominal is a reflection of the noon nominal at the same relative time: psi_n(mu) = -sgn(beta) pi - psi_noon(u = mu), where psi_noon(u) = atan2(-sgn tan|beta|, -sin u) is the nominal at orbit angle u from the noon. The rate limit is symmetric under that reflection, so the rate-limited midnight yaw is -sgn(beta) pi - psi_turn(u = mu), with psi_turn the noon-turn yaw of card NTA at 0.20 deg/s. A turn occurs only for |beta| < 2.394 deg. Inside the shadow but outside a turn, a Block IIR satellite flies the nominal yaw.

**Not modelled.** The yaw bias of the IIA blocks and the IIF behaviour at |beta| below about 0.5 deg, where the sign of beta decides the turn direction. Laws for the IIA, IIIA and III-F blocks, Galileo, GLONASS and BeiDou. Orbit eccentricity: the constant mean rate moves the turn timing by seconds, as for card NTA.

### 2.3 Where it sits

- **One function for both quantities.** `SatAttitude::applyNoonTurn` stays as it is. A new `SatAttitude::applyEclipseTurn` rotates the frame about the nadir axis by (model yaw - nominal yaw) inside a shadow crossing or midnight turn, and returns the frame unchanged outside one. The two are composed in `SatAttitude::applyTurns`: at noon only the noon part can be active, at midnight only the eclipse part.
- **Both callers use `applyTurns`.** The satellite PCO (`Antenna.cpp`) and the phase wind-up (`GnssCorrections::windUpGeometry`) call it, so PCO and wind-up use one attitude. The wind-up's gap bridge evaluates the same routine at its virtual epochs.
- **The turn law.** `SatAttitude::NoonTurnLaw` gains three fields, all defaulted so that existing initialisers are unchanged:
  - `noon`: the noon part applies;
  - `shadow`: none, rate-limited mirror (IIR) or constant-rate crossing (IIF);
  - `shadow_radius_m`: the cylinder radius.
- **Block law table.** `SatAttitude::blockAttitudeLaw(system, antenna_type)` reads the block from the satellite's ATX type and returns its row. Antenna builds the law from that row and the two keys.
- **Producer and users.** The network producer and every user compute the PCO and the wind-up through `Antenna` and `GnssCorrections`, so they read one model from one key.
- **Accumulated wind-up.** The model's yaw moves at most 0.20 deg/s, 6 deg in a 30 s epoch, so the accumulator's nearest-cycle unwrapping follows it. The nominal yaw near the midnight peaks at 0.00836 / |tan beta| deg/s: 0.11 deg/s at 4.3 deg, 0.96 deg/s at 0.5 deg. The nominal sequence can therefore step past half a cycle between epochs at small beta, which the model removes.
- **The exclusion.**
  - Key on: `ModelGeometry` drops a satellite in the cylinder only when its block's row reads "excluded in shadow: yes". The block comes from the ATX entry valid at the epoch (`Antenna::satelliteAntennaType`, the same selection as the PCO); a satellite with no entry is dropped.
  - Key off: every satellite in the cylinder is dropped, as now.
  - The table is the only place the decision is made; there is no other list.
- **Snapshot fingerprint.** The wind-up frame item of the station memory gains ",eclipse" when the key is on, so a run with the model does not resume from a snapshot without it. Off, the item is unchanged.

### 2.4 Run-start table (printed when the key is on)

| Block (ATX type) | Noon turn | Midnight turn | Shadow | Excluded in shadow |
|---|---|---|---|---|
| IIR, IIR-A, IIR-B, IIR-M | 0.20 deg/s (when `processing.enable_noon_turn_attitude` is on), else nominal | mirror of the noon turn, 0.20 deg/s | nominal, rate-limited | no |
| IIF | 0.11 deg/s (when the noon key is on), else nominal | the shadow crossing | constant rate, nominal at entry to nominal at exit | no |
| IIIA, III-F | nominal | none | none | yes |
| IIA and other GPS | nominal | none | none | yes |
| other systems | nominal | none | none | yes |

The column "excluded in shadow" applies when `processing.exclude_eclipsing_satellites` is on.

### 2.5 Keys

`processing.enable_eclipse_attitude` (bool, default false), in the `processing` section beside the noon-turn key, with its getter, the summary toggle line and a ledger row (UNVALIDATED). Off, every product and trace is byte-identical to the build before the change.

## 3. Checks before the runs

1. **Identity off.** Same-build comparison, key absent against the build before the change, on the 2 h simulator arm and the 2 h day-145 arm: products and every trace CSV identical (`scripts/nom_td_gate.py`). The summary toggle line gains the field `eclipse_attitude=off`.
2. **Unit cases** (new file `tests/test_eclipse_attitude.cpp`):
   - yaw against orbit angle and sun angle per block at hand-computed points;
   - continuity at shadow entry and exit;
   - the model equal to the nominal above the turn limit and outside the shadow;
   - the noon and midnight turns of the Block IIR law mirror each other;
   - the block table and the exclusion decision per block;
   - the frame rotation sign shared with the noon turn.
3. **Full Debug suite** (`python scripts/unit_shards.py run`) before any 6 h run.

## 4. Readings and bars (fixed now)

**Step 4 table, per shadow satellite and day (143 to 147):**
- sun angle and shadow span;
- largest difference between the model's yaw and the nominal yaw, in degrees;
- largest station-dependent range difference it makes through the horizontal antenna offset: the range across the network stations that see the satellite, in mm.

Also the 2026 days on which each eclipsing satellite's orbit plane passes beta = 0, computed without download from day 145's orbit plane, the J2 node rate and a low-precision Sun.

**E26 arms** (engine built from this branch; 6 h, 4 threads, the run gate at priority 2):
- `_rap_eca1_n<doy>` (exclusion off, model on), each a copy of `_rap_ecl0_n<doy>/arm.json` with `processing.enable_eclipse_attitude` true;
- against `_rap_ecl0_n<doy>` (exclusion off, nominal yaw) and `_rap_eclc_n<doy>` (control, exclusion on).

The step-19 bars, against the control:
- **e1:** frame-free integers on the non-shadow links, 0 DIFFERENT, self-test PASS;
- **e2:** contradicted minutes on the non-shadow satellites not above the control (control's null);
- **e3:** built-in user each of hours 3 to 6 within +5 mm;
- **e4:** held share hours 3 to 6 not lower by more than 0.2 point.

Readings:
- **r1:** the IIF post-fit rise in the shadow, smaller than with nominal yaw or not;
- **r2:** G27's clock drift beyond the other satellites, smaller or not, and whether it can be the clock itself;
- **r3:** integers continuous through all spans;
- **r4:** contradicted minutes on the shadow satellites.

**Simulator.** The fixture's true yaw is nominal (the simulator's truth path passes no turn law), so a model-on arm would not match truth for IIF in the shadow. The simulator runs with the model off only, as an identity check. This card also states, without building it, what a short fixture whose true attitude follows the model would cost.

**Users.** The 51 fixing starts of days 144, 146, 147 on the model-on products, and their never-fixing twins (the hold check), only on a day where e1 to e4 pass, with the user's own exclusion off and model on (the users inherit both keys). Bars as in card GOR2 step 19: pooled settled error within +0.1 cm of the E26 baseline starts, hold-check flags not above.

**End:** the step-4 table, the bars, and one line per block: with the model, is the exclusion still needed on these days.

---

## 5. Results (2026-12-01)

Tools and readings: `D:/GnssProcessorSupport/runs_gps/_tools/yaw/` (`yaw_geom.py`, `beta_days.py`, `step4_table.py`, the drivers and makers) and the step-19 graders run with `S19_OFF=eca1` (`_tools/step19.py`, `s19_e1b.py`, `s19_netband.py`, `s19_summary.py`, `s19_usercmp.py`, `s19_starts.py`); outputs in `_tools/out/` (`eca_step4.csv`, `step19_eca1_n<doy>.txt`, `step19_netband_eca1.txt`, `eca1l/`, `step19_starts_reca1l.csv`).

### 5.1 Build and checks (section 3)

- **Engine.** `gnss_processor_eca1201b.exe` (sha256[:16] 24915b4e5f06cc1c), built from commit c99a55d, which carries the run-start table's column width. The first build `eca1201` (7a976a35cf72f159) was made before that width and differs from it only in that format string; commit 8ae8347's note on the width refers to this.
- **Identity off.** Key absent, against `gnss_processor_gps1201.exe` (the engine before the change), `scripts/nom_td_gate.py --whole --mask-time`:
  - 2 h simulator arm (`_rap_eca_id_s2_old` / `_new`) and 2 h day-145 arm (`_rap_eca_id_n145_2_old` / `_new`, and `_newb` on the final engine): products (53,639 lines on day 145), every trace CSV, the run manifest and the main log identical.
  - stdout differs in one line, the toggle line's new field `eclipse_att=off`, as section 3 predicted.
- **Unit cases.** `tests/test_eclipse_attitude.cpp`, 9 of 9 pass. With the noon-turn, wind-up and config suites: 501 run, 475 passed, 26 skipped, 0 failed.
- **Full Debug suite** (`scripts/unit_shards.py run`, six shards): 5,207 cases in 715 suites, 5,113 passed, 94 skipped, 0 failed, 725 s wall.
- **Key-on smoke** (2 h day 145, `_rap_eca_on_n145_2`, the lineage file with the key on and the exclusion on): exit 0, 240 of 240 epochs.
  - The run-start table of section 2.4 prints at run start.
  - G29 (IIR-M) stays in the products through its shadow, 01:17 to 01:43 (54 epochs), where the build before the change drops it. The table says IIR is not excluded.

### 5.2 The simulator's pivot change (the managing session's question)

On the simulator, G01 enters the cylinder at 04:42:30 exactly (outside at 04:42:00, inside at 04:42:30 and 04:43:00; CODE SP3 of 2024 day 129, beta -2.45 deg). The control's PIVOT event G01 → G02 is at that epoch (tow 276150).

### 5.3 Step 4: where the model departs from the nominal yaw on these days

Sun angle at mid-span (CODE SP3 and a low-precision Sun, inertial orbit normal).

The other columns are computed per epoch over the cylinder arc, with radius = `Constants::EARTH_RADIUS`, the engine's:
- the shadow span;
- the largest |model yaw - nominal yaw|;
- the largest station-dependent range difference the yaw difference makes through the horizontal L1 antenna offset: the range (max - min) across the day's network stations that see the satellite above 15 degrees;
- the largest common parts: the station mean of that change, and the wind-up change (dpsi / 360 of an L1 cycle).

(`step4_table.py`, `out/eca_step4.csv`.)

| Day | Sat | Block | beta (deg) | Span (min) | max dpsi (deg) | Station-dependent (mm) | Common PCO (mm) | Common wind-up (mm) | Stations |
|---|---|---|---|---|---|---|---|---|---|
| 143 | G08 | IIF | -8.61 | 43.8 | 6.56 | 16.02 | 1.63 | 3.47 | 6 |
| 143 | G10 | IIF | -10.29 | 38.2 | 3.45 | 8.57 | 1.47 | 1.82 | 7 |
| 143 | G27 | IIF | -10.20 | 37.7 | 3.50 | 10.25 | 1.81 | 1.85 | 7 |
| 143 | G23 | IIIA | -11.41 | 32.4 | 0 (no law) | 0 | 0 | 0 | 9 |
| 143 | G05 | IIR-M | -12.10 | 26.8 | 0 | 0 | 0 | 0 | 10 |
| 144 | G08 | IIF | -7.77 | 46.2 | 8.63 | 23.01 | 3.55 | 4.56 | 6 |
| 144 | G10 | IIF | -10.90 | 35.4 | 2.55 | 6.29 | 0.79 | 1.35 | 7 |
| 144 | G27 | IIF | -9.36 | 41.0 | 4.99 | 14.82 | 2.70 | 2.64 | 7 |
| 144 | G23 | IIIA | -12.00 | 28.7 | 0 (no law) | 0 | 0 | 0 | 9 |
| 144 | G29 | IIR-M | -13.21 | 16.6 | 0 | 0 | 0 | 0 | 9 |
| 145 | G08 | IIF | -6.93 | 48.3 | 11.17 | 32.58 | 4.53 | 5.91 | 6 |
| 145 | G10 | IIF | -11.51 | 32.2 | 1.79 | 4.35 | 0.55 | 0.95 | 6 |
| 145 | G27 | IIF | -8.53 | 43.7 | 6.76 | 20.34 | 3.84 | 3.57 | 7 |
| 145 | G23 | IIIA | -12.59 | 24.3 | 0 (no law) | 0 | 0 | 0 | 9 |
| 145 | G29 | IIR-M | -12.39 | 24.7 | 0 | 0 | 0 | 0 | 9 |
| 146 | G08 | IIF | -6.09 | 50.0 | 14.09 | 41.25 | 5.59 | 7.45 | 6 |
| 146 | G10 | IIF | -12.11 | 28.4 | 1.15 | 2.75 | 0.36 | 0.61 | 6 |
| 146 | G27 | IIF | -7.69 | 46.1 | 8.87 | 26.93 | 5.13 | 4.69 | 7 |
| 146 | G23 | IIIA | -13.17 | 18.7 | 0 (no law) | 0 | 0 | 0 | 9 |
| 146 | G29 | IIR-M | -11.58 | 30.4 | 0 | 0 | 0 | 0 | 10 |
| 147 | G08 | IIF | -5.25 | 51.5 | 17.56 | 51.54 | 6.83 | 9.28 | 6 |
| 147 | G10 | IIF | -12.71 | 23.9 | 0.64 | 1.49 | 0.20 | 0.34 | 6 |
| 147 | G27 | IIF | -6.85 | 48.2 | 11.36 | 34.73 | 6.43 | 6.00 | 7 |
| 147 | G23 | IIIA | -13.76 | 9.7 | 0 (no law) | 0 | 0 | 0 | 9 |
| 147 | G29 | IIR-M | -10.76 | 34.9 | 0 | 0 | 0 | 0 | 10 |

How the table reads:
- **IIR-M.** The model equals the nominal on these days: a Block IIR midnight turn needs |beta| below 2.394 deg, and G05 and G29 fly at 10.8 to 14.0 deg.
- **IIIA.** G23 has no law.
- **IIF.** The model matters for IIF only. G08 and G27 depart from the nominal by 3.5 to 17.6 deg, rising day by day as |beta| falls, with station-dependent range differences of 10 to 52 mm. G10 (|beta| rising) falls from 3.5 to 0.6 deg.
- **The managing session's estimate.** G27's beta is -10.2 deg on day 143 and -6.85 deg on day 147, as estimated, with a negative sign.

**2026 days on which each plane passes beta = 0** (orbit plane of day 145, J2 node rate, low-precision Sun; good to about a day):

| Sat | 2026 days with beta = 0 |
|---|---|
| G05 | 123, 300 |
| G23 | 124, 301 |
| G10 | 126, 304 |
| G08 | 153, 332 |
| G27 | 155, 334 |
| G29 | 160, 338 |

G05, G10 and G23 passed zero three weeks before day 143; G08, G27 and G29 pass it 6 to 13 days after day 147. Those are the days on which a nominal yaw is furthest from a Block IIF crossing, and on which a Block IIR satellite flies a midnight turn.

### 5.4 Network bars, model on (`_rap_eca1_n<doy>`, exclusion off) against the control

| Day | e1 non-shadow | e2 contradicted min (model / control) | e3 user h3 to h6 (mm) | e4 held share h3 to h6 (points) |
|---|---|---|---|---|
| 143 | **FAIL** by the letter: STHL00GBR G32, 55 epochs, the frame artifact of card GOR2 step 19 (raw integers equal; without the shadow satellites 0 DIFFERENT, self-test PASS) | **FAIL** 594.0 / 551.5 (the same two holds as step 19) | −1.1 +2.2 +3.5 +0.8 | +0.65 +1.25 +0.26 +0.34 |
| 144 | PASS | PASS 466.0 / 492.5 | −0.2 −0.2 +0.0 +0.2 | +0.75 +0.34 +0.04 +0.34 |
| 145 | PASS (1 not attributable) | **FAIL** 424.0 / 421.0 (SVTL00RUS G25 fires 3 minutes earlier, as step 19) | +0.3 +0.6 +0.2 +0.0 | +0.84 +0.40 −0.01 +0.43 |
| 146 | PASS | PASS 1275.0 / 1275.0 | +0.3 +3.8 +1.8 +0.8 | +0.54 +0.38 +0.08 +0.62 |
| 147 | PASS (3 not attributable) | PASS 751.5 / 877.5 | +0.3 +0.2 −0.1 −0.1 | +0.07 +0.26 −0.04 +0.77 |

- Self-test PASS on every day; all five networks exited 0 with 720 of 720 epochs.
- Raw held integers of non-shadow links: equal to the control on day 145. On day 143 they differ only by station frames at KRGG00ATF and SCTB00ATA (0 DIFFERENT free of the frames).
- Against the nominal-yaw runs (`_rap_ecl0_n146`, `n147`): 0 DIFFERENT and 0 not attributable over every link, the shadow satellites included. The model changes no integer.

### 5.5 Readings

- **r1, the IIF post-fit rise in the shadow: smaller.** L1C phase, five days pooled; RMS in shadow (model / nominal) against outside:

  | Elevation band | In shadow, model | In shadow, nominal | Outside |
  |---|---|---|---|
  | 15 to 30° | 1.70 mm | 1.74 mm | 1.58 mm |
  | 30 to 50° | 0.90 mm | 0.98 mm | 0.77 mm |
  | 50 to 90° | 0.53 mm | 0.57 mm | 0.46 mm |

  The rise falls by a quarter to two fifths in each band. IIIA and IIR-M are unchanged, as they should be (no law, or a law equal to the nominal).
  - Per satellite, G08's in-shadow RMS drops from 1.1 to 1.3 mm to 0.9 to 1.0 mm on days 144 to 147.
  - **The network phase is a weak instrument.** On day 147 the model moves G08's code residuals by up to 31 to 38 mm, the size step 4 predicts, while its phase residuals move from 1.33 to 1.03 mm (L1) and 0.81 to 0.62 mm (L2). The phase solution of six or seven stations absorbs most of a slow station-dependent change. The user starts are the sharper test.
- **r2, G27's clock drift beyond the others: unchanged.** +0.025, +0.083, +0.063, +0.101, +0.098 L1 cycle on days 143 to 147 with the model (nominal +0.026, +0.083, +0.063, +0.101, +0.099), against null maxima of 0.054 to 0.067. G08's drift is likewise unchanged.
  - **It can be the clock itself.** Under both laws the model's yaw equals the nominal at shadow entry and at exit, so a yaw difference adds nothing to the change from entry to exit; the reading is that change. The common parts of step 4 (2 to 6 mm for G27) return to zero at exit.
  - A satellite clock that responds to the eclipse is the remaining explanation the runs can see. Telling it from an orbit error needs a clock product independent of this network, which these runs do not use.
- **r3, holds.** Every hold through every span is kept and continuous. On the 24 field spans, the links held again after exit carry the integer held before entry, 0 off a common shift. Releases (1 or 2 per span) are links whose satellite leaves the station's view, as in step 19.
- **r4.** 0 contradicted minutes on the shadow satellites' links, except G23 on day 144 (KRGG00ATF, 132.5 min, equal to the control, a hold begun after the shadow).

### 5.6 Simulator

Run with the model off only. The fixture's truth wind-up passes no turn law (`EphemerisProvider::phaseWindupMetres` calls `computePhaseWindUp` without one), so a model-on arm would not match truth for IIF in the shadow. The model-off identity on the 2 h simulator arm is section 5.1. The exclusion-off runs of card GOR2 step 19 stand for this bed (224,782 held right, 0 wrong).

**What a model-following short fixture would cost** (not made):
- **Code.** One change: the simulator's truth wind-up takes the satellite's turn law, as its truth PCO already does through `Antenna`, which reads the key.
- **Config.** The key in a copy of the fixture's recipe (`runs/simnet60_quiet_col_24h`, recipe from `scripts/clock_level/sfr_calib.py`).
- **Runs.** A regeneration of a 6 h, 60-station window on a 2024 or 2026 day with IIF satellites in the shadow at small |beta|, and network runs with the model on and off against it.

### 5.7 The 51 fixing starts on the model-on products (days 144, 146, 147; e1 to e4 pass there)

Users read `processing.enable_eclipse_attitude` true and `processing.exclude_eclipsing_satellites` false (`_rap_agu3_reca1l{x,f}_<doy>_<site>`); 102 starts, all exit 0.

- **Bar, pooled settled** (median of the 51 fixing starts, minutes 60 to 180): 3.52 → 3.51 cm against the E26 baseline, **PASS**.
  - Mean 6.23 → 4.61 cm.
  - Against nominal yaw (card GOR2 step 19): 3.45 → 3.51 cm median, mean 4.64 → 4.61 cm.
- **Time to accuracy and fixed share.**
  - To 10 cm: reached in 50 starts (baseline 48, nominal 50); the same minute as nominal yaw in every start reaching it.
  - To 5 cm: reached in 40 starts (baseline 38, nominal 39); sooner than nominal yaw in 2 starts, later in none.
  - Fixed share median 39.7 % (baseline 39.7 %, nominal 42.8 %).
- **Bar, hold-check flags:** 33 against 29 of the baseline, **FAIL** by the letter:
  - day 146: POHN00FSM, 28 flags against 29;
  - day 144: ASCG, 5 new epochs on G24 − G32, the same flags as with nominal yaw; neither satellite is a shadow satellite.
- **SCRZ** (three IIF shadow satellites at 56 to 88°): settled error 22.64 / 37.29 / 42.54 cm (baseline) → 8.63 / 5.08 / 3.76 cm (model) on days 144 / 146 / 147. Nominal yaw gave 8.59 / 5.21 / 4.26 cm.
- **The starts that see an IIF shadow satellite low** (10 to 29°). Settled error, nominal → model:
  - ASCG: 3.17 → 3.15, 3.96 → 3.62, 5.39 → 4.86 cm (shadow windows 4.40 → 4.29, 4.20 → 3.85, 6.91 → 6.30 cm);
  - ARHT: within 0.07 cm;
  - STPM: within 0.04 cm.

  The largest changes of the model against nominal yaw are these: ASCG −0.53 and −0.35 cm, SCRZ −0.51 and −0.13 cm. ASCG sees G10 at 28 to 29° and G27 at 19 to 28°, where the horizontal offset projects most.
- **Day 146's three starts** that the managing session named:
  - ASCG: 3.62 cm with the model (3.26 baseline, 3.96 nominal);
  - BADG: 4.79 cm (4.78 nominal);
  - WUH2: 15.04 cm (unchanged from nominal; it sees no shadow satellite).

### 5.8 Per block, with the model: is the exclusion still needed on these days?

- **IIR-M (G05, G29, |beta| 10.8 to 14.0 deg):** not needed. The model equals the nominal here (no midnight turn above 2.394 deg). The network readings are clean (card GOR2 step 19 and section 5.5). No E26 start sees the satellite in the shadow. The table keeps it in.
- **IIF (G08, G10, G27, |beta| 5.2 to 12.7 deg):** not needed on these days by every graded quantity:
  - integers kept and continuous, and identical to nominal yaw;
  - e3 and e4 within bounds on all five days;
  - the in-shadow residual rise smaller with the model;
  - pooled settled within the bar;
  - SCRZ at 4 to 9 cm instead of 23 to 43 cm;
  - the low-elevation starts as good or better than with nominal yaw.

  By the letter, e1 (day 143), e2 (days 143 and 145) and the hold check (day 144, ASCG) fail, each also failing with nominal yaw and each on unchanged integers. Untested below |beta| 5 deg, where step 4's departure grows (G08 and G27 reach beta = 0 on days 153 and 155).
- **IIIA (G23):** needed by the rule, since there is no published law on disk. The table excludes it. On these days (|beta| 11.4 to 13.8 deg) its readings with nominal yaw are clean, and no E26 start sees it in the shadow.

---

## 6. Step 21: the laws against published sources, a GPS III law, a bound per block, the model-truth simulator and one E26 row (registered 2026-12-01, before the runs)

**Order.** The managing session, 2026-12-01 (round 6). Nothing is armed, merged or pushed; no download.

### 6.1 Sources, as checked by the managing session on 2026-12-01 (a web read; nothing was put on D: or in the repository)

- **Kouba (2009)**, GPS Solutions 13, 1 to 12, abstract: Block IIR keeps the nominal yaw through shadow crossings; the hardware rate is 0.20 deg/s. This agrees with the IIR law of section 2.2.
- **Montenbruck, Duan, Steigenberger, Hugentobler (2026)**, "Improved attitude modeling for GPS III satellites in the eclipse season", Advances in Space Research 77(4), 4901 to 4908, doi 10.1016/j.asr.2025.12.111 (open access). It states:
  - **Nominal yaw:** psi = atan2(-tan beta, sin mu) with mu from midnight; the largest nominal rate is mu_dot / |tan beta| with mu_dot = 0.1458 mrad/s, so 0.20 deg/s is reached at beta 2.39 deg (the IIR threshold of section 2.2).
  - **GPS IIF:** the symmetric constant-rate profile is the IIF midnight turn, "the applied slew rate is adjusted to the duration of the Earth shadow transit" (the IIF law of section 2.2).
  - **GPS III:** no manufacturer model is published; analysis centres use the nominal yaw, the IIR law or the IIF law. JPL's attitude shows the nominal yaw outside |beta| of about 5.8 deg and outside about 15 deg of orbit angle from noon or midnight; inside, a smooth turn with peak rates of 0.08 to 0.09 deg/s, symmetric, the same at noon and midnight.
  - **The suggested law** (its equations 11 to 13, 17, 18). With the Sun unit vector s = (s_x, s_y, s_z) = (cos beta sin mu, -sin beta, cos beta cos mu) in the frame (along-track, orbit normal, Earth direction), psi_nom = atan2(s_y, s_x). With gamma_x = sin 15 deg and gamma_y = sin 5.8 deg, inside |s_x| < gamma_x and |s_y| < gamma_y:
    - g = cos(pi |s_x| / gamma_x);
    - s_y* = 0.5 (1 + g) sign(s_y0) gamma_y + 0.5 (1 - g) s_y;
    - psi* = atan2(s_y*, s_x);
    - s_y0 is s_y on entry into the region.

    The law reproduces JPL's attitude to 2 to 3.5 deg RMS. Horizontal antenna offsets of GPS III: about 7 cm.
- **Not checked:** Dilssner (2010) itself, and Kuang, Desai, Sibois (2017), GPS Solutions 21(2), 739 to 745 (the observed IIF manoeuvres: noon-turn rate, the turn direction near beta 0). The IIF law near beta 0 stays "to check before arming".

### 6.2 What is built (under the same key, `processing.enable_eclipse_attitude`)

- **GPS III row** (`BLOCKIIIA`): the law of section 6.1 as a new shadow law `SmoothTurn`, applied at noon and at midnight alike. With the key on, the block is no longer excluded in the shadow.
  - **Stateless:** sign(s_y0) is taken as the sign of s_y at the epoch. s_y = -sin beta changes by less than 0.01 deg in a turn, so the two differ only for a turn in which beta changes sign; with beta = 0 the sign follows the code's convention (the + side of beta, s_y negative).
  - **Conventions checked numerically** (unit cases, not by reading):
    - the law equals the nominal yaw on the region's edges;
    - it is symmetric about midnight and noon;
    - its peak rate lies between 0.08 and 0.095 deg/s at beta 0.4, 3.3 and 5.7 deg.
  - III-F has no source and stays excluded.
- **The simulator's truth follows the laws.** A recipe key `corrections.eclipse_attitude` (bool, default false) sets the provider's own noon-turn and eclipse keys, so the truth's satellite antenna offset follows the laws through `Antenna`. The truth wind-up is passed the same turn law (`Antenna::satelliteTurnLaw`). Off, the simulator is unchanged.

### 6.3 Readings

- **Bound per block that needs no yaw law** (from `data/static/atx/igs20.atx`). The largest range error that differs between stations, for a yaw error of 180, 30 and 10 deg, against half a narrow-lane cycle (53 mm) and the held-link monitor's 30 mm:
  - horizontal offset h, PCO displacement 2 h sin(delta / 2);
  - per station at most that times sin(eta_max), eta_max the largest nadir angle for a station above the 15 deg mask;
  - between two stations twice that.
- **The common part, measured.** G08 on day 147, model on against nominal yaw: the change in its clock, phase biases and slant ionosphere through the shadow against the predicted wind-up change.
- **Closing line per block:** kept with any law, or the law must be right.
- **Model-truth simulator fixture.** 6 h 40 min, the 60 stations and SZZ000SIM of `simnet60_quiet_col_24h`, on D:, truth following the laws.
  - Readings: the model on, nominal yaw without exclusion, the exclusion on. For each: the truth audit, the integers of each shadow satellite's links through its shadow, and the E26 simulator starts.
  - The fixture's sun angle per shadow satellite.
  - Whether a fixture for a low sun-angle date can be made from what is on disk.
- **The E26 row `_rap_eca2_*`:** every block on its law, no exclusion.
  - The five day networks: `_rap_e26c0_n<doy>`'s file with the exclusion off and the key on.
  - The 85 fixing and 85 never-fixing starts, made from the E26 starts with the replay path on `eca2`, the key on and the exclusion off.
  - For the owner's table, the nominal-yaw starts of card GOR2 step 19 are completed on days 143 and 145.

### 6.4 Bars for that row against the control (exclusion on), fixed now

- **m1:** identical when the key is off (same build, the engine before the change, the 2 h simulator and day-145 arms; the toggle line excepted).
- **m2** (simulator, model-truth fixture, model on): 0 wrong held link-epochs, and every shadow satellite's links keep their integers through the shadow.
- **m3** (field): integers free of the frames on non-shadow links, 0 DIFFERENT beyond the frame artifact already described (each listed).
- **m4:** contradicted minutes per 1,000 held link-epochs on non-shadow links, not above the control's by more than 5 % on any day; the old count e2 still reported by the letter.
- **m5:** held share of hours 3 to 6, not below the control's on any day.
- **m6:** the 85 fixing starts against `agu3_re26c0lx`:
  - pooled settled not above 3.32 cm;
  - to 10 cm not above 41.5 min;
  - epochs with a hold not below 39.2 %;
  - every start worse by more than 0.3 cm listed with its cause;
  - hold-check flags not above 29 by the letter, each new flag with its position evidence.

### 6.5 The owner's table

Three columns: exclusion on, nominal yaw without exclusion, model without exclusion. Rows:
- simulator truth;
- held share;
- contradicted rate;
- the 85 starts pooled (median and mean), and per day;
- the SCRZ rows;
- per block, the lowest sun angle at which the model has been read on data.

### 6.6 Results (2026-12-01)

Tools and outputs:
- `runs_gps/_tools/yaw/`: `s21_make.py`, `driver_s21a.py`, `driver_s21t.py`, `driver_eca2.py`, `bounds.py`, `windup_g08.py`, `owner_table.py`, `beta_days.py`.
- The step-19 graders run with `S19_OFF` = `eca2` or `eca_t` (and `S19_CTL` for the simulator).
- Readings in `_tools/out/`: `step19_eca2_n<doy>.txt`, `step19_eca_t_{nom,mod}.txt`, `eca_owner_table.txt`, `eca_windup_g08_147.csv`, `eca2l/`, `ecl0l5/`.

**Build and checks.**
- **Engines:** `gnss_processor_eca1201c.exe` (sha256[:16] 8b608bba9f361219) and `gnss_simulator_eca1201c.exe`, from the branch with the GPS III law, the `Antenna::satelliteTurnLaw` accessor, `GnssConfig::setAttitudeLaws` and the simulator recipe key.
- **Unit cases:** 12 of 12 in `tests/test_eclipse_attitude.cpp`, three of them new for GPS III:
  - hand values from an independent copy of the paper's equations;
  - nominal on the region's edge and outside it, and at |beta| at or above 5.8 deg;
  - symmetric about midnight, equal at noon and midnight, with peak rates of 0.082 to 0.083 deg/s at beta 0.4, 3.3 and 5.7 deg.

  The attitude, wind-up and noon-turn suites: 81 of 81 pass.
- **Simulator self-test:** 99 of 99.
- **Full Debug suite:** 5,210 cases, 5,116 passed, 94 skipped, 0 failed.
- **m1 PASS.** Key absent, against gps1201, on the 2 h simulator arm and the 2 h day-145 arm: products (45,438 and 53,639 lines) and every trace identical; stdout differs only in the toggle line.
- **Data links for the fixture.** The simulator reads its products under its compiled project root, here the worktree. For the generation only, `data/2024-129` and `data/static/atx` of the worktree were junctions to `C:/GnssProcessor/data`. They were removed with `rmdir` afterwards (links only, the targets checked in place).

**GPS III row.** The law equals the nominal yaw on these field days. G23's sun angle at mid-span is -11.41, -12.00, -12.59, -13.18 and -13.76 deg on days 143 to 147, beyond the law's 5.8 deg. No GPS III satellite enters the turn region in hours 0 to 6 of these days: G21 has the smallest |beta|, 9.1 to 11.4 deg. The eca2 networks are byte-identical in products to the eca1 networks of section 5 on all five days.

**Bound per block that needs no yaw law** (`bounds.py`; ATX entries valid on 2026-05-25; eta_max = 13.40 deg for a station above 15 deg). Each cell is per station / between two stations, in mm:

| Block | Satellites | Horizontal offset (mm) | 180 deg | 30 deg | 10 deg | Closing line |
|---|---|---|---|---|---|---|
| IIR-M | 7 | 3 to 12 | 5.5 / 10.9 | 1.4 / 2.8 | 0.5 / 1.0 | kept with any law |
| IIR-B | 2 | 2 to 9 | 4.0 / 8.0 | 1.0 / 2.1 | 0.3 / 0.7 | kept with any law |
| IIR-A | 2 | 5 to 14 | 6.7 / 13.3 | 1.7 / 3.4 | 0.6 / 1.2 | kept with any law |
| IIIA | 10 | 61 to 72 | 33.4 / 66.8 | 8.6 / 17.3 | 2.9 / 5.8 | a law within about 50 deg is enough (see below) |
| IIF | 11 | 394 | 182.6 / 365.2 | 47.3 / 94.5 | 15.9 / 31.8 | needs the law right |

How the closing lines are decided:
- **IIR (every variant):** stays below 30 mm between stations at any yaw error.
- **GPS III:** the largest gap between the law and the nominal yaw is 79 deg at beta 0.05, 60 deg at 0.4, 44 deg at 1.0, 27 deg at 2.0, 14 deg at 3.3 and 3 deg at 5.0. That makes 43, 34, 25, 16, 8 and 2 mm between stations. So even the nominal yaw stays below half a narrow-lane cycle at every beta, and below the 30 mm monitor above about |beta| 0.7 deg.
- **IIF:** a 10 deg error already reaches 32 mm between stations.

**The common part, measured** (G08 on day 147, model against nominal yaw, `windup_g08.py`).
- **Predicted:** the wind-up change reaches 9.3 mm on L1, 11.9 mm on L2 and 5.2 mm in the ionosphere-free combination, common to the stations.
- **Measured:**
  - The mean slant ionosphere of G08 changes by up to 8.2 mm, following the yaw difference (correlation -0.99), and returns to within 0.1 mm outside the shadow.
  - Its clock moves by at most 1.0 mm (correlation -0.59).
  - Its phase biases move by at most 0.4 mm (L1C) and 0.5 mm (L2W).

The network carries the common wind-up change mostly in the per-link slant ionosphere, not in the satellite clock. The station-mean antenna-offset change (up to 6.8 mm on this span, step 4) overlaps it and is not separated here.

**Model-truth simulator fixture** (`D:/GnssProcessorSupport/fixtures/simnet60_eca_6h40`, recipe `simnet60_eca_6h40_recipe.json`, generation log beside it).
- **Recipe:** `config/sim/simnet60_quiet_col_24h.json` with `trajectory.n_epochs` 800 (00:00:30 to 06:40:00 of 2024 day 129) and `corrections.eclipse_attitude` true. 61 stations, exit 0.
- **Sun angles of its shadow satellites at mid-span:**
  - G25 (IIF) -0.97 deg and G26 (IIF) +2.21 deg;
  - G01 (IIR-M) -2.44 deg (above the IIR turn limit of 2.39 deg, so no midnight turn);
  - G12 (IIR-M) -4.99 deg; G16 (IIR-A) -5.57 deg; G20 (IIR-A) +13.84 deg.
- **GPS III:** G14 flies the smooth turn at its noon, 03:48 to 04:47 at beta -2.64 deg (not in the shadow).
- **Arms:** the simulator reference file with the fixture paths replaced (62 paths each, `s21_make.py`):

| Arm | Truth audit (held link-epochs) | Shadow satellites' holds through the shadow | E26 simulator start, fixing / never fixing (cm, min 60 to 180) |
|---|---|---|---|
| exclusion on, nominal yaw (`_rap_eca_t_exc`) | 216,001 right, 0 wrong | dropped at entry (the exclusion) | 6.37 / 6.57 |
| no exclusion, nominal yaw (`_rap_eca_t_nom`) | 223,837 right, **436 wrong**, 1 wrong decision | G25 released inside the shadow at S09000SIM (02:50) and S16000SIM (02:48); the wrong integer is S48000SIM G25, decided in the shadow at 02:53 and held to 06:30 | 2.23 / 3.09 |
| no exclusion, model on (`_rap_eca_t_mod`) | 224,782 right, 0 wrong, 0 wrong decisions | every hold kept until the satellite leaves the station's view; after exit, integers equal to those before entry (0 off a common shift) | 2.14 / 3.40 |

- **m2 PASS:** 0 wrong held link-epochs with the model, and every shadow satellite's links keep their integers through the shadow.
- **Integers:** with the model, e1 to e4 against the exclusion-on arm all pass, and G14's smooth noon turn holds with 0 wrong. With nominal yaw, e3 fails (+16.6, +23.0, -121.8, -16.9 mm).
- **What the fixture shows.** When the truth flies the laws, a nominal-yaw network holds a wrong IIF integer at beta -1 deg, and the model does not. It also shows that the truth path and the model use one law: the model arm on this fixture repeats card GOR2 step 19's exclusion-off arm on the nominal fixture (the same 224,782 held link-epochs and the same e3 and e4 values). That is consistency, not validity: the fixture's truth is the law itself.
- **A low sun-angle fixture from what is on disk:**
  - 2024 day 129 already is one for IIF (G25 -0.97, G26 +2.21 deg).
  - 2026 days 307 to 320 hold CODE rapid SP3, CLK, BIA and ERP and a broadcast file, with G03 and G10 (IIF) at +2.0 and +2.1 deg and G21 and G23 (GPS III) at +1.5 and +3.5 deg crossing the shadow on day 307. Those days have no GIM and no station observations on disk, so a fixture there needs another ionosphere background than the recipe's `gim`, and no field check is possible.
  - 2023 days 320 to 322 hold SP3 and CLK only (G25 +1.3, G26 -1.6, G14 +3.1 deg).

**The E26 row, every block on its law, no exclusion** (`_rap_eca2_n<doy>`, 85 + 85 starts `_rap_agu3_reca2l{x,f}_<doy>_<site>`; every run exit 0, every network 720 of 720 epochs). Against the control (exclusion on):

| Day | m3 non-shadow frames | m4 contradicted per 1,000 held (model / control, ratio) | e2 by the letter | m5 held share h3 to h6 (model / control) |
|---|---|---|---|---|
| 143 | PASS: only STHL00GBR G32 (55 epochs), the frame artifact of card GOR2 step 19 (raw integers equal; 0 DIFFERENT without the shadow satellites) | **FAIL** 3.378 / 3.158, 1.070 | FAIL 594.0 / 551.5 | PASS 87.80 / 87.18 |
| 144 | PASS | PASS 2.546 / 2.694, 0.945 | PASS | PASS 87.96 / 87.59 |
| 145 | PASS | PASS 2.369 / 2.362, 1.003 | FAIL 424.0 / 421.0 | PASS 86.96 / 86.55 |
| 146 | PASS | PASS 7.466 / 7.491, 0.997 | PASS | PASS 86.54 / 86.13 |
| 147 | PASS | PASS 4.098 / 4.798, 0.854 | PASS | PASS 87.23 / 86.97 |

m4's one failure is day 143: two holds with the same integers in both runs cross card HLA's threshold (LCK400IND G25, largest |z| 5.4 in both runs, fires in this run only; CPVG00CPV G24 fires 14 minutes earlier).

**m6, the 85 fixing starts against `agu3_re26c0lx`:**

| Quantity | Bar | Result |
|---|---|---|
| Pooled settled | at most 3.32 cm | 3.31 cm, **PASS** |
| Minutes to 10 cm | at most 41.5 | 41.8 (84 starts reach it, 82 at baseline), **FAIL** by the letter |
| Epochs with a hold | at least 39.2 % | 39.7 %, **PASS** |
| Hold-check flags | at most 29 | 33, **FAIL** by the letter |

- **Minutes to 10 cm, paired on the 82 starts reaching it in both sets:** 41.5 → 41.75 min, 12 sooner, 7 later. The largest delays are QUIN on day 143 (11.0 → 54.5) and ASCG on day 147 (39.5 → 71.5). The two extra starts that reach it are SCRZ on days 146 and 147 (41.5 and 74.5 min).
- **Starts worse by more than 0.3 cm, with cause:**

  | Start | Settled, baseline → model | Epochs with a hold | Nominal yaw | Cause |
  |---|---|---|---|---|
  | ASCG day 145 | 5.05 → 5.43 cm | 19.7 → 6.4 % | 5.16 cm | holds lost |
  | ASCG day 146 | 3.26 → 3.62 cm | 22.2 → 6.4 % | 3.96 cm | holds lost |
  | BADG day 146 | 3.98 → 4.79 cm | 33.1 → 5.3 % | 4.78 cm | holds lost; sees no shadow satellite |
  | WUH2 day 146 | 11.29 → 15.04 cm | 16.7 % unchanged | 15.04 cm | sees no shadow satellite |

  The three losses of holds are equal or close to those of nominal yaw, so they come from turning the exclusion off, not from the law. The user session reads them as decision flips (card ECU, the managing session's note). BADG and WUH2 see no shadow satellite: their change comes from the network's solution moving once the shadow satellites enter it.
- **The flags:**
  - Day 146, POHN00FSM: 28 flags against 29, the same pair (G20 - G06).
  - Day 144, ASCG: 5 new epochs on G24 - G32, narrow lane -1, hour 5. Neither satellite is a shadow satellite.
  - Position evidence for the 5 new flags: the start's settled error improves from 5.73 to 3.15 cm and its error in the shadow windows from 7.82 to 4.29 cm, so the position gives no sign of a wrong hold. Flagged, not judged.

**The owner's table** (`owner_table.py`, `out/eca_owner_table.txt`):

| Quantity | Exclusion on | Nominal yaw, no exclusion | Model, no exclusion |
|---|---|---|---|
| Simulator truth, model-truth fixture | 216,001 right, 0 wrong | 223,837 right, **436 wrong** | 224,782 right, 0 wrong |
| Held share h3 to h6, days 143 to 147 (%) | 87.18, 87.59, 86.55, 86.13, 86.97 | 87.81, 87.96, 86.93, 86.49, 87.23 | 87.80, 87.96, 86.96, 86.54, 87.23 |
| Contradicted per 1,000 held, non-shadow, days 143 to 147 | 3.16, 2.69, 2.36, 7.49, 4.80 | 3.38, 2.55, 2.37, 7.47, 4.09 | 3.38, 2.55, 2.37, 7.47, 4.10 |
| 85 fixing starts, settled median / mean (cm) | 3.32 / 5.45 | 3.17 / 4.35 | 3.31 / 4.39 |
| 85 never-fixing starts, median / mean (cm) | 3.44 / 5.70 | 3.45 / 4.66 | 3.46 / 4.66 |
| Minutes to 10 cm (reached) | 41.5 (82) | 41.8 (84) | 41.8 (84) |
| Epochs with a hold (median %) | 39.2 | 42.8 | 39.7 |
| Hold check, held / flagged | 53,023 / 29 | 55,381 / 33 | 53,769 / 33 |
| Day 143, median / mean (cm) | 2.59 / 3.64 | 2.57 / 3.29 | 2.61 / 3.55 |
| Day 144 | 2.40 / 5.16 | 2.40 / 4.18 | 2.38 / 4.18 |
| Day 145 | 2.94 / 4.90 | 2.95 / 4.57 | 2.96 / 4.59 |
| Day 146 | 4.17 / 7.17 | 4.78 / 5.56 | 4.79 / 5.55 |
| Day 147 | 3.35 / 6.37 | 3.35 / 4.16 | 3.31 / 4.10 |
| SCRZ day 143: settled (cm), to 10 cm (min) | 5.54, 73.5 | 2.57, 71.0 | 5.08, 71.0 |
| SCRZ day 144 | 22.63, 162.0 | 8.59, 131.0 | 8.63, 131.0 |
| SCRZ day 145 | 14.42, 157.5 | 8.88, 127.0 | 8.77, 119.0 |
| SCRZ day 146 | 37.29, not reached | 5.21, 41.5 | 5.08, 41.5 |
| SCRZ day 147 | 42.54, not reached | 4.26, 74.5 | 3.76, 74.5 |

Held shares are the mean of the four hourly shares. The nominal-yaw column is the step-19 runs, graded again here for m4 and m5 (`_rap_ecl0_n<doy>`); its starts on days 143 and 145 were completed here (`_rap_agu3_recl0l{x,f}_14{3,5}_<site>`, engine gps1201).

**Lowest sun angle at which the model has been read on data, per block:**
- **IIF:** field 5.25 deg (G08, day 147); simulator 0.97 deg (G25, model-truth fixture: consistency only).
- **IIR-M:** field 10.75 deg (G29), where the law equals the nominal; simulator 2.44 deg (G01, no turn) and 4.99 deg (G12). No IIR midnight turn has been flown on data.
- **IIR-A:** simulator 5.57 deg (G16).
- **GPS III:** field none active (G23 at 11.4 deg, where the law equals the nominal); simulator 2.64 deg (G14's noon turn, consistency only).

---

## 7. The author's ruling and what it asks of this card (2026-12-01)

**The ruling.** In the managing chat, 2026-12-01: "Very good decision on the satellite yaw/eclipse model. Default on!"

The managing session's reading: the model is armed in the GPS-only lineage through ledger rows and the generator, by the integration session on `int/2026-12-01`, on the managing session's word after step 21's row is read. The loader default stays off. The GPS + Galileo files receive the model at the GPS + Galileo resumption (a documented exception until then). This card arms nothing and edits no ledger row for the arming. Step 21's bars stay as written, now as the checks of the complete model before arming.

### 7.1 A declared row for every GPS block (the run-start table, `SatAttitude::blockAttitudeTable`, engine `gnss_processor_eca1201d.exe`, sha256[:16] 964ae821e855a466)

| Block (ATX type) | Satellites on the E26 days (igs20.atx, 2026-05-25) | Noon turn | Midnight turn and shadow | Source | Excluded in shadow |
|---|---|---|---|---|---|
| GPS IIR-A | 2 (G16, G22) | 0.20 deg/s with the noon key | mirror of the noon turn, 0.20 deg/s | Kouba (2009) | no: kept, the law models the shadow |
| GPS IIR-B | 2 (G02, G19) | 0.20 deg/s with the noon key | as IIR-A | Kouba (2009) | no: kept |
| GPS IIR-M | 7 (G05, G07, G12, G15, G17, G29, G31) | 0.20 deg/s with the noon key | as IIR-A | Kouba (2009) | no: kept |
| GPS IIF | 11 (G03, G06, G08, G09, G10, G24, G25, G26, G27, G30, G32) | 0.11 deg/s with the noon key | constant rate, nominal at shadow entry to nominal at exit | Dilssner (2010); Montenbruck et al. (2026) | no: kept |
| GPS IIIA (GPS III) | 10 (G01, G04, G11, G13, G14, G18, G20, G21, G23, G28) | smooth turn (eclipse key) | the same smooth turn, peak 0.08 to 0.09 deg/s | Montenbruck et al. (2026) | no: kept |
| GPS III-F | none in the constellation | nominal | none | no published law | yes: no shadow law |
| GPS IIA | none in the constellation | nominal | none | none here | yes: no shadow law |
| Galileo, GLONASS, BeiDou, QZSS | | nominal | none | none built | yes: no shadow law |

Every GPS satellite flying on the E26 days has a law, so with the key on the exclusion removes no GPS satellite. Day 145 with the exclusion on as armed and the key on (`_rap_ecaA_n145`) gives products byte-identical to `_rap_eca2_n145` (exclusion off, key on).

### 7.2 Galileo, today and what each block would need (no build)

**Today.** Every Galileo satellite flies the nominal yaw everywhere, for the PCO and the wind-up alike. With the key on and the exclusion on, a Galileo satellite in the Earth's shadow is still excluded (the "other systems" row). With the exclusion off, it flies the nominal yaw through the shadow.

**What is needed.** The Galileo IOV (GALILEO-1, 4 satellites, horizontal E1 offset 172 to 175 mm) and FOC (GALILEO-2, 29 satellites, 111 to 177 mm) satellites fly published modified yaw-steering laws, given in the European GNSS Service Centre's satellite metadata. Each smooths the Sun direction near the noon and the midnight at small beta, in or out of the shadow. Each would be one row of the same kind as the GPS III row (a `ShadowYaw` law with its source), checked against the metadata. With offsets of 11 to 18 cm, both blocks lie between GPS III and IIF in the bound of section 6.6: a 30 deg yaw error makes up to 43 mm between stations, so they need their laws.

### 7.3 What arming changes, and the simulator lineage

- **GPS-only field files** (`golden_field_gps_refound`, `golden_field_gps_n143..147_refound`; the noon turn is already armed there). With the key on and the exclusion on, the products become those of the eca2 row of section 6.6: no GPS satellite is dropped in the shadow (about 150 satellite-minutes a day return on days 143 to 147, card GOR2 step 18), and IIF, IIR and GPS III satellites fly their laws there.
- **GPS-only simulator file** (`golden_sim_gps_refound`, reference fixture `simnet60_quiet_col_24h`, whose truth flies the nominal yaw). The key on, exclusion on as armed (`_rap_eca_simlin_on`, 6 h): exit 0, 720 epochs, truth audit **224,000 right, 389 wrong**, 1 wrong decision. The wrong link is S48000SIM G25 (IIF, beta -0.97 deg), from 03:16 to the end. It is the mirror image of the nominal-yaw run on the model-truth fixture, which held 436 wrong on that link: at that sun angle a disagreement between the network's yaw and the truth's costs an integer either way.

  The simulator file therefore cannot take the key on the reference fixture. It needs one of two things:
  - a documented exception, as for the noon turn: "the reference fixture's truth flies the nominal yaw";
  - a fixture generated with `corrections.eclipse_attitude`, which the arms of section 6.6 show at 0 wrong.

### 7.4 Ledger text, ready to copy (for the integration session)

**`processing.enable_eclipse_attitude`.** Verdict RECOMMEND_SCOPED, golden true in the GPS-only field files. The note in three parts:
- **Date and words:** armed 2026-12-01 in the GPS-only field lineage at the author's decision: "Very good decision on the satellite yaw/eclipse model. Default on!".
- **What it does:** GPS Block IIR (Kouba 2009), IIF (Dilssner 2010; Montenbruck et al. 2026) and GPS III (Montenbruck et al. 2026) yaw through the noon, the midnight and the Earth shadow for the satellite PCO and the wind-up. With processing.exclude_eclipsing_satellites, the run-start table excludes only the blocks without a shadow law (III-F, IIA, other systems).
- **Verified by:**
  - card ECA sections 5 and 6.6: identity off; 12 unit cases; the full Debug suite;
  - the model-truth simulator: 0 wrong where nominal yaw holds 436 wrong;
  - the E26 row: pooled settled 3.31 cm, held share above the control on every day; m4 on day 143, minutes to 10 cm and the hold check missed by the letter, each also missed with nominal yaw;
  - the managing session's re-computation (basic).
- **To do:**
  - the IIF law near beta 0 against Dilssner (2010) and Kuang et al. (2017);
  - card ECA step 22 (2026 days 153 to 155, IIF near beta 0);
  - the simulator lineage: a documented exception until a model-truth fixture replaces the reference one (card ECA section 7.3: 389 wrong at G25, beta -0.97 deg);
  - the GPS + Galileo files at the resumption, with Galileo laws (section 7.2).

**Simulator file exception text:** "SIMULATOR TRUTH (card ECA section 7.3, 2026-12-01): the reference fixture's truth flies the nominal yaw; with the key on, the model and the truth disagree at IIF G25 (beta -0.97 deg) and the run holds 389 wrong link-epochs. Arm it with a fixture generated with corrections.eclipse_attitude."

**`processing.exclude_eclipsing_satellites`.** Verdict ARMED, value true. The note in three parts:
- **Date:** since 2026-12-01 (card ECA, the author's "Default on!" for the eclipse model).
- **What changes:** with processing.enable_eclipse_attitude on, the exclusion applies only to the blocks the run-start table marks "excluded in shadow" (no shadow law: GPS III-F, IIA, Galileo, GLONASS, BeiDou, QZSS). On the GPS-only lineage of 2026 every GPS block flying has a law, so no GPS satellite is excluded; with the eclipse key off it drops every eclipsing satellite as before.
- **Verified by:** card ECA section 5.1 (G29 kept through its shadow with the exclusion on) and section 7.1 (day 145 with the exclusion on and the key on, identical to the exclusion off).
- **To do:** the Galileo laws before the GPS + Galileo resumption.

### 7.5 Ready to arm

- **GPS-only field files: yes.** Their output becomes the eca2 row's, graded in section 6.6. Bars missed by the letter: m4 on day 143, minutes to 10 cm (41.8 against 41.5) and the hold check (33 flags against 29), with their causes there.
- **GPS-only simulator file: no** on the reference fixture (section 7.3). It needs the exception or a model-truth fixture.
- **Branch tip to merge:** the tip of `ref/eclipse-attitude-2026-12-01` at the commit that adds this section.

---

## 8. Step 22: the model at a low sun angle, 2026 days 153 to 155 (registered 2026-12-01, before any download or run)

**Order.** The managing session, round 6, with the author's word relayed for the download of these three days ("Yes, download", covering days 153 to 155 and nothing else). Since the ruling of section 7, step 22 checks the model after the decision.

### 8.1 Data (pending)

- **Scope:** days 153, 154, 155 only. The 55 network stations and 17 held-out receivers of the E26 days, and the products the GPS-only lineage reads (CODE MGX final SP3, CLK, BIA, ERP; the broadcast file).
- **Tool and placement:** `scripts/bootstrap_internal_data.py`, CDDIS, the date-first layout under `C:/GnssProcessor/data/` as for days 143 to 147.
- **Size:** a day of these 72 stations and the products is estimated at about 2 GB from day 145 (8.5 GB for 306 stations, 48 MB of products), so about 6 GB for the three days. C: holds 313 GB free.
- **Approval:** this session asks the owner directly in its own chat before fetching, since a download needs his approval in this chat.
- **To record:** file count, size, source, and every station of the 72 the archive lacks for a day (listed, never replaced silently). Downloaded files are data; nothing fetched is executed.

### 8.2 Expected geometry (from day 145's orbit planes, J2 node rate and a low-precision Sun; to be confirmed with the fetched orbits)

| Satellite | Block | beta, days 153 / 154 / 155 (deg) |
|---|---|---|
| G08 | IIF | -0.3 / +0.6 / +1.4 |
| G27 | IIF | -1.9 / -1.0 / -0.2 |
| G29 | IIR-M | -5.8 / -4.9 / -4.1 (above the IIR turn limit of 2.39 deg: no midnight turn) |
| G05 | IIR-M | about -18 (no shadow) |
| G10, G03 | IIF | about -16 to -17 (no shadow) |
| G23, G21 | GPS III | about -15 to -18 (no shadow, no turn) |

With the fetched orbits, per day and per satellite in the shadow, before the runs:
- block and sun angle;
- the times of the turns;
- the largest difference of the model's yaw from the nominal, in degrees and in mm of the station-dependent part (as section 5.3).

**Window.** On days 143 to 147, G08's shadow fell at 05:17 to 06:00 and G27's at 04:22 to 05:18, about 4 minutes earlier each day. On days 153 to 155 both are expected inside the users' 03:00 to 06:00. The standard window (network 00:00 to 06:00, users from 03:00) is kept unless the fetched orbits put the lowest-beta IIF turn outside it; any moved start will be stated, with its reason, before the runs.

### 8.3 Arms (engine `gnss_processor_eca1201d.exe`; copies of the GPS-only lineage with only the day, the window and the key under test changed)

- **(c) control:** the exclusion on as armed, key off.
- **(m) model:** key on, exclusion off.
- **(n) nominal:** key off, exclusion off.

Users in the E26 form: 17 receivers, cold from hour 3 for 3 h, 10 degree mask, fixing and never fixing, on each arm's products, with the arm's keys.

### 8.4 Bars (fixed now)

- **k1:** (m) against (c), frame-free integers (`gates/adopt_2026-11-23/manager_check/manager_integer_frames2.py`) on the links of satellites outside the shadow: 0 DIFFERENT; a frame artifact of the kind of card GOR2 step 19 is listed with its raw-integer check.
- **k2:** in (m), the post-fit phase of the IIF satellite's held links during its turn (RMS over stations, per epoch) stays inside the 95th percentile of the same statistic over the satellites outside the shadow in the same hour. The same reading in (n) is reported beside it, with no bar.
- **k3:** contradicted held minutes per 1,000 held link-epochs in (m) within 5 % of (c); hold-check flags reported.
- **k4:** held share of hours 3 to 6 in (m) not below (c) on any day.
- **k5:** the 51 fixing starts, (m) against (c):
  - pooled settled not worse by more than 0.2 cm;
  - time to 10 cm not later by more than 2 min;
  - share of epochs with a hold not lower by more than 2 points;
  - every start worse by more than 0.3 cm listed with its cause (shadow satellite in view or not).

  (n) against (m) reported, with no bar.

**If k2 fails** for an IIF satellite at a low sun angle, the IIF row of the table excludes the block below a sun angle taken from the data: the angle at which the turn's residual leaves the percentile, stated with the days it rests on. It is built behind the table, off unless the managing session confirms.

**Also reported, no bar:**
- slip flags per 1,000 link-epochs per day (these are new days);
- G23's sun angle on these days;
- one table for the owner: the three arms, median and mean, per day and pooled.

**Continued in card [ECA2](../../refound/ECA2_eclipse_attitude_low_beta_2026-12-01.md)** (2026-12-01): this file reached the 60 KB bar; step 22's download record, its pre-run geometry and its results are there.

## 2026-12-01: armed (task A3)

The author: "Default on!". Armed in the GPS-only field files with the IIF cut at 0.65 deg; the record and the sum row are in card ECA2 (this file is at the 60 KB bar).
