/**
 * @file test_network_station_commands.cpp
 * @brief The operator's commands to the station verdict (network.station_verdict_commands,
 *        network/qc/StationCommands.hpp).
 *
 * Covered:
 *   - the key: refused without the way back;
 *   - a line: the two commands, a coordinate, a time; what is refused and why;
 *   - the file: only lines that end; numbers applied before skipped; a number that does not grow refused; a malformed
 *     line said once;
 *   - an out: the station out until the operator's return, no retry; refused a second time; not in the way back's
 *     history;
 *   - a return: a proof, never a return at once; with a coordinate the held one is moved first; refused for a station
 *     that is in and for an unknown station;
 *   - a command with a later time holds the commands after it;
 *   - a file that grows is read again, and an absent file is no command;
 *   - the station memory: the last number and the operator's coordinate cross a warm resume, and nothing is applied
 *     twice.
 *
 * Suite names StationCommandKey, StationCommandLines and StationCommandEpochs are owned solely by this file.
 */

#include <gtest/gtest.h>
#include <fmt/format.h>
#include <nlohmann/json.hpp>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "config/StationWayBackConfig.hpp"
#include "logging/LogManager.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/RunGroups.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/driver/SetupResult.hpp"
#include "network/qc/StationCommands.hpp"
#include "network/qc/StationReturn.hpp"
#include "network/qc/StationVerdict.hpp"
#include "network/qc/StationWayBack.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "network/state/StationMemory.hpp"

#include "../support/NetworkTestRun.hpp"
#include "../support/ReferenceWithoutStationKeys.hpp"
#include "../support/TestTempDir.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

using S = net::StationVerdictState;
using F = net::StationVerdictFinal;

constexpr double kWeekS = 604800.0;
constexpr double kNow = 2444.0 * kWeekS + 261060.0;
const Eigen::Vector3d kHeld(4000000.0, 1000000.0, 4850000.0);   // on the ground

/// Load the simulator's reference file with @p edit applied; a refusal returns false.
bool loadRefWith(const std::function<void(nlohmann::json&)>& edit, GnssConfig& cfg, const std::string& tag) {
    const fs::path src = fs::path(GNSS_PROJECT_ROOT) / "config" / "golden" / "golden_sim_refound.json";
    std::ifstream in(src);
    nlohmann::json j = nlohmann::json::parse(in, nullptr, true, /*ignore_comments=*/true);
    gnss_test::withoutStationKeys(j);   // the cases write the state of the station keys themselves
    edit(j);
    const fs::path p = gnss_test::tempDir() / ("gnss_scm_" + tag + ".json");
    { std::ofstream out(p); out << j.dump(2); }
    LogManager log;
    bool ok = false;
    try { ok = cfg.loadFromJson(p, log); } catch (const std::exception&) { ok = false; }
    std::error_code ec;
    fs::remove(p, ec);
    return ok;
}

/// A run of two stations with the way back and a command file.
struct CommandRun {
    fs::path file;
    GnssConfig cfg;
    bool ok{false};
    std::unique_ptr<NetworkTestRun> fx;

    explicit CommandRun(const std::string& tag, bool fresh_file = true) {
        file = gnss_test::tempDir() / ("gnss_scm_" + tag + ".txt");
        std::error_code ec;
        if (fresh_file) fs::remove(file, ec);
        ok = loadRefWith([&](nlohmann::json& j) {
            j["network"]["station_verdict"] = true;
            j["network"]["station_verdict_return"] = true;
            j["network"]["station_verdict_retry"] = true;
            j["network"]["station_verdict_commands"] = file.generic_string();
        }, cfg, tag);
        if (!ok) return;
        fx = std::make_unique<NetworkTestRun>(cfg);
        for (const char* name : {"AAAA", "BBBB"}) {
            fx->setup().stations.emplace_back();
            NetStation& s = fx->setup().stations.back();
            s.name = name;
            s.ecef = kHeld;
            s.pstate.position = kHeld;
        }
    }
    void write(const std::string& text) const {
        std::ofstream out(file, std::ios::binary);
        out << text;
    }
    void step(double t) {
        SyncedEpoch se;
        se.time.week = static_cast<int>(std::floor(t / kWeekS));
        se.time.tow = t - se.time.week * kWeekS;
        NetworkEpoch ep(se);
        networkStationCommands(fx->run(), ep);
        networkStationWayBackOpen(fx->run(), ep, {});
        networkStationWayBackClose(fx->run(), ep);
    }
    net::StationVerdictRecord rec(int si) const {
        const net::StationVerdictRecord* r =
            net::get(fx->ctx().entities.stations, StationId{si}, &net::StationState::verdict);
        return r != nullptr ? *r : net::StationVerdictRecord{};
    }
    const StationCommandState& state() const { return fx->ctx().carry.station_commands; }
    ~CommandRun() {
        std::error_code ec;
        fs::remove(file, ec);
    }
};

}  // namespace

TEST(StationCommandKey, NeedsTheWayBack) {
    GnssConfig cfg;
    EXPECT_FALSE(loadRefWith([](nlohmann::json& j) {
        j["network"]["station_verdict"] = true;
        j["network"]["station_verdict_return"] = true;
        j["network"]["station_verdict_commands"] = "commands.txt";
    }, cfg, "no_retry"));
}

TEST(StationCommandLines, ReadsTheTwoCommandsACoordinateAndATime) {
    const StationCommandLine a = parseStationCommand("1,out,GOPE\r");
    ASSERT_TRUE(a.command.has_value()) << a.why;
    EXPECT_EQ(a.command->number, 1);
    EXPECT_TRUE(a.command->out);
    EXPECT_EQ(a.command->station, "GOPE");
    EXPECT_FALSE(a.command->ecef.has_value());
    EXPECT_LT(a.command->at_s, 0.0);
    const StationCommandLine b = parseStationCommand(" 12, return, GOPE, 4000000.0, 1000000.5, 4850000.25, at=1478392260 ");
    ASSERT_TRUE(b.command.has_value()) << b.why;
    EXPECT_FALSE(b.command->out);
    ASSERT_TRUE(b.command->ecef.has_value());
    EXPECT_EQ(b.command->ecef->y(), 1000000.5);
    EXPECT_EQ(b.command->at_s, 1478392260.0);
    EXPECT_TRUE(parseStationCommand("").skipped);
    EXPECT_TRUE(parseStationCommand("  # a note").skipped);
    for (const char* bad : {"out,GOPE", "x,out,GOPE", "0,out,GOPE", "1.5,out,GOPE", "1,drop,GOPE", "1,out,", "1,out",
                            "1,return,GOPE,1,2", "1,return,GOPE,1,2,3", "1,return,GOPE,4000000,1000000,48x",
                            "1,out,GOPE,4000000,1000000,4850000", "1,out,GOPE,at=soon", "1,out,GOPE,at=-5"}) {
        const StationCommandLine l = parseStationCommand(bad);
        EXPECT_FALSE(l.command.has_value()) << bad;
        EXPECT_FALSE(l.skipped) << bad;
        EXPECT_FALSE(l.why.empty()) << bad;
    }
}

TEST(StationCommandLines, OnlyCompleteNewLinesInGrowingOrder) {
    StationCommandState s;
    s.last_number = 2;
    const std::string text = "# the night shift\n1,out,AAAA\n2,return,AAAA\n3,out,BBBB\n3,return,BBBB\nnonsense\n5,return,BBBB\n6,out,AA";
    const std::vector<std::string> refused = stationCommandsRead(text, s);
    ASSERT_EQ(s.pending.size(), 2u);
    EXPECT_EQ(s.pending[0].number, 3);
    EXPECT_EQ(s.pending[1].number, 5) << "6 has no newline yet";
    EXPECT_EQ(refused.size(), 2u) << "the second 3 and the nonsense";
    EXPECT_TRUE(stationCommandsRead(text + "AA\n", s).empty()) << "a malformed line is said once";
    EXPECT_EQ(s.pending.size(), 3u);
}

TEST(StationCommandEpochs, AnOutHoldsUntilTheOperatorsReturnWhichIsAProof) {
    CommandRun r("out_return");
    ASSERT_TRUE(r.ok);
    r.step(kNow);
    EXPECT_EQ(r.state().n_reads, 0) << "an absent file is no command";
    r.write("1,out,BBBB\n");
    r.step(kNow + 30.0);
    EXPECT_EQ(r.rec(1).state, S::Out);
    EXPECT_EQ(r.rec(1).final_out, F::Operator);
    EXPECT_EQ(r.rec(1).out_s, kNow + 30.0);
    EXPECT_EQ(stationWayBackRecentOutEdges(r.rec(1).way, kNow + 30.0), 0) << "not the station's own out edge";
    EXPECT_EQ(r.fx->ctx().counters.wb_finals, 0) << "no wait is set";
    r.step(kNow + 10.0 * 86400.0);
    EXPECT_EQ(r.rec(1).final_out, F::Operator) << "no retry";
    EXPECT_EQ(r.state().n_reads, 1) << "an unchanged file is not read again";
    r.write("1,out,BBBB\n2,out,BBBB\n3,return,AAAA\n4,out,CCCC\n5,return,BBBB\n");
    r.step(kNow + 10.0 * 86400.0 + 30.0);
    EXPECT_EQ(r.state().n_refused, 3) << "out already, in already, not in the network";
    EXPECT_EQ(r.state().last_number, 5);
    EXPECT_EQ(r.rec(1).state, S::Out) << "a return is a proof: the station's data stay withheld";
    EXPECT_EQ(r.rec(1).final_out, F::None);
    EXPECT_FALSE(r.rec(1).planted);
    EXPECT_EQ(r.state().n_coordinate, 0);
    EXPECT_EQ(r.fx->setup().stations[1].ecef, kHeld);
}

TEST(StationCommandEpochs, AReturnWithACoordinateMovesTheHeldOneFirst) {
    CommandRun r("coordinate");
    ASSERT_TRUE(r.ok);
    net::StationVerdictRecord& rec = net::put(r.fx->ctx().entities.stations, StationId{1}, &net::StationState::verdict);
    rec.state = S::Out;
    rec.out_s = kNow - 86400.0;
    rec.final_out = F::Unstable;
    rec.way.final_s = kNow - 80000.0;
    rec.way.failed = 2;
    rec.way.next_retry_s = kNow + 100000.0;
    rec.first_proof.settled_s = kNow - 82000.0;   // a proof of the coordinate held before
    rec.first_proof.of_out_s = rec.out_s;
    r.write("1,return,BBBB,4000000.5,1000000.0,4850000.0\n");
    r.step(kNow);
    EXPECT_EQ(r.rec(1).state, S::Out);
    EXPECT_EQ(r.rec(1).final_out, F::None);
    EXPECT_EQ(r.rec(1).way.failed, 0) << "the count of failed retries starts again";
    EXPECT_LT(r.rec(1).way.next_retry_s, 0.0);
    EXPECT_TRUE(r.rec(1).way.operator_coord);
    EXPECT_TRUE(r.rec(1).way.operator_check);
    EXPECT_NEAR(r.fx->setup().stations[1].ecef.x() - kHeld.x(), 0.5, 1e-9);
    EXPECT_EQ(r.fx->setup().stations[1].pstate.position, r.fx->setup().stations[1].ecef);
    EXPECT_EQ(r.fx->setup().stations[0].ecef, kHeld);
    EXPECT_EQ(r.state().n_coordinate, 1);
    EXPECT_FALSE(r.rec(1).first_proof.standsFor(r.rec(1).out_s)) << "two new proofs have to agree on the new coordinate";
}

TEST(StationCommandEpochs, ACommandWithATimeWaitsAndHoldsThoseAfterIt) {
    CommandRun r("time");
    ASSERT_TRUE(r.ok);
    r.write(fmt::format("1,out,AAAA,at={:.0f}\n2,out,BBBB\n", kNow + 600.0));
    r.step(kNow);
    r.step(kNow + 570.0);
    EXPECT_EQ(r.rec(0).state, S::In);
    EXPECT_EQ(r.rec(1).state, S::In) << "in order: the second waits for the first";
    EXPECT_EQ(r.state().pending.size(), 2u);
    r.step(kNow + 600.0);
    EXPECT_EQ(r.rec(0).out_s, kNow + 600.0);
    EXPECT_EQ(r.rec(1).out_s, kNow + 600.0);
    EXPECT_EQ(r.state().n_out, 2);
}

TEST(StationCommandEpochs, AWarmResumeAppliesNoCommandTwiceAndKeepsTheCoordinate) {
    CommandRun w("resume");
    ASSERT_TRUE(w.ok);
    w.write("1,out,BBBB\n2,return,BBBB,4000000.5,1000000.0,4850000.0\n");
    w.step(kNow);
    ASSERT_EQ(w.state().last_number, 2);
    long long n = 0;
    const std::string text = networkStationMemoryWrite(w.fx->run(), n);
    CommandRun r("resume", false);   // the same file
    ASSERT_TRUE(r.ok);
    r.fx->ctx().carry.resume.station_memory = text;
    networkStationMemoryRestore(r.fx->run());
    EXPECT_EQ(r.fx->ctx().counters.station_memory_refused_malformed, 0);
    EXPECT_EQ(r.state().last_number, 2);
    EXPECT_NEAR(r.fx->setup().stations[1].ecef.x() - kHeld.x(), 0.5, 1e-9) << "the operator's coordinate, not the roster's";
    EXPECT_TRUE(r.rec(1).way.operator_check) << "the proof still tests it";
    r.step(kNow + 30.0);
    EXPECT_EQ(r.state().n_out + r.state().n_return + r.state().n_refused, 0);
    EXPECT_EQ(r.rec(1).final_out, F::None);
}
