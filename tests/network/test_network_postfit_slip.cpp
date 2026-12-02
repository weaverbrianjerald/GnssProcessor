/**
 * @file test_network_postfit_slip.cpp
 * @brief The post-fit slip flag's arithmetic (include/network/qc/PostFitSlip.hpp, card PSF): the projection on the
 *        direction the slant ionosphere cannot absorb; the pass's cross-section (steps of links seen at the previous
 *        epoch, freed and dispatched links out); the identification of the worst link beyond Student's t critical
 *        value; a station-wide step named, not flagged link by link; the commit of the links' last projections.
 */

#include <gtest/gtest.h>

#include "network/qc/PostFitSlip.hpp"

#include <cmath>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace GnssProcessor;

namespace {

constexpr double kL1 = 0.19029367279836487;   // GPS L1 (m)
constexpr double kL2 = 0.24421021342456825;   // GPS L2 (m)

PostFitSlipSample sample(int sta, const std::string& sat, double el, double p) {
    PostFitSlipSample s;
    s.sta = sta;
    s.sat = sat;
    s.elev_deg = el;
    s.p_m = p;
    return s;
}

std::string satName(int k) { return (k < 10 ? "G0" : "G") + std::to_string(k); }

/// 30 stations x 8 satellites at 40 degrees, every link seen 30 s before @p t with p = 0: the state, and this epoch's
/// samples with small steps of varied size (+-0.3 to 1.2 mm); @p bump adds to chosen links' steps.
struct Bed {
    PostFitSlipState st;
    std::vector<PostFitSlipSample> now;
};
Bed bed(double t) {
    Bed b;
    for (int s = 0; s < 30; ++s)
        for (int k = 1; k <= 8; ++k) {
            b.st.last_p[{s, satName(k)}] = {t - 30.0, 0.0};
            const double step = 0.0003 * (1.0 + ((s * 7 + k * 3) % 4)) * (((s + k) % 2) ? 1.0 : -1.0);
            b.now.push_back(sample(s, satName(k), 40.0, step));
        }
    return b;
}

}  // namespace

TEST(PostFitSlip, AnIonosphereShapedResidualProjectsToZero) {
    // The slant ionosphere enters the phases as -(1, mu2) I: no component along u.
    const double mu2 = (kL2 / kL1) * (kL2 / kL1);
    EXPECT_NEAR(postFitSlipProjection(-0.01, -0.01 * mu2, kL1, kL2), 0.0, 1e-15);
    // The (+4, +5) slip's residual left after the ionosphere: 16.9 mm along u.
    const double r1 = 4 * kL1, r2 = 5 * kL2;
    const double t = (r1 + mu2 * r2) / (1 + mu2 * mu2);   // the part the ionosphere absorbs
    EXPECT_NEAR(std::abs(postFitSlipProjection(r1 - t, r2 - mu2 * t, kL1, kL2)), 0.0169, 2e-4);
}

TEST(PostFitSlip, TheWorstStepBeyondTheCriticalValueIsIdentified) {
    const double t = 1.0e6;
    Bed b = bed(t);
    b.now[17].p_m += 0.011;   // the (+4, +5) slip's 11 mm at one link
    const PostFitSlipCross cs = postFitSlipCrossSection(b.st, b.now, {}, t, true);
    ASSERT_TRUE(cs.formed);
    EXPECT_FALSE(cs.cold);   // 240 links: the degrees of freedom are estimated
    EXPECT_EQ(cs.rows.size(), 240u);
    const auto pick = postFitSlipSelect(cs);
    ASSERT_TRUE(pick.has_value());
    EXPECT_EQ(pick->sta, b.now[17].sta);
    EXPECT_EQ(pick->sat, b.now[17].sat);
    EXPECT_GT(pick->v, cs.crit);
    // Without the slip nothing is identified.
    Bed c = bed(t);
    EXPECT_FALSE(postFitSlipSelect(postFitSlipCrossSection(c.st, c.now, {}, t, true)).has_value());
}

TEST(PostFitSlip, FreedDispatchedAndUnsteppedLinksAreNeitherTestedNorReferenced) {
    const double t = 1.0e6;
    Bed b = bed(t);
    b.now[0].freed = true;
    b.now[0].p_m += 1.0;                                   // a detector's slip: not tested
    b.now[1].p_m += 1.0;                                   // dispatched in an earlier pass: not tested
    b.st.last_p.erase({b.now[2].sta, b.now[2].sat});       // not seen at the previous epoch: no step
    const std::set<std::pair<int, std::string>> dispatched = {{b.now[1].sta, b.now[1].sat}};
    const PostFitSlipCross cs = postFitSlipCrossSection(b.st, b.now, dispatched, t, true);
    EXPECT_EQ(cs.rows.size(), 237u);
    EXPECT_FALSE(postFitSlipSelect(cs).has_value());
}

TEST(PostFitSlip, AStationWideStepIsNamedNotFlaggedLinkByLink) {
    const double t = 1.0e6;
    Bed b = bed(t);
    for (auto& s : b.now) {
        s.p_m *= 1.0 + 0.07 * (s.sta % 9);   // stations differ in noise, as on real data
        if (s.sta == 4) s.p_m += 0.060;      // every link of station 4 steps by 60 mm
    }
    const PostFitSlipCross cs = postFitSlipCrossSection(b.st, b.now, {}, t, true);
    ASSERT_TRUE(cs.formed);
    EXPECT_EQ(cs.station_wide.count(4), 1u);
    EXPECT_FALSE(postFitSlipSelect(cs).has_value());   // its links are not identified one by one
}

TEST(PostFitSlip, TheCommitKeepsTheLastProjectionsAndCountsTheSamples) {
    const double t = 1.0e6;
    Bed b = bed(t);
    b.now[0].freed = true;
    b.st.last_p.erase({b.now[2].sta, b.now[2].sat});
    postFitSlipCommit(b.st, b.now, t);
    EXPECT_EQ(b.st.counters.samples, 240);
    EXPECT_EQ(b.st.counters.freed_skip, 1);
    EXPECT_EQ(b.st.counters.no_step, 1);
    EXPECT_DOUBLE_EQ(b.st.last_p.at({b.now[5].sta, b.now[5].sat}).first, t);
    EXPECT_DOUBLE_EQ(b.st.last_p.at({b.now[5].sta, b.now[5].sat}).second, b.now[5].p_m);
}

TEST(PostFitSlip, AHeldLinkBeyondTheCriticalValueIsLeftToTheHeldLinkMonitor) {
    // The same 11 mm step on a held link: it stays in the reference and is not identified (the held-link monitor owns
    // holds); on a float link it is.
    const double t = 1.0e6;
    Bed b = bed(t);
    b.now[17].p_m += 0.011;
    b.now[17].held = true;
    const PostFitSlipCross cs = postFitSlipCrossSection(b.st, b.now, {}, t, true);
    EXPECT_EQ(cs.rows.size(), 240u);
    EXPECT_FALSE(postFitSlipSelect(cs).has_value());
}

TEST(PostFitSlip, ALaterPassOfAnEpochReplacesItsValuesInThePool) {
    const double t = 1.0e6;
    Bed b = bed(t);
    postFitSlipCrossSection(b.st, b.now, {}, t, true);
    postFitSlipCrossSection(b.st, b.now, {}, t, false);
    EXPECT_EQ(b.st.pool.epochs.size(), 1u);
}
