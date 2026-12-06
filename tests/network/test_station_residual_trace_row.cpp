/**
 * @file test_station_residual_trace_row.cpp
 * @brief The station-residual trace's row writer (@ref GnssProcessor::stationResidualTraceEpoch and
 *        @ref GnssProcessor::stationResidualTraceRowAppend) gives, byte for byte, the rows networkPostFitRaim
 *        wrote cell by cell into its stream before it.
 *
 * The statement of the earlier source (Raim.cpp at 0a82933, networkPostFitRaim pass 2, the L13 row) is
 * carried below verbatim, without its `if (station_res_trace.is_open())`: its stream is a parameter named
 * @c station_res_trace (a std::ostringstream, the classic locale as the trace's std::ofstream, which is
 * never imbued and never given a width, a precision or a flag) and every name it reads is a parameter of
 * the same name and kind (@c a a cell with a station index, a satellite and its largest residual).
 *
 * The cells and the path each takes:
 *   - week (an int the stream inserted): "{}", the decimal digits with a minus sign when negative, compared
 *     here down to INT_MIN and up to INT_MAX;
 *   - tow, s_raw, s_norm, sigma0 (doubles the old statement already formatted with fmt "{:.3f}"): the same
 *     formatter on the same value, so every value gives the characters it gave, non-finite ones included
 *     (compared here: both zeros, values that round at the third decimal, the largest and smallest
 *     magnitudes of both signs, NaN of both signs, both infinities);
 *   - station, sat (std::string the stream inserted at width 0): the characters as they are, compared for
 *     the empty text, a long text past the short-string buffer, a text with a comma and one with a zero
 *     byte.
 * No double reaches the stream through an insertion, in the earlier statement or the writer.
 *
 * The cases: a table of rows, each compared alone; and the table as epochs of several rows through one
 * buffer cleared at each row's start against one stream, with the epoch's constant cells formatted once.
 *
 * What this suite does not check: the trace file itself (the round's identity arms compare
 * network_station_residuals.csv byte for byte).
 *
 * Suite name @c StationResidualTraceRow is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "network/qc/StationResidualTraceRow.hpp"

#include <fmt/format.h>

#include <climits>
#include <cmath>
#include <cstddef>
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
struct AmbStatLike { std::string sat; int sta{0}; double r_max{0.0}; };

/// The earlier writer: the statement of Raim.cpp at 0a82933, verbatim.
void oldRow(std::ostream& station_res_trace, const SyncedEpochLike& se,
            const std::vector<StationLike>& stations, const AmbStatLike& a, double s_norm,
            double sigma0) {
            station_res_trace << se.time.week << ',' << fmt::format("{:.3f}", se.time.tow)
                              << ',' << stations[a.sta].name << ',' << a.sat << ','
                              << fmt::format("{:.3f}", a.r_max) << ','
                              << fmt::format("{:.3f}", s_norm) << ','
                              << fmt::format("{:.3f}", sigma0) << '\n';
}

// ---- The table ----

/// The doubles: both zeros, values that round at the third decimal, the largest and smallest magnitudes of
/// both signs (normal and subnormal), large integers, NaN of both signs and both infinities.
std::vector<double> doubles() {
    const double inf = std::numeric_limits<double>::infinity();
    const double nan = std::numeric_limits<double>::quiet_NaN();
    return {0.0,    -0.0,   0.0005, 0.0015, -0.0005, 2.0005,  0.0004999, -1.9995, 12.345, 1.0,
            -1.0,   604799.999, 604799.9995, 1e16, -1e16,
            std::numeric_limits<double>::max(),        -std::numeric_limits<double>::max(),
            std::numeric_limits<double>::min(),        -std::numeric_limits<double>::min(),
            std::numeric_limits<double>::denorm_min(), -std::numeric_limits<double>::denorm_min(),
            nan,    std::copysign(nan, -1.0), inf, -inf};
}

std::vector<int> ints() { return {0, 2420, 1, -1, INT_MAX, INT_MIN}; }

std::vector<std::string> texts() {
    return {"",          "WTZZ00DEU", "G05",  "E19", "a station name longer than the short-string buffer",
            "with,comma", std::string("G0\0X", 4)};
}

/// One row's inputs, in the earlier statement's names.
struct Case {
    SyncedEpochLike se;
    std::vector<StationLike> stations = std::vector<StationLike>(1);
    AmbStatLike a;
    double s_norm{0.0};
    double sigma0{0.0};
};

/// The table: entry k takes values of each list at its own offset (cyclically); then one entry per double
/// with every double cell set to it, and one per int.
std::vector<Case> table() {
    const std::vector<double> d = doubles();
    const std::vector<int> i = ints();
    const std::vector<std::string> t = texts();
    std::vector<Case> out;
    const std::size_t rows = 4 * d.size();
    for (std::size_t k = 0; k < rows; ++k) {
        Case c;
        c.se.time.week = i[k % i.size()];
        c.se.time.tow = d[(k + 3) % d.size()];
        c.stations[0].name = t[k % t.size()];
        c.a.sat = t[(k + 2) % t.size()];
        c.a.r_max = d[(k + 1) % d.size()];
        c.s_norm = d[(k + 2) % d.size()];
        c.sigma0 = d[(k + 5) % d.size()];
        out.push_back(c);
    }
    for (const double v : d) {
        Case c;
        c.se.time.tow = c.a.r_max = c.s_norm = c.sigma0 = v;
        out.push_back(c);
    }
    for (const int v : i) {
        Case c;
        c.se.time.week = v;
        out.push_back(c);
    }
    return out;
}

/// The writer's row of a case, its epoch cells formatted for it alone.
std::string newRowOf(const Case& c) {
    std::string buf;
    stationResidualTraceRowAppend(buf, stationResidualTraceEpoch(c.se.time.week, c.se.time.tow, c.sigma0),
                                  c.stations[0].name, c.a.sat, c.a.r_max, c.s_norm);
    return buf;
}

}  // namespace

TEST(StationResidualTraceRow, EveryRowEqualsTheCellByCellRow) {
    const std::vector<Case> cases = table();
    std::size_t compared = 0;
    for (const Case& c : cases) {
        std::ostringstream old;
        oldRow(old, c.se, c.stations, c.a, c.s_norm, c.sigma0);
        EXPECT_EQ(newRowOf(c), old.str()) << "row " << compared;
        ++compared;
    }
    EXPECT_EQ(compared, cases.size());
    EXPECT_EQ(cases.size(), 4 * doubles().size() + doubles().size() + ints().size());
}

TEST(StationResidualTraceRow, EpochsThroughOneReusedBufferGiveTheStreamOfAllRows) {
    // Each epoch takes the week, time of week and scale of its first case; its rows vary the station,
    // satellite and statistics, as the cells of one epoch do.
    const std::vector<Case> cases = table();
    const std::size_t per_epoch = 5;
    std::ostringstream old, now;
    std::string buf;
    std::size_t rows = 0;
    for (std::size_t first = 0; first < cases.size(); first += per_epoch) {
        const Case& head = cases[first];
        const StationResidualTraceEpoch e =
            stationResidualTraceEpoch(head.se.time.week, head.se.time.tow, head.sigma0);
        for (std::size_t k = first; k < cases.size() && k < first + per_epoch; ++k) {
            const Case& c = cases[k];
            oldRow(old, head.se, c.stations, c.a, c.s_norm, head.sigma0);
            buf.clear();
            stationResidualTraceRowAppend(buf, e, c.stations[0].name, c.a.sat, c.a.r_max, c.s_norm);
            now.write(buf.data(), static_cast<std::streamsize>(buf.size()));
            ++rows;
        }
    }
    EXPECT_EQ(now.str(), old.str());
    std::size_t lines = 0;
    for (const char ch : now.str()) lines += (ch == '\n') ? 1 : 0;
    EXPECT_EQ(lines, rows);
    EXPECT_EQ(rows, cases.size());
}
