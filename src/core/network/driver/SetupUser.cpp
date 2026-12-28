/**
 * @file SetupUser.cpp
 * @brief @internal The setup stages of the built-in user (network.closed_loop): its layout notes and its engine.
 *
 * Two stages of kNetworkSetupStages (ApplicationNetworkSetup.cpp).  The user is a held-out station: it is never one of
 * the joint solve's stations.  It reads the network's products from the setup's own store, not from the process-wide
 * one.  With consume_network_products off it is a baseline on precise products, and with consume_network_clock off it
 * keeps their clocks and orbits.
 * app/ClosedLoopUser.cpp builds the same user for the replay and the live path.
 */

#include "network/driver/SetupStages.hpp"

#include "app/ClosedLoopUser.hpp"   // closedLoopUserReplacedLine
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "config/SettingsInEffect.hpp"
#include "logging/LogManager.hpp"
#include "math/Coordinates.hpp"
#include "network/driver/SetupResult.hpp"
#include "network/solve/Sbasis.hpp"            // SbasisDeclaration
#include "realtime/ArObserve.hpp"              // WireChainContext
#include "realtime/RealTimeEngine.hpp"
#include "rinex/MultiRinexSync.hpp"
#include "rinex/RinexParser.hpp"

#include <Eigen/Dense>
#include <spdlog/spdlog.h>

#include <memory>
#include <string>

namespace GnssProcessor {

// Names the filter options that set only the built-in user's layout.
int networkSetupUserLayoutNotes(const NetworkSetupEnv& env, NetworkSetupResult& setup) {
    const GnssConfig& config_ = env.config;
    const std::shared_ptr<spdlog::logger>& log = env.log;

    // A network station has the layout of its own parameter set: the receiver clock, the wet
    // delay, one inter-system bias per constellation and the network's own optional columns
    // (network.estimate_tropo_gradients).  The single-receiver filter's optional columns set
    // only the consumer's layout: the consumer is configured by a copy of this configuration,
    // and the loader refuses a flag when no consumer runs
    // (GnssConfig::validateNetworkUserLayoutFlags_).
    {
        const auto consumerOnly = [&](bool on, const char* key, const char* network_key) {
            if (!on) return;
            log->info("Network: {} sets the closed-loop consumer's layout, not the stations'{}.",
                      key, network_key != nullptr
                               ? std::string(" (the stations' key is ") + network_key + ")"
                               : std::string());
        };
        consumerOnly(config_.estimateVelocity(), "estimation.estimate_velocity", nullptr);
        consumerOnly(config_.estimatePhaseClock(), "estimation.estimate_phase_clock", nullptr);
        consumerOnly(config_.estimateTropoGradients(), "estimation.estimate_tropo_gradients",
                     "network.estimate_tropo_gradients");
        consumerOnly(config_.enableImu(), "imu.enabled", nullptr);
        consumerOnly(config_.getStateAmbiguityBasis() == StateAmbiguityBasis::NlWl,
                     "estimation.state_ambiguity_basis nl_wl", nullptr);
        consumerOnly(config_.enableBetweenSatelliteSd(), "estimation.between_satellite_sd.enabled",
                     nullptr);
    }
    return 0;
}

// The built-in user: the held-out station's real-time engine, fed from the owned store.
int networkSetupClosedLoopUser(const NetworkSetupEnv& env, NetworkSetupResult& setup) {
    const GnssConfig& config_ = env.config;
    LogManager& log_manager_ = env.log_manager;
    const std::shared_ptr<spdlog::logger>& log = env.log;
    const NetworkConfig& nc = env.config.getNetworkConfig();
    const ClosedLoopConfig& cl = env.config.getNetworkConfig().closed_loop;
    const bool closed_loop_on = setup.closed_loop_on;
    MultiRinexSync& sync = *setup.sync;
    SsrCorrectionStore& network_store = setup.network_store;
    const SbasisContract& pending_contract = setup.pending_contract;

    // --- Closed-loop consumer (held-out station) ----------------------------
    // The held-out station runs the user-side PPP-RTK and AR pipeline through a
    // RealTimeEngine fed epoch by epoch from RINEX replay, with its SSR consumption
    // pointed at the owned network_store, never the singleton (with
    // closed_loop.consume_network_products off it runs on precise products only, as
    // a baseline).  Each epoch the producer emits into network_store and the consumer
    // then reads that epoch, which tests whether the project's own user engine
    // recovers integers from the producer's products on an independent station.
    setup.consumer_config = config_.deriveClosedLoopConsumerConfig();
    GnssConfig& consumer_config = setup.consumer_config;
    auto& consumer = setup.consumer;
    setup.cl_truth_arp = Eigen::Vector3d(cl.station.position_ecef.data());
    if (closed_loop_on) {
        // Reduce the configured (monument-referenced) truth into the ARP frame the
        // consumer estimates in, using the held-out station's own RINEX header.  A
        // zero eccentricity leaves the value bit-identical.  The held-out station of the field
        // reference file, WTZZ00DEU, has its antenna 0.284 m above its marker, so its truth moves.
        if (const RinexParser* cl_parser = sync.parserOf(cl.station.name)) {
            setup.cl_truth_hen = cl_parser->getAntennaDeltaHen();
            setup.cl_truth_arp = Coordinates::markerToArp(setup.cl_truth_arp, setup.cl_truth_hen);
            if (setup.cl_truth_hen.norm() > 1e-6)
                log->info("Network closed-loop: truth for '{}' reduced marker -> ARP via "
                          "ANTENNA: DELTA H/E/N ({:.4f}, {:.4f}, {:.4f}) m — the consumer state "
                          "is antenna-referenced, the configured coordinate is the monument; "
                          "grading them directly would bias up_m by the eccentricity.",
                          cl.station.name, setup.cl_truth_hen(0),
                          setup.cl_truth_hen(1), setup.cl_truth_hen(2));
        } else {
            log->warn("Network closed-loop: no parser for held-out station '{}' — truth used "
                      "as configured (no marker -> ARP eccentricity reduction).", cl.station.name);
        }
        // Point the consumer's RinexParser at the held-out station so its header
        // (antenna type, approximate position) seeds the consumer correctly; the
        // per-epoch observations themselves come from the synced roster in the epoch
        // loop.
        consumer_config.setObservationPath(cl.station.rinex_path);
        log->info("Network closed-loop: the user beside its file: {}",
                  closedLoopUserReplacedLine(config_, consumer_config));
        logReplacedSettings(settingsThatDiffer(config_.settingsInEffect(), consumer_config.settingsInEffect()),
                            "Network closed-loop: the user's settings in effect otherwise than its file", "the file",
                            *log);
        consumer = std::make_unique<RealTimeEngine>(consumer_config, log_manager_);
        if (!consumer->initialize()) {
            log->error("Network closed-loop: consumer engine initialize() failed; "
                       "disabling the harness for this run.");
            consumer.reset();
        } else {
            // Direct LAMBDA on the network-bias-corrected float must not also take the
            // MW WL, which is in the .BIA frame (see setArIgnoreMwWl).  wl_only AR keeps
            // the MW WL by definition.
            consumer->setArIgnoreMwWl(!consumer_config.getArWlOnly());
            // Arm the per-satellite readout (network.trace_consumer_sat) before the
            // product-routing branch below, so the instrument also exists on the
            // baseline arm (consume_network_products = false): a consumer that consumes
            // no products still has ambiguities, iono states and residuals, and the A/B
            // between the two arms is one of the comparisons this trace serves.
            consumer->setConsumerSatTrace(nc.trace_consumer_sat);
            // The wire's phase-datum declaration for the observe-mode integer search, as the
            // producer stamps it on the S line: the pending contract's when a product file is
            // requested (the contract is built only then), else the choice the contract builder
            // makes from the configuration.  The chain components of the phase biases follow
            // with each emitted epoch (networkEmitStore).
            if (consumer_config.arObserve()) {
                WireChainContext chain;
                chain.amb_datum = static_cast<int>(
                    pending_contract.present
                        ? pending_contract.decl.amb_datum
                        : (config_.networkPhaseDatumEq34()
                               ? SbasisDeclaration::AmbDatum::SingleReceiverChain
                               : SbasisDeclaration::AmbDatum::PivotReceiverZeroAmbiguity));
                consumer->setWireChainContext(chain);
            }
            const bool undiff = cl.consumer_undifferenced;
            if (undiff)
                log->info("Network closed-loop: UNDIFFERENCED user model — direct per-band "
                          "LAMBDA on the network-bias float (no BSSD, no WL/NL cascade); the "
                          "resolver forms the between-satellite difference internally. AR fires "
                          "once the 3D position σ converges below the FORCE-CAPPED gate "
                          "({:.2f} m; undiff NL LAMBDA is clamped to ≤0.20 m at load — "
                          "GnssConfigLoad applyNetworkConsumerCouplings). T2c: the per-epoch "
                          "'ar_gate' column of closed_loop_trace.csv attributes which gate "
                          "(sigma_gate/min_epochs/no_candidates/ratio_battery) zeroed AR.",
                          consumer_config.getArMaxPositionSigma());
            else if (consumer_config.getArMode() > 0 && !consumer_config.getArWlOnly()
                     && !consumer_config.getArWlFromFloat())
                log->warn("Network closed-loop: differenced (BSSD) user with ar_wl_only=false and "
                          "estimation.ambiguity_resolution.wl_from_float off: one search takes every signal's "
                          "integers from the float at once, with no wide lane fixed first.  It can take long and "
                          "fail while the float is not converged.  Prefer wl_from_float=true, ar_wl_only=true or "
                          "consumer_undifferenced=true.");
            if (cl.consume_network_products) {
                // Consume the producer's own products (never the singleton).
                // consume_network_clock gates the clock overlay: false keeps precise
                // SP3/CLK and consumes only the network phase bias (the clean
                // integer-recovery test).
                consumer->setSsrStore(&network_store, cl.consume_network_clock, /*bias=*/true);
                // Strong (ionosphere-corrected) user model: consume the network's SH-VTEC
                // slant iono as a tight per-satellite BLUP prior (the producer fills the
                // store's slant-iono channel each epoch in the run loop).  Off by default:
                // the consumer floats its own iono (byte-identical).
                consumer->setConsumeNetworkIono(cl.consume_network_iono);
                log->info("Network closed-loop: consumer '{}' initialized — AR mode {}, "
                          "wl_only {} — reading the OWNED network store ({}{}).",
                          cl.station.name, consumer_config.getArMode(),
                          consumer_config.getArWlOnly() ? "on" : "off",
                          cl.consume_network_clock
                              ? "full: network clock + phase bias"
                              : "bias-only: precise clock + network phase bias",
                          cl.consume_network_iono ? " + SH-VTEC slant iono" : "");
            } else {
                log->info("Network closed-loop: consumer '{}' initialized — AR mode {}, "
                          "wl_only {} — BASELINE mode (precise products only, network "
                          "store NOT injected).",
                          cl.station.name, consumer_config.getArMode(),
                          consumer_config.getArWlOnly() ? "on" : "off");
            }
        }
    }
    return 0;
}

}  // namespace GnssProcessor
