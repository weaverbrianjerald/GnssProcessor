# NLS: a narrow-lane subset at the built-in user, held detached until the full set re-tests it

**STATUS**

- **id:** NLS
- **topic:** user-ar
- **status:** open
- **summary:** Design text, pre-registered 2026-12-05 on item 7 of the managing session's ruling of 11:30 (card
  [RSCBU3](RSCBU3-WIDE-LANE-ADMISSION-BY-ROUNDING-PROBABILITY.md)), after reading (a) of the logging arm. A subset
  of the narrow-lane set may be fixed at the user only under four conditions (a floor of three pairs, a test of
  the pairs it leaves out, a position-domain check, grading by the position scan) and only DETACHED: its integers
  give the reported position but never enter the float filter. It is installed as today's hold only when a full-set
  search on the free float passes with the subset's integers unchanged. No code; an offline step on logged
  covariances comes first, then the bed.
- **dates in the text:** 2026-12-05 (design, edges, steps and bars, before any code or run of the rule).
- **knobs / posture:** none yet. A later build would add one default-off key under
  `estimation.ambiguity_resolution` with its ledger row; the reference posture (`agu3_r11`, `agu3_r11b`) is the base.
  Reads the existing `min_success_rate` (0.999), `ratio_threshold` (5), `hold_release_cyc` (0.25, armed) and the
  round-13 log key `log_search_covariance` (card RSCBU3, commit 808eaa5, not yet built).
- **code:** none.
- **run dirs:** none yet. The logging arm this design reads: `D:\GnssProcessorSupport\runs_gps\_rap_lg*`,
  `runs_orgn\_rap_lgo_*`; readers in `D:\GnssProcessorSupport\gates\user_float_cal\sr_bar\`.
- **source:** the managing session (`local_e7e6ffa0`), ruling of 2026-12-05 11:30, item 7: "your four conditions
  accepted. Add the two edges (standing invariant 7) ... Design text after (i), bed first, the record's three damaged
  starts in the grading. No code."

**Outcome.** Design only. The record's partial fixing (`enable_partial_ar`, 2026-11-21) damaged 3 of 85 starts
because a one- or two-integer fix entered the filter and every gate rested on an over-confident covariance. The rule
here keeps a subset outside the filter: the decoupled states accumulate nothing from it, and the re-coupling edge is
a full-set search on the free float that must agree with the subset's integers. Neither mechanism the ruling names
exists at the user (both are the network's); the design takes the detached hold's form and the entry re-validation's
test. First step: an offline reading on the bed from logged covariances; no build before it.

## 2026-12-05: design text and pre-registration (before any code)

### Why a subset at all, from the logging arm

The logging arm (card RSCBU3, results of 2026-12-05 afternoon) gives three readings that bear on the design.

1. Bed, the search's own candidate at success-rate refusals (61 receivers, reference-free truth): 0 wrong samples
   in each band from P_s 0.99 to 0.999 (35, 37 and 33 samples of receiver and arc set); below 0.99, 61 of 172
   samples wrong. The success rate separates the candidates on the simulator; below 0.99 a candidate is not usable.
2. Oregon, day 316, seven starts: at success-rate refusals with P_s at or above 0.99, one decorrelated direction
   carries the shortfall (its share of the summed failure, median 0.83 to 1.00 by start), in sets of four or five
   pairs. The pair nearest that direction is not young (median about 70 min). The refusal is one weak combination,
   not a weak set.
3. The five losing starts of RSCBU3 (`wlr05`, `wlr12`): before each row's first fix, the full set's candidate is
   right in every graded epoch at four starts, refused by the ratio or the pair test; at 147_wtzz it is wrong in 19
   to 25 epochs, every wrong pair against G25.

So the gap is real and narrow: a set refused for one weak direction, whose other pairs are right. A subset that
leaves out that direction is the natural answer, and it is exactly what the record shows can go wrong.

### The record, and the four conditions (accepted 11:30)

With `enable_partial_ar` alone (2026-11-21, 85 starts) the median time to 5 cm fell from 36.5 to 28.0 min and 3
starts were damaged (WUH2 day 144, POHN and UTQI day 146): each was first fixed on 1 or 2 integers of 21 to 23
candidates, with the true error 5 to 16 times the user's 3D sigma, ratio 18 to 422 and P_s 0.9991 to 1.0. No gate
separated them. The accepted subset was installed into the filter (mode 1 installs `fixed_state` and
`fixed_covariance` at `hold_variance` 1e-7, `RealTimeEngineEstimate.cpp`), so a wrong subset then pulled every
other state.

A subset rule must:

1. never fix fewer than three pairs, and the subset's satellites must cover at least two azimuth quadrants, so the
   subset's own agreement is a test;
2. test the subset against the pairs it leaves out: after conditioning on the subset's integers, every left-out pair
   whose conditioned sigma is at or below 0.15 cycle must sit within the rounding test's boundary b(sigma) at the
   level 1e-3 of an integer (the statistic of RSCBU3); one that does not refuses the subset;
3. carry a position-domain check that does not rest on the stated covariance alone: the subset-fixed position's
   step from the float position within 3 times the float's 3D sigma AND within 3 times the code-only position's 3D
   sigma of the code-only position;
4. be graded on the bed reference-free and on every field start by the position scan against the never-fixing
   user, the record's three damaged starts included (the integer check alone missed UTQI 146).

The subset itself passes the full battery on its own covariance block: P_s at or above 0.999, ratio at or above
5, the per-pair cap.

### The two edges (standing invariant 7)

A held subset changes which information reaches which states: the subset's pairs are constrained, the left-out
pairs are not. Both edges are events.

**What exists at the user, and what does not.** The two mechanisms the ruling names are the network producer's:
entry re-validation is `network.ring_fix.entry_revalidate` (a held link entering the ring fix's tree is re-tested
across a gap before its integer is taken as a known step; `ringFixEntryVerdict`), and the detached hold is
`network.ambiguity_resolution.fixed_cycles.fold` (the search's fixed cycles folded outside the estimate; KEEP_OFF,
its decisions D1 and D2 failed). Neither runs in the user. The user's own release is `hold_release_cyc` (HOLDREL,
armed at 0.25 cycle): a held pair whose float moves from its held wide lane or ionosphere-free value is refloated.
Its weakness for a subset: once a fix is installed at `hold_variance`, the held pair's float is pinned, and the
release sees a wrong subset only through the tension it leaves in other rows. With `search_unheld_only` off (the
posture), every later search includes the held pairs at hold scale, so a joining pair is searched conditioned on the
held integers: the join does not re-test the subset.

**Design: the subset is held detached.** The design takes the detached hold's form and the entry re-validation's
test, built in the user:

- *Decoupling edge.* An accepted subset is NOT installed. Its integers are kept as a detached record (pairs,
  integers, epoch, P_s, ratio); the reported position at that epoch is the subset-fixed position; the float filter
  stays free. The states the subset leaves out therefore accumulate nothing from it: the bound is zero by
  construction, and the exposure is limited to the reported position. Every epoch the record lives, conditions 2
  and 3 are re-run on the free float; a failure drops the record (event `subset_dropped`, cause left_out or
  position, counted). The subset's own pairs must remain the search's candidate on their block at P_s 0.999; a
  change drops the record (cause disagree).
- *Re-coupling edge.* A left-out pair joins only through a full-set search on the free float (the subset plus every
  left-out pair with conditioned sigma at or below 0.15 cycle) that passes the full battery with the subset's
  integers unchanged. Only then is the fix installed exactly as today (`fixed_state`, `hold_variance`), and from then
  on HOLDREL releases it as any hold (event `subset_attached`, counted). A full-set pass with any subset integer
  changed drops the record and installs nothing that epoch (event `subset_join_disagree`, counted): the record's
  failure mode (a subset forcing the newcomers) cannot occur, since the newcomers are searched on a float the subset
  never touched.
- Run-end line: subsets offered, refused by each condition, epochs reported detached, dropped by cause, attached,
  join disagreements. "0 offered" on a run with the key on and refusals in the log means inert wiring.

What this costs, written now: the held share (counted from `n_held` of `closed_loop_trace.csv`) cannot rise
before a full-set pass, by construction; the gain can show only in the reported position (t10, t5, the first
epoch under 5 cm). If the gain is nil in position the rule is not worth a key.

### Steps and bars (pre-registered)

0. **Offline, no new code beyond round 13's covariance key.** On the bed (61 receivers, `agu3_r11b` with
   `log_search_covariance`, `log_search_candidates` and `log_search_spectrum` on, the round-13 engine), at every
   epoch the full set is refused: form the subsets the rule allows (leave out the pairs that load the weakest
   decorrelated direction, then the largest marginal sigma, down to three), apply conditions 1 to 3 and the battery,
   and count subsets offered, wrong reference-free, and the minutes gained to the first offered subset per
   receiver. Bar to go on: 0 wrong offered subsets on the bed. One wrong subset returns the design to text.
   The same offline reading on the 85 field starts (a logging row of `agu3_r11` with the three keys), every offered
   subset against `agu3_r11`'s later fix with the same wide lane, and listed by name at 144_wuh2, 146_pohn and
   146_utqi.
1. **Build** (default off, byte-identical off, one key and its ledger row, the counters above), only after step 0
   passes and on the managing session's word.
2. **Bed online:** 0 wrong detached epochs reference-free; held integers unchanged against `agu3_r11b` (attachment
   only on a full-set pass); the position scan clean.
3. **Field, 85 E26 starts against `agu3_r11`:** the position scan against the never-fixing user lists 0 damaged
   starts (the record's three named one by one); no new wrong-looking hold; held share from minute 60 within 0.5
   point; the median t5 and t10 earlier, and the five losing starts of RSCBU3 read one by one.

Not pursued: delaying the wide-lane test (direction (b) of the earlier report), and any attached subset.
