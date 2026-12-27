# SYM: the in-place symmetrization aliases (exact symmetrization of covariance matrices)

**STATUS**

- **id:** SYM
- **topic:** filter
- **status:** open
- **summary:** Pre-registered 2026-12-05 by the managing session's ruling on the round-13 dump of card UWD2. Seventeen
  sites remove round-off asymmetry from a covariance with `M = 0.5 * (M + M.transpose());`, which assigns to the matrix
  it reads through a transpose with no temporary. Eigen evaluates it in storage order, so each entry's mirror reads
  the already-averaged value: the result keeps one quarter of the input's asymmetry and its symmetric part is shifted
  by one eighth of it. At the single-code user start S1 318_06_mcso this makes the measurement update's covariance
  indefinite from epoch 3 (scaled smallest eigenvalue -8.4e-7, later -1.4e2; variances to zero, NaN sigmas in the
  integer search), where the exact update and any correctly symmetrized double update stay positive. One helper
  (`math::symmetrize`) now owns the operation; key `processing.enable_exact_symmetrize` (default off, byte-identical)
  evaluates the average into a temporary. Built in round 14 (engine m1205r14); the evidence of section 6 read on
  2026-12-05 evening (results at the end): the defect is gone at five bases, both networks are identical, normal user
  starts are equal to round-off and the four single-code starts move (one in its holds). Armed 2026-12-05 in the reference files of both kinds.
- **dates:** 2026-12-05 (finding on engine m1205r13, pre-registration, build; evidence on m1205r14, evening).
- **knobs / posture:** `processing.enable_exact_symmetrize` (default false). Off, every site runs the earlier line
  unchanged. Armed 2026-12-05 on the author's word in the GPS + Galileo reference files and the GPS-only
  lineage; off in the frozen and BeiDou lineages.
- **code:** `include/math/Symmetrize.hpp` (the helper and the process-wide switch), the 17 sites of section 3,
  `src/core/config/GnssConfigLoad.cpp` (the key sets the switch), `tests/test_symmetrize.cpp` (suite Symmetrize);
  branch `fix/symmetrize-alias-2026-12-05` from `int/2026-12-01` at 5d8cd38.
- **run dirs:** the finding: `D:/GnssProcessorSupport/runs_orgn/_rap_r13{dS1,damb999,tw0,tw1,latch}_*`; readers and
  outputs in `D:/GnssProcessorSupport/gates/user_wet_delay/cov_defect/` (`read_dump.py`, `eig_replay.py`,
  `fragility.py`, `alias_test.py`, `scan_alias.py`, `FINDINGS.md` addendum "2026-12-05 afternoon"). Evidence arms:
  section 6.
- **source:** the managing session's rulings of 2026-12-05 afternoon on the round-13 dump (card
  [UWD2](../user-ar/UWD2-OREGON-NETWORK-WET-DELAY.md), the covariance defect of the seeded start S1 318_06_mcso).

**Outcome.** The defect is a mechanism, not a tuning: an assignment that aliases. Behind the default-off key, one helper at
the 17 sites removes it. On round 14's engine, key off against on: at five single-code bases every symptom goes
(asymmetry 0, no indefinite step, no zero or NaN sigma) and the held-epoch errors fall from up to 1,246 m to 2 to
5 cm or no hold; two 6 h networks are identical in products and network traces; no change beyond round-off on normal
starts (94 of 94 Oregon, 61 of 61 bed, 85 of 85 E26); the four single-code starts are repaired. Armed 2026-12-05 in the GPS + Galileo reference files and the GPS-only lineage on
the author's word.

> Results are appended TO THIS FILE, below the text.

---

## 1. The mechanism

The measurement update (`KalmanFilter::update`) ends with the Joseph product
`P_new = (I - K H) P (I - K H)' + K R K'` and the line `P_new = 0.5 * (P_new + P_new.transpose());`. The line is meant
to replace each pair (a, b) = (P(i, j), P(j, i)) by its average. It assigns to `P_new` while the right-hand side reads
`P_new.transpose()`, with no temporary. Eigen evaluates the assignment in storage order (column by column; the
transposed operand has the other storage order, so the loop is scalar) and does not detect this form of aliasing (its
Debug check looks only at the top-level operands of the expression, here the constant 0.5 and the sum). The lower
entry (j, i) is written first as 0.5 (a + b); its mirror (i, j) is then computed from the new value,
0.5 (a + 0.5 (a + b)) = 0.75 a + 0.25 b. The result:

- keeps one quarter of the asymmetry: the pair differs by 0.25 (b - a) in place of 0;
- has its symmetric part shifted by one eighth of the asymmetry: 0.375 a + 0.625 b in place of 0.5 a + 0.5 b.

The shift is a perturbation of the size of the input's round-off asymmetry. On a normal start the Joseph product's
asymmetry is about 1e-10 (the largest over the run, from the audit trace of `_rap_r13tw0`) and the shift is harmless.
At the single-code start (every satellite's band-2 code row out; position sigma 45 to 73 m at epoch 1; gains of order
5e3 against ambiguity variances of 1e6 m^2) the Joseph product's asymmetry is 2.4e-5 at epoch 2 and 6.4e-3 at
epoch 3, partly fed by the asymmetry the line left in the matrix of the epoch before, and the shift exceeds the
matrix's smallest scaled eigenvalue (about 1e-9). The covariance becomes indefinite; later epochs drive variances to
zero and the integer search reads NaN sigmas.

This explains the observations of card UWD2's covariance defect: the defect is confined to that start; a 0.1 % or 1 %
change of a starting value moves it in time (the round-off asymmetry is a different number); dividing a large variance
by 1e4 removes it (smaller gains, smaller round-off); the C2W-latch key (which restores the band-2 code rows) removes
it.

## 2. The evidence (engine m1205r13, 2026-12-05)

Runs `_rap_r13dS1_oiS1_318_06_mcso` and `_rap_r13damb999_ocvamb999_318_06_mcso` with `processing.cov_audit` and the
dump at tow 540030 to 540120; `_rap_r13tw{0,1}_oiR0_318_06_tdls` and `_rap_r13latch_oiS1_318_06_mcso` with the audit.

| reading (S1, epoch 3, n = 49, m = 24) | value |
|---|---|
| scaled smallest eigenvalue of the matrix the update read | +9.11e-10 (LDL pivot in 40 digits 4.0e-9) |
| same, of the engine's matrix after the update | -8.40e-7 |
| 40-digit replay (decimal module), engine's form | +1.34e-9; diagonal within 4.3e-9 of the engine, entries up to 1.1e-6 of sqrt(Pii Pjj) apart |
| plain double replay; 200 double replays with inputs perturbed by a few ulp | +1.34e-9; 1.342e-9 to 1.344e-9, none negative |
| engine's asymmetry max abs(P - P') after the update | 6.1e-6 (epoch 2), 1.587e-3 (epoch 3) |
| in-place emulation of the line on the double Joseph product | asymmetry 1.590e-3, scaled eigenvalue -8.399e-7 |
| proper average of the same product | asymmetry 0, scaled eigenvalue +1.34e-9 |
| cond(S), largest gain entry, largest variance | 2.6e10, 5.4e3, 1e6 |

amb999 repeats it at epoch 3 (emulation -1.352e-6, engine -1.354e-6). Run-end lines: S1 negative scaled eigenvalue at
5796 steps (smallest -1.406e2); the twins and the latch row 0 steps, asymmetry at most 9.7e-11 and 2.9e-11. The
managing session confirmed both readings independently (the audit trace: asymmetric after every update in 360 of 360
epochs of each run; the source: the same 17 sites).

## 3. The sites (at 5d8cd38) and the repair

Every site writes a dynamic `Eigen::MatrixXd`; none writes a block or a fixed-size matrix, so the helper takes
`Eigen::MatrixXd&` only.

| file:line | matrix | role |
|---|---|---|
| src/core/filter/KalmanFilter.cpp:624 | `P_new` | the measurement update's covariance (the defect of section 2) |
| src/core/filter/KalmanFilter.cpp:656 | `Sr_full` | the update's post-fit residual covariance (full-R kernel) |
| src/core/filter/KalmanFilter.cpp:920 | `Sr_full` | the same, second update path |
| src/core/filter/KalmanKernels.cpp:164 | `P` | the predict kernel `F P F' + Q` (spliceAndPropagate) |
| src/core/filter/Smoother.cpp:399 | `P_pred_k1_CC` | the smoother's predicted block before inversion |
| src/core/filter/Smoother.cpp:418 | `P_s_k_CC` | the smoothed block |
| src/core/filter/AmbiguityResolver.cpp:917 | `Qb` | the user's DD ambiguity covariance |
| src/core/filter/AmbiguityResolver.cpp:1323 | `Qb_meters` | the same, in metres |
| src/core/filter/AmbiguityResolver.cpp:2153 | `Q_ff` | the free block conditioned on the held block |
| src/core/filter/AmbiguityResolver.cpp:2969 | `Q_reduced` | the reduced narrow-lane covariance |
| src/core/filter/IlsCore.cpp:307 | `Q_sub` | the integer search's sub-block |
| src/core/realtime/ArObserve.cpp:128 | `c.Q` | the observe search's conditional covariance |
| src/core/realtime/ArObserve.cpp:245 | `prob.Q` | the observe search's covariance build |
| src/core/realtime/InnovationScreen.cpp:61 | `st.T` | the innovation screen's S^-1 |
| src/core/network/ar/ProducerAr.cpp:974 | `Q_cyc` | the network integer search's DD covariance in cycles |
| include/network/ar/ZStore.hpp:444 | `Pz_` | the carried integer store after its tree transform |
| include/network/ar/ZStore.hpp:579 | `Pz_` | the carried integer store after its update |

The repair: `math::symmetrize(M)` in `include/math/Symmetrize.hpp`, called at each of the 17 sites. With the key on it
assigns `(0.5 * (M + M.transpose())).eval()`: the average is evaluated into a temporary and then assigned.
Floating-point addition is commutative, so both mirrors receive the same value 0.5 (a + b): exactly symmetric, each
entry the plain average of its pair. Copying one triangle over the other would also be exactly symmetric, but it keeps
one of the two round-off values instead of their average, and which triangle rounds better depends on the product
that produced the matrix; the average is the least-squares symmetric neighbour and is the form the code base already
uses elsewhere (section 4). With the key off the helper executes the earlier line unchanged, so the output is
byte-identical to the code before the helper.

The switch is process-wide (one `std::atomic<bool>` in the header, `math::setExactSymmetrize` /
`math::exactSymmetrize`), because the sites include a kernel and a value type that hold no configuration
(`KalmanKernels`, `ZStore`). `GnssConfig` sets it when it loads the processing section; tests set and restore it. In a
process that loads several configurations the last one loaded wins (a network run and its built-in user share one
configuration, so this does not arise in the runs of record).

## 4. The sites that were already right

32 statements already evaluate the average into a temporary; the managing session's search found two of them
(`filter/CovarianceReReference.cpp:54`, `network/carry/CouplingExact.cpp:142`, both with a comment naming the
pitfall). The scan of section 5 lists all 32: `KalmanKernels.cpp:185` (the pseudo-observation's Joseph update);
`network/driver/RunTypes.hpp:1750`; `network/qc/Congruence.hpp:309`; `network/carry/ClockClone.cpp:323`;
`network/carry/InvariantCarryDriver.cpp:122, 757`; `network/qc/RhsAttrib.cpp:360`;
`network/solve/Estimator.cpp:984, 1024, 1211, 1256`; `network/solve/NormalEquations.cpp:409, 466, 480, 520, 537, 543,
1585, 1658, 1796, 1838, 1958, 2001, 2067, 2077, 2110, 2329, 2346`; `network/solve/NormalEquationsDetached.cpp:289,
341`; and the two named above. `CouplingExact.cpp:142` spells it `0.5 * (F + F.transpose()).eval()`: the sum is
evaluated into a temporary before the product, which is also correct. The network producer's normal equations,
carries and estimator are therefore not affected; the network side's affected sites are the integer search's
`Q_cyc` and the carried integer store `ZStore`.

## 5. The scan for the other aliasing spellings

`gates/user_wet_delay/cov_defect/scan_alias.py` over `src/` and `include/` at 5d8cd38 (statements joined across lines,
comments stripped; output `scan_alias_base.txt`), and a looser pass that matches an assignment anywhere in a statement
(`scan_alias_loose_base.txt`); both find the same 49 statements.

| spelling | hits | verdict |
|---|---|---|
| a destination on the right-hand side of a `.noalias()` assignment | 0 | none to judge |
| `.transpose()` of the destination outside a product, no temporary | 17 | wrong: the sites of section 3 |
| `.transpose()` of the destination outside a product, with `.eval()` | 32 | right: section 4 |
| `.adjoint()` or `.reverse()` of the destination | 0 | none to judge |
| a triangular or self-adjoint view of a matrix assigned onto the same matrix | 0 | none to judge |

Products (`P = A * P * A'`) are not listed: Eigen evaluates a product into a temporary unless `.noalias()` is written.

## 6. What moves, and the evidence ordered (pre-registered before any run)

With the key on, every output moves at round-off level (every update's covariance loses its residual asymmetry), and
visibly at starts like S1 318_06_mcso. The reference moves only by the author's decision; the key gives the
same-build answer. The managing session will read, on round 14's engine, same build, key off against key on:

a. S1 318_06_mcso without the latch key: asymmetry 0 after every update, scaled smallest eigenvalue positive at every
   writer, no zero variance, no hold on zero sigmas (with `processing.cov_audit`).
b. The 98 seeded Oregon starts of row S1: the covariance scan at 0 of 98 and the seed's five bars again.
c. Neutrality: the bed's 61 starts and the 85 E26 starts on the armed posture, paired; 0 wrong holds on the bed; the
   count of integer decisions that flip.
d. One 6 h field network and one simulator network: held integers equal free of frames, the truth audit, the products'
   difference.

The seed (card UWD2) returns as an arming candidate when (a) and (b) pass.

## 7. Tests

`tests/test_symmetrize.cpp`, suite Symmetrize: on, an asymmetric 6 x 6 input comes out exactly symmetric with each
entry the average of its pair; off, the result equals the earlier line written at a call site of its own, bit for bit,
and is not symmetric; the 2 x 2 case [[1, 1], [3, 1]] gives (1, 0) = 2 and (0, 1) = 1.5 off (a quarter of the
asymmetry stays) and 2 on both sides on; the storage-order model of section 1 holds entry by entry off; a symmetric
input is unchanged either way; the loader sets the switch from the key and clears it when the key is absent.

## 2026-12-05, addendum: the on-path's telemetry (the managing session's order 3)

The helper counts the calls it serves on the exact branch (`math::exactSymmetrizeCalls()`, a relaxed
`std::atomic<std::uint64_t>`; the off branch is not counted). `Application::run` returns every mode's run (real time,
baseline, network with its consumer replay, PPP) through one closing step that writes, when the key is on, the line
`Exact symmetrization (processing.enable_exact_symmetrize): on, N calls on the exact branch` to the main log. Off, the
line is not written (byte-identical logs). "On, 0 calls" is therefore readable from a run; the network sites (`Q_cyc`,
`ZStore`) have no other witness. Unit case `Symmetrize.ExactBranchCountsItsCalls`.

Follow-up, no change now (the managing session's point 4): once the key is armed and then retired, the 32 statements of
section 4 route through the helper too, so that one owner holds the concept; before that, routing them would make
them aliased whenever the key is off.

## 2026-12-05, addendum: a second single-code start, 318_06_cond, and the evidence arms as made

The Oregon user start 318_06_cond is of the same kind as 318_06_mcso. At 06:00 nine GPS satellites (G05 among them) have
no C2L code bias on the stream, and the code-bias gap response leaves their L2 code rows out. By the end of the replay
14 gaps are open and none is closed. Four rows lose the covariance at this start (the covariance scan of card UWD2's
honesty rows and of gps-reference's colour rows):

| row (base) | symptom |
|---|---|
| `_rap_hqQ2_318_06_cond` (troposphere_q on R0) | wet-delay sigma 0 from minute 23 (epoch 47); a NaN in the wide-lane branch's sigma from minute 24; a hold from minute 24 at 0.71 m 3D error; the east sigma 0 at minute 26 with 3 pairs held and 4.35 m error; 690 m at the end (169 zero wet-delay sigmas, 1,354 NaN lines, 163 zero position sigmas); the one wrong hold of the honesty rows |
| `_rap_hqC2_318_06_cond` | the same signature at smaller size (4 zero wet-delay sigmas, 10 NaN lines, 6 zero position sigmas) |
| `_rap_pcPCfo_318_06_cond` (gps-reference's colour row) | a variance that is not positive from minute 81.5 while float, then 205 m (the managing session's reading) |
| `_rap_pcX0o_318_06_cond` (gps-reference's colour row) | zero position sigmas at minutes 6.5 to 11.5 (the managing session's reading) |

Item a of section 6 therefore holds five bases, each off against on with `processing.cov_audit`:
`runs_orgn/_rap_sy{0,1}a_oiS1_318_06_mcso`, `_rap_sy{0,1}a_hq{Q2,C2}_318_06_cond`,
`_rap_sy{0,1}a_pcPCfo_318_06_cond` and `_rap_sy{0,1}a_pcX0o_318_06_cond`. The readings are unchanged.

Item d is on the GPS-only lineage of record, 2026 days (the author's standard since 2026-11-30):
`runs_sym/_rap_sy{0,1}f` from `golden_field_gps_n146_refound` (day 146, 55 stations, 6 h) and `runs_sym/_rap_sy{0,1}s`
from `golden_sim_gps_refound` (6 h, start offset 0.504167 h as written). In each pair the on arm differs from the off
arm by the key alone. The readings add the run-end line of the previous addendum with its call count, the only witness
for the network sites (`Q_cyc`, `ZStore`). An earlier pair made from the GPS plus Galileo goldens of 2024 day 129 never
ran and was removed.

## 2026-12-05 evening, results: the evidence of section 6 on round 14's engine

Engine `gnss_processor_m1205r14.exe` (sha256 6bd0c79be0d55aa30a6bef3bdfda76268ec91f756a2bb7f6cb2fa5eb48e35336), one build,
key off (`sy0`) against key on (`sy1`); every run exit 0. Readers and outputs in
`D:/GnssProcessorSupport/gates/user_wet_delay/cov_defect/`: `read_sym_a.py`, `read_sym_bc.py`, `read_sym_size.py`
(the size of each difference) and `../row_seed/grade_seed_sym.py`, each writing `<name>_out.txt`.

**Item a, five bases, with `processing.cov_audit`** (`read_sym_a_out.txt`). With the key on every symptom is gone at
every base: asymmetry 0 after every update (one 6.9e-18 at the model build per run), no scaled eigenvalue below
-1e-12 at any writer, no zero or NaN wet-delay sigma, no `=nan` line, no zero position sigma, no wrong-looking hold.

| base | key | max asymmetry after the update | smallest scaled eigenvalue | steps below -1e-12 | zero or NaN wet-delay sigma | `=nan` lines | zero position sigma | first hold (min) | last 3D (m) |
|---|---|---|---|---|---|---|---|---|---|
| S1 318_06_mcso | off | 1.587e-3 | -1.41e2 | 5,796 | 99 | 58 | 98 | 120.0 | 0.037 |
| | on | 0 | +3.6e-10 | 0 | 0 | 0 | 0 | 179.5 | 0.036 |
| hqQ2 318_06_cond | off | 1.065e-3 | -41.6 | 2,242 | 169 | 1,354 | 163 | 24.0 | 690.554 |
| | on | 0 | positive | 0 | 0 | 0 | 0 | 167.5 | 0.055 |
| hqC2 318_06_cond | off | 2.245e-3 | -39.5 | 483 | 4 | 10 | 6 | 9.5 | 0.026 |
| | on | 0 | positive | 0 | 0 | 0 | 0 | never | 0.026 |
| pcPCfo 318_06_cond | off | 2.648e-3 | -96.0 | 8,491 | 176 | 792 | 197 | 101.5 | 205.362 |
| | on | 0 | positive | 0 | 0 | 0 | 0 | 167.0 | 0.021 |
| pcX0o 318_06_cond | off | 2.100e-3 | -88.7 | 427 | 4 | 41 | 11 | 7.0 | 0.028 |
| | on | 0 | positive | 0 | 0 | 0 | 0 | never | 0.028 |

The largest held-epoch 3D errors of the off runs were 0.28 m (S1), 1.9 m (hqC2), 2.2 m (pcX0o), 205 m (pcPCfo) and
1,246 m (hqQ2); with the key on, the single-code starts hold late at 2 to 5 cm (S1 0.036 m, hqQ2 0.055 m, pcPCfo
0.023 m largest held-epoch error) or not at all (hqC2, pcX0o). The run-end line counts 361 to 390 calls on the exact
branch. The three variances that stay zero at every update are structural, not the defect: the single-difference
pivot's ionosphere and its two ambiguities.

**Item d, two 6 h networks** (`golden_field_gps_n146_refound`, 2026 day 146, 55 stations; `golden_sim_gps_refound`
from 00:31:00; `runs_sym/_rap_sy{0,1}{f,s}`). Both networks are identical with the key on: the wire, the ring fix's
trace, the event log, the epoch status and every other network estimation trace are byte-identical (71 and 69 files
compared). Pair held share by hour, refusals and releases by hour and held integers free of frames (0 different in
every hour; 4,644 to 39,784 common held link-epochs an hour on the field, 6,278 to 44,639 on the simulator) are equal.
The simulator's truth audit is the same in both runs: 216,000 held link-epochs right, 0 wrong, 0 wrong decisions. The
run-end line counts 1,330 (field) and 1,300 (simulator) calls on the exact branch, the witness that the network sites
(`Q_cyc`, `ZStore`) ran on it. The 11 files that differ hold configuration and log text, timing columns (two runs
shared the machine), the gross-row test at its last printed digit (0.1 mm) and the built-in user's traces: the AR
ratio (relative change at most 1.4e-5 field, 3.1e-3 simulator), the up coordinate by 0.1 mm at 1 and 7 epochs, the
satellite trace by at most 1.2e-5 m. The built-in user's 3D median by hour is unchanged to 0.1 mm (field 1.138 0.273
0.024 0.012 0.012 0.013 m; simulator 0.990 0.183 0.161 0.021 0.024 0.024 m).

**Item b, the 98 seeded Oregon starts of row S1** (`read_sym_bc_out.txt`, `read_sym_size_out.txt`,
`row_seed/grade_seed_sym_{sy1,sy0,sy1_vs_sy0}_out.txt`). The covariance scan falls from 1 start (318_06_mcso) to 0.
Hold decisions differ only at 318_06_mcso (15 epochs, from minute 120, where the off run holds on the defect). No
start adds a wrong-looking hold (0 off, 0 on). 94 of 98 pairs are equal to round-off: the built-in user's trace differs
only in the AR ratio columns and by at most one printed digit (1e-4) elsewhere. Of the other four, one is 318_06_mcso.
Three (316_06_cond, 316_06_mcso, 318_06_cond) depart from minute 1, during the code-only ignition, and only while
float before any hold. Their largest 3D changes are 3.4 cm (minute 6), 8.6 cm (minute 2) and 19 cm (minute 23). By the
end they agree within 2.4 mm (318_06_cond 2.32 against 2.56 cm), with the same smallest up sigma. Paired medians, on
minus off: minutes to 10 cm +0.00, first hold +0.00, hold share from minute 60 +0.00, settled +0.00 cm (largest
+0.33 cm, 318_06_cond). The seed's five bars with the key on, against R0: bars 1 to 4 pass as they do with the key off
(sign test 49 faster, 13 slower, median 53.8 to 42.8 minutes; settled per user -0.20 to +0.02 cm; 0 added wrong holds;
first use 70 of 70). Bar 5 (outside users byte-identical to R0) holds 28 of 28 with the key off and 0 of 28 with it
on, where those users differ at round-off only. The key-off run reproduces the recorded S1 grade exactly, so round 14
off is unchanged against the engine of row S1. Key on against key off: pooled hold share 78.3 to 78.2 %, median first
hold equal; at the four C2L-latch starts the first hold moves 154.8 to 161.2 minutes and the hold share 14.7 to
13.2 %, the defect start included. Calls on the exact branch: 364 to 721 a start.

**Item c, neutrality on the armed posture.** The bed's 61 starts (`agu3_r13b`): 61 of 61 pairs equal to round-off,
largest 3D change 0.1 mm, sigmas, holds and the wrong count unchanged (0 off, 0 on), covariance scan 0 and 0, 1,397 to
1,418 calls. The 85 E26 starts (`agu3_r13`): 84 of 85 equal to round-off (the built-in user's trace byte-identical at
4); the 85th (147_utqi) moves 0.3 mm in 3D, 0.1 mm in sigma and one AR gate cell. Holds unchanged, wrong-looking holds
1 off and 1 on (the same start), settled at most -0.01 cm, covariance scan 0 and 0, 677 to 731 calls.

**Pairs identical, by item.** d: 2 of 2 networks identical in products and network traces (no pair identical in every
file: the built-in user's traces carry round-off). b: 94 of 98 equal to round-off, 1 the defect start, 3 moved only in
the first minutes' float. c: bed 61 of 61, E26 84 of 85 (the 85th at 0.3 mm). No pair is byte-identical in every
trace: with the key on every update's covariance loses its residual asymmetry, as section 6 states.

**Reading.** The claim "no change on normal starts beyond numerical noise" holds, with one qualifier: during the
code-only ignition of an Oregon start the float is ill-conditioned enough that a round-off change grows to centimetres
for the first minutes (3 of 97 normal starts), and it decays before the first hold. Items a and b pass as section 6
set them. The key stays off and unarmed; arming it, and the seed's return as an arming candidate, are the author's
decision.

## 2026-12-05 evening, addendum: correction to the reading of item b (the managing session's review)

The managing session accepted items b, c and d and recounted them on the same runs with the same result. One reading of
the previous section is corrected. The three Oregon starts it calls normal (316_06_cond, 316_06_mcso, 318_06_cond) are,
with the defect start 318_06_mcso, exactly the four single-code starts of the bed: hour 06 at MCSO and COND on both
days. Their C2L code-bias gaps open at 06:00 (19 to 21 gap lines in each start's log, against 3 at 316_09_cond), and
row S1 carries no latch key. They are the defect's own domain, where the asymmetry is large from the first minute;
their movement is not round-off growing on normal starts, and the qualifier of the previous section's reading is
withdrawn.

The claim of section 6 holds without a qualifier: 94 of 94 normal Oregon starts, 61 of 61 bed starts and 85 of 85
E26 starts are equal to round-off (one E26 start, 147_utqi, at 0.3 mm). All four single-code starts move, one of them
(318_06_mcso) in its holds. The largest held-epoch 3D errors of the off runs of item a were 0.28 m (S1), 1.9 m
(hqC2), 2.2 m (pcX0o), 205 m (pcPCfo) and 1,246 m (hqQ2); with the key on, the single-code starts hold late at 2 to
5 cm or not at all.

## Armed, 2026-12-05

To the managing session's question "Arm the exact symmetrization fix in the reference files?" the author answered "Yes,
arm it" (2026-12-05, about 17:30). `processing.enable_exact_symmetrize` is true in the GPS + Galileo reference files
(`golden_field_refound`, `golden_sim_refound`) and through them the GPS-only lineage (`golden_field_gps_refound`,
`golden_field_gps_n143..n147_refound`, `golden_sim_gps_refound`); the frozen lineages `golden_{field,sim}_rf0hv18` and
the BeiDou lineage `golden_field_bds_refound` keep it off (a documented manifest exception each), and the loader default
stays false (ledger verdict RECOMMEND_ON). To do: on the GPS + Galileo reference files the check is 1 h, and the
network's own sites did not reach the exact branch in that hour (the 6 h witness of those sites is GPS-only); the
reference baselines `_arm_h` predate the key; after a period the key is retired, the 32 statements that are already
right route through the helper, and this card closes.
