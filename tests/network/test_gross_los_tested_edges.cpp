/**
 * @file test_gross_los_tested_edges.cpp
 * @brief The tested edges of a gross line-of-sight declaration (`network.gross_los_tested_edges`).
 *
 * Without the key, the screen's declaring epoch is solved, emitted and harvested with the gross code
 * rows at full weight, a release can count an epoch that cannot test the line of sight (code on one
 * band, residual 0 under the free slant ionosphere), and a line of sight released and declared again
 * keeps the same short hold.  On 2026 day 146 PARK00AUS to E33 was declared and released four times
 * in ten minutes (gates/gross_row_2026-12-18/GROSS_ROW_EDGES.md).
 *
 * What is pinned here, in the order of the build's request:
 *  1. the station block the harvest reads (NetworkEstimator::reconstructStation) comes from the
 *     re-solve: on a noise-free network with a 100 m code fault on one line of sight, the screen's
 *     declaring-now test names the line of sight, the re-solve with its code rows left out through the
 *     re-add's leave-out equals a solve without the rows, and the screen then declares it on the verdict
 *     of the solve that held the rows, with a quiet onset;
 *  2. a release that an untestable epoch neither helps nor resets;
 *  3. the hold-off's steps (2, 4, 8, 16 tested epochs within 1800 s of the last release; back to 2 after);
 *  4. the key off: its default, its parse, its knob, and the unchanged rules.
 */
#include <gtest/gtest.h>

#include "network/qc/GrossLos.hpp"
#include "network/qc/RaimWithinEpoch.hpp"
#include "network/assembly/Contributions.hpp"
#include "network/state/Entities.hpp"
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "../support/NetworkTestRun.hpp"
#include "../support/TestTempDir.hpp"

#include <Eigen/Dense>

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace GnssProcessor;

namespace {

namespace fs = std::filesystem;

/// Minimum loadable PPP-RTK network config with @p extra spliced into the network section.
std::string networkConfig(const std::string& extra) {
    return std::string(
               "{\n"
               "  \"processing\": {\n"
               "    \"mode\": \"ppp-rtk-network\",\n"
               "    \"active_systems\": [ \"GPS\" ],\n"
               "    \"signal_priorities\": { \"GPS\": \"WC\" }\n"
               "  },\n"
               "  \"network\": {\n"
               "    \"clock_datum_station\": \"STA1\",\n")
           + extra +
           "    \"stations\": [\n"
           "      { \"name\": \"STA1\", \"position_ecef\": [ -2493304.99, -4655214.79, 3565497.67 ] },\n"
           "      { \"name\": \"STA2\", \"position_ecef\": [ -2281621.75, -1453585.08, 5756964.89 ] }\n"
           "    ]\n"
           "  }\n"
           "}\n";
}

bool loadWith(const std::string& extra, GnssConfig& cfg, LogManager& log, const std::string& tag) {
    const fs::path p = gnss_test::tempDir() / ("gl_tested_cfg_" + tag + ".json");
    {
        std::ofstream f(p);
        f << networkConfig(extra);
    }
    const bool ok = cfg.loadFromJson(p, log);
    std::error_code ec;
    fs::remove(p, ec);
    return ok;
}

/// The screen as the reference files arm it, plus @p tested_edges.
std::string screenKeys(bool tested_edges) {
    return std::string("    \"raim_within_epoch\": true,\n"
                       "    \"gross_los_screen\": true,\n"
                       "    \"gross_los_min_rows_rule\": \"available\",\n"
                       "    \"gross_los_emit_exclude\": true,\n"
                       "    \"gross_los_emit_edges\": true,\n"
                       "    \"gross_los_cold_bound_m\": 12.0,\n")
           + (tested_edges ? "    \"gross_los_tested_edges\": true,\n" : "");
}

// ---------------------------------------------------------------- the noise-free bed
//
// R stations, S GPS satellites, code on L1 (C1C) and L2 (C2W) at 1 m:
//   P1 = a_r - c_s + I_rs,   P2 = a_r - c_s + g I_rs,   g = (f1/f2)^2,
// with a receiver clock a_r and a free slant ionosphere I_rs per line of sight in each station's local
// block and the satellite clocks c_s shared; the datum pins c_0 = 0.  One line of sight carries a fault
// of +100 m on both rows: its ionosphere-free combination moves by 100 m, which no ionosphere absorbs.
constexpr int    kR = 4;
constexpr int    kS = 6;
constexpr int    kFaultSta = 2;
constexpr int    kFaultSat = 3;   // G04
constexpr double kFault_m = 100.0;
const double     kG = std::pow(1575.42 / 1227.60, 2);

std::string satId(int s) {
    char id[8];
    std::snprintf(id, sizeof(id), "G%02d", s + 1);
    return id;
}

double truthA(int r) { return 3.0 * r - 4.0; }
double truthC(int s) { return 1.5 * s - 2.0 + 0.3 * s * s; }
double truthI(int r, int s) { return 1.0 + 0.5 * r + 0.25 * s; }

/// One station's block.  @p drop_fault_los removes the fault line of sight's two rows and its
/// ionosphere column (the twin solved without the rows).
StationAssembly stationBlock(int r, const std::vector<Eigen::Index>& clk, Eigen::Index n_shared,
                             bool drop_fault_los) {
    const bool drop_here = drop_fault_los && r == kFaultSta;
    const int n_los = drop_here ? kS - 1 : kS;
    StationAssembly R;
    R.ok = true;
    R.A_s = Eigen::MatrixXd::Zero(2 * n_los, n_shared);
    R.A_r = Eigen::MatrixXd::Zero(2 * n_los, 1 + n_los);
    R.w = Eigen::VectorXd::Ones(2 * n_los);
    R.y = Eigen::VectorXd::Zero(2 * n_los);
    Eigen::Index row = 0;
    int col = 1;
    for (int s = 0; s < kS; ++s) {
        if (drop_here && s == kFaultSat) continue;
        const double fault = (r == kFaultSta && s == kFaultSat) ? kFault_m : 0.0;
        for (int band = 0; band < 2; ++band) {
            const double gi = band == 0 ? 1.0 : kG;
            R.A_s(row, clk[static_cast<std::size_t>(s)]) = -1.0;
            R.A_r(row, 0) = 1.0;
            R.A_r(row, col) = gi;
            R.y(row) = truthA(r) - truthC(s) + gi * truthI(r, s) + fault;
            R.row_tags.push_back(makeRowTag(ContributionKind::DataCode, satId(s), band == 0 ? "C1C" : "C2W"));
            ++row;
        }
        ++col;
    }
    return R;
}

/// The run, its epoch and the bed's blocks.
struct Bed {
    std::unique_ptr<LogManager> lm;
    GnssConfig cfg;
    std::unique_ptr<NetworkTestRun> fx;
    std::vector<Eigen::Index> clk;
    std::vector<int> idx;

    explicit Bed(bool tested_edges) : lm(std::make_unique<LogManager>()) {
        EXPECT_TRUE(loadWith(screenKeys(tested_edges), cfg, *lm, tested_edges ? "bed_on" : "bed_off"));
        fx = std::make_unique<NetworkTestRun>(cfg);
        for (int r = 0; r < kR; ++r) {
            NetStation st;
            st.name = "S" + std::to_string(r);
            fx->setup().stations.push_back(std::move(st));
        }
        for (int s = 0; s < kS; ++s) clk.push_back(fx->est().registerClock(satId(s)));
        NetworkEpoch& e = fx->newEpoch(GnssTime{2420, 172800.0 + 17 * 30.0});
        e.clock = EpochClock{30.0, TimeUtils::continuousGpsSeconds(e.se.time), true};
        for (int r = 0; r < kR; ++r)
            e.assembly.asm_res.push_back(stationBlock(r, clk, fx->est().numShared(), false));
    }

    /// Solve the epoch over the run's estimator, the code rows of @p left_out (station to satellites)
    /// left out through the re-add's leave-out.  Writes the station-slot map and the solution to the epoch.
    Eigen::VectorXd solve(const std::map<int, std::set<std::string>>& left_out) {
        NetworkEstimator& est = fx->est();
        NetworkEpoch& e = fx->ep();
        est.beginEpoch();
        idx.assign(kR, -1);
        for (int r = 0; r < kR; ++r) {
            const StationAssembly& R = e.assembly.asm_res[static_cast<std::size_t>(r)];
            Eigen::VectorXd w_copy;
            const auto lo = left_out.find(r);
            if (lo != left_out.end()) networkWeCodeLeaveOut(R, lo->second, w_copy);
            idx[static_cast<std::size_t>(r)] = static_cast<int>(
                est.addStation(R.A_s, R.A_r, w_copy.size() > 0 ? w_copy : R.w, R.y));
        }
        const Eigen::VectorXd x = est.solve({ { clk[0], 0.0 } });
        e.assembly.est_index_of = idx;
        e.solve.x_s = x;
        return x;
    }

    /// Every station's residuals on the solution @p x, as the within-epoch tier hands them to the screen.
    StationResiduals residuals(const Eigen::VectorXd& x) {
        StationResiduals out;
        networkFormStationResiduals(fx->run(), fx->ep(), idx, x, out);
        return out;
    }
};

}  // namespace

// ---------------------------------------------------------------- 1. the declaring epoch's re-solve
TEST(GrossLosTestedEdgesSolve, TheStationBlockTheHarvestReadsComesFromTheReSolve) {
    Bed b(true);
    NetworkEstimator& est = b.fx->est();
    const std::string sat = satId(kFaultSat);

    // The first solve holds the fault's rows at full weight: the faulty station's receiver clock and
    // the satellite's clock both take metres of it (the harvest would stash those).
    const Eigen::VectorXd x_first = b.solve({});
    const Eigen::VectorXd xr_first = est.reconstructStation(static_cast<std::size_t>(b.idx[kFaultSta]), x_first);
    EXPECT_GT(std::abs(xr_first(0) - (truthA(kFaultSta) - truthC(0))), 1.0);
    EXPECT_GT(std::abs(x_first(b.clk[kFaultSat]) - (truthC(kFaultSat) - truthC(0))), 1.0);

    // The screen's declaring-now test names that one line of sight, on the cold-start bound (the run
    // has emitted nothing: inside the maturity horizon), with code on two bands.
    const std::vector<GrossLosLeftOut> declaring =
        networkGrossLosDeclaringNow(b.fx->run(), b.fx->ep(), b.residuals(x_first));
    ASSERT_EQ(declaring.size(), 1u);
    EXPECT_EQ(declaring[0].station, kFaultSta);
    EXPECT_EQ(declaring[0].sat, sat);
    EXPECT_TRUE(declaring[0].cold);
    EXPECT_GT(declaring[0].verdict.v_abs_max, 12.0);
    EXPECT_EQ(declaring[0].verdict.n_rows, 2);
    EXPECT_EQ(declaring[0].verdict.n_bands, 2);
    EXPECT_TRUE(declaring[0].verdict.testable);

    // The leave-out edits a copy: both code rows of the line of sight at sigma x 1000, nothing else.
    {
        const StationAssembly& R = b.fx->ep().assembly.asm_res[kFaultSta];
        Eigen::VectorXd w;
        EXPECT_EQ(networkWeCodeLeaveOut(R, { sat }, w), 2);
        ASSERT_EQ(w.size(), R.w.size());
        int n_out = 0;
        for (Eigen::Index i = 0; i < w.size(); ++i) {
            if (w(i) != R.w(i)) {
                EXPECT_DOUBLE_EQ(w(i), R.w(i) * kWeCodeLeaveOutWeightScale);
                ++n_out;
            }
        }
        EXPECT_EQ(n_out, 2);
        EXPECT_DOUBLE_EQ(R.w.minCoeff(), 1.0);   // R.w itself is never written
    }

    // The re-solve with the line of sight's code rows left out.
    const Eigen::VectorXd x_re = b.solve({ { kFaultSta, { sat } } });
    const Eigen::VectorXd xr_re = est.reconstructStation(static_cast<std::size_t>(b.idx[kFaultSta]), x_re);

    // The twin: the same network solved without the two rows (and without their ionosphere column).
    NetworkEstimator twin;
    std::vector<Eigen::Index> tclk;
    for (int s = 0; s < kS; ++s) tclk.push_back(twin.registerClock(satId(s)));
    twin.beginEpoch();
    std::vector<std::size_t> tidx;
    for (int r = 0; r < kR; ++r) {
        const StationAssembly R = stationBlock(r, tclk, twin.numShared(), true);
        tidx.push_back(twin.addStation(R.A_s, R.A_r, R.w, R.y));
    }
    const Eigen::VectorXd x_twin = twin.solve({ { tclk[0], 0.0 } });
    const Eigen::VectorXd xr_twin = twin.reconstructStation(tidx[kFaultSta], x_twin);

    // The station block the harvest reads and the shared clocks: the twin's, and the truth (the
    // bed is noise-free; the datum is c_0 = 0).
    EXPECT_NEAR(xr_re(0), xr_twin(0), 1.0e-3);
    EXPECT_NEAR(xr_re(0), truthA(kFaultSta) - truthC(0), 1.0e-3);
    for (int s = 0; s < kS; ++s) {
        EXPECT_NEAR(x_re(b.clk[s]), x_twin(tclk[s]), 1.0e-3) << satId(s);
        EXPECT_NEAR(x_re(b.clk[s]), truthC(s) - truthC(0), 1.0e-3) << satId(s);
    }
    int tcol = 1;
    for (int s = 0; s < kS; ++s) {   // the station's other lines of sight keep their ionosphere
        if (s == kFaultSat) continue;
        EXPECT_NEAR(xr_re(1 + s), xr_twin(tcol), 1.0e-3) << satId(s);
        ++tcol;
    }

    // On the re-solve the line of sight's residual carries the whole fault (no row pulls it in), so
    // the screen must not re-read it: the screen declares it on the verdict handed over.
    const std::vector<GrossLosLeftOut> on_re =
        networkGrossLosDeclaringNow(b.fx->run(), b.fx->ep(), b.residuals(x_re));
    ASSERT_EQ(on_re.size(), 1u);
    EXPECT_GT(on_re[0].verdict.v_abs_max, declaring[0].verdict.v_abs_max + 1.0);

    NetworkEpoch& e = b.fx->ep();
    e.events.solve.we_code_los.emplace_back(kFaultSta, sat);
    e.events.solve.we_gross_los = declaring;
    networkGrossLosScreen(b.fx->run(), e, GrossLosPhase::Decide, e.events);

    const GrossLosState* st = net::getLos(b.fx->ctx().entities.los, kFaultSta, sat, &net::LosState::gross_los);
    ASSERT_NE(st, nullptr);
    EXPECT_TRUE(st->gross);
    EXPECT_TRUE(st->cold);
    const NetworkGrossLosTallies& tal = b.fx->ctx().counters.gross_los;
    EXPECT_EQ(tal.cold_declared, 1);
    EXPECT_EQ(tal.te_left_declared, 1);
    EXPECT_EQ(tal.te_left_not_declared, 0);
    EXPECT_EQ(tal.te_declared_in_solve, 0);
    EXPECT_DOUBLE_EQ(tal.cold_v_over_max_m, declaring[0].verdict.v_abs_max);
    // The onset owes no mark (the product does not step); the cold declaration's re-seed keeps its own.
    EXPECT_EQ(b.fx->ctx().carry.postfit_code.counters.quiet_onsets, 1);
    EXPECT_EQ(tal.emit_mark_onset, 0);
}

TEST(GrossLosTestedEdgesSolve, AHandedLineOfSightTheScreenDoesNotDeclareIsCounted) {
    // A line of sight handed over that the screen then does not declare (here the hand-off names one
    // whose verdict is clean) was left out for one epoch: counted, never declared on the hand-off alone.
    Bed b(true);
    b.solve({});
    NetworkEpoch& e = b.fx->ep();
    GrossLosLeftOut g;
    g.station = 0;
    g.sat = satId(1);
    g.cold = true;   // a clean verdict: under the bound, nothing over the bar
    g.verdict.n_rows = 2;
    g.verdict.v_abs_max = 0.5;
    g.verdict.under_clear = true;
    e.events.solve.we_gross_los = { g };
    networkGrossLosScreen(b.fx->run(), e, GrossLosPhase::Decide, e.events);
    const NetworkGrossLosTallies& tal = b.fx->ctx().counters.gross_los;
    EXPECT_EQ(tal.te_left_not_declared, 1);
    EXPECT_EQ(tal.te_left_declared, 0);
    // The fault line of sight declares with its rows in this solve (nothing left it out): counted.
    EXPECT_EQ(tal.te_declared_in_solve, 1);
    const GrossLosState* clean = net::getLos(b.fx->ctx().entities.los, 0, satId(1), &net::LosState::gross_los);
    ASSERT_NE(clean, nullptr);
    EXPECT_FALSE(clean->gross);
}

// ---------------------------------------------------------------- 2. the tested release
namespace {

GrossLosVerdict overVerdict() {
    GrossLosVerdict v;
    v.over = true;
    v.n_rows = 2;
    v.n_bands = 2;
    v.v_abs_max = 30.0;
    v.testable = true;
    return v;
}

/// Under the release bar on two bands: a tested clear epoch.
GrossLosVerdict testedClear() {
    GrossLosVerdict v;
    v.under_clear = true;
    v.n_rows = 2;
    v.n_bands = 2;
    v.v_abs_max = 0.4;
    v.testable = true;
    return v;
}

/// One code row with no redundancy: residual 0, under the release bar, not a test.
GrossLosVerdict loneRow() {
    GrossLosVerdict v;
    v.under_clear = true;
    v.n_rows = 1;
    v.n_bands = 1;
    v.v_abs_max = 0.0;
    v.testable = false;
    return v;
}

/// One band over the release bar: a residual the ionosphere did not take (the lone C1C row of
/// CUSV00THA to G06 the epoch before its declaration, +41.87 m, the carried phase pinning the
/// ionosphere).  Not a two-band test, but evidence against a release.
GrossLosVerdict loneRowOver() {
    GrossLosVerdict v = loneRow();
    v.under_clear = false;
    v.v_abs_max = 41.87;
    return v;
}

GrossLosState declared() {
    GrossLosState s;
    EXPECT_EQ(networkGrossLosStep(s, overVerdict(), 2, 2, 0.0), GrossLosEdge::None);
    EXPECT_EQ(networkGrossLosStep(s, overVerdict(), 2, 2, 30.0), GrossLosEdge::Declare);
    return s;
}

}  // namespace

TEST(GrossLosTestedEdges, TheVerdictSaysWhetherTheEpochTestsTheLineOfSight) {
    // Two bands and a residual: tested.
    GrossLosVerdict v = networkGrossLosAssess({ { "C1C", 0.4, 0.3 }, { "C2W", 0.4, -0.2 } }, 8.0, 2, 3.0, true);
    EXPECT_EQ(v.n_bands, 2);
    EXPECT_TRUE(v.testable);
    // One band (two codes on it count once): not tested.
    v = networkGrossLosAssess({ { "C1C", 0.4, 0.3 }, { "C1W", 0.4, -0.2 } }, 8.0, 2, 3.0, true);
    EXPECT_EQ(v.n_bands, 1);
    EXPECT_FALSE(v.testable);
    // The lone row of PARK00AUS to E33: residual 0.000.
    v = networkGrossLosAssess({ { "C1C", 0.0, 0.0 } }, 8.0, 2, 3.0, true);
    EXPECT_EQ(v.n_bands, 1);
    EXPECT_TRUE(v.under_clear);   // the original rule took it as release evidence
    EXPECT_FALSE(v.testable);
    // Two bands, both residuals under a millimetre: no redundancy either.
    v = networkGrossLosAssess({ { "C1C", 0.0, 1.0e-4 }, { "C5Q", 0.0, -2.0e-4 } }, 8.0, 2, 3.0, true);
    EXPECT_EQ(v.n_bands, 2);
    EXPECT_FALSE(v.testable);
    // A row whose tag names no signal adds no band; no rows, no test.
    v = networkGrossLosAssess({ { "", 0.4, 0.3 }, { "C2W", 0.4, -0.2 } }, 8.0, 2, 3.0, true);
    EXPECT_EQ(v.n_bands, 1);
    EXPECT_FALSE(v.testable);
    v = networkGrossLosAssess({}, 8.0, 2, 3.0, true);
    EXPECT_FALSE(v.testable);
}

TEST(GrossLosTestedEdges, AnUntestedEpochNeitherHelpsNorResetsARelease) {
    GrossLosState s = declared();
    EXPECT_EQ(networkGrossLosStep(s, testedClear(), 2, 2, 60.0, true, true), GrossLosEdge::None);
    EXPECT_EQ(s.clear_streak, 1);
    // A lone row under the bar: no help (the original rule would release here).
    EXPECT_EQ(networkGrossLosStep(s, loneRow(), 2, 2, 90.0, true, true), GrossLosEdge::None);
    EXPECT_EQ(s.clear_streak, 1);
    EXPECT_TRUE(s.gross);
    // Two bands, both residuals under a millimetre: no help, no reset.
    GrossLosVerdict flat = testedClear();
    flat.v_abs_max = 2.0e-4;
    flat.testable = false;
    EXPECT_EQ(networkGrossLosStep(s, flat, 2, 2, 120.0, true, true), GrossLosEdge::None);
    EXPECT_EQ(s.clear_streak, 1);
    EXPECT_EQ(s.untested_ep, 2);
    // The second tested clear epoch releases.
    EXPECT_EQ(networkGrossLosStep(s, testedClear(), 2, 2, 150.0, true, true), GrossLosEdge::Clear);
    EXPECT_FALSE(s.gross);
}

TEST(GrossLosTestedEdges, ALoneBandOverTheBarStillResetsTheRelease) {
    // A reading over the release bar is evidence on one band too: a release never completes
    // across it.
    GrossLosState s = declared();
    EXPECT_EQ(networkGrossLosStep(s, testedClear(), 2, 2, 60.0, true, true), GrossLosEdge::None);
    EXPECT_EQ(s.clear_streak, 1);
    EXPECT_EQ(networkGrossLosStep(s, loneRowOver(), 2, 2, 90.0, true, true), GrossLosEdge::None);
    EXPECT_EQ(s.clear_streak, 0);
    EXPECT_EQ(s.untested_ep, 0);
    EXPECT_EQ(networkGrossLosStep(s, testedClear(), 2, 2, 120.0, true, true), GrossLosEdge::None);
    EXPECT_TRUE(s.gross);
    EXPECT_EQ(networkGrossLosStep(s, testedClear(), 2, 2, 150.0, true, true), GrossLosEdge::Clear);
}

TEST(GrossLosTestedEdges, ATestedEpochOverTheBarStillResetsTheRelease) {
    GrossLosState s = declared();
    EXPECT_EQ(networkGrossLosStep(s, testedClear(), 2, 2, 60.0, true, true), GrossLosEdge::None);
    GrossLosVerdict back = overVerdict();
    back.under_clear = false;
    EXPECT_EQ(networkGrossLosStep(s, back, 2, 2, 90.0, true, true), GrossLosEdge::None);
    EXPECT_EQ(s.clear_streak, 0);
    EXPECT_TRUE(s.gross);
}

TEST(GrossLosTestedEdges, TheDeclarationSideIsUnchanged) {
    // Counting tested epochs is a rule of the release only: an undeclared line of sight declares on
    // the same evidence with or without it.
    GrossLosState a, b;
    for (double t : { 0.0, 30.0 }) {
        networkGrossLosStep(a, overVerdict(), 2, 2, t, true, false);
        networkGrossLosStep(b, overVerdict(), 2, 2, t, true, true);
    }
    EXPECT_TRUE(a.gross);
    EXPECT_TRUE(b.gross);
    EXPECT_EQ(a.n_declared, b.n_declared);
}

// ---------------------------------------------------------------- 3. the hold-off
TEST(GrossLosTestedEdges, TheHoldOffDoublesToItsCap) {
    EXPECT_EQ(networkGrossLosHoldoffClearEpochs(2, 0), 2);
    EXPECT_EQ(networkGrossLosHoldoffClearEpochs(2, 1), 4);
    EXPECT_EQ(networkGrossLosHoldoffClearEpochs(2, 2), 8);
    EXPECT_EQ(networkGrossLosHoldoffClearEpochs(2, 3), 16);
    EXPECT_EQ(networkGrossLosHoldoffClearEpochs(2, 4), kGrossLosHoldoffMaxEpochs);
    EXPECT_EQ(networkGrossLosHoldoffClearEpochs(2, 40), kGrossLosHoldoffMaxEpochs);
    EXPECT_EQ(networkGrossLosHoldoffClearEpochs(3, 2), 12);
    EXPECT_EQ(networkGrossLosHoldoffClearEpochs(3, 3), 16);
    // Never under the configured requirement, and a degenerate one is clamped to 1.
    EXPECT_EQ(networkGrossLosHoldoffClearEpochs(20, 0), 20);
    EXPECT_EQ(networkGrossLosHoldoffClearEpochs(20, 3), 20);
    EXPECT_EQ(networkGrossLosHoldoffClearEpochs(0, 0), 1);
}

TEST(GrossLosTestedEdges, ReDeclarationsInsideTheWindowRaiseTheHoldOffAndALaterOneResetsIt) {
    GrossLosState s;
    EXPECT_FALSE(networkGrossLosNoteDeclare(s, 1000.0));   // a first declaration
    EXPECT_EQ(s.redeclare_n, 0);
    networkGrossLosNoteRelease(s, 1090.0);
    EXPECT_TRUE(networkGrossLosNoteDeclare(s, 1240.0));    // 150 s after the release
    EXPECT_EQ(s.redeclare_n, 1);
    networkGrossLosNoteRelease(s, 1360.0);
    EXPECT_TRUE(networkGrossLosNoteDeclare(s, 1360.0 + kGrossLosRedeclareWindow_s));   // the window's edge
    EXPECT_EQ(s.redeclare_n, 2);
    networkGrossLosNoteRelease(s, 4000.0);
    EXPECT_FALSE(networkGrossLosNoteDeclare(s, 4000.0 + kGrossLosRedeclareWindow_s + 1.0));
    EXPECT_EQ(s.redeclare_n, 0);
}

TEST(GrossLosTestedEdges, AReDeclaredLineOfSightNeedsTheLongerHold) {
    // PARK00AUS to E33: released at 00:11:00, declared again at 00:12:00.  The second declaration
    // needs 4 tested epochs, the third 8.
    GrossLosState s = declared();
    networkGrossLosNoteDeclare(s, 30.0);
    for (double t : { 60.0, 90.0 }) networkGrossLosStep(s, testedClear(), 2, 2, t, true, true);
    ASSERT_FALSE(s.gross);
    networkGrossLosNoteRelease(s, 90.0);
    networkGrossLosStep(s, overVerdict(), 2, 2, 120.0, true, true);
    ASSERT_EQ(networkGrossLosStep(s, overVerdict(), 2, 2, 150.0, true, true), GrossLosEdge::Declare);
    ASSERT_TRUE(networkGrossLosNoteDeclare(s, 150.0));
    const int need = networkGrossLosHoldoffClearEpochs(2, s.redeclare_n);
    EXPECT_EQ(need, 4);
    double t = 150.0;
    for (int k = 1; k < need; ++k) {
        t += 30.0;
        EXPECT_EQ(networkGrossLosStep(s, testedClear(), 2, need, t, true, true), GrossLosEdge::None) << k;
        EXPECT_EQ(networkGrossLosStep(s, loneRow(), 2, need, t + 15.0, true, true), GrossLosEdge::None) << k;
    }
    EXPECT_EQ(networkGrossLosStep(s, testedClear(), 2, need, t + 30.0, true, true), GrossLosEdge::Clear);
    EXPECT_EQ(s.untested_ep, need - 1);
}

// ---------------------------------------------------------------- 4. the key off
TEST(GrossLosTestedEdgesConfig, TheKeyDefaultsOffParsesAndNeedsTheScreen) {
    {
        LogManager lm;
        GnssConfig cfg;
        ASSERT_TRUE(loadWith("", cfg, lm, "default"));
        EXPECT_FALSE(cfg.getNetworkConfig().gross_los_tested_edges);
        NetworkRunContext ctx(cfg, cfg.getNetworkConfig());
        EXPECT_FALSE(ctx.knobs.gl_tested_edges);
    }
    {
        LogManager lm;
        GnssConfig cfg;
        ASSERT_TRUE(loadWith(screenKeys(true), cfg, lm, "on"));
        EXPECT_TRUE(cfg.getNetworkConfig().gross_los_tested_edges);
        NetworkRunContext ctx(cfg, cfg.getNetworkConfig());
        EXPECT_TRUE(ctx.knobs.gl_tested_edges);
    }
    {
        // Without the screen the key is inert: its knob resolves off.
        LogManager lm;
        GnssConfig cfg;
        ASSERT_TRUE(loadWith("    \"gross_los_tested_edges\": true,\n", cfg, lm, "no_screen"));
        EXPECT_TRUE(cfg.getNetworkConfig().gross_los_tested_edges);
        NetworkRunContext ctx(cfg, cfg.getNetworkConfig());
        EXPECT_FALSE(ctx.knobs.gl_tested_edges);
    }
}

TEST(GrossLosTestedEdgesConfig, OffTheReleaseRuleIsTheOriginal) {
    // The default argument keeps the original rule: a lone row under the bar counts toward the
    // release (the two releases of PARK00AUS to E33 that rested on one).
    GrossLosState s = declared();
    EXPECT_EQ(networkGrossLosStep(s, testedClear(), 2, 2, 60.0), GrossLosEdge::None);
    EXPECT_EQ(networkGrossLosStep(s, loneRow(), 2, 2, 90.0), GrossLosEdge::Clear);
    EXPECT_EQ(s.untested_ep, 0);
    EXPECT_EQ(s.redeclare_n, 0);
    EXPECT_LT(s.last_release_s, 0.0);
}

TEST(GrossLosTestedEdgesConfig, OffNothingIsLeftOutAndAHandOffIsIgnored) {
    Bed b(false);
    const Eigen::VectorXd x = b.solve({});
    EXPECT_TRUE(networkGrossLosDeclaringNow(b.fx->run(), b.fx->ep(), b.residuals(x)).empty());

    // A hand-off in the epoch (none is written with the key off) changes nothing: the screen declares
    // on its own verdict of this solve.
    NetworkEpoch& e = b.fx->ep();
    GrossLosLeftOut g;
    g.station = kFaultSta;
    g.sat = satId(kFaultSat);
    g.cold = true;
    g.verdict.n_rows = 2;
    g.verdict.v_abs_max = 1000.0;
    e.events.solve.we_gross_los = { g };
    networkGrossLosScreen(b.fx->run(), e, GrossLosPhase::Decide, e.events);
    const NetworkGrossLosTallies& tal = b.fx->ctx().counters.gross_los;
    EXPECT_EQ(tal.cold_declared, 1);
    EXPECT_GT(tal.cold_v_over_max_m, 12.0);
    EXPECT_LT(tal.cold_v_over_max_m, 1000.0);
    EXPECT_EQ(tal.te_left_out, 0);
    EXPECT_EQ(tal.te_left_declared, 0);
    EXPECT_EQ(tal.te_left_not_declared, 0);
    EXPECT_EQ(tal.te_declared_in_solve, 0);
    EXPECT_EQ(tal.te_untested_epochs, 0);
    EXPECT_EQ(tal.te_redeclared, 0);
    const GrossLosState* st =
        net::getLos(b.fx->ctx().entities.los, kFaultSta, satId(kFaultSat), &net::LosState::gross_los);
    ASSERT_NE(st, nullptr);
    EXPECT_EQ(st->redeclare_n, 0);
    EXPECT_LT(st->last_release_s, 0.0);
    // The onset is marked: nothing left the rows out of this epoch.
    EXPECT_EQ(b.fx->ctx().carry.postfit_code.counters.quiet_onsets, 0);
}
