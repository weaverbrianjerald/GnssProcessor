/**
 * @file test_resolve_stations_parallel.cpp
 * @brief The re-solve of an epoch forms its stations in parallel (qc/RaimWithinEpoch.cpp, weReaddStations) and leaves
 *        the same bytes as one thread does.
 *
 * With network.parallel_station_normals the replay of the within-epoch tier forms its stations ahead, as the build of
 * the epoch does, and commits them in station order.  Each case runs one replay (or the tier itself) at one thread and
 * at 2, 4 and 10, and compares bit for bit the shared system before and after the reduction, the solution, every
 * station's solution and right-hand side, the station slots and the counts the edits book:
 *  1. a station left out, a code row deweighted, ambiguities refloated, a position opened;
 *  2. two re-solves in one epoch;
 *  3. a re-solve that is undone by the tier, with the refused station left out;
 *  4. a replay that ends at a refused station: what the estimator then holds, and no count of a station behind it;
 *  5. the order of the stations: a system added in another order has other bytes, and the replay has those of the
 *     station order.
 * A probe shows that more than one thread ran; without a second processor the cases skip.
 *
 * What the cases compare: thread counts of the same code.  One thread takes the serial sequence (edit a station, add
 * it, go to the next); the code as it was before the stations were formed ahead is not compared here.
 * What no case drives: an edit that throws, loosened pins, hold rows left out, and the within-epoch weights.  Those
 * rest on the reading of the code.
 */
#include <gtest/gtest.h>

#include "network/qc/RaimWithinEpoch.hpp"
#include "network/solve/OrderedProduct.hpp"
#include "network/solve/SolveGlue.hpp"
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
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#ifdef _OPENMP
#include <omp.h>
#endif

using namespace GnssProcessor;

namespace {

namespace fs = std::filesystem;

constexpr int kR = 11;           ///< Stations.
constexpr int kS = 20;           ///< Satellites, each with one clock among the shared columns.
constexpr int kOpened = 7;       ///< The station whose position a re-solve opens.
constexpr int kBroken = 6;       ///< The station a re-solve refuses, in the case of the undo.
constexpr int kLone = 4;         ///< The station that alone tracks the last satellite, when the bed asks for it.

std::string satId(int s) {
    char id[8];
    std::snprintf(id, sizeof(id), "G%02d", s + 1);
    return id;
}

/// One station's block: code and phase on two bands per line of sight with weights of their own, a receiver clock, a
/// slant ionosphere per line of sight, an ambiguity per phase and a height held by a prior row.  The L1C ambiguities are
/// carried by a whitened block whose rows touch every shared column, the L2W ones by diagonal priors.
/// @param lone One station alone tracks the last satellite, and its phases are far off.
StationAssembly block(int r, const std::vector<Eigen::Index>& clk, Eigen::Index n_shared, bool lone) {
    const double g = std::pow(1575.42 / 1227.60, 2);
    std::vector<int> sats;
    for (int s = 0; s < kS; ++s)
        if (!lone || s != kS - 1 || r == kLone) sats.push_back(s);
    const int n = static_cast<int>(sats.size());
    const Eigen::Index up = 1 + 3 * n, first_block_row = 4 * n + 1, rows = first_block_row + n;
    StationAssembly R;
    R.ok = true;
    R.A_s = Eigen::MatrixXd::Zero(rows, n_shared);
    R.A_r = Eigen::MatrixXd::Zero(rows, up + 1);
    R.w = Eigen::VectorXd::Ones(rows);
    R.y = Eigen::VectorXd::Zero(rows);
    Eigen::Index row = 0;
    for (int k = 0; k < n; ++k) {
        const int s = sats[static_cast<std::size_t>(k)];
        const double geo = 0.3 + 0.6 * std::abs(std::sin(1.7 * r + 2.3 * s));
        const double iono = 1.0 + 0.5 * r + 0.25 * s, base = 3.0 * r - 4.0 - 1.5 * s;
        const double sigma = 1.0 + 0.3 * std::sin(0.7 * r + 1.1 * s);
        for (int o = 0; o < 4; ++o) {
            const bool phase = o >= 2;
            const double gi = (phase ? -1.0 : 1.0) * (o % 2 == 0 ? 1.0 : g);
            R.A_s(row, clk[static_cast<std::size_t>(s)]) = -1.0;
            R.A_r(row, 0) = 1.0;
            R.A_r(row, 1 + k) = gi;
            R.A_r(row, up) = geo * 0.5;
            R.y(row) = base + gi * iono + (phase ? 0.03 : 0.4) * std::sin(12.9 * r + 78.2 * s + 37.7 * o);
            R.w(row) = (phase ? 1.0e4 : 1.0) / (sigma * sigma);
            const std::string sig = o == 0 ? "C1C" : o == 1 ? "C2W" : o == 2 ? "L1C" : "L2W";
            if (phase) {
                const Eigen::Index amb = 1 + n * (o - 1) + k;
                R.A_r(row, amb) = 1.0;
                if (lone && r == kLone) R.y(row) += (k % 2 == 0 ? 0.5 : -0.5) * (1.0 + 0.1 * k);
                R.pl_amb.push_back(PlAmb{amb, satId(s), sig, 0.0, satId(s) + "_" + sig});
                if (o == 3) R.carry_cols.push_back(amb);
            }
            R.row_tags.push_back(makeRowTag(phase ? ContributionKind::DataPhase : ContributionKind::DataCode, satId(s), sig));
            ++row;
        }
    }
    R.A_r(row, up) = 1.0;
    R.w(row) = 1.0e6;   // the held height
    R.row_tags.push_back(RowTag{ContributionKind::RxPositionPrior, {}, {}});
    R.pos_prior_row[2] = row;
    R.carry_dNrr = Eigen::VectorXd::Constant(n, 1.0 / (0.002 * 0.002));
    R.carry_dur = Eigen::VectorXd::Zero(n);

    // The carried block: a full covariance, and a small share of every shared column in every row.
    R.cpl_row_start = first_block_row;
    R.pl_blk.row0 = 0;
    R.pl_blk.Sigma = Eigen::MatrixXd::Zero(n, n);
    R.pl_blk.shared = Eigen::MatrixXd::Zero(n_shared, n);
    for (int k = 0; k < n; ++k) {
        CplRowRaw raw;
        raw.local_col = 1 + n + k;
        raw.var_eff = 1.0e-4 * (1.0 + 0.1 * k);
        raw.tag = makeRowTag(ContributionKind::BlockAmbiguityCarry, satId(sats[static_cast<std::size_t>(k)]), "L1C");
        R.pl_blk.rows.push_back(raw);
        R.cpl_row_local_cols.push_back(raw.local_col);
        R.row_tags.push_back(raw.tag);
        for (int j = 0; j < n; ++j) R.pl_blk.Sigma(k, j) = k == j ? raw.var_eff : 2.0e-5 * std::cos(0.3 * (k - j));
        for (Eigen::Index j = 0; j < n_shared; ++j)
            R.pl_blk.shared(j, k) = 1.0e-5 * std::sin(1.0 + 0.9 * r + 1.3 * k + 0.7 * static_cast<double>(j));
    }
    Eigen::MatrixXd Hr, Hs;
    Eigen::VectorXd z;
    std::vector<Eigen::Index> kept;
    EXPECT_TRUE(whitenLocalBlock(R.pl_blk, {}, R.A_r.cols(), n_shared, Hr, Hs, z, kept));
    EXPECT_EQ(kept.size(), static_cast<std::size_t>(n));
    R.A_s.bottomRows(n) = Hs;
    R.A_r.bottomRows(n) = Hr;
    R.y.tail(n) = z;
    return R;
}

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

/// Eigen on one thread, as over a run's epoch loop.
struct OneEigenThread {
    int before{Eigen::nbThreads()};
    OneEigenThread() { Eigen::setNbThreads(1); }
    ~OneEigenThread() { Eigen::setNbThreads(before); }
};

/// What a replay leaves, as numbers in one order.
struct Left {
    std::vector<double> values;
    void add(const Eigen::MatrixXd& m) {
        values.push_back(static_cast<double>(m.rows()));
        values.insert(values.end(), m.data(), m.data() + m.size());
    }
    void add(double v) { values.push_back(v); }
};

/// The first place where two records differ in a bit, or -1.
long long firstUnlike(const Left& a, const Left& b) {
    if (a.values.size() != b.values.size()) return static_cast<long long>(std::min(a.values.size(), b.values.size()));
    for (std::size_t i = 0; i < a.values.size(); ++i)
        if (std::memcmp(&a.values[i], &b.values[i], sizeof(double)) != 0) return static_cast<long long>(i);
    return -1;
}

/// A run with its epoch assembled and solved once, as the tier receives it.
struct Bed {
    OneEigenThread eigen;
    std::unique_ptr<LogManager> lm{std::make_unique<LogManager>()};
    std::unique_ptr<NetworkTestRun> fx;
    std::vector<Eigen::Index> clk;
    std::vector<int> idx;
    SolveDatum datum;
    Eigen::VectorXd x;
    WithinEpochOutcome we;
    NetworkPostFitHandoff handoff;
    std::string why;

    /// @param threads The station threads; 1 is the serial add.
    /// @param lone    See block().
    /// @param trigger The tier's sigma0 trigger.
    explicit Bed(int threads, bool lone = false, double trigger = 1.0e9) {
        GnssConfig cfg;
        const fs::path f = gnss_test::tempDir() / "resolve_stations_cfg.json";
        {
            std::ofstream o(f);
            o << "{ \"processing\": { \"mode\": \"ppp-rtk-network\", \"active_systems\": [ \"GPS\" ],"
                 " \"signal_priorities\": { \"GPS\": \"WC\" } },\n"
                 "  \"network\": { \"clock_datum_station\": \"STA1\", \"raim_within_epoch\": true,"
                 " \"parallel_station_normals\": true, \"phase_leveling_carry\": true,"
                 " \"shared_carry_full_cov\": true, \"carry_conditional_coupling\": true,"
                 " \"raim_sigma0_trigger\": " << trigger << ",\n"
                 "    \"stations\": [ { \"name\": \"STA1\", \"position_ecef\": [ -2493304.99, -4655214.79, 3565497.67 ] },"
                 " { \"name\": \"STA2\", \"position_ecef\": [ -2281621.75, -1453585.08, 5756964.89 ] } ] } }\n";
        }
        EXPECT_TRUE(cfg.loadFromJson(f, *lm));
        fx = std::make_unique<NetworkTestRun>(cfg);
        EXPECT_TRUE(fx->ctx().knobs.carry_cpl_cond);
        fx->setup().parallel_on = threads > 1;
        fx->setup().n_threads = threads;
        for (int r = 0; r < kR; ++r) {
            NetStation st;
            st.name = "S" + std::to_string(r);
            fx->setup().stations.push_back(std::move(st));
        }
        for (int s = 0; s < kS; ++s) clk.push_back(fx->est().registerClock(satId(s)));
        datum.plan.shared_datum = {{clk[0], 0.0}};
        NetworkEpoch& e = fx->newEpoch(GnssTime{2420, 172800.0 + 17 * 30.0});
        e.clock = EpochClock{30.0, TimeUtils::continuousGpsSeconds(e.se.time), true};
        for (int r = 0; r < kR; ++r) e.assembly.asm_res.push_back(block(r, clk, fx->est().numShared(), lone));
        idx.assign(kR, -1);
        std::vector<int> order;
        for (int r = 0; r < kR; ++r) order.push_back(r);
        addInOrder(order);
    }

    StationAssembly& sta(int r) { return fx->ep().assembly.asm_res[static_cast<std::size_t>(r)]; }
    EpochWorkspace& ws() { return fx->ep().ws; }

    /// The system added station by station in @p order, and solved: the serial add without the tier.
    void addInOrder(const std::vector<int>& order) {
        NetworkEstimator& est = fx->est();
        est.beginEpoch();
        for (const int r : order) {
            const StationAssembly& R = sta(r);
            int& slot = idx[static_cast<std::size_t>(r)];
            slot = static_cast<int>(est.addStation(R.A_s, R.A_r, R.w, R.y));
            est.addStationPrior(static_cast<std::size_t>(slot), R.carry_cols, R.carry_dNrr, R.carry_dur);
        }
        x = est.solve(datum.plan.shared_datum);
    }

    /// The epoch solved again with the culprits the workspace names.
    bool replay() {
        why.clear();
        return networkReplayEpoch(fx->run(), fx->ep(), datum, ws(), idx, fx->ep().dd_build, x, why);
    }

    /// The tier on this epoch.
    EpochAction adapt() {
        NetworkEpoch& e = fx->ep();
        return networkWithinEpochAdapt(fx->run(), e, datum, x, e.ws, idx, e.dd_build, handoff, we, e.events);
    }

    /// Opens the position of station @p r in the next replay.
    void open(int r) {
        net::put(fx->ctx().entities.stations, StationId{r}, &net::StationState::pos);
        ws().positions_opened[r] = {0.2, 0.2};
    }

    /// The shared system as it was added, the slots and the counts: readable after a replay that ended early too.
    Left added() {
        const NetworkNormalEquations& neq = fx->est().normals();
        Left l;
        l.add(neq.sharedNormals());
        l.add(neq.sharedRhs());
        for (const int i : idx) l.add(static_cast<double>(i));
        const auto& c = fx->ctx().counters;
        const auto& open = fx->ctx().carry.station_open.counters;
        for (const long long v : {static_cast<long long>(c.n_pl_blk_refloat_rewhiten), static_cast<long long>(c.n_pl_blk_refloat_fail),
                                  static_cast<long long>(open.a_rows_edited), static_cast<long long>(open.a_rewhiten),
                                  static_cast<long long>(open.a_rewhiten_fail)})
            l.add(static_cast<double>(v));
        return l;
    }

    /// The same, with the reduced system, the solution and every station's solution.
    Left solved() {
        const NetworkNormalEquations& neq = fx->est().normals();
        Left l = added();
        l.add(neq.reducedSharedNormals());
        l.add(neq.reducedSharedRhs());
        l.add(x);
        for (const int i : idx) {
            if (i < 0) continue;
            l.add(neq.stationLocalRhs(static_cast<std::size_t>(i)));
            l.add(fx->est().reconstructStation(static_cast<std::size_t>(i), x));
        }
        return l;
    }

    long long formedInParallel() { return fx->est().normals().parallelStageCounts().forms_parallel; }
    long long addedByColumns() { return fx->est().normals().parallelStageCounts().by_columns; }
};

/// Runs @p act on a bed of one thread and on beds of 2, 4 and 10, and compares what it leaves.
/// @param formed  The stations the act's replays form.
/// @param act     Drives the bed and returns what is compared; it asserts what it relies on.
/// @param make    Builds the bed for a thread count.
void sameAtAnyThreadCount(long long formed, const std::function<Left(Bed&)>& act,
                          const std::function<std::unique_ptr<Bed>(int)>& make =
                              [](int n) { return std::make_unique<Bed>(n); }) {
    std::unique_ptr<Bed> one = make(1);
    const Left want = act(*one);
    if (::testing::Test::HasFailure()) return;
    EXPECT_EQ(one->formedInParallel(), 0);
    if (!threadsCanRun()) GTEST_SKIP() << "one thread alone ran: no second processor or no OpenMP";
    for (const int n : {2, 4, 10}) {
        ASSERT_GT(teamSize(n), 1) << n << " threads asked, one ran";
        for (int rep = 0; rep < 2; ++rep) {
            std::unique_ptr<Bed> b = make(n);
            const Left got = act(*b);
            EXPECT_EQ(firstUnlike(got, want), -1) << n << " threads, repeat " << rep;
            EXPECT_EQ(b->formedInParallel(), formed) << n << " threads: the re-solve has to form its stations ahead";
            if (orderedProductOnThisBuild()) EXPECT_GT(b->addedByColumns(), 0) << n << " threads";
        }
    }
}

}  // namespace

// ---------------------------------------------------------------- 1. one re-solve
TEST(ResolveStationsParallel, AStationLeftOut) {
    sameAtAnyThreadCount(kR - 1, [](Bed& b) {
        const Eigen::VectorXd first = b.x;
        b.ws().we_culprits.stations = {3};
        EXPECT_TRUE(b.replay()) << b.why;
        EXPECT_EQ(b.idx[3], -1);
        EXPECT_EQ(b.idx[4], 3) << "the slots close up behind it";
        EXPECT_GT((b.x - first).cwiseAbs().maxCoeff(), 0.0) << "the re-solve changed nothing";
        return b.solved();
    });
}

TEST(ResolveStationsParallel, ACodeRowDeweighted) {
    sameAtAnyThreadCount(kR, [](Bed& b) {
        const Eigen::VectorXd first = b.x;
        b.ws().we_culprits.code_los[2] = {satId(3)};
        b.ws().we_culprits.code_los[8] = {satId(0), satId(11)};
        EXPECT_TRUE(b.replay()) << b.why;
        EXPECT_GT((b.x - first).cwiseAbs().maxCoeff(), 0.0) << "the re-solve changed nothing";
        return b.solved();
    });
}

TEST(ResolveStationsParallel, RefloatedAmbiguities) {
    sameAtAnyThreadCount(kR, [](Bed& b) {
        b.ws().we_culprits.sats = {satId(4)};              // at every station: every block is an edited copy
        b.ws().we_culprits.arcs[6] = {satId(1), satId(9)};
        EXPECT_TRUE(b.replay()) << b.why;
        EXPECT_EQ(b.fx->ctx().counters.n_pl_blk_refloat_rewhiten, kR);
        return b.solved();
    });
}

TEST(ResolveStationsParallel, AnOpenedPosition) {
    sameAtAnyThreadCount(kR, [](Bed& b) {
        b.open(kOpened);
        EXPECT_TRUE(b.replay()) << b.why;
        EXPECT_EQ(b.fx->ctx().carry.station_open.counters.a_rows_edited, 1);
        return b.solved();
    });
}

// ---------------------------------------------------------------- 2. two re-solves in one epoch
TEST(ResolveStationsParallel, TwoReSolvesInOneEpoch) {
    sameAtAnyThreadCount(2 * kR - 1, [](Bed& b) {
        b.ws().we_culprits.sats = {satId(4)};
        EXPECT_TRUE(b.replay()) << b.why;
        const Left first = b.solved();
        b.ws().we_culprits.code_los[2] = {satId(3)};
        b.ws().we_culprits.stations = {0};
        EXPECT_TRUE(b.replay()) << b.why;
        Left both = b.solved();
        EXPECT_NE(firstUnlike(both, first), -1);
        both.values.insert(both.values.end(), first.values.begin(), first.values.end());
        return both;
    });
}

// ---------------------------------------------------------------- 3. a re-solve that is undone
TEST(ResolveStationsParallel, AnUndoneReSolve) {
    // The lone station stands out and is excluded.  From after the first solve on, one station's carried prior names a
    // column its block does not have, so the re-solve ends there; the undo ends there too, leaves that station out and
    // lands.  Each of the three replays forms every station it takes.
    sameAtAnyThreadCount((kR - 1) + kR + (kR - 1),
                         [](Bed& b) {
                             b.sta(kBroken).carry_cols[0] = b.sta(kBroken).A_r.cols() + 5;
                             EXPECT_EQ(b.adapt(), EpochAction::Proceed);
                             const auto& c = b.fx->ctx().counters;
                             EXPECT_EQ(c.we_resolve_failed, 1);
                             EXPECT_EQ(c.we_resolve_fail_at, "S" + std::to_string(kBroken));
                             EXPECT_EQ(c.we_undo_sta_dropped, 1);
                             EXPECT_EQ(c.we_restore_failed, 0);
                             EXPECT_EQ(b.idx[kBroken], -1);
                             EXPECT_GE(b.idx[kLone], 0) << "the undo takes the excluded station back";
                             return b.solved();
                         },
                         [](int n) { return std::make_unique<Bed>(n, true, 1.05); });
}

// ---------------------------------------------------------------- 4. a replay that ends at a refused station
TEST(ResolveStationsParallel, AReplayThatEndsAtARefusedStation) {
    // The block of station 5 is not definite any more.  Station 2's opened position is edited and added before it,
    // station 7's is edited ahead and never added: its rows are not counted.
    sameAtAnyThreadCount(kR, [](Bed& b) {
        b.sta(5).A_r.col(1).setZero();
        b.open(2);
        b.open(kOpened);
        b.ws().we_culprits.sats = {satId(4)};
        EXPECT_FALSE(b.replay());
        EXPECT_EQ(b.why.substr(0, 4), "S5: ") << b.why;
        EXPECT_EQ(b.fx->ctx().carry.station_open.counters.a_rows_edited, 1);
        EXPECT_EQ(b.fx->ctx().counters.n_pl_blk_refloat_rewhiten, 6) << "stations 0 to 5";
        Left l = b.added();   // what stations 0 to 4 gave, the owed shared blocks included
        for (const char ch : b.why) l.add(static_cast<double>(ch));
        return l;
    });
}

// ---------------------------------------------------------------- 5. the order of the stations
TEST(ResolveStationsParallel, TheStationsAreAddedInStationOrder) {
    std::vector<int> order;
    for (int r = 0; r < kR; ++r) order.push_back(r);
    Bed by_hand(1);
    const Left want = by_hand.added();
    std::swap(order[2], order[6]);
    by_hand.addInOrder(order);
    Left swapped = by_hand.added();
    const auto shared = [](const Left& l) {   // the shared system alone: the slots differ by construction
        Left s;
        s.values.assign(l.values.begin(), l.values.begin() + 2 + kS * kS + kS);
        return s;
    };
    ASSERT_NE(firstUnlike(shared(swapped), shared(want)), -1) << "the case cannot tell one order from another";
    for (const int n : {1, 2, 4, 10}) {
        if (n > 1 && !threadsCanRun()) GTEST_SKIP() << "one thread alone ran: no second processor or no OpenMP";
        Bed b(n);
        ASSERT_TRUE(b.replay()) << b.why;
        EXPECT_EQ(firstUnlike(b.added(), want), -1) << n << " threads";
        EXPECT_EQ(b.formedInParallel(), n > 1 ? kR : 0);
    }
}
