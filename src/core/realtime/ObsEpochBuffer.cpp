/**
 * @file ObsEpochBuffer.cpp
 * @brief The user's buffer of observation epochs between two network epochs (card U1S).
 */

#include "realtime/ObsEpochBuffer.hpp"

#include "math/TimeUtils.hpp"

#include <cmath>

namespace GnssProcessor {

    void ObsEpochBuffer::push(const std::vector<RinexObservation>& epoch) {
        if (epoch.empty()) return;
        epochs_.emplace_back(TimeUtils::continuousGpsSeconds(epoch.front().time), epoch);
        ++counters_.pushed;
    }

    void ObsEpochBuffer::fold_(const std::vector<RinexObservation>& epoch) {
        for (const auto& o : epoch) {
            for (const auto& [code, flag] : o.lli_flags) {
                if (flag == 0 || o.measurements.count(code) == 0) continue;
                int& p = pending_[{ o.satellite, code }];
                if ((p | flag) != p) ++counters_.flags_pending;
                p |= flag;
            }
        }
    }

    void ObsEpochBuffer::apply_(std::vector<RinexObservation>& epoch) {
        for (auto& o : epoch) {
            for (auto it = pending_.lower_bound({ o.satellite, std::string{} });
                 it != pending_.end() && it->first.first == o.satellite;) {
                const std::string& code = it->first.second;
                if (o.measurements.count(code) == 0) { ++it; continue; }
                const auto f = o.lli_flags.find(code);
                const int own = f != o.lli_flags.end() ? f->second : 0;
                const int now = own | it->second;
                if (now != own) {
                    o.lli_flags[code] = now;
                    ++counters_.flags_raised;
                }
                ++counters_.flags_applied;
                it = pending_.erase(it);
            }
        }
    }

    std::optional<std::vector<RinexObservation>> ObsEpochBuffer::takeNetworkEpoch(const GnssTime& t_n, double tol) {
        const double t = TimeUtils::continuousGpsSeconds(t_n);
        while (!epochs_.empty() && epochs_.front().first < t - tol) {
            fold_(epochs_.front().second);
            epochs_.pop_front();
            ++counters_.folded;
        }
        if (epochs_.empty() || std::abs(epochs_.front().first - t) > tol) return std::nullopt;
        std::vector<RinexObservation> out = std::move(epochs_.front().second);
        epochs_.pop_front();
        apply_(out);
        ++counters_.taken;
        return out;
    }

    void ObsEpochBuffer::skipNetworkEpoch(const GnssTime& t_n, double tol) {
        const double t = TimeUtils::continuousGpsSeconds(t_n);
        bool at = false;
        while (!epochs_.empty() && epochs_.front().first <= t + tol) {
            at = at || std::abs(epochs_.front().first - t) <= tol;
            fold_(epochs_.front().second);
            epochs_.pop_front();
        }
        if (at) ++counters_.skipped;
    }

    void ObsEpochBuffer::trim(double keep_s) {
        if (epochs_.empty()) return;
        const double newest = epochs_.back().first;
        while (epochs_.size() > 1 && epochs_.front().first < newest - keep_s) {
            fold_(epochs_.front().second);
            epochs_.pop_front();
            ++counters_.folded;
        }
    }

    std::optional<GnssTime> ObsEpochBuffer::newestTime() const {
        if (epochs_.empty() || epochs_.back().second.empty()) return std::nullopt;
        return epochs_.back().second.front().time;
    }

}  // namespace GnssProcessor
