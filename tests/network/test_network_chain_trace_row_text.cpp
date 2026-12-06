/**
 * @file test_network_chain_trace_row_text.cpp
 * @brief A trace row formatted into a buffer and written in one call gives the same bytes in the file as the chain
 *        of operator<< calls it replaces (src/core/network/solve/ChainFrame.cpp, the chain-edge and chord-table
 *        traces).
 *
 * The chain-frame traces are default std::ofstream objects opened in text mode (no format flags, the classic
 * locale).  The contract read here, for every value class those rows hold (int, long long of either sign, a blank
 * optional integer, const char*, std::string, a number with fixed and exponent decimals, a NaN and a blank cell):
 * the file written through std::ofstream::write of a fmt buffer equals, byte for byte, the file written by
 * operator<<, including the line-end translation of text mode.
 */
#include <gtest/gtest.h>

#include <fmt/format.h>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <sstream>
#include <string>

namespace {

std::string readBytes(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::ostringstream s;
    s << in.rdbuf();
    return s.str();
}

/// Writes the same three rows both ways and returns {streamed file, buffered file}.
std::pair<std::string, std::string> writeBothWays(const std::string& tag) {
    const std::filesystem::path dir = std::filesystem::temp_directory_path();
    const std::filesystem::path a = dir / ("gnss_chain_row_stream_" + tag + ".csv");
    const std::filesystem::path b = dir / ("gnss_chain_row_buffer_" + tag + ".csv");
    const double nan = std::numeric_limits<double>::quiet_NaN();
    struct Row { int week; double tow; std::string fam; long long i1; bool h1; long long l2; bool h2; double f; double q; };
    const Row rows[3] = {{2418, 259230.0, "G|L1C+L2W", -17, true, 4, true, 0.1234567, 3.25e-5},
                         {2418, 259260.5, "E|L1C+L5Q", 0, false, -9000000000LL, true, -12.5, nan},
                         {0, 0.0004, "", 123456789012LL, true, 0, false, nan, -0.0}};
    {
        std::ofstream os(a);
        for (const Row& r : rows)
            os << r.week << ',' << fmt::format("{:.3f}", r.tow) << ',' << r.fam << ','
               << fmt::format("{:.6f}", r.f) << ',' << fmt::format("{:.6e}", r.q) << ','
               << (r.h1 ? std::to_string(r.i1) : "") << ',' << "pair" << ',' << (r.h2 ? 1 : 0) << ','
               << (std::isfinite(r.f) ? fmt::format("{:.{}f}", r.f, 6) : std::string()) << '/'
               << (r.h2 ? std::to_string(r.l2) : "") << '\n';
    }
    {
        std::ofstream os(b);
        fmt::memory_buffer row;
        for (const Row& r : rows) {
            fmt::format_to(std::back_inserter(row), "{},{:.3f},{},{:.6f},{:.6e},", r.week, r.tow, r.fam, r.f, r.q);
            if (r.h1) fmt::format_to(std::back_inserter(row), "{}", r.i1);
            fmt::format_to(std::back_inserter(row), ",{},{},", "pair", r.h2 ? 1 : 0);
            if (std::isfinite(r.f)) fmt::format_to(std::back_inserter(row), "{:.{}f}", r.f, 6);
            row.push_back('/');
            if (r.h2) fmt::format_to(std::back_inserter(row), "{}", r.l2);
            row.push_back('\n');
            os.write(row.data(), static_cast<std::streamsize>(row.size()));
            row.clear();
        }
    }
    std::pair<std::string, std::string> out{readBytes(a), readBytes(b)};
    std::error_code ec;
    std::filesystem::remove(a, ec);
    std::filesystem::remove(b, ec);
    return out;
}

}  // namespace

TEST(NetworkChainTraceRowTextTest, TheBufferedRowsEqualTheStreamedRowsByteForByte) {
    const auto [streamed, buffered] = writeBothWays("eq");
    ASSERT_FALSE(streamed.empty());
    EXPECT_EQ(buffered, streamed);
}

TEST(NetworkChainTraceRowTextTest, TheIntegerAndBlankCellsReadAsExpected) {
    const auto [streamed, buffered] = writeBothWays("cells");
    (void)streamed;
    EXPECT_NE(buffered.find("2418,259230.000,G|L1C+L2W,0.123457,3.250000e-05,-17,pair,1,0.123457/4"),
              std::string::npos);
    EXPECT_NE(buffered.find(",nan,,pair,1,-12.500000/-9000000000"), std::string::npos);
    EXPECT_NE(buffered.find("123456789012,pair,0,/"), std::string::npos);
}
