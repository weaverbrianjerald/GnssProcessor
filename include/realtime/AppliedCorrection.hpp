#pragma once
/**
 * @file AppliedCorrection.hpp
 * @brief The satellite correction a phase row applies, as one number: the quantity whose step the
 *        user's step tests read.
 *
 * Three tests of the user engine (RealTimeEngineSsrBreaks.cpp) follow a satellite's products from
 * epoch to epoch and ask whether they stepped: the keep-holds check of a datum change
 * (DatumHold.hpp), the keep check of a single-satellite mark (MarkKeep.hpp) and the float kept
 * through a satellite's unsettled time (UnsettledFloat.hpp).  What can harm the user is a step of
 * what its phase row applies.  The stream's clock c0 (m) is added to the satellite clock, which
 * enters the row at @ref kSatClockPartial (-1); the stream's phase bias enters it at
 * @ref kSatBiasSign (+1).  So the row applies the bias less the clock:
 *   - a clock and a bias that move alike leave the row where it was;
 *   - a clock and a bias that move oppositely move it by twice the amount.
 *
 * The first two tests were built on the sum, c0 plus bias, which reads those two cases the wrong
 * way round.  They keep that form unless @c network.closed_loop.keep_tests_applied_correction is
 * set (@ref keepTestCorrectionM); the third reads @ref appliedCorrectionM always.
 */

#include "measurement/ObservationEquation.hpp"   // kSatClockPartial, kSatBiasSign

namespace GnssProcessor {

/**
 * @brief The satellite correction a phase row applies: the clock and the bias, each with the sign
 *        it has in the row.
 * @param clock_c0_m The stream's clock correction c0 (m).
 * @param bias_m     The stream's phase bias of the signal (m).
 * @return The bias less the clock (m).
 */
constexpr double appliedCorrectionM(double clock_c0_m, double bias_m) {
    return kSatClockPartial * clock_c0_m + kSatBiasSign * bias_m;
}

/**
 * @brief What the two keep tests (a datum change, a single-satellite mark) follow.
 * @param clock_c0_m The stream's clock correction c0 (m).
 * @param bias_m     The stream's phase bias of the signal (m).
 * @param applied    @c network.closed_loop.keep_tests_applied_correction.
 * @return @ref appliedCorrectionM when @p applied; otherwise the sum of clock and bias, as built.
 */
constexpr double keepTestCorrectionM(double clock_c0_m, double bias_m, bool applied) {
    return applied ? appliedCorrectionM(clock_c0_m, bias_m) : clock_c0_m + bias_m;
}

} // namespace GnssProcessor
