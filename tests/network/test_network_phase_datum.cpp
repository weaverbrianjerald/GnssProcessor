/**
 * @file test_network_phase_datum.cpp
 * @brief Unit tests for the phase-bias↔ambiguity datum maintenance seam
 *        (network/solve/PhaseDatum.hpp), decomposition INC-8.
 *
 * Covers healNearNullPhaseBias, the prioritized-datum spectrum-based drop and
 * soft anchor relocated unchanged out of the network run loop: a phase-bias
 * column left below the rank-gate cutoff (its only ambiguity anchor dropped, or
 * weak clock separation) is soft-anchored toward 0 at σ = 1 m, so one weak
 * column does not withhold the whole epoch.  The soft anchor uses the same
 * cutoff as the gate it protects (NetworkEstimator::kNullSpaceTol), which the
 * throw-before / pass-after gate assertions here pin down.
 *
 * The INC-8b functions of the same seam (candidate census, prioritized anchor
 * election with incumbent carry) are not tested in this
 * file; the fixture below is kept reusable for them.
 */

#include <gtest/gtest.h>
#include <Eigen/Dense>

#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "network/solve/PhaseDatum.hpp"
#include "network/solve/Sbasis.hpp"
#include "filter/StateKeySchema.hpp"

namespace GnssProcessor {
namespace {

// Minimal single-station system with an optionally-orphaned phase-bias column:
// shared columns [CLK(G01), PB(G01,L1), PB(G02,L1)], locals [a_r, M1(, M2)].
//   code   P(G01)  = a_r − c                      (anchors CLK via the local clock)
//   phase  Φ(G01)  = a_r − c + b1 + M1            (+ 1e10 pivot pin M1 = 0)
//   phase  Φ(G02)  = a_r     + b2 + M2            (+ 1e10 pivot pin M2 = 0),
//                                                  only when anchor_second
// The clock gauge (δc = δa_r common shift) is pinned by a folded tight
// constraint row (the anchor-free datum realization), so the declared datum
// dimension is 0 and the only possible near-null direction is a phase-bias
// column.  With anchor_second=false, PB(G02,L1) has no rows at all: the
// "dropped anchor station" orphan that the soft anchor handles.
struct HealFixture {
    NetworkEstimator est;
    std::set<std::string> keys;   // this epoch's shared phase-bias key set

    void build(bool anchor_second) {
        const Eigen::Index c   = est.registerClock("G01");
        const Eigen::Index pb1 = est.registerPhaseBias("G01", "L1");
        const Eigen::Index pb2 = est.registerPhaseBias("G02", "L1");
        keys = { StateKeys::makeSatPhaseBiasKey("G01", "L1"),
                 StateKeys::makeSatPhaseBiasKey("G02", "L1") };

        est.beginEpoch();
        const Eigen::Index n_local = anchor_second ? 3 : 2;   // [a_r, M1(, M2)]
        const Eigen::Index m       = anchor_second ? 5 : 3;
        Eigen::MatrixXd A_s = Eigen::MatrixXd::Zero(m, est.numShared());
        Eigen::MatrixXd A_r = Eigen::MatrixXd::Zero(m, n_local);
        Eigen::VectorXd w   = Eigen::VectorXd::Ones(m);
        Eigen::VectorXd y   = Eigen::VectorXd::Zero(m);
        // code: P = a_r − c
        A_s(0, c) = -1.0; A_r(0, 0) = 1.0;
        // phase: Φ = a_r − c + b1 + M1
        A_s(1, c) = -1.0; A_s(1, pb1) = 1.0; A_r(1, 0) = 1.0; A_r(1, 1) = 1.0;
        // local pivot-ambiguity pin M1 = 0 (fixes the b1↔M1 gauge)
        A_r(2, 1) = 1.0; w(2) = 1e10;
        if (anchor_second) {
            // phase: Φ = a_r + b2 + M2, plus its pivot pin M2 = 0
            A_s(3, pb2) = 1.0; A_r(3, 0) = 1.0; A_r(3, 2) = 1.0;
            A_r(4, 2) = 1.0; w(4) = 1e10;
        }
        est.addStation(A_s, A_r, w, y);

        // Fold the clock gauge as a tight constraint row before the rank gate
        // (declared dimension 0), like the sum-to-zero clock datum does.
        Eigen::MatrixXd H = Eigen::MatrixXd::Zero(1, est.numShared());
        H(0, c) = 1.0;
        est.addSharedConstraintRows(H, Eigen::VectorXd::Zero(1),
                                    NetworkSbasis::kClockGaugeWeight);
    }
};

// The three guard short-circuits return 0 without touching the spectrum or the
// capture channel: legacy datum (prioritized=false), an empty estimator
// (numShared()==0), and an empty phase-bias key set.
TEST(NetworkPhaseDatumTest, ReturnsZeroWhenNotPrioritizedOrEmpty) {
    std::vector<NetworkEstimator::SharedPrior> cap;

    // (a) prioritized = false: immediate 0 even over a real layout + key set.
    {
        NetworkEstimator est;
        est.registerClock("G01");
        est.registerPhaseBias("G01", "L1");
        const std::set<std::string> keys{ StateKeys::makeSatPhaseBiasKey("G01", "L1") };
        EXPECT_EQ(healNearNullPhaseBias(est, keys, /*prioritized=*/false,
                                        /*armed=*/true, cap), 0);
    }
    // (b) empty estimator (numShared() == 0): 0 before any spectrum work.
    {
        NetworkEstimator est;
        const std::set<std::string> keys{ StateKeys::makeSatPhaseBiasKey("G01", "L1") };
        EXPECT_EQ(healNearNullPhaseBias(est, keys, /*prioritized=*/true,
                                        /*armed=*/true, cap), 0);
    }
    // (c) empty key set: 0.
    {
        NetworkEstimator est;
        est.registerClock("G01");
        est.registerPhaseBias("G01", "L1");
        EXPECT_EQ(healNearNullPhaseBias(est, {}, /*prioritized=*/true,
                                        /*armed=*/true, cap), 0);
    }
    EXPECT_TRUE(cap.empty());   // capture channel untouched in all three
}

// The orphan PB(G02,L1) column (its only anchor station dropped) is a real null
// direction: the full-rank gate throws before the call, the call soft-anchors
// that one column ({PhaseBias, G02, L1, 0, info 1.0}, i.e. σ = 1 m, mirrored
// into cap_priors iff the within-epoch replay is armed), and the same gate at
// the same cutoff passes afterwards.
TEST(NetworkPhaseDatumTest, HealsOrphanPhaseBiasColumn) {
    for (const bool armed : {true, false}) {
        HealFixture f;
        f.build(/*anchor_second=*/false);
        NetworkSbasis sb;

        // Before: one near-null direction vs declared dimension 0 -> throws.
        EXPECT_THROW(sb.assertNullSpaceRank(f.est.reducedSharedNormals(), 0,
                                            NetworkEstimator::kNullSpaceTol),
                     std::runtime_error)
            << "armed=" << armed;

        std::vector<NetworkEstimator::SharedPrior> cap;
        EXPECT_EQ(healNearNullPhaseBias(f.est, f.keys, /*prioritized=*/true,
                                        armed, cap), 1)
            << "armed=" << armed;

        if (armed) {
            ASSERT_EQ(cap.size(), 1u);
            EXPECT_EQ(cap[0].kind, SharedParamKind::PhaseBias);
            EXPECT_EQ(cap[0].sat, "G02");
            EXPECT_EQ(cap[0].signal, "L1");
            EXPECT_EQ(cap[0].value, 0.0);
            EXPECT_EQ(cap[0].info, 1.0);     // σ = 1 m soft anchor
        } else {
            EXPECT_TRUE(cap.empty());        // replay not armed: nothing mirrored
        }

        // After: the residual gauge is resolved and the gate no longer throws.
        EXPECT_NO_THROW(sb.assertNullSpaceRank(f.est.reducedSharedNormals(), 0,
                                               NetworkEstimator::kNullSpaceTol))
            << "armed=" << armed;
    }
}

/// Phase biases tied to each other in groups, and nothing else: each group's common level is one
/// undetermined direction, on which a bias of a group of n has the part 1/sqrt(n).
struct TiedGroups {
    NetworkEstimator est;
    std::set<std::string> keys;
    Eigen::Index clock{-1};

    /// @p clock_group: that group is tied to the satellite clock too, so the clock's pin holds its level.
    explicit TiedGroups(const std::vector<int>& sizes, int clock_group = -1) {
        clock = est.registerClock("G01");
        std::vector<std::vector<Eigen::Index>> cols;
        int sat = 1;
        for (const int n : sizes) {
            cols.emplace_back();
            for (int k = 0; k < n; ++k, ++sat) {
                const std::string id = (sat < 10 ? "G0" : "G") + std::to_string(sat);
                cols.back().push_back(est.registerPhaseBias(id, "L1C"));
                keys.insert(StateKeys::makeSatPhaseBiasKey(id, "L1C"));
            }
        }
        est.beginEpoch();
        // One station with one code row: a_r - c.
        Eigen::MatrixXd A_s = Eigen::MatrixXd::Zero(1, est.numShared());
        A_s(0, clock) = -1.0;
        const Eigen::MatrixXd A_r = Eigen::MatrixXd::Ones(1, 1);
        const Eigen::VectorXd w = Eigen::VectorXd::Ones(1), y = Eigen::VectorXd::Zero(1);
        est.addStation(A_s, A_r, w, y);
        const auto tie = [&](Eigen::Index a, Eigen::Index b) {
            Eigen::MatrixXd H = Eigen::MatrixXd::Zero(1, est.numShared());
            H(0, a) = 1.0;
            H(0, b) = -1.0;
            est.addSharedConstraintRows(H, Eigen::VectorXd::Zero(1), 1.0e4);
        };
        for (std::size_t g = 0; g < cols.size(); ++g) {
            for (std::size_t k = 1; k < cols[g].size(); ++k) tie(cols[g][0], cols[g][k]);
            if (static_cast<int>(g) == clock_group) tie(clock, cols[g][0]);
        }
    }

    int nullCount() {
        int observed = -1;
        try {
            NetworkSbasis{}.assertNullSpaceRank(est.reducedSharedNormals(), 0, est.rankGateTol(), &observed);
        } catch (const std::runtime_error&) {
        }
        return observed;
    }
};

// A direction shared by many biases has a small part of each: 0.18 for thirty.  It is found all
// the same, one bias settles it, and the anchor lifts it over the cutoff.  Two such directions
// have the same eigenvalue, so the decomposition may mix them: one bias of each group is taken.
TEST(NetworkPhaseDatumTest, ADirectionSharedByManyBiasesTakesOneAnchor) {
    TiedGroups f({30, 12});
    const NetworkEstimator::Datum datum = {{f.clock, 0.0}};
    ASSERT_EQ(f.nullCount(), 3) << "the clock's level and the two groups'";
    std::vector<NetworkEstimator::SharedPrior> cap;
    EXPECT_EQ(healNearNullPhaseBias(f.est, f.keys, true, true, cap, nullptr, nullptr, datum), 2);
    ASSERT_EQ(cap.size(), 2u);
    const auto number = [](const NetworkEstimator::SharedPrior& p) { return std::stoi(p.sat.substr(1)); };
    EXPECT_LE(number(cap[0]), 30);
    EXPECT_GT(number(cap[1]), 30);
    EXPECT_NEAR(cap[0].info, 0.09 * 30, 1e-6);   // the direction gets 0.09, as from a bias with the part 0.3
    EXPECT_NEAR(cap[1].info, 0.09 * 12, 1e-6);
    EXPECT_EQ(f.nullCount(), 1) << "the clock's level is left to the datum";
}

// A level the datum's pin holds is no undetermined direction, though it reaches into the phase
// biases: only the other group is anchored, and the count comes out as declared.
TEST(NetworkPhaseDatumTest, ALevelTheDatumHoldsIsLeftAlone) {
    TiedGroups f({5, 4}, /*clock_group=*/0);
    const NetworkEstimator::Datum datum = {{f.clock, 0.0}};
    ASSERT_EQ(f.nullCount(), 2);
    std::vector<NetworkEstimator::SharedPrior> cap;
    EXPECT_EQ(healNearNullPhaseBias(f.est, f.keys, true, true, cap, nullptr, nullptr, datum), 1);
    ASSERT_EQ(cap.size(), 1u);
    EXPECT_GE(std::stoi(cap[0].sat.substr(1)), 6) << "a bias of the group no pin holds";
    EXPECT_EQ(cap[0].info, 1.0);
    EXPECT_EQ(f.nullCount(), 1);
}

// A fully pinned/informed system (both PB columns anchored by their pivot pins,
// clock gauge folded) has no near-null direction: no column is soft-anchored
// and no prior is folded or captured.
TEST(NetworkPhaseDatumTest, LeavesWellAnchoredColumnsAlone) {
    HealFixture f;
    f.build(/*anchor_second=*/true);
    NetworkSbasis sb;

    // Sanity: the system is full-rank at the gate's own cutoff.
    EXPECT_NO_THROW(sb.assertNullSpaceRank(f.est.reducedSharedNormals(), 0,
                                           NetworkEstimator::kNullSpaceTol));

    std::vector<NetworkEstimator::SharedPrior> cap;
    EXPECT_EQ(healNearNullPhaseBias(f.est, f.keys, /*prioritized=*/true,
                                    /*armed=*/true, cap), 0);
    EXPECT_TRUE(cap.empty());
}

} // namespace
} // namespace GnssProcessor
