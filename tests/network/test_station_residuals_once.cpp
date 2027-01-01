/**
 * @file test_station_residuals_once.cpp
 * @brief Every station's residuals formed once on a solve and read by the checks of the within-epoch
 *        tier (network/solve/StationResiduals.hpp).
 *
 * The checks formed them each for itself before.  What is pinned here:
 *  1. the held residuals are the bytes each check formed, for every station, at 1, 2, 4 and 10 threads;
 *     a probe shows that more than one thread really ran, and without a second processor the cases skip;
 *  2. a station whose local solution throws is skipped by every check, the others stand;
 *  3. residuals that were dropped cannot be read, and residuals held for another solution than the one
 *     asked for are formed anew and counted (the second line of defence);
 *  4. in the tier itself, four ways in which the solve changes between two checks.  What each case
 *     can catch:
 *     - a re-solve: a value kept past it, in the sigma0 assessment that follows;
 *     - a re-solve that is undone, every station back in: a value kept past the gross-line re-solve that
 *       comes later.  Not a value kept past the undo: the restored solution has the bytes of the first;
 *     - a re-solve that is undone with a station left out: a value kept past the undo, in the gross-line
 *       check that reads it, since the solution without that station is another one;
 *     - an opened station position: a value kept past the re-solve that opened it.
 *     The second line of defence would mend such a value, so each case also asks that it had nothing to
 *     do: its count is 0 as long as the replay drops the residuals.
 */
#include <gtest/gtest.h>

#include "network/qc/GrossLos.hpp"
#include "network/qc/Raim.hpp"
#include "network/qc/RaimWithinEpoch.hpp"
#include "network/solve/SolveGlue.hpp"
#include "network/solve/StationResiduals.hpp"
#include "network/assembly/Contributions.hpp"
#include "network/state/Entities.hpp"
#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "../support/NetworkTestRun.hpp"
#include "../support/TestTempDir.hpp"

#include <Eigen/Dense>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#ifdef _OPENMP
#include <omp.h>
#endif

using namespace GnssProcessor;

namespace {

namespace fs = std::filesystem;

constexpr int kR = 9;            ///< Stations.
constexpr int kS = 7;            ///< Satellites.
constexpr int kLone = 4;         ///< The station that alone tracks the last satellite, when the bed asks for it.
constexpr int kFaultSta = 2;     ///< The station of the gross code error.
constexpr int kFaultSat = 3;     ///< Its satellite.
constexpr int kMoved = 6;        ///< The station whose antenna moved.
constexpr double kPhaseW = 1.0e4;   ///< 1 cm: loose enough that a re-solve with code rows left out keeps the block definite.

std::string satId(int s) {
    char id[8];
    std::snprintf(id, sizeof(id), "G%02d", s + 1);
    return id;
}

/// What one bed plants.
struct Plant {
    bool gross{false};    ///< 40 m on both code rows of one line of sight.
    bool lone{false};     ///< One station alone tracks the last satellite and its phases are far off.
    bool moved{false};    ///< One station's antenna is 5 cm from its held place.
};

/// One station's block: code and phase on two bands per line of sight, a receiver clock, a slant ionosphere
/// per line of sight, an ambiguity per phase (carried at 2 mm), and a height held by a prior row.
StationAssembly block(int r, const std::vector<Eigen::Index>& clk, Eigen::Index n_shared, const Plant& p) {
    const double g = std::pow(1575.42 / 1227.60, 2);
    std::vector<int> sats;
    for (int s = 0; s < kS; ++s)
        if (!p.lone || s != kS - 1 || r == kLone) sats.push_back(s);
    const int n = static_cast<int>(sats.size());
    const Eigen::Index up = 1 + 3 * n, rows = 4 * n + 1;
    StationAssembly R;
    R.ok = true;
    R.A_s = Eigen::MatrixXd::Zero(rows, n_shared);
    R.A_r = Eigen::MatrixXd::Zero(rows, up + 1);
    R.w = Eigen::VectorXd::Ones(rows);
    R.y = Eigen::VectorXd::Zero(rows);
    Eigen::Index row = 0;
    for (int k = 0; k < n; ++k) {
        const int s = sats[static_cast<std::size_t>(k)];
        const double geo = 0.3 + 0.6 * std::abs(std::sin(1.7 * r + 2.3 * s));   // the height's partial
        const double iono = 1.0 + 0.5 * r + 0.25 * s, base = 3.0 * r - 4.0 - 1.5 * s;
        for (int o = 0; o < 4; ++o) {
            const bool phase = o >= 2;
            const double gi = (phase ? -1.0 : 1.0) * (o % 2 == 0 ? 1.0 : g);
            R.A_s(row, clk[static_cast<std::size_t>(s)]) = -1.0;
            R.A_r(row, 0) = 1.0;
            R.A_r(row, 1 + k) = gi;
            R.A_r(row, up) = geo * 0.5;   // under the pool's 0.5
            R.y(row) = base + gi * iono + (!phase ? 0.4 : p.lone ? 0.03 : 0.15) * std::sin(12.9 * r + 78.2 * s + 37.7 * o);
            if (!phase && p.gross && r == kFaultSta && s == kFaultSat) R.y(row) += 40.0;   // the other lines of sight stay under the 12 m bound
            if (p.moved && r == kMoved) R.y(row) += 0.05 * geo * 0.5;
            if (phase) {
                const Eigen::Index amb = 1 + n * (o - 1) + k;
                const std::string sig = o == 2 ? "L1C" : "L2W";
                R.A_r(row, amb) = 1.0;
                R.w(row) = kPhaseW;
                if (p.lone && r == kLone) R.y(row) += (k % 2 == 0 ? 0.5 : -0.5) * (1.0 + 0.1 * k);
                R.pl_amb.push_back(PlAmb{amb, satId(s), sig, 0.0, satId(s) + "_" + sig});
            }
            R.row_tags.push_back(makeRowTag(phase ? ContributionKind::DataPhase : ContributionKind::DataCode,
                                            satId(s), o == 0 ? "C1C" : o == 1 ? "C2W" : o == 2 ? "L1C" : "L2W"));
            ++row;
        }
    }
    R.A_r(row, up) = 1.0;
    R.w(row) = 1.0e6;   // the held height
    R.row_tags.push_back(RowTag{ContributionKind::RxPositionPrior, {}, {}});
    R.pos_prior_row[2] = row;
    R.carry_dNrr = Eigen::VectorXd::Constant(2 * n, 1.0 / (0.002 * 0.002));
    R.carry_dur = Eigen::VectorXd::Zero(2 * n);
    for (int k = 0; k < 2 * n; ++k) R.carry_cols.push_back(1 + n + k);
    return R;
}

/// The bytes of a vector.
bool sameBytes(const Eigen::VectorXd& a, const Eigen::VectorXd& b) {
    return a.size() == b.size()
           && (a.size() == 0 || std::memcmp(a.data(), b.data(), static_cast<std::size_t>(a.size()) * sizeof(double)) == 0);
}

/// A run with its epoch assembled and solved once, as stage 13 receives it.
struct Bed {
    std::unique_ptr<LogManager> lm{std::make_unique<LogManager>()};
    std::unique_ptr<NetworkTestRun> fx;
    std::vector<Eigen::Index> clk;
    std::vector<int> idx;
    SolveDatum datum;
    Eigen::VectorXd x;
    WithinEpochOutcome we;
    NetworkPostFitHandoff handoff;

    /// @param trigger The tier's sigma0 trigger: a large one leaves the re-solve to the gross-line class.
    Bed(const Plant& p, double trigger) {
        GnssConfig cfg;
        const fs::path f = gnss_test::tempDir() / "sro_cfg.json";
        {
            std::ofstream o(f);
            o << "{ \"processing\": { \"mode\": \"ppp-rtk-network\", \"active_systems\": [ \"GPS\" ],"
                 " \"signal_priorities\": { \"GPS\": \"WC\" } },\n"
                 "  \"network\": { \"clock_datum_station\": \"STA1\", \"raim_within_epoch\": true,"
                 " \"raim_sigma0_trigger\": " << trigger << ",\n"
                 "    \"gross_los_screen\": true, \"gross_los_min_rows_rule\": \"available\","
                 " \"gross_los_emit_exclude\": true, \"gross_los_emit_edges\": true,"
                 " \"gross_los_cold_bound_m\": 12.0, \"gross_los_tested_edges\": true,\n"
                 "    \"stations\": [ { \"name\": \"STA1\", \"position_ecef\": [ -2493304.99, -4655214.79, 3565497.67 ] },"
                 " { \"name\": \"STA2\", \"position_ecef\": [ -2281621.75, -1453585.08, 5756964.89 ] } ] } }\n";
        }
        EXPECT_TRUE(cfg.loadFromJson(f, *lm));
        fx = std::make_unique<NetworkTestRun>(cfg);
        for (int r = 0; r < kR; ++r) {
            NetStation st;
            st.name = "S" + std::to_string(r);
            fx->setup().stations.push_back(std::move(st));
        }
        for (int s = 0; s < kS; ++s) clk.push_back(fx->est().registerClock(satId(s)));
        datum.plan.shared_datum = {{clk[0], 0.0}};
        NetworkEpoch& e = fx->newEpoch(GnssTime{2420, 172800.0 + 17 * 30.0});
        e.clock = EpochClock{30.0, TimeUtils::continuousGpsSeconds(e.se.time), true};
        NetworkEstimator& est = fx->est();
        est.beginEpoch();
        for (int r = 0; r < kR; ++r) e.assembly.asm_res.push_back(block(r, clk, est.numShared(), p));
        for (const StationAssembly& R : e.assembly.asm_res) {
            idx.push_back(static_cast<int>(est.addStation(R.A_s, R.A_r, R.w, R.y)));
            est.addStationPrior(static_cast<std::size_t>(idx.back()), R.carry_cols, R.carry_dNrr, R.carry_dur);
        }
        x = est.solve(datum.plan.shared_datum);
    }

    /// Stage 13 on this epoch.
    EpochAction adapt() {
        NetworkEpoch& e = fx->ep();
        return networkWithinEpochAdapt(fx->run(), e, datum, x, e.ws, idx, e.dd_build, handoff, we, e.events);
    }

    /// One station's residuals as each check formed them for itself.
    Eigen::VectorXd own(int r) {
        const StationAssembly& R = fx->ep().assembly.asm_res[static_cast<std::size_t>(r)];
        const Eigen::VectorXd x_r = fx->est().reconstructStation(static_cast<std::size_t>(idx[static_cast<std::size_t>(r)]), x);
        return R.y - R.A_s * x - R.A_r * x_r;
    }

    StationResiduals formed() {
        StationResiduals out;
        networkFormStationResiduals(fx->run(), fx->ep(), idx, x, out);
        return out;
    }

    /// The tier's sigma0 on the solve that stands, from residuals formed here.
    double sigma0() {
        std::vector<double> pool;
        for (int r = 0; r < kR; ++r) {
            if (idx[static_cast<std::size_t>(r)] < 0) continue;
            const StationAssembly& R = fx->ep().assembly.asm_res[static_cast<std::size_t>(r)];
            const Eigen::VectorXd v = own(r);
            for (const PlAmb& a : R.pl_amb)
                for (Eigen::Index i = 0; i < v.size(); ++i)
                    if (std::abs(R.A_r(i, a.col)) > 0.5) pool.push_back(std::abs(v(i)) * std::sqrt(R.w(i)));
        }
        std::nth_element(pool.begin(), pool.begin() + static_cast<std::ptrdiff_t>(pool.size() / 2), pool.end());
        return std::max(1.0, 1.4826 * pool[pool.size() / 2]);
    }
};

/// The threads a parallel region gets when it asks for @p n as the forming does.
int teamSize(int n) {
    int team = 0;
    #pragma omp parallel num_threads(n) reduction(+ : team)
    team += 1;
    return team;
}

/// True when more than one thread can be shown here.
bool threadsCanRun() {
#ifdef _OPENMP
    return omp_get_num_procs() > 1;
#else
    return false;
#endif
}

}  // namespace

// ---------------------------------------------------------------- 1. the same bytes at any thread count
TEST(StationResidualsOnce, TheHeldResidualsAreTheBytesEachCheckFormed) {
    Bed b(Plant{true, false, false}, 1.0e9);
    std::vector<Eigen::VectorXd> want;
    for (int r = 0; r < kR; ++r) want.push_back(b.own(r));
    for (const int n : {1, 2, 4, 10}) {
        if (n > 1 && !threadsCanRun()) GTEST_SKIP() << "one thread alone was compared: no second processor or no OpenMP";
        if (n > 1) ASSERT_GT(teamSize(n), 1) << n << " threads asked, one ran";
        b.fx->setup().parallel_on = n > 1;
        b.fx->setup().n_threads = n;
        for (int rep = 0; rep < 20; ++rep) {
            const StationResiduals got = b.formed();
            ASSERT_TRUE(got.held);
            ASSERT_EQ(got.slots.size(), static_cast<std::size_t>(kR));
            for (int r = 0; r < kR; ++r) {
                const Eigen::VectorXd* v = got.read(static_cast<std::size_t>(r), b.fx->est().normals());
                ASSERT_NE(v, nullptr) << n << " threads, station " << r;
                ASSERT_TRUE(sameBytes(*v, want[static_cast<std::size_t>(r)])) << n << " threads, station " << r;
            }
        }
    }
}

// ---------------------------------------------------------------- 2. a station without a solution
TEST(StationResidualsOnce, AStationWhoseSolutionThrowsIsSkippedByEveryCheck) {
    Bed b(Plant{true, false, false}, 1.0e9);
    ASSERT_EQ(networkGrossLosDeclaringNow(b.fx->run(), b.fx->ep(), b.formed()).size(), 1u);
    ASSERT_EQ(networkRaimStationProminence(b.fx->run(), b.fx->ep(), b.idx, b.formed(), b.datum.plan.shared_datum)
                  .count(kFaultSta), 1u);

    std::vector<int>& idx = b.idx;
    idx[kFaultSta] = 99;   // no such slot: the reconstruction throws
    EXPECT_THROW(b.fx->est().reconstructStation(99, b.x), std::out_of_range);
    for (const bool parallel : {false, true}) {
        b.fx->setup().parallel_on = parallel;
        b.fx->setup().n_threads = parallel ? 4 : 1;
        const StationResiduals got = b.formed();
        EXPECT_TRUE(got.held);
        EXPECT_EQ(got.slots[kFaultSta].at, StationResiduals::At::NoSolution);
        for (int r = 0; r < kR; ++r)
            EXPECT_EQ(got.read(static_cast<std::size_t>(r), b.fx->est().normals()) == nullptr, r == kFaultSta) << r;
        EXPECT_TRUE(networkGrossLosDeclaringNow(b.fx->run(), b.fx->ep(), got).empty());
        const auto prom = networkRaimStationProminence(b.fx->run(), b.fx->ep(), idx, got, b.datum.plan.shared_datum);
        EXPECT_EQ(prom.count(kFaultSta), 0u);
        EXPECT_EQ(prom.size(), static_cast<std::size_t>(kR - 1));
    }
    idx[kFaultSta] = -1;   // not in the solve at all
    EXPECT_EQ(b.formed().slots[kFaultSta].at, StationResiduals::At::Absent);
}

// ---------------------------------------------------------------- 3. a dropped value is not read
TEST(StationResidualsOnce, DroppedResidualsCannotBeRead) {
    Bed b(Plant{}, 1.0e9);
    EXPECT_THROW(StationResiduals{}.read(0, b.fx->est().normals()), std::logic_error);
    StationResiduals got = b.formed();
    EXPECT_NE(got.read(0, b.fx->est().normals()), nullptr);
    got.drop();
    EXPECT_THROW(got.read(0, b.fx->est().normals()), std::logic_error);
}

TEST(StationResidualsOnce, ResidualsOfAnotherSolutionAreFormedAnewAndCounted) {
    Bed b(Plant{true, false, false}, 1.0e9);
    StationResiduals resid;
    long long stale = 0;
    const auto expectOwn = [&](const char* when) {
        const StationResiduals& got = networkStationResidualsOn(b.fx->run(), b.fx->ep(), b.idx, b.x, resid, stale);
        EXPECT_EQ(&got, &resid) << when;
        for (int r = 0; r < kR; ++r) {
            const Eigen::VectorXd* v = got.read(static_cast<std::size_t>(r), b.fx->est().normals());
            ASSERT_NE(v, nullptr) << when << ", station " << r;
            EXPECT_TRUE(sameBytes(*v, b.own(r))) << when << ", station " << r;
        }
    };
    expectOwn("formed");
    const double* kept = resid.slots[0].v.data();
    expectOwn("read again");
    EXPECT_EQ(resid.slots[0].v.data(), kept) << "the same solution is not formed twice";
    EXPECT_EQ(stale, 0);

    const Eigen::VectorXd before = resid.slots[0].v;
    b.x(1) += 0.25;   // another solution, and nobody dropped the residuals
    expectOwn("the solution changed without a drop");
    EXPECT_FALSE(sameBytes(resid.slots[0].v, before)) << "the case cannot tell a kept value from a new one";
    EXPECT_EQ(stale, 1);
    expectOwn("read again after the change");
    EXPECT_EQ(stale, 1);

    resid.drop();   // the rule: a change that drops them is not counted
    b.x(1) -= 0.5;
    expectOwn("the solution changed with a drop");
    EXPECT_EQ(stale, 1);
}

// ---------------------------------------------------------------- 4. the tier: a re-solve between two checks
TEST(StationResidualsOnce, TheCheckAfterAReSolveReadsTheNewSolve) {
    Bed b(Plant{true, false, false}, 1.0e9);
    const Eigen::VectorXd x_first = b.x;
    const double first = b.sigma0();
    const std::vector<GrossLosLeftOut> declaring = networkGrossLosDeclaringNow(b.fx->run(), b.fx->ep(), b.formed());
    ASSERT_EQ(b.adapt(), EpochAction::Proceed);

    EXPECT_EQ(b.we.n_adapt, 1);
    EXPECT_EQ(b.fx->ctx().counters.gross_los.te_resolves, 1);
    EXPECT_EQ(b.fx->ctx().counters.we_resid_stale, 0) << "the replay did not drop the residuals";
    EXPECT_FALSE(sameBytes(b.x, x_first));
    // The gross-line check read the first solve, the assessment after the re-solve the second.
    const auto& handed = b.fx->ep().events.solve.we_gross_los;
    ASSERT_EQ(handed.size(), 1u);
    ASSERT_EQ(declaring.size(), 1u);
    EXPECT_EQ(handed[0].verdict.v_abs_max, declaring[0].verdict.v_abs_max);
    EXPECT_EQ(b.fx->ep().events.solve.ep_sigma0_first, first);
    EXPECT_EQ(b.we.sigma0_adapt, b.sigma0());
    EXPECT_NE(b.we.sigma0_adapt, first) << "the case cannot tell a kept value from a new one";
}

TEST(StationResidualsOnce, AnUndoneReSolveLeavesNoOldValue) {
    // The lone station stands out and is excluded; its satellite then has no data, the re-solve throws and is
    // undone.  The gross-line check reads the restored solve, its own re-solve follows.
    Bed b(Plant{true, true, false}, 1.05);
    const double first = b.sigma0();
    const std::vector<GrossLosLeftOut> declaring = networkGrossLosDeclaringNow(b.fx->run(), b.fx->ep(), b.formed());
    ASSERT_EQ(declaring.size(), 1u);
    ASSERT_GT(first, 1.05) << "the trigger has to fire";
    ASSERT_EQ(b.adapt(), EpochAction::Proceed);

    EXPECT_EQ(b.fx->ctx().counters.we_resolve_failed, 1);
    EXPECT_EQ(b.fx->ctx().counters.we_resolve_fail_at, "shared system");   // the satellite's clock without data
    EXPECT_EQ(b.fx->ctx().counters.we_undo_sta_dropped, 0);
    EXPECT_EQ(b.fx->ctx().counters.we_resid_stale, 0) << "the replay did not drop the residuals";
    EXPECT_EQ(b.fx->ctx().counters.gross_los.te_resolves, 1);
    const auto& handed = b.fx->ep().events.solve.we_gross_los;
    ASSERT_EQ(handed.size(), 1u);
    EXPECT_EQ(handed[0].station, kFaultSta);
    EXPECT_EQ(handed[0].verdict.v_abs_max, declaring[0].verdict.v_abs_max);
    EXPECT_EQ(b.we.sigma0_adapt, b.sigma0());
    EXPECT_NE(b.we.sigma0_adapt, first) << "the case cannot tell a kept value from a new one";
}

TEST(StationResidualsOnce, AnUndoThatLeavesAStationOutIsSeen) {
    // One station's carried prior names a column its block does not have, from after the first solve on: every
    // replay throws at that station, so the re-solve is undone and the undo leaves the station out.
    constexpr int kLeftOut = 7;
    const Plant p{true, true, false};
    Bed b(p, 1.05);
    ASSERT_GT(b.sigma0(), 1.05) << "the trigger has to fire";
    const std::vector<GrossLosLeftOut> first = networkGrossLosDeclaringNow(b.fx->run(), b.fx->ep(), b.formed());
    ASSERT_EQ(first.size(), 1u);

    // What the gross-line check has to read after the undo: the same epoch solved without the station.
    Bed without(p, 1.05);
    NetworkEstimator& est = without.fx->est();
    est.beginEpoch();
    for (int r = 0; r < kR; ++r) {
        int& slot = without.idx[static_cast<std::size_t>(r)];
        slot = -1;
        if (r == kLeftOut) continue;
        const StationAssembly& R = without.fx->ep().assembly.asm_res[static_cast<std::size_t>(r)];
        slot = static_cast<int>(est.addStation(R.A_s, R.A_r, R.w, R.y));
        est.addStationPrior(static_cast<std::size_t>(slot), R.carry_cols, R.carry_dNrr, R.carry_dur);
    }
    without.x = est.solve(without.datum.plan.shared_datum);
    const std::vector<GrossLosLeftOut> want =
        networkGrossLosDeclaringNow(without.fx->run(), without.fx->ep(), without.formed());
    ASSERT_EQ(want.size(), 1u);
    ASSERT_GT(std::abs(want[0].verdict.v_abs_max - first[0].verdict.v_abs_max), 1.0e-3)
        << "the case cannot tell a kept value from a new one";

    StationAssembly& broken = b.fx->ep().assembly.asm_res[kLeftOut];
    broken.carry_cols[0] = broken.A_r.cols() + 5;
    ASSERT_EQ(b.adapt(), EpochAction::Proceed);

    EXPECT_EQ(b.fx->ctx().counters.we_resolve_failed, 1);
    EXPECT_EQ(b.fx->ctx().counters.we_resolve_fail_at, "S" + std::to_string(kLeftOut));
    EXPECT_EQ(b.fx->ctx().counters.we_undo_sta_dropped, 1);
    EXPECT_EQ(b.fx->ctx().counters.we_resid_stale, 0) << "the replay did not drop the residuals";
    EXPECT_EQ(b.fx->ctx().counters.we_restore_failed, 0);
    EXPECT_EQ(b.idx[kLeftOut], -1);
    EXPECT_EQ(b.fx->ctx().counters.gross_los.te_resolves, 1);
    const auto& handed = b.fx->ep().events.solve.we_gross_los;
    ASSERT_EQ(handed.size(), 1u);
    EXPECT_EQ(handed[0].station, kFaultSta);
    EXPECT_NEAR(handed[0].verdict.v_abs_max, want[0].verdict.v_abs_max, 1.0e-9);
    EXPECT_EQ(b.we.sigma0_adapt, b.sigma0());
}

TEST(StationResidualsOnce, AnOpenedPositionBetweenTwoChecksIsSeen) {
    Bed closed(Plant{true, false, true}, 1.0e9), open(Plant{true, false, true}, 1.0e9);
    net::put(open.fx->ctx().entities.stations, StationId{kMoved}, &net::StationState::pos);
    open.fx->ep().ws.positions_opened[kMoved] = {0.2, 0.2};
    ASSERT_EQ(closed.adapt(), EpochAction::Proceed);
    ASSERT_EQ(open.adapt(), EpochAction::Proceed);

    EXPECT_EQ(closed.fx->ctx().carry.station_open.counters.a_rows_edited, 0);
    EXPECT_EQ(open.fx->ctx().carry.station_open.counters.a_rows_edited, 1);
    EXPECT_EQ(open.we.n_adapt, 1);
    EXPECT_EQ(open.fx->ctx().counters.we_resid_stale, 0) << "the replay did not drop the residuals";
    EXPECT_EQ(closed.fx->ctx().counters.we_resid_stale, 0) << "the replay did not drop the residuals";
    EXPECT_FALSE(sameBytes(open.x, closed.x));
    EXPECT_FALSE(sameBytes(open.own(kMoved), closed.own(kMoved)));
    EXPECT_EQ(open.we.sigma0_adapt, open.sigma0());
    EXPECT_EQ(closed.we.sigma0_adapt, closed.sigma0());
    EXPECT_NE(open.we.sigma0_adapt, open.fx->ep().events.solve.ep_sigma0_first);
}
