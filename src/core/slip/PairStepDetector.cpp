/**
 * @file PairStepDetector.cpp
 * @brief The user's slip test on two phases of one frequency (@ref PairStepDetector.hpp).
 */

#include "slip/PairStepDetector.hpp"
#include "common/GnssIdentity.hpp"

#include <cmath>
#include <fmt/format.h>
#include <utility>

namespace GnssProcessor {

namespace {

/// A phase as observed (cycles); NaN when the satellite does not have it.
double observedPhase(const PppObservation& obs, const char* signal) {
    const auto it = obs.raw_observed.find(signal);
    return it != obs.raw_observed.end() ? it->second : std::numeric_limits<double>::quiet_NaN();
}

/// The user takes every phase the pair asks for.
bool takesPhases(const PppObservation& obs, const PairStepRow& row) {
    for (const char* signal : row.taken)
        if (!obs.observed.count(signal) || !std::isfinite(observedPhase(obs, signal))) return false;
    return true;
}

/// The pair's other phase at this epoch; nullptr when the satellite has none.
const char* partnerOf(const PppObservation& obs, const PairStepRow& row) {
    for (const char* signal : row.partners)
        if (signal && std::isfinite(observedPhase(obs, signal))) return signal;
    return nullptr;
}

/// The receiver reports a loss of lock on one of the pair's phases.
bool lockLost(const PppObservation& obs, const PairStepRow& row, const char* partner, int mask) {
    for (const char* signal : { row.taken[0], row.taken[1], partner }) {
        const auto it = obs.lli_flags.find(signal);
        if (it != obs.lli_flags.end() && (it->second & mask) != 0) return true;
    }
    return false;
}

} // namespace

bool PairStepDetector::armed(const CycleSlipConfig& config) {
    for (const PairStepRow& row : kPairSteps)
        if (config.*row.bound_cyc > 0.0) return true;
    return false;
}

std::vector<PairStep> PairStepDetector::detect(const std::vector<PppObservation>& observations, double t_s, double dt_s,
                                               bool gap, const CycleSlipConfig& config) {
    const bool in_a_row = !gap && std::abs(t_s - before_t_s_ - dt_s) < 1e-3;   // false at the first epoch (NaN)
    before_t_s_ = t_s;

    std::vector<PairStep> steps;
    for (std::size_t r = 0; r < kPairStepCount; ++r) {
        const PairStepRow& row   = kPairSteps[r];
        const double       bound = config.*row.bound_cyc;
        if (!(bound > 0.0)) continue;
        PairStepCounters& c = counters_[r];
        std::map<std::string, Difference> now;
        for (const PppObservation& obs : observations) {
            if (systemOfSat(obs.satellite) != row.system || !takesPhases(obs, row)) continue;
            const char* const partner = partnerOf(obs, row);
            if (!partner) {
                ++c.no_partner;
                continue;
            }
            const double difference = observedPhase(obs, row.phase) - observedPhase(obs, partner);
            now[obs.satellite] = Difference{ partner, difference };

            const auto before = before_[r].find(obs.satellite);
            if (!in_a_row || before == before_[r].end() || before->second.partner != partner) {
                ++c.openings;
                continue;
            }
            if (lockLost(obs, row, partner, config.lli_slip_mask)) {
                ++c.lock_bits;
                continue;
            }
            ++c.tests;
            const double step = difference - before->second.cycles;
            if (std::abs(step) < bound) continue;
            ++c.flags[obs.satellite];
            steps.push_back(PairStep{ obs.satellite, &row, partner, step, bound, obs.elevation });
        }
        before_[r] = std::move(now);
    }
    return steps;
}

std::string PairStepDetector::summary(const CycleSlipConfig& config) const {
    std::string out;
    for (std::size_t r = 0; r < kPairStepCount; ++r) {
        const PairStepRow& row   = kPairSteps[r];
        const double       bound = config.*row.bound_cyc;
        if (!(bound > 0.0)) continue;
        std::string partners;
        for (const char* signal : row.partners)
            if (signal) partners += (partners.empty() ? "" : "/") + std::string(signal);
        const PairStepCounters& c = counters_[r];
        long long   n = 0;
        std::string by_satellite;
        for (const auto& [sat, k] : c.flags) {
            n += k;
            by_satellite += fmt::format("{}{} {}", by_satellite.empty() ? ": " : ", ", sat, k);
        }
        out += fmt::format("{}{} less {}, bound {:.2f} cycle: {} test(s), {} opening(s), {} left to a loss-of-lock bit, {} "
                           "satellite-epoch(s) without the second phase, {} flag(s){}",
                           out.empty() ? "" : "; ", row.phase, partners, bound, c.tests, c.openings, c.lock_bits,
                           c.no_partner, n, by_satellite);
    }
    return out;
}

bool PairStepDetector::neverTested(const CycleSlipConfig& config) const {
    for (std::size_t r = 0; r < kPairStepCount; ++r) {
        const PairStepCounters& c = counters_[r];
        const bool no_second_phase = c.no_partner > 0 && c.openings == 0;
        if (config.*kPairSteps[r].bound_cyc > 0.0 && c.tests == 0 && !no_second_phase) return true;
    }
    return false;
}

} // namespace GnssProcessor
