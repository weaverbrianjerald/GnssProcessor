/**
 * @file test_network_coupling_absent.cpp
 * @brief The absent update of a station's carried rows (network.coupling_absent_update) and the
 *        returning station's rows by route (network.trace_station_return): card SRA, section 5.
 *
 *   U1  the oracle: the absent update of a row equals the harvest of the same station present with
 *       no observation (its only row the carried prior row), solved on the normal equations;
 *   U2  the path without the key: the stale row takes the scalar route, whose variance is the
 *       term-by-term sum, and the absent update leaves a stale row untouched;
 *   U3  a column re-realized at the absent epoch: the exact variance, at most the scalar sum;
 *   U4  the fallback: the marginal variance on the stash plus q gap, not the term-by-term sum;
 *   U5  the horizon: a return refuses the row at the same epochs with the key on and off;
 *   U6  a run of 13 absent epochs adds q 13 times;
 *   U7  the return's tally: exact + scalar + fallback = rows, and its event detail;
 *   U8  determinism: two builders give the same bits.
 * The seam's own bookkeeping (the absence record opened, counted and closed at the return, the order
 * of the station walk) runs only inside a network run and is read on the simulator gate through the
 * return's event (card SRA section 7).
 */

#include <gtest/gtest.h>

#include "network/carry/CouplingAbsent.hpp"
#include "network/carry/CouplingExact.hpp"
#include "network/carry/LocalCarryHarvest.hpp"
#include "network/solve/Estimator.hpp"
#include "network/solve/NormalEquations.hpp"
#include "network/state/Entities.hpp"
#include "config/GnssConfig.hpp"
#include "config/GnssConfigTypes.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"

#include <Eigen/Dense>

#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <tuple>
#include <vector>

#include "../support/TestTempDir.hpp"   // per-process, per-test scratch directory
#include "../support/CarriedTerms.hpp"  // coupledShared: a carried term with its identity
#include "../support/CarryKeyIds.hpp"   // testCarryKey: a key of the exact update's maps

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

constexpr int    kNs     = 6;        // shared columns present this epoch: phase biases of G01..G06 L1C
constexpr int    kNp     = 8;        // stash keys: the six, G07 (departed) and G08 (re-realized)
constexpr double kStash  = 1000.0;   // the stash in force (continuous GPS s)
constexpr double kNow    = 1030.0;   // this epoch
constexpr double kGap    = kNow - kStash;
constexpr double kQ      = 5e-8;     // the row's own random walk (m^2/s), the wet delay's

std::string satOf(int p) { return "G0" + std::to_string(p + 1); }

/// A symmetric positive-definite stash covariance with strong correlations and a spread of scales.
Eigen::MatrixXd stashCovariance(std::mt19937& rng) {
    std::normal_distribution<double> nd(0.0, 1.0);
    Eigen::MatrixXd A(kNp, kNp + 3);
    for (int i = 0; i < kNp; ++i)
        for (int j = 0; j < kNp + 3; ++j) A(i, j) = nd(rng);
    Eigen::MatrixXd P = A * A.transpose() + 1e-3 * Eigen::MatrixXd::Identity(kNp, kNp);
    Eigen::VectorXd sc(kNp);
    for (int i = 0; i < kNp; ++i) sc(i) = 1e-2 * std::pow(10.0, -0.5 * (i % 3));
    return sc.asDiagonal() * P * sc.asDiagonal();
}

/// The exact update's epoch: keys 0..5 in S at shared columns 0..5, key 6 departed, key 7 re-realized.
CouplingExactEpoch makeEpoch(const Eigen::MatrixXd& P, const Eigen::VectorXd& shat, const Eigen::VectorXd& q) {
    CouplingExactEpoch ep;
    ep.stash_s = kStash;
    ep.P = P;
    ep.s_of_p.assign(kNp, -1);
    ep.route_p.assign(kNp, static_cast<int>(CouplingExactDRoute::Present));
    ep.clk_p.assign(kNp, 0);
    ep.cc_p.assign(kNp, 'G');
    for (int p = 0; p < kNp; ++p) ep.p_of_key[gnss_test::testCarryKey(SharedParamKind::PhaseBias, satOf(p), "L1C")] = p;
    ep.route_p[6] = static_cast<int>(CouplingExactDRoute::Departed);
    ep.route_p[7] = static_cast<int>(CouplingExactDRoute::Reinit);
    for (int p = 0; p < kNs; ++p) {
        ep.s_of_p[p] = p;
        ep.p_of_s.push_back(p);
        ep.col_of_s.push_back(p);
    }
    ep.q_s = q;
    ep.shat_s = shat;
    EXPECT_TRUE(couplingExactFactor(ep));
    return ep;
}

/// The harvest border over the six shared columns: every column described, a datum-frame diagonal.
HarvestBorder makeBorder(const Eigen::MatrixXd& P) {
    HarvestBorder border;
    border.cov_df = Eigen::MatrixXd::Zero(kNs, kNs);
    for (int j = 0; j < kNs; ++j) {
        border.cov_df(j, j) = P(j, j);
        border.col2desc.emplace(j, gnss_test::coupledShared(SharedParamKind::PhaseBias, satOf(j), "L1C"));
    }
    border.desc_of_col.assign(kNs, nullptr);
    for (const auto& [col, desc] : border.col2desc) border.desc_of_col[static_cast<std::size_t>(col)] = &desc;
    return border;
}

/// A carried row harvested at the stash: terms on keys 0, 1, 3 (in S), 6 (departed) and 7 (re-realized).
LocalCarry makeRow(const Eigen::MatrixXd& P, const Eigen::VectorXd& shat, bool with_d = true) {
    LocalCarry lc;
    lc.value_abs   = 2.4;
    lc.var         = 1e-4;
    lc.last_seen_s = kStash;
    const std::vector<std::pair<int, double>> terms = with_d
        ? std::vector<std::pair<int, double>>{{0, -0.8}, {1, 0.45}, {3, 0.3}, {6, 0.6}, {7, -0.35}}
        : std::vector<std::pair<int, double>>{{0, -0.8}, {1, 0.45}, {3, 0.3}};
    for (const auto& [p, c] : terms) {
        const double s_prev = p < kNs ? shat(p) : 0.05 * p;
        lc.coupling.push_back(gnss_test::coupledShared(SharedParamKind::PhaseBias, satOf(p), "L1C", 0, 0, 'C', 0,
                                                       c, s_prev, P(p, p)));
    }
    return lc;
}

/// The scene shared by the cases: the estimator registers the six present phase biases (the scalar
/// route resolves a term to its column through it; G07 and G08 are not registered: departed).
struct Scene {
    NetworkEstimator est;
    GlobalVtecShConfig shc{};
    net::SatSignalTable hist;
    StationAssembly R;
    Eigen::MatrixXd P;
    Eigen::VectorXd shat, q;
    CouplingExactEpoch ep;
    HarvestBorder border;

    explicit Scene(unsigned seed, double q_scale = 1.0, bool d_pair_nonneg = false) {
        std::mt19937 rng(seed);
        for (int j = 0; j < kNs; ++j) est.registerPhaseBias(satOf(j), "L1C");
        est.beginEpoch();
        P = stashCovariance(rng);
        if (d_pair_nonneg && P(6, 7) < 0.0) {   // the sign of key 7 flipped: still positive definite
            P.row(7) *= -1.0;
            P.col(7) *= -1.0;
        }
        std::uniform_real_distribution<double> ud(-0.2, 0.2);
        shat.resize(kNs);
        q.resize(kNs);
        for (int j = 0; j < kNs; ++j) {
            shat(j) = ud(rng);
            q(j) = q_scale * 1e-6 * (1 + j % 3);
        }
        ep = makeEpoch(P, shat, q);
        border = makeBorder(P);
    }

    /// A builder as PASS B arms it with the exact update on (the time update on, gauge and reinit off).
    CouplingRowBuilder builder(StationAssembly& slot) {
        CouplingRowBuilder cb{est, shc, /*q_clock=*/1e-6, /*q_cb=*/1e-6, /*q_pb=*/1e-6,
                              /*tu=*/true, /*gauge=*/false, /*reinit=*/false, hist, slot};
        cb.cxu = &ep;
        return cb;
    }
};

/// A kernel of three stations observing the six shared columns (full rank).
NetworkNormalEquations baseKernel(std::mt19937& rng) {
    std::uniform_real_distribution<double> U(-1.0, 1.0), W(10.0, 100.0);
    NetworkNormalEquations neq(kNs);
    for (int s = 0; s < 3; ++s) {
        const int m = 30, nr = 3;
        Eigen::MatrixXd A_s = Eigen::MatrixXd::Zero(m, kNs), A_r = Eigen::MatrixXd::Zero(m, nr);
        Eigen::VectorXd w(m), y(m);
        for (int k = 0; k < m; ++k) {
            for (int j = 0; j < kNs; ++j) A_s(k, j) = U(rng);
            for (int r = 0; r < nr; ++r) A_r(k, r) = U(rng);
            w(k) = W(rng);
            y(k) = 0.1 * U(rng);
        }
        A_r.topRows(nr).diagonal().array() += 3.0;
        neq.addStationObservations(A_s, A_r, w, y);
    }
    return neq;
}

bool bitEqual(double a, double b) { return std::memcmp(&a, &b, sizeof(double)) == 0; }

// --- loader fixture ----------------------------------------------------------

std::string networkConfig(const std::string& extra) {
    return std::string("{\n")
        + "  \"processing\": {\n"
          "    \"mode\": \"ppp-rtk-network\",\n"
          "    \"active_systems\": [ \"GPS\", \"Galileo\" ],\n"
          "    \"signal_priorities\": { \"GPS\": \"WC\", \"Galileo\": \"CB\" }\n"
          "  },\n"
          "  \"network\": {\n"
          "    \"clock_datum_station\": \"AAAA\",\n"
        + extra +
          "    \"stations\": [\n"
          "      { \"name\": \"AAAA\", \"position_ecef\": [ -2493304.99, -4655214.79, 3565497.67 ] },\n"
          "      { \"name\": \"BBBB\", \"position_ecef\": [ -2281621.75, -1453585.08, 5756964.89 ] }\n"
          "    ]\n"
          "  }\n"
          "}\n";
}

const char* kExactPosture =
    "    \"carry_conditional_coupling\": true,\n"
    "    \"carry_coupling_time_update\": true,\n"
    "    \"scoped_handover_response\": true,\n"
    "    \"handover_stransform\": true,\n"
    "    \"handover_stransform_dense\": true,\n"
    "    \"shared_carry_full_cov\": true,\n"
    "    \"carry_coupling_exact_update\": true,\n";

bool loadInto(const std::string& tag, const std::string& body, GnssConfig& cfg) {
    LogManager log;
    const fs::path p = gnss_test::tempDir() / ("sra_cfg_" + tag + ".json");
    {
        std::ofstream f(p);
        f << body;
    }
    const bool ok = cfg.loadFromJson(p, log);
    std::error_code ec;
    fs::remove(p, ec);
    return ok;
}

}  // namespace

// U1: the absent update of a row is the harvest of its station present with no observation.
TEST(CouplingAbsentUpdate, U1AbsentRowEqualsThePresentStationWithNoObservation) {
    Scene sc(20261218u);
    LocalCarry lc = makeRow(sc.P, sc.shat);
    const double var_eff = lc.var + kQ * kGap;
    // The row PASS B builds for the station present (the same builder inputs).
    StationAssembly slot_p;
    CouplingRowBuilder cbp = sc.builder(slot_p);
    PendCplRow row;
    double sigma2 = 0.0;
    ASSERT_TRUE(cbp.scalarRowIngredients(0, /*x_lin_val=*/lc.value_abs, lc, var_eff, kGap, row, sigma2));
    ASSERT_EQ(slot_p.cxu.rows_exact, 1);
    // Present: the base stations plus the returning station whose only row is that prior row.
    std::mt19937 rng(7u);
    NetworkNormalEquations present = baseKernel(rng);
    Eigen::MatrixXd A_s = Eigen::MatrixXd::Zero(1, kNs), A_r = Eigen::MatrixXd::Ones(1, 1);
    for (const auto& [c, m] : row.shared) A_s(0, c) += m;
    Eigen::VectorXd w(1), y(1);
    w(0) = 1.0 / sigma2;
    y(0) = row.y;
    const std::size_t sta = present.addStationObservations(A_s, A_r, w, y);
    const Eigen::VectorXd x1 = present.solveShared();
    const auto reg = present.stationRegression(sta, 0, /*carry_aware=*/false);
    const Eigen::VectorXd xr = present.reconstructStation(sta, x1);
    // Absent: the base stations only, then the absent update.
    std::mt19937 rng0(7u);
    NetworkNormalEquations absent = baseKernel(rng0);
    const Eigen::VectorXd x0 = absent.solveShared();
    ASSERT_LT((x0 - x1).norm(), 1e-10 * (1.0 + x1.norm())) << "a station with only its prior row adds no information";
    StationAssembly slot_a;
    CouplingRowBuilder cba = sc.builder(slot_a);
    ASSERT_EQ(couplingAbsentRow(cba, lc, var_eff, kGap, sc.border, x0, kNow), CouplingAbsentRoute::Exact);
    EXPECT_NEAR(lc.value_abs, 2.4 + xr(0), 1e-12 * (1.0 + std::abs(lc.value_abs)));
    EXPECT_NEAR(lc.var, reg.cond_var, 1e-12 * reg.cond_var);
    EXPECT_DOUBLE_EQ(lc.last_seen_s, kNow);
    const std::vector<CoupledShared> harvest = networkHarvestCouplingRow(reg.row, sc.border, x1);
    ASSERT_EQ(lc.coupling.size(), harvest.size());
    for (std::size_t k = 0; k < harvest.size(); ++k) {
        EXPECT_TRUE(lc.coupling[k].id == harvest[k].id) << "term " << k;
        EXPECT_NEAR(lc.coupling[k].coeff, harvest[k].coeff, 1e-12 * (1.0 + std::abs(harvest[k].coeff)));
        EXPECT_NEAR(lc.coupling[k].s_prev, harvest[k].s_prev, 1e-10 * (1.0 + std::abs(harvest[k].s_prev)));
        EXPECT_DOUBLE_EQ(lc.coupling[k].p_prev, harvest[k].p_prev);
    }
}

// U2: without the key the row reaches the return harvested before the stash in force: it takes the
// scalar route (counted stale), whose variance is the term-by-term sum; the update leaves such a row.
TEST(CouplingAbsentUpdate, U2KeyOffRowTakesTheScalarRouteAndTheUpdateLeavesAStaleRow) {
    Scene sc(31u);
    LocalCarry lc = makeRow(sc.P, sc.shat);
    lc.last_seen_s = kStash - 30.0;   // harvested one epoch before the stash in force
    const double gap = kNow - lc.last_seen_s;
    const double var_eff = lc.var + kQ * gap;
    StationAssembly slot;
    CouplingRowBuilder cb = sc.builder(slot);
    PendCplRow row;
    double sigma2 = 0.0;
    ASSERT_TRUE(cb.scalarRowIngredients(0, lc.value_abs, lc, var_eff, gap, row, sigma2));
    EXPECT_EQ(slot.cxu.rows_stale, 1);
    EXPECT_EQ(slot.cxu.rows_exact, 0);
    // The scalar sum: each departed term on its own, each present term's kappa share of q gap.
    double expect = var_eff;
    for (const CoupledShared& cs : lc.coupling) {
        const int p = static_cast<int>(&cs - lc.coupling.data());
        const bool departed = (p >= 3);   // G07 and G08 are not registered this epoch
        if (departed) {
            expect += cs.coeff * cs.coeff * cs.p_prev;
        } else {
            const double qj = 1e-6 * gap;
            const double kap = cs.p_prev / (cs.p_prev + qj);
            expect += cs.coeff * cs.coeff * kap * qj;
        }
    }
    EXPECT_NEAR(sigma2, expect, 1e-12 * expect);
    const LocalCarry before = lc;
    StationAssembly slot2;
    CouplingRowBuilder cb2 = sc.builder(slot2);
    EXPECT_EQ(couplingAbsentRow(cb2, lc, var_eff, gap, sc.border, Eigen::VectorXd::Zero(kNs), kNow),
              CouplingAbsentRoute::LeftStale);
    EXPECT_TRUE(bitEqual(lc.var, before.var) && bitEqual(lc.value_abs, before.value_abs));
    EXPECT_DOUBLE_EQ(lc.last_seen_s, before.last_seen_s);
    EXPECT_EQ(lc.coupling.size(), before.coupling.size());
}

// U3: a column re-realized at the absent epoch (key 7) and a departed one (key 6): the update writes
// the conditional variance on the stash (the row's M'BM, B = P - P_KS F P_SK), which here (no border
// noise, the two decoupled terms of opposite coefficients and a non-negative covariance) is at most the
// scalar route's sum, each decoupled term on its own.
TEST(CouplingAbsentUpdate, U3ReRealizedColumnGivesTheConditionalVarianceAtMostTheScalarSum) {
    Scene sc(47u, /*q_scale=*/0.0, /*d_pair_nonneg=*/true);
    LocalCarry lc = makeRow(sc.P, sc.shat);
    const double var_eff = lc.var + kQ * kGap;
    std::vector<std::pair<int, double>> pterms;
    Eigen::VectorXd m = Eigen::VectorXd::Zero(kNp);
    for (const CoupledShared& cs : lc.coupling) {
        const int p = sc.ep.p_of_key.at(*carryKeyOf(cs.kind, cs.id));
        pterms.emplace_back(p, cs.coeff);
        m(p) = cs.coeff;
    }
    const CouplingExactRow xr = couplingExactRow(sc.ep, pterms);
    ASSERT_TRUE(xr.ok);
    EXPECT_EQ(xr.n_d_route[static_cast<int>(CouplingExactDRoute::Reinit)], 1);
    EXPECT_EQ(xr.n_d_route[static_cast<int>(CouplingExactDRoute::Departed)], 1);
    // The conditional covariance on the stash, by brute force.
    const Eigen::MatrixXd PKS = sc.P.leftCols(kNs);
    const Eigen::MatrixXd PSS = sc.P.topLeftCorner(kNs, kNs);
    const Eigen::MatrixXd B = sc.P - PKS * PSS.inverse() * PKS.transpose();
    const double brute = m.dot(B * m);
    EXPECT_NEAR(xr.var_raw, brute, 1e-10 * std::abs(brute) + 1e-18);
    // The scalar sum of the same row at the return without the key (no border noise: the present
    // terms add nothing, each decoupled term its own c^2 p).
    double scalar = var_eff;
    for (const CoupledShared& cs : lc.coupling)
        if (sc.ep.s_of_p[static_cast<std::size_t>(sc.ep.p_of_key.at(*carryKeyOf(cs.kind, cs.id)))] < 0)
            scalar += cs.coeff * cs.coeff * cs.p_prev;
    StationAssembly slot;
    CouplingRowBuilder cb = sc.builder(slot);
    ASSERT_EQ(couplingAbsentRow(cb, lc, var_eff, kGap, sc.border, sc.shat, kNow), CouplingAbsentRoute::Exact);
    EXPECT_NEAR(lc.var, var_eff + xr.var_add, 1e-12 * lc.var);
    EXPECT_LE(lc.var, scalar * (1.0 + 1e-12));
}

// U4: the factor not formed: the marginal variance on the stash (the dense terms with their
// correlations) plus q gap, coupling cleared, value kept; not the term-by-term sum.
TEST(CouplingAbsentUpdate, U4FallbackIsTheMarginalPlusQGapNotTheTermSum) {
    Scene sc(59u);
    sc.ep.ok = false;
    LocalCarry lc = makeRow(sc.P, sc.shat);
    const double var_eff = lc.var + kQ * kGap;
    Eigen::VectorXd m = Eigen::VectorXd::Zero(kNp);
    double termsum = var_eff;
    for (const CoupledShared& cs : lc.coupling) {
        m(sc.ep.p_of_key.at(*carryKeyOf(cs.kind, cs.id))) = cs.coeff;
        termsum += cs.coeff * cs.coeff * cs.p_prev;
    }
    const double marginal = var_eff + m.dot(sc.P * m);
    StationAssembly slot;
    CouplingRowBuilder cb = sc.builder(slot);
    ASSERT_EQ(couplingAbsentRow(cb, lc, var_eff, kGap, sc.border, sc.shat, kNow),
              CouplingAbsentRoute::FallbackUnfactored);
    EXPECT_NEAR(lc.var, marginal, 1e-12 * marginal);
    EXPECT_GT(std::abs(lc.var - termsum), 1e-6 * termsum) << "the correlations move the marginal off the term sum";
    EXPECT_TRUE(lc.coupling.empty());
    EXPECT_DOUBLE_EQ(lc.value_abs, 2.4);
    EXPECT_DOUBLE_EQ(lc.last_seen_s, kNow);
    // With no stash covariance the row is left as it is (never the term-by-term sum).
    Scene sc2(59u);
    sc2.ep.ok = false;
    sc2.ep.P.resize(0, 0);
    LocalCarry lc2 = makeRow(sc2.P, sc2.shat);
    StationAssembly slot2;
    CouplingRowBuilder cb2 = sc2.builder(slot2);
    EXPECT_EQ(couplingAbsentRow(cb2, lc2, var_eff, kGap, sc2.border, sc2.shat, kNow),
              CouplingAbsentRoute::LeftNoStash);
    EXPECT_DOUBLE_EQ(lc2.last_seen_s, kStash);
}

// U5: the horizon.  Without the key a return at t_r folds the row iff t_r - present <= H; with it the
// row is written at the last absent epoch t iff t + dt - present <= H, and otherwise handed back with
// its present time, so the return's own gap test gives the same answer for every absence length.
TEST(CouplingAbsentUpdate, U5TheReturnRefusesTheRowAtTheSameEpochsWithAndWithoutTheKey) {
    const double dt = 30.0, present = 0.0;
    for (const double H : {900.0, 7200.0, 75.0}) {
        for (int k = 1; k <= 300; ++k) {
            const double t_last = present + k * dt;        // the last absent epoch
            const double t_ret = t_last + dt;              // the return
            const bool off_folds = (t_ret - present) <= H;
            const bool written = !couplingAbsentPastHorizon(t_last, dt, present, H);
            const double last_seen = written ? t_last : present;
            const bool on_folds = (t_ret - last_seen) <= H;
            EXPECT_EQ(on_folds, off_folds) << "H " << H << ", " << k << " absent epochs";
        }
    }
}

// U6: thirteen absent epochs add the random walk thirteen times (no border noise, no decoupled term:
// the row's coefficients and value stay as they were).
TEST(CouplingAbsentUpdate, U6ThirteenAbsentEpochsAddQThirteenTimes) {
    Scene sc(71u, /*q_scale=*/0.0);
    LocalCarry lc = makeRow(sc.P, sc.shat, /*with_d=*/false);
    const double var0 = lc.var;
    const std::vector<CoupledShared> c0 = lc.coupling;
    double t = kStash;
    for (int k = 1; k <= 13; ++k) {
        sc.ep.stash_s = t;                       // each absent epoch's stash is the previous update
        const double now = t + 30.0;
        StationAssembly slot;
        CouplingRowBuilder cb = sc.builder(slot);
        ASSERT_EQ(couplingAbsentRow(cb, lc, lc.var + kQ * 30.0, 30.0, sc.border, sc.shat, now),
                  CouplingAbsentRoute::Exact) << "epoch " << k;
        t = now;
    }
    EXPECT_NEAR(lc.var, var0 + 13 * kQ * 30.0, 1e-15);
    EXPECT_NEAR(lc.value_abs, 2.4, 1e-12);
    ASSERT_EQ(lc.coupling.size(), c0.size());
    for (std::size_t k = 0; k < c0.size(); ++k) EXPECT_NEAR(lc.coupling[k].coeff, c0[k].coeff, 1e-12);
}

// U7: the return's tally and its event detail.
TEST(CouplingAbsentUpdate, U7ExactPlusScalarPlusFallbackIsTheRows) {
    net::StationAbsentCarry rec;
    rec.epochs = 13;
    rec.updates = 26;
    rec.fallback_rows = 1;
    for (const auto& [ex, st, un] : std::vector<std::tuple<long long, long long, long long>>{
             {2, 0, 0}, {0, 2, 0}, {1, 1, 1}, {0, 0, 3}, {5, 2, 0}}) {
        for (const net::StationAbsentCarry* a : {static_cast<const net::StationAbsentCarry*>(nullptr),
                                                 static_cast<const net::StationAbsentCarry*>(&rec)}) {
            const StationReturnRows r = stationReturnRows(ex, st, un, a, 13);
            EXPECT_EQ(r.exact + r.scalar + r.fallback, r.rows);
            EXPECT_EQ(r.rows, ex + st + un);
            EXPECT_EQ(r.scalar, st + un);
            EXPECT_EQ(r.absent_updates, a ? 26 : 0);
            if (!a) EXPECT_EQ(r.fallback, 0);
        }
    }
    const StationReturnRows r = stationReturnRows(2, 0, 0, &rec, 13);
    EXPECT_EQ(stationReturnRowsDetail(r), "epochs_absent=13;rows=2;exact=1;scalar=0;fallback=1;absent_updates=26");
}

// U8: the update is a pure function of its inputs: two builders give the same bits.
TEST(CouplingAbsentUpdate, U8TwoBuildersGiveTheSameBits) {
    Scene sc(83u);
    LocalCarry a = makeRow(sc.P, sc.shat), b = makeRow(sc.P, sc.shat);
    StationAssembly sa, sb;
    CouplingRowBuilder ca = sc.builder(sa), cb = sc.builder(sb);
    ASSERT_EQ(couplingAbsentRow(ca, a, a.var + kQ * kGap, kGap, sc.border, sc.shat, kNow), CouplingAbsentRoute::Exact);
    ASSERT_EQ(couplingAbsentRow(cb, b, b.var + kQ * kGap, kGap, sc.border, sc.shat, kNow), CouplingAbsentRoute::Exact);
    EXPECT_TRUE(bitEqual(a.value_abs, b.value_abs));
    EXPECT_TRUE(bitEqual(a.var, b.var));
    ASSERT_EQ(a.coupling.size(), b.coupling.size());
    for (std::size_t k = 0; k < a.coupling.size(); ++k) EXPECT_TRUE(bitEqual(a.coupling[k].coeff, b.coupling[k].coeff));
}

// The keys: both default off; the update requires the exact update; the trace loads alone.
TEST(CouplingAbsentUpdate, KeysDefaultOffAndTheUpdateRequiresTheExactUpdate) {
    GnssConfig dflt;
    ASSERT_TRUE(loadInto("default", networkConfig(kExactPosture), dflt));
    EXPECT_FALSE(dflt.getNetworkConfig().coupling_absent_update);
    EXPECT_FALSE(dflt.getNetworkConfig().trace_station_return);
    GnssConfig on;
    ASSERT_TRUE(loadInto("on", networkConfig(std::string(kExactPosture)
                                             + "    \"coupling_absent_update\": true,\n"
                                               "    \"trace_station_return\": true,\n"), on));
    EXPECT_TRUE(on.getNetworkConfig().coupling_absent_update);
    EXPECT_TRUE(on.getNetworkConfig().trace_station_return);
    GnssConfig refused;
    EXPECT_FALSE(loadInto("noexact", networkConfig("    \"coupling_absent_update\": true,\n"), refused));
    GnssConfig trace;
    ASSERT_TRUE(loadInto("trace", networkConfig("    \"trace_station_return\": true,\n"), trace));
    EXPECT_TRUE(trace.getNetworkConfig().trace_station_return);
}
