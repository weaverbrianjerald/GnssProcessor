/**
 * @file test_if_slip_trace_row.cpp
 * @brief The IF-phase slip trace's row writer (@ref GnssProcessor::ifSlipTraceRowAppend) gives, byte for byte,
 *        the rows networkSlipIfTdDriver wrote cell by cell into its stream before it.
 *
 * The statement of the earlier source (SlipQc.cpp at 39d3899, networkSlipIfTdDriver, the trace row) is
 * carried below verbatim, without its `if (if_slip_trace.is_open())`: its stream is a parameter named
 * @c if_slip_trace (a std::ostringstream, the classic locale as the trace's std::ofstream) and every name
 * it reads is a parameter of the same name and kind (@c sat_centre a pointer, @c sp a pointer to a pair
 * sample, @c sc a scale with a long count).
 *
 * The cases: a table of rows (negative zero, values that round at the last digit of two, three and six
 * decimals, a large and a tiny value of both signs, NaN and both infinities in every double cell, the
 * centring's sum where the order of the terms matters, counts and weeks down to their type's minimum and up
 * to its maximum, empty text cells, every flag both ways, the centring on and off); each row compared alone,
 * and the whole table through one buffer cleared at each row's start against one stream.
 *
 * What this suite does not check: the trace file itself (the round's identity arms compare network_if_slip.csv
 * byte for byte).
 *
 * Suite name @c IfSlipTraceRow is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "network/slip/IfSlipTraceRow.hpp"

#include <fmt/format.h>

#include <climits>
#include <cmath>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

using namespace GnssProcessor;

namespace {

// ---- The names the earlier statement reads ----

struct SyncedTime { int week{0}; double tow{0.0}; };
struct SyncedEpochLike { SyncedTime time; };
struct StationLike { std::string name; };
struct PairSampleLike { int sta{0}; std::string sat, sig1, sig2; double dd{0.0}, el{0.0}; bool is_ref{false};
                        double dd_raw{0.0}; };
struct ScaleLike { double ewma_scale{0.0}; long count{0}; };

/// The earlier writer: the statement of SlipQc.cpp at 39d3899, verbatim.
void oldRow(std::ostream& if_slip_trace, const SyncedEpochLike& se, const std::vector<StationLike>& stations,
            const PairSampleLike* sp, const int* sat_centre, double med, double s_pool, const ScaleLike& sc,
            double w, double s_eff, double emap, double thr, double floor_m, double abs_dev, bool flagged,
            bool carry_warm) {
                        if_slip_trace
                            << se.time.week << ',' << fmt::format("{:.3f}", se.time.tow) << ','
                            << stations[sp->sta].name << ',' << sp->sat << ','
                            << sp->sig1 << ',' << sp->sig2 << ','
                            << fmt::format("{:.2f}", sp->el) << ','
                            << fmt::format("{:.6f}", sat_centre ? sp->dd_raw : sp->dd) << ','
                            << fmt::format("{:.6f}", sat_centre ? (sp->dd_raw - sp->dd + med) : med) << ','
                            << fmt::format("{:.6f}", s_pool) << ',' << fmt::format("{:.6f}", sc.ewma_scale) << ','
                            << sc.count << ',' << fmt::format("{:.3f}", w) << ','
                            << fmt::format("{:.6f}", s_eff) << ',' << fmt::format("{:.3f}", emap) << ','
                            << fmt::format("{:.6f}", thr) << ',' << fmt::format("{:.6f}", floor_m) << ','
                            << fmt::format("{:.6f}", abs_dev) << ',' << (flagged ? 1 : 0) << ','
                            << (carry_warm ? 1 : 0) << ','
                            // The detector's own reference flag (§22 column).  On a
                            // reference arc dd is identically 0, so `flagged` above
                            // is structurally false and the pooled test carries no
                            // information; the common-band scope's reference-arc
                            // clause reacts to that.  Trace-only.
                            << (sp->is_ref ? 1 : 0) << '\n';
}

// ---- The table ----

/// The doubles: negative zero, values that round at the last digit of two, three and six decimals, a large
/// and a tiny value of both signs, NaN and both infinities.
std::vector<double> doubles() {
    const double inf = std::numeric_limits<double>::infinity();
    return {0.0,    -0.0,     0.125,  0.005,  -0.0005, 2.0000005, 0.0000004999, -1.9999995, 12.345,
            1e300,  -1e300,   1e-300, -1e-300, 1e16,   -1e16,     123456.789012345,
            std::numeric_limits<double>::quiet_NaN(), inf, -inf};
}

std::vector<long> longs() { return {0, 1, 42, 1000000, LONG_MAX, -1, LONG_MIN}; }
std::vector<int> ints() { return {0, 2417, 1, -1, INT_MAX, INT_MIN}; }
std::vector<std::string> texts() { return {"", "WTZZ00DEU", "G05", "L1C", "L2W", "E19", "L5Q"}; }

/// One row's inputs, in the earlier statement's names and in the writer's row.
struct Case {
    SyncedEpochLike se;
    std::vector<StationLike> stations = std::vector<StationLike>(1);
    PairSampleLike sp;
    bool centre{false};
    double med{0.0}, s_pool{0.0};
    ScaleLike sc;
    double w{0.0}, s_eff{0.0}, emap{0.0}, thr{0.0}, floor_m{0.0}, abs_dev{0.0};
    bool flagged{false}, carry_warm{false};
};

/// The table: entry k takes values of each list at its own offset (cyclically) and flags that vary with k;
/// then one entry per double with every double cell set to it (centring on and off), and one per long.
std::vector<Case> table() {
    const std::vector<double> d = doubles();
    const std::vector<long> n = longs();
    const std::vector<int> i = ints();
    const std::vector<std::string> t = texts();
    std::vector<Case> out;
    const std::size_t rows = 4 * d.size();
    for (std::size_t k = 0; k < rows; ++k) {
        Case c;
        c.se.time.week = i[k % i.size()];
        c.se.time.tow = d[(k + 3) % d.size()];
        c.stations[0].name = t[k % t.size()];
        c.sp.sat = t[(k + 2) % t.size()];
        c.sp.sig1 = t[(k + 3) % t.size()];
        c.sp.sig2 = t[(k + 4) % t.size()];
        c.sp.el = d[(k + 1) % d.size()];
        c.sp.dd = d[(k + 2) % d.size()];
        c.sp.dd_raw = d[(k + 5) % d.size()];
        c.sp.is_ref = (k & 1) != 0;
        c.centre = (k & 2) != 0;
        c.med = d[(k + 7) % d.size()];
        c.s_pool = d[(k + 4) % d.size()];
        c.sc.ewma_scale = d[(k + 6) % d.size()];
        c.sc.count = n[k % n.size()];
        c.w = d[(k + 8) % d.size()];
        c.s_eff = d[(k + 9) % d.size()];
        c.emap = d[(k + 10) % d.size()];
        c.thr = d[(k + 11) % d.size()];
        c.floor_m = d[(k + 12) % d.size()];
        c.abs_dev = d[(k + 13) % d.size()];
        c.flagged = (k & 4) != 0;
        c.carry_warm = (k & 8) != 0;
        out.push_back(c);
    }
    for (const bool centre : {false, true})
        for (const double v : d) {
            Case c;
            c.centre = centre;
            c.se.time.tow = c.sp.el = c.sp.dd = c.sp.dd_raw = c.med = c.s_pool = c.sc.ewma_scale = v;
            c.w = c.s_eff = c.emap = c.thr = c.floor_m = c.abs_dev = v;
            out.push_back(c);
        }
    for (const long v : n) {
        Case c;
        c.sc.count = v;
        out.push_back(c);
    }
    // The centring's sum where the order of its terms matters: (1e16 - 1) + 1 and 1e16 - (1 - 1).
    Case order;
    order.centre = true;
    order.sp.dd_raw = 1e16;
    order.sp.dd = 1.0;
    order.med = 1.0;
    out.push_back(order);
    return out;
}

/// The writer's row of a case.
IfSlipTraceRow rowOf(const Case& c) {
    IfSlipTraceRow r;
    r.week = c.se.time.week;
    r.tow = c.se.time.tow;
    r.station = c.stations[0].name;
    r.sat = c.sp.sat;
    r.sig1 = c.sp.sig1;
    r.sig2 = c.sp.sig2;
    r.el = c.sp.el;
    r.sat_centre = c.centre;
    r.dd = c.sp.dd;
    r.dd_raw = c.sp.dd_raw;
    r.med = c.med;
    r.s_pool = c.s_pool;
    r.ewma_scale = c.sc.ewma_scale;
    r.count = c.sc.count;
    r.w = c.w;
    r.s_eff = c.s_eff;
    r.emap = c.emap;
    r.thr = c.thr;
    r.floor_m = c.floor_m;
    r.abs_dev = c.abs_dev;
    r.flagged = c.flagged;
    r.carry_warm = c.carry_warm;
    r.is_ref = c.sp.is_ref;
    return r;
}

/// The earlier writer on a case.
void oldRowOf(std::ostream& out, const Case& c) {
    static const int sink = 0;   // stands for the centring's sink: present or absent
    oldRow(out, c.se, c.stations, &c.sp, c.centre ? &sink : nullptr, c.med, c.s_pool, c.sc, c.w, c.s_eff, c.emap,
           c.thr, c.floor_m, c.abs_dev, c.flagged, c.carry_warm);
}

}  // namespace

TEST(IfSlipTraceRow, EveryRowEqualsTheCellByCellRow) {
    const std::vector<Case> cases = table();
    std::size_t compared = 0;
    for (const Case& c : cases) {
        std::ostringstream old;
        oldRowOf(old, c);
        std::string now;
        ifSlipTraceRowAppend(now, rowOf(c));
        EXPECT_EQ(now, old.str()) << "row " << compared;
        ++compared;
    }
    EXPECT_EQ(compared, cases.size());
    EXPECT_EQ(cases.size(), 4 * doubles().size() + 2 * doubles().size() + longs().size() + 1);
}

TEST(IfSlipTraceRow, OneBufferClearedAtEachRowGivesTheStreamOfAllRows) {
    const std::vector<Case> cases = table();
    std::ostringstream old, now;
    std::string buf;
    for (const Case& c : cases) {
        oldRowOf(old, c);
        buf.clear();
        ifSlipTraceRowAppend(buf, rowOf(c));
        now.write(buf.data(), static_cast<std::streamsize>(buf.size()));
    }
    EXPECT_EQ(now.str(), old.str());
    std::size_t lines = 0;
    for (const char ch : now.str()) lines += (ch == '\n') ? 1 : 0;
    EXPECT_EQ(lines, cases.size());
}
