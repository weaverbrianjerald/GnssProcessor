# HRT: a release test for the user's held integers that can fire

**STATUS**

- **id:** HRT
- **topic:** user-ar
- **status:** open
- **summary:** The user's armed release rule (`estimation.ambiguity_resolution.hold_release_cyc` 0.25) compares each
  held pair with the filter's ambiguity state, which the hold pseudo-observation (variance 1e-7 m²) pins to the held
  value each epoch: the difference is zero by construction and the rule has never fired (0 HOLDREL lines in 523 runs
  of seven rows; run-end "hold release 0" in every run). Read from disk, nothing built: the statistics the hold does
  not pin, measured over three known wrong fixes and the right holds of 85 field starts and 60 bed receivers, and a
  proposal (a hold-free twin float, reset to it, a bar on the released integers). Section 5: every whole-set leave
  of the held census is a reset or change of the search reference; the search-pair key removes 12 of 13, and more
  than half of the jump test's hold-share cost sits in them.
- **dates in the text:** 2026-12-04 (reading and proposal)
- **knobs / posture:** none new; nothing built, nothing armed. The rule read is
  `estimation.ambiguity_resolution.hold_release_cyc` (ARMED in the reference files, card ARU).
- **code:** read at `user/search-pivot-pair-2026-12-04` 92a4055 (the same rule at `int/2026-12-01` 9580e4b, line
  2322).
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_{agu3_rpbr,agu3_r4j,spp0,spp1}_<doy>_<site>` (85 each),
  `_rap_{ufb,sppb0,sppb1}_<rx>` (61 each). Readers and outputs: `D:/GnssProcessorSupport/gates/hold_release_test/`.
- **source:** the managing session (`local_b007c645`), order of 2026-12-04 on card SPP's finding (the fix at
  146_wuh2: nothing released it for 135 minutes).

**Outcome.** The release rule tests a hold against itself and cannot fire; the run-end counter "hold release 0" in
every run is inert wiring (standing invariants 1, 4 and 7). Of the statistics the traces give, the held rows'
post-fit phase residuals (signed, per row, 10-minute mean) catch the 146_wuh2 fix 25 minutes after it at a level no
right hold reaches, and miss the two others (144_wuh2, the bed's S28000SIM). A hold-free float beside the holds
catches 146_wuh2 in 9.5 minutes, but flags right holds where the float itself is over-confident (UTQI, QUIN): the
same float defect that makes the wrong fixes. Proposal: a twin float, observe mode first.

## 1. The defect (read 2026-12-04)

**The test.** `src/core/filter/AmbiguityResolver.cpp`, `resolveWlConstrained`, lines 2440 to 2464 at 92a4055 (2322
onwards at 9580e4b). For each remembered held pair (`held_pairs_`, key `sat_i|sat_ref|sig_hi|sig_lo`) it forms the
double differences `dd1 = x(i, L1) - x(ref, L1)` and `dd2` from the state vector `x` passed to the search, and
`holdMisfit_` (lines 299 to 309) returns the wide-lane misfit `d_wl = (dd1/λ1 - dd2/λ2) - held_wl` and the
ionosphere-free misfit `d_if` in narrow-lane cycles. The pair is contradicted when either exceeds `hold_release_cyc`
(0.25 cycle).

**Why the difference is zero by construction.** The state `x` is the filter's posterior of this epoch. At the
decision the fix is installed as a pseudo-observation of variance 1e-7 m² (`hold_variance`, "Kalman pseudo-obs, R =
0.0000 m²" in the log), and every later epoch the search re-fixes the same set from that state and installs it
again (`RealTimeEngineEstimate.cpp`, `resolveAmbiguities`: `setStateVector(fixed_state)`,
`setCovariance(fixed_covariance)`, `holdAmbiguities`). Between two searches the ambiguities have no process noise; the
measurement update moves a held double difference by its gain times the innovation, with a prior sd of 0.3 mm
against a phase sd of millimetres, so by a small fraction of a millimetre per epoch, while the bar is 0.25
narrow-lane cycle (2.7 cm). A wrong integer's misfit goes into the states that are free: position, ionosphere,
troposphere. The rule compares the held integer with a state that the hold itself set; it can fire only after a
reset of that state, when the memory is already gone (an arc restart forgets the hold).

**Counted on disk.** HOLDREL lines in `ambiguity_resolver*.log` (rotated files included): `agu3_rpbr` 0 in 85 runs,
`agu3_r4j` 0 in 85, `spp0` 0 in 85, `spp1` 0 in 85, `ufb` 0 in 61, `sppb0` 0 in 61, `sppb1` 0 in 61. The
`AR release:` lines (221 in `agu3_rpbr`, 219, 221, 227 in the others; none on the bed) are partner refloats; every
one carries "hold release 0" in its run total. The ledger row records the rule as ARMED since 2026-11-19 for the
case it was built for ("Nothing released a held pair that the data contradicted for 30 min at BAKE00CAN DOY 145",
card ARU section 8).

**What released S28000SIM's wrong hold on the bed.** No rule. In `_rap_ufb_s28` and `_rap_sppb0_s28` (identical)
the first hold is at minute 126.5; G03 is held one cycle off truth (L1C and L2W, frame free against truth; the
first-hold reading of -0.74 cycle is that cycle plus the float search reference's own offset). At minute 201.0
(tow 273150) the BSSD pivot hands over from G07 to G30, the held set's search reference: the held-pair memory is
keyed against G30, so it leaves (`HELDSET` G30 absent; G03, G06, G09 present) and `n_held` falls to 0 in the trace.
This is the release card UFC2 reports at about minute 200. The state keeps the wrong integer: from minute 201.0 to
249.5 G03 sits -1.0 cycle off truth against the pivot G30 at an ambiguity variance of 1.6e-8 m² (the hold's
variance, which nothing raises), then -0.71 against the next pivot G14, until G03 sets through 10 degrees at minute
251.5. The wrong integer left with the satellite. The same holds at 146_wuh2: four integers are still held at the
last epoch (minute 179.5). A second form of the defect follows: a hold whose memory is dropped (pivot hand-over,
reference change) leaves its pinned state in place, so "released" in the trace is not released in the filter.

## 2. Evidence the hold does not pin (read 2026-12-04)

**Episodes.** Wrong: `spp1_146_wuh2` (first hold minute 44.5, held to the end, up to 93 cm), `agu3_r4j_144_wuh2`
(first hold minute 59.5, 11 to 24 cm for 40 minutes), `sppb0_s28` (bed, truth, G03 one cycle). Right: the first held
run of every `spp0` start whose held 3D error stays under 10 cm (64 starts) and of the 60 other bed receivers
(truth-clean, card UFC2's reader). Unclear (held error 10 cm or more somewhere, not used for a null): 15 field starts,
among them 143 to 147 wuh2, 145 to 147 kokb and pohn, 146 to 147 dav1. Held rows: L1C and L2W rows whose ambiguity
variance is at most 1e-6 m² or ties the smallest non-zero variance of its signal (card UFC2's rule). Scripts
`hrt_read.py`, `hrt_sign.py`, `hrt_twin.py`, `hrt_joint.py`, outputs beside them.

**a. Pre-fit innovations of the held rows (`sd_innov_phase_m`).** Not usable. The trace's `sd_sigma_phase_m` is the
measurement sd only; the innovation's variance also carries the predicted states (position, troposphere, slant
ionosphere), which the trace does not record. The mean squared ratio over the held rows is 10 to 575 on right holds
(144_quin, 145_kokb, 144_wtzz) and 60 to 260 on the wrong 146_wuh2: no null can be written and the measured ranges
overlap.

**b. Post-fit phase residuals of the held rows, all rows pooled (`zr2`, window mean of (res / sigma)²).** Null
measured: right holds p50 0.08 to 0.10 and maximum 0.94 (field, 10-epoch window) and 0.63 (bed); the residuals are
shrunk (post-fit), so the level is a measured one, not a chi-square. At the field maximum (0.94): 146_wuh2 crosses at
26.0 minutes after the fix (med 1.28 in minutes 20 to 40, 5 to 10 in minutes 40 to 120); 144_wuh2 never (max 0.88);
S28000SIM never (max 0.72). A single wrong satellite among eight rows is diluted in a pooled mean.

**c. Post-fit phase residual per held row, signed (`T_row`, |window mean of res / sigma| times sqrt(W)).** A constant
integer error leaves a residual of constant sign on its row. Null measured (W = 20, 10 minutes): field right p50 1.51,
p99 4.92, maximum 6.39; bed right maximum 5.84; heavy-tailed and time-correlated (the residuals of one row are not
independent over 20 epochs), so no normal level applies. At 6.39 (no right episode crosses): 146_wuh2 at 25.0
minutes (G09 L1C), 144_wuh2 and S28000SIM never. At 5.0: 146_wuh2 22.5, 144_wuh2 80.5, S28000SIM 24.5 minutes (G06,
not G03), with 6 of 64 field and 7 of 60 bed right episodes released. The per-satellite form (L1C and L2W averaged
first) is weaker: the slant ionosphere takes the geometry-free part, leaving L1C and L2W residuals of opposite sign.

**d. Float rows' post-fit residuals (`zf2`).** Null measured, maximum 1.73; 146_wuh2 at 49.5 minutes, the others
never. **Slant ionosphere drift since the hold** (RMS of the change over its variance at the hold): unusable, the bed's
right holds exceed the field's level at 31 of 60 receivers (the variance at the hold is not the scale of the drift).

**e. Code residuals (`zc2`, window mean of (code res / sigma)² over the L1C code rows, and `zcr`, the same over the
start's own level before the hold).** Null measured, field maximum 2.67 (bed medians near 1.0, field near 0.23: the
two beds' code weights differ). At the field maximum: 144_wuh2 at 5.0 minutes (its window mean is 2.1 to 2.9 in the
first 20 minutes), 146_wuh2 never (0.65 to 1.29), S28000SIM never. The 30 cm at 146_wuh2 does not show in the code:
the float was already 28 cm off with the code before the fix, the code being consistent with it at its own noise.

**f. A hold-free float beside the holds (the twin).** Two rows of one start are the same run until either holds (the
search pivot key changes only the search), so from row A's first hold to row B's first hold, row B is the float
that row A would keep beside its holds. Statistic: `q = Σ_axes (x_held - x_float)² / σ_float²` over east, north, up.
The full form `d' (P_f - P_h)^-1 d` is chi-square with 3 degrees of freedom under right integers and a calibrated
float (Teunissen's fixed-float test); the traces carry only the float's diagonal, and `P_f - P_h <= P_f`, so `q` is
smaller than the full form and its chi-square level is conservative. Measured over 72 field right windows (median
9.5 minutes, 2,827 epochs) and 58 bed right windows (2,183 epochs): q p50 4.05 and 3.70 (near the chi-square mean of
3), but p99 36.6 (field) and 17.7 (bed). At the 1e-5 level (25.9): 146_wuh2 crosses 9.5 minutes after the fix (held
31 cm, float 19 cm, falling to 4.5 cm by minute 40); 2 of 72 field right windows cross (146_utqi, 147_quin) and 1 of
58 bed (S28000SIM key on, a right hold); the four unclear windows cross at 3 (144_utqi, 145_utqi, 146_pohn). In every
right window that crosses, the held solution is within 1 to 5 cm and the float is 9 to 17 cm off at a small stated
sd: the test sees a disagreement, and here the float is the wrong side. At 146_pohn (key off) the held solution is 9
cm off and the float 9 cm, with the hold's error reaching 24.5 cm: unclear either way. No twin window exists for
144_wuh2 (no row floats while `agu3_r4j` holds) or for S28000SIM's wrong hold (`sppb1` holds first and right).

**g. Twin and signed residual together** (both above their levels at one epoch): at q > 25.9 and T_row > 4.0,
146_wuh2 at 13.0 minutes, 1 of 130 right windows (146_utqi) and 3 of 4 unclear. The UTQI holds are not separated:
their held rows' residuals rise too (high-latitude ionosphere).

**Which statistics qualify** (a null written down or measured on the right holds, and a level set): b, c, d and e
(measured nulls, levels at the right holds' maximum); f (written null, chi-square 3, conservative; measured tail
heavier where the float is over-confident). Not a: no innovation variance on disk. Not the ionosphere drift: no scale.
None catches all three wrong fixes on disk: 146_wuh2 by b, c, d, f (9.5 to 50 minutes); 144_wuh2 only by e
(5 minutes); S28000SIM by none at a level free of right releases.

## 3. Proposal (nothing built)

**The principle, from the network.** The network's fixed-cycles ledger (`network.ambiguity_resolution.fixed_cycles`,
`FixedCycles.hpp` lines 13 to 18) places its integers in a detached solve so that the float stays float: feeding the
hold back "would let the hold confirm itself". The user's defect is that sentence. The smallest test that can fire
needs a float that the hold never touched.

**Statistic.** Keep a twin of the user filter that receives every measurement and no hold (the user's state is tens
of parameters; the twin doubles one filter's cost). Each epoch, for the held set H of the main filter:
`T = (â_tw - N_H)' Q_tw^-1 (â_tw - N_H)`, with `â_tw` the twin's double differences of the held pairs (narrow lane,
the wide lanes being decided by the MW detector) and `Q_tw` their covariance; and the position form
`q = d' (P_tw - P_main)^-1 d`. Null: chi-square with |H| and 3 degrees of freedom under right integers and a calibrated
twin. Level: α = 1e-5 per epoch on T (the network's unit test uses 1e-6), with persistence of 10 epochs (5 minutes),
because the twin's tail is heavier than the chi-square where the float is over-confident (section 2f).

**Response at the release edge (reset, not repair).** The main filter's state and covariance are replaced by the
twin's (position, troposphere, ionosphere and every ambiguity): the twin is the float the data support without the
hold, and a reset of the ambiguities alone would leave a position pinned at the wrong place with a held-sized
covariance. The held-pair memory is cleared. No integer is moved.

**Re-coupling edge.** The released integer vector (frame-free: the held double differences against one satellite)
is barred for 30 minutes: a search whose winning candidate reproduces it on the released satellites is refused
(counted), since the twin is the float that chose those integers and at 146_wuh2 it is still 16 cm off 20 minutes
later (4.5 cm after 40 minutes). After the bar the ordinary tests decide; a decision on the same integers is counted
as `after_same` (a right hold released), a different one as `after_other`. The test runs against the new holds as
against any.

**Counters and identities.** Release edge: `HRTREL tow T q n_held level pivot integers` (one line), run-end counts of
twin tests, epochs above the level, releases, satellites reset. Re-coupling edge: `HRTBAR` refusals with the barred
vector, `HRTREFIX after_same / after_other` with minutes since the release; run-end line with the four counts. A
pivot hand-over or reference change that drops held-pair memory also writes a line and, under this test, leaves the
state to the twin's next comparison (the memory and the state are tested together).

**False-release count on disk (position form only; the ambiguity form needs the build).** Over the twin windows of
the 85 field starts at q > 25.9 (1e-5): 2 of 72 right windows (146_utqi, 147_quin), with the 10-epoch mean 2 of 72;
on the bed 1 of 58. With the level at the right windows' maximum (55.1): 0 of 130, 146_wuh2 at 18.0 minutes, and
144_utqi (held 2 to 4 cm, float 6 to 11 cm) released at 27.5 minutes. These windows cover the first 0 to 40 minutes
after a hold (median 9.5 minutes); the later null needs the twin on every held epoch.

**What the twin cannot settle alone.** Its null rests on a calibrated float, and the user's float is over-confident
at exactly the sites with the wrong fixes (146_wuh2: 3.0 to 4.8 times its stated sd before the fix; card UFC's
question; card NFP for the network's float). A twin release on an over-confident float releases right holds at UTQI
and QUIN (section 2f). The twin and card UFC's calibration are one question: the twin makes the float's error
visible, the calibration sets its level.

**Order proposed.**
1. The twin in observe mode (default off, byte-identical off): the twin filter and the statistics T and q in the
   satellite and closed-loop traces, no release. Read on the 85 starts and the bed: the null of T over every held
   epoch, the wrong fixes' crossing times, and the twin's own calibration (its error over its stated sd), which is
   card UFC's measurement made at every epoch.
2. With that null, the release armed at a level set on it, with the reset and the bar above; graded as card SPP: wrong
   holds on the bed and wrong-looking holds in the field must not rise, right releases counted with `after_same`.
3. Without a twin (a fallback that needs no second filter): the signed held-row residual (section 2c) at the right
   holds' maximum, 6.4 at W = 20, which shortens 146_wuh2's wrong hold from 135 to 25 minutes and releases no right
   hold on disk, but catches neither of the other two. Its reset has no twin to return to: the position covariance
   would have to be re-opened (to the start's initial sd), a cold restart of the position.

## 4. What the network has that the user could reuse (read 2026-12-04)

The network pins its held integers as one diagonal prior row per band at sd 1e-4 m (`RingFix.hpp` line 92), the same
self-pinning as the user's 1e-7 m², and never compares a hold with its pinned state: it judges holds by post-fit
residuals or by a detached float. **Entry re-validation** (`network.ring_fix.entry_revalidate`) checks a held link
only where a chain is cut, by the Melbourne-Wübbena and geometry-free level steps across a tracking gap against the
receiver's own empirical gates; the gap test is per station and reusable for a user's arc that returns across a gap,
the chain context is not. **The near-null monitor and guard** (`nn_monitor`, `nn_guard`) centre code combinations on
the medians of other chords of the same satellite and receiver: network-only, and rejected in the network itself (12
of 13 moves and 10 of 11 releases on right chords, card NRF sections 108.1 and 115.1). **The release on the phase's
sign** (card HLA, `network.ring_fix.sign_release`) takes the 30-minute mean of a held link's post-fit narrow-lane
residual and scales it by the other held links of its elevation band; the raw quantity is section 2c's statistic and
is computable for one receiver, the scale is not (the user has 4 to 7 held satellites, and card HLA3 measured the
cross-link scale as heavy-tailed, t with 4 to 5 degrees of freedom, and the effective sample as about 16 per
30-minute mean); its bar of 3600 s on released integers and its same / other count are reusable as they stand.
**The float vehicle** (`ambiguity_vehicle: float_kf`, card RF-1) is the carrier of the station ambiguities with a
bounded drop as its slip response, not a float kept beside fixes; the network's float beside fixes is the
fixed-cycles ledger (unit test chi-square 2 at α 1e-6 from the float's pair covariance, `fcyc::scoreUnits`,
`revalidateUnits`), KEEP_OFF as a measure-only instrument after clean arcs were released 30 and 779 times in 2 hours
(card FCFC, mostly by the held solve's acceptance on right integers), with a field unit exceedance 4,270 times
nominal. Reusable by the user: the
detachment principle (section 3), the unit test's form, the bar and the same / other counts, the gap test. Not
reusable: every scale built from other stations or chords.

## 5. Whole-set leaves of the held census (read 2026-12-04, 04:57)

Ordered by the managing session after card UGR section 5.2 (on the truth bed, one held satellite's MW slip takes every
hold with it, back 37 minutes later). Script `hrt_leaves.py` (outputs `hrt_leaves.txt`, `hrt_leaves_events.csv`,
`hrt_leaves_jumpcost.csv`). A whole-set epoch is an epoch at which three or more satellites leave the held set while
still present (`HELDSET ... leave cause=present`).

**How the census counts.** `AmbiguityResolver.cpp` lines 1880 to 1910 (92a4055): a satellite is in the held set when
its double difference against the search's reference (the pairs of this epoch's search) has a held variance on at
least two signals, and the reference is in the set with them. A held set is therefore expressed against one satellite.
When that satellite's own ambiguity is reset, or the search takes a different reference that is not held, every pair
loses its held variance in the census and in the search at once, while the double differences between the other
satellites stay pinned in the state.

**Counts (sums over 85 starts).**

| row | joins | leaves while observed | by absence | whole-set epochs (starts) | reference reset at that epoch | reference changed to an unheld satellite | a GF jump at that epoch | back to the count before, median |
|---|---|---|---|---|---|---|---|---|
| agu3_r4c | 876 | 112 | 350 | 13 (12) | 4 | 9 | 0 | 5.8 min (3 not back) |
| agu3_r4j | 1,015 | 276 | 334 | 34 (23) | 14 | 20 | 19 | 7.5 min (5 not back) |
| spp0 | 876 | 112 | 350 | 13 (12) | 4 | 9 | 0 | 5.8 min (3 not back) |
| spp1 | 848 | 55 | 286 | 1 (1) | 1 | 0 | 0 | 18.0 min |

(`agu3_r4c` and `spp0` equal `agu3_rpbr` trace for trace, so their rows agree.) Every whole-set epoch of the four rows
has one of the two causes: the reference among the leavers with its own reset logged at that epoch (a phase-bias
discontinuity reset, an MW slip, a GF jump), or a change of the search reference to a satellite not held (at ARHT, for
example, the reference moves from G14 to the rising G30 on four of five days). Back to the count before: 19.0 minutes
median after a reference reset, 4.5 after a reference change (key off, `agu3_r4c`); 9.0 and 7.0 in `agu3_r4j`.

**(1) The reference, and the search-pair key.** Yes. A whole-set epoch with a reset has the reset satellite as the
search's reference after that epoch: either it was the reference (11 of the 19 jump epochs of `agu3_r4j`), or the
search moves its reference to it (the other 8: 144_quin G03, 145_bake and 146_bake G04, 145_dav1 G20 and G15,
147_arht G14 and G22, 147_dav1 G15; the reference rule takes a satellite whose ambiguity was just reset). The
remaining whole-set epochs are reference changes without a reset. With the key on
(`spp1`), where the frozen BSSD pivot is the reference of every group and its hand-over to a held satellite is an exact
relabelling (card SPP section 3), whole-set epochs fall from 13 to 1 and leaves while observed from 112 to 55. The one
left (147_bake minute 66) is a pivot hand-over to a satellite not held (`SPPREF` G31 to G28), back in 18 minutes.

**(2) The jump test's cost.** `agu3_r4j` against `agu3_r4c`, epochs after minute 60: hold share median 95.0 against
86.7 %, lower at 22 starts; 831 epochs held in r4c and not in r4j, 438 the other way. Of the 831, 463 (55.7 %) lie in
an r4j gap (no held pair) that starts at a whole-set epoch with a GF jump reset at that epoch. The jump test resets
the reference itself at 11 of its 19 whole-set epochs (DAV1 G15 three times, ARHT G08 and G22, BADG G11 and G21, BAKE
G04 and G16, G24 twice); after the 19 jump-started whole-set epochs the count is back in 11.5 minutes median and up to 109.5
(143_dav1 minute 56; 147_dav1 minute 48: 101.5), 4 not back by the run's end. More than half of the jump test's cost in hold share is the census
and search losing every pair when the reset satellite is the reference, not the loss of the reset satellite itself.

**For the proposal.** A slip of the reference needs to cost the other pairs nothing: the double differences between
the other held satellites keep their held variance in the state, and only the reset satellite's own ambiguity is
free. Two forms remove the loss: (a) the search-pair key, where the reference is the frozen pivot, never reset (a slip
of the pivot satellite is a pivot hand-over, exact when the new pivot is held); (b) with the key off, a reference
chosen among the held satellites, so that a reset or a newly risen satellite never becomes the reference of a held set
(today it does: section 5 (1))
(the re-key of card SPP section 3 already re-expresses the held-pair memory through a bridge when the new reference
was held against the old). Under (a) the census counts `leaves_present` measure releases and resets of non-reference
satellites; under the key off, 9 of 13 of them are bookkeeping of the reference. The release test of section 3 is
read against the held set's state, not against the census, so it is unaffected by the choice; its reset of a released
set (the main filter to the twin) is a reference-free operation.
