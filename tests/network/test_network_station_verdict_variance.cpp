/**
 * @file test_network_station_verdict_variance.cpp
 * @brief Rule V of the station verdict (network.station_verdict_variance, network/qc/StationVerdict.hpp).
 *
 * Covered:
 *   - the key: off by default; on with the verdict, its return and a post-fit trace; refused without the return,
 *     alone, and without any post-fit trace;
 *   - one window: a reference window is not read; a read window counts only at both bars (phase 4 and code 5); the
 *     second of two such windows in a row names, then the count starts again; a window between them under a bar,
 *     or a window not following the last, starts the count again;
 *   - the epochs: a station whose rows grow eight times noisier, phase and code, goes out at the epoch that closes
 *     its second noisy window, by the verdict's out edge; its open window is dropped while it is out; phase alone
 *     names nobody; named again after a return at its held coordinate, it stays out to the end;
 *   - the adoption: the station's reference starts again;
 *   - the station memory: with the key on, the fingerprint carries its token.
 *
 * Suite names StationVerdictVarianceKey, StationVerdictVarianceWindow, StationVerdictVarianceEpochs and
 * StationVerdictVarianceMemory are owned solely by this file.
 */

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/RunGroups.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/driver/SetupResult.hpp"
#include "network/qc/StationVerdict.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "network/state/StationMemory.hpp"
#include "rinex/MultiRinexSync.hpp"

#include "../support/NetworkTestRun.hpp"
#include "../support/ReferenceWithoutStationKeys.hpp"
#include "../support/TestTempDir.hpp"

#include <algorithm>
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
using R = StationVerdictRule;

/// Load the simulator's reference file with @p edit applied; a refusal returns false.
bool loadRefWith(const std::function<void(nlohmann::json&)>& edit, GnssConfig& cfg, const std::string& tag) {
    const fs::path src = fs::path(GNSS_PROJECT_ROOT) / "config" / "golden" / "golden_sim_refound.json";
    std::ifstream in(src);
    nlohmann::json j = nlohmann::json::parse(in, nullptr, true, /*ignore_comments=*/true);
    gnss_test::withoutStationKeys(j);   // the cases write the state of the station keys themselves
    edit(j);
    const fs::path p = gnss_test::tempDir() / ("gnss_svv_" + tag + ".json");
    { std::ofstream out(p); out << j.dump(2); }
    LogManager log;
    bool ok = false;
    try { ok = cfg.loadFromJson(p, log); } catch (const std::exception&) { ok = false; }
    std::error_code ec;
    fs::remove(p, ec);
    return ok;
}

/// The three keys of rule V's posture (the reference file carries a post-fit trace).
void armV(nlohmann::json& j) {
    j["network"]["station_verdict"] = true;
    j["network"]["station_verdict_return"] = true;
    j["network"]["station_verdict_variance"] = true;
}

constexpr double kWeek = 2444.0;
constexpr double kTow0 = 261060.0;
constexpr double kWindowS = R::kNetVarWindowS;
constexpr double kEpochS = 300.0;   // under the verdict's start guard: a longer step is a network-wide gap, a new start

/// A read window of @p index with the given ratios.
StationNetVarWindow windowOf(int index, double ratio_phase, double ratio_code, bool read = true) {
    StationNetVarWindow w;
    w.window = index;
    w.read = read;
    w.ratio_phase = ratio_phase;
    w.ratio_code = ratio_code;
    return w;
}

/// A run of five stations with rule V armed, stepped by windows of the network variance ratio, an epoch each 300 s:
/// each epoch feeds every station's post-fit rows into its window, as networkPostfitSigma0 does (none of a station out,
/// whose data are withheld), then runs the verdict.
struct VRun {
    GnssConfig cfg;
    std::unique_ptr<NetworkTestRun> fx;
    int window = 0;

    explicit VRun(const std::string& tag) {
        if (!loadRefWith(armV, cfg, tag)) throw std::runtime_error("rule V's posture did not load");
        fx = std::make_unique<NetworkTestRun>(cfg);
        for (const char* name : {"AAAA", "BBBB", "CCCC", "DDDD", "EEEE"}) {
            fx->setup().stations.emplace_back();
            fx->setup().stations.back().name = name;
        }
    }

    double nowS() const { return kWeek * 604800.0 + kTow0 + kWindowS * window; }

    /// One window: at each of its epochs each station in @p in has 10 code and 10 phase rows of w v^2 = 1, times the
    /// factors of @p factor_of(station) (phase, code).  Its first epoch closes the window before it.
    void step(const std::vector<int>& in, const std::function<std::pair<double, double>(int)>& factor_of) {
        StationVerdictCounters& c = fx->ctx().counters;
        const int n = static_cast<int>(fx->setup().stations.size());
        for (double at = 0.0; at < kWindowS; at += kEpochS) {
            for (const int s : in) {
                const net::StationVerdictRecord* r =
                    net::get(fx->ctx().entities.stations, StationId{s}, &net::StationState::verdict);
                if (r != nullptr && r->state == S::Out) continue;
                const auto [fp, fc] = factor_of(s);
                stationVerdictNetVarianceEpoch(c, s, n, nowS() + at, 10.0 * fc, 10, 10.0 * fp, 10);
            }
            SyncedEpoch se;
            se.time.week = static_cast<int>(kWeek);
            se.time.tow = kTow0 + kWindowS * window + at;
            NetworkEpoch ep(se);
            networkStationVerdict(fx->run(), ep);
        }
        ++window;
        EXPECT_EQ(c.sv_restarts, 0) << "no epoch of the fixture is a network-wide gap";
    }

    const net::StationVerdictRecord& rec(int s) {
        return *net::get(fx->ctx().entities.stations, StationId{s}, &net::StationState::verdict);
    }
};

const std::vector<int> kAll = {0, 1, 2, 3, 4};

/// Every station quiet.
std::pair<double, double> quiet(int) { return {1.0, 1.0}; }

}  // namespace

TEST(StationVerdictVarianceKey, OffByDefaultOnWithTheReturnAndAPostFitTraceRefusedWithout) {
    GnssConfig off;
    ASSERT_TRUE(loadRefWith([](nlohmann::json&) {}, off, "off"));
    EXPECT_FALSE(off.getNetworkConfig().station_verdict_variance);
    GnssConfig on;
    ASSERT_TRUE(loadRefWith(armV, on, "on"));
    EXPECT_TRUE(on.getNetworkConfig().station_verdict_variance);
    GnssConfig no_return;
    EXPECT_FALSE(loadRefWith([](nlohmann::json& j) {
        j["network"]["station_verdict"] = true;
        j["network"]["station_verdict_variance"] = true;
    }, no_return, "no_return"));
    GnssConfig alone;
    EXPECT_FALSE(loadRefWith([](nlohmann::json& j) { j["network"]["station_verdict_variance"] = true; }, alone, "alone"));
    GnssConfig no_trace;
    EXPECT_FALSE(loadRefWith([](nlohmann::json& j) {
        armV(j);
        j["network"]["trace_postfit_sigma0"] = false;
        j["network"]["trace_postfit_keyed"] = false;
        j["network"]["trace_postfit_rows"] = false;
    }, no_trace, "no_trace"));
}

TEST(StationVerdictVarianceWindow, TheSecondOfTwoWindowsInARowAtBothBarsNames) {
    net::StationVerdictRecord rec;
    EXPECT_FALSE(stationVerdictVarianceClose(rec, windowOf(3, 9.0, 9.0, /*read=*/false), kTow0).read);
    StationVarianceReading r = stationVerdictVarianceClose(rec, windowOf(4, R::kVarPhaseBar, R::kVarCodeBar), kTow0);
    EXPECT_TRUE(r.read);
    EXPECT_TRUE(r.both);
    EXPECT_EQ(r.over, 1);
    EXPECT_FALSE(r.named);
    EXPECT_DOUBLE_EQ(r.signal, 1.0);
    r = stationVerdictVarianceClose(rec, windowOf(5, 6.0, 7.5), kTow0);
    EXPECT_EQ(r.over, 2);
    EXPECT_TRUE(r.named);
    EXPECT_DOUBLE_EQ(r.signal, 1.5);
    EXPECT_EQ(rec.v_over, 0) << "a naming starts the count again";
    EXPECT_DOUBLE_EQ(rec.v_max_signal, 1.5);
}

TEST(StationVerdictVarianceWindow, OneBarAloneOrAWindowNotFollowingTheLastStartsTheCountAgain) {
    net::StationVerdictRecord rec;
    // The phase alone, however high (CUSV on 2026 day 153: 19.6), never counts.
    EXPECT_FALSE(stationVerdictVarianceClose(rec, windowOf(4, 19.6, 1.2), kTow0).both);
    EXPECT_FALSE(stationVerdictVarianceClose(rec, windowOf(5, 19.6, 4.99), kTow0).both);
    EXPECT_EQ(rec.v_over, 0);
    // At both bars, then under one: the next at both is a first again.
    EXPECT_EQ(stationVerdictVarianceClose(rec, windowOf(6, 5.0, 6.0), kTow0).over, 1);
    EXPECT_EQ(stationVerdictVarianceClose(rec, windowOf(7, 3.99, 6.0), kTow0).over, 0);
    EXPECT_EQ(stationVerdictVarianceClose(rec, windowOf(8, 5.0, 6.0), kTow0).over, 1);
    // A window with no rows between (index 9 never closed): 10 does not follow 8.
    const StationVarianceReading r = stationVerdictVarianceClose(rec, windowOf(10, 5.0, 6.0), kTow0);
    EXPECT_EQ(r.over, 1);
    EXPECT_FALSE(r.named);
}

TEST(StationVerdictVarianceEpochs, AStationEightTimesNoisierGoesOutAtTheCloseOfItsSecondNoisyWindow) {
    VRun v("eight");
    // Windows 0 to 3: every station's reference.  Windows 4 and 5 quiet.  DDDD noisy from window 6.
    for (int k = 0; k < 6; ++k) v.step(kAll, quiet);   // closes windows 0 to 4 (the sixth step closes window 4)
    EXPECT_EQ(v.fx->ctx().counters.sv_v_read, 5) << "window 4 of each of the five stations";
    auto noisy = [](int s) { return s == 3 ? std::make_pair(8.0, 8.0) : std::make_pair(1.0, 1.0); };
    v.step(kAll, noisy);   // its rows open window 6; window 5 (quiet) closes
    EXPECT_EQ(v.rec(3).v_over, 0);
    v.step(kAll, noisy);   // closes window 6, DDDD's first noisy window, and fills window 7
    ASSERT_EQ(v.rec(3).state, S::In);
    EXPECT_EQ(v.rec(3).v_over, 1);
    v.step(kAll, noisy);   // closes window 7: the second in a row
    EXPECT_EQ(v.rec(3).state, S::Out);
    EXPECT_EQ(v.rec(3).out_edges, 1);
    EXPECT_EQ(v.fx->ctx().counters.sv_v_out, 1);
    EXPECT_EQ(v.fx->ctx().counters.sv_v_both, 2);
    for (const int s : {0, 1, 2, 4}) EXPECT_EQ(v.rec(s).state, S::In) << s;
    // Out at the first epoch of window 8: its open window (that epoch's rows, from before the out edge) is dropped.
    EXPECT_EQ(v.rec(3).out_s, kWeek * 604800.0 + kTow0 + 8.0 * kWindowS);
    EXPECT_EQ(v.fx->ctx().counters.sv_nv[3].window, -1);
    EXPECT_EQ(v.fx->ctx().counters.sv_v_dropped, 1);
}

TEST(StationVerdictVarianceEpochs, ThePhaseAloneNamesNobody) {
    VRun v("phase");
    auto phase_only = [](int s) { return s == 3 ? std::make_pair(20.0, 1.0) : std::make_pair(1.0, 1.0); };
    for (int k = 0; k < 5; ++k) v.step(kAll, quiet);
    for (int k = 0; k < 6; ++k) v.step(kAll, phase_only);
    EXPECT_EQ(v.rec(3).state, S::In);
    EXPECT_DOUBLE_EQ(v.fx->ctx().counters.sv_nv[3].max_phase, 20.0) << "read, and far over the phase bar";
    EXPECT_EQ(v.fx->ctx().counters.sv_v_out, 0);
    EXPECT_EQ(v.fx->ctx().counters.sv_v_both, 0);
}

TEST(StationVerdictVarianceEpochs, NamedAgainAfterAReturnAtTheHeldCoordinateItStaysOut) {
    VRun v("again");
    auto noisy = [](int s) { return s == 3 ? std::make_pair(8.0, 8.0) : std::make_pair(1.0, 1.0); };
    for (int k = 0; k < 6; ++k) v.step(kAll, quiet);
    for (int k = 0; k < 3; ++k) v.step(kAll, noisy);   // windows 6 and 7 noisy: out at the close of window 7
    ASSERT_EQ(v.rec(3).state, S::Out);
    const std::vector<int> four = {0, 1, 2, 4};
    v.step(four, quiet);
    net::StationVerdictRecord& r = net::put(v.fx->ctx().entities.stations, StationId{3}, &net::StationState::verdict);
    stationVerdictReturned(r, v.nowS());
    r.returned_held = true;
    // Back, as noisy as before: its windows are read against its own reference again.
    v.step(kAll, noisy);   // its first window back opens (the window before its out edge was dropped)
    v.step(kAll, noisy);   // closes it: the first noisy window back
    ASSERT_EQ(v.rec(3).state, S::In);
    v.step(kAll, noisy);   // closes the second
    EXPECT_EQ(v.rec(3).state, S::Out);
    EXPECT_EQ(v.rec(3).out_edges, 2);
    EXPECT_EQ(v.rec(3).final_out, F::NamedAgain);
    EXPECT_EQ(v.fx->ctx().counters.sv_named_again, 1);
    EXPECT_EQ(v.fx->ctx().counters.sv_v_out, 2);
}

TEST(StationVerdictVarianceEpochs, AnAdoptionStartsTheStationsReferenceAgain) {
    VRun v("adopt");
    for (int k = 0; k < 6; ++k) v.step(kAll, quiet);
    StationVerdictCounters& c = v.fx->ctx().counters;
    ASSERT_EQ(c.sv_nv[3].base_phase.size(), static_cast<std::size_t>(R::kNetVarBaseWindows));
    net::StationVerdictRecord& r = net::put(v.fx->ctx().entities.stations, StationId{3}, &net::StationState::verdict);
    r.v_over = 1;
    r.v_last_window = 4;
    stationVerdictVarianceRestartReference(c, r, 3);
    EXPECT_TRUE(c.sv_nv[3].base_phase.empty());
    EXPECT_TRUE(c.sv_nv[3].base_code.empty());
    EXPECT_EQ(c.sv_nv[3].window, -1);
    EXPECT_EQ(r.v_over, 0);
    EXPECT_EQ(c.sv_v_ref_restarts, 1);
    // Eight times noisier than before the adoption, but its new reference is the noisier station: nothing named.
    auto noisy = [](int s) { return s == 3 ? std::make_pair(8.0, 8.0) : std::make_pair(1.0, 1.0); };
    for (int k = 0; k < 8; ++k) v.step(kAll, noisy);
    EXPECT_GT(c.sv_nv[3].windows_read, 1) << "read against the new reference";
    EXPECT_EQ(v.rec(3).state, S::In);
    EXPECT_EQ(c.sv_v_out, 0);
}

TEST(StationVerdictVarianceMemory, TheFingerprintCarriesTheKeysToken) {
    GnssConfig on;
    ASSERT_TRUE(loadRefWith(armV, on, "mem_on"));
    const std::vector<std::string> t = networkStationMemoryFingerprintTokens(on);
    EXPECT_NE(std::find(t.begin(), t.end(), "station_verdict_variance=1"), t.end());
    GnssConfig off;
    ASSERT_TRUE(loadRefWith([](nlohmann::json& j) {
        j["network"]["station_verdict"] = true;
        j["network"]["station_verdict_return"] = true;
    }, off, "mem_off"));
    const std::vector<std::string> u = networkStationMemoryFingerprintTokens(off);
    EXPECT_EQ(std::find(u.begin(), u.end(), "station_verdict_variance=1"), u.end());
}
