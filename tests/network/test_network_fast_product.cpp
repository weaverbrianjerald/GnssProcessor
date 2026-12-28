/**
 * @file test_network_fast_product.cpp
 * @brief Unit tests of the one product of two processes (network/emit/FastProduct.hpp): its keys, what an epoch is made of, what is
 *        said once and joined over solves never used, and the file as its reader gets it back.
 */
#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "math/TimeUtils.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/driver/SetupResult.hpp"
#include "network/emit/FastProduct.hpp"
#include "network/solve/SolveHandOverFile.hpp"
#include "network/state/RunContext.hpp"
#include "network/runend/RunEnd.hpp"
#include "../support/NetworkTestRun.hpp"
#include "../support/ReferenceConfigCache.hpp"
#include "../support/TestTempDir.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <vector>

using namespace GnssProcessor;
namespace fs = std::filesystem;

namespace {

/// The simulator's reference configuration with @p keys written over its network section.
bool load(const nlohmann::json& keys, GnssConfig& out) {
    nlohmann::json j = gnss_test::referenceConfigWithRosterStationInfo("golden/golden_sim_refound.json");
    j["network"].merge_patch(keys);
    const fs::path p = gnss_test::tempDir() / "fast_product_config.json";
    { std::ofstream f(p); f << j.dump(); }
    LogManager log;
    return out.loadFromJson(p, log);
}

/// One folder for every case: the shared configuration names it, and each case empties it.
const fs::path& folder() {
    static const fs::path p = gnss_test::tempDir() / "fast_product";
    return p;
}
fs::path slowFile() { return folder() / "slow.txt"; }
fs::path outFile() { return folder() / "one.txt"; }

nlohmann::json keys() {
    return {{"fast_engine", {{"hand_over_dir", folder().generic_string()}, {"age_s", 30.0}, {"slow_product", slowFile().generic_string()}}},
            {"product_output_path", outFile().generic_string()}};
}

const GnssConfig& fastConfig() {
    static const GnssConfig cfg = [] {
        GnssConfig c;
        EXPECT_TRUE(load(keys(), c));
        return c;
    }();
    return cfg;
}

const SatId kG05 = *SatId::parse("G05"), kG12 = *SatId::parse("G12"), kE11 = *SatId::parse("E11");

NetworkSatSolution satellite(const std::string& sat, double clock_m) {
    NetworkSatSolution s;
    s.sat = sat;
    s.has_clock = s.has_ura = true;
    s.clock_c0_m = clock_m;
    s.clock_ura_m = 0.02;
    s.code_bias_m["C1C"] = 0.5 * clock_m;
    NetworkPhaseBias pb;
    pb.bias_m = 0.25 * clock_m;
    pb.signal_integer = true;
    s.phase_bias["L1C"] = pb;
    return s;
}

/// A solve's epoch at @p tow with three satellites.
NetworkProductRecord solveAt(double tow) {
    NetworkProductRecord r;
    r.epoch.epoch_time = GnssTime{2419, tow};
    r.epoch.iod_ssr = 3;
    r.epoch.sats = {satellite("G05", 1.0), satellite("G12", 2.0), satellite("E11", 3.0)};
    r.serialized_disc.clock = {{"G05", 1}, {"G12", 0}, {"E11", 4}};
    r.serialized_disc.code = {{"G05|C1C", 2}, {"G12|C1C", 0}, {"E11|C1C", 0}};
    r.serialized_disc.phase = {{"G05|L1C", 7}, {"G12|L1C", 0}, {"E11|L1C", 9}};
    return r;
}

const std::map<SatId, FastClockMove> kClocks{{kG05, {0.010, 9}}, {kG12, {-0.020, 4}}, {kE11, {0.001, 1}}};

const NetworkSatSolution& of(const NetworkSolutionEpoch& e, const std::string& sat) {
    for (const NetworkSatSolution& s : e.sats)
        if (s.sat == sat) return s;
    throw std::runtime_error("no satellite " + sat);
}

/// The seams on files: the slow run's product and hand-overs are written by hand, the clocks of an epoch are set.
class FastProductTest : public ::testing::Test {
protected:
    NetworkTestRun fx{fastConfig(), nullptr, folder()};
    std::unique_ptr<NetworkProductWriter> slow;

    void SetUp() override {
        fs::remove_all(folder());
        fs::create_directories(folder());
        SbasisContract contract;
        contract.present = true;
        contract.apriori_product_id = "first";
        slow = std::make_unique<NetworkProductWriter>(slowFile().string(), contract);
        fx.setup().stations.resize(2);
        fx.setup().stations[0].name = "ALGO00CAN";
        fx.setup().stations[1].name = "WTZZ00DEU";
        fx.setup().prod_path = outFile();
        networkFastEngineArm(fx.run());
        networkFastProductArm(fx.run());
        ASSERT_NE(product(), nullptr);
    }

    NetworkFastEngineState& state() { return *fx.ctx().carry.fast_engine; }
    NetworkFastProduct* product() { return state().product.get(); }
    static double at(double tow) { return TimeUtils::continuousGpsSeconds(GnssTime{2419, tow}); }

    /// The slow run finishes the solve at @p r's epoch: its hand-over, and its product epoch unless it withheld it.
    void slowSolve(const NetworkProductRecord& r, bool withheld = false) {
        SolveHandOver h;
        h.valid = h.complete = true;
        h.t_s = TimeUtils::continuousGpsSeconds(r.epoch.epoch_time);
        h.shared_label = {"CLK:G05", "CLK:G12", "CLK:E11"};
        h.shared_value = {51.0, 52.0, 53.0};   // the estimator's own values need not be the product's
        h.shared_place = {{"CLK:G05", 0}, {"CLK:G12", 1}, {"CLK:E11", 2}};
        h.local.resize(2);
        h.sights.resize(2);
        std::string why;
        ASSERT_TRUE(writeSolveHandOver(folder() / solveHandOverFileName(h.t_s), h, {"ALGO00CAN", "WTZZ00DEU"}, why)) << why;
        if (!withheld) {
            slow->write(r.epoch, r.datum_changed, r.datum_consts, r.retro_sats, nullptr, &r.serialized_disc);
            slow->writeEpochEnd(r.epoch.epoch_time.week, r.epoch.epoch_time.tow);
        }
        slow->flush();
    }

    /// One epoch of the fast process, its clocks given as moves from the solve in use.
    FastSolveInUse epoch(double tow, const std::map<SatId, FastClockMove>& moves = kClocks) {
        NetworkEpoch& ep = fx.newEpoch(GnssTime{2419, tow});
        ep.clock = EpochClock{1.0, at(tow), true, 1.0};
        ep.pass_a.present = {true, true};
        networkFastProductRead(fx.run());
        const FastSolveInUse in_use = networkFastEngineTake(fx.run(), ep);
        const std::map<SatId, double> held{{kG05, 51.0}, {kG12, 52.0}, {kE11, 53.0}};
        std::vector<FastClock> clocks;
        if (in_use.usable())
            for (const auto& [sat, m] : moves) clocks.push_back(FastClock{sat, held.at(sat) + m.change_m, 0.002, m.stations, m.stations});
        networkFastProductWrite(fx.run(), ep, in_use, clocks);
        return in_use;
    }

    std::vector<NetworkProductRecord> written() {
        product()->out.reset();
        bool ok = false;
        std::vector<NetworkProductRecord> r = NetworkProductReader::read(outFile().string(), &ok);
        EXPECT_TRUE(ok);
        return r;
    }
};

}  // namespace

TEST(FastProductKeys, OffByDefaultAndRefusedWhenTheyMakeNoSense) {
    GnssConfig off, alone, nowhere, same, broadcast;
    ASSERT_TRUE(load(nlohmann::json::object(), off));
    EXPECT_TRUE(off.getNetworkConfig().fast_engine.slow_product.empty());
    EXPECT_FALSE(load({{"fast_engine", {{"slow_product", "slow.txt"}}}}, alone));
    nlohmann::json k = keys();
    k["product_output_path"] = "";
    EXPECT_FALSE(load(k, nowhere));
    k["product_output_path"] = slowFile().generic_string();
    EXPECT_FALSE(load(k, same));
    k = keys();
    k["apriori_source"] = "sp3_brdc_clock";
    EXPECT_FALSE(load(k, broadcast));
}

TEST(FastProduct, AnEpochIsTheSolvesOwnWithItsClocksMoved) {
    const NetworkProductRecord solve = solveAt(1000.0);
    const FastProductEpoch e = fastProductEpoch(solve, kClocks, GnssTime{2419, 1100.0}, 100.0, nullptr);
    EXPECT_EQ(e.epoch.epoch_time.tow, 1100.0);
    EXPECT_EQ(e.epoch.solve_time.week, 2419);
    EXPECT_EQ(e.epoch.solve_time.tow, 1000.0);
    EXPECT_DOUBLE_EQ(of(e.epoch, "G05").clock_c0_m, 1.010);
    EXPECT_DOUBLE_EQ(of(e.epoch, "G12").clock_c0_m, 1.980);
    EXPECT_DOUBLE_EQ(of(e.epoch, "G05").clock_ura_m, std::sqrt(0.02 * 0.02 + 100.0 * kFastProductClockGrowthM2PerS));
    for (const char* sat : {"G05", "G12", "E11"}) {
        EXPECT_EQ(of(e.epoch, sat).code_bias_m, of(solve.epoch, sat).code_bias_m);
        EXPECT_EQ(of(e.epoch, sat).phase_bias.at("L1C").bias_m, of(solve.epoch, sat).phase_bias.at("L1C").bias_m);
        EXPECT_TRUE(of(e.epoch, sat).phase_bias.at("L1C").signal_integer);
    }
    EXPECT_EQ(e.n_clocks, 2);
}

TEST(FastProduct, ASatelliteOneStationSeesOrNoneHasNoClockAndKeepsItsBiases) {
    std::map<SatId, FastClockMove> clocks = kClocks;   // E11: one station
    clocks.erase(kG12);
    const FastProductEpoch e = fastProductEpoch(solveAt(1000.0), clocks, GnssTime{2419, 1030.0}, 30.0, nullptr);
    EXPECT_FALSE(of(e.epoch, "E11").has_clock);
    EXPECT_FALSE(of(e.epoch, "E11").has_ura);
    EXPECT_FALSE(of(e.epoch, "G12").has_clock);
    EXPECT_EQ(of(e.epoch, "E11").phase_bias.size(), 1u);
    EXPECT_EQ(e.n_clocks, 1);
    EXPECT_EQ(e.n_without, 2);
    EXPECT_EQ(e.n_few, 1);
}

TEST(FastProduct, ASatelliteThatHadJustRisenNeedsAYoungSolve) {
    SolveHandOver h;
    h.t_s = 10000.0;
    h.shared_label = {"CLK:G05", "CLK:G12"};
    h.shared_value = {1.0, 2.0};
    h.shared_place = {{"CLK:G05", 0}, {"CLK:G12", 1}};
    h.sights.resize(2);
    const auto arc = [](double start_s) {
        HandOverSight s;
        HandOverArc a;
        a.start_s = start_s;
        s.arcs = {a};
        return s;
    };
    h.sights[0][kG05] = arc(9700.0);   // in view for five minutes at one station,
    h.sights[1][kG05] = arc(9800.0);   // less at the other
    h.sights[0][kG12] = arc(9900.0);   // began anew here after a slip,
    h.sights[1][kG12] = arc(-1.0);     // there since before the run
    const std::map<SatId, FastClockMove> m = fastClockMoves({{kG05, 1.01, 0.002, 2, 2}, {kG12, 1.98, 0.002, 2, 2}, {kE11, 0.0, 0.002, 2, 2}}, h);
    ASSERT_EQ(m.size(), 2u);   // E11 has no clock in the solve
    EXPECT_NEAR(m.at(kG05).change_m, 0.01, 1e-15);
    EXPECT_TRUE(m.at(kG05).young);
    EXPECT_FALSE(m.at(kG12).young);
    const FastProductEpoch soon = fastProductEpoch(solveAt(1000.0), m, GnssTime{2419, 1060.0}, kFastProductYoungLimitS, nullptr);
    const FastProductEpoch late = fastProductEpoch(solveAt(1000.0), m, GnssTime{2419, 1061.0}, kFastProductYoungLimitS + 1.0, nullptr);
    EXPECT_TRUE(of(soon.epoch, "G05").has_clock);
    EXPECT_FALSE(of(late.epoch, "G05").has_clock);
    EXPECT_TRUE(of(late.epoch, "G12").has_clock);
    EXPECT_EQ(late.n_young, 1);
}

TEST(FastProduct, MarksOfSeveralSolvesAreJoined) {
    NetworkProductRecord a = solveAt(1000.0), b = solveAt(1030.0), c = solveAt(1060.0);
    a.datum_changed = b.datum_changed = true;
    a.datum_consts = {'G'};
    b.datum_consts = {'E'};
    a.retro_sats = {"G05"};
    c.retro_sats = {"G12"};
    a.epoch.sats[0].level_step_m = 0.03;
    c.epoch.sats[0].level_step_m = -0.01;
    b.epoch.sats[1].cb_level_step_m["C1C"] = 0.2;
    a.contract_refresh.present = b.contract_refresh.present = true;
    a.contract_refresh.apriori_product_id = "older";
    b.contract_refresh.apriori_product_id = "newer";
    FastProductMarks m;
    for (const auto* r : {&a, &b, &c}) m.add(*r);
    EXPECT_TRUE(m.datum_changed);
    EXPECT_EQ(m.writtenConstellations(), (std::set<char>{'E', 'G'}));
    EXPECT_EQ(m.retro_sats, (std::set<std::string>{"G05", "G12"}));
    EXPECT_NEAR(m.level_step_m.at("G05"), 0.02, 1e-15);
    EXPECT_EQ(m.contract.apriori_product_id, "newer");
    const FastProductEpoch e = fastProductEpoch(c, kClocks, GnssTime{2419, 1090.0}, 30.0, &m);
    EXPECT_NEAR(of(e.epoch, "G05").level_step_m, 0.02, 1e-15);
    EXPECT_EQ(of(e.epoch, "G12").cb_level_step_m.at("C1C"), 0.2);

    NetworkProductRecord everywhere = solveAt(1090.0);   // a change that names no constellation is one of all
    everywhere.datum_changed = true;
    m.add(everywhere);
    EXPECT_TRUE(m.writtenConstellations().empty());
    m.onlyStanding();
    EXPECT_FALSE(m.datum_changed);
    EXPECT_TRUE(m.retro_sats.empty() && m.level_step_m.empty() && m.code_step_m.empty());
    EXPECT_TRUE(m.contract.present);
}

TEST_F(FastProductTest, AtOneSecondEveryEpochIsWholeAndSaysItsSolve) {
    slowSolve(solveAt(1000.0));
    slowSolve(solveAt(1030.0));
    for (double tow = 1030.0; tow < 1062.0; tow += 1.0) epoch(tow);
    const std::vector<NetworkProductRecord> r = written();
    ASSERT_EQ(r.size(), 32u);
    for (const NetworkProductRecord& e : r) {
        const double solve = e.epoch.epoch_time.tow < 1060.0 ? 1000.0 : 1030.0;
        EXPECT_EQ(e.epoch.solve_time.tow, solve) << e.epoch.epoch_time.tow;
        EXPECT_EQ(e.epoch.sats.size(), 3u);
        EXPECT_NEAR(of(e.epoch, "G05").clock_c0_m, 1.010, 1e-12);
        EXPECT_EQ(e.serialized_disc.phase.at("G05|L1C"), 7);
        EXPECT_EQ(e.serialized_disc.clock.at("G05"), 1);
        EXPECT_FALSE(e.datum_changed);
    }
    EXPECT_TRUE(r.front().contract_refresh.present);
    EXPECT_EQ(r.front().contract_refresh.apriori_product_id, "first");
    EXPECT_FALSE(r[1].contract_refresh.present);
    EXPECT_EQ(fx.ctx().counters.fp_taken, 2);
}

TEST_F(FastProductTest, AMarkIsSaidOnceInTheEpochThatTakesItsSolveUp) {
    slowSolve(solveAt(1000.0));
    epoch(1030.0);
    NetworkProductRecord marked = solveAt(1030.0);
    marked.datum_changed = true;
    marked.datum_consts = {'G'};
    marked.retro_sats = {"E11"};
    slowSolve(marked);
    for (double tow = 1059.0; tow < 1063.0; tow += 1.0) epoch(tow);
    const std::vector<NetworkProductRecord> r = written();
    ASSERT_EQ(r.size(), 5u);
    for (std::size_t k = 0; k < r.size(); ++k) {
        EXPECT_EQ(r[k].datum_changed, k == 2) << k;
        EXPECT_EQ(r[k].retro_sats.size(), k == 2 ? 1u : 0u) << k;
    }
    EXPECT_EQ(r[2].epoch.epoch_time.tow, 1060.0);
    EXPECT_EQ(r[2].datum_consts, (std::set<char>{'G'}));
}

TEST_F(FastProductTest, TheMarkOfASolveNeverUsedIsNotLost) {
    slowSolve(solveAt(1000.0));
    epoch(1030.0);
    NetworkProductRecord passed = solveAt(1030.0);
    passed.datum_changed = true;   // names no constellation
    slowSolve(passed);
    slowSolve(solveAt(1060.0));
    const FastSolveInUse in_use = epoch(1090.0);   // two finished since the last epoch
    EXPECT_EQ(in_use.passed_s, (std::vector<double>{at(1030.0)}));
    const std::vector<NetworkProductRecord> r = written();
    ASSERT_EQ(r.size(), 2u);
    EXPECT_TRUE(r[1].datum_changed);
    EXPECT_TRUE(r[1].datum_consts.empty());
    EXPECT_EQ(r[1].epoch.solve_time.tow, 1060.0);
    EXPECT_EQ(fx.ctx().counters.fp_joined, 1);
}

TEST_F(FastProductTest, TheMarkOfASolveWithoutItsHandOverIsNotLost) {
    slowSolve(solveAt(1000.0));
    epoch(1030.0);
    NetworkProductRecord alone = solveAt(1030.0);   // the network sent its product; its hand-over could not be written
    alone.retro_sats = {"G12"};
    slow->write(alone.epoch, false, {}, alone.retro_sats, nullptr, &alone.serialized_disc);
    slow->writeEpochEnd(2419, 1030.0);
    slowSolve(solveAt(1060.0));
    EXPECT_TRUE(epoch(1090.0).passed_s.empty());
    const std::vector<NetworkProductRecord> r = written();
    ASSERT_EQ(r.size(), 2u);
    EXPECT_EQ(r[1].retro_sats, (std::set<std::string>{"G12"}));
    EXPECT_EQ(fx.ctx().counters.fp_joined, 1);
}

TEST_F(FastProductTest, AMarkSurvivesAnEpochThatEndedBeforeItsProduct) {
    slowSolve(solveAt(1000.0));
    epoch(1030.0);
    NetworkProductRecord marked = solveAt(1030.0);
    marked.retro_sats = {"G05"};
    slowSolve(marked);
    NetworkEpoch& ep = fx.newEpoch(GnssTime{2419, 1060.0});   // the solve is taken up, and the epoch goes no further
    ep.clock = EpochClock{1.0, at(1060.0), true, 1.0};
    ep.pass_a.present = {true, true};
    networkFastProductRead(fx.run());
    EXPECT_EQ(networkFastEngineTake(fx.run(), ep).use, FastSolveUse::TakenUp);
    EXPECT_EQ(epoch(1061.0).use, FastSolveUse::GoesOn);
    epoch(1062.0);
    const std::vector<NetworkProductRecord> r = written();
    ASSERT_EQ(r.size(), 3u);
    EXPECT_EQ(r[1].retro_sats, (std::set<std::string>{"G05"}));
    EXPECT_TRUE(r[2].retro_sats.empty());
}

TEST_F(FastProductTest, AMarkWaitsForAnEpochWithClocks) {
    slowSolve(solveAt(1000.0));
    epoch(1030.0);
    NetworkProductRecord marked = solveAt(1030.0);
    marked.retro_sats = {"G05"};
    slowSolve(marked);
    epoch(1060.0, {});   // the solve is taken up, and no clock could be solved
    epoch(1061.0);
    epoch(1062.0);
    const std::vector<NetworkProductRecord> r = written();
    ASSERT_EQ(r.size(), 3u);
    EXPECT_EQ(r[1].epoch.epoch_time.tow, 1061.0);
    EXPECT_EQ(r[1].retro_sats, (std::set<std::string>{"G05"}));
    EXPECT_TRUE(r[2].retro_sats.empty());
    EXPECT_EQ(fx.ctx().counters.fp_withheld, 1);
}

TEST_F(FastProductTest, AClockLevelStepWaitsForTheSatellitesNextClock) {
    slowSolve(solveAt(1000.0));
    epoch(1030.0);
    NetworkProductRecord stepped = solveAt(1030.0);
    stepped.epoch.sats[1].level_step_m = 0.03;   // G12
    slowSolve(stepped);
    std::map<SatId, FastClockMove> without = kClocks;
    without.erase(kG12);
    epoch(1060.0, without);   // taken up here, and G12 has no clock record the step could stand on
    epoch(1061.0, without);
    epoch(1062.0);
    epoch(1063.0);
    const std::vector<NetworkProductRecord> r = written();
    ASSERT_EQ(r.size(), 5u);
    EXPECT_FALSE(of(r[1].epoch, "G12").has_clock);
    EXPECT_NEAR(of(r[3].epoch, "G12").level_step_m, 0.03, 1e-15);
    EXPECT_EQ(of(r[4].epoch, "G12").level_step_m, 0.0);
}

TEST_F(FastProductTest, AClockLevelStepOfASatelliteMissingInTheSolveWaitsToo) {
    slowSolve(solveAt(1000.0));
    epoch(1030.0);
    NetworkProductRecord passed = solveAt(1030.0), without = solveAt(1060.0);
    passed.epoch.sats[1].level_step_m = 0.03;                      // G12, in a solve that is never used
    without.epoch.sats.erase(without.epoch.sats.begin() + 1);      // and it is missing in the next
    slowSolve(passed);
    slowSolve(without);
    epoch(1090.0);
    slowSolve(solveAt(1090.0));
    epoch(1120.0);
    epoch(1121.0);
    const std::vector<NetworkProductRecord> r = written();
    ASSERT_EQ(r.size(), 4u);
    EXPECT_EQ(r[1].epoch.sats.size(), 2u);
    EXPECT_NEAR(of(r[2].epoch, "G12").level_step_m, 0.03, 1e-15);
    EXPECT_EQ(of(r[3].epoch, "G12").level_step_m, 0.0);
}

TEST_F(FastProductTest, ASlowRunOnAnotherAprioriProductIsRefused) {
    fx.setup().pending_contract.apriori_product_id = "another";
    slowSolve(solveAt(1000.0));
    EXPECT_THROW(epoch(1030.0), std::runtime_error);
}

TEST(FastProduct, TwoRunsThatMeetDifferentDaysStandOnOneAprioriProduct) {
    EXPECT_TRUE(fastProductSameApriori("a.SP3+b.SP3+a.CLK+b.CLK", "b.SP3+b.CLK"));   // started again on the second day
    EXPECT_TRUE(fastProductSameApriori("a.SP3+a.CLK", "a.SP3+a.CLK"));
    EXPECT_FALSE(fastProductSameApriori("a.SP3+a.CLK", "a.SP3+other.CLK"));           // the same orbits, other clocks
    EXPECT_FALSE(fastProductSameApriori("a.SP3+a.CLK", "b.SP3+b.CLK"));
    EXPECT_TRUE(fastProductSameApriori("a.SP3", "a.SP3"));                             // clocks of the orbit file
    EXPECT_TRUE(fastProductSameApriori("a.SP3+a.clk", "b.SP3+a.clk"));
    EXPECT_FALSE(fastProductSameApriori("a.SP3+a.CLK", ""));
}

TEST_F(FastProductTest, TheRunReadsItsOwnFileBackAtItsEnd) {
    const auto check = [&] {
        NetworkRun& run = fx.run();
        const NetworkRunEndInputs inputs{run.engines, run.emit, run.timing, run.closed_loop};
        const auto log = std::make_shared<spdlog::logger>("fast_product_run_end");
        const NetworkRunEndView view{fx.ctx(), fx.config(), log, fx.traces(), fx.setup(), inputs, /*loop_ms=*/0.0};
        EXPECT_EQ(networkFastProductRunEnd(view), 0);
        std::ifstream in(folder() / "network_contract_check.csv");
        return std::string(std::istreambuf_iterator<char>(in), {});
    };
    slowSolve(solveAt(1000.0));
    epoch(1000.0);   // no solve is old enough yet: nothing written
    EXPECT_NE(check().find("overall,FAIL"), std::string::npos);
    epoch(1030.0);
    epoch(1031.0);
    EXPECT_EQ(check(), "check,status,detail\noverall,PASS,2 epoch(s) of the one product\n");
    fx.ctx().counters.fp_epochs = 3;   // one more than the file holds
    product()->out = std::make_unique<NetworkProductWriter>((folder() / "other.txt").string());
    EXPECT_NE(check().find("overall,FAIL"), std::string::npos);
}

TEST_F(FastProductTest, ASolveTheNetworkWithheldIsPassedOver) {
    slowSolve(solveAt(1000.0));
    epoch(1030.0);
    slowSolve(solveAt(1030.0), /*withheld=*/true);
    slowSolve(solveAt(1060.0));
    EXPECT_EQ(epoch(1060.0).t_s, at(1000.0));   // its hand-over is there, its product epoch never comes
    EXPECT_EQ(epoch(1090.0).t_s, at(1060.0));
    const std::vector<NetworkProductRecord> r = written();
    ASSERT_EQ(r.size(), 3u);
    EXPECT_EQ(r[1].epoch.solve_time.tow, 1000.0);
}

TEST_F(FastProductTest, ASolveWaitsForItsProductEpoch) {
    slowSolve(solveAt(1000.0));
    epoch(1030.0);
    slowSolve(solveAt(1030.0), /*withheld=*/true);   // the hand-over is written first
    EXPECT_EQ(epoch(1060.0).t_s, at(1000.0));
    const NetworkProductRecord late = solveAt(1030.0);
    slow->write(late.epoch, false, {}, {}, nullptr, &late.serialized_disc);
    slow->writeEpochEnd(2419, 1030.0);
    slow->flush();
    const FastSolveInUse in_use = epoch(1061.0);
    EXPECT_EQ(in_use.use, FastSolveUse::TakenUp);
    EXPECT_EQ(in_use.t_s, at(1030.0));
}

TEST(FastProductWire, AnOrdinaryEpochHasNoSolveToken) {
    const fs::path p = gnss_test::tempDir() / "fast_product_plain.txt";
    {
        NetworkProductWriter w(p.string());
        w.write(solveAt(1000.0).epoch);
    }
    std::ifstream in(p);
    std::string line, all;
    while (std::getline(in, line))
        if (!line.empty() && line[0] != '#') all += line + '\n';
    EXPECT_EQ(all.find("solve="), std::string::npos);
    EXPECT_NE(all.find("E,2419,1000,3,0,0,0\n"), std::string::npos) << all;
}
