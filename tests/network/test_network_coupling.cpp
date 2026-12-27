// Unit tests for the conditional coupling-row seam
// (network/carry/Coupling.hpp, split out of Application::networkPassB_ at INC-7b).
// They exercise branches the 50-station byte-gate arms do not reach even with
// coupling live: the CouplingRowBuilder scalar / departed / kappa-shrink branches over
// a real registered estimator.  The builder takes explicit references, so it is
// directly constructible without a TestAccess shim.

#include <gtest/gtest.h>

#include "network/state/RunContext.hpp"
#include "network/solve/ChainDatum.hpp"   // eq34ShiftCarry (the D4 shift through the traversal)
#include "network/carry/Coupling.hpp"
#include "network/solve/Estimator.hpp"
#include "config/GnssConfigTypes.hpp"
#include "../support/CarriedTerms.hpp"   // coupledShared: a carried term with its identity

#include <Eigen/Dense>

#include <limits>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace GnssProcessor;

// --- CouplingRowBuilder over a real registered estimator --------------------

namespace {

// Minimal fixture: an estimator with one satellite clock + phase bias registered,
// plus the config/scratch a CouplingRowBuilder needs.  buildCplRow(col=0, ...)
// targets local A_r column 0.
struct BuilderFixture {
    NetworkEstimator est;
    GlobalVtecShConfig shc{};
    net::SatSignalTable tu_reinit_hist;   // the reinit history
    StationAssembly R;
    Eigen::Index clk_col{-1}, pb_col{-1}, sh_col{-1}, clk2_col{-1};

    /// @param second_clock register a second G-constellation clock (G02) before
    ///        beginEpoch().  The gauge-repair cases need a present same-constellation
    ///        recipient for the truncated column's coefficient; the layout is frozen at
    ///        beginEpoch(), so it cannot be added afterwards.  The default (false)
    ///        leaves the layout of every other case unchanged.
    explicit BuilderFixture(bool second_clock = false) {
        clk_col = est.registerClock("G01");
        if (second_clock) clk2_col = est.registerClock("G02");
        pb_col  = est.registerPhaseBias("G01", "L1C");
        sh_col  = est.registerVtecCoeff(1, 0, 'C');   // present SH column (the SH re-admission case)
        est.beginEpoch();
        R.A_s = Eigen::MatrixXd::Zero(0, est.numShared());
        R.A_r = Eigen::MatrixXd::Zero(0, 4);   // 4 local columns for the test
        R.w.resize(0);
        R.y.resize(0);
    }

    // `gauge` / `reinit` default to false, so every case that does not set them runs the
    // gauge-repair and reinit code paths with those knobs off.  Those cases, left unmodified, are the
    // proof that the knobs change nothing when off.
    CouplingRowBuilder builder(bool tu, bool gauge = false, bool reinit = false) {
        return CouplingRowBuilder{est, shc, /*q_clock=*/1e-4, /*q_cb=*/1e-4, /*q_pb=*/1e-4,
                                  tu, gauge, reinit, tu_reinit_hist, R};
    }
};

}  // namespace

// Scalar path: a coupling to a present shared column produces one PendCplRow with
// the shared term kept as an A_s coefficient and w = 1/var_eff.
TEST(NetworkCouplingTest, BuildScalarPresentColumnMakesPendRow) {
    BuilderFixture f;
    LocalCarry lc;
    lc.value_abs = 2.0;
    lc.last_seen_s = 0.0;
    lc.coupling = { gnss_test::coupledShared(SharedParamKind::Clock, "G01", "", 0, 0, 'C', /*sh_layer=*/0,
                                  /*coeff=*/0.8, /*s_prev=*/1.5, /*p_prev=*/0.2) };
    auto cb = f.builder(/*tu=*/false);
    cb.buildCplRow(/*col=*/0, /*x_lin_val=*/0.5, lc, /*var_eff=*/0.04, /*gap=*/30.0);

    ASSERT_EQ(cb.crows.size(), 1u);
    const PendCplRow& row = cb.crows[0];
    EXPECT_EQ(row.local_col, 0);
    ASSERT_EQ(row.shared.size(), 1u);
    EXPECT_EQ(row.shared[0].first, f.clk_col);
    EXPECT_DOUBLE_EQ(row.shared[0].second, 0.8);          // present coeff unchanged (tu off)
    EXPECT_DOUBLE_EQ(row.w, 1.0 / 0.04);                  // no departed/tu inflation
    // y = (value_abs - x_lin) + coeff * s_prev
    EXPECT_DOUBLE_EQ(row.y, (2.0 - 0.5) + 0.8 * 1.5);
    EXPECT_EQ(f.R.cpl_terms_present, 1);
    EXPECT_EQ(f.R.cpl_terms_departed, 0);
}

// A coupling to a shared parameter not registered this epoch is departed: on the
// scalar path it is marginalized into the row variance (sigma^2 += coeff^2 P_prev)
// and counted as a departed term.
TEST(NetworkCouplingTest, BuildScalarDepartedColumnMarginalizesIntoVariance) {
    BuilderFixture f;
    LocalCarry lc;
    lc.value_abs = 0.0;
    lc.last_seen_s = 0.0;
    lc.coupling = { gnss_test::coupledShared(SharedParamKind::Clock, "G99", "", 0, 0, 'C', /*sh_layer=*/0,
                                  /*coeff=*/0.5, /*s_prev=*/3.0, /*p_prev=*/9.0) };  // G99 not registered
    auto cb = f.builder(/*tu=*/false);
    cb.buildCplRow(/*col=*/1, /*x_lin_val=*/0.0, lc, /*var_eff=*/0.01, /*gap=*/30.0);

    ASSERT_EQ(cb.crows.size(), 1u);
    const PendCplRow& row = cb.crows[0];
    EXPECT_TRUE(row.shared.empty());                       // departed → no present A_s term
    EXPECT_DOUBLE_EQ(row.w, 1.0 / (0.01 + 0.5 * 0.5 * 9.0)); // sigma^2 = var_eff + coeff^2 P_prev
    EXPECT_EQ(f.R.cpl_terms_departed, 1);
    EXPECT_EQ(f.R.cpl_terms_present, 0);
}

// Border time update: a present column is kappa-shrunk (coeff * P/(P+q*dt))
// and the row variance inflated; the shrink is counted.
TEST(NetworkCouplingTest, BuildScalarTimeUpdateShrinksPresentColumn) {
    BuilderFixture f;
    LocalCarry lc;
    lc.value_abs = 0.0;
    lc.last_seen_s = 0.0;
    lc.coupling = { gnss_test::coupledShared(SharedParamKind::Clock, "G01", "", 0, 0, 'C', /*sh_layer=*/0,
                                  /*coeff=*/1.0, /*s_prev=*/0.0, /*p_prev=*/1.0) };
    const double q_clock = 1e-4, gap = 30.0;
    auto cb = f.builder(/*tu=*/true);
    cb.buildCplRow(/*col=*/0, /*x_lin_val=*/0.0, lc, /*var_eff=*/0.01, gap);

    ASSERT_EQ(cb.crows.size(), 1u);
    ASSERT_EQ(cb.crows[0].shared.size(), 1u);
    const double qj = q_clock * gap;
    const double kap = 1.0 / (1.0 + qj);                  // P/(P+q*dt), P=1
    // A single clock term is the only member of its (constellation,kind) group, so
    // tuGaugeRestore restores it fully back to the unshrunk coefficient.
    EXPECT_NEAR(cb.crows[0].shared[0].second, 1.0, 1e-12);
    EXPECT_EQ(f.R.cpl_terms_shrunk, 1);
    EXPECT_GT(cb.crows[0].shared[0].second, kap);          // restored above the raw kappa-shrink
}

// --- Truncated-row gauge defect and its repair ---------------------
//
// A harvested coupling row is gauge-invariant through Mᵀg_s = −g_r(c): its
// per-(constellation,kind) coefficient sum is whatever the harvest regression made it,
// and it has to stay there.  Deleting a departed column's coefficient moves that sum by
// −M_dep, which turns the row into a high-weight observation of the current datum gauge
// pinned at the old realization.
//
// These four cases pin the contract of the fix: the family sum is held at the harvest
// value, not set to zero (§13.2: a Galileo ambiguity row measures Σ_E = −1 exactly, so
// zeroing the sum would itself inject a gauge observation).

// The defect itself, with the knob off: the surviving coefficients sum to the harvest
// sum minus the departed coefficient.  This is the pre-registered "before" measurement.
TEST(NetworkCouplingTest, GaugeProjectOffLeavesTruncatedFamilySumShort) {
    BuilderFixture f(/*second_clock=*/true);   // a present recipient exists
    LocalCarry lc;
    lc.value_abs = 0.0;
    lc.last_seen_s = 0.0;
    lc.coupling = {
        gnss_test::coupledShared(SharedParamKind::Clock, "G01", "", 0, 0, 'C', 0, 0.5, 1.0, 0.2),
        gnss_test::coupledShared(SharedParamKind::Clock, "G02", "", 0, 0, 'C', 0, 0.3, 2.0, 0.2),
        gnss_test::coupledShared(SharedParamKind::Clock, "G99", "", 0, 0, 'C', 0, 0.2, 3.0, 0.4),  // departed
    };
    auto cb = f.builder(/*tu=*/false, /*gauge=*/false);
    cb.buildCplRow(0, 0.0, lc, /*var_eff=*/0.01, /*gap=*/30.0);

    ASSERT_EQ(cb.crows.size(), 1u);
    double sum = 0.0;
    for (const auto& sc : cb.crows[0].shared) sum += sc.second;
    EXPECT_NEAR(sum, 0.8, 1e-12);          // harvest sum 1.0 minus the departed 0.2
    EXPECT_EQ(f.R.cpl_gauge_held, 0);      // with the knob off: no repair, no counter movement
    EXPECT_EQ(f.R.cpl_gauge_orphan, 0);
}

// Armed: the departed coefficient is redistributed over the present same-constellation
// clocks, so the family sum returns to its harvest value.  The RHS follows the corrected
// coefficients, which keeps the row's prediction at ŝ_prev unchanged.
TEST(NetworkCouplingTest, GaugeProjectHoldsTruncatedFamilySumAtHarvestValue) {
    BuilderFixture f(/*second_clock=*/true);
    LocalCarry lc;
    lc.value_abs = 5.0;
    lc.last_seen_s = 0.0;
    lc.coupling = {
        gnss_test::coupledShared(SharedParamKind::Clock, "G01", "", 0, 0, 'C', 0, 0.5, 1.0, 0.2),
        gnss_test::coupledShared(SharedParamKind::Clock, "G02", "", 0, 0, 'C', 0, 0.3, 2.0, 0.2),
        gnss_test::coupledShared(SharedParamKind::Clock, "G99", "", 0, 0, 'C', 0, 0.2, 3.0, 0.4),  // departed
    };
    auto cb = f.builder(/*tu=*/false, /*gauge=*/true);
    cb.buildCplRow(0, 1.0, lc, /*var_eff=*/0.01, /*gap=*/30.0);

    ASSERT_EQ(cb.crows.size(), 1u);
    const PendCplRow& row = cb.crows[0];
    ASSERT_EQ(row.shared.size(), 2u);
    double sum = 0.0;
    for (const auto& sc : row.shared) sum += sc.second;
    EXPECT_NEAR(sum, 1.0, 1e-12);          // harvest sum restored (0.5 + 0.3 + 0.2)
    // The 0.2 deficit splits evenly over the two present recipients.
    EXPECT_NEAR(row.shared[0].second, 0.6, 1e-12);
    EXPECT_NEAR(row.shared[1].second, 0.4, 1e-12);
    // y = (value_abs − x_lin) + Σ corrected_coeff · s_prev, with the departed term's
    // own ŝ_prev absent (it was marginalized into the variance).
    EXPECT_NEAR(row.y, (5.0 - 1.0) + 0.6 * 1.0 + 0.4 * 2.0, 1e-12);
    // The projection leaves sigma^2 unchanged; the departed marginalization still applies.
    EXPECT_NEAR(row.w, 1.0 / (0.01 + 0.2 * 0.2 * 0.4), 1e-12);
    EXPECT_EQ(f.R.cpl_gauge_held, 1);
    EXPECT_EQ(f.R.cpl_gauge_orphan, 0);
}

// No present same-constellation recipient: the deficit has nowhere to go.  The row is
// left as it is and counted (invariant #4: the miss is reported, not partially fixed).
TEST(NetworkCouplingTest, GaugeProjectCountsOrphanWhenWholeFamilyDeparted) {
    BuilderFixture f;
    LocalCarry lc;
    lc.value_abs = 0.0;
    lc.last_seen_s = 0.0;
    lc.coupling = {
        gnss_test::coupledShared(SharedParamKind::Clock, "G98", "", 0, 0, 'C', 0, 0.4, 1.0, 0.1),  // departed
        gnss_test::coupledShared(SharedParamKind::Clock, "G99", "", 0, 0, 'C', 0, 0.2, 1.0, 0.1),  // departed
    };
    auto cb = f.builder(/*tu=*/false, /*gauge=*/true);
    cb.buildCplRow(0, 0.0, lc, /*var_eff=*/0.01, /*gap=*/30.0);

    ASSERT_EQ(cb.crows.size(), 1u);
    EXPECT_TRUE(cb.crows[0].shared.empty());
    EXPECT_EQ(f.R.cpl_gauge_held, 0);
    EXPECT_EQ(f.R.cpl_gauge_orphan, 1);
}

// The gauge repair is a strict generalization of the kappa shrink: with nothing truncated, the armed row
// is bit-identical to the unarmed one (the deficit map is seeded with nothing).
TEST(NetworkCouplingTest, GaugeProjectIsIdenticalWhenNothingTruncated) {
    BuilderFixture f(/*second_clock=*/true);
    LocalCarry lc;
    lc.value_abs = 2.0;
    lc.last_seen_s = 0.0;
    lc.coupling = {
        gnss_test::coupledShared(SharedParamKind::Clock, "G01", "", 0, 0, 'C', 0, 0.5, 1.0, 0.2),
        gnss_test::coupledShared(SharedParamKind::Clock, "G02", "", 0, 0, 'C', 0, 0.3, 2.0, 0.2),
    };
    auto off = f.builder(/*tu=*/false, /*gauge=*/false);
    off.buildCplRow(0, 0.5, lc, 0.01, 30.0);
    BuilderFixture g(/*second_clock=*/true);
    auto on = g.builder(/*tu=*/false, /*gauge=*/true);
    on.buildCplRow(0, 0.5, lc, 0.01, 30.0);

    ASSERT_EQ(off.crows.size(), 1u);
    ASSERT_EQ(on.crows.size(), 1u);
    ASSERT_EQ(off.crows[0].shared.size(), on.crows[0].shared.size());
    for (size_t i = 0; i < off.crows[0].shared.size(); ++i) {
        EXPECT_EQ(off.crows[0].shared[i].first, on.crows[0].shared[i].first);
        EXPECT_DOUBLE_EQ(off.crows[0].shared[i].second, on.crows[0].shared[i].second);
    }
    EXPECT_DOUBLE_EQ(off.crows[0].y, on.crows[0].y);
    EXPECT_DOUBLE_EQ(off.crows[0].w, on.crows[0].w);
    EXPECT_EQ(g.R.cpl_gauge_held, 0);
}

// --- Reinit route independent of the kappa knob --------------------
//
// A column re-realized since this row's harvest carries an unknown frame step in its
// stashed ŝ_prev.  With the reinit-sources route on, such a column takes the departed route whether or
// not carry_coupling_time_update is on.  With the reinit-sources route and the time update both off, the
// retired-frame value folds at full weight on the plain conditional-coupling path (the legacy case).
TEST(NetworkCouplingTest, ReinitSourcesRouteToDepartedWithTimeUpdateOff) {
    BuilderFixture f;
    // A (kind,sat,signal) mark, as the phase-anchor / eq34 re-reference feeds write it.
    net::put(f.tu_reinit_hist, *net::satSignalKey("G01", "L1C"), &net::SatSignalState::tu_reinit)[SharedParamKind::PhaseBias] = 100.0;
    LocalCarry lc;
    lc.value_abs = 0.0;
    lc.last_seen_s = 50.0;            // harvested before the re-realization at t=100
    lc.coupling = { gnss_test::coupledShared(SharedParamKind::PhaseBias, "G01", "L1C", 0, 0, 'C', 0,
                                  /*coeff=*/0.7, /*s_prev=*/9.0, /*p_prev=*/0.25) };

    // kappa off, reinit-sources off: the stale column folds as a full-weight present term.
    auto legacy = f.builder(/*tu=*/false, /*gauge=*/false, /*reinit=*/false);
    legacy.buildCplRow(0, 0.0, lc, 0.01, 30.0);
    ASSERT_EQ(legacy.crows.size(), 1u);
    EXPECT_EQ(legacy.crows[0].shared.size(), 1u);
    EXPECT_EQ(f.R.cpl_terms_present, 1);

    // kappa still off, reinit-sources on: it takes the departed route (kappa = 0).
    BuilderFixture g;
    net::put(g.tu_reinit_hist, *net::satSignalKey("G01", "L1C"), &net::SatSignalState::tu_reinit)[SharedParamKind::PhaseBias] = 100.0;
    auto fixed = g.builder(/*tu=*/false, /*gauge=*/false, /*reinit=*/true);
    fixed.buildCplRow(0, 0.0, lc, 0.01, 30.0);
    ASSERT_EQ(fixed.crows.size(), 1u);
    EXPECT_TRUE(fixed.crows[0].shared.empty());
    EXPECT_EQ(g.R.cpl_terms_departed, 1);
    EXPECT_NEAR(fixed.crows[0].w, 1.0 / (0.01 + 0.7 * 0.7 * 0.25), 1e-12);
}

// The clock-QC feeds write the satellite-wide wildcard (empty signal), which matches
// every signal of that satellite, so the widened key still covers the legacy feed.
TEST(NetworkCouplingTest, ReinitSatWideWildcardMatchesAnySignal) {
    BuilderFixture f;
    net::put(f.tu_reinit_hist, *net::satSignalKey("G01", ""), &net::SatSignalState::tu_reinit)[SharedParamKind::PhaseBias] = 100.0;
    LocalCarry lc;
    lc.value_abs = 0.0;
    lc.last_seen_s = 50.0;
    lc.coupling = { gnss_test::coupledShared(SharedParamKind::PhaseBias, "G01", "L1C", 0, 0, 'C', 0,
                                  0.7, 9.0, 0.25) };
    auto cb = f.builder(/*tu=*/false, /*gauge=*/false, /*reinit=*/true);
    cb.buildCplRow(0, 0.0, lc, 0.01, 30.0);
    ASSERT_EQ(cb.crows.size(), 1u);
    EXPECT_TRUE(cb.crows[0].shared.empty());   // wildcard matched the L1C term
    EXPECT_EQ(f.R.cpl_terms_departed, 1);
}

// appendCouplingRows (scalar) scatters the buffered PendCplRows into R.A_s/A_r/w/y
// as a trailing block and records the refloat handles.
TEST(NetworkCouplingTest, AppendScalarScattersRowsIntoStationBlock) {
    BuilderFixture f;
    LocalCarry lc;
    lc.value_abs = 2.0;
    lc.last_seen_s = 0.0;
    lc.coupling = { gnss_test::coupledShared(SharedParamKind::Clock, "G01", "", 0, 0, 'C', /*sh_layer=*/0,
                                  0.8, 1.5, 0.2) };
    auto cb = f.builder(/*tu=*/false);
    cb.buildCplRow(/*col=*/0, /*x_lin_val=*/0.5, lc, /*var_eff=*/0.04, /*gap=*/30.0);
    cb.appendCouplingRows();

    ASSERT_EQ(f.R.A_s.rows(), 1);
    ASSERT_EQ(f.R.A_r.rows(), 1);
    EXPECT_EQ(f.R.cpl_row_start, 0);
    ASSERT_EQ(f.R.cpl_row_local_cols.size(), 1u);
    EXPECT_EQ(f.R.cpl_row_local_cols[0], 0);
    EXPECT_DOUBLE_EQ(f.R.A_r(0, 0), 1.0);                  // +1 on the carried local
    EXPECT_DOUBLE_EQ(f.R.A_s(0, f.clk_col), 0.8);          // M_r on the shared border
    EXPECT_DOUBLE_EQ(f.R.w(0), 1.0 / 0.04);
    EXPECT_TRUE(f.R.carry_cols.empty());                  // scalar coupling bypasses addStationPrior
}

// --- phaseBiasShiftOf: the eq34 D4 §14 re-base, through the traversal ---------
// CoupledShared::s_prev and CarryPrior::value are the same number for the same
// identity, so the D4 v2-shift that applies `cp.value += s` applies the same `+s` to
// every matching coupling term and to nothing else (one rule,
// phaseBiasShiftOf, applied to every reference eq34ShiftCarry walks).

// Selectivity: only the PhaseBias entry whose (sat, signal) is in shift_sat
// moves, by exactly +s, and only s_prev moves (coeff / p_prev untouched).
TEST(NetworkCouplingTest, Eq34RebaseShiftsOnlyMatchingPhaseBiasSprev) {
    NetworkCarryState carry; net::NetworkEntities carry_ent;
    LocalCarry lc{0.0, 1e-4, 100.0};
    lc.coupling = {
        gnss_test::coupledShared(SharedParamKind::PhaseBias, "G05", "L1C", 0, 0, 'C', 0, 0.25, 1.5, 0.01),
        gnss_test::coupledShared(SharedParamKind::PhaseBias, "G07", "L1C", 0, 0, 'C', 0, 0.25, 1.5, 0.01),  // other sat
        gnss_test::coupledShared(SharedParamKind::PhaseBias, "G05", "L2W", 0, 0, 'C', 0, 0.25, 1.5, 0.01),  // other signal
        gnss_test::coupledShared(SharedParamKind::Clock,     "G05", "",    0, 0, 'C', 0, 0.50, 3.0, 0.02),  // clock, shifted sat
        gnss_test::coupledShared(SharedParamKind::CodeBias,  "G05", "L1C", 0, 0, 'C', 0, 0.10, -2.0, 0.03), // code bias, same key
        gnss_test::coupledShared(SharedParamKind::VtecSh,    "",    "",    2, 1, 'S', 0, 0.05, 4.0, 0.04),  // SH coefficient
    };
    net::put(carry_ent.stations, StationId{0}, &net::StationState::zwd) = lc;
    const std::map<std::pair<std::string, std::string>, double> shift{{{"G05", "L1C"}, 0.75}};

    long long n_values = 0, n_terms = 0;
    eq34ShiftCarry(carry, carry_ent, shift, {}, {}, n_values, n_terms);
    EXPECT_EQ(n_terms, 1);
    EXPECT_EQ(n_values, 0);
    const auto& cpl = net::put(carry_ent.stations, StationId{0}, &net::StationState::zwd).coupling;
    EXPECT_DOUBLE_EQ(cpl[0].s_prev, 2.25);   // 1.5 + 0.75, same sign as cp.value += s
    EXPECT_DOUBLE_EQ(cpl[0].coeff, 0.25);
    EXPECT_DOUBLE_EQ(cpl[0].p_prev, 0.01);
    EXPECT_DOUBLE_EQ(cpl[1].s_prev, 1.5);
    EXPECT_DOUBLE_EQ(cpl[2].s_prev, 1.5);
    EXPECT_DOUBLE_EQ(cpl[3].s_prev, 3.0);
    EXPECT_DOUBLE_EQ(cpl[4].s_prev, -2.0);
    EXPECT_DOUBLE_EQ(cpl[5].s_prev, 4.0);
}

// Guards mirror the prev_carry walk: a zero or non-finite shift is skipped (not
// applied, not counted), and empty inputs move nothing.
TEST(NetworkCouplingTest, Eq34RebaseSkipsZeroAndNonFiniteShifts) {
    const std::map<std::pair<std::string, std::string>, double> shift{
        {{"G05", "L1C"}, 0.0},
        {{"G07", "L1C"}, std::numeric_limits<double>::quiet_NaN()},
        {{"G09", "L1C"}, -0.5},
    };
    EXPECT_EQ(phaseBiasShiftOf(shift, "G05", "L1C"), 0.0);
    EXPECT_EQ(phaseBiasShiftOf(shift, "G07", "L1C"), 0.0);
    EXPECT_EQ(phaseBiasShiftOf(shift, "G09", "L1C"), -0.5);
    EXPECT_EQ(phaseBiasShiftOf(shift, "G09", "L2W"), 0.0);

    NetworkCarryState carry; net::NetworkEntities carry_ent;
    LocalCarry lc{0.0, 1e-4, 100.0};
    lc.coupling = {
        gnss_test::coupledShared(SharedParamKind::PhaseBias, "G05", "L1C", 0, 0, 'C', 0, 0.25, 1.5, 0.01),
        gnss_test::coupledShared(SharedParamKind::PhaseBias, "G07", "L1C", 0, 0, 'C', 0, 0.25, 1.5, 0.01),
        gnss_test::coupledShared(SharedParamKind::PhaseBias, "G09", "L1C", 0, 0, 'C', 0, 0.25, 1.5, 0.01),
    };
    net::put(carry_ent.stations, StationId{0}, &net::StationState::zwd) = lc;
    long long n_values = 0, n_terms = 0;
    eq34ShiftCarry(carry, carry_ent, shift, {}, {}, n_values, n_terms);
    EXPECT_EQ(n_terms, 1);
    const auto& cpl = net::put(carry_ent.stations, StationId{0}, &net::StationState::zwd).coupling;
    EXPECT_DOUBLE_EQ(cpl[0].s_prev, 1.5);
    EXPECT_DOUBLE_EQ(cpl[1].s_prev, 1.5);
    EXPECT_DOUBLE_EQ(cpl[2].s_prev, 1.0);

    NetworkCarryState empty_carry; net::NetworkEntities empty_carry_ent;
    eq34ShiftCarry(empty_carry, empty_carry_ent, shift, {}, {}, n_values, n_terms);
    EXPECT_EQ(n_values + n_terms, 0);
    eq34ShiftCarry(carry, carry_ent, {}, {}, {}, n_values, n_terms);
    EXPECT_EQ(n_values + n_terms, 0);
    EXPECT_DOUBLE_EQ(cpl[2].s_prev, 1.0);    // the empty shift touched nothing
}

// --- Re-admission re-coupling edge (network.readmit_coupling_marg_ep) --------------
//
// A satellite inside its post-re-admission window takes the departed route even
// though its column is present and bound: the row drops the coefficient and adds
// M²·P_prev to σ² (the q=∞ marginalization), so no carried row conditions on a
// column whose realization is still settling after its cold re-registration.
// Outside the window (expired, another satellite, null map) the row is the legacy
// present-term row bit-for-bit, and an SH column (no satellite) is never diverted.
TEST(NetworkCouplingTest, ReadmitWindowDivertsThePresentColumnAndExpires) {
    LocalCarry lc;
    lc.value_abs = 2.0;
    lc.last_seen_s = 0.0;
    lc.coupling = { gnss_test::coupledShared(SharedParamKind::Clock, "G01", "", 0, 0, 'C', 0,
                                  /*coeff=*/0.8, /*s_prev=*/1.5, /*p_prev=*/0.2) };
    const double var = 0.01;

    BuilderFixture off_f;
    auto off = off_f.builder(/*tu=*/false);
    off.buildCplRow(/*col=*/0, /*x_lin_val=*/0.5, lc, var, 30.0);
    ASSERT_EQ(off.crows.size(), 1u);
    ASSERT_EQ(off.crows[0].shared.size(), 1u);
    EXPECT_EQ(off.crows[0].w, 1.0 / var);
    EXPECT_EQ(off_f.R.cpl_readmit_diverted, 0);

    // Inside the window: loop epoch 10 < expiry 12.
    net::SatTable marg;   // readmit_marg
    net::put(marg, *net::satIdKey("G01"), &net::SatelliteState::readmit_marg) = 12;
    BuilderFixture in_f;
    auto in = in_f.builder(/*tu=*/false);
    in.sats = &marg;
    in.loop_ep      = 10;
    in.buildCplRow(0, 0.5, lc, var, 30.0);
    ASSERT_EQ(in.crows.size(), 1u);
    EXPECT_TRUE(in.crows[0].shared.empty()) << "the present column must be dropped";
    EXPECT_DOUBLE_EQ(in.crows[0].w, 1.0 / (var + 0.8 * 0.8 * 0.2));
    EXPECT_DOUBLE_EQ(in.crows[0].y, 2.0 - 0.5) << "no s_prev term without the coefficient";
    EXPECT_EQ(in_f.R.cpl_readmit_diverted, 1);
    EXPECT_EQ(in_f.R.cpl_terms_departed, 1);
    EXPECT_EQ(in_f.R.cpl_terms_present, 0);

    // Expired (loop epoch == expiry): the legacy row again.
    BuilderFixture ex_f;
    auto ex = ex_f.builder(/*tu=*/false);
    ex.sats = &marg;
    ex.loop_ep      = 12;
    ex.buildCplRow(0, 0.5, lc, var, 30.0);
    ASSERT_EQ(ex.crows.size(), 1u);
    EXPECT_EQ(ex.crows[0].w, off.crows[0].w);
    EXPECT_EQ(ex.crows[0].y, off.crows[0].y);
    ASSERT_EQ(ex.crows[0].shared.size(), 1u);
    EXPECT_EQ(ex_f.R.cpl_readmit_diverted, 0);

    // Another satellite's window: untouched.
    net::SatTable other;   // readmit_marg
    net::put(other, *net::satIdKey("G02"), &net::SatelliteState::readmit_marg) = 100;
    BuilderFixture ot_f;
    auto ot = ot_f.builder(/*tu=*/false);
    ot.sats = &other;
    ot.loop_ep      = 10;
    ot.buildCplRow(0, 0.5, lc, var, 30.0);
    ASSERT_EQ(ot.crows.size(), 1u);
    EXPECT_EQ(ot.crows[0].w, off.crows[0].w);
    EXPECT_EQ(ot_f.R.cpl_readmit_diverted, 0);

    // An SH column has no satellite: never diverted, even by an empty-sat entry.
    LocalCarry lsh;
    lsh.value_abs = 1.0;
    lsh.last_seen_s = 0.0;
    lsh.coupling = { gnss_test::coupledShared(SharedParamKind::VtecSh, "", "", 1, 0, 'C', 0,
                                   /*coeff=*/0.3, /*s_prev=*/2.0, /*p_prev=*/0.05) };
    net::SatTable empty_sat;   // readmit_marg
    net::put(empty_sat, *net::satIdKey(""), &net::SatelliteState::readmit_marg) = 100;
    BuilderFixture sh_f;
    auto sh = sh_f.builder(/*tu=*/false);
    sh.sats = &empty_sat;
    sh.loop_ep      = 1;
    sh.buildCplRow(0, 0.0, lsh, var, 30.0);
    ASSERT_EQ(sh.crows.size(), 1u);
    EXPECT_EQ(sh.crows[0].shared.size(), 1u);
    EXPECT_EQ(sh_f.R.cpl_readmit_diverted, 0);
}
