# GL5U3: the fixing user on all GPS channels, and the three-band E26 row (GL5U2 continued)

**STATUS**

- **id:** GL5U3
- **topic:** user-ar
- **status:** open
- **summary:** Card GL5U2 continued (GL5U2 at the size bar). Pre-registered 2026-12-03 at the managing session's order
  of 17:05. Records: which GPS channels the 17 held-out receivers observe per band on 2026 days 143 to 147, which of
  them the user models today, and which biases a second channel on a band would need from the network (the reading
  for the roadmap step "all channels"); and the user side of the three-band E26 row (85 user starts against
  `agu3_rpbx`) when the reference session reports it.
- **dates:** 2026-12-03 (pre-registration; the channel reading, section 1; why the three-band row holds less, section 2; the dual control on the three-band products and the WUH2 case, section 3; why the WUH2 user took and kept a wrong fix, section 4; what disturbs the three-band user's pivot, section 5; the old fraction cap and an odds bound, section 6; the MW zero-estimate rule and the per-pair odds gate in force, section 7; the rule's bound, single-carrier slips, the two-band reference and the row's own wrong-looking holds, section 8; the missed slip on the user's pivot, its response and the WUH2 release, section 9).
- **knobs / posture:** none armed. Section 7 runs two new keys, default off and UNVALIDATED in the ledger: `estimation.cycle_slip.mw_zero_slip_is_outlier` and `estimation.ambiguity_resolution.nl_pair_odds_gate`; section 9 a third, `estimation.innovation_identification_pivot_handover`.
- **code:** branch `user/mw-zero-slip-2026-12-03` at d0a82d7 (from int 7e8ad39; engine `gates/exe/x64-Release/gnss_processor_mwz1.exe`), unit suites MwZeroSlip and PairOddsGate; section 9 at f669697 (engine `gnss_processor_mwz6.exe`), unit suite InnovationPivotHandover. Tools under `D:/GnssProcessorSupport/runs_gps/_user/dfg/`: `channels.py` (output `channels.txt`), `tb_grade_inj.py`, `grade_sets.py` (output `grade_sets_1203.txt`).
- **run dirs:** none (RINEX files under `C:/GnssProcessor/data/2026-<doy>/obs/`, network products
  `D:/GnssProcessorSupport/runs_gps/_rap_sfc_n143_6/products.txt`).
- **source:** the managing session (`local_b007c645`), order of 2026-12-03 17:05 after card GL5U2's rulings (the
  anchor, its screen and the row-error state stay built and off).

**Outcome.** Open. Every one of the 17 receivers tracks three GPS signals beyond what the user models: the civil L2
channel (L2X at JAVAD and Trimble, L2L at Septentrio, L2S at the Leica) on 80 to 88 % of satellite-epochs, L5 (X or Q)
on 57 to 67 %, and L1C (L1X or L1L) on about 30 % at 13 of them. The user models L1 C/A and L2W only, and the reference
network publishes biases for C1C, C1W, C2W, L1C and L2W only. A second channel on band 2 needs its code bias and a
phase bias from the network, but no phase shift (card L2Q: L2C and L2W phases aligned). Section 7: the MW zero-estimate
rule alone brings the three-band row's hold share from 73.4 to 77.6 %, above the dual control's 76.6 %, with every
injected truth-bed slip still caught and 0 differing held integers; the per-pair odds gate removes the WUH2 day-146
wrong hold but costs 7 to 8 points of hold share and delays the first hold by a median 17.8 to 22.5 minutes.
Section 8: none of the rule's L1-lane dismissals was a slip (raw phase), single-carrier slips are caught at the same
epoch with and without it, and the two-band reference is unchanged by it; a +1 L1 cycle on the user's BSSD pivot is
missed with or without the rule (an earlier defect, 0.4 to 1.2 m until the end of the run). Section 9: with a new key
the pivot the identification names gets a forced handover and the old pivot's reset; 24 of 24 truth-bed pivot slips are
caught at the epoch with 0 held samples off, and the 85 field starts are unchanged.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. 2026-12-03: which GPS channels the held-out receivers observe, and what a second channel would need

From each receiver's RINEX 3 files of days 143 to 147 (`channels.py`): the share of GPS satellite-epochs that carry a
value, median over the five days, for every GPS observation type of the header; a channel is listed at 1 % or more.
Phase and code shares agree within a few points, so the phase channels stand for both.

| receiver | receiver type | band 1 | band 2 | band 5 |
|---|---|---|---|---|
| WTZZ00DEU | JAVAD TRE_3 DELTA | L1C 100, L1W 99, L1X 30 | L2W 99, L2X 85 | L5X 63 |
| ARHT00ATA | JAVAD TRE_3 DELTA | L1C 100, L1W 99, L1X 29 | L2W 99, L2X 86 | L5X 64 |
| ASCG00SHN | TRIMBLE ALLOY | L1C 99, L1X 32 | L2W 97, L2X 86 | L5X 67 |
| BADG00RUS | JAVAD TRE_3 DELTA | L1C 100, L1W 98 | L2W 98, L2X 87 | L5X 65 |
| BAKE00CAN | SEPT POLARX5S | L1C 100, L1W 100 | L2W 100, L2L 87 | L5Q 66 |
| CEDU00AUS | TRIMBLE ALLOY | L1C 97, L1X 31 | L2W 97, L2X 88 | L5X 65 |
| CHTI00NZL | TRIMBLE ALLOY | L1C 100 | L2W 98, L2X 87 | L5X 67 |
| DAV100ATA | SEPT POLARX5 | L1C 99, L1L 31 (C1W 99) | L2W 99, L2L 87 | L5Q 65 |
| HARB00ZAF | SEPT POLARX5TR | L1C 97, L1L 30 (C1W 97) | L2W 97, L2L 86 | L5Q 65 |
| KOKB00USA | SEPT POLARX5TR | L1C 95, L1L 29 (C1W 94) | L2W 94, L2L 83 | L5Q 57 |
| POHN00FSM | SEPT POLARX5 | L1C 92, L1L 31 (C1W 92) | L2W 92, L2L 80 | L5Q 66 |
| QUIN00USA | JAVAD TRE_3 DELTA | L1C 100, L1W 98, L1X 29 | L2W 98, L2X 84 | L5X 63 |
| SCRZ00BOL | LEICA GR10 | L1C 99 | L2W 99, L2S 87 | L5Q 62 |
| STPM00SPM | TRIMBLE ALLOY | L1C 100, L1X 31 | L2W 98, L2X 87 | L5X 66 |
| UTQI00USA | JAVAD TR_G3TH | L1C 100, L1W 90, L1X 10 | L2W 90, L2X 87 | L5X 64 |
| WUH200CHN | JAVAD TR_2S | L1C 98, L1W 94, L1X 29 | L2W 94, L2X 86 | L5X 65 |
| CIBG00IDN | TRIMBLE ALLOY | L1C 99, L1X 31 | L2W 99, L2X 88 | L5X 65 |

(In brackets: a code channel without its phase channel. The Septentrio receivers write C1W but no L1W.)

**What the receivers observe.** On band 1 every receiver has L1 C/A (L1C, 92 to 100 %); the semi-codeless P(Y) on L1
(L1W) appears at the six JAVAD receivers and BAKE, and as code only (C1W) at four Septentrio receivers; the new
civil L1C signal (L1X at JAVAD and Trimble, L1L at Septentrio) at 13 of 17 receivers on 29 to 32 % of satellite-epochs
(10 % at UTQI), consistent with the share of the sky that is GPS III; BADG, BAKE, CHTI and SCRZ do not record it. On band 2 every receiver
has the semi-codeless L2W (90 to 100 %) and the civil L2 channel on 80 to 88 % (the satellites from block IIR-M on), in
three spellings: L2X (M+L) at JAVAD and Trimble, L2L (L) at Septentrio, L2S (M) at the Leica. On band 5 every receiver
has L5 on 57 to 67 % (blocks IIF and III), L5X (I+Q) at JAVAD and Trimble, L5Q at Septentrio and the Leica. No receiver
records L5I alone.

**What the user models today** (the reference user `agu3_rpbx`): `processing.frequency_mode` dual,
`processing.channel_mode` single, the canonical signal by priority: band 1 C1C / L1C (L1 C/A), band 2 C2W / L2W. One
channel per band; the civil L2, L1C and L5 channels are read and dropped. The engine already has
`processing.channel_mode` "all" (every tracking attribute per band its own observation) and the three-carrier path of
cards GL5U and GL5U2 (L5 as a third band, one channel).

**What the network publishes** (the reference products `_rap_sfc_n143_6`, day 143): GPS code biases for C1C, C1W and
C2W, phase biases for L1C and L2W, nothing else, and no declared signal roster (no N record). The three-band simulator
products of card GL5 add C5Q and L5Q. Galileo is published per phase family (`network.phase_families`: E:L1X=L1C,
E:L5X=L5Q, a member's P record repeating its identity's value).

**What a second channel on a band would need from the network:**

- **Band 2, civil L2 (L2X, L2L, L2S) beside L2W.** Phase: card L2Q (2026-11-06) measured the L2C minus L2W fraction at 0
  at every receiver type (294 stations, 34,482 arcs; station offsets -0.007 to +0.018 cycle, the satellite part at most
  0.004 cycle), so the civil L2 phase needs no quarter-cycle shift and can share the L2W phase bias as a GPS phase
  family (G:L2L=L2W, the same mechanism as Galileo's), the receiver offsets left to the user's own phase bias. Code: its
  own code bias (C2L, C2X or C2S against C2W differ by the satellite's code bias between the two signals, which bias
  products list separately; not measured here), which the network estimates only if its stations' civil L2 code
  enters the solution; the three spellings are one signal
  (the L code at Septentrio, M+L at JAVAD and Trimble, M at the Leica) up to a receiver-dependent part.
- **Band 1, L1C (L1X, L1L) beside L1 C/A.** A different signal on the same carrier, on GPS III only (about 30 % of the
  sky): its code bias (C1L / C1X) and its phase relation to L1 C/A are not measured in this project; a reading like card
  L2Q's on L1L against L1C is the first step.
- **Band 5.** The three-carrier work of cards GL5U and GL5U2 (one channel, L5Q or L5X): the network's L5 code and phase
  biases (the cascade products) and, for a second spelling, the same family question (L5X against L5Q, as Galileo's
  E:L5X=L5Q).
- **Band 1, L1W beside L1 C/A.** Semi-codeless, its phase at 7 of 17 receivers, with the network's C1W already published; its
  phase would need an L1W phase bias, and it carries the same information as L2W's partner, so its gain is the
  smallest.

The largest step in observations is the civil L2 channel (every receiver, 80 to 88 % of satellite-epochs) and then L5
(every receiver, about 65 %); both need code biases the network does not publish today, and the civil L2 phase can ride
on L2W's.

## 2. 2026-12-03: why the three-band E26 row holds less (from disk), and a proposal

The managing session's order of 17:22. The row is card GL5C part 2's (`7220e8f`): user starts
`_rap_agu3_e26l5_<doy>_<site>` against the control `agu3_rpbx_<doy>_<site>`, 85 starts (17 sites, days 143 to 147),
hold share after minute 60 90.0 against 95.0 %, no user integer differing. Tools `row_loss.py`, `row_partner.py`
(outputs `row_loss.txt`, `row_partner.txt`, `pb_disc_by_network.txt`).

**The row changes two things.** Against the control, every row arm carries the three-carrier user keys (frequency mode
triple, `extra_signals`, `ewl_decided_first`, `ewl_pivot_handover`, `third_signal_float`, `third_signal_restart_scope`,
`band5_unsettled_response`, `ssr_drop_unrecorded_third_signal`, `receiver_code_bias_stand_in`, `estimate_ifb`) AND
replays another network's products: `_rap_e26l5_n<doy>_6` (the three-band network) in place of `_rap_sfc_n<doy>_6`. No
dual user has run on the three-band products, so from disk the user's third band and the network's products cannot be
separated.

**1. Where the control holds and the row does not** (after minute 60; 20,399 epochs): 2,085 such epochs, 1,111 the
reverse. The row's ending there: pair-fraction test 1,018, ratio 822, success rate 126, no narrow-lane candidate 96. The
loss is concentrated: five starts lose 147 to 187 of 240 epochs each (147_bake, 144_ascg, 147_chti, 143_ascg,
143_utqi). The candidate set is the same: at the refusals the row admits the same wide-lane pairs with the same integers
as the control (147_bake, minute 60: five pairs, `WLFLOAT ... admitted=1` in both); the trace's `n_pairs` counts the L5
rows too. The code keeps the third band out of the L1/L2 decision: the narrow lane is searched on the primary pair only
(`AmbiguityResolver.cpp`, "they stay out of the N_1 search"), and with `ewl_decided_first` the L5 extras stay float in
that step. The third band reaches the L1/L2 decision only through the float (its code and phase rows, the
inter-frequency bias states that only the row estimates, the held extra-wide lanes) and through the release rules. At
144_ascg the row's first hold comes at 165.5 min against 76.0, refused by the settle test (the float narrow-lane arcs
still moving: settle 3.3 to 3.6 against a threshold of 3.02) and the ratio: the row's L1/L2 floats move more.

One release path is specific to three bands. At 147_bake, 04:44:30, the BSSD pivot moves off G04 (its L1, L2 and L5
ambiguities at 0 with variance 0 until 276240, all three born at variance 1e6 at 276270); the partner rule sees a
primary key of G04 begin while another has carried on and refloats G04, and G04 being the AR reference that epoch,
every hold leaves. Over the 85 starts: 395 partner refloats in the row against 226 in the control, 33 of them on the
satellite that was the pivot the epoch before, 42 releasing holds; their rank correlation with the net lost epochs is
+0.19 (+0.09 for those releasing holds), so they are not the general cause.

**2. Days 146 and 147.** The third-signal events do not set them apart: third-signal-only restarts 298, 394, 302, 332,
141 by day (143 to 147), extra-wide-lane holds 120, 122, 135, 126, 86, partner refloats 67, 77, 85, 81, 85. Day 146 is
harder for both networks alike: L1/L2 phase-bias records flagged not integer 15.5 % (three-band) and 16.6 % (two-band)
against 9.8 to 11.1 % on days 143 to 145, and more counter steps (3,579 and 3,839 against 2,254 to 2,551). The
three-band network publishes slightly fewer L1/L2 counter steps and fewer unsettled records than the two-band network
on every day; its L5Q records are flagged not integer 15.7 to 20.4 %.

**3. The better starts.** 144_cibg and 145_bake hold 247 and 173 epochs where the control holds none; 143_cibg and
143_wtzz hold from 43.5 and 77.5 min against 111.5 and 133.5. At 144_cibg and 145_bake the first extra-wide-lane hold
comes after the first L1/L2 hold (109.0 and 115.0 against 56.5 and 93.5 min), at 143_wtzz and 144_wtzz never; only at
143_cibg does it come before (30.5 against 43.5 min). The gains therefore mostly do not come from lanes the third band
held; gains and losses alike (33 better, 30
worse) look like another draw of floats, which a change of network products produces by itself.

**Proposal.**

- First, the control the row lacks, no build: the 85 dual user starts (`agu3_rpbx` arms) replaying the three-band
  products `_rap_e26l5_n<doy>_6`. Against `agu3_rpbx` it measures the network's share; against the row, the user's
  third band alone. If the dual user on the three-band products holds like the row, the loss is the network's (and the
  certified band-5 re-hosts of the reference session's next build are the place to look); if it holds like the
  control, the loss is the user's third band.
- The principle "a three-band user never holds less than the two-band user" holds by construction only if the L1/L2
  decision is taken on L1/L2 floats a two-band filter would have. The code already decides L1/L2 on exactly the
  two-band set and tests; what differs is the float. Two structures make it equal: a two-band filter beside the
  three-band one whose L1/L2 decision the three-band filter adopts (exact, about twice the filter cost), or the third
  band entering the float only through lanes already held (its phase and its inter-frequency bias out of the update
  until its extra-wide lane is held; exact only if its code rows wait too). The second is the cascade's structure and
  the smaller change; either needs a build, after the control above has said that the user's third band is the cause.
- Smaller, whatever the control says: a BSSD pivot hand-over is not a restart; the re-birth of the old pivot's keys
  should not trigger the partner refloat (in two bands all keys restart together and the rule stays silent).

## 3. 2026-12-03: the dual control on the three-band products, the WUH2 case, long wrong-looking holds

The managing session's GO (a) of the evening. The 85 `agu3_rpbx` starts with only the replay products moved to the
three-band network (`_rap_agu3_e26d_<doy>_<site>`: `network.closed_loop.replay_products_path` =
`_rap_e26l5_n<doy>_6/products.txt`, and `files.enable_product_parse_cache`), on the row's engine
`gnss_processor_gl5h.exe` (sha256[:16] 40e08f0256e7bb54, from the row's `meas.json`), one-slot tickets at priority 5;
all exit 0. Tools `e26_three_ways.py`, `bad_holds.py` (outputs `e26_three_ways.txt`, `bad_holds.txt`).

**Three ways** (C the control `agu3_rpbx`, D the dual user on the three-band products, R the row; hold share = epochs
with a hold after minute 60, which reads lower than the reference session's 95.0 and 90.0 % but moves the same way):

| set | settled cm | to 10 cm min | to 5 cm min | hold share % | by day 143 / 144 / 145 / 146 / 147 |
|---|---|---|---|---|---|
| C | 2.40 | 40.8 | 55.0 | 78.2 | 79.7 / 74.4 / 73.9 / 80.9 / 82.0 |
| D | 2.55 | 41.5 | 52.2 | 76.6 | 76.9 / 75.0 / 73.2 / 82.5 / 75.4 |
| R | 2.47 | 41.0 | 55.5 | 73.4 | 75.1 / 78.8 / 76.6 / 70.9 / 65.8 |

Hold share change D - C (the network's products) -1.6 points, R - D (the user's third band) -3.2, R - C -4.8; by day
D - C -2.8, +0.5, -0.7, +1.6, -6.6 and R - D -1.8, +3.8, +3.5, -11.6, -9.6. Day 146 is the user's third band, day 147
both. The five starts that carry the row's loss, held epochs after minute 60 (of 240) C / D / R: 147_bake 228 / 228 /
41, 144_ascg 208 / 206 / 29, 147_chti 174 / 154 / 0, 143_ascg 240 / 240 / 90 (the third band), 143_utqi 147 / 0 / 0
(the network). Starts losing more than 12 held epochs: D against C 8, R against D 17; gaining 3 and 13.

**The WUH2 case** (`_rap_agu3_e26d_146_wuh2`): the plain two-band user on the three-band products holds from its first
fix at 03:50:00 to the end of the run (05:59:30) with a 3D error above 20 cm (about 31 cm to 04:40, 50 cm 04:50 to 05:15,
85 cm after 05:20, at most 103.5 cm). Before the fix all three sets float at 27 to 40 cm (03:30 to 03:50). The fix at
tow 186570 (03:49:30) took 4 narrow-lane pairs against G06 with ratio 6.41 (threshold 5), success rate 0.99911 and float
fractions 0.27 to 0.45 cycle on every pair (max 0.448); the pair conditions passed (settle 2.750 against 3.023). The
three-band user on the same products holds first at 04:31:30 and the control at 04:43:00, both near 11 to 13 cm; against
the three-band user the dual user's integers differ by 1 to 5 cycles, equal on L1 and L2 (G06-G11 +2, G09-G11 +4,
G11-G19 -4, G09-G12 +5, among others; overlap 04:31:30 to 05:13:30). In the 30 minutes before, the user's rules recorded
no phase-bias, code-bias or clock discontinuity, no out-of-date-corrections drop, no code-bias gap and no
innovation-screen action, and seven partner refloats (G14 twice, G04 five times in nine minutes); neither network's
products change a G04 or G14 L1/L2 counter in that window. The case is with the reference session for a wire trace.

**Holds above 20 cm for more than five minutes** over the 85 starts of each set: C 3 (all WUH2, 5.5 to 7.5 min, at most
58.1 cm), D 4 (the same three, one of them 18.0 min, and 146_wuh2 at 130.0 min and 103.5 cm), R 4 (WUH2 on days 145 and
146 and WTZZ on day 147, 6.0 to 8.0 min, at most 46.8 cm). WUH2 is the hard receiver in every set; the long wrong hold is
the dual user's on the three-band products only.

**Trap: `g2_integrity.py` compares held integers only between runs that replay the same products.** It differences the
user's single-difference ambiguities between two runs and reads the difference in cycles as an integer disagreement;
that holds only when both runs share the network's integer frame. Between runs on different products (another network,
another day's network run, another datum) the frames differ and every held link reads as "differing" (D against C:
74,510 of 240,813 link-epochs, all frame). The right ways: compare on the same products (R against D: 538 of 201,769,
all at 146_wuh2, the case above), or compare each run frame-free against truth or against its own later re-fix, or
difference the user's held double differences after removing the network's published integer frame for that satellite
pair (the reference session's frame-free comparison).

## 4. 2026-12-03: why the WUH2 user took and kept a wrong fix (from disk, offline)

**The success-rate test should have refused the fix, and it would have with an honest float covariance: scaled by 2
(the pooled factor at hold time) the success rate falls from 0.99911 to between 0.76 and 0.90, scaled by WUH2's measured
2.87 to between 0.41 and 0.75, against the bar of 0.999; even a factor 1.5 gives 0.95 to 0.97.** The old fixed fraction
cap would also have refused it; the sigma form that replaced it passes because the stated pair sigmas are large. Nothing
in the run released the hold in 130 minutes, because the float carries the same bias as the fix.

The managing session's order of the evening. Run `_rap_agu3_e26d_146_wuh2` (the plain dual user on
`_rap_e26l5_n146_6`, engine `gl5h`; byte-identical to the reference session's `_rap_agu3_e26l5d_146_wuh2`).

**1. The decision at tow 186570 (03:49:30), test by test** (resolver lines of that epoch; the user's settings):

| test | statistic | bar | value | verdict |
|---|---|---|---|---|
| position sigma (`max_position_sigma_m`) | 3D formal sd | 0.050 m | 0.0542 m | passed on to the success rate (`success_rate_replaces_sigma_gate`) |
| wide lane | per-pair admission | | 4 of 5 pairs admitted (G12 not) | the search runs on 4 pairs against G06 |
| ratio | s2 / s1 | 5.0 (no upper bound) | 6.41 | pass |
| success rate | bootstrapped P_s | 0.999 | 0.99911 | pass, by 1.1e-4 |
| pair sigma (`nl_pair_sigma_test`) | worst pair fraction over its stated sd | 3.023 | 2.046 (pair 3) | pass; the old fraction cap would have refused (`cap_refuses=1`, cap_frac 0.448) |
| settle (`nl_pair_settle_test`) | largest arc drift statistic | 3.023 | 2.750 | pass |
| common fraction (`nl_pair_common_test`) | t of the pairs' mean fraction | 5.841 | 0.245 | pass |
| small-call odds | smallest pair log-odds | | 0.83 | pass |

The four floats (G09-G06 33.592, G11-G06 21.373, G17-G06 91.552, G21-G06 181.269) sit 0.41, 0.37, 0.45 and 0.27 cycle
from the integers taken, with mixed signs (-0.41, +0.37, -0.45, +0.27). The common-fraction rule looked at them and read
a mean near zero (t 0.245): the signature is not an offset on the reference G06 but four pairs each near half a cycle.
The test meant to stop that is the pair-fraction test; in its sigma form it divides each fraction by the pair's stated
sd, which before the fix reached 0.42 cycle (QBCOND pre_sig_hi 0.4215), so a fraction of 0.45 cycle reads 2.05 sd and
passes. The search itself was ill-conditioned (condition number 54 before the fix).

**2. The covariance's share.** The ratio does not move when the covariance is scaled (both squared norms scale alike).
The success rate does. The narrow-lane covariance of the search is not logged in a form that rebuilds the decorrelated
conditional variances, so the scaled success rate is bracketed from the reported 0.99911: one dominant ambiguity
(conditional sd 0.150 cycle) or four equal ones (0.135 cycle). Scaled by 1.5: 0.973 or 0.946; by 2: 0.903 or 0.765; by
2.87: 0.753 or 0.413. Against the bar of 0.999 every one refuses. Before the fix the float itself was 25.6 cm off with a
stated 3D sd of 5.4 cm (4.7 sd): the over-confidence card UFC measures at WUH2 is what let the success rate pass. The
honest-float work is therefore an integrity matter here, not only a convergence matter.

**3. After the fix.** The position moved from 25.6 to 31.4 cm at the fix while the stated 3D sd fell from 5.5 to 3.8 cm
(the fixed solution sits 8 of its own sd off) and stayed 30 to 104 cm off for 130 minutes. The hold-release rule
(`hold_release_cyc` 0.25: the float disagreeing with the held integer) released nothing: the float carries the same bias.
The integers are off by the same number of cycles on L1 and L2 (a shift that keeps the wide lane), which the slant
ionosphere and the position absorb, so small phase residuals are expected; the consumer trace does not write the post-fit
residuals in these runs (`res_phase_m` empty), so they could not be read. The innovation identification acted (82 epochs
with a satellite identified, 8 post-fit actions on the named satellite, 12 left to the worst-row rule) without freeing
the held set. No datum or mark rule met the case.

**What it would take** (proposal, nothing built): the float covariance scaled by its own measured factor before the
search (card UFC's subject), which refuses this fix through the success rate; or, short of that, the pair-fraction test
with a floor on its stated sd so that a fraction near half a cycle is never admitted whatever the sd. A release from the
user's own data is hard here: the jump from the float to the fixed position was 5.8 cm, about one float sd, because both
carry the same bias; catching it after the fact needs information the float does not have (an independent position or
the network's view of the pairs).

## 5. 2026-12-03: what disturbs the three-band user's pivot (the log-only instrument)

The managing session's step 1 of the evening ((c) as first ordered withdrawn: a plain BSSD hand-over re-references the
old pivot's keys exactly and cannot reach the partner rule, and the two-band reference has no partner refloat on the
satellite it just left, 0 of 226). Branch `user/pivot-handover-partner-2026-12-03` from `int/2026-12-01` at 7e8ad39
(worktree `D:/GnssProcessorSupport/worktrees/pvho`, uncommitted: log lines only), engine `gnss_processor_pvho1.exe`
(sha256[:16] a0a4a86698e4db46, unity build). The instrument: a `PIVOTDISTURB` line in `PivotManager::isPivotDisturbed`
(the pivot, the column, |x| and P against 1e-6 and 1e-12), `PIVOTCOL` lines in the engine at seven stage boundaries of
the epoch (start, after the predict, after the slip step, before the update, after the update, after the iono rows,
after AR) for any frozen-pivot column not exactly zero, and `PIVOTTOUCH` lines after each of the resolver's seven
pseudo-observation families (rows referencing a pivot column, and the column after the update). The 22 starts of the
row with a partner refloat on the satellite that was the pivot the epoch before (33 such refloats) were rerun with
`logging.enable_bssd_pivot_manager` (`_rap_pvd_<doy>_<site>`); all 22 equal the row's runs on `gl5h` byte for byte (both
traces), so the instrument changes no output and the reruns reproduce the row (`pivot_instrument.txt`).

**Result.** 72 disturbances (L2W 54, L1C 16, L5X 2). At every one the pivot column holds the value 0 with the variance
1e6: a reset, not a leak. The column first stops being zero after the slip step (66) or before the update, in the
reaction chain (6). No pseudo-observation family ever leaves a pivot column non-zero (0 `PIVOTTOUCH` lines with a
non-zero column).

**The event.** One start rerun with the slip loggers on (`_rap_pvs_143_badg`), at the disturbance of G06 (the pivot) at
tow 530880 (03:28:00, day 143): the MW slip detector on the L2/L5 extra-wide lane (wavelength 5.861 m) reports
"|dev|=0.153 m > thresh=0.149 m", sigma 0.0186 m, its slip estimate 0 lane cycles (`slip_wl=0`), and schedules resets of
G06_L2W and G06_L5X. The deviation is 0.026 of a lane cycle; a real slip on that lane is at least one cycle (5.86 m). The
RINEX record shows no loss-of-lock flag on G06 at 03:27:30, 03:28:00 or 03:28:30. The reset of the pivot's L2W makes
the pivot disturbed, the disturbance hand-over re-seeds all its columns at 1000 m, the partner rule follows, and when the
pivot is also the AR reference every hold leaves. The two-band user on the same products keeps G06 as its pivot,
undisturbed, through that epoch (its L1C and L2W variances stay 0): it runs no L2/L5 lane. The detector's line is at
warning level but its logger is off by default, so the default run records no event; the user's run-end lines count
the partner refloat only.

**Reading for step 2.** Neither a leak nor a real L1/L2 event: a false slip on the L2/L5 lane, flagged in metres far
below the lane's own scale and answered by a reset of the primary signal L2W. The remedies, in order: the L2/L5 MW
threshold in the lane's own scale (a fraction of the 5.86 m cycle, not the L1/L2 lane's metres), or no reset when the
detector's own slip estimate is 0 lane cycles; the L2W reset withheld for an L2/L5 detection the L1/L2 lane does not
confirm (the primary pair has its own detector); and the event recorded by default (a counter and a line) so the default
run names it. Each would be a key, default off, graded on the truth bed and the row's five worst starts.

## 6. 2026-12-03: what the old fraction cap and an odds bound would have done, from the logs

The managing session's order of the evening, from the resolver logs of the three sets (no run; `cap_counterfactual.py`,
output `cap_counterfactual.txt`). A fix event is an admitted narrow-lane fix at an epoch whose previous epoch held
nothing; its hold is "wrong-looking" when the 3D error stays above 20 cm for more than 5 minutes inside it (a position
proxy: the field has no truth for the integers). The cap's verdict is the logged `cap_refuses` of the same epoch's
PAIRSIGMA line. The odds of a pair (fraction f, stated sd s, cycles) are exp((1 - 2|f|) / (2 s^2)); the log gives only
the largest statistic |f| / s of the call, so each pair's odds are at most exp((1 - 2|f|) max_stat^2 / (2 f^2)) and the
smallest of these bounds the fix's worst odds from above: the refusals counted for an odds bar are certain (a lower
bound on what the bar would refuse). The delay of a good fix refused is the time to the next admitted fix the rule would
pass.

| set | fix events (good / wrong-looking) | old cap refuses: wrong / good (delay median, max) | odds below 1e3: wrong / good | odds below 1e6: wrong / good |
|---|---|---|---|---|
| control `agu3_rpbx` | 146 / 2 | 2 of 2 / 65 of 146 (0.5, 75.5 min) | 2 of 2 / 34 (0.5, 74.5 min) | 2 of 2 / 51 (0.5, 74.5 min) |
| dual on three-band `agu3_e26d` | 134 / 3 | 3 of 3 / 61 of 134 (0.5, 12.0 min) | 3 of 3 / 35 (0.5, 12.0 min) | 3 of 3 / 46 (0.5, 12.0 min) |
| row `agu3_e26l5` | 158 / 5 | 2 of 5 / 70 of 158 (0.5, 4.5 min) | 1 of 5 / 46 (0.5, 1.0 min) | 1 of 5 / 54 (0.5, 1.0 min) |

The wrong-looking fixes of the two-band sets are all at WUH2: day 144 tow 14340 (worst-pair odds at most 9.6 and 14.4
to 1, P_s 0.99966, largest fraction 0.41 and 0.39), day 145 tow 100620 (at most 0.55 and 1.03 to 1, P_s 0.99986,
fraction 0.52 and 0.50) and, on the three-band products, day 146 tow 186570 (at most 2.96 to 1, P_s 0.99911, fraction
0.448; the 6.4e5 of the worst-statistic pair G21 is not the worst pair: G17 at 0.448 has an sd of at least 0.219
cycle). Each was admitted by the sigma form with odds near even. The row's five: two at WUH2 the cap or the odds bar
would refuse (day 145 tow 100590, odds at most 0.19), and three whose fractions are 0.002 to 0.01 with odds beyond 1e11
(day 145 tow 100620, day 146 tow 189090, WTZZ day 147 tow 270390): no fraction bar sees them; a position error with sound
integers, or a fix in a stretch already off, is the likelier reading.

**Reading.** The sigma form adopted on 2026-12-02 let through every wrong-looking fix of the two-band sets, each at odds
of at most 15 to 1; the old cap would have refused all of them, at the price of refusing 42 to 46 % of the good fixes,
mostly for one epoch (median delay 0.5 min; the longest 75.5 min). A bound stated as odds at 1e3 catches the same wrong
fixes while refusing about half as many good ones (23 to 26 %), with the same median delay. Requiring both the sigma
form and an odds bound (or the honest float covariance of card UFC, which refuses the WUH2 fix through the success rate,
section 4) is the candidate; the counts here are from the logs, so a run with the rule in force is still needed to
measure its effect on the first hold and the hold share.

## 7. 2026-12-03: the MW zero-estimate rule and the per-pair odds gate in force (truth bed and 85 field starts)

Order of the managing session (2026-12-03, after section 6): build the MW zero-estimate rule with its default event
record, and the per-pair odds gate, in one engine; grade the rule on the truth bed with injected slips, the gate alone on
the two-band reference starts and on the dual starts on three-band products, and the rule alone and both keys on the
three-band row. Stop on one wrong held integer on the truth bed or one differing integer in the field.

**Build.** Branch `user/mw-zero-slip-2026-12-03` at d0a82d7 (from int 7e8ad39), engine
`gates/exe/x64-Release/gnss_processor_mwz1.exe`. Two keys, default off, ledger rows UNVALIDATED:

- `estimation.cycle_slip.mw_zero_slip_is_outlier`: a Melbourne-Wubbena flag whose own slip estimate rounds to 0 lane
  cycles (deviation below half the lane) is a code outlier: no reset, the arc is not restarted and the sample is kept
  out of it. Both paths: the unlocked arc and the locked arc's time-difference confirm. Every flag is recorded whatever
  the key (one info line with satellite, lane, deviation, threshold, lane and estimate) and the run-end line counts
  slips and outliers with no slip per lane.
- `estimation.ambiguity_resolution.nl_pair_odds_gate` (read only with `nl_pair_sigma_test`): every narrow-lane pair of
  an admitted fix needs odds of its integer against the next, exp((1 - 2|f|) / (2 s^2)) from its own stated sd, of at
  least 1 / (1 - min_success_rate) (1e3 at the bar 0.999); a refusal names the worst pair. The per-pair odds are logged
  at debug level at every fix the earlier tests admit, whatever the key.

Unit suites MwZeroSlip and PairOddsGate (fixed-input arithmetic): 0.1 lane cycle on the L2/L5 lane is a slip with the
key off and an outlier with it on, one lane cycle a slip either way, the L1/L2 lane gives the same verdict with and
without the key; f 0.448 with s 0.219 refused (odds 2.96), f 0.05 with s 0.05 admitted, the level follows the bar.

**Identity.** Three copies with both keys off on the new engine (`mwzo_147_bake`, `mwzo_rpbx_146_wuh2`,
`mwzo_e26d_146_wuh2`): `closed_loop_trace.csv` and `closed_loop_sat_trace.csv` byte-identical to `agu3_e26l5_147_bake`,
`agu3_rpbx_146_wuh2` and `agu3_e26d_146_wuh2`. Each field arm differs from its control in its key only (and
`enable_product_parse_cache` in the `agu3_odds` set, output-neutral by the second copy).

**Truth bed, injected slips** (16 three-band arms `tbsz_<sat>_<n1 n2 n5>_{off,on}` on the simulator user, from 02:28:45
for 3 h; G12 or G24 slipped at 04:30:00 by (1, 1, 0), (3, 4, 0), (4, 5, 0) or (0, 0, 1) cycles on L1C, L2W, L5Q, no
loss-of-lock flag; tool `inject_slip.py`). With the rule on, every case is flagged on the L2/L5 lane at 04:30 with the
estimate n2 - n5 (1, 4, 5 and -1 cycles); the (4, 5, 0) slip of G24 is caught on the L1/L5 lane too. Held samples off by
half a cycle or more against truth plus the injected cycles (`tb_grade_inj.py`): 0 in all 16 runs, on L1C, L2W and L5Q
(1,092 to 1,599 held samples per signal). Key on and off give the same hold share (60.0 to 81.1 %), fixes and held
samples in every case. Run-end line of `tbsz_G24_001_on`: L1C/L2W slips 2, outliers 0; L1C/L5Q slips 2, outliers 0;
L2W/L5Q slips 1, outliers 3.

**Field** (85 starts each, days 143 to 147, 17 sites; `grade_sets.py`, output `grade_sets_1203.txt`). Wrong-looking
holds: more than 5 min held with a 3D error above 20 cm (section 3's rule). A refusal episode runs from the first
refused epoch to the next admitted fix. Held integers compared on L1C and L2W (`g2_integrity.compare`), valid on the
same products only.

| arm against control | wrong-looking holds | first hold (min) | to 10 / 5 cm (min) | settled (cm) | hold share after min 60 | refusal episodes (refused epochs): duration median, 90th, max | partner refloats | held link-epochs: both / differing |
|---|---|---|---|---|---|---|---|---|
| (1) `agu3_odds` / `agu3_rpbx` | 2 / 3 | 78.0 / 59.5 | 41.5 / 64.5 against 40.8 / 55.0 | 2.41 / 2.40 | 70.9 / 78.2 % | 53 (1,417): 18.5, 47.5, 106.0 min | 226 / 226 | 213,184 / 0 |
| (2) `agu3_e26do` / `agu3_e26d` | 2 / 4 | 79.5 / 57.0 | 42.0 / 60.5 against 41.5 / 52.2 | 2.61 / 2.55 | 68.4 / 76.6 % | 53 (1,453): 20.0, 48.0, 117.0 min | 226 / 233 | 209,314 / 380 (146_wuh2) |
| (3) `agu3_e26z` / `agu3_e26l5` | 4 / 4 | 56.0 / 55.0 | 40.0 / 55.2 against 41.0 / 55.5 | 2.43 / 2.47 | 77.6 / 73.4 % | none | 300 / 395 | 249,367 / 0 |
| (4) `agu3_e26zo` / `agu3_e26l5` | 4 / 4 | 73.8 / 55.0 | 40.5 / 59.5 against 41.0 / 55.5 | 2.54 / 2.47 | 69.2 / 73.4 % | 56 (1,840): 21.0, 55.5, 122.0 min | 300 / 395 | 206,372 / 0 |

Starts holding more than 6 minutes less / more after minute 60: (1) 25 / 1, (2) 28 / 0, (3) 3 / 12, (4) 32 / 8.

*The rule on the row (3).* The three-band row's hold share returns from 73.4 to 77.6 %, 1.0 point above the dual
control on the same products (`agu3_e26d`, 76.6 %): the 3.2 points the third band cost (section 3) are recovered and
passed. Time to 10 cm 1.0 min sooner, settled 0.04 cm lower, the same four wrong-looking holds (145_wuh2 twice,
146_wuh2 04:46, 147_wtzz 03:18), 0 differing held integers against the row. Against the dual control the row with the
rule differs at 146_wuh2 only (538 link-epochs from 04:31:30), the same count as the row without it: the control's own
wrong hold of section 3. Detector events over the 85 starts: L1/L2 lane slips 171, outliers with no slip 5; L1/L5 slips
90, outliers 9; L2/L5 slips 140, outliers 379. Of the 379 L2/L5 outliers, 120 were on the BSSD pivot (23 starts, most at
SCRZ, WTZZ and BADG); in the row without the rule each of them was a slip that reset the pivot's L2W (section 5). L2/L5
slips left on the pivot: 3. Partner refloats fall from 395 to 300 (dual control 233).

*The odds gate (1), (2), (4).* Every start refused has exactly one refusal episode, ending at its first admitted fix:
the gate delays the first fix and refuses nothing later. The refused worst pairs sit at odds of median 17.8 to 1 in (1)
(40 % below 10, 81 % below 100). In (1) the gate removes the 7.5-minute wrong-looking hold of 145_wuh2 05:38 and keeps
the two of 144_wuh2. In (2) the WUH2 day-146 fix of 03:49 is refused (one refused epoch); the user then admits another
set at 04:41:30 (ratio 15.7, P_s 1.00000, largest fraction 0.171; the old cap would refuse it, `cap_refuses` 1) and
holds it to the end of the run with a 3D error of 8 to 17 cm (the float before it 11 to 21 cm), where the control holds
at 31 to 85 cm. The 380 differing link-epochs are this hold against the control's: L1 and L2 differ by the same count
(G06-G11 -2, G06-G09 +2, G09-G11 -4), a narrow-lane difference inside the control's wrong-looking hold. No truth
decides the arm's integers there. In (4) the gate leaves the row's four wrong-looking holds in place (three of them were
admitted at odds beyond 1e11, section 6) and takes 8.4 points of hold share from the row with the rule. Cost of the
gate against the same set without it ((1) against `agu3_rpbx`, (2) against `agu3_e26d`, (4) against (3)): 7.3, 8.2 and
8.4 points of hold share after minute 60; the first hold 18.5, 22.5 and 17.8 minutes later; time to 5 cm 9.5, 8.3 and
4.3 minutes later.

Section 6 counted from the logs that an odds bar at 1e3 would refuse 23 to 26 % of the good fix events with a median
delay of 0.5 minute. In force the gate costs far more: the log bound used the largest statistic of the call, so it
overstated each pair's odds (the counted refusals were a lower bound), and a refused user stays float with fractions
that shrink slowly, so the following epochs are refused too.

**Stop rule.** No wrong held integer on the truth bed. In the field 0 differing held integers in (1), (3) and (4); in
(2) the difference is confined to 146_wuh2 inside the control's wrong hold, the change the order asked for (that fix
refused). Reported here, not taken as a stop.

**Reading.** The MW zero-estimate rule removes the third band's cost on the row and nothing measured gets worse: every
injected slip is still caught, the held integers equal the row's, the wrong-looking holds are the same four. It is the
candidate for the row. The odds gate refuses the WUH2 day-146 fix and one shorter wrong-looking hold, at 7 to 8 points
of hold share and a first hold about 20 minutes later on every set; the decision on it is the author's.

## 8. 2026-12-03: the rule's bound, single-carrier slips, the two-band reference, the row's own wrong-looking holds

Order of the managing session (2026-12-03 20:40, after its re-computation of section 7: the zero-estimate rule is the
candidate for the three-band row, the odds gate stays off): explain one difference in the wrong-looking hold counts;
three follow-ups on the rule, which applies to every lane; then, from disk, the row's two wrong-looking holds that the
two-band sets do not have. Stop on a missed slip.

**The count difference.** Section 7 counts 3 wrong-looking holds in `agu3_rpbx` and 2 in `agu3_odds`, the managing
session 2 and 1. The added episode is 144_wuh2 from minute 143.5 (05:23) in both sets: 11 consecutive epochs held above
20 cm, 5.0 minutes from the first to the last. Section 7's rule admits a run of more than 10 epochs (it prints 11 x 0.5
= 5.5 min); a span of more than 5 minutes does not admit it. The other episodes agree.

**1. The bound.** A flag is dismissed when threshold <= |dev| < half the lane. The threshold in force (user, MW
detection reference `hatch_mean`, `mw_sigma_multiplier` 8): on a mature arc 8 x max(s, 0.01 m) with s the robust spread
of the time-differenced MW series; on a young arc 8 x max(0.01 m, the cross-satellite spread of its group, the arc's own
spread of levels); with no cross-satellite spread yet, at least min(lane, 1 m), not multiplied. On a locked arc a single
exceedance goes to the time-difference confirm, and the rule there tests the confirmed level step against half the lane.
Two consequences:

- The rule can act only when the threshold is below half the lane, that is s < lane / 16 (0.054 m on the 0.862 m L1/L2
  lane). A real one-cycle slip lands below half the lane only if the deviation's noise reaches half a lane against it:
  at least 8 s. For Gaussian noise with s as its scale that is a probability below 1e-15 per slip.
- The field noise is not Gaussian (multipath moves the level deviation while the time-differenced spread stays small),
  so the measured rate stands in. Every MW flag on the L1 lanes of the 85 three-band starts (`agu3_e26z`) was checked
  against the raw carrier phase (`mw_flags_vs_phase.py`: the geometry-free phase L1 - L2 and L1 - L5 from the RINEX
  file; one cycle on any carrier steps it by 0.054 to 0.25 m, the ionosphere by millimetres). Flags that were code noise
  with a deviation of 0.5 to 1.5 lanes, the size that would carry a one-cycle slip below half a lane: L1/L2 26 in
  322,410 satellite-epochs (8.1e-5 per sample), L1/L5 31 in 210,155 (1.5e-4). Half of these have the sign that hides a
  slip, so about 4e-5 (L1/L2) and 7e-5 (L1/L5) per slip if slips and code noise are independent. They are not always:
  the real events of the L1 lanes reach down to 0.75 lane (12 below 1.5 lanes, most at BAKE on day 145 from 03:32,
  geometry-free phase stepping 0.3 to 0.8 m in 30 s).

The 14 L1-lane dismissals of the 85 starts (5 on L1/L2, 9 on L1/L5) were each checked in the raw phase:

| start | satellite, lane | epoch | dev / lane | threshold (m) | elevation | geometry-free second differences | after |
|---|---|---|---|---|---|---|---|
| 143_stpm | G32 L1/L2 | 03:01:00 | 0.19 | 0.149 | 75 | <= 4 mm | nothing |
| 143_stpm | G28 L1/L2 | 03:01:30 | 0.29 | 0.199 | 70 | <= 8 mm | nothing |
| 143_stpm | G31 L1/L2 | 03:01:30, 03:02:00 | 0.499, 0.44 | 0.286, 0.381 | 41 | <= 5 mm | nothing |
| 144_scrz | G10 L1/L2 | 03:02:00 | 0.33 | 0.237 | 88 | <= 2 mm | an L1/L2 slip flag at 03:02:30 (0.52 lane, estimate -1), itself noise in the phase (+1 mm) |
| 145_scrz | G23 L1/L5 | 03:01:00 | 0.21 | 0.143 | 49 | <= 8 mm | L2/L5 outliers only |
| 145_scrz | G26 L1/L5 | 03:01:00, 03:01:30 | 0.32, 0.39 | 0.129 | 56 | <= 4 mm | an L2/L5 outlier |
| 145_wtzz | G32 L1/L5 | 03:01:00 | 0.39 | 0.191 | 34 | <= 5 mm | nothing |
| 146_harb | G18 L1/L5 | 03:01:30 to 03:02:30 | 0.27 to 0.40 | 0.190 | 49 | <= 2 mm | nothing |
| 147_pohn | G09 L1/L5 | 03:01:00, 03:02:00 | 0.29, 0.36 | 0.162, 0.215 | 81 | <= 6 mm | nothing |

All 14 fall in the first 2.5 minutes of a run, on arcs a few samples old (the young-arc threshold), and none is a slip.
The innovation columns of the trace are empty in those epochs, so the phase check stands in for the innovation jump.
No missed slip: no stop. The flag at 144_scrz G10 03:02:30 shows that young-arc code noise reaches half a lane on the
L1/L2 lane: the rule keeps no margin there, which is the reason the young-arc case needs the field rate above rather
than the Gaussian figure.

The L2/L5 lane's 379 dismissals, checked the same way: 337 noise; 42 with a phase move, at ARHT, BAKE, DAV1, UTQI and
WUH2. For 34 of the 42 the L2 - L5 phase step equals 0.226 times the L1 - L2 step, the ionosphere's ratio
(`l25_dismissals_e26z.txt`). Eight, all at BAKE on day 145 between 03:19 and 03:45 in strong ionospheric disturbance,
are followed by an L2/L5 slip flag 30 to 90 seconds later (estimate 1 or 2): a slip there is caught one to three epochs
late, not missed.

**2. Single-carrier slips on the truth bed** (56 arms `tbs1_<sat>_<case>_{off,on}`, slips of (+1,0,0), (-1,0,0),
(0,+1,0), (0,-1,0) cycles on L1C / L2W / L5Q with no loss-of-lock flag; G29 at 04:32:30, G32 at 04:03:00, G15 at
05:00:30 and G10 at 05:45:00 at 15.8 to 18.7 degrees; G12, G24 and G25 at 04:15:00 at 47.6 to 80.4 degrees; tool
`tbs1_grade.py`, output `tbs1_grade.txt`). Caught = the satellite's three ambiguities reset at the slip epoch. 27 of 28
cases: reset at the slip epoch with the key off and on, the same epoch, and 0 held samples off by half a cycle or more
against truth plus the injected cycles (2,874 to 4,803 held samples per run). The L1-lane MW flags take no part in these
catches: on this bed the L1-lane thresholds sit above one wide-lane cycle (the regime where the rule cannot act); the L2
slips are flagged on the L2/L5 lane, the L1 slips by the filter's own tests. Nothing is caught with the key off and
missed with it on: no stop.

The 28th case is a missed slip that is not the rule's: G12 is the user's BSSD pivot at 04:15, and +1 cycle on its L1C is
caught by no path, with the key off or on (identical traces). The pivot stays frozen (ambiguity 0, variance 0); the
ionosphere screen releases G10 and G23, every hold leaves, the narrow-lane search then finds no pair with a known
wide-lane, and the 3D error is 0.98 m at 04:15, 1.20 m at 04:50 and still 0.41 m at the end of the run (05:59:30).
The case -1 cycle on the same pivot is caught: the filter's pivot-slip test forwards it to PivotManager and the pivot
moves to G23 in the slip epoch. The two signs differ in this test only; the cause is not traced here (a defect of the
pivot's slip response, outside this card's keys, reported to the managing session).

**3. The rule on the two-band reference posture** (`agu3_rpbz`: the reference's keys plus the rule, 85 starts, against
`agu3_rpbx`). 83 starts byte-identical in both traces; the two that differ, 143_stpm and 144_scrz, carry the same five
L1/L2 dismissals as the three-band row (all noise, table above). Hold share after minute 60 78.2 % against 78.2 %, the
same first hold, times to 10 and 5 cm and settled error, the same wrong-looking holds, 0 differing held integers of
250,838 link-epochs, no start holding more than 6 minutes less or more. On L1/L2 the flags the rule would dismiss are
real slips in 0 of 5 (rpbz) and noise flags of 0.5 to 1.5 lanes occur at 8.1e-5 per sample.

**New item: the row's wrong-looking holds that the two-band sets do not have** (from disk, `agu3_e26z` = `agu3_e26l5`
there).

- *147_wtzz from minute 18.5.* The first fix is at minute 6.5 (03:06:30), one narrow-lane pair G12-G13 on L1C/L2W:
  ratio 9593, P_s 0.99946, float 27.990 against its stated sd 0.139 cycle (fraction 0.010, 0.07 sd; odds e^25.4), the
  wide-lane 27 decided from the float (27.094, sd 0.101). Neither satellite carries L5 in that epoch, so the third band
  took no part in the accepted set. The integer is right by the controls: the dual control on the same products and the
  two-band reference hold the same G12-G13 = 28 from 04:20 at 2 to 3 cm 3D, and the row keeps 28 to 05:10. The 7
  minutes above 20 cm are the float position's error with one pair held (the dual control holds nothing and is at
  28 cm at 03:20). No fraction, odds or success-rate bar refuses this fix, and none should.
- *146_wuh2 from minute 106.* The first fix is at 04:31:00, six pairs on L1C/L2W against G11: ratio 5.34 (bar 5.0),
  P_s 1.00000, fractions 0.106 to 0.222 at stated sd 0.076 to 0.143 (largest statistic 2.30 against 3.14), worst odds
  e^16.2 (G09-G11), wide-lanes from the float. The extra-wide-lane (L2/L5) first test refused in that epoch, so the third
  band entered only through the float solution. The integers agree with the dual user on the same products that refused
  the WUH2 03:49 fix (`agu3_e26do`, holding from 04:41:30): 605 of 608 link-epochs held in both, the other 3 a 123-cycle
  difference on G06 in the one epoch 05:13:30 where one run resets; G19, held only by the row (188, -87), sits at
  188.05, -86.89 in that run's float. The dual control with its wrong hold differs by +4 cycles on L1 and L2. So the
  hold is not a wrong integer; the row's 3D error (0.27 m at 04:47:30 against 0.13 m for the dual user on the same
  integers) lies outside the integers and is not traced here. Of the bars at hand only the old fraction cap
  (`cap_refuses` 1) refuses this fix; it would refuse a right fix.

**Reading.** On the L1 lanes the zero-estimate rule dismissed only code noise (19 dismissals over 170 starts, all
checked in the raw phase), and on the two-band reference it changes no hold and no integer. Its risk is set by the
young-arc threshold, where code noise reaches half a lane: about 4e-5 to 7e-5 per one-cycle slip on the L1 lanes at the
field's measured rate, and possibly more inside ionospheric disturbance, where real events of 0.75 lane were seen. The
row's two wrong-looking holds are not wrong integers, and the third band was not in either accepted set. The missed +1
pivot slip is a defect of the pivot's slip response, independent of the rule.

## 9. 2026-12-03: the missed slip on the user's pivot, its response and the WUH2 release

Order of the managing session (21:33 and its three conditions). Branch `user/mw-zero-slip-2026-12-03` at f669697
(on ebaa213), key `estimation.innovation_identification_pivot_handover`, default off, UNVALIDATED; engine
`gates/exe/x64-Release/gnss_processor_mwz6.exe` (sha256[:16] d00f78214edc4fd0). Unit suite InnovationPivotHandover
(5 cases: +1, -1, +2, -2 cycles on L1C and L2W of the pivot named and over the floor; equal statistic for both signs;
one floor term for the pivot and a non-pivot satellite; a slipped non-pivot satellite and an unclear identity do not
name the pivot); the Debug named tests 32 of 32 passed.

**Cause.** The pivot of a between-satellite difference has no ambiguity state (amb 0, variance 0). The identification
named it before the update (case `tbs2_a_L1p1`: G12, T 1249 against 20.6, estimate L1C +0.187 m), but its post-fit
response only resets a non-pivot satellite, so the worst-row rule reset three satellites that had not slipped (G25,
G23, G10) and the slip stayed in every row of the constellation. The coherent pivot detector, the only other path,
read the post-fit median under its lambda/4 floor. A second defect surfaced on the way: the filter's own measurement
model keeps no pivot map in the engines, so a pivot test that reads it never sees the pivot; the live pivots are in
StateManager's frozen pivot set.

**Response (with the key).** Condition 1: a named pivot is answered under exactly the condition under which a named
non-pivot satellite is reset (the post-fit test acts on a phase row, the identity clear and unused, the one floor
term `identitySlipReachesFloor`, a phase row that uses the satellite), with no extra floor. Condition 2: the response
is a datum move: a forced handover of the constellation with the named pivot excluded from the election, then the
same identity resets the old pivot on a later pass. When no satellite takes the pivot, PivotManager re-zeroes it in
place and the epoch is left to the worst-row rule (stated and counted). After the handover the old pivot's unabsorbed
slip reads as a coherent offset of the new pivot (case 28: median +0.084 m on 6 of 7 rows), and the coherent
detector handed the pivot straight back on the first build; it now waits for that constellation until the identity is
used or the epoch ends (passes in between only inflate sub-cycle rows). Its floor and ratio are unchanged. Run-end
counters: handovers requested, handed over, no partner, old pivot reset, coherent detector first, coherent detector
deferred.

**Truth bed** (truth wire `_user/dfg/truthprod/products_truth_s6.txt` and truth ionosphere
`_user/dfg/ionotruth/SZZ000SIM_0.02`, no network replayed; `_rap_gl5r_s_6` lends only the header and the epoch grid),
slips on the pivot G12 at 03:53:00, 04:15:00 and 05:30:00, grader `tbs2_grade.py`:

| cases | key off | key on (mwz6) |
|---|---|---|
| L2W, all signs, three epochs (12) | caught at the epoch, 0 held off | identical |
| L1C -1, -2, +2 at 04:15 and 05:30 (6) | caught at the epoch (coherent detector) | identical |
| L1C +1 at 04:15 (case 28) | never caught, peak 1.228 m | caught 04:15:00, 0 of 4008 held off, peak 0.070 m |
| L1C +1 at 05:30 | never caught, 155 held off, peak 1.041 m | caught 05:30:00, 0 of 4794 off, peak 0.070 m |
| L1C all four at 03:53 | never caught, peak 1.0 to 2.1 m | caught 03:53:00, 0 of 4290 off, peak 0.087 to 0.091 m |

24 of 24 cases caught at the slip epoch with the key, 0 held samples off. Back under 5 cm for good: 87.5 min at
04:15, 12.5 min at 05:30, 109.5 min at 03:53, the same as the key-off cases that were caught. On case 28 the old pivot G12 is the only satellite
reset at 04:15 (key off: G25, G23, G10). Condition 3, the coherent detector first: of the 12 L1C cases it acts first
in 6 (-1, -2, +2 at 04:15 and 05:30, as without the key), the named-pivot handover in the other 6; it fired on the
new pivot in 1 (case 28, deferred). The 12 L2W cases are taken by neither: the slip detection before the update marks the
pivot disturbed and PivotManager hands it over and re-seeds it at the epoch, key on and off alike.

The 28 injected cases of `tbs3` (seven satellites, +-1 cycle on L1C or L2W at 04:15, key on) against their key-off
runs `tbs1`: 27 identical in grade; the 28th, G12 +1 L1C, is a pivot case of the same kind (G12 is the pivot at that
epoch) and now holds 68.9 % instead of 22.8 %, 0 wrong integers either way. The key-off run on mwz6
(`tbs2_a_L1p1_off5`) is byte-identical in both traces to the mwz4 key-off run.

**Field** (85 starts `agu3_rpbp` = `agu3_rpbx` plus the key, days 143 to 147). No named pivot in any start (counters 0);
the coherent detector fired 6 times (145 arht twice, bake, wuh2 twice; 147 wuh2). Both traces identical
to `agu3_rpbx` in all 85 starts: 0 differing held integers in 250,838 link-epochs, so there is no firing to check
against the raw phase.

**WUH2 day 143 05:26:00** (from disk, a proposal only; full reading in the shared note
`gl5u3_section9_wuh2_release_2026-12-03.md`). The release changes no state: the identity was unclear (G09 T 1319,
runner-up G13 59.9 over its 15.1), the worst-row rule reset G06, G11 (both held) and G25 to code (std 1000 m), and
kept G05, G09, G12, G19 at var 3.6e-4 although G09's L1C row still read -0.063 m after the three resets. The
position is re-estimated each epoch (sigma 54.8 m), so it rested on the kept holds: 0.10, 1.31, 0.15 m. The held set
"leaves" in the measure-only census because G11, the reference of the held pairs, was reset. Of the 13 drops of every
hold in the 85 reference starts, 12 change no ambiguity state (a pair end inflated or set; 3D under 7.5 cm); WUH2 is
the only one with a reset and a position cost. Proposal: with the key, a post-fit action on a held phase row under an
unclear identity refloats the constellation's held set (values kept, float variance) instead of re-seeding the worst
row from code, counted at both edges.

**Follow-ups, not done here.** The stale pivot map of the filter's measurement model is also read in
`KalmanOutlierResponse.cpp` (lines 156 and 478: the outlier response and the complete reset), where a pivot may be
reset or missed; earlier than this card. The four pivot cases were handed to the dense session (card GFU), result
pending there. From now on the truth-bed tags take the fresh base integration names (not `_rap_gps0_s_6`).
