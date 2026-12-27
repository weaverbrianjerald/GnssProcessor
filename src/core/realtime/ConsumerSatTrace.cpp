/**
 * @file ConsumerSatTrace.cpp
 * @brief Pure CSV formatter for @ref GnssProcessor::ConsumerSatRow.
 *
 * Kept separate from the engine (which fills the row) and from NetworkRunTraces
 * (which owns the stream), so a unit test can pin the schema without constructing
 * a RealTimeEngine or touching a file.
 */

#include "realtime/ConsumerSatTrace.hpp"

#include <fmt/format.h>

#include <string_view>

namespace GnssProcessor {

namespace {
/// The format of an optional real column.
enum class RealForm {
    Metre,      ///< 6 dp ("{:.6f}").
    Variance    ///< 6 significant digits ("{:.6g}"); variances span ~1e-8 .. 1e4 m² over an arc.
};
/// An optional real field: the value in its column's format, or an empty field when the consumer had none.
struct OptReal {
    bool     have;   ///< False: the field is written empty.
    double   v;      ///< The value.
    RealForm form;   ///< Its column's format.
};
/// An optional counter field: the integer, or an empty field when that channel carries none.
struct OptCount {
    bool have;   ///< False: the field is written empty.
    int  v;      ///< The counter.
};

/// A metre quantity at 6 dp, or an empty field when the consumer had none.
/// Blank is never written as "0": an absent phase bias and a zero phase bias are
/// different wires, and the trace exists to tell them apart.
inline OptReal optM(bool have, double v) { return OptReal{ have, v, RealForm::Metre }; }
/// An integer counter, or an empty field when that channel carries none.
inline OptCount optI(bool have, int v) { return OptCount{ have, v }; }
/// A variance at 6 significant digits (they span ~1e-8 .. 1e4 m² over an arc).
inline OptReal optVar(bool have, double v) { return OptReal{ have, v, RealForm::Variance }; }
} // namespace

} // namespace GnssProcessor

/// An optional real field written straight into the row's buffer: the same characters as formatting the value on its
/// own with the column's format, and nothing when it is absent.
template <>
struct fmt::formatter<GnssProcessor::OptReal> {
    constexpr auto parse(format_parse_context& ctx) { return ctx.begin(); }

    template <typename FormatContext>
    auto format(const GnssProcessor::OptReal& f, FormatContext& ctx) const -> decltype(ctx.out()) {
        if (!f.have) return ctx.out();
        return f.form == GnssProcessor::RealForm::Metre ? fmt::format_to(ctx.out(), "{:.6f}", f.v)
                                                         : fmt::format_to(ctx.out(), "{:.6g}", f.v);
    }
};

/// An optional counter field written straight into the row's buffer ("{}"), or nothing when it is absent.
template <>
struct fmt::formatter<GnssProcessor::OptCount> {
    constexpr auto parse(format_parse_context& ctx) { return ctx.begin(); }

    template <typename FormatContext>
    auto format(const GnssProcessor::OptCount& f, FormatContext& ctx) const -> decltype(ctx.out()) {
        return f.have ? fmt::format_to(ctx.out(), "{}", f.v) : ctx.out();
    }
};

namespace GnssProcessor {

std::string formatConsumerSatRow(int week, double tow, const ConsumerSatRow& r) {
    // One format call writes the whole row into fmt's own buffer: the optional fields are formatted in place
    // (OptReal, OptCount), not first into strings of their own.
    return fmt::format(
        "{},{:.3f},{},{},{},{:.3f},{},"          // week,tow,sat,sig,code_sig,elev,n_sig
        "{},{},{},"                              // clk_m,cb_m,pb_m
        "{},{},{},"                              // clk_disc,cb_disc,pb_disc
        "{},{},{},"                              // ev_pb,ev_cb,ev_clk
        "{},{},"                                 // innov_code_m,innov_phase_m
        "{},{},"                                 // res_code_m,res_phase_m
        "{},{},{},{},"                           // amb_m,amb_var,iono_m,iono_var
        "{},{},{},{},"                           // sd_pivot,sd_innov_code_m,sd_res_code_m,sd_sigma_code_m
        "{},{},{}\n",                            // sd_innov_phase_m,sd_res_phase_m,sd_sigma_phase_m
        week, tow, r.sat, r.sig, r.code_sig, r.elev_deg, r.n_sig,
        optM(r.have_clk, r.clk_m), optM(r.have_cb, r.cb_m), optM(r.have_pb, r.pb_m),
        optI(r.have_clk_disc, r.clk_disc), optI(r.have_cb_disc, r.cb_disc),
        optI(r.have_pb_disc, r.pb_disc),
        r.ev_pb, r.ev_cb, r.ev_clk,
        optM(r.have_innov_code, r.innov_code_m), optM(r.have_innov_phase, r.innov_phase_m),
        optM(r.have_res_code, r.res_code_m), optM(r.have_res_phase, r.res_phase_m),
        optM(r.have_amb, r.amb_m), optVar(r.have_amb, r.amb_var),
        optM(r.have_iono, r.iono_m), optVar(r.have_iono, r.iono_var),
        (r.have_sd_code || r.have_sd_phase) ? std::string_view(r.sd_pivot) : std::string_view(),
        optM(r.have_sd_code, r.sd_innov_code_m),
        optM(r.have_sd_code, r.sd_res_code_m), optM(r.have_sd_code, r.sd_sigma_code_m),
        optM(r.have_sd_phase, r.sd_innov_phase_m), optM(r.have_sd_phase, r.sd_res_phase_m),
        optM(r.have_sd_phase, r.sd_sigma_phase_m));
}

} // namespace GnssProcessor
