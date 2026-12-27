/**
 * @file test_innovation_iterate.cpp
 * @brief The identification's iteration (key estimation.innovation_identification_iterate): the separability of
 *        the two leading candidates (the largest canonical correlation of their slip columns and the
 *        misidentification probability against the identification's rate), the step an identity calls for, the
 *        bound on the phase rows, and the two-slip sequence (act on the first, test again without its rows, name
 *        the second) for two non-pivot satellites, for the pivot and another, and for +1 and -1 cycles.
 */

#include <gtest/gtest.h>

#include "filter/AmbiguityResolverStages.hpp"
#include "filter/InnovationIdentification.hpp"

#include <cmath>
#include <set>
#include <string>
#include <tuple>
#include <vector>

using namespace GnssProcessor;

namespace {

constexpr double kL1 = 0.190293672798;
constexpr double kL2 = 0.244210213425;

/// One epoch of rows "s-G12" (s in G05..G25) on C1C, L1C and L2W, independent with sd 0.3 m (code) and 3 mm
/// (phase), -1 / 0 / +1 mm of noise; slips [m] per satellite and carrier; satellites in @p out are left out (their
/// rows excluded, as after a reset).
struct Slip { std::string sat; double l1{ 0.0 }; double l2{ 0.0 }; };

InnovationIdentity identify(const std::vector<Slip>& slips, const std::set<std::string>& out = {}) {
    const std::vector<std::string> sats = { "G05", "G06", "G09", "G19", "G24", "G25" };
    double piv1 = 0.0, piv2 = 0.0;
    for (const Slip& s : slips)
        if (s.sat == "G12") { piv1 = s.l1; piv2 = s.l2; }
    std::vector<std::string> ids, sigs;
    std::vector<double> v, inv;
    int k = 0;
    for (const auto& s : sats) {
        const double noise = 0.001 * ((k % 3) - 1);
        ++k;
        if (out.count(s)) continue;
        double a1 = 0.0, a2 = 0.0;
        for (const Slip& sl : slips)
            if (sl.sat == s) { a1 = sl.l1; a2 = sl.l2; }
        for (const auto& [sig, val, sd] : { std::tuple<const char*, double, double>{ "C1C", 0.1 * ((k % 3) - 1), 0.3 },
                                            { "L1C", noise + a1 - piv1, 0.003 },
                                            { "L2W", -noise + a2 - piv2, 0.003 } }) {
            ids.push_back(s + "-G12");
            sigs.push_back(sig);
            v.push_back(val);
            inv.push_back(1.0 / (sd * sd));
        }
    }
    const Eigen::VectorXd vv = Eigen::Map<Eigen::VectorXd>(v.data(), static_cast<Eigen::Index>(v.size()));
    const Eigen::VectorXd ii = Eigen::Map<Eigen::VectorXd>(inv.data(), static_cast<Eigen::Index>(inv.size()));
    return identifySlippedSatellite(ids, sigs, vv, ii.asDiagonal());
}

/// Eight undifferenced L1C rows G01..G08, sd 3 mm, with correlation @p r between the rows of G01 and G02 and
/// innovations (v1, v2) on them (the others -1 / 0 / +1 mm).
InnovationIdentity identifyCorrelated(double r, double v1, double v2) {
    constexpr int n = 8;
    constexpr double s2 = 0.003 * 0.003;
    std::vector<std::string> ids, sigs;
    Eigen::VectorXd v(n);
    for (int i = 0; i < n; ++i) {
        ids.push_back("G0" + std::to_string(i + 1));
        sigs.push_back("L1C");
        v(i) = i < 2 ? 0.0 : 0.001 * (((i - 2) % 3) - 1);
    }
    v(0) = v1;
    v(1) = v2;
    Eigen::MatrixXd S = Eigen::MatrixXd::Identity(n, n) * s2;
    S(0, 1) = S(1, 0) = r * s2;
    return identifySlippedSatellite(ids, sigs, v, S.inverse());
}

double normalCdf(double x) { return 0.5 * std::erfc(-x / std::sqrt(2.0)); }

} // namespace

// The canonical correlation: 0 for disjoint rows in a diagonal metric, 1 for the same column, r for two single
// rows whose noise correlates by r, 1/sqrt(k) for a column against the sum of it and k-1 orthogonal ones.
TEST(InnovationIterate, CanonicalCorrelationKnownValues) {
    const Eigen::MatrixXd I4 = Eigen::MatrixXd::Identity(4, 4);
    Eigen::MatrixXd e1 = Eigen::MatrixXd::Zero(4, 1), e2 = Eigen::MatrixXd::Zero(4, 1), sum = Eigen::MatrixXd::Zero(4, 1);
    e1(0, 0) = 1.0;
    e2(1, 0) = 1.0;
    sum(0, 0) = sum(1, 0) = sum(2, 0) = 1.0;
    EXPECT_NEAR(largestCanonicalCorrelation(e1, e2, I4), 0.0, 1e-12);
    EXPECT_NEAR(largestCanonicalCorrelation(e1, e1, I4), 1.0, 1e-12);
    EXPECT_NEAR(largestCanonicalCorrelation(e1, sum, I4), 1.0 / std::sqrt(3.0), 1e-12);
    for (double r : { 0.3, 0.9, 0.99 }) {
        Eigen::MatrixXd S = Eigen::MatrixXd::Identity(4, 4);
        S(0, 1) = S(1, 0) = r;
        EXPECT_NEAR(largestCanonicalCorrelation(e1, e2, S.inverse()), r, 1e-9) << r;
    }
    // Two columns each: the worst direction is taken.
    Eigen::MatrixXd A = Eigen::MatrixXd::Zero(4, 2), B = Eigen::MatrixXd::Zero(4, 2);
    A(0, 0) = 1.0; A(1, 1) = 1.0;
    B(1, 0) = 1.0; B(2, 1) = 1.0;
    EXPECT_NEAR(largestCanonicalCorrelation(A, B, I4), 1.0, 1e-12);   // they share row 1
}

// The step: Quiet without an identity or under the point; Act when clear; with a significant runner-up, Act when
// the misidentification probability is at most the rate, NotSeparable otherwise.  No ratio of two T values enters.
TEST(InnovationIterate, StepDecision) {
    InnovationIdentity id;
    EXPECT_EQ(decideIdentityStep(id), IdentityStep::Quiet);
    id.valid = true;
    id.stat = 10.0;
    id.crit = 14.7;
    EXPECT_EQ(decideIdentityStep(id), IdentityStep::Quiet);
    id.stat = 600.0;
    id.clear = true;
    id.misident_prob = 0.5;   // ignored when clear: a clear identity acts as without the key
    EXPECT_EQ(decideIdentityStep(id), IdentityStep::Act);
    id.clear = false;
    id.runner_up_conditional = 177.8;
    id.runner_up_crit = 14.7;
    id.misident_prob = 4.1e-2;
    EXPECT_EQ(decideIdentityStep(id), IdentityStep::NotSeparable);
    id.misident_prob = kInnovationIdentificationAlpha;
    EXPECT_EQ(decideIdentityStep(id), IdentityStep::Act);
    id.misident_prob = 2e-4;
    EXPECT_EQ(decideIdentityStep(id), IdentityStep::Act);
}

// The bound 2 (c + q) <= m.
TEST(InnovationIterate, BoundOnPhaseRows) {
    EXPECT_TRUE(iterationBoundAllows(0, 2, 12));
    EXPECT_TRUE(iterationBoundAllows(4, 2, 12));
    EXPECT_FALSE(iterationBoundAllows(6, 2, 12));
    EXPECT_TRUE(iterationBoundAllows(2, 2, 8));
    EXPECT_FALSE(iterationBoundAllows(2, 2, 7));
}

// Two candidates whose noise correlates at 0.99: both significant, not separable (p_mis 4e-2); at 0.95 with a
// smaller second, separable (p_mis 2e-4); independent rows: rho 0.  p_mis follows its formula from T_A and rho.
TEST(InnovationIterate, SeparabilityFromCorrelatedRows) {
    const InnovationIdentity a = identifyCorrelated(0.99, 0.05, 0.04);
    ASSERT_TRUE(a.valid);
    EXPECT_EQ(a.sat, "G01");
    EXPECT_FALSE(a.clear);
    EXPECT_EQ(a.runner_up, "G02");
    EXPECT_GT(a.runner_up_conditional, a.runner_up_crit);
    EXPECT_NEAR(a.runner_up_corr, 0.99, 1e-6);
    EXPECT_NEAR(a.misident_prob, normalCdf(-std::sqrt(a.stat) * std::sqrt((1.0 - a.runner_up_corr) / 2.0)), 1e-12);
    EXPECT_GT(a.misident_prob, 1e-2);
    EXPECT_EQ(decideIdentityStep(a), IdentityStep::NotSeparable);
    EXPECT_EQ(a.phase_rows, 8);

    const InnovationIdentity b = identifyCorrelated(0.95, 0.04, 0.02);
    ASSERT_TRUE(b.valid);
    EXPECT_FALSE(b.clear);
    EXPECT_EQ(b.runner_up, "G02");
    EXPECT_NEAR(b.runner_up_corr, 0.95, 1e-6);
    EXPECT_LT(b.misident_prob, kInnovationIdentificationAlpha);
    EXPECT_EQ(decideIdentityStep(b), IdentityStep::Act);

    const InnovationIdentity c = identifyCorrelated(0.0, 0.06, 0.03);
    EXPECT_FALSE(c.clear);
    EXPECT_NEAR(c.runner_up_corr, 0.0, 1e-9);
    EXPECT_EQ(decideIdentityStep(c), IdentityStep::Act);
}

// Two slipped non-pivot satellites at one epoch, for +1/-1 cycles and L1C/L2W: the first identity names the larger
// slip with the other significant given it and separable; with the first satellite's rows out, the second identity
// names the other one clear; with both out, nothing is significant.
TEST(InnovationIterate, TwoSlipsActFirstThenNameSecond) {
    struct Case { Slip a; Slip b; };
    const std::vector<Case> cases = {
        { { "G05", kL1, 0.0 }, { "G24", 0.0, -kL2 } },          // L1C on one, L2W on the other, +1 and -1
        { { "G06", 2.0 * kL1, 2.0 * kL2 }, { "G19", -kL1, -kL2 } },   // both carriers, +2 and -1
        { { "G25", -kL1, 0.0 }, { "G09", kL1, 0.0 } },          // -1 and +1 on L1C
    };
    for (const Case& cs : cases) {
        const InnovationIdentity first = identify({ cs.a, cs.b });
        ASSERT_TRUE(first.valid);
        EXPECT_GT(first.stat, first.crit);
        const std::string named = first.sat;
        ASSERT_TRUE(named == cs.a.sat || named == cs.b.sat) << named;
        const std::string other = named == cs.a.sat ? cs.b.sat : cs.a.sat;
        EXPECT_FALSE(first.clear) << named;
        EXPECT_EQ(first.runner_up, other);
        EXPECT_EQ(decideIdentityStep(first), IdentityStep::Act) << "p_mis " << first.misident_prob;
        EXPECT_TRUE(iterationBoundAllows(0, first.q, first.phase_rows));

        const InnovationIdentity second = identify({ cs.a, cs.b }, { named });
        ASSERT_TRUE(second.valid);
        EXPECT_EQ(second.sat, other);
        EXPECT_TRUE(second.clear);
        EXPECT_EQ(decideIdentityStep(second), IdentityStep::Act);
        EXPECT_TRUE(iterationBoundAllows(first.q, second.q, first.phase_rows));

        const InnovationIdentity third = identify({ cs.a, cs.b }, { named, other });
        EXPECT_EQ(decideIdentityStep(third), IdentityStep::Quiet) << third.sat << " T " << third.stat;
    }
}

// The pivot and another satellite slipped at one epoch: the pivot is named first (its slip is in every row), the
// other is significant given it and separable (pivot column against one satellite's rows: rho 1/sqrt(6) per
// carrier in this metric).
TEST(InnovationIterate, PivotAndAnother) {
    const InnovationIdentity first = identify({ { "G12", kL1, 0.0 }, { "G24", 0.0, kL2 } });
    ASSERT_TRUE(first.valid);
    EXPECT_EQ(first.sat, "G12");
    EXPECT_FALSE(first.clear);
    EXPECT_EQ(first.runner_up, "G24");
    EXPECT_NEAR(first.runner_up_corr, 1.0 / std::sqrt(6.0), 1e-9);
    EXPECT_EQ(decideIdentityStep(first), IdentityStep::Act);
}

// A single slip: clear, so the step is Act whatever the runner-up's correlation (the single-slip cases run as
// without the key).
TEST(InnovationIterate, SingleSlipStaysClear) {
    for (const Slip& s : { Slip{ "G05", kL1, 0.0 }, Slip{ "G24", 0.0, -kL2 }, Slip{ "G12", kL1, kL2 } }) {
        const InnovationIdentity id = identify({ s });
        ASSERT_TRUE(id.valid);
        EXPECT_EQ(id.sat, s.sat);
        EXPECT_TRUE(id.clear) << s.sat;
        EXPECT_EQ(decideIdentityStep(id), IdentityStep::Act);
    }
    EXPECT_EQ(decideIdentityStep(identify({})), IdentityStep::Quiet);
}

// Three slips at one epoch: with the first in the model, the other two are the runner-up and the third candidate,
// both over their points; the default-log line names all three with their statistics.
TEST(InnovationIterate, ThirdCandidateInTheLine) {
    const InnovationIdentity id =
        identify({ { "G05", 3.0 * kL1, 3.0 * kL2 }, { "G19", 2.0 * kL1, 0.0 }, { "G25", 0.0, -kL2 } });
    ASSERT_TRUE(id.valid);
    const std::set<std::string> slipped = { "G05", "G19", "G25" };
    EXPECT_TRUE(slipped.count(id.sat)) << id.sat;
    EXPECT_TRUE(slipped.count(id.runner_up)) << id.runner_up;
    EXPECT_TRUE(slipped.count(id.third)) << id.third;
    EXPECT_NE(id.runner_up, id.third);
    EXPECT_GT(id.third_conditional, id.third_crit);
    EXPECT_GE(id.runner_up_conditional / id.runner_up_crit, id.third_conditional / id.third_crit);
    const std::string line = identityDefaultLogLine(id, 2);
    EXPECT_NE(line.find("step 2: " + id.sat), std::string::npos) << line;
    EXPECT_NE(line.find("runner-up " + id.runner_up), std::string::npos) << line;
    EXPECT_NE(line.find("third " + id.third), std::string::npos) << line;
    EXPECT_NE(identityDefaultLogLine(InnovationIdentity{}, 1).find("no phase hypothesis"), std::string::npos);
}

// The held guard reads held from the ambiguity's pairs: a field hold keeps its own variance at the receiver-wide
// 3.6e-4 m2 while its difference with the pair's other end sits at the hold variance (1e-7 m2); a float ambiguity
// with the same own variance has no such partner.  The own variance alone never reads a field hold as held.
TEST(InnovationIterate, HeldReadFromPairs) {
    const double hold = 1e-7, own = 3.6e-4;
    const double cov_held = own - 0.5 * hold;              // difference variance own + own - 2 cov = hold
    EXPECT_TRUE(isHeldByAnyPair(own, { { own, 0.0 }, { own, cov_held } }, hold));
    EXPECT_FALSE(isHeldByAnyPair(own, { { own, 0.0 }, { own, own - 0.5 * 2.4e-4 } }, hold));   // float pair 2.4e-4
    EXPECT_FALSE(isHeldByAnyPair(own, {}, hold));
    EXPECT_FALSE(isHeldDdVariance(own, hold));
    EXPECT_FALSE(isHeldByAnyPair(own, { { own, cov_held } }, 0.0));   // no hold variance: never held
}
