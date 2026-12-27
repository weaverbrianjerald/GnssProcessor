/**
 * @file test_dd_wet_delay_state.cpp
 * @brief The differential wet delay of a baseline (baseline.estimate_differential_tropo) leaves the innovations of the
 *        phase rows that carry it.
 *
 * Both model runs of a baseline take a wet delay of zero, so a double difference still holds what the rover's zenith
 * wet delay exceeds the reference's by.  The filter carries that as one state, and the phase rows read it through
 * (wet mapping of the satellite) - (wet mapping of the pivot).  The innovation is formed against the state, so it takes
 * out the ambiguity and the wet delay alike.  A wet delay that stays in the innovation is added to the state again at
 * every update: the state runs away from the observations and takes the position with it.
 *
 * The world is synthetic and free of noise: eight GPS satellites on moving lines of sight, a rover whose position, wet
 * delay and phase offsets are planted, and code and phase on L1 and L2.  One satellite rises, and the pivot sets.
 *
 * Suites @c DdWetDelayState and @c DdWetDelayFilter are owned solely by this file.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "filter/KalmanFilter.hpp"
#include "filter/StateKeySchema.hpp"
#include "filter/StateManager.hpp"
#include "logging/LogManager.hpp"
#include "measurement/MeasurementModel.hpp"
#include "model/PppModel.hpp"
#include "products/ProductParser.hpp"
#include "products/SsrCorrectionStore.hpp"
#include "rinex/RinexParser.hpp"
#include "support/TestTempDir.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace GnssProcessor {
namespace {

constexpr double kDeg         = 0.017453292519943295;
constexpr double kPhaseSigma  = 0.005;   ///< One receiver's phase noise (m), as the rows state it.
constexpr double kCodeSigma   = 0.5;     ///< One receiver's code noise (m), as the rows state it.
constexpr double kPlantedZwd  = 0.040;   ///< The rover's zenith wet delay less the reference's (m).
constexpr double kRounding    = 1e-7;    ///< Four ranges of 22,000 km in double precision (m).

/// One satellite: elevation and azimuth at the start (deg), their rates (deg an hour) and the rover's SNR.
struct Sat {
    std::string id;
    double el, el_rate, az, az_rate, snr;
};

/// G07 has the highest SNR, so it is the pivot until it sets (10 deg after 1.67 h); G06 rises after 1.2 h.
const std::vector<Sat> kSky{
    { "G01", 78.0, -10.0, 10.0, 5.0, 46.0 },  { "G02", 52.0, 10.0, 95.0, 4.0, 45.0 },
    { "G03", 48.0, -10.0, 185.0, 6.0, 44.0 }, { "G04", 25.0, 10.0, 265.0, 5.0, 40.0 },
    { "G05", 18.0, 6.0, 330.0, 4.0, 38.0 },   { "G06", -2.0, 10.0, 140.0, 5.0, 37.0 },
    { "G07", 20.0, -6.0, 225.0, 5.0, 50.0 },  { "G08", 35.0, 6.0, 45.0, 5.0, 42.0 },
};

/// The phase offset of a satellite's band at one receiver (m); its double difference is the ambiguity.
double offset(const std::string& sat, const std::string& phase, bool rover) {
    const double k = std::stod(sat.substr(1));
    if (phase == "L1C") return rover ? 10.0 + 3.0 * k : 1.0 + 0.5 * k;
    return rover ? 7.0 + 5.0 * k : 2.0 + 0.25 * k;
}

/// The baseline's model stack over the synthetic world.
class DdWetDelayWorld : public ::testing::Test {
protected:
    LogManager log;
    GnssConfig config;
    SsrCorrectionStore store;   // empty, and isolated from the process-wide store
    std::unique_ptr<ProductParser>    products;
    std::unique_ptr<RinexParser>      rinex;
    std::unique_ptr<StateManager>     states;
    std::unique_ptr<PppModel>         ppp;
    std::unique_ptr<MeasurementModel> model;
    std::unique_ptr<KalmanFilter>     filter;
    const Eigen::Vector3d rover{ 6378137.0, 0.0, 0.0 };   ///< The planted position: x is up, y east, z north.
    double planted_zwd{ kPlantedZwd };

    void start(bool estimate = true, bool iono_free = false) {
        const auto path = gnss_test::tempDir() / "baseline.json";
        {
            std::ofstream out(path);
            out << R"({"processing": {"mode": "Baseline-Single", "active_systems": ["GPS"], "frequency_mode": "dual"},
                       "baseline_fixture": "Custom",
                       "baseline": {
                           "reference": {"name": "REF0", "fixed": true, "position_ecef": [6378137.0, 8000.0, 0.0]},
                           "rover": {"name": "ROV0"},
                           "code_only": false, "signal_aliasing": true, "enable_pivot_handover": true,
                           "use_iono_free": )" << (iono_free ? "true" : "false") << R"(,
                           "estimate_differential_tropo": )" << (estimate ? "true" : "false") << R"(,
                           "differential_tropo_init_std_m": 0.1,
                           "differential_tropo_process_noise_m_per_sqrt_s": 1e-4},
                       "estimation": {"ambiguity_resolution": {"mode": 0}},
                       "filter": {"initial_std": {"position": 1.0, "ambiguity": 100.0},
                                  "process_noise": {"position_q": 0.0, "ambiguity_q": 0.0}}})";
        }
        ASSERT_TRUE(config.loadFromJson(path, log));
        products = std::make_unique<ProductParser>(config, log);
        rinex    = std::make_unique<RinexParser>(config, log, *products);
        states   = std::make_unique<StateManager>(3, log, config);
        ppp      = std::make_unique<PppModel>(config, *products, log, *rinex);
        model    = std::make_unique<MeasurementModel>(*states, *ppp, config, log);
        model->setSsrStore(&store);
        filter   = std::make_unique<KalmanFilter>(*states, config, log, *ppp);
        place(Eigen::Vector3d::Zero());
    }

    /// The state's position is off the planted one by this (m).
    void place(const Eigen::Vector3d& off) {
        Eigen::VectorXd x = states->getStateVector();
        x.head<3>() = rover + off;
        states->setStateVector(x);
    }
    void set(Eigen::Index column, double value) {
        Eigen::VectorXd x = states->getStateVector();
        x(column) = value;
        states->setStateVector(x);
    }
    void setSigma(Eigen::Index column, double sigma) {
        Eigen::MatrixXd P = states->getCovariance();
        P.row(column).setZero();
        P.col(column).setZero();
        P(column, column) = sigma * sigma;
        states->setCovariance(P);
    }
    Eigen::Index zwdColumn() const { return static_cast<Eigen::Index>(states->getDifferentialTropoIndex()); }
    double zwd() const { return states->getStateVector()(zwdColumn()); }
    double zwdSigma() const { return std::sqrt(states->getCovariance()(zwdColumn(), zwdColumn())); }
    double positionError() const { return (states->getStateVector().head<3>() - rover).norm(); }

    /// The wet mapping of a satellite @p hours after the start.
    static double wetMapping(const std::string& sat, double hours) {
        const auto s = std::find_if(kSky.begin(), kSky.end(), [&](const Sat& c) { return c.id == sat; });
        return 1.0 / std::sin((s->el + s->el_rate * hours) * kDeg);
    }

    /// One receiver's observations above 10 deg.  The rover's are modelled at the state's position, without wet delay.
    std::vector<PppObservation> observe(bool at_rover, double hours) const {
        std::vector<PppObservation> out;
        const Eigen::Vector3d off = states->getStateVector().head<3>() - rover;
        for (const Sat& s : kSky) {
            const double el = (s.el + s.el_rate * hours) * kDeg, az = (s.az + s.az_rate * hours) * kDeg;
            if (el <= 10.0 * kDeg) continue;
            PppObservation o{};
            o.satellite = s.id;
            o.system    = System::GPS;
            o.time      = GnssTime{ 2418, 3600.0 + 3600.0 * hours };
            o.rx_pos_linearization = rover;
            o.los   = Eigen::Vector3d(std::sin(el), std::cos(el) * std::sin(az), std::cos(el) * std::cos(az));
            o.range = 2.2e7;
            o.sat_pos   = rover + o.range * o.los;
            o.elevation = el / kDeg;
            o.azimuth   = az / kDeg;
            o.mf_w = o.mf_d = 1.0 / std::sin(el);
            const double modelled = o.range - (at_rover ? o.los.dot(off) : 0.0);
            const double seen     = o.range + (at_rover ? o.mf_w * planted_zwd : 0.0);
            for (const std::string band : { "1C", "2W" }) {
                o.modeled["C" + band] = o.modeled["L" + band] = modelled;
                o.observed["C" + band]  = seen;
                o.observed["L" + band]  = seen + offset(s.id, "L" + band, at_rover);
                o.variances["C" + band] = kCodeSigma * kCodeSigma;
                o.variances["L" + band] = kPhaseSigma * kPhaseSigma;
            }
            if (at_rover) o.observed["S1C"] = s.snr;
            out.push_back(std::move(o));
        }
        return out;
    }
    EpochMeasurement build(double hours) {
        return model->computeMeasurementUpdate(observe(true, hours), observe(false, hours), states->getStateVector());
    }

    /// The largest phase innovation of a build (m).
    static double largestPhase(const EpochMeasurement& m) {
        double most = 0.0;
        for (Eigen::Index a = 0; a < m.innovations.size(); ++a)
            if (m.signal_types[static_cast<std::size_t>(a)][0] == 'L')
                most = std::max(most, std::abs(m.innovations(a)));
        return most;
    }
    static std::size_t phaseRows(const EpochMeasurement& m) {
        return static_cast<std::size_t>(std::count_if(m.signal_types.begin(), m.signal_types.end(),
                                                      [](const std::string& s) { return s[0] == 'L'; }));
    }
    /// A row's satellite and pivot.
    static std::pair<std::string, std::string> pairOf(const EpochMeasurement& m, Eigen::Index a) {
        const std::string& id = m.satellite_ids[static_cast<std::size_t>(a)];
        const auto dash = id.find('-');
        return { id.substr(0, dash), id.substr(dash + 1) };
    }
    /// The planted ambiguity of a satellite against a pivot (m).
    static double plantedAmbiguity(const std::string& sat, const std::string& pivot, const std::string& phase) {
        return (offset(sat, phase, true) - offset(sat, phase, false))
             - (offset(pivot, phase, true) - offset(pivot, phase, false));
    }
    /// Every ambiguity of the state at its planted value.
    void plantAmbiguities() {
        for (const auto& [key, column] : states->getAmbiguities()) {
            const auto parts = StateKeys::parseDdAmbiguityKey(key);
            ASSERT_TRUE(parts) << key;
            set(static_cast<Eigen::Index>(column), plantedAmbiguity(parts->sat_i, parts->pivot, parts->code));
        }
    }
};

// ---- One build ------------------------------------------------------------------------------------------------------

using DdWetDelayState = DdWetDelayWorld;

TEST_F(DdWetDelayState, AStateThatFitsTheObservationsLeavesNothingInThePhases) {
    start();
    build(0.0);
    plantAmbiguities();
    set(zwdColumn(), kPlantedZwd);
    const EpochMeasurement m = build(0.0);
    ASSERT_EQ(phaseRows(m), 12u);
    EXPECT_LT(largestPhase(m), kRounding);
}

TEST_F(DdWetDelayState, AWetDelayTheStateDoesNotHoldStandsInThePhasesWithTheirPartial) {
    start();
    build(0.0);
    plantAmbiguities();
    set(zwdColumn(), 0.010);
    const EpochMeasurement m = build(0.0);
    ASSERT_EQ(phaseRows(m), 12u);
    for (Eigen::Index a = 0; a < m.innovations.size(); ++a) {
        const auto [sat, pivot] = pairOf(m, a);
        const double partial = wetMapping(sat, 0.0) - wetMapping(pivot, 0.0);
        if (m.signal_types[static_cast<std::size_t>(a)][0] == 'L') {
            EXPECT_NEAR(m.H(a, zwdColumn()), partial, 1e-12) << sat;
            EXPECT_NEAR(m.innovations(a), partial * (kPlantedZwd - 0.010), kRounding) << sat;
        } else {
            // A code row carries no partial, and what it reads of the wet delay stays in it.
            EXPECT_EQ(m.H(a, zwdColumn()), 0.0) << sat;
            EXPECT_NEAR(m.innovations(a), partial * kPlantedZwd, kRounding) << sat;
        }
    }
}

TEST_F(DdWetDelayState, TheIonosphereFreeRowsTakeItOutToo) {
    start(true, true);
    build(0.0);
    set(zwdColumn(), 0.010);
    const EpochMeasurement before = build(0.0);
    set(zwdColumn(), 0.025);
    const EpochMeasurement after = build(0.0);
    ASSERT_EQ(phaseRows(after), 6u);
    ASSERT_EQ(before.satellite_ids, after.satellite_ids);
    for (Eigen::Index a = 0; a < after.innovations.size(); ++a)
        EXPECT_NEAR(after.innovations(a) - before.innovations(a), -0.015 * after.H(a, zwdColumn()), kRounding);
}

TEST_F(DdWetDelayState, ANewAmbiguityStartsWithoutTheWetDelayTheStateHolds) {
    start();
    set(zwdColumn(), kPlantedZwd);
    const EpochMeasurement m = build(0.0);   // every ambiguity is new
    ASSERT_EQ(phaseRows(m), 12u);
    EXPECT_LT(largestPhase(m), kRounding);
    for (const auto& [key, column] : states->getAmbiguities()) {
        const auto parts = StateKeys::parseDdAmbiguityKey(key);
        ASSERT_TRUE(parts) << key;
        EXPECT_NEAR(states->getStateVector()(static_cast<Eigen::Index>(column)), plantedAmbiguity(parts->sat_i, parts->pivot, parts->code), kRounding)
            << key;
    }
}

TEST_F(DdWetDelayState, AChangedPivotLeavesNothingInThePhasesEither) {
    start();
    set(zwdColumn(), kPlantedZwd);
    build(0.0);
    model->requestBaselinePivotRerank("GPS", { "G07" });
    const EpochMeasurement m = build(0.0);
    ASSERT_EQ(phaseRows(m), 12u);
    ASSERT_EQ(pairOf(m, 0).second, "G01");
    EXPECT_LT(largestPhase(m), kRounding);
}

TEST_F(DdWetDelayState, WithoutTheStateTheRowsAreAsTheyWere) {
    start(false);
    ASSERT_FALSE(states->hasDifferentialTropo());
    build(0.0);
    EXPECT_EQ(states->getStateSize(), 3u + 12u);
    const EpochMeasurement m = build(0.5);   // the ambiguities took the wet delay of the start
    for (Eigen::Index a = 0; a < m.innovations.size(); ++a) {
        if (m.signal_types[static_cast<std::size_t>(a)][0] != 'L') continue;
        const auto [sat, pivot] = pairOf(m, a);
        const double grown = (wetMapping(sat, 0.5) - wetMapping(pivot, 0.5))
                           - (wetMapping(sat, 0.0) - wetMapping(pivot, 0.0));
        EXPECT_NEAR(m.innovations(a), grown * kPlantedZwd, kRounding) << sat;
    }
}

// ---- The filter over the builds -------------------------------------------------------------------------------------

using DdWetDelayFilter = DdWetDelayWorld;

TEST_F(DdWetDelayFilter, WhatOneUpdateAddedTheNextDoesNotAddAgain) {
    start();
    build(0.0);
    plantAmbiguities();
    for (Eigen::Index c = 0; c < static_cast<Eigen::Index>(states->getStateSize()); ++c)
        if (c != zwdColumn()) setSigma(c, 1e-6);   // the wet delay is what the rows can still tell
    for (int i = 0; i < 50; ++i) {
        EpochMeasurement m = build(0.0);
        ASSERT_EQ(filter->update(m), KalmanFilter::UpdateResult::Applied) << i;
        ASSERT_NEAR(zwd(), kPlantedZwd, 1e-3) << "after update " << i + 1;
    }
    EXPECT_NEAR(zwd(), kPlantedZwd, 1e-4);
}

TEST_F(DdWetDelayFilter, TwoHoursOfAMovingSkyGiveThePlantedDelayAndPosition) {
    start();
    place({ 0.3, -0.2, 0.4 });
    double worst_zwd = 0.0, worst_position = 0.0;
    for (int i = 0; i <= 240; ++i) {
        const double hours = i / 120.0;
        if (i > 0) filter->predict(30.0);
        EpochMeasurement m = build(hours);
        ASSERT_EQ(filter->update(m), KalmanFilter::UpdateResult::Applied) << hours;
        if (hours < 1.0) continue;
        worst_zwd      = std::max(worst_zwd, std::abs(zwd() - kPlantedZwd));
        worst_position = std::max(worst_position, positionError());
    }
    EXPECT_LT(worst_zwd, 0.003);        // the second hour: the risen satellite and the changed pivot are in it
    EXPECT_LT(worst_position, 0.020);
    EXPECT_NEAR(zwd(), kPlantedZwd, 0.001);
    EXPECT_LT(positionError(), 0.003);
    EXPECT_LT(std::abs(zwd() - kPlantedZwd), 3.0 * zwdSigma());
}

} // namespace
} // namespace GnssProcessor
