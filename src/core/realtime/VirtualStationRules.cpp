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

namespace {

constexpr std::size_t kRawSteps = 5;   // two wrong ones among five do not move their median to a whole cycle

}  // namespace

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

std::optional<std::array<double, 2>> VirtualStationPublisher::usualStep_(
    const std::vector<std::array<double, 2>>& raw, double dt_s) {
    if (raw.empty()) return std::nullopt;
    const auto size = [](const std::array<double, 2>& r) { return std::max(std::abs(r[0]), std::abs(r[1])); };
    if (raw.size() < 3) {
        const std::array<double, 2>& least =
            *std::min_element(raw.begin(), raw.end(), [&](const auto& a, const auto& b) { return size(a) < size(b); });
        if (size(least) * dt_s >= 0.5) return std::nullopt;
        return least;
    }
    std::array<double, 2> out{};
    for (std::size_t b = 0; b < 2; ++b) {
        std::vector<double> band;
        for (const std::array<double, 2>& r : raw) band.push_back(r[b]);
        out[b] = virtualStationSharedStep(std::move(band));   // the median, from three on
    }
    return out;
}

void VirtualStationPublisher::centerDrifts_(const std::vector<VirtualSatInput>& sats) {
    std::map<char, std::vector<Kept*>> by_system;
    for (const VirtualSatInput& in : sats)
        if (const auto it = kept_.find(in.sat); it != kept_.end() && in.integer && in.has_ionosphere && it->second.drift)
            by_system[in.sat[0]].push_back(&it->second);
    for (auto& [system, kept] : by_system)
        for (std::size_t b = 0; b < 2; ++b) {
            std::vector<double> drifts;
            for (const Kept* k : kept) drifts.push_back((*k->drift)[b]);
            const double common = virtualStationSharedStep(std::move(drifts));   // 0 with fewer than three
            for (Kept* k : kept) {
                (*k->drift)[b] -= common;
                if (k->other_drift) (*k->other_drift)[b] -= common;
                for (std::array<double, 2>& r : k->raw_steps) r[b] -= common;
            }
        }
}

bool VirtualStationPublisher::readStep_(Kept& k, const VirtualSatInput& in, const std::array<double, 2>& shared,
                                        double dt_s) {
    std::array<double, 2> step{}, raw{};
    for (std::size_t b = 0; b < 2; ++b) {
        step[b] = in.correction_cyc[b] - k.correction_cyc[b] - shared[b];
        raw[b] = step[b] / dt_s;
    }
    std::optional<std::array<double, 2>> usual = usualStep_(k.raw_steps, dt_s);
    k.raw_steps.push_back(raw);
    if (k.raw_steps.size() > kRawSteps) k.raw_steps.erase(k.raw_steps.begin());
    if (!usual) usual = usualStep_(k.raw_steps, dt_s);   // the first steps of a satellite
    if (!usual) {
        k.drift.reset();
        k.other_drift.reset();
        return false;
    }
    std::array<double, 2> whole{}, seen{};
    for (std::size_t b = 0; b < 2; ++b) {
        whole[b] = std::round(step[b] - (*usual)[b] * dt_s);
        seen[b] = (step[b] - whole[b]) / dt_s;
    }
    // How far the step, less its whole cycles, is from a drift, at the worse band (cycles).
    const auto misfit = [&](const std::array<double, 2>& drift) {
        return dt_s * std::max(std::abs(seen[0] - drift[0]), std::abs(seen[1] - drift[1]));
    };
    if (!k.drift) k.drift = usual;
    else if (k.other_drift && misfit(*k.other_drift) < misfit(*k.drift)) k.drift = k.other_drift;
    const bool own_step = misfit(*k.drift) > rule_.step_cyc;
    for (std::size_t b = 0; b < 2; ++b) {
        if (own_step || whole[b] == 0.0) continue;
        k.whole[b] += static_cast<long long>(whole[b]);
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
            k.raw_steps.clear();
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
    centerDrifts_(sats);
    if (!out.empty()) ++counters_.epochs;
    return out;
}

}  // namespace GnssProcessor
