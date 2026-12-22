/**
 * @file test_user_run_end_report.cpp
 * @brief The run-end report the users of the network's products share (RealTimeEngine::logUserRunEndReport).
 *
 * The level check, the step translation, the declared-step carry and the broadcast-baseline jumps each write one line
 * at the run end when their own key is on, with the tag of the caller, after the lines the report had before; with the
 * keys off none of the four appears.  The engine of these cases processed no epoch, so every count is zero.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "realtime/RealTimeEngine.hpp"
#include "support/TestTempDir.hpp"

#include <spdlog/sinks/ostream_sink.h>
#include <spdlog/spdlog.h>

#include <array>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>

using namespace GnssProcessor;
namespace fs = std::filesystem;

namespace {

/// One line of the report: the key that turns it on and how the line starts with the tag "unit".
struct ReportLine {
    const char* key;
    const char* start;
};

/// The four lines in the order the report writes them.
constexpr std::array<ReportLine, 4> kLines{ {
    { "amb_level_check", "Consumer ambiguity LEVEL check (ALC, unit," },
    { "ssr_phase_bias_step_translate", "SSR phase-bias STEP translation (unit):" },
    { "ssr_phase_bias_disc_carry", "SSR phase-bias declared-step carry (unit):" },
    { "ephemeris_jump_reseed", "[RT] broadcast-baseline jumps (unit):" },
} };

/// What the rt_engine log holds after the report of an engine whose processing section is @p processing.
std::string report(const std::string& processing, const std::string& name) {
    std::ostringstream text;   // declared first: it outlives the log manager that writes to it
    LogManager log;
    const fs::path dir = gnss_test::tempDir() / ("user_run_end_" + name);
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir, ec);
    spdlog::drop("rt_engine");
    log.initialize(dir, LogLevel::Info);
    log.getLogger("rt_engine")->sinks().push_back(std::make_shared<spdlog::sinks::ostream_sink_mt>(text));

    const fs::path path = dir / "cfg.json";
    {
        std::ofstream f(path);
        f << "{ \"processing\": { " << processing << " } }";
    }
    GnssConfig cfg;
    EXPECT_TRUE(cfg.loadFromJson(path, log));
    RealTimeEngine engine(cfg, log);
    engine.logUserRunEndReport("unit");
    log.getLogger("rt_engine")->flush();
    spdlog::drop("rt_engine");
    return text.str();
}

std::string on(const char* key) { return std::string("\"") + key + "\": true"; }

std::size_t count(const std::string& text, const std::string& part) {
    std::size_t n = 0;
    for (std::size_t at = text.find(part); at != std::string::npos; at = text.find(part, at + part.size())) ++n;
    return n;
}

TEST(UserRunEndReportTest, WithTheKeysOffNoneOfTheFourLinesAppears) {
    const std::string text = report("", "off");
    for (const ReportLine& line : kLines) EXPECT_EQ(count(text, line.start), 0u) << line.key << "\n" << text;
}

TEST(UserRunEndReportTest, EachKeyWritesItsOwnLineOnceWithTheTagOfTheCaller) {
    for (const ReportLine& armed : kLines) {
        const std::string text = report(on(armed.key), armed.key);
        for (const ReportLine& line : kLines)
            EXPECT_EQ(count(text, line.start), &line == &armed ? 1u : 0u)
                << "key " << armed.key << ", line of " << line.key << "\n" << text;
    }
}

TEST(UserRunEndReportTest, TheFourLinesFollowTheEarlierOnesInTheDeclaredOrder) {
    std::string processing = on("innovation_screen");
    for (const ReportLine& line : kLines) processing += ", " + on(line.key);
    const std::string text = report(processing, "all");
    std::size_t before = text.find("[RT] Consumer innovation screen (unit,");
    ASSERT_NE(before, std::string::npos) << text;
    for (const ReportLine& line : kLines) {
        ASSERT_EQ(count(text, line.start), 1u) << line.key << "\n" << text;
        const std::size_t at = text.find(line.start);
        EXPECT_GT(at, before) << line.key << "\n" << text;
        before = at;
    }
}

} // namespace
