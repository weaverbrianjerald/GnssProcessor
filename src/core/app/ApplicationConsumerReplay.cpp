/**
 * @file ApplicationConsumerReplay.cpp
 * @brief Consumer-only replay driver: position-domain grading of a network
 *        product stream that is already written to disk, with no producer solve.
 *
 * The in-process closed-loop harness (`network/driver/SetupUser.cpp` +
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
 *
 * Since 2026-12-17 this driver keeps only its input: the product file read
 * whole, its S line checked, the native wire's broadcast feed and the station's
 * RINEX.  Everything from the user's configuration on (the engine and its
 * wiring, the trace files, the handover, the window, the epoch, the run end) is
 * in app/ClosedLoopUser.hpp, which the live user (@c network.closed_loop.live,
 * @c Application::runClosedLoopLive) runs too, so the two cannot drift apart.
 */

#include "app/Application.hpp"

#include "app/ClosedLoopUser.hpp"           // the user, shared with the live user
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "math/TimeUtils.hpp"
#include "products/NetworkProductIO.hpp"
#include "products/BrdcClockApriori.hpp"     // the native wire's broadcast feed
#include "products/BrdcRecordFeed.hpp"       // the broadcast orbit and clock wire's feed (brdc_rts)
#include "products/LiveEphemerisStore.hpp"
#include "products/ProductParser.hpp"
#include "products/RinexNavParser.hpp"
#include "rinex/MultiRinexSync.hpp"

#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include <cstddef>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace GnssProcessor {

int Application::runConsumerReplay() {
    auto log = log_manager_.getLogger("main_log");
    const auto& nc = config_.getNetworkConfig();
    const ClosedLoopConfig& cl = nc.closed_loop;

    log->info("=== Q5 consumer replay: '{}' vs product file '{}' ===",
              cl.station.name, cl.replay_products_path);

    // --- Validate the consumer station ---------------------------------------
    // The same requirements as the live harness and the live user (name + rinex_path + truth ECEF); without truth
    // there is nothing to grade against, so this is fatal here rather than a "disable the harness" degrade.
    if (const std::string why = closedLoopUserStationProblem(cl); !why.empty()) {
        log->error("Consumer replay: {}", why);
        return 1;
    }
    if (!std::filesystem::exists(cl.replay_products_path)) {
        log->error("Consumer replay: product file '{}' does not exist.",
                   cl.replay_products_path);
        return 1;
    }
    if (const std::string note = closedLoopUserInertIonoNote(cl, "a file replay"); !note.empty())
        log->warn("Consumer replay: {}", note);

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

    // Contract interlock (mirrors ApplicationRealtime's checkConsumerContract), shared with the live user.
    if (!closedLoopUserCheckContract(config_, file_contract, cl.replay_products_path, "Consumer replay", *log))
        return 1;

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
        // The clock records refer to the records of the file the S line names: another file (another day, another
        // merge) may hold other records under the same IODE.
        const std::string named = nbpNavigationName(file_contract.apriori_product_id);
        if (nav_path.empty() || nav_path.filename().string() != named) {
            log->error("Consumer replay: the product's S line declares a native broadcast clock on the records of "
                       "'{}', but the consumer's navigation file is '{}'.  The corrections refer to that file's "
                       "records; resolve the same file.", named.empty() ? std::string("(none)") : named,
                       nav_path.empty() ? std::string("(none)") : nav_path.filename().string());
            return 1;
        }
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

    // A virtual station has no observations of its own: the user engine predicts them (card VRS).
    if (cl.virtual_station) {
        ClosedLoopUserWire station_wire;
        station_wire.contract = file_contract;
        station_wire.records  = &records;
        station_wire.statuses = &statuses;
        station_wire.nbp_feed = std::move(nbp_feed);
        station_wire.brdc_feed = std::move(brdc_feed);
        return runVirtualStation(records, station_wire);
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
    // after its sync (network/driver/SetupIngest.cpp) and feeds the closed-loop consumer from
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

    // --- Phase 4: the user ----------------------------------------------------
    // The configuration, the engine and its wiring, the trace files, the handover, the window, each epoch and the run
    // end are the shared user's (app/ClosedLoopUser.hpp), which the live user runs too.
    ClosedLoopUserWire wire;
    wire.contract = file_contract;
    wire.records  = &records;
    wire.statuses = &statuses;
    wire.nbp_feed = std::move(nbp_feed);
    wire.brdc_feed = std::move(brdc_feed);
    const std::unique_ptr<ClosedLoopUser> user =
        closedLoopUserOpen(config_, wire, log_dir_, log_manager_, "Consumer replay", "end of replay");
    if (!user) return 1;
    for (const auto& se : synced) {
        ClosedLoopUserEpoch epoch;
        epoch.time = se.time;
        if (const auto own = se.by_station.find(cl.station.name); own != se.by_station.end()) epoch.obs = own->second;
        if (!closedLoopUserEpoch(*user, std::move(epoch))) break;
    }
    return closedLoopUserEnd(*user);
}

} // namespace GnssProcessor
