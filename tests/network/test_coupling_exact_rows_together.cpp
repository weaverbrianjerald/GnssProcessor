/**
 * @file test_coupling_exact_rows_together.cpp
 * @brief A station's carried rows updated together equal, bit for bit, the same rows updated one by one
 *        (@ref GnssProcessor::couplingExactRows "couplingExactRows", network/carry/CouplingExact.hpp) and the sum
 *        written column after column, as the update formed it before.
 *
 * The cases:
 *   - the sum @f$M_S - Fg@f$ of every row equals the column-by-column form, for borders that fill the last tile and
 *     borders that do not, borders longer than one pass, and any number of rows;
 *   - every field of a row is the same whichever rows share the call, rows with departed columns included;
 *   - storage that held other rows changes nothing, and an epoch that is not factored updates nothing;
 *   - the station's block (@ref GnssProcessor::CouplingRowBuilder "CouplingRowBuilder"): each row before the
 *     whitening equals the row the scalar path builds of the same column, on either route, a refused column between
 *     them left out;
 *   - the same rows equal a reference written out here: the terms gathered into an ordered map, column by column in
 *     the order they are met, with the right-hand side and the variance;
 *   - the whitening (@ref GnssProcessor::whitenLocalBlock "whitenLocalBlock") with columns left out, as after an
 *     outlier within the epoch: equal to the form that set each row from a list of its terms.
 *
 * Suite name @c CouplingExactRowsTogether is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "config/GnssConfigTypes.hpp"
#include "network/carry/Coupling.hpp"
#include "network/carry/CouplingExact.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/solve/Estimator.hpp"
#include "../support/CarriedTerms.hpp"
#include "../support/CarryKeyIds.hpp"

#include <Eigen/Dense>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <map>
#include <random>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace GnssProcessor;

namespace {

using Terms = std::vector<std::pair<int, double>>;

/// The bits of a double (tells +0.0 from -0.0).
std::uint64_t bitsOf(double v) {
    std::uint64_t b = 0;
    std::memcpy(&b, &v, sizeof b);
    return b;
}

/// Number of values of two vectors that differ in a bit; the longer length when the sizes differ.
Eigen::Index bitsApart(const Eigen::VectorXd& a, const Eigen::VectorXd& b) {
    if (a.size() != b.size()) return std::max(a.size(), b.size());
    Eigen::Index n = 0;
    for (Eigen::Index i = 0; i < a.size(); ++i) n += bitsOf(a(i)) != bitsOf(b(i));
    return n;
}

/// An epoch of @p n_s columns in S and @p n_d outside it, every second one a clock, a third of S without a walk.
CouplingExactEpoch epochOf(int n_s, int n_d, std::mt19937_64& rng) {
    std::normal_distribution<double> d(0.0, 1.0);
    const int np = n_s + n_d;
    CouplingExactEpoch ep;
    Eigen::MatrixXd A(np, np + 5);
    for (Eigen::Index j = 0; j < A.cols(); ++j)
        for (Eigen::Index i = 0; i < A.rows(); ++i) A(i, j) = 0.1 * d(rng);
    ep.P = A * A.transpose() + 1e-3 * Eigen::MatrixXd::Identity(np, np);
    for (int p = 0; p < np; ++p) {
        const bool in_s = p % 2 == 0 ? p / 2 < n_s : (np - 1 - p / 2) < n_s;   // S and the rest mixed
        const bool take = in_s && static_cast<int>(ep.p_of_s.size()) < n_s;
        ep.s_of_p.push_back(take ? static_cast<int>(ep.p_of_s.size()) : -1);
        ep.route_p.push_back(take ? 0 : 1 + p % 4);
        if (take) {
            ep.p_of_s.push_back(p);
            ep.col_of_s.push_back(static_cast<Eigen::Index>(p));
        }
        ep.clk_p.push_back(p % 2 == 0 ? 1 : 0);
        ep.cc_p.push_back(p % 3 == 0 ? 'E' : 'G');
    }
    const Eigen::Index nS = ep.nS();
    ep.q_s.resize(nS);
    for (Eigen::Index s = 0; s < nS; ++s) ep.q_s(s) = s % 3 == 2 ? 0.0 : 1e-3 * (1.0 + 0.01 * static_cast<double>(s));
    ep.shat_s = Eigen::VectorXd::Zero(nS);
    if (nS > 4) ep.q_off = {{0, 3, 2e-4}, {3, 0, 2e-4}};
    EXPECT_TRUE(couplingExactFactor(ep));
    return ep;
}

/// A row's terms: a coefficient on most of the stashed rows; with @p departed also on those outside S.
Terms termsOf(const CouplingExactEpoch& ep, bool departed, std::mt19937_64& rng) {
    std::normal_distribution<double> d(0.0, 0.3);
    Terms t;
    for (int p = 0; p < static_cast<int>(ep.s_of_p.size()); ++p)
        if ((departed || ep.s_of_p[static_cast<std::size_t>(p)] >= 0) && rng() % 5 != 0) t.emplace_back(p, d(rng));
    return t;
}

/// @f$M_S - Fg@f$ from a row's terms, nothing taken from the update: one column of F after the other onto the whole
/// row, columns without a walk passed over.
Eigen::VectorXd columnByColumn(const CouplingExactEpoch& ep, const Terms& terms) {
    Eigen::VectorXd m_s = Eigen::VectorXd::Zero(ep.nS());
    for (const auto& [p, c] : terms)
        if (ep.s_of_p[static_cast<std::size_t>(p)] >= 0) m_s(ep.s_of_p[static_cast<std::size_t>(p)]) += c;
    Eigen::VectorXd g = ep.q_s.cwiseProduct(m_s);
    for (const auto& [a, b, v] : ep.q_off) g(a) += v * m_s(b);
    Eigen::VectorXd m = m_s;
    for (Eigen::Index s = 0; s < ep.nS(); ++s)
        if (g(s) != 0.0) m.noalias() -= ep.F.col(s) * g(s);
    return m;
}

/// Two updates equal in every field, to the bit.
void expectSameRow(const CouplingExactRow& a, const CouplingExactRow& b, const std::string& at) {
    EXPECT_EQ(a.ok, b.ok) << at;
    EXPECT_EQ(bitsApart(a.m_new, b.m_new), 0) << at;
    EXPECT_EQ(bitsApart(a.z, b.z), 0) << at;
    EXPECT_EQ(bitsApart(a.u_d, b.u_d), 0) << at;
    EXPECT_EQ(bitsApart(a.m_s, b.m_s), 0) << at;
    EXPECT_EQ(bitsApart(a.g, b.g), 0) << at;
    EXPECT_EQ(a.m_d, b.m_d) << at;
    EXPECT_EQ(bitsOf(a.var_raw), bitsOf(b.var_raw)) << at;
    EXPECT_EQ(bitsOf(a.var_add), bitsOf(b.var_add)) << at;
    EXPECT_EQ(a.clk_deficit, b.clk_deficit) << at;
    EXPECT_EQ(a.n_s, b.n_s) << at;
    for (int k = 0; k < kCouplingExactRoutes; ++k) EXPECT_EQ(a.n_d_route[k], b.n_d_route[k]) << at;
}

}  // namespace

TEST(CouplingExactRowsTogether, TheSumsEqualTheColumnByColumnFormToTheBit) {
    std::mt19937_64 rng(11);
    long long values = 0;
    for (const int n_s : {1, 2, 5, 6, 7, 11, 12, 13, 24, 47, 127, 128, 129, 140, 261}) {
        const CouplingExactEpoch ep = epochOf(n_s, 0, rng);
        ASSERT_TRUE(ep.ok) << n_s;
        for (const std::size_t n_rows : {1u, 2u, 3u, 4u, 5u, 9u}) {
            std::vector<Terms> terms;
            for (std::size_t k = 0; k < n_rows; ++k) terms.push_back(termsOf(ep, false, rng));
            std::vector<CouplingExactRow> rows(n_rows);
            couplingExactRows(ep, terms, rows, n_rows);
            for (std::size_t k = 0; k < n_rows; ++k) {
                ASSERT_TRUE(rows[k].ok);
                EXPECT_EQ(bitsApart(rows[k].m_new, columnByColumn(ep, terms[k])), 0)
                    << n_s << " columns, row " << k << " of " << n_rows;
                values += rows[k].m_new.size();
            }
        }
    }
    EXPECT_GT(values, 10000);
}

TEST(CouplingExactRowsTogether, ARowDoesNotDependOnTheRowsItSharesTheCallWith) {
    std::mt19937_64 rng(12);
    std::vector<CouplingExactRow> rows(12);   // more storage than rows, and reused from border to border
    for (const int n_s : {7, 40, 133}) {
        const CouplingExactEpoch ep = epochOf(n_s, 5, rng);
        ASSERT_TRUE(ep.ok);
        std::vector<Terms> terms;
        for (int k = 0; k < 11; ++k) terms.push_back(termsOf(ep, k % 2 == 0, rng));
        terms[4].clear();   // a row without a term
        couplingExactRows(ep, terms, rows, terms.size());
        long long departed = 0;
        for (std::size_t k = 0; k < terms.size(); ++k) {
            const CouplingExactRow alone = couplingExactRow(ep, terms[k]);
            expectSameRow(rows[k], alone, std::to_string(n_s) + " columns, row " + std::to_string(k));
            departed += alone.m_d.empty() ? 0 : 1;
        }
        EXPECT_GE(departed, 4);   // the case holds rows with departed columns
    }
}

TEST(CouplingExactRowsTogether, AnEpochThatIsNotFactoredUpdatesNothing) {
    std::mt19937_64 rng(13);
    CouplingExactEpoch ep = epochOf(9, 0, rng);
    const std::vector<Terms> terms = {termsOf(ep, false, rng), termsOf(ep, false, rng)};
    ep.ok = false;
    std::vector<CouplingExactRow> rows(2);
    couplingExactRows(ep, terms, rows, 2);
    for (const CouplingExactRow& r : rows) {
        EXPECT_FALSE(r.ok);
        EXPECT_EQ(r.m_new.size(), 0);
    }
}

namespace {

constexpr double kStash = 1000.0;

/// Twenty satellites with a clock and an L1C phase bias each: the border of a station's rows.  The stash holds all
/// but the last two satellites; the first satellite's clock has left the fold (outside S).
struct BorderFixture {
    NetworkEstimator est;
    GlobalVtecShConfig shc{};
    net::SatSignalTable reinit;
    StationAssembly R;
    CouplingExactEpoch ep;
    struct Column { SharedParamKind kind; std::string sat, sig; Eigen::Index col; };
    std::vector<Column> cols;

    BorderFixture() {
        for (int p = 1; p <= 20; ++p) {
            const std::string sat = (p % 2 ? "G" : "E") + std::string(p < 10 ? "0" : "") + std::to_string(p);
            cols.push_back({SharedParamKind::Clock, sat, "", est.registerClock(sat)});
            cols.push_back({SharedParamKind::PhaseBias, sat, "L1C", est.registerPhaseBias(sat, "L1C")});
        }
        est.beginEpoch();
        R.A_s = Eigen::MatrixXd::Zero(0, est.numShared());
        R.A_r = Eigen::MatrixXd::Zero(0, 8);
        R.w.resize(0);
        R.y.resize(0);
        const int np = static_cast<int>(cols.size()) - 4;
        std::mt19937_64 rng(21);
        std::normal_distribution<double> d(0.0, 1.0);
        Eigen::MatrixXd A(np, np + 3);
        for (Eigen::Index j = 0; j < A.cols(); ++j)
            for (Eigen::Index i = 0; i < np; ++i) A(i, j) = 0.05 * d(rng);
        ep.P = A * A.transpose() + 1e-3 * Eigen::MatrixXd::Identity(np, np);
        ep.stash_s = kStash;
        for (int p = 0; p < np; ++p) {
            const Column& c = cols[static_cast<std::size_t>(p)];
            ep.p_of_key[gnss_test::testCarryKey(c.kind, c.sat, c.sig)] = p;
            ep.s_of_p.push_back(p == 0 ? -1 : p - 1);
            ep.route_p.push_back(p == 0 ? 2 : 0);
            ep.clk_p.push_back(c.kind == SharedParamKind::Clock);
            ep.cc_p.push_back(c.sat[0]);
            if (p == 0) continue;
            ep.p_of_s.push_back(p);
            ep.col_of_s.push_back(c.col);
        }
        const Eigen::Index nS = ep.nS();
        ep.q_s = Eigen::VectorXd::Constant(nS, 2e-3);
        ep.shat_s = Eigen::VectorXd::LinSpaced(nS, -1.0, 1.5);
        ep.pivot['G'] = {cols[2 * 18].col, 0.4};   // the pinned clock of GPS: a column outside the stash
        EXPECT_TRUE(couplingExactFactor(ep));
    }

    CouplingRowBuilder make() {
        CouplingRowBuilder cb{est, shc, 1e-4, 1e-4, 1e-4, /*tu=*/true, /*gauge=*/true, /*reinit=*/false, reinit, R};
        cb.cxu = &ep;
        return cb;
    }

    /// A carried column with a term on every shared column, seen at @p seen_s.
    LocalCarry carry(int seed, double seen_s) const {
        std::mt19937_64 rng(static_cast<unsigned>(seed));
        std::normal_distribution<double> d(0.0, 0.2);
        LocalCarry lc;
        lc.value_abs = 2.0 + 0.1 * seed;
        lc.var = 0.03;
        lc.last_seen_s = seen_s;
        for (std::size_t k = 0; k < cols.size(); ++k)
            lc.coupling.push_back(gnss_test::coupledShared(cols[k].kind, cols[k].sat, cols[k].sig, 0, 0, 'C', 0, d(rng),
                                                           0.1 * static_cast<double>(k), k == 36 ? 0.0 : 0.05));
        return lc;
    }
};

}  // namespace

TEST(CouplingExactRowsTogether, TheRowsOfABlockAreTheRowsOfTheScalarPath) {
    BorderFixture f;
    std::vector<LocalCarry> lc;
    for (int i = 0; i < 7; ++i) lc.push_back(f.carry(i + 1, i == 4 ? kStash - 30.0 : kStash));   // one harvested before
    lc[2].value_abs = std::numeric_limits<double>::quiet_NaN();                                   // one refused
    std::vector<LocalBlockCol> cols;
    for (int i = 0; i < 7; ++i)
        cols.push_back(LocalBlockCol{i, 0.1 * i, &lc[static_cast<std::size_t>(i)], 0.03 + 0.001 * i, 30.0, 1.0});
    CouplingRowBuilder cb = f.make();
    ASSERT_TRUE(cb.buildLocalBlock(cols));
    const PlBlockRaw blk = f.R.pl_blk;
    const StationAssembly counted = f.R;
    ASSERT_EQ(blk.rows.size(), 6u);
    ASSERT_EQ(blk.shared.cols(), 6);
    EXPECT_EQ(counted.pl_blk_col_refused, 1);

    f.R.cxu = CouplingExactCounters{};
    std::size_t k = 0;
    for (const LocalBlockCol& c : cols) {
        CouplingRowBuilder one = f.make();
        PendCplRow row;
        double sigma2 = 0.0;
        if (!one.scalarRowIngredients(c.col, c.x_lin, *c.lc, c.var_eff, c.gap, row, sigma2)) {
            EXPECT_EQ(c.col, 2);
            continue;
        }
        ASSERT_LT(k, blk.rows.size());
        const CplRowRaw& r = blk.rows[k];
        EXPECT_EQ(r.local_col, c.col);
        EXPECT_EQ(bitsOf(r.rhs), bitsOf(row.y)) << c.col;
        EXPECT_EQ(bitsOf(r.var_eff), bitsOf(sigma2)) << c.col;
        Eigen::VectorXd dense = Eigen::VectorXd::Zero(f.est.numShared());
        for (const auto& [col, m] : row.shared) dense(col) = m;
        EXPECT_EQ(bitsApart(blk.shared.col(static_cast<Eigen::Index>(k)), dense), 0) << c.col;
        EXPECT_GT((dense.array() != 0.0).count(), 30) << c.col;
        ++k;
    }
    EXPECT_EQ(k, 6u);
    // The same counts, whichever way the rows were built.
    EXPECT_EQ(counted.cxu.rows_exact, f.R.cxu.rows_exact);
    EXPECT_EQ(counted.cxu.rows_stale, 1);
    EXPECT_EQ(counted.cxu.terms_s, f.R.cxu.terms_s);
    EXPECT_EQ(counted.cxu.terms_pinned, f.R.cxu.terms_pinned);
    EXPECT_EQ(counted.cxu.terms_out_scalar, f.R.cxu.terms_out_scalar);
    EXPECT_EQ(counted.cxu.terms_emitted, f.R.cxu.terms_emitted);
    EXPECT_EQ(counted.cxu.gauge_held, f.R.cxu.gauge_held);
    EXPECT_EQ(counted.cxu.gauge_spread, f.R.cxu.gauge_spread);
    EXPECT_GT(counted.cxu.gauge_held, 0);
    EXPECT_GT(counted.cxu.gauge_spread, 0);
    EXPECT_EQ(bitsOf(counted.cxu.var_add_sum), bitsOf(f.R.cxu.var_add_sum));
    EXPECT_EQ(bitsOf(counted.cxu.shrink_abs_sum), bitsOf(f.R.cxu.shrink_abs_sum));
}

// The reference is formed from the carried terms alone, with an ordered map in place of the full row: a pinned term as
// harvested, a term outside the stash shrunk by its own walk, the update of the stashed ones, then the clock deficits
// (GPS onto its pinned clock, Galileo spread over its clocks in S).  Only the update itself is taken from the engine.
TEST(CouplingExactRowsTogether, TheEmittedSumsEqualAnOrderedMapToTheBit) {
    BorderFixture f;
    constexpr double kVar = 0.04, kGap = 30.0, kXlin = 0.3, kWalk = 1e-4 * kGap;
    std::vector<LocalCarry> lc;
    for (int i = 0; i < 6; ++i) lc.push_back(f.carry(40 + i, kStash));
    std::vector<LocalBlockCol> cols;
    for (int i = 0; i < 6; ++i)
        cols.push_back(LocalBlockCol{i, kXlin, &lc[static_cast<std::size_t>(i)], kVar, kGap, 1.0});
    CouplingRowBuilder cb = f.make();
    ASSERT_TRUE(cb.buildLocalBlock(cols));
    const PlBlockRaw& blk = f.R.pl_blk;
    ASSERT_EQ(blk.rows.size(), 6u);

    const std::size_t n_stashed = f.ep.s_of_p.size();
    for (std::size_t i = 0; i < lc.size(); ++i) {
        std::map<Eigen::Index, double> sums;
        std::map<char, double> outside;
        Terms stashed;
        double rhs = lc[i].value_abs - kXlin, walked = 0.0;
        for (std::size_t k = 0; k < f.cols.size(); ++k) {
            const CoupledShared& t = lc[i].coupling[k];
            if (k < n_stashed) {
                stashed.emplace_back(static_cast<int>(k), t.coeff);
                continue;
            }
            double m = t.coeff;
            if (t.p_prev > 0.0) {
                const double keep = t.p_prev / (t.p_prev + kWalk);
                walked += t.coeff * t.coeff * keep * kWalk;
                m = keep * t.coeff;
                if (t.kind == SharedParamKind::Clock) outside[f.cols[k].sat[0]] += t.coeff - m;
            }
            sums[f.cols[k].col] += m;
            rhs += m * t.s_prev;
        }
        const CouplingExactRow up = couplingExactRow(f.ep, stashed);
        ASSERT_TRUE(up.ok);
        for (Eigen::Index s = 0; s < f.ep.nS(); ++s) {
            sums[f.ep.col_of_s[static_cast<std::size_t>(s)]] += up.m_new(s);
            rhs += up.m_new(s) * f.ep.shat_s(s);
        }
        std::map<char, double> deficit = up.clk_deficit;
        for (const auto& [letter, d] : outside) deficit[letter] += d;
        ASSERT_EQ(deficit.size(), 2u);
        std::vector<Eigen::Index> galileo;
        for (Eigen::Index s = 0; s < f.ep.nS(); ++s) {
            const std::size_t p = static_cast<std::size_t>(f.ep.p_of_s[static_cast<std::size_t>(s)]);
            if (f.ep.clk_p[p] && f.ep.cc_p[p] == 'E') galileo.push_back(s);
        }
        const double share = deficit.at('E') / static_cast<double>(galileo.size());
        for (const Eigen::Index s : galileo) {
            sums[f.ep.col_of_s[static_cast<std::size_t>(s)]] += share;
            rhs += share * f.ep.shat_s(s);
        }
        sums[f.ep.pivot.at('G').first] += deficit.at('G');
        rhs += deficit.at('G') * f.ep.pivot.at('G').second;

        Eigen::VectorXd dense = Eigen::VectorXd::Zero(f.est.numShared());
        for (const auto& [c, m] : sums) dense(c) = m;
        EXPECT_EQ(bitsApart(blk.shared.col(static_cast<Eigen::Index>(i)), dense), 0) << "row " << i;
        EXPECT_EQ(bitsOf(blk.rows[i].rhs), bitsOf(rhs)) << "row " << i;
        EXPECT_EQ(bitsOf(blk.rows[i].var_eff), bitsOf(kVar + 0.0 + walked + up.var_add)) << "row " << i;
    }
}

TEST(CouplingExactRowsTogether, TheWhiteningWithColumnsLeftOutEqualsTheListForm) {
    std::mt19937_64 rng(31);
    std::normal_distribution<double> d(0.0, 1.0);
    constexpr Eigen::Index kRows = 7, kShared = 30, kLocal = 12;
    PlBlockRaw blk;
    Eigen::MatrixXd A(kRows, kRows + 2);
    for (Eigen::Index j = 0; j < A.cols(); ++j)
        for (Eigen::Index i = 0; i < A.rows(); ++i) A(i, j) = 0.1 * d(rng);
    blk.Sigma = A * A.transpose() + 1e-3 * Eigen::MatrixXd::Identity(kRows, kRows);
    blk.shared = Eigen::MatrixXd::Zero(kShared, kRows);
    std::vector<std::vector<std::pair<Eigen::Index, double>>> lists(static_cast<std::size_t>(kRows));
    for (Eigen::Index k = 0; k < kRows; ++k) {
        CplRowRaw r;
        r.local_col = (5 * k + 1) % kLocal;
        r.rhs = d(rng);
        blk.rows.push_back(r);
        for (Eigen::Index c = 0; c < kShared; ++c) {
            if (rng() % 4 == 0) continue;   // no term here
            const double m = 0.2 * d(rng);
            blk.shared(c, k) = m;
            lists[static_cast<std::size_t>(k)].emplace_back(c, m);
        }
    }
    const std::vector<std::set<Eigen::Index>> left_out = {
        {}, {blk.rows[2].local_col}, {blk.rows[0].local_col, blk.rows[6].local_col, 0}};
    for (const std::set<Eigen::Index>& skip : left_out)
        for (const Eigen::Index n_shared : {kShared, kShared + 4}) {
            Eigen::MatrixXd Hr, Hs;
            Eigen::VectorXd z;
            std::vector<Eigen::Index> kept;
            ASSERT_TRUE(whitenLocalBlock(blk, skip, kLocal, n_shared, Hr, Hs, z, kept));
            // The rows from their lists, whitened by the factor of the rows that stay.
            std::vector<Eigen::Index> stay;
            for (Eigen::Index k = 0; k < kRows; ++k)
                if (skip.count(blk.rows[static_cast<std::size_t>(k)].local_col) == 0) stay.push_back(k);
            ASSERT_EQ(kept, stay);
            const Eigen::Index m = static_cast<Eigen::Index>(stay.size());
            Eigen::MatrixXd S(m, m), Lr = Eigen::MatrixXd::Zero(m, kLocal), Ls = Eigen::MatrixXd::Zero(m, n_shared);
            Eigen::VectorXd y(m);
            for (Eigen::Index a = 0; a < m; ++a) {
                const Eigen::Index k = stay[static_cast<std::size_t>(a)];
                for (Eigen::Index b = 0; b < m; ++b) S(a, b) = blk.Sigma(k, stay[static_cast<std::size_t>(b)]);
                Lr(a, blk.rows[static_cast<std::size_t>(k)].local_col) = 1.0;
                for (const auto& [c, v] : lists[static_cast<std::size_t>(k)]) Ls(a, c) = v;
                y(a) = blk.rows[static_cast<std::size_t>(k)].rhs;
            }
            S = (0.5 * (S + S.transpose())).eval();
            const Eigen::LLT<Eigen::MatrixXd> f(S);
            Lr = f.matrixL().solve(Lr);
            Ls = f.matrixL().solve(Ls);
            y = f.matrixL().solve(y);
            ASSERT_EQ(Hs.rows(), m);
            ASSERT_EQ(Hs.cols(), n_shared);
            for (Eigen::Index c = 0; c < n_shared; ++c) EXPECT_EQ(bitsApart(Hs.col(c), Ls.col(c)), 0) << c;
            for (Eigen::Index c = 0; c < kLocal; ++c) EXPECT_EQ(bitsApart(Hr.col(c), Lr.col(c)), 0) << c;
            EXPECT_EQ(bitsApart(z, y), 0);
        }
    PlBlockRaw short_one = blk;   // a matrix that does not hold one column per row is refused
    short_one.shared.conservativeResize(Eigen::NoChange, kRows - 1);
    Eigen::MatrixXd Hr, Hs;
    Eigen::VectorXd z;
    std::vector<Eigen::Index> kept;
    EXPECT_FALSE(whitenLocalBlock(short_one, {}, kLocal, kShared, Hr, Hs, z, kept));
}
