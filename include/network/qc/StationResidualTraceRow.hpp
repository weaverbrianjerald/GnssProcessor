#pragma once
/**
 * @file StationResidualTraceRow.hpp
 * @brief One row of the post-fit RAIM station-residual trace (network_station_residuals.csv,
 *        network.trace_station_residuals), appended to a buffer that the trace writes whole.
 *
 * networkPostFitRaim (network/qc/Raim.cpp) writes one row per (station, satellite) cell of the
 * epoch.  The week, the time of week and the robust scale are the same on every row of an epoch:
 * they are formatted once per epoch into a prefix and a suffix, and each row adds its station,
 * satellite and two statistics between them.  Kept apart from Raim.hpp so that its unit suite
 * reaches the writer without that header.
 */

#include <string>
#include <string_view>

namespace GnssProcessor {

/// The cells of the station-residual trace that are constant over one epoch, formatted once.
struct StationResidualTraceEpoch {
    std::string prefix;   ///< "week,tow," (the week in decimal, the time of week at three decimals).
    std::string suffix;   ///< ",sigma0\n" (the robust scale at three decimals, then the line end).
};

/**
 * @brief The constant cells of one epoch's rows.
 *
 * The week takes "{}" (the decimal digits, with a minus sign when negative, as the trace's stream
 * gave an int in the classic locale); the time of week and the scale take "{:.3f}", the formatter
 * the trace has used for them.
 *
 * @param week   The epoch's GPS week.
 * @param tow    The epoch's time of week (s).
 * @param sigma0 The epoch's robust a-posteriori scale.
 * @return The prefix and the suffix.
 */
StationResidualTraceEpoch stationResidualTraceEpoch(int week, double tow, double sigma0);

/**
 * @brief Append one row of network_station_residuals.csv to @p buf (not cleared), ending with '\n'.
 *
 * The row is the epoch's prefix, the station and the satellite as they are, the largest
 * standardized residual and its normalized value at three decimals ("{:.3f}", as before), and the
 * epoch's suffix.
 *
 * @param buf     The row is appended here.
 * @param e       The epoch's constant cells (@ref stationResidualTraceEpoch).
 * @param station The station's name.
 * @param sat     The satellite ("G05").
 * @param r_max   The cell's largest standardized post-fit residual (s_raw).
 * @param s_norm  r_max over the epoch's scale (s_norm).
 */
void stationResidualTraceRowAppend(std::string& buf, const StationResidualTraceEpoch& e,
                                   std::string_view station, std::string_view sat, double r_max,
                                   double s_norm);

}  // namespace GnssProcessor
