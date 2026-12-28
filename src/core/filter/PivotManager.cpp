/**
/**
 * @file PivotManager.cpp
 * @brief Between-satellite single-difference pivot selection and handover.
 */

#include "filter/PivotManager.hpp"
#include "filter/CovarianceReReference.hpp"
#include "filter/CovarianceRounding.hpp"
#include "common/GnssIdentity.hpp"
#include "filter/StateKeySchema.hpp"
#include "measurement/Seeds.hpp"
#include "realtime/ThirdSignal.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <fmt/format.h>

namespace GnssProcessor {

namespace {

/// Ephemeris-freshness guardrail for pivot election (s): see @c PivotManager::selectPivotCandidates.
constexpr double kPivotToeSpreadMaxS = 1200.0;   // 20 min

/// Below this elevation (deg) the troposphere and reflections dominate a satellite's rows: such a pivot is taken last.
constexpr double kLowPivotElevationDeg = 20.0;

/// The rounding a pivot may bring, as a share of the smallest variance of a difference of two pairs.
constexpr double kRoundingShareOfPairs = 0.01;

}  // namespace

// ===========================================================================
// Construction
// ===========================================================================

PivotManager::PivotManager(const GnssConfig& config, LogManager& log_manager)
    : config_(config), log_manager_(log_manager) {
}

// ===========================================================================
// The pivot-column resolver
// ===========================================================================

std::vector<PivotManager::AmbiguityColumn> PivotManager::satelliteAmbiguityColumns(
    const StateManager& state_manager,
    const std::string& sat,
    const std::set<std::string>* phase_sigs) const {

    const bool nlwl = config_.getStateAmbiguityBasis() == StateAmbiguityBasis::NlWl;
    std::vector<AmbiguityColumn> cols;

    // Per band, on the epoch's phase signals: one key per signal.
    if (!nlwl && phase_sigs) {
        for (const auto& sig : *phase_sigs) {
            std::string key = StateKeys::makeAmbiguityKey(sat, sig);
            const int idx = state_manager.getAmbiguityIndex(key);
            if (idx >= 0) cols.push_back({ std::move(key), sig, idx });
        }
        return cols;
    }

    // Every column of the satellite: its keys "<sat>_..." are one contiguous
    // run of the ordered ambiguity map.
    const std::string prefix = sat + StateKeys::kAmbiguityDelimiter;
    const auto& ambiguities = state_manager.getAmbiguities();
    for (auto it = ambiguities.lower_bound(prefix);
         it != ambiguities.end() && it->first.compare(0, prefix.size(), prefix) == 0;
         ++it) {
        const std::string& key = it->first;
        const bool carrier = nlwl
            ? (StateKeys::isNlAmbiguityKey(key) || StateKeys::isWlAmbiguityKey(key))
            : (obsTypeOf(std::string_view(key).substr(prefix.size())) == ObsType::Phase);
        if (!carrier) continue;
        cols.push_back({ key, key.substr(prefix.size()), static_cast<int>(it->second) });
    }
    return cols;
}

std::vector<int> PivotManager::phaseRowAmbiguityColumns(
    const StateManager& state_manager,
    const std::string& sat,
    const std::string& signal) const {

    std::vector<int> cols;
    if (config_.getStateAmbiguityBasis() != StateAmbiguityBasis::NlWl) {
        const int idx = state_manager.getAmbiguityIndex(StateKeys::makeAmbiguityKey(sat, signal));
        if (idx >= 0) cols.push_back(idx);
        return cols;
    }

    // NL/WL: the NL column names the satellite's reference band (one per
    // satellite by construction in MeasurementModel::collectNlWlKeys; the last
    // in key order should a reference-band change not be pruned yet).
    const auto sat_cols = satelliteAmbiguityColumns(state_manager, sat);
    const AmbiguityColumn* nl = nullptr;
    for (const auto& c : sat_cols)
        if (StateKeys::isNlAmbiguityKey(c.key)) nl = &c;
    if (!nl) return cols;

    const char ref_band = nl->key.back();
    cols.push_back(nl->index);
    if (signal.size() >= 2 && signal[1] != ref_band) {
        const int wl_idx = state_manager.getAmbiguityIndex(
            StateKeys::makeWlAmbiguityKey(sat, ref_band, signal[1]));
        if (wl_idx >= 0) cols.push_back(wl_idx);
    }
    return cols;
}

// ===========================================================================
// Epoch map builders (static helpers)
// ===========================================================================

void PivotManager::buildEpochMaps(
    const std::vector<PppObservation>& observations,
    const StateManager& state_manager,
    std::map<std::string, SatInfo>& sat_info,
    std::map<std::string, ConstellationInfo>& cons_info) const {

    sat_info.clear();
    cons_info.clear();

    for (const auto& obs : observations) {
        // GLONASS is skipped by default: its FDMA per-channel receiver delay
        // breaks the BSSD assumption that receiver-side terms cancel between
        // satellites.  enable_glonass_bssd re-enables it (combined with
        // estimate_sat_biases to absorb the ICB).
        if (obs.system == System::GLONASS && !config_.enableGlonassBssd()) continue;

        const std::string cons = systemName(systemOfSat(obs.satellite));

        // Count distinct phase signal types for this satellite.
        size_t n_phase = 0;
        for (const auto& [sig, val] : obs.observed)
            if (obsTypeOf(sig) == ObsType::Phase)
                ++n_phase;

        SatInfo info{ cons, obs.elevation, n_phase, -1.0 };
        info.eph_toe_age_s = obs.eph_toe_age_s;   // broadcast extrapolation magnitude (|age|) for pivot freshness

        // Worst-case float-ambiguity variance across this sat's phase signals.
        // The handover's T·P·T' re-reference adds P(pivot_amb, pivot_amb)
        // (less the cross term) to every other satellite's same-signal SD
        // ambiguity variance, so one
        // poorly converged signal on the candidate pivot degrades the whole
        // SD frame.  The worst per-signal variance is therefore the
        // pivot-fitness measure.  It reads per-band keys only: under the NL/WL
        // basis no key matches, every candidate carries the no-state sentinel
        // and elevation decides within a coverage tier (the penalty's metre
        // scale does not fit NL/WL cycles).
        for (const auto& [sig, val] : obs.observed) {
            if (obsTypeOf(sig) != ObsType::Phase) continue;
            const int aidx = state_manager.getAmbiguityIndex(obs.satellite + "_" + sig);
            if (aidx < 0) continue;
            const double v = state_manager.getStateVariance(aidx);
            if (v > info.max_amb_variance) info.max_amb_variance = v;
        }

        sat_info[obs.satellite] = info;

        auto& ci = cons_info[cons];
        if (n_phase > ci.max_phase_sigs)
            ci.max_phase_sigs = n_phase;
    }

    // Second pass: pick the best candidate per constellation using
    // lexicographic (coverage, score) ordering.  Full signal coverage is
    // a hard tier: any full-coverage candidate beats any partial-coverage
    // candidate regardless of score, because under BSSD the pivot must
    // track every signal a non-pivot tracks (otherwise that non-pivot
    // signal is orphaned).  Within a coverage tier, @c scorePivotCandidate
    // breaks ties on float-ambiguity convergence and elevation.  Fallback
    // to highest-available coverage is implicit: when no satellite has
    // full coverage the comparator selects the maximum coverage.
    for (auto& [cons_name, ci] : cons_info) {
        for (const auto& [sat, si] : sat_info) {
            if (si.constellation != cons_name) continue;

            const double score = scorePivotCandidate(sat, si);

            const bool higher_cov  = si.phase_sig_count > ci.best_coverage;
            const bool same_cov_higher_score =
                (si.phase_sig_count == ci.best_coverage) && (score > ci.best_score);
            if (ci.best_sat.empty() || higher_cov || same_cov_higher_score) {
                ci.best_sat      = sat;
                ci.best_score    = score;
                ci.best_coverage = si.phase_sig_count;
            }
            if (si.elevation > ci.highest_el) {
                ci.highest_sat = sat;
                ci.highest_el  = si.elevation;
            }
        }
    }
}

std::set<std::string> PivotManager::collectPhaseSignals(
    const std::vector<PppObservation>& observations) {

    std::set<std::string> phase_sigs;
    for (const auto& obs : observations)
        for (const auto& [sig, val] : obs.observed)
            if (obsTypeOf(sig) == ObsType::Phase)
                phase_sigs.insert(sig);
    return phase_sigs;
}

// ===========================================================================
// Pivot candidate scoring
// ===========================================================================

double PivotManager::scorePivotCandidate(
    const std::string& /*sat*/, const SatInfo& si) const {

    double score = 0.0;

    // State-convergence penalty.  On handover the new pivot's variance is
    // added to every same-group SD state via P'(i,i) = P(i,i) + P(piv,piv)
    // − 2·P(i,piv).  Penalising √(worst ambiguity variance) keeps the
    // selector away from pivots whose own state is still settling.
    //
    // Form: smooth penalty saturating at -1.0 (one metre of equivalent
    // 1-sigma ambiguity uncertainty); flat -1.0 sentinel for "no state
    // yet" (the candidate would inherit a fresh initial-std state if
    // elected, which is worse than any established candidate).  On the
    // first BSSD epoch no candidate has a state, so the penalty is
    // constant across a coverage tier and elevation decides the order;
    // no separate initial-election path is needed.
    if (si.max_amb_variance < 0.0) {
        score -= 1.0;
    } else {
        score -= std::min(1.0, std::sqrt(std::max(0.0, si.max_amb_variance)));
    }

    // Elevation magnitude (0..1).  Within a tier (same coverage, similar
    // convergence) the higher-elevation candidate wins.
    score += si.elevation / 90.0;

    // Low-elevation guardrail: below 20° the troposphere and multipath
    // residuals dominate the formal stochastic model, so this hard penalty
    // applies regardless of how well converged the float state looks
    // numerically.
    if (si.elevation < kLowPivotElevationDeg)
        score -= 0.5;

    return score;
}

// ===========================================================================
// Pivot candidate selection
// ===========================================================================

std::map<std::string, std::string> PivotManager::selectPivotCandidates(
    const std::map<std::string, ConstellationInfo>& cons_info,
    const std::map<std::string, SatInfo>& sat_info,
    const std::set<std::string>& exclude_sats) const {

    const double pivot_min_el = config_.getBssdPivotMinElevation();
    std::map<std::string, std::string> candidates;

    // Ephemeris-freshness guardrail for pivot election.  A satellite whose
    // broadcast ephemeris is staler (by |obs − toe|) than its constellation's
    // freshest qualified peer by more than kPivotToeSpreadMaxS is barred from
    // being the pivot, because a stale-ephemeris pivot's extrapolated
    // orbit/clock error enters every SD row it anchors.  The gate is on the
    // spread: when every candidate is within kPivotToeSpreadMaxS of the
    // freshest, ranking is unchanged and only an outlier-stale candidate is
    // displaced.  That satellite is still used as a non-pivot.  The freshest
    // peer always passes (difference 0), so the gate never empties the
    // candidate set.  Applies to both the sticky check and the new election
    // (bestCandidate, which also keeps an excluded satellite from selection).
    for (const auto& [cons, ci] : cons_info) {
        auto prev_it = pivot_sat_.find(cons);
        if (prev_it != pivot_sat_.end()) {
            const std::string& old_pivot = prev_it->second;
            auto si = sat_info.find(old_pivot);
            // Sticky logic: keep the previous pivot if it is still above the
            // elevation threshold, not in the exclude set, and not
            // outlier-stale in ephemeris age.  A pivot with a current-epoch MW
            // slip on the constellation's affected signal is not kept; the
            // forced-handover caller puts it in exclude_sats for that reason.
            if (si != sat_info.end()
                && si->second.elevation >= pivot_min_el
                && !exclude_sats.count(old_pivot)
                && std::abs(si->second.eph_toe_age_s)
                       <= freshestEphemerisAge(cons, sat_info, exclude_sats) + kPivotToeSpreadMaxS) {
                candidates[cons] = old_pivot;
                continue;
            }
        }
        // A new pivot always comes from the filtered pick.
        // bestCandidate filters on pivot_min_el and ranks by
        // phase_sig_count, so a cm-grade (phase-carrying) satellite always
        // beats a broadcast-grade (phaseless, coverage 0) one in any
        // constellation that has both.  The precomputed best_sat/highest_sat
        // have no elevation gate and could seat a low-elevation or
        // broadcast-grade pivot at cold start, which puts a coherent offset
        // into every SD code row.  They are used only when no satellite passes
        // the filters, for example when none clears the elevation mask (a
        // code-only float constellation, where a code-only pivot is correct).  When
        // drop_broadcast_grade is set, broadcast-grade satellites are also
        // removed upstream, so this ranking is redundant there.
        const std::string picked = bestCandidate(cons, sat_info, exclude_sats, true, false);
        candidates[cons] = !picked.empty()
                         ? picked
                         : (ci.best_sat.empty() ? ci.highest_sat : ci.best_sat);
    }
    return candidates;
}

double PivotManager::freshestEphemerisAge(
    const std::string& cons,
    const std::map<std::string, SatInfo>& sat_info,
    const std::set<std::string>& exclude_sats) const {

    const double pivot_min_el = config_.getBssdPivotMinElevation();
    double best = std::numeric_limits<double>::max();
    for (const auto& [sat, si] : sat_info) {
        if (si.constellation != cons || exclude_sats.count(sat)) continue;
        if (si.elevation < pivot_min_el) continue;
        best = std::min(best, std::abs(si.eph_toe_age_s));
    }
    return best;
}

std::string PivotManager::bestCandidate(
    const std::string& cons,
    const std::map<std::string, SatInfo>& sat_info,
    const std::set<std::string>& exclude_sats,
    bool above_threshold,
    bool states_only) const {

    const double pivot_min_el = config_.getBssdPivotMinElevation();
    const double max_age = above_threshold
        ? freshestEphemerisAge(cons, sat_info, exclude_sats) + kPivotToeSpreadMaxS : 0.0;

    std::string best;
    size_t best_coverage = 0;
    double best_score    = -1e9;
    for (const auto& [sat, si] : sat_info) {
        if (si.constellation != cons || exclude_sats.count(sat)) continue;
        if (states_only && !si.has_states) continue;
        if (above_threshold
            && (si.elevation < pivot_min_el || std::abs(si.eph_toe_age_s) > max_age)) continue;

        // Any satellite with more phase signals beats one with fewer; the score decides among equals.
        const double score = scorePivotCandidate(sat, si);
        const bool higher_cov  = si.phase_sig_count > best_coverage;
        const bool same_cov_higher_score =
            (si.phase_sig_count == best_coverage) && (score > best_score);
        if (best.empty() || higher_cov || same_cov_higher_score) {
            best          = sat;
            best_coverage = si.phase_sig_count;
            best_score    = score;
        }
    }
    return best;
}

// ===========================================================================
// A pivot needs states of its own (pivot_needs_state)
// ===========================================================================

void PivotManager::markStateHolders(
    const std::vector<PppObservation>& observations,
    const StateManager& state_manager,
    std::map<std::string, SatInfo>& sat_info) const {

    const bool nlwl = config_.getStateAmbiguityBasis() == StateAmbiguityBasis::NlWl;

    // What the filter keeps relative to each constellation's pivot.
    std::map<std::string, std::set<std::string>> ambiguity_kinds;   // constellation -> phase signals (or NL/WL kinds)
    std::set<std::string> with_ionosphere;                          // constellations
    for (const auto& [key, index] : state_manager.getAmbiguities())
        if (const auto parts = StateKeys::parseAmbiguityKey(key))
            ambiguity_kinds[systemName(systemOfSat(parts->satellite))].insert(parts->signal);
    for (const auto& [sat, index] : state_manager.getIonosphereStates())
        with_ionosphere.insert(systemName(systemOfSat(sat)));

    for (const auto& obs : observations) {
        const auto it = sat_info.find(obs.satellite);
        if (it == sat_info.end()) continue;
        SatInfo& si = it->second;

        const auto& kinds = ambiguity_kinds[si.constellation];
        if (nlwl) {
            si.has_states = kinds.empty() || si.phase_sig_count == 0
                         || !satelliteAmbiguityColumns(state_manager, obs.satellite).empty();
        } else {
            for (const auto& [sig, val] : obs.observed)
                if (obsTypeOf(sig) == ObsType::Phase && kinds.count(sig)
                    && state_manager.getAmbiguityIndex(StateKeys::makeAmbiguityKey(obs.satellite, sig)) < 0)
                    si.has_states = false;
        }
        if (with_ionosphere.count(si.constellation) && state_manager.getIonosphereIndex(obs.satellite) < 0)
            si.has_states = false;
    }
}

std::string PivotManager::pivotHoldingStates(
    const std::string& cons,
    const std::string& present,
    const std::string& choice,
    const std::string& alternative,
    const std::map<std::string, SatInfo>& sat_info,
    const std::set<std::string>& exclude_sats,
    const std::string& epoch_prefix) {

    const auto chosen = sat_info.find(choice);
    if (choice == present || chosen == sat_info.end() || chosen->second.has_states) return choice;

    std::string taken = alternative;
    const char* which = "taken, the best with states";
    if (taken.empty() && sat_info.count(present) && !exclude_sats.count(present)) {
        taken = present;
        which = "kept, the present reference";
    }
    if (taken.empty()) {
        taken = bestCandidate(cons, sat_info, exclude_sats, false, true);
        which = "taken, the best with states at any elevation";
    }
    if (taken.empty()) return choice;   // no satellite has states

    ++n_stateless_refusals_;
    log_manager_.getLogger("pivot_manager")->info(
        "{}BSSD reference of {}, {} until now: {} (elev={:.1f}) refused, it has no states yet; {} (elev={:.1f}) {}",
        epoch_prefix, cons, present, choice, chosen->second.elevation, taken, sat_info.at(taken).elevation, which);
    return taken;
}

void PivotManager::markRoundingPivots(
    const StateManager& state_manager,
    std::map<std::string, SatInfo>& sat_info) const {

    if (config_.getStateAmbiguityBasis() == StateAmbiguityBasis::NlWl) return;   // cycles: no variance is read

    // Every constellation's pairs by signal, one group for each column a handover converts together.
    std::map<std::pair<std::string, std::string>, std::vector<Eigen::Index>> groups;   // (constellation, signal)
    for (const auto& [key, index] : state_manager.getAmbiguities())
        if (const auto parts = StateKeys::parseAmbiguityKey(key))
            groups[{ systemName(systemOfSat(parts->satellite)), parts->signal }]
                .push_back(static_cast<Eigen::Index>(index));
    if (groups.empty()) return;

    const Eigen::MatrixXd P = state_manager.getCovariance();
    std::map<std::string, double> smallest;   // constellation -> smallest variance of a difference of two pairs
    for (const auto& [group, indices] : groups) {
        double& low = smallest.try_emplace(group.first, std::numeric_limits<double>::infinity()).first->second;
        for (std::size_t a = 0; a < indices.size(); ++a) {
            const Eigen::Index i = indices[a];
            if (!(P(i, i) > 0.0)) continue;
            low = std::min(low, P(i, i));   // against the pivot
            for (std::size_t b = a + 1; b < indices.size(); ++b) {
                const Eigen::Index j = indices[b];
                const double difference = P(i, i) + P(j, j) - 2.0 * P(i, j);
                if (P(j, j) > 0.0 && difference > 0.0) low = std::min(low, difference);
            }
        }
    }
    for (auto& [sat, si] : sat_info) {
        const auto low = smallest.find(si.constellation);
        if (low == smallest.end()) continue;
        if (updateRounding(si.max_amb_variance) > kRoundingShareOfPairs * low->second) si.rounds_pairs_of = low->second;
    }
}

std::string PivotManager::pivotKeepingHeldPairs(
    const std::string& cons,
    const std::string& present,
    const std::string& choice,
    bool above_threshold,
    const std::map<std::string, SatInfo>& sat_info,
    const std::set<std::string>& exclude_sats,
    const std::string& epoch_prefix) {

    const auto chosen = sat_info.find(choice);
    if (choice == present || chosen == sat_info.end() || !(chosen->second.rounds_pairs_of > 0.0)) return choice;

    // A pivot without one of the signals would leave the whole constellation without it, which is worse than rounding.
    std::set<std::string> barred = exclude_sats;
    for (const auto& [sat, si] : sat_info)
        if (si.rounds_pairs_of > 0.0 || si.phase_sig_count < chosen->second.phase_sig_count) barred.insert(sat);

    std::string taken = bestCandidate(cons, sat_info, barred, above_threshold, true);
    const char* which = "taken, the best with states";
    const auto now = sat_info.find(present);
    if (taken.empty() && now != sat_info.end() && !barred.count(present)
        && now->second.elevation >= kLowPivotElevationDeg) {
        taken = present;
        which = "kept, the present reference";
    }
    if (taken.empty()) {
        taken = bestCandidate(cons, sat_info, barred, false, true);
        which = "taken, the best with states at any elevation";
    }

    const SatInfo& si = chosen->second;
    auto log = log_manager_.getLogger("pivot_manager");
    if (taken.empty()) {
        ++n_rounding_left_;
        log->info("{}BSSD reference of {}, {} until now: {} (elev={:.1f}, ambiguity variance {:.1e} m2) would round held "
                  "pairs away (smallest difference {:.1e} m2); taken all the same, none has better states",
                  epoch_prefix, cons, present, choice, si.elevation, si.max_amb_variance, si.rounds_pairs_of);
        return choice;
    }
    ++n_rounding_refusals_;
    const bool acts = config_.bssdPivotKeepsHeldPairs();
    log->info("{}BSSD reference of {}, {} until now: {} (elev={:.1f}, ambiguity variance {:.1e} m2) {}, it would round "
              "held pairs away (smallest difference {:.1e} m2); {} (elev={:.1f}) {}",
              epoch_prefix, cons, present, choice, si.elevation, si.max_amb_variance,
              acts ? "refused" : "taken (pivot_keeps_held_pairs off)", si.rounds_pairs_of,
              taken, sat_info.at(taken).elevation, acts ? which : "would be the better one");
    return acts ? taken : choice;
}

std::string PivotManager::roundingPivotRunEndLine() const {
    if (n_rounding_refusals_ == 0 && n_rounding_left_ == 0) return {};
    return fmt::format("BSSD reference satellites that would round held pairs away: {} {} (pivot_keeps_held_pairs {}), {} "
                       "taken for want of a better one", n_rounding_refusals_,
                       config_.bssdPivotKeepsHeldPairs() ? "refused" : "taken", config_.bssdPivotKeepsHeldPairs() ? "on" : "off",
                       n_rounding_left_);
}

void PivotManager::keepPivotsWithGoodStates(
    std::map<std::string, std::string>& chosen,
    const std::map<std::string, SatInfo>& sat_info,
    const std::set<std::string>& exclude_sats,
    const std::string& epoch_prefix) {

    for (auto& [cons, pivot] : chosen) {
        const auto present = pivot_sat_.find(cons);
        if (present == pivot_sat_.end()) continue;   // a first pivot: no state is relative to another
        if (config_.bssdPivotNeedsState())
            pivot = pivotHoldingStates(cons, present->second, pivot,
                                       bestCandidate(cons, sat_info, exclude_sats, true, true),
                                       sat_info, exclude_sats, epoch_prefix);
        pivot = pivotKeepingHeldPairs(cons, present->second, pivot, true, sat_info, exclude_sats, epoch_prefix);
    }
}

void PivotManager::noteStatelessHandover(
    const std::string& cons,
    const std::string& old_pivot,
    const std::string& pivot,
    const std::map<std::string, SatInfo>& sat_info,
    const std::string& epoch_prefix) {

    const auto si_new = sat_info.find(pivot);
    if (si_new == sat_info.end() || si_new->second.has_states) return;

    ++n_stateless_handovers_;
    const auto si_old = sat_info.find(old_pivot);
    log_manager_.getLogger("pivot_manager")->warn(
        "{}BSSD reference of {} handed from {} ({}) to {} (elev={:.1f}), which has no states yet: its "
        "constellation's states are not converted ({})",
        epoch_prefix, cons, old_pivot,
        si_old == sat_info.end() ? "not observed" : fmt::format("elev={:.1f}", si_old->second.elevation),
        pivot, si_new->second.elevation,
        config_.bssdPivotNeedsState() ? "no satellite has states" : "pivot_needs_state off");
}

std::string PivotManager::statelessPivotRunEndLine() const {
    return fmt::format("BSSD reference satellites without states: {} handover(s), {} refused (pivot_needs_state {})",
                       n_stateless_handovers_, n_stateless_refusals_, config_.bssdPivotNeedsState() ? "on" : "off");
}

// ===========================================================================
// Pivot disturbance handling
// ===========================================================================

bool PivotManager::isPivotDisturbed(
    const std::string& sat,
    const std::set<std::string>& phase_sigs,
    const StateManager& state_manager,
    const Eigen::VectorXd& x,
    const Eigen::MatrixXd& P) const {

    for (const auto& col : satelliteAmbiguityColumns(state_manager, sat, &phase_sigs)) {
        if (std::abs(x(col.index)) > 1e-6 || P(col.index, col.index) > 1e-12)
            return true;
    }
    return false;
}

bool PivotManager::thirdSignalRestartOnPivot_(
    const std::string& cons,
    const std::string& pivot,
    const std::map<std::string, SatInfo>& sat_info,
    const std::set<std::string>& phase_sigs,
    StateManager& state_manager,
    Eigen::VectorXd& x,
    Eigen::MatrixXd& P,
    const std::string& epoch_prefix) {

    if (!config_.getArThirdSignalRestartScope()) return false;
    if (config_.getStateAmbiguityBasis() == StateAmbiguityBasis::NlWl) return false;   // per-band columns only

    // The disturbed columns of the pivot, all of which must be third signals.
    std::vector<AmbiguityColumn> third;
    for (const auto& col : satelliteAmbiguityColumns(state_manager, pivot, &phase_sigs)) {
        const bool disturbed = std::abs(x(col.index)) > 1e-6 || P(col.index, col.index) > 1e-12;
        if (!disturbed) continue;
        if (!isThirdSignal(col.kind, cons, config_.getArPrimaryBands())) return false;
        third.push_back(col);
    }
    if (third.empty()) return false;

    auto log = log_manager_.getLogger("bssd_pivot_manager");
    const double var0 = config_.getInitialStd().ambiguity * config_.getInitialStd().ambiguity;
    int refloated = 0;
    for (const auto& col : third) {
        const auto pidx = static_cast<Eigen::Index>(col.index);
        x(pidx) = 0.0;
        P.row(pidx).setZero();
        P.col(pidx).setZero();
        for (const auto& [sat, si] : sat_info) {
            if (si.constellation != cons || sat == pivot) continue;
            const std::string key = StateKeys::makeAmbiguityKey(sat, col.kind);
            const int k = state_manager.getAmbiguityIndex(key);
            if (k < 0) continue;
            P.row(k).setZero();
            P.col(k).setZero();
            P(k, k) = var0;
            state_manager.noteAmbiguityDiscontinuity(key);
            ++refloated;
        }
        log->info("{}BSSD pivot {} in {}: its {} restarted alone; pivot kept, its {} column re-zeroed, the {} single "
                  "differences refloated, no handover (third_signal_restart_scope)",
                  epoch_prefix, pivot, cons, col.kind, col.kind, col.kind);
    }
    ++n_third_pivot_responses_;
    n_third_sd_refloats_ += refloated;
    return true;
}

bool PivotManager::handleDisturbedPivot(
    const std::string& cons,
    std::string& pivot,
    const std::map<std::string, SatInfo>& sat_info,
    const std::set<std::string>& phase_sigs,
    const StateManager& state_manager,
    Eigen::VectorXd& x,
    Eigen::MatrixXd& P,
    const std::string& epoch_prefix,
    const std::set<std::string>& exclude_sats) {

    auto log = log_manager_.getLogger("bssd_pivot_manager");

    log->warn("{}BSSD pivot {} disturbed in {}. "
              "Searching for healthy replacement.",
              epoch_prefix, pivot, cons);

    // Find the best replacement in this constellation (excluding the
    // current disturbed pivot and any satellite in @p exclude_sats) with the
    // same lexicographic (coverage, score) ordering as @c buildEpochMaps: any
    // full-coverage candidate beats any partial-coverage one, and score
    // breaks ties within a tier.  exclude_sats lets the caller block
    // satellites with known current-epoch issues (e.g. an MW slip on the
    // signal whose ambiguity reset triggered this handover) from becoming
    // the replacement, which would propagate the slip into the new SD
    // frame.  No elevation or ephemeris-age filter is applied here.
    std::set<std::string> left_out = exclude_sats;
    left_out.insert(pivot);
    std::string best_replacement = bestCandidate(cons, sat_info, left_out, false, false);
    if (config_.bssdPivotNeedsState() && !best_replacement.empty()) {
        best_replacement = pivotHoldingStates(cons, pivot, best_replacement,
                                              bestCandidate(cons, sat_info, left_out, false, true),
                                              sat_info, exclude_sats, epoch_prefix);
        if (best_replacement == pivot) best_replacement.clear();   // kept: re-zeroed in place below
    }
    if (!best_replacement.empty())
        best_replacement = pivotKeepingHeldPairs(cons, pivot, best_replacement, false, sat_info, left_out, epoch_prefix);

    if (!best_replacement.empty()) {
        const SatInfo& si = sat_info.at(best_replacement);
        log->info("{}BSSD pivot disturbance recovery for {}: {} -> {} "
                  "(elev={:.1f}, score={:.2f}). Using lossless handover.",
                  epoch_prefix, cons, pivot, best_replacement, si.elevation,
                  scorePivotCandidate(best_replacement, si));
        pivot = best_replacement;
        return true;
    }

    // No replacement (single-satellite constellation, every other satellite
    // excluded, or none with states under pivot_needs_state): re-zero the
    // disturbed pivot's ambiguities in place.
    log->warn("{}BSSD pivot disturbance in {}: no replacement found. "
              "Re-zeroing disturbed pivot {} in place.",
              epoch_prefix, cons, pivot);

    for (const auto& col : satelliteAmbiguityColumns(state_manager, pivot, &phase_sigs)) {
        const auto pidx = static_cast<Eigen::Index>(col.index);
        x(pidx) = 0.0;
        P.row(pidx).setZero();
        P.col(pidx).setZero();
    }
    return false;
}

// ===========================================================================
// Common T·P·T' covariance transform
// ===========================================================================

void PivotManager::applyCovarianceReReference(
    const std::vector<Eigen::Index>& group_indices,
    Eigen::Index pivot_idx,
    Eigen::MatrixXd& P) {
    // Delegate to the shared BSSD transform (single source of truth; intended
    // for the network producer too, which does not call it yet).  The
    // user-side path applies no PSD guard: at user scale the groups are small
    // and handovers rare (see CovarianceReReference.hpp /
    // docs/record/SPEC_sbasis_realization_contract.md §F8.7).  A network caller would
    // pair applyBssd with CovReReference::enforcePsd.
    CovReReference::applyBssd(group_indices, pivot_idx, P);
}

// ===========================================================================
// Re-reference: ambiguities
// ===========================================================================

void PivotManager::reReferenceAmbiguities(
    const std::string& cons,
    const std::string& pivot,
    const std::set<std::string>& phase_sigs,
    StateManager& state_manager,
    Eigen::VectorXd& x,
    Eigen::MatrixXd& P,
    const std::string& epoch_prefix) {

    auto log = log_manager_.getLogger("bssd_pivot_manager");

    // One group per carrier-ambiguity column of the new pivot: the columns of
    // the same kind in this constellation (the same phase signal per band, the
    // same NL_<b> or WL_<a>_<b> under NL/WL).
    for (const auto& ref : satelliteAmbiguityColumns(state_manager, pivot, &phase_sigs)) {
        const double n_new_ref = x(ref.index);
        const auto ri = static_cast<Eigen::Index>(ref.index);

        // Single pass: collect group indices and transform state vector.
        std::vector<Eigen::Index> group_indices;
        for (const auto& [amb_key, amb_idx] : state_manager.getAmbiguities()) {
            const auto parts = StateKeys::parseAmbiguityKey(amb_key);
            if (!parts || parts->signal != ref.kind) continue;
            if (systemName(systemOfSat(parts->satellite)) != cons) continue;

            const auto aidx = static_cast<Eigen::Index>(amb_idx);
            group_indices.push_back(aidx);

            const double old_val = x(aidx);
            x(aidx) = (parts->satellite == pivot) ? 0.0 : (old_val - n_new_ref);

            log->debug("{}  Handover {}: {:.4f} -> {:.4f}",
                       epoch_prefix, amb_key, old_val, x(aidx));
        }

        applyCovarianceReReference(group_indices, ri, P);
    }
}

// ===========================================================================
// Re-reference: ionosphere
// ===========================================================================

void PivotManager::reReferenceIonosphere(
    const std::string& cons,
    const std::string& pivot,
    StateManager& state_manager,
    Eigen::VectorXd& x,
    Eigen::MatrixXd& P,
    const std::string& epoch_prefix) {

    if (!config_.isUncombinedEnabled()) return;

    auto log = log_manager_.getLogger("bssd_pivot_manager");

    const int new_piv_iono_idx = state_manager.getIonosphereIndex(pivot);
    if (new_piv_iono_idx < 0) return;
    const auto pi = static_cast<Eigen::Index>(new_piv_iono_idx);
    const double iono_piv = x(pi);

    // Single pass: collect group and transform state vector.
    std::vector<Eigen::Index> iono_group;
    for (const auto& [sat, idx] : state_manager.getIonosphereStates()) {
        if (systemName(systemOfSat(sat)) != cons) continue;
        const auto ii = static_cast<Eigen::Index>(idx);
        iono_group.push_back(ii);

        const double old_val = x(ii);
        x(ii) = (sat == pivot) ? 0.0 : (old_val - iono_piv);
        log->debug("{}  Iono handover {}: {:.4f} -> {:.4f}",
                   epoch_prefix, sat, old_val, x(ii));
    }

    applyCovarianceReReference(iono_group, pi, P);

    // Constant-velocity model: re-reference the companion iono rate states the
    // same way.  The slant iono (and thus its rate) is carried pivot-relative
    // under BSSD; when the pivot changes, Idot_i must move to the new pivot's
    // rate frame (Idot_i -= Idot_pivot, pivot -> 0) with its own covariance
    // S-transform, or a rate discontinuity is injected at every handover.  The
    // rate group is disjoint from the level group, so applying the two
    // S-transforms in sequence composes to the correct joint transform.
    if (config_.enableIonoRate()) {
        const int new_piv_rate_idx = state_manager.getIonosphereRateIndex(pivot);
        if (new_piv_rate_idx >= 0) {
            const auto rpi = static_cast<Eigen::Index>(new_piv_rate_idx);
            const double rate_piv = x(rpi);
            std::vector<Eigen::Index> rate_group;
            for (const auto& [sat, idx] : state_manager.getIonosphereRateStates()) {
                if (systemName(systemOfSat(sat)) != cons) continue;
                const auto ri = static_cast<Eigen::Index>(idx);
                rate_group.push_back(ri);
                const double old_val = x(ri);
                x(ri) = (sat == pivot) ? 0.0 : (old_val - rate_piv);
            }
            applyCovarianceReReference(rate_group, rpi, P);
        }
    }
}

// ===========================================================================
// Re-reference: satellite biases
// ===========================================================================

void PivotManager::reReferenceSatBiases(
    const std::string& cons,
    const std::string& pivot,
    StateManager& state_manager,
    Eigen::VectorXd& x,
    Eigen::MatrixXd& P,
    const std::string& epoch_prefix) {

    if (!config_.estimateSatBiases() || !config_.isUncombinedEnabled()) return;

    auto log = log_manager_.getLogger("bssd_pivot_manager");

    // Group sat bias states by signal within this constellation.
    std::map<std::string, std::vector<std::pair<std::string, Eigen::Index>>> sig_groups;
    std::map<std::string, Eigen::Index> sig_pivot_idx;

    for (const auto& [sb_key, sb_idx] : state_manager.getSatBiasStates()) {
        const auto bar = sb_key.find('|');
        if (bar == std::string::npos) continue;
        const std::string sat = sb_key.substr(0, bar);
        if (systemName(systemOfSat(sat)) != cons) continue;
        const std::string sig = sb_key.substr(bar + 1);
        const auto si = static_cast<Eigen::Index>(sb_idx);
        sig_groups[sig].emplace_back(sat, si);
        if (sat == pivot) sig_pivot_idx[sig] = si;
    }

    for (const auto& [sig, members] : sig_groups) {
        auto pi_it = sig_pivot_idx.find(sig);
        if (pi_it == sig_pivot_idx.end()) continue;
        const Eigen::Index pi = pi_it->second;
        const double piv_val = x(pi);

        // Single pass: collect group and transform state vector.
        std::vector<Eigen::Index> group_indices;
        for (const auto& [sat, si] : members) {
            group_indices.push_back(si);
            const double old_val = x(si);
            x(si) = (sat == pivot) ? 0.0 : (old_val - piv_val);
            log->debug("{}  SatBias handover {}: {:.4f} -> {:.4f}",
                       epoch_prefix, sat + "|" + sig, old_val, x(si));
        }

        applyCovarianceReReference(group_indices, pi, P);
    }
}

// ===========================================================================
// Main pivot handover
// ===========================================================================

void PivotManager::requestForcedHandover(const std::string& constellation,
                                          const std::string& reason,
                                          const std::set<std::string>& exclude_sats,
                                          const std::set<std::string>& reinflate_sats,
                                          const std::set<std::string>& avoid_sats) {
    auto log = log_manager_.getLogger("bssd_pivot_manager");
    log->warn("Forced pivot handover requested for {} ({}). "
              "Will be processed at next handlePivotHandover call.",
              constellation, reason);
    forced_handover_requests_.insert(constellation);
    if (!exclude_sats.empty()) {
        auto& ex = forced_handover_exclude_[constellation];
        ex.insert(exclude_sats.begin(), exclude_sats.end());
    }
    if (!reinflate_sats.empty()) {
        auto& rf = forced_handover_reinflate_[constellation];
        rf.insert(reinflate_sats.begin(), reinflate_sats.end());
    }
    if (!avoid_sats.empty()) forced_handover_avoid_[constellation].insert(avoid_sats.begin(), avoid_sats.end());
}

bool PivotManager::forcedHandoverCanLand(const std::string& constellation,
                                         const std::vector<PppObservation>& observations,
                                         const StateManager& state_manager,
                                         const std::set<std::string>& exclude_sats) const {
    std::map<std::string, SatInfo> sat_info;
    std::map<std::string, ConstellationInfo> cons_info;
    buildEpochMaps(observations, state_manager, sat_info, cons_info);
    markStateHolders(observations, state_manager, sat_info);
    // The election adds what a request still pending bars (handlePivotHandover).  With none left above the elevation
    // threshold it takes the best one with states at any elevation (pivotHoldingStates), so any elevation counts here.
    std::set<std::string> barred = exclude_sats;
    const auto pending = forced_handover_exclude_.find(constellation);
    if (pending != forced_handover_exclude_.end()) barred.insert(pending->second.begin(), pending->second.end());
    return !bestCandidate(constellation, sat_info, barred, false, true).empty();
}

void PivotManager::handlePivotHandover(
    const std::vector<PppObservation>& observations,
    StateManager& state_manager,
    const ObsInput& seed_input,
    const std::string& epoch_prefix,
    bool forced_only,
    const std::set<std::string>& exclude_sats) {

    auto log = log_manager_.getLogger("bssd_pivot_manager");

    // --- Build epoch snapshot (single pass over observations) ---
    std::map<std::string, SatInfo> sat_info;
    std::map<std::string, ConstellationInfo> cons_info;
    buildEpochMaps(observations, state_manager, sat_info, cons_info);
    markStateHolders(observations, state_manager, sat_info);
    markRoundingPivots(state_manager, sat_info);

    // Reset the per-epoch retired-pivot guard on each epoch's first-pass
    // handover (forced_only == false).  Within the epoch's rebuild loop the
    // forced re-entries (forced_only == true) then accumulate retirements,
    // so a satellite handed off this epoch can never be bounced back to on a
    // later pass.  This is what ends a post-fit handover flip-flop.
    if (!forced_only) {
        retired_pivots_this_epoch_.clear();
        // Smoother handover log is per-epoch; the first-pass handover marks the
        // epoch boundary (handlePivotHandover runs every BSSD epoch via
        // preparePivots).  Cleared here, populated by clean legs below.
        clean_handovers_.clear();
    }

    // Effective replacement-exclusion set: the caller-supplied set (MW
    // pre-filter path) unioned with the post-fit detector's per-request
    // excludes and every satellite already retired as a pivot this epoch.
    // Satellite IDs are constellation-prefixed, so a single flat set is
    // safe to share across constellations.
    std::set<std::string> effective_exclude = exclude_sats;
    for (const auto& [c, sats] : forced_handover_exclude_)
        effective_exclude.insert(sats.begin(), sats.end());
    for (const auto& [c, sats] : retired_pivots_this_epoch_)
        effective_exclude.insert(sats.begin(), sats.end());
    // The satellites to avoid are left out as well where another one above the elevation threshold will do.  Where
    // none is left they stay candidates: a pivot that asked to be replaced is worse than any of them.
    for (const auto& [c, sats] : forced_handover_avoid_) {
        std::set<std::string> without = effective_exclude;
        without.insert(sats.begin(), sats.end());
        const auto present = pivot_sat_.find(c);
        if (present != pivot_sat_.end()) without.insert(present->second);
        if (!bestCandidate(c, sat_info, without, true, config_.bssdPivotNeedsState()).empty())
            effective_exclude.insert(sats.begin(), sats.end());
        else
            log->info("{}BSSD forced handover in {}: every candidate is one to avoid ({} named); the election goes on "
                      "with them", epoch_prefix, c, sats.size());
    }

    // --- Sticky pivot selection with elevation hysteresis ---
    // @c effective_exclude is forwarded so the sticky/fallback selection
    // skips the disturbed pivot, the detector's co-disturbed outliers, and
    // any satellite already retired this epoch.
    auto new_pivot_sat = selectPivotCandidates(cons_info, sat_info, effective_exclude);
    keepPivotsWithGoodStates(new_pivot_sat, sat_info, effective_exclude, epoch_prefix);

    // First BSSD epoch: just record pivots, no handover needed.
    if (pivot_sat_.empty()) {
        pivot_sat_ = new_pivot_sat;
        for (const auto& [cons, sat] : pivot_sat_) {
            auto si_it = sat_info.find(sat);
            const double el = (si_it != sat_info.end()) ? si_it->second.elevation : -1.0;
            const double sc = (si_it != sat_info.end())
                                  ? scorePivotCandidate(sat, si_it->second) : 0.0;
            log->info("{}BSSD initial pivot for {}: {} (elev={:.1f}, score={:.2f}, phase_sigs={})",
                      epoch_prefix, cons, sat, el, sc,
                      (si_it != sat_info.end()) ? si_it->second.phase_sig_count : 0);
        }
        return;
    }

    // --- Collect phase signal types ---
    const auto phase_sigs = collectPhaseSignals(observations);

    Eigen::VectorXd x = state_manager.getStateVector();
    Eigen::MatrixXd P = state_manager.getCovariance();
    bool state_modified = false;
    bool cov_modified   = false;

    const double pivot_min_el = config_.getBssdPivotMinElevation();
    // The ambiguity basis decides how the old pivot's columns are re-seeded and
    // which columns are orphaned; satelliteAmbiguityColumns resolves the rest.
    const bool nlwl = config_.getStateAmbiguityBasis() == StateAmbiguityBasis::NlWl;

    // Code-detected handovers carry a per-constellation set of non-pivot
    // satellites whose iono / sat-bias state absorbed the pivot's code bias.
    // The set is captured here as the forced request is consumed; the
    // re-inflation itself runs after the lossless re-reference has been
    // written back.  Re-inflating the local @c P before the @c T·P·Tᵀ would
    // corrupt the re-reference, and re-inflating after the commit reuses
    // StateManager's value-preserving, pivot-skipping primitive unchanged.
    std::map<std::string, std::set<std::string>> reinflate_pending;

    for (auto& [cons, pivot] : new_pivot_sat) {
        const std::string& old_pivot = pivot_sat_.count(cons)
                                     ? pivot_sat_.at(cons) : pivot;

        // --- Check for pivot disturbance ---
        // Only the *current* pivot (old_pivot) can be disturbed: its
        // frozen (0, 0) state may have been corrupted by an external
        // mechanism (cycle-slip reset, outlier handler, etc.).
        //
        // The candidate (pivot) from selectPivotCandidates is a regular
        // non-pivot satellite with nonzero ambiguity and variance;
        // checking it would always report "disturbed" and trigger a
        // spurious recovery search.
        //
        // When the candidate differs from the old pivot (the old pivot fell
        // below the elevation threshold, was excluded, or has an outlier-stale
        // ephemeris), the recovery search is not needed: the lossless
        // handover below handles the change.
        //
        // Forced-handover requests come from external detectors (KF
        // post-fit residual analyzer) when a pivot's *observation* has
        // slipped while its filter state remains intact.  The constellation
        // is treated as if isPivotDisturbed had returned true, so the
        // handleDisturbedPivot recovery path runs end to end: it picks a
        // replacement and control falls through to the lossless
        // re-referencing block below.  The request is consumed whether or
        // not a replacement is found; the detector re-issues it each epoch
        // it still wants the handover.
        //
        // The disturbance check is suppressed in @c forced_only mode
        // (same-epoch rebuild re-entry): only explicit KF requests are
        // honoured there, and disturbance is not re-detected on a pivot
        // whose ambiguity an in-rebuild outlier handler has just modified.
        // Re-detecting there causes cascading handovers, which the
        // same-epoch gate exists to prevent.
        const bool forced = forced_handover_requests_.count(cons) > 0;
        const bool disturbed = !forced_only
            && isPivotDisturbed(old_pivot, phase_sigs, state_manager, x, P);

        // Consume the forced request (and its stashed exclusions) as soon as
        // this constellation is handled.  effective_exclude was snapshotted
        // before the loop, so erasing here does not affect this pass's
        // selection.  Consuming here, and not only inside the sticky
        // disturbance branch below, keeps the request from lingering when the
        // candidate selection has already moved the pivot off an excluded old
        // pivot; a lingering request would fire a spurious handover off the
        // new, healthy pivot on the following pass.  The detector re-issues a
        // request each pass it still wants the handover.
        if (forced) {
            forced_handover_requests_.erase(cons);
            forced_handover_exclude_.erase(cons);
            forced_handover_avoid_.erase(cons);
            auto rf_it = forced_handover_reinflate_.find(cons);
            if (rf_it != forced_handover_reinflate_.end()) {
                reinflate_pending[cons] = std::move(rf_it->second);
                forced_handover_reinflate_.erase(rf_it);
            }
        }

        // A restart of the pivot's third signal alone keeps the pivot (third_signal_restart_scope).
        if (pivot == old_pivot && disturbed && !forced
            && thirdSignalRestartOnPivot_(cons, old_pivot, sat_info, phase_sigs, state_manager, x, P, epoch_prefix)) {
            state_modified = true;
            cov_modified   = true;
            continue;
        }

        if (pivot == old_pivot && (forced || disturbed)) {
            if (forced) {
                log->warn("{}BSSD pivot {} in {}: forced handover honored "
                          "(KF-detected pivot slip)",
                          epoch_prefix, old_pivot, cons);
            }
            if (!handleDisturbedPivot(cons, pivot, sat_info, phase_sigs,
                                      state_manager, x, P, epoch_prefix,
                                      effective_exclude)) {
                // Re-zeroed in place, no handover.
                state_modified = true;
                cov_modified   = true;
                continue;
            }
            // pivot was updated to the replacement; fall through to the handover.
        }

        if (pivot == old_pivot) continue;

        // The outgoing pivot is retired for the remainder of this epoch so a
        // later rebuild pass cannot bounce the SD-frame anchor back to it.
        retired_pivots_this_epoch_[cons].insert(old_pivot);
        noteStatelessHandover(cons, old_pivot, pivot, sat_info, epoch_prefix);

        // --- Lossless handover ---
        const bool was_disturbed = isPivotDisturbed(old_pivot, phase_sigs,
                                                     state_manager, x, P);
        auto si_old = sat_info.find(old_pivot);
        auto si_new = sat_info.find(pivot);
        const double new_score = (si_new != sat_info.end())
                                     ? scorePivotCandidate(pivot, si_new->second) : 0.0;
        log->info("{}BSSD pivot handover for {}: {} -> {} "
                  "(old elev={:.1f}, new elev={:.1f}, score={:.2f}, threshold={:.1f}, disturbed={})",
                  epoch_prefix, cons, old_pivot, pivot,
                  (si_old != sat_info.end()) ? si_old->second.elevation : -1.0,
                  (si_new != sat_info.end()) ? si_new->second.elevation : -1.0,
                  new_score, pivot_min_el, was_disturbed ? "yes" : "no");

        // Record clean handovers (undisturbed, non-forced datum change) for the
        // RTS smoother.  Only these are losslessly invertible back to the old
        // pivot: a forced or disturbed handover fires because the old pivot's
        // ambiguity slipped (discontinuous across the epoch), so the smoother
        // segments there instead.  The pair stores a copy of old_pivot, which
        // is a reference whose target changes when pivot_sat_ is overwritten
        // below (P2-1).
        if (!forced && !disturbed && !was_disturbed) {
            clean_handovers_[cons] = { old_pivot, pivot };
        }

        reReferenceAmbiguities(cons, pivot, phase_sigs,
                               state_manager, x, P, epoch_prefix);
        reReferenceIonosphere(cons, pivot, state_manager, x, P, epoch_prefix);
        reReferenceSatBiases(cons, pivot, state_manager, x, P, epoch_prefix);

        // When the old pivot was disturbed, its ambiguity values may be
        // corrupt (frozen at 0 but with inflated variance).  After
        // re-referencing they become  0 − x(new_pivot),  which is incorrect.
        // They are re-seeded from SD observations so the KF starts from a
        // consistent state instead of producing large innovations that
        // cascade through many outlier passes.  Per band the SD seed is
        // computed here; an NL/WL column is marked for re-seed, which the
        // NL/WL seeding owner (MeasurementModel::ensureNlWlAmbiguities) performs
        // in cycles against the new pivot's absolute seed in this epoch's
        // pre-pass, the same route as an orphaned column below.
        if (was_disturbed) {
            const double amb_std = config_.getInitialStd().ambiguity;
            const PppObservation* obs_old = nullptr;
            const PppObservation* obs_new = nullptr;
            for (const auto& obs : observations) {
                if (obs.satellite == old_pivot) obs_old = &obs;
                if (obs.satellite == pivot)     obs_new = &obs;
                if (obs_old && obs_new) break;
            }

            for (const auto& col : satelliteAmbiguityColumns(state_manager, old_pivot, &phase_sigs)) {
                const std::string& key = col.key;
                const auto aidx = static_cast<Eigen::Index>(col.index);

                if (nlwl) {
                    log->info("{}  Re-seed disturbed {}: {:.4f} -> pending NL/WL re-seed (std={:.1f})",
                              epoch_prefix, key, x(aidx), amb_std);
                    P.row(aidx).setZero();
                    P.col(aidx).setZero();
                    P(aidx, aidx) = amb_std * amb_std;
                    state_manager.markAmbiguityPendingReseed(key);
                    continue;
                }

                const std::string& sig = col.kind;
                double sd_seed = 0.0;
                if (obs_old && obs_new) {
                    // The new pivot may use a different tracking attribute
                    // on the same band (e.g. L1W vs L1C).  Find the
                    // actual signal for a correct absolute seed.
                    std::string new_sig = sig;
                    if (!obs_new->observed.count(sig) && sig.size() >= 2) {
                        const std::string band = sig.substr(0, 2);
                        for (const auto& [s, v] : obs_new->observed) {
                            if (s.size() >= 2 && s.substr(0, 2) == band) {
                                new_sig = s;
                                break;
                            }
                        }
                    }
                    sd_seed = seedAmbiguityOfState(seed_input, state_manager, x, *obs_old, sig)
                            - seedAmbiguityOfState(seed_input, state_manager, x, *obs_new, new_sig);
                }

                log->info("{}  Re-seed disturbed {}: {:.4f} -> {:.4f} (std={:.1f})",
                          epoch_prefix, key, x(aidx), sd_seed, amb_std);
                x(aidx) = sd_seed;
                P.row(aidx).setZero();
                P.col(aidx).setZero();
                P(aidx, aidx) = amb_std * amb_std;
            }
        }

        // --- Reset orphaned ambiguities for signals the new pivot lacks ---
        // After re-referencing, any phase signal for which the new pivot
        // has no ambiguity state is still referenced to the old pivot.
        // Even if the new pivot covers the same band (e.g. L1W covers L1),
        // the SD ambiguity was parameterized as N(sat) - N(old_pivot) and
        // must be reset so ensureRequiredStates() can re-seed it as
        // N(sat) - N(new_pivot) using band-matched observations.  Per band an
        // orphan is a phase signal the new pivot does not observe; under NL/WL
        // it is a column kind (NL_<b>, WL_<a>_<b>) the new pivot holds no
        // column of, which reReferenceAmbiguities therefore did not move.
        if (nlwl) {
            std::set<std::string> pivot_kinds;
            for (const auto& c : satelliteAmbiguityColumns(state_manager, pivot))
                pivot_kinds.insert(c.kind);

            const double amb_std = config_.getInitialStd().ambiguity;
            for (const auto& [amb_key, amb_idx] : state_manager.getAmbiguities()) {
                if (!StateKeys::isNlAmbiguityKey(amb_key)
                    && !StateKeys::isWlAmbiguityKey(amb_key)) continue;
                const auto parts = StateKeys::parseAmbiguityKey(amb_key);
                if (!parts || pivot_kinds.count(parts->signal)) continue;
                if (systemName(systemOfSat(parts->satellite)) != cons) continue;

                const auto aidx = static_cast<Eigen::Index>(amb_idx);
                log->info("{}  Orphaned ambiguity {} (new pivot {} lacks {}): "
                          "resetting for re-seed (old={:.4f})",
                          epoch_prefix, amb_key, pivot, parts->signal, x(aidx));
                P.row(aidx).setZero();
                P.col(aidx).setZero();
                P(aidx, aidx) = amb_std * amb_std;
                state_manager.markAmbiguityPendingReseed(amb_key);
            }
        } else {
            // Collect the new pivot's exact phase signal types.
            std::set<std::string> pivot_phase_sigs;
            for (const auto& obs : observations) {
                if (obs.satellite != pivot) continue;
                for (const auto& [sig, val] : obs.observed)
                    if (obsTypeOf(sig) == ObsType::Phase)
                        pivot_phase_sigs.insert(sig);
                break;
            }

            const double amb_std = config_.getInitialStd().ambiguity;
            for (const auto& sig : phase_sigs) {
                // The new pivot has this exact signal; reReferenceAmbiguities
                // already handled it.
                if (pivot_phase_sigs.count(sig)) continue;

                // All same-constellation ambiguities for this signal are
                // orphaned (still referenced to the old pivot).
                for (const auto& [amb_key, amb_idx] : state_manager.getAmbiguities()) {
                    const auto us = amb_key.find('_');
                    if (us == std::string::npos) continue;
                    const std::string amb_sat = amb_key.substr(0, us);
                    const std::string amb_sig = amb_key.substr(us + 1);
                    if (amb_sig != sig) continue;
                    if (systemName(systemOfSat(amb_sat)) != cons) continue;

                    const auto aidx = static_cast<Eigen::Index>(amb_idx);
                    log->info("{}  Orphaned ambiguity {} (new pivot {} lacks {}): "
                              "resetting for re-seed (old={:.4f})",
                              epoch_prefix, amb_key, pivot, sig, x(aidx));
                    P.row(aidx).setZero();
                    P.col(aidx).setZero();
                    P(aidx, aidx) = amb_std * amb_std;
                    state_manager.markAmbiguityPendingReseed(amb_key);
                }
            }
        }

        state_modified = true;
        cov_modified   = true;
    }

    if (state_modified) state_manager.setStateVector(x);
    if (cov_modified)   state_manager.setCovariance(P);

    pivot_sat_ = new_pivot_sat;

    // --- Post-handover code-domain state scrub --------------------------
    // Re-inflate the iono / sat-bias covariance of the non-pivot satellites
    // whose state absorbed a coherent pivot-side code bias before this forced
    // handover.  This runs after the re-referenced covariance is committed
    // above, so these StateManager primitives operate on the new SD frame.
    // They preserve the (re-labelled) state value and break only the
    // covariance partition, so the new frame re-estimates the contaminated
    // states over the next few epochs instead of carrying a converged but
    // wrong value under a tight P, which makes code-only pivot outliers recur
    // every epoch.  The primitives skip frozen pivots via their internal
    // diag==0 guard; the newly elected pivot is also skipped explicitly to
    // avoid a refusal log line.  No-op when there was no code contamination
    // (reinflate_pending empty) or the feature is disabled; the iono and
    // sat-bias branches do nothing when those states do not exist (e.g.
    // combined-IF or phase-present runs).
    const auto& sr_cfg = config_.getSlipStateReinflationConfig();
    if (sr_cfg.enabled) {
        for (const auto& [cons, sats] : reinflate_pending) {
            auto piv_it = pivot_sat_.find(cons);
            const std::string new_piv =
                (piv_it != pivot_sat_.end()) ? piv_it->second : std::string();
            std::string scrubbed;
            for (const auto& sat : sats) {
                if (sat == new_piv) continue;  // now the frozen datum
                if (sr_cfg.iono_std_m > 0.0) {
                    state_manager.reinflateIonosphereVariance(
                        sat, sr_cfg.iono_std_m * sr_cfg.iono_std_m);
                    // Constant-velocity model: decorrelate the companion rate too,
                    // else the CV coupling I(k+1)=I(k)+dt*Idot re-injects the stale
                    // contaminated rate into the just-loosened level (no-op when
                    // enableIonoRate is off; 0.0 => initial_std.ionosphere_rate).
                    state_manager.reinflateIonosphereRateVariance(sat, 0.0);
                }
                if (sr_cfg.sat_bias_std_m > 0.0)
                    state_manager.reinflateSatBiasVariancesForSat(
                        sat, sr_cfg.sat_bias_std_m * sr_cfg.sat_bias_std_m);
                if (!scrubbed.empty()) scrubbed += ",";
                scrubbed += sat;
            }
            if (!scrubbed.empty())
                log->info("{}Code-handover state scrub for {}: re-inflated "
                          "iono/sat-bias variance on {} (iono_std={:.2f} m, "
                          "sb_std={:.2f} m) so the new SD frame re-estimates the "
                          "absorbed pivot code bias",
                          epoch_prefix, cons, scrubbed,
                          sr_cfg.iono_std_m, sr_cfg.sat_bias_std_m);
        }
    }
}

// ===========================================================================
// Freeze pivot covariances
// ===========================================================================

void PivotManager::freezePivotAmbiguityCovariance(StateManager& state_manager) {
    if (pivot_sat_.empty()) return;

    Eigen::MatrixXd Pf = state_manager.getCovariance();
    bool any_frozen = false;
    for (const auto& [cons, piv] : pivot_sat_) {
        for (const auto& col : satelliteAmbiguityColumns(state_manager, piv)) {
            const auto aidx = static_cast<Eigen::Index>(col.index);
            if (Pf(aidx, aidx) != 0.0) {
                Pf.row(aidx).setZero();
                Pf.col(aidx).setZero();
                any_frozen = true;
            }
        }
    }
    if (any_frozen) state_manager.setCovariance(Pf);
}

void PivotManager::freezePivotIonoAndBiasCovariance(StateManager& state_manager) {
    if (pivot_sat_.empty()) return;

    // Always register the pivot list with StateManager so process noise
    // is suppressed for *all* frozen pivot states (ambiguities, iono,
    // sat-biases).  This runs in every BSSD mode: the ambiguity freeze
    // prevents the spurious-handover flip-flop, and pivot ambiguities
    // exist in both PPP IF combined and PPP-RTK uncombined modes.
    std::set<std::string> frozen_sats;
    for (const auto& [cons, piv] : pivot_sat_)
        frozen_sats.insert(piv);
    state_manager.setFrozenPivotSatellites(frozen_sats);

    // Iono and sat-bias states exist only in uncombined mode, so their P
    // entries are zeroed only there.
    if (!config_.isUncombinedEnabled()) return;

    Eigen::MatrixXd Pf = state_manager.getCovariance();
    bool any_frozen = false;
    for (const auto& [cons, piv] : pivot_sat_) {
        // Freeze ionosphere
        const int iono_idx = state_manager.getIonosphereIndex(piv);
        if (iono_idx >= 0) {
            const auto idx = static_cast<Eigen::Index>(iono_idx);
            if (Pf(idx, idx) != 0.0) {
                Pf.row(idx).setZero();
                Pf.col(idx).setZero();
                any_frozen = true;
            }
        }

        // Freeze companion iono rate (constant-velocity model): the pivot's
        // Idot is held at (0,0) alongside the level, else its process noise /
        // coupling would re-drive the pivot level off the SD datum.
        if (config_.enableIonoRate()) {
            const int rate_idx = state_manager.getIonosphereRateIndex(piv);
            if (rate_idx >= 0) {
                const auto ridx = static_cast<Eigen::Index>(rate_idx);
                if (ridx < Pf.rows() && Pf(ridx, ridx) != 0.0) {
                    Pf.row(ridx).setZero();
                    Pf.col(ridx).setZero();
                    any_frozen = true;
                }
            }
        }

        // Freeze satellite biases
        for (const auto& [sb_key, sb_raw_idx] : state_manager.getSatBiasStates()) {
            if (sb_key.compare(0, piv.size() + 1, piv + "|") != 0) continue;
            const auto si = static_cast<Eigen::Index>(sb_raw_idx);
            if (si < Pf.rows() && Pf(si, si) != 0.0) {
                Pf.row(si).setZero();
                Pf.col(si).setZero();
                any_frozen = true;
            }
        }
    }
    if (any_frozen) state_manager.setCovariance(Pf);
}

// ===========================================================================
// Gap-recovery: forget all sticky pivots
// ===========================================================================

void PivotManager::dropAllPivots(StateManager& state_manager) {
    auto log = log_manager_.getLogger("pivot_manager");
    const auto n_pivots  = pivot_sat_.size();
    const auto n_forced  = forced_handover_requests_.size();

    pivot_sat_.clear();
    forced_handover_requests_.clear();
    forced_handover_exclude_.clear();
    forced_handover_avoid_.clear();
    forced_handover_reinflate_.clear();
    retired_pivots_this_epoch_.clear();
    clean_handovers_.clear();
    state_manager.setFrozenPivotSatellites({});

    if (log) {
        log->info("Dropped all BSSD pivots (was: {} cons, "
                  "{} forced-handover requests); next epoch will elect fresh pivots",
                  n_pivots, n_forced);
    }
}

} // namespace GnssProcessor
