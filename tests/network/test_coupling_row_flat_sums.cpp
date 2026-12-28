/**
 * @file test_coupling_row_flat_sums.cpp
 * @brief The per-row sums of the exact coupling update kept in flat vectors equal, bit for bit and in
 *        order, what the ordered maps they replace held (network/carry/CouplingExact.hpp,
 *        @ref GnssProcessor::couplingExactRow "couplingExactRow").
 *
 * The cases:
 *   - the D terms of a row: repeated P rows met out of order are summed from 0.0 in the order met and
 *     come out ascending by P row, equal bit for bit to a std::map<int, double> filled with
 *     operator[] += over the same terms; the update's re-attribution and inflation, which read the D
 *     terms in that order, equal a reference formed from the map;
 *   - the clock-family deficit: per constellation letter, the harvested clock coefficients (S and D,
 *     summed in the order met) minus the new coefficients over S, equal bit for bit to the map form.
 *
 * Suite name @c CouplingRowFlatSums is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "network/carry/CouplingExact.hpp"

#include <Eigen/Dense>

#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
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

/// Eight stashed rows: S = {0, 2, 5} (two GPS clocks and a Galileo clock), D = the others
/// (a GPS clock, two phase biases, a Galileo clock, a code bias); a dense, well conditioned P.
CouplingExactEpoch eightRowEpoch() {
    CouplingExactEpoch ep;
    const int np = 8;
    Eigen::MatrixXd A(np, np);
    for (int i = 0; i < np; ++i)
        for (int j = 0; j < np; ++j) A(i, j) = 0.01 * (1.0 + 0.1 * i) * (1.0 + 0.07 * j) / (1.0 + std::abs(i - j));
    ep.P = A * A.transpose() + 1e-4 * Eigen::MatrixXd::Identity(np, np);
    ep.s_of_p  = {0, -1, 1, -1, -1, 2, -1, -1};
    ep.route_p = {0, 1, 0, 2, 3, 0, 4, 1};
    ep.clk_p   = {1, 1, 1, 0, 0, 1, 1, 0};
    ep.cc_p    = {'G', 'G', 'G', 'G', 'E', 'E', 'E', 'G'};
    ep.p_of_s  = {0, 2, 5};
    ep.col_of_s = {10, 11, 12};
    ep.q_s.resize(3);
    ep.q_s << 1e-3, 2e-3, 5e-4;
    ep.shat_s = Eigen::VectorXd::Zero(3);
    EXPECT_TRUE(couplingExactFactor(ep));
    return ep;
}

/// A row's terms with repeated P rows out of order, coefficients whose sum depends on the order.
std::vector<std::pair<int, double>> rowTerms() {
    return {{7, 0.1}, {3, 1e16}, {1, 0.3}, {0, 0.7}, {3, -1e16}, {6, 0.25}, {1, 1e-17},
            {3, 0.2}, {4, -0.4}, {5, 0.9}, {6, -0.05}, {1, -0.3}, {2, 0.6}, {7, 0.1}, {0, 0.05}};
}

}  // namespace

TEST(CouplingRowFlatSums, TheDTermsEqualTheOrderedMapBitForBit) {
    const CouplingExactEpoch ep = eightRowEpoch();
    ASSERT_TRUE(ep.ok);
    const auto terms = rowTerms();
    std::map<int, double> ref;
    for (const auto& [p, c] : terms)
        if (ep.s_of_p[static_cast<std::size_t>(p)] < 0) ref[p] += c;

    const CouplingExactRow r = couplingExactRow(ep, terms);
    ASSERT_TRUE(r.ok);
    ASSERT_EQ(r.m_d.size(), ref.size());
    std::size_t k = 0;
    for (const auto& [p, c] : ref) {
        EXPECT_EQ(r.m_d[k].first, p);
        EXPECT_EQ(bitsOf(r.m_d[k].second), bitsOf(c)) << "P row " << p;
        ++k;
    }
    // P row 3 met as 1e16, -1e16, 0.2: summed in that order it is 0.2; any other order loses it.
    EXPECT_EQ(r.m_d[1].first, 3);
    EXPECT_EQ(r.m_d[1].second, 0.2);

    // The re-attribution and the D part of the inflation, formed from the map in its order.
    Eigen::VectorXd u = Eigen::VectorXd::Zero(ep.nS());
    for (const auto& [p, c] : ref)
        for (Eigen::Index a = 0; a < ep.nS(); ++a) u(a) += ep.P(ep.p_of_s[static_cast<std::size_t>(a)], p) * c;
    for (Eigen::Index a = 0; a < ep.nS(); ++a) EXPECT_EQ(bitsOf(r.u_d(a)), bitsOf(u(a))) << "S index " << a;
    double dd = 0.0;
    for (const auto& [p1, c1] : ref)
        for (const auto& [p2, c2] : ref) dd += c1 * c2 * ep.P(p1, p2);
    double t = 0.0;
    for (Eigen::Index s = 0; s < ep.nS(); ++s) t += (r.m_new(s) + r.z(s)) * r.g(s);
    EXPECT_EQ(bitsOf(r.var_raw), bitsOf(t + (dd - r.u_d.dot(r.z))));
}

TEST(CouplingRowFlatSums, TheClockDeficitEqualsTheOrderedMapBitForBit) {
    const CouplingExactEpoch ep = eightRowEpoch();
    ASSERT_TRUE(ep.ok);
    const auto terms = rowTerms();
    std::map<char, double> old;
    for (const auto& [p, c] : terms)
        if (ep.clk_p[static_cast<std::size_t>(p)]) old[ep.cc_p[static_cast<std::size_t>(p)]] += c;

    const CouplingExactRow r = couplingExactRow(ep, terms);
    ASSERT_TRUE(r.ok);
    std::map<char, double> ref;
    for (const auto& [cc, s0] : old) ref[cc] += s0;
    for (Eigen::Index s = 0; s < ep.nS(); ++s) {
        const int p = ep.p_of_s[static_cast<std::size_t>(s)];
        if (ep.clk_p[static_cast<std::size_t>(p)]) ref[ep.cc_p[static_cast<std::size_t>(p)]] -= r.m_new(s);
    }
    ASSERT_EQ(r.clk_deficit.size(), ref.size());
    for (const auto& [cc, d] : ref) {
        ASSERT_TRUE(r.clk_deficit.count(cc)) << cc;
        EXPECT_EQ(bitsOf(r.clk_deficit.at(cc)), bitsOf(d)) << cc;
    }
    EXPECT_EQ(r.clk_deficit.begin()->first, 'E');   // ascending by letter
}
