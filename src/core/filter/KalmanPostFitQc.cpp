/**
 * @file KalmanPostFitQc.cpp
 * @brief The post-fit outlier screen of KalmanFilter::update: validatePostFitResiduals and
 *        its stages.
 *
 * validatePostFitResiduals is an ordered driver over named private stages that share one
 * working value, KalmanFilter::PostFitQcWork (include/filter/KalmanPostFitQc.hpp, which
 * lists the stages and the four exits).  Each stage opens with an alias block that binds
 * the names its code had as locals of the former single function to the work value, so
 * the bodies read as they did.  The responses the dispatch calls (ambiguity
 * reset, row exclusion, complete reset) are in KalmanOutlierResponse.cpp.
 *
 * The four coherent-offset pivot detectors of stage S3 are one function over the rows of
 * kalman::kPivotDetectors: detectPivotOffsets_ groups the rows once
 * per observable and runs each row of the table over its groups; testPivotGroup_ tests one
 * group (kalman::testCoherentOffset, then the row's options), reports it and responds.
 *
 * Every QC event of the screen and its responses increments one member of the
 * KalmanFilter's run-end counters (include/filter/KalmanQcCounters.hpp)
 * where it happens.
 */

#include "filter/KalmanFilter.hpp"
#include "filter/KalmanPostFitQc.hpp"     // PostFitQcWork
#include "filter/KalmanRowIdentity.hpp"   // splitBssdSatId, bandWavelengthForSat
#include "common/GnssIdentity.hpp"     // systemOfSat, systemName
#include "common/PppUtils.hpp"
#include "math/TimeUtils.hpp"             // continuousGpsSeconds
#include "slip/CycleSlipManager.hpp"      // MW tiebreak
#include "filter/AmbiguityResolverStages.hpp"   // isHeldDdVariance
#include <spdlog/spdlog.h>
#include <Eigen/Dense>
#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace GnssProcessor {

    using kalman::splitBssdSatId;
    using kalman::bandWavelengthForSat;
    using kalman::CoherentOffset;
    using kalman::PivotDetectorSpec;
    using kalman::PivotRowGroup;
    using kalman::PivotRowGroups;
    using kalman::kPivotDetectors;
    using kalman::kHandoverExcludeMadK;
    using kalman::kHandoverExcludeFloorM;
    using kalman::testCoherentOffset;
    using kalman::medianInPlace;

    // ===================================================================
    // The coherent-offset test (namespace kalman; declared in KalmanPostFitQc.hpp)
    // ===================================================================

    namespace kalman {

    double medianInPlace(std::vector<double>& v) {
        const size_t n = v.size();
        std::nth_element(v.begin(), v.begin() + n / 2, v.end());
        if (n % 2 != 0) return v[n / 2];
        const double upper = v[n / 2];
        std::nth_element(v.begin(), v.begin() + n / 2 - 1, v.end());
        return 0.5 * (v[n / 2 - 1] + upper);
    }

    CoherentOffset testCoherentOffset(const PivotDetectorSpec& spec, const PivotRowGroup& g) {
        // The four criteria in the order of the former four detector loops; each statistic
        // is the expression those loops used, so a group fires exactly when it did with
        // those loops.
        CoherentOffset t;
        t.n = g.indices.size();
        if (t.n < spec.min_rows) return t;
        if (spec.pooled && g.bands.size() < spec.min_bands) return t;
        t.frac = static_cast<double>(g.above) / static_cast<double>(t.n);
        if (t.frac < spec.above_fraction_min) return t;

        std::vector<double> r_copy = g.residuals;
        t.med = medianInPlace(r_copy);
        if (std::abs(t.med) < spec.median_floor_m) return t;

        // The MAD around the median: a coherent pivot disturbance typically gives
        // MAD/|med| <= 0.1, independent sub-cycle noise well above the cutoff.
        std::vector<double> abs_dev;
        abs_dev.reserve(g.residuals.size());
        for (double v : g.residuals) abs_dev.push_back(std::abs(v - t.med));
        t.mad = medianInPlace(abs_dev);
        t.mad_ratio = t.mad / std::abs(t.med);
        if (t.mad_ratio > spec.mad_ratio_max) return t;

        t.coherent = true;
        return t;
    }

    } // namespace kalman

    namespace {

    /**
     * @brief Exclude every row of a firing group from this rebuild pass, so the per-row
     *        dispatch does not pile false resets on it; after the handover the rows are
     *        re-formed against the new pivot.
     *
     * @param measurement The pass's measurement (exclusions added).
     * @param g           The firing group.
     */
    void excludeGroupRows(EpochMeasurement& measurement, const PivotRowGroup& g) {
        for (size_t row_idx : g.indices) {
            const auto& sat_id = measurement.satellite_ids[row_idx];
            const auto& sig_t  = measurement.signal_types[row_idx];
            const auto [prim, _piv] = splitBssdSatId(sat_id);
            measurement.excluded_measurements.insert(prim + "_" + sig_t);
        }
    }

    /**
     * @brief Join band names with commas for a report line.
     *
     * @param bands_set Bands in set order ("L1", "L2", ...).
     * @return "L1,L2"; empty for an empty set.
     */
    std::string joinBands(const std::set<std::string>& bands_set) {
        std::string bands_str;
        for (const auto& b : bands_set) {
            if (!bands_str.empty()) bands_str += ",";
            bands_str += b;
        }
        return bands_str;
    }

    } // anonymous namespace

    // ===================================================================
    // Post-fit residual validation: the driver
    // ===================================================================

    std::pair<bool, bool> KalmanFilter::validatePostFitResiduals(
        EpochMeasurement& measurement, Eigen::VectorXd& x, Eigen::MatrixXd& P) {

        // The post-fit outlier screen as an ordered list of stages over one working
        // value (include/filter/KalmanPostFitQc.hpp).  Four exits: E1 no rows; E2 a
        // group detector rejected rows (counted as a bad residual, and returns before
        // the complete-reset backstop); E3 the Huber pass queued R targets (not
        // counted, before the backstop); E4 the dispatch, the backstop and the clean
        // commit ran.
        PostFitQcWork w = beginPostFitQc_(measurement, x, P);              // S0
        // E1: nothing to screen.
        if (w.num_obs == 0) {
            w.klogger->warn("{}No observations for post-fit validation", w.epoch_prefix);
            return { false, false };
        }

        reportPostFitResiduals_(w);                                          // S1
        reportStatisticalQc_(w);                                             // S2

        // S3: the group detectors; both always run, and any rejection is E2.
        noteNamedPivotHandover_(w);                                          // S3n
        const bool pivot_offset  = detectPivotOffsets_(w);
        const bool nonpivot_slip = detectNonPivotSlips_(w);
        if (pivot_offset || nonpivot_slip) return finishGroupRejection_(w);  // E2

        if (queueHuberInflations_(w)) return finishHuberRebuild_(w);        // S4, E3

        selectGateRow_(w);                                                   // S5
        dispatchWorstRow_(w);                                                // S6
        completeResetBackstop_(w);                                           // S7
        logPostFitResult_(w);                                                // S8
        recordCleanCommit_(w);                                               // S9
        // E4.
        return { w.is_outlier_found, w.is_complete_reset };
    }

    // ===================================================================
    // S0  the pass's thresholds, row references and counts
    // ===================================================================

    KalmanFilter::PostFitQcWork KalmanFilter::beginPostFitQc_(
        EpochMeasurement& measurement, Eigen::VectorXd& x, Eigen::MatrixXd& P) {

        auto klogger = log_manager_.getLogger("kalman_filter");
        const std::string epoch_prefix;  // see KalmanFilter::update for rationale

        const double threshold = config_.getResidualThreshold();
        const double bad_meas_percent = config_.getBadMeasPercent();

        const Eigen::VectorXd& res  = measurement.residuals;
        const Eigen::MatrixXd& vres = measurement.residuals_covariance;
        const Eigen::VectorXd& sres = measurement.residuals_standardized;

        const size_t num_obs = static_cast<size_t>(res.size());


        // Pass-invariant denominator for the complete-reset fraction below: the
        // rows this epoch started with, i.e. the current usable rows plus every
        // row that earlier passes excluded.  At this point excluded_measurements
        // holds exactly the prior exclusions (this pass's dispatch has not run
        // yet), so the sum is the original count before any peeling.
        //
        // With the shrinking per-pass num_obs as the denominator, the reset
        // would trip after excluding only about p/(1+p) of the original set
        // (33 % at p = 0.5, not the configured 50 %), aborting a converging peel
        // and re-inflating the filter every epoch while a code outlier persists.
        const size_t total_obs_count =
            num_obs + measurement.excluded_measurements.size();

        const size_t meta_n = std::min({ num_obs, measurement.satellite_ids.size(), measurement.signal_types.size() });

        return PostFitQcWork{ measurement, x, P, klogger, epoch_prefix, threshold,
                              bad_meas_percent, res, vres, sres, num_obs,
                              total_obs_count, meta_n };
    }

    // ===================================================================
    // S1  the residual report: per-row table, worst row, summary line
    // ===================================================================

    void KalmanFilter::reportPostFitResiduals_(PostFitQcWork& w) {
        auto& measurement = w.measurement;
        auto& P = w.P;
        auto& klogger = w.klogger;
        const std::string& epoch_prefix = w.epoch_prefix;
        const double threshold = w.threshold;
        const double bad_meas_percent = w.bad_meas_percent;
        const Eigen::VectorXd& res = w.res;
        const Eigen::MatrixXd& vres = w.vres;
        const Eigen::VectorXd& sres = w.sres;
        const size_t num_obs = w.num_obs;
        const size_t meta_n = w.meta_n;

        // --- Per-measurement diagnostic log ---
        // Helper: emit the per-residual table at a given log level.
        auto logResidualTable = [&](spdlog::level::level_enum lvl) {
            for (size_t i = 0; i < meta_n; ++i) {
                const auto ei = static_cast<Eigen::Index>(i);
                const double var_i = (i < static_cast<size_t>(vres.rows()) && i < static_cast<size_t>(vres.cols()))
                    ? vres(ei, ei) : std::numeric_limits<double>::quiet_NaN();
                const double sigma_i = std::sqrt(std::max(var_i, 0.0));
                const double s_i = sres(ei);
                const double s_abs = std::abs(s_i);
                klogger->log(lvl,
                    "{}  res[{:02d}] {} {}: v={:+.4f} m, sigma={:.4f} m, s={:+.3f}, |s|={:.3f}, outlier={}",
                    epoch_prefix, static_cast<int>(i),
                    measurement.satellite_ids[i], measurement.signal_types[i],
                    res(ei), sigma_i, s_i, s_abs,
                    (std::isfinite(s_abs) && s_abs > threshold) ? "YES" : "no");
            }
        };

        klogger->debug("{}Post-fit residual check: n_obs={}, threshold={:.3f}, bad_count={}, bad_percent={:.3f}",
            epoch_prefix, num_obs, threshold, measurement.bad_residual_count, bad_meas_percent);

        if (meta_n != num_obs) {
            klogger->warn("{}Residual metadata size mismatch: res={}, sat_ids={}, sig_types={}. Logged {} entries.",
                epoch_prefix, num_obs, measurement.satellite_ids.size(), measurement.signal_types.size(), meta_n);
        }

        // --- Find worst residual ---
        const Eigen::VectorXd sres_abs = sres.cwiseAbs();
        size_t max_idx = 0;
        const double max_sres = sres_abs.maxCoeff(&max_idx);

        size_t num_over = 0;
        for (Eigen::Index i = 0; i < sres.size(); ++i)
            if (std::isfinite(std::abs(sres(i))) && std::abs(sres(i)) > threshold)
                ++num_over;

        // Per-row residual table.  Output gets strictly more concise as the
        // threshold rises:
        //   trace: full table every epoch
        //   debug: table only on outlier events
        //   info : none (the Residual summary line covers it)
        //   warn : none (pivot warnings and outlier-flagged warns only)
        if (klogger->should_log(spdlog::level::trace)) {
            logResidualTable(spdlog::level::trace);
        } else if (max_sres > threshold && klogger->should_log(spdlog::level::debug)) {
            logResidualTable(spdlog::level::debug);
        }

        // INFO when this pass commits cleanly (max_sres ≤ threshold), giving one
        // summary line per converged epoch; DEBUG when outliers will be handled,
        // since mid-rebuild summaries are diagnostic.  A pivot-slip escalation
        // carries its own warn-level message, so info here would be redundant.
        const auto residual_summary_level =
            (max_sres > threshold) ? spdlog::level::debug : spdlog::level::info;

        // RMS of the standardized residuals over finite entries, a one-number
        // check of the filter against its own covariance.  Because sres is
        // floored at R, a consistent filter gives RMS² near the mean
        // redundancy (below 1); values well above 1 mean the filter is
        // over-confident (R or P too tight), values far below it mean it is
        // over-conservative.
        double sum_sq = 0.0;
        std::size_t n_valid_sres = 0;
        for (Eigen::Index i = 0; i < sres.size(); ++i) {
            const double s = sres(i);
            if (std::isfinite(s)) {
                sum_sq += s * s;
                ++n_valid_sres;
            }
        }
        const double rms_sres = (n_valid_sres > 0)
            ? std::sqrt(sum_sq / static_cast<double>(n_valid_sres)) : 0.0;

        // Position σ from the predicted-state covariance diagonal.
        // ECEF position lives at state indices 0..2 by the
        // StateManager schema (see include/filter/StateKeySchema.hpp).
        // Reported in metres so users can eyeball convergence at a
        // glance from a single info line.
        const double sx = (P.rows() >= 3) ? std::sqrt(std::max(P(0, 0), 0.0)) : 0.0;
        const double sy = (P.rows() >= 3) ? std::sqrt(std::max(P(1, 1), 0.0)) : 0.0;
        const double sz = (P.rows() >= 3) ? std::sqrt(std::max(P(2, 2), 0.0)) : 0.0;

        klogger->log(residual_summary_level,
            "{}Residual summary: max|sres|={:.3f} at idx={}, RMS|sres|={:.3f}, "
            "over_threshold={}/{}, σ_pos=({:.3f}, {:.3f}, {:.3f}) m",
            epoch_prefix, max_sres, max_idx, rms_sres, num_over, num_obs, sx, sy, sz);

        w.max_idx = max_idx;
        w.max_sres = max_sres;
        w.residual_summary_level = residual_summary_level;
        w.sx = sx;
        w.sy = sy;
        w.sz = sz;
    }

    // ===================================================================
    // S2  the statistical report: variance factor, data snooping
    // ===================================================================

    void KalmanFilter::reportStatisticalQc_(PostFitQcWork& w) {
        auto& measurement = w.measurement;
        auto& klogger = w.klogger;
        const std::string& epoch_prefix = w.epoch_prefix;
        const Eigen::VectorXd& sres = w.sres;
        const size_t num_obs = w.num_obs;
        const spdlog::level::level_enum residual_summary_level = w.residual_summary_level;
        const double sx = w.sx;
        const double sy = w.sy;
        const double sz = w.sz;

        // --- Statistical QC reporting (item #9) ---------------------------
        // Diagnostics only; the propagated state and covariance are untouched.
        // The variance factor rescales a reporting copy of σ_pos
        // (σ_pos → formal·√σ̂₀²) and never feeds back into P.
        if (config_.enableVarianceFactor()) {
            const double vf = measurement.variance_factor;
            const double sf = (std::isfinite(vf) && vf > 0.0) ? std::sqrt(vf) : 1.0;
            klogger->log(residual_summary_level,
                "{}Variance factor: sigma0^2={:.3f}, dof={:.2f}, "
                "sigma_pos(scaled)=({:.3f}, {:.3f}, {:.3f}) m",
                epoch_prefix, vf, measurement.variance_dof,
                sx * sf, sy * sf, sz * sf);
        }
        if (config_.enableDataSnooping() &&
            measurement.residual_wtest.size() == sres.size() &&
            measurement.residual_redundancy.size() == sres.size()) {
            constexpr double kUncheckableRedundancy = 0.1;
            const double w_crit = config_.dataSnoopingCritical();
            size_t n_uncheckable = 0, n_flagged = 0;
            double max_w = 0.0;
            size_t max_w_idx = 0;
            for (Eigen::Index i = 0; i < measurement.residual_wtest.size(); ++i) {
                if (measurement.residual_redundancy(i) < kUncheckableRedundancy) {
                    ++n_uncheckable;
                    continue;
                }
                const double w_i = std::abs(measurement.residual_wtest(i));
                if (!std::isfinite(w_i)) continue;
                if (w_i > max_w) { max_w = w_i; max_w_idx = static_cast<size_t>(i); }
                if (w_i > w_crit) ++n_flagged;
            }
            const std::string w_sat = (max_w_idx < measurement.satellite_ids.size())
                ? measurement.satellite_ids[max_w_idx] : std::string("?");
            const std::string w_sig = (max_w_idx < measurement.signal_types.size())
                ? measurement.signal_types[max_w_idx] : std::string("?");
            klogger->log(residual_summary_level,
                "{}Data-snooping: max|w|={:.3f} ({} {}) vs w_crit={:.2f}, "
                "flagged={}, uncheckable={}/{}",
                epoch_prefix, max_w, w_sat, w_sig, w_crit,
                n_flagged, n_uncheckable, num_obs);
        }
    }

    // ===================================================================
    // S3  the coherent pivot-offset detectors (phase and code)
    // ===================================================================

    bool KalmanFilter::detectPivotOffsets_(PostFitQcWork& w) {
        // A BSSD pivot with a phase glitch (sub-cycle drift, multipath ringing, partial
        // reacquisition) or a code bias change (DCB drift, an ATX miscalibration, an SV
        // hardware glitch) offsets every SD residual that uses it by the same sign and
        // magnitude.  The per-row |sres| > threshold check would read those as N
        // independent outliers and peel them one by one, resetting each non-pivot
        // ambiguity and clearing the MW arc histories of satellites that did not slip.
        //
        // The four detectors are the rows of kPivotDetectors (KalmanPostFitQc.hpp, where
        // each row's parameters are explained), run in table order: phase per signal,
        // phase across bands, code per signal, code across bands.  Each tests every group
        // of its observable for the coherent-offset signature (testCoherentOffset).  A
        // firing group requests a forced pivot handover for the constellation, records the
        // satellites the handover must not elect, and excludes the group's rows from the
        // rebuild; the per-row dispatch is then skipped for this pass (exit E2), since the
        // pivot explains every outlier.  Grouping reads only the rows and their residuals,
        // which no detector writes, so the code rows are grouped up front with the phase
        // rows.
        const PivotRowGroups phase_rows = groupPivotRows_(w, ObsType::Phase);
        const PivotRowGroups code_rows  = groupPivotRows_(w, ObsType::Code);

        bool any_pivot_slip = false;
        for (const PivotDetectorSpec& spec : kPivotDetectors) {
            const PivotRowGroups& rows = (spec.obs_type == 'L') ? phase_rows : code_rows;
            if (spec.pooled) {
                for (const auto& [pivot_sat, g] : rows.pooled)
                    if (testPivotGroup_(w, spec, pivot_sat, std::string(), g)) any_pivot_slip = true;
            } else {
                for (const auto& [key, g] : rows.per_signal)
                    if (testPivotGroup_(w, spec, key.first, key.second, g)) any_pivot_slip = true;
            }
        }
        return any_pivot_slip;
    }

    std::string KalmanFilter::livePivotOf_(const std::string& cons) const {
        for (const auto& sat : state_manager_.getFrozenPivotSatellites())
            if (systemName(systemOfSat(sat)) == cons) return sat;
        return std::string();
    }

    bool KalmanFilter::coherentDefersToOldPivot_(const std::string& cons, const GnssTime& t) const {
        return config_.innovationIdentificationPivotHandover() && named_pivot_request_time_ == t
            && cons == named_pivot_request_cons_ && livePivotOf_(cons) != named_pivot_request_sat_
            && !innov_ident_used_;
    }

    void KalmanFilter::noteNamedPivotHandover_(const PostFitQcWork& w) {
        if (!config_.innovationIdentificationPivotHandover()) return;
        if (named_pivot_request_noted_ || !(named_pivot_request_time_ == w.measurement.time)) return;
        named_pivot_request_noted_ = true;
        const std::string now = livePivotOf_(named_pivot_request_cons_);
        if (now != named_pivot_request_sat_) {
            ++innov_ident_counters_.pivot_handed_over;
            w.klogger->warn("{}Innovation identification: named pivot {} of {} handed to {}", w.epoch_prefix,
                            named_pivot_request_sat_, named_pivot_request_cons_, now.empty() ? "none" : now);
        } else {
            ++innov_ident_counters_.pivot_no_partner;
            w.klogger->warn("{}Innovation identification: no satellite took the pivot {} of {} (re-zeroed in place); "
                            "the named pivot is left to the worst-row rule", w.epoch_prefix,
                            named_pivot_request_sat_, named_pivot_request_cons_);
        }
    }

    PivotRowGroups KalmanFilter::groupPivotRows_(const PostFitQcWork& w, ObsType obs_type) const {
        const auto& measurement = w.measurement;
        const double threshold = w.threshold;
        const Eigen::VectorXd& res = w.res;
        const Eigen::VectorXd& sres = w.sres;
        const size_t meta_n = w.meta_n;

        // Per-signal groups are keyed by (pivot, full RINEX-3 signal), so "L1W" and "L1C"
        // stay separate, matching the per-signal state granularity of uncombined PPP-RTK;
        // the pools are keyed by pivot across bands, and record the distinct bands (the
        // frequency axis, not the signals: two attributes on one carrier are not
        // independent evidence).
        PivotRowGroups rows;
        for (size_t i = 0; i < meta_n; ++i) {
            const auto& sat_id = measurement.satellite_ids[i];
            const auto& sig    = measurement.signal_types[i];
            if (sig.size() < 2 || obsTypeOf(sig) != obs_type) continue;
            // Code rows skip combined / iono-free pseudo-signals: their residual is not a
            // clean per-signal bias and the coherence test would mix scales.
            if (obs_type == ObsType::Code && isIonoFreePairLabel(sig)) continue;
            const auto [prim, pivot] = splitBssdSatId(sat_id);
            if (pivot.empty() || prim == pivot) continue;  // not a non-pivot SD row
            if (rowAtxSubstituted_(prim, pivot, sig)) continue;  // ATX-substituted: bias mimics slip
            const std::string band = sig.substr(0, 2);     // "L1", "L2", "L5": the cross-band gate axis only
            const double r  = res(static_cast<Eigen::Index>(i));
            const double sa = std::abs(sres(static_cast<Eigen::Index>(i)));
            const bool   ab = std::isfinite(sa) && sa > threshold;

            // Per-signal grouping (full RINEX code) for the per-band
            // detector below, matching the per-signal state granularity
            // of uncombined PPP-RTK.
            auto& g = rows.per_signal[{ pivot, sig }];
            g.indices.push_back(i);
            g.residuals.push_back(r);
            if (ab) ++g.above;

            auto& pp = rows.pooled[pivot];
            pp.indices.push_back(i);
            pp.residuals.push_back(r);
            if (ab) ++pp.above;
            pp.bands.insert(band);  // band, not signal: the independence axis
        }
        return rows;
    }

    bool KalmanFilter::rowAtxSubstituted_(const std::string& sat, const std::string& pivot_sat,
                                          const std::string& signal) const {
        // Exclude SD rows whose ATX correction is frequency-fallback-
        // substituted on either sat or pivot.  The substituted PCV adds a
        // small per-sat bias that, pooled across non-pivot rows in one band,
        // mimics a pivot slip (large median, tight MAD).  Because that bias
        // is structural rather than transient, without this gate "all"-mode
        // runs covering bands like GPS L5 flip-flop forever: every new pivot
        // reads as slipped.
        if (sat.empty() || pivot_sat.empty() || signal.empty()) return false;
        const System sys = systemOfSat(sat);
        if (sys == System::Unknown) return false;
        if (ppp_model_.wasAtxSubstituted(sat, signal, sys)) return true;
        if (ppp_model_.wasAtxSubstituted(pivot_sat, signal, sys)) return true;
        return false;
    }

    bool KalmanFilter::testPivotGroup_(PostFitQcWork& w, const PivotDetectorSpec& spec,
                                       const std::string& pivot_sat, const std::string& signal,
                                       const PivotRowGroup& g) {
        // Identify the constellation from the pivot's PRN prefix.  All
        // non-pivot rows in this group share the constellation by
        // construction (BSSD groups SD pairs within a constellation).
        const std::string cons      = systemName(systemOfSat(pivot_sat));
        // A pooled (cross-band) row skips a constellation whose handover is already
        // requested: its rows include those of the group that fired, and a second
        // warning would report the same physical event again.
        if (spec.pooled && requested_pivot_handovers_.count(cons)) return false;

        const CoherentOffset t = testCoherentOffset(spec, g);
        if (!t.coherent) return false;
        if (spec.wavelength_floor && belowPivotWavelengthFloor_(w, spec, pivot_sat, signal, t))
            return false;

        // After a named pivot was handed over (pivot-handover key) the detector waits for the identity's reset of
        // the old pivot (S6) instead of handing the pivot back (coherentDefersToOldPivot_).
        if (coherentDefersToOldPivot_(cons, w.measurement.time)) {
            if (!(named_pivot_defer_time_ == w.measurement.time)) {
                named_pivot_defer_time_ = w.measurement.time;
                ++innov_ident_counters_.pivot_coherent_deferred;
                w.klogger->warn("{}Innovation identification: coherent offset on the new pivot {} of {} (median "
                                "{:+.4f} m) after the named pivot {} was handed over: the old pivot's reset goes "
                                "first", w.epoch_prefix, pivot_sat, cons, t.med, named_pivot_request_sat_);
            }
            return false;
        }

        logPivotDetection_(w, spec, cons, pivot_sat, signal, g, t);

        // Request a pivot handover for this constellation.  Application
        // forwards it to PivotManager::requestForcedHandover after the KF
        // returns NeedsMeasurementRebuild; the next pass's
        // computeMeasurementUpdate triggers PivotManager's handover path,
        // which losslessly re-references all SD ambiguities, ionosphere
        // states and satellite biases to a new pivot.  Resetting every
        // non-pivot SD ambiguity in place would be wrong: the non-pivots are
        // stable, and only the pivot's observation drifted.
        if (config_.innovationIdentificationPivotHandover() && innov_ident_.valid && innov_ident_.clear
            && innov_ident_.sat == pivot_sat && innov_ident_time_ == w.measurement.time
            && !(named_pivot_coherent_time_ == w.measurement.time)) {
            named_pivot_coherent_time_ = w.measurement.time;   // the named pivot handed over by the backstop
            ++innov_ident_counters_.pivot_coherent_first;
        }
        requested_pivot_handovers_.insert(cons);
        recordHandoverExcludes_(w, g, t.med, t.mad, pivot_sat, cons);
        if (spec.reinflate_iono) recordIonoReinflate_(w, g, cons);
        excludeGroupRows(w.measurement, g);
        notePhaseEvent_(w, PostFitRule::CoherentPivot, true, pivot_sat, { signal },
                              fmt::format("median residual {:+.4f} m, MAD {:.4f} m, {} rows of {} left out for the pass",
                                          t.med, t.mad, g.indices.size(), cons));
        ++(qc_counters_.*spec.counter);
        return true;
    }

    bool KalmanFilter::belowPivotWavelengthFloor_(const PostFitQcWork& w,
                                                  const PivotDetectorSpec& spec,
                                                  const std::string& pivot_sat,
                                                  const std::string& signal,
                                                  const CoherentOffset& t) const {
        auto& klogger = w.klogger;
        const std::string& epoch_prefix = w.epoch_prefix;
        const double med = t.med;
        const double mad_ratio = t.mad_ratio;

        // Wavelength-fraction floor for the median.  A real cycle slip
        // is an integer number of carrier wavelengths; below ~λ/4 the
        // residual cannot be a slip, only sub-cycle bias (multipath,
        // PCV miscal, kinematic dynamics).  Config-tunable per the
        // GnssConfig::getPivotSlipMinCycles() docstring; 0 disables.
        const double cyc_floor_fraction = config_.getPivotSlipMinCycles();

        // The λ-fraction floor rejects sub-cycle medians as "bias, not
        // slip".  This detector requests a handover, not a per-row
        // reset, and re-referencing is the right response to any
        // coherent pivot disturbance: wind-up error, a half-cycle
        // ambiguity, pivot-only multipath and a hardware bias change all
        // show sub-cycle coherent SD residuals.  The floor is therefore
        // bypassed at or below the row's tight-cluster MAD ratio, where a
        // common pivot disturbance is the only plausible explanation across
        // several rows (the handover then fires even on a 1 cm median).
        // Looser clusters keep the floor as a hedge against
        // single-frequency atmospheric events.
        if (cyc_floor_fraction > 0.0 && mad_ratio > spec.tight_cluster_mad_ratio) {
            // The signal is the full code (e.g. "L1W"); the
            // wavelength is per-band, so strip the attribute.
            const std::string band_for_lambda = signal.substr(0, 2);
            const double lambda = bandWavelengthForSat(pivot_sat, band_for_lambda);
            if (lambda > 0.0) {
                const double abs_floor = cyc_floor_fraction * lambda;
                if (std::abs(med) < abs_floor) {
                    klogger->debug(
                        "{}Pivot-slip candidate suppressed by λ/{:.2f} floor "
                        "on {} {} signal: |med|={:.4f} m < floor={:.4f} m "
                        "(λ={:.4f} m, MAD/|med|={:.2f} > tight-cluster "
                        "threshold {:.2f})",
                        epoch_prefix, 1.0 / cyc_floor_fraction,
                        pivot_sat, signal, std::abs(med), abs_floor,
                        lambda, mad_ratio, spec.tight_cluster_mad_ratio);
                    return true;
                }
            }
        }
        return false;
    }

    std::string KalmanFilter::pivotSlipConfidence_(const PostFitQcWork& w,
                                                   const PivotRowGroup& g) const {
        const auto& measurement = w.measurement;

        // Temporal corroboration via the residual-history tracker.
        //
        // The spatial criteria also match genuine atmospheric events (storm
        // fronts, scintillation) that shift many satellites at once.  The
        // tracker adds a second axis, whether each row is anomalous against
        // its own history: among rows with at least warmup_n samples, it
        // counts the fraction with |z| > z_threshold.  When that fraction
        // reaches the tracker's fraction threshold the log reports HIGH
        // confidence; spatial evidence alone reports MEDIUM.
        //
        // The handover fires either way: the temporal signal is
        // diagnostic only.  Promoting it to a gate is a one-line change
        // here once the false-positive rate is known.
        std::string confidence_tag = "MEDIUM (spatial-only)";
        size_t temporal_total = 0, temporal_outliers = 0;
        if (residual_history_.isEnabled()) {
            for (size_t i = 0; i < g.indices.size(); ++i) {
                const size_t row_idx = g.indices[i];
                const auto& sat_id = measurement.satellite_ids[row_idx];
                const auto& sig    = measurement.signal_types[row_idx];
                const auto [prim, _piv] = splitBssdSatId(sat_id);
                const double r = g.residuals[i];
                const auto ev = residual_history_.evaluate(prim, sig, r);
                if (ev.warmed_up) {
                    ++temporal_total;
                    if (ev.is_outlier) ++temporal_outliers;
                }
            }
            if (temporal_total > 0) {
                const double temporal_frac =
                    static_cast<double>(temporal_outliers) / static_cast<double>(temporal_total);
                if (temporal_frac >= residual_history_.fractionThreshold()) {
                    confidence_tag = std::string("HIGH (temporal agrees: ")
                        + std::to_string(temporal_outliers) + "/"
                        + std::to_string(temporal_total) + " rows over z-threshold)";
                } else {
                    confidence_tag = std::string("MEDIUM (temporal disagrees: ")
                        + std::to_string(temporal_outliers) + "/"
                        + std::to_string(temporal_total) + " rows over z-threshold, "
                        + "below fraction threshold)";
                }
            } else {
                confidence_tag = "MEDIUM (temporal: no warmed-up rows yet)";
            }
        }
        return confidence_tag;
    }

    void KalmanFilter::logPivotDetection_(const PostFitQcWork& w, const PivotDetectorSpec& spec,
                                          const std::string& cons, const std::string& pivot_sat,
                                          const std::string& signal, const PivotRowGroup& g,
                                          const CoherentOffset& t) const {
        auto& klogger = w.klogger;
        const std::string& epoch_prefix = w.epoch_prefix;
        const size_t n = t.n;
        const double med = t.med;
        const double mad = t.mad;
        const double mad_ratio = t.mad_ratio;
        const double frac = t.frac;

        // One report line per row of the table: the observable and the grouping choose
        // it, and the phase per-signal line carries the temporal confidence tag.
        if (spec.obs_type == 'L' && !spec.pooled) {
            const std::string confidence_tag = pivotSlipConfidence_(w, g);
            klogger->warn(
                "{}PIVOT SLIP [{}] on {} {} {} signal: {}/{} SD residuals coherent "
                "(median={:+.4f} m, MAD={:.4f} m, MAD/|med|={:.2f}, threshold-pass fraction={:.2f}). "
                "Requesting forced pivot handover.",
                epoch_prefix, confidence_tag, cons, pivot_sat, signal,
                g.above, n, med, mad, mad_ratio, frac);
        } else if (spec.obs_type == 'L') {
            const auto& bands_set = g.bands;
            const std::string bands_str = joinBands(bands_set);
            klogger->warn(
                "{}PIVOT SLIP [cross-band] on {} {} ({} bands [{}]): {}/{} "
                "SD residuals coherent across bands (median={:+.4f} m, "
                "MAD={:.4f} m, MAD/|med|={:.2f}, threshold-pass fraction={:.2f}). "
                "Requesting forced pivot handover.",
                epoch_prefix, cons, pivot_sat, bands_set.size(), bands_str,
                g.above, n, med, mad, mad_ratio, frac);
        } else if (!spec.pooled) {
            klogger->warn(
                "{}PIVOT CODE DISTURBANCE on {} {} {} signal: {}/{} SD code "
                "residuals coherent (median={:+.4f} m, MAD={:.4f} m, "
                "MAD/|med|={:.2f}, threshold-pass fraction={:.2f}). "
                "Requesting forced pivot handover.",
                epoch_prefix, cons, pivot_sat, signal,
                g.above, n, med, mad, mad_ratio, frac);
        } else {
            const auto& bands_set = g.bands;
            const std::string bands_str = joinBands(bands_set);
            klogger->warn(
                "{}PIVOT CODE DISTURBANCE [cross-band] on {} {} ({} bands [{}]): "
                "{}/{} SD code residuals coherent (median={:+.4f} m, MAD={:.4f} m, "
                "MAD/|med|={:.2f}, threshold-pass fraction={:.2f}). "
                "Requesting forced pivot handover.",
                epoch_prefix, cons, pivot_sat, bands_set.size(), bands_str,
                g.above, n, med, mad, mad_ratio, frac);
        }
    }

    void KalmanFilter::recordHandoverExcludes_(const PostFitQcWork& w, const PivotRowGroup& grp,
                                               double med, double mad,
                                               const std::string& pivot_sat,
                                               const std::string& cons) {
        const auto& measurement = w.measurement;

        // Record the satellites a forced handover must not elect as the
        // new pivot for @p cons: the flagged @p pivot_sat itself, plus any
        // non-pivot row whose SD residual sits outside the coherent band
        // around @p med.  Such rows are co-disturbed or slipping
        // independently; electing one would re-anchor the SD frame on
        // another offset satellite and cause a further handover.  Keyed
        // per constellation; drained by takeRequestedPivotHandoverExcludeSats.
        auto& ex = pivot_handover_exclude_sats_[cons];
        ex.insert(pivot_sat);
        const double band = std::max(kHandoverExcludeMadK * mad,
                                     kHandoverExcludeFloorM);
        for (size_t k = 0; k < grp.indices.size(); ++k) {
            if (std::abs(grp.residuals[k] - med) <= band) continue;
            const auto [prim, _piv] =
                splitBssdSatId(measurement.satellite_ids[grp.indices[k]]);
            if (!prim.empty()) ex.insert(prim);
        }
    }

    void KalmanFilter::recordIonoReinflate_(const PostFitQcWork& w, const PivotRowGroup& grp,
                                            const std::string& cons) {
        const auto& measurement = w.measurement;

        // Record every non-pivot member of a firing group for post-handover
        // ionosphere / sat-bias re-inflation (code-detector path only; see
        // takeRequestedPivotHandoverIonoReinflateSats).  recordHandoverExcludes_
        // keeps only the pivot and the few deviators outside the coherent
        // band; this set also holds the coherent majority inside the band,
        // which are the satellites that absorbed the pivot's code bias.
        // Re-inflating them lets the post-handover frame re-estimate the
        // states that the lossless re-reference cannot correct.
        auto& reinf = pivot_handover_reinflate_sats_[cons];
        for (size_t k = 0; k < grp.indices.size(); ++k) {
            const auto [prim, _piv] =
                splitBssdSatId(measurement.satellite_ids[grp.indices[k]]);
            if (!prim.empty()) reinf.insert(prim);
        }
    }

    // ===================================================================
    // S3e the non-pivot multi-band slip detector
    // ===================================================================

    bool KalmanFilter::detectNonPivotSlips_(PostFitQcWork& w) {
        auto& measurement = w.measurement;
        auto& P = w.P;
        auto& klogger = w.klogger;
        const std::string& epoch_prefix = w.epoch_prefix;
        const double threshold = w.threshold;
        const Eigen::VectorXd& res = w.res;
        const Eigen::VectorXd& sres = w.sres;
        const size_t meta_n = w.meta_n;

        // Non-pivot multi-band cycle-slip detector.
        //
        // The cross-band pivot detector with its coherence axes rotated 90°:
        // one non-pivot satellite slipping on several bands at once gives
        // one satellite × many bands of same-sign anomalous residuals
        // against a clean pivot.  A real slip jumps the ambiguity by N
        // cycles on every band, so the SD residual is N·λ_band:
        // band-dependent in metres, band-independent in cycles.  That
        // integer-cycle consistency is the strongest discriminator from
        // atmospheric and multipath events, which scale with 1/f² in metres
        // (iono) or stay roughly constant in metres (tropo, multipath).
        //
        // Valuable as a GLONASS backstop, where the FDMA inter-channel WL
        // bias inflates the MW detector's MAD floor and costs sensitivity.
        //
        // On detection the satellite's ambiguities are marked for re-seed
        // and its rows are excluded from this pass.  No pivot handover is
        // requested, since the pivot is unaffected.
        bool any_nonpivot_slip = false;
        constexpr size_t MIN_NONPIVOT_BANDS = 2;
        constexpr double MIN_RESIDUAL_M     = 0.05;  // ~quarter L1 cycle
        constexpr double INT_CYCLE_TOL      = 0.30;
        constexpr int    MAX_SLIP_CYCLES    = 50;    // sanity cap

        struct NpvEntry {
            std::vector<size_t> indices;
            std::vector<double> residuals;
            std::set<std::string> bands;
            size_t above = 0;
            int    sign = 0;     // 0=mixed/empty, ±1 = consistent
        };
        std::map<std::string, NpvEntry> nonpivot_pools;

        for (size_t i = 0; i < meta_n; ++i) {
            const auto& sat_id = measurement.satellite_ids[i];
            const auto& sig    = measurement.signal_types[i];
            if (sig.size() < 2 || obsTypeOf(sig) != ObsType::Phase) continue;
            const auto [prim, pivot] = splitBssdSatId(sat_id);
            if (pivot.empty() || prim == pivot) continue;

            const double r  = res(static_cast<Eigen::Index>(i));
            const double sa = std::abs(sres(static_cast<Eigen::Index>(i)));
            const bool   ab = std::isfinite(sa) && sa > threshold;

            auto& e = nonpivot_pools[prim];
            e.indices.push_back(i);
            e.residuals.push_back(r);
            e.bands.insert(sig.substr(0, 2));
            if (ab) {
                ++e.above;
                // Sign tracking only over anomalous rows: noise-driven
                // sign flips on quiet rows shouldn't disqualify the sat.
                const int rs = (r > 0.0) ? +1 : (r < 0.0 ? -1 : 0);
                if (e.sign == 0 && rs != 0)        e.sign = rs;
                else if (rs != 0 && rs != e.sign)  e.sign = 0;  // mixed
            }
        }

        // Local PppUtils for wavelength lookup.  Default GLONASS slot
        // table is used (accurate to <0.5 MHz, fine for the 0.3-cycle
        // tolerance in the integer check below).
        PppUtils ppp_utils_local(log_manager_);

        const double amb_init_std = config_.getInitialStd().ambiguity;

        for (auto& [sat, e] : nonpivot_pools) {
            if (e.bands.size() < MIN_NONPIVOT_BANDS) continue;
            if (e.above       < MIN_NONPIVOT_BANDS) continue;
            if (e.sign == 0) continue;  // mixed signs → not a slip

            std::vector<double> abs_residuals;
            abs_residuals.reserve(e.residuals.size());
            for (double r : e.residuals) abs_residuals.push_back(std::abs(r));
            const double med_abs = medianInPlace(abs_residuals);
            if (med_abs < MIN_RESIDUAL_M) continue;

            // Integer-cycle consistency: each row's |residual| / λ_band
            // must round to the same non-zero integer with tolerance
            // INT_CYCLE_TOL.  This is what distinguishes a real cycle
            // slip from atmospheric / multipath events.
            const System sys = systemOfSat(sat);
            int   common_cycles    = 0;
            bool  first            = true;
            bool  integer_consistent = true;
            for (size_t k = 0; k < e.indices.size(); ++k) {
                const auto& sig_t = measurement.signal_types[e.indices[k]];
                const double lam = ppp_utils_local.getWavelength(sys, sig_t, sat);
                if (!(std::isfinite(lam) && lam > 0.0)) {
                    integer_consistent = false; break;
                }
                const double cyc = std::abs(e.residuals[k]) / lam;
                const int    ric = static_cast<int>(std::lround(cyc));
                if (ric == 0 || ric > MAX_SLIP_CYCLES
                 || std::abs(cyc - static_cast<double>(ric)) > INT_CYCLE_TOL) {
                    integer_consistent = false; break;
                }
                if (first) { common_cycles = ric; first = false; }
                else if (ric != common_cycles) {
                    integer_consistent = false; break;
                }
            }
            if (!integer_consistent) continue;

            const std::string bands_str = joinBands(e.bands);
            const std::string cons = systemName(systemOfSat(sat));

            klogger->warn(
                "{}NON-PIVOT SLIP on {} {} ({} bands [{}], sign={:+d}, "
                "N={} cycles, |median res|={:.4f} m, {}/{} rows above threshold). "
                "Resetting ambiguities for this satellite.",
                epoch_prefix, cons, sat, e.bands.size(), bands_str,
                e.sign, common_cycles, med_abs, e.above, e.indices.size());
            ++qc_counters_.nonpivot_multiband_slips;
            {
                std::vector<std::string> sigs;
                for (size_t row_idx : e.indices) sigs.push_back(measurement.signal_types[row_idx]);
                notePhaseEvent_(w, PostFitRule::NonPivotSlip, true, sat, sigs,
                                      fmt::format("{} cycles on {} bands, |median residual| {:.4f} m, {}/{} rows "
                                                  "over the threshold", common_cycles, e.bands.size(), med_abs,
                                                  e.above, e.indices.size()));
            }

            // Single-sat reset: mark each ambiguity for re-seed and
            // wipe its row/col cross-covariance with diagonal inflated
            // to the initial-ambiguity variance.  ensureRequiredStates
            // on the next rebuild pass will compute a fresh SD seed
            // against the (unchanged) pivot.
            for (size_t row_idx : e.indices) {
                const auto& sat_id = measurement.satellite_ids[row_idx];
                const auto& sig_t  = measurement.signal_types[row_idx];
                const auto [prim, _piv] = splitBssdSatId(sat_id);
                const std::string amb_key = prim + "_" + sig_t;
                measurement.excluded_measurements.insert(amb_key);

                const int amb_idx = state_manager_.getAmbiguityIndex(amb_key);
                if (amb_idx >= 0 && amb_idx < static_cast<int>(P.rows())) {
                    const auto ai = static_cast<Eigen::Index>(amb_idx);
                    P.row(ai).setZero();
                    P.col(ai).setZero();
                    P(ai, ai) = amb_init_std * amb_init_std;
                }
                state_manager_.markAmbiguityPendingReseed(amb_key);
            }
            // Record at satellite granularity only.  Every phase
            // ambiguity of the satellite was reset, which is the
            // satellite-wide signature reinflateResetSatStates keys on,
            // and it makes the callers' arc-clearing loops drop the whole
            // MW / TurboEdit history, all of which a multi-band
            // common-integer slip invalidates.  Without this entry the
            // reset is invisible to arc clearing, re-inflation and
            // smoother segmentation.
            last_reset_satellites_.push_back(sat);
            any_nonpivot_slip = true;
        }

        return any_nonpivot_slip;
    }

    // ===================================================================
    // E2  a group was rejected: rebuild
    // ===================================================================

    std::pair<bool, bool> KalmanFilter::finishGroupRejection_(PostFitQcWork& w) {
        auto& measurement = w.measurement;
        auto& klogger = w.klogger;
        const std::string& epoch_prefix = w.epoch_prefix;
        ++measurement.bad_residual_count;
        klogger->debug("{}Pivot slip handled. Measurement rebuild required.", epoch_prefix);
        klogger->debug("{}Post-fit residual check result: outlier_found={}, complete_reset={}",
            epoch_prefix, "true", "false");
        return { /*outlier_found=*/true, /*complete_reset=*/false };
    }

    // ===================================================================
    // S4  the Huber R-inflation pass
    // ===================================================================

    bool KalmanFilter::queueHuberInflations_(PostFitQcWork& w) {
        auto& measurement = w.measurement;
        auto& P = w.P;
        auto& klogger = w.klogger;
        const std::string& epoch_prefix = w.epoch_prefix;
        const Eigen::VectorXd& res = w.res;
        const Eigen::VectorXd& sres = w.sres;
        const size_t num_obs = w.num_obs;

        // --- Huber R-inflation pass (post-fit) ----------------------------
        // For sub-cycle phase rows whose post-fit |sres| exceeds the Huber
        // threshold, queue a target R(i,i) so the next rebuild pass downweights
        // the row until |sres| lands at that threshold, and set
        // outlier_found=true to trigger that pass.  Rows with |res| ≥ cyc_floor·λ
        // are cycle-slip territory and go to the reset dispatch instead.
        const double huber_k     = config_.getPhaseHuberSresThreshold();
        const double cyc_floor   = config_.getPivotSlipMinCycles();
        const bool   use_innov   = config_.enableHuberInnovation();
        const bool   huber_on    = config_.enableHuberRInflation();
        // Rebuild-loop exit tolerance.  The post-fit IRLS fixed point
        // is |sres| = k exactly, so a bare "|sres| <= k" test would
        // chase an asymptote; the gate below requires a pass's
        // relative R step to clear this tolerance before re-queuing.
        // The innovation scheme lands on k in one shot, so there the
        // gate only blocks a no-op floating-point re-trigger.
        constexpr double kHuberRConvergenceTol = 0.05;
        bool huber_triggered     = false;
        if (huber_on && huber_k > 0.0) {
            for (Eigen::Index i = 0; i < static_cast<Eigen::Index>(num_obs); ++i) {
                const auto& sig = measurement.signal_types[static_cast<size_t>(i)];
                if (obsTypeOf(sig) != ObsType::Phase) continue;
                if (isIonoFreePairLabel(sig)) continue;  // iono-free combos
                if (sig.size() < 2) continue;

                const auto& sat_id = measurement.satellite_ids[static_cast<size_t>(i)];
                const auto [prim, _hub_piv] = splitBssdSatId(sat_id);
                const std::string band_str = sig.substr(0, 2);
                const double lambda = bandWavelengthForSat(prim, band_str);
                if (!(lambda > 0.0)) continue;

                // Two R-inflation schemes, selected by
                // estimation.enable_huber_innovation:
                //
                //  - innovation one-shot: |s| = |v|/sqrt(HPHᵀ + R) is monotone
                //    in R, so the R landing |s| = k is closed-form,
                //    R_target = v²/k² − HPHᵀ, with HPHᵀ = (H·P⁻·Hᵀ)(i,i) the
                //    R-independent prior variance in that row.  One pass.
                //
                //  - post-fit IRLS: |sres| = |res|/sqrt(R), inflated by
                //    (|sres|/k)² per pass.  The post-fit residual drifts up as
                //    the row loses weight, so this converges to k only
                //    asymptotically and can overshoot first.
                double abs_res  = 0.0;
                double abs_sres = 0.0;
                double r_target = 0.0;
                if (use_innov) {
                    const double v = measurement.innovations(i);
                    abs_res = std::abs(v);
                    if (cyc_floor > 0.0 && abs_res >= cyc_floor * lambda) continue;
                    const double hph =
                        (measurement.H.row(i) * P).dot(measurement.H.row(i));
                    abs_sres = abs_res / std::sqrt(hph + R_(i, i));
                    if (abs_sres <= huber_k) continue;
                    r_target = (v * v) / (huber_k * huber_k) - hph;
                } else {
                    abs_res = std::abs(res(i));
                    if (cyc_floor > 0.0 && abs_res >= cyc_floor * lambda) continue;
                    abs_sres = std::abs(sres(i));
                    if (abs_sres <= huber_k) continue;
                    const double factor = (abs_sres / huber_k) * (abs_sres / huber_k);
                    r_target = R_(i, i) * factor;
                }

                const std::string key = prim + "|" + sig;
                auto it = pending_r_inflations_.find(key);
                const double r_existing = (it != pending_r_inflations_.end())
                                        ? it->second : R_(i, i);
                if (r_target > r_existing * (1.0 + kHuberRConvergenceTol)) {
                    pending_r_inflations_[key] = r_target;
                    huber_triggered = true;
                    ++qc_counters_.huber_rows_queued;
                    notePostFitScreen_(w, PostFitScreenAction::HuberInflated,
                                       use_innov ? "huber (innovation)" : "huber", prim, sig);
                    if (use_innov) {
                        klogger->info(
                            "{}Huber R-inflation (innovation one-shot) for {} {}: "
                            "|v|/sqrt(S)={:.2f} > k={:.1f}, |innov|={:.4f} m "
                            "(sub-cycle, λ={:.4f} m); R(i,i): {:.3e} → {:.3e} m²",
                            epoch_prefix, prim, sig, abs_sres, huber_k,
                            abs_res, lambda, R_(i, i), r_target);
                    } else {
                        klogger->info(
                            "{}Huber R-inflation queued for {} {}: |sres|={:.2f} > k={:.1f}, "
                            "|res|={:.4f} m (sub-cycle, λ={:.4f} m); R(i,i): {:.3e} → {:.3e} m²",
                            epoch_prefix, prim, sig, abs_sres, huber_k,
                            abs_res, lambda, R_(i, i), r_target);
                    }
                }
            }
        }

        return huber_triggered;
    }

    // ===================================================================
    // E3  Huber targets queued: rebuild
    // ===================================================================

    std::pair<bool, bool> KalmanFilter::finishHuberRebuild_(PostFitQcWork& w) {
        auto& klogger = w.klogger;
        const std::string& epoch_prefix = w.epoch_prefix;
        klogger->debug(
            "{}Huber R-inflation pass requesting measurement rebuild "
            "({} rows queued)",
            epoch_prefix, pending_r_inflations_.size());
        klogger->debug("{}Post-fit residual check result: outlier_found={}, complete_reset={}",
            epoch_prefix, "true", "false");
        return { /*outlier_found=*/true, /*complete_reset=*/false };
    }

    // ===================================================================
    // S5  the gate: sigma threshold or Baarda w-test
    // ===================================================================

    void KalmanFilter::selectGateRow_(PostFitQcWork& w) {
        auto& measurement = w.measurement;
        const Eigen::VectorXd& sres = w.sres;
        const double threshold = w.threshold;
        const size_t max_idx = w.max_idx;
        const double max_sres = w.max_sres;

        // --- Baarda data-snooping gate override ---------------------------
        // By default the gate fires on the fixed σ threshold (gate_* ≡ max_sres /
        // max_idx / threshold), so the dispatch below is byte-identical with
        // data-snooping off.
        //
        // When enabled, it fires on |wᵢ| > dataSnoopingCritical() over checkable
        // rows (redundancy ≥ kUncheckableRedundancy) and picks the worst such
        // row.  Low-redundancy rows are uncheckable: a blunder there is absorbed
        // into the estimate, so resetting its ambiguity would discard good
        // information.  The MW tiebreaker still works in the σ domain; when the
        // w-test catches something the σ cut missed, the tiebreaker collects no
        // candidates and the w-selected row is handled directly.
        double gate_stat = max_sres;
        size_t gate_idx  = max_idx;
        double gate_crit = threshold;
        if (config_.enableDataSnooping() &&
            measurement.residual_wtest.size() == sres.size() &&
            measurement.residual_redundancy.size() == sres.size()) {
            constexpr double kUncheckableRedundancy = 0.1;
            double max_w = -1.0;
            size_t max_w_idx = max_idx;
            for (Eigen::Index i = 0; i < measurement.residual_wtest.size(); ++i) {
                if (measurement.residual_redundancy(i) < kUncheckableRedundancy) continue;
                const double w_i = std::abs(measurement.residual_wtest(i));
                if (std::isfinite(w_i) && w_i > max_w) {
                    max_w = w_i;
                    max_w_idx = static_cast<size_t>(i);
                }
            }
            if (max_w >= 0.0) {
                gate_stat = max_w;
                gate_idx  = max_w_idx;
                gate_crit = config_.dataSnoopingCritical();
                w.gate_is_wtest = true;
            }
        }

        w.gate_stat = gate_stat;
        w.gate_idx = gate_idx;
        w.gate_crit = gate_crit;
    }

    // ===================================================================
    // S6  the dispatch of the gated row
    // ===================================================================

    void KalmanFilter::dispatchWorstRow_(PostFitQcWork& w) {
        auto& measurement = w.measurement;
        auto& klogger = w.klogger;
        const std::string& epoch_prefix = w.epoch_prefix;
        const double threshold = w.threshold;
        const Eigen::VectorXd& res = w.res;
        const Eigen::MatrixXd& vres = w.vres;
        const Eigen::VectorXd& sres = w.sres;
        const double max_sres = w.max_sres;
        const double gate_stat = w.gate_stat;
        const double gate_crit = w.gate_crit;
        bool& is_outlier_found = w.is_outlier_found;

        // --- Dispatch outlier handling ---
        if (gate_stat > gate_crit) {

            // (The per-row residual table for outlier diagnosis is
            // logged by reportPostFitResiduals_: at debug
            // level it is emitted when max_sres > threshold, at
            // info and warn it is not.  Setting the kalman_filter
            // level to debug shows the per-row context of an
            // outlier event.)

            if (w.gate_is_wtest) ++qc_counters_.snooping_rejections;

            // MW tiebreaker for competing phase outliers (chooseOutlierRow_).
            const size_t chosen_idx = chooseOutlierRow_(w);

            if (config_.innovationIdentification()
                && obsTypeOf(measurement.signal_types[chosen_idx]) == ObsType::Phase
                && resetInnovationNamedSatellite_(w)) {
                is_outlier_found = true;
                measurement.bad_residual_count++;
                return;
            }

            const std::string outlier_sat = measurement.satellite_ids[chosen_idx];
            const std::string outlier_sig = measurement.signal_types[chosen_idx];
            // Capture residual values by value before dispatch: handleCodeOutlier
            // shifts measurement.residuals* to drop the offending row, after which
            // sres/res(chosen_idx) refer to the row that sat at chosen_idx+1.
            const double outlier_sres     = sres(static_cast<Eigen::Index>(chosen_idx));
            const double outlier_sres_abs = std::abs(outlier_sres);
            const double outlier_res      = res(static_cast<Eigen::Index>(chosen_idx));
            const double sigma_max = std::sqrt(std::max(
                vres(static_cast<Eigen::Index>(chosen_idx),
                     static_cast<Eigen::Index>(chosen_idx)), 0.0));

            klogger->warn(
                "{}Max standardized residual for {} {}: |s|={:.3f} (s={:+.3f}, residual {:.3f} m, sigma {:.3f} m, idx {})",
                epoch_prefix, outlier_sat, outlier_sig,
                outlier_sres_abs, outlier_sres, outlier_res, sigma_max, chosen_idx);

            if (obsTypeOf(outlier_sig) == ObsType::Phase) {
                // The sub-cycle floor, the reset and the correlated rows on the
                // satellite's other phase signals (respondToPhaseOutlier_).
                respondToPhaseOutlier_(w, chosen_idx, outlier_sat, outlier_sig, outlier_res);
            } else {
                notePostFitScreen_(w, PostFitScreenAction::CodeExcluded, w.gate_is_wtest ? "w-test" : "worst-row",
                                   outlier_sat, outlier_sig);   // before the row leaves the pass
                handleCodeOutlier(measurement, outlier_sat, outlier_sig, chosen_idx, epoch_prefix);
                ++qc_counters_.code_rows_excluded;
            }

            is_outlier_found = true;
            measurement.bad_residual_count++;

            klogger->warn("{}Outlier flagged: idx={}, sat={}, sig={}, max_sres={:.3f} > threshold={:.3f}; bad_residual_count={}",
                epoch_prefix, chosen_idx, outlier_sat, outlier_sig,
                outlier_sres_abs,
                threshold, measurement.bad_residual_count);
        } else if (iterationActsUnprompted_(w) && resetInnovationNamedSatellite_(w)) {
            // A later pass's identity that is still significant acts without a post-fit row over the threshold:
            // the iteration goes on after any action until nothing is significant or the bound is reached.
            ++innov_ident_counters_.iter_acted_unprompted;
            is_outlier_found = true;
            measurement.bad_residual_count++;
        } else if (resetNamedUnprompted_(w)) {
            // The update took a large slip in without leaving a row over the threshold.
            is_outlier_found = true;
            measurement.bad_residual_count++;
        } else {
            klogger->debug("{}No outliers: max_sres={:.3f} <= threshold={:.3f}",
                epoch_prefix, max_sres, threshold);
        }
    }

    bool KalmanFilter::iterationActsUnprompted_(const PostFitQcWork& w) const {
        const GnssTime& t = w.measurement.time;
        if (!config_.innovationIdentificationIterate() || !(iter_epoch_time_ == t)) return false;
        if (pair_old_pivot_time_ == t && !pair_old_pivot_sat_.empty()) return true;   // the pending old pivot
        return iter_running_ && iter_step_ >= 2 && innov_ident_time_ == t && !innov_ident_used_
            && decideIdentityStep(innov_ident_) != IdentityStep::Quiet;
    }

    bool KalmanFilter::resetNamedUnprompted_(PostFitQcWork& w) {
        const double limit = config_.innovationIdentificationUnpromptedSlipM();
        if (!(limit > 0.0) || !(innov_ident_time_ == w.measurement.time) || innov_ident_used_) return false;
        InnovationIdentificationCounters& c = innov_ident_counters_;
        const std::string sat = innov_ident_.sat;
        UnpromptedEvidence evidence = unprompted_evidence_;
        evidence.pivot = !sat.empty() && livePivotOf_(systemName(systemOfSat(sat))) == sat;

        std::string what;   // for the default log
        bool reset = false;
        switch (decideUnpromptedReset(innov_ident_, evidence, limit)) {
        case UnpromptedReset::No:
            return false;
        case UnpromptedReset::Pivot:
            ++c.unprompted_pivot;
            what = "left in, the pivot";
            break;
        case UnpromptedReset::NoSize:
            ++c.unprompted_no_size;
            what = "left in, not on two frequencies";
            break;
        case UnpromptedReset::Held:
            ++c.unprompted_held;
            what = "left in, held";
            break;
        case UnpromptedReset::NoStep:
            ++c.unprompted_no_step;
            what = "left in, no residual before";
            break;
        case UnpromptedReset::SmallStep:
            ++c.unprompted_small_step;
            what = fmt::format("left in, step under {:.3f} m", limit);
            break;
        case UnpromptedReset::Small:
            ++c.unprompted_small;
            what = fmt::format("left in, slip under {:.3f} m", limit);
            break;
        case UnpromptedReset::NoSpare:
            ++c.unprompted_no_spare;
            what = "left in, none to spare";
            break;
        case UnpromptedReset::Reset:
            reset = resetInnovationNamedSatellite_(w);
            ++(reset ? c.unprompted_reset : c.unprompted_refused);
            what = reset ? "reset" : "left in, under the sub-cycle floor or without a row";
            break;
        }
        post_fit_events_.line(fmt::format("Innovation identification, no row over the limit: {} {}: {}", sat, what,
                                          unpromptedEvidenceText(evidence)));
        return reset;
    }

    void KalmanFilter::takeUnpromptedEvidence_(const EpochMeasurement& measurement, const Eigen::MatrixXd& P,
                                               const Eigen::MatrixXd& S_inv) {
        unprompted_evidence_ = UnpromptedEvidence{};
        if (!phase_residuals_.empty()) {
            const double back_s = TimeUtils::continuousGpsSeconds(measurement.time)
                                - TimeUtils::continuousGpsSeconds(phase_residuals_time_);
            if (back_s > phase_residuals_cadence_.gapToleranceS(0.0)) phase_residuals_.clear();   // not the epoch before
            phase_residuals_cadence_.observe(back_s);
        }
        if (!innov_ident_.clear) return;

        const std::string& sat = innov_ident_.sat;
        const std::vector<std::string>& ids  = measurement.satellite_ids;
        const std::vector<std::string>& sigs = measurement.signal_types;
        std::map<std::string, double> lambda;
        bool held = true;
        for (const auto& [sig, est] : innov_ident_.slip_m) {
            lambda[sig] = bandWavelengthForSat(sat, sig.substr(0, 2));
            held = held && ambiguityHeld_(sat, sig, P);
        }
        unprompted_evidence_.held   = held;
        unprompted_evidence_.slip_m = ionosphereFreeSlip(innov_ident_.slip_m, lambda);

        // The residuals of the epoch before, on this epoch's rows; none where the ambiguity restarts at this epoch,
        // which shows by its standard deviation: it has not left the initial one.
        Eigen::VectorXd before = residualsOnRows(phase_residuals_, ids, sigs);
        const double started_std = 0.5 * config_.getAmbiguityStd();
        for (Eigen::Index i = 0; i < before.size(); ++i) {
            if (!std::isfinite(before(i))) continue;
            const auto row = static_cast<size_t>(i);
            const int amb = state_manager_.getAmbiguityIndex(splitBssdSatId(ids[row]).first + "_" + sigs[row]);
            if (amb < 0 || P(amb, amb) >= started_std * started_std)
                before(i) = std::numeric_limits<double>::quiet_NaN();
        }
        unprompted_evidence_.before_m = ionosphereFreeSlip(satelliteSlip(sat, ids, sigs, before, S_inv), lambda);
        unprompted_evidence_.others   = otherSatellites(sat, ids, before);
    }

    // ===================================================================
    // S6a the MW tiebreak among near-equal phase outliers
    // ===================================================================

    size_t KalmanFilter::chooseOutlierRow_(PostFitQcWork& w) {
        auto& measurement = w.measurement;
        auto& klogger = w.klogger;
        const std::string& epoch_prefix = w.epoch_prefix;
        const double threshold = w.threshold;
        const Eigen::VectorXd& sres = w.sres;
        const size_t meta_n = w.meta_n;
        const size_t max_idx = w.max_idx;
        const double max_sres = w.max_sres;
        const size_t gate_idx = w.gate_idx;

        // --- MW tiebreaker for competing phase outliers ---
        // With several satellites in one constellation at near-equal |sres|
        // the raw maximum is an unreliable pick, so MW deviation scores
        // choose the one most likely to have slipped.
        //
        // chosen_idx starts at gate_idx (≡ max_idx unless data-snooping
        // reselected via the w-test).  The tiebreaker refines only among rows
        // the σ cut also flags, so a w-test-only hit keeps gate_idx.
        size_t chosen_idx = gate_idx;
        if (obsTypeOf(measurement.signal_types[max_idx]) == ObsType::Phase
            && cycle_slip_manager_) {

            // Ratio threshold: a competitor is "close" if its |sres|
            // is within 5% of the maximum.
            constexpr double kRatioThresh = 0.95;

            const auto [max_prim, max_ref] = splitBssdSatId(
                measurement.satellite_ids[max_idx]);
            const std::string max_cons = systemName(systemOfSat(max_prim));

            // Collect all phase-outlier indices for the same constellation
            // whose |sres| is close to the maximum.
            struct Candidate {
                size_t idx;
                std::string sat;   // primary satellite
                double sres_abs;
                double mw_score;
            };
            std::vector<Candidate> candidates;

            for (size_t i = 0; i < meta_n; ++i) {
                const auto& sig = measurement.signal_types[i];
                if (obsTypeOf(sig) != ObsType::Phase) continue;
                const double sa = std::abs(sres(static_cast<Eigen::Index>(i)));
                if (!std::isfinite(sa) || sa <= threshold) continue;
                if (sa < max_sres * kRatioThresh) continue;

                const auto [prim, ref] = splitBssdSatId(
                    measurement.satellite_ids[i]);
                if (systemName(systemOfSat(prim)) != max_cons) continue;

                // Deduplicate by satellite: one entry per satellite, the
                // first qualifying row in row order.
                bool found = false;
                for (auto& c : candidates) {
                    if (c.sat == prim) { found = true; break; }
                }
                if (!found) {
                    candidates.push_back({i, prim, sa, 0.0});
                }
            }

            if (candidates.size() > 1) {
                // Query MW scores (skip if the MW detector is disabled).
                if (const auto* mw = cycle_slip_manager_->mwDetector()) {
                    for (auto& c : candidates)
                        c.mw_score = mw->getWorstMwScore(c.sat);
                }

                // Pick the candidate with the highest MW score.
                auto best = std::max_element(candidates.begin(),
                    candidates.end(), [](const Candidate& a, const Candidate& b) {
                        return a.mw_score < b.mw_score;
                    });

                if (best != candidates.end() && best->mw_score > 0.0
                    && best->idx != max_idx) {
                    klogger->debug(
                        "{}MW tiebreaker: {} candidates within {:.0f}% of max "
                        "|sres|={:.3f}. Choosing {} (MW score={:.2f}) over {} "
                        "(MW score={:.2f})",
                        epoch_prefix, candidates.size(),
                        (1.0 - kRatioThresh) * 100.0, max_sres,
                        best->sat, best->mw_score,
                        candidates[0].sat == best->sat
                            ? candidates[1].sat : candidates[0].sat,
                        candidates[0].sat == best->sat
                            ? candidates[1].mw_score : candidates[0].mw_score);
                    chosen_idx = best->idx;
                    ++qc_counters_.mw_tiebreak_overrides;
                }
            }
        }

        return chosen_idx;
    }

    // ===================================================================
    // S6b the phase-row response: floor, reset, correlated rows
    // ===================================================================

    bool KalmanFilter::resetInnovationNamedSatellite_(PostFitQcWork& w) {
        auto& measurement = w.measurement;
        auto& klogger = w.klogger;
        const std::string& epoch_prefix = w.epoch_prefix;
        InnovationIdentificationCounters& c = innov_ident_counters_;
        if (pair_old_pivot_time_ == measurement.time && !pair_old_pivot_sat_.empty()) return resetPairOldPivot_(w);
        if (!innov_ident_.valid || !(innov_ident_time_ == measurement.time)) { ++c.today_unclear; return false; }
        if (innov_ident_used_) { ++c.today_used; return false; }
        // With the iteration key: a first candidate whose significant runner-up is separable from it is acted on
        // as a clear one; not separable, both are reset as a pair (resetIdentityPair_); the bound on the phase
        // rows ends the iteration.  Without the key, only a clear identity acts.
        const bool iterate = config_.innovationIdentificationIterate() && iter_epoch_time_ == measurement.time;
        if (!iterate) {
            if (!innov_ident_.clear) { ++c.today_unclear; return false; }
        } else {
            const IdentityStep step = decideIdentityStep(innov_ident_);
            if (step == IdentityStep::Quiet) { ++c.today_unclear; iter_running_ = false; return false; }
            if (step == IdentityStep::NotSeparable) return resetIdentityPair_(w);
            if (!iterationBoundAllows(iter_acted_cols_, innov_ident_.q, iter_phase_rows_)) {
                ++c.iter_end_bound;
                iter_running_ = false;
                klogger->warn("{}Innovation identification: iteration ends at the bound (acted columns {}, {} more "
                              "for {}, phase rows {}); left to the worst-row rule", epoch_prefix, iter_acted_cols_,
                              innov_ident_.q, innov_ident_.sat, iter_phase_rows_);
                return false;
            }
        }
        const std::string& sat = innov_ident_.sat;

        // The pivot of a between-satellite difference has no ambiguity state of its own to reset.  With the
        // pivot-handover key its response is a forced handover, under the same tests as a reset (below), once per
        // epoch; a pivot that no satellite took (noteNamedPivotHandover_) is left to today's rule.
        // With the key the pivot is read from the state's live pivot set (the filter's own measurement model
        // keeps no pivot map); without it, as before, from that map.
        const std::string cons = systemName(systemOfSat(sat));
        const bool handover_key = config_.innovationIdentificationPivotHandover();
        const auto& pivots = measurement_model_.getBssdPivotSatellites();
        const auto piv = pivots.find(cons);
        const bool is_pivot = handover_key ? livePivotOf_(cons) == sat
                                           : (piv != pivots.end() && piv->second == sat);
        const bool requested_now = handover_key && named_pivot_request_time_ == measurement.time;
        if (is_pivot && (!handover_key || requested_now)) {
            ++c.today_pivot;
            if (iterate) iter_running_ = false;
            return false;
        }

        // The sub-cycle floor, read on the hypothesis's own slip estimate (the post-fit rows of the
        // named satellite are diluted by the update and the softening).
        const double floor_frac = config_.getPivotSlipMinCycles();
        if (config_.enableSubcycleSlipSuppression() && floor_frac > 0.0) {
            std::map<std::string, double> lambda;
            for (const auto& [sig, est] : innov_ident_.slip_m)
                lambda[sig] = sig.size() >= 2 ? bandWavelengthForSat(sat, sig.substr(0, 2)) : 0.0;
            if (!identitySlipReachesFloor(innov_ident_, lambda, floor_frac)) {
                ++c.today_floor;
                if (iterate) iter_running_ = false;
                return false;
            }
        }

        // The phase rows of the named satellite: as primary ("sat-pivot"); for the pivot, as reference.
        std::vector<size_t> rows;
        for (size_t i = 0; i < measurement.satellite_ids.size(); ++i) {
            if (obsTypeOf(measurement.signal_types[i]) != ObsType::Phase) continue;
            const auto [prim, ref] = splitBssdSatId(measurement.satellite_ids[i]);
            if ((is_pivot ? ref : prim) == sat) rows.push_back(i);
        }
        if (rows.empty()) {
            ++c.today_no_rows;
            if (iterate) iter_running_ = false;
            return false;
        }

        std::string est_text;
        for (const auto& [sig, est] : innov_ident_.slip_m) est_text += fmt::format(" {} {:+.3f} m", sig, est);
        const char* cond_rel = innov_ident_.clear ? "<=" : ">";
        if (iterate)
            est_text += fmt::format("; iteration step {}, {}runner-up rho {:.3f}, p_mis {:.2e}", iter_step_,
                                    innov_ident_.clear ? "clear, " : "runner-up significant and separable, ",
                                    innov_ident_.runner_up_corr, innov_ident_.misident_prob);

        if (is_pivot) {
            klogger->warn("{}Innovation identification: named pivot {} of {} (T={:.1f} > {:.1f}, runner-up {} "
                          "T_cond={:.1f} {} {:.1f}; slip estimate{}): forced pivot handover requested instead of "
                          "the worst post-fit row",
                          epoch_prefix, sat, cons, innov_ident_.stat, innov_ident_.crit,
                          innov_ident_.runner_up.empty() ? "-" : innov_ident_.runner_up,
                          innov_ident_.runner_up_conditional, cond_rel, innov_ident_.runner_up_crit, est_text);
            requested_pivot_handovers_.insert(cons);
            pivot_handover_exclude_sats_[cons].insert(sat);
            notePhaseEvent_(w, PostFitRule::PivotHandover, true, sat, {},
                                  fmt::format("T {:.1f} > {:.1f}, runner-up {} T_cond {:.1f} {} {:.1f}; slip "
                                              "estimate{}", innov_ident_.stat, innov_ident_.crit,
                                              innov_ident_.runner_up.empty() ? "-" : innov_ident_.runner_up,
                                              innov_ident_.runner_up_conditional, cond_rel,
                                              innov_ident_.runner_up_crit, est_text));
            named_pivot_request_time_  = measurement.time;
            named_pivot_request_sat_   = sat;
            named_pivot_request_cons_  = cons;
            named_pivot_request_noted_ = false;
            ++c.pivot_handovers;
            if (iterate) iter_acted_ = true;
            return true;   // the identity stays unused: a later pass resets the old pivot
        }
        const bool old_pivot = requested_now && sat == named_pivot_request_sat_;
        if (old_pivot) {
            ++c.old_pivot_reset;
            klogger->warn("{}Innovation identification: old pivot {} of {} reset after its forced handover",
                          epoch_prefix, sat, cons);
        }
        klogger->warn("{}Innovation identification: post-fit action resets {} (T={:.1f} > {:.1f}, runner-up {} "
                      "T_cond={:.1f} {} {:.1f}; slip estimate{}) instead of the worst post-fit row",
                      epoch_prefix, sat, innov_ident_.stat, innov_ident_.crit,
                      innov_ident_.runner_up.empty() ? "-" : innov_ident_.runner_up,
                      innov_ident_.runner_up_conditional, cond_rel, innov_ident_.runner_up_crit, est_text);
        std::vector<std::string> reset_sigs;
        for (size_t i : rows) {
            handlePhaseOutlier(measurement, measurement.satellite_ids[i], measurement.signal_types[i], w.x, w.P,
                               epoch_prefix, ReseedRule::Identification);
            ++qc_counters_.phase_rows_reset;
            measurement.excluded_measurements.insert(sat + "_" + measurement.signal_types[i]);
            reset_sigs.push_back(measurement.signal_types[i]);
        }
        notePhaseEvent_(w, old_pivot ? PostFitRule::OldPivot : PostFitRule::Identification, true, sat, reset_sigs,
                              fmt::format("T {:.1f} > {:.1f}, runner-up {} T_cond {:.1f} {} {:.1f}; slip estimate{}",
                                          innov_ident_.stat, innov_ident_.crit,
                                          innov_ident_.runner_up.empty() ? "-" : innov_ident_.runner_up,
                                          innov_ident_.runner_up_conditional, cond_rel, innov_ident_.runner_up_crit,
                                          est_text));
        innov_ident_used_ = true;
        ++c.acted_named;
        if (iterate) {
            if (iter_step_ > 1)              ++c.iter_acted_later;
            else if (!innov_ident_.clear)    ++c.iter_acted_unclear;
            iter_acted_ = true;
            iter_acted_cols_ += innov_ident_.q;
        }
        return true;
    }

    bool KalmanFilter::resetIdentityPair_(PostFitQcWork& w) {
        auto& measurement = w.measurement;
        InnovationIdentificationCounters& c = innov_ident_counters_;
        const std::vector<std::string> cands = { innov_ident_.sat, innov_ident_.runner_up };
        const std::string detail = fmt::format(
            "{} T {:.1f} > {:.1f} and {} T_cond {:.1f} > {:.1f} not separable (rho {:.3f}, p_mis {:.2e} > {:.0e}; "
            "iteration step {})", innov_ident_.sat, innov_ident_.stat, innov_ident_.crit, innov_ident_.runner_up,
            innov_ident_.runner_up_conditional, innov_ident_.runner_up_crit, innov_ident_.runner_up_corr,
            innov_ident_.misident_prob, kInnovationIdentificationAlpha, iter_step_);
        // The bound on the phase rows covers the pair: both candidates' phase signals (a pivot has none).
        int q_pair = 0;
        for (const std::string& sat : cands) {
            if (sat.empty() || livePivotOf_(systemName(systemOfSat(sat))) == sat) continue;
            for (size_t i = 0; i < measurement.satellite_ids.size(); ++i)
                if (obsTypeOf(measurement.signal_types[i]) == ObsType::Phase
                    && splitBssdSatId(measurement.satellite_ids[i]).first == sat) ++q_pair;
        }
        if (!iterationBoundAllows(iter_acted_cols_, q_pair, iter_phase_rows_)) {
            ++c.iter_end_bound;
            iter_running_ = false;
            w.klogger->warn("{}Innovation identification: {}: iteration ends at the bound (acted columns {}, {} more "
                            "for the pair, phase rows {}); left to the worst-row rule", w.epoch_prefix, detail,
                            iter_acted_cols_, q_pair, iter_phase_rows_);
            return false;
        }
        long long rows_reset = 0;
        std::string handed;
        for (const std::string& sat : cands) {
            if (sat.empty()) continue;
            const std::string cons = systemName(systemOfSat(sat));
            if (livePivotOf_(cons) == sat) {
                // The pivot has no ambiguity of its own: the forced handover, both candidates barred from the
                // pivot, then its reset on a later pass (resetPairOldPivot_).  Once per epoch.
                if (named_pivot_request_time_ == measurement.time) continue;
                requested_pivot_handovers_.insert(cons);
                for (const std::string& other : cands)
                    if (!other.empty() && systemName(systemOfSat(other)) == cons)
                        pivot_handover_exclude_sats_[cons].insert(other);
                named_pivot_request_time_  = measurement.time;
                named_pivot_request_sat_   = sat;
                named_pivot_request_cons_  = cons;
                named_pivot_request_noted_ = false;
                pair_old_pivot_sat_  = sat;
                pair_old_pivot_time_ = measurement.time;
                ++c.pivot_handovers;
                ++c.iter_pair_pivot;
                handed = sat;
                notePhaseEvent_(w, PostFitRule::PivotHandover, true, sat, {}, detail);
                continue;
            }
            std::vector<std::string> sigs;
            for (size_t i = 0; i < measurement.satellite_ids.size(); ++i) {
                if (obsTypeOf(measurement.signal_types[i]) != ObsType::Phase) continue;
                if (splitBssdSatId(measurement.satellite_ids[i]).first != sat) continue;
                handlePhaseOutlier(measurement, measurement.satellite_ids[i], measurement.signal_types[i], w.x, w.P,
                                   w.epoch_prefix, ReseedRule::Identification);
                ++qc_counters_.phase_rows_reset;
                measurement.excluded_measurements.insert(sat + "_" + measurement.signal_types[i]);
                sigs.push_back(measurement.signal_types[i]);
            }
            rows_reset += static_cast<long long>(sigs.size());
            if (!sigs.empty()) notePhaseEvent_(w, PostFitRule::IdentificationPair, true, sat, sigs, detail);
        }
        // The iteration goes on: the next pass tests again with the pair's rows out through their reset.
        innov_ident_used_   = true;
        iter_acted_         = true;
        iter_not_separable_ = true;
        iter_acted_cols_   += static_cast<int>(rows_reset);
        ++c.iter_end_not_separable;
        c.iter_pair_resets += rows_reset;
        w.klogger->warn("{}Innovation identification: {}: pair reset, {} phase rows reset{}", w.epoch_prefix, detail,
                        rows_reset, handed.empty() ? std::string()
                                                   : "; forced pivot handover requested for " + handed
                                                     + ", its reset on a later pass");
        return rows_reset > 0 || !handed.empty();
    }

    bool KalmanFilter::resetPairOldPivot_(PostFitQcWork& w) {
        auto& measurement = w.measurement;
        InnovationIdentificationCounters& c = innov_ident_counters_;
        const std::string sat = pair_old_pivot_sat_;
        pair_old_pivot_sat_.clear();
        const std::string cons = systemName(systemOfSat(sat));
        if (livePivotOf_(cons) == sat) {   // no satellite took the pivot: the worst-row rule acts (held guard on)
            ++c.today_pivot;
            return false;
        }
        std::vector<std::string> sigs;
        for (size_t i = 0; i < measurement.satellite_ids.size(); ++i) {
            if (obsTypeOf(measurement.signal_types[i]) != ObsType::Phase) continue;
            if (splitBssdSatId(measurement.satellite_ids[i]).first != sat) continue;
            handlePhaseOutlier(measurement, measurement.satellite_ids[i], measurement.signal_types[i], w.x, w.P,
                               w.epoch_prefix, ReseedRule::Identification);
            ++qc_counters_.phase_rows_reset;
            measurement.excluded_measurements.insert(sat + "_" + measurement.signal_types[i]);
            sigs.push_back(measurement.signal_types[i]);
        }
        if (sigs.empty()) { ++c.today_no_rows; return false; }
        ++c.old_pivot_reset;
        c.iter_pair_resets += static_cast<long long>(sigs.size());
        notePhaseEvent_(w, PostFitRule::OldPivot, true, sat, sigs, "old pivot of a not-separable pair");
        w.klogger->warn("{}Innovation identification: old pivot {} of {} (not-separable pair) reset after its forced "
                        "handover", w.epoch_prefix, sat, cons);
        return true;
    }

    bool KalmanFilter::iterHeldGuardActive_(const GnssTime& t) const {
        return config_.innovationIdentificationIterate() && iter_epoch_time_ == t
            && (iter_acted_ || iter_not_separable_);
    }

    bool KalmanFilter::ambiguityHeld_(const std::string& prim, const std::string& sig,
                                      const Eigen::MatrixXd& P) const {
        const int idx = state_manager_.getAmbiguityIndex(prim + "_" + sig);
        if (idx < 0 || idx >= P.rows()) return false;
        // The census rule on the differences with every other ambiguity of the signal and constellation.
        const System sys = systemOfSat(prim);
        std::vector<std::pair<double, double>> partners;
        for (const auto& [key, j] : state_manager_.getAmbiguities()) {
            const auto us = key.find('_');
            if (us == std::string::npos || key.compare(us + 1, std::string::npos, sig) != 0) continue;
            const std::string other = key.substr(0, us);
            if (other == prim || systemOfSat(other) != sys || j >= static_cast<size_t>(P.rows())) continue;
            partners.emplace_back(P(j, j), P(idx, static_cast<Eigen::Index>(j)));
        }
        return isHeldByAnyPair(P(idx, idx), partners, config_.getArHoldVariance());
    }

    void KalmanFilter::respondToPhaseOutlier_(PostFitQcWork& w, size_t chosen_idx,
        const std::string& outlier_sat, const std::string& outlier_sig, double outlier_res) {
        auto& measurement = w.measurement;
        auto& x = w.x;
        auto& P = w.P;
        auto& klogger = w.klogger;
        const std::string& epoch_prefix = w.epoch_prefix;
        const double threshold = w.threshold;
        const Eigen::VectorXd& res = w.res;
        const Eigen::VectorXd& sres = w.sres;
        const size_t meta_n = w.meta_n;

        // λ-fraction floor on the raw phase residual (with sub-cycle slip
        // suppression enabled).  A real slip moves the observation by an
        // integer number of wavelengths, so anything below
        // cyc_floor_fraction × λ cannot be one, and an ambiguity reset
        // (variance inflation, loss of converged precision) is the wrong
        // response.  The row is still excluded from this rebuild: its
        // sub-cycle bias may be real (multipath, PCV miscalibration,
        // kinematic dynamics) and would pull position and clock if absorbed.
        //
        // Not applied to iono-free combinations ("L1C_L2W"-style): the
        // combined residual is not a clean multiple of any single λ, so
        // those rows still go through the reset.
        const double cyc_floor_fraction = config_.getPivotSlipMinCycles();
        const bool   subcycle_on        = config_.enableSubcycleSlipSuppression();
        const bool is_iono_free = isIonoFreePairLabel(outlier_sig);
        bool suppressed_by_floor = false;
        if (subcycle_on && cyc_floor_fraction > 0.0 && !is_iono_free && outlier_sig.size() >= 2) {
            const auto [prim_for_lambda, _] = splitBssdSatId(outlier_sat);
            const std::string band_str = outlier_sig.substr(0, 2);
            const double lambda = bandWavelengthForSat(prim_for_lambda, band_str);
            if (lambda > 0.0
                && std::abs(outlier_res) < cyc_floor_fraction * lambda) {
                klogger->info(
                    "{}Phase outlier suppressed by λ/{:.2f} floor on {} {}: "
                    "|res|={:.4f} m < floor={:.4f} m (λ={:.4f} m); "
                    "excluding row, ambiguity state preserved",
                    epoch_prefix, 1.0 / cyc_floor_fraction,
                    outlier_sat, outlier_sig,
                    std::abs(outlier_res),
                    cyc_floor_fraction * lambda, lambda);
                suppressed_by_floor = true;
                ++qc_counters_.phase_rows_floored;
            }
        }

        const auto [prim, ref] = splitBssdSatId(outlier_sat);
        const std::string prim_sat = prim;   // a lambda cannot capture a structured binding in C++17
        // With the iteration key, at an epoch where the identification acted or ended not separable, a held
        // ambiguity is not re-seeded from code: its row is only left out of the epoch's update.
        const bool held_guard = iterHeldGuardActive_(measurement.time);
        const auto leaveHeldOut = [&](const std::string& sig) {
            if (!held_guard || !ambiguityHeld_(prim_sat, sig, P)) return false;
            ++innov_ident_counters_.iter_held_left_out;
            klogger->warn("{}Innovation identification: held {} {} left out of the epoch instead of a code re-seed "
                          "by the worst-row rule (iteration step {})", epoch_prefix, prim_sat, sig, iter_step_);
            return true;
        };
        // One default-log event per row: the rule that acted, |s| against the threshold, the raw residual.
        const auto noteRow = [&](PostFitRule rule, bool reset, const std::string& sig, double s_abs, double r) {
            notePhaseEvent_(w, rule, reset, prim_sat, { sig },
                                  fmt::format("|s| {:.2f} > {:.2f}, residual {:+.4f} m", s_abs, threshold, r));
        };
        const double outlier_s = std::abs(sres(static_cast<Eigen::Index>(chosen_idx)));
        if (suppressed_by_floor) {
            noteRow(PostFitRule::Floor, false, outlier_sig, outlier_s, outlier_res);
        } else if (leaveHeldOut(outlier_sig)) {
            noteRow(PostFitRule::HeldLeftOut, false, outlier_sig, outlier_s, outlier_res);
        } else {
            handlePhaseOutlier(measurement, outlier_sat, outlier_sig, x, P, epoch_prefix);
            ++qc_counters_.phase_rows_reset;
            noteRow(PostFitRule::WorstRow, true, outlier_sig, outlier_s, outlier_res);
        }
        measurement.excluded_measurements.insert(prim + "_" + outlier_sig);

        // Check for correlated phase outliers on other frequencies
        // for the same satellite.  When a cycle slip affects an SD
        // pair, all phase signals for that satellite typically show
        // outliers with nearly equal |sres| and opposite signs.
        // Resetting only one frequency leaves the others wrong and
        // costs extra rebuild passes.
        //
        // The λ-floor applies here too: sub-cycle correlated
        // residuals are bias, not slip, on every band.
        for (size_t i = 0; i < meta_n; ++i) {
            if (i == chosen_idx) continue;
            const auto& co_sig = measurement.signal_types[i];
            if (obsTypeOf(co_sig) != ObsType::Phase) continue;
            if (measurement.satellite_ids[i] != outlier_sat) continue;
            const double co_abs = std::abs(sres(static_cast<Eigen::Index>(i)));
            if (!std::isfinite(co_abs) || co_abs <= threshold) continue;

            const double co_res = res(static_cast<Eigen::Index>(i));
            bool co_suppressed = false;
            if (subcycle_on && cyc_floor_fraction > 0.0
                && !isIonoFreePairLabel(co_sig)
                && co_sig.size() >= 2) {
                const std::string co_band = co_sig.substr(0, 2);
                const double co_lambda = bandWavelengthForSat(prim, co_band);
                if (co_lambda > 0.0
                    && std::abs(co_res) < cyc_floor_fraction * co_lambda) {
                    klogger->info(
                        "{}Correlated phase outlier suppressed by λ/{:.2f} floor "
                        "on {} {}: |res|={:.4f} m < floor={:.4f} m",
                        epoch_prefix, 1.0 / cyc_floor_fraction,
                        outlier_sat, co_sig, std::abs(co_res),
                        cyc_floor_fraction * co_lambda);
                    co_suppressed = true;
                    ++qc_counters_.phase_rows_floored;
                }
            }

            klogger->debug(
                "{}Correlated phase outlier on same satellite: {} {} "
                "|s|={:.3f}, {} alongside {} {}",
                epoch_prefix, outlier_sat, co_sig, co_abs,
                co_suppressed ? "excluding (floor)" : "resetting",
                outlier_sat, outlier_sig);

            if (co_suppressed) {
                noteRow(PostFitRule::Floor, false, co_sig, co_abs, co_res);
            } else if (leaveHeldOut(co_sig)) {
                noteRow(PostFitRule::HeldLeftOut, false, co_sig, co_abs, co_res);
            } else {
                handlePhaseOutlier(measurement, outlier_sat, co_sig, x, P, epoch_prefix);
                ++qc_counters_.phase_rows_reset;
                noteRow(PostFitRule::WorstRowCorrelated, true, co_sig, co_abs, co_res);
            }
            measurement.excluded_measurements.insert(prim + "_" + co_sig);
        }
    }

    // ===================================================================
    // S7  the complete-reset backstop
    // ===================================================================

    void KalmanFilter::completeResetBackstop_(PostFitQcWork& w) {
        auto& measurement = w.measurement;
        auto& P = w.P;
        auto& klogger = w.klogger;
        const std::string& epoch_prefix = w.epoch_prefix;
        const double bad_meas_percent = w.bad_meas_percent;
        const size_t total_obs_count = w.total_obs_count;
        bool& is_outlier_found = w.is_outlier_found;
        bool& is_complete_reset = w.is_complete_reset;

        // --- Complete reset if too many outliers accumulated ---
        // The denominator is the original measurement count before peeling (see
        // total_obs_count in beginPostFitQc_), so the backstop fires at the configured
        // bad-measurement fraction rather than aborting the peel early.
        if (measurement.bad_residual_count > static_cast<size_t>(bad_meas_percent * total_obs_count)) {
            klogger->warn("{}Resetting filter: too many outliers ({}/{}), limit={:.3f}*n={}",
                epoch_prefix, measurement.bad_residual_count, total_obs_count,
                bad_meas_percent, static_cast<size_t>(bad_meas_percent * total_obs_count));

            resetFilterCovariance(P, epoch_prefix);
            ++qc_counters_.complete_resets;
            if (config_.tracePostfitScreen()) {
                PostFitScreenRow row;
                row.sat = "*";
                row.action = PostFitScreenAction::CompleteReset;
                row.rule = fmt::format("backstop {}/{} > {:.3f}", measurement.bad_residual_count, total_obs_count,
                                       bad_meas_percent);
                row.sres = row.residual_m = row.sigma_m = std::numeric_limits<double>::quiet_NaN();
                postfit_screen_rows_.push_back(std::move(row));
            }

            is_outlier_found = true;
            is_complete_reset = true;
            measurement.bad_residual_count = 0;
        }
    }

    // ===================================================================
    // S8  the pass's verdict line
    // ===================================================================

    void KalmanFilter::logPostFitResult_(PostFitQcWork& w) {
        auto& klogger = w.klogger;
        const std::string& epoch_prefix = w.epoch_prefix;
        const bool is_outlier_found = w.is_outlier_found;
        const bool is_complete_reset = w.is_complete_reset;

        klogger->debug("{}Post-fit residual check result: outlier_found={}, complete_reset={}",
            epoch_prefix,
            is_outlier_found ? "true" : "false",
            is_complete_reset ? "true" : "false");
    }

    // ===================================================================
    // S9  the clean commit: residual history, stuck biases, digest
    // ===================================================================

    void KalmanFilter::recordCleanCommit_(PostFitQcWork& w) {
        auto& measurement = w.measurement;
        auto& klogger = w.klogger;
        const std::string& epoch_prefix = w.epoch_prefix;
        const Eigen::VectorXd& res = w.res;
        const size_t meta_n = w.meta_n;
        const bool is_outlier_found = w.is_outlier_found;
        const bool is_complete_reset = w.is_complete_reset;

        // Feed accepted residuals into the residual-history tracker, on
        // the clean-commit path only (no outlier detected, no complete
        // reset).  Excluded measurements are skipped because their
        // residuals were not applied to the state, so the EWMA
        // statistics describe only the rows that updated the state.
        if (residual_history_.isEnabled() && !is_outlier_found && !is_complete_reset) {
            for (size_t i = 0; i < meta_n; ++i) {
                const auto& sat_id = measurement.satellite_ids[i];
                const auto& sig    = measurement.signal_types[i];
                if (sat_id.empty() || sig.empty()) continue;
                const auto [prim, _piv] = splitBssdSatId(sat_id);
                const std::string excl_key = prim + "_" + sig;
                if (measurement.excluded_measurements.count(excl_key)) continue;
                const double r = res(static_cast<Eigen::Index>(i));
                if (!std::isfinite(r)) continue;
                residual_history_.record(prim, sig, r);
            }

            // Stuck-code-bias scan (queueStuckCodeBiasResets_).
            queueStuckCodeBiasResets_(w);


            // Emit the per-epoch residual-history digest at info
            // level alongside the per-pass "Residual summary" line
            // above: how many rows are tracked and warmed up, and the
            // median and largest σ across rows, without per-row trace
            // logs.
            const auto rh_summary = residual_history_.summarize();
            if (rh_summary.entry_count > 0) {
                klogger->info(
                    "{}ResidualHistory: tracking {} (sat,sig) entries "
                    "({} warmed up); σ across rows: median={:.4f} m, max={:.4f} m",
                    epoch_prefix, rh_summary.entry_count, rh_summary.warmed_up,
                    rh_summary.median_std, rh_summary.max_std);
            }
        }
    }

    // ===================================================================
    // S9a the stuck-code-bias scan
    // ===================================================================

    void KalmanFilter::queueStuckCodeBiasResets_(PostFitQcWork& w) {
        auto& klogger = w.klogger;
        const std::string& epoch_prefix = w.epoch_prefix;

        // --- Stuck-code-bias scan ----------------------------------
        // Queue resets (applied after the commit) for sat-bias states that
        // are either outlier-rejected for too many consecutive epochs (the
        // closed loop in which an over-converged bias keeps tripping the
        // gate on its own row) or whose post-fit EWMA mean has drifted past
        // the bias floor (the slow-drift case, in which the row survives but
        // the converged bias has moved away from the true value).
        //
        // BSSD pivots are skipped: PivotManager freezes their sat-bias at
        // (value 0, variance 0), and resetting it would break the SD frame.
        // A genuine pivot bias shows up as a coherent shift across the group
        // and belongs to the spatial pivot detectors instead.
        const auto& stuck_cfg = config_.getStuckCodeBiasConfig();
        if (stuck_cfg.enabled && config_.estimateSatBiases()) {
            const auto& pivots = state_manager_.getFrozenPivotSatellites();
            for (const auto& [key, _idx] : state_manager_.getSatBiasStates()) {
                const auto bar = key.find('|');
                if (bar == std::string::npos) continue;
                const std::string sat = key.substr(0, bar);
                const std::string sig = key.substr(bar + 1);

                if (pivots.count(sat)) continue;  // frozen pivot

                const auto ev = residual_history_.evaluateStuckBias(
                    sat, sig,
                    stuck_cfg.bias_floor_m,
                    stuck_cfg.min_streak);
                if (!ev.stuck) continue;

                // Queue (key, EWMA mean), applied post-commit in update().
                // The EWMA mean is the sign-consistent residual offset, a much
                // better re-seed than inflating variance and waiting for
                // innovations to pull the bias back (many epochs with a
                // converged P).  On the streak-only trigger (warmed_up false)
                // the mean is 0 and only variance inflates, so the filter
                // absorbs the next surviving innovation freely.
                pending_sat_bias_resets_[key] = ev.warmed_up ? ev.ewma_mean : 0.0;

                klogger->warn(
                    "{}Stuck code-bias detected on {} {}: "
                    "streak={}, EWMA mean={:+.4f} m (std={:.4f}, warmed_up={}); "
                    "queued reset (value+={:+.4f} m, variance -> cold start)",
                    epoch_prefix, sat, sig,
                    ev.streak, ev.ewma_mean, ev.ewma_std,
                    ev.warmed_up ? "yes" : "no",
                    ev.warmed_up ? ev.ewma_mean : 0.0);
            }
        }
    }

    // ===================================================================
    // The post-fit screen trace (filter.trace_postfit_screen): rows only, no estimate reads them
    // ===================================================================

    void KalmanFilter::notePostFitScreen_(const PostFitQcWork& w, PostFitScreenAction action, const std::string& rule,
                                          const std::string& sat, const std::string& sig) {
        if (!config_.tracePostfitScreen()) return;
        const std::string prim = splitBssdSatId(sat).first;
        PostFitScreenRow row;
        row.sat = prim;
        row.sig = sig;
        row.action = action;
        row.rule = rule;
        row.sres = row.residual_m = row.sigma_m = std::numeric_limits<double>::quiet_NaN();
        for (size_t i = 0; i < w.meta_n; ++i) {
            if (w.measurement.signal_types[i] != sig || splitBssdSatId(w.measurement.satellite_ids[i]).first != prim)
                continue;
            const auto ei = static_cast<Eigen::Index>(i);
            if (ei < w.sres.size()) row.sres = w.sres(ei);
            if (ei < w.res.size()) row.residual_m = w.res(ei);
            if (ei < w.vres.rows() && ei < w.vres.cols()) row.sigma_m = std::sqrt(std::max(w.vres(ei, ei), 0.0));
            break;
        }
        postfit_screen_rows_.push_back(std::move(row));
    }

    void KalmanFilter::notePhaseEvent_(const PostFitQcWork& w, PostFitRule rule, bool reset, const std::string& sat,
                                       const std::vector<std::string>& signals, const std::string& detail) {
        post_fit_events_.note(rule, reset, sat, signals, detail);
        if (!config_.tracePostfitScreen()) return;
        for (const std::string& sig : signals)
            notePostFitScreen_(w, reset ? PostFitScreenAction::PhaseReset : PostFitScreenAction::PhaseExcluded,
                               postFitRuleName(rule), sat, sig);
    }

} // namespace GnssProcessor
