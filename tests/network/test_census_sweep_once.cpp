/**
 * @file test_census_sweep_once.cpp
 * @brief A sweep of the redundancy census whose stations' work is done ahead in a parallel loop, against the serial
 *        sweep, over solutions that change between the sweeps (network/qc/RedundancyCensus.hpp).
 *
 * The loop holds for the walk: every row's redundancy, the two riders' cofactors over one packed covariance, and the
 * post-fit residual.  Without the loop (one thread) the walk forms each where it reads it.  Pinned, as bytes:
 *  1. every number the sweep hands on is equal at 1, 2, 4 and 10 threads;
 *  2. four sweeps of one run, each on another solution (the first, a re-solve with a station left out, the undo that
 *     takes it back, other observations): a value held past its sweep would show, since the same run is compared
 *     sweep by sweep with the serial one, and neighboring solutions are shown to give other numbers;
 *  3. a station whose slot has no solution is passed over by both.
 */
#include <gtest/gtest.h>

#include "network/assembly/Contributions.hpp"
#include "network/qc/BlockBaarda.hpp"
#include "network/qc/Congruence.hpp"
#include "network/qc/CongruenceSetup.hpp"
#include "network/qc/RedundancyCensus.hpp"
#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "../support/NetworkTestRun.hpp"
#include "../support/TestTempDir.hpp"

#include <Eigen/Dense>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <memory>
#include <string>
#include <vector>
#ifdef _OPENMP
#include <omp.h>
#endif

using namespace GnssProcessor;

namespace {

constexpr int kR = 8;    ///< Stations.
constexpr int kS = 30;   ///< Satellites, one shared clock each.

std::string satId(int s) {
    char id[8];
    std::snprintf(id, sizeof(id), "G%02d", s + 1);
    return id;
}

/// One station: code and phase on two bands per line of sight, a receiver clock, a slant ionosphere per line of sight,
/// an ambiguity per phase carried at 2 mm, and the rows' position partials.  Each station misses a few satellites.
StationAssembly block(int r, const std::vector<Eigen::Index>& clk, Eigen::Index n_shared, double shift) {
    const double g = std::pow(1575.42 / 1227.60, 2);
    std::vector<int> sats;
    for (int s = 0; s < kS; ++s)
        if ((s + r) % 5 != 0) sats.push_back(s);
    const int n = static_cast<int>(sats.size());
    StationAssembly R;
    R.ok = true;
    R.A_s = Eigen::MatrixXd::Zero(4 * n, n_shared);
    R.A_r = Eigen::MatrixXd::Zero(4 * n, 1 + 3 * n);
    R.w = Eigen::VectorXd::Ones(4 * n);
    R.y = Eigen::VectorXd::Zero(4 * n);
    R.row_pos_enu = Eigen::MatrixXd::Zero(4 * n, 3);
    Eigen::Index row = 0;
    for (int k = 0; k < n; ++k) {
        const int s = sats[static_cast<std::size_t>(k)];
        const double az = 1.3 * r + 0.9 * s, el = 0.3 + 1.1 * std::abs(std::sin(1.7 * r + 2.3 * s));
        for (int o = 0; o < 4; ++o, ++row) {
            const bool phase = o >= 2;
            const double gi = (phase ? -1.0 : 1.0) * (o % 2 == 0 ? 1.0 : g);
            R.A_s(row, clk[static_cast<std::size_t>(s)]) = -1.0;
            R.A_r(row, 0) = 1.0;
            R.A_r(row, 1 + k) = gi;
            R.y(row) = 3.0 * r - 1.5 * s + gi * (1.0 + 0.25 * s) + shift * std::cos(3.1 * r + 5.3 * s + o)
                       + (phase ? 0.02 : 0.6) * std::sin(12.9 * r + 78.2 * s + 37.7 * o);
            if (phase) {
                R.A_r(row, 1 + n * (o - 1) + k) = 1.0;
                R.w(row) = 1.0e4;
            }
            R.row_pos_enu.row(row) << -std::cos(el) * std::sin(az), -std::cos(el) * std::cos(az), -std::sin(el);
            R.row_tags.push_back(makeRowTag(phase ? ContributionKind::DataPhase : ContributionKind::DataCode, satId(s),
                                            o == 0 ? "C1C" : o == 1 ? "C2W" : o == 2 ? "L1C" : "L2W"));
        }
    }
    R.carry_dNrr = Eigen::VectorXd::Constant(2 * n, 1.0 / (0.002 * 0.002));
    R.carry_dur = Eigen::VectorXd::Zero(2 * n);
    for (int k = 0; k < 2 * n; ++k) R.carry_cols.push_back(1 + n + k);
    return R;
}

/// The numbers a sweep hands on, one after the other, to be compared as bytes.
struct Numbers {
    std::vector<double> v;
    int blocks{0}, stations{0};
    bool operator==(const Numbers& o) const {
        return v.size() == o.v.size() && std::memcmp(v.data(), o.v.data(), v.size() * sizeof(double)) == 0;
    }
};

/// What a sweep finds before it: the solution and who is in it.
struct Step {
    int left_out{-1};      ///< station left out of the solve
    int no_slot{-1};       ///< station whose slot names no solution
    double shift{0.0};     ///< change of the observations (m)
};

/// A run whose epochs are solved and swept one after the other.
struct Bed {
    std::unique_ptr<LogManager> lm{std::make_unique<LogManager>()};
    std::unique_ptr<NetworkTestRun> fx;
    std::vector<Eigen::Index> clk;
    int epoch{0};

    explicit Bed(int threads) {
        GnssConfig cfg;
        const auto f = gnss_test::tempDir() / ("census_sweep_" + std::to_string(threads) + ".json");
        {
            std::ofstream o(f);
            o << "{ \"processing\": { \"mode\": \"ppp-rtk-network\", \"active_systems\": [ \"GPS\" ],"
                 " \"signal_priorities\": { \"GPS\": \"WC\" } },\n"
                 "  \"network\": { \"clock_datum_station\": \"STA1\", \"redundancy_census_stride\": 1,"
                 " \"parallel_redundancy_census\": true,\n"
                 "    \"block_baarda\": true, \"block_baarda_estimable\": true, \"block_baarda_report_sigma\": 1e-6,"
                 " \"congruence_screen\": true,\n"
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
        fx->setup().parallel_on = threads > 1;
        fx->setup().n_threads = threads;
        networkBlockBaardaArm(fx->run());
        networkCongruenceArm(fx->run());
        for (int s = 0; s < kS; ++s) clk.push_back(fx->est().registerClock(satId(s)));
    }

    /// One epoch: solved as @p step says, then swept.
    Numbers sweep(const Step& step) {
        NetworkEpoch& e = fx->newEpoch(GnssTime{2420, 172800.0 + 30.0 * epoch++});
        e.clock = EpochClock{30.0, TimeUtils::continuousGpsSeconds(e.se.time), true};
        NetworkEstimator& est = fx->est();
        est.beginEpoch();
        for (int r = 0; r < kR; ++r) {
            e.assembly.asm_res.push_back(block(r, clk, est.numShared(), step.shift));
            const StationAssembly& R = e.assembly.asm_res.back();
            int slot = -1;
            if (r != step.left_out) {
                slot = static_cast<int>(est.addStation(R.A_s, R.A_r, R.w, R.y));
                est.addStationPrior(static_cast<std::size_t>(slot), R.carry_cols, R.carry_dNrr, R.carry_dur);
            }
            e.assembly.est_index_of.push_back(r == step.no_slot ? 99 : slot);
        }
        e.solve.plan.shared_datum = {{clk[0], 0.0}};
        e.solve.x_s = est.solve(e.solve.plan.shared_datum);
        networkBlockBaardaPredict(fx->run(), e);
        networkCongruencePredict(fx->run(), e);
        networkRedundancyCensus(fx->run(), e, e.events);

        const EpochEvents::Census& c = e.events.census;
        const auto& k = fx->ctx().counters;
        Numbers n;
        const auto put = [&n](std::initializer_list<double> values) { n.v.insert(n.v.end(), values); };
        put({c.redun_ep_tow, double(c.ep_redun_rows), double(c.ep_uncheckable_rows), c.ep_uncheckable_max_s,
             double(c.ep_unobservable_local), k.redun_mass, k.redun_closure_min_slack, double(k.redun_station_sweeps),
             double(k.redun_r_clamped), double(k.redun_uncheckable), double(k.bb.blocks), double(k.bb.rows),
             double(k.bb.uncheckable), double(k.bb.no_resid), double(k.cg.rows), double(k.cg.no_resid), k.bb.max_t,
             k.cg.max_t});
        for (const BlockBaardaHit& h : c.bb_hits)
            put({double(h.station), double(std::stoi(h.sat.substr(1))), double(h.b), double(h.dof), h.t, h.row_t, h.T,
                 h.sigma0, double(h.n_code), double(h.n_phase)});
        for (const CongruenceHit& h : c.cg_hits) {
            put({double(h.station), double(h.solve.b), double(h.solve.dof), h.solve.T_raw, h.t, h.sigma0,
                 double(h.n_code), double(h.n_phase), double(h.block_flagged)});
            for (int a = 0; a < 3; ++a) put({h.solve.delta(a), h.solve.mdb(a), h.solve.eval(a), h.solve.null_dir(a)});
        }
        n.blocks = static_cast<int>(c.bb_hits.size());
        n.stations = static_cast<int>(c.cg_hits.size());
        return n;
    }
};

bool secondProcessor() {
#ifdef _OPENMP
    return omp_get_num_procs() > 1;
#else
    return false;
#endif
}

/// Whether a region that asks for @p n threads gets more than one.
bool moreThanOneRuns(int n) {
    int team = 0;
    #pragma omp parallel num_threads(n) reduction(+ : team)
    team += 1;
    return team > 1;
}

/// The same steps in a serial run and in runs of 2, 4 and 10 threads, compared sweep by sweep.
void compareSweeps(const std::vector<Step>& steps, std::vector<Numbers>& serial) {
    const int saved = Eigen::nbThreads();
    Eigen::setNbThreads(1);   // as in the network's epoch loop
    Bed one(1);
    for (const Step& s : steps) serial.push_back(one.sweep(s));
    EXPECT_EQ(one.fx->ctx().counters.redun_pre_stations, 0) << "one thread does nothing ahead";
    for (const int threads : {2, 4, 10}) {
        EXPECT_TRUE(moreThanOneRuns(threads)) << threads;
        Bed many(threads);
        for (std::size_t i = 0; i < steps.size(); ++i)
            EXPECT_TRUE(many.sweep(steps[i]) == serial[i]) << threads << " threads, sweep " << i;
        EXPECT_GT(many.fx->ctx().counters.redun_pre_stations, 0) << threads;
    }
    Eigen::setNbThreads(saved);
}

}  // namespace

TEST(CensusSweepOnce, EverySweepReadsItsOwnSolutionAtAnyThreadCount) {
    if (!secondProcessor()) GTEST_SKIP() << "no second processor or no OpenMP: nothing would be done ahead";
    std::vector<Numbers> serial;
    compareSweeps({Step{}, Step{3, -1, 0.0}, Step{}, Step{-1, -1, 0.3}}, serial);
    ASSERT_EQ(serial.size(), 4u);
    EXPECT_EQ(serial[0].stations, kR);
    EXPECT_EQ(serial[1].stations, kR - 1) << "the station left out is not swept";
    EXPECT_EQ(serial[2].stations, kR) << "and is after the undo";
    EXPECT_GT(serial[0].blocks, kR * 10);
    // Two solutions give other numbers: a value kept from the sweep before would show.
    const auto lastT = [](const Numbers& n) { return n.v[n.v.size() - 18]; };   // the last station's raw statistic
    EXPECT_NE(lastT(serial[0]), lastT(serial[1]));
    EXPECT_NE(lastT(serial[1]), lastT(serial[2]));
    EXPECT_NE(lastT(serial[2]), lastT(serial[3]));
}

TEST(CensusSweepOnce, AStationWithoutASolutionIsPassedOver) {
    if (!secondProcessor()) GTEST_SKIP() << "no second processor or no OpenMP: nothing would be done ahead";
    std::vector<Numbers> serial;
    compareSweeps({Step{-1, 2, 0.0}, Step{}}, serial);
    ASSERT_EQ(serial.size(), 2u);
    EXPECT_EQ(serial[0].stations, kR - 1);
    EXPECT_EQ(serial[1].stations, kR);
}
