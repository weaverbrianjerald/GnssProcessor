/**
 * @file test_datum_change_hold.cpp
 * @brief Card DHH: the clock scope of a datum change on the wire
 *        (@c network.datum_change_mark_scope) and the user's keep-holds decision
 *        (@c network.closed_loop.datum_change_keep_holds).
 *
 * A clock-pivot handover of the network re-expresses one constellation's clocks by a common
 * step and leaves its phase and code biases where they were; the emitter marked every channel
 * of every satellite of that constellation, so a user reset every ambiguity of it.
 *
 * The cases lock:
 *  - scope off: a datum change steps the clock, code-bias and phase-bias counters of every
 *    satellite of the constellation (the earlier behaviour, unchanged);
 *  - scope "clock": only the clock counters step for a common clock step; a satellite whose
 *    drift-corrected clock step departs from the median by more than the bound, or that has no
 *    two earlier clock records, keeps every channel, and so does a constellation with too few
 *    satellites with a history; each satellite is reported once as a DATUM_SCOPE row;
 *  - under the scope a clock-only satellite mark on the scoped constellation (the handover's
 *    clock-anchor decouple) stays clock-only, and the phase value-jump test still declares a
 *    satellite whose phase bias really moved;
 *  - a global (empty-set) datum change and an emitter without the clock channel keep every
 *    channel under the scope;
 *  - the S-contract token dmscope=clock round-trips, is written (with its legend entry) only
 *    when armed, is compared by checkContract and reaches the replay emitter;
 *  - the config keys: the network scope ("all", "clock", fallback on an unknown value) and the
 *    user key, derived into the consumer configuration;
 *  - the user's decision (decideDatumHold): a common step keeps every satellite; a satellite
 *    with its own step is refused alone (the unit case of bar 5); no history and too few
 *    satellites refuse; the largest residual is reported;
 *  - a step over unequal intervals (after a skip): its extra uncertainty is 0 over two intervals
 *    of the bound's 30 s and after a long interval, grows with a long one, and passes the line
 *    near 350 s; within the line it is tested with a grown bound; past it the satellite is
 *    refused under its own name (drift_over_line), alone when only its steps are past the line.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "products/NetworkProductEmitter.hpp"
#include "products/NetworkProductIO.hpp"
#include "products/SsrCorrectionStore.hpp"
#include "realtime/DatumHold.hpp"
#include "support/TestTempDir.hpp"   // per-process, per-test scratch directory

#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace GnssProcessor {
namespace {

const GnssTime kT0{ 2313, 276060.0 };
const std::vector<std::string> kSats = { "G10", "G12", "G15", "G23", "G24" };

/// One epoch: each satellite with a clock that drifts linearly (k = epoch index), one code bias
/// and one phase bias.  @p step is added to every clock (the common datum step), @p own to the
/// clock of the satellites it names, @p pb_own to their phase bias.
NetworkSolutionEpoch dhhEpoch(int k, double step = 0.0,
                              const std::map<std::string, double>& own = {},
                              const std::map<std::string, double>& pb_own = {},
                              const std::vector<std::string>& sats = kSats) {
    NetworkSolutionEpoch sol;
    sol.epoch_time = kT0;
    sol.epoch_time.tow += 30.0 * k;
    sol.iod_ssr = 3; sol.provider_id = 42; sol.solution_id = 1;
    int i = 0;
    for (const auto& s : sats) {
        NetworkSatSolution ns;
        ns.sat = s;
        ns.has_clock  = true;
        ns.clock_c0_m = 1.0 + 0.1 * i + 0.002 * (i + 1) * k + step;
        if (const auto it = own.find(s); it != own.end()) ns.clock_c0_m += it->second;
        ns.code_bias_m["C1C"] = 0.2 + 0.01 * i;
        double pb = 0.10 + 0.01 * i;
        if (const auto it = pb_own.find(s); it != pb_own.end()) pb += it->second;
        ns.phase_bias["L1C"] = NetworkPhaseBias{ pb, true, 1 };
        sol.sats.push_back(ns);
        ++i;
    }
    return sol;
}

NetworkProductEmitter makeEmitter(bool clock_scope, bool emit_clock_disc = true) {
    NetworkProductEmitter e(0.05, emit_clock_disc);
    e.setDatumMarkClockScope(clock_scope);
    return e;
}

/// Three ordinary epochs (the purity check needs two earlier records), then the datum change.
void prime(NetworkProductEmitter& e, SsrCorrectionStore& store) {
    for (int k = 0; k < 3; ++k) e.emitToStore(dhhEpoch(k), store);
}

const NetworkProductEmitter::DatumScopeEvent* eventOf(const NetworkProductEmitter& e,
                                                      const std::string& sat) {
    for (const auto& ev : e.datumScopeEvents())
        if (ev.sat == sat) return &ev;
    return nullptr;
}

fs::path writeNetConfig(const std::string& tag, const std::string& network_extra) {
    const fs::path p = gnss_test::tempDir() / ("dhh_cfg_" + tag + ".json");
    std::ofstream f(p);
    f << "{\n"
         "  \"processing\": {\n"
         "    \"mode\": \"ppp-rtk-network\",\n"
         "    \"active_systems\": [ \"GPS\" ],\n"
         "    \"signal_priorities\": { \"GPS\": \"WC\" }\n"
         "  },\n"
         "  \"network\": {\n"
         "    \"clock_datum_station\": \"AAAA\",\n"
      << network_extra <<
         "    \"stations\": [\n"
         "      { \"name\": \"AAAA\", \"position_ecef\": [ -2493304.99, -4655214.79, 3565497.67 ] },\n"
         "      { \"name\": \"BBBB\", \"position_ecef\": [ -2281621.75, -1453585.08, 5756964.89 ] }\n"
         "    ]\n"
         "  }\n"
         "}\n";
    f.close();
    return p;
}

}  // namespace

// ---------------------------------------------------------------------------
// The emitter: the clock scope of a datum change.
// ---------------------------------------------------------------------------
TEST(DatumChangeMarkScope, OffStepsEveryChannelOfTheConstellation) {
    SsrCorrectionStore store;
    NetworkProductEmitter e = makeEmitter(/*clock_scope=*/false);
    prime(e, store);
    e.markDatumChange({ 'G' });
    e.emitToStore(dhhEpoch(3, /*step=*/1.9), store);
    for (const auto& s : kSats) {
        EXPECT_EQ(e.clockDiscontinuityCounter(s), 1) << s;
        EXPECT_EQ(e.codeBiasDiscontinuityCounter(s, "C1C"), 1) << s;
        EXPECT_EQ(e.discontinuityCounter(s, "L1C"), 1) << s;
    }
    EXPECT_TRUE(e.datumScopeEvents().empty());
    EXPECT_FALSE(e.datumMarkClockScope());
}

TEST(DatumChangeMarkScope, ClockScopeStepsOnlyTheClockOfACommonStep) {
    SsrCorrectionStore store;
    NetworkProductEmitter e = makeEmitter(/*clock_scope=*/true);
    ASSERT_TRUE(e.datumMarkClockScope());
    prime(e, store);
    e.markDatumChange({ 'G' });
    e.emitToStore(dhhEpoch(3, /*step=*/1.9), store);
    for (const auto& s : kSats) {
        EXPECT_EQ(e.clockDiscontinuityCounter(s), 1) << s;
        EXPECT_EQ(e.codeBiasDiscontinuityCounter(s, "C1C"), 0) << s;
        EXPECT_EQ(e.discontinuityCounter(s, "L1C"), 0) << s;
        const auto* ev = eventOf(e, s);
        ASSERT_NE(ev, nullptr) << s;
        EXPECT_TRUE(ev->clock_only) << s;
        EXPECT_LT(ev->residual_m, 1e-9) << s;   // the linear drift is removed exactly
    }
    EXPECT_EQ(e.datumScopeEvents().size(), kSats.size());
    // The next ordinary epoch reports nothing.
    e.emitToStore(dhhEpoch(4, 1.9), store);
    EXPECT_TRUE(e.datumScopeEvents().empty());
}

TEST(DatumChangeMarkScope, ASatelliteWithItsOwnClockStepKeepsEveryChannel) {
    SsrCorrectionStore store;
    NetworkProductEmitter e = makeEmitter(true);
    prime(e, store);
    e.markDatumChange({ 'G' });
    e.emitToStore(dhhEpoch(3, 1.9, { { "G15", 0.10 } }), store);
    EXPECT_EQ(e.codeBiasDiscontinuityCounter("G15", "C1C"), 1);
    EXPECT_EQ(e.discontinuityCounter("G15", "L1C"), 1);
    const auto* ev = eventOf(e, "G15");
    ASSERT_NE(ev, nullptr);
    EXPECT_FALSE(ev->clock_only);
    EXPECT_EQ(ev->why, NetworkProductEmitter::DatumScopeRefusal::OverBound);
    EXPECT_NEAR(ev->residual_m, 0.10, 1e-9);
    for (const auto& s : { "G10", "G12", "G23", "G24" }) {
        EXPECT_EQ(e.discontinuityCounter(s, "L1C"), 0) << s;
        EXPECT_EQ(e.clockDiscontinuityCounter(s), 1) << s;
    }
    // Within the bound: kept clock-only.
    SsrCorrectionStore store2;
    NetworkProductEmitter e2 = makeEmitter(true);
    prime(e2, store2);
    e2.markDatumChange({ 'G' });
    e2.emitToStore(dhhEpoch(3, 1.9, { { "G15", 0.02 } }), store2);
    EXPECT_EQ(e2.discontinuityCounter("G15", "L1C"), 0);
    ASSERT_NE(eventOf(e2, "G15"), nullptr);
    EXPECT_TRUE(eventOf(e2, "G15")->clock_only);
}

TEST(DatumChangeMarkScope, NoHistoryAndTooFewSatellitesKeepEveryChannel) {
    // G32 appears one epoch before the change: no two earlier records.
    SsrCorrectionStore store;
    NetworkProductEmitter e = makeEmitter(true);
    prime(e, store);
    std::vector<std::string> with32 = kSats;
    with32.push_back("G32");
    e.emitToStore(dhhEpoch(3, 0.0, {}, {}, with32), store);
    e.markDatumChange({ 'G' });
    e.emitToStore(dhhEpoch(4, 1.9, {}, {}, with32), store);
    EXPECT_EQ(e.discontinuityCounter("G32", "L1C"), 1);
    ASSERT_NE(eventOf(e, "G32"), nullptr);
    EXPECT_EQ(eventOf(e, "G32")->why, NetworkProductEmitter::DatumScopeRefusal::NoHistory);
    EXPECT_EQ(e.discontinuityCounter("G10", "L1C"), 0);

    // Three satellites with a history: fewer than kDatumScopeMinSats, every channel.
    SsrCorrectionStore store3;
    NetworkProductEmitter e3 = makeEmitter(true);
    const std::vector<std::string> three = { "G10", "G12", "G15" };
    for (int k = 0; k < 3; ++k) e3.emitToStore(dhhEpoch(k, 0.0, {}, {}, three), store3);
    e3.markDatumChange({ 'G' });
    e3.emitToStore(dhhEpoch(3, 1.9, {}, {}, three), store3);
    for (const auto& s : three) {
        EXPECT_EQ(e3.discontinuityCounter(s, "L1C"), 1) << s;
        ASSERT_NE(eventOf(e3, s), nullptr) << s;
        EXPECT_EQ(eventOf(e3, s)->why, NetworkProductEmitter::DatumScopeRefusal::FewSatellites) << s;
    }
}

TEST(DatumChangeMarkScope, AClockOnlyMarkStaysClockOnlyAndAPhaseJumpIsStillDeclared) {
    SsrCorrectionStore store;
    NetworkProductEmitter e = makeEmitter(true);
    prime(e, store);
    e.markDatumChange({ 'G' });
    // The handover's clock-anchor decouple marks every satellite on the clock channel; G23's
    // phase bias also moves by one L1 cycle (its own discontinuity).
    e.markSatDiscontinuity({ "G10", "G12", "G15", "G23", "G24" },
                           NetworkProductEmitter::kDiscChanClock);
    e.emitToStore(dhhEpoch(3, 1.9, {}, { { "G23", 0.1903 } }), store);
    for (const auto& s : { "G10", "G12", "G15", "G24" }) {
        EXPECT_EQ(e.clockDiscontinuityCounter(s), 1) << s;
        EXPECT_EQ(e.codeBiasDiscontinuityCounter(s, "C1C"), 0) << s;
        EXPECT_EQ(e.discontinuityCounter(s, "L1C"), 0) << s;
    }
    EXPECT_EQ(e.discontinuityCounter("G23", "L1C"), 1) << "the value-jump test still declares it";
    EXPECT_EQ(e.codeBiasDiscontinuityCounter("G23", "C1C"), 0);
    // An every-channel mark on a satellite of the scoped constellation stays every-channel.
    SsrCorrectionStore store2;
    NetworkProductEmitter e2 = makeEmitter(true);
    prime(e2, store2);
    e2.markDatumChange({ 'G' });
    e2.markSatDiscontinuity({ "G24" });
    e2.emitToStore(dhhEpoch(3, 1.9), store2);
    EXPECT_EQ(e2.discontinuityCounter("G24", "L1C"), 1);
    EXPECT_EQ(e2.codeBiasDiscontinuityCounter("G24", "C1C"), 1);
    EXPECT_EQ(e2.discontinuityCounter("G10", "L1C"), 0);
}

TEST(DatumChangeMarkScope, GlobalChangeAndNoClockChannelKeepEveryChannel) {
    SsrCorrectionStore store;
    NetworkProductEmitter e = makeEmitter(true);
    prime(e, store);
    e.markDatumChange();   // global, the pre-A2 semantics
    e.emitToStore(dhhEpoch(3, 1.9), store);
    for (const auto& s : kSats) EXPECT_EQ(e.discontinuityCounter(s, "L1C"), 1) << s;
    EXPECT_TRUE(e.datumScopeEvents().empty());

    SsrCorrectionStore store2;
    NetworkProductEmitter e2 = makeEmitter(true, /*emit_clock_disc=*/false);
    prime(e2, store2);
    e2.markDatumChange({ 'G' });
    e2.emitToStore(dhhEpoch(3, 1.9), store2);
    for (const auto& s : kSats) EXPECT_EQ(e2.discontinuityCounter(s, "L1C"), 1) << s;
    EXPECT_TRUE(e2.datumScopeEvents().empty());
}

// ---------------------------------------------------------------------------
// The S contract.
// ---------------------------------------------------------------------------
TEST(DatumChangeMarkScope, ContractTokenRoundTripsAndOffIsByteIdentical) {
    const fs::path with_p    = gnss_test::tempDir() / "dhh_dmscope_with.txt";
    const fs::path without_p = gnss_test::tempDir() / "dhh_dmscope_without.txt";
    std::error_code ec; fs::remove(with_p, ec); fs::remove(without_p, ec);
    SbasisContract base;
    base.decl.reference_receiver_id = "MBAR00UGA";
    base.disc_threshold_m           = 0.05;
    base.present                    = true;
    SbasisContract armed = base;
    armed.datum_mark_clock_scope = true;
    { NetworkProductWriter w(without_p.string(), base);  ASSERT_TRUE(w.good()); }
    { NetworkProductWriter w(with_p.string(),    armed); ASSERT_TRUE(w.good()); }
    const auto pick = [](const fs::path& p, const char* prefix) {
        std::ifstream f(p);
        std::string ln;
        while (std::getline(f, ln))
            if (ln.rfind(prefix, 0) == 0) return ln;
        return std::string{};
    };
    const std::string a = pick(without_p, "S,"), b = pick(with_p, "S,");
    ASSERT_FALSE(a.empty());
    EXPECT_EQ(a.find("dmscope="), std::string::npos);
    EXPECT_EQ(b, a + ",dmscope=clock");
    // The legend declares the token only on the armed stream.
    EXPECT_EQ(pick(without_p, "# S,").find("dmscope"), std::string::npos);
    EXPECT_NE(pick(with_p, "# S,").find("[,dmscope=clock]"), std::string::npos);

    bool ok = false;
    SbasisContract parsed_on, parsed_off;
    NetworkProductReader::read(with_p.string(),    &parsed_on,  &ok);  ASSERT_TRUE(ok);
    NetworkProductReader::read(without_p.string(), &parsed_off, &ok);  ASSERT_TRUE(ok);
    EXPECT_TRUE(parsed_on.datum_mark_clock_scope);
    EXPECT_FALSE(parsed_off.datum_mark_clock_scope);
    EXPECT_TRUE(NetworkProductReader::makeReplayEmitter(parsed_on).datumMarkClockScope());
    EXPECT_FALSE(NetworkProductReader::makeReplayEmitter(parsed_off).datumMarkClockScope());
    std::vector<std::string> mism;
    EXPECT_FALSE(NetworkProductReader::checkContract(parsed_on, parsed_off, &mism));
    ASSERT_EQ(mism.size(), 1u);
    EXPECT_NE(mism[0].find("datum_mark_clock_scope"), std::string::npos);
    fs::remove(with_p, ec); fs::remove(without_p, ec);
}

// ---------------------------------------------------------------------------
// The config keys.
// ---------------------------------------------------------------------------
TEST(DatumChangeMarkScope, ConfigParsesAllAndClockAndFallsBackOnUnknown) {
    {
        GnssConfig d;
        EXPECT_EQ(d.getNetworkConfig().datum_change_mark_scope, "all");
        EXPECT_FALSE(d.getNetworkConfig().closed_loop.datum_change_keep_holds);
        EXPECT_FALSE(d.ssrDatumChangeKeepHolds());
    }
    const std::vector<std::pair<std::string, std::string>> cases = {
        { "\"clock\"", "clock" }, { "\"all\"", "all" }, { "\"per_signal\"", "all" } };
    int i = 0;
    for (const auto& [json, want] : cases) {
        LogManager log; GnssConfig cfg;
        const fs::path p = writeNetConfig("scope" + std::to_string(i++),
                                          "    \"datum_change_mark_scope\": " + json + ",\n");
        ASSERT_TRUE(cfg.loadFromJson(p, log));
        EXPECT_EQ(cfg.getNetworkConfig().datum_change_mark_scope, want) << json;
        std::error_code ec; fs::remove(p, ec);
    }
}

TEST(DatumHoldDecision, TheUserKeyIsDerivedIntoTheConsumer) {
    LogManager log; GnssConfig cfg;
    const fs::path p = writeNetConfig("keep", "    \"closed_loop\": { \"datum_change_keep_holds\": true },\n");
    ASSERT_TRUE(cfg.loadFromJson(p, log));
    EXPECT_TRUE(cfg.getNetworkConfig().closed_loop.datum_change_keep_holds);
    EXPECT_FALSE(cfg.ssrDatumChangeKeepHolds()) << "the producer itself does not react";
    EXPECT_TRUE(cfg.deriveClosedLoopConsumerConfig().ssrDatumChangeKeepHolds());
    std::error_code ec; fs::remove(p, ec);

    GnssConfig off;
    const fs::path q = writeNetConfig("keepoff", "");
    ASSERT_TRUE(off.loadFromJson(q, log));
    EXPECT_FALSE(off.deriveClosedLoopConsumerConfig().ssrDatumChangeKeepHolds());
    fs::remove(q, ec);
}

// ---------------------------------------------------------------------------
// The user's decision.
// ---------------------------------------------------------------------------
namespace {
std::vector<DatumHoldSample> commonStep(double step, const std::map<std::string, double>& own = {}) {
    std::vector<DatumHoldSample> v;
    int i = 0;
    for (const auto& s : kSats) {
        for (const char* sig : { "L1C", "L2W" }) {
            DatumHoldSample d;
            d.sat = s; d.constellation = 'G'; d.signal = sig; d.has_step = true;
            d.step_m = step + 0.001 * i;   // a few mm of spread, as measured
            if (const auto it = own.find(s); it != own.end()) d.step_m += it->second;
            v.push_back(d);
        }
        ++i;
    }
    return v;
}
}  // namespace

TEST(DatumHoldDecision, ACommonStepKeepsEverySatellite) {
    const auto v = decideDatumHold(commonStep(1.8958));
    ASSERT_EQ(v.size(), kSats.size());
    for (const auto& d : v) {
        EXPECT_TRUE(d.keep) << d.sat;
        EXPECT_EQ(d.why, DatumHoldRefusal::None) << d.sat;
        EXPECT_LE(d.residual_m, 0.0025) << d.sat;
    }
}

TEST(DatumHoldDecision, ASatelliteWithItsOwnStepIsRefusedAlone) {
    const auto v = decideDatumHold(commonStep(1.8958, { { "G23", 0.10 } }));
    for (const auto& d : v) {
        if (d.sat == "G23") {
            EXPECT_FALSE(d.keep);
            EXPECT_EQ(d.why, DatumHoldRefusal::OverBound);
            EXPECT_NEAR(d.residual_m, 0.10, 0.003);
        } else {
            EXPECT_TRUE(d.keep) << d.sat;
        }
    }
}

TEST(DatumHoldDecision, NoHistoryAndTooFewSatellitesRefuse) {
    auto s = commonStep(1.9);
    for (auto& d : s)
        if (d.sat == "G12" && d.signal == "L2W") d.has_step = false;
    auto v = decideDatumHold(s);
    for (const auto& d : v) {
        if (d.sat == "G12") { EXPECT_FALSE(d.keep); EXPECT_EQ(d.why, DatumHoldRefusal::NoHistory); }
        else                EXPECT_TRUE(d.keep) << d.sat;
    }
    std::vector<DatumHoldSample> three;
    for (const auto& d : commonStep(1.9))
        if (d.sat == "G10" || d.sat == "G12" || d.sat == "G15") three.push_back(d);
    v = decideDatumHold(three);
    ASSERT_EQ(v.size(), 3u);
    for (const auto& d : v) {
        EXPECT_FALSE(d.keep) << d.sat;
        EXPECT_EQ(d.why, DatumHoldRefusal::FewSatellites) << d.sat;
    }
    EXPECT_STREQ(datumHoldRefusalName(DatumHoldRefusal::OverBound), "over_bound");
}

TEST(DatumHoldDecision, TheExtraUncertaintyIsZeroAtTheBoundsIntervalAndGrowsWithALongOne) {
    EXPECT_EQ(datumHoldExtraSigmaM(30.0, 30.0), 0.0);
    EXPECT_EQ(datumHoldExtraSigmaM(30.0, 270.0), 0.0);   // a short interval after a long one
    EXPECT_EQ(datumHoldExtraSigmaM(30.0, 630.0), 0.0);
    EXPECT_EQ(datumHoldExtraSigmaM(0.0, 30.0), 0.0);
    EXPECT_EQ(datumHoldExtraSigmaM(30.0, 0.0), 0.0);
    EXPECT_NEAR(datumHoldExtraSigmaM(270.0, 30.0), 0.00769, 0.0001);   // R8
    EXPECT_NEAR(datumHoldExtraSigmaM(630.0, 30.0), 0.01812, 0.0001);   // R20
    // The line (three times the extra uncertainty reaches the bound) between 330 and 360 s.
    EXPECT_LT(kDatumHoldDriftSigmas * datumHoldExtraSigmaM(330.0, 30.0), kDatumHoldBoundM);
    EXPECT_GT(kDatumHoldDriftSigmas * datumHoldExtraSigmaM(360.0, 30.0), kDatumHoldBoundM);
}

TEST(DatumHoldDecision, AStepOverUnequalIntervalsIsTestedWithItsGrownBound) {
    const double extra = datumHoldExtraSigmaM(270.0, 30.0);
    const double grown = std::hypot(kDatumHoldBoundM, kDatumHoldDriftSigmas * extra);   // 0.0378 m
    ASSERT_GT(grown, 0.036);
    ASSERT_LT(grown, 0.039);
    const auto withExtra = [&](std::vector<DatumHoldSample> s) {
        for (auto& d : s) { d.extra_sigma_m = extra; d.dt1_s = 270.0; d.dt2_s = 30.0; }
        return s;
    };
    // G23's own step, 34 mm from the median: over the bound of equal intervals, within the grown one.
    auto v = decideDatumHold(commonStep(1.9, { { "G23", 0.033 } }));
    for (const auto& d : v)
        if (d.sat == "G23") EXPECT_EQ(d.why, DatumHoldRefusal::OverBound);
    v = decideDatumHold(withExtra(commonStep(1.9, { { "G23", 0.033 } })));
    for (const auto& d : v) {
        EXPECT_TRUE(d.keep) << d.sat;
        EXPECT_NEAR(d.extra_sigma_m, extra, 1e-12) << d.sat;
    }
    // 41 mm: over the grown bound too.
    v = decideDatumHold(withExtra(commonStep(1.9, { { "G23", 0.040 } })));
    for (const auto& d : v) {
        if (d.sat == "G23") { EXPECT_FALSE(d.keep); EXPECT_EQ(d.why, DatumHoldRefusal::OverBound); }
        else                EXPECT_TRUE(d.keep) << d.sat;
    }
}

TEST(DatumHoldDecision, PastTheLineAStepIsNotTestedAndTheRefusalNamesIt) {
    const double extra = datumHoldExtraSigmaM(630.0, 30.0);
    auto s = commonStep(1.9);
    for (auto& d : s) { d.extra_sigma_m = extra; d.dt1_s = 630.0; d.dt2_s = 30.0; }
    auto v = decideDatumHold(s);
    ASSERT_EQ(v.size(), kSats.size());
    for (const auto& d : v) {
        EXPECT_FALSE(d.keep) << d.sat;
        EXPECT_EQ(d.why, DatumHoldRefusal::DriftOverLine) << d.sat;
        EXPECT_DOUBLE_EQ(d.dt1_s, 630.0) << d.sat;
        EXPECT_DOUBLE_EQ(d.dt2_s, 30.0) << d.sat;
    }
    EXPECT_STREQ(datumHoldRefusalName(DatumHoldRefusal::DriftOverLine), "drift_over_line");

    // Only G23's steps past the line: G23 alone is refused, the others' median stands without it.
    s = commonStep(1.9);
    for (auto& d : s)
        if (d.sat == "G23") { d.extra_sigma_m = extra; d.dt1_s = 630.0; d.dt2_s = 30.0; }
    v = decideDatumHold(s);
    for (const auto& d : v) {
        if (d.sat == "G23") { EXPECT_FALSE(d.keep); EXPECT_EQ(d.why, DatumHoldRefusal::DriftOverLine); }
        else                EXPECT_TRUE(d.keep) << d.sat;
    }
}

}  // namespace GnssProcessor
