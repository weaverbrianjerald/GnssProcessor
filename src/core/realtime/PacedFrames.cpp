/**
 * @file PacedFrames.cpp
 * @brief The user's side of a live rehearsal (see realtime/PacedFrames.hpp).
 */
#include "realtime/PacedFrames.hpp"

#include <fmt/format.h>

#include <cmath>

namespace GnssProcessor {

namespace {

constexpr double kWeekSeconds = 604800.0;
constexpr uint32_t kTowDoNotUse = 4294967295u;   // SBF: TOW not known
constexpr uint16_t kWncDoNotUse = 65535u;        // SBF: week not known

}  // namespace

bool sbfBlockSeconds(const std::vector<uint8_t>& block, double& seconds) {
    if (block.size() < 14) return false;
    const uint32_t tow_ms = static_cast<uint32_t>(block[8]) | (static_cast<uint32_t>(block[9]) << 8)
                            | (static_cast<uint32_t>(block[10]) << 16) | (static_cast<uint32_t>(block[11]) << 24);
    const uint16_t wnc = static_cast<uint16_t>(block[12] | (block[13] << 8));
    if (tow_ms == kTowDoNotUse || wnc == kWncDoNotUse) return false;
    seconds = static_cast<double>(wnc) * kWeekSeconds + static_cast<double>(tow_ms) / 1000.0;
    return true;
}

int sbfBlockNumber(const std::vector<uint8_t>& block) {
    if (block.size() < 8 || block[0] != 0x24 || block[1] != 0x40) return 0;
    const uint16_t id = static_cast<uint16_t>(block[4] | (block[5] << 8));
    return id & 0x1FFF;
}

void pacedHold(PacedFrames& p, std::vector<uint8_t> block) {
    double t = 0.0;
    const bool timed = sbfBlockSeconds(block, t);
    pacedHoldAt(p, std::move(block), timed, t);
}

void pacedHoldAt(PacedFrames& p, std::vector<uint8_t> frame, bool timed, double t_s) {
    double t = t_s;
    if (timed) {
        p.have_time = true;
        p.last_time_s = t;
    } else {
        ++p.counts.without_time;
        t = p.have_time ? p.last_time_s : -1.0;   // before any time: passed on at once (no data is lost to it)
    }
    ++p.counts.held;
    p.held.emplace_back(t, std::move(frame));
}

bool pacedWantsMore(const PacedFrames& p, double clock_s, double lookahead_s) {
    return p.held.empty() || p.held.back().first <= clock_s + lookahead_s;
}

std::string pacedRunEndLine(const PacedFrames& p, double speed) {
    const PacedFrameCounts& c = p.counts;
    const long week = static_cast<long>(std::floor(c.start_s / kWeekSeconds));
    return fmt::format(
        "Pace (network.pace, a live rehearsal; speed {:g}): the input's {} passed on at the clock: {} read, {} "
        "passed on, {} older than the start (week {} tow {:.1f}) passed over, {} without a time, {} held at the end.",
        speed, p.unit, c.held, c.released, c.passed_over, week, c.start_s - static_cast<double>(week) * kWeekSeconds,
        c.without_time, p.held.size());
}

}  // namespace GnssProcessor
