/**
 * @file UserReadClock.cpp
 * @brief The satellite clock a user reads across a broadcast record change (see UserReadClock.hpp).
 */

#include "realtime/UserReadClock.hpp"

#include "math/TimeUtils.hpp"               // GnssTime
#include "products/LiveEphemerisStore.hpp"  // recordStepMetres

#include <cmath>

namespace GnssProcessor {

double userReadClockM(const LiveEphemerisStore& eph, const std::string& sat, const GnssTime& t, double c0_m,
                      int iode, int iode_ref, bool orbit_follows_record, bool* unknown) {
    if (unknown) *unknown = false;
    if (iode < 0 || iode_ref < 0 || iode == iode_ref) return c0_m;
    // The step from the reference record to the stamped one: the reference's clock less the stamped one's
    // (plus the orbit's radial change on a "brdc:" product).  The user applies brdc_iode + c0, which is
    // brdc_ref + (c0 - step).
    const auto step = eph.recordStepMetres(sat, t, iode_ref, iode, orbit_follows_record);
    if (!step) {
        if (unknown) *unknown = true;
        return c0_m;
    }
    return c0_m - *step;
}

HistoryRebase rebaseHistoryToRecord(const LiveEphemerisStore& eph, const std::string& sat,
                                    std::array<std::pair<double, double>, 2>& hist, int n, int& hist_record,
                                    int record, double clock_coeff, bool orbit_follows_record) {
    const int from = hist_record;
    hist_record = record;
    if (n <= 0 || from < 0 || record < 0 || from == record) return HistoryRebase::None;
    std::array<double, 2> shift{ 0.0, 0.0 };
    for (int i = 0; i < n && i < 2; ++i) {
        const double ts   = hist[static_cast<std::size_t>(i)].first;
        const int    week = static_cast<int>(std::floor(ts / 604800.0));
        const GnssTime t{ week, ts - 604800.0 * week };
        bool unknown = false;
        // An entry formed from a correction stamped with `from`, read against this epoch's record.
        shift[static_cast<std::size_t>(i)] = userReadClockM(eph, sat, t, 0.0, from, record, orbit_follows_record, &unknown);
        if (unknown) return HistoryRebase::Unknown;
    }
    for (int i = 0; i < n && i < 2; ++i)
        hist[static_cast<std::size_t>(i)].second += clock_coeff * shift[static_cast<std::size_t>(i)];
    return HistoryRebase::Rebased;
}

} // namespace GnssProcessor
