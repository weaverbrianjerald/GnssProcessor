#pragma once
/**
 * @file ObsEpochBuffer.hpp
 * @brief The user's buffer of observation epochs between two network epochs (card U1S).
 *
 * One plain value type serves the real-time engine and the consumer replay.  Epochs are pushed in time order; the
 * epoch of a network epoch t_n is taken when the filter is to run it, with the loss-of-lock flags of every earlier
 * second that was not handed to the filter OR-ed in; a network epoch the filter does not run (skipped) gives its own
 * flags to the next one.  The rule is that of the 30 s decimation (os_decimate.py of card U1S, equal at the user to
 * the receiver converter's own 30 s file at 14 of 14 COVL starts): a flag stays pending per (satellite, code) until
 * that code's next observation handed to the filter.
 */

#include "rinex/RinexParser.hpp"

#include <deque>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

    class ObsEpochBuffer {
    public:
        /// Counters for the run-end line.
        struct Counters {
            long long pushed{ 0 };           ///< Epochs pushed.
            long long taken{ 0 };            ///< Network epochs taken for the filter.
            long long skipped{ 0 };          ///< Network epochs skipped (their flags kept pending).
            long long folded{ 0 };           ///< Epochs dropped without being handed over (their flags kept pending).
            long long flags_pending{ 0 };    ///< (satellite, code) flags entered into the pending set.
            long long flags_applied{ 0 };    ///< Of them, OR-ed into a handed epoch.
            long long flags_raised{ 0 };     ///< Of those, changing the handed epoch's flag.
        };

        /**
         * @brief Append one observation epoch (all its observations share one time).
         * @param epoch The observations; an empty epoch is ignored.
         */
        void push(const std::vector<RinexObservation>& epoch);

        /**
         * @brief Take the epoch of network epoch @p t_n for the filter.
         *
         * Every buffered epoch before it is folded (its flags enter the pending set) and dropped; the pending flags of
         * each code present in the taken epoch are OR-ed into it and cleared.
         *
         * @param t_n  The network epoch.
         * @param tol  Seconds within which a buffered epoch's time is t_n.
         * @return The epoch with the flags applied; none when the buffer holds no epoch at t_n (the epochs before it
         *         are then still folded and dropped).
         */
        std::optional<std::vector<RinexObservation>> takeNetworkEpoch(const GnssTime& t_n, double tol);

        /**
         * @brief Skip network epoch @p t_n: it and every epoch before it are folded and dropped.
         * @param t_n  The network epoch.
         * @param tol  Seconds within which a buffered epoch's time is t_n.
         */
        void skipNetworkEpoch(const GnssTime& t_n, double tol);

        /**
         * @brief Fold and drop every epoch older than @p keep_s before the newest (a bound on the buffer).
         * @param keep_s Seconds kept.
         */
        void trim(double keep_s);

        /// @return The newest epoch's time, none when empty.
        std::optional<GnssTime> newestTime() const;
        /// @return The number of epochs buffered.
        std::size_t size() const { return epochs_.size(); }
        /// @return The counters.
        const Counters& counters() const { return counters_; }

    private:
        void fold_(const std::vector<RinexObservation>& epoch);
        void apply_(std::vector<RinexObservation>& epoch);

        std::deque<std::pair<double, std::vector<RinexObservation>>> epochs_;  ///< (continuous seconds, epoch).
        std::map<std::pair<std::string, std::string>, int> pending_;         ///< (satellite, code) -> OR of flags.
        Counters counters_;
    };

}  // namespace GnssProcessor
