/**
 * @file test_network_inject_station_faults.cpp
 * @brief The injector's whole-station shapes: a code step at every satellite (or one
 *        constellation's) on every code signal or one, held to the run end, and the noise kind.
 *
 * A whole station turns bad in ways one line of sight does not.  A receiver code bias step on
 * one signal moves that code at every satellite; a clock step the receiver applies to its code
 * alone moves every code and no phase; a receiver noisier than its weights adds noise to every
 * observable.  The first two are @c code_step with @c sat "all" (or a constellation's letter), an
 * optional code @c signal and @c duration_s 0; the third is the @c noise kind.
 *
 * What is pinned here: the loader's scope, signal, sigma and duration rules for both kinds;
 * which observables each moves and which it leaves; the hold to the run end, with no closing
 * edge; the closing edge of a positive duration; and the noise draw's determinism,
 * independence and scale.  The epoch-level tests drive @c networkInjectEpoch on a hand-built
 * @c SyncedEpoch, so they need no fixture and no solve.
 */
#include <gtest/gtest.h>

#include "network/state/RunContext.hpp"
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "network/carry/Inject.hpp"
#include "logging/LogManager.hpp"
#include "network/diag/RunTraces.hpp"
#include "rinex/MultiRinexSync.hpp"

#include <nlohmann/json.hpp>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include "../support/TestTempDir.hpp"   // per-process, per-test scratch directory

using namespace GnssProcessor;

namespace {

    namespace fs = std::filesystem;

    /// Minimum loadable network config with @p inject spliced into the network section.
    std::string networkConfig(const nlohmann::json& inject) {
        const std::string block =
                inject.is_null() ? std::string() : "    \"inject\": " + inject.dump() + ",\n";
        return std::string(
            "{\n"
            "  \"processing\": {\n"
            "    \"mode\": \"ppp-rtk-network\",\n"
            "    \"active_systems\": [ \"GPS\" ],\n"
            "    \"signal_priorities\": { \"GPS\": \"WC\" }\n"
            "  },\n"
            "  \"network\": {\n"
            "    \"clock_datum_station\": \"STA1\",\n"
            "    \"trace_events\": true,\n")
            + block +
            "    \"stations\": [\n"
            "      { \"name\": \"STA1\", \"position_ecef\": [ -2493304.99, -4655214.79, 3565497.67 ] },\n"
            "      { \"name\": \"STA2\", \"position_ecef\": [ -2281621.75, -1453585.08, 5756964.89 ] }\n"
            "    ]\n"
            "  }\n"
            "}\n";
    }

    bool loadWith(const nlohmann::json& inject, GnssConfig& cfg, LogManager& log,
                  const std::string& tag) {
        const fs::path p = gnss_test::tempDir() / ("netinj_sf_cfg_" + tag + ".json");
        {
            std::ofstream f(p);
            f << networkConfig(inject);
        }
        const bool ok = cfg.loadFromJson(p, log);
        std::error_code ec;
        fs::remove(p, ec);
        return ok;
    }

    nlohmann::json schedule(const nlohmann::json& event) {
        return {{"events", nlohmann::json::array({event})}};
    }

    /// A GPS record with two codes, two phases and a Doppler.
    RinexObservation gps(const std::string& sat, double base) {
        RinexObservation o;
        o.satellite = sat;
        o.system = System::GPS;
        o.measurements["C1C"] = 2.0e7 + base;
        o.measurements["C2W"] = 2.0e7 + base + 1.0;
        o.measurements["L1C"] = 1.0e8 + base;
        o.measurements["L2W"] = 0.8e8 + base;
        o.measurements["D1C"] = -1000.0;
        return o;
    }

    /// A Galileo record with the E1 and E5a codes and phases.
    RinexObservation galileo(const std::string& sat, double base) {
        RinexObservation o;
        o.satellite = sat;
        o.system = System::Galileo;
        o.measurements["C1C"] = 2.3e7 + base;
        o.measurements["C5Q"] = 2.3e7 + base + 2.0;
        o.measurements["L1C"] = 1.2e8 + base;
        o.measurements["L5Q"] = 0.9e8 + base;
        return o;
    }

    SyncedEpoch epochAt(double tow) {
        SyncedEpoch se;
        se.time.week = 2444;
        se.time.tow = tow;
        se.by_station["STA1"] = { gps("G05", 0.0), gps("G07", 10.0), galileo("E11", 20.0) };
        se.by_station["STA2"] = { gps("G05", 0.0) };
        return se;
    }

    /// The value of one observable at a station and satellite, read off an epoch.
    double at(const SyncedEpoch& se, const std::string& sta, const std::string& sat,
              const std::string& code) {
        for (const RinexObservation& o : se.by_station.at(sta))
            if (o.satellite == sat) return o.measurements.at(code);
        ADD_FAILURE() << sta << " has no " << sat;
        return std::nan("");
    }

    /// Config, context and a traces bundle with no open streams (emitEvent writes nothing).
    struct Harness {
        LogManager lm;
        GnssConfig cfg;
        std::unique_ptr<NetworkRunContext> ctx;
        std::unique_ptr<NetworkRunTraces> traces;
        std::shared_ptr<spdlog::logger> log;

        Harness(const nlohmann::json& inject, const std::string& tag) {
            EXPECT_TRUE(loadWith(inject, cfg, lm, tag));
            ctx = std::make_unique<NetworkRunContext>(cfg, cfg.getNetworkConfig());
            traces = std::make_unique<NetworkRunTraces>(gnss_test::tempDir());
            log = lm.getLogger("main_log");
            networkInjectArm(*ctx, cfg, lm, log);
        }
        /// One epoch through the injector; the result is copied out of the scratch.
        SyncedEpoch step(double tow) {
            SyncedEpoch se = epochAt(tow), scratch;
            return networkInjectEpoch(*ctx, log, *traces, se, scratch);
        }
    };

    nlohmann::json codeStep(const std::string& sat, const std::string& signal, double step_m,
                            double duration_s) {
        nlohmann::json e = {{"kind", "code_step"}, {"tow", 1000.0}, {"station", "STA1"},
                            {"sat", sat}, {"step_m", step_m}, {"duration_s", duration_s}};
        if (!signal.empty()) e["signal"] = signal;
        return e;
    }

    nlohmann::json noise(double code_sigma_m, double phase_sigma_m, double duration_s,
                         const std::string& signal = "") {
        nlohmann::json e = {{"kind", "noise"}, {"tow", 1000.0}, {"station", "STA1"},
                            {"code_sigma_m", code_sigma_m}, {"phase_sigma_m", phase_sigma_m},
                            {"duration_s", duration_s}};
        if (!signal.empty()) e["signal"] = signal;
        return e;
    }

} // namespace

// ---------------------------------------------------------------- the loader
TEST(NetworkInjectStationFaultsConfig, ACodeStepTakesEverySatelliteOneConstellationOneCodeAndTheRunEnd) {
    LogManager lm;
    GnssConfig cfg;
    const nlohmann::json ij = {{"events", nlohmann::json::array({
        codeStep("all", "C1C", 0.5, 0.0),
        codeStep("G", "", 299792.458, 0.0),
        codeStep("G05", "", 20.0, 600.0)})}};
    ASSERT_TRUE(loadWith(ij, cfg, lm, "cfg_cs"));
    const auto& ev = cfg.getNetworkConfig().inject.events;
    ASSERT_EQ(ev.size(), 3u);
    EXPECT_EQ(ev[0].sat, "all");
    EXPECT_EQ(ev[0].signal, "C1C");
    EXPECT_DOUBLE_EQ(ev[0].duration_s, 0.0);
    EXPECT_EQ(ev[1].sat, "G");
    EXPECT_TRUE(ev[1].signal.empty());
    EXPECT_DOUBLE_EQ(ev[1].step_m, 299792.458);
    EXPECT_EQ(ev[2].sat, "G05");                  // the line-of-sight form is unchanged
    EXPECT_DOUBLE_EQ(ev[2].duration_s, 600.0);
}

TEST(NetworkInjectStationFaultsConfig, ANoiseEventParsesAndDefaultsToEverySatellite) {
    LogManager lm;
    GnssConfig cfg;
    ASSERT_TRUE(loadWith(schedule(noise(2.985, 0.004975, 0.0)), cfg, lm, "cfg_noise"));
    const auto& ev = cfg.getNetworkConfig().inject.events;
    ASSERT_EQ(ev.size(), 1u);
    EXPECT_EQ(ev[0].kind, "noise");
    EXPECT_EQ(ev[0].station, "STA1");
    EXPECT_EQ(ev[0].sat, "all");                  // an empty scope is every satellite
    EXPECT_DOUBLE_EQ(ev[0].code_sigma_m, 2.985);
    EXPECT_DOUBLE_EQ(ev[0].phase_sigma_m, 0.004975);
    EXPECT_DOUBLE_EQ(ev[0].duration_s, 0.0);
    EXPECT_TRUE(cfg.getNetworkConfig().inject.enable);
}

/// A malformed event fails the load rather than arming another event than the one written.
class NetworkInjectStationFaultsRejects : public ::testing::TestWithParam<nlohmann::json> {};

TEST_P(NetworkInjectStationFaultsRejects, MalformedEventFailsTheLoad) {
    LogManager lm;
    GnssConfig cfg;
    EXPECT_FALSE(loadWith(schedule(GetParam()), cfg, lm, "rej"));
}

INSTANTIATE_TEST_SUITE_P(
    Malformed, NetworkInjectStationFaultsRejects,
    ::testing::Values(
        // code_step on a PHASE signal: the kind moves code only
        codeStep("all", "L1C", 0.5, 0.0),
        // code_step on a Doppler
        codeStep("all", "D1C", 0.5, 0.0),
        // code_step on a letter that is no constellation
        codeStep("X", "", 0.5, 0.0),
        // code_step with no satellite scope at all
        codeStep("", "", 0.5, 0.0),
        // code_step with a negative duration
        codeStep("all", "", 0.5, -30.0),
        // code_step with a zero step
        codeStep("all", "C1C", 0.0, 0.0),
        // noise with no station
        nlohmann::json{{"kind", "noise"}, {"tow", 1000.0}, {"code_sigma_m", 1.0}},
        // noise with both sigmas zero (an event that moves nothing is a typo)
        noise(0.0, 0.0, 0.0),
        // noise with a negative sigma
        noise(-1.0, 0.005, 0.0),
        // noise on a phase signal with the phase sigma zero
        noise(3.0, 0.0, 0.0, "L1C"),
        // noise on a code signal with the code sigma zero
        noise(0.0, 0.005, 0.0, "C1C"),
        // noise on a Doppler
        noise(3.0, 0.005, 0.0, "D1C"),
        // noise with a negative duration
        noise(3.0, 0.005, -60.0)));

// ---------------------------------------------------------------- the code step at a station
TEST(NetworkInjectStationFaults, ACodeStepOnOneSignalMovesThatCodeAtEverySatelliteOfOneStation) {
    Harness h{schedule(codeStep("all", "C1C", 0.5, 0.0)), "cs_one"};
    const SyncedEpoch out = h.step(1000.0);
    // C1C moves at every satellite of STA1, both constellations.
    EXPECT_DOUBLE_EQ(at(out, "STA1", "G05", "C1C"), 2.0e7 + 0.5);
    EXPECT_DOUBLE_EQ(at(out, "STA1", "G07", "C1C"), 2.0e7 + 10.0 + 0.5);
    EXPECT_DOUBLE_EQ(at(out, "STA1", "E11", "C1C"), 2.3e7 + 20.0 + 0.5);
    // The other codes, the phase and the Doppler stay.
    EXPECT_DOUBLE_EQ(at(out, "STA1", "G05", "C2W"), 2.0e7 + 1.0);
    EXPECT_DOUBLE_EQ(at(out, "STA1", "E11", "C5Q"), 2.3e7 + 22.0);
    EXPECT_DOUBLE_EQ(at(out, "STA1", "G05", "L1C"), 1.0e8);
    EXPECT_DOUBLE_EQ(at(out, "STA1", "E11", "L1C"), 1.2e8 + 20.0);
    EXPECT_DOUBLE_EQ(at(out, "STA1", "G07", "D1C"), -1000.0);
    // Another station is untouched.
    EXPECT_DOUBLE_EQ(at(out, "STA2", "G05", "C1C"), 2.0e7);
    EXPECT_EQ(h.ctx->inject.fired_by_kind["code_step"], 1);
}

TEST(NetworkInjectStationFaults, ACodeStepOnOneConstellationLeavesTheOther) {
    Harness h{schedule(codeStep("G", "", 2.0, 0.0)), "cs_sys"};
    const SyncedEpoch out = h.step(1000.0);
    for (const char* sat : { "G05", "G07" }) {
        const double base = std::string(sat) == "G05" ? 0.0 : 10.0;
        EXPECT_DOUBLE_EQ(at(out, "STA1", sat, "C1C"), 2.0e7 + base + 2.0) << sat;
        EXPECT_DOUBLE_EQ(at(out, "STA1", sat, "C2W"), 2.0e7 + base + 1.0 + 2.0) << sat;
        EXPECT_DOUBLE_EQ(at(out, "STA1", sat, "L2W"), 0.8e8 + base) << sat;
    }
    EXPECT_DOUBLE_EQ(at(out, "STA1", "E11", "C1C"), 2.3e7 + 20.0);
    EXPECT_DOUBLE_EQ(at(out, "STA1", "E11", "C5Q"), 2.3e7 + 22.0);
}

TEST(NetworkInjectStationFaults, AClockStepSeenByTheCodeAloneMovesEveryCodeAndNoPhase) {
    // A receiver that steps its clock by 1 ms in the code only (a code-only clock step).
    const double c_1ms = 299792.458;
    Harness h{schedule(codeStep("all", "", c_1ms, 0.0)), "cs_clk"};
    const SyncedEpoch out = h.step(1000.0);
    EXPECT_DOUBLE_EQ(at(out, "STA1", "G05", "C1C"), 2.0e7 + c_1ms);
    EXPECT_DOUBLE_EQ(at(out, "STA1", "G05", "C2W"), 2.0e7 + 1.0 + c_1ms);
    EXPECT_DOUBLE_EQ(at(out, "STA1", "E11", "C5Q"), 2.3e7 + 22.0 + c_1ms);
    EXPECT_DOUBLE_EQ(at(out, "STA1", "G05", "L1C"), 1.0e8);
    EXPECT_DOUBLE_EQ(at(out, "STA1", "E11", "L5Q"), 0.9e8 + 20.0);
}

TEST(NetworkInjectStationFaults, AHeldCodeStepPersistsToTheRunEndWithNoClosingEdge) {
    Harness h{schedule(codeStep("all", "C1C", 0.5, 0.0)), "cs_held"};
    EXPECT_DOUBLE_EQ(at(h.step(970.0), "STA1", "G05", "C1C"), 2.0e7);   // before: untouched
    EXPECT_EQ(h.ctx->inject.n_applied[0], 0);
    int n = 0;
    for (double tow = 1000.0; tow < 30000.0; tow += 3000.0, ++n) {
        // The same step at every later epoch, on that epoch's own values: no ramp, no end.
        EXPECT_DOUBLE_EQ(at(h.step(tow), "STA1", "G05", "C1C"), 2.0e7 + 0.5) << tow;
    }
    EXPECT_EQ(h.ctx->inject.n_applied[0], n);
    EXPECT_FALSE(h.ctx->inject.release_logged[0]);
    EXPECT_EQ(networkInjectRunEnd(*h.ctx, h.log), 0);
}

TEST(NetworkInjectStationFaults, ACodeStepOnAnAbsentCodeNeverFires) {
    // No record of STA1 has a C6C: the event touches nothing and the run end fails it by name.
    Harness h{schedule(codeStep("all", "C6C", 0.5, 0.0)), "cs_absent"};
    (void)h.step(1000.0);
    EXPECT_FALSE(h.ctx->inject.anyFired());
    EXPECT_EQ(networkInjectRunEnd(*h.ctx, h.log), 1);
}

// ---------------------------------------------------------------- the noise kind
TEST(NetworkInjectStationFaults, NoiseMovesTheCodeAndThePhaseOfOneStationOnly) {
    Harness h{schedule(noise(3.0, 0.005, 0.0)), "nz_one"};
    const SyncedEpoch base = epochAt(1000.0);
    const SyncedEpoch out = h.step(1000.0);
    for (const char* sat : { "G05", "G07", "E11" }) {
        const bool gal = std::string(sat) == "E11";
        for (const char* code : { "C1C", gal ? "C5Q" : "C2W" }) {
            const double d = at(out, "STA1", sat, code) - at(base, "STA1", sat, code);
            EXPECT_NE(d, 0.0) << sat << " " << code;
            EXPECT_LT(std::abs(d), 3.0 * 8.0) << sat << " " << code;      // within 8 sigma
        }
        for (const char* code : { "L1C", gal ? "L5Q" : "L2W" }) {
            const double d_cyc = at(out, "STA1", sat, code) - at(base, "STA1", sat, code);
            EXPECT_NE(d_cyc, 0.0) << sat << " " << code;
            // Cycles of a wavelength between 0.19 m and 0.26 m: 8 sigma is under 0.22 cycle.
            EXPECT_LT(std::abs(d_cyc), 0.005 * 8.0 / 0.19) << sat << " " << code;
        }
    }
    EXPECT_DOUBLE_EQ(at(out, "STA1", "G05", "D1C"), -1000.0);        // the Doppler stays
    EXPECT_DOUBLE_EQ(at(out, "STA2", "G05", "C1C"), 2.0e7);         // another station stays
    EXPECT_DOUBLE_EQ(at(out, "STA2", "G05", "L1C"), 1.0e8);
    EXPECT_EQ(h.ctx->inject.n_noise_obs, 12);                       // 3 satellites x 4 observables
    EXPECT_EQ(h.ctx->inject.fired_by_kind["noise"], 1);
}

TEST(NetworkInjectStationFaults, NoiseIsTheSameOnARerunAndRedrawnAtEachEpoch) {
    Harness a{schedule(noise(3.0, 0.005, 0.0)), "nz_a"};
    Harness b{schedule(noise(3.0, 0.005, 0.0)), "nz_b"};
    const SyncedEpoch a0 = a.step(1000.0), b0 = b.step(1000.0);
    for (const char* code : { "C1C", "C2W", "L1C", "L2W" })
        EXPECT_EQ(at(a0, "STA1", "G07", code), at(b0, "STA1", "G07", code)) << code;   // to the bit
    const SyncedEpoch a1 = a.step(1030.0);
    const double d0 = at(a0, "STA1", "G07", "C1C") - (2.0e7 + 10.0);
    const double d1 = at(a1, "STA1", "G07", "C1C") - (2.0e7 + 10.0);
    EXPECT_NE(d0, d1);                                               // white: a new draw
    // Two codes of one record draw apart.
    EXPECT_NE(at(a0, "STA1", "G07", "C1C") - (2.0e7 + 10.0),
              at(a0, "STA1", "G07", "C2W") - (2.0e7 + 11.0));
}

TEST(NetworkInjectStationFaults, NoiseOnOneSignalLeavesTheOthers) {
    Harness h{schedule(noise(0.0, 0.005, 0.0, "L1C")), "nz_sig"};
    const SyncedEpoch out = h.step(1000.0);
    EXPECT_NE(at(out, "STA1", "G05", "L1C"), 1.0e8);
    EXPECT_NE(at(out, "STA1", "E11", "L1C"), 1.2e8 + 20.0);
    EXPECT_DOUBLE_EQ(at(out, "STA1", "G05", "L2W"), 0.8e8);
    EXPECT_DOUBLE_EQ(at(out, "STA1", "G05", "C1C"), 2.0e7);
    EXPECT_DOUBLE_EQ(at(out, "STA1", "E11", "L5Q"), 0.9e8 + 20.0);
}

TEST(NetworkInjectStationFaults, NoiseWithADurationClosesWithAReleasedEdge) {
    Harness h{schedule(noise(3.0, 0.005, 60.0)), "nz_win"};
    EXPECT_NE(at(h.step(1000.0), "STA1", "G05", "C1C"), 2.0e7);
    EXPECT_NE(at(h.step(1030.0), "STA1", "G05", "C1C"), 2.0e7);
    EXPECT_DOUBLE_EQ(at(h.step(1060.0), "STA1", "G05", "C1C"), 2.0e7);   // the window's end
    EXPECT_TRUE(h.ctx->inject.release_logged[0]);
    EXPECT_EQ(h.ctx->inject.n_window[0], 2);
    EXPECT_EQ(networkInjectRunEnd(*h.ctx, h.log), 0);
}

TEST(NetworkInjectStationFaults, TheNoiseDrawIsAStandardNormalOfItsKeyAlone) {
    // The same key gives the same value; the tow is read to the millisecond.
    EXPECT_EQ(networkInjectNoiseDraw(0, "STA1", "G05", "C1C", 1000.0),
              networkInjectNoiseDraw(0, "STA1", "G05", "C1C", 1000.0));
    EXPECT_EQ(networkInjectNoiseDraw(0, "STA1", "G05", "C1C", 1000.0),
              networkInjectNoiseDraw(0, "STA1", "G05", "C1C", 1000.0 + 1.0e-5));
    // Each part of the key gives a draw of its own.
    const double ref = networkInjectNoiseDraw(0, "STA1", "G05", "C1C", 1000.0);
    EXPECT_NE(ref, networkInjectNoiseDraw(1, "STA1", "G05", "C1C", 1000.0));
    EXPECT_NE(ref, networkInjectNoiseDraw(0, "STA2", "G05", "C1C", 1000.0));
    EXPECT_NE(ref, networkInjectNoiseDraw(0, "STA1", "G07", "C1C", 1000.0));
    EXPECT_NE(ref, networkInjectNoiseDraw(0, "STA1", "G05", "C2W", 1000.0));
    EXPECT_NE(ref, networkInjectNoiseDraw(0, "STA1", "G05", "C1C", 1030.0));
    // The field separator: ("STA1", "G05") and ("STA1G", "05") are different keys.
    EXPECT_NE(ref, networkInjectNoiseDraw(0, "STA1G", "05", "C1C", 1000.0));

    // Moments over 40,000 epochs: mean 0 (standard error 0.005), sigma 1 (0.0035), and the share
    // beyond two sigma 0.0455 (0.001); each bound is about five standard errors.
    const int n = 40000;
    double s = 0.0, s2 = 0.0;
    int beyond2 = 0;
    for (int k = 0; k < n; ++k) {
        const double x = networkInjectNoiseDraw(0, "S48000SIM", "G18", "C1C", 261060.0 + 30.0 * k);
        s += x;
        s2 += x * x;
        if (std::abs(x) > 2.0) ++beyond2;
    }
    const double mean = s / n;
    const double sd = std::sqrt(s2 / n - mean * mean);
    EXPECT_LT(std::abs(mean), 0.025);
    EXPECT_NEAR(sd, 1.0, 0.018);
    EXPECT_NEAR(static_cast<double>(beyond2) / n, 0.0455, 0.005);
}
