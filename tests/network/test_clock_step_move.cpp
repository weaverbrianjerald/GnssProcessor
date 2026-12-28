/**
 * @file test_clock_step_move.cpp
 * @brief A measured satellite clock step applied to the clock itself (network/solve/ClockStepMove.hpp).
 *
 * A step is in the sense of the measured range and a clock enters the range with -1, so every reference
 * to a stepped clock moves by minus the step.
 *
 * Covered:
 *   - a large step of the pivot moves the value it is pinned at and its own baseline, and nothing of
 *     another satellite;
 *   - from then on its ordinary steps are added up, and the value moves when their sum is more than their noise
 *     added up; after ten epochs without a large step the following ends: a clock that stepped once keeps the
 *     value of its step, one that went on moving is left at the middle of its last ten levels; readings that
 *     lean to one side for hours are not added up into the value;
 *   - the level before the step is the middle of the ten epochs before it, not the last one;
 *   - a pivot that has taken no large step is not touched, whatever the slip layer names; a satellite that
 *     takes over starts unfollowed, and so does the first one when the role comes back to it; two
 *     constellations are followed apart;
 *   - another satellite's large step moves its carried value when the slip layer names it, by the reading and not by
 *     the pool's size, and the clock is let go; one that is named but not large lets it go only, one that is large and
 *     not named does nothing; a satellite whose clock is not kept yet is counted and nothing is created for it;
 *   - a step that its stations do not bear out moves no clock;
 *   - without a step, and in a run that does not apply the steps, nothing moves;
 *   - each move writes an event row, and the emission is told the clock's own steps behind each move since its last one,
 *     and none that was read late;
 *   - a step of the pivot reaches the terms on it of every carried station state (ambiguity, zenith
 *     delay, position), and the row each of them builds says the same of the station before and after;
 *   - the recorded pinned value of a constellation that is absent for an epoch stays;
 *   - the datum plan pins a standing pivot at its moved value, a satellite that takes over at 0, and no
 *     other pin changes;
 *   - an epoch in which the pivot steps by 3 m: the held clocks stay held, exact, untripped and unmarked,
 *     and the pivot takes the step; the control, a run that does not apply the steps, leaves them metres
 *     off with no test tripped, which is the gap this closes;
 *   - a change of pivot in the epoch in which the incoming satellite steps, and one after the outgoing
 *     pivot has stepped: every clock lands at its level against the new pivot;
 *   - where the steps are applied: with an anchor whose steps can be read and whose moved value can be kept, and
 *     not without held clocks, the exact coupling update or the detectors, nor with a setting that answers
 *     the same step or would lose the moved value.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "math/TimeUtils.hpp"
#include "network/carry/Coupling.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/emit/SolPrep.hpp"
#include "network/slip/SatelliteStep.hpp"
#include "network/solve/ClockAnchor.hpp"
#include "network/solve/ClockStepMove.hpp"
#include "network/solve/Estimator.hpp"
#include "network/solve/HandoverStransform.hpp"
#include "network/solve/Sbasis.hpp"
#include "network/state/CarryDisposition.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "products/NetworkProductEmitter.hpp"
#include "ConfigLoadCapture.hpp"
#include "../support/CarriedTerms.hpp"
#include "../support/NetworkTestRun.hpp"
#include "../support/TestTempDir.hpp"   // per-process, per-test scratch directory

#include <Eigen/Dense>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <tuple>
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
/// Keeps the answer out and changes nothing else here: a snapshot without its station memory has no place for a pivot's moved value.
const std::string kOff = "    \"state_snapshot_path\": \"clock_step_move_snapshot.txt\",\n";

/// A loaded network configuration with the given lines in its network section.
struct Loaded {
    LogManager log;
    GnssConfig cfg;
    fs::path   path;
    bool       ok{false};
    Loaded(const std::string& tag, const std::string& network_extra, bool accumulate = false) {   // the wind-up, for a snapshot's station memory
        path = gnss_test::tempDir() / ("clock_step_move_" + tag + ".json");
        {
            std::ofstream f(path);
            f << "{\n"
                 "  \"processing\": { \"mode\": \"ppp-rtk-network\", \"active_systems\": [ \"GPS\", \"Galileo\" ],\n"
                 "    \"signal_priorities\": { \"GPS\": \"WC\", \"Galileo\": \"CQX\" } },\n"
                 "  \"estimation\": { \"estimate_ifb\": true, \"accumulate_phase_windup\": " << (accumulate ? "true" : "false") << " },\n"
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

constexpr double kBar = 0.01;   ///< What a single reading of the one pivot has to exceed to be more than its noise (m).

/// A noise that makes kBar the bar of a 30 s epoch with one pivot.
ClockStepNoise barNoise() {
    ClockStepNoise unit{1.0, 10.0};
    unit.size_m = kBar / clockStepBar(unit, clockStepLevel(30.0, 1));
    return unit;
}

/// One satellite's step in an epoch, as the slip scan reads it.
struct Step {
    double                m{0.0};           ///< The step in the sense of the range.
    bool                  large{true};      ///< Beyond its own noise.
    bool                  split{false};     ///< Not borne out by its stations.
    std::optional<double> named{};          ///< A rule of the slip layer names it, with this size.
    bool                  late{false};      ///< Read from the epoch before the last one, after an outage.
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

    explicit Bed(const std::string& name, const std::string& extra = "")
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
    bool follows(const std::string& sat, System sys = System::GPS) {
        const net::PivotLevel* l = net::get(fx.ctx().entities.constellations, sys, &net::ConstellationState::pivot_level);
        return l != nullptr && l->sat == sat && l->followed;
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
            e.events.slip.sat_step_seen[sat] = {s.m, s.large && !s.split, s.split, now() - (s.late ? 60.0 : 30.0), barNoise()};
            if (s.named) e.events.slip.sat_clock_step[sat] = *s.named;
        }
        clockAnchorBeginEpoch(fx.ctx());
        for (const auto& [sat, value] : carried) {   // the anchor's clocks were folded in the epoch before
            ClockAnchorSat& st = fx.ctx().carry.clk_anchor.sat[sat];
            st.t_last = std::max(st.t_last, now() - 30.0);
        }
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

/// An ordinary step, which the pooled rule may name all the same.
Step small(double m, std::optional<double> named = {}) { return {m, false, false, named}; }
/// A large step that the slip layer names.
Step event(double m) { return {m, true, false, m}; }

}  // namespace

/// The pivot: its pinned value and its own baseline move by minus the step, and no other satellite moves.
TEST(ClockStepMove, ALargeStepOfThePivotMovesThePinnedValueAndNothingElse) {
    Bed b("pivot");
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

/// A followed pivot's small readings are added up beside its value, which moves by all of it when their sum is more than
/// their noise added up: here 1 cm a reading, so 1 cm for one, 2 cm for four.
TEST(ClockStepMove, SmallStepsAreAddedUpToTheirNoise) {
    Bed b("band");
    b.begin({{"G01", {0.30}}});
    EXPECT_DOUBLE_EQ(b.pinnedAt(), -0.30);
    for (const double mm : {3.0, -4.0, 5.0, 8.0, 7.0}) {   // 19 mm in five readings, whose noise allows 22
        b.begin({{"G01", small(mm / 1000.0)}});
        EXPECT_DOUBLE_EQ(b.pinnedAt(), -0.30);
    }
    b.begin({{"G01", small(0.006)}});   // 25 mm in six, which allow 24.5
    EXPECT_NEAR(b.pinnedAt(), -0.325, 1e-12);
    b.begin({{"G01", small(0.009)}});
    EXPECT_NEAR(b.pinnedAt(), -0.325, 1e-12) << "counted from the last move";
    EXPECT_EQ(b.counters().cta_step_move_pivot, 2);
}

/// A clock that stepped once has settled after ten epochs, at the value its step gave it.  From then on its readings,
/// which lean to one side with the stations' wet delays, do not reach the value: here 0.3 mm an epoch, 18 cm in five
/// hours.  A later step starts from the middle of the ten levels before it.
TEST(ClockStepMove, AStepOnceIsFollowedForTenEpochsAndTheLeanOfTheReadingsIsNot) {
    Bed b("settle");
    b.begin({{"G01", {0.30}}});
    for (int k = 0; k < 9; ++k) b.begin({{"G01", small(0.0003)}});
    EXPECT_TRUE(b.follows("G01"));
    b.begin({{"G01", small(0.0003)}});
    EXPECT_FALSE(b.follows("G01"));
    EXPECT_EQ(b.counters().cta_step_move_settled, 1);
    EXPECT_DOUBLE_EQ(b.pinnedAt(), -0.30);
    for (int k = 0; k < 600; ++k) b.begin({{"G01", small(0.0003)}});
    EXPECT_DOUBLE_EQ(b.pinnedAt(), -0.30);
    b.begin({{"G01", {-0.10}}});
    EXPECT_NEAR(b.pinnedAt(), -0.30 + 0.10 - 0.00135, 1e-9) << "the last ten levels end 1.35 mm over their middle";
    EXPECT_EQ(b.counters().cta_step_move_pivot, 2);
}

/// A clock that turns restless: every step moves the value while the large ones last, and it is left at the middle of
/// its last ten levels.  A second large step inside the ten epochs starts them again.
TEST(ClockStepMove, ARestlessClockIsLeftAtTheMiddleOfItsLevel) {
    Bed b("restless");
    for (const double m : {0.10, -0.10, 0.10}) b.begin({{"G01", {m}}});
    EXPECT_NEAR(b.pinnedAt(), -0.10, 1e-12);
    for (int k = 0; k < 5; ++k) b.begin({{"G01", small(k % 2 ? 0.10 : -0.10)}});
    EXPECT_NEAR(b.pinnedAt(), 0.0, 1e-12) << "followed at every epoch, the ordinary steps included";
    b.begin({{"G01", {0.10}}});   // large once more
    for (int k = 0; k < 9; ++k) b.begin({{"G01", small(k % 2 ? 0.10 : -0.10)}});
    EXPECT_TRUE(b.follows("G01")) << "nine epochs since";
    b.begin({{"G01", small(0.10)}});
    EXPECT_FALSE(b.follows("G01"));
    EXPECT_NEAR(b.pinnedAt(), -0.05, 1e-12);
    EXPECT_EQ(b.counters().cta_step_move_followed, 1);
}

/// A pivot that jittered, unfollowed, by 6 cm up and down: its step is measured from the middle of the jitter.
TEST(ClockStepMove, TheLevelBeforeAStepIsTheMiddleOfTheTenEpochsBefore) {
    Bed b("before");
    for (int k = 0; k < 11; ++k) b.begin({{"G01", small(k % 2 ? -0.06 : 0.06)}});   // ends at the top
    EXPECT_DOUBLE_EQ(b.pinnedAt(), 0.0);
    b.begin({{"G01", {0.50}}});
    EXPECT_NEAR(b.pinnedAt(), -0.53, 1e-12);
}

/// A pivot whose clock has jittered all along: its steps are named, but none is large for it, and it is left alone.  A
/// followed pivot that hands its role on leaves its successor unfollowed, and starts afresh when the role comes back.
TEST(ClockStepMove, OnlyALargeStepStartsTheFollowing) {
    Bed b("jitter");
    const Step named_ordinary = small(0.15, 0.15);
    b.begin({{"G01", named_ordinary}});
    EXPECT_DOUBLE_EQ(b.pinnedAt(), 0.0);
    EXPECT_EQ(b.counters().cta_step_move_ordinary, 1);
    b.begin({{"G01", {0.50}}});
    b.begin({{"G01", small(0.009)}});
    EXPECT_NEAR(b.pinnedAt(), -0.575, 1e-12) << "from the middle of the two levels before it";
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

/// G02 takes the role, and the other clocks are let go for the change (or not, by network.clock_anchor_datum_keep).  While
/// they are loose they take what G02 does, so its step that is read late, over an epoch in which they were, is left and counted.
/// What decides is whether they were loose, not the key: the keep can be refused.
TEST(ClockStepMove, AStepReadLateIsLeftWhereTheOtherClocksWereLoose) {
    for (const bool keep : {false, true}) {
        Bed b(keep ? "late_kept" : "late_loose", keep ? "    \"clock_anchor_datum_keep\": true,\n" : "");
        const Step late{0.30, true, false, {}, /*late=*/true};   // it runs over the epoch before this one
        const auto next = [&](bool held, const std::map<std::string, Step>& steps) {   // the anchor's state after the last epoch
            for (const auto& [sat, value] : b.carried) {
                b.fx.ctx().carry.clk_anchor.sat[sat].anchored = held;
            }
            b.begin(steps);
        };
        next(true, {{"G01", small(0.0)}, {"G02", small(0.0)}});
        b.pin("G02", 0.0);
        next(true, {});
        next(true, {{"G02", late}});
        EXPECT_NEAR(b.pinnedAt(), -0.30, 1e-12) << "held all along";
        next(false, {{"G02", small(0.0)}});
        next(false, {});
        next(false, {{"G02", late}});
        EXPECT_NEAR(b.pinnedAt(), -0.30, 1e-12) << "loose in the epoch it runs over";
        EXPECT_EQ(b.counters().cta_step_move_loose, 1);
        next(true, {});
        next(true, {{"G02", late}});
        EXPECT_NEAR(b.pinnedAt(), -0.60, 1e-12) << "held again since the epoch it runs from, the first one of them";
        EXPECT_EQ(b.counters().cta_step_move_loose, 1);
        EXPECT_EQ(b.counters().cta_step_move_late, 2);
        EXPECT_EQ(b.counters().cta_step_move_late_quiet, 0);
    }
}

/// The first epochs of a new pivot, the clocks loose, in which it is not read: they count as well, across the change of role.
TEST(ClockStepMove, TheLooseEpochsOfAnEarlierTurnCountToo) {
    Bed b("late_turns");
    const auto loose = [&](const std::map<std::string, Step>& steps) {
        for (const auto& [sat, value] : b.carried) b.fx.ctx().carry.clk_anchor.sat[sat].anchored = false;
        b.begin(steps);
    };
    b.pin("G02", 0.0);
    loose({{"G04", small(0.0)}});
    loose({});
    b.pin("G04", 0.0);
    for (const auto& [sat, value] : b.carried) b.fx.ctx().carry.clk_anchor.sat[sat].anchored = true;
    b.begin({{"G04", {0.30, true, false, {}, /*late=*/true}}});
    EXPECT_EQ(b.pinnedAt(), 0.0);
    EXPECT_EQ(b.counters().cta_step_move_loose, 1);
}

TEST(ClockStepMove, TwoConstellationsAreFollowedApart) {
    Bed b("two");
    net::put(b.fx.ctx().entities.constellations, System::Galileo, &net::ConstellationState::cxu_pivot) = {"E02", 0.0};
    b.begin({{"G01", {0.50}}, {"E02", small(0.001)}});
    EXPECT_TRUE(b.follows("G01"));
    EXPECT_FALSE(b.follows("E02", System::Galileo));
    b.begin({{"G01", small(0.001)}, {"E02", {-0.20}}});
    EXPECT_DOUBLE_EQ(b.pinnedAt(), -0.50);
    EXPECT_NEAR(net::get(b.fx.ctx().entities.constellations, System::Galileo, &net::ConstellationState::cxu_pivot)->second,
                0.20, 1.1e-3);
    EXPECT_EQ(b.counters().cta_step_move_followed, 2);
}

/// Another satellite: a large step that is named moves its carried value, by the reading and not by the pool's size, and
/// the clock is let go.  One that is named and not large for it lets it go only; one that nothing names is left (G04).
TEST(ClockStepMove, AStepOfACarriedClockMovesItsCarriedValueAndLetsItGo) {
    Bed b("carried");
    b.begin({{"G02", {0.5, true, false, 0.47}}, {"G03", small(0.15, 0.15)}, {"G04", {0.05}}, {"G31", event(2.0)}});
    EXPECT_DOUBLE_EQ(b.value("G02"), 0.5);
    EXPECT_DOUBLE_EQ(b.value("G03"), -0.5);
    EXPECT_DOUBLE_EQ(b.value("G04"), 2.0);
    EXPECT_DOUBLE_EQ(b.pinnedAt(), 0.0);
    EXPECT_EQ(b.counters().cta_step_move_carried, 1);
    EXPECT_EQ(b.counters().cta_step_move_pivot, 0);
    EXPECT_EQ(b.counters().cta_step_move_none, 1) << "G31 is not kept yet";
    EXPECT_DOUBLE_EQ(b.counters().cta_step_move_max_m, 0.5);
    EXPECT_EQ(b.fx.ctx().carry.prev_carry.size(), 3u) << "nothing is created for it";
    for (const CarryPrior& cp : b.fx.ctx().carry.prev_carry)
        EXPECT_EQ(cp.fold.disposition, cp.sat == "G04" ? CarryDisposition::Anchored : CarryDisposition::Loose) << cp.sat;
}

/// The mark that a released clock gets on the wire would step the satellite's phases: none is written for a clock that was
/// moved by the step it is let go for, and one is for a clock that is let go only or moved by a step read late.
TEST(ClockStepMove, AMovedClockIsLetGoWithoutAMark) {
    const Step late{0.5, true, false, 0.5, /*late=*/true};
    for (const auto& [what, step, marks] : {std::tuple{"moved", event(0.5), 0}, std::tuple{"named", small(0.15, 0.15), 1},
                                            std::tuple{"late", late, 1}}) {
        Bed b(std::string("mark_") + what);
        b.begin({});
        const NetworkEpoch& e = b.begin({{"G02", step}});
        b.solve(e, {0.0, 1.0 - step.m, -0.5, 2.0});
        EXPECT_EQ(b.counters().cta_trip_slip_clk, 1) << what;
        EXPECT_FALSE(b.fx.ctx().carry.clk_anchor.sat.at("G02").anchored) << what;
        EXPECT_EQ(b.counters().cta_marks, marks) << what;
    }
}

/// The emission is told the steps a clock's value has moved by since the last one, an epoch that was not emitted
/// included, once.  It is the clock's own steps, what the users' phases did too, and not the move of the pinned value;
/// while the value stands nothing is told, and nothing of a step that was read late.
TEST(ClockStepMove, TheEmissionIsToldTheClocksOwnSteps) {
    Bed b("emission", "    \"clock_anchor_datum_keep\": true,\n");
    b.fx.setup().emitter.emplace(0.05, /*emit_clock_disc=*/true);
    const auto told = [&b](NetworkEpoch& e) {
        e.solve.x_s = Eigen::VectorXd::Zero(b.fx.est().numShared());
        std::map<std::string, double> m;
        for (const auto& s : networkSolPrep(b.fx.run(), e, e.events).sol.sats) m[s.sat] = s.record_step_m;
        return m;
    };
    b.begin({{"G01", {1.25}}, {"G02", event(0.5)}});   // not emitted
    EXPECT_EQ(told(b.begin({{"G02", event(0.25)}})),
              (std::map<std::string, double>{{"G01", -1.25}, {"G02", -0.75}, {"G03", 0.0}, {"G04", 0.0}}));
    EXPECT_EQ(told(b.begin({})), (std::map<std::string, double>{{"G01", 0.0}, {"G02", 0.0}, {"G03", 0.0}, {"G04", 0.0}}));
    // a followed pivot's small steps: told when the value moves, all of them
    EXPECT_DOUBLE_EQ(told(b.begin({{"G01", small(0.009)}})).at("G01"), 0.0);
    EXPECT_DOUBLE_EQ(b.pinnedAt(), -1.25);
    EXPECT_NEAR(told(b.begin({{"G01", small(0.008)}})).at("G01"), -0.017, 1e-12);
    EXPECT_NEAR(b.pinnedAt(), -1.267, 1e-12);
    // read late: the values move, and nothing is told
    EXPECT_EQ(told(b.begin({{"G01", {0.30, true, false, {}, /*late=*/true}}, {"G02", {0.30, true, false, 0.30, /*late=*/true}}})),
              (std::map<std::string, double>{{"G01", 0.0}, {"G02", 0.0}, {"G03", 0.0}, {"G04", 0.0}}));
    EXPECT_NEAR(b.pinnedAt(), -1.567, 1e-12);
    EXPECT_EQ(b.counters().cta_step_move_carried, 3);

    Bed c("emission_jitter");
    c.fx.setup().emitter.emplace(0.05, /*emit_clock_disc=*/true);
    c.begin({{"G01", small(0.06)}});
    NetworkEpoch& e = c.begin({{"G01", {0.50}}});
    e.solve.x_s = Eigen::VectorXd::Zero(c.fx.est().numShared());
    EXPECT_NEAR(c.pinnedAt(), -0.53, 1e-12) << "from the middle of its level";
    for (const auto& s : networkSolPrep(c.fx.run(), e, e.events).sol.sats)
        EXPECT_DOUBLE_EQ(s.record_step_m, s.sat == "G01" ? -0.50 : 0.0) << s.sat;
}

TEST(ClockStepMove, WithoutAStepOrWhereStepsAreNotAppliedNothingMoves) {
    {
        Bed b("off", kOff);
        ASSERT_FALSE(b.fx.ctx().knobs.cta_step_move);
        b.begin({{"G01", {1.25}}, {"G02", {0.5}}});
        EXPECT_DOUBLE_EQ(b.pinnedAt(), 0.0);
        EXPECT_DOUBLE_EQ(b.value("G02"), 1.0);
    }
    {
        Bed b("quiet");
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
        Bed b(step == 0.0 ? "rows_quiet" : "rows_step");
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

/// Stations that move together are no clock's step: neither the pivot nor a carried clock moves, followed or not, named
/// or not.  A named clock is let go.
TEST(ClockStepMove, AStepItsStationsDoNotBearOutMovesNoClock) {
    Bed b("split");
    const Step shared_move{0.30, true, /*split=*/true};
    b.begin({{"G01", shared_move}, {"G02", shared_move}, {"G03", {0.30, true, /*split=*/true, 0.30}}});   // G03 is named
    EXPECT_DOUBLE_EQ(b.pinnedAt(), 0.0);
    EXPECT_FALSE(b.follows("G01"));
    for (const auto& [sat, v] : b.carried) EXPECT_DOUBLE_EQ(b.value(sat), v) << sat;
    for (const CarryPrior& cp : b.fx.ctx().carry.prev_carry)
        EXPECT_EQ(cp.fold.disposition, cp.sat == "G03" ? CarryDisposition::Loose : CarryDisposition::Anchored) << cp.sat;
    b.begin({{"G01", {0.50}}});
    b.begin({{"G01", shared_move}});
    EXPECT_DOUBLE_EQ(b.pinnedAt(), -0.50) << "a followed pivot too";
    EXPECT_EQ(b.counters().cta_step_move_split, 3);
}

/// One event row a move, a step left out and the end of a following.
TEST(ClockStepMove, EachAnswerWritesItsEventRow) {
    Bed b("rows");
    const fs::path p = gnss_test::tempDir() / "clock_step_move_events.csv";
    b.fx.traces().events_trace.open(p);
    b.begin({{"G01", {0.50}}, {"G02", event(0.25)}, {"G03", {0.30, true, /*split=*/true, 0.30}}, {"G31", event(2.0)}});
    for (int k = 0; k < 10; ++k) b.begin({{"G01", small(0.0)}});
    b.fx.traces().events_trace.close();
    std::ifstream f(p);
    std::map<std::string, int> rows;   // satellite and action
    for (std::string line; std::getline(f, line);)
        for (const char* sat : {"G01", "G02", "G03", "G31"})
            for (const char* action : {"follow", "move", "skip", "settle"})
                rows[std::string(sat) + " " + action] += line.find(std::string("cta_step_move,") + sat) != std::string::npos
                                                         && line.find(std::string(",") + action + ",") != std::string::npos;
    EXPECT_EQ(rows["G01 follow"], 1);
    EXPECT_EQ(rows["G01 settle"], 1);
    EXPECT_EQ(rows["G01 move"], 0);
    EXPECT_EQ(rows["G02 move"], 1);
    EXPECT_EQ(rows["G03 skip"], 1);
    EXPECT_EQ(rows["G31 skip"], 1);
}

/// A constellation without a registered clock this epoch keeps the value its pivot stands at when that is another than 0; a
/// record at 0 goes, as in a run that does not apply steps.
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
    net::put(ent.constellations, System::Galileo, &net::ConstellationState::cxu_pivot) = {"E02", 0.0};
    dropStashedClockPivots(ent.constellations, {"G01", "G02"}, /*keep_absent=*/true);
    EXPECT_EQ(level(System::Galileo), nullptr);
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

/// The pivot's clock steps by 3 m in the range.  The held clocks stay where they are and fit the data
/// exactly, and the pivot takes the step.  Where the steps are not applied they are metres off, and no
/// test says so: what a constellation has in common is taken out before a clock is judged.
TEST(ClockStepMove, HeldClocksStayHeldAndExactThroughAStepOfThePivot) {
    const std::vector<double> clk{-3.0, 1.0, -0.5, 2.0};   // after the step, G01 to G04
    {
        Bed b("epoch_on");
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
        Bed b("epoch_off", kOff);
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
        Bed b("handover");
        b.pin("G01", outgoing);
        NetworkEpoch& e = b.begin({{"G02", event(3.0)}});   // G02's clock is at 1.0 - 3.0 = -2.0 now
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

/// The answer has no key of its own: it is at work with held clocks whose steps can be read and whose moved value can be
/// kept, unless something else answers the same step or would lose the value.
TEST(ClockStepMove, WhereTheMeasuredStepsAreApplied) {
    const std::string kBase = kAnchor + kCarry + kExact;
    const auto off = [](const std::string& tag, const std::string& lines, bool accumulate = false) -> std::string {
        const Loaded L(tag, lines, accumulate);
        EXPECT_TRUE(L.ok) << tag;
        const char* const why = clockStepMoveOffReason(L.cfg);
        EXPECT_EQ(NetworkRunContext(L.cfg, L.cfg.getNetworkConfig()).knobs.cta_step_move, why == nullptr) << tag;
        return why == nullptr ? std::string{} : why;
    };
    EXPECT_EQ(off("applied", kBase + kSource), "");
    // the steps are read from the detectors, whatever the slip test does with them
    for (const char* form : {"\"if_phase_td_reseed_on_flag\": true", "\"if_phase_td_sat_centre\": true",
                             "\"if_phase_td_sat_centre\": \"satellite\""})
        EXPECT_EQ(off("form", kBase + "    \"cycle_slip\": { \"if_phase_td\": true, " + form + " },\n"), "") << form;

    using TestSupport::contains;
    EXPECT_TRUE(contains(off("no_anchor", kCarry + kExact + kSource), "network.clock_temporal_anchor"));
    EXPECT_TRUE(contains(off("clock_model", kBase + kSource + "    \"clock_model\": true,\n"), "network.clock_model"));
    EXPECT_TRUE(contains(off("no_exact", kAnchor + kCarry + kSource), "network.carry_coupling_exact_update"));
    EXPECT_TRUE(contains(off("no_source", kBase), "network.cycle_slip.if_phase_td"));
    EXPECT_TRUE(contains(off("erased", kBase + "    \"cycle_slip\": { \"if_phase_td\": true },\n"), "erases the gradients"));
    EXPECT_TRUE(contains(off("brdc_rts", kBase + kSource + "    \"apriori_source\": \"brdc_rts\",\n"), "brdc_rts"));
    EXPECT_TRUE(contains(off("before_rows", kBase + kSource
                                                + "    \"scoped_handover_response\": true,\n"
                                                  "    \"handover_stransform\": true,\n"
                                                  "    \"handover_stransform_before_rows\": true,\n"),
                         "network.handover_stransform_before_rows"));
    EXPECT_TRUE(contains(off("pb_hold", kBase + kSource + "    \"emit_pb_hold\": true,\n"), "network.emit_pb_hold"));
    // A run that saves its state keeps a moved pivot's value in the state's station memory, so without that part it moves none.
    EXPECT_TRUE(contains(off("snapshot", kBase + kSource + kOff), "network.state_snapshot_station_memory_capture"));
    EXPECT_EQ(off("snapshot_whole", kBase + kSource + kOff + "    \"state_snapshot_station_memory_capture\": true,\n", true), "");
    EXPECT_TRUE(contains(off("track", kBase
                                          + "    \"cycle_slip\": { \"if_phase_td\": true, \"if_phase_td_sat_centre\": true },\n"
                                            "    \"apriori_source\": \"sp3_brdc_clock\",\n"
                                            "    \"emit_pb_hold\": true, \"emit_pb_hold_phase_clock\": true,\n"
                                            "    \"apriori_clock_track_phase_clock_hold\": true,\n"
                                            "    \"apriori_clock_track\": true,\n"),
                         "network.apriori_clock_track"));
}
