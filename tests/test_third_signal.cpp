/**
 * @file test_third_signal.cpp
 * @brief Three-signal satellites do no harm (card GL5U, U1): which signals are a third carrier
 *        (realtime/ThirdSignal.hpp); removing one band from a modelled observation keeps the
 *        primary pair and the slip detectors' raw carrier; a GPS L1/L2/L5 satellite pair splits
 *        into its primary L1/L2 pair and one extra under the primary-band table (the split
 *        third_signal_float applies), and is not usable without the table.
 */

#include <gtest/gtest.h>

#include "filter/AmbiguityResolver.hpp"
#include "realtime/ThirdSignal.hpp"

#include <map>
#include <string>
#include <vector>

using namespace GnssProcessor;

namespace {
const std::map<std::string, std::string> kPrimary{ { "GPS", "12" }, { "Galileo", "15" } };
}

TEST(ThirdSignal, BandFiveIsAThirdSignalForGpsOnly) {
    EXPECT_TRUE(isThirdSignal("L5Q", "GPS", kPrimary));
    EXPECT_TRUE(isThirdSignal("C5X", "GPS", kPrimary));
    EXPECT_FALSE(isThirdSignal("L2W", "GPS", kPrimary));
    EXPECT_FALSE(isThirdSignal("L1C", "GPS", kPrimary));
    EXPECT_FALSE(isThirdSignal("L5Q", "Galileo", kPrimary));   // E5a is primary for Galileo
    EXPECT_FALSE(isThirdSignal("L5Q", "BeiDou", kPrimary));    // no entry: nothing is third
}

TEST(ThirdSignal, RemovingBandFiveKeepsThePrimaryPairAndTheRawCarrier) {
    PppObservation obs;
    for (const char* code : { "C1C", "L1C", "C2W", "L2W", "C5Q", "L5Q" }) {
        obs.observed[code] = 1.0;
        obs.modeled[code] = 1.0;
        obs.variances[code] = 1.0;
        obs.zenith_variances[code] = 1.0;
        obs.raw_observed[code] = 1.0;
    }
    obs.lli_flags["L5Q"] = 0;
    obs.observed["L1C_L2W"] = 1.0;   // an iono-free pair label is not a band-5 observable
    EXPECT_EQ(eraseBandObservables(obs, '5'), 2);
    EXPECT_EQ(obs.observed.count("C5Q") + obs.observed.count("L5Q"), 0u);
    EXPECT_EQ(obs.modeled.count("L5Q") + obs.variances.count("L5Q") + obs.zenith_variances.count("L5Q"), 0u);
    EXPECT_EQ(obs.lli_flags.count("L5Q"), 0u);
    EXPECT_EQ(obs.observed.size(), 5u);   // C1C L1C C2W L2W and the pair label
    EXPECT_EQ(obs.raw_observed.count("L5Q"), 1u);   // the slip detectors still see the carrier
}

TEST(ThirdSignal, AnL1L2L5PairSplitsOnItsPrimaryPairWithTheTable) {
    const std::vector<PairSignal> sig{ { "L1C", 1575.42e6 }, { "L2W", 1227.60e6 }, { "L5Q", 1176.45e6 } };
    const PrimaryExtraSplit with = splitPrimaryAndExtra("GPS", sig, kPrimary);
    ASSERT_TRUE(with.usable);
    EXPECT_EQ(with.hi, 0);
    EXPECT_EQ(with.lo, 1);
    ASSERT_EQ(with.extras.size(), 1u);
    EXPECT_EQ(with.extras[0], 2);
    // Without the table (both keys off) a pair with three signals is skipped: the harm U1 removes.
    const PrimaryExtraSplit without = splitPrimaryAndExtra("GPS", sig, {});
    EXPECT_FALSE(without.usable);
}
