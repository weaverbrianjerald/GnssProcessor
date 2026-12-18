/**
 * @file test_network_station_return_variance.cpp
 * @brief The settle test's variance bar (network/qc/StationReturn.hpp, bar (e)), rule S's quiet hour after a
 *        return (network/qc/StationVerdict.hpp) and the station memory section's naming of the token a refused
 *        fingerprint differs by (network/state/StationMemory.hpp).
 *
 * Covered:
 *   - the rows: only between-satellite rows with a stated sigma above zero enter, code and phase apart, as
 *     (residual / sigma)^2;
 *   - the bar: a still series whose rows sit under both bounds settles at the epoch the other four bars allow;
 *     the same series with its phase rows over the bound never settles, fails the variance bar alone and states
 *     its ratio; the same with its code rows over the bound; a kind with no row is not tested (counted);
 *   - the window flag and the bars' names;
 *   - rule S: a station's link-epochs in its quiet time are counted and not tallied, then tallied again;
 *   - the token: a saved fingerprint that differs by one token is named (one taken out, one on/off token put in,
 *     the eclipse mark turned); a fingerprint that differs by more names none.
 */

#include <gtest/gtest.h>

#include "network/qc/StationReturn.hpp"
#include "network/qc/StationVerdict.hpp"
#include "network/state/StationMemory.hpp"
#include "realtime/ConsumerSatTrace.hpp"

#include <cmath>
#include <functional>
#include <string>
#include <vector>

using namespace GnssProcessor;

namespace {

/// One epoch of a still, held station-user with @p n rows of each kind at the given mean (residual / sigma)^2.
StationUserEpoch epochWith(double code_z2_mean, double phase_z2_mean, long long n = 8) {
    StationUserEpoch e;
    e.offset_enu = Eigen::Vector3d(0.004, -0.002, 0.010);
    e.sigma_enu = Eigen::Vector3d(0.002, 0.002, 0.008);
    e.held = true;
    e.code_n = n;
    e.code_z2 = code_z2_mean * static_cast<double>(n);
    e.phase_n = n;
    e.phase_z2 = phase_z2_mean * static_cast<double>(n);
    return e;
}

/// Step @p p with @p n epochs from @p make; the 1-based epoch it settled at, or 0.
long long settleAt(StationUserProof& p, int n, const std::function<StationUserEpoch(int)>& make) {
    for (int k = 0; k < n; ++k)
        if (stationUserProofStep(p, make(k))) return k + 1;
    return 0;
}

ConsumerSatRow sdRow(double res_code, double sig_code, double res_phase, double sig_phase) {
    ConsumerSatRow r;
    r.have_sd_code = true;
    r.sd_res_code_m = res_code;
    r.sd_sigma_code_m = sig_code;
    r.have_sd_phase = true;
    r.sd_res_phase_m = res_phase;
    r.sd_sigma_phase_m = sig_phase;
    return r;
}

}  // namespace

TEST(StationReturnVariance, OnlyBetweenSatelliteRowsWithAStatedSigmaEnterCodeAndPhaseApart) {
    std::vector<ConsumerSatRow> rows;
    rows.push_back(sdRow(0.6, 0.3, 0.004, 0.002));    // code z 2, phase z 2
    rows.push_back(sdRow(-0.3, 0.3, -0.002, 0.002));  // code z -1, phase z -1
    rows.push_back(sdRow(0.5, 0.0, 0.003, 0.0));      // no stated sigma: out
    ConsumerSatRow undiff;                            // an undifferenced row: out
    undiff.have_res_code = true;
    undiff.res_code_m = 3.0;
    rows.push_back(undiff);
    StationUserEpoch e;
    stationUserVarianceOfRows(rows, e);
    EXPECT_EQ(e.code_n, 2);
    EXPECT_EQ(e.phase_n, 2);
    EXPECT_NEAR(e.code_z2, 5.0, 1e-12);
    EXPECT_NEAR(e.phase_z2, 5.0, 1e-12);
}

TEST(StationReturnVariance, AStillSeriesUnderBothBoundsSettlesWhereTheOtherBarsAllow) {
    StationUserProof p;
    const double c = 0.5 * StationUserRule::kVarCodeMax, ph = 0.5 * StationUserRule::kVarPhaseMax;
    EXPECT_EQ(settleAt(p, 400, [&](int) { return epochWith(c, ph); }), StationUserRule::kIntegerEpochs + 1);
    EXPECT_EQ(p.fail, 0u);
    EXPECT_NEAR(p.var_code, c, 1e-9);
    EXPECT_NEAR(p.var_phase, ph, 1e-9);
    EXPECT_EQ(p.var_untested, 0);
}

TEST(StationReturnVariance, PhaseRowsOverTheBoundNeverSettleAndFailTheVarianceBarAlone) {
    StationUserProof p;
    const double c = 0.5 * StationUserRule::kVarCodeMax, ph = 4.0 * StationUserRule::kVarPhaseMax;
    EXPECT_EQ(settleAt(p, 360, [&](int) { return epochWith(c, ph); }), 0);
    EXPECT_FALSE(p.settled);
    EXPECT_EQ(p.fail, static_cast<std::uint32_t>(kStationUserBarVariance));
    EXPECT_NEAR(p.var_phase, ph, 1e-9);
    EXPECT_EQ(stationUserBarsText(p.fail), "variance");
}

TEST(StationReturnVariance, CodeRowsOverTheBoundNeverSettle) {
    StationUserProof p;
    const double c = 4.0 * StationUserRule::kVarCodeMax, ph = 0.5 * StationUserRule::kVarPhaseMax;
    EXPECT_EQ(settleAt(p, 360, [&](int) { return epochWith(c, ph); }), 0);
    EXPECT_EQ(p.fail, static_cast<std::uint32_t>(kStationUserBarVariance));
    EXPECT_NEAR(p.var_code, c, 1e-9);
}

TEST(StationReturnVariance, AKindWithNoRowIsNotTestedAndCounted) {
    StationUserProof p;
    const long long at = settleAt(p, 400, [&](int) {
        StationUserEpoch e = epochWith(0.0, 0.5 * StationUserRule::kVarPhaseMax);
        e.code_n = 0;
        e.code_z2 = 0.0;
        return e;
    });
    EXPECT_EQ(at, StationUserRule::kIntegerEpochs + 1);
    EXPECT_TRUE(std::isnan(p.var_code));
    EXPECT_GT(p.var_untested, 0);
}

TEST(StationReturnVariance, TheWindowFlagAndTheBarsNames) {
    StationUserProof p;
    int closed = 0;
    for (int k = 0; k < 3 * StationUserRule::kWindowEpochs + 1; ++k) {
        stationUserProofStep(p, epochWith(0.1, 0.1));
        if (p.window_closed) ++closed;
    }
    EXPECT_EQ(closed, 3);
    EXPECT_EQ(p.window_vars.size(), 3u);
    EXPECT_EQ(p.fail & kStationUserBarSteady, static_cast<std::uint32_t>(kStationUserBarSteady));
    EXPECT_EQ(stationUserBarsText(0u), "none");
    EXPECT_EQ(stationUserBarsText(kStationUserBarHold | kStationUserBarVariance), "hold,variance");
}

TEST(StationVerdictRuleSQuiet, AReturnedStationIsNotTalliedInItsFirstHour) {
    StationVerdictCounters c;
    stationVerdictRuleSQuiet(c, 2, 1000.0 + StationVerdictRule::kRuleSAfterReturnS);
    stationVerdictTallyLink(c, 2, "G05", true, 1500.0);    // quiet
    stationVerdictTallyLink(c, 1, "G05", true, 1500.0);    // another station: tallied
    EXPECT_EQ(c.sv_rs_quiet_links, 1);
    ASSERT_GE(c.sv_rs_links.size(), 2u);
    EXPECT_EQ(c.sv_rs_links[1], 1);
    stationVerdictTallyLink(c, 2, "G05", true, 1000.0 + StationVerdictRule::kRuleSAfterReturnS);   // quiet ended
    ASSERT_GE(c.sv_rs_links.size(), 3u);
    EXPECT_EQ(c.sv_rs_links[2], 1);
    EXPECT_EQ(c.sv_rs_fraction[2], 1);
    EXPECT_EQ(c.sv_rs_quiet_links, 1);
}

TEST(StationMemoryTokenDifference, OneTokenIsNamedMoreThanOneIsNot) {
    const std::vector<std::string> live = {"windup=true,true", "windup_gap=300", "windup_frame=true,true",
                                           "gross_los=true,12,true", "station_verdict=1"};
    std::vector<std::string> w = live;
    w.push_back("station_verdict_return=1");
    EXPECT_EQ(stationMemoryTokenDifference(stationMemoryFingerprintText(w), live),
              "the writer had 'station_verdict_return=1' and this run does not");
    w = live;
    w.pop_back();
    EXPECT_EQ(stationMemoryTokenDifference(stationMemoryFingerprintText(w), live),
              "this run has 'station_verdict=1' and the writer did not");
    w = live;
    w[2] = "windup_frame=true,true,eclipse";
    EXPECT_EQ(stationMemoryTokenDifference(stationMemoryFingerprintText(w), live),
              "the writer had 'windup_frame=true,true,eclipse' where this run has 'windup_frame=true,true'");
    w = live;
    w[1] = "windup_gap=600";
    w.push_back("station_verdict_return=1");
    EXPECT_EQ(stationMemoryTokenDifference(stationMemoryFingerprintText(w), live), "");
    EXPECT_EQ(stationMemoryTokenDifference(stationMemoryFingerprintText(live), live), "");
}
