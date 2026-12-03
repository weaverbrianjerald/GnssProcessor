/**
 * @file test_iono_row_error_wiring.cpp
 * @brief Unit tests of the plane rows' error state in the consumer (@c network.closed_loop.iono_file_error_state,
 *        card IOG step 2): the state family, the rows that carry it, the owner's call of the model, the residuals the
 *        plane fit hands to it, and the run-end line.
 *
 * The cases:
 *   - the family's table row (label "IOERR:", no snapshot tag, no Q rule, born by the caller);
 *   - StateManager: a birth at value 0 and the given variance; one Gauss-Markov step scales the value, the
 *     covariance row and column by phi and adds q; a re-birth drops the old state's correlations; a prune keeps the
 *     listed satellites and the indices stay consistent;
 *   - the row system with error columns: +1 on e_s, -1 on e_r (none for the plane reference), the residual less the
 *     error states, the floor covariance; without them the system is unchanged;
 *   - the plane fit's residuals: one per site of each valid correction, summing to zero, their sum of squares over nu
 *     the correction's spread squared;
 *   - the owner: every satellite of the rows but the plane reference gets a step; the first epoch's rows are applied;
 *     at the next epoch, with no correlation time yet, the rows after a pass's first are withheld (no rows, no row
 *     count); the run-end line carries the expected counts and the error state's line; off, no step.
 *
 * Suite @c IonoRowErrorWiring is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "filter/StateFamily.hpp"
#include "filter/StateManager.hpp"
#include "logging/LogManager.hpp"
#include "realtime/NetworkIonoConstraint.hpp"
#include "realtime/NetworkIonoSameEpoch.hpp"
#include "support/TestTempDir.hpp"

#include <Eigen/Dense>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <string>
#include <vector>

using namespace GnssProcessor;
namespace fs = std::filesystem;

namespace {

NetworkIonoLink link(double iono) {
    NetworkIonoLink l;
    l.iono_m = iono;
    l.elevation_deg = 45.0;
    l.integer = true;
    return l;
}

/// The fixed plane epoch of the NetworkIonoSameEpoch suite (eight receivers, two of them one site, five satellites).
struct PlaneEpoch {
    std::vector<std::string> rx = { "R1", "R1b", "R2", "R3", "R4", "R5", "R6", "R7" };
    IonoFileOffsets off = { { "R1", { 150.0, 40.0 } },  { "R1b", { 150.3, 40.2 } }, { "R2", { -120.0, 160.0 } },
                            { "R3", { -60.0, -200.0 } }, { "R4", { 220.0, -150.0 } }, { "R5", { 10.0, 260.0 } },
                            { "R6", { -250.0, -40.0 } }, { "R7", { 80.0, -290.0 } } };
    std::vector<IonoFileUserSat> sats = { { "G01", 70.0 }, { "G02", 55.0 }, { "G03", 45.0 }, { "G04", 38.0 },
                                          { "G05", 33.0 } };
    NetworkIonoEpoch epoch;

    PlaneEpoch() {
        const std::map<std::string, std::array<double, 4>> field = {
            { "G01", { 3.0, 0.004, -0.002, 0.5 } },  { "G02", { 2.2, -0.003, 0.001, -1.0 } },
            { "G03", { 4.1, 0.001, 0.003, 2.0 } },   { "G04", { 5.0, 0.006, -0.004, -0.7 } },
            { "G05", { 6.3, -0.002, -0.005, 1.3 } } };
        const std::map<std::string, double> term = { { "R1", 0.31 }, { "R1b", -0.42 }, { "R2", 1.05 },
                                                     { "R3", -0.77 }, { "R4", 0.12 },  { "R5", 0.66 },
                                                     { "R6", -0.25 }, { "R7", 0.48 } };
        for (std::size_t k = 0; k < rx.size(); ++k) {
            const double e = off.at(rx[k])[0], n = off.at(rx[k])[1];
            for (const auto& [sat, f] : field) {
                const double noise = 0.004 * std::sin(1.7 * static_cast<double>(k) + 0.3 * 3.0 + sat[2]);
                epoch[rx[k]][sat] = link(term.at(rx[k]) + f[0] + f[1] * e + f[2] * n + f[3] * e * n * 1e-7 + noise);
            }
        }
    }

    IonoFileSettings settings(bool error_state) const {
        IonoFileSettings s;
        s.combine = IonoFileCombine::Plane;
        s.sigma_form = IonoFileSigmaForm::Epoch;
        s.stations = rx;
        s.min_elev_deg = 30.0;
        s.error_state = error_state;
        return s;
    }

    /// The user's states equal to the corrections (no innovation), held, small variance.
    static std::map<std::string, IonoFileUserState> stateAt(const std::vector<IonoFileCorrection>& c) {
        std::map<std::string, IonoFileUserState> st;
        for (const auto& k : c) {
            IonoFileUserState u;
            u.x_m = k.value_m;
            u.var_m2 = 1e-6;
            u.held = true;
            st[k.sat] = u;
        }
        return st;
    }

    std::map<std::string, double> elevation() const {
        std::map<std::string, double> e;
        for (const auto& s : sats) e[s.sat] = s.elevation_deg;
        return e;
    }
};

double corrOfSigma(const std::vector<IonoFileCorrection>& c, const std::string& sat) {
    for (const auto& k : c)
        if (k.sat == sat) return k.sigma_m;
    return -1.0;
}

/// A StateManager on a minimal single-receiver configuration.
struct Manager {
    LogManager log;
    GnssConfig config;
    std::unique_ptr<StateManager> sm;
    Manager() {
        const fs::path p = gnss_test::tempDir() / "iorw_config.json";
        {
            std::ofstream f(p);
            f << R"({"processing": {"mode": "PPP", "uncombined_enabled": true, "active_systems": ["GPS"]},
                     "estimation": {"estimate_velocity": false, "estimate_ifb": false}})";
        }
        EXPECT_TRUE(config.loadFromJson(p, log));
        std::error_code ec;
        fs::remove(p, ec);
        sm = std::make_unique<StateManager>(5, log, config);
    }
};

}  // namespace

TEST(IonoRowErrorWiring, FamilyRow) {
    const StateFamilySpec& s = specOf(StateFamily::IonoRowError);
    EXPECT_STREQ(s.label_prefix, "IOERR:");
    EXPECT_EQ(s.snapshot_tag, nullptr);
    EXPECT_EQ(s.q_rule, QRule::None);
    EXPECT_EQ(s.initial_std_rule, InitialStdRule::CallerSupplied);
    EXPECT_EQ(s.birth, BirthGate::IonoFileErrorState);
}

TEST(IonoRowErrorWiring, StateManagerBirthPropagatePrune) {
    Manager m;
    StateManager& sm = *m.sm;
    const std::size_t core = sm.getStateSize();
    const int a = static_cast<int>(sm.birthIonoRowErrorState("G02", 0.04 * 0.04));
    const int b = static_cast<int>(sm.birthIonoRowErrorState("G03", 0.03 * 0.03));
    EXPECT_EQ(sm.getStateSize(), core + 2);
    EXPECT_EQ(sm.getIonoRowErrorIndex("G02"), a);
    EXPECT_DOUBLE_EQ(sm.getStateVector()(a), 0.0);
    EXPECT_DOUBLE_EQ(sm.getCovariance()(a, a), 0.04 * 0.04);
    // A value and a correlation, then one step.
    Eigen::VectorXd x = sm.getStateVector();
    x(a) = 0.05;
    sm.setStateVector(x);
    Eigen::MatrixXd P = sm.getCovariance();
    P(a, b) = P(b, a) = 2e-4;
    P(a, 0) = P(0, a) = 1e-5;
    sm.setCovariance(P);
    sm.propagateIonoRowErrorState("G02", 0.9, 1e-4);
    EXPECT_NEAR(sm.getStateVector()(a), 0.045, 1e-15);
    EXPECT_NEAR(sm.getCovariance()(a, a), 0.81 * 0.04 * 0.04 + 1e-4, 1e-15);
    EXPECT_NEAR(sm.getCovariance()(a, b), 0.9 * 2e-4, 1e-15);
    EXPECT_NEAR(sm.getCovariance()(0, a), 0.9 * 1e-5, 1e-15);
    EXPECT_NEAR(sm.getCovariance()(b, b), 0.03 * 0.03, 1e-15);   // the other state untouched
    // A re-birth: a new state at value 0, uncorrelated.
    sm.birthIonoRowErrorState("G02", 0.02 * 0.02);
    const int a2 = sm.getIonoRowErrorIndex("G02");
    const int b2 = sm.getIonoRowErrorIndex("G03");
    EXPECT_EQ(sm.getStateSize(), core + 2);
    EXPECT_DOUBLE_EQ(sm.getStateVector()(a2), 0.0);
    EXPECT_DOUBLE_EQ(sm.getCovariance()(a2, a2), 0.02 * 0.02);
    EXPECT_DOUBLE_EQ(sm.getCovariance()(a2, b2), 0.0);
    EXPECT_DOUBLE_EQ(sm.getCovariance()(b2, b2), 0.03 * 0.03);
    EXPECT_EQ(sm.ionoRowErrorBirths(), 3);
    // A prune keeps the listed satellites.
    sm.pruneIonoRowErrorStatesExcept({ "G02" });
    EXPECT_EQ(sm.getIonoRowErrorIndex("G03"), -1);
    EXPECT_EQ(sm.getStateSize(), core + 1);
    EXPECT_EQ(sm.getIonoRowErrorIndex("G02"), static_cast<int>(core));
    EXPECT_DOUBLE_EQ(sm.getCovariance()(core, core), 0.02 * 0.02);
    EXPECT_EQ(sm.ionoRowErrorPrunes(), 1);
}

TEST(IonoRowErrorWiring, RowSystemCarriesTheErrorStates) {
    // Columns: slant states G01 (the plane reference), G02, G03; error states of G02 and G03.
    const std::map<std::string, Eigen::Index> column{ { "G01", 0 }, { "G02", 1 }, { "G03", 2 } };
    const std::map<std::string, Eigen::Index> error{ { "G02", 3 }, { "G03", 4 } };
    const std::map<std::string, double> value{ { "G01", 0.0 }, { "G02", 1.20 }, { "G03", -0.40 } };
    const std::map<std::string, double> sigma{ { "G01", 0.0 }, { "G02", 0.03 }, { "G03", 0.05 } };
    Eigen::VectorXd x(5);
    x << 0.10, 1.25, -0.30, 0.02, -0.01;
    IonoFileRows rows;
    rows.reference = "G02";   // the highest active satellite, not the plane reference
    rows.sats = { "G01", "G03" };
    const IonoFileRowSystem off = ionoFileRowSystem({ rows }, value, sigma, column, x);
    const IonoFileRowSystem on = ionoFileRowSystem({ rows }, value, sigma, column, x, &error);
    ASSERT_EQ(on.H.rows(), 2);
    EXPECT_TRUE(off.H.leftCols(3).isApprox(on.H.leftCols(3)));
    EXPECT_DOUBLE_EQ(off.H.rightCols(2).cwiseAbs().sum(), 0.0);
    // Row G01 - G02: G01 has no error state, G02's enters with -1.
    EXPECT_DOUBLE_EQ(on.H(0, 3), -1.0);
    EXPECT_DOUBLE_EQ(on.H(0, 4), 0.0);
    EXPECT_NEAR(on.z(0), (0.0 - 1.20) - (0.10 - 1.25) - (0.0 - 0.02), 1e-15);
    // Row G03 - G02: +1 on e_G03, -1 on e_G02.
    EXPECT_DOUBLE_EQ(on.H(1, 4), 1.0);
    EXPECT_DOUBLE_EQ(on.H(1, 3), -1.0);
    EXPECT_NEAR(on.z(1), (-0.40 - 1.20) - (-0.30 - 1.25) - (-0.01 - 0.02), 1e-15);
    EXPECT_TRUE(on.R.isApprox(Eigen::MatrixXd::Identity(2, 2) * kIonoRowErrorFloorM2));
    EXPECT_NEAR(off.R(1, 1), 0.05 * 0.05 + 0.03 * 0.03, 1e-15);
}

TEST(IonoRowErrorWiring, PlaneResidualsOfTheValidCorrections) {
    const PlaneEpoch pe;
    std::vector<std::size_t> idx{ 0, 1, 2, 3, 4 };
    std::vector<IonoFileCorrection> out(5);
    for (std::size_t i = 0; i < 5; ++i) out[i].sat = pe.sats[i].sat;
    IonoSameEpochPools pools;
    std::vector<IonoSiteResidual> res;
    ionoSameEpochCorrections(pe.settings(true), pe.epoch, idx, pe.sats, pe.off, 0.0, pools, out, &res);
    EXPECT_EQ(res.size(), 4u * 7u);   // G02 to G05, seven sites each (R1 and R1b one site)
    for (const auto& c : out) {
        if (c.sat == "G01") continue;
        double sum = 0.0, ss = 0.0;
        int n = 0;
        for (const auto& r : res)
            if (r.sat == c.sat) {
                EXPECT_EQ(r.reference, "G01");
                EXPECT_NE(r.site, "R1b");   // the site is its first listed receiver
                sum += r.residual_m;
                ss += r.residual_m * r.residual_m;
                ++n;
            }
        EXPECT_EQ(n, 7) << c.sat;
        EXPECT_NEAR(sum, 0.0, 1e-12) << c.sat;
        EXPECT_NEAR(std::sqrt(ss / c.nu), c.spread_m, 1e-12) << c.sat;
    }
}

TEST(IonoRowErrorWiring, OwnerStepsAppliesThenWithholdsBeforeACorrelationTime) {
    const PlaneEpoch pe;
    NetworkIonoConstraint owner;
    owner.setSettings(pe.settings(true));
    const auto c1 = owner.corrections(&pe.epoch, pe.sats, pe.off, 1000.0);
    const auto st = PlaneEpoch::stateAt(c1);
    const IonoFileDecision d1 = owner.decide(c1, st, pe.elevation());
    ASSERT_EQ(d1.rows.size(), 1u);
    EXPECT_EQ(d1.rows[0].reference, "G01");   // the highest active satellite is the plane reference
    EXPECT_EQ(d1.rows[0].sats.size(), 4u);
    ASSERT_EQ(d1.row_error.size(), 4u);       // G02 to G05; the plane reference carries none
    for (const auto& s : d1.row_error) {
        EXPECT_NE(s.sat, "G01");
        EXPECT_EQ(s.start, IonoPassStart::First);
        EXPECT_TRUE(s.apply);
        EXPECT_DOUBLE_EQ(s.birth_var_m2, corrOfSigma(c1, s.sat) * corrOfSigma(c1, s.sat));
    }
    // The next epoch: 28 residual pairs at most, no correlation time; the passes continue, their rows are withheld.
    const auto c2 = owner.corrections(&pe.epoch, pe.sats, pe.off, 1030.0);
    const IonoFileDecision d2 = owner.decide(c2, st, pe.elevation());
    EXPECT_TRUE(d2.rows.empty());
    ASSERT_EQ(d2.row_error.size(), 4u);
    for (const auto& s : d2.row_error) {
        EXPECT_EQ(s.start, IonoPassStart::None);
        EXPECT_FALSE(s.apply);
        EXPECT_FALSE(s.propagate);
    }
    EXPECT_EQ(owner.counters().at('G').rows, 4);
    EXPECT_EQ(owner.counters().at('G').epochs_with_rows, 1);
    EXPECT_FALSE(owner.rowError().tau('G').has_value());
    const std::string line = owner.runEndLine();
    EXPECT_NE(line.find("expected under each row's own t"), std::string::npos) << line;
    EXPECT_NE(line.find("error state: G: passes started 4 (first 4, return 0, reference change 0)"), std::string::npos)
        << line;
    EXPECT_NE(line.find("withheld before a correlation time 4"), std::string::npos) << line;
}

TEST(IonoRowErrorWiring, OffTakesNoStep) {
    const PlaneEpoch pe;
    NetworkIonoConstraint owner;
    owner.setSettings(pe.settings(false));
    for (const double t : { 1000.0, 1030.0 }) {
        const auto c = owner.corrections(&pe.epoch, pe.sats, pe.off, t);
        const IonoFileDecision d = owner.decide(c, PlaneEpoch::stateAt(c), pe.elevation());
        EXPECT_TRUE(d.row_error.empty());
        ASSERT_EQ(d.rows.size(), 1u);
        EXPECT_EQ(d.rows[0].sats.size(), 4u);
    }
    EXPECT_EQ(owner.runEndLine().find("error state"), std::string::npos);
}
