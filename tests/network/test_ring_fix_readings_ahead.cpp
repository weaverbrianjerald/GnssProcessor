/**
 * @file test_ring_fix_readings_ahead.cpp
 * @brief The ring fix's chord readings computed ahead, one slot per station (chainChordStationsAhead,
 *        network/solve/ChainChordTable.hpp, key network.parallel_ring_fix_readings), equal what the readings
 *        loop computes station by station, bit for bit, at any thread count.
 *
 * The fixture is a small dual-band network solved once: three satellites with a clock and an L1C and an L2W
 * phase bias each on the border; eight stations with a receiver clock and six ambiguities as locals, each with
 * its own observations.  The serial reference is the readings loop's computation of a station: its ambiguity
 * columns (chainAmbColumns), its chord rows (chainStationChordRows) and, rows not empty, chainChordFloats on
 * the estimator.  The contracts:
 *  - every slot equals the serial reference (columns, rows with their floats and covariances, fill flags, the
 *    reconstruction's bytes, the return value) at one thread and at several;
 *  - a station without a kernel index keeps an empty slot; a station whose rows are all tree arcs has no rows
 *    and made no kernel call; a station whose kernel slot does not exist returns false after one kernel call,
 *    as chainChordFloats does;
 *  - chainChordFloatsOnFrame equals chainChordFloats for the solve's own datum and for another one (the frame
 *    the estimator builds in a scratch matrix).
 */
#include <gtest/gtest.h>

#include "network/driver/RunTypes.hpp"
#include "network/solve/ChainChordTable.hpp"
#include "network/solve/ChainFrame.hpp"
#include "network/solve/Estimator.hpp"
#include "network/solve/NormalEquations.hpp"

#include <Eigen/Dense>

#include <cstring>
#include <set>
#include <string>
#include <tuple>
#include <vector>

using namespace GnssProcessor;

namespace {

constexpr int kSats = 3;
constexpr int kStations = 8;
const char* const kSatName[kSats] = {"G01", "G02", "G03"};

/// Eigen pinned to one thread for the test's scope, as the per-station parallel path pins it for the epoch.
struct EigenOneThread {
    int before = Eigen::nbThreads();
    EigenOneThread() { Eigen::setNbThreads(1); }
    ~EigenOneThread() { Eigen::setNbThreads(before); }
};

/// The solved network: the estimator, its shared estimate, the solve's datum and another, the shared columns.
struct AheadFixture {
    NetworkEstimator         est;
    Eigen::VectorXd          x_s;
    NetworkEstimator::Datum  datum;        ///< The solve's datum (the clock of G01).
    NetworkEstimator::Datum  other_datum;  ///< The clock of G02: a frame the estimator builds in a scratch matrix.
    std::vector<std::size_t> slot;         ///< Kernel slot of each station.
};

/// Locals of every station: 0 receiver clock, then L1C and L2W of each satellite (1 + 2 s, 2 + 2 s).
void solveAheadFixture(AheadFixture& f) {
    Eigen::Index clk[kSats], pb1[kSats], pb2[kSats];
    for (int s = 0; s < kSats; ++s) {
        clk[s] = f.est.registerClock(kSatName[s]);
        pb1[s] = f.est.registerPhaseBias(kSatName[s], "L1C");
        pb2[s] = f.est.registerPhaseBias(kSatName[s], "L2W");
    }
    f.est.beginEpoch();
    const Eigen::Index ns = f.est.numShared();
    const Eigen::Index nl = 1 + 2 * kSats;
    for (int r = 0; r < kStations; ++r) {
        Eigen::MatrixXd A_s = Eigen::MatrixXd::Zero(3 * kSats, ns);
        Eigen::MatrixXd A_r = Eigen::MatrixXd::Zero(3 * kSats, nl);
        Eigen::VectorXd w = Eigen::VectorXd::Ones(3 * kSats);
        Eigen::VectorXd y = Eigen::VectorXd::Zero(3 * kSats);
        Eigen::Index row = 0;
        for (int s = 0; s < kSats; ++s) {
            A_s(row, clk[s]) = -1.0;                         // code
            A_r(row, 0) = 1.0;
            w(row) = 4.0 + 0.5 * s;
            y(row) = 1.25 + 0.4 * r - 0.6 * s + 0.013 * r * s;
            ++row;
            A_s(row, clk[s]) = -1.0;                         // L1 phase
            A_s(row, pb1[s]) = 1.0;
            A_r(row, 0) = 1.0;
            A_r(row, 1 + 2 * s) = 1.0;
            w(row) = 1.0e4;
            y(row) = 0.35 - 0.15 * r + 0.25 * s + 0.007 * r * r;
            ++row;
            A_s(row, clk[s]) = -1.0;                         // L2 phase
            A_s(row, pb2[s]) = 1.0;
            A_r(row, 0) = 1.0;
            A_r(row, 2 + 2 * s) = 1.0;
            w(row) = 1.0e4;
            y(row) = -0.45 + 0.2 * r + 0.1 * s - 0.011 * s * s;
            ++row;
        }
        // A weak prior on every local keeps each local block regular.
        std::vector<Eigen::Index> locals;
        for (Eigen::Index c = 0; c < nl; ++c) locals.push_back(c);
        const NetworkNormalEquations::StationPrior prior{locals, Eigen::VectorXd::Constant(nl, 0.01),
                                                         Eigen::VectorXd::Constant(nl, 0.002 * (r + 1))};
        f.slot.push_back(f.est.addStation(A_s, A_r, w, y, prior));
    }
    f.datum = {{clk[0], 0.0}};
    f.other_datum = {{clk[1], 0.0}};
    f.x_s = f.est.solve(f.datum);
}

/// A station's block with its ambiguity pool: L1C and L2W of every satellite, at its own linearization points.
StationAssembly stationBlock(int r) {
    StationAssembly R;
    for (int s = 0; s < kSats; ++s) {
        R.pl_amb.push_back(PlAmb{1 + 2 * s, kSatName[s], "L1C", 0.30 - 0.05 * s + 0.01 * r, "", -1.0});
        R.pl_amb.push_back(PlAmb{2 + 2 * s, kSatName[s], "L2W", -0.20 + 0.04 * s - 0.02 * r, "", -1.0});
    }
    return R;
}

/// The epoch's inputs: roster names, blocks, kernel indices, the chain's tree arcs and signals.
struct AheadEpoch {
    std::vector<NetStation>                              stations;
    std::vector<StationAssembly>                         asm_res;
    std::vector<int>                                     est_index_of;
    std::set<std::tuple<int, std::string, std::string>>  tree_arcs;
    std::set<std::string>                                chain_signals{"G|L1C", "G|L2W"};
};

/// Station 2 has no kernel index; every arc of station 4 is a tree arc (no rows); station 6 names a kernel slot
/// that does not exist (the reconstruction throws); station 1 has one tree arc (G02 L1C).
void buildEpoch(const AheadFixture& f, AheadEpoch& e) {
    e.stations.resize(kStations);
    for (int r = 0; r < kStations; ++r) {
        e.stations[static_cast<std::size_t>(r)].name = "STA" + std::to_string(r);
        e.asm_res.push_back(stationBlock(r));
        e.est_index_of.push_back(static_cast<int>(f.slot[static_cast<std::size_t>(r)]));
    }
    e.est_index_of[2] = -1;
    e.est_index_of[6] = 99;
    for (int s = 0; s < kSats; ++s) e.tree_arcs.insert({4, kSatName[s], "L1C"});
    e.tree_arcs.insert({1, "G02", "L1C"});
}

/// The readings loop's computation of station @p i on the estimator (the serial path).
ChainChordStationAhead serialReading(const AheadFixture& f, const AheadEpoch& e, std::size_t i,
                                     const NetworkEstimator::Datum& datum) {
    ChainChordStationAhead s;
    s.cols = chainAmbColumns(e.asm_res[i]);
    s.rows = chainStationChordRows(static_cast<int>(i), e.stations[i].name, s.cols, e.tree_arcs, e.chain_signals,
                                   nullptr);
    if (s.rows.empty()) return s;
    s.ok = chainChordFloats(f.est, static_cast<std::size_t>(e.est_index_of[i]), f.x_s, datum, s.cols, s.rows,
                            s.filled, &s.xr);
    return s;
}

void expectSameReading(const ChainChordStationAhead& a, const ChainChordStationAhead& b, std::size_t i) {
    EXPECT_TRUE(a.cols == b.cols) << "station " << i;
    ASSERT_EQ(a.rows.size(), b.rows.size()) << "station " << i;
    for (std::size_t k = 0; k < a.rows.size(); ++k) {
        const ChainChordRow& p = a.rows[k];
        const ChainChordRow& q = b.rows[k];
        EXPECT_EQ(p.family, q.family) << i << " " << k;
        EXPECT_EQ(p.sat, q.sat) << i << " " << k;
        EXPECT_EQ(p.sig1, q.sig1) << i << " " << k;
        EXPECT_EQ(p.sig2, q.sig2) << i << " " << k;
        EXPECT_EQ(p.station, q.station) << i << " " << k;
        EXPECT_EQ(p.station_name, q.station_name) << i << " " << k;
        EXPECT_EQ(std::memcmp(&p.float_cyc_1, &q.float_cyc_1, sizeof(double)), 0) << i << " " << k;
        EXPECT_EQ(std::memcmp(&p.float_cyc_2, &q.float_cyc_2, sizeof(double)), 0) << i << " " << k;
        EXPECT_EQ(std::memcmp(&p.q11, &q.q11, sizeof(double)), 0) << i << " " << k;
        EXPECT_EQ(std::memcmp(&p.q12, &q.q12, sizeof(double)), 0) << i << " " << k;
        EXPECT_EQ(std::memcmp(&p.q22, &q.q22, sizeof(double)), 0) << i << " " << k;
    }
    EXPECT_EQ(a.filled, b.filled) << "station " << i;
    EXPECT_EQ(a.ok, b.ok) << "station " << i;
    ASSERT_EQ(a.xr.size(), b.xr.size()) << "station " << i;
    if (a.xr.size() > 0)
        EXPECT_EQ(std::memcmp(a.xr.data(), b.xr.data(), static_cast<std::size_t>(a.xr.size()) * sizeof(double)), 0)
            << "station " << i;
}

}  // namespace

TEST(RingFixReadingsAheadTest, EverySlotEqualsTheSerialLoopBitForBitAtAnyThreadCount) {
    const EigenOneThread pin;
    AheadFixture f;
    solveAheadFixture(f);
    AheadEpoch e;
    buildEpoch(f, e);
    Eigen::MatrixXd scratch;
    const Eigen::MatrixXd& frame = f.est.datumFrameShared(f.datum, scratch);
    const ChainChordAheadInputs in{f.est.normals(), frame, f.x_s, e.stations, e.asm_res, e.est_index_of,
                                   e.tree_arcs, e.chain_signals, nullptr};
    for (const int threads : {1, 2, 4, 7}) {
        std::vector<ChainChordStationAhead> slots;
        chainChordStationsAhead(in, threads, slots);
        ASSERT_EQ(slots.size(), static_cast<std::size_t>(kStations)) << threads;
        for (std::size_t i = 0; i < slots.size(); ++i) {
            SCOPED_TRACE("threads " + std::to_string(threads));
            const ChainChordStationAhead& a = slots[i];
            EXPECT_FALSE(a.error) << "station " << i;
            if (e.est_index_of[i] < 0) {   // not read: the slot stays empty
                EXPECT_TRUE(a.cols.empty());
                EXPECT_TRUE(a.rows.empty());
                EXPECT_EQ(a.kernel_calls, 0);
                continue;
            }
            expectSameReading(a, serialReading(f, e, i, f.datum), i);
        }
    }
}

TEST(RingFixReadingsAheadTest, TheEdgeStationsReadAsTheSerialLoopReadsThem) {
    const EigenOneThread pin;
    AheadFixture f;
    solveAheadFixture(f);
    AheadEpoch e;
    buildEpoch(f, e);
    Eigen::MatrixXd scratch;
    const ChainChordAheadInputs in{f.est.normals(), f.est.datumFrameShared(f.datum, scratch), f.x_s, e.stations,
                                   e.asm_res, e.est_index_of, e.tree_arcs, e.chain_signals, nullptr};
    std::vector<ChainChordStationAhead> slots;
    chainChordStationsAhead(in, 4, slots);
    // A full station: three chord rows, all filled, two kernel calls.
    EXPECT_TRUE(slots[0].ok);
    EXPECT_EQ(slots[0].rows.size(), 3u);
    EXPECT_EQ(slots[0].filled, std::vector<char>(3, 1));
    EXPECT_EQ(slots[0].kernel_calls, 2);
    // One tree arc: G02 has no chord row at station 1.
    ASSERT_EQ(slots[1].rows.size(), 2u);
    EXPECT_EQ(slots[1].rows[0].sat, "G01");
    EXPECT_EQ(slots[1].rows[1].sat, "G03");
    // Every arc a tree arc: no rows, no kernel call, not ok (the loop skips the station).
    EXPECT_TRUE(slots[4].rows.empty());
    EXPECT_EQ(slots[4].kernel_calls, 0);
    EXPECT_FALSE(slots[4].ok);
    // A kernel slot that does not exist: the reconstruction throws, the call returns false after one kernel
    // call with nothing filled, as chainChordFloats does.
    EXPECT_FALSE(slots[6].ok);
    EXPECT_FALSE(slots[6].error);
    EXPECT_EQ(slots[6].kernel_calls, 1);
    EXPECT_EQ(slots[6].filled, std::vector<char>(3, 0));
    EXPECT_EQ(slots[6].xr.size(), 0);
    expectSameReading(slots[6], serialReading(f, e, 6, f.datum), 6);
}

TEST(RingFixReadingsAheadTest, OnFrameEqualsTheEstimatorsCallForTheSolveDatumAndAnother) {
    const EigenOneThread pin;
    AheadFixture f;
    solveAheadFixture(f);
    AheadEpoch e;
    buildEpoch(f, e);
    for (const NetworkEstimator::Datum* datum : {&f.datum, &f.other_datum}) {
        Eigen::MatrixXd scratch;
        const Eigen::MatrixXd& frame = f.est.datumFrameShared(*datum, scratch);
        for (const std::size_t i : {std::size_t{0}, std::size_t{3}, std::size_t{7}}) {
            const ChainChordStationAhead serial = serialReading(f, e, i, *datum);
            ChainChordStationAhead own;
            own.cols = chainAmbColumns(e.asm_res[i]);
            own.rows = chainStationChordRows(static_cast<int>(i), e.stations[i].name, own.cols, e.tree_arcs,
                                             e.chain_signals, nullptr);
            own.ok = chainChordFloatsOnFrame(f.est.normals(), frame, static_cast<std::size_t>(e.est_index_of[i]),
                                             f.x_s, own.cols, own.rows, own.filled, &own.xr, &own.kernel_calls);
            EXPECT_TRUE(own.ok);
            EXPECT_EQ(own.kernel_calls, 2);
            expectSameReading(own, serial, i);
        }
    }
    // The two datums give two frames: the comparison above covers both of the estimator's frame paths.
    Eigen::MatrixXd s1, s2;
    const Eigen::MatrixXd a = f.est.datumFrameShared(f.datum, s1);
    const Eigen::MatrixXd b = f.est.datumFrameShared(f.other_datum, s2);
    EXPECT_FALSE(a.isApprox(b));
}
