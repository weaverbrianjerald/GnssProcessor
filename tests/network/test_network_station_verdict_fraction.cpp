/**
 * @file test_network_station_verdict_fraction.cpp
 * @brief Rule K of the station verdict (network.station_verdict_fraction, network/qc/StationVerdict.hpp).
 *
 * Covered:
 *   - the key: off by default; on with the verdict and its return; refused without the return, and alone;
 *   - one window: the share against the median over the stations with rows (odd and even counts), a station
 *     without rows out of the median, the read rule (six windows of rows before), the bar reached exactly;
 *   - the tally: every row counts, a negative station does not;
 *   - the network fit to be read: the median station with no row refused for fraction and half of its rows held; not
 *     fit while every link waits (a start's first window), nor with a median share over 0;
 *   - the start: while the network is not fit nobody is named, however far a station stands out; the station-windows
 *     and the windows not read are counted, and the first window read is reported once;
 *   - the epochs: a station whose share stands out is not read in its first hour and goes out at the epoch
 *     that closes its seventh window, by the verdict's out edge; a window the network passes whole starts
 *     every station's hour again; named again after a return at its held coordinate, it stays out to the end
 *     (named_again), and after a return with an adoption it goes out for its proof again;
 *   - the station memory: with the key on the verdict line carries the last return's kind and the fingerprint
 *     a token, so a run without the key refuses the section;
 *   - the run-end report: rule K's line with the key on; neither rule K's line nor rule S's with it off.
 */

#include <fmt/format.h>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>
#include <spdlog/sinks/ostream_sink.h>
#include <spdlog/spdlog.h>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/RunGroups.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/driver/SetupResult.hpp"
#include "network/qc/StationReturn.hpp"
#include "network/qc/StationVerdict.hpp"
#include "network/runend/RunEnd.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "network/state/StationMemory.hpp"
#include "rinex/MultiRinexSync.hpp"

#include "../support/NetworkTestRun.hpp"
#include "../support/ReferenceWithoutStationKeys.hpp"
#include "../support/TestTempDir.hpp"

#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

using S = net::StationVerdictState;
using F = net::StationVerdictFinal;
using R = StationVerdictRule;

/// Load the simulator's reference file with @p edit applied; a refusal returns false.
bool loadRefWith(const std::function<void(nlohmann::json&)>& edit, GnssConfig& cfg, const std::string& tag) {
    const fs::path src = fs::path(GNSS_PROJECT_ROOT) / "config" / "golden" / "golden_sim_refound.json";
    std::ifstream in(src);
    nlohmann::json j = nlohmann::json::parse(in, nullptr, true, /*ignore_comments=*/true);
    gnss_test::withoutStationKeys(j);   // the cases write the state of the station keys themselves
    edit(j);
    const fs::path p = gnss_test::tempDir() / ("gnss_svk_" + tag + ".json");
    { std::ofstream out(p); out << j.dump(2); }
    LogManager log;
    bool ok = false;
    try { ok = cfg.loadFromJson(p, log); } catch (const std::exception&) { ok = false; }
    std::error_code ec;
    fs::remove(p, ec);
    return ok;
}

/// The three keys of rule K's posture.
void armK(nlohmann::json& j) {
    j["network"]["station_verdict"] = true;
    j["network"]["station_verdict_return"] = true;
    j["network"]["station_verdict_fraction"] = true;
}

constexpr double kWeek = 2444.0;
constexpr double kTow0 = 261060.0;
constexpr int kEpochsPerWindow = 20;   // 30 s epochs in a window of 600 s

/// A run of five stations with rule K armed, stepped one 30 s epoch at a time.
struct KRun {
    GnssConfig cfg;
    std::unique_ptr<NetworkTestRun> fx;
    int epoch = 0;

    explicit KRun(const std::string& tag, const std::function<void(nlohmann::json&)>& arm = armK) {
        if (!loadRefWith(arm, cfg, tag)) throw std::runtime_error("rule K's posture did not load");
        fx = std::make_unique<NetworkTestRun>(cfg);
        for (const char* name : {"AAAA", "BBBB", "CCCC", "DDDD", "EEEE"}) {
            fx->setup().stations.emplace_back();
            fx->setup().stations.back().name = name;
        }
    }

    /// One epoch: each station in @p in has 10 rows, of them @p fraction_of(station) refused for fraction and the
    /// others held (with @p waiting, none held: every other link waits).
    void step(const std::vector<int>& in, const std::function<int(int)>& fraction_of, bool waiting = false) {
        StationVerdictCounters& c = fx->ctx().counters;
        for (const int s : in)
            for (int k = 0; k < 10; ++k)
                stationVerdictTallyLink(c, s, k < fraction_of(s), !waiting && k >= fraction_of(s));
        SyncedEpoch se;
        se.time.week = static_cast<int>(kWeek);
        se.time.tow = kTow0 + 30.0 * epoch;
        NetworkEpoch ep(se);
        networkStationVerdict(fx->run(), ep);
        ++epoch;
    }

    /// Skip @p n epochs with no call (the network passed them).
    void skip(int n) { epoch += n; }

    const net::StationVerdictRecord& rec(int s) {
        return *net::get(fx->ctx().entities.stations, StationId{s}, &net::StationState::verdict);
    }
};

/// Every station in, DDDD (index 3) at 6 rows of 10 refused for fraction, the others at none.
int ddddStandsOut(int s) { return s == 3 ? 6 : 0; }
/// The same in a network that still converges: the others at 1 row of 10.
int ddddInAConvergingNetwork(int s) { return s == 3 ? 6 : 1; }

}  // namespace

TEST(StationVerdictFractionKey, OffByDefaultOnWithTheReturnRefusedWithoutIt) {
    GnssConfig off;
    ASSERT_TRUE(loadRefWith([](nlohmann::json&) {}, off, "off"));
    EXPECT_FALSE(off.getNetworkConfig().station_verdict_fraction);
    GnssConfig on;
    ASSERT_TRUE(loadRefWith(armK, on, "on"));
    EXPECT_TRUE(on.getNetworkConfig().station_verdict_fraction);
    GnssConfig no_return;
    EXPECT_FALSE(loadRefWith([](nlohmann::json& j) {
        j["network"]["station_verdict"] = true;
        j["network"]["station_verdict_fraction"] = true;
    }, no_return, "no_return"));
    GnssConfig alone;
    EXPECT_FALSE(loadRefWith([](nlohmann::json& j) { j["network"]["station_verdict_fraction"] = true; }, alone, "alone"));
}

TEST(StationVerdictFractionWindowsKey, OneByDefaultTwoWithRuleKRefusedWithoutItOrOutOfRange) {
    GnssConfig off;
    ASSERT_TRUE(loadRefWith([](nlohmann::json&) {}, off, "w_off"));
    EXPECT_EQ(off.getNetworkConfig().station_verdict_fraction_windows, 1);
    GnssConfig two;
    ASSERT_TRUE(loadRefWith([](nlohmann::json& j) {
        armK(j);
        j["network"]["station_verdict_fraction_windows"] = 2;
    }, two, "w_two"));
    EXPECT_EQ(two.getNetworkConfig().station_verdict_fraction_windows, 2);
    GnssConfig no_k;
    EXPECT_FALSE(loadRefWith([](nlohmann::json& j) { j["network"]["station_verdict_fraction_windows"] = 2; }, no_k,
                             "w_no_k"));
    for (const int bad : {0, 7}) {
        GnssConfig c;
        EXPECT_FALSE(loadRefWith([bad](nlohmann::json& j) {
            armK(j);
            j["network"]["station_verdict_fraction_windows"] = bad;
        }, c, "w_bad" + std::to_string(bad))) << bad;
    }
}

TEST(StationVerdictFractionWindow, TheShareLessTheMedianReadAfterSixWindowsNamedAtTheBar) {
    // Shares 0.1, 0.1, 0.4, 0.2, (none): the median of four is 0.15; station 2 at 0.25 is under the bar.
    std::vector<StationFractionReading> r =
        stationVerdictFractionWindow({10, 10, 10, 10, 0}, {1, 1, 4, 2, 0}, {6, 6, 6, 6, 6}, true);
    ASSERT_EQ(r.size(), 5u);
    EXPECT_FALSE(r[4].present);
    EXPECT_FALSE(r[4].read);
    EXPECT_DOUBLE_EQ(r[2].share, 0.4);
    EXPECT_DOUBLE_EQ(r[2].signal, 0.4 - 0.15);
    EXPECT_FALSE(r[2].named);
    // Odd count: shares 0.1, 0.1, 0.4: median 0.1, station 2 exactly at the bar is named.
    r = stationVerdictFractionWindow({10, 10, 10}, {1, 1, 4}, {6, 6, 6}, true);
    EXPECT_DOUBLE_EQ(r[2].signal, 0.4 - 0.1);
    EXPECT_TRUE(r[2].read);
    EXPECT_TRUE(r[2].named);
    // The same in its sixth window of rows (five before) is not read.
    r = stationVerdictFractionWindow({10, 10, 10}, {1, 1, 4}, {6, 6, 5}, true);
    EXPECT_TRUE(r[2].present);
    EXPECT_FALSE(r[2].read);
    EXPECT_FALSE(r[2].named);
    // Nor is anybody before the network was fit to be read.
    r = stationVerdictFractionWindow({10, 10, 10}, {1, 1, 4}, {6, 6, 6}, false);
    EXPECT_DOUBLE_EQ(r[2].signal, 0.4 - 0.1);
    for (const StationFractionReading& one : r) {
        EXPECT_TRUE(one.present);
        EXPECT_FALSE(one.read);
        EXPECT_FALSE(one.named);
    }
}

TEST(StationVerdictNetworkFitWindow, TheMedianStationWithNoRowRefusedForFractionAndHalfOfItsRowsHeld) {
    // Three stations of five with no row refused for fraction and 5 to 9 of 10 held; one without rows is not counted.
    StationNetworkFit f = stationVerdictNetworkFit({10, 10, 10, 10, 10, 0}, {0, 0, 0, 3, 6, 0}, {9, 7, 5, 5, 2, 0});
    EXPECT_DOUBLE_EQ(f.share, 0.0);
    EXPECT_DOUBLE_EQ(f.held, 0.5);
    EXPECT_TRUE(f.fit) << "exactly half";
    // Every link waits, as in a start's first window: nothing is refused for fraction, nothing is held.
    f = stationVerdictNetworkFit({10, 10, 10}, {0, 0, 0}, {0, 0, 2});
    EXPECT_DOUBLE_EQ(f.share, 0.0);
    EXPECT_FALSE(f.fit);
    // Converging: the median station still has a row refused for fraction, though most are held.
    f = stationVerdictNetworkFit({10, 10, 10}, {0, 1, 3}, {10, 9, 7});
    EXPECT_DOUBLE_EQ(f.share, 0.1);
    EXPECT_FALSE(f.fit);
    EXPECT_FALSE(stationVerdictNetworkFit({0, 0}, {0, 0}, {0, 0}).fit) << "no rows";
}

TEST(StationVerdictFractionTally, EveryRowCountsANegativeStationDoesNot) {
    StationVerdictCounters c;
    stationVerdictTallyLink(c, 2, true, false);
    stationVerdictTallyLink(c, 2, false, true);
    stationVerdictTallyLink(c, 2, false, false);
    stationVerdictTallyLink(c, 0, true, false);
    stationVerdictTallyLink(c, -1, true, false);
    ASSERT_EQ(c.sv_k_epoch_rows.size(), 3u);
    EXPECT_EQ(c.sv_k_epoch_rows[2], 3);
    EXPECT_EQ(c.sv_k_epoch_fraction[2], 1);
    ASSERT_EQ(c.sv_k_epoch_held.size(), 3u);
    EXPECT_EQ(c.sv_k_epoch_held[2], 1);
    EXPECT_EQ(c.sv_k_epoch_held[0], 0);
    EXPECT_EQ(c.sv_k_epoch_rows[0], 1);
    EXPECT_EQ(c.sv_k_epoch_rows[1], 0);
}

TEST(StationVerdictFractionEpochs, AStationStandingOutGoesOutAtTheCloseOfItsSeventhWindow) {
    KRun k("epochs");
    const std::vector<int> all = {0, 1, 2, 3, 4};
    // Windows 0 to 6 and the first epoch of window 7, which closes window 6: the station's seventh.
    for (int e = 0; e < 7 * kEpochsPerWindow; ++e) {
        k.step(all, ddddStandsOut);
        ASSERT_EQ(k.rec(3).state, S::In) << "epoch " << e;
    }
    k.step(all, ddddStandsOut);
    const StationVerdictCounters& c = k.fx->ctx().counters;
    EXPECT_EQ(k.rec(3).state, S::Out);
    EXPECT_EQ(k.rec(3).out_edges, 1);
    EXPECT_EQ(k.rec(3).out_s, kWeek * 604800.0 + kTow0 + 30.0 * 7 * kEpochsPerWindow);
    EXPECT_EQ(k.rec(3).final_out, F::None);   // under proof
    EXPECT_EQ(c.sv_k_out, 1);
    EXPECT_EQ(c.sv_windows, 7);
    EXPECT_EQ(c.sv_k_not_read, 5 * 6);
    EXPECT_EQ(c.sv_k_read, 5);
    EXPECT_EQ(c.sv_k_not_fit, 0) << "the network was fit from its first window";
    EXPECT_EQ(c.sv_k_blind_windows, 6);
    EXPECT_EQ(c.sv_k_begins, 1);
    EXPECT_DOUBLE_EQ(k.rec(3).k_max_signal, 0.6);
    for (const int s : {0, 1, 2, 4}) EXPECT_EQ(k.rec(s).state, S::In) << s;
    ASSERT_FALSE(c.sv_report.empty());
    EXPECT_NE(c.sv_report.back().find("OUT DDDD"), std::string::npos) << c.sv_report.back();
    EXPECT_NE(c.sv_report.back().find("rule K: share 0.6000"), std::string::npos) << c.sv_report.back();
}

TEST(StationVerdictFractionWindowsEpochs, WithTwoWindowsAStationStandingOutGoesOutOneWindowLater) {
    KRun k("w2", [](nlohmann::json& j) {
        armK(j);
        j["network"]["station_verdict_fraction_windows"] = 2;
    });
    const std::vector<int> all = {0, 1, 2, 3, 4};
    // Its first read window (window 6) is over the bar: counted, not named; window 7 is the second.
    for (int e = 0; e < 8 * kEpochsPerWindow; ++e) {
        k.step(all, ddddStandsOut);
        ASSERT_EQ(k.rec(3).state, S::In) << "epoch " << e;
    }
    EXPECT_EQ(k.rec(3).k_over, 1);
    k.step(all, ddddStandsOut);
    EXPECT_EQ(k.rec(3).state, S::Out);
    EXPECT_EQ(k.rec(3).out_s, kWeek * 604800.0 + kTow0 + 30.0 * 8 * kEpochsPerWindow);
    EXPECT_EQ(k.rec(3).k_over, 0);
    const StationVerdictCounters& c = k.fx->ctx().counters;
    EXPECT_EQ(c.sv_k_out, 1);
    EXPECT_NE(c.sv_report.back().find("its window 2 in a row at or over"), std::string::npos) << c.sv_report.back();
}

TEST(StationVerdictFractionWindowsEpochs, WithTwoWindowsOneOverAndOneUnderNamesNobody) {
    KRun k("w2_under", [](nlohmann::json& j) {
        armK(j);
        j["network"]["station_verdict_fraction_windows"] = 2;
    });
    const std::vector<int> all = {0, 1, 2, 3, 4};
    // Over in its first read window (6), under in 7, over in 8: never two in a row.
    for (int win = 0; win < 9; ++win)
        for (int e = 0; e < kEpochsPerWindow; ++e)
            k.step(all, [win](int s) { return s == 3 ? (win == 7 ? 1 : 6) : 0; });
    k.step(all, ddddStandsOut);   // closes window 8: the first over again
    EXPECT_EQ(k.rec(3).state, S::In);
    EXPECT_EQ(k.rec(3).k_over, 1);
    EXPECT_EQ(k.fx->ctx().counters.sv_k_out, 0);
}

TEST(StationVerdictFractionStart, NobodyIsNamedUntilTheNetworkIsFitHoweverFarAStationStandsOut) {
    KRun k("start");
    const std::vector<int> all = {0, 1, 2, 3, 4};
    const StationVerdictCounters& c = k.fx->ctx().counters;
    // The first window: every link waits, the median share is 0 and nothing is held: not fit.
    for (int e = 0; e < kEpochsPerWindow; ++e) k.step(all, [](int) { return 0; }, /*waiting=*/true);
    // Windows 1 to 9: DDDD stands 0.5 over a median of 0.1.  Past its first six windows from window 6, and not read.
    for (int e = 0; e < 9 * kEpochsPerWindow; ++e) {
        k.step(all, ddddInAConvergingNetwork);
        ASSERT_EQ(k.rec(3).state, S::In) << "epoch " << e;
    }
    // Window 10 is the first fit one; it is not read itself.
    for (int e = 0; e < kEpochsPerWindow; ++e) k.step(all, ddddStandsOut);
    EXPECT_EQ(c.sv_k_read, 0);
    EXPECT_EQ(c.sv_k_begins, 0);
    // Then the windows the rule waits for, and the first read one, closed by the epoch after it.
    for (int e = 0; e < R::kFitWindowsBefore * kEpochsPerWindow; ++e) {
        k.step(all, ddddStandsOut);
        ASSERT_EQ(k.rec(3).state, S::In) << "epoch " << e << " after the fit window";
    }
    k.step(all, ddddStandsOut);
    EXPECT_EQ(k.rec(3).state, S::Out);
    const int first_read = 10 + R::kFitWindowsBefore;
    EXPECT_EQ(k.rec(3).out_s, kWeek * 604800.0 + kTow0 + 600.0 * (first_read + 1));
    EXPECT_EQ(c.sv_k_begins, 1);
    EXPECT_EQ(c.sv_k_blind_windows, first_read);
    EXPECT_EQ(c.sv_k_not_read, 5 * first_read);
    EXPECT_EQ(c.sv_k_not_fit, 5 * (first_read - R::kFractionFirstWindows)) << "past its first six, the network not fit";
    ASSERT_GE(c.sv_report.size(), 2u);
    const std::string& began = c.sv_report[c.sv_report.size() - 2];
    EXPECT_NE(began.find(fmt::format("RULE K READS from the window at tow {:.1f} (5 station(s)), {} min after the start "
                                     "at tow 261060.0; the network fit from the window at tow {:.1f}",
                                     kTow0 + 600.0 * first_read, 10 * first_read, kTow0 + 6000.0)), std::string::npos)
        << began;
}

TEST(StationVerdictFractionStart, ANetworkThatNeverIsFitIsNeverRead) {
    KRun k("never");
    const std::vector<int> all = {0, 1, 2, 3, 4};
    for (int e = 0; e <= 15 * kEpochsPerWindow; ++e) k.step(all, ddddInAConvergingNetwork);
    const StationVerdictCounters& c = k.fx->ctx().counters;
    EXPECT_EQ(k.rec(3).state, S::In);
    EXPECT_EQ(c.sv_k_read, 0);
    EXPECT_EQ(c.sv_k_begins, 0);
    EXPECT_EQ(c.sv_k_blind_windows, 15);
    EXPECT_EQ(c.sv_k_not_read, 5 * 15);
    EXPECT_EQ(c.sv_k_not_fit, 5 * (15 - R::kFractionFirstWindows));
}

TEST(StationVerdictFractionEpochs, AWindowTheNetworkPassesWholeStartsEveryHourAgain) {
    KRun k("passed");
    const std::vector<int> all = {0, 1, 2, 3, 4};
    for (int e = 0; e < 5 * kEpochsPerWindow; ++e) k.step(all, ddddStandsOut);   // windows 0 to 4
    k.skip(2 * kEpochsPerWindow);                                                  // windows 5 and 6: no epoch
    for (int e = 0; e < 6 * kEpochsPerWindow + 1; ++e) k.step(all, ddddStandsOut); // windows 7 to 12, then 13's first
    EXPECT_EQ(k.rec(3).state, S::In) << "its seventh window of rows in a row has not closed";
    for (int e = 0; e < kEpochsPerWindow; ++e) k.step(all, ddddStandsOut);         // window 13 closes at 14's first
    EXPECT_EQ(k.rec(3).state, S::Out);
}

TEST(StationVerdictFractionEpochs, NamedAgainAfterAReturnAtTheHeldCoordinateItStaysOut) {
    KRun k("repeat");
    const std::vector<int> all = {0, 1, 2, 3, 4};
    for (int e = 0; e <= 7 * kEpochsPerWindow; ++e) k.step(all, ddddStandsOut);
    ASSERT_EQ(k.rec(3).state, S::Out);
    // Out: no rows for three windows, then the return at its held coordinate.
    const std::vector<int> four = {0, 1, 2, 4};
    for (int e = 0; e < 3 * kEpochsPerWindow; ++e) k.step(four, ddddStandsOut);
    net::StationVerdictRecord& r = net::put(k.fx->ctx().entities.stations, StationId{3}, &net::StationState::verdict);
    stationVerdictReturned(r, kWeek * 604800.0 + kTow0 + 30.0 * k.epoch);
    r.returned_held = true;
    // Back with the same share: its first hour (six windows of rows) is not read, then it is named again at the
    // close of its seventh.
    const double back_s = kWeek * 604800.0 + kTow0 + 30.0 * k.epoch;
    for (int e = 0; e < 6 * kEpochsPerWindow; ++e) {
        k.step(all, ddddStandsOut);
        ASSERT_EQ(k.rec(3).state, S::In) << "epoch " << e << " after the return";
    }
    for (int e = 0; e < 2 * kEpochsPerWindow && k.rec(3).state == S::In; ++e) k.step(all, ddddStandsOut);
    EXPECT_EQ(k.rec(3).state, S::Out);
    EXPECT_GE(k.rec(3).out_s - back_s, 3600.0);
    EXPECT_EQ(k.rec(3).out_edges, 2);
    EXPECT_EQ(k.rec(3).final_out, F::NamedAgain);
    EXPECT_EQ(k.fx->ctx().counters.sv_named_again, 1);
    EXPECT_EQ(k.fx->ctx().counters.sv_k_out, 2);
}

TEST(StationVerdictFractionEpochs, NamedAgainAfterAnAdoptionItGoesOutForItsProof) {
    KRun k("adopted");
    const std::vector<int> all = {0, 1, 2, 3, 4};
    for (int e = 0; e <= 7 * kEpochsPerWindow; ++e) k.step(all, ddddStandsOut);
    ASSERT_EQ(k.rec(3).state, S::Out);
    net::StationVerdictRecord& r = net::put(k.fx->ctx().entities.stations, StationId{3}, &net::StationState::verdict);
    stationVerdictReturned(r, kWeek * 604800.0 + kTow0 + 30.0 * k.epoch);
    r.returned_held = false;   // the return was an adoption
    r.adoptions = 1;
    for (int e = 0; e < 8 * kEpochsPerWindow && k.rec(3).state == S::In; ++e) k.step(all, ddddStandsOut);
    EXPECT_EQ(k.rec(3).state, S::Out);
    EXPECT_EQ(k.rec(3).final_out, F::None);
    EXPECT_EQ(k.fx->ctx().counters.sv_named_again, 0);
}

TEST(StationVerdictFractionSnapshot, TheLastReturnsKindRoundTripsAndARunWithoutTheKeyRefusesIt) {
    GnssConfig cfg;
    ASSERT_TRUE(loadRefWith(armK, cfg, "snap"));
    NetworkTestRun writer(cfg);
    for (const char* name : {"AAAA", "BBBB"}) {
        writer.setup().stations.emplace_back();
        writer.setup().stations.back().name = name;
    }
    net::StationVerdictRecord r;
    r.out_edges = 2;
    r.state = S::Out;
    r.final_out = F::NamedAgain;
    r.returned_held = true;
    r.returned_s = 604800.0 * kWeek + 270000.0;
    net::put(writer.ctx().entities.stations, StationId{1}, &net::StationState::verdict) = r;
    long long n = 0;
    const std::string text = networkStationMemoryWrite(writer.run(), n);

    NetworkTestRun leg(cfg);
    for (const char* name : {"AAAA", "BBBB"}) {
        leg.setup().stations.emplace_back();
        leg.setup().stations.back().name = name;
    }
    leg.ctx().carry.resume.station_memory = text;
    networkStationMemoryRestore(leg.run());
    EXPECT_EQ(leg.ctx().counters.station_memory_refused_malformed, 0);
    const net::StationVerdictRecord* back = net::get(leg.ctx().entities.stations, StationId{1}, &net::StationState::verdict);
    ASSERT_NE(back, nullptr);
    EXPECT_TRUE(back->returned_held);
    EXPECT_EQ(back->final_out, F::NamedAgain);
    EXPECT_EQ(back->state, S::Out);

    GnssConfig no_k;
    ASSERT_TRUE(loadRefWith([](nlohmann::json& j) {
        j["network"]["station_verdict"] = true;
        j["network"]["station_verdict_return"] = true;
    }, no_k, "snap_no_k"));
    EXPECT_NE(networkStationMemorySectionRefusal(text, no_k).find("station_verdict_fraction=1"), std::string::npos)
        << networkStationMemorySectionRefusal(text, no_k);
    EXPECT_TRUE(networkStationMemorySectionRefusal(text, cfg).empty());
}

TEST(StationVerdictFractionRunEnd, ItsLineWithTheKeyAndNoRuleSLineWithout) {
    const auto report = [](const std::function<void(nlohmann::json&)>& edit, const std::string& tag) {
        GnssConfig cfg;
        EXPECT_TRUE(loadRefWith(edit, cfg, tag));
        std::ostringstream text;
        auto log = std::make_shared<spdlog::logger>("svk_" + tag, std::make_shared<spdlog::sinks::ostream_sink_mt>(text));
        log->set_level(spdlog::level::info);
        NetworkTestRun fx(cfg, log);
        fx.setup().stations.emplace_back();
        fx.setup().stations.back().name = "AAAA";
        NetworkRun& run = fx.run();
        const NetworkRunEndInputs inputs{run.engines, run.emit, run.timing, run.closed_loop};
        const NetworkRunEndView view{fx.ctx(), fx.config(), log, fx.traces(), fx.setup(), inputs, /*loop_ms=*/0.0};
        EXPECT_EQ(networkStationVerdictRunEnd(view), 0);
        log->flush();
        return text.str();
    };
    const std::string on = report(armK, "runend_on");
    EXPECT_NE(on.find("Network (station verdict, rule K): ARMED"), std::string::npos) << on;
    EXPECT_NE(on.find("0 window(s) of 600 s closed"), std::string::npos) << on;
    EXPECT_NE(on.find("no station was read in 0 of the 0 window(s) closed (0 minutes); it began to read 0 time(s)"),
              std::string::npos) << on;
    EXPECT_EQ(on.find("rule S"), std::string::npos) << on;
    const std::string off = report([](nlohmann::json& j) {
        j["network"]["station_verdict"] = true;
        j["network"]["station_verdict_return"] = true;
    }, "runend_off");
    EXPECT_EQ(off.find("rule K"), std::string::npos) << off;
    EXPECT_EQ(off.find("rule S"), std::string::npos) << off;
}
