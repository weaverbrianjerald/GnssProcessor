/**
 * @file test_network_inject_antenna_move.cpp
 * @brief The injector's antenna_move kind: one station's observations shifted by the range change of a moved
 *        antenna (a step, a ramp or a table of rows), the held coordinate still.
 *
 * What is pinned here: the loader's rules for the three modes; the displacement in time (zero before the event and
 * before a table's first row, linear in a ramp and between rows, a jump at two rows of one second, the last row
 * held, the antenna put back after a positive duration); the exact range change against hand geometry; which
 * observables an epoch moves and by how much (code in metres, phase in cycles of its wavelength, the Doppler and the
 * other stations untouched); a satellite without a position left unshifted and counted; the closing edge; and an
 * event that cannot fire failing the run end.  The epoch-level tests drive @c networkInjectEpoch on a hand-built
 * @c SyncedEpoch with a satellite position source of their own, so they need no fixture and no orbit product.
 */
#include <gtest/gtest.h>

#include "network/state/RunContext.hpp"
#include "common/PppUtils.hpp"
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "math/Coordinates.hpp"
#include "network/carry/Inject.hpp"
#include "logging/LogManager.hpp"
#include "network/diag/RunTraces.hpp"
#include "rinex/MultiRinexSync.hpp"

#include <Eigen/Dense>
#include <nlohmann/json.hpp>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <string>
#include "../support/TestTempDir.hpp"   // per-process, per-test scratch directory

using namespace GnssProcessor;

namespace {

    namespace fs = std::filesystem;

    const Eigen::Vector3d kSta1(-2493304.99, -4655214.79, 3565497.67);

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

    bool loadWith(const nlohmann::json& inject, GnssConfig& cfg, LogManager& log, const std::string& tag) {
        const fs::path p = gnss_test::tempDir() / ("netinj_amv_cfg_" + tag + ".json");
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

    nlohmann::json step(double e, double n, double u, double duration_s = 0.0) {
        return {{"kind", "antenna_move"}, {"tow", 1000.0}, {"station", "STA1"}, {"east_m", e}, {"north_m", n},
                {"up_m", u}, {"duration_s", duration_s}};
    }

    nlohmann::json ramp(double e, double ramp_s) {
        return {{"kind", "antenna_move"}, {"tow", 1000.0}, {"station", "STA1"}, {"mode", "ramp"}, {"east_m", e},
                {"ramp_s", ramp_s}};
    }

    nlohmann::json table(const nlohmann::json& rows) {
        return {{"kind", "antenna_move"}, {"tow", 1000.0}, {"station", "STA1"}, {"mode", "table"}, {"table", rows}};
    }

    /// The event as the loader leaves it (mode defaulted, the table parsed).
    NetworkInjectEvent loaded(const nlohmann::json& event, const std::string& tag) {
        LogManager lm;
        GnssConfig cfg;
        EXPECT_TRUE(loadWith(schedule(event), cfg, lm, tag));
        const auto& ev = cfg.getNetworkConfig().inject.events;
        EXPECT_EQ(ev.size(), 1u);
        return ev.empty() ? NetworkInjectEvent{} : ev[0];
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

    SyncedEpoch epochAt(double tow) {
        SyncedEpoch se;
        se.time.week = 2444;
        se.time.tow = tow;
        se.by_station["STA1"] = { gps("G05", 0.0), gps("G07", 10.0) };
        se.by_station["STA2"] = { gps("G05", 0.0) };
        return se;
    }

    double at(const SyncedEpoch& se, const std::string& sta, const std::string& sat, const std::string& code) {
        for (const RinexObservation& o : se.by_station.at(sta))
            if (o.satellite == sat) return o.measurements.at(code);
        ADD_FAILURE() << sta << " has no " << sat;
        return std::nan("");
    }

    /// G05 straight overhead STA1 at 20,200 km; G07 at 45 degrees elevation due east.
    Eigen::Vector3d satPos(const std::string& sat) {
        const Coordinates::Llh llh = Coordinates::ecefToLlh(kSta1);
        const Eigen::Matrix3d m = Coordinates::enuToEcefMatrix(llh.lat_rad, llh.lon_rad);
        const double rho = 2.02e7;
        const Eigen::Vector3d up = m * Eigen::Vector3d(0.0, 0.0, 1.0);
        const Eigen::Vector3d east_up = m * Eigen::Vector3d(std::sqrt(0.5), 0.0, std::sqrt(0.5));
        return kSta1 + rho * (sat == "G05" ? up : east_up);
    }

    /// Config, context and a traces bundle with no open streams; the antenna_move events are made ready by hand
    /// (the arm has no roster here) with STA1's coordinate and a satellite source of the test's own.
    struct Harness {
        LogManager lm;
        GnssConfig cfg;
        std::unique_ptr<NetworkRunContext> ctx;
        std::unique_ptr<NetworkRunTraces> traces;
        std::shared_ptr<spdlog::logger> log;

        Harness(const nlohmann::json& inject, const std::string& tag, bool ready = true) {
            EXPECT_TRUE(loadWith(inject, cfg, lm, tag));
            ctx = std::make_unique<NetworkRunContext>(cfg, cfg.getNetworkConfig());
            traces = std::make_unique<NetworkRunTraces>(gnss_test::tempDir());
            log = lm.getLogger("main_log");
            networkInjectArm(*ctx, cfg, lm, log);
            auto& st = ctx->inject;
            if (!ready) return;
            const Coordinates::Llh llh = Coordinates::ecefToLlh(kSta1);
            const Eigen::Matrix3d m = Coordinates::enuToEcefMatrix(llh.lat_rad, llh.lon_rad);
            for (std::size_t i = 0; i < st.events.size(); ++i) {
                st.move_ref[i] = { kSta1.x(), kSta1.y(), kSta1.z() };
                for (int a = 0; a < 3; ++a)
                    for (int b = 0; b < 3; ++b) st.move_enu_to_ecef[i][static_cast<std::size_t>(3 * a + b)] = m(a, b);
                st.move_ready[i] = true;
            }
            st.sat_position = [](std::size_t, const std::string& sat, int,
                                 double) -> std::optional<std::array<double, 3>> {
                if (sat != "G05" && sat != "G07") return std::nullopt;
                const Eigen::Vector3d p = satPos(sat);
                return std::array<double, 3>{ p.x(), p.y(), p.z() };
            };
        }
        /// One epoch through the injector; the result is copied out of the scratch.
        SyncedEpoch stepWith(const SyncedEpoch& se) {
            SyncedEpoch scratch;
            return networkInjectEpoch(*ctx, log, *traces, se, scratch);
        }
        SyncedEpoch stepAt(double tow) { return stepWith(epochAt(tow)); }
    };

    /// The exact range change of a satellite for a displacement in STA1's local frame.
    double exactChange(const std::string& sat, const Eigen::Vector3d& enu) {
        const Coordinates::Llh llh = Coordinates::ecefToLlh(kSta1);
        const Eigen::Vector3d d = Coordinates::enuToEcefMatrix(llh.lat_rad, llh.lon_rad) * enu;
        const Eigen::Vector3d p = satPos(sat);
        return (p - (kSta1 + d)).norm() - (p - kSta1).norm();
    }

} // namespace

// ---------------------------------------------------------------- the loader
TEST(NetworkInjectAntennaMoveConfig, TheThreeModesParse) {
    const NetworkInjectEvent s = loaded(step(0.2, 0.0, -0.05), "step");
    EXPECT_EQ(s.kind, "antenna_move");
    EXPECT_EQ(s.mode, "step");                     // the default
    EXPECT_DOUBLE_EQ(s.east_m, 0.2);
    EXPECT_DOUBLE_EQ(s.up_m, -0.05);
    EXPECT_TRUE(s.table.empty());

    const NetworkInjectEvent r = loaded(ramp(0.08, 7200.0), "ramp");
    EXPECT_EQ(r.mode, "ramp");
    EXPECT_DOUBLE_EQ(r.ramp_s, 7200.0);

    const NetworkInjectEvent t = loaded(table(nlohmann::json::array({{0, 0.03, 0, 0.02}, {30, -0.04, 0, -0.01},
                                                                     {30, 0.2, 0, -0.05}})), "table");
    EXPECT_EQ(t.mode, "table");
    ASSERT_EQ(t.table.size(), 3u);
    EXPECT_DOUBLE_EQ(t.table[1][0], 30.0);
    EXPECT_DOUBLE_EQ(t.table[2][1], 0.2);
    EXPECT_DOUBLE_EQ(t.table[2][3], -0.05);
}

TEST(NetworkInjectAntennaMoveRejects, EachRuleRefusesByName) {
    LogManager lm;
    const auto refused = [&](nlohmann::json e, const std::string& tag) {
        GnssConfig cfg;
        return !loadWith(schedule(e), cfg, lm, tag);
    };
    nlohmann::json e = step(0.1, 0, 0);
    e.erase("station");
    EXPECT_TRUE(refused(e, "nostation"));
    e = step(0.1, 0, 0); e["sat"] = "G05";
    EXPECT_TRUE(refused(e, "sat"));
    e = step(0.1, 0, 0); e["signal"] = "L1C";
    EXPECT_TRUE(refused(e, "signal"));
    EXPECT_TRUE(refused(step(0, 0, 0), "zero"));
    e = step(0.1, 0, 0); e["mode"] = "wobble";
    EXPECT_TRUE(refused(e, "mode"));
    e = step(0.1, 0, 0); e["ramp_s"] = 60.0;
    EXPECT_TRUE(refused(e, "step_ramp_s"));
    EXPECT_TRUE(refused(ramp(0.1, 0.0), "ramp_zero"));
    EXPECT_TRUE(refused(ramp(0.1, -60.0), "ramp_neg"));
    e = ramp(0.1, 60.0); e["table"] = nlohmann::json::array({{0, 0.1, 0, 0}});
    EXPECT_TRUE(refused(e, "ramp_table"));
    EXPECT_TRUE(refused(table(nlohmann::json::array()), "table_empty"));
    EXPECT_TRUE(refused(table(nlohmann::json::array({{0, 0.1, 0}})), "table_row3"));
    EXPECT_TRUE(refused(table(nlohmann::json::array({{0, 0.1, 0, "x"}})), "table_text"));
    EXPECT_TRUE(refused(table(nlohmann::json::array({{60, 0.1, 0, 0}, {30, 0.2, 0, 0}})), "table_decreasing"));
    EXPECT_TRUE(refused(table(nlohmann::json::array({{-30, 0.1, 0, 0}})), "table_negative"));
    e = table(nlohmann::json::array({{0, 0.1, 0, 0}})); e["east_m"] = 0.1;
    EXPECT_TRUE(refused(e, "table_east"));
    EXPECT_TRUE(refused(step(0.1, 0, 0, -1.0), "duration"));
    // A ramp length or a table belongs to antenna_move alone.
    nlohmann::json n = {{"kind", "noise"}, {"tow", 1000.0}, {"station", "STA1"}, {"code_sigma_m", 1.0},
                        {"table", nlohmann::json::array({{0, 0.1, 0, 0}})}};
    EXPECT_TRUE(refused(n, "noise_table"));
    n = {{"kind", "noise"}, {"tow", 1000.0}, {"station", "STA1"}, {"code_sigma_m", 1.0}, {"ramp_s", 60.0}};
    EXPECT_TRUE(refused(n, "noise_ramp"));
}

// ---------------------------------------------------------------- the displacement in time
TEST(NetworkInjectAntennaMoveDisplacement, AStepHoldsFromItsTowAndAPositiveDurationPutsItBack) {
    const NetworkInjectEvent s = loaded(step(0.2, 0.01, -0.05, 600.0), "disp_step");
    EXPECT_EQ(networkInjectAntennaDisplacement(s, 970.0), (std::array<double, 3>{ 0, 0, 0 }));
    EXPECT_EQ(networkInjectAntennaDisplacement(s, 1000.0), (std::array<double, 3>{ 0.2, 0.01, -0.05 }));
    EXPECT_EQ(networkInjectAntennaDisplacement(s, 1570.0), (std::array<double, 3>{ 0.2, 0.01, -0.05 }));
    EXPECT_EQ(networkInjectAntennaDisplacement(s, 1600.0), (std::array<double, 3>{ 0, 0, 0 }));
}

TEST(NetworkInjectAntennaMoveDisplacement, ARampIsLinearThenHeld) {
    const NetworkInjectEvent r = loaded(ramp(0.08, 7200.0), "disp_ramp");
    EXPECT_DOUBLE_EQ(networkInjectAntennaDisplacement(r, 1000.0)[0], 0.0);
    EXPECT_NEAR(networkInjectAntennaDisplacement(r, 1000.0 + 3600.0)[0], 0.04, 1e-15);
    EXPECT_NEAR(networkInjectAntennaDisplacement(r, 1000.0 + 7200.0)[0], 0.08, 1e-15);
    EXPECT_NEAR(networkInjectAntennaDisplacement(r, 1000.0 + 30000.0)[0], 0.08, 1e-15);
    EXPECT_DOUBLE_EQ(networkInjectAntennaDisplacement(r, 1000.0 + 3600.0)[1], 0.0);
}

TEST(NetworkInjectAntennaMoveDisplacement, ATableIsZeroBeforeItsFirstRowLinearBetweenAndJumpsAtOneSecond) {
    const NetworkInjectEvent t =
            loaded(table(nlohmann::json::array({{60, 0.0, 0, 0}, {120, 0.06, 0, -0.03}, {180, 0.06, 0, -0.03},
                                                {180, 0.20, 0, -0.05}})), "disp_table");
    EXPECT_EQ(networkInjectAntennaDisplacement(t, 1030.0), (std::array<double, 3>{ 0, 0, 0 }));  // before row 1
    EXPECT_EQ(networkInjectAntennaDisplacement(t, 1060.0), (std::array<double, 3>{ 0, 0, 0 }));
    const auto mid = networkInjectAntennaDisplacement(t, 1090.0);
    EXPECT_NEAR(mid[0], 0.03, 1e-15);
    EXPECT_NEAR(mid[2], -0.015, 1e-15);
    const auto before_jump = networkInjectAntennaDisplacement(t, 1150.0);
    EXPECT_NEAR(before_jump[0], 0.06, 1e-15);
    const auto after_jump = networkInjectAntennaDisplacement(t, 1180.0);   // the later row of the second
    EXPECT_NEAR(after_jump[0], 0.20, 1e-15);
    EXPECT_NEAR(after_jump[2], -0.05, 1e-15);
    const auto held = networkInjectAntennaDisplacement(t, 90000.0);
    EXPECT_NEAR(held[0], 0.20, 1e-15);
}

// ---------------------------------------------------------------- the range change
TEST(NetworkInjectAntennaMoveRange, TheChangeIsTheExactGeometry) {
    // Overhead: up +0.1 m is 0.1 m nearer.
    const Eigen::Vector3d g05 = satPos("G05");
    const Coordinates::Llh llh = Coordinates::ecefToLlh(kSta1);
    const Eigen::Matrix3d m = Coordinates::enuToEcefMatrix(llh.lat_rad, llh.lon_rad);
    const Eigen::Vector3d up = m * Eigen::Vector3d(0, 0, 0.1);
    EXPECT_NEAR(networkInjectRangeChange({ g05.x(), g05.y(), g05.z() }, { kSta1.x(), kSta1.y(), kSta1.z() },
                                         { up.x(), up.y(), up.z() }),
                -0.1, 5e-8);
    // At 45 degrees due east: an east step of 0.1 m is about -0.0707 m (the projection), the exact value
    // differing by about |d|^2 / (2 rho) for the perpendicular part.
    const Eigen::Vector3d g07 = satPos("G07");
    const Eigen::Vector3d east = m * Eigen::Vector3d(0.1, 0, 0);
    const double dr = networkInjectRangeChange({ g07.x(), g07.y(), g07.z() }, { kSta1.x(), kSta1.y(), kSta1.z() },
                                               { east.x(), east.y(), east.z() });
    EXPECT_NEAR(dr, -0.1 * std::sqrt(0.5), 5e-8);
    EXPECT_NEAR(dr, exactChange("G07", Eigen::Vector3d(0.1, 0, 0)), 1e-12);
    // A north step is perpendicular to both lines of sight: no first-order change.
    const Eigen::Vector3d north = m * Eigen::Vector3d(0, 0.1, 0);
    EXPECT_NEAR(networkInjectRangeChange({ g07.x(), g07.y(), g07.z() }, { kSta1.x(), kSta1.y(), kSta1.z() },
                                         { north.x(), north.y(), north.z() }),
                0.0, 5e-8);
}

// ---------------------------------------------------------------- the epoch
TEST(NetworkInjectAntennaMove, CodeTakesMetresPhaseTakesCyclesTheDopplerAndOtherStationsStay) {
    Harness h(schedule(step(0.0, 0.0, 0.1)), "epoch_step");
    PppUtils u(h.lm);
    const SyncedEpoch before = h.stepAt(970.0);
    EXPECT_DOUBLE_EQ(at(before, "STA1", "G05", "C1C"), 2.0e7);          // not yet
    const SyncedEpoch se = h.stepAt(1000.0);
    const double dr5 = exactChange("G05", Eigen::Vector3d(0, 0, 0.1));
    const double dr7 = exactChange("G07", Eigen::Vector3d(0, 0, 0.1));
    EXPECT_NEAR(dr5, -0.1, 1e-8);
    EXPECT_NEAR(dr7, -0.1 * std::sqrt(0.5), 1e-8);
    EXPECT_NEAR(at(se, "STA1", "G05", "C1C") - 2.0e7, dr5, 1e-7);
    EXPECT_NEAR(at(se, "STA1", "G05", "C2W") - (2.0e7 + 1.0), dr5, 1e-7);
    EXPECT_NEAR(at(se, "STA1", "G05", "L1C") - 1.0e8, dr5 / u.getWavelength(System::GPS, "L1C", "G05"), 1e-6);
    EXPECT_NEAR(at(se, "STA1", "G05", "L2W") - 0.8e8, dr5 / u.getWavelength(System::GPS, "L2W", "G05"), 1e-6);
    EXPECT_NEAR(at(se, "STA1", "G07", "C1C") - (2.0e7 + 10.0), dr7, 1e-7);
    EXPECT_DOUBLE_EQ(at(se, "STA1", "G05", "D1C"), -1000.0);           // the Doppler is left alone
    EXPECT_DOUBLE_EQ(at(se, "STA2", "G05", "C1C"), 2.0e7);             // another station is not touched
    const auto& st = h.ctx->inject;
    EXPECT_EQ(st.n_move_obs, 8);                                        // 2 satellites x (2 codes + 2 phases)
    EXPECT_NEAR(st.move_max_range_m, 0.1, 1e-8);
    EXPECT_TRUE(st.onset_logged[0]);
    EXPECT_EQ(networkInjectRunEnd(*h.ctx, h.log), 0);
}

TEST(NetworkInjectAntennaMove, ASatelliteWithoutAPositionIsLeftAndCounted) {
    Harness h(schedule(step(0.1, 0.0, 0.0)), "epoch_nopos");
    SyncedEpoch se = epochAt(1000.0);
    se.by_station["STA1"].push_back(gps("G09", 30.0));                  // no position for G09
    const SyncedEpoch out = h.stepWith(se);
    EXPECT_DOUBLE_EQ(at(out, "STA1", "G09", "C1C"), 2.0e7 + 30.0);
    EXPECT_EQ(h.ctx->inject.n_move_no_position, 1);
    EXPECT_EQ(h.ctx->inject.n_move_obs, 8);
}

TEST(NetworkInjectAntennaMove, ARampMovesTheDataByItsShareAndAPositiveDurationPutsTheAntennaBack) {
    nlohmann::json e = ramp(0.0, 600.0);
    e["east_m"] = 0.0;
    e["up_m"] = 0.06;
    e["duration_s"] = 900.0;
    Harness h(schedule(e), "epoch_ramp");
    const SyncedEpoch at0 = h.stepAt(1000.0);                          // a ramp at its start moves nothing
    EXPECT_DOUBLE_EQ(at(at0, "STA1", "G05", "C1C"), 2.0e7);
    const SyncedEpoch half = h.stepAt(1300.0);
    EXPECT_NEAR(at(half, "STA1", "G05", "C1C") - 2.0e7, -0.03, 1e-7);
    const SyncedEpoch full = h.stepAt(1800.0);
    EXPECT_NEAR(at(full, "STA1", "G05", "C1C") - 2.0e7, -0.06, 1e-7);
    const SyncedEpoch back = h.stepAt(1900.0);                          // past tow + duration
    EXPECT_DOUBLE_EQ(at(back, "STA1", "G05", "C1C"), 2.0e7);
    EXPECT_TRUE(h.ctx->inject.release_logged[0]);
    EXPECT_EQ(h.ctx->inject.n_move_returns, 1);
}

TEST(NetworkInjectAntennaMove, TwoEventsAtOneStationAdd) {
    const nlohmann::json ij = {{"events", nlohmann::json::array({step(0.0, 0.0, 0.1), step(0.0, 0.0, 0.05)})}};
    Harness h(ij, "epoch_two");
    const SyncedEpoch se = h.stepAt(1000.0);
    EXPECT_NEAR(at(se, "STA1", "G05", "C1C") - 2.0e7, -0.15, 1e-7);
}

TEST(NetworkInjectAntennaMove, AnEventThatCannotFireFailsTheRunEnd) {
    Harness h(schedule(step(0.1, 0.0, 0.0)), "epoch_unready", /*ready=*/false);
    const SyncedEpoch se = h.stepAt(1000.0);
    EXPECT_DOUBLE_EQ(at(se, "STA1", "G05", "C1C"), 2.0e7);             // no roster here: not ready
    EXPECT_FALSE(h.ctx->inject.move_ready[0]);
    EXPECT_EQ(networkInjectRunEnd(*h.ctx, h.log), 1);
}
