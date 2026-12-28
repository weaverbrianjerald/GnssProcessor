#pragma once
/**
 * @file RunTraces.hpp
 * @brief @internal Trace-stream ownership for Application::runNetwork: the
 *        network run loop's CSV streams, their paths and re-open headers, the
 *        startup open logic, the station-roster writer, and the B8 FlagRate
 *        counter POD.
 *
 * The stream members and the startup open logic were moved unchanged out of
 * ApplicationNetwork.cpp (decomposition INC-3; see docs/record/network_decomposition_plan.md).
 * The writers that read per-epoch or run state (health heartbeat, epoch-status and
 * event rows, the L15 run manifest, the run-end flag-rate and run-summary CSVs)
 * followed in INC-4 and receive that state as NetworkRunContext parts
 * (NetworkKnobs, NetworkServiceCounters) or as explicit values.  The rotation
 * primitive is in logging/CsvRotator.hpp; the epoch loop calls rotateServiceCsvs().
 *
 * P1 rotation policy: the three service CSVs that grow without bound rotate by size
 * when network.trace_rotate_mb > 0.  They are the always-on network_trace.csv and
 * network_solution.csv and the RTB-6 health heartbeat (network_service_health.csv).
 * Their header lines are the named constants below, so a rotation reopen writes the same header as the
 * startup open and every rolled generation parses on its own.  The pyviz viewers
 * read only the live file name and do not discover the rolled generations
 * (file.csv.1 … file.csv.N, N = network.trace_rotate_keep); reading those means
 * concatenating the chain or pointing a viewer at one generation (see
 * docs/rt_service_operations.md).
 */

#include "network/diag/LiveRecord.hpp"   // NetworkLiveRecord, the live monitor's record
#include "config/NetworkConfigTypes.hpp"

#include <chrono>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace spdlog { class logger; }

namespace GnssProcessor {

    class GnssConfig;
    struct NetworkConfig;
    struct GlobalVtecShConfig;
    struct StationConfig;
    class SphericalHarmonicIonosphere;
    struct NetStation;
    struct GnssTime;
    struct EpochStatusRow;          // network/driver/RunTypes.hpp (INC-4 hoist)
    struct NetworkKnobs;            // network/state/RunContext.hpp (INC-4)
    struct NetworkServiceCounters;  // network/state/RunContext.hpp (INC-4)
    struct ConsumerSatRow;          // realtime/ConsumerSatTrace.hpp
    struct ArObserveEpoch;          // realtime/ArObserve.hpp
    struct ArEpochErrors;           // realtime/ArObserve.hpp
    class  NetworkCarryVceApply;    // network/carry/CarryVceApply.hpp (M2 v2)

    /// Flag-rate tally for one QC tier (B8): {opportunities, flags}.  Summarized at the
    /// end of the run as the realized rate against the two-sided Gaussian
    /// α = P(|Z| > k) = erfc(k/√2) implied by the tier's configured k (a tier with an
    /// absolute bound reports no α).  Measurement only; never fed back into a decision.
    struct FlagRate {
        long opp = 0,    ///< opportunities: the tier's decisions taken (the rate's denominator)
             flag = 0;   ///< flags: the decisions that fired (the rate's numerator)
    };

    /// network_trace.csv header (re-written verbatim on every P1 rotation reopen).
    inline constexpr const char* kTraceHeader =
        "week,tow,n_present,n_clock_sats,n_phase_bias,declared_dim,"
        "gate_ok,solved,rms_clock_m,max_clock_m,n_pivot_pins\n";
    /// network_solution.csv header (re-written verbatim on every P1 rotation reopen).
    inline constexpr const char* kSolnHeader = "week,tow,sat,kind,signal,value_m,disc_counter\n";
    /// network_service_health.csv header (re-written verbatim on every P1 rotation reopen).
    inline constexpr const char* kHealthHeader =
        "week,tow,n_emitted,n_skipped,n_gate_withheld,n_sigma0_withheld,"
        "n_runaway_epochs,sigma0_ewma,n_present,n_clock_sats,"
        "ms_per_epoch_window,last_emit_age_s,pivot,cold_start_grade_s\n";
    /// network_carry_vce.csv header (M2/LS-VCE hourly rows).
    inline constexpr const char* kCarryVceHeader =
        "week,tow,hour,family,const,n_rows,n_eff,robust_floor_m2,mean_floor_m2,"
        "mean_floor_std,rate_m2ps,rate_std,cond,rate_frozen,cfg_floor_m2,"
        "robust_ratio,mean_ratio,floor_clamp,rate_clamp\n";
    /// network_carry_vce_apply.csv header (docs/record/SPEC_carry_vce_apply.md, M2 v2).
    /// One row per (carry family x constellation) per emitted epoch: the per-epoch
    /// trajectory of the LASER 5-95 variance factor rather than an hourly digest.
    /// Acceptance is graded on this file.
    ///
    /// `sigma_hat_post` = target/alpha2 is LASER's sigma-hat-i-squared, formed on the
    /// factor after this epoch's step, the one the next epoch's folds use.  It is the
    /// convergence readout LASER 5-95 prescribes and goes to 1 when the factor has
    /// reached its target.  `target` = robust_var_r/hand_fold_var_r (two of the last four
    /// columns) is the value alpha2 tracks.  It depends on alpha2 only through the
    /// redundancy, which the monitor reads at the weights used; see CarryVceApply.hpp,
    /// "Why the loop is stable".
    ///
    /// `frozen` holds the freeze reason (warmup, epoch_dirty or no_target; empty when
    /// not frozen) rather than a bare flag, because the reasons differ: groups that
    /// stay in `warmup` for the whole run mean the arm was inert however clean the log
    /// reads (standing invariant #4).  `at_ceiling` and `at_unit` are the two clamps;
    /// their entry and release edges also appear in network_events.csv under tier
    /// VCE_APPLY, with identities.
    inline constexpr const char* kCarryVceApplyHeader =
        "week,tow,family,const,n_eff,robust_floor_m2,hand_fold_var_m2,target,"
        "alpha2,sigma_hat_post,frozen,at_ceiling,at_unit,"
        "n_steps,n_frozen,n_slew_up,n_slew_down,n_ceiling_ep,n_unit_ep,alpha2_max,"
        "robust_var_r_m2,hand_fold_var_r_m2,rbar,n_eff_r\n";
    /// network_prior_residual.csv header (docs/record/SPEC_prior_residual_census.md INC-1).
    /// One row per (family x label) per censused epoch that saw at least one row.
    ///
    /// `n_gt_*` count the rows whose |t| exceeds each rung of the fixed ladder
    /// {1,2,3,4,6,8,12,20,50,100,200}; the counts are cumulative across rungs (a row
    /// counts in every rung it exceeds).  The ladder never moves, so a family stays
    /// comparable with another family, with D5's own numbers and with itself in a
    /// later run.  `geo_t2` is the chi2-corrected geometric mean of t^2; 1.0 means the
    /// empirical scale calibration has converged.  It can sit at 1.0 while `n_gt_4` is
    /// heavily over-occupied, because a scale calibration cannot flatten a
    /// non-Gaussian tail (the D5 result).  `sigma0_warm` = 0 means the family is below
    /// its warm-up row count and every `t` in the row is the raw formal `s`, so that
    /// ladder is not calibrated.  `n_raw_formal` counts those rows individually.  The
    /// `c_*` columns are the INC-3 contingency table (a/b/c = above the report
    /// threshold, d/e/f = at or below it) and are all zero unless corroboration is
    /// armed; `c_hi_flat` is the b-cell, the table's headline number.
    ///
    /// `corrob_domain` is the mean corroboration-domain size and detects roster
    /// dependence: 1.0 on `pl`, about 12 on the receiver-level families, about
    /// n_stations on `pb`/`cb`.  `corrob_or_step` is what v1's saturating OR would have
    /// called Stepped; `corrob_step` is what the consensus rule used
    /// (@ref GnssProcessor::priorResidualConsensus "priorResidualConsensus"); the gap between the two is how far the rule
    /// moved the table.  The consensus can only move rows Stepped → Flat, i.e. only
    /// raise the b-cell, so a b-cell is auditable only together with these three
    /// columns.  `corrob_max_frac` is the sensitivity column: the highest stepped
    /// fraction any domain reached, against the rule's strict-majority bar of 0.5.
    /// When the maximum never approaches 0.5, the bar was out of range of the data and
    /// the consensus count carries no information.
    ///
    /// Rows whose posterior variance exceeds their prior (`post_var > fold_var`, i.e.
    /// r < 0 before the numerical floor: the documented coupling-carry case, where the
    /// harvested posterior is a conditional variance) form a separate rneg class and
    /// are excluded from every column above.  Their |t| is not a standardized
    /// residual: `r` hits the redundancy floor and |t| inflates by √((p+v)/(εp)),
    /// which would put an artifact at the top of every ladder.  The σ̂₀_global rider
    /// drops them as well (RNEG_DROP).
    ///
    /// The rneg class is reported in the `rneg_*` columns appended at the end of the
    /// row, so existing readers keep parsing by position.  `n_r_negative` above is
    /// therefore 0 by construction on a CLEAN/RESPONDED/FRAME row and is kept only for
    /// that compatibility.  Read the rneg class on `rneg_max_abs_e_m` (metres, the only
    /// meaningful quantity for it); its identity columns follow the |ê| winner, not the
    /// |t| winner.  A (family, label) whose only rows this epoch were rneg still gets a
    /// row.
    inline constexpr const char* kPriorResidualHeader =
        "week,tow,family,label,n_rows,n_folded,n_raw_formal,n_r_clamped,n_r_negative,"
        "n_no_sigma0,"
        "sigma0,sigma0_warm,sigma0_neff,geo_t2,"
        "n_gt_1,n_gt_2,n_gt_3,n_gt_4,n_gt_6,n_gt_8,n_gt_12,n_gt_20,n_gt_50,"
        "n_gt_100,n_gt_200,"
        "max_abs_t,max_station,max_sat,max_signal,max_mech,max_e_m,max_disp_m2,"
        "max_fold_var_m2,max_post_var_m2,max_gap_s,"
        "c_hi_noev,c_hi_flat,c_hi_step,c_lo_noev,c_lo_flat,c_lo_step,"
        "corrob_domain,corrob_or_step,corrob_step,corrob_max_frac,"
        "rneg_n_rows,rneg_n_raw_formal,rneg_n_no_sigma0,rneg_max_abs_e_m,"
        "rneg_station,rneg_sat,rneg_signal,rneg_mech,rneg_max_abs_t,"
        "rneg_fold_var_m2,rneg_post_var_m2,rneg_gap_s\n";
    /// network_producer_ar.csv header (docs/record/network_ambiguity_resolution_design.md,
    /// §4.1 of the 2026-09-10 note: a fix count is not a grade).
    ///
    /// One row per DD in the Phase-2 basis per searched epoch, so the search can be
    /// joined to truth offline (scripts/simnet_producer_ar_grade.py:
    /// DD_true = [N(sta_r,sat_j) − N(sta_r,ref_sat)] − [N(ref_sta,sat_j) − N(ref_sta,ref_sat)]).
    /// The epoch log line carries only counts, so the per-DD identity columns are what
    /// make the join possible.
    ///
    /// `float_cyc` is the DD float in cycles (dd_m/λ) and `sigma_cyc` = √Q_aa from the
    /// covariance the search consumed (-1 when that diagonal is not positive).  That
    /// covariance is carry-blind unless `network.carry_aware_covariance` is armed
    /// (docs/record/SPEC_carry_aware_covariance.md §4), one of the two confounds the design
    /// note asks a grader to record.
    ///
    /// `in_subset` = 1 when the DD entered the `ils_max_dim` lowest-σ search subset (uncapped:
    /// every DD the suspect mask leaves in); `kept` = 1 when the ILS returned it.  `fixed_int`
    /// is its integer when `kept` = 1 and 0 otherwise, so read it through `kept`.
    /// `fix.kept` indexes the capped, σ-permuted search vector, not the basis; the
    /// mapping back is @ref GnssProcessor::netar::mapFixToBasis "netar::mapFixToBasis", unit-tested in
    /// tests/network/test_producer_ar_trace.cpp because an error there would mislabel which
    /// satellite was fixed without any other symptom.
    ///
    /// `ratio` / `p_succ` / `n_dd` / `n_search` / `n_fixed` are epoch scalars repeated
    /// on every row of that epoch (a long-format join key, not per-DD values).
    /// `ratio` and `p_succ` belong to the accepted fix when `n_fixed` > 0 and to the
    /// full-set attempt when it is 0 (IlsResult zeroes the accepted fields on a
    /// rejection, and those zeros carry no information).  `n_fixed` is the
    /// discriminator: split on it before pooling either column.
    ///
    /// By default the DD basis is a star against one reference satellite and one reference
    /// station per (constellation, signal), both elected every epoch (the satellite tracked at
    /// the most stations; the station that tracks it and the most satellites).  Every row then
    /// inherits that pair's own error, so a grade built on this file reports the reference's
    /// share or differences it away (SPEC_amb_iono_split_overcount §6.12).  Under tree_basis or
    /// cycle_basis the reference satellite and station can change from row to row.  Either way
    /// `ref_sat` / `ref_sta` name them in every row.
    inline constexpr const char* kProducerArHeader =
        "week,tow,cons,signal,sat_j,ref_sat,sta_r,ref_sta,lambda_m,float_cyc,"
        "sigma_cyc,in_subset,fixed_int,kept,ratio,p_succ,n_dd,n_search,n_fixed\n";
    /// The same header with network.ambiguity_resolution.decorrelated_partial armed:
    /// four pair columns, equal on the two rows of an L1/L2 pair and empty on a DD
    /// without a partner in the search.  wl_float_sigma_cyc is the pair's wide-lane formal
    /// sigma before the fix; wl_cond_cyc / wl_cond_sigma_cyc its wide lane conditioned on
    /// the fixed decorrelated components; nl_cond_sigma_cyc the conditioned narrow lane
    /// (ionosphere-free part, (f1 a1 - f2 a2) / (f1 - f2) narrow-lane cycles).
    inline constexpr const char* kProducerArHeaderDecorrelated =
        "week,tow,cons,signal,sat_j,ref_sat,sta_r,ref_sta,lambda_m,float_cyc,"
        "sigma_cyc,in_subset,fixed_int,kept,ratio,p_succ,n_dd,n_search,n_fixed,"
        "wl_float_sigma_cyc,wl_cond_cyc,wl_cond_sigma_cyc,nl_cond_sigma_cyc\n";
    /// The two columns appended to either header above (before its newline) when
    /// network.ambiguity_resolution.suspect_epochs is armed (
    /// network/ar/ArSuspect.hpp).  suspect_bits is the OR of the DD's four corners'
    /// ArSuspectCause bits (1 free, 2 relevel, 4 drop, 8 raim, 16 mw_unknown, 32 gf_jump):
    /// non-zero means the mask kept the DD out of the search, which tells a masked DD from
    /// one the ils_max_dim cap left out.  reentry is 1 on a searched DD one of whose corners
    /// the mask released at this search (the DD's first search after the release).
    inline constexpr const char* kProducerArSuspectColumns = ",suspect_bits,reentry";
    /// The four columns appended after those (before the header's newline) when
    /// network.ambiguity_resolution.cycle_basis is armed (step AGT-5,
    /// network/ar/ArCycleBasis.hpp).  cycle_kind is how the DD closes its chord: partner
    /// (against the station's link parent and link reference) or borrowed (against an earlier
    /// station sharing the most satellites); a chord no DD closes is a fundamental fallback,
    /// counted at the run end and never a row.  band_only is 1 when the chord exists in this
    /// band only.  basis_age_ep is the epochs since this DD identity (signal, sta_r, ref_sta,
    /// sat_j, ref_sat) entered the basis without a break (0 on its first epoch).  map_state is
    /// the DD's cycle against the last search's basis: same (that very cycle), mapped (an
    /// integer combination of its cycles), fresh_life (through an arc whose integer may have
    /// changed: freed this epoch or a new life stamp) or fresh_new (outside its span: a new arc,
    /// or no stored basis).
    inline constexpr const char* kProducerArCycleBasisColumns = ",cycle_kind,band_only,basis_age_ep,map_state";
    /// network_ar_lattice.csv header (network/ar/ArLattice.hpp;
    /// network.ambiguity_resolution.trace_lattice).  One row per
    /// ledger step (an epoch the search built the cycle basis), after the seam gap, the evidence
    /// releases, the contradictions, the fold's re-validation, the admission and the fold's own
    /// releases, in that order.
    ///
    /// rows / arcs: the lattice dimension and the distinct band-arcs its rows hold, after the
    /// epoch.  fixes: the DDs the search determined (the trace's kept rows); added + confirmed
    /// + contradicted + not_primitive + waiting = fixes (waiting: not yet persist_ep epochs at
    /// one integer).  released: the releases (rel_vanished, the search did not read the arc;
    /// rel_first_seen, the last search did not; rel_freed, this epoch's free-epoch latch;
    /// rel_stamp, a change of the arc's life stamp that is not the echo of a life the last
    /// search began; rel_replay, the landed within-epoch replay's culprits; rel_gross, the
    /// gross-LOS Decide; rel_contradiction, a fix that contradicted the lattice; rel_revalidation,
    /// a unit that failed its float test; rel_acceptance, a unit dropped by held-solve block
    /// acceptance; rel_degenerate, a unit in a block the kernel refused; rel_seam_gap, a skipped
    /// epoch; their sum is released).  released_touching: those that found rows.  dims_lost: the
    /// rows dropped (an arc release costs one when a row holds the arc at +-1, every row
    /// through it otherwise, counted by no_unit; a cycle release the sum over its arcs, a seam gap all).  max_len /
    /// mean_len: the longest and the mean row (arcs) after the epoch.  units / units_failed:
    /// the L1/L2 units the lattice implied and those that failed their float test (the fold,
    /// source lattice).  The evidence is valid only while no hold pulls the floats the search
    /// fixes (the estimator stays float).
    inline constexpr const char* kArLatticeHeader =
        "week,tow,rows,arcs,fixes,added,confirmed,contradicted,not_primitive,released,"
        "released_touching,dims_lost,no_unit,rel_vanished,rel_first_seen,rel_freed,rel_stamp,"
        "max_len,mean_len,waiting,rel_replay,rel_gross,rel_contradiction,rel_revalidation,"
        "rel_acceptance,rel_degenerate,rel_seam_gap,units,units_failed\n";
    /// network_ar_lattice_events.csv header.  One row
    /// per release, in application order, then one per offer that is neither a confirmation nor
    /// waiting (event `added`, `contradicted` or `not_primitive`); a kept DD of
    /// network_producer_ar.csv at the same epoch with no row here was confirmed or waiting.  An
    /// offer row names the DD (sat_j, ref_sat, sta_r, ref_sta) and its offered integer
    /// (`value`); `implied` is the lattice's integer on a contradiction and `len` the new row's
    /// length on an addition.  An arc release (event `release`) names the arc (sat_j, sta_r,
    /// signal; the reference columns empty), its `cause`, the rows that held it and the rows
    /// dropped, the changed life-stamp fields (`change_bits`, the ArcLifeField bits: 1
    /// adm_generation, 2 adm_run_start, 4 has_carry, 8 birth_ep, 16 dropped_ep, 32 relevel_s,
    /// 64 flag_ep) and the free-epoch latch's cause bits (`free_cause`: 1 MW, 2 LLI, 4 IF-TD,
    /// 8 a test event's free, 32 wind-up, 64 gap re-entry, 128 GF jump, 256 earthquake).  A cycle
    /// release (event `release_cycle`) names the DD whose arcs were released, its cause
    /// (contradiction with `value` and `implied`, revalidation, acceptance, degenerate), the rows
    /// that held any of its arcs and the rows dropped; a seam gap (event `release_all`) the rows
    /// dropped.  Graded against truth by scripts/simnet_ar_lattice_grade.py and
    /// scripts/simnet_fixed_cycle_grade.py.
    inline constexpr const char* kArLatticeEventsHeader =
        "week,tow,event,cons,signal,sat_j,ref_sat,sta_r,ref_sta,value,implied,len,cause,"
        "rows_touched,rows_dropped,change_bits,free_cause\n";
    /// network_fixed_cycles.csv header (network/ar/FixedCycles.hpp;
    /// network.ambiguity_resolution.fixed_cycles.trace).  One row per unit-epoch: a DD identity
    /// (cons, sat_j, ref_sat, sta_r, ref_sta) the search determined in both bands or, under source lattice,
    /// the ledger implies in both (sig1 the shorter wavelength), with its integers n1 / n2, its floats y1_cyc /
    /// y2_cyc, their sigmas sd1_cyc / sd2_cyc and correlation rho from the search's readback, the unit
    /// statistic t_unit = v' Sigma^-1 v (v = y - n, chi-square with 2 dof under right
    /// integers), and its fate: the block it was placed in at the deciding pass (-1 when never
    /// placed), that block's rows block_k, its own statistic block_chi2, the statistic's mean
    /// under right integers block_chi2_expect and its bar chi2_K(1 - gate_alpha) block_bar, the
    /// deciding pass, and the action (folded, unit_refused, unplaced, dropped, left_float,
    /// degenerate, float_mismatch, non_finite, kernel_error, shift_refused; under source lattice
    /// also released and lapsed).  Graded against truth by scripts/simnet_fixed_cycle_grade.py.
    inline constexpr const char* kFixedCyclesHeader =
        "week,tow,cons,sig1,sig2,sat_j,ref_sat,sta_r,ref_sta,n1,n2,y1_cyc,y2_cyc,sd1_cyc,sd2_cyc,"
        "rho,t_unit,block,block_k,block_chi2,block_chi2_expect,block_bar,pass,action\n";
    /// network_fixed_cycle_shift.csv header.  One row per emitted quantity of every
    /// epoch with an accepted held solve: kind clock (signal empty), code_bias, phase_bias or
    /// phase_visible (the phase bias minus the clock, the phase side a consumer applies), its
    /// value from the float shared estimate (float_m), from the held one (held_m) and their
    /// difference delta_m = held_m - float_m, in metres, before any re-base, hold or wire step of the emission.
    inline constexpr const char* kFixedCycleShiftHeader =
        "week,tow,sat,kind,signal,float_m,held_m,delta_m\n";
    /// network_fixed_cycle_events.csv header (source lattice; written under
    /// fixed_cycles.trace).  One row per edge of a folded unit: `onset` (the unit folded at this
    /// epoch and not at the step before, or folded again with other integers), `offset` (its run ended;
    /// `cause`: seam_gap when an epoch was skipped, else integers_changed when it folded with others, else a
    /// unit action such as unit_refused, released, lapsed, dropped or left_float, else the release cause that
    /// took one of its arcs, else not_implied or out_of_basis), and `late_t3t4` (an arc of a unit folded at
    /// the step before whose life stamp now carries RAIM's post-fit flag: T3 / T4 acted after the emission
    /// of that step; the gross-LOS Act sets no flag; the arc in `detail`).  The unit is
    /// its DD identity (cons, sig1 / sig2, sat_j, ref_sat, sta_r, ref_sta) with its integers
    /// n1 / n2; run_ep is the length of the folded run that ended (offset) or 0.
    inline constexpr const char* kFixedCycleEventsHeader =
        "week,tow,event,cons,sig1,sig2,sat_j,ref_sat,sta_r,ref_sta,n1,n2,run_ep,cause,detail\n";
    /// network_block_baarda.csv header (docs/record/SPEC_redundancy_census.md BB-INC-1..3).
    /// One row per (constellation family x label) per epoch that swept a block.
    ///
    /// The unit of `t_B` is a variance ratio, not a sigma.  T_B carries the 1/b, so
    /// E[t_B] = 1 under H0 for every block size, and the `n_gt_*` rungs mean "this
    /// block carries k times the variance the model allows".  The rungs are the same
    /// as network_prior_residual.csv's so one reader handles both files, but that
    /// file's |t| is in sigma units, so the two occupancy columns measure different
    /// quantities and are not comparable.
    ///
    /// `n_uncheckable` counts blocks whose residual cofactor was singular or non-finite (under
    /// network.block_baarda_estimable: non-finite, or with no direction above its floor): counted, their identity
    /// not kept, never inverted through (a pseudo-inverted T_B has an unknown effective dof).  `n_block_only` (INC-3)
    /// counts blocks that cleared the threshold while each of their rows sat below it,
    /// the population no row-level tier can see.  The `c_*` columns are the INC-2
    /// contingency table (hi = above the report threshold, lo = at or below), all zero
    /// unless corroboration is armed; `c_hi_flat` is the b-cell.  `geo_cal` is the
    /// calibration indicator (1.0 = the family's sigma0 has converged), not the
    /// geometric mean of t_B: under H0 that mean is 2exp(psi(b/2))/b, which is
    /// 0.281/0.763/0.878 at b = 1/4/8 and would drift with the constellation's band
    /// plan.
    inline constexpr const char* kBlockBaardaHeader =
        "week,tow,family,label,n_blocks,n_rows,n_uncheckable,n_raw_formal,"
        "n_reported,n_block_only,"
        "sigma0,sigma0_warm,sigma0_neff,geo_cal,"
        "n_gt_1,n_gt_2,n_gt_3,n_gt_4,n_gt_6,n_gt_8,n_gt_12,n_gt_20,n_gt_50,"
        "n_gt_100,n_gt_200,"
        "max_t,max_T,max_row_t,max_b,max_station,max_sat,max_block_only,"
        "c_hi_noev,c_hi_flat,c_hi_step,c_lo_noev,c_lo_flat,c_lo_step\n";
    /// network_congruence.csv header (docs/record/SPEC_redundancy_census.md CG-INC-1..3).
    /// One row per swept station per epoch, not a ladder as in the two censuses
    /// above: SPEC §7.2 grades a per-station run-median of `d_e` and §7.3's MDB table
    /// is a per-station, per-direction quantity, and neither survives aggregation.
    /// The ladder counts are written to no file and no log line.
    ///
    /// `d_e/d_n/d_u` (metres, ENU) is the error of the held coordinate, not a
    /// correction: +East means the held mark sits that far East of where the data puts
    /// the antenna, so the station is corrected by subtracting it.  A +5 cm East
    /// perturbation injected into a held coordinate reads `d_e = +0.05`.
    ///
    /// The unit of `t` is a variance ratio, not a sigma.  `T_raw` carries the 1/q, so
    /// E[t] = 1 under H0 for every observable dimension.  The run end prints its
    /// calibration indicator geo(t) and the count over the report threshold, no ladder.
    /// The prior-residual |t| is in sigma units, so a value of t here is not comparable
    /// with one there.
    ///
    /// `q` is the number of ENU directions that carried information; `q < 3` means the
    /// station clock and ZWD absorbed a direction, and `null_geom = 1` means none was
    /// observable (counted, never inverted through).  `mdb_*` are formal (delta_0 times the
    /// square root of the pseudo-inverse diagonal, metres) and `mdb_s_*` are those times the
    /// empirical sigma0: the formal/scaled split the MDB census uses, which keeps the
    /// formal model's optimism visible.  Both are written as the literal `inf` when the
    /// direction is not estimable; `inf` marks a category, not a large number to act
    /// on.  `eig_min`/`eig_max` are M's extreme eigenvalues (1/m^2) and `null_e/n/u`
    /// the ENU components of the weakest direction, i.e. the direction the absorption
    /// takes.  `block_flag` (INC-3) joins the block-Baarda census: 1 = it flagged at
    /// least one LOS of this station this epoch, 0 = it did not, -1 = that census was
    /// not armed, so there is no verdict (distinct from a negative one).
    inline constexpr const char* kCongruenceHeader =
        "week,tow,station,label,b,n_code,n_phase,q,null_geom,"
        "d_e,d_n,d_u,T_raw,t,sigma0,raw_formal,sigma0_warm,sigma0_neff,"
        "mdb_e,mdb_n,mdb_u,mdb_s_e,mdb_s_n,mdb_s_u,"
        "eig_min,eig_max,null_e,null_n,null_u,block_flag,reported\n";
    /// network_station_position.csv header (network.station_position_prior,
    /// network/carry/StationPositionPrior.hpp): one row per station with a carried position, every
    /// 10 epochs.  `e_m/n_m/u_m` are the carried offsets of the station from its roster coordinate
    /// (m, east, north, up; empty for an axis not carried, such as up held at sigma 0), and
    /// `sig_e_m/sig_n_m/sig_u_m` their conditional sigmas (m).
    inline constexpr const char* kStationPositionHeader =
        "week,tow,station,e_m,n_m,u_m,sig_e_m,sig_n_m,sig_u_m\n";
    /// network_covariance_identity.csv header (network.trace_covariance_identity,
    /// network/diag/CovarianceIdentity.hpp): one row per station with a wet-delay column and compared epoch.
    /// `rows` carried rows matched with what the last epoch left, `cut` rows an event had cut loose from the border,
    /// `absent` states left there that have no row now, `older` rows of a station that returns, `unmatched` rows
    /// with no counterpart, `shrunk` matched rows
    /// that entered with less variance than they were left with, `loose_clocks` clocks folded loose this
    /// epoch; `std_m` the engine's sigma of the wet delay, `std_honest_m` the sigma after one
    /// honest step, `ratio` the quotient of the two variances, `clk_ratio_min` and `clk_sat` the lowest
    /// ratio over the satellites' clocks, `named` the links behind a low ratio (station, satellite or
    /// kind of state, its part of 1 - ratio).
    inline constexpr const char* kCovarianceIdentityHeader =
        "week,tow,station,rows,cut,absent,older,unmatched,shrunk,loose_clocks,"
        "std_m,std_honest_m,ratio,clk_ratio_min,clk_sat,named\n";
    /// network_datum_graph.csv header (docs/record/SPEC_datum_graph_census.md INC-2).
    /// One row per (epoch × constellation) the census touched: tier 1 saw the
    /// constellation, or a tier-2 cell or a contingency identity named it.  The
    /// pseudo-constellation `?` collects directions whose participants carry no
    /// satellite at all (SH-only modes), so they stay visible without being attributed
    /// to a guessed constellation.
    ///
    /// The two contingency partitions are over different populations.  The join is
    /// many-to-many (one direction can span several (sat, family) cells and one cell
    /// can appear in several directions), so `c_pred_obs + c_pred_only` counts
    /// predictions while `c_obs_only + c_obs_matched` counts directions, and the two
    /// totals are not expected to agree.  Combining them into one 2×2 table would
    /// double-count one side.  `c_pred_*` / `c_obs_only` are per constellation (the
    /// row's own share); `c_obs_matched` and the `s_*` companion cells are epoch-wide
    /// and repeat on every row of the epoch, because a direction is not owned by one
    /// constellation.
    ///
    /// `obs_src` labels the right-hand side of the join.  `sbc` = the directions carry
    /// (sat, family) identities, or the S-basis completion found none (network.sbasis_complete armed);
    /// `count` = a count without identities, so only `obs_extras` is meaningful (0 without extras) and every
    /// prediction lands in `predicted only` for lack of anything to match against;
    /// `absent` = the epoch never reached a rank evaluation.  A coverage number read
    /// off a `count` epoch is meaningless.
    ///
    /// `pred_t2` is the SPEC's strict predicate (registered PB columns, zero registered
    /// code keys in the family) and the only one that feeds the contingency.
    /// `pred_sup` is the companion predicate (registered code columns with zero
    /// admitted support): strictly weaker and nested, reported beside it so §6.3's
    /// falsification question is answered from the same run.  `no_layer` counts cells
    /// whose constellation registered no code-bias column at all, where both predicates
    /// are held off by construction.
    ///
    /// `ms` is the epoch's total census cost, repeated on every row of the epoch
    /// (there is one measurement per pass, not one per constellation).
    inline constexpr const char* kNetworkDatumGraphHeader =
        "week,tow,cons,datum_mode,k,d,pred_k1,n_sta,n_sat,n_edges,comps,"
        "n_cells,no_layer,pred_t2,pred_sup,"
        "obs_src,declared,observed,obs_extras,obs_dirs,"
        "c_pred_obs,c_pred_only,c_obs_only,c_obs_matched,s_pred_obs,s_pred_only,"
        "kp_armed,pred_obs_ids,pred_only_ids,obs_only_ids,ms\n";
    /// network_arc_ledger.csv header (@c network.signal_roster).
    /// One row per arc transition, never one per record: the ledger holds about
    /// 1 200 live arcs per epoch at 58 stations and about 6 000 at 305, so a
    /// per-record file would grow far faster than the edges it records.
    /// @c from and @c to are the state names (absent / tracking / gap / reentered /
    /// dead), @c gap_ep the epochs missed (meaningful at a reentry and at a death),
    /// @c generation the arc's birth count after the transition, @c reason the death
    /// cause (currently only "horizon", else empty) and @c role the roster's role for
    /// that signal (modelled or tracked, or empty).  Unlike the @c ARC event tier in
    /// network_events.csv, this file is not holdoff-throttled, so it holds every edge.
    /// The signal-roster extension appends three columns and a second family of rows: the
    /// admitted lifecycle's own edges, which are recorded per edge nowhere else.
    /// @c side says which lifecycle the @c from / @c to / @c generation / @c gap_ep
    /// columns describe: "raw" for the receiver's own record (the build seam, upstream
    /// of the elevation mask, the allow list and every admission screen) and "adm" for
    /// the station's modelled rows, the population @c local_carry and the ambiguity
    /// states are keyed from.  A third kind, "carry" (with @c role "carry"), records
    /// the carry's gap prune as an arc death.  @c adm_state and
    /// @c adm_gap_ep report the admitted side as it stands on every row, so a raw
    /// re-entry carries both gap lengths; @c adm_gap_ep is -1 when the arc has never
    /// been admitted at all, which is a different statement from a zero-length gap.
    inline constexpr const char* kArcLedgerHeader =
        "week,tow,station,sat,signal,from,to,generation,gap_ep,reason,role,"
        "side,adm_state,adm_gap_ep\n";
    /// network_mdb.csv header (docs/record/SPEC_redundancy_census.md MDB-INC-1).
    /// One row per (constellation x row class) per epoch that binned a row.
    ///
    /// `n_rows` = `n_inf` + `n_finite`.  The order statistics are over the finite rows
    /// only: a median of a pool containing +infinity is either meaningless or silently
    /// censored depending on the sort, so the uncheckable rows are reported as their
    /// own count and kept out of every quantile.  `n_over` counts finite rows above
    /// `network.mdb_event_m`, the full population the per-cell event stream only
    /// samples.
    ///
    /// `mdb_*` are formal and inherit the optimism of the formal σ, because MDB scales
    /// linearly with σ (that optimism was measured at 10–30x on this data).  The
    /// `mdb_scaled_*` columns are `mdb_* x sigma0_f`, the per-family empirical
    /// inflation from the P1-4 post-fit pass.  They are blank, never back-filled with
    /// the formal value or with 1.0, whenever `sigma0_src` starts with `absent`.
    /// `absent_sigma0_zero` on a phase row is the normal state under free ambiguities
    /// (each phase row is fitted exactly by its own ambiguity) and is itself the
    /// result: those rows carry no redundancy at all.  Quoting `mdb_med` alone to a
    /// consumer repeats the formal-σ optimism of D5 v1.
    ///
    /// A `sigma0_src` ending in `_deflating` means σ̂₀ < 1, so `mdb_scaled_*` is
    /// smaller than the formal `mdb_*`.  That reads as a tighter guarantee, and on the
    /// phase family it is the opposite: the deflated scale shrinks the finite rows of
    /// a bin that can be mostly uncheckable.  The value is reported rather than
    /// clamped (the prior-residual census's rule: the deflation is the measurement),
    /// but a deflating bin is read together with its `n_inf`, never quoted alone.
    inline constexpr const char* kNetworkMdbHeader =
        "week,tow,const,class,n_rows,n_inf,n_finite,n_over,"
        "mdb_med_m,mdb_p95_m,mdb_max_m,sigma0_f,sigma0_src,"
        "mdb_scaled_med_m,mdb_scaled_p95_m,mdb_scaled_max_m,"
        "worst_station,worst_sat,worst_r,worst_sigma_m\n";
    /// network_vcf.csv header (network/qc/Vcf.hpp).  One row per (census sweep x class) that
    /// pooled a row: the class key ("code", "phase", "code_companion", "phase_second", or
    /// "G C1C" for a per-signal class), its constellation letter ('*' for an aggregate), its
    /// signal, its kind, the pooled row count, the two sums, the redundancy per row, the
    /// sweep's redundancy-weighted factor f and robust factor g (variance ratios; blank when
    /// not formed), the two EWMAs after this sweep (blank before the class enters the EWMA),
    /// the identifiability flag, and the rows left out for a deweight or pooled uncheckable.
    inline constexpr const char* kNetworkVcfHeader =
        "week,tow,class,sys,signal,kind,n,sum_wv2,sum_r,rho,f,g,ewma_f,ewma_g,"
        "identifiable,n_dw,n_unchk\n";

    /**
     * @brief The trace streams of one network run, each with its on-disk path, and the writers that format them.
     *
     * @internal Owns every trace stream of one runNetwork() invocation plus its
     * on-disk path.  A member that was a runNetwork() local keeps that name.  The seams that
     * write the rows, not the run loop, bind `auto& X = traces.X;` or spell the member
     * (the INC-3 migration mechanic).  network_trace.csv and
     * network_solution.csv always open; every other stream opens in openAll() only when
     * its arming toggle is set, and a toggle left off opens nothing and writes nothing
     * (byte-identical when off).
     */
    struct NetworkRunTraces {
        /**
         * @brief Construct the set with every stream closed and every path fixed under the log directory.
         *
         * @param log_dir The run's log directory (streams live directly in it).
         */
        explicit NetworkRunTraces(std::filesystem::path log_dir);

        /** @brief Copying is deleted: the object owns open file streams. */
        NetworkRunTraces(const NetworkRunTraces&) = delete;
        /**
         * @brief Copy assignment is deleted: the object owns open file streams.
         * @return Not applicable (deleted).
         */
        NetworkRunTraces& operator=(const NetworkRunTraces&) = delete;

        /// The run's log directory (path base for every stream).
        const std::filesystem::path log_dir_;

        /// Closed-loop consumer metrics trace (closed_loop_trace.csv; opened only
        /// when the held-out consumer is armed; the path is local to openAll()).
        std::ofstream cl_trace;

        /// Per-satellite closed-loop consumer trace (closed_loop_sat_trace.csv).
        /// Opened only when the held-out consumer is armed and
        /// @c network.trace_consumer_sat is set; the path is local to openAll().
        /// Same ownership split as @ref GnssProcessor::NetworkRunTraces::cl_trace "cl_trace": the stream lives here, the consumer
        /// engine harvests the rows, and the emit/store seam writes them through
        /// @ref writeConsumerSatRows.
        std::ofstream cl_sat_trace;

        /// The consumer's observe-mode integer search, one row per single-difference
        /// ambiguity and wide lane (closed_loop_ar_fixes.csv) and one per epoch
        /// (closed_loop_ar_epoch.csv).  Opened only when the held-out consumer is armed
        /// and both @c network.closed_loop.ar_observe and @c trace_ar_fixes are set; the
        /// paths are local to openAll().  Same ownership split as @ref GnssProcessor::NetworkRunTraces::cl_trace "cl_trace": the
        /// engine keeps the epoch, the emit/store seam writes it through
        /// @ref writeConsumerArObserve.  Neither file is opened with the search off.
        std::ofstream cl_ar_fix_trace;
        std::ofstream cl_ar_epoch_trace;   ///< closed_loop_ar_epoch.csv: one row per consumer epoch whose search stage ran

        /// The closed-loop consumer's receiver inter-system bias per non-GPS system
        /// (closed_loop_isb.csv).  Opened only when the held-out consumer is
        /// armed and a constellation other than GPS is active
        /// (networkMultiGnssActive()), so a GPS-only run opens nothing.  One row per
        /// (epoch, system), stamped with the same (week, tow) as @ref cl_trace.
        std::ofstream cl_isb_trace;

        /// Always-on per-epoch estimability/service trace (P1-rotated).
        std::ofstream trace;
        const std::filesystem::path trace_path;   ///< path of network_trace.csv
        /// Per-satellite product trace: the emitted solution (long format, one row per
        /// shared parameter per epoch), so the producer's output can be inspected for
        /// per-satellite clock-Δ continuity, phase-bias stability and discontinuity
        /// bumps.  Always on (P1-rotated).
        std::ofstream soln;
        const std::filesystem::path soln_path;   ///< path of network_solution.csv
        /// Per-station, per-satellite back-substituted slant ionosphere (viz): one row
        /// per (station, sat) each emitted epoch, with the measured elevation/azimuth
        /// so the pyviz viewer can map each estimate to its ionospheric pierce point.
        std::ofstream iono_trace;
        const std::filesystem::path iono_path;   ///< path of network_ionosphere.csv
        /// Per-epoch co-estimated SH-VTEC coefficient trace (estimate_iono_sh +
        /// global_vtec_sh.trace): one row per (n,m,trig) coefficient with its value and
        /// formal std (TECU), so the estimated field is inspectable / comparable to a GIM.
        std::ofstream vtec_sh_trace;
        const std::filesystem::path vtec_sh_path;   ///< path of network_vtec_sh.csv
        /// Per-epoch SH-field health trace (T1a; same gate as the coefficient trace):
        /// one row per emitted epoch with the estimated mean VTEC (a₀₀ and its formal
        /// σ), the coefficient RMS by degree, the ratio of that RMS to the per-degree
        /// Kaula prior σ, and the network-wide SH→slant misfit (mean/rms/max |residual|
        /// and the 3σ-exceedance counts).  It makes an a₀₀ divergence, and the
        /// per-(station, sat) misfit absorbed by the ambiguities, visible and
        /// attributable.
        std::ofstream vtec_sh_health_trace;
        const std::filesystem::path vtec_sh_health_path;   ///< path of network_vtec_sh_health.csv
        /// Slip and RAIM diagnostics (network.trace_slip_events), three files: the
        /// IF-phase pre-detector's per-(station, sat, pair) ΔΔφ_IF with its full
        /// threshold decision each epoch (network_if_slip.csv); RAIM's per-(sat,
        /// station) post-fit standardized residual and cross-station consensus
        /// (network_raim.csv); and the RAIM prominence attribution, which drives the refloat under
        /// network.raim_attribution (network_raim_attrib.csv).  Together they show why an IF slip called for a
        /// reset and why RAIM tripped.
        std::ofstream if_slip_trace;
        const std::filesystem::path if_slip_trace_path;   ///< path of network_if_slip.csv
        std::ofstream raim_trace;                         ///< RAIM per-(sat, station) standardized residual and consensus rows
        const std::filesystem::path raim_trace_path;      ///< path of network_raim.csv
        std::ofstream raim_attrib_trace;                  ///< RAIM prominence attribution rows
        const std::filesystem::path raim_attrib_trace_path;   ///< path of network_raim_attrib.csv
        /// Per-satellite clock-monitor diagnostics (network.trace_slip_events with
        /// network.clock_monitor or network.clock_model): one row per satellite near or
        /// over the refloat bound each epoch (every satellite under
        /// network.trace_clock_full), so the abs/jump decision and the resulting reinit
        /// can be checked against the emitted clock series.  The `mode` column names
        /// the tier that wrote the row (monitor or model); model rows reuse the columns
        /// for the model's quantities.
        std::ofstream clk_mon_trace;
        const std::filesystem::path clk_mon_trace_path;   ///< path of network_clock_monitor.csv
        /// Per-satellite information fractions of the a-priori clock anchor each
        /// emitted epoch (B7): anchor_info against the reduced-normals total_info, with
        /// the data and carry-prior shares split out, so validation can confirm that the
        /// estimable clock is determined by the data and not by the a-priori code
        /// product it is softly anchored to.  Diagnostic only (network.trace_anchor_info).
        std::ofstream anchor_info_trace;
        const std::filesystem::path anchor_info_trace_path;   ///< path of network_anchor_info.csv
        /// Cross-station between-satellite DD float ambiguities (from
        /// reconstructStation) per (const, signal), with their fractional-cycle
        /// residual (B5): a sign-convention self-check and the empirical evidence of
        /// < 0.1-cycle support that user AR needs (a gate for producer AR).  Diagnostic
        /// only (network.trace_dd_fractional).
        std::ofstream dd_frac_trace;
        const std::filesystem::path dd_frac_trace_path;   ///< path of network_dd_fractional.csv
        /// Per-DD trace of the Phase-2 producer-AR search
        /// (network.ambiguity_resolution.trace with network.ambiguity_resolution.enable):
        /// the searched DD basis with its identities, float value, formal σ, subset
        /// membership and the integer the ILS returned.  Written by
        /// network/ar/ProducerAr.cpp; graded against truth_ambiguities.csv by
        /// scripts/simnet_producer_ar_grade.py.  Columns: @ref kProducerArHeader.
        /// Diagnostic only: the emitted product is byte-identical with it on or off.
        std::ofstream producer_ar_trace;
        const std::filesystem::path producer_ar_trace_path;   ///< path of network_producer_ar.csv
        /// The producer AR search's lattice observatory (step AGT-6;
        /// network.ambiguity_resolution.trace_lattice with .enable): one row per search epoch
        /// (@ref kArLatticeHeader) and one per release or non-confirming offer
        /// (@ref kArLatticeEventsHeader).  Written by network/ar/ArLattice.cpp.
        /// No product moves with the ring fix off; with it on, a decision the lattice contradicts is refused.
        std::ofstream ar_lattice_trace;
        const std::filesystem::path ar_lattice_trace_path;   ///< path of network_ar_lattice.csv
        std::ofstream ar_lattice_events_trace;               ///< one row per release or non-confirming offer (@c kArLatticeEventsHeader)
        const std::filesystem::path ar_lattice_events_trace_path;   ///< path of network_ar_lattice_events.csv
        /// The fixed-cycle fold (network.ambiguity_resolution.fixed_cycles.trace
        /// with the fold armed): one row per unit-epoch (@ref kFixedCyclesHeader) and the held
        /// minus float of every emitted quantity on an accepted epoch
        /// (@ref kFixedCycleShiftHeader).  Written by network/ar/FixedCycles.cpp.
        std::ofstream fixed_cycles_trace;
        const std::filesystem::path fixed_cycles_trace_path;   ///< path of network_fixed_cycles.csv
        std::ofstream fixed_cycle_shift_trace;                 ///< held minus float of every emitted quantity on an accepted epoch (@c kFixedCycleShiftHeader)
        const std::filesystem::path fixed_cycle_shift_trace_path;   ///< path of network_fixed_cycle_shift.csv
        /// The fold's edges under source lattice (
        /// @ref kFixedCycleEventsHeader).
        std::ofstream fixed_cycle_events_trace;
        const std::filesystem::path fixed_cycle_events_trace_path;   ///< path of network_fixed_cycle_events.csv
        /// Raw cycle-slip observables per (station, sat) every epoch
        /// (network.trace_slip_raw): Melbourne-Wübbena, geometry-free L1−L2, first-signal
        /// phase-minus-code (all m) and the per-band RINEX LLI, computed from
        /// raw_observed whether or not any detector is armed.  It answers whether any
        /// satellite slipped at a station, and it is the only network CSV that carries
        /// the receiver's LLI flags.  Epoch differences are formed offline.
        std::ofstream slip_raw_trace;
        const std::filesystem::path slip_raw_trace_path;   ///< path of network_slip_raw.csv
        /// Per-epoch disposition, σ̂0 and clock-statistics trace (L1;
        /// network.trace_epoch_status).  One row per processed epoch, emitted or
        /// skipped: the disposition timeline the V1/V3/V6 validation runs are graded
        /// on.  Off by default (byte-identical when off).
        std::ofstream epoch_status_trace;
        const std::filesystem::path epoch_status_trace_path;   ///< path of network_epoch_status.csv
        /// Operator health heartbeat (RTB-6; network.health_interval_s > 0): a
        /// machine-readable @c network_service_health.csv row appended every
        /// network.health_interval_s of content time, so a long-running service can be
        /// monitored without waiting for the exit summary.  The name says
        /// "service_health" because the pyviz viewer named network_health reads
        /// network_trace.csv, a different surface (per-epoch estimability, not service
        /// liveness).  sigma0_ewma reports −1 ("unavailable") unless emit_ura, raim and phase_leveling are all
        /// armed.  The post-fit RAIM pass feeds the EWMA (the code scale under network.vcf_apply, else σ̂0); under
        /// network.raim_carry_invariant it does so without phase_leveling too, and the column still reads −1.
        /// Off by default (byte-identical when off: no file opened,
        /// no rows written).  Column semantics: docs/rt_service_operations.md.
        std::ofstream health_trace;
        const std::filesystem::path health_trace_path;   ///< path of network_service_health.csv
        /// Structured per-event QC log (L2; network.trace_events): one long-format row
        /// per discrete QC action across all tiers, the machine-readable alternative to
        /// scraping the spdlog text.  Off by default (byte-identical when off).
        std::ofstream events_trace;
        const std::filesystem::path events_trace_path;   ///< path of network_events.csv
        /// The live monitor's record (network.trace_live_record, network_live.jsonl): one JSON line per
        /// processed epoch, flushed at each line.  Opened, with its header, by networkLiveRecordOpen (it needs the
        /// station roster, which openAll lacks).  emitEpochStatus, emitEvent, the ring fix (its links) and the
        /// emit/store seam (the built-in user's error) note into it.  The observer networkLiveRecord writes a kept
        /// epoch's line; a skipped epoch's is written at the next epoch's first note, or by closeAll.  Off by
        /// default: no file, and every note returns at once (network/diag/LiveRecord.hpp).
        NetworkLiveRecord live_record;
        /// Per-station ZWD trace (L7; network.trace_zwd): estimated ZWD, datum-conditioned
        /// formal σ and the carried flag, per present station each emitted epoch (the V7
        /// instrument).
        std::ofstream zwd_trace;
        const std::filesystem::path zwd_trace_path;   ///< path of network_zwd.csv
        /// Per-station troposphere gradient trace (network.estimate_tropo_gradients): the
        /// north and east estimates and their datum-conditioned formal sigma, per present
        /// station each emitted epoch.  Open exactly when the key is armed.
        std::ofstream tgrad_trace;
        const std::filesystem::path tgrad_trace_path;   ///< path of network_tropo_gradient.csv
        /// Per-(satellite, code signal) bias state (L14; network.trace_sat_bias_states):
        /// the emitted satellite code bias with its σ̂0-scaled formal σ from the
        /// gauge-nulled shared posterior covariance.  The B product record carries no σ
        /// in any configuration, so this is the only channel from which the code-bias
        /// variance factor can be formed (SPEC_synthetic_minimum_network §4.8).
        std::ofstream sat_bias_states_trace;
        const std::filesystem::path sat_bias_states_trace_path;   ///< path of network_sat_bias_states.csv
        /// Per-station receiver states (L14b; network.trace_rx_states): the receiver
        /// clock, every receiver code-bias (DCB/IFB) state and every inter-system bias, each
        /// with its datum-conditioned formal σ, on the zwd_trace pattern.  The receiver half of
        /// §4.8: the W6 slice force-arms estimate_ifb, and those columns are not exported as
        /// estimates anywhere else.
        std::ofstream rx_states_trace;
        const std::filesystem::path rx_states_trace_path;   ///< path of network_rx_states.csv
        /// The eq34 chain-frame observatory (network.trace_chain_datum;
        /// network/solve/ChainFrame.hpp): every tree edge each epoch with its chain-event row,
        /// and the chord table each epoch.
        std::ofstream chain_edges_trace;
        const std::filesystem::path chain_edges_trace_path;   ///< path of network_chain_edges.csv
        std::ofstream chain_frame_trace;                      ///< the chord table each epoch
        const std::filesystem::path chain_frame_trace_path;   ///< path of network_chain_frame.csv
        /// The ring fix's decisions, holds and audit, one row per pair-family chord each epoch, and one per
        /// cascade link under network.ring_fix.cascade (network.ring_fix.enable, network/ar/RingFix.hpp).
        std::ofstream ring_fix_trace;
        const std::filesystem::path ring_fix_trace_path;      ///< path of network_ring_fix.csv
        /// The windowed residual monitor's statistics, one row per held link-epoch
        /// (network.ring_fix.window_monitor; measure only).
        std::ofstream ring_fix_window_trace;
        const std::filesystem::path ring_fix_window_trace_path;   ///< path of network_ring_fix_window.csv
        /// The sign statistic of the sign release, one row per held link-epoch, with its class scales
        /// (network.ring_fix.trace_sign; measure only).
        std::ofstream ring_fix_sign_trace;
        const std::filesystem::path ring_fix_sign_trace_path;     ///< path of network_ring_fix_sign.csv
        /// Every emitted satellite phase bias immediately before the phase-bias hold
        /// (network.trace_pb_prehold).
        std::ofstream pb_prehold_trace;
        const std::filesystem::path pb_prehold_trace_path;   ///< path of network_pb_prehold.csv
        /// Every receiver phase-bias state of an eq34 run (network.trace_rpb_states).
        std::ofstream rpb_states_trace;
        const std::filesystem::path rpb_states_trace_path;   ///< path of network_rpb_states.csv
        /// The stations' wind-up accumulators per arc: each arc's start and its accumulated angle at
        /// every anchor epoch (network.trace_windup_arcs; network/diag/WindupArcs.hpp).
        std::ofstream windup_arcs_trace;
        const std::filesystem::path windup_arcs_trace_path;  ///< path of network_windup_arcs.csv
        /// The fast solve's satellite clocks against the network's, per age of the held values
        /// (network.trace_fast_solve, network.fast_engine.hand_over_dir; network/diag/FastSolveShadow.hpp).
        std::ofstream fast_solve_trace;
        const std::filesystem::path fast_solve_trace_path;  ///< path of network_fast_solve.csv
        /// The satellite clocks of every epoch of the fast process (network.fast_engine.hand_over_dir;
        /// network/solve/FastEngine.hpp).
        std::ofstream fast_clocks_trace;
        const std::filesystem::path fast_clocks_trace_path;  ///< path of network_fast_clocks.csv
        /// Per-station residual field (L13; network.trace_station_residuals): every post-fit
        /// RAIM cell (station x sat; the pivot station is left out only under the legacy single-pivot
        /// phase datum) with s_raw, s_norm and σ̂0.  A heavy, opt-in trace.
        std::ofstream station_res_trace;
        const std::filesystem::path station_res_trace_path;   ///< path of network_station_residuals.csv
        /// Per-row Baarda redundancy census (network.trace_raim_redundancy;
        /// SPEC_t3_null_derivation §7.1): one row per row of the post-fit RAIM pools (the phase rows; without
        /// network.raim_pool_data_rows_only or raim_prior_channel the carried-prior and SD-EWL rows too), keyed
        /// (station x sat x signal x row), with w, r_i, the raw residual and both standardizations.  The
        /// RAIM cell is a maximum over signals, so `station_res_trace` cannot separate L1C from L2W/L5Q; this
        /// trace can.  Solve-neutral: the trace only reads the solve (raim_redundancy_normalize and the station
        /// factor use the same r_i, each under its own key).  A heavy, opt-in trace.
        std::ofstream raim_redun_trace;
        const std::filesystem::path raim_redun_trace_path;   ///< path of network_raim_redundancy.csv
        /// The declared per-station variance factor (network.raim_station_factor;
        /// QUEUE item 4 R2): one row per (emitted epoch × present station; the pivot station is
        /// left out only under the legacy phase datum) with the per-epoch factor, its EWMA, the ratio
        /// to the network median of EWMAs, and the trim census.  Light (≤ n_sta rows per epoch).
        std::ofstream station_factor_trace;
        const std::filesystem::path station_factor_trace_path;   ///< path of network_station_factor.csv
        /// The internal level-authority census (network.level_authority_csgf):
        /// one FLEET row per epoch (L_cs, MAD, counts, and an a00 column that holds a constant
        /// 0.0000 with the SH channel and is blank without) and one STA row per qualifying station (the
        /// tier-1 mean: the d_r,GF-class diagnostic and the sampling-matched grading population).
        /// Light (≤ 1 + n_sta rows per epoch).
        std::ofstream level_authority_trace;
        const std::filesystem::path level_authority_trace_path;   ///< path of network_level_authority.csv
        /// The level-authority census's own per-LOS pierce points, in a
        /// separate file so the census CSV stays byte-identical; opened only inside the
        /// census's own gate.  @see GnssConfig::networkLevelAuthorityLosDump
        std::ofstream level_authority_los_trace;
        const std::filesystem::path level_authority_los_trace_path;   ///< path of network_level_authority_los.csv
        /// Hourly measured carry-variance components (M2, LS-VCE; network.carry_vce):
        /// one row per (family, constellation) whenever the content hour rolls over.
        /// The *_floor_m2 columns are the measured constant-cofactor σ̂ to compare
        /// against the hand var_floor; rate_m2ps is the measured Δt-cofactor σ̂ to
        /// compare against q_amb; the *_ratio columns are floor / configured floor
        /// (> 1 ⇒ the hand floor is optimistic).  Off by default (byte-identical: no
        /// file, no rows).
        std::ofstream carry_vce_trace;
        const std::filesystem::path carry_vce_trace_path;   ///< path of network_carry_vce.csv
        /// The LASER 5-95 variance-factor trajectory (M2 v2;
        /// docs/record/SPEC_carry_vce_apply.md): one row per (family, constellation) per
        /// emitted epoch with α², its target, the convergence readout target/α² (α² after
        /// the epoch's step), and the clamp and freeze state.  Per-epoch because the hourly
        /// monitor digest beside it cannot show a slew ramp or a clamp excursion, and
        /// the acceptance is argued on those.  Opened only when
        /// @c network.carry_vce_apply is armed (byte-identical otherwise: no file, no
        /// rows).
        std::ofstream carry_vce_apply_trace;
        const std::filesystem::path carry_vce_apply_trace_path;   ///< path of network_carry_vce_apply.csv
        /// Prior-residual census (network.prior_residual_census;
        /// docs/record/SPEC_prior_residual_census.md INC-1), the headline product: one
        /// row per (family x label) per censused epoch with the fixed |t| exceedance
        /// ladder, the row population, the chi2-corrected geometric mean of t^2, the
        /// per-family sigma0 with its warm-up state, the worst row's full identity and
        /// (INC-3) the six contingency cells.  It measures what a k*sigma0 gate on a
        /// family would cost before any response is wired to it.  Off by default
        /// (byte-identical when off: no file opened, no rows written).
        std::ofstream prior_residual_trace;
        const std::filesystem::path prior_residual_trace_path;   ///< path of network_prior_residual.csv
        std::ofstream block_baarda_trace;                       ///< docs/record/SPEC_redundancy_census.md BB-INC-1..3 ladder rows.
        const std::filesystem::path block_baarda_trace_path;    ///< path of network_block_baarda.csv
        std::ofstream congruence_trace;                         ///< docs/record/SPEC_redundancy_census.md CG-INC-1..3 per-station coordinate-offset rows (the MDB table's source).
        const std::filesystem::path congruence_trace_path;      ///< path of network_congruence.csv
        std::ofstream station_position_trace;                   ///< network.station_position_prior: the carried position offsets (networkStationPositionTrace).
        const std::filesystem::path station_position_trace_path;   ///< path of network_station_position.csv
        /// Baarda reliability (MDB) census (network.mdb; docs/record/SPEC_redundancy_census.md
        /// MDB-INC-1), the headline product: one row per (constellation x row
        /// class) per epoch that binned a row, with the formal MDB distribution (median
        /// / p95 / max, metres), the count of uncheckable rows whose MDB is +infinity,
        /// the count above the reporting threshold, the worst finite row's full
        /// identity, and the scaled variant together with the per-family empirical σ̂₀
        /// that produced it.  It answers per row, as a fault size, what the redundancy
        /// census answers only yes or no: how large a fault could go undetected here at
        /// this epoch.  Off by default (byte-identical when off: no file opened, no rows
        /// written).
        std::ofstream mdb_trace;
        const std::filesystem::path mdb_trace_path;   ///< path of network_mdb.csv
        /// Per-class variance factor (network.vcf; network/qc/Vcf.hpp): one row per (census
        /// sweep x class) with the two factors, their EWMAs and the redundancy per row.  Off by
        /// default (no file opened, no rows written).
        std::ofstream vcf_trace;
        const std::filesystem::path vcf_trace_path;   ///< path of network_vcf.csv
        /// Datum-graph census (network.datum_graph_census;
        /// docs/record/SPEC_datum_graph_census.md INC-2), the headline product: one row
        /// per (epoch × constellation) with the tier-1 component multiplicity and its
        /// roster, the tier-2 channel-family predictions, and the predicted-vs-observed
        /// contingency against the epoch's spectral near-null count.  The null-space
        /// gate and the S-basis completion report how many null directions there are; this census says
        /// why, in station and satellite identities, before the gate trips.  Off by
        /// default (byte-identical when off: no file opened, no rows written).
        std::ofstream datum_graph_trace;
        const std::filesystem::path datum_graph_trace_path;   ///< path of network_datum_graph.csv
        /// The machine-readable twin of the @c Network[estimability] WARN dump (knob
        /// network.trace_estimability).  Long format with a leading @c kind column,
        /// so three record shapes share one file:
        ///   * @c EPOCH: one per dumped epoch, with tow, n_shared, declared_dim, ev_max,
        ///     cutoff and n_below;
        ///   * @c DIR: one per reported direction of that epoch, with its ev and the
        ///     ≤5 heaviest spanning columns as @c "label=weight" pairs (the same
        ///     pairs, in the same order, as the log line);
        ///   * @c RUN: one trailing record with the DG6 run totals: gate evaluations,
        ///     under/over and total withholds, emitted epochs and the resolved
        ///     tolerance in the numeric columns, then key=value tokens (observed
        ///     near-null min/max, heal attempts and heals, CB-admission phase-orphan
        ///     key epochs).  It gives a control arm run-wide gate telemetry without a
        ///     new run-end log line: the estim arm golden-gates the log text, so this
        ///     CSV is the only artifact a trace-armed run may add.
        /// scripts/characterize_storm.py prefers this file over parsing the WARN text;
        /// the text parser remains the fallback for archived runs.
        std::ofstream estimability_trace;
        const std::filesystem::path estimability_trace_path;   ///< path of network_estimability.csv
        /// Per-epoch spectrum of the reduced shared normals
        /// (@c network.trace_sh_spectrum; SPEC_day129_frame_guards P1-3): the five
        /// smallest eigenvalues, with the smallest direction's eigenvector mass
        /// partitioned across the clock / code-bias / phase-bias / SH-VTEC column
        /// families.  Unlike @ref estimability_trace, a datum-debugging dump, this is a
        /// time series built to test whether an a00 collapse coincides with a smallest
        /// mode that spans both the clocks and the field (the joint near-null slide of
        /// REPORT §3.2).  Nothing is logged, so the estimability WARN text stays golden.
        std::ofstream sh_spectrum_trace;
        const std::filesystem::path sh_spectrum_trace_path;   ///< path of network_sh_spectrum.csv
        /// Detail file for P1-3, written every @c network.trace_sh_spectrum_stride
        /// traced epochs (opened only when that stride is > 0): the heaviest per-column
        /// participations of the three smallest modes (mode_rank 0 to 2), so a spanning direction
        /// can be named and not only weighed.
        std::ofstream sh_spectrum_mode_trace;
        const std::filesystem::path sh_spectrum_mode_trace_path;   ///< path of network_sh_spectrum_mode.csv
        /// Keyed robust post-fit pools from the P1-4 residual pass
        /// (@c network.trace_postfit_keyed; SPEC_day129_frame_guards P1-4): one row per
        /// (kind ∈ {STA, SAT, SIG}, key) per emitted epoch, with {code, phase} pools of
        /// (n, σ̂0 = 1.4826·median, rms, max) of |v|√w.  It localizes the RHS misfit at
        /// onset: which stations (geography), which satellites, which signals
        /// (dispersive split).
        std::ofstream pf_keyed_trace;
        const std::filesystem::path pf_keyed_trace_path;   ///< path of network_pf_keyed.csv
        /// Signed per-row post-fit residuals from the same P1-4 pass
        /// (@c network.trace_postfit_rows; SPEC_event_harness §24.6): one line per data
        /// row the pass visits and attributes to a family (kind ∈ {code, phase}), with
        /// columns @c week,tow,station,sat,signal,kind,resid_m,w,elev_deg.  @c resid_m is
        /// v = y − A_s·x_s − A_r·x_r (observed − predicted, metres, not standardized; the
        /// pass pools |v|·√w), @c w the row's information weight, @c elev_deg the LOS
        /// elevation from the station's modeled observation set (empty when the
        /// satellite is not in that set).  It attributes per LOS, which the keyed pools
        /// cannot: they pool per STA / SAT / SIG separately and drop the sign.
        std::ofstream pf_rows_trace;
        const std::filesystem::path pf_rows_trace_path;   ///< path of network_pf_rows.csv
        /// The level monitor (@c network.clock_level_monitor under
        /// @c network.trace_events): one row per satellite per kept epoch, @c p_level_m2
        /// the stashed block's variance along the satellite's level direction,
        /// @c inv_info_m2 the code-only bound 1/I_L, @c ratio their quotient (a
        /// consistent estimator keeps it at or above 1), @c raised_m2 the raise applied
        /// (0 when none), @c n_code_ep the epochs of code information in I_L.
        std::ofstream level_bound_trace;
        const std::filesystem::path level_bound_trace_path;   ///< path of network_level_bound.csv
        /// The Q3 guard's two statistics side by side (
        /// @c network.clock_anchor_guard_space not @c clock, with @c network.trace_events): one row
        /// per tested satellite per pass-0 epoch.  The decision column reads @c trip (an anchored row over
        /// a bar), @c out (a LOOSE row over a bar), @c ok, or @c withheld (a phase trip the clock-share requirement
        /// @c network.clock_anchor_clock_k withheld); a satellite clock event reads @c trip or @c out too.
        /// (The stream after this one, level_innov_trace, is the level innovation instrument of the
        /// monitor, one row per satellite per epoch: @c z_m the post-fit two-way effect (constellation
        /// contrast), @c dclk_m the contrast of this epoch's clock update, @c nu_m their
        /// difference (the prefit innovation of the level), @c r_m2 the fit's variance of the
        /// effect, @c p_prior_m2 the prior clock contrast variance, @c s0sq the fit's unit
        /// variance, @c nis = nu^2 / (P + R).)
        std::ofstream anchor_guard_trace;
        const std::filesystem::path anchor_guard_trace_path;   ///< path of network_anchor_guard.csv
        /// The clocks that follow their measured steps (@c network.clock_anchor_follow, with @c network.trace_events): one row a reading, the
        /// step about the constellation's quiet clocks (in the sense of the measured range), its standard error, the center taken off,
        /// the clock's own motion an epoch, the tail of its test, and the answer: the value's move and the tie's noise.
        std::ofstream clock_follow_trace;
        const std::filesystem::path clock_follow_trace_path;   ///< path of network_clock_follow.csv
        std::ofstream level_innov_trace;                       ///< the level innovation instrument: one row per satellite per epoch
        const std::filesystem::path level_innov_trace_path;    ///< path of network_level_innov.csv
        /// The instrument's window rows: per satellite @c nubar_m (mean innovation), the two
        /// station halves' means, the white variance of the mean, the mean prior contrast
        /// variance and @c T = nubar^2 / var(nubar).
        std::ofstream level_innov_win_trace;
        const std::filesystem::path level_innov_win_trace_path;   ///< path of network_level_innov_win.csv
        /// The phase-visible consistency instrument (
        /// @c network.phase_visible_monitor): one row per satellite per epoch.
        /// @c sigs the phase-bias signals the functional took (one per band; a change of
        /// signal changes the functional's definition, so a series breaks there),
        /// @c d_hat_m the posterior ionosphere-free phase-visible clock with the constellation
        /// median removed, @c sqrt_sp_m its stated contrast sd, @c e_hat_m the contrast
        /// update against the fold's prior, @c sqrt_su_m the predicted update sd
        /// sqrt(S- - S+) (empty when not positive), @c nis = e^2 / (S- - S+).
        std::ofstream phase_visible_trace;
        const std::filesystem::path phase_visible_trace_path;   ///< path of network_phase_visible.csv
        std::ofstream covariance_identity_trace;   ///< network.trace_covariance_identity: the honest step's ratios (networkCovarianceIdentity).
        const std::filesystem::path covariance_identity_trace_path;   ///< path of network_covariance_identity.csv
        /// The native broadcast clock a priori's wire stamp (
        /// @c network.apriori_source @c sp3_brdc_clock): one row per clock record per
        /// emitted epoch.  @c iode the stamped record (-1: none selectable), @c c_est_m the estimate, @c offset_m
        /// the offset O of the stamped record (plus the satellite's track U under network.apriori_clock_track),
        /// @c c_wire_m the value on the wire (c_est_m + offset_m), @c brdc_m c * brdc_k(t), @c held whether the
        /// store held the record at consume, @c switched whether the stamp changed since
        /// the satellite's previous emission.  A grader reading the wire's C forms
        /// C - O (= c_est_m) or brdc_m + c_wire_m (= the a priori plus the estimate).
        std::ofstream brdc_offset_trace;
        const std::filesystem::path brdc_offset_trace_path;   ///< path of network_brdc_offset.csv
        /// network.emit_phase_frame_hold: one row per emitted epoch and constellation (voters,
        /// forced, the step, the frame G, the event).
        std::ofstream phase_frame_trace;
        const std::filesystem::path phase_frame_trace_path;   ///< path of network_phase_frame.csv
        /// The smoothed hold's clock clones (@c network.emit_pb_hold_smoothed):
        /// one row per smoothed held emission.  @c age_s the clone's age, @c xfer_m the
        /// key's transfer (the phase-clock transfer minus phi),
        /// @c xfer_lah_m the phase-clock transfer computed in the same pass (empty on an
        /// epoch without the satellite's clock), @c phi_m the frame-free passed motion since
        /// the clone's birth, @c w_m2 the fold inflation applied to the clock since birth,
        /// @c vpost_m2 the posterior variance of the increment, @c var_m2 the row's
        /// residual variance, @c r = phi^2 / (W - V_post), @c pd0_m2 and @c f0 the stated
        /// variance of c - p_j at birth and the clock's share of it (they carry the
        /// float-ambiguity datum and are not G3's prediction inputs;
        /// empty on a pinned clock).  @c phi_m, @c w_m2, @c vpost_m2, @c var_m2 and @c r are the
        /// writing member's: @c member is always @c clk (the clock clone writes; the
        /// column stays for the trace format).  The @c b_* columns are the key's block clone when it is live, on
        /// its own birth: its age, its clock row's Phi_c, Phi_D, the level part Phi_c - Phi_D, the fold inflation
        /// along D, the posterior variance of the D increment, r_D = Phi_D^2 / (W_D - V_D), the band pair ("L1C+L2W"),
        /// D's revision and summed steps, Var D(t0) now and at birth, D's filtered variance and this epoch's inflation.
        std::ofstream pb_hold_clone_trace;
        const std::filesystem::path pb_hold_clone_trace_path;   ///< path of network_pb_hold_clone.csv
        /// Per-station local-block audit (@c network.trace_station_block;
        /// SPEC_event_harness §24.10): one row per station per traced epoch (the
        /// first 20 emitted epochs, then every 60th) describing
        /// @f$N_{rr}=A_r^\top W A_r@f$ + folded station priors, the matrix
        /// @c NetworkEstimator::reconstructStation inverts with the shared states held
        /// at their solved values.  Columns: @c week,tow,station, the row counts by
        /// kind, @c n_local, @c rank, @c cond, the three smallest eigenpairs with the
        /// local states that span them, the ZWD column's effective and raw information,
        /// the reconstructed local correction's norm and ZWD element, and the
        /// zero-redundancy row counts; a leading `#` provenance line precedes the
        /// header.  It names which local direction is unresolved, not only that the
        /// block is ill-conditioned.
        std::ofstream station_block_trace;
        const std::filesystem::path station_block_trace_path;   ///< path of network_station_block.csv
        /// Per-arc ambiguity carry-state trace (@c network.trace_amb_state):
        /// one row per carried (station, satellite, signal) per traced epoch with what
        /// was carried (@c value_abs / @c var / @c var_first / @c var_birth), what was
        /// folded (@c fold_var, @c folded, @c route) and the arc's events (birth / drop / erase).  An @c erase: row
        /// is captured just before the entry is deleted at four sites (the gap prune, RAIM's two refloats, the
        /// anchor re-reference); the other deletions (such as a chain re-reference or a gross line of sight) write
        /// no row.  It traces the carry itself: the per-LOS code residual is only a proxy for the level, and the
        /// prior-residual census aggregates per (family, label) per epoch, so neither gives a per-arc
        /// trajectory.  Written by @ref GnssProcessor::networkAmbStateTrace
        /// from rows buffered in @c NetworkCarryState::amb_state_rows.  Columns:
        /// @ref GnssProcessor::kAmbStateHeader, after a leading `#` provenance line;
        /// reader: scripts/amb_state_read.py.  Measure-only and off by default (no file,
        /// no rows: byte-identical).
        std::ofstream amb_state_trace;
        const std::filesystem::path amb_state_trace_path;   ///< path of network_amb_state.csv
        /// Per-line-of-sight phase-colour state trace (
        /// @c network.trace_phase_colour with @c network.phase_colour_state): one row per
        /// harvested (station, satellite) per epoch, `week,tow,station,sat,elev_deg,x_m,
        /// sd_m,carried`, where @c x_m is the posterior estimate, @c sd_m the square root
        /// of its harvested conditional variance and @c carried 1 when a carried prior
        /// folded this epoch (0: the birth row).  Written by @c networkBufferedTraceDrains from rows
        /// buffered in @c EpochEvents::Harvest::pc_trace_rows.  Gate G1's instrument against
        /// the sim fixture's @c truth_phase_colour.csv.  Off by default (no file).
        std::ofstream phase_colour_trace;
        const std::filesystem::path phase_colour_trace_path;   ///< path of network_phase_colour.csv
        /// The satellite phase biases' stated variance, opened with the phase-colour trace
        /// (@c network.trace_phase_colour with @c network.phase_colour_state): one row per
        /// emitted (satellite, phase signal) per emitted epoch, `week,tow,sat,signal,bias_m,
        /// var_m2,pinned`, where @c bias_m is the value before the emission's re-base and holds, @c var_m2 the diagonal
        /// of the shared covariance after the solve for the bias's column (unscaled, no
        /// gauge nulled: the variance the border stash carries to the next epoch, to which
        /// the next fold adds its rate times the epoch gap).  A key's first row after an
        /// absence is its birth.  A datum-pinned column has an empty @c var_m2 and
        /// @c pinned 1.  Written by @c networkSolPrep beside the satellite bias-state trace.
        /// Measure-only; off by default (no file).
        std::ofstream sat_pb_var_trace;
        const std::filesystem::path sat_pb_var_trace_path;   ///< path of network_sat_pb_var.csv
        /// The ionosphere-free ambiguity information trace
        /// (@c network.trace_amb_if): `week,tow,station,sat,age_ep,n_los,prior_var_m2,
        /// post_var_m2,prior_var_dm_m2,post_var_dm_m2`, one row per line of sight whose two
        /// bands are carried in the station's block.  `prior` is the block the inject
        /// folded this epoch (NaN when the line of sight was not in it), `post` the harvest
        /// block; `_dm` with the station's common mode over its traced lines of sight of
        /// the same constellation projected out, and `n_los` the number of those lines of
        /// sight.  All conditional on the border.
        std::ofstream amb_if_trace;
        const std::filesystem::path amb_if_trace_path;   ///< path of network_amb_if.csv
        /// One row per gauge-pinned ambiguity per kept epoch (S1; none on a skipped epoch;
        /// @c network.trace_phase_anchor): @c week,tow,cons,signal,sat,anchor_sta.  It is
        /// the (constellation, signal, satellite) -> anchoring station map that realizes
        /// the phase datum, which the lane-ladder spectrometer's anchor partition needs.  On an
        /// eq34 run network_chain_edges.csv (network.trace_chain_datum) names the same arcs;
        /// @c network_anchor_info.csv is the a-priori clock anchor, with no signal and no station, and
        /// the DD-fractional trace skips pinned ambiguities by construction.  Log-only: it reads the
        /// election that already ran, so the solve is identical with it armed.
        std::ofstream phase_anchor_trace;
        const std::filesystem::path phase_anchor_trace_path;   ///< path of network_phase_anchor.csv
        /// One row per (station, epoch, satellite) visit of the SD pre-reduce EWL
        /// appender (@c network.sd_ewl.trace; SPEC_sd_ewl_prereduce §6): the elected
        /// (band1, band2) phase pair and its code channels, the MW arc outcome
        /// (@c status), the arc's ZD mean and lagged count, and, for a built row, the SD
        /// @f$z@f$ and its floored σ (three integer columns are appended when
        /// @c network.sd_ewl.fix_enable is set).  It shows, per satellite, which signal
        /// pair the detector holds an EWL arc on, which the run-end counters can only
        /// aggregate.  Log-only: the solve is identical with the trace armed.  Rows are
        /// buffered per station in @c StationAssembly::sd_ewl_trace and drained by PASS
        /// B's serial consume, so the file order does not depend on the thread count.
        std::ofstream sd_ewl_trace;
        const std::filesystem::path sd_ewl_trace_path;   ///< path of network_sd_ewl.csv
        /// One row per (station, satellite) of the Route-B integer decision's graph
        /// (increment 2a; @c network.sd_ewl.trace and @c network.sd_ewl.fix_enable): the
        /// elected network-common channel pair, the component reference station r0, the
        /// fractional residue and FFR of the DD it rounded, the resulting frame integer, the
        /// previous one, and a @c status naming the outcome.  The columns of the tree's parent, its link
        /// satellite, the DD and its sigma hold nothing (empty or 0), so the file does not show the whole
        /// arithmetic behind a fixed row; the run-end tallies aggregate the rejections.  Armed only with
        /// the integer path, so an increment-1 artifact set is unchanged.  Written in
        /// place from a serial seam, so no per-station buffering is needed.
        std::ofstream sd_ewl_ar_trace;
        const std::filesystem::path sd_ewl_ar_trace_path;   ///< path of network_sd_ewl_ar.csv
        /// Arc lifecycle trace (@c network.signal_roster): one row per
        /// (station, satellite, signal) transition, written through
        /// @ref writeArcLedgerRow from @c networkBuildSignalRoster (raw rows) and
        /// @c networkSignalRosterAudit (adm and carry rows).  Columns:
        /// @ref kArcLedgerHeader.  The complete edge record that the @c ARC event tier
        /// only samples.  Off by default (byte-identical when off: no file, no rows).
        std::ofstream arc_ledger_trace;
        const std::filesystem::path arc_ledger_trace_path;   ///< path of network_arc_ledger.csv
        /// Run-provenance manifest path (L15; network_run_manifest.json).
        /// writeRunManifestStartup() writes the startup record and
        /// writeRunManifestComplete() appends the end-of-run record; one member keeps
        /// both on the same file.
        const std::filesystem::path manifest_path;

        /// Config echoes written into every epoch-status row (L1); the L15 manifest
        /// also records the σ̂0 trigger.  Captured once in openAll().
        double es_sigma0_trigger_   = 0.0;
        double es_withhold_ceiling_ = 0.0;   ///< sigma0 withhold ceiling echoed into every epoch-status row (network.raim_withhold_sigma0)
        /// Whether the two product-referenced admission census columns are part of
        /// this run's epoch-status schema (L1; docs/record/SPEC_measurement_admission.md
        /// INC-3): true when network.adm_trace or network.adm_screen is set.  Captured
        /// in openAll() because @ref emitEpochStatus receives neither the config nor the
        /// run context.  The off contract is structural byte-identity: appending
        /// the columns unconditionally, as the redundancy and prefit censuses do, would
        /// change the artifact of every unarmed run and break the same-build A/B
        /// comparisons its §7 gates depend on.
        bool es_adm_columns_ = false;
        /// Whether the five prior-residual census columns are part of this run's
        /// epoch-status schema (L1; docs/record/SPEC_prior_residual_census.md): true when
        /// network.prior_residual_census is set.  Captured in openAll() for the same
        /// reason as @ref GnssProcessor::NetworkRunTraces::es_adm_columns_ "es_adm_columns_": the census's off contract is structural
        /// byte-identity and its §9.1 gate is a same-build A/B comparison of this file,
        /// so the columns must not appear on an unarmed run.
        bool es_prires_columns_ = false;

        /// Whether the three constraint-aware global-σ̂₀ columns are part of this run's
        /// epoch-status schema (L1; docs/record/SPEC_prior_residual_census.md §14): true when
        /// network.prior_residual_census and network.prior_residual_global_sigma0 are
        /// both set.  A separate flag rather than three more columns under the census's
        /// own arm (@ref es_prires_columns_), because the census's §9.1 gate is a
        /// same-build A/B of this file: a census-only run keeps the census-only schema
        /// byte for byte.
        bool es_s0g_columns_ = false;

        /// Whether the four within-epoch-tier observability columns (sigma0_first,
        /// n_we_refloat_sats, we_clk_move_max_m, we_clk_move_max_sat) are part of this
        /// run's epoch-status schema (L1 / R0; docs/record/SPEC_pivot_visibility_gauge_defect.md
        /// §5.07.5).  Present iff network.raim_within_epoch is armed after loading (the loader also
        /// enables the tier for raim_withhold_sigma0 > 0, for raim_we_code_iono and under service_mode).  This
        /// follows the adm/prires precedent (a run with the tier off keeps structural
        /// byte-identity), and the columns mean nothing without the tier (σ̂₀_first is
        /// that tier's own first-assess statistic).
        bool es_we_columns_ = false;
        /// Whether the station verdict's two columns (sv_suspect, sv_out) are part of this run's epoch-status schema:
        /// true when network.station_verdict is set, so an unarmed run's file is unchanged.
        bool es_sv_columns_ = false;

        /**
         * @brief Open every armed trace stream and write its header row (the
         *        runNetwork() startup trace-open scope, relocated unchanged).
         *
         * Creates @c log_dir_ first (the L15 manifest writer downstream relies on
         * this).  network_trace.csv and network_solution.csv always open; every other
         * stream opens only when its arming toggle is set.  An open failure leaves the stream closed, so
         * its writers do nothing, and logs a warning (none for the anchor-guard and the two level-innovation
         * traces).  Also captures the epoch-status schema flags (the es_*_columns_ members) and the L1 config
         * echoes.  The raw-slip PppUtils wavelength provider is not built here: it needs the LogManager, which
         * this unit does not hold, so the caller builds it after this call (networkSlipQcArmWavelengthProvider),
         * when the raw-slip trace or another raw-slip consumer is armed.
         *
         * @param config_        Full config (getter-level toggle reads; the parameter
         *                       keeps the name of the member it aliased so the
         *                       relocated body is textually unchanged).
         * @param nc             Network config section (trace_* toggles).
         * @param shc            SH-VTEC config (trace gate for the coefficient trace).
         * @param sh_model       Co-estimated SH model, or nullptr; sizes the T1a
         *                       health-trace per-degree header columns (with nullptr
         *                       the health trace is opened without a header).
         * @param cl_trace_armed Closed-loop consumer armed (opens closed_loop_trace.csv).
         * @param log            main_log logger for open-failure warnings.
         */
        void openAll(const GnssConfig& config_, const NetworkConfig& nc,
                     const GlobalVtecShConfig& shc,
                     const SphericalHarmonicIonosphere* sh_model,
                     bool cl_trace_armed,
                     const std::shared_ptr<spdlog::logger>& log);

        /**
         * @brief Write the one-shot station-roster CSV (network_stations.csv).
         *
         * A tiny static CSV of the stations that actually loaded (id, role, ECEF, and with
         * network.phase_families each receiver's tracking signals) so the pyviz worldmap
         * reflects the real run, not just the config.  The held-out closed-loop consumer (if
         * any) is listed with role "held_out".  Relocated from runNetwork(); the caller keeps
         * the @c nc.trace_stations gate.
         *
         * @param log_dir  The run's log directory.
         * @param stations Loaded network stations (name / datum role / ECEF).
         * @param held_out Held-out consumer station, or nullptr when closed-loop
         *                 is not armed.
         * @param log      main_log logger for the wrote/failed lines.
         */
        static void writeStationRoster(const std::filesystem::path& log_dir,
                                       const std::vector<NetStation>& stations,
                                       const StationConfig* held_out,
                                       const std::shared_ptr<spdlog::logger>& log);

        // ------------------------------------------------------------------
        // State-reading writers (decomposition INC-4), relocated once their
        // state lived in NetworkRunContext (knobs/counters) or arrived as
        // explicit values.  The relocated bodies are unchanged; those that
        // read former runNetwork() locals open with an alias block binding the
        // old names.  Writers added after INC-4 follow in this section.
        // ------------------------------------------------------------------

        /// @brief L15 startup run-provenance manifest record (JSONL, truncating open).
        /// No-op unless nc.write_run_manifest.
        /// @param config_      Full config (the record echoes its resolved settings and
        ///                     its config-extends chain).
        /// @param nc           Network config section (the manifest switch and echoed settings).
        /// @param knobs        The run's loaded knobs (the armed switches and levels echoed).
        /// @param config_path_ Path of the configuration file; recorded, and read for the hash of its bytes.
        /// @param n_stations   Number of stations the run loaded.
        /// @param n_threads    Worker thread count the run resolved.
        /// @param log          main_log logger for an open-failure warning.
        void writeRunManifestStartup(const GnssConfig& config_, const NetworkConfig& nc,
                                     const NetworkKnobs& knobs,
                                     const std::filesystem::path& config_path_,
                                     std::size_t n_stations, int n_threads,
                                     const std::shared_ptr<spdlog::logger>& log);

        /// @brief One extra manifest record (JSONL, appended after the startup record): the @c param_model at
        /// run start, and later the tables other subsystems append (parameters, contributions, responses, signals
        /// as planned, carry dispositions and sites).  No-op unless nc.write_run_manifest.
        /// @param nc    The network config (the manifest switch).
        /// @param json  One complete JSON object, without a trailing newline.
        void appendRunManifestRecord(const NetworkConfig& nc, const std::string& json);

        /// @brief L15 end-of-run manifest record (JSONL, appended, so a crashed run keeps
        /// the startup record).  No-op unless nc.write_run_manifest.
        /// @param nc      Network config section (the manifest switch).
        /// @param counters Run-scope counters; the emitted, skipped and withheld totals and the
        ///                roster and marker census fields are read.
        /// @param n_synced Number of synchronized epochs the run was given (fast-forwarded
        ///                 epochs included).
        /// @param loop_ms  Wall time from the estimator's configuration to the end of the epoch loop (ms).
        /// @param extra_member Optional JSON member ("key":{...}) written before
        ///        `loop_ms`; empty (the default) writes nothing, so the
        ///        record of a caller that passes none is unchanged.
        void writeRunManifestComplete(const NetworkConfig& nc,
                                      const NetworkServiceCounters& counters,
                                      std::size_t n_synced, double loop_ms,
                                      const std::string& extra_member = std::string());

        /// @brief Size-based rotation (P1) of the three unbounded service CSVs (network_trace,
        /// network_solution, network_service_health; a closed stream is skipped).  Call
        /// once per processed epoch, before the epoch's rows are written.  With
        /// network.trace_rotate_mb at 0 (the default) nothing is touched.
        /// @param nc  Network config section (trace_rotate_mb size threshold in MiB and
        ///            trace_rotate_keep, the number of rolled generations kept).
        /// @param log main_log logger for the rotation notice.
        void rotateServiceCsvs(const NetworkConfig& nc,
                               const std::shared_ptr<spdlog::logger>& log);

        /// @brief Operator health heartbeat row (RTB-6), written every nc.health_interval_s
        /// of content time while the stream is open and flushed after each row.
        /// Updates the heartbeat anchors inside @p counters (last_health_write_s and
        /// the P4(b) window anchors).
        /// @param t              Epoch time (week / tow of the row; also the content-time clock).
        /// @param nc             Network config section (health_interval_s, in s of content time).
        /// @param[in,out] counters Run-scope counters; the cumulative totals are read and the
        ///                       heartbeat anchors are advanced when a row is written.
        /// @param t_loop_begin   Steady-clock instant just before the estimator is configured (wall time base).
        /// @param ura_on         emit_ura is armed (with the next two, makes the sigma0 EWMA available).
        /// @param raim_on        RAIM is armed.
        /// @param pl_on          Phase leveling is armed.
        /// @param ura_sigma0_ewma Current sigma0 EWMA; written to the row only when all three
        ///                       flags above are set, otherwise the row carries -1.
        /// @param last_pivot     Constellation letter to the pivot satellite of the last emitted
        ///                       product (empty before the first emission).
        /// @param grade_metric_s Seconds of product time from the first emission to the quality
        ///                       ramp lift; negative (row carries -1) before the lift or when the
        ///                       ramp is off, 0 on a warm resume of a run whose ramp had lifted.
        void writeHealthRow(const GnssTime& t, const NetworkConfig& nc,
                            NetworkServiceCounters& counters,
                            const std::chrono::steady_clock::time_point& t_loop_begin,
                            bool ura_on, bool raim_on, bool pl_on,
                            double ura_sigma0_ewma,
                            const std::map<std::string, std::string>& last_pivot,
                            double grade_metric_s);

        /// @brief One network_epoch_status.csv row (L1; none with the trace off), and the live record's status note.
        /// @param t           Epoch time (week / tow of the row).
        /// @param disposition Short label of what became of the epoch (for example "emitted"
        ///                    or "sync_skip"); written verbatim, so it must contain no comma.
        /// @param r           The row's values; an unset optional is written as a blank field.
        void emitEpochStatus(const GnssTime& t, const char* disposition,
                             const EpochStatusRow& r);

        /**
         * @brief Write one consumer epoch's per-satellite rows to @ref cl_sat_trace
         *        (no-op when the stream is not open).
         *
         * Called from the emit/store seam immediately after
         * @c consumer->processEpoch, with the engine's own harvested buffer
         * (@c RealTimeEngine::consumerSatRows).  The epoch stamp is the producer's
         * @c se.time, the same stamp @c closed_loop_trace.csv uses for that consumer
         * epoch, so the two files join on (week, tow) with no tolerance.
         *
         * @param t    Epoch time stamped on every row.
         * @param rows The consumer's rows for this epoch (may be empty).
         * @return Rows written (0 when the stream is closed); the caller folds it
         *         into the run-end counters (invariant #4).
         */
        std::size_t writeConsumerSatRows(const GnssTime& t,
                                         const std::vector<ConsumerSatRow>& rows);

        /**
         * @brief Write one consumer epoch of the observe-mode integer search to
         *        @ref cl_ar_fix_trace and @ref cl_ar_epoch_trace (no-op when the streams are
         *        not open).
         *
         * Called from the emit/store seam right after @c consumer->processEpoch, with the
         * engine's own buffer (@c RealTimeEngine::arObserveEpoch) and the ENU errors of its two
         * positions against the harness's truth.  The stamp is the producer's @c se.time, the
         * one @c closed_loop_trace.csv uses, so the files join on (week, tow).  An epoch whose
         * search stage did not run (@c valid false) writes nothing; one whose stage ran writes
         * its epoch row (a gated epoch included, with the float position as its fix) and one
         * row per search row.
         *
         * @param t     Epoch time stamped on every row.
         * @param epoch The consumer's search output for this epoch.
         * @param err   ENU errors of the conditioned and the float position.
         * @return Fix rows written (0 when the streams are closed or the epoch has none).  The
         *         caller drops it: the run-end totals are the engine's own counters.
         */
        std::size_t writeConsumerArObserve(const GnssTime& t, const ArObserveEpoch& epoch,
                                           const ArEpochErrors& err);

        /**
         * @brief Write one arc transition row (no-op when off).
         *
         * @param t          Epoch time (week / tow of the row).
         * @param station    Station name.
         * @param sat        Satellite id.
         * @param signal     RINEX signal id of the arc.
         * @param from       State before the transition.
         * @param to         State after it.
         * @param generation The arc's generation after the transition.
         * @param gap_ep     Epochs missed (meaningful at a reentry and at a death).
         * @param reason     Death cause, or an empty string.
         * @param role       The roster's role for this signal, or an empty string.
         * @param side       Which lifecycle the @p from / @p to / @p generation /
         *                   @p gap_ep columns describe: "raw" or "adm",
         *                   or "carry" for a carry gap-prune death.
         * @param adm_state  The admitted state after this row.
         * @param adm_gap_ep Epochs the admitted side has missed as of this epoch;
         *                   -1 when the arc has never been admitted.
         */
        void writeArcLedgerRow(const GnssTime& t, const std::string& station,
                               const std::string& sat, const std::string& signal,
                               const char* from, const char* to, int generation,
                               int gap_ep, const char* reason, const char* role,
                               const char* side, const char* adm_state,
                               long long adm_gap_ep);

        /// @brief One network_events.csv row for a discrete QC action (L2; none when off), and the live record's note.
        /// Commas in @p detail become semicolons, so it stays one CSV field.
        /// @param t         Epoch time (week / tow of the row).
        /// @param tier      QC tier that acted (for example "GATE" or "D2_DENSE"); not sanitized.
        /// @param event     Event name within the tier; not sanitized.
        /// @param sat       Satellite id, or an empty string when not satellite specific.
        /// @param station   Station name, or an empty string when not station specific.
        /// @param statistic The decision statistic, when the event has one (blank when unset).
        /// @param threshold The threshold the statistic was tested against (blank when unset).
        /// @param action    What was done in response (for example "counted"); not sanitized.
        /// @param detail    Free-text detail; commas are replaced by semicolons.
        void emitEvent(const GnssTime& t, const char* tier, const char* event,
                       const std::string& sat, const std::string& station,
                       std::optional<double> statistic, std::optional<double> threshold,
                       const char* action, const std::string& detail);

        /**
         * @brief Write this epoch's variance-factor row for every group (M2 v2).
         *
         * One @c kCarryVceApplyHeader row per (family × constellation) known to
         * @p apply, written every emitted epoch the apply path stepped.  No-op when
         * the stream is closed (the apply path unarmed), so the call site needs no
         * second gate.
         *
         * @param t          epoch time (week/tow of the row).
         * @param apply      the factor engine (read-only).
         * @param hour_state caller-owned content-hour bucket; the stream is flushed
         *                   when it rolls.  Nothing else flushes this stream, and it
         *                   is the graded artifact, so the hourly flush limits
         *                   what a killed run can lose to one content hour.
         */
        void writeCarryVceApplyRows(const GnssTime& t,
                                    const NetworkCarryVceApply& apply,
                                    int& hour_state);

        /// @brief The @c EPOCH record of one estimability dump (no-op when the
        /// trace is off).  Fed from @c NetworkEstimator::dumpEstimabilitySpectrum's
        /// return value, so the row and the WARN line carry the same numbers by
        /// construction.  Takes primitives rather than the nested
        /// @c EstimabilityDump so this header does not need the estimator include,
        /// which pulls in Eigen.
        /// @param t           Epoch time (week of the row; the row's time of week is @p tow).
        /// @param tow         GPS time of week of the dump (s).
        /// @param n_shared    Dimension of the reduced shared normals.
        /// @param declared_dim Declared S-basis (datum) dimension for this epoch.
        /// @param ev_max      Largest eigenvalue of the reduced shared normals.
        /// @param cutoff      Absolute eigenvalue cutoff the gate applied (rank-gate tolerance
        ///                    times the larger of @p ev_max and 1).
        /// @param n_below     Number of directions with eigenvalue below @p cutoff.
        void writeEstimabilityEpochRow(const GnssTime& t, double tow, int n_shared,
                                       int declared_dim, double ev_max, double cutoff,
                                       int n_below);

        /// @brief One @c DIR record: a reported near-null direction's eigenvalue
        /// and its ≤5 heaviest spanning columns as (label, |component|) pairs, in the
        /// log line's order (no-op when the trace is off).
        /// @param t   Epoch time (week / tow of the row).
        /// @param ev  Eigenvalue of the direction.
        /// @param top Heaviest spanning columns as (column label, |component|), in the log
        ///            line's order; at most 8 are written and commas in a label become semicolons.
        void writeEstimabilityDirRow(const GnssTime& t, double ev,
                                     const std::vector<std::pair<std::string, double>>& top);

        /// @brief The single trailing @c RUN record with the run-wide rank-gate telemetry
        /// (no-op when the trace is off).  Written once at teardown, before
        /// @ref closeAll.
        /// @param counters Run-scope counters (gate evaluations, withhold split, emitted count,
        ///                 null-space observation range, heal attempts and heals).
        /// @param rank_gate_tol The resolved tolerance the run used
        ///                      (NetworkEstimator::rankGateTol); the calibration
        ///                      evidence cannot be read without the value it came from.
        void writeEstimabilityRunRow(const NetworkServiceCounters& counters,
                                     double rank_gate_tol);

        /// @brief Flag-rate empirical-α summary (B8; log lines and network_flag_rates.csv)
        /// and the L3 run-summary CSV.  The single knobs.trace_flag_rates gate covers
        /// both, so a run with it off writes neither.  @p fr_if_refgate is tier T1r, the
        /// IF-TD reference arm's flag rate, summed over the station detectors by the
        /// run-summary report (networkRunSummaryRunEnd) just before the call.
        /// @param config_        Full config (the per-tier k values behind each implied alpha).
        /// @param knobs          The run's knobs (the trace_flag_rates gate).
        /// @param counters       Run-scope counters (the per-tier flag rates, emitted, skipped
        ///                       and withheld totals, loop-epoch count and station-in-solve census).
        /// @param fr_if_refgate  Tier T1r tally (IF-TD reference arm), summed by the caller.
        /// @param n_synced       Number of synchronized epochs the run was given (fast-forwarded
        ///                       epochs included).
        /// @param n_stations     Roster size (stations loaded).
        /// @param n_threads      Worker thread count the run resolved.
        /// @param parallel_on    Whether the parallel stages ran.
        /// @param loop_ms        Wall time from the estimator's configuration to the end of the epoch
        ///                       loop (ms); the run summary divides it by the loop-epoch count.
        /// @param log            main_log logger for the summary lines and open-failure warnings.
        void writeFlagRateAndRunSummary(const GnssConfig& config_, const NetworkKnobs& knobs,
                                        const NetworkServiceCounters& counters,
                                        const FlagRate& fr_if_refgate,
                                        std::size_t n_synced, std::size_t n_stations,
                                        int n_threads, bool parallel_on, double loop_ms,
                                        const std::shared_ptr<spdlog::logger>& log);

        /// @brief Teardown close: the streams of the former inline close list, plus later
        /// members whose tails are graded artifacts and are flushed here rather than
        /// at scope exit.  The remaining streams close in the destructor.
        void closeAll();
    };

struct NetworkRun;

/**
 * @brief Writes the run manifest's startup record and logs the parameter model as armed.
 *
 * The parameter-model table also goes to the manifest.  Setup builder:
 * called once from Application::runNetwork, in the order
 * scripts/nom3_designs/EP4_design.md section 2 states.
 *
 * @param run The network run; fills run.traces (the manifest's startup records).
 * @param config_path_ The configuration file's path (Application::config_path_).
 */
void networkRunManifestStartup(NetworkRun& run, const std::filesystem::path& config_path_);

    /// @brief Run-scope counters of RunTraces, a base of NetworkServiceCounters (network/state/RunContext.hpp).
    struct RunTracesCounters {
    /// network.parallel_iono_traces: the station-epochs of the iono diagnostics' trace rows formed in parallel.
    long long n_iono_rows_parallel = 0;
        std::vector<int> sta_in_solve_ep;        ///< per consume epoch: stations that entered the arrowhead
        // ms_per_epoch_window anchors (P4(b)): wall ms and loop-epoch count as of the
        // previous health row, so each row reports the mean over its own window (the
        // operationally useful "is it slowing down now" signal), not a cumulative run mean
        // labelled "rolling".
        double health_win_ms_anchor     = 0.0;   ///< wall ms of the epoch loop as of the previous health row
        size_t health_win_epochs_anchor = 0;     ///< loop-epoch count as of the previous health row
        FlagRate fr_if_slip;    ///< tier T1: per (station,sat,pair) IF-phase sample, k=if_phase_td_k_mad
        // Tier T1r: per (station, epoch, constellation) family of n>=2 non-ref DDs, the IF-TD
        // reference arm.  Its action drains through sta_if_resets/refsat_reset and
        // increments nothing in T1, so without its own tier the table reads T1 flags=0 while
        // the arm drives acting refloats (§6.14.5 defect 1).  A separate tier on purpose:
        // the opportunity denominator differs (station-epoch-constellations, not per-sat
        // samples) and so does the threshold (hardened: max(k*s_eff, floor_frac*lambda_IF);
        // legacy: a bare physical floor), and merging it into T1 would hide that asymmetry
        // again.  Summed at run end from each station detector's RefGateCounters by the
        // run-summary report (networkRunSummaryRunEnd), which hands it to the writer.
        FlagRate fr_we_trigger; ///< tier T2: per warm within-epoch epoch, σ̂0_first > trig, k=sigma0_trigger
        FlagRate fr_raim_cell;  ///< tier T3: per (sat,station) standardized residual, k=raim_k
        FlagRate fr_raim_sat;   ///< tier T3c: per spiked sat (raim_rate_hygiene: per testable sat), >=min_sta, k=raim_k
        FlagRate fr_attrib;     ///< tier T4: per median-polish sat column, eff/σ̂0 > k and σ̂0 > trigger (B8/P1-4)
        FlagRate fr_attrib_arc; ///< tier T4: per median-polish arc interaction, inter/σ̂0 > k (the acting sub-path's criterion, before the persistence/maturity gates; without this line the tier reads 0 flags while it refloats arcs, §9.7.10)
        FlagRate fr_clk_model;  ///< tier T5: per sat clock-model NIS (own, !ext), k=clock_model_k
        FlagRate fr_clk_mon;    ///< tier T6: per sat clock-monitor abs/jump (own, !ext), absolute bounds
    };

} // namespace GnssProcessor
