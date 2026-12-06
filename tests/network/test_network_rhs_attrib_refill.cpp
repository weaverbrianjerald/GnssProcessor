/**
 * @file test_network_rhs_attrib_refill.cpp
 * @brief The retained attribution frame refilled in place holds exactly what a capture into
 *        an empty frame holds (network/qc/RhsAttrib.hpp, networkAttribCaptureFrame).
 *
 * The retention path (own_assemblies = true) captures one frame per epoch into the frame of
 * the previous epoch and keeps that frame's heavy buffers (assemblies, kernel blocks,
 * captures, reduced system) for the refill.  The contract: every field of the refilled frame
 * equals, bit for bit and size for size, the same capture into a new frame, also when the
 * previous capture held more items (the tail is dropped) and other values; the item pointers
 * point into the frame's own copies; the decomposition and the byte estimate are unchanged.
 */
#include <gtest/gtest.h>

#include "network/assembly/Contributions.hpp"
#include "network/solve/Estimator.hpp"
#include "network/solve/NormalEquations.hpp"
#include "network/qc/RhsAttrib.hpp"
#include "network/driver/RunTypes.hpp"
#include "rinex/MultiRinexSync.hpp"

#include <Eigen/Dense>

#include <memory>
#include <string>
#include <vector>

using namespace GnssProcessor;

namespace {

using CK = ContributionKind;

/// A small network: two satellites with a clock and an L1C phase bias each on the border,
/// three stations with four local columns (receiver clock, two ambiguities, receiver code
/// bias).  @p scale changes every innovation, so two fixtures hold different values.
struct RefillFixture {
    NetworkEstimator             est;
    std::vector<NetStation>      stations;
    std::vector<StationAssembly> asm_res;
    std::vector<int>             est_index_of;
    NetworkEstimator::Datum      datum;
};

void buildStation(RefillFixture& f, int r, double scale, const Eigen::Index clk[2], const Eigen::Index pb[2],
                  StationAssembly& R) {
    const Eigen::Index ns = f.est.numShared();
    R = StationAssembly{};
    R.ok = true;
    R.A_s = Eigen::MatrixXd::Zero(4, ns);
    R.A_r = Eigen::MatrixXd::Zero(4, 4);
    R.w = Eigen::VectorXd::Ones(4);
    R.y = Eigen::VectorXd::Zero(4);
    const char* sats[2] = {"G01", "G02"};
    Eigen::Index row = 0;
    for (int s = 0; s < 2; ++s) {
        R.A_s(row, clk[s]) = -1.0;
        R.A_r(row, 0) = 1.0;
        R.A_r(row, 3) = 1.0;
        R.w(row) = 4.0;
        R.y(row) = scale * (1.5 + 0.7 * r - 0.3 * s);
        R.row_tags.push_back(makeRowTag(CK::DataCode, sats[s], "C1C"));
        ++row;
        R.A_s(row, clk[s]) = -1.0;
        R.A_s(row, pb[s]) = 1.0;
        R.A_r(row, 0) = 1.0;
        R.A_r(row, 1 + s) = 1.0;
        R.w(row) = 1.0e4;
        R.y(row) = scale * (2.25 - 0.4 * r + 0.9 * s);
        R.row_tags.push_back(makeRowTag(CK::DataPhase, sats[s], "L1C"));
        ++row;
    }
    R.n_data_rows = row;
    // A weak prior on every local column keeps the local block regular without a pivot.
    R.prior_cols = {0, 1, 2, 3};
    R.prior_dNrr = Eigen::VectorXd::Constant(4, 0.01);
    R.prior_dur = Eigen::VectorXd::Constant(4, 0.01 * scale * (0.3 + 0.1 * r));
    R.prior_tags = std::vector<RowTag>(4, RowTag{CK::PriorRxCbDatumPrePd, {}, {}});
}

void solveRefillFixture(RefillFixture& f, double scale) {
    const Eigen::Index clk[2] = {f.est.registerClock("G01"), f.est.registerClock("G02")};
    const Eigen::Index pb[2] = {f.est.registerPhaseBias("G01", "L1C"), f.est.registerPhaseBias("G02", "L1C")};
    f.est.attribArm(true);
    f.est.beginEpoch();
    f.stations.resize(3);
    f.asm_res.resize(3);
    f.est_index_of.assign(3, -1);
    for (int r = 0; r < 3; ++r) {
        f.stations[static_cast<std::size_t>(r)].name = "STA" + std::to_string(r);
        StationAssembly& R = f.asm_res[static_cast<std::size_t>(r)];
        buildStation(f, r, scale, clk, pb, R);
        const NetworkNormalEquations::StationPrior prior{R.prior_cols, R.prior_dNrr, R.prior_dur};
        f.est_index_of[static_cast<std::size_t>(r)] = static_cast<int>(f.est.addStation(R.A_s, R.A_r, R.w, R.y, prior));
    }
    NetworkEstimator::SharedPrior p;
    p.kind = SharedParamKind::Clock;
    p.sat = "G02";
    p.value = 0.1 * scale;
    p.info = 4.0;
    f.est.contributionKind(CK::BorderCarryDiagonal);
    f.est.addSharedPrior({p});
    f.datum = {{clk[0], 0.0}};
    f.est.solve(f.datum);
}

bool sameMat(const Eigen::MatrixXd& a, const Eigen::MatrixXd& b) {
    return a.rows() == b.rows() && a.cols() == b.cols() && (a.size() == 0 || (a.array() == b.array()).all());
}

bool sameVec(const Eigen::VectorXd& a, const Eigen::VectorXd& b) {
    return a.size() == b.size() && (a.size() == 0 || (a.array() == b.array()).all());
}

void expectSameFrame(const NetworkAttribFrame& got, const NetworkAttribFrame& want) {
    ASSERT_EQ(got.valid, want.valid);
    EXPECT_EQ(got.week, want.week);
    EXPECT_EQ(got.tow, want.tow);
    EXPECT_EQ(got.n, want.n);
    EXPECT_EQ(got.label, want.label);
    EXPECT_EQ(got.col_sat, want.col_sat);
    EXPECT_EQ(got.sta_name, want.sta_name);
    EXPECT_EQ(got.slot, want.slot);
    ASSERT_EQ(got.asm_own.size(), want.asm_own.size());
    ASSERT_EQ(got.asm_ptr.size(), want.asm_ptr.size());
    for (std::size_t k = 0; k < got.asm_own.size(); ++k) {
        const StationAssembly& a = got.asm_own[k];
        const StationAssembly& b = want.asm_own[k];
        EXPECT_TRUE(sameMat(a.A_s, b.A_s)) << k;
        EXPECT_TRUE(sameMat(a.A_r, b.A_r)) << k;
        EXPECT_TRUE(sameVec(a.w, b.w)) << k;
        EXPECT_TRUE(sameVec(a.y, b.y)) << k;
        EXPECT_TRUE(sameVec(a.prior_dur, b.prior_dur)) << k;
        EXPECT_EQ(a.row_tags.size(), b.row_tags.size()) << k;
        EXPECT_EQ(got.asm_ptr[k], &got.asm_own[k]) << "item " << k << " must read the frame's own copy";
    }
    ASSERT_EQ(got.Nsr.size(), want.Nsr.size());
    for (std::size_t k = 0; k < got.Nsr.size(); ++k) {
        EXPECT_TRUE(sameMat(got.Nsr[k], want.Nsr[k])) << k;
        EXPECT_TRUE(sameMat(got.Nrr(k), want.Nrr(k))) << k;
        EXPECT_TRUE(sameVec(got.ur[k], want.ur[k])) << k;
    }
    ASSERT_EQ(got.captures.size(), want.captures.size());
    for (std::size_t k = 0; k < got.captures.size(); ++k) {
        EXPECT_EQ(got.captures[k].kind, want.captures[k].kind);
        EXPECT_TRUE(sameVec(got.captures[k].delta_rhs, want.captures[k].delta_rhs));
    }
    EXPECT_EQ(got.dd_blocks.size(), want.dd_blocks.size());
    EXPECT_TRUE(sameVec(got.b_red, want.b_red));
    EXPECT_TRUE(sameMat(got.N_red, want.N_red));
    EXPECT_EQ(got.bytes(), want.bytes());
}

}  // namespace

TEST(NetworkRhsAttribRefillTest, RefillAfterALargerCaptureEqualsAFreshCapture) {
    RefillFixture first, second;
    solveRefillFixture(first, 1.0);
    solveRefillFixture(second, 1.7);
    SyncedEpoch se1, se2;
    se1.time.week = 2313;
    se1.time.tow = 259200.0;
    se2.time.week = 2313;
    se2.time.tow = 259230.0;

    // The retained frame first holds three items of the first network.
    NetworkAttribFrame retained;
    networkAttribCaptureFrame(retained, se1, first.stations, first.est, first.datum, first.asm_res,
                              first.est_index_of, /*own_assemblies=*/true);
    ASSERT_TRUE(retained.valid);
    ASSERT_EQ(retained.asm_own.size(), 3u);

    // The next epoch admits two stations of the second network: refilled in place and fresh.
    std::vector<int> two = second.est_index_of;
    two[1] = -1;
    networkAttribCaptureFrame(retained, se2, second.stations, second.est, second.datum, second.asm_res,
                              two, /*own_assemblies=*/true);
    NetworkAttribFrame fresh;
    networkAttribCaptureFrame(fresh, se2, second.stations, second.est, second.datum, second.asm_res,
                              two, /*own_assemblies=*/true);
    ASSERT_EQ(fresh.asm_own.size(), 2u);
    expectSameFrame(retained, fresh);

    // The decomposition reads the same numbers from both.
    const NetworkRhsAttribDecomposition a = networkRhsAttribDecompose(retained);
    const NetworkRhsAttribDecomposition b = networkRhsAttribDecompose(fresh);
    ASSERT_EQ(a.valid, b.valid);
    ASSERT_EQ(a.class_total.size(), b.class_total.size());
    for (const auto& [cls, v] : b.class_total) {
        ASSERT_EQ(a.class_total.count(cls), 1u) << cls;
        EXPECT_TRUE(sameVec(a.class_total.at(cls), v)) << cls;
    }
}

TEST(NetworkRhsAttribRefillTest, RefillAfterASmallerCaptureGrowsToTheFreshCapture) {
    RefillFixture first, second;
    solveRefillFixture(first, 1.0);
    solveRefillFixture(second, 0.6);
    SyncedEpoch se;
    se.time.week = 2313;
    se.time.tow = 259260.0;

    std::vector<int> one = first.est_index_of;
    one[0] = -1;
    one[2] = -1;
    NetworkAttribFrame retained;
    networkAttribCaptureFrame(retained, se, first.stations, first.est, first.datum, first.asm_res,
                              one, /*own_assemblies=*/true);
    ASSERT_EQ(retained.asm_own.size(), 1u);

    networkAttribCaptureFrame(retained, se, second.stations, second.est, second.datum, second.asm_res,
                              second.est_index_of, /*own_assemblies=*/true);
    NetworkAttribFrame fresh;
    networkAttribCaptureFrame(fresh, se, second.stations, second.est, second.datum, second.asm_res,
                              second.est_index_of, /*own_assemblies=*/true);
    ASSERT_EQ(fresh.asm_own.size(), 3u);
    expectSameFrame(retained, fresh);
}

// The retention path with the hand-over: a capture that takes the assemblies later, then the
// swap, gives the frame a copying capture gives (same values, sizes, pointers into its own
// blocks, same byte figure), from a larger and from a smaller previous frame.
TEST(NetworkRhsAttribRefillTest, HandOverBySwapEqualsACopyingCapture) {
    RefillFixture first, second;
    solveRefillFixture(first, 1.0);
    solveRefillFixture(second, 1.7);
    SyncedEpoch se1, se2;
    se1.time.week = 2313;
    se1.time.tow = 259200.0;
    se2.time.week = 2313;
    se2.time.tow = 259230.0;

    std::vector<int> two = second.est_index_of;   // the second epoch admits stations 0 and 2
    two[1] = -1;
    std::vector<int> one = first.est_index_of;    // a smaller previous frame: station 1 only
    one[0] = -1;
    one[2] = -1;
    struct Case { const std::vector<int>* prev_map; const std::vector<int>* next_map; std::size_t items; };
    for (const Case& c : { Case{&first.est_index_of, &two, 2u}, Case{&one, &second.est_index_of, 3u} }) {
        NetworkAttribFrame retained;
        networkAttribCaptureFrame(retained, se1, first.stations, first.est, first.datum, first.asm_res,
                                  *c.prev_map, /*own_assemblies=*/true);
        ASSERT_TRUE(retained.valid);

        std::vector<StationAssembly> epoch = second.asm_res;   // the epoch's own vector
        networkAttribCaptureFrame(retained, se2, second.stations, second.est, second.datum, epoch,
                                  *c.next_map, /*own_assemblies=*/true, nullptr, false, /*hand_over=*/true);
        ASSERT_TRUE(retained.valid);
        EXPECT_TRUE(retained.assemblies_pending);
        ASSERT_EQ(retained.sta_index.size(), c.items);
        for (std::size_t k = 0; k < c.items; ++k)
            EXPECT_EQ(retained.asm_ptr[k], &epoch[retained.sta_index[k]]) << "pending: points into the epoch";

        networkAttribTakeAssemblies(retained, epoch);
        EXPECT_FALSE(retained.assemblies_pending);

        NetworkAttribFrame fresh;
        networkAttribCaptureFrame(fresh, se2, second.stations, second.est, second.datum, second.asm_res,
                                  *c.next_map, /*own_assemblies=*/true);
        ASSERT_EQ(fresh.asm_own.size(), c.items);
        EXPECT_FALSE(fresh.assemblies_pending);
        EXPECT_EQ(retained.sta_index, fresh.sta_index);
        expectSameFrame(retained, fresh);

        // A frame that is not pending is left as it is.
        const StationAssembly* p0 = retained.asm_ptr.empty() ? nullptr : retained.asm_ptr[0];
        networkAttribTakeAssemblies(retained, epoch);
        EXPECT_EQ(retained.asm_ptr.empty() ? nullptr : retained.asm_ptr[0], p0);
        expectSameFrame(retained, fresh);
    }
}

TEST(NetworkRhsAttribRefillTest, ACaptureWithoutOwnedAssembliesIsUnchanged) {
    RefillFixture f;
    solveRefillFixture(f, 1.0);
    SyncedEpoch se;
    NetworkAttribFrame a, b;
    networkAttribCaptureFrame(a, se, f.stations, f.est, f.datum, f.asm_res, f.est_index_of, false);
    networkAttribCaptureFrame(b, se, f.stations, f.est, f.datum, f.asm_res, f.est_index_of, false);
    networkAttribCaptureFrame(b, se, f.stations, f.est, f.datum, f.asm_res, f.est_index_of, false);
    ASSERT_TRUE(a.valid);
    EXPECT_TRUE(a.asm_own.empty());
    EXPECT_TRUE(b.asm_own.empty());
    ASSERT_EQ(b.asm_ptr.size(), f.asm_res.size());
    for (std::size_t k = 0; k < b.asm_ptr.size(); ++k) EXPECT_EQ(b.asm_ptr[k], &f.asm_res[k]);
    expectSameFrame(b, a);
}

// The frame keeps each station's LDLT factor and rebuilds N_rr at each read: every read gives,
// bit for bit, the matrix the kernel's stationLocalNormals returns (what the frame stored before),
// on the retention path and on the live path, and after the kernel it was captured from is gone.
TEST(NetworkRhsAttribRefillTest, TheFrameRebuildsTheKernelsLocalNormalsBitForBit) {
    SyncedEpoch se;
    for (const bool own : {true, false}) {
        auto f = std::make_unique<RefillFixture>();
        solveRefillFixture(*f, 1.0);
        NetworkAttribFrame frame;
        networkAttribCaptureFrame(frame, se, f->stations, f->est, f->datum, f->asm_res, f->est_index_of, own);
        ASSERT_TRUE(frame.valid);
        ASSERT_EQ(frame.slot.size(), f->asm_res.size());
        std::vector<Eigen::MatrixXd> want;
        for (std::size_t k = 0; k < frame.slot.size(); ++k) {
            want.push_back(f->est.normals().stationLocalNormals(frame.slot[k]));
            EXPECT_EQ(frame.nrrSize(k), f->est.normals().numLocal(frame.slot[k])) << k;
            EXPECT_GT(frame.nrrSize(k), 0) << k;
            EXPECT_TRUE(sameMat(frame.Nrr(k), want[k])) << "own " << own << " item " << k;
            EXPECT_TRUE(sameMat(frame.Nrr(k), frame.Nrr(k))) << k;   // no state between reads
        }
        // The factor is the frame's own copy: the matrices outlive the kernel.
        f.reset();
        for (std::size_t k = 0; k < frame.slot.size(); ++k) {
            EXPECT_TRUE(sameMat(frame.Nrr(k), want[k])) << "own " << own << " item " << k;
        }
    }
}
