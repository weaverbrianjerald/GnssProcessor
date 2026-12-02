/**
 * @file DatumHold.cpp
 * @brief The user's check of a datum change of the network (card DHH): see realtime/DatumHold.hpp.
 */

#include "realtime/DatumHold.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <utility>

namespace GnssProcessor {

namespace {

double medianOf(std::vector<double> v) {
    std::sort(v.begin(), v.end());
    const std::size_t n = v.size();
    return (n % 2) ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]);
}

} // namespace

std::vector<DatumHoldVerdict> decideDatumHold(const std::vector<DatumHoldSample>& samples,
                                              double bound_m, int min_sats) {
    // The common step of each (constellation, signal) group, over the samples with a step.
    std::map<std::pair<char, std::string>, std::vector<double>> groups;
    for (const auto& s : samples)
        if (s.has_step) groups[{s.constellation, s.signal}].push_back(s.step_m);
    std::map<std::pair<char, std::string>, double> median;
    for (const auto& [key, v] : groups)
        if (static_cast<int>(v.size()) >= min_sats) median[key] = medianOf(v);

    // Each satellite: its first refusal over its samples, else kept with its largest residual.
    std::map<std::string, DatumHoldVerdict> out;
    for (const auto& s : samples) {
        DatumHoldVerdict& v = out[s.sat];
        if (v.sat.empty()) {
            v.sat  = s.sat;
            v.keep = true;
        }
        if (!v.keep) continue;
        if (!s.has_step) {
            v.keep = false;
            v.why  = DatumHoldRefusal::NoHistory;
            continue;
        }
        const auto m = median.find({s.constellation, s.signal});
        if (m == median.end()) {
            v.keep = false;
            v.why  = DatumHoldRefusal::FewSatellites;
            continue;
        }
        const double r = std::abs(s.step_m - m->second);
        v.residual_m = std::max(v.residual_m, r);
        if (r > bound_m) {
            v.keep = false;
            v.why  = DatumHoldRefusal::OverBound;
        }
    }
    std::vector<DatumHoldVerdict> verdicts;
    verdicts.reserve(out.size());
    for (auto& [sat, v] : out) verdicts.push_back(std::move(v));
    return verdicts;
}

const char* datumHoldRefusalName(DatumHoldRefusal r) {
    switch (r) {
        case DatumHoldRefusal::None:          return "none";
        case DatumHoldRefusal::NoHistory:     return "no_history";
        case DatumHoldRefusal::OverBound:     return "over_bound";
        case DatumHoldRefusal::FewSatellites: return "few_satellites";
    }
    return "?";
}

} // namespace GnssProcessor
