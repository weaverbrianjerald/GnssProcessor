/**
 * @file test_network_chord_float_reuse.cpp
 * @brief The chain frame's chord table takes the ring fix's chord floats of the same epoch only for the same
 *        request, and then gets exactly what chainChordFloats gives (network/ar/RingFix.hpp, RingFixChordFloats).
 *
 * The fixture is a small dual-band network solved once: two satellites with a clock and an L1C and an L2W phase
 * bias each on the border; three stations with a receiver clock and the four ambiguities as locals.  The contracts:
 *  - a station's rows recalled from the record equal, bit for bit, the rows of a second chainChordFloats call on
 *    the same inputs, with the same fill flags and return value;
 *  - another epoch, another station or kernel slot, another row order or row count is not answered (nothing is
 *    written), so the chord table computes it again;
 *  - a row the call left unfilled keeps its values.
 */
#include <gtest/gtest.h>

#include "network/ar/RingFix.hpp"
#include "network/assembly/Contributions.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/solve/ChainChordTable.hpp"
#include "network/solve/ChainFrame.hpp"
#include "network/solve/Estimator.hpp"
#include "network/solve/NormalEquations.hpp"

#include <Eigen/Dense>

#include <string>
#include <vector>

using namespace GnssProcessor;

namespace {

/// The solved fixture: the estimator, its shared estimate and datum, and the kernel slot of each station.
struct ChordFixture {
    NetworkEstimator        est;
    Eigen::VectorXd         x_s;
    NetworkEstimator::Datum datum;
    std::vector<std::size_t> slot;
};

/// Locals: 0 receiver clock, 1 G01 L1C, 2 G01 L2W, 3 G02 L1C, 4 G02 L2W.
void solveChordFixture(ChordFixture& f) {
    const char* sats[2] = {"G01", "G02"};
    Eigen::Index clk[2], pb1[2], pb2[2];
    for (int s = 0; s < 2; ++s) {
        clk[s] = f.est.registerClock(sats[s]);
        pb1[s] = f.est.registerPhaseBias(sats[s], "L1C");
        pb2[s] = f.est.registerPhaseBias(sats[s], "L2W");
    }
    f.est.beginEpoch();
    const Eigen::Index ns = f.est.numShared();
    for (int r = 0; r < 3; ++r) {
        Eigen::MatrixXd A_s = Eigen::MatrixXd::Zero(6, ns);
        Eigen::MatrixXd A_r = Eigen::MatrixXd::Zero(6, 5);
        Eigen::VectorXd w = Eigen::VectorXd::Ones(6);
        Eigen::VectorXd y = Eigen::VectorXd::Zero(6);
        Eigen::Index row = 0;
        for (int s = 0; s < 2; ++s) {
            A_s(row, clk[s]) = -1.0;                         // code
            A_r(row, 0) = 1.0;
            w(row) = 4.0;
            y(row) = 1.25 + 0.4 * r - 0.6 * s;
            ++row;
            A_s(row, clk[s]) = -1.0;                         // L1 phase
            A_s(row, pb1[s]) = 1.0;
            A_r(row, 0) = 1.0;
            A_r(row, 1 + 2 * s) = 1.0;
            w(row) = 1.0e4;
            y(row) = 0.35 - 0.15 * r + 0.25 * s;
            ++row;
            A_s(row, clk[s]) = -1.0;                         // L2 phase
            A_s(row, pb2[s]) = 1.0;
            A_r(row, 0) = 1.0;
            A_r(row, 2 + 2 * s) = 1.0;
            w(row) = 1.0e4;
            y(row) = -0.45 + 0.2 * r + 0.1 * s;
            ++row;
        }
        // A weak prior on every local keeps each local block regular.
        const NetworkNormalEquations::StationPrior prior{{0, 1, 2, 3, 4}, Eigen::VectorXd::Constant(5, 0.01),
                                                         Eigen::VectorXd::Constant(5, 0.002 * (r + 1))};
        f.slot.push_back(f.est.addStation(A_s, A_r, w, y, prior));
    }
    f.datum = {{clk[0], 0.0}};
    f.x_s = f.est.solve(f.datum);
}

ChainAmbColumns chordColumns() {
    return {{{"G01", "L1C"}, {1, 0.30}}, {{"G01", "L2W"}, {2, -0.20}},
            {{"G02", "L1C"}, {3, 0.10}}, {{"G02", "L2W"}, {4, 0.05}}};
}

ChainChordRow chordRow(const std::string& sat) {
    ChainChordRow r;
    r.sat = sat;
    r.sig1 = "L1C";
    r.sig2 = "L2W";
    r.station = 1;
    r.station_name = "STA1";
    return r;
}

void expectSameFloats(const std::vector<ChainChordRow>& a, const std::vector<ChainChordRow>& b) {
    ASSERT_EQ(a.size(), b.size());
    for (std::size_t k = 0; k < a.size(); ++k) {
        EXPECT_EQ(a[k].float_cyc_1, b[k].float_cyc_1) << k;
        EXPECT_EQ(a[k].float_cyc_2, b[k].float_cyc_2) << k;
        EXPECT_EQ(a[k].q11, b[k].q11) << k;
        EXPECT_EQ(a[k].q12, b[k].q12) << k;
        EXPECT_EQ(a[k].q22, b[k].q22) << k;
    }
}

}  // namespace

TEST(NetworkChordFloatReuseTest, TheRecalledRowsEqualASecondCallBitForBit) {
    ChordFixture f;
    solveChordFixture(f);
    const ChainAmbColumns cols = chordColumns();

    // The ring fix's call, recorded.
    std::vector<ChainChordRow> first{chordRow("G01"), chordRow("G02")};
    std::vector<char> first_filled;
    const bool first_ok = chainChordFloats(f.est, f.slot[1], f.x_s, f.datum, cols, first, first_filled);
    ASSERT_TRUE(first_ok);
    ASSERT_EQ(first_filled, std::vector<char>({1, 1}));
    RingFixChordFloats m;
    ringFixChordFloatsOpen(m, 2313, 259230.0);
    ringFixChordFloatsRecord(m, 1, f.slot[1], first, first_ok, first_filled);

    // The chord table's own call on the same inputs, and the recall.
    std::vector<ChainChordRow> direct{chordRow("G01"), chordRow("G02")};
    std::vector<char> direct_filled;
    const bool direct_ok = chainChordFloats(f.est, f.slot[1], f.x_s, f.datum, cols, direct, direct_filled);
    std::vector<ChainChordRow> recalled{chordRow("G01"), chordRow("G02")};
    std::vector<char> recalled_filled;
    bool recalled_ok = false;
    ASSERT_TRUE(ringFixChordFloatsRecall(m, 2313, 259230.0, 1, f.slot[1], recalled, recalled_filled, recalled_ok));
    EXPECT_EQ(recalled_ok, direct_ok);
    EXPECT_EQ(recalled_filled, direct_filled);
    expectSameFloats(recalled, direct);
    EXPECT_NE(recalled[0].q11, 0.0);   // the floats are real, not defaults
}

TEST(NetworkChordFloatReuseTest, AnotherRequestIsNotAnswered) {
    ChordFixture f;
    solveChordFixture(f);
    const ChainAmbColumns cols = chordColumns();
    std::vector<ChainChordRow> rec{chordRow("G01"), chordRow("G02")};
    std::vector<char> filled;
    const bool ok = chainChordFloats(f.est, f.slot[1], f.x_s, f.datum, cols, rec, filled);
    RingFixChordFloats m;
    ringFixChordFloatsOpen(m, 2313, 259230.0);
    ringFixChordFloatsRecord(m, 1, f.slot[1], rec, ok, filled);

    auto untouched = [&](std::vector<ChainChordRow> rows, int week, double tow, int station, std::size_t est_idx) {
        const std::vector<ChainChordRow> before = rows;
        std::vector<char> got_filled{7};
        bool got_ok = true;
        EXPECT_FALSE(ringFixChordFloatsRecall(m, week, tow, station, est_idx, rows, got_filled, got_ok));
        expectSameFloats(rows, before);
        EXPECT_EQ(got_filled, std::vector<char>({7}));
        EXPECT_TRUE(got_ok);
    };
    untouched({chordRow("G01"), chordRow("G02")}, 2313, 259260.0, 1, f.slot[1]);   // another epoch
    untouched({chordRow("G01"), chordRow("G02")}, 2314, 259230.0, 1, f.slot[1]);   // another week
    untouched({chordRow("G01"), chordRow("G02")}, 2313, 259230.0, 2, f.slot[1]);   // another station
    untouched({chordRow("G01"), chordRow("G02")}, 2313, 259230.0, 1, f.slot[2]);   // another kernel slot
    untouched({chordRow("G02"), chordRow("G01")}, 2313, 259230.0, 1, f.slot[1]);   // another order
    untouched({chordRow("G01")}, 2313, 259230.0, 1, f.slot[1]);                    // another count
    ChainChordRow other = chordRow("G01");
    other.sig2 = "L5Q";
    untouched({other, chordRow("G02")}, 2313, 259230.0, 1, f.slot[1]);             // another pair

    // A new epoch's record drops the stations of the last one.
    ringFixChordFloatsOpen(m, 2313, 259260.0);
    untouched({chordRow("G01"), chordRow("G02")}, 2313, 259260.0, 1, f.slot[1]);
}

// The chain's chord table asks with the ring fix's own families.  Without them a station with a BeiDou link asks for a shorter
// list, and nothing of the epoch's floats is taken, not even for its GPS links.
TEST(NetworkChordFloatReuseTest, TheChordTableAsksForTheRingFixesOwnList) {
    const std::set<std::string> signals{"G|L1C", "G|L2W", "C|L2I", "C|L6I"};
    ChainAmbColumns cols;
    for (const char* sig : {"L1C", "L2W"}) cols[{"G01", sig}] = {0, 0.0};
    for (const char* sig : {"L2I", "L6I"}) cols[{"C21", sig}] = {0, 0.0};
    NetworkRingFix rf;
    EXPECT_EQ(rf.formedPairs(), nullptr);   // the rule alone
    rf.configured_pairs = {{'C', {{"L2I", "L6I"}}}};
    EXPECT_EQ(rf.formedPairs(), nullptr);   // named, but not formed
    rf.form_configured_pairs = true;
    std::vector<ChainChordRow> asked = chainStationChordRows(1, "AAAA", cols, {}, signals, rf.formedPairs());
    ASSERT_EQ(asked.size(), 2u);   // C21 and G01

    RingFixChordFloats m;
    ringFixChordFloatsOpen(m, 2313, 259230.0);
    ringFixChordFloatsRecord(m, 1, 0, asked, true, {1, 1});
    std::vector<char> filled;
    bool ok = false;
    std::vector<ChainChordRow> table = chainStationChordRows(1, "AAAA", cols, {}, signals, rf.formedPairs());
    EXPECT_TRUE(ringFixChordFloatsRecall(m, 2313, 259230.0, 1, 0, table, filled, ok));
    std::vector<ChainChordRow> without = chainStationChordRows(1, "AAAA", cols, {}, signals, nullptr);
    ASSERT_EQ(without.size(), 1u);   // G01 alone
    EXPECT_FALSE(ringFixChordFloatsRecall(m, 2313, 259230.0, 1, 0, without, filled, ok));
}

TEST(NetworkChordFloatReuseTest, AnUnfilledRowKeepsItsValues) {
    RingFixChordFloats m;
    ringFixChordFloatsOpen(m, 2313, 259230.0);
    std::vector<ChainChordRow> rec{chordRow("G01"), chordRow("G02")};
    rec[0].float_cyc_1 = 1.5;
    rec[0].q11 = 0.25;
    rec[1].float_cyc_1 = 9.0;   // the call left this row unfilled: never copied
    ringFixChordFloatsRecord(m, 1, 0, rec, true, {1, 0});

    std::vector<ChainChordRow> rows{chordRow("G01"), chordRow("G02")};
    rows[1].float_cyc_1 = -3.0;
    std::vector<char> filled;
    bool ok = false;
    ASSERT_TRUE(ringFixChordFloatsRecall(m, 2313, 259230.0, 1, 0, rows, filled, ok));
    EXPECT_TRUE(ok);
    EXPECT_EQ(filled, std::vector<char>({1, 0}));
    EXPECT_EQ(rows[0].float_cyc_1, 1.5);
    EXPECT_EQ(rows[0].q11, 0.25);
    EXPECT_EQ(rows[1].float_cyc_1, -3.0);
}
