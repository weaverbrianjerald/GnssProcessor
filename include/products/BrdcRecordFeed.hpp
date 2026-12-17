#pragma once
/**
 * @file BrdcRecordFeed.hpp
 * @brief The broadcast records of a navigation file, fed to the ephemeris store at the instant a rule assigns each
 *        one: the rule of the network under @c network.apriori_source @c brdc_rts, which a user replaying its
 *        product repeats.
 *
 * Under @c brdc_rts the network stages every record of the navigation file and inserts each into
 * @c LiveEphemerisStore at the first epoch at or after its feed instant (network/driver/EpochAdmission.cpp).  Two
 * rules (@c network.brdc_feed):
 *  - **toc** (the default): the instant is the record's clock reference time.  A GPS record is then fed about two
 *    hours after a receiver could hold it, a Galileo record about eleven minutes before (the IGS merged files of
 *    2026: every Galileo record is transmitted after its toc, median 685 s).
 *  - **transmission**: the instant is the record's transmission time (RINEX ORBIT-7 field 1) plus a delay.  On the
 *    network the delay is the switch delay (@c network.brdc_switch_delay_s): the network keeps evaluating and
 *    stamping the records it already holds until a new record is that old since its transmission.  On a user the
 *    delay is the receiver's own lag (@c network.closed_loop.brdc_receiver_lag_s, a test key, 0 by default), so a
 *    user whose lag is below the network's switch delay holds every record the network stamps.  A record without a
 *    transmission time has no instant under this rule and is dropped (counted).
 *
 * The store keeps the freshest toe and overwrites a record of equal toe in place, so of two records of one satellite
 * and one feed instant the later in file order stays; the staging sort is stable for that reason.  Each emitted clock
 * record is a correction to the broadcast clock of the record the network's store held (its @c iode), and the
 * network evaluated the broadcast orbit of that record.
 *
 * This type is the one definition of the rule: the network's staging and feed and the replay's both call
 * @ref brdcFeedGpsSeconds, so they cannot drift apart.
 */

#include "products/BroadcastEphemerisTypes.hpp"
#include "products/LiveEphemerisStore.hpp"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

/// @brief The instant a staged broadcast record enters the ephemeris store.
enum class BrdcFeedRule {
    Toc,            ///< At its clock reference time (toc).
    Transmission    ///< At its transmission time plus a delay.
};

/// @brief A feed rule and its delay.
struct BrdcFeedTiming {
    BrdcFeedRule rule{BrdcFeedRule::Toc};   ///< Which instant of the record.
    double       delay_s{0.0};              ///< Seconds added to the transmission time (Transmission only; 0 under Toc).
};

/**
 * @brief The feed instant of a record under a rule, continuous GPS seconds.
 * @param e  A GPS / Galileo / BeiDou / QZSS record.
 * @param t  The rule.
 * @return Under Toc, the record's toc; under Transmission, its transmission time plus @c t.delay_s (meaningful only
 *         when @c e.has_transmission_time is true: the staging drops the others).
 */
inline double brdcFeedGpsSeconds(const BroadcastEphemeris& e, const BrdcFeedTiming& t) {
    return t.rule == BrdcFeedRule::Toc ? brdcTocGpsSeconds(e) : brdcTransmissionGpsSeconds(e) + t.delay_s;
}

/**
 * @brief The text of a rule, as the S line and the key spell it.
 * @param r The rule.
 * @return "toc" or "transmission".
 */
inline const char* brdcFeedRuleName(BrdcFeedRule r) {
    return r == BrdcFeedRule::Toc ? "toc" : "transmission";
}

/**
 * @brief Reads a rule from its text.
 * @param s "toc" or "transmission" (lower case).
 * @return The rule, or nothing for any other text.
 */
inline std::optional<BrdcFeedRule> parseBrdcFeedRule(const std::string& s) {
    if (s == "toc") return BrdcFeedRule::Toc;
    if (s == "transmission") return BrdcFeedRule::Transmission;
    return std::nullopt;
}

/**
 * @brief Navigation records staged by their feed instant and fed to a store as an epoch reaches them.
 *
 * Plain value type: the rule, the staged records and a cursor.  Built once from a parsed navigation file;
 * @ref feed is called once per epoch with the epoch time.
 */
struct BrdcRecordFeed {
    BrdcFeedTiming                  timing;                       ///< The rule the records were staged by.
    std::vector<BroadcastEphemeris> staged;                       ///< The records, sorted stably by feed instant.
    std::size_t                     cursor{0};                    ///< Index of the first record not yet fed.
    std::size_t                     dropped_no_transmission{0};   ///< Records dropped for lack of a transmission time.

    /**
     * @brief Stages records under a rule, in place: drops the records without a satellite name (the store ignores
     *        them) and, under Transmission, those without a transmission time; sorts the rest stably by feed instant.
     * @param nav     The records (file order on entry); staged on return.
     * @param timing  The rule.
     * @return The number of records dropped for lack of a transmission time (0 under Toc).
     */
    static std::size_t stage(std::vector<BroadcastEphemeris>& nav, const BrdcFeedTiming& timing) {
        nav.erase(std::remove_if(nav.begin(), nav.end(),
                                 [](const BroadcastEphemeris& e) { return e.satellite.empty(); }),
                  nav.end());
        std::size_t dropped = 0;
        if (timing.rule == BrdcFeedRule::Transmission) {
            const std::size_t before = nav.size();
            nav.erase(std::remove_if(nav.begin(), nav.end(),
                                     [](const BroadcastEphemeris& e) { return !e.has_transmission_time; }),
                      nav.end());
            dropped = before - nav.size();
        }
        std::stable_sort(nav.begin(), nav.end(),
                         [&](const BroadcastEphemeris& a, const BroadcastEphemeris& b) {
                             return brdcFeedGpsSeconds(a, timing) < brdcFeedGpsSeconds(b, timing);
                         });
        return dropped;
    }

    /**
     * @brief Stages a navigation file's records as the brdc_rts network does under @p timing.
     * @param nav     The records as @c RinexNavParser::parse returned them (file order).
     * @param timing  The rule (default: by toc).
     * @return The feed, cursor at 0.
     */
    static BrdcRecordFeed fromRecords(std::vector<BroadcastEphemeris> nav, const BrdcFeedTiming& timing = {}) {
        BrdcRecordFeed f;
        f.timing = timing;
        f.dropped_no_transmission = stage(nav, timing);
        f.staged = std::move(nav);
        return f;
    }

    /**
     * @brief Inserts every staged record whose feed instant is at or before @p now_s.
     * @param store  The ephemeris store (records are inserted as from the IGS stream).
     * @param now_s  The epoch time, continuous GPS seconds.
     * @return The number of records inserted by this call.
     */
    std::size_t feed(LiveEphemerisStore& store, double now_s) {
        std::size_t n = 0;
        while (cursor < staged.size() && brdcFeedGpsSeconds(staged[cursor], timing) <= now_s) {
            store.insert(staged[cursor], /*from_igs=*/true);
            ++cursor;
            ++n;
        }
        return n;
    }
};

} // namespace GnssProcessor
