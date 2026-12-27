/**
 * @file test_network_gf_jump_satellite_step.cpp
 * @brief The jump test's ionosphere-free reading is the link's own step (`satelliteStepLinkOwn`, `networkSlipIfTdDriver`
 *        with `if_td_sample` and `jump_steps`).
 *
 * The between-epoch ionosphere-free double difference of a link holds more than its own step: a step of the satellite's
 * clock, at every station; a step of the reference satellite's clock, on every other satellite of a station that has it
 * as reference; and a slip of the station's reference, on all the station's other satellites.  The geometry-free phase
 * and the wide lane see the first two not at all.  Until 2026-12-22 the jump test's joint and hybrid forms read the
 * double difference as it stood, and had no such reading of a reference satellite.
 *
 * Seven stations with real deferred IF-TD detectors, six of them with G01 as reference and the last with G03.  Each case
 * runs with a reference gate that takes a common step out of the chain before the pool sees it, and with one that never
 * fires; the chains it moved are counted:
 *   - a step of 0.5 m of a satellite's clock is in no reading at any station, whether the satellite is the reference of
 *     one station or of six; with nothing taken out the readings are the step, and the hybrid form calls them slips;
 *   - a slip of one link keeps its whole size, alone and at the epoch of a clock step;
 *   - a slip of a station's reference satellite is the reference's alone;
 *   - the same at a station with four and with five satellites, and at a station's second epoch (its first has no
 *     reading);
 *   - a satellite seen at four stations keeps the step of its clock, which is not read there;
 *   - with two other satellites at the station the value stands without its middle, and the reference has none.
 */

#include <gtest/gtest.h>

#include "common/Constants.hpp"
#include "common/PppObservation.hpp"
#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "network/diag/RunTraces.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/slip/GfArcJump.hpp"
#include "network/slip/RawObservables.hpp"
#include "network/slip/SatelliteStep.hpp"
#include "network/slip/SlipQc.hpp"
#include "network/state/StationParams.hpp"
#include "rinex/MultiRinexSync.hpp"
#include "slip/IfPhaseSlipDetector.hpp"

#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include <Eigen/Dense>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "../support/TestTempDir.hpp"

using namespace GnssProcessor;

namespace {

namespace fs = std::filesystem;

constexpr int  kStations = 7;
constexpr int  kLast     = kStations - 1;   ///< The station whose reference is G03.
constexpr char kPair[]   = "L1C_L2W";
constexpr double kWobbleM[8] = {0.0004, -0.0003, 0.0002, 0.0005, -0.0006, 0.0001, -0.0002, 0.0003};

/// The change of one station's or of every station's observations: satellite, band, metres.
using Offsets = std::map<std::pair<std::string, std::string>, double>;

/// The satellite's clock moved by @p m metres: the same on both bands.
Offsets clockStep(const std::string& sat, double m) { return {{{sat, "L1C"}, m}, {{sat, "L2W"}, m}}; }

/// A slip of @p cycles on L1 alone, and its size in the ionosphere-free phase.
Offsets slipOnL1(const std::string& sat, int cycles) { return {{{sat, "L1C"}, cycles * Constants::GPS_L1_WAVELENGTH}}; }
double  slipOnL1IonosphereFree(int cycles) {
    for (const auto& r : gfSlipSteps(Constants::GPS_L1_FREQ, Constants::GPS_L2_FREQ).rows)
        if (r[3] == cycles && r[4] == 0) return r[2];
    return std::numeric_limits<double>::quiet_NaN();
}

struct Network {
    LogManager                 log_manager;
    GnssConfig                 config;
    std::vector<NetStation>    stations;
    std::vector<bool>          present = std::vector<bool>(kStations, true);
    std::set<std::pair<int, std::string>> carry_slipped_ambs;
    FlagRate                   fr;
    SyncedEpoch                se;
    NetworkRunTraces           traces{gnss_test::tempDir() / "gnss_gf_jump_satellite_step_unused"};
    std::shared_ptr<spdlog::logger> log{std::make_shared<spdlog::logger>(
        "test_gf_jump_satellite_step", std::make_shared<spdlog::sinks::null_sink_mt>())};
    std::map<std::tuple<int, std::string, std::string>, std::pair<double, double>> read;
    int                        g06_stations;   ///< How many stations see G06.
    int                        local_station{0};   ///< The station @c local reaches.
    std::size_t                satellites{6};      ///< How many satellites that station sees, the highest first.
    std::size_t                starts{1};          ///< Its first epoch.
    std::size_t                k{0};
    std::size_t                chains_moved{0};    ///< The chains the reference gate moved at the last epoch.

    explicit Network(bool reference_gate, int g06_stations_ = kStations) : g06_stations(g06_stations_) {
        const fs::path p = gnss_test::tempDir() / "gf_jump_satellite_step_cfg.json";
        std::ofstream(p) << R"({"processing": {"mode": "ppp-rtk-network", "active_systems": ["GPS"],
            "signal_priorities": {"GPS": "WC"}}, "network": {"clock_datum_station": "AAAA",
            "cycle_slip": {"if_phase_td": true},
            "stations": [{"name": "AAAA", "position_ecef": [-2493304.99, -4655214.79, 3565497.67]},
                         {"name": "BBBB", "position_ecef": [-2281621.75, -1453585.08, 5756964.89]}]}})";
        IfPhaseSlipDetector::RefGateParams gate;
        if (!reference_gate) gate.floor_frac = 1.0e9;   // no step is ever a candidate
        EXPECT_TRUE(config.loadFromJson(p, log_manager));
        std::error_code ec;
        fs::remove(p, ec);
        for (int i = 0; i < kStations; ++i) {
            stations.emplace_back();
            stations.back().name    = "STA" + std::to_string(i);
            stations.back().params  = startStationParams(config, Eigen::Vector3d::Zero());
            stations.back().if_slip = std::make_unique<IfPhaseSlipDetector>(config, log_manager);
            stations.back().if_slip->setDeferFlagging(true);
            stations.back().if_slip->setRefGate(gate);
        }
        se.time = GnssTime{2313, 261000.0};
    }

    std::vector<PppObservation> observe(int i, const Offsets& common, const Offsets& local) const {
        const std::vector<std::pair<std::string, double>> sats = {
            {"G01", i == kLast ? 50.0 : 80.0}, {"G02", 70.0}, {"G03", i == kLast ? 85.0 : 40.0},
            {"G04", 35.0}, {"G05", 30.0}, {"G06", 25.0}};
        std::vector<PppObservation> out;
        for (std::size_t s = 0; s < (i == local_station ? satellites : sats.size()); ++s) {
            const std::string& sat = sats[s].first;
            if (sat == "G06" && i >= g06_stations) continue;
            PppObservation obs{};
            obs.satellite            = sat;
            obs.system               = System::GPS;
            obs.time                 = se.time;
            obs.elevation            = sats[s].second;
            obs.azimuth              = 0.0;
            obs.los                  = Eigen::Vector3d(0.0, 0.0, 1.0);
            obs.sat_pos              = Eigen::Vector3d::Zero();
            obs.rx_pos_linearization = Eigen::Vector3d::Zero();
            const double v = 0.05 * static_cast<double>(s) + kWobbleM[(k * 3u + s + static_cast<std::size_t>(i) * 5u) % 8u];
            for (const std::string sig : {"L1C", "L2W"}) {
                const auto c = common.find({sat, sig}), l = local.find({sat, sig});
                obs.modeled[sig]  = 0.0;
                obs.observed[sig] = v + (c != common.end() ? c->second : 0.0) + (l != local.end() ? l->second : 0.0);
            }
            out.push_back(std::move(obs));
        }
        return out;
    }

    /// One epoch; @p common reaches every station, @p local one of them.  @p steps_out: the satellites' own steps
    /// are read and taken out, as the run does while the jump test's joint or hybrid form is armed.
    void epoch(bool steps_out, const Offsets& common = {}, const Offsets& local = {}) {
        se.time.tow += 30.0;
        ++k;
        PassABuffers pa(stations.size());
        for (int i = 0; i < kStations; ++i) {
            const auto u = static_cast<std::size_t>(i);
            present[u]   = i != local_station || k >= starts;
            if (present[u])
                pa.sta_if_resets[u] = stations[u].if_slip->detect(observe(i, common, i == local_station ? local : Offsets{}));
        }
        chains_moved = 0;
        for (const NetStation& st : stations) chains_moved += st.if_slip->getLastRefRebased().size();
        const SatelliteStepEpoch steps = satelliteStepEpoch(stations, present, /*i_lo=*/0, kStations, /*all_pairs=*/false);
        read.clear();
        networkSlipIfTdDriver(pa, config, stations, present, /*i_lo=*/0, kStations, /*carry_invariant=*/false,
                              /*carry_warm=*/false, carry_slipped_ambs, /*trace_flag_rates=*/false, fr, se, traces, log,
                              /*refsat_mark_sats=*/nullptr, /*relevel=*/nullptr, /*bridge_arcs=*/nullptr,
                              /*bridge_cnt=*/nullptr, /*relevel_pend=*/nullptr, /*raw_epoch=*/nullptr,
                              /*raw_hist=*/nullptr, /*oracle=*/nullptr, /*common_band=*/nullptr, /*pair_tally=*/nullptr,
                              /*sat_clock=*/nullptr, /*sat_centre=*/nullptr, /*if_td_ratio=*/nullptr, &read,
                              /*station_moves=*/nullptr, steps_out ? &steps : nullptr);
    }
    double at(int i, const std::string& sat) const {
        const auto it = read.find({i, sat, kPair});
        return it == read.end() ? std::numeric_limits<double>::quiet_NaN() : it->second.first;
    }
};

/// Would the hybrid form call a slip on a quiet link whose ionosphere-free reading is @p y_if?
bool calledASlip(double y_if) {
    const double y[3] = {0.0, 0.0, y_if}, s[3] = {0.010, 0.15, 0.006}, nu[3] = {4.0, 4.0, 4.0};
    double T = 0.0;
    const double p = gfArcJumpHybridPValue(gfSlipSteps(Constants::GPS_L1_FREQ, Constants::GPS_L2_FREQ), y, s, nu, &T);
    return p < kGfArcJumpHybridAlpha && T > 0.0;
}

}  // namespace

TEST(GfJumpSatelliteStep, AStepOfASatellitesClockIsInNoReading) {
    // G03 is the reference of one station, G01 of six.
    for (const std::string stepped : {"G03", "G01"})
        for (const bool gate : {false, true}) {
            Network net(gate);
            net.epoch(true);
            net.epoch(true);
            net.epoch(true, clockStep(stepped, 0.50));
            EXPECT_EQ(net.chains_moved, !gate ? 0u : stepped == "G01" ? 6u : 1u) << stepped;
            for (int i = 0; i < kStations; ++i)
                for (const std::string sat : {"G01", "G02", "G03", "G04", "G05", "G06"}) {
                    EXPECT_NEAR(net.at(i, sat), 0.0, 0.01)
                        << stepped << " stepped, gate " << gate << ", station " << i << ", " << sat;
                    EXPECT_FALSE(calledASlip(net.at(i, sat)));
                }
        }
}

TEST(GfJumpSatelliteStep, WithTheStepsLeftInTheReadingsAreTheStep) {
    Network net(/*reference_gate=*/false);
    net.epoch(false);
    net.epoch(false);
    net.epoch(false, clockStep("G03", 0.50));
    for (int i = 0; i < kLast; ++i) {
        EXPECT_NEAR(net.at(i, "G03"), 0.50, 0.01) << i;
        EXPECT_TRUE(calledASlip(net.at(i, "G03")));
        EXPECT_NEAR(net.at(i, "G04"), 0.0, 0.01) << i;
    }
    // The station whose reference stepped reads the step, reversed, on all its other satellites.
    for (const std::string sat : {"G01", "G02", "G04", "G05", "G06"}) {
        EXPECT_NEAR(net.at(kLast, sat), -0.50, 0.01) << sat;
        EXPECT_TRUE(calledASlip(net.at(kLast, sat)));
    }
}

TEST(GfJumpSatelliteStep, ASlipOfOneLinkKeepsItsSizeAndIsNoOthers) {
    const double slip = slipOnL1IonosphereFree(1);
    ASSERT_GT(std::abs(slip), 0.4);
    // G03 is an ordinary satellite of the first station, G01 its reference.
    for (const std::string slipped : {"G03", "G01"})
        for (const bool gate : {false, true})
            for (const double step_m : {0.0, 0.50}) {
                Network net(gate);
                net.epoch(true);
                net.epoch(true);
                net.epoch(true, clockStep("G04", step_m), slipOnL1(slipped, 1));
                EXPECT_EQ(net.chains_moved, gate && slipped == "G01" ? 1u : 0u);
                for (int i = 0; i < kStations; ++i)
                    for (const std::string sat : {"G01", "G02", "G03", "G04", "G05", "G06"}) {
                        const bool it = i == 0 && sat == slipped;
                        EXPECT_NEAR(net.at(i, sat), it ? slip : 0.0, 0.01)
                            << slipped << " slipped, gate " << gate << ", clock step " << step_m << ", station " << i << ", " << sat;
                        EXPECT_EQ(calledASlip(net.at(i, sat)), it);
                    }
            }
}

TEST(GfJumpSatelliteStep, AStationWithFourOrFiveSatellitesReadsTheSame) {
    const double slip = slipOnL1IonosphereFree(1);
    for (const std::size_t satellites : {4u, 5u})
        for (const bool gate : {false, true})
            for (const std::string slipped : {"none", "G03", "G01"}) {
                Network net(gate);
                net.satellites = satellites;
                net.epoch(true);
                net.epoch(true);
                net.epoch(true, clockStep("G02", 0.50), slipOnL1(slipped, 1));
                // With so few satellites the gate also fires on a slip of G03 beside the step of G02, wrongly.
                EXPECT_EQ(net.chains_moved, gate && slipped != "none" ? 1u : 0u);
                for (std::size_t s = 1; s <= satellites; ++s) {
                    const std::string sat = "G0" + std::to_string(s);
                    EXPECT_NEAR(net.at(0, sat), sat == slipped ? slip : 0.0, 0.01)
                        << satellites << " satellites, gate " << gate << ", " << slipped << " slipped: " << sat;
                }
            }
}

TEST(GfJumpSatelliteStep, AStationsFirstEpochHasNoReadingAndItsSecondHas) {
    const double slip = slipOnL1IonosphereFree(1);
    for (const std::string slipped : {"G03", "G01"}) {
        Network net(/*reference_gate=*/true);
        net.local_station = 2;
        net.starts        = 3;
        net.epoch(true);
        net.epoch(true);
        EXPECT_TRUE(std::isnan(net.at(2, "G03")));
        net.epoch(true);
        for (const std::string sat : {"G01", "G02", "G03"}) EXPECT_TRUE(std::isnan(net.at(2, sat))) << sat;
        EXPECT_NEAR(net.at(0, "G03"), 0.0, 0.01) << "the other stations read on";
        net.epoch(true, clockStep("G04", 0.50), slipOnL1(slipped, 1));
        for (const std::string sat : {"G01", "G02", "G03", "G04", "G05", "G06"})
            EXPECT_NEAR(net.at(2, sat), sat == slipped ? slip : 0.0, 0.01) << slipped << " slipped: " << sat;
    }
}

TEST(GfJumpSatelliteStep, ASatelliteSeenAtFourStationsKeepsTheStepOfItsClock) {
    Network net(/*reference_gate=*/false, /*g06_stations_=*/4);
    ASSERT_LT(net.g06_stations, kSatelliteStepMinStations);
    net.epoch(true);
    net.epoch(true);
    net.epoch(true, clockStep("G06", 0.50));
    for (int i = 0; i < 4; ++i) EXPECT_NEAR(net.at(i, "G06"), 0.50, 0.01) << i;
    EXPECT_NEAR(net.at(0, "G02"), 0.0, 0.01);
}

TEST(GfJumpSatelliteStep, WithTwoOthersTheValueStandsAndTheReferenceHasNone) {
    // Six stations with four satellites, the last with a reference and two others: too few for its middle.
    std::vector<IfTdCentreSample> pool;
    for (int i = 0; i < 6; ++i)
        for (const std::string sat : {"G01", "G02", "G03", "G04"}) pool.push_back({i, sat, 0.0, sat == "G01"});
    pool.push_back({6, "G01", 0.0, true});
    pool.push_back({6, "G02", 0.30, false});
    pool.push_back({6, "G03", 0.0, false});
    const std::vector<double> own = satelliteStepLinkOwn(satelliteStepFit(pool, {}), pool);
    ASSERT_EQ(own.size(), pool.size());
    EXPECT_NEAR(own[0], 0.0, 1e-12) << "a reference among three others";
    EXPECT_TRUE(std::isnan(own[pool.size() - 3]));
    EXPECT_NEAR(own[pool.size() - 2], 0.30, 1e-12);
    EXPECT_NEAR(own[pool.size() - 1], 0.0, 1e-12);
}
