/**
 * @file test_network_three_carrier.cpp
 * @brief The three-carrier slip test (network.cycle_slip.three_carrier_m, card L5T): the combination, the
 *        identification rule, and the drain on a hand-built station.
 *
 * Cases: D cancels geometry, clocks and the first-order ionosphere; the steps of the planted classes match the card;
 * the rule is the card's table; the code-outlier signal; off is a no-op; on a station of eight three-band arcs: an
 * L5 slip opens a hold (its L5 row at the step's sigma, nothing freed) and the next epoch's two-epoch change frees
 * L5 alone; a one-epoch spike is held and released with nothing freed; a held arc with no next epoch is unresolved
 * and frees L5; an L1 slip seen by the GF trigger frees the three bands at once; an equal slip on the three carriers
 * is invisible to D and frees L5 after the GF trigger; a two-band arc is left alone; the cold terms come before m
 * values; a flagged step stays out of the own history; a slow drift of a few millimetres per epoch is not flagged.
 */

#include <gtest/gtest.h>

#include "common/GnssIdentity.hpp"
#include "config/GnssConfig.hpp"
#include "filter/StateKeySchema.hpp"
#include "logging/LogManager.hpp"
#include "network/diag/RunTraces.hpp"
#include "network/slip/SlipQc.hpp"
#include "network/slip/ThreeCarrier.hpp"
#include "rinex/MultiRinexSync.hpp"

#include <spdlog/spdlog.h>
#include <spdlog/sinks/null_sink.h>

#include <cmath>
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

constexpr double kC  = 299792458.0;
constexpr double kF1 = 1575.42e6, kF2 = 1227.60e6, kF5 = 1176.45e6;
constexpr double kL1 = kC / kF1, kL2 = kC / kF2, kL5 = kC / kF5;
constexpr int    kM  = 4;
constexpr const char* kSta    = "TRIC00XXX";
constexpr const char* kTarget = "G14";

std::shared_ptr<spdlog::logger> nullLogger() {
    return std::make_shared<spdlog::logger>("test_three_carrier", std::make_shared<spdlog::sinks::null_sink_mt>());
}

double stepD(int n1, int n2, int n5) {
    return threeCarrierCombination(n1 * kL1, n2 * kL2, n5 * kL5, kF1, kF2, kF5);
}

/// One station with eight GPS arcs on L1C, L2W and L5Q (the target's ambiguities live on the three bands).
struct TriStation {
    LogManager              log_manager;
    GnssConfig              config;
    std::vector<NetStation> stations;
    std::vector<bool>       present{true};
    std::set<std::pair<int, std::string>> carry_slipped_ambs;
    SlipQcChannel           qc;
    RelevelEpochState       relevel;
    std::map<std::tuple<int, std::string, std::string>, RelevelPend> pends;
    SyncedEpoch             se;
    NetworkRunTraces        traces{gnss_test::tempDir() / "gnss_three_carrier_test_unused"};
    std::shared_ptr<spdlog::logger> log{nullLogger()};
    std::vector<std::string> sats{"G01", "G03", "G06", "G08", "G09", "G10", "G24", kTarget};
    std::map<std::string, std::array<double, 3>> slip_m;   ///< accumulated slips (m) per arc and band
    int k{0};

    explicit TriStation(int m) {
        stations.emplace_back();
        stations.front().name   = kSta;
        stations.front().params = startStationParams(config, Eigen::Vector3d::Zero());
        for (const char* s : {"L1C", "L2W", "L5Q"}) gnss_test::bornAmbiguity(stations.front().params, kTarget, s);
        qc.params.three_carrier.m = m;
        qc.hist.resize(1);
        se.time = GnssTime{2420, 172800.0};
        for (const auto& s : sats) slip_m[s] = {0.0, 0.0, 0.0};
    }

    /// One epoch: range, clock and ionosphere change freely (D must not see them); about 1 mm of phase noise; the
    /// target's slip (n1, n2, n5) cycles and a drift of @p drift_m in D-free form added to its band-5 phase.
    void epoch(int n1 = 0, int n2 = 0, int n5 = 0, bool gf_flag = false, bool two_band = false, double drift_m = 0.0,
               bool drop_target = false, bool lli5 = false, bool iftd_flag = false) {
        se.time.tow += 30.0;
        ++qc.epoch_idx;
        qc.epoch.reset(1);
        relevel = RelevelEpochState{};
        int j = 0;
        for (const std::string& sat : sats) {
            if (drop_target && sat == kTarget) { ++j; continue; }
            if (sat == kTarget) {
                slip_m[sat][0] += n1 * kL1;
                slip_m[sat][1] += n2 * kL2;
                slip_m[sat][2] += n5 * kL5 + drift_m;
            }
            const double rng  = 2.2e7 + 650.0 * (j + 1) * k + 3.0e3 * std::sin(0.01 * k + j);
            const double iono = 4.0 + 0.8 * std::sin(0.05 * k + 0.9 * j);      // L1 slant ionosphere (m)
            const double f[3] = {kF1, kF2, kF5};
            const char*  sg[3] = {"L1C", "L2W", "L5Q"};
            RawSlipObs row;
            row.satellite = sat;
            row.sig1 = "L1C";
            row.sig2 = "L2W";
            row.dual = true;
            row.elev_deg = 45.0;
            for (int b = 0; b < 3; ++b) {
                if (two_band && b == 2) continue;
                RawSigObs s;
                s.sig     = sg[b];
                s.phase_m = rng - iono * (kF1 / f[b]) * (kF1 / f[b]) + slip_m[sat][b]
                          + 0.001 * std::sin(1.3 * k + 0.7 * j + 2.1 * b);
                s.code_m  = rng + iono * (kF1 / f[b]) * (kF1 / f[b]);
                if (lli5 && b == 2 && sat == kTarget) s.lli = 1;
                row.sigs.push_back(s);
            }
            qc.epoch.rows[0].push_back(row);
            ++j;
        }
        if (gf_flag) qc.epoch.gf_jump_flagged.insert(LosId{StationId{0}, *SatId::parse(kTarget)});
        qc.epoch.computed = true;
        networkSlipTestThreeCarrier(qc, stations, present, /*n_sta_total=*/1);
        if (iftd_flag)   // the IF-TD drain freed the target's L1/L2 pair (an L1/L2 detector free of the ionosphere)
            for (const char* sg : {"L1C", "L2W"}) {
                const std::pair<int, std::string> key{0, StateKeys::makeAmbiguityKey(kTarget, sg)};
                relevel.free_ambs.insert(key);
                relevel.free_cause[key] |= RelevelEpochState::kCauseIfTd;
            }
        networkSlipDrainThreeCarrier(qc, stations, present, /*i_lo=*/0, /*n_sta_total=*/1,
                                     /*carry_invariant=*/false, /*carry_warm=*/true, carry_slipped_ambs, se,
                                     traces, log, &relevel, &pends, /*common_band=*/nullptr);
        ++k;
    }
    bool freed(const char* sig) const {
        return relevel.free_ambs.count({0, StateKeys::makeAmbiguityKey(kTarget, sig)}) != 0;
    }
    long long responses(ThreeCarrierPattern p) const {
        return qc.counters.three_carrier.responses[static_cast<std::size_t>(p)];
    }
    double holdSigma() const {
        const auto& m = stations.front().tc_hold_phase_sigma_m;
        const auto it = m.find(std::string(kTarget) + "_L5Q");
        return it == m.end() ? 0.0 : it->second;
    }
};

}  // namespace

TEST(ThreeCarrier, CombinationCancelsGeometryClocksAndTheIonosphere) {
    const double rng = 2.3e7, iono = 7.5;
    auto ph = [&](double f) { return rng - iono * (kF1 / f) * (kF1 / f); };
    EXPECT_NEAR(threeCarrierCombination(ph(kF1), ph(kF2), ph(kF5), kF1, kF2, kF5), 0.0, 1e-6);
    EXPECT_NEAR(threeCarrierCombination(1.0, 1.0, 1.0, kF1, kF2, kF5), 0.0, 1e-12);
}

TEST(ThreeCarrier, StepsOfThePlantedClassesMatchTheCard) {
    EXPECT_NEAR(stepD(1, 0, 0), 0.0543, 1e-4);
    EXPECT_NEAR(stepD(0, 1, 0), -0.3775, 1e-4);
    EXPECT_NEAR(stepD(0, 0, 1), 0.3212, 1e-4);
    EXPECT_NEAR(stepD(1, 1, 1), -0.0020, 1e-4);
    EXPECT_NEAR(stepD(4, 5, 0), -1.6704, 1e-4);
}

TEST(ThreeCarrier, RefloatRuleIsTheIdentificationTable) {
    ThreeCarrierPattern p = ThreeCarrierPattern::kCount;
    EXPECT_EQ(threeCarrierRefloatBands(true, true, &p), (std::array<bool, 3>{true, true, true}));
    EXPECT_EQ(p, ThreeCarrierPattern::DAndL12);
    EXPECT_EQ(threeCarrierRefloatBands(true, false, &p), (std::array<bool, 3>{false, false, true}));
    EXPECT_EQ(p, ThreeCarrierPattern::L12Only);
    EXPECT_EQ(threeCarrierRefloatBands(false, true, &p), (std::array<bool, 3>{false, false, true}));
    EXPECT_EQ(p, ThreeCarrierPattern::DOnly);
    EXPECT_EQ(threeCarrierRefloatBands(false, false, &p), (std::array<bool, 3>{false, false, false}));
}

TEST(ThreeCarrier, TheCodeOutlierSignalIsTheOneCommonToTwoFlaggedPairs) {
    using P = std::set<std::pair<std::string, std::string>>;
    EXPECT_EQ(threeCarrierCodeOutlierSignal(P{{"L1C", "L2W"}, {"L1C", "L5Q"}}), "C1C");
    EXPECT_EQ(threeCarrierCodeOutlierSignal(P{{"L1C", "L2W"}, {"L2W", "L5Q"}}), "C2W");
    EXPECT_EQ(threeCarrierCodeOutlierSignal(P{{"L1C", "L5Q"}, {"L2W", "L5Q"}}), "C5Q");
    EXPECT_EQ(threeCarrierCodeOutlierSignal(P{{"L1C", "L5Q"}}), "undecided");
    EXPECT_EQ(threeCarrierCodeOutlierSignal(P{{"L1C", "L2W"}, {"L1C", "L5Q"}, {"L2W", "L5Q"}}), "undecided");
}

TEST(ThreeCarrier, OffIsANoOp) {
    TriStation st(0);
    for (int e = 0; e < 10; ++e) st.epoch(e == 8 ? 1 : 0, 0, 0, e == 8);
    EXPECT_EQ(st.qc.counters.three_carrier.arcs_seen, 0);
    EXPECT_TRUE(st.relevel.free_ambs.empty());
    EXPECT_TRUE(st.qc.hist[0].tc_arcs.empty());
}

TEST(ThreeCarrier, AnL5SlipIsHeldThenFreesL5AloneAtTheNextEpoch) {
    TriStation st(kM);
    for (int e = 0; e < 30; ++e) st.epoch();
    EXPECT_EQ(st.qc.counters.three_carrier.flags, 0);
    st.epoch(0, 0, 1);
    EXPECT_EQ(st.qc.counters.three_carrier.holds, 1);
    EXPECT_TRUE(st.relevel.free_ambs.empty());
    EXPECT_NEAR(st.holdSigma(), stepD(0, 0, 1) / 1.2606, 0.01);   // the L5 phase step D implies
    st.epoch();
    EXPECT_EQ(st.qc.counters.three_carrier.steps_held, 1);
    EXPECT_TRUE(st.freed("L5Q"));
    EXPECT_FALSE(st.freed("L1C"));
    EXPECT_FALSE(st.freed("L2W"));
    EXPECT_EQ(st.responses(ThreeCarrierPattern::DOnly), 1);
    EXPECT_EQ(st.holdSigma(), 0.0);
}

TEST(ThreeCarrier, AOneEpochSpikeIsHeldAndReleasedWithNothingFreed) {
    TriStation st(kM);
    for (int e = 0; e < 30; ++e) st.epoch();
    st.epoch(0, 0, 0, false, false, 0.25);    // the band-5 phase jumps by 0.25 m ...
    EXPECT_EQ(st.qc.counters.three_carrier.holds, 1);
    st.epoch(0, 0, 0, false, false, -0.25);   // ... and comes back
    EXPECT_EQ(st.qc.counters.three_carrier.spikes, 1);
    EXPECT_EQ(st.qc.counters.three_carrier.steps_held, 0);
    EXPECT_TRUE(st.relevel.free_ambs.empty());
    for (int e = 0; e < 5; ++e) st.epoch();
    EXPECT_EQ(st.qc.counters.three_carrier.flags, 1);   // the return step is not a second flag
}

TEST(ThreeCarrier, AHeldArcWithNoNextEpochIsUnresolvedAndFreesL5) {
    TriStation st(kM);
    for (int e = 0; e < 30; ++e) st.epoch();
    st.epoch(0, 0, 1);
    st.epoch(0, 0, 0, false, false, 0.0, /*drop_target=*/true);
    EXPECT_EQ(st.qc.counters.three_carrier.unresolved, 1);
    EXPECT_TRUE(st.freed("L5Q"));
}

TEST(ThreeCarrier, LossOfLockOnL5AloneFreesL5Alone) {
    TriStation st(kM);
    for (int e = 0; e < 30; ++e) st.epoch();
    st.epoch(0, 0, 3, false, false, 0.0, false, /*lli5=*/true);
    EXPECT_TRUE(st.freed("L5Q"));
    EXPECT_FALSE(st.freed("L1C"));
    EXPECT_FALSE(st.freed("L2W"));
    EXPECT_EQ(st.qc.counters.three_carrier.lli5_refloats, 1);
    EXPECT_EQ(st.qc.counters.three_carrier.holds, 0);
}

TEST(ThreeCarrier, AnL1SlipSeenByIfTdFreesTheThreeBands) {
    TriStation st(kM);
    for (int e = 0; e < 30; ++e) st.epoch();
    st.epoch(1, 0, 0, false, false, 0.0, false, false, /*iftd_flag=*/true);
    EXPECT_TRUE(st.freed("L1C"));
    EXPECT_TRUE(st.freed("L2W"));
    EXPECT_TRUE(st.freed("L5Q"));
    EXPECT_EQ(st.responses(ThreeCarrierPattern::DAndL12), 1);
    EXPECT_EQ(st.qc.counters.three_carrier.holds_overtaken, 1);
    EXPECT_EQ(st.holdSigma(), 0.0);
}

TEST(ThreeCarrier, AnEqualSlipIsInvisibleToDAndFreesL5AfterIfTd) {
    TriStation st(kM);
    for (int e = 0; e < 30; ++e) st.epoch();
    const long long flags_before = st.qc.counters.three_carrier.flags;
    st.epoch(1, 1, 1, false, false, 0.0, false, false, /*iftd_flag=*/true);
    EXPECT_EQ(st.qc.counters.three_carrier.flags, flags_before);
    EXPECT_TRUE(st.freed("L5Q"));
    EXPECT_EQ(st.responses(ThreeCarrierPattern::L12Only), 1);
}

TEST(ThreeCarrier, AGeometryFreeTriggerFlagWithDQuietDoesNotRefloatL5) {
    // On three carriers a GF flag with D quiet is what an ionospheric change looks like: no L5 follow-up.
    TriStation st(kM);
    for (int e = 0; e < 30; ++e) st.epoch();
    st.epoch(0, 0, 0, /*gf_flag=*/true);
    EXPECT_FALSE(st.freed("L5Q"));
    EXPECT_EQ(st.responses(ThreeCarrierPattern::L12Only), 0);
}

TEST(ThreeCarrier, AGeometryFreeTriggerFlagWithADFlagIsHeldLikeDAlone) {
    TriStation st(kM);
    for (int e = 0; e < 30; ++e) st.epoch();
    st.epoch(0, 0, 1, /*gf_flag=*/true);
    EXPECT_EQ(st.qc.counters.three_carrier.holds, 1);
    EXPECT_FALSE(st.freed("L5Q"));
    st.epoch();
    EXPECT_TRUE(st.freed("L5Q"));
}

TEST(ThreeCarrier, ATwoBandArcIsLeftToTodaysDetectors) {
    TriStation st(kM);
    for (int e = 0; e < 10; ++e) st.epoch(0, 0, 0, false, /*two_band=*/true);
    EXPECT_EQ(st.qc.counters.three_carrier.arcs_seen, 0);
    EXPECT_EQ(st.qc.counters.three_carrier.tests, 0);
}

TEST(ThreeCarrier, ColdTermsComeFirstAndTheOwnVarianceAfterMValues) {
    TriStation st(kM);
    for (int e = 0; e < 3; ++e) st.epoch();
    EXPECT_GT(st.qc.counters.three_carrier.tests_cold, 0);
    EXPECT_EQ(st.qc.counters.three_carrier.tests_warm, 0);
    for (int e = 0; e < 10; ++e) st.epoch();
    EXPECT_GT(st.qc.counters.three_carrier.tests_warm, 0);
    EXPECT_EQ(st.qc.hist[0].tc_arcs[kTarget].own.size(), static_cast<std::size_t>(kM));
}

TEST(ThreeCarrier, AFlaggedStepStaysOutOfTheOwnHistory) {
    TriStation st(kM);
    for (int e = 0; e < 30; ++e) st.epoch();
    const std::deque<double> before = st.qc.hist[0].tc_arcs[kTarget].own;
    st.epoch(0, 1, 0);
    ASSERT_EQ(st.qc.counters.three_carrier.holds, 1);
    EXPECT_EQ(st.qc.hist[0].tc_arcs[kTarget].own, before);
    st.epoch();                                       // the step resolves; its level change is not noise either
    EXPECT_EQ(st.qc.hist[0].tc_arcs[kTarget].own, before);
}

TEST(ThreeCarrier, ASlowDriftOfAFewMillimetresAnEpochIsNotFlagged) {
    // The Block IIF L5 bias moves D by up to about 7 mm in 30 s in the shadow hour (card L5T, addendum 2): a steady
    // drift of that size on the band-5 phase (5.5 mm in D per epoch) is absorbed by the arc's own variance.
    TriStation st(kM);
    for (int e = 0; e < 20; ++e) st.epoch();
    const long long flags_before = st.qc.counters.three_carrier.flags;
    for (int e = 0; e < 40; ++e) st.epoch(0, 0, 0, false, false, 0.0044);
    EXPECT_EQ(st.qc.counters.three_carrier.flags, flags_before);
}
