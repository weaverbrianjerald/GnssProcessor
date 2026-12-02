/**
 * @file test_sat_bias_seed_clock.cpp
 * @brief The clock a satellite code-bias state is seeded against.
 *
 * A satellite code-bias state (estimation.estimate_sat_biases) is born for a code signal
 * without a published bias and seeded from that row's innovation, formed against the state
 * vector of the previous epoch.  The receiver clock of that state vector is the previous
 * epoch's: a receiver whose clock drifts (2.5 km per 30 s on a clock that drifts 1 ms an hour)
 * or steps by a millisecond puts that whole move into the seed, far outside the state's
 * sigma, and the row is then excluded at every epoch without its state ever being updated.
 * The seed is taken against this epoch's clock: the median innovation of the epoch's code rows
 * whose bias is published (seedClockShift, measurement/Seeds.hpp) is subtracted.
 *
 * The cases build the single-receiver model on synthetic GPS observations: five satellites
 * whose codes carry SSR code-bias records (covered), and a satellite rising at the second
 * epoch whose C2W has no record and a 4 m satellite bias.  The state vector is not updated
 * between the epochs, so its receiver clock stays at the first epoch's value, as it does when
 * a state is born before the epoch's update.
 */

#include <gtest/gtest.h>

#include "measurement/MeasurementModel.hpp"
#include "products/ProductParser.hpp"
#include "products/SsrCorrectionStore.hpp"
#include "rinex/RinexParser.hpp"
#include "filter/StateKeySchema.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>
#include "support/TestTempDir.hpp"   // per-process, per-test scratch directory

using namespace GnssProcessor;

namespace {

constexpr double kSatBiasSigmaM = 10.0;   // filter.initial_std.sat_bias of the configuration below
constexpr double kRisingBiasM   = 4.0;    // the rising satellite's C2W bias (no published record)
constexpr const char* kRising   = "G30";

class SatBiasSeedClock : public ::testing::Test {
protected:
    LogManager log;
    GnssConfig config;
    SsrCorrectionStore store;  // empty, and isolated from the process-wide store
    std::unique_ptr<ProductParser> products;
    std::unique_ptr<RinexParser> rinex;
    std::unique_ptr<StateManager> states;
    std::unique_ptr<PppModel> ppp;
    std::unique_ptr<MeasurementModel> model;

    /// An uncombined, undifferenced GPS configuration that estimates satellite code biases.
    void load() {
        const auto path = gnss_test::tempDir()
            / (std::string("sat_bias_seed_")
               + ::testing::UnitTest::GetInstance()->current_test_info()->name() + ".json");
        {
            std::ofstream out(path);
            out << R"({
                "processing": {"mode": "ppp-rtk", "active_systems": ["GPS"]},
                "estimation": {
                    "estimate_velocity": false,
                    "estimate_phase_clock": false,
                    "estimate_ifb": false,
                    "estimate_sat_biases": true,
                    "ambiguity_resolution": {"mode": 0},
                    "between_satellite_sd": {"enabled": false}
                },
                "filter": {"initial_std": {
                    "position": 1.0, "clock": 1.0, "troposphere": 0.1,
                    "ionosphere": 1.0, "ambiguity": 100.0, "sat_bias": 10.0
                }}
            })";
        }
        const bool loaded = config.loadFromJson(path, log);
        std::error_code ec;
        std::filesystem::remove(path, ec);
        ASSERT_TRUE(loaded);
        ASSERT_TRUE(config.isUncombinedEnabled());
        ASSERT_TRUE(config.estimateSatBiases());
        ASSERT_FALSE(config.enableBetweenSatelliteSd());
        products = std::make_unique<ProductParser>(config, log);
        rinex = std::make_unique<RinexParser>(config, log, *products);
        states = std::make_unique<StateManager>(5, log, config);
        ppp = std::make_unique<PppModel>(config, *products, log, *rinex);
        model = std::make_unique<MeasurementModel>(*states, *ppp, config, log);
        model->setSsrStore(&store);
        auto x = states->getStateVector();
        x.segment<3>(states->getPositionIndex()) = Eigen::Vector3d(6378137.0, 0.0, 0.0);
        states->setStateVector(x);
    }

    /// One satellite's code and phase on L1 and L2 at an epoch: each observed at the range plus
    /// the receiver clock @p clock_m (phase also plus a constant ambiguity), C2W also plus
    /// @p c2w_bias_m, C1W also plus @p c1w_error_m.
    static PppObservation observation(const std::string& sat, int epoch, double clock_m,
                                      double c2w_bias_m = 0.0, double c1w_error_m = 0.0) {
        PppObservation o{};
        o.satellite = sat;
        o.system = System::GPS;
        o.time = GnssTime{2418, 1000.0 + 30.0 * epoch};
        o.rx_pos_linearization = Eigen::Vector3d(6378137.0, 0.0, 0.0);
        o.los = Eigen::Vector3d(1.0, 1.0, 1.0).normalized();
        o.range = 2.2e7;
        o.sat_pos = o.rx_pos_linearization + o.range * o.los;
        o.elevation = 45.0;
        o.azimuth = 45.0;
        o.mf_w = std::sqrt(2.0);
        o.mf_d = std::sqrt(2.0);
        const auto add = [&](const std::string& signal, double offset) {
            o.modeled[signal] = o.range;
            o.observed[signal] = o.range + clock_m + offset;
            o.variances[signal] = signal[0] == 'L' ? 0.000025 : 0.25;
        };
        add("C1W", c1w_error_m);
        add("C2W", c2w_bias_m);
        add("L1W", 12.0);
        add("L2W", 7.0);
        return o;
    }

    /// Publish a zero SSR code bias for the listed signals of a satellite at an epoch, so its
    /// rows are covered and carry no satellite code-bias state.
    void publish(const std::string& sat, int epoch, const std::vector<std::string>& signals) {
        SsrHeader header;
        header.epoch_time = GnssTime{2418, 1000.0 + 30.0 * epoch};
        header.system = System::GPS;
        SsrCodeBias cb;
        cb.sat = sat;
        for (const auto& s : signals) cb.bias_per_signal[s] = 0.0;
        cb.received_time = header.epoch_time;
        store.pushCodeBias(cb, header);
    }

    /// Two epochs: four covered satellites at the first, the same four and the rising satellite
    /// at the second, with the receiver clock at @p clock2_m and an error of @p blunder_m on one
    /// covered C1W.  Returns the rising satellite's C2W bias state as born.
    double seedAfterClockMove(double clock2_m, double blunder_m) {
        const std::vector<std::string> covered{"G05", "G12", "G17", "G24"};
        std::vector<PppObservation> first;
        for (const auto& s : covered) {
            publish(s, 0, {"C1W", "C2W"});
            first.push_back(observation(s, 0, 0.0));
        }
        model->computeMeasurementUpdate(first, states->getStateVector());
        EXPECT_LT(states->getSatBiasIndex(StateKeys::makeSatBiasKey(kRising, "C2W")), 0);

        std::vector<PppObservation> second;
        for (const auto& s : covered) {
            publish(s, 1, {"C1W", "C2W"});
            second.push_back(observation(s, 1, clock2_m, 0.0, s == "G17" ? blunder_m : 0.0));
        }
        publish(kRising, 1, {"C1W"});   // C2W unpublished: the satellite code-bias state's signal
        second.push_back(observation(kRising, 1, clock2_m, kRisingBiasM));
        model->computeMeasurementUpdate(second, states->getStateVector());

        const int idx = states->getSatBiasIndex(StateKeys::makeSatBiasKey(kRising, "C2W"));
        EXPECT_GE(idx, 0) << "the rising satellite's C2W has no satellite code-bias state";
        EXPECT_LT(states->getSatBiasIndex(StateKeys::makeSatBiasKey(kRising, "C1W")), 0);
        return idx >= 0 ? states->getStateVector()(idx) : std::nan("");
    }
};

TEST_F(SatBiasSeedClock, AStateBornAfterTheClockMovedIsSeededWithinItsSigma) {
    load();
    // One epoch of a clock that drifts 1 ms an hour: 2.5 km in 30 s.
    const double seed = seedAfterClockMove(2500.0, 0.0);
    EXPECT_LT(std::abs(seed - kRisingBiasM), kSatBiasSigmaM) << "seed " << seed << " m";
    EXPECT_NEAR(seed, kRisingBiasM, 1e-6);
}

TEST_F(SatBiasSeedClock, AOneMillisecondClockStepStaysOutOfTheSeed) {
    load();
    // A 1 ms receiver clock step, with a 50 m error on one covered row: the median over the
    // satellites takes the step, not the error.
    const double seed = seedAfterClockMove(299792.458, 50.0);
    EXPECT_LT(std::abs(seed - kRisingBiasM), kSatBiasSigmaM) << "seed " << seed << " m";
    EXPECT_NEAR(seed, kRisingBiasM, 1e-6);
}

}  // namespace
