# GL5U: the fixing user on GPS L1/L2/L5, one channel per band (inventory and design)

**STATUS**

- **id:** GL5U
- **topic:** user-ar
- **status:** open
- **summary:** The user side of the roadmap step GPS L1/L2/L5 (network side: card GL5). Inventory of what the fixing,
  differenced user does with a third band today (it fixes no GPS satellite that carries L5 unless two default-off keys
  are on; the receiver's band-5 code delay has no state in the reference posture; a missing L5 bias drops the whole
  satellite); a design for fixing with three carriers in the adopted pair form (extra-wide lane L2/L5 first, then the
  wide lane, then the narrow lane, each with the adopted tests); the expected first-hour gain as a derivation; the
  step's hypothesis at the user. All 17 receivers of the 85 starts record L5 on all five days (11 as 5X, 6 as 5Q;
  card L5T); 21 of 32 GPS satellites carry L5. The gain derivation's sign was wrong (corrected below): on BAKE's
  real geometry the formal time to 10 cm is 26.5 min today, 21.5 with L5 float, 14.0 with both wide lanes held.
  Built (default off): U1, U2, the extra-wide lane decided first, the unsettled third-band response, the pivot
  handover, candidate (b), the ratio test's log and odds form. On the truth bed every held integer is right; three
  carriers give no time gain there; the ratio test is the first refusal but not the binding one. A known
  ionosphere finds the right set sooner but fixes only minutes sooner on the truth bed; at WTZZ the network's
  site-pair ionosphere halves the time to 10 cm on all five days, no integer differing; no white noise level is
  honest at every horizon (sections of 2026-12-02 below).
- **dates in the text:** 2026-12-02 (order of 07:40; inventory and design; card L5T's coverage table; the sign correction and the formal times; builds U1 and U2; the author's ruling on CODE products; the extra-wide-lane keys, the reset path, candidate (b), the truth bed; the ratio test; a known ionosphere and an honest covariance)
- **knobs / posture:** none armed; every key default off (section 3 and the sections of 2026-12-02).
- **code:** branch `user/gps-l5-2026-12-02` from `9b33eac`: U1 `ee9cc91`, U2 `0e1b163` (shared branch
  `user/rx-code-bias-stand-in-2026-12-02`, merged as `f48f1f7`); items 1 to 3 `18d856e`, `21bdd42`, `eda5093`;
  candidate (b) `959cc5e`; the ratio test `4adf478`, `66efd8b`; all keys default off.
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_{u1*,u2*,l5*,tb*,tbl_*,tbo_*,ubr_*,rto_*,tbi*,tbn*,iop_*,iow_*}`; tools in
  `runs_gps/_user/dfg/` (`l5_presence.py`, `products_truth.py`, `tb_grade.py`, `tb_gates.py`, `tb_oracle.py`,
  `reset_census.py`, `first_hold_waits.py`, `gl5u_formal.py`, `grade_pairs.py`).
- **source:** the managing session (`local_b007c645`), order of 2026-12-02 07:40 on the author's choice of L1/L2/L5
  single channel before all channels on L1/L2, because it aims at the time to 10 cm, which no item of the night moved.

**Outcome.** The user could not fix with L5 (three-signal pairs skipped; bias-less L5 dropped the satellite). Built, default off: three-signal pairs decided on L1/L2, the L2/L5 extra-wide lane decided first under the pair form's tests, a response to unsettled L5 biases (a float bias stepping every epoch forced a pivot handover every epoch), and an odds form of the ratio test. On the simulator's truth bed every held integer is right with two and three carriers, but three carriers give no time gain: the wide lane is already decided in minutes, and the narrow lane's first fix waits on the float's evidence, not on the test's form.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. Inventory: what the fixing, differenced user does with a third band today

Read on `9b33eac` (paths under `src/core/` unless given); state: WORKS (on in the default path), DEFAULT OFF (behind a
key), MISSING (no code).

| item | file : function | key (default) | state | note |
|---|---|---|---|---|
| bands in use | `config/GnssConfigLoad.cpp` 316 to 333; `model/PppModel.cpp` `getSystemToBands`, `activeFrequencyBands` | `processing.frequency_mode` ("dual"; "triple", "all") | DEFAULT OFF | Dual is GPS L1/L2; triple and all add L5 (C5x, L5x map to band 5). The closed-loop user copies the producer's configuration (`GnssConfigLoadNetwork.cpp` `deriveClosedLoopConsumerConfig`), so the user follows the producer's mode. |
| which signal stands for band 5 | `config/GnssConfigLoad.cpp` 1150 to 1184; `model/PppModel.cpp` `decideConstellationCanonicals` | `processing.signal_priorities.GPS` (no default order for band 5) | WORKS when listed | 5Q, 5X, 5I in the order of the list. The receivers split: 5X (JAVAD, Trimble), 5Q (Septentrio, Leica), WUH2 5A and 5X (section 4). `estimation.lock_signals_to_clock_ref` (false) would remove L5. |
| ionosphere on a third band | `measurement/ObservationEquation.cpp` `addIonosphere`; `Seeds.cpp` | uncombined rows | WORKS | Coefficient (f1 / f)^2 on every row, code positive, phase negative: 1.7933 on band 5. |
| receiver band-5 code delay | `measurement/ReceiverBias.cpp` `resolveReceiverBias` 179 to 210; `StateKeySchema.hpp` `makeIfbKey` | `estimation.estimate_ifb` (false) | MISSING in the reference posture | A non-reference band gets state `GPS_IFB5` only when a .BIA clock-reference pair is loaded; the reference runs load no CODE bias file (`files.use_bias_file` false), so the clock-reference map is empty and C5 code rows would carry the receiver's band-5 delay unmodelled. The seed exists (`Seeds.cpp` `seedCodeBias`, the median code residual against the first reference band). |
| receiver-satellite code bias | `ObservationEquation.cpp` `addReceiverSatelliteCodeBias` | `estimation.estimate_rx_sat_code_bias` (false) | DEFAULT OFF | One state per satellite and code signal; covers C5x. |
| per-signal biases from the wire | `ObservationEquation.cpp` `addSsrBias`; `products/SsrCorrectionStore.cpp` `getCodeBias`, `getPhaseBias`; `rtcm/RtcmSignalMap.cpp` (SSR ids 14, 15, 16 = 5I, 5Q, 5X); `products/NetworkProductIO.cpp` | armed by the closed loop | WORKS | Looked up by the exact signal. `processing.ssr_bias_band_fallback` (false) lets a code bias borrow a sibling of its band (C5X for C5Q); a phase bias never does, so a 5X receiver needs an L5X phase bias on the wire. |
| slip detection on band 5 | `slip/MwSlipDetectorPairs.cpp` `collectUncombinedPairs`; `slip/EwlSlipDetector.cpp` `collectEwlPairs`; `slip/GraphicSlipDetector.cpp` | `estimation.cycle_slip.mw` (true); `estimation.cycle_slip.ewl` (false); `estimation.cycle_slip.graphic` (false) | WORKS (MW) / DEFAULT OFF (EWL, graphic) | MW forms L1-L2, L1-L5 and L2-L5 in triple mode. The EWL detector picks the alphabetically first signal of a band, which can differ from the filter's choice. GF and IF-phase are not built for the user. The post-fit test is per row and generic. |
| fixing: a pair with three signals | `filter/AmbiguityResolver.cpp` `groupSatellitePairs_`, `splitPrimaryAndExtra` | `estimation.ambiguity_resolution.extra_signals` (false), needs `wl_from_float` (false) | DEFAULT OFF | With `extra_signals` off a satellite pair is processed only with exactly two signals: in triple mode every GPS pair whose satellites both carry L5 is skipped, so the user fixes fewer satellites than on L1/L2. |
| fixing: the second pair | `AmbiguityResolver.cpp` `evaluateExtraWideLanes_`, `admitExtraWideLane`, `fixExtrasOf`, `addExtraRows` | `extra_signals`; `primary_bands` (GPS "12") | DEFAULT OFF | The extra-wide lane e = n_L2 - n_L5 is admitted by the fixed rule \|e - round(e)\| + 3 sigma_e <= `wl_max_frac` (0.40) and held as N5 = N2 - round(e) only when the pair's narrow lane is fixed; it is not decided before the wide lane, and none of the adopted tests applies to it. |
| fixing: wide lane and narrow lane | `AmbiguityResolver.cpp` `resolveWlConstrained`, `decideWlBranch`, the pair test | adopted pair form (`nl_pair_sigma_test`, `nl_pair_settle_test`, `nl_pair_common_test`, `nl_pair_small_call_odds`, armed in the GPS-only lineage) | WORKS on L1/L2 | The narrow-lane candidate is the L1/L2 pair (`NlCandidate dd_idx_1`, `dd_idx_2`); the wide lane keeps the fixed rule. |
| coverage rule | `measurement/MeasurementModelRow.cpp` `biaEntryApplies`, `phaseBiasCoveredForAr` | `model_corrections.bias_coverage_requires_apply` | WORKS per signal | Coverage is tested per signal, so an L5 phase signal needs its own bias. |
| out-of-date corrections rule | `realtime/RealTimeEnginePrepare.cpp` `dropUnrecorded` | `network.closed_loop.drop_unrecorded`, `drop_unrecorded_phase_bias` | WORKS where armed, per satellite | The phase rule checks every modelled phase, so a missing L5 phase bias drops the whole satellite, its L1/L2 included. |
| code-bias gap response | `realtime/RealTimeEngineCodeBiasGap.cpp` | `network.closed_loop.code_bias_gap_response` | WORKS per code where armed | Gaps tracked per code, C5x included; hold re-tests use the two lowest bands only. |
| precedents | Galileo E1/E5a/E5b through `extra_signals` (`tests/test_ar_extra_signals.cpp`); BeiDou B1I/B3I (two bands, `primary_bands` "26") | | | The Galileo three-signal path is the one tested three-carrier user path; the BeiDou user is a two-band precedent only. The "triple", "n3c" and "second_band" keys are producer keys. |

## 2. Design: fixing with three carriers in the adopted pair form

**Wavelengths and noise** (GPS f1 1575.42, f2 1227.60, f5 1176.45 MHz): L1 0.1903, L2 0.2442, L5 0.2548 m; extra-wide
lane L2/L5 5.8610 m; wide lane L1/L2 0.8619 m, L1/L5 0.7514 m; narrow lane L1/L2 0.1070 m. The melbourne-wubbena float of
the extra-wide lane carries the code narrow-lane combination (f2 P2 + f5 P5) / (f2 + f5): with code sigmas of 0.30 m
(P2W, semi-codeless) and 0.10 m (P5, 10.23 Mchip) it is 0.161 m, 0.027 cycle of 5.86 m per epoch; with 1.0 and 0.3 m
(low elevation, multipath) 0.531 m, 0.091 cycle. The L1/L2 wide lane from the same kind of float is 0.214 m, 0.248 cycle
per epoch, and L1/L5 0.177 m, 0.236 cycle: L5 makes the extra-wide lane nearly free and leaves the wide lanes about as hard
as today.

**Order.** (1) The extra-wide lane L2/L5, decided from code within one to three epochs. (2) The wide lane L1/L2 on the
filter's float, sharpened by the held extra-wide lane. (3) The narrow lane by the adopted pair form. The third step is
today's; the first is new as a separate decision; the second keeps today's rule.

**Step 1, the extra-wide lane, under the four adopted tests** (statistic, null distribution, level). The float is the
filter's (`floatWidelane_`, as `extra_signals` reads it), f its distance from the nearest integer, sigma its formal sigma.

| test | statistic | null distribution | level and reason |
|---|---|---|---|
| fit | max_k \|f_k\| / sigma_k over the call's n extra-wide-lane rows | N(0, 1) per row | alpha 0.01 split over n (z(0.01 / (2 n))), the pair form's rate per call |
| discrimination | min_k (1 - 2\|f_k\|) / (2 sigma_k^2), the log-odds of the nearest integer against the next | the ring fix's reading (`ringFixCascadeGate`) | ln 1e6, the ring fix's level: user and network decide one link alike. At sigma 0.09 and f 0.05 the log-odds is 56, so the step is decided at once on good data; it refuses only floats near a half cycle |
| settle | s = (e - e0) / sqrt(q0 - q) per row over its run of calls (at most 20) | N(0, 1) for two nested estimates of one constant | alpha 0.01 over the measured rows (the ring fix's `kRingFixSettleAlpha`); a row with no run waits one call. This is what costs the step its one-epoch delay |
| common fraction | t = \|mean\| / (sd / sqrt(n)) of the rows' signed fractions, n >= 3 | Student's t(n - 1) | alpha 0.01. A part common to every row is the pivot's own L5 offset, which is what a moving Block IIF L5 bias on the pivot produces; refused and counted as a pivot event |

The small-call rule needs no separate form here: a call of one or two rows is already held to the discrimination at
ln 1e6. Once admitted, the extra-wide lane is held as its own pseudo-observation, N2 - N5 = E, at the hold variance,
independent of the narrow-lane fix (today `extra_signals` holds it only together with the narrow lane). The hold has the
release edges of the other holds: a slip on L2 or L5, the satellite's L5 bias marked unsettled, or a contradiction by the
post-fit test (standing invariant 7).

**What the held extra-wide lane gives.** The L2/L5 phase combination (f2 Phi2 - f5 Phi5) / (f2 - f5) with its ambiguity
fixed is a range with 0.100 m of noise (24.0 and 23.0 times 3 mm of carrier noise) whose ionosphere coefficient is
-f1^2 / (f2 f5) = -1.7186 (codes: +1, +1.6469, +1.7933). Code and this phase see the ionosphere with opposite signs,
so together they separate range and ionosphere. Per satellite-epoch, the formal sigma of the ionosphere-free range and of
the slant ionosphere:

| observations per satellite-epoch | range sigma m | ionosphere sigma m | information on the range against today |
|---|---|---|---|
| P1, P2 (0.30 m each), today | 0.893 | 0.656 | 1 |
| + P5 (0.10 m) | 0.684 | 0.397 | 1.7 |
| + P5 (0.10 m) + held extra-wide lane phase at 0.10 m | 0.067 | 0.039 | 176 |
| the same, extra-wide lane phase at 0.30 m (carrier multipath of 9 mm on each) | 0.154 | 0.089 | 34 |
| the same, extra-wide lane phase at 0.50 m | 0.239 | 0.139 | 14 |

**Satellites with and without L5 in one solution.** 12 or 13 of the 31 GPS satellites carry no L5 (Block IIR and IIR-M).
A satellite pair has an extra-wide-lane row only when both satellites carry L5 and both L5 biases are on the wire and
settled; the other pairs stay two-carrier pairs of the same call (their wide and narrow lanes exactly as today). The rows
are differenced against the user's single-difference pivot, one per constellation (`filter/PivotManager`): its selection
ranks full signal coverage above partial, so a newly chosen pivot carries L5 when any candidate does, but a sticky pivot
without L5 leaves every pair without an extra-wide-lane row until its handover. The design asks for one forced handover
(`requestForcedHandover`, which exists) when the band-5 rows are first armed and the pivot has no L5.

**A Block IIF L5 phase bias that moves.** The IIF L5 phase bias drifts against L1/L2 over the orbit (a few centimetres to
about a decimetre); the network estimates it and emits it per epoch per signal (card GL5), with its settled flag. One
millimetre of error in the L5 phase bias is 23 mm on the extra-wide-lane range (24 mm per millimetre on L2), so the range
keeps its 0.10 m only with the bias good to about 4 mm. While the product marks a satellite's L5 bias unsettled the user:
does not decide that satellite's extra-wide lane and releases it if held; keeps its L5 code (with its code bias) and its
L1/L2 phase; enters its L5 phase as a float row only (its own ambiguity, no constraint), or not at all if its bias is
absent. A bias that returns settled re-enters through the extra-wide-lane step with its settle test (a fresh run, so one
call's wait). The common-fraction test is the second guard for the case the flag misses on the pivot.

**The gain expected in the first hour, and where it comes from.** A model, not a run: the float narrow lane converges as
the range and ionosphere become known, so the time to a given float sigma scales with the inverse of the information per
epoch, for errors that decorrelate within that time. On day 147 between 03:00 and 06:00 the 17 receivers carry L5 on 48 to
83 % of their GPS satellite-epochs (median 63.6 %). With a fraction p of satellite-epochs carrying the held extra-wide lane
at information ratio R and the rest at 1, the mean ratio is (1 - p) + p R: with p 0.636 it is 9.3 at R 14 and 22 at R 34.
Today's median time to 10 cm is 40.8 min, of which the resolver's guard holds the first 5 min (`min_epochs` 10 at 30 s).
If the remaining 35.8 min scaled with the ratio, the float part would take 3.9 min at R 14: an upper bound on the gain of
roughly 30 minutes, which time-correlated errors will cut (code multipath over 5 to 10 min, the wet delay, the geometry
change itself). The order of the sources: (a) L5 code alone, a factor 1.7, small; (b) the held extra-wide lane, a factor
14 to 176, the bulk; (c) the stronger geometry-free information is the same mechanism read on the ionosphere: its formal
sigma per epoch falls from 0.66 m to 0.04 to 0.14 m. Nothing here makes the first fix decision itself faster than its
tests allow: the settle test still waits one call and the pair form's fit still asks the float near its integer.

## 3. Proposed keys (all default off, identical when off; levels inherited, none chosen by hand)

1. `estimation.ambiguity_resolution.ewl_decided_first`: the L2/L5 extra-wide lane decided before the wide lane under the
   four tests of section 2 and held as its own pseudo-observation; read only with `extra_signals` (which it extends).
2. `estimation.receiver_band5_code_delay`: a receiver code-delay state for a band outside the primary pair (`GPS_IFB5`)
   without a .BIA clock-reference pair, the primary bands of `primary_bands` standing as the reference; seeded by
   `seedCodeBias`.
3. `network.closed_loop.drop_unrecorded_per_signal`: the out-of-date rule drops only the rows of the signal whose bias is
   missing, not the satellite.
4. `estimation.ambiguity_resolution.band5_unsettled_response`: the response of section 2 to a band-5 phase bias marked
   unsettled (no decision, release, float row).
5. `estimation.ambiguity_resolution.ewl_pivot_handover`: one forced pivot handover to a satellite with L5 when the band-5
   rows are first armed.

The user's frequency mode and band-5 signal order follow the producer's configuration today; an arm of this step sets
`processing.frequency_mode` "triple" and a GPS priority list naming 5Q and 5X, and the network emits phase biases for
both L5Q and L5X (a phase bias does not borrow across signals).

## 4. The step's hypothesis at the user, and the receivers that record L5

**Hypothesis**, judged when the network emits L5 products (card GL5): on the 85 fixing starts against the reference
`agu3_rpbx` (engine int1201u; 2.40 cm settled, 40.8 min to 10 cm with 84 starts, 55.0 min to 5 cm, hold share 65.0 %),
the median time to 10 cm falls below 40.8 min, the second witness (the position error while holding what the control
does not, card DFG2) shows no start worse by more than 2 cm, the count of link-epochs on integers that differ from the
control's stays 0, and no start is worse in settled error by more than the neutral spread (0.19 mm, card NSP).

**L5 in the RINEX files of the 17 receivers**, 2026 day 147, 03:00 to 06:00 (`l5_presence.py`; the dense-network
worker's coverage table supersedes it when it exists):

| receiver | band-5 phase | GPS satellites seen | with L5 | satellite-epochs with L5 % |
|---|---|---|---|---|
| WTZZ | L5X | 17 | 10 | 58.2 |
| ARHT | L5X | 20 | 12 | 63.0 |
| ASCG | L5X | 15 | 11 | 82.7 |
| BADG | L5X | 17 | 11 | 63.6 |
| BAKE | L5Q | 19 | 13 | 71.3 |
| CEDU | L5X | 17 | 10 | 47.8 |
| CHTI | L5X | 18 | 11 | 55.9 |
| DAV1 | L5Q | 21 | 13 | 64.9 |
| HARB | L5Q | 15 | 11 | 69.5 |
| KOKB | L5Q | 17 | 8 | 50.5 |
| POHN | L5Q | 16 | 10 | 60.3 |
| QUIN | L5X | 14 | 10 | 68.2 |
| SCRZ | L5Q | 15 | 11 | 77.0 |
| STPM | L5X | 16 | 12 | 68.4 |
| UTQI | L5X | 20 | 12 | 66.6 |
| WUH2 | L5X (also L5A) | 15 | 8 | 54.4 |
| CIBG | L5X | 17 | 11 | 59.6 |

All 17 record L5 on 8 to 13 satellites. Ten record L5X and seven L5Q, so the network must emit phase biases for both.

## 2026-12-02: the coverage table of card L5T; two corrections and what it adds to the design

**Source.** Card L5T (the dense-network worker), tables `D:/GnssProcessorSupport/gates/l5_three/out_a/` (`stations.csv`
holds the 17 held-out receivers, `satellites.csv`, `days.csv`, `summary.txt`), re-computed by the managing session.

**Corrections to the text above.** (1) Section 2, "12 or 13 of the 31 GPS satellites carry no L5": 21 satellites carry
L5 (Block IIF: G03 G06 G08 G09 G10 G24 G25 G26 G27 G30 G32; Block IIIA: G01 G04 G11 G13 G14 G18 G20 G21 G23 G28) and 11
of the 32 have none. (2) Section 4, "Ten record L5X and seven L5Q": the table in section 4 itself gives 11 as L5X (WTZZ,
ARHT, ASCG, BADG, CEDU, CHTI, QUIN, STPM, UTQI, WUH2, CIBG) and 6 as L5Q (BAKE, DAV1, HARB, KOKB, POHN, SCRZ); the count
in the sentence was wrong. Card L5T confirms 6 and 11 on all five days.

**What the table confirms.** All 17 held-out receivers record L5 on all five days. On the L5 satellites 95.5 to 100 % of
their link-epochs are three-band; of all their GPS link-epochs about 62 to 67 %, which brackets the p = 0.636 of the
gain derivation in section 2.

**JAVAD and G13.** The JAVAD receivers among the 17 (WUH2, WTZZ, QUIN, ARHT, UTQI, BADG) record no L5 on G13. In the
design G13 is then a two-carrier satellite at those receivers: its pairs carry no extra-wide-lane row, and their wide and
narrow lanes are decided as today. If G13 is the pivot at such a receiver, no pair of that receiver has an extra-wide-lane
row; the coverage tier of the pivot choice and the proposed handover (key 5) apply, with "carries L5" read from the
receiver's own observations, not from the satellite's block.

**A 5X user and a satellite bias formed from both groups.** The network is half 5Q (27 stations) and half 5X (28). The
user looks up a phase bias by its exact signal and never borrows one across signals (inventory). A satellite's L5 phase
bias estimated from both groups is valid for a 5X user and a 5Q user alike only if the satellite's 5X and 5Q phases
differ by a constant that the receivers' own phase biases absorb: the between-satellite difference that the user fixes
then carries no remainder. If instead the two groups' fractional parts disagree by a fixed fraction of a cycle (the
quarter-cycle relation of L2C and L2W is the precedent), one bias serves only one group. The design therefore asks of the
network (card GL5): the fractional parts of the satellite's L5 bias formed from the 5Q stations alone and from the 5X
stations alone, compared per satellite; equal within their sigma, one value emitted under both names (L5Q and L5X); a
fixed offset, two biases. The user does nothing different by signal: a 5X user applies the L5X bias, a 5Q user the L5Q
bias, and a missing name is an absent bias (the out-of-date rule, per signal under key 3). No borrowing key is proposed at
the user, because the equivalence is a property of the network's estimate, which only the network can test.

**IF(L1,L2) minus IF(L1,L5) under integer errors.** The measurement gives the move of that difference for an error of
(1,0,0) cycles on (L1, L2, L5) as 54 mm, (0,1,0) 378 mm, (0,0,1) 321 mm, (4,5,0) 1.67 m and (1,1,1) 2 mm. For the user
design: the held extra-wide lane fixes N2 - N5, and the wide lane fixes N1 - N2, so an error common to all three carriers,
(1,1,1), is left to the narrow lane, and it is the one error the ionosphere-free difference cannot see (2 mm against the
carriers' few millimetres of noise). The narrow-lane step keeps the adopted pair form's four tests for exactly that
direction; no three-carrier combination at the user replaces them. On the network side the same number is why the
difference IF(L1,L2) - IF(L1,L5) estimates the Block IIF L5 bias without being disturbed by a (1,1,1) slip.

## 2026-12-02: correction of the gain derivation (the sign), the formal time to 10 cm, the second witness's bar, the count

**The sign (the managing session's reading, checked against the engine).** The engine writes the slant ionosphere with
+alpha on code and -alpha on phase, alpha = (f1 / f)^2 (`measurement/ObservationEquation.cpp` `addIonosphere`). The
held L2/L5 phase combination (f2 L2 - f5 L5) / (f2 - f5) therefore carries (f2 (-alpha2) - f5 (-alpha5)) / (f2 - f5) =
+f1^2 / (f2 f5) = +1.7186 times the L1 delay: the SAME sign as code, which is why the melbourne-wubbena combination
cancels the ionosphere between a wide-lane phase and a narrow-lane code. Section 2 above wrote -1.7186, opposite to
code. The table "information on the range against today" (176, 34, 14), the "14 to 176" of the Outcome and the bound of
"roughly 30 minutes" in section 2 rest on that sign and are withdrawn; the text above stays as written. With the right
sign the held extra-wide lane alone adds about half again the information on the range, and the ionosphere-free range
from phases needs the L1/L2 wide lane held too (two wide-lane phases, about 0.30 m per epoch at 3 mm of carrier noise,
with the carriers' multipath amplified about a hundred times and time-correlated).

**The formal time to 10 cm on one receiver's real geometry** (`runs_gps/_user/dfg/gl5u_formal.py`, offline, no engine;
`gl5u_formal_bake147.txt`). BAKE, 2026 day 147, 03:00 to 06:00 at 30 s: satellites from the day's SP3, the signals each
satellite carries at each epoch from BAKE's RINEX (C1C/L1C, C2W/L2W, C5Q/L5Q), mask 10 deg; 8 to 11 satellites per
epoch, 4 to 9 with L5; pivot G28. The user's armed stochastic model (arm config of `agu3_rpbx`): code 0.30 m and phase
0.002 m over sin(el); position a random walk of 100 m^2/s (kinematic); receiver clock white; receiver code biases on
bands 2 and 5 constant (the single difference removes them in the engine; the same information); zenith wet delay
q 1e-9 m^2/s from 0.5 m; slant ionosphere per satellite q 1e-3 m^2/s from 5 m; ambiguities constant. ASSUMPTION: code and
phase noise white in time. The code's multipath is correlated over minutes, so every formal time below is optimistic
(the float user's measured median time to 10 cm is 40.8 min against the formal 26.5 here); the comparison between
columns is the expectation. Holds are between-satellite against the pivot: the extra-wide lane from a satellite's second
call (the settle test's one-call wait), the L1/L2 wide lane from the epoch its formal sigma meets today's rule
(3 sigma <= 0.40 cycle, the fraction taken as 0).

| column | formal time to 10 cm, min | 3D formal sigma at 15 / 30 / 60 / 120 min, cm |
|---|---|---|
| (a) L1/L2 float, as today | 26.5 | 16.4 / 9.1 / 3.8 / 2.2 |
| (a') L1/L2, wide lane held (12 satellites, median decision at 17.2 min) | 26.0 | 16.2 / 9.0 / 3.8 / 2.2 |
| (b) + L5 float | 21.5 | 14.4 / 8.0 / 3.4 / 2.0 |
| (c) + extra-wide lane held | 21.0 | 14.2 / 7.9 / 3.4 / 2.0 |
| (d) + extra-wide lane and wide lane held (15 satellites, median decision at 3.0 min) | 14.0 | 9.2 / 5.8 / 3.2 / 2.0 |

Reading: L5 as float rows gives 5 minutes (the third code and phase); holding the extra-wide lane alone adds half a
minute, as the corrected sign says; the large step is (d): with the extra-wide lane held, the L1/L2 wide lane meets
today's rule at a median of 3.0 min instead of 17.2, and the two held wide lanes take the formal time from 26.5 to
14.0 min (47 % less). That table is the step's expectation; the 85 starts are the judge, and correlated code multipath
will lengthen every column, the wide-lane decisions most.

**The second witness's bar, restated.** Section 4 asked "no start worse by more than 2 cm on the second witness"; the 2 cm
was a chosen length. A same-engine control pair gives no spread here (the re-runs are identical), so the bar is a stated
test: per start, the epochs at which the arm holds a satellite the control does not; the arm's minus the control's 3D
error over those epochs, averaged in blocks of 10 minutes (the error's correlation time, so the blocks are about
independent); the start fails when the mean block difference exceeds t(n_b - 1; 1 - 0.01 / 85) times its standard
error (one-sided, alpha 0.01 over the 85 starts), n_b the number of blocks, at least 2. The other bars stay: 0 link-epochs
on integers that differ from the control's, and no start worse in settled error by more than the neutral spread
(0.19 mm, card NSP).

**The count.** No receiver differs between the two counts: section 4's own table lists 6 receivers with L5Q (BAKE, DAV1,
HARB, KOKB, POHN, SCRZ) and 11 with L5X, as card L5T does; the sentence under the table ("Ten record L5X and seven L5Q")
miscounted it, and the correction of the previous section already says so. The table and card L5T are right.

## 2026-12-02: builds U1 and U2 (default off), and their checks on the reference products

**U1, three-signal satellites do no harm** (commit `ee9cc91` on `user/gps-l5-2026-12-02`; engine
`gnss_processor_gl5u1202a.exe`, sha256[:16] 817536df1961109d). Two keys: `estimation.ambiguity_resolution.third_signal_float`
(a pair with signals beyond its primary bands is decided on its primary pair, the others left float) and
`processing.ssr_drop_unrecorded_third_signal` (a third-carrier signal without its phase-bias record has its band's code
and phase rows removed for the epoch, so the satellite keeps L1/L2 instead of being left out). Plain functions
`isThirdSignal`, `eraseBandObservables` (`realtime/ThirdSignal`); unit suite `ThirdSignal` (3 cases), the setup test's
field; 63 of 63 in the touched suites; two ledger rows, UNVALIDATED.

Checks, 3 h starts against `agu3_rpbx` (engine int1201u), the reference products carrying no L5 bias at all:

| run | arm | result |
|---|---|---|
| `_rap_u1i_147_bake` | the reference start, keys off | identical (`nom_td_gate --whole`) |
| `_rap_u1h_147_bake` | triple-frequency mode, band 5 in the GPS priorities, keys off (today) | every satellite with L5 left out by the unrecorded-satellite rule ("no phase-bias record for L5Q"); no corrected solution: 54.6 cm all run, no hold |
| `_rap_u1x_147_bake`, `_rap_u1x_145_wtzz`, `_rap_u1x_146_stpm` | the same with both U1 keys | L1/L2 held integers identical to the reference (0 differing link-epochs, no hold in one run that the other lacks); both traces identical; the rule removed 5,020 (BAKE) and 3,806 (WTZZ) observables on 2,510 and 1,903 satellite-epochs |
| `_rap_u1g_147_bake`, `_rap_u1f_147_bake` | triple, the phase-bias rule off so bias-less L5 phase stays as float rows; without and with `third_signal_float` | identical to each other: without an L5 phase bias the L5 signal never enters the resolver's satellite pairs (0 pair-epochs counted), and as float rows it harms the float solution (24 to 35 cm by half hour against 1.4 to 13 cm in `_rap_u1n_147_bake`, the same rule change on dual) |

The hypothesis of U1 is met: on the reference products the L1/L2 integers are those of the reference and the positions
are identical (no L5 row remains, because no L5 bias exists). The resolver half of U1 (an L1/L2/L5 pair decided on L1/L2
with L5 float) is reached only when L5 phase biases arrive, so its check waits for the network's L5 products; until
then the third-signal rule is the guard that matters (bias-less L5 rows cost the float decimetres).

**U2, the receiver code-bias reference that stands when no product names one** (commit `0e1b163` on its own branch
`user/rx-code-bias-stand-in-2026-12-02`, cut from `9b33eac`; merged into this branch as `f48f1f7` so that integration sees
one commit; shared with the network, card GL5, which merges the same commit). `ReceiverBiasResolver::referenceBandDigits`
(the product's pair, else with `estimation.receiver_code_bias_stand_in` the constellation's primary bands) and the narrow
rule in `resolveReceiverBias`: only a band outside the pair gets its IFB column (`GPS_IFB5`), the pair none; read with
`estimation.estimate_ifb`; one key arms the network and its built-in user. Unit suite `ReceiverBiasStandIn` (3 cases);
45 of 45 on the standalone branch, 48 of 48 merged; engine `gnss_processor_gl5u1202b.exe` (sha256[:16]
17f5c604536b716a). The name and signature were agreed with the network worker.

| run | arm | result |
|---|---|---|
| `_rap_u2d_147_bake` | the reference start + `estimate_ifb` + the stand-in key (dual) | both traces identical to `agu3_rpbx` (no band outside the pair, no column) |
| `_rap_u2t_147_bake` | triple + U1 + U2 | both traces identical to `_rap_u1x_147_bake` and to the reference (no L5 row survives without an L5 bias) |

The stand-in column starts at 0 with `filter.initial_std.code_bias` (the code-bias seed still needs a product pair);
the network side reports that this is fine there (the column is linear in the station's local block).

**From the network worker, for this card.** The wire already states the code pin pair to an outside user: the S record of
`products.txt` carries `cbpin=G:C1C-C2W`. A user could read its reference pair from there instead of from
`primary_bands`; both name L1/L2 for GPS today.

## 2026-12-02: the author's ruling on CODE products (the stand-in key of U2)

The stand-in key `estimation.receiver_code_bias_stand_in` (U2, above) exists because the network names its own code pin
pair and reads no CODE bias file. The author's ruling of 2026-12-02, relayed by the managing session at 11:18:

> "Yes, our network should use only its biases. We can compare against CODE biases if needed. The PPP user is safe to
> use all CODE products, as the independent check against our network when needed."

Consequences recorded for this card: the network and its built-in user use only the network's biases (the stand-in
reference stays the user's rule when no product names a pair); a standard PPP run on CODE products at the same receiver
is an approved independent witness, for instance for a hold the control lacks (the position with the new hold against
the CODE-PPP position over the same minutes); only days with CODE products on disk qualify; CODE's day-146 bias file
carries no GPS band-5 bias, so that witness is two-carrier only on that day.

## 2026-12-02: the extra-wide-lane keys (items 1 to 3) and candidate (b)

Four keys, each default off, identical when off, one ledger row each (UNVALIDATED), all on `user/gps-l5-2026-12-02`:

| key | commit | what it does | edge in | edge out |
|---|---|---|---|---|
| `estimation.ambiguity_resolution.ewl_decided_first` (with `extra_signals`) | `18d856e` | every epoch, before the wide and narrow lanes, the float extra-wide lanes (GPS L2/L5, 5.86 m) of the unheld pairs form one call decided by the pair form's four tests (fit at `gate_alpha`, odds at ln 1e6 per row, settle, common fraction); an admitted call is held as one pseudo-observation per row, and the later steps read the held state | the call admitted (held, counted) | contradicted (\|e − E\| > `hold_release_cyc`, satellite refloated), absent, lost (formal sigma past a quarter cycle) |
| `estimation.ambiguity_resolution.band5_unsettled_response` | `21bdd42` | while a satellite's third-signal bias is marked unsettled (`signal_integer` 0), its third-signal phase leaves the update, its code kept; with the key above its extra-wide lanes are not decided and a hold on them is released ("unsettled") | entry, logged and counted | return with a fresh ambiguity, logged and counted |
| `estimation.ambiguity_resolution.ewl_pivot_handover` | `eda5093` | the first epoch at which a constellation has a third-carrier satellite and its single-difference pivot has none, one forced handover excluding the satellites without it (once per constellation per run) | the request, logged | (one event) |
| `processing.ssr_unsettled_phase_out` (candidate (b)) | `959cc5e` | the phase of any signal on any band whose bias is marked unsettled leaves the update, its code kept; also fixes the band-5 returns counter (a satellite that set is not a return) | entry per signal, counted | return with a fresh ambiguity, counted |

Unit suites `EwlFirst` (6 cases on synthetic three-carrier epochs of known integers) and `ThirdSignal` (7 cases); 76 of
76 in the touched suites at `959cc5e`. Engines: `gnss_processor_gl5u1202c.exe` (item 1, sha256[:16] 2a77407683eb6734),
`gl5u1202e` (item 2, b259175070874657), `gl5u1202f` (item 3, 5a3db053c2185939), `gl5u1202g` (candidate (b),
d208ffc5b4ede24b).

### Replays on float-L5 network products (engine `gl5u1202e`)

The user starts at the products' first epoch, so hour 1 is the network's own ignition. Median 3D by hour; every run exit 0.

| run | arm | simulator SZZ000SIM, products `_rap_gl5r_s_6`, hours 1 to 6 (cm) | hold share |
|---|---|---|---|
| `_rap_l5d_s6` | dual | 120.9 16.6 5.5 3.3 2.9 2.1 | 54 % |
| `_rap_l5t0_s6` | three-band as card GL5 ran it | 103.7 55.7 49.1 38.2 90.2 82.2 | 0 % |
| `_rap_l5tb_s6` | + `estimate_ifb` | identical to `l5t0` | 0 % |
| `_rap_l5t_s6` | + U1 + `band5_unsettled_response` | 105.9 13.2 5.4 3.5 3.1 2.0 | 54 % |

At WTZZ (day 146, products `_rap_gl5r_n146_2`, 2 h, no hold in any arm): dual 167.4 42.8 cm, three-band as run by card
GL5 135.9 76.0, with `estimate_ifb` identical, keyed 152.9 41.5. The hypothesis holds: with the keys the three-band user
is no worse than dual at any hour. The receiver delay was not missing (the network posture forces `estimate_ifb` into the
user's copied configuration, hence `l5tb` = `l5t0`), and no satellite was dropped (all L5 biases present). The cause was
the unsettled L5Q bias: its counter steps at every emission and the user resets the ambiguity at each step (6,021 L5Q
resets in `l5t0_s6`; 0 with the response, which leaves the phase out on 6,050 satellite-epochs).

### The reset path (code and evidence)

At a counter step `RealTimeEngine::resetOnPhaseBiasDisc` calls `StateManager::resetAmbiguity` (value kept, row and column
zeroed, variance `initial_std.ambiguity`², re-seed marked); the re-seed takes that epoch's phase with variance 1e6, so no
stiff seed is created (standing invariant 1 is not the failure). The departure is the pivot: `PivotManager::isPivotDisturbed`
reads any pivot column variance above 1e-12 as a disturbance, so a reset of the pivot's own ambiguity forces a handover
and a re-referencing of the frame. In `_rap_l5t0_s6`: 8,357 resets, 817 on the pivot (G15 and G12); in 191 of 720 epochs
no frozen pivot column on any signal, L1/L2 included (720 of 720 in the dual and keyed users). `_rap_l5tf_s6` (built-in
plus `third_signal_float` only) is identical to `l5t0` to the last digit, and the key counted 0 pair-epochs: L5 never
reaches the pairs.

In the reference set `agu3_rpbx` (85 starts, `reset_census.py`, `reset_census_rpbx.txt`): 70 resets in 29 starts, 32 in
the first hour, 0 on the pivot, in L1/L2 pairs of one satellite at one minute (datum events). The path is nearly idle
there because those users start after the network has converged. A dual user started at the network's ignition pays it:
2,336 L1/L2 resets, 1,858 in the first hour, 200 on the pivot.

Two repairs were named: (a) keep the pivot column frozen and refloat that signal's single differences, no handover
(owed, not built); (b) the unsettled response on every band (built, `959cc5e`).

### Candidate (b), its checks (engine `gl5u1202g`)

| run | against | result |
|---|---|---|
| `_rap_ubr_147_bake`, `_rap_ubr_145_wtzz`, `_rap_ubr_146_stpm` | `agu3_rpbx` | both traces identical (the reference products mark no bias unsettled: 0 rows left out) |
| `_rap_l5db_s6` (dual at ignition, products `_rap_gl5r_s_6`) | `_rap_l5d_s6` | hours 1 to 6: 122.6 33.5 6.4 3.5 2.9 2.1 cm against 120.9 16.6 5.5 3.3 2.9 2.1; first hold 167.5 against 165.5 min; time to 10 cm 145.5 both; hold share 53.5 against 54.0 %; 2,334 phase rows left out, 30 signals left, 26 returned |

The hypothesis (the first hour improves, later unchanged) is falsified: hour 1 is unchanged and hour 2 worse by 17 cm.
Leaving out the phase of every unsettled L1/L2 bias at ignition removes more information than the resets cost. The key
stays default off and is not proposed; on the third band, `band5_unsettled_response` remains the response. Candidate (a)
is owed.

### Truth test bed (items A1 to A3)

The bed: `products_truth.py` writes the simulator's truth in the wire's form (the IGS clock datum the simulator used, C = 0,
B and P the truth observable-specific biases, every phase bias integer, every satellite every epoch). Grader
`tb_grade.py`: held ambiguity against truth, with the wind-up re-base (each arc after a gap carries k = round(w_truth) at
its first epoch: the receiver restarts its wind-up inside (−0.5, 0.5], the truth runs through the gap).

A1. Every held integer is right in every run, two and three carriers, three receivers (held samples: `tb_d_s2` 507,
`tb_te_s2` 506, `tb6d_szz` 3,367, `tb6e_szz` 3,408, `tb6d_s05` 3,798, `tb6e_s05` 3,855, `tb6d_s10` 3,306, `tb6e_s10`
1,985; 0 off, median |R| 0.000 cycle). Extra-wide-lane holds: 143 right, 0 wrong. The one "wrong" G12 hold of the first
grade was the truth wind-up across a 52-minute data gap (01:29:30 to 02:22:00), one cycle on every carrier.

A2. Formal against engine, SZZ, two carriers, from 00:31 (`gl5u_formal.py`: kinematic, free ionosphere, white noise):

| | formal, fixture noise (0.30 m / 0.5 mm) | formal, armed noise (0.30 m / 2 mm) | engine (`_rap_tb_d_s2`) |
|---|---|---|---|
| time to 10 cm | 9.5 min | 23.0 min | 61.5 min |
| first wide lane | 4.0 min (median 5.8) | 4.0 (5.8) | 6.5 min (median about 9.5) |
| first narrow lane decidable / fixed | 7.0 min (median 19.2) | 15.5 min (median 42.0) | 70 min (first fix 01:41:00) |

Before its first fix the engine ended: ratio_low 99, pair_frac 15, success_rate 13, min_epochs 10, no_nl_candidate 2.
The float itself is 2.7 times slower than formal at its own noise; part is the simulator's coloured noise (phase colour
5 mm and code multipath, both with τ 300 s), which the formal model omits.

A3. Three carriers give no time gain on this bed: time to 10 cm dual against three-carrier SZZ 61.5 / 61.5, S05 23.5 /
23.0, S10 56.5 / 57.0 min. The wide lane is decided at 6 to 10 minutes here (the formal gain on BAKE came from a wide
lane at 17 minutes) and the narrow lane's ratio test is the bottleneck, which the extra-wide lane does not touch. The
engine's wide-lane decision reads the held extra-wide lanes (held from 00:37:00). The releases counted "absent" are
changes of the AR reference satellite (G13 to G15 at 00:59:30), each re-held in the same epoch with the same integers:
harmless, re-keying by satellite owed. Open: `tb6e_s10` loses every hold from 04:15 to 05:30 (hold share 58.8 % against
dual's 79.0 %), the pair test refusing fractions of 0.22 to 0.31 against reference G09, while every extra-wide-lane hold
is right.

## 2026-12-02: the ratio test (what it protects, its replacement, the arms)

Order of the managing session after A1 to A3. Two keys, default off, one commit each: the log-only
`estimation.ambiguity_resolution.log_search_candidates` (`4adf478`: one NLCAND line per narrow-lane search, each pair's
float and best integer N_1, its wide lane and the two squared norms) and `estimation.ambiguity_resolution.ratio_odds_form`
(`66efd8b`: the test s2 / s1 ≥ 5 replaced by searchLogOdds(s1, s2) = (s2 − s1) / 2 ≥ ln 1e6, the ring fix's level, with a
run-end line). Engine `gnss_processor_gl5u1202h.exe` (sha256[:16] 255ca165b78ecce4). Tools: `tb_gates.py` (each search's
best set against truth, with the wind-up re-base, by the epoch's ending), `tb_oracle.py`, `grade_pairs.py`.

### 1. What each gate protects on the truth bed (dual, 6 h, from 00:31)

The arms `_rap_tbl_{szz,s05,s10}` (the truth bed with the log key) have both traces identical to `_rap_tb6d_*`. Each epoch's
ending is the battery's first refusal (ratio, success rate, pair tests) or the fix; "right" means every pair's best N_1
and wide lane equal the truth.

| ending | SZZ: epochs, best set right / wrong | S05 | S10 |
|---|---|---|---|
| fixed | 573: 573 / 0 | 551: 551 / 0 | 439: 439 / 0 |
| ratio_low | 99: 42 / 57 | 68: 54 / 14 | 143: 100 / 43 |
| pair_frac | 23: 23 / 0 | 44: 44 / 0 | 101: 101 / 0 |
| success_rate | 13: 5 / 8 | 43: 42 / 1 | 24: 23 / 1 |
| min_epochs, no_nl_candidate (before the search) | 10, 2 | 10, 4 | 10, 3 |

No fix of a wrong set in any run (failures 0). The ratio test refused 196 right sets (its cost) and 114 wrong sets (its
protection), and admitted 10 wrong sets (8, 1, 1) that the success-rate test then refused. The pair tests refused only
right sets (168, all cost on this bed; before the first fix they are the settle or common-fraction condition, 15, 0 and
1 epochs). Every best set wrong had a wide lane right and the narrow lane off by one to four cycles, mostly against the
reference satellite of the time.

### 2. The field (the reference starts, no run)

From the `agu3_rpbx` traces (`first_hold_waits.py`, `first_hold_waits_rpbx.txt`): first hold median 59.5 min (quartiles
46.5 and 91.0), 79 of 85 starts hold. Before the first hold, median per start: ratio_low 76 epochs (8,078 in all),
success_rate 29, min_epochs 10, no_nl_candidate 4, pair_frac 0. On the truth bed: ratio_low 99, success_rate 24.

### 3. The replacement: statistic, null, level

Statistic: the log-likelihood ratio of the best integer candidate against the second, (s2 − s1) / 2, s the squared norms
of the search. Null: a Gaussian float with the searched covariance (the floored formal matrix the ratio already uses);
under it, with a flat prior over the integers, exp((s2 − s1) / 2) is the posterior odds of the best set against the
second. Level: ln 1e6, the level of the ring fix and of the pair form's small-call rule (no new constant). The ratio has
no stated level, and since s1 grows with the number of pairs, a fixed 5 demands more separation the more satellites are
searched. The fixed failure-rate test was not chosen: it needs simulated tables per dimension and a failure-rate
constant, and it rests on the same covariance.

What it assumes, measured. The odds are honest only if the covariance is. On the truth bed (2,121 searches of the three
receivers, best set against truth):

| log-odds | searches | right | fraction right | formal (two candidates) |
|---|---|---|---|---|
| 0 to 1 | 76 | 20 | 0.26 | 0.50 |
| 1 to 2 | 55 | 15 | 0.27 | 0.73 |
| 2 to 3 | 24 | 12 | 0.50 | 0.88 |
| 3 to 4 | 21 | 14 | 0.67 | 0.95 |
| 4 to 5 | 26 | 17 | 0.65 | 0.98 |
| 5 to 13.8 | 141 | 141 | 1.00 | above 0.99 |
| 13.8 and above | 1,778 | 1,778 | 1.00 | 1.00 |

Below 5 the formal covariance is over-confident, as the float's 2.7-fold slowness against formal (A2) said: the largest
log-odds on a wrong set is 4.79, 0.70 and 2.16, a factor 2.9 under the level. The searches are correlated in time (the
wrong ones come from a few events), so the bins are not independent samples.

What protects the first fix of a start: the success-rate test on the same matrix, the pair sigma test, the settle
condition (a run of settled epochs per pair) and the common-fraction condition, and min_epochs. Under either form the
battery fixed no wrong set.

### 4. Arms

Truth bed (`_rap_tbo_{szz,s05,s10}`, the odds form): every held integer right (3,367, 3,798 and 3,306 held samples, 0
off, median |R| 0.000 cycle); the odds form admits no wrong set. First fix, first hold and time to 10 cm are unchanged:

| receiver | first fix, ratio / odds | time to 10 cm, ratio / odds | best set right, and right for 10 min from |
|---|---|---|---|
| SZZ | 69.5 / 69.5 min | 61.5 / 61.5 | 38.5, 38.5 min |
| S05 | 62.5 / 62.5 | 23.5 / 23.5 | 7.0, 16.0 |
| S10 | 75.0 / 75.0 | 56.5 / 56.5 | 6.5, 25.5 |

Where the two forms differ, the endings swap and the fix does not move: 68 epochs the ratio admitted and the success-rate
test refused are refused by the odds form; 35 epochs the ratio refused and the odds form admits are refused by the pair
test in the same epoch. Before the first fix the right best sets had a median log-odds of 9.7, 6.4 and 6.3: the right set
is found 30 to 50 minutes before the float is sure of it at 1e6 to 1. The minutes are lost to the evidence, not to the
form of the test.

E26 starts (`_rap_rto_{147_bake,145_wtzz,146_stpm}` against `agu3_rpbx`, 3 h, exit 0):

| start | first hold min | to 10 cm min | settled cm | hold share after hour 1 % | epochs holding what the control does not, median 3D arm / control cm | searches: ratio only / odds only |
|---|---|---|---|---|---|---|
| BAKE 147 | 46.5 / 46.5 | 26.0 / 26.0 | 1.5 / 1.5 | 95.0 / 95.0 | 0 | 43 / 0 |
| WTZZ 145 | 118.5 / 101.0 | 56.0 / 70.0 | 3.5 / 1.8 | 51.2 / 65.8 | 32: 1.4 / 1.5 | 36 / 13 |
| STPM 146 | 52.0 / 52.0 | 15.0 / 15.0 | 5.0 / 5.0 | 100.0 / 100.0 | 0 | 43 / 0 |

On the field the odds form is the stricter test: it refuses searches the ratio admits (small s1, large ratio, small
separation) and admits few that the ratio refuses. At WTZZ that delays the first hold and lowers the hold share; the
second witness is clean (1.4 against 1.5 cm while holding what the control lacks).

**Verdict.** The ratio test is the first refusal but not the binding constraint: an honest odds test at the inherited
level fixes at the same epoch on the truth bed and later on the field. The minutes before the first fix are set by the
float's evidence (its covariance over-confident below log-odds 5), so a gain must come from information that tightens
the float (the third carrier's code at ignition, the network's ionosphere for the user) or from a covariance calibrated
in the run, not from a looser gate. `ratio_odds_form` stays default off and is not proposed for arming; the log key stays
as the instrument.

## 2026-12-02: a known ionosphere and an honest covariance (where the minutes can come from)

Order of the managing session of 12:45, with the field reading added at 12:55 after the author's "Yes, ionosphere
next" (the network ionosphere for the user comes after L5 integers and before all channels). No key was added; every
arm uses existing keys. Engine `gnss_processor_gl5u1202h.exe` on the truth bed, the reference engine
`gnss_processor_int1201u.exe` at WTZZ.

### 1. A known ionosphere

**Formal** (`gl5u_formal.py --iono SIG --iono-mode`, case (a): L1/L2 float, the wide lane not held; the user's armed
noise 0.30 m / 2 mm; a narrow lane is decidable at the level when its sigma is at most 0.19 cycle, the log-odds
1 / (2 s²) of ln 1e6). Two forms bracket the network's error: white (the slant delay observed every epoch with an
independent error, the form of the engine's path) and constant (the known part removed, the error a constant per arc,
no process noise). First narrow lane decidable (median over the satellites) / time to 10 cm, minutes:

| known to | SZZ, white | SZZ, constant | BAKE 147, white | BAKE 147, constant |
|---|---|---|---|---|
| free | 33.5 (52.8) / 23.5 | | 34.0 (78.5) / 26.5 | |
| 2 cm | 7.5 (20.0) / 14.0 | 5.0 (18.8) / 7.0 | 6.5 (41.2) / 13.0 | 7.0 (26.2) / 6.5 |
| 5 cm | 9.0 (23.0) / 14.5 | 20.0 (29.0) / 7.5 | 8.0 (43.5) / 14.0 | 19.5 (47.5) / 7.0 |
| 10 cm | 12.0 (30.0) / 15.5 | 26.5 (33.5) / 8.5 | 12.5 (48.0) / 14.5 | 23.0 (55.0) / 7.5 |
| 30 cm | 24.0 (43.0) / 18.0 | 27.5 (34.2) / 9.0 | 26.0 (65.0) / 17.0 | 24.0 (57.5) / 8.5 |

The constant form's short time to 10 cm comes mostly from removing the ionosphere's random walk, not from the sigma.

**Engine on the truth bed** (`_rap_tbi{02,05,10,30}_{szz,s05,s10}`, 2 h; the fixture's true slant delay on L1,
`truth_atmo.csv` `I_L1_m`, plus white noise of the stated sigma, written as a network logs folder by
`make_iono_truth.py` and applied by card IOF's path with `iono_file_combine` single and the sigma as its table; the free
column is `_rap_tbl_*` over the same two hours). The path applies the rows (SZZ at 2 cm: 1,578 rows in 240 epochs, 11
beyond 2 sigma). Every held integer is right in every run.

| receiver, known to | first fix min | best set right for 10 min from | time to 10 cm min | log-odds < 5: right / wrong |
|---|---|---|---|---|
| SZZ free | 69.5 | 38.5 | 61.5 | 13 / 65 |
| SZZ 2 / 5 / 10 / 30 cm | 57.0 / 57.5 / 68.0 / 70.5 | 10.5 / 10.0 / 11.0 / 30.0 | 58.0 / 58.0 / 61.0 / 59.5 | 41/15, 46/10, 41/14, 29/29 |
| S05 free | 62.5 | 16.0 | 23.5 | 29 / 15 |
| S05 2 / 5 / 10 / 30 cm | 60.5 / 51.0 / 50.0 / 60.0 | 8.0 / 8.0 / 8.5 / 10.5 | 23.5 / 17.0 / 17.0 / 25.0 | 16/5, 16/4, 16/4, 16/10 |
| S10 free | 75.0 | 25.5 | 56.5 | 36 / 44 |
| S10 2 / 5 / 10 / 30 cm | 63.0 / 63.0 / 63.5 / 64.5 | 21.5 / 21.0 / 21.0 / 21.0 | 39.0 / 44.0 / 44.0 / 54.0 | 36/36, 34/33, 36/34, 39/42 |

One search with a wrong best set reached log-odds 5 or more (S10 at 2 cm); it was not fixed. A known ionosphere finds
the right set much sooner (SZZ 10.5 against 38.5 min), but the first fix moves by 2 to 13 minutes only, and stays near
an hour: the searched floats still sit up to 0.4 cycle off their integers (s1 of 8 to 17 on five pairs at SZZ 2 cm), so
the confidence the tests need comes late. The formal model, white in time, expects the first decision at 7.5 to 12 min.
The upper bound of the network's ionosphere on this bed is therefore set by the covariance as much as by the sigma.

### 2. The field reading, WTZZ on the five E26 days

Arms `_rap_iop_<doy>_wtzz` (ionosphere-fixed: the site pair WTZR00DEU and WTZS00DEU, `combine` pair) and
`_rap_iow_<doy>_wtzz` (ionosphere-weighted: the plane over GOPE, GOP6, LEIJ, GRAZ, FFMJ, POTS, WROC, PTBB, BOR1),
each the `agu3_rpbx` start at WTZZ plus card IOF's 30-degree arm settings (`px`, `wx`: cut 30 degrees at the network
receiver, test_k 4, return after 4 epochs, the GPS sigma table of that day from card IOF), reading the traces of the
reference networks `_rap_sfc_n<doy>_6`. The adopted gates stand (card IOF's opened search is not used). Arm / control:

| day | arm | first hold min | to 10 cm min | to 5 cm min | settled cm | hold share after hour 1 % | link-epochs on differing integers |
|---|---|---|---|---|---|---|---|
| 143 | pair | 65.5 / 133.5 | 21.0 / 46.0 | 49.0 / 122.0 | 1.2 / 4.6 | 94.6 / 38.8 | 0 of 455 |
| 143 | plane | 76.5 / 133.5 | 40.0 / 46.0 | 70.0 / 122.0 | 1.9 / 4.6 | 86.2 / 38.8 | 0 of 1,026 |
| 144 | pair | 61.5 / 60.0 | 13.5 / 25.5 | 17.0 / 43.0 | 2.4 / 3.2 | 95.8 / 38.3 | 0 of 507 |
| 144 | plane | 59.0 / 60.0 | 14.0 / 25.5 | 41.0 / 43.0 | 2.4 / 3.2 | 100.0 / 38.3 | 0 of 817 |
| 145 | pair | 65.0 / 101.0 | 42.0 / 70.0 | 64.5 / 100.5 | 1.9 / 1.8 | 95.0 / 65.8 | 0 of 874 |
| 145 | plane | 103.0 / 101.0 | 68.5 / 70.0 | 86.5 / 100.5 | 2.4 / 1.8 | 64.2 / 65.8 | 0 of 1,467 |
| 146 | pair | 62.5 / 89.0 | 18.5 / 36.5 | 35.0 / 76.5 | 1.3 / 2.0 | 97.1 / 75.8 | 0 of 1,315 |
| 146 | plane | 71.0 / 89.0 | 17.0 / 36.5 | 34.5 / 76.5 | 1.6 / 2.0 | 90.8 / 75.8 | 0 of 2,067 |
| 147 | pair | 58.5 / 80.0 | 30.5 / 59.5 | 54.0 / 70.5 | 1.9 / 2.6 | 97.5 / 83.3 | 0 of 1,596 |
| 147 | plane | 60.0 / 80.0 | 30.5 / 59.5 | 57.0 / 70.5 | 2.8 / 2.6 | 100.0 / 83.3 | 0 of 2,686 |

The site pair halves the time to 10 cm on every day (median 21.0 against 46.0 min) and to 5 cm (49.0 against 76.5),
holds sooner on four days (day 144 level) and lifts the hold share after the first hour to 95 to 98 %. The plane is
sooner to 10 cm on four days (day 145 level) and later to its first hold on day 145. No held integer differs from the
control's (`g2_integrity.py --one`). Over the epochs at which the arm holds a satellite the control does not, the arm's
median 3D error is 1.1 to 1.9 cm against the control's 2.9 to 6.7 cm (one exception: plane day 145, 2.1 against 1.5).

Independent witness (`code_ppp_witness.py`, the CODE-product standard PPP the author approved, `_rap_agu3_pppGps0_<doy>_wtzz`:
GPS only, float, CODE final orbit, clock and bias of the day). The PPP's height carries a constant offset of 24 to 30 cm
against the reference coordinate after its convergence (a vertical convention of that set-up, not examined here), so
the witness is horizontal: over the pair arm's new-hold epochs from minute 120, the arm and the CODE PPP agree to 1.8 cm
(day 143, 144 epochs in all from 65.5 min) and 1.2 cm (day 146, 55 epochs from 62.5 min).

Caveat: card IOF's sigmas are tables measured on other days, a form the author has since ruled out. A same-epoch sigma
for the network's ionosphere is being measured by the rehost-frame worker; this reading shows the size of the gain on
the GPS-only reference, and the arms are repeated with that sigma when it exists.

### 3. An honest covariance

The fixture's time-correlated terms (`scenario_summary.json`): phase colour 4.9 mm at zenith, Gauss-Markov, tau 300 s,
common to both bands; code multipath 2 cm (L1) and 3 cm (L2), tau 300 s; white noise 0.30 m and 0.5 mm. The user has
no time-correlated state (the phase-colour state of `StateManager` is the network's only), so the form the code
supports is the white-noise inflation: a Gauss-Markov term of sigma s, sampled every dt, has the long-average variance
of white noise of variance s² (1 + ρ) / (1 − ρ), ρ = exp(−dt / tau) = exp(−0.1), a factor of 20.0. Phase:
sqrt(0.5² + 20 × 4.9²) = 21.9 mm (the user's 3 mm today); code: sqrt(0.30² + 20 × 0.025²) = 0.32 m. Arms
`_rap_tbn_*` (the ratio form) and `_rap_tbno_*` (the odds form), 6 h.

Neither fixes in 6 h on any receiver, and the float never reaches 10 cm: its stated 3D sigma stays at 20 to 23 cm while
its error is 7 to 9 cm (SZZ), and the success-rate test refuses 537 epochs. The inflation is right for averaging a
constant over many tau, not for a kinematic position re-estimated every epoch, whose per-epoch noise it overstates
about 4.5-fold. The calibration against truth (2,121 and 2,107 searches of the three receivers):

| log-odds | 3 mm white (today), right / searches | 21.9 mm white (inflated) |
|---|---|---|
| 0 to 1 | 20 / 76 (0.26) | 113 / 263 (0.43) |
| 1 to 2 | 15 / 55 (0.27) | 198 / 198 (1.00) |
| 2 to 3 | 12 / 24 (0.50) | 309 / 309 (1.00) |
| 3 to 4 | 14 / 21 (0.67) | 267 / 267 (1.00) |
| 4 to 5 | 17 / 26 (0.65) | 201 / 201 (1.00) |
| 5 to 13.8 | 141 / 141 | 860 / 860 |
| 13.8 and above | 1,778 / 1,778 | 9 / 9 |

Answers. The odds do not become honest: below 5 they swing from over-confident to under-confident (from log-odds 1
every best set is right where the formal model expects 73 to 98 %), and only 9 searches reach the level. The first fix
moves later (never in 6 h) at the inherited level. No single white sigma is honest at every horizon on this bed, so a
noise table by identity of white sigmas is not the lever for the first fix; the measured case is for a time-correlated
state in the user (a Gauss-Markov phase term per line of sight, as the network carries), which is code work in the
user's state layout and not built here.
