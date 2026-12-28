/**
 * @file WanderTerm.cpp
 * @brief The satellite's wander on the wire (see the header).
 */

#include "products/WanderTerm.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <initializer_list>

namespace GnssProcessor {

WanderPairSignals wanderPair(char constellation, const std::set<std::string>& held) {
    const auto first = [&held](std::initializer_list<const char*> prefs) -> std::string {
        for (const char* p : prefs)
            if (held.count(p) != 0) return p;
        return {};
    };
    WanderPairSignals p;
    if (constellation == 'G') {
        p.s1 = first({ "L1C" });
        p.s2 = first({ "L2W" });
    } else if (constellation == 'E') {
        p.s1 = first({ "L1C", "L1X" });
        p.s2 = first({ "L5Q", "L5X" });
    }
    if (p.s1.empty() || p.s2.empty()) return {};
    return p;
}

double wanderMedian(std::vector<double> v) {
    if (v.empty()) return 0.0;
    const std::size_t n = v.size();
    const std::size_t mid = n / 2;
    std::nth_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(mid), v.end());
    const double upper = v[mid];
    if (n % 2 == 1) return upper;
    const double lower = *std::max_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(mid));
    return 0.5 * (lower + upper);
}

std::map<std::string, double> WanderTerm::update(double t_s, const std::vector<WanderSample>& samples) {
    ++counters_.epochs;

    // The steps of this emission, by constellation, before the median.
    struct Step {
        std::string sat;
        double      step_m;
        bool        rebased;
    };
    std::map<char, std::vector<Step>> by_cons;
    for (const WanderSample& s : samples) {
        ++counters_.samples;
        const auto it = last_.find(s.sat);
        const bool have_last = it != last_.end();
        const Last prev = have_last ? it->second : Last{};
        last_[s.sat] = Last{ t_s, s.level_m, s.record, s.marks };
        if (!have_last) { ++counters_.first; continue; }
        if (std::abs((t_s - prev.t_s) - kWanderStepS) > kWanderStepTolS) { ++counters_.gap; continue; }
        if (s.declared) { ++counters_.declared; continue; }
        if (s.marks != prev.marks) { ++counters_.marks; continue; }
        const bool record_changed = s.record != prev.record;
        if (record_changed && s.record_step_m == 0.0) { ++counters_.record_unknown; continue; }
        const double step = (s.level_m - prev.level_m) - s.record_step_m;   // 0 without a record change or a known clock step
        if (!std::isfinite(step)) { ++counters_.marks; continue; }
        by_cons[s.sat.empty() ? '?' : s.sat[0]].push_back(Step{ s.sat, step, record_changed });
    }

    // The constellation's common part out, and each kept step into its satellite's window.
    for (const auto& [cons, steps] : by_cons) {
        (void)cons;
        if (steps.size() < kWanderMinMedianSats) {
            counters_.few_sats += static_cast<long long>(steps.size());
            continue;
        }
        std::vector<double> values;
        values.reserve(steps.size());
        for (const Step& st : steps) values.push_back(st.step_m);
        const double med = wanderMedian(values);
        for (const Step& st : steps) {
            steps_[st.sat].emplace_back(t_s, st.step_m - med);
            ++counters_.kept;
            if (st.rebased) ++counters_.rebased;
        }
    }

    // Each sample's token: the rms of the kept steps of the trailing window.
    std::map<std::string, double> tokens;
    for (const WanderSample& s : samples) {
        const auto it = steps_.find(s.sat);
        if (it == steps_.end()) continue;
        auto& window = it->second;
        while (!window.empty() && window.front().first <= t_s - kWanderWindowS) window.pop_front();
        if (window.size() < kWanderMinSteps) continue;
        double sum2 = 0.0;
        for (const auto& [t, d] : window) {
            (void)t;
            sum2 += d * d;
        }
        const double token = std::sqrt(sum2 / static_cast<double>(window.size()));
        if (!(token > 0.0) || !std::isfinite(token)) continue;
        tokens[s.sat] = token;
        ++counters_.tokens;
        counters_.max_token_m = std::max(counters_.max_token_m, token);
        counters_.last_token_m[s.sat] = token;
    }
    return tokens;
}

}  // namespace GnssProcessor
