/**
 * @file test_sbasis_targets.cpp
 * @brief What a completed direction is held at (networkSbcContinuityTargets, network/solve/SbasisCompletion.hpp).
 */

#include <gtest/gtest.h>

#include "network/solve/Estimator.hpp"
#include "network/solve/SbasisCompletion.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "../support/NetworkTestRun.hpp"

#include <Eigen/Dense>

using namespace GnssProcessor;

/// The GPS pivot changes: the GPS clocks start from 0, and every bias and Galileo's clock keep their values.  Without a change
/// all keep them.
TEST(SbasisTargets, AChangeOfOnePivotTakesOnlyItsClocks) {
    NetworkTestRun    fx;
    NetworkEstimator& est = fx.est();
    for (const char* s : { "G01", "G02", "E05" }) est.registerClock(s);
    est.registerCodeBias("G02", "C1C");
    est.registerPhaseBias("G02", "L1C");
    est.registerPhaseBias("E05", "L1C");
    NetworkRunContext& ctx = fx.ctx();
    const auto carry = [&ctx](SharedParamKind kind, const char* sat, const char* signal, double value) {
        CarryPrior cp;
        cp.kind = kind;
        cp.sat = sat;
        cp.signal = signal;
        cp.value = value;
        ctx.carry.prev_carry.push_back(cp);
    };
    carry(SharedParamKind::Clock, "G02", "", 1.5);
    carry(SharedParamKind::Clock, "E05", "", -2.5);
    carry(SharedParamKind::CodeBias, "G02", "C1C", 0.4);
    carry(SharedParamKind::PhaseBias, "G02", "L1C", 7.0);
    carry(SharedParamKind::PhaseBias, "E05", "L1C", -4.0);
    for (const bool changed : { false, true }) {
        const Eigen::VectorXd x = networkSbcContinuityTargets(ctx, est, changed ? std::set<char>{ 'G' } : std::set<char>{});
        EXPECT_DOUBLE_EQ(x(est.clockColumn("G02")), changed ? 0.0 : 1.5);
        EXPECT_DOUBLE_EQ(x(est.clockColumn("E05")), -2.5);
        EXPECT_DOUBLE_EQ(x(est.codeBiasColumn("G02", "C1C")), 0.4);
        EXPECT_DOUBLE_EQ(x(est.phaseBiasColumn("G02", "L1C")), 7.0);
        EXPECT_DOUBLE_EQ(x(est.phaseBiasColumn("E05", "L1C")), -4.0);
    }
}
