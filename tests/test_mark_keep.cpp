/**
 * @file test_mark_keep.cpp
 * @brief Card SMK: the user's keep-or-refuse decision at a single-satellite mark
 *        (@c network.closed_loop.mark_keep_unstepped).
 *
 * The network marks one satellite (its phase counters step) for reasons of its own, such as
 * the gross line-of-sight screen's emit mark; a user resets the satellite's ambiguities even
 * when the products did not move.  On 2026 day 146 that reset started a cascade of post-fit
 * phase resets in the WUH2 user.  The decision keeps a marked satellite whose applied
 * correction (clock c0 plus phase bias) shows no step against the unmarked satellites.
 *
 * The cases lock:
 *  - a single mark without a product step is kept, with its residual reported in cycles;
 *  - a mark with a real step (one cycle) is refused (over_bound), and so is a step just over
 *    the bound, while one just under it is kept; the bound is read in cycles of each signal;
 *  - the reference is the median of the unmarked satellites: a large common step of every
 *    satellite does not refuse the marked one, and a second marked satellite with its own
 *    step does not pull the first one's reference;
 *  - a marked signal whose integer flag is not set at both epochs is refused (unsettled);
 *    an unmarked signal of the same satellite needs no flag;
 *  - no history and too few reference satellites refuse;
 *  - half of the epoch's satellites marked is a datum change, refused whole;
 *  - no mark gives no verdict;
 *  - the key is parsed and derived into the consumer only.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "realtime/MarkKeep.hpp"
#include "support/TestTempDir.hpp"   // per-process, per-test scratch directory

#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace GnssProcessor {
namespace {

constexpr double kL1 = 0.190293672798;
constexpr double kL2 = 0.244210213425;
const std::vector<std::string> kSats = { "G05", "G06", "G09", "G11", "G12", "G19", "G20", "G21", "G25" };

/// One epoch: every satellite on L1C and L2W, settled, with a drift-corrected step of a few mm
/// (the measured spread) plus @p common; @p marked names the marked satellites and @p own adds a
/// satellite's own step (m) to both of its signals.
std::vector<MarkKeepSample> epoch(const std::vector<std::string>& marked,
                                  const std::map<std::string, double>& own = {},
                                  double common = 0.0) {
    std::vector<MarkKeepSample> v;
    int i = 0;
    for (const auto& s : kSats) {
        for (const auto& [sig, lam] : { std::pair<const char*, double>{ "L1C", kL1 }, { "L2W", kL2 } }) {
            MarkKeepSample d;
            d.sat = s; d.constellation = 'G'; d.signal = sig; d.wavelength_m = lam;
            d.marked = false;
            for (const auto& m : marked) d.marked = d.marked || m == s;
            d.settled = true; d.has_step = true;
            d.step_m = common + 0.0005 * ((i % 5) - 2);   // -1 to +1 mm
            if (const auto it = own.find(s); it != own.end()) d.step_m += it->second;
            v.push_back(d);
        }
        ++i;
    }
    return v;
}

fs::path writeNetConfig(const std::string& tag, const std::string& closed_loop) {
    const fs::path p = gnss_test::tempDir() / ("smk_cfg_" + tag + ".json");
    std::ofstream f(p);
    f << "{\n"
         "  \"processing\": {\n"
         "    \"mode\": \"ppp-rtk-network\",\n"
         "    \"active_systems\": [ \"GPS\" ],\n"
         "    \"signal_priorities\": { \"GPS\": \"WC\" }\n"
         "  },\n"
         "  \"network\": {\n"
         "    \"clock_datum_station\": \"AAAA\",\n"
      << closed_loop <<
         "    \"stations\": [\n"
         "      { \"name\": \"AAAA\", \"position_ecef\": [ -2493304.99, -4655214.79, 3565497.67 ] },\n"
         "      { \"name\": \"BBBB\", \"position_ecef\": [ -2281621.75, -1453585.08, 5756964.89 ] }\n"
         "    ]\n"
         "  }\n"
         "}\n";
    f.close();
    return p;
}

}  // namespace

TEST(MarkKeepDecision, AMarkWithoutAProductStepIsKept) {
    const auto v = decideMarkKeep(epoch({ "G06" }, { { "G06", 0.0018 } }));   // the WUH2 mark: 1.8 mm
    ASSERT_EQ(v.size(), 1u);
    EXPECT_EQ(v[0].sat, "G06");
    EXPECT_TRUE(v[0].keep);
    EXPECT_EQ(v[0].why, MarkKeepRefusal::None);
    EXPECT_GT(v[0].residual_cyc, 0.0);
    EXPECT_LT(v[0].residual_cyc, 0.02);
}

TEST(MarkKeepDecision, AMarkWithARealStepIsRefused) {
    auto s = epoch({ "G21" });
    for (auto& d : s)   // the pivot's phase biases move by one cycle of each signal
        if (d.sat == "G21") d.step_m += (d.signal == "L1C" ? kL1 : kL2);
    const auto v = decideMarkKeep(s);
    ASSERT_EQ(v.size(), 1u);
    EXPECT_FALSE(v[0].keep);
    EXPECT_EQ(v[0].why, MarkKeepRefusal::OverBound);
    EXPECT_NEAR(v[0].residual_cyc, 1.0, 0.02);
}

TEST(MarkKeepDecision, TheBoundIsSixRobustSigmasOfTheUnmarkedSteps) {
    // The quiet epoch: unmarked steps -1 to +1 mm, median 0, MAD 0.5 mm, so the bound is
    // 6 x 1.4826 x 0.5 mm = 4.45 mm on either signal; G06 sits at -0.5 mm plus its own step.
    const double bound_m = kMarkKeepSigmaFactor * 1.4826 * 0.0005;
    const auto q = decideMarkKeep(epoch({ "G06" }));
    ASSERT_EQ(q.size(), 1u);
    EXPECT_NEAR(q[0].bound_cyc, bound_m / kL1, 1e-9);   // the largest residual is on L1C
    // Just under and just over the bound on L1C.
    EXPECT_TRUE(decideMarkKeep(epoch({ "G06" }, { { "G06", 0.0005 + 0.95 * bound_m } }))[0].keep);
    const auto over = decideMarkKeep(epoch({ "G06" }, { { "G06", 0.0005 + 1.05 * bound_m } }));
    EXPECT_FALSE(over[0].keep);
    EXPECT_EQ(over[0].why, MarkKeepRefusal::OverBound);
}

TEST(MarkKeepDecision, EachSignalGroupHasItsOwnScale) {
    // L2W four times noisier than L1C: a 6 mm step of G06 on L1C alone is refused (bound 4.45 mm),
    // on L2W alone kept (bound 17.8 mm).
    auto build = [](const char* stepped) {
        auto s = epoch({ "G06" });
        for (auto& d : s) {
            if (d.signal == std::string("L2W")) d.step_m *= 4.0;
            if (d.sat == "G06" && d.signal == std::string(stepped)) d.step_m += 0.006;
        }
        return s;
    };
    const auto l1 = decideMarkKeep(build("L1C"));
    EXPECT_FALSE(l1[0].keep);
    EXPECT_EQ(l1[0].why, MarkKeepRefusal::OverBound);
    EXPECT_TRUE(decideMarkKeep(build("L2W"))[0].keep);
}

TEST(MarkKeepDecision, TheBoundFollowsTheEpochsOwnScatter) {
    // A noisy epoch: the unmarked steps spread -8 to +8 mm (robust sigma 5.9 mm, so six sigmas
    // are 0.187 cycle on L1C); G06 sits at -4 mm plus its own step.
    auto noisy = [](double own_m, double scale) {
        auto s = epoch({ "G06" });
        for (auto& d : s) {
            d.step_m *= scale;
            if (d.sat == "G06") d.step_m += own_m;
        }
        return s;
    };
    const auto a = decideMarkKeep(noisy(0.004 + 0.07 * kL1, 8.0));   // 0.07 cycle: kept
    ASSERT_EQ(a.size(), 1u);
    EXPECT_TRUE(a[0].keep);
    EXPECT_NEAR(a[0].residual_cyc, 0.07, 1e-9);
    EXPECT_NEAR(a[0].bound_cyc, kMarkKeepSigmaFactor * 1.4826 * 0.004 / kL1, 1e-9);
    const auto b = decideMarkKeep(noisy(0.004 + 0.25 * kL1, 8.0));   // 0.25 cycle: refused
    EXPECT_FALSE(b[0].keep);
    EXPECT_EQ(b[0].why, MarkKeepRefusal::OverBound);
}

TEST(MarkKeepDecision, AGroupWithoutAScaleTestsNothing) {
    // Every unmarked step equal: zero spread, no scale, so the marked satellite is refused as
    // no_scale (not judged against a number of its own), whatever its step.
    auto s = epoch({ "G06" });
    for (auto& d : s) d.step_m = (d.sat == "G06") ? 0.0 : 0.002;
    const auto v = decideMarkKeep(s);
    ASSERT_EQ(v.size(), 1u);
    EXPECT_FALSE(v[0].keep);
    EXPECT_EQ(v[0].why, MarkKeepRefusal::NoScale);
    EXPECT_EQ(v[0].bound_cyc, 0.0);
}

TEST(MarkKeepDecision, TheReferenceIsTheMedianOfTheUnmarkedSatellites) {
    // A common step of every satellite (a clock datum move) leaves the marked one clean.
    const auto a = decideMarkKeep(epoch({ "G06" }, {}, 1.896));
    ASSERT_EQ(a.size(), 1u);
    EXPECT_TRUE(a[0].keep);
    // Two marked satellites, one with its own step: each is judged against the unmarked ones.
    const auto b = decideMarkKeep(epoch({ "G06", "G25" }, { { "G25", 0.30 } }));
    ASSERT_EQ(b.size(), 2u);
    EXPECT_EQ(b[0].sat, "G06");
    EXPECT_TRUE(b[0].keep);
    EXPECT_EQ(b[1].sat, "G25");
    EXPECT_FALSE(b[1].keep);
    EXPECT_EQ(b[1].why, MarkKeepRefusal::OverBound);
}

TEST(MarkKeepDecision, AnUnsettledMarkedSignalIsRefused) {
    auto s = epoch({ "G06" });
    for (auto& d : s) if (d.sat == "G06" && d.signal == "L2W") d.settled = false;
    const auto v = decideMarkKeep(s);
    EXPECT_FALSE(v[0].keep);
    EXPECT_EQ(v[0].why, MarkKeepRefusal::Unsettled);
    // An unmarked unsettled satellite is not judged and still serves as a reference.
    auto t = epoch({ "G06" });
    for (auto& d : t) if (d.sat == "G09") d.settled = false;
    EXPECT_TRUE(decideMarkKeep(t)[0].keep);
}

TEST(MarkKeepDecision, NoHistoryAndTooFewReferenceSatellitesRefuse) {
    auto s = epoch({ "G06" });
    for (auto& d : s) if (d.sat == "G06" && d.signal == "L1C") d.has_step = false;
    auto v = decideMarkKeep(s);
    EXPECT_FALSE(v[0].keep);
    EXPECT_EQ(v[0].why, MarkKeepRefusal::NoHistory);

    auto t = epoch({ "G06" });
    int n = 0;
    for (auto& d : t)   // leave 3 unmarked satellites with a step on L1C
        if (d.sat != "G06" && d.signal == "L1C" && ++n > 3) d.has_step = false;
    v = decideMarkKeep(t);
    EXPECT_FALSE(v[0].keep);
    EXPECT_EQ(v[0].why, MarkKeepRefusal::NoScale);
    EXPECT_TRUE(decideMarkKeep(t, kMarkKeepSigmaFactor, 3)[0].keep);
}

TEST(MarkKeepDecision, HalfTheSatellitesMarkedIsADatumChange) {
    const auto v = decideMarkKeep(epoch({ "G05", "G06", "G09", "G11", "G12" }));   // 5 of 9
    ASSERT_EQ(v.size(), 5u);
    for (const auto& x : v) {
        EXPECT_FALSE(x.keep);
        EXPECT_EQ(x.why, MarkKeepRefusal::DatumWide);
    }
    // Four of nine is not.
    for (const auto& x : decideMarkKeep(epoch({ "G05", "G06", "G09", "G11" }))) EXPECT_TRUE(x.keep);
    // One marked satellite of two is one satellite, not a datum change (needs at least two marked);
    // its one reference step has no spread, so it is refused for want of a scale.
    std::vector<MarkKeepSample> two;
    for (const auto& d : epoch({ "G06" })) if (d.sat == "G06" || d.sat == "G05") two.push_back(d);
    const auto w = decideMarkKeep(two, kMarkKeepSigmaFactor, 1);
    ASSERT_EQ(w.size(), 1u);
    EXPECT_FALSE(w[0].keep);
    EXPECT_EQ(w[0].why, MarkKeepRefusal::NoScale);
}

TEST(MarkKeepDecision, NoMarkGivesNoVerdict) {
    EXPECT_TRUE(decideMarkKeep(epoch({})).empty());
    EXPECT_TRUE(decideMarkKeep({}).empty());
    EXPECT_STREQ(markKeepRefusalName(MarkKeepRefusal::OverBound), "over_bound");
    EXPECT_STREQ(markKeepRefusalName(MarkKeepRefusal::DatumWide), "datum_wide");
    EXPECT_STREQ(markKeepRefusalName(MarkKeepRefusal::NoScale), "no_scale");
}

TEST(MarkKeepDecision, TheUserKeyIsDerivedIntoTheConsumer) {
    LogManager log; GnssConfig cfg;
    const fs::path p = writeNetConfig("keep", "    \"closed_loop\": { \"mark_keep_unstepped\": true },\n");
    ASSERT_TRUE(cfg.loadFromJson(p, log));
    EXPECT_TRUE(cfg.getNetworkConfig().closed_loop.mark_keep_unstepped);
    EXPECT_FALSE(cfg.ssrMarkKeepUnstepped()) << "the producer itself does not react";
    EXPECT_TRUE(cfg.deriveClosedLoopConsumerConfig().ssrMarkKeepUnstepped());
    std::error_code ec; fs::remove(p, ec);

    GnssConfig off;
    const fs::path q = writeNetConfig("keepoff", "");
    ASSERT_TRUE(off.loadFromJson(q, log));
    EXPECT_FALSE(off.getNetworkConfig().closed_loop.mark_keep_unstepped);
    EXPECT_FALSE(off.deriveClosedLoopConsumerConfig().ssrMarkKeepUnstepped());
    fs::remove(q, ec);
}

}  // namespace GnssProcessor
