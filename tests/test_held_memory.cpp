/**
 * @file test_held_memory.cpp
 * @brief Unit tests for the detached hold's memory (filter/HeldMemory.hpp): the conditioned solution
 *        against a fed-back hold, the memory under a change of the search reference and under a reset
 *        of its anchor, the level of the set statistic on simulated nulls, the entry refusal, the
 *        closure of the membership counts and the snapshot record.
 *
 * Suite name @c HeldMemoryTest is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "filter/AmbiguityResolverStages.hpp"
#include "filter/HeldMemory.hpp"
#include "filter/StateKeySchema.hpp"
#include "filter/StateManager.hpp"
#include "logging/LogManager.hpp"
#include "realtime/RtStateSnapshot.hpp"

#include <fmt/format.h>

#include <cmath>
#include <random>
#include <sstream>
#include <string>
#include <vector>

namespace GnssProcessor {
namespace {

constexpr double kLam = 0.19029367;   // GPS L1 [m]
constexpr double kHoldVar = 1e-7;     // the reference user's hold_variance [m^2]

/// GPS L1C ambiguities of @p sats in a five-core-state manager, at lambda * n_true + offset, float sd @p sd_m.
void addAmbiguities(StateManager& sm, const std::vector<std::string>& sats, const std::vector<int>& n_true,
                    double offset_m, double sd_m) {
    for (std::size_t k = 0; k < sats.size(); ++k)
        sm.addAmbiguity(StateKeys::makeAmbiguityKey(sats[k], "L1C"), kLam * n_true[k] + offset_m + 0.01 * (k + 1),
                        sd_m);
}

/// Rows a_s - a_ref = lambda (n_s - n_ref) for every satellite against @p ref (the search's own pairs).
std::vector<HeldRow> pairsAgainst(const StateManager& sm, const std::vector<std::string>& sats,
                                  const std::vector<int>& n_true, std::size_t ref) {
    std::vector<HeldRow> rows;
    const int ir = sm.getAmbiguityIndex(StateKeys::makeAmbiguityKey(sats[ref], "L1C"));
    for (std::size_t k = 0; k < sats.size(); ++k) {
        if (k == ref) continue;
        HeldRow r;
        r.signal = "L1C";
        r.sat = sats[k];
        r.anchor = sats[ref];
        r.idx_sat = sm.getAmbiguityIndex(StateKeys::makeAmbiguityKey(sats[k], "L1C"));
        r.idx_anchor = ir;
        r.lambda_m = kLam;
        r.n = n_true[k] - n_true[ref];
        rows.push_back(r);
    }
    return rows;
}

HeldWavelengthFn l1() {
    return [](const std::string&, const std::string&) { return kLam; };
}

}  // namespace

// ---------------------------------------------------------------------------
// 1. The conditioned solution against a fed-back hold (card HRT section 6a)
// ---------------------------------------------------------------------------

TEST(HeldMemoryTest, ConditioningOnceEqualsAHoldInstalledAndCarried) {
    // Two random-walk states (q = 0.01 m^2 per step) and three constant ambiguities; one scalar
    // measurement per state per epoch through a mixing row.  Run A: float to the end, then the rows
    // once.  Run B: the rows installed at epoch 20 (the search's install) and carried to the end.
    const int nx = 5, n_ep = 60;
    std::mt19937 rng(7);
    std::normal_distribution<double> nd(0.0, 1.0);
    Eigen::VectorXd x0 = Eigen::VectorXd::Zero(nx);
    Eigen::MatrixXd P0 = Eigen::MatrixXd::Identity(nx, nx) * 4.0;
    Eigen::MatrixXd Q = Eigen::MatrixXd::Zero(nx, nx);
    Q(0, 0) = Q(1, 1) = 0.01;
    std::vector<Eigen::MatrixXd> Hs;
    std::vector<Eigen::VectorXd> zs;
    for (int k = 0; k < n_ep; ++k) {
        Eigen::MatrixXd H = Eigen::MatrixXd::Zero(3, nx);
        for (int i = 0; i < 3; ++i) {
            H(i, 0) = std::cos(0.1 * k + i);
            H(i, 1) = std::sin(0.07 * k + 2 * i);
            H(i, 2 + i) = 1.0;
        }
        Hs.push_back(H);
        Eigen::VectorXd z(3);
        for (int i = 0; i < 3; ++i) z(i) = 0.3 * nd(rng);
        zs.push_back(z);
    }
    const Eigen::MatrixXd R = Eigen::MatrixXd::Identity(3, 3) * 0.0004;
    std::vector<HeldRow> rows(2);
    rows[0].idx_sat = 3; rows[0].idx_anchor = 2; rows[0].lambda_m = kLam; rows[0].n = 4;
    rows[1].idx_sat = 4; rows[1].idx_anchor = 2; rows[1].lambda_m = kLam; rows[1].n = -2;

    auto run = [&](bool install_at_20, Eigen::VectorXd& x, Eigen::MatrixXd& P) {
        x = x0;
        P = P0;
        for (int k = 0; k < n_ep; ++k) {
            P += Q;
            const Eigen::MatrixXd S = Hs[k] * P * Hs[k].transpose() + R;
            const Eigen::MatrixXd K = P * Hs[k].transpose() * S.inverse();
            x += K * (zs[k] - Hs[k] * x);
            P = (Eigen::MatrixXd::Identity(nx, nx) - K * Hs[k]) * P;
            P = 0.5 * (P + P.transpose());
            if (install_at_20 && k == 20) {
                Eigen::VectorXd xc;
                Eigen::MatrixXd Pc;
                conditionOnHeld(x, P, rows, kHoldVar, xc, Pc);
                x = xc;
                P = Pc;
            }
        }
    };
    Eigen::VectorXd xa, xb;
    Eigen::MatrixXd Pa, Pb;
    run(false, xa, Pa);
    Eigen::VectorXd xa_c;
    Eigen::MatrixXd Pa_c;
    conditionOnHeld(xa, Pa, rows, kHoldVar, xa_c, Pa_c);
    run(true, xb, Pb);
    EXPECT_LT((xa_c - xb).cwiseAbs().maxCoeff(), 1e-9);
    EXPECT_LT((Pa_c - Pb).cwiseAbs().maxCoeff(), 1e-9);
    // And the conditioned double differences sit where a pseudo-observation of variance r puts
    // them: residual d_c = r (r I + Q_dd)^-1 d, with d the float's offset from the integers in metres.
    Eigen::MatrixXd Hd = Eigen::MatrixXd::Zero(2, nx);
    Hd(0, 3) = 1.0; Hd(0, 2) = -1.0;
    Hd(1, 4) = 1.0; Hd(1, 2) = -1.0;
    Eigen::Vector2d nm(4.0 * kLam, -2.0 * kLam);
    const Eigen::Vector2d d = Hd * xa - nm;
    const Eigen::Matrix2d Qdd = Hd * Pa * Hd.transpose();
    const Eigen::Vector2d d_c_expected = kHoldVar * (kHoldVar * Eigen::Matrix2d::Identity() + Qdd).inverse() * d;
    const Eigen::Vector2d d_c = Hd * xa_c - nm;
    EXPECT_LT((d_c - d_c_expected).cwiseAbs().maxCoeff(), 1e-9);
    EXPECT_LT(d_c.norm(), d.norm());
}

TEST(HeldMemoryTest, NoRowsLeavesTheStateUnchanged) {
    Eigen::VectorXd x = Eigen::VectorXd::LinSpaced(4, 1.0, 4.0);
    Eigen::MatrixXd P = Eigen::MatrixXd::Identity(4, 4);
    Eigen::VectorXd xo;
    Eigen::MatrixXd Po;
    conditionOnHeld(x, P, {}, kHoldVar, xo, Po);
    EXPECT_EQ(xo, x);
    EXPECT_EQ(Po, P);
}

// ---------------------------------------------------------------------------
// 2. The memory free of the search reference
// ---------------------------------------------------------------------------

TEST(HeldMemoryTest, AChangeOfTheSearchReferenceChangesNoIntegerOfTheMemory) {
    GnssConfig cfg;
    LogManager log;
    StateManager sm{ 5, log, cfg };
    const std::vector<std::string> sats{ "G02", "G05", "G09", "G12" };
    const std::vector<int> n_true{ 11, -3, 7, 20 };
    addAmbiguities(sm, sats, n_true, 0.37, 0.3);
    const Eigen::VectorXd x = sm.getStateVector();
    const Eigen::MatrixXd P = sm.getCovariance();

    // The fix as the search installs it against G02, then against G12.
    Eigen::VectorXd x1, x2;
    Eigen::MatrixXd P1, P2;
    conditionOnHeld(x, P, pairsAgainst(sm, sats, n_true, 0), kHoldVar, x1, P1);
    conditionOnHeld(x, P, pairsAgainst(sm, sats, n_true, 3), kHoldVar, x2, P2);

    HeldMemory m;
    const HeldHarvest h1 = heldMemoryHarvest(m, sm, x1, P1, kHoldVar, l1());
    EXPECT_EQ(h1.joined, 4);
    ASSERT_EQ(m.groups.size(), 1u);
    const HeldGroup g1 = m.groups.begin()->second;
    const HeldHarvest h2 = heldMemoryHarvest(m, sm, x2, P2, kHoldVar, l1());
    EXPECT_EQ(h2.joined, 0);
    EXPECT_EQ(h2.changed, 0);
    const HeldGroup& g2 = m.groups.begin()->second;
    EXPECT_EQ(g2.anchor, g1.anchor);
    for (std::size_t a = 0; a < sats.size(); ++a)
        for (std::size_t b = 0; b < sats.size(); ++b)
            EXPECT_EQ(g2.integerOf(sats[a]) - g2.integerOf(sats[b]), n_true[a] - n_true[b]);
}

TEST(HeldMemoryTest, AResetOfTheAnchorRekeysAndKeepsEveryOtherMember) {
    GnssConfig cfg;
    LogManager log;
    StateManager sm{ 5, log, cfg };
    const std::vector<std::string> sats{ "G02", "G05", "G09", "G12" };
    const std::vector<int> n_true{ 11, -3, 7, 20 };
    addAmbiguities(sm, sats, n_true, 0.37, 0.3);
    Eigen::VectorXd xf;
    Eigen::MatrixXd Pf;
    conditionOnHeld(sm.getStateVector(), sm.getCovariance(), pairsAgainst(sm, sats, n_true, 1), kHoldVar, xf, Pf);
    HeldMemory m;
    heldMemoryHarvest(m, sm, xf, Pf, kHoldVar, l1());
    ASSERT_EQ(m.groups.size(), 1u);
    const std::string anchor = m.groups.begin()->second.anchor;

    ASSERT_TRUE(sm.resetAmbiguity(StateKeys::makeAmbiguityKey(anchor, "L1C"), 10.0));
    const HeldForget f = heldMemoryForget(m, sm);
    EXPECT_EQ(f.restarted, 1);
    EXPECT_EQ(f.rekeyed, 1);
    EXPECT_EQ(f.absent, 0);
    ASSERT_EQ(m.groups.size(), 1u);
    const HeldGroup& g = m.groups.begin()->second;
    EXPECT_NE(g.anchor, anchor);
    EXPECT_FALSE(g.holds(anchor));
    EXPECT_EQ(g.members(), 3);
    for (std::size_t a = 0; a < sats.size(); ++a)
        for (std::size_t b = 0; b < sats.size(); ++b)
            if (sats[a] != anchor && sats[b] != anchor)
                EXPECT_EQ(g.integerOf(sats[a]) - g.integerOf(sats[b]), n_true[a] - n_true[b]);
}

TEST(HeldMemoryTest, AMemberThatRestartsOrLeavesTheStateLeavesAlone) {
    GnssConfig cfg;
    LogManager log;
    StateManager sm{ 5, log, cfg };
    const std::vector<std::string> sats{ "G02", "G05", "G09", "G12", "G17" };
    const std::vector<int> n_true{ 1, 2, 3, 4, 5 };
    addAmbiguities(sm, sats, n_true, 0.0, 0.3);
    Eigen::VectorXd xf;
    Eigen::MatrixXd Pf;
    conditionOnHeld(sm.getStateVector(), sm.getCovariance(), pairsAgainst(sm, sats, n_true, 0), kHoldVar, xf, Pf);
    HeldMemory m;
    heldMemoryHarvest(m, sm, xf, Pf, kHoldVar, l1());
    const std::string anchor = m.groups.begin()->second.anchor;
    std::vector<std::string> others;
    for (const auto& s : sats)
        if (s != anchor) others.push_back(s);
    ASSERT_TRUE(sm.resetAmbiguity(StateKeys::makeAmbiguityKey(others[0], "L1C"), 10.0));
    ASSERT_TRUE(sm.removeAmbiguity(StateKeys::makeAmbiguityKey(others[1], "L1C")));
    const HeldForget f = heldMemoryForget(m, sm);
    EXPECT_EQ(f.restarted, 1);
    EXPECT_EQ(f.absent, 1);
    EXPECT_EQ(f.rekeyed, 0);
    EXPECT_EQ(m.memberCount(), 3);
    EXPECT_EQ(m.groups.begin()->second.anchor, anchor);
}

// ---------------------------------------------------------------------------
// 3. The level of the set statistic on simulated nulls; the entry refusal
// ---------------------------------------------------------------------------

namespace {

/// A memory of the right integers over @p k + 1 satellites and a manager whose float block has a
/// correlated covariance; returns the ambiguity indices.
std::vector<int> nullBed(StateManager& sm, HeldMemory& m, int k, std::vector<int>& n_true) {
    std::vector<std::string> sats;
    for (int i = 0; i <= k; ++i) {
        sats.push_back(fmt::format("G{:02d}", 2 + 3 * i));
        n_true.push_back(5 * i - 7);
    }
    addAmbiguities(sm, sats, n_true, 0.0, 0.02);
    HeldGroup g;
    g.constellation = 'G';
    g.signal = "L1C";
    g.lambda_m = kLam;
    g.anchor = sats[0];
    for (int i = 1; i <= k; ++i) g.sats[sats[i]] = HeldEntry{ n_true[i] - n_true[0], 1 };
    m.groups[heldGroupKey('G', "L1C")] = g;
    std::vector<int> idx;
    for (const auto& s : sats) idx.push_back(sm.getAmbiguityIndex(StateKeys::makeAmbiguityKey(s, "L1C")));
    return idx;
}

}  // namespace

TEST(HeldMemoryTest, TheSetStatisticHoldsItsLevelOnSimulatedNulls) {
    GnssConfig cfg;
    LogManager log;
    StateManager sm{ 5, log, cfg };
    HeldMemory m;
    std::vector<int> n_true;
    const int k = 6;
    const std::vector<int> idx = nullBed(sm, m, k, n_true);
    const int na = k + 1;
    // A correlated float covariance of the ambiguity block (metres^2).
    std::mt19937 rng(11);
    std::normal_distribution<double> nd(0.0, 1.0);
    Eigen::MatrixXd A(na, na);
    for (int i = 0; i < na; ++i)
        for (int j = 0; j < na; ++j) A(i, j) = 0.01 * nd(rng);
    Eigen::MatrixXd Pa = A * A.transpose() + Eigen::MatrixXd::Identity(na, na) * 1e-4;
    const Eigen::MatrixXd L = Pa.llt().matrixL();
    Eigen::MatrixXd P = sm.getCovariance();
    for (int i = 0; i < na; ++i)
        for (int j = 0; j < na; ++j) P(idx[i], idx[j]) = Pa(i, j);
    Eigen::VectorXd x = sm.getStateVector();
    const int n_draw = 200000;
    int above_1e2 = 0, above_1e5 = 0;
    double sum_T = 0.0;
    const double level_1e2 = heldTestLevel(k, 1e-2);
    for (int d = 0; d < n_draw; ++d) {
        Eigen::VectorXd e(na);
        for (int i = 0; i < na; ++i) e(i) = nd(rng);
        const Eigen::VectorXd a = L * e;
        for (int i = 0; i < na; ++i) x(idx[i]) = kLam * n_true[i] + a(i);
        const std::vector<HeldSetTest> t = heldMemoryTest(m, sm, x, P, kHoldTestAlpha);
        ASSERT_EQ(t.size(), 1u);
        ASSERT_EQ(t[0].rows, k);
        sum_T += t[0].T;
        if (t[0].T > level_1e2) ++above_1e2;
        if (t[0].above()) ++above_1e5;
    }
    EXPECT_NEAR(sum_T / n_draw, static_cast<double>(k), 0.05);
    // 1 % level: 2000 expected, binomial sd about 44.
    EXPECT_NEAR(static_cast<double>(above_1e2), 2000.0, 250.0);
    // 1e-5 level: 2 expected.
    EXPECT_LE(above_1e5, 10);
}

TEST(HeldMemoryTest, AWrongIntegerIsAboveTheLevelAndTheRightOneIsNot) {
    GnssConfig cfg;
    LogManager log;
    StateManager sm{ 5, log, cfg };
    HeldMemory m;
    std::vector<int> n_true;
    const std::vector<int> idx = nullBed(sm, m, 4, n_true);
    Eigen::VectorXd x = sm.getStateVector();
    Eigen::MatrixXd P = sm.getCovariance();   // 0.02 m float sd: about 0.15 cycle on a double difference
    for (std::size_t i = 0; i < idx.size(); ++i) x(idx[i]) = kLam * n_true[i];
    const auto right = heldMemoryTest(m, sm, x, P, kHoldTestAlpha);
    ASSERT_EQ(right.size(), 1u);
    EXPECT_FALSE(right[0].above());
    EXPECT_NEAR(right[0].T, 0.0, 1e-9);
    // The candidate with one integer off by one cycle: refused by the entry test.
    HeldMemory wrong = m;
    auto& g = wrong.groups.begin()->second;
    const std::string bad = g.sats.begin()->first;
    g.sats.begin()->second.n += 1;
    const auto t = heldMemoryTest(wrong, sm, x, P, kHoldTestAlpha);
    ASSERT_EQ(t.size(), 1u);
    EXPECT_TRUE(t[0].above());
    EXPECT_EQ(t[0].worst_sat, bad);
    EXPECT_LT(t[0].worst_w, 0.0);   // the float sits one cycle below the claimed integer
}

TEST(HeldMemoryTest, ThePositionFormIsZeroWithoutAHoldAndPositiveAgainstAWrongOne) {
    Eigen::VectorXd x = Eigen::VectorXd::Zero(5);
    Eigen::MatrixXd P = Eigen::MatrixXd::Identity(5, 5) * 0.04;
    P(0, 3) = P(3, 0) = 0.03;
    P(1, 4) = P(4, 1) = 0.03;
    EXPECT_DOUBLE_EQ(heldPositionForm(x, P, x, P, 0), 0.0);
    std::vector<HeldRow> rows(1);
    rows[0].idx_sat = 4; rows[0].idx_anchor = 3; rows[0].lambda_m = kLam; rows[0].n = 3;
    Eigen::VectorXd xc;
    Eigen::MatrixXd Pc;
    conditionOnHeld(x, P, rows, kHoldVar, xc, Pc);
    EXPECT_GT(heldPositionForm(x, P, xc, Pc, 0), 1.0);
}

// ---------------------------------------------------------------------------
// 4. The closure of the membership counts
// ---------------------------------------------------------------------------

TEST(HeldMemoryTest, JoinedEqualsLeftPlusHeldOverASequenceOfEdges) {
    GnssConfig cfg;
    LogManager log;
    StateManager sm{ 5, log, cfg };
    const std::vector<std::string> sats{ "G02", "G05", "G09", "G12" };
    const std::vector<int> n_true{ 1, 4, 9, 16 };
    addAmbiguities(sm, sats, n_true, 0.0, 0.3);
    long long joined = 0, left = 0;
    HeldMemory m;
    auto take = [&]() {
        std::vector<std::string> present;
        std::vector<int> n_present;
        for (std::size_t k = 0; k < sats.size(); ++k)
            if (sm.getAmbiguityIndex(StateKeys::makeAmbiguityKey(sats[k], "L1C")) >= 0) {
                present.push_back(sats[k]);
                n_present.push_back(n_true[k]);
            }
        Eigen::VectorXd xf;
        Eigen::MatrixXd Pf;
        conditionOnHeld(sm.getStateVector(), sm.getCovariance(), pairsAgainst(sm, present, n_present, 0), kHoldVar,
                        xf, Pf);
        joined += heldMemoryHarvest(m, sm, xf, Pf, kHoldVar, l1()).joined;
    };
    auto forget = [&]() {
        const HeldForget f = heldMemoryForget(m, sm);
        left += f.restarted + f.absent + f.emptied;
    };
    take();                                                                     // 4 join
    sm.resetAmbiguity(StateKeys::makeAmbiguityKey(m.groups.begin()->second.anchor, "L1C"), 10.0);
    forget();                                                                   // anchor restarts, re-key
    take();                                                                     // it returns
    sm.removeAmbiguity(StateKeys::makeAmbiguityKey("G09", "L1C"));
    forget();                                                                   // absent
    // Release (the test's act): the whole set leaves.
    left += m.memberCount();
    m.groups.clear();
    take();                                                                     // three join again
    sm.resetAmbiguity(StateKeys::makeAmbiguityKey("G05", "L1C"), 10.0);
    sm.resetAmbiguity(StateKeys::makeAmbiguityKey("G12", "L1C"), 10.0);
    forget();                                                                   // two restart, anchor emptied or kept
    EXPECT_EQ(joined, left + m.memberCount());
}

// ---------------------------------------------------------------------------
// 5. The snapshot record
// ---------------------------------------------------------------------------

TEST(HeldMemoryTest, TheSnapshotCarriesTheMemoryAndAnEmptyMemoryWritesNoLine) {
    RtStateSnapshot s;
    s.snap_week = 2313;
    s.snap_tow = 1000.0;
    s.wall_utc = "2026-12-04T00:00:00Z";
    s.core_size = 1;
    s.state_size = 1;
    s.x = Eigen::VectorXd::Zero(1);
    s.P = Eigen::MatrixXd::Identity(1, 1);
    std::ostringstream empty;
    RtStateSnapshotIO::serialize(empty, s);
    EXPECT_EQ(empty.str().find("\nH,"), std::string::npos);

    HeldGroup g;
    g.constellation = 'G';
    g.signal = "L1C";
    g.lambda_m = kLam;
    g.anchor = "G05";
    g.sats["G09"] = HeldEntry{ -4, 17 };
    g.sats["G12"] = HeldEntry{ 6, 18 };
    s.held.groups[heldGroupKey('G', "L1C")] = g;
    std::ostringstream os;
    RtStateSnapshotIO::serialize(os, s);
    std::istringstream is(os.str());
    RtStateSnapshot back;
    std::string err;
    ASSERT_TRUE(RtStateSnapshotIO::parse(is, back, &err)) << err;
    ASSERT_EQ(back.held.groups.size(), 1u);
    const HeldGroup& b = back.held.groups.begin()->second;
    EXPECT_EQ(b.anchor, "G05");
    EXPECT_DOUBLE_EQ(b.lambda_m, kLam);
    EXPECT_EQ(b.integerOf("G09"), -4);
    EXPECT_EQ(b.integerOf("G12"), 6);
    EXPECT_EQ(b.sats.at("G09").generation, 0u);   // generations are the restoring process's
}

}  // namespace GnssProcessor
