/**
 * @file PaceClock.cpp
 * @brief The shared clock of a live rehearsal (see realtime/PaceClock.hpp).
 */
#include "realtime/PaceClock.hpp"

#include "config/PaceConfig.hpp"

#include <algorithm>
#include <chrono>

namespace GnssProcessor {

PaceClock paceClockOf(const NetworkPaceConfig* cfg) {
    PaceClock c;
    if (cfg == nullptr || !cfg->armed()) return c;
    c.speed = cfg->speed;
    c.anchor_wall_s = cfg->anchor_wall_unix_s;
    c.anchor_data_s = cfg->anchor_data_gps_s;
    return c;
}

double paceWallNow() {
    using namespace std::chrono;
    return duration<double>(system_clock::now().time_since_epoch()).count();
}

double paceWaitUntil(const PaceClock& clock, double data_s, const std::function<double()>& now,
                     const std::function<void(double)>& sleep, double max_step_s) {
    const double target = clock.wallAt(data_s);
    double t = now();
    if (t >= target) return clock.dataAt(t) - data_s;   // already past: no wait
    while (t < target) {
        sleep(std::min(target - t, max_step_s));
        t = now();
    }
    return 0.0;
}

}  // namespace GnssProcessor
