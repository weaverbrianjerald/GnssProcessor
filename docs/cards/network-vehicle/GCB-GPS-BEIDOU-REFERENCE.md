# GCB: GPS + BeiDou in the reference setup (step 0: measure and plan)

**STATUS**

- **id:** GCB
- **topic:** network-vehicle
- **status:** open
- **summary:** Pre-registered 2026-11-22, before the step-0 runs, on the author's list of 2026-11-21 ("GPS+BeiDou. Same days, same configurations. Hopefully approach our excellent GPS+Galileo performance for network and user. Then the GPS+Galileo+BeiDou case after."), ordered by the managing session in the author's absence. Step 0 measures what stands between the reference setup (GPS + Galileo, integer fixing in network and user) and the same setup with GPS + BeiDou B1I/B3I: data and products of 2026 days 143 to 147 and 2024 days 129, 130, 132; the engine, read from the code; the simulator; a float baseline of four 2 h runs. It then fixes a staged plan with its readings (section 3), simulator first. No engine change in step 0.
- **dates:** 2026-11-22 (pre-registered, before any run of this card); 2026-11-23 (step 0 graded; stages 2, 3 and 5).
- **knobs / posture:** step 0: none. Run arms are copies of `config/golden/golden_field_bds_refound.json` with only the systems, the day's run paths and the thread count changed. Section 3 names the keys of each later stage; each is default off, byte-identical when off and gets its ledger row in the commit that adds it.
- **code:** none in step 0; `85ef18e` (simulator BeiDou B1I/B3I, `network.sat_gf_bds_tgd1`, the missing-priority loader warning). Branch `net/gps-beidou-2026-11-22` (worktree `D:/GnssProcessorSupport/worktrees/gps_beidou`, from main `33c5fef`).
- **run dirs:** `D:/GnssProcessorSupport/runs_bds/` (`RAPID_RUNS_ROOT`): smokes `_rap_bds0_{gec,gc}_{f129,n145}_smk`, 2 h arms `_rap_bds0_{gec,gc}_{f129,n145}_2`; engine `gnss_processor_bds0.exe`, a copy of `gnss_processor_int1122.exe` (sha256 `a0fadbb1564612b9…`, the Release build of `1bb4964`; `1bb4964..33c5fef` changes configuration, ledger and documents only). Tools, inventory and grades: `D:/GnssProcessorSupport/gates/gps_beidou/`; report `REPORT_0.md` there. Stages 2, 3 and 5: `_rap_gcb2_*`, `_rap_gcb3_*`, `_rap_gcb5_*`, engine `gnss_processor_gcb1.exe` (Release of `85ef18e`); fixture `runs/simnet60_quiet_col_24h_bds` (C:).
- **source:** the author's list of 2026-11-21 and the managing session's order of 2026-11-22; closed cards [BDS](../../record/refound/BDS_beidou_third_constellation_2026-10-18.md), [BDSB](../../record/refound/BDSB_beidou_continued_2026-10-19.md), [BDS305](../../record/refound/BDS305_beidou_305_stations_6h_2026-10-29.md), [BDG](../../record/refound/BDG_beidou_third_golden_2026-11-02.md).

**Outcome.** Open; stages 1, 2, 3 and 5 done, stage 4 waits for the managing session's word. The BeiDou fixture (`runs/simnet60_quiet_col_24h_bds`, made by an SSE2 simulator) reproduces the current fixture record for record and the adopted 6 h baseline exactly. With BeiDou floating in the reference setup (stage 3) the GPS integers stay right (0 wrong) and their held share within 0.2 points of GPS + Galileo, but the built-in user holds no integer and is 2 to 12 cm worse. The TGD1 pin (`network.sat_gf_bds_tgd1`) puts the broadcast group delay on the wire within 0.002 ns. Step 0 found the ring fix forming no B1I/B3I chord and CODE's 2026 products limited to 30 BDS-3 satellites.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. Question

Can the reference setup of 2026-11-19 (eq34 chain as phase datum, ring-by-ring network integer fixing, the fixing
built-in user; `config/golden/golden_{field,sim}_refound.json`) run with GPS + BeiDou in place of GPS + Galileo, on the
same days and the same configuration, and how close does it come to GPS + Galileo at the network (held share) and at
the users (the built-in held-out user by hour, the outside receivers)? Then the same for GPS + Galileo + BeiDou.

Step 0 answers what stands in the way, measures a float baseline with what exists, and registers the stages.

## 2. Step 0: what stands between the reference setup and GPS + BeiDou

### 2.1 Data and products of the days

Read from the files under `C:/GnssProcessor/data/<YYYY-DOY>/` and `D:/GnssProcessorSupport/data_mday/<YYYY-DOY>/obs/`
(the 2024 multi-day observations), paths as `PathResolver` resolves them in internal mode. Network roster of each day:
the reference runs the baselines cite (2024 day 129: `config/golden/golden_field_refound.json`; days 130 and 132:
`runs_irm/_rap_n20_f{130,132}_6/arm.json`; 2026 days 143 to 147: `runs_nom/_rap_ad_n14x/arm.json`). Tool
`gates/gps_beidou/tools/bds_inventory.py`; per-station and per-satellite tables in
`gates/gps_beidou/inventory/BDS_INVENTORY.md`. Satellite blocks come from the ATX entry valid on the day
(`data/static/atx/igs20.atx`), not from the PRN number.

Tracking (B1I + B3I: C2I, L2I, C6I and L6I all present on a satellite at one epoch; whole day):

| day | network stations / with the four types / BeiDou satellites per epoch, median station / of which with a precise orbit | census receivers present / with the four types | built-in user WTZZ00DEU, satellites per epoch (with orbit) |
| --- | --- | --- | --- |
| 2024-129 | 58 / 48 / 15.4 / 13.1 | 16 / 10 | 13.4 (11.6) |
| 2024-130 | 58 / 48 / 15.4 / 13.0 | 16 / 10 | 13.6 (11.9) |
| 2024-132 | 56 / 46 / 15.5 / 13.3 | 16 / 10 | 13.6 (11.9) |
| 2026-143 | 55 / 50 / 12.6 / 10.6 | 15 / 11 | 12.8 (10.3) |
| 2026-144 | 55 / 50 / 12.7 / 10.6 | 15 / 11 | 12.9 (10.4) |
| 2026-145 | 55 / 50 / 12.6 / 10.6 | 15 / 11 | 12.7 (10.2) |
| 2026-146 | 55 / 50 / 12.6 / 10.5 | 15 / 11 | 12.7 (10.1) |
| 2026-147 | 55 / 50 / 12.8 / 10.7 | 15 / 11 | 13.0 (10.4) |

- Network stations without the four types. 2024: CHUR00CAN, HKSL00HKG, KOKV00USA, MAJU00MHL, SCTB00ATA, STJO00CAN,
  SVTL00RUS, SYOG00ATA, VOIM00MDG, WARK00NZL (MAJU, SCTB and WARK track B1I with B2I or B2a, HKSL tracks B1I under the
  RINEX 3.02 label C1I with B2I, the others no BeiDou). 2026: CHUR00CAN, HKSL00HKG, KOKV00USA, STJO00CAN, SVTL00RUS.
  Every station with the four types has four or more such satellites at 90 % of epochs or more, except BSHM00ISR
  (2024 days 130 and 132) and KIT300UZB (2026 day 143).
- Census receivers. ANMG00MYS has no file on any 2026 day (searched `data/2026-14x/obs` and
  `data_mday/2026-14x/obs`). Without the pair: ANMG (B1I with B2I), BADG, BAKE and UTQI (no BeiDou), CHTI (2024 only:
  B1I without B3I) and SCRZ (B1I with B2I). A GPS + BeiDou census therefore has 10 receivers in 2024 and 11 in 2026;
  the others are users of the stream without BeiDou (the ARHT00ATA trap of card BDSB).
- B1C + B2a declared in the header: 41 of 58 network stations in 2024, 44 of 55 in 2026 (body not counted).
- **The PRN numbers moved between 2024 and 2026.** On the 2026 days, by the ATX entries valid on the day and confirmed
  by the broadcast group delays (TGD1 of 2026 C02 is 47.3 ns, of 2024 C60 47.4 ns; 2026 C09 equals 2024 C13 in both
  TGD1 and TGD2): C01 to C04 are BDS-3 GEO (2024 C62, C60, C61, C59), C06 to C08 BDS-3 IGSO (2024 C38 to C40), C11 to
  C14 BDS-3 MEO, C31 and C38 to C40 BDS-3 MEO; C09 and C10 (2024 C13 and C16) are the only BDS-2 satellites left. The
  tracking shares agree (at the stations that see them: GEO 0.89 to 1.00 of the day, IGSO 0.51 to 0.54, MEO 0.31 to
  0.38). A rule that reads orbit type or generation from the PRN number is wrong on the 2026 days.

Products (COD MGX final, the internal-mode set):

| days | SP3 orbit and CLK clock | tracked but without orbit | OSB BeiDou satellite biases | broadcast navigation (RINEX 3.04, D1/D2) |
| --- | --- | --- | --- | --- |
| 2024-129, 130, 132 | 38: BDS-2 IGSO 7, BDS-2 MEO 3, BDS-3 MEO 25, BDS-3 IGSO 3 | every GEO (BDS-2 C01 to C05; BDS-3 C59, C60, C62), C50, C56 to C58 | C2I and C6I code on all 38; no BeiDou phase bias; clock reference C2I/C6I | 47 to 49 satellites with TGD1 and TGD2 |
| 2026-143 to 147 | 30: BDS-3 MEO 27, BDS-3 IGSO 3 | every GEO (C01 to C04), both BDS-2 (C09, C10), C56, C58 | B1C and B2a only (C1P, C1X, C5P, C5X, L1D, L1P, L1X, L5P, L5X), no B1I or B3I bias of any kind; clock reference C1P/C5P | 37 to 38 satellites with TGD1 and TGD2 |

What is missing and would need a download (nothing was downloaded):

1. For 2026, a precise product with BDS-2 (C09, C10) and the GEO satellites, if they are wanted (CODE's 2026 MGX
   final carries neither). Without one the 2026 GPS + BeiDou network has 30 BeiDou satellites, about 10.6 per epoch at
   the median station (12.6 tracked).
2. For 2026, the CLK clocks refer to the B1C/B2a ionosphere-free combination. The network reads the CLK clock as its a
   priori (`src/core/corrections/GnssCorrections.cpp:163`) and emits a correction to it; the built-in user reads the
   same CLK. The difference to a B1I/B3I reference is a constant per satellite (the B1C, B2a, B1I, B3I code biases)
   that the free satellite clock and the code-bias datum absorb. The 2 h run on day 145 (section 4) is the check.
3. Neither year has a BeiDou phase bias in the OSB file. Nothing on the self-contained network path applies OSB values
   (`enable_code_phase_bias` false; a missing B1I/B3I code bias zeroes only the slant-ionosphere seed,
   `src/core/network/assembly/LocalBirth.cpp:99-118`); an external check of a BeiDou phase bias has no reference.
4. For B1C/B2a (not this card's pair), the broadcast group delays TGD_B1Cp and TGD_B2ap are in the CNAV1/CNAV2
   messages, which a RINEX 3.04 navigation file does not carry; a RINEX 4 file would be needed for a self-contained
   group-delay pin. B1I/B3I is the pair whose broadcast group delay the files on disk carry.

### 2.2 The engine today

Read at `33c5fef` (a survey of the code, every cited line re-read before this card was written).

| item | state for GPS + BeiDou B1I/B3I | evidence |
| --- | --- | --- |
| BeiDou as a constellation (frequencies, band roles, BDT time) | present | `include/common/GnssIdentity.hpp:182-185`, `include/common/Constants.hpp:185-200`, `src/core/products/LiveEphemerisStore.cpp:29-38` |
| the float BeiDou line (`golden_field_bds_refound`) | present, float only: frozen `golden_field_rf0hv18` plus BeiDou, priorities `C2I L2I C6I L6I`, `network.second_band_admission` (a station's BeiDou is withheld while it has one band; its other systems stay) | `config/golden/golden_field_bds_refound.json`, `src/core/network/assembly/SecondBandAdmission.cpp:133-200` |
| eq34 chain, pair family | present, untested with BeiDou: a constellation with exactly two phase signals on different band digits forms one pair family, so L2I/L6I pair without configuration | `src/core/network/solve/ChainDatum.cpp:556-575`; rounding wavelength from the digit, `ChainDatum.cpp:512-534` |
| ring fix, BeiDou pair | absent as configured. `"C:L2I/L6I"` parses (`src/core/config/GnssConfigLoadNetwork.cpp:1613-1631`), but the chord table pairs only band-1 signals with the lowest other band (`src/core/network/solve/ChainChordTable.cpp:47-56`), and B1I is band 2: no BeiDou chord forms unless `network.ring_fix.form_configured_pairs` is on (`src/core/network/ar/RingFixSeams.cpp:276-282`; ledger UNVALIDATED, built for third bands). The odds gate needs only lambda2 > lambda1 (0.192 m, 0.236 m). The posture row requires exactly the G/E pair list (`src/core/config/GnssConfigNetworkPosture.cpp:415-421`), so the generator refuses a reference file with a BeiDou pair until the ledger row changes | as listed |
| ring fix, near-null guard and monitor | Galileo E1/E5a only (`RingFixSeams.cpp:57-67`); for B1I/B3I the step the ionosphere-free phase does not see is (13, 16): 0.74 mm ionosphere-free, 1.285 m geometry-free, three wide-lane cycles of 1.025 m (Galileo's (3, 4) is one cycle); arithmetic in `gates/gps_beidou/near_null_pairs.txt` | as listed |
| truth audit | present and constellation-blind (station, satellite, signal strings) | `RingFixSeams.cpp:148-186`, `src/core/network/ar/RingFix.cpp:1346-1373` |
| settled flags and the fixing user | present, blocked: the stream stamps signal_integer 0 on every family the ring fix does not hold (`RingFix.cpp:85-101`), `network.require_signal_integer_for_ar` vetoes those biases at the user, and `unsettled_steps_unheld` steps their counters at every emission. The user's resolver itself is frequency-generic (its comment at `src/core/filter/AmbiguityResolver.cpp:2080-2100` carries the B1I/B3I ratio). BeiDou is fixed at the user only once a BeiDou pair holds in the network | as listed |
| satellite GF code-bias pin at broadcast T_GD | absent for B1I/B3I: outside Galileo the latched group delay describes a (digit 1, digit 2) pair only, so (C2I, C6I) gets a zero target (`src/core/network/solve/Sbasis.cpp:83-98`). TGD1 is parsed (`src/core/products/RinexNavParser.cpp:150-153, 211-242`), but TGD1 is B1I against a B3I-referenced clock and needs its own conversion. Latent: a (B1C, B1I) pair would be described by TGD1 wrongly | as listed |
| `processing.signal_priorities` | present in the BeiDou file (the built-in user copies the configuration, `GnssConfigLoadNetwork.cpp:13994`); the trap stays: a constellation without a list is skipped without a word on one path (`src/core/model/PppModel.cpp:567-568`) and with a per-satellite log line on another (`PppModel.cpp:1840-1844`); the loader stops for GLONASS and warns for Galileo (`GnssConfigLoadNetwork.cpp:4639, 4715`), not for BeiDou | as listed |
| `network.phase_families` | present, untested: entries keyed by constellation letter with same-digit renames; no B1I/B3I X variant occurs in the files (card BDS section 2), so none is needed. No BDS-2 / BDS-3 split exists anywhere | `GnssConfigLoadNetwork.cpp:1553-1569` |
| `network.disc_step_class_pairs` | a list; the reference files name G and E families only | `GnssConfigLoadNetwork.cpp:2981-2990` |
| orbit type (GEO / IGSO / MEO) | by PRN: C01 to C05, C59, C60 orbit-normal (`src/core/model/SatAttitude.cpp:37-41`), used for the PCO frame and the wind-up; misses C61, C62. No code reads the ATX block type. Inert on these days: no GEO has a precise orbit | as listed |
| BeiDou attitude | yaw steering by default; `processing.enable_orbit_normal_attitude` (off) applies beta < 4 degrees to every BeiDou satellite (`SatAttitude.cpp:105-112`), the wind-up ignores it; open item since card BDG (IGSO planes near the Sun from about 2024 day 137) | as listed |
| GEO broadcast orbit rotation | absent (`LiveEphemerisStore.cpp:372-375`); inert while the precise orbit is used and has no GEO | as listed |
| BDS-2 satellite-induced code bias (elevation-dependent) | absent (no correction in the code). Measured in section 4: on 2024 day 129, BDS-2 C2I post-fit 415 to 498 mm against 271 mm for BDS-3 MEO. No BDS-2 satellite has an orbit on the 2026 days | `gates/gps_beidou/grades/srn_b6_2h.txt` |
| receiver antenna | C2 maps to ATX C02, C6 to C06, GPS fallback C02 to G01 and C06 to G02 | `src/core/model/Antenna.cpp:88-92, 183-189` |
| broadcast-clock a priori (`network.apriori_source sp3_brdc_clock`) | refuses any system but GPS and Galileo; matters for the broadcast-clock work | `src/core/network/driver/ApplicationNetworkSetup.cpp:582-590` |
| generic, no change needed | clock anchor and datum, code pin, code-bias gap response, wire fill (`n3c_wire_per_signal`), SSR signal table | `src/core/realtime/RealTimeEngineCodeBiasGap.cpp:142-149`, `src/core/rtcm/RtcmSignalMap.cpp:106-111` |
| graders | GPS / Galileo only: `scripts/grading/network_hourly.py` (held-share rows GPS and Galileo), `scripts/grading/truth.py` (`cover`, `classes` Galileo only; the run-end audit line is the sum over all families) | as listed |

Products the network reads for BeiDou: SP3 (a satellite without an orbit is dropped), CLK (a priori clock), the
navigation file (the group-delay latch, zero for B1I/B3I today), ATX. The BIA header's clock reference (C1P/C5P on the
2026 days) sets the pin bands of `src/core/network/assembly/ExtraBandScope.cpp:22-55`, read only by settings that are
off and by counters; the day-145 run confirms.

### 2.3 The simulator

The fixture `runs/simnet60_quiet_col_24h` (recipe `config/sim/simnet60_quiet_col_24h.json`, written by
`scripts/clock_level/sfr_calib.py recipe`) is 2024 day 129 on CODE's products, 61 stations, 30 s, no events. The
simulator takes orbits and clocks from the SP3 and CLK files, which carry 38 BeiDou satellites that day (no GEO);
antenna and wind-up already map `C` to BeiDou (`src/sim/EphemerisProvider.cpp:355-362, 396-403`). What is GPS/Galileo
only: the signal plan (`src/sim/main.cpp:1668-1683`), one GPS-Galileo inter-system bias (`main.cpp:1642`), the
internal position check with one bias (`main.cpp:489-544`), a failure without Galileo (`main.cpp:3201-3204`), the
satellites accepted by scripted slips and clock steps (`src/sim/SimConfig.cpp:570-586, 614-624, 874-877`), the
visibility and clock columns of the truth files. Ambiguity draws are keyed by system letter, PRN, band and station
(`include/sim/AmbiguityDraw.hpp:97-108`), so BeiDou integers come out independent and GPS/Galileo integers unchanged;
the white noise, multipath and phase-colour generators draw from one stream in satellite order
(`main.cpp:2513-2535`, `include/sim/PhaseColour.hpp:213`), so BeiDou needs streams of its own or every GPS and Galileo
draw changes.

Estimate: 250 to 400 lines of C++ with Doxygen in `src/sim/main.cpp` and `SimConfig`, one test file, about 100 lines
of Python (receiver biases in `scripts/simnet_make_roster.py`, the recipe); about 30 to 35 s per station, about 6
minutes with 8 station runs in parallel, about 3 GB. The simulator cannot test: GEO satellites (none in the product),
the BDS-2 elevation-dependent code bias, attitude and antenna-offset errors (it uses the processor's models), orbit and
clock product errors, real BeiDou phase biases, the BDT path of broadcast and real-time data.

## 3. The plan (readings fixed 2026-11-22, before any run of this card)

Common to every stage: Release engine through the run gate, runs under `D:/GnssProcessorSupport/runs_bds`; every new
key default off, byte-identical when off (shown by a same-build 2 h pair on both reference files, products and every
trace), with its ledger row in the commit that adds it; a stage starts on the managing session's order. "GE" below is
the reference file as it is (GPS + Galileo) on the same engine and data; "GC" the stage's GPS + BeiDou arm; "GEC" the
three systems. Simulator grades start at 00:30:15 (`start_offset_hours` 0.504167); hour 1 is ignition. A stage's
readings may be revised only by a dated note in this card before that stage's first run.

### Stage 1: graders count BeiDou (tooling, no engine change)

`scripts/grading/network_hourly.py` gains a held-share row per constellation and family read from the configured
pairs (a BeiDou row `C:L2I/L6I`), `scripts/grading/truth.py runend` a split of the truth audit by constellation from
the ring-fix trace, the census tools a site list for GPS + BeiDou users (the 10 / 11 receivers of section 2.1) and a
list of users without BeiDou.
- **R1.1** The legacy views print byte for byte what they print today on the frozen fixtures (`--selftest` PASS).
- **R1.2** On `_rap_a22h_s_6` the per-constellation truth split sums to the run-end line (406,237 right, 0 wrong).
- Cost: no engine run. Parallel to everything below.

### Stage 2: a simulator fixture with BeiDou

`SimConfig` keys, all default off: `signals.beidou` (C2I/L2I and C6I/L6I on every BeiDou satellite with an orbit),
`biases.isb_gps_bds_m`, `multipath.code_amp_bds_b1i_m`, `multipath.code_amp_bds_b3i_m`, synthetic OSB amplitudes for
the four BeiDou types; BeiDou on random streams of its own; the internal position check with one bias per system; the
Galileo-required check replaced by one per armed system; scripted events accept `C` satellites. One fixture with all
three systems, `simnet60_quiet_col_24h_bds` (2024 day 129, the recipe of the current fixture plus `signals.beidou`):
GPS + BeiDou is selected in the processor by `processing.active_systems`, so one fixture serves stages 3, 4 and 7.
- **R2.1** `gnss_simulator_selftest` all pass, with a new test that fails without the change.
- **R2.2** With `signals.beidou` off, three rebuilt stations are byte-identical to the current fixture's files.
- **R2.3** In the new fixture every G and E observation record of all 61 files equals the current fixture's; the
  headers differ only in the BeiDou type line and its count.
- **R2.4** The reference simulator file on the new fixture, systems unchanged (GPS + Galileo), 2 h: products and
  every trace identical to the same engine on the current fixture.
- **R2.5** BeiDou visibility: every station sees 5 or more BeiDou satellites at every epoch; reported per station.
- Cost: one build (Debug suite and Release), the fixture about 6 to 35 minutes, about 3 GB (location: C:, as the
  current fixture, since the configurations read it from there; or D: with a junction, the managing session's call).

### Stage 3: GPS + BeiDou with BeiDou floating, on the simulator

Arm: the reference simulator file with `processing.active_systems` `["GPS","BeiDou"]`,
`processing.signal_priorities.BeiDou` `["C2I","L2I","C6I","L6I"]`, `network.second_band_admission` true, truth root
the new fixture; ring-fix pairs unchanged (GPS only holds). Tests the chain with a BeiDou pair family (generic code,
never run) and the float BeiDou inside the reference setup. No new key. Control: the reference file on the new fixture
(GE), same engine. 6 h each.
- **R3.1** Exit 0, every epoch emitted, none withheld.
- **R3.2** GPS truth audit: 0 wrong held link-epochs, 0 wrong decisions; GPS held share from hour 3 within 3 points
  of GE.
- **R3.3** BeiDou satellite clocks against truth, between satellites (datum-free): RMS by hour reported; the chain's
  BeiDou family appears in its trace with no rank failure.
- **R3.4** SZZ000SIM by hour reported against GE; no bar (BeiDou cannot be fixed in this stage).
- Cost: two 6 h simulator runs, one ticket.

### Stage 4: the BeiDou ring-fix pair, on the simulator

Arm: stage 3 plus `network.ring_fix.pairs` with `"C:L2I/L6I"`, `network.ring_fix.form_configured_pairs` true and
`network.disc_step_class_pairs` with `"C:L2I/L6I"`. Keys: none new; the ledger rows of `network.ring_fix.pairs` and
the posture row (`GnssConfigNetworkPosture.cpp:415-421`) take a BeiDou list under a `has_bds` regime, and
`form_configured_pairs` gets its first verdict from this stage. If the ring fix needs a code change for B1I/B3I (a
threshold in cycles of the 1.025 m wide lane, a band-1 assumption), it is a new key, default off. Control: GE on the
same fixture. 6 h each, then the same pair from a second fixture seed if R4.1 passes.
- **R4.1** BeiDou truth audit (stage 1's split): 0 wrong held link-epochs and 0 wrong decisions; GPS the same.
- **R4.2** BeiDou held share, hours 3 to 6: 80 % or more (GE simulator: 89 to 92 %).
- **R4.3** SZZ000SIM, hours 3 to 6, median 3D: within +10 mm of GE on the same fixture, hour by hour; BeiDou
  satellites fixed at the user (count reported).
- **R4.4** Run-end counters of the BeiDou family non-zero (chords formed, decisions, holds): zero is inert wiring.
- Cost: two to four 6 h simulator runs.

### Stage 5: the group-delay pin for B1I/B3I (code, parallel to stages 3 and 4)

New key, default off (proposed `network.sbasis_bds_tgd`): the (C2I, C6I) satellite GF code-bias target from the
broadcast TGD1 with the B3I clock convention, in `NetworkSbasis::satGfBroadcastTarget` (`Sbasis.cpp`), with a unit
test of the conversion and the latent (B1C, B1I) case refused. The pin is a datum choice: estimable quantities do not
move, the wire's BeiDou GF code bias does.
- **R5.1** Off: byte-identical on both reference files and on the BeiDou file (2 h).
- **R5.2** On, simulator stage-4 arm: user by hour within 1 mm of the arm without it; the wire's (C2I, C6I) GF bias
  per satellite equals the converted TGD1 within 0.01 ns at every emitted epoch.
- **R5.3** On, 2024 day 129 (2 h): the same equality; the day-129 BeiDou GF code bias with the pin against without
  it reported per satellite.
- Cost: one build; three 2 h runs.

### Stage 6: observed days of 2024 (development)

Arms: the reference field file with the stage-4 keys (and the stage-5 key if adopted), systems GPS + BeiDou, day 129
first at 2 h (development), then 6 h on days 129, 130 and 132 against GE on the same engine. The BDS-2 satellites stay
in (no code-bias correction); their post-fit rows are read apart.
- **R6.1** Exit 0, every epoch emitted, none withheld.
- **R6.2** BeiDou held share, hours 3 to 6: 70 % or more on each day (GE field day 129: GPS 80.7 to 84.0 %, Galileo
  81.3 to 86.7 %); BDS-2 and BDS-3 reported apart.
- **R6.3** WTZZ00DEU, hours 3 to 6, median 3D by hour: within +10 mm of GE on each day.
- **R6.4** Census of the 10 GPS + BeiDou receivers, hours 2 to 6, paired against GE (`gcensus.py`): median change
  +10 mm or less, no receiver worse by more than 30 mm.
- **R6.5** Users of the GC stream without BeiDou (GPS only, the six receivers without the pair and ARHT00ATA as a
  GPS-only user): median change against the GE stream within 1 mm.
- Cost: one 2 h pair, three 6 h pairs (about 20 to 40 minutes each), census replays light.

### Stage 7: the five days of May 2026

Arms: stage 6's GPS + BeiDou file moved to days 143 to 147 (the rosters of `runs_nom/_rap_ad_n14x`), 24 h each,
against GE 24 h on the same engine; 30 BeiDou satellites (section 2.1).
- **R7.1** to **R7.5** as R6.1 to R6.5 on each day, the census with the 11 receivers of 2026, hours 2 to 24.
- **R7.6** The two-run audit (`scripts/grading/two_run.py`) and the one-signed hold scan on the BeiDou family, counts
  reported per day.
- Cost: ten 24 h network runs (about 1.5 to 3 h each), a night set.

### Stage 8: GPS + Galileo + BeiDou

The stage-4 and stage-6 arms with all three systems: simulator 6 h, day 129 6 h, then the five days 24 h, each against
GE on the same engine.
- **R8.1** Every epoch emitted; GPS and Galileo held shares, hours 3 onward, within 2 points of GE; truth audit 0
  wrong on the simulator.
- **R8.2** WTZZ00DEU and SZZ000SIM, hours 3 onward: within +5 mm of GE.
- **R8.3** Census paired against GE: median change 0 mm or better; users without BeiDou within 1 mm.
- Cost: about twice GE per epoch (section 4); the five days are a night set.

### What runs beside the all-signals item

Stages 1, 2 and 5 touch graders, the simulator and the group-delay pin only, and can run beside the next item on the
author's list (all signals). Shared with it: the simulator's signal plan (stage 2 can carry an optional B1C/B2a plan
for that item), the configured-family chord table (`form_configured_pairs`, built for third bands), the ATX block type
as a typed identity (needed by a BDS-2 / BDS-3 split, the stochastic table by generation, and any GEO handling after
the PRN reassignment), and the loader warning for a constellation without signal priorities. Stages 6 to 8 share run
nights with it.

## 2026-11-22 (evening): the managing session's decisions, before any run of stages 1 to 8

Decided by the managing session in the author's absence, on the author's words of that evening ("Proceed with your
decisions in my absence."). Builds stay on this card's branch with keys default off; nothing is merged or pushed;
arming is decided after the readings.

- **(a) Satellites.** The products on disk are accepted: 38 BeiDou satellites in 2024, 30 BDS-3 satellites in 2026,
  no GEO. No download. A product with BDS-2 and GEO for 2026 stays a later option for the author.
- **(b) Fixture location.** `simnet60_quiet_col_24h_bds` goes on C: beside the current fixture
  (`C:/GnssProcessor/runs/`), no junction.
- **(c) Order.** Stage 1 now (no gate); stage 2 next (simulator code, self-test, the fixture); stage 5's code written
  while tickets wait, its runs after stage 2; stage 3 as soon as the fixture passes R2.1 to R2.5. Stage 4 starts on
  the managing session's word after it has read stage 3.

Conditions added to the plan:

1. **Before stage 4**, this card states how the near-null monitor covers B1I/B3I (the guard and the monitor take
   Galileo E1/E5a chords only, `RingFixSeams.cpp:57-67`; the B1I/B3I step the ionosphere-free phase does not see is
   (13, 16), 0.74 mm). No BeiDou integer is held on the simulator without that answer.
2. **The satellite's block type** is declared once, by the stochastic-table work (card STT, branch
   `feat/stochastic-table-step1-2026-11-22`: the generation read from the satellite antenna entry that
   `Antenna::selectSatelliteEntry` picks inside its validity window). This card declares no second one. What it needs
   from that identity: (i) every BeiDou ATX type of the days mapped, including the `-CAST` / `-SECM` variants and the
   test satellites (`BEIDOU-3SI`, `BEIDOU-3SM`); (ii) the orbit class (GEO, IGSO, MEO) beside the generation, so that
   the PRN list of `SatAttitude::usesLegacyOrbitNormal` (`SatAttitude.cpp:37-41`) can read it; (iii) the lookup by
   epoch, since the PRNs were reassigned between 2024 and 2026; (iv) a satellite without an entry reported, not
   classed. At the time of writing that branch carries the design (card STT, design note) and no code.
3. **The loader warning** for a constellation in `processing.active_systems` without a `processing.signal_priorities`
   list is part of stage 3, as a change of its own with its test: a missing BeiDou list fails loudly or warns, never
   drops silently.

Note to the section above (2026-11-22): no function named `Antenna::selectSatelliteEntry` exists at `33c5fef`; the
satellite antenna entry is selected inline with its validity window in `src/core/model/Antenna.cpp:645-700` (the lines
card STT's design note cites). The name is the one card STT's step 1 is to give that selection.

## Results, 2026-11-22: stage 1 (graders count BeiDou)

Commit: the one that adds this section. No engine run.

- `scripts/grading/truth.py runend --view split`: the truth audit by constellation. Held link-epochs right and wrong
  from the held rows of `logs/network_ring_fix.csv` (column `audit`; a held link the epoch did not observe is counted
  by the engine as without a true integer and has no row); decisions right, WRONG and without truth from the RINGFIX
  `hold` events of `logs/network_events.csv` (the `truth=` token; `would_hold` events are not decisions). The sums are
  checked against the run-end line. New fixture `scripts/grading/fixtures/g7b_truth_split.json` (GPS, Galileo and
  BeiDou rows, one BeiDou row wrong, one `would_hold` and one refused row ignored).
- `scripts/grading/network_hourly.py compare --families`: after the fixed GPS and Galileo rows, one row per pair family
  found in either run (`C:L2I/L6I` among them); without the flag the printout is unchanged. The exact table already
  prints one row per family found in the trace.
- `scripts/clock_level/gcb_site_lists.py`: the 16 census sites split by the header rule of section 2.1;
  `site_list_gcb_bds.json` (2024 day 129: QUIN, HARB, POHN, DAV1, STPM, ASCG, CEDU, KOKB, ARHT, WUH2) and
  `site_list_gcb_nobds.json` (CHTI, SCRZ, ANMG, BADG, UTQI, BAKE), read by `gcensus.py --sites FILE`; `names --year 2026
  --doy 145` prints the 2026 lists (with the pair: the 2024 ten and CHTI; without: SCRZ, BADG, UTQI, BAKE; absent: ANMG).

Readings:

| reading | result |
| --- | --- |
| R1.1 legacy views unchanged | PASS: `truth.py --selftest` PASS with the 5 frozen cases matching; `network_hourly.py --selftest` PASS with the 6 frozen cases matching (the exact compare among them, unchanged without `--families`) |
| R1.2 split sums to the run-end line on `runs_irm/_rap_a22h_s_6` | PASS: Galileo 181,765 right, 0 wrong, 681 decisions right; GPS 224,472 right, 0 wrong, 947 decisions right; sums 406,237, 0, 0 equal to the run-end line (`gates/gps_beidou/grades/stage1_R1_2_a22h_s_6.txt`) |

## 2026-11-22 (late): the block-type identity on the stochastic-table branch, read against the four needs

The managing session's word: the stochastic-table code is on `feat/stochastic-table-step1-dev` (worktree
`D:/GnssProcessorSupport/worktrees/stt_step1_dev`), read there at `892b999`. It declares
`SatGeneration` (`include/common/GnssIdentity.hpp`: the block field of the satellite's antenna type, the field
between the first and second underscore of "PRN_BLOCK_SVN") and the pure selection
`Antenna::selectSatelliteEntry(antennas, satellite, time)` (`include/model/Antenna.hpp`), the one owner of the
validity-window rule. Against the four needs of condition 2 above:

| need | met by `892b999` |
| --- | --- |
| (i) every BeiDou ATX type of the days | yes: the raw block field, so "BEIDOU-3M-CAST", "BEIDOU-2I", "BEIDOU-3SI-CAST" and the rest come through as written |
| (ii) the orbit class (GEO, IGSO, MEO) and BDS-2 / BDS-3 | no: the block string carries them (the character after "BEIDOU-2" or "BEIDOU-3"), but nothing parses it |
| (iii) the lookup by epoch | yes: `selectSatelliteEntry` takes the epoch |
| (iv) a satellite without an entry reported, not classed | yes: `SatGeneration::known()` is false |

No engine code of stages 2 to 8 reads the orbit class (the graders take it from the ATX file themselves, as in
section 2.1). When a stage needs it in the engine (the GEO list of `SatAttitude.cpp:37-41`, a BDS-2 / BDS-3 split),
it goes behind one thin call on this branch, `bdsOrbitClass(const SatGeneration&)` beside its first reader, so that
one declaration replaces it when the stochastic-table branch reaches the integration branch.

## 2026-11-23: how the near-null monitor covers B1I/B3I (condition 1, before stage 4)

**Today it does not.** The guard (`network.ring_fix.nn_guard`, off in both reference files), the monitor
(`network.ring_fix.nn_monitor`, armed) and the entry re-validation (`network.ring_fix.entry_revalidate`, armed) read
one list of inputs, `ringFixNearNullInputs` (`src/core/network/ar/RingFixSeams.cpp:57-68`). A held chord enters it only
when its satellite is Galileo and its pair is band 1 over band 5, and its step is fixed at 4 lambda2 - 3 lambda1, the
code geometry-free signature of the E1/E5a pair (3, 4). A GPS or BeiDou chord gets no verdict, so a BeiDou count of
zero from the monitor would mean "not read", not "clean". The verdict itself (`ringFixNearNullVerdicts`,
`src/core/network/ar/RingFix.cpp:1377-1430`) does not depend on the family: the two centrings (on the satellite and
pair family, at least 4 chords; then on the receiver, at least 3) and the fit k = round(dev_gf / step) take any step.

**The B1I/B3I pairs the ionosphere-free phase hardly sees**, computed from the frequencies (a and b in cycles of B1I
and B3I; the geometry-free phase error a lambda1 - b lambda2 is absorbed by the free slant ionosphere and shows on the
code rows as a geometry-free residual of the same size):

| family | pair (a, b) | ionosphere-free phase error | code geometry-free step | wide-lane cycles |
| --- | --- | --- | --- | --- |
| C B1I/B3I | (13, 16) | 0.74 mm | 1.285 m | 3 (wide lane 1.0247 m) |
| C B1I/B3I | (9, 11) | 34.8 mm | 0.871 m | 2 |
| C B1I/B3I | (4, 5) | 35.6 mm | 0.414 m | 1 |
| E E1/E5a | (3, 4) | 5.59 mm | 0.448 m | 1 (wide lane 0.7514 m) |
| G L1/L2 | (7, 9) | 6.29 mm | 0.866 m | 2 (wide lane 0.8619 m) |

Only (13, 16) hides from the ionosphere-free phase (the next pairs leave 35 mm, which the post-fit phase residuals
show). To be held there, the float wide lane must sit 3 cycles (3.07 m) from the truth, against 1 cycle (0.75 m) for
the E1/E5a pair the guard was built for, and its code signature is 2.9 times larger (1.285 m against 0.448 m per
step). B1I/B3I is therefore less exposed than E1/E5a. Being less exposed does not make it covered, so stage 4 adds
two things.

1. **The truth audit by constellation** (stage 1's `truth.py runend --view split`) is the primary instrument on the
   simulator: a hold along (13, 16) is a wrong held link-epoch in the BeiDou row of R4.1, whatever the monitor reads.
2. **A default-off key extends the near-null inputs to configured families** (proposed
   `network.ring_fix.nn_families`, a list such as `["C:L2I/L6I"]`). For each listed family it takes the pair with
   the smallest ionosphere-free error from the two wavelengths (B1I/B3I: (13, 16), step 1.285 m). The Galileo E1/E5a
   entry stays as it is, so the default (an empty list) is byte-identical. The unit test pins (13, 16) and its step
   for B1I/B3I and (3, 4) for E1/E5a. Its ledger row is added in the commit that adds it. It is written before stage
   4's first run and armed in the stage-4 arm, so the monitor and the entry re-validation read BeiDou chords there.
   Proposed reading for stage 4, to be fixed by the managing session with the stage: **R4.5** the monitor's BeiDou
   verdicts are non-zero (zero means inert wiring), and its BeiDou episodes at a whole step are reported beside the
   BeiDou truth audit (an episode on a right hold is a false alarm, a wrong hold without an episode is a miss).

No BeiDou integer is held on the simulator before that key and its test exist and the managing session has given its
word on stage 4.

## 2026-11-23: the stage-4 readings as fixed by the managing session, and how R4.6 is injected

The managing session accepted the answer to condition 1 (message of 03:35) and fixed the readings of stage 4 before
any stage-4 run: R4.1 to R4.4 as registered above, R4.5 as proposed, R4.6 added. Stage 4 starts on the managing
session's word after stage 3 is read.

**R4.5** (as registered): with `network.ring_fix.nn_families` = ["C:L2I/L6I"], the monitor's BeiDou verdicts are
non-zero; its BeiDou episodes at a whole step are reported beside the BeiDou truth audit, a false alarm (an episode on
a link the audit holds right) and a miss (a link the audit holds wrong with no episode) counted separately.

**R4.6** (as registered): one injected event, a wrong hold of one (13, 16) step on one BeiDou line of sight: the
monitor reports that chord within the window it needs for E1/E5a, and the truth audit counts the wrong link-epochs;
against the null leg.

**The injector.** The event harness has the kind `ring_fix_plant` (simulation only, it needs
`network.ring_fix.truth_root`): at the first epoch from `tow` at which the ring fix holds a link of (station,
satellite), both bands' held integers are shifted by `delta_cycles`. A shift (d, d) is not a near-null pair: its
ionosphere-free phase error is d narrow-lane wavelengths (0.106 m on B1I/B3I), which the residual monitor of the ring
fix (bound 0.03 m) sees. The kind needs one small extension and no simulator change: an optional `delta2_cycles`,
band 2's shift when non-zero (0, the default, keeps the present behaviour byte for byte). The plant is then
`delta_cycles` 13 and `delta2_cycles` 16 on a BeiDou chord, 3 and 4 on a Galileo chord. The extension goes with the
stage-4 key in one change: the loader's check (an integer), the staging, the hold stage, the unit test
`RingFixPlant.ANearNullPlantMovesEachBandByItsOwnShift`, a loader refusal of a fractional value and a ledger row. The
plant acts on the producer's decision, where a near-null wrong hold arises; a (13, 16) slip in the data is a different
event, which the wide-lane and geometry-free detectors see at 3 wide-lane cycles and 1.285 m.

**The yardstick.** No near-null plant has been run on either family, so the window the monitor needs for E1/E5a is
measured in the same set: a (3, 4) plant on one Galileo chord of the GE control. Legs, all on the BeiDou fixture with
the stage-4 engine: (i) the GC stage-4 arm (null); (ii) the same with the (13, 16) plant; (iii) the GE reference sim
file (null; stage 3's control when the engine is the same); (iv) the same with the (3, 4) plant. The plant's tow is
3 h after the first emitted epoch, on a (station, satellite) held from 2 h 30 min to 4 h in the null leg; the plant
legs run 4 h. A plant leg equals its null leg in products and every trace up to the plant epoch (checked).

**Expected readings, written before the runs.** After the plant the free slant ionosphere absorbs the geometry-free
phase error, and the chord's code rows carry residuals of about a lambda1 and b lambda2: 2.50 m on B1I and 3.78 m on
B3I for (13, 16), 0.57 m on E1 and 1.02 m on E5a for (3, 4). Their geometry-free combination is the step (1.285 m,
0.448 m); the ionosphere-free one stays near zero. The monitor's moving average (weight 1/60 once full) crosses half a
step 42 epochs after the residual shifts, the same count for both families: the monitor's whole-step test has no
absolute tolerance (the guard's 0.12 m fit tolerance does not enter R4.6). The BeiDou residuals are 8 to 13 times a
code sigma of 0.3 m. The code screens (RAIM with attribution, the block Baarda census) may therefore report the BeiDou
plant before the monitor does, and an exclusion of the chord's code rows would stop its moving average. R4.6 records,
per leg, the epoch of the plant, of the monitor's episode and of the first code-screen report on that line of sight,
and the wrong link-epochs of the truth audit up to the release.

**Receiver centring by family.** The monitor centres each chord on its satellite's family, then on its receiver's
chords. With E1/E5a and B1I/B3I both read, one receiver group would mix two receiver code biases of different
families (a 1.0 m difference flags every chord of that receiver in the unit test). The stage-4 key therefore centres on
(receiver, constellation and band pair). With Galileo E1/E5a alone that is one group per receiver, so the groups and
their order are unchanged (test `RingFixNnFamilies.ReceiverCentringIsPerFamily`).

**A family without a verdict today.** GPS L1/L2 has the near-null pair (7, 9) (6.3 mm, two wide-lane cycles, a code
geometry-free step of 0.866 m) and no verdict either. It belongs to the all-signals item of the roadmap, not to this
card.

## 2026-11-23: build 1 results (commit 85ef18e): the first BeiDou fixture, R5.1 and R5.3

Engine `gnss_processor_gcb1.exe` (Release of 85ef18e, AVX2, sha256[:16] c3e29cbab657e27f); old engine
`gnss_processor_bds0.exe` (Release of 1bb4964, sha256[:16] a0fadbb1564612b9). Runs in
`D:/GnssProcessorSupport/runs_bds/_rap_<tag>`; logs in `D:/GnssProcessorSupport/gates/gps_beidou/build1/`. Unit tests:
`gnss_simulator_selftest` exit 0; Debug `gnss_tests` filtered to the touched code and the contract suites of its seams
(`SbasisBdsTgd1.*:ConfigSignalPriorities.*:NetworkSbasisTest.*:GalileoNetworkTest.*:NetworkCodePinSingleLeg.*:SatGfExtraBandFreeTest.*:CodeDatumFamilyTest.*:W6IonoConstraintTest.*:SignalRosterSitesTest.*:WindupRestartTargets.*:ConfigExtends.*:ActiveSystemAdmission*.*`)
exit 0.

**Stage 2, the fixture made by the AVX2 simulator** (`gnss_simulator.exe` of 85ef18e, sha256[:16] 0d9fc81f2064f8f0;
61 stations, 0 failed, 722 s):
- R2.2 PASS: S01000SIM, S31000SIM and SZZ000SIM re-synthesised with BeiDou off, every file byte for byte equal to
  `runs/simnet60_quiet_col_24h`.
- R2.3 FAIL as registered (`build1/r23_ge.log`): on 14 of 61 stations one GPS or Galileo record differs, by 0.001 in
  the last printed digit of one code or phase value (for example S02000SIM, E26, L1C, 09:22:00). Headers differ only
  in the BeiDou type line; the GPS and Galileo truth rows are equal.
- R2.5 PASS: at least 5 BeiDou satellites at every station and epoch (fewest: S08000SIM, 5); 29 to 38 BeiDou
  satellites per station over the day.
- Diagnosis (`diag_r23/diag.log`, S02000SIM and S13000SIM, one simulator build): BeiDou off and BeiDou on give
  identical GPS and Galileo records; two BeiDou-on re-runs equal each other and the fixture byte for byte; the AVX2
  build with BeiDou off already differs from `runs/simnet60_quiet_col_24h`, which an SSE2 build made on 2026-10-01
  (before AVX2 became the default on 2026-11-07). The difference is the simulator's instruction set (floating-point
  rounding at a printed digit), not BeiDou; R2.2's three stations carry no such record. The managing session confirmed
  the course: R2.3 stays as registered, the fixture is regenerated with the simulator built for SSE2, and the engine
  stays AVX2.
- R2.4 on this fixture, as information and not the bar: `gcb2_s_ge_2` against `gcb5_s_off_2_n` (both engine gcb1),
  products and every `logs/*.csv` identical. The 2 h window (00:30 to 02:30) holds none of the 14 differing records;
  three of them (04:22, 04:49, 05:25) fall inside stage 3's 6 h window.
- Smokes (10 epochs; exit 0, 11 epochs emitted each): the GC arm, the reference sim file on the fixture, the BeiDou
  file with the stage-5 key.

**Stage 5.** The key as implemented is `network.sat_gf_bds_tgd1` (registered above as the proposed
`network.sbasis_bds_tgd`).
- R5.1, the reference sim file and the reference field file, 2 h, old engine against new with the key off: identical
  in products, every trace and the whole logs (`scripts/nom_td_gate.py --whole`; `gcb5_s_off_2_o` against
  `gcb5_s_off_2_n`, `gcb5_f_off_2_o` against `gcb5_f_off_2_n`). The BeiDou file waits for the step-0 run of the old
  engine (`bds0_gec_f129_2`).
- R5.3 PASS (`grades/r53_gcb5_b_on_2.txt`, `gcb5_b_on_2` against `gcb5_b_off_2_n`): (1) the built-in user's 3D median
  by hour is 0.03375 and 0.01545 m in both runs, a difference of 0.000 mm (bar 1 mm); (2) B(C2I) - B(C6I) on the wire
  equals +c TGD1 for all 38 BeiDou satellites on the wire at every emitted epoch (9,120 satellite-epochs), largest
  deviation 0.0018 ns (C14), bar 0.01 ns, with TGD1 from `BRDC00IGS_R_20241290000_01D_MN.rnx` (constant over the day
  for every satellite); (3) without the pin B(C2I) - B(C6I) is 0 for every BeiDou satellite (their targets fell back
  to zero: 38 of 94 satellite targets per epoch), with it the broadcast TGD1, from -45.3 ns (C33) to +22.3 ns (C23).
  R5.2 runs with stage 4.

## Results, 2026-11-23: step 0 item 4, the float baseline (four 2 h runs)

Engine `gnss_processor_bds0.exe` (Release of 1bb4964, sha256[:16] a0fadbb1564612b9). Files: the BeiDou lineage
`config/golden/golden_field_bds_refound.json` (GPS + Galileo + BeiDou; BeiDou and the built-in user float) and its GPS +
BeiDou copy (`processing.active_systems` = GPS, BeiDou); day 2026-145 on `gates/gps_beidou/base_bds_n145.json` (the
same file on that day). 4 threads each, two engines at a time, run 04:53 to 05:20 on 2026-11-23 (after the queue
repair of 03:28). Grades: `gates/gps_beidou/grades/step0_<tag>.txt` (`tools/grade_bds0.py`, first 2 h). Smokes
(10 epochs) exit 0, 11 epochs emitted each.

| run | day | systems | exit, epochs emitted | cost per epoch, median (p90) | user 3D median, hour 1 and 2 | last 15 min |
| --- | --- | --- | --- | --- | --- | --- |
| `bds0_gec_f129_2` | 2024-129 | G, E, C | 0, 240 of 240 | 2726 (6459) ms | 0.034, 0.015 m | 0.015 m |
| `bds0_gc_f129_2` | 2024-129 | G, C | 0, 240 of 240 | 936 (1522) ms | 0.048, 0.016 m | 0.015 m |
| `bds0_gec_n145_2` | 2026-145 | G, E, C | 0, 240 of 240 | 2382 (2993) ms | 0.108, 0.028 m | 0.019 m |
| `bds0_gc_n145_2` | 2026-145 | G, C | 0, 240 of 240 | 813 (1010) ms | 0.139, 0.031 m | 0.035 m |

Stations present: 58 (2024-129), 55 (2026-145); sigma0 median 1.000 in every run. The built-in user floats (0 fixed
epochs) and uses BeiDou rows in every run (4,390 on 2024-129, 3,952 on 2026-145).

BeiDou post-fit residuals from hour 2, robust std (1.4826 MAD), the GEC runs (the GC runs agree within 1.5 mm), block
from the ATX entry valid on the day:

| block | day | satellites | C2I | C6I | L2I | L6I |
| --- | --- | --- | --- | --- | --- | --- |
| BDS-2 IGSO | 2024-129 | 7 | 416.5 mm | 242.6 mm | 0.8 mm | 0.5 mm |
| BDS-2 MEO | 2024-129 | 3 | 497.6 mm | 256.5 mm | 0.7 mm | 0.5 mm |
| BDS-3 IGSO | 2024-129 | 3 | 371.0 mm | 218.7 mm | 0.7 mm | 0.4 mm |
| BDS-3 MEO | 2024-129 | 25 | 269.7 mm | 156.0 mm | 0.7 mm | 0.5 mm |
| BDS-3 IGSO | 2026-145 | 3 | 327.1 mm | 176.1 mm | 0.8 mm | 0.5 mm |
| BDS-3 MEO | 2026-145 | 27 | 257.2 mm | 150.8 mm | 0.8 mm | 0.5 mm |

For comparison on 2024-129: GPS C1C 232.8 mm, Galileo C1C 163.6 mm.

Readings (a development baseline of the float BeiDou lineage, not a grade of the integer posture):
- BDS-2 code scatter is 1.5 to 1.8 times that of BDS-3 MEO on B1I (416 to 498 against 270 mm) and 1.6 times on B3I
  (243 to 257 against 156 mm); phase scatter is alike across blocks (0.4 to 0.8 mm). The BDS-2 code multipath is not
  corrected (section 2.2, item 5).
- Variance factor by class (sqrt(g), median from hour 2): C2I 0.65 on 2024-129 and 0.50 on 2026-145, the largest of
  any class (GPS C1C 0.44, Galileo C1C 0.32, C6I 0.38 and 0.30).
- Day 2026-145 has no BDS-2 satellite: PRNs C06 to C14 moved to BDS-3 satellites between 2026-04-10 and 2026-04-21
  (`igs20.atx`), and C09, C10 (still BDS-2) have no precise orbit.
- The built-in user with BeiDou in place of Galileo: hour 2 +1 mm (2024-129) and +3 mm (2026-145), hour 1 +14 mm and
  +31 mm, against the three systems.
- Cost: the three systems take 2.9 times the epoch time of GPS + BeiDou on both days (2726 against 936 ms, 2382
  against 813 ms).
- R5.1 for the BeiDou file: `bds0_gec_f129_2` against build 1's `gcb5_b_off_2_n` (the BeiDou file, key off, engine
  gcb1) is identical in products, every trace and the whole logs (`build1/r51_b_gep.log`); R5.1 holds on all three
  files.

## Results, 2026-11-23: build 2 (the fixture made by the SSE2 simulator, stage 2 as registered) and stage 3

Logs in `D:/GnssProcessorSupport/gates/gps_beidou/build2/`; engine `gnss_processor_gcb1.exe` (Release of 85ef18e, AVX2)
for every run.

**Stage 2, the fixture as kept.** Simulator built for the earlier instruction set, `GNSS_ARCH=SSE2`
(`scripts/wt_build.ps1 -Config x64-Release -Arch SSE2 -Target gnss_simulator`, tree `build/x64-Release-sse2`, MSVC
19.51.36263.0), from commit 9153386 with no change outside `docs/`; copy
`gates/gps_beidou/exe/gcb1sse2/gnss_simulator_gcb1sse2.exe`, sha256 8c69319e80e462d2640640d2ef69b6a95a291e623b1b2ea9e5d88e6d2da958f7.
The same record is in the fixture's `README.md`, so that the next fixture is made the same way.
- R2.2 PASS: five stations (S02000SIM and S13000SIM, which failed R2.3 on the AVX2-made fixture, and S01000SIM,
  S31000SIM, SZZ000SIM) re-synthesised with BeiDou off, every file byte for byte equal to `runs/simnet60_quiet_col_24h`.
- The fixture `runs/simnet60_quiet_col_24h_bds` regenerated in place: 61 stations, 0 failed, 406 s.
- R2.3 PASS on every station: GPS and Galileo records and truth rows equal, headers differing only in the BeiDou type
  line.
- R2.5 PASS: at least 5 BeiDou satellites at every station and epoch (fewest: S08000SIM, 5).
- R2.4 PASS: the reference sim file on the new fixture (`gcb2_s_ge_2s`) against the same file on the current fixture
  (`gcb5_s_off_2_n`), 2 h, products and every `logs/*.csv` identical.
- Beyond the bar: stage 3's GE control on the new fixture (`gcb3_s_ge_6`, 6 h) equals the adopted baseline run
  `D:/GnssProcessorSupport/runs_irm/_rap_a22h_s_6` (engine `gnss_processor_int1122.exe`) in products and every
  `logs/*.csv`.

**Stage 3** (`gcb3_s_gc_6`, GPS + BeiDou with BeiDou floating, against `gcb3_s_ge_6`; 6 h each; grades
`grades/stage3_gcb3_s_gc_6.txt`, `tools/grade_stage3.py`):
- R3.1 PASS: exit 0 for both runs, 720 of 720 epochs emitted, none withheld (rank gate: 0 under- and 0
  over-specified).
- R3.2 PASS: GPS truth audit 220,323 held link-epochs right, 0 wrong, 930 decisions right, 0 wrong (GE: GPS 224,472
  right, Galileo 181,765 right, 0 wrong). GPS held share from hour 3 at worst 0.19 points under GE (hour 3: 90.61
  against 90.79 %), mean 0.09 points under; by hour 18.52, 82.38, 90.61, 91.67, 91.11, 89.69 %.
- R3.3 (reported): BeiDou satellite clocks against truth, per-epoch median removed, 37 satellites: level RMS by hour
  0.0938, 0.0353, 0.0291, 0.0247, 0.0227, 0.0225 m; the phase-visible part 0.0918, 0.0216, 0.0130, 0.0094, 0.0114,
  0.0126 m; per-satellite mean over hours 2 to 6, RMS 0.0233 m, largest C20 -0.058 m. GPS in the same run: level RMS
  0.0169 m in hour 6, as in GE (0.0169 m). The chain's BeiDou family is in its traces: `network_chain_edges.csv`
  has 69,840 rows on each of C/L2I and C/L6I, and the CHAIN events carry BeiDou rehost (568), kept (333), cut_release
  (284) and declared_keys (188). No rank failure: the S-basis completion constrained 0 directions, and the clock
  S-basis declares 2 per constellation, with pivots C06 and G01 at the first emit. `network_chain_frame.csv`
  carries only the ring-fix pair families (G|L1C+L2W here; E|L1C+L5Q and G|L1C+L2W in GE), so BeiDou enters it with
  stage 4's pair.
- R3.4 (reported, no bar): SZZ000SIM 3D median by hour, GC against GE: 0.804 against 0.684, 0.190 against 0.097,
  0.123 against 0.034, 0.044 against 0.028, 0.147 against 0.022, 0.043 against 0.016 m; BeiDou satellites used per
  epoch 6 to 9. The GC user holds no integer in any hour (GE: 8 held from hour 4); it forms 3 to 5 pairs (GE 6 to 9)
  and resolves on the full set only (`enable_partial_ar` false in the reference file), so it stays float. The cause is
  not traced here; stage 4 adds the BeiDou pairs.
- Cost: epoch loop 1588 ms per epoch (GC) against 993 ms (GE), 60 stations, 4 threads.

## 2026-11-23: continued in part 2

From the trace of the GPS + BeiDou user before stage 4 onwards, the results are in
[part 2](GCB-GPS-BEIDOU-REFERENCE-part2.md) (rule 4: this file approached 60 KB).
