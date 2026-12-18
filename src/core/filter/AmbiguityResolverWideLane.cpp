/**
 * @file AmbiguityResolverWideLane.cpp
 * @brief The wide-lane decision of the WL-constrained user resolver: stage S3 (@ref GnssProcessor::kWlcStages).
 *
 * @c decideWideLane_ gives one satellite pair its wide-lane integer, or none: from the Melbourne-Wubbena detector's map, or
 * from the float states, admitted by the code alone (@c admitFloatWideLane_) or by the code and the ionosphere-free phase
 * together (@c decideWlBranchOfPair_, whose decision table is @c decideWlBranch); a newcomer to a held set may have to
 * settle first (@c admitNewcomer_).  The rest of the file is what these forms share: the rounding and settle tests, the
 * receiver's scale, the persistence over time, and the run-end lines.
 */

#include "filter/AmbiguityResolver.hpp"
#include "common/EpochMeasurement.hpp"
#include "common/GnssIdentity.hpp"
#include "math/TimeUtils.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <vector>
#include <fmt/format.h>

namespace GnssProcessor {

// ===========================================================================
// Wide-lane decision by the code and the ionosphere-free phase
// ===========================================================================

WlBranchDecision decideWlBranch(double w, double sigma_w, double r0, double r1,
                                double sigma_n, double gap, double wl_max_frac,
                                const WlCodeForm& form) {
    WlBranchDecision out;
    if (!(std::isfinite(w) && std::isfinite(sigma_w))) {
        out.reason = WlBranchReason::NotFinite;
        return out;
    }
    const double d = w - std::round(w);
    out.cap_admits  = std::abs(d) + 3.0 * sigma_w <= wl_max_frac;
    if (form.by_rounding) {
        out.p_wrong     = wlRoundingFailureProbability(w, sigma_w * form.rounding_scale);
        out.rule_admits = wlCodeAdmitsByRounding(w, sigma_w * form.rounding_scale, form.rounding_alpha);
    } else {
        out.rule_admits = form.by_sigma ? wlCodeAdmitsBySigma(w, sigma_w, form.scale, form.alpha)
                                        : out.cap_admits;
    }
    out.code_admits = out.rule_admits || form.added;

    // Three integers within reach: the code cannot tell the neighbours apart.
    if (1.0 + std::abs(d) <= 3.0 * sigma_w) {
        out.reason = WlBranchReason::Reach;
        return out;
    }

    // Decisive means the phase sits within half a gap of an integer N_1 with the
    // three-sigma margin.  Both at once cannot happen for consistent fractions; for
    // inconsistent inputs the phase is read as decisive for neither.
    const double half_gap = 0.5 * gap;
    const bool dec0 = std::abs(r0) + 3.0 * sigma_n <= half_gap;
    const bool dec1 = std::abs(r1) + 3.0 * sigma_n <= half_gap;
    if (dec0 != dec1) out.phase = dec1 ? WlBranchChoice::W1 : WlBranchChoice::W0;

    if (out.code_admits) {
        // The code admits W0, so the neighbour is no candidate.  A phase that is
        // decisive for the neighbour contradicts the code: neither integer is taken.
        if (out.phase == WlBranchChoice::W1) {
            out.reason = WlBranchReason::Contradiction;
        } else {
            out.integer = WlBranchChoice::W0;
            out.reason  = WlBranchReason::Code;
        }
        return out;
    }

    // The code does not admit.  The neighbour is a candidate when the code cannot
    // exclude it.
    out.w1_candidate = 1.0 - std::abs(d) <= 3.0 * sigma_w;
    if (out.phase == WlBranchChoice::W0) {
        out.integer = WlBranchChoice::W0;
        out.reason  = WlBranchReason::PhaseW0;
    } else if (out.phase == WlBranchChoice::W1 && out.w1_candidate) {
        out.integer = WlBranchChoice::W1;
        out.reason  = WlBranchReason::PhaseW1;
    } else {
        out.reason = WlBranchReason::Undecided;
    }
    return out;
}

WlBranchPersistStep stepWlBranchPersistence(const std::optional<WlBranchRun>& entry,
                                            bool decisive, long integer,
                                            double now_s, double persist_s) {
    WlBranchPersistStep out;
    if (!decisive) return out;     // erased: not decisive for either integer

    const double since_last = entry ? now_s - entry->last_s : 0.0;
    const bool continues = entry && entry->integer == integer && since_last >= 0.0
                        && since_last <= std::max(persist_s, 1.0);
    out.keep = true;
    out.run.integer = integer;
    out.run.began_s = continues ? entry->began_s : now_s;
    out.run.last_s  = now_s;
    out.persisted_s = now_s - out.run.began_s;
    out.ripe          = out.persisted_s >= persist_s;
    return out;
}

const char* wlBranchReasonWord(WlBranchReason reason) {
    switch (reason) {
        case WlBranchReason::NotFinite:     return "nonfinite";
        case WlBranchReason::Reach:         return "reach";
        case WlBranchReason::Code:          return "code";
        case WlBranchReason::Contradiction: return "contradiction";
        case WlBranchReason::PhaseW0:       return "phase_w0";
        case WlBranchReason::PhaseW1:       return "phase_w1";
        case WlBranchReason::Undecided:     return "undecided";
        case WlBranchReason::Waiting:       return "waiting";
    }
    return "unknown";
}

namespace {
/// The word of a choice for the @c WLBRANCH line.
const char* wlBranchChoiceWord(WlBranchChoice c) {
    switch (c) {
        case WlBranchChoice::W0:   return "w0";
        case WlBranchChoice::W1:   return "w1";
        case WlBranchChoice::None: break;
    }
    return "none";
}

/// The settle test's words for the @c WLROUND line; none with wl_rounding_settle_test off.
std::string settleWords(bool armed, const WlSettleTest& t) {
    return armed ? fmt::format(" settle={:.2f} settle_n={} settled={}", t.max_stat, t.measured, t.refuse ? 0 : 1)
                 : std::string{};
}

/// The receiver's scale for the @c WLROUND line; nothing with wl_rounding_receiver_scale off.
std::string scaleWords(bool armed, const WlReceiverScale& s) {
    return armed ? fmt::format(" scale={:.4f}", s.scale) : std::string{};
}

/// A count of wide lanes for the run-end line: "satellite-epochs (satellites)".
std::string laneWords(const WlLaneCount& c) { return fmt::format("{} ({})", c.epochs, c.satellites.size()); }

/// The run-end clause on the refused searches repeated over the lanes of the rule in force.
std::string secondSearchWords(const WlSecondSearchCounters& c) {
    std::string tests;
    for (const auto& [test, n] : c.refused_by) tests += fmt::format("{}{} {}", tests.empty() ? " (the larger set refused by " : ", ", test, n);
    return fmt::format("; refused searches repeated over the lanes of the rule alone {}{}{}, {} passed: {} the first set, {} "
                       "with a satellite not yet held",
                       c.searches, tests, tests.empty() ? "" : ")", c.passed, c.first_set, c.added);
}
} // namespace

std::optional<AmbiguityResolver::WlcWideLane> AmbiguityResolver::decideWideLane_(
    const WlcGroup& g, const std::vector<DdPair>& pairs, const Eigen::VectorXd& x, const Eigen::MatrixXd& P,
    const std::map<std::string, int>& wl_ambiguities, WlcEpoch& ep) {

    const WlcSignal& hi   = g.signals[g.split.hi];
    const WlcSignal& lo   = g.signals[g.split.lo];
    const DdPair&    p_hi = pairs[hi.pair_idx];
    const DdPair&    p_lo = pairs[lo.pair_idx];
    if (ep.released.count(p_hi.sat_i) || ep.released.count(p_hi.sat_ref)) return std::nullopt;

    if (!config_.wl_from_float) {
        // WL key format is "SAT_SIG1_SIG2" where SIG1 is on the higher freq.
        // DD_WL = SD_WL(sat_i) - SD_WL(sat_ref)
        const auto it_i   = wl_ambiguities.find(p_hi.sat_i   + "_" + hi.signal + "_" + lo.signal);
        const auto it_ref = wl_ambiguities.find(p_hi.sat_ref + "_" + hi.signal + "_" + lo.signal);
        if (it_i == wl_ambiguities.end() || it_ref == wl_ambiguities.end()) return std::nullopt;
        return WlcWideLane{ it_i->second - it_ref->second, it_i->second, it_ref->second };
    }

    const FloatWidelane fw = floatWidelane_(p_hi, p_lo, hi.wavelength, lo.wavelength, x, P);
    WlcWideLane out;
    bool admitted = false;
    if (ep.branch_check) {
        // The code and the ionosphere-free phase decide together; the decision
        // table is decideWlBranch.
        admitted = decideWlBranchOfPair_(p_hi, p_lo, hi.wavelength, lo.wavelength, hi.freq, lo.freq,
                                         fw, x, P, ep.tow, ep.now_s, ep.branch, out.dd_wl, out.by_rule);
    } else {
        admitted = admitFloatWideLane_(p_hi, p_lo, hi.freq, lo.freq, fw, ep, out.by_rule);
        if (admitted) out.dd_wl = static_cast<int>(std::lround(fw.w));
    }
    admitted = admitNewcomer_(p_hi, p_lo, hi.freq, lo.freq, fw, admitted, ep);
    if (admitted && !out.by_rule && ep.branch_check) noteRoundingLane_(p_hi, p_lo, out.dd_wl, ep.now_s);
    if (ep.log_lines) {
        wlcLog_(ep)->info("WLFLOAT tow={:.1f} sat_i={} sat_ref={} sig_hi={} sig_lo={} "
                          "w={:.4f} sigma={:.4f} dd_wl={} admitted={}",
                          ep.tow, p_hi.sat_i, p_hi.sat_ref, hi.signal, lo.signal, fw.w, fw.sigma,
                          admitted ? static_cast<long>(out.dd_wl) : std::lround(fw.w), admitted ? 1 : 0);
    }
    if (!admitted) return std::nullopt;
    return out;
}

bool AmbiguityResolver::admitFloatWideLane_(const DdPair& p_hi, const DdPair& p_lo, double f1, double f2,
                                            const FloatWidelane& fw, const WlcEpoch& ep, bool& by_rule) {
    const bool   finite = std::isfinite(fw.w) && std::isfinite(fw.sigma);
    const double frac   = fw.w - std::round(fw.w);
    const bool   cap    = finite && std::abs(frac) + 3.0 * fw.sigma <= config_.wl_max_frac;
    WlSignalPairRule* const rule = wlSignalPairRule_(p_hi.sat_i, p_hi.signal, p_lo.signal, f1, f2);
    const bool by_rounding = config_.wl_admit_rounding_test && (!rule || rule->by_rounding);
    const bool adds        = by_rounding && config_.wl_rounding_adds;   // else the rounding form replaces the rule
    bool ok = cap;
    if (config_.wl_admit_sigma_test && finite && (!by_rounding || adds)) {
        ok = wlCodeAdmitsBySigma(fw.w, fw.sigma, config_.wl_sigma_scale, config_.gate_alpha);
        countWlForm_(ok, cap);
    }
    by_rule = ok || !adds;
    if (by_rounding && finite) {
        // The rounding form, held over the persistence time with one integer.
        const RoundingVerdict v = roundingVerdict_(p_hi, p_lo, fw, cap, ep.now_s);
        if (adds) {
            countRoundingBesideRule_(p_hi.sat_i, v, ok, false);
        } else {
            if (v.passes && !v.ripe) ++wl_rounding_counters_.waiting;
            if (v.ripe) {
                ++wl_rounding_counters_.admitted;
                if (!cap) ++wl_rounding_counters_.admitted_cap_refuses;
            }
        }
        ok = v.ripe || (adds && ok);
        if (ep.log_lines)
            wlcLog_(ep)->info("WLROUND tow={:.1f} sat_i={} sat_ref={} sig_hi={} sig_lo={} w={:.4f} sigma_w={:.4f} "
                              "p_wrong={:.3e} alpha={:.1e} code={} cap={} run={:.1f} ripe={}{}{} decision={} reason=plain",
                              ep.tow, p_hi.sat_i, p_hi.sat_ref, p_hi.signal, p_lo.signal, fw.w,
                              fw.sigma, v.p_wrong, config_.wl_rounding_alpha, v.odds ? "admit" : "refuse",
                              cap ? "admit" : "refuse", v.run_s, v.ripe ? 1 : 0,
                              settleWords(config_.wl_rounding_settle_test, v.settle),
                              scaleWords(wlReceiverScaleActive(), wl_receiver_scale_), ok ? "w0" : "none");
    }
    if (rule && ok) ++rule->admitted;
    return ok;
}

bool AmbiguityResolver::admitNewcomer_(const DdPair& p_hi, const DdPair& p_lo, double f1, double f2,
                                       const FloatWidelane& fw, bool admitted, const WlcEpoch& ep) {
    if (!wlNewcomerActive() || wlPhaseDecidable(f1, f2, config_.nl_sigma_floor_cyc)) return admitted;
    if (!(std::isfinite(fw.w) && std::isfinite(fw.sigma))) return admitted;

    const std::string run_key = p_hi.sat_i + "|" + p_hi.sat_ref + "|" + p_hi.signal + "|" + p_lo.signal;
    const std::optional<WlSettleTest> test = wideLaneSettled_(run_key, p_hi, p_lo, fw, ep.now_s);
    if (!admitted) return false;

    WlNewcomerCounters& c = wl_newcomer_counters_;
    const bool tested  = test && heldSatellites().size() >= 2;   // one satellite is no set
    const bool refused = tested && test->refuse;
    if (tested) ++c.tested;
    const auto seen = c.satellites.find(p_hi.sat_i);
    const bool at_last = !refused && seen != c.satellites.end() && !seen->second;   // the first admission after a refusal
    if (at_last) seen->second = true;
    if (refused) {
        ++c.refused;
        c.satellites.emplace(p_hi.sat_i, false);
    }
    if (ep.log_lines && (refused || at_last))
        wlcLog_(ep)->info("WLNEWCOMER tow={:.1f} sat_i={} sat_ref={} sig_hi={} sig_lo={} w={:.4f} sigma_w={:.4f} "
                          "settle={:.2f} settle_n={} decision={}",
                          ep.tow, p_hi.sat_i, p_hi.sat_ref, p_hi.signal, p_lo.signal, fw.w, fw.sigma,
                          test ? test->max_stat : 0.0, test ? test->measured : 0, refused ? "refuse" : "admit");
    return !refused;
}

bool AmbiguityResolver::decideWlBranchOfPair_(
    const DdPair& p_hi, const DdPair& p_lo, double lam1, double lam2, double f1, double f2,
    const FloatWidelane& fw, const Eigen::VectorXd& x, const Eigen::MatrixXd& P,
    double tow, double now_s, WlBranchEpoch& epoch, int& dd_wl, bool& by_rule) {

    const double nan = std::numeric_limits<double>::quiet_NaN();
    const long   w0  = std::isfinite(fw.w) ? std::lround(fw.w) : 0L;
    const long   w1  = w0 + ((fw.w - std::round(fw.w)) >= 0.0 ? 1L : -1L);

    // The N_1 float of the iono-free row for each candidate integer.  The row is
    // always the iono-free one here: it does not see the slant ionosphere, so the
    // phase it reports is the one the code bias states leave undetermined.
    double r0 = nan, r1 = nan, sigma_n = nan, gap = 0.0;
    if (f1 > f2 && std::isfinite(fw.w)) {
        const NlRowCoefficients row = nlRowCoefficients(f1, f2, lam1, lam2, true);
        const int idx[4] = { p_hi.state_idx_i, p_hi.state_idx_ref,
                             p_lo.state_idx_i, p_lo.state_idx_ref };
        const double g[4] = { row.t_1, -row.t_1, row.t_2, -row.t_2 };
        double base = 0.0, var = 0.0;
        for (int a = 0; a < 4; ++a) {
            base += g[a] * x(idx[a]);
            for (int b = 0; b < 4; ++b) var += g[a] * g[b] * P(idx[a], idx[b]);
        }
        const double n0 = base + row.shift * static_cast<double>(w0);
        const double n1 = base + row.shift * static_cast<double>(w1);
        r0 = n0 - std::round(n0);
        r1 = n1 - std::round(n1);
        const double floor_cyc = config_.nl_sigma_floor_cyc;
        if (var >= 0.0) sigma_n = std::sqrt(var + floor_cyc * floor_cyc);
        gap = std::abs(row.shift - std::round(row.shift));
    }

    WlCodeForm form{ config_.wl_admit_sigma_test, config_.wl_sigma_scale, config_.gate_alpha };
    WlSignalPairRule* const rule = wlSignalPairRule_(p_hi.sat_i, p_hi.signal, p_lo.signal, f1, f2);
    const bool by_rounding = config_.wl_admit_rounding_test && (!rule || rule->by_rounding);
    const bool adds        = by_rounding && config_.wl_rounding_adds;   // else the rounding form replaces the rule
    const bool finite      = std::isfinite(fw.w) && std::isfinite(fw.sigma);

    // The rounding form: its verdict must have held for the persistence time with one integer.
    RoundingVerdict rounding;
    if (by_rounding && finite) {
        const bool cap = std::abs(fw.w - std::round(fw.w)) + 3.0 * fw.sigma <= config_.wl_max_frac;
        rounding = roundingVerdict_(p_hi, p_lo, fw, cap, now_s);
    }
    form.by_rounding    = by_rounding && !adds;
    form.rounding_alpha = config_.wl_rounding_alpha;
    form.rounding_scale = wl_receiver_scale_.factor();
    form.added          = adds && rounding.ripe;
    WlBranchDecision dec = decideWlBranch(fw.w, fw.sigma, r0, r1, sigma_n, gap,
                                          config_.wl_max_frac, form);
    if (form.by_sigma && !form.by_rounding && finite)
        countWlForm_(dec.rule_admits, dec.cap_admits);
    if (adds && finite)
        countRoundingBesideRule_(p_hi.sat_i, rounding, dec.rule_admits, dec.reason == WlBranchReason::Contradiction);

    // The phase's integer must have been decisive for the persistence time before a
    // decision by the phase, or a contradiction, takes effect.
    const std::string run_key = p_hi.sat_i + "|" + p_hi.sat_ref + "|" + p_hi.signal + "|"
                              + p_lo.signal;

    // In the rule's place, the rounding form's verdict must have held before the code admits alone (row Code).
    if (form.by_rounding && finite) {
        if (dec.reason == WlBranchReason::Code) {
            if (rounding.ripe) {
                ++wl_rounding_counters_.admitted;
                if (!dec.cap_admits) ++wl_rounding_counters_.admitted_cap_refuses;
            } else if (rounding.settle.refuse) {
                // The code does not admit an unsettled float, so W0 is the phase's to decide, as where the odds refuse.
                // A persisted contradiction between the odds and the phase stays an event either way.
                const bool by_phase = dec.phase == WlBranchChoice::W0;
                dec.integer = by_phase ? WlBranchChoice::W0 : WlBranchChoice::None;
                dec.reason  = by_phase ? WlBranchReason::PhaseW0 : WlBranchReason::Undecided;
            } else {
                dec.integer = WlBranchChoice::None;
                dec.reason  = WlBranchReason::Waiting;
                ++wl_rounding_counters_.waiting;
            }
        }
    }
    if (rule && dec.reason == WlBranchReason::Code) ++rule->admitted;
    std::optional<WlBranchRun> run;
    if (const auto it = wl_branch_runs_.find(run_key); it != wl_branch_runs_.end())
        run = it->second;
    const bool decisive_phase = dec.phase != WlBranchChoice::None;
    const long phase_integer  = dec.phase == WlBranchChoice::W1 ? w1 : w0;
    WlBranchPersistStep step = stepWlBranchPersistence(
        run, decisive_phase, phase_integer, now_s, config_.wl_branch_persist_s);

    checkRoundingLane_(p_hi, p_lo, decisive_phase && step.ripe ? std::optional<long>(phase_integer) : std::nullopt,
                       now_s);

    bool contradiction_event = false;
    if (dec.reason == WlBranchReason::PhaseW0 || dec.reason == WlBranchReason::PhaseW1) {
        if (step.ripe) {
            ++wl_branch_counters_.by_phase;
        } else {
            dec.integer = WlBranchChoice::None;
            dec.reason  = WlBranchReason::Waiting;
            ++wl_branch_counters_.waiting;
        }
    } else if (dec.reason == WlBranchReason::Contradiction && step.ripe) {
        contradiction_event = true;
        ++wl_branch_counters_.contradictions;
        epoch.contradicted.emplace_back(p_hi.sat_i, p_hi.sat_ref);
    }
    const double persisted_s = step.persisted_s;
    if (contradiction_event) {      // the event does not repeat every epoch
        step.run.began_s = now_s;
        step.persisted_s   = 0.0;
    }
    if (step.keep) wl_branch_runs_[run_key] = step.run;
    else           wl_branch_runs_.erase(run_key);

    ++wl_branch_counters_.evaluated;
    if (dec.reason == WlBranchReason::Reach) ++wl_branch_counters_.refused_reach;
    if (dec.code_admits) epoch.code_admitted.emplace_back(p_hi.sat_i, p_hi.sat_ref);

    log_manager_.getLogger("ambiguity_resolver")->info(
        "WLBRANCH tow={:.1f} sat_i={} sat_ref={} sig_hi={} sig_lo={} w={:.4f} sigma_w={:.4f} "
        "w0={} w1={} r0={:.4f} r1={:.4f} sigma_n={:.4f} gap={:.4f} code={} cand1={} phase={} "
        "persist={:.1f} decision={} reason={}",
        tow, p_hi.sat_i, p_hi.sat_ref, p_hi.signal, p_lo.signal, fw.w, fw.sigma, w0, w1,
        r0, r1, sigma_n, gap, dec.code_admits ? "admit" : "refuse", dec.w1_candidate ? 1 : 0,
        wlBranchChoiceWord(dec.phase), persisted_s, wlBranchChoiceWord(dec.integer),
        wlBranchReasonWord(dec.reason));

    if (by_rounding)   // code= is the rounding form's word at this epoch, cap= the fixed rule's
        log_manager_.getLogger("ambiguity_resolver")->info(
            "WLROUND tow={:.1f} sat_i={} sat_ref={} sig_hi={} sig_lo={} w={:.4f} sigma_w={:.4f} "
            "p_wrong={:.3e} alpha={:.1e} code={} cap={} run={:.1f} ripe={}{}{} decision={} reason={}",
            tow, p_hi.sat_i, p_hi.sat_ref, p_hi.signal, p_lo.signal, fw.w, fw.sigma, finite ? rounding.p_wrong : nan,
            form.rounding_alpha, rounding.odds ? "admit" : "refuse", dec.cap_admits ? "admit" : "refuse",
            rounding.run_s, rounding.ripe ? 1 : 0, settleWords(config_.wl_rounding_settle_test, rounding.settle),
            scaleWords(wlReceiverScaleActive(), wl_receiver_scale_), wlBranchChoiceWord(dec.integer),
            wlBranchReasonWord(dec.reason));

    if (dec.integer == WlBranchChoice::None) return false;
    dd_wl = static_cast<int>(dec.integer == WlBranchChoice::W1 ? w1 : w0);
    // Without the added verdict the code would not admit, and the phase decides: for W0, once it has held.
    const bool added_alone = dec.reason == WlBranchReason::Code && !dec.rule_admits;
    by_rule = !added_alone || (dec.phase == WlBranchChoice::W0 && step.ripe);
    return true;
}

AmbiguityResolver::RoundingVerdict AmbiguityResolver::roundingVerdict_(const DdPair& p_hi, const DdPair& p_lo,
                                                                       const FloatWidelane& fw, bool cap, double now_s) {
    const std::string run_key = p_hi.sat_i + "|" + p_hi.sat_ref + "|" + p_hi.signal + "|" + p_lo.signal;
    WlRoundingCounters& c = wl_rounding_counters_;
    RoundingVerdict out;
    const double sigma = fw.sigma * wl_receiver_scale_.factor();
    out.p_wrong = wlRoundingFailureProbability(fw.w, sigma);
    out.odds    = wlCodeAdmitsByRounding(fw.w, sigma, config_.wl_rounding_alpha);
    if (!out.odds && wlReceiverScaleActive() && wlCodeAdmitsByRounding(fw.w, fw.sigma, config_.wl_rounding_alpha))
        c.refused_by_scale.add(p_hi.sat_i);
    if (config_.wl_rounding_settle_test) {
        if (const auto test = wideLaneSettled_(run_key, p_hi, p_lo, fw, now_s)) {   // none: the pair is held
            out.settle = *test;
            ++(test->measured > 0 ? c.settle_tested : c.settle_unmeasured);
            if (test->refuse) ++c.settle_refused;
        }
        if (out.settle.refuse && out.odds) ++c.settle_refused_odds;
    }
    out.passes = out.odds && !out.settle.refuse;
    ++c.tested;
    if (out.passes) ++c.passed;
    if (!out.passes && cap) ++c.refused_cap_admits;

    std::optional<WlBranchRun> run;
    if (const auto it = wl_code_runs_.find(run_key); it != wl_code_runs_.end()) run = it->second;
    const WlBranchPersistStep step = stepWlBranchPersistence(run, out.passes, std::lround(fw.w), now_s,
                                                             config_.wl_branch_persist_s);
    if (step.keep) wl_code_runs_[run_key] = step.run;
    else           wl_code_runs_.erase(run_key);
    out.run_s = step.persisted_s;
    out.ripe  = out.passes && step.ripe;
    return out;
}

void AmbiguityResolver::countRoundingBesideRule_(const std::string& sat, const RoundingVerdict& rounding,
                                                 bool rule_admits, bool contradicted) {
    WlRoundingCounters& c = wl_rounding_counters_;
    if (rounding.passes && !rounding.ripe) c.unripe.add(sat);
    if (contradicted) {
        if (rounding.ripe) c.contradicted.add(sat);
        return;
    }
    if (rounding.ripe) (rule_admits ? c.by_both : c.by_rounding).add(sat);
    else if (rule_admits) c.by_rule.add(sat);
}

void AmbiguityResolver::readPostFitRows(const EpochMeasurement& update) {
    if (!wlReceiverScaleActive()) return;
    postfit_rows_.clear();
    const std::size_t n = std::min({ update.satellite_ids.size(), update.signal_types.size(),
                                     static_cast<std::size_t>(update.residuals.size()) });
    for (std::size_t k = 0; k < n; ++k) {
        const std::string& signal = update.signal_types[k];
        if (!hasSatPairSeparator(update.satellite_ids[k]) || signal.empty() || (signal[0] != 'C' && signal[0] != 'L'))
            continue;
        const auto i = static_cast<Eigen::Index>(k);
        double var = 0.0;
        if (update.R_full.rows() > i && update.R_full.cols() > i) var = update.R_full(i, i);
        else if (update.R_v.size() > i) var = update.R_v(i);
        const SatPairId pair = SatPairId::splitAtFirstDash(update.satellite_ids[k]);
        postfit_rows_[pair.primary + "|" + signal] =
            PostFitRow{ pair.reference, update.residuals(i), std::sqrt(std::max(var, 0.0)) };
    }
}

void AmbiguityResolver::stepReceiverScale_(const WlcEpoch& ep, const std::vector<DdPair>& pairs,
                                           const std::vector<PppObservation>& observations) {
    if (!wlReceiverScaleActive() || observations.empty()) return;
    std::map<std::string, double> values;
    for (const WlcGroup& g : ep.groups) {
        if (!g.split.usable) continue;
        const WlcSignal& hi = g.signals[g.split.hi];
        const WlcSignal& lo = g.signals[g.split.lo];
        const DdPair&    p  = pairs[hi.pair_idx];
        if (ep.released.count(p.sat_i) || ep.released.count(p.sat_ref)) continue;

        // The row of one kind ('C' code, 'L' phase) of a phase signal; a code signal is the phase's with C for L.
        const auto rowOf = [&](char kind, std::string signal) -> const PostFitRow* {
            signal[0] = kind;
            const auto it = postfit_rows_.find(p.sat_i + "|" + signal);
            return it != postfit_rows_.end() && it->second.pivot == p.sat_ref ? &it->second : nullptr;
        };
        const PostFitRow* const c_hi = rowOf('C', hi.signal);
        const PostFitRow* const c_lo = rowOf('C', lo.signal);
        const PostFitRow* const l_hi = rowOf('L', hi.signal);
        const PostFitRow* const l_lo = rowOf('L', lo.signal);
        if (!c_hi || !c_lo || !l_hi || !l_lo) continue;
        if (const auto value = wlScaleValue(hi.freq, lo.freq, { c_hi->residual, c_lo->residual, l_hi->residual,
                                                                l_lo->residual, c_hi->sigma, c_lo->sigma }))
            values[g.key] = *value;
    }
    postfit_rows_.clear();

    wl_receiver_scale_ = wl_scale_window_.step(TimeUtils::continuousGpsSeconds(observations.front().time), values);
    const WlReceiverScale& s = wl_receiver_scale_;
    wl_rounding_counters_.scale.add(s.scale);
    wlcLog_(ep)->info("WLSCALE tow={:.1f} scale={:.4f} rms={:.4f} rho={:.4f} values={} pairs={}", ep.tow, s.scale, s.rms,
                      s.rho, s.values, s.pairs);
}

std::optional<WlSettleTest> AmbiguityResolver::wideLaneSettled_(const std::string& run_key, const DdPair& p_hi,
                                                                const DdPair& p_lo, const FloatWidelane& fw,
                                                                double now_s) {
    if (!(fw.sigma > kPairNewArcSigmaCyc)) {   // held: what it reads after a release is a new history
        wl_settle_runs_.erase(run_key);
        return std::nullopt;
    }
    const std::array<uint64_t, 4> now = arcGenerations_(p_hi, p_lo);
    WlSettleRun& run = wl_settle_runs_[run_key];
    const double gap = now_s - run.last_s;
    if (run.generations == now && gap == 0.0 && !run.floats.empty()) return run.test;   // asked already at this epoch
    if (run.generations != now || gap < 0.0 || gap > kWlSettleMaxGapS) run.floats.clear();
    run.generations = now;
    run.last_s      = now_s;

    const WlFloatSample sample{ fw.w, fw.sigma * fw.sigma };
    run.test = testWideLaneSettled(run.floats, sample, kPairConditionAlpha);
    run.floats.push_back(sample);
    while (run.floats.size() > static_cast<std::size_t>(kPairSettleWindowCalls)) run.floats.pop_front();
    return run.test;
}

std::array<uint64_t, 4> AmbiguityResolver::arcGenerations_(const DdPair& p_hi, const DdPair& p_lo) const {
    const auto generation = [this](const std::string& sat, const std::string& signal) {
        const auto it = arcs_.find(sat + "|" + signal);
        return it != arcs_.end() ? it->second.generation : uint64_t{ 0 };
    };
    return { generation(p_hi.sat_i, p_hi.signal), generation(p_hi.sat_ref, p_hi.signal),
             generation(p_lo.sat_i, p_lo.signal), generation(p_lo.sat_ref, p_lo.signal) };
}

void AmbiguityResolver::noteRoundingLane_(const DdPair& p_hi, const DdPair& p_lo, int dd_wl, double now_s) {
    RoundingLane& lane = rounding_lanes_[p_hi.sat_i + "|" + p_hi.sat_ref + "|" + p_hi.signal + "|" + p_lo.signal];
    const std::array<uint64_t, 4> now = arcGenerations_(p_hi, p_lo);
    if (lane.dd_wl != dd_wl || lane.generations != now) lane = RoundingLane{ dd_wl, 0, now, now_s };
    ++lane.epochs;
    lane.last_s = now_s;
}

void AmbiguityResolver::checkRoundingLane_(const DdPair& p_hi, const DdPair& p_lo, std::optional<long> phase,
                                           double now_s) {
    if (rounding_lanes_.empty()) return;
    const auto it = rounding_lanes_.find(p_hi.sat_i + "|" + p_hi.sat_ref + "|" + p_hi.signal + "|" + p_lo.signal);
    if (it == rounding_lanes_.end()) return;
    RoundingLane& lane = it->second;
    lane.last_s = now_s;
    const bool same_arcs = lane.generations == arcGenerations_(p_hi, p_lo);
    const bool overruled = same_arcs && phase && *phase != lane.dd_wl;
    if (overruled) {
        wl_rounding_counters_.overruled.epochs += lane.epochs;
        wl_rounding_counters_.overruled.satellites.insert(p_hi.sat_i);
    }
    if (overruled || !same_arcs) rounding_lanes_.erase(it);
}

WlSignalPairRule* AmbiguityResolver::wlSignalPairRule_(const std::string& sat, const std::string& sig_hi,
                                                       const std::string& sig_lo, double f1, double f2) {
    if (!config_.wl_admit_rounding_test || config_.wl_rounding_scope == WlRoundingScope::All) return nullptr;
    WlSignalPairRule& rule = wl_signal_pairs_[fmt::format("{} {}/{}", letterOfSat(sat), sig_hi, sig_lo)];
    rule.half_gap    = wlPhaseHalfGap(f1, f2);
    rule.by_rounding = wlPhaseDecidable(f1, f2, config_.nl_sigma_floor_cyc);
    ++rule.tested;
    return &rule;
}

std::string AmbiguityResolver::wlRoundingRunEndLine() const {
    const WlRoundingCounters& c = wl_rounding_counters_;
    const std::string rule_name = config_.wl_admit_sigma_test ? "sigma rule" : "fixed rule";
    const std::string test_name = config_.wl_rounding_adds ? rule_name + " or rounding test" : "rounding test";
    std::string pairs;
    for (const auto& [name, rule] : wl_signal_pairs_)
        pairs += fmt::format("{}{} half gap {:.3f}, {}, {} of {} pair-epochs admitted by the code",
                             pairs.empty() ? "; by signal pair (wl_rounding_scope phase_decidable): " : "; ", name,
                             rule.half_gap, rule.by_rounding ? test_name : rule_name, rule.admitted, rule.tested);
    std::string settle;
    if (config_.wl_rounding_settle_test)
        settle = fmt::format("; settle test (wl_rounding_settle_test): {} pair-epochs tested, {} refused, {} of them "
                             "passed by the odds, {} without an earlier epoch to compare with",
                             c.settle_tested, c.settle_refused, c.settle_refused_odds, c.settle_unmeasured);
    std::string scale;
    if (wlReceiverScaleActive())
        scale = fmt::format("; the receiver's scale (wl_rounding_receiver_scale): {} epochs, {} of them over 1, smallest "
                            "{:.2f}, median {:.2f}, largest {:.2f}; satellite-epochs (satellites) whose odds pass without it "
                            "and fail with it {}",
                            c.scale.epochs, c.scale.over_one, c.scale.at(0.0), c.scale.at(0.5), c.scale.at(1.0),
                            laneWords(c.refused_by_scale));
    if (config_.wl_rounding_adds)
        return fmt::format("Wide-lane admission by the {} or the rounding failure probability (level {:.1e}, held {:.0f} s), "
                           "in satellite-epochs (satellites): admitted by the rule alone {}, by the odds alone {}, by both "
                           "{}; the odds pass and have not yet held {}, have held and are contradicted by the phase {}; "
                           "{} pair-epochs tested, {} passed (wl_rounding_adds)",
                           rule_name, config_.wl_rounding_alpha, config_.wl_branch_persist_s, laneWords(c.by_rule),
                           laneWords(c.by_rounding), laneWords(c.by_both), laneWords(c.unripe), laneWords(c.contradicted),
                           c.tested, c.passed)
             + fmt::format("; let in by the odds alone and later contradicted by the phase {}", laneWords(c.overruled))
             + secondSearchWords(c.second) + scale + settle + pairs;
    return fmt::format("Wide-lane admission by the rounding failure probability (level {:.1e}, "
                       "held {:.0f} s): {} pair-epochs tested, {} passed, {} waiting for the run to hold, {} admitted "
                       "({} of them refused by the fixed rule), {} refused that the fixed rule admits "
                       "(wl_admit_rounding_test)",
                       config_.wl_rounding_alpha, config_.wl_branch_persist_s, c.tested, c.passed, c.waiting,
                       c.admitted, c.admitted_cap_refuses, c.refused_cap_admits) + scale + settle + pairs;
}

std::string AmbiguityResolver::wlNewcomerRunEndLine() const {
    const WlNewcomerCounters& c = wl_newcomer_counters_;
    std::string never;
    std::size_t later = 0;
    for (const auto& [sat, admitted] : c.satellites) {
        if (admitted) ++later;
        else never += " " + sat;
    }
    return fmt::format("Settle test for a newcomer's wide lane while a set is held: {} satellite-epochs tested, {} refused; "
                       "{} satellites refused at least once, {} of them admitted later, {} never{}{} "
                       "(wl_newcomer_settle_test)",
                       c.tested, c.refused, c.satellites.size(), later, c.satellites.size() - later,
                       never.empty() ? "" : ":", never);
}

void AmbiguityResolver::pruneWlBranchRuns_(double now_s) {
    // A run whose last decisive epoch is long past (or lies in the future: time that runs
    // back) can never continue; dropping it keeps the map to the pairs in play.  The clock is
    // continuous GPS seconds, so the week's roll keeps every run.
    const double max_age = 10.0 * std::max(config_.wl_branch_persist_s, 30.0);
    for (auto it = wl_branch_runs_.begin(); it != wl_branch_runs_.end();) {
        const double age = now_s - it->second.last_s;
        it = (age > max_age || age < 0.0) ? wl_branch_runs_.erase(it) : std::next(it);
    }
    for (auto it = wl_code_runs_.begin(); it != wl_code_runs_.end();) {   // empty unless wl_admit_rounding_test
        const double age = now_s - it->second.last_s;
        it = (age > max_age || age < 0.0) ? wl_code_runs_.erase(it) : std::next(it);
    }
    for (auto it = wl_settle_runs_.begin(); it != wl_settle_runs_.end();) {   // empty without a wide-lane settle test
        const double age = now_s - it->second.last_s;
        it = (age > max_age || age < 0.0) ? wl_settle_runs_.erase(it) : std::next(it);
    }
    for (auto it = rounding_lanes_.begin(); it != rounding_lanes_.end();) {   // empty without wl_rounding_adds
        const double age = now_s - it->second.last_s;
        it = (age > max_age || age < 0.0) ? rounding_lanes_.erase(it) : std::next(it);
    }
}

std::string AmbiguityResolver::wlBranchRunEndLine() const {
    const WlBranchCounters& c = wl_branch_counters_;
    return fmt::format("Wide-lane branch check: {} pairs evaluated, {} decided by the phase, "
                       "{} persisted contradictions, {} pair-epochs waiting for persistence, "
                       "{} refused for reach, {} satellites returned for a code-bias reset",
                       c.evaluated, c.by_phase, c.contradictions, c.waiting, c.refused_reach,
                       c.satellites_returned);
}

} // namespace GnssProcessor
