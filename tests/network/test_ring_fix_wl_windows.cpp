/**
 * @file test_ring_fix_wl_windows.cpp
 * @brief The window test of a ring-fix decision's wide lane (network.ring_fix.wl_window_test): one epoch's own lane,
 *        the running sums of an arc (their mean, a move of the frame, the merging), the odds of the pair, the decision
 *        step with the test off, counted and refusing, and the keys' loader.
 *
 * The lanes of the arcs come from a generator written out here, so that every run draws the same ones.  The expected
 * epochs and counts were computed apart from the code under test.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "network/ar/RingFix.hpp"
#include "network/ar/RingFixWideLaneWindows.hpp"
#include "../support/TestTempDir.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

constexpr double kE1 = 0.19029367279836487;    // Galileo E1 and GPS L1 (m)
constexpr double kE5a = 0.25482804879085386;   // Galileo E5a (m)
constexpr double kL2 = 0.24421021342456825;    // GPS L2 (m)
constexpr double kWeight = 2.6;                // one epoch's information about 25 degrees up (1/cycles^2)
constexpr long long kTrueLane = 5;             // the true pair: n1 = 12, n2 = 7
constexpr long long kTrueN1 = 12;
constexpr double kT0 = 300000.0;               // the arc's first epoch (s)

/// Twelve uniform draws of a linear congruential generator, their sum less six: close to a normal draw.
class Noise {
public:
    explicit Noise(unsigned long long seed) : x_(seed) {}
    double normal() {
        double s = 0.0;
        for (int i = 0; i < 12; ++i) {
            x_ = (x_ * 1103515245ULL + 12345ULL) % 2147483648ULL;
            s += static_cast<double>(x_) / 2147483648.0;
        }
        return s - 6.0;
    }

private:
    unsigned long long x_;
};

/// An arc whose code errors are new at every epoch, a quarter of a lane each.
std::vector<double> whiteArc() {
    Noise n(12345);
    std::vector<double> x;
    for (int k = 0; k < 60; ++k) x.push_back(static_cast<double>(kTrueLane) + 0.25 * n.normal());
    return x;
}

/// An arc whose code starts 1.8 lanes off and comes back within 34 epochs: its mean stands a whole lane off just when a
/// decision falls due.
std::vector<double> slowArc() {
    Noise n(777);
    std::vector<double> x;
    for (int k = 0; k < 500; ++k)
        x.push_back(static_cast<double>(kTrueLane) + (k < 34 ? -1.8 + 1.6 * k / 30.0 : 0.0) + 0.10 * n.normal());
    return x;
}

RingFixWlEpoch laneOf(double x, double weight = kWeight) {
    RingFixWlEpoch e;
    e.ok = true;
    e.lane = x;
    e.weight = weight;
    return e;
}

/// Sums fed with @p n lanes of @p x at equal weight, the float their running mean.
RingFixWlSums sumsOf(const std::vector<double>& x, int n, double weight = 2.0) {
    RingFixWlSums s;
    double sum = 0.0;
    for (int k = 0; k < n; ++k) {
        sum += x[static_cast<std::size_t>(k)];
        s.add(laneOf(x[static_cast<std::size_t>(k)], weight), sum / (k + 1), 30.0 * k);
    }
    return s;
}

/// The variance of the mean of the first @p n lanes from five windows, computed directly.
double directVariance(const std::vector<double>& x, int n) {
    double mean = 0.0;
    for (int k = 0; k < n; ++k) mean += x[static_cast<std::size_t>(k)] / n;
    double spread = 0.0;
    for (int j = 0; j < 5; ++j) {
        const int a = static_cast<int>(std::nearbyint(j * n / 5.0));
        const int b = static_cast<int>(std::nearbyint((j + 1) * n / 5.0));
        double m = 0.0;
        for (int k = a; k < b; ++k) m += x[static_cast<std::size_t>(k)] / (b - a);
        spread += (b - a) * (m - mean) * (m - mean);
    }
    return spread / 4.0 / n;
}

/// One Galileo link through the decision step at 30 s, its float the running mean of its single-epoch lanes.
struct OneLink {
    NetworkRingFix rf;
    RingFixLinkId  id{3, "E12", "L1C", "L5Q"};
    double         u{0.0}, ux{0.0}, born_s{kT0};
    std::vector<RingFixEvent> events;

    explicit OneLink(RingFixWlWindowMode mode) {
        rf.gate_rule = RingFixGateRule::Odds;
        rf.wl_window.mode = mode;
        rf.wl_window.min_log_odds = std::log(1000.0);
    }

    /// Epoch @p k with the lane @p x; @p born starts both ambiguities anew there.  True when the link is held after it.
    bool step(int k, double x, bool born = false, bool codes = true) {
        const double now = kT0 + 30.0 * k;
        if (born) {
            u = ux = 0.0;
            born_s = now;
        }
        u += kWeight;
        ux += kWeight * x;
        const double r = kE5a / kE1, lane = ux / u;
        const double row = static_cast<double>(kTrueN1) + static_cast<double>(kTrueLane) / (r - 1.0);
        RingFixDecideObs o;
        o.id = id;
        o.lambda1 = kE1;
        o.lambda2 = kE5a;
        o.have_float = true;
        o.f1 = row - lane / (r - 1.0);
        o.f2 = o.f1 - lane;
        const double var_row = 0.08 * 0.08, var_lane = 1.0 / u / ((r - 1.0) * (r - 1.0));
        o.q11 = var_row + var_lane;
        o.q12 = var_row + r * var_lane;
        o.q22 = var_row + r * r * var_lane;
        o.ring = 1;
        o.candidate = true;
        o.root = "AAAA00USA";
        o.carry_ok = true;
        o.relevel1_s = o.relevel2_s = born_s;
        if (codes) o.wl_epoch = laneOf(x);
        o.have_truth = true;
        o.truth1 = kTrueN1;
        o.truth2 = kTrueN1 - kTrueLane;
        for (const RingFixEvent& e : ringFixDecideStep(rf, {o}, now)) events.push_back(e);
        return rf.links.at(id).held;
    }

    /// The epoch at which the link is held, or -1.
    int run(const std::vector<double>& x) {
        for (int k = 0; k < static_cast<int>(x.size()); ++k)
            if (step(k, x[static_cast<std::size_t>(k)])) return k;
        return -1;
    }

    long long refused(RingFixRefuse c) const { return rf.counters.refused[static_cast<std::size_t>(c)]; }
};

/// A two-station configuration with @p extra ring_fix members (each ending with ",\n"); the ring fix itself stays off,
/// and its keys are read and checked all the same.
std::string configText(const std::string& extra) {
    return std::string("{\n")
        + "  \"processing\": {\n"
          "    \"mode\": \"ppp-rtk-network\",\n"
          "    \"active_systems\": [ \"GPS\" ],\n"
          "    \"signal_priorities\": { \"GPS\": \"WCQ\" }\n"
          "  },\n"
          "  \"estimation\": { \"estimate_ifb\": true },\n"
          "  \"network\": {\n"
          "    \"clock_datum_station\": \"AAAA\",\n"
          "    \"ring_fix\": {\n"
        + extra +
          "      \"enable\": false\n"
          "    },\n"
          "    \"stations\": [\n"
          "      { \"name\": \"AAAA\", \"position_ecef\": [ -2493304.99, -4655214.79, 3565497.67 ] },\n"
          "      { \"name\": \"BBBB\", \"position_ecef\": [ -2281621.75, -1453585.08, 5756964.89 ] }\n"
          "    ]\n"
          "  }\n"
          "}\n";
}

struct Loaded {
    LogManager log;
    GnssConfig cfg;
    bool       ok{false};
    Loaded(const std::string& tag, const std::string& extra) {
        const fs::path p = gnss_test::tempDir() / ("rfwl_cfg_" + tag + ".json");
        {
            std::ofstream f(p);
            f << configText(extra);
        }
        ok = cfg.loadFromJson(p, log);
        std::error_code ec;
        fs::remove(p, ec);
    }
};

}  // namespace

// ---------------------------------------------------------------------------
// One epoch's own lane
// ---------------------------------------------------------------------------

TEST(RingFixWlEpoch, TheCodesMoveTheLaneByTheIonospheresLevel) {
    const double g = (kE5a / kE1) * (kE5a / kE1), c = g / kE5a - 1.0 / kE1;
    // Residuals of a pure error d of the ionosphere's level on band 1: d on the first code, g d on the second.
    const double d = 1.0 / c;   // 0.561 m, one lane
    const RingFixWlEpoch e = ringFixWlEpoch(12.25, 7.0, kE1, kE5a, d, 2.0, g * d, 2.0);
    ASSERT_TRUE(e.ok);
    EXPECT_NEAR(e.lane, 12.25 - 7.0 - 1.0, 1e-12);
    EXPECT_NEAR(e.weight, 2.0 * (1.0 + g * g) / (c * c), 1e-9);
    // Codes that agree with the float leave it where it is.
    EXPECT_NEAR(ringFixWlEpoch(12.25, 7.0, kE1, kE5a, 0.0, 2.0, 0.0, 2.0).lane, 5.25, 1e-12);
}

TEST(RingFixWlEpoch, WithoutTwoUsableCodesThereIsNone) {
    const double nan = std::numeric_limits<double>::quiet_NaN();
    EXPECT_FALSE(ringFixWlEpoch(1.0, 2.0, kE1, kE5a, 0.1, 0.0, 0.1, 2.0).ok);   // a code without weight
    EXPECT_FALSE(ringFixWlEpoch(1.0, 2.0, kE1, kE5a, nan, 2.0, 0.1, 2.0).ok);
    EXPECT_FALSE(ringFixWlEpoch(1.0, 2.0, kE5a, kE1, 0.1, 2.0, 0.1, 2.0).ok);   // the bands in the wrong order
}

// ---------------------------------------------------------------------------
// The running sums
// ---------------------------------------------------------------------------

TEST(RingFixWlSums, UnderTenEpochsNoVarianceIsRead) {
    const std::vector<double> x = whiteArc();
    EXPECT_TRUE(std::isinf(sumsOf(x, 9).varianceOfMean(kRingFixWlWindows)));
    const RingFixWlSums ten = sumsOf(x, 10);
    EXPECT_NEAR(ten.varianceOfMean(kRingFixWlWindows), directVariance(x, 10), 1e-12);
}

TEST(RingFixWlSums, TheMeanIsTheNetworksFloatWhateverTheCodeSays) {
    // A float the codes explain only in part: the sums' mean follows the float, not the codes.
    RingFixWlSums s;
    const double floats[] = {4.0, 4.3, 4.1, 4.4};
    for (int k = 0; k < 4; ++k) {
        s.add(laneOf(5.0 + 0.1 * k), floats[k], 30.0 * k);
        double w = 0.0, wx = 0.0;
        for (std::size_t i = 0; i < s.w.size(); ++i) {
            w += s.w[i];
            wx += s.wx[i];
        }
        EXPECT_NEAR(wx / w, floats[k], 1e-12);
    }
    EXPECT_EQ(s.n, 4);
    EXPECT_DOUBLE_EQ(s.since_s, 0.0);
}

TEST(RingFixWlSums, AMoveOfTheFrameLeavesTheSpreadAsItWas) {
    Noise noise(99);
    RingFixWlSums still, moved;
    double sum = 0.0;
    for (int k = 0; k < 60; ++k) {
        const double x = 0.3 * noise.normal(), jump = k >= 25 ? 3.0 : 0.0;
        sum += x;
        still.add(laneOf(x), sum / (k + 1), 0.0);
        const double shift = moved.add(laneOf(x + jump), sum / (k + 1) + jump, 0.0);
        EXPECT_NEAR(shift, k == 25 ? 3.0 : 0.0, 1e-9);
    }
    EXPECT_NEAR(moved.varianceOfMean(kRingFixWlWindows), still.varianceOfMean(kRingFixWlWindows), 1e-12);
}

TEST(RingFixWlSums, MergingKeepsTheVarianceToTheNearestEdge) {
    Noise noise(99);
    std::vector<double> x;
    for (int k = 0; k < 300; ++k) x.push_back(0.3 * noise.normal());
    // Every epoch stands alone up to 128, then two, then four share a sum; where the edges fall on the sums' own the
    // variance is the direct one.
    for (const int n : {128, 130, 200, 300}) {
        const RingFixWlSums s = sumsOf(x, n);
        EXPECT_EQ(s.per, n <= 128 ? 1 : n <= 256 ? 2 : 4);
        EXPECT_NEAR(s.varianceOfMean(kRingFixWlWindows), directVariance(x, n), 1e-12) << n;
    }
    // At 256 epochs the edges at 51.2 and 204.8 epochs fall one epoch off: the variance moves by two percent.
    EXPECT_NEAR(sumsOf(x, 256).varianceOfMean(kRingFixWlWindows) / directVariance(x, 256), 1.0208, 1e-3);
}

// ---------------------------------------------------------------------------
// The odds of the pair
// ---------------------------------------------------------------------------

TEST(RingFixWlWindowTest, TheFrequenciesDecideWhereItBites) {
    // One arc, its windows 0.2 lane apart, its float a tenth of a lane off: under Galileo's E1/E5a the next lane is
    // nearly as good, under GPS L1/L2 it leaves half a cycle in the ionosphere-free row.
    std::vector<double> x;
    for (const double d : {-0.55, -0.35, -0.10, 0.35, 0.65})
        for (int i = 0; i < 6; ++i) x.push_back(5.1 + d);
    const RingFixWlSums s = sumsOf(x, 30, kWeight);
    const auto verdict = [&](double lambda2) {
        const double r = lambda2 / kE1, lane = 5.1, row = 12.0 + 5.0 / (r - 1.0);
        const double f1 = row - lane / (r - 1.0);
        return ringFixWlWindowTest(s, f1, f1 - lane, kE1, lambda2, 0.06, 5, 12, std::log(1000.0));
    };
    const RingFixWlVerdict e = verdict(kE5a), g = verdict(kL2);
    ASSERT_TRUE(e.formed && g.formed);
    EXPECT_NEAR(e.sigma, 0.22136, 1e-4);
    EXPECT_FALSE(e.pass);
    EXPECT_NEAR(e.log_odds, 4.330, 1e-2);
    EXPECT_TRUE(g.pass);
    EXPECT_NEAR(g.log_odds, 7.772, 1e-2);
    // Another pair than the best one never passes.
    const double r = kL2 / kE1, row = 12.0 + 5.0 / (r - 1.0), f1 = row - 5.1 / (r - 1.0);
    EXPECT_LT(ringFixWlWindowTest(s, f1, f1 - 5.1, kE1, kL2, 0.06, 6, 8, std::log(1000.0)).log_odds, 0.0);
}

TEST(RingFixWlWindowTest, AYoungArcNeverPasses) {
    const RingFixWlSums nine = sumsOf(std::vector<double>(9, 5.0), 9);
    const RingFixWlVerdict v = ringFixWlWindowTest(nine, 12.0, 7.0, kE1, kE5a, 0.05, 5, 12, std::log(1000.0));
    EXPECT_FALSE(v.formed);
    EXPECT_FALSE(v.pass);
    EXPECT_EQ(v.epochs, 9);
    EXPECT_EQ(ringFixWlVerdictText(v), "young");
}

// ---------------------------------------------------------------------------
// The decision step
// ---------------------------------------------------------------------------

TEST(RingFixWlWindowStep, AWhiteArcIsDecidedAtTheSameEpoch) {
    for (const RingFixWlWindowMode m :
         {RingFixWlWindowMode::Off, RingFixWlWindowMode::Count, RingFixWlWindowMode::Refuse}) {
        OneLink one(m);
        EXPECT_EQ(one.run(whiteArc()), 29) << ringFixWlWindowModeName(m);
        const RingFixLink& L = one.rf.links.at(one.id);
        EXPECT_EQ(L.n1, kTrueN1);
        EXPECT_EQ(L.n2, kTrueN1 - kTrueLane);
        EXPECT_TRUE(L.wl_sums.empty());   // a held link keeps none
        const RingFixWlWindow& W = one.rf.wl_window;
        EXPECT_EQ(W.read, m == RingFixWlWindowMode::Off ? 0 : 10);
        EXPECT_EQ(W.passed, m == RingFixWlWindowMode::Off ? 0 : 10);
        EXPECT_EQ(W.due, 0);
        EXPECT_EQ(W.count_not_ready, 0);
        EXPECT_EQ(W.count_truth[1][1], m == RingFixWlWindowMode::Count ? 1 : 0);
    }
}

TEST(RingFixWlWindowStep, CountingChangesNoEvent) {
    OneLink off(RingFixWlWindowMode::Off), count(RingFixWlWindowMode::Count);
    EXPECT_EQ(off.run(slowArc()), 30);
    EXPECT_EQ(count.run(slowArc()), 30);
    ASSERT_EQ(off.events.size(), count.events.size());
    for (std::size_t i = 0; i < off.events.size(); ++i) {
        EXPECT_EQ(off.events[i].kind, count.events[i].kind);
        EXPECT_EQ(off.events[i].refuse, count.events[i].refuse);
        EXPECT_EQ(off.events[i].gate.n1, count.events[i].gate.n1);
        EXPECT_EQ(off.events[i].gate.n2, count.events[i].gate.n2);
    }
    EXPECT_EQ(off.refused(RingFixRefuse::WlWindow), 0);
    EXPECT_EQ(count.refused(RingFixRefuse::WlWindow), 0);
    // Today's odds hold the slow arc one lane off; the count says that the test had not passed there.
    EXPECT_EQ(off.rf.links.at(off.id).n1 - off.rf.links.at(off.id).n2, kTrueLane - 1);
    EXPECT_EQ(count.rf.wl_window.decisions, 1);
    EXPECT_EQ(count.rf.wl_window.count_not_ready, 1);
    EXPECT_EQ(count.rf.wl_window.count_truth[0][0], 1);
    EXPECT_FALSE(count.events.back().wl_ready);
}

TEST(RingFixWlWindowStep, ASlowErrorWaitsAndComesOnTheRightLane) {
    OneLink one(RingFixWlWindowMode::Refuse);
    EXPECT_EQ(one.run(slowArc()), 304);
    const RingFixLink& L = one.rf.links.at(one.id);
    EXPECT_EQ(L.n1, kTrueN1);
    EXPECT_EQ(L.n2, kTrueN1 - kTrueLane);
    const RingFixWlWindow& W = one.rf.wl_window;
    EXPECT_EQ(one.refused(RingFixRefuse::WlWindow), 253);
    EXPECT_EQ(W.due, 1);
    EXPECT_EQ(W.due_truth[0], 1);   // due on a wrong pair...
    EXPECT_EQ(W.due_truth[1], 0);
    EXPECT_EQ(W.due_other_lane, 1);
    EXPECT_EQ(W.due_same_lane, 0);
    EXPECT_EQ(W.due_never, 0);
    EXPECT_EQ(W.came_truth[0][1], 1);   // ...and came on the right one
    ASSERT_EQ(W.waited_s.size(), 1u);
    EXPECT_DOUBLE_EQ(W.waited_s[0], 274 * 30.0);
    // Both edges are reported once: the refusal at which it fell due, and the hold.
    int due = 0;
    for (const RingFixEvent& e : one.events) due += e.wl_due ? 1 : 0;
    EXPECT_EQ(due, 1);
    EXPECT_EQ(one.events.back().kind, RingFixEvent::Kind::Hold);
    EXPECT_TRUE(one.events.back().wl_other_lane);
    EXPECT_DOUBLE_EQ(one.events.back().wl_waited_s, 274 * 30.0);
}

TEST(RingFixWlWindowStep, ABandBornAgainEmptiesTheSums) {
    OneLink one(RingFixWlWindowMode::Refuse);
    const std::vector<double> x = slowArc();
    for (int k = 0; k < 112; ++k) EXPECT_FALSE(one.step(k, x[static_cast<std::size_t>(k)], k == 100));
    const RingFixWlWindow& W = one.rf.wl_window;
    EXPECT_EQ(W.emptied_born, 1);
    EXPECT_EQ(W.emptied_tree, 0);
    EXPECT_EQ(W.due, 1);
    EXPECT_EQ(W.due_never, 1);   // the decision that waited did not come in its arc
    const RingFixLink& L = one.rf.links.at(one.id);
    EXPECT_EQ(L.wl_sums.n, 12);
    EXPECT_DOUBLE_EQ(L.wl_sums.since_s, kT0 + 3000.0);
    EXPECT_LT(L.wl_due_s, 0.0);
}

TEST(RingFixWlWindowStep, AForgottenStationClosesTheAccountOfItsWaitingDecisions) {
    OneLink one(RingFixWlWindowMode::Refuse);
    const std::vector<double> x = slowArc();
    for (int k = 0; k < 40; ++k) one.step(k, x[static_cast<std::size_t>(k)]);
    ASSERT_EQ(one.rf.wl_window.due, 1);
    EXPECT_EQ(one.rf.wl_window.due_never, 0);
    ringFixForgetStation(one.rf, one.id.station, std::nullopt);
    EXPECT_EQ(one.rf.wl_window.due_never, 1);
    EXPECT_TRUE(one.rf.links.empty());
}

TEST(RingFixWlWindowStep, ATreeEdgeMeanwhileEmptiesTheSums) {
    OneLink one(RingFixWlWindowMode::Count);
    const std::vector<double> x = whiteArc();
    for (int k = 0; k < 10; ++k) one.step(k, x[static_cast<std::size_t>(k)]);
    one.rf.last_tree_s[{one.id.station, one.id.sat}] = kT0 + 30.0 * 9 + 1.0;
    one.step(10, x[10]);
    EXPECT_EQ(one.rf.wl_window.emptied_tree, 1);
    EXPECT_EQ(one.rf.links.at(one.id).wl_sums.n, 1);
}

TEST(RingFixWlWindowStep, AnEpochWithoutBothCodesIsCountedAndLeftOut) {
    OneLink one(RingFixWlWindowMode::Count);
    const std::vector<double> x = whiteArc();
    for (int k = 0; k < 12; ++k) one.step(k, x[static_cast<std::size_t>(k)], false, k % 4 != 0);
    EXPECT_EQ(one.rf.wl_window.epochs_no_code, 3);
    EXPECT_EQ(one.rf.wl_window.epochs_entered, 9);
    EXPECT_EQ(one.rf.links.at(one.id).wl_sums.n, 9);
}

TEST(RingFixWlWindowStep, TheLogRulesDecisionsCarryTheReading) {
    // The rule that holds nothing reports the same decision at every epoch from the first one on.
    OneLink one(RingFixWlWindowMode::Count);
    one.rf.rule = RingFixRule::Log;
    const std::vector<double> x = whiteArc();
    for (int k = 0; k < 40; ++k) EXPECT_FALSE(one.step(k, x[static_cast<std::size_t>(k)]));
    int decisions = 0;
    for (const RingFixEvent& e : one.events) {
        if (e.kind != RingFixEvent::Kind::Hold) continue;
        ++decisions;
        EXPECT_TRUE(e.log_only);
        EXPECT_TRUE(e.wl_ready);
    }
    EXPECT_EQ(decisions, 11);   // epochs 29 to 39
    EXPECT_EQ(one.rf.wl_window.decisions, 0);
}

TEST(RingFixWlWindowStep, ALinkHeldAgainAfterABreakKeepsNoSums) {
    // network.ring_fix.resume_response "revalidate": the old integers are suspended and taken back once the float
    // agrees with them for the persistence count; no decision is made.
    OneLink one(RingFixWlWindowMode::Refuse);
    one.rf.resume_response = RingFixResumeResponse::Revalidate;
    const std::vector<double> x = whiteArc();
    one.step(0, x[0]);
    RingFixLink& L = one.rf.links.at(one.id);
    L.crossing.active = true;
    L.crossing.since_s = kT0 + 300.0;   // it expires after the ten epochs in a row are reached
    L.crossing.n1 = kTrueN1;
    L.crossing.n2 = kTrueN1 - kTrueLane;
    int held_at = -1;
    for (int k = 1; k < 60 && held_at < 0; ++k)
        if (one.step(k, x[static_cast<std::size_t>(k)])) held_at = k;
    EXPECT_EQ(held_at, 20);   // the float agrees from epoch 11 on
    EXPECT_FALSE(L.crossing.active);
    EXPECT_EQ(one.rf.wl_window.epochs_entered, 20);
    EXPECT_EQ(one.rf.wl_window.decisions, 0);
    EXPECT_TRUE(L.wl_sums.empty());
}

// ---------------------------------------------------------------------------
// Names and keys
// ---------------------------------------------------------------------------

TEST(RingFixWlWindowKeys, EveryModeHasAName) {
    EXPECT_STREQ(ringFixWlWindowModeName(RingFixWlWindowMode::Off), "off");
    EXPECT_STREQ(ringFixWlWindowModeName(RingFixWlWindowMode::Count), "count");
    EXPECT_STREQ(ringFixWlWindowModeName(RingFixWlWindowMode::Refuse), "refuse");
    EXPECT_STREQ(ringFixRefuseName(RingFixRefuse::WlWindow), "wl_window");
}

TEST(RingFixWlWindowKeys, TheKeysAreOffByDefaultAndChecked) {
    Loaded none("none", "");
    ASSERT_TRUE(none.ok);
    EXPECT_EQ(none.cfg.getNetworkConfig().ring_fix.wl_window_test, "off");
    EXPECT_DOUBLE_EQ(none.cfg.getNetworkConfig().ring_fix.wl_window_level, 1.0);
    Loaded on("on", "      \"wl_window_test\": \"refuse\",\n      \"wl_window_level\": 2.5,\n");
    ASSERT_TRUE(on.ok);
    EXPECT_EQ(on.cfg.getNetworkConfig().ring_fix.wl_window_test, "refuse");
    EXPECT_DOUBLE_EQ(on.cfg.getNetworkConfig().ring_fix.wl_window_level, 2.5);
    EXPECT_FALSE(Loaded("mode", "      \"wl_window_test\": \"on\",\n").ok);
    EXPECT_FALSE(Loaded("level0", "      \"wl_window_level\": 0,\n").ok);
    EXPECT_FALSE(Loaded("level1000", "      \"wl_window_level\": 1000,\n").ok);
    EXPECT_FALSE(Loaded("plain", "      \"rule\": \"plain\",\n      \"wl_window_test\": \"count\",\n").ok);
}
