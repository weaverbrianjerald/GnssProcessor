/**
 * @file test_network_covariance_identity.cpp
 * @brief The covariance identity check (network/diag/CovarianceIdentity.hpp): what enters an epoch must
 *        carry the joint covariance the last epoch left, plus the stated noise.
 *
 * Every case has a reference of its own, solved in one piece.  The arithmetic is compared with the
 * joint system of the step, the old border written out as unknowns (@ref jointStep).  The seam is
 * compared with a batch over the raw observations of both epochs (@ref CiSeam::batch), which reads nothing
 * the check remembers.  Covered:
 *   - an honest fold reads 1: no border noise; one station whose rows keep their whole covariance;
 *   - a row whose covariance was halved reads the ratio the closed form gives, and is the row named;
 *   - n stations that share one loose clock read 1 / n;
 *   - the engine's per-row form on a random network with loose, correlated and departed clocks: both
 *     variances and the border equal the joint system, and the shares of the rows sum to one minus the ratio;
 *   - the seam over two epochs with a phase colour, a wet delay's own noise and rows in another order
 *     than the columns: every station's honest sigma equals the batch, off reads nothing;
 *   - a row an event cut loose from the border, at any variance, against the batch: one that lost its
 *     coefficients without the variance for it reads below 1;
 *   - a returning station; an epoch without memory, rebuilt inside the solve, or with another border prior
 *     (a change of the clock pivot, a diagonal fallback) is counted and not compared;
 *   - the loader: off by default, refused without the exact update, without the station block and with the
 *     clock clone.
 */

#include <gtest/gtest.h>

#include "common/GnssIdentity.hpp"
#include "common/ParamRef.hpp"
#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "network/carry/CouplingExact.hpp"
#include "network/diag/CovarianceIdentity.hpp"
#include "network/diag/CovarianceIdentityCounters.hpp"
#include "network/diag/RunTraces.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/solve/Estimator.hpp"
#include "network/state/RunContext.hpp"
#include "network/state/StationParams.hpp"
#include "../support/NetworkTestRun.hpp"
#include "../support/TestTempDir.hpp"

#include <Eigen/Dense>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <functional>
#include <limits>
#include <memory>
#include <random>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace fs = std::filesystem;

namespace GnssProcessor {
namespace {

using Eigen::Index;
using Eigen::MatrixXd;
using Eigen::VectorXd;

MatrixXd ciRandomSpd(Index n, std::mt19937& rng, double scale) {
    std::normal_distribution<double> g(0.0, 1.0);
    MatrixXd a(n, n);
    for (Index c = 0; c < n; ++c)
        for (Index r = 0; r < n; ++r) a(r, c) = g(rng);
    return scale * (a * a.transpose() / static_cast<double>(n) + 0.05 * MatrixXd::Identity(n, n));
}

/// The inverse of a positive definite matrix, in correlation scaling.
MatrixXd ciInverse(const MatrixXd& a) {
    const VectorXd s = a.diagonal().cwiseSqrt().cwiseInverse();
    const MatrixXd c = s.asDiagonal() * a * s.asDiagonal();
    return s.asDiagonal() * c.ldlt().solve(MatrixXd::Identity(a.rows(), a.cols())) * s.asDiagonal();
}

/// One station of the synthetic step: what the last epoch left of its carried states given the old
/// border, and its data of the new epoch.  Its local columns are the carried states, then one free
/// column (a receiver clock).
struct CiStation {
    MatrixXd c;        ///< Covariance of the carried states given the old border (n x n).
    MatrixXd m;        ///< Their coefficients on the old border (n_old x n): l + m' s_old = const + e.
    MatrixXd a_l;      ///< Data partials on the local columns (rows x (n + 1)).
    MatrixXd a_s;      ///< Data partials on the new border (rows x n_new).
    VectorXd w;        ///< Data weights.
};

/// One step of a synthetic network.  The old border has n_old columns; new column j is old column
/// keep[j] after its noise; an old column in no entry of keep has departed.
struct CiStep {
    MatrixXd p;
    std::vector<int> keep;
    MatrixXd q;        ///< The noise of the kept columns (n_new x n_new).
    std::vector<CiStation> sta;
};

CouplingExactEpoch ciEpoch(const CiStep& s) {
    CouplingExactEpoch xe;
    const int n_old = static_cast<int>(s.p.rows());
    const int n_new = static_cast<int>(s.keep.size());
    xe.P = s.p;
    xe.s_of_p.assign(static_cast<std::size_t>(n_old), -1);
    xe.route_p.assign(static_cast<std::size_t>(n_old), static_cast<int>(CouplingExactDRoute::Departed));
    xe.clk_p.assign(static_cast<std::size_t>(n_old), 1);
    xe.cc_p.assign(static_cast<std::size_t>(n_old), 'G');
    xe.q_s = s.q.diagonal();
    xe.shat_s = VectorXd::Zero(n_new);
    for (int j = 0; j < n_new; ++j) {
        const int p = s.keep[static_cast<std::size_t>(j)];
        xe.s_of_p[static_cast<std::size_t>(p)] = j;
        xe.route_p[static_cast<std::size_t>(p)] = static_cast<int>(CouplingExactDRoute::Present);
        xe.p_of_s.push_back(p);
        xe.col_of_s.push_back(j);
        for (int i = 0; i < n_new; ++i)
            if (i != j && s.q(i, j) != 0.0) xe.q_off.emplace_back(i, j, s.q(i, j));
    }
    EXPECT_TRUE(couplingExactFactor(xe));
    return xe;
}

/// Add the link between an old and a new vector of unknowns, new = f old + w, w of covariance q (a zero
/// diagonal of q is floored: the smallest variance that rounds below the tolerances used here).
void ciLink(MatrixXd& info, Index at_new, Index at_old, const MatrixXd& q, double f = 1.0) {
    MatrixXd qq = q;
    for (Index k = 0; k < q.rows(); ++k) qq(k, k) = std::max(qq(k, k), 1e-10);
    const MatrixXd w = ciInverse(qq);
    const Index n = q.rows();
    info.block(at_new, at_new, n, n) += w;
    info.block(at_old, at_old, n, n) += f * f * w;
    info.block(at_new, at_old, n, n) -= f * w;
    info.block(at_old, at_new, n, n) -= f * w;
}

/// The step's joint system with the old border as unknowns: the carried rows on the old border, the
/// noise between the old and the new one, the data on the new one.
struct CiJoint {
    std::vector<double> target;   ///< The variance of local column 0 of every station.
    VectorXd border;              ///< The variance of every new border column.
};
CiJoint jointStep(const CiStep& s) {
    const Index n_old = s.p.rows(), n_new = static_cast<Index>(s.keep.size());
    // The unknowns: the new border, the old border in the order (kept, departed), the stations.
    std::vector<int> order = s.keep;
    for (int p = 0; p < static_cast<int>(n_old); ++p)
        if (std::find(s.keep.begin(), s.keep.end(), p) == s.keep.end()) order.push_back(p);
    Index n = n_new + n_old;
    std::vector<Index> at;
    for (const CiStation& r : s.sta) { at.push_back(n); n += r.a_l.cols(); }
    MatrixXd info = MatrixXd::Zero(n, n);
    const MatrixXd pi = ciInverse(s.p);
    for (Index a = 0; a < n_old; ++a)
        for (Index b = 0; b < n_old; ++b)
            info(n_new + a, n_new + b) += pi(order[static_cast<std::size_t>(a)], order[static_cast<std::size_t>(b)]);
    ciLink(info, 0, n_new, s.q);
    for (std::size_t i = 0; i < s.sta.size(); ++i) {
        const CiStation& r = s.sta[i];
        MatrixXd h = MatrixXd::Zero(r.c.rows(), n);
        for (Index a = 0; a < r.c.rows(); ++a) {
            h(a, at[i] + a) = 1.0;
            for (Index b = 0; b < n_old; ++b) h(a, n_new + b) = r.m(order[static_cast<std::size_t>(b)], a);
        }
        info += h.transpose() * ciInverse(r.c) * h;
        MatrixXd d = MatrixXd::Zero(r.a_l.rows(), n);
        d.leftCols(n_new) = r.a_s;
        d.middleCols(at[i], r.a_l.cols()) = r.a_l;
        info += d.transpose() * r.w.asDiagonal() * d;
    }
    const MatrixXd cov = ciInverse(info);
    CiJoint out;
    for (const Index a : at) out.target.push_back(cov(a, a));
    out.border = cov.diagonal().head(n_new);
    return out;
}

using CiFold = std::function<void(std::size_t, MatrixXd&, const CovarianceMovedRows&, const CouplingExactEpoch&)>;

/// The engine's normals of the step and the check's outcome.  @p fold edits the covariance the rows of a
/// station enter with; without it that is the station's own conditional covariance plus each row's own border
/// step, the engine's per-row form.
CovarianceStepResult ciCompare(const CiStep& s, const CiFold& fold = {}, double name_below = 0.0,
                               std::size_t max_named = 0) {
    const CouplingExactEpoch xe = ciEpoch(s);
    const CovarianceCommonStep common = covarianceCommonStep(xe, 1e-13, 1e-4);
    EXPECT_TRUE(common.ok);
    MatrixXd reduced = xe.F;   // the border's prior (P + Q)^-1
    std::vector<CovarianceStepStation> in;
    for (std::size_t i = 0; i < s.sta.size(); ++i) {
        const CiStation& r = s.sta[i];
        const Index n = r.c.rows();
        const CovarianceMovedRows mv = covarianceMoveRows(xe, common, r.m);
        CovarianceStepStation t;
        for (Index a = 0; a < n; ++a) t.cols.push_back(a);
        t.sigma_in = r.c;
        t.sigma_in.diagonal() += mv.var_add;
        if (fold) fold(i, t.sigma_in, mv, xe);
        t.m_in = mv.m_new;
        t.m_honest = mv.m_new;
        t.load = mv.load;
        t.sigma_honest = r.c;
        for (Index a = 0; a < n; ++a)
            t.sigma_honest(a, a) += std::max(0.0, mv.var_add(a) - mv.load.row(a).squaredNorm());
        t.target = 0;
        const MatrixXd w_in = ciInverse(t.sigma_in);
        t.n_rr = r.a_l.transpose() * r.w.asDiagonal() * r.a_l;
        t.n_rr.topLeftCorner(n, n) += w_in;
        t.n_sr = r.a_s.transpose() * r.w.asDiagonal() * r.a_l;
        t.n_sr.leftCols(n) += t.m_in * w_in;
        reduced += r.a_s.transpose() * r.w.asDiagonal() * r.a_s + t.m_in * w_in * t.m_in.transpose()
                   - t.n_sr * ciInverse(t.n_rr) * t.n_sr.transpose();
        in.push_back(std::move(t));
    }
    return covarianceStepCompare(reduced, {}, common.g.cols(), in, name_below, max_named);
}

/// A random network: @p n_sta stations of @p n carried states, @p n_old border columns, precise data on
/// every station.
CiStep ciRandom(unsigned seed, int n_sta, int n, int n_old, std::vector<int> keep, MatrixXd q) {
    std::mt19937 rng(seed);
    std::normal_distribution<double> g(0.0, 1.0);
    CiStep s;
    s.p = ciRandomSpd(n_old, rng, 0.3);
    s.keep = std::move(keep);
    s.q = std::move(q);
    for (int i = 0; i < n_sta; ++i) {
        CiStation r;
        r.c = ciRandomSpd(n, rng, 0.01);
        r.m = MatrixXd(n_old, n);
        for (Index c = 0; c < n; ++c)
            for (Index k = 0; k < n_old; ++k) r.m(k, c) = 0.7 * g(rng);
        const Index rows = static_cast<Index>(s.keep.size());
        r.a_l = MatrixXd(rows, n + 1);
        r.a_s = -MatrixXd::Identity(rows, rows);
        for (Index k = 0; k < rows; ++k) {
            for (Index c = 0; c < n; ++c) r.a_l(k, c) = 0.5 + 0.5 * g(rng);
            r.a_l(k, n) = 1.0;
        }
        r.w = VectorXd::Constant(rows, 1e4);
        s.sta.push_back(std::move(r));
    }
    return s;
}

MatrixXd ciDiag(std::initializer_list<double> v) {
    MatrixXd q = MatrixXd::Zero(static_cast<Index>(v.size()), static_cast<Index>(v.size()));
    Index k = 0;
    for (const double x : v) { q(k, k) = x; ++k; }
    return q;
}

constexpr double kNameAll = std::numeric_limits<double>::infinity();

}  // namespace

// ---- 1. An honest fold reads 1 ----

TEST(NetworkCovarianceIdentityTest, WithoutBorderNoiseTheFoldReadsOne) {
    const CiStep s = ciRandom(11, 5, 3, 4, {0, 1, 2, 3}, MatrixXd::Zero(4, 4));
    const CovarianceStepResult r = ciCompare(s);
    ASSERT_TRUE(r.ok);
    const CiJoint ref = jointStep(s);
    for (std::size_t i = 0; i < s.sta.size(); ++i) {
        EXPECT_NEAR(r.var_engine[i] / r.var_honest[i], 1.0, 1e-9);
        EXPECT_NEAR(r.var_honest[i] / ref.target[i], 1.0, 1e-6);
    }
}

TEST(NetworkCovarianceIdentityTest, OneStationThatKeepsItsWholeCovarianceReadsOneWithLooseClocks) {
    const CiStep s = ciRandom(12, 1, 3, 4, {0, 1, 2, 3}, ciDiag({0.03, 0.03, 0.03, 0.03}));
    const CiFold whole = [&](std::size_t i, MatrixXd& sigma, const CovarianceMovedRows& mv, const CouplingExactEpoch& xe) {
        const MatrixXd b = xe.P - xe.P * xe.F * xe.P;   // every column carried, in order
        const MatrixXd step = s.sta[i].m.transpose() * b * s.sta[i].m;
        EXPECT_LT((step.diagonal() - mv.var_add).cwiseAbs().maxCoeff(), 1e-12);
        sigma = s.sta[i].c + step;
    };
    const CovarianceStepResult r = ciCompare(s, whole);
    ASSERT_TRUE(r.ok);
    EXPECT_NEAR(r.var_engine[0] / r.var_honest[0], 1.0, 1e-8);
    EXPECT_NEAR(r.var_honest[0] / jointStep(s).target[0], 1.0, 1e-8);
}

// ---- 2. A row stated twice as well as it was left ----

TEST(NetworkCovarianceIdentityTest, ARowAtHalfItsVarianceReadsTheClosedForm) {
    // One station, one carried state, one border column without noise, no data on the state: a relation
    // folded twice into the row enters with C / 2 + m P m where C + m P m was left.
    CiStep s;
    s.p = MatrixXd::Constant(1, 1, 0.09);
    s.keep = {0};
    s.q = MatrixXd::Zero(1, 1);
    CiStation st;
    st.c = MatrixXd::Constant(1, 1, 0.04);
    st.m = MatrixXd::Constant(1, 1, 0.8);
    st.a_l = MatrixXd(1, 2);
    st.a_l << 0.0, 1.0;                    // the data row fixes the free column alone
    st.a_s = MatrixXd::Zero(1, 1);
    st.w = VectorXd::Ones(1);
    s.sta.push_back(st);
    const CiFold twice = [](std::size_t, MatrixXd& sigma, const CovarianceMovedRows&, const CouplingExactEpoch&) { sigma *= 0.5; };
    const CovarianceStepResult r = ciCompare(s, twice);
    ASSERT_TRUE(r.ok);
    const double border = 0.8 * 0.8 * 0.09;
    EXPECT_NEAR(r.var_honest[0], 0.04 + border, 1e-12);
    EXPECT_NEAR(r.var_engine[0] / r.var_honest[0], (0.02 + border) / (0.04 + border), 1e-10);
}

TEST(NetworkCovarianceIdentityTest, TheRowStatedTooWellIsTheRowNamedAtEveryStation) {
    const CiStep s = ciRandom(15, 4, 3, 3, {0, 1, 2}, MatrixXd::Zero(3, 3));
    const CiFold one = [](std::size_t i, MatrixXd& sigma, const CovarianceMovedRows&, const CouplingExactEpoch&) {
        if (i == 2) { sigma.row(1) *= 0.5; sigma.col(1) *= 0.5; }   // the row's sigma halved
    };
    const CovarianceStepResult r = ciCompare(s, one, kNameAll, 4);
    ASSERT_TRUE(r.ok);
    ASSERT_EQ(r.named.size(), 4u);
    for (const auto& [i, shares] : r.named) {
        ASSERT_FALSE(shares.empty());
        double elsewhere = 0.0;
        for (const CovarianceStepShare& x : shares)
            if (x.station != 2) elsewhere = std::max(elsewhere, std::abs(x.share));
        EXPECT_LT(elsewhere, 1e-9) << "seen from station " << i;
        const std::size_t e = static_cast<std::size_t>(i);
        if (1.0 - r.var_engine[e] / r.var_honest[e] > 1e-6) {
            EXPECT_EQ(shares.front().station, 2);
        }
    }
    EXPECT_LT(r.var_engine[2] / r.var_honest[2], 0.99);
}

// ---- 3. The fault the check was built for ----

TEST(NetworkCovarianceIdentityTest, StationsThatShareOneLooseClockReadOneOverTheirNumber) {
    // Every station holds a state known only against one old clock (variance 1), the clock steps by a
    // noise far above that, and precise data tie each state to the new clock.  The states then share one
    // error; the engine gives every station its own copy and averages it down.
    for (const int n : {2, 8, 30}) {
        CiStep s;
        s.p = MatrixXd::Constant(1, 1, 1.0);
        s.keep = {0};
        s.q = MatrixXd::Constant(1, 1, 1e4);
        for (int i = 0; i < n; ++i) {
            CiStation st;
            st.c = MatrixXd::Constant(1, 1, 1e-6);
            st.m = MatrixXd::Constant(1, 1, 1.0);
            st.a_l = MatrixXd(2, 2);
            st.a_l << 1.0, 0.0, 0.0, 1.0;
            st.a_s = MatrixXd(2, 1);
            st.a_s << -1.0, 0.0;
            st.w = VectorXd(2);
            st.w << 1e6, 1.0;
            s.sta.push_back(st);
        }
        const CovarianceStepResult r = ciCompare(s);
        ASSERT_TRUE(r.ok);
        EXPECT_NEAR(r.var_honest[0] / jointStep(s).target[0], 1.0, 1e-6);
        EXPECT_NEAR(n * r.var_engine[0] / r.var_honest[0], 1.0, 1e-3) << n << " stations";
    }
}

TEST(NetworkCovarianceIdentityTest, ThePerRowFormAgainstTheJointSystemWithLooseCorrelatedAndDepartedClocks) {
    MatrixXd q = ciDiag({0.03, 8.7e-7, 0.03, 0.03});
    q(2, 3) = q(3, 2) = 0.02;
    const CiStep s = ciRandom(13, 6, 3, 5, {0, 1, 3, 4}, q);   // old column 2 has departed
    const CovarianceStepResult r = ciCompare(s, {}, kNameAll, 6);
    ASSERT_TRUE(r.ok);
    const CiJoint ref = jointStep(s);
    double furthest = 0.0;
    for (std::size_t i = 0; i < s.sta.size(); ++i) {
        EXPECT_NEAR(r.var_honest[i] / ref.target[i], 1.0, 1e-6) << "station " << i;
        furthest = std::max(furthest, std::abs(r.var_engine[i] / r.var_honest[i] - 1.0));
    }
    for (Index c = 0; c < 4; ++c) EXPECT_NEAR(r.border_honest(c) / ref.border(c), 1.0, 1e-6) << "border " << c;
    EXPECT_GT(furthest, 0.05) << "the per-row form differs from the honest step on this network";
    // The shares of all rows sum to one minus the ratio, whatever its side of 1.
    ASSERT_EQ(r.named.size(), s.sta.size());
    for (const auto& [i, shares] : r.named) {
        double sum = 0.0;
        for (const CovarianceStepShare& x : shares) sum += x.share;
        const std::size_t e = static_cast<std::size_t>(i);
        EXPECT_NEAR(sum, 1.0 - r.var_engine[e] / r.var_honest[e], 1e-6) << "station " << i;
        EXPECT_EQ(shares.size(), s.sta.size() * 3u);
    }
}

// ---- 4. The loader ----

namespace {

std::string ciConfig(const std::string& network_keys) {
    return "{\n  \"processing\": { \"mode\": \"ppp-rtk-network\", \"active_systems\": [ \"GPS\" ],\n"
           "    \"signal_priorities\": { \"GPS\": \"WC\" } },\n  \"network\": {\n" + network_keys +
           "    \"stations\": [\n"
           "      { \"name\": \"AAAA\", \"position_ecef\": [ -2493304.99, -4655214.79, 3565497.67 ] },\n"
           "      { \"name\": \"BBBB\", \"position_ecef\": [ -2281621.75, -1453585.08, 5756964.89 ] },\n"
           "      { \"name\": \"CCCC\", \"position_ecef\": [ 4027881.63, 306998.54, 4919498.98 ] }\n"
           "    ]\n  }\n}\n";
}

const std::string kExactKeys =
    "    \"phase_leveling\": true, \"carry_conditional_coupling\": true, \"shared_carry_full_cov\": true,\n"
    "    \"carry_coupling_time_update\": true, \"carry_coupling_exact_update\": true,\n";
const std::string kBlockKey = "    \"phase_leveling_local_block\": true,\n";
const std::string kArmed = "    \"trace_covariance_identity\": true,\n";

bool ciLoads(const std::string& network_keys, const char* tag, GnssConfig* out = nullptr) {
    LogManager log_mgr;
    GnssConfig local;
    GnssConfig& cfg = out ? *out : local;
    const fs::path p = gnss_test::tempDir() / (std::string("ci_load_") + tag + ".json");
    { std::ofstream f(p); f << ciConfig(network_keys); }
    const bool ok = cfg.loadFromJson(p, log_mgr);
    std::error_code ec;
    fs::remove(p, ec);
    return ok;
}

}  // namespace

TEST(NetworkCovarianceIdentityTest, LoaderDefaultsAndRefusals) {
    GnssConfig cfg;
    ASSERT_TRUE(ciLoads(kExactKeys + kBlockKey, "off", &cfg));
    EXPECT_FALSE(cfg.getNetworkConfig().trace_covariance_identity);
    ASSERT_TRUE(ciLoads(kExactKeys + kBlockKey + kArmed, "on", &cfg));
    EXPECT_TRUE(cfg.getNetworkConfig().trace_covariance_identity);
    EXPECT_FALSE(ciLoads(kArmed, "noexact")) << "it reads the exact update's border, noise and rows";
    ASSERT_TRUE(ciLoads(kExactKeys, "noblock_off")) << "the keys load without a station block";
    EXPECT_FALSE(ciLoads(kExactKeys + kArmed, "noblock")) << "without a station block it would read nothing";
    const std::string clone = kExactKeys + kBlockKey +
        "    \"handover_stransform\": true, \"scoped_handover_response\": true,\n"
        "    \"handover_stransform_dense\": true, \"carry_coupling_clock_clone\": true,\n";
    ASSERT_TRUE(ciLoads(clone, "clone_off"));
    EXPECT_FALSE(ciLoads(clone + kArmed, "clone")) << "it does not read the clone columns";
}

// ---- 5. The seam ----

namespace {

/// A hand-built run: three stations and four satellites, the first clock pinned, one phase colour (on the
/// second satellite), both epochs with one geometry.  The local columns are the receiver clock, the wet delay,
/// the ambiguities in reverse order and the colour; the carried rows are the ambiguities, the wet delay and
/// the colour, so no row sits on the column of its own number.
class CiSeam {
public:
    static constexpr int   kSta = 3, kSats = 4;
    static constexpr Index kLocal = 7, kZwdCol = 1, kColourCol = 6, kCarried = 6, kZwdRow = 4, kColourRow = 5;
    static constexpr double kColourVar = 4e-4;     ///< The colour's stationary variance (m^2).
    static constexpr double kZwdNoise = 2e-3;      ///< The wet delay's own noise between the epochs (m^2).
    static constexpr double kT1 = 1000.0, kGap = 300.0;

    /// What a case changes in the second epoch.
    struct Second {
        double q{1.0};                                          ///< Noise of every clock (m^2).
        std::function<void(int, PlBlockRaw&)> edit;             ///< Edits a station's block before it is folded.
    };

    explicit CiSeam(const GnssConfig& cfg) : fx(cfg) {
        fx.setup().stations.resize(kSta);
        for (int r = 0; r < kSta; ++r) {
            NetStation& st = fx.setup().stations[static_cast<std::size_t>(r)];
            st.name = std::string(4, static_cast<char>('A' + r));
            const auto put = [&](const ParamRef& ref) { LocalSlot s; s.ref = ref; EXPECT_TRUE(addParam(st.params, s)); };
            put(rxClockRef());
            put(zwdRef());
            for (int s = 0; s < kSats; ++s) put(ambiguityRef(sat(s), signal()));
            put(phaseColourRef(sat(1)));
        }
    }

    static SatId       sat(int s) { return *SatId::parse(satName(s)); }
    static std::string satName(int s) { return "G0" + std::to_string(s + 1); }
    static SignalId    signal() { return *SignalId::fromObsCode(System::GPS, "L1C"); }
    static Index       ambCol(int s) { return 5 - s; }
    static Index       colOf(Index row) { return row < kSats ? ambCol(static_cast<int>(row)) : row == kZwdRow ? kZwdCol : kColourCol; }
    double decay() const { return std::exp(-kGap / fx_tau); }

    /// Code and phase of one station on every satellite.
    static void data(int r, const std::vector<Index>& clk, Index ns, MatrixXd& as, MatrixXd& ar, VectorXd& w) {
        as = MatrixXd::Zero(2 * kSats, ns);
        ar = MatrixXd::Zero(2 * kSats, kLocal);
        w = VectorXd(2 * kSats);
        for (int s = 0; s < kSats; ++s)
            for (int b = 0; b < 2; ++b) {
                const Index k = 2 * s + b;
                as(k, clk[static_cast<std::size_t>(s)]) = -1.0;
                ar(k, 0) = 1.0;
                ar(k, kZwdCol) = 1.0 + 0.6 * std::abs(std::sin(1.3 * r + 0.9 * s));
                if (b == 1) ar(k, ambCol(s)) = 1.0;
                if (b == 1 && s == 1) ar(k, kColourCol) = 1.0;
                w(k) = b == 0 ? 1.0 / (0.3 * 0.3) : 1.0 / (0.003 * 0.003);
            }
    }

    /// Epoch 1: the data and the colour's birth row.  Solves and runs the seam.
    void first() {
        fx_tau = fx.ctx().knobs.pc_tau_s;
        NetworkEpoch& e = begin(GnssTime{2313, 259200.0}, kT1);
        for (int r = 0; r < kSta; ++r) {
            MatrixXd as, ar;
            VectorXd w;
            data(r, clk, est->numShared(), as, ar, w);
            as.conservativeResizeLike(MatrixXd::Zero(as.rows() + 1, as.cols()));
            ar.conservativeResizeLike(MatrixXd::Zero(ar.rows() + 1, ar.cols()));
            w.conservativeResize(w.size() + 1);
            ar(ar.rows() - 1, kColourCol) = 1.0;
            w(w.size() - 1) = 1.0 / kColourVar;
            add(e, r, as, ar, w);
        }
        solve(e);
        const MatrixXd cov = est->sharedCovariance();
        p = cov.block(1, 1, kSats - 1, kSats - 1);
        for (int r = 0; r < kSta; ++r) {
            MatrixXd z = MatrixXd::Zero(kLocal, kCarried);
            for (Index a = 0; a < kCarried; ++a) z(colOf(a), a) = 1.0;
            z = est->normals().stationLocalFactor(static_cast<std::size_t>(r)).solve(z).eval();
            MatrixXd cc(kCarried, kCarried);
            for (Index a = 0; a < kCarried; ++a) cc.row(a) = z.row(colOf(a));
            c.push_back(cc);
            m.push_back((est->normals().stationCrossBlock(static_cast<std::size_t>(r)) * z).bottomRows(kSats - 1));
        }
        networkCovarianceIdentity(fx.run(), e);
    }

    /// Epoch 2: the engine's fold of the carried rows, each moved to the new border by itself.
    void second(const Second& how) {
        NetworkEpoch& e = begin(GnssTime{2313, 259200.0 + kGap}, kT1 + kGap);
        CiStep step;
        step.p = p;
        step.keep = {0, 1, 2};
        step.q = how.q * MatrixXd::Identity(3, 3);
        CouplingExactEpoch xe = ciEpoch(step);
        xe.stash_s = kT1;
        std::vector<NetworkEstimator::SharedPrior> keys;
        for (int s = 0; s < 3; ++s) {
            xe.col_of_s[static_cast<std::size_t>(s)] = clk[static_cast<std::size_t>(s + 1)];
            xe.p_of_key[*carryKeyOf(SharedParamKind::Clock, satName(s + 1), "")] = s;
            NetworkEstimator::SharedPrior q;
            q.kind = SharedParamKind::Clock;
            q.sat = satName(s + 1);
            q.value = 0.0;
            q.info = 1.0;
            keys.push_back(q);
        }
        fx.ctx().carry.cxu_epoch = xe;
        const double phi = decay();
        for (int r = 0; r < kSta; ++r) {
            const std::size_t i = static_cast<std::size_t>(r);
            PlBlockRaw blk;
            blk.Sigma = c[i];
            for (Index a = 0; a < kCarried; ++a) {
                const double f = a == kColourRow ? phi : 1.0;
                std::vector<std::pair<int, double>> terms;
                for (int k = 0; k < 3; ++k) terms.emplace_back(k, f * m[i](k, a));
                const CouplingExactRow row = couplingExactRow(xe, terms);
                ASSERT_TRUE(row.ok);
                blk.Sigma.row(a) *= f;
                blk.Sigma.col(a) *= f;
                blk.Sigma(a, a) += row.var_add;
                if (a == kColourRow) blk.Sigma(a, a) += kColourVar * (1.0 - phi * phi);
                if (a == kZwdRow) blk.Sigma(a, a) += kZwdNoise;
                CplRowRaw raw;
                raw.local_col = colOf(a);
                for (int k = 0; k < 3; ++k) raw.shared.emplace_back(clk[static_cast<std::size_t>(k + 1)], row.m_new(k));
                blk.rows.push_back(raw);
            }
            if (how.edit) how.edit(r, blk);
            MatrixXd as, ar;
            VectorXd w;
            data(r, clk, est->numShared(), as, ar, w);
            const Index m0 = as.rows();
            MatrixXd rows_s = MatrixXd::Zero(kCarried, as.cols()), rows_l = MatrixXd::Zero(kCarried, kLocal);
            for (Index a = 0; a < kCarried; ++a) {
                const CplRowRaw& raw = blk.rows[static_cast<std::size_t>(a)];
                rows_l(a, raw.local_col) = 1.0;
                for (const auto& [col, v] : raw.shared) rows_s(a, col) += v;
            }
            const Eigen::LLT<MatrixXd> f(blk.Sigma);
            ASSERT_EQ(f.info(), Eigen::Success);
            as.conservativeResize(m0 + kCarried, Eigen::NoChange);
            ar.conservativeResize(m0 + kCarried, Eigen::NoChange);
            w.conservativeResize(m0 + kCarried);
            as.bottomRows(kCarried) = f.matrixL().solve(rows_s);
            ar.bottomRows(kCarried) = f.matrixL().solve(rows_l);
            w.tail(kCarried).setOnes();
            add(e, r, as, ar, w);
            StationAssembly& R = e.assembly.asm_res[i];
            R.pl_blk = blk;
            R.cpl_row_start = m0;
            for (Index a = 0; a < kCarried; ++a) R.cpl_row_local_cols.push_back(colOf(a));
        }
        est->addSharedPriorDense(keys, step.p + step.q);
        solve(e);
        networkCovarianceIdentity(fx.run(), e);
    }

    /// The honest sigma of every station's wet delay at the second epoch, from the raw observations of both:
    /// the clocks of each epoch with the noise between them, each station's ambiguities once, its receiver
    /// clock, wet delay and colour at each epoch with their own links.
    /// @param more  Further noise of the first station's wet delay between the epochs (m^2).
    std::vector<double> batch(double q, double more = 0.0) const {
        const Index nb = 2 * (kSats - 1), per = kSats + 6;   // ambiguities, then (clock, wet delay, colour) twice
        const Index n = nb + kSta * per;
        MatrixXd info = MatrixXd::Zero(n, n);
        ciLink(info, kSats - 1, 0, q * MatrixXd::Identity(kSats - 1, kSats - 1));
        std::vector<Index> cols;
        for (Index s = 0; s < kSats; ++s) cols.push_back(s);
        for (int r = 0; r < kSta; ++r) {
            const Index at = nb + r * per, e1 = at + kSats, e2 = e1 + 3;
            MatrixXd as, ar;
            VectorXd w;
            data(r, cols, kSats, as, ar, w);
            for (int ep = 0; ep < 2; ++ep) {
                MatrixXd h = MatrixXd::Zero(as.rows(), n);
                h.middleCols(ep * (kSats - 1), kSats - 1) = as.rightCols(kSats - 1);   // the first clock is the datum
                const Index own = ep == 0 ? e1 : e2;
                h.col(own) = ar.col(0);
                h.col(own + 1) = ar.col(kZwdCol);
                h.col(own + 2) = ar.col(kColourCol);
                for (int s = 0; s < kSats; ++s) h.col(at + s) = ar.col(ambCol(s));
                info += h.transpose() * w.asDiagonal() * h;
            }
            info(e1 + 2, e1 + 2) += 1.0 / kColourVar;
            ciLink(info, e2 + 1, e1 + 1, MatrixXd::Constant(1, 1, kZwdNoise + (r == 0 ? more : 0.0)));
            ciLink(info, e2 + 2, e1 + 2, MatrixXd::Constant(1, 1, kColourVar * (1.0 - decay() * decay())), decay());
        }
        const MatrixXd cov = ciInverse(info);
        std::vector<double> out;
        for (int r = 0; r < kSta; ++r) out.push_back(std::sqrt(cov(nb + r * per + kSats + 4, nb + r * per + kSats + 4)));
        return out;
    }

    /// Open the check's trace by hand, and read back its rows as fields.
    void openTrace() {
        path = gnss_test::tempDir() / "ci_trace.csv";
        fx.traces().covariance_identity_trace.open(path);
    }
    std::vector<std::vector<std::string>> trace() {
        fx.traces().covariance_identity_trace.close();
        std::vector<std::vector<std::string>> out;
        std::ifstream f(path);
        for (std::string line; std::getline(f, line);) {
            out.emplace_back();
            std::stringstream ss(line);
            for (std::string x; std::getline(ss, x, ',');) out.back().push_back(x);
            if (!line.empty() && line.back() == ',') out.back().emplace_back();
        }
        return out;
    }
    const CovarianceIdentityCounters& counters() { return fx.ctx().counters; }

    /// The whole variance the first epoch left the first station's wet delay with, the border's error included.
    double leftZwdVariance() const { return c[0](kZwdRow, kZwdRow) + m[0].col(kZwdRow).dot(p * m[0].col(kZwdRow)); }

    /// Cut a row loose from the border: its coefficients and its covariances cleared, its variance set.
    static void cut(PlBlockRaw& blk, Index a, double var) {
        blk.rows[static_cast<std::size_t>(a)].shared.clear();
        blk.Sigma.row(a).setZero();
        blk.Sigma.col(a).setZero();
        blk.Sigma(a, a) = var;
    }

    NetworkTestRun fx;

private:
    NetworkEpoch& begin(const GnssTime& t, double now_s) {
        est = &fx.renewEstimator();
        clk.clear();
        for (int s = 0; s < kSats; ++s) clk.push_back(est->registerClock(satName(s)));
        est->beginEpoch();
        NetworkEpoch& e = fx.newEpoch(t);
        e.clock.pl_now_s = now_s;
        e.clock.carry_warm = true;
        e.assembly.asm_res.resize(kSta);
        return e;
    }
    void add(NetworkEpoch& e, int r, const MatrixXd& as, const MatrixXd& ar, const VectorXd& w) {
        StationAssembly& R = e.assembly.asm_res[static_cast<std::size_t>(r)];
        R.ok = true;
        R.A_s = as; R.A_r = ar; R.w = w; R.y = VectorXd::Zero(w.size());
        R.h2local = {{0, 0}, {1, static_cast<int>(kZwdCol)}, {6, static_cast<int>(kColourCol)}};
        R.pl_zwd_present = true;
        R.pl_zwd = PlZwd{kZwdCol, 0.0};
        for (int s = 0; s < kSats; ++s) {
            R.h2local[2 + s] = static_cast<int>(ambCol(s));
            PlAmb a;
            a.col = ambCol(s); a.sat = satName(s); a.signal = "L1C"; a.x_lin = 0.0;
            R.pl_amb.push_back(a);
        }
        PlPc pc;
        pc.sat = satName(1);
        pc.col = kColourCol;
        R.pl_pc.push_back(pc);
        e.assembly.est_index_of.push_back(static_cast<int>(est->addStation(as, ar, w, R.y)));
    }
    void solve(NetworkEpoch& e) {
        const NetworkEstimator::Datum datum{{clk[0], 0.0}};
        e.solve.plan.shared_datum = datum;
        e.solve.x_s = est->solve(datum);
    }

    NetworkEstimator*     est{nullptr};
    std::vector<Index>    clk;
    MatrixXd              p;        ///< The carried clocks' covariance epoch 1 left.
    std::vector<MatrixXd> c, m;     ///< Per station: the carried states' covariance and coefficients epoch 1 left.
    double                fx_tau{300.0};
    fs::path              path;
};

GnssConfig ciArmed(bool on) {
    GnssConfig cfg;
    EXPECT_TRUE(ciLoads(kExactKeys + kBlockKey + (on ? kArmed : std::string()), on ? "seam_on" : "seam_off", &cfg));
    return cfg;
}

}  // namespace

TEST(NetworkCovarianceIdentityTest, OffTheSeamReadsNothing) {
    CiSeam s(ciArmed(false));
    ASSERT_FALSE(s.fx.ctx().knobs.trace_cov_identity);
    s.first();
    s.second({});
    EXPECT_EQ(s.counters().cvi_epochs, 0);
    EXPECT_EQ(s.counters().cvi_stations, 0);
    EXPECT_EQ(s.counters().cvi_memory, nullptr);
}

TEST(NetworkCovarianceIdentityTest, TheSeamAgainstTheBatchOfBothEpochsObservations) {
    CiSeam s(ciArmed(true));
    ASSERT_TRUE(s.fx.ctx().knobs.trace_cov_identity);
    s.openTrace();
    s.first();
    s.second({});
    const CovarianceIdentityCounters& k = s.counters();
    EXPECT_EQ(k.cvi_epochs, 2);
    EXPECT_EQ(k.cvi_epochs_no_memory, 1) << "the first epoch has nothing before it";
    EXPECT_EQ(k.cvi_epochs_compared, 1);
    EXPECT_EQ(k.cvi_epochs_failed, 0);
    EXPECT_EQ(k.cvi_loose_epochs, 1);
    EXPECT_EQ(k.cvi_stations, CiSeam::kSta);
    EXPECT_EQ(k.cvi_rows, CiSeam::kSta * CiSeam::kCarried);
    EXPECT_EQ(k.cvi_rows_cut + k.cvi_rows_absent + k.cvi_rows_older + k.cvi_rows_unmatched + k.cvi_rows_shrunk, 0);
    EXPECT_EQ(k.cvi_station_failed, 0);
    EXPECT_LT(k.cvi_engine_diff_max, 1e-6) << "the check reads the variance the engine states";
    const std::vector<double> ref = s.batch(1.0);
    const auto rows = s.trace();
    ASSERT_EQ(rows.size(), static_cast<std::size_t>(CiSeam::kSta));
    int low = 0;
    for (std::size_t r = 0; r < rows.size(); ++r) {
        ASSERT_EQ(rows[r].size(), 16u) << "one field per column of the header";
        const double engine = std::stod(rows[r][10]), honest = std::stod(rows[r][11]), ratio = std::stod(rows[r][12]);
        EXPECT_NEAR(honest / ref[r], 1.0, 1e-4) << rows[r][2];
        EXPECT_NEAR(ratio, engine * engine / (honest * honest), 1e-3);
        if (ratio < 0.8) {
            ++low;
            EXPECT_FALSE(rows[r][15].empty()) << "a station below the bar names its links";
        }
    }
    EXPECT_EQ(low, static_cast<int>(k.cvi_below_08));
    EXPECT_LT(k.cvi_ratio_min, 0.95) << "every clock loose under the per-row form";
}

TEST(NetworkCovarianceIdentityTest, ARowCutLooseIsReadThroughItsWholeVarianceAgainstTheBatch) {
    // The first station's wet delay enters without a word on the border.  At its variance given the border
    // the clocks' error is lost, at a hundredth above its whole variance that error is still counted a second time,
    // far above it the cut is honest.  Every clock held.
    const double held = 8.7e-7;
    for (const double factor : {0.0, 1.01, 4.0, 1e4}) {
        SCOPED_TRACE(factor);
        CiSeam s(ciArmed(true));
        s.openTrace();
        s.first();
        const double whole = s.leftZwdVariance();
        CiSeam::Second how;
        how.q = held;
        how.edit = [&](int r, PlBlockRaw& blk) {
            if (r != 0) return;
            const double given = blk.Sigma(CiSeam::kZwdRow, CiSeam::kZwdRow);
            CiSeam::cut(blk, CiSeam::kZwdRow, factor == 0.0 ? given : factor * whole);
        };
        s.second(how);
        const CovarianceIdentityCounters& k = s.counters();
        EXPECT_EQ(k.cvi_rows_cut, 1);
        EXPECT_EQ(k.cvi_rows, CiSeam::kSta * CiSeam::kCarried);
        EXPECT_EQ(k.cvi_rows_shrunk, factor == 0.0 ? 1 : 0) << "less than the last epoch left";
        const auto rows = s.trace();
        ASSERT_EQ(rows.size(), 3u);
        // What the row states beyond the whole variance it was left with is noise of its own.
        const double noise = std::max(0.0, factor * whole - whole) - CiSeam::kZwdNoise;
        const std::vector<double> ref = s.batch(held, noise);
        for (std::size_t r = 0; r < 3; ++r) EXPECT_NEAR(std::stod(rows[r][11]) / ref[r], 1.0, 1e-4) << rows[r][2];
        const double ratio = std::stod(rows[0][12]);
        if (factor <= 1.01) EXPECT_LT(ratio, 0.8);
        if (factor == 1e4)  EXPECT_NEAR(ratio, 1.0, 0.01);
    }
}

TEST(NetworkCovarianceIdentityTest, HeldClocksReadOne) {
    CiSeam s(ciArmed(true));
    s.first();
    CiSeam::Second how;
    how.q = 8.7e-7;
    s.second(how);
    EXPECT_EQ(s.counters().cvi_loose_epochs, 0);
    EXPECT_NEAR(s.counters().cvi_ratio_min, 1.0, 0.01);
    EXPECT_NEAR(s.counters().cvi_held_ratio_min, 1.0, 0.01);
}

TEST(NetworkCovarianceIdentityTest, AReturningStationIsReadGivenTheBorderAlone) {
    for (const double scale : {1.0, 0.5}) {
        CiSeam s(ciArmed(true));
        s.first();
        // The last station was left at an epoch before the border stash, as after a gap.
        auto mem = std::make_shared<CovarianceIdentityMemory>(*s.counters().cvi_memory);
        auto old = std::make_shared<CovarianceIdentityStationLeft>(*mem->sta[2]);
        old->stamp_s -= 600.0;
        mem->sta[2] = old;
        s.fx.ctx().counters.cvi_memory = mem;
        CiSeam::Second how;
        how.edit = [&](int r, PlBlockRaw& blk) { if (r == 2) blk.Sigma *= scale; };
        s.second(how);
        EXPECT_EQ(s.counters().cvi_rows_older, CiSeam::kCarried);
        EXPECT_EQ(s.counters().cvi_rows, 2 * CiSeam::kCarried);
        if (scale == 1.0) EXPECT_GE(s.counters().cvi_older_ratio_min, 1.0 - 1e-6);
        else              EXPECT_LT(s.counters().cvi_older_ratio_min, 0.75) << "it came back better known than it left";
    }
}

TEST(NetworkCovarianceIdentityTest, AStationThatLostEveryRowIsCounted) {
    CiSeam s(ciArmed(true));
    s.first();
    const std::shared_ptr<const CovarianceIdentityMemory> left = s.counters().cvi_memory;   // what the first epoch left
    s.second({});
    EXPECT_EQ(s.counters().cvi_rows_absent, 0);
    const auto again = [&] {   // the second epoch once more, after the same first one
        s.fx.ctx().counters.cvi_memory = left;
        networkCovarianceIdentity(s.fx.run(), s.fx.ep());
    };
    std::vector<StationAssembly>& asm_res = s.fx.ep().assembly.asm_res;
    asm_res.back().pl_blk = PlBlockRaw{};
    again();
    EXPECT_EQ(s.counters().cvi_rows_absent, CiSeam::kCarried) << "one station with no carried row left";
    EXPECT_EQ(s.counters().cvi_epochs_no_rows, 0);
    for (StationAssembly& R : asm_res) R.pl_blk = PlBlockRaw{};
    again();
    EXPECT_EQ(s.counters().cvi_rows_absent, CiSeam::kCarried * (1 + CiSeam::kSta)) << "every station, as after a stop";
    EXPECT_EQ(s.counters().cvi_epochs_no_rows, 1);
    // An epoch of the carry's warm-up hands nothing on, so nothing of it can be missing later.
    s.fx.ep().clock.carry_warm = false;
    again();
    ASSERT_NE(s.counters().cvi_memory, nullptr);
    for (const auto& sta : s.counters().cvi_memory->sta) EXPECT_TRUE(sta->state.empty());
}

TEST(NetworkCovarianceIdentityTest, EpochsThatAreNotComparedAreCounted) {
    CiSeam s(ciArmed(true));
    s.first();
    s.second({});
    const CovarianceIdentityCounters& k = s.counters();
    EXPECT_EQ(k.cvi_epochs_compared, 1);
    // The same epoch again: the memory now holds this epoch, the border stash still the first one.
    networkCovarianceIdentity(s.fx.run(), s.fx.ep());
    EXPECT_EQ(k.cvi_epochs_no_memory, 2);
    // With the stash of the remembered epoch, but the stations rebuilt inside the solve.
    s.fx.ctx().carry.cxu_epoch.stash_s = CiSeam::kT1 + CiSeam::kGap;
    s.fx.ep().solve.n_adapt = 1;
    networkCovarianceIdentity(s.fx.run(), s.fx.ep());
    EXPECT_EQ(k.cvi_epochs_replayed, 1);
    // A change of the clock pivot, then a dense border fold that fell back: another border prior.
    s.fx.ep().solve.n_adapt = 0;
    s.fx.ep().solve.datum_changed = true;
    networkCovarianceIdentity(s.fx.run(), s.fx.ep());
    EXPECT_EQ(k.cvi_epochs_other_border, 1);
    s.fx.ep().solve.datum_changed = false;
    ++s.fx.ctx().counters.cxu_fold_diag_fallback;
    networkCovarianceIdentity(s.fx.run(), s.fx.ep());
    EXPECT_EQ(k.cvi_epochs_other_border, 2);
    // The clock guard took a clock's prior back and solved again.
    ++s.fx.ctx().counters.cta_resolves;
    networkCovarianceIdentity(s.fx.run(), s.fx.ep());
    EXPECT_EQ(k.cvi_epochs_other_border, 3);
    EXPECT_EQ(k.cvi_epochs_compared, 1);
    // Both are over: the epoch is compared again.
    networkCovarianceIdentity(s.fx.run(), s.fx.ep());
    EXPECT_EQ(k.cvi_epochs_other_border, 3);
    EXPECT_EQ(k.cvi_epochs_compared + k.cvi_epochs_failed + k.cvi_epochs_no_rows, 2);
}

}  // namespace GnssProcessor
