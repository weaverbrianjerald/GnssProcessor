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

VirtualStationPublisher::SharedSteps VirtualStationPublisher::sharedSteps_(
    double now_s, const std::vector<VirtualSatInput>& sats) const {
    std::map<char, std::array<std::vector<double>, 2>> all, drifting;
    for (const VirtualSatInput& in : sats) {
        const auto it = kept_.find(in.sat);
        if (in.sat.empty() || !in.integer || !in.has_ionosphere || it == kept_.end() || it->second.last_s < 0.0)
            continue;
        const Kept& k = it->second;
        const double dt = now_s - k.last_s;
        if (dt > rule_.max_gap_s) continue;
        for (std::size_t b = 0; b < 2; ++b) {
            const double step = in.correction_cyc[b] - k.correction_cyc[b];
            all[in.sat[0]][b].push_back(step);
            if (k.drift) drifting[in.sat[0]][b].push_back(step - (*k.drift)[b] * dt);
        }
    }
    SharedSteps shared;
    for (auto& [system, bands] : all)
        for (std::size_t b = 0; b < 2; ++b) {
            std::vector<double>& known = drifting[system][b];
            shared[system][b] = virtualStationSharedStep(std::move(known.size() >= 3 ? known : bands[b]));
        }
    return shared;
}

bool VirtualStationPublisher::readStep_(Kept& k, const VirtualSatInput& in, const std::array<double, 2>& shared,
                                        double dt_s) {
    std::array<double, 2> step{};
    for (std::size_t b = 0; b < 2; ++b) step[b] = in.correction_cyc[b] - k.correction_cyc[b] - shared[b];
    // How far the step is from whole cycles beside a drift, at the worse band.
    const auto misfit = [&](const std::array<double, 2>& drift) {
        double worst = 0.0;
        for (std::size_t b = 0; b < 2; ++b) {
            const double rest = step[b] - drift[b] * dt_s;
            worst = std::max(worst, std::abs(rest - std::round(rest)));
        }
        return worst;
    };
    // At the first step of a satellite no drift stands: it is read against zero, and what it shows is the other one.
    if (!k.drift) k.drift = std::array<double, 2>{};
    else if (k.other_drift && misfit(*k.other_drift) < misfit(*k.drift)) k.drift = k.other_drift;
    const bool own_step = misfit(*k.drift) > rule_.step_cyc;
    std::array<double, 2> seen{};
    for (std::size_t b = 0; b < 2; ++b) {
        const double whole = std::round(step[b] - (*k.drift)[b] * dt_s);
        seen[b] = (step[b] - whole) / dt_s;
        if (own_step || whole == 0.0) continue;
        k.whole[b] += static_cast<long long>(whole);
        if (k.written) ++counters_.whole_steps;
    }
    if (own_step) {
        k.other_drift = seen;   // a step on the old drift, or a new drift: the next epoch tells
    } else {
        k.drift = seen;
        k.other_drift.reset();
    }
    return own_step;
}

std::map<std::string, VirtualSatOutput> VirtualStationPublisher::step(double now_s, long long generation,
                                                                      const std::vector<VirtualSatInput>& sats) {
    const bool first = last_epoch_s_ < 0.0;
    const bool pause = !first && now_s - last_epoch_s_ > rule_.max_gap_s;
    const bool restart = !first && (pause || generation != generation_);
    if (restart) ++counters_.restarts;
    last_epoch_s_ = now_s;
    generation_ = generation;

    SharedSteps shared = sharedSteps_(now_s, sats);
    std::map<std::string, VirtualSatOutput> out;
    for (const VirtualSatInput& in : sats) {
        if (in.sat.empty()) continue;
        Kept& k = kept_[in.sat];
        // The time with both integer marks.  A pause of the network, or of the satellite on the stream, ends it.  An
        // epoch without an ionosphere at the place does not: the marks are the network's.
        if (!in.integer) {
            k.integer_since_s = -1.0;
            k.last_s = -1.0;   // the stream moves an unsettled phase as it likes: no step and no drift is read from it
        } else {
            if (k.integer_since_s < 0.0 || now_s - k.integer_last_s > rule_.max_gap_s || restart)
                k.integer_since_s = now_s;
            k.integer_last_s = now_s;
        }

        // The step since the satellite's last epoch: whole cycles are kept, anything else beside its drift is marked.
        const bool tracked = !restart && k.last_s >= 0.0 && now_s - k.last_s <= rule_.max_gap_s;
        bool lost_lock = !tracked || !k.written;
        if (!tracked) {
            k.drift.reset();
            k.other_drift.reset();
        }
        if (in.integer && in.has_ionosphere) {
            const bool own_step = tracked && readStep_(k, in, shared[in.sat[0]], now_s - k.last_s);
            if (own_step && !lost_lock) {
                ++counters_.marked_steps;
                lost_lock = true;
            }
            k.correction_cyc = in.correction_cyc;
            k.last_s = now_s;
        }

        std::optional<VirtualSatRefusal> refusal;
        if (!in.integer) refusal = VirtualSatRefusal::NotInteger;
        else if (!in.has_ionosphere) refusal = VirtualSatRefusal::NoIonosphere;
        else if (in.leverage > rule_.max_leverage) refusal = VirtualSatRefusal::Outside;
        else if (now_s - k.integer_since_s < rule_.wait_s || !k.drift) refusal = VirtualSatRefusal::Waiting;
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
