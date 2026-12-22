/**
 * @file test_clock_step_move.cpp
 * @brief A measured satellite clock step applied to the clock itself (`network.clock_anchor_step_move`,
 *        network/solve/ClockStepMove.hpp).
 *
 * A step is in the sense of the measured range and a clock enters the range with -1, so every reference
 * of a stepped clock moves by minus the step.
 *
 * Covered:
 *   - a step of the pivot moves the value it is pinned at and its own baselines, and nothing of another
 *     satellite; a second step adds to the first;
 *   - a step of a carried clock moves its carried value and leaves the pivot and the others;
 *   - a satellite whose clock is not kept yet is counted and nothing is created for it;
 *   - with the key off, and without an event, nothing moves;
 *   - the coupling rows' inputs take the pivot at its moved value;
 *   - the datum plan pins a standing pivot at its moved value, a satellite that takes over at 0, and no
 *     other pin changes;
 *   - an epoch in which the pivot steps by 3 m: with the key the held clocks stay held, exact, untripped
 *     and unmarked, and the pivot takes the step; the control without it leaves them metres off with
 *     no test tripped, which is the gap the key closes;
 *   - a change of pivot in the epoch in which the incoming satellite steps, and one after the outgoing
 *     pivot has stepped: every clock lands at its level against the new pivot;
 *   - the loader: default off, accepted with either source of steps, refused without the anchor, without
 *     the exact coupling update, without a source that reads anything and with a snapshot path.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "math/TimeUtils.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/solve/ClockAnchor.hpp"
#include "network/solve/ClockStepMove.hpp"
#include "network/solve/Estimator.hpp"
#include "network/solve/HandoverStransform.hpp"
#include "network/solve/Sbasis.hpp"
#include "network/state/CarryDisposition.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "../support/NetworkTestRun.hpp"
#include "../support/TestTempDir.hpp"   // per-process, per-test scratch directory

#include <Eigen/Dense>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace GnssProcessor;

namespace {

namespace fs = std::filesystem;

const std::string kAnchor =
    "    \"clock_temporal_anchor\": true,\n"
    "    \"clock_anchor_q\": 1e-5,\n"
    "    \"clock_anchor_var_floor_m2\": 1e-6,\n"
    "    \"clock_anchor_max_gap_s\": 120.0,\n"
    "    \"clock_anchor_k\": 6.0,\n"
    "    \"clock_anchor_abs_m\": 2.0,\n"
    "    \"clock_anchor_sigma_floor_m\": 0.02,\n"
    "    \"clock_anchor_recouple_epochs\": 3,\n";
const std::string kCarry =
    "    \"carry_conditional_coupling\": true,\n"
    "    \"carry_coupling_time_update\": true,\n"
    "    \"shared_carry_full_cov\": true,\n";
const std::string kExact = "    \"carry_coupling_exact_update\": true,\n";
const std::string kDense =
    "    \"scoped_handover_response\": true,\n"
    "    \"handover_stransform\": true,\n"
    "    \"handover_stransform_dense\": true,\n";
const std::string kSource =
    "    \"cycle_slip\": { \"if_phase_td\": true, \"if_phase_td_sat_clock_event\": true },\n";
const std::string kKey = "    \"clock_anchor_step_move\": true,\n";

/// A loaded network configuration with the given lines in its network section.
struct Loaded {
    LogManager log;
    GnssConfig cfg;
    fs::path   path;
    bool       ok{false};
    Loaded(const std::string& tag, const std::string& network_extra) {
        path = gnss_test::tempDir() / ("clock_step_move_" + tag + ".json");
        {
            std::ofstream f(path);
            f << "{\n"
                 "  \"processing\": { \"mode\": \"ppp-rtk-network\", \"active_systems\": [ \"GPS\", \"Galileo\" ],\n"
                 "    \"signal_priorities\": { \"GPS\": \"WC\", \"Galileo\": \"CQX\" } },\n"
                 "  \"estimation\": { \"estimate_ifb\": true },\n"
                 "  \"filter\": { \"process_noise\": { \"sat_clock_q\": 1e-3 } },\n"
                 "  \"network\": {\n"
                 "    \"clock_datum_station\": \"AAAA\",\n"
              << network_extra
              << "    \"stations\": [\n"
                 "      { \"name\": \"AAAA\", \"position_ecef\": [ -2493304.99, -4655214.79, 3565497.67 ] },\n"
                 "      { \"name\": \"BBBB\", \"position_ecef\": [ -2281621.75, -1453585.08, 5756964.89 ] }\n"
                 "    ]\n"
                 "  }\n"
                 "}\n";
        }
        ok = load();
    }
    ~Loaded() { std::error_code ec; fs::remove(path, ec); }

private:
    /// A refusal is a false return or an exception, as each section of the loader has it.
    bool load() {
        try {
            return cfg.loadFromJson(path, log);
        } catch (const std::exception&) {
            return false;
        }
    }
};

std::shared_ptr<spdlog::logger> quietLog() {
    static auto sink = std::make_shared<spdlog::sinks::null_sink_mt>();
    return std::make_shared<spdlog::logger>("clock_step_move_test", sink);
}

const GnssTime kEpoch{2313, 276150.0};

/// GPS with the pivot G01 pinned at 0 and G02 to G04 carried and held since the epoch before; five stations.  A
/// clock enters the range with -1, as in the engine.
struct Bed {
    Loaded         L;
    NetworkTestRun fx;
    const std::vector<std::string>      sats{"G01", "G02", "G03", "G04"};
    const std::map<std::string, double> carried{{"G02", 1.0}, {"G03", -0.5}, {"G04", 2.0}};
    const double   now{TimeUtils::continuousGpsSeconds(kEpoch)};
    NetworkSbasis::Plan plan;

    Bed(const std::string& tag, const std::string& extra)
        : L(tag, kAnchor + kCarry + kExact + kDense + kSource + extra), fx(L.cfg, quietLog()) {
        EXPECT_TRUE(L.ok);
        NetworkRunContext& ctx = fx.ctx();
        for (const auto& s : sats) fx.est().registerClock(s);
        pin("G01", 0.0);
        net::put(ctx.entities.constellations, System::GPS, &net::ConstellationState::last_pivot) = "G01";
        Eigen::MatrixXd P = Eigen::MatrixXd::Constant(3, 3, 0.5e-4);
        P.diagonal().setConstant(1e-4);
        ctx.carry.prev_carry_cov.P = P;
        for (const auto& [sat, value] : carried) {
            const std::size_t row = ctx.carry.prev_carry.size();
            CarryPrior cp;
            cp.kind  = SharedParamKind::Clock;
            cp.sat   = sat;
            cp.value = value;
            cp.var   = 1e-4;
            ctx.carry.prev_carry.push_back(cp);
            ctx.carry.prev_carry_cov.row[sharedCarryKey(SharedParamKind::Clock, sat, "")] = row;
            clockAnchorFoldVariance(ctx, sat, 1e-4, 30.0, now - 30.0, value);
            ctx.carry.clk_anchor.sat[sat].anchored = true;
        }
        ctx.carry.cxu_stash_valid = true;
        ctx.carry.cxu_stash_s     = now - 30.0;
    }

    void pin(const std::string& sat, double value) {
        net::put(fx.ctx().entities.constellations, System::GPS, &net::ConstellationState::cxu_pivot) = {sat, value};
    }
    double pinnedAt() {
        return net::get(fx.ctx().entities.constellations, System::GPS, &net::ConstellationState::cxu_pivot)->second;
    }
    double value(const std::string& sat) {
        for (const CarryPrior& cp : fx.ctx().carry.prev_carry)
            if (cp.kind == SharedParamKind::Clock && cp.sat == sat) return cp.value;
        ADD_FAILURE() << sat << " is not carried";
        return 0.0;
    }

    /// The epoch up to the station rows' inputs, as the driver orders it.
    NetworkEpoch& begin(const std::map<std::string, double>& steps) {
        NetworkEpoch& e = fx.newEpoch(kEpoch);
        e.clock = EpochClock{30.0, now, true};
        e.events.slip.sat_clock_step = steps;
        clockAnchorBeginEpoch(fx.ctx());
        networkClockStepMove(fx.run(), e);
        networkCarryDecide(fx.run(), e);
        return e;
    }

    /// The rest of the epoch: the fold, the plan, the solve on @p clk (the true clocks, any common level) and the guard.
    Eigen::VectorXd solve(const NetworkEpoch& e, const std::vector<double>& clk) {
        NetworkRunContext& ctx = fx.ctx();
        std::vector<NetworkEstimator::SharedPrior> priors;
        for (const CarryPrior& cp : ctx.carry.prev_carry) {
            ClockAnchorFold af;
            const double    var = carryFoldVarEff(ctx, cp, cp.fold, cp.var, /*dense=*/true, &af);
            clockAnchorFoldCommit(ctx, cp.sat, af, now, cp.value);
            NetworkEstimator::SharedPrior p;
            p.kind  = SharedParamKind::Clock;
            p.sat   = cp.sat;
            p.value = cp.value;
            p.info  = 1.0 / var;
            priors.push_back(p);
        }
        EpochWorkspace ws;
        networkCapturePriors(ws.cap_priors, ws.cap_prior_kinds, priors, ContributionKind::BorderCarryDiagonal);
        const std::map<std::string, std::string> incumbent{{"G", "G01"}};
        plan = NetworkSbasis{}.buildSharedDatum(fx.est(), sats, SbasisDeclaration{}, &incumbent);
        if (ctx.knobs.cta_step_move) pinMovedPivots(ctx.entities, fx.est(), plan);
        const int S = static_cast<int>(sats.size());
        fx.est().beginEpoch();
        for (const double rx : {0.7, -1.3, 0.2, 2.1, -0.4}) {
            Eigen::VectorXd w = Eigen::VectorXd::Constant(S, 100.0), y(S);
            for (int s = 0; s < S; ++s) y(s) = rx - clk[static_cast<std::size_t>(s)];
            fx.est().addStation(-Eigen::MatrixXd::Identity(S, S), Eigen::MatrixXd::Ones(S, 1), w, y);
        }
        fx.est().addSharedPrior(priors);
        Eigen::VectorXd x = fx.est().solve(plan.shared_datum);
        networkClockAnchorGuard(ctx, L.cfg, quietLog(), fx.traces(), kEpoch, fx.est(), plan, x, ws, sats, {}, false, {},
                                e.events);
        return x;
    }
};

}  // namespace

/// The pivot: its pinned value and its own baseline move by minus the step, a second step adds, and no other satellite moves.
TEST(ClockStepMove, AStepOfThePivotMovesThePinnedValueAndNothingElse) {
    Bed b("pivot", kKey);
    net::NetworkEntities& ent = b.fx.ctx().entities;
    net::putSat(ent, "G01", &net::SatelliteState::prev_clk) = {0.0, b.now - 30.0};
    net::putSat(ent, "G02", &net::SatelliteState::prev_clk) = {1.0, b.now - 30.0};
    b.begin({{"G01", 1.25}});
    EXPECT_DOUBLE_EQ(b.pinnedAt(), -1.25);
    EXPECT_DOUBLE_EQ(net::getSat(ent.sats, "G01", &net::SatelliteState::prev_clk)->first, -1.25);
    EXPECT_DOUBLE_EQ(net::getSat(ent.sats, "G02", &net::SatelliteState::prev_clk)->first, 1.0);
    for (const auto& [sat, v] : b.carried) EXPECT_DOUBLE_EQ(b.value(sat), v) << sat;
    b.begin({{"G01", -0.25}});
    EXPECT_DOUBLE_EQ(b.pinnedAt(), -1.0);
    const auto& C = b.fx.ctx().counters;
    EXPECT_EQ(C.cta_step_move_pivot, 2);
    EXPECT_EQ(C.cta_step_move_carried + C.cta_step_move_none, 0);
    EXPECT_DOUBLE_EQ(C.cta_step_move_max_m, 1.25);
}

/// Another satellite: its carried value moves, and it is let go besides, as without the key.
TEST(ClockStepMove, AStepOfACarriedClockMovesItsCarriedValue) {
    Bed b("carried", kKey);
    b.begin({{"G02", 0.5}, {"G31", 2.0}});
    EXPECT_DOUBLE_EQ(b.value("G02"), 0.5);
    EXPECT_DOUBLE_EQ(b.value("G03"), -0.5);
    EXPECT_DOUBLE_EQ(b.pinnedAt(), 0.0);
    const auto& C = b.fx.ctx().counters;
    EXPECT_EQ(C.cta_step_move_carried, 1);
    EXPECT_EQ(C.cta_step_move_pivot, 0);
    EXPECT_EQ(C.cta_step_move_none, 1) << "G31 is not kept yet";
    EXPECT_EQ(b.fx.ctx().carry.prev_carry.size(), 3u) << "nothing is created for it";
    for (const CarryPrior& cp : b.fx.ctx().carry.prev_carry) {
        EXPECT_EQ(cp.fold.disposition, cp.sat == "G02" ? CarryDisposition::Loose : CarryDisposition::Anchored) << cp.sat;
        EXPECT_EQ(cp.fold.slip_clk, cp.sat == "G02") << cp.sat;
    }
}

TEST(ClockStepMove, OffOrWithoutAnEventNothingMoves) {
    {
        Bed b("off", "");
        ASSERT_FALSE(b.fx.ctx().knobs.cta_step_move);
        b.begin({{"G01", 1.25}, {"G02", 0.5}});
        EXPECT_DOUBLE_EQ(b.pinnedAt(), 0.0);
        EXPECT_DOUBLE_EQ(b.value("G02"), 1.0);
    }
    {
        Bed b("quiet", kKey);
        ASSERT_TRUE(b.fx.ctx().knobs.cta_step_move);
        b.begin({});
        EXPECT_DOUBLE_EQ(b.pinnedAt(), 0.0);
        for (const auto& [sat, v] : b.carried) EXPECT_DOUBLE_EQ(b.value(sat), v) << sat;
    }
}

/// A station row takes its terms on the pivot about this value, so the pivot's step reaches no station state.
TEST(ClockStepMove, TheCouplingRowsTakeThePivotAtItsMovedValue) {
    Bed b("rows", kKey);
    const NetworkEpoch& e = b.begin({{"G01", 3.0}});
    networkCouplingExactPrepare(b.fx.run(), e);
    const CouplingExactEpoch& xe = b.fx.ctx().carry.cxu_epoch;
    ASSERT_EQ(xe.pivot.count('G'), 1u);
    EXPECT_EQ(xe.pivot.at('G').first, b.fx.est().clockColumn("G01"));
    EXPECT_DOUBLE_EQ(xe.pivot.at('G').second, -3.0);
    ASSERT_EQ(xe.shat_s.size(), 3);
    EXPECT_DOUBLE_EQ(xe.shat_s.sum(), 1.0 - 0.5 + 2.0) << "the other clocks at their carried values";
}

/// The plan: the standing pivot at its moved value, an incoming one at 0, no other pin touched.
TEST(ClockStepMove, ThePlanPinsAStandingPivotAtItsMovedValue) {
    net::NetworkEntities ent;
    NetworkEstimator     est;
    for (const char* s : {"G01", "G02", "E02", "E05"}) est.registerClock(s);
    est.registerCodeBias("G01", "C1C");
    net::put(ent.constellations, System::GPS, &net::ConstellationState::cxu_pivot)     = {"G01", -1.25};
    net::put(ent.constellations, System::Galileo, &net::ConstellationState::cxu_pivot) = {"E02", -0.7};
    NetworkSbasis::Plan plan;
    plan.clock_pivot  = {{"G", "G01"}, {"E", "E05"}};   // E05 takes over from E02
    plan.shared_datum = {{est.clockColumn("G01"), 0.0},
                         {est.clockColumn("E05"), 0.0},
                         {est.codeBiasColumn("G01", "C1C"), 0.3}};
    EXPECT_EQ(pinMovedPivots(ent, est, plan), 1);
    EXPECT_DOUBLE_EQ(plan.shared_datum[0].value, -1.25);
    EXPECT_DOUBLE_EQ(plan.shared_datum[1].value, 0.0);
    EXPECT_DOUBLE_EQ(plan.shared_datum[2].value, 0.3);
}

/// The pivot's clock steps by 3 m in the range.  With the key the held clocks stay where they are and
/// fit the data exactly, and the pivot takes the step.  Without it they are metres off, and no test
/// says so: what a constellation has in common is taken out before a clock is judged.
TEST(ClockStepMove, HeldClocksStayHeldAndExactThroughAStepOfThePivot) {
    const std::vector<double> clk{-3.0, 1.0, -0.5, 2.0};   // after the step, G01 to G04
    {
        Bed b("epoch_on", kKey);
        const Eigen::VectorXd x = b.solve(b.begin({{"G01", 3.0}}), clk);
        EXPECT_NEAR(x(b.fx.est().clockColumn("G01")), -3.0, 1e-12);
        const auto& C = b.fx.ctx().counters;
        EXPECT_EQ(C.cta_trip_nis + C.cta_trip_abs + C.cta_trip_slip_clk + C.cta_trip_datum, 0);
        EXPECT_EQ(C.cta_marks, 0);
        for (const auto& [sat, v] : b.carried) {
            EXPECT_NEAR(x(b.fx.est().clockColumn(sat)), v, 1e-9) << sat;
            EXPECT_TRUE(b.fx.ctx().carry.clk_anchor.sat.at(sat).anchored) << sat;
        }
    }
    {
        Bed b("epoch_off", "");
        const Eigen::VectorXd x = b.solve(b.begin({{"G01", 3.0}}), clk);
        EXPECT_DOUBLE_EQ(x(b.fx.est().clockColumn("G01")), 0.0);
        const auto& C = b.fx.ctx().counters;
        EXPECT_EQ(C.cta_trip_nis + C.cta_trip_abs + C.cta_trip_slip_clk + C.cta_trip_datum, 0);
        for (const auto& [sat, v] : b.carried) {
            EXPECT_GT(std::abs(x(b.fx.est().clockColumn(sat)) - (v + 3.0)), 1.0) << sat << ": held off the data";
            EXPECT_TRUE(b.fx.ctx().carry.clk_anchor.sat.at(sat).anchored) << sat;
        }
    }
}

/// G02 takes over from G01.  Its step in that very epoch is in the level every clock is re-expressed by, and an earlier
/// step of the outgoing pivot is in the value it joins the carried clocks with.
TEST(ClockStepMove, AChangeOfPivotCarriesTheStepsOfBothPivots) {
    for (const double outgoing : {0.0, -0.25}) {
        Bed b("handover", kKey);
        b.pin("G01", outgoing);
        NetworkEpoch& e = b.begin({{"G02", 3.0}});   // G02's clock is at 1.0 - 3.0 = -2.0 now
        NetworkSbasis::Plan p;
        p.clock_pivot = {{"G", "G02"}};
        networkHandoverStransform(b.fx.ctx(), b.L.cfg, quietLog(), b.fx.traces(), kEpoch, p, /*datum_changed=*/true,
                                  std::set<char>{'G'}, {"G02", "G03", "G04"}, e.events);
        EXPECT_DOUBLE_EQ(b.value("G02"), 0.0);
        EXPECT_DOUBLE_EQ(b.value("G03"), -0.5 + 2.0);
        EXPECT_DOUBLE_EQ(b.value("G04"), 2.0 + 2.0);
        EXPECT_DOUBLE_EQ(b.value("G01"), outgoing + 2.0);
        EXPECT_EQ(b.fx.ctx().counters.sts_dense_edges, 1);
        EXPECT_EQ(b.fx.ctx().counters.sts_dense_fallback, 0);
    }
}

TEST(ClockStepMove, LoaderDefaultOffAndRefusals) {
    {
        Loaded L("default", kAnchor + kCarry + kExact + kSource);
        ASSERT_TRUE(L.ok);
        EXPECT_FALSE(L.cfg.getNetworkConfig().clock_anchor_step_move);
    }
    {
        Loaded L("armed", kAnchor + kCarry + kExact + kSource + kKey);
        ASSERT_TRUE(L.ok);
        EXPECT_TRUE(L.cfg.getNetworkConfig().clock_anchor_step_move);
    }
    // the other source of steps
    EXPECT_TRUE(Loaded("release", kAnchor + kCarry + kExact
                                      + "    \"cycle_slip\": { \"if_phase_td\": true },\n"
                                        "    \"clock_anchor_step_release\": true,\n" + kKey).ok);
    // Each refusal is the key's own: the same configuration loads without it.
    const auto refused = [](const std::string& tag, const std::string& lines) {
        return Loaded(tag + "_control", lines).ok && !Loaded(tag, lines + kKey).ok;
    };
    EXPECT_TRUE(refused("no_anchor", kCarry + kExact + kSource)) << "no clock is held";
    EXPECT_TRUE(refused("no_exact", kAnchor + kCarry + kSource)) << "the pinned value is kept nowhere";
    EXPECT_TRUE(refused("no_source", kAnchor + kCarry + kExact
                                         + "    \"cycle_slip\": { \"if_phase_td\": true },\n"));
    EXPECT_TRUE(refused("dead_source", kAnchor + kCarry + kExact
                                           + "    \"cycle_slip\": { \"if_phase_td\": false, "
                                             "\"if_phase_td_sat_clock_event\": true },\n"))
        << "the event rule reads nothing without the detectors";
    EXPECT_TRUE(refused("snapshot", kAnchor + kCarry + kExact + kSource
                                        + "    \"state_snapshot_path\": \"clock_step_move_snapshot.txt\",\n"));
}
