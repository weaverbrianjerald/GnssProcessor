/**
 * @file SetupProducts.cpp
 * @brief @internal The setup stages of the a priori orbits and clocks and of the ionosphere and code-bias datum inputs.
 *
 * Three stages of kNetworkSetupStages (ApplicationNetworkSetup.cpp), in the order they run.  The a priori is precise
 * (SP3 and CLK), SP3 orbits with the broadcast clock, or broadcast alone (network.apriori_source); a loaded product
 * that would shadow the chosen source is refused.
 */

#include "network/driver/SetupStages.hpp"

#include "atmosphere/GlobalIonosphereMap.hpp"
#include "atmosphere/SphericalHarmonicIonosphere.hpp"
#include "common/Constants.hpp"
#include "common/GnssIdentity.hpp"
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "network/driver/SetupResult.hpp"
#include "network/solve/Sbasis.hpp"            // the broadcast group-delay latch
#include "products/BrdcClockApriori.hpp"
#include "products/BrdcRecordFeed.hpp"
#include "products/LiveEphemerisStore.hpp"
#include "products/ProductCache.hpp"
#include "products/ProductParser.hpp"
#include "products/RinexNavParser.hpp"

#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include <cmath>
#include <cstddef>
#include <filesystem>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

const std::vector<BroadcastEphemeris>& networkSetupNavRecords(const NetworkSetupEnv& env, NetworkSetupResult& setup) {
    if (!setup.nav_records) setup.nav_records = RinexNavParser::parse(env.config.getNavigationPath().string());
    return *setup.nav_records;
}

// The broadcast records of the brdc_rts a priori, staged for the epoch loop's feed (setup.brdc_nav_staged), and the
// refusal of any precise product beside them.
static int stageBroadcastRecords(const NetworkSetupEnv& env, NetworkSetupResult& setup) {
    const GnssConfig& config_ = env.config;
    const std::shared_ptr<spdlog::logger>& log = env.log;
    auto& product_cache = ProductCache::getInstance();
    // Staged broadcast nav records for the progressive
    // LiveEphemerisStore insertion in the epoch loop (brdc_rts only; empty
    // otherwise).  A record's availability is its toc or, under network.brdc_feed transmission,
    // its transmission time plus the switch delay, on the GPS-continuous scale (a BDS toc is
    // native BDT and is shifted to the GPS scale, as LiveEphemerisStore does for toe).  The
    // staging sort (BrdcRecordFeed::stage, below) and the epoch-loop feed
    // (navAvailabilityGpsSeconds) both read brdcFeedGpsSeconds (products/BrdcRecordFeed.hpp), so
    // their orders cannot drift apart.  (replay parity)
    auto& brdc_nav_staged = setup.brdc_nav_staged;

    // The a-priori is broadcast ephemeris, not SP3/CLK.  The records of the RINEX
    // navigation file (networkSetupNavRecords) are fed, from the epoch loop, into the shared
    // LiveEphemerisStore, the store the real-time engine fills from RTCM
    // 1019/1042/1044/1046, so replay resolves satellite orbit and clock through the
    // same code path as a live run (frame consistency, conventions §1 / plan D4).
    // Geometry::getSatellitePV falls back to this store when no SP3 is loaded, and
    // GnssCorrections::getSatelliteClockCorrection supplies the broadcast SV clock
    // (marked broadcast-grade) when no precise CLK covers the epoch, which is the
    // broadcast a-priori this mode needs.
    const std::filesystem::path nav_path = config_.getNavigationPath();
    if (nav_path.empty()) {
        log->error("Network (brdc_rts): network.apriori_source = brdc_rts requires a "
                   "broadcast navigation file, but files.navigation_path is empty. "
                   "Set it, or let PathResolver auto-resolve a BRDC / _MN.rnx file "
                   "covering the observation day.");
        return 1;
    }
    // The records come first, so a per-constellation loaded-satellite summary is available.
    //
    // The whole day is not inserted at once.  LiveEphemerisStore keeps only the
    // current and previous record per satellite (live streaming semantics),
    // so a full-file load would leave each satellite holding its
    // last two records of the day; at any processing epoch more than a fit window
    // (~4 h GPS, ~2 h GAL/BDS) before the end of the day, the staleness guard would
    // then reject every satellite and the producer would degenerate to
    // n_present = 0.  The records are therefore staged, sorted by availability, and
    // fed to the store as the epoch loop advances, so the store's current/previous
    // evolve as they would on a live nav stream.  Under the default rule availability is the
    // GPS-scale toc: the file carries no receipt stamp (RinexNavParser sets received_time = {0,0}).
    // The toc is a rough stand-in for "a live receiver holds this record": a GPS record rolls in
    // about two hours later than live, a Galileo record about eleven minutes earlier, because it is
    // transmitted after its toc (products/BrdcRecordFeed.hpp).  The transmission rule below uses
    // the transmission time the file carries.  (replay parity)
    std::vector<BroadcastEphemeris> nav = networkSetupNavRecords(env, setup);   // a copy: it is sorted below
    std::map<char, std::set<std::string>> nav_by_const;
    for (const auto& e : nav)
        if (!e.satellite.empty())
            nav_by_const[letterOfSat(e.satellite)].insert(e.satellite);
    if (nav.empty()) {
        log->error("Network (brdc_rts): parsed 0 usable broadcast ephemerides from '{}'. "
                   "Cannot form a broadcast a-priori — check the file is a "
                   "RINEX 3/4 navigation file covering the observation day.",
                   nav_path.string());
        return 1;
    }
    // The feed rule (network.brdc_feed, network.brdc_switch_delay_s): by toc (the default, as above), or at the
    // transmission time plus the switch delay, as a live network holds the records of its stream: the network then
    // keeps evaluating and stamping the records it holds until a new record is the switch delay old since its
    // transmission.  BrdcRecordFeed::stage is the one definition the replay's feed also calls; under the
    // transmission rule a record without a transmission time is dropped (counted below).
    setup.brdc_feed_timing.rule    = config_.networkBrdcFeedTransmission() ? BrdcFeedRule::Transmission
                                                                           : BrdcFeedRule::Toc;
    setup.brdc_feed_timing.delay_s = config_.networkBrdcSwitchDelayS();
    const std::size_t n_no_transmission = BrdcRecordFeed::stage(nav, setup.brdc_feed_timing);
    if (setup.brdc_feed_timing.rule == BrdcFeedRule::Transmission)
        log->info("Network (brdc_rts): records are fed at their transmission time plus a switch delay of {:.0f} s "
                  "(network.brdc_feed transmission); {} records without a transmission time are dropped.",
                  setup.brdc_feed_timing.delay_s, n_no_transmission);
    brdc_nav_staged = std::move(nav);
    // One Galileo message (network.brdc_galileo_source fnav): the store accepts the F/NAV records only, so the
    // a priori clock is the (E1, E5a) one; the S line names the source for the users of the product.
    if (config_.networkBrdcGalileoFnav()) {
        LiveEphemerisStore::getInstance().setGalileoSource(LiveEphemerisStore::GalileoNavSource::FNav);
        std::size_t n_fnav = 0, n_gal = 0;
        for (const auto& e : brdc_nav_staged)
            if (e.system == System::Galileo) { ++n_gal; if (LiveEphemerisStore::isGalileoFnav(e)) ++n_fnav; }
        log->info("Network (brdc_rts): Galileo source F/NAV: {} of the {} Galileo records are F/NAV and are fed; "
                  "the store ignores the rest.", n_fnav, n_gal);
    }
    {
        std::size_t n_sats = 0;
        std::string summary;
        for (const auto& kv : nav_by_const) {
            n_sats += kv.second.size();
            summary += fmt::format("{}{}={}", summary.empty() ? "" : " ",
                                   kv.first, kv.second.size());
        }
        log->info("Network (brdc_rts): broadcast a-priori staged from '{}' — {} records, "
                  "{} satellites [{}]; fed to LiveEphemerisStore progressively by {} "
                  "(live-arrival replay).", nav_path.filename().string(),
                  brdc_nav_staged.size(), n_sats, summary,
                  brdcFeedRuleName(setup.brdc_feed_timing.rule));
    }
    // Any precise product loaded in brdc_rts is an unsupported combination and is
    // refused rather than masked (to revisit when the RTS-orbit seam, plan D9, lands).
    // The orbit cache and the clock cache must both be empty: a precise SP3 shadows
    // the broadcast a-priori through getSatellitePV node interpolation, and a precise
    // CLK shadows the broadcast clock in getSatelliteClockCorrection (interpolateClock
    // takes precedence over the broadcast fallback for covered epochs, giving
    // used_broadcast = false, not broadcast-grade).  Either one alone splits the
    // orbit/clock frame with nothing to flag it: the estimated C0 becomes a delta
    // against the wrong baseline while its stamped IODE still names the broadcast
    // ephemeris, so the consumer reconstructs brdc(iode) + C0 and is wrong at the
    // metre level.  The gate therefore tests the orbit count or the clock count; the
    // orbit count alone would pass a CLK-without-SP3 product set.
    if (product_cache.getOrbitCount() > 0 || product_cache.getClockCount() > 0) {
        log->error("Network (brdc_rts): precise products are loaded alongside "
                   "apriori_source = brdc_rts ({} SP3 orbit node(s), {} CLK sample(s)). This "
                   "combination is not supported — a precise orbit/clock would shadow the "
                   "broadcast a-priori (a silent orbit/clock frame split). Remove the SP3/CLK "
                   "product paths, or use apriori_source = sp3.",
                   product_cache.getOrbitCount(), product_cache.getClockCount());
        return 1;
    }
    return 0;
}

// The product cache and, under brdc_rts, the staged broadcast records.
int networkSetupAprioriProducts(const NetworkSetupEnv& env, NetworkSetupResult& setup) {
    LogManager& log_manager_ = env.log_manager;
    ProductParser* const product_parser_ = &env.product_parser;
    const std::shared_ptr<spdlog::logger>& log = env.log;

    // --- Phase 3: products + cache for geometry -----------------------------
    product_parser_->loadProducts();
    auto& product_cache = ProductCache::getInstance();
    if (!product_cache.loadProducts(*product_parser_, log_manager_)) {
        log->error("Network: failed to load the product cache; set logging.enable_product_cache true to see why");
        return 1;
    }
    log->info("Network: product cache loaded — {} orbits, {} clocks",
              product_cache.getOrbitCount(), product_cache.getClockCount());
    if (setup.brdc_rts) return stageBroadcastRecords(env, setup);
    if (product_cache.getOrbitCount() == 0) {
        // sp3 mode (default): the precise orbit cache is the a-priori, so it must hold orbits.
        log->error("Network: no orbit data available; cannot compute satellite geometry. "
                   "This a priori source takes orbits from SP3 files, never from files.navigation_path: put the "
                   "*.SP3 files of the observation day into <files.internal_data_root>/<YYYY-DOY>/products, or in "
                   "production mode let data_download fetch them.");
        return 1;
    }
    return 0;
}

// The native broadcast clock a priori (network.apriori_source sp3_brdc_clock).
int networkSetupBroadcastClock(const NetworkSetupEnv& env, NetworkSetupResult& setup) {
    const GnssConfig& config_ = env.config;
    const std::shared_ptr<spdlog::logger>& log = env.log;
    auto& product_cache = ProductCache::getInstance();

    // Broadcast clock a priori (network.apriori_source sp3_brdc_clock): SP3 orbits (required by
    // networkSetupAprioriProducts) and the broadcast clock of the navigation file, with no CLK product.  A loaded
    // CLK would shadow the broadcast clock silently (interpolateClock takes precedence in
    // getSatelliteClockCorrection), so it is refused, as brdc_rts refuses one.  The selector is built here for every
    // GPS satellite of the file, and every Galileo one when Galileo is active, from 00:00 of the observation day
    // (a fixed origin: the level is an ignition draw, and a run-start origin would change
    // every satellite's level by its first step), so a warm resume recomputes the same
    // table.  GPS and Galileo: Galileo's I/NAV and F/NAV records carry different clock
    // pairs and the transmission-time rule over both would alternate between them, so
    // only the F/NAV records (the (E1, E5a) clock) are kept (BrdcClockApriori::aprioriRecords).
    if (config_.networkAprioriBrdcClock()) {
        if (product_cache.getClockCount() > 0) {
            log->error("Network: {} CLK sample(s) are loaded under "
                       "network.apriori_source sp3_brdc_clock.  A CLK product would shadow the "
                       "broadcast clock (a silent clock frame split); use a data root without "
                       "CLK files (e.g. runs/_scl_data_nbp) or apriori_source sp3.",
                       product_cache.getClockCount());
            return 1;
        }
        bool brdc_galileo = false;
        for (const std::string& sys : config_.getActiveSystems()) {
            if (sys == systemName(System::Galileo)) {
                brdc_galileo = true;
            } else if (sys != systemName(timeReferenceSystem())) {
                log->error("Network: network.apriori_source sp3_brdc_clock takes GPS and "
                           "Galileo (processing.active_systems names '{}').", sys);
                return 1;
            }
        }
        const std::filesystem::path nav_path = config_.getNavigationPath();
        if (nav_path.empty()) {
            log->error("Network: network.apriori_source sp3_brdc_clock requires a "
                       "broadcast navigation file (files.navigation_path is empty).");
            return 1;
        }
        std::vector<BroadcastEphemeris> nav =
            BrdcClockApriori::aprioriRecords(networkSetupNavRecords(env, setup), brdc_galileo);
        if (nav.empty()) {
            log->error("Network: parsed 0 GPS{} broadcast records from '{}'.",
                       brdc_galileo ? " or Galileo F/NAV" : "", nav_path.string());
            return 1;
        }
        const double origin_s = BrdcClockApriori::dayOrigin(setup.window_t0_s);
        setup.brdc_apriori = std::make_unique<BrdcClockApriori>(
            std::move(nav), origin_s, setup.window_t1_s, BrdcSelectRule::Ttom);
        const auto& bs = setup.brdc_apriori->stats();
        log->info("Network: native broadcast clock a priori from '{}' (rule ttom): "
                  "{} {} records, {} selectable (healthy, with a transmission time), {} "
                  "unhealthy, {} without a transmission time; {} satellites; offset table from "
                  "tow {:.0f} to {:.0f}: {} cut-overs, O range [{:.4f}, {:.4f}] m.",
                  nav_path.filename().string(), bs.n_records,
                  brdc_galileo ? "GPS and Galileo F/NAV" : "GPS", bs.n_staged, bs.n_unhealthy,
                  bs.n_no_ttom, bs.n_sats, std::fmod(bs.origin_s, 604800.0),
                  std::fmod(bs.end_s, 604800.0), bs.n_switches, bs.offset_min_m,
                  bs.offset_max_m);
        if (bs.n_staged == 0) {
            log->error("Network: no selectable broadcast record in '{}'.",
                       nav_path.string());
            return 1;
        }
    }
    return 0;
}

// The network's own spherical-harmonic ionosphere field, of one or two shells (network.estimate_iono_sh).
static void setupShIonosphere(const NetworkSetupEnv& env, NetworkSetupResult& setup) {
    const GnssConfig& config_ = env.config;
    const std::shared_ptr<spdlog::logger>& log = env.log;

    auto& sh_model = setup.sh_model;
    const GlobalVtecShConfig& shc = config_.getGlobalVtecShConfig();
    sh_model = std::make_unique<SphericalHarmonicIonosphere>(shc.max_degree);
    log->info("Network (SH-iono): co-estimating own global SH-VTEC field — degree {} "
              "({} coeffs), shell {:.0f} km, {} longitude; external GIM NOT loaded.",
              sh_model->maxDegree(), sh_model->numCoeffs(), shc.layer_height_km,
              shc.sun_fixed ? "sun-fixed" : "geographic");
    // Second thin shell of the dual-layer field (Iono-2, mechanism A).
    if (shc.layer2_max_degree > 0) {
        setup.sh_model2 =
            std::make_unique<SphericalHarmonicIonosphere>(shc.layer2_max_degree);
        log->info("Network (Iono-2): dual-layer field — second shell degree {} "
                  "({} coeffs) at {:.0f} km; pin rows sum both shells.",
                  setup.sh_model2->maxDegree(), setup.sh_model2->numCoeffs(),
                  shc.layer2_height_km);
    }
    // Echo the a₀₀ physical band that the per-epoch divergence warning uses (T1a).
    if (shc.a00_warn_low_tecu < shc.a00_warn_high_tecu)
        log->info("Network (SH-iono): a₀₀ physical band [{:.1f}, {:.1f}] TECU — a per-epoch "
                  "WARN fires if the estimated mean VTEC leaves it (field-divergence probe).",
                  shc.a00_warn_low_tecu, shc.a00_warn_high_tecu);
    else
        log->info("Network (SH-iono): a₀₀ physical-band WARN disabled (low ≥ high).");
}

// --- Latch the broadcast group delays once, for the right-hand side of the geometry-free pin ---
// The navigation message is signal in space, not an external product, so reading
// it here does not bring back the dependence on external data that the self-contained datum removed.
// It is read independently of `brdc_rts` (that mode concerns the orbit/clock
// a-priori; this is a datum value) and latched: T_GD is a hardware constant the
// control segment updates rarely, and a datum that moved mid-run would step the
// emitted code biases and the estimable ionosphere together with nothing on the
// wire declaring it.  The per-satellite spread across the navigation file's
// records is measured and reported, so a satellite whose T_GD changed is visible
// instead of being averaged away.
static int latchGroupDelays(const NetworkSetupEnv& env, NetworkSetupResult& setup) {
    const GnssConfig& config_ = env.config;
    const std::shared_ptr<spdlog::logger>& log = env.log;

    const std::filesystem::path nav_path = config_.getNavigationPath();
    if (nav_path.empty()) {
        log->error("Network (RF-0c): network.sat_gf_datum = broadcast_tgd needs a "
                   "broadcast navigation file for the group delays, but "
                   "files.navigation_path is empty.  Set it, let PathResolver "
                   "auto-resolve a BRDC / _MN.rnx covering the day, or use "
                   "sat_gf_datum = zero (which needs no navigation data).");
        return 1;
    }
    const std::vector<BroadcastEphemeris>& nav = networkSetupNavRecords(env, setup);
    // Latch the value in force during the processing window, not the file's first
    // record: the first record is the value in force when the file starts, which is
    // right only for a run that starts there.  The rule and its reasons are in
    // NetworkSbasis::latchBroadcastGroupDelays, beside the pair rule it feeds.  Under
    // network.sat_gf_latch = start, the records a producer started live holds at its
    // start (NetworkSbasis::latchBroadcastGroupDelaysAtStart): the latch then does not
    // depend on how long the run is.
    const bool latch_at_start =
        config_.getNetworkConfig().sat_gf_latch == NetworkSatGfLatch::Start;
    const NetworkSbasis::GroupDelayLatch latch =
        latch_at_start ? NetworkSbasis::latchBroadcastGroupDelaysAtStart(nav, setup.window_t0_s)
                       : NetworkSbasis::latchBroadcastGroupDelays(nav, setup.window_t0_s,
                                                                  setup.window_t1_s);
    if (latch.sats.empty()) {
        log->error("Network (RF-0c): parsed 0 usable broadcast ephemerides from "
                   "'{}' — no group delays, so every satellite's geometry-free "
                   "datum would silently fall back to zero and the run would claim "
                   "a physical datum it does not have.  Check the file is a RINEX "
                   "3/4 navigation file covering the observation day, or use "
                   "sat_gf_datum = zero.", nav_path.string());
        return 1;
    }
    double worst_spread_m = 0.0;
    std::string worst_sat, zeros, changed, all_unhealthy;
    int n_zero = 0, n_changed = 0;
    for (const auto& [sat, g] : latch.sats) {
        setup.sat_gf_target_m[sat] = Constants::SPEED_OF_LIGHT * g.value_s;
        if (g.value_s == 0.0) {
            ++n_zero;
            zeros += (zeros.empty() ? "" : " ") + sat;
        }
        const double sp = Constants::SPEED_OF_LIGHT * g.spread_file_s;
        if (sp > worst_spread_m) { worst_spread_m = sp; worst_sat = sat; }
        if (g.value_s != g.first_s) {
            ++n_changed;
            changed += fmt::format("{}{} {:+.4f} m", changed.empty() ? "" : ", ", sat,
                                   Constants::SPEED_OF_LIGHT * (g.value_s - g.first_s));
        }
        if (g.reason == NetworkSbasis::GroupDelayLatchReason::AllUnhealthy
            || g.reason == NetworkSbasis::GroupDelayLatchReason::AllUnhealthyInForceAtStart
            || g.reason == NetworkSbasis::GroupDelayLatchReason::AllUnhealthyAtStart
            || g.reason == NetworkSbasis::GroupDelayLatchReason::AllUnhealthyFirstSighting)
            all_unhealthy += (all_unhealthy.empty() ? "" : " ") + sat;
    }
    if (latch_at_start) {
        log->info("Network (RF-0c): latched broadcast group delays for {} satellite(s) from '{}' ({} "
                  "record(s) scanned) at the producer's start, TOW {:.1f} (network.sat_gf_latch = start): "
                  "each satellite's record in force among those transmitted by then (the transmission "
                  "time, else the clock epoch), the healthy ones first, Galileo's F/NAV (E1, E5a) "
                  "records preferred; no later record and no window end enter.  Satellites: {} at the "
                  "start, {} at their first sighting after it, {} with no healthy record when latched "
                  "({}).  Records set aside: {} transmitted after the latch, {} unhealthy, {} Galileo "
                  "I/NAV.  {} satellite(s) latched at exactly 0 ({}).  {} satellite(s) differ from the "
                  "file's first record{}{}.  Largest within-day |c*dT_GD| {:.4f} m{}; one value for "
                  "the producer's life, carried across a resume by the chain-memory restore.",
                  setup.sat_gf_target_m.size(), nav_path.filename().string(), nav.size(),
                  std::fmod(setup.window_t0_s, 604800.0), latch.n_in_force, latch.n_first_sighting,
                  latch.n_all_unhealthy, all_unhealthy.empty() ? "none" : all_unhealthy,
                  latch.not_yet_transmitted, latch.dropped_unhealthy, latch.dropped_inav, n_zero,
                  zeros.empty() ? "none" : zeros, n_changed, changed.empty() ? "" : ": ", changed,
                  worst_spread_m, worst_sat.empty() ? std::string{} : fmt::format(" (on {})", worst_sat));
    } else {
        log->info("Network (RF-0c): latched broadcast group delays for {} "
                  "satellite(s) from '{}' ({} record(s) scanned) over the processing window "
                  "[TOW {:.1f}, TOW {:.1f}): the low median of each satellite's healthy "
                  "records whose clock epoch lies in the window, Galileo's F/NAV (E1, E5a) "
                  "records preferred.  Satellites: {} on the window rule, {} on the healthy "
                  "record in force at the window start, {} with no healthy record at all "
                  "(latched by the same rule over all their records: {}).  Records set "
                  "aside: {} unhealthy, {} Galileo I/NAV, {} outside the window.  {} "
                  "satellite(s) latched at exactly 0 ({}; a real value, one broadcast step "
                  "is 0.233 ns).  {} satellite(s) differ from the file's first record, the "
                  "pre-OWD latch{}{}.  Largest within-day |c*dT_GD| {:.4f} m{}; one value "
                  "per run, so the datum cannot churn.",
                  setup.sat_gf_target_m.size(), nav_path.filename().string(), nav.size(),
                  std::fmod(setup.window_t0_s, 604800.0),
                  std::fmod(setup.window_t1_s, 604800.0),
                  latch.n_window, latch.n_in_force, latch.n_all_unhealthy,
                  all_unhealthy.empty() ? "none" : all_unhealthy,
                  latch.dropped_unhealthy, latch.dropped_inav, latch.outside_window,
                  n_zero, zeros.empty() ? "none" : zeros, n_changed,
                  changed.empty() ? "" : ": ", changed, worst_spread_m,
                  worst_sat.empty() ? std::string{}
                                    : fmt::format(" (on {})", worst_sat));
    }
    return 0;
}

// The external ionosphere map of the legacy code-bias datum.
static int loadIonosphereMap(const NetworkSetupEnv& env, bool brdc_rts) {
    const GnssConfig& config_ = env.config;
    LogManager& log_manager_ = env.log_manager;
    const std::shared_ptr<spdlog::logger>& log = env.log;
    std::unique_ptr<GlobalIonosphereMap>& gim_ = env.gim;   // written

    // A second guard: the external-GIM code-bias path is post-processing-only
    // (a GIM is a daily product, unavailable to the self-sufficient brdc_rts service).
    // The load-time validation accepts brdc_rts + estimate_sat_code_bias + !estimate_iono_sh only with
    // w6_iono_constraint none and the bias pinned at the broadcast group delay, which does not come here, so reaching
    // this branch in brdc_rts means that check was bypassed; refuse rather than load a GIM the service cannot have.
    if (brdc_rts) {
        log->error("Network (brdc_rts): reached the external-GIM code-bias path, which is "
                   "post-processing-only. Set network.estimate_iono_sh = true to co-estimate "
                   "the ionosphere field, or disable network.estimate_sat_code_bias "
                   "(this combination should have been rejected at config load).");
        return 1;
    }
    gim_ = std::make_unique<GlobalIonosphereMap>(
        config_.getProductPath("INX").string(), log_manager_);
    if (!gim_->isLoaded()) {
        log->error("Network (W6): network.estimate_sat_code_bias is on but no usable IONEX "
                   "GIM was resolved (looked for a .INX under the date's products/). The "
                   "satellite code bias is unobservable without the GIM ionosphere "
                   "constraint — supply a GIM (same analysis centre as the orbits/clocks for "
                   "bias consistency), enable network.estimate_iono_sh to co-estimate the "
                   "field instead, or disable estimate_sat_code_bias.");
        return 1;
    }
    log->info("Network (W6): GIM loaded for the satellite code-bias ionosphere constraint "
              "(common-mode-free per-constellation weighting).");
    return 0;
}

// What fixes the ionosphere and code-bias datum: the SH field, the broadcast group delays or the GIM.
int networkSetupIonoAndCodeBias(const NetworkSetupEnv& env, NetworkSetupResult& setup) {
    const GnssConfig& config_ = env.config;
    const std::shared_ptr<spdlog::logger>& log = env.log;

    // --- Phase 3b: ionosphere and code-bias datum inputs (W6) ----------------
    // The satellite DCB (geometry-free code bias) is co-linear with each station's
    // free per-(rx,sat) slant ionosphere until a constraint or a datum imposes
    // between-satellite structure; without one the satellite DCBs stay in the null
    // space and the rank gate withholds every epoch.  The branches below are
    // exclusive and are tested in this order:
    //   - network.estimate_iono_sh: the network co-estimates its own SH-VTEC field
    //     and loads no GIM.
    //   - network.estimate_sat_code_bias with network.w6_iono_constraint = none
    //     (self-contained posture): no ionosphere constraint; the code-bias datum is each satellite's pins
    //     (ionosphere-free; geometry-free by network.sat_gf_datum) and a sum-to-zero row per channel they leave open.
    //   - network.estimate_sat_code_bias otherwise (legacy W6): the IONEX GIM is
    //     loaded and networkAppendGimIonoRows folds a common-mode-free
    //     pseudo-observation per station, so a missing GIM is a hard error.
    // The external GIM and the SH field are therefore never both applied.
    if (config_.estimateNetworkIonoSh()) {
        setupShIonosphere(env, setup);
    } else if (config_.estimateNetworkSatCodeBias()
               && config_.getNetworkConfig().w6_iono_constraint
                      == NetworkW6IonoConstraint::None) {
        // The self-contained code-bias datum (network.w6_iono_constraint = none).
        // Each satellite's geometry-free bias is left to network.sat_gf_datum: free (none, the default), with the
        // per-(constellation, signal) sum-to-zero rows realizing the IGS convention, or pinned per satellite at zero
        // or at the broadcast group delay latched below.  Reachable under processing.frequency_mode = dual.
        //
        // No GIM is loaded and no error is raised.  `gim_` stays null, so
        // networkAppendGimIonoRows returns immediately and the per-LOS slant ionosphere
        // floats on its own; the loader has already forced
        // estimation.ionosphere_weighting off, so no ionosphere constraint is left armed.
        log->info("Network (W6/no-constraint, RF-0b): NO ionosphere constraint and NO external "
                  "GIM — free per-LOS slant delays, with the satellite code-bias datum carried "
                  "by the per-satellite ionosphere-free pin plus the per-(constellation, signal) "
                  "SUM-TO-ZERO rows (IGS Sum_s DCB^s = 0).  The geometry-free lump is absorbed "
                  "by the ionosphere, so the emitted ionosphere and code biases must be applied "
                  "by a consumer AS A PAIR.  The between-satellite geometry-free split is "
                  "PRIOR-determined here, not data-determined: check the null-space gate's "
                  "observed-vs-declared and the run-end W6-IONO-NONE counter.");
        if (config_.getNetworkConfig().sat_gf_datum == NetworkSatGfDatum::BroadcastTgd)
            return latchGroupDelays(env, setup);
    } else if (config_.estimateNetworkSatCodeBias()) {
        return loadIonosphereMap(env, setup.brdc_rts);
    }
    return 0;
}

}  // namespace GnssProcessor
