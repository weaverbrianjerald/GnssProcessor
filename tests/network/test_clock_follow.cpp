/**
 * @file test_clock_follow.cpp
 * @brief The held satellite clock follows the step that the network reads from its phases (network/solve/ClockFollow.hpp).
 *
 * The rule by itself: a clock's own motion from its readings (quiet ones stay quiet, a single jump makes none restless), the center that
 * quiet clocks set, the answer of each form.  On a run's carry: the held values, the ties' noises and the pinned reference clock, in
 * each form, and nothing with the key off or `read`.  The loader's refusals.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "math/TimeUtils.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/solve/ClockAnchor.hpp"
#include "network/solve/ClockFollow.hpp"
#include "network/solve/ClockStepMove.hpp"
#include "network/state/CarryDisposition.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "../support/NetworkTestRun.hpp"
#include "../support/TestTempDir.hpp"

#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <random>
#include <set>
#include <string>
#include <vector>

using namespace GnssProcessor;

namespace {

namespace fs = std::filesystem;

constexpr double kSe   = 0.002;    ///< A reading's standard error (m).
constexpr double kFree = 12.0;     ///< The degrees of freedom behind it.

/// Normal numbers that every compiler draws alike: the standard fixes the bits of this generator, not those of std::normal_distribution.
struct Noise {
    std::mt19937 bits;
    explicit Noise(unsigned seed) : bits(seed) {}
    double operator()() {
        const double u = (static_cast<double>(bits()) + 0.5) / 4294967296.0;
        const double v = (static_cast<double>(bits()) + 0.5) / 4294967296.0;
        return std::sqrt(-2.0 * std::log(u)) * std::cos(6.283185307179586 * v);
    }
};

/// @p n readings of a clock that walks by @p own_m an epoch, each with the reading's own noise.
std::vector<net::ClockFollowPast> readings(double own_m, int n, unsigned seed) {
    Noise unit(seed);
    std::vector<net::ClockFollowPast> out;
    for (int k = 0; k < n; ++k) {
        const double walk = own_m * unit();   // one draw after the other: within one expression their order is not fixed
        out.push_back({walk + kSe * unit(), kSe, kFree, 1.0});
    }
    return out;
}

ClockFollowReading reading(const std::string& sat, double step_m, double own_m = 0.0) {
    ClockFollowReading r;
    r.sat     = sat;
    r.step_m  = step_m;
    r.se_m    = kSe;
    r.se_free = kFree;
    r.own     = {own_m * own_m, kSe * kSe, own_m > 0.0 ? 0.0 : 1.0, own_m > 0.0};
    return r;
}

}  // namespace

TEST(ClockFollow, AQuietClockStaysQuietAndARestlessOneShowsItsMotion) {
    int false_restless = 0;
    for (unsigned seed = 1; seed <= 200; ++seed) false_restless += clockOwnMotion(readings(0.0, 60, seed), kClockFollowLevel).restless ? 1 : 0;
    EXPECT_LE(false_restless, 2);   // one in a thousand accepted
    const ClockOwnMotion own = clockOwnMotion(readings(0.020, 60, 7), kClockFollowLevel);
    EXPECT_TRUE(own.restless);
    EXPECT_NEAR(std::sqrt(own.var_m2), 0.020, 0.005);
    EXPECT_NEAR(std::sqrt(own.reading_m2), kSe, 1e-12);
    EXPECT_TRUE(clockOwnMotion(readings(0.020, 4, 7), kClockFollowLevel).restless);    // four readings tell a tenfold motion
    int half = 0;   // a motion of half the readings' noise is seldom told from none: today's tie does for it
    for (unsigned seed = 1; seed <= 200; ++seed) half += clockOwnMotion(readings(0.001, 60, seed), kClockFollowLevel).restless ? 1 : 0;
    EXPECT_LT(half, 40);
    EXPECT_FALSE(clockOwnMotion({}, kClockFollowLevel).restless);
}

TEST(ClockFollow, ASingleJumpMakesNoClockRestless) {
    std::vector<net::ClockFollowPast> past = readings(0.0, 59, 3);
    past.push_back({1.5, kSe, kFree, 1.0});   // the product changed at midnight
    EXPECT_FALSE(clockOwnMotion(past, kClockFollowLevel).restless);
}

TEST(ClockFollow, AReadingOverTwoEpochsCountsForTwo) {
    std::vector<net::ClockFollowPast> past = readings(0.020, 60, 11);
    const double one = clockOwnMotion(past, kClockFollowLevel).var_m2;
    for (net::ClockFollowPast& p : past) { p.step_m *= std::sqrt(2.0); p.epochs = 2.0; }
    EXPECT_NEAR(clockOwnMotion(past, kClockFollowLevel).var_m2, one, 0.02 * one);
}

TEST(ClockFollow, TheQuietClocksSetTheCenter) {
    // Three restless clocks went by 30 mm to one side; the four quiet ones, read to 2 mm, say that the common part is 5 mm.
    std::vector<ClockFollowReading> r{reading("G01", 0.036, 0.02), reading("G05", 0.034, 0.02), reading("G16", 0.038, 0.02),
                                      reading("G06", 0.004), reading("G09", 0.0055), reading("G26", 0.0045), reading("G28", 0.006)};
    EXPECT_NEAR(clockFollowCenter(r), 0.0055, 0.0011);
    EXPECT_DOUBLE_EQ(clockFollowCenter({}), 0.0);
}

TEST(ClockFollow, TheTwoFormsAnswerARestlessClockAlone) {
    const ClockFollowReading restless = reading("G05", 0.030, 0.020), quiet = reading("G26", 0.030);
    const ClockFollowAnswer own = clockFollowAnswer(restless, ClockFollowForm::Own), step = clockFollowAnswer(restless, ClockFollowForm::Step);
    EXPECT_DOUBLE_EQ(own.move_m, 0.0);
    EXPECT_DOUBLE_EQ(own.tie_m2, 4.0e-4);
    const double gain = 4.0e-4 / (4.0e-4 + kSe * kSe);
    EXPECT_DOUBLE_EQ(step.move_m, gain * 0.030);
    EXPECT_DOUBLE_EQ(step.tie_m2, gain * kSe * kSe);
    for (const ClockFollowForm form : {ClockFollowForm::Own, ClockFollowForm::Step}) {
        EXPECT_DOUBLE_EQ(clockFollowAnswer(quiet, form).move_m, 0.0);
        EXPECT_DOUBLE_EQ(clockFollowAnswer(quiet, form).tie_m2, 0.0);
    }
    EXPECT_DOUBLE_EQ(clockFollowAnswer(restless, ClockFollowForm::Read).tie_m2, 0.0);
}

namespace {

struct Loaded {
    LogManager log;
    GnssConfig cfg;
    bool       ok{false};
    Loaded(const std::string& tag, const std::string& extra) {
        const fs::path path = gnss_test::tempDir() / ("clock_follow_" + tag + ".json");
        std::ofstream(path) << "{ \"processing\": { \"mode\": \"ppp-rtk-network\", \"active_systems\": [ \"GPS\", \"Galileo\" ],\n"
                               "    \"signal_priorities\": { \"GPS\": \"WC\", \"Galileo\": \"CQX\" } },\n"
                               "  \"estimation\": { \"estimate_ifb\": true }, \"filter\": { \"process_noise\": { \"sat_clock_q\": 1e-3 } },\n"
                               "  \"network\": { \"clock_datum_station\": \"AAAA\", \"clock_temporal_anchor\": true, \"clock_anchor_q\": 2.9e-8,\n"
                               "    \"carry_conditional_coupling\": true, \"carry_coupling_time_update\": true, \"carry_coupling_exact_update\": true,\n"
                               "    \"cycle_slip\": { \"if_phase_td\": true, \"if_phase_td_sat_centre\": \"satellite\" },\n"
                            << extra
                            << "    \"stations\": [ { \"name\": \"AAAA\", \"position_ecef\": [ -2493304.99, -4655214.79, 3565497.67 ] },\n"
                               "      { \"name\": \"BBBB\", \"position_ecef\": [ -2281621.75, -1453585.08, 5756964.89 ] } ] } }\n";
        try { ok = cfg.loadFromJson(path, log); } catch (const std::exception&) { ok = false; }
        std::error_code ec;
        fs::remove(path, ec);
    }
};

std::string follow(const std::string& form) {
    return "    \"shared_carry_full_cov\": true, \"clock_anchor_follow\": \"" + form + "\",\n";
}

/// GPS with the pinned pivot G01 and G02 to G08 held; every epoch each satellite's step is read to 2 mm.  @p walk gives the true motions.
struct Bed {
    Loaded         L;
    NetworkTestRun fx;
    const std::vector<std::string> sats{"G01", "G02", "G03", "G04", "G05", "G06", "G07", "G08"};
    std::map<std::string, double>  walk;
    std::map<std::string, double>  last;   ///< The epoch's readings about nothing.
    Noise                          rng{5};
    GnssTime                       tag{2313, 276150.0};

    Bed(const std::string& name, const std::string& form, std::map<std::string, double> walk_m)
        : L(name, follow(form)), fx(L.cfg, std::make_shared<spdlog::logger>("clock_follow_test", std::make_shared<spdlog::sinks::null_sink_mt>())),
          walk(std::move(walk_m)) {
        EXPECT_TRUE(L.ok);
        NetworkRunContext& ctx = fx.ctx();
        for (const auto& s : sats) fx.est().registerClock(s);
        net::put(ctx.entities.constellations, System::GPS, &net::ConstellationState::cxu_pivot) = {"G01", 0.0};
        net::put(ctx.entities.constellations, System::GPS, &net::ConstellationState::pfq_pivot) = "G01";
        for (std::size_t k = 1; k < sats.size(); ++k) {
            CarryPrior cp;
            cp.kind = SharedParamKind::Clock;
            cp.sat  = sats[k];
            cp.value = 0.0;
            cp.var   = 1e-4;
            ctx.carry.prev_carry.push_back(cp);
            ctx.carry.clk_anchor.sat[sats[k]].anchored = true;
        }
    }
    double now() const { return TimeUtils::continuousGpsSeconds(tag); }
    const CarryPrior& carried(const std::string& sat) {
        const auto& c = fx.ctx().carry.prev_carry;
        return *std::find_if(c.begin(), c.end(), [&](const CarryPrior& p) { return p.sat == sat; });
    }
    double pinnedAt() { return net::get(fx.ctx().entities.constellations, System::GPS, &net::ConstellationState::cxu_pivot)->second; }

    /// One epoch.  @p unread: a satellite that too few unflagged stations read; @p jump: single steps on top, seen as large and named
    /// by the slip layer; @p split: a satellite whose stations do not share its step; @p unseen: satellites that no reading has at all.
    void epoch(const std::string& unread = "", const std::map<std::string, double>& jump = {}, const std::string& split = "",
               const std::set<std::string>& unseen = {}) {
        tag.tow += 30.0;
        NetworkEpoch& e = fx.newEpoch(tag);
        e.clock = EpochClock{30.0, now(), true};
        for (const auto& s : sats) {
            const auto w = walk.find(s);
            last[s] = w != walk.end() ? w->second * rng() : 0.0;
            last[s] += kSe * rng();
            const auto j = jump.find(s);
            if (j != jump.end()) last[s] += j->second;
            if (unseen.count(s) > 0) continue;
            e.events.slip.sat_step_seen[s] = {last[s], j != jump.end() && s != split, s == split, now() - 30.0, ClockStepNoise{kSe, 20.0}};
            if (j != jump.end()) e.events.slip.sat_clock_step[s] = last[s];
            if (s == unread) continue;
            SatelliteStepRead r;
            r.step_m  = last[s];
            r.n       = 14;
            r.since_s = now() - 30.0;
            r.se_m    = kSe;
            r.se_free = kFree;
            e.events.slip.clock_follow_read[s] = r;
        }
        for (auto& [sat, st] : fx.ctx().carry.clk_anchor.sat) st.t_last = now() - 30.0;
        networkClockFollow(fx.run(), e);
        networkClockStepMove(fx.run(), e);
        networkCarryDecide(fx.run(), e);
    }
};

const std::map<std::string, double> kWalk{{"G03", 0.020}};
constexpr double kToday = 2.9e-8 * 30.0;

}  // namespace

TEST(ClockFollow, OwnGivesTheRestlessClockItsNoiseAndLeavesEveryValue) {
    Bed b("own", "own", kWalk);
    for (int k = 0; k < 61; ++k) b.epoch();
    EXPECT_NEAR(std::sqrt(b.carried("G03").fold.q_applied_m2), 0.020, 0.005);
    EXPECT_DOUBLE_EQ(b.carried("G05").fold.q_applied_m2, kToday);
    EXPECT_DOUBLE_EQ(b.carried("G03").value, 0.0);
    EXPECT_EQ(b.fx.ctx().counters.cfs_moved, 0);
    EXPECT_GT(b.fx.ctx().counters.cfs_restless, 50);
}

TEST(ClockFollow, StepMovesTheRestlessClockAndTiesItToWhatIsLeft) {
    Bed b("step", "step", kWalk);
    double sum = 0.0, asked = 0.0;
    int    from = 0;
    const auto past = [&] { return net::getSat(b.fx.ctx().entities.sats, "G03", &net::SatelliteState::clock_follow_past); };
    for (int k = 0; k < 61; ++k) {
        const ClockOwnMotion own = past() != nullptr ? clockOwnMotion(*past(), kClockFollowLevel) : ClockOwnMotion{};
        b.epoch();
        ClockFollowReading read;   // as the rule took it, the common part off
        read.step_m = past()->back().step_m;
        read.se_m   = past()->back().se_m;
        read.own    = own;
        asked += clockFollowAnswer(read, ClockFollowForm::Step).move_m;
        if (own.restless) { sum += b.last["G03"]; ++from; }
    }
    EXPECT_GT(from, 50);
    EXPECT_NEAR(b.carried("G03").value, -asked, 1e-12);   // a clock enters the range with the other sign
    // Against the clock itself.  What the rule takes off as the common part is a median of seven quiet clocks read to 2 mm: 0.92 mm of noise an
    // epoch, 7.2 mm in the sum of sixty (0.92 * sqrt(60) = 7.1, the rest is the gain of 0.99).  Four sigma are 29 mm; the clock itself goes 155.
    EXPECT_NEAR(b.carried("G03").value, -sum, 0.030);
    EXPECT_NEAR(std::sqrt(b.carried("G03").fold.q_applied_m2), kSe, 0.1 * kSe);
    EXPECT_DOUBLE_EQ(b.carried("G05").value, 0.0);
    EXPECT_DOUBLE_EQ(b.carried("G05").fold.q_applied_m2, kToday);
    const double* told = net::getSat(b.fx.ctx().entities.sats, "G03", &net::SatelliteState::clock_stepped_m);
    ASSERT_NE(told, nullptr);
    EXPECT_NEAR(*told, b.carried("G03").value, 1e-12);   // the emitter knows every move
}

TEST(ClockFollow, ARestlessReferenceClockGoesIntoAllTheOthersTogether) {
    for (const char* form : {"own", "step"}) {
        Bed b(std::string("pivot_") + form, form, {{"G01", 0.020}});
        for (int k = 0; k < 61; ++k) b.epoch();
        const bool step = std::string(form) == "step";
        const CarryFoldDecision& d = b.carried("G05").fold;
        EXPECT_NEAR(std::sqrt(d.pfq_add_m2), step ? kSe : 0.020, step ? 0.0005 : 0.005) << form;
        EXPECT_DOUBLE_EQ(d.q_applied_m2, kToday + d.pfq_add_m2) << form;
        EXPECT_EQ(b.pinnedAt() != 0.0, step) << form;
    }
}

// A large step can flag most of a clock's own arcs.  What the clock did is not known then, but that today's tie is wrong for it is.
TEST(ClockFollow, WithoutAReadingARestlessClockIsTiedByItsOwnMotionAndAQuietOneAsToday) {
    for (const char* form : {"own", "step"}) {
        Bed b(std::string("few_") + form, form, kWalk);
        for (int k = 0; k < 40; ++k) b.epoch();
        const double before = b.carried("G03").value;
        b.epoch("G03");
        EXPECT_NEAR(std::sqrt(b.carried("G03").fold.q_applied_m2), 0.020, 0.006) << form;
        EXPECT_DOUBLE_EQ(b.carried("G03").value, before) << form;
        EXPECT_DOUBLE_EQ(b.carried("G05").fold.q_applied_m2, kToday) << form;
        // What the loose tie lets the solve take is not read once more later; a quiet clock's step still is.
        for (const auto& [sat, st] : b.fx.ctx().carry.clk_anchor.sat) net::putSat(b.fx.ctx().entities, sat, &net::SatelliteState::clock_read_s) = b.now();
        const double last = b.now();
        b.epoch("G03", {}, "", {"G03", "G05"});
        EXPECT_DOUBLE_EQ(*net::getSat(b.fx.ctx().entities.sats, "G03", &net::SatelliteState::clock_read_s), last + 30.0) << form;
        EXPECT_DOUBLE_EQ(*net::getSat(b.fx.ctx().entities.sats, "G05", &net::SatelliteState::clock_read_s), last) << form;
        b.epoch("G05");
        EXPECT_DOUBLE_EQ(b.carried("G05").fold.q_applied_m2, kToday) << form;
        EXPECT_EQ(b.fx.ctx().counters.cfs_few, 4) << form;
        EXPECT_EQ(b.fx.ctx().counters.cfs_few_restless, 2) << form;
    }
}

TEST(ClockFollow, ARestlessReferenceClockWithoutAReadingGivesItsOwnMotionToTheOthers) {
    for (const char* form : {"own", "step"}) {
        Bed b(std::string("few_pivot_") + form, form, {{"G01", 0.020}});
        for (int k = 0; k < 40; ++k) b.epoch();
        const double before = b.pinnedAt();
        b.epoch("G01");
        EXPECT_NEAR(std::sqrt(b.carried("G05").fold.pfq_add_m2), 0.020, 0.006) << form;
        EXPECT_DOUBLE_EQ(b.pinnedAt(), before) << form;
    }
}

// One jump makes no clock restless, so the single moves answer it as they do with the key off.
TEST(ClockFollow, ASingleJumpOfAQuietClockIsAnsweredAsWithTheKeyOff) {
    double pinned[3], carried[3];
    int    at = 0;
    for (const char* form : {"off", "own", "step"}) {
        Bed b(std::string("jump_") + form, form, kWalk);
        for (int k = 0; k < 40; ++k) b.epoch();
        EXPECT_DOUBLE_EQ(b.pinnedAt(), 0.0) << form;
        b.epoch("", {{"G01", 0.30}});
        EXPECT_NEAR(b.pinnedAt(), -0.30, 0.03) << form;   // it goes to the middle of its last ten levels, which add up the readings' noise
        EXPECT_DOUBLE_EQ(b.carried("G05").value, 0.0) << form;
        b.epoch("", {{"G05", 0.30}});
        EXPECT_NEAR(b.carried("G05").value, -0.30, 0.01) << form;
        pinned[at]    = b.pinnedAt();
        carried[at++] = b.carried("G05").value;
    }
    for (const int k : {1, 2}) {
        EXPECT_DOUBLE_EQ(pinned[k], pinned[0]);
        EXPECT_DOUBLE_EQ(carried[k], carried[0]);
    }
}

// A large step of a restless clock is both read here and named by the slip layer: the value moves by it once.
TEST(ClockFollow, ALargeStepOfARestlessClockMovesItsValueOnce) {
    Bed b("once", "step", {{"G01", 0.020}, {"G03", 0.020}});
    for (int k = 0; k < 40; ++k) b.epoch();
    const double carried = b.carried("G03").value, pinned = b.pinnedAt();
    b.epoch("", {{"G01", 0.12}, {"G03", 0.12}});
    EXPECT_NEAR(b.carried("G03").value - carried, -b.last["G03"], 0.010);
    EXPECT_NEAR(b.pinnedAt() - pinned, -b.last["G01"], 0.010);
}

TEST(ClockFollow, AStepThatItsStationsDoNotShareMovesNoValue) {
    Bed b("split", "step", {{"G01", 0.020}, {"G03", 0.020}});
    for (int k = 0; k < 40; ++k) b.epoch();
    const double carried = b.carried("G03").value;
    b.epoch("", {{"G03", 0.12}}, "G03");
    EXPECT_DOUBLE_EQ(b.carried("G03").value, carried);
    EXPECT_GT(std::sqrt(b.carried("G03").fold.q_applied_m2 - b.carried("G03").fold.pfq_add_m2), 0.012);
    EXPECT_EQ(b.fx.ctx().counters.cfs_split, 1);
}

TEST(ClockFollow, ReadChangesNothingAndOffReadsNothing) {
    for (const char* form : {"read", "off"}) {
        Bed b(std::string("none_") + form, form, {{"G01", 0.020}, {"G03", 0.020}});
        for (int k = 0; k < 40; ++k) b.epoch();
        EXPECT_DOUBLE_EQ(b.carried("G03").fold.q_applied_m2, kToday) << form;
        EXPECT_DOUBLE_EQ(b.carried("G05").fold.q_applied_m2, kToday) << form;
        EXPECT_DOUBLE_EQ(b.pinnedAt(), 0.0) << form;
        EXPECT_DOUBLE_EQ(b.carried("G03").value, 0.0) << form;
        EXPECT_EQ(b.fx.ctx().counters.cfs_read > 0, std::string(form) == "read") << form;
    }
}

TEST(ClockFollow, TheLoaderRefusesWhatCannotWork) {
    EXPECT_TRUE(Loaded("ok", follow("step")).ok);
    EXPECT_FALSE(Loaded("form", follow("fast")).ok);
    EXPECT_FALSE(Loaded("both", follow("step") + "    \"clock_anchor_step_release\": true,\n").ok);
    EXPECT_FALSE(Loaded("diagonal", "    \"clock_anchor_follow\": \"own\",\n").ok);
    const Loaded snap("snap", follow("own") + "    \"state_snapshot_path\": \"clock_follow_snapshot.txt\",\n");
    if (snap.ok) EXPECT_THROW(NetworkRunContext(snap.cfg, snap.cfg.getNetworkConfig()), std::runtime_error);
}
