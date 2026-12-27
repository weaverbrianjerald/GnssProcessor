#pragma once
/**
 * @file CarrySites.hpp
 * @brief The carried references of the network's border parameters, and one traversal
 *        over them (docs/record/refound/PRM_parameter_registry_2026-09-29.md
 *        section 5).
 *
 * A border parameter (a satellite clock, phase bias, code bias or SH coefficient) is
 * referenced by more of the carried state than its own entry in @c prev_carry: every
 * station-local carry holds a regression on it (@ref GnssProcessor::CoupledShared "CoupledShared", with the value the
 * regression was taken at), the clock monitor and the hold keep the last value as the
 * baseline of a step test, an open pin bridge holds the value the bridge pins, the
 * stash records the pinned pivot's value, and an ambiguity's own carried value is
 * expressed in the frame of its satellite's phase bias.  A mechanism that moves the
 * parameter's frame (an ephemeris cut-over, a clock-pivot handover, a phase-bias datum
 * shift, a declared anchor handover) must move every one of those
 * references by the same amount, or the next epoch reads the parameter in two frames.
 *
 * Until this table each such mechanism enumerated the containers by hand, and each list
 * was a different subset (the ephemeris re-level moved two
 * of the ten local carries; the phase-colour carry, added later, is in
 * no list).  This header declares the containers once (@ref GnssProcessor::CarrySite "CarrySite", one row per
 * container and reference role, with its key form, what it holds, how a shift applies
 * and whether the warm-resume snapshot restores it), one walk over them
 * (@ref GnssProcessor::forEachCarriedReference "forEachCarriedReference"), and, per mechanism, the sites it moves and the sites
 * it does not move with the reason (@ref GnssProcessor::carryMechanismSite "carryMechanismSite").  A mechanism calls the
 * walk with its own site set and a visitor that applies its shift; the walk counts what
 * each visitor moved per site, and the run-end table states it.
 *
 * The table changed no number when it was made: every mechanism keeps the set of references it moved
 * before, written as its site set plus declared exemptions.  The exemptions are the gaps the hand lists left, now
 * named, and those of a carry that came after the lists (the station position's).  The unit test that scans the
 * declarations fails for a @c LocalCarry field without a site, one in an array or in a field's struct included.  One
 * default-off knob, @c network.carry_rebase_complete, closes the owed gaps:
 * with it, each mechanism's walk also moves the sites its row exempts as owed
 * (@ref GnssProcessor::carryMechanismOwedSites "carryMechanismOwedSites"); the by-design exemptions and the phase hold's held
 * value stay where they are.
 *
 * Containers that hold a border-frame quantity and are deliberately not sites (each
 * either rebuilt every epoch, cleared at a datum change, re-based by its own mechanism,
 * or holding no value), among them: the per-epoch scratch (@c cxu_epoch and its copy on the clock
 * clones, @c ccl; @c readmit_seed_check, @c sts_c0, @c sts_dense, @c oracle_pin), the handover preview's
 * record (@c sts_carry_pivot, cleared by the stash), the smoothed hold's clones (@c smh_clone,
 * @c smh_block and their pending maps: their own re-base, @c pbHoldCloneRebase, every epoch), the
 * phase-clock hold's state (@c pb_hold_frz_M per constellation, @c pb_hold_frz_prev_clk per satellite),
 * the clock-level monitor's previous epoch (@c clm_prev_clk, cleared at a datum change), the anchor's
 * one-epoch record (@c clk_anchor), the phase-datum elections' own targets and ledgers (@c phase_basis,
 * @c anchor_pin_target, @c eq34_prev_target, @c eq34_root_rpb_target, the handover ledger, kept by their
 * elections), the one- to two-epoch local copies (@c relevel_pend), the receiver-side rate memory
 * (@c rx_clk_rate), and the SH field's deviation carry (no mechanism moves an SH
 * coefficient's frame).
 */

#include "network/driver/RunTypes.hpp"   // SharedParamKind, CarryPrior, CoupledShared, LocalCarry, ClockOsc

#include <cstdint>
#include <functional>
#include <string>

namespace GnssProcessor {

struct NetworkCarryState;   // network/state/RunContext.hpp, included in the .cpp only
namespace net { struct NetworkEntities; }   // network/state/Entities.hpp

/**
 * @brief One container (and reference role) of the carried state that holds a reference of a border
 *        parameter: @c NetworkCarryState::prev_carry, or a field of an entity table (Entities.hpp).
 *
 * The roles: a carried border value (with its variance where it has one), a regression
 * term on a border column (@ref GnssProcessor::CoupledShared "CoupledShared": @c s_prev with @c p_prev), a baseline (a
 * previous solved or emitted value a step test or a datum reference reads), a held value,
 * a pin target, and a station-local carried value expressed in a border parameter's frame
 * (@ref GnssProcessor::LocalCarry::value_abs "LocalCarry::value_abs" of an ambiguity, a receiver clock, a receiver phase or code
 * bias).  A local carry map with both a value in a border frame and regression terms is
 * two sites.
 */
enum class CarrySite : int {
    PrevCarry = 0,         ///< @c prev_carry: the carried border value and variance (live and parked entries)
    CxuPivot,              ///< @c cxu_pivot: the stash's pinned clock per constellation and its value
    ClockOsc,              ///< @c clock_osc: the two-state clock oscillator's carried offset (x0)
    PrevClk,               ///< @c prev_clk: the clock monitor's jump baseline (first)
    CbExcPrevClk,          ///< @c cb_exc_prev_clk: the code-bias excursion test's previous solved clock
    PbHoldPrevClock,       ///< @c pb_hold_prev_clock_m: the emitted clock at the hold's previous emission
    PbLevelPrev,           ///< @c pb_level_prev: the last solved phase bias ("SAT_SIGNAL")
    PinBridge,             ///< @c pin_bridge: an open pin bridge's held phase bias ("SAT_SIGNAL")
    PbHold,                ///< @c pb_hold: the phase hold's held value ("SAT|SIGNAL", emit frame)
    CodeBiasPrev,          ///< @c code_bias_prev (channel): the time-linked code-bias datum reference
    AmbiguityValue,        ///< @c amb value_abs (arc): the ambiguity, in its phase bias's frame
    AmbiguityCoupling,     ///< @c amb coupling: the ambiguity's regression on the border
    ZwdCoupling,           ///< @c zwd coupling (station)
    IonoBlockCoupling,     ///< @c iono_blk coupling (line of sight)
    HoldAmbiguityValue,    ///< @c gl_hold_amb value_abs (arc): the gross screen's held ambiguity
    HoldAmbiguityCoupling, ///< @c gl_hold_amb coupling (cleared at the declaration)
    HoldIonoBlockCoupling, ///< @c gl_hold_iono_blk coupling (line of sight; cleared at the declaration)
    RxClockValue,          ///< @c rx_clk value_abs (station signal): the receiver clock, in the clock datum's frame
    RxClockCoupling,       ///< @c rx_clk coupling
    RxPhaseBiasValue,      ///< @c rpb value_abs (station signal): the eq34 chain's receiver phase bias
    RxPhaseBiasCoupling,   ///< @c rpb coupling (the in-block route's regression; none on the diagonal route)
    RxCodeBiasValue,       ///< @c rx_cb value_abs (station signal): the receiver code bias, in its datum's frame
    RxCodeBiasCoupling,    ///< @c rx_cb coupling
    PhaseColourCoupling,   ///< @c pc coupling (line of sight)
    RxPositionCoupling,    ///< @c pos coupling (station): the position's offsets, one entry an axis
};

/// Number of @ref CarrySite values (array sizing).
inline constexpr int kCarrySites = 25;

/// The reference role of a site (see @ref GnssProcessor::CarrySite "CarrySite").
enum class CarryRefRole : int {
    Value = 0,    ///< a carried border value (and its variance)
    Regression,   ///< a regression term on a border column (s_prev, with p_prev as the variance)
    Baseline,     ///< a previous solved or emitted value a step test or datum reference reads
    Held,         ///< a held value
    PinTarget,    ///< a pin target
    LocalValue,   ///< a station-local carried value expressed in a border parameter's frame
};

/**
 * @brief The declaration of one site: the row of the section 5 table.
 *
 * @c record names the warm-resume snapshot record that restores the site (null when the
 * site is cold-started on a resume), and @c snapshot_note the capture knob or the reason
 * it is cold-started (the decomposition plan's two-place rule; the registry records the
 * membership as it is).
 */
struct CarrySiteSpec {
    CarrySite    site;            ///< the site this row declares
    const char*  name;            ///< short name (the run-end table, the manifest)
    const char*  container;       ///< the @c NetworkCarryState member it is or was; a later carry's entity field
    const char*  key;             ///< the container's key form
    CarryRefRole role;            ///< the reference role of the site (value, regression term, baseline, held, pin target or local value)
    const char*  holds;         ///< what the reference is
    const char*  shift;           ///< how a shift of the parameter applies to it
    const char*  record;          ///< the snapshot record that restores it, or null
    const char*  snapshot_note;   ///< the capture condition, or why it is cold-started
};

/// @brief The declaration of @p s.
/// @param s The site.
/// @return The site's row of the declaration table; a reference to static storage.
const CarrySiteSpec& carrySiteSpec(CarrySite s);

/// @brief Short name of a reference role.
/// @param r The role.
/// @return Static name of @p r (the run-end table and the manifest print it).
const char* carryRefRoleName(CarryRefRole r);

/// @brief Bit of @p s in a site mask.
/// @param s The site.
/// @return A mask with only the bit numbered by the site's enumerator value set; combine
///         with bitwise or and test against masks such as @ref GnssProcessor::kAllCarrySites "kAllCarrySites".
inline constexpr std::uint32_t carrySiteBit(CarrySite s) {
    return std::uint32_t{1} << static_cast<int>(s);
}

/// The mask of every site.
inline constexpr std::uint32_t kAllCarrySites = (std::uint32_t{1} << kCarrySites) - 1u;

/**
 * @brief The mechanisms that move a border parameter's frame through the carry.
 *
 * Each is a caller of @ref GnssProcessor::forEachCarriedReference "forEachCarriedReference" with its own site set
 * (@ref GnssProcessor::carryMechanismSites "carryMechanismSites").  @c HandoverBeforeRows is the clock-pivot handover's
 * S-transform when it runs before the coupling rows are built: the same transform over a wider site set, run
 * by @c networkHandoverStransformBeforeRows under @c network.handover_stransform_before_rows (off by default),
 * which also undoes it after a skipped epoch when the next election picks another pivot.
 */
enum class CarryMechanism : int {
    EphRelevel = 0,       ///< the ephemeris cut-over re-level (@c networkEphCutoverRelevel): one clock by -Δ_eph
    Handover,             ///< the handover S-transform after PASS B (@c applyClockStransform, or its dense form)
    HandoverBeforeRows,   ///< the same transform before PASS B, over every clock reference of the constellation
    Eq34Shift,            ///< the eq34 chain datum's D4 carry shift (@c eq34ShiftCarry): phase biases and receiver phase biases (also for the seed-round re-host's edges)
    DeclaredHandover,     ///< the float vehicle's declared anchor handover (@c networkAmbFloatDeclaredHandover)
};

/// Number of @ref CarryMechanism values (array sizing).
inline constexpr int kCarryMechanisms = 5;

/// @brief Short name of a mechanism (the run-end table, the manifest).
/// @param m The mechanism.
/// @return Static name of @p m.
const char* carryMechanismName(CarryMechanism m);

/**
 * @brief What a mechanism does with one site: moves it, does not move it for a stated
 *        reason (an exemption), or does not apply (the site holds no reference of the
 *        parameter kinds or the role the mechanism's direction moves; @c reason null).
 */
struct CarryMechanismSite {
    bool        moves{false};      ///< the mechanism moves the site
    const char* reason{nullptr};   ///< the exemption's reason; null when it moves or does not apply
};

/// @brief What @p m does with @p s.
/// @param m The mechanism.
/// @param s The site.
/// @return Whether @p m moves @p s; when it does not, the exemption's reason, or a null reason
///         when the site is outside the mechanism's direction.
CarryMechanismSite carryMechanismSite(CarryMechanism m, CarrySite s);

/// @brief The mask of the sites @p m moves.
/// @param m The mechanism.
/// @return Site mask (bits from @ref GnssProcessor::carrySiteBit "carrySiteBit") of every site @p m moves.
std::uint32_t carryMechanismSites(CarryMechanism m);

/**
 * @brief The mask of the sites @p m exempts as owed: the gaps of the hand-written lists, which
 *        @c network.carry_rebase_complete moves.
 *
 * A site is owed when its exemption's reason is one of the owed reasons (a gap of the hand
 * list this table replaced, or a carry added after the lists).  Never in the set: a site
 * the mechanism already moves, a site outside its direction (no reason), a by-design
 * exemption (the D4 shift's bridged root, the handover's reasons, the receiver clock under
 * the handover included), and @c PbHold for every mechanism: the phase hold's held value
 * is an emitted value in the emit frame, and moving it needs its own design, so it stays
 * exempt with that reason.  The two handover mechanisms have no owed site (their walks take
 * no knob).
 * @param m the mechanism.
 * @return the owed site mask (disjoint from @ref GnssProcessor::carryMechanismSites "carryMechanismSites").
 */
std::uint32_t carryMechanismOwedSites(CarryMechanism m);

/**
 * @brief The site mask a walk of @p m covers on a run: @ref GnssProcessor::carryMechanismSites "carryMechanismSites", with the
 *        owed sites when @p complete (@c network.carry_rebase_complete).
 * @param m        the mechanism.
 * @param complete whether the owed sites are moved.
 * @return @c carryMechanismSites(m) | (complete ? carryMechanismOwedSites(m) : 0).
 */
std::uint32_t carryMechanismSiteMask(CarryMechanism m, bool complete);

/**
 * @brief Whether @p m moves @p s on a run, with the owed sites when @p complete.
 * @param m        the mechanism.
 * @param s        the site.
 * @param complete @c network.carry_rebase_complete.
 * @return whether @p s is in @ref GnssProcessor::carryMechanismSiteMask "carryMechanismSiteMask".
 */
bool carryMechanismMoves(CarryMechanism m, CarrySite s, bool complete);

/**
 * @brief One carried reference, as the traversal hands it to a visitor.
 *
 * @c kind, @c sat and @c signal identify the border parameter the reference belongs to
 * (for a @c LocalValue, the parameter whose frame the local value is expressed in; a
 * receiver-side local value has an empty @c sat and the map's own key in @c signal).
 * @c value is the double a shift moves; @c var the variance a re-expression moves with it
 * (the entry's variance on @c PrevCarry, the term's @c p_prev on a coupling site), null
 * where the site has none.  The typed pointers give a visitor the owning object when a
 * shift rule needs more than the double (an oscillator's @c init flag, a term's
 * coefficient, a prior's park stamp).
 *
 * Lifetime: @c sat and @c signal are valid during the visitor's call only.  Several sites
 * render them into temporaries for the one call (a pin bridge, a phase-bias hold, an
 * ambiguity's value, a coupling term's identity), so a visitor copies a text it keeps and
 * never holds a reference, pointer or view to it past its return.
 */
struct CarriedRef {
    CarrySite          site;      ///< the site the reference was read from
    SharedParamKind    kind;      ///< kind of the border parameter the reference belongs to
    const std::string& sat;       ///< satellite id of that parameter (empty for a receiver-side local value)
    const std::string& signal;    ///< signal id of that parameter (for a receiver-side local value, the map's own key)
    int                station;   ///< the station index of a local carry site; -1 otherwise
    double*            value;     ///< the carried double a shift moves (writable through the visitor)
    double*            var;       ///< the variance a re-expression moves with the value (m^2); null where the site has none
    bool               parked;    ///< a parked @c prev_carry entry (READMIT, @c t_park_s > 0)
    CarryPrior*        prior;     ///< @c PrevCarry: the entry
    CoupledShared*     term;      ///< a coupling site: the term
    LocalCarry*        local;     ///< a local carry site: the owning entry
    ClockOsc*          osc;       ///< @c ClockOsc: the oscillator
};

/// A visitor: apply the mechanism's rule to one reference; return whether it moved it.
using CarryRefVisitor = std::function<bool(const CarriedRef&)>;

/// Per-site tallies of one walk.
struct CarrySiteCounts {
    long long visited[kCarrySites]{};   ///< references handed to the visitor
    long long moved[kCarrySites]{};     ///< references the visitor reported moved
    long long moved_border[4]{};        ///< the carried border values moved (@c PrevCarry and the clock oscillator's @c ClockOsc), per @c SharedParamKind
};

/**
 * @brief The run-scope moved tallies: per [site][mechanism], and the carried border values moved
 *        (@c PrevCarry and the clock oscillator) per [@c SharedParamKind][mechanism] (the Stransform
 *        responses of the border kinds, see @c network/assembly/Responses.hpp).
 */
struct CarryMovedTally {
    long long site[kCarrySites][kCarryMechanisms]{};   ///< references moved, indexed by [CarrySite][CarryMechanism]
    long long border[4][kCarryMechanisms]{};           ///< carried border values moved, indexed by [SharedParamKind][CarryMechanism]
};

/**
 * @brief Walk every carried reference of the sites in @p sites, in a fixed order, and
 *        hand each to @p visit.
 *
 * The order is the order of @ref GnssProcessor::CarrySite "CarrySite", and within a site the container's own order
 * (vector order for @c prev_carry, key order for a map, term order within a local
 * carry's coupling).  A shift of a frame moves each referenced double once, so the order
 * cannot change a value; a visitor that accumulates side outputs keeps them in ordered or
 * de-duplicating containers.  The walk itself writes
 * nothing, creates no container entry and reads no value.
 *
 * @param carry  the run's carried state (the site @c PrevCarry).
 * @param entities the run's entity tables (every other site).
 * @param sites  the site mask (@ref GnssProcessor::carrySiteBit "carrySiteBit", @ref GnssProcessor::carryMechanismSites "carryMechanismSites").
 * @param visit  the visitor.
 * @param counts optional out: per-site visited and moved tallies (accumulated, not reset).
 * @return the number of references the visitor reported moved.
 */
long long forEachCarriedReference(NetworkCarryState& carry, net::NetworkEntities& entities,
                                  std::uint32_t sites,
                                  const CarryRefVisitor& visit,
                                  CarrySiteCounts* counts = nullptr);

/// @brief Add one walk's moved tallies to the run-scope table.
/// @param[in,out] moved Run-scope table; the column of mechanism @p m is incremented.
/// @param m The mechanism whose walk produced @p c.
/// @param c The walk's per-site tallies (@c moved and @c moved_border are read).
inline void carryTallyMoved(CarryMovedTally& moved, CarryMechanism m, const CarrySiteCounts& c) {
    for (int i = 0; i < kCarrySites; ++i) moved.site[i][static_cast<int>(m)] += c.moved[i];
    for (int k = 0; k < 4; ++k) moved.border[k][static_cast<int>(m)] += c.moved_border[k];
}

/**
 * @brief The number of references each site holds (a walk with a counting visitor).
 * @param carry the run's carried state, the site @c PrevCarry (not modified).
 * @param entities the run's entity tables, every other site (not modified).
 * @param held  out: references per site.
 */
void carrySiteHeld(const NetworkCarryState& carry, const net::NetworkEntities& entities,
                   long long (&held)[kCarrySites]);

// ---- Run-end reports (generated by scripts/nom_td_cut.py) ----

struct NetworkRunEndView;

/**
 * @brief Run-end report: the carried references per site.
 *
 * The carried references of the border per site and mechanism, with
 * the `param_sites` manifest record.
 *
 * Gate: prints always (a block).
 *
 * @param v The run at its end (network/runend/RunEnd.hpp).
 * @return 0 (this report does not set the exit code).
 */
int networkCarrySitesRunEnd(const NetworkRunEndView& v);

// ---- End of the run-end reports ----

/// @brief Run-scope counters of CarrySites, a base of NetworkServiceCounters (network/state/RunContext.hpp).
struct CarrySitesCounters {
    // The carried references each mechanism moved, per site, through forEachCarriedReference.  The
    // mechanism's calls are counted in HandoverStransformCounters::prm_ref_calls.
    CarryMovedTally prm_ref_moved{};   ///< references moved per site and mechanism over the run
};

}  // namespace GnssProcessor
