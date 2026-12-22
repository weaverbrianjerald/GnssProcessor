/**
 * @file test_clock_anchor_stop.cpp
 * @brief The clock anchor after a stop of the whole network whose held integers are tested
 *        (`network.ring_fix.network_stop_test_level`): which clocks the stop alone let go, and how long they wait.
 *
 * Covered:
 *   - `ringFixStopReleasedClock`: the time the satellite itself was away, before and after the stop, against the anchor's
 *     bound; no stop, no test, a test that could not be made;
 *   - a clock the stop let go is held again after one in-band epoch, and folds anchored in the next one;
 *   - one seen again an epoch later is one of them; one that had been away before the stop is not;
 *   - without an answered stop the wait is the configured one;
 *   - a clock let go by its own step keeps its wait, after the stop and at its first epoch back;
 *   - one that fails its first test after the stop waits like any other.
 *
 * The fixture is the toy network of test_clock_anchor_slip_clk.cpp: rows are (station, satellite) pairs of a clock-only
 * observable y = clock + receiver clock.  The configured wait is 3 epochs, the anchor's bound 120 s.
 */

#include <gtest/gtest.h>

#include "network/state/RunContext.hpp"
#include "network/driver/Epoch.hpp"   // EpochEvents
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "network/solve/ClockAnchor.hpp"
#include "network/ar/RingFix.hpp"      // NetworkRingFix::stop
#include "network/ar/RingFixStop.hpp"  // ringFixStopReleasedClock
#include "network/state/CarryDisposition.hpp"
#include "network/solve/Estimator.hpp"
#include "logging/LogManager.hpp"
#include "network/diag/RunTraces.hpp"
#include "math/TimeUtils.hpp"

#include <spdlog/spdlog.h>
#include <spdlog/sinks/null_sink.h>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>
#include "../support/TestTempDir.hpp"   // per-process, per-test scratch directory

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

fs::path writeTempConfig(const std::string& tag, const std::string& network_extra) {
    const std::string body = std::string("{\n") +
        "  \"processing\": {\n"
        "    \"mode\": \"ppp-rtk-network\",\n"
        "    \"active_systems\": [ \"GPS\" ],\n"
        "    \"signal_priorities\": { \"GPS\": \"WC\" }\n"
        "  },\n"
        "  \"estimation\": {\n"
        "    \"estimate_ifb\": true\n"
        "  },\n"
        "  \"filter\": {\n"
        "    \"process_noise\": {\n"
        "      \"sat_clock_q\": 1e-3\n"
        "    }\n"
        "  },\n"
        "  \"network\": {\n"
        "    \"clock_datum_station\": \"AAAA\",\n"
        + network_extra +
        "    \"stations\": [\n"
        "      { \"name\": \"AAAA\", \"position_ecef\": [ -2493304.99, -4655214.79, 3565497.67 ] },\n"
        "      { \"name\": \"BBBB\", \"position_ecef\": [ -2281621.75, -1453585.08, 5756964.89 ] }\n"
        "    ]\n"
        "  }\n"
        "}\n";
    const fs::path p = gnss_test::tempDir() / ("cta_stop_cfg_" + tag + ".json");
    std::ofstream f(p);
    f << body;
    return p;
}

/// A loaded GnssConfig, so a NetworkRunContext carries the knob snapshot a real run would take.
struct Loaded {
    LogManager log;
    GnssConfig cfg;
    fs::path   path;
    explicit Loaded(const std::string& tag, const std::string& extra) {
        path = writeTempConfig(tag, extra);
        EXPECT_TRUE(cfg.loadFromJson(path, log));
    }
    ~Loaded() { std::error_code ec; fs::remove(path, ec); }
};

const char* const kArmed =
    "    \"clock_temporal_anchor\": true,\n"
    "    \"clock_anchor_q\": 1e-5,\n"
    "    \"clock_anchor_var_floor_m2\": 1e-6,\n"
    "    \"clock_anchor_max_gap_s\": 120.0,\n"
    "    \"clock_anchor_k\": 6.0,\n"
    "    \"clock_anchor_abs_m\": 2.0,\n"
    "    \"clock_anchor_sigma_floor_m\": 0.02,\n"
    "    \"clock_anchor_recouple_epochs\": 3,\n";

struct ToyNet {
    int R = 5, S = 4;
    std::vector<std::string> sats{"G01", "G02", "G03", "G04"};
    std::vector<double> rx{0.7, -1.3, 0.2, 2.1, -0.4};
};

/// Register the shared layout, add every station, and solve.
Eigen::VectorXd solveEpoch(NetworkEstimator& est, const ToyNet& t,
                           const std::vector<double>& sat_clk,
                           const NetworkEstimator::Datum& datum,
                           const std::vector<NetworkEstimator::SharedPrior>& priors) {
    est.beginEpoch();
    for (int r = 0; r < t.R; ++r) {
        Eigen::MatrixXd A_s = Eigen::MatrixXd::Zero(t.S, t.S);
        Eigen::MatrixXd A_r = Eigen::MatrixXd::Zero(t.S, 1);
        Eigen::VectorXd w(t.S), y(t.S);
        for (int s = 0; s < t.S; ++s) {
            A_s(s, s) = 1.0;
            A_r(s, 0) = 1.0;
            w(s)      = 100.0;
            y(s)      = sat_clk[static_cast<std::size_t>(s)] + t.rx[static_cast<std::size_t>(r)];
        }
        est.addStation(A_s, A_r, w, y);
    }
    if (!priors.empty()) est.addSharedPrior(priors);
    return est.solve(datum);
}

std::shared_ptr<spdlog::logger> nullLogger() {
    static auto sink = std::make_shared<spdlog::sinks::null_sink_mt>();
    return std::make_shared<spdlog::logger>("cta_stop_test", sink);
}

/// One guarded epoch of the toy network, carried values folded for `carried`, the guard run
/// with `events`.
struct GuardRun {
    Eigen::VectorXd x;
    EpochWorkspace  ws;
};

GuardRun guardedEpoch(NetworkRunContext& ctx, const GnssConfig& cfg, NetworkRunTraces& traces,
                      NetworkEstimator& est, const ToyNet& t, const std::vector<double>& sat_clk,
                      const NetworkSbasis::Plan& plan,
                      const std::map<std::string, double>& carried, double now_s, double dt,
                      const EpochEvents& events, const std::set<std::string>& fold_slip) {
    GuardRun out;
    clockAnchorBeginEpoch(ctx);
    std::vector<NetworkEstimator::SharedPrior> priors;
    for (const auto& [sat, value] : carried) {
        // The fold as the border fold makes it: the decision (with the event flag for the
        // satellites in `fold_slip`), then the commit.
        const ClockAnchorFold f = clockAnchorFoldDecide(ctx, sat, /*prev_var=*/1e-4, dt, now_s,
                                                        0.0, fold_slip.count(sat) > 0);
        clockAnchorFoldCommit(ctx, sat, f, now_s, value);
        NetworkEstimator::SharedPrior p;
        p.kind  = SharedParamKind::Clock;
        p.sat   = sat;
        p.value = value;
        p.info  = 1.0 / f.var_eff;
        priors.push_back(p);
    }
    networkCapturePriors(out.ws.cap_priors, out.ws.cap_prior_kinds, priors,
                         ContributionKind::BorderCarryDiagonal);
    out.x = solveEpoch(est, t, sat_clk, plan.shared_datum, priors);
    std::vector<std::string> reg(t.sats.begin(), t.sats.end());
    GnssTime tm; tm.week = 2300; tm.tow = now_s;
    networkClockAnchorGuard(ctx, cfg, nullLogger(), traces, tm, est,
                            plan, out.x, out.ws, reg, {}, false, {}, events);
    return out;
}

constexpr double kLast = 1000.0;           // the last epoch before the stop
constexpr double kBack = kLast + 3630.0;   // the first one after it

/// The toy network, three satellites carried at truth and anchored at the last epoch before the stop.
struct Fixture {
    Loaded              L;
    NetworkRunContext   ctx;
    fs::path            dir;
    NetworkRunTraces    traces;
    ToyNet              t;
    NetworkEstimator    est;
    NetworkSbasis::Plan plan;
    std::vector<double> truth{0.0, 1.0, -0.5, 2.0};
    std::map<std::string, double> carried{{"G02", 1.0}, {"G03", -0.5}, {"G04", 2.0}};
    double              last_s{kLast};

    explicit Fixture(const std::string& tag)
        : L(tag, kArmed), ctx(L.cfg, L.cfg.getNetworkConfig()), dir(gnss_test::tempDir() / ("cta_stop_traces_" + tag)),
          traces((fs::create_directories(dir), dir)) {
        for (const auto& s : t.sats) est.registerClock(s);
        plan.shared_datum = {{est.clockColumn(t.sats[0]), 0.0}};
        clockAnchorBeginEpoch(ctx);
        for (const auto& [sat, v] : carried) {
            clockAnchorFoldVariance(ctx, sat, 1e-4, 30.0, kLast, v);
            ctx.carry.clk_anchor.sat[sat].anchored = true;
        }
    }
    ~Fixture() { std::error_code ec; fs::remove_all(dir, ec); }

    /// The stop from kLast to kBack, its held integers under the test at @p level, the test made or not.
    void stop(double level = 0.001, bool tested = true) {
        ctx.carry.ring_fix = std::make_unique<NetworkRingFix>();
        ctx.carry.ring_fix->network_stop_test_level = level;
        RingFixStopState& S = ctx.carry.ring_fix->stop;
        S.last_from_s = kLast;
        S.last_stop_s = kBack;
        S.last_tested = tested;
    }
    /// One guarded epoch; @p step: a satellite whose clock step the pools read, and the fold with them.
    void epoch(double now_s, const std::string& step = "") {
        EpochEvents ev;
        std::set<std::string> fold;
        if (!step.empty()) {
            ev.slip.sat_clock_step[step] = 0.5;
            fold.insert(step);
        }
        guardedEpoch(ctx, L.cfg, traces, est, t, truth, plan, carried, now_s, now_s - last_s, ev, fold);
        last_s = now_s;
    }
    const ClockAnchorSat& sat(const std::string& s) { return ctx.carry.clk_anchor.sat.at(s); }
};

}  // namespace

// ---- Which clocks the stop alone let go ----

TEST(ClockAnchorStop, TheStopAloneLetsAClockGoWhenTheSatelliteItselfWasAwayNoLongerThanTheBound) {
    NetworkRingFix rf;
    EXPECT_FALSE(ringFixStopReleasedClock(rf, kLast, kBack, 120.0));   // no stop
    rf.network_stop_test_level = 0.001;
    rf.stop.last_from_s = kLast;
    rf.stop.last_stop_s = kBack;
    EXPECT_FALSE(ringFixStopReleasedClock(rf, kLast, kBack, 120.0));   // not answered yet, or the test could not be made
    rf.stop.last_tested = true;
    EXPECT_TRUE(ringFixStopReleasedClock(rf, kLast, kBack, 120.0));
    EXPECT_TRUE(ringFixStopReleasedClock(rf, kLast, kBack + 120.0, 120.0));
    EXPECT_FALSE(ringFixStopReleasedClock(rf, kLast, kBack + 150.0, 120.0));        // back late
    EXPECT_TRUE(ringFixStopReleasedClock(rf, kLast - 60.0, kBack + 60.0, 120.0));
    EXPECT_FALSE(ringFixStopReleasedClock(rf, kLast - 90.0, kBack + 60.0, 120.0));  // away before it and after it
    EXPECT_FALSE(ringFixStopReleasedClock(rf, kBack + 30.0, kBack + 300.0, 120.0)); // a gap of its own since
    EXPECT_FALSE(ringFixStopReleasedClock(rf, 0.0, kBack, 120.0));                  // never folded
    rf.network_stop_test_level = 0.0;
    EXPECT_FALSE(ringFixStopReleasedClock(rf, kLast, kBack, 120.0));                // the stop's first form
}

// ---- How long a clock waits ----

TEST(ClockAnchorStop, AClockTheStopLetGoIsHeldAgainAfterOneEpoch) {
    Fixture f("held_again");
    f.stop();
    f.epoch(kBack);
    for (const auto& [sat, v] : f.carried) {
        (void)v;
        EXPECT_FALSE(f.sat(sat).folded_anchored) << sat << ": the first epoch back folds it loose";
        EXPECT_TRUE(f.sat(sat).anchored) << sat;
        EXPECT_FALSE(f.sat(sat).by_stop) << sat;
    }
    EXPECT_EQ(f.ctx.counters.cta_trip_gap, 3);
    EXPECT_EQ(f.ctx.counters.cta_stop_released, 3);
    EXPECT_EQ(f.ctx.counters.cta_stop_recouples, 3);
    EXPECT_EQ(f.ctx.counters.cta_recouples, 3);
    EXPECT_EQ(f.ctx.counters.cta_marks, 3);   // the decoupling edge is marked as before
    f.epoch(kBack + 30.0);
    for (const auto& [sat, v] : f.carried) {
        (void)v;
        EXPECT_TRUE(f.sat(sat).folded_anchored) << sat;
    }
    EXPECT_EQ(f.ctx.counters.cta_trip_gap, 3);
}

// A satellite seen an epoch after the others is one of them; one that had been away before the stop is not.
TEST(ClockAnchorStop, ASatelliteBackAnEpochLaterCountsAndOneAwayBeforeTheStopDoesNot) {
    Fixture f("late");
    f.stop();
    f.ctx.carry.clk_anchor.sat["G03"].t_last = kLast - 3000.0;
    const double g04 = f.carried.at("G04");
    f.carried.erase("G04");
    f.epoch(kBack);
    EXPECT_TRUE(f.sat("G02").anchored);
    EXPECT_FALSE(f.sat("G03").anchored);
    f.carried["G04"] = g04;
    f.epoch(kBack + 30.0);
    EXPECT_TRUE(f.sat("G04").anchored);
    EXPECT_FALSE(f.sat("G03").anchored);
    f.epoch(kBack + 60.0);
    EXPECT_TRUE(f.sat("G03").anchored);       // its third in-band epoch
    EXPECT_EQ(f.ctx.counters.cta_trip_gap, 3);
    EXPECT_EQ(f.ctx.counters.cta_stop_released, 2);
    EXPECT_EQ(f.ctx.counters.cta_stop_recouples, 2);
}

TEST(ClockAnchorStop, WithoutAnAnsweredStopEveryClockWaitsAsConfigured) {
    for (int form = 0; form < 3; ++form) {
        Fixture f("plain_" + std::to_string(form));
        if (form == 1) f.stop(0.0);            // the stop's first form: no test
        if (form == 2) f.stop(0.001, false);   // the test could not be made
        f.epoch(kBack);
        EXPECT_FALSE(f.sat("G02").anchored) << form;
        f.epoch(kBack + 30.0);
        EXPECT_FALSE(f.sat("G02").anchored) << form;
        f.epoch(kBack + 60.0);
        EXPECT_TRUE(f.sat("G02").anchored) << form;
        EXPECT_EQ(f.ctx.counters.cta_trip_gap, 3) << form;
        EXPECT_EQ(f.ctx.counters.cta_stop_released, 0) << form;
        EXPECT_EQ(f.ctx.counters.cta_stop_recouples, 0) << form;
    }
}

// The wait of a clock let go by its own step is not the stop's to shorten: after the stop, and at the first epoch back.
TEST(ClockAnchorStop, AClockLetGoByItsOwnStepKeepsItsWait) {
    Fixture f("step_after");
    f.stop();
    f.epoch(kBack);
    ASSERT_TRUE(f.sat("G03").anchored);
    f.epoch(kBack + 30.0, "G03");
    EXPECT_FALSE(f.sat("G03").anchored);
    EXPECT_EQ(f.ctx.counters.cta_trip_slip_clk, 1);
    f.epoch(kBack + 60.0);
    f.epoch(kBack + 90.0);
    EXPECT_FALSE(f.sat("G03").anchored) << "two in-band epochs of three";
    f.epoch(kBack + 120.0);
    EXPECT_TRUE(f.sat("G03").anchored);
    EXPECT_EQ(f.ctx.counters.cta_stop_released, 3);

    Fixture g("step_in_stop");
    g.stop();
    g.epoch(kBack, "G03");
    EXPECT_TRUE(g.sat("G02").anchored);
    EXPECT_FALSE(g.sat("G03").anchored);
    EXPECT_EQ(g.ctx.counters.cta_trip_slip_clk, 1);
    EXPECT_EQ(g.ctx.counters.cta_stop_released, 2);
    g.epoch(kBack + 30.0);
    g.epoch(kBack + 60.0);
    EXPECT_FALSE(g.sat("G03").anchored);
    g.epoch(kBack + 90.0);
    EXPECT_TRUE(g.sat("G03").anchored);
}

TEST(ClockAnchorStop, AClockThatFailsItsFirstTestAfterTheStopWaitsLikeAnyOther) {
    Fixture f("moved");
    f.stop();
    f.truth[2] = -0.5 + 5.0;                   // G03's clock moved 5 m within the stop: over the absolute bar of 2 m
    f.epoch(kBack);
    EXPECT_TRUE(f.sat("G02").anchored);
    EXPECT_FALSE(f.sat("G03").anchored);
    EXPECT_FALSE(f.sat("G03").by_stop);
    EXPECT_EQ(f.ctx.counters.cta_stop_released, 3);
    EXPECT_EQ(f.ctx.counters.cta_stop_recouples, 2);
    f.carried["G03"] = f.truth[2];             // carried at the new value from here on
    f.epoch(kBack + 30.0);
    f.epoch(kBack + 60.0);
    EXPECT_FALSE(f.sat("G03").anchored);
    f.epoch(kBack + 90.0);
    EXPECT_TRUE(f.sat("G03").anchored);
    EXPECT_EQ(f.ctx.counters.cta_stop_recouples, 2);
}

// ---- Known, not answered ----

// The first epoch back is folded and then skipped (its solve failed), so the guard never ran and let no clock go.  The fold
// has stamped that epoch into the clock's age, and the next epoch takes a clock from before the stop as one epoch old.
// Disabled: it fails until the age is stamped where the epoch is kept.
TEST(ClockAnchorStop, DISABLED_AClockFoldedInASkippedEpochKeepsItsAge) {
    Fixture f("skipped");
    clockAnchorBeginEpoch(f.ctx);
    for (const auto& [sat, v] : f.carried) clockAnchorFoldVariance(f.ctx, sat, 1e-4, kBack - kLast, kBack, v);
    clockAnchorBeginEpoch(f.ctx);              // the skipped epoch harvested nothing: the carried clock is the old one
    const ClockAnchorFold next = clockAnchorFoldDecide(f.ctx, "G02", 1e-4, 30.0, kBack + 30.0);
    EXPECT_FALSE(next.anchored) << "a clock from before the stop is folded at the anchored variance";
    EXPECT_TRUE(next.decoupled);
}
