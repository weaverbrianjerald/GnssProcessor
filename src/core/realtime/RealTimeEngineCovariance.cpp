/**
 * @file RealTimeEngineCovariance.cpp
 * @brief The judgment of the filter's covariance at every epoch, and the answer to one that is not valid.
 *
 * Every step of the epoch keeps the covariance valid in exact arithmetic.  In double precision an update can lose it,
 * and the receiver then states a sigma of zero while its position runs away (card CVG).  @ref
 * RealTimeEngine::guardCovariance_ judges the whole matrix: a check of the variances alone comes minutes late or not at
 * all.  It does so twice an epoch.  Before the integer step, because the updates lose the matrix and an integer held on a
 * lost one outlives the epoch; and after the last step that writes it.  A valid matrix is only read, so the engine's
 * output does not depend on the guard unless it acts.
 *
 * Two answers:
 *  - **rounding:** the size of an update's rounding, from the largest variance that an update of the epoch has read, is
 *    added to the variance of every ambiguity.  Held integers stay;
 *  - **a larger loss:** the satellites that carry it start anew, one after the other, until the matrix is valid, and their
 *    held pairs are forgotten.  Where a state that belongs to no satellite carries it, the whole covariance starts anew.
 *
 * Each is an event: a line in the log, a mark in the satellite table, counters and a line at the run's end.
 */

#include "realtime/RealTimeEngine.hpp"

#include "common/GnssIdentity.hpp"
#include "filter/CovarianceRounding.hpp"
#include "filter/StateKeySchema.hpp"

#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace GnssProcessor {

namespace {

/// A state that belongs to one satellite: its ambiguity on a signal, or its slant ionosphere.
struct SatelliteState {
    std::string satellite;
    std::string signal;               ///< The ambiguity's signal; empty for the ionosphere.
    double      initial_variance{};   ///< What it starts anew with (m^2).
};

/// The ambiguities and slant ionospheres of the filter, by state index.
std::map<Eigen::Index, SatelliteState> satelliteStates(const StateManager& states, const GnssConfig& config) {
    std::map<Eigen::Index, SatelliteState> out;
    const double ambiguity = config.getAmbiguityStd(), ionosphere = config.getInitialStd().ionosphere;
    for (const auto& [key, index] : states.getAmbiguities())
        if (const auto parts = StateKeys::parseAmbiguityKey(key))
            out[static_cast<Eigen::Index>(index)] = { parts->satellite, parts->signal, ambiguity * ambiguity };
    for (const auto& [satellite, index] : states.getIonosphereStates())
        out[static_cast<Eigen::Index>(index)] = { satellite, {}, ionosphere * ionosphere };
    return out;
}

}  // namespace

void RealTimeEngine::guardCovariance_(RtEpochContext& ctx, CovarianceGuardStep step) {
    if (!kalman_filter_ || !state_manager_) return;
    const bool end_of_epoch = step == CovarianceGuardStep::EndOfEpoch;
    const double largest_read =
        end_of_epoch ? kalman_filter_->takeLargestVarianceRead() : kalman_filter_->largestVarianceRead();
    CovarianceGuardCounters& c = covariance_guard_;
    if (!covarianceIsValid(state_manager_->getCovariance())) {
        if (!ctx.covariance_lost) {
            ++c.epochs;
            if (!end_of_epoch) ++c.before_integers;
        }
        ctx.covariance_lost = true;
        answerLostCovariance_(ctx, largest_read);
    }
    if (end_of_epoch) {
        c.in_a_row = ctx.covariance_lost ? c.in_a_row + 1 : 0;
        c.longest_run = std::max(c.longest_run, c.in_a_row);
    }
}

void RealTimeEngine::answerLostCovariance_(const RtEpochContext& ctx, double largest_read) {
    const Eigen::MatrixXd P = state_manager_->getCovariance();
    CovarianceGuardCounters& c = covariance_guard_;
    auto log = log_manager_.getLogger("rt_engine");
    const std::vector<std::string> labels = state_manager_->getStateLabels();
    const auto labelOf = [&labels](Eigen::Index i) {
        return i >= 0 && static_cast<std::size_t>(i) < labels.size() ? labels[static_cast<std::size_t>(i)] : std::string("?");
    };

    std::vector<Eigen::Index> ambiguities;
    for (const auto& [key, index] : state_manager_->getAmbiguities())
        ambiguities.push_back(static_cast<Eigen::Index>(index));
    const double size = updateRounding(largest_read);
    Eigen::MatrixXd widened = P;
    addVariance(widened, ambiguities, size);
    if (covarianceIsValid(widened)) {
        state_manager_->setCovariance(widened);
        ++c.widened;
        const Eigen::Index weakest = weakestState(P);
        if (const std::string key = guardEventKey_(weakest); !key.empty()) noteConsumerSatEvent_(key, "cov_rounding");
        log->warn("{}Covariance not valid, by rounding ({} carries most of it): {:.1e} m2 added to every ambiguity's "
                  "variance (largest variance read this epoch {:.1e} m2)",
                  ctx.epoch_prefix, labelOf(weakest), size, largest_read);
        return;
    }
    if (restartWeakSatellites_(ctx, widened, labels)) return;

    ++c.restarted_whole;
    kalman_filter_->restartCovariance(ctx.epoch_prefix);
    forgetAllHeldPairs_();
    log->error("{}Covariance not valid: every state starts anew at its value, held pairs are forgotten", ctx.epoch_prefix);
}

bool RealTimeEngine::restartWeakSatellites_(const RtEpochContext& ctx, Eigen::MatrixXd P,
                                            const std::vector<std::string>& labels) {
    const std::map<Eigen::Index, SatelliteState> states = satelliteStates(*state_manager_, config_);
    std::set<std::string> restarted;
    std::string named;
    while (!covarianceIsValid(P)) {
        const Eigen::Index weakest = weakestState(P);
        const auto owner = states.find(weakest);
        if (owner == states.end() || !restarted.insert(owner->second.satellite).second) return false;
        named += (named.empty() ? "" : ", ") + owner->second.satellite + " ("
               + labels.at(static_cast<std::size_t>(weakest)) + ")";
        for (const auto& [index, state] : states) {
            if (state.satellite != owner->second.satellite || P(index, index) == 0.0) continue;   // a frozen reference stays
            P.row(index).setZero();
            P.col(index).setZero();
            P(index, index) = state.initial_variance;
        }
    }
    state_manager_->setCovariance(P);
    for (const auto& [index, state] : states) {
        if (state.signal.empty() || !restarted.count(state.satellite) || P(index, index) == 0.0) continue;
        // A new arc: seeded again from the next epoch's observations, its generation counted.
        state_manager_->resetAmbiguity(StateKeys::makeAmbiguityKey(state.satellite, state.signal), config_.getAmbiguityStd());
        noteConsumerSatEvent_(state.satellite + "|" + state.signal, "cov_restart");
    }
    if (ambiguity_resolver_) ambiguity_resolver_->forgetHeldPairs(restarted);
    CovarianceGuardCounters& c = covariance_guard_;
    ++c.restarted;
    c.satellites_restarted += static_cast<long long>(restarted.size());
    log_manager_.getLogger("rt_engine")->error(
        "{}Covariance not valid, by more than rounding: {} start(s) anew, held pairs forgotten: {}",
        ctx.epoch_prefix, restarted.size(), named);
    return true;
}

void RealTimeEngine::forgetAllHeldPairs_() {
    std::set<std::string> satellites;
    for (const auto& [index, state] : satelliteStates(*state_manager_, config_)) {
        satellites.insert(state.satellite);
        if (!state.signal.empty()) noteConsumerSatEvent_(state.satellite + "|" + state.signal, "cov_restart");
    }
    if (ambiguity_resolver_) ambiguity_resolver_->forgetHeldPairs(satellites);
}

std::string RealTimeEngine::guardEventKey_(Eigen::Index state) const {
    for (const auto& [key, index] : state_manager_->getAmbiguities())
        if (static_cast<Eigen::Index>(index) == state)
            if (const auto parts = StateKeys::parseAmbiguityKey(key)) return parts->satellite + "|" + parts->signal;
    return {};
}

void RealTimeEngine::logCovarianceGuardSummary(const char* tag) const {
    const CovarianceGuardCounters& c = covariance_guard_;
    if (c.epochs == 0) return;   // silent while every matrix was valid
    log_manager_.getLogger("rt_engine")->warn(
        "[RT] [{}] Covariance guard: not valid in {} epoch(s), {} of them before the integer step, longest run {} epoch(s); "
        "answers: variances widened by rounding {}, satellites started anew {} ({} satellite(s)), whole filter started anew {}",
        tag, c.epochs, c.before_integers, c.longest_run, c.widened, c.restarted, c.satellites_restarted, c.restarted_whole);
}

} // namespace GnssProcessor
