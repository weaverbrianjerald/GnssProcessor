#pragma once
/**
 * @file AppliedCorrection.hpp
 * @brief The satellite correction a phase row applies, as one number: the quantity whose step the
 *        user's step tests read.
 *
 * Three tests of the user engine (RealTimeEngineKeepHolds.cpp) follow a satellite's products from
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
 * way round.  @c network.closed_loop.keep_test_form chooses what they read (@ref KeepTestForm,
 * @ref keepTestCorrectionM); the default keeps the sum, as built.  The third reads
 * @ref appliedCorrectionM always.
 */

#include "measurement/ObservationEquation.hpp"   // kSatClockPartial, kSatBiasSign

#include <optional>
#include <string_view>

namespace GnssProcessor {

/**
 * @brief What the keep test of a datum change and the keep test of a single-satellite mark read
 *        (@c network.closed_loop.keep_test_form).
 *
 * The datum test reads one number per phase signal under every form: the sum of clock and bias
 * as built, the applied correction otherwise.  The mark test reads one number per phase signal
 * under the first two forms; under @ref KeepTestForm::AppliedIonoFree it reads two numbers of a
 * satellite with two phase signals, the ionosphere-free step of the applied correction and its
 * wide-lane step (@ref decideMarkKeepIonoFree, MarkKeep.hpp).
 */
enum class KeepTestForm {
    ClockPlusBias,     ///< "clock_plus_bias" (default): clock c0 plus phase bias, per signal, as built.
    Applied,           ///< "applied": the phase bias less the clock, what the row applies, per signal.
    AppliedIonoFree    ///< "applied_iono_free": the mark test on the applied correction's ionosphere-free
                       ///< step and its wide-lane step; the datum test as "applied".
};

/// The values @c network.closed_loop.keep_test_form takes, for the loader's refusal text.
inline constexpr std::string_view kKeepTestFormChoices =
    "\"clock_plus_bias\", \"applied\" or \"applied_iono_free\"";

/**
 * @brief The form named by a value of @c network.closed_loop.keep_test_form.
 * @param name "clock_plus_bias", "applied" or "applied_iono_free".
 * @return The form; empty for any other text.
 */
inline std::optional<KeepTestForm> parseKeepTestForm(std::string_view name) {
    if (name == "clock_plus_bias")   return KeepTestForm::ClockPlusBias;
    if (name == "applied")           return KeepTestForm::Applied;
    if (name == "applied_iono_free") return KeepTestForm::AppliedIonoFree;
    return std::nullopt;
}

/**
 * @brief The name of a form, as @c network.closed_loop.keep_test_form spells it.
 * @param form The form.
 * @return "clock_plus_bias", "applied" or "applied_iono_free".
 */
constexpr const char* keepTestFormName(KeepTestForm form) {
    switch (form) {
        case KeepTestForm::ClockPlusBias:   return "clock_plus_bias";
        case KeepTestForm::Applied:         return "applied";
        case KeepTestForm::AppliedIonoFree: return "applied_iono_free";
    }
    return "clock_plus_bias";
}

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
 * @brief What the two keep tests (a datum change, a single-satellite mark) follow per phase signal.
 * @param clock_c0_m The stream's clock correction c0 (m).
 * @param bias_m     The stream's phase bias of the signal (m).
 * @param form       @c network.closed_loop.keep_test_form.
 * @return The sum of clock and bias under @ref KeepTestForm::ClockPlusBias, as built;
 *         @ref appliedCorrectionM under the two other forms.
 */
constexpr double keepTestCorrectionM(double clock_c0_m, double bias_m, KeepTestForm form) {
    return form == KeepTestForm::ClockPlusBias ? clock_c0_m + bias_m : appliedCorrectionM(clock_c0_m, bias_m);
}

/**
 * @brief How the clock correction enters @ref keepTestCorrectionM: a move d of c0 moves the value by
 *        this times d.
 * @param form @c network.closed_loop.keep_test_form.
 * @return +1 under @ref KeepTestForm::ClockPlusBias; @ref kSatClockPartial under the two other forms.
 */
constexpr double keepTestClockCoefficient(KeepTestForm form) {
    return form == KeepTestForm::ClockPlusBias ? 1.0 : kSatClockPartial;
}

} // namespace GnssProcessor
