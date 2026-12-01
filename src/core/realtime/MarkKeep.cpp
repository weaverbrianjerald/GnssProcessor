/**
 * @file MarkKeep.cpp
 * @brief The keep-or-refuse decision for a single-satellite mark (card SMK).
 */
#include "realtime/MarkKeep.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <utility>

namespace GnssProcessor {

namespace {

double median(std::vector<double> v) {
    std::sort(v.begin(), v.end());
    const std::size_t n = v.size();
    return (n % 2 == 1) ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]);
}

} // namespace

std::vector<MarkKeepVerdict> decideMarkKeep(const std::vector<MarkKeepSample>& samples,
                                            double sigma_factor, int min_sats) {
    std::set<std::string> all_sats, marked_sats;
    for (const auto& s : samples) {
        all_sats.insert(s.sat);
        if (s.marked) marked_sats.insert(s.sat);
    }
    std::vector<MarkKeepVerdict> out;
    if (marked_sats.empty()) return out;

    const bool datum_wide = marked_sats.size() >= 2 && 2 * marked_sats.size() >= all_sats.size();

    // The reference of each (constellation, signal): the unmarked satellites' steps.
    using Group = std::pair<char, std::string>;
    std::map<Group, std::vector<double>> ref;
    for (const auto& s : samples)
        if (!marked_sats.count(s.sat) && s.has_step) ref[{s.constellation, s.signal}].push_back(s.step_m);
    // Per group the median and the robust sigma (1.4826 x median absolute deviation, metres);
    // a group with too few steps or a zero spread has no scale and is left out.
    std::map<Group, double> ref_median, ref_sigma;
    for (const auto& [g, v] : ref) {
        if (static_cast<int>(v.size()) < min_sats) continue;
        const double m = median(v);
        std::vector<double> dev;
        dev.reserve(v.size());
        for (double x : v) dev.push_back(std::abs(x - m));
        const double sigma = 1.4826 * median(dev);
        if (!(sigma > 0.0)) continue;   // zero spread: no scale, no test
        ref_median[g] = m;
        ref_sigma[g]  = sigma;
    }

    for (const auto& sat : marked_sats) {
        MarkKeepVerdict v;
        v.sat = sat;
        int rank = 0;   // the first refusal in the enum order wins
        auto refuse = [&](MarkKeepRefusal why) {
            const int r = static_cast<int>(why);
            if (rank == 0 || r < rank) { rank = r; v.why = why; }
        };
        if (datum_wide) refuse(MarkKeepRefusal::DatumWide);
        for (const auto& s : samples) {
            if (s.sat != sat) continue;
            if (s.marked && !s.settled) { refuse(MarkKeepRefusal::Unsettled); continue; }
            if (!s.has_step) { refuse(MarkKeepRefusal::NoHistory); continue; }
            const auto m = ref_median.find({s.constellation, s.signal});
            if (m == ref_median.end()) { refuse(MarkKeepRefusal::NoScale); continue; }
            if (!(s.wavelength_m > 0.0)) { refuse(MarkKeepRefusal::OverBound); continue; }
            const double r = std::abs(s.step_m - m->second) / s.wavelength_m;
            const double bound = sigma_factor * ref_sigma[{s.constellation, s.signal}] / s.wavelength_m;
            if (r >= v.residual_cyc) { v.residual_cyc = r; v.bound_cyc = bound; }
            if (r > bound) refuse(MarkKeepRefusal::OverBound);
        }
        v.keep = (rank == 0);
        out.push_back(v);
    }
    return out;
}

const char* markKeepRefusalName(MarkKeepRefusal r) {
    switch (r) {
        case MarkKeepRefusal::None:          return "none";
        case MarkKeepRefusal::DatumWide:     return "datum_wide";
        case MarkKeepRefusal::Unsettled:     return "unsettled";
        case MarkKeepRefusal::NoHistory:     return "no_history";
        case MarkKeepRefusal::NoScale:       return "no_scale";
        case MarkKeepRefusal::OverBound:     return "over_bound";
    }
    return "none";
}

} // namespace GnssProcessor
