/**
 * @file ApplicationRealtime.cpp
 * @brief Implementation of Application::runRealTime (NTRIP / streaming pipeline).
 *
 * Multi-stream realtime: the primary stream feeds rover observations
 * (file replay, NTRIP or TCP; RTCM3 or SBF), an optional corrections stream
 * feeds RTCM SSR (typically an IGS-RTS NTRIP mountpoint), and an optional
 * ephemeris stream feeds RTCM broadcast navigation.  All decode through the
 * same engine: observations buffer until an epoch boundary, SSR records push
 * into @c SsrCorrectionStore.  Socket streams are polled with a short timeout
 * and the sparse streams are serviced every iteration, so no stream starves
 * another.  A network-product file tail can feed an owned store in addition.
 * The loop exits when every configured stream is inactive (file EOF reached or
 * client stopped), when the engine's maximum duration is reached, or on a stop
 * request (Ctrl+C).
 *
 * The live user of a network-mode file (network.closed_loop.live) is in
 * ApplicationClosedLoopLive.cpp; the byte sources both use are in
 * realtime/RealtimeStream.hpp, their stop request in app/StopRequest.hpp.
 */

#include "app/Application.hpp"
#include "app/StopRequest.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "config/SettingsInEffect.hpp"
#include "products/LiveEphemerisStore.hpp"   // the wire's stamped broadcast records (A records)
#include "products/NetworkProductIO.hpp"
#include "products/ProductCache.hpp"         // whether a precise clock file is loaded
#include "products/SsrCorrectionStore.hpp"
#include "realtime/PaceClock.hpp"     // the shared clock of a live rehearsal (network.pace.*)
#include "realtime/PacedFrames.hpp"   // the SBF file's blocks passed on at the clock
#include "realtime/RealTimeEngine.hpp"
#include "realtime/RealtimeStream.hpp"
#include "realtime/RtcmStreamReader.hpp"
#include "sbf/SbfStreamReader.hpp"

#include <fmt/format.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace GnssProcessor {

namespace {

/// The network's product file as the run reads it (realtime.network_products_path): the store its records fill, its
/// tail, and what the contract check remembers.  Empty without a path.
struct WireProducts {
    std::unique_ptr<SsrCorrectionStore> store;   ///< Outlives the engine, which holds a non-owning pointer to it.
    std::unique_ptr<NetworkProductTail> tail;
    /// Last poll of the tail; throttles the file stat to ~5 Hz.  (RTA-6)
    std::chrono::steady_clock::time_point last_poll;
    /// Content-epoch key (week·604800+tow) of the last producer heartbeat pushed into the store, so each H record is
    /// forwarded once (-1 = none yet).  (RTA-10)
    double         last_status_pushed_s     = -1.0;
    SbasisContract contract_expectation;
    bool           have_contract_expectation = false;
    bool           warned_contract_absent    = false;
    std::string    last_contract_fp;
    /// The wire carries the network's stamped broadcast records (S line brdcrec=1 on a "sp3+brdc:" wire): they are
    /// this path's broadcast records, the receiver's own GPS, Galileo and BeiDou records are not inserted.
    bool           wire_brdc_records         = false;
    long long      wire_brdc_inserted        = 0;
};

/// The processing.network_consumer profile applies the shared consumer couplings
/// (the same source as the closed-loop harness) before the engine is
/// constructed, so they shape the state vector.  It needs a product source, a
/// non-empty realtime.network_products_path (openWireProducts).  Both default off;
/// without them the realtime path is byte-identical.
///
/// Returns whether the profile is applied.
bool applyConsumerProfile(GnssConfig& config, LogManager& log_manager) {
    auto log = log_manager.getLogger("main_log");
    const std::string& net_products_path = config.getRealTimeConfig().network_products_path;
    const auto& ncc = config.getNetworkConsumerConfig();
    const bool consumer_profile_on = ncc.enable && !net_products_path.empty();
    if (ncc.enable && net_products_path.empty())
        log->warn("processing.network_consumer.enable is set but "
                  "realtime.network_products_path is empty — no product source; "
                  "the profile is NOT applied.");
    if (consumer_profile_on) {
        const std::vector<SettingInEffect> of_the_file = config.settingsInEffect();
        config.applyNetworkConsumerProfile(log_manager);
        logReplacedSettings(settingsThatDiffer(of_the_file, config.settingsInEffect()),
                            "The network-consumer profile's settings in effect otherwise than the file", "the file",
                            *log);
    }

    // One-time warnings for a file-tail consumer profile: some correction channels
    // reach the wire only conditionally (σ) or not at all (in-process iono).  (T3d)
    if (consumer_profile_on) {
        if (config.networkConsumePhaseBiasSigma())
            log->warn("Consumer: network.consume_phase_bias_sigma is on — the per-phase-bias σ "
                      "is received ONLY if the tailed producer emitted network.emit_phase_bias_sigma "
                      "(the P-record sigma= token, T3d); without it the σ is absent and the "
                      "R-inflation is inert.");
        if (config.getNetworkConfig().closed_loop.consume_network_iono)
            log->warn("Consumer: consume_network_iono is on with a file-tail source — the SH-VTEC "
                      "slant iono is an IN-PROCESS supply (pushSlantIono) with NO product wire "
                      "record, so a file-tail consumer cannot receive it (the setting is inert here).");
    }
    return consumer_profile_on;
}

/// Open the live tail of the network's product file (realtime.network_products_path) and the SsrCorrectionStore it
/// fills, both owned by @p wire, and route the engine's corrections to the store.
void openWireProducts(WireProducts& wire, RealTimeEngine& engine, const GnssConfig& config, bool consumer_profile_on,
                      const std::shared_ptr<spdlog::logger>& log) {
    const auto& rt_config = config.getRealTimeConfig();
    const std::string& net_products_path = rt_config.network_products_path;
    const auto& ncc = config.getNetworkConsumerConfig();
    std::unique_ptr<SsrCorrectionStore>& network_store = wire.store;   // written
    std::unique_ptr<NetworkProductTail>& product_tail = wire.tail;     // written

    // The handover of network epochs (network.closed_loop.epoch_wait_s, card RGW version 2) runs on the replay
    // path; the live path needs the user's observation buffer first, so a wait is refused here.
    if (config.getNetworkConfig().closed_loop.epoch_wait_s > 0.0)
        throw std::runtime_error("network.closed_loop.epoch_wait_s on the live path: the handover of network "
                                 "epochs needs the user's observation buffer, not yet built (the replay path "
                                 "runs it)");
    network_store = std::make_unique<SsrCorrectionStore>();
    // Opt-in: arm the code-domain band-wise bias fallback on the owned store
    // (RealTimeEngine::initialize arms it on the singleton).  (RTA-13)
    if (config.ssrBiasBandFallback())
        network_store->setCodeBiasBandFallback(true);
    // Opt-in: arm the orbit/clock coherence skew budget on the owned store.
    // The network clock records this store serves carry the producer's orbit
    // echo, so the withhold policy is applied here.
    if (const double skew = ncc.orbit_clock_max_skew_s; skew > 0.0)
        network_store->setOrbitEchoMaxSkew(skew);
    // Start-of-file join: replaying the whole file so far reconstructs every
    // discontinuity counter exactly (as for a fresh consumer start); a
    // producer restart mid-session is handled by the tail's rotation reopen.
    product_tail  = std::make_unique<NetworkProductTail>(net_products_path);
    const bool consume_clock = consumer_profile_on ? ncc.clock : true;
    const bool consume_bias  = consumer_profile_on ? ncc.bias  : true;
    // Orbit-overlay routing (RTA-8(a)).  Without the profile the legacy
    // coupled routing is kept (orbit follows the clock; byte-identical).  With
    // the profile, orbit_source selects: "external" (default) pins the orbit
    // overlay on the singleton, which the external RTS corrections stream
    // fills, while clocks/biases come from the owned store; "network" points
    // it at the owned store (for a future orbit-bearing product).
    RealTimeEngine::SsrOrbitSource orbit_source =
        RealTimeEngine::SsrOrbitSource::FollowClock;
    if (consumer_profile_on)
        orbit_source = (ncc.orbit_source == "network")
                           ? RealTimeEngine::SsrOrbitSource::Network
                           : RealTimeEngine::SsrOrbitSource::External;
    engine.setSsrStore(network_store.get(), consume_clock, consume_bias, orbit_source);
    log->info("Realtime network products (RTA-6): tailing '{}' into an owned store "
              "(consume clock {}, bias {}; orbit overlay {}; profile {}).",
              net_products_path, consume_clock ? "on" : "off",
              consume_bias ? "on" : "off",
              orbit_source == RealTimeEngine::SsrOrbitSource::FollowClock
                  ? "coupled to clock (legacy)"
                  : (orbit_source == RealTimeEngine::SsrOrbitSource::Network
                         ? "owned store (network)"
                         : "singleton (external RTS)"),
              consumer_profile_on ? "network_consumer" : "default flags");
    // Misconfiguration check (RTA-8(c)): network clocks are consumed while an
    // unfiltered external corrections stream still pushes clock content into
    // the singleton.  The singleton's clocks then shadow the network product
    // wherever the singleton is consulted (bias-only clock mode, the obs↔SSR
    // sync horizon, coverage census).  The remedy is to filter the stream.
    if (consumer_profile_on && ncc.orbit_source == "external"
        && rt_config.corrections.enabled && rt_config.corrections.accept == "all") {
        log->warn("Network-consumer profile is on with orbit_source=external, but the "
                  "external corrections stream has corrections_accept=\"all\" — its "
                  "1060/1066 clock content lands in the singleton store and may shadow "
                  "the network clock.  Set realtime.corrections.corrections_accept="
                  "\"orbit_only\" to ingest orbits (and URA) only.");
    }
}

/// The contract's key: a receipt with another key is checked again.  Eight fields that the check compares are not in it
/// (discfrac, discpv, discscope, dmscope, cbsetskip, pbhold and the pin pairs cbpin and gfpin): a receipt that changes
/// only one of them is not checked.
std::string contractFp(const SbasisContract& c) {
    // The identity fields (frame/cepoch/atx/oref) are part of the key, so a
    // producer restart with a different frame or ATX counts as a contract
    // change and re-runs the check.  (RTA-12)
    // The code-jump and set-change channel flags, the wind-up mode and the azimuth of
    // the satellite PCV tables are compared by checkContract, so a receipt that
    // changes only one of them must count as a contract change as well.
    return fmt::format("{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}",
                       c.decl.reference_receiver_id, c.decl.bias_sign,
                       c.decl.windup_yaw_model_id,
                       static_cast<int>(c.decl.amb_datum),
                       static_cast<int>(c.decl.isb_datum),
                       c.decl.emit_code_bias,
                       static_cast<int>(c.decl.code_bias_datum),
                       c.disc_threshold_m, c.emit_clock_disc,
                       c.apriori_product_id, c.staleness_horizon_s,
                       c.generation_id,
                       c.frame_id, c.coord_epoch, c.atx_id, c.orbit_ref,
                       c.code_bias_jump_test, c.clock_disc_on_set_change,
                       c.windup_mode, c.sat_pcv_azimuth_from_y);
}

/// Startup / per-change S-contract check (RTA-7(c)).
/// When the tail sees a contract (v2 header S line, or an RTA-5 re-broadcast
/// after a mid-file join), it is cross-checked against the consumer's declared
/// expectation.  A mismatch logs a warning and never aborts.  The check runs
/// once per contract change, keyed on the contract fields in contractFp; the
/// clock pivot is excluded, because a pivot-only refresh is a routine
/// handover.  The expectation is pivot-less (like the closed-loop per-receipt
/// check): the first received contract seeds it, overlaid with the profile's
/// optional expect_* pins, so a declared pin mismatches even on first
/// receipt.  The check runs on every consuming posture, with or without the
/// network_consumer profile: the legacy default-flags tail (profile off)
/// consumes clocks and biases as well, and the wind-up model-revision pin
/// below is a property of the binary, not of the operator profile, so a
/// pre-fix product must trip it on either path.
void checkConsumerContract(WireProducts& wire, const SbasisContract& file_contract, const GnssConfig& config,
                           const std::shared_ptr<spdlog::logger>& log) {
    const auto& ncc = config.getNetworkConsumerConfig();
    const std::unique_ptr<SsrCorrectionStore>& network_store = wire.store;
    std::string& last_contract_fp = wire.last_contract_fp;                     // written
    bool& wire_brdc_records = wire.wire_brdc_records;                          // written
    SbasisContract& contract_expectation = wire.contract_expectation;          // written
    bool& have_contract_expectation = wire.have_contract_expectation;          // written

    const std::string fp = contractFp(file_contract);
    if (fp == last_contract_fp) return;   // once per contract change
    last_contract_fp = fp;
    // A broadcast-referenced wire ("brdc:<nav>", a network on the broadcast orbit and clock): every correction
    // refers to the network's own broadcast records, which this live path does not receive (its records come
    // from the receiver or a caster, in another order and possibly another Galileo message).  It is refused
    // rather than run on records the corrections do not refer to.
    if (file_contract.apriori_product_id.rfind(kBrdcAprioriPrefix, 0) == 0) {
        log->error("Network products: the S line declares a broadcast orbit and clock a priori ('{}'{}); the live "
                   "path has no feed of the network's broadcast records, so the corrections cannot be applied. "
                   "Stopping.", file_contract.apriori_product_id,
                   file_contract.galileo_source.empty() ? std::string()
                                                        : ", Galileo " + file_contract.galileo_source);
        g_stop_requested.store(true, std::memory_order_relaxed);
        return;
    }
    // A product on precise files: its clocks are corrections to that clock file.  Without one the engine would add them
    // to the broadcast clock, so the run stops rather than start on wrong clocks.
    if ((!ncc.enable || ncc.clock) && isPreciseAprioriId(file_contract.apriori_product_id)
        && ProductCache::getInstance().getClockCount() == 0) {
        log->error("Network products: the S line names precise files a priori ('{}'), and this run has loaded no clock "
                   "file, so the network's clock corrections would be added to the broadcast clock.  Give the run that "
                   "clock file (a live socket or a corrections stream skips it), or leave the network's clocks out "
                   "(processing.network_consumer.clock false).  Stopping.", file_contract.apriori_product_id);
        g_stop_requested.store(true, std::memory_order_relaxed);
        return;
    }
    // A native broadcast clock wire ("sp3+brdc:"): every clock record refers to the stamped broadcast record
    // (iode=), so a satellite whose stamped record the store does not hold is left out of the epoch
    // (RealTimeEngine::dropUnheldStamped); with the records on the wire (brdcrec=1) the store holds the
    // network's records only.
    if (isNbpAprioriId(file_contract.apriori_product_id)) {
        network_store->setStampedClockWire(true);
        if (file_contract.brdc_records && !wire_brdc_records) {
            wire_brdc_records = true;
            LiveEphemerisStore::getInstance().setReceiverRecords(false);
            log->info("Network products: native broadcast clock wire '{}' with its stamped records (brdcrec=1): "
                      "the broadcast records are the wire's, the receiver's own GPS, Galileo and BeiDou records "
                      "are not inserted.", file_contract.apriori_product_id);
        } else if (!file_contract.brdc_records) {
            log->warn("Network products: native broadcast clock wire '{}' without its stamped records: the "
                      "broadcast records are the receiver's, and a satellite whose stamped record the store does "
                      "not hold is left out.", file_contract.apriori_product_id);
        }
    }
    if (!have_contract_expectation) {
        contract_expectation = file_contract;              // adopt the first receipt...
        contract_expectation.decl.clock_pivot_sat.clear(); // ...pivot-less (pivots evolve)
        if (!ncc.expect_reference_receiver.empty())
            contract_expectation.decl.reference_receiver_id = ncc.expect_reference_receiver;
        if (!ncc.expect_apriori_product_id.empty())
            contract_expectation.apriori_product_id = ncc.expect_apriori_product_id;
        // Identity pins (RTA-12): a declared expectation overrides the adopted
        // first receipt, so a pinned frame/ATX/orbit-ref mismatches even on
        // the first contract (checkContract compares each only when the
        // expectation is non-empty).
        if (!ncc.expect_frame_id.empty())
            contract_expectation.frame_id = ncc.expect_frame_id;
        if (!ncc.expect_atx_id.empty())
            contract_expectation.atx_id = ncc.expect_atx_id;
        if (!ncc.expect_orbit_ref.empty())
            contract_expectation.orbit_ref = ncc.expect_orbit_ref;
        // Wind-up model: pinned to what this binary implements, not to the
        // adopted receipt.  Every other field above is a config pin that
        // falls back to the file's own value, so checkContract compares that
        // value with itself.  That is adequate for conventions the operator
        // chooses and gives no check for one the code fixes.  A pre-fix
        // product (windup_id "nominal") absorbed +2*phi_wu into its satellite
        // clocks and phase biases; consuming it with the corrected model is a
        // phase-frame mismatch with no other symptom, and this pin is the only
        // check that reports it.  See docs/record/SPEC_phase_windup_sign.md section 8
        // item 2.
        contract_expectation.decl.windup_yaw_model_id = kWindUpYawModelId;
        // The wind-up mode is pinned the same way, to the mode this consumer runs:
        // the construction id above says which formula, the mode says how it is
        // applied (off, wrapped per epoch, or accumulated), and a consumer on
        // another mode than the producer is in a different phase frame by whole
        // cycles, which its ambiguities absorb without a trace.  A producer that
        // does not declare a mode is accepted, since it cannot be verified.
        contract_expectation.windup_mode = windUpModeOf(config);
        // The azimuth of the satellite PCV tables is pinned to the reading this
        // consumer runs, in both directions: a file without the token was made with
        // the mirror image.
        contract_expectation.sat_pcv_azimuth_from_y = satellitePcvAzimuthFromY(config);
        have_contract_expectation = true;
    }
    std::vector<std::string> mismatches;
    if (NetworkProductReader::checkContract(file_contract, contract_expectation,
                                            &mismatches)) {
        log->info("Network products: S-basis contract verified (ref rx '{}', "
                  "a-priori '{}', gid {}, wind-up mode {}).",
                  file_contract.decl.reference_receiver_id,
                  file_contract.apriori_product_id, file_contract.generation_id,
                  file_contract.windup_mode.empty()
                      ? "undeclared by the producer, unverified; this consumer runs '" +
                            contract_expectation.windup_mode + "'"
                      : "'" + file_contract.windup_mode + "'");
    } else {
        std::string joined;
        for (const auto& m : mismatches) {
            if (!joined.empty()) joined += "; ";
            joined += m;
        }
        log->warn("Network products: S-basis contract MISMATCH against the consumer "
                  "expectation — products may be in an incompatible frame (integer "
                  "recovery / counter replay compromised).  Continuing anyway.  {}",
                  joined);
    }
}

/// Poll the live network-product tail (RTA-6), throttled to ~5 Hz (200 ms):
/// the product cadence is seconds, and a fast file-replay loop would
/// otherwise stat the file thousands of times a second.  New epochs go
/// into the owned store, then the engine's obs↔SSR hold buffer is woken
/// as an RTCM SSR push would wake it (notifyProductsAdvanced ->
/// drainHeldObs).  Returns the number of new epochs.
std::size_t pollWireProducts(WireProducts& wire, RealTimeEngine& engine, const GnssConfig& config,
                             const std::shared_ptr<spdlog::logger>& log) {
    const std::unique_ptr<SsrCorrectionStore>& network_store = wire.store;
    const std::unique_ptr<NetworkProductTail>& product_tail = wire.tail;
    const bool& wire_brdc_records = wire.wire_brdc_records;
    long long& wire_brdc_inserted = wire.wire_brdc_inserted;                   // written
    bool& warned_contract_absent = wire.warned_contract_absent;                // written
    const std::string& last_contract_fp = wire.last_contract_fp;
    double& last_status_pushed_s = wire.last_status_pushed_s;                  // written

    const auto now = std::chrono::steady_clock::now();
    if (now - wire.last_poll < std::chrono::milliseconds(200)) return 0;
    wire.last_poll = now;
    std::size_t produced = 0;
    const auto new_products = product_tail->pollInto(*network_store);
    if (!new_products.empty()) {
        produced += new_products.size();
        log->debug("Network products: {} new epoch(s) from tail "
                   "(store size {}).",
                   new_products.size(), network_store->size());
        engine.notifyProductsAdvanced();   // product-arrival wake (RTA-6(d))
        for (const auto& rec : new_products) {
            if (rec.contract_refresh.present)
                checkConsumerContract(wire, rec.contract_refresh, config, log);
            // The network's stamped broadcast records of this epoch (A records), in file order.
            if (wire_brdc_records)
                for (const auto& eph : rec.brdc_records) {
                    LiveEphemerisStore::getInstance().insertTransmitted(eph);
                    ++wire_brdc_inserted;
                }
        }
        // A v1 / S-less wire never reaches checkConsumerContract, so
        // its conventions, the wind-up model revision in particular,
        // are never checked.  One warning is logged: a pre-fix
        // product (windup_id "nominal", +2*phi_wu absorbed into its
        // clocks and phase biases) cannot be told apart on such a
        // wire.  See docs/record/SPEC_phase_windup_sign.md §8.
        if (last_contract_fp.empty() && !warned_contract_absent) {
            warned_contract_absent = true;
            log->warn("Network products: stream carries no S-basis "
                      "contract (v1 wire) — conventions are "
                      "UNVERIFIABLE, including the carrier-phase "
                      "wind-up model revision (this binary: '{}'). "
                      "A pre-fix product is indistinguishable here; "
                      "re-emit with a v2 producer to make the frame "
                      "checkable.", kWindUpYawModelId);
        }
    }
    // Forward the producer's epoch-status heartbeat (H record) into the
    // owned store (RTA-10).  The tail's latest-status surface is read
    // rather than the per-record field, because the H of a fully withheld
    // epoch completes no product record: new_products can be empty while
    // the producer is withholding, which is when the consumer needs the
    // status.  Keyed on the heartbeat's content epoch so each H is pushed
    // once; the engine logs one line per status transition from the store.
    if (const auto hst = product_tail->lastStatus()) {
        const double hkey = hst->time.week * 604800.0 + hst->time.tow;
        if (hkey != last_status_pushed_s) {
            last_status_pushed_s = hkey;
            network_store->setProducerStatus(*hst);
        }
    }
    return produced;
}

} // namespace

int Application::runRealTime() {
    auto log = log_manager_.getLogger("main_log");
    log->info("Starting real-time processing mode");

    // The live user of a network-mode file runs from that file as the replay does (network.closed_loop.live,
    // runClosedLoopLive); app_mode real_time is the live path of a user-mode file.
    if (config_.isNetworkMode() && config_.getNetworkConfig().closed_loop.live) {
        log->error("network.closed_loop.live runs from the network-mode file as the replay does (app_mode post); "
                   "app_mode real_time is the live path of a user-mode file.");
        return 1;
    }

    if (!resolveData()) return 1;

    const auto& rt_config = config_.getRealTimeConfig();

    const bool consumer_profile_on = applyConsumerProfile(config_, log_manager_);

    // Declared before the engine so that its store outlives it.
    WireProducts wire;

    RealTimeEngine engine(config_, log_manager_);
    if (!engine.initialize()) {
        log->error("Failed to initialize real-time engine");
        return 1;
    }

    if (!rt_config.network_products_path.empty())
        openWireProducts(wire, engine, config_, consumer_profile_on, log);
    // Effective AR MW-WL suppression: the profile resolution when active
    // (explicit override, else the closed-loop-equivalent derivation), otherwise
    // the standalone processing.ar_ignore_mw_wl key (default false: no change).
    engine.setArIgnoreMwWl(consumer_profile_on ? config_.networkConsumerArIgnoreMwWl()
                                               : config_.arIgnoreMwWl());

    // An NTRIP stream with no password in the config reads its login from this netrc file
    // (empty: ~/.netrc, then ~/_netrc), the file the CDDIS downloads use.
    const std::filesystem::path& netrc_path = config_.getDownloadConfig().netrc_path;

    auto primary = openPrimary(rt_config, netrc_path, log_manager_);
    if (!primary) return 1;

    std::unique_ptr<RealtimeStream> corrections;
    if (rt_config.corrections.enabled) {
        corrections = openAuxRtcmStream("corrections", rt_config.corrections, netrc_path,
                                        log_manager_);
        if (!corrections) {
            log->warn("Corrections stream failed to start; continuing with obs-only mode");
        }
    }

    // Optional third stream: dedicated broadcast ephemeris (nav) for an
    // obs-only station that carries no 1019/1020/etc.  It routes to
    // feedRtcmFrame like corrections, and decoded nav lands in LiveEphemerisStore.
    // Without it, an obs-only primary yields 0 epochs (no orbit/clock baseline
    // for SSR).
    std::unique_ptr<RealtimeStream> ephemeris;
    if (rt_config.ephemeris.enabled) {
        ephemeris = openAuxRtcmStream("ephemeris", rt_config.ephemeris, netrc_path,
                                      log_manager_);
        if (!ephemeris) {
            log->warn("Ephemeris stream failed to start; broadcast orbits/clocks "
                      "will be unavailable unless the primary carries nav");
        }
    }

    // Primary stream wire format: RTCM3 (default) or Septentrio SBF.  The
    // corrections (IGS-SSR) and ephemeris (nav) streams are always RTCM.
    const bool primary_sbf = (rt_config.input_format == "sbf");
    log->info("Real-time primary format: {}", primary_sbf ? "SBF" : "RTCM3");

    // A live rehearsal (network.pace.*): the primary SBF file's blocks are passed on when the shared clock reaches
    // their time, so the observations arrive at the producer's pace.  Off, nothing is held and nothing is read from
    // the clock.
    const PaceClock pace = paceClockOf(config_.getNetworkConfig().pace.get());
    if (pace.armed() && !(primary_sbf && rt_config.input_type == "file"))
        throw std::runtime_error("network.pace on the live path paces an SBF file input only (realtime.input_type "
                                 "\"file\", input_format \"sbf\")");
    PacedFrames paced;
    if (pace.armed()) engine.armOutputAge(pace);

    RtcmStreamReader   primary_rtcm;
    SbfStreamReader    primary_sbf_framer;
    RtcmStreamReader   corr_framer;
    RtcmStreamReader   eph_framer;
    std::vector<uint8_t> scratch;

    // Per-stream SSR ingest policies (RTA-8(b)), parsed and validated at config
    // load; the parse helper only translates the vetted string.  The primary
    // stream is not filtered: it carries obs/nav, and any SSR embedded in it
    // keeps the legacy unfiltered behaviour.
    const auto corr_policy =
        RealTimeEngine::parseSsrAcceptPolicy(rt_config.corrections.accept);
    const auto eph_policy =
        RealTimeEngine::parseSsrAcceptPolicy(rt_config.ephemeris.accept);

    // Install the Ctrl+C / termination handler so a live stream can be ended
    // cleanly.  The flag is reset first in case runRealTime is re-entered.
    g_stop_requested.store(false, std::memory_order_relaxed);
    installStopHandler();
    log->info("Real-time session running — press Ctrl+C to stop");

    const auto wall_start = std::chrono::high_resolution_clock::now();
    wire.last_poll = std::chrono::steady_clock::now() - std::chrono::seconds(1);

    // Single-threaded multi-source poll loop.  Each iteration drains each
    // active source (the primary up to pumpFrames' byte budget, the
    // corrections and ephemeris streams one 4 KB chunk), frames the bytes, and
    // dispatches the frames to the engine, then polls the product tail.  When
    // no frame and no product record was handled this iteration, the loop
    // sleeps 1 ms to avoid a busy spin (file replay: streams are exhausted;
    // NTRIP/TCP: tryRead has already waited internally).  A stop request
    // (Ctrl+C) or the engine's maximum duration ends the loop so the flush/stop
    // below runs.
    while (!g_stop_requested.load(std::memory_order_relaxed)
           && !engine.maxDurationReached()
           && (primary->active() || (corrections && corrections->active())
                                 || (ephemeris   && ephemeris->active()) || !paced.held.empty())) {
        std::size_t produced = 0;

        if (pace.armed()) {
            // Read ahead only a little beyond the clock; pass on what the clock has reached.
            if (primary->active() && pacedWantsMore(paced, pace.dataAt(paceWallNow())))
                produced += pumpFrames(*primary, primary_sbf_framer,
                    [&](const std::vector<uint8_t>& f) { pacedHold(paced, f); }, scratch, 0);
            produced += pacedRelease(paced, pace.dataAt(paceWallNow()),
                                     [&](const std::vector<uint8_t>& f) { engine.feedSbfFrame(f); });
        } else if (primary->active()) {
            // File replay polls with no extra delay (read returns
            // immediately on EOF); sockets poll with a short timeout (50 ms)
            // so the other streams get serviced.
            const int timeout_ms = (rt_config.input_type == "file") ? 0 : 50;
            if (primary_sbf) {
                produced += pumpFrames(*primary, primary_sbf_framer,
                    [&](const std::vector<uint8_t>& f) { engine.feedSbfFrame(f); },
                    scratch, timeout_ms);
            } else {
                // Forward the framer-boundary receipt stamp so the engine can
                // account sub-second receive→process latency.  (RTB-1(b))
                produced += pumpFrames(*primary, primary_rtcm,
                    [&](const std::vector<uint8_t>& f) {
                        engine.feedRtcmFrame(f, RealTimeEngine::SsrAcceptPolicy::All,
                                             primary_rtcm.lastFrameReceipt());
                    },
                    scratch, timeout_ms);
            }
        }
        if (corrections && corrections->active()) {
            const int timeout_ms = (rt_config.corrections.input_type == "file") ? 0 : 50;
            // Single chunk (max_drain_bytes=4096): SSR is sparse but required;
            // it is serviced every iteration and not throttled by the obs drain.
            // Frames from this stream carry its ingest accept policy (RTA-8(b))
            // and the framer-boundary receipt stamp (RTB-1(b)).
            produced += pumpFrames(*corrections, corr_framer,
                [&](const std::vector<uint8_t>& f) {
                    engine.feedRtcmFrame(f, corr_policy, corr_framer.lastFrameReceipt());
                },
                scratch, timeout_ms, 4096);
        }
        if (ephemeris && ephemeris->active()) {
            const int timeout_ms = (rt_config.ephemeris.input_type == "file") ? 0 : 50;
            // Single chunk, as for corrections: broadcast nav is sparse and is
            // serviced every iteration so the obs drain cannot starve it.
            produced += pumpFrames(*ephemeris, eph_framer,
                [&](const std::vector<uint8_t>& f) {
                    engine.feedRtcmFrame(f, eph_policy, eph_framer.lastFrameReceipt());
                },
                scratch, timeout_ms, 4096);
        }
        if (wire.tail) produced += pollWireProducts(wire, engine, config_, log);
        if (produced == 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }

    // Every stream went inactive (file EOF / client stopped), the maximum
    // duration was reached, or a stop was requested.  Restore the default signal
    // disposition (a second Ctrl+C during teardown then kills the process) and
    // submit the final buffered epoch before teardown so the last observations
    // and trace rows are kept.
    removeStopHandler();
    if (g_stop_requested.load(std::memory_order_relaxed))
        log->info("Stop requested (Ctrl+C) — flushing and shutting down cleanly");
    else if (engine.maxDurationReached())
        log->info("Max processing duration reached — flushing and shutting down cleanly");

    engine.flush();
    if (pace.armed()) log->info("{}", pacedRunEndLine(paced, pace.speed));

    primary->stop();
    if (corrections) corrections->stop();
    if (ephemeris)   ephemeris->stop();

    const auto wall_end = std::chrono::high_resolution_clock::now();
    const auto dur_ms   = std::chrono::duration_cast<std::chrono::milliseconds>(
                            wall_end - wall_start).count();
    const uint64_t pframes    = primary_sbf ? primary_sbf_framer.framesExtracted()
                                            : primary_rtcm.framesExtracted();
    const uint64_t pdiscarded = primary_sbf ? primary_sbf_framer.bytesDiscarded()
                                            : primary_rtcm.bytesDiscarded();
    log->info("Real-time session ended: {} epochs, {} ms wall, primary frames={}/discarded={}, "
              "corrections frames={}/discarded={}, ephemeris frames={}/discarded={}",
              engine.epochCount(), dur_ms,
              pframes, pdiscarded,
              corr_framer.framesExtracted(), corr_framer.bytesDiscarded(),
              eph_framer.framesExtracted(),  eph_framer.bytesDiscarded());
    if (wire.wire_brdc_records)
        log->info("Network products: {} broadcast record(s) from the wire inserted into the store; {} receiver "
                  "record(s) ignored.", wire.wire_brdc_inserted,
                  LiveEphemerisStore::getInstance().receiverRecordsIgnored());

    return 0;
}

} // namespace GnssProcessor
