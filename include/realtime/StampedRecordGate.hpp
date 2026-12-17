#pragma once
/**
 * @file StampedRecordGate.hpp
 * @brief The user's rule for a satellite whose stamped broadcast record it does not hold, on a network wire
 *        whose clock refers to that record (S line "brdc:<nav>", a network on the broadcast orbit and clock; or
 *        "sp3+brdc:<SP3>|<nav>|ttom", on the precise orbit and the broadcast clock).
 *
 * On such a wire each clock record corrects the broadcast clock of the record it is stamped with (and on a
 * "brdc:" wire the network evaluated that record's orbit).  A user whose ephemeris store does not hold the
 * stamped record (the network has cut over to a record the receiver has not yet received) cannot apply the
 * correction: the
 * clock gate fails and the satellite would stay in the solution on the bare broadcast clock, metres off,
 * beside corrected satellites.  The rule leaves such a satellite out until the record is held.
 *
 * Leaving out is an absence like any other: the engine's update keeps states only for the satellites of the
 * epoch, so the satellite's ambiguity and ionosphere states are pruned at its first absent epoch and it returns
 * with new ones (a new float, any integer hold on it lost), exactly as after a gap in tracking of that length.
 *
 * Edges (an exclusion is an event at both edges).  The first epoch a satellite is seen without its stamped
 * record is a LeftOut, carrying the stamped IODE and the IODE the receiver holds.  The first epoch it is seen
 * with the record held again is a Back, carrying the time since its LeftOut (which includes any time the
 * satellite spent out of view meanwhile).  A satellite left out and not seen stays left out without a second
 * event.  The counters are per satellite: spells, epochs left out and seconds left out (summed at each Back).
 *
 * Pure: the decisions and counters only, unit-tested on hand-built epochs (tests/test_stamped_record_gate.cpp).
 * The engine side (@c RealTimeEngine::dropUnheldStamped, RealTimeEnginePrepare.cpp) asks the stores, erases the
 * satellites left out and logs the events.
 */

#include <cstddef>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace GnssProcessor {

/**
 * @brief Decisions and counters of the rule for satellites whose stamped broadcast record is not held.
 */
class StampedRecordGate {
public:
    /// @brief One modelled satellite of an epoch.
    struct SatState {
        std::string sat;              ///< The satellite ("G12").
        int         stamped_iode{-1}; ///< The IODE the wire's clock record is stamped with (SSR convention).
        int         held_iode{-1};    ///< The IODE of the record the receiver's store selected (-1: none held).
        bool        held{true};       ///< The stamped record is held (also true when the rule does not apply).
    };

    /// @brief The kind of an edge.
    enum class EventKind {
        LeftOut,  ///< The satellite's stamped record is not held: it leaves the solution.
        Back      ///< The record is held again: the satellite returns, its states new.
    };

    /// @brief One edge, for the log and the tests.
    struct Event {
        EventKind   kind{EventKind::LeftOut}; ///< The edge.
        std::string sat;                      ///< The satellite.
        int         stamped_iode{-1};         ///< The stamped IODE at this epoch.
        int         held_iode{-1};            ///< LeftOut: the IODE the receiver held instead (-1: none).
        double      gap_s{-1.0};              ///< Back: seconds since the LeftOut.
    };

    /// @brief Per-satellite counters.
    struct SatCount {
        std::size_t spells{0};       ///< LeftOut events.
        std::size_t epochs_out{0};   ///< Epochs the satellite was seen and left out.
        double      seconds_out{0};  ///< Seconds from each LeftOut to its Back, summed.
    };

    /**
     * @brief Decide one epoch.
     * @param sats      The epoch's modelled satellites (a satellite listed twice is decided by its first entry).
     * @param t_s       The epoch time, continuous seconds.
     * @param[out] out  The satellites to leave out of this epoch's solution (cleared first).
     * @return The edges of this epoch, in the order of @p sats.
     */
    std::vector<Event> step(const std::vector<SatState>& sats, double t_s, std::set<std::string>& out) {
        out.clear();
        std::vector<Event> events;
        std::set<std::string> decided;
        ++epochs_;
        for (const auto& s : sats) {
            if (!decided.insert(s.sat).second) continue;
            auto open_it = open_.find(s.sat);
            if (!s.held) {
                out.insert(s.sat);
                SatCount& c = counts_[s.sat];
                ++c.epochs_out;
                if (open_it == open_.end()) {
                    open_.emplace(s.sat, t_s);
                    ++c.spells;
                    events.push_back({EventKind::LeftOut, s.sat, s.stamped_iode, s.held_iode, -1.0});
                }
            } else if (open_it != open_.end()) {
                const double gap = t_s - open_it->second;
                counts_[s.sat].seconds_out += gap;
                events.push_back({EventKind::Back, s.sat, s.stamped_iode, s.held_iode, gap});
                open_.erase(open_it);
            }
        }
        return events;
    }

    /// @brief The per-satellite counters.
    /// @return Satellite to counters, for every satellite left out at least once.
    const std::map<std::string, SatCount>& counts() const { return counts_; }

    /// @brief The satellites left out now, with the time of their LeftOut.
    /// @return Satellite to LeftOut time (continuous seconds).
    const std::map<std::string, double>& open() const { return open_; }

    /// @brief Epochs decided.
    /// @return The count.
    std::size_t epochs() const { return epochs_; }

private:
    std::map<std::string, SatCount> counts_;  ///< Per-satellite counters.
    std::map<std::string, double>   open_;    ///< Left out now: satellite to LeftOut time.
    std::size_t                     epochs_{0};
};

} // namespace GnssProcessor
