/**
 * @file test_antenna_logger_once.cpp
 * @brief Antenna::getAntennaCorrection resolves the "antenna" logger once per call and writes every line of the call
 *        through it: the lines reach the LogManager's own "antenna" logger, with their text as written.
 *
 * Three calls: an out-of-range elevation (the early warning, exact text), a signal with no ATX frequency key (the
 * early warning) and a valid code observation (every line of the call, closing with the total or the "no
 * correction" trace).  A capture sink on the "antenna" logger of the LogManager the Antenna was built with records
 * each message's payload and logger name.
 *
 * Suite: AntennaLoggerOnce.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "model/Antenna.hpp"
#include "products/ProductParser.hpp"
#include "rinex/RinexParser.hpp"
#include "support/TestTempDir.hpp"

#include <spdlog/sinks/base_sink.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

using namespace GnssProcessor;

namespace {

/// Records the payload and the logger name of every message.
class CaptureSink : public spdlog::sinks::base_sink<std::mutex> {
public:
    struct Line {
        std::string logger;
        std::string text;
    };
    std::vector<Line> lines;

protected:
    void sink_it_(const spdlog::details::log_msg& msg) override {
        lines.push_back({std::string(msg.logger_name.begin(), msg.logger_name.end()),
                         std::string(msg.payload.begin(), msg.payload.end())});
    }
    void flush_() override {}
};

/// The Antenna under test with its LogManager, config and parsers, and the capture sink on "antenna".
struct Rig {
    LogManager lm;
    GnssConfig cfg;
    std::unique_ptr<ProductParser> pp;
    std::unique_ptr<RinexParser> rp;
    std::unique_ptr<Antenna> ant;
    std::shared_ptr<CaptureSink> sink = std::make_shared<CaptureSink>();

    Rig() {
        const auto dir = gnss_test::tempDir() / "gnss_antenna_logger_once";
        std::filesystem::create_directories(dir);
        // Only the names this test touches first are dropped (never drop_all()).
        for (const char* n : {"gnss_processor", "antenna", "antenna_model"}) spdlog::drop(n);
        lm.initialize(dir, LogLevel::Trace);
        const auto jpath = dir / "cfg.json";
        { std::ofstream j(jpath); j << "{ \"processing\": { \"mode\": \"ppp\" } }\n"; }
        EXPECT_TRUE(cfg.loadFromJson(jpath, lm));
        pp  = std::make_unique<ProductParser>(cfg, lm);
        rp  = std::make_unique<RinexParser>(cfg, lm, *pp);
        ant = std::make_unique<Antenna>(cfg, *pp, lm, *rp);
        auto antenna_logger = lm.getLogger("antenna");
        antenna_logger->set_level(spdlog::level::trace);
        sink->set_level(spdlog::level::trace);
        antenna_logger->sinks().push_back(sink);
    }
    ~Rig() {
        auto antenna_logger = lm.getLogger("antenna");
        auto& s = antenna_logger->sinks();
        s.erase(std::remove(s.begin(), s.end(), std::static_pointer_cast<spdlog::sinks::sink>(sink)), s.end());
    }

    double call(const std::string& signal, double elevation, double azimuth) {
        sink->lines.clear();
        const Eigen::Vector3d rx(-2493304.99, -4655214.79, 3565497.67);
        const Eigen::Vector3d sat = rx.normalized() * 26560000.0 + Eigen::Vector3d(1.0e6, -2.0e6, 0.5e6);
        const Eigen::Vector3d vel(1200.0, 2900.0, -1800.0);
        const Eigen::Vector3d sun(1.2e11, 0.8e11, 0.3e11);
        GnssTime t;
        t.week = 2312;
        t.tow  = 345600.0;
        return ant->getAntennaCorrection("G05", signal, System::GPS, rx, sat, vel, elevation, azimuth, "", t, sun,
                                         false);
    }
};

}  // namespace

TEST(AntennaLoggerOnce, AnOutOfRangeElevationWritesItsWarningToTheAntennaLogger) {
    Rig rig;
    EXPECT_EQ(rig.call("C1C", 95.0, 10.0), 0.0);
    ASSERT_EQ(rig.sink->lines.size(), 1u);
    EXPECT_EQ(rig.sink->lines[0].logger, "antenna");
    EXPECT_EQ(rig.sink->lines[0].text,
              "Out-of-range elevation (95.000) or azimuth (10.000) for satellite G05, freq_type=C1C");
}

TEST(AntennaLoggerOnce, ASignalWithoutAnAtxKeyWritesItsWarningToTheAntennaLogger) {
    Rig rig;
    EXPECT_EQ(rig.call("C6C", 60.0, 10.0), 0.0);
    ASSERT_EQ(rig.sink->lines.size(), 1u);
    EXPECT_EQ(rig.sink->lines[0].logger, "antenna");
    EXPECT_EQ(rig.sink->lines[0].text.rfind("No ATX frequency mapping for satellite G05, freq_type=C6C, system=", 0),
              0u) << rig.sink->lines[0].text;
}

TEST(AntennaLoggerOnce, EveryLineOfAValidCallGoesToTheAntennaLogger) {
    Rig rig;
    const double c = rig.call("C1C", 60.0, 10.0);
    EXPECT_TRUE(std::isfinite(c));
    ASSERT_FALSE(rig.sink->lines.empty());
    for (const auto& l : rig.sink->lines) EXPECT_EQ(l.logger, "antenna") << l.text;
    const std::string& last = rig.sink->lines.back().text;
    const bool closes = last.rfind("Antenna correction for G05 C1C: total=", 0) == 0 ||
                        last == "No antenna correction for G05 C1C at TOW 345600.000";
    EXPECT_TRUE(closes) << last;
}
