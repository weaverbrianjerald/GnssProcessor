/**
 * @file test_unmeasured_return.cpp
 * @brief A return whose break nobody measured gives up its old level (network.amb_float_drop_jump_by_signal).
 *
 * A carried ambiguity that returns after a break is reopened as wide as what is known of the break.  A step between
 * adjacent epochs covers itself, a return measured as shifted is freed, and one measured as clean keeps its level.  A
 * return that nobody could measure kept its level too, or went back to its arc's birth variance about it: at VOIM00MDG
 * (2026 day 143, 04:13:30, G13) such a level was 10 m off at a stated 0.7 m.
 *
 * The cases: the width; the gap re-entry response, for a return the receiver flags, one nobody flags and one whose pair
 * changed across the gap; the drop, also past the carry's horizon; and a band the input screen lets back, also while its
 * link holds an integer.
 */
#include <gtest/gtest.h>

#include "common/PppObservation.hpp"
#include "common/PppUtils.hpp"
#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "math/TimeUtils.hpp"
#include "network/ar/AmbFloat.hpp"
#include "network/ar/RingFix.hpp"
#include "network/ar/RingFixHold.hpp"
#include "network/assembly/MeasurementAdmission.hpp"
#include "network/diag/RunTraces.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/slip/BandBreak.hpp"
#include "network/slip/RawObservables.hpp"
#include "network/slip/SlipQc.hpp"
#include "network/state/ArcLedger.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "network/state/StationParams.hpp"
#include "rinex/MultiRinexSync.hpp"

#include "../support/NetworkTestRun.hpp"
#include "../support/TestTempDir.hpp"

#include <nlohmann/json.hpp>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

/// The simulator's reference file with every key these cases depend on written out: the float vehicle with the step
/// cover, no variance floor, the older switch off, and the key as @p on.
bool load(bool on, GnssConfig& cfg, const std::function<void(nlohmann::json&)>& edit = {}) {
    std::ifstream in(fs::path(GNSS_PROJECT_ROOT) / "config" / "golden" / "golden_sim_refound.json");
    nlohmann::json j = nlohmann::json::parse(in, nullptr, true, /*ignore_comments=*/true);
    nlohmann::json& n = j["network"];
    n["ambiguity_vehicle"]             = "float_kf";
    n["amb_float_drop_jump_k"]         = 1.0;
    n["amb_float_drop_gap_cover"]      = "free";
    n["amb_float_drop_jump_by_signal"] = on;
    for (const char* floor : {"amb_float_birth_var_m2", "amb_float_drop_var_m2", "amb_float_drop_declared_var_m2"})
        n[floor] = 0.0;
    n["cycle_slip"]["relevel_free_epoch"]              = true;
    n["cycle_slip"]["gap_reentry_relevel"]             = true;
    n["cycle_slip"]["gap_reentry_relevel_unmeasurable"] = false;
    if (edit) edit(j);
    const fs::path p = gnss_test::tempDir() / "gnss_unmeasured_return.json";
    { std::ofstream o(p); o << j.dump(2); }
    LogManager log;
    bool ok = false;
    try { ok = cfg.loadFromJson(p, log); } catch (const std::exception&) { ok = false; }
    std::error_code ec;
    fs::remove(p, ec);
    return ok;
}

/// A carried level with a birth sigma of 0.6 m, last folded at @p seen_s.
LocalCarry level(double var, double seen_s) {
    LocalCarry lc{-7.02, var, seen_s};
    lc.var_first = lc.var_birth = 0.36;
    return lc;
}

// ===========================================================================================
// The width
// ===========================================================================================

TEST(UnmeasuredReturn, TheWidthCoversABreakOfUnknownSize) {
    for (const NetworkAmbGapCover cover : {NetworkAmbGapCover::Off, NetworkAmbGapCover::Step, NetworkAmbGapCover::Free}) {
        BandBreak b;
        b.kind = BandBreakKind::Gap;
        EXPECT_EQ(ambDropCoverVar(b, 1.0, cover), 0.0);   // measured and clean: nothing to cover
        b.unmeasured = true;
        EXPECT_EQ(ambDropCoverVar(b, 1.0, cover), kAmbGapFreeVarM2);
        b.step_m = 165.0;                                 // the signal's own step is wider still
        EXPECT_EQ(ambDropCoverVar(b, 1.0, cover), 165.0 * 165.0);
    }
}

// What an old level that is 10 m wrong leaves in the float after one epoch of code good to a metre.
TEST(UnmeasuredReturn, TheWidthIsNoTunedNumber) {
    const auto left_m = [](double sigma_m) {
        const double w = 1.0 / (sigma_m * sigma_m);
        return 10.0 * w / (w + 1.0);
    };
    EXPECT_NEAR(left_m(std::sqrt(kAmbGapFreeVarM2)), 0.001, 1e-4);
    for (const double sigma_m : {30.0, 100.0, 1000.0}) EXPECT_LT(left_m(sigma_m), 0.012) << sigma_m;
    EXPECT_GT(left_m(0.6), 7.0);   // an arc's birth sigma keeps most of the error
}

// ===========================================================================================
// The gap re-entry response
// ===========================================================================================

constexpr double kNow = 260040.0;

/// One station whose G08 carries L1C and L2W, both back after two missed epochs.
struct GapReturn {
    GnssConfig                            config;
    std::vector<NetStation>               stations;
    std::vector<bool>                     present{true};
    std::set<std::pair<int, std::string>> carry_slipped_ambs;
    RawSlipEpoch                          raw;
    SlipQcParams                          params;
    SlipQcCounters                        counters;
    RelevelEpochState                     relevel;
    std::map<std::tuple<int, std::string, std::string>, RelevelPend> pends;
    net::ArcTable                         carry;
    ArcReentryEpoch                       ledger;
    ArcReentryOutcomeMap                  outcome;
    SyncedEpoch                           se;
    NetworkRunTraces                      traces{gnss_test::tempDir() / "gnss_unmeasured_return_unused"};
    std::shared_ptr<spdlog::logger>       log{std::make_shared<spdlog::logger>(
        "test_unmeasured_return", std::make_shared<spdlog::sinks::null_sink_mt>())};

    explicit GapReturn(bool on) {
        stations.resize(1);
        stations[0].name   = "KIT300UZB";
        stations[0].params = startStationParams(config, Eigen::Vector3d::Zero());
        for (const char* sig : {"L1C", "L2W"})
            net::putArcIn(carry, std::make_tuple(0, std::string("G08"), std::string(sig)), &net::ArcState::amb) =
                level(0.02, kNow - 90.0);
        se.time = GnssTime{2420, kNow};
        raw.reset(1);
        params.gap_reentry = params.gap_reentry_per_signal = true;
        params.unmeasured_return_free   = on;
        params.gap_reentry_unmeasurable = on;
    }

    /// The whole satellite returns; @p flag is the receiver's loss-of-lock byte on L1C.
    /// @p sized: each signal's own step across the gap is on record.
    void rowReturns(bool measurable, bool shifted, int flag, bool sized = true) {
        GapResumption g;
        g.station    = 0;
        g.satellite  = "G08";
        g.sig1       = "L1C";
        g.sig2       = "L2W";
        g.gap_epochs = 2;
        g.measurable = measurable;
        g.shifted    = shifted;
        g.lli1       = flag;
        if (sized) g.lmc_step_m = {{"L1C", 3.0}, {"L2W", 2.0}};
        raw.resumptions.push_back(g);
        networkGapBandBreaks(raw, relevel.band_break);   // as the scan does before the response
        networkSlipDrainGapReentry(stations, present, 0, 1, false, true, carry_slipped_ambs, raw, params, carry, kNow,
                                   900.0, counters, se, traces, log, &relevel, &pends, ledger.armed ? &ledger : nullptr,
                                   &outcome, nullptr);
    }

    /// L1C alone returns while the satellite's row stayed; no partner to measure it against.
    void signalReturns() {
        SigResumption g;
        g.station    = 0;
        g.satellite  = "G08";
        g.signal     = "L1C";
        g.gap_epochs = 2;
        raw.sig_resumptions.push_back(g);
        networkSlipDrainGapReentryPerSignal(stations, present, 0, 1, false, true, carry_slipped_ambs, raw, params, carry,
                                            kNow, 900.0, counters, se, traces, log, &relevel, &pends, nullptr, &outcome);
    }

    bool latched(const char* key) const { return relevel.free_ambs.count({0, key}) != 0; }
    bool unmeasured(const char* key) const {
        const auto it = relevel.band_break.find({0, key});
        return it != relevel.band_break.end() && it->second.unmeasured && it->second.kind == BandBreakKind::Gap;
    }
};

TEST(UnmeasuredReturn, AFlaggedReturnNobodyMeasuredIsLatchedAsUnmeasured) {
    for (const bool on : {false, true}) {
        GapReturn r(on);
        r.rowReturns(/*measurable=*/false, /*shifted=*/false, /*flag=*/1);
        for (const char* key : {"G08_L1C", "G08_L2W"}) {
            EXPECT_TRUE(r.latched(key)) << key << on;
            EXPECT_EQ(r.unmeasured(key), on) << key;
        }
        EXPECT_EQ(r.counters.gap_reentry_freed_lli, 2);
    }
}

TEST(UnmeasuredReturn, AnUnflaggedReturnNobodyMeasuredIsAnsweredUnderTheKey) {
    for (const bool on : {false, true}) {
        GapReturn r(on);
        r.rowReturns(false, false, 0);
        for (const char* key : {"G08_L1C", "G08_L2W"}) {
            EXPECT_EQ(r.latched(key), on) << key;
            EXPECT_EQ(r.unmeasured(key), on) << key;
        }
        EXPECT_EQ(r.counters.gap_reentry_freed_unmeas, on ? 2 : 0);
    }
}

TEST(UnmeasuredReturn, AMeasuredReturnIsAnsweredAsBefore) {
    for (const bool on : {false, true}) {
        GapReturn clean(on), shifted(on), flagged(on);
        clean.rowReturns(true, false, 0);
        EXPECT_TRUE(clean.relevel.free_ambs.empty());
        shifted.rowReturns(true, true, 0);
        flagged.rowReturns(true, false, 1);   // the receiver flags what the pair measured as clean
        for (const GapReturn* r : {&shifted, &flagged}) {
            EXPECT_TRUE(r->latched("G08_L1C"));
            EXPECT_FALSE(r->unmeasured("G08_L1C"));
        }
    }
}

// CUSV00THA G13, 2026 day 143, 03:20:00: the pair says shifted, and L1C, which the row before the gap did not name, has
// no step of its own on record.
TEST(UnmeasuredReturn, AShiftWithoutASizeForTheSignalIsUnmeasured) {
    for (const bool on : {false, true}) {
        GapReturn r(on);
        r.rowReturns(true, true, 0, /*sized=*/false);
        EXPECT_TRUE(r.latched("G08_L1C"));
        EXPECT_EQ(r.unmeasured("G08_L1C"), on);
    }
}

// The raw pass over one satellite whose second signal is another one after the gap.
TEST(UnmeasuredReturn, APairThatChangedAcrossTheGapMeasuresNothing) {
    const auto row = [](double n1, const std::string& second, double wavelength_m) {
        PppObservation o;
        o.satellite = "E33";
        o.system    = System::Galileo;
        o.time      = GnssTime{2444, 0.0};
        o.elevation = 30.0;
        o.raw_observed["L1C"] = 2.4e7 / 0.19029367279836487 + n1;
        o.raw_observed["C1C"] = 2.4e7;
        o.raw_observed[second] = 2.4e7 / wavelength_m + 40.0;
        o.raw_observed["C" + second.substr(1)] = 2.4e7;
        return std::vector<std::vector<PppObservation>>{{o}};
    };
    constexpr double kE5a = 0.25482804879085384, kE5b = 0.2483493695939364;
    for (const bool on : {false, true})
        for (const bool changed : {false, true}) {
            LogManager log;
            PppUtils utils{log};
            SlipQcParams p;
            p.gap_instrument = p.gap_reentry = p.gap_reentry_per_signal = true;
            p.unmeasured_return_free = on;
            std::vector<RawSlipHistory> hist;
            SlipQcCounters counters;
            RawSlipEpoch raw;
            const auto pass = [&](const std::vector<std::vector<PppObservation>>& obs, long long index) {
                raw.reset(1);
                networkComputeRawObservables(obs, {true}, 1, utils, raw, true);
                networkQualifyRawObservables(obs, {true}, 1, index, p, hist, raw, counters);
            };
            pass(row(500.0, "L5Q", kE5a), 0);
            pass(changed ? row(500.0, "L7Q", kE5b) : row(500.0, "L5Q", kE5a), 3);
            ASSERT_EQ(raw.resumptions.size(), 1u);
            EXPECT_EQ(raw.resumptions.front().measurable, !(on && changed));
            EXPECT_EQ(raw.resumptions.front().lmc_step_m.count("L1C"), 1u);   // its own step stays on record
        }
}

TEST(UnmeasuredReturn, ASignalWithoutAPartnerIsLatchedAsUnmeasured) {
    for (const bool on : {false, true}) {
        GapReturn r(on);
        r.signalReturns();
        EXPECT_TRUE(r.latched("G08_L1C"));
        EXPECT_EQ(r.unmeasured("G08_L1C"), on);
        EXPECT_FALSE(r.latched("G08_L2W"));
    }
}

TEST(UnmeasuredReturn, TheLedgersReturnsCarryTheSameRecord) {
    for (const bool measurable : {false, true}) {
        GapReturn r(true);
        r.ledger.armed = true;
        ArcReentryArc a;
        a.station   = 0;
        a.satellite = "G08";
        a.signal    = "L1C";
        a.gap_ep    = 2;
        a.gap_s     = 60.0;
        r.ledger.arcs.push_back(a);
        r.rowReturns(measurable, false, 1);
        EXPECT_TRUE(r.latched("G08_L1C"));
        EXPECT_EQ(r.unmeasured("G08_L1C"), !measurable);
    }
}

TEST(UnmeasuredReturn, TheKeyArmsTheResponseAndTheOlderSwitchAloneDoesNotGiveUpTheLevel) {
    const auto params = [](bool on, bool older) {
        GnssConfig cfg;
        EXPECT_TRUE(load(on, cfg, [older](nlohmann::json& j) {
            j["network"]["cycle_slip"]["gap_reentry_relevel_unmeasurable"] = older;
        }));
        NetworkTestRun fx(cfg);
        fx.setup().stations.resize(1);
        networkSlipQcConfigure(fx.run());
        return fx.run().engines.slip_qc.params;
    };
    EXPECT_FALSE(params(false, false).unmeasured_return_free);
    EXPECT_FALSE(params(false, false).gap_reentry_unmeasurable);
    EXPECT_TRUE(params(true, false).unmeasured_return_free);
    EXPECT_TRUE(params(true, false).gap_reentry_unmeasurable);
    EXPECT_FALSE(params(false, true).unmeasured_return_free);
    EXPECT_TRUE(params(false, true).gap_reentry_unmeasurable);
}

// ===========================================================================================
// The drop
// ===========================================================================================

TEST(UnmeasuredReturn, TheDropGivesUpTheOldLevelAndCountsIt) {
    const std::pair<int, std::string> key{0, "G08_L1C"};
    struct Case { bool measured; double step_m; double var_after; };
    for (const Case& c : {Case{true, 0.0, 0.36}, Case{false, 0.0, kAmbGapFreeVarM2}, Case{false, 165.0, 165.0 * 165.0}}) {
        GnssConfig cfg;
        ASSERT_TRUE(load(true, cfg));
        NetworkTestRun fx(cfg);
        net::putArc(fx.ctx().entities, net::ArcTuple{0, "G08", "L1C"}, &net::ArcState::amb) = level(0.02, 1000.0);
        EpochEvents& ev = fx.ep().events;
        if (c.step_m > 0.0) ev.slip.relevel.band_break[key] = BandBreak{c.step_m, BandBreakKind::Adjacent};
        ev.slip.relevel.latchReturn(key, RelevelEpochState::kCauseGap, c.measured);
        networkAmbFloatApplyDrops(fx.ctx(), fx.config(), fx.run().log, {}, {}, 2420, 52500.0, 1090.0, ev);
        const LocalCarry* after = net::getArc(fx.ctx().entities.arcs, net::ArcTuple{0, "G08", "L1C"}, &net::ArcState::amb);
        ASSERT_NE(after, nullptr);
        EXPECT_NEAR(after->var, c.var_after, 1e-6);
        EXPECT_EQ(after->value_abs, -7.02);   // the value is kept: the variance says what it is worth
        EXPECT_EQ(fx.ctx().counters.n_amb_drop_unmeasured, c.measured ? 0 : 1);
        EXPECT_EQ(fx.ctx().counters.n_amb_drop_unmeasured_freed, c.measured ? 0 : 1);
        EXPECT_EQ(fx.ctx().counters.n_amb_drop_gap_cover, 0);
    }
}

// BRNT00USA E09, 2026 day 314, 23:20:30: back after 930 s, one epoch past the horizon, its old level 122 m off.
TEST(UnmeasuredReturn, AnArcThatReturnsPastTheHorizonGivesUpItsLevelToo) {
    for (const bool on : {false, true}) {
        GnssConfig cfg;
        ASSERT_TRUE(load(on, cfg, [](nlohmann::json& j) { j["network"]["phase_leveling_max_gap_s"] = 900.0; }));
        NetworkTestRun fx(cfg);
        net::putArc(fx.ctx().entities, net::ArcTuple{0, "E09", "L1C"}, &net::ArcState::amb) = level(0.02, 1000.0);
        net::putArc(fx.ctx().entities, net::ArcTuple{1, "E09", "L1C"}, &net::ArcState::amb) = level(0.02, 1900.0);
        networkAmbFloatApplyDrops(fx.ctx(), fx.config(), fx.run().log, {}, {}, 2444, 84030.0, 1930.0, fx.ep().events);
        const LocalCarry* after = net::getArc(fx.ctx().entities.arcs, net::ArcTuple{0, "E09", "L1C"}, &net::ArcState::amb);
        ASSERT_NE(after, nullptr);
        EXPECT_NEAR(after->var, on ? kAmbGapFreeVarM2 : 0.36, 1e-9);
        const LocalCarry* seen = net::getArc(fx.ctx().entities.arcs, net::ArcTuple{1, "E09", "L1C"}, &net::ArcState::amb);
        ASSERT_NE(seen, nullptr);
        EXPECT_NEAR(seen->var, 0.02, 1e-12);   // the neighbour seen at the last epoch is untouched
        EXPECT_EQ(fx.ctx().counters.n_amb_drop_stale_gap, 1);
    }
}

// The simulator's stop of one hour: 1,022 levels came back and every one that could be judged was right to 5 cm.  The
// network was away, not the arcs: with the key the epoch after a stop is what it is without it.  G08 was seen at the
// network's last epoch.  E11 had been missing for two minutes then: that is its absence, whatever the stop adds.
TEST(UnmeasuredReturn, AStopOfTheWholeNetworkKeepsItsLevels) {
    struct Arc { int station; const char* sat; double last_seen_s; };
    struct Case { double now_s; double g08; int past_horizon; };
    // After an hour both arcs are past the horizon; after thirteen minutes only the one that had been missing before.
    for (const Case& c : {Case{4600.0, 0.36, 3}, Case{1790.0, 0.02, 1}})
    for (const bool on : {false, true}) {
        GnssConfig cfg;
        ASSERT_TRUE(load(on, cfg, [](nlohmann::json& j) { j["network"]["phase_leveling_max_gap_s"] = 900.0; }));
        NetworkTestRun fx(cfg);
        for (const Arc& a : {Arc{0, "G08", 1000.0}, Arc{1, "G08", 1000.0}, Arc{1, "E11", 880.0}})
            net::putArc(fx.ctx().entities, net::ArcTuple{a.station, a.sat, "L1C"}, &net::ArcState::amb) =
                level(0.02, a.last_seen_s);
        networkAmbFloatApplyDrops(fx.ctx(), fx.config(), fx.run().log, {}, {}, 2313, 270000.0, c.now_s, fx.ep().events);
        const auto var = [&](int station, const char* sat) {
            const LocalCarry* lc =
                net::getArc(fx.ctx().entities.arcs, net::ArcTuple{station, sat, "L1C"}, &net::ArcState::amb);
            return lc ? lc->var : -1.0;
        };
        EXPECT_NEAR(var(0, "G08"), c.g08, 1e-9);
        EXPECT_NEAR(var(1, "G08"), c.g08, 1e-9);
        EXPECT_NEAR(var(1, "E11"), 0.36, 1e-9);
        EXPECT_EQ(fx.ctx().counters.n_amb_drop_stale_gap, c.past_horizon);
    }
}

// ===========================================================================================
// A band the input screen lets back
// ===========================================================================================

const std::pair<int, std::string> kG07L1{0, "G07_L1C"};
constexpr int kHeal = 3;   ///< Clean epochs until the screen lets a band back.

/// One station with the input screen on, G07 among six satellites, epoch by epoch.
struct Screen {
    GnssConfig                      cfg;
    std::unique_ptr<NetworkTestRun> fx;
    long long                       index{0};
    double                          now_s{0.0};

    explicit Screen(bool on) {
        EXPECT_TRUE(load(on, cfg, [](nlohmann::json& j) {
            nlohmann::json& n = j["network"];
            n["adm_screen"]   = true;
            n["adm_trace"]    = true;
            n["adm_bound_m"]  = 300.0;
            n["adm_min_sats"] = 4;
            n["adm_heal_ep"]  = kHeal;
            n["adm_max_frac"] = 0.5;
            n["adm_revet"]    = false;
        }));
        fx = std::make_unique<NetworkTestRun>(cfg);
        std::vector<NetStation>& st = fx->setup().stations;
        st.resize(1);
        st[0].name   = "AAAA00SIM";
        st[0].params = startStationParams(cfg, Eigen::Vector3d::Zero());
    }

    /// Both bands of G07 carried, as an epoch of a settled run left them.
    void carryG07() {
        for (const char* sig : {"L1C", "L2W"})
            net::putArc(fx->ctx().entities, net::ArcTuple{0, "G07", sig}, &net::ArcState::amb) =
                level(1e-4, TimeUtils::continuousGpsSeconds(GnssTime{2420, 1000.0}));
    }
    const LocalCarry* carried(const char* sig) {
        return net::getArc(fx->ctx().entities.arcs, net::ArcTuple{0, "G07", sig}, &net::ArcState::amb);
    }

    /// One epoch in which the first band of @p n_bad satellites, G07 the first of them, is off by @p off_m.  The
    /// station sees the first @p n_sats of its six.
    NetworkEpoch& step(double off_m, bool warm = true, int n_bad = 1, int n_sats = 6) {
        NetworkEpoch& e = fx->newEpoch(GnssTime{2420, 1000.0 + 30.0 * static_cast<double>(index)});
        ++fx->ctx().counters.n_loop_epochs;
        fx->run().engines.slip_qc.epoch_idx = index++;
        now_s   = TimeUtils::continuousGpsSeconds(e.se.time);
        e.clock = EpochClock{30.0, now_s, warm};
        std::vector<PppObservation> obs;
        int k = 0;
        for (const char* sat : {"G07", "G01", "G03", "G05", "G08", "G09"}) {
            if (k >= n_sats) break;
            PppObservation o;
            o.satellite = sat;
            o.system    = System::GPS;
            o.elevation = 45.0;
            o.range     = 2.2e7;
            for (const char* key : {"C1C", "L1C", "C2W", "L2W"}) {
                const double d = 1.7e5 + 2.0 * k + ((k < n_bad && key[1] == '1') ? off_m : 0.0);
                o.modeled[key]      = 2.2e7;
                o.observed[key]     = 2.2e7 + d;
                o.raw_observed[key] = o.observed[key];
            }
            obs.push_back(o);
            ++k;
        }
        e.pass_a.present = {true};
        e.pass_a.modeled = {obs};
        networkMeasurementAdmission(fx->run(), e, e.pass_a, e.funnel, e.events);
        return e;
    }

    /// Two clean epochs, one with the first band 1000 m off, and the clean epochs up to the one before the heal.
    void untilTheHeal() {
        step(0.0);
        step(0.0);
        EXPECT_TRUE(step(1000.0).events.slip.relevel.free_ambs.empty());
        EXPECT_EQ(fx->ctx().counters.adm.onsets, 1);
        for (int k = 1; k < kHeal; ++k) EXPECT_TRUE(step(0.0).events.slip.relevel.free_ambs.empty());
        EXPECT_EQ(fx->ctx().counters.adm.heals, 0);
    }

    void drop(NetworkEpoch& e) {
        networkAmbFloatApplyDrops(fx->ctx(), fx->config(), fx->run().log, fx->setup().stations, {}, 2420, e.se.time.tow,
                                  now_s, e.events);
    }
};

TEST(UnmeasuredReturn, ABandTheScreenLetsBackGivesUpItsOldLevel) {
    for (const bool on : {false, true}) {
        Screen s(on);
        s.carryG07();
        s.untilTheHeal();
        NetworkEpoch& e = s.step(0.0);
        ASSERT_EQ(s.fx->ctx().counters.adm.heals, 1);
        const RelevelEpochState& r = e.events.slip.relevel;
        EXPECT_EQ(r.free_ambs.size(), on ? 1u : 0u);   // the band that was held back, not its partner
        EXPECT_EQ(r.free_ambs.count(kG07L1), on ? 1u : 0u);
        if (on) {
            EXPECT_EQ(r.free_cause.at(kG07L1), RelevelEpochState::kCauseGap);
            EXPECT_TRUE(r.band_break.at(kG07L1).unmeasured);
            EXPECT_EQ(e.events.slip.sid_reentry_outcome.at(ArcLedger::Key{0, "G07", "L1C"}), ArcReentryOutcome::Freed);
        }
        EXPECT_EQ(s.fx->ctx().counters.adm.heal_latches, on ? 1 : 0);
        s.drop(e);
        EXPECT_NEAR(s.carried("L1C")->var, on ? kAmbGapFreeVarM2 : 1e-4, 1e-9);
        EXPECT_NEAR(s.carried("L2W")->var, 1e-4, 1e-12);
    }
}

TEST(UnmeasuredReturn, NothingHappensWhereNothingIsCarriedOrTheCarryIsCold) {
    Screen bare(true);
    bare.untilTheHeal();
    NetworkEpoch& e = bare.step(0.0);
    bare.drop(e);
    EXPECT_EQ(bare.carried("L1C"), nullptr);
    EXPECT_EQ(bare.fx->ctx().counters.n_amb_drop, 0);

    Screen cold(true);
    cold.carryG07();
    cold.untilTheHeal();
    EXPECT_TRUE(cold.step(0.0, /*warm=*/false).events.slip.relevel.free_ambs.empty());
    EXPECT_EQ(cold.fx->ctx().counters.adm.heals, 1);
}

// The station guard doubts the station's own reference, not the phases: it holds the station for the epoch and leaves
// the carried levels as they are.
TEST(UnmeasuredReturn, AStationHeldForAnEpochKeepsItsLevels) {
    Screen s(true);
    s.carryG07();
    s.step(0.0);
    EXPECT_TRUE(s.step(1000.0, true, /*n_bad=*/4).events.slip.relevel.free_ambs.empty());
    EXPECT_EQ(s.fx->ctx().counters.adm.station_events, 1);
    EXPECT_TRUE(s.step(0.0).events.slip.relevel.free_ambs.empty());
}

// With three satellites the station has no centre and nothing is judged.  A band refused before must not enter the solve
// for that, and an epoch without a centre is no clean epoch either.  This needs no key.
TEST(UnmeasuredReturn, ARefusedBandStaysOutWhileItsStationRunsLow) {
    const auto phasesOfG07 = [](const NetworkEpoch& e) {
        std::set<std::string> out;
        for (const PppObservation& o : e.pass_a.modeled[0])
            if (o.satellite == "G07")
                for (const char* sig : {"L1C", "L2W"})
                    if (o.observed.count(sig) != 0) out.insert(sig);
        return out;
    };
    const std::set<std::string> both{"L1C", "L2W"}, second{"L2W"};
    for (const bool on : {false, true}) {
        Screen s(on);
        const auto& adm = s.fx->ctx().counters.adm;
        EXPECT_EQ(phasesOfG07(s.step(0.0, true, 1, 3)), both);      // nothing refused yet: the station is left alone
        EXPECT_EQ(phasesOfG07(s.step(0.0)), both);
        EXPECT_EQ(phasesOfG07(s.step(1000.0)), second);             // refused
        EXPECT_EQ(phasesOfG07(s.step(1000.0, true, 1, 3)), second); // the station runs low
        EXPECT_EQ(phasesOfG07(s.step(0.0, true, 1, 3)), second);
        EXPECT_EQ(adm.skips_thin, 3);
        EXPECT_EQ(adm.onsets, 1);
        EXPECT_EQ(adm.heal_progress, 0);
        for (int k = 1; k < kHeal; ++k) EXPECT_EQ(phasesOfG07(s.step(0.0)), second);
        EXPECT_EQ(phasesOfG07(s.step(0.0)), both);                  // let back after the clean epochs of the heal
        EXPECT_EQ(adm.heals, 1);
    }
}

// No kept run holds this case.  The link's integer waits while its first band is held back; when the band comes back,
// nobody knows whether its phase still belongs to that integer.
TEST(UnmeasuredReturn, AHeldIntegerIsGivenUpWhenTheScreenLetsItsBandBack) {
    const RingFixLinkId link{0, "G07", "L1C", "L2W"};
    for (const bool on : {false, true}) {
        Screen s(on);
        s.carryG07();
        NetworkRunContext& ctx = s.fx->ctx();
        ctx.carry.ring_fix = std::make_unique<NetworkRingFix>();
        NetworkRingFix& rf = *ctx.carry.ring_fix;
        rf.max_gap_s = 900.0;
        RingFixLink& L = rf.links[link];
        L.held    = true;
        L.n1      = 10;
        L.n2      = 7;
        L.lambda1 = 0.19029367279836487;
        L.lambda2 = 0.24421021342456825;
        L.stamp1  = s.carried("L1C")->relevel_s;
        L.stamp2  = s.carried("L2W")->relevel_s;
        // Every epoch: the screen, then the release stage on the bands that are there.
        const auto epoch = [&](double off_m) {
            NetworkEpoch& e = s.step(off_m);
            RingFixChainFacts facts;
            for (const PppObservation& o : e.pass_a.modeled[0])
                if (o.satellite == "G07")
                    for (const char* sig : {"L1C", "L2W"})
                        if (o.observed.count(sig) != 0) facts.chords.insert({0, "G07", sig});
            networkRingFixHoldReleases(s.fx->run(), e, facts, ringFixLatchedArcs(e.events.slip.relevel));
            s.drop(e);
            return facts.chords.size();
        };
        EXPECT_EQ(epoch(0.0), 2u);
        EXPECT_EQ(epoch(0.0), 2u);
        EXPECT_EQ(epoch(1000.0), 1u);
        for (int k = 1; k < kHeal; ++k) EXPECT_EQ(epoch(0.0), 1u);
        EXPECT_TRUE(rf.links.at(link).held) << "the hold waits while the band is held back";
        EXPECT_EQ(epoch(0.0), 2u);
        EXPECT_EQ(rf.links.at(link).held, !on);
        EXPECT_EQ(rf.counters.released[static_cast<std::size_t>(RingFixRelease::Slip)], on ? 1 : 0);
        EXPECT_NEAR(s.carried("L1C")->var, on ? kAmbGapFreeVarM2 : 1e-4, 1e-9);
    }
}

}  // namespace
