/**
 * @file test_network_gf_arc_jump_joint.cpp
 * @brief The joint form of the geometry-free jump trigger (network.cycle_slip.gf_arc_jump_joint_bar, card GFI):
 *        the helpers, the statistic, the split of the per-arc step, and the drain on a hand-built station.
 *
 * The joint form flags a step when the log-likelihood ratio of "a slip (n1, n2)" against "no slip" over the
 * geometry-free step (in the station's disturbance scale), the wide-lane step (in the arc's scale) and the IF-TD
 * centred sample (in its own scale) exceeds the bar.  Cases: the slant factor, the interpolated quantile and the
 * MAD scale against hand values; the statistic on a (4, 5) slip, on no slip, on an ionospheric geometry-free step
 * with and without an ionosphere-free witness, and with no term; the split step equal to the one-call step over a
 * long sequence; on a station: a (4, 5) slip freed on a quiet ionosphere and under a burst, the burst alone not
 * freed (while the present test frees it), and a (2, 2) slip under the burst freed only with its IF-TD sample.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "filter/StateKeySchema.hpp"
#include "logging/LogManager.hpp"
#include "network/diag/RunTraces.hpp"
#include "rinex/MultiRinexSync.hpp"
#include "network/slip/GfArcJump.hpp"
#include "network/slip/SlipQc.hpp"

#include <spdlog/spdlog.h>
#include <spdlog/sinks/null_sink.h>

#include <cmath>
#include <limits>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "../support/StationParamsBuilder.hpp"   // bornAmbiguity
#include "../support/TestTempDir.hpp"

using namespace GnssProcessor;

namespace {

constexpr double kEpochS = 30.0;
constexpr double kC      = 299792458.0;
constexpr double kF1     = 1575.42e6;
constexpr double kF2     = 1227.60e6;
constexpr double kLam1   = kC / kF1;
constexpr double kLam2   = kC / kF2;
constexpr double kLamWl  = kC / (kF1 - kF2);
constexpr double kBar    = 34.8;    // card GFI: alpha = 1e-3 on day 144 of 2026
constexpr const char* kSta    = "JOIN00XXX";
constexpr const char* kTarget = "G14";
const double kNaN = std::numeric_limits<double>::quiet_NaN();

/// The slip steps of GPS L1 and L2, the pair of every line of sight of this file.
const GfSlipSteps& gps() { return gfSlipSteps(kF1, kF2); }

double ifStep(int n1, int n2) {
    const double g1 = kF1 * kF1 / (kF1 * kF1 - kF2 * kF2), g2 = kF2 * kF2 / (kF1 * kF1 - kF2 * kF2);
    return g1 * kLam1 * n1 - g2 * kLam2 * n2;
}

std::shared_ptr<spdlog::logger> nullLogger() {
    return std::make_shared<spdlog::logger>("test_gf_joint", std::make_shared<spdlog::sinks::null_sink_mt>());
}

/// One station with eight dual-band arcs; only the target carries live ambiguities (L1C, L2W).
struct Station8 {
    LogManager                 log_manager;
    GnssConfig                 config;
    std::vector<NetStation>    stations;
    std::vector<bool>          present{true};
    std::set<std::pair<int, std::string>> carry_slipped_ambs;
    SlipQcChannel              qc;
    RelevelEpochState          relevel;
    std::map<std::tuple<int, std::string, std::string>, RelevelPend> pends;
    SyncedEpoch                se;
    NetworkRunTraces           traces{gnss_test::tempDir() / "gnss_gf_joint_test_unused"};
    std::shared_ptr<spdlog::logger> log{nullLogger()};
    std::vector<std::string>   sats{"G02", "G05", "G07", "G09", "G13", "G21", "G27", kTarget};
    std::map<std::string, double> gf, mw;
    int                        k{0};

    explicit Station8(double joint_bar) {
        stations.emplace_back();
        stations.front().name = kSta;
        stations.front().params = startStationParams(config, Eigen::Vector3d::Zero());
        gnss_test::bornAmbiguity(stations.front().params, kTarget, "L1C");
        gnss_test::bornAmbiguity(stations.front().params, kTarget, "L2W");
        qc.params.gf_jump.armed     = true;
        qc.params.gf_jump.floor_m   = 0.04;
        qc.params.gf_jump.k         = 6.0;
        qc.params.gf_jump.joint_bar = joint_bar;
        qc.hist.resize(1);
        se.time = GnssTime{2420, 172800.0};
        for (std::size_t i = 0; i < sats.size(); ++i) {
            gf[sats[i]] = -3.0 + 0.1 * static_cast<double>(i);
            mw[sats[i]] = -20.0 + static_cast<double>(i);
        }
    }

    /// One epoch: each arc's GF moves by an ionospheric step of size up to @p iono (an arc-specific phase, so the
    /// signs differ across arcs and from epoch to epoch), plus 1 mm of noise; the target's GF, MW and IF-TD sample by
    /// @p d_gf, @p d_mw and @p d_if (the IF-TD sample is given only when @p with_if).
    void epoch(double iono, double d_gf = 0.0, double d_mw = 0.0, double d_if = 0.0, bool with_if = false) {
        se.time.tow += kEpochS;
        ++qc.epoch_idx;
        qc.epoch.reset(1);
        int j = 0;
        for (const std::string& sat : sats) {
            // Each arc its own phase: the signs of the arcs' steps are not coherent across the station
            // (different pierce points), as in the recorded burst of 2026 day 146.
            const double step = iono * (0.6 + 0.15 * j) * std::sin(1.9 * k + 2.3 * j)
                              + 0.001 * std::sin(2.1 * k + 0.7 * j);
            gf[sat] += step + (sat == kTarget ? d_gf : 0.0);
            mw[sat] += (sat == kTarget ? d_mw : 0.0) + 0.05 * std::sin(0.9 * k + 1.7 * j);
            RawSlipObs row;
            row.satellite   = sat;
            row.sig1        = "L1C";
            row.sig2        = "L2W";
            row.dual        = true;
            row.gf_m        = gf[sat];
            row.mw_m        = mw[sat];
            row.lambda_wl_m = kLamWl;
            row.f1_hz       = kF1;
            row.f2_hz       = kF2;
            row.elev_deg    = 40.0;
            qc.epoch.rows[0].push_back(row);
            if (with_if)
                qc.epoch.if_td_sample[{0, sat, "L1C_L2W"}] = {0.002 * std::sin(1.1 * k + j) + (sat == kTarget ? d_if : 0.0),
                                                              0.004};
            ++j;
        }
        qc.epoch.computed = true;
        relevel.clear();
        networkSlipDrainGfArcJump(qc, stations, present, /*i_lo=*/0, /*n_sta_total=*/1, /*carry_invariant=*/false,
                                  /*carry_warm=*/true, carry_slipped_ambs, se, traces, log, &relevel, &pends,
                                  /*common_band=*/nullptr);
        ++k;
    }
    bool targetFreed() const {
        return relevel.free_ambs.count({0, StateKeys::makeAmbiguityKey(kTarget, "L1C")}) != 0;
    }
};

}  // namespace

TEST(GfArcJumpJoint, SlantFactorIsOneAtZenithAndGrowsTowardsTheHorizon) {
    EXPECT_NEAR(gfArcJumpSlantFactor(90.0), 1.0, 1e-12);
    EXPECT_GT(gfArcJumpSlantFactor(10.0), 2.5);
    EXPECT_LT(gfArcJumpSlantFactor(10.0), 3.2);
    EXPECT_GT(gfArcJumpSlantFactor(30.0), gfArcJumpSlantFactor(60.0));
}

TEST(GfArcJumpJoint, QuantileInterpolatesLinearlyAndMadScaleMatchesHandValues) {
    EXPECT_NEAR(gfArcJumpQuantile({4.0, 1.0, 3.0, 2.0}, 0.25), 1.75, 1e-12);
    EXPECT_NEAR(gfArcJumpQuantile({4.0, 1.0, 3.0, 2.0}, 0.75), 3.25, 1e-12);
    EXPECT_TRUE(std::isnan(gfArcJumpQuantile({}, 0.5)));
    EXPECT_NEAR(gfArcJumpMadScale({1.0, 2.0, 3.0, 4.0, 100.0}), 1.4826, 1e-12);
    EXPECT_TRUE(std::isnan(gfArcJumpMadScale({})));
}

TEST(GfArcJumpJoint, StatisticSeesASlipAndNotNoise) {
    const double y45[3] = {4 * kLam1 - 5 * kLam2, kLamWl * (4 - 5), ifStep(4, 5)};
    const double s[3]   = {0.02, 0.3, 0.005};
    int n1 = 0, n2 = 0;
    EXPECT_GT(gfArcJumpJointStat(gps(), y45, s, &n1, &n2), 100.0);
    EXPECT_EQ(n1, 4);
    EXPECT_EQ(n2, 5);
    const double y0[3] = {0.0, 0.0, 0.0};
    EXPECT_LE(gfArcJumpJointStat(gps(), y0, s), 0.0);
    const double none[3] = {kNaN, kNaN, kNaN};
    EXPECT_TRUE(std::isnan(gfArcJumpJointStat(gps(), y0, none)));
}

TEST(GfArcJumpJoint, AnIonosphericStepIsNotASlipWhenTheIonosphereFreeStepDisagrees) {
    // The geometry-free step of a (2, 2) slip with no wide-lane and no ionosphere-free step: the ionosphere.
    const double y[3] = {2 * kLam1 - 2 * kLam2, 0.0, 0.0};
    const double s[3] = {0.05, 0.3, 0.005};
    EXPECT_LT(gfArcJumpJointStat(gps(), y, s), kBar);
    // The same with the (2, 2) ionosphere-free step: a slip.
    const double ys[3] = {2 * kLam1 - 2 * kLam2, 0.0, ifStep(2, 2)};
    EXPECT_GT(gfArcJumpJointStat(gps(), ys, s), kBar);
}

TEST(GfArcJumpJoint, SplitStepEqualsTheOneCallStep) {
    GfArcJumpParams p;
    p.armed = true;
    p.floor_m = 0.04;
    p.k = 6.0;
    GfArcJumpArc a, b;
    double gf = 1.0;
    for (int e = 0; e < 300; ++e) {
        gf += 0.03 * std::sin(0.37 * e) + ((e % 41 == 0) ? 0.19 : 0.0) + ((e % 13 == 5) ? 0.06 : 0.0);
        const long long idx = (e == 150) ? e + 1 : e;   // one gap restarts both arcs
        const GfArcJumpVerdict va = gfArcJumpStep(a, idx, 30.0 * idx, "L1C", "L2W", gf, p);
        GfArcJumpVerdict vb = gfArcJumpAdvance(b, idx, 30.0 * idx, "L1C", "L2W", gf, p);
        gfArcJumpSettle(b, vb, vb.flagged, p);
        ASSERT_EQ(va.tested, vb.tested) << e;
        ASSERT_EQ(va.flagged, vb.flagged) << e;
        ASSERT_EQ(va.reseeded, vb.reseeded) << e;
        ASSERT_EQ(va.r_m, vb.r_m) << e;
        ASSERT_EQ(a.ref_step_m, b.ref_step_m) << e;
        ASSERT_EQ(a.flag_run, b.flag_run) << e;
        ASSERT_EQ(a.clean_r, b.clean_r) << e;
    }
}

TEST(GfArcJumpJoint, DrainFreesAFourFiveSlipOnAQuietIonosphereAndUnderABurst) {
    for (const double iono : {0.002, 0.08}) {
        Station8 st(kBar);
        for (int e = 0; e < 40; ++e) st.epoch(iono);
        EXPECT_FALSE(st.targetFreed()) << iono;
        st.epoch(iono, 4 * kLam1 - 5 * kLam2, kLamWl * (4 - 5), ifStep(4, 5), /*with_if=*/false);
        EXPECT_TRUE(st.targetFreed()) << iono;
        EXPECT_GT(st.qc.counters.gf_jump.joint_tests, 0);
    }
}

TEST(GfArcJumpJoint, DrainDoesNotFreeABurstThePresentTestFrees) {
    int freed_joint = 0, freed_present = 0;
    {
        Station8 st(kBar);
        for (int e = 0; e < 80; ++e) {
            st.epoch(0.08);
            freed_joint += st.targetFreed() ? 1 : 0;
        }
    }
    {
        Station8 st(0.0);
        for (int e = 0; e < 80; ++e) {
            st.epoch(0.08);
            freed_present += st.targetFreed() ? 1 : 0;
        }
    }
    EXPECT_EQ(freed_joint, 0);
    EXPECT_GT(freed_present, 0);
}

TEST(GfArcJumpJoint, DrainFreesATwoTwoSlipUnderABurstOnlyWithItsIonosphereFreeSample) {
    {
        Station8 st(kBar);
        for (int e = 0; e < 40; ++e) st.epoch(0.08, 0.0, 0.0, 0.0, /*with_if=*/true);
        st.epoch(0.08, 2 * kLam1 - 2 * kLam2, 0.0, ifStep(2, 2), /*with_if=*/true);
        EXPECT_TRUE(st.targetFreed());
        EXPECT_GT(st.qc.counters.gf_jump.joint_flags_if, 0);
    }
    {
        Station8 st(kBar);
        for (int e = 0; e < 40; ++e) st.epoch(0.08);
        st.epoch(0.08, 2 * kLam1 - 2 * kLam2, 0.0, 0.0, /*with_if=*/false);
        EXPECT_FALSE(st.targetFreed());
    }
}
