/**
 * @file test_symmetrize.cpp
 * @brief math::symmetrize and its key processing.enable_exact_symmetrize: on, an asymmetric input comes out exactly
 *        symmetric with each entry the average of its pair; off, the result is the earlier in-place line's, bit for
 *        bit, including the quarter of the asymmetry it keeps; a symmetric input is unchanged either way; the loader
 *        sets the process-wide switch; the exact branch counts its calls.
 *
 * Every site routed through the helper writes a dynamic Eigen::MatrixXd (no block or fixed-size destination), so
 * the dynamic kind is the one tested.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "math/Symmetrize.hpp"
#include "support/TestTempDir.hpp"

#include <Eigen/Dense>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>

using namespace GnssProcessor;

namespace {

/// Sets the process-wide switch for one test and restores the previous state on exit.
struct SwitchRestore {
    bool before = math::exactSymmetrize();
    explicit SwitchRestore(bool on) { math::setExactSymmetrize(on); }
    ~SwitchRestore() { math::setExactSymmetrize(before); }
};

/// A 6 x 6 matrix with distinct, exactly representable entries and no symmetry.
Eigen::MatrixXd asymmetric() {
    Eigen::MatrixXd M(6, 6);
    for (int i = 0; i < 6; ++i)
        for (int j = 0; j < 6; ++j) M(i, j) = 1.0 + 0.25 * (7 * i + 3 * j) + (i == j ? 10.0 : 0.0);
    return M;
}

/// The earlier spelling, written out at a call site of its own.
Eigen::MatrixXd earlierLine(Eigen::MatrixXd M) {
    M = 0.5 * (M + M.transpose());
    return M;
}

}  // namespace

TEST(Symmetrize, ExactOnGivesAnExactlySymmetricAverage) {
    const SwitchRestore guard(true);
    const Eigen::MatrixXd in = asymmetric();
    Eigen::MatrixXd M = in;
    math::symmetrize(M);
    for (int i = 0; i < 6; ++i)
        for (int j = 0; j < 6; ++j) {
            EXPECT_EQ(M(i, j), M(j, i)) << i << "," << j;                         // exactly, not nearly
            EXPECT_EQ(M(i, j), 0.5 * (in(i, j) + in(j, i))) << i << "," << j;     // the plain average of the pair
        }
}

TEST(Symmetrize, OffIsTheEarlierLineBitForBit) {
    const SwitchRestore guard(false);
    const Eigen::MatrixXd in = asymmetric();
    Eigen::MatrixXd M = in;
    math::symmetrize(M);
    const Eigen::MatrixXd ref = earlierLine(in);
    for (int i = 0; i < 6; ++i)
        for (int j = 0; j < 6; ++j) EXPECT_EQ(M(i, j), ref(i, j)) << i << "," << j;
    EXPECT_GT((M - M.transpose()).cwiseAbs().maxCoeff(), 0.0);   // not symmetric: the aliasing the key repairs
}

TEST(Symmetrize, OffKeepsAQuarterOfTheAsymmetry) {
    // [[1, 1], [3, 1]]: the in-place average writes (1,0) first, 0.5 (3 + 1) = 2, then (0,1) from the new value,
    // 0.5 (1 + 2) = 1.5.  The asymmetry falls from 2 to 0.5 (one quarter); the exact average is 2 on both sides.
    Eigen::MatrixXd in(2, 2);
    in << 1.0, 1.0,
          3.0, 1.0;
    {
        const SwitchRestore guard(false);
        Eigen::MatrixXd M = in;
        math::symmetrize(M);
        EXPECT_EQ(M(1, 0), 2.0);
        EXPECT_EQ(M(0, 1), 1.5);
    }
    {
        const SwitchRestore guard(true);
        Eigen::MatrixXd M = in;
        math::symmetrize(M);
        EXPECT_EQ(M(1, 0), 2.0);
        EXPECT_EQ(M(0, 1), 2.0);
    }
}

TEST(Symmetrize, OffMatchesTheStorageOrderModel) {
    // Column by column, the lower entry (r > c) is written first as the pair's average and its mirror then reads it:
    // upper = 0.5 (u + 0.5 (l + u)).  The model the card states, checked on a 6 x 6 matrix.
    const SwitchRestore guard(false);
    const Eigen::MatrixXd in = asymmetric();
    Eigen::MatrixXd M = in;
    math::symmetrize(M);
    for (int c = 0; c < 6; ++c)
        for (int r = c + 1; r < 6; ++r) {
            const double l = in(r, c), u = in(c, r);
            EXPECT_DOUBLE_EQ(M(r, c), 0.5 * (l + u)) << r << "," << c;
            EXPECT_DOUBLE_EQ(M(c, r), 0.5 * (u + 0.5 * (l + u))) << c << "," << r;
        }
}

TEST(Symmetrize, SymmetricInputUnchangedEitherWay) {
    Eigen::MatrixXd S(3, 3);
    S << 4.0, 0.1, -2.0,
         0.1, 9.0, 1e-17,
        -2.0, 1e-17, 1e6;
    for (const bool on : {false, true}) {
        const SwitchRestore guard(on);
        Eigen::MatrixXd M = S;
        math::symmetrize(M);
        EXPECT_TRUE((M.array() == S.array()).all()) << "on=" << on;
    }
}

TEST(Symmetrize, ExactBranchCountsItsCalls) {
    Eigen::MatrixXd M = asymmetric();
    {
        const SwitchRestore guard(false);
        const std::uint64_t before = math::exactSymmetrizeCalls();
        math::symmetrize(M);
        EXPECT_EQ(math::exactSymmetrizeCalls(), before);       // the off branch is not counted
    }
    {
        const SwitchRestore guard(true);
        const std::uint64_t before = math::exactSymmetrizeCalls();
        math::symmetrize(M);
        math::symmetrize(M);
        EXPECT_EQ(math::exactSymmetrizeCalls(), before + 2);
    }
}

TEST(Symmetrize, LoaderSetsTheProcessWideSwitch) {
    namespace fs = std::filesystem;
    const SwitchRestore guard(false);
    const fs::path dir = gnss_test::tempDir() / "symmetrize_config";
    std::error_code ec;
    fs::create_directories(dir, ec);
    const fs::path file = dir / "config.json";
    LogManager log;
    {
        std::ofstream out(file);
        out << R"({"processing": {"mode": "PPP-RTK", "enable_exact_symmetrize": true}})";
    }
    GnssConfig on;
    ASSERT_TRUE(on.loadFromJson(file.string(), log));
    EXPECT_TRUE(on.enableExactSymmetrize());
    EXPECT_TRUE(math::exactSymmetrize());
    {
        std::ofstream out(file);
        out << R"({"processing": {"mode": "PPP-RTK"}})";
    }
    GnssConfig off;
    ASSERT_TRUE(off.loadFromJson(file.string(), log));
    EXPECT_FALSE(off.enableExactSymmetrize());
    EXPECT_FALSE(math::exactSymmetrize());
    EXPECT_FALSE(GnssConfig{}.enableExactSymmetrize());
    fs::remove_all(dir, ec);
}
