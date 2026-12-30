/**
 * @file test_receiver_trace_files.cpp
 * @brief One receiver of a process writes trace files (GnssConfig::writesTraceFiles, RealTimeEngine::openTrace_).
 *
 * The files have fixed names in logs/.  Beside the network's built-in user runs the receiver of every station that the
 * network put out; were it to open the same names, it would empty the built-in user's files and write into them.
 *
 * Cases:
 *  - the declaration: a loaded file and its built-in user write, the receiver of a station does not;
 *  - two receivers in one process, their epochs in turn, the station's from the tenth epoch on: the built-in user's
 *    gross-row table holds its header once, every row of its epochs whole, and none of the station's satellites;
 *  - a station's receiver with every trace of its file armed opens no file, and leaves the built-in user's as they are;
 *  - the engine opens its trace files in one place, so that a new table is under the same rule.
 *
 * Suite @c ReceiverTraceFiles is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "filter/StateManager.hpp"
#include "logging/LogManager.hpp"
#include "measurement/MeasurementModel.hpp"
#include "model/PppModel.hpp"
#include "products/ProductParser.hpp"
#include "realtime/RealTimeEngine.hpp"
#include "rinex/RinexParser.hpp"
#include "support/ModelStack.hpp"        // syntheticObservation
#include "support/TestTempDir.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace GnssProcessor {

/// The engine's steps that open or write trace files.
struct ReceiverTraceFilesTestAccess {
    static void initialize(RealTimeEngine& e, const SsrCorrectionStore& store) {
        e.product_parser_ = std::make_unique<ProductParser>(e.config_, e.log_manager_);
        e.rinex_parser_ = std::make_unique<RinexParser>(e.config_, e.log_manager_, *e.product_parser_);
        e.state_manager_ = std::make_unique<StateManager>(5, e.log_manager_, e.config_);
        e.ppp_model_ = std::make_unique<PppModel>(e.config_, *e.product_parser_, e.log_manager_, *e.rinex_parser_);
        e.meas_model_ = std::make_unique<MeasurementModel>(*e.state_manager_, *e.ppp_model_, e.config_,
                                                           e.log_manager_);
        e.ssr_store_override_ = &store;
    }
    static void grossRows(RealTimeEngine& e, const std::vector<PppObservation>& obs) {
        const std::vector<RinexObservation> raw;
        RealTimeEngine::RtEpochContext ctx{ raw };
        ctx.modeled_obs = obs;
        ctx.current_time = obs.front().time;
        e.testGrossRows_(ctx);
    }
    static void carry(RealTimeEngine& e) { e.initCarry_(); }
    static void traces(RealTimeEngine& e) { e.initTraceLoggers(); }
    static bool open(RealTimeEngine& e, const std::string& name) {
        std::ofstream out;
        const bool is_open = e.openTrace_(out, name, "cannot open", "a,b\n");
        EXPECT_EQ(static_cast<bool>(out), is_open);   // what the writers test
        return is_open;
    }
};

namespace {

/// Runs the test in a folder of its own: the engine writes under ./logs.
class ReceiverTraceFiles : public ::testing::Test {
protected:
    const fs::path     before{ fs::current_path() };
    LogManager         log;
    GnssConfig         file;
    SsrCorrectionStore store;

    void SetUp() override {
        const fs::path json = gnss_test::tempDir() / "config.json";
        std::ofstream(json) << R"({
            "processing": {"mode": "ppp-rtk-network", "active_systems": ["GPS"], "uncombined_enabled": true},
            "logging": {"enable_state_trace": true, "enable_residual_trace": true},
            "network": {
                "clock_datum_station": "AAAA",
                "trace_ssr_consumer": true,
                "closed_loop": {"gross_row_test": "measure", "cadence": "network_epochs", "carry": {"trace_spans": true}},
                "stations": [
                    {"name": "AAAA", "position_ecef": [-2493304.99, -4655214.79, 3565497.67]},
                    {"name": "BBBB", "position_ecef": [-2281621.75, -1453585.08, 5756964.89]}
                ]
            }
        })";
        ASSERT_TRUE(file.loadFromJson(json, log));
        const fs::path run = gnss_test::tempDir() / "run";
        fs::create_directories(run);
        fs::current_path(run);
    }
    void TearDown() override { fs::current_path(before); }

    /// The names of the files in ./logs.
    static std::set<std::string> written() {
        std::set<std::string> out;
        if (fs::exists("logs"))
            for (const auto& f : fs::directory_iterator("logs")) out.insert(f.path().filename().string());
        return out;
    }
    static std::vector<PppObservation> epochOf(const std::vector<std::string>& sats, int epoch) {
        std::vector<PppObservation> out;
        for (const std::string& sat : sats)
            out.push_back(gnss_test::syntheticObservation(sat, System::GPS, { "C1C", "C2W", "L1C", "L2W" }, epoch));
        return out;
    }
};

}  // namespace

TEST_F(ReceiverTraceFiles, AStationsReceiverIsDeclaredToWriteNone) {
    EXPECT_TRUE(file.writesTraceFiles());
    EXPECT_TRUE(file.deriveClosedLoopConsumerConfig().writesTraceFiles());
    for (const bool still : { true, false }) EXPECT_FALSE(file.deriveStationUserConfig("", still).writesTraceFiles());
}

TEST_F(ReceiverTraceFiles, TwoReceiversInOneProcessLeaveTheTableWhole) {
    GnssConfig built_in = file.deriveClosedLoopConsumerConfig(), station = file.deriveStationUserConfig("");
    ASSERT_EQ(station.getGrossRowTest(), "measure");   // the test itself runs in both
    const std::vector<std::string> user_sats{ "G01", "G05", "G07", "G12", "G15", "G24" }, station_sats{ "G02", "G09", "G17", "G26", "G30" };
    constexpr int kEpochs = 60;   // about 60 kB: the table reaches the disk while both receivers run
    {
        RealTimeEngine user(built_in, log);
        std::unique_ptr<RealTimeEngine> other;
        ReceiverTraceFilesTestAccess::initialize(user, store);
        for (int k = 1; k <= kEpochs; ++k) {
            ReceiverTraceFilesTestAccess::grossRows(user, epochOf(user_sats, k));
            if (k == 10) {
                other = std::make_unique<RealTimeEngine>(station, log);
                ReceiverTraceFilesTestAccess::initialize(*other, store);
            }
            if (other) ReceiverTraceFilesTestAccess::grossRows(*other, epochOf(station_sats, k));
        }
    }
    std::ifstream in("logs/gross_row_test.csv", std::ios::binary);
    ASSERT_TRUE(in);
    std::stringstream all;
    all << in.rdbuf();
    EXPECT_EQ(all.str().find('\0'), std::string::npos);
    std::string line;
    ASSERT_TRUE(std::getline(all, line));
    const auto columns = std::count(line.begin(), line.end(), ',');
    EXPECT_EQ(line.rfind("week,tow,sat,", 0), 0u);
    std::map<std::string, std::vector<std::string>> rows;   // epoch -> its satellites in the order written
    while (std::getline(all, line)) {
        ASSERT_EQ(std::count(line.begin(), line.end(), ','), columns) << line;
        std::stringstream fields(line);
        std::string week, tow, sat;
        std::getline(fields, week, ',');
        std::getline(fields, tow, ',');
        std::getline(fields, sat, ',');
        rows[tow].push_back(sat);
    }
    EXPECT_EQ(rows.size(), static_cast<std::size_t>(kEpochs));
    for (const auto& [tow, sats] : rows) EXPECT_EQ(sats, user_sats) << tow;
    EXPECT_EQ(written(), (std::set<std::string>{ "gross_row_test.csv" }));
}

TEST_F(ReceiverTraceFiles, AStationsReceiverOpensNoFileWhateverIsArmed) {
    GnssConfig built_in = file.deriveClosedLoopConsumerConfig(), station = file.deriveStationUserConfig("");
    ASSERT_TRUE(station.getLoggingConfig().enable_state_trace);
    ASSERT_TRUE(station.getNetworkConfig().trace_ssr_consumer);
    RealTimeEngine other(station, log);
    ReceiverTraceFilesTestAccess::carry(other);
    ReceiverTraceFilesTestAccess::traces(other);
    EXPECT_FALSE(ReceiverTraceFilesTestAccess::open(other, "a_new_table.csv"));
    EXPECT_FALSE(fs::exists("logs"));

    RealTimeEngine user(built_in, log);
    ReceiverTraceFilesTestAccess::carry(user);
    EXPECT_TRUE(ReceiverTraceFilesTestAccess::open(user, "a_new_table.csv"));
    const std::set<std::string> of_the_user{ "a_new_table.csv", "closed_loop_carry.csv", "closed_loop_carry_spans.csv" };
    EXPECT_EQ(written(), of_the_user);
    std::ofstream("logs/a_new_table.csv", std::ios::app) << "1,2\n";
    const auto size = fs::file_size("logs/a_new_table.csv");
    EXPECT_FALSE(ReceiverTraceFilesTestAccess::open(other, "a_new_table.csv"));
    EXPECT_EQ(fs::file_size("logs/a_new_table.csv"), size);   // the user's row is still there
}

TEST(ReceiverTraceFilesSource, TheEngineOpensItsTraceFilesInOnePlace) {
    const fs::path folder = fs::path(GNSS_PROJECT_ROOT) / "src" / "core" / "realtime";
    if (!fs::exists(folder)) GTEST_SKIP() << "no " << folder.string();
    std::map<std::string, int> opens, detectors;
    for (const auto& f : fs::directory_iterator(folder)) {
        if (f.path().extension() != ".cpp") continue;
        std::ifstream in(f.path());
        for (std::string line; std::getline(in, line);) {
            if (line.find("openTraceFile(") != std::string::npos) ++opens[f.path().filename().string()];
            if (line.find("enableTracing(") != std::string::npos) ++detectors[f.path().filename().string()];
        }
    }
    EXPECT_EQ(opens, (std::map<std::string, int>{ { "RealTimeEngineInit.cpp", 1 } })) << "open a table with RealTimeEngine::openTrace_";
    EXPECT_EQ(detectors, (std::map<std::string, int>{ { "RealTimeEngineInit.cpp", 2 } })) << "arm a detector's trace in initTraceLoggers";
}

}  // namespace GnssProcessor
