# ECA: GPS attitude through the Earth shadow and the midnight turn, per satellite block

**STATUS**

- **id:** ECA
- **topic:** network-vehicle
- **status:** open
- **summary:** Pre-registered 2026-12-01. A shadow-crossing and midnight-turn yaw model for GPS Block IIR and IIF beside the noon-turn model of card NTA, behind one key `processing.enable_eclipse_attitude` (default off, identical when off). With the key on, the eclipse exclusion (`processing.exclude_eclipsing_satellites`) drops only the satellites of a block with no shadow model, read from one table printed at run start. Read on the GPS-only E26 days 143 to 147 against card GOR2 step 19's runs.
- **dates in the text:** 2026-12-01
- **knobs / posture:** new `processing.enable_eclipse_attitude` (ledger UNVALIDATED); no lineage change, nothing armed.
- **code:** branch `ref/eclipse-attitude-2026-12-01` (from `ref/gps-only-lineage-2026-11-30` at df00ef1), worktree `D:/GnssProcessorSupport/worktrees/gps_yaw`.
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/` (tags `eca*`); tools and readings in `runs_gps/_tools/yaw/`.
- **source:** the managing session's order of 2026-12-01 04:55 (step 20), after card GOR2 step 19 left the IIF verdict undecided.

**Outcome.** Pre-registered; no result yet.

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
