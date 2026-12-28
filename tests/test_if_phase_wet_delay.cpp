/**
 * @file test_if_phase_wet_delay.cpp
 * @brief The wet delay in the IF-phase slip test's values (IfPhaseSlipDetector::setWetDelay,
 *        network.cycle_slip.if_phase_td_wet_delay).
 *
 * The modelled phases hold no wet delay.  Over a gap of an hour the slant wet delay of a line of sight changes by the zenith
 * value times the change of the mapping function, decimetres at low elevation, and nothing has slipped.  Each case builds two
 * neighbouring epochs of six satellites whose observed less modelled phase is that slant delay and a third an hour later, and
 * reads the published differences.  Between neighbouring epochs nothing is taken out.
 */

#include <gtest/gtest.h>

#include "common/PppObservation.hpp"
#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "network/slip/SlipQc.hpp"   // ifTdSigma
#include "slip/IfPhaseSlipDetector.hpp"

#include <Eigen/Dense>
#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace GnssProcessor {
namespace {

constexpr double kZenithM  = 0.14;     // the network's middle on 2026 day 146
constexpr double kUnknown  = std::numeric_limits<double>::quiet_NaN();
constexpr double kDegToRad = 0.017453292519943295;
constexpr double kStop     = 500000.0;          // the last epoch before the gap
constexpr double kBack     = kStop + 3600.0;    // the first after it
constexpr double kStepS    = 30.0;

double mapping(double elev_deg) { return 1.0 / std::sin(elev_deg * kDegToRad); }

using Elevations = std::map<std::string, double>;

/// Before the gap, and an hour later: three satellites sink, two rise, the reference stays the highest.
const Elevations kBefore{ { "G01", 80.0 }, { "G02", 60.0 }, { "G03", 40.0 }, { "G04", 35.0 }, { "G05", 16.0 }, { "G06", 22.0 } };
const Elevations kAfter{ { "G01", 75.0 }, { "G02", 35.0 }, { "G03", 18.0 }, { "G04", 15.0 }, { "G05", 40.0 }, { "G06", 50.0 } };

struct Bed {
    LogManager          log_manager;
    GnssConfig          config;
    IfPhaseSlipDetector det{ config, log_manager };

    Bed() { det.setDeferFlagging(true); }

    /// One epoch: each phase holds a constant of its satellite, the slant wet delay and @p slip.
    void step(double tow, const Elevations& elev, std::optional<double> given, const std::map<std::string, double>& slip = {}) {
        std::vector<PppObservation> epoch;
        for (const auto& [sat, e] : elev) {
            PppObservation obs{};
            obs.satellite = sat;
            obs.system    = System::GPS;
            obs.time      = GnssTime{ 2400, tow };
            obs.elevation = e;
            obs.mf_w      = mapping(e);
            obs.los       = Eigen::Vector3d(0.0, 0.0, 1.0);
            const double own = 0.01 * static_cast<double>(sat.back() - '0');
            for (const char* sig : { "L1C", "L2W" }) {
                obs.modeled[sig]  = 0.0;
                obs.observed[sig] = own + kZenithM * mapping(e) + (slip.count(sat) ? slip.at(sat) : 0.0);
            }
            epoch.push_back(std::move(obs));
        }
        det.setEpochStamp(tow);
        if (given) {
            const IfPhaseSlipDetector::WetDelay z{ *given, sigma_m * sigma_m, kStop, q };
            det.setWetDelay(std::isfinite(*given) ? &z : nullptr);
        }
        det.detect(epoch);
    }
    /// The two last epochs before the gap: the detector knows the step between epochs.
    void before(std::optional<double> given) {
        step(kStop - kStepS, kBefore, given);
        step(kStop, kBefore, given);
    }
    double sigma_m{ 0.0 };   ///< The standard deviation given with the wet delay, estimated at the last epoch before the gap.
    double q{ 0.0 };         ///< Its process noise (m^2/s).
    double value(const std::string& sat) const { return det.getLastIfJumps().at(sat).delta_grad_m; }
    double largest() const {
        double m = 0.0;
        for (const auto& [sat, j] : det.getLastIfJumps())
            if (std::isfinite(j.delta_grad_m)) m = std::max(m, std::abs(j.delta_grad_m));
        return m;
    }
};

// Over an hour the values hold decimetres that are no slip; with the carried wet delay they hold nothing.
TEST(IfPhaseWetDelay, AnHoursChangeIsTakenOut) {
    Bed without;
    without.before(std::nullopt);
    without.step(kBack, kAfter, std::nullopt);
    EXPECT_GT(without.largest(), 0.107) << "over the bar of the network's slip test with nothing slipped";
    EXPECT_EQ(without.det.wetDelayLargest().change_m, 0.0);

    Bed with;
    with.before(kZenithM);
    with.step(kBack, kAfter, kZenithM);
    EXPECT_LT(with.largest(), 1e-9);
    EXPECT_EQ(with.det.wetDelayLargest().over_s, 3600.0);
    EXPECT_NEAR(with.det.wetDelayLargest().change_m,
                kZenithM * std::abs((mapping(15.0) - mapping(35.0)) - (mapping(75.0) - mapping(80.0))), 1e-9);
}

// Between neighbouring epochs the values are the same to the bit whether a wet delay is given or not, and no share of it is
// published: only a difference that spans missed epochs is corrected, one missed epoch included.
TEST(IfPhaseWetDelay, NeighbouringEpochsAreLeftAsTheyAre) {
    Bed without, with;
    with.sigma_m = 0.03;
    const auto both = [&](double tow, const Elevations& elev) {
        without.step(tow, elev, std::nullopt);
        with.step(tow, elev, kZenithM);
    };
    Elevations sky = kBefore;
    both(kStop, sky);
    for (int k = 1; k <= 20; ++k) {
        sky["G05"] += 0.2;
        sky["G04"] -= 0.2;
        both(kStop + k * kStepS, sky);
        EXPECT_GT(without.largest(), 0.0) << k;
        for (const auto& [sat, e] : sky) {
            EXPECT_EQ(with.value(sat), without.value(sat)) << sat << " at step " << k;
            EXPECT_EQ(with.det.getLastIfJumps().at(sat).wet_sigma_m, 0.0) << sat;
        }
    }
    EXPECT_EQ(with.det.wetDelayLargest().change_m, 0.0);
    EXPECT_EQ(with.det.wetDelayLargest().spans, 0);

    both(kStop + 22 * kStepS, kAfter);   // one epoch missed
    EXPECT_GT(without.largest(), 0.107);
    EXPECT_LT(with.largest(), 1e-9);
    EXPECT_EQ(with.det.wetDelayLargest().over_s, 2.0 * kStepS);
    EXPECT_EQ(with.det.wetDelayLargest().spans, 1);
    EXPECT_EQ(with.det.wetDelayLargest().corrected, 1);
}

// What is not known of the wet delay is published with every value, by the change of its mapping function.
TEST(IfPhaseWetDelay, ItsUncertaintyIsPublished) {
    Bed b;
    b.sigma_m = 0.03;
    b.q       = 0.0016 / 3600.0;   // 4 cm in an hour: 5 cm in all
    b.before(kZenithM);
    b.step(kBack, kAfter, kZenithM);
    const double ref = mapping(75.0) - mapping(80.0);
    for (const char* sat : { "G02", "G03", "G04", "G05", "G06" })
        EXPECT_NEAR(b.det.getLastIfJumps().at(sat).wet_sigma_m,
                    0.05 * std::abs(mapping(kAfter.at(sat)) - mapping(kBefore.at(sat)) - ref), 1e-9) << sat;
    EXPECT_EQ(b.det.getLastIfJumps().at("G01").wet_sigma_m, 0.0) << "the reference is compared with itself";
    Bed without;
    without.before(std::nullopt);
    without.step(kBack, kAfter, std::nullopt);
    EXPECT_EQ(without.det.getLastIfJumps().at("G04").wet_sigma_m, 0.0);
}

// A value known no better than its own size stays in: taking it out would add more than it removes.
TEST(IfPhaseWetDelay, AValueNotKnownYetStaysIn) {
    Bed plain, first, known;
    plain.before(std::nullopt);
    plain.step(kBack, kAfter, std::nullopt);
    first.sigma_m = 0.60;   // a station at its first epochs
    first.before(-0.64);
    first.step(kBack, kAfter, -0.64);
    for (const auto& [sat, e] : kAfter) EXPECT_EQ(first.value(sat), plain.value(sat)) << sat;
    EXPECT_GT(first.det.getLastIfJumps().at("G04").wet_sigma_m, 0.5) << "and the bar says so";
    known.sigma_m = 0.09;   // the root of two times it is 0.127
    known.before(kZenithM);
    known.step(kBack, kAfter, kZenithM);
    EXPECT_LT(known.largest(), 1e-9);
}

// The network drops the carried value of a station that is away for a quarter of an hour: the last one given stays in use.
TEST(IfPhaseWetDelay, TheLastValueGivenIsKept) {
    Bed b;
    b.before(kZenithM);
    b.step(kBack, kAfter, kUnknown);
    EXPECT_LT(b.largest(), 1e-9);
}

// Route D reads a stop on copies: what they took out is told to the detector that goes on.
TEST(IfPhaseWetDelay, ACopyReportsBack) {
    Bed b;
    b.before(kZenithM);
    IfPhaseSlipDetector own(b.det);
    b.step(kBack, kAfter, kZenithM);
    EXPECT_EQ(own.wetDelayLargest().change_m, 0.0);
    own.foldWetDelayLargest(b.det);
    EXPECT_EQ(own.wetDelayLargest().change_m, b.det.wetDelayLargest().change_m);
    EXPECT_EQ(own.wetDelayLargest().over_s, 3600.0);
    EXPECT_EQ(own.wetDelayLargest().spans, 1);
    EXPECT_EQ(own.wetDelayLargest().corrected, 1);
}

// One sigma of a value: without a share of the wet delay the scale times the map to the bit, with one their root sum of squares.
TEST(IfPhaseWetDelay, TheBarTakesTheShare) {
    EXPECT_EQ(ifTdSigma(0.0021, 3.7, 0.0), 0.0021 * 3.7);
    EXPECT_NEAR(ifTdSigma(0.003, 1.0, 0.004), 0.005, 1e-15);
}

// What slipped is still there, at its own size.
TEST(IfPhaseWetDelay, ASlipKeepsItsSize) {
    Bed b;
    b.before(kZenithM);
    b.step(kBack, kAfter, kZenithM, { { "G04", 0.19 } });
    EXPECT_NEAR(b.value("G04"), 0.19, 1e-9);
    EXPECT_NEAR(b.value("G05"), 0.0, 1e-9);
}

// The reference of the epoch before is gone: the chain takes another one and is moved by the median of its differences.
TEST(IfPhaseWetDelay, HoldsWhenTheReferenceChanges) {
    Elevations later = kAfter;
    later.erase("G01");
    Bed without, with;
    without.before(std::nullopt);
    without.step(kBack, later, std::nullopt);
    EXPECT_GT(without.largest(), 0.1);
    with.before(kZenithM);
    with.step(kBack, later, kZenithM);
    EXPECT_LT(with.largest(), 1e-9);
}

// A satellite that was not there before becomes the reference: its own change is not known, the others still agree.
TEST(IfPhaseWetDelay, HoldsWithANewSatelliteAsReference) {
    Elevations later = kAfter;
    later.erase("G01");
    later["G07"] = 85.0;
    Bed b;
    b.before(kZenithM);
    b.step(kBack, later, kZenithM);
    for (const char* sat : { "G02", "G03", "G04", "G05", "G06" }) EXPECT_NEAR(b.value(sat), 0.0, 1e-9) << sat;
}

// A station without a carried wet delay is as before, and one that has its value only later is corrected from then on.
TEST(IfPhaseWetDelay, AnUnknownValueTakesNothingOut) {
    Bed plain, unknown, later;
    plain.before(std::nullopt);
    plain.step(kBack, kAfter, std::nullopt);
    unknown.before(kUnknown);
    unknown.step(kBack, kAfter, kUnknown);
    for (const auto& [sat, e] : kAfter)
        if (std::isfinite(plain.value(sat))) EXPECT_EQ(unknown.value(sat), plain.value(sat)) << sat;
    EXPECT_EQ(unknown.det.wetDelayLargest().spans, 1);
    EXPECT_EQ(unknown.det.wetDelayLargest().corrected, 0) << "a gap was there and nothing could be taken out";
    later.before(kUnknown);   // none was ever given
    later.step(kBack, kAfter, kZenithM);
    EXPECT_LT(later.largest(), 1e-9) << "the mapping functions of the epoch before were kept";
}

} // namespace
} // namespace GnssProcessor
