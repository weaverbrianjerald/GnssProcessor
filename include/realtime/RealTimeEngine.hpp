/**
 * @file RealTimeEngine.hpp
 * @brief Real-time GNSS processing engine.
 *
 * Owns the full processing pipeline (state manager, PPP model, Kalman filter,
 * WLS estimator, slip detectors) and processes epochs one-at-a-time as they
 * arrive from a live data stream.  The engine is transport-agnostic: the
 * Application layer feeds it complete RTCM frames which it decodes, converts
 * to RinexObservation/RtcmSsrCorrection and runs through the same PPP
 * algorithm used by post-processing.
 *
 * Lifetime:
 *   1. Construct with config + log manager.
 *   2. Call initialize() to set up products, filter, models.
 *   3. Call feedRtcmFrame() each time a complete frame is available.
 *   4. processEpoch() runs when a full epoch of observations is buffered:
 *      feedRtcmFrame() calls it at each epoch boundary, and flush() processes
 *      the last buffered epoch after the stream ends.
 *   5. Query latest state via getState() / getPosition().
 */
#pragma once

#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "filter/KalmanFilter.hpp"
#include "aiding/AidingSourceManager.hpp"
#include "measurement/MeasurementModel.hpp"
#include "slip/MwSlipDetector.hpp"
#include "slip/TurboEditResolver.hpp"
#include "slip/SoftLliBridge.hpp"
#include "filter/AmbiguityResolver.hpp"
#include "model/PppModel.hpp"
#include "common/PppTypes.hpp"
#include "common/PppObservation.hpp"     // RtEpochContext::modeled_obs element type
#include "common/EpochMeasurement.hpp"   // RtEpochContext::meas_update
#include "common/GnssTypes.hpp"          // DropReason (RtEpochContext::drop_reasons)
#include "products/ProductParser.hpp"
#include "rinex/RinexParser.hpp"
#include "rtcm/RtcmParser.hpp"
#include "rtcm/LockTimeTracker.hpp"
#include "sbf/SubframeAssembler.hpp"
#include "filter/StateManager.hpp"
#include "logging/TraceLogger.hpp"
#include "math/WlsEstimator.hpp"
#include "math/TimeUtils.hpp"
#include "products/SsrCorrectionStore.hpp"   // SsrCorrectionStore + NetworkProducerStatus (RTA-10)
#include "realtime/PbDiscCarryLedger.hpp"    // Declared-step ambiguity carry ledger
#include "realtime/AmbLevelCheck.hpp"        // Consumer ambiguity level re-validation
#include "realtime/InnovationScreen.hpp"     // Consumer pre-update innovation screen
#include "realtime/UnrecordedSatGate.hpp"    // Consumer rule for satellites without a stream record
#include "realtime/StampedRecordGate.hpp"    // Consumer rule for satellites without their stamped broadcast record
#include "realtime/CodeBiasGap.hpp"          // Consumer response to a code signal without its stream code bias
#include "realtime/GrossRowTest.hpp"         // Consumer pre-update gross-error test of each satellite's code
#include "network/slip/ThreeCarrier.hpp"       // The three-carrier test's arc state, per-link result and counters (one owner with the network)
#include "network/qc/CrossSectionTest.hpp"     // The small cross-section pool of the three-carrier test's cold form
#include "network/slip/GfArcJump.hpp"          // The geometry-free jump test's arc state (one owner with the network)
#include "realtime/GfJumpUser.hpp"             // The user's geometry-free jump test: per-satellite result and counters
#include "slip/GfJumpWitness.hpp"              // What the satellite's other phases say to a geometry-free flag
#include "slip/PairStepDetector.hpp"           // The user's step test on two phases of one frequency
#include "slip/SlipResetWatch.hpp"             // What a slip test's resets met
#include "realtime/PbStepTranslateLedger.hpp"  // Every-step ambiguity translation ledger
#include "realtime/DatumHold.hpp"              // The keep-holds check of a datum change (card DHH)
#include "realtime/WindUpRestartResponse.hpp"  // The response to a wind-up accumulator restart
#include "realtime/MarkKeep.hpp"               // The keep check of a single-satellite mark (card SMK)
#include "realtime/OutputAge.hpp"              // The age of every output row in a live rehearsal (network.pace.*)
#include "realtime/ObsEpochBuffer.hpp"         // The user's buffer between two network epochs (card U1S)
#include "realtime/PhaseCarry.hpp"             // The user's 1 s carry: anchor, rows, solve, trace rows (card U1S)
#include "realtime/UnsettledFloat.hpp"         // The float kept through a satellite's unsettled time
#include "realtime/PbHoldLedger.hpp"         // Held phase-bias generation ledger
#include "realtime/EphemerisJumpLedger.hpp"  // Last-used broadcast record per satellite, range-jump test
#include "realtime/ConsumerSatTrace.hpp"     // Per-satellite consumer readout row
#include "realtime/ArObserve.hpp"            // Observe-mode integer search: rows, counters, wire chain context
#include "filter/HeldMemory.hpp"             // The detached hold's memory, its test and its trace row
#include "realtime/EpochCadence.hpp"         // Measured epoch spacing, source of the default data-gap threshold
#include "realtime/FloatPhaseScale.hpp"      // The receiver's own phase factor on float satellites' phase rows
#include "realtime/NetworkIonoConstraint.hpp" // The network's slant ionosphere read from a network run's traces (iono_file)
#include <Eigen/Dense>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <cstdint>
#include <array>
#include <map>
#include <set>
#include <limits>
#include <memory>
#include <optional>
#include <deque>
#include <string>
#include <vector>

namespace GnssProcessor {

struct NetworkProductRecord;   // products/NetworkProductIO.hpp (the wire source's records, card NIW)
struct RegionalWireUser;       // realtime/NetworkRegionalWire.hpp (the regional pair from the records, card RGW)
class SbfParser;               // sbf/SbfParser.hpp (one decoded SBF block)
class NetworkZwdPrior;         // realtime/NetworkZwdPrior.hpp (the user's wet-delay seed, network.closed_loop.zwd_prior)

/// One RTCM frame decoded for the live user (@ref RealTimeEngine::decodeRtcmFrame).
struct RtcmLiveFrame {
    int msg_type{ -1 };                                      ///< DF002, or -1 when the frame did not parse.
    std::optional<RtcmMsmFrameHeader> msm;                   ///< The MSM header, when an MSM4, MSM5 or MSM7.
    std::vector<RinexObservation> obs;                       ///< Its observations (an MSM's).
    std::vector<RtcmStationCoords> station_coords;           ///< A 1005 or 1006.
    std::vector<RtcmReceiverAntennaDescriptor> descriptors;  ///< A 1033.
    std::size_t navigation{ 0 };                             ///< Broadcast records put into the live store.
};

/**
 * @brief Self-contained real-time PPP processing engine.
 *
 * Encapsulates all processing components and exposes a simple frame-in /
 * state-out interface suitable for streaming operation.
 */
class RealTimeEngine {
public:
    /**
     * @brief Construct the engine.
     * @param config  Loaded GNSS configuration.
     * @param log_manager Application log manager.
     */
    RealTimeEngine(GnssConfig& config, LogManager& log_manager);

    /**
     * @brief Out-of-line (RealTimeEngine.cpp): the staged_rt_snap_ unique_ptr holds a
     *        forward-declared RtStateSnapshot, so the destructor must be emitted where
     *        the complete type is visible.
     */
    ~RealTimeEngine();

    /**
     * @brief Initialize products, filter and models.
     *
     * Must be called once before processing any data.  Loads static
     * products (ATX, BIA, broadcast nav) needed for real-time operation.
     *
     * @return true on success.
     */
    bool initialize();

    /**
     * @brief Per-stream SSR ingest accept policy (RTA-8(b)).
     *
     * Applied per frame on the SSR push path in @ref GnssProcessor::RealTimeEngine::feedRtcmFrame "feedRtcmFrame": the driver
     * (@c Application::runRealTime) passes the policy of the stream the frame
     * came from, so each stream can have its own filter.  Configured per
     * corrections/ephemeris stream with the @c corrections_accept key
     * (@c realtime.corrections.corrections_accept /
     * @c realtime.ephemeris.corrections_accept).
     *
     * @c OrbitOnly serves the wiring that takes orbits from the external RTS
     * stream and clocks and biases from the network product.  Without it, the
     * RTS stream's 1060/1066 combined records would put clock content in the
     * singleton and shadow the network clock wherever the singleton is
     * consulted.  Under @c OrbitOnly the stream's orbit and URA records are
     * pushed unchanged, standalone clock / code-bias / phase-bias /
     * high-rate-clock records are dropped, and combined orbit+clock records are
     * decomposed into an orbit-only push.  The store's combined-wins merge logic
     * is not involved: the combined record never enters the store.
     */
    enum class SsrAcceptPolicy {
        All,       ///< Push every decoded SSR record (default; byte-identical legacy path).
        OrbitOnly  ///< Push orbit + URA; drop clock/bias content; decompose combined → orbit.
    };

    /// Kinds of decoded SSR record the push path routes, one-to-one with the
    /// RtcmParser getters and the SsrCorrectionStore push API (RTA-8(b)).
    enum class SsrRecordKind {
        Orbit, Clock, Combined, CodeBias, PhaseBias, Ura, HighRateClock
    };

    /// What the push site does with one record under a policy (RTA-8(b)).
    enum class SsrPushAction {
        Push,           ///< Push the record unchanged.
        Drop,           ///< Do not push.
        DecomposeOrbit  ///< Combined under OrbitOnly: push only the orbit part (see combinedOrbitPart).
    };

    /**
     * @brief Ingest filter: maps a record kind to a push action (RTA-8(b)).
     *
     * Pure function, kept out of @ref feedRtcmFrame so the policy matrix is
     * unit-testable.  @c All → @c Push for every kind.  @c OrbitOnly →
     * @c Push for Orbit/Ura, @c DecomposeOrbit for Combined, @c Drop for
     * Clock/CodeBias/PhaseBias/HighRateClock.  The high-rate clock is clock
     * content (an additive delta on the clock polynomial), so it is dropped
     * with the rest of the clock family.
     *
     * @param policy The accept policy of the stream the record came from.
     * @param kind   The kind of decoded SSR record being routed.
     * @return @c Push, @c Drop or @c DecomposeOrbit: what the push site does with a record of
     *         @p kind under @p policy.
     */
    static SsrPushAction ssrPushAction(SsrAcceptPolicy policy, SsrRecordKind kind);

    /**
     * @brief Extract the orbit-only part of a combined orbit+clock record (RTA-8(b)).
     *
     * Copies sat / IODE / RAC delta + rate / received & content epochs /
     * IOD-SSR / reference-point tag into an @c SsrOrbitCorrection and discards
     * c0/c1/c2.  Pushing the result via @c SsrCorrectionStore::pushOrbit yields a
     * record whose @c getOrbitClock merge reports @c has_orbit=true,
     * @c has_clock=false.  The decomposition happens at the push site; the
     * store's combined-wins preference is left unchanged.
     *
     * @param rec The decoded combined orbit+clock record (not modified).
     * @return A new orbit-only correction carrying the orbit fields of @p rec; the clock
     *         polynomial is left out.
     */
    static SsrOrbitCorrection combinedOrbitPart(const SsrCombinedCorrection& rec);

    /**
     * @brief Parse a @c corrections_accept config string (RTA-8(b)).
     *
     * @c "all" (or empty, the unset default) → @c All; @c "orbit_only" →
     * @c OrbitOnly; anything else → @c All with @p recognized (when non-null)
     * set false so the caller can warn once.  Case-insensitive.
     *
     * @param value      The configured string (@c "all", @c "orbit_only" or empty).
     * @param[out] recognized Optional flag set true for a recognized value (including empty)
     *                   and false otherwise; may be null.
     * @return The parsed policy; @c All for an empty or unrecognized string.
     */
    static SsrAcceptPolicy parseSsrAcceptPolicy(const std::string& value,
                                                bool* recognized = nullptr);

    /**
     * @brief Feed a complete RTCM3 frame for decoding.
     *
     * Decoded observations are buffered internally.  When a new epoch
     * boundary is detected the previous epoch is automatically submitted
     * for processing via processEpoch().
     *
     * @param frame  Complete RTCM3 frame (header + payload + CRC).
     * @param accept SSR ingest policy for the stream this frame came from
     *        (RTA-8(b)).  The default, @c All, pushes every record, which keeps
     *        a caller that passes no policy byte-identical.  Observations,
     *        broadcast nav and station coordinates are never filtered; the
     *        policy acts only on the SSR push loop.
     * @param receipt Steady-clock receipt stamp from the framer boundary
     *        (@c RtcmStreamReader::lastFrameReceipt) for sub-second
     *        receive→process latency accounting (RTB-1(b)).  The stamp of the
     *        first frame that contributes observations to a buffered epoch is
     *        carried to that epoch's processEpoch and reported in the
     *        obs-backlog diagnostics; it never gates control flow.  Defaults to
     *        "now" (a caller without a framer stamp loses only the framer→feed
     *        skew).
     */
    void feedRtcmFrame(const std::vector<uint8_t>& frame,
                       SsrAcceptPolicy accept = SsrAcceptPolicy::All,
                       std::chrono::steady_clock::time_point receipt =
                           std::chrono::steady_clock::now());

    /**
     * @brief Feed a complete Septentrio SBF block for decoding.
     *
     * The SBF analogue of @c feedRtcmFrame: a MeasEpoch block carries a full
     * epoch of observations and is processed immediately; broadcast-ephemeris
     * blocks (GPSNav/GALNav/BDSNav/QZSNav/GLONav) are pushed into the live
     * ephemeris store.  SSR corrections still arrive via the RTCM corrections
     * stream; SBF carries only the rover observations and nav.
     *
     * @param block  Complete SBF block (Sync + CRC + ID + Length + body).
     */
    void feedSbfFrame(const std::vector<uint8_t>& block);

    /**
     * @brief Decode a complete SBF block without processing an epoch: its broadcast ephemeris and navigation
     *        subframes go into the live ephemeris store as in @ref feedSbfFrame, and its observations are returned.
     *
     * The live user of a network-mode file (@c network.closed_loop.live, app/ClosedLoopUser.hpp) joins the blocks of
     * one epoch itself and hands each epoch to the handover, which decides whether the filter runs it.  The a-priori
     * is not seeded from the receiver's PVT: that user's a-priori is the station's RINEX header, as for the replay.
     *
     * @param block  Complete SBF block (Sync + CRC + ID + Length + body).
     * @return The block's observations (empty for a block without them).
     */
    std::vector<RinexObservation> decodeSbfFrame(const std::vector<uint8_t>& block);

    /**
     * @brief The antenna eccentricity (ANTENNA: DELTA H/E/N) of the observation file's header the engine read at
     *        @c initialize (zero without one): the reduction of the closed-loop station's truth to the antenna
     *        reference point.
     * @return Up, east, north (m).
     */
    Eigen::Vector3d headerAntennaDeltaHen() const;

    /**
     * @brief Decode one RTCM frame for the live user without processing an epoch: its broadcast ephemeris goes into
     *        the live ephemeris store (as the receiver's, never over an IGS-stream record), and its observations, MSM
     *        header and station messages are returned.
     *
     * The live user (@c network.closed_loop.live) joins the messages of one epoch itself
     * (realtime/ObsEpochAssembly.hpp).  The frame goes through the engine's persistent parser, so the stream time
     * continues from frame to frame; @ref seedRtcmTimeAnchor gives it its first value.  The loss-of-lock bits from
     * the lock times are the caller's (realtime/RtcmLiveInput.hpp).
     *
     * @param frame One complete RTCM 3 frame.
     * @return What the frame held.
     */
    RtcmLiveFrame decodeRtcmFrame(const std::vector<uint8_t>& frame);

    /**
     * @brief Give the RTCM parser's stream time its first value (a file of another day replayed now would otherwise
     *        take its weeks from the host clock).
     * @param gps_s Continuous GPS seconds near the stream's first epoch.
     */
    void seedRtcmTimeAnchor(double gps_s) { rtcm_parser_.seedTimeAnchor(gps_s); }

    /**
     * @brief The header of a receiver without an observation file, from its station entry; read by
     *        @c initialize when no observation file is configured.  Call before @c initialize.
     * @param station The station entry (antenna, radome, antenna_delta_hen, approx_position_ecef, receiver_type).
     */
    void setStationHeader(const StationConfig& station) { station_header_ = station; }

    /**
     * @brief Whether the receiver's antenna (the header's, or the station entry's) has an ANTEX entry, with its
     *        radome or radome NONE.  Valid after @c initialize.
     * @return True when an entry matched.
     */
    bool receiverAntennaMatched() const;

    /**
     * @brief The receiver antenna type the engine uses (ANT # / TYPE).  Valid after @c initialize.
     * @return The type, empty when none.
     */
    std::string receiverAntennaType() const;

    /**
     * @brief The a priori of the header (or the station entry) reduced to the antenna reference point.
     *        Valid after @c initialize.
     * @return ECEF (m); zero without one.
     */
    Eigen::Vector3d headerArpPosition() const;

    /**
     * @brief Feed a set of observations directly (e.g. from RTCM replay file).
     *
     * @param observations  Observations for one epoch.
     */
    void feedObservations(const std::vector<RinexObservation>& observations);

    /**
     * @brief Feed one streaming IMU sample (real-time INS aiding).
     *
     * Buffers the sample into the IMU aiding source (if one is active); it is
     * consumed by the next epoch's @c predictAided over the (prev, current]
     * interval.  No-op when no IMU source is configured, so a GNSS-only stream
     * is unaffected.  The real-time IMU path is wired end to end but not yet
     * validated against live IMU data (the rooftop AsteRx-U is GNSS-only); see
     * docs/record/aiding_source_abstraction_design.md.
     *
     * @param sample Streaming aiding sample (kind == Imu).
     */
    void feedImuSample(const AidingSample& sample);

    /**
     * @brief Process any epoch still buffered for assembly.
     *
     * Epoch flushing in @c feedRtcmFrame is edge-triggered: a buffered epoch
     * is only submitted when the next epoch's first observation arrives.  On
     * stream stop / disconnect the final buffered epoch would otherwise be
     * dropped.  Call this once after the stream(s) end to process it.
     */
    void flush();

    /**
     * @brief The run-end report of a user of the network's products: every summary of this engine that such a user
     *        writes, in one order, to the @c rt_engine log.
     *
     * For the replay, the live user and the network's built-in user, which never call @ref flush.  Each summary is
     * silent unless its key is on or its event was counted, so a run with a key off keeps its log.  A new
     * summary of the user's side is one line of this function.
     *
     * @param tag Where the lines come from (for example "closed loop", "end of replay").
     */
    void logUserRunEndReport(const char* tag);

    /**
     * @brief Arm the age trace of a live rehearsal (@c logs/output_age.csv): every position put out from now on
     *        gets a row with its kind and its age on the shared clock.  Called by the live path only, when
     *        @c network.pace.* is armed; the producer's built-in user and the replay never write it.
     * @param clock The shared clock (not armed: nothing happens).
     * @return True when the trace is open.
     */
    bool armOutputAge(const PaceClock& clock);

    /**
     * @brief One output row of the age trace (nothing when it is not armed).
     * @param kind     An update row (the filter's update of an epoch) or a carried row (a second carried from an
     *                 anchor).
     * @param epoch_s  The row's epoch (continuous GPS seconds).
     * @param anchor_s The epoch a carried row is carried from (an update row: its own epoch).
     */
    void noteOutput(OutputKind kind, double epoch_s, double anchor_s);

    /// Log the age trace's run-end line (silent unless @ref armOutputAge armed it); @ref flush calls it, and so does
    /// the live user of a network-mode file, which never calls @ref flush.
    void logOutputAgeSummary();

    /**
     * @brief Process a single epoch of observations through the PPP pipeline.
     *
     * Steps: admission gates -> modeled observations -> WLS clock seed ->
     * KF predict -> cycle-slip detection -> SSR datum-break reactions ->
     * KF update (with measurement rebuild passes) -> ZWD and iono
     * pseudo-observation constraints -> AR -> state extraction and traces.
     *
     * @param epoch_obs Observations for this epoch.
     * @return true if the epoch was processed successfully.
     */
    bool processEpoch(const std::vector<RinexObservation>& epoch_obs);

    /// What @ref submitObservationEpoch did with one observation epoch (network.closed_loop.cadence, card U1S).
    enum class CadenceStep {
        Update,          ///< The filter ran (processEpoch returned true); under "network_epochs" a new anchor.
        UpdateRefused,   ///< The filter was called and returned false.
        Carried          ///< Under "network_epochs": a second between two network epochs, given by the carry.
    };

    /**
     * @brief Submit one observation epoch: the one entry of the consumer replay and the live feeds.
     *
     * Under the cadence "every_epoch" (the default) this is exactly @ref processEpoch, preceded by a check that
     * warns once when the observations come faster than the network's interval (the filter's stated accuracy is
     * not valid there: COVL at 1 s, NEES 14 times that of the 30 s user, USER_AT_ONE_SECOND_SPEC.md section 6).
     *
     * Under "network_epochs" the epoch enters the user's buffer.  At a network epoch the filter runs on the epoch
     * with the loss-of-lock flags of the seconds since the last handed epoch OR-ed in, and a successful update
     * becomes the carry's anchor; at any other second the carry gives the position (closed_loop_carry.csv) and
     * the filter does not run.
     *
     * @param obs The epoch's observations (one time).
     * @return What was done.
     */
    CadenceStep submitObservationEpoch(const std::vector<RinexObservation>& obs);

    /**
     * @brief Under "network_epochs": an epoch the consumer replay leaves out (before its window): its flags enter
     *        the buffer as the 30 s decimation would carry them, and a network epoch is taken and discarded.
     *        No-op under "every_epoch".
     * @param obs The epoch's observations.
     */
    void bufferOutsideWindow(const std::vector<RinexObservation>& obs);

    /**
     * @brief Under "network_epochs": the network epoch of @p obs was withheld by the producer or missed (the
     *        handover's skip, network.closed_loop.epoch_wait_s above 0).  Its observations enter the buffer and fold
     *        (their loss-of-lock flags wait for the next update), the filter does not run, and the carry goes on
     *        from the last update, its span past one interval.  Under "every_epoch" nothing is done.
     * @param obs The epoch's observations (one time, at a network epoch).
     * @return Carried under "network_epochs", else UpdateRefused (the filter did not run).
     */
    CadenceStep skipNetworkEpoch(const std::vector<RinexObservation>& obs);

    /**
     * @brief Under "network_epochs", for a handover that waits (network.closed_loop.epoch_wait_s above 0): one
     *        observation second at its arrival, its network epoch's update left for later.
     *
     * The second enters the buffer, its continuity is read and the carry gives its position from the last anchor,
     * as for any second between network epochs, also when the second is itself a network epoch whose records have
     * not arrived.  The update of that network epoch follows through @ref updateNetworkEpoch or
     * @ref skipNetworkEpochAt when the handover decides it.  Under "every_epoch" nothing is done.
     *
     * @param obs The second's observations (one time).
     * @return Carried under "network_epochs", else UpdateRefused (the filter did not run).
     */
    CadenceStep carryObservationEpoch(const std::vector<RinexObservation>& obs);

    /**
     * @brief Under "network_epochs": the update of network epoch @p t_n, decided after its second arrived (the
     *        handover's records of t_n complete, or the outage's run without them).
     *
     * The epoch of t_n is taken out of the buffer by its own time, with the loss-of-lock flags of the seconds
     * before it OR-ed in and none of the seconds after it; the filter runs on it, and a successful update becomes
     * the anchor, built from that taken epoch.  The anchor starts alive only the satellites without a break
     * (loss of lock, a missing second, the geometry-free step) after t_n: a satellite that broke between t_n and
     * the newest second was already out of the old anchor, and differencing it across its break would carry the
     * slip.  The update's row of closed_loop_carry.csv has the time of t_n and the mark "late:<seconds>" (the newest
     * second less t_n).  Under "every_epoch" nothing is done.
     *
     * @param t_n The network epoch.
     * @return Update or UpdateRefused (also when the buffer no longer holds t_n).
     */
    CadenceStep updateNetworkEpoch(const GnssTime& t_n);

    /**
     * @brief Under "network_epochs": network epoch @p t_n is skipped after its second arrived (withheld or missed):
     *        its flags and those of the seconds before it wait for the next update.  The carry goes on.
     * @param t_n The network epoch.
     */
    void skipNetworkEpochAt(const GnssTime& t_n);

    /**
     * @brief The wind-up accumulator walks through an epoch the filter does not run (a network epoch the waiting
     *        queue skips; geometry only, no filter change): every satellite of @p obs with a phase is advanced to the
     *        epoch from this engine's orbit products and its last position, so that a skip of any length unwraps
     *        at the network interval, as an unbroken run does.  Under both cadences.  Counted (run-end line of the
     *        restart response).
     * @param obs The skipped epoch's observations (one time).
     * @return The satellites walked; 0 without an accumulated wind-up or before the first processed epoch (the
     *         position is then a seed, not the filter's).
     */
    std::size_t walkWindUpThrough(const std::vector<RinexObservation>& obs);

    /// @return True under the cadence "network_epochs" (network.closed_loop.cadence).
    bool cadenceAtNetworkEpochs() const;

    /**
     * @brief The run-end lines of the cadence, its buffer and the carry; silent under "every_epoch".
     * @param tag Where the lines come from ("end of replay", "end of run").
     */
    void logCarrySummary(const char* tag) const;

    /**
     * @brief Where the SSR orbit overlay reads from when a store is injected via
     *        @ref setSsrStore (RTA-8(a)).
     *
     * @c FollowClock, the default, routes the orbit overlay with the clock (per
     * @c consume_clock), so the closed-loop harness call site keeps its behavior.
     * The standalone network-consumer wiring selects @c External instead (the
     * default of @c processing.network_consumer.orbit_source): the orbit overlay
     * stays on the process-wide singleton, fed by the external RTS corrections
     * stream (ideally ingest-filtered to @c orbit_only, RTA-8(b)), while clocks
     * and biases come from the injected network-product store.  @c Network is
     * for a future product that carries its own orbit corrections.
     */
    enum class SsrOrbitSource {
        FollowClock,  ///< Legacy coupling: orbit overlay routed with the clock (per consume_clock).
        External,     ///< Orbit overlay reads the singleton (external RTS stream); clocks per consume_clock.
        Network       ///< Orbit overlay reads the injected store (orbit-bearing network product).
    };

    /**
     * @brief Inject a non-owning SSR-correction store override (DI seam).
     *
     * Repoints the engine's SSR consumption (satellite clock via the PppModel
     * geometry/corrections, satellite code/phase bias via the MeasurementModel,
     * the phase-bias-discontinuity → ambiguity-reset hook, and the coverage
     * diagnostics) at @p store instead of the process-wide singleton.  The
     * PPP-RTK network closed-loop harness drives a held-out station through this
     * engine reading the producer's owned store (see ClosedLoopConfig), and
     * @c Application::runRealTime injects the store it fills from a tailed
     * network product.  Call after @ref initialize (so the models exist).
     * @c nullptr restores the singleton.  RTCM/SBF pushes are unaffected (they
     * always target the singleton), so the override changes consumption only.
     *
     * @param store Non-owning store pointer (must outlive the engine) or nullptr.
     * @param consume_clock  Route the SSR clock overlay (PppModel geometry +
     *        corrections) at @p store.  Set false to keep precise SP3/CLK for the
     *        clock while still consuming the satellite phase bias: an
     *        integer-recovery test that isolates the phase-bias product from a
     *        marginal network clock product.
     * @param consume_bias   Route the SSR code/phase bias (MeasurementModel) and
     *        the phase-bias-discontinuity reset hook at @p store.
     * @param orbit_source   Orbit-overlay routing (RTA-8(a)).  The default,
     *        @c FollowClock, routes the orbit with the clock (per
     *        @p consume_clock), so a caller that does not pass it (the
     *        closed-loop harness in particular) keeps the coupled routing and
     *        stays byte-identical.  See
     *        @ref SsrOrbitSource.
     */
    void setSsrStore(const SsrCorrectionStore* store,
                     bool consume_clock = true, bool consume_bias = true,
                     SsrOrbitSource orbit_source = SsrOrbitSource::FollowClock);

    /**
     * @brief Result of the ambiguity-resolution attempt at the most recent epoch that
     *        reached the estimation tail (closed-loop harness metric).  @ref lastArRan
     *        reports whether AR ran at that epoch (resolver present and a float update
     *        committed).
     *
     * @return Const reference to the engine-held result; meaningful only when
     *         @ref lastArRan is true, and overwritten by the next epoch that runs AR.
     */
    const AmbiguityResolution& lastArResult() const { return last_ar_result_; }

    /// This epoch's rows of the detached hold's test (@c closed_loop_held_test.csv); empty with the test off.
    const std::vector<HeldTestTraceRow>& heldTestRows() const { return held_test_rows_; }
    /// This epoch's rows of the post-fit screen trace (@c closed_loop_postfit_screen.csv); empty with
    /// filter.trace_postfit_screen off and at an epoch whose update did not run.
    const std::vector<PostFitScreenRow>& postFitScreenRows() const { return postfit_screen_rows_; }
    /// True when the post-fit screen trace is armed (filter.trace_postfit_screen).
    bool postFitScreenTraceActive() const { return config_.tracePostfitScreen(); }
    /// True when the detached hold is in force (estimation.ambiguity_resolution.detached_hold with a resolver).
    bool detachedHoldActive() const { return config_.getArDetachedHold() && ambiguity_resolver_ != nullptr; }

    /**
     * @brief Bar or allow integer fixing for a refused product contract (the live user's running check,
     *        @c network.closed_loop.contract_check_running).  Barred, the next epoch that reaches the integer step
     *        releases every hold once (the held satellites' ambiguities re-floated, their held pairs forgotten, the
     *        detached hold's memory emptied) and no epoch searches until the bar is lifted; the float runs on and
     *        fixing resumes from it.  Never called unless that key is armed.
     * @param barred True to bar, false to lift.
     */
    void setFixingBarred(bool barred);
    /// True while a refused product contract bars fixing (@ref setFixingBarred).
    bool fixingBarred() const { return fixing_barred_; }
    /// Epochs that reached the integer step under the bar, and satellites whose holds the bar released (run totals).
    /// @return The pair (epochs, satellites).
    std::pair<long long, long long> fixingBarCounts() const { return { n_fixing_barred_epochs_, n_fixing_bar_released_ }; }

    /**
     * @brief Whether AR ran at the most recent epoch that reached the estimation tail.
     *
     * @return True when the resolver was present and a float update committed at that
     *         epoch, so @ref lastArResult describes it; false otherwise.
     */
    bool lastArRan() const { return last_ar_ran_; }

    /**
     * @brief Whether the most recent epoch that reached the measurement-set conditioning had no
     *        corrected solution: the rule for satellites without their stream records left fewer
     *        satellites with their records than the solvable floor
     *        (@c estimation.defer_until_corrections_ready.min_satellites), so every satellite was
     *        left out and the filter predicted only.
     *
     * Always false unless @c processing.ssr_drop_unrecorded or
     * @c processing.ssr_drop_unrecorded_phase_bias is armed.  The closed-loop harnesses mark such an
     * epoch in their trace (@c ar_gate = @c no_corrected_solution).
     *
     * @return True when that epoch had no corrected solution.
     */
    bool lastEpochWithoutCorrectedSolution() const { return no_corrected_solution_; }

    /**
     * @brief Suppress the MW wide-lane feed into ambiguity resolution, so AR runs plain
     *        MLAMBDA on the Kalman float.  The network closed-loop validation uses this
     *        with full LAMBDA: the KF float carries the consumed network satellite phase
     *        bias, while the MW detector's WL integers are in the separate .BIA frame,
     *        and feeding them would re-inject a conflicting WL datum.  Default false
     *        (normal AR uses the MW WL to halve the search).  JSON keys (RTA-7):
     *        @c processing.ar_ignore_mw_wl (standalone) and the
     *        @c processing.network_consumer profile (see
     *        @c GnssConfig::networkConsumerArIgnoreMwWl), applied in
     *        @c Application::runRealTime.
     *
     * @param ignore True to ignore the MW wide-lane integers in AR; false for normal AR.
     */
    void setArIgnoreMwWl(bool ignore) { ar_ignore_mw_wl_ = ignore; }

    /// @brief Arm consumption of the network's undifferenced per-satellite slant
    ///        ionosphere as an ionosphere-weighted (BLUP) prior.
    ///
    /// When on, @ref processEpoch (after the measurement update, before AR)
    /// queries the injected SSR store's slant-iono channel
    /// (@c SsrCorrectionStore::getSlantIono) for each tracked satellite and pulls
    /// the matching per-satellite slant-iono state toward the supplied value
    /// through a common-mode-free pseudo-observation.  This replaces the loose
    /// @c ionosphere_q random walk with a strong (ionosphere-corrected) user model.
    /// Reads the store routed by @ref setSsrStore's @c consume_bias (the
    /// closed-loop consumer always routes bias, so this is the owned network
    /// store).  Off by default; while off, no pseudo-observation is built and the
    /// epoch is byte-identical.  Set by the closed-loop harness from
    /// @c closed_loop.consume_network_iono.
    ///
    /// @param on True to arm the slant-ionosphere prior; false (the default) to disarm it.
    void setConsumeNetworkIono(bool on) { consume_network_iono_ = on; }

    /**
     * @brief Product-arrival wake for the obs↔SSR hold buffer (RTA-6).
     *
     * Without this call, a held epoch (processing.enable_obs_ssr_sync) is
     * re-attempted only after an RTCM SSR push in @c feedRtcmFrame.  Network
     * products injected through @ref setSsrStore arrive outside that path (the
     * @c runRealTime driver polls a @c NetworkProductTail and pushes epochs into
     * the injected store directly), so the driver calls this after delivering at
     * least one new product epoch to run the same drain check (@c drainHeldObs).
     * No-op when nothing is held (every non-sync run), like the RTCM trigger
     * site.
     */
    void notifyProductsAdvanced() { drainHeldObs(); }

    // --- Per-satellite consumer readout ----------------------------
    /**
     * @brief Arm the per-satellite readout of this engine's own epoch
     *        (@c network.trace_consumer_sat, set by the closed-loop harness and by
     *        the consumer replay driver).
     *
     * When armed, every @c processEpoch that reaches the estimation tail leaves
     * one @ref ConsumerSatRow per (satellite, raw phase signal) in
     * @ref consumerSatRows, and the SSR datum-break reactions and the ambiguity
     * level check also record what they did per key so the row can report it.
     * The harness reads the buffer right after @c processEpoch returns and
     * writes it through @c NetworkRunTraces, which owns the stream as it does
     * for @c closed_loop_trace.csv.
     *
     * Measure-only: the harvest reads state the epoch has already committed and
     * feeds nothing back into the filter, so the consumer's solve is
     * byte-identical with the readout armed.  Off by default; while off, no
     * buffer is filled, no event is recorded and an epoch costs what it did
     * before.
     *
     * @param on Arm (true) or disarm (false) the readout.
     */
    void setConsumerSatTrace(bool on) { consumer_sat_trace_ = on; }

    /**
     * @brief Hand the consumer the product records (and the producer's heartbeats) its regional pair is read from
     *        under @c network.closed_loop.iono_source "wire" and @c network.closed_loop.zwd_prior_source "wire"
     *        (cards NIW, RGW).
     *
     * Call before @c initialize, which fills the plane's and the seed's tables from them with one filler
     * (@c regionalAddEpoch, realtime/NetworkRegionalWire.hpp) instead of reading the network run's traces.  The
     * records and heartbeats must outlive the engine.  The replay driver passes the records it replays; the live
     * paths pass none (version 1), and an armed wire source without records stops the initialization.
     *
     * @param records  The product records, in file order; null leaves the wire sources without records.
     * @param statuses The producer's H heartbeats (the withheld epochs); null counts no epoch as withheld.
     */
    void setRegionalWireRecords(const std::vector<NetworkProductRecord>* records,
                                const std::vector<NetworkProducerStatus>* statuses) {
        regional_records_ = records;
        regional_statuses_ = statuses;
    }

    /**
     * @brief True when the regional pair's tables grow at each handover (card RGW version 2): a wire source armed
     *        with @c network.closed_loop.epoch_wait_s above 0.  Then the start takes only the product's head (its S
     *        line and first K block) and @ref regionalWireAdd fills the rows.
     */
    bool regionalWireGrowing() const;

    /**
     * @brief Add one handed-over product record to the regional pair's growing tables (card RGW version 2).  No-op
     *        unless @ref regionalWireGrowing.  Called by the handover only (realtime/NetworkEpochHandover.hpp), in
     *        file order, before the filter runs the epoch.
     * @param rec  The record.
     */
    void regionalWireAdd(const NetworkProductRecord& rec);

    /**
     * @brief Add one handed-over producer heartbeat to the regional pair's events (card RGW version 2).  No-op
     *        unless @ref regionalWireGrowing.
     * @param status  The heartbeat.
     */
    void regionalWireAddStatus(const NetworkProducerStatus& status);

    /**
     * @brief The rows harvested by the most recent @c processEpoch call.
     *
     * Cleared at the top of every @c processEpoch, so an epoch that ends before
     * the estimation tail (for example at an admission gate) leaves the buffer
     * empty, since that epoch produced no consumer solution, instead of
     * repeating the previous epoch's rows.  Always empty with
     * @ref setConsumerSatTrace off.
     *
     * @return Const reference to the engine-owned row buffer.
     */
    const std::vector<ConsumerSatRow>& consumerSatRows() const { return consumer_sat_rows_; }

    // --- Observe-mode integer search (network.closed_loop.ar_observe) ----
    /**
     * @brief True iff the observe-mode integer search is armed on this engine's config (the
     *        closed-loop harness derives it from @c network.closed_loop.ar_observe).
     *
     * @return True when the observe-mode integer search is armed; false when it is off.
     */
    bool arObserveArmed() const { return config_.arObserve(); }

    /**
     * @brief Tell the engine what the wire it reads declares about its integer frame.
     *
     * The observe-mode search's chain gate (@c network.require_signal_integer_for_ar)
     * admits an ambiguity only on a wire that declares the chain datum and gives its phase
     * bias a component, and the search pairs satellites within one component.  Set by the
     * replay driver from the product file and by the in-process run from the producer's
     * contract.  A copy: the caller keeps its own and calls again when it changes.  The
     * default context declares nothing (@c amb_datum -1, no components), so an engine that
     * is never told admits nothing under the gate.
     *
     * @param ctx The declarations.
     */
    void setWireChainContext(const WireChainContext& ctx) { wire_chain_ = ctx; }
    /**
     * @brief The declarations last set by @ref setWireChainContext.
     *
     * @return Const reference to the engine-held copy; the declare-nothing default until a
     *         context is set.
     */
    const WireChainContext& wireChainContext() const { return wire_chain_; }

    /**
     * @brief The observe-mode search of the epoch the most recent @c processEpoch call
     *        completed.
     *
     * Rows, summary and the integer search's own result, written by
     * observeIntegerSearch_ (@c GnssProcessor::RealTimeEngine::observeIntegerSearch_) and read by the harness right after @c processEpoch
     * returns (the same hand-off as @ref consumerSatRows).  The buffer is cleared at the
     * top of every epoch, so an epoch that ends before the estimation tail, or whose
     * measurement update was not applied, leaves an empty epoch with @c valid false, never
     * the previous epoch's rows.  An epoch whose position-sigma gate closed is @c valid with
     * @c summary.gated and no rows.  Always empty with the mode off.
     *
     * @return Const reference to the engine-owned buffer.
     */
    const ArObserveEpoch& arObserveEpoch() const { return ar_observe_epoch_; }
    /**
     * @brief Run totals of the observe-mode search; all zero with the mode off.
     *
     * @return Const reference to the live totals, accumulated epoch by epoch.
     */
    const ArObserveCounters& arObserveCounters() const { return ar_observe_counters_; }
    /**
     * @brief Log the observe-mode totals as one line on the @c rt_engine logger.
     *
     * Printed by the harness at the end of a closed-loop run and of a replay.  Silent with
     * the mode off, so a run without it keeps a byte-identical log.
     *
     * @param tag Where the line comes from ("closed loop", "end of replay").
     */
    void logArObserveSummary(const char* tag) const;

    /**
     * @brief Log the user's run-end lines on the @c rt_engine logger: the source of its ocean
     *        tide loading, the lines of the parts that are armed, then the resolver's endings
     *        and its held census (AmbiguityResolver::fixQualityRunEndLine).
     *
     * Printed at the end of a closed-loop run, of a replay and of a live session.  The
     * resolver's lines are silent when the engine has no resolver (ar_mode 0).
     *
     * @param tag Where the line comes from ("closed loop", "end of replay", "end of run").
     */
    void logArFixQualitySummary(const char* tag) const;

    /**
     * @brief Get the current receiver position (ECEF, meters).
     *
     * @return The position of the engine's PPP state: the filter's position after the most
     *         recent processed epoch, or the seed position before the first one.
     */
    Eigen::Vector3d getPosition() const;

    /**
     * @brief Formal covariance of @ref getPosition (ECEF axes, m^2).
     *
     * The filter's own 3x3 position block (StateManager::getPositionCovariance),
     * read at the same moment as the position, so the pair is the estimate and
     * its formal uncertainty.  Measure-only: written to the closed-loop trace
     * beside the actual error so the two can be compared (NEES).
     *
     * @return Position covariance; all zeros before the state is built.
     */
    Eigen::Matrix3d getPositionCovariance() const;

    /**
     * @brief Get the current receiver clock bias (meters).
     *
     * @return The receiver clock of the engine's PPP state, in metres (c times the clock
     *         offset), as of the most recent processed epoch.
     */
    double getClockBias() const;

    /**
     * @brief Get the current ZWD estimate (meters).
     *
     * @return The zenith wet delay of the engine's PPP state, in metres, as of the most
     *         recent processed epoch.
     */
    double getTroposphereZwd() const;

    /**
     * @brief Receiver inter-system bias per non-GPS system.
     *
     * Reads the Kalman state and its variance (the consumer carries the bias as a
     * state with the @c filter.process_noise.system_time_offset_q random walk).
     * Measure-only; nothing here touches the filter.
     *
     * @return System name ("Galileo") -> (value in metres, formal standard
     *         deviation in metres).  Empty when only GPS is active or before the
     *         state manager exists.
     */
    std::map<std::string, std::pair<double, double>> getSystemTimeOffsets() const;

    /**
     * @brief Get the full PPP state.
     *
     * @return Const reference to the engine-held state (position, clock, troposphere and
     *         the other extracted quantities), refreshed from the filter at the end of
     *         each processed epoch.
     */
    const PppState& getState() const { return ppp_state_; }

    /**
     * @brief Number of epochs processed so far.
     *
     * @return The count of epochs that completed the estimation tail; epochs stopped by an
     *         admission gate are not counted.
     */
    uint64_t epochCount() const { return epoch_count_; }

    /**
     * @brief True once the processing.max_duration_s data-time budget has been
     *        reached (latched).  The real-time poll loop checks this to end the
     *        session cleanly, mirroring how post-processing breaks its epoch loop.
     *        Always false when max_duration_s is 0 (the default, unlimited).
     *
     * @return True from the epoch that reaches the budget onward; false before that and
     *         whenever the budget is unlimited.
     */
    bool maxDurationReached() const { return max_duration_reached_; }

    // --- Declared-step ambiguity carry readout ------------------
    /**
     * @brief True iff @c processing.ssr_phase_bias_disc_carry is armed on this engine's
     *        config (the closed-loop harness derives it from
     *        @c network.closed_loop.pb_disc_carry).
     *
     * @return True when the declared-step ambiguity carry is armed; false when it is off.
     */
    bool pbDiscCarryArmed() const { return config_.ssrPhaseBiasDiscCarry(); }
    /**
     * @brief Run-end counters of the carry.  All zero, and never printed, with the
     *        knob off, so the off path stays byte-identical.
     *
     * @return Const reference to the live counters of the declared-step carry ledger.
     */
    const PbDiscCarryLedger::Counters& pbDiscCarryCounters() const {
        return pb_disc_carry_.counters();
    }

    // --- Phase-bias step translation readout -------------------
    /**
     * @brief True iff @c processing.ssr_phase_bias_step_translate is armed on this
     *        engine's config (the closed-loop harness derives it from
     *        @c network.closed_loop.pb_step_translate).
     *
     * @return True when the phase-bias step translation is armed; false when it is off.
     */
    bool pbStepTranslateArmed() const { return config_.ssrPhaseBiasStepTranslate(); }
    /**
     * @brief Run-end counters of the step translation.  All zero, and never printed,
     *        with the knob off, so the off path stays byte-identical.
     *
     * @return Const reference to the live counters of the step-translate ledger.
     */
    const PbStepTranslateLedger::Counters& pbStepTranslateCounters() const {
        return pb_step_translate_.counters();
    }

    // --- Keep-holds reaction to a datum change (card DHH) ----------
    /**
     * @brief True iff the keep-holds reaction to a datum change is armed on this engine's
     *        config (@c network.closed_loop.datum_change_keep_holds, derived).
     * @return True when armed; false when off.
     */
    bool datumHoldArmed() const { return config_.ssrDatumChangeKeepHolds(); }
    /**
     * @brief Run-end counters of the keep-holds reaction.  All zero, and never printed,
     *        with the key off.
     * @return Const reference to the live counters.
     */
    const DatumHoldCounters& datumHoldCounters() const { return dhh_counters_; }

    // --- Keep reaction to a single-satellite mark without a product step (card SMK) ---
    /**
     * @brief True iff the keep reaction to a single-satellite mark is armed on this engine's
     *        config (@c network.closed_loop.mark_keep_unstepped, derived).
     * @return True when armed; false when off.
     */
    bool markKeepArmed() const { return config_.ssrMarkKeepUnstepped(); }
    /**
     * @brief Run-end counters of the keep reaction.  All zero, and never printed, with the
     *        key off.
     * @return Const reference to the live counters.
     */
    const MarkKeepCounters& markKeepCounters() const { return smk_counters_; }
    /// One INFO line with the keep-reaction counters; silent unless armed.
    /// @param tag Label of the line ("end of run", "end of replay", "closed loop").
    void logMarkKeepSummary(const char* tag) const;
    /**
     * @brief Run-end counters of the unsettled float (@c network.closed_loop.unsettled_float).  All
     *        zero, and never printed, with the key off.
     * @return Const reference to the live counters.
     */
    const UnsettledFloatCounters& unsettledFloatCounters() const { return usf_counters_; }
    /// One INFO line with the unsettled-float counters; silent with the key off.
    /// @param tag Label of the line ("end of run", "end of replay", "closed loop").
    void logUnsettledFloatSummary(const char* tag) const;
    /// One INFO line with the keep-holds counters; silent unless armed.
    /// @param tag Label of the line ("end of run", "end of replay", "closed loop").
    void logDatumHoldSummary(const char* tag) const;

    // --- Consumer phase-bias hold reaction readout ----------------
    /**
     * @brief Run-end counters of the reaction to a held phase bias.  All zero on an
     *        unheld product, so a consumer can read back that the producer's hold was
     *        inert (invariant #4): @c cells == 0 on a clean wire means nothing was
     *        held, not that the hold worked.
     *
     * @return Const reference to the live counters of the hold ledger.
     */
    const PbHoldLedger::Counters& pbHoldCounters() const { return pb_hold_.counters(); }

    /**
     * @struct PbHoldPresenceCounters
     * @brief Presence edges of held phase-bias keys, counted whether or
     *        not @c processing.ssr_pb_hold_presence_flip is armed.
     *
     * A key is "held" here once the hold ledger has recorded it, so an edge that
     * happens on the epoch the entry leaves the store is still attributed to the
     * hold.  @c answered counts the edges that took a reaction; with the knob off
     * it stays 0 and @c appear + @c vanish is the number of full-bias steps the
     * consumer absorbed unanswered (invariant #7, both edges).
     */
    struct PbHoldPresenceCounters {
        std::size_t appear{ 0 };     ///< Held key applied now, not applied at the previous epoch.
        std::size_t vanish{ 0 };     ///< Held key applied at the previous epoch, not applied now.
        std::size_t answered{ 0 };   ///< Edges that took the A5 reaction (knob armed).
        std::size_t suppressed{ 0 }; ///< Edges left alone by the declared-roster rule.
    };
    /**
     * @brief Run-end counters of the held-key presence edges.
     *
     * @return Const reference to the live counters; they only increase.
     */
    const PbHoldPresenceCounters& pbHoldPresenceCounters() const { return pb_hold_presence_; }

    /**
     * @brief Log the held-key presence-edge counters on @c rt_engine.
     *
     * Silent when no held entry was ever seen, so a consumer of an unheld product
     * keeps a byte-identical log.  Public so the consumer replay driver, which never
     * calls @ref flush, can print it.
     *
     * @param tag Where the line comes from ("end of run", "closed loop", "end of replay").
     */
    void logPbHoldPresenceSummary(const char* tag) const;

    // --- Declared signal roster at the consumer -----------
    /**
     * @struct RosterConsumerCounters
     * @brief The consumer's half of the declared signal roster, one named counter per class.
     *
     * Every class carries a denominator so that a zero can be interpreted:
     * @c epochs_declared at 0 means no declaration ever reached the store, which
     * reads as an inert knob, not as agreement with anything.
     */
    struct RosterConsumerCounters {
        long long epochs{ 0 };            ///< epochs the refresh ran (denominator).
        long long epochs_declared{ 0 };   ///< of those, with a declaration in the store.
        long long decl_changes{ 0 };      ///< times the declaration in the store changed.

        // --- Freshness flips, with identity (E3) ----------------------------
        long long flips{ 0 };             ///< freshness flips seen (denominator).
        long long flips_phase{ 0 };       ///< of those, on carrier phase biases.
        long long flips_code{ 0 };        ///< of those, on code biases.
        long long flip_to_stale{ 0 };     ///< of those, fresh -> stale.
        long long flip_to_fresh{ 0 };     ///< of those, stale -> fresh.
        /// The three-way attribution of a flip, in the order the split is read:
        long long flip_undeclared{ 0 };   ///< the declaration names no family for this signal (structurally absent).
        long long flip_off_wire{ 0 };     ///< it does, but the store holds no record for this satellite (the family is absent here).
        long long flip_stale{ 0 };        ///< a record exists and the gate refused it on age: a genuine staleness.
        long long flip_no_decl{ 0 };      ///< no declaration was held, so the flip cannot be attributed at all.
        long long flip_events{ 0 };       ///< ARC rows written for the flips (up to a per-run cap; the rest count in flip_events_suppressed).
        long long flip_events_suppressed{ 0 };  ///< flips whose ARC row was not written because the per-run cap was reached.
        // --- Responses the declaration changed (C2) --------------------------
        long long flip_suppressed{ 0 };   ///< flips whose reset / re-inflation was withheld by the declared roster.
    };
    /**
     * @brief The consumer's declaration census.  On a wire that
     *        carries no declaration (every producer before the declared roster), @c epochs_declared
     *        and @c decl_changes stay zero and every flip counts as @c flip_no_decl.
     *
     * @return Const reference to the live counters of the declared-roster consumer.
     */
    const RosterConsumerCounters& rosterConsumerCounters() const {
        return roster_consumer_;
    }
    /**
     * @brief The consumer's latch against the declaration, as the model counted it.
     *        @c compared 0 means no declaration reached the latch.
     *
     * @return Const reference to the counters held by the engine's PPP model.
     */
    const PppModel::DeclaredLatchCounters& declaredLatchCounters() const;
    /**
     * @brief One INFO block with both censuses.  Silent when no
     *        declaration was ever seen and @c network.closed_loop.roster_latch is off,
     *        so a consumer of a wire without a declaration prints nothing.
     *
     * @param tag Where the line comes from (for example "closed loop", "end of replay").
     */
    void logRosterConsumerSummary(const char* tag) const;

    // --- Consumer ambiguity level check readout --------------------
    /**
     * @brief True iff @c processing.amb_level_check is armed on this engine's config
     *        (the closed-loop harness derives it from
     *        @c network.closed_loop.amb_level_check).
     *
     * @return True when the ambiguity level check is armed; false when it is off.
     */
    bool ambLevelCheckArmed() const { return config_.ambLevelCheck(); }
    /**
     * @brief Run-end counters of the level check.  All zero, and never printed, with
     *        the knob off, so the off path stays byte-identical.
     *
     * @return Const reference to the live counters of the level check.
     */
    const AmbLevelCheck::Counters& ambLevelCheckCounters() const {
        return amb_level_check_.counters();
    }
    /**
     * @brief This epoch's AMB_LEVEL events (trips and refloats), for the harness to
     *        drain into @c network_events.csv.  Cleared at the top of every
     *        @c processEpoch; empty on an unarmed engine.
     *
     * @return Const reference to the engine-owned event buffer of the latest epoch.
     */
    const std::vector<AmbLevelEvent>& ambLevelEvents() const { return amb_level_events_; }
    /**
     * @brief This epoch's full-window evaluations (@c n_amb_level_checks), for the same
     *        drain.  0 on an unarmed engine and on any epoch that did not update.
     *
     * @return The number of full-window level checks run at the latest epoch.
     */
    uint64_t ambLevelEpochChecks() const { return amb_level_epoch_checks_; }

    // --- Consumer innovation screen readout ------------------------------
    /**
     * @brief True iff @c processing.innovation_screen is armed on this engine's config
     *        (the closed-loop harness derives it from
     *        @c network.closed_loop.innovation_screen).
     *
     * @return True when the innovation screen is armed; false when it is off.
     */
    bool innovationScreenArmed() const { return config_.innovationScreen(); }
    /**
     * @brief Run-end counters of the screen. All zero, and never printed, with the knob
     *        off, so the off path stays byte-identical.
     *
     * @return Const reference to the live counters of the innovation screen.
     */
    const InnovationScreen::Counters& innovationScreenCounters() const {
        return innovation_screen_.counters();
    }
    /**
     * @brief One INFO block with the screen's counters, the epoch-maximum histogram and the
     *        exclusion-episode closure. Silent unless armed. The closed-loop harness and the
     *        replay driver never call @c flush(), so both call this at their own tails.
     *
     * @param tag Where the line comes from (for example "closed loop", "end of replay").
     */
    void logInnovationScreenSummary(const char* tag) const;

    /**
     * @brief One INFO line with the counters of the rule for satellites without their stream
     *        records. Silent unless armed. Called at the same tails
     *        as @c logInnovationScreenSummary.
     *
     * @param tag Where the line comes from (for example "closed loop", "end of replay").
     */
    void logUnrecordedGateSummary(const char* tag) const;

    /**
     * @brief One INFO line with the stamped-record rule's counters (satellites, spells, epochs, seconds left out, the
     *        satellites still left out).  Silent unless the rule left a satellite out.  The replay driver never calls
     *        @c flush(), so it calls this at its own tail.
     * @param tag Where the line comes from ("end of run", "end of replay").
     */
    void logStampedRecordSummary(const char* tag) const;

    /**
     * @brief One INFO block with the counters of the pre-update gross-error test
     *        (processing.gross_row_test) and its episode closure. Silent unless armed. Called at
     *        the same tails as @c logInnovationScreenSummary.
     *
     * @param tag Where the line comes from (for example "closed loop", "end of replay").
     */
    void logGrossRowTestSummary(const char* tag) const;
    /**
     * @brief Run-end counters of the pre-update gross-error test. All zero with the key off.
     *
     * @return Const reference to the live counters.
     */
    const gross_row::GrossRowCounters& grossRowCounters() const { return gross_row_counters_; }

    /**
     * @brief One INFO line with the counters of the code-bias gap response
     *        (processing.ssr_code_bias_gap_response). Silent unless armed. Called at the same
     *        tails as @c logInnovationScreenSummary.
     *
     * @param tag Where the line comes from (for example "closed loop", "end of replay").
     */
    void logCodeBiasGapSummary(const char* tag) const;

    /**
     * @brief The covariance audit's run-end line (processing.cov_audit): steps checked, the first step with a
     *        non-positive variance and with a negative eigenvalue, the smallest eigenvalue, matrices dumped.
     *        Silent unless armed.  Called at the same tails as @c logCodeBiasGapSummary.
     *
     * @param tag Where the line comes from (for example "closed loop", "end of replay").
     */
    void logCovAuditSummary(const char* tag) const;

    /**
     * @brief The receiver-satellite code-bias family on the built-in user
     *        (network.closed_loop.rx_sat_code_bias; card RSCBU): one INFO line with the family's counters
     *        and its returns to the prior by kind, then one line per state with its final value and sd
     *        ("RSCB final <sat> <signal>: value <m>, sd <m>").  Silent unless armed on the derived consumer.
     *        Called at the same tails as @c logCodeBiasGapSummary.
     *
     * @param tag Where the lines come from (for example "closed loop", "end of replay").
     */
    void logRxSatCodeBiasSummary(const char* tag) const;

    /**
     * @brief Add this epoch's posterior of the phase-colour column to the per-satellite run statistics, in either
     *        form (the user's Gauss-Markov state, estimation.phase_colour_state, or the network key's constant
     *        column).  Read-only on the filter: the state vector is not touched.  Called from @c writeEpochTraces
     *        when a colour column is armed at this user (@c GnssConfig::phaseColourColumnArmed); never otherwise.
     *
     * @param held True when this epoch's solution was held (the epoch's fix flag: the resolver ran and its fix was
     *             accepted, the replay's @c ar_success); such epochs are also counted apart.
     */
    void accumulateUserColourState_(bool held);

    /**
     * @brief The phase-colour column per satellite over the run, in either form: one INFO line per satellite
     *        ("PCOL state <sat>: epochs <n>, mean <mm>, sd <mm>, last <mm>; held epochs <n>, mean <mm>, sd <mm>;
     *        final <mm>, sd <mm>"), the mean and sd taken over the epochs the satellite carried the column and,
     *        apart, over those whose solution was held (before the first hold the column sits at its prior), the
     *        final value and stated sd from the filter when the satellite still carries it at the end.
     *        Called from @c logArFixQualitySummary when a colour
     *        column is armed at this user (@c GnssConfig::phaseColourColumnArmed); silent otherwise.
     *
     * @param tag Where the lines come from (for example "end of replay").
     */
    void logUserColourStateSummary_(const char* tag) const;

    /// @brief The built-in user's returns of receiver-satellite code-bias states to the prior, by kind.
    struct RxSatCodeBiasResets {
        long long wide_lane = 0;   ///< States returned by the wide-lane contradiction (ar_result.bias_reset_satellites).
        long long disc      = 0;   ///< States returned at a stream code-bias discontinuity of their (satellite, signal).
        long long flip      = 0;   ///< States returned at a stream code-bias freshness flip treated as a re-reference.
    };

    /// @brief The returns by kind of this run (tests, reports).
    const RxSatCodeBiasResets& rxSatCodeBiasResets() const { return rx_sat_cb_resets_; }

    /**
     * @brief One INFO line with the counters of the user's three-carrier slip test
     *        (estimation.cycle_slip.three_carrier_m; card L5T2). Silent unless armed. Called at the same tails as
     *        @c logCodeBiasGapSummary.
     *
     * @param tag Where the line comes from (for example "closed loop", "end of replay").
     */
    void logThreeCarrierSummary(const char* tag) const;

    /// @brief The counters of the user's three-carrier slip test (tests, reports).
    /// @return The test's run counters.
    const ThreeCarrierCounters& threeCarrierCounters() const { return tc_counters_; }

    /**
     * @brief One INFO line with the counters of the user's two-carrier geometry-free jump test
     *        (estimation.cycle_slip.gf_jump_m; card GFU). Silent unless armed. Called at the same tails as
     *        @c logThreeCarrierSummary.  With estimation.cycle_slip.gf_jump_witness a second line: what the other
     *        phases said to each flag.
     *
     * @param tag Where the line comes from (for example "closed loop", "end of replay").
     */
    void logGfJumpSummary(const char* tag) const;

    /// @brief The counters of the user's geometry-free jump test (tests, reports).
    /// @return The test's run counters.
    const GfJumpUserCounters& gfJumpCounters() const { return gfu_counters_; }

    /**
     * @brief The run-end line of the user's pair-step test (estimation.cycle_slip.pair_step_cyc).  Silent unless armed;
     *        a warning when armed and never tested.  Called at the same tails as @c logGfJumpSummary.
     *
     * @param tag Where the line comes from (for example "closed loop", "end of replay").
     */
    void logPairStepSummary(const char* tag) const;

    // --- The response to a wind-up accumulator restart (realtime/WindUpRestartResponse.hpp) ----------
    /**
     * @brief Arm the restart response without its key: the waiting queue does (network.closed_loop.epoch_wait_s
     *        above 0), where a skip longer than the accumulator's horizon is a restart.
     */
    void armWindUpRestartResponse() { wu_restart_by_queue_ = true; }
    /**
     * @brief True iff the restart response is armed: by its key (estimation.cycle_slip.windup_restart_refloat) or
     *        by the waiting queue (@ref armWindUpRestartResponse).
     * @return True when armed.
     */
    bool windUpRestartResponseArmed() const {
        return wu_restart_by_queue_ || config_.getCycleSlipConfig().windup_restart_refloat;
    }
    /// @brief The counters of the restart response and of the accumulator's walk (tests, reports).
    /// @return The run counters.
    const WindUpRestartCounters& windUpRestartCounters() const { return wu_restart_counters_; }
    /**
     * @brief The run-end line of the restart response and of the accumulator's walk.  Silent unless armed.  Called
     *        at the same tails as @c logPairStepSummary.
     * @param tag Where the line comes from (for example "closed loop", "end of replay").
     */
    void logWindUpRestartSummary(const char* tag) const;

    /// @brief The counters of the code-bias gap response (tests, reports).
    /// @return The response's run counters.
    const CodeBiasGap::Counters& codeBiasGapCounters() const { return code_bias_gap_.counters(); }

    /// @brief The counters of the rule for satellites without a stream record (tests, reports).
    /// @return The gate's run counters.
    const UnrecordedSatGate::Counters& unrecordedGateCounters() const {
        return unrecorded_gate_.counters();
    }

    // --- Harness-driven snapshot write and restore readout ------
    /**
     * @brief Epoch time of the last epoch that ran the full estimation tail (the
     *        epoch the live filter memory is "as of"); nullopt before the first.
     *
     * @return The epoch time (GPS scale), or @c std::nullopt before any epoch reached the
     *         estimation tail.
     */
    std::optional<GnssTime> lastProcessedEpochTime() const {
        if (!has_processed_epoch_) return std::nullopt;
        return last_processed_epoch_;
    }

    /**
     * @brief Write the live filter-state snapshot to @p path immediately, with no
     *        cadence gate and no @c realtime.state_snapshot_path needed.
     *
     * Reuses @c writeStateSnapshot_'s harvest (dynamic layout verified gapless)
     * and the atomic temp-file + rename write.  The closed-loop harness calls
     * it beside every network history snapshot copy
     * (@c network.closed_loop.state_snapshot) so a resume leg's consumer can
     * warm-start at the seam.
     *
     * @param path           Destination file.
     * @param expected_epoch When non-null, the snapshot is written only if the
     *        engine's last processed epoch is this epoch (same week, |Δtow| ≤
     *        1 ms), so the consumer file carries the network copy's tow;
     *        otherwise nothing is written and @p err says why.
     * @param err            Optional one-line refusal / failure reason.
     * @return true iff a snapshot was written.
     */
    bool writeStateSnapshotTo(const std::filesystem::path& path,
                              const GnssTime* expected_epoch = nullptr,
                              std::string* err = nullptr);

    /**
     * @brief Path of the consumer snapshot that sits beside a network history copy
     *        `<network_snapshot_path>.ep<NNNN>`: `<network_snapshot_path>.consumer.ep<NNNN>`
     *        (the same zero-padded @c n_emitted suffix the network copy uses).
     *
     * @param network_snapshot_path The network snapshot file the history copies derive from.
     * @param n_emitted             Count of emitted network epochs that numbers the copy.
     * @return @p network_snapshot_path with the consumer suffix appended; nothing is
     *         created on disk.
     */
    static std::filesystem::path consumerSnapshotHistoryPath(
        const std::filesystem::path& network_snapshot_path, unsigned long long n_emitted);

    /// Outcome of the one-shot staged warm resume (RealTimeEngineStateSnap.cpp),
    /// so a harness or test can tell a restore from a cold start without parsing
    /// the log.
    struct RtSnapshotRestoreStatus {
        /// What the one-shot staged restore did.
        enum class Outcome {
            NotStaged,   ///< No snapshot was staged (path empty, file absent or unparsable); the engine starts cold.
            Restored,    ///< The staged snapshot was applied at the top of the first processEpoch call.
            Discarded    ///< The staged snapshot was refused (age, fingerprint or layout gate); the engine starts cold.
        };
        Outcome     outcome{ Outcome::NotStaged };  ///< The result of the staged restore; NotStaged until one is attempted.
        int         week{ 0 };            ///< Snapshot epoch (valid when Restored).
        double      tow{ 0.0 };           ///< GPS time of week of the snapshot epoch (s; valid when Restored).
        std::size_t n_states{ 0 };        ///< Snapshot state size (Restored).
        std::size_t n_dynamic{ 0 };       ///< Snapshot dynamic-state count (Restored).
        std::string scope;                ///< "core" | "full" (Restored).
        std::size_t n_latches{ 0 };       ///< Initializer seed latches set by the restore (Restored; card CRS2).
        std::string reason;               ///< The refusal reason (Discarded).
    };
    /**
     * @brief The outcome of the one-shot staged warm resume.
     *
     * @return Const reference to the engine-held status: @c NotStaged until a restore is
     *         attempted, then @c Restored or @c Discarded (with the refusal reason).
     */
    const RtSnapshotRestoreStatus& stateSnapshotRestoreStatus() const { return rt_snap_restore_; }

private:
    friend struct AmbLevelArcTestAccess;  ///< Exercises the ALC seam after real reseed/update recovery.
    friend struct PbHoldPresenceTestAccess;  ///< Drives the phase-bias reactions across a held key's presence edges.
    friend struct RealtimeDefectTestAccess;  ///< Drives the gap detection and the staged snapshot restore.
    friend struct InnovationScreenTestAccess;  ///< Drives the innovation screen on a hand-built measurement.
    friend struct EphemerisJumpTestAccess;  ///< Drives the broadcast-baseline jump response over a real StateManager.
    friend struct ArObserveTestAccess;  ///< Drives the observe-mode integer search over a hand-built StateManager and store.
    friend struct AmbiguityResolverSetupTestAccess;  ///< Reads the resolver configuration that initAmbiguityResolver built.
    friend struct ClockDiscReactionTestAccess;  ///< Drives the clock-discontinuity reaction and reads its trace events.
    friend struct RxSatCodeBiasUserTestAccess;  ///< Drives the code-bias discontinuity reaction over the built-in user's receiver-satellite code-bias states.
    friend struct ThreeCarrierUserTestAccess;  ///< Drives the user's three-carrier test and response on hand-built observations.
    friend struct GfJumpUserTestAccess;  ///< Drives the user's geometry-free jump test and response on hand-built observations.
    friend struct GfJumpWitnessTestAccess;  ///< Drives the slip seam with the geometry-free test asking the other phases.
    friend struct PairStepTestAccess;  ///< Drives the slip seam with the pair-step test on hand-built observations.
    friend struct StepTestsTestAccess;  ///< Drives the step tests of a datum change, a mark and an unsettled satellite.
    friend struct WindUpRestartTestAccess;  ///< Drives the wind-up restart response on a hand-filled ledger.
    friend struct RecordSwitchTestAccess;  ///< Drives the same step tests across a change of the stamped broadcast record.
    friend struct CodeBiasGapAntennaTestAccess;  ///< Drives the code-bias gap's two seams on hand-built observations and holds.
    /// Convert GPS-scale time to UTC-scale time.
    static GnssTime gpsToUtcTime(const GnssTime& gps_time);

    /// Resolve the active SSR store: the injected override when set, else the
    /// process-wide singleton.  Defined in the .cpp (full type visible there).
    const SsrCorrectionStore& ssrStore() const;

    /// @brief Re-attempt the held obs↔SSR-sync epoch after the SSR stream advances.
    ///
    /// Called after an SSR push in @c feedRtcmFrame and from
    /// @c notifyProductsAdvanced.  Moves @c held_obs_ back through
    /// @c processEpoch with the sync gate re-evaluated: if the freshest SSR now
    /// covers the held epoch it is processed, otherwise it is re-held.  No-op
    /// when nothing is held (the common case and all non-sync runs).
    void drainHeldObs();

    /// @brief Log the one-line SSR bias attribute-mismatch summary (RTA-13).
    ///
    /// Reads @c ssrStore().biasAttributeMismatchCounts() and logs one INFO line
    /// with per-domain totals + the top offending (sat|signal|domain) keys.
    /// Silent when no mismatch was ever counted (every clean run).  Called
    /// periodically from @c processEpoch (every 300 processed epochs) and once
    /// from @c flush() (end-of-run).
    void logBiasAttrMismatchSummary(const char* tag);

    /// @brief Log the one-line orbit/clock coherence-echo mismatch summary.
    ///
    /// Reads @c orbitEchoMismatchCounts() from the clock-routed store
    /// (@c clock_store_override_, else the singleton), where GnssCorrections
    /// tallies them, and logs one INFO line with the total + the top offending
    /// (sat|reason) keys (reason ∈ noorbit / iod / skew) and whether the
    /// withhold budget is armed.  Silent when no mismatch was ever counted
    /// (every clean run).  Called from the same two hooks as the RTA-13 summary:
    /// periodically from @c processEpoch and once from @c flush() (end-of-run).
    void logOrbitEchoMismatchSummary(const char* tag);

    // =====================================================================
    // processEpoch seams
    // =====================================================================
    //
    // @c processEpoch is a thin ordered driver over the single-concern seams
    // below (SSR sync, ephemeris reaction, measurement build, filter update, AR
    // and emit), the same decomposition @c Application::runNetwork received in
    // INC-0..12.  Work from the RT service queue (RTF-4..9, 305-station scale)
    // goes into these seams, not into the driver.
    //
    // Seam contract (adapted from the network one; see the network-producer
    // "where new code goes" section of CLAUDE.md):
    //
    //  1. Seams are private member functions, not free functions over a context
    //     struct.  The network needed @c NetworkRunContext because @c runNetwork
    //     kept its state in function locals; every persistent value here is
    //     already a @c RealTimeEngine member, so a member function reaches
    //     @c state_manager_ / @c config_ / @c ssrStore() with no plumbing.
    //  2. Each relocated seam opens with an alias preamble reconstructing the
    //     driver's local names (@c log, @c epoch_prefix, @c modeled_obs, …) so
    //     the body reads as it did in the driver.  This makes the relocation
    //     mechanically verifiable: @c scripts/rt_seam_verify.py reconstitutes
    //     each body and asserts a character-exact match against the frozen
    //     pre-cut source.
    //  3. A seam owns no state.  Cross-seam values travel in @ref RtEpochContext,
    //     which lives on the stack for one @c processEpoch call.
    //  4. @c void seams cannot end the epoch.  @c bool seams return
    //     false == "epoch is done, return false to the caller"; the driver reads
    //     @c if (!seam(ctx)) return false.  Only the four admission gates are
    //     @c bool: every seam from the SSR coverage census onward is
    //     unconditional straight-line code, so it can be @c void.
    //
    // Where new code goes: a new per-epoch QC/estimation step goes in the seam
    // matching its concern or in a new seam, not inline in the driver.
    // Admission/deferral → @c RealTimeEngineAdmit.cpp; observability →
    // @c RealTimeEngineSsrDiag.cpp; measurement-set conditioning →
    // @c RealTimeEnginePrepare.cpp; slip/repair → @c RealTimeEngineSlipQc.cpp;
    // SSR datum-break reactions → @c RealTimeEngineSsrBreaks.cpp; update /
    // constraint / AR / trace → @c RealTimeEngineEstimate.cpp.  A test or a rule
    // with counters and a run-end line of its own gets a file of its own
    // (@c RealTimeEngine<Concern>.cpp), called from the seam that owns its order.
    // New @c .cpp seams need a manual @c CMakeLists.txt entry (no globbing).

    /**
     * @brief Per-epoch working set threaded through the @c processEpoch seams.
     *
     * Transport only: it owns nothing that outlives the epoch.  Every value
     * that must survive to the next epoch is a @c RealTimeEngine member
     * (@c prev_tow_, @c first_epoch_, @c ssr_phase_bias_applied_, …); putting
     * one of those here instead would silently cold-start it every epoch.
     *
     * The fields are the values that cross a seam boundary within one epoch:
     * the eleven locals that crossed a block boundary in the pre-cut driver,
     * plus @c pb_hold_handled.  A value that a single seam computes
     * and consumes itself stays local to that seam and does not belong here.
     */
    struct RtEpochContext {
        /// Raw epoch input, as handed to @c processEpoch.  Held by reference;
        /// the caller's vector outlives the context.  Read by the satellite-status
        /// trace, which surfaces BelowMask rows for sats @c ModelGeometry dropped
        /// and therefore needs the pre-filter set.
        const std::vector<RinexObservation>& epoch_obs;

        GnssTime    current_time{ 0, 0.0 };  ///< Epoch time (from @c epoch_obs.front()).
        std::string epoch_prefix;            ///< "[RT] " console tag.

        double dt{ 1.0 };                    ///< Time step to this epoch (s); 1.0 on the first.
        bool   gap_detected{ false };        ///< dt exceeded the data-gap tolerance (drives WLS re-seed).

        /// Pre-update epoch boundary + first-epoch flag captured for the aiding
        /// predict: @c prev_epoch_time_ and @c first_epoch_ are both clobbered
        /// before the predict site, but @c predictAided needs the (prev, current]
        /// integration interval and the first-epoch skip.
        GnssTime aiding_t_prev{ 0, 0.0 };
        bool     aiding_first{ false };

        /// The epoch's modeled observations, the input of every later seam.
        /// Mutated in place by the broadcast-grade drop and the BSSD re-gauge,
        /// so seams take it by reference and their order matters.
        std::vector<PppObservation> modeled_obs;

        /// Per-satellite drop attribution from @c computeModels, carried the full
        /// length of the epoch only so the satellite-status trace can report it.
        std::map<std::string, DropReason> drop_reasons;

        EpochMeasurement meas_update{};      ///< Committed measurement update (residual/DOP traces read it).
        bool update_applied{ false };        ///< A float update committed; gates AR and the trace "have_applied" flag.

        /// The "sat|code" keys RealTimeEngine::reactToPbHold_ (@c GnssProcessor::RealTimeEngine::reactToPbHold_) already handled
        /// this epoch.  A held key is judged afresh every epoch, so the
        /// set is per-epoch and belongs here, not in a member.  The three
        /// phase-bias reactions skip these keys, so exactly one seam reacts per
        /// (key, epoch).  Empty unless the producer armed @c network.emit_pb_hold,
        /// so every unheld run is unchanged.
        std::set<std::string> pb_hold_handled;

        /// The three-carrier test's held phase rows this epoch ("<sat>_<signal>"; card L5T2): written by the slip
        /// seam, added to the update's exclusions.  Per-epoch by design (a hold lasts one epoch; the decision the
        /// next epoch reads is in the arc state, a member).  Empty unless estimation.cycle_slip.three_carrier_m.
        std::set<std::string> tc_hold_rows;
    };

    // --- Admission gates (RealTimeEngineAdmit.cpp) ------------------------
    // The only seams that can end the epoch.  Each returns false to mean
    // "processEpoch returns false".  Every early exit in them is a
    // `return false` carried over from the pre-cut driver, so the bodies are
    // verbatim and the only added code is the final `return true`.

    /// Real-time obs/wall-clock lag: backlog warn, obs↔SSR hold, skip-to-latest.
    /// Returns false when the epoch is deferred (held for SSR) or dropped (stale).
    bool admitBacklogAndSync(RtEpochContext& ctx);

    /// processing.max_duration_s data-time cutoff; latches @c max_duration_reached_.
    bool gateMaxDuration(RtEpochContext& ctx);

    /// Time step / gap detection; fills @c ctx.dt, @c ctx.gap_detected and the
    /// aiding capture, and advances @c prev_tow_ / @c prev_epoch_time_.
    /// Returns false on a non-advancing TOW (duplicate epoch).  The gap threshold is
    /// @c processing.data_gap_tolerance_s when positive, else 1.5 times the median
    /// spacing of the accepted epochs (@ref EpochCadence), but at least 1 s (also
    /// the value until a spacing has been measured).
    bool stepTimeAndDetectGap(RtEpochContext& ctx);

    /// Corrections-ready startup gate: defers all estimation until the modeled
    /// above-mask satellites with broadcast+SSR corrections meet the gate's
    /// global and per-constellation floors (all of them with
    /// require_all_above_mask), or until the optional timeout.  Returns false
    /// while deferring.
    bool gateCorrectionsReady(RtEpochContext& ctx);

    // --- Observability (RealTimeEngineSsrDiag.cpp) ------------------------
    void logSsrCoverage(RtEpochContext& ctx);    ///< Per-epoch SSR coverage summary line.
    void traceSsrConsumer(RtEpochContext& ctx);  ///< Consumer-side SSR-application CSV (L10).
    /// Harvest this epoch's per-(sat, raw phase signal) rows into
    /// consumer_sat_rows_ (@c GnssProcessor::RealTimeEngine::consumer_sat_rows_).  Runs at the processEpoch tail
    /// (post-update, post-AR) so the states and residuals it reads are the
    /// committed ones; no-op unless consumer_sat_trace_ (@c GnssProcessor::RealTimeEngine::consumer_sat_trace_).
    void traceConsumerSat_(RtEpochContext& ctx);
    /// Record what a reaction (an SSR datum-break reaction or the level check)
    /// did to one key, for this epoch's rows.  @p key is
    /// "<sat>|<signal>" for the phase/code-bias reactions and "<sat>|CLK" for the
    /// clock one; repeated actions on one key in one epoch are joined with ';'.
    /// No-op unless armed.
    void noteConsumerSatEvent_(const std::string& key, const char* action);

    // --- Ambiguity level re-validation (RealTimeEngineAmbLevel.cpp) --
    /// Re-validate every dual-frequency satellite's float ambiguities against
    /// their own windowed code level and, in act mode
    /// (@c processing.amb_level_check_mode), refloat the ones the code refuses.
    /// Runs at the estimation tail, after the update / constraints / AR and
    /// before the CST harvest, so the trip reads this epoch's committed
    /// innovations and the refloat's variance re-inflation shows on the CST row.
    /// No-op unless @c processing.amb_level_check.
    void checkAmbiguityLevel_(RtEpochContext& ctx);

    /**
     * @brief The covariance audit's checkpoint (processing.cov_audit): records the covariance after the epoch step
     *        named @p step.  Measure-only; a no-op when the key is off.
     * @param step Name of the step that ran just before.
     */
    void auditCovariance_(const char* step);
    /// Restart @p sat's level window because a reaction wrote its ambiguity this
    /// epoch.  No-op unless the check is armed.
    void noteAmbLevelDisturbed_(const std::string& sat);
    /// One INFO line with the level-check counters; silent unless armed.
    void logAmbLevelCheckSummary_(const char* tag);

    // --- Pre-update innovation screen (RealTimeEngineScreen.cpp) ------------
    /**
     * @brief Build the epoch's first measurement pass with the innovation screen applied.
     *
     * Builds the pass-0 measurement into @c ctx.meas_update, tests every eligible row's
     * innovation against the predicted state, and in act mode holds the flagged rows out
     * (adding their keys to @p excluded) and re-floats the ambiguities of persistent
     * phase rows before building the measurement again. The caller's update loop then
     * starts from the measurement this left in @c ctx.meas_update.
     *
     * @param ctx       Epoch context; @c modeled_obs is read, @c meas_update is written.
     * @param excluded  Row keys ("<sat>_<signal>") already held out of the update; the
     *                  screen's exclusions are added so they persist across rebuild passes.
     * @return false when the screen is off (nothing was built); true when
     *         @c ctx.meas_update holds the first pass.
     */
    bool screenInnovations_(RtEpochContext& ctx, std::set<std::string>& excluded);
    /// Resolve the screen's knobs from the config onto innovation_screen_ (@c GnssProcessor::RealTimeEngine::innovation_screen_) once.
    void configureInnovationScreen_();
    /// Test @p mu against the predicted covariance and return the epoch's decisions.
    /// Reads the state covariance and the screen's episode ledger; writes only the ledger.
    InnovationScreen::Outcome evaluateInnovationScreen_(const EpochMeasurement& mu);
    /// Apply @p out: log every event with its identity, record it on the consumer
    /// satellite trace, add the exclusions to @p excluded and re-float the ambiguities.
    /// In observe mode only the logging and the trace run.
    void applyInnovationScreen_(const InnovationScreen::Outcome& out,
                                std::set<std::string>& excluded);

    // --- Code-bias gap response (RealTimeEngineCodeBiasGap.cpp) ------------
    /**
     * @brief Hand the latch the (satellite, code) pairs whose code bias is on the stream
     *        at this epoch (network.closed_loop.code_latch_bias_coverage), before
     *        @c computeModels decides a constellation's canonical signals.  Runs while a
     *        constellation of the epoch is undecided; the freshness test is the apply
     *        site's, as in @c observeCodeBiasGaps_.  No-op unarmed.
     * @param obs The epoch's observations of the active systems.
     */
    void refreshLatchBiasCoverage_(const std::vector<RinexObservation>& obs);
    /**
     * @brief The gap edges of this epoch: for every code signal of a modelled satellite the
     *        stream corrects, whether its code bias is present; logs and traces each edge.
     *        Runs with the datum-break reactions, before the update. No-op unarmed.
     * @param ctx Epoch context; @c modeled_obs and @c current_time are read.
     */
    void observeCodeBiasGaps_(RtEpochContext& ctx);
    /**
     * @brief Add the code rows without their bias to the update's exclusions (mode full).
     *        The BSSD pivot's rows are kept in and counted. No-op unless armed in full.
     * @param excluded Row keys ("<sat>_<signal>") held out of the update (written).
     */
    void addCodeBiasGapExclusions_(std::set<std::string>& excluded);

    // --- Three-carrier slip test at the user (RealTimeEngineThreeCarrier.cpp; card L5T2) ---
    /**
     * @brief The test stage: every GPS satellite with phase on bands 1, 2 and 5: D, its step, its test against the
     *        receiver's other three-band satellites, the resolution of the previous epoch's holds.
     * @param ctx The epoch context (modeled observations, the gap flag).
     * @param[out] out Per satellite, what the test found this epoch.
     */
    void threeCarrierTest_(RtEpochContext& ctx, std::map<std::string, ThreeCarrierLinkEpoch>& out);
    /**
     * @brief The response stage (the user's rule; RealTimeEngineThreeCarrier.cpp): resets, holds and events.
     * @param ctx       The epoch context (its held rows are written).
     * @param tc        The test stage's results.
     * @param mw_sats   Satellites with an MW mandate this epoch that was not a code outlier.
     */
    void threeCarrierRespond_(RtEpochContext& ctx, const std::map<std::string, ThreeCarrierLinkEpoch>& tc,
                              const std::set<std::string>& mw_sats);
    /**
     * @brief Add the held phase rows to the update's exclusions (a BSSD pivot's rows stand in every single
     *        difference and are kept).
     * @param ctx      The epoch context (its held rows).
     * @param excluded Row keys held out of the update (written).
     */
    void addThreeCarrierHoldExclusions_(const RtEpochContext& ctx, std::set<std::string>& excluded);
    /**
     * @brief The geometry-free jump test's test stage (card GFU; RealTimeEngineGfJump.cpp): every GPS satellite
     *        with phase on L1 and L2: its geometry-free step against the arc's last clean step and its
     *        Melbourne-Wubbena step, each in its own variance or the receiver's small cross-section, and the joint
     *        decision.  Writes only the test's own arc state, pools and counters.
     * @param ctx The epoch context (modeled observations, the epoch time, the gap flag).
     * @param[out] out Per satellite, what the test found this epoch.
     */
    void gfJumpTest_(RtEpochContext& ctx, std::map<std::string, GfJumpUserLinkEpoch>& out);
    /**
     * @brief The geometry-free jump test's response stage: a flag resets the satellite's L1 and L2 ambiguities
     *        (reset, not repair); the held set's edges around each flag are counted with identity.  With
     *        estimation.cycle_slip.gf_jump_witness the satellite's other phases are asked first (slip/GfJumpWitness.hpp).
     * @param ctx       The epoch context (epoch prefix).
     * @param gf        The test stage's results.
     * @param mw_sats   Satellites with an MW or LLI mandate this epoch (a coincident flag is counted).
     * @return The satellites reset.
     */
    std::set<std::string> gfJumpRespond_(RtEpochContext& ctx, const std::map<std::string, GfJumpUserLinkEpoch>& gf,
                                         const std::set<std::string>& mw_sats);
    /**
     * @brief One epoch after a reset was withheld: reset the satellites of which a phase broke after all.
     * @param ctx        The epoch context (epoch prefix, the epoch time).
     * @param gf         The test stage's results.
     * @param mw_sats    Satellites with an MW or LLI mandate this epoch (a coincident reset is counted).
     * @param reset_sats The satellites the test resets this epoch (added to; one in it is not reset twice).
     */
    void gfJumpLateResets_(const RtEpochContext& ctx, const std::map<std::string, GfJumpUserLinkEpoch>& gf,
                           const std::set<std::string>& mw_sats, std::set<std::string>& reset_sats);
    /**
     * @brief The pair-step test and its response (RealTimeEngineGfJump.cpp): where the difference of two phases of one
     *        frequency steps, the satellite's taken phases are reset, as the geometry-free jump test resets them.
     *        Every satellite is tested before the first reset.
     * @param ctx        The epoch context (modeled observations, the epoch time, the gap flag).
     * @param reset_sats Satellites another test resets this epoch (a coincident reset is counted).
     */
    void testPairSteps_(const RtEpochContext& ctx, const std::set<std::string>& reset_sats);
    /**
     * @brief The response to a restart of the wind-up accumulator (RealTimeEngineWindUpRestart.cpp): every ambiguity of a
     *        restarted satellite is reset, every ambiguity of a restarted reference satellite's system
     *        (@ref windUpRestartTargets); one line per restart with the satellite named, one consumer-trace event per
     *        ambiguity, and the ledger cleared.  Runs after the slip tests and before the network's step reactions.
     *        Its arming gate is its first statement: off, the ledger is left as before.
     * @param ctx The epoch context (the epoch prefix).
     */
    void respondToWindUpRestarts_(RtEpochContext& ctx);
    /// @brief The satellites held at the last census. @return The set, empty without integer resolution.
    const std::set<std::string>& heldSatellites_() const;
    /**
     * @brief What a slip test's reset of a satellite meets.  Resets nothing.
     * @param sat        The satellite.
     * @param reset_sats Satellites another test resets this epoch.
     * @return What it meets, with no ambiguity reset.
     */
    SlipReset slipResetMeets_(const std::string& sat, const std::set<std::string>& reset_sats) const;
    /**
     * @brief Reset a satellite's phases for a slip test (reset, not repair).
     * @param sat        The satellite.
     * @param signals    The phases.
     * @param reset_sats Satellites another test resets this epoch.
     * @return What the reset met.
     */
    SlipReset resetSlippedPhases_(const std::string& sat, const std::array<std::string, 2>& signals,
                                  const std::set<std::string>& reset_sats);
    /**
     * @brief After the update and before the integer search: test the holds of every
     *        satellite in its re-validation window against the returned code, re-float a
     *        satellite whose hold is more than half a wide-lane cycle off, then bar the
     *        unheld ambiguities of the barred satellites from the search (mode full).
     *        No-op unarmed.
     * @param ctx Epoch context; @c modeled_obs and @c current_time are read.
     */
    void revalidateCodeBiasGaps_(RtEpochContext& ctx);
    /// Write this epoch's gap events to the log and the consumer satellite trace, then clear them.
    void flushCodeBiasGapEvents_();

    // --- Measurement-set conditioning (RealTimeEnginePrepare.cpp; the unrecorded
    // satellites RealTimeEngineUnrecorded.cpp, the gross rows RealTimeEngineGrossRows.cpp) ---
    void dropBroadcastGrade(RtEpochContext& ctx); ///< Drop broadcast-grade sats from the precise solution.
    void dropUnrecorded(RtEpochContext& ctx);     ///< Leave out sats without their stream records (processing.ssr_drop_unrecorded, ssr_drop_unrecorded_phase_bias).
    /// Called by dropUnrecorded: the third carriers without a phase-bias record leave their satellite on the primary
    /// two bands (processing.ssr_drop_unrecorded_third_signal).
    void dropThirdSignalsWithoutBias_(RtEpochContext& ctx);
    /// Called by dropUnrecorded: a third-signal phase whose bias is unsettled leaves the update, its code stays
    /// (estimation.ambiguity_resolution.band5_unsettled_response); an event at both edges.
    void dropUnsettledThirdSignals_(RtEpochContext& ctx);
    /// Called by dropUnrecorded: a phase on any band whose bias is unsettled leaves the update, its code stays
    /// (processing.ssr_unsettled_phase_out); an event at both edges.
    void dropUnsettledPhases_(RtEpochContext& ctx);
    /// Each satellite of the epoch's set with the stream record it lacks, if any, under the armed rules of
    /// dropUnrecorded.
    std::vector<UnrecordedSatGate::SatState> unrecordedSatStates_(const RtEpochContext& ctx) const;
    /// Set the flip and discontinuity memories of each satellite that dropUnrecorded readmits to its returned records.
    void noteReadmittedSatellites_(const RtEpochContext& ctx, const std::vector<UnrecordedSatGate::Event>& events);
    /**
     * @brief Leave out every satellite whose stamped broadcast record the ephemeris store does not hold, on a
     *        network wire whose clock refers to it (@c SsrCorrectionStore::stampedClockWire, S line "brdc:<nav>" or
     *        "sp3+brdc:<SP3>|<nav>|ttom").
     *
     * Inert unless the clock store declares the wire.  The decisions, edges and counters are
     * @c StampedRecordGate's (realtime/StampedRecordGate.hpp); this seam asks the stores, erases the satellites left
     * out (an absence like any other: their states are pruned by the update, they return new) and logs each edge.
     */
    void dropUnheldStamped(RtEpochContext& ctx);
    /**
     * @brief The pre-update gross-error test of each satellite's code (processing.gross_row_test;
     *        realtime/GrossRowTest.hpp), right after dropUnrecorded and before the seed, the slip
     *        detectors and the update.
     *
     * Builds each satellite's code prefits (observed minus modelled minus the stream code bias, as
     * the apply site gates it), the predicted position's variance along its line of sight and, for
     * the phase half, its L1 phase prefit with the carried ambiguity, ionosphere and phase colour
     * removed; evaluates the epoch; writes one trace row per satellite
     * (@c logs/gross_row_test.csv) and the counters; logs each episode edge.  In act mode a declared
     * satellite without an ambiguity state is erased from the epoch (seeded at its first clean
     * epoch), and one with carried ambiguities loses its code observables (also from
     * @c raw_observed, which the slip detectors read).  The phase half never acts.  A no-op with the
     * key off.
     *
     * @param ctx Epoch context; @c modeled_obs is read and, in act mode, written; @c dt and
     *            @c current_time are read.
     */
    void testGrossRows_(RtEpochContext& ctx);
    /// What the gross-row test's response and trace need of a satellite besides its inputs.
    struct GrossRowSatFacts {
        std::size_t obs_index{ 0 };   ///< Index into the epoch's modelled set.
        std::string bands;            ///< "1:+12.345;2:+10.111" (code prefits by band, m).
        bool        was_reference{ false };
    };
    /// The position covariance after a prediction of @p dt seconds, as the update of this epoch will form it.
    Eigen::Matrix3d predictedPositionCovariance_(double dt) const;
    /// The gross-row test's inputs, one entry per satellite of a CDMA constellation, with @p facts parallel to them.
    std::vector<gross_row::SatInput> grossRowInputs_(const RtEpochContext& ctx,
                                                     std::vector<GrossRowSatFacts>& facts) const;
    /// The gross-row test's response in act mode; returns the action taken on each entry of @p in.
    std::vector<std::string> respondToGrossRows_(const std::vector<gross_row::SatInput>& in,
                                                 const std::vector<GrossRowSatFacts>& facts,
                                                 const gross_row::EpochVerdict& verdict,
                                                 std::vector<PppObservation>& modeled_obs,
                                                 std::set<std::size_t>& erase_whole);
    /// The gross-row test's rows of @c logs/gross_row_test.csv; opens the file at the first call.
    void writeGrossRowTrace_(const GnssTime& current_time, const std::vector<gross_row::SatInput>& in,
                             const std::vector<GrossRowSatFacts>& facts, const gross_row::EpochVerdict& verdict,
                             const std::set<std::string>& abstaining, const std::vector<std::string>& action);
    /**
     * @brief The solvable floor's teardown: every ambiguity and ionosphere state is pruned, as the
     *        model prunes a satellite out of view, with the bookkeeping that names them (the
     *        reference satellites, the resolver's held pairs, the soft-LLI protections).
     *
     * Called by dropUnrecorded at each epoch without a corrected solution.  With every satellite
     * erased the measurement update returns before the model's state pre-pass, so nothing else
     * prunes; the readmits at the stream's return then seed the states afresh, which is what lets
     * them set the discontinuity memories to the returned records.  A no-op once the states are
     * gone (the later epochs of the same spell).
     * @param epoch_prefix Log prefix of the epoch.
     * @param in_view      The satellites of the epoch's modelled set (their held pairs are forgotten
     *                     with those of the resolver's held satellites).
     */
    void pruneSatelliteStatesForNoSolution_(const std::string& epoch_prefix,
                                            const std::set<std::string>& in_view);
    void seedClockFromWls(RtEpochContext& ctx);   ///< WLS clock seed; runs only with a receiver clock state (not BSSD; see regaugeBssd).
    void regaugeBssd(RtEpochContext& ctx);        ///< BSSD code/phase re-gauge; BSSD only, so mutually exclusive with the above.

    // --- Slip detection / repair (RealTimeEngineSlipQc.cpp) ---------------
    /// MW / TurboEdit / soft-LLI-bridge cycle-slip detection and repair, run
    /// after the KF predict and before the measurement update.
    void detectAndRepairSlips(RtEpochContext& ctx);
    /// What the TurboEdit step decided at one epoch, read by the default resets.  Empty with the step off.
    struct TurboEditEpoch {
        /// Satellites whose soft-LLI-held ambiguities the bridge integer-repaired this epoch
        /// (snapshot + dN·λ).  Both the repairs and the default resets skip them.
        std::set<std::string> soft_lli_repaired;
        /// Satellites the step handled; the default resets skip their pair slips.
        std::set<std::string> handled_sats;
        /// MW-only code-domain events (GF positively stable): per-satellite phase
        /// signals the resolver adjudicated clean.  The default resets
        /// skip a non-LLI MW mandate when the mandate's own signal (the amb_key
        /// suffix) is adjudicated clean.  The test is per mandate signal, the same
        /// rule as the post-processing CycleSlipManager, so a mandate on a pair
        /// outside the GF solve (arc in warm-up, per-signal dropout) still resets
        /// its unadjudicated signal.
        std::map<std::string, std::set<std::string>> code_clean_signals;
        /// Satellites with a WL-settle deferral pending (bridged adjudication
        /// waiting on the post-restart MW mean): mandates suppressed, holds
        /// kept alive.
        std::set<std::string> pending_sats;
    };
    /// Whether @p sat is the between-satellite reference of its constellation; false when undifferenced.
    bool isBssdPivot_(const std::string& sat) const;
    /**
     * @brief The TurboEdit joint MW+GF repair and the soft-LLI bridge's resolution, called by detectAndRepairSlips
     *        (RealTimeEngineTurboEdit.cpp).
     *
     * Returns at once without the resolver (@c estimation.cycle_slip.turbo_edit off).
     *
     * @param ctx          Epoch context (read).
     * @param slip_results The MW detector's mandates of the epoch.
     * @param epoch_now_s  The epoch's continuous GPS time (s).
     * @param out          What the step decided.
     */
    void turboEditStep_(const RtEpochContext& ctx, const std::vector<MwSlipResult>& slip_results,
                        double epoch_now_s, TurboEditEpoch& out);
    /**
     * @brief The default ambiguity reset of every mandate that the TurboEdit step did not handle.
     *
     * @param ctx          Epoch context (read).
     * @param slip_results The MW detector's mandates of the epoch.
     * @param epoch_now_s  The epoch's continuous GPS time (s).
     * @param te           What the TurboEdit step decided.
     * @param tc_link      The three-carrier test's results, by satellite (empty with that test off).
     * @param tc_mw_sats   Out: the satellites of that test which an MW mandate resets.
     */
    void resetMandatedSlips_(const RtEpochContext& ctx, const std::vector<MwSlipResult>& slip_results,
                             double epoch_now_s, const TurboEditEpoch& te,
                             const std::map<std::string, ThreeCarrierLinkEpoch>& tc_link,
                             std::set<std::string>& tc_mw_sats);

    // --- SSR datum-break reactions (RealTimeEngineSsrBreaks.cpp; the tests that keep a phase
    // RealTimeEngineKeepHolds.cpp, the phase-bias reactions RealTimeEnginePhaseBiasStep.cpp) ---
    // Five handlers for a producer that re-realizes its datum.  processEpoch
    // calls them in declaration order; the phase-bias variants declared between
    // them are dispatched from resetOnPhaseBiasDisc.  reactToGenerationChange runs
    // first: it applies the union of the per-signal reactions globally, because a
    // producer restart re-realizes every bias and level at once and re-seeds the
    // disc counters at 0, which the per-signal handlers would read as 0→0 (no
    // change).  All five read the SSR store and do nothing when it holds no SSR
    // content.
    void reactToGenerationChange(RtEpochContext& ctx);  ///< Generation-id change → global datum break (RTA-3).
    void logProducerStatus(RtEpochContext& ctx);        ///< Producer heartbeat → one-shot transition log (RTA-10).
    void resetOnPhaseBiasDisc(RtEpochContext& ctx);     ///< Phase-bias discontinuity / freshness flip → ambiguity reset.
    /// What the wire says of one phase bias at this epoch, as the carry and the translation both read it.
    struct PhaseBiasOnWire {
        bool   bump;            ///< The disc counter changed (never for a key the hold claimed).
        bool   applied_now;     ///< The measurement model applies a bias this epoch.
        double applied_now_m;   ///< The value it applies (m); 0 when it applies none.
        bool   flip;            ///< It applied one at the last epoch and none now, or the reverse (age gate on).
    };
    /// Read it; the disc counter's memory advances here.
    PhaseBiasOnWire readPhaseBiasOnWire_(const PppObservation& obs, const std::string& code, const std::string& key,
                                         bool claimed);
    /// The flip census and its ARC row, as on the reset path; the suppression verdict is not used.
    void notePhaseBiasFlip_(const PppObservation& obs, const std::string& code, const std::string& key,
                            bool applied_now);
    /// Carry twin of resetOnPhaseBiasDisc: with
    /// processing.ssr_phase_bias_disc_carry armed, resetOnPhaseBiasDisc runs this
    /// instead of its reset body.  A declared step (disc-counter change) or an A5
    /// freshness flip translates the ambiguity by −Δ (PbDiscCarryLedger::react);
    /// refusals take the existing reset.  The ledger's record() is the update
    /// site: it runs per key after the reaction, with the value the measurement
    /// update will apply this epoch (the same gated read the model makes).
    void carryOnPhaseBiasDisc_(RtEpochContext& ctx);
    /// One INFO line with the carry counters; silent unless armed.
    void logPbDiscCarrySummary_(const char* tag);
    /// Step twin of resetOnPhaseBiasDisc / carryOnPhaseBiasDisc_:
    /// with processing.ssr_phase_bias_step_translate armed, resetOnPhaseBiasDisc
    /// runs this instead of both.  Every change in the applied phase bias
    /// (declared or not) beyond pb_step_translate_eps_m translates the ambiguity
    /// by −Δ (PbStepTranslateLedger::react).  Because it replaces the whole
    /// reaction, a declared step is translated once, not twice, even with the
    /// declared-step carry also armed.  Its record() is the update site, per key after
    /// the reaction.
    void translatePhaseBiasStep_(RtEpochContext& ctx);
    /// One INFO line with the translation counters; silent unless armed.
    void logPbStepTranslateSummary_(const char* tag);
    /// Keep-holds reaction to a datum change of the network (card DHH,
    /// @c network.closed_loop.datum_change_keep_holds).  Runs after reactToGenerationChange
    /// and before the per-signal handlers.  A satellite whose clock counter stepped while
    /// none of its phase counters did is a satellite of a datum change: each is checked by
    /// @ref decideDatumHold (drift-corrected step of clock plus phase bias against the
    /// median of the stepped satellites) and kept or reset; the hold release rule's
    /// releases in the following kDatumHoldWindowEpochs epochs are counted (re-coupling
    /// edge).  Its arming gate is its first statement: off, it returns at once.  Only a
    /// between-satellite differenced user acts; an undifferenced one logs once that it is
    /// inert.
    void reactToDatumChange_(RtEpochContext& ctx);
    /// Keep reaction to a single-satellite mark without a product step (card SMK,
    /// @c network.closed_loop.mark_keep_unstepped).  Runs after reactToDatumChange_ and before
    /// resetOnPhaseBiasDisc.  A satellite whose phase counter stepped while fewer than half of
    /// the epoch's satellites did is checked by @ref decideMarkKeep (settled integer flags, and
    /// the drift-corrected step of clock plus phase bias against the median of the unmarked
    /// satellites); a kept satellite's counter steps are consumed through
    /// StateManager::noteSsrDiscontinuity, so the reset path does not see them, and a refused
    /// one is left to the reset path.  The hold release rule's releases in the following
    /// kMarkKeepWindowEpochs epochs are counted (re-coupling edge).  Its arming gate is its
    /// first statement: off, it returns at once.  An undifferenced user, or one with the
    /// phase-bias carry or step translation armed, logs once that it is inert.
    void keepUnsteppedMarks_(RtEpochContext& ctx);
    /// The float kept through a satellite's unsettled time (@c network.closed_loop.unsettled_float,
    /// UnsettledFloat.hpp).  Runs after keepUnsteppedMarks_ and before resetOnPhaseBiasDisc.  A pair
    /// whose counter stepped while its integer flags are not both up, or rose this epoch, is decided
    /// by @ref decideUnsettledFloat; a kept pair's counter steps are consumed through
    /// StateManager::noteSsrDiscontinuity, its null direction re-floated and q added on its IF
    /// functional, and a reset one is left to the reset path.  Both edges are counted.  Its arming
    /// gate is its first statement: off, it returns at once.  An undifferenced user, one without
    /// network.require_signal_integer_for_ar, or one with the phase-bias carry or step translation
    /// armed logs once that it is inert.
    void keepUnsettledFloat_(RtEpochContext& ctx);
    /// Reaction to a held phase bias, which resetOnPhaseBiasDisc runs
    /// ahead of all three reactions above.  It keys on the data, not on a
    /// consumer knob: a consumer cannot know the producer armed
    /// @c network.emit_pb_hold, it can only see
    /// @c SsrPhaseBiasEntry::hold_generation.  For a key whose entry carries a
    /// nonzero generation the emitted bias is constant within the generation, so
    /// a discontinuity-counter change carries no value step and is consumed and
    /// ignored, while a change of the generation itself re-floats the ambiguity
    /// through the existing reset path.  Every key it handles is recorded in
    /// @c RtEpochContext::pb_hold_handled and skipped by whichever of the three
    /// reactions runs next, so each key is still visited once per epoch.  With
    /// no held entries the set stays empty and all three are byte-identical.
    /// With @c processing.ssr_pb_hold_presence_flip armed, the downstream reaction
    /// skips only the claimed key's counter reaction and still answers its A5
    /// presence edge.
    void reactToPbHold_(RtEpochContext& ctx);
    /// One INFO line with the hold-reaction counters; silent unless a held entry
    /// was ever seen.
    void logPbHoldSummary_(const char* tag);
    /**
     * @brief Count one A5 presence edge if it belongs to a held key.
     *
     * Called by the three phase-bias reactions at an A5 edge.  Counts only with
     * @c processing.ssr_pb_hold_presence_flip armed (the off path never reaches a
     * claimed key's edge) and only for a key the hold ledger has recorded, so an
     * unheld key's edge is not attributed to the hold.
     *
     * @param key         The "<sat>|<signal>" key.
     * @param applied_now The bias is applied this epoch (an appearance) or not (a vanish).
     * @param suppressed  The declared-roster rule left the edge alone.
     */
    void countPbHoldPresenceEdge_(const std::string& key, bool applied_now, bool suppressed);
    void reinflateOnCodeBiasDisc(RtEpochContext& ctx);  ///< Code-bias datum re-reference → rx code-bias re-inflation.
    /**
     * @brief The built-in user's receiver-satellite code-bias state of (@p satellite, @p code) back to the prior
     *        when the stream's code bias of that pair steps (network.closed_loop.rx_sat_code_bias; card RSCBU).
     *
     * A reset, not a repair: the published bias the state was the deviation from has changed.  Counted by kind
     * and logged.  No-op unless armed on the derived consumer or when the pair has no state.
     *
     * @param satellite    Satellite ("G05").
     * @param code         Raw code signal of the stream record ("C1C").
     * @param flip         True for a freshness flip, false for a discontinuity counter.
     * @param epoch_prefix The epoch's log prefix.
     */
    void resetRxSatCodeBiasOnStep_(const std::string& satellite, const std::string& code, bool flip,
                                   const std::string& epoch_prefix);
    void reinflateOnClockDisc(RtEpochContext& ctx);     ///< Clock datum re-reference → scoped ISB re-inflation (A2).
    /**
     * @brief Answer a declared code-level step (processing.ssr_level_step_inflate).
     *
     * For each satellite of this epoch whose declared step totals in the SSR store moved
     * since the engine last read them (the first reading only records), the change of
     * each of its code signals' prediction is -(clock step) + (that signal's code-bias
     * step), and sigma is the largest.  The engine's covariance then gains
     * (k sigma)^2 v v^T along the satellite's phase-blind direction v (ionosphere +1,
     * each phase ambiguity +alpha_f): the direction an undifferenced consumer absorbed the
     * old code level in, which the next epochs' code rows re-determine while the phase
     * rows stay as they were.  No-op when unarmed.
     */
    void reactToDeclaredLevelSteps_(RtEpochContext& ctx);
    /**
     * @brief Answer a broadcast-baseline jump (processing.ephemeris_jump_reseed).
     *
     * For each satellite of this epoch whose orbit came from the live broadcast store
     * (@c PppObservation::live_orbit; an SP3-modelled satellite is not tested), the
     * broadcast record its geometry uses (the selection @c Geometry makes: the version
     * matching the SSR orbit IOD when held) is handed to eph_jump_ (@c GnssProcessor::RealTimeEngine::eph_jump_).  A change of the record's orbit or clock content is
     * logged with both sources and the modelled-range change Δρ.  When |Δρ| exceeds
     * the threshold, the states that absorbed the old record's range are re-seeded
     * (reseedAfterEphemerisJump_ (@c GnssProcessor::RealTimeEngine::reseedAfterEphemerisJump_)): the satellite itself, or, when it is a
     * between-satellite pivot, every other satellite of its constellation, whose
     * single-differenced states all carry the pivot's range.  Runs before the
     * measurement update, so this epoch's rows re-determine the states.  No-op when
     * unarmed.
     */
    void reactToEphemerisJumps_(RtEpochContext& ctx);
    /**
     * @brief Re-seed one satellite's states after a broadcast-baseline jump.
     *
     * Ionosphere (and its rate) and satellite-bias variances are raised to at least
     * the jump's square, and every ambiguity of the satellite is reset at a standard
     * deviation of at least the jump (pending a geometry seed).  The state values are
     * kept: with the raised variance the next update moves them to what the new record
     * explains.  States that do not exist are skipped by the primitives.
     *
     * @param sat    Satellite id.
     * @param jump_m |Δρ| of the jump (m).
     * @return The number of ambiguities reset.
     */
    int reseedAfterEphemerisJump_(const std::string& sat, double jump_m);
    /**
     * @brief The satellites whose states a jump of @p sat re-seeds.
     *
     * @p sat alone, unless it is its constellation's between-satellite pivot: then
     * every satellite of that constellation in @p state_sats except the pivot.
     *
     * @param sat        The satellite whose record jumped.
     * @param is_pivot   @p sat is the pivot of its constellation.
     * @param state_sats Satellites holding any state (ionosphere, satellite bias or
     *                   ambiguity) this epoch.
     * @return The satellites to re-seed.
     */
    static std::set<std::string> ephemerisJumpTargets(const std::string& sat, bool is_pivot,
                                                      const std::set<std::string>& state_sats);
    /// The broadcast-baseline jump counters at run end (silent unless armed).
    void logEphemerisJumpSummary_(const char* tag) const;
public:
    /**
     * @brief The inter-system biases to re-inflate on a clock re-reference.
     *
     * A non-reference constellation's own step re-inflates its own ISB; a reference (GPS)
     * step re-inflates every allocated non-reference ISB, observed this epoch or not (the
     * ISB is a difference of two clock datums, and a constellation absent from the step
     * epoch would otherwise return stale by the whole step).  Returned as a set, so each
     * ISB is re-inflated at most once per epoch.
     *
     * @param reference_stepped A reference-constellation clock re-referenced this epoch.
     * @param stepped           The non-reference ISB names whose own constellation stepped.
     * @param allocated         The ISB states the consumer holds, keyed by system name
     *                          (@c StateManager::getSystemTimeOffsetStates()).
     * @return The ISB names to re-inflate.
     */
    static std::set<std::string> isbReinflationSet(bool reference_stepped,
                                                   const std::set<std::string>& stepped,
                                                   const std::map<std::string, size_t>& allocated);

    /**
     * @brief Log this consumer's state-manager re-inflation counters.
     *
     * One line, "[RT] state re-inflations (<tag>): code_bias raised=N kept=M | isb ... |
     * iono ... | iono_rate ... | sat_bias ... | sat_phase_bias ... | sat_clock ...", on the
     * @c rt_engine logger.  A nonzero kept count names a re-inflation that left a larger
     * current variance in place, where the earlier rule would have lowered it.
     *
     * @param tag Where the line comes from ("end of run", "closed loop", "end of replay").
     */
    void logReinflateSummary(const char* tag) const;
private:

    /// Read the producer's declared signal roster out of the SSR store once per
    /// epoch, before @c computeModels, and hand it to the latch.
    /// The latch is decided inside that call at a constellation's first
    /// epoch, so a declaration that arrives later is too late, and the counters
    /// record that.  No-op on every wire that carries no declaration (every
    /// producer before the declared roster, every RTCM stream), which keeps a legacy
    /// consumer byte-identical.
    void refreshDeclaredRoster_();
    /// Classify one fresh-to-stale (or stale-to-fresh) freshness flip against the
    /// declaration and the family's presence on the wire, count it, and write an
    /// @c ARC event carrying its identity, up to a per-run cap
    /// (E3).
    ///
    /// @param key       "sat|signal" (phase) or "CB|sat|signal" (code).
    /// @param sat       Satellite id.
    /// @param signal    RINEX signal.
    /// @param cons      Constellation display name.
    /// @param domain    "phase" or "code".
    /// @param was_fresh The flag's previous value.
    /// @param now_fresh Its value now.
    /// @param on_wire   Whether an ungated read finds a record for this key.
    /// @param t         Epoch time.
    /// @return true when the flip is absent by declaration (the network declares
    ///         no family for this signal) and @c network.closed_loop.roster_latch
    ///         is armed: the one class whose response the declared roster
    ///         suppresses.  The reset reaction withholds its reset on true; the
    ///         carry and translation reactions record the flip and keep their
    ///         own answer.
    bool noteFreshnessFlip_(const std::string& key, const std::string& sat,
                            const std::string& signal, const std::string& cons,
                            const char* domain, bool was_fresh, bool now_fresh,
                            bool on_wire, const GnssTime& t);

    // --- Estimation tail (RealTimeEngineEstimate.cpp; the network's atmosphere
    // RealTimeEngineNetworkAtmosphere.cpp, the detached hold RealTimeEngineDetachedHold.cpp) ---
    void runMeasurementUpdate(RtEpochContext& ctx);     ///< KF update with the outlier / pivot-handover rebuild loop.
    void applyFloatPhaseScale_(RtEpochContext& ctx);    ///< The receiver's own phase factor on float satellites' phase rows (float_phase_scale).
    void observeFloatPhaseScale_(RtEpochContext& ctx);  ///< Feeds the committed update's post-fit rows to the phase-factor estimator.
    /**
     * @brief Closes the epoch's post-fit screen events (filter.trace_postfit_screen; the arming gate is its first
     *        statement): the filter's rows, the re-admissions of code rows excluded earlier (the committed update's
     *        code rows), the held flag from the resolver's held set, and one hold release of its own kind (a
     *        counter on the resolver and an rt_engine line) per held satellite whose phase row the screen reset.
     *        Telemetry only: no state, hold or exclusion changes.
     *
     * @param ctx The epoch's context (reads the committed update).
     */
    void observePostFitScreen_(RtEpochContext& ctx);
    void applyZwdConstraint(RtEpochContext& ctx);       ///< Soft a-priori ZWD pseudo-observation.
    void applyNetworkIonoPrior(RtEpochContext& ctx);    ///< Network slant-iono BLUP prior (ionosphere-weighted).
    void applyNetworkIonoFile_(RtEpochContext& ctx);    ///< The network's slant ionosphere from a network run's traces, between-satellite rows (network.closed_loop.iono_file).
    void applyNetworkZwdPrior_(RtEpochContext& ctx);    ///< The wet-delay seed from a network run's station wet delays, one row per state birth (network.closed_loop.zwd_prior "seed").
    /// One row per offered satellite of the file corrections into logs/iono_file_trace.csv (no-op when the trace is not open).
    void countRegionalPlaneEpoch_(double gps_seconds, bool has_epoch, const IonoFileDecision& dec);   ///< The regional wire's counts of one plane epoch (card RGW, measure only).
    void writeIonoFileTrace_(const GnssTime& t, const std::vector<IonoFileCorrection>& corr,
                             const std::map<std::string, IonoFileUserState>& state,
                             const std::map<std::string, double>& elevation, const IonoFileDecision& dec,
                             bool applied);
    void resolveAmbiguities(RtEpochContext& ctx);       ///< Integer ambiguity resolution (MLAMBDA).
    // --- The detached hold (estimation.ambiguity_resolution.detached_hold, card HRT design (b)) ---
    /// Drop from the memory every member whose ambiguity restarted or left the state (counted).
    void heldForget_(const std::string& epoch_prefix);
    /// The test of each constellation's held set against the float, traced; under act a set above the level leaves.
    void heldTestAndRelease_(RtEpochContext& ctx);
    /// The search on the float conditioned on the memory; a fix it installs is taken into the memory (entry test).
    AmbiguityResolution resolveDetached_(RtEpochContext& ctx, const std::map<std::string, int>& wl_ambs,
                                         const std::map<std::string, double>& wl_fracs,
                                         const std::map<std::string, WlArcQuality>& wl_quality);
    /// The output of the epoch: the float conditioned on the memory (formed every epoch).
    void formHeldOutput_();
    /// The float conditioned on the members that are still continuous (a view for readers ahead of the search).
    void heldView_(Eigen::VectorXd& x, Eigen::MatrixXd& P) const;
    /// The returns of released sets: same or other integers, minutes without a member (log lines and counters).
    void heldNoteReturns_(double t_s, const std::string& epoch_prefix);
    /// The run-end line of the detached hold (counts, test, releases, the closure identity).
    std::string detachedHoldRunEndLine() const;
    /**
     * @brief The observe-mode integer search (RealTimeEngineArObserve.cpp), called first by
     *        resolveAmbiguities (@c GnssProcessor::RealTimeEngine::resolveAmbiguities).
     *
     * Self-gated on @c network.closed_loop.ar_observe (derived as
     * @c GnssConfig::arObserve) and on an applied update.  It forms the epoch's
     * between-satellite single-difference ambiguities from a copy of the state, searches them
     * (@ref observeIntegerSearch) and keeps the outcome in @ref arObserveEpoch; it reads the
     * state, the covariance, the modeled observations and the SSR store and writes none of them,
     * so with it armed and the AR mode 0 every pre-existing output is bit-identical.
     * Candidates are the ambiguity states the resolver would pair (same exclusions: a zero
     * value or variance, an elevation under the AR mask, an unresolvable ambiguity, a
     * constellation outside the AR set), without the iono-free keys and GLONASS; with
     * @c network.require_signal_integer_for_ar on they must also be integer-grade on a chain
     * wire with a component (@ref setWireChainContext).  Like the resolver, the integer
     * search waits for the 3D position sigma to fall below a bar (the search of an unconverged
     * float can run for an unbounded time): the larger of
     * @c estimation.ambiguity_resolution.max_position_sigma_m and 0.20 m, the ceiling the
     * loader puts on the resolver's own bar for a direct per-band search.  Until then the epoch
     * records only its float position and is counted as gated.
     */
    void observeIntegerSearch_(RtEpochContext& ctx);
    /// The fixing bar of a refused product contract at the integer step: false when not barred; barred, it releases
    /// every hold at the first epoch under the bar and returns true (the caller skips the search).
    bool fixingBarredEpoch_(RtEpochContext& ctx);
    void writeEpochTraces(RtEpochContext& ctx);         ///< Posterior extract, epoch log line, trace-logger sweep.

    // --- RT filter-state snapshot (RealTimeEngineStateSnap.cpp) -----------
    // The consumer-side warm start, the complement of RTB-7.  Armed by
    // realtime.state_snapshot_path; all three are no-ops (byte-identical) with
    // the path empty.  loadStateSnapshotStaged_ runs at the initialize() tail
    // and only stages the parsed file.  applyStagedStateSnapshot_ runs at the
    // top of the first processEpoch, the first point at which the fingerprint
    // can be checked against the fully armed engine (setSsrStore /
    // setConsumeNetworkIono run after initialize()) and the age against a real
    // epoch time.  A refused stage is discarded with a logged reason and the
    // cold start proceeds unchanged.  writeStateSnapshot_ runs at the
    // processEpoch tail on the configured data-time cadence.
    uint64_t rtSnapshotFingerprint_() const;            ///< FNV-1a over the state-meaning config facts.
    void loadStateSnapshotStaged_();                    ///< Parse + stage the snapshot file (initialize tail).
    void applyStagedStateSnapshot_(RtEpochContext& ctx);///< One-shot: age/fingerprint gate, layout rebuild, wholesale x/P + baselines restore.
    void writeStateSnapshot_(RtEpochContext& ctx);      ///< Cadence-gated atomic snapshot write.
    /// Harvest the live filter memory into @p out stamped at @p at (the shared
    /// body of writeStateSnapshot_ and writeStateSnapshotTo).  False
    /// + @p why when the dynamic layout is unserializable (warned once per run).
    bool harvestStateSnapshot_(struct RtStateSnapshot& out, const GnssTime& at,
                               const std::string& epoch_prefix, std::string* why);

    // =====================================================================
    // initialize() seams (RealTimeEngineInit.cpp)
    // =====================================================================
    // Construction phase, run once before any frame is decoded.  The order is a
    // dependency chain: initProducts builds the product and RINEX parsers,
    // initStateManagerAndApriori reads the RINEX header for the a-priori seed,
    // and initProcessingComponents binds the models and the filter to the
    // parsers and the StateManager.  seedInitialState() must follow
    // initProcessingComponents(), which constructs the PppModel it calls
    // (PppModel::initializeState).  It applies the Earth-centred fallback after
    // initializeState and before the state-vector sync; a seed written to the
    // state vector earlier would be overwritten with ppp_state_'s zero position.
    // On a live stream (no RINEX APPROX POSITION) a zero position makes
    // computeModels reject every satellite (receiver-position check,
    // |r| < 1 km), so WLS never runs and the filter cannot bootstrap.

    void armSsrStoreOptions();          ///< Leap-second override + the opt-in process-wide SSR store policies.
    bool initProducts();                ///< Product/RINEX parsers, antenna seeding, product load + cache. False on cache failure.
    void initStateManagerAndApriori();  ///< StateManager + the coarse a-priori position seed.
    void initProcessingComponents();    ///< Models, filter, aiding, WLS, slip detectors + the "not wired into RT" warnings.
    void initAmbiguityResolver();       ///< MLAMBDA resolver setup.
    /// The receiver class's error scales of the fixing-gate forms from the header's receiver type (silent unless a form is armed).
    void applyReceiverClassScales(AmbiguityResolverConfig& ar_config) const;
    void initNetworkIonoFile_();        ///< Reads the network run's traces when network.closed_loop.iono_file is on (throws on a failed read).
    void initNetworkZwdPrior_();        ///< Reads the network run's station wet delays when network.closed_loop.zwd_prior is "seed" (throws on a failed read or a troposphere posture unlike the user's).
    void initCarry_();                  ///< The cadence and the 1 s carry (card U1S): opens the carry traces under "network_epochs" (throws with obs-SSR sync on).

    // =====================================================================
    // The user's cadence and 1 s carry (RealTimeEngineCarry.cpp, card U1S)
    // =====================================================================
    /// The model terms of one satellite at one time and position that the carry differences.
    struct CarryModelValue {
        double          m_m{ 0.0 };            ///< The filter's model without wind-up, receiver clock and ambiguity (IF, m).
        double          wu_angle_rad{ 0.0 };   ///< The raw wind-up angle (0 when wind-up is off).
        double          elevation_deg{ 0.0 };
        Eigen::Vector3d los{ Eigen::Vector3d::Zero() };
        double          mf_w{ 0.0 };
    };
    bool isNetworkEpoch_(const GnssTime& t) const;
    void cadenceGuard_(const std::vector<RinexObservation>& obs);
    void carryContinuity_(const std::vector<RinexObservation>& obs, CarryOutputRow& row);
    bool carryModel_(const RinexObservation& o, const CarryPair& p, const PppState& st,
                     CarryModelValue& out) const;
    CarrySolution carryFrom_(CarryAnchor& a, const std::vector<RinexObservation>& obs, Eigen::Vector3d& x,
                             int& model_failed, std::vector<std::string>* exited);
    /// The anchor of an update at the time of @p epoch (the taken epoch); alive only the satellites without a break
    /// after that time.
    void carryAnchor_(const std::vector<RinexObservation>& epoch);
    void carrySpans_(const std::vector<RinexObservation>& obs);
    /// A network epoch the filter ran after later seconds (a handover that waits): the counters, the anchor from that
    /// epoch and its update row.
    void carryLateUpdate_(const std::vector<RinexObservation>& epoch);
    /// The output's step at @p obs: @p x_new (the first position from the new anchor) less the carry of @p obs from
    /// the old anchor's copy, counted float or held; the copy is then dropped.  No lasting effect on the carry.
    void carryStep_(const std::vector<RinexObservation>& obs, const Eigen::Vector3d& x_new);
    /// One row of closed_loop_carry.csv at the time of @p obs; @p late_s >= 0 marks an update applied that late.
    void carryWrite_(const std::vector<RinexObservation>& obs, CadenceStep step, const CarryOutputRow& exits,
                     double late_s = -1.0);
    /// The buffer's bound: the outage bound or the handover's wait, whichever is longer, plus one interval, so a
    /// network epoch waiting for its records is never folded before it is decided.
    double cadenceBufferKeep_() const;
    void buildRegionalWire_();          ///< Fills the wire sources' tables and events from the product records, once (cards NIW, RGW).
    void ingestSbfNavigation_(const SbfParser& parser);   ///< A decoded SBF block's ephemeris and subframes into the live store.
    void logRegionalPairEnd_();         ///< Logs the regional pair's end once (card RGW: a changed K block or S posture).
    void logRegionalWireRunEnd_(const char* tag) const;   ///< The regional wire's and the regional tables' run-end lines (card RGW).
    void seedInitialState();            ///< initializeState + the Earth-centred a-priori fallback.
    void initTraceLoggers();            ///< TraceLogger, the L10 SSR-consumer trace, slip traces.

    // =====================================================================
    // feedRtcmFrame() seams (RealTimeEngineIngest.cpp)
    // =====================================================================
    // The observation-buffering loop and the broadcast-ephemeris push stay in
    // the driver: both call anonymous-namespace helpers (isSystemActive,
    // refreshGlonassSlots) that are file-local to RealTimeEngine.cpp by design,
    // and moving those into a new internal header to relocate 51 lines costs
    // more than leaving the two blocks in place.

    /// Push decoded SSR records under the per-stream RTA-8(b) accept policy.
    /// @return the number of records the policy dropped (never pushed).
    std::size_t ingestSsrRecords(RtcmParser& parser, SsrAcceptPolicy accept);

    /// Per-frame SSR / ephemeris ingest counters + the obs↔SSR drain trigger.
    void logRtcmIngestCounters(RtcmParser& parser, std::size_t n_ssr_dropped);

    /// RTCM 1005/1006 reference-station ARP → filter a-priori seed (RTA-12(3) gated).
    void seedAprioriFromStationCoords(RtcmParser& parser);

    GnssConfig&  config_;
    LogManager&  log_manager_;

    // Processing components (same as Application, but owned here).
    std::unique_ptr<ProductParser>       product_parser_;
    std::unique_ptr<RinexParser>         rinex_parser_;
    std::optional<StationConfig>         station_header_;   ///< The header of a receiver without a file (setStationHeader).
    std::unique_ptr<StateManager>        state_manager_;
    std::unique_ptr<PppModel>            ppp_model_;
    std::unique_ptr<MeasurementModel>    meas_model_;
    std::unique_ptr<KalmanFilter>        kalman_filter_;
    std::unique_ptr<AidingSourceManager> aiding_manager_;   //!< Aiding sources (IMU first client); shared predict path with Application.
    std::unique_ptr<WlsEstimator>        wls_estimator_;
    std::unique_ptr<MwSlipDetector>      mw_slip_detector_;
    /// TurboEdit MW+GF joint slip-repair resolver (estimation.cycle_slip.turbo_edit);
    /// nullptr unless the toggle is set.  Pairs the MW wide-lane integer with the
    /// geometry-free phase jump to repair dual-frequency slips per signal.
    std::unique_ptr<TurboEditResolver>   turbo_edit_resolver_;
    /// Soft-LLI gap-bridge orchestration (snapshot / hold / restore), shared
    /// with the post-processing CycleSlipManager so the two paths cannot
    /// diverge.  Inert unless estimation.cycle_slip.turbo_edit_bridge_lli.
    std::unique_ptr<SoftLliBridge>       soft_lli_;
    std::unique_ptr<AmbiguityResolver>   ambiguity_resolver_;
    std::unique_ptr<TraceLogger>         trace_logger_;
    /// Consumer-side SSR-application trace (network.trace_ssr_consumer), L10.  Opened in
    /// initialize() into the same "logs" dir as the producer traces; one row per modeled
    /// sat per processed epoch recording correction age / clk-applied / URA R-inflation /
    /// disc counters.  Never opened when the toggle is off (byte-identical).
    std::ofstream                        ssr_consumer_trace_;

    /// Assembles broadcast ephemeris from raw SBF nav subframes (GPSRawCA/
    /// GALRawINAV/BDSRaw); persistent across blocks, feeds LiveEphemerisStore.
    SubframeAssembler                    subframe_assembler_;

    PppState ppp_state_{};
    Eigen::Vector3d initial_position_{ 0.0, 0.0, 0.0 };

    /// Non-owning SSR store override; nullptr -> process-wide singleton.
    /// Set by setSsrStore() when consume_bias is true, so this is the
    /// bias-routed store that ssrStore() returns.
    const SsrCorrectionStore* ssr_store_override_{ nullptr };

    /// The clock-routed store (per setSsrStore's consume_clock), on which
    /// GnssCorrections tallies orbit-echo mismatches.  The
    /// ssr_store_override_ above is bias-routed (consume_bias), so the two differ
    /// under a clock-on/bias-off profile; the echo summary reads this one, since
    /// the bias-routed store never holds a split consumer's mismatches.
    const SsrCorrectionStore* clock_store_override_{ nullptr };

    /// Consume the network slant-iono supply as a tight per-sat prior (see
    /// @ref setConsumeNetworkIono).  Default false ⇒ processEpoch builds no iono
    /// pseudo-observation (byte-identical).
    bool consume_network_iono_{ false };

    /// Most recent epoch's AR result + whether AR ran (closed-loop metrics).
    AmbiguityResolution last_ar_result_{};
    bool last_ar_ran_{ false };
    bool fixing_barred_{ false };                  ///< A refused product contract bars fixing (setFixingBarred).
    bool fixing_bar_released_{ false };            ///< The holds were released under the current bar.
    long long n_fixing_barred_epochs_{ 0 };        ///< Epochs that reached the integer step under the bar.
    long long n_fixing_bar_released_{ 0 };         ///< Satellites whose holds the bar released.
    HeldMemory held_memory_;                       ///< The detached hold's integers (the only record of a fix).
    Eigen::VectorXd held_fix_x_;                   ///< The epoch's output: the float conditioned on the memory.
    Eigen::MatrixXd held_fix_P_;                   ///< Its covariance.
    bool held_fix_valid_{ false };                 ///< True once an output was formed.
    std::vector<HeldTestTraceRow> held_test_rows_; ///< This epoch's rows of the test trace.
    std::vector<PostFitScreenRow> postfit_screen_rows_; ///< This epoch's post-fit screen rows (trace key armed).
    PostFitScreenLedger postfit_screen_ledger_;   ///< Cross-epoch: code rows out awaiting re-admission, counts.
    DetachedHoldCounters held_counters_;           ///< Run counters of the detached hold.
    std::map<char, int> held_above_run_;           ///< Consecutive epochs above the level, per constellation.
    /// A released set awaiting its satellites' return (after_same / after_other).
    struct HeldReleaseOpen {
        char constellation{ 'G' };   ///< Constellation released.
        double t_s{ 0.0 };           ///< Continuous GPS seconds of the release.
        HeldMemory released;         ///< The groups released.
        double t_first_member{ -1.0 };   ///< First epoch with a member of that constellation again (-1: none yet).
    };
    std::vector<HeldReleaseOpen> held_releases_open_;   ///< Releases whose return is not yet classified.

    // --- Keep-holds reaction to a datum change (card DHH); touched only when armed ---
    DatumHoldCounters dhh_counters_{};                ///< Run-end counters.
    std::map<std::string, int> dhh_last_clk_ctr_;     ///< "sat" -> last clock discontinuity counter seen.
    std::map<std::string, int> dhh_last_pb_ctr_;      ///< "sat|signal" -> last phase discontinuity counter seen.
    /// "sat|signal" -> the last two corrections (product time s, keepTestCorrectionM), newest first.
    std::map<std::string, std::array<std::pair<double, double>, 2>> dhh_hist_;
    std::map<std::string, int> dhh_hist_n_;           ///< "sat|signal" -> records in dhh_hist_ (0 to 2).
    std::map<std::string, int> dhh_hist_rec_;         ///< "sat|signal" -> the broadcast record dhh_hist_ is read in (-1: none).
    int  dhh_window_left_{ 0 };                       ///< Epochs left in the re-validation window.
    bool dhh_inert_logged_{ false };                  ///< The undifferenced-user notice was logged.

    // --- Keep reaction to a single-satellite mark (card SMK); touched only when armed ---
    MarkKeepCounters smk_counters_{};                 ///< Run-end counters.
    std::map<std::string, int>  smk_last_pb_ctr_;     ///< "sat|signal" -> last phase discontinuity counter seen.
    std::map<std::string, bool> smk_last_flag_;       ///< "sat|signal" -> integer flag at the last epoch seen.
    /// "sat|signal" -> the last two corrections (product time s, keepTestCorrectionM), newest first.
    std::map<std::string, std::array<std::pair<double, double>, 2>> smk_hist_;
    std::map<std::string, int> smk_hist_n_;           ///< "sat|signal" -> records in smk_hist_ (0 to 2).
    std::map<std::string, int> smk_hist_rec_;         ///< "sat|signal" -> the broadcast record smk_hist_ is read in (-1: none).
    int  smk_window_left_{ 0 };                       ///< Epochs left in the re-validation window.
    bool smk_inert_logged_{ false };                  ///< The inert notice was logged.

    // --- The float kept through a satellite's unsettled time; touched only when armed ---
    UnsettledFloatCounters usf_counters_{};           ///< Run-end counters.
    std::map<std::string, int>  usf_last_ctr_;        ///< "sat|signal" -> last phase discontinuity counter seen.
    std::map<std::string, bool> usf_last_flag_;       ///< sat -> both integer flags up at the last epoch seen.
    /// sat -> the last two applied ionosphere-free corrections (product time s, value m), newest first.
    std::map<std::string, std::array<std::pair<double, double>, 2>> usf_hist_;
    std::map<std::string, int> usf_hist_n_;           ///< sat -> records in usf_hist_ (0 to 2).
    std::map<std::string, int> usf_hist_rec_;         ///< sat -> the broadcast record usf_hist_ is read in (-1: none).
    /// Step-test histories re-expressed in a new broadcast record (realtime/UserReadClock.hpp), and
    /// record changes whose step was not known (left as they were); logged at run end when nonzero.
    long long rec_hist_rebased_{ 0 };
    long long rec_hist_unknown_{ 0 };
    /// Re-expresses one step-test history in this epoch's broadcast record (see rebaseHistoryToRecord)
    /// and counts the outcome.  A no-op on a correction without a record stamp of its own.
    void rebaseStepHistory_(const std::string& sat, std::array<std::pair<double, double>, 2>& hist, int n,
                            int& hist_record, int record, double clock_coeff);
    std::map<std::string, long long> usf_age_;        ///< sat -> epochs kept in the current unsettled state.
    int  usf_window_left_{ 0 };                       ///< Epochs left in the window after a settle.
    bool usf_inert_logged_{ false };                  ///< The inert notice was logged.
    bool usf_no_reference_logged_{ false };           ///< The first no-reference notice was logged.

    // --- Per-satellite consumer readout (network.trace_consumer_sat) ---
    /// Armed by @ref setConsumerSatTrace.  Gates both the tail harvest and the
    /// per-key event recording (noteConsumerSatEvent_ (@c GnssProcessor::RealTimeEngine::noteConsumerSatEvent_)), so an unarmed
    /// engine does no allocation and no map write anywhere on the epoch path.
    bool consumer_sat_trace_{ false };
    /// This epoch's harvested rows (cleared at the top of every processEpoch).
    std::vector<ConsumerSatRow> consumer_sat_rows_;
    /// This epoch's consumer reactions, "<sat>|<signal>" or "<sat>|CLK" -> the
    /// action name(s).  Filled by noteConsumerSatEvent_ (@c GnssProcessor::RealTimeEngine::noteConsumerSatEvent_) from the datum-break
    /// seams (which run before the measurement update) and from the level check
    /// (at the tail, before the harvest), and drained by traceConsumerSat_ (@c GnssProcessor::RealTimeEngine::traceConsumerSat_);
    /// cleared with the row buffer.
    std::map<std::string, std::string> consumer_sat_events_;

    // --- Observe-mode integer search (network.closed_loop.ar_observe) ---
    /// The latest epoch's search output: cleared by the first admission seam of every epoch
    /// (admitBacklogAndSync (@c GnssProcessor::RealTimeEngine::admitBacklogAndSync)) and filled by the search stage (@ref arObserveEpoch).
    ArObserveEpoch ar_observe_epoch_;
    /// Run totals of the search (printed by @ref logArObserveSummary).
    ArObserveCounters ar_observe_counters_;
    /// The receiver's own phase factor (phase_scale_measure, float_phase_scale); untouched with both off.
    FloatPhaseScale float_phase_scale_;
    /// The factors applied to the satellites' phase rows this epoch (float_phase_scale; empty otherwise).
    std::map<std::string, double> float_phase_scale_map_;
    /// The network run's slant ionosphere and integer flags (network.closed_loop.iono_file); null when off.
    std::unique_ptr<NetworkIonoFile> iono_file_;
    /// The wet-delay seed's table, seeded flag and counters (network.closed_loop.zwd_prior "seed"); null when off.
    /// A member, not epoch context: the seeded flag must survive from epoch to epoch.
    std::unique_ptr<NetworkZwdPrior> zwd_prior_;
    /// The product records of the wire sources (network.closed_loop.iono_source and zwd_prior_source "wire", cards
    /// NIW, RGW): not owned, set by setRegionalWireRecords before initialize; null otherwise.
    const std::vector<NetworkProductRecord>* regional_records_{ nullptr };
    /// The cadence and carry settings (network.closed_loop.cadence, carry.*); null before initialize.
    std::shared_ptr<const UserCarryConfig> carry_cfg_;
    /// The observation epochs since the last one handed to the filter, with their pending flags ("network_epochs").
    ObsEpochBuffer cadence_buffer_;
    /// The carry's anchors, newest first: one, or five with carry.trace_spans.  Members, not epoch context: an
    /// anchor lives across the seconds of its span.
    std::deque<CarryAnchor> carry_anchors_;
    /// The run-end counters of the cadence and the carry.
    CarryCounters carry_counters_;
    /// The continuity test's memory across seconds: each satellite's last sighting and geometry-free phase, its last
    /// break (an anchor at t_n starts alive only the satellites without a break after t_n), its last elevation,
    /// the spacing of the seconds.
    CarryContinuity carry_cont_;
    /// The cadence is past outage_after_s since its last anchor (an edge counter on both sides).
    bool carry_in_outage_{ false };
    /// The whole-solve test refused a second since the last anchor: every second until the next update is refused
    /// (an edge counter on both sides).
    bool carry_refused_{ false };
    /// The last row written gave a position (an update or a carried second).
    bool carry_last_had_position_{ false };
    /// At a change of anchor: a copy of the old anchor, kept until the first position from the new one, whose
    /// carry of that second gives the output's step (run-end only; continuity breaks still reach it).
    std::optional<CarryAnchor> carry_step_old_;
    /// The every_epoch guard: the previous epoch's time and whether its one warning has gone out.
    double cadence_guard_prev_s_{ -1.0 };
    bool cadence_guard_warned_{ false };
    /// closed_loop_carry.csv and closed_loop_carry_spans.csv ("network_epochs" only).
    std::ofstream carry_trace_, carry_span_trace_;
    /// The producer's H heartbeats of those records (the withheld epochs): not owned; null otherwise.
    const std::vector<NetworkProducerStatus>* regional_statuses_{ nullptr };
    /// The wire sources' fill, events and the user's counts of them (card RGW); null unless a wire source is armed.
    std::unique_ptr<RegionalWireUser> regional_wire_;
    /// The satellites whose plane correction was active at the previous plane epoch (the re-anchor counter).
    std::set<std::string> regional_plane_active_;
    /// The user's span of plane and seed epochs, continuous GPS seconds (the station events; NaN before the first).
    double regional_plane_first_s_{ std::numeric_limits<double>::quiet_NaN() };
    double regional_plane_last_s_{ std::numeric_limits<double>::quiet_NaN() };
    double regional_seed_first_s_{ std::numeric_limits<double>::quiet_NaN() };
    double regional_seed_last_s_{ std::numeric_limits<double>::quiet_NaN() };
    /// The file corrections' per-satellite events and counters (network.closed_loop.iono_file).
    NetworkIonoConstraint iono_file_constraint_;
    /// East and north offsets of the file's receivers from the consumer's a priori position (plane).
    IonoFileOffsets iono_file_offsets_;
    /// The per-satellite trace of the file corrections (logs/iono_file_trace.csv; open only with the key on).
    std::ofstream iono_file_trace_;
    /// The age of every output row in a live rehearsal (logs/output_age.csv; armed by the live path only).
    OutputAgeTrace output_age_;
    /// What the wire declares about its integer frame (@ref setWireChainContext).
    WireChainContext wire_chain_;
    bool ar_observe_logged_{ false };       ///< One-shot echo of the armed search and its gate.
    bool ar_observe_gate_warned_{ false };  ///< One-shot warning that the chain gate admitted nothing.

    /// The declared code-level step totals last read per satellite
    /// (reactToDeclaredLevelSteps_ (@c GnssProcessor::RealTimeEngine::reactToDeclaredLevelSteps_)), and its counters.
    std::map<std::string, SsrCorrectionStore::DeclaredLevelSteps> level_steps_seen_;
    long long level_step_events_{ 0 };     ///< (sat, epoch) declared code steps above the dead band
    long long level_step_inflated_{ 0 };   ///< …answered by an inflation
    long long level_step_refused_{ 0 };    ///< …refused: no ionosphere state, a frozen row, or no ambiguity
    double    level_step_sigma_sum_{ 0.0 };///< sum of the answered sigmas (m)
    double    level_step_sigma_max_{ 0.0 };///< largest answered sigma (m)

    /// The broadcast record each satellite used last and the range-jump test
    /// (reactToEphemerisJumps_ (@c GnssProcessor::RealTimeEngine::reactToEphemerisJumps_)), with its response counters.  Not part of the RT
    /// snapshot: after a restore, each satellite's first record is a first sighting.
    EphemerisJumpLedger eph_jump_;
    long long eph_jump_pivot_{ 0 };        ///< jumps of a between-satellite pivot
    long long eph_jump_reseeded_sats_{ 0 };///< satellites re-seeded (a pivot jump counts each)
    long long eph_jump_amb_resets_{ 0 };   ///< ambiguities reset by those re-seeds

    /// When true, AR ignores the MW WL feed and runs pure MLAMBDA on the KF float
    /// (closed-loop network-phase-bias validation; see setArIgnoreMwWl).
    bool ar_ignore_mw_wl_{ false };

    uint64_t  epoch_count_{ 0 };
    bool      first_epoch_{ true };

    // processing.max_duration_s data-time cutoff (0 = unlimited).  The window
    // is anchored on the first fully processed epoch (deferred warmup epochs
    // never reach the anchor site), so the budget covers real estimation time.
    bool      max_duration_anchored_{ false }; ///< True once the cutoff window has been anchored.
    double    max_duration_anchor_s_{ 0.0 };   ///< Continuous GPS seconds of the first processed epoch.
    bool      max_duration_reached_{ false };  ///< Latched once the elapsed data-time span hits the limit.

    // Corrections-ready startup gate (estimation.defer_until_corrections_ready).
    // While armed and unsatisfied, processEpoch defers all estimation (no
    // predict/update) until the gate's floors on broadcast+SSR above-mask sats
    // are met or its optional timeout expires (see gateCorrectionsReady).
    bool      estimation_started_{ false }; ///< Gate passed (ready or timed out); estimation has begun (latched).
    uint64_t  warmup_epochs_{ 0 };          ///< Count of deferred epochs (throttled progress logging).
    GnssTime  warmup_start_time_{ 0, 0.0 }; ///< First deferred epoch time (optional timeout fallback).

    bool      apriori_seeded_from_pvt_{ false };  ///< Logged once when the a-priori is taken from PVTGeodetic.
    bool      apriori_seeded_from_station_{ false }; ///< Logged once when the a-priori is taken from an RTCM 1005/1006 station ARP.
    bool      arp_blunder_warned_{ false };          ///< Warned once that a decoded 1005/1006 ARP failed the realtime.arp_blunder_gate_m cross-check against the existing a-priori or the configured reference position (RTA-12(3)).
    bool      warned_ssr_cb_no_ifb_{ false };        ///< Warned once that network code biases are consumed while estimate_ifb is off (no rx code-bias state to absorb a datum re-reference; A5).
    // Per-(sat|signal) record of whether the SSR phase bias was applied (fresh
    // within the staleness gate) at the previous epoch (A5, P1-4).  Maintained only
    // when the bias staleness gate (enable_ssr_bias_max_age) is on; a fresh↔stale
    // flip is a full-bias phase step with no producer disc-counter change, so the
    // ambiguity is reset on the flip.
    std::map<std::string, bool> ssr_phase_bias_applied_;
    // Code analog of the map above (A5): per-("CB|sat|signal") record of whether the
    // SSR code bias was applied (present + fresh within the staleness gate) at the
    // previous epoch.  Maintained only when the gate is on.  A fresh↔absent flip,
    // including a signal that disappears from a wholesale-replacing producer push
    // (which carries no disc counter), steps the applied code correction by the
    // full bias, so the affected constellation's receiver code-bias states are
    // re-inflated on the flip.
    std::map<std::string, bool> ssr_code_bias_applied_;
    /// The producer's declared signal roster as this consumer last read it out
    /// of the SSR store (refreshDeclaredRoster_ (@c GnssProcessor::RealTimeEngine::refreshDeclaredRoster_)).
    /// @c present is false on every wire that carries none, which leaves every
    /// use site inert and the engine byte-identical.
    NetworkSignalDeclaration ssr_declared_roster_;
    bool declared_roster_logged_{ false };   ///< one-shot arming / inert line.
    RosterConsumerCounters roster_consumer_; ///< The consumer census.
    /// Last observed network solution-generation id from the SSR store (RTA-3;
    /// 0 = never seen).  A change of a present id means the producer restarted
    /// and re-realized its whole datum: every phase-bias lump and code-bias level
    /// at once, with no per-signal disc-counter continuity (a restarted
    /// producer's counters re-seed at 0, so a warm consumer holding 0 sees 0→0,
    /// "no change").  The engine reacts with a global datum break: reset all
    /// ambiguities and re-inflate every receiver code-bias state.  An absent id
    /// (RTCM streams, pre-RTA-3 products) never triggers it, so those runs are
    /// byte-identical.
    uint32_t  last_ssr_generation_id_{ 0 };
    // --- RT filter-state snapshot (RealTimeEngineStateSnap.cpp) -----------
    /// Parsed-but-unapplied snapshot staged by loadStateSnapshotStaged_; applied
    /// or discarded (one-shot) at the top of the first processEpoch.  Never set
    /// unless realtime.state_snapshot_path is non-empty.
    std::unique_ptr<struct RtStateSnapshot> staged_rt_snap_;
    double    rt_snap_last_write_s_{ -1.0 };   ///< Continuous GPS seconds of the last snapshot write (-1 = never).
    bool      rt_snap_layout_warned_{ false }; ///< One-shot warn for an unserializable state layout (unknown dynamic index).
    RtSnapshotRestoreStatus rt_snap_restore_;  ///< Outcome of the one-shot staged resume (Restored, Discarded or NotStaged).
    /// The epoch the live filter memory is "as of": set at the
    /// processEpoch tail, just before the cadence-gated snapshot write, so
    /// writeStateSnapshotTo stamps (and checks) that epoch.
    GnssTime  last_processed_epoch_{ 0, 0.0 };
    bool      has_processed_epoch_{ false };
    /// Per-(sat|signal) applied-bias ledger + carry counters.  Only
    /// touched by carryOnPhaseBiasDisc_ (the knob-on twin of the reset reaction).
    /// Not part of the RT snapshot, whose v1 format is unchanged: the first event
    /// per key after a restore takes the reset (see RtStateSnapshot.hpp).
    PbDiscCarryLedger pb_disc_carry_;
    /// Per-(sat|signal) applied-bias ledger + translation counters.
    /// Only touched by translatePhaseBiasStep_ (the knob-on replacement for the
    /// reset / carry reactions).  Not part of the RT snapshot, whose v1 format is
    /// unchanged: the first cell per key after a restore has no (k−1, k) pair, so
    /// a declared one takes the reset and an undeclared one is a no-op.
    PbStepTranslateLedger pb_step_translate_;
    /// Per-(sat|signal) hold-generation memory + the ignore-vs-refloat decision +
    /// counters.  Only touched by reactToPbHold_, and only for entries
    /// carrying a nonzero generation, so an unheld product never reaches it.  Not
    /// part of the RT snapshot, whose v1 format is unchanged: a restored
    /// consumer's first held entry per key is a first sighting, which re-seats the
    /// memory without a reset, and the producer's own hold state cold-starts on
    /// its own resume.
    PbHoldLedger pb_hold_;
    /// Presence edges of held keys.  Counted on every consumer of a held
    /// product; the reaction to them is gated by processing.ssr_pb_hold_presence_flip.
    PbHoldPresenceCounters pb_hold_presence_;

    // --- Consumer ambiguity level re-validation --------------------
    /// The windowed code levels + the two tests + the counters.  Configured once
    /// on the first armed epoch (@c amb_level_configured_); untouched, and never
    /// sampled, with @c processing.amb_level_check off.
    AmbLevelCheck amb_level_check_;
    bool          amb_level_configured_{ false };   ///< The three knobs have been resolved onto amb_level_check_ (@c GnssProcessor::RealTimeEngine::amb_level_check_).
    /// This epoch's AMB_LEVEL rows; cleared at the top of @c processEpoch, like
    /// the CST buffers, and drained by the closed-loop harness afterwards.
    std::vector<AmbLevelEvent> amb_level_events_;
    /// This epoch's full-window evaluations, drained with the events.
    uint64_t amb_level_epoch_checks_{ 0 };

    // --- Consumer pre-update innovation screen ---------------------------
    /// The statistic, the exclusion episodes and the counters. Configured once on the
    /// first armed epoch (@c innovation_screen_configured_); untouched with
    /// @c processing.innovation_screen off. The episodes live across epochs on purpose
    /// (the streak that triggers a re-float); they are not part of the RT snapshot, so a
    /// restored consumer starts with no open episode.
    InnovationScreen innovation_screen_;
    /// The rule for satellites without their stream records: which satellites are left out, across
    /// epochs; decided only when processing.ssr_drop_unrecorded or ssr_drop_unrecorded_phase_bias is armed.
    UnrecordedSatGate unrecorded_gate_;
    /// The rule for satellites whose stamped broadcast record is not held (stamped-clock wire only): which
    /// satellites are left out across epochs, with their edges and counters (dropUnheldStamped).
    StampedRecordGate stamped_gate_;
    /// The last epoch the rule decided had no corrected solution (below the solvable floor); written
    /// by dropUnrecorded each epoch it runs, read by the closed-loop harnesses after the epoch.
    bool no_corrected_solution_{ false };
    /// Third-carrier observables removed for a missing phase-bias record (processing.ssr_drop_unrecorded_third_signal),
    /// and the satellite-epochs they belonged to; run-end telemetry only.
    long long third_signal_removed_{ 0 };
    /// Constellations whose one forced handover to a third-carrier pivot was requested (ewl_pivot_handover);
    /// run state, so the request is made once per constellation.
    std::set<std::string> ewl_pivot_requested_;
    /// Satellites whose third-signal phase is left out for an unsettled bias (band5_unsettled_response): the previous
    /// epoch's set (run state, for the edges) and the counters of the run-end line.
    std::set<std::string> band5_unsettled_prev_;
    /// The phase signals left out for an unsettled bias (processing.ssr_unsettled_phase_out): the previous epoch's
    /// keys "sat|signal" (run state, for the edges) and the counters of the run-end line.
    std::set<std::string> unsettled_phase_prev_;
    long long unsettled_phase_rows_{ 0 }, unsettled_phase_entered_{ 0 }, unsettled_phase_left_{ 0 };
    long long band5_unsettled_sat_epochs_{ 0 }, band5_unsettled_entered_{ 0 }, band5_unsettled_left_{ 0 };
    long long third_signal_sat_epochs_{ 0 };
    /// The code-bias gap response: open gaps and re-validation windows live across epochs on
    /// purpose; not part of the RT snapshot (a restored consumer starts with none open).
    /// Untouched with processing.ssr_code_bias_gap_response off.
    CodeBiasGap code_bias_gap_;
    /// The built-in user's receiver-satellite code-bias returns to the prior, by kind (run state; reset with the
    /// state manager).  Untouched unless network.closed_loop.rx_sat_code_bias is armed on the derived consumer.
    RxSatCodeBiasResets rx_sat_cb_resets_{};
    /// The phase-colour column per satellite over the run (either form): epochs, sum and sum of squares of the
    /// posterior value (m), and its last value.  Run state, read only by the run-end readout; untouched unless a
    /// colour column is armed at this user.
    struct UserColourStat {
        long long n{ 0 };                                   ///< Epochs carried.
        double sum{ 0.0 }, sumsq{ 0.0 }, last{ 0.0 };       ///< Over the epochs carried (m).
        long long n_held{ 0 };                              ///< Of those, epochs whose solution was held.
        double sum_held{ 0.0 }, sumsq_held{ 0.0 };          ///< Over the held epochs (m).
    };
    std::map<std::string, UserColourStat> user_colour_stats_;
    /// The pre-update gross-error test: the exclusion episodes (run state, so the edges and the
    /// closure are per run; not part of the RT snapshot), the run counters and the lazily opened
    /// trace.  Untouched with processing.gross_row_test off.
    gross_row::GrossRowEpisodes gross_row_episodes_;
    gross_row::GrossRowCounters gross_row_counters_;
    std::ofstream gross_row_trace_;
    bool gross_row_trace_tried_{ false };   ///< The trace's open was attempted (once per run).
    /// The user's three-carrier test: satellite -> arc state; its run counters; its processed-epoch index; the
    /// small cross-section pool of its cold form (the last epochs' tested and passed steps, satellite by satellite).
    /// Untouched with estimation.cycle_slip.three_carrier_m off.
    std::map<std::string, ThreeCarrierArc> tc_arcs_;
    CrossSectionSmallPool tc_small_pool_;
    ThreeCarrierCounters tc_counters_;
    long long tc_epoch_idx_{ 0 };
    /// The user's geometry-free jump test (card GFU): satellite -> arc state (the network's type); the small
    /// cross-section pools of its two terms' cold form; its run counters and processed-epoch index; its resets.
    /// Untouched with estimation.cycle_slip.gf_jump_m off.
    std::map<std::string, GfArcJumpArc> gfu_arcs_;
    CrossSectionSmallPool gfu_pool_[kGfJumpUserTerms];
    GfJumpUserCounters gfu_counters_;
    long long gfu_epoch_idx_{ 0 };
    SlipResetWatch gfu_resets_;
    /// What the satellite's other phases say to a flag.  Untouched with estimation.cycle_slip.gf_jump_witness off.
    GfJumpWitness gfu_witness_;
    /// The user's pair-step test: the test, and its resets.  Untouched with estimation.cycle_slip.pair_step_cyc at 0.
    PairStepDetector pair_steps_;
    SlipResetWatch pair_step_resets_;
    /// The wind-up restart response armed by the waiting queue (@ref armWindUpRestartResponse).
    bool wu_restart_by_queue_{ false };
    /// The restart response's and the walk's counters.  Untouched unless armed (the walk runs only on a skip).
    WindUpRestartCounters wu_restart_counters_{};
    bool        code_bias_gap_configured_{ false };   ///< The knobs have been resolved onto code_bias_gap_.
    bool             innovation_screen_configured_{ false };   ///< The knobs have been resolved onto innovation_screen_ (@c GnssProcessor::RealTimeEngine::innovation_screen_).
    /// Generations of the two selected ambiguity signals at the last ALC sample.
    /// StateManager assigns unique IDs across births, resets and translations,
    /// so this also detects a signal-pair change or removal/rebirth of a key.
    /// Kept across deferred epochs and missing observations; never snapshotted.
    std::map<std::string, std::pair<uint64_t, uint64_t>> amb_level_generations_;
    /// Last observed network-producer epoch-status state from the SSR store's
    /// heartbeat surface (RTA-10; nullopt = never seen).  Edge trigger for the
    /// one-shot transition log (ok→withheld_sigma0 etc.): the first sighting
    /// logs once, then only changes log.  Absent heartbeats (live RTCM streams,
    /// pre-RTA-10 products, network.emit_epoch_status_record off) never log, so
    /// the console output for such content is byte-identical.  Gating
    /// measurement usage on producer status is out of scope here (RTF-9).
    std::optional<NetworkProducerStatus::State> last_producer_status_;
    double    prev_tow_{ 0.0 };
    GnssTime  prev_epoch_time_{ 0, 0.0 };
    /// Spacings of the epochs accepted so far.  With @c processing.data_gap_tolerance_s
    /// at 0 the data-gap threshold is 1.5 times their median, at least 1 s; see
    /// stepTimeAndDetectGap (@c GnssProcessor::RealTimeEngine::stepTimeAndDetectGap).
    EpochCadence epoch_cadence_;
    uint64_t  backlog_warn_ctr_{ 0 };          ///< Throttle counter for the obs-backlog warning (every Nth lagging epoch).

    /// Persistent RTCM parser (RTB-1(a)): one per engine, reused for every
    /// frame from every stream (primary / corrections / ephemeris share the
    /// GPS timeline).  Persistence keeps the parser's stream-time tracker
    /// continuous, so mod-week epoch fields are promoted by nearest continuation
    /// to the last decoded epoch instead of re-anchoring on the host clock every
    /// frame.  clear() runs at
    /// the top of feedRtcmFrame (outputs are per-frame; the tracker survives).
    RtcmParser                      rtcm_parser_;

    /// MSM lock-time history for the LLI 0x1 derivation at epoch assembly
    /// (RTB-3; armed by realtime.msm_lli_from_locktime).  Station key "": this
    /// engine serves one rover; the multi-station front-end
    /// (NetworkStreamFrontEnd) keys its own tracker per station.
    LockTimeTracker                 lock_time_tracker_;

    // Observation buffer for epoch assembly from streaming frames.
    GnssTime                        pending_epoch_time_{ 0, 0.0 };
    std::vector<RinexObservation>   pending_obs_;

    // Receipt stamps for receive→process latency accounting (RTB-1(b)).
    // pending_* tracks the first frame that contributed observations to the
    // epoch being assembled; processing_* is copied for the epoch handed to
    // processEpoch (valid only on the RTCM assembly path; direct feeds and
    // held-epoch re-drains have no stamp).  Diagnostics only.
    std::chrono::steady_clock::time_point pending_epoch_receipt_{};
    bool                            pending_epoch_receipt_valid_{ false };
    std::chrono::steady_clock::time_point processing_epoch_receipt_{};
    bool                            processing_epoch_receipt_valid_{ false };

    // --- obs↔SSR sync (processing.enable_obs_ssr_sync) ---
    // A complete obs epoch deferred because it ran ahead of the SSR coverage
    // horizon (freshest SSR content epoch + ssr_max_age).  Keep-latest: a newer
    // held epoch overwrites the older one (skip-to-latest semantics).  Drained by
    // drainHeldObs() when an SSR push advances the horizon.  Empty on every
    // non-sync run, so the feature is fully inert unless enabled.
    std::vector<RinexObservation>   held_obs_;
    GnssTime  held_epoch_time_{ 0, 0.0 };       ///< Epoch time of held_obs_ (diagnostics).
    double    sync_hold_since_s_{ 0.0 };        ///< Wall-clock GPS sec the current hold run began (0 = not holding).
    bool      sync_outage_{ false };            ///< Latched once a hold exceeds the max-hold budget; cleared when SSR re-covers obs (degraded passthrough while set).
    bool      processing_synced_epoch_{ false };///< True while draining a held epoch; bypasses skip-to-latest (the held epoch is the intended SSR-aligned target).
    bool      draining_final_{ false };         ///< True during flush(); bypasses both the obs↔SSR hold and skip-to-latest so the final epoch is never lost.
    uint64_t  sync_hold_warn_ctr_{ 0 };         ///< Throttle for the obs↔SSR hold debug line.
};

} // namespace GnssProcessor
