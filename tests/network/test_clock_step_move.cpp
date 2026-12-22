/**
 * @file test_clock_step_move.cpp
 * @brief A measured satellite clock step applied to the clock itself (`network.clock_anchor_step_move`,
 *        network/solve/ClockStepMove.hpp).
 *
 * A step is in the sense of the measured range and a clock enters the range with -1, so every reference
 * to a stepped clock moves by minus the step.
 *
 * Covered:
 *   - a large step of the pivot moves the value it is pinned at and its own baseline, and nothing of
 *     another satellite;
 *   - from then on its ordinary steps are added up, and the value moves when they reach the floor (2 cm);
 *     the following ends when its clock has been quiet for sixty epochs, and does not while it jitters;
 *   - a pivot that has taken no large step is not touched, whatever the slip layer names; a satellite that
 *     takes over starts unfollowed, and so does the first one when the role comes back to it;
 *   - another satellite's large step moves its carried value and leaves it held; a named one lets it go
 *     besides; a satellite whose clock is not kept yet is counted and nothing is created for it;
 *   - with the key off, and without a step, nothing moves;
 *   - a step of the pivot reaches the terms on it of every carried station state (ambiguity, zenith
 *     delay, position), and the row each of them builds says the same of the station before and after;
 *   - a reading that runs from before an applied step is left, and one after an outage of the satellite is
 *     not, because nothing was applied in between; one that its stations do not bear out is left;
 *   - the recorded pinned value of a constellation that is absent for an epoch stays, with the key;
 *   - the datum plan pins a standing pivot at its moved value, a satellite that takes over at 0, and no
 *     other pin changes;
 *   - an epoch in which the pivot steps by 3 m: with the key the held clocks stay held, exact, untripped
 *     and unmarked, and the pivot takes the step; the control without it leaves them metres off with
 *     no test tripped, which is the gap the key closes;
 *   - a change of pivot in the epoch in which the incoming satellite steps, and one after the outgoing
 *     pivot has stepped: every clock lands at its level against the new pivot;
 *   - the loader: default off; refused without the anchor, without the exact coupling update, without the
 *     detectors the steps are read from, and with each key under which a step would be answered twice,
 *     half or lost.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "math/TimeUtils.hpp"
#include "network/carry/Coupling.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/slip/SatelliteStep.hpp"
#include "network/solve/ClockAnchor.hpp"
#include "network/solve/ClockStepMove.hpp"
#include "network/solve/Estimator.hpp"
#include "network/solve/HandoverStransform.hpp"
#include "network/solve/Sbasis.hpp"
#include "network/state/CarryDisposition.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "ConfigLoadCapture.hpp"
#include "../support/CarriedTerms.hpp"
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

/// One satellite's step in an epoch, as the slip scan reads it.
struct Step {
    double m{0.0};           ///< The step in the sense of the range.
    bool   large{true};      ///< Beyond this clock's own bar.
    bool   named{true};      ///< The slip layer names it too.
    bool   quiet{false};     ///< This clock's ordinary steps are small.
    double span_s{30.0};     ///< How far back most of the readings run.
    bool   split{false};     ///< Beyond the bar, but not borne out by its stations.
};

/// GPS with the pivot G01 pinned at 0 and G02 to G04 carried and held since the epoch before; five stations.  A
/// clock enters the range with -1, as in the engine.  Each begin() is the next epoch, 30 s on.
struct Bed {
    Loaded         L;
    NetworkTestRun fx;
    const std::vector<std::string>      sats{"G01", "G02", "G03", "G04"};
    const std::map<std::string, double> carried{{"G02", 1.0}, {"G03", -0.5}, {"G04", 2.0}};
    GnssTime            tag{2313, 276150.0};
    NetworkSbasis::Plan plan;

    Bed(const std::string& name, const std::string& extra)
        : L(name, kAnchor + kCarry + kExact + kDense + kSource + extra), fx(L.cfg, quietLog()) {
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
            clockAnchorFoldVariance(ctx, sat, 1e-4, 30.0, now(), value);
            ctx.carry.clk_anchor.sat[sat].anchored = true;
        }
        ctx.carry.cxu_stash_valid = true;
        ctx.carry.cxu_stash_s     = now();
    }

    double now() const { return TimeUtils::continuousGpsSeconds(tag); }
    void pin(const std::string& sat, double value) {
        net::put(fx.ctx().entities.constellations, System::GPS, &net::ConstellationState::cxu_pivot) = {sat, value};
    }
    double pinnedAt() {
        return net::get(fx.ctx().entities.constellations, System::GPS, &net::ConstellationState::cxu_pivot)->second;
    }
    bool follows(const std::string& sat) {
        const net::PivotFollowed* f =
            net::get(fx.ctx().entities.constellations, System::GPS, &net::ConstellationState::pivot_followed);
        return f != nullptr && f->sat == sat;
    }
    double value(const std::string& sat) {
        for (const CarryPrior& cp : fx.ctx().carry.prev_carry)
            if (cp.kind == SharedParamKind::Clock && cp.sat == sat) return cp.value;
        ADD_FAILURE() << sat << " is not carried";
        return 0.0;
    }
    const ClockAnchorCounters& counters() { return fx.ctx().counters; }

    /// The next epoch up to the station rows' inputs, as the driver orders it.
    NetworkEpoch& begin(const std::map<std::string, Step>& steps) {
        tag.tow += 30.0;
        NetworkEpoch& e = fx.newEpoch(tag);
        e.clock = EpochClock{30.0, now(), true};
        for (const auto& [sat, s] : steps) {
            e.events.slip.sat_step_seen[sat] = {s.m, now() - s.span_s, s.large && !s.split, s.split, s.quiet};
            if (s.named) e.events.slip.sat_clock_step[sat] = s.m;
        }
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
            clockAnchorFoldCommit(ctx, cp.sat, af, now(), cp.value);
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
        networkClockAnchorGuard(ctx, L.cfg, quietLog(), fx.traces(), tag, fx.est(), plan, x, ws, sats, {}, false, {},
                                e.events);
        return x;
    }
};

/// An ordinary step: neither large nor named.
Step small(double m, bool quiet = false) { return {m, false, false, quiet}; }

}  // namespace

/// The pivot: its pinned value and its own baseline move by minus the step, and no other satellite moves.
TEST(ClockStepMove, ALargeStepOfThePivotMovesThePinnedValueAndNothingElse) {
    Bed b("pivot", kKey);
    net::NetworkEntities& ent = b.fx.ctx().entities;
    net::putSat(ent, "G01", &net::SatelliteState::prev_clk) = {0.0, b.now()};
    net::putSat(ent, "G02", &net::SatelliteState::prev_clk) = {1.0, b.now()};
    b.begin({{"G01", {1.25}}});
    EXPECT_DOUBLE_EQ(b.pinnedAt(), -1.25);
    EXPECT_DOUBLE_EQ(net::getSat(ent.sats, "G01", &net::SatelliteState::prev_clk)->first, -1.25);
    EXPECT_DOUBLE_EQ(net::getSat(ent.sats, "G02", &net::SatelliteState::prev_clk)->first, 1.0);
    for (const auto& [sat, v] : b.carried) EXPECT_DOUBLE_EQ(b.value(sat), v) << sat;
    b.begin({{"G01", small(-0.25)}});
    EXPECT_DOUBLE_EQ(b.pinnedAt(), -1.0) << "followed now, whatever its steps";
    EXPECT_EQ(b.counters().cta_step_move_followed, 1);
    EXPECT_EQ(b.counters().cta_step_move_pivot, 2);
    EXPECT_EQ(b.counters().cta_step_move_carried + b.counters().cta_step_move_none, 0);
    EXPECT_DOUBLE_EQ(b.counters().cta_step_move_max_m, 1.25);
}

/// A followed pivot's small readings are added up beside its value, which moves by all of it at the floor of 2 cm.
TEST(ClockStepMove, SmallStepsAreAddedUpToTheFloor) {
    Bed b("band", kKey);
    b.begin({{"G01", {0.30}}});
    EXPECT_DOUBLE_EQ(b.pinnedAt(), -0.30);
    for (const double mm : {3.0, -4.0, 5.0, 8.0, 7.0}) {   // 19 mm in all
        b.begin({{"G01", small(mm / 1000.0)}});
        EXPECT_DOUBLE_EQ(b.pinnedAt(), -0.30);
    }
    b.begin({{"G01", small(0.002)}});
    EXPECT_NEAR(b.pinnedAt(), -0.321, 1e-12);
    b.begin({{"G01", small(0.015)}});
    EXPECT_NEAR(b.pinnedAt(), -0.321, 1e-12) << "counted from the last move";
    EXPECT_EQ(b.counters().cta_step_move_pivot, 2);
}

/// The following ends when the clock has been quiet for sixty epochs, so its readings' noise stops adding up.  A clock
/// that jitters is followed on: its value would otherwise be left wherever the last epoch had it.
TEST(ClockStepMove, TheFollowingEndsWhenTheClockIsQuietAgain) {
    for (const bool quiet : {true, false}) {
        Bed b("rest", kKey);
        b.begin({{"G01", {0.30}}});
        for (std::size_t k = 1; k < kSatelliteStepWindow; ++k) b.begin({{"G01", small(0.0001, quiet)}});
        EXPECT_TRUE(b.follows("G01"));
        b.begin({{"G01", small(0.0001, quiet)}});
        EXPECT_EQ(b.follows("G01"), !quiet);
        EXPECT_EQ(b.counters().cta_step_move_rested, quiet ? 1 : 0);
        EXPECT_DOUBLE_EQ(b.pinnedAt(), -0.30);
        b.begin({{"G01", {-0.10}}});
        EXPECT_NEAR(b.pinnedAt(), quiet ? -0.20 : -0.206, 1e-12) << "what was added up is dropped with the following";
    }
}

/// A pivot whose clock has jittered all along: its steps are named, but none is large for it, and it is left alone.  A
/// followed pivot that hands its role on leaves its successor unfollowed, and starts afresh when the role comes back.
TEST(ClockStepMove, OnlyALargeStepStartsTheFollowing) {
    Bed b("jitter", kKey);
    const Step named_ordinary{0.15, /*large=*/false, /*named=*/true};
    b.begin({{"G01", named_ordinary}});
    EXPECT_DOUBLE_EQ(b.pinnedAt(), 0.0);
    EXPECT_EQ(b.counters().cta_step_move_ordinary, 1);
    b.begin({{"G01", {0.50}}});
    b.begin({{"G01", small(0.019)}});
    EXPECT_DOUBLE_EQ(b.pinnedAt(), -0.50);
    b.begin({});   // not read this epoch
    EXPECT_EQ(b.counters().cta_step_move_unread, 1);
    b.pin("G02", 0.0);
    b.begin({{"G02", named_ordinary}});
    EXPECT_DOUBLE_EQ(b.pinnedAt(), 0.0) << "the successor has taken no large step";
    EXPECT_FALSE(b.follows("G01"));
    b.pin("G01", 0.0);
    b.begin({{"G01", small(0.002)}});
    EXPECT_DOUBLE_EQ(b.pinnedAt(), 0.0) << "what its first turn left is spent";
    EXPECT_EQ(b.counters().cta_step_move_followed, 1);
}

/// Another satellite: a large step moves its carried value and leaves it held, a named one lets it go besides.
TEST(ClockStepMove, AStepOfACarriedClockMovesItsCarriedValue) {
    Bed b("carried", kKey);
    b.begin({{"G02", {0.5}}, {"G03", {0.03, /*large=*/true, /*named=*/false}}, {"G04", small(0.01)}, {"G31", {2.0}}});
    EXPECT_DOUBLE_EQ(b.value("G02"), 0.5);
    EXPECT_DOUBLE_EQ(b.value("G03"), -0.53);
    EXPECT_DOUBLE_EQ(b.value("G04"), 2.0);
    EXPECT_DOUBLE_EQ(b.pinnedAt(), 0.0);
    EXPECT_EQ(b.counters().cta_step_move_carried, 2);
    EXPECT_EQ(b.counters().cta_step_move_pivot, 0);
    EXPECT_EQ(b.counters().cta_step_move_none, 1) << "G31 is not kept yet";
    EXPECT_EQ(b.fx.ctx().carry.prev_carry.size(), 3u) << "nothing is created for it";
    for (const CarryPrior& cp : b.fx.ctx().carry.prev_carry) {
        EXPECT_EQ(cp.fold.disposition, cp.sat == "G02" ? CarryDisposition::Loose : CarryDisposition::Anchored) << cp.sat;
        EXPECT_EQ(cp.fold.slip_clk, cp.sat == "G02") << cp.sat;
    }
}

TEST(ClockStepMove, OffOrWithoutAStepNothingMoves) {
    {
        Bed b("off", "");
        ASSERT_FALSE(b.fx.ctx().knobs.cta_step_move);
        b.begin({{"G01", {1.25}}, {"G02", {0.5}}});
        EXPECT_DOUBLE_EQ(b.pinnedAt(), 0.0);
        EXPECT_DOUBLE_EQ(b.value("G02"), 1.0);
    }
    {
        Bed b("quiet", kKey);
        ASSERT_TRUE(b.fx.ctx().knobs.cta_step_move);
        b.begin({{"G01", small(0.004)}, {"G02", small(-0.003)}});
        EXPECT_DOUBLE_EQ(b.pinnedAt(), 0.0);
        for (const auto& [sat, v] : b.carried) EXPECT_DOUBLE_EQ(b.value(sat), v) << sat;
    }
}

/// The pivot's step reaches no station state: every carried entry with a term on it (an ambiguity, a zenith delay, a
/// position) builds a row that asks the same of the station at the clocks after the step as before it.
TEST(ClockStepMove, TheStationRowsSayTheSameThroughAStepOfThePivot) {
    // What a row leaves for the station's own state, at the clocks x: y - sum of its shared terms.
    std::map<double, std::vector<double>> left;   // step of G01 -> one value a carried entry
    for (const double step : {0.0, 3.0}) {
        Bed b(step == 0.0 ? "rows_quiet" : "rows_step", kKey);
        net::NetworkEntities& ent = b.fx.ctx().entities;
        const auto carried = [&b] {   // the pivot's term is exact (no variance), G02's has the clock's
            LocalCarry lc{0.4, 1e-4, b.now()};
            lc.coupling = {gnss_test::coupledShared(SharedParamKind::Clock, "G01", "", 0, 0, 'C', 0, -0.7, 0.0, 0.0),
                           gnss_test::coupledShared(SharedParamKind::Clock, "G02", "", 0, 0, 'C', 0, 0.4, 1.0, 1e-4)};
            return lc;
        };
        net::putArc(ent, {0, "G03", "L1C"}, &net::ArcState::amb) = carried();
        net::put(ent.stations, StationId{0}, &net::StationState::zwd) = carried();
        net::put(ent.stations, StationId{1}, &net::StationState::pos).enu[2] = carried();
        std::map<std::string, Step> steps;
        if (step != 0.0) steps["G01"] = Step{step};
        networkCouplingExactPrepare(b.fx.run(), b.begin(steps));
        const CouplingExactEpoch& xe = b.fx.ctx().carry.cxu_epoch;
        ASSERT_EQ(xe.pivot.count('G'), 1u);
        EXPECT_DOUBLE_EQ(xe.pivot.at('G').second, -step);
        const LocalCarry* entries[] = {net::getArc(ent.arcs, net::ArcTuple{0, "G03", "L1C"}, &net::ArcState::amb),
                                       net::get(ent.stations, StationId{0}, &net::StationState::zwd),
                                       &*net::get(ent.stations, StationId{1}, &net::StationState::pos)->enu[2]};
        const std::map<Eigen::Index, double> x{{b.fx.est().clockColumn("G01"), -step},
                                               {b.fx.est().clockColumn("G02"), 1.0},
                                               {b.fx.est().clockColumn("G03"), -0.5},
                                               {b.fx.est().clockColumn("G04"), 2.0}};
        for (const LocalCarry* lc : entries) {
            ASSERT_NE(lc, nullptr);
            EXPECT_DOUBLE_EQ(lc->coupling[0].s_prev, -step);
            EXPECT_DOUBLE_EQ(lc->coupling[1].s_prev, 1.0);
            StationAssembly     slot;
            GlobalVtecShConfig  shc{};
            net::SatSignalTable hist;
            CouplingRowBuilder  cb{b.fx.est(), shc, /*q_clock=*/1e-6, /*q_cb=*/1e-6, /*q_pb=*/1e-6,
                                  /*tu=*/true, /*gauge=*/false, /*reinit=*/false, hist, slot};
            cb.cxu = &xe;
            PendCplRow row;
            double     sigma2 = 0.0;
            ASSERT_TRUE(cb.scalarRowIngredients(0, lc->value_abs, *lc, 2e-4, 30.0, row, sigma2));
            ASSERT_EQ(slot.cxu.rows_exact, 1);
            double y = row.y;
            for (const auto& [column, m] : row.shared) y -= m * x.at(column);
            left[step].push_back(y);
        }
    }
    ASSERT_EQ(left[0.0].size(), 3u);
    for (std::size_t k = 0; k < 3; ++k) EXPECT_NEAR(left[3.0][k], left[0.0][k], 1e-12) << "entry " << k;
}

/// A station that comes back reads every step since it left.  A reading that mostly runs from before an applied step
/// is left; one after an outage of the satellite itself is applied, because nothing was applied meanwhile.
TEST(ClockStepMove, AStepIsAppliedOnce) {
    for (const std::string sat : {"G01", "G02"}) {   // the pivot, and a carried clock
        Bed b("once_" + sat, kKey);
        const auto level = [&] { return sat == "G01" ? b.pinnedAt() : b.value(sat) - b.carried.at(sat); };
        b.begin({{sat, {1.25, true, false, false, /*span_s=*/600.0}}});
        EXPECT_DOUBLE_EQ(level(), -1.25) << "nothing was applied in those ten minutes";
        b.begin({{sat, {1.25, true, false, false, /*span_s=*/60.0}}});
        EXPECT_DOUBLE_EQ(level(), -1.25) << "read again by stations that were away";
        EXPECT_EQ(b.counters().cta_step_move_late, 1);
        b.begin({{sat, {0.75, true, false, false, /*span_s=*/60.005}}});
        EXPECT_DOUBLE_EQ(level(), -2.0) << "it runs from the epoch of the step itself, by station tags 5 ms before it";
    }
}

/// Stations that move together are no clock's step: neither the pivot nor a carried clock moves, followed or not, named
/// or not.  A named clock is let go, as without the key.
TEST(ClockStepMove, AStepItsStationsDoNotBearOutMovesNoClock) {
    Bed b("split", kKey);
    const Step shared_move{0.30, true, false, false, 30.0, /*split=*/true};
    b.begin({{"G01", shared_move}, {"G02", shared_move}, {"G03", {0.30, true, true, false, 30.0, /*split=*/true}}});
    EXPECT_DOUBLE_EQ(b.pinnedAt(), 0.0);
    EXPECT_FALSE(b.follows("G01"));
    for (const auto& [sat, v] : b.carried) EXPECT_DOUBLE_EQ(b.value(sat), v) << sat;
    for (const CarryPrior& cp : b.fx.ctx().carry.prev_carry)
        EXPECT_EQ(cp.fold.disposition, cp.sat == "G03" ? CarryDisposition::Loose : CarryDisposition::Anchored) << cp.sat;
    b.begin({{"G01", {0.50}}});
    b.begin({{"G01", shared_move}});
    EXPECT_DOUBLE_EQ(b.pinnedAt(), -0.50) << "a followed pivot too";
    EXPECT_EQ(b.counters().cta_step_move_split, 4);
}

/// A constellation without a registered clock this epoch keeps the value its pivot stands at, with the key.
TEST(ClockStepMove, TheRecordOfAnAbsentConstellationStays) {
    net::NetworkEntities ent;
    const auto level = [&ent](System sys) {
        return net::get(ent.constellations, sys, &net::ConstellationState::cxu_pivot);
    };
    const auto fill = [&ent] {
        net::put(ent.constellations, System::GPS, &net::ConstellationState::cxu_pivot)     = {"G01", -1.25};
        net::put(ent.constellations, System::Galileo, &net::ConstellationState::cxu_pivot) = {"E02", 0.5};
    };
    fill();
    dropStashedClockPivots(ent.constellations, {"G01", "G02"}, /*keep_absent=*/true);
    EXPECT_EQ(level(System::GPS), nullptr) << "written again by the stash";
    ASSERT_NE(level(System::Galileo), nullptr);
    EXPECT_DOUBLE_EQ(level(System::Galileo)->second, 0.5);
    fill();
    dropStashedClockPivots(ent.constellations, {"G01", "G02"}, /*keep_absent=*/false);
    EXPECT_EQ(level(System::GPS), nullptr);
    EXPECT_EQ(level(System::Galileo), nullptr);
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
        const Eigen::VectorXd x = b.solve(b.begin({{"G01", {3.0}}}), clk);
        EXPECT_NEAR(x(b.fx.est().clockColumn("G01")), -3.0, 1e-12);
        const ClockAnchorCounters& C = b.counters();
        EXPECT_EQ(C.cta_trip_nis + C.cta_trip_abs + C.cta_trip_slip_clk + C.cta_trip_datum, 0);
        EXPECT_EQ(C.cta_marks, 0);
        for (const auto& [sat, v] : b.carried) {
            EXPECT_NEAR(x(b.fx.est().clockColumn(sat)), v, 1e-9) << sat;
            EXPECT_TRUE(b.fx.ctx().carry.clk_anchor.sat.at(sat).anchored) << sat;
        }
    }
    {
        Bed b("epoch_off", "");
        const Eigen::VectorXd x = b.solve(b.begin({{"G01", {3.0}}}), clk);
        EXPECT_DOUBLE_EQ(x(b.fx.est().clockColumn("G01")), 0.0);
        const ClockAnchorCounters& C = b.counters();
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
        NetworkEpoch& e = b.begin({{"G02", {3.0}}});   // G02's clock is at 1.0 - 3.0 = -2.0 now
        NetworkSbasis::Plan p;
        p.clock_pivot = {{"G", "G02"}};
        networkHandoverStransform(b.fx.ctx(), b.L.cfg, quietLog(), b.fx.traces(), b.tag, p, /*datum_changed=*/true,
                                  std::set<char>{'G'}, {"G02", "G03", "G04"}, e.events);
        EXPECT_DOUBLE_EQ(b.value("G02"), 0.0);
        EXPECT_DOUBLE_EQ(b.value("G03"), -0.5 + 2.0);
        EXPECT_DOUBLE_EQ(b.value("G04"), 2.0 + 2.0);
        EXPECT_DOUBLE_EQ(b.value("G01"), outgoing + 2.0);
        EXPECT_EQ(b.counters().cta_step_move_carried, 1);
        EXPECT_EQ(b.fx.ctx().counters.sts_dense_edges, 1);
        EXPECT_EQ(b.fx.ctx().counters.sts_dense_fallback, 0);
    }
}

TEST(ClockStepMove, LoaderDefaultOffAndRefusals) {
    const std::string kBase = kAnchor + kCarry + kExact;
    {
        Loaded L("default", kBase + kSource);
        ASSERT_TRUE(L.ok);
        EXPECT_FALSE(L.cfg.getNetworkConfig().clock_anchor_step_move);
    }
    {
        Loaded L("armed", kBase + kSource + kKey);
        ASSERT_TRUE(L.ok);
        EXPECT_TRUE(L.cfg.getNetworkConfig().clock_anchor_step_move);
    }
    // the steps are read from the detectors, whatever the slip test does with them
    for (const char* form : {"false", "true", "\"satellite\""})
        EXPECT_TRUE(Loaded("centre", kBase + "    \"cycle_slip\": { \"if_phase_td\": true, \"if_phase_td_sat_centre\": "
                                         + form + " },\n" + kKey).ok) << form;
    // Each refusal is the key's own: the same configuration loads without it.
    const auto refused = [](const std::string& tag, const std::string& lines) {
        return Loaded(tag + "_control", lines).ok && !Loaded(tag, lines + kKey).ok;
    };
    EXPECT_TRUE(refused("no_anchor", kCarry + kExact + kSource)) << "no clock is held";
    EXPECT_TRUE(refused("no_exact", kAnchor + kCarry + kSource)) << "the pinned value is kept nowhere";
    EXPECT_TRUE(refused("no_source", kBase)) << "no detector reads a step";
    EXPECT_TRUE(refused("clock_model", kBase + kSource + "    \"clock_model\": true,\n")) << "the anchor is disarmed";
    EXPECT_TRUE(refused("brdc_rts", kBase + kSource + "    \"apriori_source\": \"brdc_rts\",\n"))
        << "the re-level at a record change answers the same step";
    EXPECT_TRUE(refused("before_rows", kBase + kSource
                                           + "    \"scoped_handover_response\": true,\n"
                                             "    \"handover_stransform\": true,\n"
                                             "    \"handover_stransform_before_rows\": true,\n"));
    EXPECT_TRUE(refused("pb_hold", kBase + kSource + "    \"emit_pb_hold\": true,\n"));
    EXPECT_TRUE(refused("snapshot", kBase + kSource
                                        + "    \"state_snapshot_path\": \"clock_step_move_snapshot.txt\",\n"));
    // The tracked clock needs a posture of its own to load, so its refusal is read by its text.
    const TestSupport::LoadedConfig track = TestSupport::loadNetworkConfigCapturing(
        "step_move_track", kBase + kKey
                               + "    \"cycle_slip\": { \"if_phase_td\": true, \"if_phase_td_sat_centre\": true },\n"
                                 "    \"apriori_source\": \"sp3_brdc_clock\",\n"
                                 "    \"apriori_clock_track\": true,\n");
    EXPECT_FALSE(track.ok);
    EXPECT_TRUE(TestSupport::contains(track.text, "clock_anchor_step_move is refused with network.apriori_clock_track"))
        << track.text;
}
