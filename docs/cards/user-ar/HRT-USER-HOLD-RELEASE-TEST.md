# HRT: a release test for the user's held integers that can fire

**STATUS**

- **id:** HRT
- **topic:** user-ar
- **status:** open
- **summary:** The user's armed release rule (`estimation.ambiguity_resolution.hold_release_cyc` 0.25) compares each
  held pair with the filter's ambiguity state, which the hold's install (a pseudo-update at variance 1e-7 m² on every
  successful search) pins to the held value: the difference is zero by construction and the rule has never fired (0
  HOLDREL lines in 523 runs of seven rows). Second form, the more serious: a hold whose memory is dropped (the bed's
  S28000SIM at a pivot hand-over) leaves the state pinned one cycle off for 48 minutes. Read from disk, nothing built:
  the statistics the hold does not pin (section 2); section 5, every whole-set leave of the held census is a reset or
  change of the search reference (more than half of the jump test's hold-share cost, at no cost in position, 5a); the
  rulings and the design comparison (section 6: one untouched float, the integers in a memory free of the reference,
  the fixed solution by conditioning, recommended); the observe step as float-twin runs (sections 7 and 8): the
  position form at the stated alpha catches 146_wuh2 in 9.5 minutes, 145_wuh2 and 146_pohn, misses S28000SIM and
  144_wuh2, releases no right hold with the search-pair key off and 4 with it on; the float is over-confident by
  1.7 (bed) and 2.7 (field) in z2 at the median, 6 to 10 at WUH2, POHN, UTQI, SCRZ; its innovations read it
  under-confident, so the factor of section 6d is withdrawn.
- **dates in the text:** 2026-12-04 (reading, proposal, rulings, design, pre-registration, observe step read)
- **knobs / posture:** none new; nothing built, nothing armed. The rule read is
  `estimation.ambiguity_resolution.hold_release_cyc` (ARMED in the reference files, card ARU). Section 7's float
  twins set `network.closed_loop.ar_mode` 0 in copies of the held rows' bases.
- **code:** read at `user/search-pivot-pair-2026-12-04` 92a4055 (the same rule at `int/2026-12-01` 9580e4b, line
  2322); section 6 at `int/2026-12-01` ac99799.
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_{agu3_rpbr,agu3_r4j,agu3_r4c,spp0,spp1}_<doy>_<site>` (85
  each), `_rap_{ufb,sppb0,sppb1}_<rx>` (61 each); section 7: `_rap_{agu3_r5f,agu3_r5fj,agu3_r5j,agu3_r5js}_<doy>_<site>`,
  `_rap_hrtbf_<rx>`. Readers and outputs: `D:/GnssProcessorSupport/gates/hold_release_test/`.
- **source:** the managing session (`local_b007c645`), order of 2026-12-04 on card SPP's finding (the fix at
  146_wuh2: nothing released it for 135 minutes); accepted at 68798aa with four rulings (section 6).

**Outcome.** The release rule tests a hold against itself and cannot fire; the run-end counter "hold release 0" in
every run is inert wiring (standing invariants 1, 4 and 7), and a dropped memory leaves its wrong integer pinned in the
state. Of the statistics the traces give, a hold-free float beside the holds catches 146_wuh2 in 9.5 minutes but
flags right holds where the float is over-confident (UTQI, QUIN); the fallback without a float is closed. Design
recommended (section 6): one float recursion no hold touches, the held integers in a memory free of the reference,
the fixed solution formed by conditioning, release as removal from memory, an entry test against the float, the
float's covariance scaled by a factor the run measures. Observe step (section 8): at the stated covariance the twin
catches one wrong fix in 10 minutes and two others later, misses two, and releases right holds only where the
float is 3 to 4 sd off; the float's own innovations cannot supply the factor (they read it under-confident).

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

### 5a. Addendum (read 2026-12-04, 05:07): the error over the 463 epochs, and the reference rule

**The error where the census loses the set.** Over the 463 epochs of (2) (held in `agu3_r4c`, no held pair in
`agu3_r4j`, in a gap a jump-started whole-set epoch opened), the 3D error of `agu3_r4j` is 1.8 cm median and 4.6 cm at
the 90th percentile, against 1.8 and 4.0 cm for `agu3_r4c` at the same epochs (median of the per-epoch difference 0.0
cm). Over the other 368 of the 831 it is 4.6 and 8.7 cm against 2.1 and 4.3 cm (difference 2.3 cm median). The part
of the jump test's hold-share cost that sits in whole-set leaves is a loss in the count, not in the position: the
differences between the other satellites stay pinned in the state through the gap. Reader:
`gates/hold_release_test/hrt_leaves_err.py` (output `hrt_leaves_err.txt`).

**A defect of its own, with the search-pair key off: the reference rule takes the satellite with the least
information.** `src/core/filter/AmbiguityResolver.cpp`, `buildDdPairs`, lines 566 to 582 at `int/2026-12-01` ac99799
(566 to 579 at 92a4055): the reference of each (constellation, signal) group is the candidate of highest
elevation, and a candidate is any ambiguity with a non-zero value and variance above the elevation mask (lines 524 to
537). An ambiguity reset one epoch earlier is a candidate like any other, so a reset satellite of highest elevation
becomes the common end of every pair of its group (8 of the 19 jump-started whole-set epochs, section 5 (1)). The
held-pair memory is then lost in two places: a hold is forgotten when an arc of either of its satellites restarts
(lines 273 to 279), and the census counts a pair held only from its double difference's variance against the current
reference (`censusHeldPairs_`, lines 1867 to 1912; `isHeldDdVariance`, line 1883), so a reference whose own ambiguity is
free leaves no pair held. Registered here, nothing built: section 6 decides how the reference is kept.

## 6. Rulings of 2026-12-04 and the design to compare before a build (written 2026-12-04, 05:10)

**Accepted** by the managing session at 68798aa (the defect checked in the source and in the run-end lines of
`spp1_146_wuh2`, `agu3_r4j_144_wuh2` and `agu3_r4c_145_wuh2`). Its rulings:

1. The fallback without a float (section 3, order item 3: the signed residual at 6.4) is closed: its level is the right
   holds' maximum, learned from these days, and it catches one of the three wrong fixes.
2. The level is never set on a measured null. It stays the stated alpha on the written chi-square. Where the float is
   over-confident, the correction belongs in its covariance, by a factor that the run measures on itself; one definition
   serves the acceptance side (card UFC2's continuation) and this statistic, agreed with that card's worker through the
   managing session. Section 3's "level set on that null" (order item 2) is withdrawn by this ruling.
3. The 30-minute bar of section 3 is replaced by an entry test: a candidate vector enters only if its own T against the
   float is under the level. A released vector cannot return while the float contradicts it, and the acceptance side
   gains the absolute fit of the best candidate, which the ratio and the success rate never test. `after_same` and
   `after_other` stay as counts. A time bar returns only with a case that needs it.
4. The design below.

**Correction to section 1 (2026-12-04, 05:10).** The hold is not installed by `holdAmbiguities`: that function and
`holdAmbiguitiesDd` return unless `ar_mode` is 3 (`AmbiguityResolver.cpp` lines 4430 and 4507 at ac99799), and the
reference user runs `network.closed_loop.ar_mode` 1. The install is the search's own Joseph pseudo-update of the fixed
pairs at `hold_variance` 1e-7 m² (lines 2964 and 3281 on the wide-lane-constrained paths, 1068 and 1135 on the full
search), written into the filter by `resolveAmbiguities` (`RealTimeEngineEstimate.cpp` lines 531 to 532), on every
epoch whose search succeeds, and every such search re-includes the held pairs. The ambiguity process noise is 1e-12
m²/s (`filter.process_noise.ambiguity_q`), not zero. The finding of section 1 stands: the state the rule reads is set
by the hold.

### 6a. Two designs

**(a) The twin of section 3.** A second filter that receives every measurement and no hold, beside a main filter that
keeps writing its fixed state back. Release: the main filter reset to the twin.

**(b) The network's detachment taken whole.** ONE float recursion that no hold ever touches; the held integers kept in
memory; the fixed solution formed every epoch by conditioning the float on them,
`x_fix = x_f - P_fa Q_a^-1 (â - N)`, `P_fix = P_f - P_fa Q_a^-1 P_af`, as output. Release is a removal from memory.

**Equal while nothing is released.** For constant ambiguities in a linear Gaussian model, conditioning once on
`a = N` at epoch k gives the same `x_fix` as installing `a = N` at the fix and carrying it: the random walks of
position (`position_q` 100), ionosphere and troposphere do not break this, since the constraint acts on states without
process noise. Two numerical departures, both below a millimetre: the ambiguity process noise of 1e-12 m²/s (about
1e-7 m² over a day, the order of `hold_variance`) and the install's finite R of 1e-7 m², accumulated over every
successful search. The fixed output of (b) does not reproduce today's held run byte for byte, for the behavioural
reasons listed below.

**What (b) has that (a) does not.** One owner of the state (the project's rule against a sibling class owning parallel
state; (a) is that sibling); no second filter's cost; a release that only removes integers from memory (no reset to a
twin, and section 1's second form, a memory dropped while the state stays pinned, cannot occur, since the float never
held anything); T and the position form at hand every epoch, for the release test (section 3) and the entry test
(ruling 3) alike.

### 6b. What stands against (b)

Read in the source at ac99799 (a subagent's survey; every citation below was checked in the source). Each reader of
the filter state after a fix, what it reads today, and what it would read under (b):

| reader | today | under (b) | size |
|---|---|---|---|
| The next epoch's search (`resolve*`, reads `getStateVector` / `getCovariance`) | the held filter: held pairs at about 1e-7 m², which dominate the ratio, the success rate and the `nl_pair_*` tests | the float conditioned on the memory first; `searchUnheld_` (line 1951) already does this algebra | the largest change: the memory on every search path, one conditioning function |
| The held memory `held_pairs_` (line 628) | filled only when `hold_release_cyc` is above 0 and only on the wide-lane-constrained paths; the full search and the extra-wide-lane-first path keep none | the only record of the fix, so filled on every path that fixes | generalised to every path |
| The census `censusHeldPairs_` (1883), `searchUnheld_` (1964), `heldSatellites()` (header line 1161) | "held" from a double difference's variance at hold scale (`isHeldDdVariance`) | from the memory; on the float nothing has hold-scale variance | about 30 lines |
| Readers of `heldSatellites()`: the float phase scale (`RealTimeEngineEstimate.cpp` 172), the ionosphere-file rule (326), the unrecorded-satellite prune (`RealTimeEnginePrepare.cpp` 342), the jump test's response (`RealTimeEngineSlipQc.cpp` 968) | the census | the memory, through the same accessor | none beyond the census |
| The code-bias gap response (`RealTimeEngineCodeBiasGap.cpp` 168 to 175) | "held" from a per-key variance under a threshold and a whole-cycle value | from the memory | about 30 lines |
| The ionosphere-file rule (`RealTimeEngineEstimate.cpp` from line 318) | the state's ionosphere value and variance, conditioned by the hold | the float's (its held flag from the memory) | about 5 lines |
| The extra-wide-lane-first path (`state_written`, `RealTimeEngineEstimate.cpp` lines 526 to 529) | writes the decided lanes into the filter | into the memory and the output conditioning | part of the search change |
| The pre-update screen, the identification, the post-fit worst row and its resets (`RealTimeEngineScreen.cpp`; `KalmanFilter.cpp`; `KalmanPostFitQc.cpp` 1165 to 1170), the ambiguity-level check | innovations and residuals against the held state | against the float: a slip on a held satellite is partly absorbed by its float ambiguity, so these tests soften | no code; their thresholds re-checked on runs |
| Seeds of new ambiguities, the pivot hand-over seed, the clock jump bar, the BSSD re-gauge | the state's clock, ionosphere and position | the float's; seeds carry large variance, the re-gauge is common mode | none |
| Slip detectors (MW, TurboEdit, the GF jump test) | raw observables (TurboEdit's repair adds a cycle count to the state, linear) | unchanged | none |
| Output: `writeEpochTraces`, `getPosition` and the closed-loop and satellite traces | the filter | the fixed solution, formed every epoch including epochs whose search fails or does not run; `ppp_state_` stays on the float (the ingest and the next epoch's sync read it) | 60 to 100 lines |
| The state snapshot (`RealTimeEngineStateSnap.cpp` 491 to 492) | x and P only; holds survive a resume through the collapsed P | the memory added to the snapshot and its fingerprint | 60 to 100 lines |
| The hold release (from line 2440) | the held state (the defect) | the float: the intended change | the test itself |

Estimated size: in `AmbiguityResolver`, 250 to 300 lines over 8 to 10 functions; in the engine, 150 to 250 lines,
mostly `resolveAmbiguities`, the outputs, the code-bias gap response and the snapshot; a key and its ledger row.

**Why the fixed output departs from the held run beyond the numerical floor.** (1) Later searches accept today on the
collapsed covariance; under (b) they search the float conditioned on the memory, the same algebra, so the set of fixes
agrees only if that conditioning is applied before every test the search runs. (2) The gates that read the current
state (the screens, the identification, the ambiguity-level check, the ionosphere-file test, the code-bias gap
response) see float innovations: their decisions move. (3) A reset of a held key zeroes only its own row and column
(`StateManager.cpp` lines 505 to 507): today the hold's information stays in position, ionosphere and the other
ambiguities after the reset; under (b) it leaves with the key. That is section 1's second form removed, and it means
the two runs part at the first slip, refloat or release. Agreement is expected at the sub-millimetre level until the
first gate decision or reset differs; the comparison of a (b) build against the held run is read on those terms
(identical up to the first differing decision, every differing decision listed).

### 6c. A memory free of the reference

Today the memory is keyed by the reference: `held_pairs_` is keyed `sat_i|sat_ref|sig_hi|sig_lo` (line 628), a restart
of either satellite erases the pair (lines 273 to 279), and the census counts against the current search reference.
A reset of the reference therefore forgets every pair of its group, though the differences between the others stay
determined. A re-expression exists: `rekeyHeldPairsToReference` (lines 347 to 398) re-keys a group from an old to a new
reference through the bridge pair (new minus old), and drops the pairs it cannot bridge; it runs only at a change of
the search reference and only with `search_includes_pivot` on (lines 704 to 707). The memory free of the reference:

- before a restart erases the pairs of a reference, the group is re-keyed to a held survivor through the existing
  function (the bridge is the survivor's own held pair), then only the restarted satellite's pair is dropped; the same
  at every change of the search reference, with the key on or off;
- equivalently, the integers kept per satellite against one anchor per (constellation, signal) group, any pair formed by
  subtraction; the anchor carries no meaning and needs no re-keying;
- the census counted from the memory, not from a variance.

Cost: the first form is about 20 lines in the forget path plus the census from memory (about 30 lines, the same change
(b) needs). Under (b) the memory is the only record of the fix, so it must be free of the reference; under (a) it is a
bookkeeping repair. With it, neither a reset nor a change of the reference costs the other pairs, and the reference
rule's choice of a reset satellite (section 5a) no longer reaches the held set; the rule is then a matter of the
search's conditioning only.

### 6d. The calibration factor (ruling 2): the definition proposed for agreement

The statistic is computed with the float's covariance scaled by `k²`: `T = (â - N)' (k² Q_a)^-1 (â - N)`, alpha 1e-5 on
chi-square with |H| degrees of freedom, as written. The proposal for `k²`, a quantity the run measures on itself
without truth: the windowed mean of the float's normalized innovation squared over its phase rows, `v' S^-1 v / m`
(30 minutes, the user's own float; bounded below by 1). Whether it tracks the float's position over-confidence is
measured on the bed against truth (section 7, reading 5 gives the truth side; the innovation side needs the build's
trace column). The definition is not final until the managing session has agreed it with card UFC2's worker; this card
uses whatever that agreement gives, in one place for both sides.

### 6e. The recommendation

Design (b), with the memory free of the reference (6c), the entry test (ruling 3) and the release as a removal from
memory. Nothing in 6b is a cost of principle: the largest item, the search on the float conditioned on the memory, is
the algebra `searchUnheld_` already carries; the rest are readers that move from a variance test to the memory, the
output formed every epoch, and the snapshot. The behaviour of the screens on the float is the one open question that
only runs answer, and section 7's twins measure it in part (the float's error over its sd).

## 7. The observe step as runs: pre-registration (written 2026-12-04, 05:10, before any run of it is read)

**Rows.** A run with the user's integer search off (`network.closed_loop.ar_mode` 0, the key that sets the replayed
consumer's search; `estimation.ambiguity_resolution.mode` is not read by the consumer) is the float that the held run
would keep beside its holds. No float-only row of this posture is on disk: the one row with the search off,
`agu3_pppGps0`, is a different posture (standard PPP, without the network's products), and the earlier `*f` rows (for example `agu3_re26c0f`) keep the
search running with the ratio at 1e9. Arms: copies of the rows' own bases with only the named keys and the run paths
changed, one slot each, through the run gate.

| row | base | keys | engine | priority | twin of |
|---|---|---|---|---|---|
| `agu3_r5j` | `_rap_agu3_rpbx_<doy>_<site>` | `gf_jump_m` 8 | `gnss_processor_m1204r5.exe` | 05 | (card SPP) |
| `agu3_r5js` | same | `gf_jump_m` 8, `search_includes_pivot` | same | 05 | (card SPP) |
| `agu3_r5f` | same | `ar_mode` 0 | same | 06 | `agu3_r4c`, `spp0`, `spp1` |
| `agu3_r5fj` | same | `ar_mode` 0, `gf_jump_m` 8 | same | 06 | `agu3_r4j`, `agu3_r5j`, `agu3_r5js` |
| `hrtbf` (61 receivers) | `_rap_ufb_<rx>` | `ar_mode` 0 | `gnss_processor_spp1204.exe` | 06 | `sppb0`, `sppb1` |

Only `agu3_r5fj` has its held rows on the same engine (`agu3_r5j`, `agu3_r5js`). The held rows of `agu3_r5f` ran on
`gnss_processor_m1204r4.exe` (`agu3_r4c`) and `gnss_processor_spp1204.exe` (`spp0`, `spp1`); the bed's held rows and
their twin share `gnss_processor_spp1204.exe`. The managing session found m1204r5 identical to m1204r4 in products and
every trace on three runs (2026-12-04), so `agu3_r4c` and `agu3_r5f` differ by the search alone if that carries over.

**Reading 1, first check (before any statistic).** For each held run and its twin, the closed-loop trace columns
`n_sats east_m north_m up_m sig_e_m sig_n_m sig_u_m` and the satellite trace are compared epoch by epoch from the
start to the held run's first epoch with `n_held` above 0 (and, separately, to its first `ar_success`). Equal means
equal to the printed digits. A pair that differs is reported with its first differing epoch and the log lines of both
runs at it, named by what the search changes besides the hold (a state written by the extra-wide-lane path, a
code-bias reset of `wl_branch_check`, a partner refloat, a reference-satellite rule, or the engine). A pair that
differs for a reason outside the search is still read below, marked, and kept out of the false-release count.

**Reading 2, the position form at every held epoch.** For every held epoch (`n_held` above 0) of every held row
(`agu3_r4c`, `spp0`, `spp1` against `agu3_r5f`; `agu3_r4j`, `agu3_r5j`, `agu3_r5js` against `agu3_r5fj`; `sppb0`,
`sppb1` against `hrtbf`): `q = sum over east, north, up of (x_held - x_twin)^2 / sig_twin^2`, the twin's stated
variance only (conservative against `d' (P_twin - P_held)^-1 d`, section 2f). Level: alpha 1e-5 on chi-square(3),
25.90, as written; no level is set on these runs. Two forms: per epoch, and with persistence (10 consecutive held
epochs above). Reported per row: held epochs, epochs above, held spans with a crossing, both forms.

**Reading 3, the three wrong fixes.** The crossing time, per epoch and with persistence, in minutes after the fix:
146_wuh2 (`spp1`, and in `agu3_r5js` if it holds there), 144_wuh2 (`agu3_r4j`, `agu3_r5j`), the bed's S28000SIM
(`sppb0`). Wrong-looking holds in the field are the held spans whose 3D error is 10 cm or more for 10 consecutive
epochs (no truth of the integers there); on the bed, the held spans whose 3D error is 10 cm or more for 10
consecutive epochs, with S28000SIM in `sppb0` expected; any other is reported by name.

**Reading 4, the right holds that cross.** Every held span that is not wrong-looking (3D error under 10 cm at every
held epoch) and crosses, by start, with its held 3D error, the twin's 3D error and the twin's stated 3D sd at the
crossing, and the minutes since the span began. The count of right spans crossing over all right spans is the
false-release count of the position form (per epoch and with persistence).

**Reading 5, the float's error over its stated sd.** For each twin run at every epoch: `z_e = east_m / sig_e_m`,
`z_n`, `z_u`, and `z2 = (z_e^2 + z_n^2 + z_u^2) / 3`. Per site (field: against the station's known coordinates; bed:
truth): the mean and the 50th, 90th and 99th percentiles of `z2`, the mean of each component's `z^2`, from minute 0
and from minute 30. This is the measurement the acceptance side's calibration factor needs (ruling 2); it is reported
as measured and does not enter the level of readings 2 to 4.

**Reading 6, the ambiguity form.** It needs covariance the traces do not carry. A later build would add, per epoch
of the user (closed-loop trace) and per held pair (satellite trace): the twin's double difference of each held pair
in cycles (`amb_tw_cyc`), its sd (`amb_tw_sd_cyc`), the held integer (`amb_held`), the statistic `T` and its degrees
of freedom (`T_amb`, `T_dof`, computed in the engine from the full `Q_tw` of the held set, since a covariance matrix
of tens of entries per epoch is not a trace column), the twin's full 3 by 3 position covariance (`cov_en`, `cov_eu`,
`cov_nu` beside the sds) and the held filter's (for `d' (P_twin - P_held)^-1 d`), and the calibration factor of ruling
2 with the statistic scaled by it (`T_amb_k`).

**Not read from these runs.** No release is simulated; no level is chosen; no arming follows.

**Added before the search-off rows started (2026-12-04, 05:18, the managing session).** `agu3_r5f`, `agu3_r5fj` and
`hrtbf` carry `estimation.log_innovation_test` true (INNOV lines in the log only: each row's innovation over the
square root of its S), for the float's covariance factor of card UFC2 and for this statistic's null; set in each arm
before its run (`gates/search_pivot_pair/r5/add_innov_key.py`, 231 arms, none started). Two further readings: (7) the
key changes no trace (reading 1 read with it on: a held row and its twin that differ in anything but the log are
named with what differs); (8) the log's size per run with the key on (the INNOV lines' share of the run's logs).

## 8. The observe step read (2026-12-04, 05:44)

**Runs.** `agu3_r5f`, `agu3_r5fj` (85 each, `gnss_processor_m1204r5.exe` as the renamed copy in
`gates/exe/x64-Release-hrt_m1204r5/`, sha256[:16] bc21b8f6ac863c28) and `hrtbf` (61, `gnss_processor_spp1204.exe`), every
run exit 0, about 20 s each. 34 runs of `agu3_r5fj` ran before the `kalman_filter` logger was enabled (the INNOV lines
are written at info level by a logger the arms keep off and at warn: `logging.enable_kalman_filter` true and
`logging.levels.kalman_filter` "info" were added to every search-off arm, log only); they were run again, their first
logs kept as `logs_nokflog`. Two controls without the key or the logger: `agu3_r5fjnk_146_wuh2`, `hrtbfnk_s28`. Readers:
`gates/hold_release_test/hrt_twin_r5.py` (readings 1 to 5; `hrt_twin_r5.txt`, `hrt_r5_first_check.csv`,
`hrt_r5_spans.csv`, `hrt_r5_z2.csv`), `hrt_r5_checks.py` (7 to 9), `hrt_r5_innov_vs_z2.py` (9).

**Reading 7, the key changes no trace.** The 34 runs twice (logger off, then on): both traces identical by sha256 at 34
of 34. The controls without the key or the logger against their search-off runs with both: both traces identical
(`agu3_r5fjnk_146_wuh2`, `hrtbfnk_s28`).

**Reading 8, the log's cost.** `kalman_filter.log` with the key on: 0.6 MB median per field run (largest 1.5 MB), 1.2
MB per bed run (largest 1.4 MB); one INNOV line per update pass (360 per field run, 720 per bed run). The whole logs
folder of a search-off run is 2.1 MB (field) and 3.9 MB (bed) median, against 4.6 and 9.7 MB for the held rows, whose
resolver log the search-off runs do not write.

**Reading 1, the first check.** On the bed the twin equals both held rows to the printed digits up to the held run's
first fix at 61 of 61 receivers. In the field it does at 71 of 85 starts (72 of 85 under the jump test); the 14 starts
that differ (BADG 143, 144, 146; UTQI 143 to 147; WUH2 143 to 147; BAKE 145, the last not under the jump test) differ
from the epoch after a partner refloat of the held run's resolver (`PARTNERREL`, `refloat_partner_signal`: one signal
of a satellite restarted while another carried on, so all its signals are refloated), which the search-off twin, built
without a resolver, does not make. Largest position difference before the first fix: 7.3 cm (144_wuh2), the others at
most 5.1 cm. So the search changes one thing besides the hold before the first fix: the partner refloat. These pairs
are still read below (the refloat is part of the search), and named where they matter. The form "up to the first
epoch with `n_held` above 0" differs at almost every pair by construction: the epoch of the first success writes the
fixed state and `n_held` rises the epoch after.

**Reading 2, the position form at every held epoch** (alpha 1e-5 on chi-square(3), 25.90; spans of consecutive held
epochs; wrong-looking: 3D error 10 cm or more for 10 epochs in a row; right: under 10 cm at every epoch; else unclear):

| held row | spans (right, wrong, unclear) | held epochs | epochs above | spans crossing (per epoch, persistent) |
|---|---|---|---|---|
| `agu3_r4c`, `spp0` (identical) | 94 (76, 6, 12) | 16,984 | 64 | 3, 2 |
| `spp1` | 81 (63, 5, 13) | 20,485 | 500 | 9, 7 |
| `agu3_r4j`, `agu3_r5j` (identical) | 114 (96, 5, 13) | 16,388 | 70 | 3, 2 |
| `agu3_r5js` | 83 (64, 4, 15) | 20,356 | 404 | 6, 5 |
| `sppb0` | 82 (48, 4, 30) | 32,798 | 19 | 1, 1 |
| `sppb1` | 62 (36, 2, 24) | 35,085 | 21 | 1, 1 |

**Reading 3, the wrong fixes and the wrong-looking spans** (minutes after the span began; per epoch, persistent):

| span | rows | held error | crossing |
|---|---|---|---|
| 146_wuh2 from minute 44.5 | `spp1`, `agu3_r5js` | 93.0, 58.8 cm | 9.5, 14.0 (both rows) |
| 144_wuh2 from minute 59.5 | `agu3_r4c`, `spp0`, `spp1` | 40.9 cm | 43.5, never |
| 144_wuh2 from minute 59.5 | `agu3_r4j`, `agu3_r5j`, `agu3_r5js` | 25.3, 23.7 cm | never |
| 145_wuh2 from minute 57.5 (52.5 in `spp1`) | `agu3_r4c`, `spp0`, `spp1` | 58.1 cm | 24.0, 28.5 (29.5, 34.0 in `spp1`) |
| 146_pohn from minute 122.0 | `agu3_r4c`, `spp0`; `agu3_r4j`, `agu3_r5j` | 24.5, 24.4 cm | 8.5, 13.0; 7.0, 11.5 |
| 146_wuh2 from minute 103.0 | key-off rows | 37.8, 31.5 cm | never |
| 147_wuh2 from minute 61.0 to 72.5 (by row) | every field row | 52.9 cm (18.9 under the jump test) | never |
| 147_pohn from minute 127.5 | every field row | 14.4 to 15.5 cm | never |
| S28000SIM from minute 126.5 | `sppb0` | 21.9 cm | never |

On the bed the 3D rule also takes three spans whose integers are right by truth (card SPP's audit: S28000SIM is the
one wrong first hold): S27000SIM, S40000SIM and S44000SIM, 12.5 to 20.0 cm, none crossing. 144_wuh2 is one of the 14
pairs of reading 1 (partner refloat 30 s before the first difference).

**Reading 4, right spans that cross (false releases of the position form).** Key off, with and without the jump test:
0 of 76 and 0 of 96; bed 0 of 48 (`sppb0`) and 0 of 36 (`sppb1`). Key on: `spp1` 3 of 63 (144_scrz at 30.5 minutes,
held 2.7 cm, twin 12.3 cm against a stated 3.9 cm; 146_utqi at 12.5 minutes, 2.9 against 11.3 cm, stated 4.2 cm, one
of reading 1's 14 pairs; 147_quin at 34.5 minutes, 1.6 against 13.4 cm, stated 3.3 cm), all three persistent;
`agu3_r5js` 1 of 64 (144_scrz, 4.9 against 14.1 cm, stated 3.9 cm). Every false release is a twin 2.7 to 4.1 times its
stated sd off while the hold is right.

**Reading 5, the float's error over its stated sd** (from minute 30; z2 = (z_e² + z_n² + z_u²) / 3, 1 for a calibrated
float): bed median over receivers 1.69 (90th percentile 2.62, largest 4.48; east 2.31, north 1.01, up 1.79); field
median over runs 2.70 (largest 42.1). By site (mean over the run, five days): HARB 0.70, ARHT 0.94, CEDU 1.30, DAV1 1.36,
BADG 1.62, WTZZ 2.65, KOKB 2.86, QUIN 2.88, CHTI 3.17, ASCG 3.23, STPM 3.58, BAKE 5.32, SCRZ 5.72, CIBG 6.03, UTQI 7.50,
WUH2 9.50, POHN 9.54 (90th percentile of the epochs 22.1 at WUH2). The float is over-confident by a factor of about
1.7 on the bed and 2.7 in the field at the median, and by 6 to 10 at the sites with the wrong fixes and the false
releases (WUH2, POHN, UTQI, SCRZ).

**Reading 9 (added after the pre-registration; descriptive): what the innovations say.** From the INNOV lines, per
search-off run from minute 30: the median of `T/m` (`v' S^-1 v` over the number of rows) is 0.16 in the field and 0.54
on the bed; the phase rows' mean w² (each row's w-test statistic, N(0, 1) when calibrated) is 0.47 (field) and 0.38
(bed). The marginal `v_i / sqrt(S_ii)` is no use for this kinematic user: every row carries the position's common-mode
variance of tens of metres. Against reading 5, run by run: rank correlation of z2 with the phase w² 0.63 and with
`T/m` 0.71 in the field, 0.28 and 0.19 on the bed; the ratio z2 / w² is 4.9 at the median (10th to 90th percentile 1.0
to 10.5) in the field and 4.6 (2.7 to 6.6) on the bed. The innovations rank the field sites as the truth does, but
their scale points the other way: they read the float as under-confident where its position is over-confident by 2
to 10. A factor built on them, as section 6d proposed, would shrink the float's covariance and make the statistic
less conservative. Section 6d's proposal is withdrawn by this reading; card UFC2's worker has the same finding on
post-fit residuals.

**What the runs say.** (1) At the stated alpha on the stated covariance, the position form catches 146_wuh2 in 9.5
minutes (14.0 with persistence), 145_wuh2 in 24 to 30 and 146_pohn in 7 to 9, and misses S28000SIM, 144_wuh2 under the
jump test, 147_wuh2 (52.9 cm held, never crossing) and the late WUH2 spans; it releases no right hold with the key off
(172 right spans in the field, 84 on the bed) and 4 right holds with the key on, each where the twin is
2.7 to 4.1 sd off. (2) Both failures have one cause: the float's stated covariance. Where it is right (bed, HARB, ARHT) the form is
quiet; where it is 6 to 10 times optimistic (WUH2, POHN, UTQI, SCRZ) it fires on right holds and the same optimism
made the wrong fixes. (3) The float's own innovations do not measure that optimism (reading 9): the factor of ruling 2
must come from a quantity that sees time-correlated error, not from the innovation whiteness. (4) The ambiguity form
(reading 6) needs the build's columns; the position form here is its conservative stand-in.
