#pragma once
/**
 * @file Responses.hpp
 * @brief The responses of the network's carried parameters, declared and counted
 *        (docs/record/refound/PRM_parameter_registry_2026-09-29.md section 4.5).
 *
 * A carried instance (a border entry of @c prev_carry, a station-local carry) responds to
 * events: a slip, a gap, a datum handover, a decouple, a re-admission.  Each response was
 * written where its mechanism needed it, and the run end reported some of them, under the
 * mechanism's own words, and not others: the float-ambiguity design (docs/record/refound/RF-1_float_ambiguities_design.md, section 1.5) names four paths
 * for one ambiguity and counts two of them only in aggregate.  This header declares every
 * site that changes a carried instance in response to an event, one row per (kind, event,
 * policy, site) (@ref GnssProcessor::ResponseSite "ResponseSite"), with the condition under which the site can act on
 * the run (@ref GnssProcessor::responseSiteArmed "responseSiteArmed") and the count of instances it changed
 * (@c NetworkServiceCounters::prm_resp, or the fold's disposition tally where the fold
 * already counts the response).  The registry reads the table to declare each kind's
 * policies per event (@c ParamSpec::on), and the run end writes the table with its counts
 * and a check: a site that responded on a run where it is not declared armed is a
 * declaration error, warned at the run end.
 *
 * The declared datum moves (@ref GnssProcessor::CarryMechanism "CarryMechanism") are the Stransform
 * responses; their counts are the traversal's moved values per kind
 * (@ref GnssProcessor::carryMechanismArmed "carryMechanismArmed" declares when each can act).
 *
 * Phase 3a changes no number: the counters are increments beside the existing actions.
 * Phase 3b gives a policy one implementation where the sites already agree, byte for byte:
 * the gap test (@ref GnssProcessor::carryPastHorizon "carryPastHorizon") and the gap prune (@ref GnssProcessor::carryGapPrune "carryGapPrune"), against the
 * horizon the registry declares per kind (@c ParamSpec::gap_horizon_s).
 * Not responses, and not in the table: the q rule's time update (the registry's q), the
 * numerical guards that decorrelate or skip a carried prior that fails a positive-definite
 * or finite screen, the coupling terms' re-attribution to a border key's disposition (the
 * exact coupling update's run-end line), and the marks that only re-seed a linearization point (a
 * pending-reseed mark consumed by the measurement pre-pass, a solve no-op).
 */

#include "network/state/CarrySites.hpp"     // CarryMechanism
#include "network/assembly/ParamRegistry.hpp"  // NetworkParamKind, ParamEvent, ResponsePolicy

#include <cstdint>
#include <optional>
#include <vector>

namespace GnssProcessor {

struct EpochEvents;   // network/driver/Epoch.hpp

class  GnssConfig;               // config/GnssConfig.hpp
struct NetworkKnobs;             // network/state/RunContext.hpp
struct NetworkServiceCounters;   // network/state/RunContext.hpp
struct NetworkRunContext;        // network/state/RunContext.hpp

/**
 * @brief Every site at which a carried instance responds to an event, one row per
 *        (kind, event, policy, code site).
 *
 * The names are the run-end table's; @ref GnssProcessor::responseSiteSpec "responseSiteSpec" gives the kind, event, policy,
 * the code site and what one count is.
 */
enum class ResponseSite : int {
    // --- Ambiguity (local_carry) -------------------------------------------------------
    AmbDropLatchSlip = 0,  ///< float vehicle: a latched arc dropped, latched by anything but a re-entry response alone (MW, LLI, IF-TD, the event harness's T3/T4 tag, or no recorded cause)
    AmbDropLatchReentry,   ///< float vehicle: a latched arc dropped, latched only by a re-entry response (gap re-entry, wind-up restart)
    AmbDropStaleGap,       ///< float vehicle: an arc past the gap horizon dropped
    AmbFreeEpochLatch,     ///< leveling vehicle: a latched arc not folded this epoch, latched by anything but a re-entry response alone
    AmbFreeEpochLatchReentry, ///< leveling vehicle: a latched arc not folded this epoch, latched only by a re-entry response
    AmbPendingReseedSkip,  ///< an arc with a pending-reseed mark at the inject not folded this epoch
    AmbT2ReplayFree,       ///< the within-epoch replay: an arc's prior withheld for the replay
    AmbGapSkip,            ///< an arc past the gap horizon not folded this epoch: the leveling vehicle's response, and the float vehicle's for an entry from before a stop of the network under the joint test
    AmbGapPrune,           ///< an arc unseen past the gap horizon erased
    AmbRaimDrop,           ///< float vehicle: RAIM's attribution or consensus dropped a carried arc
    AmbRaimErase,          ///< leveling vehicle: RAIM's attribution or consensus erased a carried arc
    AmbDatumSlipErase,     ///< a slip at the datum station re-referenced the family: every station's arc erased
    AmbGrossErase,         ///< the gross line-of-sight screen erased a carried arc
    AmbGrossHold,          ///< the gross line-of-sight screen held a carried arc
    AmbWithholdErase,      ///< a withheld epoch's free response erased a carried arc
    AmbAnchorRerefErase,   ///< a phase-anchor re-reference (handover, coverage drop) erased the family's arcs
    AmbEq34Erase,          ///< the eq34 chain's re-reference erased a carried arc
    // --- Slant ionosphere (iono_blk_carry) ---------------------------------
    IonoRaimErase,         ///< RAIM's attribution erased the line of sight's carried ionosphere
    IonoGrossErase,        ///< the gross line-of-sight screen erased the carried ionosphere
    IonoGrossHold,         ///< the gross line-of-sight screen held the carried ionosphere
    IonoGapSkip,           ///< a carried ionosphere past its horizon not folded
    IonoGapPrune,          ///< a carried ionosphere unseen past its horizon erased
    // --- Phase colour (pc_carry) ---------------------------------------------
    PcRaimErase,           ///< RAIM's attribution erased the line of sight's phase colour
    PcGrossErase,          ///< the gross line-of-sight screen erased the phase colour
    PcGapPrune,            ///< a phase colour unseen past its horizon erased
    // --- Receiver code bias (rx_cb_carry) ----------------------------------------------
    RxcbStepErase,         ///< the harvest's step test erased a carried receiver code bias
    RxcbJumpSkip,          ///< the diagonal route's innovation test did not fold a receiver code bias
    RxcbGapSkip,           ///< a receiver code bias past the gap horizon not folded (either route)
    RxcbGapPrune,          ///< a receiver code bias unseen past the horizon erased
    // --- Receiver clock (rx_clk_carry) -------------------------------------------------
    RxclkJumpErase,        ///< the one-step prediction test erased a carried receiver clock
    RxclkGapSkip,          ///< a receiver clock past the gap horizon not folded
    RxclkGapPrune,         ///< a receiver clock unseen past the horizon erased
    // --- Receiver phase bias (rpb_carry) -----------------------------------------------
    RpbEq34Erase,          ///< the eq34 chain's re-reference erased a receiver phase bias
    RpbGapSkip,            ///< a receiver phase bias past the gap horizon not folded
    RpbGapPrune,           ///< a receiver phase bias unseen past the horizon erased
    RpbStepErase,          ///< the in-block harvest's step test erased a carried receiver phase bias
    // --- Wet delay (zwd_carry) ---------------------------------------------------------
    ZwdGapSkip,            ///< a wet delay past the gap horizon not folded
    ZwdGapPrune,           ///< a wet delay unseen past the horizon erased
    ZwdSlipErase,          ///< float vehicle: a station's carried wet delay erased at a slip latch of the station (its column folds no prior this epoch)
    ZwdRaimErase,          ///< float vehicle: a station's carried wet delay erased at a RAIM per-arc attribution of the station, or at a prior-channel flag on its own block row (its column folds no prior next epoch; ZwdCarryCounters splits the two)
    // --- Satellite clock (prev_carry, clock_osc) ---------------------------------------
    ClkDeparted,           ///< folded with its column departed (marginalized)
    ClkPark,               ///< parked at its column's departure (READMIT)
    ClkParkExpire,         ///< a parked clock past the seed horizon dropped
    ClkSeed,               ///< a parked clock seeded its returned column
    ClkParkDiscard,        ///< a parked clock whose column returned without consuming it dropped
    ClkParkDiscardDatum,   ///< a parked clock dropped at a clock-datum change
    ClkReinit,             ///< folded at the clock monitor's reinit variance
    ClkHardRefloat,        ///< a flagged clock left out of the stash (reinit sigma <= 0): its column starts the next epoch without a prior
    ClkRetire,             ///< not folded: a clock-pivot handover retired its datum
    ClkAnchorDecouple,     ///< the temporal clock anchor's guard decoupled the clock from its anchor (folds loose)
    ClkAnchorRecouple,     ///< the temporal clock anchor's guard re-validated the clock (folds anchored again)
    ClkOscWipe,            ///< the clock oscillator's state wiped at a clock-datum change
    ClkOscReinit,          ///< the clock oscillator re-initialized on a flagged fault
    ClkOscGapReset,        ///< the clock oscillator's drift reset past its maximum gap
    // --- Satellite code bias (prev_carry, the GF time link) ----------------------------
    CbDeparted,            ///< folded with its column departed (marginalized)
    CbPark,                ///< parked at its column's departure (READMIT)
    CbParkExpire,          ///< a parked code bias past the seed horizon dropped
    CbSeed,                ///< a parked code bias seeded its returned column
    CbParkDiscard,         ///< a parked code bias whose column returned without consuming it dropped
    CbParkDiscardDatum,    ///< a parked code bias dropped at a clock-datum change
    CbReinit,              ///< folded at the reinit variance
    CbHardRefloat,         ///< a flagged satellite's code bias left out of the stash (reinit sigma <= 0): its column starts the next epoch without a prior
    CbRetire,              ///< not folded: a clock-pivot handover retired its datum
    CbTimeLinkReanchor,    ///< the geometry-free time link re-anchored at its target on a return
    // --- Satellite phase bias (prev_carry, pin_bridge) ---------------------------------
    PbDeparted,            ///< folded with its column departed (marginalized)
    PbReref,               ///< not folded: its frame was re-referenced this epoch
    PbReinit,              ///< folded at the reinit variance
    PbHardRefloat,         ///< a flagged satellite's phase bias left out of the stash (reinit sigma <= 0): its column starts the next epoch without a prior
    PbRetire,              ///< not folded: a clock-pivot handover retired its datum
    PbPinBridgeDiscard,    ///< an open pin bridge's held value dropped at a datum change
    // --- SH coefficient (prev_carry) ---------------------------------------------------
    ShRetire,              ///< a carried SH entry not folded at a clock-datum change
};

/// Number of @ref ResponseSite values (array sizing).
inline constexpr int kResponseSites = 71;

static_assert(static_cast<int>(ResponseSite::ShRetire) + 1 == kResponseSites,
              "kResponseSites must follow the ResponseSite enum");

/// Where a site's count comes from.
enum class ResponseCountSource : int {
    Increment = 0,   ///< @c NetworkServiceCounters::prm_resp, incremented at the site
    Disposition,     ///< the fold's tally @c prm_disp[kind][disposition] (key-epochs)
    Departed,        ///< the fold's tally @c prm_departed[kind] (key-epochs)
};

/**
 * @brief The declaration of one response site: a row of the run-end response table.
 */
struct ResponseSiteSpec {
    ResponseSite        site;         ///< the site this row declares
    const char*         name;         ///< short name (the run-end table, the manifest)
    NetworkParamKind    kind;         ///< the kind whose carried instance it changes
    ParamEvent          event;        ///< the event it responds to
    ResponsePolicy      policy;       ///< what it does
    ResponseCountSource source;       ///< where the count comes from
    int                 disposition;  ///< the @c CarryDisposition of a Disposition source; -1 otherwise
    const char*         where;        ///< the code site (file and function)
    const char*         unit;         ///< what one count is
};

/// @brief The declaration of @p s.
/// @param s A response site of the table.
/// @return The table row of @p s (kind, event, policy, count source, code site, unit); a reference to
///         static storage that stays valid for the whole run.
const ResponseSiteSpec& responseSiteSpec(ResponseSite s);

/**
 * @brief Whether site @p s can act on a run with knob snapshot @p k and configuration
 *        @p config.
 *
 * The site's own gate as the code reads it (the vehicle, the knob that arms the
 * mechanism, the route), from the knob snapshot where the snapshot carries it and from the
 * configuration otherwise.  A site that is armed may still never fire (no event on the
 * run); a site that fires on a run where it is not armed is a declaration error, which the
 * run end warns about.
 *
 * @param s      The response site to test.
 * @param k      The run's knob snapshot (vehicle, readmit, clock monitor, datum and carry switches).
 * @param config The run's configuration, for the switches the snapshot does not carry.
 * @return True when the run's switches allow @p s to act; false when it is structurally idle.
 */
bool responseSiteArmed(ResponseSite s, const NetworkKnobs& k, const GnssConfig& config);

/**
 * @brief Whether the datum mechanism @p m can act on a run: the Stransform declaration of
 *        the kinds whose carried values it moves.
 *
 * @param m      The datum mechanism.
 * @param k      The run's knob snapshot (handover and eq34 switches, the float vehicle).
 * @param config The run's configuration (the a priori source, for the ephemeris re-level).
 * @return True when the mechanism's switches are on, so its Stransform responses can occur.
 */
bool carryMechanismArmed(CarryMechanism m, const NetworkKnobs& k, const GnssConfig& config);

/**
 * @brief The border kinds whose carried @c prev_carry entries mechanism @p m moves
 *        (a mask of @c 1u << SharedParamKind).
 *
 * @param m The datum mechanism.
 * @param k The run's knob snapshot (not consulted: the kinds a mechanism moves are fixed).
 * @return The mask: the clock bit for the ephemeris re-level and the two handovers, the phase-bias
 *         bit for the eq34 shift and the declared handover.
 */
std::uint32_t carryMechanismBorderKinds(CarryMechanism m, const NetworkKnobs& k);

/**
 * @brief The station-local kind whose carried value site @p s holds, if @p s is a
 *        local value site (an ambiguity, a receiver clock, a receiver phase or code bias);
 *        false otherwise (a regression term, a baseline or a pin target is a reference, not
 *        a carried instance).
 *
 * @param s            The carry site.
 * @param[out] kind    The local kind (@c Ambiguity, @c RxClock, @c RxPhaseBias or @c RxCodeBias) when
 *                     the function returns true; left unchanged otherwise.
 * @return True when @p s holds a station-local carried value (an ambiguity value, a held ambiguity
 *         value, or a receiver clock, phase bias or code bias value); false for any other site.
 */
bool carrySiteLocalKind(CarrySite s, NetworkParamKind& kind);

/**
 * @brief Add @p n responses at site @p s to a run-scope counter array.
 * @param[in,out] counts Run-scope response counters, indexed by @c ResponseSite (the
 *                       @c NetworkServiceCounters::prm_resp array).
 * @param s              The site that responded.
 * @param n              Number of responses to add (default 1).
 */
inline void prmRespond(long long (&counts)[kResponseSites], ResponseSite s, long long n = 1) {
    counts[static_cast<int>(s)] += n;
}

/**
 * @brief Whether a carried instance last seen at @p last_seen_s is past its gap horizon at
 *        @p now_s: the one gap test of the GapSkip and GapPrune policies.
 *
 * Exactly the comparison the gap sites made before phase 3b, operand for operand: the gap
 * @c now_s - @c last_seen_s, then a strict @c > against the horizon.  A gap equal to the
 * horizon is inside it.  There is no guard on a negative or non-finite gap: a negative gap
 * is never past a non-negative horizon, and a NaN gap or a NaN horizon compares false, so
 * the test never fires on one.  A site whose fold test also refuses a negative gap (the
 * receiver phase bias's time link) keeps that guard on its fold branch.
 *
 * @param now_s       The current epoch time (s; the harvest's or the inject's @c pl_now_s).
 * @param last_seen_s The instance's stash time (s; @c LocalCarry::last_seen_s).
 * @param horizon_s   The kind's gap horizon (s; @c ParamSpec::gap_horizon_s, or the knob
 *                    the site reads).
 * @return @c true when the gap exceeds the horizon.
 */
inline bool carryPastHorizon(double now_s, double last_seen_s, double horizon_s) {
    return now_s - last_seen_s > horizon_s;
}

/**
 * @brief The GapPrune policy, one implementation: erase every carried
 *        instance of @p m that is past the horizon.
 *
 * Walks @p m from @c begin() to @c end() in the map's order.  For an entry that is
 * @ref GnssProcessor::carryPastHorizon "carryPastHorizon" at @p now_s it calls @p on_erase with the entry's iterator, then
 * erases the entry; any other entry is kept.  @p on_erase carries what the site does
 * beside the erase (its counters, its traces, the erase of a companion map's entry), and
 * runs while the entry is still in the map, so it may read the key and the value.  It must
 * not insert into or erase from @p m.
 *
 * @tparam Map     An associative container whose @c erase(iterator) returns the next
 *                 iterator and whose mapped type has a @c last_seen_s member (s), e.g.
 *                 @c std::map<Key, LocalCarry>.
 * @tparam OnErase Callable as @c on_erase(const typename Map::iterator&).
 * @param m         The carry map.
 * @param now_s     The current epoch time (s).
 * @param horizon_s The kind's gap horizon (s).
 * @param on_erase  Called once per pruned entry, before its erase.
 * @return The number of entries erased.
 */
template <class Map, class OnErase>
long long carryGapPrune(Map& m, double now_s, double horizon_s, OnErase on_erase) {
    long long n = 0;
    for (auto it = m.begin(); it != m.end();) {
        if (carryPastHorizon(now_s, it->second.last_seen_s, horizon_s)) {
            const auto& entry = it;   // the callback reads the entry; the walk owns the cursor
            on_erase(entry);
            it = m.erase(it);
            ++n;
        } else {
            ++it;
        }
    }
    return n;
}

/**
 * @brief The entity-table form of @ref GnssProcessor::carryGapPrune "carryGapPrune": walks field @p f
 *        of table @p t in identity order (the order of the map it replaces) and resets each
 *        present value past the horizon, after calling @p on_erase(id, value).  The rows
 *        stay (an entity row is never erased).  @p on_erase must not insert rows.
 *
 * @param t         The entity table.
 * @param f         The carried field (a @c std::optional of a type with @c last_seen_s).
 * @param now_s     The current epoch time (s).
 * @param horizon_s The kind's gap horizon (s).
 * @param on_erase  Called once per pruned value, before its reset.
 * @return The number of values reset.
 */
template <class T, class R, class V, class OnErase>
long long carryGapPrune(T& t, std::optional<V> R::*f, double now_s, double horizon_s,
                        OnErase on_erase) {
    long long n = 0;
    for (auto& kv : t) {
        std::optional<V>& o = kv.second.*f;
        if (o && carryPastHorizon(now_s, o->last_seen_s, horizon_s)) {
            on_erase(kv.first, *o);
            o.reset();
            ++n;
        }
    }
    return n;
}

/**
 * @brief The nested entity-table form of @ref GnssProcessor::carryGapPrune "carryGapPrune": field @p f of the cells of
 *        the nested map @p sub, in (identity, sub-key) order; @p on_erase(id, key, value).
 *
 * @param t         The entity table.
 * @param sub       The nested map of the row (a station's signals).
 * @param f         The carried field of a cell.
 * @param now_s     The current epoch time (s).
 * @param horizon_s The kind's gap horizon (s).
 * @param on_erase  Called once per pruned value, before its reset.
 * @return The number of values reset.
 */
template <class T, class R, class M, class SR, class V, class OnErase>
long long carryGapPrune(T& t, M R::*sub, std::optional<V> SR::*f, double now_s,
                        double horizon_s, OnErase on_erase) {
    long long n = 0;
    for (auto& kv : t)
        for (auto& sk : kv.second.*sub) {
            std::optional<V>& o = sk.second.*f;
            if (o && carryPastHorizon(now_s, o->last_seen_s, horizon_s)) {
                on_erase(kv.first, sk.first, *o);
                o.reset();
                ++n;
            }
        }
    return n;
}

/**
 * @brief The free-epoch latch's causes, counted (the float-ambiguity design, section 1.5: "free-epoch latches
 *        not individually traced").
 *
 * One row per cause bit of @c RelevelEpochState::free_cause, plus the latched keys with no
 * cause recorded: the (station, ambiguity) keys latched this epoch with the bit set, and of
 * those the ones that held a carried entry at the response (the float vehicle's drop pass;
 * the leveling vehicle's inject reads the same set).
 */
inline constexpr int kLatchCauses = 10;  ///< nine cause bits and "none"
/// The latch table's row of the earthquake response's route C (bit 8, @c RelevelEpochState::kCauseStationOpen):
/// written to the run manifest only when the response is on or the row has counts.
inline constexpr int kLatchCauseStationOpen = 8;

/// @brief Short name of latch cause row @p i (bit order of @c RelevelEpochState, then "none").
/// @param i Cause row, 0 to @c kLatchCauses - 1 (the last row is "none").
/// @return The cause's table name (@c "mw", @c "lli", @c "if_td", @c "t4_attrib", @c "t3_consensus",
///         @c "windup", @c "gap_reentry", @c "gf_jump", @c "station_open", @c "none"); @c "?" for an index out of
///         range.
///         Points to a string literal; never null.
const char* latchCauseName(int i);

/**
 * @brief The @c prm_disp / @c prm_departed index (@c SharedParamKind) of a border kind.
 * @param kind The registry kind.
 * @return the index, or -1 for a station-local kind.
 */
int responseBorderIndex(NetworkParamKind kind);

/**
 * @brief The count of site @p s over the run, from its declared source.
 * @param C the run's counters
 * @param s the site
 * @return The run total for @p s: the incremented response counter, the fold's disposition tally or
 *         its departed tally, per the site's declared source; 0 when a tally source names a kind that
 *         has no border index.
 */
long long responseSiteCount(const NetworkServiceCounters& C, ResponseSite s);

/**
 * @brief Count this epoch's free-epoch latch per cause (@c prm_latch_*), measure-only.
 *
 * Called once per epoch after PASS A's slip scans have latched the set and before the
 * response reads it (the float vehicle's drop pass; the leveling vehicle's inject), so a
 * key's "carried" is whether the response found an entry to act on.
 * @param ctx run context (the counters are written; nothing else)
 * @param events The epoch's events, read: the relevel free-epoch latch.
 */
void networkResponseLatchTally(NetworkRunContext& ctx, const EpochEvents& events);

// ---- Run-end reports (generated by scripts/nom_td_cut.py) ----

struct NetworkRunEndView;

/**
 * @brief Run-end report: the declared responses of the carried instances (PRM 3a).
 *
 * The declared responses of the carried instances, with the
 * `param_responses` manifest record.
 *
 * Gate: prints always (a block).
 *
 * @param v The run at its end (network/runend/RunEnd.hpp).
 * @return 0 (this report does not set the exit code).
 */
int networkResponsesRunEnd(const NetworkRunEndView& v);

// ---- End of the run-end reports ----

/// @brief Run-scope counters of Responses, a base of NetworkServiceCounters (network/state/RunContext.hpp).
struct ResponsesCounters {
    long long prm_latch_keys[kLatchCauses]{};     ///< Latched free-epoch keys per cause (a key with several causes counts in each; the last slot is "none").
    long long prm_latch_carried[kLatchCauses]{};  ///< Of those, the keys for which the response found a carried entry to act on.
    long long prm_latch_unique = 0,               ///< Distinct latched keys over the run (each counted once, whatever its causes).
              prm_latch_unique_carried = 0,       ///< Of those, the keys with a carried entry.
              prm_latch_multi = 0;                ///< Latched keys that carried more than one cause.
    long long prm_latch_epochs = 0;               ///< Epochs with a non-empty latch.
};

struct StationAssembly;   // network/driver/RunTypes.hpp

/**
 * @brief Folds the stations' per-site response counts into the run's response table.
 *
 * Serial, after the parallel produce: each station counted the responses its inject sites made
 * in its own slot (zero where a site is unarmed).
 *
 * @param ctx     The run context: the response table is written.
 * @param asm_res The stations' assembled blocks, read.
 */
void networkResponsesStationTally(NetworkRunContext& ctx,
                                  const std::vector<StationAssembly>& asm_res);

}  // namespace GnssProcessor
