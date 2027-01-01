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
 *
 * Layout: the public interface; then, private, the seams of an epoch in the order in which they run, each group with
 * the sources it stands in; the seams of initialize(), of the user's cadence and of the RTCM input; the run-end lines;
 * the members by subject.  A private function's reasons and parameters stand at its definition, a feature's run state
 * is one struct in the feature's own header.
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
#include "sbf/SubframeAssembler.hpp"
#include "filter/StateManager.hpp"
#include "logging/TraceLogger.hpp"
#include "math/WlsEstimator.hpp"
#include "math/TimeUtils.hpp"
#include "products/SsrCorrectionStore.hpp"   // SsrCorrectionStore + NetworkProducerStatus (RTA-10)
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
#include "realtime/ThreeCarrierUser.hpp"       // The user's three-carrier test: its run state
#include "slip/GfJumpWitness.hpp"              // What the satellite's other phases say to a geometry-free flag
#include "slip/PairStepDetector.hpp"           // The user's step test on two phases of one frequency
#include "slip/SlipResetWatch.hpp"             // What a slip test's resets met
#include "realtime/PhaseBiasStep.hpp"         // The reactions to a phase-bias step: their three ledgers
#include "realtime/DatumHold.hpp"              // The keep-holds check of a datum change (card DHH)
#include "realtime/WindUpRestartResponse.hpp"  // The response to a wind-up accumulator restart
#include "realtime/MarkKeep.hpp"               // The keep check of a single-satellite mark (card SMK)
#include "realtime/OutputAge.hpp"              // The age of every output row in a live rehearsal (network.pace.*)
#include "realtime/ObsEpochBuffer.hpp"         // The user's buffer between two network epochs (card U1S)
#include "realtime/PhaseCarry.hpp"             // The user's 1 s carry: anchor, rows, solve, trace rows (card U1S)
#include "realtime/UnsettledFloat.hpp"         // The float kept through a satellite's unsettled time
#include "realtime/DeclaredRoster.hpp"       // The producer's declared signal roster as the user reads it
#include "realtime/DeclaredLevelStep.hpp"    // The answer to a declared code-level step: its run state
#include "realtime/RtStateSnapshot.hpp"      // The filter-state snapshot and the outcome of a staged restore
#include "realtime/EphemerisJumpLedger.hpp"  // Last-used broadcast record per satellite, range-jump test
#include "realtime/ConsumerSatTrace.hpp"     // Per-satellite consumer readout row
#include "realtime/ArObserve.hpp"            // Observe-mode integer search: rows, counters, wire chain context
#include "realtime/UserColourStat.hpp"       // The run statistics of the user's phase-colour column
#include "realtime/DetachedHold.hpp"         // The detached hold and the bar on fixing: their run state
#include "realtime/EpochAdmission.hpp"       // What decides whether an epoch is processed: its run state
#include "realtime/RtcmIngest.hpp"           // The RTCM input: parser, lock times, the epoch being put together
#include "realtime/FloatPhaseScale.hpp"      // The receiver's own phase factor on float satellites' phase rows
#include "realtime/NetworkIonoConstraint.hpp" // The network's slant ionosphere read from a network run's traces (iono_file)
#include "realtime/VirtualObservation.hpp"    // What a receiver without errors would observe
#include "realtime/NetworkRegionalWire.hpp"   // The regional pair from the wire, the wet-delay seed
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
#include <string_view>
#include <vector>

namespace GnssProcessor {

struct NetworkProductRecord;   // products/NetworkProductIO.hpp (the wire source's records, card NIW)
class SbfParser;               // sbf/SbfParser.hpp (one decoded SBF block)
struct TurboEditEpoch;         // realtime/TurboEditEpoch.hpp (what the TurboEdit step decided at one epoch)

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
     * @brief Out-of-line (RealTimeEngine.cpp): the destruction of the owned components is compiled once, there.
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
    void seedRtcmTimeAnchor(double gps_s) { ingest_.parser.seedTimeAnchor(gps_s); }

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
     * @brief What a receiver without clock error, bias and noise would observe at the engine's a priori position
     *        (RealTimeEnginePredict.cpp).
     *
     * Uses the correction store as it stands, the network's slant ionosphere (@c network.closed_loop.iono_file) and its
     * wet delay (@c network.closed_loop.zwd_prior); both must be on.  The filter does not run and is not changed.
     *
     * @param wanted One observation record per satellite asked for, with the signals asked for.  Their values are read
     *        for the first guess of the emission time only: codes of a plausible size (2.3e7 m).  All of one epoch.
     * @return One entry per satellite with a usable orbit and clock, above the elevation mask; empty when the network
     *         gave no ionosphere or no wet delay for the epoch.
     */
    std::vector<PredictedSatellite> predictObservations(const std::vector<RinexObservation>& wanted);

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
    const std::vector<HeldTestTraceRow>& heldTestRows() const { return held_.test_rows; }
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
    bool fixingBarred() const { return fixing_bar_.barred; }
    /// Epochs that reached the integer step under the bar, and satellites whose holds the bar released (run totals).
    /// @return The pair (epochs, satellites).
    std::pair<long long, long long> fixingBarCounts() const { return { fixing_bar_.epochs, fixing_bar_.released_satellites }; }

    /**
     * @brief Whether AR ran at the most recent epoch that reached the estimation tail.
     *
     * @return True when the resolver was present and a float update committed at that
     *         epoch, so @ref lastArResult describes it; false otherwise.
     */
    bool lastArRan() const { return last_ar_ran_; }

    /**
     * @brief Whether AR ran at the epoch the engine was given last: @ref lastArRan, and false at an epoch that ended
     *        ahead of the fixing step.
     *
     * A user's trace and its counts ask this one, so that an epoch turned away does not show the fix of an earlier
     * epoch again.  @ref lastArRan and @ref lastArResult keep the last fixing step's result across such an epoch,
     * because the next epoch's own tests read it.
     *
     * @return True when @ref lastArResult belongs to that epoch.
     */
    bool arRanThisEpoch() const { return fixing_step_reached_ && last_ar_ran_; }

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
    void setConsumerSatTrace(bool on) { consumer_trace_.armed = on; }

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
        regional_.records = records;
        regional_.statuses = statuses;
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
    const std::vector<ConsumerSatRow>& consumerSatRows() const { return consumer_trace_.rows; }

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
    void setWireChainContext(const WireChainContext& ctx) { ar_observe_.wire_chain = ctx; }
    /**
     * @brief The declarations last set by @ref setWireChainContext.
     *
     * @return Const reference to the engine-held copy; the declare-nothing default until a
     *         context is set.
     */
    const WireChainContext& wireChainContext() const { return ar_observe_.wire_chain; }

    /**
     * @brief The observe-mode search of the epoch the most recent @c processEpoch call
     *        completed.
     *
     * Rows, summary and the integer search's own result, written by
     * observeIntegerSearch_ and read by the harness right after @c processEpoch
     * returns (the same hand-off as @ref consumerSatRows).  The buffer is cleared at the
     * top of every epoch, so an epoch that ends before the estimation tail, or whose
     * measurement update was not applied, leaves an empty epoch with @c valid false, never
     * the previous epoch's rows.  An epoch whose position-sigma gate closed is @c valid with
     * @c summary.gated and no rows.  Always empty with the mode off.
     *
     * @return Const reference to the engine-owned buffer.
     */
    const ArObserveEpoch& arObserveEpoch() const { return ar_observe_.epoch; }
    /**
     * @brief Run totals of the observe-mode search; all zero with the mode off.
     *
     * @return Const reference to the live totals, accumulated epoch by epoch.
     */
    const ArObserveCounters& arObserveCounters() const { return ar_observe_.counters; }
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
    bool maxDurationReached() const { return admission_.duration_reached; }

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
        return pb_step_.carry.counters();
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
        return pb_step_.translate.counters();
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
    const DatumHoldCounters& datumHoldCounters() const { return datum_hold_.counters; }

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
    const MarkKeepCounters& markKeepCounters() const { return mark_keep_.counters; }
    /**
     * @brief Run-end counters of the unsettled float (@c network.closed_loop.unsettled_float).  All
     *        zero, and never printed, with the key off.
     * @return Const reference to the live counters.
     */
    const UnsettledFloatCounters& unsettledFloatCounters() const { return unsettled_float_.counters; }

    // --- Consumer phase-bias hold reaction readout ----------------
    /**
     * @brief Run-end counters of the reaction to a held phase bias.  All zero on an
     *        unheld product, so a consumer can read back that the producer's hold was
     *        inert (invariant #4): @c cells == 0 on a clean wire means nothing was
     *        held, not that the hold worked.
     *
     * @return Const reference to the live counters of the hold ledger.
     */
    const PbHoldLedger::Counters& pbHoldCounters() const { return pb_step_.hold.counters(); }

    /**
     * @brief Run-end counters of the held-key presence edges.
     *
     * @return Const reference to the live counters; they only increase.
     */
    const PbHoldPresenceCounters& pbHoldPresenceCounters() const { return pb_step_.hold_presence; }

    // --- Declared signal roster at the consumer -----------
    /**
     * @brief The consumer's declaration census.  On a wire that
     *        carries no declaration (every producer before the declared roster), @c epochs_declared
     *        and @c decl_changes stay zero and every flip counts as @c flip_no_decl.
     *
     * @return Const reference to the live counters of the declared-roster consumer.
     */
    const RosterConsumerCounters& rosterConsumerCounters() const {
        return declared_roster_.counters;
    }
    /**
     * @brief The consumer's latch against the declaration, as the model counted it.
     *        @c compared 0 means no declaration reached the latch.
     *
     * @return Const reference to the counters held by the engine's PPP model.
     */
    const PppModel::DeclaredLatchCounters& declaredLatchCounters() const;

    /**
     * @brief The signals this receiver has taken, by constellation: "GPS C1C L1C C2W L2W;Galileo C1C L1C C5Q L5Q".
     * @return Every constellation whose choice is final; empty before the first.
     */
    std::string chosenSignalsText() const;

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
        return amb_level_.check.counters();
    }
    /**
     * @brief This epoch's AMB_LEVEL events (trips and refloats), for the harness to
     *        drain into @c network_events.csv.  Cleared at the top of every
     *        @c processEpoch; empty on an unarmed engine.
     *
     * @return Const reference to the engine-owned event buffer of the latest epoch.
     */
    const std::vector<AmbLevelEvent>& ambLevelEvents() const { return amb_level_.events; }
    /**
     * @brief This epoch's full-window evaluations (@c n_amb_level_checks), for the same
     *        drain.  0 on an unarmed engine and on any epoch that did not update.
     *
     * @return The number of full-window level checks run at the latest epoch.
     */
    uint64_t ambLevelEpochChecks() const { return amb_level_.epoch_checks; }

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
     * @brief Run-end counters of the pre-update gross-error test. All zero with the key off.
     *
     * @return Const reference to the live counters.
     */
    const gross_row::GrossRowCounters& grossRowCounters() const { return gross_rows_.counters; }

    /// @brief The built-in user's returns of receiver-satellite code-bias states to the prior, by kind.
    struct RxSatCodeBiasResets {
        long long wide_lane = 0;   ///< States returned by the wide-lane contradiction (ar_result.bias_reset_satellites).
        long long disc      = 0;   ///< States returned at a stream code-bias discontinuity of their (satellite, signal).
        long long flip      = 0;   ///< States returned at a stream code-bias freshness flip treated as a re-reference.
    };

    /// @brief The returns by kind of this run (tests, reports).
    const RxSatCodeBiasResets& rxSatCodeBiasResets() const { return rx_sat_cb_resets_; }

    /// @brief The counters of the user's three-carrier slip test (tests, reports).
    /// @return The test's run counters.
    const ThreeCarrierCounters& threeCarrierCounters() const { return three_carrier_.counters; }

    /// @brief The counters of the user's geometry-free jump test (tests, reports).
    /// @return The test's run counters.
    const GfJumpUserCounters& gfJumpCounters() const { return gf_jump_.counters; }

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
        if (!rt_snap_.has_last_epoch) return std::nullopt;
        return rt_snap_.last_epoch;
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

    /**
     * @brief The outcome of the one-shot staged warm resume.
     *
     * @return Const reference to the engine-held status: @c NotStaged until a restore is
     *         attempted, then @c Restored or @c Discarded (with the refusal reason).
     */
    const RtSnapshotRestoreStatus& stateSnapshotRestoreStatus() const { return rt_snap_.restore; }

    // --- The rule of the clock reaction, public for its test ------------------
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
    friend struct FixingReadoutTestAccess;  ///< Fills a fixing step's result and rows ahead of an epoch that is turned away.
    friend struct CovarianceGuardTestAccess;  ///< Hands the guard of the covariance a damaged matrix and reads its counters.
    friend struct CodeBiasGapAntennaTestAccess;  ///< Drives the code-bias gap's two seams on hand-built observations and holds.
    friend struct ReceiverTraceFilesTestAccess;  ///< Runs the steps that open trace files, of two engines in one process.
    friend struct ReceiverProductsTestAccess;  ///< Reads what a receiver's own product parser holds and its models.
    /// Convert GPS-scale time to UTC-scale time.
    static GnssTime gpsToUtcTime(const GnssTime& gps_time);

    /// Resolve the active SSR store: the injected override when set, else the
    /// process-wide singleton.  Defined in the .cpp (full type visible there).
    const SsrCorrectionStore& ssrStore() const;

    /// Re-attempts the held obs↔SSR-sync epoch after the SSR stream advances; no-op when nothing is held.
    void drainHeldObs();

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
    //     the body reads as it did in the driver.  At the cut this let a script
    //     check each body against the source it came from (docs/rt_seam_decomposition.md).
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
     * (@c admission_.prev_tow, @c first_epoch_, @c ssr_phase_bias_applied_, …); putting
     * one of those here instead would silently cold-start it every epoch.
     *
     * The fields are the values that cross a seam boundary within one epoch:
     * the eleven locals that crossed a block boundary in the pre-cut driver,
     * plus @c pb_hold_handled and @c tc_hold_rows.  A value that a single seam computes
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
        /// predict: @c admission_.prev_epoch_time and @c first_epoch_ are both clobbered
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

        /// The "sat|code" keys RealTimeEngine::reactToPbHold_ already handled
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

        bool covariance_lost{ false };       ///< @ref guardCovariance_ found the covariance not valid this epoch.
    };

    // --- Admission gates (RealTimeEngineAdmit.cpp) ---
    // The only seams that can end the epoch: false means "processEpoch returns false".
    /// Real-time obs/wall-clock lag: backlog warn, obs↔SSR hold, skip-to-latest.
    /// Returns false when the epoch is deferred (held for SSR) or dropped (stale).
    bool admitBacklogAndSync(RtEpochContext& ctx);
    /// processing.max_duration_s data-time cutoff; latches @c admission_.duration_reached.
    bool gateMaxDuration(RtEpochContext& ctx);
    /// Time step and gap detection; fills the context's time step, gap flag and aiding capture.  False on a duplicate
    /// epoch.
    bool stepTimeAndDetectGap(RtEpochContext& ctx);
    /// Corrections-ready startup gate: defers all estimation until its floors are met or it times out.  False while
    /// deferring.
    bool gateCorrectionsReady(RtEpochContext& ctx);

    // --- Before the model: what the stream declares and covers (RealTimeEngineSsrBreaks.cpp,
    // RealTimeEngineCodeBiasGap.cpp) ---
    /// Reads the producer's declared signal roster once per epoch, before computeModels, and hands it to the latch.
    void refreshDeclaredRoster_();
    /// Before computeModels, while a constellation's signals are undecided: hands the latch the (satellite, signal) pairs
    /// whose code or phase bias is on the stream.  No-op unless network.closed_loop.code_latch_bias_coverage.
    void refreshLatchBiasCoverage_(const std::vector<RinexObservation>& obs);

    // --- Measurement-set conditioning (RealTimeEnginePrepare.cpp; the unrecorded satellites
    // RealTimeEngineUnrecorded.cpp, the gross rows RealTimeEngineGrossRows.cpp) ---
    /// Leaves out every satellite whose stamped broadcast record is not held (stamped-clock wire only).
    void dropUnheldStamped(RtEpochContext& ctx);
    void dropBroadcastGrade(RtEpochContext& ctx); ///< Drop broadcast-grade sats from the precise solution.
    /// Leave out sats without their stream records (processing.ssr_drop_unrecorded, ssr_drop_unrecorded_phase_bias).
    void dropUnrecorded(RtEpochContext& ctx);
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
    /// The solvable floor's teardown: prunes every ambiguity and ionosphere state and the bookkeeping that names them.
    void pruneSatelliteStatesForNoSolution_(const std::string& epoch_prefix,
                                            const std::set<std::string>& in_view);
    /// The pre-update gross-error test of each satellite's code (processing.gross_row_test).
    void testGrossRows_(RtEpochContext& ctx);
    /// What the response and the trace need of a satellite besides its inputs (RealTimeEngineGrossRows.cpp).
    struct GrossRowSatFacts;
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
    /// WLS clock seed; runs only with a receiver clock state (not BSSD; see regaugeBssd).
    void seedClockFromWls(RtEpochContext& ctx);
    /// State the third signals' phases less accurate (filter.measurement_noise.third_signal_phase_sigma_scale; inert at 1).
    void weakenThirdSignalPhases(RtEpochContext& ctx);
    /// BSSD code/phase re-gauge; BSSD only, so mutually exclusive with the above.
    void regaugeBssd(RtEpochContext& ctx);

    // --- Slip detection / repair (RealTimeEngineSlipQc.cpp; TurboEdit RealTimeEngineTurboEdit.cpp) ---
    /// MW / TurboEdit / soft-LLI-bridge cycle-slip detection and repair, run
    /// after the KF predict and before the measurement update.
    void detectAndRepairSlips(RtEpochContext& ctx);
    /// Whether @p sat is the between-satellite reference of its constellation; false when undifferenced.
    bool isBssdPivot_(const std::string& sat) const;
    /// The TurboEdit repair and the soft-LLI bridge's resolution; returns at once with estimation.cycle_slip.turbo_edit
    /// off.
    void turboEditStep_(const RtEpochContext& ctx, const std::vector<MwSlipResult>& slip_results,
                        double epoch_now_s, TurboEditEpoch& out);
    /// The default ambiguity reset: each loss of lock that the bridge did not restore, and each pair slip that neither
    /// the TurboEdit step nor the three-carrier test's code-outlier rule withholds from it.
    void resetMandatedSlips_(const RtEpochContext& ctx, const std::vector<MwSlipResult>& slip_results,
                             double epoch_now_s, const TurboEditEpoch& te,
                             const std::map<std::string, ThreeCarrierLinkEpoch>& tc_link,
                             std::set<std::string>& tc_mw_sats);

    // --- The slip tests it calls (RealTimeEngineThreeCarrier.cpp; RealTimeEngineGfJump.cpp) ---
    /// The three-carrier test, test stage: the step of each GPS satellite with phase on bands 1, 2 and 5.
    void threeCarrierTest_(RtEpochContext& ctx, std::map<std::string, ThreeCarrierLinkEpoch>& out);
    /// The three-carrier test, response stage: resets, holds and events.
    void threeCarrierRespond_(RtEpochContext& ctx, const std::map<std::string, ThreeCarrierLinkEpoch>& tc,
                              const std::set<std::string>& mw_sats);
    /// Adds the phase rows that the three-carrier test holds to the update's exclusions, a reference satellite's
    /// excepted.
    void addThreeCarrierHoldExclusions_(const RtEpochContext& ctx, std::set<std::string>& excluded);
    /// The geometry-free jump test, test stage: the geometry-free and Melbourne-Wubbena steps of each GPS satellite.
    void gfJumpTest_(RtEpochContext& ctx, std::map<std::string, GfJumpUserLinkEpoch>& out);
    /// The geometry-free jump test, response stage: a flag resets the satellite's L1 and L2 ambiguities, unless
    /// estimation.cycle_slip.gf_jump_witness finds its other phases unbroken.  Returns the satellites reset.
    std::set<std::string> gfJumpRespond_(RtEpochContext& ctx, const std::map<std::string, GfJumpUserLinkEpoch>& gf,
                                         const std::set<std::string>& mw_sats);
    /// One epoch after a reset was withheld: resets the satellites of which a phase broke after all.
    void gfJumpLateResets_(const RtEpochContext& ctx, const std::map<std::string, GfJumpUserLinkEpoch>& gf,
                           const std::set<std::string>& mw_sats, std::set<std::string>& reset_sats);
    /// The pair-step test and its response: a step between two phases of one frequency resets the satellite's L1 and L2
    /// ambiguities.
    void testPairSteps_(const RtEpochContext& ctx, const std::set<std::string>& reset_sats);
    /// What a slip test's reset of @p sat would meet.  Resets nothing.
    SlipReset slipResetMeets_(const std::string& sat, const std::set<std::string>& reset_sats) const;
    /// Resets @p signals of @p sat for a slip test; returns what the reset met.
    SlipReset resetSlippedPhases_(const std::string& sat, const std::array<std::string, 2>& signals,
                                  const std::set<std::string>& reset_sats);
    /// @brief The satellites held at the last census. @return The set, empty without integer resolution.
    const std::set<std::string>& heldSatellites_() const;

    // --- The restart of the wind-up accumulator (RealTimeEngineWindUpRestart.cpp) ---
    /// Resets the ambiguities that a restart of the wind-up accumulator concerns; no-op unless armed.
    void respondToWindUpRestarts_(RtEpochContext& ctx);

    // --- SSR datum-break reactions (RealTimeEngineSsrBreaks.cpp; the tests that keep a phase
    // RealTimeEngineKeepHolds.cpp, the phase-bias reactions RealTimeEnginePhaseBiasStep.cpp) ---
    // reactToGenerationChange runs first: it resets every ambiguity and re-inflates every receiver code-bias state.
    // resetOnPhaseBiasDisc dispatches the phase-bias variants.  The SSR reactions do nothing without SSR content.
    void reactToGenerationChange(RtEpochContext& ctx);  ///< Generation-id change → global datum break (RTA-3).
    /// Keep-holds reaction to a datum change of the network (network.closed_loop.datum_change_keep_holds).
    void reactToDatumChange_(RtEpochContext& ctx);
    /// Keep reaction to a single-satellite mark without a product step (network.closed_loop.mark_keep_unstepped).
    void keepUnsteppedMarks_(RtEpochContext& ctx);
    /// The float kept through a satellite's unsettled time (network.closed_loop.unsettled_float).
    void keepUnsettledFloat_(RtEpochContext& ctx);
    // The steps of keepUnsettledFloat_:
    struct UnsettledEpoch;   ///< The epoch's values they share (RealTimeEngineKeepHolds.cpp).
    /// The state covariance, read at the epoch's first need of it.
    void loadUnsettledCovariance_(UnsettledEpoch& e) const;
    /// One sample per satellite, its pair of signals against its history.  The last counters and flags seen move on
    /// here; the histories advance in the next step.
    void sampleUnsettledPairs_(const RtEpochContext& ctx, UnsettledEpoch& e);
    /// This epoch's corrections into the histories, and the kept satellites that left view.
    void advanceUnsettledHistories_(const UnsettledEpoch& e, const std::string& epoch_prefix);
    /// A pair whose float is not kept: counted by its reason (a step over the bound and a held pair are logged too) and
    /// left to the phase-bias reset, which comes later in the epoch.
    void resetUnsettledPair_(const UnsettledFloatVerdict& v, const std::vector<std::pair<std::string, int>>& counters,
                             const std::string& epoch_prefix);
    /// A pair whose float is kept, or settles: the covariance edit, the consumed counters and the two edges.
    void keepUnsettledPair_(const UnsettledFloatVerdict& v, UnsettledEpoch& e, const std::string& epoch_prefix);
    /// Re-expresses one step-test history in this epoch's broadcast record (see rebaseHistoryToRecord)
    /// and counts the outcome.  A no-op on a correction without a record stamp of its own.
    void rebaseStepHistory_(const std::string& sat, std::array<std::pair<double, double>, 2>& hist, int n,
                            int& hist_record, int record, double clock_coeff);
    void logProducerStatus(RtEpochContext& ctx);        ///< Producer heartbeat → one-shot transition log (RTA-10).
    /// Phase-bias discontinuity / freshness flip → ambiguity reset.
    void resetOnPhaseBiasDisc(RtEpochContext& ctx);
    /// Reaction to a held phase bias (SsrPhaseBiasEntry::hold_generation), run by resetOnPhaseBiasDisc ahead of its
    /// three reactions.
    void reactToPbHold_(RtEpochContext& ctx);
    /// In place of the reset and of the carry (processing.ssr_phase_bias_step_translate): every step of the applied
    /// bias over the bound translates the ambiguity; where that is refused (always on a between-satellite user) a
    /// declared one resets it.
    void translatePhaseBiasStep_(RtEpochContext& ctx);
    /// In place of the reset (processing.ssr_phase_bias_disc_carry): a declared step or a flip translates the
    /// ambiguity, or resets it where the carry is refused (always on a between-satellite user).
    void carryOnPhaseBiasDisc_(RtEpochContext& ctx);
    struct PhaseBiasOnWire;   ///< What the wire says of one phase bias at this epoch (RealTimeEnginePhaseBiasStep.cpp).
    /// Read it; the disc counter's memory advances here.
    PhaseBiasOnWire readPhaseBiasOnWire_(const PppObservation& obs, const std::string& code, const std::string& key,
                                         bool claimed);
    /// The flip census and its ARC row, as on the reset path; the suppression verdict is not used.
    void notePhaseBiasFlip_(const PppObservation& obs, const std::string& code, const std::string& key,
                            bool applied_now);
    /// Counts one A5 presence edge if it belongs to a held key.
    void countPbHoldPresenceEdge_(const std::string& key, bool applied_now, bool suppressed);
    /// Classifies, counts and traces one freshness flip; true when the declared roster withholds the response.
    bool noteFreshnessFlip_(const std::string& key, const std::string& sat,
                            const std::string& signal, const std::string& cons,
                            const char* domain, bool was_fresh, bool now_fresh,
                            bool on_wire, const GnssTime& t);
    void reinflateOnCodeBiasDisc(RtEpochContext& ctx);  ///< Code-bias datum re-reference → rx code-bias re-inflation.
    /// Puts the receiver-satellite code-bias state of (@p satellite, @p code) back to its prior when the stream's bias
    /// steps.
    void resetRxSatCodeBiasOnStep_(const std::string& satellite, const std::string& code, bool flip,
                                   const std::string& epoch_prefix);
    void reinflateOnClockDisc(RtEpochContext& ctx);     ///< Clock datum re-reference → scoped ISB re-inflation (A2).
    /// Answers a declared code-level step (processing.ssr_level_step_inflate).
    void reactToDeclaredLevelSteps_(RtEpochContext& ctx);
    /// Answers a broadcast-baseline jump (processing.ephemeris_jump_reseed).
    void reactToEphemerisJumps_(RtEpochContext& ctx);
    /// Re-seeds one satellite's states after a broadcast-baseline jump; returns the number of ambiguities reset.
    int reseedAfterEphemerisJump_(const std::string& sat, double jump_m);
    /// The satellites whose states a jump of @p sat re-seeds.
    static std::set<std::string> ephemerisJumpTargets(const std::string& sat, bool is_pivot,
                                                      const std::set<std::string>& state_sats);

    // --- Code-bias gap response (RealTimeEngineCodeBiasGap.cpp) ---
    // Three places of the epoch: with the reactions above, in the update, before the integer search.
    /// The gap edges of this epoch: which modelled code signals lack their code bias, on the satellites the stream
    /// corrects; no-op unarmed.
    void observeCodeBiasGaps_(RtEpochContext& ctx);
    /// Adds the code rows without their bias to the update's exclusions (mode full), a reference satellite's excepted.
    void addCodeBiasGapExclusions_(std::set<std::string>& excluded);
    /// Before the integer search: tests the holds of the satellites whose code bias returned and re-floats a satellite
    /// that fails; mode full also bars new fixes of a satellite in a gap or just out of one.  No-op unarmed.
    void revalidateCodeBiasGaps_(RtEpochContext& ctx);
    /// Write this epoch's gap events to the log and the consumer satellite trace, then clear them.
    void flushCodeBiasGapEvents_();

    // --- The update (RealTimeEngineEstimate.cpp; the innovation screen RealTimeEngineScreen.cpp) ---
    void runMeasurementUpdate(RtEpochContext& ctx);     ///< KF update with the outlier / pivot-handover rebuild loop.
    /// The receiver's own phase factor on float satellites' phase rows (float_phase_scale).
    void applyFloatPhaseScale_(RtEpochContext& ctx);
    /// Builds the epoch's first measurement pass with the innovation screen applied; false when the screen is off.
    bool screenInnovations_(RtEpochContext& ctx, std::set<std::string>& excluded);
    /// Resolve the screen's knobs from the config onto innovation_screen_ once.
    void configureInnovationScreen_();
    /// Test @p mu against the predicted covariance and return the epoch's decisions.
    /// Reads the state covariance and the screen's episode ledger; writes only the ledger.
    InnovationScreen::Outcome evaluateInnovationScreen_(const EpochMeasurement& mu);
    /// Applies @p out: log, trace, exclusions and re-floats (observe mode: log and trace only).
    void applyInnovationScreen_(const InnovationScreen::Outcome& out,
                                std::set<std::string>& excluded);
    /// Closes the epoch's post-fit screen events (filter.trace_postfit_screen); telemetry only.
    void observePostFitScreen_(RtEpochContext& ctx);
    /// Feeds the committed update's post-fit rows to the phase-factor estimator.
    void observeFloatPhaseScale_(RtEpochContext& ctx);
    void applyZwdConstraint(RtEpochContext& ctx);       ///< Soft a-priori ZWD pseudo-observation.

    // --- The network's atmosphere, after the update (RealTimeEngineNetworkAtmosphere.cpp) ---
    void applyNetworkIonoPrior(RtEpochContext& ctx);    ///< Network slant-iono BLUP prior (ionosphere-weighted).
    /// The network's slant ionosphere from a network run's traces, between-satellite rows
    /// (network.closed_loop.iono_file).
    void applyNetworkIonoFile_(RtEpochContext& ctx);
    /// The regional wire's counts of one plane epoch (card RGW, measure only).
    void countRegionalPlaneEpoch_(double gps_seconds, bool has_epoch, const IonoFileDecision& dec);
    /// One row per offered satellite of the file corrections into logs/iono_file_trace.csv (no-op when the trace is not
    /// open).
    void writeIonoFileTrace_(const GnssTime& t, const std::vector<IonoFileCorrection>& corr,
                             const std::map<std::string, IonoFileUserState>& state,
                             const std::map<std::string, double>& elevation, const IonoFileDecision& dec,
                             bool applied);
    /// The wet-delay seed from a network run's station wet delays, one row per state birth
    /// (network.closed_loop.zwd_prior "seed").
    void applyNetworkZwdPrior_(RtEpochContext& ctx);

    // --- The integers (RealTimeEngineEstimate.cpp; the observe search RealTimeEngineArObserve.cpp; the fixing bar and
    // the detached hold, estimation.ambiguity_resolution.detached_hold, RealTimeEngineDetachedHold.cpp) ---
    void resolveAmbiguities(RtEpochContext& ctx);       ///< Integer ambiguity resolution (MLAMBDA).
    /// The observe-mode integer search (network.closed_loop.ar_observe), called first by resolveAmbiguities; writes no
    /// state.
    void observeIntegerSearch_(RtEpochContext& ctx);
    /// The fixing bar of a refused product contract at the integer step: false when not barred; barred, it releases
    /// every hold at the first epoch under the bar and returns true (the caller skips the search).
    bool fixingBarredEpoch_(RtEpochContext& ctx);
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

    // --- The end of the epoch (RealTimeEngineEstimate.cpp; the ambiguity level check RealTimeEngineAmbLevel.cpp) ---
    void writeEpochTraces(RtEpochContext& ctx);         ///< Posterior extract, epoch log line, trace-logger sweep.
    /// The phase-colour column's run statistics (writeEpochTraces).
    void accumulateUserColourState_(bool held);
    /// Re-validates the float ambiguities against their own code level (processing.amb_level_check); refloats in act
    /// mode.
    void checkAmbiguityLevel_(RtEpochContext& ctx);
    /// Restart @p sat's level window because a reaction wrote its ambiguity this
    /// epoch.  No-op unless the check is armed.
    void noteAmbLevelDisturbed_(const std::string& sat);

    // --- Observability, between the steps above (RealTimeEngineSsrDiag.cpp) ---
    void logSsrCoverage(RtEpochContext& ctx);    ///< Per-epoch SSR coverage summary line.
    void traceSsrConsumer(RtEpochContext& ctx);  ///< Consumer-side SSR-application CSV (L10).
    /// Harvests this epoch's rows of the per-satellite readout, after the update and AR; no-op unless armed.
    void traceConsumerSat_(RtEpochContext& ctx);
    /// Records what a reaction did to @p key ("<sat>|<signal>" or "<sat>|CLK"; "<sat>|LVL" and "<sat>|EPH", which no
    /// row reads) for this epoch's rows; no-op unless armed.
    void noteConsumerSatEvent_(const std::string& key, const char* action);
    /// The covariance audit's checkpoint after the step named @p step (processing.cov_audit); measure-only.
    void auditCovariance_(const char* step);

    // --- The judgment of the covariance (RealTimeEngineCovariance.cpp) ---
    /// Counters of @ref guardCovariance_, for the run-end line.
    struct CovarianceGuardCounters {
        long long epochs{ 0 };                ///< Epochs with a covariance that was not valid at either step.
        long long before_integers{ 0 };       ///< Of them, those lost before the integer step.
        long long in_a_row{ 0 };              ///< Such epochs in a row up to now.
        long long longest_run{ 0 };           ///< The most in a row: a source that comes back every epoch.
        long long widened{ 0 };               ///< Answers: the rounding's size added to the ambiguities.
        long long restarted{ 0 };             ///< Answers: satellites started anew.
        long long satellites_restarted{ 0 };  ///< Satellites of those answers.
        long long restarted_whole{ 0 };       ///< Answers: the whole covariance started anew.
    };
    CovarianceGuardCounters covariance_guard_;
    /// Where in the epoch the covariance is judged.
    enum class CovarianceGuardStep {
        BeforeIntegers,   ///< After the updates, before the integer step: a held integer outlives the epoch.
        EndOfEpoch        ///< After the last step that writes the covariance.
    };
    /// Judge the whole covariance and answer one that is not valid (@ref answerLostCovariance_).  Reads only when it is
    /// valid.
    void guardCovariance_(RtEpochContext& ctx, CovarianceGuardStep step);
    /// Widen the ambiguities by the rounding's size, or start satellites anew, or the whole filter.
    /// @param largest_read The largest variance that an update of the epoch has read (m^2).
    void answerLostCovariance_(const RtEpochContext& ctx, double largest_read);
    /// Start the satellites anew that carry a loss, one after the other, until @p P is valid.
    /// @return False when a state that belongs to no satellite carries it; nothing is changed then.
    bool restartWeakSatellites_(const RtEpochContext& ctx, Eigen::MatrixXd P, const std::vector<std::string>& labels);
    /// Forget the held pairs of every satellite, and mark each ambiguity in the satellite table as started anew.
    void forgetAllHeldPairs_();
    /// The satellite table's key ("G05|L1C") of an ambiguity state; empty for another state.
    std::string guardEventKey_(Eigen::Index state) const;

    // --- RT filter-state snapshot (RealTimeEngineStateSnap.cpp) ---
    // The consumer-side warm start, armed by realtime.state_snapshot_path: with the path empty the load, the restore
    // and the cadence write do nothing.  writeStateSnapshotTo uses the harvest and the fingerprint without the path.
    void loadStateSnapshotStaged_();                    ///< Parse + stage the snapshot file (initialize tail).
    /// One-shot: age/fingerprint gate, layout rebuild, wholesale x/P + baselines restore.
    void applyStagedStateSnapshot_(RtEpochContext& ctx);
    void writeStateSnapshot_(RtEpochContext& ctx);      ///< Cadence-gated atomic snapshot write.
    /// Harvests the live filter memory into @p out, stamped at @p at; false with @p why when the layout cannot be
    /// written.
    bool harvestStateSnapshot_(RtStateSnapshot& out, const GnssTime& at,
                               const std::string& epoch_prefix, std::string* why);
    uint64_t rtSnapshotFingerprint_() const;            ///< FNV-1a over the state-meaning config facts.

    // =====================================================================
    // initialize() seams (RealTimeEngineInit.cpp)
    // =====================================================================
    // Construction phase, run once before any frame is decoded.  The order is a dependency chain (that file's banner);
    // seedInitialState() must follow initProcessingComponents().

    void armSsrStoreOptions();          ///< Leap-second override + the opt-in process-wide SSR store policies.
    /// Product/RINEX parsers, antenna seeding, product load + cache. False on cache failure.
    /// Reads the product files only when no earlier load of this process has filled the ProductCache.
    bool initProducts();
    void initStateManagerAndApriori();  ///< StateManager + the coarse a-priori position seed.
    /// Models, filter, aiding, WLS, slip detectors + the "not wired into RT" warnings.
    void initProcessingComponents();
    /// Fills the wire sources' tables and events from the product records, once.
    void buildRegionalWire_();
    /// Logs the regional pair's end once (card RGW: a changed K block or S posture).
    void logRegionalPairEnd_();
    /// Reads the network run's traces when network.closed_loop.iono_file is on (throws on a failed read).
    void initNetworkIonoFile_();
    /// Reads the network run's station wet delays when network.closed_loop.zwd_prior is "seed" (throws on a failed read
    /// or a troposphere posture unlike the user's).
    void initNetworkZwdPrior_();
    /// The cadence and the 1 s carry (card U1S): opens the carry traces under "network_epochs" (throws with obs-SSR
    /// sync on).
    void initCarry_();
    void initAmbiguityResolver();       ///< MLAMBDA resolver setup.
    /// The receiver class's error scales of the fixing-gate forms from the header's receiver type (silent unless a form
    /// is armed).
    void applyReceiverClassScales(AmbiguityResolverConfig& ar_config) const;
    void seedInitialState();            ///< initializeState + the Earth-centred a-priori fallback.
    void initTraceLoggers();            ///< TraceLogger, the L10 SSR-consumer trace, slip traces.
    /**
     * @brief Opens a trace file of this engine in logs/: the one place where the engine does so by a name of its own.
     *
     * Under a configuration that writes no trace files (@ref GnssConfig::writesTraceFiles) nothing is opened or
     * created, and the stream is left failed, as after a file that cannot be opened: its writers test it.
     *
     * @param out    The stream.
     * @param name   The file's name in logs/.
     * @param cannot The warning up to the path (@ref openTraceFile).
     * @param header The file's first lines, line ends included.
     * @return Whether the file is open.
     */
    bool openTrace_(std::ofstream& out, std::string_view name, std::string_view cannot, std::string_view header);

    // =====================================================================
    // The user's cadence and 1 s carry (RealTimeEngineCarry.cpp, card U1S)
    // =====================================================================

    /// Whether @p t is one of the network's epochs (a 30 s grid until the settings are read).
    bool isNetworkEpoch_(const GnssTime& t) const;
    /// Under "every_epoch": warns once when the observations come faster than the network's interval.
    void cadenceGuard_(const std::vector<RinexObservation>& obs);
    /// The buffer's bound: the outage bound or the handover's wait, whichever is longer, plus one interval, so a
    /// network epoch waiting for its records is never folded before it is decided.
    double cadenceBufferKeep_() const;
    /// Which satellites the carry may still use at @p obs: loss of lock, a missing second, the geometry-free step; the
    /// exits go into @p row.
    void carryContinuity_(const std::vector<RinexObservation>& obs, CarryOutputRow& row);
    struct CarryModelValue;   ///< The model terms the carry differences (RealTimeEngineCarry.cpp).
    /// The filter's model terms of one satellite at @p st; false when the geometry cannot be computed.
    bool carryModel_(const RinexObservation& o, const CarryPair& p, const PppState& st,
                     CarryModelValue& out) const;
    /// The position at @p obs carried from the anchor @p a by its phase differences; @p model_failed counts, @p exited
    /// names the satellites that left.
    CarrySolution carryFrom_(CarryAnchor& a, const std::vector<RinexObservation>& obs, Eigen::Vector3d& x,
                             int& model_failed, std::vector<std::string>* exited);
    /// The anchor of an update at the time of @p epoch (the taken epoch); alive only the satellites without a break
    /// after that time.
    void carryAnchor_(const std::vector<RinexObservation>& epoch);
    /// The clocks' motion since the anchor put on the anchor's end of the rows (carry.clock_each_second), counted when
    /// @p counted.  Returns, per satellite with its own motion, the epoch of its record (continuous GPS seconds).
    std::map<std::string, double> carryClocks_(CarryAnchor& a, const std::map<std::string, const RinexObservation*>& now,
                                               std::map<std::string, CarryModelValue>& at_anchor, bool counted);
    /// One row of closed_loop_carry_spans.csv for each older anchor carried to @p obs (trace_spans only).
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

    // =====================================================================
    // feedRtcmFrame() seams (RealTimeEngineIngest.cpp)
    // =====================================================================
    // The observation-buffering loop and the broadcast-ephemeris push stay in the driver (that file's banner).

    /// Push decoded SSR records under the per-stream RTA-8(b) accept policy.
    /// @return the number of records the policy dropped (never pushed).
    std::size_t ingestSsrRecords(RtcmParser& parser, SsrAcceptPolicy accept);
    /// Per-frame SSR / ephemeris ingest counters + the obs↔SSR drain trigger.
    void logRtcmIngestCounters(RtcmParser& parser, std::size_t n_ssr_dropped);
    /// RTCM 1005/1006 reference-station ARP → filter a-priori seed (RTA-12(3) gated).
    void seedAprioriFromStationCoords(RtcmParser& parser);
    /// A decoded SBF block's ephemeris and subframes into the live store.
    void ingestSbfNavigation_(const SbfParser& parser);

    // =====================================================================
    // Run-end lines: one function a subject, in the file of its subject
    // =====================================================================
    // logUserRunEndReport (RealTimeEngineRunEnd.cpp) calls the first group in this order, with the public
    // logArObserveSummary before logArFixQualitySummary; flush() has an order of its own.  The tag says where a line
    // comes from ("end of run", "closed loop", "end of replay").  A part that is not armed, or has met nothing, prints
    // nothing; logArFixQualitySummary and logReinflateSummary always print.
    void logRosterConsumerSummary(const char* tag) const;    ///< The declared signal roster: both censuses.
    void logPbHoldPresenceSummary(const char* tag) const;    ///< The presence edges of held phase-bias keys.
    void logInnovationScreenSummary(const char* tag) const;  ///< The innovation screen.
    void logStampedRecordSummary(const char* tag) const;     ///< Stamped records not held; the tests' record changes.
    void logGrossRowTestSummary(const char* tag) const;      ///< The pre-update gross-error test.
    void logCodeBiasGapSummary(const char* tag) const;       ///< The code latch's coverage, the code-bias gap response.
    void logCarrySummary(const char* tag) const;             ///< The cadence and the 1 s carry.
    void logCovAuditSummary(const char* tag) const;          ///< The covariance audit.
    void logCovarianceGuardSummary(const char* tag) const;   ///< The guard of the covariance; silent unless it acted.
    void logRxSatCodeBiasSummary(const char* tag) const;     ///< The receiver-satellite code-bias states.
    void logThreeCarrierSummary(const char* tag) const;      ///< The three-carrier slip test.
    void logGfJumpSummary(const char* tag) const;            ///< The geometry-free jump test.
    void logPairStepSummary(const char* tag) const;          ///< The pair-step test.
    void logWindUpRestartSummary(const char* tag) const;     ///< The wind-up restart response, the accumulator's walk.
    void logUnrecordedGateSummary(const char* tag) const;    ///< Satellites without their stream records.
    void logArFixQualitySummary(const char* tag) const;      ///< The filter, the integer resolver, the parts it calls.
    void logReinflateSummary(const char* tag) const;         ///< The state re-inflations, the declared level steps.
    void logDatumHoldSummary(const char* tag) const;         ///< The keep-holds reaction to a datum change.
    void logMarkKeepSummary(const char* tag) const;          ///< The keep reaction to a single-satellite mark.
    void logUnsettledFloatSummary(const char* tag) const;    ///< The float kept through unsettled time.
    void logAmbLevelCheckSummary_(const char* tag);          ///< The ambiguity level check.
    void logPbStepTranslateSummary_(const char* tag);        ///< The translation of every phase-bias step.
    void logPbDiscCarrySummary_(const char* tag);            ///< The carry of a declared phase-bias step.
    void logEphemerisJumpSummary_(const char* tag) const;    ///< The broadcast-baseline jumps.
    // Called by logArFixQualitySummary, in this order:
    void logRegionalWireRunEnd_(const char* tag) const;      ///< The regional wire, the plane's and the seed's tables.
    std::string detachedHoldRunEndLine() const;              ///< The detached hold.
    void logUserColourStateSummary_(const char* tag) const;  ///< The phase-colour column per satellite.
    // Called by flush() and not by the report; the two mismatch counts also every 300 epochs:
    void logPbHoldSummary_(const char* tag);                 ///< The reaction to held phase biases.
    void logBiasAttrMismatchSummary(const char* tag);        ///< SSR bias attribute mismatches.
    void logOrbitEchoMismatchSummary(const char* tag);       ///< Orbit/clock coherence-echo mismatches.

    GnssConfig&  config_;
    LogManager&  log_manager_;

    // --- The processing components (the same as Application's, but owned here) ---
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

    // --- The estimate and the run ------------------------------------------------
    PppState ppp_state_{};
    Eigen::Vector3d initial_position_{ 0.0, 0.0, 0.0 };
    uint64_t  epoch_count_{ 0 };
    bool      first_epoch_{ true };

    // --- The input: the receiver's stream, and which epochs are processed --------
    RtcmIngestState ingest_;   ///< The RTCM input: the parser, the lock times, the epoch being put together.
    /// Assembles broadcast ephemeris from raw SBF nav subframes (GPSRawCA/
    /// GALRawINAV/BDSRaw); persistent across blocks, feeds LiveEphemerisStore.
    SubframeAssembler                    subframe_assembler_;
    EpochAdmissionState admission_;   ///< What decides whether an epoch is processed (RealTimeEngineAdmit.cpp).
    /// Logged once when the a-priori is taken from PVTGeodetic.
    bool apriori_seeded_from_pvt_{ false };
    /// Logged once when the a-priori is taken from an RTCM 1005/1006 station ARP.
    bool apriori_seeded_from_station_{ false };
    /// Warned once that a decoded 1005/1006 ARP failed the realtime.arp_blunder_gate_m cross-check against the existing
    /// a-priori or the configured reference position (RTA-12(3)).
    bool arp_blunder_warned_{ false };

    // --- The user's cadence and the 1 s carry ------------------------------------
    UserCadenceState cadence_;   ///< The user's cadence: its settings, the epochs' buffer, the guard.
    UserCarryState   carry_;     ///< The 1 s carry between two updates.
    /// The age of every output row in a live rehearsal (logs/output_age.csv; armed by the live path only).
    OutputAgeTrace output_age_;

    // --- The SSR stores this engine reads, and what it last saw there ------------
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
    /// Last observed network-producer epoch-status state from the SSR store's
    /// heartbeat surface (RTA-10; nullopt = never seen).  Edge trigger for the
    /// one-shot transition log (ok→withheld_sigma0 etc.): the first sighting
    /// logs once, then only changes log.  Absent heartbeats (live RTCM streams,
    /// pre-RTA-10 products, network.emit_epoch_status_record off) never log, so
    /// the console output for such content is byte-identical.  Gating
    /// measurement usage on producer status is out of scope here (RTF-9).
    std::optional<NetworkProducerStatus::State> last_producer_status_;
    DeclaredRosterState declared_roster_;   ///< The producer's declared signal roster, as this user reads it.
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
    /// Warned once that network code biases are consumed while estimate_ifb is off (no rx code-bias state to absorb a
    /// datum re-reference; A5).
    bool warned_ssr_cb_no_ifb_{ false };

    // --- Which satellites and rows enter the update ------------------------------
    /// The rule for satellites without their stream records: which satellites are left out, across
    /// epochs; decided only when processing.ssr_drop_unrecorded or ssr_drop_unrecorded_phase_bias is armed.
    UnrecordedSatGate unrecorded_gate_;
    /// The last epoch the rule decided had no corrected solution (below the solvable floor); written
    /// by dropUnrecorded each epoch it runs, read by the closed-loop harnesses after the epoch.
    bool no_corrected_solution_{ false };
    SignalRuleState signal_rules_;   ///< The rules that leave out single signals (dropUnrecorded).
    /// The rule for satellites whose stamped broadcast record is not held (stamped-clock wire only): which
    /// satellites are left out across epochs, with their edges and counters (dropUnheldStamped).
    StampedRecordGate stamped_gate_;
    /// The pre-update gross-error test: the exclusion episodes (run state, so the edges and the
    /// closure are per run; not part of the RT snapshot), the run counters and the lazily opened
    /// trace.  Untouched with processing.gross_row_test off.
    gross_row::GrossRowState gross_rows_;
    /// The innovation screen before the update: the statistic, the exclusion episodes and the counters. Configured
    /// once on the first armed epoch (@c innovation_screen_configured_); untouched with
    /// @c processing.innovation_screen off. The episodes live across epochs on purpose
    /// (the streak that triggers a re-float); they are not part of the RT snapshot, so a
    /// restored consumer starts with no open episode.
    InnovationScreen innovation_screen_;
    bool innovation_screen_configured_{ false };   ///< The knobs have been resolved onto innovation_screen_.
    /// The code-bias gap response: open gaps and re-validation windows live across epochs on
    /// purpose; not part of the RT snapshot (a restored consumer starts with none open).
    /// Untouched with processing.ssr_code_bias_gap_response off.
    CodeBiasGap code_bias_gap_;
    bool code_bias_gap_configured_{ false };   ///< The knobs have been resolved onto code_bias_gap_.

    // --- The slip tests ----------------------------------------------------------
    /// The user's three-carrier test.  Untouched with estimation.cycle_slip.three_carrier_m off.
    ThreeCarrierUserState three_carrier_;
    /// The user's geometry-free jump test.  Untouched with estimation.cycle_slip.gf_jump_m off.
    GfJumpUserState gf_jump_;
    /// The user's pair-step test: the test, and its resets.  Untouched with estimation.cycle_slip.pair_step_cyc at 0.
    PairStepDetector pair_steps_;
    SlipResetWatch pair_step_resets_;
    /// The wind-up restart response armed by the waiting queue (@ref armWindUpRestartResponse).
    bool wu_restart_by_queue_{ false };
    /// The restart response's and the walk's counters.  Untouched unless armed (the walk runs only on a skip).
    WindUpRestartCounters wu_restart_counters_{};

    // --- The reactions to a step of the network's products or of a broadcast record ---
    PhaseBiasStepState  pb_step_;           ///< The reactions to a phase-bias step: their ledgers.
    DatumHoldState      datum_hold_;        ///< The keep-holds reaction to a datum change.
    MarkKeepState       mark_keep_;         ///< The keep reaction to a single-satellite mark.
    UnsettledFloatState unsettled_float_;   ///< The float kept through a satellite's unsettled time.
    /// Step-test histories re-expressed in a new broadcast record (realtime/UserReadClock.hpp), and
    /// record changes whose step was not known (left as they were); logged at run end when nonzero.
    long long rec_hist_rebased_{ 0 };
    long long rec_hist_unknown_{ 0 };
    DeclaredLevelStepState level_steps_;   ///< The answer to a declared code-level step.
    EphemerisJumpState     eph_jump_;      ///< The answer to a broadcast-baseline jump.
    /// The receiver-satellite code-bias returns to the prior, by kind (run state; reset with the state manager).
    /// wide_lane counts wherever the family is estimated (estimation.estimate_rx_sat_code_bias too), disc and flip only
    /// with network.closed_loop.rx_sat_code_bias armed on the derived consumer.
    RxSatCodeBiasResets rx_sat_cb_resets_{};

    // --- The network's atmosphere ------------------------------------------------
    /// Consume the network slant-iono supply as a tight per-sat prior (see
    /// @ref setConsumeNetworkIono).  Default false: applyNetworkIonoPrior builds no
    /// row.  iono_supply_ has a key of its own and builds its rows either way.
    bool consume_network_iono_{ false };
    IonoFileSupplyState iono_supply_;   ///< The network's slant ionosphere (network.closed_loop.iono_file).
    /// The wet-delay seed's table, seeded flag and counters (network.closed_loop.zwd_prior "seed"); null when off.
    /// A member, not epoch context: the seeded flag must survive from epoch to epoch.
    std::unique_ptr<NetworkZwdPrior> zwd_prior_;
    /// The regional pair: the wire's records and fill, the user's spans.  It stands after the two tables that its fill may
    /// point into, so it is destroyed before them.
    RegionalWireState regional_;

    // --- The integers ------------------------------------------------------------
    /// Most recent epoch's AR result + whether AR ran (closed-loop metrics).
    AmbiguityResolution last_ar_result_{};
    bool last_ar_ran_{ false };
    /// Whether the epoch the engine was given last reached the fixing step (@ref clearFixingReadout_ clears it).
    bool fixing_step_reached_{ false };
    /// Start of an epoch: no fixing step reached and no rows of the held set's test yet; the last step's result stays.
    void clearFixingReadout_() { fixing_step_reached_ = false; held_.test_rows.clear(); }
    /// When true, AR ignores the MW WL feed and runs pure MLAMBDA on the KF float
    /// (closed-loop network-phase-bias validation; see setArIgnoreMwWl).
    bool ar_ignore_mw_wl_{ false };
    FixingBarState    fixing_bar_;   ///< The bar on fixing of a refused product contract.
    DetachedHoldState held_;         ///< The detached hold.
    /// Constellations whose one forced handover to a third-carrier pivot was requested (ewl_pivot_handover);
    /// run state, so the request is made once per constellation.
    std::set<std::string> ewl_pivot_requested_;

    // --- The float ambiguities: their level, the weight of their phase -----------
    AmbLevelState amb_level_;   ///< The ambiguity level check; only reset at the start with its key off.
    /// The receiver's own phase factor (phase_scale_measure, float_phase_scale); untouched with both off.
    FloatPhaseScale float_phase_scale_;
    /// The factors applied to the satellites' phase rows this epoch (float_phase_scale; empty otherwise).
    std::map<std::string, double> float_phase_scale_map_;

    // --- The readouts ------------------------------------------------------------
    /// Consumer-side SSR-application trace (network.trace_ssr_consumer), L10.  Opened in
    /// initialize() into the same "logs" dir as the producer traces; one row per modeled
    /// sat per processed epoch recording correction age / clk-applied / URA R-inflation /
    /// disc counters.  Never opened when the toggle is off (byte-identical).
    std::ofstream                        ssr_consumer_trace_;
    ConsumerSatTraceState consumer_trace_;   ///< The per-satellite readout (network.trace_consumer_sat).
    ArObserveState        ar_observe_;       ///< The observe-mode integer search (network.closed_loop.ar_observe).
    std::vector<PostFitScreenRow> postfit_screen_rows_; ///< This epoch's post-fit screen rows (trace key armed).
    PostFitScreenLedger postfit_screen_ledger_;   ///< Cross-epoch: code rows out awaiting re-admission, counts.
    /// The phase-colour column per satellite over the run (either form): epochs, sum and sum of squares of the
    /// posterior value (m), and its last value.  Run state, read only by the run-end readout; untouched unless a
    /// colour column is armed at this user.
    std::map<std::string, UserColourStat> user_colour_stats_;

    // --- The filter-state snapshot -----------------------------------------------
    RtSnapshotState rt_snap_;   ///< The staged resume, its outcome and the last write.
};

} // namespace GnssProcessor
