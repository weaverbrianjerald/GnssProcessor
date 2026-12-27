/**
 * @file ObsEpochAssembly.cpp
 * @brief The observation blocks of one receiver joined into epochs by time (see the header).
 */

#include "realtime/ObsEpochAssembly.hpp"

#include "math/TimeUtils.hpp"

#include <fmt/format.h>

#include <cmath>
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

/// Join a block of the open epoch's time into it; the block before it was followed.
void joinBlock(ObsEpochAssembly& a, std::vector<RinexObservation> block, int kind) {
    ++a.blocks;
    ++a.joined_blocks;
    if (a.last_kind != 0) ++a.kinds[a.last_kind].followed;
    for (RinexObservation& o : block) {
        RinexObservation* same = nullptr;
        for (RinexObservation& e : a.obs)
            if (e.satellite == o.satellite) { same = &e; break; }
        if (same) joinSatellite(a, *same, o);
        else a.obs.push_back(std::move(o));
    }
    a.last_kind = kind;
}

/// Open an epoch with its first block.
void openEpoch(ObsEpochAssembly& a, std::vector<RinexObservation> block, int kind, double now_s) {
    ++a.blocks;
    a.open = true;
    a.time = block.front().time;
    a.obs = std::move(block);
    a.last_kind = kind;
    a.opened_s = now_s;
}

/// Hand the open epoch on; its last block's kind ended it.
ObsEpoch closeEpoch(ObsEpochAssembly& a, long long& how) {
    if (a.last_kind != 0) ++a.kinds[a.last_kind].ended;
    ++a.epochs;
    ++how;
    a.open = false;
    a.closed_any = true;
    a.closed_by_end_block_last = false;
    a.closed_s = TimeUtils::continuousGpsSeconds(a.time);
    a.closed_last_kind = a.last_kind;
    return ObsEpoch{ a.time, std::move(a.obs) };
}

} // namespace

bool obsBlockKindEndsEpochs(const ObsEpochAssembly& a, int kind) {
    if ((a.end_block_seen && !a.end_block_distrusted) || kind == 0) return false;
    const auto it = a.kinds.find(kind);
    return it != a.kinds.end() && it->second.followed == 0 && it->second.ended >= a.learn_epochs;
}

std::vector<ObsEpoch> obsEpochAdd(ObsEpochAssembly& a, std::vector<RinexObservation> block, int kind, double now_s) {
    std::vector<ObsEpoch> done;
    if (block.empty()) return done;
    const double t = TimeUtils::continuousGpsSeconds(block.front().time);
    if (a.open) {
        const double dt = t - TimeUtils::continuousGpsSeconds(a.time);
        if (dt < -kSameEpochS) {   // older than the epoch being joined: dropped
            ++a.late_blocks;
            return done;
        }
        if (dt <= kSameEpochS) {   // the same epoch: joined, and closed if its kind ends epochs
            joinBlock(a, std::move(block), kind);
            if (obsBlockKindEndsEpochs(a, kind)) done.push_back(closeEpoch(a, a.closed_by_last_kind));
            return done;
        }
        done.push_back(closeEpoch(a, a.closed_by_next));   // a later block completes the epoch
    } else if (a.closed_any && t <= a.closed_s + kSameEpochS) {
        if (std::abs(t - a.closed_s) <= kSameEpochS) {
            // The epoch handed on last had another block: the kind that closed it does not end epochs after all,
            // and an end block that closed it does not mark the receiver's last block.
            ++a.after_close;
            if (a.closed_last_kind != 0) ++a.kinds[a.closed_last_kind].followed;
            if (a.closed_by_end_block_last) a.end_block_distrusted = true;
        } else {
            ++a.late_blocks;
        }
        return done;
    }
    openEpoch(a, std::move(block), kind, now_s);
    if (obsBlockKindEndsEpochs(a, kind)) done.push_back(closeEpoch(a, a.closed_by_last_kind));
    return done;
}

std::optional<ObsEpoch> obsEpochEndBlock(ObsEpochAssembly& a, double time_s) {
    a.end_block_seen = true;
    if (a.end_block_distrusted) {
        ++a.end_blocks_ignored;
        return std::nullopt;
    }
    if (!a.open || std::abs(time_s - TimeUtils::continuousGpsSeconds(a.time)) > kSameEpochS) return std::nullopt;
    ObsEpoch done = closeEpoch(a, a.closed_by_end_block);
    a.closed_by_end_block_last = true;
    return done;
}

std::optional<ObsEpoch> obsEpochDue(ObsEpochAssembly& a, double now_s) {
    if (!a.open || a.timeout_s <= 0.0 || now_s - a.opened_s < a.timeout_s) return std::nullopt;
    return closeEpoch(a, a.closed_by_timeout);
}

std::optional<ObsEpoch> obsEpochFlush(ObsEpochAssembly& a) {
    if (!a.open) return std::nullopt;
    return closeEpoch(a, a.closed_at_end);
}

std::string obsEpochClosingLine(const ObsEpochAssembly& a) {
    std::string kinds;
    for (const auto& [kind, k] : a.kinds) {
        if (!kinds.empty()) kinds += ", ";
        kinds += fmt::format("{} ended {} and was followed {} time(s)", kind, k.ended, k.followed);
    }
    std::string line = fmt::format(
        "epochs closed: {} by the end-of-epoch block, {} on a block kind that ends epochs, {} by a block of a later "
        "time, {} by the time-out ({:g} s), {} at the end; {} block(s) of an epoch already closed (dropped); block "
        "kinds: {}",
        a.closed_by_end_block, a.closed_by_last_kind, a.closed_by_next, a.closed_by_timeout, a.timeout_s,
        a.closed_at_end, a.after_close, kinds.empty() ? "none" : kinds);
    if (!a.end_block_seen)
        line += fmt::format("; the receiver sent no {}: a field receiver should be set to send it, so that each "
                            "epoch closes on its own last block", a.end_block_name);
    if (a.end_block_distrusted)
        line += fmt::format("; a block came after an epoch the {} closed, so {} later one(s) were ignored: the "
                            "receiver does not send it after its last block of an epoch", a.end_block_name,
                            a.end_blocks_ignored);
    return line;
}

} // namespace GnssProcessor
