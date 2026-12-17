#pragma once
/**
 * @file BrdcTocFeed.hpp
 * @brief The broadcast records of a navigation file, fed to the ephemeris store by their
 *        clock reference time (toc), the rule of the network under
 *        @c network.apriori_source @c brdc_rts.
 *
 * Under @c brdc_rts the network stages every record of the navigation file, sorted stably by
 * toc, and inserts each record into @c LiveEphemerisStore at the first epoch at or after its
 * toc (network/driver/EpochAdmission.cpp).  The store keeps the freshest toe and overwrites
 * a record of equal toe in place, so at each satellite and toc the record that stays is
 * the last one in file order (in the IGS merged files a Galileo I/NAV record follows the
 * F/NAV record of the same toc).  Each emitted clock record is a correction to the
 * broadcast clock of the record the store held (its @c iode), and the network evaluated
 * the broadcast orbit of the record its store selected.
 *
 * A consumer that replays such a product must therefore hold the same records at the same
 * times: the same file, every record, the same order, the same insertion rule.  This type
 * is that rule, so the replay cannot drift from it.
 */

#include "products/BroadcastEphemerisTypes.hpp"
#include "products/LiveEphemerisStore.hpp"

#include <algorithm>
#include <cstddef>
#include <utility>
#include <vector>

namespace GnssProcessor {

/**
 * @brief Navigation records staged by toc and fed to a store as an epoch reaches them.
 *
 * Plain value type: the staged records and a cursor.  Built once from a parsed navigation
 * file; @ref feed is called once per epoch with the epoch time.
 */
struct BrdcTocFeed {
    std::vector<BroadcastEphemeris> staged;  ///< Every record with a satellite name, sorted stably by toc.
    std::size_t cursor{0};                   ///< Index of the first record not yet fed.

    /**
     * @brief Stages a navigation file's records as the brdc_rts network does.
     * @param nav The records as @c RinexNavParser::parse returned them (file order).
     * @return The feed: records without a satellite name dropped (the store ignores them),
     *         the rest sorted stably by toc, cursor at 0.
     */
    static BrdcTocFeed fromRecords(std::vector<BroadcastEphemeris> nav) {
        nav.erase(std::remove_if(nav.begin(), nav.end(),
                                 [](const BroadcastEphemeris& e) { return e.satellite.empty(); }),
                  nav.end());
        std::stable_sort(nav.begin(), nav.end(),
                         [](const BroadcastEphemeris& a, const BroadcastEphemeris& b) {
                             return brdcTocGpsSeconds(a) < brdcTocGpsSeconds(b);
                         });
        BrdcTocFeed f;
        f.staged = std::move(nav);
        return f;
    }

    /**
     * @brief Inserts every staged record whose toc is at or before @p now_s.
     * @param store  The ephemeris store (records are inserted as from the IGS stream).
     * @param now_s  The epoch time, continuous GPS seconds.
     * @return The number of records inserted by this call.
     */
    std::size_t feed(LiveEphemerisStore& store, double now_s) {
        std::size_t n = 0;
        while (cursor < staged.size() && brdcTocGpsSeconds(staged[cursor]) <= now_s) {
            store.insert(staged[cursor], /*from_igs=*/true);
            ++cursor;
            ++n;
        }
        return n;
    }
};

} // namespace GnssProcessor
