/**
 * @file test_consumer_sat_trace_one_buffer.cpp
 * @brief formatConsumerSatRow, which writes the optional fields straight into the row's buffer, against the formatter
 *        it replaced, which formatted each optional field into a string of its own first.
 *
 * The replaced formatter (39d3899) is carried verbatim below as @c referenceRow.  Every row of a table is formatted by
 * both and compared byte for byte.  The table covers every branch of the row:
 *  - each of the fourteen presence flags on and off, in all 16,384 combinations, and the sd_pivot rule (written when
 *    either between-satellite row is present);
 *  - signs and widths of each format: 6 dp metres (zero, negative zero, values that round to zero of either sign,
 *    sub-millimetre, large, huge, infinities, NaN), 6 significant digits for variances (the fixed and the exponent
 *    forms), integers (zero, negative, the int limits), the 3 dp week-of-time and elevation columns;
 *  - empty and long text fields, including rows longer than fmt's inline buffer of 500 characters.
 *
 * A second case mirrors the per-epoch harvest's pair split (RealTimeEngine::traceConsumerSat_): a label split once per
 * run of equal labels gives, on every row, the same pair as splitting that row's label.
 *
 * Suite ConsumerSatTraceOneBuffer is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "common/GnssIdentity.hpp"
#include "realtime/ConsumerSatTrace.hpp"

#include <fmt/format.h>

#include <climits>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

using namespace GnssProcessor;

namespace {

// ---- The formatter at 39d3899, verbatim (names prefixed ref) ----------------------------------------------------

/// A metre quantity at 6 dp, or an empty field when the consumer had none.
inline std::string refOptM(bool have, double v) {
    return have ? fmt::format("{:.6f}", v) : std::string();
}
/// An integer counter, or an empty field when that channel carries none.
inline std::string refOptI(bool have, int v) {
    return have ? fmt::format("{}", v) : std::string();
}
/// A variance at 6 significant digits.
inline std::string refOptVar(bool have, double v) {
    return have ? fmt::format("{:.6g}", v) : std::string();
}

/// The row as the formatter at 39d3899 wrote it.
std::string referenceRow(int week, double tow, const ConsumerSatRow& r) {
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
        refOptM(r.have_clk, r.clk_m), refOptM(r.have_cb, r.cb_m), refOptM(r.have_pb, r.pb_m),
        refOptI(r.have_clk_disc, r.clk_disc), refOptI(r.have_cb_disc, r.cb_disc),
        refOptI(r.have_pb_disc, r.pb_disc),
        r.ev_pb, r.ev_cb, r.ev_clk,
        refOptM(r.have_innov_code, r.innov_code_m), refOptM(r.have_innov_phase, r.innov_phase_m),
        refOptM(r.have_res_code, r.res_code_m), refOptM(r.have_res_phase, r.res_phase_m),
        refOptM(r.have_amb, r.amb_m), refOptVar(r.have_amb, r.amb_var),
        refOptM(r.have_iono, r.iono_m), refOptVar(r.have_iono, r.iono_var),
        (r.have_sd_code || r.have_sd_phase) ? r.sd_pivot : std::string(), refOptM(r.have_sd_code, r.sd_innov_code_m),
        refOptM(r.have_sd_code, r.sd_res_code_m), refOptM(r.have_sd_code, r.sd_sigma_code_m),
        refOptM(r.have_sd_phase, r.sd_innov_phase_m), refOptM(r.have_sd_phase, r.sd_res_phase_m),
        refOptM(r.have_sd_phase, r.sd_sigma_phase_m));
}

// ---- The table ----------------------------------------------------------------------------------------------------

/// A fixed linear congruential sequence, so the table is the same on every run and every machine.
struct Lcg {
    std::uint64_t s;   ///< The state.
    /// The next index below @p n.
    std::size_t pick(std::size_t n) {
        s = s * 6364136223846793005ULL + 1442695040888963407ULL;
        return static_cast<std::size_t>((s >> 33) % n);
    }
};

/// Real values covering the signs and widths of the 6 dp, 6 significant digit and 3 dp formats.
const std::vector<double>& reals() {
    static const std::vector<double> v = {
        0.0, -0.0, 4e-7, -4e-7, 5e-7, -5e-7, 0.0005, -0.0015, 0.5, -0.25, 1.234567, -3.638, 12.345678, 41.25,
        89.9995, -0.0004, 279300.5, 604799.9995, -123456.789012, 1.5e-4, 2.25e+02, 1e-8, 9.999995e-9, 1e4,
        123456.7, 1234567.0, 1e15, -1e300, 5e-324, std::numeric_limits<double>::max(),
        std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity(),
        std::numeric_limits<double>::quiet_NaN() };
    return v;
}

/// Integer values: zero, small, negative and the limits.
const std::vector<int>& ints() {
    static const std::vector<int> v = { 0, 1, 7, 11, -1, -42, 2420, INT_MAX, INT_MIN };
    return v;
}

/// Text values: empty, short (inside the small-string buffer), the event default and long joined actions.
const std::vector<std::string>& texts() {
    static const std::vector<std::string> v = {
        "", "G01", "L1C", "C1W", "E19", "none", "reset_disc", "G01-G05-G07",
        "reset_disc;reinflate_disc;translate_undeclared;reset_first_sight;reinflate_isb_skipped;flip_to_fresh;"
        "refloat_level;dhh_refused;mark_kept;reset_hold_gen;reset_gen;carry_flip;translate_refused;reset_basis",
        std::string(300, 'x') };
    return v;
}

/// A row with the presence flags of @p mask (bit k = flag k in declaration order) and values drawn from @p g.
ConsumerSatRow tableRow(unsigned mask, Lcg& g) {
    auto real = [&] { return reals()[g.pick(reals().size())]; };
    auto count = [&] { return ints()[g.pick(ints().size())]; };
    auto text = [&] { return texts()[g.pick(texts().size())]; };
    auto bit = [&](unsigned k) { return ((mask >> k) & 1u) != 0u; };
    ConsumerSatRow r;
    r.sat = text(); r.sig = text(); r.code_sig = text();
    r.elev_deg = real(); r.n_sig = count();
    r.have_clk = bit(0);  r.clk_m = real();
    r.have_cb = bit(1);   r.cb_m = real();
    r.have_pb = bit(2);   r.pb_m = real();
    r.have_clk_disc = bit(3); r.clk_disc = count();
    r.have_cb_disc = bit(4);  r.cb_disc = count();
    r.have_pb_disc = bit(5);  r.pb_disc = count();
    r.ev_pb = text(); r.ev_cb = text(); r.ev_clk = text();
    r.have_innov_code = bit(6);  r.innov_code_m = real();
    r.have_innov_phase = bit(7); r.innov_phase_m = real();
    r.have_res_code = bit(8);    r.res_code_m = real();
    r.have_res_phase = bit(9);   r.res_phase_m = real();
    r.have_amb = bit(10);  r.amb_m = real();  r.amb_var = real();
    r.have_iono = bit(11); r.iono_m = real(); r.iono_var = real();
    r.have_sd_code = bit(12); r.sd_pivot = text();
    r.sd_innov_code_m = real(); r.sd_res_code_m = real(); r.sd_sigma_code_m = real();
    r.have_sd_phase = bit(13);
    r.sd_innov_phase_m = real(); r.sd_res_phase_m = real(); r.sd_sigma_phase_m = real();
    return r;
}

}  // namespace

TEST(ConsumerSatTraceOneBuffer, EveryRowOfTheTableIsByteIdentical) {
    Lcg g{ 20261206u };
    std::size_t rows = 0, long_rows = 0, mismatches = 0;
    for (int pass = 0; pass < 3; ++pass) {
        for (unsigned mask = 0; mask < (1u << 14); ++mask) {
            const ConsumerSatRow r = tableRow(mask, g);
            const int week = ints()[g.pick(ints().size())];
            const double tow = reals()[g.pick(reals().size())];
            const std::string want = referenceRow(week, tow, r);
            const std::string got = formatConsumerSatRow(week, tow, r);
            ++rows;
            if (want.size() > 500) ++long_rows;
            if (got != want && ++mismatches <= 5)
                ADD_FAILURE() << "mask " << mask << " pass " << pass << "\n want " << want << " got  " << got;
        }
    }
    EXPECT_EQ(mismatches, 0u);
    EXPECT_EQ(rows, 3u * (1u << 14));
    EXPECT_GT(long_rows, 0u);   // rows past fmt's inline buffer were formatted too
}

TEST(ConsumerSatTraceOneBuffer, EveryRealAndCountInEachOptionalForm) {
    // Each value of the tables in each optional column, present and absent, with every other field fixed.
    for (const double v : reals()) {
        for (const bool have : { false, true }) {
            ConsumerSatRow r;
            r.sat = "G23"; r.sig = "L1W"; r.code_sig = "C1W"; r.elev_deg = v;
            r.have_clk = have; r.clk_m = v;
            r.have_amb = have; r.amb_m = v; r.amb_var = v;
            r.have_iono = have; r.iono_m = v; r.iono_var = v;
            r.have_sd_phase = have; r.sd_pivot = "G05"; r.sd_sigma_phase_m = v;
            EXPECT_EQ(formatConsumerSatRow(2420, v, r), referenceRow(2420, v, r)) << v;
        }
    }
    for (const int v : ints()) {
        for (const bool have : { false, true }) {
            ConsumerSatRow r;
            r.sat = "E19"; r.sig = "L5Q"; r.n_sig = v;
            r.have_clk_disc = have; r.clk_disc = v;
            r.have_cb_disc = have;  r.cb_disc = v;
            r.have_pb_disc = have;  r.pb_disc = v;
            EXPECT_EQ(formatConsumerSatRow(v, 0.0, r), referenceRow(v, 0.0, r)) << v;
        }
    }
}

TEST(ConsumerSatTraceOneBuffer, PairSplitOncePerRunOfLabelsMirrorsSplittingEveryRow) {
    // The harvest's rule: a label with a separator is split when it differs from the previous such label, and a
    // row with the same label reuses that split.  Labels in runs, alternating, repeated after a gap and malformed.
    const std::vector<std::string> labels = {
        "G01-G05", "G01-G05", "G01-G05", "G01-G05", "G02-G05", "G01-G05", "G02-G05", "G02-G05",
        "E11-E19", "E11-E19", "G01-", "G01-", "-G05", "G01-G05-G07", "G01-G05-G07", "G01-G05", "-", "--" };
    std::string split_label;
    SatPairId split_pair;
    for (const std::string& sat : labels) {
        ASSERT_TRUE(hasSatPairSeparator(sat));
        if (sat != split_label) {
            split_pair = SatPairId::splitAtFirstDash(sat);
            split_label = sat;
        }
        const SatPairId direct = SatPairId::splitAtFirstDash(sat);
        EXPECT_EQ(split_pair.primary, direct.primary) << sat;
        EXPECT_EQ(split_pair.reference, direct.reference) << sat;
    }
}
