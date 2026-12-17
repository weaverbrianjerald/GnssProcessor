/**
 * @file Pace.cpp
 * @brief The producer's side of a live rehearsal (see network/driver/Pace.hpp).
 */
#include "network/driver/Pace.hpp"

#include "config/PaceConfig.hpp"

#include <fmt/format.h>

#include <algorithm>
#include <cmath>

namespace GnssProcessor {

namespace {

constexpr double kWeekSeconds = 604800.0;
constexpr double kStartTolS = 1e-3;   // the start offset is reached on the millisecond grid

bool beforeStart(const NetworkPace& pace, double epoch_s) {
    return epoch_s < pace.start_s - kStartTolS;
}

std::string weekTow(double s) {
    const long week = static_cast<long>(std::floor(s / kWeekSeconds));
    return fmt::format("week {} tow {:.1f}", week, s - static_cast<double>(week) * kWeekSeconds);
}

}  // namespace

NetworkPace networkPaceOf(const NetworkPaceConfig* cfg, double run_start_s) {
    NetworkPace p;
    p.clock = paceClockOf(cfg);
    p.start_s = std::max(p.clock.anchor_data_s, run_start_s);
    if (cfg != nullptr && cfg->stalls()) {
        p.stall_at_s = cfg->stall_at_gps_s;
        p.stall_s = cfg->stall_s;
    }
    return p;
}

void networkPaceBefore(NetworkPace& pace, double epoch_s, const std::function<double()>& now,
                       const std::function<void(double)>& sleep) {
    if (!pace.clock.armed()) return;
    if (beforeStart(pace, epoch_s)) {   // before the rehearsal's window or the run's own start
        ++pace.before_start;
        return;
    }
    ++pace.epochs;
    double until = epoch_s;
    if (pace.stall_at_s > 0.0 && !pace.stalled && epoch_s >= pace.stall_at_s - 1e-6) {
        pace.stalled = true;   // once: this epoch is written stall_s late, the ones after catch up
        pace.stalled_at_s = epoch_s;
        until = epoch_s + pace.stall_s;
    }
    const double past = paceWaitUntil(pace.clock, until, now, sleep);
    if (past > 0.0) {
        ++pace.behind;
        pace.largest_behind_s = std::max(pace.largest_behind_s, past);
    } else {
        ++pace.waited;
    }
}

void networkPaceAfter(NetworkPace& pace, double epoch_s, double wall_s) {
    if (!pace.clock.armed() || beforeStart(pace, epoch_s)) return;
    pace.written_after_s.push_back(paceAgeOf(pace.clock, epoch_s, wall_s));
}

std::string networkPaceRunEndLine(const NetworkPace& pace) {
    if (!pace.clock.armed()) return {};
    std::vector<double> w = pace.written_after_s;
    std::sort(w.begin(), w.end());
    const double median = w.empty() ? 0.0 : w[w.size() / 2];
    const double largest = w.empty() ? 0.0 : w.back();
    std::string stall = "none";
    if (pace.stall_at_s > 0.0)
        stall = pace.stalled ? fmt::format("{:g} s at {}", pace.stall_s, weekTow(pace.stalled_at_s))
                             : fmt::format("{:g} s asked from {}, not reached", pace.stall_s, weekTow(pace.stall_at_s));
    return fmt::format(
        "Pace (network.pace, a live rehearsal; speed {:g}, the clock at {} at wall {:.3f} s): {} epochs, {} waited "
        "for the clock, {} already behind it (largest {:.2f} s of data); written after their epoch by median {:.3f} s, "
        "largest {:.3f} s of data time; stall: {}; {} epochs before the start ({}), not paced.",
        pace.clock.speed, weekTow(pace.clock.anchor_data_s), pace.clock.anchor_wall_s, pace.epochs, pace.waited,
        pace.behind, pace.largest_behind_s, median, largest, stall, pace.before_start, weekTow(pace.start_s));
}

}  // namespace GnssProcessor
