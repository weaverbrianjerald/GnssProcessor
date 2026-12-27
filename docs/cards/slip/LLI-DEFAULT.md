# LLI-DEFAULT: the loader default of the loss-of-lock mask becomes 3 (a migration)

**STATUS**

- **id:** LLI-DEFAULT
- **topic:** slip
- **status:** open
- **summary:** The loader default of `estimation.cycle_slip.lli_slip_mask` changes from 7 (any bit of the loss-of-lock digit resets a satellite's ambiguities in the users' Melbourne-Wubbena detector) to 3 (bits 0 and 1 only). Bit 2 is not a loss of lock in RINEX 2.11 or RINEX 3. The frozen lineages and the BeiDou lineage pin 7; the reference files keep their pin of 3; every other tracked configuration without the key moves to 3 on purpose. Written 2026-12-05 as the first commit of merge round 14 (integration branch only); the round-14 checks are owed.
- **dates in the text:** 2026-12-05
- **knobs / posture:** `estimation.cycle_slip.lli_slip_mask` loader default 7 -> 3; pins of 7 added to `golden_sim_rf0hv18`, `golden_field_rf0hv18` and `golden_field_bds_refound` (manifest and generator); no other golden changed.
- **code:** `include/config/GnssConfigTypes.hpp` (member initializer and its Doxygen), `src/core/config/GnssConfigLoad.cpp` (the `jval` default), `src/core/slip/MwSlipDetectorPairs.cpp` (comment), `tests/test_mw_lli_slip_mask.cpp` (the default case; the cases that compared 3 with the old default pin 7). Branch `fix/lli-mask-default-2026-12-05` from `main` at `7e17d73`.
- **run dirs:** none of this card. The evidence on record: `D:/GnssProcessorSupport/gates/lli_mask/` (P063 and SPRA, commit `7e17d73`), `D:/GnssProcessorSupport/gates/user_wet_delay/zwd_lli_compare_out.txt`, `rnx3_bit2_scan_316.txt` and `truth_of_record.md` (2026 day 316, seven stations at 7 and 3).
- **source:** the author's answer of 2026-12-05 (about 12:50) to the question "Change the loader's default lock-flag mask from 7 to 3?": "Yes, change it", relayed by the managing session (`local_e7e6ffa0`) with the order of the change. Main and any push wait for the author's separate word.

**Outcome.** The default 7 read bit 2 of the loss-of-lock digit as a loss of lock, which neither RINEX version defines it to be (anti-spoofing in RINEX 2.11, BOC tracking in RINEX 3). A teqc RINEX 2.11 file raises it on every L2 epoch of a GPS satellite without L2C, and a Leica receiver on every Galileo E1 epoch: under 7 such satellites reset at every epoch. No decoder of this code sets bit 2, so 3 reads every real loss of lock. The default is now 3; the lineages graded at 7 pin 7 and do not move. The round-14 checks are owed.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. What the default was and why it was wrong

The users' Melbourne-Wubbena detector (`MwSlipDetector::hasAnyPhaseLockLoss` and the two band memories of
`MwSlipDetectorEpoch.cpp`) treats a phase observation as a loss of lock when `(lli & mask) != 0`. The key was added
on 2026-11-16 with the default 7 so that the detector as built stayed byte-identical; the reference configurations
pin 3 since 2026-11-19 and the four starting configurations since 2026-12-05 (`7e17d73`).

The RINEX loss-of-lock digit has three bits:

| bit (value) | RINEX 2.11 | RINEX 3 | a loss of lock? |
|---|---|---|---|
| 0 (1) | lost lock between the previous and the current observation | the same | yes |
| 1 (2) | wavelength factor (half-cycle tracking) | half-cycle ambiguity possible | treated as one |
| 2 (4) | observation under anti-spoofing | Galileo BOC tracking of an MBOC-modulated signal | no |

A receiver that raises bit 2 at every epoch therefore had every affected ambiguity reset at every epoch under 7, and
the user's between-satellite reference changed at every epoch with it. The network's slip scan reads bit 0 only and
is not touched by the key.

*2026-12-22, card [LLN](LLN-NETWORK-LOCK-LOSS-DIGIT.md): this sentence, and the last one of section 2, no longer hold for the network's slip scan. It takes bits 0 and 1 of the key at every
place that reads the digit (`network/slip/LossOfLock.hpp`), and never bit 2.*

## 2. Every path that fills the loss-of-lock digit the detector reads (check 2 of the order)

| path | writer | bits it can set | bit 2 there |
|---|---|---|---|
| RINEX 2.11 observation file | `RinexParser.cpp` (the digit after each value, `std::stoi`) | 0, 1, 2 as written in the file | anti-spoofing, not a loss of lock |
| RINEX 3 observation file | `RinexParser.cpp` (the digit, `lli_c - '0'`) | 0, 1, 2 as written in the file | Galileo BOC tracking, not a loss of lock |
| RTCM MSM (real-time engine) | `RtcmMsmDecoder.cpp` (bit 1 from DF420); `RealTimeEngine.cpp` with `realtime.msm_lli_from_locktime` (bit 0 from a lock-time decrease) | 0, 1 | never set |
| RTCM MSM (network stream front end) | `network/driver/StreamFrontEnd.cpp` with `network.streaming.msm_lli_from_locktime` (bit 0, the same `LockTimeTracker`) | 0, 1 | never set |
| SBF replay, MeasEpoch | `SbfParser.cpp` (bit 1 from ObsInfo bit 2, the half-cycle flag) | 1 | never set |
| SBF replay, Meas3 | `Meas3Decoder.cpp` (bit 0 from a lock-time decrease, bit 1 from a zero lock-time indicator) | 0, 1 | never set |
| baseline (reference and rovers) | `ApplicationBaseline.cpp` copies the RINEX parser's digits | as RINEX | as RINEX |
| event injection (tests and event legs) | `network/carry/Inject.cpp` | 0 | never set |
| simulator RINEX writer | `src/sim/main.cpp` (flagged slips), `src/sim/RinexObsWriter.cpp` | 0 | never set |

No path of this code sets bit 2 to mean a real loss of lock, so the default 3 hides no slip; no writer is changed.
The other readers of the digit (`TurboEditEpochWork.hpp`, `CycleSlipAdjudication.cpp`, the network's slip scan) do not
read the key and are unchanged.

## 3. Who is pinned, who moves

**Pinned at 7 (output unchanged):** `golden_sim_rf0hv18`, `golden_field_rf0hv18` (the frozen lineages) and
`golden_field_bds_refound` (the BeiDou lineage). They left the key out and ran their baselines at 7; the manifest pins
7 on each and the generator writes it out. Each regenerated file differs from the one before in that key alone (and
the provenance comment). The tools whose arms are defined on the frozen lineages read the pinned files.

**Pinned at 3 (unchanged):** `golden_sim_refound`, `golden_field_refound`, `golden_field_gps_refound`, its five day files
`golden_field_gps_n143_refound` to `golden_field_gps_n147_refound`, `golden_sim_gps_refound`, and the four starting
configurations `ppp_internal.json`, `ppp_rtk_internal.json`, `ppp_rtk_start.json`, `ppp_start_dual.json`.

**Moving from 7 to 3 on purpose** (tracked configurations whose resolved content, through their `extends` chain, leaves
the key out; none is edited):

- directly under `config/`: `_rtseam_cl.json`, `_rtseam_sbf.json`, `_rtseam_sbf_bssd.json`, `_rtseam_sbf_te.json`,
  `_tmp_glonass_ifb_test.json`, `baseline_multi.json`, `baseline_single.json`, `ppp_prod.json`, `ppp_rtk_internal_AR.json`,
  `ppp_rtk_kinematic_multi.json`, `ppp_rtk_network_brdc_rts.json`, `ppp_rtk_network_codebias.json`,
  `ppp_rtk_network_global_codebias.json`, `ppp_rtk_network_global_sh.json`, `ppp_rtk_network_glonass.json`,
  `ppp_rtk_network_internal.json`, `ppp_rtk_prod.json`, `ppp_rtk_user_rxcb.json`, `realtime_igs_ntrip.json`,
  `realtime_ppp_rtk.json`, `realtime_ppp_rtk_AR.json`, `sbf_replay.json`;
- `config/golden/` (retired files): `golden_field_gps_dual.json`, `golden_sim_tri_w6.json`;
- `config/refound/` (all 11): `field_gps_dual_base.json`, `field_gps_dual_rf0g.json`, `field_gps_dual_rf0hv.json`,
  `field_gps_dual_rf0hv_golden_2026-09-22.json`, `field_gps_dual_rf2d_both.json`, `sim_gps_dual_base.json`,
  `sim_gps_dual_rf0g.json`, `sim_gps_dual_rf0hv.json`, `sim_gps_dual_rf0hv_golden_2026-09-22.json`,
  `sim_gps_dual_rf0hv_golden_2026-10-01.json`, `sim_gps_dual_rf2d_both.json` (the two `_golden_` files are the bases of
  the frozen lineages, which pin 7);
- `config/sim/arl/` (22): every `arl_*_producer.json`; `config/sim/ird/` (6): every `ird_t*_producer.json`;
- `config/test_suite/` (690) and `config/archive/` (234 directly, 277 under `config/archive/test_suite/`): every
  configuration file in these folders (none carries the key). Five archived files extend a file that no longer exists
  (`_corrob_on`, `_ft63_pdperf_off_smoke`, `_ft63_pdperf_on_smoke`, `_lv6g1_wsh50_probe`, `_simnet60_ab_eci_eq34_ci`)
  and do not load either way.

Files without a processing section (the simulator's fixture descriptions directly under `config/sim/`, the overlay
file) are not loader configurations and do not move. The unit tests carry no JSON fixture; the only C++ test whose
configuration relied on the default is `tests/test_mw_lli_slip_mask.cpp`, which now pins 7 where it compares with 7.
The list was computed with `D:/GnssProcessorSupport/gates/merge_1205r14/lli3_list_configs.py` (1,363 tracked JSON
files: 1,265 without the key, 16 with it).

The seam gate's four configurations (`_rtseam_*.json`) move: the SBF arms read SBF, which never sets bit 2, so they
cannot change; the closed-loop arm reads RINEX and changes only where its files raise bit 2. A round-14 seam gate
across this commit is read with that in mind.

## 4. Evidence already on record

- **Positive control, P381 (2026 day 316, 24 h static GPS dual frequency, RINEX 2.11 from teqc, engine m1205r10):**
  ten satellites raise bit 2 on L2 (G02 with 1,107 epochs to G31 with 318) and 20 more sporadically. At 7 their slip
  rows number 5,826 and the arcs of the day 5,859; at 3, 6 and 43. The other satellites' slip rows stay at 5 against 6.
  Reduced position against the GipsyX daily solution: +4.5 +1.7 +3.2 mm at 7, +3.1 +1.5 +2.1 mm at 3
  (`gates/user_wet_delay/zwd_lli_compare_out.txt`). P446, P063, MDMT, CABL and P154 show the same pattern.
- **Negative control, MCSO (the same day):** no epoch with bit 2; slip rows 17 and 17, arcs 48 and 48, the position
  identical at 7 and 3.
- **RINEX 3.05 stations (ONAB, SPRA, BASQ, TDLS, COND, OAKR, UKIA):** no GPS phase field with bit 2
  (`rnx3_bit2_scan_316.txt`); UKIA at 3 is byte-identical to UKIA at 7 in `state_trace.csv` and
  `satellite_status_trace.csv`. SPRA at 3 equals SPRA at 7 in every output file but the timing lines (`gates/lli_mask/`).
- **The truth runs of the Oregon step** were re-run at 3 (prefix `_zwdL`, `gates/user_wet_delay/truth_of_record.md`),
  one standard for every station.
- **The Leica receivers of the roster** (HKSL, REYK, WTZR, WROC): bit 2 on every Galileo L1C phase; under 7 every Galileo
  ambiguity reset at every epoch (ledger row of the key, 2026-11-16).

## 5. Checks owed (round 14, on the round's engine, same build)

a. Every reference golden and one frozen-lineage start identical to the engine before the change (the pins make it so).
b. One start with the key left out equal to the same start with 3 written, and different from 7 written, on the
   positive control P381.
c. The suites, with `MwLliSlipMask.AConfigurationWithoutTheKeyReadsBitsZeroAndOneOnly` and
   `MwLliSlipMask.LoaderDefaultsToThreeAndParsesSevenAndThree`.
