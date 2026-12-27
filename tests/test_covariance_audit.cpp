// Unit tests for the measure-only covariance audit (processing.cov_audit, filter/CovarianceAudit): the health
// figures of a matrix and of an update, the scaled smallest eigenvalue, the off state (nothing written), the trace rows,
// the dump window, the ambiguity birth trace and the unique trace file names.

#include "filter/CovarianceAudit.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace GnssProcessor {
namespace {

namespace fs = std::filesystem;

fs::path freshDir(const std::string& tag) {
    const fs::path d = fs::temp_directory_path() / ("cov_audit_test_" + tag);
    fs::remove_all(d);
    return d;
}

std::vector<std::string> lines(const fs::path& p) {
    std::ifstream f(p);
    std::vector<std::string> out;
    for (std::string l; std::getline(f, l);) out.push_back(l);
    return out;
}

TEST(CovarianceAuditStats, PositiveDefiniteMatrix) {
    Eigen::MatrixXd P(2, 2);
    P << 4.0, 1.0,
         1.0, 2.0;   // eigenvalues 3 -+ sqrt(2)
    const CovStats c = covStats(P);
    EXPECT_EQ(c.n, 2);
    EXPECT_DOUBLE_EQ(c.min_var, 2.0);
    EXPECT_EQ(c.min_var_i, 1);
    EXPECT_EQ(c.n_nonpos, 0);
    EXPECT_DOUBLE_EQ(c.max_asym, 0.0);
    EXPECT_NEAR(c.min_eig, 3.0 - std::sqrt(2.0), 1e-12);
    EXPECT_NEAR(c.max_eig, 3.0 + std::sqrt(2.0), 1e-12);
}

TEST(CovarianceAuditStats, IndefiniteWithPositiveDiagonal) {
    // Every variance positive, yet the matrix is not a covariance: a correlation above one.
    Eigen::MatrixXd P(2, 2);
    P << 1.0, 2.0,
         2.0, 1.0;   // eigenvalues -1 and 3
    const CovStats c = covStats(P);
    EXPECT_EQ(c.n_nonpos, 0);
    EXPECT_NEAR(c.min_eig, -1.0, 1e-12);
}

TEST(CovarianceAuditStats, AsymmetryAndNonPositiveDiagonal) {
    Eigen::MatrixXd P(3, 3);
    P << 1.0, 0.5, 0.0,
         0.2, 0.0, 0.0,
         0.0, 0.0, -1e-6;
    const CovStats c = covStats(P);
    EXPECT_EQ(c.n_nonpos, 2);
    EXPECT_DOUBLE_EQ(c.min_var, -1e-6);
    EXPECT_EQ(c.min_var_i, 2);
    EXPECT_NEAR(c.max_asym, 0.3, 1e-15);
}

TEST(CovarianceAuditStats, ScaledEigenvalueIgnoresUnitsAndFrozenRows) {
    // Variances 1e6 and 1e-4 m^2 with correlation 0.5: the raw smallest eigenvalue is about 7.5e-5, the scaled one 0.5.
    // The third state is frozen (zero row and column) and is left out of the scaled matrix.
    Eigen::MatrixXd P = Eigen::MatrixXd::Zero(3, 3);
    P(0, 0) = 1e6;
    P(1, 1) = 1e-4;
    P(0, 1) = P(1, 0) = 0.5 * std::sqrt(1e6 * 1e-4);
    const CovStats c = covStats(P);
    EXPECT_NEAR(c.min_eig_scaled, 0.5, 1e-12);
    EXPECT_EQ(c.n_nonpos, 1);
    // A correlation above one: the scaled eigenvalue is negative whatever the units.
    Eigen::MatrixXd Q(2, 2);
    Q << 1e6, 1.1 * std::sqrt(1e6 * 1e-4),
         1.1 * std::sqrt(1e6 * 1e-4), 1e-4;
    EXPECT_NEAR(covStats(Q).min_eig_scaled, -0.1, 1e-12);
}

TEST(CovarianceAuditStats, UpdateFigures) {
    Eigen::MatrixXd P = Eigen::MatrixXd::Identity(2, 2) * 4.0;
    Eigen::MatrixXd H(2, 2);
    H << 1.0, 0.0,
         1.0, 1.0;
    Eigen::MatrixXd R(2, 2);
    R << 1.0, 0.0,
         0.0, 9.0;
    const UpdateStats u = updateStats(P, H, R);
    // S = H P H' + R = [[5, 4], [4, 17]]: eigenvalues 11 -+ sqrt(52).
    EXPECT_EQ(u.rows, 2);
    EXPECT_DOUBLE_EQ(u.r_min, 1.0);
    EXPECT_DOUBLE_EQ(u.r_max, 9.0);
    EXPECT_NEAR(u.r_min_eig, 1.0, 1e-12);
    EXPECT_NEAR(u.s_min_eig, 11.0 - std::sqrt(52.0), 1e-12);
    EXPECT_NEAR(u.s_cond, (11.0 + std::sqrt(52.0)) / (11.0 - std::sqrt(52.0)), 1e-9);
}

TEST(CovarianceAudit, OffWritesNothing) {
    const fs::path d = freshDir("off");
    CovarianceAudit a;
    a.configure(false, 0.0, 1e9, d.string());
    a.beginEpoch(100.0);
    a.check("step", Eigen::MatrixXd::Identity(2, 2), {});
    EXPECT_FALSE(a.armed());
    EXPECT_FALSE(fs::exists(d));
    EXPECT_TRUE(a.runEndLine().empty());
}

TEST(CovarianceAudit, TraceRowsDumpWindowAndRunEnd) {
    const fs::path d = freshDir("on");
    {
        CovarianceAudit a;
        a.configure(true, 200.0, 200.0, d.string());
        ASSERT_TRUE(a.armed());
        Eigen::MatrixXd good = Eigen::MatrixXd::Identity(2, 2);
        Eigen::MatrixXd bad(2, 2);
        bad << 1.0, 2.0,
               2.0, 1.0;
        a.beginEpoch(100.0);   // outside the window: trace only
        a.check("predict", good, {"POS_X", "POS_Y"});
        a.beginEpoch(200.0);   // inside the window: trace and dump
        a.checkUpdate("kf_update", good, Eigen::MatrixXd::Identity(2, 2), Eigen::MatrixXd::Identity(2, 2),
                      Eigen::VectorXd::Zero(2), bad, {"POS_X", "POS_Y"});
        const std::string end = a.runEndLine();
        EXPECT_NE(end.find("2 steps checked over 2 epochs"), std::string::npos) << end;
        EXPECT_NE(end.find("(first kf_update@2)"), std::string::npos) << end;
        EXPECT_NE(end.find("5 matrices dumped"), std::string::npos) << end;
        EXPECT_NE(end.find("scaled eigenvalue below -1e-12 at 1 steps (first kf_update@2)"), std::string::npos)
            << end;
    }
    const auto rows = lines(d / "cov_audit.csv");
    ASSERT_EQ(rows.size(), 3u);
    EXPECT_EQ(rows[0].rfind("tow,epoch,step,writer,", 0), 0u);
    EXPECT_NE(rows[0].find(",max_eig,min_eig_scaled,rows,"), std::string::npos) << rows[0];
    EXPECT_EQ(rows[1].rfind("100.000,1,1,predict,2,", 0), 0u) << rows[1];
    EXPECT_EQ(rows[2].rfind("200.000,2,1,kf_update,2,", 0), 0u) << rows[2];
    for (const char* what : {"Pb", "H", "R", "v", "P"})
        EXPECT_TRUE(fs::exists(d / "cov_audit_dump" / (std::string("200.0_001_kf_update_") + what + ".txt"))) << what;
    EXPECT_FALSE(fs::exists(d / "cov_audit_dump" / "100.0_001_predict_P.txt"));
    const auto lab = lines(d / "cov_audit_dump" / "200.0_labels.txt");
    ASSERT_EQ(lab.size(), 2u);
    EXPECT_EQ(lab[1], "POS_Y");
    // Full precision: the file reads back to the same doubles.
    const auto pm = lines(d / "cov_audit_dump" / "200.0_001_kf_update_P.txt");
    ASSERT_EQ(pm.size(), 3u);
    EXPECT_EQ(pm[0], "2 2");
    EXPECT_EQ(pm[1], "1 2");
    fs::remove_all(d);
}

TEST(CovarianceAudit, AmbiguityBirthTraceOffAndOn) {
    const fs::path d = freshDir("birth");
    {
        AmbiguityBirthTrace off;
        off.configure(false, d.string());
        off.record(10.0, "AMB_G05_L1C", "new", 1.0, 2.0, 1.0, 1000.0);
        EXPECT_FALSE(off.armed());
        EXPECT_FALSE(fs::exists(d));
        AmbiguityBirthTrace on;
        on.configure(true, d.string());
        ASSERT_TRUE(on.armed());
        on.record(540030.0, "AMB_G05_L1C", "new", -1.25, 3.5, 4.75, 1000.0);
        on.record(540060.0, "AMB_G26_L2W", "reseed", 0.5, 0.5, std::nan(""), 999.0);
    }
    const auto rows = lines(d / "amb_birth.csv");
    ASSERT_EQ(rows.size(), 3u);
    EXPECT_EQ(rows[0], "tow,key,kind,seed_m,abs_seed_m,pivot_seed_m,prior_sigma_m");
    EXPECT_EQ(rows[1], "540030.000,AMB_G05_L1C,new,-1.2500,3.5000,4.7500,1000.0000");
    EXPECT_EQ(rows[2].rfind("540060.000,AMB_G26_L2W,reseed,0.5000,0.5000,", 0), 0u) << rows[2];
    fs::remove_all(d);
}

TEST(CovarianceAudit, UniqueTracePathNumbersLaterCallers) {
    const std::string dir = (fs::temp_directory_path() / "cov_audit_test_unique").string();
    const std::string a = uniqueTracePath(dir, "trace_u");
    const std::string b = uniqueTracePath(dir, "trace_u");
    EXPECT_EQ(fs::path(a).filename().string(), "trace_u.csv");
    EXPECT_EQ(fs::path(b).filename().string(), "trace_u_2.csv");
}

}  // namespace
}  // namespace GnssProcessor
