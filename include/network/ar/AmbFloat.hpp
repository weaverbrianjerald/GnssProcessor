/**
 * @file AmbFloat.hpp
 * @brief Float ambiguity vehicle: the floored birth prior and the bounded drop that
 *        replace the leveling vehicle's reset paths.
 *
 * Active only under @c network.ambiguity_vehicle = "float_kf".
 *
 * Leveling-vehicle behaviour replaced here.  Four paths return a carried
 * ambiguity to a level re-determined from one epoch without restoring a birth-scale
 * variance: the free-epoch latch and the gap cliff skip one inject and let the harvest
 * re-stash the level at a phase-stiff variance; the RAIM attribution and consensus
 * refloats delete the entry.
 * The successor arc then starts orders of magnitude looser than the prior it replaced
 * and needs many folds to recover.
 *
 * The replacement is one operator.  A slip reduces confidence in the level and
 * does not change the arc's identity, so a drop restores the birth prior and keeps
 * everything else:
 *
 *     lc.var       = max(var_birth, var_first, floor(elevation))
 *     lc.coupling.clear();  lc.blk = nullptr;  lc.blk_idx = -1
 *     lc.relevel_s = now;   lc.dropped_ep = now_ep;  lc.drop_walk_ph = 1
 *     // value_abs, var_first, var_birth, birth_s, birth_ep, last_seen_s, n_folds kept
 *
 * The prior is still folded, at birth strength: in the same epoch, or in the next after a RAIM drop.  Consequences:
 *  1. The decoupling edge is bounded.  A free epoch removes all information about the
 *     column for one epoch, opening an unbounded direction that the shared parameters
 *     re-balance into (unsignalled satellite-clock steps are tied to RAIM attribution
 *     refloats of the same satellite).  A drop removes information down to a stated
 *     level, so the response is proportional.
 *  2. The re-coupling edge re-validates by construction: the arc re-earns its variance
 *     as information accumulates, visible in the @c fold_var_m2 trajectory of
 *     @c network_amb_state.csv.
 *  3. @c value_abs survives: a prior at birth variance is dominated by the epoch's
 *     data, so keeping the carried level costs little.
 *
 * Cases that remain an erase: the gap prune past @c phase_leveling_max_gap_s, a datum re-reference (the chain, the
 * phase anchor or the datum station), the gross line-of-sight response without its bound, a withheld epoch's free
 * response (the erase rows of Responses.cpp), and a station's cold drop (@c networkStationColdDrop).
 */
#pragma once

#include "network/driver/RunTypes.hpp"
#include "network/state/CarrySites.hpp"   // CarrySiteCounts
#include "config/NetworkConfigTypes.hpp"

#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace spdlog { class logger; }

namespace GnssProcessor {

struct EpochEvents;   // network/driver/Epoch.hpp

    class GnssConfig;
    struct NetworkRunContext;
    struct NetworkRunTraces;
    struct NetStation;

    /// Cause tags for a drop: the @c event column of @c network_amb_state.csv reads "drop:" and the tag.  One
    /// constant per cause of this file's and RAIM's drops; the ring fix's release writes a literal of its own,
    /// "ring_fix_release" (RingFixHold.cpp).
    namespace AmbDropCause {
        inline constexpr const char* kReLevelFree = "relevel_free";  ///< a detector's latched free-epoch set (@c relevel.free_ambs).
        inline constexpr const char* kStaleGap    = "stale_gap";     ///< the inject-site gap cliff (gap > phase_leveling_max_gap_s).
        inline constexpr const char* kT4Attrib    = "t4_attrib";     ///< RAIM prominence-attribution refloat (an erase on the leveling vehicle).
        inline constexpr const char* kT3Consensus = "t3_consensus";  ///< RAIM per-satellite consensus refloat (an erase on the leveling vehicle).
        inline constexpr const char* kT4Prior     = "t4_prior";      ///< RAIM prior-channel refloat (network.raim_prior_channel): the attribution's arc response on a carried-prior flag (an erase on the leveling vehicle).
    }

    /**
     * @brief Birth-prior floor at one line of sight (m²), elevation-mapped.
     *
     * The floor states what a code-determined level is worth, so it is mapped the same
     * way as the code row weights: @f$\sigma^2(e)=\sigma^2_\text{zen}/
     * \sin^{2p}(e)@f$ with @p elev_power the posture's @c filter.code_elevation_power.
     * A flat zenith floor would be optimistic at the low elevations that hold the
     * metre-plus tail.
     * The sine is clamped at sin(5°), so the floor is bounded for grazing elevations.
     *
     * @param base_m2    The floor at zenith (m²): @c network.amb_float_birth_var_m2, or the drop floor or the
     *                   declared-break floor, mapped the same way.  A value <= 0 disables the floor (returns 0).
     * @param elev_deg   LOS elevation (degrees).  A non-finite or non-positive value
     *                   (elevation unavailable) returns the zenith value, the smallest
     *                   the floor can be, so it never adds confidence the arc has not
     *                   earned.
     * @param elev_power The σ-power of the code weights (@c getCodeElevationPower()).
     * @return The floor in m² at that elevation, clamped at the zenith value from below.
     */
    double ambFloatBirthFloor(double base_m2, double elev_deg, double elev_power);

    /**
     * @brief Apply the drop operator to one carried entry, in place.
     *
     * @param lc        The entry.  @c value_abs, @c var_first, @c var_birth, both birth
     *                  stamps, @c last_seen_s and @c n_folds are untouched.
     * @param floor_m2  This LOS's floor (m²): from @c ambFloatDropFloored the larger of the birth floor (raised by a
     *                  break's cover) and the drop floor; the restored variance is
     *                  @c max(var_birth, var_first, floor_m2), so a drop can only loosen the prior, never tighten it.
     * @param now_s     Continuous-GPS seconds, the new @c relevel_s (the age clock
     *                  restarts, as on a re-level).
     * @param now_ep    This epoch's @c n_loop_epochs, the new @c dropped_ep.
     * @return True when the entry changed (its variance was tighter than the birth
     *         prior).  False when the arc was already at or below birth strength (an
     *         idempotent re-drop within one epoch, counted separately; @c relevel_s,
     *         @c dropped_ep and @c drop_walk_ph are still updated), or when the
     *         restored variance would not be positive (the entry is left unchanged).
     * @param decouple_always When true, an idempotent drop (variance already at birth
     *                  strength) also clears the entry's border regression and block
     *                  row if it still has them; false leaves them in place.
     * @param[out] decoupled_idem Optional flag, set false on entry and set true when
     *                  the idempotent branch cleared the regression and block row.
     *                  May be null.
     */
    bool ambFloatDrop(LocalCarry& lc, double floor_m2, double now_s, long long now_ep,
                      bool decouple_always = false, bool* decoupled_idem = nullptr);
    // @p decouple_always (network.amb_float_drop_decouple_always):
    // the idempotent branch also clears the border regression and the block row when the
    // arc still has them, and sets *@p decoupled_idem.  Default false leaves them in place.

    /**
     * @brief Outcome of a drop taken with both floors in hand.
     *
     * @c from_drop_floor is the drop floor's own telemetry: it is true when the drop-only
     * floor determined the restored variance, i.e. it exceeded the arc's own birth prior
     * and the birth floor, and the variance moved.  A count of 0 under an armed drop
     * floor means the floor never set a restored variance; that is a reading, not an
     * inert run.
     */
    struct AmbDropOutcome {
        bool acted{false};            ///< The entry's variance actually moved (@ref ambFloatDrop's return).
        bool from_drop_floor{false};  ///< The restored variance came from @c network.amb_float_drop_var_m2.
        bool decoupled_idem{false};   ///< The variance did not move but the regression and the block row were cleared (network.amb_float_drop_decouple_always).
    };

    /**
     * @brief Drop taken at both floors; the one function every drop uses (each cause of @c AmbDropCause and the
     *        ring fix's release), so they cannot diverge.
     *
     * The restored variance is @c max(var_birth, var_first, birth_floor, drop_floor),
     * with both floors already elevation-mapped by @ref GnssProcessor::ambFloatBirthFloor "ambFloatBirthFloor" at the call
     * site (the code weights' own mapping, so a floor stated at zenith is not
     * optimistic at the low elevations that hold the metre-plus tail).  The birth stash
     * does not use @p drop_floor_m2.  A floor at birth was measured to remove the
     * post-drop walk but also to slow every birth, while the defect this knob targets
     * is the re-coupling edge of the slip and gap re-entry response.
     *
     * @param lc            The entry.
     * @param birth_floor_m2 This LOS's birth floor (m²); a latched arc's break cover or declared floor raises it.
     * @param drop_floor_m2  This LOS's drop floor (m²); at a ring-fix release at least @c kRingFixReleaseFloorM2.
     * @param now_s         Continuous-GPS seconds, the new @c relevel_s.
     * @param now_ep        This epoch's @c n_loop_epochs, the new @c dropped_ep.
     * @param decouple_always Forwarded to @ref GnssProcessor::ambFloatDrop "ambFloatDrop": an idempotent drop also
     *                      clears the entry's border regression and block row (reported in
     *                      @c AmbDropOutcome::decoupled_idem).
     * @return the outcome.
     */
    AmbDropOutcome ambFloatDropFloored(LocalCarry& lc, double birth_floor_m2,
                                       double drop_floor_m2, double now_s,
                                       long long now_ep, bool decouple_always = false);

    /// The variance (m^2) of a band whose old level is given up: a return the gap instrument declares shifted, or one
    /// whose break nobody measured.  100 m is no tuned number.  One epoch of code fixes a band's level to about a
    /// metre, so of an old level that is wrong by d the epoch's solve keeps about d (1 m / 100 m)^2: a millimetre of
    /// ten metres.  From 30 m to a kilometre the float comes out the same to a centimetre or so.
    constexpr double kAmbGapFreeVarM2 = 1.0e4;

    /**
     * @brief The variance a latched band's drop must reach to cover its measured break; 0 for none.
     *
     * A break between adjacent epochs is covered by (@p jump_k times its step) squared when @p jump_k is
     * positive (network.amb_float_drop_jump_k).  A return after a gap is covered as @p gap_cover says
     * (network.amb_float_drop_gap_cover): by (@p jump_k times its step) squared, or by @ref kAmbGapFreeVarM2
     * when the gap instrument declared the return shifted.  A return whose break nobody measured
     * (@ref BandBreak::unmeasured) is covered by @ref kAmbGapFreeVarM2 whatever @p gap_cover says, or by its
     * signal's own step squared where that is wider.  The drop takes the larger of this and its floors,
     * so a break smaller than the arc's first sigma leaves the drop as before.
     * @param b         The band's measured break this epoch.
     * @param jump_k    network.amb_float_drop_jump_k (0: no step cover).
     * @param gap_cover network.amb_float_drop_gap_cover.
     * @return the variance to cover (m^2).
     */
    double ambDropCoverVar(const BandBreak& b, double jump_k, NetworkAmbGapCover gap_cover);

    /**
     * @brief Whether a latch was declared by a break: a slip detector (MW, loss of lock, the IF time difference,
     *        the GF jump), the gap re-entry response or the earthquake response's station opening, as opposed to the
     *        wind-up restart alone, a test schedule's free or no recorded cause.  RAIM does not write the latch.
     * @param cause_bits The latch's RelevelEpochState::free_cause bits.
     * @return true when any declaring bit is set.
     */
    bool ambDropLatchDeclared(unsigned cause_bits);

    /**
     * @brief Drop floor in force at this epoch, i.e. the warm-up gate.
     *
     * Shared by the drop sites (this file's free-epoch latch and gap cliff, the RAIM refloats in Raim.cpp
     * and the ring fix's release in RingFixHold.cpp), so every site reads the gate the same way.
     * Returns 0 for a drop taken before the gate opens, which leaves the restored
     * variance at @c max(var_birth, var_first, birth floor), and the floor itself from
     * epoch @p after_ep onwards.  Returns 0 when @p drop_floor_m2 <= 0.
     *
     * The abscissa is the producer's processed-epoch counter (@c n_loop_epochs), not the emitted-epoch
     * counter that @c network.gross_los_warmup_epochs and the phase-leveling warmup read.
     * The gate draws the same distinction they do: an arc dropped while the network is
     * still converging its clocks is a convergence event, and the worth of a
     * re-determined level is a property of a settled network.
     *
     * @param drop_floor_m2 @c network.amb_float_drop_var_m2, the floor at zenith (m²); the caller maps the result.
     * @param now_ep        This epoch's @c n_loop_epochs.
     * @param after_ep      @c network.amb_float_drop_floor_after_ep; <= 0 = no gate.
     * @return the floor to use at this drop (m²).
     */
    double ambFloatDropFloorNow(double drop_floor_m2, long long now_ep, int after_ep);

    /**
     * @brief Serial pre-assembly drop pass: the free-epoch latch and the gap cliff.
     *
     * Runs after PASS A's slip scans (which fill @c events.slip.relevel.free_ambs) and
     * before the PASS-B assembly, so when the parallel inject reads an entry the drop
     * has already happened and the inject folds it at birth strength instead of
     * skipping it.  Serial because it mutates @c ctx.entities.arcs, which the
     * produce phase then reads.
     *
     * Two causes, both of which skip an inject on the leveling vehicle:
     *  - @c relevel_free: every @c (station, amb key) the detectors latched this epoch.
     *    The latched set itself is left in place, because the wet delay's event response, the
     *    anchor-level hold and the harvest's statistics guards read it after this pass (the
     *    phase-datum election read it before).  With @c network.phase_datum_held_basis
     *    armed, every latched arc is also stamped in the station table's @c amb_flag_ep
     *    with this epoch, whether or not it has a carry.
     *  - @c stale_gap: every carried arc whose sighting gap already exceeds
     *    @c phase_leveling_max_gap_s.  The post-harvest prune still erases arcs that are
     *    gone; this pass targets arcs present this epoch, which the prune cannot see
     *    because the harvest refreshes @c last_seen_s first.  The loop does not test
     *    presence, so an absent arc past the horizon is also dropped and counted here
     *    before the prune erases it.  With @c network.amb_float_drop_jump_by_signal it is
     *    dropped to @ref kAmbGapFreeVarM2 instead of birth strength.  The absence is then
     *    counted without a stop of the whole network (network/slip/StopReturn.hpp): an arc
     *    past the gap because of the stop alone keeps birth strength.
     *
     * A no-op unless the vehicle is @c float_kf.
     *
     * @param ctx       The run context (the carry, the knobs, the counters, the trace buffer).
     * @param config_   The run config (the code elevation power).
     * @param log       The network logger.
     * @param stations  The station roster, for the trace rows' station names.
     * @param elev_of   Per station, this epoch's LOS elevation by satellite (degrees);
     *                  empty when the birth floor is unarmed, in which case both floors
     *                  use their zenith value and the pass costs one map walk.
     * @param week      GPS week of this epoch (the trace rows' stamp).
     * @param tow       GPS time of week (s) of this epoch.
     * @param pl_now_s  Continuous-GPS seconds of this epoch.
     * @param events The epoch's events; read: slip.relevel (the latch, its causes and the measured breaks).
     */
    void networkAmbFloatApplyDrops(
        NetworkRunContext& ctx, const GnssConfig& config_,
        const std::shared_ptr<spdlog::logger>& log,
        const std::vector<NetStation>& stations,
        const std::vector<std::map<std::string, double>>& elev_of,
        long long week, double tow, double pl_now_s, EpochEvents& events);

    /**
     * @brief The declared anchor handover's transform of one (satellite, signal) family
     *        through the traversal of carried references
     *        (@c CarryMechanism::DeclaredHandover).
     *
     * Every carried ambiguity of the family moves by @f$-\Delta@f$, the satellite's carried
     * phase bias of that signal by @f$+\Delta@f$, and the s_prev of every phase-bias coupling
     * term on it in the ambiguity carry by @f$+\Delta@f$ (variances untouched: an exact basis
     * change).  The sites the transform does not move are declared with their reason in the
     * mechanism table.
     *
     * With @p complete (@c network.carry_rebase_complete) the transform
     * also moves the sites the table exempts as owed, each by the same rule: the gross
     * screen's held ambiguity of the family by @f$-\Delta@f$ (as the ambiguity), the last
     * solved phase bias (@c pb_level_prev) and an open pin bridge of the family ("SAT_SIGNAL")
     * by @f$+\Delta@f$ (as the carried phase bias), and the s_prev of every phase-bias
     * coupling term on the family's column in every other coupling map (the wet delay, the
     * in-block slant ionosphere, the gross screen's two holds, the receiver clock, phase bias, code
     * bias, the phase colour and the station position) by @f$+\Delta@f$.  The phase hold's
     * held value is an emitted value and is not moved.
     * @param carry    the run's carried state.
     * @param entities the run's entity tables (the station carries).
     * @param sat      the family's satellite.
     * @param sig      the family's signal.
     * @param delta    the incoming anchor's carried level (m), read before anything moves.
     * @param n_shift  out: carried ambiguities moved (the held ambiguity moved under
     *                 @p complete is counted in @p counts only).
     * @param n_pb     out: carried phase biases moved (the last solved phase bias and the
     *                 bridge moved under @p complete are counted in @p counts only).
     * @param n_cpl    out: coupling terms moved (every coupling map's).
     * @param counts   optional out: per-site tallies (accumulated).
     * @param complete also move the owed sites (false = the traversal walk only).
     */
    void declaredHandoverShiftCarry(NetworkCarryState& carry, net::NetworkEntities& entities,
                                    const std::string& sat,
                                    const std::string& sig, double delta,
                                    long long& n_shift, long long& n_pb, long long& n_cpl,
                                    CarrySiteCounts* counts = nullptr, bool complete = false);

    /**
     * @brief Declared anchor S-transform: the carry of a continuous handover's family is
     *        expressed in the basis in which the incoming anchor's ambiguity is 0.
     *
     * Requires @c float_kf and @c network.amb_float_declared_handover, and runs only at an epoch whose
     * re-reference set is not empty (networkPhaseAnchorEpoch).  It replaces no erase: the network-wide erase of
     * @c networkApplyPhaseAnchorCarryReref takes cold handovers, first sightings and coverage-gate drops only.  A
     * continuous handover pins the successor at its level in the outgoing frame (networkElectPhaseAnchors), so
     * the family's frame does not step and its carry is never erased.  This function moves that carry all
     * the same:
     *
     *     Δ = value_abs(r_in, sat, signal)          // the incoming anchor's carried level
     *     for every station r carrying (sat, signal):  value_abs_r −= Δ
     *     the shared phase bias of (sat, signal):      value      += Δ
     *     every coupling s_prev on that PB column:                += Δ
     *     // variances untouched: an exact basis change, not a refloat
     *
     * The incoming anchor's carried level then reads 0, while its @f$w=10^{10}@f$ gauge pin asserts the handover's
     * target, its level in the outgoing frame, so carry and pin differ by Δ.  The zero is checked against
     * @c kStsExactTolM and reported, never thrown (the @c selfcheck_ok pattern of
     * @ref GnssProcessor::networkHandoverStransform "networkHandoverStransform").
     *
     * Two defects this function must not introduce:
     *  (i) The carry S-transformation @c eq34ShiftCarry in @c ChainDatum.cpp
     *      shifts @c lc.value_abs and every coupling
     *      @c s_prev on a shifted PB column together, because a coupling row's
     *      RHS is @f$y=(v-x_{lin})+\sum_j M_j\hat s_{prev,j}@f$ and, for a
     *      gauge-invariant row under a known frame step, the two moves cancel exactly.
     *      Shifting one and not the other injects the frame step as row bias.  This
     *      function moves both, plus the shared PB carried prior, the third reference
     *      on the same identity.
     *  (ii) The transform is reported, never silent.  One
     *      @c STRANSFORM row per shifted family (@c sts_applied, or @c sts_selfcheck_fail
     *      when the self-check fails) carries the outgoing and incoming anchors, Δ, the
     *      number of carries shifted and the self-check residual.
     *
     * Scope.  Only a continuous handover has a Δ: the successor was elected with a
     * carried level.  A cold re-realization has no ledger entry for the successor, or one
     * the variance ceilings refused, so its family keeps the erase.  Cold handovers and an unknown
     * incoming station share one refusal counter; a continuous handover whose incoming anchor
     * holds no live carry has its own.  Δ = 0 is the identity:
     * the family is taken over without a shift.  How often a handover is cold depends on
     * the phase-datum election policy.
     *
     * @param ctx         The run context (the carry, the shared prior stash, the counters).
     * @param log         The network logger.
     * @param traces      The trace streams, for the @c STRANSFORM event rows.
     * @param stations    The station roster (resolving the incoming anchor's index).
     * @param handovers   This epoch's anchor handovers, from the election.
     * @param week        GPS week of the epoch.
     * @param tow         GPS time of week (s) of the epoch.
     * @param handled_out Receives every (sat, signal) family this transform took
     *                    ownership of (shifted or identity); the caller removes them from
     *                    the erase set, so a family is transformed or erased, never both.
     * @return The number of carried entries whose value was shifted.
     */
    long long networkAmbFloatDeclaredHandover(
        NetworkRunContext& ctx,
        const std::shared_ptr<spdlog::logger>& log,
        NetworkRunTraces& traces,
        const std::vector<NetStation>& stations,
        const std::vector<AnchorHandoverEvent>& handovers,
        long long week, double tow,
        std::set<std::pair<std::string, std::string>>& handled_out);

    struct NetworkRun;      // network/driver/Run.hpp
    struct NetworkEpoch;    // network/driver/Epoch.hpp

    /**
     * @brief The epoch form of the bounded drop: builds this epoch's LOS
     *        elevation map when the birth floor is armed, tallies the response latch per cause,
     * then runs networkAmbFloatApplyDrops and the wet delay's event response (networkZwdEventResponse).
     *
     * Serial, after PASS A's slip scans have latched relevel.free_ambs and before the parallel
     * PASS-B inject reads the carry.  Under another vehicle only the latch tally acts.
     *
     * @param run The run: ctx (the carry, the counters, the trace buffer), the configuration,
     *            the logger, the stations.
     * @param ep  The epoch, read: se (week, tow), pass_a.modeled (elevations), clock.pl_now_s.
     * @param events The epoch's events; read: slip.relevel.
     */
    void networkAmbFloatDropEpoch(NetworkRun& run, const NetworkEpoch& ep, EpochEvents& events);
    // ---- Run-end reports ----

    struct NetworkRunEndView;

    /**
     * @brief Run-end report: the ambiguity vehicle and the joint-block PD-fallback bar.
     *
     * The sections, in order: the vehicle line, the bounded drop, the drops whose variance came from a step, from
     * the declared-break floor and from the gap cover, the drop decouple, the drop floor and its warm-up gate,
     * the declared S-transform, and the joint-block PD (positive definite) fallback bar, which fails the
     * run when no block was attempted or more than 1 % fell back.
     *
     * Gate: each section under its own condition, in that order:
     * `ctx.knobs.amb_float_kf || config_.getNetworkConfig().trace_amb_state`;
     * `ctx.knobs.amb_float_kf && ctx.knobs.amb_birth_var_floor > 0.0`; `ctx.knobs.amb_drop_jump_k > 0.0`;
     * `ctx.knobs.amb_drop_declared_var > 0.0`; `ctx.knobs.amb_drop_gap_cover` not Off;
     * `ctx.knobs.amb_drop_decouple_always`; `ctx.knobs.amb_float_kf`; `ctx.knobs.amb_float_kf &&
     * ctx.knobs.amb_float_declared_handover`; `ctx.knobs.pl_blk_from_vehicle`.
     *
     * @param v The run at its end (network/runend/RunEnd.hpp).
     * @return 1 when the joint-block PD-fallback bar fails (under the float vehicle's joint
     * block, `ctx.knobs.pl_blk_from_vehicle`: zero blocks attempted, or a fallback rate
     * above 1 %); 0 otherwise.
     */
    int networkAmbVehicleRunEnd(const NetworkRunEndView& v);

    // ---- End of the run-end reports ----

/// @brief Run-scope counters of AmbFloat, a base of NetworkServiceCounters (network/state/RunContext.hpp).
struct AmbFloatCounters {
    long long n_amb_drop_epochs       = 0;  ///< epochs whose pre-assembly pass dropped a prior (RAIM drops aside).
    long long n_amb_drop_relevel_free = 0;  ///< of n_amb_drop: the detectors' latched free-epoch set (the level vehicle skips one inject instead).
    long long n_amb_drop_jump_cover   = 0;  ///< …of those, drops whose variance was set by the band's phase-minus-code step between adjacent epochs (network.amb_float_drop_jump_k).
    double    max_amb_drop_jump_cover_m = 0.0;  ///< The largest such covering sigma (m).
    long long n_amb_drop_jump_by_signal = 0;  ///< …of those, drops whose step was measured on the signal alone (network.amb_float_drop_jump_by_signal).
    long long n_amb_drop_gap_cover    = 0;  ///< …drops at a return after a gap whose variance was set by the gap cover (network.amb_float_drop_gap_cover).
    double    max_amb_drop_gap_cover_m  = 0.0;  ///< The largest such covering sigma (m).
    long long n_amb_drop_gap_breaks   = 0;  ///< Latched drops at a return after a gap with a measured break (covered or not), the gap cover's population.
    long long n_amb_drop_unmeasured   = 0;  ///< Latched drops at a return whose break nobody measured (network.amb_float_drop_jump_by_signal).
    long long n_amb_drop_unmeasured_freed = 0;  ///< …of those, drops that gave up the old level (the others were as loose already).
    long long n_amb_drop_declared     = 0;  ///< Latched drops declared by a break (network.amb_float_drop_declared_var_m2's population).
    long long n_amb_drop_declared_floor = 0;  ///< …of those, drops whose variance came from that floor.
    long long n_amb_drop_stale_gap    = 0;  ///< of n_amb_drop: the inject-site gap cliff (the level vehicle skips one inject instead).
    long long n_amb_drop_idempotent   = 0;  ///< pre-assembly drop calls that found the arc at or below birth strength: two detectors on one arc in one epoch, or an arc that never converged.  The age clock restarts; the variance does not move.
    long long n_amb_stransform        = 0;  ///< declared anchor S-transformations applied to the carry, one per (sat,signal) family per handover.
    long long n_amb_stransform_cols   = 0;  ///< …carried columns shifted by them.
    long long n_amb_sts_identity      = 0;  ///< …families whose Δ was exactly 0 (the incoming anchor's carried level already reads 0): the transform is the identity, and the family is still owned (no erase).
    long long n_amb_sts_refused_cold  = 0;  ///< handovers refused by the transform because the election was cold (no usable carried level for the successor, so no Δ; the family keeps its erase) or the incoming station is not in the roster.
    long long n_amb_sts_refused_no_level = 0; ///< …refused because the ledger said continuous but the incoming anchor held no live carry this epoch: a ledger/carry disagreement, counted apart from a cold election.
    long long n_amb_sts_selfcheck_fail = 0; ///< transforms whose exactness self-check failed: the incoming anchor's carried level did not read 0 within kStsExactTolM afterwards.  A transform defect, never noise; logged as a warning with identities.
};

}  // namespace GnssProcessor
