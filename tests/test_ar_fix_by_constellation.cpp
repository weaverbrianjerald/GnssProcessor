/**
 * @file test_ar_fix_by_constellation.cpp
 * @brief Unit tests of the search per constellation
 *        (@c AmbiguityResolverConfig::fix_by_constellation).
 *
 * The cases:
 *   - two constellations, one BeiDou pair 0.3 cycle off its integer on both signals: with
 *     the key off the joint set is refused at the per-pair cap and nothing is written;
 *     with it on GPS is fixed whole, BeiDou stays float, only GPS rows are written, and
 *     the call ends fixed_split;
 *   - one constellation: the key gives today's result, accepted (state, covariance, rows,
 *     ratio, success rate) and refused (ending and ratio), to the last bit;
 *   - two constellations that both pass, their states correlated: written back one after the other
 *     they give the joint search's state and covariance;
 *   - a constellation's part of a problem keeps its candidates' runs of the settle condition;
 *   - the held census per constellation: starts and ends at both edges, an end by absence,
 *     the counts per constellation, the counters and the run-end line;
 *   - the two trace columns: absent with the key off, their labels with it on.
 *
 * Suite name @c ArFixByConstellation is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "realtime/ConsumerTrace.hpp"
#include "support/ArWlcStageAccess.hpp"

#include <cmath>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

/// Test seam for the search per constellation (friend in AmbiguityResolver.hpp).
struct ArFixByConstellationTestAccess {
    using Pair = AmbiguityResolver::DdPair;
    static AmbiguityResolution run(AmbiguityResolver& r, const std::vector<Pair>& pairs,
                                   const Eigen::VectorXd& x, const Eigen::MatrixXd& P,
                                   const std::vector<PppObservation>& obs) {
        return r.resolveWlConstrained(pairs, x, P, {}, obs);
    }
    static void census(AmbiguityResolver& r,
                       const std::map<std::pair<std::string, std::string>, int>& held_signals,
                       AmbiguityResolution& result) {
        r.censusHeldByConstellation_(held_signals, result);
    }
    /// One constellation's part of a problem of three candidates (G, E, G) with numbered entries.
    static AmbiguityResolver::NlSearchProblem partOfThree(char system) {
        std::vector<Pair> pairs(3);
        pairs[0].sat_i = "G05";
        pairs[1].sat_i = "E11";
        pairs[2].sat_i = "G15";
        AmbiguityResolver::NlSearchProblem all;
        all.T = Eigen::MatrixXd::Identity(3, 3);
        all.Q.resize(3, 3);
        all.Q << 11, 12, 13, 21, 22, 23, 31, 32, 33;
        all.y = Eigen::Vector3d(1.0, 2.0, 3.0);
        all.shift = 10.0 * all.y;
        all.q_formal = 100.0 * all.y;
        all.q_conditions = 1000.0 * all.y;
        all.y0 = { 0.1, 0.2, 0.3 };
        all.q0 = { 0.01, 0.02, 0.03 };
        all.has_run = { true, true, false };
        for (int k = 0; k < 3; ++k) {
            AmbiguityResolver::NlCandidate c{};
            c.dd_idx_1 = k;
            all.candidates.push_back(c);
        }
        return AmbiguityResolver::partOfSystem_(all, pairs, system);
    }
};

} // namespace GnssProcessor

using namespace GnssProcessor;
using gnss_test::ArScene;
using gnss_test::ArStageRig;
using Access = ArFixByConstellationTestAccess;

namespace {

/// BeiDou B1I and B3I carrier frequencies [Hz].
constexpr double kFB1I = 1561.098e6, kFB3I = 1268.52e6;

AmbiguityResolverConfig baseConfig(bool by_constellation) {
    AmbiguityResolverConfig c;
    c.ar_mode              = 1;
    c.wl_from_float        = true;
    c.hold_variance        = 1e-7;
    c.ratio_threshold      = 3.0;
    c.ratio_upper_bound    = 1e4;
    c.fix_by_constellation = by_constellation;
    return c;
}

/// Two scenes in one state: the first scene's states, then the second's, a block-diagonal
/// covariance, the second scene's pair indices moved past the first's states.
ArScene merge(const ArScene& a, const ArScene& b) {
    ArScene m = a;
    const int na = static_cast<int>(a.x.size()), nb = static_cast<int>(b.x.size());
    m.x = Eigen::VectorXd::Zero(na + nb);
    m.x << a.x, b.x;
    m.P = Eigen::MatrixXd::Zero(na + nb, na + nb);
    m.P.topLeftCorner(na, na)     = a.P;
    m.P.bottomRightCorner(nb, nb) = b.P;
    for (auto p : b.pairs) {
        p.state_idx_i   += na;
        p.state_idx_ref += na;
        m.pairs.push_back(p);
    }
    m.obs.insert(m.obs.end(), b.obs.begin(), b.obs.end());
    return m;
}

/// GPS against G12: G15 and G05 0.02 cycle from their integers on both signals.  States 0 to 5.
ArScene gpsNearIntegers() {
    return ArScene("G12", { { "G15", 3.02, 1.02 }, { "G05", 7.02, 2.02 } });
}

/// BeiDou B1I/B3I against C23: C25 0.02 cycle from its integers, C32 0.30 cycle off on both
/// signals (its wide lane is whole, its narrow lane is not).
ArScene beidouOnePairOff() {
    return ArScene("C23", { { "C25", 5.02, 3.02 }, { "C32", 4.30, 2.30 } }, System::BeiDou, "L2I", "L6I",
                   kFB1I, kFB3I);
}

double maxAbsDiff(const Eigen::MatrixXd& a, const Eigen::MatrixXd& b) {
    if (a.rows() != b.rows() || a.cols() != b.cols()) return 1e300;
    return a.size() == 0 ? 0.0 : (a - b).cwiseAbs().maxCoeff();
}

} // namespace

TEST(ArFixByConstellation, OneBeiDouPairOffRefusesTheJointSetAndTheSplitFixesGps) {
    const ArScene s = merge(gpsNearIntegers(), beidouOnePairOff());
    {
        ArStageRig off(baseConfig(false));
        const AmbiguityResolution r = Access::run(*off.resolver, s.pairs, s.x, s.P, s.obs);
        EXPECT_FALSE(r.success);
        EXPECT_EQ(r.ending, ArEnding::PairFrac);
        EXPECT_TRUE(r.fixed_dd_rows.empty());
        EXPECT_TRUE(r.split_endings.empty());
    }
    ArStageRig on(baseConfig(true));
    const AmbiguityResolution r = Access::run(*on.resolver, s.pairs, s.x, s.P, s.obs);
    ASSERT_TRUE(r.success);
    EXPECT_EQ(r.ending, ArEnding::FixedSplit);
    EXPECT_EQ(r.num_fixed, 2);
    EXPECT_GE(r.ratio, 3.0);
    EXPECT_LE(r.ratio, 1e4);
    EXPECT_DOUBLE_EQ(r.search_ratio, r.ratio);

    // One part per constellation, in letter order: BeiDou refused at the cap, GPS fixed.
    ASSERT_EQ(r.split_endings.size(), 2u);
    EXPECT_EQ(r.split_endings[0].system, 'C');
    EXPECT_EQ(r.split_endings[0].n_candidates, 2);
    EXPECT_EQ(r.split_endings[0].ending, ArEnding::PairFrac);
    EXPECT_EQ(r.split_endings[1].system, 'G');
    EXPECT_EQ(r.split_endings[1].n_candidates, 2);
    EXPECT_EQ(r.split_endings[1].ending, ArEnding::Fixed);
    EXPECT_DOUBLE_EQ(r.p_succ, r.split_endings[1].p_s);

    // Rows for GPS only, in candidate order (G05 then G15, against G12's states 0 and 1).
    ASSERT_EQ(r.fixed_dd_rows.size(), 4u);
    EXPECT_EQ(r.fixed_dd_rows[0].state_idx_i, 4);
    EXPECT_EQ(r.fixed_dd_rows[1].state_idx_i, 5);
    EXPECT_EQ(r.fixed_dd_rows[2].state_idx_i, 2);
    EXPECT_EQ(r.fixed_dd_rows[3].state_idx_i, 3);
    for (const auto& row : r.fixed_dd_rows) EXPECT_LT(row.state_idx_i, 6);

    // BeiDou stays float: its states (6 to 11) and their covariance block are untouched.
    EXPECT_EQ(maxAbsDiff(r.fixed_state.tail(6), s.x.tail(6)), 0.0);
    EXPECT_EQ(maxAbsDiff(r.fixed_covariance.bottomRightCorner(6, 6), s.P.bottomRightCorner(6, 6)), 0.0);
    // GPS moved toward its integers (the hold variance 1e-7 m2 is looser than this scene's
    // 1e-8 m2 states, so the pull is partial): G05 L1C from 7.02 toward 7 cycles.
    const double lam_l1 = Constants::SPEED_OF_LIGHT / gnss_test::kFL1;
    EXPECT_LT(std::abs((r.fixed_state(4) - r.fixed_state(0)) / lam_l1 - 7.0), 0.0199);

    // Counters.
    const auto& c = on.resolver->splitCounters();
    ASSERT_EQ(c.count('C'), 1u);
    ASSERT_EQ(c.count('G'), 1u);
    EXPECT_EQ(c.at('C').searched, 1);
    EXPECT_EQ(c.at('C').fixed, 0);
    EXPECT_EQ(c.at('C').endings[static_cast<std::size_t>(ArEnding::PairFrac)], 1);
    EXPECT_EQ(c.at('G').searched, 1);
    EXPECT_EQ(c.at('G').fixed, 1);
    EXPECT_EQ(c.at('G').candidates_fixed, 2);
    EXPECT_NE(on.logText().find("WL-constrained AR by constellation C: 2 NL ambs"), std::string::npos);
    EXPECT_NE(on.logText().find("ending=pair_frac"), std::string::npos);
}

TEST(ArFixByConstellation, BothPassAndGiveTheJointUpdate) {
    ArScene s = merge(gpsNearIntegers(), ArScene("C23", { { "C25", 5.02, 3.02 }, { "C32", 4.01, 2.01 } },
                                                 System::BeiDou, "L2I", "L6I", kFB1I, kFB3I));
    // One error shared by every state but unequally, so that the constellations are correlated.
    Eigen::VectorXd u(s.x.size());
    for (Eigen::Index k = 0; k < u.size(); ++k) u(k) = 1.0 + 0.1 * static_cast<double>(k);
    s.P += 1e-9 * u * u.transpose();
    ArStageRig off(baseConfig(false)), on(baseConfig(true));
    const AmbiguityResolution a = Access::run(*off.resolver, s.pairs, s.x, s.P, s.obs);
    const AmbiguityResolution b = Access::run(*on.resolver, s.pairs, s.x, s.P, s.obs);
    ASSERT_TRUE(a.success);
    ASSERT_TRUE(b.success);
    EXPECT_EQ(b.ending, ArEnding::Fixed);
    EXPECT_EQ(b.num_fixed, a.num_fixed);
    EXPECT_EQ(b.fixed_dd_rows.size(), a.fixed_dd_rows.size());
    EXPECT_GT((a.fixed_state - s.x).cwiseAbs().maxCoeff(), 1e-4);   // the update moved the state
    EXPECT_LT(maxAbsDiff(a.fixed_state, b.fixed_state), 1e-12);
    EXPECT_LT(maxAbsDiff(a.fixed_covariance, b.fixed_covariance), 1e-18);
}

TEST(ArFixByConstellation, APartKeepsItsBlockAndItsRuns) {
    const auto g = Access::partOfThree('G');
    ASSERT_EQ(g.candidates.size(), 2u);
    EXPECT_EQ(g.candidates[1].dd_idx_1, 2);
    EXPECT_EQ(g.y, Eigen::Vector2d(1.0, 3.0));
    EXPECT_EQ(g.Q, (Eigen::Matrix2d() << 11, 13, 31, 33).finished());
    EXPECT_EQ(g.T.rows(), 2);
    EXPECT_EQ(g.T.cols(), 3);
    EXPECT_DOUBLE_EQ(g.T(1, 2), 1.0);
    EXPECT_EQ(g.shift, Eigen::Vector2d(10.0, 30.0));
    EXPECT_EQ(g.q_formal, Eigen::Vector2d(100.0, 300.0));
    EXPECT_EQ(g.q_conditions, Eigen::Vector2d(1000.0, 3000.0));
    EXPECT_EQ(g.y0, (std::vector<double>{ 0.1, 0.3 }));
    EXPECT_EQ(g.q0, (std::vector<double>{ 0.01, 0.03 }));
    EXPECT_EQ(g.has_run, (std::vector<bool>{ true, false }));
    EXPECT_EQ(g.Q_formal.size(), 0);
    EXPECT_TRUE(Access::partOfThree('C').candidates.empty());
}

TEST(ArFixByConstellation, BothPartsRefusedEndAsTheLargestPart) {
    // GPS with three candidates, one 0.3 off; BeiDou with two, one 0.3 off: both parts are
    // refused at the cap and the call ends as the GPS part (the larger one).
    const ArScene g("G12", { { "G15", 3.02, 1.02 }, { "G05", 7.30, 2.30 }, { "G20", -4.01, -6.01 } });
    const ArScene s = merge(g, beidouOnePairOff());
    ArStageRig on(baseConfig(true));
    const AmbiguityResolution r = Access::run(*on.resolver, s.pairs, s.x, s.P, s.obs);
    EXPECT_FALSE(r.success);
    EXPECT_EQ(r.ending, ArEnding::PairFrac);
    EXPECT_TRUE(r.fixed_dd_rows.empty());
    ASSERT_EQ(r.split_endings.size(), 2u);
    EXPECT_EQ(r.split_endings[1].n_candidates, 3);
    EXPECT_DOUBLE_EQ(r.search_ratio, r.split_endings[1].ratio);
}

TEST(ArFixByConstellation, OneConstellationGivesTodaysResultToTheLastBit) {
    const std::vector<ArScene> scenes = {
        ArScene("G12", { { "G15", 3.02, 1.02 }, { "G05", 7.03, 2.03 }, { "G20", -4.01, -6.01 } }),   // accepted
        ArScene("G12", { { "G15", 3.02, 1.02 }, { "G05", 7.30, 2.30 }, { "G20", -4.01, -6.01 } }),   // refused at the cap
    };
    for (const ArScene& s : scenes) {
        ArStageRig off(baseConfig(false));
        ArStageRig on(baseConfig(true));
        const AmbiguityResolution a = Access::run(*off.resolver, s.pairs, s.x, s.P, s.obs);
        const AmbiguityResolution b = Access::run(*on.resolver, s.pairs, s.x, s.P, s.obs);
        EXPECT_EQ(a.success, b.success);
        EXPECT_EQ(a.ending, b.ending);
        EXPECT_EQ(a.num_fixed, b.num_fixed);
        EXPECT_EQ(a.ratio, b.ratio);
        EXPECT_EQ(a.search_ratio, b.search_ratio);
        EXPECT_EQ(a.p_succ, b.p_succ);
        EXPECT_EQ(maxAbsDiff(a.fixed_state, b.fixed_state), 0.0);
        EXPECT_EQ(maxAbsDiff(a.fixed_covariance, b.fixed_covariance), 0.0);
        ASSERT_EQ(a.fixed_dd_rows.size(), b.fixed_dd_rows.size());
        for (std::size_t k = 0; k < a.fixed_dd_rows.size(); ++k) {
            EXPECT_EQ(a.fixed_dd_rows[k].state_idx_i, b.fixed_dd_rows[k].state_idx_i);
            EXPECT_EQ(a.fixed_dd_rows[k].state_idx_ref, b.fixed_dd_rows[k].state_idx_ref);
        }
        ASSERT_EQ(b.split_endings.size(), 1u);
        EXPECT_EQ(b.split_endings[0].ending, b.ending);
    }
    // The scenes are what they claim: the first accepted, the second refused at the cap.
    ArStageRig probe(baseConfig(false));
    EXPECT_TRUE(Access::run(*probe.resolver, scenes[0].pairs, scenes[0].x, scenes[0].P, scenes[0].obs).success);
    EXPECT_EQ(Access::run(*probe.resolver, scenes[1].pairs, scenes[1].x, scenes[1].P, scenes[1].obs).ending,
              ArEnding::PairFrac);
}

TEST(ArFixByConstellation, HeldCensusPerConstellationRecordsBothEdges) {
    using HeldMap = std::map<std::pair<std::string, std::string>, int>;
    ArStageRig rig(baseConfig(true));
    auto census = [&](const HeldMap& h) {
        AmbiguityResolution r;
        Access::census(*rig.resolver, h, r);
        return r;
    };
    // Epoch 1: two GPS pairs held (two signals each), the BeiDou pair not.
    AmbiguityResolution r = census({ { { "G05", "G12" }, 2 }, { { "G15", "G12" }, 2 }, { { "C25", "C23" }, 1 } });
    ASSERT_EQ(r.split_events.size(), 1u);
    EXPECT_EQ(r.split_events[0].system, 'G');
    EXPECT_TRUE(r.split_events[0].start);
    EXPECT_EQ(r.split_events[0].n_held, 2);
    EXPECT_EQ(r.held_by_system.at('C'), 0);
    EXPECT_EQ(r.held_by_system.at('G'), 2);
    // Epoch 2: the same, no edge.
    r = census({ { { "G05", "G12" }, 2 }, { { "G15", "G12" }, 2 }, { { "C25", "C23" }, 1 } });
    EXPECT_TRUE(r.split_events.empty());
    // Epoch 3: GPS still present, no longer held: an end while present.
    r = census({ { { "G05", "G12" }, 1 }, { { "C25", "C23" }, 1 } });
    ASSERT_EQ(r.split_events.size(), 1u);
    EXPECT_EQ(r.split_events[0].system, 'G');
    EXPECT_FALSE(r.split_events[0].start);
    EXPECT_EQ(r.split_events[0].n_held, 2);
    EXPECT_TRUE(r.split_events[0].present);
    // Epoch 4: BeiDou held, GPS absent: a BeiDou start.
    r = census({ { { "C25", "C23" }, 2 } });
    ASSERT_EQ(r.split_events.size(), 1u);
    EXPECT_EQ(r.split_events[0].system, 'C');
    EXPECT_TRUE(r.split_events[0].start);
    EXPECT_EQ(r.held_by_system.count('G'), 0u);
    // Epoch 5: no pairs: BeiDou ends by absence.
    r = census({});
    ASSERT_EQ(r.split_events.size(), 1u);
    EXPECT_EQ(r.split_events[0].system, 'C');
    EXPECT_FALSE(r.split_events[0].start);
    EXPECT_FALSE(r.split_events[0].present);
    EXPECT_TRUE(r.held_by_system.empty());

    const auto& c = rig.resolver->splitCounters();
    EXPECT_EQ(c.at('G').census_epochs, 3);
    EXPECT_EQ(c.at('G').held_pair_epochs, 4);
    EXPECT_EQ(c.at('G').held_starts, 1);
    EXPECT_EQ(c.at('G').held_ends_present, 1);
    EXPECT_EQ(c.at('G').held_ends_absent, 0);
    EXPECT_EQ(c.at('C').census_epochs, 4);
    EXPECT_EQ(c.at('C').held_pair_epochs, 1);
    EXPECT_EQ(c.at('C').held_starts, 1);
    EXPECT_EQ(c.at('C').held_ends_absent, 1);
    EXPECT_EQ(rig.resolver->fixByConstellationRunEndLine(),
              "Fix by constellation: C: 0 searched, 0 fixed (0 candidates), refused none; census 4 epochs, "
              "1 held pair-epochs; held set 1 starts, 0 ends while present, 1 by absence | G: 0 searched, "
              "0 fixed (0 candidates), refused none; census 3 epochs, 4 held pair-epochs; held set 1 starts, "
              "1 ends while present, 0 by absence");
}

TEST(ArFixByConstellation, RunEndLineWithoutAnySearch) {
    ArStageRig rig(baseConfig(true));
    EXPECT_EQ(rig.resolver->fixByConstellationRunEndLine(), "Fix by constellation: no constellation searched");
}

TEST(ArFixByConstellation, TraceColumnsOnlyWithTheKey) {
    EXPECT_EQ(consumerTraceHeader(false), std::string(kConsumerTraceHeader));
    const std::string h = consumerTraceHeader(true);
    ASSERT_GE(h.size(), 30u);
    EXPECT_EQ(h.substr(h.size() - 30), ",ar_gate_by_sys,n_held_by_sys\n");

    AmbiguityResolution ar;
    ar.split_endings  = { { 'C', 2, ArEnding::PairFrac, 6.0, 0.0 }, { 'G', 2, ArEnding::Fixed, 2401.0, 1.0 } };
    ar.held_by_system = { { 'C', 0 }, { 'G', 2 } };
    EXPECT_EQ(consumerArGateBySystemLabel(true, ar), "C:pair_frac;G:fixed");
    EXPECT_EQ(consumerHeldBySystemLabel(true, ar), "C:0;G:2");
    EXPECT_EQ(consumerArGateBySystemLabel(false, ar), "");

    ConsumerTraceRow row;
    fillConsumerTraceAr(row, true, ar);
    const std::string off = formatConsumerTraceRow(row);
    row.by_constellation = true;
    const std::string on = formatConsumerTraceRow(row);
    EXPECT_EQ(on, off.substr(0, off.size() - 1) + ",C:pair_frac;G:fixed,C:0;G:2\n");
}
