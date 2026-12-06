/**
 * @file test_coupling_exact_row_scratch.cpp
 * @brief The exact coupling row updated into reused storage (@ref GnssProcessor::couplingExactRow
 *        "couplingExactRow" with a @c CouplingExactRow argument) equals, bit for bit and field for
 *        field, the update into a new row.
 *
 * The cases:
 *   - a sequence of rows (a large row, a row with no D terms, a row with no terms, a row whose sums
 *     depend on the order of its terms, the large row again) updated into one row gives each row's
 *     update exactly, so nothing of a row is read by the next;
 *   - a row updated after an epoch that is not factored, and an epoch of another size before and
 *     after, gives the new row's update, sizes included.
 *
 * What this suite does not check: the reused storage is compared with new storage of the same
 * function, not with couplingExactRow as it was before the reuse.  The old function against the new
 * is checked at run level only (the round's identity arms: products and traces over the exact rows).
 *
 * Suite name @c CouplingExactRowScratch is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "network/carry/CouplingExact.hpp"

#include <Eigen/Dense>

#include <cmath>
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>

using namespace GnssProcessor;

namespace {

/// The bits of a double (a bit-for-bit comparison that also tells +0.0 from -0.0).
std::uint64_t bitsOf(double v) {
    std::uint64_t b = 0;
    std::memcpy(&b, &v, sizeof b);
    return b;
}

/// A factored epoch over @p np stashed rows with S = every third row, alternating GPS and Galileo
/// clocks among the rows, a dense well conditioned P.
CouplingExactEpoch epochOf(int np) {
    CouplingExactEpoch ep;
    Eigen::MatrixXd A(np, np);
    for (int i = 0; i < np; ++i)
        for (int j = 0; j < np; ++j) A(i, j) = 0.01 * (1.0 + 0.1 * i) * (1.0 + 0.07 * j) / (1.0 + std::abs(i - j));
    ep.P = A * A.transpose() + 1e-4 * Eigen::MatrixXd::Identity(np, np);
    for (int p = 0; p < np; ++p) {
        const bool in_s = (p % 3 == 0);
        ep.s_of_p.push_back(in_s ? static_cast<int>(ep.p_of_s.size()) : -1);
        if (in_s) {
            ep.p_of_s.push_back(p);
            ep.col_of_s.push_back(10 + p);
        }
        ep.route_p.push_back(in_s ? 0 : 1 + p % 4);
        ep.clk_p.push_back(p % 2 == 0 ? 1 : 0);
        ep.cc_p.push_back(p % 4 < 2 ? 'G' : 'E');
    }
    const Eigen::Index nS = static_cast<Eigen::Index>(ep.p_of_s.size());
    ep.q_s.resize(nS);
    for (Eigen::Index s = 0; s < nS; ++s) ep.q_s(s) = 1e-3 * (1.0 + 0.5 * static_cast<double>(s));
    ep.shat_s = Eigen::VectorXd::Zero(nS);
    EXPECT_TRUE(couplingExactFactor(ep));
    return ep;
}

/// Every field of two updates equal, bit for bit, sizes and orders included.
void expectSameRow(const CouplingExactRow& a, const CouplingExactRow& b) {
    EXPECT_EQ(a.ok, b.ok);
    const auto same_vec = [](const Eigen::VectorXd& x, const Eigen::VectorXd& y, const char* name) {
        ASSERT_EQ(x.size(), y.size()) << name;
        for (Eigen::Index i = 0; i < x.size(); ++i) EXPECT_EQ(bitsOf(x(i)), bitsOf(y(i))) << name << " " << i;
    };
    same_vec(a.m_new, b.m_new, "m_new");
    same_vec(a.z, b.z, "z");
    same_vec(a.u_d, b.u_d, "u_d");
    same_vec(a.m_s, b.m_s, "m_s");
    const auto same_pairs = [](const std::vector<std::pair<int, double>>& x,
                               const std::vector<std::pair<int, double>>& y, const char* name) {
        ASSERT_EQ(x.size(), y.size()) << name;
        for (std::size_t i = 0; i < x.size(); ++i) {
            EXPECT_EQ(x[i].first, y[i].first) << name << " " << i;
            EXPECT_EQ(bitsOf(x[i].second), bitsOf(y[i].second)) << name << " " << i;
        }
    };
    same_pairs(a.g, b.g, "g");
    same_pairs(a.m_d, b.m_d, "m_d");
    EXPECT_EQ(bitsOf(a.var_add), bitsOf(b.var_add));
    EXPECT_EQ(bitsOf(a.var_raw), bitsOf(b.var_raw));
    ASSERT_EQ(a.clk_deficit.size(), b.clk_deficit.size());
    for (auto ia = a.clk_deficit.begin(), ib = b.clk_deficit.begin(); ia != a.clk_deficit.end(); ++ia, ++ib) {
        EXPECT_EQ(ia->first, ib->first);
        EXPECT_EQ(bitsOf(ia->second), bitsOf(ib->second)) << ia->first;
    }
    EXPECT_EQ(a.n_s, b.n_s);
    for (int k = 0; k < kCouplingExactRoutes; ++k) EXPECT_EQ(a.n_d_route[k], b.n_d_route[k]) << k;
}

/// The rows of the sequence, over an epoch of @p np rows.
std::vector<std::vector<std::pair<int, double>>> rowsOf(int np) {
    std::vector<std::pair<int, double>> large;
    for (int p = 0; p < np; ++p) large.emplace_back(p, 0.1 + 0.01 * p);
    for (int p = np - 1; p >= 0; p -= 2) large.emplace_back(p, -0.03 * p);   // repeated rows, out of order
    std::vector<std::pair<int, double>> s_only;
    for (int p = 0; p < np; p += 3) s_only.emplace_back(p, 0.2);
    const std::vector<std::pair<int, double>> none;
    // Sums that depend on the order of the terms (1e16 met before -1e16 keeps 0.2).
    const std::vector<std::pair<int, double>> ordered = {{1, 1e16}, {2, 0.3}, {1, -1e16}, {0, 0.7}, {1, 0.2},
                                                         {2, 1e-17}, {np - 1, 0.25}, {2, -0.3}};
    return {large, s_only, none, ordered, large};
}

}  // namespace

TEST(CouplingExactRowScratch, ASequenceOfRowsIntoOneRowEqualsNewRows) {
    const CouplingExactEpoch ep = epochOf(9);
    ASSERT_TRUE(ep.ok);
    CouplingExactRow scratch;
    std::size_t n = 0;
    for (const auto& terms : rowsOf(9)) {
        couplingExactRow(ep, terms, scratch);
        const CouplingExactRow fresh = couplingExactRow(ep, terms);
        expectSameRow(scratch, fresh);
        ++n;
    }
    EXPECT_EQ(n, rowsOf(9).size());
}

TEST(CouplingExactRowScratch, AnUnfactoredEpochAndAnotherSizeGiveTheNewRow) {
    const CouplingExactEpoch big = epochOf(12);
    const CouplingExactEpoch small = epochOf(5);
    CouplingExactEpoch unfactored = epochOf(7);
    unfactored.ok = false;
    ASSERT_TRUE(big.ok && small.ok);
    CouplingExactRow scratch;
    const auto step = [&](const CouplingExactEpoch& ep, const std::vector<std::pair<int, double>>& terms) {
        couplingExactRow(ep, terms, scratch);
        expectSameRow(scratch, couplingExactRow(ep, terms));
    };
    step(big, rowsOf(12)[0]);          // the storage grows
    step(unfactored, rowsOf(7)[0]);    // not factored: zero vectors of nS, no m_new, not ok
    EXPECT_FALSE(scratch.ok);
    EXPECT_EQ(scratch.m_new.size(), 0);
    step(small, rowsOf(5)[3]);         // a smaller epoch after a larger one
    step(big, rowsOf(12)[3]);
}
