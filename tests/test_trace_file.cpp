/**
 * @file test_trace_file.cpp
 * @brief The one opening of a trace file (logging/TraceFile.hpp): the header is written, an old file is emptied, and a
 *        file that cannot be opened gives one warning with its path.
 *
 * Suite name @c TraceFileOpening is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "logging/TraceFile.hpp"

#include "support/TestTempDir.hpp"

#include <spdlog/sinks/ostream_sink.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <sstream>
#include <string>

namespace fs = std::filesystem;
using GnssProcessor::openTraceFile;

namespace {

/// A logger of its own whose lines (level and text) are kept.
struct KeptLog {
    std::ostringstream text;
    spdlog::logger log{ "trace_file_test", std::make_shared<spdlog::sinks::ostream_sink_mt>(text) };
    KeptLog() { log.set_pattern("%l: %v"); }
};

std::string contents(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return { std::istreambuf_iterator<char>(f), {} };
}

}  // namespace

TEST(TraceFileOpening, TheHeaderIsWrittenAndAnOldFileEmptied) {
    const fs::path p = gnss_test::tempDir() / "trace_file_opening.csv";
    { std::ofstream old(p, std::ios::binary); old << "a longer text of an earlier run\n"; }
    KeptLog k;
    std::ofstream out;
    EXPECT_TRUE(openTraceFile(out, p, k.log, "Test: failed to open the trace", "week,tow\n"));
    ASSERT_TRUE(static_cast<bool>(out));
    out << "1,2\n";
    out.close();
    std::string got = contents(p);
    got.erase(std::remove(got.begin(), got.end(), '\r'), got.end());
    EXPECT_EQ(got, "week,tow\n1,2\n");
    EXPECT_EQ(k.text.str(), "");
}

TEST(TraceFileOpening, AnEmptyHeaderLeavesAnEmptyFile) {
    const fs::path p = gnss_test::tempDir() / "trace_file_empty.csv";
    KeptLog k;
    std::ofstream out;
    EXPECT_TRUE(openTraceFile(out, p, k.log, "Test: failed to open the trace", ""));
    out.close();
    EXPECT_EQ(contents(p), "");
}

TEST(TraceFileOpening, AFileThatCannotBeOpenedGivesOneWarningWithItsPath) {
    const fs::path p = gnss_test::tempDir() / "no_such_folder" / "trace.csv";
    KeptLog k;
    std::ofstream out;
    EXPECT_FALSE(openTraceFile(out, p, k.log, "Test: failed to open the trace", "week,tow\n"));
    EXPECT_FALSE(static_cast<bool>(out));     // what every writer of a row asks
    std::string line = k.text.str();
    while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) line.pop_back();
    EXPECT_EQ(line, "warning: Test: failed to open the trace " + p.string());
}
