/**
 * @file ObsEpochAssembly.cpp
 * @brief The observation blocks of one receiver joined into epochs by time (see the header).
 */

#include "realtime/ObsEpochAssembly.hpp"

#include "math/TimeUtils.hpp"

#include <string>
#include <utility>

namespace GnssProcessor {

namespace {

/// Two block times are one epoch within this many seconds (the blocks of one epoch carry the same millisecond).
constexpr double kSameEpochS = 5e-4;

/// Join @p add into @p into, a satellite's later block of the same time.
void joinSatellite(ObsEpochAssembly& a, RinexObservation& into, const RinexObservation& add) {
    std::vector<std::string> codes;
    for (const auto& [code, value] : add.measurements) {
        (void)value;
        codes.push_back(code);
    }
    for (const std::string& code : codes) {
        if (into.measurements.count(code) == 0) {
            into.measurements[code] = add.measurements.at(code);
            if (add.variances.count(code)) into.variances[code] = add.variances.at(code);
            if (add.lli_flags.count(code)) into.lli_flags[code] = add.lli_flags.at(code);
            ++a.joined_values;
        } else {
            if (add.lli_flags.count(code)) into.lli_flags[code] |= add.lli_flags.at(code);
            ++a.repeated_values;
        }
    }
}

} // namespace

std::optional<ObsEpoch> obsEpochAdd(ObsEpochAssembly& a, std::vector<RinexObservation> block) {
    if (block.empty()) return std::nullopt;
    const GnssTime t = block.front().time;
    std::optional<ObsEpoch> done;
    if (a.open) {
        const double dt = TimeUtils::continuousGpsSeconds(t) - TimeUtils::continuousGpsSeconds(a.time);
        if (dt < -kSameEpochS) {   // older than the epoch being joined: dropped
            ++a.late_blocks;
            return std::nullopt;
        }
        if (dt <= kSameEpochS) {   // the same epoch: joined
            ++a.blocks;
            ++a.joined_blocks;
            for (RinexObservation& o : block) {
                RinexObservation* same = nullptr;
                for (RinexObservation& e : a.obs)
                    if (e.satellite == o.satellite) { same = &e; break; }
                if (same) joinSatellite(a, *same, o);
                else a.obs.push_back(std::move(o));
            }
            return std::nullopt;
        }
        done = ObsEpoch{ a.time, std::move(a.obs) };   // a later block completes the epoch
        ++a.epochs;
    }
    ++a.blocks;
    a.open = true;
    a.time = t;
    a.obs = std::move(block);
    return done;
}

std::optional<ObsEpoch> obsEpochFlush(ObsEpochAssembly& a) {
    if (!a.open) return std::nullopt;
    a.open = false;
    ++a.epochs;
    return ObsEpoch{ a.time, std::move(a.obs) };
}

} // namespace GnssProcessor
