#pragma once
/**
 * @file SetupResult.hpp
 * @brief @internal Handoff aggregate of Application::runNetwork's setup phases:
 *        everything Phases 2-4 and the product sink / contract /
 *        closed-loop-consumer setup produce for the run loop.
 *
 * Application::networkSetup_() fills it in place as an out-parameter.  It is
 * non-copyable and non-movable because run-long references pin member
 * addresses:
 *   - MultiRinexSync stores a `const BaselineConfig&` to @ref roster,
 *   - the closed-loop RealTimeEngine stores a `GnssConfig&` to
 *     @ref consumer_config and a raw pointer to @ref network_store
 *     (setSsrStore), a pointer the engines of @ref station_users hold too, and
 *   - every NetStation's PppModel holds a reference into @ref sync's parsers
 *     (so @ref stations is declared after @ref sync and destroyed first).
 * The member declaration order below is normative: it encodes the construction
 * prerequisites and, reversed, the destruction-order dependencies.  The run loop
 * binds `auto& X = setup.X;` aliases for the members it uses.
 */

#include "config/GnssConfig.hpp"                    // GnssConfig (consumer_config), BaselineConfig via GnssConfigTypes
#include "rinex/MultiRinexSync.hpp"
#include "network/driver/RunTypes.hpp"               // NetStation
#include "network/solve/Sbasis.hpp"                 // SatHealth
#include "network/solve/PivotElection.hpp"          // NetworkPivotCoverage
#include "atmosphere/SphericalHarmonicIonosphere.hpp"
#include "products/BroadcastEphemerisTypes.hpp"     // BroadcastEphemeris (brdc_rts nav staging)
#include "products/BrdcRecordFeed.hpp"              // the brdc_rts feed rule (network.brdc_feed), shared with the replay
#include "products/BrdcClockApriori.hpp"            // native broadcast clock a priori
#include "products/SsrCorrectionStore.hpp"
#include "products/NetworkProductEmitter.hpp"
#include "products/NetworkProductIO.hpp"            // NetworkProductWriter, SbasisContract
#include "network/emit/LinkIono.hpp"                // NetworkLinkIonoWire
#include "network/emit/BrdcWire.hpp"                // NetworkBrdcRecordWire (the A records)
#include "realtime/RealTimeEngine.hpp"
#include "network/qc/StationReturn.hpp"           // StationUserSet (network.station_verdict_return)

#include <Eigen/Dense>

#include <cstddef>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace GnssProcessor {

    /// @brief Availability instant of a staged broadcast nav record under the run's feed rule
    /// (@c network.brdc_feed, @c network.brdc_switch_delay_s): its toc, or its transmission time plus the switch
    /// delay, on the GPS-continuous scale (a BDS time in native BDT is shifted to the GPS scale, following
    /// LiveEphemerisStore's toe convention).  Called by the epoch-loop feed.  The setup-side staging sort
    /// (@c BrdcRecordFeed::stage) and the replay's feed read the same @c brdcFeedGpsSeconds this forwards to, so the
    /// sort order and the feeds cannot diverge (replay parity).
    /// @param e       The broadcast navigation record.
    /// @param timing  The run's feed rule (@c NetworkSetupResult::brdc_feed_timing).
    /// @return The record's feed instant on the GPS-continuous scale (s).
    inline double navAvailabilityGpsSeconds(const BroadcastEphemeris& e, const BrdcFeedTiming& timing) {
        return brdcFeedGpsSeconds(e, timing);
    }

    /// @brief The handoff aggregate of the network setup phases: everything the run loop reads
    /// from the setup (the member order is normative, see the file banner).
    ///
    /// @internal See the file banner.  Plain aggregate.
    struct NetworkSetupResult {
        /** @brief Default constructor: every member starts empty or at its stated default. */
        NetworkSetupResult() = default;
        /** @brief Deleted: run-long references pin the member addresses (see the file banner). */
        NetworkSetupResult(const NetworkSetupResult&) = delete;
        /** @brief Deleted: the setup result is not copy-assignable (address-pinned members).
         *  @return Not applicable: the operator is deleted. */
        NetworkSetupResult& operator=(const NetworkSetupResult&) = delete;

        /// Phase 2: sync roster (clock-datum station as reference).  sync holds a
        /// reference to this member, so it is declared first and never reassigned
        /// after the sync is constructed.
        BaselineConfig roster;
        /// Phase 2: multi-station ingestion/alignment.  unique_ptr because the
        /// class deletes its assignments (reference members) and its ctor needs
        /// the finished roster.
        std::unique_ptr<MultiRinexSync> sync;
        bool closed_loop_on = false;  ///< The held-out closed-loop consumer is armed (network.closed_loop enabled with a station named).
        bool brdc_rts = false;        ///< The a-priori orbit and clock source is the broadcast ephemeris (network.apriori_source brdc_rts).
        /// The records of the broadcast navigation file (files.navigation_path) in file order, parsed by the first
        /// stage that asks for them (@ref networkSetupNavRecords) and given back when the setup ends.
        std::optional<std::vector<BroadcastEphemeris>> nav_records;
        /// Staged broadcast nav records and the progressive feed cursor (brdc_rts
        /// only; empty otherwise).  The epoch loop's LiveEphemerisStore catch-up feed
        /// advances the cursor.
        std::vector<BroadcastEphemeris> brdc_nav_staged;
        std::size_t brdc_nav_cursor = 0;  ///< Index of the next staged record the epoch loop has yet to feed.
        /// The rule the staged records were sorted by and are fed by (brdc_rts only): by toc (the default), or at
        /// the transmission time plus the switch delay (network.brdc_feed transmission, network.brdc_switch_delay_s).
        BrdcFeedTiming brdc_feed_timing;
        /// Under @c network.apriori_source @c sp3_brdc_clock: the native broadcast
        /// clock a priori (selector, offset table from 00:00 of the observation day,
        /// transmission-time store feed, wire stamp), built in Phase 3 from the navigation file's GPS records and,
        /// when Galileo is active, its F/NAV ones.  Every producer station's model reads its a priori clock
        /// from it; the epoch loop feeds the store from it; the emit seam stamps the wire
        /// with it.  Null in every other mode.
        std::unique_ptr<BrdcClockApriori> brdc_apriori;
        /// Per-satellite geometry-free pin target in metres, `c * T_GD` from the
        /// navigation message, for `network.sat_gf_datum: "broadcast_tgd"`.
        /// Latched for the run: read once at setup, and replaced at most once, at a warm resume, by the values the
        /// snapshot's writer latched (@c network.resume_chain_restore), because a datum that changed mid-run would
        /// step the emitted code biases and the estimable ionosphere together with nothing on the wire declaring it.
        /// Empty in every other mode, so the row builder falls back to a zero
        /// target instead of guessing.
        std::map<std::string, double> sat_gf_target_m;
        /// The run's processing window [window_t0_s, window_t1_s) in continuous GPS
        /// seconds, computed once right after the multi-station sync with the epoch
        /// loop's own bounds (the first synced epoch plus @c network.start_offset_hours;
        /// the start plus @c processing.max_duration_s, else 1 s past the last synced
        /// epoch).  Read by the setup (the group-delay latch, the S contract's a-priori identity, the satellite
        /// health, the broadcast clock table) and after it by the knobs, the satellites' block types, the wet-delay
        /// birth prior, the chain memory and the fault injector.
        double window_t0_s = 0.0;  ///< Start of the processing window (continuous GPS seconds).
        double window_t1_s = 0.0;  ///< End of the processing window (continuous GPS seconds, exclusive).
        /// Under @c network.sat_health or @c network.pivot_election: every satellite's
        /// broadcast health over time, built at setup from the navigation file.  Read by
        /// the synced-epoch door ("exclude") and by the clock-pivot election ("pivot" and
        /// the coverage election).  Empty when both knobs are off.
        NetworkSbasis::SatHealth sat_health;
        /// Under "exclude": the observations the door removed inside the processing
        /// window, per satellite.  (The door also clears the synced epochs outside the
        /// window, which no reader processes.)
        std::map<std::string, long long> sat_health_removed;
        /// Under @c network.pivot_election: the predictor of the coverage election (the
        /// roster, the orbit product nodes and the Sun), built once per run by
        /// @ref networkPivotCoverageArm after the stations exist.  Null when the knob is off.
        /// Holds the memo of the latest rankings and the list of elections made, so the
        /// preview before the rows and the solve glue share one ranking per epoch.
        std::unique_ptr<NetworkPivotCoverage> pivot_coverage;
        /// Phase 3b: the co-estimated SH-VTEC field model (estimate_iono_sh), or
        /// null (external-GIM / no-iono paths).
        std::unique_ptr<SphericalHarmonicIonosphere> sh_model;
        /// The dual-layer field's second-shell basis (layer2_max_degree > 0), or
        /// null (single-layer path).  Non-null only when sh_model is non-null.
        std::unique_ptr<SphericalHarmonicIonosphere> sh_model2;
        /// Phase 4: the stations (parameter set, model, row inputs, slip detectors), pivot at index 0.  Elements
        /// hold references into sync's parsers, so this is declared after sync.
        std::vector<NetStation> stations;
        // Per-station compute parallelism knobs (seam_on / hw_max_threads are
        // setup-internal and not exported).
        int  n_sta_total  = 0;      ///< Producer stations built (the size of @c stations).
        bool parallel_on  = false;  ///< The per-station parallel produce is in use (network.parallel_stations set, more stations than the configured minimum, and more than one hardware thread).
        int  n_threads    = 1;      ///< Threads of the per-station parallel produce (1 when @c parallel_on is false).
        int  seam_threads = 1;      ///< Threads of the post-solve carry-fold and innovation-gate seam (1 runs the serial path).
        bool carry_par    = false;  ///< The invariant-carry dense algebra is Eigen-threaded (needs @c parallel_on and network.parallel_carry).
        /// Owned product sink, kept separate from the SsrCorrectionStore singleton
        /// for closed-loop isolation.  The type is non-movable (mutex), and the
        /// consumer retains &network_store for the whole run; this member is why the
        /// struct itself is non-movable.
        SsrCorrectionStore network_store;
        /// Product emitter.  Its ctor takes the disc-threshold and channel toggles,
        /// so it is an optional emplaced at the former construction point.  It is
        /// handed off rather than re-derived because the warm resume restores
        /// its counters.
        std::optional<NetworkProductEmitter> emitter;
        /// Optional on-disk product serialization + deferred v2 S-basis contract.
        std::unique_ptr<NetworkProductWriter> product_writer;
        std::filesystem::path prod_path;  ///< Product file path (network.product_output_path; a relative path lies under the log directory); empty when no product file is written.
        SbasisContract pending_contract;  ///< The S-basis contract fields known at setup; the realized pivots merge in at the first emit.
        bool           contract_pending = false;  ///< Gates the one-shot deferred construction of the product writer at the first emit.
        /// The run count on the first S line of the product file this run replaces (network.emit_generation_id
        /// only; 0 without a file or a count): read at setup, before the stale file is removed, and taken by the
        /// first emit's run count (SolPrep), so that two starts from one snapshot still put a new count on the wire.
        uint32_t       prior_product_run_count = 0;
        /// The network's slant ionosphere and station wet delays on their way to the product file
        /// (network.emit_link_iono; network.emit_zwd): the epoch's facts, noted by the ring-fix
        /// and ionosphere stages and written by networkEmitLinkIono, and the run counters.  With both keys off only
        /// network.emit_epoch_end touches it (networkEmitStore counts its Z records here).
        NetworkLinkIonoWire link_iono;
        /// The stamped broadcast records on their way to the product file (network.emit_brdc_records): the
        /// epoch's stamps, noted by networkBrdcWire, and the records already written, by networkBrdcRecordsWrite.
        /// Untouched with the key off.
        NetworkBrdcRecordWire brdc_records;
        /// H heartbeats for withheld epochs that precede the deferred writer's open.
        /// Without them, a leg that opens inside a withhold era
        /// writes nothing for the whole era, which leaves "withheld" and "producer
        /// stopped" indistinguishable, the ambiguity the H line exists to resolve.
        /// The two withhold sites (rank gate, σ̂0 ceiling)
        /// append here while product_writer is null and a deferred v2 open is
        /// pending (contract_pending); the buffer is flushed in tow order right after
        /// the writer opens at the first emit.  A run that never emits logs a warning
        /// with the count at teardown (the v2 contract header cannot be stamped
        /// without a realized datum, so no file is created for it).
        std::vector<NetworkProducerStatus> pending_h_pre_open;
        /// Closed-loop consumer: the engine stores a GnssConfig& to
        /// consumer_config (address-pinned), so consumer_config is declared before
        /// consumer and outlives it.
        GnssConfig consumer_config;
        std::unique_ptr<RealTimeEngine> consumer;  ///< The held-out closed-loop consumer engine; null when the closed loop is off or its initialization failed.
        /// The station verdict's station-users (network.station_verdict_return): one still user per station out
        /// under proof, reading @ref network_store (declared after it, so destroyed first).  Empty with the key off.
        StationUserSet station_users;
        /// Closed-loop truth, reduced into the frame the consumer estimates.
        /// `network.closed_loop.station.position_ecef` is a published coordinate
        /// (IGS SSC / SIF / surveyed RINEX header) and therefore
        /// monument-referenced, whereas the consumer's position state is the ARP.
        /// Grading one against the other puts a constant vertical bias equal to the
        /// station eccentricity into `up_m`.  Resolved once here (the held-out
        /// station's RINEX header is loaded by `sync`); every consumer-error site
        /// reads this instead of re-deriving it from config.  Equals the configured
        /// value exactly when the header eccentricity is zero.
        Eigen::Vector3d cl_truth_arp{ Eigen::Vector3d::Zero() };
        /// The `ANTENNA: DELTA H/E/N` used for @ref cl_truth_arp (zero when none).
        Eigen::Vector3d cl_truth_hen{ Eigen::Vector3d::Zero() };

        /// @name Marker-to-antenna-reference-point roster census
        /// Filled at station build whether @c network.station_marker_to_arp is on
        /// or off, so an off run reports the size of the class it does not correct.
        /// Copied into the service counters by @ref networkMarkerArpCensusCopy,
        /// which the run-end readout and the run manifest read.
        /// @{
        /// Loaded roster stations whose header carries a nonzero eccentricity.
        int n_marker_arp_ecc       = 0;  ///< Count of roster stations with a nonzero header eccentricity.
        /// Of those, the ones reduced to the ARP (0 with the knob off).
        int n_marker_arp_reduced   = 0;
        /// Of those, the ones with |H|, |E| or |N| above 0.01 m.
        int n_marker_arp_over_1cm  = 0;
        /// Loaded roster stations whose header carries no eccentricity record at
        /// all; left at the configured coordinate in either state, and warned.
        int n_marker_arp_no_record = 0;
        /// Largest |H| on the roster, signed (0 when no station carries one).
        double marker_arp_max_h    = 0.0;
        /// The station @ref marker_arp_max_h belongs to (empty when none).
        std::string marker_arp_max_h_station;
        /// @}
    };

// ---- Run-end reports ----

struct NetworkRunEndView;

/**
 * @brief Run-end report: the stations as set up, in two sections.
 *
 * - The marker to antenna-reference-point roster reduction, in both knob
 *   states.  Gate: silent unless `ctx.counters.n_marker_arp_ecc > 0 ||
 *   ctx.counters.n_marker_arp_no_record > 0`.
 * - The sources of the stations' ocean tide loading (the line of the run
 *   start, logOceanTideSources): a warning when a station has none, silent
 *   with model_corrections.enable_ocean_tide_loading off.
 *
 * @param v The run at its end (network/runend/RunEnd.hpp).
 * @return 0 (this report does not set the exit code).
 */
int networkStationSetupRunEnd(const NetworkRunEndView& v);

// ---- End of the run-end reports ----

struct NetworkRunContext;

/**
 * @brief Copies the marker -> ARP roster census measured by networkSetup_ into the run's service counters.
 *
 * The run-end readout and the run manifest read the counters, and both report the census in
 * either knob state.  Setup builder: called once from Application::runNetwork.
 *
 * @param ctx The run context; its service counters are filled.
 * @param config_ The configuration (the marker -> ARP knob's arming state).
 * @param setup The setup result that measured the census.
 */
void networkMarkerArpCensusCopy(NetworkRunContext& ctx, const GnssConfig& config_, const NetworkSetupResult& setup);

} // namespace GnssProcessor
