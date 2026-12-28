/**
 * @file test_third_signal.cpp
 * @brief Three-signal satellites do no harm (card GL5U, U1): which signals are a third carrier
 *        (realtime/ThirdSignal.hpp); removing one band from a modelled observation keeps the
 *        primary pair and the slip detectors' raw carrier; a GPS L1/L2/L5 satellite pair splits
 *        into its primary L1/L2 pair and one extra under the primary-band table (the split
 *        third_signal_float applies), and is not usable without the table.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "filter/AmbiguityResolver.hpp"
#include "logging/LogManager.hpp"
#include "realtime/ThirdSignal.hpp"
#include "support/TestTempDir.hpp"

#include <spdlog/spdlog.h>

#include <exception>
#include <filesystem>
#include <fstream>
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

TEST(ThirdSignal, ErasingOnePhaseKeepsItsCodeAndTheRawCarrier) {
    PppObservation obs;
    for (const char* code : { "C5Q", "L5Q" }) {
        obs.observed[code] = 1.0; obs.modeled[code] = 1.0; obs.variances[code] = 1.0; obs.raw_observed[code] = 1.0;
    }
    EXPECT_TRUE(eraseObservable(obs, "L5Q"));
    EXPECT_EQ(obs.modeled.count("L5Q"), 0u);
    EXPECT_EQ(obs.modeled.count("C5Q"), 1u);
    EXPECT_EQ(obs.raw_observed.count("L5Q"), 1u);
    EXPECT_FALSE(eraseObservable(obs, "L5Q"));
}

TEST(ThirdSignal, OnlyAThirdCarrierBiasMarkedNotIntegerMakesASatelliteUnsettled) {
    std::vector<PppObservation> obs(3);
    const char* sats[3] = { "G08", "G01", "G05" };
    for (int k = 0; k < 3; ++k) {
        obs[k].satellite = sats[k];
        obs[k].system = System::GPS;
        for (const char* code : { "L1C", "L2W", "L5Q" }) obs[k].modeled[code] = 1.0;
    }
    // G08: L5Q not integer (unsettled); G01: L5Q integer; G05: no L5Q record; G01's L2W not integer is not a third signal.
    const auto flag = [](const std::string& sat, const std::string& code) -> std::optional<bool> {
        if (code == "L5Q" && sat == "G08") return false;
        if (code == "L5Q" && sat == "G01") return true;
        if (code == "L2W" && sat == "G01") return false;
        if (code == "L5Q") return std::nullopt;
        return true;
    };
    const auto out = unsettledThirdSignalSatellites(obs, kPrimary, flag);
    EXPECT_EQ(out, (std::set<std::string>{ "G08" }));
}

TEST(ThirdSignal, TheCarriersOfTheThirdSignalAreListedPerConstellation) {
    std::vector<PppObservation> obs(3);
    obs[0].satellite = "G08"; obs[0].system = System::GPS;
    obs[0].modeled["L1C"] = 1.0; obs[0].modeled["L2W"] = 1.0; obs[0].modeled["L5Q"] = 1.0;
    obs[1].satellite = "G13"; obs[1].system = System::GPS;   // a JAVAD receiver records no L5 on G13
    obs[1].modeled["L1C"] = 1.0; obs[1].modeled["L2W"] = 1.0;
    obs[2].satellite = "E11"; obs[2].system = System::Galileo;   // E5a is primary for Galileo
    obs[2].modeled["L1C"] = 1.0; obs[2].modeled["L5Q"] = 1.0;
    EXPECT_EQ(thirdSignalCarriers(obs, "GPS", kPrimary), (std::set<std::string>{ "G08" }));
    EXPECT_TRUE(thirdSignalCarriers(obs, "Galileo", kPrimary).empty());
}

TEST(ThirdSignal, AnUnsettledBiasOnAnyBandListsItsPhaseSignal) {
    std::vector<PppObservation> obs(2);
    obs[0].satellite = "G08"; obs[0].system = System::GPS;
    obs[1].satellite = "G01"; obs[1].system = System::GPS;
    for (auto& o : obs)
        for (const char* code : { "C1C", "L1C", "L2W", "L5Q" }) o.modeled[code] = 1.0;
    const auto flag = [](const std::string& sat, const std::string& code) -> std::optional<bool> {
        if (sat == "G08" && code == "L1C") return false;   // a primary band unsettled
        if (sat == "G01" && code == "L5Q") return false;   // the third band unsettled
        if (code == "C1C") return false;                    // a code signal is never listed
        return true;
    };
    EXPECT_EQ(unsettledPhaseSignals(obs, flag), (std::set<std::string>{ "G08|L1C", "G01|L5Q" }));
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

TEST(ThirdSignal, ScalingStatesOnlyTheThirdPhaseLessAccurate) {
    std::vector<PppObservation> obs(2);
    obs[0].satellite = "G08"; obs[0].system = System::GPS;
    obs[1].satellite = "E11"; obs[1].system = System::Galileo;
    for (const char* code : { "C1C", "L1C", "C2W", "L2W", "C5Q", "L5Q", "L1C_L2W" }) {
        obs[0].variances[code] = 4e-6;
        obs[0].zenith_variances[code] = 4e-6;
    }
    for (const char* code : { "L1C", "L5Q", "L7Q" }) obs[1].variances[code] = 4e-6;
    EXPECT_EQ(scaleThirdSignalPhases(obs, kPrimary, 3.0), 2);
    EXPECT_DOUBLE_EQ(obs[0].variances.at("L5Q"), 36e-6);
    EXPECT_DOUBLE_EQ(obs[1].variances.at("L7Q"), 36e-6);   // E5b is Galileo's third band, E5a is not
    for (const char* code : { "C1C", "L1C", "C2W", "L2W", "C5Q", "L1C_L2W" }) EXPECT_EQ(obs[0].variances.at(code), 4e-6) << code;
    for (const char* code : { "L1C", "L5Q" }) EXPECT_EQ(obs[1].variances.at(code), 4e-6) << code;
    EXPECT_EQ(obs[0].zenith_variances.at("L5Q"), 4e-6);
    std::vector<PppObservation> bds(1);
    bds[0].satellite = "C21"; bds[0].system = System::BeiDou;
    bds[0].variances["L5P"] = 4e-6;
    EXPECT_EQ(scaleThirdSignalPhases(bds, kPrimary, 3.0), 0);   // no primary bands named: nothing is third
    // The resolver's default bands name B1I and B3I: B1C, B2a and B2b are third there.
    const std::map<std::string, std::string> defaults = GnssConfig().getArPrimaryBands();
    for (const char* code : { "L2I", "L6I", "L1P", "L7D" }) bds[0].variances[code] = 4e-6;
    EXPECT_EQ(scaleThirdSignalPhases(bds, defaults, 3.0), 3);
    for (const char* code : { "L5P", "L1P", "L7D" }) EXPECT_DOUBLE_EQ(bds[0].variances.at(code), 36e-6) << code;
    for (const char* code : { "L2I", "L6I" }) EXPECT_EQ(bds[0].variances.at(code), 4e-6) << code;
}

TEST(ThirdSignal, TheFactorParsesReachesTheUserAndIsRefusedUnderOne) {
    const auto load = [](const std::string& tag, const std::string& noise, GnssConfig& cfg) {
        const std::filesystem::path dir = gnss_test::tempDir() / ("third_signal_factor_" + tag);
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
        std::filesystem::create_directories(dir, ec);
        const std::filesystem::path path = dir / "config.json";
        {
            std::ofstream f(path);
            f << R"({ "processing": { "mode": "ppp-rtk-network", "active_systems": ["GPS"], "signal_priorities": { "GPS": "WC" } },
                      "filter": { "measurement_noise": { )"
              << noise
              << R"( } },
                      "network": { "clock_datum_station": "AAAA", "stations": [
                        { "name": "AAAA", "position_ecef": [ -2493304.99, -4655214.79, 3565497.67 ] },
                        { "name": "BBBB", "position_ecef": [ -2281621.75, -1453585.08, 5756964.89 ] } ] } })";
        }
        spdlog::drop("gnss_processor");
        spdlog::drop("gnss_config");
        LogManager log;
        log.initialize(dir, LogLevel::Info);
        bool ok = false;
        try {
            ok = cfg.loadFromJson(path, log);
        } catch (const std::exception&) {
            ok = false;
        }
        spdlog::drop("gnss_processor");
        spdlog::drop("gnss_config");
        return ok;
    };
    GnssConfig absent, three;
    ASSERT_TRUE(load("absent", "\"phase_std_m\": 0.002", absent));
    EXPECT_EQ(absent.getThirdSignalPhaseSigmaScale(), 1.0);
    ASSERT_TRUE(load("three", "\"third_signal_phase_sigma_scale\": 3", three));
    EXPECT_EQ(three.getThirdSignalPhaseSigmaScale(), 3.0);
    EXPECT_EQ(three.deriveClosedLoopConsumerConfig().getThirdSignalPhaseSigmaScale(), 3.0);   // the built-in user reads it
    for (const char* value : { "0.99", "0", "-3" }) {
        GnssConfig cfg;
        EXPECT_FALSE(load("under_one", std::string("\"third_signal_phase_sigma_scale\": ") + value, cfg)) << value;
    }
}
