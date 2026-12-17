#pragma once
/**
 * @file UserReadClock.hpp
 * @brief The satellite clock a user reads across a change of the broadcast record that a network
 *        clock correction is stamped with, and the re-base of the user's step-test histories on it.
 *
 * A network product stamped with a broadcast record (the C record's @c iode= token, written under the
 * broadcast a priori: "sp3+brdc:" and "brdc:" products) carries a correction to that record's clock:
 * the user applies brdc_k(t) + c0.  When the stamp moves to a new record, c0 steps by the old record's
 * clock less the new one's (under "brdc:" also by the radial change of the record's orbit, which the
 * network's clock took up), while the clock the user applies does not move.  The user's step tests
 * follow the correction from epoch to epoch (two-entry histories, a drift-corrected second
 * difference), so they would read that step as a step of the satellite.
 *
 * @ref userReadClockM gives a correction as the clock a user reads, against a reference record: the
 * stamped record's clock plus the correction, less the reference record's clock at the same instant.
 * @ref rebaseHistoryToRecord re-expresses a test's history in the record of this epoch with it, so the
 * test compares like with like and only a real step remains.
 *
 * Callers: @c RealTimeEngine::reactToDatumChange_ (the drift-corrected step of the keep test of a
 * datum change), @c RealTimeEngine::keepUnsteppedMarks_ (the keep test of a single-satellite mark, in
 * each of its forms) and @c RealTimeEngine::keepUnsettledFloat_ (the pair step of the unsettled float).
 * A correction without a stamp of its own (precise products, an IGS stream whose clock inherits its
 * orbit's IODE) is returned as it is, and no history moves.
 */

#include <array>
#include <string>
#include <utility>

namespace GnssProcessor {

class LiveEphemerisStore;
struct GnssTime;

/**
 * @brief The broadcast record a correction is stamped with on its own, or -1.
 *
 * A network clock stamped by its network (the C record's @c iode= token) arrives without an orbit
 * correction, so the store gives it its own @c clock_iode with an orbit @c iode of -1.  A decoded
 * stream's clock inherits its orbit's IODE (both move at a record change, and the step tests are not
 * armed there): it is given -1, as is a clock without any stamp.
 *
 * @param orbit_iode The orbit correction's IODE (OrbitClockCorrection::iode); -1 without an orbit.
 * @param clock_iode The clock's record (OrbitClockCorrection::clock_iode); -1 without one.
 * @return @p clock_iode when the clock carries a stamp of its own, else -1.
 */
constexpr int ownClockStamp(int orbit_iode, int clock_iode) {
    return (orbit_iode < 0 && clock_iode >= 0) ? clock_iode : -1;
}

/**
 * @brief The clock a user reads, as a correction against a reference record.
 *
 * c0 + brdc_iode(t) - brdc_ref(t), and on a "brdc:" product also less the radial change of the orbit
 * from the reference record to the stamped one (the network's clock took it up).  Both records are
 * evaluated at @p t (LiveEphemerisStore::recordStepMetres).
 *
 * @param eph                  The user's broadcast records.
 * @param sat                  Satellite id ("G01").
 * @param t                    The instant.
 * @param c0_m                 The correction (m), stamped with @p iode.
 * @param iode                 The record the correction is stamped with; -1 for none.
 * @param iode_ref             The reference record; -1 for none.
 * @param orbit_follows_record True on a "brdc:" product, whose orbit is the stamped record's.
 * @param unknown              Optional: set true when the two records differ and either is not held.
 * @return The correction against @p iode_ref (m).  @p c0_m as it is when either record is -1, the two
 *         are the same, or the step is not known.
 */
double userReadClockM(const LiveEphemerisStore& eph, const std::string& sat, const GnssTime& t, double c0_m,
                      int iode, int iode_ref, bool orbit_follows_record, bool* unknown = nullptr);

/// The outcome of @ref rebaseHistoryToRecord.
enum class HistoryRebase {
    None,      ///< No record change (or no stamp, or no history): nothing moved.
    Rebased,   ///< The history was re-expressed in the new record.
    Unknown    ///< A record change whose step is not known: the history was left as it is.
};

/**
 * @brief Re-express one key's step-test history in the record of this epoch.
 *
 * Each entry (product time in continuous GPS seconds, value) was formed from a correction stamped with
 * @p hist_record; its clock part is moved by the record step at its own time, times @p clock_coeff.
 *
 * @param eph                  The user's broadcast records.
 * @param sat                  Satellite id.
 * @param hist                 [in/out] The last two values, newest first.
 * @param n                    How many entries of @p hist are filled (0 to 2).
 * @param hist_record          [in/out] The record the history is read in; set to @p record.
 * @param record               This epoch's stamped record; -1 for none.
 * @param clock_coeff          How the correction enters a value: +1 for the sum of clock and bias, -1 for
 *                             the applied correction (bias less clock) and for its ionosphere-free pair.
 * @param orbit_follows_record True on a "brdc:" product.
 * @return What was done.
 */
HistoryRebase rebaseHistoryToRecord(const LiveEphemerisStore& eph, const std::string& sat,
                                    std::array<std::pair<double, double>, 2>& hist, int n, int& hist_record,
                                    int record, double clock_coeff, bool orbit_follows_record);

} // namespace GnssProcessor
