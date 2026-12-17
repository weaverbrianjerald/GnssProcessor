/**
 * @file ApplicationConsumerReplay.cpp
 * @brief Consumer-only replay driver: position-domain grading of a network
 *        product stream that is already written to disk, with no producer solve.
 *
 * The in-process closed-loop harness (`ApplicationNetworkSetup` +
 * `networkEmitStore`) measures whether the user engine recovers integers from
 * the network products, but only while the producer runs, at producer cost.
 * This driver grades the position-domain consequence of an existing product
 * file, per hour, at the cost of a single-station consumer run.
 *
 * It re-wires the harness rather than re-implementing it; every consumer-side
 * decision is the harness's:
 *
 *   harness                         | replay (here)
 *   --------------------------------|-------------------------------------
 *   consumer config                 | GnssConfig::deriveClosedLoopConsumerConfig()   (same call)
 *   consumer engine                 | RealTimeEngine + setSsrStore(owned store)      (same call)
 *   per-epoch observations          | MultiRinexSync over a one-station roster       (same class)
 *   per-epoch store fill            | NetworkProductReader::replay from the file     (vs emitter.emitToStore)
 *   trace                           | closed_loop_trace.csv, identical columns       (same schema)
 *   per-satellite trace             | closed_loop_sat_trace.csv, same formatter      (network.trace_consumer_sat)
 *
 * Because the store is filled through `NetworkProductReader::replay`, the
 * consumer sees the recorded stream's discontinuity counters reconstructed
 * exactly (the replay's deterministic recompute plus adoption of the serialized
 * counters), i.e. a byte-faithful reconstruction of what a live tail
 * consumer would have received.
 *
 * Out of scope: running the joint estimator, touching the producer's snapshot or
 * fingerprint, emitting any product, and supplying the in-process SH-VTEC slant
 * iono.  That channel has no wire record, so a file consumer cannot receive it;
 * `consume_network_iono` draws a warning and is left inert.
 *
 * Armed by @c network.closed_loop.replay_products_path; @c runNetwork
 * short-circuits here before any producer setup.
 */

#include "app/Application.hpp"

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "config/UserCarryConfig.hpp"        // the outage bound and the network interval (card U1S)
#include "config/UserZwdPriorConfig.hpp"     // zwd_prior_source (card RGW)
#include "network/solve/Sbasis.hpp"   // kWindUpYawModelId (wind-up model revision pin)
#include "logging/LogManager.hpp"
#include "math/Coordinates.hpp"
#include "math/TimeUtils.hpp"
#include "products/NetworkProductEmitter.hpp"
#include "products/NetworkProductIO.hpp"
#include "products/BrdcClockApriori.hpp"     // the native wire's broadcast feed
#include "products/BrdcRecordFeed.hpp"       // the broadcast orbit and clock wire's feed (brdc_rts)
#include "products/LiveEphemerisStore.hpp"
#include "products/ProductCache.hpp"
#include "products/ProductParser.hpp"
#include "products/RinexNavParser.hpp"
#include "products/SsrCorrectionStore.hpp"
#include "realtime/ArObserve.hpp"
#include "realtime/ConsumerSatTrace.hpp"
#include "realtime/ConsumerTrace.hpp"
#include "realtime/NetworkEpochHandover.hpp"   // the handover of network epochs (card RGW version 2)
#include "realtime/RealTimeEngine.hpp"
#include "rinex/MultiRinexSync.hpp"

#include <Eigen/Dense>
#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <deque>
#include <set>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace GnssProcessor {

namespace {

/// One hour-band accumulator for the position-domain grading.  The series is
/// reported as level bands per hour, not as a fitted slope, because refits over
/// different windows of this series give slopes of both signs.
struct HourBand {
    std::size_t n{0};
    double sum{0.0};
    double min{std::numeric_limits<double>::max()};
    double max{-std::numeric_limits<double>::max()};
    std::vector<double> vals;   ///< kept for the median / p95 (about 120 rows per hour at 30 s)

    void add(double v) {
        ++n; sum += v;
        min = std::min(min, v);
        max = std::max(max, v);
        vals.push_back(v);
    }
    double mean() const { return n ? sum / static_cast<double>(n) : 0.0; }
    double quantile(double q) {
        if (vals.empty()) return 0.0;
        std::sort(vals.begin(), vals.end());
        const double pos = q * static_cast<double>(vals.size() - 1);
        const std::size_t lo = static_cast<std::size_t>(std::floor(pos));
        const std::size_t hi = static_cast<std::size_t>(std::ceil(pos));
        const double frac = pos - static_cast<double>(lo);
        return vals[lo] * (1.0 - frac) + vals[hi] * frac;
    }
};

} // namespace

int Application::runConsumerReplay() {
    auto log = log_manager_.getLogger("main_log");
    const auto& nc = config_.getNetworkConfig();
    const ClosedLoopConfig& cl = nc.closed_loop;

    log->info("=== Q5 consumer replay: '{}' vs product file '{}' ===",
              cl.station.name, cl.replay_products_path);

    // --- Validate the consumer station ---------------------------------------
    // Same three requirements as the live harness (name + rinex_path + truth
    // ECEF); without truth there is nothing to grade against, so this is fatal
    // here rather than a "disable the harness" degrade.
    if (cl.station.name.empty() || cl.station.rinex_path.empty()
        || !cl.station.has_position) {
        log->error("Consumer replay: network.closed_loop.station is incomplete — it needs "
                   "name + rinex_path + position_ecef (the truth coordinates the position "
                   "error is graded against).");
        return 1;
    }
    if (!std::filesystem::exists(cl.replay_products_path)) {
        log->error("Consumer replay: product file '{}' does not exist.",
                   cl.replay_products_path);
        return 1;
    }
    if (!std::filesystem::exists(cl.station.rinex_path)) {
        log->error("Consumer replay: consumer RINEX '{}' does not exist.",
                   cl.station.rinex_path.string());
        return 1;
    }
    if (cl.consume_network_iono)
        log->warn("Consumer replay: closed_loop.consume_network_iono is on, but the SH-VTEC "
                  "slant iono is an IN-PROCESS supply with no product-wire record — a file "
                  "replay cannot receive it.  The setting is INERT here (the consumer floats "
                  "its own iono); this arm is therefore not comparable to an in-process "
                  "iono-supplied harness run.");

    // --- Phase 1: resolve products (SP3/CLK/ATX/BIA/nav) ---------------------
    // The consumer's a-priori orbit (and, when consume_network_clock is off, its
    // clock) is the precise product the producer used; resolveData fills those
    // paths exactly as the producer path does.
    if (!resolveData())
        log->warn("Consumer replay: resolveData() failed; relying on explicit product / "
                  "navigation paths in the config.");

    // --- Phase 2: read the product stream ------------------------------------
    // Batch read (not the tail): the file is complete and finite, and a
    // from-the-start read is what makes every discontinuity counter exact.
    SbasisContract file_contract{};
    bool products_ok = false;
    // Collect the H heartbeats as well.  The batch read otherwise skips every H
    // record, and the consumer's producer-status channel (logProducerStatus)
    // would receive nothing in replay; only the live tail surfaces them on its
    // own.
    std::vector<NetworkProducerStatus> statuses;
    const auto records =
        NetworkProductReader::read(cl.replay_products_path, &file_contract, &products_ok,
                                   &statuses);
    if (records.empty()) {
        log->error("Consumer replay: product file '{}' yielded 0 epochs.",
                   cl.replay_products_path);
        return 1;
    }
    if (!products_ok)
        log->warn("Consumer replay: product file '{}' had malformed line(s); parsing "
                  "continued past them ({} epochs recovered).",
                  cl.replay_products_path, records.size());
    log->info("Consumer replay: {} product epochs parsed, tow {:.1f} → {:.1f} (week {}), "
              "S-contract {}.",
              records.size(), records.front().epoch.epoch_time.tow,
              records.back().epoch.epoch_time.tow,
              records.front().epoch.epoch_time.week,
              file_contract.present ? "present (v2)" : "ABSENT (v1 file — replay uses "
                                                       "default emitter parameters)");
    if (file_contract.present)
        log->info("Consumer replay: contract — datum receiver '{}', apriori '{}', "
                  "disc threshold {:.4f} m, cbjump {}, clock_disc {}, wind-up mode {}.",
                  file_contract.decl.reference_receiver_id,
                  file_contract.apriori_product_id, file_contract.disc_threshold_m,
                  file_contract.code_bias_jump_test ? "on" : "off",
                  file_contract.emit_clock_disc ? "on" : "off",
                  file_contract.windup_mode.empty() ? "undeclared"
                                                    : "'" + file_contract.windup_mode + "'");

    // Contract interlock (mirrors ApplicationRealtime's checkConsumerContract).
    // The expectation takes the file's own contract with the clock pivot cleared,
    // then pins the wind-up model revision to the one this binary implements and
    // the wind-up mode to the one this consumer runs.  The comparison therefore
    // checks only the conventions the code and the consumer's configuration fix,
    // not the ones the operator chooses.  This driver grades already-written product
    // streams, so it is the path most exposed to products written before the
    // wind-up sign fix (windup_id "nominal": satellite clocks and phase biases
    // that absorbed +2*phi_wu).  Replaying one into a corrected consumer is a
    // phase-frame mismatch that degrades integer recovery and would be
    // misattributed to product quality unless it is named here.  A mismatch
    // warns and does not abort, so a legacy leg can still be graded on purpose,
    // but not silently.
    //
    // The wind-up mode (off, fractional, accumulated) is a second, independent
    // convention: the same construction applied in another mode is another phase
    // frame, by whole cycles per satellite and signal, which the consumer's float
    // ambiguities absorb with no residual trace.  The consumer's mode is read from
    // its own configuration; the closed-loop derivation below copies that
    // configuration, so the derived consumer runs the same mode.  A wire written
    // before the product declared its mode cannot be verified and is reported as
    // such, not refused.
    if (file_contract.present) {
        SbasisContract replay_expectation = file_contract;
        replay_expectation.decl.clock_pivot_sat.clear();   // pivots evolve
        replay_expectation.decl.windup_yaw_model_id = kWindUpYawModelId;
        replay_expectation.windup_mode = windUpModeOf(config_);
        std::vector<std::string> mismatches;
        if (NetworkProductReader::checkContract(file_contract, replay_expectation,
                                                &mismatches)) {
            log->info("Consumer replay: S-basis contract verified (windup model '{}', "
                      "wind-up mode {}).",
                      file_contract.decl.windup_yaw_model_id,
                      file_contract.windup_mode.empty()
                          ? "undeclared by the wire, unverified; this consumer runs '" +
                                replay_expectation.windup_mode + "'"
                          : "'" + file_contract.windup_mode + "'");
        } else {
            std::string joined;
            for (const auto& m : mismatches) {
                if (!joined.empty()) joined += "; ";
                joined += m;
            }
            log->warn("Consumer replay: S-basis contract MISMATCH — the product was "
                      "emitted under a different convention than this binary "
                      "implements; the replayed frame is incompatible and every "
                      "position/AR grade downstream is confounded.  Continuing "
                      "anyway (legacy-leg grading), but do NOT read this run as a "
                      "product-quality measurement.  {}",
                      joined);
        }
    } else {
        // A wire without the S line is refused unless
        // network.replay_allow_undeclared_wire is set.  Without the
        // contract the replay emitter falls back to the defaults, which include no
        // clock-discontinuity channel, so the replay cannot reproduce the producer's
        // declarations and diverges from the in-process consumer.  A legacy leg can
        // still be graded, with a warning.
        std::string why;
        if (!NetworkProductReader::admitsWire(file_contract, nc.replay_allow_undeclared_wire,
                                              &why)) {
            log->error("Consumer replay: '{}': {}", cl.replay_products_path, why);
            return 1;
        }
        log->warn("Consumer replay: product file carries no S-basis contract (v1 "
                  "wire) — conventions are UNVERIFIABLE, including the carrier-"
                  "phase wind-up model revision (this binary: '{}').  A pre-fix "
                  "product is indistinguishable here.", kWindUpYawModelId);
        log->warn("Consumer replay: {}", why);
    }

    // --- A native broadcast-clock wire ------------------------------
    // Under an S line "sp3+brdc:<SP3>|<nav>|ttom" every C record refers to the stamped
    // broadcast ephemeris (iode=k), so the consumer must hold record k: the navigation
    // file is staged here and fed to the store by transmission time in the loop, as the
    // producer fed it.  A CLK product would shadow the broadcast clock silently
    // (interpolateClock takes precedence), so a CLK-bearing root is refused below, after
    // the engine's product load.
    const bool nbp_wire = file_contract.present && isNbpAprioriId(file_contract.apriori_product_id);
    std::unique_ptr<BrdcClockApriori> nbp_feed;
    if (nbp_wire) {
        const std::filesystem::path nav_path = config_.getNavigationPath();
        std::vector<BroadcastEphemeris> nav =
            nav_path.empty() ? std::vector<BroadcastEphemeris>{} : RinexNavParser::parse(nav_path.string());
        // The producer's own record set (GPS, and Galileo F/NAV), so the store holds every
        // record the wire can stamp and no Galileo I/NAV record sharing its IODnav.
        nav = BrdcClockApriori::aprioriRecords(std::move(nav), /*galileo=*/true);
        if (nav.empty()) {
            log->error("Consumer replay: the product's S line declares a native "
                       "broadcast clock ('{}'), but no GPS or Galileo F/NAV broadcast record was "
                       "read from the navigation file '{}'.", file_contract.apriori_product_id,
                       nav_path.string());
            return 1;
        }
        const double t_first = TimeUtils::continuousGpsSeconds(records.front().epoch.epoch_time);
        const double t_last  = TimeUtils::continuousGpsSeconds(records.back().epoch.epoch_time);
        nbp_feed = std::make_unique<BrdcClockApriori>(std::move(nav),
                                                      BrdcClockApriori::dayOrigin(t_first),
                                                      t_last, BrdcSelectRule::Ttom);
        log->info("Consumer replay: native broadcast-clock wire '{}': {} selectable GPS "
                  "and Galileo F/NAV records staged from '{}', fed to the store by "
                  "transmission time.",
                  file_contract.apriori_product_id, nbp_feed->stats().n_staged,
                  nav_path.filename().string());
    }

    // --- A broadcast orbit and clock wire --------------------------------------
    // Under an S line "brdc:<nav>" (network.apriori_source brdc_rts) every C record is a
    // correction to the broadcast clock of the stamped record (iode=k), and the network
    // evaluated the broadcast orbit of the record its store selected.  The consumer must hold
    // the records the network stamps, so the navigation file the S line names is staged here
    // with the network's own rule (BrdcRecordFeed) and fed in the loop: by toc, as the network,
    // or, when the S line names the transmission feed (brdcfeed=transmission), at each record's
    // transmission time plus the receiver's own lag (network.closed_loop.brdc_receiver_lag_s, a
    // test key, 0 by default), never the network's switch delay, so the user runs ahead of the
    // network or level with it and the stamps pin its records.  A precise SP3 or
    // CLK would shadow the broadcast orbit and clock, so a data root that loads one is refused
    // below, after the engine's product load.
    const bool brdc_wire = file_contract.present
        && file_contract.apriori_product_id.rfind(kBrdcAprioriPrefix, 0) == 0;
    std::unique_ptr<BrdcRecordFeed> brdc_feed;
    if (brdc_wire) {
        const std::filesystem::path nav_path = config_.getNavigationPath();
        const std::string named =
            file_contract.apriori_product_id.substr(std::string(kBrdcAprioriPrefix).size());
        if (nav_path.empty() || nav_path.filename().string() != named) {
            log->error("Consumer replay: the product's S line declares the broadcast orbit and "
                       "clock of '{}', but the consumer's navigation file is '{}'.  The corrections "
                       "refer to that file's records; resolve the same file.", named,
                       nav_path.empty() ? std::string("(none)") : nav_path.filename().string());
            return 1;
        }
        // The Galileo message the network's store accepted (S line galsrc=, network.brdc_galileo_source): the
        // user's store is set the same way before any record is fed, so both evaluate one message.
        if (file_contract.galileo_source == "fnav") {
            LiveEphemerisStore::getInstance().setGalileoSource(LiveEphemerisStore::GalileoNavSource::FNav);
        } else if (!file_contract.galileo_source.empty()) {
            log->error("Consumer replay: the product's S line names the Galileo source '{}', which this user cannot "
                       "follow (known: fnav, or none for every record).", file_contract.galileo_source);
            return 1;
        }
        // The feed rule the network's store followed (S line brdcfeed=, network.brdc_feed): absent is by toc.
        BrdcFeedTiming timing;
        if (!file_contract.brdc_feed.empty()) {
            const auto rule = parseBrdcFeedRule(file_contract.brdc_feed);
            if (!rule) {
                log->error("Consumer replay: the product's S line names the broadcast feed rule '{}', which this user "
                           "cannot follow (known: transmission, or none for toc).", file_contract.brdc_feed);
                return 1;
            }
            timing.rule = *rule;
        }
        if (timing.rule == BrdcFeedRule::Toc && cl.brdc_receiver_lag_s > 0.0) {
            log->error("Consumer replay: network.closed_loop.brdc_receiver_lag_s {} is read only on a product fed by "
                       "transmission time; this one ('{}') is fed by toc.", cl.brdc_receiver_lag_s,
                       file_contract.apriori_product_id);
            return 1;
        }
        if (timing.rule == BrdcFeedRule::Transmission) {
            timing.delay_s = cl.brdc_receiver_lag_s;
            // A user ahead of the network: when two records arrive within the network's switch delay, the record the
            // network stamps is the store's third newest, so the store keeps a third record that only a stamp selects.
            LiveEphemerisStore::getInstance().setKeepEarlierRecord(true);
        }
        brdc_feed = std::make_unique<BrdcRecordFeed>(
            BrdcRecordFeed::fromRecords(RinexNavParser::parse(nav_path.string()), timing));
        if (brdc_feed->staged.empty()) {
            log->error("Consumer replay: no broadcast record was read from the navigation file "
                       "'{}' that the product's S line names.", nav_path.string());
            return 1;
        }
        if (timing.rule == BrdcFeedRule::Toc)
            log->info("Consumer replay: broadcast orbit and clock wire '{}': {} records staged from "
                      "'{}', fed to the store by toc (the network's rule); Galileo source {}.",
                      file_contract.apriori_product_id, brdc_feed->staged.size(),
                      nav_path.filename().string(),
                      LiveEphemerisStore::galileoSourceName(LiveEphemerisStore::getInstance().galileoSource()));
        else
            log->info("Consumer replay: broadcast orbit and clock wire '{}': {} records staged from '{}' ({} without "
                      "a transmission time dropped), fed to the store at their transmission time plus the receiver's "
                      "lag of {:g} s (the network switches {:g} s after transmission); the store keeps a third record "
                      "for the stamps; Galileo source {}.",
                      file_contract.apriori_product_id, brdc_feed->staged.size(), nav_path.filename().string(),
                      brdc_feed->dropped_no_transmission, timing.delay_s, file_contract.brdc_switch_delay_s,
                      LiveEphemerisStore::galileoSourceName(LiveEphemerisStore::getInstance().galileoSource()));
    }

    // --- Phase 3: the consumer's observations --------------------------------
    // MultiRinexSync with a one-station roster: the consumer is the reference, so
    // synchronize() walks its own epoch schedule and by_station carries its
    // observations.  Reusing the synchronizer (rather than RinexParser directly)
    // keeps the observation vector byte-identical to what the live harness feeds.
    if (!product_parser_)
        product_parser_ = std::make_unique<ProductParser>(config_, log_manager_);

    BaselineConfig roster;
    roster.epoch_sync_tolerance_s = nc.epoch_sync_tolerance_s;
    roster.reference = cl.station;

    MultiRinexSync sync(config_, roster, log_manager_, *product_parser_);
    // No parse window.  The producer clips its parse because it reads hundreds of
    // full-day files; one station parses in seconds.  The producer's window is also
    // anchored at the file start, while the replay's schedule is anchored at the
    // product stream start (a leg's products typically begin hours into the
    // observation day), so clipping from the file start would remove the epochs
    // that carry products and leave nothing to consume.
    if (!sync.load()) {
        log->error("Consumer replay: failed to parse consumer RINEX '{}'.",
                   cl.station.rinex_path.string());
        return 1;
    }
    if (!sync.synchronize()) {
        log->error("Consumer replay: failed to build the synced epoch schedule.");
        return 1;
    }
    // The same admission door as the live harness.  The harness
    // strips the synced epochs of every system outside processing.active_systems right
    // after its sync (ApplicationNetworkSetup) and feeds the closed-loop consumer from
    // them.  Without this step the replay's observation vector would differ from the one
    // the live harness feeds (breaking the table in the @file comment), and closed_loop_trace.csv's
    // n_sats would count every system here but only the admitted systems in process.
    {
        const std::map<std::string, std::size_t> removed =
            sync.retainSystems(config_.getActiveSystems());
        std::string active, what;
        std::size_t n_removed = 0;
        for (const std::string& sys : config_.getActiveSystems())
            active += (active.empty() ? "" : ", ") + sys;
        for (const auto& [sys, n] : removed) {
            what += fmt::format("{}{} {}", what.empty() ? "" : ", ", sys, n);
            n_removed += n;
        }
        log->info("Consumer replay: admission by processing.active_systems [{}]: "
                  "{} observation(s) of inactive systems removed from the consumer's epochs{}{}.",
                  active, n_removed, what.empty() ? "" : ": ", what);
    }
    const auto& synced = sync.getSyncedEpochs();
    if (synced.empty()) {
        log->error("Consumer replay: consumer RINEX yielded 0 epochs.");
        return 1;
    }
    log->info("Consumer replay: {} observation epochs, tow {:.1f} → {:.1f}.",
              synced.size(), synced.front().time.tow, synced.back().time.tow);

    // --- Phase 4: the consumer engine ----------------------------------------
    // Identical construction to ApplicationNetworkSetup's closed-loop block, so
    // the two paths cannot diverge in what "the consumer" means.
    GnssConfig consumer_config = config_.deriveClosedLoopConsumerConfig();
    consumer_config.setObservationPath(cl.station.rinex_path);

    SsrCorrectionStore store;
    NetworkProductEmitter emitter = NetworkProductReader::makeReplayEmitter(file_contract);

    RealTimeEngine consumer(consumer_config, log_manager_);
    // The regional pair from these records (network.closed_loop.iono_source and zwd_prior_source "wire", cards NIW
    // and RGW), with the producer's heartbeats for the withheld epochs: the records outlive the engine (all live to
    // the end of this function).
    {
        const ClosedLoopConfig& ccl = consumer_config.getNetworkConfig().closed_loop;
        if (ccl.iono_source == "wire" || (ccl.zwd_prior && ccl.zwd_prior->fromWire()))
            consumer.setRegionalWireRecords(&records, &statuses);
    }
    if (!consumer.initialize()) {
        log->error("Consumer replay: consumer engine initialize() failed.");
        return 1;
    }
    consumer.setArIgnoreMwWl(!consumer_config.getArWlOnly());
    if (nbp_wire && ProductCache::getInstance().getClockCount() > 0) {
        log->error("Consumer replay: the product's S line declares a native broadcast "
                   "clock ('{}'), but {} CLK sample(s) were loaded from the data root; a CLK "
                   "would shadow the broadcast clock the wire refers to.  Use the native data "
                   "root (no CLK files).", file_contract.apriori_product_id,
                   ProductCache::getInstance().getClockCount());
        return 1;
    }
    if (brdc_wire && (ProductCache::getInstance().getOrbitCount() > 0
                      || ProductCache::getInstance().getClockCount() > 0)) {
        log->error("Consumer replay: the product's S line declares the broadcast orbit and clock "
                   "('{}'), but {} SP3 orbit node(s) and {} CLK sample(s) were loaded from the data "
                   "root; a precise orbit or clock would shadow the broadcast records the wire "
                   "refers to.  Use a data root without SP3 and CLK files.",
                   file_contract.apriori_product_id, ProductCache::getInstance().getOrbitCount(),
                   ProductCache::getInstance().getClockCount());
        return 1;
    }
    // The per-satellite readout, armed before the product-routing branch as
    // the harness does (ApplicationNetworkSetup), so the baseline arm has it too.
    // Measure-only: the consumer's solve is unchanged with it armed.
    consumer.setConsumerSatTrace(nc.trace_consumer_sat);
    // The wire's integer-frame declarations for the observe-mode search: the file's phase
    // datum now (-1 for a wire without an S line, which the chain gate refuses), and the
    // chain component of each phase bias as its record is replayed (the loop below).
    const bool observe_on = consumer_config.arObserve();
    WireChainContext wire_chain;
    wire_chain.amb_datum = file_contract.present
        ? static_cast<int>(file_contract.decl.amb_datum) : -1;
    if (observe_on) consumer.setWireChainContext(wire_chain);
    if (brdc_wire && !(cl.consume_network_products && cl.consume_network_clock)) {
        log->error("Consumer replay: the product's S line declares the broadcast orbit and clock ('{}'); its clock "
                   "records are the whole correction of the broadcast clock, so the user must consume them "
                   "(network.closed_loop.consume_network_products and consume_network_clock).",
                   file_contract.apriori_product_id);
        return 1;
    }
    // On a broadcast-referenced wire the orbit is pinned to the clock's stamped record and a satellite whose stamped
    // record is not held is left out (RealTimeEngine::dropUnheldStamped); the store carries the declaration.
    if (brdc_wire) store.setBroadcastReferencedWire(true);
    if (cl.consume_network_products) {
        consumer.setSsrStore(&store, cl.consume_network_clock, /*bias=*/true);
        log->info("Consumer replay: consumer '{}' reading the OWNED replay store ({}), "
                  "AR mode {}, wl_only {}, model {}.",
                  cl.station.name,
                  cl.consume_network_clock ? "full: network clock + phase bias"
                                           : "bias-only: precise clock + network phase bias",
                  consumer_config.getArMode(),
                  consumer_config.getArWlOnly() ? "on" : "off",
                  cl.consumer_undifferenced ? "undifferenced" : "BSSD");
    } else {
        log->info("Consumer replay: BASELINE arm — precise products only, the replay store "
                  "is NOT injected (closed_loop.consume_network_products = false).");
    }

    // --- Phase 5: trace ------------------------------------------------------
    // Same schema as NetworkRunTraces' closed_loop_trace.csv so one grading
    // script reads harness runs and replay runs alike.  Written here (not
    // through NetworkRunTraces) because that class owns the producer's stream
    // set and constructing it would demand producer state this driver has none
    // of; the header, row and formatter are shared (ConsumerTrace.hpp).
    std::filesystem::create_directories(log_dir_);
    const std::filesystem::path cl_path = log_dir_ / "closed_loop_trace.csv";
    std::ofstream cl_trace(cl_path);
    if (!cl_trace) {
        log->error("Consumer replay: failed to open {}", cl_path.string());
        return 1;
    }
    cl_trace << kConsumerTraceHeader;
    // Per-satellite companion (network.trace_consumer_sat): the header and the
    // row formatter are the in-process stream's (ConsumerSatTrace.hpp), and the stamp is
    // the (week, tow) of the closed_loop_trace.csv row, so the two files join exactly.
    // Unarmed, nothing is opened.
    std::ofstream cl_sat_trace;
    long long n_cst_rows = 0, n_cst_epochs = 0;
    if (nc.trace_consumer_sat) {
        const std::filesystem::path cls_path = log_dir_ / "closed_loop_sat_trace.csv";
        cl_sat_trace.open(cls_path);
        if (cl_sat_trace)
            cl_sat_trace << kConsumerSatTraceHeader;
        else
            log->warn("Consumer replay: failed to open {}", cls_path.string());
    }
    // The detached hold's test trace (estimation.ambiguity_resolution.detached_hold): one row per
    // constellation's held set tested and per entry test, stamped like closed_loop_trace.csv.
    // Unarmed, nothing is opened.
    std::ofstream cl_held_trace;
    long long n_held_rows = 0;
    if (consumer.detachedHoldActive()) {
        const std::filesystem::path clh_path = log_dir_ / "closed_loop_held_test.csv";
        cl_held_trace.open(clh_path);
        if (cl_held_trace)
            cl_held_trace << heldTestTraceHeader() << '\n';
        else
            log->warn("Consumer replay: failed to open {}", clh_path.string());
    }
    // The post-fit screen trace (filter.trace_postfit_screen): one row per exclusion, phase action and
    // re-admission of the user filter's post-fit screen, stamped like closed_loop_trace.csv.  Unarmed, nothing
    // is opened.
    std::ofstream cl_pfs_trace;
    long long n_pfs_rows = 0;
    if (consumer.postFitScreenTraceActive()) {
        const std::filesystem::path pfs_path = log_dir_ / "closed_loop_postfit_screen.csv";
        cl_pfs_trace.open(pfs_path);
        if (cl_pfs_trace)
            cl_pfs_trace << kPostFitScreenTraceHeader;
        else
            log->warn("Consumer replay: failed to open {}", pfs_path.string());
    }
    // The observe-mode integer search's two files (network.closed_loop.ar_observe with
    // trace_ar_fixes): the headers and the row formatters are the in-process streams'
    // (ArObserve.hpp), the stamp is the (week, tow) of the closed_loop_trace.csv row.
    // Unarmed, nothing is opened.
    std::ofstream cl_ar_fix_trace, cl_ar_epoch_trace;
    long long n_ar_trace_rows = 0, n_ar_trace_epochs = 0;
    if (observe_on && cl.trace_ar_fixes) {
        const std::filesystem::path fix_path = log_dir_ / "closed_loop_ar_fixes.csv";
        const std::filesystem::path ep_path  = log_dir_ / "closed_loop_ar_epoch.csv";
        cl_ar_fix_trace.open(fix_path);
        cl_ar_epoch_trace.open(ep_path);
        if (cl_ar_fix_trace)   cl_ar_fix_trace << kArFixTraceHeader;
        else log->warn("Consumer replay: failed to open {}", fix_path.string());
        if (cl_ar_epoch_trace) cl_ar_epoch_trace << kArEpochTraceHeader;
        else log->warn("Consumer replay: failed to open {}", ep_path.string());
    }

    // Truth in the frame the consumer estimates: the configured coordinate is a
    // published (monument-referenced) position, the state is the ARP.  The truth is
    // reduced by the consumer's own RINEX eccentricity so up_m carries no
    // antenna-height offset.  The reduction is an exact no-op on a 0/0/0 header,
    // which keeps replayed arms comparable to the live-harness numbers they are
    // graded against.
    Eigen::Vector3d truth(cl.station.position_ecef.data());
    if (const RinexParser* cl_parser = sync.parserOf(cl.station.name)) {
        const Eigen::Vector3d hen = cl_parser->getAntennaDeltaHen();
        truth = Coordinates::markerToArp(truth, hen);
        if (hen.norm() > 1e-6)
            log->info("Consumer replay: truth reduced marker -> ARP via ANTENNA: DELTA "
                      "H/E/N ({:.4f}, {:.4f}, {:.4f}) m", hen(0), hen(1), hen(2));
    }
    const Coordinates::Llh truth_llh = Coordinates::ecefToLlh(truth);

    // --- Phase 6: the replay loop --------------------------------------------
    // Contract: the store reflects this epoch's products before the consumer reads
    // them.  The live harness emits and then consumes within one epoch, and a file
    // consumer lagging by one epoch would grade a stream one interval stale (30 s
    // at a 30 s cadence).  The cursor therefore replays every record up to and
    // including the current observation time plus sync_tol, and replays records
    // in order even across skipped or windowed-out observation epochs, so the
    // emitter's cross-epoch counter state stays continuous.
    const double sync_tol = std::max(0.5, nc.epoch_sync_tolerance_s);
    const double start_offset_s = config_.networkStartOffsetHours() * 3600.0;
    const double max_duration_s = config_.getMaxDuration();

    std::size_t n_h_pushed = 0;                // heartbeats forwarded to the store
    double      last_status_pushed_s = -1.0;   // content-epoch dedup key (mirrors ApplicationRealtime)
    std::size_t n_processed = 0, n_no_products = 0, n_ar_ran = 0, n_ar_fixed = 0;
    long long   sum_fixed = 0;
    double first_fix_tow = -1.0; int first_fix_week = -1;
    double start_anchor_s = -1.0, dur_anchor_s = -1.0;
    bool   dur_anchored = false;
    std::map<int, HourBand> band_3d, band_up;
    std::deque<double> recent_err3d;
    constexpr std::size_t kRecentWindow = 30;
    double hour0_s = -1.0;

    // The network records reach the user only through the handover (card RGW version 2): every record and heartbeat
    // at or before the processed epoch, in file order, into the store and its emitter, the wire chain and the
    // regional pair's growing tables.  With network.closed_loop.epoch_wait_s 0 (the default) each observation epoch
    // is handed over at once, as before; above 0 an observation epoch of the user's receiver waits in `pending` until
    // its network epoch is complete, withheld, missed or found between network epochs (replay_latency_s delays each
    // record's visibility), and the queue decides whether it runs, is skipped, or runs without the pair (an outage).
    // The outage bound is the carry's longest span (network.closed_loop.outage_after_s, 120 s) and the grid before
    // two records are known is the network interval the user is told (network.closed_loop.network_interval_s,
    // 30 s): one constant each, owned by the carry's settings (config/UserCarryConfig.hpp), read by the carry and
    // by this queue alike.  Their defaults apply when the closed_loop object holds none.
    const UserCarryConfig carry_defaults;
    const UserCarryConfig& carry_cfg = cl.carry ? *cl.carry : carry_defaults;
    const double outage_after_s = carry_cfg.outage_after_s;
    const double network_interval_s = carry_cfg.network_interval_s;
    NetworkEpochQueue handover(cl.epoch_wait_s, cl.replay_latency_s, sync_tol, outage_after_s, network_interval_s);
    std::size_t n_rx_missing = 0;   // observation epochs without the user's receiver (never queued, never decided)
    handover.stage(records, statuses);
    const bool regional_growing = consumer.regionalWireGrowing();
    const auto hand_over_record = [&](const NetworkProductRecord& rec) {
        NetworkProductReader::replay(rec, store, emitter);
        if (observe_on) absorbWireChain(wire_chain, rec.epoch);
        if (regional_growing) consumer.regionalWireAdd(rec);
    };
    // Each H into the owned store, the batch analogue of the live tail wiring in ApplicationRealtime: keyed on the
    // content epoch, pushed once.  This includes the standalone H records of fully withheld epochs, which complete no
    // product record and are the epochs where the consumer most needs the producer's status.  The engine reads the
    // store surface per processed epoch (logProducerStatus logs one-shot transitions).  The solve's replay
    // determinism is unaffected: the status channel is observability, not a correction.
    const auto hand_over_status = [&](const NetworkProducerStatus& st) {
        const double hkey = st.time.week * 604800.0 + st.time.tow;
        if (hkey != last_status_pushed_s) {
            last_status_pushed_s = hkey;
            store.setProducerStatus(st);
            ++n_h_pushed;
        }
        if (regional_growing) consumer.regionalWireAddStatus(st);
    };
    std::deque<const SyncedEpoch*> pending;   // observation epochs waiting for their network epoch
    // Under the cadence "network_epochs" with a wait: the epochs of `pending` the carry already gave at their arrival
    // (the live path does not hold a second back for an undecided network epoch before it).
    std::set<const SyncedEpoch*> carried_on_arrival;

    // One observation epoch through the filter, after the handover of the network records at or before it.
    const auto process_one = [&](const SyncedEpoch& se) {
        const double now_s = TimeUtils::continuousGpsSeconds(se.time);
        LogManager::setCurrentEpochTime(se.time);

        // Hand over the network records of this epoch.
        const std::size_t replayed_here = handover.handOver(now_s, hand_over_record, hand_over_status);
        if (replayed_here == 0) ++n_no_products;
        // The broadcast records transmitted by this epoch, so the stamped record
        // of every replayed C record is held (the producer fed the store the same way).
        if (nbp_feed) nbp_feed->feedStore(LiveEphemerisStore::getInstance(), now_s);
        // The broadcast records whose toc this epoch has reached, as the network fed its store.
        if (brdc_feed) brdc_feed->feed(LiveEphemerisStore::getInstance(), now_s);
        // The engine buffers observations that arrived ahead of their corrections;
        // a fresh product epoch must wake that buffer exactly as the live tail
        // path does.
        consumer.notifyProductsAdvanced();

        auto obs_it = se.by_station.find(cl.station.name);
        if (obs_it == se.by_station.end() || obs_it->second.empty()) return;

        if (observe_on) consumer.setWireChainContext(wire_chain);
        // Under "every_epoch" (the default) this is processEpoch.  Under "network_epochs" a second between two
        // network epochs is carried (closed_loop_carry.csv) and leaves this trace and the hour bands alone, so
        // they hold the network epochs only (card U1S).  A network epoch the carry gave at its arrival (its records
        // came later) is updated late: taken out of the buffer by its own time, its anchor with the satellites
        // unbroken since it.
        if (carried_on_arrival.erase(&se) > 0) {
            (void)consumer.updateNetworkEpoch(se.time);
        } else if (consumer.submitObservationEpoch(obs_it->second) == RealTimeEngine::CadenceStep::Carried) {
            return;
        }
        ++n_processed;

        const Eigen::Vector3d pos = consumer.getPosition();
        const Eigen::Vector3d d   = pos - truth;
        const Eigen::Vector3d enu = Coordinates::ecefToEnu(d, truth_llh);
        const double err3d = d.norm();

        const bool ar_ran = consumer.lastArRan();
        const AmbiguityResolution& ar = consumer.lastArResult();
        const bool fixed = ar_ran && ar.success;
        if (ar_ran) ++n_ar_ran;
        if (fixed) {
            ++n_ar_fixed;
            sum_fixed += ar.num_fixed;
            if (first_fix_tow < 0.0) { first_fix_tow = se.time.tow; first_fix_week = se.time.week; }
        }
        recent_err3d.push_back(err3d);
        if (recent_err3d.size() > kRecentWindow) recent_err3d.pop_front();

        // Hour bands anchored on the first processed epoch.
        //
        // Banded in integer milliseconds, not by truncating a floating divide.
        // `now_s` is week·604800 + tow, about 1.4e9 s, where one ulp is about
        // 0.24 µs, and `tow` itself carries residue from the calendar→GPS
        // conversion.  An epoch on an hour boundary can therefore evaluate to
        // 3599.999999999… and truncate into the previous band, giving uneven
        // band counts (121/119/120 instead of 120/120/120 at 30 s).  Rounding
        // the elapsed time to the nearest millisecond (far above the residue and
        // finer than any real epoch schedule) and then dividing as integers
        // removes the boundary case.  The start-offset seek above compares on the
        // same grid (TimeUtils::offsetReached).
        if (hour0_s < 0.0) hour0_s = now_s;
        const long long elapsed_ms = TimeUtils::elapsedMs(now_s, hour0_s);
        const int hour = static_cast<int>(elapsed_ms / 3600000LL);
        band_3d[hour].add(err3d);
        band_up[hour].add(enu.z());

        {
            const Eigen::Matrix3d pos_cov = consumer.getPositionCovariance();
            ConsumerTraceRow row;
            row.week      = se.time.week;
            row.tow       = se.time.tow;
            row.n_sats    = obs_it->second.size();
            row.err_3d_m  = err3d;
            row.err_enu_m = enu;
            row.sig_enu_m = enuSigmaFromEcefCovariance(pos_cov, truth_llh);
            row.sig_3d_m  = sigma3dFromCovariance(pos_cov);
            fillConsumerTraceAr(row, ar_ran, ar);
            // An epoch the rule for satellites without their stream records left without a corrected
            // solution (below the solvable floor) is marked; never set unless that rule is armed.
            if (consumer.lastEpochWithoutCorrectedSolution()) row.ar_gate = "no_corrected_solution";
            cl_trace << formatConsumerTraceRow(row);
        }
        if (cl_pfs_trace.is_open()) {
            for (const auto& r : consumer.postFitScreenRows())
                cl_pfs_trace << formatPostFitScreenRow(se.time.week, se.time.tow, r);
            n_pfs_rows += static_cast<long long>(consumer.postFitScreenRows().size());
        }
        if (cl_held_trace.is_open()) {
            for (const auto& r : consumer.heldTestRows())
                cl_held_trace << formatHeldTestTraceRow(se.time.week, se.time.tow, r);
            n_held_rows += static_cast<long long>(consumer.heldTestRows().size());
        }
        if (cl_sat_trace.is_open()) {
            const auto& rows = consumer.consumerSatRows();
            for (const auto& r : rows)
                cl_sat_trace << formatConsumerSatRow(se.time.week, se.time.tow, r);
            n_cst_rows += static_cast<long long>(rows.size());
            if (!rows.empty()) ++n_cst_epochs;
        }
        // The observe-mode search of this epoch, when the engine ran one (a deferred or
        // update-less epoch leaves an invalid buffer and writes nothing).
        if (cl_ar_fix_trace.is_open() || cl_ar_epoch_trace.is_open()) {
            const ArObserveEpoch& search = consumer.arObserveEpoch();
            if (search.valid) {
                const ArEpochErrors err = arEpochErrors(search.summary, truth, truth_llh);
                if (cl_ar_epoch_trace.is_open())
                    cl_ar_epoch_trace << formatArEpochRow(se.time.week, se.time.tow,
                                                          search.summary, err);
                if (cl_ar_fix_trace.is_open())
                    for (const auto& r : search.rows)
                        cl_ar_fix_trace << formatArFixRow(se.time.week, se.time.tow, r,
                                                          search.summary);
                n_ar_trace_rows += static_cast<long long>(search.rows.size());
                ++n_ar_trace_epochs;
            }
        }

        if (n_processed == 1 || n_processed % 120 == 0)
            log->info("Consumer replay: ep {} (tow {:.1f}) — {} sats, 3D err {:.3f} m "
                      "(E {:.3f} N {:.3f} U {:.3f}), products replayed {}/{}.",
                      n_processed, se.time.tow, obs_it->second.size(), err3d,
                      enu.x(), enu.y(), enu.z(), handover.recordsHandedOver(), records.size());
    };

    // Under the cadence "network_epochs" (card U1S) an epoch the queue skips still reaches the user: a second
    // between network epochs is carried, and a withheld or missed network epoch folds its flags into the buffer
    // for the next update while the carry goes on.  Under "every_epoch" the queue's count is all.
    const auto carry_skipped = [&](const SyncedEpoch& e, NetworkEpochState why) {
        if (!consumer.cadenceAtNetworkEpochs()) return;
        const auto it = e.by_station.find(cl.station.name);
        if (it == e.by_station.end() || it->second.empty()) return;
        LogManager::setCurrentEpochTime(e.time);
        if (carried_on_arrival.erase(&e) > 0) {   // given at its arrival: only its network epoch is left to skip
            if (why != NetworkEpochState::Between) consumer.skipNetworkEpochAt(e.time);
            return;
        }
        if (why == NetworkEpochState::Between) (void)consumer.submitObservationEpoch(it->second);
        else (void)consumer.skipNetworkEpoch(it->second);
    };

    // Under the cadence "network_epochs": an epoch still waiting after the drain of its own arrival is carried now,
    // as the live path gives every second at once; its network epoch's update or skip follows when decided.
    const auto carry_on_arrival = [&](const SyncedEpoch& e) {
        if (!consumer.cadenceAtNetworkEpochs()) return;
        if (pending.empty() || pending.back() != &e) return;   // decided at its arrival
        const auto it = e.by_station.find(cl.station.name);
        if (it == e.by_station.end() || it->second.empty()) return;
        LogManager::setCurrentEpochTime(e.time);
        (void)consumer.carryObservationEpoch(it->second);
        carried_on_arrival.insert(&e);
    };

    // The waiting observation epochs whose network epoch is decided, in order: a complete one through the filter with
    // the network's rows; one off the network's grid never (the carry's); a missed or withheld network epoch skipped
    // (the update of t_n never runs without the network's rows), or, past the outage bound, run without the pair as
    // before version 2.  The queue counts each at both edges.
    const auto drain = [&](double newest_s) {
        while (!pending.empty()) {
            const SyncedEpoch& head = *pending.front();
            const double t_n = TimeUtils::continuousGpsSeconds(head.time);
            const NetworkEpochState state = handover.state(t_n, newest_s);
            if (state == NetworkEpochState::Waiting) return;
            pending.pop_front();
            const NetworkEpochAction action = handover.decide(t_n, state, newest_s);
            if (action == NetworkEpochAction::Skip) {
                carry_skipped(head, state);
                continue;
            }
            // An update in an outage runs without the network's rows: its anchor and every second carried from it
            // are marked no_network (card U1S).
            consumer.setNetworkEpochWithoutPair(action == NetworkEpochAction::RunWithoutPair);
            process_one(head);
        }
    };

    // Under the cadence "network_epochs" (card U1S) an epoch the window leaves out still enters the user's buffer,
    // so its loss-of-lock flags reach the next network epoch as the 30 s decimation carries them.
    const auto outside_window = [&](const SyncedEpoch& e) {
        if (!consumer.cadenceAtNetworkEpochs()) return;
        const auto it = e.by_station.find(cl.station.name);
        if (it != e.by_station.end() && !it->second.empty()) consumer.bufferOutsideWindow(it->second);
    };

    for (const auto& se : synced) {
        const double now_s = TimeUtils::continuousGpsSeconds(se.time);

        // Nothing to consume before the product stream starts: a consumer with
        // consume_network_clock=true would run broadcast-grade (every satellite
        // dropped) and only pollute the grading.  Fast-forward instead.
        if (now_s + sync_tol
            < TimeUtils::continuousGpsSeconds(records.front().epoch.epoch_time)) {
            outside_window(se);
            continue;
        }

        // Window semantics identical to the producer: start_offset anchors on the
        // first eligible epoch, max_duration on the first epoch past the start
        // offset.
        if (start_offset_s > 0.0) {
            if (start_anchor_s < 0.0) start_anchor_s = now_s;
            if (!TimeUtils::offsetReached(now_s, start_anchor_s, start_offset_s)) {
                outside_window(se);
                continue;
            }
        }
        if (max_duration_s > 0.0) {
            if (!dur_anchored) { dur_anchor_s = now_s; dur_anchored = true; }
            else if (now_s - dur_anchor_s >= max_duration_s) {
                log->info("Consumer replay: reached max processing duration ({:.1f} s of "
                          "data); stopping.", max_duration_s);
                break;
            }
        }
        if (!handover.waits()) {   // no wait: the epoch's network records at once (before version 2)
            process_one(se);
            continue;
        }
        // An epoch without the user's receiver is not the user's t_n: never queued, so never skipped or run; the
        // network records of its time go into the store at the next handover, in order.
        const auto own = se.by_station.find(cl.station.name);
        if (own == se.by_station.end() || own->second.empty()) ++n_rx_missing;
        else pending.push_back(&se);
        drain(now_s);
        carry_on_arrival(se);
    }
    // The end of the observations: every record is visible; the epochs still waiting are decided on what the file
    // holds (an epoch whose network record exists is complete, as at latency 0).
    if (handover.waits()) {
        drain(std::numeric_limits<double>::infinity());
        log->info("Consumer replay: {} Observation epochs without the user's receiver: {}.", handover.runEndLine(),
                  n_rx_missing);
    }
    cl_trace.flush();
    if (cl_pfs_trace.is_open()) {
        cl_pfs_trace.flush();
        log->info("Consumer replay: post-fit screen trace: {} rows -> {}", n_pfs_rows,
                  (log_dir_ / "closed_loop_postfit_screen.csv").string());
    }
    if (cl_held_trace.is_open()) {
        cl_held_trace.flush();
        log->info("Consumer replay: detached hold test trace: {} rows -> {}", n_held_rows,
                  (log_dir_ / "closed_loop_held_test.csv").string());
    }
    // The readout's on-path counter: 0 rows on an armed replay means the
    // consumer deferred every epoch.  Printed only when armed.
    if (nc.trace_consumer_sat) {
        cl_sat_trace.flush();
        log->info("Consumer replay: per-sat consumer trace: {} rows over {} consumer "
                  "epoch(s) -> {}", n_cst_rows, n_cst_epochs,
                  (log_dir_ / "closed_loop_sat_trace.csv").string());
    }
    // The observe-mode search's on-path counter: 0 epochs on an armed replay means the
    // search stage never ran (no applied update).  Printed only when armed.
    if (cl_ar_fix_trace.is_open() || cl_ar_epoch_trace.is_open()) {
        cl_ar_fix_trace.flush();
        cl_ar_epoch_trace.flush();
        log->info("Consumer replay: observe-mode AR trace: {} rows over {} searched consumer "
                  "epoch(s) -> {} and {}", n_ar_trace_rows, n_ar_trace_epochs,
                  (log_dir_ / "closed_loop_ar_fixes.csv").string(),
                  (log_dir_ / "closed_loop_ar_epoch.csv").string());
    }

    // --- Phase 7: run-end telemetry ------------------------------------------
    // Counters, not the absence of crashes: a replay that
    // processed epochs but never advanced the product cursor is inert and returns
    // a failure rather than reading as a clean run.
    if (n_processed == 0) {
        log->error("Consumer replay: 0 epochs processed — no observation epoch overlapped "
                   "the product stream.  Check the station's date and the config window.");
        return 1;
    }
    // The heartbeat channel's own counter.  "0 of N
    // forwarded" with H records on the wire means the interleave is mis-wired;
    // "0 on the wire" means the producer ran without emit_epoch_status_record.
    log->info("Consumer replay: H heartbeats — {} on the wire, {} forwarded to the "
              "consumer store (batch analogue of the RTA-6 tail surface).",
              statuses.size(), n_h_pushed);
    const std::size_t rec_cursor = handover.recordsHandedOver();
    if (rec_cursor == 0) {
        log->error("Consumer replay: 0 product records replayed over {} processed epochs — "
                   "the store was never filled, so this run graded plain PPP, not the "
                   "network stream.", n_processed);
        return 1;
    }

    double recent_rms = 0.0;
    for (double v : recent_err3d) recent_rms += v * v;
    recent_rms = recent_err3d.empty() ? 0.0
                                      : std::sqrt(recent_rms / static_cast<double>(recent_err3d.size()));

    log->info("Consumer replay COMPLETE: {} epochs processed, {} product records replayed "
              "({} epochs had no fresh product), AR ran {} / fixed {} (mean {:.1f} sats), "
              "first fix {}, last-{} 3D RMS {:.4f} m.",
              n_processed, rec_cursor, n_no_products, n_ar_ran, n_ar_fixed,
              n_ar_fixed ? static_cast<double>(sum_fixed) / static_cast<double>(n_ar_fixed) : 0.0,
              first_fix_tow < 0.0 ? std::string{"none"}
                                  : fmt::format("week {} tow {:.1f}", first_fix_week, first_fix_tow),
              recent_err3d.size(), recent_rms);

    // The consumer's declared-roster census: the latch against the declaration and
    // the attributed freshness flips.  Printed here because this
    // driver never calls RealTimeEngine::flush().  Silent on a wire that carries no
    // declaration and with network.closed_loop.roster_latch off, so a legacy replay's
    // log is unchanged.
    consumer.logRosterConsumerSummary("end of replay");
    consumer.logPbHoldPresenceSummary("end of replay");   // held-key presence edges, silent unless armed
    consumer.logInnovationScreenSummary("end of replay");   // pre-update innovation screen, silent unless armed
    consumer.logStampedRecordSummary("end of replay");     // stamped-record rule, silent unless it left a satellite out
    if (brdc_wire && LiveEphemerisStore::getInstance().galileoSourceRejected() > 0)
        log->info("Consumer replay: Galileo source {}: {} Galileo record(s) of another message ignored by the store.",
                  LiveEphemerisStore::galileoSourceName(LiveEphemerisStore::getInstance().galileoSource()),
                  LiveEphemerisStore::getInstance().galileoSourceRejected());
    consumer.logGrossRowTestSummary("end of replay");       // pre-update gross-error test, silent unless armed
    consumer.logCodeBiasGapSummary("end of replay");        // code-bias gap response, silent unless armed
    consumer.logCarrySummary("end of replay");             // the cadence and the 1 s carry, silent under every_epoch
    consumer.logCovAuditSummary("end of replay");           // covariance audit, silent unless armed
    consumer.logRxSatCodeBiasSummary("end of replay");      // receiver-satellite code bias, silent unless armed
    consumer.logThreeCarrierSummary("end of replay");       // three-carrier slip test, silent unless armed
    consumer.logGfJumpSummary("end of replay");             // geometry-free jump test, silent unless armed
    consumer.logPairStepSummary("end of replay");           // pair-step slip test, silent unless armed
    consumer.logUnrecordedGateSummary("end of replay");     // satellites without a stream record, silent unless armed
    // The phase-visible step test on the replay's own emitter (silent unless the file's S
    // line declares discpv=).  A replay from the file's first epoch reproduces the
    // producer's run-end counts of the test.
    if (emitter.discPhaseVisibleMinSats() > 0) {
        const PhaseVisibleCounters& pvc = emitter.phaseVisibleCounters();
        const NetworkProductEmitter::PhaseVisibleEdges& pve = emitter.phaseVisibleEdges();
        log->info("Consumer replay: phase-visible step test (discpv={}) on the replay emitter: "
                  "group-epochs {} ({} against the median, {} below the minimum count); keys "
                  "tested {}, declared {} ({} below the minimum); legacy verdicts on the tested "
                  "keys {}; first records {}, returns {} against an older baseline and {} past "
                  "the horizon, forced {}, without a clock {}.",
                  emitter.discPhaseVisibleMinSats(), pvc.groups, pvc.groups_median,
                  pvc.groups_below_min, pvc.keys_tested, pvc.keys_stepped,
                  pvc.keys_stepped_below_min, pve.legacy_would_step, pve.first_records,
                  pve.returns_fresh, pve.returns_stale, pve.forced, pve.no_clock);
    }
    consumer.logArObserveSummary("end of replay");   // observe-mode integer search totals, silent unless armed
    consumer.logArFixQualitySummary("end of replay");   // resolver endings and held integers, silent without AR
    consumer.logReinflateSummary("end of replay");   // re-inflation summary
    consumer.logDatumHoldSummary("end of replay");   // keep-holds reaction (card DHH); silent unarmed
    consumer.logMarkKeepSummary("end of replay");    // single-satellite mark keep (card SMK); silent unarmed
    consumer.logUnsettledFloatSummary("end of replay");   // the unsettled float; silent unarmed

    // Hourly level bands, the summary this series supports (a single
    // Theil-Sen slope over it is invalid).
    log->info("Consumer replay hourly bands (hour from first processed epoch):");
    log->info("  hour  n     3D mean   3D med    3D p95    3D max    up mean   up min    up max");
    std::ofstream bands(log_dir_ / "consumer_replay_hourly.csv");
    if (bands)
        bands << "hour,n,err3d_mean_m,err3d_median_m,err3d_p95_m,err3d_max_m,"
                 "up_mean_m,up_min_m,up_max_m\n";
    for (auto& [hour, b] : band_3d) {
        auto& u = band_up[hour];
        const double med = b.quantile(0.5), p95 = b.quantile(0.95);
        const double umean = u.mean();
        log->info("  {:>4}  {:>4}  {:>8.3f}  {:>8.3f}  {:>8.3f}  {:>8.3f}  {:>8.3f}  "
                  "{:>8.3f}  {:>8.3f}",
                  hour, b.n, b.mean(), med, p95, b.max, umean, u.min, u.max);
        if (bands)
            bands << hour << ',' << b.n << ','
                  << fmt::format("{:.4f}", b.mean()) << ','
                  << fmt::format("{:.4f}", med) << ','
                  << fmt::format("{:.4f}", p95) << ','
                  << fmt::format("{:.4f}", b.max) << ','
                  << fmt::format("{:.4f}", umean) << ','
                  << fmt::format("{:.4f}", u.min) << ','
                  << fmt::format("{:.4f}", u.max) << '\n';
    }

    return 0;
}

} // namespace GnssProcessor
