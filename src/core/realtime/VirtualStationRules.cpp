/**
 * @file VirtualStationRules.cpp
 * @brief The publication rule of a virtual station (Doxygen at the declarations).
 */

#include "realtime/VirtualStationRules.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

namespace GnssProcessor {

double virtualStationSharedStep(std::vector<double> steps) {
    if (steps.size() < 3) return 0.0;
    const auto mid = steps.begin() + static_cast<std::ptrdiff_t>(steps.size() / 2);
    std::nth_element(steps.begin(), mid, steps.end());
    if (steps.size() % 2 == 1) return *mid;
    const double upper = *mid;
    return 0.5 * (upper + *std::max_element(steps.begin(), mid));
}

double VirtualIonosphereLevel::shift(char system, const std::map<std::string, double>& value_m) {
    Kept& k = kept_[system];
    std::vector<double> steps;
    for (const auto& [sat, v] : value_m)
        if (const auto it = k.value_m.find(sat); it != k.value_m.end()) steps.push_back(v - it->second);
    k.shift_m -= virtualStationSharedStep(std::move(steps));
    k.value_m = value_m;
    return k.shift_m;
}

std::map<std::string, VirtualSatOutput> VirtualStationPublisher::step(double now_s, long long generation,
                                                                      const std::vector<VirtualSatInput>& sats) {
    const bool first = last_epoch_s_ < 0.0;
    const bool pause = !first && now_s - last_epoch_s_ > rule_.max_gap_s;
    const bool restart = !first && (pause || generation != generation_);
    if (restart) ++counters_.restarts;
    last_epoch_s_ = now_s;
    generation_ = generation;

    // What the satellites of a constellation share of this epoch's steps, per band.
    std::map<char, std::array<std::vector<double>, 2>> steps;
    for (const VirtualSatInput& in : sats) {
        const auto it = kept_.find(in.sat);
        if (in.sat.empty() || !in.has_ionosphere || it == kept_.end() || it->second.last_s < 0.0) continue;
        if (now_s - it->second.last_s > rule_.max_gap_s) continue;
        for (std::size_t b = 0; b < 2; ++b)
            steps[in.sat[0]][b].push_back(in.correction_cyc[b] - it->second.correction_cyc[b]);
    }
    std::map<char, std::array<double, 2>> shared;
    for (auto& [system, bands] : steps)
        for (std::size_t b = 0; b < 2; ++b) shared[system][b] = virtualStationSharedStep(std::move(bands[b]));

    std::map<std::string, VirtualSatOutput> out;
    for (const VirtualSatInput& in : sats) {
        if (in.sat.empty()) continue;
        Kept& k = kept_[in.sat];
        // The time with both integer marks: a pause of the network, or of the satellite, ends it.
        const bool tracked = k.last_s >= 0.0 && now_s - k.last_s <= rule_.max_gap_s;
        if (!in.integer) k.integer_since_s = -1.0;
        else if (k.integer_since_s < 0.0 || !tracked || restart) k.integer_since_s = now_s;

        // The step since the last epoch, less what all share: whole cycles are kept, anything else is marked.
        bool lost_lock = restart || !tracked || !k.written;
        if (in.has_ionosphere && tracked) {
            for (std::size_t b = 0; b < 2; ++b) {
                const double step = in.correction_cyc[b] - k.correction_cyc[b] - shared[in.sat[0]][b];
                const double whole = std::round(step);
                if (std::abs(step - whole) > rule_.step_cyc) {
                    if (k.written && !lost_lock) ++counters_.marked_steps;
                    lost_lock = true;
                } else if (whole != 0.0) {
                    k.whole[b] += static_cast<long long>(whole);
                    if (k.written) ++counters_.whole_steps;
                }
            }
        }
        if (in.has_ionosphere) {
            k.correction_cyc = in.correction_cyc;
            k.last_s = now_s;
        }

        std::optional<VirtualSatRefusal> refusal;
        if (!in.integer) refusal = VirtualSatRefusal::NotInteger;
        else if (!in.has_ionosphere) refusal = VirtualSatRefusal::NoIonosphere;
        else if (in.leverage > rule_.max_leverage) refusal = VirtualSatRefusal::Outside;
        else if (now_s - k.integer_since_s < rule_.wait_s) refusal = VirtualSatRefusal::Waiting;
        k.written = !refusal;
        if (refusal) {
            ++counters_.refused[*refusal];
            continue;
        }
        ++counters_.written;
        out[in.sat] = VirtualSatOutput{ k.whole, lost_lock };
    }
    if (!out.empty()) ++counters_.epochs;
    return out;
}

}  // namespace GnssProcessor
