/**
 * @file test_network_station_verdict_pull.cpp
 * @brief The pull of the station verdict (network.station_verdict_pull, network/qc/StationVerdict.hpp): a station
 *        whose carried position offset stands far outside its prior goes out.
 *
 * Covered:
 *   - the key: off by default; on with the verdict, its return and the position prior; refused without the prior
 *     and without the return;
 *   - one window: read with a pull, counted at the bar, named at the second window in a row, started again under it;
 *   - the epochs: a station at 6 birth sigmas goes out at the epoch that closes its second window, by the verdict's
 *     out edge; one window over and one under names nobody; its first hour after its re-birth is not read; named after
 *     any return, a moving station out to the end (rule K named after an adoption is proved again); named after a
 *     return at its held coordinate it stays out to the end (named_again); named at the same close by rule K and
 *     the pull, it has one out edge, rule K's;
 *   - the station memory: with the pull alone the verdict line carries the last return's kind and the fingerprint
 *     a token;
 *   - the run-end report: the pull's line with the key on, none with it off.
 */

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>
#include <spdlog/sinks/ostream_sink.h>
#include <spdlog/spdlog.h>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/RunGroups.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/driver/SetupResult.hpp"
#include "network/carry/StationPositionPrior.hpp"
#include "network/qc/StationReturn.hpp"   // StationUserRule, stationPastMovedFloors, stationUserMoveOf
#include "network/qc/StationVerdict.hpp"
#include "network/runend/RunEnd.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "network/state/StationMemory.hpp"
#include "rinex/MultiRinexSync.hpp"

#include "../support/NetworkTestRun.hpp"
#include "../support/ReferenceWithoutStationKeys.hpp"
#include "../support/TestTempDir.hpp"

#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

using S = net::StationVerdictState;
using F = net::StationVerdictFinal;
using R = StationVerdictRule;

/// Load the simulator's reference file with @p edit applied; a refusal returns false.
bool loadRefWith(const std::function<void(nlohmann::json&)>& edit, GnssConfig& cfg, const std::string& tag) {
    const fs::path src = fs::path(GNSS_PROJECT_ROOT) / "config" / "golden" / "golden_sim_refound.json";
    std::ifstream in(src);
    nlohmann::json j = nlohmann::json::parse(in, nullptr, true, /*ignore_comments=*/true);
    gnss_test::withoutStationKeys(j);   // the cases write the state of the station keys themselves
    edit(j);
    const fs::path p = gnss_test::tempDir() / ("gnss_svp_" + tag + ".json");
    { std::ofstream out(p); out << j.dump(2); }
    LogManager log;
    bool ok = false;
    try { ok = cfg.loadFromJson(p, log); } catch (const std::exception&) { ok = false; }
    std::error_code ec;
    fs::remove(p, ec);
    return ok;
}

constexpr double kSigmaH = 0.01;   // birth sigmas of the test posture (m)
constexpr double kSigmaU = 0.02;

/// The position prior at 1 cm horizontally and 2 cm up.
void armPrior(nlohmann::json& j) {
    j["network"]["station_position_prior"] = true;
    j["network"]["station_position_sigma_h_m"] = kSigmaH;
    j["network"]["station_position_sigma_u_m"] = kSigmaU;
}

/// The pull's posture: the verdict, its return, the prior and the pull (rule K off).
void armP(nlohmann::json& j) {
    j["network"]["station_verdict"] = true;
    j["network"]["station_verdict_return"] = true;
    armPrior(j);
    j["network"]["station_verdict_pull"] = true;
}

/// Rule K and the pull together.
void armKP(nlohmann::json& j) {
    armP(j);
    j["network"]["station_verdict_fraction"] = true;
}

constexpr double kWeek = 2444.0;
constexpr double kTow0 = 261060.0;
constexpr int kEpochsPerWindow = 20;   // 30 s epochs in a window of 600 s

/// A run of five stations with the pull armed, stepped one 30 s epoch at a time; each station's carried east offset is
/// set before each epoch (no carry for a negative value).
struct PRun {
    GnssConfig cfg;
    std::unique_ptr<NetworkTestRun> fx;
    int epoch = 0;

    PRun(const std::string& tag, const std::function<void(nlohmann::json&)>& arm) {
        if (!loadRefWith(arm, cfg, tag)) throw std::runtime_error("the pull's posture did not load");
        fx = std::make_unique<NetworkTestRun>(cfg);
        for (const char* name : {"AAAA", "BBBB", "CCCC", "DDDD", "EEEE"}) {
            fx->setup().stations.emplace_back();
            fx->setup().stations.back().name = name;
        }
    }

    /// One epoch with station s's carried east offset east_of(s) (north and up at 0, every axis harvested at this
    /// epoch); with @p fraction_of, each station also has 10 ring-fix rows, of them fraction_of(s) refused for
    /// fraction and the others held.
    void step(const std::function<double(int)>& east_of, const std::function<int(int)>& fraction_of = nullptr) {
        for (int s = 0; s < 5; ++s) {
            net::StationPositionCarry& pc = net::put(fx->ctx().entities.stations, StationId{s}, &net::StationState::pos);
            for (std::size_t a = 0; a < 3; ++a) {
                LocalCarry lc{};
                lc.value_abs = a == 0 ? east_of(s) : 0.0;
                lc.var = 1e-6;
                lc.last_seen_s = nowS();
                pc.enu[a] = lc;
            }
        }
        StationVerdictCounters& c = fx->ctx().counters;
        if (fraction_of)
            for (int s = 0; s < 5; ++s)
                for (int k = 0; k < 10; ++k) stationVerdictTallyLink(c, s, k < fraction_of(s), k >= fraction_of(s));
        SyncedEpoch se;
        se.time.week = static_cast<int>(kWeek);
        se.time.tow = kTow0 + 30.0 * epoch;
        NetworkEpoch ep(se);
        ep.clock.pl_now_s = nowS();
        networkStationVerdict(fx->run(), ep);
        ++epoch;
    }

    /// The verdict's return of station @p s at this epoch, its cold entry done and its position re-born.
    void returnAt(int s, bool held) {
        net::StationVerdictRecord& r = net::put(fx->ctx().entities.stations, StationId{s}, &net::StationState::verdict);
        stationVerdictReturned(r, nowS());
        r.return_pending = false;
        r.returned_held = held;
        if (!held) r.adoptions = 1;
        stationPositionRebirth(net::put(fx->ctx().entities.stations, StationId{s}, &net::StationState::pos),
                               {kSigmaH, kSigmaH, kSigmaU}, nowS());
    }

    const net::StationVerdictRecord& rec(int s) {
        return *net::get(fx->ctx().entities.stations, StationId{s}, &net::StationState::verdict);
    }
    double nowS() const { return kWeek * 604800.0 + kTow0 + 30.0 * epoch; }
};

/// DDDD (index 3) 6 cm east (6 birth sigmas), the others 2 mm.
double ddddOff(int s) { return s == 3 ? 0.06 : 0.002; }

}  // namespace

TEST(StationVerdictPullKey, OffByDefaultOnWithThePriorRefusedWithoutIt) {
    GnssConfig off;
    ASSERT_TRUE(loadRefWith([](nlohmann::json&) {}, off, "off"));
    EXPECT_FALSE(off.getNetworkConfig().station_verdict_pull);
    GnssConfig on;
    ASSERT_TRUE(loadRefWith(armP, on, "on"));
    EXPECT_TRUE(on.getNetworkConfig().station_verdict_pull);
    GnssConfig no_prior;
    EXPECT_FALSE(loadRefWith([](nlohmann::json& j) {
        armP(j);
        j["network"]["station_position_prior"] = false;
    }, no_prior, "no_prior"));
    GnssConfig no_return;
    EXPECT_FALSE(loadRefWith([](nlohmann::json& j) {
        armP(j);
        j["network"]["station_verdict_return"] = false;
    }, no_return, "no_return"));
}

TEST(StationVerdictPullWindow, CountedAtTheBarNamedAtTheSecondStartedAgainUnderIt) {
    const std::array<double, 3> moved = {0.05, 0.0, 0.0};
    StationPullReading r = stationVerdictPullClose(0, 5.0, moved);
    EXPECT_TRUE(r.read);
    EXPECT_EQ(r.over, 1);
    EXPECT_FALSE(r.named);
    r = stationVerdictPullClose(1, 5.0, moved);
    EXPECT_EQ(r.over, 2);
    EXPECT_TRUE(r.named);
    r = stationVerdictPullClose(1, 4.99, moved);
    EXPECT_TRUE(r.read);
    EXPECT_EQ(r.over, 0);
    EXPECT_FALSE(r.named);
    r = stationVerdictPullClose(1, -1.0, moved);
    EXPECT_FALSE(r.read);
    EXPECT_EQ(r.over, 0);
}

TEST(StationVerdictPullWindow, ItCountsOnlyBeyondTheReturnsFloorsOfMoved) {
    using U = StationUserRule;
    // 11 mm east at a 1 mm prior: 11 sigmas, within the floors: read, not counted (SGOC00LKA on 2026 day 146).
    StationPullReading r = stationVerdictPullClose(1, 11.0, {0.011, 0.0, 0.0});
    EXPECT_TRUE(r.read);
    EXPECT_TRUE(r.under_floor);
    EXPECT_EQ(r.over, 0);
    EXPECT_FALSE(r.named);
    // 2.1 cm: counted; the second window names.
    r = stationVerdictPullClose(1, 21.0, {0.015, 0.015, 0.0});
    EXPECT_FALSE(r.under_floor);
    EXPECT_EQ(r.over, 2);
    EXPECT_TRUE(r.named);
    // The floors are the return's, read from the one place: exactly at a floor is within it, just over is beyond.
    EXPECT_EQ(stationVerdictPullClose(0, 100.0, {U::kFloorHM, 0.0, 0.0}).over, 0);
    EXPECT_EQ(stationVerdictPullClose(0, 100.0, {U::kFloorHM + 1e-6, 0.0, 0.0}).over, 1);
    EXPECT_EQ(stationVerdictPullClose(0, 100.0, {0.0, 0.0, -U::kFloorUM}).over, 0);
    EXPECT_EQ(stationVerdictPullClose(0, 100.0, {0.0, 0.0, -(U::kFloorUM + 1e-6)}).over, 1);
    EXPECT_FALSE(stationPastMovedFloors(U::kFloorHM, U::kFloorUM).any());
    EXPECT_TRUE(stationPastMovedFloors(U::kFloorHM + 1e-6, 0.0).horizontal);
    EXPECT_TRUE(stationPastMovedFloors(0.0, U::kFloorUM + 1e-6).vertical);
    // The return's own test reads the same floors (the horizontal part required to adopt; the pull reads either).
    const Eigen::Vector3d tight(0.001, 0.001, 0.002);
    EXPECT_FALSE(stationUserMoveOf(Eigen::Vector3d(U::kFloorHM, 0.0, 0.0), tight).adopt);
    EXPECT_TRUE(stationUserMoveOf(Eigen::Vector3d(U::kFloorHM + 1e-4, 0.0, 0.0), tight).adopt);
    EXPECT_FALSE(stationUserMoveOf(Eigen::Vector3d(0.0, 0.0, -(U::kFloorUM + 1e-4)), tight).adopt);
    EXPECT_TRUE(stationUserMoveOf(Eigen::Vector3d(0.0, 0.0, -(U::kFloorUM + 1e-4)), tight).up_only);
    EXPECT_EQ(stationVerdictPullClose(0, 100.0, {0.0, 0.0, -(U::kFloorUM + 1e-4)}).over, 1);
}

TEST(StationVerdictPullEpochs, AStationAtSixSigmasGoesOutAtTheCloseOfItsSecondWindow) {
    PRun p("epochs", armP);
    for (int e = 0; e < 2 * kEpochsPerWindow; ++e) {
        p.step(ddddOff);
        ASSERT_EQ(p.rec(3).state, S::In) << "epoch " << e;
    }
    p.step(ddddOff);   // the first epoch of window 2 closes window 1, DDDD's second at 6
    const StationVerdictCounters& c = p.fx->ctx().counters;
    EXPECT_EQ(p.rec(3).state, S::Out);
    EXPECT_EQ(p.rec(3).out_s, kWeek * 604800.0 + kTow0 + 30.0 * 2 * kEpochsPerWindow);
    EXPECT_EQ(p.rec(3).out_edges, 1);
    EXPECT_EQ(p.rec(3).final_out, F::None);
    EXPECT_EQ(c.sv_p_out, 1);
    EXPECT_EQ(c.sv_k_out, 0);
    EXPECT_EQ(c.sv_windows, 2);
    EXPECT_EQ(c.sv_p_read, 10);
    EXPECT_NEAR(p.rec(3).p_max_signal, 6.0, 1e-12);
    for (const int s : {0, 1, 2, 4}) EXPECT_EQ(p.rec(s).state, S::In) << s;
    ASSERT_FALSE(c.sv_report.empty());
    EXPECT_NE(c.sv_report.back().find("OUT DDDD"), std::string::npos) << c.sv_report.back();
    EXPECT_NE(c.sv_report.back().find("the pull: carried position offset over its birth sigma 6.00"), std::string::npos)
        << c.sv_report.back();
}

TEST(StationVerdictPullEpochs, AtAOneMillimetrePriorElevenMillimetresNamesNobodyTwoCentimetresDo) {
    PRun p("floor", [](nlohmann::json& j) {
        armP(j);
        j["network"]["station_position_sigma_h_m"] = 0.001;
        j["network"]["station_position_sigma_u_m"] = 0.002;
    });
    // DDDD at 11 mm east (11 birth sigmas) for six windows: every window read is within the floors.
    for (int e = 0; e < 6 * kEpochsPerWindow + 1; ++e)
        p.step([](int s) { return s == 3 ? 0.011 : 0.0005; });
    const StationVerdictCounters& c = p.fx->ctx().counters;
    EXPECT_EQ(p.rec(3).state, S::In);
    EXPECT_EQ(c.sv_p_out, 0);
    EXPECT_EQ(c.sv_p_under_floor, 6);
    EXPECT_NEAR(p.rec(3).p_max_signal, 11.0, 1e-9);
    // At 2.1 cm it is named at the close of its second window beyond the floor.
    for (int e = 0; e < 2 * kEpochsPerWindow - 1; ++e) {
        p.step([](int s) { return s == 3 ? 0.021 : 0.0005; });
        ASSERT_EQ(p.rec(3).state, S::In) << "epoch " << e;
    }
    p.step([](int s) { return s == 3 ? 0.021 : 0.0005; });   // closes window 7, its second beyond the floor
    EXPECT_EQ(p.rec(3).state, S::Out);
    EXPECT_EQ(c.sv_p_out, 1);
    EXPECT_NE(c.sv_report.back().find("beyond the floors of moved (0.02 m horizontal or 0.04 m up)"),
              std::string::npos) << c.sv_report.back();
}

TEST(StationVerdictPullEpochs, OneWindowOverAndOneUnderNamesNobody) {
    PRun p("under", armP);
    for (int win = 0; win < 6; ++win)
        for (int e = 0; e < kEpochsPerWindow; ++e)
            p.step([win](int s) { return s == 3 ? (win % 2 == 0 ? 0.06 : 0.04) : 0.002; });
    p.step(ddddOff);
    EXPECT_EQ(p.rec(3).state, S::In);
    EXPECT_EQ(p.fx->ctx().counters.sv_p_out, 0);
    EXPECT_EQ(p.rec(3).p_over, 0);   // window 5 at 4 sigmas closed under the bar
}

TEST(StationVerdictPullEpochs, ItsFirstHourAfterAReturnIsNotReadThenItsNamingIsFinal) {
    PRun p("rejoin", armP);
    for (int e = 0; e <= 2 * kEpochsPerWindow; ++e) p.step(ddddOff);
    ASSERT_EQ(p.rec(3).state, S::Out);
    // Out for two windows (no carry read), then the return with an adoption at the epoch that starts window 4.
    for (int e = 0; e < 2 * kEpochsPerWindow - 1; ++e) p.step(ddddOff);
    const int back = p.epoch;
    p.returnAt(3, /*held=*/false);
    // Its first hour after the re-birth (120 epochs) is not read; then two windows at 6 name it at the close of the
    // second.
    for (int e = 0; e < 120 + 2 * kEpochsPerWindow; ++e) {
        p.step(ddddOff);
        ASSERT_EQ(p.rec(3).state, S::In) << "epoch " << e << " after the return";
    }
    p.step(ddddOff);
    EXPECT_EQ(p.rec(3).state, S::Out);
    EXPECT_EQ(p.rec(3).out_s - (kWeek * 604800.0 + kTow0 + 30.0 * back), 30.0 * (120 + 2 * kEpochsPerWindow));
    EXPECT_EQ(p.rec(3).out_edges, 2);
    // Named by the pull after an adoption: a moving station, out to the end with no second proof.
    EXPECT_EQ(p.rec(3).final_out, F::Unstable);
    const StationVerdictCounters& c = p.fx->ctx().counters;
    EXPECT_EQ(c.sv_p_rejoin, 120);
    EXPECT_EQ(c.sv_p_moving, 1);
    EXPECT_EQ(c.sv_unstable, 1);
    EXPECT_EQ(c.sv_named_again, 0);
    EXPECT_NE(c.sv_report.back().find("UNSTABLE DDDD"), std::string::npos) << c.sv_report.back();
    EXPECT_NE(c.sv_report.back().find("(adopted): a moving station"), std::string::npos) << c.sv_report.back();
}

TEST(StationVerdictPullEpochs, RuleKNamingAfterAnAdoptionIsProvedAgain) {
    PRun p("k_after", armKP);
    // DDDD stands out in rule K (6 of 10 rows refused for fraction) and never in the pull (2 mm): out after its first
    // six windows of rows, adopted two windows later; rule K names it again after the return.
    const auto off = [](int) { return 0.002; };
    const auto frac = [](int s) { return s == 3 ? 6 : 0; };
    // A station's verdict record is made at its first epoch: step before reading it.
    do {
        p.step(off, frac);
    } while (p.rec(3).state != S::Out && p.epoch < 20 * kEpochsPerWindow);
    ASSERT_EQ(p.rec(3).state, S::Out);
    for (int e = 0; e < 2 * kEpochsPerWindow; ++e) p.step(off, frac);
    p.returnAt(3, /*held=*/false);
    while (p.rec(3).state != S::Out && p.epoch < 40 * kEpochsPerWindow) p.step(off, frac);
    const StationVerdictCounters& c = p.fx->ctx().counters;
    EXPECT_EQ(p.rec(3).state, S::Out);
    EXPECT_EQ(p.rec(3).out_edges, 2);
    EXPECT_EQ(p.rec(3).final_out, F::None);   // rule K after an adoption: proved again, as rule F
    EXPECT_EQ(c.sv_k_out, 2);
    EXPECT_EQ(c.sv_p_moving, 0);
    EXPECT_EQ(c.sv_unstable, 0);
}

TEST(StationVerdictPullEpochs, NamedAfterAReturnAtTheHeldCoordinateItIsMovingAndStaysOut) {
    PRun p("again", armP);
    for (int e = 0; e <= 2 * kEpochsPerWindow; ++e) p.step(ddddOff);
    ASSERT_EQ(p.rec(3).state, S::Out);
    for (int e = 0; e < 2 * kEpochsPerWindow - 1; ++e) p.step(ddddOff);
    p.returnAt(3, /*held=*/true);
    for (int e = 0; e < 120 + 2 * kEpochsPerWindow; ++e) {
        p.step(ddddOff);
        ASSERT_EQ(p.rec(3).state, S::In) << "epoch " << e << " after the return";
    }
    p.step(ddddOff);
    EXPECT_EQ(p.rec(3).state, S::Out);
    EXPECT_EQ(p.rec(3).final_out, F::Unstable);
    EXPECT_EQ(p.fx->ctx().counters.sv_named_again, 0);
    EXPECT_EQ(p.fx->ctx().counters.sv_p_moving, 1);
    EXPECT_NE(p.fx->ctx().counters.sv_report.back().find("UNSTABLE DDDD"), std::string::npos)
        << p.fx->ctx().counters.sv_report.back();
    EXPECT_NE(p.fx->ctx().counters.sv_report.back().find("(at its held coordinate): a moving station"),
              std::string::npos)
        << p.fx->ctx().counters.sv_report.back();
}

TEST(StationVerdictPullEpochs, NamedByRuleKAndThePullAtOneCloseItHasOneOutEdge) {
    PRun p("both", armKP);
    // Rule K reads a station after six windows of rows, in a network fit to be read (the others refused for no
    // fraction): DDDD stands out in both rules from the start, so both name
    // it at the close of window 6.  Under the pull alone it would be out at the close of window 1: keep its offset
    // under the bar until window 5.
    for (int win = 0; win < 7; ++win)
        for (int e = 0; e < kEpochsPerWindow; ++e)
            p.step([win](int s) { return s == 3 ? (win >= 5 ? 0.06 : 0.0) : 0.002; },
                   [](int s) { return s == 3 ? 6 : 0; });
    ASSERT_EQ(p.rec(3).state, S::In);
    p.step(ddddOff, [](int s) { return s == 3 ? 6 : 0; });
    const StationVerdictCounters& c = p.fx->ctx().counters;
    EXPECT_EQ(p.rec(3).state, S::Out);
    EXPECT_EQ(p.rec(3).out_edges, 1);
    EXPECT_EQ(c.sv_k_out, 1);
    EXPECT_EQ(c.sv_p_out, 0);
    EXPECT_EQ(c.sv_p_named_not_in, 1);
}

TEST(StationVerdictPullSnapshot, WithThePullAloneTheLastReturnsKindRoundTripsAndItsTokenIsChecked) {
    GnssConfig cfg;
    ASSERT_TRUE(loadRefWith(armP, cfg, "snap"));
    NetworkTestRun writer(cfg);
    for (const char* name : {"AAAA", "BBBB"}) {
        writer.setup().stations.emplace_back();
        writer.setup().stations.back().name = name;
    }
    net::StationVerdictRecord r;
    r.out_edges = 2;
    r.state = S::Out;
    r.final_out = F::NamedAgain;
    r.returned_held = true;
    r.returned_s = 604800.0 * kWeek + 270000.0;
    net::put(writer.ctx().entities.stations, StationId{1}, &net::StationState::verdict) = r;
    long long n = 0;
    const std::string text = networkStationMemoryWrite(writer.run(), n);

    NetworkTestRun leg(cfg);
    for (const char* name : {"AAAA", "BBBB"}) {
        leg.setup().stations.emplace_back();
        leg.setup().stations.back().name = name;
    }
    leg.ctx().carry.resume.station_memory = text;
    networkStationMemoryRestore(leg.run());
    EXPECT_EQ(leg.ctx().counters.station_memory_refused_malformed, 0);
    const net::StationVerdictRecord* back = net::get(leg.ctx().entities.stations, StationId{1}, &net::StationState::verdict);
    ASSERT_NE(back, nullptr);
    EXPECT_TRUE(back->returned_held);
    EXPECT_EQ(back->final_out, F::NamedAgain);

    GnssConfig no_p;
    ASSERT_TRUE(loadRefWith([](nlohmann::json& j) {
        j["network"]["station_verdict"] = true;
        j["network"]["station_verdict_return"] = true;
        armPrior(j);
    }, no_p, "snap_no_p"));
    EXPECT_NE(networkStationMemorySectionRefusal(text, no_p).find("station_verdict_pull=1"), std::string::npos)
        << networkStationMemorySectionRefusal(text, no_p);
    EXPECT_TRUE(networkStationMemorySectionRefusal(text, cfg).empty());
}

TEST(StationVerdictPullRunEnd, ItsLineWithTheKeyAndNoneWithout) {
    const auto report = [](const std::function<void(nlohmann::json&)>& edit, const std::string& tag) {
        GnssConfig cfg;
        EXPECT_TRUE(loadRefWith(edit, cfg, tag));
        std::ostringstream text;
        auto log = std::make_shared<spdlog::logger>("svp_" + tag, std::make_shared<spdlog::sinks::ostream_sink_mt>(text));
        log->set_level(spdlog::level::info);
        NetworkTestRun fx(cfg, log);
        fx.setup().stations.emplace_back();
        fx.setup().stations.back().name = "AAAA";
        NetworkRun& run = fx.run();
        const NetworkRunEndInputs inputs{run.engines, run.emit, run.timing, run.closed_loop};
        const NetworkRunEndView view{fx.ctx(), fx.config(), log, fx.traces(), fx.setup(), inputs, /*loop_ms=*/0.0};
        EXPECT_EQ(networkStationVerdictRunEnd(view), 0);
        log->flush();
        return text.str();
    };
    const std::string on = report(armP, "runend_on");
    EXPECT_NE(on.find("Network (station verdict, the pull): ARMED"), std::string::npos) << on;
    EXPECT_EQ(on.find("Network (station verdict, rule K)"), std::string::npos) << on;
    const std::string off = report([](nlohmann::json& j) {
        j["network"]["station_verdict"] = true;
        j["network"]["station_verdict_return"] = true;
        armPrior(j);
    }, "runend_off");
    EXPECT_EQ(off.find("the pull"), std::string::npos) << off;
}
