/**
 * @file test_network_station_return_checks.cpp
 * @brief Two additions to the return of a station the verdict took out (network/qc/StationReturnChecks.hpp): the up
 *        check (network.station_verdict_up_check, its bar network.station_verdict_up_bar_m) and the proof that goes on
 *        once past its settle limit (network.station_verdict_extend_s).
 *
 * Covered:
 *   - the keys: off by default, the bar 5 cm; refused without the return, for a negative extension and for a bar not
 *     above 0;
 *   - the up check's bar: the key's and three stated sigmas, nothing when a horizontal move is adopted; the cases on record
 *     (the simulator's operator's height 8 cm too high, LCK400IND, the largest healthy proof);
 *   - a station's own coordinate over the bar: reported, its verdict untouched;
 *   - the operator's coordinate over the bar: refused, no retry however long it waits, and refused again without the
 *     operator's word; the refusal crosses a warm resume;
 *   - the same coordinate confirmed: taken, proven once more, the difference then reported only; a confirmation of
 *     another coordinate, or with none refused, is refused itself; the command's line;
 *   - the extension: only for a proof failing on its up sigma alone; once; the return's step ends it at the limit
 *     without the key and at the extended limit with it.
 *
 * Suite names StationReturnChecksKey, StationReturnUpCheck and StationProofExtension are owned solely by this file.
 */

#include <gtest/gtest.h>
#include <fmt/format.h>
#include <nlohmann/json.hpp>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "config/StationReturnConfig.hpp"
#include "logging/LogManager.hpp"
#include "math/Coordinates.hpp"
#include "math/TimeUtils.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/driver/SetupResult.hpp"
#include "network/qc/StationCommands.hpp"
#include "network/qc/StationReturn.hpp"
#include "network/qc/StationReturnChecks.hpp"
#include "network/qc/StationWayBack.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "network/state/StationMemory.hpp"
#include "rinex/MultiRinexSync.hpp"

#include "../support/NetworkTestRun.hpp"
#include "../support/ReferenceWithoutStationKeys.hpp"
#include "../support/TestTempDir.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

using S = net::StationVerdictState;
using F = net::StationVerdictFinal;
using R = StationUserRule;

constexpr double kWeekS = 604800.0;
constexpr double kNow = 2444.0 * kWeekS + 261060.0;
const Eigen::Vector3d kHeld(4000000.0, 1000000.0, 4850000.0);   // on the ground
const Eigen::Vector3d kSigma(0.0020, 0.0023, 0.0100);           // a settled station-user's
const Eigen::Vector3d kUp7(0.0001, 0.0013, -0.0722);            // the operator's height 8 cm too high, as it was read
constexpr double kBar = 0.050;                                  // network.station_verdict_up_bar_m's default

/// Load the simulator's reference file with @p edit applied; a refusal returns false.
bool loadRefWith(const std::function<void(nlohmann::json&)>& edit, GnssConfig& cfg, const std::string& tag) {
    const fs::path src = fs::path(GNSS_PROJECT_ROOT) / "config" / "golden" / "golden_sim_refound.json";
    std::ifstream in(src);
    nlohmann::json j = nlohmann::json::parse(in, nullptr, true, /*ignore_comments=*/true);
    gnss_test::withoutStationKeys(j);   // the cases write the state of the station keys themselves
    edit(j);
    const fs::path p = gnss_test::tempDir() / ("gnss_src_" + tag + ".json");
    { std::ofstream out(p); out << j.dump(2); }
    LogManager log;
    bool ok = false;
    try { ok = cfg.loadFromJson(p, log); } catch (const std::exception&) { ok = false; }
    std::error_code ec;
    fs::remove(p, ec);
    return ok;
}

/// The verdict and its return.
void armReturn(nlohmann::json& j) {
    j["network"]["station_verdict"] = true;
    j["network"]["station_verdict_return"] = true;
}

SyncedEpoch epochAt(double gps_s) {
    SyncedEpoch se;
    se.time.week = static_cast<int>(std::floor(gps_s / kWeekS));
    se.time.tow = gps_s - se.time.week * kWeekS;
    return se;
}

/// A run of one station, AAAA, out since @p out_s, with the up check, the way back and a command file.
struct CheckRun {
    fs::path file;
    GnssConfig cfg;
    bool ok{false};
    std::unique_ptr<NetworkTestRun> fx;

    explicit CheckRun(const std::string& tag) {
        file = gnss_test::tempDir() / ("gnss_src_" + tag + ".txt");
        std::error_code ec;
        fs::remove(file, ec);
        ok = loadRefWith([&](nlohmann::json& j) {
            armReturn(j);
            j["network"]["station_verdict_retry"] = true;
            j["network"]["station_verdict_commands"] = file.generic_string();
            j["network"]["station_verdict_up_check"] = true;
        }, cfg, tag);
        if (!ok) return;
        fx = std::make_unique<NetworkTestRun>(cfg);
        fx->setup().stations.emplace_back();
        NetStation& s = fx->setup().stations.back();
        s.name = "AAAA";
        s.ecef = kHeld;
        s.pstate.position = kHeld;
        rec().state = S::Out;
        rec().out_s = kNow - 7200.0;
        rec().out_edges = 1;
    }
    net::StationVerdictRecord& rec() {
        return net::put(fx->ctx().entities.stations, StationId{0}, &net::StationState::verdict);
    }
    /// The up check of a proof settled at @p offset; true when the coordinate is refused.
    bool check(const Eigen::Vector3d& offset, double t) {
        StationUser u;
        u.held_arp = kHeld;
        u.proof.settled = true;
        u.proof.at.offset_enu = offset;
        u.proof.at.sigma_enu = kSigma;
        const SyncedEpoch se = epochAt(t);
        const StationReturnCheckSinks sinks{fx->ctx().counters, fx->ctx().counters.sv_report, fx->run().traces, se.time,
                                            true};
        return stationReturnUpCheck(sinks, "AAAA", u, fx->ctx().knobs.station_up_bar_m, 3, rec());
    }
    /// The commands' and the way back's steps at @p t, after the file holds @p text.
    void command(const std::string& text, double t) {
        { std::ofstream out(file, std::ios::binary); out << text; }
        const SyncedEpoch se = epochAt(t);
        NetworkEpoch ep(se);
        networkStationCommands(fx->run(), ep);
        networkStationWayBackOpen(fx->run(), ep, {});
        networkStationWayBackClose(fx->run(), ep);
    }
    const StationReturnCheckCounters& counters() const { return fx->ctx().counters; }
    const std::vector<std::string>& report() const { return fx->ctx().counters.sv_report; }
    ~CheckRun() {
        std::error_code ec;
        fs::remove(file, ec);
    }
};

/// A still station-user's proof after @p n epochs at the stated sigmas @p sig, its offset drifting @p drift_m an epoch.
StationUserProof proofAfter(int n, const Eigen::Vector3d& sig, double drift_m = 0.0) {
    StationUserProof p;
    for (int k = 0; k < n; ++k) {
        StationUserEpoch e;
        e.offset_enu = Eigen::Vector3d(k * drift_m, 0.0, 0.0);
        e.sigma_enu = sig;
        e.held = true;
        stationUserProofStep(p, e);
    }
    return p;
}

}  // namespace

TEST(StationReturnChecksKey, OffByDefaultRefusedWithoutTheReturnAndForValuesOutOfRange) {
    GnssConfig off;
    ASSERT_TRUE(loadRefWith([](nlohmann::json&) {}, off, "off"));
    ASSERT_NE(off.getNetworkConfig().station_return, nullptr);
    EXPECT_FALSE(off.getNetworkConfig().station_return->armed());
    EXPECT_FALSE(off.getNetworkConfig().station_return->up_check);
    EXPECT_EQ(off.getNetworkConfig().station_return->extend_s, 0.0);
    EXPECT_EQ(off.getNetworkConfig().station_return->up_bar_m, kBar);
    GnssConfig on;
    ASSERT_TRUE(loadRefWith([](nlohmann::json& j) {
        armReturn(j);
        j["network"]["station_verdict_up_check"] = true;
        j["network"]["station_verdict_up_bar_m"] = 0.08;
        j["network"]["station_verdict_extend_s"] = 3600.0;
    }, on, "on"));
    EXPECT_TRUE(on.getNetworkConfig().station_return->up_check);
    EXPECT_EQ(on.getNetworkConfig().station_return->up_bar_m, 0.08);
    EXPECT_EQ(on.getNetworkConfig().station_return->extend_s, 3600.0);
    EXPECT_EQ(NetworkTestRun(on).ctx().knobs.station_up_bar_m, 0.08);
    GnssConfig bad;
    EXPECT_FALSE(loadRefWith([](nlohmann::json& j) { j["network"]["station_verdict_up_check"] = true; }, bad, "up_alone"));
    EXPECT_FALSE(loadRefWith([](nlohmann::json& j) { j["network"]["station_verdict_extend_s"] = 3600.0; }, bad, "ext_alone"));
    EXPECT_FALSE(loadRefWith([](nlohmann::json& j) {
        armReturn(j);
        j["network"]["station_verdict_extend_s"] = -30.0;
    }, bad, "negative"));
    EXPECT_FALSE(loadRefWith([](nlohmann::json& j) {
        armReturn(j);
        j["network"]["station_verdict_up_check"] = true;
        j["network"]["station_verdict_up_bar_m"] = 0.0;
    }, bad, "no_bar"));
}

TEST(StationReturnUpCheck, TheBarIsTheKeysAndThreeSigmasWithoutAHorizontalMove) {
    const auto up = [](double u) { return Eigen::Vector3d(0.0, 0.0, u); };
    EXPECT_FALSE(stationReturnUpContradicted(up(0.049), kSigma, kBar));
    EXPECT_TRUE(stationReturnUpContradicted(up(0.051), kSigma, kBar));
    EXPECT_TRUE(stationReturnUpContradicted(up(-0.051), kSigma, kBar));
    EXPECT_FALSE(stationReturnUpContradicted(up(0.055), Eigen::Vector3d(0.002, 0.002, 0.020), kBar)) << "within three sigmas";
    EXPECT_FALSE(stationReturnUpContradicted(Eigen::Vector3d(0.20, 0.0, 0.09), kSigma, kBar)) << "a move, adopted whole";
    EXPECT_FALSE(stationReturnUpContradicted(up(0.051), kSigma, 0.06)) << "another bar";
    // The cases on record.
    EXPECT_TRUE(stationReturnUpContradicted(kUp7, kSigma, kBar));
    EXPECT_TRUE(stationReturnUpContradicted(Eigen::Vector3d(0.0032, -0.0040, -0.0897), kSigma, kBar)) << "LCK400IND, day 155";
    EXPECT_FALSE(stationReturnUpContradicted(up(-0.0380), Eigen::Vector3d(0.002, 0.002, 0.0087), kBar)) << "the largest healthy proof";
}

TEST(StationReturnUpCheck, AStationsOwnCoordinateIsReportedAndItsReturnUntouched) {
    CheckRun r("own");
    ASSERT_TRUE(r.ok);
    EXPECT_FALSE(r.check(Eigen::Vector3d(0.0, 0.0, 0.03), kNow));
    EXPECT_EQ(r.counters().rc_up_read, 1);
    EXPECT_EQ(r.counters().rc_up_reported, 0);
    EXPECT_FALSE(r.check(kUp7, kNow)) << "the station returns";
    EXPECT_EQ(r.counters().rc_up_reported, 1);
    EXPECT_EQ(r.counters().rc_operator_refused, 0);
    EXPECT_EQ(r.rec().final_out, F::None);
    ASSERT_EQ(r.report().size(), 1u);
    const double h = Coordinates::ecefToLlh(kHeld).h_m;
    EXPECT_NE(r.report()[0].find(fmt::format("held height {:.4f} m, proven height {:.4f} m", h, h - 0.0722)),
              std::string::npos) << r.report()[0];
    EXPECT_NE(r.report()[0].find("3 station(s) out"), std::string::npos) << r.report()[0];
    EXPECT_FALSE(r.check(Eigen::Vector3d(0.20, 0.0, 0.09), kNow));
    EXPECT_EQ(r.counters().rc_up_read, 2) << "a horizontal move is not this check's";
}

TEST(StationReturnUpCheck, TheOperatorsCoordinateIsRefusedUntilTheOperatorsNextCommand) {
    CheckRun r("operator");
    ASSERT_TRUE(r.ok);
    r.rec().final_out = F::Unstable;
    const std::string first = "1,return,AAAA,4000000.0,1000000.0,4850000.0\n";
    r.command(first, kNow);
    ASSERT_TRUE(r.rec().way.operator_check);
    ASSERT_EQ(r.rec().final_out, F::None);
    EXPECT_TRUE(r.check(kUp7, kNow + 6000.0));
    EXPECT_EQ(r.counters().rc_operator_refused, 1);
    EXPECT_EQ(r.counters().rc_up_reported, 0);
    EXPECT_EQ(r.rec().state, S::Out);
    EXPECT_EQ(r.rec().final_out, F::OperatorRefused);
    EXPECT_STREQ(stationVerdictFinalText(r.rec().final_out), "operator_refused");
    ASSERT_EQ(r.report().size(), 1u);
    for (const char* part : {"held height", "proven height", "over 0.05 m", "3 station(s) out", "one of the two", "confirmed"})
        EXPECT_NE(r.report()[0].find(part), std::string::npos) << part << ": " << r.report()[0];
    // No retry, however long it waits.
    r.command(first, kNow + 6000.0);
    r.command(first, kNow + 30.0 * 86400.0);
    EXPECT_EQ(r.rec().final_out, F::OperatorRefused);
    EXPECT_LT(r.rec().way.next_retry_s, 0.0);
    EXPECT_EQ(r.fx->ctx().counters.wb_finals, 0);
    // A return without a coordinate is not the operator's word on it: proven again, refused again.
    r.command(first + "2,return,AAAA\n", kNow + 30.0 * 86400.0 + 30.0);
    EXPECT_EQ(r.rec().final_out, F::None) << "under proof";
    EXPECT_TRUE(r.check(kUp7, kNow + 30.0 * 86400.0 + 6000.0));
    EXPECT_EQ(r.counters().rc_operator_refused, 2);
    EXPECT_EQ(r.counters().rc_operator_confirmed, 0);
}

TEST(StationReturnUpCheck, ARefusedCoordinateConfirmedByTheOperatorIsTaken) {
    CheckRun r("confirmed");
    ASSERT_TRUE(r.ok);
    r.rec().final_out = F::Unstable;
    std::string file = "1,return,AAAA,4000000.0,1000000.0,4850000.0\n";
    r.command(file, kNow);
    ASSERT_TRUE(r.check(kUp7, kNow + 6000.0));
    // Another coordinate cannot be confirmed: nothing changes.
    file += "2,return,AAAA,4000000.1,1000000.0,4850000.0,confirmed\n";
    r.command(file, kNow + 6030.0);
    EXPECT_EQ(r.fx->ctx().carry.station_commands.n_refused, 1);
    EXPECT_EQ(r.rec().final_out, F::OperatorRefused);
    EXPECT_EQ(r.fx->setup().stations[0].ecef, kHeld);
    // The same one is taken: proven once more, and it returns with the difference reported.
    file += "3,return,AAAA,4000000.0,1000000.0,4850000.0,confirmed\n";
    r.command(file, kNow + 6060.0);
    EXPECT_EQ(r.counters().rc_operator_confirmed, 1);
    EXPECT_EQ(r.rec().final_out, F::None) << "under proof";
    EXPECT_TRUE(r.rec().way.operator_coord);
    EXPECT_FALSE(r.rec().way.operator_check);
    EXPECT_NE(r.report().back().find("CONFIRMED AAAA"), std::string::npos) << r.report().back();
    EXPECT_FALSE(r.check(kUp7, kNow + 12000.0)) << "it returns at the height given";
    EXPECT_EQ(r.counters().rc_operator_refused, 1);
    EXPECT_EQ(r.counters().rc_up_reported, 1);
    // A coordinate given without the word is under test again.
    r.rec().final_out = F::Unstable;
    r.command(file + "4,return,AAAA,4000000.1,1000000.0,4850000.0\n", kNow + 86400.0);
    EXPECT_TRUE(r.rec().way.operator_check);
    EXPECT_TRUE(r.check(kUp7, kNow + 86400.0 + 6000.0));
}

TEST(StationReturnUpCheck, AConfirmationNeedsARefusedCoordinate) {
    CheckRun r("nothing_refused");
    ASSERT_TRUE(r.ok);
    r.rec().final_out = F::Unstable;
    r.command("1,return,AAAA,4000000.0,1000000.0,4850000.0,confirmed\n", kNow);
    EXPECT_EQ(r.fx->ctx().carry.station_commands.n_refused, 1);
    EXPECT_EQ(r.rec().final_out, F::Unstable);
    EXPECT_FALSE(r.rec().way.operator_coord);
    EXPECT_EQ(r.counters().rc_operator_confirmed, 0);
    // The line: the word stands behind a coordinate only, before the time.
    const StationCommandLine l = parseStationCommand("5,return,AAAA,4000000.0,1000000.0,4850000.0,confirmed,at=1478000000");
    ASSERT_TRUE(l.command.has_value()) << l.why;
    EXPECT_TRUE(l.command->confirmed);
    EXPECT_TRUE(l.command->ecef.has_value());
    EXPECT_EQ(l.command->at_s, 1478000000.0);
    EXPECT_FALSE(parseStationCommand("5,return,AAAA,4000000.0,1000000.0,4850000.0").command->confirmed);
    EXPECT_FALSE(parseStationCommand("5,return,AAAA,confirmed").command.has_value());
    EXPECT_FALSE(parseStationCommand("5,return,AAAA,4000000.0,1000000.0,4850000.0,sure").command.has_value());
    EXPECT_FALSE(parseStationCommand("5,out,AAAA,confirmed").command.has_value());
}

TEST(StationReturnUpCheck, AnOperatorsCoordinateWithinTheBarIsNotRefused) {
    CheckRun r("agreed");
    ASSERT_TRUE(r.ok);
    r.rec().way.operator_coord = r.rec().way.operator_check = true;
    EXPECT_FALSE(r.check(Eigen::Vector3d(0.001, 0.0, -0.045), kNow));
    EXPECT_EQ(r.rec().final_out, F::None);
    EXPECT_TRUE(r.rec().way.operator_check) << "the return's step reads it next";
    EXPECT_EQ(r.counters().rc_up_reported + r.counters().rc_operator_refused, 0);
}

TEST(StationReturnUpCheck, TheRefusalCrossesAWarmResume) {
    CheckRun w("writer"), r("reader");
    ASSERT_TRUE(w.ok && r.ok);
    w.rec().way.operator_coord = w.rec().way.operator_check = true;
    ASSERT_TRUE(w.check(kUp7, kNow));
    long long n = 0;
    r.fx->ctx().carry.resume.station_memory = networkStationMemoryWrite(w.fx->run(), n);
    networkStationMemoryRestore(r.fx->run());
    EXPECT_EQ(r.fx->ctx().counters.station_memory_refused_malformed, 0);
    EXPECT_EQ(r.rec().state, S::Out);
    EXPECT_EQ(r.rec().final_out, F::OperatorRefused);
    EXPECT_TRUE(r.rec().way.operator_coord);
    EXPECT_TRUE(r.rec().way.operator_check) << "still under test: only the operator's word takes it";
}

TEST(StationProofExtension, OnlyAProofFailingOnItsUpSigmaAloneQualifies) {
    EXPECT_FALSE(stationProofFailsOnUpSigmaAlone(StationUserProof{})) << "no epoch with a solution";
    EXPECT_TRUE(stationProofFailsOnUpSigmaAlone(proofAfter(120, Eigen::Vector3d(0.002, 0.002, 0.0105))));
    EXPECT_FALSE(stationProofFailsOnUpSigmaAlone(proofAfter(120, Eigen::Vector3d(0.0035, 0.002, 0.0105)))) << "east too";
    EXPECT_FALSE(stationProofFailsOnUpSigmaAlone(proofAfter(120, Eigen::Vector3d(0.0035, 0.002, 0.0090)))) << "east alone";
    EXPECT_FALSE(stationProofFailsOnUpSigmaAlone(proofAfter(120, Eigen::Vector3d(0.002, 0.002, 0.0105), 0.0002)))
        << "drifting: the steady bar";
    EXPECT_FALSE(stationProofFailsOnUpSigmaAlone(proofAfter(40, Eigen::Vector3d(0.002, 0.002, 0.0105)))) << "too short";
    EXPECT_FALSE(stationProofFailsOnUpSigmaAlone(proofAfter(120, Eigen::Vector3d(0.002, 0.002, 0.0095)))) << "settled";
}

TEST(StationProofExtension, TheReturnsStepGivesItOnceAndEndsAtTheExtendedLimit) {
    struct Case { const char* tag; double extend_s; double sigma_e; double end_s; long long extended; };
    for (const Case& k : {Case{"off", 0.0, 0.002, R::kSettleLimitS, 0},
                          Case{"on", 1800.0, 0.002, R::kSettleLimitS + 1800.0, 1},
                          Case{"on_east_too", 1800.0, 0.0035, R::kSettleLimitS, 0}}) {
        SCOPED_TRACE(k.tag);
        GnssConfig cfg;
        ASSERT_TRUE(loadRefWith([&](nlohmann::json& j) {
            armReturn(j);
            j["network"]["station_verdict_extend_s"] = k.extend_s;
        }, cfg, k.tag));
        NetworkTestRun fx(cfg);
        fx.setup().stations.emplace_back();
        fx.setup().stations.back().name = "AAAA";
        net::StationVerdictRecord& rec = net::put(fx.ctx().entities.stations, StationId{0}, &net::StationState::verdict);
        rec.state = S::Out;
        rec.out_s = kNow;
        auto& user = fx.setup().station_users.users[0];
        user = std::make_unique<StationUser>();
        user->start_s = kNow + 30.0;
        user->proof = proofAfter(120, Eigen::Vector3d(k.sigma_e, 0.002, 0.0105));
        const auto step = [&](double t) {
            const SyncedEpoch se = epochAt(t);
            NetworkEpoch ep(se);
            networkStationReturn(fx.run(), ep, {});
        };
        double end = -1.0;
        for (double t = kNow + R::kSettleLimitS - 60.0; t <= kNow + R::kSettleLimitS + 4000.0 && end < 0.0; t += 30.0) {
            step(t);
            if (rec.final_out != F::None) end = t - kNow;
        }
        EXPECT_EQ(rec.final_out, F::Unsettled);
        EXPECT_EQ(end, k.end_s);
        EXPECT_EQ(fx.ctx().counters.rc_extended, k.extended);
        EXPECT_EQ(fx.ctx().counters.sv_unsettled, 1);
        EXPECT_TRUE(fx.setup().station_users.users.empty());
    }
}

TEST(StationProofExtension, TheLimitCountsItFromEitherClock) {
    net::StationVerdictRecord r;
    r.out_s = kNow;
    r.way.proof_s = kNow + 600.0;
    EXPECT_FALSE(stationUserSettleLimitReached(r, kNow + R::kSettleLimitS, false, 1800.0));
    EXPECT_TRUE(stationUserSettleLimitReached(r, kNow + R::kSettleLimitS + 1800.0, false, 1800.0));
    EXPECT_FALSE(stationUserSettleLimitReached(r, kNow + R::kSettleLimitS + 1800.0, true, 1800.0));
    EXPECT_TRUE(stationUserSettleLimitReached(r, kNow + R::kSettleLimitS + 2400.0, true, 1800.0));
}
