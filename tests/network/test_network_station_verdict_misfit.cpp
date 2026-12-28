/**
 * @file test_network_station_verdict_misfit.cpp
 * @brief Rule F of the station verdict names a station only when its phase residuals are larger than their own stated noise
 *        allows (network/qc/StationVerdict.hpp; stationMisfitStands, network/qc/Raim.hpp).
 *
 * 2026 day 154, 03:00:00: every second station came back from an hour's stop.  The spread of the stations' effects went to
 * nothing, and four stations that had gone on stood at prominences of 40 to 58 with misfits of 2 to 12; three of them went
 * out for about an hour.  Two simulated stations at fault have misfits of 425 and 439 at the epoch they are named.
 */
#include <gtest/gtest.h>

#include "../support/NetworkTestRun.hpp"
#include "../support/ReferenceWithoutStationKeys.hpp"
#include "../support/TestTempDir.hpp"

#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "math/TimeUtils.hpp"
#include "network/assembly/Contributions.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/qc/StationVerdict.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"

#include <nlohmann/json.hpp>

#include <Eigen/Dense>

#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

constexpr int    kWeek = 2421;
constexpr double kTow  = 270000.0;
constexpr int    kStations = 5;
constexpr int    kNamed    = 3;   // the station over the bar

/// The simulator's reference file with the station verdict on, the misfit test as @p test and nothing else of the stations'
/// settings.
bool load(GnssConfig& cfg, bool test) {
    std::ifstream in(fs::path(GNSS_PROJECT_ROOT) / "config" / "golden" / "golden_sim_refound.json");
    nlohmann::json j = nlohmann::json::parse(in, nullptr, true, /*ignore_comments=*/true);
    gnss_test::withoutStationKeys(j);
    j["network"]["station_verdict"]     = true;
    j["network"]["station_misfit_test"] = test;
    const fs::path p = gnss_test::tempDir() / "gnss_station_verdict_misfit.json";
    { std::ofstream out(p); out << j.dump(2); }
    LogManager log;
    bool ok = false;
    try { ok = cfg.loadFromJson(p, log); } catch (const std::exception&) { ok = false; }
    std::error_code ec;
    fs::remove(p, ec);
    return ok;
}

/// Five stations at one epoch; the named one's four phases of one unknown stand @p off metres either side of it.
struct Bench {
    GnssConfig                      cfg;
    std::unique_ptr<NetworkTestRun> fx;
    double                          now_s{0.0};

    explicit Bench(double off, bool test = true) {
        EXPECT_TRUE(load(cfg, test));
        fx = std::make_unique<NetworkTestRun>(cfg);
        for (int i = 0; i < kStations; ++i) {
            fx->setup().stations.emplace_back();
            fx->setup().stations.back().name = "STA" + std::to_string(i);
        }
        NetworkEstimator& est = fx->renewEstimator();
        est.beginEpoch();
        NetworkEpoch& e = fx->newEpoch(GnssTime{kWeek, kTow});
        now_s   = TimeUtils::continuousGpsSeconds(e.se.time);
        e.clock = EpochClock{30.0, now_s, true};
        e.assembly.asm_res.resize(kStations);
        e.assembly.est_index_of.assign(kStations, -1);
        StationAssembly& R = e.assembly.asm_res[kNamed];
        R.A_s = Eigen::MatrixXd::Zero(4, est.numShared());
        R.A_r = Eigen::MatrixXd::Ones(4, 1);
        R.w   = Eigen::VectorXd::Constant(4, 1e5);   // 3.2 mm
        R.y.resize(4);
        R.y << off, -off, off, -off;
        for (const char* sat : {"G01", "G02", "G03", "G04"})
            R.row_tags.push_back(makeRowTag(ContributionKind::DataPhase, sat, "L1C"));
        e.assembly.est_index_of[kNamed] = static_cast<int>(est.addStation(R.A_s, R.A_r, R.w, R.y));
        e.solve.x_s = est.solve(e.solve.plan.shared_datum);
        for (int i = 0; i < kStations; ++i)
            e.solve.handoff.station_prominence.emplace_back(i, i == kNamed ? 57.7 : 1.0);
        net::StationVerdictRecord& r = record();
        r.calibrated    = true;
        r.first_swept_s = now_s - 3600.0;   // past the guard of a station's first sweeps
    }
    net::StationVerdictRecord& record() {
        return net::put(fx->ctx().entities.stations, StationId{kNamed}, &net::StationState::verdict);
    }
    /// The verdict at the epoch. @return The station's state after it.
    net::StationVerdictState verdict() {
        networkStationVerdict(fx->run(), fx->ep());
        return record().state;
    }
    const StationVerdictCounters& count() { return fx->ctx().counters; }
};

}  // namespace

// The one case the test changes: 1 mm either side, a third of the stated noise, at a prominence of 58.
TEST(StationVerdictMisfit, AStationWhosePhasesFitIsNotNamed) {
    Bench b(0.001);
    EXPECT_TRUE(b.verdict() == net::StationVerdictState::In);
    EXPECT_EQ(b.count().sv_fit, 1);
    EXPECT_EQ(b.count().sv_namings, 0);
    EXPECT_EQ(b.count().sv_guarded, 0);
}

// Without the key the ratio alone names it, and nobody is asked.
TEST(StationVerdictMisfit, WithoutTheKeyTheRatioAloneNames) {
    Bench b(0.001, /*test=*/false);
    EXPECT_TRUE(b.verdict() == net::StationVerdictState::Suspect);
    EXPECT_EQ(b.count().sv_fit, 0);
    EXPECT_EQ(b.count().sv_namings, 1);
}

TEST(StationVerdictMisfit, AStationWhosePhasesMisfitIsNamedAsBefore) {
    Bench b(0.02);
    EXPECT_TRUE(b.verdict() == net::StationVerdictState::Suspect);
    EXPECT_EQ(b.count().sv_fit, 0);
    EXPECT_EQ(b.count().sv_namings, 1);
    EXPECT_EQ(b.record().last_prominence, 57.7);
}

// In a station's first sweeps the rule reads nobody, and asks nobody: the guard counts it as before.
TEST(StationVerdictMisfit, NobodyIsAskedWhomTheRuleDoesNotRead) {
    Bench b(0.001);
    b.record().first_swept_s = b.now_s - 60.0;
    EXPECT_TRUE(b.verdict() == net::StationVerdictState::In);
    EXPECT_EQ(b.count().sv_fit, 0);
    EXPECT_EQ(b.count().sv_guarded, 1);
}

// The rule reads a station past its guard whose screen is calibrated (by this epoch's sweep at the latest), and none out.
TEST(StationVerdictMisfit, WhomTheRuleReads) {
    net::StationVerdictRecord r;
    StationVerdictInput       in;
    in.now_s = 10000.0;
    EXPECT_FALSE(stationVerdictReads(r, in)) << "never swept";
    r.first_swept_s = in.now_s - StationVerdictRule::kStationGuardS;
    EXPECT_FALSE(stationVerdictReads(r, in)) << "not calibrated";
    in.swept = in.calibrated = true;
    EXPECT_TRUE(stationVerdictReads(r, in)) << "calibrated by this sweep";
    r.first_swept_s += 1.0;
    EXPECT_FALSE(stationVerdictReads(r, in)) << "in its first sweeps";
    r.first_swept_s = 0.0;
    r.state = net::StationVerdictState::Out;
    EXPECT_FALSE(stationVerdictReads(r, in)) << "out";
}
