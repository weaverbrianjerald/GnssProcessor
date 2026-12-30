/**
 * @file test_station_memory.cpp
 * @brief The station memory section of the snapshot (network/state/StationMemory.hpp): the wind-up
 *        accumulator's export and restore, the section's text in the snapshot, its fingerprint, the
 *        loader's interlocks, and the write and the restore through a run.
 *
 * What these cases pin:
 *   - an exported accumulator restored into a fresh instance reads back bit for bit (radians and
 *     continuous seconds, negative and multi-turn angles included);
 *   - a restored entry continues the unwrap at the next epoch exactly as the uninterrupted
 *     instance does, where a fresh instance restarts a whole turn away once the arc has passed
 *     half a cycle (the defect the section repairs);
 *   - a stale restored entry, past the continuity horizon, restarts and enters the restart ledger,
 *     as the uninterrupted instance does, where a fresh instance seeds silently;
 *   - the snapshot carries the section verbatim, and nothing without it; a cut section fails;
 *   - the section's fingerprint follows the wind-up keys, and the snapshot's own fingerprint is the
 *     same with the keys on or off;
 *   - both keys default off, and each needs a snapshot path and the accumulated wind-up;
 *   - the write and the restore through a run, with each refusal counted;
 *   - a constellation parked by the band identity check stays parked;
 *   - the slip tests' memory: a jump arc whole, the ionosphere-free detector going on from the writer's last epoch, and a
 *     section of the version before, which has neither.
 */

#include <gtest/gtest.h>

#include <fmt/format.h>
#include <spdlog/sinks/ostream_sink.h>
#include <spdlog/spdlog.h>

#include <Eigen/Dense>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "common/Constants.hpp"
#include "common/GnssTypes.hpp"
#include "common/PppObservation.hpp"
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "corrections/GnssCorrections.hpp"
#include "logging/LogManager.hpp"
#include "math/Coordinates.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/qc/GrossLos.hpp"
#include "network/slip/GfArcJump.hpp"
#include "network/state/Entities.hpp"
#include "network/slip/RawObservables.hpp"
#include "network/state/RunContext.hpp"
#include "network/state/StationMemory.hpp"
#include "products/NetworkStateSnapshot.hpp"
#include "slip/IfPhaseSlipDetector.hpp"

#include "../support/ModelStack.hpp"
#include "../support/NetworkTestRun.hpp"

using namespace GnssProcessor;

namespace {

using Eigen::Vector3d;

constexpr double kL1 = Constants::GPS_L1_WAVELENGTH;
constexpr double kDeg = Constants::PI / 180.0;
constexpr double kAu = 1.495978707e11;
constexpr double kGpsRadius = 26560000.0;
constexpr int    kWeek = 2300;
constexpr double kTow0 = 100000.0;
constexpr double kEpoch = 30.0;
constexpr double kRateDegPerS = 10.0 / 30.0;   // the Sun turns 10 degrees per epoch about the nadir: -1/36 cycle

/// A station at 40 N, 105 W and a GPS satellite at elevation 45, azimuth 120, the Sun turning in the
/// satellite's transverse plane (the geometry of the wind-up continuity tests).
struct Scene {
    Vector3d rx_pos, sat_pos, a1, a2;

    Scene() {
        const double lat = 40.0 * kDeg, lon = -105.0 * kDeg;
        rx_pos = Coordinates::llhToEcef(lat, lon, 1650.0);
        const Vector3d north(-std::sin(lat) * std::cos(lon), -std::sin(lat) * std::sin(lon), std::cos(lat));
        const Vector3d east(-std::sin(lon), std::cos(lon), 0.0);
        const Vector3d up(std::cos(lat) * std::cos(lon), std::cos(lat) * std::sin(lon), std::sin(lat));
        const double el = 45.0 * kDeg, az = 120.0 * kDeg;
        const Vector3d los = std::cos(el) * (std::cos(az) * north + std::sin(az) * east) + std::sin(el) * up;
        const double b = 2.0 * rx_pos.dot(los);
        const double c = rx_pos.squaredNorm() - kGpsRadius * kGpsRadius;
        sat_pos = rx_pos + 0.5 * (-b + std::sqrt(b * b - 4.0 * c)) * los;
        const Vector3d ez = -sat_pos.normalized();
        a1 = ez.cross(rx_pos).normalized();
        a2 = ez.cross(a1);
    }

    Vector3d sunAt(double dt_s) const {
        const double th = kRateDegPerS * dt_s * kDeg;
        return sat_pos + kAu * (std::cos(th) * a1 + std::sin(th) * a2);
    }

    /// The accumulated wind-up (metres) for @p sat at @p dt_s.
    double call(GnssCorrections& gc, const std::string& sat, double dt_s) const {
        return gc.computePhaseWindUp(sat, System::GPS, rx_pos, sat_pos, kL1, GnssTime{ kWeek, kTow0 + dt_s },
                                     sunAt(dt_s), Vector3d::Zero(), /*accumulate=*/true, /*max_gap_s=*/300.0);
    }
};

double continuousSeconds(double dt_s) { return kWeek * 604800.0 + kTow0 + dt_s; }

/// A loadable two-station network configuration with @p network_extra spliced into "network" and
/// @p estimation_extra into "estimation"; the loader's text is kept.
struct Loaded {
    bool ok{false};
    GnssConfig config;
    std::string text;
};

Loaded loadConfig(const std::string& tag, const std::string& network_extra, const std::string& estimation_extra) {
    Loaded out;
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / ("station_memory_cfg_" + tag);
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir, ec);
    const std::filesystem::path path = dir / "config.json";
    {
        std::ofstream f(path);
        f << "{\n"
             "  \"processing\": {\n"
             "    \"mode\": \"ppp-rtk-network\",\n"
             "    \"active_systems\": [ \"GPS\", \"Galileo\" ],\n"
             "    \"signal_priorities\": { \"GPS\": \"WC\", \"Galileo\": \"CB\" }\n"
             "  },\n"
             "  \"estimation\": {\n"
          << estimation_extra
          << "    \"estimate_velocity\": false\n"
             "  },\n"
             "  \"network\": {\n"
             "    \"clock_datum_station\": \"AAAA\",\n"
          << network_extra
          << "    \"stations\": [\n"
             "      { \"name\": \"AAAA\", \"position_ecef\": [ -2493304.99, -4655214.79, 3565497.67 ] },\n"
             "      { \"name\": \"BBBB\", \"position_ecef\": [ -2281621.75, -1453585.08, 5756964.89 ] }\n"
             "    ]\n"
             "  }\n"
             "}\n";
    }
    spdlog::drop("gnss_processor");
    spdlog::drop("gnss_config");
    LogManager log;
    log.initialize(dir, LogLevel::Info);
    std::ostringstream oss;
    auto sink = std::make_shared<spdlog::sinks::ostream_sink_mt>(oss);
    auto cfg_log = log.getLogger("gnss_config");
    auto main_log = log.getLogger();
    cfg_log->sinks().push_back(sink);
    main_log->sinks().push_back(sink);
    out.ok = out.config.loadFromJson(path, log);
    cfg_log->flush();
    main_log->flush();
    out.text = oss.str();
    spdlog::drop("gnss_processor");
    spdlog::drop("gnss_config");
    return out;
}

const char* kAccumulate = "    \"accumulate_phase_windup\": true,\n";
const char* kBothKeys =
    "    \"state_snapshot_path\": \"snap.txt\",\n"
    "    \"state_snapshot_station_memory_capture\": true,\n"
    "    \"resume_station_memory_restore\": true,\n";

/// The snapshot's own fingerprint a run of @p cfg computes (two stations, the first the pivot).
std::uint64_t resumeFingerprint(const GnssConfig& cfg) {
    NetworkRunContext ctx(cfg, cfg.getNetworkConfig());
    ctx.carry.snap_path = "state_snapshot.snap";
    std::vector<NetStation> st(2);
    st[0].name = "AAAA"; st[0].is_pivot = true;
    st[1].name = "BBBB"; st[1].is_pivot = false;
    networkSnapshotFingerprint(ctx, cfg, st);
    return ctx.carry.live_fingerprint;
}

bool contains(const std::string& text, const std::string& what) { return text.find(what) != std::string::npos; }

}  // namespace

// ---- The accumulator's export and restore ------------------------------------------------------------

TEST(StationMemoryRecords, ExportAndRestoreRoundTripBitForBit) {
    LogManager log;
    GnssCorrections a(log);
    const std::vector<GnssCorrections::WindUpRecord> in{
        { "E04", -13.82937261810345, 1399165230.0012, 1399161600.0012 },
        { "G01", 0.1, 1399165230.0, 1399165230.0 },
        { "G30", 25.13274122871834, 1399165200.5, 1399150000.25 },
    };
    a.restoreWindUpRecords(in);
    const std::vector<GnssCorrections::WindUpRecord> out = a.windUpRecords();
    ASSERT_EQ(out.size(), in.size());
    for (std::size_t i = 0; i < in.size(); ++i) {
        EXPECT_EQ(out[i].sat, in[i].sat);
        EXPECT_EQ(out[i].angle_rad, in[i].angle_rad);
        EXPECT_EQ(out[i].epoch_s, in[i].epoch_s);
        EXPECT_EQ(out[i].start_epoch_s, in[i].start_epoch_s);
    }
    // Restoring replaces the whole accumulator.
    a.restoreWindUpRecords({ in[1] });
    ASSERT_EQ(a.windUpRecords().size(), 1u);
    EXPECT_EQ(a.windUpRecords()[0].sat, "G01");
}

TEST(StationMemoryRecords, ARestoredEntryContinuesTheUnwrapWhereAFreshOneTurnsAway) {
    const Scene sc;
    LogManager log;
    GnssCorrections writer(log);
    // 21 epochs: the Sun turns 200 degrees, the accumulator falls 0.556 cycle past its start.
    for (int k = 0; k <= 20; ++k) sc.call(writer, "G30", k * kEpoch);
    GnssCorrections resumed(log);
    resumed.restoreWindUpRecords(writer.windUpRecords());
    GnssCorrections fresh(log);
    for (int k = 21; k <= 40; ++k) {
        const double w = sc.call(writer, "G30", k * kEpoch);
        const double r = sc.call(resumed, "G30", k * kEpoch);
        const double f = sc.call(fresh, "G30", k * kEpoch);
        EXPECT_EQ(r, w) << "epoch " << k;
        const double turns = (f - w) / kL1;
        EXPECT_NEAR(turns, std::round(turns), 1e-9) << "epoch " << k;
        EXPECT_NE(std::lround(turns), 0) << "epoch " << k;
    }
    EXPECT_TRUE(resumed.wuRestarts().empty());
}

TEST(StationMemoryRecords, AStaleRestoredEntryRestartsIntoTheLedgerAsTheWriterDoes) {
    const Scene sc;
    LogManager log;
    GnssCorrections writer(log);
    for (int k = 0; k <= 5; ++k) sc.call(writer, "G30", k * kEpoch);
    GnssCorrections resumed(log);
    resumed.restoreWindUpRecords(writer.windUpRecords());
    GnssCorrections fresh(log);
    // The satellite returns 600 s after its last epoch, past the 300 s horizon.
    const double back = 5 * kEpoch + 600.0;
    sc.call(writer, "G30", back);
    sc.call(resumed, "G30", back);
    sc.call(fresh, "G30", back);
    ASSERT_EQ(writer.wuRestarts().count("G30"), 1u);
    ASSERT_EQ(resumed.wuRestarts().count("G30"), 1u);
    EXPECT_EQ(resumed.wuRestarts().at("G30").gap_s, writer.wuRestarts().at("G30").gap_s);
    EXPECT_EQ(resumed.wuRestarts().at("G30").epoch_s, continuousSeconds(back));
    EXPECT_TRUE(fresh.wuRestarts().empty());
    ASSERT_EQ(resumed.windUpRecords().size(), 1u);
    EXPECT_EQ(resumed.windUpRecords()[0].start_epoch_s, continuousSeconds(back));
}

// ---- The section in the snapshot -------------------------------------------------------------------

TEST(StationMemorySection, SnapshotCarriesTheSectionVerbatimAndNothingWithoutIt) {
    NetworkStateSnapshot snap;
    snap.snap_week = 2313;
    snap.snap_tow = 279150.0;
    snap.n_emitted = 665;
    snap.config_fingerprint = 0xc5b5df834d185ac8ULL;
    std::ostringstream plain;
    NetworkStateSnapshotIO::serialize(plain, snap);
    EXPECT_EQ(plain.str().find("STMEM,"), std::string::npos);

    snap.chain_memory = "CHAIN,v2,0123456789abcdef\nGD,E04,-0.4188\nCHEND\n";
    snap.station_memory = "STMEM,v4,0123456789abcdef\nWU,AAAA,G30,-3.4906585039886591,1399165230,1399161600\nSMEND\n";
    std::ostringstream os;
    NetworkStateSnapshotIO::serialize(os, snap);
    std::istringstream is(os.str());
    NetworkStateSnapshot back;
    std::string err;
    ASSERT_TRUE(NetworkStateSnapshotIO::parse(is, back, &err)) << err;
    EXPECT_EQ(back.station_memory, snap.station_memory);
    EXPECT_EQ(back.chain_memory, snap.chain_memory);

    std::string cut = os.str();
    const auto at = cut.find("SMEND\n");
    ASSERT_NE(at, std::string::npos);
    cut.erase(at, 6);
    std::istringstream is2(cut);
    NetworkStateSnapshot back2;
    EXPECT_FALSE(NetworkStateSnapshotIO::parse(is2, back2, &err));
}

TEST(ParkedCarrySection, SnapshotCarriesParkedCarriesExactlyAndNothingWithoutThem) {
    NetworkStateSnapshot snap;
    snap.snap_week = 2313;
    snap.snap_tow = 270000.0;
    snap.n_emitted = 361;
    std::ostringstream plain;
    NetworkStateSnapshotIO::serialize(plain, snap);
    EXPECT_EQ(plain.str().find("\nDP,"), std::string::npos);
    snap.parked_carry.push_back({ 0, "G25", "", -0.6117512931251, 2.6461e-03, 1399161600.0012 });
    snap.parked_carry.push_back({ 2, "G25", "C1W", 3.0088031275, 3.4386290001e-04, 1399161630.5 });
    std::ostringstream os;
    NetworkStateSnapshotIO::serialize(os, snap);
    std::istringstream is(os.str());
    NetworkStateSnapshot back;
    std::string err;
    ASSERT_TRUE(NetworkStateSnapshotIO::parse(is, back, &err)) << err;
    ASSERT_EQ(back.parked_carry.size(), 2u);
    for (std::size_t i = 0; i < 2; ++i) {
        EXPECT_EQ(back.parked_carry[i].kind, snap.parked_carry[i].kind);
        EXPECT_EQ(back.parked_carry[i].sat, snap.parked_carry[i].sat);
        EXPECT_EQ(back.parked_carry[i].signal, snap.parked_carry[i].signal);
        EXPECT_EQ(back.parked_carry[i].value, snap.parked_carry[i].value);
        EXPECT_EQ(back.parked_carry[i].var, snap.parked_carry[i].var);
        EXPECT_EQ(back.parked_carry[i].t_park_s, snap.parked_carry[i].t_park_s);
    }
    // A malformed DP line fails the parse (the cold-start signal).
    std::string bad = os.str();
    const auto at = bad.find("DP,2,G25,C1W,");
    ASSERT_NE(at, std::string::npos);
    bad.replace(at, 13, "DP,2,G25,");
    std::istringstream is2(bad);
    NetworkStateSnapshot back2;
    EXPECT_FALSE(NetworkStateSnapshotIO::parse(is2, back2, &err));
}

TEST(ParkedCarryConfig, KeysDefaultOffAndNeedAPathAndTheReadmissionSeed) {
    const char* park = "    \"state_snapshot_park_capture\": true,\n    \"resume_park_restore\": true,\n";
    const Loaded def = loadConfig("park_def", "    \"readmit_seed_horizon_s\": 3900,\n", "");
    ASSERT_TRUE(def.ok) << def.text;
    EXPECT_FALSE(def.config.networkStateSnapshotParkCapture());
    EXPECT_FALSE(def.config.networkResumeParkRestore());
    const Loaded noseed = loadConfig("park_noseed", std::string("    \"state_snapshot_path\": \"snap.txt\",\n") + park, "");
    ASSERT_TRUE(noseed.ok) << noseed.text;
    EXPECT_FALSE(noseed.config.networkStateSnapshotParkCapture());
    EXPECT_FALSE(noseed.config.networkResumeParkRestore());
    EXPECT_TRUE(contains(noseed.text, "readmit_seed_horizon_s"));
    const Loaded nopath = loadConfig("park_nopath", std::string("    \"readmit_seed_horizon_s\": 3900,\n") + park, "");
    ASSERT_TRUE(nopath.ok) << nopath.text;
    EXPECT_FALSE(nopath.config.networkResumeParkRestore());
    const Loaded both = loadConfig("park_both", std::string("    \"state_snapshot_path\": \"snap.txt\",\n"
                                                            "    \"readmit_seed_horizon_s\": 3900,\n") + park, "");
    ASSERT_TRUE(both.ok) << both.text;
    EXPECT_TRUE(both.config.networkStateSnapshotParkCapture());
    EXPECT_TRUE(both.config.networkResumeParkRestore());
}

// ---- The fingerprint and the loader -----------------------------------------------------------------

TEST(StationMemoryFingerprint, FollowsTheWindUpKeysAndLeavesTheSnapshotFingerprint) {
    const Loaded base = loadConfig("fp_base", kBothKeys, kAccumulate);
    const Loaded gap = loadConfig("fp_gap", kBothKeys, std::string(kAccumulate) + "    \"phase_windup_max_gap_s\": 120.0,\n");
    const Loaded other = loadConfig("fp_other", std::string(kBothKeys) + "    \"ring_fix\": { \"wl_frac_max\": 0.2 },\n",
                                    kAccumulate);
    const Loaded off = loadConfig("fp_off", "    \"state_snapshot_path\": \"snap.txt\",\n", kAccumulate);
    ASSERT_TRUE(base.ok) << base.text;
    ASSERT_TRUE(gap.ok) << gap.text;
    ASSERT_TRUE(other.ok) << other.text;
    ASSERT_TRUE(off.ok) << off.text;
    EXPECT_NE(networkStationMemoryFingerprint(base.config), networkStationMemoryFingerprint(gap.config));
    EXPECT_EQ(networkStationMemoryFingerprint(base.config), networkStationMemoryFingerprint(other.config));
    EXPECT_EQ(resumeFingerprint(base.config), resumeFingerprint(off.config));
}

TEST(StationMemoryConfig, KeysDefaultOffAndEachNeedsAPathAndTheAccumulator) {
    const Loaded def = loadConfig("cfg_def", "", kAccumulate);
    ASSERT_TRUE(def.ok) << def.text;
    EXPECT_FALSE(def.config.networkStateSnapshotStationMemoryCapture());
    EXPECT_FALSE(def.config.networkResumeStationMemoryRestore());
    // Without a snapshot path: both disarmed with a warning.
    const Loaded nopath = loadConfig("cfg_nopath",
                                     "    \"state_snapshot_station_memory_capture\": true,\n"
                                     "    \"resume_station_memory_restore\": true,\n",
                                     kAccumulate);
    ASSERT_TRUE(nopath.ok) << nopath.text;
    EXPECT_FALSE(nopath.config.networkStateSnapshotStationMemoryCapture());
    EXPECT_FALSE(nopath.config.networkResumeStationMemoryRestore());
    EXPECT_TRUE(contains(nopath.text, "state_snapshot_station_memory_capture"));
    // Without the accumulated wind-up: disarmed with a warning (fractional mode keeps no accumulator).
    const Loaded frac = loadConfig("cfg_frac", kBothKeys, "");
    ASSERT_TRUE(frac.ok) << frac.text;
    EXPECT_FALSE(frac.config.networkStateSnapshotStationMemoryCapture());
    EXPECT_FALSE(frac.config.networkResumeStationMemoryRestore());
    EXPECT_TRUE(contains(frac.text, "accumulate_phase_windup"));
    const Loaded both = loadConfig("cfg_both", kBothKeys, kAccumulate);
    ASSERT_TRUE(both.ok) << both.text;
    EXPECT_TRUE(both.config.networkStateSnapshotStationMemoryCapture());
    EXPECT_TRUE(both.config.networkResumeStationMemoryRestore());
}

// ---- The write and the restore through a run ----------------------------------------------------------

namespace {

/// A run whose stations each hold a real model, with a logger that keeps what it prints.
struct StationRun {
    LogManager                      lm;
    std::vector<std::unique_ptr<gnss_test::ModelStack>> stacks;
    std::ostringstream              text;
    std::shared_ptr<spdlog::logger> log;
    std::unique_ptr<NetworkTestRun> fx;

    StationRun(const std::string& tag, const GnssConfig& cfg, const std::vector<std::string>& names,
               bool accumulate) {
        log = std::make_shared<spdlog::logger>("station_memory_" + tag,
                                               std::make_shared<spdlog::sinks::ostream_sink_mt>(text));
        log->set_level(spdlog::level::info);
        fx = std::make_unique<NetworkTestRun>(cfg, log);
        for (const std::string& name : names) {
            auto stack = std::make_unique<gnss_test::ModelStack>();
            const bool ok = stack->load(lm, tag + "_" + name, "ppp-rtk", "",
                                        accumulate ? ", \"accumulate_phase_windup\": true" : "", false);
            EXPECT_TRUE(ok);
            fx->setup().stations.emplace_back();
            fx->setup().stations.back().name = name;
            fx->setup().stations.back().model = std::move(stack->ppp);
            stacks.push_back(std::move(stack));
        }
    }
    PppModel& model(std::size_t i) { return *fx->setup().stations[i].model; }
};

}  // namespace

TEST(StationMemoryRestore, ASectionWithItsOwnFingerprintIsRestoredAndConsumed) {
    const Loaded cfg = loadConfig("res_ok", kBothKeys, kAccumulate);
    ASSERT_TRUE(cfg.ok) << cfg.text;
    StationRun writer("w_ok", cfg.config, { "AAAA", "BBBB" }, true);
    const std::vector<GnssCorrections::WindUpRecord> a{ { "G30", -3.4906585039886591, 1399165230.0, 1399161600.0 },
                                                        { "E04", 12.566370614359172, 1399165200.0, 1399150000.5 } };
    const std::vector<GnssCorrections::WindUpRecord> b{ { "G01", 0.25, 1399165230.0, 1399165230.0 } };
    ASSERT_TRUE(writer.model(0).restoreWindUpRecords(a));
    ASSERT_TRUE(writer.model(1).restoreWindUpRecords(b));
    long long n = 0;
    const std::string text = networkStationMemoryWrite(writer.fx->run(), n);
    EXPECT_EQ(n, 3);
    EXPECT_EQ(text.substr(0, text.find('\n')),
              fmt::format("STMEM,v5,{:016x}", networkStationMemoryFingerprint(cfg.config)));

    StationRun leg("r_ok", cfg.config, { "BBBB", "AAAA" }, true);   // another roster order: matched by name
    leg.fx->ctx().carry.resume.station_memory = text;
    networkStationMemoryRestore(leg.fx->run());
    EXPECT_TRUE(leg.fx->ctx().carry.resume.station_memory.empty());
    EXPECT_EQ(leg.fx->ctx().counters.station_memory_restored, 1);
    EXPECT_EQ(leg.fx->ctx().counters.station_memory_records_restored, 3);
    const auto got_a = leg.model(1).windUpRecords();
    ASSERT_EQ(got_a.size(), 2u);
    EXPECT_EQ(got_a[0].sat, "E04");   // sorted by satellite
    EXPECT_EQ(got_a[0].angle_rad, a[1].angle_rad);
    EXPECT_EQ(got_a[0].start_epoch_s, a[1].start_epoch_s);
    EXPECT_EQ(got_a[1].angle_rad, a[0].angle_rad);
    EXPECT_EQ(got_a[1].epoch_s, a[0].epoch_s);
    ASSERT_EQ(leg.model(0).windUpRecords().size(), 1u);
    EXPECT_EQ(leg.model(0).windUpRecords()[0].angle_rad, 0.25);
    EXPECT_TRUE(contains(leg.text.str(), "the station memory section restored at the resume"));
}

TEST(StationMemoryRestore, TheGfArcsAndTheSlipEpochCounterRoundTripExactly) {
    const Loaded cfg = loadConfig("res_gf", std::string(kBothKeys) + "    \"cycle_slip\": { \"gf_arc_jump\": true },\n",
                                  kAccumulate);
    ASSERT_TRUE(cfg.ok) << cfg.text;
    StationRun writer("w_gf", cfg.config, { "AAAA", "BBBB" }, true);
    SlipQcChannel& wq = writer.fx->run().engines.slip_qc;
    wq.params.gf_jump.armed = true;
    wq.hist.resize(2);
    wq.epoch_idx = 361;
    GfArcJumpArc a;
    a.last_epoch = 361;
    a.last_t_s = 1399170000.0012;
    a.sig1 = "L1C";
    a.sig2 = "L2W";
    a.gf_m = -3.0517578125e-05 + 12.25;
    a.has_ref = true;
    a.ref_step_m = -0.00123456789;
    a.ref_span_s = 30.0;
    a.flag_run = 2;
    a.clean_r = { 0.001, -0.0025, 3.3e-4 };
    a.steps = { 0.0123, -0.0456, 1.0e-9 };
    a.mw = { 4.5, 4.25 };
    a.prev_step_m = -0.0456;
    a.has_prev_step = true;
    a.mw_joint = { 4.5, 4.25, 4.75, 4.5 };
    a.hyb_last_mw_m = 4.25;
    a.hyb_last_mw_epoch = 361;
    a.hyb_gf = { 0.001, 0.002, -0.003, 0.1 };
    a.hyb_mw = { -0.25 };
    a.hyb_if = { 0.0005, 1.0 / 3.0 };
    wq.hist[1].gf_arcs["G05"] = a;
    GfArcJumpArc b;   // a fresh arc: no reference, no residuals
    b.last_epoch = 360;
    b.last_t_s = 1399169970.0;
    b.sig1 = "L1C";
    b.sig2 = "L5Q";
    wq.hist[0].gf_arcs["E11"] = b;
    long long n = 0;
    const std::string text = networkStationMemoryWrite(writer.fx->run(), n);
    EXPECT_EQ(n, 4 + 2);   // two arcs of two lines each (GA, GH), and the two stations' scale lines (RH)

    StationRun leg("r_gf", cfg.config, { "BBBB", "AAAA" }, true);   // another roster order: matched by name
    SlipQcChannel& lq = leg.fx->run().engines.slip_qc;
    lq.hist.resize(2);
    leg.fx->ctx().carry.resume.station_memory = text;
    networkStationMemoryRestore(leg.fx->run());
    EXPECT_EQ(lq.epoch_idx, 361);
    EXPECT_EQ(leg.fx->ctx().counters.station_memory_gf_arcs_restored, 2);
    ASSERT_EQ(lq.hist[0].gf_arcs.count("G05"), 1u);   // BBBB is index 0 in the leg
    const GfArcJumpArc& r = lq.hist[0].gf_arcs.at("G05");
    EXPECT_EQ(r.last_epoch, a.last_epoch);
    EXPECT_EQ(r.last_t_s, a.last_t_s);
    EXPECT_EQ(r.sig1, a.sig1);
    EXPECT_EQ(r.sig2, a.sig2);
    EXPECT_EQ(r.gf_m, a.gf_m);
    EXPECT_EQ(r.has_ref, a.has_ref);
    EXPECT_EQ(r.ref_step_m, a.ref_step_m);
    EXPECT_EQ(r.ref_span_s, a.ref_span_s);
    EXPECT_EQ(r.flag_run, a.flag_run);
    EXPECT_EQ(r.clean_r, a.clean_r);
    EXPECT_EQ(r.steps, a.steps);
    EXPECT_EQ(r.mw, a.mw);
    EXPECT_EQ(r.prev_step_m, a.prev_step_m);
    EXPECT_EQ(r.has_prev_step, a.has_prev_step);
    EXPECT_EQ(r.mw_joint, a.mw_joint);
    EXPECT_EQ(r.hyb_last_mw_m, a.hyb_last_mw_m);
    EXPECT_EQ(r.hyb_last_mw_epoch, a.hyb_last_mw_epoch);
    EXPECT_EQ(r.hyb_gf, a.hyb_gf);
    EXPECT_EQ(r.hyb_mw, a.hyb_mw);
    EXPECT_EQ(r.hyb_if, a.hyb_if);
    ASSERT_EQ(lq.hist[1].gf_arcs.count("E11"), 1u);
    EXPECT_FALSE(lq.hist[1].gf_arcs.at("E11").has_ref);
    EXPECT_TRUE(lq.hist[1].gf_arcs.at("E11").clean_r.empty());
    EXPECT_EQ(lq.hist[1].gf_arcs.at("E11").sig2, "L5Q");
}

// A section of the version before has the arcs without the rest of their memory: it is read, and that rest begins anew.
TEST(StationMemoryRestore, ASectionOfTheVersionBeforeIsStillRead) {
    const Loaded cfg = loadConfig("res_v4", std::string(kBothKeys) + "    \"cycle_slip\": { \"gf_arc_jump\": true },\n", kAccumulate);
    ASSERT_TRUE(cfg.ok) << cfg.text;
    const std::string body = "SQE,361\nGA,AAAA,G05,361,1399170000,L1C,L2W,12.25,1,-0.001,30,0,2,0.001,-0.002\nSMEND\n";
    for (const char* version : { "v4", "v5" }) {
        StationRun leg(std::string("r_") + version, cfg.config, { "AAAA" }, true);
        leg.fx->ctx().carry.resume.station_memory = fmt::format("STMEM,{},{:016x}\n", version, networkStationMemoryFingerprint(cfg.config)) + body;
        networkStationMemoryRestore(leg.fx->run());
        EXPECT_EQ(leg.fx->ctx().counters.station_memory_restored, 1) << version;
        EXPECT_EQ(leg.fx->ctx().counters.station_memory_refused_malformed, 0) << version;
        const GfArcJumpArc& r = leg.fx->run().engines.slip_qc.hist.at(0).gf_arcs.at("G05");
        EXPECT_EQ(r.clean_r.size(), 2u);
        EXPECT_TRUE(r.steps.empty() && r.hyb_gf.empty() && r.hyb_if.empty());
        EXPECT_EQ(r.hyb_last_mw_epoch, -1);
    }
    StationRun leg("r_v3", cfg.config, { "AAAA" }, true);
    leg.fx->ctx().carry.resume.station_memory = fmt::format("STMEM,v3,{:016x}\n", networkStationMemoryFingerprint(cfg.config)) + body;
    networkStationMemoryRestore(leg.fx->run());
    EXPECT_EQ(leg.fx->ctx().counters.station_memory_refused, 1);
}

TEST(StationMemoryRestore, AnArcsRestThatDoesNotFitIsRefusedAlone) {
    const Loaded cfg = loadConfig("res_gh", std::string(kBothKeys) + "    \"cycle_slip\": { \"gf_arc_jump\": true },\n", kAccumulate);
    ASSERT_TRUE(cfg.ok) << cfg.text;
    const std::string arc = "GA,AAAA,G05,361,1399170000,L1C,L2W,12.25,1,-0.001,30,0,0\n";
    const std::string settings = [&] {   // the line a writer of this configuration puts before them
        StationRun w("w_gh", cfg.config, { "AAAA" }, true);
        long long n = 0;
        const std::string text = networkStationMemoryWrite(w.fx->run(), n);
        const std::size_t at = text.find("IM,");
        return text.substr(at, text.find('\n', at) + 1 - at);
    }();
    for (const char* rest : { "GH,AAAA,G05,1,0.5,4.25,361,2,0.1,0,0,0,0,0\n",          // a list longer than the line
                              "GH,AAAA,G05,1,0.5,4.25,361,1,0.1,0,0,0,0,0,7\n",        // a field too many
                              "GH,AAAA,G05,1,nan,4.25,361,0,0,0,0,0,0\n",              // no number
                              "GH,AAAA,G09,1,0.5,4.25,361,0,0,0,0,0,0\n",              // an arc that is not there
                              "BI,AAAA,Q,-1,0,-1,1399170000,0,0\n",                    // no such constellation
                              "IE,AAAA,3,1399170000,30,1,0.1,0.01,1399170000\n",         // a field too few
                              "CS,G05,3,0.01,0.02\n",
                              "IC,AAAA,GPS,1399170000,0,0,0,0,G05,60,0,0,,-1,0,0,,2,G05,0,G07\n" }) {
        StationRun leg("r_gh", cfg.config, { "AAAA" }, true);
        leg.fx->ctx().carry.resume.station_memory =
            fmt::format("STMEM,v5,{:016x}\n", networkStationMemoryFingerprint(cfg.config)) + "SQE,361\n" + settings + arc + rest + "SMEND\n";
        networkStationMemoryRestore(leg.fx->run());
        EXPECT_EQ(leg.fx->ctx().counters.station_memory_refused_malformed, 1) << rest;
        const GfArcJumpArc& r = leg.fx->run().engines.slip_qc.hist.at(0).gf_arcs.at("G05");
        EXPECT_FALSE(r.has_prev_step) << rest;
        EXPECT_TRUE(r.steps.empty()) << rest;
    }
}

namespace {

/// One epoch of up to four GPS satellites whose ionosphere-free phase stands at @p omc_m over the model.
std::vector<PppObservation> phaseEpoch(int k, const std::vector<double>& omc_m) {
    std::vector<PppObservation> out;
    const char* sats[] = { "G05", "G07", "G30", "G09" };
    for (std::size_t i = 0; i < omc_m.size(); ++i) {
        PppObservation o{};
        o.satellite = sats[i];
        o.system = System::GPS;
        o.time = GnssTime{ kWeek, kTow0 + kEpoch * k };
        o.elevation = 70.0 - 10.0 * static_cast<double>(i);
        o.los = Vector3d(0.0, 0.0, 1.0);
        for (const char* sig : { "L1C", "L2W" }) {
            o.observed[sig] = omc_m[i];
            o.modeled[sig] = 0.0;
        }
        out.push_back(o);
    }
    return out;
}

}  // namespace

// A satellite's difference in the first epoch after the resume is the one of the run that was not interrupted; without
// the memory there is none.
TEST(StationMemoryRestore, TheIonosphereFreeDetectorGoesOnFromTheWritersLastEpoch) {
    const Loaded cfg = loadConfig("res_if", kBothKeys, kAccumulate);
    ASSERT_TRUE(cfg.ok) << cfg.text;
    LogManager lm;
    const auto detector = [&] {
        auto d = std::make_unique<IfPhaseSlipDetector>(cfg.config, lm);
        d->setDeferFlagging(true);
        return d;
    };
    StationRun writer("w_if", cfg.config, { "AAAA", "BBBB" }, true);
    auto& w = writer.fx->setup().stations[0].if_slip;
    w = detector();
    for (int k = 0; k < 3; ++k) {
        w->setEpochStamp(continuousSeconds(kEpoch * k));
        (void)w->detect(phaseEpoch(k, { 0.001 * k, 0.4 + 0.002 * k, -0.3, 0.1 }));
    }
    long long n = 0;
    const std::string text = networkStationMemoryWrite(writer.fx->run(), n);
    EXPECT_EQ(n, 2);   // the one detector's counter and its chain

    StationRun leg("r_if", cfg.config, { "BBBB", "AAAA" }, true);
    auto& r = leg.fx->setup().stations[1].if_slip;
    r = detector();
    leg.fx->ctx().carry.resume.station_memory = text;
    leg.fx->ctx().carry.si_resume_warmup_ep = 3;
    networkStationMemoryRestore(leg.fx->run());
    EXPECT_EQ(leg.fx->ctx().counters.station_memory_if_chains_restored, 1);
    EXPECT_EQ(leg.fx->ctx().carry.si_resume_warmup_ep, 0);   // the tests know the last epoch: no warm-up of the signal check
    EXPECT_EQ(leg.fx->ctx().counters.station_memory_warmup_left_out, 1);
    EXPECT_EQ(leg.fx->ctx().counters.station_memory_refused_malformed, 0) << leg.text.str();
    EXPECT_EQ(r->memory().epoch_counter, 3);
    EXPECT_EQ(r->memory().shortest_step_s, kEpoch);
    EXPECT_EQ(r->memory().epoch_stamp_s, w->memory().epoch_stamp_s);
    auto fresh = detector();
    const std::vector<PppObservation> next = phaseEpoch(3, { 0.003, 0.4 + 0.006 + 1.0, -0.3, 0.1 });   // G07 steps by a metre, the two others stay
    for (IfPhaseSlipDetector* d : { w.get(), r.get(), fresh.get() }) {
        d->setEpochStamp(continuousSeconds(kEpoch * 3));
        (void)d->detect(next);
    }
    const auto& want = w->getLastIfJumps();
    const auto& got = r->getLastIfJumps();
    ASSERT_EQ(got.size(), want.size());
    ASSERT_TRUE(want.count("G07"));
    EXPECT_TRUE(want.at("G07").valid);
    EXPECT_NEAR(std::abs(want.at("G07").delta_grad_m), 1.0, 0.01);
    for (const auto& [sat, j] : want) {
        EXPECT_EQ(got.at(sat).valid, j.valid) << sat;
        EXPECT_EQ(got.at(sat).delta_grad_m, j.delta_grad_m) << sat;
        EXPECT_EQ(got.at(sat).since_s, j.since_s) << sat;
    }
    EXPECT_FALSE(fresh->getLastIfJumps().count("G07") && fresh->getLastIfJumps().at("G07").valid);
}

// The signal check's warm-up after a start stays wherever the slip tests did not get their memory back.
TEST(StationMemoryRestore, TheWarmUpStaysWithoutTheSlipTestsMemory) {
    const Loaded cfg = loadConfig("res_warm", kBothKeys, kAccumulate);
    ASSERT_TRUE(cfg.ok) << cfg.text;
    LogManager lm;
    StationRun writer("w_warm", cfg.config, { "AAAA" }, true);
    auto& w = writer.fx->setup().stations[0].if_slip;
    w = std::make_unique<IfPhaseSlipDetector>(cfg.config, lm);
    w->setDeferFlagging(true);
    for (int k = 0; k < 3; ++k) {
        w->setEpochStamp(continuousSeconds(kEpoch * k));
        (void)w->detect(phaseEpoch(k, { 0.001 * k, 0.4, -0.3, 0.1 }));
    }
    long long n = 0;
    const std::string text = networkStationMemoryWrite(writer.fx->run(), n);
    const auto lineOf = [&](const std::string& tag) {
        const std::size_t at = text.find("\n" + tag + ",") + 1;
        return text.substr(at, text.find('\n', at) + 1 - at);
    };
    const auto without = [](std::string s, const std::string& what, const std::string& by) { return s.replace(s.find(what), what.size(), by); };
    const std::string older = without(without(without(without(text, "STMEM,v5,", "STMEM,v4,"), lineOf("IM"), ""), lineOf("IE"), ""), lineOf("IC"), "");
    const struct { const char* what; std::string section; bool detector; int left; } cases[] = {
        { "the memory is there", text, true, 0 },
        { "a state of the version before", older, true, 3 },
        { "other slip settings", without(text, "\nIM,", "\nIM,9"), true, 3 },
        { "no chain in the state", without(text, lineOf("IC"), ""), true, 3 },
        { "a damaged line", without(text, "SMEND", "IE,AAAA,3\nSMEND"), true, 3 },
        { "a damaged line of a question", without(text, "SMEND", "SQ,AAAA,3\nSMEND"), true, 0 },
        { "a damaged proof written down", without(text, "SMEND", "SF,AAAA,3\nSMEND"), true, 0 },
        { "both kinds damaged", without(text, "SMEND", "SQ,AAAA,3\nIE,AAAA,3\nSMEND"), true, 3 },
        { "another fingerprint", without(text, "STMEM,v5,", "STMEM,v5,0"), true, 3 },
        { "no such test in this run", text, false, 3 },
        { "no section", "", true, 3 },
    };
    for (const auto& c : cases) {
        StationRun leg("r_warm", cfg.config, { "AAAA" }, true);
        if (c.detector) leg.fx->setup().stations[0].if_slip = std::make_unique<IfPhaseSlipDetector>(cfg.config, lm);
        leg.fx->ctx().carry.resume.station_memory = c.section;
        leg.fx->ctx().carry.si_resume_warmup_ep = 3;
        networkStationMemoryRestore(leg.fx->run());
        EXPECT_EQ(leg.fx->ctx().carry.si_resume_warmup_ep, c.left) << c.what;
        EXPECT_EQ(leg.fx->ctx().counters.station_memory_warmup_left_out, c.left == 0 ? 1 : 0) << c.what;
    }
}

// The wet delay that the detector takes out of a difference over missed epochs: the resumed one corrects as the writer does.
TEST(StationMemoryRestore, TheDetectorsWetDelayCrossesTheSeam) {
    const Loaded cfg = loadConfig("res_wet", kBothKeys, kAccumulate);
    ASSERT_TRUE(cfg.ok) << cfg.text;
    LogManager lm;
    const auto detector = [&] {
        auto d = std::make_unique<IfPhaseSlipDetector>(cfg.config, lm);
        d->setDeferFlagging(true);
        return d;
    };
    const auto epoch = [](IfPhaseSlipDetector& d, int k, double low) {   // G07 comes down: its mapping function grows
        std::vector<PppObservation> obs = phaseEpoch(k, { 0.0, 0.1, 0.2, 0.3 });
        for (auto& o : obs) o.mf_w = 1.2;
        obs[1].mf_w = low;
        const IfPhaseSlipDetector::WetDelay wet{ 0.25, 1.0e-4, continuousSeconds(kEpoch * k), 1.0e-8 };
        d.setEpochStamp(continuousSeconds(kEpoch * k));
        d.setWetDelay(&wet);
        (void)d.detect(obs);
    };
    StationRun writer("w_wet", cfg.config, { "AAAA" }, true);
    auto& w = writer.fx->setup().stations[0].if_slip;
    w = detector();
    for (int k = 0; k < 3; ++k) epoch(*w, k, 2.0);
    long long n = 0;
    const std::string text = networkStationMemoryWrite(writer.fx->run(), n);
    StationRun leg("r_wet", cfg.config, { "AAAA" }, true);
    auto& r = leg.fx->setup().stations[0].if_slip;
    r = detector();
    leg.fx->ctx().carry.resume.station_memory = text;
    networkStationMemoryRestore(leg.fx->run());
    EXPECT_EQ(leg.fx->ctx().counters.station_memory_refused_malformed, 0) << leg.text.str();
    for (IfPhaseSlipDetector* d : { w.get(), r.get() }) epoch(*d, 6, 3.0);   // three epochs missed
    EXPECT_EQ(w->wetDelayLargest().corrected, 1);
    EXPECT_EQ(r->wetDelayLargest().corrected, 1);
    EXPECT_GT(r->wetDelayLargest().change_m, 0.1);
    ASSERT_TRUE(r->getLastIfJumps().count("G07") && w->getLastIfJumps().count("G07"));
    EXPECT_EQ(r->getLastIfJumps().at("G07").delta_grad_m, w->getLastIfJumps().at("G07").delta_grad_m);
}

// A station's own noise scale of the ionosphere-free test, from which its bar comes, crosses the seam with its count, under the same settings.
TEST(StationMemoryRestore, TheStationsNoiseScaleOfThePhaseTestCrossesTheSeam) {
    const Loaded cfg = loadConfig("res_ip", kBothKeys, kAccumulate);
    ASSERT_TRUE(cfg.ok) << cfg.text;
    LogManager lm;
    const auto withDetector = [&](StationRun& run) { for (NetStation& st : run.fx->setup().stations) st.if_slip = std::make_unique<IfPhaseSlipDetector>(cfg.config, lm); };
    StationRun writer("w_ip", cfg.config, { "AAAA", "BBBB" }, true);
    withDetector(writer);
    writer.fx->setup().stations[0].if_pair_scale = { { "L1C_L2W", { 1.0 / 300.0, 1088 } }, { "L1C_L5Q", { 0.004, 7 } } };
    long long n = 0;
    const std::string text = networkStationMemoryWrite(writer.fx->run(), n);
    StationRun leg("r_ip", cfg.config, { "BBBB", "AAAA" }, true);
    withDetector(leg);
    leg.fx->ctx().carry.resume.station_memory = text;
    networkStationMemoryRestore(leg.fx->run());
    EXPECT_EQ(leg.fx->ctx().counters.station_memory_refused_malformed, 0) << leg.text.str();
    const auto& got = leg.fx->setup().stations[1].if_pair_scale;
    ASSERT_EQ(got.size(), 2u);
    EXPECT_EQ(got.at("L1C_L2W").ewma_scale, 1.0 / 300.0);
    EXPECT_EQ(got.at("L1C_L2W").count, 1088);
    EXPECT_EQ(got.at("L1C_L5Q").count, 7);
    EXPECT_TRUE(leg.fx->setup().stations[0].if_pair_scale.empty());
    StationRun other("o_ip", cfg.config, { "AAAA" }, true);   // written under other settings: the scale begins anew
    withDetector(other);
    std::string foreign = text;
    foreign.replace(foreign.find("IM,"), 3, "IM,9");
    other.fx->ctx().carry.resume.station_memory = foreign;
    networkStationMemoryRestore(other.fx->run());
    EXPECT_TRUE(other.fx->setup().stations[0].if_pair_scale.empty());
}

// Lines written under other settings, and chains whose detector's line is damaged, are not taken; the rest of the section is.
TEST(StationMemoryRestore, SlipLinesOfOtherSettingsAreLeft) {
    const std::string armed = std::string(kBothKeys) + "    \"cycle_slip\": { \"gf_arc_jump\": true },\n";
    const Loaded cfg = loadConfig("res_im", armed, kAccumulate);
    ASSERT_TRUE(cfg.ok) << cfg.text;
    const std::string head = fmt::format("STMEM,v5,{:016x}\nSQE,361\n", networkStationMemoryFingerprint(cfg.config));
    const std::string arc  = "GA,AAAA,G05,361,1399170000,L1C,L2W,12.25,1,-0.001,30,0,0\nGH,AAAA,G05,1,0.5,4.25,361,1,0.1,0,0,0,0,0\n";
    StationRun leg("r_im", cfg.config, { "AAAA" }, true);
    leg.fx->ctx().carry.resume.station_memory = head + "IM,99,1,1,5\n" + arc + "SMEND\n";
    networkStationMemoryRestore(leg.fx->run());
    EXPECT_EQ(leg.fx->ctx().counters.station_memory_refused_malformed, 0);
    EXPECT_EQ(leg.fx->ctx().counters.station_memory_gf_arcs_restored, 1);
    EXPECT_FALSE(leg.fx->run().engines.slip_qc.hist.at(0).gf_arcs.at("G05").has_prev_step);
    EXPECT_TRUE(contains(leg.text.str(), "written under other settings"));
}

// The slip tests' lines go to a run with the same epoch interval only: the wet delay's rule knows a missed epoch by it.
TEST(StationMemoryRestore, SlipLinesOfAnotherEpochIntervalAreLeft) {
    EXPECT_TRUE(networkSlipMemoryFits("5,1,0,0,30.000", "5,1,0,0", 30.0));
    EXPECT_FALSE(networkSlipMemoryFits("5,1,0,0,1.000", "5,1,0,0", 30.0));
    EXPECT_FALSE(networkSlipMemoryFits("5,1,0,0,30.000", "5,1,0,0", 1.0));
    EXPECT_FALSE(networkSlipMemoryFits("5,0,0,0,30.000", "5,1,0,0", 30.0));
    EXPECT_TRUE(networkSlipMemoryFits("5,1,0,0,0.000", "5,1,0,0", 30.0));   // the writer's is not known
    EXPECT_TRUE(networkSlipMemoryFits("5,1,0,0,30.000", "5,1,0,0", 0.0));   // this run's is not known
    EXPECT_FALSE(networkSlipMemoryFits("5,1,0,0", "5,1,0,0", 30.0));        // no interval in the line
    EXPECT_FALSE(networkSlipMemoryFits("5,1,0,0,x", "5,1,0,0", 30.0));
    EXPECT_FALSE(networkSlipMemoryFits("", "5,1,0,0", 30.0));
}

TEST(StationMemoryRestore, TheEpochIntervalIsTheMiddleStep) {
    std::vector<SyncedEpoch> epochs;
    EXPECT_EQ(networkEpochStepS(epochs, 1), 0.0);
    for (double t : { 604740.0, 604770.0, 604800.0, 604831.0, 604832.0, 604860.0, 604890.0, 606000.0, 606030.0 }) {   // over a week's end, a gap
        epochs.emplace_back();
        epochs.back().time = t < 604800.0 ? GnssTime{ 2420, t } : GnssTime{ 2421, t - 604800.0 };
        if (epochs.size() == 1) EXPECT_EQ(networkEpochStepS(epochs, 1), 0.0);
    }
    EXPECT_EQ(networkEpochStepS(epochs, 1), 30.0);
    EXPECT_EQ(networkEpochStepS(epochs, 2), 60.0);
}

TEST(StationMemoryRestore, TheSatellitesStepSizesCrossTheSeam) {
    const Loaded cfg = loadConfig("res_cs", kBothKeys, kAccumulate);
    ASSERT_TRUE(cfg.ok) << cfg.text;
    StationRun writer("w_cs", cfg.config, { "AAAA" }, true);
    const std::vector<double> sizes{ 0.001, 1.0 / 3.0, 0.02 };
    net::putSat(writer.fx->ctx().entities, "G05", &net::SatelliteState::clock_step_sizes) = sizes;
    long long n = 0;
    StationRun leg("r_cs", cfg.config, { "AAAA" }, true);
    leg.fx->ctx().carry.resume.station_memory = networkStationMemoryWrite(writer.fx->run(), n);
    networkStationMemoryRestore(leg.fx->run());
    const std::vector<double>* got = net::getSat(leg.fx->ctx().entities.sats, "G05", &net::SatelliteState::clock_step_sizes);
    ASSERT_NE(got, nullptr);
    EXPECT_EQ(*got, sizes);
}

// A constellation parked for a wrong second band stays parked; one that never failed has no line.
TEST(StationMemoryRestore, AParkedConstellationStaysParked) {
    const Loaded cfg = loadConfig("res_bi", kBothKeys, kAccumulate);
    ASSERT_TRUE(cfg.ok) << cfg.text;
    StationRun writer("w_bi", cfg.config, { "AAAA", "BBBB" }, true);
    auto& rows = writer.fx->ctx().entities.stations;
    net::BandIdentityMemo parked;
    parked.fail_from_s = 1399170000.0;
    parked.fail_epochs = 81;
    parked.parked_from_s = 1399170090.0;
    parked.third_firing = true;
    parked.failing = { "E03", "E08" };
    rows[StationId{ 1 }].band_identity[System::Galileo] = parked;
    rows[StationId{ 0 }].band_identity[System::GPS] = net::BandIdentityMemo{};
    long long n = 0;
    const std::string text = networkStationMemoryWrite(writer.fx->run(), n);
    EXPECT_EQ(n, 1);
    EXPECT_TRUE(contains(text, "BI,BBBB,E,1399170000,81,-1,1399170090,1,2,E03,E08\n"));

    StationRun leg("r_bi", cfg.config, { "BBBB", "AAAA" }, true);
    leg.fx->ctx().carry.resume.station_memory = text;
    networkStationMemoryRestore(leg.fx->run());
    EXPECT_EQ(leg.fx->ctx().counters.station_memory_parked_restored, 1);
    EXPECT_EQ(leg.fx->ctx().counters.station_memory_refused_malformed, 0);
    const net::BandIdentityMemo& r = leg.fx->ctx().entities.stations[StationId{ 0 }].band_identity[System::Galileo];
    EXPECT_EQ(r.fail_from_s, parked.fail_from_s);
    EXPECT_EQ(r.fail_epochs, parked.fail_epochs);
    EXPECT_EQ(r.clean_from_s, -1.0);
    EXPECT_EQ(r.parked_from_s, parked.parked_from_s);
    EXPECT_TRUE(r.third_firing);
    EXPECT_EQ(r.failing, parked.failing);
}

TEST(StationMemoryRestore, TheRawSlipHistoryRoundTripsExactly) {
    const Loaded cfg = loadConfig("res_raw", kBothKeys, kAccumulate);
    ASSERT_TRUE(cfg.ok) << cfg.text;
    StationRun writer("w_raw", cfg.config, { "AAAA" }, true);
    SlipQcChannel& wq = writer.fx->run().engines.slip_qc;
    wq.hist.resize(1);
    RawSlipHistory& h = wq.hist[0];
    h.lli_frac_ewma = 0.0123;
    h.lli_frac_count = 41;
    h.lli_credible = false;
    h.mw_step_scale = 0.0456;
    h.mw_step_count = 77;
    h.gf_step_scale = 0.00789;
    h.gf_step_count = 76;
    RawSlipHistory::Prev p;
    p.epoch_idx = 359;
    p.obs.satellite = "G13";
    p.obs.sig1 = "L1C";
    p.obs.sig2 = "L2W";
    p.obs.elev_deg = 12.5;
    p.obs.dual = true;
    p.obs.mw_m = -3.141592653589793;
    p.obs.gf_m = 0.1;
    p.obs.gf_code_m = -0.25;
    p.obs.gf_denom = 0.6469444444444444;
    p.obs.lam1_m = 0.19029367279836487;
    p.obs.l1_c1_m = 12345.678;
    p.obs.lambda_wl_m = 0.8619;
    p.obs.lli1 = 1;
    p.obs.lli2 = 0;
    p.obs.code1 = "C1C";
    p.obs.code2 = "C2W";
    p.obs.sigs = { { "L1C", 2.1e7, 2.1e7 + 3.5, 0 }, { "L2W", 2.2e7, 2.2e7 - 1.25, 4 } };
    h.prev["G13"] = p;
    RawSlipHistory::Prev q;   // a single-band row: empty second signal and code
    q.epoch_idx = 358;
    q.obs.satellite = "E11";
    q.obs.sig1 = "L1C";
    h.prev["E11"] = q;
    RawSlipHistory::SigPrev s;
    s.last_epoch = 359;
    s.run_start = 120;
    s.phase_m = 2.1e7;
    s.code_m = 2.1e7 + 3.5;
    s.lli = 2;
    s.gf_snap = { { "L2W", -1.0e6 + 0.123 }, { "L5Q", 7.0 } };
    h.sig_prev["G13"]["L1C"] = s;
    long long n = 0;
    const std::string text = networkStationMemoryWrite(writer.fx->run(), n);
    EXPECT_EQ(n, 1 + 2 + 1);

    StationRun leg("r_raw", cfg.config, { "AAAA" }, true);
    SlipQcChannel& lq = leg.fx->run().engines.slip_qc;
    lq.hist.resize(1);
    leg.fx->ctx().carry.resume.station_memory = text;
    networkStationMemoryRestore(leg.fx->run());
    EXPECT_EQ(leg.fx->ctx().counters.station_memory_raw_lines_restored, 4);
    EXPECT_EQ(leg.fx->ctx().counters.station_memory_refused_malformed, 0);
    const RawSlipHistory& r = lq.hist[0];
    EXPECT_EQ(r.lli_frac_ewma, h.lli_frac_ewma);
    EXPECT_EQ(r.lli_frac_count, h.lli_frac_count);
    EXPECT_EQ(r.lli_credible, h.lli_credible);
    EXPECT_EQ(r.mw_step_scale, h.mw_step_scale);
    EXPECT_EQ(r.mw_step_count, h.mw_step_count);
    EXPECT_EQ(r.gf_step_scale, h.gf_step_scale);
    EXPECT_EQ(r.gf_step_count, h.gf_step_count);
    ASSERT_EQ(r.prev.count("G13"), 1u);
    const RawSlipHistory::Prev& rp = r.prev.at("G13");
    EXPECT_EQ(rp.epoch_idx, p.epoch_idx);
    EXPECT_EQ(rp.obs.satellite, p.obs.satellite);
    EXPECT_EQ(rp.obs.sig1, p.obs.sig1);
    EXPECT_EQ(rp.obs.sig2, p.obs.sig2);
    EXPECT_EQ(rp.obs.elev_deg, p.obs.elev_deg);
    EXPECT_EQ(rp.obs.dual, p.obs.dual);
    EXPECT_EQ(rp.obs.mw_m, p.obs.mw_m);
    EXPECT_EQ(rp.obs.gf_m, p.obs.gf_m);
    EXPECT_EQ(rp.obs.gf_code_m, p.obs.gf_code_m);
    EXPECT_EQ(rp.obs.gf_denom, p.obs.gf_denom);
    EXPECT_EQ(rp.obs.lam1_m, p.obs.lam1_m);
    EXPECT_EQ(rp.obs.l1_c1_m, p.obs.l1_c1_m);
    EXPECT_EQ(rp.obs.lambda_wl_m, p.obs.lambda_wl_m);
    EXPECT_EQ(rp.obs.lli1, p.obs.lli1);
    EXPECT_EQ(rp.obs.lli2, p.obs.lli2);
    EXPECT_EQ(rp.obs.code1, p.obs.code1);
    EXPECT_EQ(rp.obs.code2, p.obs.code2);
    ASSERT_EQ(rp.obs.sigs.size(), 2u);
    EXPECT_EQ(rp.obs.sigs[1].sig, "L2W");
    EXPECT_EQ(rp.obs.sigs[1].phase_m, 2.2e7);
    EXPECT_EQ(rp.obs.sigs[1].code_m, 2.2e7 - 1.25);
    EXPECT_EQ(rp.obs.sigs[1].lli, 4);
    ASSERT_EQ(r.prev.count("E11"), 1u);
    EXPECT_TRUE(r.prev.at("E11").obs.sig2.empty());
    EXPECT_TRUE(r.prev.at("E11").obs.code2.empty());
    EXPECT_FALSE(r.prev.at("E11").obs.dual);
    const RawSlipHistory::SigPrev& rs = r.sig_prev.at("G13").at("L1C");
    EXPECT_EQ(rs.last_epoch, s.last_epoch);
    EXPECT_EQ(rs.run_start, s.run_start);
    EXPECT_EQ(rs.phase_m, s.phase_m);
    EXPECT_EQ(rs.code_m, s.code_m);
    EXPECT_EQ(rs.lli, s.lli);
    EXPECT_EQ(rs.gf_snap, s.gf_snap);
}

TEST(StationMemoryRestore, TheGrossLineOfSightStatesRoundTripExactly) {
    const Loaded cfg = loadConfig("res_gl", kBothKeys, kAccumulate);
    ASSERT_TRUE(cfg.ok) << cfg.text;
    StationRun writer("w_gl", cfg.config, { "AAAA", "BBBB" }, true);
    net::NetworkEntities& we = writer.fx->ctx().entities;
    GrossLosState g;
    g.over_streak = 3;
    g.clear_streak = 1;
    g.gross = true;
    g.declared_tow = 269970.0;
    g.last_seen_s = 1399170000.0012;
    g.n_declared = 2;
    g.first_over_tow = 269910.5;
    g.first_over_age_ep = 4;
    g.cold = true;
    net::putLos(we, 1, "G13", &net::LosState::gross_los) = g;
    net::GrossLosStationState t;
    t.gross = true;
    t.clear_streak = 2;
    t.declared_tow = 269940.0;
    t.n_declared = 1;
    t.sats = { "E11", "G13", "G19" };
    net::put(we.stations, StationId{0}, &net::StationState::gross_los) = t;
    long long n = 0;
    const std::string text = networkStationMemoryWrite(writer.fx->run(), n);

    StationRun leg("r_gl", cfg.config, { "BBBB", "AAAA" }, true);   // another roster order: matched by name
    leg.fx->ctx().carry.resume.station_memory = text;
    networkStationMemoryRestore(leg.fx->run());
    EXPECT_EQ(leg.fx->ctx().counters.station_memory_gross_los_restored, 2);
    EXPECT_EQ(leg.fx->ctx().counters.station_memory_refused_malformed, 0);
    const net::NetworkEntities& le = leg.fx->ctx().entities;
    const GrossLosState* r = net::getLos(le.los, 0, "G13", &net::LosState::gross_los);   // BBBB is index 0 in the leg
    ASSERT_NE(r, nullptr);
    EXPECT_EQ(r->over_streak, g.over_streak);
    EXPECT_EQ(r->clear_streak, g.clear_streak);
    EXPECT_EQ(r->gross, g.gross);
    EXPECT_EQ(r->declared_tow, g.declared_tow);
    EXPECT_EQ(r->last_seen_s, g.last_seen_s);
    EXPECT_EQ(r->n_declared, g.n_declared);
    EXPECT_EQ(r->first_over_tow, g.first_over_tow);
    EXPECT_EQ(r->first_over_age_ep, g.first_over_age_ep);
    EXPECT_EQ(r->cold, g.cold);
    const net::GrossLosStationState* rt = net::get(le.stations, StationId{1}, &net::StationState::gross_los);
    ASSERT_NE(rt, nullptr);
    EXPECT_EQ(rt->gross, t.gross);
    EXPECT_EQ(rt->clear_streak, t.clear_streak);
    EXPECT_EQ(rt->declared_tow, t.declared_tow);
    EXPECT_EQ(rt->n_declared, t.n_declared);
    EXPECT_EQ(rt->sats, t.sats);
}

TEST(StationMemoryRestore, RefusalsAreCountedAndTheResumeGoesOn) {
    const Loaded cfg = loadConfig("res_ref", kBothKeys, kAccumulate);
    const Loaded other = loadConfig("res_ref_other", kBothKeys,
                                    std::string(kAccumulate) + "    \"phase_windup_max_gap_s\": 120.0,\n");
    ASSERT_TRUE(cfg.ok) << cfg.text;
    ASSERT_TRUE(other.ok) << other.text;
    StationRun writer("w_ref", cfg.config, { "AAAA" }, true);
    ASSERT_TRUE(writer.model(0).restoreWindUpRecords({ { "G30", 1.5, 1399165230.0, 1399161600.0 } }));
    long long n = 0;
    std::string text = networkStationMemoryWrite(writer.fx->run(), n);

    // Another wind-up configuration: the whole section is refused.
    StationRun refused("r_fp", other.config, { "AAAA" }, true);
    refused.fx->ctx().carry.resume.station_memory = text;
    networkStationMemoryRestore(refused.fx->run());
    EXPECT_EQ(refused.fx->ctx().counters.station_memory_refused, 1);
    EXPECT_EQ(refused.fx->ctx().counters.station_memory_restored, 0);
    EXPECT_TRUE(refused.model(0).windUpRecords().empty());
    EXPECT_TRUE(contains(refused.text.str(), "is REFUSED"));

    // Another build's header: refused.
    StationRun old_build("r_old", cfg.config, { "AAAA" }, true);
    old_build.fx->ctx().carry.resume.station_memory = "STMEM,v3,0123456789abcdef\nWU,AAAA,G30,1.5,1399165230,1399161600\nSMEND\n";
    networkStationMemoryRestore(old_build.fx->run());
    EXPECT_EQ(old_build.fx->ctx().counters.station_memory_refused, 1);
    EXPECT_TRUE(old_build.model(0).windUpRecords().empty());

    // A station not in the run, a malformed line, and a station in fractional mode: each refused by reason.
    const std::string header = text.substr(0, text.find('\n') + 1);
    const std::string mixed = header + "WU,AAAA,G30,1.5,1399165230,1399161600\n"
                                       "WU,ZZZZ,G05,0.5,1399165230,1399161600\n"
                                       "WU,AAAA,G07,1.5x,1399165230,1399161600\n"
                                       "WU,FRAC,G09,0.5,1399165230,1399161600\n"
                                       "SMEND\n";
    StationRun leg("r_mix", cfg.config, { "AAAA" }, true);
    auto frac = std::make_unique<gnss_test::ModelStack>();
    ASSERT_TRUE(frac->load(leg.lm, "r_mix_frac", "ppp-rtk", "", "", false));
    leg.fx->setup().stations.emplace_back();
    leg.fx->setup().stations.back().name = "FRAC";
    leg.fx->setup().stations.back().model = std::move(frac->ppp);
    leg.fx->ctx().carry.resume.station_memory = mixed;
    networkStationMemoryRestore(leg.fx->run());
    EXPECT_EQ(leg.fx->ctx().counters.station_memory_restored, 1);
    EXPECT_EQ(leg.fx->ctx().counters.station_memory_records_restored, 1);
    EXPECT_EQ(leg.fx->ctx().counters.station_memory_refused_station, 1);
    EXPECT_EQ(leg.fx->ctx().counters.station_memory_refused_malformed, 1);
    EXPECT_EQ(leg.fx->ctx().counters.station_memory_refused_fractional, 1);
    ASSERT_EQ(leg.model(0).windUpRecords().size(), 1u);
    EXPECT_EQ(leg.model(0).windUpRecords()[0].sat, "G30");

    // Nothing staged: a no-op that says nothing.
    StationRun idle("r_idle", cfg.config, { "AAAA" }, true);
    networkStationMemoryRestore(idle.fx->run());
    EXPECT_EQ(idle.fx->ctx().counters.station_memory_restored + idle.fx->ctx().counters.station_memory_refused, 0);
    EXPECT_FALSE(contains(idle.text.str(), "station memory"));
}

TEST(StationMemoryRestore, TheStationVerdictStatesRoundTripExactly) {
    const Loaded cfg = loadConfig("res_sv", kBothKeys, kAccumulate);
    ASSERT_TRUE(cfg.ok) << cfg.text;
    StationRun writer("w_sv", cfg.config, { "AAAA", "BBBB" }, true);
    net::NetworkEntities& we = writer.fx->ctx().entities;
    net::StationVerdictRecord v;
    v.state = net::StationVerdictState::Out;
    v.first_swept_s = 261060.0;
    v.calibrated = true;
    v.suspect_since_s = 266580.0;
    v.last_named_s = 266580.0;
    v.last_prominence = 70.21;
    v.chronic_reported = false;
    v.out_s = 266760.0;
    v.out_t = 23.456789;
    v.planted = false;
    net::put(we.stations, StationId{1}, &net::StationState::verdict) = v;
    net::StationVerdictRecord s;
    s.state = net::StationVerdictState::Suspect;
    s.first_swept_s = 261060.0;
    s.calibrated = true;
    s.suspect_since_s = 270000.5;
    s.last_named_s = 273600.0;
    s.last_prominence = 41.0;
    s.chronic_reported = true;
    net::put(we.stations, StationId{0}, &net::StationState::verdict) = s;
    long long n = 0;
    const std::string text = networkStationMemoryWrite(writer.fx->run(), n);

    StationRun leg("r_sv", cfg.config, { "BBBB", "AAAA" }, true);   // another roster order: matched by name
    leg.fx->ctx().carry.resume.station_memory = text;
    networkStationMemoryRestore(leg.fx->run());
    EXPECT_EQ(leg.fx->ctx().counters.station_memory_verdicts_restored, 2);
    EXPECT_EQ(leg.fx->ctx().counters.station_memory_refused_malformed, 0);
    const net::NetworkEntities& le = leg.fx->ctx().entities;
    const net::StationVerdictRecord* rv = net::get(le.stations, StationId{0}, &net::StationState::verdict);   // BBBB
    ASSERT_NE(rv, nullptr);
    EXPECT_EQ(rv->state, v.state);
    EXPECT_EQ(rv->first_swept_s, v.first_swept_s);
    EXPECT_EQ(rv->calibrated, v.calibrated);
    EXPECT_EQ(rv->suspect_since_s, v.suspect_since_s);
    EXPECT_EQ(rv->last_named_s, v.last_named_s);
    EXPECT_EQ(rv->last_prominence, v.last_prominence);
    EXPECT_EQ(rv->chronic_reported, v.chronic_reported);
    EXPECT_EQ(rv->out_s, v.out_s);
    EXPECT_EQ(rv->out_t, v.out_t);
    EXPECT_EQ(rv->planted, v.planted);
    const net::StationVerdictRecord* rs = net::get(le.stations, StationId{1}, &net::StationState::verdict);   // AAAA
    ASSERT_NE(rs, nullptr);
    EXPECT_EQ(rs->state, s.state);
    EXPECT_EQ(rs->suspect_since_s, s.suspect_since_s);
    EXPECT_EQ(rs->last_named_s, s.last_named_s);
    EXPECT_EQ(rs->chronic_reported, s.chronic_reported);
}
