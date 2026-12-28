#pragma once
/**
 * @file CarryClock.hpp
 * @brief The satellite clocks of the user's 1 s carry when the network sends them every second
 *        (network.closed_loop.carry.clock_each_second).
 *
 * The carry differences the phase of a second against the phase at its anchor.  By default both ends take the
 * network's clock correction from the newest record, so a correction that changed between them cancels.  With a
 * product of every 30 s that is right: the change belongs to a new solve.  With a product of every second the change
 * is the satellite clock's own motion, which the user wants, and it cancels too.
 *
 * Here the anchor keeps the correction that its filter update used.  Within one network solve the anchor end then
 * takes that one and the end of the second takes the second's, so the difference holds the clock's motion.  Two rules
 * keep what the default protects:
 *
 *   - **One solve.**  Both records must belong to the same network solve, with the same discontinuity counter and
 *     the same broadcast ephemeris behind them.  Across two solves the clocks move together with the biases, which
 *     the carry has cancelled.
 *   - **A whole system or none.**  The carry solves one receiver clock per system.  The clocks of a second share a
 *     common part, which this receiver clock takes.  A satellite whose own record cannot be used gets the common part
 *     of the others, or it would stand in the position alone.
 */

#include <map>
#include <set>
#include <string>

namespace GnssProcessor {

    struct SsrClockCorrection;

    /// One satellite's network clock correction, as one end of the carry reads it.
    struct CarryClock {
        double c0_m{ 0.0 };       ///< The correction at @ref t0_s (m).
        double c1_m_s{ 0.0 };     ///< Its rate (m/s).
        double c2_m_s2{ 0.0 };    ///< Its rate's rate (m/s^2).
        double t0_s{ 0.0 };       ///< The polynomial's reference time (continuous GPS seconds).
        double record_s{ 0.0 };   ///< The record's epoch.
        double solve_s{ 0.0 };    ///< The epoch of the network solve that its biases belong to.
        int    disc{ 0 };         ///< The discontinuity counter.
        int    iode{ -1 };        ///< The broadcast ephemeris the correction refers to; -1 without one.

        /// @brief The correction at a time.
        /// @param t_s Continuous GPS seconds.
        /// @return The correction (m).
        double at(double t_s) const;
    };

    /**
     * @brief The carry's view of a stored clock record.
     * @param rec The record.  Its solve is SsrClockCorrection::solve_time, its own epoch without one.
     * @return The view.
     */
    CarryClock carryClockOf(const SsrClockCorrection& rec);

    /// What the clocks of one second change at the anchor's end of the carry's rows.
    struct CarryClockMoves {
        /// Per satellite, what is added to the model of the anchor's end (m), so that it holds the anchor's correction in
        /// place of the second's.  A satellite without an entry is carried as by default.
        std::map<std::string, double> shift_m;
        /// The satellites whose own two records gave their shift.  The others in @ref shift_m have their system's common part.
        std::set<std::string> own;
        /// The largest shift of a satellite's own two records less its system's common part (m).
        double largest_m{ 0.0 };
    };

    /**
     * @brief The shifts of one second, system by system.
     *
     * A satellite's own two records are used when the second's is the newest epoch among its system's, and both belong to
     * one solve with one discontinuity counter and one ephemeris.  When at least half of a system's satellites are such,
     * the others get the median of their shifts.  Else the whole system is carried as by default.
     *
     * @param at_anchor   The corrections that the anchor's filter update used.
     * @param now         The corrections in the store at the second.
     * @param letters     The satellites of the second's rows, each with the letter of its receiver clock's column.
     * @param anchor_t_s  The anchor's time (continuous GPS seconds).
     * @return The shifts.  Two equal records give exactly zero.
     */
    CarryClockMoves carryClockMoves(const std::map<std::string, CarryClock>& at_anchor, const std::map<std::string, CarryClock>& now,
                                    const std::map<std::string, char>& letters, double anchor_t_s);

}  // namespace GnssProcessor
