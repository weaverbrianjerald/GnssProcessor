/**
 * @file test_ambiguity_resolver_setup.cpp
 * @brief The one builder of the ambiguity resolver's configuration: it copies every field,
 *        and the real-time engine, which used to drop partial AR and the per-candidate
 *        maturity gate, now builds its resolver from it.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "filter/AmbiguityResolverSetup.hpp"
#include "logging/LogManager.hpp"
#include "realtime/RealTimeEngine.hpp"
#include "support/TestTempDir.hpp"

#include <spdlog/sinks/ostream_sink.h>
#include <spdlog/spdlog.h>

#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>

namespace GnssProcessor {

// House friend-shim idiom: expose only the engine seam this suite needs.
struct AmbiguityResolverSetupTestAccess {
    static void initAmbiguityResolver(RealTimeEngine& e) { e.initAmbiguityResolver(); }
    static const AmbiguityResolver* resolver(const RealTimeEngine& e) { return e.ambiguity_resolver_.get(); }
};

} // namespace GnssProcessor

using namespace GnssProcessor;
namespace fs = std::filesystem;

namespace {

/// A PPP-RTK config whose ambiguity-resolution block is @p ar_body.
std::string json(const std::string& ar_body, const std::string& estimation_extra = "") {
    return R"({
      "processing": { "mode": "ppp-rtk", "active_systems": ["GPS"] },
      "estimation": { )" + estimation_extra + R"("ambiguity_resolution": { )" + ar_body + R"( } }
    })";
}

bool loadJson(const std::string& text, GnssConfig& cfg, LogManager& log, const std::string& tag) {
    const fs::path path = gnss_test::tempDir() / ("ar_setup_" + tag + ".json");
    {
        std::ofstream f(path);
        f << text;
    }
    const bool ok = cfg.loadFromJson(path, log);
    std::error_code ec;
    fs::remove(path, ec);
    return ok;
}

TEST(AmbiguityResolverSetupTest, CopiesEveryFieldOfTheResolverConfiguration) {
    LogManager log;
    GnssConfig cfg;
    // Every field set away from the struct's default, each to a different value.
    ASSERT_TRUE(loadJson(json(R"(
        "mode": 2,
        "ratio_threshold": 2.5,
        "elevation_mask": 17.0,
        "hold_variance": 0.002,
        "min_epochs": 7,
        "max_position_sigma_m": 0.07,
        "ratio_upper_bound": 5000.0,
        "wl_only": true,
        "wl_only_pseudo_var": 0.0002,
        "wl_max_frac": 0.35,
        "min_success_rate": 0.9995,
        "wl_only_ffr": false,
        "wl_only_min_arc_count": 12,
        "wl_only_max_innov_cyc": 0.45,
        "min_arc_info": 2.5,
        "nl_max_per_pair_frac": 0.12,
        "nl_iono_free_row": true,
        "enable_partial_ar": true,
        "wl_from_float": true,
        "wl_branch_check": true,
        "wl_branch_persist_s": 45.0,
        "nl_sigma_floor_cyc": 0.04,
        "hold_release_cyc": 0.25,
        "refloat_partner_signal": true,
        "no_ratio_upper_bound": true,
        "nl_pair_sigma_test": true,
        "wl_admit_sigma_test": true,
        "third_signal_float": true,
        "ewl_decided_first": true,
        "extra_signals": true,
        "nl_pair_settle_test": true,
        "nl_pair_common_test": true,
        "nl_pair_small_call_odds": true,
        "search_includes_pivot": true,
        "nl_pair_small_call_scope": "conditional",
        "nl_pair_common_scope": "fisher",
        "nl_pair_held_through_reference": true,
        "nl_pair_small_call_given_max_sigma": 3.5,
        "nl_pair_test_floor_cyc": 0.045,
        "nl_pair_test_floor_min_age_s": 480.0,
        "wl_admit_rounding_test": true,
        "wl_rounding_scope": "phase_decidable",
        "wl_rounding_settle_test": true,
        "wl_newcomer_settle_test": true,
        "wl_rounding_receiver_scale": true,
        "wl_rounding_adds": true,
        "gate_alpha": 0.02,
        "log_search_spectrum": true,
        "success_rate_replaces_sigma_gate": true,
        "log_search_candidates": true,
        "third_signal_restart_scope": true,
        "log_search_covariance": true,
        "active_systems": ["GPS", "Galileo"])", "\"state_ambiguity_basis\": \"nl_wl\", "),
        cfg, log, "all"));

    const AmbiguityResolverConfig def;                 // the struct's defaults
    const AmbiguityResolverConfig c = makeAmbiguityResolverConfig(cfg);
    EXPECT_EQ(c.ar_mode, 2);                            EXPECT_NE(c.ar_mode, def.ar_mode);
    EXPECT_DOUBLE_EQ(c.ratio_threshold, 2.5);           EXPECT_NE(c.ratio_threshold, def.ratio_threshold);
    EXPECT_DOUBLE_EQ(c.elevation_mask_ar, 17.0);        EXPECT_NE(c.elevation_mask_ar, def.elevation_mask_ar);
    EXPECT_DOUBLE_EQ(c.hold_variance, 0.002);           EXPECT_NE(c.hold_variance, def.hold_variance);
    EXPECT_EQ(c.min_epochs, 7);                         EXPECT_NE(c.min_epochs, def.min_epochs);
    EXPECT_DOUBLE_EQ(c.max_position_sigma_m, 0.07);     EXPECT_NE(c.max_position_sigma_m, def.max_position_sigma_m);
    EXPECT_DOUBLE_EQ(c.ratio_upper_bound, 5000.0);      EXPECT_NE(c.ratio_upper_bound, def.ratio_upper_bound);
    EXPECT_TRUE(c.wl_only);                             EXPECT_NE(c.wl_only, def.wl_only);
    EXPECT_DOUBLE_EQ(c.wl_only_pseudo_var, 0.0002);     EXPECT_NE(c.wl_only_pseudo_var, def.wl_only_pseudo_var);
    EXPECT_DOUBLE_EQ(c.wl_max_frac, 0.35);              EXPECT_NE(c.wl_max_frac, def.wl_max_frac);
    EXPECT_DOUBLE_EQ(c.min_success_rate, 0.9995);       EXPECT_NE(c.min_success_rate, def.min_success_rate);
    EXPECT_FALSE(c.wl_only_ffr);                        EXPECT_NE(c.wl_only_ffr, def.wl_only_ffr);
    EXPECT_EQ(c.wl_only_min_arc_count, 12);             EXPECT_NE(c.wl_only_min_arc_count, def.wl_only_min_arc_count);
    EXPECT_DOUBLE_EQ(c.wl_only_max_innov_cyc, 0.45);    EXPECT_NE(c.wl_only_max_innov_cyc, def.wl_only_max_innov_cyc);
    EXPECT_DOUBLE_EQ(c.min_arc_info, 2.5);              EXPECT_NE(c.min_arc_info, def.min_arc_info);
    EXPECT_DOUBLE_EQ(c.nl_max_per_pair_frac, 0.12);     EXPECT_NE(c.nl_max_per_pair_frac, def.nl_max_per_pair_frac);
    EXPECT_TRUE(c.nl_iono_free_row);                    EXPECT_NE(c.nl_iono_free_row, def.nl_iono_free_row);
    EXPECT_TRUE(c.enable_partial_ar);                   EXPECT_NE(c.enable_partial_ar, def.enable_partial_ar);
    EXPECT_TRUE(c.wl_from_float);                       EXPECT_NE(c.wl_from_float, def.wl_from_float);
    EXPECT_TRUE(c.wl_branch_check);                     EXPECT_NE(c.wl_branch_check, def.wl_branch_check);
    EXPECT_DOUBLE_EQ(c.wl_branch_persist_s, 45.0);      EXPECT_NE(c.wl_branch_persist_s, def.wl_branch_persist_s);
    EXPECT_DOUBLE_EQ(c.nl_sigma_floor_cyc, 0.04);       EXPECT_NE(c.nl_sigma_floor_cyc, def.nl_sigma_floor_cyc);
    EXPECT_DOUBLE_EQ(c.hold_release_cyc, 0.25);         EXPECT_NE(c.hold_release_cyc, def.hold_release_cyc);
    EXPECT_TRUE(c.refloat_partner_signal);              EXPECT_NE(c.refloat_partner_signal, def.refloat_partner_signal);
    EXPECT_TRUE(c.no_ratio_upper_bound);                EXPECT_NE(c.no_ratio_upper_bound, def.no_ratio_upper_bound);
    EXPECT_TRUE(c.nl_pair_sigma_test);                  EXPECT_NE(c.nl_pair_sigma_test, def.nl_pair_sigma_test);
    EXPECT_TRUE(c.wl_admit_sigma_test);                 EXPECT_NE(c.wl_admit_sigma_test, def.wl_admit_sigma_test);
    EXPECT_TRUE(c.third_signal_float);                  EXPECT_NE(c.third_signal_float, def.third_signal_float);
    EXPECT_TRUE(c.ewl_decided_first);                   EXPECT_NE(c.ewl_decided_first, def.ewl_decided_first);
    EXPECT_DOUBLE_EQ(c.nl_pair_test_floor.cyc, 0.045);  EXPECT_NE(c.nl_pair_test_floor.cyc, def.nl_pair_test_floor.cyc);
    EXPECT_DOUBLE_EQ(c.nl_pair_test_floor.min_age_s, 480.0);
    EXPECT_NE(c.nl_pair_test_floor.min_age_s, def.nl_pair_test_floor.min_age_s);
    EXPECT_TRUE(c.nl_pair_settle_test);                 EXPECT_NE(c.nl_pair_settle_test, def.nl_pair_settle_test);
    EXPECT_TRUE(c.nl_pair_held_through_reference);
    EXPECT_NE(c.nl_pair_held_through_reference, def.nl_pair_held_through_reference);
    EXPECT_TRUE(c.nl_pair_common_test);                 EXPECT_NE(c.nl_pair_common_test, def.nl_pair_common_test);
    EXPECT_EQ(c.nl_pair_common_scope, CommonFractionScope::Fisher);
    EXPECT_NE(c.nl_pair_common_scope, def.nl_pair_common_scope);
    EXPECT_TRUE(c.wl_admit_rounding_test);              EXPECT_NE(c.wl_admit_rounding_test, def.wl_admit_rounding_test);
    EXPECT_EQ(c.wl_rounding_scope, WlRoundingScope::PhaseDecidable);
    EXPECT_NE(c.wl_rounding_scope, def.wl_rounding_scope);
    EXPECT_TRUE(c.wl_rounding_settle_test);             EXPECT_NE(c.wl_rounding_settle_test, def.wl_rounding_settle_test);
    EXPECT_TRUE(c.wl_newcomer_settle_test);             EXPECT_NE(c.wl_newcomer_settle_test, def.wl_newcomer_settle_test);
    EXPECT_TRUE(c.wl_rounding_receiver_scale);          EXPECT_NE(c.wl_rounding_receiver_scale, def.wl_rounding_receiver_scale);
    EXPECT_TRUE(c.wl_rounding_adds);                    EXPECT_NE(c.wl_rounding_adds, def.wl_rounding_adds);
    EXPECT_TRUE(c.nl_pair_small_call_odds);             EXPECT_NE(c.nl_pair_small_call_odds, def.nl_pair_small_call_odds);
    EXPECT_EQ(c.nl_pair_small_call_scope, SmallCallScope::Conditional);
    EXPECT_NE(c.nl_pair_small_call_scope, def.nl_pair_small_call_scope);
    EXPECT_DOUBLE_EQ(c.nl_pair_small_call_given_max_sigma, 3.5);
    EXPECT_NE(c.nl_pair_small_call_given_max_sigma, def.nl_pair_small_call_given_max_sigma);
    EXPECT_TRUE(c.search_includes_pivot);               EXPECT_NE(c.search_includes_pivot, def.search_includes_pivot);
    EXPECT_DOUBLE_EQ(c.gate_alpha, 0.02);               EXPECT_NE(c.gate_alpha, def.gate_alpha);
    EXPECT_TRUE(c.log_search_spectrum);                 EXPECT_NE(c.log_search_spectrum, def.log_search_spectrum);
    EXPECT_TRUE(c.success_rate_replaces_sigma_gate);    EXPECT_NE(c.success_rate_replaces_sigma_gate, def.success_rate_replaces_sigma_gate);
    EXPECT_TRUE(c.log_search_candidates);               EXPECT_NE(c.log_search_candidates, def.log_search_candidates);
    EXPECT_TRUE(c.log_search_covariance);               EXPECT_NE(c.log_search_covariance, def.log_search_covariance);
    EXPECT_TRUE(c.third_signal_restart_scope);          EXPECT_NE(c.third_signal_restart_scope, def.third_signal_restart_scope);
    // The class scales are the engine's to set from the receiver type: the builder leaves them at 1.
    EXPECT_DOUBLE_EQ(c.nl_sigma_scale, 1.0);
    EXPECT_DOUBLE_EQ(c.wl_sigma_scale, 1.0);
    EXPECT_EQ(c.ar_active_systems, (std::vector<std::string>{ "GPS", "Galileo" }));
    EXPECT_EQ(c.state_ambiguity_basis, StateAmbiguityBasis::NlWl);
    EXPECT_NE(c.state_ambiguity_basis, def.state_ambiguity_basis);
}

TEST(AmbiguityResolverSetupTest, TheTwoFieldsTheOtherBuildersDroppedDefaultToTheStructsDefaults) {
    // A run that sets neither builds the resolver it always built.
    LogManager log;
    GnssConfig cfg;
    ASSERT_TRUE(loadJson(json("\"mode\": 1"), cfg, log, "defaults"));
    const AmbiguityResolverConfig def;
    const AmbiguityResolverConfig c = makeAmbiguityResolverConfig(cfg);
    EXPECT_EQ(c.enable_partial_ar, def.enable_partial_ar);
    EXPECT_FALSE(c.enable_partial_ar);
    EXPECT_DOUBLE_EQ(c.min_arc_info, def.min_arc_info);
    EXPECT_DOUBLE_EQ(c.min_arc_info, 0.0);
}

TEST(AmbiguityResolverSetupTest, TheSmallCallScopeIsReadWithItsRule) {
    const auto scopeOf = [](const std::string& body, const std::string& tag) {
        LogManager log;
        GnssConfig cfg;
        EXPECT_TRUE(loadJson(json("\"mode\": 1, " + body), cfg, log, tag));
        return makeAmbiguityResolverConfig(cfg).nl_pair_small_call_scope;
    };
    const std::string rule = "\"nl_pair_sigma_test\": true, \"nl_pair_small_call_odds\": true";
    EXPECT_EQ(scopeOf(rule, "scope_unset"), SmallCallScope::Group);
    EXPECT_EQ(scopeOf(rule + ", \"nl_pair_small_call_scope\": \"group\"", "scope_group"), SmallCallScope::Group);
    EXPECT_EQ(scopeOf(rule + ", \"nl_pair_small_call_scope\": \"call\"", "scope_call"), SmallCallScope::Call);
    EXPECT_EQ(scopeOf(rule + ", \"nl_pair_small_call_scope\": \"conditional\"", "scope_cond"), SmallCallScope::Conditional);
    // Without the rule, or without the pair test the rule itself needs, the scope is inert.
    EXPECT_EQ(scopeOf("\"nl_pair_sigma_test\": true, \"nl_pair_small_call_scope\": \"call\"", "scope_no_rule"),
              SmallCallScope::Group);
    EXPECT_EQ(scopeOf("\"nl_pair_small_call_odds\": true, \"nl_pair_small_call_scope\": \"call\"", "scope_no_pair"),
              SmallCallScope::Group);
}

TEST(AmbiguityResolverSetupTest, AnUnknownSmallCallScopeIsRefused) {
    LogManager log;
    GnssConfig cfg;
    EXPECT_FALSE(loadJson(json("\"mode\": 1, \"nl_pair_sigma_test\": true, \"nl_pair_small_call_odds\": true, "
                               "\"nl_pair_small_call_scope\": \"pooled\""), cfg, log, "scope_unknown"));
}

TEST(AmbiguityResolverSetupTest, ThePairTestFloorIsReadWithItsTest) {
    const auto floorOf = [](const std::string& body, const std::string& tag) {
        LogManager log;
        GnssConfig cfg;
        EXPECT_TRUE(loadJson(json("\"mode\": 1" + body), cfg, log, tag));
        return makeAmbiguityResolverConfig(cfg).nl_pair_test_floor;
    };
    const std::string test = ", \"nl_pair_sigma_test\": true", floor = ", \"nl_pair_test_floor_cyc\": 0.04";
    EXPECT_EQ(floorOf(test, "floor_unset").cyc, 0.0);
    EXPECT_EQ(floorOf(test, "floor_unset_age").min_age_s, 600.0);
    EXPECT_EQ(floorOf(test + floor, "floor_set").cyc, 0.04);
    EXPECT_EQ(floorOf(test + floor, "floor_set_age").min_age_s, 600.0);
    EXPECT_EQ(floorOf(floor, "floor_no_test").cyc, 0.0);
    EXPECT_EQ(floorOf(test + ", \"nl_pair_test_floor_cyc\": -0.04", "floor_negative").cyc, 0.0);
    EXPECT_EQ(floorOf(test + floor + ", \"nl_pair_test_floor_min_age_s\": 0", "floor_any_age").min_age_s, 0.0);
    EXPECT_EQ(floorOf(test + floor + ", \"nl_pair_test_floor_min_age_s\": -1", "floor_bad_age").min_age_s, 600.0);
}

TEST(AmbiguityResolverSetupTest, TheBoundOnTheFitIsReadInTheConditionalScopeOnly) {
    const auto boundOf = [](const std::string& body, const std::string& tag) {
        LogManager log;
        GnssConfig cfg;
        EXPECT_TRUE(loadJson(json("\"mode\": 1, \"nl_pair_sigma_test\": true, " + body), cfg, log, tag));
        return makeAmbiguityResolverConfig(cfg).nl_pair_small_call_given_max_sigma;
    };
    const std::string rule = "\"nl_pair_small_call_odds\": true", bound = ", \"nl_pair_small_call_given_max_sigma\": 3.3";
    const std::string conditional = rule + ", \"nl_pair_small_call_scope\": \"conditional\"";
    EXPECT_EQ(boundOf(conditional, "fit_unset"), 0.0);
    EXPECT_EQ(boundOf(conditional + bound, "fit_set"), 3.3);
    EXPECT_EQ(boundOf(rule + bound, "fit_group"), 0.0);
    EXPECT_EQ(boundOf(rule + ", \"nl_pair_small_call_scope\": \"call\"" + bound, "fit_call"), 0.0);
    EXPECT_EQ(boundOf("\"nl_pair_small_call_scope\": \"conditional\"" + bound, "fit_no_rule"), 0.0);
    EXPECT_EQ(boundOf(conditional + ", \"nl_pair_small_call_given_max_sigma\": -1.0", "fit_negative"), 0.0);
}

TEST(AmbiguityResolverSetupTest, TheCommonFractionScopeIsReadWithItsCondition) {
    const auto scopeOf = [](const std::string& body, const std::string& tag) {
        LogManager log;
        GnssConfig cfg;
        EXPECT_TRUE(loadJson(json("\"mode\": 1, " + body), cfg, log, tag));
        return makeAmbiguityResolverConfig(cfg).nl_pair_common_scope;
    };
    const std::string test = "\"nl_pair_sigma_test\": true, \"nl_pair_common_test\": true";
    EXPECT_EQ(scopeOf(test, "cscope_unset"), CommonFractionScope::Group);
    EXPECT_EQ(scopeOf(test + ", \"nl_pair_common_scope\": \"group\"", "cscope_group"), CommonFractionScope::Group);
    EXPECT_EQ(scopeOf(test + ", \"nl_pair_common_scope\": \"call\"", "cscope_call"), CommonFractionScope::Call);
    EXPECT_EQ(scopeOf(test + ", \"nl_pair_common_scope\": \"fisher\"", "cscope_fisher"), CommonFractionScope::Fisher);
    // Without the condition, or without the pair test the condition itself needs, the scope is inert.
    EXPECT_EQ(scopeOf("\"nl_pair_sigma_test\": true, \"nl_pair_common_scope\": \"fisher\"", "cscope_no_test"),
              CommonFractionScope::Group);
    EXPECT_EQ(scopeOf("\"nl_pair_common_test\": true, \"nl_pair_common_scope\": \"fisher\"", "cscope_no_pair"),
              CommonFractionScope::Group);
}

TEST(AmbiguityResolverSetupTest, AnUnknownCommonFractionScopeIsRefused) {
    LogManager log;
    GnssConfig cfg;
    EXPECT_FALSE(loadJson(json("\"mode\": 1, \"nl_pair_sigma_test\": true, \"nl_pair_common_test\": true, "
                               "\"nl_pair_common_scope\": \"conditional\""), cfg, log, "cscope_unknown"));
}

TEST(AmbiguityResolverSetupTest, AHoldThroughAChangeOfReferenceIsReadWithAnyOfThePairConditions) {
    const auto heldWith = [](const std::string& body, const std::string& tag) {
        LogManager log;
        GnssConfig cfg;
        EXPECT_TRUE(loadJson(json("\"mode\": 1, " + body), cfg, log, tag));
        return makeAmbiguityResolverConfig(cfg).nl_pair_held_through_reference;
    };
    const std::string pair = "\"nl_pair_sigma_test\": true", key = ", \"nl_pair_held_through_reference\": true";
    EXPECT_FALSE(heldWith(pair + ", \"nl_pair_settle_test\": true", "held_unset"));
    EXPECT_TRUE(heldWith(pair + ", \"nl_pair_settle_test\": true" + key, "held_settle"));
    EXPECT_TRUE(heldWith(pair + ", \"nl_pair_common_test\": true" + key, "held_common"));
    EXPECT_TRUE(heldWith(pair + ", \"nl_pair_small_call_odds\": true" + key, "held_small"));
    // Without a condition, or without the pair test the conditions themselves need, it is inert.
    EXPECT_FALSE(heldWith(pair + key, "held_no_condition"));
    EXPECT_FALSE(heldWith("\"nl_pair_settle_test\": true" + key, "held_no_pair"));
}

/// Initialize an engine's resolver with @p ar_body and return what the rt_engine logger said.
struct RealtimeBuild {
    std::string text;
    bool built{ false };
    bool partial{ false };
    double min_arc_info{ -1.0 };
};

RealtimeBuild buildRealtimeResolver(const std::string& ar_body, const std::string& tag) {
    RealtimeBuild out;
    LogManager log;
    const fs::path dir = gnss_test::tempDir() / ("ar_setup_logs_" + tag);
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir, ec);
    spdlog::drop("rt_engine");
    log.initialize(dir, LogLevel::Info);
    std::ostringstream oss;
    log.getLogger("rt_engine")->sinks().push_back(std::make_shared<spdlog::sinks::ostream_sink_mt>(oss));

    GnssConfig cfg;
    const fs::path path = dir / "cfg.json";
    {
        std::ofstream f(path);
        f << json(ar_body);
    }
    if (!cfg.loadFromJson(path, log)) return out;
    RealTimeEngine engine(cfg, log);
    AmbiguityResolverSetupTestAccess::initAmbiguityResolver(engine);
    log.getLogger("rt_engine")->flush();
    out.text = oss.str();
    if (const AmbiguityResolver* r = AmbiguityResolverSetupTestAccess::resolver(engine)) {
        out.built = true;
        out.partial = r->getConfig().enable_partial_ar;
        out.min_arc_info = r->getConfig().min_arc_info;
    }
    spdlog::drop("rt_engine");
    return out;
}

TEST(AmbiguityResolverSetupTest, TheRealtimeResolverNowHonoursPartialArAndTheMaturityGate) {
    const RealtimeBuild b = buildRealtimeResolver(
        "\"mode\": 1, \"enable_partial_ar\": true, \"min_arc_info\": 2.5", "on");
    ASSERT_TRUE(b.built);
    EXPECT_TRUE(b.partial);
    EXPECT_DOUBLE_EQ(b.min_arc_info, 2.5);
    // The existing line is unchanged, and one new line says the two values now reach the resolver.
    EXPECT_NE(b.text.find("Real-time AR enabled: mode=1, wl_only=off, ratio>=3.0, elev_mask=20.0 deg"),
              std::string::npos) << b.text;
    EXPECT_NE(b.text.find("Real-time AR: partial_ar=on, min_arc_info=2.50 now reach the resolver"),
              std::string::npos) << b.text;
}

TEST(AmbiguityResolverSetupTest, TheRealtimeLogIsUnchangedWhenNeitherIsSet) {
    const RealtimeBuild b = buildRealtimeResolver("\"mode\": 1", "off");
    ASSERT_TRUE(b.built);
    EXPECT_FALSE(b.partial);
    EXPECT_DOUBLE_EQ(b.min_arc_info, 0.0);
    EXPECT_NE(b.text.find("Real-time AR enabled: mode=1, wl_only=off, ratio>=3.0, elev_mask=20.0 deg"),
              std::string::npos) << b.text;
    EXPECT_EQ(b.text.find("now reach the resolver"), std::string::npos) << b.text;
}

TEST(AmbiguityResolverSetupTest, NoResolverIsBuiltWithTheModeOff) {
    const RealtimeBuild b = buildRealtimeResolver("\"mode\": 0", "mode0");
    EXPECT_FALSE(b.built);
}

} // namespace
