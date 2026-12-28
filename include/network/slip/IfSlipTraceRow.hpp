#pragma once
/**
 * @file IfSlipTraceRow.hpp
 * @brief One row of the IF-phase slip trace (network_if_slip.csv, network.trace_slip_events), appended to a
 *        buffer that the trace writes whole.
 *
 * The values are the IF-TD test's decision context for one (station, satellite, pair) sample, as
 * networkSlipIfTdDriver (network/slip/SlipQc.cpp) has them when it writes the row; the writer forms the two
 * cells that depend on the satellite centring (dd and med) from them as the driver did.  Kept apart from
 * SlipQc.hpp (45 direct includers) so that its unit suite reaches the writer without that header.
 */

#include <string>
#include <string_view>

namespace GnssProcessor {

/// The values of one IF-phase slip trace row (network_if_slip.csv), in the order of its columns.
struct IfSlipTraceRow {
    int              week{0};             ///< The epoch's GPS week.
    double           tow{0.0};            ///< The epoch's time of week (s).
    std::string_view station;             ///< The station's name.
    std::string_view sat;                 ///< The satellite ("G05").
    std::string_view sig1;                ///< The pair's first phase signal in key order ("L1C", or "L2W" of L2W_L5Q).
    std::string_view sig2;                ///< The pair's second phase signal ("L2W" or "L5Q").
    double           el{0.0};             ///< Elevation (deg).
    bool             sat_centre{false};   ///< The satellite centring or the stations' moves are armed: dd may differ from dd_raw.
    double           dd{0.0};             ///< The IF step after the satellite centring and the station's move (m).
    double           dd_raw{0.0};         ///< The IF step before them (m).
    double           med{0.0};            ///< The median of the pair's pool, over every present station (m).
    double           s_pool{0.0};         ///< The pooled scale (m).
    double           ewma_scale{0.0};     ///< The station's EWMA scale before this epoch's update (m).
    long             count{0};            ///< The station's clean-sample count before this epoch's update.
    double           w{0.0};              ///< The shrinkage weight.
    double           s_eff{0.0};          ///< The effective scale (m).
    double           emap{0.0};           ///< The elevation map.
    double           thr{0.0};            ///< The threshold (m).
    double           floor_m{0.0};        ///< The floor (m).
    double           abs_dev{0.0};        ///< |dd - med| (m).
    bool             flagged{false};      ///< The sample flagged.
    bool             carry_warm{false};   ///< The carry was warm.
    bool             is_ref{false};       ///< The detector's reference arc.
};

/**
 * @brief Append one row of network_if_slip.csv to @p buf (not cleared), ending with '\n'.
 *
 * Every cell keeps the formatter the trace has used: the week and the count in decimal ("{}", as the
 * stream's default for an int and a long), the time of week, the weight and the elevation map at three
 * decimals, the elevation at two, the metric values at six ("{:.3f}", "{:.2f}", "{:.6f}"), the flags as 1 or
 * 0, the texts as they are.  With @c sat_centre the dd cell is dd_raw and the med cell dd_raw - dd + med, so that
 * their difference is the value tested; else they are dd and med.
 *
 * @param buf The row is appended here.
 * @param r   The row's values.
 */
void ifSlipTraceRowAppend(std::string& buf, const IfSlipTraceRow& r);

}  // namespace GnssProcessor
