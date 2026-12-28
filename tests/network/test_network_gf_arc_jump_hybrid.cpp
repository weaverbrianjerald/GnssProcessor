/**
 * @file test_network_gf_arc_jump_hybrid.cpp
 * @brief The hybrid form of the geometry-free jump trigger (network.cycle_slip.gf_arc_jump_hybrid_m, card GFI2):
 *        its p-value, the leave-one-out centre and scale, and the drain on a hand-built station.
 *
 * The hybrid form decides each step by the joint statistic's p-value at alpha 1e-3, each term in the line of
 * sight's own variance (Student t with m degrees of freedom) once it holds m unflagged values and before that in
 * the station's same-epoch cross-section.  Cases: the p-value of no step, of a (4, 5) slip and with no term; the
 * p-value falling as a step grows; the leave-one-out centre and scale against hand values and below three others;
 * on a station: the cold terms before m values and the own variance after, a (4, 5) slip freed on a quiet
 * ionosphere and under a burst, the burst alone not freed, a step no integer pair fits not freed, and the flagged
 * step kept out of the own history.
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
#include <optional>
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
constexpr int    kM      = 10;
constexpr const char* kSta    = "HYBR00XXX";
constexpr const char* kTarget = "G14";
const double kNaN = std::numeric_limits<double>::quiet_NaN();

/// The slip steps of GPS L1 and L2, the pair of every line of sight of this file.
const GfSlipSteps& gps() { return gfSlipSteps(kF1, kF2); }

double ifStep(int n1, int n2) {
    const double g1 = kF1 * kF1 / (kF1 * kF1 - kF2 * kF2), g2 = kF2 * kF2 / (kF1 * kF1 - kF2 * kF2);
    return g1 * kLam1 * n1 - g2 * kLam2 * n2;
}

std::shared_ptr<spdlog::logger> nullLogger() {
    return std::make_shared<spdlog::logger>("test_gf_hybrid", std::make_shared<spdlog::sinks::null_sink_mt>());
}

/// One station with eight dual-band arcs; only the target carries live ambiguities (L1C, L2W).
struct HybStation {
    LogManager                 log_manager;
    GnssConfig                 config;
    std::vector<NetStation>    stations;
    std::vector<bool>          present{true};
    std::set<std::pair<int, std::string>> carry_slipped_ambs;
    SlipQcChannel              qc;
    RelevelEpochState          relevel;
    std::map<std::tuple<int, std::string, std::string>, RelevelPend> pends;
    SyncedEpoch                se;
    NetworkRunTraces           traces{gnss_test::tempDir() / "gnss_gf_hybrid_test_unused"};
    std::shared_ptr<spdlog::logger> log{nullLogger()};
    std::vector<std::string>   sats{"G02", "G05", "G07", "G09", "G13", "G21", "G27", kTarget};
    std::map<std::string, double> gf, mw;
    int                        k{0};
    std::optional<double>      target_if;   ///< The target's whole ionosphere-free value in place of its noise.

    explicit HybStation(int m) {
        stations.emplace_back();
        stations.front().name = kSta;
        stations.front().params = startStationParams(config, Eigen::Vector3d::Zero());
        gnss_test::bornAmbiguity(stations.front().params, kTarget, "L1C");
        gnss_test::bornAmbiguity(stations.front().params, kTarget, "L2W");
        qc.params.gf_jump.armed    = true;
        qc.params.gf_jump.floor_m  = 0.04;
        qc.params.gf_jump.k        = 6.0;
        qc.params.gf_jump.hybrid_m = m;
        qc.hist.resize(1);
        se.time = GnssTime{2420, 172800.0};
        for (std::size_t i = 0; i < sats.size(); ++i) {
            gf[sats[i]] = -3.0 + 0.1 * static_cast<double>(i);
            mw[sats[i]] = -20.0 + static_cast<double>(i);
        }
    }

    /// One epoch: each arc's GF moves by an ionospheric step of size up to @p iono (an arc-specific phase), plus
    /// 1 mm of noise; the MW by 5 cm of noise; the target's GF, MW and IF-TD sample by @p d_gf, @p d_mw, @p d_if.
    void epoch(double iono, double d_gf = 0.0, double d_mw = 0.0, double d_if = 0.0, bool with_if = true) {
        se.time.tow += kEpochS;
        ++qc.epoch_idx;
        qc.epoch.reset(1);
        int j = 0;
        for (const std::string& sat : sats) {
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
                qc.epoch.if_td_sample[{0, sat, "L1C_L2W"}] = {
                    sat == kTarget && target_if ? *target_if : 0.002 * std::sin(1.1 * k + j) + (sat == kTarget ? d_if : 0.0),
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
    const GfArcJumpArc& targetArc() { return qc.hist[0].gf_arcs[kTarget]; }
};

}  // namespace

TEST(GfArcJumpHybrid, PValueOfNoStepIsLargeAndOfAFourFiveSlipIsTiny) {
    const double s[3]  = {0.01, 0.15, 0.006};
    const double nu[3] = {10.0, 10.0, 10.0};
    const double y0[3] = {0.0, 0.0, 0.0};
    EXPECT_GT(gfArcJumpHybridPValue(gps(), y0, s, nu), 0.5);
    const double y45[3] = {4 * kLam1 - 5 * kLam2, kLamWl * (4 - 5), ifStep(4, 5)};
    double T = kNaN;
    EXPECT_LT(gfArcJumpHybridPValue(gps(), y45, s, nu, &T), 1e-6);
    EXPECT_GT(T, 100.0);
    const double none[3] = {kNaN, kNaN, kNaN};
    EXPECT_TRUE(std::isnan(gfArcJumpHybridPValue(gps(), y0, none, nu)));
}

TEST(GfArcJumpHybrid, PValueFallsAsTheStepGrows) {
    const double s[3]  = {0.01, kNaN, 0.006};
    const double nu[3] = {10.0, 10.0, 10.0};
    double last = 2.0;
    for (int n = 1; n <= 4; ++n) {
        const double y[3] = {n * (kLam1 - kLam2), 0.0, ifStep(n, n)};
        const double p = gfArcJumpHybridPValue(gps(), y, s, nu);
        EXPECT_LE(p, last) << n;
        last = p;
    }
    EXPECT_LT(last, 1e-3);
}

TEST(GfArcJumpHybrid, LeaveOneOutCentreAndScaleMatchHandValues) {
    double med = 0.0, s = 0.0;
    // Others of index 3: {1, 2, 3}: median 2, MAD 1.
    EXPECT_EQ(gfArcJumpLooCentreScale({1.0, 2.0, 3.0, 10.0}, 3, med, s), 3u);
    EXPECT_DOUBLE_EQ(med, 2.0);
    EXPECT_NEAR(s, 1.4826 * std::sqrt(1.0 + 3.14159265358979323846 / 6.0), 1e-12);
    // Two others: below kGfArcJumpHybridMinOthers.
    EXPECT_EQ(gfArcJumpLooCentreScale({1.0, 2.0, 10.0}, 2, med, s), 2u);
    EXPECT_TRUE(std::isnan(med));
    EXPECT_TRUE(std::isnan(s));
}

TEST(GfArcJumpHybrid, ColdTermsComeFirstAndTheOwnVarianceAfterMValues) {
    HybStation st(kM);
    for (int e = 0; e < 5; ++e) st.epoch(0.002);
    EXPECT_GT(st.qc.counters.gf_jump.hybrid_terms_cold, 0);
    EXPECT_EQ(st.qc.counters.gf_jump.hybrid_terms_warm, 0);
    EXPECT_GT(st.qc.counters.gf_jump.hybrid_fits, 0);
    for (int e = 0; e < 20; ++e) st.epoch(0.002);
    EXPECT_GT(st.qc.counters.gf_jump.hybrid_terms_warm, 0);
    EXPECT_EQ(st.targetArc().hyb_gf.size(), static_cast<std::size_t>(kM));
}

TEST(GfArcJumpHybrid, DrainFreesAFourFiveSlipOnAQuietIonosphereAndUnderABurst) {
    for (const double iono : {0.002, 0.08}) {
        HybStation st(kM);
        for (int e = 0; e < 40; ++e) st.epoch(iono);
        EXPECT_FALSE(st.targetFreed()) << iono;
        st.epoch(iono, 4 * kLam1 - 5 * kLam2, kLamWl * (4 - 5), ifStep(4, 5));
        EXPECT_TRUE(st.targetFreed()) << iono;
        EXPECT_GT(st.qc.counters.gf_jump.joint_tests, 0);
    }
}

TEST(GfArcJumpHybrid, DrainDoesNotFreeABurstAlone) {
    HybStation st(kM);
    int freed = 0;
    for (int e = 0; e < 80; ++e) {
        st.epoch(0.08);
        freed += (e >= 2 * kM && st.targetFreed()) ? 1 : 0;
    }
    EXPECT_EQ(freed, 0);
}

TEST(GfArcJumpHybrid, AStepNoIntegerPairFitsIsNotASlip) {
    // A step at 0.45 of a (1, 1) slip in the geometry-free and ionosphere-free terms: no slip is rejected (it lies far
    // along the slip's direction), but the slip explains it no better than no slip (T = -0.1 d^2 <= 0), so nothing is
    // freed and the reject is counted.
    HybStation st(kM);
    for (int e = 0; e < 30; ++e) st.epoch(0.002);
    st.epoch(0.002, 0.45 * (kLam1 - kLam2), 0.0, 0.45 * ifStep(1, 1));
    EXPECT_FALSE(st.targetFreed());
    EXPECT_GT(st.qc.counters.gf_jump.hybrid_rejects_no_pair, 0);
}

TEST(GfArcJumpHybrid, AFlaggedStepStaysOutOfTheOwnHistory) {
    HybStation st(kM);
    for (int e = 0; e < 30; ++e) st.epoch(0.002);
    const std::deque<double> before = st.targetArc().hyb_gf;
    st.epoch(0.002, 4 * kLam1 - 5 * kLam2, kLamWl * (4 - 5), ifStep(4, 5));
    ASSERT_TRUE(st.targetFreed());
    EXPECT_EQ(st.targetArc().hyb_gf, before);
}

// ---- An own ionosphere-free scale of nothing (gf_arc_jump_own_scale_check) ----

namespace {

/// Thirty quiet epochs, then four in which the target is the middle one of the fit by medians and keeps nothing, as
/// S09000SIM G29 before 276420 s, with a scale of four values.
void fourNothings(HybStation& st) {
    for (int e = 0; e < 30; ++e) st.epoch(0.002);
    for (const double nothing : {-4.0e-6, 0.0, 0.0, 0.0}) {
        st.target_if = nothing;
        st.epoch(0.002);
        ASSERT_FALSE(st.targetFreed());
    }
    st.target_if.reset();
}

}  // namespace

// The least share is the square root of the F law's lower quantile at 0.001.  Beside a known scale that is the chi-square's
// (0.0908 for four degrees); for four and two degrees of freedom it has a closed form, P(F < f) = (2 f / (2 f + 1))^2.
TEST(GfArcJumpOwnScale, TheLeastShareIsTheVarianceRatiosQuantile) {
    const double known = std::numeric_limits<double>::max();
    EXPECT_NEAR(gfArcJumpLeastOwnShare(4, known), std::sqrt(0.0908040 / 4.0), 1e-5);
    const double y = std::sqrt(1.0e-3);
    EXPECT_NEAR(gfArcJumpLeastOwnShare(4, 2.0), std::sqrt(0.5 * y / (1.0 - y)), 1e-8);
    EXPECT_NEAR(gfArcJumpLeastOwnShare(4, 1.0e5), gfArcJumpLeastOwnShare(4, known), 1e-4);
    for (const int m : {4, 20}) {
        EXPECT_LT(gfArcJumpLeastOwnShare(m, 3.0), gfArcJumpLeastOwnShare(m, 10.0));
        EXPECT_LT(gfArcJumpLeastOwnShare(m, 10.0), gfArcJumpLeastOwnShare(m, known));
    }
    EXPECT_EQ(gfArcJumpLeastOwnShare(4, std::numeric_limits<double>::quiet_NaN()), 0.0);
}

// A scale of nothing is impossible beside any noise.  An ordinary one of 5 mm stands at a station whose receiver loses track
// and throws its other lines of sight about by 6 cm, as long as the network lies at some millimetres; and at a station
// quieter than the network its own links are the measure.
TEST(GfArcJumpOwnScale, OnlyAScaleImpossibleBesideStationAndNetworkIsRefused) {
    const double least = gfArcJumpLeastOwnShare(4, 4.0);
    EXPECT_FALSE(gfArcJumpOwnScaleBelieved(2.0e-6, 0.004, 0.004, least));
    EXPECT_FALSE(gfArcJumpOwnScaleBelieved(2.0e-6, 0.061, 0.004, least));
    EXPECT_TRUE(gfArcJumpOwnScaleBelieved(0.0054, 0.061, 0.004, least));
    EXPECT_TRUE(gfArcJumpOwnScaleBelieved(0.0004, 0.001, 0.004, least));
}

// The fault and its mend: an ordinary step of 4.9 mm after four nothings frees a healthy arc; with the check it does not.
TEST(GfArcJumpOwnScale, AnOrdinaryStepAfterFourNothingsFreesNothing) {
    for (const bool check : {false, true}) {
        HybStation st(4);
        st.qc.params.gf_jump.own_scale_check = check;
        fourNothings(st);
        st.target_if = -0.004935;
        st.epoch(0.002);
        EXPECT_EQ(st.targetFreed(), !check);
        if (check) EXPECT_GT(st.qc.counters.gf_jump.hybrid_own_refused, 0);
        else       EXPECT_EQ(st.qc.counters.gf_jump.hybrid_own_refused, 0);
    }
}

// A slip in the same epoch is found with the station's scale as well.
TEST(GfArcJumpOwnScale, ASlipAfterFourNothingsIsStillFound) {
    HybStation st(4);
    st.qc.params.gf_jump.own_scale_check = true;
    fourNothings(st);
    st.epoch(0.002, 4 * kLam1 - 5 * kLam2, kLamWl * (4 - 5), ifStep(4, 5));
    EXPECT_TRUE(st.targetFreed());
}

// Own scales of ordinary noise stand: nothing is refused, and every arc's memory is the same with the check and without it.
TEST(GfArcJumpOwnScale, AnOrdinaryOwnScaleStands) {
    for (const int m : {4, 20}) {
        HybStation off(m), on(m);
        on.qc.params.gf_jump.own_scale_check = true;
        for (int e = 0; e < 80; ++e) {
            off.epoch(0.02);
            on.epoch(0.02);
            ASSERT_EQ(on.targetFreed(), off.targetFreed()) << m << " " << e;
        }
        EXPECT_GT(on.qc.counters.gf_jump.hybrid_terms_warm, 0);
        EXPECT_EQ(on.qc.counters.gf_jump.hybrid_own_refused, 0) << m;
        EXPECT_EQ(on.targetArc().hyb_if, off.targetArc().hyb_if);
    }
}
