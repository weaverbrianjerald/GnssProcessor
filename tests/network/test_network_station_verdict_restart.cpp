/**
 * @file test_network_station_verdict_restart.cpp
 * @brief A network-wide gap is a start for the station verdict (network/qc/StationVerdict.hpp,
 *        stationVerdictRestartDue, stationVerdictRestart, stationVerdictNetVarianceRestart).
 *
 * Covered:
 *   - the trigger: a gap longer than rule F's start guard (600 s) since the last epoch the verdict read; 600 s itself
 *     and the verdict's first epoch (no previous one, so a warm resume) are not;
 *   - one station: a station not out starts as at the run's first epoch (its guard, a suspect episode cleared, the
 *     counts of rule K, the pull and rule V); a station out is left as it is;
 *   - the epoch: every station not out starts again, a station out stays out, rule K's and the pull's windows start
 *     at the gap's end, the counters; one epoch later, no second start;
 *   - rule K: a station standing out from the gap's end is read only after its first windows of rows counted anew;
 *   - the network variance ratio: its open windows are dropped at the gap's end, its references kept;
 *   - the settle limit: a station-user's limit does not count the gaps since the out edge.
 *
 * Suite names StationVerdictRestartRule, StationVerdictRestartEpochs, StationVerdictRestartVariance and
 * StationVerdictRestartSettle are owned solely by this file.
 */

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "math/TimeUtils.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/RunGroups.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/driver/SetupResult.hpp"
#include "network/qc/StationReturn.hpp"
#include "network/qc/StationVerdict.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "rinex/MultiRinexSync.hpp"

#include "../support/NetworkTestRun.hpp"
#include "../support/ReferenceWithoutStationKeys.hpp"
#include "../support/TestTempDir.hpp"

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
using R = StationVerdictRule;

/// Load the simulator's reference file with @p edit applied; a refusal returns false.
bool loadRefWith(const std::function<void(nlohmann::json&)>& edit, GnssConfig& cfg, const std::string& tag) {
    const fs::path src = fs::path(GNSS_PROJECT_ROOT) / "config" / "golden" / "golden_sim_refound.json";
    std::ifstream in(src);
    nlohmann::json j = nlohmann::json::parse(in, nullptr, true, /*ignore_comments=*/true);
    gnss_test::withoutStationKeys(j);   // the cases write the state of the station keys themselves
    edit(j);
    const fs::path p = gnss_test::tempDir() / ("gnss_svr_" + tag + ".json");
    { std::ofstream out(p); out << j.dump(2); }
    LogManager log;
    bool ok = false;
    try { ok = cfg.loadFromJson(p, log); } catch (const std::exception&) { ok = false; }
    std::error_code ec;
    fs::remove(p, ec);
    return ok;
}

/// The verdict with its return and rule K.
void armK(nlohmann::json& j) {
    j["network"]["station_verdict"] = true;
    j["network"]["station_verdict_return"] = true;
    j["network"]["station_verdict_fraction"] = true;
}

constexpr double kWeek = 2444.0;
constexpr double kTow0 = 261060.0;

double nowOf(double tow) { return TimeUtils::continuousGpsSeconds(GnssTime{static_cast<int>(kWeek), tow}); }

/// Five stations, the verdict stepped at chosen times (the gap is the time since the verdict's last epoch).
struct GapRun {
    GnssConfig cfg;
    std::unique_ptr<NetworkTestRun> fx;

    explicit GapRun(const std::string& tag) {
        if (!loadRefWith(armK, cfg, tag)) throw std::runtime_error("rule K's posture did not load");
        fx = std::make_unique<NetworkTestRun>(cfg);
        for (const char* name : {"AAAA", "BBBB", "CCCC", "DDDD", "EEEE"}) {
            fx->setup().stations.emplace_back();
            fx->setup().stations.back().name = name;
        }
    }

    /// One epoch at @p tow: each station has 10 ring-fix rows, of them @p fraction_of(station) refused for fraction,
    /// the others held.
    void step(double tow, const std::function<int(int)>& fraction_of) {
        StationVerdictCounters& c = fx->ctx().counters;
        for (int s = 0; s < 5; ++s)
            for (int k = 0; k < 10; ++k) stationVerdictTallyLink(c, s, k < fraction_of(s), k >= fraction_of(s));
        SyncedEpoch se;
        se.time.week = static_cast<int>(kWeek);
        se.time.tow = tow;
        NetworkEpoch ep(se);
        ep.clock.pl_now_s = nowOf(tow);
        networkStationVerdict(fx->run(), ep);
    }

    net::StationVerdictRecord& rec(int s) {
        return net::put(fx->ctx().entities.stations, StationId{s}, &net::StationState::verdict);
    }
};

int quiet(int) { return 0; }
int ddddStandsOut(int s) { return s == 3 ? 6 : 0; }
int ddddInAConvergingNetwork(int s) { return s == 3 ? 6 : 1; }

}  // namespace

TEST(StationVerdictRestartRule, AGapLongerThanTheStartGuardIsAStart) {
    StationVerdictCounters c;
    EXPECT_DOUBLE_EQ(stationVerdictGapS(c, nowOf(kTow0)), 0.0) << "the verdict's first epoch, or a warm resume's";
    c.sv_last_s = nowOf(kTow0);
    EXPECT_DOUBLE_EQ(stationVerdictGapS(c, nowOf(kTow0 + 3720.0)), 3720.0);
    EXPECT_FALSE(stationVerdictRestartDue(0.0));
    EXPECT_FALSE(stationVerdictRestartDue(30.0));
    EXPECT_FALSE(stationVerdictRestartDue(R::kStationGuardS));
    EXPECT_TRUE(stationVerdictRestartDue(R::kStationGuardS + 30.0));
    EXPECT_TRUE(stationVerdictRestartDue(3720.0)) << "2026 day 153's gap of 06:14 to 07:16";
}

TEST(StationVerdictRestartRule, AStationNotOutStartsAsAtTheRunsFirstEpochAStationOutIsLeft) {
    net::StationVerdictRecord r;
    r.state = S::Suspect;
    r.first_swept_s = nowOf(kTow0);
    r.calibrated = true;
    r.suspect_since_s = nowOf(kTow0 + 900.0);
    r.last_named_s = nowOf(kTow0 + 1200.0);
    r.chronic_reported = true;
    r.k_rows = 40;
    r.k_fraction = 12;
    r.k_present = 6;
    r.k_over = 1;
    r.p_window_max = 3.0;
    r.p_over = 1;
    r.v_over = 1;
    r.v_last_window = 7;
    EXPECT_TRUE(stationVerdictRestart(r)) << "a suspect station is cleared";
    EXPECT_EQ(r.state, S::In);
    EXPECT_DOUBLE_EQ(r.first_swept_s, -1.0) << "rule F's guard runs anew from its next sweep";
    EXPECT_TRUE(r.calibrated);
    EXPECT_DOUBLE_EQ(r.suspect_since_s, -1.0);
    EXPECT_DOUBLE_EQ(r.last_named_s, -1.0);
    EXPECT_FALSE(r.chronic_reported);
    EXPECT_EQ(r.k_rows, 0);
    EXPECT_EQ(r.k_fraction, 0);
    EXPECT_EQ(r.k_present, 0);
    EXPECT_EQ(r.k_over, 0);
    EXPECT_DOUBLE_EQ(r.p_window_max, -1.0);
    EXPECT_EQ(r.p_over, 0);
    EXPECT_EQ(r.v_over, 0);
    EXPECT_EQ(r.v_last_window, -1);
    net::StationVerdictRecord in;
    in.first_swept_s = nowOf(kTow0);
    EXPECT_FALSE(stationVerdictRestart(in)) << "a station in: started again, nothing cleared";
    EXPECT_DOUBLE_EQ(in.first_swept_s, -1.0);
    net::StationVerdictRecord out;
    out.state = S::Out;
    out.out_s = nowOf(kTow0 + 600.0);
    out.first_swept_s = nowOf(kTow0);
    out.k_present = 6;
    EXPECT_FALSE(stationVerdictRestart(out));
    EXPECT_EQ(out.state, S::Out);
    EXPECT_DOUBLE_EQ(out.out_s, nowOf(kTow0 + 600.0));
    EXPECT_DOUBLE_EQ(out.first_swept_s, nowOf(kTow0)) << "a station out is left as it is";
    EXPECT_EQ(out.k_present, 6);
}

TEST(StationVerdictRestartEpochs, EveryStationNotOutStartsAgainAStationOutStaysOut) {
    GapRun g("epochs");
    for (int k = 0; k < 4; ++k) g.step(kTow0 + 30.0 * k, quiet);
    net::StationVerdictRecord& b = g.rec(1);
    b.state = S::Suspect;
    b.suspect_since_s = nowOf(kTow0 + 60.0);
    net::StationVerdictRecord& c2 = g.rec(2);
    c2.state = S::Out;
    c2.out_s = nowOf(kTow0 + 60.0);
    g.rec(0).k_present = 3;
    StationVerdictCounters& c = g.fx->ctx().counters;
    ASSERT_EQ(c.sv_restarts, 0);
    const double back = kTow0 + 90.0 + 3720.0;   // the network's epochs resume after 3,720 s
    g.step(back, quiet);
    EXPECT_EQ(c.sv_restarts, 1);
    EXPECT_DOUBLE_EQ(c.sv_restart_max_gap_s, 3720.0);
    EXPECT_EQ(c.sv_restart_cleared, 1);
    EXPECT_EQ(c.sv_restart_out_kept, 1);
    EXPECT_EQ(g.rec(1).state, S::In);
    EXPECT_EQ(g.rec(2).state, S::Out);
    EXPECT_DOUBLE_EQ(g.rec(2).out_s, nowOf(kTow0 + 60.0));
    EXPECT_EQ(g.rec(0).k_present, 0);
    EXPECT_DOUBLE_EQ(g.fx->ctx().carry.verdict_windows.t0_s, nowOf(back))
        << "rule K's and the pull's windows start at the gap's end";
    g.step(back + 30.0, quiet);
    EXPECT_EQ(c.sv_restarts, 1) << "one start per gap";
}

TEST(StationVerdictRestartEpochs, RuleKCountsItsFirstWindowsOfRowsAnewFromTheGapsEnd) {
    GapRun g("rule_k");
    // Eight windows of 600 s, one epoch in each: every station's first windows of rows counted.
    double tow = kTow0;
    for (int k = 0; k < 8; ++k, tow += R::kFractionWindowS) g.step(tow, quiet);
    ASSERT_GE(g.rec(3).k_present, R::kFractionFirstWindows);
    // A gap of 900 s since the last epoch: longer than the guard, though it passes no whole window of rule K (without
    // the start, DDDD would be read at the next close).  Then DDDD stands out at every epoch.
    tow += 900.0 - R::kFractionWindowS;
    // The epoch at the gap's end opens the first window after it; the next six close its first six windows of rows,
    // not read.
    for (int k = 0; k <= R::kFractionFirstWindows; ++k, tow += R::kFractionWindowS) {
        g.step(tow, ddddStandsOut);
        EXPECT_EQ(g.rec(3).state, S::In) << "not read in its first windows of rows after the gap: epoch " << k;
    }
    g.step(tow, ddddStandsOut);   // closes the seventh, the first read (one window in a row names it)
    EXPECT_EQ(g.rec(3).state, S::Out);
    EXPECT_EQ(g.fx->ctx().counters.sv_restarts, 1);
}

TEST(StationVerdictRestartEpochs, AfterAGapRuleKWaitsForTheNetworkToBeFitAgainByTheSameRule) {
    GapRun g("rule_k_fit");
    const StationVerdictCounters& c = g.fx->ctx().counters;
    double tow = kTow0;
    for (int k = 0; k < 8; ++k, tow += R::kFractionWindowS) g.step(tow, quiet);
    ASSERT_EQ(c.sv_k_begins, 1) << "the run's own start";
    tow += 900.0 - R::kFractionWindowS;   // the gap: a start
    // Ten windows of a converging network: DDDD stands out in each and is not named, its first six windows long past.
    for (int k = 0; k < 10; ++k, tow += R::kFractionWindowS) {
        g.step(tow, ddddInAConvergingNetwork);
        ASSERT_EQ(g.rec(3).state, S::In) << "window " << k << " after the gap";
    }
    EXPECT_EQ(c.sv_restarts, 1);
    EXPECT_EQ(g.fx->ctx().carry.verdict_windows.k_fit, -1);
    // The first fit window (10), those the rule waits for, then the first read one and the epoch that closes it.
    for (int k = 0; k <= R::kFitWindowsBefore; ++k, tow += R::kFractionWindowS) {
        g.step(tow, ddddStandsOut);
        ASSERT_EQ(g.rec(3).state, S::In) << k;
    }
    g.step(tow, ddddStandsOut);
    EXPECT_EQ(g.rec(3).state, S::Out);
    EXPECT_EQ(c.sv_k_begins, 2) << "once after each start";
    EXPECT_EQ(c.sv_k_starts_unread, 0);
}

TEST(StationVerdictRestartEpochs, AStartThatEndsBeforeRuleKBeganToReadIsCounted) {
    GapRun g("rule_k_unread");
    double tow = kTow0;
    for (int k = 0; k < 4; ++k, tow += R::kFractionWindowS) g.step(tow, quiet);
    tow += 900.0 - R::kFractionWindowS;
    for (int k = 0; k < 4; ++k, tow += R::kFractionWindowS) g.step(tow, quiet);
    const StationVerdictCounters& c = g.fx->ctx().counters;
    EXPECT_EQ(c.sv_restarts, 1);
    EXPECT_EQ(c.sv_k_begins, 0);
    EXPECT_EQ(c.sv_k_starts_unread, 1);
}

TEST(StationVerdictRestartVariance, OpenWindowsAreDroppedTheReferencesKept) {
    StationVerdictCounters c;
    const double t0 = nowOf(kTow0);
    for (int k = 0; k < 6; ++k)
        stationVerdictNetVarianceEpoch(c, 0, 2, t0 + R::kNetVarWindowS * k, 10.0, 10, 10.0, 10);
    ASSERT_EQ(c.sv_nv[0].base_phase.size(), static_cast<std::size_t>(R::kNetVarBaseWindows));
    ASSERT_GE(c.sv_nv[0].window, 0);
    stationVerdictNetVarianceRestart(c);
    EXPECT_EQ(c.sv_nv[0].window, -1);
    EXPECT_EQ(c.sv_nv[0].phase_n, 0);
    EXPECT_FALSE(c.sv_nv[0].closed_now);
    EXPECT_EQ(c.sv_nv[0].base_phase.size(), static_cast<std::size_t>(R::kNetVarBaseWindows));
    EXPECT_EQ(c.sv_restart_nv_dropped, 1) << "station 1 had no open window";
    // The rows after the gap open a window; nothing from before the gap is closed with them.
    EXPECT_FALSE(stationVerdictNetVarianceEpoch(c, 0, 2, t0 + R::kNetVarWindowS * 8.5, 10.0, 10, 10.0, 10).has_value());
    EXPECT_FALSE(c.sv_nv[0].closed_now);
}

TEST(StationVerdictRestartSettle, TheSettleLimitDoesNotCountTheGaps) {
    net::StationVerdictRecord r;
    r.state = S::Out;
    r.out_s = nowOf(kTow0);
    const double limit = StationUserRule::kSettleLimitS;
    EXPECT_TRUE(stationUserSettleLimitReached(r, r.out_s + limit));
    r.gap_s = 3720.0;
    EXPECT_FALSE(stationUserSettleLimitReached(r, r.out_s + limit));
    EXPECT_FALSE(stationUserSettleLimitReached(r, r.out_s + limit + 3700.0));
    EXPECT_TRUE(stationUserSettleLimitReached(r, r.out_s + limit + 3720.0));
}
