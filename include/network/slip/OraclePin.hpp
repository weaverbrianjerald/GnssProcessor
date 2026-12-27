#pragma once
/**
 * @file OraclePin.hpp
 * @brief Simulation-only oracle ambiguity pin: holds some or all of the producer's
 *        float ambiguities at the fixture's true integers so that the remaining
 *        error can be located (`network.inject.events[] kind "oracle_pin"`).
 *
 * ## Purpose
 *
 * The synthetic bed records every true integer ambiguity
 * (`<truth_root>/<STATION>/truth_ambiguities.csv`, one `N_int` per
 * (satellite, signal) arc for the whole day, before any slip) and every applied slip
 * (`truth_slips.csv`).  Holding the ambiguities at truth inside the estimator
 * removes the ambiguity/ionosphere degeneracy: the error that remains in the slant
 * ionosphere, the ZWD, the clocks, the code and phase biases and the consumer
 * position is the model's own.  Partial pins (one band, one station, one satellite)
 * give the coupling map: they show which parameter absorbs the error that a pinned
 * arc no longer carries.
 *
 * Scope `all` is therefore the upper bound on what integer information buys on this
 * bed, and a direct test of the root-cause claim that the non-integer error is
 * 99.3 % ionosphere.  Slant ionosphere
 * that drops to the phase noise floor confirms the claim; ionosphere that stays wrong
 * refutes it, and the other parameters show where the error went instead.
 *
 * ## Field-inert by construction
 *
 * As with `network.cycle_slip.oracle_relevel`, the pin needs a truth root and a field
 * lineage has none.  The loader throws when network.inject is enabled, an
 * `oracle_pin` event is armed, and `network.cycle_slip.oracle_truth_root` is empty or
 * does not exist; @ref GnssProcessor::networkOraclePinLoad "networkOraclePinLoad" throws when any roster station lacks
 * `truth_ambiguities.csv` or `truth_slips.csv`.  The pin is a diagnostic: it is never
 * promoted and never appears in a golden config.
 *
 * With no `oracle_pin` event in `network.inject.events[]` (or with network.inject
 * disabled) the object is never constructed and every call site tests a null pointer
 * first, so no branch below is reachable and the output is structurally
 * byte-identical.
 *
 * ## The gauge: why the pin is a two-way fit and not `lambda * N_true`
 *
 * A raw pin `value_abs = λ·N_true` conflicts with the datum.  The prioritized datum fixes one arc per (satellite,
 * band) family, the anchor, at its pin target (`t_sj` below), and the station-level phase biases are contained in
 * the ambiguities; the eq34 chain fixes every link of a spanning tree (a family's anchor is then its satellite's
 * parent station) and estimates those biases.  In the run's own frame a non-anchor arc's ambiguity column is
 *
 *     α_rsj = β_sj + u_rj + λ_j · N_rsj
 *
 * where
 *   - `N_rsj` is the true integer of arc (station r, satellite s, band j) at this
 *     epoch: `N_int` plus every truth slip delta stamped at or before now;
 *   - `u_rj` is station r's band-j phase offset: the receiver phase bias plus any
 *     code-datum lump the receiver clock absorbed.  It is common to all satellites at
 *     the station, is not an integer, and is determined by the data, so the pin does
 *     not overwrite it; it is fitted from the run's own carried values;
 *   - `β_sj` is the family's frame term, fixed by the anchor a(s,j) and its enforced
 *     pin target `t_sj` (`NetStation::pinned_amb_targets`; 0 on the prioritized default, the
 *     carried or held value under a continuous handover or the held basis, an integer number of
 *     wavelengths under the eq34 chain; the fit reads it and does not assume 0):
 *
 *         β_sj = t_sj − λ_j · N_{a s j} − u_{a j}.
 *
 * Both terms are solved together, once per epoch, over every carried non-anchor arc
 * (@ref GnssProcessor::networkOraclePinFit "networkOraclePinFit").  Eliminating `β` between an arc and its own family's
 * anchor leaves a pure station-offset difference, with every frame term gone:
 *
 *     g(r,s,j) = value_abs(r,s,j) − t_sj − λ_j·(N_rsj − N_{a s j})
 *              = u_rj − u_{a(s,j) j},
 *
 * so the fit is a levelling network over the per-(station, band) offsets, determined
 * up to one constant per band; the pinned values are invariant to that constant.  It
 * is solved by determination, not iteration: one root anchor per band is set to 0,
 * and each remaining station's offset is estimated once, as the median over >= 3
 * arcs whose family anchors already have a value, and then frozen.
 *
 * Alternating "β from the anchors, u from the medians" to a tolerance does not
 * converge.  Its error recursion is `e_r = median over the station's families of
 * e_{anchor}`; a median selects one sample instead of averaging, so the anchors'
 * errors cycle among their own values indefinitely (on the unit suite's 6×8×2 bed it
 * ran 20 of 20 iterations, oscillating between two values).  The unit suite asserts
 * the properties that make the determination the correct pin:
 *
 *   1. every pinned double difference equals λ·DD(N_true) exactly (β and u cancel in
 *      a DD), so the pin asserts integer information and nothing else;
 *   2. anchor arcs are never in the table (they are gauge-pinned at 1e10, and a
 *      second row there would conflict with the datum);
 *   3. the free per-band constant of (β, u), β−c together with u+c, leaves every
 *      pinned value unchanged, so the pin adds no gauge of its own.
 *
 * The current epoch's anchors are used every epoch, so a handover moves the family's
 * β and the pin follows it.  On the slipped bed `N_rsj(t)` steps at a truth slip and
 * the pinned value steps with the phase, which is the intended behaviour.
 *
 * ## Where it actuates: a real prior, never an `x_lin` shift
 *
 * The pin table is built serially once per epoch (before PASS B) and is read-only
 * inside the possibly parallel PASS B produce loop, where each pinned ambiguity
 * column takes one diagonal local prior row of the same shape as the phase-leveling
 * carry row:
 *
 *     Λ = 1 / σ², η = Λ · (pin.value_m − x_lin(amb_idx)).
 *
 * Shifting `x_lin` alone is an exact solve no-op, because the carried prior's RHS
 * absorbs the shift.  The row above is a real
 * (Λ, η) pair and therefore actuates; the pin does not also write
 * @ref GnssProcessor::LocalCarry::value_abs "LocalCarry::value_abs".
 *
 * σ defaults to 1e-4 m (about 0.0005 cycles, weight 1e8): stiff, but two decades
 * below the 1e10 datum pins, so the gauge stays with the anchors.
 *
 * The row is independent of the leveling carry: it is applied whether or not the arc
 * has a @ref GnssProcessor::LocalCarry "LocalCarry" entry, whether or not the slip response freed the arc this
 * epoch, and regardless of the whitened local block (the float vehicle's, or `network.phase_leveling_local_block`'s).
 * The step runs only where `legacy_local_inject` holds (phase leveling warm).
 */

#include "network/state/Entities.hpp"      // net::ArcTable
#include "network/driver/RunTypes.hpp"   // NetStation, LocalCarry
#include "network/slip/OraclePinScope.hpp"  // OraclePinScope + its grammar (shared with the loader)
#include "network/slip/SlipOracle.hpp"   // NetworkSlipOracle::TruthSlip + its CSV parser

#include <spdlog/spdlog.h>

#include <cstddef>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>
#include <cstdint>

namespace GnssProcessor {

class GnssConfig;
class LogManager;
class PppUtils;
class NetworkRunTraces;
struct NetworkRunContext;


/**
 * @brief Run-scope state for the simulation-only oracle ambiguity pin.
 *
 * Constructed only when at least one `oracle_pin` event is parsed
 * (@ref networkOraclePinLoad); null on every other run, so the off path is
 * structurally byte-identical.  Non-copyable: a value copy would duplicate the
 * `ever_pinned` ledger and misreport the first-pin and release edges.
 */
struct NetworkOraclePin {
    /** @brief Default constructor: no truth, no armed scopes, empty ledgers. */
    NetworkOraclePin() = default;
    /** @brief Deleted: a copy would duplicate the @c ever_pinned ledger and misreport the pin edges. */
    NetworkOraclePin(const NetworkOraclePin&) = delete;
    /** @brief Deleted: the pin state is not copy-assignable (see the copy constructor).
     *  @return Not applicable: the operator is deleted. */
    NetworkOraclePin& operator=(const NetworkOraclePin&) = delete;
    /** @brief Destructor (defined where the wavelength provider type is complete). */
    ~NetworkOraclePin();

    /// One arc's truth: the day's pre-slip integer, the slips applied to it, and the
    /// wavelength.  @ref lambda_m is the run's wavelength (from @ref utils, correct
    /// for FDMA through the satellite id), not the CSV's column; the CSV value is
    /// stored but not used.
    struct Truth {
        int    n_int{0};             ///< The arc's pre-slip integer ambiguity (cycles), from the truth file.
        double lambda_m{0.0};        ///< The run's wavelength (from @ref utils); the pin's metres.
        double lambda_csv_m{0.0};    ///< The fixture's own column; stored, not compared or used.
        std::vector<NetworkSlipOracle::TruthSlip> slips;   ///< Ascending in @c s.
    };

    std::string truth_root;   ///< `network.cycle_slip.oracle_truth_root`.

    /// (station index, satellite, signal) -> that arc's truth.
    std::map<std::tuple<int, std::string, std::string>, Truth> truth;

    /// Wavelength provider (correct for FDMA).  Owned here so the pin does not
    /// depend on whether another mechanism armed a shared provider.
    std::unique_ptr<PppUtils> utils;

    /// Every armed `oracle_pin` event's (index into `network.inject.events`, parsed
    /// scope, σ, tow).  An arc is pinned when any scope whose event has started covers
    /// it; the first such event (lowest event index) owns the row's σ and event index.
    struct Armed {
        std::size_t    ev_index{0};      ///< Index of the event in @c network.inject.events.
        OraclePinScope scope;            ///< The event's parsed scope.
        double         sigma_m{1.0e-4};  ///< The event's prior sigma on the pinned arcs (m).
        double         tow{-1.0};        ///< Time of week (s) at which the event starts; -1 until set.
    };
    std::vector<Armed> scopes;  ///< The armed events, in event order.

    // ---- This epoch's pin table (rebuilt by networkOraclePinEpoch) -----------
    /// One pinned arc: the gauge-consistent absolute value, its prior σ, and the
    /// event that owns it.  Read-only inside PASS B.
    struct Pin {
        double      value_m{0.0};       ///< The gauge-consistent absolute value the arc is pinned at (m).
        double      sigma_m{1.0e-4};    ///< The prior sigma of the pin row (m).
        std::size_t ev_index{0};        ///< Index of the owning event in @c network.inject.events.
        int         n_true{0};      ///< The integer this value encodes: the true one, or the frame file's (telemetry).
    };
    std::map<std::tuple<int, std::string, std::string>, Pin> table;  ///< (station index, satellite, signal) -> the pin of this epoch.

    // ---- counters ----------------------------------------------------------
    long long epochs_active{0};        ///< Epochs where >= 1 event had started (table rebuilt).
    long long rows_injected{0};        ///< Arc-epochs folded as a prior row.
    long long arcs_first_pinned{0};    ///< Distinct arcs entering the table for the first time.
    long long arcs_released{0};        ///< Arcs pinned last epoch that are absent this epoch.
    long long no_anchor{0};            ///< In scope, but the family had no usable anchor this epoch (arc-epochs).
    long long no_truth{0};             ///< In scope, but the arc's truth wavelength is not positive (arc-epochs); arcs with no truth row are never visited.
    long long no_station_term{0};      ///< In scope, but the band-j offset u of station r or of the family's anchor station could not be fitted (< 3 arcs).
    long long no_column{0};            ///< Table hit at PASS B, but no row was built (column not in this epoch's A_r, or non-finite).
    long long gauge_pinned_skipped{0}; ///< Table hit at PASS B on a gauge-pinned (anchor) arc; never folded.
    long long fit_iters_total{0};      ///< Sum of determination rounds over active epochs.
    long long fit_iters_last{0};       ///< Determination rounds of the last active epoch (a round also uses the offsets it has just resolved).
    double    fit_resid_rms_cyc{0.0};  ///< Last active epoch: rms over pinned arcs of (value_abs − pinned)/λ.
    double    fit_resid_max_cyc{0.0};  ///< Last active epoch: max |…| of the same.
    long long fit_resid_n{0};          ///< Last active epoch: arcs the residual was measurable on.

    /// Arcs ever in the table; drives @ref arcs_first_pinned.
    std::set<std::tuple<int, std::string, std::string>> ever_pinned;
    /// The previous epoch's table keys.  The entry and exit edges are taken against
    /// it, and both emit a per-arc `network_events.csv` row (action `pinned` /
    /// `released`), so the pinned set at any epoch is (entries − exits) up to that
    /// epoch.  The counters alone are not enough: membership reconstructed from the
    /// onset rows misses every arc that joined later.
    std::set<std::tuple<int, std::string, std::string>> prev_keys;

    // ---- Chain-frame mode -------------------------------------------------------
    // With network.cycle_slip.oracle_pin_frame_file set, the table is read from the file
    // (@ref networkOraclePinFrameTable) instead of the anchor-frame fit: under the eq34
    // chain (network.phase_datum_eq34) every tree link is pinned at an integer target,
    // so a chord's absolute ambiguity in the chain's frame is lambda times an integer that
    // the simulator's truth and the tree's targets give offline, and no station term is
    // fitted.  The file's integers stay valid while the frame does: every listed link the
    // chain pins must sit at the file's integer (a re-host onto a link already at it keeps
    // the frame), and a pin anywhere else is a step the file cannot follow, at which every
    // frame pin is released for good (the latch below).

    /// One row of the frame-target file.
    struct FrameTarget {
        long long frame_int{0};   ///< The arc's integer in the chain's frame (cycles).
        bool      tree{false};    ///< A tree link of the file's reference tree (telemetry; the chain's pins decide).
    };
    bool        frame_mode{false};  ///< True when network.cycle_slip.oracle_pin_frame_file names a file.
    std::string frame_file;         ///< The frame-target file.
    /// (station index, satellite, signal) -> its frame target.
    std::map<std::tuple<int, std::string, std::string>, FrameTarget> frame;
    /// A chord -> its true integer (the simulator's convention, @ref networkOraclePinTrueN) when it was first
    /// pinned; a later change is a true slip, at which the chord is released for good.
    std::map<std::tuple<int, std::string, std::string>, int> frame_onset_n;
    /// Chords released for good at a true slip.
    std::set<std::tuple<int, std::string, std::string>> frame_released;
    long long   frame_chords{0};          ///< Chords in the file.
    long long   frame_tree_links{0};      ///< Tree links in the file.
    long long   frame_tree_checked{0};    ///< Listed links the chain pins, found at the file's integer (arc-epochs).
    long long   frame_tree_unpinned{0};   ///< Tree links of the file the chain does not pin, in scope (held) or not (arc-epochs).
    long long   frame_released_slip{0};   ///< Chords released at a true slip (arcs).
    long long   frame_not_carried{0};     ///< Chords in scope with no carried ambiguity this epoch (arc-epochs; pinned all the same).
    double      frame_changed_tow{-1.0};  ///< TOW at which the chain first pinned a listed link off the file's integer; -1: never.
    std::string frame_changed_what;       ///< That link and its two values.
};

/**
 * @brief Parse a chain-frame target file.
 *
 * Header contract: the line begins `station,sat,signal,frame_int,role`; a column appended after
 * `role` is ignored.  `role` is `tree` (a link of the reference tree) or `chord`.
 *
 * @param path  File to read.
 * @return (station name, satellite, signal) -> the arc's frame target.
 * @throws std::runtime_error on a malformed header or row, an unknown role or a duplicate arc.
 */
std::map<std::tuple<std::string, std::string, std::string>, NetworkOraclePin::FrameTarget>
networkOraclePinParseFrameCsv(const std::string& path);

/**
 * @brief Build this epoch's pin table from the chain-frame targets.
 *
 * Every listed link the chain pins this epoch (its pinned_amb_targets) is checked at lambda times the file's
 * integer, whatever role the file gave it: a pin at another value means the frame has stepped, the first such
 * epoch is latched (@c frame_changed_tow) and from it on the table stays empty.  Every other listed link covered by
 * an active scope (the file's chords, and any tree link of the file the chain no longer pins) is pinned at lambda
 * times its frame integer.  A link whose true integer (@ref networkOraclePinTrueN) differs from its value when
 * first pinned has slipped: it is released for good and counted.  The residual (value_abs − pinned)/lambda over the carried pinned chords is written to the fit-residual
 * counters, as the fit does.
 *
 * @param pin      The armed pin in frame mode; its table is rebuilt.
 * @param stations Joint-solve roster in station-index order (reads @c pinned_amb_targets, the chain's pins).
 * @param arcs     The arc table (carried ambiguities, for the residual).
 * @param now_s    Continuous-GPS seconds of the epoch.
 * @param tow      Time of week of the epoch (s), for the latch.
 * @param active   Indices into @c pin.scopes of the events that have started.
 * @return The number of chords pinned this epoch.
 */
int networkOraclePinFrameTable(NetworkOraclePin& pin,
                               const std::vector<NetStation>& stations,
                               const net::ArcTable& arcs,
                               double now_s, double tow,
                               const std::vector<std::size_t>& active);

/**
 * @brief Parse one `truth_ambiguities.csv`.
 *
 * Header contract (src/sim/main.cpp): `satellite,signal,N_int,wavelength_m`.  The
 * header line must begin with these four names in this order, so a column inserted
 * before or among them fails here instead of being misread as `N_int`.  A column
 * appended after `wavelength_m` passes the check and is ignored.
 *
 * @param path  File to read.
 * @return (satellite, signal) -> (N_int, wavelength_m from the CSV).
 * @throws std::runtime_error on a malformed header or row, or a duplicate arc.
 */
std::map<std::pair<std::string, std::string>, std::pair<int, double>>
networkOraclePinParseAmbCsv(const std::string& path);

/**
 * @brief The true integer of an arc at continuous-GPS second @p now_s.
 *
 * `N(t) = N_int + Σ delta_cyc over every truth slip with s <= t`.  The bound is
 * inclusive, so a slip stamped exactly at @p now_s counts (the observation at that
 * epoch already carries it).
 *
 * @param t     One arc's truth: the pre-slip integer and its slips, ascending in time.
 * @param now_s Continuous-GPS seconds of the epoch (the slips' @c s is on the same clock).
 * @return The arc's true integer ambiguity at @p now_s (cycles): @c n_int plus the cycle jump of
 *         every slip stamped at or before @p now_s.
 */
int networkOraclePinTrueN(const NetworkOraclePin::Truth& t, double now_s);

/**
 * @brief Build the pin for this run: read every roster station's
 *        `truth_ambiguities.csv` + `truth_slips.csv` and index them by
 *        (station index, satellite, signal).
 *
 * Call only when `network.inject.events[]` holds at least one `oracle_pin` event.  A
 * missing per-station file means a mis-pointed root, not a quiet station, and is a
 * hard error; this is the field-inertness mechanism.  An arc whose wavelength the
 * provider cannot resolve is dropped and counted in the arming log line.
 *
 * @param config_      Run config (reads `network.inject`, `network.cycle_slip.oracle_truth_root` and
 *                     `network.cycle_slip.oracle_pin_frame_file`, whose targets it indexes too).
 * @param stations     Joint-solve roster, in station-index order.
 * @param log_manager  For the wavelength provider.
 * @param log          Run logger.
 * @return The constructed pin; never null on success.
 * @throws std::runtime_error when no `oracle_pin` event is armed, on a missing root, a missing or malformed station
 *         or frame file, a frame arc with no truth or no roster station, a bad scope, or a σ not positive and finite.
 */
std::unique_ptr<NetworkOraclePin> networkOraclePinLoad(
    const GnssConfig& config_,
    const std::vector<NetStation>& stations,
    LogManager& log_manager,
    const std::shared_ptr<spdlog::logger>& log);

/**
 * @brief The fit: rebuild this epoch's pin table from truth and the run's own frame.
 *
 * Separate from @ref GnssProcessor::networkOraclePinEpoch "networkOraclePinEpoch" so the unit suite can drive it on a
 * synthetic carry with no estimator.  Resolves the per-(station, band) offsets by the
 * rooted determination described in the file header, then writes the in-scope
 * non-anchor arcs into @c pin.table.
 *
 * @param pin        Run-scope state (table and counters are written).
 * @param stations   Roster (names, `pinned_amb_targets`).
 * @param arcs       `ctx.entities.arcs`: the fit's observations
 *                   (@ref GnssProcessor::LocalCarry::value_abs "LocalCarry::value_abs", never `x_lin`).
 * @param anchor_of  `ep.events.phase_datum.this_epoch_anchor`: "<sat>_<sig>" -> anchor station name.
 * @param now_s      Continuous-GPS seconds of this epoch.
 * @param active     Indices into @c pin.scopes whose event has started.
 * @return Determination rounds the fit ran (0 when nothing beyond the roots was
 *         resolvable).  At most one round per station, because each station's offset
 *         is estimated once and then frozen.
 */
int networkOraclePinFit(
    NetworkOraclePin& pin,
    const std::vector<NetStation>& stations,
    const net::ArcTable& arcs,
    const std::map<std::string, std::string>& anchor_of,
    double now_s,
    const std::vector<std::size_t>& active);

struct NetworkRun;              // network/driver/Run.hpp
struct NetworkEpoch;            // network/driver/Epoch.hpp

/**
 * @brief Per-epoch driver: decide whether any event has started, rebuild the table,
 *        update the first-pin and release edges, and emit the trace rows.
 *
 * Call serially, once per epoch, after the phase-anchor election and after column
 * registration, and before PASS B.  While no event is due, the table and the
 * previous-epoch keys are cleared and no counter moves.
 *
 * @param run The run (network/driver/Run.hpp). Written through non-const bindings: run.ctx (ctx),
 *            run.traces (traces). Read: run.config (config_), run.setup.stations (stations),
 *            run.log (log).
 * @param ep The epoch (network/driver/Epoch.hpp), read only. Bindings: ep.se.time (t),
 *            ep.events.phase_datum.this_epoch_anchor.
 */
void networkOraclePinEpoch(NetworkRun& run, const NetworkEpoch& ep);

/**
 * @brief Run-end clause: every counter of @c NetworkOraclePin in one line (chain-frame mode: @c frame_* in a second).
 *
 * A run with `rows_injected == 0` has measured nothing, and the line states that
 * in-band.
 *
 * @param pin The run's pin state; null (the off path, no @c oracle_pin event) logs nothing.
 * @param log Run logger; the line is written at warning level.
 * @return 0 always.  An event that never fired is reported by the injector's own
 *         run-end check, in which this kind participates unchanged.
 */
int networkOraclePinRunEnd(const NetworkOraclePin* pin,
                           const std::shared_ptr<spdlog::logger>& log);

// ---- Run-end reports ----

struct NetworkRunEndView;

/**
 * @brief Run-end report: the sim-only oracle ambiguity pin.
 *
 * The table's row for the sim-only oracle ambiguity pin; it returns the report's result.
 *
 * Gate: none of its own: the row calls the report above on every run, and that
 * report applies its own.
 *
 * @param v The run at its end (network/runend/RunEnd.hpp).
 * @return the oracle pin report's result, 0 always (it enters the exit-code combination
 * and leaves it unchanged).
 */
int networkOraclePinRunEnd(const NetworkRunEndView& v);

// ---- End of the run-end reports ----

// ---- PASS B station steps, declarations ----

struct StationBuild;                       // network/assembly/StationBuild.hpp
struct StationCarryFrame;                  // network/assembly/StationBuild.hpp
enum class StationStep : std::uint8_t;     // network/assembly/StationBuild.hpp

/**
 * @brief The simulation-only oracle ambiguity pin's diagonal prior rows.
 *
 * Step `oracle_pin` of kStationCarrySteps (network/assembly/StationBuild.hpp); its kinds:
 * PriorAmbiguityOraclePin. It returns at once unless `legacy_local_inject` holds and the
 * pin table is non-empty (`opin_on`). Records: the opin_* counters of StationAssembly.
 * @param carry The station's carry frame (the build, the priors, the coupling builder, the
 *              block columns).
 */
void networkOraclePinPriors(StationCarryFrame& carry);

// ---- End of the PASS B station steps, declarations ----

/**
 * @brief Folds the stations' oracle-pin accounting (rows injected, gauge-pinned skips, missing
 *        columns) into the run's pin totals.
 *
 * Serial, after the parallel produce. Does nothing when no oracle pin is armed.
 *
 * @param ctx     The run context: the pin totals are written.
 * @param asm_res The stations' assembled blocks, read.
 */
void networkOraclePinStationTally(NetworkRunContext& ctx,
                                  const std::vector<StationAssembly>& asm_res);

} // namespace GnssProcessor
