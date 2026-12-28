/**
 * @file test_fixing_readout.cpp
 * @brief What the user's traces are given at an epoch that ends ahead of the fixing step: no fixing result and no rows of
 *        the held set's test, while the last step's result stays for the next epoch's own tests.
 *
 * Before, such an epoch showed the result of the last fixing step again under a new time, so a reader counted one fix
 * twice.  The epoch here is an empty one, which the engine turns away first of all.
 *
 * Suite @c FixingReadout is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "realtime/ConsumerTrace.hpp"
#include "realtime/RealTimeEngine.hpp"

namespace GnssProcessor {

struct FixingReadoutTestAccess {
    /// The state a fixing step leaves: AR ran and holds five pairs, with one row of the held set's test.
    static void afterAFixingStep(RealTimeEngine& engine) {
        engine.fixing_step_reached_ = true;
        engine.last_ar_ran_ = true;
        engine.last_ar_result_.success = true;
        engine.last_ar_result_.num_fixed = 10;
        engine.last_ar_result_.n_held_pairs = 5;
        engine.held_.test_rows.resize(1);
    }
};

}  // namespace GnssProcessor

using namespace GnssProcessor;

TEST(FixingReadout, AnEpochTurnedAwayShowsNoFix) {
    LogManager log;
    GnssConfig cfg;
    RealTimeEngine engine(cfg, log);
    EXPECT_FALSE(engine.arRanThisEpoch());

    FixingReadoutTestAccess::afterAFixingStep(engine);
    ASSERT_TRUE(engine.arRanThisEpoch());
    ASSERT_EQ(engine.heldTestRows().size(), 1u);

    EXPECT_FALSE(engine.processEpoch({}));
    EXPECT_FALSE(engine.arRanThisEpoch());
    EXPECT_TRUE(engine.heldTestRows().empty());
    ConsumerTraceRow row;
    fillConsumerTraceAr(row, engine.arRanThisEpoch(), engine.lastArResult());
    EXPECT_FALSE(row.ar_ran);
    EXPECT_FALSE(row.ar_success);
    EXPECT_EQ(row.num_fixed, 0);
    EXPECT_EQ(row.n_held, 0);
    EXPECT_EQ(row.ar_gate, "not_run");
    // The next epoch's tests still find the last step's result.
    EXPECT_TRUE(engine.lastArRan());
    EXPECT_EQ(engine.lastArResult().n_held_pairs, 5);
}

TEST(FixingReadout, ASubmittedEpochStartsWithoutAFix) {
    LogManager log;
    GnssConfig cfg;
    RealTimeEngine engine(cfg, log);
    FixingReadoutTestAccess::afterAFixingStep(engine);
    (void)engine.submitObservationEpoch({});
    EXPECT_FALSE(engine.arRanThisEpoch());
    FixingReadoutTestAccess::afterAFixingStep(engine);
    (void)engine.updateNetworkEpoch(GnssTime{ 2420, 100000.0 });
    EXPECT_FALSE(engine.arRanThisEpoch());
    EXPECT_TRUE(engine.lastArRan());
}
