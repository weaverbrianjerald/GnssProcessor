/**
 * @file test_ar_wl_rounding.cpp
 * @brief Unit tests for the wide-lane code admission by the rounding failure probability
 *        (@c estimation.ambiguity_resolution.wl_admit_rounding_test).
 *
 * Four layers.  The statistic (@ref wlRoundingFailureProbability) is checked against its
 * definition, with the boundary table of the card (sigma_w 0.06 to 0.25 against the levels
 * 1e-2, 1e-3, 1e-4) computed with the far neighbours kept.  The decision table
 * (@ref decideWlBranch with the rounding form) is checked row by row.  The resolver is driven
 * through resolveWlConstrained on a constructed state, as in tests/test_ar_wl_branch.cpp, for
 * the persistence (a cold start, a failing epoch, a change of integer), the plain float path
 * and the key off.  The key and its loader close the file.
 *
 * Suite names @c ArWlRoundingProbabilityTest, @c ArWlRoundingDecisionTest,
 * @c ArWlRoundingResolverTest and @c ArWlRoundingConfigTest are owned solely by this file.
 */

#include <gtest/gtest.h>

#include "common/Constants.hpp"
#include "config/GnssConfig.hpp"
#include "filter/AmbiguityResolver.hpp"
#include "filter/AmbiguityResolverSetup.hpp"
#include "filter/FixingGateForms.hpp"
#include "logging/LogManager.hpp"
#include "support/TestTempDir.hpp"

#include <spdlog/sinks/ostream_sink.h>
#include <spdlog/spdlog.h>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace GnssProcessor {

/// Test seam for the private pieces of the resolver (friend in AmbiguityResolver.hpp).
struct ArWlRoundingTestAccess {
    using Pair = AmbiguityResolver::DdPair;
    static AmbiguityResolution run(AmbiguityResolver& r, const std::vector<Pair>& pairs,
                                   const Eigen::VectorXd& x, const Eigen::MatrixXd& P,
                                   const std::vector<PppObservation>& obs) {
        return r.resolveWlConstrained(pairs, x, P, {}, obs);
    }
    static std::size_t codeRunCount(const AmbiguityResolver& r) { return r.wl_code_runs_.size(); }
};

} // namespace GnssProcessor

using namespace GnssProcessor;
namespace fs = std::filesystem;

namespace {

constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();

/// The definition, written out term by term: 1 - phi(d/s) / sum_k phi((k - d)/s), k = -kmax..kmax.
double pWrongByDefinition(double w, double s, int kmax) {
    const double d = w - std::round(w);
    double num = 0.0, den = 0.0;
    for (int k = -kmax; k <= kmax; ++k) {
        const double z = (static_cast<double>(k) - d) / s;
        const double phi = std::exp(-0.5 * z * z);
        den += phi;
        if (k == 0) num = phi;
    }
    return 1.0 - num / den;
}

} // namespace

// ---------------------------------------------------------------------------
// The statistic
// ---------------------------------------------------------------------------

TEST(ArWlRoundingProbabilityTest, AgreesWithTheDefinitionWhereTheDefinitionIsExactInDoubles) {
    for (const double s : { 0.18, 0.25, 0.30, 0.45, 0.60, 1.0 })
        for (const double d : { 0.0, 0.05, 0.2, 0.35, 0.49, -0.3 }) {
            const double ref = pWrongByDefinition(7.0 + d, s, 30);
            EXPECT_NEAR(wlRoundingFailureProbability(7.0 + d, s), ref, 1e-12 + 1e-9 * ref)
                << "sigma " << s << " d " << d;
        }
}

TEST(ArWlRoundingProbabilityTest, KeepsTheFarNeighboursWhereTheyMatter) {
    // At sigma_w 0.6 the integers two away carry posterior weight: dropping them changes P_wrong.
    const double s = 0.6, w = 2.45;
    const double full   = pWrongByDefinition(w, s, 30);
    const double near1  = pWrongByDefinition(w, s, 1);   // k = -1, 0, 1 only
    EXPECT_NEAR(wlRoundingFailureProbability(w, s), full, 1e-12);
    EXPECT_GT(std::abs(full - near1), 1e-3);
    // The k = 2 term for d >= 0 and the k = -1 term are both inside: removing either moves the value.
    const double d = w - std::round(w);
    const double t2 = std::exp(-(4.0 - 4.0 * d) / (2.0 * s * s));
    const double tm1 = std::exp(-(1.0 + 2.0 * d) / (2.0 * s * s));
    EXPECT_GT(t2 / (1.0 + t2), 1e-3);
    EXPECT_GT(tm1 / (1.0 + tm1), 1e-3);
}

TEST(ArWlRoundingProbabilityTest, IsExactForTinyValuesWhereOneMinusARatioWouldCancel) {
    // d = 0: P_wrong = 2 exp(-1/(2 s^2)) + ... ; at s 0.14 about 1.668e-11.
    EXPECT_NEAR(wlRoundingFailureProbability(3.0, 0.14) / 1.668e-11, 1.0, 1e-3);
    EXPECT_NEAR(wlRoundingFailureProbability(3.0, 0.18) / 3.971e-7, 1.0, 1e-3);
    EXPECT_NEAR(wlRoundingFailureProbability(3.0, 0.25) / 6.705e-4, 1.0, 1e-3);
    EXPECT_GT(wlRoundingFailureProbability(3.0, 0.06), 0.0);   // 9.6e-61, not flushed to zero
    EXPECT_NEAR(wlRoundingFailureProbability(3.0, 0.06) / 9.602e-61, 1.0, 1e-3);
    // The value the statement quotes: d 0.30 at s 0.14.
    EXPECT_NEAR(wlRoundingFailureProbability(3.30, 0.14) / 3.7018e-5, 1.0, 1e-3);
}

TEST(ArWlRoundingProbabilityTest, IsSymmetricInTheFractionAndPeriodicInTheInteger) {
    for (const double d : { 0.1, 0.27, 0.44 }) {
        EXPECT_DOUBLE_EQ(wlRoundingFailureProbability(5.0 + d, 0.14), wlRoundingFailureProbability(5.0 - d, 0.14));
        // The fractions of 5 + d and -12 + d differ in their last bits, so the comparison is relative.
        EXPECT_NEAR(wlRoundingFailureProbability(5.0 + d, 0.14), wlRoundingFailureProbability(-12.0 + d, 0.14),
                    1e-12 * wlRoundingFailureProbability(5.0 + d, 0.14));
    }
}

TEST(ArWlRoundingProbabilityTest, NothingIsClaimedForAFloatWithoutAUsableSigma) {
    EXPECT_EQ(wlRoundingFailureProbability(kNaN, 0.1), 1.0);
    EXPECT_EQ(wlRoundingFailureProbability(3.0, kNaN), 1.0);
    EXPECT_EQ(wlRoundingFailureProbability(3.0, 0.0), 1.0);
    EXPECT_EQ(wlRoundingFailureProbability(3.0, -0.1), 1.0);
    EXPECT_FALSE(wlCodeAdmitsByRounding(kNaN, 0.1, 1e-3));
    EXPECT_FALSE(wlCodeAdmitsByRounding(3.0, 0.0, 1e-3));
}

TEST(ArWlRoundingProbabilityTest, TheBoundaryTableOfTheCard) {
    // |d| at which P_wrong reaches the level, by sigma_w; -1 where even d = 0 exceeds it.
    // Computed with every neighbour within six sigma kept (the k = -1 and k = 2 terms included).
    struct Row { double sigma; double b2, b3, b4; };   // levels 1e-2, 1e-3, 1e-4
    const Row rows[] = {
        { 0.06, 0.483458, 0.475136, 0.466843 },
        { 0.10, 0.454049, 0.430932, 0.407898 },
        { 0.14, 0.409936, 0.364628, 0.319479 },
        { 0.18, 0.351118, 0.276221, 0.201588 },
        { 0.25, 0.212736, 0.059700, -1.0 },
    };
    for (const Row& r : rows) {
        const double levels[3] = { 1e-2, 1e-3, 1e-4 };
        const double bounds[3] = { r.b2, r.b3, r.b4 };
        for (int i = 0; i < 3; ++i) {
            if (bounds[i] < 0.0) {
                EXPECT_FALSE(wlCodeAdmitsByRounding(4.0, r.sigma, levels[i])) << r.sigma;
                continue;
            }
            EXPECT_TRUE(wlCodeAdmitsByRounding(4.0 + bounds[i] - 2e-6, r.sigma, levels[i]))
                << "sigma " << r.sigma << " level " << levels[i];
            EXPECT_FALSE(wlCodeAdmitsByRounding(4.0 + bounds[i] + 2e-6, r.sigma, levels[i]))
                << "sigma " << r.sigma << " level " << levels[i];
            EXPECT_FALSE(wlCodeAdmitsByRounding(4.0 - bounds[i] - 2e-6, r.sigma, levels[i]));
        }
    }
}

TEST(ArWlRoundingProbabilityTest, AdmitsWhereTheFixedRuleCannotAtTheMeasuredPrior) {
    // sigma_w 0.14 (a 0.12 m prior): the fixed rule needs |d| + 0.42 <= 0.40, never true.
    for (const double d : { 0.0, 0.1, 0.2, 0.3, 0.36 }) {
        EXPECT_GT(std::abs(d) + 3.0 * 0.14, 0.40);
        EXPECT_TRUE(wlCodeAdmitsByRounding(9.0 + d, 0.14, 1e-3)) << d;
    }
    EXPECT_FALSE(wlCodeAdmitsByRounding(9.37, 0.14, 1e-3));
}

// ---------------------------------------------------------------------------
// The decision table with the rounding form
// ---------------------------------------------------------------------------

namespace {
constexpr double kGapGps  = 0.4706;
constexpr double kWlMax   = 0.40;
constexpr double kSigmaN  = 0.01;
constexpr double kDecisive = 0.02;
constexpr double kNotDecisive = 0.30;
double wrap(double v) { return v - std::round(v); }

WlCodeForm roundingForm(double alpha = 1e-3) {
    WlCodeForm f;
    f.by_rounding    = true;
    f.rounding_alpha = alpha;
    return f;
}
} // namespace

TEST(ArWlRoundingDecisionTest, TheCodeAdmitsAFloatTheFixedRuleRefusesWhenRoundingIsSafe) {
    const WlBranchDecision dec = decideWlBranch(3.30, 0.14, kNotDecisive, wrap(kNotDecisive + kGapGps), kSigmaN,
                                                kGapGps, kWlMax, roundingForm());
    EXPECT_TRUE(dec.code_admits);
    EXPECT_FALSE(dec.cap_admits);
    EXPECT_EQ(dec.reason, WlBranchReason::Code);
    EXPECT_EQ(dec.integer, WlBranchChoice::W0);
    EXPECT_NEAR(dec.p_wrong / 3.7018e-5, 1.0, 1e-3);
}

TEST(ArWlRoundingDecisionTest, TheCodeRefusesBeyondTheLevelAndThePhaseRowsDecideAsBefore) {
    // d 0.40 at sigma 0.14: P_wrong about 6e-3 > 1e-3.
    const WlBranchDecision dec = decideWlBranch(3.40, 0.14, kDecisive, wrap(kDecisive + kGapGps), kSigmaN, kGapGps,
                                                kWlMax, roundingForm());
    EXPECT_FALSE(dec.code_admits);
    EXPECT_GT(dec.p_wrong, 1e-3);
    EXPECT_EQ(dec.reason, WlBranchReason::PhaseW0);
}

TEST(ArWlRoundingDecisionTest, ANeighbourTooCloseIsRefusedWithoutASecondCondition) {
    // d 0.49 at sigma 0.06: W1 is 0.51 away; P_wrong about 0.06 > 1e-3.  The phase decides neither.
    const WlBranchDecision dec = decideWlBranch(3.49, 0.06, kNotDecisive, wrap(kNotDecisive + kGapGps), kSigmaN,
                                                kGapGps, kWlMax, roundingForm());
    EXPECT_FALSE(dec.code_admits);
    EXPECT_FALSE(dec.w1_candidate);   // 1 - |d| = 0.51 > 3 sigma = 0.18
    EXPECT_EQ(dec.reason, WlBranchReason::Undecided);
}

TEST(ArWlRoundingDecisionTest, APhaseDecisiveForTheNeighbourStillContradictsTheCode) {
    // The code admits W0 = 3 at d 0.10; the phase is decisive for W1 = 4.
    const double r1 = kDecisive, r0 = wrap(r1 - kGapGps);
    const WlBranchDecision dec = decideWlBranch(3.10, 0.10, r0, r1, kSigmaN, kGapGps, kWlMax, roundingForm());
    EXPECT_TRUE(dec.code_admits);
    EXPECT_EQ(dec.reason, WlBranchReason::Contradiction);
    EXPECT_EQ(dec.integer, WlBranchChoice::None);
}

TEST(ArWlRoundingDecisionTest, TheRoundingFormOverridesTheSigmaForm) {
    WlCodeForm f = roundingForm();
    f.by_sigma = true;
    f.scale    = 100.0;   // the sigma form would refuse everything at this scale
    const WlBranchDecision dec = decideWlBranch(3.05, 0.05, kNotDecisive, wrap(kNotDecisive + kGapGps), kSigmaN,
                                                kGapGps, kWlMax, f);
    EXPECT_TRUE(dec.code_admits);
}

TEST(ArWlRoundingDecisionTest, WithoutTheFormTheProbabilityIsNotComputed) {
    const WlBranchDecision dec = decideWlBranch(3.30, 0.14, kNotDecisive, wrap(kNotDecisive + kGapGps), kSigmaN,
                                                kGapGps, kWlMax);
    EXPECT_TRUE(std::isnan(dec.p_wrong));
    EXPECT_FALSE(dec.code_admits);
}

// ---------------------------------------------------------------------------
// Through resolveWlConstrained
// ---------------------------------------------------------------------------

namespace {

struct Band {
    System      system;
    const char* sat_i;
    const char* sat_ref;
    const char* sig_hi;
    const char* sig_lo;
    double      f1;
    double      f2;
    double lam1() const { return Constants::SPEED_OF_LIGHT / f1; }
    double lam2() const { return Constants::SPEED_OF_LIGHT / f2; }
    double slope() const { return f2 / (f1 - f2); }
};

Band gpsL1L2() { return { System::GPS, "G13", "G12", "L1C", "L2W", 1575.42e6, 1227.60e6 }; }

std::vector<ArWlRoundingTestAccess::Pair> pairsOf(const Band& b) {
    return { { 0, 1, b.sat_i, b.sat_ref, b.sig_hi }, { 2, 3, b.sat_i, b.sat_ref, b.sig_lo } };
}

/// The state with float wide lane @p w whose iono-free N_1 float for @p w_target has the fraction @p frac_target.
Eigen::VectorXd stateFor(const Band& b, double w, long w_target, double frac_target) {
    const double n1 = 8.0 + frac_target - b.slope() * (w - static_cast<double>(w_target));
    const double n2 = n1 - w;
    Eigen::VectorXd x(4);
    x << n1 * b.lam1(), 0.0, n2 * b.lam2(), 0.0;
    return x;
}

Eigen::MatrixXd tightP() { return Eigen::MatrixXd::Identity(4, 4) * 1e-8; }

/// Adds variance that raises sigma_w to @p sigma_w_cyc and leaves the iono-free row alone.
void widenWidelaneOnly(Eigen::MatrixXd& P, const Band& b, double sigma_w_cyc) {
    const double c  = Constants::SPEED_OF_LIGHT;
    const double t1 = b.f1 * b.f1 / ((b.f1 - b.f2) * c);
    const double t2 = -(b.f2 * b.f2) / ((b.f1 - b.f2) * c);
    const double u1 = -t2, u2 = t1;
    const double along_w = u1 / b.lam1() - u2 / b.lam2();
    Eigen::Vector4d u(u1, 0.0, u2, 0.0);
    const double s = sigma_w_cyc / std::abs(along_w);
    P += s * s * u * u.transpose();
}

AmbiguityResolverConfig roundingConfig(bool rounding, bool branch_check = true) {
    AmbiguityResolverConfig c;
    c.ar_mode                = 3;
    c.wl_from_float          = true;
    c.nl_iono_free_row       = true;
    c.wl_branch_check        = branch_check;
    c.wl_branch_persist_s    = 120.0;
    c.wl_max_frac            = kWlMax;
    c.ratio_upper_bound      = 1e30;
    c.min_success_rate       = 0.999;   // wl_rounding_alpha keeps its default, the level 1e-3
    c.hold_release_cyc       = 1.0;
    c.wl_admit_rounding_test = rounding;
    return c;
}

std::vector<PppObservation> obsOf(const Band& b, double tow) {
    PppObservation o;
    o.satellite = b.sat_i;
    o.system    = b.system;
    o.time.tow  = tow;
    return { o };
}

struct Fixture {
    LogManager        log;
    std::ostringstream text;
    std::unique_ptr<AmbiguityResolver> resolver;
    Band band;

    Fixture(const AmbiguityResolverConfig& cfg, const Band& b, const std::string& tag) : band(b) {
        const fs::path dir = gnss_test::tempDir() / ("ar_wl_rounding_" + tag);
        std::error_code ec;
        fs::remove_all(dir, ec);
        fs::create_directories(dir, ec);
        spdlog::drop("ambiguity_resolver");
        log.initialize(dir, LogLevel::Info);
        log.getLogger("ambiguity_resolver")->sinks().push_back(
            std::make_shared<spdlog::sinks::ostream_sink_mt>(text));
        resolver = std::make_unique<AmbiguityResolver>(cfg, log);
    }
    ~Fixture() { spdlog::drop("ambiguity_resolver"); }

    void run(const Eigen::VectorXd& x, const Eigen::MatrixXd& P, double tow) {
        text.str("");
        ArWlRoundingTestAccess::run(*resolver, pairsOf(band), x, P, obsOf(band, tow));
        log.getLogger("ambiguity_resolver")->flush();
    }
    std::string logText() { return text.str(); }
    bool wlAdmitted() { return logText().find("admitted=1") != std::string::npos; }
};

/// sigma_w 0.14, the phase decisive for neither integer: only the code can admit.
Eigen::MatrixXd pAt014(const Band& b) {
    Eigen::MatrixXd P = tightP();
    widenWidelaneOnly(P, b, 0.14);
    return P;
}

} // namespace

TEST(ArWlRoundingResolverTest, AColdStartIsAdmittedOnlyAfterTheRunHasHeldThePersistenceTime) {
    Fixture f(roundingConfig(true), gpsL1L2(), "cold");
    const Eigen::MatrixXd P = pAt014(f.band);
    const Eigen::VectorXd x = stateFor(f.band, 3.10, 3, kNotDecisive);
    for (const double t : { 1000.0, 1030.0, 1060.0, 1090.0 }) {
        f.run(x, P, t);
        EXPECT_FALSE(f.wlAdmitted()) << t << f.logText();
        EXPECT_NE(f.logText().find("reason=waiting"), std::string::npos) << f.logText();
        EXPECT_NE(f.logText().find("code=admit cap=refuse"), std::string::npos) << f.logText();
    }
    f.run(x, P, 1120.0);
    EXPECT_TRUE(f.wlAdmitted()) << f.logText();
    EXPECT_NE(f.logText().find("run=120.0 ripe=1 decision=w0 reason=code"), std::string::npos) << f.logText();
    const WlRoundingCounters& c = f.resolver->wlRoundingCounters();
    EXPECT_EQ(c.tested, 5);
    EXPECT_EQ(c.passed, 5);
    EXPECT_EQ(c.waiting, 4);
    EXPECT_EQ(c.admitted, 1);
    EXPECT_EQ(c.admitted_cap_refuses, 1);
}

TEST(ArWlRoundingResolverTest, AWideColdFloatNeverPasses) {
    Fixture f(roundingConfig(true), gpsL1L2(), "wide");
    Eigen::MatrixXd P = tightP();
    widenWidelaneOnly(P, f.band, 0.30);   // P_wrong at d = 0 is 7.7e-3
    for (double t = 1000.0; t <= 1300.0; t += 30.0) {
        f.run(stateFor(f.band, 3.0, 3, kNotDecisive), P, t);
        EXPECT_FALSE(f.wlAdmitted());
    }
    EXPECT_EQ(f.resolver->wlRoundingCounters().passed, 0);
    EXPECT_EQ(ArWlRoundingTestAccess::codeRunCount(*f.resolver), 0u);
}

TEST(ArWlRoundingResolverTest, AFailingEpochRestartsTheRun) {
    Fixture f(roundingConfig(true), gpsL1L2(), "fail");
    const Eigen::MatrixXd P = pAt014(f.band);
    const Eigen::VectorXd good = stateFor(f.band, 3.10, 3, kNotDecisive);
    const Eigen::VectorXd bad  = stateFor(f.band, 3.42, 3, kNotDecisive);   // P_wrong > 1e-3 at sigma 0.14
    f.run(good, P, 1000.0);
    f.run(good, P, 1030.0);
    f.run(bad, P, 1060.0);
    EXPECT_EQ(ArWlRoundingTestAccess::codeRunCount(*f.resolver), 0u);
    f.run(good, P, 1090.0);
    f.run(good, P, 1120.0);   // would have been ripe without the failing epoch
    EXPECT_FALSE(f.wlAdmitted()) << f.logText();
    f.run(good, P, 1210.0);
    EXPECT_TRUE(f.wlAdmitted()) << f.logText();
}

TEST(ArWlRoundingResolverTest, AChangeOfIntegerRestartsTheRun) {
    Fixture f(roundingConfig(true), gpsL1L2(), "integer");
    Eigen::MatrixXd P = tightP();
    widenWidelaneOnly(P, f.band, 0.06);
    f.run(stateFor(f.band, 3.45, 3, kNotDecisive), P, 1000.0);   // W0 = 3, passes (boundary 0.475)
    f.run(stateFor(f.band, 3.45, 3, kNotDecisive), P, 1060.0);
    // W0 = 4 (d < 0, so W1 = 3): a phase fraction of -0.25 leaves the phase decisive for neither.
    f.run(stateFor(f.band, 3.55, 4, -0.25), P, 1120.0);   // passes: a new run
    EXPECT_FALSE(f.wlAdmitted()) << f.logText();
    EXPECT_NE(f.logText().find("run=0.0 ripe=0"), std::string::npos) << f.logText();
    f.run(stateFor(f.band, 3.55, 4, -0.25), P, 1240.0);
    EXPECT_TRUE(f.wlAdmitted()) << f.logText();
}

TEST(ArWlRoundingResolverTest, ThePlainFloatPathUsesTheSameTestAndPersistence) {
    Fixture f(roundingConfig(true, false), gpsL1L2(), "plain");
    const Eigen::MatrixXd P = pAt014(f.band);
    const Eigen::VectorXd x = stateFor(f.band, 3.10, 3, kNotDecisive);
    f.run(x, P, 1000.0);
    EXPECT_FALSE(f.wlAdmitted());
    EXPECT_NE(f.logText().find("reason=plain"), std::string::npos) << f.logText();
    // A pair not evaluated in between does not break the run while the gap is within the
    // persistence time (the convention of the phase's run, stepWlBranchPersistence).
    f.run(x, P, 1120.0);
    EXPECT_TRUE(f.wlAdmitted()) << f.logText();
    EXPECT_EQ(f.resolver->wlRoundingCounters().admitted_cap_refuses, 1);
}

TEST(ArWlRoundingResolverTest, AGapLongerThanThePersistenceTimeRestartsTheRun) {
    Fixture f(roundingConfig(true, false), gpsL1L2(), "gap");
    const Eigen::MatrixXd P = pAt014(f.band);
    const Eigen::VectorXd x = stateFor(f.band, 3.10, 3, kNotDecisive);
    f.run(x, P, 1000.0);
    f.run(x, P, 1121.0);
    EXPECT_FALSE(f.wlAdmitted()) << f.logText();
    EXPECT_NE(f.logText().find("run=0.0 ripe=0"), std::string::npos) << f.logText();
    f.run(x, P, 1241.0);
    EXPECT_TRUE(f.wlAdmitted()) << f.logText();
}

TEST(ArWlRoundingResolverTest, KeyOffWritesNothingAndKeepsTheFixedRule) {
    Fixture f(roundingConfig(false), gpsL1L2(), "off");
    const Eigen::MatrixXd P = pAt014(f.band);
    const Eigen::VectorXd x = stateFor(f.band, 3.10, 3, kNotDecisive);
    for (double t = 1000.0; t <= 1300.0; t += 30.0) {
        f.run(x, P, t);
        EXPECT_FALSE(f.wlAdmitted());
        EXPECT_EQ(f.logText().find("WLROUND"), std::string::npos);
    }
    EXPECT_FALSE(f.resolver->wlRoundingActive());
    EXPECT_EQ(f.resolver->wlRoundingCounters().tested, 0);
    EXPECT_EQ(ArWlRoundingTestAccess::codeRunCount(*f.resolver), 0u);
}

// ---------------------------------------------------------------------------
// The key
// ---------------------------------------------------------------------------

namespace {

struct Loaded {
    GnssConfig  cfg;
    std::string log_text;
    bool        ok{ false };
};

Loaded loadWithLog(const std::string& ar_body, const std::string& tag) {
    Loaded out;
    const fs::path dir = gnss_test::tempDir() / ("ar_wl_rounding_cfg_" + tag);
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir, ec);
    LogManager log;
    spdlog::drop("gnss_config");
    log.initialize(dir, LogLevel::Info);
    std::ostringstream text;
    log.getLogger("gnss_config")->sinks().push_back(
        std::make_shared<spdlog::sinks::ostream_sink_mt>(text));
    const fs::path file = dir / "config.json";
    {
        std::ofstream f(file);
        f << R"({ "processing": { "mode": "ppp-rtk", "active_systems": ["GPS"] },
                  "estimation": { "ambiguity_resolution": { )" << ar_body << R"( } } })";
    }
    out.ok = out.cfg.loadFromJson(file, log);
    log.getLogger("gnss_config")->flush();
    out.log_text = text.str();
    spdlog::drop("gnss_config");
    return out;
}

} // namespace

TEST(ArWlRoundingConfigTest, TheDefaultIsOffInTheStructTheConfigAndTheLoadedFile) {
    EXPECT_FALSE(AmbiguityResolverConfig{}.wl_admit_rounding_test);
    EXPECT_FALSE(GnssConfig{}.getArWlAdmitRoundingTest());
    const Loaded l = loadWithLog(R"("mode": 3)", "default");
    ASSERT_TRUE(l.ok);
    EXPECT_FALSE(l.cfg.getArWlAdmitRoundingTest());
    EXPECT_FALSE(makeAmbiguityResolverConfig(l.cfg).wl_admit_rounding_test);
    EXPECT_EQ(l.log_text.find("wl_admit_rounding_test"), std::string::npos) << l.log_text;
}

TEST(ArWlRoundingConfigTest, TheKeyReachesTheResolverAndTheLoaderStatesTheLevel) {
    const Loaded l = loadWithLog(R"("mode": 3, "wl_admit_rounding_test": true, "min_success_rate": 0.999)", "on");
    ASSERT_TRUE(l.ok);
    EXPECT_TRUE(l.cfg.getArWlAdmitRoundingTest());
    EXPECT_TRUE(makeAmbiguityResolverConfig(l.cfg).wl_admit_rounding_test);
    EXPECT_NE(l.log_text.find("level 1.0e-03 (1 - min_success_rate), held 120 s"), std::string::npos) << l.log_text;
}

TEST(ArWlRoundingConfigTest, ALevelOutsideTheUnitIntervalIsReported) {
    const Loaded l = loadWithLog(R"("mode": 3, "wl_admit_rounding_test": true, "min_success_rate": 1.0)", "bad");
    ASSERT_TRUE(l.ok);
    EXPECT_NE(l.log_text.find("admits no wide lane alone"), std::string::npos) << l.log_text;
}
