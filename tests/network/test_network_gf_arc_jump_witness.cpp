/**
 * @file test_network_gf_arc_jump_witness.cpp
 * @brief The witness rule of the geometry-free jump trigger (network.cycle_slip.gf_arc_jump_witness_k,
 *        card GFB): the helpers, the per-arc evidence, and the drain on a hand-built station of seven arcs.
 *
 * A flag whose |r| is at most k times the station's ionospheric scale (the median over its tested arcs of
 * 1.4826 MAD of each arc's last 20 GF steps) stands only with a second witness (IF-TD above half its bar,
 * loss of lock, or MW half a wide-lane cycle off its median).  Cases: a one-cycle step on both bands on a
 * quiet station is flagged; the same station under a burst-like ionosphere (every arc's GF step alternating
 * by 5 cm) with no step is not; a wide-lane step is flagged on both; with the rule off the burst frees as
 * before.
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
#include <deque>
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
constexpr double kLam1   = 0.19029367279836487;   // GPS L1 (m)
constexpr double kLam2   = 0.24421021342456825;   // GPS L2 (m)
constexpr double kLamWl  = 0.8619184;             // GPS L1/L2 wide lane (m)
constexpr const char* kSta    = "WITN00XXX";
constexpr const char* kTarget = "G14";

std::shared_ptr<spdlog::logger> nullLogger() {
    return std::make_shared<spdlog::logger>("test_gf_witness", std::make_shared<spdlog::sinks::null_sink_mt>());
}

/// One station with seven dual-band arcs; only the target carries live ambiguities (L1C, L2W).
struct Station7 {
    LogManager                 log_manager;
    GnssConfig                 config;
    std::vector<NetStation>    stations;
    std::vector<bool>          present{true};
    std::set<std::pair<int, std::string>> carry_slipped_ambs;
    SlipQcChannel              qc;
    RelevelEpochState          relevel;
    std::map<std::tuple<int, std::string, std::string>, RelevelPend> pends;
    SyncedEpoch                se;
    NetworkRunTraces           traces{gnss_test::tempDir() / "gnss_gf_witness_test_unused"};
    std::shared_ptr<spdlog::logger> log{nullLogger()};
    std::vector<std::string>   sats{"G02", "G05", "G07", "G09", "G13", "G21", kTarget};
    std::map<std::string, double> gf, mw;
    int                        k{0};

    explicit Station7(double witness_k) {
        stations.emplace_back();
        stations.front().name = kSta;
        stations.front().params = startStationParams(config, Eigen::Vector3d::Zero());
        gnss_test::bornAmbiguity(stations.front().params, kTarget, "L1C");
        gnss_test::bornAmbiguity(stations.front().params, kTarget, "L2W");
        qc.params.gf_jump.armed     = true;
        qc.params.gf_jump.witness_k = witness_k;
        qc.hist.resize(1);
        se.time = GnssTime{2420, 172800.0};
        for (std::size_t i = 0; i < sats.size(); ++i) {
            gf[sats[i]] = -3.0 + 0.1 * static_cast<double>(i);
            mw[sats[i]] = -20.0 + static_cast<double>(i);
        }
    }

    /// One epoch: every arc's GF moves by @p iono_step (sign alternating by epoch when @p alternate), the
    /// target's GF and MW by @p d_gf and @p d_mw in addition; every row carries the loss-of-lock digit @p lli.
    void epoch(double iono_step, bool alternate, double d_gf = 0.0, double d_mw = 0.0, int lli = 0) {
        se.time.tow += kEpochS;
        ++qc.epoch_idx;
        qc.epoch.reset(1);
        // Alternating: the sign flips every epoch and the size wanders by 30 % (a strictly two-valued
        // series would give a zero MAD whenever the window holds unequal counts of each sign).
        const double s = alternate ? ((k % 2 == 0) ? 1.0 : -1.0) * iono_step * (1.0 + 0.3 * std::sin(1.3 * k))
                                   : iono_step;
        for (const std::string& sat : sats) {
            gf[sat] += s + (sat == kTarget ? d_gf : 0.0);
            mw[sat] += (sat == kTarget ? d_mw : 0.0) + 0.02 * std::sin(0.9 * k + sat[2]);
            RawSlipObs row;
            row.satellite   = sat;
            row.sig1        = "L1C";
            row.sig2        = "L2W";
            row.dual        = true;
            row.gf_m        = gf[sat];
            row.mw_m        = mw[sat];
            row.lambda_wl_m = kLamWl;
            row.elev_deg    = 40.0;
            row.lli1        = lli;
            qc.epoch.rows[0].push_back(row);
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
    const GfArcJumpCounters& C() const { return qc.counters.gf_jump; }
};

}  // namespace

// ---- Helpers ----

TEST(GfArcJumpWitness, TheMedianAveragesTheTwoMiddleValuesOfAnEvenCount) {
    EXPECT_DOUBLE_EQ(gfArcJumpMedian({3.0, 1.0, 2.0}), 2.0);
    EXPECT_DOUBLE_EQ(gfArcJumpMedian({4.0, 1.0, 3.0, 2.0}), 2.5);
    EXPECT_TRUE(std::isnan(gfArcJumpMedian({})));
}

TEST(GfArcJumpWitness, TheStepScaleNeedsTenStepsAndIsTheScaledMad) {
    std::deque<double> s;
    for (int i = 0; i < 9; ++i) s.push_back(i % 2 == 0 ? 0.05 : -0.05);
    EXPECT_TRUE(std::isnan(gfArcJumpStepScale(s)));
    s.push_back(-0.05);   // ten steps, five of each sign: median 0, every deviation 0.05
    EXPECT_NEAR(gfArcJumpStepScale(s), 1.4826 * 0.05, 1e-12);
}

TEST(GfArcJumpWitness, AFlagWithinTheStationScaleStandsOnlyWithAWitness) {
    EXPECT_TRUE(gfArcJumpWitnessKeeps(0.10, 0.074, 0.0, false));   // the rule off
    EXPECT_TRUE(gfArcJumpWitnessKeeps(0.10, std::nan(""), 6.0, false));   // no scale
    EXPECT_FALSE(gfArcJumpWitnessKeeps(0.10, 0.074, 6.0, false));
    EXPECT_TRUE(gfArcJumpWitnessKeeps(0.10, 0.074, 6.0, true));
    EXPECT_TRUE(gfArcJumpWitnessKeeps(0.50, 0.074, 6.0, false));   // beyond k times the scale
}

TEST(GfArcJumpWitness, TheArcScaleIsFormedBeforeTheStepEntersIt) {
    GfArcJumpArc arc;
    GfArcJumpParams p;
    p.armed = true;
    double gf = -2.0;
    GfArcJumpVerdict v;
    for (int e = 1; e <= 12; ++e) {
        gf += 0.003;
        v = gfArcJumpStep(arc, e, 1.0e6 + 30.0 * e, "L1C", "L2W", gf, p);
    }
    // 11 steps were taken; the twelfth sample's scale came from the 10 before it.
    EXPECT_EQ(arc.steps.size(), 11u);
    EXPECT_NEAR(v.s_link_m, 0.0, 1e-9);   // identical steps: no spread
}

// ---- The drain ----

TEST(GfArcJumpWitness, AOneCycleStepOnBothBandsOnAQuietStationIsFlagged) {
    Station7 st(6.0);
    for (int e = 0; e < 25; ++e) st.epoch(0.002, false);
    st.epoch(0.002, false, kLam1 - kLam2);   // (1,1): GF -0.0539 m, MW unmoved
    EXPECT_TRUE(st.targetFreed());
    EXPECT_EQ(st.C().flags_unwitnessed, 0);
    EXPECT_EQ(st.C().flags_freed, 1);
}

TEST(GfArcJumpWitness, UnderABurstLikeIonosphereWithNoStepNothingIsFreed) {
    Station7 st(6.0);
    // Until the arcs hold ten steps the station has no scale and the rule lets every flag stand.
    for (int e = 0; e < 22; ++e) st.epoch(0.05, true);
    const long long freed_before = st.C().flags_freed;
    bool any_freed = false;
    for (int e = 0; e < 40; ++e) {
        st.epoch(0.05, true);
        any_freed = any_freed || st.targetFreed();
    }
    EXPECT_FALSE(any_freed);
    EXPECT_GT(st.C().flags_unwitnessed, 0);   // the present test flagged; the rule kept them out
    EXPECT_EQ(st.C().flags_freed, freed_before);
}

// The digit is a witness by the slip scan's bits: lock lost (1) and an open half cycle (2), not the mark of BOC
// tracking or anti-spoofing (4), which some receivers write at every epoch.
TEST(GfArcJumpWitness, ALossOfLockIsAWitnessAndTheTrackingMarkIsNot) {
    for (const int digit : {0, 1, 2, 4, 5}) {
        Station7 st(6.0);
        for (int e = 0; e < 22; ++e) st.epoch(0.05, true);
        const long long freed_before = st.C().flags_freed, out_before = st.C().flags_unwitnessed;
        for (int e = 0; e < 40; ++e) st.epoch(0.05, true, 0.0, 0.0, digit);
        const bool witness = (digit & 3) != 0;
        EXPECT_EQ(st.C().flags_freed > freed_before, witness) << digit;
        EXPECT_EQ(st.C().flags_unwitnessed > out_before, !witness) << digit;
    }
}

TEST(GfArcJumpWitness, WithTheRuleOffTheBurstFreesAsBefore) {
    Station7 st(0.0);
    long long freed = 0;
    for (int e = 0; e < 40; ++e) {
        st.epoch(0.05, true);
        freed += st.targetFreed() ? 1 : 0;
    }
    EXPECT_GT(freed, 0);
    EXPECT_EQ(st.C().flags_unwitnessed, 0);
}

TEST(GfArcJumpWitness, AWideLaneStepIsFlaggedOnAQuietStation) {
    Station7 st(6.0);
    for (int e = 0; e < 25; ++e) st.epoch(0.002, false);
    st.epoch(0.002, false, kLam1, kLamWl);   // (1,0): GF +0.190 m, MW +1 wide-lane cycle
    EXPECT_TRUE(st.targetFreed());
}

TEST(GfArcJumpWitness, AWideLaneStepIsFlaggedUnderTheBurstByItsMwWitness) {
    Station7 st(6.0);
    for (int e = 0; e < 24; ++e) st.epoch(0.05, true);
    st.epoch(0.05, true);                      // the target's arc is tested at the next epoch
    st.epoch(0.05, true, kLam1, kLamWl);       // (1,0) under the burst: |r| near 0.19 to 0.29 m
    EXPECT_TRUE(st.targetFreed());
    EXPECT_GT(st.C().flags_witnessed, 0);
}
