/**
 * @file SlipResetWatch.cpp
 * @brief The resets of one of the user's slip tests (@ref SlipResetWatch.hpp).
 */

#include "slip/SlipResetWatch.hpp"

#include <fmt/format.h>

namespace GnssProcessor {

std::string SlipReset::text(const char* other) const {
    return fmt::format("{}{}{}{}{} ambiguit{} reset", held ? "held, " : "float, ", reference ? "reference, " : "",
                       pivot ? "pivot, " : "", with_other ? fmt::format("with {}, ", other) : std::string(),
                       ambiguities, ambiguities == 1 ? "y" : "ies");
}

std::string SlipResetCounts::text(const char* other) const {
    const double mean = back > 0 ? static_cast<double>(back_epochs) / static_cast<double>(back) : 0.0;
    return fmt::format("flags on held {}, reference {}, pivot {}, with {} {}; ambiguities reset {}, none live {}; "
                       "others leaving the held set after a flag of a float satellite {}, of a held one {}; held again "
                       "{} (mean {:.1f} epochs), not yet {}",
                       held, reference, pivot, other, with_other, ambiguities, none_live, left_float, left_held, back,
                       mean, not_back);
}

SlipResetWatch::Census SlipResetWatch::begin(const std::set<std::string>& held) {
    ++epoch_;
    Census out;
    for (const std::string& sat : reset_) out.reset += (out.reset.empty() ? "" : " ") + sat;
    for (const std::string& sat : held_)
        if (!reset_.count(sat) && !held.count(sat)) out.left.push_back(sat);
    (reset_held_ ? counts_.left_held : counts_.left_float) += static_cast<long long>(out.left.size());
    reset_.clear();
    reset_held_ = false;
    held_.clear();

    for (auto it = waiting_.begin(); it != waiting_.end();) {
        if (!held.count(it->first)) {
            ++it;
            continue;
        }
        const long long epochs = epoch_ - it->second;
        ++counts_.back;
        counts_.back_epochs += epochs;
        out.back[it->first] = epochs;
        it = waiting_.erase(it);
    }
    return out;
}

void SlipResetWatch::add(const SlipReset& reset) {
    counts_.held        += reset.held;
    counts_.reference   += reset.reference;
    counts_.pivot       += reset.pivot;
    counts_.with_other  += reset.with_other;
    counts_.ambiguities += reset.ambiguities;
    counts_.none_live   += reset.ambiguities == 0;
    reset_.insert(reset.satellite);
    reset_held_ = reset_held_ || reset.held;
    if (reset.held) waiting_[reset.satellite] = epoch_;
}

void SlipResetWatch::end(const std::set<std::string>& held) {
    if (!reset_.empty()) held_ = held;
}

SlipResetCounts SlipResetWatch::counts() const {
    SlipResetCounts out = counts_;
    out.not_back = static_cast<long long>(waiting_.size());
    return out;
}

} // namespace GnssProcessor
